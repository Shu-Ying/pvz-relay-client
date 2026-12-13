/*
 * Copyright (C) 2026 Zhou Qiankang <wszqkzqk@qq.com>
 *
 * SPDX-License-Identifier: LGPL-3.0-or-later
 *
 * This file is part of PvZ-Portable.
 *
 * PvZ-Portable is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * PvZ-Portable is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with PvZ-Portable. If not, see <https://www.gnu.org/licenses/>.
 */

#include "CoopFramePipeline.h"

#include <algorithm>
#include <chrono>
#include <cmath>

void CoopSampleRing::Add(uint64_t value)
{
	mValues[mHead] = value;
	mHead = (mHead + 1) % Capacity;
	if (mCount < Capacity)
		++mCount;
}

uint64_t CoopSampleRing::P95() const
{
	if (mCount == 0)
		return 0;
	std::array<uint64_t, Capacity> sorted{};
	for (size_t i = 0; i < mCount; ++i)
		sorted[i] = mValues[i];
	std::sort(sorted.begin(), sorted.begin() + mCount);
	const size_t idx = std::min(mCount - 1, (mCount * 95 + 99) / 100 - 1);
	return sorted[idx];
}

void CoopSampleRing::Clear()
{
	mHead = 0;
	mCount = 0;
}

CoopFrameEncoder::CoopFrameEncoder()
{
	mThread = std::thread([this]() { WorkerLoop(); });
}

CoopFrameEncoder::~CoopFrameEncoder()
{
	{
		std::lock_guard lock(mMutex);
		mStop = true;
	}
	mCv.notify_all();
	if (mThread.joinable())
		mThread.join();
}

void CoopFrameEncoder::Submit(RelaySpectatorView::CoopRawFrame raw)
{
	{
		std::lock_guard lock(mMutex);
		if (mPending.has_value())
			++mReplaced;
		mPending = std::move(raw);
	}
	mCv.notify_one();
}

std::optional<CoopFrameEncoder::EncodedFrame> CoopFrameEncoder::TakeReady()
{
	std::lock_guard lock(mMutex);
	auto out = std::move(mReady);
	mReady.reset();
	return out;
}

void CoopFrameEncoder::Reset()
{
	std::lock_guard lock(mMutex);
	++mResetGen;
	mPending.reset();
	mReady.reset();
	mReplaced = 0;
}

uint32_t CoopFrameEncoder::TakeReplacedCount()
{
	std::lock_guard lock(mMutex);
	return std::exchange(mReplaced, 0);
}

void CoopFrameEncoder::WorkerLoop()
{
	while (true)
	{
		RelaySpectatorView::CoopRawFrame raw;
		uint64_t resetGen = 0;
		{
			std::unique_lock lock(mMutex);
			mCv.wait(lock, [this]() { return mStop || mPending.has_value(); });
			if (mStop)
				return;
			raw = std::move(*mPending);
			mPending.reset();
			resetGen = mResetGen;
		}

		const auto t0 = std::chrono::steady_clock::now();
		RelaySpectatorView::CoopPackStats stats;
		std::string encoded = RelaySpectatorView::EncodeCoopRaw(raw, &stats);
		const auto t1 = std::chrono::steady_clock::now();
		const uint64_t compressUs = static_cast<uint64_t>(
			std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count());

		if (encoded.empty() || encoded.size() > RelaySpectatorView::MaxCoopPayloadBytes)
			continue;

		EncodedFrame ready;
		ready.boardEpoch = raw.boardEpoch;
		ready.frameSeq = raw.frameSeq;
		ready.bytes = std::move(encoded);
		ready.packStats = stats;
		ready.compressUs = compressUs;

		{
			std::lock_guard lock(mMutex);
			if (resetGen != mResetGen)
				continue;
			if (mReady.has_value())
				++mReplaced;
			mReady = std::move(ready);
		}
	}
}

CoopFrameDecoder::CoopFrameDecoder()
{
	mThread = std::thread([this]() { WorkerLoop(); });
}

CoopFrameDecoder::~CoopFrameDecoder()
{
	{
		std::lock_guard lock(mMutex);
		mStop = true;
	}
	mCv.notify_all();
	if (mThread.joinable())
		mThread.join();
}

void CoopFrameDecoder::Submit(std::string packet, uint64_t receivedAtMs)
{
	{
		std::lock_guard lock(mMutex);
		mPending = RawPacket{std::move(packet), receivedAtMs};
	}
	mCv.notify_one();
}

void CoopFrameDecoder::Reset(uint64_t boardEpoch)
{
	std::lock_guard lock(mMutex);
	++mResetGen;
	mEpoch = boardEpoch;
	mPending.reset();
	mOlder.reset();
	mPrev.reset();
	mCurr.reset();
	mPendingAudio.clear();
	mQueuedAudio.Clear();
	mDecodeSamplesUs.Clear();
	mReceivedCount = 0;
	mStatsSinceMs = 0;
	mClock = {};
}

