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
	CarrierSeconds,
	DamageDealt,
	PeasIgnited,
	ActiveSeconds,
	EffectiveCasts,
	MetalItemsStolen,
	ButterApplications,
	ZombiesRedirected,
	CoinsProduced,
	ImitaterTransforms,
	SunProductionRounds,
	PurifiedZombies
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
	int ricochetChancePercent = 0;
	int kelpVortexDamage = 0;
	int spikeSlowDuration = 0;
	int spikeCrushCharges = 0;
	int torchwoodDirectPercent = 0;
	int torchwoodBiteDamage = 0;
	int torchwoodBlueFireEvery = 0;
	int tallnutBiteReductionPercent = 0;
	int tallnutInterceptDamage = 0;
	int tallnutBreakHealPercent = 0;
	int tallnutBreakReductionPercent = 0;
	int planternFogBonusTiles = 0;
	int cactusFallDamage = 0;
	int cactusPierces = 0;
	int extraPassHits = 0;
	int returnDamagePercent = 0;
	int bloverFogDurationPercent = 0;
	int bloverGustDamage = 0;
	int splitRearDamagePercent = 0;
	int splitRearRatePercent = 0;
	int starFlightSpeedPercent = 0;
	int starNearDamagePercent = 0;
	int starNearRangePx = 0;
	int pumpkinAuraPercent = 0;
	int pumpkinBreakStunTicks = 0;
	int magnetPullDamage = 0;
	int magnetScrapDamage = 0;
	int cabbageFlightPercent = 0;
	int cabbageHealthyDamagePercent = 0;
	int cabbageExtraEvery = 0;
	int potCarriedHealthPercent = 0;
	int potCarriedDamagePercent = 0;
	int potCarriedSunRatePercent = 0;
	int kernelButterChancePercent = 0;
	int kernelButterDamagePercent = 0;
	int kernelBurstDamage = 0;
	int coffeeDuration = 0;
	int coffeeDamagePercent = 0;
	int coffeeHealPercent = 0;
	int coffeeSpreadDuration = 0;
	int marigoldGoldChanceBonusPercent = 0;
	int marigoldSunChancePercent = 0;
	int melonFlightPercent = 0;
	int melonSplashPercent = 0;
	int melonGiantEvery = 0;
	int directFreezeBonusPercent = 0;
	int imitaterRefundPercent = 0;
	int gatlingProjectileSpeedPercent = 0;
	int gatlingTailDamagePercent = 0;
	int gatlingTailArmorPercent = 0;
	int twinLargeSunEvery = 0;
	int extraBurstEvery = 0;
	int cattailSpikeSpeedPercent = 0;
	int cattailFallDamage = 0;
	int spikeRockHeavyDamagePercent = 0;
	int spikeRockReboundDamage = 0;
	int cobFlightReducePercent = 0;
	int icebergOuterPercent = 0;
	int icebergBuildupBonusPercent = 0;
	int icebergBlastDamage = 0;
	int giantSunChancePercent = 0;
	int lossRefundTicks = 0;
	int lossRefundCap = 0;
	int rockControlBonus = 0;
	int rockHeavyDamagePercent = 0;
	int rockEvery = 0;
	int rockDirectPercent = 0;
	int rockSplashPercent = 0;
	int rockRadiusPx = 0;
	int bonkEnergyPercent = 0;
	int bonkHealPercent = 0;
	int bonkSpeedPercent = 0;
	int bonkSpeedTicks = 0;
	int reedBounces = 0;
	int reedBonusPercent = 0;
	int reedEvery = 0;
	int reedDirectPercent = 0;
	int reedShockPercent = 0;
	int reedRadiusPx = 0;
	int reedChainPercent = 0;
	int reedBlastRadiusPx = 0;
	int reedBlastDamage = 0;
	int snapdragonBurnBuildupBonus = 0;
	int snapdragonElemTargetDamagePercent = 0;
	int snapdragonHitsPerBurst = 0;
	int snapdragonBurstRangeCols = 0;
	int snapdragonBurstDamagePercent = 0;
	int snapdragonBurstBurnPercent = 0;
	bool imitaterBoost = false;
	bool garlicWeakness = false;
	bool garlicRegen = false;
	bool threepeaterFocus = false;
	bool kelpDoubleDrag = false;
	bool jalapenoCrossFire = false;
	bool tidalSpore = false;
	bool planternWarmAura = false;
	bool planternExposure = false;
	bool bloverHaste = false;
	bool splitFrontAssist = false;
	bool starGoldVolley = false;
	bool instantSun = false;
	int freezeBuildupPercent = 0;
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

