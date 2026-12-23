#include "Lawn/System/PerfBenchP4.h"

#if PVZ_PERF_PROBE

#include "LawnApp.h"
#include "Lawn/Board.h"
#include "Lawn/Plant.h"
#include "Lawn/Zombie.h"
#include "Lawn/Projectile.h"
#include "Lawn/Coin.h"
#include "Lawn/GridItem.h"
#include "Lawn/LawnMower.h"
#include "Lawn/System/BattleLighting.h"
#include "Lawn/System/ExtensionPlants.h"
#include "Lawn/System/RelayPerks.h"
#include "Lawn/System/RelaySpectatorView.h"
#include "Lawn/System/RelaySyncEncoderV2.h"
#include "Lawn/System/RelaySyncReplicaV2.h"
#include "Lawn/Widget/TitleScreen.h"
#include "SexyAppFramework/widget/WidgetManager.h"
#include "PvzpLib/EffectSystem.h"
#include "PvzpLib/PvzpParticle.h"
#include "PvzpLib/Reanimator.h"
#include "SexyAppFramework/Common.h"
#include "SexyAppFramework/FileSystem.h"
#include "SexyAppFramework/graphics/GLInterface.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <string>
#include <string_view>
#include <vector>

namespace PerfBenchP4
{
namespace
{
constexpr int kWarmupTicks = 300, kSampleTicks = 1500, kTargetZombies = 115;

struct PlantSlot { int col, row; SeedType seed; };
constexpr PlantSlot kDefense[] = {
	{0, 0, SEED_WINTERMELON}, {0, 1, SEED_REPEATER}, {0, 2, SEED_THREEPEATER}, {0, 3, SEED_REPEATER}, {0, 4, SEED_WINTERMELON},
	{1, 0, SEED_REPEATER}, {1, 1, SEED_REPEATER}, {1, 2, SEED_REPEATER}, {1, 3, SEED_THREEPEATER}, {1, 4, SEED_REPEATER},
	{2, 0, SEED_THREEPEATER}, {2, 1, SEED_REPEATER}, {2, 2, SEED_PLANTERN}, {2, 3, SEED_REPEATER}, {2, 4, SEED_THREEPEATER},
	{3, 0, SEED_TORCHWOOD}, {3, 1, SEED_TORCHWOOD}, {3, 2, SEED_TORCHWOOD}, {3, 3, SEED_TORCHWOOD}, {3, 4, SEED_TORCHWOOD},
	{4, 0, SEED_LIGHTNING_REED}, {4, 1, SEED_LIGHTNING_REED}, {4, 2, SEED_LIGHTNING_REED}, {4, 3, SEED_LIGHTNING_REED}, {4, 4, SEED_LIGHTNING_REED},
	{5, 0, SEED_GLOOMSHROOM}, {5, 1, SEED_TALLNUT}, {5, 2, SEED_GLOOMSHROOM}, {5, 3, SEED_TALLNUT}, {5, 4, SEED_GLOOMSHROOM},
	{5, 0, SEED_PUMPKINSHELL}, {5, 1, SEED_PUMPKINSHELL}, {5, 2, SEED_PUMPKINSHELL}, {5, 3, SEED_PUMPKINSHELL}, {5, 4, SEED_PUMPKINSHELL},
};

struct SyncStreamStats
{
	std::vector<size_t> iframeRaw, iframeWire;
	std::vector<size_t> pframeRaw, pframeWire;
	std::vector<uint64_t> captureUs, encodeUs;
	size_t totalRaw = 0, totalWire = 0, totalFrames = 0, mtuHits = 0;

	void Reset()
	{
		iframeRaw.clear(); iframeWire.clear();
		pframeRaw.clear(); pframeWire.clear();
		captureUs.clear(); encodeUs.clear();
		totalRaw = totalWire = totalFrames = mtuHits = 0;
	}

	void Record(bool isIFrame, size_t rawB, size_t wireB, uint64_t capUs, uint64_t encUs)
	{
		if (isIFrame) { iframeRaw.push_back(rawB); iframeWire.push_back(wireB); }
		else { pframeRaw.push_back(rawB); pframeWire.push_back(wireB); }
		captureUs.push_back(capUs);
		encodeUs.push_back(encUs);
		totalRaw += rawB;
		totalWire += wireB;
		++totalFrames;
		if (wireB <= 1200) ++mtuHits;
	}

	static double MeanSize(const std::vector<size_t>& v)
	{
		if (v.empty()) return 0.0;
		double s = 0.0;
		for (size_t x : v) s += static_cast<double>(x);
		return s / static_cast<double>(v.size());
	}
	static size_t PctSize(std::vector<size_t> v, double p)
	{
		if (v.empty()) return 0;
		std::sort(v.begin(), v.end());
		const size_t idx = std::min(v.size() - 1, static_cast<size_t>(p * static_cast<double>(v.size() - 1)));
		return v[idx];
	}
	static double MeanU64(const std::vector<uint64_t>& v)
	{
		if (v.empty()) return 0.0;
		double s = 0.0;
		for (uint64_t x : v) s += static_cast<double>(x);
		return s / static_cast<double>(v.size());
	}
	static uint64_t PctU64(std::vector<uint64_t> v, double p)
	{
		if (v.empty()) return 0;
		std::sort(v.begin(), v.end());
		const size_t idx = std::min(v.size() - 1, static_cast<size_t>(p * static_cast<double>(v.size() - 1)));
		return v[idx];
	}
};

struct BenchState
{
	bool requested = false, syncV2Bench = false, replicaBench = false, active = false, sampling = false, hdLoaded = false, expectLogValue = false;
	bool exitPending = false, closeRequested = false, pendingPhaseAdvance = false;
	int phase = 0, ticks = 0;
	uint32_t rng = 9467u, spawnedSample = 0, explorersSpawnedSample = 0, arcsSpawnedSample = 0, shockwavesSpawnedSample = 0;
	size_t prevShockwaveCount = 0;

