#pragma once

#include "../../ConstEnums.h"
#include "../ZombieSpawn.h"
#include "ActiveGameConfig.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace ScoreModeRules
{
inline constexpr int kStageCount = 4;
inline constexpr int kMaxWavePayloadBytes = 1000;

inline constexpr std::string_view kHexRootRecycleSilver = "score_root_recycle_silver";
inline constexpr std::string_view kHexRootRecycleGold = "score_root_recycle_gold";
inline constexpr std::string_view kHexSunCompound = "score_sun_compound";
inline constexpr std::string_view kHexRushHorn = "score_rush_horn";
inline constexpr std::string_view kHexFrugalReroll = "score_frugal_reroll";

inline bool IsScoreExclusiveHex(std::string_view theId) noexcept
{
	return theId == kHexRootRecycleSilver ||
		theId == kHexRootRecycleGold ||
		theId == kHexSunCompound ||
		theId == kHexRushHorn ||
		theId == kHexFrugalReroll;
}

inline int ScoreExclusiveHexMaxStage(std::string_view theId)
{
	if (!IsScoreExclusiveHex(theId))
		return kStageCount;
	const std::string path = "perks." + std::string(theId) + ".maxStage";
	return ActiveGameConfig::Int(path, 3, 1, kStageCount);
}

inline bool AllowStageMutators()
{
	return ActiveGameConfig::Flag("score_mode.allowStageMutators", false);
}

inline int OpeningSun()
{
	return ActiveGameConfig::Int("score_mode.openingSun", 800, 50, 9990);
}

inline int TransitionBaseSupplySun()
{
	return ActiveGameConfig::Int("score_mode.transitionBaseSupplySun", 400, 0, 5000);
}

inline int MinTransitionSupplySun()
{
	return ActiveGameConfig::Int("score_mode.minTransitionSupplySun", 100, 0, 5000);
}

inline int BpPerValue()
{
	return ActiveGameConfig::Int("score_mode.bpPerValue", 100, 10, 1000);
}

inline int SunDropThresholdBp(int stage, uint32_t drops)
{
	return ActiveGameConfig::ScoreThreshold(stage, drops) * BpPerValue();
}

inline int RushDurationMs()
{
	return ActiveGameConfig::Int("score_mode.rushCapsuleDurationMs", 15000, 5000, 180000);
}

inline bool AllowedSpawn(int stage0, int wave, int kind)
{
	if (kind == ZOMBIE_BUNGEE) return stage0 >= 3;
	if (stage0 != 0) return true;
	switch (kind)
	{
	case ZOMBIE_BALLOON:
	case ZOMBIE_DIGGER:
	case ZOMBIE_REDEYE_GARGANTUAR:
	case ZOMBIE_TOMB_RAISER: return false;
	case ZOMBIE_EXPLORER: return wave >= 4;
	case ZOMBIE_FOOTBALL: return wave >= ActiveGameConfig::Int("score_mode.p1FootballMinWave", 4, 4, 8);
	case ZOMBIE_GARGANTUAR: return wave >= ActiveGameConfig::Int("score_mode.p1GargantuarMinWave", 6, 6, 8);
	default: return true;
	}
}

inline int SunDropAmount()
{
	return ActiveGameConfig::Int("score_mode.sunDropAmount", 50, 5, 500);
}

// Hoarding in score mode only adds the money bonus; kill sun keeps SunDropAmount().
inline int HoardingCoinBonusPercent()
{
	return ActiveGameConfig::Int("score_mode.hoardingCoinBonusPercent", 20, 0, 100);
}

struct CoinDropConfig
{
	bool enabled = true;
	int p1ToP3RateHundredths = 160;
	int p4RateHundredths = 110;
	int silverToGoldUpgradePercent = 45;
	int eliteMinCost = 5;
	int eliteExtraGoldChancePercent = 35;
	int gargMinCost = 10;
	int gargExtraGoldCount = 2;
	int gargExtraDiamondChancePercent = 8;
	int maxGroundCoinsSoftCap = 24;
};

inline CoinDropConfig CoinDrop()
{
	CoinDropConfig c;
	c.enabled = ActiveGameConfig::Flag("score_mode.coinDrop.enabled", c.enabled);
	c.p1ToP3RateHundredths = static_cast<int>(ActiveGameConfig::Number("score_mode.coinDrop.p1ToP3RateMultiplier", 1.6, 0.0, 10.0) * 100.0 + 0.5);
	c.p4RateHundredths = static_cast<int>(ActiveGameConfig::Number("score_mode.coinDrop.p4RateMultiplier", 1.1, 0.0, 10.0) * 100.0 + 0.5);
	c.silverToGoldUpgradePercent = ActiveGameConfig::Int("score_mode.coinDrop.silverToGoldUpgradePercent", c.silverToGoldUpgradePercent, 0, 100);
	c.eliteMinCost = ActiveGameConfig::Int("score_mode.coinDrop.eliteMinCost", c.eliteMinCost, 1, 15);
	c.eliteExtraGoldChancePercent = ActiveGameConfig::Int("score_mode.coinDrop.eliteExtraGoldChancePercent", c.eliteExtraGoldChancePercent, 0, 100);
	c.gargMinCost = ActiveGameConfig::Int("score_mode.coinDrop.gargMinCost", c.gargMinCost, 1, 15);
	c.gargExtraGoldCount = ActiveGameConfig::Int("score_mode.coinDrop.gargExtraGoldCount", c.gargExtraGoldCount, 0, 10);
	c.gargExtraDiamondChancePercent = ActiveGameConfig::Int("score_mode.coinDrop.gargExtraDiamondChancePercent", c.gargExtraDiamondChancePercent, 0, 100);
	c.maxGroundCoinsSoftCap = ActiveGameConfig::Int("score_mode.coinDrop.maxGroundCoinsSoftCap", c.maxGroundCoinsSoftCap, 0, 200);
	return c;
}

inline int P4SustainBpPercent()
{
	return ActiveGameConfig::Int("score_mode.p4SustainBpPercent", 25, 0, 100);
}

inline int BaseScorePerValue()
{
	return ActiveGameConfig::Int("score_mode.baseScorePerValue", 50, 1, 10000);
}

inline int DefaultPlantRefundPercent()
{
	return ActiveGameConfig::Int("score_mode.defaultPlantRefundPercent", 0, 0, 100);
}

inline int RemainingSunScorePerSun()
{
	return ActiveGameConfig::Int("score_mode.remainingSunScorePerSun", 1, 0, 1000);
}

inline int SurvivingPlantScorePerSun()
{
	return ActiveGameConfig::Int("score_mode.survivingPlantScorePerSun", 0, 0, 1000);
}

inline int RushBonusSun(bool theHasRushHorn = false)
{
	const int base = ActiveGameConfig::Int("score_mode.rushBonusSun", 150, 0, 2000);
	const int horn = theHasRushHorn ? ActiveGameConfig::Int("perks.score_rush_horn.bonusSun", 75, 0, 1000) : 0;
	return base + horn;
}

inline int RushTempWaveValue()
{
	return ActiveGameConfig::Int("score_mode.rushTempWaveValue", 30, 1, 500);
}

inline int RushBreachRescueBpPercent()
{
	return ActiveGameConfig::Int("score_mode.rushBreachRescueBpPercent", 50, 0, 100);
}

inline int FrugalRerollChargesPerStage()
{
	return ActiveGameConfig::Int("perks.score_frugal_reroll.freeRerollsPerStage", 2, 0, 10);
}

inline bool IsBannedSunPlant(SeedType theSeed) noexcept
{
	return theSeed == SEED_SUNFLOWER ||
		theSeed == SEED_TWINSUNFLOWER ||
		theSeed == SEED_SUNSHROOM ||
		theSeed == SEED_PRIMAL_SUNFLOWER;
}

inline bool IsStarterPlant(SeedType theSeed) noexcept
{
	return theSeed == SEED_PEASHOOTER ||
		theSeed == SEED_CABBAGEPULT ||
		theSeed == SEED_WALLNUT ||
		theSeed == SEED_POTATOMINE ||
		theSeed == SEED_LILYPAD ||
		theSeed == SEED_FLOWERPOT;
}

inline bool IsBannedHex(std::string_view theId) noexcept
{
	return theId == "production" ||
		theId == "sunflower-grow-toward-the-sun" ||
		theId == "sun-shroom-colony-resonance";
}

inline bool IsPrepLockedInstantCard(SeedType theSeed) noexcept
{
	switch (theSeed)
	{
	case SEED_CHERRYBOMB:
	case SEED_JALAPENO:
	case SEED_DOOMSHROOM:
	case SEED_ICESHROOM:
	case SEED_BLOVER:
	case SEED_SQUASH:
	case SEED_TANGLEKELP:
	case SEED_GRAVEBUSTER:
	case SEED_INSTANT_COFFEE:
	case SEED_ICEBERG_LETTUCE:
		return true;
	default:
		return false;
	}
}

inline int StageSeedSlots(int theStageIndex1Based)
{
	const int idx = std::clamp(theStageIndex1Based - 1, 0, 3);
	static constexpr std::array<int, 4> kDefaults{8, 9, 10, 10};
	const std::string path = "score_mode.stageSeedSlots." + std::to_string(idx);
	return ActiveGameConfig::Int(path, kDefaults[static_cast<size_t>(idx)], 6, 11);
}

inline int StageClearBonus(int theStageIndex1Based)
{
	const int idx = std::clamp(theStageIndex1Based - 1, 0, 3);
	static constexpr std::array<int, 4> kDefaults{4000, 6000, 10000, 15000};
	const std::string path = "score_mode.stageClearBonus." + std::to_string(idx);
	return ActiveGameConfig::Int(path, kDefaults[static_cast<size_t>(idx)], 0, 1000000);
}

inline int StageClearTransitionMs()
{
	return ActiveGameConfig::Int("score_mode.stageClearTransitionMs", 3500, 1000, 10000);
}

inline int RushUnlockMs()
{
	return ActiveGameConfig::Int("score_mode.rushUnlockMs", 8000, 1000, 60000);
}

inline int RushFastUnlockMs()
{
	return ActiveGameConfig::Int("score_mode.rushFastUnlockMs", 2000, 500, 10000);
}

inline int RushWindowMs()
{
	return ActiveGameConfig::Int("score_mode.rushWindowMs", 16000, 3000, 60000);
}

inline int RushMultiplierBp(int theProgressBp, bool theHasRushHorn = false)
{
	int base = 100;
	if (theProgressBp >= 7500)
		base = 200;
	else if (theProgressBp >= 5000)
		base = 175;
	else if (theProgressBp >= 2500)
		base = 150;
	else if (theProgressBp >= 1)
		base = 125;
	if (theHasRushHorn && theProgressBp > 0)
		base += ActiveGameConfig::Int("perks.score_rush_horn.bonusMultBp", 25, 0, 200);
	return base;
}

struct ArmoredVariantRecipe
{
	ZombieType type;
	HelmType helm;
	HelmType extraHelm;
	ShieldType shield;
	int defaultCost;
};

inline constexpr std::array<ArmoredVariantRecipe, 15> kArmoredVariants{{
	{ZOMBIE_NORMAL, HELMTYPE_TRAFFIC_CONE, HELMTYPE_NONE, SHIELDTYPE_NEWSPAPER, 3},
	{ZOMBIE_NORMAL, HELMTYPE_TRAFFIC_CONE, HELMTYPE_TRAFFIC_CONE, SHIELDTYPE_NONE, 4},
	{ZOMBIE_NORMAL, HELMTYPE_TRAFFIC_CONE, HELMTYPE_NONE, SHIELDTYPE_DOOR, 5},
	{ZOMBIE_NORMAL, HELMTYPE_PAIL, HELMTYPE_TRAFFIC_CONE, SHIELDTYPE_NONE, 5},
	{ZOMBIE_DUCKY_TUBE, HELMTYPE_PAIL, HELMTYPE_TRAFFIC_CONE, SHIELDTYPE_NONE, 5},
	{ZOMBIE_NORMAL, HELMTYPE_PAIL, HELMTYPE_NONE, SHIELDTYPE_NEWSPAPER, 6},
	{ZOMBIE_NORMAL, HELMTYPE_PAIL, HELMTYPE_NONE, SHIELDTYPE_DOOR, 6},
	{ZOMBIE_NORMAL, HELMTYPE_PAIL, HELMTYPE_PAIL, SHIELDTYPE_NONE, 6},
	{ZOMBIE_DUCKY_TUBE, HELMTYPE_PAIL, HELMTYPE_PAIL, SHIELDTYPE_NONE, 6},
	{ZOMBIE_NORMAL, HELMTYPE_FOOTBALL, HELMTYPE_NONE, SHIELDTYPE_DOOR, 7},
	{ZOMBIE_DUCKY_TUBE, HELMTYPE_FOOTBALL, HELMTYPE_FOOTBALL, SHIELDTYPE_NONE, 8},
	{ZOMBIE_NORMAL, HELMTYPE_PAIL, HELMTYPE_PAIL, SHIELDTYPE_NEWSPAPER, 8},
	{ZOMBIE_NORMAL, HELMTYPE_PAIL, HELMTYPE_PAIL, SHIELDTYPE_DOOR, 8},
	{ZOMBIE_NORMAL, HELMTYPE_FOOTBALL, HELMTYPE_FOOTBALL, SHIELDTYPE_NEWSPAPER, 9},
	{ZOMBIE_NORMAL, HELMTYPE_FOOTBALL, HELMTYPE_FOOTBALL, SHIELDTYPE_DOOR, 9},
}};

// Exact zombie value cost (1..15) matching server/src/score_mode.rs::zombie_value_cost.
inline int ZombieValueCost(ZombieType theType, int theHelm = 0, int theExtraHelm = 0, int theShield = 0)
{
	if ((theType == ZOMBIE_NORMAL || theType == ZOMBIE_DUCKY_TUBE) &&
		(theHelm > 0 || theExtraHelm > 0 || theShield > 0))
	{
		for (size_t i = 0; i < kArmoredVariants.size(); ++i)
		{
			const auto& v = kArmoredVariants[i];
			if (v.type == theType && static_cast<int>(v.helm) == theHelm &&
				static_cast<int>(v.extraHelm) == theExtraHelm && static_cast<int>(v.shield) == theShield)
			{
				const std::string path = "variants." + std::to_string(i + 1) + ".cost";
				return ActiveGameConfig::Int(path, v.defaultCost, 1, 15);
			}
		}
		auto helmV = [](int h) { return h == 1 ? 1 : h == 2 ? 3 : h == 3 ? 4 : 0; };
		auto shieldV = [](int s) { return s == 1 ? 3 : s == 2 ? 1 : 0; };
		return std::clamp(1 + helmV(theHelm) + helmV(theExtraHelm) + shieldV(theShield), 1, 15);
	}
	int fallback = 0;
	switch (theType)
	{
	case ZOMBIE_NORMAL:
	case ZOMBIE_FLAG:
	case ZOMBIE_DUCKY_TUBE:
		fallback = 1;
		break;
	case ZOMBIE_TRAFFIC_CONE:
	case ZOMBIE_NEWSPAPER:
		fallback = 2;
		break;
	case ZOMBIE_PAIL:
	case ZOMBIE_DOOR:
	case ZOMBIE_POLEVAULTER:
	case ZOMBIE_SNORKEL:
	case ZOMBIE_DOLPHIN_RIDER:
		fallback = 4;
		break;
	case ZOMBIE_DANCER:
	case ZOMBIE_BALLOON:
	case ZOMBIE_EXPLORER:
	case ZOMBIE_TOMB_RAISER:
		fallback = 5;
		break;
	case ZOMBIE_FOOTBALL:
	case ZOMBIE_JACK_IN_THE_BOX:
	case ZOMBIE_POGO:
	case ZOMBIE_DIGGER:
	case ZOMBIE_LADDER:
	case ZOMBIE_CATAPULT:
	case ZOMBIE_BUNGEE:
	case ZOMBIE_BOBSLED:
		fallback = 6;
		break;
	case ZOMBIE_ZAMBONI:
		fallback = 7;
		break;
	case ZOMBIE_GARGANTUAR:
		fallback = 10;
		break;
	case ZOMBIE_REDEYE_GARGANTUAR:
		fallback = 15;
		break;
	case ZOMBIE_BACKUP_DANCER:
	case ZOMBIE_IMP:
	case ZOMBIE_YETI:
	default:
		return 0;
	}
	const std::string path = "score_mode.zombieValueCosts." + std::to_string(static_cast<int>(theType));
	return ActiveGameConfig::Int(path, fallback, 0, 15);
}

// Per-unit kill value in basis points (100 bp = 1 value; Bobsled splits 6 across 4 riders = 150 bp each; Backup/Imp/Yeti = 0).
inline int ZombieValueBp(ZombieType theType, int theHelm = 0, int theExtraHelm = 0, int theShield = 0)
{
	if (theType == ZOMBIE_BACKUP_DANCER || theType == ZOMBIE_IMP || theType == ZOMBIE_YETI)
		return 0;
	const int cost = ZombieValueCost(theType, theHelm, theExtraHelm, theShield);
	if (cost <= 0)
		return 0;
	const int bpPerVal = BpPerValue();
	if (theType == ZOMBIE_BOBSLED)
	{
		// 4 riders split total sled cost evenly (default 6 * 100 / 4 = 150 bp)
		return (cost * bpPerVal) / 4;
	}
	return cost * bpPerVal;
}

inline int ZombieValueBpFromArmorXp(ZombieType theType, int theInitialArmorXp)
{
	if ((theType == ZOMBIE_NORMAL || theType == ZOMBIE_DUCKY_TUBE) && theInitialArmorXp > 0)
	{
		const int estCost = std::clamp(1 + theInitialArmorXp / 10, 1, 9);
		return estCost * BpPerValue();
	}
	return ZombieValueBp(theType, 0, 0, 0);
}

inline int64_t KillScoreForBp(int theValueBp, int64_t theTotalMultBp)
{
	if (theValueBp <= 0)
		return 0;
	const int64_t basePerVal = BaseScorePerValue();
	const int64_t mult = std::max<int64_t>(100, theTotalMultBp);
	return (static_cast<int64_t>(theValueBp) * basePerVal * mult + 5000) / 10000;
}

inline int RoundUpToFive(int theValue) noexcept
{
	if (theValue <= 0)
		return 0;
	return ((theValue + 4) / 5) * 5;
}

inline int RoundNearestFive(int theValue) noexcept
{
	if (theValue <= 0)
		return 0;
	return ((theValue + 2) / 5) * 5;
}

// Flat plant recycle calculation (0% default; 10% Silver / 20% Gold / 30% Silver+Gold).
inline int ComputePlantRefundSun(int thePaidSun, int theCurrentCardCost, int theRecyclePercent)
{
	const int base = std::min(std::max(0, thePaidSun), std::max(0, theCurrentCardCost));
	if (base <= 0 || theRecyclePercent <= 0)
		return 0;
	return static_cast<int>(((static_cast<int64_t>(base) * theRecyclePercent) + 250) / 500 * 5);
}

struct TransitionLedger
{
	int walletCarryover = 0;
	int interestSun = 0;
	int plantRefundSun = 0;
	int transitionSupplySun = 0;
	int reserveSun = 0;
	int totalNextSun = 0;
};

// Strict 5-step transition economy settlement (must mirror server/src/score_mode.rs::compute_transition_ledger).
inline TransitionLedger ComputeTransitionLedger(
	int theWalletCarryover,
	bool theHasSunCompound,
	int thePlantRefundSun,
	int theSupplyShortagePenalty,
	int theReserveSun)
{
	TransitionLedger out{};
	out.walletCarryover = std::max(0, theWalletCarryover);
	if (theHasSunCompound && out.walletCarryover > 0)
	{
		const int pct = ActiveGameConfig::Int("perks.score_sun_compound.interestPercent", 20, 0, 100);
		const int cap = ActiveGameConfig::Int("perks.score_sun_compound.maxInterestSun", 400, 0, 5000);
		const int raw = static_cast<int>(((static_cast<int64_t>(out.walletCarryover) * pct) + 250) / 500 * 5);
		out.interestSun = std::min(cap, raw);
	}
	out.plantRefundSun = std::max(0, thePlantRefundSun);
	out.transitionSupplySun = std::max(
		MinTransitionSupplySun(),
		TransitionBaseSupplySun() - std::max(0, theSupplyShortagePenalty));
	out.reserveSun = std::max(0, theReserveSun);
	out.totalNextSun = out.walletCarryover + out.interestSun + out.plantRefundSun +
		out.transitionSupplySun + out.reserveSun;
	return out;
}

// Bit-for-bit identical to server/src/score_mode.rs::splitmix64_next / splitmix64_seed
inline uint64_t SplitMix64Next(uint64_t& theState) noexcept
{
	theState += 0x9e3779b97f4a7c15ULL;
	uint64_t z = theState;
	z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
	z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
	return z ^ (z >> 31);
}

inline uint64_t SplitMix64Seed(uint64_t theSeed, uint64_t theSeq) noexcept
{
	uint64_t state = theSeed ^ (theSeq * 0x9e3779b97f4a7c15ULL);
	(void)SplitMix64Next(state);
	return state;
}

struct EndlessCandidate
{
	ZombieSpawn spawn;
	uint32_t weight = 0;
	uint32_t cost = 0;
};

inline size_t SpawnWireBytes(const ZombieSpawn& s) noexcept
{
	size_t len = static_cast<int>(s.kind) >= 10 ? 2 : 1;
	if (s.helm != HELMTYPE_NONE || s.extraHelm != HELMTYPE_NONE || s.shield != SHIELDTYPE_NONE)
		len += 6;
	return len + 1;
}

// Canonical order MUST match server/src/score_mode.rs::build_score_candidates
inline std::vector<EndlessCandidate> BuildStageCandidates(
	int theMap, std::string_view theMutatorId, bool theHasExplorer, int theStageIndex0Based, uint8_t theMapTheme = 0, bool theHasTombRaiser = false)
{
	const bool fullPool = theMutatorId == "full_pool";
	const bool waterway = theMutatorId == "waterway_tracks";
	const bool snow = theMutatorId == "frozen_pool";
	const bool isSixRow = (theMap == 2 || theMap == 3); // Pool or Fog
	const bool isWaterMap = isSixRow || waterway;
	const bool isMixedWater = isWaterMap || fullPool;

	std::vector<EndlessCandidate> out;
	auto push = [&](ZombieType type, HelmType helm, HelmType extraHelm, ShieldType shield, uint32_t weight) {
		if (weight == 0)
			return;
		ZombieSpawn sp{};
		sp.kind = type;
		sp.helm = helm;
		sp.extraHelm = extraHelm;
		sp.shield = shield;
		const uint32_t cost = static_cast<uint32_t>(ZombieValueCost(type, helm, extraHelm, shield));
		if (cost >= 1)
			out.push_back(EndlessCandidate{sp, weight, cost});
	};

	if (fullPool)
	{
		push(ZOMBIE_DUCKY_TUBE, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 30);
		push(ZOMBIE_NORMAL, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 20);
		push(ZOMBIE_TRAFFIC_CONE, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 26);
		push(ZOMBIE_PAIL, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 22);
		push(ZOMBIE_SNORKEL, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 24);
		push(ZOMBIE_DOLPHIN_RIDER, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 22);
		push(ZOMBIE_BALLOON, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, theStageIndex0Based >= 1 ? 20u : 10u);
		if (theStageIndex0Based >= 3)
			push(ZOMBIE_BUNGEE, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 10);
		for (const auto& r : kArmoredVariants)
		{
			if (r.type == ZOMBIE_DUCKY_TUBE)
				push(r.type, r.helm, r.extraHelm, r.shield, theStageIndex0Based >= 1 ? 12u : 6u);
		}
		return out;
	}

	push(ZOMBIE_NORMAL, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 28);
	push(ZOMBIE_TRAFFIC_CONE, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 30);
	push(ZOMBIE_NEWSPAPER, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 22);
	push(ZOMBIE_POLEVAULTER, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 20);
	push(ZOMBIE_PAIL, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 24);
	push(ZOMBIE_DOOR, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 20);
	if (theHasExplorer && !isMixedWater)
	{
		const uint32_t expWeight = theMapTheme == 1u
			? static_cast<uint32_t>(std::max<long long>(1LL, std::llround(18.0 * ActiveGameConfig::AncientEgyptExplorerWeightMultiplier())))
			: 18u;
		push(ZOMBIE_EXPLORER, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, expWeight);
	}
	if (theHasTombRaiser && !isMixedWater && theStageIndex0Based >= 1)
	{
		const uint32_t trWeight = theMapTheme == 1u
			? static_cast<uint32_t>(std::max<long long>(1LL, std::llround(16.0 * ActiveGameConfig::AncientEgyptTombRaiserWeightMultiplier())))
			: 16u;
		push(ZOMBIE_TOMB_RAISER, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, trWeight);
	}
	if (theMap != 4) // !Roof
	{
		push(ZOMBIE_DANCER, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, theStageIndex0Based >= 1 ? 16u : 8u);
		push(ZOMBIE_DIGGER, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, theStageIndex0Based >= 1 ? 14u : 6u);
	}
	if (isWaterMap && !snow)
	{
		push(ZOMBIE_DUCKY_TUBE, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 18);
		push(ZOMBIE_SNORKEL, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 18);
		push(ZOMBIE_DOLPHIN_RIDER, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 18);
	}
	if (snow)
		push(ZOMBIE_BOBSLED, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 22);

	push(ZOMBIE_GARGANTUAR, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 10);
	push(ZOMBIE_FOOTBALL, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 16);
	if (theStageIndex0Based >= 1)
	{
		push(ZOMBIE_REDEYE_GARGANTUAR, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 8);
		push(ZOMBIE_BALLOON, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 14);
		push(ZOMBIE_POGO, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 14);
		push(ZOMBIE_JACK_IN_THE_BOX, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 12);
		push(ZOMBIE_LADDER, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 14);
	}
	if (theStageIndex0Based >= 2)
	{
		if (theMap != 4)
			push(ZOMBIE_ZAMBONI, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 12);
		push(ZOMBIE_CATAPULT, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 12);
	}
	if (theStageIndex0Based >= 3)
	{
		push(ZOMBIE_BUNGEE, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 10);
	}

	const size_t variantLimit = theStageIndex0Based == 0 ? 4u : (theStageIndex0Based == 1 ? 10u : kArmoredVariants.size());
	for (size_t i = 0; i < variantLimit && i < kArmoredVariants.size(); ++i)
	{
		const auto& r = kArmoredVariants[i];
		const bool waterVariant = r.type == ZOMBIE_DUCKY_TUBE;
		if (waterVariant && (!isWaterMap || snow))
			continue;
		push(r.type, r.helm, r.extraHelm, r.shield, 10);
	}
	return out;
}

inline std::vector<EndlessCandidate> BuildEndlessCandidates(
	int theMap, std::string_view theMutatorId, bool theHasExplorer, uint8_t theMapTheme = 0, bool theHasTombRaiser = false)
{
	return BuildStageCandidates(theMap, theMutatorId, theHasExplorer, 3, theMapTheme, theHasTombRaiser);
}

inline std::vector<ZombieSpawn> FillValueBudgetExact(
	uint32_t theBudget,
	size_t theMaxEntries,
	size_t theMaxPayloadBytes,
	const std::vector<EndlessCandidate>& theCandidates,
	const ZombieSpawn& theFallback1,
	uint64_t& theRngState)
{
	std::vector<std::pair<ZombieSpawn, uint32_t>> wave;
	uint32_t remaining = theBudget;
	size_t payloadBytes = 0;

	while (remaining > 0 && wave.size() < theMaxEntries)
	{
		const size_t slotsLeft = theMaxEntries - wave.size();
		const uint32_t minNeeded = slotsLeft == 1
			? remaining
			: static_cast<uint32_t>((static_cast<size_t>(remaining) + slotsLeft - 1) / slotsLeft);

		std::vector<EndlessCandidate> eligible;
		for (const auto& c : theCandidates)
		{
			if (c.weight > 0 && c.cost >= 1 && c.cost <= remaining &&
				c.cost >= minNeeded && payloadBytes + SpawnWireBytes(c.spawn) <= theMaxPayloadBytes)
			{
				eligible.push_back(c);
			}
		}
		if (eligible.empty())
		{
			for (const auto& c : theCandidates)
			{
				if (c.weight > 0 && c.cost >= 1 && c.cost <= remaining &&
					payloadBytes + SpawnWireBytes(c.spawn) <= theMaxPayloadBytes)
				{
					eligible.push_back(c);
				}
			}
			if (!eligible.empty() && slotsLeft <= 6)
			{
				uint32_t maxVal = 1;
				for (const auto& c : eligible)
					maxVal = std::max(maxVal, c.cost);
				std::erase_if(eligible, [maxVal](const EndlessCandidate& c) { return c.cost != maxVal; });
			}
		}

		ZombieSpawn chosen = theFallback1;
		uint32_t chosenVal = 1;
		if (eligible.empty())
		{
			if (payloadBytes + SpawnWireBytes(theFallback1) > theMaxPayloadBytes)
				break;
		}
		else
		{
			uint64_t totalW = 0;
			for (const auto& c : eligible)
				totalW += c.weight;
			uint64_t roll = SplitMix64Next(theRngState) % std::max<uint64_t>(1, totalW);
			chosen = eligible[0].spawn;
			chosenVal = eligible[0].cost;
			for (const auto& c : eligible)
			{
				if (roll < c.weight)
				{
					chosen = c.spawn;
					chosenVal = c.cost;
					break;
				}
				roll -= c.weight;
			}
		}
		wave.push_back({chosen, chosenVal});
		payloadBytes += SpawnWireBytes(chosen);
		remaining -= chosenVal;
	}

	// Merge / upgrade conservation pass matching server/src/score_mode.rs::fill_value_budget_exact
	for (int safety = 0; remaining > 0 && safety < 1024; ++safety)
	{
		int bestIdx = -1;
		ZombieSpawn bestSp{};
		uint32_t bestCost = 0;
		size_t bestBytes = 0;
		uint32_t bestGain = 0;
		for (size_t idx = 0; idx < wave.size(); ++idx)
		{
			const size_t curBytes = SpawnWireBytes(wave[idx].first);
			const uint32_t curCost = wave[idx].second;
			for (const auto& c : theCandidates)
			{
				if (c.cost <= curCost)
					continue;
				const uint32_t gain = c.cost - curCost;
				if (gain > remaining)
					continue;
				const size_t candBytes = SpawnWireBytes(c.spawn);
				if (payloadBytes - curBytes + candBytes > theMaxPayloadBytes)
					continue;
				if (bestIdx < 0 || gain > bestGain)
				{
					bestIdx = static_cast<int>(idx);
					bestSp = c.spawn;
					bestCost = c.cost;
					bestBytes = candBytes;
					bestGain = gain;
				}
			}
		}
		if (bestIdx >= 0)
		{
			payloadBytes = payloadBytes - SpawnWireBytes(wave[static_cast<size_t>(bestIdx)].first) + bestBytes;
			remaining -= bestGain;
			wave[static_cast<size_t>(bestIdx)] = {bestSp, bestCost};
			continue;
		}
		break;
	}

	std::vector<ZombieSpawn> out;
	out.reserve(wave.size());
	for (const auto& item : wave)
		out.push_back(item.first);
	return out;
}

inline int StageValueBudget(int theStageIndex0Based)
{
	const int idx = std::clamp(theStageIndex0Based, 0, 2);
	static constexpr std::array<int, 3> kDefaults{300, 440, 600};
	const std::string path = "score_mode.stageValueBudgets." + std::to_string(idx);
	return ActiveGameConfig::Int(path, kDefaults[static_cast<size_t>(idx)], 20, 5000);
}

inline int StageWaveCount(int theStageIndex0Based)
{
	const int idx = std::clamp(theStageIndex0Based, 0, 2);
	static constexpr std::array<int, 3> kDefaults{8, 10, 12};
	const std::string path = "score_mode.stageWaveCounts." + std::to_string(idx);
	return ActiveGameConfig::Int(path, kDefaults[static_cast<size_t>(idx)], 1, 20);
}

// Client-side mirror of server/src/score_mode.rs::generate_score_stage_waves for Sandbox Score Mode P1-P3.
inline std::vector<std::vector<ZombieSpawn>> GenerateStageWaves(
	int theStageIndex0Based, int theMap, std::string_view theMutatorId, bool theHasExplorer, uint64_t theSeed, uint8_t theMapTheme = 0, bool theHasTombRaiser = false)
{
	if (theStageIndex0Based < 0 || theStageIndex0Based >= 3)
		return {};
	const uint32_t totalBudget = static_cast<uint32_t>(StageValueBudget(theStageIndex0Based));
	const size_t waveCount = static_cast<size_t>(std::max(1, StageWaveCount(theStageIndex0Based)));
	uint64_t rngState = SplitMix64Seed(theSeed, static_cast<uint64_t>(theStageIndex0Based + 1));

	ZombieSpawn fallback1{};
	fallback1.kind = (theMutatorId == "full_pool") ? ZOMBIE_DUCKY_TUBE : ZOMBIE_NORMAL;

	auto stageCandidates = BuildStageCandidates(theMap, theMutatorId, theHasExplorer, theStageIndex0Based, theMapTheme, theHasTombRaiser);
	std::erase_if(stageCandidates, [](const EndlessCandidate& c) {
		return c.cost < 1 || c.spawn.kind == ZOMBIE_BUNGEE;
	});

	std::vector<uint32_t> waveWeights(waveCount, 1);
	uint32_t weightSum = 0;
	for (size_t i = 0; i < waveCount; ++i)
	{
		const uint32_t n = static_cast<uint32_t>(waveCount);
		const uint32_t idx = static_cast<uint32_t>(i);
		uint32_t w = 3;
		if (idx == 0)
			w = 3;
		else if (idx == 1)
			w = 5;
		else if (idx == 2 && n >= 10)
			w = 8;
		else
		{
			const uint32_t shifted = idx > 1 ? idx - 1 : 0;
			w = 6 + shifted * 4 + (shifted * shifted) / 2;
		}
		if (i + 1 == waveCount)
			w += 10 + n;
		waveWeights[i] = w;
		weightSum += w;
	}
	weightSum = std::max<uint32_t>(1, weightSum);

	std::vector<uint32_t> waveBudgets(waveCount, 1);
	uint32_t assigned = 0;
	for (size_t i = 0; i < waveCount; ++i)
	{
		const uint32_t minB = (i + 1 == waveCount) ? 2u : 1u;
		const uint32_t b = std::max(minB, (totalBudget * waveWeights[i]) / weightSum);
		waveBudgets[i] = b;
		assigned += b;
	}
	while (assigned < totalBudget)
	{
		waveBudgets[waveCount - 1] += 1;
		++assigned;
	}
	while (assigned > totalBudget)
	{
		bool dec = false;
		for (size_t i = waveCount; i-- > 0;)
		{
			if (waveBudgets[i] > 2)
			{
				waveBudgets[i] -= 1;
				--assigned;
				dec = true;
				break;
			}
		}
		if (!dec)
			break;
	}

	std::vector<std::vector<ZombieSpawn>> waves;
	waves.reserve(waveCount);
	constexpr size_t kMaxWaveEntries = 199;
	for (size_t waveIdx = 0; waveIdx < waveCount; ++waveIdx)
	{
		uint32_t waveBudget = waveBudgets[waveIdx];
		const bool isFinal = (waveIdx + 1 == waveCount);
		std::vector<ZombieSpawn> wave;
		size_t usedBytes = 0;
		if (isFinal && waveBudget >= 1)
		{
			ZombieSpawn flag{};
			flag.kind = ZOMBIE_FLAG;
			wave.push_back(flag);
			usedBytes += SpawnWireBytes(flag);
			waveBudget -= 1;
		}

		auto candidates = stageCandidates;
		std::erase_if(candidates, [&](const EndlessCandidate& c) {
			return !AllowedSpawn(theStageIndex0Based, waveIdx + 1, c.spawn.kind);
		});
		std::vector<EndlessCandidate> waveCands;
		if (waveIdx == 0)
		{
			for (const auto& c : candidates)
			{
				if (c.cost <= 4 && c.spawn.kind != ZOMBIE_GARGANTUAR && c.spawn.kind != ZOMBIE_REDEYE_GARGANTUAR)
				{
					EndlessCandidate copy = c;
					if (copy.cost >= 4)
						copy.weight = std::max<uint32_t>(1, copy.weight / 2);
					waveCands.push_back(copy);
				}
			}
		}
		else if (waveIdx == 1)
		{
			for (const auto& c : candidates)
			{
				if (c.cost <= 6 && c.spawn.kind != ZOMBIE_GARGANTUAR && c.spawn.kind != ZOMBIE_REDEYE_GARGANTUAR)
				{
					EndlessCandidate copy = c;
					if (copy.cost >= 5)
						copy.weight = std::max<uint32_t>(1, copy.weight * 2 / 3);
					waveCands.push_back(copy);
				}
			}
		}
		else if (waveIdx == 2 && waveCount >= 10)
		{
			for (const auto& c : candidates)
			{
				if (c.spawn.kind != ZOMBIE_GARGANTUAR && c.spawn.kind != ZOMBIE_REDEYE_GARGANTUAR)
					waveCands.push_back(c);
			}
		}
		const auto& effectiveCands = waveCands.empty() ? candidates : waveCands;
		auto rest = FillValueBudgetExact(
			waveBudget,
			kMaxWaveEntries > wave.size() ? kMaxWaveEntries - wave.size() : 0,
			static_cast<size_t>(kMaxWavePayloadBytes) > usedBytes ? static_cast<size_t>(kMaxWavePayloadBytes) - usedBytes : 0,
			effectiveCands,
			fallback1,
			rngState);
		wave.insert(wave.end(), rest.begin(), rest.end());
		waves.push_back(std::move(wave));
	}
	return waves;
}

inline std::vector<ZombieSpawn> GenerateRushTempZombies(
	uint64_t theSeed, uint64_t theSeq, int wave, int theStageIndex0Based, int theMap, std::string_view theMutatorId, bool theHasExplorer, uint8_t theMapTheme = 0, bool theHasTombRaiser = false)
{
	uint64_t state = SplitMix64Seed(theSeed ^ 0x5255534857415645ULL, theSeq);
	const uint32_t budget = static_cast<uint32_t>(RushTempWaveValue());
	ZombieSpawn fallback1{};
	fallback1.kind = (theMutatorId == "full_pool") ? ZOMBIE_DUCKY_TUBE : ZOMBIE_NORMAL;
	auto candidates = BuildStageCandidates(theMap, theMutatorId, theHasExplorer, std::clamp(theStageIndex0Based, 0, 3), theMapTheme, theHasTombRaiser);
	std::erase_if(candidates, [budget, wave, theStageIndex0Based](const EndlessCandidate& c) {
		return c.cost < 1 || c.cost > budget || !AllowedSpawn(theStageIndex0Based, wave, c.spawn.kind);
	});
	return FillValueBudgetExact(budget, 16, 240, candidates, fallback1, state);
}

inline std::vector<ZombieSpawn> GenerateEndlessBatch(
	uint64_t theSeed, uint32_t theBatchSeq, int theMap, std::string_view theMutatorId, bool theHasExplorer, uint8_t theMapTheme = 0, bool theHasTombRaiser = false)
{
	uint64_t state = SplitMix64Seed(theSeed, static_cast<uint64_t>(theBatchSeq));
	const uint32_t budget = 20 + std::min<uint32_t>(theBatchSeq, 40) * 2;
	const auto candidates = BuildEndlessCandidates(theMap, theMutatorId, theHasExplorer, theMapTheme, theHasTombRaiser);
	ZombieSpawn fallback1{};
	fallback1.kind = (theMutatorId == "full_pool") ? ZOMBIE_DUCKY_TUBE : ZOMBIE_NORMAL;
	return FillValueBudgetExact(budget, 24, static_cast<size_t>(kMaxWavePayloadBytes), candidates, fallback1, state);
}
}
