#include "RelayPerks.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace
{
constexpr SeedType PeashooterSeeds[] = { SEED_PEASHOOTER };

constexpr RelayPerkDefinition RelayPerks[] = {
	{"damage", "RELAY_PERK_DAMAGE_NAME", "Damage", "RELAY_PERK_DAMAGE", "Plants deal 10% more damage.", RelayPerkEffect::Damage, 10},
	{"plant-speed", "RELAY_PERK_PLANT_SPEED_NAME", "Haste", "RELAY_PERK_PLANT_SPEED", "Plants attack and produce sun 10% more often.", RelayPerkEffect::PlantRate, 10},
	{"plant-health", "RELAY_PERK_PLANT_HEALTH_NAME", "Health", "RELAY_PERK_PLANT_HEALTH", "Plants have 10% more health.", RelayPerkEffect::PlantHealth, 10},
	{"seed-cooldown", "RELAY_PERK_SEED_COOLDOWN_NAME", "Cooldown", "RELAY_PERK_SEED_COOLDOWN", "Seed packet recharge time is reduced by 5%.", RelayPerkEffect::SeedCooldown, 5},
	{"falling-sun-rate", "RELAY_PERK_FALLING_SUN_RATE_NAME", "Falling Sun", "RELAY_PERK_FALLING_SUN_RATE", "Sun falls from the sky 10% more often.", RelayPerkEffect::FallingSunRate, 10},
	{"pea-double-shot", "RELAY_PERK_PEA_DOUBLE_SHOT_NAME", "Double Shot", "RELAY_PERK_PEA_DOUBLE_SHOT", "Peashooters fire two peas at a time.", RelayPerkEffect::PeaDoubleShot, 0, 1, PeashooterSeeds},
	{"pea-chaos-power", "RELAY_PERK_PEA_CHAOS_POWER_NAME", "Chaos Power", "RELAY_PERK_PEA_CHAOS_POWER", "Peashooter peas have a 50% chance to become fire or snow peas.", RelayPerkEffect::PeaChaos, 0, 1, PeashooterSeeds},
};

constexpr bool IsFlagEffect(RelayPerkEffect theEffect)
{
	return theEffect == RelayPerkEffect::PeaDoubleShot || theEffect == RelayPerkEffect::PeaChaos;
}

constexpr bool ValidRelayPerkDefinitions()
{
	for (const auto& aPerk : RelayPerks)
	{
		if (aPerk.id.empty() || aPerk.percentPerLevel < 0 || aPerk.maxLevel < 0)
			return false;
		if (!IsFlagEffect(aPerk.effect) && aPerk.percentPerLevel == 0)
			return false;
		if ((aPerk.effect == RelayPerkEffect::FallingSunRate && !aPerk.plants.empty()) ||
			(aPerk.effect == RelayPerkEffect::SeedCooldown && aPerk.percentPerLevel > 100))
			return false;
		if (std::ranges::count(RelayPerks, aPerk.id, &RelayPerkDefinition::id) != 1)
			return false;
	}
	return true;
}

static_assert(ValidRelayPerkDefinitions());

bool MatchesPlant(const RelayPerkDefinition& thePerk, SeedType thePlant)
{
	return thePerk.plants.empty() ||
		(thePlant != SEED_NONE && std::ranges::find(thePerk.plants, thePlant) != thePerk.plants.end());
}
}

std::span<const RelayPerkDefinition> GetRelayPerkDefinitions()
{
	return RelayPerks;
}

bool RelayPerkState::CanOffer(const RelayPerkDefinition& thePerk, std::span<const SeedType> theOwnedSeeds) const
{
	const auto anEntry = std::ranges::find(mHeldPerks, thePerk.id, [](const HeldPerk& theHeld) {
		return theHeld.definition->id;
	});
	if (anEntry != mHeldPerks.end() && thePerk.maxLevel != 0 && anEntry->level >= thePerk.maxLevel)
		return false;
	return thePerk.plants.empty() || std::ranges::any_of(theOwnedSeeds, [&thePerk](SeedType thePlant) {
		return MatchesPlant(thePerk, thePlant);
	});
}

void RelayPerkState::AddLevel(const RelayPerkDefinition& thePerk)
{
	const auto anEntry = std::ranges::find(mHeldPerks, thePerk.id, [](const HeldPerk& theHeld) {
		return theHeld.definition->id;
	});
	if (anEntry == mHeldPerks.end())
		mHeldPerks.push_back({&thePerk, 1});
	else if ((thePerk.maxLevel == 0 || anEntry->level < thePerk.maxLevel) && anEntry->level < std::numeric_limits<int>::max())
		++anEntry->level;
}

std::int64_t RelayPerkState::SumPercent(RelayPerkEffect theEffect, SeedType thePlant) const
{
	std::int64_t aTotal = 0;
	for (const auto& anEntry : mHeldPerks)
	{
		const auto& aPerk = *anEntry.definition;
		if (aPerk.effect == theEffect && MatchesPlant(aPerk, thePlant))
			aTotal += static_cast<std::int64_t>(aPerk.percentPerLevel) * anEntry.level;
	}
	return aTotal;
}

int RelayPerkState::Damage(int theBase, SeedType thePlant) const
{
	const auto aPercent = SumPercent(RelayPerkEffect::Damage, thePlant);
	return theBase + static_cast<int>((theBase * aPercent + 50) / 100);
}

int RelayPerkState::PlantHealth(int theBase, SeedType thePlant) const
{
	const auto aPercent = SumPercent(RelayPerkEffect::PlantHealth, thePlant);
	return theBase + static_cast<int>(theBase * aPercent / 100);
}

int RelayPerkState::Interval(int theBase, RelayPerkEffect theEffect, SeedType thePlant) const
{
	const auto aPercent = SumPercent(theEffect, thePlant);
	if (aPercent == 0)
		return theBase;
	const auto aRate = 100 + aPercent;
	return static_cast<int>((100LL * theBase + aRate / 2) / aRate);
}

int RelayPerkState::SeedCooldown(int theBase, SeedType thePlant) const
{
	double aPercentRemaining = 100.0;
	for (const auto& anEntry : mHeldPerks)
	{
		const auto& aPerk = *anEntry.definition;
		if (aPerk.effect == RelayPerkEffect::SeedCooldown && MatchesPlant(aPerk, thePlant))
			aPercentRemaining *= std::pow((100 - aPerk.percentPerLevel) / 100.0, anEntry.level);
	}
	if (aPercentRemaining == 100.0)
		return theBase;
	return std::max(50, static_cast<int>(std::lround(theBase * aPercentRemaining / 100.0)));
}

bool RelayPerkState::HasEffect(RelayPerkEffect theEffect, SeedType thePlant) const
{
	return std::ranges::any_of(mHeldPerks, [theEffect, thePlant](const HeldPerk& theHeld) {
		return theHeld.definition->effect == theEffect && MatchesPlant(*theHeld.definition, thePlant);
	});
}