bool CoopFrameDecoder::GetRenderFrames(
	std::shared_ptr<const RelaySpectatorView::CoopFrame>& outPrev,
	std::shared_ptr<const RelaySpectatorView::CoopFrame>& outCurr,
	double& outAdaptiveDelayMs, uint64_t renderNowMs) const
{
	std::lock_guard lock(mMutex);
	if (!mCurr)
		return false;
	outAdaptiveDelayMs = mClock.Delay();
	// Input freshness and audio always query the newest decoded frame.
	const bool earlier = renderNowMs && mOlder && mPrev && mClock.EarlierPair(static_cast<double>(renderNowMs), mPrev->playbackMs);
	outPrev = earlier ? mOlder : mPrev;
	outCurr = earlier ? mPrev : mCurr;
	return true;
}

void CoopFrameDecoder::DrainAudioEvents(
	uint64_t expectedEpoch,
	std::vector<RelayCoopFrame::AudioEvent>& outAudio)
{
	outAudio.clear();
	std::lock_guard lock(mMutex);
	if (mPendingAudio.empty())
		return;
	if (mCurr && mCurr->boardEpoch == expectedEpoch)
		outAudio.swap(mPendingAudio);
	else
		mPendingAudio.clear();
}

void CoopFrameDecoder::FillStats(uint64_t nowMs, CoopPerfSnapshot& outStats)
{
	std::lock_guard lock(mMutex);
	outStats.decodeP95Us = mDecodeSamplesUs.P95();
	if (mStatsSinceMs > 0 && nowMs > mStatsSinceMs)
	{
		outStats.receivedFps = static_cast<double>(mReceivedCount) * 1000.0 /
			static_cast<double>(nowMs - mStatsSinceMs);
	}
	mReceivedCount = 0;
	mStatsSinceMs = nowMs;
	outStats.frameAgeMs = (mCurr && nowMs >= mCurr->receivedAtMs) ? (nowMs - mCurr->receivedAtMs) : 0;
	if (mCurr)
	{
		outStats.truncatedCritical = mCurr->truncatedCritical;
		outStats.truncatedDecorative = mCurr->truncatedDecorative;
	}
}

void CoopFrameDecoder::WorkerLoop()
{
	while (true)
	{
		RawPacket packet;
		uint64_t resetGen = 0;
		{
			std::unique_lock lock(mMutex);
			mCv.wait(lock, [this]() { return mStop || mPending.has_value(); });
			if (mStop)
				return;
			packet = std::move(*mPending);
			mPending.reset();
			resetGen = mResetGen;
		}

		const auto t0 = std::chrono::steady_clock::now();
		RelaySpectatorView::CoopFrame decoded;
		const auto result = RelaySpectatorView::DecodeCoop(packet.bytes, packet.receivedAtMs, decoded);
		const auto t1 = std::chrono::steady_clock::now();
		const uint64_t decodeUs = static_cast<uint64_t>(
			std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count());

		if (result != RelaySpectatorView::DecodeResult::Success)
			continue;

		std::lock_guard lock(mMutex);
		if (resetGen != mResetGen || (mEpoch != 0 && decoded.boardEpoch != mEpoch))
			continue;
		const bool sameBoard = mCurr && mCurr->boardEpoch == decoded.boardEpoch;
		if (sameBoard && decoded.frameSeq <= mCurr->frameSeq)
			continue;
		const auto gap = sameBoard ? decoded.receivedAtMs - mCurr->receivedAtMs : 0;
		if (!sameBoard || gap > 250 || mCurr->background != decoded.background ||
			mCurr->intro.has_value() != decoded.intro.has_value())
		{
			mOlder.reset();
			mPrev.reset();
			mCurr.reset();
			mClock = {};
			mPendingAudio.clear();
			decoded.playbackMs = static_cast<double>(decoded.receivedAtMs);
		}
		else
		{
			decoded.playbackMs = mClock.Advance(mCurr->playbackMs, static_cast<double>(decoded.receivedAtMs),
				static_cast<double>(gap), decoded.hostTick - mCurr->hostTick, decoded.frameSeq - mCurr->frameSeq);
		}
		auto sharedDecoded = std::make_shared<const RelaySpectatorView::CoopFrame>(std::move(decoded));
		if (mStatsSinceMs == 0)
			mStatsSinceMs = packet.receivedAtMs;
		++mReceivedCount;
		mDecodeSamplesUs.Add(decodeUs);

		mQueuedAudio.ResetIfEpochChanged(sharedDecoded->boardEpoch);
		for (const auto& ev : sharedDecoded->audio)
			if (mQueuedAudio.Accept(sharedDecoded->boardEpoch, ev.eventId))
				mPendingAudio.push_back(ev);
		if (mPendingAudio.size() > 64)
			mPendingAudio.erase(mPendingAudio.begin(), mPendingAudio.begin() + (mPendingAudio.size() - 64));

		mOlder = std::move(mPrev);
		mPrev = std::move(mCurr);
		mCurr = std::move(sharedDecoded);
	}
}
