// Standalone Windows Release unit tests for ext_zombies.pak (slots 6/7 split).
#include "Lawn/System/EgyptSandstormSystem.h"
#include "Lawn/System/ExtensionPlants.h"
#include "Lawn/System/MapThemeManager.h"
#include "Lawn/System/ScoreModeRules.h"
#include "LawnApp.h"
#include "PvzpLib/Reanimator.h"
#include "SexyAppFramework/FileSystem.h"
#include "SexyAppFramework/graphics/GLInterface.h"
#include "SexyAppFramework/graphics/MemoryImage.h"
#include "SexyAppFramework/imagelib/ImageLib.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "ExtZombiesTests failed at line %d: %s\n", __LINE__, #x); std::abort(); } } while (false)

static void CheckReanimBound(const std::string& path)
{
	ReanimatorDefinition def{};
	CHECK(ReanimationLoadDefinition(path, &def));
	CHECK(def.mTracks.count > 0 && def.mTracks.count < 192);
	int bound = 0;
	for (int i = 0; i < def.mTracks.count; ++i)
	{
		const auto& transforms = def.mTracks.tracks[i].mTransforms;
		CHECK(transforms.count > 0);
		for (int j = 0; j < transforms.count; ++j)
			if (transforms.mTransforms[j].mImage != nullptr)
				++bound;
	}
	CHECK(bound > 0);
	std::printf("Ext reanim loaded: %s (%d tracks, %d bound images)\n", path.c_str(), def.mTracks.count, bound);
	ReanimationFreeDefinition(&def);
}

static void TestMissingZombiesDegrade()
{
	Sexy::SetResourceFolder("__nonexistent_ext_zombies_dir__");
	ImageLib::InitHdOverrides(false);

	CHECK(!ImageLib::HasExtension("ext_zombies/explorer/ZombieExplorer.reanim"));
	CHECK(!ImageLib::HasExtension("ext_zombies/puppeteer/Puppeteer.reanim"));
	CHECK(!ImageLib::HasExtension(ExtensionPlants::TombRaiserBody));
	CHECK(!ImageLib::HasExtension(ExtensionPlants::ExplorerCard));
	CHECK(!ImageLib::HasExtension(ExtensionPlants::TombRaiserCard));
	CHECK(ExtensionPlants::GetExtZombieCardImage(ZOMBIE_EXPLORER) == nullptr);
	CHECK(ExtensionPlants::GetExtZombieCardImage(ZOMBIE_TOMB_RAISER) == nullptr);
	CHECK(ImageLib::ExtensionFingerprint("ext_zombies/explorer/") == 0);
	CHECK(ImageLib::ExtensionFingerprint("ext_zombies/puppeteer/") == 0);
	CHECK(ImageLib::ExtensionFingerprint("ext_zombies/tomb_raiser/") == 0);
	CHECK(ImageLib::ExtensionImage("ext_zombies/explorer/IMAGE_ZOMBIE_ZOMBIE_EXPLORER_ZOMBIE_EXPLORER_27X127.png") == nullptr);

	ExtensionPlants::roomVersions.reset();
	CHECK(!ExtensionPlants::ExplorerAvailable());
	CHECK(!ExtensionPlants::PuppeteerAvailable());
	CHECK(!ExtensionPlants::TombRaiserAvailable());

	ReanimatorDefinition def{};
	CHECK(!ReanimationLoadDefinition("ext_zombies/explorer/ZombieExplorer.reanim", &def));
	CHECK(!ReanimationLoadDefinition("ext_zombies/puppeteer/Puppeteer.reanim", &def));
	CHECK(!ReanimationLoadDefinition(ExtensionPlants::TombRaiserBody, &def));
	std::puts("TestMissingZombiesDegrade passed");
}

