#pragma once

#include "../../ConstEnums.h"

#include <array>
#include <cstdint>
#include <span>
#include <string_view>

enum class PlantStarStat
{
	SunProduced,
	ZombiesKilled,
	ProjectilesConverted,
	TimesUsed,
	DamageTaken,
	GravesEaten,
	ZombiesHypnotized,
	ZombiesFrozen,
	CarrierSeconds
};

std::string_view PlantStarStatKey(PlantStarStat theStat);
// Empty for plants without a star save entry.
std::string_view PlantStarPlantKey(SeedType thePlant);

// Each tier stores the absolute passive state at that rank; the highest
// achieved tier applies as a whole (tiers do not stack with each other).
struct PlantStarTier
{
	int64_t threshold = 0;
	int ratePercent = 0;
	int damagePercent = 0;
	int chilledDamagePercent = 0;
	int healthPercent = 0;
	int cooldownReducePercent = 0;
	int armTimeReducePercent = 0;
	int radiusPercent = 0;
	int initialArmor = 0;
	int bigPeaChancePercent = 0;
	int miniCherryChancePercent = 0;
	int potatoRearmChancePercent = 0;
	int burstFocusDamagePercent = 0;
	int rangeBonusPx = 0;
	int growTimeReducePercent = 0;
	int matureSunValue = 0;
	int crowdDamagePercent = 0;
	int corrodeBonusPercent = 0;
	int corrodeArmorExtraPercent = 0;
	int graveSunValue = 0;
	int hypnoHealthPercent = 0;
	int hypnoDamagePercent = 0;
	int longRangeDamagePercent = 0;
	int longRangePx = 0;
	int hideDamageReducePercent = 0;
	int damageFlat = 0;
	int craterDurationReducePercent = 0;
	int lilyHealIntervalTicks = 0;
	int lilyHealPercent = 0;
	int lilyHealMinAmount = 0;
	int lilyAuraPerAdjPercent = 0;
	int lilyAuraMaxAdj = 0;
	bool instantSun = false;
	bool freezeMeterOnChilled = false;
	bool armorBreakShockwave = false;
	bool pulseTripleShot = false;
	bool sporeBurst = false;
	bool hypnoContagion = false;
	bool calmMind = false;
	bool sniperShot = false;
	bool iceShroomAftershock = false;
	bool doomShroomRadiation = false;
	bool squashSecondSmash = false;
};

namespace IceShroomAftershock
{
constexpr int FreezeDuration = 400;
constexpr int Damage = 60;
constexpr int RadiusPx = 64;
constexpr int TargetCooldown = 50;
constexpr float FreezeMeter = 0.35f;
}

namespace DoomShroomRadiation
{
constexpr int Damage = 20;
constexpr int Duration = 1200;
constexpr int TickInterval = 50;
constexpr int GridRadius = 1;
}

struct PlantStarLine
{
	SeedType plant;
	PlantStarStat stat;
	std::array<PlantStarTier, 3> tiers;
};

std::span<const PlantStarLine> GetPlantStarLines();
const PlantStarLine* FindPlantStarLine(SeedType thePlant);
int PlantStarLevel(const PlantStarLine& theLine, int64_t theCounter);
PlantStarTier PlantStarEffects(const PlantStarLine& theLine, int64_t theCounter);
