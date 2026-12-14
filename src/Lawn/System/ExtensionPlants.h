#pragma once

#include "ConstEnums.h"
#include "imagelib/ImageLib.h"

#include <cstddef>
#include <iterator>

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
};
static_assert(std::size(Units) <= 40);

constexpr int Index(int seed)
{
	for (int i = 0; i < static_cast<int>(std::size(Units)); ++i)
		if (Units[i].seed == seed) return i;
	return -1;
}

inline bool Available(int seed)
{
	const int index = Index(seed);
	return index >= 0 && Units[index].Available();
}

inline int AvailableCount()
{
	int count = 0;
	for (const auto& unit : Units) count += unit.Available();
	return count;
}

inline SeedType At(int index)
{
	for (const auto& unit : Units)
		if (unit.Available() && index-- == 0) return unit.seed;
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
