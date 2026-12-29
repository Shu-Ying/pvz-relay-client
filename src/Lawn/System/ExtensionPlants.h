#pragma once

#include "ConstEnums.h"
#include "MapThemeManager.h"
#include "imagelib/ImageLib.h"

#include <vector>
#include <variant>
#include <array>
#include <cstddef>
#include <iterator>
#include <optional>

namespace ExtensionPlants
{
struct Unit
{
	SeedType seed;
	const char* body;
	const char* projectile;
	const char* hit;
	const char* icon;
	const char* weightKey;

	bool Available() const
	{
		return ImageLib::HasExtension(body) && (!projectile || ImageLib::HasExtension(projectile)) &&
			(seed != SEED_SNAPDRAGON || !hit || ImageLib::HasExtension(hit));
	}
};

// Order here is the grid order. Network and save IDs are independent of it.
inline constexpr Unit Units[] = {
	{ SEED_BLOOMERANG, "ext_plants/bloomerang/Bloomerang.reanim",
		"ext_plants/bloomerang/BloomerangProjectile.reanim",
		"ext_plants/bloomerang/BloomerangProjectileHit.reanim",
		"ext_plants/bloomerang/icon.png", "bloomerang.draft_weight" },
	{ SEED_ICEBERG_LETTUCE, "ext_plants/iceberg/IcebergLettuce.reanim", nullptr, nullptr,
		"ext_plants/iceberg/icon.png", "iceberg_lettuce.draft_weight" },
	{ SEED_PRIMAL_SUNFLOWER, "ext_plants/primalsunflower/PrimalSunflower.reanim", nullptr, nullptr,
		"ext_plants/primalsunflower/icon.png", "primal_sunflower.draft_weight" },
	{ SEED_PRIMAL_PEASHOOTER, "ext_plants/primalpeashooter/PrimalPeashooter.reanim", nullptr, nullptr,
		"ext_plants/primalpeashooter/icon.png", "primal_peashooter.draft_weight" },
	{ SEED_BONKCHOY, "ext_plants/bonkchoy/BonkChoy.reanim", nullptr, nullptr,
		"ext_plants/bonkchoy/icon.png", "bonkchoy.draft_weight" },
	{ SEED_LIGHTNING_REED, "ext_plants/lightningreed/LightningReed.reanim", nullptr, nullptr,
		"ext_plants/lightningreed/icon.png", "lightning_reed.draft_weight" },
	{ SEED_SNAPDRAGON, "ext_plants/snapdragon/Snapdragon.reanim",
		"ext_plants/snapdragon/SnapdragonFire.reanim",
		"ext_plants/snapdragon/SnapdragonBurst.reanim",
		"ext_plants/snapdragon/icon.png", "snapdragon.draft_weight" },
	{ SEED_SOLAR_SAGE, "ext_plants/solarsage/Solarsage.reanim",
        "ext_plants/solarsage/SolarsageEnlightened.reanim", nullptr,
        "ext_plants/solarsage/icon.png", "solar_sage.draft_weight" },
};
static_assert(std::size(Units) <= 40);

constexpr int Index(int seed)
{
	for (int i = 0; i < static_cast<int>(std::size(Units)); ++i)
		if (Units[i].seed == seed) return i;
	return -1;
}

constexpr bool CanBeImitated(SeedType seed)
{
	// Upgrades are legal targets. Placement rules still apply to the copied seed.
	return IsImitaterTarget(seed) && (seed < SEED_IMITATER || Index(seed) >= 0);
}

static_assert(CanBeImitated(SEED_PEASHOOTER) && CanBeImitated(SEED_GATLINGPEA));
static_assert(!CanBeImitated(SEED_IMITATER) && !CanBeImitated(SEED_NONE));
static_assert(!CanBeImitated(static_cast<SeedType>(49)));
static_assert([] {
	for (const auto& unit : Units)
		if (!CanBeImitated(unit.seed)) return false;
	return true;
}());

// ID order is part of the room protocol, independent of the chooser layout.
// Slots 0..5 are plants 53, 75..79; slot 6 is Explorer; slot 7 is Puppeteer; slot 8 is Snapdragon (80); slot 9 is Solar Sage (81).
inline constexpr SeedType WireSeeds[] = { SEED_BLOOMERANG, SEED_ICEBERG_LETTUCE, SEED_PRIMAL_SUNFLOWER, SEED_PRIMAL_PEASHOOTER, SEED_BONKCHOY, SEED_LIGHTNING_REED };
inline constexpr size_t MaxFingerprints = 64;
inline constexpr size_t MapThemeSlotBase = 32;
inline constexpr size_t MapThemeSlotEnd = 64;
inline constexpr size_t AncientEgyptSlot = 32;
inline constexpr size_t DarkAgesSlot = 33;
constexpr bool IsMapThemeSlot(size_t slot) noexcept
{
	return slot >= MapThemeSlotBase && slot < MapThemeSlotEnd;
}
inline constexpr size_t ExplorerSlot = 6;
inline constexpr const char* ExplorerBody = "ext_zombies/explorer/ZombieExplorer.reanim";
inline constexpr const char* ExplorerTorch = "ext_zombies/explorer/ExplorerTorchProj.reanim";
inline constexpr const char* ExplorerCard = "ext_zombies/explorer/explorer_card_2x.png";
inline constexpr size_t PuppeteerSlot = 7;
inline constexpr const char* PuppeteerBody = "ext_zombies/puppeteer/Puppeteer.reanim";
inline constexpr const char* PuppetBody = "ext_zombies/puppeteer/Puppet.reanim";
inline constexpr size_t SnapdragonSlot = 8;
inline constexpr size_t SolarSageSlot = 9;
inline constexpr size_t TombRaiserSlot = 10;
inline constexpr const char* TombRaiserBody = "ext_zombies/tomb_raiser/ZombieTombRaiser.reanim";
inline constexpr const char* TombRaiserBone = "ext_zombies/tomb_raiser/TombRaiserBoneProj.reanim";
inline constexpr const char* TombRaiserCard = "ext_zombies/tomb_raiser/tomb_raiser_card_2x.png";

inline constexpr const char* ExtZombieCardPath(ZombieType type) noexcept
{
	switch (type)
	{
	case ZOMBIE_EXPLORER: return ExplorerCard;
	case ZOMBIE_TOMB_RAISER: return TombRaiserCard;
	default: return nullptr;
	}
}

inline Sexy::MemoryImage* GetExtZombieCardImage(ZombieType type)
{
	const char* path = ExtZombieCardPath(type);
	if (!path || !ImageLib::HasExtension(path))
		return nullptr;
	return ImageLib::ExtensionImage(path);
}
struct ExtensionSlot
{
	std::variant<SeedType, ZombieType> id;
	const char* body;
	const char* projectile;
	const char* required;

