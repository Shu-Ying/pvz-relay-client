// Standalone Windows Release unit tests for PvZ2 Extension Maps (Batch 1).
#include "Lawn/System/EgyptSandstormSystem.h"
#include "Lawn/Board.h"
#include "Lawn/Plant.h"
#include "Lawn/Zombie.h"
#include "Lawn/Projectile.h"
#include "Lawn/Coin.h"
#include "Lawn/GridItem.h"
#include "Lawn/LawnMower.h"
#include "PvzpLib/Reanimator.h"
#include "Lawn/System/AugmentTest.h"
#include "Lawn/System/BattleLighting.h"
#include "Lawn/System/EgyptGravestoneSystem.h"
#include "Lawn/System/ExtensionPlants.h"
#include "Lawn/System/MapThemeManager.h"
#include "Lawn/System/RelaySyncV2.h"
#include "Lawn/System/ScoreModeRules.h"
#include "Lawn/System/WidescreenBush.h"
#include "SexyAppFramework/FileSystem.h"
#include "SexyAppFramework/graphics/Graphics.h"
#include "SexyAppFramework/imagelib/ImageLib.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "MapThemeTests failed at line %d: %s\n", __LINE__, #x); std::abort(); } } while (false)

// 1. Core 9 entity sizeof + GridItem offset baselines (zero bloat invariant)
static_assert(sizeof(Board) == 93952);
static_assert(sizeof(Plant) == 832);
static_assert(sizeof(Zombie) == 1136);
static_assert(sizeof(Projectile) == 616);
static_assert(sizeof(Coin) == 248);
static_assert(sizeof(GridItem) == 256);
static_assert(offsetof(GridItem, mVaseZombieSpawn) == 240);
static_assert(sizeof(LawnMower) == 80);
static_assert(sizeof(Reanimation) == 176);
static_assert(sizeof(ReanimatorTrackInstance) == 112);

static void TestWidescreenBushSuppression()
{
	// Classic Day/Night enable full bush
	const auto dayClassic = WidescreenBush::GetWidescreenBushProfile(
		{ BackgroundType::BACKGROUND_1_DAY, GameMode::GAMEMODE_ADVENTURE, false, false, 0 });
	CHECK(dayClassic.IsEnabled());
	CHECK(dayClassic.mode == WidescreenBush::BushMode::Full);

	const auto nightClassic = WidescreenBush::GetWidescreenBushProfile(
		{ BackgroundType::BACKGROUND_2_NIGHT, GameMode::GAMEMODE_ADVENTURE, false, false, 0 });
	CHECK(nightClassic.IsEnabled());
	CHECK(nightClassic.mode == WidescreenBush::BushMode::Full);

	// Any non-zero mapTheme disables bush (auto-enabling right-edge 35-frame fade-in)
	const auto dayEgypt = WidescreenBush::GetWidescreenBushProfile(
		{ BackgroundType::BACKGROUND_1_DAY, GameMode::GAMEMODE_ADVENTURE, false, false,
			MapThemeManager::ToUint8(MapTheme::AncientEgypt) });
	CHECK(!dayEgypt.IsEnabled());
	CHECK(dayEgypt.mode == WidescreenBush::BushMode::Disabled);

	const auto nightDarkAges = WidescreenBush::GetWidescreenBushProfile(
		{ BackgroundType::BACKGROUND_2_NIGHT, GameMode::GAMEMODE_ADVENTURE, false, false,
			MapThemeManager::ToUint8(MapTheme::DarkAges) });
	CHECK(!nightDarkAges.IsEnabled());
	CHECK(nightDarkAges.mode == WidescreenBush::BushMode::Disabled);

	const auto poolCustom = WidescreenBush::GetWidescreenBushProfile(
		{ BackgroundType::BACKGROUND_3_POOL, GameMode::GAMEMODE_ADVENTURE, false, false, 1 });
	CHECK(!poolCustom.IsEnabled());

	// BushController::Configure must detect mapTheme transitions on the same background
	WidescreenBush::BushController ctrl;
	ctrl.Configure({ BackgroundType::BACKGROUND_1_DAY, GameMode::GAMEMODE_ADVENTURE, false, false, 0 });
	CHECK(ctrl.mProfile.IsEnabled());
	ctrl.Configure({ BackgroundType::BACKGROUND_1_DAY, GameMode::GAMEMODE_ADVENTURE, false, false, 1 });
	CHECK(!ctrl.mProfile.IsEnabled());
	ctrl.Configure({ BackgroundType::BACKGROUND_1_DAY, GameMode::GAMEMODE_ADVENTURE, false, false, 0 });
	CHECK(ctrl.mProfile.IsEnabled());
	std::puts("TestWidescreenBushSuppression passed");
}

