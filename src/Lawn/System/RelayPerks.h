#pragma once

#include "../../ConstEnums.h"

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

enum class RelayPerkEffect
{
	Damage,
	PlantRate,
	PlantHealth,
	SeedCooldown,
	FallingSunRate,
	PeaDoubleShot,
	PeaChaos
};

struct RelayPerkDefinition
{
	std::string_view id;
	const char* nameKey;
	const char* name;
	const char* descriptionKey;
	const char* description;
	RelayPerkEffect effect;
	int percentPerLevel;
	int maxLevel = 0;
	std::span<const SeedType> plants{};
};

std::span<const RelayPerkDefinition> GetRelayPerkDefinitions();

class RelayPerkState
{
public:
	bool CanOffer(const RelayPerkDefinition& thePerk, std::span<const SeedType> theOwnedSeeds) const;
	void AddLevel(const RelayPerkDefinition& thePerk);
	int Damage(int theBase, SeedType thePlant) const;
	int PlantHealth(int theBase, SeedType thePlant) const;
	int Interval(int theBase, RelayPerkEffect theEffect, SeedType thePlant = SEED_NONE) const;
	int SeedCooldown(int theBase, SeedType thePlant) const;
	bool HasEffect(RelayPerkEffect theEffect, SeedType thePlant) const;

private:
	struct HeldPerk
	{
		const RelayPerkDefinition* definition;
		int level;
	};

	std::vector<HeldPerk> mHeldPerks;

	std::int64_t SumPercent(RelayPerkEffect theEffect, SeedType thePlant) const;
};
