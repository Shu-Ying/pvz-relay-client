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

inline int RushMultiplierBp(int theProgressBp) noexcept
{
	if (theProgressBp >= 7500)
		return 200;
	if (theProgressBp >= 5000)
		return 175;
	if (theProgressBp >= 2500)
		return 150;
	if (theProgressBp >= 1)
		return 125;
	return 100;
}

inline int HelmValueDelta(int theHelm)
{
	switch (theHelm)
	{
	case 1: // HELMTYPE_TRAFFIC_CONE
		return ActiveGameConfig::Int("score_mode.armorValueDeltas.cone", 25, 0, 500);
	case 2: // HELMTYPE_PAIL
		return ActiveGameConfig::Int("score_mode.armorValueDeltas.bucket", 50, 0, 500);
	case 3: // HELMTYPE_FOOTBALL
		return ActiveGameConfig::Int("score_mode.armorValueDeltas.football", 75, 0, 500);
	default:
		return 0;
	}
}

inline int ShieldValueDelta(int theShield)
{
	switch (theShield)
	{
	case 1: // SHIELDTYPE_DOOR
		return ActiveGameConfig::Int("score_mode.armorValueDeltas.door", 50, 0, 500);
	case 2: // SHIELDTYPE_NEWSPAPER
		return ActiveGameConfig::Int("score_mode.armorValueDeltas.newspaper", 25, 0, 500);
	default:
		return 0;
	}
}

