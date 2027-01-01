#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace ActiveGameConfig
{
inline constexpr std::size_t MaxBytes = 128 * 1024;
bool Set(std::string json, std::string_view hash);
void Reset();
std::uint64_t Revision();
bool HasOverrides();
std::string LanHostRequest();
bool ElementResistanceEnabled(int difficulty);
int ScoreThreshold(int stage, std::uint32_t drops);
int Int(std::string_view path, int fallback, int minimum, int maximum);
bool Flag(std::string_view path, bool fallback);
struct StormTier
{
	int interval, limit, chance, flagChance, low, high;
	bool football, explorer;
};
inline const std::string StormRoot = "map_mechanics.ancient_egypt.sandstorm.";
inline int StormTicks(const char* field, int fallback)
{
	return Int(StormRoot + field, fallback, 1, 600);
}
inline StormTier SandstormTier(bool score, int level)
{
	constexpr StormTier defaults[] = {
		{4,2,40,80,1,2,false,false}, {4,3,45,85,1,2,false,false},
		{4,4,50,90,1,3,true,true}, {3,5,55,95,2,3,true,true},
		{4,2,40,80,1,2,false,false}, {4,3,45,85,1,2,true,true},
		{4,4,50,90,1,3,true,true}, {3,0,65,100,1,3,true,true}
	};
	constexpr const char* names[] = {"race.fast.", "race.normal.", "race.hard.", "race.extreme.",
		"score.p1.", "score.p2.", "score.p3.", "score.p4."};
	const int index = score ? 3 + std::clamp(level, 1, 4) : std::clamp(level, 0, 3);
	const auto p = StormRoot + names[index];
	auto t = defaults[index];
	t.interval = Int(p + (index == 7 ? "everyNBatches" : "minWave"), t.interval, 1, 100);
	t.limit = Int(p + "maxTriggers", t.limit, 0, 100);
	t.chance = Int(p + "waveChancePercent", t.chance, 0, 100);
	t.flagChance = Int(p + "flagChancePercent", t.flagChance, 0, 100);
	t.low = Int(p + "minZombies", t.low, 1, 8);
	t.high = std::max(t.low, Int(p + "maxZombies", t.high, 1, 8));
	t.football = Flag(p + "allowFootball", t.football);
	t.explorer = Flag(p + "allowExplorer", t.explorer);
	return t;
}

inline int ReflectedFireGaugePercent()
{
	return Int("zombie_mechanics.iron_door.fire_burn_gauge_percent", 25, 0, 100);
}
std::int64_t Counter(std::string_view path, std::int64_t fallback);
double Number(std::string_view path, double fallback, double minimum, double maximum);
inline float WalkLimit(bool ice)
{
    return static_cast<float>(Number(ice ? "hex_corruption.globalMaxIceWalkSpeedMultiplier" :
        "hex_corruption.globalMaxWalkSpeedMultiplier", ice ? 2.4 : 2.2, 1.0, 10.0));
}
inline float JackRushSpeedMultiplier()
{
    return static_cast<float>(std::clamp(
        Number("zombie_mechanics.jack_rush_speed_multiplier", 1.65, -1e6, 1e6), 1.0, 3.0));
}
inline double MultiplayerBodyHealthBonusPerExtraSeat()
{
	return Number("waves.multiplayerBodyHealthBonusPerExtraSeat", 0.05, 0.0, 1.0);
}
inline bool SunflowerTrophyBonusEnabled()
{
	return Flag("sunflower_trophy_bonus.enabled", true);
}
inline int SunflowerTrophySelfPercent(int tier)
{
	if (tier == 2)
		return Int("sunflower_trophy_bonus.gold.selfPercent", 5, 0, 100);
	if (tier == 1)
		return Int("sunflower_trophy_bonus.silver.selfPercent", 3, 0, 100);
	return 0;
}
inline int SunflowerTrophyTeammatePercent(int tier)
{
	if (tier == 2)
		return Int("sunflower_trophy_bonus.gold.teammatePercent", 2, 0, 100);
	if (tier == 1)
		return Int("sunflower_trophy_bonus.silver.teammatePercent", 1, 0, 100);
	return 0;
}
inline bool PuppeteerEnabled()
{
	return Flag("boss_puppeteer.enabled", false);
}
inline int PuppeteerBossHp()
{
	return Int("boss_puppeteer.bossHp", 13500, 1000, 500000);
}
inline int PuppeteerPuppetHp()
{
	return Int("boss_puppeteer.puppetHp", 2700, 100, 100000);
}
inline int PuppeteerVisitDurationTicks()
{
	return Int("boss_puppeteer.visitDurationTicks", 3000, 500, 12000);
}
inline int PuppeteerExposedWindowTicks()
{
	return Int("boss_puppeteer.exposedWindowTicks", 800, 100, 3000);
}
inline int PuppeteerSummonIntervalTicks()
{
	return Int("boss_puppeteer.summonIntervalTicks", 700, 100, 3000);
}
inline int SnapdragonSunCost()
{
	return Int("snapdragon.sunCost", 150, 0, 9999);
}
inline int SnapdragonCooldownTicks()
{
	return std::max(1, static_cast<int>(std::lround(Number("snapdragon.cooldownSec", 7.5, 0.01, 600.0) * 100.0)));
}
inline int SnapdragonMaxHealth()
{
	return Int("snapdragon.maxHealth", Int("plant_health.80", 300, 1, 100000), 1, 100000);
}
inline int SnapdragonAttackIntervalTicks()
{
	return std::max(12, static_cast<int>(std::lround(Number("snapdragon.attackIntervalSec", 1.9, 0.12, 600.0) * 100.0)));
}
inline int SnapdragonBaseDamage()
{
	return Int("snapdragon.baseDamage", 30, 1, 100000);
}
inline int SnapdragonBurnBuildupPercent()
{
	return Int("snapdragon.burnBuildupPercent", 20, 0, 100);
}
inline int SnapdragonRangeColsForward()
{
	return Int("snapdragon.rangeColsForward", 2, 1, 9);
}
inline int SnapdragonRangeRowsHalf()
{
	return Int("snapdragon.rangeRowsHalf", 1, 0, 5);
}
inline int SnapdragonStar1AttackSpeedPercent()
{
	return Int("snapdragon.stars.star1AttackSpeedBonusPercent", 12, 0, 500);
}
inline int SnapdragonStar2BurnBuildupFlatBonus()
{
	return Int("snapdragon.stars.star2BurnBuildupFlatBonusPercent", 5, 0, 100);
}
inline int SnapdragonStar2ElementalTargetDamagePercent()
{
	return Int("snapdragon.stars.star2ElementalTargetDamageBonusPercent", 15, 0, 500);
}
inline int SnapdragonStar3HitsPerBurst()
{
	return Int("snapdragon.stars.star3HitsPerBurst", 4, 1, 100);
}
inline int SnapdragonStar3BurstRangeColsForward()
{
	return Int("snapdragon.stars.star3BurstRangeColsForward", 3, 1, 9);
}
inline double SnapdragonStar3BurstDamageMultiplier()
{
	return Number("snapdragon.stars.star3BurstDamageMultiplier", 1.5, 0.1, 10.0);
}
inline double SnapdragonStar3BurstBurnBuildupMultiplier()
{
	return Number("snapdragon.stars.star3BurstBurnBuildupMultiplier", 1.5, 0.1, 10.0);
}
inline double AncientEgyptExplorerWeightMultiplier()
{
	return Number("map_mechanics.ancient_egypt.explorerWeightMultiplier", 1.5, 0.1, 10.0);
}
inline double AncientEgyptTombRaiserWeightMultiplier()
{
	return Number("map_mechanics.ancient_egypt.tombRaiserWeightMultiplier", 1.5, 0.1, 10.0);
}
inline double AncientEgyptHighOccupancyMutatorScale()
{
	return Number("map_mechanics.ancient_egypt.highOccupancyMutatorScale", 0.6, 0.1, 1.0);
}
inline int AncientEgyptGravestoneMinCol()
{
	return Int("map_mechanics.ancient_egypt.gravestones.minCol", 4, 0, 8);
}
inline int AncientEgyptGravestoneMaxCol()
{
	return Int("map_mechanics.ancient_egypt.gravestones.maxCol", 8, 0, 8);
}
struct ZombieCcImmunityConfig
{
	bool enabled = true;
	double normalTriggerSec = 8.0;
	double normalDurationSec = 6.0;
	double eliteTriggerSec = 8.0;
	double eliteDurationSec = 9.0;
	double decayDelaySec = 2.0;
	double decayRatePerSec = 1.5;
	double warningThresholdRatio = 0.70;
	double immunePopupCooldownSec = 0.90;
};
inline bool ZombieCcImmunityEnabled()
{
	return Flag("zombie_cc_immunity.enabled", true);
}
inline ZombieCcImmunityConfig ZombieCcImmunity()
{
	return {
		Flag("zombie_cc_immunity.enabled", true),
		Number("zombie_cc_immunity.normalTriggerSec", 8.0, 0.1, 60.0),
		Number("zombie_cc_immunity.normalDurationSec", 6.0, 0.1, 60.0),
		Number("zombie_cc_immunity.eliteTriggerSec", 8.0, 0.1, 60.0),
		Number("zombie_cc_immunity.eliteDurationSec", 9.0, 0.1, 60.0),
		Number("zombie_cc_immunity.decayDelaySec", 2.0, 0.0, 30.0),
		Number("zombie_cc_immunity.decayRatePerSec", 1.5, 0.0, 30.0),
		Number("zombie_cc_immunity.warningThresholdRatio", 0.70, 0.0, 1.0),
		Number("zombie_cc_immunity.immunePopupCooldownSec", 0.90, 0.0, 10.0),
	};
}
inline int WeatherOnsetDelaySecRace()
{
	return Int("weather_system.timing.onsetDelaySecRace", 40, 0, 600);
}
inline int WeatherOnsetDelaySecScore()
{
	return Int("weather_system.timing.onsetDelaySecScore", 0, 0, 600);
}
inline int WeatherBloverClearDurationSec()
{
	return Int("weather_system.timing.bloverClearDurationSec", 25, 1, 600);
}
inline int WeatherPrecipitationSunIntervalMultiplier()
{
	return Int("weather_system.sun_spawn.precipitationIntervalMultiplier", 4, 1, 20);
}
inline int WeatherNonSnowIceDecayDelayTicks()
{
	return Int("weather_system.snow.non_snow_ice_decay_delay_ticks", 200, 0, 6000);
}
inline int WeatherNonSnowIceDecayBpPerTick()
{
	return Int("weather_system.snow.non_snow_ice_decay_bp_per_tick", 10, 0, 1000);
}
inline int WeatherBloverThawSpeedMultiplier()
{
	return Int("weather_system.snow.blover_thaw_speed_multiplier", 2, 1, 10);
}
inline int SoloHexSingleDrawCostUnits()
{
	return Int("solo_hex_warehouse.singleDrawCostUnits", 150, 1, 100000);
}
inline int SoloHexTenDrawCostUnits()
{
	return Int("solo_hex_warehouse.tenDrawCostUnits", 1350, 1, 1000000);
}
inline int SoloHexWeightSilver()
{
	return Int("solo_hex_warehouse.weights.silver", 60, 0, 1000);
}
inline int SoloHexWeightGold()
{
	return Int("solo_hex_warehouse.weights.gold", 30, 0, 1000);
}
inline int SoloHexWeightPrismatic()
{
	return Int("solo_hex_warehouse.weights.prismatic", 10, 0, 1000);
}
inline int SoloHexPityGoldEvery()
{
	return Int("solo_hex_warehouse.pity.goldEvery", 10, 1, 1000);
}
inline int SoloHexPityPrismaticEvery()
{
	return Int("solo_hex_warehouse.pity.prismaticEvery", 30, 1, 1000);
}
inline int SoloHexDefaultSlots()
{
	return Int("solo_hex_warehouse.slots.defaultUnlocked", 2, 1, 5);
}
inline int SoloHexMaxSlots()
{
	return Int("solo_hex_warehouse.slots.maxSlots", 5, 2, 5);
}
inline int SoloHexSlotUnlockCostUnits(int targetSlot)
{
	if (targetSlot == 3)
		return Int("solo_hex_warehouse.slots.unlockCostUnits.0", 500, 1, 1000000);
	if (targetSlot == 4)
		return Int("solo_hex_warehouse.slots.unlockCostUnits.1", 1500, 1, 1000000);
	if (targetSlot == 5)
		return Int("solo_hex_warehouse.slots.unlockCostUnits.2", 3500, 1, 1000000);
	return 0;
}
inline int SoloHexChargesPerDraw(int tier)
{
	if (tier >= 3)
		return Int("solo_hex_warehouse.chargesPerDraw.prismatic", 3, 1, 99);
	if (tier == 2)
		return Int("solo_hex_warehouse.chargesPerDraw.gold", 5, 1, 99);
	return Int("solo_hex_warehouse.chargesPerDraw.silver", 7, 1, 99);
}
inline int SoloHexMaxStackCharges()
{
	return Int("solo_hex_warehouse.maxStackCharges", 99, 1, 999);
}
inline int SoloHexSalvageUnitsPerCharge(int tier)
{
	if (tier >= 3)
		return Int("solo_hex_warehouse.salvageUnitsPerCharge.prismatic", 70, 1, 100000);
	if (tier == 2)
		return Int("solo_hex_warehouse.salvageUnitsPerCharge.gold", 16, 1, 100000);
	return Int("solo_hex_warehouse.salvageUnitsPerCharge.silver", 5, 1, 100000);
}
bool DayWaterways(std::uint8_t (&cells)[5][9]);
std::vector<std::string> BossMutatorHijackPool();
}