namespace GarlicStars
{
constexpr int WeakDuration = 300;
constexpr int WeakDamagePercent = 10;
constexpr int OutOfCombatDuration = 500;
constexpr int RegenInterval = 100;
constexpr int RegenHealth = 20;
}

namespace MarigoldStars
{
constexpr int BonusSunValue = 25;
}

namespace ImitaterStars
{
constexpr int BoostPercent = 10;
constexpr int RefundStep = 5;
}

namespace GatlingPeaStars
{
constexpr int BurstSize = 4;
constexpr int MinSubInterval = 5;
constexpr int MaxSubInterval = 10;
constexpr int SubIntervalDivisor = 6;
constexpr int Windup = 32;
}

struct PlantBurstTiming
{
	int shots;
	int maxSubInterval;
	int subIntervalDivisor;
	int windup;
};

inline constexpr PlantBurstTiming GloomShroomBurst{4, 15, 7, 74};
inline constexpr PlantBurstTiming CattailBurst{2, 12, 5, 31};
inline constexpr float CattailSpikeBaseSpeed = 2.0f;

namespace SpikeRockTuning
{
constexpr int BaseDurability = 9;
constexpr int HealthPerDurability = 50;
constexpr int FirstHit = 70;
constexpr int SecondHit = 32;
}

namespace CobCannonTuning
{
constexpr float CompressedScaleX = 0.5f;
constexpr float CompressedOffsetX = 5.0f;
constexpr int ChargeDuration = 475;
constexpr int InitialArmDuration = 500;
constexpr int AscentDuration = 88;
constexpr int DescentDuration = 84;
constexpr float ApexHeight = -704.0f;
constexpr float ImpactHeight = -32.0f;
constexpr float AscentHorizontalSpeed = 0.001f;
constexpr int BlastRadius = 115;
constexpr int BlastRowRange = 1;
}

namespace MelonPultStars
{
constexpr double GiantDamageMultiplier = 1.5;
constexpr int GiantSplashBonusPx = 40;
constexpr float GiantDrawScale = 1.5f;
}

namespace ThreepeaterStars
{
constexpr int MaxSubInterval = 10;
constexpr int RicochetRangePx = 120;
constexpr double RicochetDamageMultiplier = 0.75;
}

namespace TangleKelpStars
{
constexpr int VortexRangePx = 80;
constexpr int SecondTargetRangePx = 64;
constexpr int SlowDuration = 300;
constexpr float SlowMultiplier = 0.6f;
constexpr int ResistantTargetDamage = 1800;
}

namespace JalapenoStars
{
constexpr double CrossFireMultiplier = 0.5;
}

namespace SpikeweedStars
{
constexpr int SlowDuration = 150;
constexpr float SlowMultiplier = 0.75f;
constexpr int CrushImmunityDuration = 50;
constexpr int ShardDamage = 250;
constexpr int ShardRangePx = 80;
}

namespace TorchwoodStars
{
constexpr int BiteDamageInterval = 100;
constexpr int IgnitionsPerBlueFire = 5;
constexpr int BlueFireDirectPercent = 35;
constexpr double BlueFireSplashPoolMultiplier = 1.5;
constexpr int BlueFireSplashTargetCap = 18;
constexpr int BigFireSplashPool = 80;
}

