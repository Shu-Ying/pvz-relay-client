#include "misc/PerfProbe.h"

#if PVZ_PERF_PROBE

#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>

namespace Sexy::PerfProbe
{
namespace
{
struct Stats { double mean = 0, p50 = 0, p95 = 0, p99 = 0, max = 0; };

Stats Summarize(std::vector<double>& vals)
{
	if (vals.empty()) return {};
	std::sort(vals.begin(), vals.end());
	double sum = 0.0;
	for (double v : vals) sum += v;
	auto pct = [&](double q) {
		return vals[std::min(vals.size() - 1, static_cast<size_t>(std::floor(q * static_cast<double>(vals.size() - 1))))];
	};
	return {sum / static_cast<double>(vals.size()), pct(0.50), pct(0.95), pct(0.99), vals.back()};
}

template <class Vec, class Getter>
void LogMetric(std::string_view name, const Vec& vec, Getter&& get, double scale = 1.0)
{
	std::vector<double> vals;
	vals.reserve(vec.size());
	for (const auto& item : vec) vals.push_back(static_cast<double>(get(item)) * scale);
	const Stats s = Summarize(vals);
	LogLine(std::format("[PVZ-PERF]   {:<26s} mean={:9.2f} p50={:9.2f} p95={:9.2f} p99={:9.2f} max={:9.2f}",
		name, s.mean, s.p50, s.p95, s.p99, s.max));
}

void ClearBucket(RuntimeState& st)
{
	st.bucketUpdates = st.bucketFrames = 0;
	st.bucketUpdateNs = st.bucketDrawNs = st.bucketWorldNs = st.bucketPreLightNs = 0;
	st.bucketLightNs = st.bucketHudNs = st.bucketTailNs = st.bucketSwapNs = 0;
	st.bucketDrawCalls = st.bucketVerts = st.bucketCmdSub = st.bucketCmdMerged = 0;
}

void FlushBucket(double dtSec, bool isTail)
{
	auto& st = State();
	if (st.bucketFrames == 0 && st.bucketUpdates == 0) return;
	const double invF = st.bucketFrames ? 1.0 / static_cast<double>(st.bucketFrames) : 0.0;
	const double invU = st.bucketUpdates ? 1.0 / static_cast<double>(st.bucketUpdates) : 0.0;
	const double mergePct = st.bucketCmdSub ? 100.0 * static_cast<double>(st.bucketCmdMerged) / static_cast<double>(st.bucketCmdSub) : 0.0;
	const double fps = dtSec > 1e-6 ? static_cast<double>(st.bucketFrames) / dtSec : 0.0;
	LogLine(std::format(
		"[PVZ-PERF] [{}]{} u={:.1f} d={:.1f}(w {:.1f}/preL {:.1f}/l {:.1f}/hud {:.1f}/tail {:.1f}) swap={:.1f} | "
		"GL calls={:.0f} verts={:.0f} merge={:.1f}% | n={}/{} dt={:.2f}s fps={:.1f}",
		st.tag, isTail ? " [tail]" : "", st.bucketUpdateNs * 1e-3 * invU, st.bucketDrawNs * 1e-3 * invF,
		st.bucketWorldNs * 1e-3 * invF, st.bucketPreLightNs * 1e-3 * invF, st.bucketLightNs * 1e-3 * invF,
		st.bucketHudNs * 1e-3 * invF, st.bucketTailNs * 1e-3 * invF, st.bucketSwapNs * 1e-3 * invF,
		st.bucketDrawCalls * invF, st.bucketVerts * invF, mergePct, st.bucketUpdates, st.bucketFrames, dtSec, fps));
	ClearBucket(st);
}
} // namespace

RuntimeState& State() noexcept { static RuntimeState s; return s; }

bool OpenLog(std::string_view logName)
{
	auto& st = State();
	CloseLog();
	if (!logName.empty()) st.logName = std::string(logName);
	// SDL3 owns SDL_GetBasePath(); never call SDL_free() on it.
	const char* base = SDL_GetBasePath();
	std::filesystem::path p(st.logName);
	if (!p.is_absolute()) p = std::filesystem::path((base && *base) ? base : "./") / p;
	st.logFile = std::fopen(p.string().c_str(), "wb");
	st.writeError = (st.logFile == nullptr);
	return st.logFile != nullptr;
}

void LogLine(std::string_view line)
{
	auto& st = State();
	if (st.logFile)
	{
		if (std::fwrite(line.data(), 1, line.size(), st.logFile) != line.size() || std::fputc('\n', st.logFile) == EOF)
			st.writeError = true;
		std::fflush(st.logFile);
	}
	SDL_Log("%.*s", static_cast<int>(line.size()), line.data());
}

bool CloseLog()
{
	auto& st = State();
	if (!st.logFile) return !st.writeError;
	if (std::fflush(st.logFile) != 0 || std::ferror(st.logFile) != 0) st.writeError = true;
	if (std::fclose(st.logFile) != 0) st.writeError = true;
	st.logFile = nullptr;
	return !st.writeError;
}

void BeginScenario(std::string_view tag)
{
	auto& st = State();
	st.tag = std::string(tag);
	st.enabled = true;
	ResetSamples();
}

void ResetSamples()
{
	auto& st = State();
	++st.generation;
	st.curUpdate = {};
	st.curFrame = {};
	st.bucketStart = std::chrono::steady_clock::now();
	ClearBucket(st);
	st.updates.clear(); st.frames.clear();
	st.updates.reserve(2000); st.frames.reserve(1600);
}

void OnUpdateEnd()
{
	auto& st = State();
	if (!st.enabled) return;
	st.updates.push_back(st.curUpdate);
	++st.bucketUpdates;
	st.bucketUpdateNs += st.curUpdate.totalNs;
	st.curUpdate = {};
}

void OnPresentEnd()
{
	auto& st = State();
	if (!st.enabled) { st.curFrame = {}; return; }
	if (st.curFrame.boardDrawn)
	{
		auto& f = st.curFrame;
		f.drawTotalNs = f.boardDrawNs + f.tailFlushBackdropNs;
		f.drawLightingPassNs = f.lightingBlockNs > f.preLightFlushNs ? (f.lightingBlockNs - f.preLightFlushNs) : f.lightmapFboNs;
		const uint64_t nonWorld = f.lightingBlockNs + f.hudInLoopNs;
		f.drawWorldQueueNs = f.loopTotalNs > nonWorld ? (f.loopTotalNs - nonWorld) : 0;
		f.drawHudNs = f.hudInLoopNs + f.hudOutLoopNs;
		st.frames.push_back(f);
		++st.bucketFrames;
		st.bucketDrawNs += f.drawTotalNs; st.bucketWorldNs += f.drawWorldQueueNs;
		st.bucketPreLightNs += f.preLightFlushNs; st.bucketLightNs += f.drawLightingPassNs;
		st.bucketHudNs += f.drawHudNs; st.bucketTailNs += f.tailFlushBackdropNs;
		st.bucketSwapNs += f.presentSwapNs; st.bucketDrawCalls += f.glDrawCalls;
		st.bucketVerts += f.glVertices; st.bucketCmdSub += f.cmdLogicalSubmitted;
		st.bucketCmdMerged += f.cmdMerged;
	}
	st.curFrame = {};
	const auto now = std::chrono::steady_clock::now();
	if (const double dt = std::chrono::duration<double>(now - st.bucketStart).count(); dt >= 1.0)
	{
		FlushBucket(dt, false);
		st.bucketStart = now;
	}
}

void EndScenario()
{
	auto& st = State();
	FlushBucket(std::chrono::duration<double>(std::chrono::steady_clock::now() - st.bucketStart).count(), true);
	LogLine(std::format("[PVZ-PERF] === FINAL AGGREGATE [{}] (updates={} frames={}) ===", st.tag, st.updates.size(), st.frames.size()));
#define LOG_U(n, m) LogMetric(n, st.updates, [](const auto& s) { return s.m; }, 1e-3)
#define LOG_F(n, m, sc) LogMetric(n, st.frames, [](const auto& s) { return s.m; }, sc)
	LOG_U("update_total_us", totalNs); LOG_U("update_plants_us", plantsNs);
	LOG_U("update_zombies_us", zombiesNs); LOG_U("update_projectiles_us", projectilesNs);
	LOG_U("update_effects_us", effectsNs);
	LOG_F("draw_total_us", drawTotalNs, 1e-3); LOG_F("draw_board_collect_sort_us", collectSortNs, 1e-3);
	LOG_F("render_sort_us", renderSortNs, 1e-3); LOG_F("draw_world_queue_us", drawWorldQueueNs, 1e-3);
	LOG_F("pre_light_flush_us", preLightFlushNs, 1e-3); LOG_F("draw_lighting_pass_us", drawLightingPassNs, 1e-3);
	LOG_F("draw_hud_us", drawHudNs, 1e-3); LOG_F("tail_flush_backdrop_us", tailFlushBackdropNs, 1e-3);
	LOG_F("present_swap_us", presentSwapNs, 1e-3);
	LOG_F("gl_draw_calls", glDrawCalls, 1.0); LOG_F("gl_vertices", glVertices, 1.0);
	LOG_F("gl_tex_binds", glTexBinds, 1.0); LOG_F("gl_blend_changes", glBlendChanges, 1.0);
	LOG_F("gl_scissor_changes", glScissorChanges, 1.0); LOG_F("gl_fbo_switches", glFboSwitches, 1.0);
	LOG_F("cmd_logical_submitted", cmdLogicalSubmitted, 1.0); LOG_F("cmd_merged", cmdMerged, 1.0);
	LOG_F("break_tex", breakTex, 1.0); LOG_F("break_blend", breakBlend, 1.0);
	LOG_F("break_uv_bounds", breakUvBounds, 1.0); LOG_F("break_sampler_sharpen", breakSamplerSharpen, 1.0);
	LOG_F("break_scissor", breakScissor, 1.0); LOG_F("break_prim_mode", breakPrimMode, 1.0);
	LOG_F("break_buffer_full", breakBufferFull, 1.0); LOG_F("break_explicit_flush", breakExplicitFlush, 1.0);
	LOG_F("reanim_group_calls", reanimGroupCalls, 1.0); LOG_F("reanim_tracks_scanned", reanimTracksScanned, 1.0);
	LOG_F("reanim_tracks_matched", reanimTracksMatched, 1.0); LOG_F("reanim_transforms_eval", reanimTransformsEval, 1.0);
	LOG_F("ent_plants", plants, 1.0); LOG_F("ent_zombies", zombies, 1.0);
	LOG_F("ent_explorers", explorers, 1.0); LOG_F("ent_lit_explorers", litExplorers, 1.0);
	LOG_F("ent_projectiles", projectiles, 1.0); LOG_F("ent_particles", particles, 1.0);
	LOG_F("ent_shockwaves", shockwaves, 1.0); LOG_F("ent_lightning_arcs", lightningArcs, 1.0);
#undef LOG_U
#undef LOG_F

	uint64_t sumSub = 0, sumMerged = 0, bTex = 0, bBlend = 0, bUv = 0, bSamp = 0, bScis = 0, bPrim = 0, bFull = 0, bFlush = 0;
	for (const auto& f : st.frames)
	{
		sumSub += f.cmdLogicalSubmitted; sumMerged += f.cmdMerged;
		bTex += f.breakTex; bBlend += f.breakBlend; bUv += f.breakUvBounds; bSamp += f.breakSamplerSharpen;
		bScis += f.breakScissor; bPrim += f.breakPrimMode; bFull += f.breakBufferFull; bFlush += f.breakExplicitFlush;
	}
	const uint64_t sumBreak = bTex + bBlend + bUv + bSamp + bScis + bPrim + bFull + bFlush;
	auto pct = [](uint64_t n, uint64_t d) { return d ? 100.0 * static_cast<double>(n) / static_cast<double>(d) : 0.0; };
	LogLine(std::format(
		"[PVZ-PERF] BATCH [{}] merge_rate={:.2f}% ({}/{}) | breaks={} tex={:.2f}% blend={:.2f}% uv={:.2f}% "
		"sampler={:.2f}% scissor={:.2f}% prim={:.2f}% full={:.2f}% flush={:.2f}%",
		st.tag, pct(sumMerged, sumSub), sumMerged, sumSub, sumBreak, pct(bTex, sumBreak), pct(bBlend, sumBreak),
		pct(bUv, sumBreak), pct(bSamp, sumBreak), pct(bScis, sumBreak), pct(bPrim, sumBreak), pct(bFull, sumBreak), pct(bFlush, sumBreak)));
	st.enabled = false;
	if (st.logFile) std::fflush(st.logFile);
}
} // namespace Sexy::PerfProbe

#endif
