// Standalone Windows Release unit tests for PvZ2 Extension Maps (Batch 1).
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
#include "Lawn/System/ExtensionPlants.h"
#include "Lawn/System/MapThemeManager.h"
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

	// Vanilla Night unchanged: (115, 130, 175)
	CHECK(BattleLightingFrame::GetLightmapAmbientColor(BackgroundType::BACKGROUND_2_NIGHT, 1.0f, r, g, b, 0));
	CHECK(r == 115 && g == 130 && b == 175);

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

	// Boss stage stays vanilla Night ambient even if mapTheme is passed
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
		CHECK(fpDark != 0 && fpDark != fpEgypt1);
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

int main()
{
	TestWidescreenBushSuppression();
	TestBattleLightingDarkAgesAndGuards();
	TestAugmentTestMapMapping();
	TestMapThemeManagerFallbackAndPak();
	std::puts("MapThemeTests: all tests passed. 9 entity sizes verified.");
	return 0;
}
