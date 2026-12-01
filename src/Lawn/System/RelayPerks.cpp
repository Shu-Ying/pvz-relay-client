#include "RelayPerks.h"

#include "AttributeResolution.h"
#include "../../LawnApp.h"
#include "PlantStars.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace
{
constexpr SeedType PeashooterSeeds[] = { SEED_PEASHOOTER };

constexpr RelayPerkDefinition RelayPerks[] = {
	{"damage", "RELAY_PERK_DAMAGE_NAME", "Damage", "RELAY_PERK_DAMAGE", "Plants deal {}% more damage.", RelayPerkEffect::Damage, 10, 0, {}, {}, RelayPerkQuality::None, {10, 15, 20}},
	{"plant-speed", "RELAY_PERK_PLANT_SPEED_NAME", "Haste", "RELAY_PERK_PLANT_SPEED", "Plants attack and produce sun {}% more often.", RelayPerkEffect::PlantRate, 10, 0, {}, {}, RelayPerkQuality::None, {10, 15, 20}},
	{"plant-health", "RELAY_PERK_PLANT_HEALTH_NAME", "Health", "RELAY_PERK_PLANT_HEALTH", "Plants have {}% more health.", RelayPerkEffect::PlantHealth, 10, 0, {}, {}, RelayPerkQuality::None, {10, 15, 20}},
	{"seed-cooldown", "RELAY_PERK_SEED_COOLDOWN_NAME", "Cooldown", "RELAY_PERK_SEED_COOLDOWN", "Seed packet recharge time is reduced by {}%.", RelayPerkEffect::SeedCooldown, 5, 0, {}, {}, RelayPerkQuality::None, {5, 8, 10}},
	{"falling-sun-rate", "RELAY_PERK_FALLING_SUN_RATE_NAME", "Falling Sun", "RELAY_PERK_FALLING_SUN_RATE", "Sun falls from the sky {}% more often.", RelayPerkEffect::FallingSunRate, 10, 0, {}, {}, RelayPerkQuality::None, {10, 15, 20}},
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
		if (aPerk.id.empty() || aPerk.id.size() > 64 || aPerk.id == "-" || aPerk.percentPerLevel < 0 || aPerk.maxLevel < 0 ||
			!std::ranges::all_of(aPerk.id, [](char theChar) {
				return (theChar >= 'a' && theChar <= 'z') || (theChar >= '0' && theChar <= '9') || theChar == '-';
			}))
			return false;
		if (!IsFlagEffect(aPerk.effect) && aPerk.percentPerLevel == 0)
			return false;
		if ((aPerk.effect == RelayPerkEffect::FallingSunRate && !aPerk.plants.empty()) ||
			(aPerk.effect == RelayPerkEffect::SeedCooldown && aPerk.percentPerLevel > 100))
			return false;
		if (aPerk.IsCommon() && (IsFlagEffect(aPerk.effect) || !std::ranges::all_of(aPerk.qualityPercents, [&](int thePercent) {
			return thePercent > 0 && (aPerk.effect != RelayPerkEffect::SeedCooldown || thePercent <= 100);
		})))
			return false;
		if (std::ranges::count(RelayPerks, aPerk.id, &RelayPerkDefinition::id) != 1)
			return false;
		for (const auto& aRequirement : aPerk.starRequirements)
		{
			if (aRequirement.stars < 1 || aRequirement.stars > 3)
				return false;
		}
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

bool RelayPerkState::CanOffer(const RelayPerkDefinition& thePerk, std::span<const SeedType> theOwnedSeeds, LawnApp* theApp) const
{
	if (thePerk.maxLevel != 0 && SelectedCount(thePerk) >= thePerk.maxLevel)
		return false;
	if (!thePerk.plants.empty() && !std::ranges::any_of(theOwnedSeeds, [&thePerk](SeedType thePlant) {
		return MatchesPlant(thePerk, thePlant);
	}))
		return false;
	for (const auto& aRequirement : thePerk.starRequirements)
	{
		const auto* aLine = FindPlantStarLine(aRequirement.plant);
		if (!aLine || !theApp)
			return false;
		const auto aCounter = theApp->GetPlantStat(aRequirement.plant, aLine->stat);
		if (PlantStarLevel(*aLine, aCounter) < aRequirement.stars)
			return false;
	}
	return true;
}

std::int64_t RelayPerkState::SelectedCount(const RelayPerkDefinition& thePerk) const
{
	std::int64_t aCount = 0;
	for (const auto& aHeld : mHeldPerks)
		if (aHeld.definition->id == thePerk.id)
			aCount += aHeld.level;
	return aCount;
}

void RelayPerkState::AddLevel(const RelayPerkDefinition& thePerk, RelayPerkQuality theQuality)
{
	if (theQuality == RelayPerkQuality::None || (!thePerk.IsCommon() && thePerk.quality != theQuality) ||
		(thePerk.maxLevel != 0 && SelectedCount(thePerk) >= thePerk.maxLevel))
		return;
	const auto anEntry = std::ranges::find_if(mHeldPerks, [&](const HeldPerk& theHeld) {
		return theHeld.definition->id == thePerk.id && theHeld.quality == theQuality;
	});
	if (anEntry == mHeldPerks.end())
		mHeldPerks.push_back({&thePerk, theQuality, 1});
	else if (anEntry->level < std::numeric_limits<int>::max())
		++anEntry->level;
}

std::int64_t RelayPerkState::SumPercent(RelayPerkEffect theEffect, SeedType thePlant) const
{
	std::int64_t aTotal = 0;
	for (const auto& anEntry : mHeldPerks)
	{
		const auto& aPerk = *anEntry.definition;
		if (aPerk.effect == theEffect && MatchesPlant(aPerk, thePlant))
		aTotal += static_cast<std::int64_t>(aPerk.Percent(anEntry.quality)) * anEntry.level;
	}
	return aTotal;
}

std::int64_t RelayPerkState::DamageBonusPercent(SeedType thePlant) const
{
	return SumPercent(RelayPerkEffect::Damage, thePlant);
}

int RelayPerkState::Damage(int theBase, SeedType thePlant, int theExtraPercent, double theIndependentMultiplier) const
{
	const auto aPercent = DamageBonusPercent(thePlant) + theExtraPercent;
	return AttributeResolution::ResolveAdditiveValue(
		theBase,
		0.0,
		static_cast<double>(aPercent) / 100.0,
		theIndependentMultiplier);
}

int RelayPerkState::PlantHealth(int theBase, SeedType thePlant, int theExtraPercent) const
{
	const auto aPercent = SumPercent(RelayPerkEffect::PlantHealth, thePlant) + theExtraPercent;
	return AttributeResolution::ResolveAdditiveValue(
		theBase,
		0.0,
		static_cast<double>(aPercent) / 100.0);
}

int RelayPerkState::Interval(int theBase, RelayPerkEffect theEffect, SeedType thePlant, int theExtraPercent, int theMinInterval) const
{
	const auto aPercent = SumPercent(theEffect, thePlant) + theExtraPercent;
	if (aPercent == 0)
		return theBase;
	return AttributeResolution::ResolveInterval(theBase, static_cast<double>(aPercent) / 100.0, theMinInterval);
}

int RelayPerkState::SeedCooldown(int theBase, SeedType thePlant, int theExtraReducePercent) const
{
	double aRemainingRatio = 1.0;
	for (const auto& anEntry : mHeldPerks)
	{
		const auto& aPerk = *anEntry.definition;
		if (aPerk.effect == RelayPerkEffect::SeedCooldown && MatchesPlant(aPerk, thePlant))
			aRemainingRatio *= std::pow((100.0 - aPerk.Percent(anEntry.quality)) / 100.0, anEntry.level);
	}
	if (theExtraReducePercent > 0)
		aRemainingRatio *= (100.0 - std::min(theExtraReducePercent, 99)) / 100.0;
	if (aRemainingRatio == 1.0)
		return theBase;
	return AttributeResolution::ResolveSeedCooldown(theBase, aRemainingRatio);
}

int RelayPerkState::ArmTime(int theBase, SeedType thePlant, int theReducePercent) const
{
	const double aHaste = static_cast<double>(SumPercent(RelayPerkEffect::PlantRate, thePlant)) / 100.0;
	const double aRemainingRatio = theReducePercent > 0
		? (100.0 - std::min(theReducePercent, 99)) / 100.0
		: 1.0;
	if (aHaste == 0.0 && aRemainingRatio == 1.0)
		return theBase;
	return AttributeResolution::ResolveArmTime(theBase, aRemainingRatio, aHaste);
}

bool RelayPerkState::HasEffect(RelayPerkEffect theEffect, SeedType thePlant) const
{
	return std::ranges::any_of(mHeldPerks, [theEffect, thePlant](const HeldPerk& theHeld) {
		return theHeld.definition->effect == theEffect && MatchesPlant(*theHeld.definition, thePlant);
	});
}
