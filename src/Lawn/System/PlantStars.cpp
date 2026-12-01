#include "PlantStars.h"

#include <algorithm>

namespace
{
constexpr PlantStarLine PlantStarLines[] = {
	{SeedType::SEED_ICESHROOM, PlantStarStat::ZombiesFrozen, {{
		{.threshold = 500, .cooldownReducePercent = 12},
		{.threshold = 2500, .cooldownReducePercent = 12, .armTimeReducePercent = 40, .damageFlat = 40},
		{.threshold = 12000, .cooldownReducePercent = 12, .armTimeReducePercent = 40, .damageFlat = 40, .iceShroomAftershock = true},
	}}},
	{SeedType::SEED_DOOMSHROOM, PlantStarStat::ZombiesKilled, {{
		{.threshold = 600, .damagePercent = 20},
		{.threshold = 2500, .damagePercent = 20, .craterDurationReducePercent = 40},
		{.threshold = 12000, .damagePercent = 20, .craterDurationReducePercent = 40, .doomShroomRadiation = true},
	}}},
	{SeedType::SEED_SUNFLOWER, PlantStarStat::SunProduced, {{
		{.threshold = 250000, .ratePercent = 12},
		{.threshold = 1500000, .ratePercent = 12, .cooldownReducePercent = 15},
		{.threshold = 10000000, .ratePercent = 12, .cooldownReducePercent = 15, .instantSun = true},
	}}},
	{SeedType::SEED_PEASHOOTER, PlantStarStat::ZombiesKilled, {{
		{.threshold = 1000, .ratePercent = 12},
		{.threshold = 5000, .ratePercent = 12, .damagePercent = 15},
		{.threshold = 25000, .ratePercent = 12, .damagePercent = 15, .bigPeaChancePercent = 30},
	}}},
	{SeedType::SEED_REPEATER, PlantStarStat::ZombiesKilled, {{
		{.threshold = 1500, .ratePercent = 12},
		{.threshold = 7500, .ratePercent = 12, .burstFocusDamagePercent = 30},
		{.threshold = 35000, .ratePercent = 12, .burstFocusDamagePercent = 30, .pulseTripleShot = true},
	}}},
	{SeedType::SEED_CHERRYBOMB, PlantStarStat::ZombiesKilled, {{
		{.threshold = 500, .cooldownReducePercent = 10},
		{.threshold = 2000, .cooldownReducePercent = 10, .armTimeReducePercent = 25, .radiusPercent = 12},
		{.threshold = 10000, .cooldownReducePercent = 10, .armTimeReducePercent = 25, .radiusPercent = 12, .miniCherryChancePercent = 30},
	}}},
	{SeedType::SEED_WALLNUT, PlantStarStat::DamageTaken, {{
		{.threshold = 500000, .healthPercent = 15},
		{.threshold = 2000000, .healthPercent = 15, .cooldownReducePercent = 15},
		{.threshold = 7500000, .healthPercent = 15, .cooldownReducePercent = 15, .initialArmor = 1000, .armorBreakShockwave = true},
	}}},
	{SeedType::SEED_POTATOMINE, PlantStarStat::ZombiesKilled, {{
		{.threshold = 250, .armTimeReducePercent = 20},
		{.threshold = 1000, .armTimeReducePercent = 20, .radiusPercent = 25},
		{.threshold = 5000, .armTimeReducePercent = 20, .radiusPercent = 25, .potatoRearmChancePercent = 30},
	}}},
	{SeedType::SEED_SNOWPEA, PlantStarStat::ZombiesKilled, {{
		{.threshold = 350, .ratePercent = 12},
		{.threshold = 1400, .ratePercent = 12, .chilledDamagePercent = 15},
		{.threshold = 7500, .ratePercent = 12, .chilledDamagePercent = 15, .freezeMeterOnChilled = true},
	}}},
	{SeedType::SEED_PUFFSHROOM, PlantStarStat::ZombiesKilled, {{
		{.threshold = 1000, .cooldownReducePercent = 10},
		{.threshold = 5000, .cooldownReducePercent = 10, .rangeBonusPx = 40},
		{.threshold = 25000, .cooldownReducePercent = 10, .rangeBonusPx = 40, .sporeBurst = true},
	}}},
	{SeedType::SEED_SUNSHROOM, PlantStarStat::SunProduced, {{
		{.threshold = 250000, .ratePercent = 10},
		{.threshold = 1500000, .ratePercent = 10, .growTimeReducePercent = 20},
		{.threshold = 10000000, .ratePercent = 10, .growTimeReducePercent = 20, .matureSunValue = 30},
	}}},
	{SeedType::SEED_FUMESHROOM, PlantStarStat::ZombiesKilled, {{
		{.threshold = 1500, .ratePercent = 10},
		{.threshold = 7500, .ratePercent = 10, .crowdDamagePercent = 15},
		{.threshold = 35000, .ratePercent = 10, .crowdDamagePercent = 15, .corrodeBonusPercent = 15, .corrodeArmorExtraPercent = 10},
	}}},
	{SeedType::SEED_GRAVEBUSTER, PlantStarStat::GravesEaten, {{
		{.threshold = 30, .ratePercent = 25},
		{.threshold = 120, .ratePercent = 25, .initialArmor = 400},
		{.threshold = 500, .ratePercent = 25, .initialArmor = 400, .graveSunValue = 50},
	}}},
	{SeedType::SEED_HYPNOSHROOM, PlantStarStat::ZombiesHypnotized, {{
		{.threshold = 50, .cooldownReducePercent = 15},
		{.threshold = 200, .cooldownReducePercent = 15, .hypnoHealthPercent = 50, .hypnoDamagePercent = 25},
		{.threshold = 800, .cooldownReducePercent = 15, .hypnoHealthPercent = 50, .hypnoDamagePercent = 25, .hypnoContagion = true},
	}}},
	{SeedType::SEED_SCAREDYSHROOM, PlantStarStat::ZombiesKilled, {{
		{.threshold = 1000, .longRangeDamagePercent = 15, .longRangePx = 320},
		{.threshold = 5000, .longRangeDamagePercent = 15, .longRangePx = 320, .hideDamageReducePercent = 40, .calmMind = true},
		{.threshold = 25000, .longRangeDamagePercent = 15, .longRangePx = 320, .hideDamageReducePercent = 40, .calmMind = true, .sniperShot = true},
	}}},
	{SeedType::SEED_LILYPAD, PlantStarStat::CarrierSeconds, {{
		{.threshold = 3600, .cooldownReducePercent = 20},
		{.threshold = 18000, .cooldownReducePercent = 20, .lilyHealIntervalTicks = 300, .lilyHealPercent = 3, .lilyHealMinAmount = 15},
		{.threshold = 72000, .cooldownReducePercent = 20, .lilyHealIntervalTicks = 300, .lilyHealPercent = 3, .lilyHealMinAmount = 15, .lilyAuraPerAdjPercent = 6, .lilyAuraMaxAdj = 3},
	}}},
	{SeedType::SEED_SQUASH, PlantStarStat::ZombiesKilled, {{
		{.threshold = 300, .cooldownReducePercent = 15},
		{.threshold = 1200, .cooldownReducePercent = 15, .radiusPercent = 25},
		{.threshold = 6000, .cooldownReducePercent = 15, .radiusPercent = 25, .squashSecondSmash = true},
	}}},
};

constexpr bool ValidPlantStarLines()
{
	for (const auto& aLine : PlantStarLines)
	{
		int64_t aPrevious = 0;
		for (const auto& aTier : aLine.tiers)
		{
			if (aTier.threshold <= aPrevious || aTier.ratePercent < 0 || aTier.damagePercent < 0 ||
				aTier.chilledDamagePercent < 0 || aTier.healthPercent < 0 ||
				aTier.cooldownReducePercent < 0 || aTier.cooldownReducePercent >= 100 ||
				aTier.armTimeReducePercent < 0 || aTier.armTimeReducePercent >= 100 ||
				aTier.radiusPercent < 0 || aTier.initialArmor < 0 ||
			aTier.bigPeaChancePercent < 0 || aTier.bigPeaChancePercent > 100 ||
			aTier.miniCherryChancePercent < 0 || aTier.miniCherryChancePercent > 100 ||
			aTier.potatoRearmChancePercent < 0 || aTier.potatoRearmChancePercent > 100 ||
			aTier.burstFocusDamagePercent < 0 || aTier.rangeBonusPx < 0 ||
			aTier.growTimeReducePercent < 0 || aTier.growTimeReducePercent >= 100 ||
			aTier.matureSunValue < 0 || aTier.crowdDamagePercent < 0 ||
			aTier.corrodeBonusPercent < 0 || aTier.corrodeArmorExtraPercent < 0 ||
			aTier.graveSunValue < 0 || aTier.hypnoHealthPercent < 0 || aTier.hypnoDamagePercent < 0 ||
			aTier.longRangeDamagePercent < 0 || aTier.longRangePx < 0 ||
				aTier.hideDamageReducePercent < 0 || aTier.hideDamageReducePercent >= 100 ||
				aTier.damageFlat < 0 || aTier.craterDurationReducePercent < 0 || aTier.craterDurationReducePercent >= 100 ||
				aTier.lilyHealIntervalTicks < 0 || aTier.lilyHealPercent < 0 || aTier.lilyHealMinAmount < 0 ||
				aTier.lilyAuraPerAdjPercent < 0 || aTier.lilyAuraMaxAdj < 0)
				return false;
			aPrevious = aTier.threshold;
		}
	}
	return true;
}

static_assert(ValidPlantStarLines());
}