	RelaySyncV2::RelaySyncEncoderV2 syncEnc;
	RelaySyncV2::RelaySyncClosureVerifierV2 syncVerifier;
	RelaySyncV2::ReplicaHubV2 replicaHub;
	std::vector<uint64_t> replicaStepUs, replicaDrawUs;
	uint64_t replicaLastStepMs = 0;
	bool liveCoinClosureOk = false;
	SyncStreamStats v2_20hz, v2_30hz, v37_30hz, coop_30hz, coop_60hz;
	FILE* wireDumpFile = nullptr;
	uint32_t v37Seq = 0, coop30Seq = 0, coop60Seq = 0;
	std::shared_ptr<RelaySpectatorView::RawSpectatorCapture> v37Raw;
} gBench;

void OpenWireDump()
{
	if (gBench.wireDumpFile) { std::fclose(gBench.wireDumpFile); gBench.wireDumpFile = nullptr; }
	std::filesystem::path dir;
#ifdef _WIN32
	if (const char* base = SDL_GetBasePath(); base && *base) dir = Sexy::PathFromU8(base);
#endif
	const auto path = dir.empty() ? std::filesystem::path("perf_p4_sync_v2_20hz.bin") : (dir / "perf_p4_sync_v2_20hz.bin");
	gBench.wireDumpFile = Sexy::OpenDiskFile(path, "wb");
}

void WriteWireDumpFrame(const std::vector<uint8_t>& wire)
{
	if (!gBench.wireDumpFile || wire.empty()) return;
	const uint32_t len = static_cast<uint32_t>(wire.size());
	uint8_t hdr[4] = {
		static_cast<uint8_t>(len & 0xFFu),
		static_cast<uint8_t>((len >> 8) & 0xFFu),
		static_cast<uint8_t>((len >> 16) & 0xFFu),
		static_cast<uint8_t>((len >> 24) & 0xFFu)
	};
	std::fwrite(hdr, 1, 4, gBench.wireDumpFile);
	std::fwrite(wire.data(), 1, wire.size(), gBench.wireDumpFile);
}

void LogSyncStreamSummary(std::string_view label, const SyncStreamStats& st, double durationSec)
{
	const double kbps = (static_cast<double>(st.totalWire) / 1024.0) / durationSec;
	const double mbps = (static_cast<double>(st.totalWire) * 8.0 / 1'000'000.0) / durationSec;
	const double mtuPct = st.totalFrames ? (100.0 * static_cast<double>(st.mtuHits) / static_cast<double>(st.totalFrames)) : 0.0;
	Sexy::PerfProbe::LogLine(std::format(
		"[PVZ-SYNCV2] STREAM name={} frames={} iframes={} pframes={} "
		"i_raw_mean={:.1f} i_raw_max={} i_wire_mean={:.1f} i_wire_max={} "
		"p_raw_mean={:.1f} p_wire_mean={:.1f} p_wire_p50={} p_wire_p95={} p_wire_max={} "
		"mtu_hit_pct={:.2f}% total_wire_bytes={} kib_per_sec={:.2f} mbps={:.4f} "
		"cap_us_mean={:.1f} cap_us_p95={} enc_us_mean={:.1f} enc_us_p95={}",
		label, st.totalFrames, st.iframeWire.size(), st.pframeWire.size(),
		SyncStreamStats::MeanSize(st.iframeRaw), SyncStreamStats::PctSize(st.iframeRaw, 1.0),
		SyncStreamStats::MeanSize(st.iframeWire), SyncStreamStats::PctSize(st.iframeWire, 1.0),
		SyncStreamStats::MeanSize(st.pframeRaw), SyncStreamStats::MeanSize(st.pframeWire),
		SyncStreamStats::PctSize(st.pframeWire, 0.50), SyncStreamStats::PctSize(st.pframeWire, 0.95),
		SyncStreamStats::PctSize(st.pframeWire, 1.0),
		mtuPct, st.totalWire, kbps, mbps,
		SyncStreamStats::MeanU64(st.captureUs), SyncStreamStats::PctU64(st.captureUs, 0.95),
		SyncStreamStats::MeanU64(st.encodeUs), SyncStreamStats::PctU64(st.encodeUs, 0.95)));
}

void LogClosureReport(std::string_view label, const RelaySyncV2::ClosureReport& r)
{
	Sexy::PerfProbe::LogLine(std::format(
		"[PVZ-SYNCV2] CLOSURE name={} zero_drift={} frames={} iframes={} pframes={} closures_checked={} "
		"entities(p_sp={} p_rm={} z_sp={} z_rm={} pr_sp={} pr_mod={} pr_imp={} loot_sp={} loot_gn={} grid={} fx={}) "
		"errors(decode={} causal={} ghost={} missing={} plant_fld={} zombie_armor={} zombie_elem={} zombie_track={})",
		label, r.IsZeroDrift() ? 1 : 0, r.framesVerified, r.iframesVerified, r.pframesVerified, r.gopClosuresChecked,
		r.totalPlantSpawns, r.totalPlantRemoves, r.totalZombieSpawns, r.totalZombieRemoves,
		r.totalProjSpawns, r.totalProjModifies, r.totalProjImpacts, r.totalLootSpawns, r.totalLootGones,
		r.totalGridOps, r.totalFxEvents,
		r.decodeErrors, r.causalBreaks, r.ghostEntities, r.missingEntities,
		r.plantFieldMismatches, r.zombieArmorMismatches, r.zombieElementMismatches, r.zombieTrackMismatches));
}

uint32_t NextRand() { gBench.rng = gBench.rng * 1664525u + 1013904223u; return gBench.rng; }

int CountExtPakEntries()
{
	auto countOne = [](const std::filesystem::path& path) -> int {
		FILE* f = Sexy::OpenDiskFile(path, "rb");
		if (!f) return -1;
		auto rx = [&](void* d, size_t n) {
			if (std::fread(d, 1, n, f) != n) return false;
			for (size_t i = 0; i < n; ++i) static_cast<uint8_t*>(d)[i] ^= 0xF7;
			return true;
		};
		uint32_t hdr[2]{};
		int cnt = -1;
		if (rx(hdr, sizeof(hdr)) && Sexy::FromLE32(hdr[0]) == 0xBAC04AC0u && hdr[1] == 0u)
		{
			cnt = 0;
			for (;;)
			{
				uint8_t fl = 0, nl = 0; char nm[256]; uint32_t sz = 0; uint64_t ts = 0;
				if (!rx(&fl, 1)) { cnt = -1; break; }
				if (fl & 0x80) break;
				if (!rx(&nl, 1) || nl == 0 || !rx(nm, nl) || !rx(&sz, 4) || !rx(&ts, 8)) { cnt = -1; break; }
				++cnt;
			}
		}
		std::fclose(f);
		return cnt;
	};
#ifdef _WIN32
	if (const char* base = SDL_GetBasePath(); base && *base)
		if (int n = countOne(Sexy::PathFromU8(base) / "ext_plants.pak"); n >= 0) return n;
#endif
	if (int n = countOne(Sexy::PathFromU8(Sexy::GetResourceFolder()) / "ext_plants.pak"); n >= 0) return n;
	return 0;
}

void SpawnOneZombie(Board& board, bool inSample)
{
	const int row = static_cast<int>(NextRand() % 5u);
	const uint32_t r = NextRand() % 100u;
	ZombieSpawn sp =
		r < 24u ? ZombieSpawn{ZOMBIE_EXPLORER, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE} :
		r < 42u ? ZombieSpawn{ZOMBIE_FOOTBALL, HELMTYPE_NONE, HELMTYPE_TRAFFIC_CONE, SHIELDTYPE_NONE} :
		r < 62u ? ZombieSpawn{ZOMBIE_PAIL, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_DOOR} :
		r < 78u ? ZombieSpawn{ZOMBIE_DOOR, HELMTYPE_TRAFFIC_CONE, HELMTYPE_NONE, SHIELDTYPE_NONE} :
		r < 90u ? ZombieSpawn{ZOMBIE_TRAFFIC_CONE, HELMTYPE_NONE, HELMTYPE_PAIL, SHIELDTYPE_NONE} :
		          ZombieSpawn{ZOMBIE_NEWSPAPER, HELMTYPE_TRAFFIC_CONE, HELMTYPE_NONE, SHIELDTYPE_NONE};
	if (Zombie* z = sp.HasArmor() ? board.AddZombieInRow(sp, row, 0) : board.AddZombieInRow(sp.kind, row, 0))
	{
		z->mPosX = 700.0f + static_cast<float>(NextRand() % 221u);
		if (inSample) { ++gBench.spawnedSample; if (sp.kind == ZOMBIE_EXPLORER) ++gBench.explorersSpawnedSample; }
	}
}

void EnsureDefense(Board& board)
{
	bool present[std::size(kDefense)]{};
	for (Plant* p : board.mPlants)
	{
		if (!p || p->mDead) continue;
		p->mPlantHealth = p->mPlantMaxHealth;
		if (p->mArmorMaxHealth > 0) p->mArmorHealth = p->mArmorMaxHealth;
		p->mBurnAshTimer = 0;
		for (size_t i = 0; i < std::size(kDefense); ++i)
			if (p->mPlantCol == kDefense[i].col && p->mRow == kDefense[i].row && p->mSeedType == kDefense[i].seed) present[i] = true;
	}
	board.mPlantElements.clear();
	for (size_t i = 0; i < std::size(kDefense); ++i)
		if (!present[i]) board.AddPlant(kDefense[i].col, kDefense[i].row, kDefense[i].seed, SEED_NONE, false, false, 3);
}

void KeepWindowForeground(LawnApp& app)
{
	if (SDL_Window* w = app.mWindow.get())
	{
		SDL_ShowWindow(w);
		SDL_RestoreWindow(w);
		SDL_RaiseWindow(w);
	}
}

void StartScenario(LawnApp& app, int scenarioPhase)
{
	KeepWindowForeground(app);
	gBench.phase = scenarioPhase; gBench.ticks = 0; gBench.sampling = false; gBench.rng = 9467u;
	gBench.pendingPhaseAdvance = false; Sexy::PerfProbe::State().enabled = false;
	gBench.spawnedSample = gBench.explorersSpawnedSample = gBench.arcsSpawnedSample = gBench.shockwavesSpawnedSample = 0;
	gBench.prevShockwaveCount = 0;

	app.mClientSettings.mLightingMode = (scenarioPhase == 1) ? ClientSettings::LightingMode::Off : ClientSettings::LightingMode::Full;
	app.mClientSettings.mReduceHighWaveEffects = false;
	BattleLightingFrame::ResetPerfHysteresis();

	app.mAugmentTest = {};
	app.mAugmentTest.map = 1; app.mAugmentTest.runMode = AugmentTestRunMode::Score; app.mAugmentTest.scoreStageIndex = 4;
	app.mAugmentTest.stage = AugmentTestStage::Standard; app.mAugmentTest.stars = 3; app.mAugmentTest.sun = 9990;
	app.mAugmentTest.deployMowers = false; app.mAugmentTest.autoWaves = false; app.mAugmentTest.noSeedCooldown = true;
	app.mAugmentTest.seeds = {SEED_WINTERMELON, SEED_REPEATER, SEED_THREEPEATER, SEED_TORCHWOOD,
		SEED_LIGHTNING_REED, SEED_GLOOMSHROOM, SEED_PLANTERN, SEED_TALLNUT, SEED_PUMPKINSHELL};
	constexpr std::string_view kPerks[] = {"family-pea-barrage", "family-lobber-meteor-rain", "family-mushroom-spore-burst", "haste", "intensity"};
	for (std::string_view id : kPerks)
		for (const auto& def : GetRelayPerkDefinitions())
			if (def.id == id) app.mAugmentTest.perks.push_back({&def, RelayPerkQuality::Prismatic, 1});

	app.StartAugmentTest(false);
	if (!app.mBoard) return;
	const bool sandboxOk = app.mAugmentTestActive && app.IsAugmentTestLootBlocked() && !app.mRelay;
	Sexy::PerfProbe::LogLine(std::format("[PVZ-PERF] SCENARIO [{}] lighting={} perks={} sandbox_ok={}",
		scenarioPhase == 1 ? "A" : "B", scenarioPhase == 1 ? "Off" : "Full", app.GetRelayPerks().HeldPerks().size(), sandboxOk ? 1 : 0));
	for (const auto& slot : kDefense) Plant::PreloadPlantResources(slot.seed);
	for (ZombieType zt : {ZOMBIE_EXPLORER, ZOMBIE_FOOTBALL, ZOMBIE_PAIL, ZOMBIE_DOOR, ZOMBIE_TRAFFIC_CONE, ZOMBIE_NEWSPAPER})
		Zombie::PreloadZombieResources(zt);
	EnsureDefense(*app.mBoard);
	for (int i = 0; i < kTargetZombies; ++i) SpawnOneZombie(*app.mBoard, false);
}
} // namespace

bool HandleCmdLineParam(std::string_view param, std::string_view value)
{
	if (gBench.expectLogValue)
	{
		gBench.expectLogValue = false;
		if (!param.empty() && param[0] != '-')
		{
			Sexy::PerfProbe::State().logName = std::string(param);
			return true;
		}
	}
	if (param == "-perf-bench-p4") { gBench.requested = true; return true; }
	if (param == "-perf-bench-sync-v2") { gBench.requested = true; gBench.syncV2Bench = true; return true; }
	if (param == "-perf-bench-replica-p4") { gBench.requested = true; gBench.replicaBench = true; return true; }
	if (param == "-perf-no-merge") { Sexy::PerfProbe::State().mergeEnabled = false; return true; }
	if (param == "-perf-no-atlas") { Sexy::PerfProbe::State().atlasEnabled = false; return true; }
	if (param == "-perf-no-reanim-bucket") { Sexy::PerfProbe::State().reanimBucketEnabled = false; return true; }
	if (param == "-perf-log")
	{
		if (!value.empty()) Sexy::PerfProbe::State().logName = std::string(value);
		else gBench.expectLogValue = true;
		return true;
	}
	return false;
}

void SetHdPackLoaded(bool loaded) { gBench.hdLoaded = loaded; }
bool IsRequested() { return gBench.requested; }

void OnAppUpdate(LawnApp& app)
{
	if (!gBench.requested) return;
	if (gBench.exitPending)
	{
		if (!gBench.closeRequested) { gBench.closeRequested = true; app.CloseRequestAsync(); }
		return;
	}
	if (!app.mLoaded) return;
	if (gBench.phase == 0)
	{
		SDL_DisableScreenSaver();
		KeepWindowForeground(app);
		Sexy::PerfProbe::OpenLog(Sexy::PerfProbe::State().logName);
		const int v = SDL_GetVersion(), extN = CountExtPakEntries();
		const bool lrOk = ExtensionPlants::Available(SEED_LIGHTNING_REED), exOk = ExtensionPlants::ExplorerAvailable();
		Sexy::PerfProbe::LogLine(std::format(
			"[PVZ-PERF] HEADER config={} sdl={}.{}.{} merge={} atlas={} reanim_bucket={} sizeof_reanim={} sizeof_track={} hd_pak={} ext_plants_entries={} lightning_reed={} explorer={} "
			"perks=family-pea-barrage,family-lobber-meteor-rain,family-mushroom-spore-burst,haste:prismatic,intensity:prismatic",
#ifdef NDEBUG
			"Release",
#else
			"Debug",
#endif
			SDL_VERSIONNUM_MAJOR(v), SDL_VERSIONNUM_MINOR(v), SDL_VERSIONNUM_MICRO(v),
			Sexy::PerfProbe::State().mergeEnabled ? "on" : "off",
			Sexy::PerfProbe::State().atlasEnabled ? "on" : "off",
			Sexy::PerfProbe::State().reanimBucketEnabled ? "on" : "off",
			sizeof(Reanimation), sizeof(ReanimatorTrackInstance),
			gBench.hdLoaded ? 1 : 0, extN, lrOk ? 1 : 0, exOk ? 1 : 0));
		if (gBench.syncV2Bench || gBench.replicaBench)
		{
			Sexy::PerfProbe::LogLine(std::format(
				"[PVZ-SYNCV2] SIZEOF Plant={} Zombie={} Projectile={} Coin={} GridItem={} LawnMower={} Board={}",
				sizeof(Plant), sizeof(Zombie), sizeof(Projectile), sizeof(Coin), sizeof(GridItem), sizeof(LawnMower), sizeof(Board)));
		}
		if (gBench.replicaBench)
		{
			const auto st = RelaySyncV2::RunReplicaSelfTests();
			Sexy::PerfProbe::LogLine(std::format("[PVZ-REPLICA] SELFTEST {}", st.summary));
		}
		if (!gBench.hdLoaded || !lrOk || !exOk)
		{
			Sexy::PerfProbe::LogLine(std::format("[PVZ-PERF] ERROR: REQUIRED_ASSETS_MISSING hd_pak={} ext_entries={} lightning_reed={} explorer={}",
				gBench.hdLoaded ? 1 : 0, extN, lrOk ? 1 : 0, exOk ? 1 : 0));
			Sexy::PerfProbe::CloseLog();
			std::exit(2);
			return;
		}
		if (app.mTitleScreen)
		{
			app.mWidgetManager->RemoveWidget(app.mTitleScreen.get());
			app.SafeDeleteWidget(app.mTitleScreen.release());
		}
		gBench.active = true;
		StartScenario(app, gBench.replicaBench ? 2 : 1);
		return;
	}
	if (gBench.pendingPhaseAdvance)
	{
		gBench.pendingPhaseAdvance = false;
		if (gBench.replicaBench)
		{
			Sexy::PerfProbe::EndScenario();
			const auto& rep = gBench.replicaHub.Seat(0);
			const auto& rst = rep.Stats();
			Sexy::PerfProbe::LogLine(std::format(
				"[PVZ-REPLICA] P4_FULL_LIGHTING frames_applied={} iframes={} pframes={} plants={} zombies={} projs={} loot={} "
				"step_us_mean={:.1f} step_us_p95={} draw_us_mean={:.1f} draw_us_p95={} live_coin_closure_ok={}",
				rst.framesApplied, rst.iframesApplied, rst.pframesApplied,
				rep.Plants().size(), rep.Zombies().size(), rep.Projectiles().size(), rep.Loot().size(),
				SyncStreamStats::MeanU64(gBench.replicaStepUs), SyncStreamStats::PctU64(gBench.replicaStepUs, 0.95),
				SyncStreamStats::MeanU64(gBench.replicaDrawUs), SyncStreamStats::PctU64(gBench.replicaDrawUs, 0.95),
				gBench.liveCoinClosureOk ? 1 : 0));
			RelaySyncV2::SetSyncV2CaptureActive(false);
			gBench.phase = 3; gBench.active = false;
			SDL_EnableScreenSaver();
			const bool ok = Sexy::PerfProbe::CloseLog();
			SDL_Log("[PVZ-REPLICA] benchmark complete, log_ok=%d", ok ? 1 : 0);
			gBench.exitPending = true;
			return;
		}
		if (gBench.syncV2Bench)
		{
			if (gBench.phase == 1)
			{
				if (gBench.wireDumpFile) { std::fclose(gBench.wireDumpFile); gBench.wireDumpFile = nullptr; }
				LogSyncStreamSummary("sync_v2_20hz", gBench.v2_20hz, 15.0);
				LogClosureReport("sync_v2_20hz", gBench.syncVerifier.Report());
				LogSyncStreamSummary("spectate_v37_30hz", gBench.v37_30hz, 15.0);
				LogSyncStreamSummary("coop_v9_30hz", gBench.coop_30hz, 15.0);
				LogSyncStreamSummary("coop_v9_60hz", gBench.coop_60hz, 15.0);
				RelaySyncV2::SetSyncV2CaptureActive(false);
				StartScenario(app, 2);
				return;
			}
			else
			{
				LogSyncStreamSummary("sync_v2_30hz", gBench.v2_30hz, 15.0);
				LogClosureReport("sync_v2_30hz", gBench.syncVerifier.Report());
				RelaySyncV2::SetSyncV2CaptureActive(false);
				gBench.phase = 3; gBench.active = false;
				SDL_EnableScreenSaver();
				const bool ok = Sexy::PerfProbe::CloseLog();
				SDL_Log("[PVZ-SYNCV2] benchmark complete, log_ok=%d", ok ? 1 : 0);
				gBench.exitPending = true;
				return;
			}
		}
		Sexy::PerfProbe::EndScenario();
		Sexy::PerfProbe::LogLine(std::format(
			"[PVZ-PERF] TRAJECTORY [{}] sample_ticks={} spawned={} explorers_spawned={} arcs_spawned={} shockwaves_spawned={}",
			gBench.phase == 1 ? "A" : "B", kSampleTicks, gBench.spawnedSample, gBench.explorersSpawnedSample,
			gBench.arcsSpawnedSample, gBench.shockwavesSpawnedSample));
		const auto aStats = Sexy::GLInterface::GetGpuAtlasStats();
		const double utilPct = aStats.mTotalPixels ? 100.0 * static_cast<double>(aStats.mUsedPixels) / static_cast<double>(aStats.mTotalPixels) : 0.0;
		const double vramMib = static_cast<double>(aStats.mVramBytes) / (1024.0 * 1024.0);
		Sexy::PerfProbe::LogLine(std::format(
			"[PVZ-PERF] ATLAS [{}] page_size={} highp_frag={} pages={}(lin={} near={}) sprites={}(hd2x={} sd1x={}) "
			"vram_mib={:.2f} util={:.2f}% excl(large={} repeat={} vol={} mutated={})",
			gBench.phase == 1 ? "A" : "B", aStats.mPageSize, aStats.mHighpFragSupported ? 1 : 0,
			aStats.mLinearPages + aStats.mNearestPages, aStats.mLinearPages, aStats.mNearestPages,
			aStats.mSpritesTotal, aStats.mSpritesHd2x, aStats.mSpritesSd1x, vramMib, utilPct,
			aStats.mExcludedTooLarge, aStats.mExcludedRepeat, aStats.mExcludedVolatile, aStats.mExcludedMutatedFallback));
		if (gBench.phase == 1) StartScenario(app, 2);
		else
		{
			gBench.phase = 3; gBench.active = false;
			SDL_EnableScreenSaver();
			const bool ok = Sexy::PerfProbe::CloseLog();
			SDL_Log("[PVZ-PERF] benchmark complete, log_ok=%d", ok ? 1 : 0);
			gBench.exitPending = true;
		}
	}
}

void OnBoardUpdateBegin(LawnApp&, Board& board)
{
	if (!gBench.active || gBench.pendingPhaseAdvance || gBench.sampling || gBench.ticks != kWarmupTicks) return;
	gBench.sampling = true;
	gBench.prevShockwaveCount = board.mPeaShockwaves.size();
	if (gBench.replicaBench)
	{
		gBench.syncEnc.ClearAll();
		gBench.syncEnc.Configure(0, true, 5, 40);
		gBench.syncEnc.ResetForNewEpoch(&board);
		gBench.replicaHub.ResetAll();
		gBench.replicaHub.Seat(0).SetCoopMode(true);
		gBench.replicaStepUs.clear();
		gBench.replicaDrawUs.clear();
		gBench.replicaLastStepMs = SDL_GetTicks();
		gBench.liveCoinClosureOk = false;
		board.AddCoin(360, 260, COIN_SUN, COIN_MOTION_COIN);
		RelaySyncV2::SetSyncV2CaptureActive(true);
		Sexy::PerfProbe::BeginScenario("REPLICA_B");
		return;
	}
	if (gBench.syncV2Bench)
	{
		gBench.syncEnc.ClearAll();
		gBench.syncVerifier.Reset();
		if (gBench.phase == 1)
		{
			gBench.v2_20hz.Reset();
			gBench.v37_30hz.Reset();
			gBench.coop_30hz.Reset();
			gBench.coop_60hz.Reset();
			gBench.v37Seq = gBench.coop30Seq = gBench.coop60Seq = 0;
			gBench.syncEnc.Configure(0, true, 5, 40);
			gBench.syncEnc.ResetForNewEpoch(&board);
			OpenWireDump();
		}
		else
		{
			gBench.v2_30hz.Reset();
			gBench.syncEnc.Configure(0, true, 3, 60);
			gBench.syncEnc.ResetForNewEpoch(&board);
		}
		RelaySyncV2::SetSyncV2CaptureActive(true);
		return;
	}
	Sexy::PerfProbe::BeginScenario(gBench.phase == 1 ? "A" : "B");
}

void OnBoardUpdateEnd(LawnApp&, Board& board)
{
	if (!gBench.active || gBench.pendingPhaseAdvance) return;
	BattleLightingFrame::ResetPerfHysteresis();
	board.mTestRoom.endlessRemainingMs = 150000; board.mScoreEndlessBatchCooldownMs = 60000;
	board.mScoreEndlessPeriodicMs = 0; board.mZombieCountDown = 60000;
	EnsureDefense(board);

	int liveZombies = 0;
	for (Zombie* z : board.mZombies)
	{
		if (!z || z->mDead) continue;
		if (z->mPosX < 120.0f) { z->DieNoLoot(); continue; }
		if (!z->IsDeadOrDying()) ++liveZombies;
	}
	for (int s = 0; s < 6 && liveZombies < kTargetZombies; ++s, ++liveZombies) SpawnOneZombie(board, gBench.sampling);
	if (gBench.sampling)
	{
		for (const auto& arc : board.mLightningArcs) if (arc.timer == arc.maxTimer) ++gBench.arcsSpawnedSample;
		if (board.mPeaShockwaves.size() > gBench.prevShockwaveCount)
			gBench.shockwavesSpawnedSample += static_cast<uint32_t>(board.mPeaShockwaves.size() - gBench.prevShockwaveCount);

		if (gBench.replicaBench)
		{
			const int sampleIdx = gBench.ticks - kWarmupTicks;
			const uint32_t boardTick = board.mMainCounter;
			if (sampleIdx % 5 == 0)
			{
				RelaySyncV2::RelaySyncHeaderV2 meta{};
				RelaySyncV2::SyncFramePayloadV2 payload{};
				uint64_t capUs = 0;
				if (gBench.syncEnc.CaptureSample(board, boardTick, true, meta, payload, capUs))
				{
					std::vector<uint8_t> wire;
					if (RelaySyncV2::EncodeSingleFrame(
							meta.IsIFrame(), true, meta.FxTier(), meta.SeatIndex(),
							meta.epoch_id, meta.frame_seq, meta.base_seq, meta.board_tick,
							payload, wire) == RelaySyncV2::DecodeError::Ok)
					{
						const uint64_t nowMs = SDL_GetTicks();
						gBench.replicaHub.RouteWirePacket(wire, nowMs, false);
						if (!gBench.liveCoinClosureOk)
						{
							std::vector<RelayCoopFrame::HotspotEntry> hs;
							gBench.replicaHub.Seat(0).BuildCoopHotspots(hs);
							for (const auto& h : hs)
							{
								if (h.action == static_cast<uint8_t>(RelayCoop::InputAction::PickUp))
								{
									const uint16_t netId = static_cast<uint16_t>(h.stableId);
									const uint32_t liveFullId = gBench.syncEnc.ResolveCoinDataArrayId(netId, boardTick);
									if (Coin* c = board.mCoins.DataArrayTryToGet(liveFullId); c && !c->mDead)
									{
										c->Die();
										gBench.liveCoinClosureOk = true;
										break;
									}
								}
							}
						}
					}
				}
			}
		}

		if (gBench.syncV2Bench)
		{
			const int sampleIdx = gBench.ticks - kWarmupTicks; // 0 .. 1499
			const uint32_t boardTick = board.mMainCounter;
			using Steady = std::chrono::steady_clock;

			if (gBench.phase == 1)
			{
				// 1) RelaySync v2 @ 20 Hz (5 ticks, GOP 40)
				if (sampleIdx % 5 == 0)
				{
					RelaySyncV2::RelaySyncHeaderV2 meta{};
					RelaySyncV2::SyncFramePayloadV2 payload{};
					uint64_t capUs = 0;
					if (gBench.syncEnc.CaptureSample(board, boardTick, true, meta, payload, capUs))
					{
						std::vector<uint8_t> wire;
						const auto t0 = Steady::now();
						const bool encOk = RelaySyncV2::EncodeSingleFrame(
							meta.IsIFrame(), true, meta.FxTier(), meta.SeatIndex(),
							meta.epoch_id, meta.frame_seq, meta.base_seq, meta.board_tick,
							payload, wire) == RelaySyncV2::DecodeError::Ok;
						const uint64_t encUs = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(Steady::now() - t0).count());
						if (encOk)
						{
							RelaySyncV2::RelaySyncHeaderV2 parsedHdr{};
							size_t rawBytes = wire.size();
							if (RelaySyncV2::ParseHeader(wire, parsedHdr) == RelaySyncV2::DecodeError::Ok)
								rawBytes = static_cast<size_t>(parsedHdr.raw_payload_len) + RelaySyncV2::HeaderSize;
							gBench.v2_20hz.Record(meta.IsIFrame(), rawBytes, wire.size(), capUs, encUs);
							WriteWireDumpFrame(wire);
							gBench.syncVerifier.VerifyWireFrame(wire);
							if (!meta.IsIFrame() && ((meta.frame_seq % 40u) == 0u || sampleIdx + 5 >= kSampleTicks))
							{
								RelaySyncV2::SyncFramePayloadV2 auth{};
								gBench.syncEnc.CaptureSameTickVerifyIFrame(board, boardTick, auth);
								gBench.syncVerifier.VerifySameTickClosure(auth);
							}
						}
					}
				}
				// 2) Legacy Spectate v37 @ 30 Hz (450 frames in 15.0s)
				const bool fire30 = (sampleIdx == 0) || (((sampleIdx + 1) * 30) / 100 != (sampleIdx * 30) / 100);
				if (fire30)
				{
					const auto tc0 = Steady::now();
					RelaySpectatorView::CaptureRaw(board, {}, gBench.v37Raw);
					const uint64_t capUs = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(Steady::now() - tc0).count());
					std::string outBytes;
					RelaySpectatorView::FrameStats st{};
					const auto te0 = Steady::now();
					RelaySpectatorView::EncodeRaw(*gBench.v37Raw, ++gBench.v37Seq, outBytes, st);
					const uint64_t encUs = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(Steady::now() - te0).count());
					gBench.v37_30hz.Record(false, st.rawBytes, outBytes.size(), capUs, encUs);

					// 3) Legacy Coop v9 @ 30 Hz
					const auto cc0 = Steady::now();
					auto coopRaw = RelaySpectatorView::CaptureCoopRaw(board, 1, ++gBench.coop30Seq, {});
					const uint64_t cCapUs = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(Steady::now() - cc0).count());
					RelaySpectatorView::CoopPackStats cSt{};
					const auto ce0 = Steady::now();
					auto coopWire = RelaySpectatorView::EncodeCoopRaw(coopRaw, &cSt);
					const uint64_t cEncUs = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(Steady::now() - ce0).count());
					gBench.coop_30hz.Record(false, cSt.rawBytes, coopWire.size(), cCapUs, cEncUs);
				}
				// 4) Legacy Coop v9 @ 60 Hz (900 frames in 15.0s)
				const bool fire60 = (sampleIdx == 0) || (((sampleIdx + 1) * 60) / 100 != (sampleIdx * 60) / 100);
				if (fire60)
				{
					const auto cc0 = Steady::now();
					auto coopRaw = RelaySpectatorView::CaptureCoopRaw(board, 1, ++gBench.coop60Seq, {});
					const uint64_t cCapUs = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(Steady::now() - cc0).count());
					RelaySpectatorView::CoopPackStats cSt{};
					const auto ce0 = Steady::now();
					auto coopWire = RelaySpectatorView::EncodeCoopRaw(coopRaw, &cSt);
					const uint64_t cEncUs = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(Steady::now() - ce0).count());
					gBench.coop_60hz.Record(false, cSt.rawBytes, coopWire.size(), cCapUs, cEncUs);
				}
			}
			else
			{
				// Phase 2: RelaySync v2 @ 30 Hz (450 frames in 15.0s, GOP 60)
				const bool fire30 = (sampleIdx == 0) || (((sampleIdx + 1) * 30) / 100 != (sampleIdx * 30) / 100);
				if (fire30)
				{
					RelaySyncV2::RelaySyncHeaderV2 meta{};
					RelaySyncV2::SyncFramePayloadV2 payload{};
					uint64_t capUs = 0;
					if (gBench.syncEnc.CaptureSample(board, boardTick, true, meta, payload, capUs))
					{
						std::vector<uint8_t> wire;
						const auto t0 = Steady::now();
						const bool encOk = RelaySyncV2::EncodeSingleFrame(
							meta.IsIFrame(), true, meta.FxTier(), meta.SeatIndex(),
							meta.epoch_id, meta.frame_seq, meta.base_seq, meta.board_tick,
							payload, wire) == RelaySyncV2::DecodeError::Ok;
						const uint64_t encUs = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(Steady::now() - t0).count());
						if (encOk)
						{
							RelaySyncV2::RelaySyncHeaderV2 parsedHdr{};
							size_t rawBytes = wire.size();
							if (RelaySyncV2::ParseHeader(wire, parsedHdr) == RelaySyncV2::DecodeError::Ok)
								rawBytes = static_cast<size_t>(parsedHdr.raw_payload_len) + RelaySyncV2::HeaderSize;
							gBench.v2_30hz.Record(meta.IsIFrame(), rawBytes, wire.size(), capUs, encUs);
							gBench.syncVerifier.VerifyWireFrame(wire);
							if (!meta.IsIFrame() && ((meta.frame_seq % 60u) == 0u || sampleIdx + 4 >= kSampleTicks))
							{
								RelaySyncV2::SyncFramePayloadV2 auth{};
								gBench.syncEnc.CaptureSameTickVerifyIFrame(board, boardTick, auth);
								gBench.syncVerifier.VerifySameTickClosure(auth);
							}
						}
					}
				}
			}
		}
	}
	gBench.prevShockwaveCount = board.mPeaShockwaves.size();
	if (++gBench.ticks >= kWarmupTicks + kSampleTicks) gBench.pendingPhaseAdvance = true;
}

