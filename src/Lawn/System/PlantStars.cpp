#include "PlantStars.h"
#include "../../GameConstants.h"

#include <algorithm>

namespace
{
constexpr PlantStarLine PlantStarLines[] = {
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
