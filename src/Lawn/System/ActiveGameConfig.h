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
bool Flag(std::string_view path, bool fallback);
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
bool DayWaterways(std::uint8_t (&cells)[5][9]);
std::vector<std::string> BossMutatorHijackPool();
}
