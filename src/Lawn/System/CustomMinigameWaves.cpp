/*
 * Copyright (C) 2026 Zhou Qiankang <wszqkzqk@qq.com>
 *
 * SPDX-License-Identifier: LGPL-3.0-or-later
 *
 * This file is part of PvZ-Portable.
 *
 * PvZ-Portable is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * PvZ-Portable is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with PvZ-Portable. If not, see <https://www.gnu.org/licenses/>.
 */

#include "CustomMinigameWaves.h"
#include "ActiveGameConfig.h"
#include "../Board.h"
#include "../../GameConstants.h"
#include "../../PvzpLib/PvzpCommon.h"
#include "../../SexyAppFramework/Common.h"

#include <algorithm>
#include <array>

namespace
{
struct ArmoredTemplate
{
	float minProgress;
	ZombieType kind;
	HelmType helm;
	HelmType extraHelm;
	ShieldType shield;
	int weight;
};

constexpr std::array<ArmoredTemplate, 12> kLandArmoredTemplates = {{
	{0.15f, ZOMBIE_NORMAL, HELMTYPE_TRAFFIC_CONE, HELMTYPE_NONE, SHIELDTYPE_NEWSPAPER, 2200},
	{0.25f, ZOMBIE_NORMAL, HELMTYPE_TRAFFIC_CONE, HELMTYPE_TRAFFIC_CONE, SHIELDTYPE_NONE, 1800},
	{0.25f, ZOMBIE_NORMAL, HELMTYPE_TRAFFIC_CONE, HELMTYPE_NONE, SHIELDTYPE_DOOR, 1800},
	{0.25f, ZOMBIE_NORMAL, HELMTYPE_PAIL, HELMTYPE_TRAFFIC_CONE, SHIELDTYPE_NONE, 1600},
	{0.45f, ZOMBIE_NORMAL, HELMTYPE_PAIL, HELMTYPE_NONE, SHIELDTYPE_NEWSPAPER, 1700},
	{0.45f, ZOMBIE_NORMAL, HELMTYPE_PAIL, HELMTYPE_NONE, SHIELDTYPE_DOOR, 1500},
	{0.45f, ZOMBIE_NORMAL, HELMTYPE_PAIL, HELMTYPE_PAIL, SHIELDTYPE_NONE, 1500},
	{0.60f, ZOMBIE_NORMAL, HELMTYPE_FOOTBALL, HELMTYPE_NONE, SHIELDTYPE_DOOR, 1200},
	{0.70f, ZOMBIE_NORMAL, HELMTYPE_PAIL, HELMTYPE_PAIL, SHIELDTYPE_NEWSPAPER, 1100},
	{0.70f, ZOMBIE_NORMAL, HELMTYPE_PAIL, HELMTYPE_PAIL, SHIELDTYPE_DOOR, 1000},
	{0.82f, ZOMBIE_NORMAL, HELMTYPE_FOOTBALL, HELMTYPE_FOOTBALL, SHIELDTYPE_NEWSPAPER, 800},
	{0.82f, ZOMBIE_NORMAL, HELMTYPE_FOOTBALL, HELMTYPE_FOOTBALL, SHIELDTYPE_DOOR, 700},
}};

constexpr std::array<ArmoredTemplate, 3> kWaterArmoredTemplates = {{
	{0.25f, ZOMBIE_DUCKY_TUBE, HELMTYPE_PAIL, HELMTYPE_TRAFFIC_CONE, SHIELDTYPE_NONE, 1800},
	{0.45f, ZOMBIE_DUCKY_TUBE, HELMTYPE_PAIL, HELMTYPE_PAIL, SHIELDTYPE_NONE, 1500},
	{0.65f, ZOMBIE_DUCKY_TUBE, HELMTYPE_FOOTBALL, HELMTYPE_FOOTBALL, SHIELDTYPE_NONE, 1000},
}};

template <size_t N>
ZombieSpawn RollArmoredVariant(const std::array<ArmoredTemplate, N>& theTemplates, float theProgress)
{
	int aTotalWeight = 0;
	for (const auto& aItem : theTemplates)
	{
		if (theProgress >= aItem.minProgress)
			aTotalWeight += aItem.weight;
	}
	if (aTotalWeight <= 0)
		return {};
	int aPick = Sexy::Rand(aTotalWeight);
	for (const auto& aItem : theTemplates)
	{
		if (theProgress < aItem.minProgress)
			continue;
		if (aPick < aItem.weight)
			return ZombieSpawn{aItem.kind, aItem.helm, aItem.extraHelm, aItem.shield};
		aPick -= aItem.weight;
	}
	return {};
}

bool TryApplyProgressiveMultiArmor(ZombieSpawn& theSpawn, int theWave1Based, int theNumWaves, bool theWaterPool)
{
	if (theWave1Based <= 3 || theNumWaves <= 4)
		return false;
	const float aProgress = std::clamp(
		static_cast<float>(theWave1Based - 1) / static_cast<float>(theNumWaves - 1), 0.0f, 1.0f);
	const int aChancePercent = std::clamp(10 + static_cast<int>(aProgress * 28.0f), 10, 38);
	if (Sexy::Rand(100) >= aChancePercent)
		return false;

	const ZombieSpawn aVariant = theWaterPool
		? RollArmoredVariant(kWaterArmoredTemplates, aProgress)
		: RollArmoredVariant(kLandArmoredTemplates, aProgress);
	if (aVariant.kind == ZOMBIE_INVALID || !aVariant.HasArmor())
		return false;
	theSpawn = aVariant;
	return true;
}

void GenerateNewColumnWaves(std::vector<std::vector<ZombieSpawn>>& theOutWaves)
{
	const int aNumWaves = ActiveGameConfig::Int("stage_mutators.column_like_you_see_em.waveCount", 20, 10, 30);
	const int aWarmupWaves = ActiveGameConfig::Int("stage_mutators.column_like_you_see_em.warmupWaves", 3, 0, 10);
	const double aFlagMult = ActiveGameConfig::Number("stage_mutators.column_like_you_see_em.flagBudgetMultiplier", 1.85, 0.5, 10.0);
	const bool aDisallowGiga = ActiveGameConfig::Flag("stage_mutators.column_like_you_see_em.disallowGigaGargantuar", true);
	const int aMaxThreats = ActiveGameConfig::Int("stage_mutators.column_like_you_see_em.maxThreatZombiesPerWave", 2, 0, 50);
	theOutWaves.resize(static_cast<size_t>(aNumWaves));
	for (int w = 1; w <= aNumWaves; ++w)
	{
		const bool aIsFlag = (w % 10 == 0) || (w == aNumWaves);
		int aBaseCount = w <= aWarmupWaves ? RandRangeInt(6, 12)
			: (!aIsFlag && w < 10) ? RandRangeInt(18, 26)
			: (aIsFlag && w < aNumWaves) ? RandRangeInt(40, 50)
			: !aIsFlag ? RandRangeInt(30, 40)
			: RandRangeInt(50, 62);
		int aCount = aIsFlag ? static_cast<int>(aBaseCount * aFlagMult + 0.5) : aBaseCount;
		aCount = std::min(aCount, MAX_ZOMBIES_IN_WAVE - 1);
		auto& aWave = theOutWaves[static_cast<size_t>(w - 1)];
		aWave.reserve(static_cast<size_t>(aCount));
		int aThreatCount = 0;
		for (int j = 0; j < aCount; ++j)
		{
			const int aRoll = Sexy::Rand(100);
			ZombieType aKind = ZOMBIE_NORMAL;
			if (w <= aWarmupWaves)
				aKind = aRoll < 60 ? ZOMBIE_NORMAL : ZOMBIE_TRAFFIC_CONE;
			else if (!aIsFlag && w < 10)
				aKind = aRoll < 40 ? ZOMBIE_NORMAL : aRoll < 75 ? ZOMBIE_TRAFFIC_CONE : aRoll < 90 ? ZOMBIE_PAIL : (Sexy::Rand(2) == 0 ? ZOMBIE_LADDER : ZOMBIE_POGO);
			else if (aIsFlag && w < aNumWaves)
				aKind = aRoll < 25 ? ZOMBIE_NORMAL : aRoll < 50 ? ZOMBIE_TRAFFIC_CONE : aRoll < 75 ? ZOMBIE_PAIL : aRoll < 85 ? ZOMBIE_FOOTBALL : aRoll < 92 ? ZOMBIE_LADDER : aRoll < 96 ? ZOMBIE_POGO : aRoll < 98 ? ZOMBIE_JACK_IN_THE_BOX : ZOMBIE_GARGANTUAR;
			else if (!aIsFlag)
				aKind = aRoll < 30 ? ZOMBIE_TRAFFIC_CONE : aRoll < 70 ? ZOMBIE_PAIL : aRoll < 82 ? ZOMBIE_FOOTBALL : aRoll < 90 ? ZOMBIE_LADDER : aRoll < 95 ? ZOMBIE_POGO : aRoll < 98 ? ZOMBIE_JACK_IN_THE_BOX : ZOMBIE_GARGANTUAR;
			else
				aKind = aRoll < 32 ? ZOMBIE_TRAFFIC_CONE : aRoll < 72 ? ZOMBIE_PAIL : aRoll < 82 ? ZOMBIE_FOOTBALL : aRoll < 89 ? ZOMBIE_LADDER : aRoll < 94 ? ZOMBIE_POGO : aRoll < 96 ? ZOMBIE_JACK_IN_THE_BOX : (aDisallowGiga || aRoll < 98) ? ZOMBIE_GARGANTUAR : ZOMBIE_REDEYE_GARGANTUAR;

			if (aKind == ZOMBIE_JACK_IN_THE_BOX || aKind == ZOMBIE_EXPLORER)
			{
				if (aThreatCount >= aMaxThreats)
					aKind = ZOMBIE_PAIL;
				else
					++aThreatCount;
			}

			ZombieSpawn aSpawn{aKind, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE};
			if (w > aWarmupWaves && (aKind == ZOMBIE_NORMAL || aKind == ZOMBIE_TRAFFIC_CONE || aKind == ZOMBIE_PAIL))
				TryApplyProgressiveMultiArmor(aSpawn, w, aNumWaves, false);
			aWave.push_back(aSpawn);
		}
	}
}

void GenerateGargantuarLegionWaves(std::vector<std::vector<ZombieSpawn>>& theOutWaves)
{
	constexpr int kNumWaves = 20;
	const int aWarmupWaves = ActiveGameConfig::Int("stage_mutators.giant_toss_arena.warmupWaves", 2, 1, 5);
	const int aRedeyeMinWave = ActiveGameConfig::Int("stage_mutators.giant_toss_arena.redeyeMinWave", 6, 3, 20);
	const int anEscortsPerGiant = ActiveGameConfig::Int("stage_mutators.giant_toss_arena.escortsPerGiant", 2, 1, 2);

	theOutWaves.resize(kNumWaves);
	for (int w = 1; w <= kNumWaves; ++w)
	{
		auto& aWave = theOutWaves[static_cast<size_t>(w - 1)];
		if (w <= aWarmupWaves)
		{
			const int aCount = w == 1 ? RandRangeInt(2, 3) : RandRangeInt(4, 6);
			for (int j = 0; j < aCount; ++j)
			{
				const int aRoll = Sexy::Rand(100);
				const ZombieType aKind = aRoll < 55 ? ZOMBIE_NORMAL : aRoll < 90 ? ZOMBIE_TRAFFIC_CONE : ZOMBIE_PAIL;
				aWave.push_back(ZombieSpawn{aKind, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE});
			}
			continue;
		}

		const bool aFlag = (w == 10 || w == 20);
		int aGiants = std::clamp(1 + (w - aWarmupWaves) / 3 + (aFlag ? 2 : 0), 1, 8);
		int aLoneEscorts = RandRangeInt(2, 4) + w / 4 + (aFlag ? 4 : 0);

		for (int g = 0; g < aGiants; ++g)
		{
			if (static_cast<int>(aWave.size()) + anEscortsPerGiant + 1 >= MAX_ZOMBIES_IN_WAVE)
				break;
			for (int e = 0; e < anEscortsPerGiant; ++e)
			{
				const int aRoll = Sexy::Rand(100);
				const ZombieType aKind = w <= 5
					? (aRoll < 50 ? ZOMBIE_NORMAL : aRoll < 85 ? ZOMBIE_TRAFFIC_CONE : ZOMBIE_PAIL)
					: (aRoll < 30 ? ZOMBIE_NORMAL : aRoll < 65 ? ZOMBIE_TRAFFIC_CONE : ZOMBIE_PAIL);
				ZombieSpawn aEscort{aKind, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE};
				TryApplyProgressiveMultiArmor(aEscort, w, kNumWaves, false);
				aWave.push_back(aEscort);
			}
			const bool aRedeye = w >= aRedeyeMinWave && Sexy::Rand(100) < (w >= 14 ? 45 : 25);
			aWave.push_back(ZombieSpawn{aRedeye ? ZOMBIE_REDEYE_GARGANTUAR : ZOMBIE_GARGANTUAR, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE});
		}
		for (int e = 0; e < aLoneEscorts && static_cast<int>(aWave.size()) < MAX_ZOMBIES_IN_WAVE - 1; ++e)
		{
			const int aRoll = Sexy::Rand(100);
			const ZombieType aKind = aRoll < 35 ? ZOMBIE_NORMAL : aRoll < 70 ? ZOMBIE_TRAFFIC_CONE : ZOMBIE_PAIL;
			ZombieSpawn aEscort{aKind, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE};
			TryApplyProgressiveMultiArmor(aEscort, w, kNumWaves, false);
			aWave.push_back(aEscort);
		}
	}
}

void GenerateSnowSkatingWaves(std::vector<std::vector<ZombieSpawn>>& theOutWaves)
{
	constexpr int kNumWaves = 20;
	theOutWaves.resize(kNumWaves);
	for (int w = 1; w <= kNumWaves; ++w)
	{
		const bool aFlag = (w == 10 || w == 20);
		const int aCount = std::min(MAX_ZOMBIES_IN_WAVE - 1,
			(w <= 2 ? RandRangeInt(2, 4) : RandRangeInt(4 + w / 2, 7 + w)) + (aFlag ? 8 : 0));
		auto& aWave = theOutWaves[static_cast<size_t>(w - 1)];
		if (aFlag)
			aWave.push_back(ZombieSpawn{ZOMBIE_FLAG, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE});
		for (int j = static_cast<int>(aWave.size()); j < aCount; ++j)
		{
			const int aRoll = Sexy::Rand(100);
			ZombieType aKind = ZOMBIE_NORMAL;
			if (w <= 2)
				aKind = aRoll < 65 ? ZOMBIE_NORMAL : ZOMBIE_TRAFFIC_CONE;
			else if (w <= 6)
				aKind = aRoll < 28 ? ZOMBIE_NORMAL : aRoll < 52 ? ZOMBIE_TRAFFIC_CONE : aRoll < 72 ? ZOMBIE_PAIL : aRoll < 92 ? ZOMBIE_BOBSLED : ZOMBIE_POLEVAULTER;
			else if (w <= 12)
				aKind = aRoll < 15 ? ZOMBIE_NORMAL : aRoll < 35 ? ZOMBIE_TRAFFIC_CONE : aRoll < 55 ? ZOMBIE_PAIL : aRoll < 75 ? ZOMBIE_BOBSLED : aRoll < 86 ? ZOMBIE_FOOTBALL : aRoll < 94 ? ZOMBIE_ZAMBONI : ZOMBIE_JACK_IN_THE_BOX;
			else
				aKind = aRoll < 12 ? ZOMBIE_TRAFFIC_CONE : aRoll < 32 ? ZOMBIE_PAIL : aRoll < 55 ? ZOMBIE_BOBSLED : aRoll < 72 ? ZOMBIE_FOOTBALL : aRoll < 82 ? ZOMBIE_ZAMBONI : aRoll < 92 ? ZOMBIE_LADDER : ZOMBIE_GARGANTUAR;

			ZombieSpawn aSpawn{aKind, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE};
			if (aKind == ZOMBIE_NORMAL || aKind == ZOMBIE_TRAFFIC_CONE || aKind == ZOMBIE_PAIL)
				TryApplyProgressiveMultiArmor(aSpawn, w, kNumWaves, false);
			aWave.push_back(aSpawn);
		}
	}
}

void GenerateFullPoolDriftwoodWaves(std::vector<std::vector<ZombieSpawn>>& theOutWaves)
{
	constexpr int kNumWaves = 20;
	theOutWaves.resize(kNumWaves);
	for (int w = 1; w <= kNumWaves; ++w)
	{
		const bool aFlag = (w == 10 || w == 20);
		const int aCount = std::min(MAX_ZOMBIES_IN_WAVE - 1,
			(w <= 2 ? RandRangeInt(2, 4) : RandRangeInt(4 + w / 2, 7 + w)) + (aFlag ? 8 : 0));
		auto& aWave = theOutWaves[static_cast<size_t>(w - 1)];
		for (int j = 0; j < aCount; ++j)
		{
			const int aRoll = Sexy::Rand(100);
			ZombieSpawn aSpawn{};
			if (w <= 2)
			{
				aSpawn.kind = ZOMBIE_DUCKY_TUBE;
				aSpawn.helm = aRoll < 65 ? HELMTYPE_NONE : HELMTYPE_TRAFFIC_CONE;
			}
			else if (w <= 6)
			{
				if (aRoll < 30) { aSpawn.kind = ZOMBIE_DUCKY_TUBE; aSpawn.helm = HELMTYPE_NONE; }
				else if (aRoll < 55) { aSpawn.kind = ZOMBIE_DUCKY_TUBE; aSpawn.helm = HELMTYPE_TRAFFIC_CONE; }
				else if (aRoll < 75) { aSpawn.kind = ZOMBIE_DUCKY_TUBE; aSpawn.helm = HELMTYPE_PAIL; }
				else if (aRoll < 90) { aSpawn.kind = ZOMBIE_SNORKEL; }
				else { aSpawn.kind = ZOMBIE_BALLOON; }
			}
			else if (w <= 12)
			{
				if (aRoll < 20) { aSpawn.kind = ZOMBIE_DUCKY_TUBE; aSpawn.helm = HELMTYPE_TRAFFIC_CONE; }
				else if (aRoll < 45) { aSpawn.kind = ZOMBIE_DUCKY_TUBE; aSpawn.helm = HELMTYPE_PAIL; }
				else if (aRoll < 60) { aSpawn.kind = ZOMBIE_DUCKY_TUBE; aSpawn.helm = HELMTYPE_FOOTBALL; }
				else if (aRoll < 76) { aSpawn.kind = ZOMBIE_SNORKEL; }
				else if (aRoll < 90) { aSpawn.kind = ZOMBIE_DOLPHIN_RIDER; }
				else { aSpawn.kind = ZOMBIE_BALLOON; }
			}
			else
			{
				if (aRoll < 22) { aSpawn.kind = ZOMBIE_DUCKY_TUBE; aSpawn.helm = HELMTYPE_PAIL; }
				else if (aRoll < 44) { aSpawn.kind = ZOMBIE_DUCKY_TUBE; aSpawn.helm = HELMTYPE_FOOTBALL; }
				else if (aRoll < 64) { aSpawn.kind = ZOMBIE_SNORKEL; }
				else if (aRoll < 86) { aSpawn.kind = ZOMBIE_DOLPHIN_RIDER; }
				else { aSpawn.kind = ZOMBIE_BALLOON; }
			}

			if (aSpawn.kind == ZOMBIE_DUCKY_TUBE)
				TryApplyProgressiveMultiArmor(aSpawn, w, kNumWaves, true);
			aSpawn.shield = SHIELDTYPE_NONE; // Water zombies never carry handheld shields.
			aWave.push_back(aSpawn);
		}
	}
}

void GenerateRandomProjectilesWaves(std::vector<std::vector<ZombieSpawn>>& theOutWaves)
{
	constexpr int kNumWaves = 20;
	theOutWaves.resize(kNumWaves);
	for (int w = 1; w <= kNumWaves; ++w)
	{
		const bool aFlag = (w == 10 || w == 20);
		const int aCount = std::min(MAX_ZOMBIES_IN_WAVE - 1,
			(w <= 2 ? RandRangeInt(2, 4) : RandRangeInt(4 + w / 2, 7 + w)) + (aFlag ? 8 : 0));
		auto& aWave = theOutWaves[static_cast<size_t>(w - 1)];
		if (aFlag)
			aWave.push_back(ZombieSpawn{ZOMBIE_FLAG, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE});
		for (int j = static_cast<int>(aWave.size()); j < aCount; ++j)
		{
			const int aRoll = Sexy::Rand(100);
			ZombieType aKind = ZOMBIE_NORMAL;
			if (w <= 2)
				aKind = aRoll < 65 ? ZOMBIE_NORMAL : ZOMBIE_TRAFFIC_CONE;
			else if (w <= 6)
				aKind = aRoll < 30 ? ZOMBIE_NORMAL : aRoll < 55 ? ZOMBIE_TRAFFIC_CONE : aRoll < 75 ? ZOMBIE_PAIL : aRoll < 88 ? ZOMBIE_NEWSPAPER : ZOMBIE_POLEVAULTER;
			else if (w <= 12)
				aKind = aRoll < 15 ? ZOMBIE_NORMAL : aRoll < 35 ? ZOMBIE_TRAFFIC_CONE : aRoll < 55 ? ZOMBIE_PAIL : aRoll < 72 ? ZOMBIE_DOOR : aRoll < 85 ? ZOMBIE_FOOTBALL : aRoll < 93 ? ZOMBIE_DANCER : ZOMBIE_JACK_IN_THE_BOX;
			else
				aKind = aRoll < 12 ? ZOMBIE_TRAFFIC_CONE : aRoll < 35 ? ZOMBIE_PAIL : aRoll < 55 ? ZOMBIE_DOOR : aRoll < 75 ? ZOMBIE_FOOTBALL : aRoll < 85 ? ZOMBIE_DANCER : aRoll < 93 ? ZOMBIE_JACK_IN_THE_BOX : ZOMBIE_GARGANTUAR;

			ZombieSpawn aSpawn{aKind, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE};
			if (aKind == ZOMBIE_NORMAL || aKind == ZOMBIE_TRAFFIC_CONE || aKind == ZOMBIE_PAIL)
				TryApplyProgressiveMultiArmor(aSpawn, w, kNumWaves, false);
			aWave.push_back(aSpawn);
		}
	}
}
} // namespace

void GenerateCustomMinigameWaves(GameMode theGameMode, std::vector<std::vector<ZombieSpawn>>& theOutWaves)
{
	theOutWaves.clear();
	switch (theGameMode)
	{
	case GameMode::GAMEMODE_CHALLENGE_NEW_COLUMN:
		GenerateNewColumnWaves(theOutWaves);
		break;
	case GameMode::GAMEMODE_CHALLENGE_GARGANTUAR_LEGION:
		GenerateGargantuarLegionWaves(theOutWaves);
		break;
	case GameMode::GAMEMODE_CHALLENGE_SNOW_SKATING:
		GenerateSnowSkatingWaves(theOutWaves);
		break;
	case GameMode::GAMEMODE_CHALLENGE_FULL_POOL_DRIFTWOOD:
	case GameMode::GAMEMODE_CHALLENGE_WATERWAY_TRACKS:
		GenerateFullPoolDriftwoodWaves(theOutWaves);
		break;
	case GameMode::GAMEMODE_CHALLENGE_RANDOM_PROJECTILES:
		GenerateRandomProjectilesWaves(theOutWaves);
		break;
	default:
		break;
	}
}
