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

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace RelayCoopFrame
{
enum class Priority : uint8_t
{
	Critical = 0,
	High = 1,
	Medium = 2,
	Low = 3
};

struct HotspotEntry
{
	uint8_t action = 0;
	uint64_t stableId = 0;
	int16_t x = 0;
	int16_t y = 0;
	uint16_t radius = 0;
};

struct AudioEvent
{
	uint32_t eventId = 0;
	uint8_t code = 0;
};

struct BudgetCandidate
{
	size_t index = 0;
	Priority priority = Priority::Low;
	size_t byteSize = 0;
};

struct BudgetResult
{
	std::vector<size_t> acceptedIndices;
	uint16_t truncatedCritical = 0;
	uint16_t truncatedDecorative = 0;
	size_t usedBytes = 0;
};

inline BudgetResult PackPriorityBudget(
	const std::vector<BudgetCandidate>& candidates,
	size_t remainingBudget)
{
	BudgetResult result;
	result.acceptedIndices.reserve(candidates.size());

	for (uint8_t tier = static_cast<uint8_t>(Priority::Critical);
		tier <= static_cast<uint8_t>(Priority::Low); ++tier)
	{
		for (const auto& candidate : candidates)
		{
			if (static_cast<uint8_t>(candidate.priority) != tier)
				continue;
			if (result.usedBytes + candidate.byteSize <= remainingBudget)
			{
				result.usedBytes += candidate.byteSize;
				result.acceptedIndices.push_back(candidate.index);
			}
			else if (candidate.priority == Priority::Low)
			{
				if (result.truncatedDecorative < UINT16_MAX)
					++result.truncatedDecorative;
			}
			else
			{
				if (result.truncatedCritical < UINT16_MAX)
					++result.truncatedCritical;
			}
		}
	}
	return result;
}

inline float InterpolateAnimTime(float prevTime, float currTime, bool looping, float alpha)
{
	alpha = std::clamp(alpha, 0.0f, 1.0f);
	if (!looping)
		return std::clamp(prevTime + (currTime - prevTime) * alpha, 0.0f, 1.0f);

	float delta = currTime - prevTime;
	if (delta < -0.5f)
		delta += 1.0f;
	else if (delta > 0.5f)
		delta -= 1.0f;

	float value = prevTime + delta * alpha;
	if (value < 0.0f)
		value += 1.0f;
	else if (value >= 1.0f)
		value -= 1.0f;
	return value;
}

inline bool ShouldSnapEntity(
	float prevX, float prevY,
	float currX, float currY,
	bool discontinuous,
	uint16_t prevAnimKey,
	uint16_t currAnimKey,
	float maxStepPx = 72.0f)
{
	if (discontinuous || prevAnimKey != currAnimKey)
		return true;
	const float dx = currX - prevX;
	const float dy = currY - prevY;
	return (dx * dx + dy * dy) > (maxStepPx * maxStepPx);
}

class HotspotHistory
{
public:
	// Cover the full 600 ms lookup window at the 60 FPS online capture rate.
	static constexpr size_t MaxFrames = 40;

	struct FrameRecord
	{
		uint32_t frameSeq = 0;
		uint64_t capturedAtMs = 0;
		std::vector<HotspotEntry> hotspots;
	};

	void Clear()
	{
		mCount = 0;
		mHead = 0;
	}

	void Record(uint32_t frameSeq, uint64_t capturedAtMs, std::vector<HotspotEntry> hotspots)
	{
		auto& slot = mRing[mHead];
		slot.frameSeq = frameSeq;
		slot.capturedAtMs = capturedAtMs;
		slot.hotspots = std::move(hotspots);
		mHead = (mHead + 1) % MaxFrames;
		if (mCount < MaxFrames)
			++mCount;
	}

	bool IsRecentFrame(uint32_t seq, uint64_t nowMs) const
	{
		for (size_t i = 0; i < mCount; ++i)
		{
			const auto& frame = mRing[i];
			if (frame.frameSeq == seq)
				return nowMs >= frame.capturedAtMs && nowMs - frame.capturedAtMs <= 600;
		}
		return false;
	}

	const HotspotEntry* Find(
		uint32_t frameSeq,
		uint8_t action,
		uint64_t stableId,
		uint64_t nowMs,
		uint64_t maxWindowMs = 600) const
	{
		for (size_t i = 0; i < mCount; ++i)
		{
			const size_t idx = (mHead + MaxFrames - 1 - i) % MaxFrames;
			const auto& frame = mRing[idx];
			if (nowMs >= frame.capturedAtMs && (nowMs - frame.capturedAtMs) > maxWindowMs)
				continue;
			if (frameSeq != 0 && frame.frameSeq != frameSeq)
				continue;
			for (const auto& entry : frame.hotspots)
			{
				if (entry.action == action && entry.stableId == stableId)
					return &entry;
			}
		}
		return nullptr;
	}

	const HotspotEntry* FindByCoords(
		uint32_t frameSeq,
		uint8_t action,
		int16_t x,
		int16_t y,
		uint64_t nowMs,
		int extraTolerancePx = 16,
		uint64_t maxWindowMs = 600) const
	{
		const HotspotEntry* best = nullptr;
		int64_t bestDistSq = INT64_MAX;
		for (size_t i = 0; i < mCount; ++i)
		{
			const size_t idx = (mHead + MaxFrames - 1 - i) % MaxFrames;
			const auto& frame = mRing[idx];
			if (nowMs >= frame.capturedAtMs && (nowMs - frame.capturedAtMs) > maxWindowMs)
				continue;
			if (frameSeq != 0 && frame.frameSeq != frameSeq)
				continue;
			for (const auto& entry : frame.hotspots)
			{
				if (entry.action != action)
					continue;
				const int64_t limit = static_cast<int64_t>(entry.radius) + extraTolerancePx;
				const int64_t dx = static_cast<int64_t>(x) - entry.x;
				const int64_t dy = static_cast<int64_t>(y) - entry.y;
				const int64_t distSq = dx * dx + dy * dy;
				if (distSq <= limit * limit && distSq < bestDistSq)
				{
					bestDistSq = distSq;
					best = &entry;
				}
			}
			if (best)
				return best;
		}
		return nullptr;
	}

private:
	std::array<FrameRecord, MaxFrames> mRing{};
	size_t mHead = 0;
	size_t mCount = 0;
};

class AudioEpochTracker
{
public:
	bool ResetIfEpochChanged(uint64_t boardEpoch)
	{
		if (mEpoch == boardEpoch)
			return false;
		mEpoch = boardEpoch;
		mLastEventId = 0;
		return true;
	}

	void Clear()
	{
		mEpoch = 0;
		mLastEventId = 0;
	}

	bool Accept(uint64_t boardEpoch, uint32_t eventId)
	{
		if (boardEpoch != mEpoch || eventId <= mLastEventId)
			return false;
		mLastEventId = eventId;
		return true;
	}

	uint64_t Epoch() const { return mEpoch; }
	uint32_t LastEventId() const { return mLastEventId; }

private:
	uint64_t mEpoch = 0;
	uint32_t mLastEventId = 0;
};
} // namespace RelayCoopFrame