std::string_view PlantStarStatKey(PlantStarStat theStat)
{
	switch (theStat)
	{
	case PlantStarStat::SunProduced:
		return "sunProduced";
	case PlantStarStat::ZombiesKilled:
		return "zombiesKilled";
	case PlantStarStat::ProjectilesConverted:
		return "projectilesConverted";
	case PlantStarStat::TimesUsed:
		return "timesUsed";
	case PlantStarStat::DamageTaken:
		return "damageTaken";
	case PlantStarStat::GravesEaten:
		return "gravesEaten";
	case PlantStarStat::ZombiesHypnotized:
		return "zombiesHypnotized";
	case PlantStarStat::ZombiesFrozen:
		return "zombiesFrozen";
	case PlantStarStat::CarrierSeconds:
		return "carrierSeconds";
	}
	return {};
}

std::string_view PlantStarPlantKey(SeedType thePlant)
{
	switch (thePlant)
	{
	case SeedType::SEED_SUNFLOWER:
		return "sunflower";
	case SeedType::SEED_SUNSHROOM:
		return "sunshroom";
	case SeedType::SEED_TWINSUNFLOWER:
		return "twinsunflower";
	case SeedType::SEED_PEASHOOTER:
		return "peashooter";
	case SeedType::SEED_REPEATER:
		return "repeater";
	case SeedType::SEED_CHERRYBOMB:
		return "cherrybomb";
	case SeedType::SEED_WALLNUT:
		return "wallnut";
	case SeedType::SEED_POTATOMINE:
		return "potatomine";
	case SeedType::SEED_SNOWPEA:
		return "snowpea";
	case SeedType::SEED_PUFFSHROOM:
		return "puffshroom";
	case SeedType::SEED_FUMESHROOM:
		return "fumeshroom";
	case SeedType::SEED_GRAVEBUSTER:
		return "gravebuster";
	case SeedType::SEED_HYPNOSHROOM:
		return "hypnoshroom";
	case SeedType::SEED_SCAREDYSHROOM:
		return "scaredyshroom";
	case SeedType::SEED_ICESHROOM:
		return "iceshroom";
	case SeedType::SEED_DOOMSHROOM:
		return "doomshroom";
	case SeedType::SEED_LILYPAD:
		return "lilypad";
	case SeedType::SEED_SQUASH:
		return "squash";
	case SeedType::SEED_TORCHWOOD:
		return "torchwood";
	case SeedType::SEED_IMITATER:
		return "imitater";
	default:
		return {};
	}
}

std::span<const PlantStarLine> GetPlantStarLines()
{
	return PlantStarLines;
}

const PlantStarLine* FindPlantStarLine(SeedType thePlant)
{
	const auto anEntry = std::ranges::find(PlantStarLines, thePlant, &PlantStarLine::plant);
	return anEntry == std::end(PlantStarLines) ? nullptr : &*anEntry;
}

int PlantStarLevel(const PlantStarLine& theLine, int64_t theCounter)
{
	int aStars = 0;
	while (aStars < static_cast<int>(theLine.tiers.size()) && theCounter >= theLine.tiers[aStars].threshold)
		++aStars;
	return aStars;
}

PlantStarTier PlantStarEffects(const PlantStarLine& theLine, int64_t theCounter)
{
	const int aStars = PlantStarLevel(theLine, theCounter);
	return aStars == 0 ? PlantStarTier{} : theLine.tiers[aStars - 1];
}