static void TestBattleLightingDarkAgesAndGuards()
{
	uint8_t r = 0, g = 0, b = 0;

	// Classic night and fog have separate high-contrast ambient colors.
	CHECK(BattleLightingFrame::GetLightmapAmbientColor(BackgroundType::BACKGROUND_2_NIGHT, 1.0f, r, g, b, 0));
	CHECK(r == 68 && g == 84 && b == 132);
	CHECK(BattleLightingFrame::GetLightmapAmbientColor(BackgroundType::BACKGROUND_4_FOG, 1.0f, r, g, b, 0));
	CHECK(r == 80 && g == 100 && b == 140);

	// Dark Ages dedicated ambient: (145, 148, 195)
	const uint8_t darkAges = MapThemeManager::ToUint8(MapTheme::DarkAges);
	CHECK(BattleLightingFrame::GetLightmapAmbientColor(BackgroundType::BACKGROUND_2_NIGHT, 1.0f, r, g, b, darkAges));
	CHECK(r == 145 && g == 148 && b == 195);

	// Fade interpolation midpoint: lerp(255, {145, 148, 195}, 0.5) = {200, 202, 225}
	CHECK(BattleLightingFrame::GetLightmapAmbientColor(BackgroundType::BACKGROUND_2_NIGHT, 0.5f, r, g, b, darkAges));
	CHECK(r == 200 && g == 202 && b == 225);

	// Ancient Egypt (Day) does not darken via lightmap
	const uint8_t egypt = MapThemeManager::ToUint8(MapTheme::AncientEgypt);
	CHECK(!BattleLightingFrame::GetLightmapAmbientColor(BackgroundType::BACKGROUND_1_DAY, 1.0f, r, g, b, egypt));
	CHECK(r == 255 && g == 255 && b == 255);

	// Boss retains its own ambient even if mapTheme is passed
	CHECK(BattleLightingFrame::GetLightmapAmbientColor(BackgroundType::BACKGROUND_6_BOSS, 1.0f, r, g, b, darkAges));
	CHECK(r == 115 && g == 130 && b == 175);

	// isLightning and isFullyDark guards remain intact
	CHECK(!BattleLightingFrame::ShouldUseLightmap(true, false, BackgroundType::BACKGROUND_2_NIGHT, true, false, false, 1.0f));
	CHECK(!BattleLightingFrame::ShouldUseLightmap(true, false, BackgroundType::BACKGROUND_2_NIGHT, false, true, false, 1.0f));
	CHECK(!BattleLightingFrame::ShouldUseLightmap(true, false, BackgroundType::BACKGROUND_2_NIGHT, false, false, true, 1.0f));
	CHECK(!BattleLightingFrame::ShouldUseLightmap(true, false, BackgroundType::BACKGROUND_1_DAY, false, false, false, 1.0f));

	// DrawEnvironmentTint safe no-op with null graphics or lightning/fully-dark guards
	BattleLightingFrame frame;
	frame.DrawEnvironmentTint(nullptr, BackgroundType::BACKGROUND_2_NIGHT, false, false, false, 1.0f, darkAges);
	frame.DrawEnvironmentTint(nullptr, BackgroundType::BACKGROUND_2_NIGHT, true, false, false, 1.0f, darkAges);
	frame.DrawEnvironmentTint(nullptr, BackgroundType::BACKGROUND_2_NIGHT, false, true, false, 1.0f, darkAges);
	std::puts("TestBattleLightingDarkAgesAndGuards passed");
}