void CaptureBoardSnapshot(Board& board)
{
	auto& st = Sexy::PerfProbe::State();
	if (!st.enabled) return;
	uint32_t p = 0, z = 0, ex = 0, litEx = 0, pr = 0, pt = 0, c = 0;
	for (Plant* x : board.mPlants) if (x && !x->mDead) ++p;
	for (Zombie* x : board.mZombies)
		if (x && !x->mDead && !x->IsDeadOrDying()) { ++z; if (x->mZombieType == ZOMBIE_EXPLORER) { ++ex; if (x->mExplorer.lit) ++litEx; } }
	for (Projectile* x : board.mProjectiles) if (x && !x->mDead) ++pr;
	for (Coin* x : board.mCoins) if (x && !x->mDead) ++c;
	if (board.mApp && board.mApp->mEffectSystem && board.mApp->mEffectSystem->mParticleHolder)
		for (PvzpParticleSystem* x : board.mApp->mEffectSystem->mParticleHolder->mParticleSystems) if (x && !x->mDead) ++pt;
	auto& f = st.curFrame;
	f.plants = p; f.zombies = z; f.explorers = ex; f.litExplorers = litEx; f.projectiles = pr; f.particles = pt; f.coins = c;
	f.shockwaves = static_cast<uint32_t>(board.mPeaShockwaves.size());
	f.lightningArcs = static_cast<uint32_t>(board.mLightningArcs.size());
}

bool DrawReplicaBenchOverlay(LawnApp& app, Sexy::Graphics* g)
{
	if (!gBench.replicaBench || !gBench.sampling)
		return false;
	auto& rep = gBench.replicaHub.Seat(0);
	if (!rep.HasValidState())
		return false;
	const uint64_t nowMs = SDL_GetTicks();
	const float dt = gBench.replicaLastStepMs
		? std::clamp(static_cast<float>(nowMs - gBench.replicaLastStepMs) / 1000.0f, 0.001f, 0.05f) : 0.016f;
	gBench.replicaLastStepMs = nowMs;
	using Steady = std::chrono::steady_clock;
	const auto ts0 = Steady::now();
	rep.StepSimulation(dt, nowMs);
	const uint64_t stepUs = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(Steady::now() - ts0).count());
	const auto td0 = Steady::now();
	rep.Draw(app, g, true, true, nullptr);
	const uint64_t drawUs = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(Steady::now() - td0).count());
	gBench.replicaStepUs.push_back(stepUs);
	gBench.replicaDrawUs.push_back(drawUs);
	return true;
}
} // namespace PerfBenchP4

#endif