	bool Installed() const
	{
		return ImageLib::HasExtension(body) && (!projectile || ImageLib::HasExtension(projectile)) &&
			ImageLib::HasExtension(required);
	}
};
inline constexpr auto Slots = [] {
	std::array<ExtensionSlot, TombRaiserSlot + 1> slots{};
	for (size_t i = 0; i < std::size(WireSeeds); ++i)
	{
		const auto& unit = Units[Index(WireSeeds[i])];
		slots[i] = {unit.seed, unit.body, unit.projectile, unit.icon};
	}
	slots[ExplorerSlot] = {ZOMBIE_EXPLORER, ExplorerBody, ExplorerTorch, "ext_zombies/explorer/sounds/burn_plant.wav"};
	slots[PuppeteerSlot] = {ZOMBIE_PUPPETEER, PuppeteerBody, nullptr, PuppetBody};
	const auto& snap = Units[Index(SEED_SNAPDRAGON)];
	slots[SnapdragonSlot] = {snap.seed, snap.body, snap.projectile, snap.icon};
	const auto& sage = Units[Index(SEED_SOLAR_SAGE)];
	slots[SolarSageSlot] = {sage.seed, sage.body, sage.projectile, sage.icon};
	slots[TombRaiserSlot] = {ZOMBIE_TOMB_RAISER, TombRaiserBody, TombRaiserBone, TombRaiserBody};
	return slots;
}();
static_assert(ExplorerSlot == 6 && PuppeteerSlot == 7 && SnapdragonSlot == 8 && TombRaiserSlot == 10 &&
	Slots.size() == TombRaiserSlot + 1 && Slots.size() <= MaxFingerprints);
using Versions = std::vector<uint64_t>;
inline Versions LocalVersions()
{
	Versions versions(Slots.size());
	for (size_t i = 0; i < versions.size(); ++i)
	{
		const auto& unit = Slots[i];
		if (!unit.Installed()) continue;
		const std::string body(unit.body);
		versions[i] = ImageLib::ExtensionFingerprint(body.substr(0, body.rfind('/') + 1));
	}
	for (const auto& themeSpec : MapThemeManager::kThemes)
	{
		if (themeSpec.extSlot < MaxFingerprints)
		{
			const uint64_t fp = MapThemeManager::ThemeFingerprint(themeSpec.theme);
			if (fp != 0)
			{
				if (versions.size() <= themeSpec.extSlot)
					versions.resize(static_cast<size_t>(themeSpec.extSlot) + 1, 0);
				versions[themeSpec.extSlot] = fp;
			}
		}
	}
	while (!versions.empty() && !versions.back()) versions.pop_back();
	return versions;
}

inline std::optional<Versions> roomVersions;
inline bool ExplorerAvailable()
{
	return (!roomVersions || (roomVersions->size() > ExplorerSlot && (*roomVersions)[ExplorerSlot])) &&
		Slots[ExplorerSlot].Installed();
}

inline bool PuppeteerAvailable()
{
	return (!roomVersions || (roomVersions->size() > PuppeteerSlot && (*roomVersions)[PuppeteerSlot])) &&
		Slots[PuppeteerSlot].Installed();
}

inline bool TombRaiserAvailable()
{
	return (!roomVersions || (roomVersions->size() > TombRaiserSlot && (*roomVersions)[TombRaiserSlot])) &&
		Slots[TombRaiserSlot].Installed();
}

inline bool Available(int seed)
{
	const int index = Index(seed);
	if (index < 0 || !Units[index].Available()) return false;
	if (!roomVersions) return true;
	for (size_t i = 0; i < Slots.size() && i < roomVersions->size(); ++i)
		if (std::holds_alternative<SeedType>(Slots[i].id) && std::get<SeedType>(Slots[i].id) == seed)
			return (*roomVersions)[i] != 0;
	return false;
}

inline int AvailableCount()
{
	int count = 0;
	for (const auto& unit : Units) count += Available(unit.seed);
	return count;
}

inline SeedType At(int index)
{
	for (const auto& unit : Units)
		if (Available(unit.seed) && index-- == 0) return unit.seed;
	return SEED_NONE;
}

template<class Pool>
bool InPool(const Pool& pool)
{
	for (auto seed : pool)
		if (Available(seed)) return true;
	return false;
}
}
