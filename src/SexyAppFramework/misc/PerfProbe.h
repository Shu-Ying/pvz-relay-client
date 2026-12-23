#pragma once

#ifndef PVZ_PERF_PROBE
#define PVZ_PERF_PROBE 0
#endif

#if PVZ_PERF_PROBE

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace Sexy::PerfProbe
{

struct UpdateSample
{
	uint64_t totalNs = 0, plantsNs = 0, zombiesNs = 0, projectilesNs = 0, effectsNs = 0;
};

struct FrameSample
{
	uint64_t boardDrawNs = 0, collectSortNs = 0, renderSortNs = 0, loopTotalNs = 0;
	uint64_t lightingBlockNs = 0, hudInLoopNs = 0, hudOutLoopNs = 0;
	uint64_t preLightFlushNs = 0, lightmapFboNs = 0, tailFlushBackdropNs = 0, presentSwapNs = 0;
	uint64_t drawTotalNs = 0, drawWorldQueueNs = 0, drawLightingPassNs = 0, drawHudNs = 0;

	uint32_t glDrawCalls = 0, glVertices = 0, glTexBinds = 0, glBlendChanges = 0;
	uint32_t glScissorChanges = 0, glFboSwitches = 0;

	uint32_t cmdLogicalSubmitted = 0, cmdMerged = 0;
	uint32_t breakTex = 0, breakBlend = 0, breakUvBounds = 0, breakSamplerSharpen = 0;
	uint32_t breakScissor = 0, breakPrimMode = 0, breakBufferFull = 0, breakExplicitFlush = 0;

	uint32_t reanimGroupCalls = 0, reanimTracksScanned = 0, reanimTracksMatched = 0, reanimTransformsEval = 0;
	uint32_t plants = 0, zombies = 0, explorers = 0, litExplorers = 0;
	uint32_t projectiles = 0, particles = 0, coins = 0, shockwaves = 0, lightningArcs = 0;
	bool boardDrawn = false;
};

struct RuntimeState
{
	bool enabled = false, mergeEnabled = true, atlasEnabled = true, reanimBucketEnabled = true, writeError = false;
	uint32_t generation = 0;
	std::string tag = "A", logName = "perf_p4_baseline.log";
	FILE* logFile = nullptr;

	UpdateSample curUpdate{};
	FrameSample curFrame{};

	std::chrono::steady_clock::time_point bucketStart{};
	uint32_t bucketUpdates = 0, bucketFrames = 0;
	uint64_t bucketUpdateNs = 0, bucketDrawNs = 0, bucketWorldNs = 0, bucketPreLightNs = 0;
	uint64_t bucketLightNs = 0, bucketHudNs = 0, bucketTailNs = 0, bucketSwapNs = 0;
	uint64_t bucketDrawCalls = 0, bucketVerts = 0, bucketCmdSub = 0, bucketCmdMerged = 0;

	std::vector<UpdateSample> updates;
	std::vector<FrameSample> frames;
};

RuntimeState& State() noexcept;
bool OpenLog(std::string_view logName);
void LogLine(std::string_view line);
bool CloseLog();
void BeginScenario(std::string_view tag);
void ResetSamples();
void OnUpdateEnd();
void OnPresentEnd();
void EndScenario();

struct ScopedTimer
{
	uint64_t* slot = nullptr;
	uint32_t gen = 0;
	std::chrono::steady_clock::time_point start{};

	explicit ScopedTimer(uint64_t& target) noexcept
	{
		auto& st = State();
		if (!st.enabled) return;
		slot = &target;
		gen = st.generation;
		start = std::chrono::steady_clock::now();
	}
	~ScopedTimer() noexcept
	{
		if (!slot) return;
		auto& st = State();
		if (!st.enabled || st.generation != gen) return;
		const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
			std::chrono::steady_clock::now() - start).count();
		if (ns > 0) *slot += static_cast<uint64_t>(ns);
	}
	ScopedTimer(const ScopedTimer&) = delete;
	ScopedTimer& operator=(const ScopedTimer&) = delete;
};

} // namespace Sexy::PerfProbe

#define PVZ_PERF_SCOPE(name, field) ::Sexy::PerfProbe::ScopedTimer name(::Sexy::PerfProbe::State().field)
#define PVZ_PERF_COUNT(field, delta) do { auto& _ps = ::Sexy::PerfProbe::State(); if (_ps.enabled) _ps.curFrame.field += static_cast<uint32_t>(delta); } while (0)
#define PVZ_PERF_MARK_BOARD_DRAWN() do { auto& _ps = ::Sexy::PerfProbe::State(); if (_ps.enabled) _ps.curFrame.boardDrawn = true; } while (0)
#define PVZ_PERF_UPDATE_END() ::Sexy::PerfProbe::OnUpdateEnd()
#define PVZ_PERF_PRESENT_END() ::Sexy::PerfProbe::OnPresentEnd()
#define PVZ_PERF_MERGE_ENABLED() (::Sexy::PerfProbe::State().mergeEnabled)
#define PVZ_PERF_ATLAS_ENABLED() (::Sexy::PerfProbe::State().atlasEnabled)
#define PVZ_PERF_REANIM_BUCKET_ENABLED() (::Sexy::PerfProbe::State().reanimBucketEnabled)

#else

#define PVZ_PERF_SCOPE(name, field) ((void)0)
#define PVZ_PERF_COUNT(field, delta) ((void)0)
#define PVZ_PERF_MARK_BOARD_DRAWN() ((void)0)
#define PVZ_PERF_UPDATE_END() ((void)0)
#define PVZ_PERF_PRESENT_END() ((void)0)
#define PVZ_PERF_MERGE_ENABLED() (true)
#define PVZ_PERF_ATLAS_ENABLED() (true)
#define PVZ_PERF_REANIM_BUCKET_ENABLED() (true)

#endif