inline int ZombieSunValue(ZombieType theType, int theHelm = 0, int theExtraHelm = 0, int theShield = 0)
{
	if ((theType == ZOMBIE_NORMAL || theType == ZOMBIE_DUCKY_TUBE) &&
		(theHelm > 0 || theExtraHelm > 0 || theShield > 0))
	{
		return 25 + HelmValueDelta(theHelm) + HelmValueDelta(theExtraHelm) + ShieldValueDelta(theShield);
	}
	int fallback = 0;
	switch (theType)
	{
	case ZOMBIE_NORMAL:
	case ZOMBIE_FLAG:
	case ZOMBIE_DUCKY_TUBE:
		fallback = 25;
		break;
	case ZOMBIE_TRAFFIC_CONE:
	case ZOMBIE_POLEVAULTER:
	case ZOMBIE_NEWSPAPER:
	case ZOMBIE_SNORKEL:
	case ZOMBIE_DIGGER:
	case ZOMBIE_POGO:
		fallback = 50;
		break;
	case ZOMBIE_PAIL:
	case ZOMBIE_DOOR:
	case ZOMBIE_DOLPHIN_RIDER:
	case ZOMBIE_BALLOON:
	case ZOMBIE_EXPLORER:
		fallback = 75;
		break;
	case ZOMBIE_DANCER:
	case ZOMBIE_LADDER:
		fallback = 100;
		break;
	case ZOMBIE_FOOTBALL:
	case ZOMBIE_BOBSLED:
	case ZOMBIE_JACK_IN_THE_BOX:
		fallback = 125;
		break;
	case ZOMBIE_ZAMBONI:
	case ZOMBIE_CATAPULT:
		fallback = 150;
		break;
	case ZOMBIE_GARGANTUAR:
		fallback = 250;
		break;
	case ZOMBIE_REDEYE_GARGANTUAR:
		fallback = 350;
		break;
	default:
		return 0;
	}
	const std::string path = "score_mode.zombieValues." + std::to_string(static_cast<int>(theType));
	const int raw = ActiveGameConfig::Int(path, fallback, 0, 2000);
	return (raw / 25) * 25;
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

inline int ComputeRecycleSun(int thePaidSun, int theCurrentCardCost, bool theFullHp, int theRecycleLossPct)
{
	const int base = std::min(std::max(0, thePaidSun), std::max(0, theCurrentCardCost));
	if (base <= 0)
		return 0;
	const int fullPct = ActiveGameConfig::Int("score_mode.recycleFullHpPercent", 65, 20, 100);
	const int damagedPct = ActiveGameConfig::Int("score_mode.recycleDamagedPercent", 45, 20, 100);
	const int minPct = ActiveGameConfig::Int("score_mode.recycleMinPercent", 20, 0, 100);
	const int tierPct = theFullHp ? fullPct : damagedPct;
	const int effectivePct = std::max(minPct, tierPct - std::max(0, theRecycleLossPct));
	return static_cast<int>(((static_cast<int64_t>(base) * effectivePct) + 250) / 500 * 5);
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
	uint32_t sunValue = 0;
};

inline size_t SpawnWireBytes(const ZombieSpawn& s) noexcept
{
	size_t len = static_cast<int>(s.kind) >= 10 ? 2 : 1;
	if (s.helm != HELMTYPE_NONE || s.extraHelm != HELMTYPE_NONE || s.shield != SHIELDTYPE_NONE)
		len += 6;
	return len + 1;
}

// Canonical order MUST match server/src/score_mode.rs::build_score_candidates(..., stage_index = 3)
inline std::vector<EndlessCandidate> BuildEndlessCandidates(int theMap, std::string_view theMutatorId, bool theHasExplorer)
{
	const bool fullPool = theMutatorId == "full_pool";
	const bool waterway = theMutatorId == "waterway_tracks";
	const bool snow = theMutatorId == "snow_skating";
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
		const uint32_t val = static_cast<uint32_t>(ZombieSunValue(type, helm, extraHelm, shield));
		if (val >= 25)
			out.push_back(EndlessCandidate{sp, weight, val});
	};

	struct ArmoredRecipe
	{
		ZombieType type;
		HelmType helm;
		HelmType extraHelm;
		ShieldType shield;
	};
	static constexpr std::array<ArmoredRecipe, 15> kArmored{{
		{ZOMBIE_NORMAL, HELMTYPE_TRAFFIC_CONE, HELMTYPE_NONE, SHIELDTYPE_NEWSPAPER},
		{ZOMBIE_NORMAL, HELMTYPE_TRAFFIC_CONE, HELMTYPE_TRAFFIC_CONE, SHIELDTYPE_NONE},
		{ZOMBIE_NORMAL, HELMTYPE_TRAFFIC_CONE, HELMTYPE_NONE, SHIELDTYPE_DOOR},
		{ZOMBIE_NORMAL, HELMTYPE_PAIL, HELMTYPE_TRAFFIC_CONE, SHIELDTYPE_NONE},
		{ZOMBIE_DUCKY_TUBE, HELMTYPE_PAIL, HELMTYPE_TRAFFIC_CONE, SHIELDTYPE_NONE},
		{ZOMBIE_NORMAL, HELMTYPE_PAIL, HELMTYPE_NONE, SHIELDTYPE_NEWSPAPER},
		{ZOMBIE_NORMAL, HELMTYPE_PAIL, HELMTYPE_NONE, SHIELDTYPE_DOOR},
		{ZOMBIE_NORMAL, HELMTYPE_PAIL, HELMTYPE_PAIL, SHIELDTYPE_NONE},
		{ZOMBIE_DUCKY_TUBE, HELMTYPE_PAIL, HELMTYPE_PAIL, SHIELDTYPE_NONE},
		{ZOMBIE_NORMAL, HELMTYPE_FOOTBALL, HELMTYPE_NONE, SHIELDTYPE_DOOR},
		{ZOMBIE_DUCKY_TUBE, HELMTYPE_FOOTBALL, HELMTYPE_FOOTBALL, SHIELDTYPE_NONE},
		{ZOMBIE_NORMAL, HELMTYPE_PAIL, HELMTYPE_PAIL, SHIELDTYPE_NEWSPAPER},
		{ZOMBIE_NORMAL, HELMTYPE_PAIL, HELMTYPE_PAIL, SHIELDTYPE_DOOR},
		{ZOMBIE_NORMAL, HELMTYPE_FOOTBALL, HELMTYPE_FOOTBALL, SHIELDTYPE_NEWSPAPER},
		{ZOMBIE_NORMAL, HELMTYPE_FOOTBALL, HELMTYPE_FOOTBALL, SHIELDTYPE_DOOR},
	}};

	if (fullPool)
	{
		push(ZOMBIE_DUCKY_TUBE, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 30);
		push(ZOMBIE_NORMAL, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 20);
		push(ZOMBIE_TRAFFIC_CONE, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 26);
		push(ZOMBIE_PAIL, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 22);
		push(ZOMBIE_SNORKEL, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 24);
		push(ZOMBIE_DOLPHIN_RIDER, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 22);
		push(ZOMBIE_BALLOON, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 20);
		for (const auto& r : kArmored)
		{
			if (r.type == ZOMBIE_DUCKY_TUBE)
				push(r.type, r.helm, r.extraHelm, r.shield, 12);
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
		push(ZOMBIE_EXPLORER, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 18);
	if (theMap != 4) // !Roof
	{
		push(ZOMBIE_DANCER, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 16);
		push(ZOMBIE_DIGGER, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 14);
	}
	if (isWaterMap && !snow)
	{
		push(ZOMBIE_DUCKY_TUBE, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 18);
		push(ZOMBIE_SNORKEL, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 18);
		push(ZOMBIE_DOLPHIN_RIDER, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 18);
	}
	if (snow)
		push(ZOMBIE_BOBSLED, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 22);

	push(ZOMBIE_FOOTBALL, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 16);
	push(ZOMBIE_BALLOON, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 14);
	push(ZOMBIE_POGO, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 14);
	push(ZOMBIE_JACK_IN_THE_BOX, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 12);
	push(ZOMBIE_LADDER, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 14);
	if (theMap != 4)
		push(ZOMBIE_ZAMBONI, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 12);
	push(ZOMBIE_CATAPULT, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 12);
	push(ZOMBIE_GARGANTUAR, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 10);
	push(ZOMBIE_REDEYE_GARGANTUAR, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE, 8);

	for (const auto& r : kArmored)
	{
		const bool waterVariant = r.type == ZOMBIE_DUCKY_TUBE;
		if (waterVariant && (!isWaterMap || snow))
			continue;
		push(r.type, r.helm, r.extraHelm, r.shield, 10);
	}
	return out;
}

inline std::vector<ZombieSpawn> GenerateEndlessBatch(
	uint64_t theSeed, uint32_t theBatchSeq, int theMap, std::string_view theMutatorId, bool theHasExplorer)
{
	uint64_t state = SplitMix64Seed(theSeed, static_cast<uint64_t>(theBatchSeq));
	uint32_t remaining = 300 + std::min<uint32_t>(theBatchSeq, 40) * 25;
	const auto candidates = BuildEndlessCandidates(theMap, theMutatorId, theHasExplorer);
	ZombieSpawn fallback{};
	fallback.kind = (theMutatorId == "full_pool") ? ZOMBIE_DUCKY_TUBE : ZOMBIE_NORMAL;

	std::vector<ZombieSpawn> wave;
	constexpr size_t kMaxEntries = 24;
	size_t payloadBytes = 0;

	while (remaining >= 25 && wave.size() < kMaxEntries)
	{
		const size_t slotsLeft = kMaxEntries - wave.size();
		const uint32_t minNeeded = slotsLeft == 1
			? remaining
			: static_cast<uint32_t>((static_cast<size_t>(remaining) + slotsLeft - 1) / slotsLeft);

		std::vector<EndlessCandidate> eligible;
		for (const auto& c : candidates)
		{
			if (c.weight > 0 && c.sunValue >= 25 && c.sunValue <= remaining &&
				c.sunValue >= minNeeded && payloadBytes + SpawnWireBytes(c.spawn) <= kMaxWavePayloadBytes)
			{
				eligible.push_back(c);
			}
		}
		if (eligible.empty())
		{
			for (const auto& c : candidates)
			{
				if (c.weight > 0 && c.sunValue >= 25 && c.sunValue <= remaining &&
					payloadBytes + SpawnWireBytes(c.spawn) <= kMaxWavePayloadBytes)
				{
					eligible.push_back(c);
				}
			}
			if (!eligible.empty() && slotsLeft <= 4)
			{
				uint32_t maxVal = 25;
				for (const auto& c : eligible)
					maxVal = std::max(maxVal, c.sunValue);
				std::erase_if(eligible, [maxVal](const EndlessCandidate& c) { return c.sunValue != maxVal; });
			}
		}

		ZombieSpawn chosen = fallback;
		uint32_t chosenVal = 25;
		if (eligible.empty())
		{
			if (payloadBytes + SpawnWireBytes(fallback) > kMaxWavePayloadBytes)
				break;
		}
		else
		{
			uint64_t totalW = 0;
			for (const auto& c : eligible)
				totalW += c.weight;
			uint64_t roll = SplitMix64Next(state) % std::max<uint64_t>(1, totalW);
			chosen = eligible[0].spawn;
			chosenVal = eligible[0].sunValue;
			for (const auto& c : eligible)
			{
				if (roll < c.weight)
				{
					chosen = c.spawn;
					chosenVal = c.sunValue;
					break;
				}
				roll -= c.weight;
			}
		}
		wave.push_back(chosen);
		payloadBytes += SpawnWireBytes(chosen);
		remaining -= chosenVal;
	}
	return wave;
}
}