static void TestRealZombiesPack()
{
	Sexy::SetResourceFolder("Release");
	ImageLib::InitHdOverrides(false);

	// ext_zombies.pak loaded with streaming PNG/Reanim/WAV entries.
	CHECK(ImageLib::HasExtension("ext_zombies/explorer/ZombieExplorer.reanim"));
	CHECK(ImageLib::HasExtension("ext_zombies/explorer/ExplorerTorchProj.reanim"));
	CHECK(ImageLib::HasExtension("ext_zombies/explorer/sounds/burn_plant.wav"));
	CHECK(ImageLib::HasExtension(ExtensionPlants::ExplorerCard));
	CHECK(ImageLib::HasExtension("ext_zombies/puppeteer/Puppeteer.reanim"));
	CHECK(ImageLib::HasExtension("ext_zombies/puppeteer/Puppet.reanim"));
	CHECK(ImageLib::HasExtension(ExtensionPlants::TombRaiserBody));
	CHECK(ImageLib::HasExtension(ExtensionPlants::TombRaiserBone));
	CHECK(ImageLib::HasExtension(ExtensionPlants::TombRaiserCard));

	// Split removed the zombie directories from ext_plants.pak.
	CHECK(!ImageLib::HasExtension("ext_plants/explorer/ZombieExplorer.reanim"));
	CHECK(!ImageLib::HasExtension("ext_plants/puppeteer/Puppeteer.reanim"));

	// ext_plants.pak plants (including Solar Sage + Enlightened actor) untouched.
	CHECK(ImageLib::HasExtension("ext_plants/bloomerang/Bloomerang.reanim"));
	CHECK(ImageLib::HasExtension("ext_plants/snapdragon/Snapdragon.reanim"));
	CHECK(ImageLib::HasExtension("ext_plants/solarsage/Solarsage.reanim"));
	CHECK(ImageLib::HasExtension("ext_plants/solarsage/SolarsageEnlightened.reanim"));
	CHECK(ImageLib::HasExtension("ext_plants/solarsage/IMAGE_ZOMBIE_SOLARSAGE_ENLIGHTENED_SOLARSAGE_ENLIGHTENED_106X33.png"));

	// ext_maps.pak remains independent and unchanged.
	CHECK(ImageLib::HasExtMapAsset("ext_maps/ancient_egypt/"));
	CHECK(ImageLib::HasExtMapAsset("ext_maps/dark_ages/"));
	CHECK(ImageLib::HasExtMapAsset("ext_maps/ancient_egypt/sandstorm/sandstorm_top.reanim"));

	// Unified fingerprint routing by prefix.
	const uint64_t explorerFp = ImageLib::ExtensionFingerprint("ext_zombies/explorer/");
	const uint64_t puppeteerFp = ImageLib::ExtensionFingerprint("ext_zombies/puppeteer/");
	const uint64_t tombRaiserFp = ImageLib::ExtensionFingerprint("ext_zombies/tomb_raiser/");
	const uint64_t bloomerangFp = ImageLib::ExtensionFingerprint("ext_plants/bloomerang/");
	const uint64_t egyptFp = ImageLib::ExtensionFingerprint("ext_maps/ancient_egypt/");
	CHECK(explorerFp != 0 && puppeteerFp != 0 && tombRaiserFp != 0 && bloomerangFp != 0 && egyptFp != 0);
	CHECK(egyptFp == MapThemeManager::ThemeFingerprint(MapTheme::AncientEgypt));

	const auto versions = ExtensionPlants::LocalVersions();
	CHECK(versions.size() >= ExtensionPlants::TombRaiserSlot + 1);
	for (size_t i = 0; i <= ExtensionPlants::TombRaiserSlot; ++i)
		CHECK(versions[i] != 0);
	CHECK(versions[ExtensionPlants::ExplorerSlot] == explorerFp);
	CHECK(versions[ExtensionPlants::PuppeteerSlot] == puppeteerFp);
	CHECK(versions[ExtensionPlants::TombRaiserSlot] == tombRaiserFp);
	CHECK(versions[ExtensionPlants::Index(SEED_BLOOMERANG)] == bloomerangFp);
	CHECK(versions[ExtensionPlants::SnapdragonSlot] != 0);
	CHECK(versions[ExtensionPlants::SolarSageSlot] != 0);
	CHECK(versions[ExtensionPlants::AncientEgyptSlot] == egyptFp);

	ExtensionPlants::roomVersions.reset();
	CHECK(ExtensionPlants::ExplorerAvailable());
	CHECK(ExtensionPlants::PuppeteerAvailable());
	CHECK(ExtensionPlants::TombRaiserAvailable());
	auto withoutZombies = versions;
	withoutZombies[ExtensionPlants::ExplorerSlot] = 0;
	withoutZombies[ExtensionPlants::PuppeteerSlot] = 0;
	withoutZombies[ExtensionPlants::TombRaiserSlot] = 0;
	ExtensionPlants::roomVersions = withoutZombies;
	CHECK(!ExtensionPlants::ExplorerAvailable());
	CHECK(!ExtensionPlants::PuppeteerAvailable());
	CHECK(!ExtensionPlants::TombRaiserAvailable());
	ExtensionPlants::roomVersions = versions;
	CHECK(ExtensionPlants::ExplorerAvailable());
	CHECK(ExtensionPlants::PuppeteerAvailable());
	CHECK(ExtensionPlants::TombRaiserAvailable());
	ExtensionPlants::roomVersions.reset();

	// Streaming 2x texture descriptors expose logical dimensions without GL.
	const std::string explorerPng = "ext_zombies/explorer/IMAGE_ZOMBIE_ZOMBIE_EXPLORER_ZOMBIE_EXPLORER_27X127.png";
	auto* png = ImageLib::ExtensionImage(explorerPng);
	CHECK(png != nullptr);
	CHECK(png->mWidth == 27 && png->mHeight == 127);
	CHECK(png->mTextureSource.mRgbPath == explorerPng);
	CHECK(ImageLib::ExtensionImage(explorerPng) == png);
	auto* puppetPng = ImageLib::ExtensionImage("ext_zombies/puppeteer/Puppeteer_hat.png");
	CHECK(puppetPng != nullptr && puppetPng->mWidth == 99 && puppetPng->mHeight == 102);
	auto* bonePng = ImageLib::ExtensionImage("ext_zombies/tomb_raiser/IMAGE_ZOMBIE_ZOMBIE_EGYPT_TOMBRAISER_ZOMBIE_EGYPT_TOMBRAISER_31X62.png");
	CHECK(bonePng != nullptr && bonePng->mWidth == 31 && bonePng->mHeight == 62);
	auto* expCard = ExtensionPlants::GetExtZombieCardImage(ZOMBIE_EXPLORER);
	CHECK(expCard != nullptr && expCard->mWidth == 72 && expCard->mHeight == 72);
	auto* trCard = ExtensionPlants::GetExtZombieCardImage(ZOMBIE_TOMB_RAISER);
	CHECK(trCard != nullptr && trCard->mWidth == 72 && trCard->mHeight == 72);
	CHECK(ExtensionPlants::GetExtZombieCardImage(ZOMBIE_NORMAL) == nullptr);
	CHECK(ImageLib::ExtensionImage("ext_plants/explorer/IMAGE_ZOMBIE_ZOMBIE_EXPLORER_ZOMBIE_EXPLORER_27X127.png") == nullptr);

	// Streaming WAV + Reanim entry reads.
	const auto wav = ImageLib::ReadExtension("ext_zombies/explorer/sounds/burn_plant.wav");
	CHECK(wav.size() > 44 && wav.compare(0, 4, "RIFF") == 0);
	const auto xml = ImageLib::ReadExtension("ext_zombies/puppeteer/Puppeteer.reanim");
	CHECK(!xml.empty() && xml.find("<fps>") != std::string::npos);

	// Reanim XML still carries legacy ext_plants/ image paths inside migrated payloads;
	// Definition resolves them through the ext_zombies index and binds every texture.
	CheckReanimBound("ext_zombies/explorer/ExplorerTorchProj.reanim");
	CheckReanimBound("ext_zombies/explorer/ZombieExplorer.reanim");
	CheckReanimBound("ext_zombies/puppeteer/Puppeteer.reanim");
	CheckReanimBound("ext_zombies/puppeteer/Puppet.reanim");
	CheckReanimBound(ExtensionPlants::TombRaiserBody);
	CheckReanimBound(ExtensionPlants::TombRaiserBone);

	// Egypt slot 6 Explorer & slot 10 Tomb Raiser 1.5x weight + sandstorm whitelist zero-regression.
	const auto classicCands = ScoreModeRules::BuildStageCandidates(0, "", true, 0, 0, true);
	const auto egyptCands = ScoreModeRules::BuildStageCandidates(0, "", true, 0, 1, true);
	uint32_t wClassic = 0, wEgypt = 0, trClassic = 0, trEgypt = 0;
	for (const auto& c : classicCands)
	{
		if (c.spawn.kind == ZOMBIE_EXPLORER) wClassic = c.weight;
		if (c.spawn.kind == ZOMBIE_TOMB_RAISER) trClassic = c.weight;
	}
	for (const auto& c : egyptCands)
	{
		if (c.spawn.kind == ZOMBIE_EXPLORER) wEgypt = c.weight;
		if (c.spawn.kind == ZOMBIE_TOMB_RAISER) trEgypt = c.weight;
	}
	CHECK(wClassic == 18u && wEgypt == 27u);
	CHECK(trClassic > 0u && trEgypt > trClassic);
	for (int i = 0; i < 8; ++i)
	{
		const auto tier = ActiveGameConfig::SandstormTier(i >= 4, i < 4 ? i : i - 3);
		const bool heavy = i == 2 || i == 3 || i >= 5;
		CHECK(EgyptSandstormSystem::Eligible(ZOMBIE_EXPLORER, tier, true) == heavy);
		CHECK(!EgyptSandstormSystem::Eligible(ZOMBIE_EXPLORER, tier, false));
	}
	std::puts("TestRealZombiesPack passed");
}

