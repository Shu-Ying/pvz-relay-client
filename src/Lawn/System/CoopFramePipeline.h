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

#pragma once

#include "RelaySpectatorView.h"

#include <array>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

struct CoopPerfSnapshot
{
	uint64_t captureP95Us = 0;
	uint64_t compressP95Us = 0;
	uint64_t decodeP95Us = 0;
	uint64_t drawP95Us = 0;
	uint32_t encodedMeanBytes = 0;
	uint32_t encodedPeakBytes = 0;
	uint32_t truncatedCritical = 0;
	uint32_t truncatedDecorative = 0;
	uint32_t replacedFrames = 0;
	double receivedFps = 0.0;
	uint64_t frameAgeMs = 0;
	uint32_t hotspotHits = 0;
	uint32_t hotspotAttempts = 0;
};

class CoopSampleRing
{
public:
	static constexpr size_t Capacity = 64;

	void Add(uint64_t value);
	uint64_t P95() const;
	void Clear();

private:
	std::array<uint64_t, Capacity> mValues{};
	size_t mHead = 0;
	size_t mCount = 0;
};

class CoopFrameEncoder
{
public:
	struct EncodedFrame
	{
		uint64_t boardEpoch = 0;
		uint32_t frameSeq = 0;
		std::string bytes;
		RelaySpectatorView::CoopPackStats packStats;
		uint64_t compressUs = 0;
	};

	CoopFrameEncoder();
	~CoopFrameEncoder();

	CoopFrameEncoder(const CoopFrameEncoder&) = delete;
	CoopFrameEncoder& operator=(const CoopFrameEncoder&) = delete;

	void Submit(RelaySpectatorView::CoopRawFrame raw);
	std::optional<EncodedFrame> TakeReady();
	void Reset();
	uint32_t TakeReplacedCount();

private:
	void WorkerLoop();

	std::mutex mMutex;
	std::condition_variable mCv;
	bool mStop = false;
	std::optional<RelaySpectatorView::CoopRawFrame> mPending;
	std::optional<EncodedFrame> mReady;
	uint64_t mResetGen = 0;
	uint32_t mReplaced = 0;
	std::thread mThread;
};

class CoopFrameDecoder
{
public:
	CoopFrameDecoder();
	~CoopFrameDecoder();

	CoopFrameDecoder(const CoopFrameDecoder&) = delete;
	CoopFrameDecoder& operator=(const CoopFrameDecoder&) = delete;

	void Submit(std::string packet, uint64_t receivedAtMs);
	void Reset(uint64_t boardEpoch = 0);
	bool GetRenderFrames(
		std::shared_ptr<const RelaySpectatorView::CoopFrame>& outPrev,
		std::shared_ptr<const RelaySpectatorView::CoopFrame>& outCurr,
		double& outAdaptiveDelayMs, uint64_t renderNowMs = 0) const;
	void DrainAudioEvents(
		uint64_t expectedEpoch,
		std::vector<RelayCoopFrame::AudioEvent>& outAudio);
	void FillStats(uint64_t nowMs, CoopPerfSnapshot& outStats);

private:
	struct RawPacket
	{
		std::string bytes;
		uint64_t receivedAtMs = 0;
	};

	void WorkerLoop();

	mutable std::mutex mMutex;
	std::condition_variable mCv;
	bool mStop = false;
	uint64_t mEpoch = 0;
	uint64_t mResetGen = 0;
	std::optional<RawPacket> mPending;
	std::shared_ptr<const RelaySpectatorView::CoopFrame> mOlder, mPrev;
	std::shared_ptr<const RelaySpectatorView::CoopFrame> mCurr;
	RelayCoopFrame::PlaybackClock mClock;
	CoopSampleRing mDecodeSamplesUs;
	uint32_t mReceivedCount = 0;
	uint64_t mStatsSinceMs = 0;
	std::vector<RelayCoopFrame::AudioEvent> mPendingAudio;
	RelayCoopFrame::AudioEpochTracker mQueuedAudio;
	std::thread mThread;
};