static void TestAugmentTestMapMapping()
{
	CHECK(AugmentTestSetup::kMapCount == 7);
	for (int i = 0; i <= 4; ++i)
	{
		CHECK(AugmentTestSetup::BaseTerrainMap(i) == i);
		CHECK(AugmentTestSetup::MapThemeForIndex(i) == MapTheme::Classic);
	}
	CHECK(AugmentTestSetup::BaseTerrainMap(5) == 0);
	CHECK(AugmentTestSetup::MapThemeForIndex(5) == MapTheme::AncientEgypt);
	CHECK(AugmentTestSetup::BaseTerrainMap(6) == 1);
	CHECK(AugmentTestSetup::MapThemeForIndex(6) == MapTheme::DarkAges);
	// Out-of-range safely defaults to Day + Classic
	CHECK(AugmentTestSetup::BaseTerrainMap(-1) == 0);
	CHECK(AugmentTestSetup::BaseTerrainMap(99) == 0);
	CHECK(AugmentTestSetup::MapThemeForIndex(99) == MapTheme::Classic);

	// P2-3: Sandbox aligns 1:1 with server current_stage() mutator exclusions
	CHECK(AugmentTestSetup::EffectiveSandboxMapTheme(5, AugmentTestStage::Standard) == MapTheme::AncientEgypt);
	CHECK(AugmentTestSetup::EffectiveSandboxMapTheme(6, AugmentTestStage::Standard) == MapTheme::DarkAges);
	CHECK(AugmentTestSetup::EffectiveSandboxMapTheme(5, AugmentTestStage::LightningNight) == MapTheme::Classic);
	CHECK(AugmentTestSetup::EffectiveSandboxMapTheme(6, AugmentTestStage::LightningNight) == MapTheme::DarkAges);
	for (auto stage : { AugmentTestStage::WaterwayTracks, AugmentTestStage::FullPool, AugmentTestStage::BossZomboss, AugmentTestStage::Column })
	{
		CHECK(AugmentTestSetup::EffectiveSandboxMapTheme(5, stage) == MapTheme::Classic);
		CHECK(AugmentTestSetup::EffectiveSandboxMapTheme(6, stage) == MapTheme::Classic);
	}
	std::puts("TestAugmentTestMapMapping passed");
}