static void TestPackIsolation()
{
	namespace fs = std::filesystem;
	const fs::path tmp = fs::temp_directory_path() / "pvz_ext_zombies_isolation";
	std::error_code ec;
	fs::remove_all(tmp, ec);
	fs::create_directories(tmp / "plants_only", ec);
	fs::create_directories(tmp / "zombies_only", ec);
	CHECK(!ec);
	fs::copy_file("Release/ext_plants.pak", tmp / "plants_only" / "ext_plants.pak", fs::copy_options::overwrite_existing, ec);
	CHECK(!ec);
	fs::copy_file("Release/ext_maps.pak", tmp / "plants_only" / "ext_maps.pak", fs::copy_options::overwrite_existing, ec);
	CHECK(!ec);
	fs::copy_file("Release/ext_zombies.pak", tmp / "zombies_only" / "ext_zombies.pak", fs::copy_options::overwrite_existing, ec);
	CHECK(!ec);

	Sexy::SetResourceFolder((tmp / "plants_only").generic_string());
	ImageLib::InitHdOverrides(false);
	CHECK(ImageLib::HasExtension("ext_plants/solarsage/SolarsageEnlightened.reanim"));
	CHECK(ImageLib::HasExtMapAsset("ext_maps/ancient_egypt/"));
	CHECK(!ImageLib::HasExtension("ext_zombies/explorer/ZombieExplorer.reanim"));
	CHECK(ImageLib::ExtensionFingerprint("ext_zombies/explorer/") == 0);
	CHECK(ImageLib::ExtensionFingerprint("ext_plants/solarsage/") != 0);
	CHECK(ImageLib::ExtensionFingerprint("ext_maps/ancient_egypt/") != 0);
	{
		const auto versions = ExtensionPlants::LocalVersions();
		CHECK(versions.size() > ExtensionPlants::AncientEgyptSlot);
		CHECK(versions[ExtensionPlants::SolarSageSlot] != 0);
		CHECK(versions[ExtensionPlants::ExplorerSlot] == 0);
		CHECK(versions[ExtensionPlants::PuppeteerSlot] == 0);
		CHECK(versions[ExtensionPlants::TombRaiserSlot] == 0);
		CHECK(versions[ExtensionPlants::AncientEgyptSlot] != 0);
	}

	Sexy::SetResourceFolder((tmp / "zombies_only").generic_string());
	ImageLib::InitHdOverrides(false);
	CHECK(ImageLib::HasExtension("ext_zombies/explorer/ZombieExplorer.reanim"));
	CHECK(ImageLib::HasExtension("ext_zombies/puppeteer/Puppet.reanim"));
	CHECK(ImageLib::HasExtension(ExtensionPlants::TombRaiserBody));
	CHECK(!ImageLib::HasExtension("ext_plants/bloomerang/Bloomerang.reanim"));
	CHECK(!ImageLib::HasExtension("ext_plants/solarsage/Solarsage.reanim"));
	CHECK(!ImageLib::HasExtMapAsset("ext_maps/ancient_egypt/"));
	CHECK(ImageLib::ExtensionFingerprint("ext_plants/bloomerang/") == 0);
	CHECK(ImageLib::ExtensionFingerprint("ext_maps/ancient_egypt/") == 0);
	CHECK(ImageLib::ExtensionFingerprint("ext_zombies/explorer/") != 0);
	CHECK(ImageLib::ExtensionFingerprint("ext_zombies/tomb_raiser/") != 0);
	{
		const auto versions = ExtensionPlants::LocalVersions();
		CHECK(versions.size() == ExtensionPlants::TombRaiserSlot + 1);
		CHECK(versions[ExtensionPlants::ExplorerSlot] != 0);
		CHECK(versions[ExtensionPlants::PuppeteerSlot] != 0);
		CHECK(versions[ExtensionPlants::TombRaiserSlot] != 0);
	}

	std::error_code cleanEc;
	fs::remove_all(tmp, cleanEc);
	Sexy::SetResourceFolder("Release");
	ImageLib::InitHdOverrides(false);
	std::puts("TestPackIsolation passed");
}