namespace TallnutStars
{
constexpr int InterceptStunDuration = 150;
constexpr int PostBreakDuration = 400;
constexpr int DamageRemainderScale = 10000;
}

namespace SeaShroomStars
{
constexpr int ShotsPerTidalSpore = 4;
constexpr double TidalDamageMultiplier = 1.5;
constexpr float KnockbackPx = 40.0f;
constexpr int KnockbackCooldown = 150;
}

namespace PlanternStars
{
constexpr int AuraRadius = 1;
constexpr int RateBonusPercent = 8;
constexpr int ExposurePercent = 12;
constexpr int TicksPerSecond = 100;
}

namespace CactusStars
{
constexpr int MaxPierces = 2;
constexpr double PierceDamageMultiplier = 0.6;
}

namespace BloverStars
{
constexpr int FogClearTicks = 2400;
constexpr int FogAnimationTicks = 4000;
constexpr float KnockbackPx = 60.0f;
constexpr int KnockbackCooldown = 400;
constexpr int HasteDuration = 500;
constexpr int HastePercent = 20;
}

namespace SplitPeaStars
{
constexpr int FrontAssistEvery = 3;
constexpr int AssistedFrontBurstSize = 2;
constexpr int RearBurstSize = 2;
constexpr int MaxSubInterval = 10;
constexpr int Windup = 25;
constexpr float RearKnockbackPx = 32.0f;
constexpr int RearKnockbackCooldown = 150;
}

namespace StarfruitStars
{
constexpr int GoldVolleyEvery = 3;
constexpr int GoldPierces = 1;
constexpr double GoldStarDamageMultiplier = 1.5;
}

namespace PumpkinStars
{
constexpr int StunRangePx = 40;
constexpr int BreakStunDuration = 100;
}

namespace CabbagePultStars
{
	inline constexpr int MinSubInterval = 8;
	inline constexpr int MaxSubInterval = 15;
	inline constexpr int SubIntervalDivisor = 3;
	inline constexpr int HealthyTargetPercent = 50;
	inline constexpr double ExtraDamageMultiplier = 0.75;
}

namespace FlowerPotStars
{
	inline constexpr int TicksPerSecond = 100;
}

namespace KernelPultStars
{
	inline constexpr bool CanBurst(SeedType source, ProjectileType shot, bool meteor, int burstDamage, int butterTicks)
	{
		return !meteor && source == SEED_KERNELPULT && shot == PROJECTILE_KERNEL && burstDamage > 0 && butterTicks > 0;
	}
	inline constexpr int ButterChancePercent = 25;
	inline constexpr int ButterDuration = 400;
	inline constexpr int BurstRangePx = 48;
	inline constexpr double BurstDirectMultiplier = 2.0;
}

namespace CoffeeBeanStars
{
	inline constexpr int BaseCooldown = 1500;
	inline constexpr int BaseDuration = 1500;
	inline constexpr int RatePercent = 30;
	inline constexpr int SpreadRadius = 1;
}

namespace MagnetShroomStars
{
constexpr int DigestDuration = 1500;
constexpr int BaseRadiusPx = 270;
constexpr int EatingTargetRadiusPx = 320;
constexpr int BaseRowRadius = 2;
constexpr int BaseLadderRadius = 2;
constexpr float ScrapSpeed = 10.0f;
constexpr int ScrapStunDuration = 150;
}

namespace IceShroomAftershock
{
constexpr int Damage = 60;
constexpr int RadiusPx = 64;
constexpr int TargetCooldown = 50;
constexpr int FreezeBuildupPercent = 35;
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
PlantStarTier PlantStarEffectsForLevel(const PlantStarLine& theLine, int theStarLevel);
PlantStarTier PlantStarEffects(const PlantStarLine& theLine, int64_t theCounter);
