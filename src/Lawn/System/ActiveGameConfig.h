#pragma once

#include <algorithm>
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
bool DayWaterways(std::uint8_t (&cells)[5][9]);
std::vector<std::string> BossMutatorHijackPool();
}
