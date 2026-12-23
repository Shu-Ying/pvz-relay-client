#include "Lawn/System/PerfBenchP4.h"

#if PVZ_PERF_PROBE

#include "LawnApp.h"
#include "Lawn/Board.h"
#include "Lawn/Plant.h"
#include "Lawn/Zombie.h"
#include "Lawn/Projectile.h"
#include "Lawn/Coin.h"
#include "Lawn/System/BattleLighting.h"
#include "Lawn/System/ExtensionPlants.h"
#include "Lawn/System/RelayPerks.h"
#include "Lawn/Widget/TitleScreen.h"
#include "SexyAppFramework/widget/WidgetManager.h"
#include "PvzpLib/EffectSystem.h"
#include "PvzpLib/PvzpParticle.h"
#include "PvzpLib/Reanimator.h"
#include "SexyAppFramework/Common.h"
#include "SexyAppFramework/FileSystem.h"
#include "SexyAppFramework/graphics/GLInterface.h"
#include <SDL3/SDL.h>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <string>
#include <string_view>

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

struct BenchState
{
	bool requested = false, active = false, sampling = false, hdLoaded = false, expectLogValue = false;
	bool exitPending = false, closeRequested = false, pendingPhaseAdvance = false;
	int phase = 0, ticks = 0;
	uint32_t rng = 9467u, spawnedSample = 0, explorersSpawnedSample = 0, arcsSpawnedSample = 0, shockwavesSpawnedSample = 0;
	size_t prevShockwaveCount = 0;
} gBench;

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
		StartScenario(app, 1);
		return;
	}
	if (gBench.pendingPhaseAdvance)
	{
		gBench.pendingPhaseAdvance = false;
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
} // namespace PerfBenchP4

#endif