static void TestMapThemeManagerFallbackAndPak()
{
	// Metadata invariants
	const auto* egyptSpec = MapThemeManager::GetSpec(MapTheme::AncientEgypt);
	const auto* darkSpec = MapThemeManager::GetSpec(MapTheme::DarkAges);
	CHECK(egyptSpec != nullptr && egyptSpec->baseBackground == BackgroundType::BACKGROUND_1_DAY && egyptSpec->extSlot == 32);
	CHECK(darkSpec != nullptr && darkSpec->baseBackground == BackgroundType::BACKGROUND_2_NIGHT && darkSpec->extSlot == 33);
	CHECK(MapThemeManager::GetSpec(MapTheme::Classic) == nullptr);
	CHECK(MapThemeManager::IsCompatibleWithBackground(MapTheme::AncientEgypt, BackgroundType::BACKGROUND_1_DAY));
	CHECK(!MapThemeManager::IsCompatibleWithBackground(MapTheme::AncientEgypt, BackgroundType::BACKGROUND_2_NIGHT));
	CHECK(MapThemeManager::IsCompatibleWithBackground(MapTheme::DarkAges, BackgroundType::BACKGROUND_2_NIGHT));
	CHECK(!MapThemeManager::IsCompatibleWithBackground(MapTheme::DarkAges, BackgroundType::BACKGROUND_1_DAY));

	// Missing pak state (init with nonexistent resource dir)
	MapThemeManager::Reset();
	Sexy::SetResourceFolder("__nonexistent_ext_maps_dir__");
	ImageLib::InitHdOverrides(false);
	CHECK(MapThemeManager::IsThemeInstalled(MapTheme::Classic));
	CHECK(!MapThemeManager::IsThemeInstalled(MapTheme::AncientEgypt));
	CHECK(!MapThemeManager::IsThemeInstalled(MapTheme::DarkAges));
	CHECK(MapThemeManager::ThemeFingerprint(MapTheme::AncientEgypt) == 0);
	CHECK(MapThemeManager::ThemeFingerprint(MapTheme::DarkAges) == 0);

	MapThemeManager::SetActiveTheme(MapTheme::AncientEgypt);
	CHECK(MapThemeManager::ActiveTheme() == MapTheme::AncientEgypt);
	CHECK(MapThemeManager::EffectiveTheme(BackgroundType::BACKGROUND_1_DAY, true) == MapTheme::Classic);
	CHECK(!MapThemeManager::DrawBackdrop(nullptr, BackgroundType::BACKGROUND_1_DAY, MapTheme::AncientEgypt));

	// ExtensionPlants slot helpers & tail-zero trim when ext_maps.pak is absent
	CHECK(!ExtensionPlants::IsMapThemeSlot(0));
	CHECK(!ExtensionPlants::IsMapThemeSlot(31));
	CHECK(ExtensionPlants::IsMapThemeSlot(ExtensionPlants::AncientEgyptSlot));
	CHECK(ExtensionPlants::IsMapThemeSlot(ExtensionPlants::DarkAgesSlot));
	CHECK(ExtensionPlants::IsMapThemeSlot(63));
	CHECK(!ExtensionPlants::IsMapThemeSlot(64));
	{
		const auto absentVersions = ExtensionPlants::LocalVersions();
		CHECK(absentVersions.size() <= ExtensionPlants::AncientEgyptSlot);
	}

	// Real ext_maps.pak state (deployed in build/windows/Release/ext_maps.pak)
	if (std::filesystem::is_regular_file("Release/ext_maps.pak"))
	{
		Sexy::SetResourceFolder("Release");
		// Verify ext_maps.pak loads even when HD textures are disabled (theEnabled == false)
		ImageLib::InitHdOverrides(false);
		CHECK(ImageLib::HasExtMapAsset("ext_maps/ancient_egypt/"));
		CHECK(ImageLib::HasExtMapAsset("ext_maps/dark_ages/"));
		CHECK(!ImageLib::HasExtMapAsset("ext_maps/nonexistent/"));
		CHECK(MapThemeManager::IsThemeInstalled(MapTheme::AncientEgypt));
		CHECK(MapThemeManager::IsThemeInstalled(MapTheme::DarkAges));

		const uint64_t fpEgypt1 = MapThemeManager::ThemeFingerprint(MapTheme::AncientEgypt);
		const uint64_t fpEgypt2 = MapThemeManager::ThemeFingerprint(MapTheme::AncientEgypt);
		const uint64_t fpDark = MapThemeManager::ThemeFingerprint(MapTheme::DarkAges);
		CHECK(fpEgypt1 != 0 && fpEgypt1 == fpEgypt2);
		CHECK(fpDark == 0xf75f7828e74b0bbbULL && fpDark != fpEgypt1);
		CHECK(ImageLib::HasExtMapAsset("ext_maps/ancient_egypt/sandstorm/sandstorm_top.reanim"));
		CHECK(ImageLib::HasExtMapAsset("ext_maps/ancient_egypt/sandstorm/sounds/end_3.wav"));
		std::printf("Fingerprints verified: egypt=0x%016llx dark_ages=0x%016llx\n",
			static_cast<unsigned long long>(fpEgypt1), static_cast<unsigned long long>(fpDark));

		// Solo isolation: allowCustomTheme=false ALWAYS forces Classic
		MapThemeManager::SetActiveTheme(MapTheme::AncientEgypt);
		CHECK(MapThemeManager::EffectiveTheme(BackgroundType::BACKGROUND_1_DAY, false) == MapTheme::Classic);
		CHECK(MapThemeManager::EffectiveTheme(BackgroundType::BACKGROUND_1_DAY, true) == MapTheme::AncientEgypt);
		// Mismatched background falls back to Classic
		CHECK(MapThemeManager::EffectiveTheme(BackgroundType::BACKGROUND_2_NIGHT, true) == MapTheme::Classic);
		CHECK(!MapThemeManager::DrawBackdrop(nullptr, BackgroundType::BACKGROUND_2_NIGHT, MapTheme::AncientEgypt));
		// Null Graphics safely returns false
		CHECK(!MapThemeManager::DrawBackdrop(nullptr, BackgroundType::BACKGROUND_1_DAY, MapTheme::AncientEgypt));

		MapThemeManager::SetActiveTheme(MapTheme::DarkAges);
		CHECK(MapThemeManager::EffectiveTheme(BackgroundType::BACKGROUND_2_NIGHT, false) == MapTheme::Classic);
		CHECK(MapThemeManager::EffectiveTheme(BackgroundType::BACKGROUND_2_NIGHT, true) == MapTheme::DarkAges);
		CHECK(MapThemeManager::EffectiveTheme(BackgroundType::BACKGROUND_1_DAY, true) == MapTheme::Classic);

		// ExtensionPlants::LocalVersions populates slots 32 & 33 with matching fingerprints
		const auto presentVersions = ExtensionPlants::LocalVersions();
		CHECK(presentVersions.size() == ExtensionPlants::DarkAgesSlot + 1);
		CHECK(presentVersions[ExtensionPlants::AncientEgyptSlot] == fpEgypt1);
		CHECK(presentVersions[ExtensionPlants::DarkAgesSlot] == fpDark);

		// P1-1 & P2-4a regression: load failure latch must survive repeated SetActiveTheme(sameTheme) calls
		// and clear on theme switch or Reset().
		MapThemeManager::Reset();
		MapThemeManager::SetActiveTheme(MapTheme::AncientEgypt);
		CHECK(!MapThemeManager::IsLoadFailed(MapTheme::AncientEgypt));
		CHECK(!MapThemeManager::IsLoadFailed(MapTheme::DarkAges));
		Sexy::Graphics dummyG(nullptr);
		// With gSexyAppBase == nullptr in headless unit tests, LoadExtMapSlice fails and latches gLoadFailed.
		CHECK(!MapThemeManager::DrawBackdrop(&dummyG, BackgroundType::BACKGROUND_1_DAY, MapTheme::AncientEgypt));
		CHECK(MapThemeManager::IsLoadFailed(MapTheme::AncientEgypt));
		CHECK(!MapThemeManager::IsLoadFailed(MapTheme::DarkAges));
		CHECK(!MapThemeManager::IsLoadFailed(MapTheme::Classic));
		CHECK(MapThemeManager::EffectiveTheme(BackgroundType::BACKGROUND_1_DAY, true) == MapTheme::Classic);

		// Repeated per-frame SetActiveTheme(AncientEgypt) from UpdateRelayRoom() must NOT wipe gLoadFailed.
		for (int i = 0; i < 5; ++i)
		{
			MapThemeManager::SetActiveTheme(MapTheme::AncientEgypt);
			CHECK(MapThemeManager::IsLoadFailed(MapTheme::AncientEgypt));
			CHECK(MapThemeManager::EffectiveTheme(BackgroundType::BACKGROUND_1_DAY, true) == MapTheme::Classic);
		}

		// Switching to a different theme clears the previous theme's load failure latch.
		MapThemeManager::SetActiveTheme(MapTheme::DarkAges);
		CHECK(!MapThemeManager::IsLoadFailed(MapTheme::AncientEgypt));
		CHECK(MapThemeManager::EffectiveTheme(BackgroundType::BACKGROUND_2_NIGHT, true) == MapTheme::DarkAges);

		// Re-trigger failure on DarkAges and verify Reset() clears everything cleanly.
		CHECK(!MapThemeManager::DrawBackdrop(&dummyG, BackgroundType::BACKGROUND_2_NIGHT, MapTheme::DarkAges));
		CHECK(MapThemeManager::IsLoadFailed(MapTheme::DarkAges));
		MapThemeManager::Reset();
		CHECK(!MapThemeManager::IsLoadFailed(MapTheme::DarkAges));
		CHECK(MapThemeManager::ActiveTheme() == MapTheme::Classic);

		// Gravestone sprite loading failure must be isolated from backdrop gLoadFailed.
		CHECK(ImageLib::HasExtMapAsset("ext_maps/ancient_egypt/gravestone_0.png"));
		CHECK(ImageLib::HasExtMapAsset("ext_maps/ancient_egypt/gravestone_1.png"));
		CHECK(ImageLib::HasExtMapAsset("ext_maps/ancient_egypt/gravestone_2.png"));
		MapThemeManager::SetActiveTheme(MapTheme::AncientEgypt);
		CHECK(!MapThemeManager::IsLoadFailed(MapTheme::AncientEgypt));
		CHECK(MapThemeManager::GetGraveStoneImage(MapTheme::AncientEgypt, 0) == nullptr);
		CHECK(MapThemeManager::IsGraveStoneLoadFailed(MapTheme::AncientEgypt));
		CHECK(!MapThemeManager::IsLoadFailed(MapTheme::AncientEgypt));
		CHECK(MapThemeManager::EffectiveTheme(BackgroundType::BACKGROUND_1_DAY, true) == MapTheme::AncientEgypt);
		// P2-5: SetActiveTheme away from AncientEgypt must clear gravestone failed state even when gLoadedTheme == Classic.
		MapThemeManager::SetActiveTheme(MapTheme::Classic);
		CHECK(!MapThemeManager::IsGraveStoneLoadFailed(MapTheme::AncientEgypt));
		MapThemeManager::Reset();
		CHECK(!MapThemeManager::IsGraveStoneLoadFailed(MapTheme::AncientEgypt));
	}
	else
	{
		std::fprintf(stderr, "Expected Release/ext_maps.pak to be present for pak verification!\n");
		std::abort();
	}

	MapThemeManager::Reset();
	CHECK(MapThemeManager::ActiveTheme() == MapTheme::Classic);
	std::puts("TestMapThemeManagerFallbackAndPak passed");
}

