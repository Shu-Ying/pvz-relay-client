#pragma once

#include "ConstEnums.h"
#include "imagelib/ImageLib.h"

#include <vector>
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
		return ImageLib::HasExtension(body) && (!projectile || ImageLib::HasExtension(projectile));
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
inline constexpr SeedType WireSeeds[] = { SEED_BLOOMERANG, SEED_ICEBERG_LETTUCE, SEED_PRIMAL_SUNFLOWER, SEED_PRIMAL_PEASHOOTER, SEED_BONKCHOY, SEED_LIGHTNING_REED };
static_assert(std::size(WireSeeds) == std::size(Units));
inline constexpr size_t MaxFingerprints = 64;
static_assert(std::size(WireSeeds) <= MaxFingerprints);
using Versions = std::vector<uint64_t>;
inline Versions LocalVersions()
{
	Versions versions(std::size(WireSeeds));
	for (size_t i = 0; i < versions.size(); ++i)
	{
		const auto& unit = Units[Index(WireSeeds[i])];
		if (!unit.Available() || !ImageLib::HasExtension(unit.icon)) continue;
		const std::string body(unit.body);
		versions[i] = ImageLib::ExtensionFingerprint(body.substr(0, body.rfind('/') + 1));
	}
	while (!versions.empty() && !versions.back()) versions.pop_back();
	return versions;
}

inline std::optional<Versions> roomVersions;
inline bool Available(int seed)
{
	const int index = Index(seed);
	if (index < 0 || !Units[index].Available()) return false;
	if (!roomVersions) return true;
	for (size_t i = 0; i < std::size(WireSeeds) && i < roomVersions->size(); ++i)
		if (WireSeeds[i] == seed) return (*roomVersions)[i] != 0;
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