static void TestAndroidBundledPakPriority()
{
	namespace fs = std::filesystem;
	const fs::path tmp = fs::temp_directory_path() / "pvz_android_bundled_pak_priority";
	const fs::path root = tmp / "pvz-game-resources";
	const fs::path external = tmp / "external";
	std::error_code ec;
	fs::remove_all(tmp, ec);
	fs::create_directories(root / "bundled", ec);
	CHECK(!ec);
	fs::create_directories(external, ec);
	CHECK(!ec);

	auto touch = [](const fs::path& path)
	{
		std::ofstream stream(path, std::ios::binary);
		stream << "stub";
		CHECK(stream.good());
	};

	// Scenario A: bundled/ and both legacy roots all provide ext_plants.pak.
	// Android must resolve bundled/ first; Windows keeps root-first order.
	touch(root / "bundled" / "ext_plants.pak");
	touch(root / "ext_plants.pak");
	touch(external / "ext_plants.pak");
	const auto androidPlants = ImageLib::ExtensionPakSearchOrder({root, external}, "ext_plants.pak", true);
	CHECK(androidPlants.size() >= 3);
	CHECK(androidPlants.front() == root / "bundled" / "ext_plants.pak");
	fs::path androidPlantsHit;
	for (const auto& candidate : androidPlants)
	{
		if (fs::is_regular_file(candidate))
		{
			androidPlantsHit = candidate;
			break;
		}
	}
	CHECK(androidPlantsHit == root / "bundled" / "ext_plants.pak");

	const auto desktopPlants = ImageLib::ExtensionPakSearchOrder({root, external}, "ext_plants.pak", false);
	CHECK(!desktopPlants.empty());
	CHECK(desktopPlants.front() == root / "ext_plants.pak");
	CHECK(std::find(desktopPlants.begin(), desktopPlants.end(), root / "bundled" / "ext_plants.pak") == desktopPlants.end());

	// Scenario B: bundled/ext_zombies.pak is absent while external provides it.
	// Android falls back to the external manual import.
	touch(external / "ext_zombies.pak");
	const auto androidZombies = ImageLib::ExtensionPakSearchOrder({root, external}, "ext_zombies.pak", true);
	CHECK(androidZombies.size() >= 3);
	CHECK(androidZombies.front() == root / "bundled" / "ext_zombies.pak");
	CHECK(!fs::is_regular_file(androidZombies.front()));
	fs::path androidZombiesHit;
	for (const auto& candidate : androidZombies)
	{
		if (fs::is_regular_file(candidate))
		{
			androidZombiesHit = candidate;
			break;
		}
	}
	CHECK(androidZombiesHit == external / "ext_zombies.pak");

	std::error_code cleanEc;
	fs::remove_all(tmp, cleanEc);
	std::puts("TestAndroidBundledPakPriority passed");
}

int main()
{
	// MemoryImage descriptors require a live app plus GLInterface for the
	// image-set bookkeeping; no GL context is created by these headless tests.
	auto* app = new LawnApp();
	gLawnApp = app;
	app->mGLInterface = std::make_unique<Sexy::GLInterface>(app);

	TestMissingZombiesDegrade();
	TestRealZombiesPack();
	TestPackIsolation();
	TestAndroidBundledPakPriority();

	ExtensionPlants::roomVersions.reset();
	ImageLib::ClearExtensionImages(false);
	gLawnApp = nullptr;
	std::puts("ExtZombiesTests: all tests passed.");
	return 0;
}