static void TestEgyptBatchARulesAndSync()
{
	// 1. Tier valves: Race (Fast/Normal/HardEarly/HardLate/ExtremeEarly/ExtremeLate) & Score (P1-P4)
	const auto rFast = EgyptGravestoneSystem::ResolveTier(false, 0, 1, 0.0f);
	CHECK(rFast.initialCount == 5 && rFast.waveChancePercent == 50 && rFast.maxActive == 9 && rFast.hp == 350 && rFast.initialRowCap == 2);

	const auto rNorm = EgyptGravestoneSystem::ResolveTier(false, 1, 2, 0.33f);
	CHECK(rNorm.initialCount == 6 && rNorm.initialCountMax == 7 && rNorm.maxActive == 11 && rNorm.hp == 450 && rNorm.initialRowCap == 3);

	const auto rHardEarly = EgyptGravestoneSystem::ResolveTier(false, 2, 2, 0.25f);
	CHECK(rHardEarly.initialCount == 7 && rHardEarly.maxActive == 12 && rHardEarly.hp == 550);
	const auto rHardLate = EgyptGravestoneSystem::ResolveTier(false, 2, 3, 0.50f);
	CHECK(rHardLate.initialCount == 10 && rHardLate.maxActive == 14 && rHardLate.hp == 550);

	const auto rExtEarly = EgyptGravestoneSystem::ResolveTier(false, 3, 2, 0.20f);
	CHECK(rExtEarly.initialCount == 9 && rExtEarly.maxActive == 14 && rExtEarly.hp == 650);
	const auto rExtLate = EgyptGravestoneSystem::ResolveTier(false, 3, 4, 0.60f);
	CHECK(rExtLate.initialCount == 12 && rExtLate.maxActive == 16 && rExtLate.hp == 650);

	const auto sP1 = EgyptGravestoneSystem::ResolveTier(true, 0, 1, 0.0f);
	CHECK(sP1.initialCount == 5 && sP1.maxActive == 9 && sP1.hp == 350 && sP1.initialRowCap == 2);
	const auto sP2 = EgyptGravestoneSystem::ResolveTier(true, 0, 2, 0.33f);
	CHECK(sP2.initialCount == 7 && sP2.maxActive == 11 && sP2.hp == 450);
	const auto sP3 = EgyptGravestoneSystem::ResolveTier(true, 0, 3, 0.66f);
	CHECK(sP3.initialCount == 9 && sP3.maxActive == 13 && sP3.hp == 550);
	const auto sP4 = EgyptGravestoneSystem::ResolveTier(true, 0, 4, 1.0f);
	CHECK(sP4.initialCount == 11 && sP4.maxActive == 15 && sP4.hp == 650);

	// 2. 0.6x high-occupancy mutator scaling
	CHECK(EgyptGravestoneSystem::ApplyHighOccupancyScale(12, true, 0.6) == 7);
	CHECK(EgyptGravestoneSystem::ApplyHighOccupancyScale(16, true, 0.6) == 9);
	CHECK(EgyptGravestoneSystem::ApplyHighOccupancyScale(5, true, 0.6) == 3);
	CHECK(EgyptGravestoneSystem::ApplyHighOccupancyScale(12, false, 0.6) == 12);

	// 3. GridItem GraveStoneData rising vs settled & damage stage mapping
	GridItem classic{};
	classic.mGridItemType = GridItemType::GRIDITEM_GRAVESTONE;
	classic.mGridItemCounter = 100;
	CHECK(!classic.IsDestructibleGraveStone());
	CHECK(!classic.IsDestructibleGraveStoneActive());
	CHECK(!classic.IsNoSpawnGraveStone());
	CHECK(!classic.IsDestructibleObstacleActive());

	GridItem egypt{};
	egypt.mGridItemType = GridItemType::GRIDITEM_GRAVESTONE;
	egypt.mGridItemCounter = 50; // rising (< 100)
	egypt.mGraveStone = {};
	egypt.mGraveStone.mHp = 350;
	egypt.mGraveStone.mMaxHp = 350;
	egypt.mGraveStone.mVariant = GRAVE_VARIANT_ANCIENT_EGYPT;
	egypt.mGraveStone.mFlags = static_cast<uint8_t>(GRAVE_FLAG_DESTRUCTIBLE | GRAVE_FLAG_NO_ENDWAVE_SPAWN);
	CHECK(egypt.IsDestructibleGraveStone());
	CHECK(egypt.IsNoSpawnGraveStone());
	CHECK(!egypt.IsDestructibleGraveStoneActive()); // rising cannot be attacked / does not block
	egypt.mGridItemCounter = 100;
	CHECK(egypt.IsDestructibleGraveStoneActive());
	CHECK(egypt.IsDestructibleObstacleActive());
	CHECK(egypt.GetGraveStoneDamageStage() == 0);
	egypt.mGraveStone.mHp = 230; // ~65.7% -> stage 1
	CHECK(egypt.GetGraveStoneDamageStage() == 1);
	egypt.mGraveStone.mHp = 110; // ~31.4% -> stage 2
	CHECK(egypt.GetGraveStoneDamageStage() == 2);

	// 4. 10B GridOp bit-packing round-trip & vanilla compatibility
	const auto classicDec = RelaySyncV2::DecodeDestructibleGraveAux(static_cast<uint16_t>(GRIDITEM_STATE_GRAVESTONE_SPECIAL));
	CHECK(!classicDec.destructible);
	for (int stage = 0; stage <= 2; ++stage)
	{
		for (int rise : { 0, 1, 50, 100 })
		{
			for (bool flash : { false, true })
			{
				const uint16_t aux = RelaySyncV2::EncodeDestructibleGraveAux(
					RelaySyncV2::GridGraveWireEgyptDestructible, stage, rise, flash);
				const auto dec = RelaySyncV2::DecodeDestructibleGraveAux(aux);
				CHECK(dec.destructible);
				CHECK(dec.wireVariant == RelaySyncV2::GridGraveWireEgyptDestructible);
				CHECK(dec.damageStage == stage);
				CHECK(dec.riseCounter == rise);
				CHECK(dec.hitFlash == flash);
			}
		}
	}
	CHECK(RelaySyncV2::EncodeDestructibleGraveHpBp(350, 350) == 10000);
	CHECK(RelaySyncV2::EncodeDestructibleGraveHpBp(175, 350) == 5000);
	CHECK(RelaySyncV2::EncodeDestructibleGraveHpBp(0, 350) == 0);

	// 5. ScoreModeRules C++ Explorer 1.5x bias (18 -> 27) & P1 wave 1-3 guard
	CHECK(!ScoreModeRules::AllowedSpawn(0, 1, ZOMBIE_EXPLORER));
	CHECK(!ScoreModeRules::AllowedSpawn(0, 3, ZOMBIE_EXPLORER));
	CHECK(ScoreModeRules::AllowedSpawn(0, 4, ZOMBIE_EXPLORER));
	CHECK(ScoreModeRules::AllowedSpawn(1, 1, ZOMBIE_EXPLORER));

	const auto classicCands = ScoreModeRules::BuildStageCandidates(0, "", true, 0, 0);
	const auto egyptCands = ScoreModeRules::BuildStageCandidates(0, "", true, 0, 1);
	uint32_t wClassic = 0, wEgypt = 0;
	for (const auto& c : classicCands)
		if (c.spawn.kind == ZOMBIE_EXPLORER) wClassic = c.weight;
	for (const auto& c : egyptCands)
		if (c.spawn.kind == ZOMBIE_EXPLORER) wEgypt = c.weight;
	CHECK(wClassic == 18u);
	CHECK(wEgypt == 27u);

	// P1-4: GenerateStageWaves & GenerateRushTempZombies forward mapTheme and guard P1 waves 1-3 Explorer
	bool sawEgyptStageExplorer = false;
	for (uint64_t seed = 1; seed <= 32; ++seed)
	{
		const auto waves = ScoreModeRules::GenerateStageWaves(0, 0, "", true, seed, 1);
		CHECK(waves.size() == 8);
		for (size_t wi = 0; wi < waves.size(); ++wi)
		{
			for (const auto& sp : waves[wi])
			{
				if (wi < 3)
					CHECK(sp.kind != ZOMBIE_EXPLORER);
				else if (sp.kind == ZOMBIE_EXPLORER)
					sawEgyptStageExplorer = true;
			}
		}
		for (int w = 1; w <= 3; ++w)
		{
			const auto rush = ScoreModeRules::GenerateRushTempZombies(seed, 1, w, 0, 0, "", true, 1);
			for (const auto& sp : rush)
				CHECK(sp.kind != ZOMBIE_EXPLORER);
		}
	}
	CHECK(sawEgyptStageExplorer);

	std::puts("TestEgyptBatchARulesAndSync passed");
}

