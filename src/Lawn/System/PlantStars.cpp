#include "ActiveGameConfig.h"
#include "PlantStars.h"
#include "../../GameConstants.h"

#include <algorithm>
#include <string>

namespace
{
constexpr PlantStarLine PlantStarLines[] = {
	{SEED_SOLAR_SAGE, PlantStarStat::PurifiedZombies, {{
        {.threshold = 80, .cooldownReducePercent = 15},
        {.threshold = 320, .cooldownReducePercent = 15},
        {.threshold = 1200, .cooldownReducePercent = 15},
    }}},
    {SEED_SNAPDRAGON, PlantStarStat::ZombiesKilled, {{
		{.threshold = 1500, .ratePercent = 12},
		{.threshold = 7500, .ratePercent = 12, .snapdragonBurnBuildupBonus = 5, .snapdragonElemTargetDamagePercent = 15},
		{.threshold = 35000, .ratePercent = 12, .snapdragonBurnBuildupBonus = 5, .snapdragonElemTargetDamagePercent = 15,
			.snapdragonHitsPerBurst = 4, .snapdragonBurstRangeCols = 3, .snapdragonBurstDamagePercent = 150, .snapdragonBurstBurnPercent = 150},
	}}},
	{SEED_LIGHTNING_REED, PlantStarStat::ZombiesKilled, {{
		{.threshold = 1500, .ratePercent = 12},
		{.threshold = 7500, .ratePercent = 12, .reedBounces = 2, .reedBonusPercent = 20},
		{.threshold = 35000, .ratePercent = 12, .reedBounces = 2, .reedBonusPercent = 20,
			.reedEvery = 5, .reedDirectPercent = 250, .reedShockPercent = 200, .reedRadiusPx = 180,
			.reedChainPercent = 150, .reedBlastRadiusPx = 90, .reedBlastDamage = 25},
	}}},
	{SEED_BONKCHOY, PlantStarStat::ZombiesKilled, {{
		{.threshold = 1000, .ratePercent = 12},
		{.threshold = 5000, .ratePercent = 12, .bonkEnergyPercent = 35},
		{.threshold = 25000, .ratePercent = 12, .initialArmor = 500, .bonkEnergyPercent = 35,
			.bonkHealPercent = 35, .bonkSpeedPercent = 25, .bonkSpeedTicks = 400},
	}}},
	{SEED_PRIMAL_PEASHOOTER, PlantStarStat::ZombiesKilled, {{
		{.threshold = 1000, .ratePercent = 12},
		{.threshold = 5000, .ratePercent = 12, .rockControlBonus = 15, .rockHeavyDamagePercent = 20},
		{.threshold = 25000, .ratePercent = 12, .rockControlBonus = 15, .rockHeavyDamagePercent = 20,
			.rockEvery = 3, .rockDirectPercent = 150, .rockSplashPercent = 40, .rockRadiusPx = 60},
	}}},
	{SEED_PRIMAL_SUNFLOWER, PlantStarStat::SunProduced, {{
		{.threshold = 300000, .ratePercent = 12},
		{.threshold = 2000000, .ratePercent = 12, .healthPercent = 50, .cooldownReducePercent = 15},
		{.threshold = 30000000, .ratePercent = 12, .healthPercent = 50, .cooldownReducePercent = 15,
			.giantSunChancePercent = 25, .lossRefundTicks = 1000, .lossRefundCap = 50},
	}}},
	{SEED_ICEBERG_LETTUCE, PlantStarStat::EffectiveCasts, {{
		{.threshold = 80, .cooldownReducePercent = 15},
		{.threshold = 320, .cooldownReducePercent = 15, .icebergOuterPercent = 5},
		{.threshold = 1200, .cooldownReducePercent = 15, .icebergOuterPercent = 5,
			.icebergBuildupBonusPercent = 40, .icebergBlastDamage = 80},
	}}},
	{SEED_BLOOMERANG, PlantStarStat::ZombiesKilled, {{
		{.threshold = 1000, .ratePercent = 12},
		{.threshold = 5000, .ratePercent = 12, .extraPassHits = 1},
		{.threshold = 25000, .ratePercent = 12, .extraPassHits = 1, .returnDamagePercent = 50},
	}}},
	{SEED_SPIKEROCK, PlantStarStat::ZombiesKilled, {{
		{.threshold = 1500, .cooldownReducePercent = 15},
		{.threshold = 7500, .ratePercent = 10, .damagePercent = 15, .cooldownReducePercent = 15},
		{.threshold = 35000, .ratePercent = 10, .damagePercent = 15, .cooldownReducePercent = 15,
			.spikeRockHeavyDamagePercent = 25, .spikeRockReboundDamage = 250},
	}}},
	{SEED_COBCANNON, PlantStarStat::ZombiesKilled, {{
		{.threshold = 2000, .cooldownReducePercent = 15},
		{.threshold = 10000, .ratePercent = 12, .cooldownReducePercent = 15},
		{.threshold = 45000, .ratePercent = 12, .damagePercent = 15, .cooldownReducePercent = 15, .cobFlightReducePercent = 25},
	}}},
	{SEED_GLOOMSHROOM, PlantStarStat::ZombiesKilled, {{
		{.threshold = 1500, .cooldownReducePercent = 15},
		{.threshold = 7500, .ratePercent = 10, .healthPercent = 50, .cooldownReducePercent = 15},
		{.threshold = 35000, .ratePercent = 10, .healthPercent = 50, .cooldownReducePercent = 15, .extraBurstEvery = 3},
	}}},
	{SEED_CATTAIL, PlantStarStat::ZombiesKilled, {{
		{.threshold = 1500, .cooldownReducePercent = 15},
		{.threshold = 7500, .ratePercent = 10, .cooldownReducePercent = 15, .cattailSpikeSpeedPercent = 20},
		{.threshold = 35000, .ratePercent = 10, .cooldownReducePercent = 15, .extraBurstEvery = 3,
			.cattailSpikeSpeedPercent = 20, .cattailFallDamage = 100},
	}}},
	{SEED_GATLINGPEA, PlantStarStat::ZombiesKilled, {{
		{.threshold = 1500, .cooldownReducePercent = 15},
		{.threshold = 7500, .ratePercent = 10, .cooldownReducePercent = 15, .gatlingProjectileSpeedPercent = 15},
		{.threshold = 35000, .ratePercent = 10, .cooldownReducePercent = 15, .gatlingProjectileSpeedPercent = 15,
			.gatlingTailDamagePercent = 25, .gatlingTailArmorPercent = 25},
	}}},
	{SEED_TWINSUNFLOWER, PlantStarStat::SunProductionRounds, {{
		{.threshold = 300, .cooldownReducePercent = 15},
		{.threshold = 1200, .ratePercent = 12, .cooldownReducePercent = 15},
		{.threshold = 5000, .ratePercent = 12, .cooldownReducePercent = 15, .twinLargeSunEvery = 3},
	}}},
	{SEED_IMITATER, PlantStarStat::ImitaterTransforms, {{
		{.threshold = 100, .cooldownReducePercent = 12},
		{.threshold = 400, .cooldownReducePercent = 12, .armTimeReducePercent = 25, .imitaterRefundPercent = 50},
		{.threshold = 1500, .cooldownReducePercent = 12, .armTimeReducePercent = 25, .imitaterRefundPercent = 50, .imitaterBoost = true},
	}}},
	{SeedType::SEED_MARIGOLD, PlantStarStat::CoinsProduced, {{
		{.threshold = 200, .ratePercent = 15},
		{.threshold = 800, .ratePercent = 15, .cooldownReducePercent = 15, .marigoldGoldChanceBonusPercent = 15},
		{.threshold = 3000, .ratePercent = 15, .cooldownReducePercent = 15, .marigoldGoldChanceBonusPercent = 15, .marigoldSunChancePercent = 25},
	}}},
	{SeedType::SEED_MELONPULT, PlantStarStat::ZombiesKilled, {{
		{.threshold = 1500, .ratePercent = 10},
		{.threshold = 7500, .ratePercent = 10, .melonFlightPercent = 20, .melonSplashPercent = 45},
		{.threshold = 35000, .ratePercent = 10, .melonFlightPercent = 20, .melonSplashPercent = 45, .melonGiantEvery = 3},
	}}},
	{SEED_WINTERMELON, PlantStarStat::ZombiesKilled, {{
		{.threshold = 1500, .cooldownReducePercent = 15},
		{.threshold = 7500, .ratePercent = 8, .cooldownReducePercent = 15, .melonFlightPercent = 20},
		{.threshold = 35000, .ratePercent = 8, .chilledDamagePercent = 15, .cooldownReducePercent = 15,
			.melonFlightPercent = 20, .directFreezeBonusPercent = 5},
	}}},
	{SeedType::SEED_GARLIC, PlantStarStat::ZombiesRedirected, {{
		{.threshold = 150, .healthPercent = 25},
		{.threshold = 600, .healthPercent = 25, .garlicWeakness = true},
		{.threshold = 2500, .healthPercent = 25, .garlicWeakness = true, .garlicRegen = true},
	}}},
	{SeedType::SEED_KERNELPULT, PlantStarStat::ButterApplications, {{
		{.threshold = 300, .ratePercent = 12},
		{.threshold = 1200, .ratePercent = 12, .kernelButterChancePercent = 10, .kernelButterDamagePercent = 25},
		{.threshold = 5000, .ratePercent = 12, .kernelButterChancePercent = 10, .kernelButterDamagePercent = 25, .kernelBurstDamage = 20},
	}}},
	{SeedType::SEED_INSTANT_COFFEE, PlantStarStat::EffectiveCasts, {{
		{.threshold = 50, .cooldownReducePercent = 20, .coffeeDuration = 2000},
		{.threshold = 200, .cooldownReducePercent = 20, .coffeeDuration = 2000, .coffeeDamagePercent = 15, .coffeeHealPercent = 25},
		{.threshold = 800, .cooldownReducePercent = 20, .coffeeDuration = 2000, .coffeeDamagePercent = 15, .coffeeHealPercent = 25, .coffeeSpreadDuration = 1000},
	}}},
	{SeedType::SEED_CABBAGEPULT, PlantStarStat::ZombiesKilled, {{
		{.threshold = 1000, .ratePercent = 12},
		{.threshold = 5000, .ratePercent = 12, .cabbageFlightPercent = 25, .cabbageHealthyDamagePercent = 15},
		{.threshold = 25000, .ratePercent = 12, .cabbageFlightPercent = 25, .cabbageHealthyDamagePercent = 15, .cabbageExtraEvery = 3},
	}}},
	{SeedType::SEED_FLOWERPOT, PlantStarStat::CarrierSeconds, {{
		{.threshold = 3600, .cooldownReducePercent = 20},
		{.threshold = 18000, .healthPercent = 100, .cooldownReducePercent = 20, .potCarriedHealthPercent = 15},
		{.threshold = 72000, .healthPercent = 100, .cooldownReducePercent = 20, .potCarriedHealthPercent = 15,
			.potCarriedDamagePercent = 12, .potCarriedSunRatePercent = 12},
	}}},
	{SeedType::SEED_PUMPKINSHELL, PlantStarStat::DamageTaken, {{
		{.threshold = 500000, .cooldownReducePercent = 15},
		{.threshold = 2000000, .healthPercent = 15, .cooldownReducePercent = 15, .pumpkinAuraPercent = 8},
		{.threshold = 7500000, .healthPercent = 15, .cooldownReducePercent = 15, .initialArmor = 800,
			.pumpkinAuraPercent = 8, .pumpkinBreakStunTicks = PumpkinStars::BreakStunDuration},
	}}},
	{SeedType::SEED_MAGNETSHROOM, PlantStarStat::MetalItemsStolen, {{
		{.threshold = 100, .ratePercent = 25},
		{.threshold = 400, .ratePercent = 25, .rangeBonusPx = LAWN_TILE_WIDTH, .magnetPullDamage = 60},
		{.threshold = 1600, .ratePercent = 25, .rangeBonusPx = LAWN_TILE_WIDTH, .magnetPullDamage = 60, .magnetScrapDamage = 250},
	}}},
	{SeedType::SEED_SPLITPEA, PlantStarStat::ZombiesKilled, {{
		{.threshold = 1000, .ratePercent = 12},
		{.threshold = 5000, .ratePercent = 12, .splitFrontAssist = true},
		{.threshold = 25000, .ratePercent = 12, .splitRearDamagePercent = 35, .splitRearRatePercent = 25, .splitFrontAssist = true},
	}}},
	{SeedType::SEED_STARFRUIT, PlantStarStat::ZombiesKilled, {{
		{.threshold = 1500, .ratePercent = 10},
		{.threshold = 7500, .ratePercent = 10, .starFlightSpeedPercent = 20, .starNearDamagePercent = 15, .starNearRangePx = 200},
		{.threshold = 35000, .ratePercent = 10, .starFlightSpeedPercent = 20, .starNearDamagePercent = 15, .starNearRangePx = 200,
			.starGoldVolley = true},
	}}},
	{SeedType::SEED_CACTUS, PlantStarStat::ZombiesKilled, {{
		{.threshold = 1000, .ratePercent = 12},
		{.threshold = 5000, .ratePercent = 12, .armTimeReducePercent = 50, .cactusFallDamage = 100},
		{.threshold = 25000, .ratePercent = 12, .armTimeReducePercent = 50, .cactusFallDamage = 100,
			.cactusPierces = CactusStars::MaxPierces},
	}}},
	{SeedType::SEED_BLOVER, PlantStarStat::EffectiveCasts, {{
		{.threshold = 40, .cooldownReducePercent = 15, .bloverFogDurationPercent = 30},
		{.threshold = 160, .cooldownReducePercent = 15, .bloverFogDurationPercent = 30, .bloverGustDamage = 40},
		{.threshold = 600, .cooldownReducePercent = 15, .bloverFogDurationPercent = 30, .bloverGustDamage = 40, .bloverHaste = true},
	}}},
	{SeedType::SEED_SEASHROOM, PlantStarStat::ZombiesKilled, {{
		{.threshold = 200, .cooldownReducePercent = 20},
		{.threshold = 800, .ratePercent = 15, .cooldownReducePercent = 20, .rangeBonusPx = LAWN_TILE_WIDTH},
		{.threshold = 3500, .ratePercent = 15, .cooldownReducePercent = 20, .rangeBonusPx = LAWN_TILE_WIDTH, .tidalSpore = true},
	}}},
	{SeedType::SEED_PLANTERN, PlantStarStat::ActiveSeconds, {{
		{.threshold = 1800, .healthPercent = 50, .cooldownReducePercent = 20},
		{.threshold = 9000, .healthPercent = 50, .cooldownReducePercent = 20, .planternWarmAura = true},
		{.threshold = 36000, .healthPercent = 50, .cooldownReducePercent = 20, .planternFogBonusTiles = 1,
			.planternWarmAura = true, .planternExposure = true},
	}}},
	{SeedType::SEED_TORCHWOOD, PlantStarStat::PeasIgnited, {{
		{.threshold = 5000, .torchwoodDirectPercent = 10},
		{.threshold = 25000, .healthPercent = 100, .torchwoodDirectPercent = 10, .torchwoodBiteDamage = 30},
		{.threshold = 100000, .healthPercent = 100, .torchwoodDirectPercent = 10, .torchwoodBiteDamage = 30,
			.torchwoodBlueFireEvery = TorchwoodStars::IgnitionsPerBlueFire},
	}}},
	{SeedType::SEED_TALLNUT, PlantStarStat::DamageTaken, {{
		{.threshold = 800000, .healthPercent = 15},
		{.threshold = 3200000, .healthPercent = 15, .tallnutBiteReductionPercent = 15, .tallnutInterceptDamage = 150},
		{.threshold = 12000000, .healthPercent = 15, .initialArmor = 2000, .tallnutBiteReductionPercent = 15, .tallnutInterceptDamage = 150,
			.tallnutBreakHealPercent = 25, .tallnutBreakReductionPercent = 50},
	}}},
	{SeedType::SEED_JALAPENO, PlantStarStat::ZombiesKilled, {{
		{.threshold = 500, .cooldownReducePercent = 10},
		{.threshold = 2000, .damagePercent = 15, .cooldownReducePercent = 10, .armTimeReducePercent = 25},
		{.threshold = 10000, .damagePercent = 15, .cooldownReducePercent = 10, .armTimeReducePercent = 25, .jalapenoCrossFire = true},
	}}},
	{SeedType::SEED_SPIKEWEED, PlantStarStat::DamageDealt, {{
		{.threshold = 200000, .ratePercent = 15},
		{.threshold = 800000, .ratePercent = 15, .spikeSlowDuration = SpikeweedStars::SlowDuration},
		{.threshold = 3000000, .ratePercent = 15, .spikeSlowDuration = SpikeweedStars::SlowDuration, .spikeCrushCharges = 1},
	}}},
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
	{SeedType::SEED_THREEPEATER, PlantStarStat::ZombiesKilled, {{
		{.threshold = 1500, .ratePercent = 12},
		{.threshold = 7500, .ratePercent = 12, .threepeaterFocus = true},
		{.threshold = 35000, .ratePercent = 12, .ricochetChancePercent = 35, .threepeaterFocus = true},
	}}},
	{SeedType::SEED_TANGLEKELP, PlantStarStat::ZombiesKilled, {{
		{.threshold = 40, .cooldownReducePercent = 15},
		{.threshold = 160, .cooldownReducePercent = 15, .kelpVortexDamage = 200},
		{.threshold = 600, .cooldownReducePercent = 15, .kelpVortexDamage = 200, .kelpDoubleDrag = true},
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
		{.threshold = 350, .ratePercent = 12, .freezeBuildupPercent = 10},
		{.threshold = 1400, .ratePercent = 12, .chilledDamagePercent = 15, .freezeBuildupPercent = 10},
		{.threshold = 7500, .ratePercent = 12, .chilledDamagePercent = 15, .freezeBuildupPercent = 15},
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
				aTier.lilyAuraPerAdjPercent < 0 || aTier.lilyAuraMaxAdj < 0 ||
				aTier.ricochetChancePercent < 0 || aTier.ricochetChancePercent > 100 || aTier.kelpVortexDamage < 0 ||
				aTier.spikeSlowDuration < 0 || aTier.spikeSlowDuration > SpikeweedStars::SlowDuration ||
				aTier.spikeCrushCharges < 0 || aTier.spikeCrushCharges > 1 ||
				aTier.torchwoodDirectPercent < 0 || aTier.torchwoodBiteDamage < 0 ||
				aTier.torchwoodBlueFireEvery < 0 || aTier.torchwoodBlueFireEvery > 256 ||
				aTier.tallnutBiteReductionPercent < 0 || aTier.tallnutBiteReductionPercent >= 100 ||
				aTier.tallnutInterceptDamage < 0 || aTier.tallnutBreakHealPercent < 0 || aTier.tallnutBreakHealPercent > 100 ||
				aTier.tallnutBreakReductionPercent < 0 || aTier.tallnutBreakReductionPercent >= 100 ||
				aTier.planternFogBonusTiles < 0 || (aTier.planternExposure && !aTier.planternWarmAura) ||
				aTier.cactusFallDamage < 0 || aTier.cactusPierces < 0 || aTier.cactusPierces > CactusStars::MaxPierces ||
				aTier.bloverFogDurationPercent < 0 || aTier.bloverGustDamage < 0 ||
				aTier.splitRearDamagePercent < 0 || aTier.splitRearRatePercent < 0 || aTier.starFlightSpeedPercent < 0 ||
				aTier.starNearDamagePercent < 0 || aTier.starNearRangePx < 0 ||
				aTier.pumpkinAuraPercent < 0 || aTier.pumpkinBreakStunTicks < 0 ||
				aTier.magnetPullDamage < 0 || aTier.magnetScrapDamage < 0 ||
				aTier.marigoldGoldChanceBonusPercent < 0 || aTier.marigoldGoldChanceBonusPercent > 100 ||
				aTier.marigoldSunChancePercent < 0 || aTier.marigoldSunChancePercent > 100 ||
				aTier.melonFlightPercent < 0 || aTier.melonSplashPercent < 0 || aTier.melonSplashPercent > 100 ||
				aTier.melonGiantEvery < 0 || aTier.directFreezeBonusPercent < 0 || aTier.directFreezeBonusPercent > 100)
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
	case PlantStarStat::DamageDealt:
		return "damageDealt";
	case PlantStarStat::PeasIgnited:
		return "peasIgnited";
	case PlantStarStat::ActiveSeconds:
		return "activeSeconds";
	case PlantStarStat::PurifiedZombies: return "purifiedZombies";
	case PlantStarStat::EffectiveCasts:
		return "effectiveCasts";
	case PlantStarStat::MetalItemsStolen:
		return "metalItemsStolen";
	case PlantStarStat::ButterApplications:
		return "butterApplications";
	case PlantStarStat::ZombiesRedirected:
		return "zombiesRedirected";
	case PlantStarStat::CoinsProduced:
		return "coinsProduced";
	case PlantStarStat::ImitaterTransforms:
		return "imitaterTransforms";
	case PlantStarStat::SunProductionRounds:
		return "sunProductionRounds";
	}
	return {};
}

std::string_view PlantStarPlantKey(SeedType thePlant)
{
	switch (thePlant)
	{
	case SeedType::SEED_JALAPENO:
		return "jalapeno";
	case SeedType::SEED_SPIKEWEED:
		return "spikeweed";
	case SeedType::SEED_TALLNUT:
		return "tallnut";
	case SeedType::SEED_SEASHROOM:
		return "seashroom";
	case SeedType::SEED_PLANTERN:
		return "plantern";
	case SeedType::SEED_GARLIC:
		return "garlic";
	case SeedType::SEED_MARIGOLD:
		return "marigold";
	case SeedType::SEED_MELONPULT:
		return "melonpult";
	case SeedType::SEED_WINTERMELON:
		return "wintermelon";
	case SeedType::SEED_SPIKEROCK:
		return "spikerock";
	case SeedType::SEED_COBCANNON:
		return "cobcannon";
	case SeedType::SEED_CACTUS:
		return "cactus";
	case SeedType::SEED_BLOVER:
		return "blover";
	case SeedType::SEED_SPLITPEA:
		return "splitpea";
	case SeedType::SEED_STARFRUIT:
		return "starfruit";
	case SeedType::SEED_PUMPKINSHELL:
		return "pumpkin";
	case SeedType::SEED_CABBAGEPULT:
		return "cabbagepult";
	case SEED_KERNELPULT:
		return "kernelpult";
	case SEED_INSTANT_COFFEE:
		return "coffeebean";
	case SeedType::SEED_FLOWERPOT:
		return "flowerpot";
	case SeedType::SEED_MAGNETSHROOM:
		return "magnetshroom";
	case SeedType::SEED_SUNFLOWER:
		return "sunflower";
	case SeedType::SEED_SUNSHROOM:
		return "sunshroom";
	case SeedType::SEED_TWINSUNFLOWER:
		return "twinsunflower";
	case SeedType::SEED_GATLINGPEA:
		return "gatlingpea";
	case SeedType::SEED_GLOOMSHROOM:
		return "gloomshroom";
	case SeedType::SEED_CATTAIL:
		return "cattail";
	case SEED_SOLAR_SAGE: return "solar_sage";
	case SEED_SNAPDRAGON: return "snapdragon";
	case SEED_LIGHTNING_REED: return "lightning_reed";
	case SEED_BONKCHOY: return "bonkchoy";
	case SEED_PRIMAL_PEASHOOTER: return "primal_peashooter";
	case SEED_PRIMAL_SUNFLOWER: return "primal_sunflower";
	case SEED_ICEBERG_LETTUCE: return "iceberg_lettuce";
	case SEED_BLOOMERANG: return "bloomerang";
	case SeedType::SEED_PEASHOOTER:
		return "peashooter";
	case SeedType::SEED_REPEATER:
		return "repeater";
	case SeedType::SEED_THREEPEATER:
		return "threepeater";
	case SeedType::SEED_TANGLEKELP:
		return "tanglekelp";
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

namespace
{
struct StarIntField
{
	const char* name;
	int PlantStarTier::* member;
	int maximum;
};

constexpr StarIntField StarIntFields[] = {
	{"ratePercent", &PlantStarTier::ratePercent, 1000},
	{"damagePercent", &PlantStarTier::damagePercent, 1000},
	{"chilledDamagePercent", &PlantStarTier::chilledDamagePercent, 1000},
	{"healthPercent", &PlantStarTier::healthPercent, 1000},
	{"cooldownReducePercent", &PlantStarTier::cooldownReducePercent, 99},
	{"armTimeReducePercent", &PlantStarTier::armTimeReducePercent, 99},
	{"radiusPercent", &PlantStarTier::radiusPercent, 1000},
	{"initialArmor", &PlantStarTier::initialArmor, 100000},
	{"bigPeaChancePercent", &PlantStarTier::bigPeaChancePercent, 100},
	{"miniCherryChancePercent", &PlantStarTier::miniCherryChancePercent, 100},
	{"potatoRearmChancePercent", &PlantStarTier::potatoRearmChancePercent, 100},
	{"burstFocusDamagePercent", &PlantStarTier::burstFocusDamagePercent, 1000},
	{"rangeBonusPx", &PlantStarTier::rangeBonusPx, 100000},
	{"growTimeReducePercent", &PlantStarTier::growTimeReducePercent, 99},
	{"matureSunValue", &PlantStarTier::matureSunValue, 100000},
	{"crowdDamagePercent", &PlantStarTier::crowdDamagePercent, 1000},
	{"corrodeBonusPercent", &PlantStarTier::corrodeBonusPercent, 1000},
	{"corrodeArmorExtraPercent", &PlantStarTier::corrodeArmorExtraPercent, 1000},
	{"graveSunValue", &PlantStarTier::graveSunValue, 100000},
	{"hypnoHealthPercent", &PlantStarTier::hypnoHealthPercent, 100},
	{"hypnoDamagePercent", &PlantStarTier::hypnoDamagePercent, 100},
	{"longRangeDamagePercent", &PlantStarTier::longRangeDamagePercent, 1000},
	{"longRangePx", &PlantStarTier::longRangePx, 100000},
	{"hideDamageReducePercent", &PlantStarTier::hideDamageReducePercent, 99},
	{"damageFlat", &PlantStarTier::damageFlat, 100000},
	{"craterDurationReducePercent", &PlantStarTier::craterDurationReducePercent, 99},
	{"lilyHealIntervalTicks", &PlantStarTier::lilyHealIntervalTicks, 100000},
	{"lilyHealPercent", &PlantStarTier::lilyHealPercent, 1000},
	{"lilyHealMinAmount", &PlantStarTier::lilyHealMinAmount, 100000},
	{"lilyAuraPerAdjPercent", &PlantStarTier::lilyAuraPerAdjPercent, 1000},
	{"lilyAuraMaxAdj", &PlantStarTier::lilyAuraMaxAdj, 100000},
	{"ricochetChancePercent", &PlantStarTier::ricochetChancePercent, 100},
	{"kelpVortexDamage", &PlantStarTier::kelpVortexDamage, 100000},
	{"spikeSlowDuration", &PlantStarTier::spikeSlowDuration, SpikeweedStars::SlowDuration},
	{"spikeCrushCharges", &PlantStarTier::spikeCrushCharges, 1},
	{"torchwoodDirectPercent", &PlantStarTier::torchwoodDirectPercent, 1000},
	{"torchwoodBiteDamage", &PlantStarTier::torchwoodBiteDamage, 100000},
	{"torchwoodBlueFireEvery", &PlantStarTier::torchwoodBlueFireEvery, 256},
	{"tallnutBiteReductionPercent", &PlantStarTier::tallnutBiteReductionPercent, 99},
	{"tallnutInterceptDamage", &PlantStarTier::tallnutInterceptDamage, 100000},
	{"tallnutBreakHealPercent", &PlantStarTier::tallnutBreakHealPercent, 100},
	{"tallnutBreakReductionPercent", &PlantStarTier::tallnutBreakReductionPercent, 99},
	{"planternFogBonusTiles", &PlantStarTier::planternFogBonusTiles, 100000},
	{"cactusFallDamage", &PlantStarTier::cactusFallDamage, 100000},
	{"rockControlBonus", &PlantStarTier::rockControlBonus, 100},
	{"rockHeavyDamagePercent", &PlantStarTier::rockHeavyDamagePercent, 1000},
	{"rockEvery", &PlantStarTier::rockEvery, 100},
	{"rockDirectPercent", &PlantStarTier::rockDirectPercent, 1000},
	{"rockSplashPercent", &PlantStarTier::rockSplashPercent, 1000},
	{"reedBounces", &PlantStarTier::reedBounces, 20},
	{"reedBonusPercent", &PlantStarTier::reedBonusPercent, 500},
	{"reedEvery", &PlantStarTier::reedEvery, 1000},
	{"reedDirectPercent", &PlantStarTier::reedDirectPercent, 1000},
	{"reedShockPercent", &PlantStarTier::reedShockPercent, 1000},
	{"reedRadiusPx", &PlantStarTier::reedRadiusPx, 1000},
	{"reedChainPercent", &PlantStarTier::reedChainPercent, 1000},
	{"reedBlastRadiusPx", &PlantStarTier::reedBlastRadiusPx, 1000},
	{"reedBlastDamage", &PlantStarTier::reedBlastDamage, 100000},
	{"bonkEnergyPercent", &PlantStarTier::bonkEnergyPercent, 500},
	{"bonkHealPercent", &PlantStarTier::bonkHealPercent, 100},
	{"bonkSpeedPercent", &PlantStarTier::bonkSpeedPercent, 500},
	{"bonkSpeedTicks", &PlantStarTier::bonkSpeedTicks, 60000},
	{"rockRadiusPx", &PlantStarTier::rockRadiusPx, 800},
	{"giantSunChancePercent", &PlantStarTier::giantSunChancePercent, 100},
	{"lossRefundTicks", &PlantStarTier::lossRefundTicks, 60000},
	{"lossRefundCap", &PlantStarTier::lossRefundCap, 9999},
	{"icebergOuterPercent", &PlantStarTier::icebergOuterPercent, 100},
	{"icebergBuildupBonusPercent", &PlantStarTier::icebergBuildupBonusPercent, 1000},
	{"icebergBlastDamage", &PlantStarTier::icebergBlastDamage, 100000},
	{"extraPassHits", &PlantStarTier::extraPassHits, 7},
	{"returnDamagePercent", &PlantStarTier::returnDamagePercent, 1000},
	{"cactusPierces", &PlantStarTier::cactusPierces, CactusStars::MaxPierces},
	{"bloverFogDurationPercent", &PlantStarTier::bloverFogDurationPercent, 1000},
	{"bloverGustDamage", &PlantStarTier::bloverGustDamage, 100000},
	{"splitRearDamagePercent", &PlantStarTier::splitRearDamagePercent, 1000},
	{"splitRearRatePercent", &PlantStarTier::splitRearRatePercent, 1000},
	{"starFlightSpeedPercent", &PlantStarTier::starFlightSpeedPercent, 1000},
	{"starNearDamagePercent", &PlantStarTier::starNearDamagePercent, 1000},
	{"starNearRangePx", &PlantStarTier::starNearRangePx, 100000},
	{"pumpkinAuraPercent", &PlantStarTier::pumpkinAuraPercent, 1000},
	{"pumpkinBreakStunTicks", &PlantStarTier::pumpkinBreakStunTicks, 100000},
	{"magnetPullDamage", &PlantStarTier::magnetPullDamage, 100000},
	{"magnetScrapDamage", &PlantStarTier::magnetScrapDamage, 100000},
	{"cabbageFlightPercent", &PlantStarTier::cabbageFlightPercent, 1000},
	{"cabbageHealthyDamagePercent", &PlantStarTier::cabbageHealthyDamagePercent, 1000},
	{"cabbageExtraEvery", &PlantStarTier::cabbageExtraEvery, 100000},
	{"potCarriedHealthPercent", &PlantStarTier::potCarriedHealthPercent, 1000},
	{"potCarriedDamagePercent", &PlantStarTier::potCarriedDamagePercent, 1000},
	{"potCarriedSunRatePercent", &PlantStarTier::potCarriedSunRatePercent, 1000},
	{"kernelButterChancePercent", &PlantStarTier::kernelButterChancePercent, 100},
	{"kernelButterDamagePercent", &PlantStarTier::kernelButterDamagePercent, 1000},
	{"kernelBurstDamage", &PlantStarTier::kernelBurstDamage, 100000},
	{"coffeeDuration", &PlantStarTier::coffeeDuration, 100000},
	{"coffeeDamagePercent", &PlantStarTier::coffeeDamagePercent, 1000},
	{"coffeeHealPercent", &PlantStarTier::coffeeHealPercent, 1000},
	{"coffeeSpreadDuration", &PlantStarTier::coffeeSpreadDuration, 100000},
	{"marigoldGoldChanceBonusPercent", &PlantStarTier::marigoldGoldChanceBonusPercent, 100},
	{"marigoldSunChancePercent", &PlantStarTier::marigoldSunChancePercent, 100},
	{"melonFlightPercent", &PlantStarTier::melonFlightPercent, 1000},
	{"melonSplashPercent", &PlantStarTier::melonSplashPercent, 100},
	{"melonGiantEvery", &PlantStarTier::melonGiantEvery, 100000},
	{"directFreezeBonusPercent", &PlantStarTier::directFreezeBonusPercent, 100},
	{"imitaterRefundPercent", &PlantStarTier::imitaterRefundPercent, 1000},
	{"gatlingProjectileSpeedPercent", &PlantStarTier::gatlingProjectileSpeedPercent, 1000},
	{"gatlingTailDamagePercent", &PlantStarTier::gatlingTailDamagePercent, 1000},
	{"gatlingTailArmorPercent", &PlantStarTier::gatlingTailArmorPercent, 1000},
	{"twinLargeSunEvery", &PlantStarTier::twinLargeSunEvery, 100000},
	{"extraBurstEvery", &PlantStarTier::extraBurstEvery, 100000},
	{"cattailSpikeSpeedPercent", &PlantStarTier::cattailSpikeSpeedPercent, 1000},
	{"cattailFallDamage", &PlantStarTier::cattailFallDamage, 100000},
	{"spikeRockHeavyDamagePercent", &PlantStarTier::spikeRockHeavyDamagePercent, 1000},
	{"spikeRockReboundDamage", &PlantStarTier::spikeRockReboundDamage, 100000},
	{"cobFlightReducePercent", &PlantStarTier::cobFlightReducePercent, 99},
	{"freezeBuildupPercent", &PlantStarTier::freezeBuildupPercent, 1000},
};

struct StarFlagField
{
	const char* name;
	bool PlantStarTier::* member;
};

constexpr StarFlagField StarFlagFields[] = {
	{"imitaterBoost", &PlantStarTier::imitaterBoost},
	{"garlicWeakness", &PlantStarTier::garlicWeakness},
	{"garlicRegen", &PlantStarTier::garlicRegen},
	{"threepeaterFocus", &PlantStarTier::threepeaterFocus},
	{"kelpDoubleDrag", &PlantStarTier::kelpDoubleDrag},
	{"jalapenoCrossFire", &PlantStarTier::jalapenoCrossFire},
	{"tidalSpore", &PlantStarTier::tidalSpore},
	{"planternWarmAura", &PlantStarTier::planternWarmAura},
	{"planternExposure", &PlantStarTier::planternExposure},
	{"bloverHaste", &PlantStarTier::bloverHaste},
	{"splitFrontAssist", &PlantStarTier::splitFrontAssist},
	{"starGoldVolley", &PlantStarTier::starGoldVolley},
	{"instantSun", &PlantStarTier::instantSun},
	{"armorBreakShockwave", &PlantStarTier::armorBreakShockwave},
	{"pulseTripleShot", &PlantStarTier::pulseTripleShot},
	{"sporeBurst", &PlantStarTier::sporeBurst},
	{"hypnoContagion", &PlantStarTier::hypnoContagion},
	{"calmMind", &PlantStarTier::calmMind},
	{"sniperShot", &PlantStarTier::sniperShot},
	{"iceShroomAftershock", &PlantStarTier::iceShroomAftershock},
	{"doomShroomRadiation", &PlantStarTier::doomShroomRadiation},
	{"squashSecondSmash", &PlantStarTier::squashSecondSmash},
};
}

std::span<const PlantStarLine> GetPlantStarLines()
{
	if (!ActiveGameConfig::HasOverrides())
		return PlantStarLines;
	static auto aLines = std::to_array(PlantStarLines);
	static std::uint64_t aRevision = 0;
	if (aRevision == ActiveGameConfig::Revision())
		return aLines;
	aRevision = ActiveGameConfig::Revision();
	std::ranges::copy(PlantStarLines, aLines.begin());
	for (auto& aLine : aLines)
	{
		const auto aPlant = "plant_stars." + std::string(PlantStarPlantKey(aLine.plant)) + ".";
		const auto aDefaultTiers = aLine.tiers;
		for (std::size_t i = 0; i < aLine.tiers.size(); ++i)
		{
			auto& aTier = aLine.tiers[i];
			const auto aPrefix = aPlant + std::to_string(i + 1) + ".";
			aTier.threshold = ActiveGameConfig::Counter(aPrefix + "threshold", aTier.threshold);
			for (const auto& aField : StarIntFields)
			{
				auto& aValue = aTier.*aField.member;
				aValue = ActiveGameConfig::Int(aPrefix + aField.name, aValue, 0, aField.maximum);
			}
			for (const auto& aField : StarFlagFields)
			{
				auto& aValue = aTier.*aField.member;
				aValue = ActiveGameConfig::Flag(aPrefix + aField.name, aValue);
			}
			aTier.planternExposure = aTier.planternExposure && aTier.planternWarmAura;
		}
		if (aLine.plant == SEED_SOLAR_SAGE)
        {
            for (int i = 0; i < 3; ++i)
            {
                auto& tier = aLine.tiers[i];
                tier.threshold = ActiveGameConfig::Counter("solar_sage.stars.thresholds." + std::to_string(i), tier.threshold);
                tier.cooldownReducePercent = ActiveGameConfig::Int("solar_sage.stars.star1CooldownReductionPercent", 15, 0, 99);
            }
        }
        if (aLine.plant == SEED_SNAPDRAGON)
		{
			const int star1Speed = ActiveGameConfig::SnapdragonStar1AttackSpeedPercent();
			const int star2Burn = ActiveGameConfig::SnapdragonStar2BurnBuildupFlatBonus();
			const int star2ElemDmg = ActiveGameConfig::SnapdragonStar2ElementalTargetDamagePercent();
			const int star3Hits = ActiveGameConfig::SnapdragonStar3HitsPerBurst();
			const int star3Cols = ActiveGameConfig::SnapdragonStar3BurstRangeColsForward();
			const int star3DmgPct = static_cast<int>(std::lround(ActiveGameConfig::SnapdragonStar3BurstDamageMultiplier() * 100.0));
			const int star3BurnPct = static_cast<int>(std::lround(ActiveGameConfig::SnapdragonStar3BurstBurnBuildupMultiplier() * 100.0));
			aLine.tiers[0].threshold = ActiveGameConfig::Counter("snapdragon.stars.thresholds.0", aLine.tiers[0].threshold);
			aLine.tiers[1].threshold = ActiveGameConfig::Counter("snapdragon.stars.thresholds.1", aLine.tiers[1].threshold);
			aLine.tiers[2].threshold = ActiveGameConfig::Counter("snapdragon.stars.thresholds.2", aLine.tiers[2].threshold);
			for (auto& aTier : aLine.tiers)
				aTier.ratePercent = star1Speed;
			for (std::size_t idx : {1u, 2u})
			{
				aLine.tiers[idx].snapdragonBurnBuildupBonus = star2Burn;
				aLine.tiers[idx].snapdragonElemTargetDamagePercent = star2ElemDmg;
			}
			aLine.tiers[2].snapdragonHitsPerBurst = star3Hits;
			aLine.tiers[2].snapdragonBurstRangeCols = star3Cols;
			aLine.tiers[2].snapdragonBurstDamagePercent = star3DmgPct;
			aLine.tiers[2].snapdragonBurstBurnPercent = star3BurnPct;
		}
		if (aLine.tiers[0].threshold >= aLine.tiers[1].threshold ||
			aLine.tiers[1].threshold >= aLine.tiers[2].threshold)
		{
			for (std::size_t i = 0; i < aLine.tiers.size(); ++i)
				aLine.tiers[i].threshold = aDefaultTiers[i].threshold;
		}
	}
	return aLines;
}

const PlantStarLine* FindPlantStarLine(SeedType thePlant)
{
	const auto aLines = GetPlantStarLines();
	const auto anEntry = std::ranges::find(aLines, thePlant, &PlantStarLine::plant);
	return anEntry == aLines.end() ? nullptr : &*anEntry;
}

int PlantStarLevel(const PlantStarLine& theLine, int64_t theCounter)
{
	int aStars = 0;
	while (aStars < static_cast<int>(theLine.tiers.size()) && theCounter >= theLine.tiers[aStars].threshold)
		++aStars;
	return aStars;
}

PlantStarTier PlantStarEffectsForLevel(const PlantStarLine& theLine, int theStarLevel)
{
	if (theStarLevel <= 0)
		return {};
	const int aClamped = std::min(theStarLevel, static_cast<int>(theLine.tiers.size()));
	return theLine.tiers[aClamped - 1];
}

PlantStarTier PlantStarEffects(const PlantStarLine& theLine, int64_t theCounter)
{
	return PlantStarEffectsForLevel(theLine, PlantStarLevel(theLine, theCounter));
}