static void TestSandstormRenderRetry()
{
	using namespace EgyptSandstormSystem;
	int first = 0, second = 0;
	RenderFailure failed{123, &first};
	CHECK(failed.Blocks(123,&first));
	CHECK(!failed.Blocks(456,&first) && !failed.Blocks(123,&second));
	CHECK(!failed.Blocks(123,nullptr));
	ReleaseRenderCache();
	ReleaseRenderCache();
	CHECK(!Ready());
	const std::string path = "ext_maps/ancient_egypt/sandstorm/sandstorm_rear_sandstorm_back1.png";
	if (!std::filesystem::is_regular_file("Release/ext_maps.pak")) return;
	const auto installed = MapThemeManager::ThemeFingerprint(MapTheme::AncientEgypt);
	CHECK(installed && ImageLib::HasExtMapAsset(path));
	CHECK(!ImageLib::ExtensionImage(path));
	MapThemeManager::SetActiveTheme(MapTheme::AncientEgypt);
	Sexy::Graphics dummy(nullptr);
	CHECK(!MapThemeManager::DrawBackdrop(&dummy, BackgroundType::BACKGROUND_1_DAY, MapTheme::AncientEgypt));
	CHECK(MapThemeManager::IsLoadFailed(MapTheme::AncientEgypt));
	failed = {installed, &first};
	Sexy::SetResourceFolder("__nonexistent_ext_maps_dir__");
	ImageLib::InitHdOverrides(false);
	CHECK(!MapThemeManager::IsLoadFailed(MapTheme::AncientEgypt));
	const auto missing = MapThemeManager::ThemeFingerprint(MapTheme::AncientEgypt);
	CHECK(!missing && !failed.Blocks(missing, &first));
	failed = {missing, &first};
	Sexy::SetResourceFolder("Release");
	ImageLib::InitHdOverrides(false);
	const auto restored = MapThemeManager::ThemeFingerprint(MapTheme::AncientEgypt);
	CHECK(restored == installed && !failed.Blocks(restored, &first));
	MapThemeManager::Reset();
	CHECK(ImageLib::HasExtMapAsset(path) && !Ready());
	std::puts("TestSandstormRenderRetry passed");
}

static void TestSandstormRules()
{
	using namespace EgyptSandstormSystem;
	for (int i = 0; i < 8; ++i)
	{
		auto t = ActiveGameConfig::SandstormTier(i >= 4, i < 4 ? i : i - 3);
		const bool heavy = i == 2 || i == 3 || i >= 5;
		CHECK(Eligible(ZOMBIE_FOOTBALL, t, true) == heavy);
		CHECK(Eligible(ZOMBIE_EXPLORER, t, true) == heavy);
		CHECK(!Eligible(ZOMBIE_EXPLORER, t, false));
		for (auto k : {ZOMBIE_NORMAL,ZOMBIE_TRAFFIC_CONE,ZOMBIE_PAIL,ZOMBIE_POLEVAULTER,ZOMBIE_NEWSPAPER,ZOMBIE_DOOR})
			CHECK(Eligible(k,t,false));
		for (auto k : {ZOMBIE_GARGANTUAR,ZOMBIE_REDEYE_GARGANTUAR,ZOMBIE_DANCER,ZOMBIE_ZAMBONI,
			ZOMBIE_JACK_IN_THE_BOX,ZOMBIE_CATAPULT,ZOMBIE_BUNGEE,ZOMBIE_DIGGER,ZOMBIE_BALLOON,
			ZOMBIE_PUPPETEER,ZOMBIE_PUPPET,ZOMBIE_YETI,ZOMBIE_BOBSLED,ZOMBIE_BOSS})
			CHECK(!Eligible(k,t,true));
	}
	uint64_t a = 1, b = 1, c = 2;
	bool different = false;
	for (int i = 0; i < 500; ++i)
	{
		const int col = LandingColumn(a,i%2 != 0);
		CHECK(col >= 5 + i%2 && col <= 7);
		CHECK(col == LandingColumn(b,i%2 != 0));
		different |= col != LandingColumn(c,i%2 != 0);
	}
	CHECK(different);
	std::puts("TestSandstormRules passed");
}

int main()
{
	TestSandstormRules();
	TestWidescreenBushSuppression();
	TestBattleLightingDarkAgesAndGuards();
	TestAugmentTestMapMapping();
	TestMapThemeManagerFallbackAndPak();
	TestSandstormRenderRetry();
	TestEgyptBatchARulesAndSync();
	std::puts("MapThemeTests: all tests passed. 9 entity sizes verified.");
	return 0;
}
