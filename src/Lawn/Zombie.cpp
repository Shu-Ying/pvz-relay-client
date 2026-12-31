#include "System/WeatherOverlaySystem.h"
#include "System/SolarSageSideTable.h"
#include "System/MeteorShowerSideTable.h"
#include "System/ZombieCcImmunitySideTable.h"
#include "Lawn/System/EgyptSandstormSystem.h"
#include "System/ActiveGameConfig.h"
#include "System/BossActionRules.h"
#include "System/RelaySyncEncoderV2.h"
#include "System/ScoreModeRules.h"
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

#include <climits>
#include <cmath>
#include <format>
#include <unordered_map>

#include "Plant.h"
#include "Board.h"
#include "System/UmbrellaWear.h"
#include "System/ExtensionPlants.h"
#include "System/PuppeteerSideTable.h"
#include "System/TombRaiserSideTable.h"
#include "../ConstEnums.h"
#include "Zombie.h"
#include "System/ElectricDamage.h"
#include "System/ZombieStatusMeter.h"
#include "System/RelayClient.h"
#include "Cutscene.h"
#include "GridItem.h"
#include "LawnMower.h"
#include "Challenge.h"
#include "Projectile.h"
#include "SeedPacket.h"
#include "../LawnApp.h"
#include "../Resources.h"
#include "System/PlayerInfo.h"
#include "System/AttributeResolution.h"
#include "System/PlantStars.h"
#ifndef NDEBUG
#include "System/PlantStarSave.h"
#endif
#include "System/Zombatar.h"
#include "System/Music.h"
#include "Widget/AlmanacDialog.h"
#include "../PvzpLib/PvzpFoley.h"
#include "../PvzpLib/PvzpDebug.h"
#include "../PvzpLib/PvzpCommon.h"
#include "../PvzpLib/Reanimator.h"
#include "System/PuppeteerVisuals.h"
#include "../PvzpLib/Attachment.h"
#include "../PvzpLib/PvzpParticle.h"
#include <algorithm>

constexpr const int ZOMBIE_START_RANDOM_OFFSET = 40;
constexpr const int BUNGEE_ZOMBIE_HEIGHT = 3000;
constexpr const int RENDER_GROUP_ARMS = 2;
constexpr const int RENDER_GROUP_ZOMBATAR_HEAD = 3;
constexpr const int RENDER_GROUP_BOSS_BACK_LEG = Zombie::BossBackLegGroup;
constexpr const int RENDER_GROUP_BOSS_FRONT_LEG = Zombie::BossFrontLegGroup;
constexpr const int RENDER_GROUP_BOSS_BACK_ARM = Zombie::BossBackArmGroup;
constexpr const int RENDER_GROUP_BOSS_FIREBALL_ADDITIVE = Zombie::BossFireballAdditiveGroup;
constexpr const int RENDER_GROUP_BOSS_FIREBALL_TOP = 8;
constexpr const int ZOMBIE_LIMP_SPEED_FACTOR = 2;
constexpr const int POGO_BOUNCE_TIME = 80;
constexpr const int DOLPHIN_JUMP_TIME = 120;
constexpr const int JACK_IN_THE_BOX_ZOMBIE_RADIUS = 115;
constexpr const int JACK_IN_THE_BOX_PLANT_RADIUS = 90;
constexpr float JACK_DEATH_FALL_TIME = 0.64f;
constexpr const int BOBSLED_CRASH_TIME = 150;
constexpr const int ZOMBIE_BACKUP_DANCER_RISE_HEIGHT = -200;
constexpr const int BOSS_FLASH_HEALTH_FRACTION = 10;
constexpr const int TICKS_BETWEEN_EATS = 4;
constexpr const int DAMAGE_PER_EAT = TICKS_BETWEEN_EATS;
constexpr int FAST_EAT_RATE_NUMERATOR = 3;
constexpr int FAST_EAT_RATE_DENOMINATOR = 2;
constexpr const float THOWN_ZOMBIE_GRAVITY = 0.05f;
constexpr int THROWN_ZOMBIE_RETURN_TICKS = 60;
constexpr const float CHILLED_SPEED_FACTOR = 0.4f;
constexpr float CHILLED_ANIM_RATE_FACTOR = 0.5f;
constexpr const float CLIP_HEIGHT_LIMIT = -100.0f;
constexpr const float CLIP_HEIGHT_OFF = -200.0f;
constexpr Color ZOMBIE_MINDCONTROLLED_COLOR = Color(128, 64, 192, 255);

static std::string ZombatarTrackName(const char* thePrefix, int theIndex)
{
	return std::format("{}{:02d}", thePrefix, theIndex);
}

constinit const ZombieDefinition gZombieDefs[NUM_ZOMBIE_TYPES] = {
	{ .mZombieType = ZOMBIE_NORMAL, .mReanimationType = REANIM_ZOMBIE, .mZombieValue = 1, .mStartingLevel = 1, .mFirstAllowedWave = 1, .mPickWeight = 4000, .mZombieName = "ZOMBIE" },
	{ .mZombieType = ZOMBIE_FLAG, .mReanimationType = REANIM_ZOMBIE, .mZombieValue = 1, .mStartingLevel = 1, .mFirstAllowedWave = 1, .mPickWeight = 0, .mZombieName = "FLAG_ZOMBIE" },
	{ .mZombieType = ZOMBIE_TRAFFIC_CONE, .mReanimationType = REANIM_ZOMBIE, .mZombieValue = 2, .mStartingLevel = 3, .mFirstAllowedWave = 1, .mPickWeight = 4000, .mZombieName = "CONEHEAD_ZOMBIE" },
	{ .mZombieType = ZOMBIE_POLEVAULTER, .mReanimationType = REANIM_POLEVAULTER, .mZombieValue = 2, .mStartingLevel = 6, .mFirstAllowedWave = 5, .mPickWeight = 2000, .mZombieName = "POLE_VAULTING_ZOMBIE" },
	{ .mZombieType = ZOMBIE_PAIL, .mReanimationType = REANIM_ZOMBIE, .mZombieValue = 4, .mStartingLevel = 8, .mFirstAllowedWave = 1, .mPickWeight = 3000, .mZombieName = "BUCKETHEAD_ZOMBIE" },
	{ .mZombieType = ZOMBIE_NEWSPAPER, .mReanimationType = REANIM_ZOMBIE_NEWSPAPER, .mZombieValue = 2, .mStartingLevel = 11, .mFirstAllowedWave = 1, .mPickWeight = 1000, .mZombieName = "NEWSPAPER_ZOMBIE" },
	{ .mZombieType = ZOMBIE_DOOR, .mReanimationType = REANIM_ZOMBIE, .mZombieValue = 4, .mStartingLevel = 13, .mFirstAllowedWave = 5, .mPickWeight = 3500, .mZombieName = "SCREEN_DOOR_ZOMBIE" },
	{ .mZombieType = ZOMBIE_FOOTBALL, .mReanimationType = REANIM_ZOMBIE_FOOTBALL, .mZombieValue = 7, .mStartingLevel = 16, .mFirstAllowedWave = 5, .mPickWeight = 2000, .mZombieName = "FOOTBALL_ZOMBIE" },
	{ .mZombieType = ZOMBIE_DANCER, .mReanimationType = REANIM_DANCER, .mZombieValue = 5, .mStartingLevel = 18, .mFirstAllowedWave = 5, .mPickWeight = 1000, .mZombieName = "DANCING_ZOMBIE" },
	{ .mZombieType = ZOMBIE_BACKUP_DANCER, .mReanimationType = REANIM_BACKUP_DANCER, .mZombieValue = 1, .mStartingLevel = 18, .mFirstAllowedWave = 1, .mPickWeight = 0, .mZombieName = "BACKUP_DANCER" },
	{ .mZombieType = ZOMBIE_DUCKY_TUBE, .mReanimationType = REANIM_ZOMBIE, .mZombieValue = 1, .mStartingLevel = 21, .mFirstAllowedWave = 5, .mPickWeight = 0, .mZombieName = "DUCKY_TUBE_ZOMBIE" },
	{ .mZombieType = ZOMBIE_SNORKEL, .mReanimationType = REANIM_SNORKEL, .mZombieValue = 3, .mStartingLevel = 23, .mFirstAllowedWave = 10, .mPickWeight = 2000, .mZombieName = "SNORKEL_ZOMBIE" },
	{ .mZombieType = ZOMBIE_ZAMBONI, .mReanimationType = REANIM_ZOMBIE_ZAMBONI, .mZombieValue = 7, .mStartingLevel = 26, .mFirstAllowedWave = 10, .mPickWeight = 2000, .mZombieName = "ZOMBONI" },
	{ .mZombieType = ZOMBIE_BOBSLED, .mReanimationType = REANIM_BOBSLED, .mZombieValue = 3, .mStartingLevel = 26, .mFirstAllowedWave = 10, .mPickWeight = 2000, .mZombieName = "ZOMBIE_BOBSLED_TEAM" },
	{ .mZombieType = ZOMBIE_DOLPHIN_RIDER, .mReanimationType = REANIM_ZOMBIE_DOLPHINRIDER, .mZombieValue = 3, .mStartingLevel = 28, .mFirstAllowedWave = 10, .mPickWeight = 1500, .mZombieName = "DOLPHIN_RIDER_ZOMBIE" },
	{ .mZombieType = ZOMBIE_JACK_IN_THE_BOX, .mReanimationType = REANIM_JACKINTHEBOX, .mZombieValue = 3, .mStartingLevel = 31, .mFirstAllowedWave = 10, .mPickWeight = 1000, .mZombieName = "JACK_IN_THE_BOX_ZOMBIE" },
	{ .mZombieType = ZOMBIE_BALLOON, .mReanimationType = REANIM_BALLOON, .mZombieValue = 2, .mStartingLevel = 33, .mFirstAllowedWave = 10, .mPickWeight = 2000, .mZombieName = "BALLOON_ZOMBIE" },
	{ .mZombieType = ZOMBIE_DIGGER, .mReanimationType = REANIM_DIGGER, .mZombieValue = 4, .mStartingLevel = 36, .mFirstAllowedWave = 10, .mPickWeight = 1000, .mZombieName = "DIGGER_ZOMBIE" },
	{ .mZombieType = ZOMBIE_POGO, .mReanimationType = REANIM_POGO, .mZombieValue = 4, .mStartingLevel = 38, .mFirstAllowedWave = 10, .mPickWeight = 1000, .mZombieName = "POGO_ZOMBIE" },
	{ .mZombieType = ZOMBIE_YETI, .mReanimationType = REANIM_YETI, .mZombieValue = 4, .mStartingLevel = 40, .mFirstAllowedWave = 1, .mPickWeight = 1, .mZombieName = "ZOMBIE_YETI" },
	{ .mZombieType = ZOMBIE_BUNGEE, .mReanimationType = REANIM_BUNGEE, .mZombieValue = 3, .mStartingLevel = 41, .mFirstAllowedWave = 10, .mPickWeight = 1000, .mZombieName = "BUNGEE_ZOMBIE" },
	{ .mZombieType = ZOMBIE_LADDER, .mReanimationType = REANIM_LADDER, .mZombieValue = 4, .mStartingLevel = 43, .mFirstAllowedWave = 10, .mPickWeight = 1000, .mZombieName = "LADDER_ZOMBIE" },
	{ .mZombieType = ZOMBIE_CATAPULT, .mReanimationType = REANIM_CATAPULT, .mZombieValue = 5, .mStartingLevel = 46, .mFirstAllowedWave = 10, .mPickWeight = 1500, .mZombieName = "CATAPULT_ZOMBIE" },
	{ .mZombieType = ZOMBIE_GARGANTUAR, .mReanimationType = REANIM_GARGANTUAR, .mZombieValue = 10, .mStartingLevel = 48, .mFirstAllowedWave = 15, .mPickWeight = 1500, .mZombieName = "GARGANTUAR" },
	{ .mZombieType = ZOMBIE_IMP, .mReanimationType = REANIM_IMP, .mZombieValue = 10, .mStartingLevel = 48, .mFirstAllowedWave = 1, .mPickWeight = 0, .mZombieName = "IMP" },
	{ .mZombieType = ZOMBIE_BOSS, .mReanimationType = REANIM_BOSS, .mZombieValue = 10, .mStartingLevel = 50, .mFirstAllowedWave = 1, .mPickWeight = 0, .mZombieName = "BOSS" },
	{ .mZombieType = ZOMBIE_PEA_HEAD, .mReanimationType = REANIM_ZOMBIE, .mZombieValue = 1, .mStartingLevel = 99, .mFirstAllowedWave = 1, .mPickWeight = 4000, .mZombieName = "ZOMBIE" },
	{ .mZombieType = ZOMBIE_WALLNUT_HEAD, .mReanimationType = REANIM_ZOMBIE, .mZombieValue = 4, .mStartingLevel = 99, .mFirstAllowedWave = 1, .mPickWeight = 3000, .mZombieName = "ZOMBIE" },
	{ .mZombieType = ZOMBIE_JALAPENO_HEAD, .mReanimationType = REANIM_ZOMBIE, .mZombieValue = 3, .mStartingLevel = 99, .mFirstAllowedWave = 10, .mPickWeight = 1000, .mZombieName = "ZOMBIE" },
	{ .mZombieType = ZOMBIE_GATLING_HEAD, .mReanimationType = REANIM_ZOMBIE, .mZombieValue = 3, .mStartingLevel = 99, .mFirstAllowedWave = 10, .mPickWeight = 2000, .mZombieName = "ZOMBIE" },
	{ .mZombieType = ZOMBIE_SQUASH_HEAD, .mReanimationType = REANIM_ZOMBIE, .mZombieValue = 3, .mStartingLevel = 99, .mFirstAllowedWave = 10, .mPickWeight = 2000, .mZombieName = "ZOMBIE" },
	{ .mZombieType = ZOMBIE_TALLNUT_HEAD, .mReanimationType = REANIM_ZOMBIE, .mZombieValue = 4, .mStartingLevel = 99, .mFirstAllowedWave = 10, .mPickWeight = 2000, .mZombieName = "ZOMBIE" },
	{ .mZombieType = ZOMBIE_REDEYE_GARGANTUAR, .mReanimationType = REANIM_GARGANTUAR, .mZombieValue = 10, .mStartingLevel = 48, .mFirstAllowedWave = 15, .mPickWeight = 6000, .mZombieName = "REDEYED_GARGANTUAR" },
	{ .mZombieType = ZOMBIE_EXPLORER, .mReanimationType = REANIM_EXPLORER, .mZombieValue = 5, .mStartingLevel = 99, .mFirstAllowedWave = 4, .mPickWeight = 1400, .mZombieName = "ZOMBIE_EXPLORER" },
    { .mZombieType = ZOMBIE_PUPPETEER, .mReanimationType = REANIM_PUPPETEER, .mZombieValue = 10, .mStartingLevel = 99, .mFirstAllowedWave = 99, .mPickWeight = 0, .mZombieName = "ZOMBIE_PUPPETEER" },
    { .mZombieType = ZOMBIE_PUPPET, .mReanimationType = REANIM_PUPPET, .mZombieValue = 1, .mStartingLevel = 99, .mFirstAllowedWave = 99, .mPickWeight = 0, .mZombieName = "ZOMBIE_PUPPET" },
	{ .mZombieType = ZOMBIE_TOMB_RAISER, .mReanimationType = REANIM_TOMB_RAISER, .mZombieValue = 5, .mStartingLevel = 99, .mFirstAllowedWave = 4, .mPickWeight = 1300, .mZombieName = "ZOMBIE_TOMB_RAISER" },
};

static ZombieType gBossZombieList[] = {
	ZombieType::ZOMBIE_TRAFFIC_CONE,
	ZombieType::ZOMBIE_PAIL,
	ZombieType::ZOMBIE_FOOTBALL,
	ZombieType::ZOMBIE_POLEVAULTER,
	ZombieType::ZOMBIE_JACK_IN_THE_BOX,
	ZombieType::ZOMBIE_LADDER,
	ZombieType::ZOMBIE_ZAMBONI,
	ZombieType::ZOMBIE_CATAPULT,
	ZombieType::ZOMBIE_POGO,
	ZombieType::ZOMBIE_NEWSPAPER,
	ZombieType::ZOMBIE_DOOR,
	ZombieType::ZOMBIE_GARGANTUAR
};

const ZombieDefinition& GetZombieDefinition(ZombieType theZombieType)
{
	PVZP_ASSERT(theZombieType >= 0 && theZombieType < NUM_ZOMBIE_TYPES);
	PVZP_ASSERT(gZombieDefs[theZombieType].mZombieType == theZombieType);

	return gZombieDefs[theZombieType];
}

namespace PuppeteerSideTable
{
namespace
{
std::unordered_map<const Board*, std::unordered_map<ZombieID, State>>& Table()
{
	static std::unordered_map<const Board*, std::unordered_map<ZombieID, State>> gTable;
	return gTable;
}

ZombieID ResolveId(const Zombie& zombie)
{
	if (!zombie.mBoard)
		return ZOMBIEID_NULL;
	return static_cast<ZombieID>(zombie.mBoard->mZombies.DataArrayTryGetID(&zombie));
}
}

State* TryGet(const Board* board, ZombieID id)
{
	if (!board || id == ZOMBIEID_NULL)
		return nullptr;
	auto& table = Table();
	if (table.empty())
		return nullptr;
	const auto boardIt = table.find(board);
	if (boardIt == table.end())
		return nullptr;
	const auto it = boardIt->second.find(id);
	return it == boardIt->second.end() ? nullptr : &it->second;
}

State* TryGet(const Zombie& zombie)
{
	if (!zombie.mBoard || Table().empty())
		return nullptr;
	return TryGet(zombie.mBoard, ResolveId(zombie));
}

State& GetOrCreate(const Board* board, ZombieID id)
{
	return Table()[board][id];
}

State& GetOrCreate(const Zombie& zombie)
{
	return GetOrCreate(zombie.mBoard, ResolveId(zombie));
}

void Erase(const Board* board, ZombieID id)
{
	if (!board || id == ZOMBIEID_NULL)
		return;
	auto& table = Table();
	const auto boardIt = table.find(board);
	if (boardIt == table.end())
		return;
	boardIt->second.erase(id);
	if (boardIt->second.empty())
		table.erase(boardIt);
}

void Erase(const Zombie& zombie)
{
	if (!zombie.mBoard || Table().empty())
		return;
	Erase(zombie.mBoard, ResolveId(zombie));
}

void ClearBoard(const Board* board)
{
	if (!board)
		return;
	Table().erase(board);
}

size_t BoardEntryCount(const Board* board)
{
	if (!board)
		return 0;
	const auto& table = Table();
	const auto it = table.find(board);
	return it == table.end() ? 0 : it->second.size();
}

size_t TotalEntryCount()
{
	size_t total = 0;
	for (const auto& [_, entries] : Table())
		total += entries.size();
	return total;
}
}

Zombie::Zombie()
{
}

int Zombie::GetUnitPointCost(ZombieType theKind, HelmType theHelm, HelmType theExtraHelm, ShieldType theShield)
{
	// Base costs and authored modular combinations follow server/src/stage.rs.
	constexpr int costs[] = {1, 1, 2, 4, 4, 2, 4, 6, 5, 0, 1, 4, 7, 6, 4, 6, 5, 6, 6, 10, 6, 6, 6, 10, 0};
	if (theKind == ZOMBIE_EXPLORER)
		return ActiveGameConfig::Int("waves.zombies.33.cost", 5, 1, 10000);
	if (theKind == ZOMBIE_TOMB_RAISER)
		return ActiveGameConfig::Int("waves.zombies.36.cost", 5, 1, 10000);
	const int kind = static_cast<int>(theKind);
	int cost = kind >= 0 && kind < static_cast<int>(std::size(costs)) ? costs[kind] :
		theKind == ZOMBIE_REDEYE_GARGANTUAR ? 15 : 0;
	if (theKind == ZOMBIE_NORMAL || theKind == ZOMBIE_DUCKY_TUBE)
	{
		const auto helmCost = [](HelmType type) {
			return type == HELMTYPE_TRAFFIC_CONE ? 1 : type == HELMTYPE_PAIL ? 3 : type == HELMTYPE_FOOTBALL ? 4 : 0;
		};
		cost += helmCost(theHelm) + helmCost(theExtraHelm) +
			(theShield == SHIELDTYPE_DOOR ? 3 : theShield == SHIELDTYPE_NEWSPAPER ? 1 : 0);
		if (theShield == SHIELDTYPE_NONE && theHelm == HELMTYPE_TRAFFIC_CONE && theExtraHelm == HELMTYPE_TRAFFIC_CONE)
			return 4;
		if (theHelm == HELMTYPE_PAIL && theExtraHelm == HELMTYPE_PAIL)
			return theShield == SHIELDTYPE_NONE ? 6 : 8;
		if (theHelm == HELMTYPE_PAIL && theExtraHelm == HELMTYPE_NONE && theShield == SHIELDTYPE_NEWSPAPER)
			return 6;
		if (theHelm == HELMTYPE_FOOTBALL && theExtraHelm == HELMTYPE_FOOTBALL)
			return theShield == SHIELDTYPE_NONE ? 8 : 9;
		if (theHelm == HELMTYPE_FOOTBALL && theExtraHelm == HELMTYPE_NONE && theShield == SHIELDTYPE_DOOR)
			return 7;
	}
	else if (theKind == ZOMBIE_IMP && theHelm == HELMTYPE_PAIL)
		cost += 3;
	return cost;
}

bool Zombie::PersonalCorruptionActive() const
{
	return mBoard && mApp && (mApp->IsRelayRoomMatch() || mApp->mAugmentTestActive) && mZombieType != ZOMBIE_BOSS &&
		!mMindControlled && !IsVaseDropTarget() && !mIsBlindBox && IsOnBoard() &&
		!mPersonalCorruption.Empty();
}

void Zombie::StampLocalPersonalCorruption()
{
	if (!mBoard || !mApp || mZombieType == ZOMBIE_BOSS)
		return;
	if (mApp->mAugmentTestActive)
	{
		mPersonalCorruption = mApp->mAugmentTest.BuildPersonalCorruption();
		return;
	}
	if (!mApp->IsRelayRoomMatch() || !mApp->mRelay)
		return;
	mPersonalCorruption = mApp->mRelay->GetRoom().SelfPersonalCorruption();
}

bool Zombie::HasEnemyHex(EnemyHex theHex) const
{
	if (!mBoard || mMindControlled || IsVaseDropTarget() || mIsBlindBox || !IsOnBoard())
		return false;
	if (mBoard->HasEnemyHex(theHex))
		return true;
	if (mZombieType != ZOMBIE_BOSS && mApp && (mApp->IsRelayRoomMatch() || mApp->mAugmentTestActive) &&
		mPersonalCorruption.HasPrismatic(theHex))
	{
		if (theHex == EnemyHex::HeavyTenacity && mBoard->HasEnemyHex(EnemyHex::UnyieldingMarch))
			return false;
		return true;
	}
	return false;
}

int Zombie::EnemyHexControlDuration(int theTicks) const
{
	return HasEnemyHex(EnemyHex::HeavyTenacity) ? std::max(1, theTicks * 55 / 100) : theTicks;
}

float Zombie::EnemyHexSlow(float theRatio) const
{
	return HasEnemyHex(EnemyHex::UnyieldingMarch) ? (1.0f + theRatio) * 0.5f : theRatio;
}

bool Zombie::EnemyHexFrenzy() const
{
	return mBodyHealth * 2 < mBodyMaxHealth && HasEnemyHex(EnemyHex::LowHpFrenzy);
}

float Zombie::EnemyHexMoveMultiplier() const
{
	const float baseBonus = (PersonalCorruptionActive() ? static_cast<float>(mPersonalCorruption.speedBonusPct) / 100.0f : 0.0f);
	float speed = 1.0f + baseBonus;
	if (EnemyHexFrenzy())
		speed *= 1.30f;
	if (HasEnemyHex(EnemyHex::UnyieldingMarch))
		speed *= 1.0f + 0.05f * (mEnemyHexAge / 600);
	return speed;
}

double Zombie::GiantTossImpSpeedBonus() const
{
	return mZombieType == ZOMBIE_IMP && mBoard && mBoard->HasGiantTossArenaMutator()
		? ActiveGameConfig::Int("stage_mutators.giant_toss_arena.impSpeedBonusPercent", 25, 0, 100) / 100.0
		: 0.0;
}

int Zombie::ExtraHelmMaxHealth() const
{
	if (mExtraHelmHealth > 0 && mEnemyHexExtraMaxOverride > 0)
		return mEnemyHexExtraMaxOverride;
	const int maximum = LayeredHelmHealth(mExtraHelmType);
	const double armorBonus = (PersonalCorruptionActive() ? static_cast<double>(mPersonalCorruption.armorBonusPct) / 100.0 : 0.0);
	return armorBonus > 0.0 ? AttributeResolution::ResolveAdditiveValue(maximum, 0, armorBonus) : maximum;
}

double Zombie::RelayWaveSpeedBonus() const
{
	if (!mBoard || !mApp->IsRelayRoomMatch() || mFromWave <= 0)
		return 0.0;
	const int aDifficulty = mApp->mRelay->GetRoom().difficulty;
	double aBonus = 0.0;
	if (aDifficulty == 2)
		aBonus = mFromWave * ActiveGameConfig::Number("waves.speedBonus.hardPerWave", 0.01, 0.0, 1.0);
	else if (aDifficulty == 3)
		aBonus = mFromWave * ActiveGameConfig::Number("waves.speedBonus.extremePerWave", 0.02, 0.0, 1.0);
	if (aBonus > 0.0 && mBoard->HasColumnMutator())
	{
		const double aCap = ActiveGameConfig::Int("stage_mutators.column_like_you_see_em.speedBonusCapPercent", 15, 0, 500) / 100.0;
		aBonus = std::min(aBonus, aCap);
	}
	return aBonus;
}

double Zombie::RelayFlagHealthBonus() const
{
	if (!mBoard || !mApp->IsRelayRoomMatch() || mApp->IsRelayScoreMode() || mFromWave < 0)
		return 0.0;
	const int aDifficulty = mApp->mRelay->GetRoom().difficulty;
	const int aCompletedFlags = mFromWave / mBoard->GetNumWavesPerFlag();
	if (aDifficulty == 2)
		return aCompletedFlags * ActiveGameConfig::Number("waves.flagHealthBonus.hardPerFlag", 0.06, 0.0, 1.0);
	if (aDifficulty == 3)
		return aCompletedFlags * ActiveGameConfig::Number("waves.flagHealthBonus.extremePerFlag", 0.08, 0.0, 1.0);
	return 0.0;
}

void Zombie::ApplyRelayStageBodyHealth()
{
	if (mZombieType == ZombieType::ZOMBIE_BOSS)
		return;
	const double aMpBonusPerSeat = ActiveGameConfig::MultiplayerBodyHealthBonusPerExtraSeat();
	if (mApp->IsRelayRoomMatch() && !mApp->IsRelayScoreMode())
	{
		const auto& aRoom = mApp->mRelay->GetRoom();
		if (aRoom.hasStage && aRoom.stage.index >= 2 && aRoom.stage.participants > 1 && aMpBonusPerSeat > 0.0)
		{
			const double aMult = 1.0 + aMpBonusPerSeat * (aRoom.stage.participants - 1);
			mBodyHealth = mBodyMaxHealth = std::max(1, AttributeResolution::ApplyIndependentMultiplier(mBodyHealth, aMult));
		}
		const double aFlagBonus = RelayFlagHealthBonus();
		mBodyHealth = mBodyMaxHealth = AttributeResolution::ResolveAdditiveValue(mBodyMaxHealth, 0, aFlagBonus);
		mFlyingHealth = mFlyingMaxHealth = AttributeResolution::ResolveAdditiveValue(mFlyingMaxHealth, 0, aFlagBonus);
	}
	else if (mApp->mAugmentTestActive && mApp->mAugmentTest.runMode == AugmentTestRunMode::Race &&
		mApp->mAugmentTest.raceStageIndex >= 2 && mApp->mAugmentTest.simPlayerCount > 1 && aMpBonusPerSeat > 0.0)
	{
		const int aParticipants = std::clamp(mApp->mAugmentTest.simPlayerCount, 1, 4);
		const double aMult = 1.0 + aMpBonusPerSeat * (aParticipants - 1);
		mBodyHealth = mBodyMaxHealth = std::max(1, AttributeResolution::ApplyIndependentMultiplier(mBodyHealth, aMult));
	}
	if (mBoard && mBoard->HasColumnMutator())
	{
		const double aMult = ActiveGameConfig::Number("stage_mutators.column_like_you_see_em.zombieHealthMultiplier", 0.65, 0.05, 5.0);
		if (mBodyMaxHealth > 0)
			mBodyHealth = mBodyMaxHealth = std::max(1, AttributeResolution::ApplyIndependentMultiplier(mBodyMaxHealth, aMult));
		if (mFlyingMaxHealth > 0)
			mFlyingHealth = mFlyingMaxHealth = std::max(1, AttributeResolution::ApplyIndependentMultiplier(mFlyingMaxHealth, aMult));
	}
}

void Zombie::InitializeEnemyHexes()
{
	const double aHpBonus = (PersonalCorruptionActive() ? static_cast<double>(mPersonalCorruption.hpBonusPct) / 100.0 : 0.0);
	if (aHpBonus > 0.0)
		mBodyHealth = mBodyMaxHealth = std::max(1, AttributeResolution::ResolveAdditiveValue(mBodyMaxHealth, 0, aHpBonus));
	InitializeEnemyHexArmor();
}

void Zombie::InitializeEnemyHexArmor()
{
	const double aArmorBonus = (PersonalCorruptionActive() ? static_cast<double>(mPersonalCorruption.armorBonusPct) / 100.0 : 0.0);
	if (aArmorBonus > 0.0)
	{
		if (mHelmMaxHealth > 0)
			mHelmHealth = mHelmMaxHealth = AttributeResolution::ResolveAdditiveValue(mHelmMaxHealth, 0, aArmorBonus);
		if (mExtraHelmType != HELMTYPE_NONE && mExtraHelmHealth > 0)
			mEnemyHexExtraMaxOverride = mExtraHelmHealth = AttributeResolution::ResolveAdditiveValue(LayeredHelmHealth(mExtraHelmType), 0, aArmorBonus);
		if (mShieldMaxHealth > 0)
			mShieldHealth = mShieldMaxHealth = AttributeResolution::ResolveAdditiveValue(mShieldMaxHealth, 0, aArmorBonus);
	}
	else if (mExtraHelmType != HELMTYPE_NONE && mExtraHelmHealth > 0 && mEnemyHexExtraMaxOverride == 0)
	{
		mEnemyHexExtraMaxOverride = LayeredHelmHealth(mExtraHelmType);
	}
	const double aFlagBonus = RelayFlagHealthBonus();
	if (aFlagBonus > 0.0)
	{
		const auto aScaleArmor = [aFlagBonus](int theHealth) {
			return std::min(200000, AttributeResolution::ResolveAdditiveValue(theHealth, 0, aFlagBonus));
		};
		mHelmHealth = mHelmMaxHealth = aScaleArmor(mHelmMaxHealth);
		mShieldHealth = mShieldMaxHealth = aScaleArmor(mShieldMaxHealth);
		mExtraHelmHealth = mEnemyHexExtraMaxOverride = aScaleArmor(ExtraHelmMaxHealth());
	}
	if (mBoard && mBoard->HasColumnMutator())
	{
		const double aArmorMult = ActiveGameConfig::Number("stage_mutators.column_like_you_see_em.armorHealthMultiplier", 0.55, 0.05, 5.0);
		const auto aScaleColumnArmor = [aArmorMult](int theHealth) {
			return theHealth > 0 ? std::max(1, AttributeResolution::ApplyIndependentMultiplier(theHealth, aArmorMult)) : 0;
		};
		if (mHelmMaxHealth > 0)
			mHelmHealth = mHelmMaxHealth = aScaleColumnArmor(mHelmMaxHealth);
		if (mShieldMaxHealth > 0)
			mShieldHealth = mShieldMaxHealth = aScaleColumnArmor(mShieldMaxHealth);
		if (mExtraHelmType != HELMTYPE_NONE && mExtraHelmHealth > 0)
			mExtraHelmHealth = mEnemyHexExtraMaxOverride = aScaleColumnArmor(ExtraHelmMaxHealth());
	}
	mEnemyHexInitialPoints = GetUnitPointCost(mZombieType, mHelmType, mExtraHelmType, mShieldType);
	mEnemyHexInitialMaxHealth = mBodyMaxHealth + mHelmMaxHealth + ExtraHelmMaxHealth() + mShieldMaxHealth;
}

void Zombie::UpdateEnemyHexes()
{
	if (!mBoard || !IsOnBoard() || IsDeadOrDying())
		return;
	if (mArmorPickupSpeedTicks > 0)
		--mArmorPickupSpeedTicks;
	if (mArmorPickupHealTicks > 0)
	{
		--mArmorPickupHealTicks;
		if (mHasHead && mBodyHealth > 0 && mBodyHealth < mBodyMaxHealth)
		{
			const int aHealPct = ActiveGameConfig::Int("enemy_hexes.armor_relay.pickupHealPercent", 25, 0, 100);
			const int aDurTicks = std::max(1, static_cast<int>(std::lround(
				ActiveGameConfig::Number("enemy_hexes.armor_relay.pickupDurationSec", 3.0, 0.1, 30.0) * 100.0)));
			const bool aHalved = mElement.IsActive(ElementType::Fire) || mElement.IsActive(ElementType::Poison);
			const uint64_t aDenom = static_cast<uint64_t>(aDurTicks) * 200ull;
			const uint64_t aStepNum = static_cast<uint64_t>(mBodyMaxHealth) * static_cast<uint64_t>(aHealPct) * (aHalved ? 1ull : 2ull);
			const uint64_t anAcc = static_cast<uint64_t>(mArmorPickupHealCarry) + aStepNum;
			const uint64_t aHeal = anAcc / aDenom;
			if (aHeal > 0)
			{
				const int aMissing = mBodyMaxHealth - mBodyHealth;
				mBodyHealth += static_cast<int>(std::min<uint64_t>(aHeal, static_cast<uint64_t>(aMissing)));
			}
			mArmorPickupHealCarry = static_cast<uint32_t>(anAcc % aDenom);
		}
	}
	TryPickupGroundArmor();
	if (mMindControlled || !mApp->IsRelayRoomMatch())
		return;
	if (mEnemyHexBarrierTicks > 0 && --mEnemyHexBarrierTicks == 0)
		mEnemyHexBarrierHealth = 0;
	if (mEnemyHexAge < 4800 && HasEnemyHex(EnemyHex::UnyieldingMarch))
		++mEnemyHexAge;
	if (!HasEnemyHex(EnemyHex::NanoRepair))
		return;
	const bool armored = mShieldHealth > 0 || mExtraHelmHealth > 0 || mHelmHealth > 0;
	if (++mEnemyHexRepairTicks < (armored ? 300 : 100))
		return;
	mEnemyHexRepairTicks = 0;
	const bool wounded = mElement.IsActive(ElementType::Fire) || mElement.IsActive(ElementType::Poison);
	const auto heal = [wounded](int& health, int maximum, int percent) {
		health = std::min(maximum, health + (maximum * percent + 50) / 100 / (wounded ? 2 : 1));
	};
	if (mShieldHealth > 0)
	{
		heal(mShieldHealth, mShieldMaxHealth, 8);
		UpdateShieldDamageImage();
	}
	else if (mExtraHelmHealth > 0)
		heal(mExtraHelmHealth, ExtraHelmMaxHealth(), 8);
	else if (mHelmHealth > 0)
	{
		heal(mHelmHealth, mHelmMaxHealth, 8);
		RefreshEnemyHexArmorImages();
	}
	else if (mBodyHealth > 0)
		heal(mBodyHealth, mBodyMaxHealth, 2);
}

void Zombie::ApplyEnemyHexArrival()
{
	RefreshEnemyHexArmorImages();
}

void Zombie::ApplyArmorPickupBuff()
{
	const int aDurTicks = std::max(1, static_cast<int>(std::lround(
		ActiveGameConfig::Number("enemy_hexes.armor_relay.pickupDurationSec", 3.0, 0.1, 30.0) * 100.0)));
	mArmorPickupSpeedTicks = static_cast<uint16_t>(std::min(aDurTicks, 6000));
	mArmorPickupHealTicks = static_cast<uint16_t>(std::min(aDurTicks, 6000));
	mArmorPickupHealCarry = 0;
}

void Zombie::TryDropGroundArmorOnDeath()
{
	const auto* protoState = PuppeteerSideTable::TryGet(*this);
	if (!mBoard || !mApp || !mBoard->SupportsArmorRelayAndEggs() || mDead ||
		IsVaseDropTarget() || mIsBlindBox || mBlowingAway ||
		(protoState && protoState->boss != 0) || mZombiePhase == ZombiePhase::PHASE_ZOMBIE_MOWERED ||
		mMoweredReanimID != ReanimationID::REANIMATIONID_NULL || !IsOnBoard() ||
		(mApp->mRelay && mApp->mRelay->IsTransferring(mBoard->ZombieGetID(this))))
		return;

	const auto isDropHelm = [](HelmType t) {
		return t == HELMTYPE_TRAFFIC_CONE || t == HELMTYPE_PAIL || t == HELMTYPE_FOOTBALL;
	};
	const auto isDropShield = [](ShieldType t) {
		return t == SHIELDTYPE_DOOR || t == SHIELDTYPE_NEWSPAPER;
	};
	const auto resolveDrop = [](int curHp, int maxHp) -> std::pair<int, int> {
		if (curHp <= 0)
			return {0, 0};
		const int effMax = std::max(maxHp, curHp);
		if (effMax <= 0 || static_cast<int64_t>(curHp) * 100 < static_cast<int64_t>(effMax) * 15)
			return {0, 0};
		const int dropHp = std::clamp(curHp / 2, 1, curHp);
		return {dropHp, effMax};
	};

	const HelmType aInnerHelm = (mHelmHealth > 0 && isDropHelm(mHelmType) && (mSecondhandArmorMask & 0x01u) == 0)
		? mHelmType : HELMTYPE_NONE;
	const HelmType aOuterHelm = (mExtraHelmHealth > 0 && isDropHelm(mExtraHelmType) && (mSecondhandArmorMask & 0x02u) == 0)
		? mExtraHelmType : HELMTYPE_NONE;
	const ShieldType aShield = (mShieldHealth > 0 && isDropShield(mShieldType) && (mSecondhandArmorMask & 0x04u) == 0)
		? mShieldType : SHIELDTYPE_NONE;

	mSecondhandArmorMask |= 0x07u;
	if (aInnerHelm == HELMTYPE_NONE && aOuterHelm == HELMTYPE_NONE && aShield == SHIELDTYPE_NONE)
		return;

	const int aDropChance = mBoard->HasEnemyHex(EnemyHex::ArmorRelay)
		? 100
		: ActiveGameConfig::Int("enemy_hexes.armor_relay.easterEggDropPercent", 30, 0, 100);
	const auto rollPiece = [aDropChance](int dropHp) {
		return dropHp > 0 && (aDropChance >= 100 || (aDropChance > 0 && Sexy::Rand(100) < aDropChance));
	};

	const auto [aInnerDropHp, aInnerMaxHp] = aInnerHelm != HELMTYPE_NONE
		? resolveDrop(mHelmHealth, mHelmMaxHealth > 0 ? mHelmMaxHealth : mBoard->ScaledGroundArmorMaxHealth(LayeredHelmHealth(aInnerHelm)))
		: std::pair<int, int>{0, 0};
	const int aRawOuterMax = aOuterHelm != HELMTYPE_NONE ? ExtraHelmMaxHealth() : 0;
	const auto [aOuterDropHp, aOuterMaxHp] = aOuterHelm != HELMTYPE_NONE
		? resolveDrop(mExtraHelmHealth, aRawOuterMax > 0 ? aRawOuterMax : mBoard->ScaledGroundArmorMaxHealth(LayeredHelmHealth(aOuterHelm)))
		: std::pair<int, int>{0, 0};
	const auto [aShieldDropHp, aShieldMaxHp] = aShield != SHIELDTYPE_NONE
		? resolveDrop(mShieldHealth, mShieldMaxHealth > 0 ? mShieldMaxHealth : mBoard->ScaledGroundArmorMaxHealth(LayeredShieldHealth(aShield)))
		: std::pair<int, int>{0, 0};

	const bool aDropInner = rollPiece(aInnerDropHp);
	const bool aDropOuter = rollPiece(aOuterDropHp);
	const bool aDropShield = rollPiece(aShieldDropHp);
	if (!aDropInner && !aDropOuter && !aDropShield)
		return;

	const int aDeathCol = mBoard->PixelToGridXKeepOnBoard(
		static_cast<int>(mPosX + mZombieRect.mX + mZombieRect.mWidth * 0.5f), static_cast<int>(mPosY));
	const int aDeathRow = mRow;

	if (mBoard->IsPoolSquare(aDeathCol, aDeathRow))
	{
		GroundArmorData aVisual{};
		int aHelmSlot = 0;
		if (aDropInner)
		{
			aVisual.mHelmType[aHelmSlot] = aInnerHelm;
			aVisual.mHelmHp[aHelmSlot] = aInnerDropHp;
			aVisual.mHelmMaxHp[aHelmSlot] = aInnerMaxHp;
			++aHelmSlot;
		}
		if (aDropOuter && aHelmSlot < 2)
		{
			aVisual.mHelmType[aHelmSlot] = aOuterHelm;
			aVisual.mHelmHp[aHelmSlot] = aOuterDropHp;
			aVisual.mHelmMaxHp[aHelmSlot] = aOuterMaxHp;
		}
		if (aDropShield)
		{
			aVisual.mShieldType = aShield;
			aVisual.mShieldHp = aShieldDropHp;
			aVisual.mShieldMaxHp = aShieldMaxHp;
		}
		mBoard->SpawnGroundArmorSinking(aDeathCol, aDeathRow, aVisual);
		return;
	}

	if (aDropInner)
		mBoard->PlaceGroundArmorPiece(aDeathCol, aDeathRow, aInnerHelm, SHIELDTYPE_NONE, aInnerMaxHp, aInnerDropHp);
	if (aDropOuter)
		mBoard->PlaceGroundArmorPiece(aDeathCol, aDeathRow, aOuterHelm, SHIELDTYPE_NONE, aOuterMaxHp, aOuterDropHp);
	if (aDropShield)
		mBoard->PlaceGroundArmorPiece(aDeathCol, aDeathRow, HELMTYPE_NONE, aShield, aShieldMaxHp, aShieldDropHp);
}

void Zombie::TryPickupGroundArmor()
{
	const auto* protoState = PuppeteerSideTable::TryGet(*this);
	if (!mBoard || !mApp || mDead || IsDeadOrDying() || !mHasHead ||
		mBlowingAway || mIsBlindBox || IsVaseDropTarget() || (protoState && protoState->boss != 0) ||
		!IsOnBoard() || mZombieHeight != ZombieHeight::HEIGHT_ZOMBIE_NORMAL ||
		mThrowMotion != ZombieThrowMotion::None ||
		(mApp->mRelay && mApp->mRelay->IsTransferring(mBoard->ZombieGetID(this))))
		return;

	const bool aIsPlain = UsesPlainLayeredTracks();
	const bool aIsImp = mZombieType == ZombieType::ZOMBIE_IMP;
	if (!aIsPlain && !aIsImp)
		return;

	const bool aCanTakeShield = aIsPlain && mZombieType != ZombieType::ZOMBIE_DUCKY_TUBE &&
		!mInPool && mBoard->mPlantRow[mRow] != PlantRowType::PLANTROW_POOL &&
		mShieldType == ShieldType::SHIELDTYPE_NONE && mShieldHealth <= 0;
	const bool aCanTakeInnerHelm = mHelmType == HelmType::HELMTYPE_NONE && mHelmHealth <= 0;
	const bool aCanTakeOuterHelm = aIsPlain && mExtraHelmType == HelmType::HELMTYPE_NONE && mExtraHelmHealth <= 0;
	if (!aCanTakeShield && !aCanTakeInnerHelm && !aCanTakeOuterHelm)
		return;

	const int aCol = mBoard->PixelToGridX(
		static_cast<int>(mPosX + mZombieRect.mX + mZombieRect.mWidth * 0.5f), static_cast<int>(mPosY));
	if (aCol < 0 || aCol >= MAX_GRID_SIZE_X)
		return;
	GridItem* aItem = mBoard->GetActiveGroundArmorAt(aCol, mRow);
	if (!aItem)
		return;

	bool aPickedAny = false;
	auto lockScoreOnce = [&]() {
		if (!aPickedAny)
		{
			mInitialScoreValueBp = ScoreModeValueBp();
			aPickedAny = true;
		}
	};

	if (aCanTakeShield && aItem->mGroundArmor.mShieldHp > 0 &&
		(!mIsEnraged || aItem->mGroundArmor.mShieldType != ShieldType::SHIELDTYPE_NEWSPAPER))
	{
		ShieldType aType = SHIELDTYPE_NONE;
		int aHp = 0, aMaxHp = 0;
		if (aItem->PopGroundArmorShield(aType, aHp, aMaxHp))
		{
			lockScoreOnce();
			mShieldType = aType;
			mShieldHealth = aHp;
			mShieldMaxHealth = aMaxHp;
			mSecondhandArmorMask |= 0x04u;
			AttachShield();
			UpdateShieldDamageImage();
		}
	}

	if (aCanTakeInnerHelm && aItem->GroundArmorHelmCount() > 0)
	{
		HelmType aType = HELMTYPE_NONE;
		int aHp = 0, aMaxHp = 0;
		if (aItem->PopGroundArmorHelm(aType, aHp, aMaxHp))
		{
			lockScoreOnce();
			mHelmType = aType;
			mHelmHealth = aHp;
			mHelmMaxHealth = aMaxHp;
			mSecondhandArmorMask |= 0x01u;
		}
	}

	if (aIsPlain && mExtraHelmType == HELMTYPE_NONE && mExtraHelmHealth <= 0 && aItem->GroundArmorHelmCount() > 0)
	{
		HelmType aType = HELMTYPE_NONE;
		int aHp = 0, aMaxHp = 0;
		if (aItem->PopGroundArmorHelm(aType, aHp, aMaxHp))
		{
			lockScoreOnce();
			mExtraHelmType = aType;
			mExtraHelmHealth = aHp;
			mEnemyHexExtraMaxOverride = aMaxHp;
			mSecondhandArmorMask |= 0x02u;
		}
	}

	if (!aPickedAny)
		return;

	RefreshEnemyHexArmorImages();
	if (mBoard->HasEnemyHex(EnemyHex::ArmorRelay))
		ApplyArmorPickupBuff();
	if (aItem->GroundArmorEmpty())
		aItem->GridItemDie();
}

void Zombie::TryImpAirPickupGroundArmor()
{
	if (!mBoard || !mApp || !mBoard->SupportsArmorRelayAndEggs())
		return;
	if (mZombieType != ZombieType::ZOMBIE_IMP ||
		mZombiePhase != ZombiePhase::PHASE_IMP_GETTING_THROWN ||
		mThrowMotion != ZombieThrowMotion::Thrown ||
		mBounceSource != ZombieBounceSource::None ||
		mHasBeenBounced ||
		mBlowingAway || IsDeadOrDying() || !mHasHead ||
		mHelmType != HelmType::HELMTYPE_NONE || mHelmHealth > 0)
		return;
	if ((mThrowArmorRollState & (1u << 9)) != 0)
		return;

	const int aRawCol = mBoard->PixelToGridX(
		static_cast<int>(mPosX + mZombieRect.mX + mZombieRect.mWidth * 0.5f), static_cast<int>(mPosY));
	if (aRawCol < 0 || aRawCol >= MAX_GRID_SIZE_X || mBoard->IsPoolSquare(aRawCol, mRow))
		return;
	const uint16_t aColBit = static_cast<uint16_t>(1u << aRawCol);
	if ((mThrowArmorRollState & aColBit) != 0)
		return;

	GridItem* aItem = mBoard->GetActiveGroundArmorAt(aRawCol, mRow);
	if (!aItem || aItem->GroundArmorHelmCount() <= 0)
		return;

	mThrowArmorRollState |= aColBit;
	const int aChance = ActiveGameConfig::Int("enemy_hexes.armor_relay.impAirPickupPercent", 1, 0, 100);
	if (aChance <= 0 || Sexy::Rand(100) >= aChance)
		return;

	HelmType aType = HELMTYPE_NONE;
	int aHp = 0, aMaxHp = 0;
	if (!aItem->PopGroundArmorHelm(aType, aHp, aMaxHp))
		return;

	mInitialScoreValueBp = ScoreModeValueBp();
	mHelmType = aType;
	mHelmHealth = aHp;
	mHelmMaxHealth = aMaxHp;
	mSecondhandArmorMask |= 0x01u;
	mThrowArmorRollState |= static_cast<uint16_t>(1u << 9);
	if (mBoard->HasEnemyHex(EnemyHex::ArmorRelay))
		ApplyArmorPickupBuff();
	if (aItem->GroundArmorEmpty())
		aItem->GridItemDie();
}

int Zombie::EffectiveGlobalDrBp() const
{
	return PersonalCorruptionActive() ? std::clamp<int>(mPersonalCorruption.globalDrBp, 0, 10000) : 0;
}

int Zombie::EffectiveExplosionResistBp() const
{
	return PersonalCorruptionActive() ? std::clamp<int>(mPersonalCorruption.explosiveResistBp, 0, 10000) : 0;
}

int Zombie::ApplyEnemyHexDamage(int theDamage, bool thePiercingOrSplash, bool theIsExplosion, bool theApplyGlobalDr)
{
	if (theDamage <= 0)
		return theDamage;
	double aRedMult = 1.0;
	if (thePiercingOrSplash && HasEnemyHex(EnemyHex::DeflectiveArmor))
		aRedMult *= 0.85;
	const int aExplResistBp = theIsExplosion ? EffectiveExplosionResistBp() : 0;
	if (aExplResistBp > 0)
		aRedMult *= (1.0 - aExplResistBp / 10000.0);
	const int aGlobalDrBp = theApplyGlobalDr ? EffectiveGlobalDrBp() : 0;
	if (aGlobalDrBp > 0)
		aRedMult *= (1.0 - aGlobalDrBp / 10000.0);
	if (aRedMult < 1.0)
		theDamage = AttributeResolution::ApplyIndependentMultiplier(
			theDamage, AttributeResolution::ResolveDamageReduction(aRedMult));
	if (mEnemyHexInitialPoints >= 6 && HasEnemyHex(EnemyHex::DamageCap))
		theDamage = std::min(theDamage, std::max(250, mEnemyHexInitialMaxHealth / 5));
	if (!mEnemyHexBarrierTriggered && HasEnemyHex(EnemyHex::EmergencyBarrier))
	{
		mEnemyHexBarrierTriggered = true;
		mEnemyHexBarrierTicks = 400;
		mEnemyHexBarrierHealth = std::clamp(mBodyMaxHealth / 4, 150, 500);
	}
	if (mEnemyHexBarrierHealth > 0 && !mMindControlled)
	{
		const int absorbed = std::min(mEnemyHexBarrierHealth, theDamage);
		mEnemyHexBarrierHealth -= absorbed;
		theDamage -= absorbed;
	}
	return theDamage;
}

void Zombie::EnemyHexDeathBurst()
{
	if (mEnemyHexDeathBurst || mEnemyHexInitialPoints < 5 || mApp->mGameScene != SCENE_PLAYING ||
		!HasEnemyHex(EnemyHex::CorrosiveDeathrattle) ||
		(mApp->mRelay && mApp->mRelay->IsTransferring(mBoard->ZombieGetID(this))))
		return;
	mEnemyHexDeathBurst = true;
	const Rect bounds = GetZombieRect();
	const int col = mBoard->PixelToGridXKeepOnBoard(bounds.mX + bounds.mWidth / 2, mY);
	for (int row = std::max(0, mRow - 1); row <= std::min(mBoard->StageHas6Rows() ? 5 : 4, mRow + 1); ++row)
		for (int x = std::max(0, col - 1); x <= std::min(MAX_GRID_SIZE_X - 1, col + 1); ++x)
		{
			const int aX = mBoard->GridToPixelX(x, row) + LAWN_TILE_WIDTH / 2;
			const int aY = mBoard->GridToPixelY(x, row) + 52;
			if (auto* aCloud = mApp->AddPvzpParticle(aX, aY,
				Board::MakeRenderOrder(RENDER_LAYER_PARTICLE, row, 20), PARTICLE_FUMECLOUD))
			{
				aCloud->OverrideColor(nullptr, Color(170, 220, 84, 230));
				aCloud->OverrideScale(nullptr, 0.65f);
			}
			PlantsOnLawn plants{};
			mBoard->GetPlantsOnLawn(x, row, &plants);
			int damage = 180;
			for (Plant* plant : {plants.mPumpkinPlant, plants.mNormalPlant, plants.mFlyingPlant, plants.mUnderPlant})
			{
				while (plant && !plant->mDead && damage > 0 && plant->mPlantHealth > 0)
				{
					const int absorbed = plant->TakeDamage(damage, this);
					if (!absorbed)
						break;
					damage -= absorbed;
				}
				if (plant && !plant->mDead && plant->mPlantHealth <= 0)
					plant->Die();
			}
		}
}

void Zombie::EndEnemyHexElement()
{
	mElement.End();
	mBurnHelmSplitCarry = 0;
	if (HasEnemyHex(EnemyHex::HeavyTenacity))
		mElement.ticks = ZombieElementComponent::TenaciousFatigueDuration;
}

void Zombie::ZombieInitialize(int theRow, ZombieType theType, bool theVariant, Zombie* theParentZombie, int theFromWave, bool theWalkingBobsled)
{
	EgyptSandstormSystem::Remove(*this);
	PuppeteerSideTable::Erase(*this);
	TombRaiserSideTable::Erase(*this);
	ZombieCcImmunitySideTable::Erase(*this);

	mIcebergFields.clear();
	mIcebergEventPending = false;
	mIcebergEventDepth = 0;
	mBurnHelmSplitCarry = 0;
	mDoorReflectionHits = 0;
	mReflectedStatus = {};
	mExplorer = {};
	PVZP_ASSERT(theType >= 0 && theType < ZombieType::NUM_ZOMBIE_TYPES);

	int aZombatarRecordIndex = -1;
	if (theType == ZombieType::ZOMBIE_FLAG && mBoard)
	{
		PlayerInfo* aPlayerInfo = mApp->mPlayerInfo;
		if (aPlayerInfo && !aPlayerInfo->mZombatarData.empty())
		{
			int aCount = static_cast<int>(aPlayerInfo->mZombatarData.size() / ZOMBATAR_RECORD_SIZE);
			if (aCount > 0)
				aZombatarRecordIndex = Rand(aCount);
		}
	}

	mFromWave = theFromWave;
	mRow = theRow;
	mPosX = 780 + Rand(ZOMBIE_START_RANDOM_OFFSET);
	mPosY = GetPosYBasedOnRow(theRow);
	mVelX = 0.0f;
	mVelZ = 0.0f;
	mThrowMotion = ZombieThrowMotion::None;
	mBounceSource = ZombieBounceSource::None;
	mPhaseBeforeThrow = PHASE_ZOMBIE_NORMAL;
	mGargantuarThrowTarget = ZOMBIEID_NULL;
	mThrowGrabber = ZOMBIEID_NULL;
	mThrowMotionTicks = 0;
	mThrowStartX = mThrowLandX = 0.0f;
	mAllyThrowCount = mAllyThrowCooldown = 0;
	mHasBeenBounced = mDeathBoxPending = mJackRushing = false;
	mWidth = 120;
	mHeight = 120;
	mFrame = 0;
	mPrevFrame = 0;
	mZombieType = theType;
	mVariant = theVariant;
	mIsEating = false;
	mJustGotShotCounter = 0;
	mShieldJustGotShotCounter = 0;
	mShieldRecoilCounter = 0;
	mChilledCounter = 0;
	kelpSlowTimer = 0;
	spikeSlowTimer = 0;
	mPlantStunTimer = 0;
	tidalKnockbackCooldown = 0;
	bloverKnockbackCooldown = 0;
	splitRearKnockbackCooldown = 0;
	primalControlCooldown = 0;
	mBonkAssists.clear();
	mBonkOwner = -1;
	mBonkBleed = mBonkOperator = 0;
	mKnockbackDrawOffset = 0.0f;
	mKnockbackStartTick = 0;
	mBossActionSeq = 0;
	mBossLastBend = 0;
	mBossDeathStarted = false;
	mBossSmokeLevel = 0;
	mBossExecuteCooldown = 0;
	mChargeInterruptProgress = 0;
	mBossBungeeCount = NUM_BOSS_BUNGEES;
	mBossBungeeMinCol = 1;
	mBungeeAllowHeavy = true;
	mTorchwoodBiteTarget = PlantID::PLANTID_NULL;
	mTorchwoodBiteTicks = 0;
	mNewspaperBiteStacks = 0;
	mNewspaperBiteProgress = 0.0f;
	mNewspaperPlantTarget = PLANTID_NULL;
	mNewspaperZombieTarget = ZOMBIEID_NULL;
	mInstantKillImmune = false;
	mDeathMarks = 0;
	mIceTrapCounter = 0;
	mElement = {};
	mElementSlots[0] = {};
	mElementSlots[1] = {};
	mElementReactions = {};
	mElementResistance = {};
	mBurnHelmSplitCarry = 0;
	mCanSpreadHypnoOnDeath = false;
	mHypnoOwnerPlayerId = -1;
	mHypnoCoopOperator = 0;
	mHypnoHealthPercent = mHypnoDamagePercent = 0;
	mLastZombieAttackerID = ZombieID::ZOMBIEID_NULL;
	mHasIceShroomAftershock = false;
	mIceShroomOwnerPlayerId = -1;
	mIceShroomCoopOperator = 0;
	mGarlicCoopOperator = 0;
	mIceShroomDamageBonusPercent = 0;
	mIceShroomRelaySequence = 0;
	mFrostPulseCooldown = 0;
	mRadiationTickCooldown = 0;
	mGarlicWeakTimer = 0;
	mGarlicWeaknessPending = false;
	mCorrodeBonusPercent = 0;
	mCorrodeArmorExtraPercent = 0;
	mSporeStacks = 0;
	mButteredCounter = 0;
	mMindControlled = false;
	mCharmOwnerSeat = -1;
	mBlowingAway = false;
	mHasHead = true;
	mElectricCharred = false;
	mElectricCharTimer = 0;
	mHasArm = true;
	mHasObject = false;
	mInPool = false;
	mOnHighGround = false;
	mHelmType = HelmType::HELMTYPE_NONE;
	mExtraHelmType = HELMTYPE_NONE;
	mExtraHelmHealth = 0;
	mIsBlindBox = false;
	mBlindBoxSunEgg = false;
	mBlindBoxRealType = ZombieType::ZOMBIE_INVALID;
	mBlindBoxRealHelmType = HelmType::HELMTYPE_NONE;
	mBlindBoxRealExtraHelmType = HelmType::HELMTYPE_NONE;
	mBlindBoxRealShieldType = ShieldType::SHIELDTYPE_NONE;
	mBlindBoxRealBodyMaxHealth = 0;
	mIsEnraged = false;
	mSecondhandArmorMask = 0;
	mArmorPickupSpeedTicks = 0;
	mArmorPickupHealTicks = 0;
	mArmorPickupHealCarry = 0;
	mThrowArmorRollState = 0;
	mInitialArmorExperience = 0;
	mInitialScoreValueBp = -1;
	mEnemyHexInitialPoints = mEnemyHexInitialMaxHealth = mEnemyHexAge = 0;
	mEnemyHexBarrierHealth = mEnemyHexBarrierTicks = mEnemyHexRepairTicks = 0;
	mEnemyHexBarrierTriggered = mEnemyHexLethalRelayBuffed = mEnemyHexDeathBurst = false;
	mEnemyHexExtraMaxOverride = 0;
	mPersonalCorruption = {};
	mShieldType = ShieldType::SHIELDTYPE_NONE;
	mYuckyFace = false;
	mYuckyFaceCounter = 0;
	mAnimCounter = 0;
	mGroanCounter = RandRangeInt(300, 400);
	mAnimTicksPerFrame = 12;
	mAnimFrames = 12;
	mZombieAge = 0;
	mTargetCol = -1;
	mZombiePhase = ZombiePhase::PHASE_ZOMBIE_NORMAL;
	mZombieHeight = ZombieHeight::HEIGHT_ZOMBIE_NORMAL;
	mPhaseCounter = 0;
	mHitUmbrella = false;
	mDroppedLoot = false;
	mRelatedZombieID = ZombieID::ZOMBIEID_NULL;
	mBungeePayloadID = ZombieID::ZOMBIEID_NULL;
	mAirdropped = false;
	mZombieRect = Rect(36, 0, 42, 115);
	mZombieAttackRect = Rect(50, 0, 20, 115);
	mPlayingSong = false;
	mZombieFade = -1;
	mWidescreenSpawnFadeState = 0;
	mFlatTires = false;
	mScaleZombie = 1.0f;
	mUseLadderCol = -1;
	mShieldHealth = 0;
	mHelmHealth = 0;
	mAltitude = 0.0f;
	mFlyingHealth = 0;
	mOriginalAnimRate = 0.0f;
	mAttachmentID = AttachmentID::ATTACHMENTID_NULL;
	mSummonCounter = 0;
	mPoleRunTicks = 0;
	mCarriedLadders = 0;
	mJackRiskTicks = 0;
	mJackDistance = 0.0f;
	mDolphinJumpTraveled = 0.0f;
	mDolphinJumpStartCol = -1;
	mBossStompCounter = -1;
	mBossBungeeCounter = -1;
	mBossHeadCounter = -1;
	mBodyReanimID = ReanimationID::REANIMATIONID_NULL;
	mTargetPlantID = PlantID::PLANTID_NULL;
	mBossMode = 0;
	mBossFireBallReanimID = ReanimationID::REANIMATIONID_NULL;
	mSpecialHeadReanimID = ReanimationID::REANIMATIONID_NULL;
	mTargetRow = -1;
	mFireballRow = -1;
	mIsFireBall = false;
	mMoweredReanimID = ReanimationID::REANIMATIONID_NULL;
	mZombatarHeadReanimID = ReanimationID::REANIMATIONID_NULL;
	mLastPortalX = -1;
	mRelayPortalVisits = 0;
	for (int i = 0; i < MAX_ZOMBIE_FOLLOWERS; i++)
	{
		mFollowerZombieID[i] = ZombieID::ZOMBIEID_NULL;
	}
	if (mBoard && mBoard->IsFlagWave(mFromWave))
	{
		mPosX += 40.0f;
	}
	PickRandomSpeed();
	mBodyHealth = 270;

	const ZombieDefinition& aZombieDef = GetZombieDefinition(mZombieType);
	RenderLayer aRenderLayer = RenderLayer::RENDER_LAYER_ZOMBIE;
	int aRenderOffset = 4;
	if (aZombieDef.mReanimationType != ReanimationType::REANIM_NONE)
	{
		const auto body = theType == ZOMBIE_EXPLORER ? ExplorerState::Body(ExtensionPlants::ExplorerAvailable()) :
			theType == ZOMBIE_TOMB_RAISER ? TombRaiserSideTable::Body(ExtensionPlants::TombRaiserAvailable()) :
			aZombieDef.mReanimationType;
		if (!LoadReanim(body))
		{
			mDead = true;
			return;
		}
	}

	switch (theType)
	{
	case ZOMBIE_EXPLORER:
		mBodyHealth = 450;
		mZombieAttackRect = Rect(20, 0, 50, 115);
		mVariant = false;
		if (mApp->ReanimationGet(mBodyReanimID)->mReanimationType == REANIM_ZOMBIE)
			LoadPlainZombieReanim();
		RefreshExplorerVisualTracks();
		break;

	case ZOMBIE_TOMB_RAISER:
		mBodyHealth = 450;
		mZombieAttackRect = Rect(20, 0, 50, 115);
		mVariant = false;
		if (mApp->ReanimationGet(mBodyReanimID)->mReanimationType == REANIM_ZOMBIE)
			LoadPlainZombieReanim();
		RefreshTombRaiserVisualTracks();
		break;

    case ZOMBIE_PUPPETEER:
    case ZOMBIE_PUPPET:
        mZombieAttackRect = Rect(20, 0, 50, 115);
        if (auto* body = mApp->ReanimationGet(mBodyReanimID))
        {
            if (body->TrackExists("Zombie_duckytube"))
                LoadPlainZombieReanim();
        }
        if (mBoard)
            PuppeteerSideTable::GetOrCreate(*this).boss = theType == ZOMBIE_PUPPETEER ? 1 : 11;
        mBodyHealth = theType == ZOMBIE_PUPPETEER
            ? ActiveGameConfig::PuppeteerBossHp()
            : ActiveGameConfig::PuppeteerPuppetHp();
        break;

	case ZombieType::ZOMBIE_NORMAL:
		LoadPlainZombieReanim();
		break;

	case ZombieType::ZOMBIE_DUCKY_TUBE:
		LoadPlainZombieReanim();
		break;

	case ZombieType::ZOMBIE_TRAFFIC_CONE:
		LoadPlainZombieReanim();
		ReanimShowPrefix("anim_cone", RENDER_GROUP_NORMAL);
		ReanimShowPrefix("anim_hair", RENDER_GROUP_HIDDEN);
		mHelmType = HelmType::HELMTYPE_TRAFFIC_CONE;
		mHelmHealth = LayeredHelmHealth(mHelmType);
		break;

	case ZombieType::ZOMBIE_PAIL:
		LoadPlainZombieReanim();
		ReanimShowPrefix("anim_bucket", RENDER_GROUP_NORMAL);
		ReanimShowPrefix("anim_hair", RENDER_GROUP_HIDDEN);
		mHelmType = HelmType::HELMTYPE_PAIL;
		mHelmHealth = LayeredHelmHealth(mHelmType);
		break;

	case ZombieType::ZOMBIE_DOOR:
		mShieldType = ShieldType::SHIELDTYPE_DOOR;
		mShieldHealth = LayeredShieldHealth(mShieldType);
		LoadPlainZombieReanim();
		AttachShield();
		break;

	case ZombieType::ZOMBIE_YETI:
		mBodyHealth = 1500;
		mPhaseCounter = RandRangeInt(1500, 2000);
		mHasObject = true;
		mZombieAttackRect = Rect(20, 0, 50, 115);
		break;

	case ZombieType::ZOMBIE_LADDER:
		mBodyHealth = 600;
		mShieldHealth = 650;
		mShieldType = ShieldType::SHIELDTYPE_LADDER;
		mCarriedLadders = ActiveGameConfig::Int("zombie_mechanics.ladder_count", 2, 1, 2);
		mZombieAttackRect = Rect(10, 0, 50, 115);
		if (IsOnBoard())
		{
			mZombiePhase = ZombiePhase::PHASE_LADDER_CARRYING;
			StartWalkAnim(0);
		}
		AttachShield();
		break;

	case ZombieType::ZOMBIE_BUNGEE:
	{
		mBodyHealth = 450;
		mAnimFrames = 4;
		mAltitude = BUNGEE_ZOMBIE_HEIGHT + RandRangeInt(0, 150);
		mVelX = 0.0f;

		if (IsOnBoard())
		{
			mZombiePhase = ZombiePhase::PHASE_BUNGEE_DIVING;
			PickBungeeZombieTarget(-1);

			if (mDead)
			{
				return;
			}
		}
		else
		{
			mZombiePhase = ZombiePhase::PHASE_BUNGEE_CUTSCENE;
			mPhaseCounter = RandRangeInt(0, 200);
		}

		PlayZombieReanim("anim_drop", ReanimLoopType::REANIM_LOOP, 0, 24.0f);
		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		aBodyReanim->AssignRenderGroupToPrefix("Zombie_bungi_rightarm_lower2", RENDER_GROUP_ARMS);
		aBodyReanim->AssignRenderGroupToPrefix("Zombie_bungi_rightarm_hand2", RENDER_GROUP_ARMS);
		aBodyReanim->AssignRenderGroupToPrefix("Zombie_bungi_leftarm_lower2", RENDER_GROUP_ARMS);
		aBodyReanim->AssignRenderGroupToPrefix("Zombie_bungi_leftarm_hand2", RENDER_GROUP_ARMS);
		aBodyReanim->SetTruncateDisappearingFrames(nullptr, false);

		aRenderLayer = RenderLayer::RENDER_LAYER_GRAVE_STONE;
		aRenderOffset = 7;
		mZombieRect = Rect(-20, 22, 110, 94);
		mZombieAttackRect = Rect(0, 0, 0, 0);
		mVariant = false;
		break;
	}

	case ZombieType::ZOMBIE_FOOTBALL:
		mBodyHealth = 450;
		mZombieRect = Rect(50, 0, 57, 115);
		ReanimShowPrefix("anim_hair", RENDER_GROUP_HIDDEN);
		mHelmType = HelmType::HELMTYPE_FOOTBALL;
		mHelmHealth = LayeredHelmHealth(mHelmType);
		mAnimTicksPerFrame = 6;
		mVariant = false;
		break;

	case ZombieType::ZOMBIE_DIGGER:
	{
		mHelmType = HelmType::HELMTYPE_DIGGER;
		mHelmHealth = 100;
		mVariant = false;
		mHasObject = true;
		mZombieRect = Rect(50, 0, 28, 115);

		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		aBodyReanim->SetTruncateDisappearingFrames(nullptr, false);

		if (!IsOnBoard())
		{
			mZombiePhase = ZombiePhase::PHASE_DIGGER_CUTSCENE;
		}
		else
		{
			mZombiePhase = ZombiePhase::PHASE_DIGGER_TUNNELING;
			AddAttachedParticle(60, 100, ParticleEffect::PARTICLE_DIGGER_TUNNEL);
			aRenderOffset = 7;
			PlayZombieReanim("anim_dig", ReanimLoopType::REANIM_LOOP_FULL_LAST_FRAME, 0, 12.0f);
			PickRandomSpeed();
		}

		break;
	}

	case ZombieType::ZOMBIE_POLEVAULTER:
		mBodyHealth = 550;
		mAnimTicksPerFrame = 6;
		mZombiePhase = ZombiePhase::PHASE_POLEVAULTER_PRE_VAULT;
		mHasObject = true;
		mVariant = false;
		mPosX = WIDE_BOARD_WIDTH + 70 + Rand(10);
		if (IsOnBoard())
		{
			PlayZombieReanim("anim_run", ReanimLoopType::REANIM_LOOP, 0, 0.0f);
			PickRandomSpeed();
		}
		if (mApp->IsWallnutBowlingLevel())
		{
			mZombieAttackRect = Rect(-229, 0, 270, 115);
		}
		else
		{
			mZombieAttackRect = Rect(-29, 0, 70, 115);
		}
		break;

	case ZombieType::ZOMBIE_DOLPHIN_RIDER:
		mBodyHealth = 550;
		mHasObject = mBoard && mBoard->mHasWaterwayMap;
		mAnimTicksPerFrame = 6;
		mZombiePhase = ZombiePhase::PHASE_DOLPHIN_WALKING;
		mVariant = false;
		if (IsOnBoard())
		{
			PlayZombieReanim("anim_walkdolphin", ReanimLoopType::REANIM_LOOP, 0, 0.0f);
			PickRandomSpeed();
		}
		SetupWaterTrack("zombie_dolphinrider_whitewater");
		SetupWaterTrack("zombie_dolphinrider_dolphininwater");
		break;

	case ZombieType::ZOMBIE_GARGANTUAR:
	case ZombieType::ZOMBIE_REDEYE_GARGANTUAR:
	{
		mWidth = 180;
		mHeight = 180;
		mBodyHealth = 3800;
		mAnimFrames = 24;
		mAnimTicksPerFrame = 8;
		mPosX = WIDE_BOARD_WIDTH + 45 + Rand(10);
		mZombieRect = Rect(-17, -38, 125, 154);
		mZombieAttackRect = Rect(-30, -38, 89, 154);
		mVariant = false;
		aRenderOffset = 8;
		mHasObject = true;

		int aPoleHit = Rand(100);
		int aPoleVariant;
		if (!IsOnBoard() || mBoard->mLevel == 48)
		{
			aPoleVariant = 0;
		}
		else
		{
			aPoleVariant = aPoleHit < 10 ? 2 : aPoleHit < 35 ? 1 : 0;
		}

		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		if (aPoleVariant == 2)
		{
			aBodyReanim->SetImageOverride("Zombie_gargantuar_telephonepole", IMAGE_REANIM_ZOMBIE_GARGANTUAR_ZOMBIE);
		}
		else if (aPoleVariant == 1)
		{
			aBodyReanim->SetImageOverride("Zombie_gargantuar_telephonepole", IMAGE_REANIM_ZOMBIE_GARGANTUAR_DUCKXING);
		}

		if (mZombieType == ZombieType::ZOMBIE_REDEYE_GARGANTUAR)
		{
			aBodyReanim->SetImageOverride("anim_head1", IMAGE_REANIM_ZOMBIE_GARGANTUAR_HEAD_REDEYE);
			mBodyHealth = 7500;
		}

		break;
	}

	case ZombieType::ZOMBIE_ZAMBONI:
		mBodyHealth = 1650;
		mAnimFrames = 2;
		mAnimTicksPerFrame = 8;
		mPosX = WIDE_BOARD_WIDTH + Rand(10);
		aRenderOffset = 8;
		PlayZombieReanim("anim_drive", ReanimLoopType::REANIM_LOOP, 0, 12.0f);
		mZombieRect = Rect(0, -13, 153, 140);
		mZombieAttackRect = Rect(10, -13, 133, 140);
		mVariant = false;
		break;

	case ZombieType::ZOMBIE_CATAPULT:
		mBodyHealth = 1100;
		mPosX = WIDE_BOARD_WIDTH + 25 + Rand(10);
		mSummonCounter = 20;
		if (IsOnBoard())
		{
			PlayZombieReanim("anim_walk", ReanimLoopType::REANIM_LOOP, 0, 5.5f);
		}
		else
		{
			PlayZombieReanim("anim_idle", ReanimLoopType::REANIM_LOOP, 0, 8.0f);
		}
		mZombieRect = Rect(0, -13, 153, 140);
		mZombieAttackRect = Rect(10, -13, 133, 140);
		mVariant = false;
		break;

	case ZombieType::ZOMBIE_SNORKEL:
		mZombieRect = Rect(12, 0, 62, 115);
		mZombieAttackRect = Rect(-5, 0, 55, 115);
		SetupWaterTrack("Zombie_snorkle_whitewater");
		SetupWaterTrack("Zombie_snorkle_whitewater2");
		if (mBoard && mBoard->mHasWaterwayMap)
			ReanimShowPrefix("Zombie_snorkle_whitewater", RENDER_GROUP_HIDDEN);
		mVariant = false;
		mZombiePhase = ZombiePhase::PHASE_SNORKEL_WALKING;
		break;

	case ZombieType::ZOMBIE_JACK_IN_THE_BOX:
	{
		mBodyHealth = 500;
		mAnimTicksPerFrame = 6;
		mZombieAttackRect = Rect(20, 0, 50, 115);

		if (IsOnBoard())
		{
			mZombiePhase = ZombiePhase::PHASE_JACK_IN_THE_BOX_RUNNING;
		}

		break;
	}

	case ZombieType::ZOMBIE_BOBSLED:
	{
		if (theWalkingBobsled)
		{
			mVariant = false;
			mZombieRect = Rect(36, 0, 42, 115);
			StartWalkAnim(0);
			break;
		}
		aRenderOffset = 3;

		if (theParentZombie)
		{
			int aPosition = 0;
			while (aPosition < NUM_BOBSLED_FOLLOWERS && theParentZombie->mFollowerZombieID[aPosition] != ZombieID::ZOMBIEID_NULL)
			{
				aPosition++;
			}
			PVZP_ASSERT(aPosition < 3);
			theParentZombie->mFollowerZombieID[aPosition] = mBoard->ZombieGetID(this);
			mRelatedZombieID = mBoard->ZombieGetID(theParentZombie);

			mPosX = theParentZombie->mPosX + (aPosition + 1) * 50;
			if (aPosition == 0)
			{
				aRenderOffset = 1;
				mAltitude = 9.0f;
			}
			else if (aPosition == 1)
			{
				aRenderOffset = 2;
				mAltitude = -7.0f;
			}
			else
			{
				aRenderOffset = 0;
				mAltitude = 9.0f;
			}
		}
		else
		{
			mPosX = WIDE_BOARD_WIDTH + 80;
			mZombieRect = Rect(-50, 0, 275, 115);
			mHelmType = HelmType::HELMTYPE_BOBSLED;
			mHelmHealth = 350;
			mAltitude = -10.0f;
		}

		mVelX = 0.6f;
		mZombiePhase = ZombiePhase::PHASE_BOBSLED_SLIDING;
		mPhaseCounter = 500;
		mVariant = false;

		if (mFromWave == Zombie::ZOMBIE_WAVE_CUTSCENE)
		{
			PlayZombieReanim("anim_jump", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 0, 20.0f);
			mApp->ReanimationGet(mBodyReanimID)->mAnimTime = 1.0f;
			mAltitude = 18.0f;
		}
		else if (IsOnBoard())
		{
			PlayZombieReanim("anim_push", ReanimLoopType::REANIM_LOOP, 0, 30.0f);
		}

		break;
	}

	case ZombieType::ZOMBIE_FLAG:
	{
		mHasObject = true;
		LoadPlainZombieReanim();

		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		if (Reanimation* aFlagReanim = mApp->AddReanimation(0.0f, 0.0f, 0, ReanimationType::REANIM_FLAG))
		{
			aFlagReanim->PlayReanim("Zombie_flag", ReanimLoopType::REANIM_LOOP, 0, 15.0f);
			mSpecialHeadReanimID = mApp->ReanimationGetID(aFlagReanim);
			ReanimatorTrackInstance* aTrackInstance = aBodyReanim->GetTrackInstanceByName("Zombie_flaghand");
			AttachReanim(aTrackInstance->mAttachmentID, aFlagReanim, 0.0f, 0.0f);
		}
		aBodyReanim->mFrameBasePose = 0;
		SetupZombatarFlagReanim(aZombatarRecordIndex);

		mPosX = WIDE_BOARD_WIDTH;
		break;
	}

	case ZombieType::ZOMBIE_POGO:
		mVariant = false;
		mZombiePhase = ZombiePhase::PHASE_POGO_BOUNCING;
		mPhaseCounter = Rand(POGO_BOUNCE_TIME) + 1;
		mHasObject = true;
		mBodyHealth = 550;
		mZombieAttackRect = Rect(10, 0, 30, 115);
		PlayZombieReanim("anim_pogo", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 0, 40.0f);
		mApp->ReanimationGet(mBodyReanimID)->mAnimTime = 1.0f;
		break;

	case ZombieType::ZOMBIE_NEWSPAPER:
		mZombieAttackRect = Rect(20, 0, 50, 115);
		mZombiePhase = ZombiePhase::PHASE_NEWSPAPER_READING;
		mShieldType = ShieldType::SHIELDTYPE_NEWSPAPER;
		mShieldHealth = LayeredShieldHealth(mShieldType);
		mVariant = false;
		AttachShield();
		break;

	case ZombieType::ZOMBIE_BALLOON:
	{
		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		aBodyReanim->SetTruncateDisappearingFrames(nullptr, false);

		if (IsOnBoard())
		{
			mAltitude = 25.0f;
			mZombiePhase = ZombiePhase::PHASE_BALLOON_FLYING;
			PlayZombieReanim("anim_idle", ReanimLoopType::REANIM_LOOP, 0, aBodyReanim->mAnimRate);
		}
		else
		{
			float aAnimRate = RandRangeFloat(8.0f, 10.0f);
			SetAnimRate(aAnimRate);
		}

		if (Reanimation* aPropellerReanim = mApp->AddReanimation(0.0f, 0.0f, 0, aZombieDef.mReanimationType))
		{
			aPropellerReanim->SetFramesForLayer("Propeller");
			aPropellerReanim->mLoopType = ReanimLoopType::REANIM_LOOP_FULL_LAST_FRAME;
			aPropellerReanim->AttachToAnotherReanimation(aBodyReanim, "hat");
		}

		mFlyingHealth = 20;
		mZombieRect = Rect(36, 30, 42, 115);
		mZombieAttackRect = Rect(20, 30, 50, 115);
		mVariant = false;
		break;
	}

	case ZombieType::ZOMBIE_DANCER:
		mScaleZombie = 0.8f;
		aRenderOffset = 8;
		if (!IsOnBoard())
		{
			PlayZombieReanim("anim_armraise", ReanimLoopType::REANIM_LOOP, 0, 12.0f);
		}
		else
		{
			mZombiePhase = ZombiePhase::PHASE_DANCER_DANCING_IN;
			mVelX = 0.5f;
			mPhaseCounter = 300 + Rand(12);
			PlayZombieReanim("anim_moonwalk", ReanimLoopType::REANIM_LOOP, 0, 24.0f);
		}
		mBodyHealth = 550;
		mVariant = false;
		break;

	case ZombieType::ZOMBIE_BACKUP_DANCER:
		mScaleZombie = 0.8f;
		aRenderOffset = 8;
		if (!IsOnBoard())
		{
			PlayZombieReanim("anim_armraise", ReanimLoopType::REANIM_LOOP, 0, 12.0f);
		}
		mZombiePhase = ZombiePhase::PHASE_DANCER_DANCING_LEFT;
		mVariant = false;
		break;

	case ZombieType::ZOMBIE_IMP:
		if (!IsOnBoard())
		{
			PlayZombieReanim("anim_walk", ReanimLoopType::REANIM_LOOP, 0, 12.0f);
		}
		if (mApp->IsIZombieLevel())
		{
			mBodyHealth = 70;
		}
		break;

	case ZombieType::ZOMBIE_BOSS:
		mPosX = 0.0f;
		mPosY = 0.0f;
		mZombieRect = Rect(700, 80, 90, 430);
		mZombieAttackRect = Rect(0, 0, 0, 0);
		aRenderLayer = RenderLayer::RENDER_LAYER_TOP;
		mBodyHealth = mApp->IsAdventureMode() ? 40000 : 60000;
		if (IsOnBoard())
		{
			PlayZombieReanim("anim_enter", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 0, 12.0f);
			mSummonCounter = 500;
			mBossHeadCounter = 5000;
			mZombiePhase = ZombiePhase::PHASE_BOSS_ENTER;
		}
		else
		{
			PlayZombieReanim("anim_head_idle", ReanimLoopType::REANIM_LOOP, 0, 12.0f);
		}
		BossSetupReanim();
		break;

	case ZombieType::ZOMBIE_PEA_HEAD:
	{
		LoadPlainZombieReanim();
		ReanimShowPrefix("anim_hair", RENDER_GROUP_HIDDEN);
		ReanimShowPrefix("anim_head2", RENDER_GROUP_HIDDEN);

		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		if (IsOnBoard())
		{
			aBodyReanim->SetFramesForLayer("anim_walk2");
		}

		ReanimatorTrackInstance* aTrackInstance = aBodyReanim->GetTrackInstanceByName("anim_head1");
		aTrackInstance->mImageOverride = IMAGE_BLANK;
		Reanimation* aHeadReanim = mApp->AddReanimation(0.0f, 0.0f, 0, ReanimationType::REANIM_PEASHOOTER);
		if (!aHeadReanim)
			return;
		aHeadReanim->PlayReanim("anim_head_idle", ReanimLoopType::REANIM_LOOP, 0, 15.0f);
		mSpecialHeadReanimID = mApp->ReanimationGetID(aHeadReanim);
		AttachEffect* aAttachEffect = AttachReanim(aTrackInstance->mAttachmentID, aHeadReanim, 0.0f, 0.0f);
		aBodyReanim->mFrameBasePose = 0;
		if (aAttachEffect)
			PvzpScaleRotateTransformMatrix(aAttachEffect->mOffset, 65.0f, -5.0f, 0.2f, -1.0f, 1.0f);

		mPhaseCounter = 150;
		mVariant = false;
		break;
	}

	case ZombieType::ZOMBIE_WALLNUT_HEAD:
	{
		LoadPlainZombieReanim();
		ReanimShowPrefix("anim_hair", RENDER_GROUP_HIDDEN);
		ReanimShowPrefix("anim_head", RENDER_GROUP_HIDDEN);
		ReanimShowPrefix("Zombie_tie", RENDER_GROUP_HIDDEN);

		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		ReanimatorTrackInstance* aTrackInstance = aBodyReanim->GetTrackInstanceByName("Zombie_body");
		Reanimation* aHeadReanim = mApp->AddReanimation(0.0f, 0.0f, 0, ReanimationType::REANIM_WALLNUT);
		if (!aHeadReanim)
			return;
		aHeadReanim->PlayReanim("anim_idle", ReanimLoopType::REANIM_LOOP, 0, 15.0f);
		mSpecialHeadReanimID = mApp->ReanimationGetID(aHeadReanim);
		AttachEffect* aAttachEffect = AttachReanim(aTrackInstance->mAttachmentID, aHeadReanim, 0.0f, 0.0f);
		aBodyReanim->mFrameBasePose = 0;
		if (aAttachEffect)
			PvzpScaleRotateTransformMatrix(aAttachEffect->mOffset, 50.0f, 0.0f, 0.2f, -0.8f, 0.8f);

		mHelmType = HelmType::HELMTYPE_WALLNUT;
		mHelmHealth = 1300;
		mVariant = false;
		break;
	}

	case ZombieType::ZOMBIE_TALLNUT_HEAD:
	{
		LoadPlainZombieReanim();
		ReanimShowPrefix("anim_hair", RENDER_GROUP_HIDDEN);
		ReanimShowPrefix("anim_head", RENDER_GROUP_HIDDEN);
		ReanimShowPrefix("Zombie_tie", RENDER_GROUP_HIDDEN);

		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		ReanimatorTrackInstance* aTrackInstance = aBodyReanim->GetTrackInstanceByName("Zombie_body");
		Reanimation* aHeadReanim = mApp->AddReanimation(0.0f, 0.0f, 0, ReanimationType::REANIM_TALLNUT);
		if (!aHeadReanim)
			return;
		aHeadReanim->PlayReanim("anim_idle", ReanimLoopType::REANIM_LOOP, 0, 15.0f);
		mSpecialHeadReanimID = mApp->ReanimationGetID(aHeadReanim);
		AttachEffect* aAttachEffect = AttachReanim(aTrackInstance->mAttachmentID, aHeadReanim, 0.0f, 0.0f);
		aBodyReanim->mFrameBasePose = 0;
		if (aAttachEffect)
			PvzpScaleRotateTransformMatrix(aAttachEffect->mOffset, 37.0f, 0.0f, 0.2f, -0.8f, 0.8f);

		mHelmType = HelmType::HELMTYPE_TALLNUT;
		mHelmHealth = 2600;
		mVariant = false;
		mPosX += 30.0f;
		break;
	}

	case ZombieType::ZOMBIE_JALAPENO_HEAD:
	{
		LoadPlainZombieReanim();
		ReanimShowPrefix("anim_hair", RENDER_GROUP_HIDDEN);
		ReanimShowPrefix("anim_head", RENDER_GROUP_HIDDEN);
		ReanimShowPrefix("Zombie_tie", RENDER_GROUP_HIDDEN);

		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		ReanimatorTrackInstance* aTrackInstance = aBodyReanim->GetTrackInstanceByName("Zombie_body");
		Reanimation* aHeadReanim = mApp->AddReanimation(0.0f, 0.0f, 0, ReanimationType::REANIM_JALAPENO);
		if (!aHeadReanim)
			return;
		aHeadReanim->PlayReanim("anim_idle", ReanimLoopType::REANIM_LOOP, 0, 15.0f);
		mSpecialHeadReanimID = mApp->ReanimationGetID(aHeadReanim);
		AttachEffect* aAttachEffect = AttachReanim(aTrackInstance->mAttachmentID, aHeadReanim, 0.0f, 0.0f);
		aBodyReanim->mFrameBasePose = 0;
		if (aAttachEffect)
			PvzpScaleRotateTransformMatrix(aAttachEffect->mOffset, 55.0f, -5.0f, 0.2f, -1.0f, 1.0f);

		mVariant = false;
		mBodyHealth = 550;
		int aDistance = 275 + Rand(175);
		mPhaseCounter = static_cast<int>(aDistance / mVelX) * ZOMBIE_LIMP_SPEED_FACTOR;
		break;
	}

	case ZombieType::ZOMBIE_GATLING_HEAD:
	{
		LoadPlainZombieReanim();
		ReanimShowPrefix("anim_hair", RENDER_GROUP_HIDDEN);
		ReanimShowPrefix("anim_head2", RENDER_GROUP_HIDDEN);

		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		if (IsOnBoard())
		{
			aBodyReanim->SetFramesForLayer("anim_walk2");
		}

		ReanimatorTrackInstance* aTrackInstance = aBodyReanim->GetTrackInstanceByName("anim_head1");
		aTrackInstance->mImageOverride = IMAGE_BLANK;
		Reanimation* aHeadReanim = mApp->AddReanimation(0.0f, 0.0f, 0, ReanimationType::REANIM_GATLINGPEA);
		if (!aHeadReanim)
			return;
		aHeadReanim->PlayReanim("anim_head_idle", ReanimLoopType::REANIM_LOOP, 0, 15.0f);
		mSpecialHeadReanimID = mApp->ReanimationGetID(aHeadReanim);
		AttachEffect* aAttachEffect = AttachReanim(aTrackInstance->mAttachmentID, aHeadReanim, 0.0f, 0.0f);
		aBodyReanim->mFrameBasePose = 0;
		if (aAttachEffect)
			PvzpScaleRotateTransformMatrix(aAttachEffect->mOffset, 65.0f, -5.0f, 0.2f, -1.0f, 1.0f);

		mPhaseCounter = 150;
		mVariant = false;
		break;
	}

	case ZombieType::ZOMBIE_SQUASH_HEAD:
	{
		LoadPlainZombieReanim();
		ReanimShowPrefix("anim_hair", RENDER_GROUP_HIDDEN);
		ReanimShowPrefix("anim_head2", RENDER_GROUP_HIDDEN);

		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		if (IsOnBoard())
		{
			aBodyReanim->SetFramesForLayer("anim_walk2");
		}

		ReanimatorTrackInstance* aTrackInstance = aBodyReanim->GetTrackInstanceByName("anim_head1");
		aTrackInstance->mImageOverride = IMAGE_BLANK;
		Reanimation* aHeadReanim = mApp->AddReanimation(0.0f, 0.0f, 0, ReanimationType::REANIM_SQUASH);
		if (!aHeadReanim)
			return;
		aHeadReanim->PlayReanim("anim_idle", ReanimLoopType::REANIM_LOOP, 0, 15.0f);
		mSpecialHeadReanimID = mApp->ReanimationGetID(aHeadReanim);
		AttachEffect* aAttachEffect = AttachReanim(aTrackInstance->mAttachmentID, aHeadReanim, 0.0f, 0.0f);
		aBodyReanim->mFrameBasePose = 0;
		if (aAttachEffect)
			PvzpScaleRotateTransformMatrix(aAttachEffect->mOffset, 55.0f, -15.0f, 0.2f, -0.75f, 0.75f);

		mZombiePhase = ZombiePhase::PHASE_SQUASH_PRE_LAUNCH;
		mVariant = false;
		break;
	}
	case ZombieType::ZOMBIE_CACHED_POLEVAULTER_WITH_POLE:
	case ZombieType::NUM_ZOMBIE_TYPES:
	case ZombieType::NUM_CACHED_ZOMBIE_TYPES:
	case ZombieType::ZOMBIE_INVALID:
		break;
	}

	if (IsOnBoard() && mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZOMBIQUARIUM)
	{
		float aAnimRate = RandRangeFloat(8.0f, 10.0f);
		PlayZombieReanim("anim_aquarium_swim", ReanimLoopType::REANIM_LOOP, 0, aAnimRate);

		mZombieHeight = ZombieHeight::HEIGHT_ZOMBIQUARIUM;
		mZombiePhase = ZombiePhase::PHASE_ZOMBIQUARIUM_DRIFT;
		mPhaseCounter = 200;
		mBodyHealth = 200;
		mSummonCounter = RandRangeInt(200, 400);
	}

	if (mApp->UsesRelayCombatRules() && ActiveGameConfig::HasOverrides() &&
		(theType != ZOMBIE_BOSS || (mBoard && mBoard->IsRelayZombossStage())))
	{
		const int aMaxBodyHealth = theType == ZOMBIE_BOSS ? 2000000 : 60000;
		mBodyHealth = ActiveGameConfig::Int("zombie_health." + std::to_string(static_cast<int>(theType)), mBodyHealth, 1, aMaxBodyHealth);
		if (mHelmHealth > 0)
			mHelmHealth = ActiveGameConfig::Int("armor.helm." + std::to_string(static_cast<int>(mHelmType)), mHelmHealth, 1, 8000);
		if (mShieldHealth > 0)
			mShieldHealth = ActiveGameConfig::Int("armor.shield." + std::to_string(static_cast<int>(mShieldType)), mShieldHealth, 1, 8000);
		if (mFlyingHealth > 0)
			mFlyingHealth = ActiveGameConfig::Int("armor.balloon_health", mFlyingHealth, 1, 8000);
	}

	if (mApp->IsLittleTroubleLevel() && (IsOnBoard() || theFromWave == Zombie::ZOMBIE_WAVE_CUTSCENE))
	{
		mScaleZombie = 0.5f;
		mBodyHealth /= 4;
		mHelmHealth /= 4;
		mShieldHealth /= 4;
		mFlyingHealth /= 4;
	}

	UpdateAnimSpeed();
	if (mVariant)
	{
		ReanimShowPrefix("anim_tongue", RENDER_GROUP_NORMAL);
	}

	mBodyMaxHealth = mBodyHealth;
	mHelmMaxHealth = mHelmHealth;
	mShieldMaxHealth = mShieldHealth;
	mFlyingMaxHealth = mFlyingHealth;
	mDead = false;
	mX = static_cast<int>(mPosX);
	mY = static_cast<int>(mPosY);
	mRenderOrder = Board::MakeRenderOrder(aRenderLayer, mRow, aRenderOffset);
	if (mZombieHeight == ZombieHeight::HEIGHT_ZOMBIQUARIUM)
	{
		mBodyMaxHealth = 300;
	}

	if (IsOnBoard())
	{
		PlayZombieAppearSound();
		StartZombieSound();
	}

	UpdateReanim();
}

void Zombie::SetupDoorArms(Reanimation* aReanim, bool theShow)
{
	int aArmGroup = RENDER_GROUP_NORMAL;
	int aDoorGroup = RENDER_GROUP_HIDDEN;
	if (theShow)
	{
		aArmGroup = RENDER_GROUP_HIDDEN;
		aDoorGroup = RENDER_GROUP_NORMAL;
	}

	aReanim->AssignRenderGroupToPrefix("Zombie_outerarm_hand", aArmGroup);
	aReanim->AssignRenderGroupToPrefix("Zombie_outerarm_lower", aArmGroup);
	aReanim->AssignRenderGroupToPrefix("Zombie_outerarm_upper", aArmGroup);
	aReanim->AssignRenderGroupToPrefix("anim_innerarm", aArmGroup);
	aReanim->AssignRenderGroupToPrefix("Zombie_outerarm_screendoor", aDoorGroup);
	aReanim->AssignRenderGroupToPrefix("Zombie_innerarm_screendoor", aDoorGroup);
	aReanim->AssignRenderGroupToPrefix("Zombie_innerarm_screendoor_hand", aDoorGroup);
}

void Zombie::SetupReanimLayers(Reanimation* aReanim, ZombieType theZombieType)
{
	aReanim->AssignRenderGroupToPrefix("anim_cone", RENDER_GROUP_HIDDEN);
	aReanim->AssignRenderGroupToPrefix("anim_bucket", RENDER_GROUP_HIDDEN);
	aReanim->AssignRenderGroupToPrefix("anim_screendoor", RENDER_GROUP_HIDDEN);
	aReanim->AssignRenderGroupToPrefix("Zombie_flaghand", RENDER_GROUP_HIDDEN);
	aReanim->AssignRenderGroupToPrefix("Zombie_duckytube", RENDER_GROUP_HIDDEN);
	aReanim->AssignRenderGroupToPrefix("anim_tongue", RENDER_GROUP_HIDDEN);
	aReanim->AssignRenderGroupToPrefix("Zombie_mustache", RENDER_GROUP_HIDDEN);
	SetupDoorArms(aReanim, false);

	if (theZombieType == ZombieType::ZOMBIE_TRAFFIC_CONE)
	{
		aReanim->AssignRenderGroupToPrefix("anim_cone", RENDER_GROUP_NORMAL);
		aReanim->AssignRenderGroupToPrefix("anim_hair", RENDER_GROUP_HIDDEN);
	}
	else if (theZombieType == ZombieType::ZOMBIE_PAIL)
	{
		aReanim->AssignRenderGroupToPrefix("anim_bucket", RENDER_GROUP_NORMAL);
		aReanim->AssignRenderGroupToPrefix("anim_hair", RENDER_GROUP_HIDDEN);
	}
	else if (theZombieType == ZombieType::ZOMBIE_DOOR)
	{
		SetupDoorArms(aReanim, true);
	}
	else if (theZombieType == ZombieType::ZOMBIE_NEWSPAPER)
	{
		aReanim->AssignRenderGroupToPrefix("Zombie_paper_paper", RENDER_GROUP_HIDDEN);
	}
	else if (theZombieType == ZombieType::ZOMBIE_FLAG)
	{
		aReanim->AssignRenderGroupToPrefix("anim_innerarm", RENDER_GROUP_HIDDEN);
		aReanim->AssignRenderGroupToTrack("Zombie_flaghand", RENDER_GROUP_NORMAL);
		aReanim->AssignRenderGroupToTrack("Zombie_innerarm_screendoor", RENDER_GROUP_NORMAL);
	}
	else if (theZombieType == ZombieType::ZOMBIE_DUCKY_TUBE)
	{
		aReanim->AssignRenderGroupToPrefix("Zombie_duckytube", RENDER_GROUP_NORMAL);
	}
}

void Zombie::ShowDoorArms(bool theShow)
{
	Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
	if (aBodyReanim)
	{
		SetupDoorArms(aBodyReanim, theShow);
		if (!mHasArm)
		{
			ReanimShowPrefix("Zombie_outerarm_lower", RENDER_GROUP_HIDDEN);
			ReanimShowPrefix("Zombie_outerarm_hand", RENDER_GROUP_HIDDEN);
		}
	}
}

void Zombie::ReanimIgnoreClipRect(const char* theTrackName, bool theIgnoreClipRect)
{
	Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
	if (aBodyReanim == nullptr)
		return;

	for (int i = 0; i < aBodyReanim->mDefinition->mTracks.count; i++)
	{
		if (strcasecmp(aBodyReanim->mDefinition->mTracks.tracks[i].mName, theTrackName) == 0)
		{
			aBodyReanim->mTrackInstances[i].mIgnoreClipRect = theIgnoreClipRect;
		}
	}
}

void Zombie::ReanimReenableClipping()
{
	Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
	if (aBodyReanim == nullptr)
		return;

	for (int i = 0; i < aBodyReanim->mDefinition->mTracks.count; i++)
	{
		aBodyReanim->mTrackInstances[i].mIgnoreClipRect = false;
	}
}

void Zombie::LoadPlainZombieReanim()
{
	mZombieAttackRect = Rect(20, 0, 50, 115);
	Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
	if (aBodyReanim == nullptr)
		return;

	SetupReanimLayers(aBodyReanim, mZombieType);
	if (mBoard)
	{
		EnableMustache(mBoard->mMustacheMode);
		EnableFuture(mBoard->mFutureMode);
	}

	if ((mBoard && mBoard->mPlantRow[mRow] == PlantRowType::PLANTROW_POOL && mFromWave != Zombie::ZOMBIE_WAVE_CUTSCENE) || mZombieType == ZombieType::ZOMBIE_DUCKY_TUBE)
	{
		ReanimShowPrefix("zombie_duckytube", RENDER_GROUP_NORMAL);
		ReanimIgnoreClipRect("Zombie_duckytube", true);
		ReanimIgnoreClipRect("Zombie_outerarm_hand", true);
		ReanimIgnoreClipRect("Zombie_innerarm3", true);
		SetupWaterTrack("Zombie_whitewater");
		SetupWaterTrack("Zombie_whitewater2");
		if (mBoard && mBoard->mHasWaterwayMap)
			ReanimShowPrefix("Zombie_whitewater", RENDER_GROUP_HIDDEN);
	}
}

Reanimation* Zombie::LoadReanim(ReanimationType theReanimationType)
{
	Reanimation* aBodyReanim = mApp->AddReanimation(0.0f, 0.0f, 0, theReanimationType);
	if (!aBodyReanim)
		return nullptr;
	mBodyReanimID = mApp->ReanimationGetID(aBodyReanim);
	aBodyReanim->mLoopType = ReanimLoopType::REANIM_LOOP;
	aBodyReanim->mIsAttachment = true;

	if (!IsOnBoard())
	{
		if (Rand(4) > 0 && aBodyReanim->TrackExists("anim_idle2"))
		{
			float aRanimRate = RandRangeFloat(12.0f, 24.0f);
			PlayZombieReanim("anim_idle2", ReanimLoopType::REANIM_LOOP, 0, aRanimRate);
		}
		else if (aBodyReanim->TrackExists("anim_idle"))
		{
			float aRanimRate = RandRangeFloat(12.0f, 18.0f);
			PlayZombieReanim("anim_idle", ReanimLoopType::REANIM_LOOP, 0, aRanimRate);
		}

		aBodyReanim->mAnimTime = RandRangeFloat(0.0f, 0.99f);
	}
	else
	{
		StartWalkAnim(0);
	}

	return aBodyReanim;
}

namespace
{
bool BungeePayloadFits(Board& theBoard, ZombieType theType, int theCol, int theRow)
{
	if (theBoard.IsPoolSquare(theCol, theRow))
		return Zombie::ZombieTypeCanGoInPool(theType) || theType == ZOMBIE_BALLOON;
	if (Board::IsZombieTypePoolOnly(theType))
		return false;
	return theBoard.mGridSquareType[theCol][theRow] != GRIDSQUARE_HIGH_GROUND ||
		Zombie::ZombieTypeCanGoOnHighGround(theType);
}

std::array<bool, NUM_ZOMBIE_TYPES> BungeePayloadPool(Board& theBoard)
{
	std::array<bool, NUM_ZOMBIE_TYPES> aPool{};
	if (!theBoard.mApp || !theBoard.mApp->UsesRelayCombatRules())
		return aPool;
	if (theBoard.IsRelayZombossStage())
	{
		// The final stage has no normal waves. Use the same tier-weighted pool in test and room play.
		const int phase = theBoard.ActiveBossInfo().phase;
		aPool[ZOMBIE_NORMAL] = aPool[ZOMBIE_TRAFFIC_CONE] = aPool[ZOMBIE_PAIL] = true;
		aPool[ZOMBIE_DOOR] = aPool[ZOMBIE_FOOTBALL] = phase >= 2;
		aPool[ZOMBIE_JACK_IN_THE_BOX] = phase >= 3;
		return aPool;
	}
	std::copy_n(theBoard.mZombieAllowed, NUM_ZOMBIE_TYPES, aPool.begin());
	if (theBoard.mApp->IsIZombieLevel())
	{
		for (int i = 0; i < theBoard.mSeedBank->mNumPackets; ++i)
		{
			const SeedType aSeed = theBoard.mSeedBank->mSeedPackets[i].mPacketType;
			if (aSeed >= SEED_ZOMBIE_NORMAL && aSeed <= SEED_ZOMBIE_IMP)
				aPool[Challenge::IZombieSeedTypeToZombieType(aSeed)] = true;
		}
	}
	aPool[ZOMBIE_EXPLORER] = false;
	aPool[ZOMBIE_TOMB_RAISER] = false;
	aPool[ZOMBIE_PUPPETEER] = false;
	aPool[ZOMBIE_PUPPET] = false;
	aPool[ZOMBIE_BUNGEE] = false;
	aPool[ZOMBIE_BOSS] = false;
	if (std::ranges::none_of(aPool, std::identity{}) &&
		theBoard.mApp->mAugmentTestActive)
	{
		for (const ZombieType aFallback : {ZOMBIE_NORMAL, ZOMBIE_TRAFFIC_CONE, ZOMBIE_PAIL,
			ZOMBIE_DOOR, ZOMBIE_FOOTBALL, ZOMBIE_JACK_IN_THE_BOX})
		{
			aPool[aFallback] = true;
		}
	}
	return aPool;
}
}

bool Zombie::IsPayloadBungee() const
{
	return mZombieType == ZOMBIE_BUNGEE && mApp && mApp->UsesRelayCombatRules();
}

int Zombie::CountBungeesTargetingSunFlowers()
{
	int aCount = 0;

	for (Zombie* aZombie : mBoard->mZombies)
	{
		if (aZombie->mDead)
			continue;
		if (!aZombie->IsDeadOrDying() && aZombie->mZombieType == ZombieType::ZOMBIE_BUNGEE && aZombie->mTargetCol != -1)
		{
			Plant* aPlant = mBoard->GetTopPlantAt(aZombie->mTargetCol, aZombie->mRow, PlantPriority::TOPPLANT_BUNGEE_ORDER);
			if (aPlant && aPlant->MakesSun())
			{
				aCount++;
			}
		}
	}

	return aCount;
}

void Zombie::PickBungeeZombieTarget(int theColumn)
{
	if (!IsPayloadBungee())
	{
		bool aAllowSunFlowerTarget = true;
		if (CountBungeesTargetingSunFlowers() == mBoard->CountSunFlowers() - 1)
		{
			aAllowSunFlowerTarget = false;
		}

		PvzpWeightedGridArray aPicks[MAX_GRID_SIZE_X * MAX_GRID_SIZE_Y];
		int aPickCount = 0;

		for (int x = 0; x < MAX_GRID_SIZE_X; x++)
		{
			if (theColumn == -1 || theColumn == x)
			{
				for (int y = 0; y < MAX_GRID_SIZE_Y; y++)
				{
					int aWeight = 1;
					if (mBoard->GetGraveStoneAt(x, y) || mBoard->mGridSquareType[x][y] == GridSquareType::GRIDSQUARE_DIRT)
					{
						continue;
					}

					Plant* aPlant = mBoard->GetTopPlantAt(x, y, PlantPriority::TOPPLANT_BUNGEE_ORDER);
					if (aPlant)
					{
						if (mBoard->IsGoldenSunflower(aPlant) || mBoard->IsGoldenFlowerPot(aPlant))
							continue;
						if (!aAllowSunFlowerTarget && aPlant->MakesSun())
						{
							continue;
						}

						if (aPlant->mSeedType == SeedType::SEED_GRAVEBUSTER || aPlant->mSeedType == SeedType::SEED_COBCANNON)
						{
							continue;
						}

						aWeight = 10000;
					}

					if (!mBoard->BungeeIsTargetingCell(x, y))
					{
						aPicks[aPickCount].mX = x;
						aPicks[aPickCount].mY = y;
						aPicks[aPickCount].mWeight = aWeight;
						aPickCount++;
					}
				}
			}
		}

		if (aPickCount == 0)
		{
			DieNoLoot();
			return;
		}

		PvzpWeightedGridArray* aGrid = PvzpPickFromWeightedGridArray(aPicks, aPickCount);
		mTargetCol = aGrid->mX;
		SetRow(aGrid->mY);
		mPosX = mBoard->GridToPixelX(mTargetCol, mRow);
		mX = static_cast<int>(mPosX);
		mPosY = GetPosYBasedOnRow(mRow);
		mY = static_cast<int>(mPosY);
		mRenderOrder = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_GRAVE_STONE, mRow, 7);
		return;
	}

	const auto aPool = BungeePayloadPool(*mBoard);
	PvzpWeightedGridArray aPicks[MAX_GRID_SIZE_X * MAX_GRID_SIZE_Y];
	int aPickCount = 0;
	int anAvailableCells = 0;
	for (int aCol = mBossBungeeMinCol; aCol < MAX_GRID_SIZE_X; ++aCol)
	{
		if (theColumn >= 1 && theColumn != aCol)
			continue;
		for (int aRow = 0; aRow < MAX_GRID_SIZE_Y; ++aRow)
		{
			if (!mBoard->RowCanHaveZombies(aRow) || mBoard->mGridSquareType[aCol][aRow] == GRIDSQUARE_DIRT)
				continue;
			for (int aType = 0; aType < NUM_ZOMBIE_TYPES; ++aType)
			{
				if (aPool[aType] && BungeePayloadFits(*mBoard, static_cast<ZombieType>(aType), aCol, aRow))
				{
					const int aWeight = mBoard->BungeeIsTargetingCell(aCol, aRow) ? 0 : 1;
					aPicks[aPickCount++] = {aCol, aRow, aWeight};
					anAvailableCells += aWeight;
					break;
				}
			}
		}
	}
	if (aPickCount == 0)
		return;
	if (anAvailableCells == 0)
	{
		if (!mApp->IsBungeeBlitzLevel())
			return;
		for (int i = 0; i < aPickCount; ++i)
			aPicks[i].mWeight = 1;
	}
	const auto* aGrid = PvzpPickFromWeightedGridArray(aPicks, aPickCount);
	mTargetCol = aGrid->mX;
	SetRow(aGrid->mY);
	mPosX = mBoard->GridToPixelX(mTargetCol, mRow);
	mX = static_cast<int>(mPosX);
	mPosY = GetPosYBasedOnRow(mRow);
	mY = static_cast<int>(mPosY);
	mRenderOrder = Board::MakeRenderOrder(RENDER_LAYER_GRAVE_STONE, mRow, 7);
}

void Zombie::BungeeDropZombie(Zombie* theDroppedZombie, int theGridX, int theGridY)
{
	mTargetCol = theGridX;
	SetRow(theGridY);
	mPosX = mBoard->GridToPixelX(mTargetCol, mRow);
	mX = static_cast<int>(mPosX);
	mPosY = GetPosYBasedOnRow(mRow);
	mY = static_cast<int>(mPosY);
	mRenderOrder = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_GRAVE_STONE, mRow, 7);
	PlayZombieReanim("anim_raise", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 0, 36.0f);
	mRelatedZombieID = mBoard->ZombieGetID(theDroppedZombie);

	theDroppedZombie->mPosX = mPosX - 15.0f;
	theDroppedZombie->mX = static_cast<int>(theDroppedZombie->mPosX);
	theDroppedZombie->SetRow(theGridY);
	theDroppedZombie->mPosY = GetPosYBasedOnRow(theGridY);
	theDroppedZombie->mY = static_cast<int>(theDroppedZombie->mPosY);
	theDroppedZombie->mZombieHeight = ZombieHeight::HEIGHT_GETTING_BUNGEE_DROPPED;
	theDroppedZombie->PlayZombieReanim("anim_idle", ReanimLoopType::REANIM_LOOP, 0, 0.0f);
	theDroppedZombie->mRenderOrder = mRenderOrder + 1;
}

bool Zombie::HasPendingBungeePayload() const
{
	return IsPayloadBungee() && !mHitUmbrella &&
		(mZombiePhase == PHASE_BUNGEE_DIVING || mZombiePhase == PHASE_BUNGEE_DIVING_SCREAMING ||
			mZombiePhase == PHASE_BUNGEE_AT_BOTTOM || mZombiePhase == PHASE_BUNGEE_GRABBING);
}

Zombie* Zombie::GetBungeePayload() const
{
	if (!IsPayloadBungee() || mBungeePayloadID == ZOMBIEID_NULL)
		return nullptr;
	auto* aPayload = mBoard->ZombieTryToGet(mBungeePayloadID);
	return aPayload && !aPayload->mDead && aPayload->mZombieHeight == HEIGHT_GETTING_BUNGEE_DROPPED ? aPayload : nullptr;
}

void Zombie::CreateBungeePayload()
{
	if (!HasPendingBungeePayload() || mBungeePayloadID != ZOMBIEID_NULL || mTargetCol < 1 || mTargetCol >= MAX_GRID_SIZE_X)
		return;

	const auto aPool = BungeePayloadPool(*mBoard);
	const int aDifficulty = mApp->IsRelayRoomMatch() ? std::clamp(mApp->mRelay->GetRoom().difficulty, 0, 3) :
		mApp->IsSurvivalEndless(mApp->mGameMode) ? 3 : mApp->IsSurvivalHard(mApp->mGameMode) ? 2 : 1;
	constexpr const char* aDifficultyNames[] = {"fast", "normal", "hard", "extreme"};
	constexpr const char* aTierNames[] = {"light", "medium", "heavy"};
	constexpr int aDefaultWeights[][3] = {{100, 45, 12}, {100, 65, 25}, {100, 80, 45}, {100, 100, 65}};
	const std::string aPath = std::string("zombie_mechanics.bungee.weightByDifficulty.") + aDifficultyNames[aDifficulty] + ".";
	int aTierWeights[3];
	for (int aTier = 0; aTier < 3; ++aTier)
		aTierWeights[aTier] = ActiveGameConfig::Int(aPath + aTierNames[aTier], aDefaultWeights[aDifficulty][aTier], 1, 100000);

	PvzpWeightedArray aPicks[NUM_ZOMBIE_TYPES];
	int aCount = 0;
	for (int aType = 0; aType < NUM_ZOMBIE_TYPES; ++aType)
	{
		const auto aZombieType = static_cast<ZombieType>(aType);
		if (!aPool[aType] || !BungeePayloadFits(*mBoard, aZombieType, mTargetCol, mRow))
			continue;
		const auto& aDefinition = GetZombieDefinition(aZombieType);
		const int aTier = aDefinition.mZombieValue <= 2 ? 0 : aDefinition.mZombieValue <= 5 ? 1 : 2;
		aPicks[aCount++] = {aType, ActiveGameConfig::Int(aPath + aDefinition.mZombieName, aTierWeights[aTier], 1, 100000)};
	}
	if (aCount == 0)
		return;
	if (!mBungeeAllowHeavy)
	{
		// Weighted selection normalizes the retained entries. Preserve an all-heavy fallback.
		const auto end = std::stable_partition(aPicks, aPicks + aCount, [](const auto& pick) {
			return GetZombieDefinition(static_cast<ZombieType>(pick.mItem)).mZombieValue <= 5;
		});
		if (end != aPicks)
			aCount = static_cast<int>(end - aPicks);
	}
	const auto aType = static_cast<ZombieType>(PvzpPickFromWeightedArray(aPicks, aCount));
	PreloadZombieResources(aType);
	auto* aPayload = mBoard->AddUnboxedZombieInRow(aType, mRow, mFromWave, aType == ZOMBIE_BOBSLED);
	if (!aPayload)
		return;

	mBungeePayloadID = mBoard->ZombieGetID(aPayload);
	aPayload->mAirdropped = true;
	// Center the body under the carrier's hands, including wide vehicles and Gargantuars.
	const auto& aRect = aPayload->mZombieRect;
	aPayload->mPosX = mPosX + 40.0f - aRect.mX - aRect.mWidth * 0.5f;
	aPayload->mX = static_cast<int>(aPayload->mPosX);
	aPayload->mAltitude = 0.0f;
	aPayload->mPosY = aPayload->GetPosYBasedOnRow(mRow);
	aPayload->mY = static_cast<int>(aPayload->mPosY);
	aPayload->mOnHighGround = false;
	aPayload->mZombieHeight = HEIGHT_GETTING_BUNGEE_DROPPED;
	aPayload->mRenderOrder = mRenderOrder + 1;
	aPayload->StopZombieSound();
	aPayload->UpdateReanim();
}

float Zombie::BungeePayloadDrawOffsetY(const Zombie& thePayload) const
{
	return -mAltitude + std::max(0, -thePayload.mZombieRect.mY);
}

bool Zombie::CheckBungeeUmbrella()
{
	if (mHitUmbrella)
		return true;
	if (IsVaseDropTarget() || !UmbrellaWear::BeginBungee(*this, mBoard->FindUmbrellaPlant(mTargetCol, mRow)))
		return false;

	mApp->PlaySample(SOUND_BOING);
	mApp->PlayFoley(FOLEY_UMBRELLA);
	mZombiePhase = PHASE_BUNGEE_RISING;
	mRenderOrder = Board::MakeRenderOrder(RENDER_LAYER_TOP, 0, 1);
	if (IsPayloadBungee())
	{
		if (auto* aPayload = GetBungeePayload())
			aPayload->DieNoLoot();
		mBungeePayloadID = ZOMBIEID_NULL;
	}
	return true;
}

void Zombie::ReleaseBungeePayload(bool theIntercepted)
{
	if (!HasPendingBungeePayload() || mTargetCol < 1 || mTargetCol >= MAX_GRID_SIZE_X || CheckBungeeUmbrella())
		return;
	CreateBungeePayload();
	auto* aPayload = GetBungeePayload();
	mBungeePayloadID = ZOMBIEID_NULL;
	if (!aPayload)
		return;

	aPayload->mZombieHeight = HEIGHT_ZOMBIE_NORMAL;
	aPayload->mRenderOrder = Board::MakeRenderOrder(RENDER_LAYER_ZOMBIE, mRow, aPayload->mWidth > 120 ? 8 : 4);
	aPayload->mOnHighGround = mBoard->mGridSquareType[mTargetCol][mRow] == GRIDSQUARE_HIGH_GROUND;
	aPayload->mAltitude = aPayload->mOnHighGround ? HIGH_GROUND_HEIGHT : 0.0f;
	if (aPayload->mZombiePhase == PHASE_BALLOON_FLYING)
		aPayload->mAltitude += 25.0f;
	if (mBoard->IsPoolSquare(mTargetCol, mRow) && !aPayload->IsFlying())
	{
		aPayload->mInPool = true;
		if (aPayload->mZombieType == ZOMBIE_DOLPHIN_RIDER)
		{
			aPayload->mZombiePhase = PHASE_DOLPHIN_RIDING;
			aPayload->mZombieAttackRect = Rect(-29, 0, 70, 115);
			aPayload->PlayZombieReanim("anim_ride", REANIM_LOOP_FULL_LAST_FRAME, 0, 12.0f);
		}
		else if (aPayload->mZombieType == ZOMBIE_SNORKEL)
		{
			aPayload->mZombiePhase = PHASE_SNORKEL_WALKING_IN_POOL;
			aPayload->mAltitude = 10.0f;
			aPayload->PlayZombieReanim("anim_swim", REANIM_LOOP_FULL_LAST_FRAME, 0, 12.0f);
			aPayload->PickRandomSpeed();
		}
		else
		{
			aPayload->mAltitude = -40.0f * aPayload->mScaleZombie;
			aPayload->StartWalkAnim(0);
		}
		aPayload->PoolSplash(true);
	}

	if (theIntercepted)
	{
		const double aRatio = ActiveGameConfig::Number("zombie_mechanics.bungee.interceptedHealthRatio", 0.35, 0.01, 1.0);
		const auto aReduced = [aRatio](int theHealth) {
			return theHealth > 0 ? std::max(1, AttributeResolution::ApplyIndependentMultiplier(theHealth, aRatio)) : 0;
		};
		constexpr unsigned int aFlags = (1U << DAMAGE_EXACT_ARMOR_LOSS) | (1U << DAMAGE_DOESNT_CAUSE_FLASH);
		aPayload->mBodyHealth = aReduced(aPayload->mBodyHealth);
		if (aPayload->mHelmHealth > 0)
			aPayload->TakeHelmDamage(aPayload->mHelmHealth - aReduced(aPayload->mHelmHealth), aFlags);
		aPayload->mExtraHelmHealth = aReduced(aPayload->mExtraHelmHealth);
		if (aPayload->UsesLayeredArmor())
			aPayload->RefreshLayeredArmorTracks();
		if (aPayload->mShieldHealth > 0)
			aPayload->TakeShieldDamage(aPayload->mShieldHealth - aReduced(aPayload->mShieldHealth), aFlags);
		aPayload->mFlyingHealth = aReduced(aPayload->mFlyingHealth);
		aPayload->UpdateDamageStates(aFlags, false);
	}

	aPayload->StartZombieSound();
	aPayload->UpdateReanim();
	if (aPayload->mZombieType == ZOMBIE_ZAMBONI)
	{
		aPayload->mTargetCol = mTargetCol;
		const bool aHadPumpkin = mBoard->LivePumpkinAt(mTargetCol, mRow) != nullptr;
		aPayload->SquishAllInSquare(mTargetCol, mRow, ATTACKTYPE_DRIVE_OVER);
		// Ordinary ice starts at the right edge. Preserve existing ice there while
		// excluding untouched columns beyond this vehicle's landing tile.
		for (int aCol = mTargetCol + 1; aCol < MAX_GRID_SIZE_X; ++aCol)
			if (!mBoard->IsIceAt(aCol, mRow))
				mBoard->mMeltedIceColumns[mRow] |= 1 << aCol;
		aPayload->LayZamboniIce(mBoard->GridToPixelX(mTargetCol, mRow));
		if (!aHadPumpkin)
		{
			Plant* aPlant = mBoard->GetTopPlantAt(mTargetCol, mRow, TOPPLANT_ONLY_NORMAL_POSITION);
			if (aPlant && !aPlant->NotOnGround())
			{
				if (aPlant->mSeedType == SEED_SPIKEWEED)
					aPlant->SpikeweedPopVehicle(aPayload);
				else if (aPlant->mSeedType == SEED_SPIKEROCK)
					aPlant->SpikeRockPopVehicle(aPayload);
			}
		}
	}
}

void Zombie::PickRandomSpeed()
{
	if (mZombiePhase == ZombiePhase::PHASE_SNORKEL_WALKING_IN_POOL)
	{
		mVelX = 0.3f;
	}
	else if (mZombiePhase == ZombiePhase::PHASE_DIGGER_WALKING)
	{
		if (mApp->IsIZombieLevel())
		{
			mVelX = 0.23f;
		}
		else
		{
			mVelX = 0.12f;
		}
	}
	else if (mZombieType == ZombieType::ZOMBIE_IMP && mApp->IsIZombieLevel())
	{
		mVelX = 0.9f;
	}
	else if (mZombiePhase == ZombiePhase::PHASE_YETI_RUNNING)
	{
		mVelX = 0.8f;
	}
	else if (mZombieType == ZombieType::ZOMBIE_YETI)
	{
		mVelX = 0.4f;
	}
	else if (mZombieType == ZombieType::ZOMBIE_DANCER || mZombieType == ZombieType::ZOMBIE_BACKUP_DANCER ||
		mZombieType == ZombieType::ZOMBIE_POGO || mZombieType == ZombieType::ZOMBIE_FLAG)
	{
		mVelX = 0.45f;
	}
	else if (mZombiePhase == ZombiePhase::PHASE_DIGGER_TUNNELING || mZombiePhase == ZombiePhase::PHASE_POLEVAULTER_PRE_VAULT || mPoleRunTicks > 0 ||
		mZombieType == ZombieType::ZOMBIE_FOOTBALL || mZombieType == ZombieType::ZOMBIE_SNORKEL || mZombieType == ZombieType::ZOMBIE_JACK_IN_THE_BOX)
	{
		mVelX = RandRangeFloat(0.66f, 0.68f);
	}
	else if (mZombiePhase == ZombiePhase::PHASE_LADDER_CARRYING || mZombieType == ZombieType::ZOMBIE_SQUASH_HEAD)
	{
		mVelX = RandRangeFloat(0.79f, 0.81f);
	}
	else if ((mIsEnraged && mZombiePhase != PHASE_NEWSPAPER_MADDENING) ||
		mZombiePhase == PHASE_NEWSPAPER_MAD || mZombiePhase == ZombiePhase::PHASE_DOLPHIN_WALKING ||
		mZombiePhase == ZombiePhase::PHASE_DOLPHIN_WALKING_WITHOUT_DOLPHIN)
	{
		mVelX = RandRangeFloat(0.89f, 0.91f);
	}
	else
	{
		mVelX = RandRangeFloat(0.23f, 0.37f);
		if (mVelX < 0.3f)
		{
			mAnimTicksPerFrame = 12;
		}
		else
		{
			mAnimTicksPerFrame = 15;
		}
	}

	UpdateAnimSpeed();
}

void Zombie::BungeeStealTarget()
{
	PlayZombieReanim("anim_grab", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 24.0f);

	Plant* aPlant = mBoard->GetTopPlantAt(mTargetCol, mRow, PlantPriority::TOPPLANT_BUNGEE_ORDER);
	if (aPlant && !aPlant->NotOnGround() && !mBoard->IsGoldenSunflower(aPlant) && !mBoard->IsGoldenFlowerPot(aPlant))
	{
		PVZP_ASSERT(aPlant->mSeedType != SeedType::SEED_GRAVEBUSTER);

		if (aPlant->mSeedType != SeedType::SEED_COBCANNON && aPlant->mSeedType != SeedType::SEED_GRAVEBUSTER)
		{
			mTargetPlantID = (PlantID)mBoard->mPlants.DataArrayGetID(aPlant);
			aPlant->mOnBungeeState = PlantOnBungeeState::GETTING_GRABBED_BY_BUNGEE;
			mRenderOrder = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_PROJECTILE, mRow, 0);
		}
	}
}

void Zombie::BungeeLiftTarget()
{
	PlayZombieReanim("anim_raise", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 0, 36.0f);

	Plant* aPlant = mBoard->mPlants.DataArrayTryToGet(static_cast<unsigned int>(mTargetPlantID));
	if (aPlant == nullptr)
		return;

#ifdef DO_FIX_BUGS
	for (Zombie* aZombie : mBoard->mZombies)
	{
		if (aZombie->mDead)
			continue;
		if (aZombie->mZombieType == ZombieType::ZOMBIE_BUNGEE && aZombie != this && aZombie->mTargetPlantID == mTargetPlantID)
		{
			aZombie->mTargetPlantID = PlantID::PLANTID_NULL;  // fixes the IZ bungee sun-farming bug
		}
	}
#endif

	aPlant->mOnBungeeState = PlantOnBungeeState::RISING_WITH_BUNGEE;
	if (aPlant->mSeedType == SeedType::SEED_PUMPKINSHELL)
		mBoard->RefreshPumpkinAuraAt(aPlant->mPlantCol, aPlant->mRow);
	if (aPlant->mSeedType == SeedType::SEED_FLOWERPOT)
		mBoard->RemoveFlowerPotSupport(aPlant);
	if (aPlant->mSeedType == SeedType::SEED_PLANTERN)
		mBoard->RefreshPlanternAuras(aPlant->mPlantCol, aPlant->mRow);
	mApp->PlayFoley(FoleyType::FOLEY_FLOOP);

	Reanimation* aPlantReanim = mApp->ReanimationTryToGet(aPlant->mBodyReanimID);
	if (aPlantReanim)
	{
		aPlantReanim->mAnimRate = 0.1f;
	}

	if (aPlant->mSeedType == SeedType::SEED_CATTAIL && mBoard->IsPoolSquare(mTargetCol, mRow) &&
		!mBoard->GetTopPlantAt(mTargetCol, mRow, PlantPriority::TOPPLANT_ONLY_UNDER_PLANT) &&
		mBoard->GetTopPlantAt(mTargetCol, mRow, PlantPriority::TOPPLANT_ONLY_PUMPKIN))
	{
		mBoard->NewPlant(mTargetCol, mRow, SeedType::SEED_LILYPAD, SeedType::SEED_NONE);
	}

	if (mApp->IsIZombieLevel())
	{
		mBoard->mChallenge->IZombiePlantDropRemainingSun(aPlant);
	}
}

void Zombie::BungeeLanding()
{
	if (mZombiePhase == PHASE_BUNGEE_DIVING && mAltitude < 1500.0f && !mApp->IsFinalBossLevel())
	{
		mApp->PlayFoley(FOLEY_BUNGEE_SCREAM);
		mZombiePhase = PHASE_BUNGEE_DIVING_SCREAMING;
	}

	if (mAltitude > 40.0f || CheckBungeeUmbrella() || mAltitude > 0.0f)
		return;

	mAltitude = 0.0f;
	if (IsPayloadBungee())
	{
		mZombiePhase = PHASE_BUNGEE_AT_BOTTOM;
		mPhaseCounter = ActiveGameConfig::Int("zombie_mechanics.bungee.releaseDelayTicks", 100, 0, 1000);
		PlayZombieReanim("anim_idle", REANIM_LOOP, 5, 24.0f);
		mApp->ReanimationGet(mBodyReanimID)->mAnimTime = 0.5f;
		return;
	}

	Zombie* aZombie = mBoard->ZombieTryToGet(mRelatedZombieID);
	if (aZombie)  // carrying an airdropped zombie: release it
	{
		aZombie->mZombieHeight = ZombieHeight::HEIGHT_ZOMBIE_NORMAL;
		aZombie->StartWalkAnim(0);

		mRelatedZombieID = ZombieID::ZOMBIEID_NULL;
		mZombiePhase = ZombiePhase::PHASE_BUNGEE_RISING;
		PlayZombieReanim("anim_raise", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 0, 36.0f);
	}
	else  // otherwise start stealing the plant
	{
		mZombiePhase = ZombiePhase::PHASE_BUNGEE_AT_BOTTOM;
		mPhaseCounter = 300;
		PlayZombieReanim("anim_idle", ReanimLoopType::REANIM_LOOP, 5, 24.0f);
		mApp->ReanimationGet(mBodyReanimID)->mAnimTime = 0.5f;
	}
}

void Zombie::UpdateZombieBungee()
{
	if (IsDeadOrDying() || IsImmobilizied())
		return;

	const bool aPayloadBungee = IsPayloadBungee();
	if (aPayloadBungee && HasPendingBungeePayload())
	{
		if (mTargetCol < 1)
			PickBungeeZombieTarget(-1);
		if (mTargetCol < 1)
		{
			DieNoLoot();
			return;
		}
		CreateBungeePayload();
	}

	if (mZombiePhase == ZombiePhase::PHASE_BUNGEE_DIVING || mZombiePhase == ZombiePhase::PHASE_BUNGEE_DIVING_SCREAMING)
	{
		float aOldAltitude = mAltitude;
		mAltitude -= 8.0f;
		if (mAltitude <= BUNGEE_ZOMBIE_HEIGHT - 404.0f && aOldAltitude > BUNGEE_ZOMBIE_HEIGHT - 404.0f &&
			(aPayloadBungee || mRelatedZombieID == ZombieID::ZOMBIEID_NULL))
		{
			mApp->PlayFoley(FoleyType::FOLEY_GRASSSTEP);  // sound of the target marker hitting the ground
		}

		BungeeLanding();
	}
	else if (aPayloadBungee && (mZombiePhase == PHASE_BUNGEE_AT_BOTTOM || mZombiePhase == PHASE_BUNGEE_GRABBING))
	{
		if (mPhaseCounter <= 0)
		{
			ReleaseBungeePayload(false);
			mZombiePhase = PHASE_BUNGEE_RISING;
			PlayZombieReanim("anim_raise", REANIM_PLAY_ONCE_AND_HOLD, 0, 36.0f);
		}
	}
	else if (!aPayloadBungee && mZombiePhase == ZombiePhase::PHASE_BUNGEE_AT_BOTTOM)
	{
		if (mPhaseCounter <= 0)
		{
			BungeeStealTarget();
			mZombiePhase = ZombiePhase::PHASE_BUNGEE_GRABBING;
		}
	}
	else if (!aPayloadBungee && mZombiePhase == ZombiePhase::PHASE_BUNGEE_GRABBING)
	{
		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		if (aBodyReanim->mLoopCount > 0)
		{
			BungeeLiftTarget();
			mZombiePhase = ZombiePhase::PHASE_BUNGEE_RISING;
		}
	}
	else if (mZombiePhase == ZombiePhase::PHASE_BUNGEE_HIT_OUCHY)
	{
		if (mPhaseCounter <= 0)
		{
			DieWithLoot();
		}
	}
	else if (mZombiePhase == ZombiePhase::PHASE_BUNGEE_RISING)
	{
		mAltitude += 8.0f;
		if (mAltitude >= 600.0f)
		{
			DieNoLoot();
		}
	}
	else if (mZombiePhase == ZombiePhase::PHASE_BUNGEE_CUTSCENE)
	{
		mAltitude = PvzpAnimateCurve(200, 0, mPhaseCounter, 40, 0, PvzpCurves::CURVE_SIN_WAVE);
		if (mPhaseCounter <= 0)
		{
			mPhaseCounter = 200;
		}
	}

	mX = static_cast<int>(mPosX);
	mY = static_cast<int>(mPosY);
}

void Zombie::PogoBreak(unsigned int theDamageFlags)
{
	if (!mHasObject)
		return;

	if (!TestBit(theDamageFlags, static_cast<int>(DamageFlags::DAMAGE_DOESNT_LEAVE_BODY)))
	{
		//ZombieDrawPosition aDrawPos;
		//GetDrawPos(aDrawPos);

		float aPosX, aPosY;
		GetTrackPosition("Zombie_pogo_stick", aPosX, aPosY);
		PvzpParticleSystem* aParticle = mApp->AddPvzpParticle(aPosX, aPosY + 30.0f, mRenderOrder + 1, ParticleEffect::PARTICLE_ZOMBIE_POGO);
		OverrideParticleScale(aParticle);
	}

	PVZP_ASSERT(mZombiePhase != ZombiePhase::PHASE_ZOMBIE_DYING && mZombiePhase != ZombiePhase::PHASE_ZOMBIE_BURNED && !mDead);

	mZombieHeight = ZombieHeight::HEIGHT_FALLING;
	mZombiePhase = ZombiePhase::PHASE_ZOMBIE_NORMAL;
	StartWalkAnim(0);
	mZombieRect = Rect(36, 17, 42, 115);
	mZombieAttackRect = Rect(20, 17, 50, 115);
	mShieldHealth = 0;
	mShieldType = ShieldType::SHIELDTYPE_NONE;
	mHasObject = false;
}

bool Zombie::IsBouncingPogo()
{
	return mZombiePhase >= ZombiePhase::PHASE_POGO_BOUNCING && mZombiePhase <= ZombiePhase::PHASE_POGO_FORWARD_BOUNCE_7;
}

float Zombie::PogoBouncePeakHeight() const
{
	if (mZombiePhase >= ZombiePhase::PHASE_POGO_HIGH_BOUNCE_1 && mZombiePhase <= ZombiePhase::PHASE_POGO_HIGH_BOUNCE_6)
		return 50.0f + 20.0f * (mZombiePhase - ZombiePhase::PHASE_POGO_HIGH_BOUNCE_1);
	if (mZombiePhase == ZombiePhase::PHASE_POGO_FORWARD_BOUNCE_2)
		return 90.0f;
	if (mZombiePhase == ZombiePhase::PHASE_POGO_FORWARD_BOUNCE_7)
		return 170.0f;
	return 40.0f;
}

bool Zombie::IsPogoAboveProjectile()
{
	if (!IsBouncingPogo())
		return false;
	const float aHeight = mAltitude - (mOnHighGround ? HIGH_GROUND_HEIGHT : 0.0f) - 9.0f;
	const int aThreshold = ActiveGameConfig::Int("zombie_mechanics.pogo_projectile_evade_height_percent", 68, 1, 100);
	return aHeight >= PogoBouncePeakHeight() * aThreshold / 100.0f;
}

void Zombie::UpdateZombiePogo()
{
	if (IsDeadOrDying() || IsImmobilizied() || !IsBouncingPogo() || mZombieHeight == ZombieHeight::HEIGHT_IN_TO_CHIMNEY)
		return;

	const float aHeight = PogoBouncePeakHeight();
	mAltitude = PvzpAnimateCurveFloat(POGO_BOUNCE_TIME, 0, mPhaseCounter, 9.0f, aHeight + 9.0f, PvzpCurves::CURVE_BOUNCE_SLOW_MIDDLE);
	mFrame = std::clamp(static_cast<int>(3 - mAltitude / 3), 0, 3);

	if (mPhaseCounter == 7)
	{
		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		aBodyReanim->mAnimTime = 0.0f;
		aBodyReanim->mLoopType = ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD;
	}
	if (IsOnBoard() && mPhaseCounter == 5)
	{
		mApp->PlayFoley(FoleyType::FOLEY_POGO_ZOMBIE);
	}

	if (mZombieHeight == ZombieHeight::HEIGHT_UP_TO_HIGH_GROUND)
	{
		mAltitude += HIGH_GROUND_HEIGHT;
		mZombieHeight = ZombieHeight::HEIGHT_ZOMBIE_NORMAL;
	}
	else if (mZombieHeight == ZombieHeight::HEIGHT_DOWN_OFF_HIGH_GROUND)
	{
		mOnHighGround = false;
		mZombieHeight = ZombieHeight::HEIGHT_ZOMBIE_NORMAL;
	}
	else if (mOnHighGround)
	{
		mAltitude += HIGH_GROUND_HEIGHT;
	}

	if (mZombiePhase == ZombiePhase::PHASE_POGO_FORWARD_BOUNCE_2 && mPhaseCounter == 70)
	{
		Plant* aPlant = FindPlantTarget(ZombieAttackType::ATTACKTYPE_VAULT);
		if (aPlant && aPlant->mSeedType == SeedType::SEED_TALLNUT)
		{
			mApp->PlayFoley(FoleyType::FOLEY_BONK);
			mApp->AddPvzpParticle(aPlant->mX + 60, aPlant->mY - 20, mRenderOrder + 1, ParticleEffect::PARTICLE_TALL_NUT_BLOCK);

			mShieldType = ShieldType::SHIELDTYPE_NONE;
			PogoBreak(0U);
			if (!IsBouncingPogo())
				OnTallnutIntercept(aPlant);
			return;
		}
	}

	if (mPhaseCounter != 0)
		return;

	Plant* aPlant = nullptr;
	if (IsOnBoard())
	{
		aPlant = FindPlantTarget(ZombieAttackType::ATTACKTYPE_VAULT);
	}
	if (aPlant == nullptr)
	{
		mZombiePhase = ZombiePhase::PHASE_POGO_BOUNCING;

		PickRandomSpeed();
		mPhaseCounter = POGO_BOUNCE_TIME;
		return;
	}

	if (mZombiePhase == ZombiePhase::PHASE_POGO_HIGH_BOUNCE_1)
	{
		mZombiePhase = ZombiePhase::PHASE_POGO_FORWARD_BOUNCE_2;
		mVelX = (mX - aPlant->mX + 60) / static_cast<float>(POGO_BOUNCE_TIME);
		mPhaseCounter = POGO_BOUNCE_TIME;
	}
	else
	{
		mZombiePhase = ZombiePhase::PHASE_POGO_HIGH_BOUNCE_1;
		mVelX = 0.0f;
		mPhaseCounter = POGO_BOUNCE_TIME;
	}
}

void Zombie::ZombieCatapultFire(Plant* thePlant, Zombie* theZombie)
{
	if (!thePlant && !theZombie)
		return;
	const float aOriginX = mPosX + (mMindControlled ? 37.0f : 113.0f);
	const float aOriginY = mPosY - 44.0f;
	const Rect aTarget = thePlant ? thePlant->GetPlantRect() : theZombie->GetZombieRect();

	mApp->PlayFoley(FoleyType::FOLEY_BASKETBALL);

	Projectile* aProjectile = mBoard->AddProjectile(aOriginX, aOriginY, mRenderOrder, mRow, ProjectileType::PROJECTILE_BASKETBALL);
	if (!aProjectile)
		return;
	if (thePlant)
		aProjectile->mBasketballPlantTarget = static_cast<PlantID>(mBoard->mPlants.DataArrayGetID(thePlant));
	else
		aProjectile->mTargetZombieID = mBoard->ZombieGetID(theZombie);
	aProjectile->mMotionType = ProjectileMotion::MOTION_LOBBED;
	constexpr float aFlightTicks = Projectile::BasketballFlightTicks;
	const float aTargetX = theZombie ? theZombie->ZombieTargetLeadX(aFlightTicks) : aTarget.mX + aTarget.mWidth * 0.5f;
	aProjectile->mVelX = (aTargetX - aOriginX) / aFlightTicks;
	aProjectile->mSourceSeat = mMindControlled ? mCharmOwnerSeat : -1;
	aProjectile->mVelY = 0.0f;
	aProjectile->mAccZ = 0.115f;
	const float aGravity = mApp->mGameMode == GAMEMODE_CHALLENGE_HIGH_GRAVITY ? 2.0f * aProjectile->mAccZ : aProjectile->mAccZ;
	aProjectile->mVelZ = (aTarget.mY + aTarget.mHeight * 0.5f - aOriginY) / aFlightTicks - aGravity * (aFlightTicks + 1.0f) * 0.5f;
}

Plant* Zombie::FindCatapultTarget()
{
	if (mMindControlled)
		return nullptr;
	Plant* aTarget = nullptr;
	for (int aCol = 0; aCol < MAX_GRID_SIZE_X; ++aCol)
	{
		Plant* aPlant = mBoard->LivePumpkinAt(aCol, mRow);
		if (!aPlant)
			aPlant = mBoard->GetTopPlantAt(aCol, mRow, TOPPLANT_CATAPULT_ORDER);
		if (aPlant && !aPlant->NotOnGround() && aPlant->mPlantHealth > 0 &&
			aPlant->mSeedType != SEED_FLOWERPOT && aPlant->mSeedType != SEED_LILYPAD &&
			(!aTarget || aPlant->mPlantHealth < aTarget->mPlantHealth))
			aTarget = aPlant;
	}
	return aTarget;
}

Zombie* Zombie::FindCatapultZombieTarget()
{
	if (!mMindControlled)
		return nullptr;
	Zombie* aTarget = nullptr;
	for (Zombie* aZombie : mBoard->mZombies)
	{
		if (aZombie->mRow == mRow && !aZombie->mMindControlled && aZombie->mPosX >= mPosX &&
			aZombie->EffectedByDamage((1U << DAMAGES_GROUND) | (1U << DAMAGES_OFF_GROUND)) &&
			(!aTarget || aZombie->mBodyHealth < aTarget->mBodyHealth ||
				(aZombie->mBodyHealth == aTarget->mBodyHealth && aZombie->mPosX > aTarget->mPosX)))
			aTarget = aZombie;
	}
	return aTarget;
}

void Zombie::UpdateZombieCatapult()
{
	if (mZombiePhase == ZombiePhase::PHASE_ZOMBIE_NORMAL)
	{
		if (mSummonCounter > 0 && (mMindControlled ? FindCatapultZombieTarget() != nullptr :
			mPosX <= 650 && FindCatapultTarget() != nullptr))
		{
			mZombiePhase = ZombiePhase::PHASE_CATAPULT_LAUNCHING;
			mPhaseCounter = (mBoard && mBoard->HasRandomProjectilesMutator()) ? 200 : 300;
			PlayZombieReanim("anim_shoot", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 0, 24.0f);
		}
	}
	else if (mZombiePhase == ZombiePhase::PHASE_CATAPULT_LAUNCHING)
	{
		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		if (aBodyReanim->ShouldTriggerTimedEvent(0.545f))
		{
			ZombieCatapultFire(FindCatapultTarget(), FindCatapultZombieTarget());
		}
		if (aBodyReanim->mLoopCount > 0)
		{
			mSummonCounter--;
			if (mSummonCounter == 4)
			{
				ReanimShowTrack("Zombie_catapult_basketball", RENDER_GROUP_HIDDEN);
			}
			else if (mSummonCounter == 3)
			{
				ReanimShowTrack("Zombie_catapult_basketball2", RENDER_GROUP_HIDDEN);
			}
			else if (mSummonCounter == 2)
			{
				ReanimShowTrack("Zombie_catapult_basketball3", RENDER_GROUP_HIDDEN);
			}
			else if (mSummonCounter == 1)
			{
				ReanimShowTrack("Zombie_catapult_basketball4", RENDER_GROUP_HIDDEN);
			}

			if (mSummonCounter == 0)
			{
				PlayZombieReanim("anim_walk", ReanimLoopType::REANIM_LOOP, 20, 6.0f);
				mZombiePhase = ZombiePhase::PHASE_ZOMBIE_NORMAL;
			}
			else
			{
				PlayZombieReanim("anim_idle", ReanimLoopType::REANIM_LOOP, 20, 12.0f);
				mZombiePhase = ZombiePhase::PHASE_CATAPULT_RELOADING;
			}
		}
	}
	else if (mZombiePhase == ZombiePhase::PHASE_CATAPULT_RELOADING && mPhaseCounter == 0)
	{
		if (FindCatapultTarget() || FindCatapultZombieTarget())
		{
			mZombiePhase = ZombiePhase::PHASE_CATAPULT_LAUNCHING;
			mPhaseCounter = (mBoard && mBoard->HasRandomProjectilesMutator()) ? 200 : 300;
			PlayZombieReanim("anim_shoot", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 24.0f);
		}
		else
		{
			PlayZombieReanim("anim_walk", ReanimLoopType::REANIM_LOOP, 20, 6.0f);
			mZombiePhase = ZombiePhase::PHASE_ZOMBIE_NORMAL;
		}
	}
}

void Zombie::LandFlyer(unsigned int theDamageFlags)
{
	if (!TestBit(theDamageFlags, static_cast<int>(DamageFlags::DAMAGE_DOESNT_LEAVE_BODY)) && mZombiePhase == ZombiePhase::PHASE_BALLOON_FLYING)
	{
		StopEating();
		mApp->PlaySample(SOUND_BALLOON_POP);
		mZombiePhase = ZombiePhase::PHASE_BALLOON_POPPING;
		PlayZombieReanim("anim_pop", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 24.0f);
	}

	if (mBoard->mPlantRow[mRow] == PlantRowType::PLANTROW_POOL)
	{
		DieWithLoot();
	}
	else
	{
		mZombieHeight = ZombieHeight::HEIGHT_FALLING;
	}
}

void Zombie::UpdateZombieFlyer()
{
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_HIGH_GRAVITY && mPosX < 720.0f)
	{
		mAltitude -= 0.1f;
		if (mAltitude < -35.0f)
		{
			LandFlyer(0U);
		}
	}

	if (mZombiePhase == ZombiePhase::PHASE_BALLOON_POPPING)
	{
		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		if (aBodyReanim->mLoopCount > 0)
		{
			mZombiePhase = ZombiePhase::PHASE_BALLOON_WALKING;
			StartWalkAnim(0);
		}
	}

	if (mApp->IsIZombieLevel() && mZombiePhase == ZombiePhase::PHASE_BALLOON_FLYING && mBoard->mChallenge->IZombieGetBrainTarget(this))
	{
		LandFlyer(0U);
	}
}

namespace
{
struct NewspaperLungeTiming
{
	const int windup = ActiveGameConfig::Int("zombie_mechanics.newspaper_lunge_windup_ticks", 8, 1, 100);
	const int air = ActiveGameConfig::Int("zombie_mechanics.newspaper_lunge_air_ticks", 22, 1, 200);
	const int landing = ActiveGameConfig::Int("zombie_mechanics.newspaper_lunge_landing_ticks", 8, 1, 100);
	int Duration() const { return windup + air + landing; }
};

float NewspaperLungeDistance(float theAirProgress, float theLandingProgress)
{
	const float aRemaining = 1.0f - theAirProgress;
	const float aSlideRemaining = 1.0f - theLandingProgress;
	return 0.95f * (1.0f - aRemaining * aRemaining) + 0.05f * (1.0f - aSlideRemaining * aSlideRemaining);
}

double NewspaperBiteSpeedBonus(int theStacks)
{
	return theStacks * (ActiveGameConfig::Int("zombie_mechanics.newspaper_bite_speed_per_stack_percent", 5, 0, 100) / 100.0);
}

double NewspaperBitesPerTick(Zombie& theZombie)
{
	int anInterval = TICKS_BETWEEN_EATS;
	if (theZombie.mChilledCounter > 0)
		anInterval = theZombie.HasEnemyHex(EnemyHex::UnyieldingMarch) ? anInterval * 4 / 3 : anInterval * 2;
	const double aRageRate = static_cast<double>(FAST_EAT_RATE_NUMERATOR) / FAST_EAT_RATE_DENOMINATOR;
	const double aBaseRate = aRageRate * (theZombie.mBoard->HasRandomProjectilesMutator() ? aRageRate : 1.0);
	const double anOtherBonus = theZombie.GiantTossImpSpeedBonus() + theZombie.RelayWaveSpeedBonus() + (theZombie.EnemyHexFrenzy() ? 0.35 : 0.0);
	const double aCappedBonus = std::min(anOtherBonus, 3.0 / aBaseRate - 1.0);
	const double aRate = AttributeResolution::ResolveAdditiveValueDouble(aBaseRate, 0.0,
		aCappedBonus + NewspaperBiteSpeedBonus(theZombie.mNewspaperBiteStacks));
	return std::min(1.0, aRate / anInterval);
}
}

void Zombie::UpdateZombieNewspaper()
{
	if (mZombiePhase != PHASE_NEWSPAPER_MADDENING)
		return;

	const NewspaperLungeTiming aTiming;
	const int anElapsed = aTiming.Duration() - mPhaseCounter;
	const auto AirProgress = [&](int theElapsed) { return std::clamp((theElapsed - aTiming.windup) / static_cast<float>(aTiming.air), 0.0f, 1.0f); };
	const auto LandingProgress = [&](int theElapsed) { return std::clamp((theElapsed - aTiming.windup - aTiming.air) / static_cast<float>(aTiming.landing), 0.0f, 1.0f); };
	const float anAirProgress = AirProgress(anElapsed);
	const float aLandingProgress = LandingProgress(anElapsed);
	Reanimation* aBody = mApp->ReanimationTryToGet(mBodyReanimID);
	bool aHit = false;
	// Older saves can resume the original gasp with a zero phase counter.
	const bool aLunging = aBody && aBody->IsNewspaperLungePose();
	if (aLunging && anElapsed >= aTiming.windup && mHasHead)
	{
		const float aDistance = static_cast<float>(ActiveGameConfig::Int("zombie_mechanics.newspaper_lunge_distance_pixels", 80, 1, 240));
		const float aProgress = NewspaperLungeDistance(anAirProgress, aLandingProgress);
		const float aPrevious = NewspaperLungeDistance(AirProgress(anElapsed - 1), LandingProgress(anElapsed - 1));
		float aRemaining = aDistance * (aProgress - aPrevious);
		const float aDirection = IsWalkingBackwards() ? 1.0f : -1.0f;
		// Sweep in pixel increments to preserve bite overlap even with a very short configured lunge.
		for (;;)
		{
			Plant* aPlant = mMindControlled ? nullptr : FindPlantTarget(ATTACKTYPE_CHEW);
			aHit = FindZombieTarget() || aPlant;
			if (aHit || aRemaining <= 0.0f)
				break;
			const float aStep = std::min(aRemaining, 1.0f);
			mPosX += aDirection * aStep;
			mX = static_cast<int>(mPosX);
			aRemaining -= aStep;
		}
	}

	if (!aLunging || aHit || mPhaseCounter <= 0 || !mHasHead)
	{
		mZombiePhase = PHASE_NEWSPAPER_MAD;
		mPhaseCounter = 0;
		if (aBody)
			aBody->SetImageOverride("anim_head1", IMAGE_REANIM_ZOMBIE_PAPER_MADHEAD);
		if (aHit)
			StartEating();
		else
			StartWalkAnim(6);
		return;
	}

	// Three equal phase ranges identify the three poses in the existing Reanim snapshot.
	const float aWindupProgress = std::clamp(anElapsed / static_cast<float>(aTiming.windup), 0.0f, 1.0f);
	aBody->mAnimTime = (aWindupProgress + anAirProgress + aLandingProgress) / 3.0f;
}

void Zombie::UpdateZombiePolevaulter()
{
	if (mZombiePhase == PHASE_POLEVAULTER_POST_VAULT && mPoleRunTicks > 0)
	{
		Plant* aPlant = mMindControlled ? nullptr : FindPlantTarget(ATTACKTYPE_CHEW);
		Zombie* aZombie = mMindControlled ? FindZombieTarget() : nullptr;
		if (aPlant || aZombie)
		{
			mPoleRunTicks = 0;
			PickRandomSpeed();
			if (!mYuckyFace)
				StartEating();
		}
		return;
	}
	if (mZombiePhase == ZombiePhase::PHASE_POLEVAULTER_PRE_VAULT && mHasHead && mZombieHeight == ZombieHeight::HEIGHT_ZOMBIE_NORMAL)
	{
		Plant* aPlant = mMindControlled ? nullptr : FindPlantTarget(ATTACKTYPE_VAULT);
		Zombie* aZombie = mMindControlled ? FindZombieTarget() : nullptr;
		if (aPlant || aZombie)
		{
			if (aPlant && mBoard->GetLadderAt(aPlant->mPlantCol, aPlant->mRow))
			{
				float aPlantX = mBoard->GridToPixelX(aPlant->mPlantCol, aPlant->mRow) + 40;
				if (aPlantX > mPosX && mZombieHeight == ZombieHeight::HEIGHT_ZOMBIE_NORMAL && mUseLadderCol != aPlant->mPlantCol)
				{
					mZombieHeight = ZombieHeight::HEIGHT_UP_LADDER;
					mUseLadderCol = aPlant->mPlantCol;
				}
				return;
			}

			mZombiePhase = ZombiePhase::PHASE_POLEVAULTER_IN_VAULT;
			PlayZombieReanim("anim_jump", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 24.0f);

			Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
			float aAnimDuration = aBodyReanim->mFrameCount / aBodyReanim->mAnimRate * 100.0f;
			int aJumpDistance = aPlant ? mX - aPlant->mX - 80 : aZombie->mX - mX - 80;
			if (mApp->IsWallnutBowlingLevel())
			{
				aJumpDistance = 0;
			}
			mVelX = aJumpDistance / aAnimDuration;
			mHasObject = false;
		}

		if (mApp->IsIZombieLevel() && mBoard->mChallenge->IZombieGetBrainTarget(this))
		{
			mZombiePhase = ZombiePhase::PHASE_POLEVAULTER_POST_VAULT;
			StartWalkAnim(0);
		}
	}
	else if (mZombiePhase == ZombiePhase::PHASE_POLEVAULTER_IN_VAULT)
	{
		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);

		bool aJumpEnds = false;
		Plant* aBlocker = nullptr;
		if (!mMindControlled && aBodyReanim->mAnimTime > 0.6f && aBodyReanim->mAnimTime <= 0.7f)
		{
			Plant* aPlant = FindPlantTarget(ZombieAttackType::ATTACKTYPE_VAULT);
			if (aPlant && aPlant->mSeedType == SEED_PUMPKINSHELL)
				aPlant = mBoard->GetTopPlantAt(aPlant->mPlantCol, mRow, TOPPLANT_ONLY_NORMAL_POSITION);
			if (aPlant && aPlant->mSeedType == SeedType::SEED_TALLNUT)
			{
				mApp->PlayFoley(FoleyType::FOLEY_BONK);
				aJumpEnds = true;
				aBlocker = aPlant;
				mApp->AddPvzpParticle(aPlant->mX + 60, aPlant->mY - 20, mRenderOrder + 1, ParticleEffect::PARTICLE_TALL_NUT_BLOCK);

				mZombieHeight = ZombieHeight::HEIGHT_FALLING;
				mPosX = aPlant->mX;
				mPosY -= 30.0f;

				int aDamage = ActiveGameConfig::Int("zombie_mechanics.pole_break_damage", 800, 0, 60000);
				if (Plant* aPumpkin = mBoard->LivePumpkinAt(aPlant->mPlantCol, mRow))
				{
					while (aDamage > 0 && aPumpkin->mArmorHealth > 0)
					{
						const int aAbsorbed = aPumpkin->TakeDamage(aDamage, this);
						if (aAbsorbed <= 0)
							break;
						aDamage -= aAbsorbed;
					}
					aDamage -= aPumpkin->TakeDamage(aDamage, this);
					if (aPumpkin->mPlantHealth <= 0)
						aPumpkin->Die();
					else
						aDamage = 0;
				}
				if (aDamage > 0 && aPlant->mArmorHealth > 0)
				{
					const int aArmorHit = std::min(aDamage, aPlant->mArmorHealth);
					aPlant->TakeDamage(aArmorHit, this);
					aDamage -= aArmorHit;
				}
				if (aDamage > 0 && !aPlant->mDead)
					aPlant->TakeDamage(aDamage, this);
				if (aPlant->mPlantHealth <= 0)
					aPlant->Die();
			}
		}

		if (!aJumpEnds && aBodyReanim->mLoopCount > 0)
		{
			aJumpEnds = true;
			mPosX += IsWalkingBackwards() ? 150.0f : -150.0f;
			mPoleRunTicks = ActiveGameConfig::Int("zombie_mechanics.pole_run_ticks", 180, 0, 6000);
		}
		if (aBodyReanim->ShouldTriggerTimedEvent(0.2f))
		{
			mApp->PlayFoley(FoleyType::FOLEY_GRASSSTEP);
		}
		if (aBodyReanim->ShouldTriggerTimedEvent(0.4f))
		{
			mApp->PlayFoley(FoleyType::FOLEY_POLEVAULT);
		}

		if (aJumpEnds)
		{
			mX = static_cast<int>(mPosX);
			mZombiePhase = ZombiePhase::PHASE_POLEVAULTER_POST_VAULT;
			mZombieAttackRect = Rect(50, 0, 20, 115);

			StartWalkAnim(0);
			if (aBlocker && !aBlocker->mDead)
				OnTallnutIntercept(aBlocker);
		}
		else
		{
			float aOldPosX = mPosX;
			mPosX += (IsWalkingBackwards() ? 150.0f : -150.0f) * aBodyReanim->mAnimTime;
			mPosY = GetPosYBasedOnRow(mRow);
			mPosX = aOldPosX;
		}
	}
}

bool Zombie::IsTanglekelpTarget()
{
	for (Plant* aPlant : mBoard->mPlants)
	{
		if (aPlant->mDead)
			continue;
		if (aPlant->mSeedType == SeedType::SEED_TANGLEKELP &&
			(aPlant->mTargetZombieID == mBoard->ZombieGetID(this) || aPlant->mKelpSecondTargetID == mBoard->ZombieGetID(this)))
		{
			return true;
		}
	}

	return false;
}

int Zombie::WaterwayColumn(float theAhead)
{
	return mBoard->WaterwayColumn(mPosX + 60.0f + (IsWalkingBackwards() ? theAhead : -theAhead));
}

ZombiePhase Zombie::WaterwaySwimmingPhase() const
{
	if (mZombieType == ZOMBIE_DOLPHIN_RIDER)
		return mHasObject ? PHASE_DOLPHIN_RIDING : PHASE_DOLPHIN_WALKING_IN_POOL;
	if (mZombieType == ZOMBIE_SNORKEL)
		return PHASE_SNORKEL_WALKING_IN_POOL;
	return PHASE_ZOMBIE_NORMAL;
}

bool Zombie::TryWaterwayTurn()
{
	const int aCol = WaterwayColumn();
	if (!mInPool || !mBoard->IsPoolSquare(aCol, mRow) || mIsEating || IsTangleKelpTarget() ||
		mBoard->IsPoolSquare(WaterwayColumn(LAWN_TILE_WIDTH * 0.5f), mRow))
		return false;
	const auto aFlow = mBoard->mWaterways.flow[mRow][aCol];
	if (aFlow != Board::WaterFlowDir::UP && aFlow != Board::WaterFlowDir::DOWN)
		return false;
	const int aTargetRow = mRow + (aFlow == Board::WaterFlowDir::UP ? -1 : 1);
	if (aTargetRow < 0 || aTargetRow >= WaterwayTracks::RowCount)
		return false;
	mTargetRow = aTargetRow;
	mZombiePhase = PHASE_DOLPHIN_TURNING;
	return true;
}

void Zombie::UpdateWaterwayTurn()
{
	if (mTargetRow < 0 || mTargetRow >= WaterwayTracks::RowCount)
	{
		mTargetRow = -1;
		mZombiePhase = WaterwaySwimmingPhase();
		mPosY = GetPosYBasedOnRow(mRow);
		SetWaterwayPool(mBoard->IsPoolSquare(WaterwayColumn(), mRow), false);
		return;
	}
	const float aTargetY = GetPosYBasedOnRow(mTargetRow);
	const float aDistance = aTargetY - mPosY;
	const float aMoveRatio = IsMovingAtChilledSpeed() ? EnemyHexSlow(CHILLED_SPEED_FACTOR) : 1.0f;
	const float aStep = 1.5f * aMoveRatio * GroundSlowMultiplier(aMoveRatio);
	mPosY += std::clamp(aDistance, -aStep, aStep);
	if (mRow != mTargetRow && std::abs(aTargetY - mPosY) <= std::abs(aTargetY - GetPosYBasedOnRow(mRow)) * 0.5f)
	{
		mRow = mTargetRow;
		mRenderOrder = Board::MakeRenderOrder(RENDER_LAYER_ZOMBIE, mRow, 4);
	}
	if (std::abs(aDistance) <= aStep)
	{
		mPosY = aTargetY;
		mTargetRow = -1;
		mZombiePhase = WaterwaySwimmingPhase();
	}
}

void Zombie::SyncSpawnedPoolState(bool thePlaySplash)
{
	mX = static_cast<int>(mPosX);
	mY = static_cast<int>(mPosY);
	mInPool = false;
	if (!mBoard || IsFlying() || !ZombieTypeCanGoInPool(mZombieType))
		return;

	const auto water = [this](int x) { return mBoard->IsPoolSquare(mBoard->WaterwayColumn(x), mRow); };
	const bool rider = mZombieType == ZOMBIE_DOLPHIN_RIDER;
	if (rider)
		mHasObject = true;
	// Sample inside the right bank even at the snorkeler's inclusive x=720.
	const bool wet = mBoard->mHasWaterwayMap ? mBoard->IsPoolSquare(WaterwayColumn(), mRow) :
		rider ? mX > 10 && mX <= 680 && water(mX + 39) :
		mZombieType == ZOMBIE_SNORKEL ? mX > 25 && mX <= 720 && water(mX + 39) :
		mX < 680 && water(mX + 45) && water(mX + 75);
	// A dry ordinary bank uses the original walk/jump animation until entry.
	if (wet || mBoard->mHasWaterwayMap)
	{
		mZombieHeight = HEIGHT_ZOMBIE_NORMAL;
		mAltitude = 0.0f;
		SetWaterwayPool(wet, wet && thePlaySplash);
	}
}

void Zombie::SetWaterwayPool(bool theInPool, bool theSplash)
{
	const bool aChanged = mInPool != theInPool;
	mInPool = theInPool;
	if (aChanged && theSplash)
	{
		mX = static_cast<int>(mPosX);
		PoolSplash(theInPool);
	}
	if (mZombieType == ZOMBIE_SNORKEL)
		ReanimShowPrefix("Zombie_snorkle_whitewater", theInPool ? RENDER_GROUP_NORMAL : RENDER_GROUP_HIDDEN);
	else if (mZombieType != ZOMBIE_DOLPHIN_RIDER && ZombieTypeCanGoInPool(mZombieType))
	{
		// Refresh only the water layers. Reinitializing all layers hides equipped armor.
		ReanimShowPrefix("Zombie_duckytube", theInPool ? RENDER_GROUP_NORMAL : RENDER_GROUP_HIDDEN);
		ReanimShowPrefix("Zombie_whitewater", theInPool ? RENDER_GROUP_NORMAL : RENDER_GROUP_HIDDEN);
		if (theInPool)
		{
			ReanimIgnoreClipRect("Zombie_duckytube", true);
			ReanimIgnoreClipRect("Zombie_outerarm_hand", true);
			ReanimIgnoreClipRect("Zombie_innerarm3", true);
			if (auto* body = mApp->ReanimationTryToGet(mBodyReanimID))
			{
				for (const char* track : {"Zombie_whitewater", "Zombie_whitewater2"})
					if (body->TrackExists(track))
						SetupWaterTrack(track);
			}
		}
	}
	if (theInPool && UsesLayeredArmor() && mShieldHealth > 0)
		DetachShield();
	if (mZombieType == ZOMBIE_DOLPHIN_RIDER)
	{
		mZombiePhase = theInPool ? WaterwaySwimmingPhase() :
			mHasObject ? PHASE_DOLPHIN_WALKING : PHASE_DOLPHIN_WALKING_WITHOUT_DOLPHIN;
		mZombieAttackRect = mZombiePhase == PHASE_DOLPHIN_RIDING ? Rect(-29, 0, 70, 115) : Rect(30, 0, 30, 115);
	}
	else if (mZombieType == ZOMBIE_SNORKEL)
	{
		mZombiePhase = theInPool ? PHASE_SNORKEL_WALKING_IN_POOL : PHASE_SNORKEL_WALKING;
	}
	if (mZombiePhase == PHASE_DOLPHIN_RIDING)
	{
		PlayZombieReanim("anim_ride", REANIM_LOOP_FULL_LAST_FRAME, 0, 12.0f);
		PickRandomSpeed();
	}
	else if (mZombiePhase == PHASE_SNORKEL_WALKING_IN_POOL && !mIsEating)
	{
		PickRandomSpeed();
		PlayZombieReanim("anim_swim", REANIM_LOOP_FULL_LAST_FRAME, 0, 12.0f);
	}
	else if (!mIsEating)
	{
		StartWalkAnim(0);
	}
	if (mZombieType != ZOMBIE_DOLPHIN_RIDER && mZombieType != ZOMBIE_SNORKEL)
		mAltitude = theInPool ? -40.0f * mScaleZombie : 0.0f;
}

void Zombie::RefreshWaterwayAfterDisplacement()
{
	if (!mBoard || !mBoard->mHasWaterwayMap || IsFlying() || IsDeadOrDying())
		return;
	const bool aPool = mBoard->IsPoolSquare(WaterwayColumn(), mRow);
	const bool aTurning = mZombiePhase == PHASE_DOLPHIN_TURNING;
	if (aTurning || (mZombiePhase == PHASE_DOLPHIN_WALKING && !mHasObject) ||
		mZombiePhase == PHASE_DOLPHIN_INTO_POOL || mZombiePhase == PHASE_DOLPHIN_IN_JUMP ||
		mZombiePhase == PHASE_SNORKEL_INTO_POOL || ((aPool || mInPool) && ZombieTypeCanGoInPool(mZombieType)))
	{
		if (mZombiePhase == PHASE_DOLPHIN_IN_JUMP)
		{
			mHasObject = false;
			mTargetCol = -1;
		}
		if (aTurning)
		{
			mTargetRow = -1;
			mZombiePhase = WaterwaySwimmingPhase();
		}
		mPosY = GetPosYBasedOnRow(mRow);
		mY = static_cast<int>(mPosY);
		mAltitude = 0.0f;
		mZombieHeight = HEIGHT_ZOMBIE_NORMAL;
		if (aPool != mInPool || aTurning)
			StopEating();
		SetWaterwayPool(aPool, false);
	}
}

void Zombie::UpdateZombieDolphinRider()
{
	if (IsTangleKelpTarget())
		return;

	const bool aWaterway = mBoard->mHasWaterwayMap && IsOnBoard();
	bool aBackwards = IsWalkingBackwards();
	if (mZombiePhase == ZombiePhase::PHASE_DOLPHIN_WALKING)
	{
		if (aWaterway && (mIsEating || !mHasHead))
			return;
		if (!aWaterway && !aBackwards && mX > 10 && mX <= 680 && mBoard->IsPoolSquare(mBoard->WaterwayColumn(mX + 39), mRow))
			SetWaterwayPool(true, true); // Revealed between the jump trigger and the bank.
		else if (aWaterway ? mBoard->IsPoolSquare(WaterwayColumn(20.0f), mRow) : !aBackwards && mX > 700 && mX <= 720)
		{
			mZombiePhase = ZombiePhase::PHASE_DOLPHIN_INTO_POOL;
			PlayZombieReanim("anim_jumpinpool", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 16.0f);
		}
	}
	else if (mZombiePhase == ZombiePhase::PHASE_DOLPHIN_INTO_POOL)
	{
		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		if (aWaterway)
		{
			if (!mInPool && (aBodyReanim->mAnimTime >= 0.56f || aBodyReanim->mLoopCount > 0))
			{
				const int aCol = WaterwayColumn(20.0f);
				if (mBoard->IsPoolSquare(aCol, mRow))
				{
					mPosX = mBoard->GridToPixelX(aCol, mRow) + (aBackwards ? 10.0f : LAWN_TILE_WIDTH - 10.0f) - 60.0f;
					mX = static_cast<int>(mPosX);
					mInPool = true;
					PoolSplash(true);
				}
			}
			if (aBodyReanim->mLoopCount > 0)
				SetWaterwayPool(mInPool, false);
			return;
		}
		if (aBodyReanim->ShouldTriggerTimedEvent(0.56f))
		{
			if (Reanimation* aSplashReanim = mApp->AddReanimation(mX - 83, mY + 73, mRenderOrder + 1, ReanimationType::REANIM_SPLASH))
				aSplashReanim->OverrideScale(1.2f, 0.8f);
			mApp->AddPvzpParticle(mX - 46, mY + 115, mRenderOrder + 1, ParticleEffect::PARTICLE_PLANTING_POOL);
			mApp->PlayFoley(FoleyType::FOLEY_ZOMBIE_ENTERING_WATER);
		}

		if (aBodyReanim->mLoopCount > 0)
		{
			mPosX -= 70.0f;
			mZombiePhase = ZombiePhase::PHASE_DOLPHIN_RIDING;
			mInPool = true;
			mZombieAttackRect = Rect(-29, 0, 70, 115);
			PlayZombieReanim("anim_ride", ReanimLoopType::REANIM_LOOP_FULL_LAST_FRAME, 0, 12.0f);
		}
	}
	else if (mZombiePhase == ZombiePhase::PHASE_DOLPHIN_RIDING)
	{
		if (!aWaterway && ((mX <= 10 && !aBackwards) || (mX > 680 && aBackwards)))
		{
			mAltitude = -40.0f;
			mZombieHeight = ZombieHeight::HEIGHT_OUT_OF_POOL;
			mZombiePhase = ZombiePhase::PHASE_DOLPHIN_WALKING;

			PoolSplash(false);
			PlayZombieReanim("anim_walkdolphin", ReanimLoopType::REANIM_LOOP, 0, 0.0f);
			PickRandomSpeed();
			return;
		}

		if (mHasHead && (!aWaterway || mInPool) && !IsTanglekelpTarget())
		{
			Plant* aPlant = mMindControlled ? nullptr : FindPlantTarget(ATTACKTYPE_VAULT);
			Zombie* aZombie = mMindControlled ? FindZombieTarget() : nullptr;
			const bool aJumpAtTarget = aPlant || aZombie;
			if (aWaterway && !aJumpAtTarget && TryWaterwayTurn())
				return;
			const int aCol = aWaterway ? WaterwayColumn() : -1;
			const bool aJumpAtShore = aWaterway && mInPool && mBoard->IsPoolSquare(aCol, mRow) &&
				!mBoard->IsPoolSquare(WaterwayColumn(LAWN_TILE_WIDTH * 0.5f), mRow) &&
				(mBoard->mWaterways.flow[mRow][aCol] == Board::WaterFlowDir::END ||
					(aCol == 0 && !aBackwards && mBoard->mWaterways.flow[mRow][aCol] == Board::WaterFlowDir::LEFT));
			if (aJumpAtTarget || aJumpAtShore)
			{
				mApp->PlayFoley(FoleyType::FOLEY_DOLPHIN_BEFORE_JUMPING);
				mApp->PlayFoley(FoleyType::FOLEY_PLANT_WATER);

				mVelX = 0.0f;
				mZombiePhase = ZombiePhase::PHASE_DOLPHIN_IN_JUMP;
				mPhaseCounter = DOLPHIN_JUMP_TIME;
				mDolphinJumpTraveled = 0.0f;
				mDolphinJumpStartCol = aPlant ? aPlant->mPlantCol : -1;
				mHasObject = false;
				if (aWaterway)
				{
					mInPool = false;
					// -1 is a regular jump. -2 is a beach landing beyond the left edge.
					mTargetCol = aJumpAtTarget ? -1 : aCol + (aBackwards ? 1 : -1);
					if (!aJumpAtTarget && mTargetCol == -1)
						mTargetCol = -2;
					if (!aPlant && !mMindControlled)
						mDolphinJumpStartCol = mBoard->PixelToGridXKeepOnBoard(static_cast<int>(mPosX + 60.0f), mY);
				}
				PlayZombieReanim("anim_dolphinjump", REANIM_PLAY_ONCE_AND_HOLD, 0, 10.0f);
			}
		}
	}
	else if (mZombiePhase == ZombiePhase::PHASE_DOLPHIN_IN_JUMP)
	{
		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		const int aTiles = ActiveGameConfig::Int("zombie_mechanics.dolphin_jump_tiles", 2, 1, MAX_GRID_SIZE_X);
		const float aProgress = std::clamp(1.0f - static_cast<float>(mPhaseCounter) / DOLPHIN_JUMP_TIME, 0.0f, 1.0f);
		float aJumpDistance = static_cast<float>(aTiles * LAWN_TILE_WIDTH);
		if (aWaterway && mTargetCol != -1)
		{
			const float aDirection = aBackwards ? 1.0f : -1.0f;
			const float aStartX = mPosX + 60.0f - aDirection * mDolphinJumpTraveled;
			const int aLandingCol = mTargetCol == -2 ? -1 : mTargetCol;
			const float aLandingX = LAWN_XMIN + (aLandingCol + 0.5f) * LAWN_TILE_WIDTH;
			aJumpDistance = std::max(0.0f, (aLandingX - aStartX) * aDirection);
		}
		const float aTravel = aProgress * aJumpDistance;
		if (mDolphinJumpStartCol < 0 && mDolphinJumpTraveled == 0.0f && mPhaseCounter < DOLPHIN_JUMP_TIME - 1)
		{
			// Older saves have the jump timer and position but no trajectory state.
			mDolphinJumpTraveled = aTravel - static_cast<float>(aTiles * LAWN_TILE_WIDTH) / DOLPHIN_JUMP_TIME;
			if (!mMindControlled)
				mDolphinJumpStartCol = mBoard->PixelToGridXKeepOnBoard(GetZombieAttackRect().mX, mY);
		}
		mAltitude = 40.0f * aProgress * (1.0f - aProgress);
		mPosX += (aBackwards ? 1.0f : -1.0f) * (aTravel - mDolphinJumpTraveled);
		mX = static_cast<int>(mPosX);
		mDolphinJumpTraveled = aTravel;
		mVelX = 0.0f;
		Plant* aBlocker = nullptr;
		if (!mMindControlled && (aWaterway || mDolphinJumpStartCol >= 0))
		{
			const Rect aAttack = GetZombieAttackRect();
			const int aLeft = mBoard->PixelToGridXKeepOnBoard(aAttack.mX, mY);
			const int aRight = mBoard->PixelToGridXKeepOnBoard(aAttack.mX + aAttack.mWidth - 1, mY);
			const int aStart = aWaterway ? (aBackwards ? aLeft : aRight) : mDolphinJumpStartCol;
			const int aScanCount = aWaterway ? aRight - aLeft + 1 : aTiles;
			for (int i = 0; i < aScanCount; ++i)
			{
				const int aCol = aStart + (aBackwards ? i : -i);
				Plant* aPlant = mBoard->GetTopPlantAt(aCol, mRow, TOPPLANT_ONLY_NORMAL_POSITION);
				if (aPlant && aPlant->mSeedType == SEED_TALLNUT &&
					(GetRectOverlap(aAttack, aPlant->GetPlantRect()) > 0 || (!aWaterway && aProgress == 1.0f)))
				{
					aBlocker = aPlant;
					break;
				}
			}
		}
		if (aBlocker)
		{
			mApp->PlayFoley(FOLEY_BONK);
			mApp->AddPvzpParticle(aBlocker->mX + 60, aBlocker->mY - 20, mRenderOrder + 1, PARTICLE_TALL_NUT_BLOCK);
			mZombieHeight = HEIGHT_FALLING;
			mPosX = aBlocker->mX + (aBackwards ? -25.0f : 25.0f);
			mAltitude = 30.0f;
		}
		else if (!aWaterway && aBodyReanim->ShouldTriggerTimedEvent(0.49f))
		{
			if (Reanimation* aSplashReanim = mApp->AddReanimation(mX - 63, mY + 73, mRenderOrder + 1, ReanimationType::REANIM_SPLASH))
				aSplashReanim->OverrideScale(1.2f, 0.8f);
			mApp->AddPvzpParticle(mX - 26, mY + 115, mRenderOrder + 1, ParticleEffect::PARTICLE_PLANTING_POOL);
			mApp->PlayFoley(FoleyType::FOLEY_ZOMBIE_ENTERING_WATER);
		}

		if (aBlocker || aProgress == 1.0f)
		{
			mZombieAttackRect = Rect(30, 0, 30, 115);
			mZombieRect = Rect(20, 0, 42, 115);
			mZombiePhase = ZombiePhase::PHASE_DOLPHIN_WALKING_IN_POOL;
			mDolphinJumpStartCol = -1;
			mDolphinJumpTraveled = 0.0f;
			if (aWaterway)
			{
				mTargetCol = -1;
				SetWaterwayPool(mBoard->IsPoolSquare(WaterwayColumn(), mRow), true);
			}
			else
				StartWalkAnim(0);
			if (aBlocker && !aBlocker->mDead)
				OnTallnutIntercept(aBlocker);
		}
	}
	else if (mZombiePhase == ZombiePhase::PHASE_DOLPHIN_WALKING_IN_POOL)
	{
		if (aWaterway)
			TryWaterwayTurn();
		else if ((mX <= 10 && !aBackwards) || (mX > 680 && aBackwards))
		{
			mAltitude = -40.0f;
			mZombieHeight = ZombieHeight::HEIGHT_OUT_OF_POOL;
			mZombiePhase = ZombiePhase::PHASE_DOLPHIN_WALKING_WITHOUT_DOLPHIN;

			PoolSplash(false);
			PlayZombieReanim("anim_walk", ReanimLoopType::REANIM_LOOP, 0, 0.0f);
			PickRandomSpeed();
		}
	}
}

void Zombie::UpdateZombieSnorkel()
{
	const bool aWaterway = mBoard->mHasWaterwayMap && IsOnBoard();
	bool aBackwards = IsWalkingBackwards();
	if (mZombiePhase == ZombiePhase::PHASE_SNORKEL_WALKING && !aBackwards && !aWaterway)
	{
		if (mX > 700 && mX <= 720)
		{
			mVelX = 0.2f;
			mZombiePhase = ZombiePhase::PHASE_SNORKEL_INTO_POOL;
			PlayZombieReanim("anim_jumpinpool", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 16.0f);
		}
	}
	else if (mZombiePhase == ZombiePhase::PHASE_SNORKEL_INTO_POOL)
	{
		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		if (aWaterway)
		{
			if (aBodyReanim->mLoopCount > 0)
				SetWaterwayPool(true, false);
			return;
		}
		mAltitude = PvzpAnimateCurveFloat(0, 1000, aBodyReanim->mAnimTime * 1000, 0.0f, 10.0f, PvzpCurves::CURVE_LINEAR);

		if (aBodyReanim->ShouldTriggerTimedEvent(0.83f))
		{
			if (Reanimation* aSplashReanim = mApp->AddReanimation(mX - 47, mY + 73, mRenderOrder + 1, ReanimationType::REANIM_SPLASH))
				aSplashReanim->OverrideScale(1.2f, 0.8f);
			mApp->AddPvzpParticle(mX - 10, mY + 115, mRenderOrder + 1, ParticleEffect::PARTICLE_PLANTING_POOL);
			mApp->PlayFoley(FoleyType::FOLEY_ZOMBIE_ENTERING_WATER);
		}

		if (aBodyReanim->mLoopCount > 0)
		{
			mZombiePhase = ZombiePhase::PHASE_SNORKEL_WALKING_IN_POOL;
			mInPool = true;
			PlayZombieReanim("anim_swim", ReanimLoopType::REANIM_LOOP_FULL_LAST_FRAME, 0, 12.0f);
		}
	}
	else if (mZombiePhase == ZombiePhase::PHASE_SNORKEL_WALKING_IN_POOL)
	{
		if (!mHasHead)
		{
			TakeDamage(1800, 9U | (1U << DamageFlags::DAMAGE_BYPASSES_GLOBAL_DR));
		}
		else if (aWaterway && TryWaterwayTurn())
		{
			return;
		}
		else if (!aWaterway && mX <= 25 && !aBackwards)
		{
			mAltitude = -90.0f;
			mPosX -= 15.0f;
			mZombiePhase = ZombiePhase::PHASE_SNORKEL_WALKING;
			mZombieHeight = ZombieHeight::HEIGHT_OUT_OF_POOL;

			PoolSplash(false);
			StartWalkAnim(0);
		}
		else if (!aWaterway && mX > 640 && aBackwards)
		{
			mAltitude = -90.0f;
			mPosX += 15.0f;
			mZombiePhase = ZombiePhase::PHASE_SNORKEL_WALKING;
			mZombieHeight = ZombieHeight::HEIGHT_OUT_OF_POOL;

			PoolSplash(false);
			StartWalkAnim(0);
		}
		else if (mIsEating)
		{
			mZombiePhase = ZombiePhase::PHASE_SNORKEL_UP_TO_EAT;
			PlayZombieReanim("anim_uptoeat", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 0, 24.0f);
		}
	}
	else if (mZombiePhase == ZombiePhase::PHASE_SNORKEL_UP_TO_EAT)
	{
		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		if (!mIsEating)
		{
			mZombiePhase = ZombiePhase::PHASE_SNORKEL_DOWN_FROM_EAT;
			PlayZombieReanim("anim_uptoeat", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 0, -24.0f);
		}
		else if (aBodyReanim->mLoopCount > 0)
		{
			mZombiePhase = ZombiePhase::PHASE_SNORKEL_EATING_IN_POOL;
			PlayZombieReanim("anim_eat", ReanimLoopType::REANIM_LOOP, 0, 0.0f);
		}
	}
	else if (mZombiePhase == ZombiePhase::PHASE_SNORKEL_EATING_IN_POOL)
	{
		if (!mIsEating)
		{
			mZombiePhase = ZombiePhase::PHASE_SNORKEL_DOWN_FROM_EAT;
			PlayZombieReanim("anim_uptoeat", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 0, -24.0f);
		}
	}
	else if (mZombiePhase == ZombiePhase::PHASE_SNORKEL_DOWN_FROM_EAT)
	{
		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		if (aBodyReanim->mLoopCount > 0)
		{
			mZombiePhase = ZombiePhase::PHASE_SNORKEL_WALKING_IN_POOL;
			PlayZombieReanim("anim_swim", ReanimLoopType::REANIM_LOOP_FULL_LAST_FRAME, 0, 0.0f);
			PickRandomSpeed();
		}
	}
}

static bool IsEmptyJackBasePlant(Board& theBoard, const Plant* thePlant)
{
	if (!thePlant || (thePlant->mSeedType != SeedType::SEED_FLOWERPOT && thePlant->mSeedType != SeedType::SEED_LILYPAD))
		return false;
	PlantsOnLawn aOnLawn{};
	theBoard.GetPlantsOnLawn(thePlant->mPlantCol, thePlant->mRow, &aOnLawn);
	const bool aHasCarrierContent =
		(aOnLawn.mNormalPlant && !aOnLawn.mNormalPlant->mDead && !aOnLawn.mNormalPlant->mSquished && aOnLawn.mNormalPlant->mPlantHealth > 0) ||
		(aOnLawn.mPumpkinPlant && !aOnLawn.mPumpkinPlant->mDead && !aOnLawn.mPumpkinPlant->mSquished && aOnLawn.mPumpkinPlant->mPlantHealth > 0) ||
		(aOnLawn.mFlyingPlant && !aOnLawn.mFlyingPlant->mDead && !aOnLawn.mFlyingPlant->mSquished && aOnLawn.mFlyingPlant->mPlantHealth > 0);
	return !aHasCarrierContent;
}

static bool IsJackReservedBySolarSage(const Zombie& z)
{
	if (z.mZombieType != ZOMBIE_JACK_IN_THE_BOX || !z.mBoard) return false;
	const auto* state = SolarSageSideTable::Find(z.mBoard);
	return state && SolarSageSideTable::Reserved(*state,
		static_cast<ZombieID>(z.mBoard->mZombies.DataArrayTryGetID(&z)));
}

float Zombie::JackRushMoveMultiplier() const
{
	return (mZombiePhase == PHASE_JACK_IN_THE_BOX_RUNNING && mJackRushing && !IsJackReservedBySolarSage(*this))
		? ActiveGameConfig::JackRushSpeedMultiplier() : 1.0f;
}

bool Zombie::HasValidJackBlastTarget()
{
	if (!mBoard || !IsOnBoard())
		return false;

	const int aPosX = static_cast<int>(mPosX) + mWidth / 2;
	const int aPosY = static_cast<int>(mPosY) + mHeight / 2;

	if (mMindControlled)
	{
		for (Zombie* aZombie : mBoard->mZombies)
		{
			if (!aZombie || aZombie == this || aZombie->mDead || aZombie->IsDeadOrDying() || aZombie->mMindControlled)
				continue;
			if (!aZombie->EffectedByDamage(127))
				continue;
			const int aRowDist = aZombie->mZombieType == ZombieType::ZOMBIE_BOSS ? 0 : aZombie->mRow - mRow;
			if (std::abs(aRowDist) <= 1 &&
				GetCircleRectOverlap(aPosX, aPosY, JACK_IN_THE_BOX_ZOMBIE_RADIUS, aZombie->GetZombieRect()))
				return true;
		}
		return false;
	}

	if (mBoard->PixelToGridX(aPosX, aPosY) <= 1)
		return true;

	if (mIsEating)
	{
		if (mMindControlled)
		{
			if (FindZombieTarget() != nullptr)
				return true;
		}
		else
		{
			Plant* aBiteTarget = FindPlantTarget(ZombieAttackType::ATTACKTYPE_CHEW);
			if (aBiteTarget && !IsEmptyJackBasePlant(*mBoard, aBiteTarget))
				return true;
		}
	}

	for (Plant* aPlant : mBoard->mPlants)
	{
		if (!aPlant || aPlant->mDead || aPlant->mSquished || aPlant->mPlantHealth <= 0 || aPlant->IsSquashInvulnerable())
			continue;
		if (!GetCircleRectOverlap(aPosX, aPosY, JACK_IN_THE_BOX_PLANT_RADIUS, aPlant->GetPlantRect()))
			continue;
		if (IsEmptyJackBasePlant(*mBoard, aPlant))
			continue;
		return true;
	}
	return false;
}

void Zombie::StartJackRush()
{
	if (mZombiePhase != PHASE_JACK_IN_THE_BOX_RUNNING || mJackRushing)
		return;
	mJackRushing = true;
	mApp->PlayFoleyPitch(FOLEY_JACK_SURPRISE, 4.0f);
	UpdateAnimSpeed();
}

void Zombie::TriggerJackRushOrCountdown()
{
	if (IsJackReservedBySolarSage(*this)) return;
	if (mZombiePhase != PHASE_JACK_IN_THE_BOX_RUNNING || !mHasHead || mBodyHealth <= 0)
		return;
	if (HasValidJackBlastTarget())
		BeginJackCountdown();
	else
		StartJackRush();
}

void Zombie::BeginJackCountdown()
{
	if (IsJackReservedBySolarSage(*this)) return;
	mJackRushing = false;
	mPhaseCounter = ActiveGameConfig::Int("zombie_mechanics.jack_countdown_ticks", 110, 1, 6000);
	mZombiePhase = PHASE_JACK_IN_THE_BOX_POPPING;
	if (mIceTrapCounter > 0)
	{
		mIceTrapCounter = 0;
		if (mElement.IsActive(ElementType::Ice))
			EndEnemyHexElement();
		mHasIceShroomAftershock = false;
	}
	mButteredCounter = 0;
	mPlantStunTimer = 0;
	mElementReactions.mShockParalyzeTimer = 0;
	ZombieCcImmunitySideTable::Erase(*this);
	StopEating();
	StopZombieSound();
	mApp->PlaySample(SOUND_BOING);
	mApp->PlayFoley(FOLEY_JACK_SURPRISE);
	PlayZombieReanim("anim_pop", REANIM_PLAY_ONCE_AND_HOLD, 10, 28.0f);
}

void Zombie::UpdateZombieJackInTheBox()
{
	if (IsJackReservedBySolarSage(*this)) return;
	if (mZombiePhase == ZombiePhase::PHASE_JACK_IN_THE_BOX_RUNNING)
	{
		if (!mHasHead || mBodyHealth <= 0)
			return;
		if (mApp->IsScaryPotterLevel() && mZombieAge >= 10)
		{
			BeginJackCountdown();
			return;
		}
		if (mJackRushing)
		{
			if (HasValidJackBlastTarget())
				BeginJackCountdown();
			return;
		}
		const int aHealthPercent = ActiveGameConfig::Int("zombie_mechanics.jack_forced_health_percent", 30, 0, 100);
		if (int64_t{mBodyHealth} * 100 < int64_t{mBodyMaxHealth} * aHealthPercent)
		{
			TriggerJackRushOrCountdown();
			return;
		}
		const int aStartTiles = ActiveGameConfig::Int("zombie_mechanics.jack_risk_start_tiles", 2, 0, MAX_GRID_SIZE_X);
		if (mJackDistance < aStartTiles * LAWN_TILE_WIDTH)
			return;
		const int aCheckInterval = ActiveGameConfig::Int("zombie_mechanics.jack_risk_check_ticks", 25, 1, 6000);
		if (mJackRiskTicks < INT_MAX)
			++mJackRiskTicks;
		if (mJackRiskTicks % aCheckInterval != 0)
			return;
		const int aStartChance = ActiveGameConfig::Int("zombie_mechanics.jack_risk_start_bp", 100, 0, 10000);
		const int aChanceStep = ActiveGameConfig::Int("zombie_mechanics.jack_risk_step_bp", 100, 0, 10000);
		const int aMaxChance = ActiveGameConfig::Int("zombie_mechanics.jack_risk_max_bp", 3500, 0, 10000);
		const auto aChance = std::min<int64_t>(aMaxChance,
			aStartChance + int64_t{aChanceStep} * (mJackRiskTicks / aCheckInterval - 1));
		if (Rand(10000) < aChance)
			TriggerJackRushOrCountdown();
	}
	else if (mZombiePhase == ZombiePhase::PHASE_JACK_IN_THE_BOX_POPPING)
	{
		if (mPhaseCounter <= 0)
		{
			mApp->PlayFoley(FoleyType::FOLEY_EXPLOSION);

			int aPosX = mX + mWidth / 2;
			int aPosY = mY + mHeight / 2;
			if (mMindControlled)
			{
				mBoard->KillAllZombiesInRadius(mRow, aPosX, aPosY, JACK_IN_THE_BOX_ZOMBIE_RADIUS, 1, true, 127, 1800,
					RelayHypnotizedAttackSource(), 1.0, 0, -1, DamageTag::Explosive, 0, -1, nullptr, mCharmOwnerSeat);
			}
			else
			{
				mBoard->KillAllZombiesInRadius(mRow, aPosX, aPosY, JACK_IN_THE_BOX_ZOMBIE_RADIUS, 1, true, 255);
				mBoard->KillAllPlantsInRadius(aPosX, aPosY, JACK_IN_THE_BOX_PLANT_RADIUS, this);
			}

			mApp->AddPvzpParticle(aPosX, aPosY, Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_TOP, 0, 0), ParticleEffect::PARTICLE_JACKEXPLODE);
			mBoard->ShakeBoard(4, -6);
			DieNoLoot();

			if (mApp->IsScaryPotterLevel())
			{
				mBoard->mChallenge->ScaryPotterJackExplode(aPosX, aPosY);
			}
		}
	}
}

bool Zombie::IsGargantuarThrowTarget(Zombie& theTarget)
{
	if (PuppeteerSideTable::IsUnit(theTarget.mZombieType))
		return false;
	const bool aCanThrowSpecials = !mBoard->HasGiantTossArenaMutator() && HasEnemyHex(EnemyHex::GargantuarAllyThrow);
	if (!aCanThrowSpecials && theTarget.mZombieType != ZOMBIE_NORMAL &&
		theTarget.mZombieType != ZOMBIE_TRAFFIC_CONE && theTarget.mZombieType != ZOMBIE_PAIL)
		return false;
	if (&theTarget == this || theTarget.mRow != mRow || !theTarget.IsOnBoard() || theTarget.IsDeadOrDying() ||
		!theTarget.mHasHead || theTarget.mMindControlled || theTarget.mBlowingAway || theTarget.IsFlying() ||
		theTarget.IsVaseDropTarget() || theTarget.IsBobsledTeamWithSled() ||
		theTarget.mThrowMotion != ZombieThrowMotion::None ||
		theTarget.mZombiePhase == PHASE_IMP_GETTING_THROWN || theTarget.mZombiePhase == PHASE_IMP_LANDING ||
		theTarget.mZombiePhase == PHASE_JACK_IN_THE_BOX_POPPING ||
		theTarget.mZombiePhase == PHASE_POLEVAULTER_IN_VAULT || theTarget.mZombiePhase == PHASE_DOLPHIN_IN_JUMP ||
		theTarget.mZombiePhase == PHASE_RISING_FROM_GRAVE || theTarget.mZombiePhase == PHASE_DANCER_RISING ||
		theTarget.IsTangleKelpTarget() ||
		theTarget.mZombieHeight != HEIGHT_ZOMBIE_NORMAL ||
		theTarget.mAltitude > (theTarget.IsOnHighGround() ? HIGH_GROUND_HEIGHT : 0.0f) + 1.0f ||
		std::abs(theTarget.mPosX - mPosX) > 145.0f ||
		(mApp->mRelay && mApp->mRelay->IsTransferring(mBoard->ZombieGetID(&theTarget))))
		return false;
	switch (theTarget.mZombieType)
	{
	case ZOMBIE_GARGANTUAR: case ZOMBIE_REDEYE_GARGANTUAR:
	case ZOMBIE_ZAMBONI: case ZOMBIE_CATAPULT: case ZOMBIE_BUNGEE: case ZOMBIE_BOSS:
		return false;
	case ZOMBIE_DIGGER:
		return theTarget.mZombiePhase == PHASE_DIGGER_WALKING || theTarget.mZombiePhase == PHASE_DIGGER_WALKING_WITHOUT_AXE;
	case ZOMBIE_SNORKEL:
		return !theTarget.mInPool;
	default:
		return true;
	}
}

Zombie* Zombie::FindGargantuarThrowTarget()
{
	Zombie* aNearest = nullptr;
	float aDistance = 146.0f;
	for (Zombie* aTarget : mBoard->mZombies)
	{
		if (!IsGargantuarThrowTarget(*aTarget))
			continue;
		const float aCandidateDistance = std::abs(aTarget->mPosX - mPosX);
		if (aCandidateDistance < aDistance)
		{
			aDistance = aCandidateDistance;
			aNearest = aTarget;
		}
	}
	return aNearest;
}

void Zombie::UpdateZombieGargantuar()
{
	if (mZombiePhase == ZombiePhase::PHASE_GARGANTUAR_SMASHING)
	{
		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		if (aBodyReanim->ShouldTriggerTimedEvent(0.64f))
		{
			if (mMindControlled)
			{
				Zombie* aZombie = FindZombieTarget();
				if (aZombie)
				{
					const int aBaseDamage = mZombieType == ZombieType::ZOMBIE_REDEYE_GARGANTUAR ? 1000 : 500;
					const int aDamage = AttributeResolution::ResolveAdditiveValue(aBaseDamage, 0.0, mHypnoDamagePercent / 100.0);
					aZombie->TakeDamage(aDamage, 0U, RelayHypnotizedAttackSource(), DamageTag::Normal, mCharmOwnerSeat);
					if (aZombie->mBodyHealth <= 0 || aZombie->IsDeadOrDying())
						aZombie->mLastZombieAttackerID = mBoard->ZombieGetID(this);
				}
			}
			else
			{
				Plant* aPlant = FindPlantTarget(ZombieAttackType::ATTACKTYPE_CHEW);
				if (aPlant)
				{
					if (aPlant->mSeedType == SeedType::SEED_SPIKEROCK &&
						!mBoard->LivePumpkinAt(aPlant->mPlantCol, aPlant->mRow))
					{
						constexpr unsigned int aFlags = (1U << DamageFlags::DAMAGE_SPIKE) | (1U << DamageFlags::DAMAGE_BYPASSES_SHIELD);
						const int aContactDamage = GetPlantDefinition(aPlant->mSeedType).mAttackDamage;
						TakeDamage(mBoard->RelayPlantDamage(aContactDamage, aPlant->mSeedType, 1.0, this, aFlags, aPlant->LocalDamageBonusPercent(), aPlant->mStarLevelOverride),
							aFlags, aPlant->mSeedType);
						aPlant->SpikeRockTakeDamage(this);
						if (aPlant->mPlantHealth <= 0)
						{
							SquishAllInSquare(aPlant->mPlantCol, aPlant->mRow, ZombieAttackType::ATTACKTYPE_CHEW);
						}
						if (IsDeadOrDying())
							return;
					}
					else
					{
						SquishAllInSquare(aPlant->mPlantCol, aPlant->mRow, ZombieAttackType::ATTACKTYPE_CHEW);
					}
				}

				if (mApp->IsScaryPotterLevel())
				{
					int aGridX = mBoard->PixelToGridX(mPosX, mPosY);
					GridItem* aScaryPot = mBoard->GetScaryPotAt(aGridX, mRow);
					if (aScaryPot)
					{
						mBoard->mChallenge->ScaryPotterOpenPot(aScaryPot);
					}
				}

				if (mApp->IsIZombieLevel())
				{
					GridItem* aBrain = mBoard->mChallenge->IZombieGetBrainTarget(this);
					if (aBrain)
					{
						mBoard->mChallenge->IZombieSquishBrain(aBrain);
					}
				}
			}

			mApp->PlayFoley(FoleyType::FOLEY_THUMP);
			mBoard->ShakeBoard(0, 3);
		}

		if (aBodyReanim->mLoopCount > 0)
		{
			mZombiePhase = ZombiePhase::PHASE_ZOMBIE_NORMAL;
			StartWalkAnim(20);
		}

		return;
	}

	float aThrowingDistance = mPosX - 360.0f;
	if (mZombiePhase == ZombiePhase::PHASE_GARGANTUAR_THROWING)
	{
		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		if (mGargantuarThrowTarget != ZOMBIEID_NULL)
		{
			Zombie* aTarget = mBoard->ZombieTryToGet(mGargantuarThrowTarget);
			if (aBodyReanim->ShouldTriggerTimedEvent(0.48f) && aTarget && IsGargantuarThrowTarget(*aTarget))
			{
				aTarget->StartThrownZombie(mPosX - 20.0f, 88.0f, 0.0f, 0.0f);
				aTarget->mThrowMotion = ZombieThrowMotion::Grabbed;
				aTarget->mThrowGrabber = mBoard->ZombieGetID(this);
			}
			if (aBodyReanim->ShouldTriggerTimedEvent(0.74f) && aTarget && !aTarget->IsDeadOrDying() &&
				aTarget->mThrowMotion == ZombieThrowMotion::Grabbed && aTarget->mThrowGrabber == mBoard->ZombieGetID(this))
			{
				aTarget->mThrowMotion = ZombieThrowMotion::Thrown;
				aTarget->mThrowGrabber = ZOMBIEID_NULL;
				constexpr float aFlightTicks = 70.0f;
				const float aLeftmostX = 30.0f - aTarget->mZombieRect.mX - aTarget->mZombieRect.mWidth * 0.5f;
				aTarget->mPosX = std::max(aLeftmostX, aTarget->mPosX);
				const float aLandX = std::max(aLeftmostX, aTarget->mPosX - 215.0f);
				aTarget->mAltitude = 88.0f;
				aTarget->mVelX = (aTarget->mPosX - aLandX) / aFlightTicks;
				aTarget->mVelZ = THOWN_ZOMBIE_GRAVITY * (aFlightTicks + 1.0f) * 0.5f - 88.0f / aFlightTicks;
				++mAllyThrowCount;
				if (mZombieType == ZOMBIE_REDEYE_GARGANTUAR)
					mAllyThrowCooldown = static_cast<int>(std::lround(100.0 * ActiveGameConfig::Number(
						"enemy_hexes.gargantuar_ally_throw.red_eye_cooldown_sec", 3.5, 0.0, 60.0)));
				mApp->PlayFoley(FOLEY_SWING);
			}
			if (aBodyReanim->mLoopCount > 0)
			{
				mGargantuarThrowTarget = ZOMBIEID_NULL;
				mZombiePhase = PHASE_ZOMBIE_NORMAL;
				if (mHasObject)
				{
					ReanimShowPrefix("Zombie_imp", RENDER_GROUP_NORMAL);
					ReanimShowTrack("Zombie_gargantuar_whiterope", RENDER_GROUP_NORMAL);
				}
				StartWalkAnim(20);
			}
			return;
		}
		if (aBodyReanim->ShouldTriggerTimedEvent(0.74f))
		{
			mHasObject = false;
			ReanimShowPrefix("Zombie_imp", RENDER_GROUP_HIDDEN);
			ReanimShowTrack("Zombie_gargantuar_whiterope", RENDER_GROUP_HIDDEN);
			mApp->PlayFoley(FoleyType::FOLEY_SWING);

			Zombie* aZombieImp = mBoard->AddUnboxedZombieInRow(ZombieType::ZOMBIE_IMP, mRow, Zombie::ZOMBIE_WAVE_RELAY);
			if (aZombieImp == nullptr)
				return;
			aZombieImp->mFromWave = mFromWave;
			aZombieImp->mPersonalCorruption = mPersonalCorruption;
			if (mFromWave != Zombie::ZOMBIE_WAVE_DEBUG || (mApp && mApp->mAugmentTestActive))
			{
				aZombieImp->ApplyRelayStageBodyHealth();
				aZombieImp->InitializeEnemyHexes();
			}

			float aMinThrowDistance = 40.0f;
			if (mBoard->StageHasRoof())
			{
				aThrowingDistance -= 180.0f;
				aMinThrowDistance = -140.0f;
			}
			if (aThrowingDistance < aMinThrowDistance)
			{
				aThrowingDistance = aMinThrowDistance;
			}
			else if (aThrowingDistance > 140.0f)
			{
				aThrowingDistance -= RandRangeFloat(0.0f, 100.0f);
			}

			aZombieImp->mPosX = mPosX - 133.0f;
			aZombieImp->mPosY = GetPosYBasedOnRow(mRow);
			aZombieImp->SetRow(mRow);
			aZombieImp->mVariant = false;
			aZombieImp->mRenderOrder = mRenderOrder + 1;
#ifdef DO_FIX_BUGS
			aZombieImp->mScaleZombie = mScaleZombie;
			aZombieImp->mBodyHealth *= mScaleZombie * mScaleZombie;
			aZombieImp->mBodyMaxHealth *= mScaleZombie * mScaleZombie;
#endif
			if (mBoard->HasEnemyHex(EnemyHex::SteelReinforcement))
			{
				aZombieImp->mInitialScoreValueBp = aZombieImp->ScoreModeValueBp();
				aZombieImp->mHelmType = HELMTYPE_PAIL;
				aZombieImp->mHelmHealth = aZombieImp->mHelmMaxHealth = LayeredHelmHealth(HELMTYPE_PAIL);
				aZombieImp->InitializeEnemyHexArmor();
			}
			if (mMindControlled)
			{
				aZombieImp->mPosX = mPosX + mWidth;
				aZombieImp->StartMindControlled();
				aZombieImp->mCharmOwnerSeat = mCharmOwnerSeat;
				aZombieImp->mVelX = -3.0f;
			}
			else
			{
				aZombieImp->mVelX = 3.0f;
			}
			aZombieImp->mChilledCounter = mChilledCounter;
			const float aVelZ = 0.5f * (aThrowingDistance / std::abs(aZombieImp->mVelX)) * THOWN_ZOMBIE_GRAVITY;
			aZombieImp->StartThrownZombie(aZombieImp->mPosX, 88.0f, aZombieImp->mVelX, aVelZ);
			aZombieImp->UpdateReanim();
			mApp->PlayFoley(FoleyType::FOLEY_IMP);
		}

		if (aBodyReanim->mLoopCount > 0)
		{
			mZombiePhase = ZombiePhase::PHASE_ZOMBIE_NORMAL;
			StartWalkAnim(20);
		}

		return;
	}

	if (IsImmobilizied() || !mHasHead)
		return;

	const auto aStartThrow = [this] {
		mZombiePhase = PHASE_GARGANTUAR_THROWING;
		PlayZombieReanim("anim_throw", REANIM_PLAY_ONCE_AND_HOLD, 10, 24.0f);
		if (auto* aBody = mApp->ReanimationTryToGet(mBodyReanimID))
		{
			const int aDuration = ActiveGameConfig::Int("gargantuar_throw.animation_ticks", 75, 25, 300);
			mOriginalAnimRate = aBody->mFrameCount * 100.0f / aDuration;
			UpdateAnimSpeed();
		}
	};
	const bool aGiantTossArena = mBoard->HasGiantTossArenaMutator();
	const int aThrowLimit = mZombieType == ZOMBIE_REDEYE_GARGANTUAR ? 2 : 1;
	if (!mMindControlled && mAllyThrowCount < aThrowLimit && mAllyThrowCooldown == 0 &&
		mBodyHealth < mBodyMaxHealth *
			ActiveGameConfig::Number(aGiantTossArena ? "stage_mutators.giant_toss_arena.healthThreshold"
				: "enemy_hexes.gargantuar_ally_throw.health_threshold", 0.70, 0.0, 1.0))
	{
		if (Zombie* aTarget = FindGargantuarThrowTarget())
		{
			mGargantuarThrowTarget = mBoard->ZombieGetID(aTarget);
			ReanimShowPrefix("Zombie_imp", RENDER_GROUP_HIDDEN);
			ReanimShowTrack("Zombie_gargantuar_whiterope", RENDER_GROUP_HIDDEN);
			aStartThrow();
			return;
		}
	}

	if (mHasObject && mBodyHealth < mBodyMaxHealth / 2 && aThrowingDistance > 40.0f)
	{
		aStartThrow();
		return;
	}

	bool doSmash = false;
	if (mMindControlled)
	{
		doSmash = FindZombieTarget() != nullptr;
	}
	else if (FindPlantTarget(ZombieAttackType::ATTACKTYPE_CHEW))
	{
		doSmash = true;
	}
	else if (mApp->IsScaryPotterLevel())
	{
		int aGridX = mBoard->PixelToGridX(mPosX, mPosY);
		if (mBoard->GetScaryPotAt(aGridX, mRow))
		{
			doSmash = true;
		}
	}
	else if (mApp->IsIZombieLevel())
	{
		if (mBoard->mChallenge->IZombieGetBrainTarget(this))
		{
			doSmash = true;
		}
	}

	if (doSmash)
	{
		mZombiePhase = ZombiePhase::PHASE_GARGANTUAR_SMASHING;
		mApp->PlayFoley(FoleyType::FOLEY_LOW_GROAN);
		PlayZombieReanim("anim_smash", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 16.0f);
	}
}

void Zombie::StartThrownZombie(float theX, float theAltitude, float theVelX, float theVelZ)
{
	if (PuppeteerSideTable::IsUnit(mZombieType))
		return;
	if (mZombieType == ZOMBIE_TOMB_RAISER && TombRaiserSideTable::IsCasting(*this))
		TombRaiserSideTable::CancelCast(*this);
	StopEating();
	mPhaseBeforeThrow = mZombiePhase;
	mThrowMotion = ZombieThrowMotion::Thrown;
	mThrowMotionTicks = 0;
	mHasBeenBounced = false;
	mThrowArmorRollState = 0;
	mZombiePhase = PHASE_IMP_GETTING_THROWN;
	mPosX = theX;
	mPosY = GetPosYBasedOnRow(mRow);
	mAltitude = theAltitude;
	mVelX = theVelX;
	mVelZ = theVelZ;
	if (mZombieType == ZOMBIE_IMP)
		PlayZombieReanim("anim_thrown", REANIM_PLAY_ONCE_AND_HOLD, 0, 18.0f);
}

void Zombie::LandThrownZombie()
{
	const auto aMotion = mThrowMotion;
	mAltitude = IsOnHighGround() ? HIGH_GROUND_HEIGHT : 0.0f;
	mPosY = GetPosYBasedOnRow(mRow);
	mThrowMotion = ZombieThrowMotion::Landing;
	mThrowMotionTicks = mZombieType == ZOMBIE_IMP ? 18 : 12;
	mZombiePhase = PHASE_IMP_LANDING;
	mApp->AddPvzpParticle(mPosX + 70.0f, mPosY + 100.0f - mAltitude, mRenderOrder + 1, PARTICLE_DUST_FOOT);
	mApp->PlayFoley(FOLEY_THUMP);
	if (mZombieType == ZOMBIE_IMP)
	{
		PlayZombieReanim("anim_land", REANIM_PLAY_ONCE_AND_HOLD, 0, 24.0f);
		return;
	}
	const bool aWasBounced = aMotion == ZombieThrowMotion::Bouncing || aMotion == ZombieThrowMotion::Arriving;
	if (aMotion != ZombieThrowMotion::Thrown && !aWasBounced)
		return;

	const double aRatio = ActiveGameConfig::Number(aWasBounced ? "gargantuar_throw.bounce_fall_damage_ratio"
		: "gargantuar_throw.throw_fall_damage_ratio", aWasBounced ? 0.50 : 0.25, 0.0, 1.0);
	if (aRatio == 0.0 || mBodyHealth <= 0 || IsDeadOrDying())
		return;

	if (mApp->IsRelayRoomMatch())
		mBoard->mThrowLandingVisuals.push_back({mPosX + 58.0f, mPosY + 90.0f - mAltitude, mBoard->mEffectCounter});

	// Apply the exact impact amount through the same damage layers used by a normal hit.
	const double anEffectiveHealth = static_cast<double>(mBodyHealth) + (mIsBlindBox ? 0.0 :
		static_cast<double>(std::max(0, mShieldHealth)) + std::max(0, mExtraHelmHealth) + std::max(0, mHelmHealth));
	int aDamage = static_cast<int>(std::ceil(std::min(anEffectiveHealth * aRatio, static_cast<double>(INT_MAX))));
	if (!mIsBlindBox)
	{
		if (mShieldType != SHIELDTYPE_NONE && mShieldHealth > 0)
			aDamage = TakeShieldDamage(aDamage, 0U);
		aDamage = TakeHelmetLayersDamage(aDamage, 0U, SEED_NONE, -1, 0);
	}
	mJustGotShotCounter = 25;
	if (aDamage > 0)
	{
		const bool aCanCreditDefeat = mHasHead && !mIsBlindBox;
		TakeBodyDamage(aDamage, 0U, SEED_NONE, -1);
		if (aCanCreditDefeat && (!mHasHead || mBodyHealth <= 0 || IsDeadOrDying()))
			mBoard->ReportRelayKill(this);
	}
}

bool Zombie::TryBounceThrownZombie(ZombieBounceSource theSource)
{
	if (mZombiePhase != PHASE_IMP_GETTING_THROWN || mThrowMotion == ZombieThrowMotion::Grabbed ||
		mThrowMotion == ZombieThrowMotion::Bouncing || mHasBeenBounced || IsDeadOrDying() || !mHasHead || mMindControlled ||
		(theSource == ZombieBounceSource::Blover && mZombieType != ZOMBIE_IMP && mThrowMotion != ZombieThrowMotion::Thrown))
		return false;
	mHasBeenBounced = true;
	mBounceSource = theSource;
	mThrowMotion = ZombieThrowMotion::Bouncing;
	mThrowMotionTicks = 0;
	mAltitude = std::max(mAltitude, 12.0f);
	if (mZombieType == ZOMBIE_IMP)
	{
		mVelX = theSource == ZombieBounceSource::Blover ? -8.0f : -2.5f;
		constexpr float aRiseTicks = 42.0f;
		const float aRise = std::max(70.0f, mPosY + 152.0f - mAltitude);
		mVelZ = aRise / aRiseTicks + THOWN_ZOMBIE_GRAVITY * (aRiseTicks + 1.0f) * 0.5f;
		PlayZombieReanim("anim_thrown", REANIM_PLAY_ONCE_AND_HOLD, 0, 18.0f);
	}
	else
	{
		const float aGround = mBoard->mGridSquareType[MAX_GRID_SIZE_X - 1][mRow] == GRIDSQUARE_HIGH_GROUND
			? HIGH_GROUND_HEIGHT : 0.0f;
		mVelZ = (aGround - mAltitude) / THROWN_ZOMBIE_RETURN_TICKS +
			THOWN_ZOMBIE_GRAVITY * (THROWN_ZOMBIE_RETURN_TICKS + 1.0f) * 0.5f;
	}
	mApp->PlayFoley(FOLEY_SWING);
	return true;
}

void Zombie::StartBounceArrival(ZombieBounceSource theSource, int theColumn, bool theMissingObject)
{
	if (mZombieType == ZOMBIE_DIGGER)
	{
		StopZombieSound();
		AttachmentDetachCrossFadeParticleType(mAttachmentID, PARTICLE_DIGGER_TUNNEL, nullptr);
		mZombiePhase = theMissingObject ? PHASE_DIGGER_WALKING_WITHOUT_AXE : PHASE_DIGGER_WALKING;
		mHasObject = !theMissingObject;
		if (theMissingObject)
			ReanimShowPrefix("Zombie_digger_pickaxe", RENDER_GROUP_HIDDEN);
	}
	if (mZombieType == ZOMBIE_JACK_IN_THE_BOX && theMissingObject)
	{
		StopZombieSound();
		mZombiePhase = PHASE_ZOMBIE_NORMAL;
		mJackRushing = false;
		ReanimShowPrefix("Zombie_jackbox_box", RENDER_GROUP_HIDDEN);
		ReanimShowPrefix("Zombie_jackbox_handle", RENDER_GROUP_HIDDEN);
	}
	const float aGridX = static_cast<float>(mBoard->GridToPixelX(theColumn - 1, mRow));
	mThrowLandX = aGridX + LAWN_TILE_WIDTH * 0.5f - (mZombieRect.mX + mZombieRect.mWidth * 0.5f);
	mThrowStartX = mThrowLandX + (theSource == ZombieBounceSource::Blover ? 140.0f : 85.0f);
	StartThrownZombie(mThrowStartX, 170.0f, 0.0f, 0.0f);
	mThrowMotion = ZombieThrowMotion::Arriving;
	mBounceSource = theSource;
	mHasBeenBounced = true;
	if (theSource == ZombieBounceSource::Umbrella)
		mHitUmbrella = true;
	mX = static_cast<int>(mPosX);
	mY = static_cast<int>(mPosY);
	UpdateReanim();
}

void Zombie::FinishBounceAsKill()
{
	const auto aSource = mBounceSource == ZombieBounceSource::Umbrella ? SEED_UMBRELLA : SEED_BLOVER;
	RecordStarKill(aSource, mBoard->LocalPlantOwnerId());
	mBoard->ReportRelayKill(this);
	mEnemyHexDeathBurst = true;
	mElement = {};
	DieNoLoot();
}

void Zombie::UpdateThrownZombie()
{
	if (mThrowMotion == ZombieThrowMotion::Grabbed)
	{
		Zombie* aGiant = mBoard->ZombieTryToGet(mThrowGrabber);
		if (aGiant && !aGiant->IsDeadOrDying() && !aGiant->mMindControlled &&
			aGiant->mZombiePhase == PHASE_GARGANTUAR_THROWING && aGiant->mGargantuarThrowTarget == mBoard->ZombieGetID(this))
		{
			mPosX = aGiant->mPosX - 25.0f;
			mPosY = aGiant->mPosY;
			mAltitude = 96.0f;
			return;
		}
		mThrowGrabber = ZOMBIEID_NULL;
		LandThrownZombie();
		return;
	}
	if (mZombiePhase == PHASE_IMP_LANDING)
	{
		auto* aBody = mApp->ReanimationTryToGet(mBodyReanimID);
		if (mThrowMotion == ZombieThrowMotion::None && aBody && aBody->mLoopCount == 0)
			return; // An imp already landing in an older save.
		if (mThrowMotionTicks > 0)
		{
			--mThrowMotionTicks;
			return;
		}
		mThrowMotion = ZombieThrowMotion::None;
		mBounceSource = ZombieBounceSource::None;
		mZombiePhase = mPhaseBeforeThrow;
		RefreshWaterwayAfterDisplacement();
		StartWalkAnim(0);
		if (mPlantStunTimer == 0)
			CheckIfPreyCaught();
		return;
	}

	++mThrowMotionTicks;
	if (mThrowMotion == ZombieThrowMotion::Arriving)
	{
		constexpr int aTravelTicks = 60;
		const float aTime = std::min(mThrowMotionTicks, aTravelTicks) / static_cast<float>(aTravelTicks);
		mPosX = std::lerp(mThrowStartX, mThrowLandX, aTime);
		mPosY = GetPosYBasedOnRow(mRow);
		mAltitude = 170.0f * (1.0f - aTime * aTime);
		if (mThrowMotionTicks >= aTravelTicks)
		{
			mX = static_cast<int>(mPosX);
			mOnHighGround = mBoard->mGridSquareType[mBoard->PixelToGridXKeepOnBoard(mPosX + 70.0f, mPosY)][mRow] == GRIDSQUARE_HIGH_GROUND;
			LandThrownZombie();
		}
		return;
	}

	const float anOldX = mPosX;
	mVelZ -= THOWN_ZOMBIE_GRAVITY;
	mAltitude += mVelZ;
	const bool aReturningLocally = mThrowMotion == ZombieThrowMotion::Bouncing && mZombieType != ZOMBIE_IMP;
	if (aReturningLocally)
	{
		const float aLastTileCenter = mBoard->GridToPixelX(MAX_GRID_SIZE_X - 1, mRow) + LAWN_TILE_WIDTH * 0.5f;
		const float aLandX = aLastTileCenter - (mZombieRect.mX + mZombieRect.mWidth * 0.5f);
		const int aTicksLeft = std::max(1, THROWN_ZOMBIE_RETURN_TICKS - mThrowMotionTicks + 1);
		mPosX += (aLandX - mPosX) / aTicksLeft;
	}
	else
		mPosX -= mVelX;
	const float aGroundChange = GetPosYBasedOnRow(mRow) - mPosY;
	mPosY += aGroundChange;
	mAltitude += aGroundChange;
	if (mThrowMotion == ZombieThrowMotion::Bouncing)
	{
		if (mBounceSource == ZombieBounceSource::Blover && mThrowMotionTicks % 5 == 0)
			mApp->AddPvzpParticle(mPosX + 55.0f, mPosY - mAltitude + 65.0f, mRenderOrder + 1, PARTICLE_MOWER_CLOUD);
		if (aReturningLocally)
		{
			if (mThrowMotionTicks >= THROWN_ZOMBIE_RETURN_TICKS)
			{
				mX = static_cast<int>(mPosX);
				mOnHighGround = IsOnHighGround();
				LandThrownZombie();
			}
			return;
		}
		const bool anAboveScreen = mPosY - mAltitude + 120.0f <= -32.0f;
		const bool aBeyondRightEdge = mBounceSource == ZombieBounceSource::Blover && mPosX >= WIDE_BOARD_WIDTH + 150.0f;
		if (!anAboveScreen && !aBeyondRightEdge && mThrowMotionTicks < 80)
			return;
		if (mApp->IsRelayRoomMatch() && mApp->mRelay && mApp->mRelay->ReportBreach(*mBoard, *this, true, true))
			return;
		FinishBounceAsKill();
		return;
	}

	if (!mMindControlled)
	{
		Plant* aBlocker = nullptr;
		const float aFrontOffset = static_cast<float>(mZombieAttackRect.mX);
		for (Plant* aPlant : mBoard->mPlants)
		{
			if (aPlant->mDead || aPlant->mRow != mRow || aPlant->mSeedType != SEED_TALLNUT || aPlant->NotOnGround())
				continue;
			const Rect aBounds = aPlant->GetPlantRect();
			const float anEdge = static_cast<float>(aBounds.mX + aBounds.mWidth);
			if (anOldX + aFrontOffset >= anEdge && mPosX + aFrontOffset < anEdge &&
				(!aBlocker || aPlant->mX > aBlocker->mX))
				aBlocker = aPlant;
		}
		if (aBlocker)
		{
			const Rect aBounds = aBlocker->GetPlantRect();
			mPosX = aBounds.mX + aBounds.mWidth - aFrontOffset - 24.0f;
			mX = static_cast<int>(mPosX);
			mOnHighGround = aBlocker->IsOnHighGround();
			mKnockbackDrawOffset = 12.0f;
			mKnockbackStartTick = mBoard->mEffectCounter;
			LandThrownZombie();
			ApplyPlantStun(ActiveGameConfig::Int("gargantuar_throw.tallnut_intercept_stun_ticks",
				125, 0, MaxTallnutThrowStunTicks), false);
			return;
		}
	}

	const int aCol = mBoard->PixelToGridXKeepOnBoard(mPosX + mZombieRect.mX + mZombieRect.mWidth * 0.5f, mPosY);
	const bool aHighGround = mBoard->mGridSquareType[aCol][mRow] == GRIDSQUARE_HIGH_GROUND;
	if (mAltitude > (aHighGround ? HIGH_GROUND_HEIGHT : 0.0f))
	{
		TryImpAirPickupGroundArmor();
		return;
	}
	if (UmbrellaWear::Bounce(mBoard->FindUmbrellaPlant(aCol, mRow), *this, ZombieBounceSource::Umbrella))
		return;
	TryImpAirPickupGroundArmor();
	mOnHighGround = aHighGround;
	LandThrownZombie();
}

void Zombie::UpdateZombiePeaHead()
{
	if (!mHasHead)
		return;

	if (mPhaseCounter == 35)
	{
		Reanimation* aHeadReanim = mApp->ReanimationGet(mSpecialHeadReanimID);
		aHeadReanim->PlayReanim("anim_shooting", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 35.0f);
	}
	else if (mPhaseCounter == 0)
	{
		Reanimation* aHeadReanim = mApp->ReanimationGet(mSpecialHeadReanimID);
		aHeadReanim->PlayReanim("anim_head_idle", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 15.0f);
		mApp->PlayFoley(FoleyType::FOLEY_THROW);

		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		int aTrackIndex = aBodyReanim->FindTrackIndex("anim_head1");
		ReanimatorTransform aTransform;
		aBodyReanim->GetCurrentTransform(aTrackIndex, &aTransform);

		float aOriginX = mPosX + aTransform.mTransX - 9.0f;
		float aOriginY = mPosY + aTransform.mTransY + 6.0f - mAltitude;
#ifdef DO_FIX_BUGS
		if (mMindControlled)  // hypnotized: fire a friendly pea instead
		{
			aOriginX += 90.0f * mScaleZombie;
			Projectile* aProjectile = mBoard->AddProjectile(aOriginX, aOriginY, mRenderOrder, mRow,
				ProjectileType::PROJECTILE_PEA, RelayHypnotizedAttackSource());
			if (!aProjectile)
				return;
			aProjectile->mSourceSeat = mCharmOwnerSeat;
			aProjectile->mDamageRangeFlags = 1;
		}
		else
		{
			Projectile* aProjectile = mBoard->AddProjectile(aOriginX, aOriginY, mRenderOrder, mRow, ProjectileType::PROJECTILE_ZOMBIE_PEA);
			if (!aProjectile)
				return;
			aProjectile->mMotionType = ProjectileMotion::MOTION_BACKWARDS;
		}
#else
		Projectile* aProjectile = mBoard->AddProjectile(aOriginX, aOriginY, mRenderOrder, mRow, ProjectileType::PROJECTILE_ZOMBIE_PEA);
		if (!aProjectile)
			return;
		aProjectile->mMotionType = ProjectileMotion::MOTION_BACKWARDS;
#endif

		mPhaseCounter = 150;
	}
}

void Zombie::BurnRow(int theRow)
{
	for (const ZombieID anId : mBoard->SnapshotZombieIds())
	{
		Zombie* aZombie = mBoard->ZombieTryToGet(anId);
		if (!aZombie || aZombie->mDead)
			continue;
		if ((aZombie->mZombieType == ZombieType::ZOMBIE_BOSS || aZombie->mRow == theRow) && aZombie->EffectedByDamage(127))
		{
			aZombie->ApplyBurn(1800, SEED_HYPNOSHROOM, DamageTag::Fire, 18U,
				ZombieElementComponent::LargeFireHitPercent, mCharmOwnerSeat >= 0 ? mCharmOwnerSeat : mHypnoOwnerPlayerId,
				-1, nullptr, nullptr, mBoard->ZombieGetID(this));
		}
	}

	for (GridItem* aGridItem : mBoard->mGridItems)
	{
		if (aGridItem->mDead)
			continue;
		if (aGridItem->mGridY == theRow && aGridItem->mGridItemType == GridItemType::GRIDITEM_LADDER)
		{
			aGridItem->GridItemDie();
		}
	}

	Zombie* aBossZombie = mBoard->GetBossZombie();
	if (aBossZombie)
	{
		aBossZombie->BossDestroyIceballInRow(theRow);
	}
}

void Zombie::UpdateZombieJalapenoHead()
{
	if (!mHasHead)
		return;

	if (mPhaseCounter == 0)
	{
		mApp->PlayFoley(FoleyType::FOLEY_JALAPENO_IGNITE);
		mApp->PlayFoley(FoleyType::FOLEY_JUICY);
		mBoard->DoFwoosh(mRow);
		mBoard->ShakeBoard(3, -4);

		if (mMindControlled)
		{
			BurnRow(mRow);
		}
		else
			mBoard->KillAllPlantsInRow(mRow, this);
		DieNoLoot();
	}
}

void Zombie::UpdateZombieGatlingHead()
{
	if (!mHasHead)
		return;

	if (mPhaseCounter == 100)
	{
		Reanimation* aHeadReanim = mApp->ReanimationGet(mSpecialHeadReanimID);
		aHeadReanim->PlayReanim("anim_shooting", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 38.0f);
	}
	else if (mPhaseCounter == 18 || mPhaseCounter == 35 || mPhaseCounter == 51 || mPhaseCounter == 68)
	{
		mApp->PlayFoley(FoleyType::FOLEY_THROW);

		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		int aTrackIndex = aBodyReanim->FindTrackIndex("anim_head1");
		ReanimatorTransform aTransform;
		aBodyReanim->GetCurrentTransform(aTrackIndex, &aTransform);

		float aOriginX = mPosX + aTransform.mTransX - 9.0f;
		float aOriginY = mPosY + aTransform.mTransY + 6.0f;
#ifdef DO_FIX_BUGS
		if (mMindControlled)  // hypnotized: fire a friendly pea instead
		{
			aOriginX += 90.0f * mScaleZombie;
			Projectile* aProjectile = mBoard->AddProjectile(aOriginX, aOriginY, mRenderOrder, mRow,
				ProjectileType::PROJECTILE_PEA, RelayHypnotizedAttackSource());
			if (!aProjectile)
				return;
			aProjectile->mSourceSeat = mCharmOwnerSeat;
			aProjectile->mDamageRangeFlags = 1;
		}
		else
		{
			Projectile* aProjectile = mBoard->AddProjectile(aOriginX, aOriginY, mRenderOrder, mRow, ProjectileType::PROJECTILE_ZOMBIE_PEA);
			if (!aProjectile)
				return;
			aProjectile->mMotionType = ProjectileMotion::MOTION_BACKWARDS;
		}
#else
		Projectile* aProjectile = mBoard->AddProjectile(aOriginX, aOriginY, mRenderOrder, mRow, ProjectileType::PROJECTILE_ZOMBIE_PEA);
		if (!aProjectile)
			return;
		aProjectile->mMotionType = ProjectileMotion::MOTION_BACKWARDS;
#endif
	}
	else if (mPhaseCounter == 0)
	{
		Reanimation* aHeadReanim = mApp->ReanimationGet(mSpecialHeadReanimID);
		aHeadReanim->PlayReanim("anim_head_idle", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 15.0f);
		mPhaseCounter = 150;
	}
}

void Zombie::UpdateZombieSquashHead()
{
	if (mHasHead && mIsEating && mZombiePhase == ZombiePhase::PHASE_SQUASH_PRE_LAUNCH)
	{
		StopEating();
		PlayZombieReanim("anim_idle", ReanimLoopType::REANIM_LOOP, 20, 12.0f);
		mHasHead = false;

		Reanimation* aHeadReanim = mApp->ReanimationGet(mSpecialHeadReanimID);
		aHeadReanim->PlayReanim("anim_jumpup", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 24.0f);
		aHeadReanim->mRenderOrder = mRenderOrder + 1;
		aHeadReanim->SetPosition(mPosX + 6.0f, mPosY - 21.0f);

		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		ReanimatorTrackInstance* aTrackInstance = aBodyReanim->GetTrackInstanceByName("anim_head1");
		AttachmentDetach(aTrackInstance->mAttachmentID);
		aHeadReanim->OverrideScale(0.75f, 0.75f);
		aHeadReanim->mOverlayMatrix.m10 = 0.0f;

		mZombiePhase = ZombiePhase::PHASE_SQUASH_RISING;
		mPhaseCounter = 95;
	}

	if (mZombiePhase == ZombiePhase::PHASE_SQUASH_RISING)
	{
		int aDestX = mBoard->GridToPixelX(mBoard->PixelToGridXKeepOnBoard(mX, mY), mRow);
#ifdef DO_FIX_BUGS
		if (mMindControlled)
		{
			Zombie* aZombie = FindZombieTarget();
			if (aZombie)
			{
				aDestX = aZombie->ZombieTargetLeadX(0.0f);
			}
			else
			{
				aDestX += 90.0f * mScaleZombie;
			}
		}
#endif
		int aPosX = PvzpAnimateCurve(50, 20, mPhaseCounter, 0, aDestX - mPosX, PvzpCurves::CURVE_EASE_IN_OUT);
		int aPosY = PvzpAnimateCurve(50, 20, mPhaseCounter, 0, -20, PvzpCurves::CURVE_EASE_IN_OUT);

		Reanimation* aHeadReanim = mApp->ReanimationGet(mSpecialHeadReanimID);
		aHeadReanim->SetPosition(mPosX + aPosX + 6.0f, mPosY + aPosY - 21.0f);

		if (mPhaseCounter == 0)
		{
			aHeadReanim = mApp->ReanimationGet(mSpecialHeadReanimID);
			aHeadReanim->PlayReanim("anim_jumpdown", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 0, 60.0f);
			mZombiePhase = ZombiePhase::PHASE_SQUASH_FALLING;
			mPhaseCounter = 10;
		}
	}

	if (mZombiePhase == ZombiePhase::PHASE_SQUASH_FALLING)
	{
		int aPosY = PvzpAnimateCurve(10, 0, mPhaseCounter, -20, 74, PvzpCurves::CURVE_LINEAR);
		int aDestX = mBoard->GridToPixelX(mBoard->PixelToGridXKeepOnBoard(mX, mY), mRow);
#ifdef DO_FIX_BUGS
		if (mMindControlled)
		{
			Zombie* aZombie = FindZombieTarget();
			if (aZombie)
			{
				aDestX = aZombie->ZombieTargetLeadX(0.0f);
			}
			else
			{
				aDestX += 90.0f * mScaleZombie;
			}
		}
#endif

		Reanimation* aHeadReanim = mApp->ReanimationGet(mSpecialHeadReanimID);
		aHeadReanim->SetPosition(mPosX + 6.0f + aDestX - mPosX, mPosY - 21.0f + aPosY);

		if (mPhaseCounter == 2)
		{
#ifdef DO_FIX_BUGS
			if (mMindControlled)  // hypnotized: squash zombies instead
			{
				Rect aAttackRect(aDestX - 73, mPosY + 4, 65, 90);  // rect values not verified, TBD

				for (const ZombieID anId : mBoard->SnapshotZombieIds())
				{
					Zombie* aZombie = mBoard->ZombieTryToGet(anId);
					if (!aZombie || aZombie->mDead)
						continue;
					if ((aZombie->mRow == mRow || aZombie->mZombieType == ZombieType::ZOMBIE_BOSS) && aZombie->EffectedByDamage(13U))
					{
						Rect aZombieRect = aZombie->GetZombieRect();
						if (GetRectOverlap(aAttackRect, aZombieRect) > (aZombie->mZombieType == ZombieType::ZOMBIE_FOOTBALL ? -20 : 0))
						{
							aZombie->TakeDamage(1800, 18U | (1U << DamageFlags::DAMAGE_BYPASSES_GLOBAL_DR), RelayHypnotizedAttackSource(), DamageTag::Normal, mCharmOwnerSeat);
						if (aZombie->mBodyHealth <= 0 || aZombie->IsDeadOrDying())
							aZombie->mLastZombieAttackerID = mBoard->ZombieGetID(this);
						}
					}
				}
			}
			else
			{
				SquishAllInSquare(mBoard->PixelToGridXKeepOnBoard(mX, mY), mRow, ZombieAttackType::ATTACKTYPE_CHEW);
			}
#else
			SquishAllInSquare(mBoard->PixelToGridXKeepOnBoard(mX, mY), mRow, ZombieAttackType::ATTACKTYPE_CHEW);
#endif
		}

		if (mPhaseCounter == 0)
		{
			mZombiePhase = ZombiePhase::PHASE_SQUASH_DONE_FALLING;
			mPhaseCounter = 100;

			mBoard->ShakeBoard(1, 4);
			mApp->PlayFoley(FoleyType::FOLEY_THUMP);
		}
	}

	if (mZombiePhase == ZombiePhase::PHASE_SQUASH_DONE_FALLING && mPhaseCounter == 0)
	{
		Reanimation* aHeadReanim = mApp->ReanimationGet(mSpecialHeadReanimID);
		aHeadReanim->ReanimationDie();
		mSpecialHeadReanimID = ReanimationID::REANIMATIONID_NULL;

		TakeDamage(1800, 9U | (1U << DamageFlags::DAMAGE_BYPASSES_GLOBAL_DR));
	}
}

void Zombie::BobsledCrash()
{
	if (mHelmType == HELMTYPE_BOBSLED)
	{
		mHelmType = HELMTYPE_NONE;
		mHelmHealth = mHelmMaxHealth = 0;
	}
	mAltitude = 0.0f;
	mZombieRect = Rect(36, 0, 42, 115);
	mZombiePhase = ZombiePhase::PHASE_BOBSLED_CRASHING;
	mPhaseCounter = BOBSLED_CRASH_TIME;
	StartWalkAnim(0);

	Reanimation* aLeaderReanim = mApp->ReanimationTryToGet(mBodyReanimID);
	for (int i = 0; i < NUM_BOBSLED_FOLLOWERS; i++)
	{
		Zombie* aFollowerZombie = mBoard->ZombieTryToGet(mFollowerZombieID[i]);
		if (!aFollowerZombie || aFollowerZombie->IsDeadOrDying())
			continue;
		aFollowerZombie->mZombiePhase = ZombiePhase::PHASE_BOBSLED_CRASHING;
		aFollowerZombie->mPhaseCounter = BOBSLED_CRASH_TIME;
		aFollowerZombie->mPosY = GetPosYBasedOnRow(mRow);
		aFollowerZombie->mAltitude = 0.0f;
		aFollowerZombie->StartWalkAnim(0);

		aFollowerZombie->mVelX = mVelX;
		if (auto* aFollowerReanim = mApp->ReanimationTryToGet(aFollowerZombie->mBodyReanimID))
		{
			aFollowerReanim->mAnimTime = RandRangeFloat(0.0f, 1.0f);
			if (aLeaderReanim && !aFollowerZombie->IsImmobilizied())
				aFollowerReanim->mAnimRate = aLeaderReanim->mAnimRate;
		}
	}
}

void Zombie::UpdateZombieBobsled()
{
	if (mZombiePhase == ZombiePhase::PHASE_BOBSLED_CRASHING)
	{
		// The leader completes the crash for all attached riders. Detached riders
		// (for example after Jalapeno) complete their own crash.
		if (mPhaseCounter != 0 || mBoard->ZombieTryToGet(mRelatedZombieID))
			return;

		mRelatedZombieID = ZombieID::ZOMBIEID_NULL;
		mZombiePhase = ZombiePhase::PHASE_ZOMBIE_NORMAL;
		for (int i = 0; i < NUM_BOBSLED_FOLLOWERS; ++i)
		{
			auto* aRider = mBoard->ZombieTryToGet(mFollowerZombieID[i]);
			mFollowerZombieID[i] = ZombieID::ZOMBIEID_NULL;
			if (!aRider)
				continue;
			aRider->mRelatedZombieID = ZombieID::ZOMBIEID_NULL;
			if (aRider->IsDeadOrDying())
				continue;
			aRider->mZombiePhase = ZombiePhase::PHASE_ZOMBIE_NORMAL;
			aRider->mPhaseCounter = 0;
			aRider->PickRandomSpeed();
		}
		PickRandomSpeed();
		return;
	}

	if (mZombiePhase != ZombiePhase::PHASE_BOBSLED_SLIDING &&
		mZombiePhase != ZombiePhase::PHASE_BOBSLED_BOARDING)
		return;

	const int aPosition = GetBobsledPosition();
	const bool aSnowSkating = mBoard->HasSnowSkating();
	if (aPosition == 0)
	{
		if (mHelmType != HELMTYPE_BOBSLED || mHelmHealth <= 0 || (aSnowSkating && mPosX < 135.0f))
		{
			BobsledCrash();
			return;
		}

		if (!mMindControlled)
		{
			// The long sled hitbox covers the riders, but only the front can strike a plant.
			Rect aFront = GetZombieRect();
			const int aFrontWidth = std::min(aFront.mWidth, LAWN_TILE_WIDTH / 2);
			if (IsWalkingBackwards())
				aFront.mX += aFront.mWidth - aFrontWidth;
			aFront.mWidth = aFrontWidth;
			for (Plant* aPlant : mBoard->mPlants)
			{
				if (aPlant->mRow == mRow && !aPlant->NotOnGround() && aPlant->IsOnHighGround() == mOnHighGround &&
					GetRectOverlap(aFront, aPlant->GetPlantRect()) > 0)
				{
					BobsledCrash();
					return;
				}
			}
		}
	}

	if (mZombiePhase == ZombiePhase::PHASE_BOBSLED_SLIDING)
	{
		if (mPhaseCounter == 0)
		{
			mZombiePhase = ZombiePhase::PHASE_BOBSLED_BOARDING;
			PlayZombieReanim("anim_jump", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 0, 20.0f);
		}
	}
	else
	{
		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		int aCounter = aBodyReanim->mAnimTime * 50.0f;
		if (aPosition == 1 || aPosition == 3)
		{
			mAltitude = PvzpAnimateCurveFloat(0, 50, aCounter, 8.0f, 18.0f, PvzpCurves::CURVE_LINEAR);
		}
		else
		{
			mAltitude = PvzpAnimateCurveFloat(0, 50, aCounter, -9.0f, 18.0f, PvzpCurves::CURVE_LINEAR);
		}
	}

	if (aSnowSkating)
		return;

	mBoard->mIceTimer[mRow] = std::max(500, mBoard->mIceTimer[mRow]);
	const int aSledCol = mBoard->PixelToGridX(static_cast<int>(mPosX + 10.0f), mY);
	const bool aMeltedTile = aSledCol >= 0 && aSledCol < MAX_GRID_SIZE_X &&
		(mBoard->mMeltedIceColumns[mRow] & (1 << aSledCol));
	if (aPosition == 0 && (mPosX + 10.0f < mBoard->mIceMinX[mRow] || aMeltedTile))
	{
		TakeDamage(6, 8U);
	}
}

void Zombie::DiggerLoseAxe()
{
	if (mZombiePhase == ZombiePhase::PHASE_DIGGER_TUNNELING)
	{
		mZombiePhase = ZombiePhase::PHASE_DIGGER_TUNNELING_PAUSE_WITHOUT_AXE;
		mPhaseCounter = 200;
		SetAnimRate(0.0f);
		UpdateAnimSpeed();
		AttachmentDetachCrossFadeParticleType(mAttachmentID, ParticleEffect::PARTICLE_DIGGER_TUNNEL, nullptr);
		StopZombieSound();
	}

	mHasObject = false;
	ReanimShowTrack("Zombie_digger_pickaxe", RENDER_GROUP_HIDDEN);
	ReanimShowTrack("Zombie_digger_dirt", RENDER_GROUP_HIDDEN);
}

void Zombie::UpdateZombieDigger()
{
	if (mZombiePhase == ZombiePhase::PHASE_DIGGER_TUNNELING)
	{
		if (mPosX < 10.0f)
		{
			mAltitude = -120.0f;
			mZombiePhase = ZombiePhase::PHASE_DIGGER_RISING;
			mPhaseCounter = 130;
			PlayZombieReanim("anim_drill", ReanimLoopType::REANIM_LOOP, 0, 20.0f);

			mApp->PlayFoley(FoleyType::FOLEY_DIRT_RISE);
			mApp->PlayFoley(FoleyType::FOLEY_WAKEUP);
			AttachmentDetachCrossFadeParticleType(mAttachmentID, ParticleEffect::PARTICLE_DIGGER_TUNNEL, nullptr);
			StopZombieSound();

			mApp->AddPvzpParticle(mPosX + 60.0f, mPosY + 118.0f, mRenderOrder + 1, ParticleEffect::PARTICLE_DIGGER_RISE);
			if (Reanimation* aDirtReanim = mApp->AddReanimation(mPosX + 13.0f, mPosY + 97.0f, mRenderOrder + 1, ReanimationType::REANIM_DIGGER_DIRT))
				aDirtReanim->mAnimRate = 24.0f;
		}
	}
	else if (mZombiePhase == ZombiePhase::PHASE_DIGGER_RISING)
	{
		if (mPhaseCounter > 40)
		{
			mAltitude = PvzpAnimateCurve(130, 40, mPhaseCounter, -120, 20, PvzpCurves::CURVE_EASE_OUT);
		}
		else
		{
			mAltitude = PvzpAnimateCurve(30, 0, mPhaseCounter, 20, 0, PvzpCurves::CURVE_EASE_IN);
		}

		if (mPhaseCounter == 30)
		{
			PlayZombieReanim("anim_landing", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 0, 12.0f);
		}

		if (mPhaseCounter == 0)
		{
			mAltitude = 0.0f;
			mZombiePhase = PHASE_DIGGER_WALKING;
			StartWalkAnim(20);
			Plant* aPlant = mMindControlled ? nullptr : mBoard->GetTopPlantAt(0, mRow, TOPPLANT_EATING_ORDER);
			if (aPlant && CanTargetPlant(aPlant, ATTACKTYPE_CHEW))
			{
				const Rect aPlantRect = aPlant->GetPlantRect();
				const Rect aBiteRect = GetZombieAttackRect();
				if (GetRectOverlap(aPlantRect, aBiteRect) < 20)
				{
					mPosX += aPlantRect.mX - aBiteRect.mX;
					mX = static_cast<int>(mPosX);
				}
				StartEating();
			}
			else if (mMindControlled && FindZombieTarget())
				StartEating();
		}
	}
	else if (mZombiePhase == ZombiePhase::PHASE_DIGGER_TUNNELING_PAUSE_WITHOUT_AXE)
	{
		if (mPhaseCounter == 150)
		{
			AddAttachedReanim(23, 93, ReanimationType::REANIM_ZOMBIE_SURPRISE);
		}

		if (mPhaseCounter == 0)
		{
			mAltitude = -120.f;
			mZombiePhase = ZombiePhase::PHASE_DIGGER_RISE_WITHOUT_AXE;
			mPhaseCounter = 130;
			PlayZombieReanim("anim_landing", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 0, 0.0f);

			mApp->PlayFoley(FoleyType::FOLEY_DIRT_RISE);
			mApp->AddPvzpParticle(mPosX + 60.0f, mPosY + 118.0f, mRenderOrder + 1, ParticleEffect::PARTICLE_DIGGER_RISE);
			if (Reanimation* aDirtReanim = mApp->AddReanimation(mPosX + 13.0f, mPosY + 97.0f, mRenderOrder + 1, ReanimationType::REANIM_DIGGER_DIRT))
				aDirtReanim->mAnimRate = 24.0f;
		}
	}
	else if (mZombiePhase == ZombiePhase::PHASE_DIGGER_RISE_WITHOUT_AXE)
	{
		if (mPhaseCounter > 40)
		{
			mAltitude = PvzpAnimateCurve(130, 40, mPhaseCounter, -120, 20, PvzpCurves::CURVE_EASE_OUT);
		}
		else
		{
			mAltitude = PvzpAnimateCurve(30, 0, mPhaseCounter, 20, 0, PvzpCurves::CURVE_EASE_IN);
		}

		if (mPhaseCounter == 30)
		{
			PlayZombieReanim("anim_landing", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 12.0f);
		}

		if (mPhaseCounter == 0)
		{
			mAltitude = 0.0f;
			mZombiePhase = ZombiePhase::PHASE_DIGGER_WALKING_WITHOUT_AXE;
			StartWalkAnim(20);
			if (mMindControlled ? FindZombieTarget() != nullptr : FindPlantTarget(ATTACKTYPE_CHEW) != nullptr)
				StartEating();
		}
	}
	else if (mZombiePhase == ZombiePhase::PHASE_DIGGER_STUNNED)
	{
		mZombiePhase = PHASE_DIGGER_WALKING;
		StartWalkAnim(20);
	}
}

ZombieID Zombie::SummonBackupDancer(int theRow, int thePosX)
{
	if (!mBoard->RowCanHaveZombieType(theRow, ZombieType::ZOMBIE_BACKUP_DANCER))
		return ZombieID::ZOMBIEID_NULL;

	Zombie* aZombie = mBoard->AddUnboxedZombieInRow(ZombieType::ZOMBIE_BACKUP_DANCER, theRow, Zombie::ZOMBIE_WAVE_RELAY);
	if (aZombie == nullptr)
		return ZombieID::ZOMBIEID_NULL;
	aZombie->mFromWave = mFromWave;
	aZombie->mPersonalCorruption = mPersonalCorruption;
	if (mFromWave != Zombie::ZOMBIE_WAVE_DEBUG || (mApp && mApp->mAugmentTestActive))
	{
		aZombie->ApplyRelayStageBodyHealth();
		aZombie->InitializeEnemyHexes();
	}

	aZombie->mPosX = thePosX;
	aZombie->mPosY = GetPosYBasedOnRow(theRow);
	aZombie->SetRow(theRow);
	aZombie->mX = static_cast<int>(aZombie->mPosX);
	aZombie->mY = static_cast<int>(aZombie->mPosY);

	aZombie->mAltitude = ZOMBIE_BACKUP_DANCER_RISE_HEIGHT;
	aZombie->mZombiePhase = ZombiePhase::PHASE_DANCER_RISING;
	aZombie->mPhaseCounter = 150;
	aZombie->mRelatedZombieID = mBoard->ZombieGetID(this);

	aZombie->SetAnimRate(0.0f);
	aZombie->mMindControlled = mMindControlled;
	aZombie->mCharmOwnerSeat = mMindControlled ? mCharmOwnerSeat : -1;

	int aParticleX = static_cast<int>(aZombie->mPosX) + 60;
	int aParticleY = static_cast<int>(aZombie->mPosY) + 110;
	if (aZombie->IsOnHighGround())
	{
		aParticleY -= HIGH_GROUND_HEIGHT;
	}
	int aRenderOrder = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_PARTICLE, theRow, 0);
	mApp->AddPvzpParticle(aParticleX, aParticleY, aRenderOrder, ParticleEffect::PARTICLE_DANCER_RISE);
	mApp->PlayFoley(FoleyType::FOLEY_GRAVESTONE_RUMBLE);

	return mBoard->ZombieGetID(aZombie);
}

void Zombie::SummonBackupDancers()
{
	if (!mHasHead)
		return;

	for (int i = 0; i < NUM_BACKUP_DANCERS; i++)
	{
		if (mBoard->ZombieTryToGet(mFollowerZombieID[i]) == nullptr)
		{
			int aRow = 0, aPosX = 0;
			switch (i)
			{
			case 0:     aRow = mRow - 1;    aPosX = mPosX;          break;
			case 1:     aRow = mRow + 1;    aPosX = mPosX;          break;
			case 2:     aRow = mRow;        aPosX = mPosX - 100;    break;
			case 3:     aRow = mRow;        aPosX = mPosX + 100;    break;
			default:    PVZP_ASSERT(false);                               break;
			}

			mFollowerZombieID[i] = SummonBackupDancer(aRow, aPosX);
		}
	}
}

bool Zombie::NeedsMoreBackupDancers()
{
	for (int i = 0; i < NUM_BACKUP_DANCERS; i++)
	{
		if (mBoard->ZombieTryToGet(mFollowerZombieID[i]) == nullptr)
		{
			if (i == 0 && !mBoard->RowCanHaveZombieType(mRow - 1, ZombieType::ZOMBIE_BACKUP_DANCER))
			{
				continue;
			}

			if (i == 1 && !mBoard->RowCanHaveZombieType(mRow + 1, ZombieType::ZOMBIE_BACKUP_DANCER))
			{
				continue;
			}

			return true;
		}
	}

	return false;
}

void Zombie::PlayZombieReanim(const char* theTrackName, ReanimLoopType theLoopType, int theBlendTime, float theAnimRate)
{
	Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
	if (aBodyReanim == nullptr)
		return;

	aBodyReanim->PlayReanim(theTrackName, theLoopType, theBlendTime, theAnimRate);
	if (theAnimRate != 0.0f)
	{
		mOriginalAnimRate = theAnimRate;
	}
	UpdateAnimSpeed();
}

void Zombie::UpdateZombieBackupDancer()
{
	if (mIsEating)
		return;

	if (mZombiePhase == ZombiePhase::PHASE_DANCER_RISING)
	{
		mAltitude = PvzpAnimateCurve(150, 0, mPhaseCounter, ZOMBIE_BACKUP_DANCER_RISE_HEIGHT, 0, PvzpCurves::CURVE_LINEAR);

		if (mPhaseCounter != 0)
			return;

		if (IsOnHighGround())
		{
			mAltitude = HIGH_GROUND_HEIGHT;
		}
	}

	ZombiePhase aDancerPhase = GetDancerPhase();
	if (aDancerPhase != mZombiePhase)
	{
		switch (aDancerPhase)
		{
		case ZombiePhase::PHASE_DANCER_DANCING_LEFT:
			mZombiePhase = aDancerPhase;
			PlayZombieReanim("anim_walk", ReanimLoopType::REANIM_LOOP, 10, 0.0f);
			break;

		case ZombiePhase::PHASE_DANCER_WALK_TO_RAISE:
			mZombiePhase = aDancerPhase;
			PlayZombieReanim("anim_armraise", ReanimLoopType::REANIM_LOOP, 10, 18.0f);
			mApp->ReanimationTryToGet(mBodyReanimID)->mAnimTime = 0.6f;
			break;

		case ZombiePhase::PHASE_DANCER_RAISE_LEFT_1:
		case ZombiePhase::PHASE_DANCER_RAISE_LEFT_2:
			mZombiePhase = aDancerPhase;
			PlayZombieReanim("anim_armraise", ReanimLoopType::REANIM_LOOP, 10, 18.0f);
			break;
		default:
			break;
		}
	}
}

void Zombie::UpdateZombieDancer()
{
	if (mIsEating)
		return;

	if (mSummonCounter > 0)
	{
		mSummonCounter--;
		if (mSummonCounter == 0)
		{
			if (GetDancerFrame() == 12 && mHasHead && mPosX < 700.0f)
			{
				mZombiePhase = ZombiePhase::PHASE_DANCER_SNAPPING_FINGERS_WITH_LIGHT;
				PlayZombieReanim("anim_point", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 24.0f);
			}
			else
			{
				mSummonCounter = 1;
			}
		}
	}

	if (mZombiePhase == ZombiePhase::PHASE_DANCER_DANCING_IN)
	{
		if (mHasHead && mPhaseCounter == 0)
		{
			mZombiePhase = ZombiePhase::PHASE_DANCER_SNAPPING_FINGERS;
			PlayZombieReanim("anim_point", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 24.0f);
			PickRandomSpeed();
		}
	}
	else if (mZombiePhase == ZombiePhase::PHASE_DANCER_SNAPPING_FINGERS || mZombiePhase == ZombiePhase::PHASE_DANCER_SNAPPING_FINGERS_WITH_LIGHT)
	{
		Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
		if (aBodyReanim->mLoopCount > 0)
		{
			if (mZombiePhase == ZombiePhase::PHASE_DANCER_SNAPPING_FINGERS && mBoard->CountZombiesOnScreen() <= 15)
			{
				mApp->PlayFoley(FoleyType::FOLEY_DANCER);
			}

			SummonBackupDancers();
			mZombiePhase = ZombiePhase::PHASE_DANCER_SNAPPING_FINGERS_HOLD;
			mPhaseCounter = 200;
		}
	}
	else
	{
		if (mZombiePhase == ZombiePhase::PHASE_DANCER_SNAPPING_FINGERS_HOLD)
		{
			if (mPhaseCounter != 0)
				return;

			mZombiePhase = ZombiePhase::PHASE_DANCER_DANCING_LEFT;
			PlayZombieReanim("anim_walk", ReanimLoopType::REANIM_LOOP, 20, 0.0f);
		}

		ZombiePhase aDancerPhase = GetDancerPhase();
		if (aDancerPhase != mZombiePhase)
		{
			switch (aDancerPhase)
			{
			case ZombiePhase::PHASE_DANCER_DANCING_LEFT:
				mZombiePhase = aDancerPhase;
				PlayZombieReanim("anim_walk", ReanimLoopType::REANIM_LOOP, 10, 0.0f);
				break;

			case ZombiePhase::PHASE_DANCER_WALK_TO_RAISE:
				mZombiePhase = aDancerPhase;
				PlayZombieReanim("anim_armraise", ReanimLoopType::REANIM_LOOP, 10, 18.0f);
				mApp->ReanimationTryToGet(mBodyReanimID)->mAnimTime = 0.6f;
				break;

			case ZombiePhase::PHASE_DANCER_RAISE_LEFT_1:
			case ZombiePhase::PHASE_DANCER_RAISE_LEFT_2:
				mZombiePhase = aDancerPhase;
				PlayZombieReanim("anim_armraise", ReanimLoopType::REANIM_LOOP, 10, 18.0f);
				break;
			default:
				break;
			}
		}

		if (mHasHead && mSummonCounter == 0 && NeedsMoreBackupDancers())
		{
			mSummonCounter = 100;
		}
	}
}

void Zombie::UpdateZombieRiseFromGrave()
{
	if (mInPool)
	{
		mAltitude = PvzpAnimateCurve(50, 0, mPhaseCounter, -150, -40, PvzpCurves::CURVE_LINEAR) * mScaleZombie;
	}
	else
	{
		mAltitude = PvzpAnimateCurve(50, 0, mPhaseCounter, -200, 0, PvzpCurves::CURVE_LINEAR);
	}

	if (mPhaseCounter == 0)
	{
		mZombiePhase = ZombiePhase::PHASE_ZOMBIE_NORMAL;

		if (IsOnHighGround())
		{
			mAltitude = HIGH_GROUND_HEIGHT;
		}

		if (mInPool)
		{
			ReanimIgnoreClipRect("Zombie_duckytube", true);
			ReanimIgnoreClipRect("Zombie_whitewater", true);
			ReanimIgnoreClipRect("Zombie_outerarm_hand", true);
			ReanimIgnoreClipRect("Zombie_innerarm3", true);
		}
	}
}

void Zombie::DragUnder()
{
	mZombieHeight = ZombieHeight::HEIGHT_DRAGGED_UNDER;
	StopEating();
	ReanimReenableClipping();
}

bool Zombie::ZombiquariumFindClosestBrain()
{
	if (mBoard->HasLevelAwardDropped() || mBodyHealth > 150)
		return false;

	GridItem* aBrainClosest = nullptr;
	float aDistanceClosest = 0.0f;
	for (GridItem* aGridItem : mBoard->mGridItems)
	{
		if (aGridItem->mDead)
			continue;
		if (aGridItem->mGridItemType == GridItemType::GRIDITEM_BRAIN && aGridItem->mGridItemCounter >= 15)
		{
			float aDistance = Distance2D(aGridItem->mPosX + 15.0f, aGridItem->mPosY + 15.0f, mPosX + 50.0f, mPosY + 40.0f);
			if (aBrainClosest == nullptr || aDistance < aDistanceClosest)
			{
				aDistanceClosest = aDistance;
				aBrainClosest = aGridItem;
			}
		}
	}

	if (aBrainClosest)
	{
		if (aDistanceClosest < 50.0f)
		{
			aBrainClosest->GridItemDie();
			mApp->PlayFoley(FoleyType::FOLEY_SLURP);

			mBodyHealth += 200;
			mBodyHealth = std::min(mBodyHealth, mBodyMaxHealth);

			PlayZombieReanim("anim_aquarium_bite", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 10, 24.0f);
			mZombiePhase = ZombiePhase::PHASE_ZOMBIQUARIUM_BITE;
			mPhaseCounter = 200;
			return false;
		}

		float aRangeY = aBrainClosest->mPosY + 15.0f - (mPosY + 40.0f);
		float aRangeX = aBrainClosest->mPosX + 15.0f - (mPosX + 50.0f);
		mVelZ = atan2(aRangeY, aRangeX);
		if (mVelZ < 0.0f)
		{
			mVelZ += PI * 2;
		}

		mZombiePhase = ZombiePhase::PHASE_ZOMBIQUARIUM_ACCEL;
		return true;
	}

	return false;
}

void Zombie::UpdateZombiquarium()
{
	if (IsDeadOrDying())
		return;

	//float& num2 = mVelX; // unused
	Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
	if (mZombiePhase == ZombiePhase::PHASE_ZOMBIQUARIUM_BITE)
	{
		if (aBodyReanim->mLoopCount > 0)
		{
			float aAnimRate = RandRangeFloat(8.0f, 10.0f);
			PlayZombieReanim("anim_aquarium_swim", ReanimLoopType::REANIM_LOOP, 20, aAnimRate);

			mZombiePhase = ZombiePhase::PHASE_ZOMBIQUARIUM_DRIFT;
			mPhaseCounter = 100;
		}
	}
	else if (!ZombiquariumFindClosestBrain() && mPhaseCounter == 0)
	{
		int aPhaseHit = Rand(7);
		if (aPhaseHit <= 4)
		{
			mZombiePhase = ZombiePhase::PHASE_ZOMBIQUARIUM_ACCEL;
			mVelZ = RandRangeFloat(0.0f, PI * 2);
			mPhaseCounter = RandRangeInt(300, 1000);
			aBodyReanim->mAnimRate = RandRangeFloat(15.0f, 20.0f);
		}
		//else if (aPhaseHit == 4)
		//{
		//    mZombiePhase = ZombiePhase::PHASE_ZOMBIQUARIUM_DRIFT;
		//    mVelZ = PI * 1.5f;
		//    mPhaseCounter = RandRangeInt(300, 1000);
		//    aBodyReanim->mAnimRate = RandRangeFloat(8.0f, 10.0f);
		//}
		else if (aPhaseHit == 5)
		{
			mZombiePhase = ZombiePhase::PHASE_ZOMBIQUARIUM_BACK_AND_FORTH;
			mVelZ = 0.0f;
			mPhaseCounter = RandRangeInt(300, 1000);
			aBodyReanim->mAnimRate = RandRangeFloat(15.0f, 20.0f);
		}
		else
		{
			mZombiePhase = ZombiePhase::PHASE_ZOMBIQUARIUM_BACK_AND_FORTH;
			mVelZ = PI;
			mPhaseCounter = RandRangeInt(300, 1000);
			aBodyReanim->mAnimRate = RandRangeFloat(15.0f, 20.0f);
		}
	}

	float aVelX = cos(mVelZ);
	float aVelY = sin(mVelZ);
	bool aIsOutOfBounds = false;
	if (mPosX < 0.0f && aVelX < 0.0f)
	{
		aIsOutOfBounds = true;
	}
	else if (mPosX > 680.0f && aVelX > 0.0f)
	{
		aIsOutOfBounds = true;
	}
	else if (mPosY < 100.0f && aVelY < 0.0f)
	{
		aIsOutOfBounds = true;
	}
	else if (mPosY > 400.0f && aVelY > 0.0f)
	{
		aIsOutOfBounds = true;
	}

	float aMaxSpeed = 0.5f;
	if (aIsOutOfBounds)
	{
		aMaxSpeed = mVelX * 0.3f;
		mPhaseCounter = std::min(100, mPhaseCounter);
	}
	else if (mZombiePhase == ZombiePhase::PHASE_ZOMBIQUARIUM_ACCEL)
	{
		aMaxSpeed = 0.5f;
	}
	else if (mZombiePhase == ZombiePhase::PHASE_ZOMBIQUARIUM_BACK_AND_FORTH)
	{
		if (mPosX < 200.0f && aVelX < 0.0f)
		{
			mVelZ = 0.0f;
		}

		if (mPosX > 550.0f && aVelX > 0.0f)
		{
			mVelZ = PI;
		}

		aMaxSpeed = 0.3f;
	}
	else if (mZombiePhase == ZombiePhase::PHASE_ZOMBIQUARIUM_DRIFT || mZombiePhase == ZombiePhase::PHASE_ZOMBIQUARIUM_BITE)
	{
		aMaxSpeed = 0.05f;
	}

	mVelX = std::min(aMaxSpeed, mVelX + 0.01f);
	aVelX *= mVelX;
	aVelY *= mVelX;
	mPosX += aVelX;
	mPosY += aVelY;

	if (!mBoard->HasLevelAwardDropped())
	{
		if (mSummonCounter > 0)
		{
			mSummonCounter--;
			if (mSummonCounter == 0)
			{
				mApp->PlayFoley(FoleyType::FOLEY_SPAWN_SUN);
				mBoard->AddCoin(mX + 50, mY + 40, CoinType::COIN_SUN, CoinMotion::COIN_MOTION_FROM_PLANT);
				mSummonCounter = RandRangeInt(1000, 1500);
			}
		}

		if (mZombieAge % 100 == 0)
		{
			TakeDamage(10, 8U);
			if (IsDeadOrDying())
			{
				mApp->PlaySample(SOUND_ZOMBAQUARIUM_DIE);
			}
		}
	}
}

void Zombie::UpdateZombiePool()
{
	if (mZombieHeight == ZombieHeight::HEIGHT_OUT_OF_POOL)
	{
		mAltitude++;
		if (mZombieType == ZombieType::ZOMBIE_SNORKEL)
		{
			mAltitude++;
		}

		if (mAltitude >= 0.0f)
		{
			mAltitude = 0.0f;
			mZombieHeight = ZombieHeight::HEIGHT_ZOMBIE_NORMAL;
			mInPool = false;
		}
	}
	else if (mZombieHeight == ZombieHeight::HEIGHT_IN_TO_POOL)
	{
		mAltitude--;
		int aDepth = -40 * mScaleZombie;
		if (mAltitude <= aDepth)
		{
			mAltitude = aDepth;
			mZombieHeight = ZombieHeight::HEIGHT_ZOMBIE_NORMAL;
			StartWalkAnim(0);
		}
	}
	else if (mZombieHeight == ZombieHeight::HEIGHT_DRAGGED_UNDER)
	{
		mAltitude--;
	}
}

void Zombie::UpdateZombieHighGround()
{
	if (mZombieType == ZombieType::ZOMBIE_POGO)
		return;

	if (mZombieHeight == ZombieHeight::HEIGHT_UP_TO_HIGH_GROUND)
	{
		mAltitude++;
		if (mAltitude >= HIGH_GROUND_HEIGHT)
		{
			mAltitude = HIGH_GROUND_HEIGHT;
			mZombieHeight = ZombieHeight::HEIGHT_ZOMBIE_NORMAL;
		}
	}
	else if (mZombieHeight == ZombieHeight::HEIGHT_DOWN_OFF_HIGH_GROUND)
	{
		mAltitude--;
		if (mAltitude <= 0.0f)
		{
			mAltitude = 0.0f;
			mZombieHeight = ZombieHeight::HEIGHT_ZOMBIE_NORMAL;
			mOnHighGround = false;
		}
	}
}

void Zombie::UpdateZombieFalling()
{
	mAltitude--;
	if (mZombiePhase == ZombiePhase::PHASE_POLEVAULTER_PRE_VAULT)
	{
		mAltitude--;
	}

	int aGroundHeight = 0;
	if (IsOnHighGround())
	{
		aGroundHeight = HIGH_GROUND_HEIGHT;
	}
	if (mAltitude <= aGroundHeight)
	{
		mAltitude = aGroundHeight;
		mZombieHeight = ZombieHeight::HEIGHT_ZOMBIE_NORMAL;
	}
}

void Zombie::OverrideParticleScale(PvzpParticleSystem* aParticle)
{
	if (aParticle)
	{
		aParticle->OverrideScale(nullptr, mScaleZombie);
	}
}

void Zombie::OverrideParticleColor(PvzpParticleSystem* aParticle)
{
	if (aParticle)
	{
		if (mMindControlled)
		{
			aParticle->OverrideColor(nullptr, ZOMBIE_MINDCONTROLLED_COLOR);
			aParticle->OverrideExtraAdditiveDraw(nullptr, true);
		}
		else if (mChilledCounter > 0 || mIceTrapCounter > 0)
		{
			aParticle->OverrideColor(nullptr, Color(75, 75, 255, 255));
			aParticle->OverrideExtraAdditiveDraw(nullptr, true);
		}
	}
}

void Zombie::DropFlag()
{
	if (mZombieType != ZombieType::ZOMBIE_FLAG || !mHasObject)
		return;

	mApp->RemoveReanimation(mSpecialHeadReanimID);
	ReanimShowPrefix("anim_innerarm", RENDER_GROUP_NORMAL);
	ReanimShowTrack("Zombie_flaghand", RENDER_GROUP_HIDDEN);
	ReanimShowTrack("Zombie_innerarm_screendoor", RENDER_GROUP_HIDDEN);
	mHasObject = false;

	float aFlagPosX, aFlagPosY;
	GetTrackPosition("Zombie_flaghand", aFlagPosX, aFlagPosY);
	PvzpParticleSystem* aParticle = mApp->AddPvzpParticle(aFlagPosX + 6.0f, aFlagPosY - 45.0f, mRenderOrder + 1, ParticleEffect::PARTICLE_ZOMBIE_FLAG);
	OverrideParticleColor(aParticle);
	OverrideParticleScale(aParticle);
}

void Zombie::ApplyZombatarHead(const uint8_t* theRecord)
{
	Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
	if (!aBodyReanim)
		return;

	ReanimatorTrackInstance* aTrackInstance = aBodyReanim->GetTrackInstanceByName("anim_head1");
	aTrackInstance->mImageOverride = IMAGE_BLANK;
	aBodyReanim->AssignRenderGroupToTrack("anim_head1", RENDER_GROUP_ZOMBATAR_HEAD);
	aBodyReanim->AssignRenderGroupToPrefix("anim_head2", RENDER_GROUP_HIDDEN);
	aBodyReanim->AssignRenderGroupToPrefix("anim_hair", RENDER_GROUP_HIDDEN);
	aBodyReanim->mFrameBasePose = 0;

	Reanimation* aHeadReanim = mApp->ReanimationTryToGet(mZombatarHeadReanimID);
	if (!aHeadReanim)
	{
		aHeadReanim = mApp->AddReanimation(0.0f, 0.0f, 0, ReanimationType::REANIM_ZOMBATAR_HEAD);
		if (!aHeadReanim)
			return;
		aHeadReanim->PlayReanim("anim_head_idle", ReanimLoopType::REANIM_LOOP, 0, 15.0f);
		mZombatarHeadReanimID = mApp->ReanimationGetID(aHeadReanim);
		AttachEffect* aAttachEffect = AttachReanim(aTrackInstance->mAttachmentID, aHeadReanim, 0.0f, 0.0f);
		if (aAttachEffect)
			PvzpScaleRotateTransformMatrix(aAttachEffect->mOffset, -20.0f, -1.0f, 0.2f, 1.0f, 1.0f);
	}

	aHeadReanim->AssignRenderGroupToTrack("anim_hair", RENDER_GROUP_HIDDEN);
	aHeadReanim->AssignRenderGroupToPrefix("hats_", RENDER_GROUP_HIDDEN);
	aHeadReanim->AssignRenderGroupToPrefix("hair_", RENDER_GROUP_HIDDEN);
	aHeadReanim->AssignRenderGroupToPrefix("facialHair_", RENDER_GROUP_HIDDEN);
	aHeadReanim->AssignRenderGroupToPrefix("accessories_", RENDER_GROUP_HIDDEN);
	aHeadReanim->AssignRenderGroupToPrefix("eyeWear_", RENDER_GROUP_HIDDEN);
	aHeadReanim->AssignRenderGroupToPrefix("tidBits_", RENDER_GROUP_HIDDEN);

	struct RuntimePart
	{
		int mPartSlot;
		int mColorSlot;
		int mMaxCount;
		const char* mPrefix;
		ZombatarPage mPage;
		bool mRemapAccessory;
		bool mCompactTrackRange;
	};

	static constexpr RuntimePart aRuntimeParts[] =
	{
		{ ZOMBATAR_SLOT_HATS, ZOMBATAR_SLOT_HATS_COLOR, 14, "hats_", ZOMBATAR_PAGE_HATS, false, false },
		{ ZOMBATAR_SLOT_HAIR, ZOMBATAR_SLOT_HAIR_COLOR, 16, "hair_", ZOMBATAR_PAGE_HAIR, false, false },
		{ ZOMBATAR_SLOT_TIDBITS, ZOMBATAR_SLOT_TIDBITS_COLOR, 14, "tidBits_", ZOMBATAR_PAGE_TIDBITS, false, false },
		{ ZOMBATAR_SLOT_EYEWEAR, ZOMBATAR_SLOT_EYEWEAR_COLOR, 16, "eyeWear_", ZOMBATAR_PAGE_EYEWEAR, false, false },
		{ ZOMBATAR_SLOT_ACCESSORY, ZOMBATAR_SLOT_ACCESSORY_COLOR, 15, "accessories_", ZOMBATAR_PAGE_ACCESSORY, true, false },
		{ ZOMBATAR_SLOT_FACIAL_HAIR, ZOMBATAR_SLOT_FACIAL_HAIR_COLOR, 25, "facialHair_", ZOMBATAR_PAGE_FACIAL_HAIR, false, true }
	};

	for (const RuntimePart& aPart : aRuntimeParts)
	{
		int aPartIndex = ZombatarReadSignedRecordSlot(theRecord, aPart.mPartSlot);
		if (aPartIndex < 0 || aPartIndex >= aPart.mMaxCount)
			continue;
		int aTrackIndex = aPartIndex;
		if (aPart.mCompactTrackRange && aTrackIndex > 16)
			aTrackIndex -= aTrackIndex / 17;
		if (aPart.mRemapAccessory)
			aTrackIndex = ZombatarRemapAccessoryForRuntime(aTrackIndex);
		std::string aTrackName = ZombatarTrackName(aPart.mPrefix, aTrackIndex);

		const ZombatarPartLayout* aLayout = GetPartLayout(aPart.mPage, aPartIndex);
		const int aDrawOrder = aLayout ? aLayout->mDrawOrder : 0;
		if (aHeadReanim->TrackExists(aTrackName.c_str()))
		{
			aHeadReanim->AssignRenderGroupToTrack(aTrackName.c_str(), aDrawOrder);
			aHeadReanim->GetTrackInstanceByName(aTrackName.c_str())->mTrackColor =
				ZombatarGetColor(ZombatarReadSignedRecordSlot(theRecord, aPart.mColorSlot));
		}

		// some parts exist only as a "_line" detail track without a base track
		std::string aLineTrackName = aTrackName + "_line";
		if (aHeadReanim->TrackExists(aLineTrackName.c_str()))
			aHeadReanim->AssignRenderGroupToTrack(aLineTrackName.c_str(), aDrawOrder + 1);
	}
}

void Zombie::SetupZombatarFlagReanim(int theRecordIndex)
{
	if (theRecordIndex < 0)
		return;

	PlayerInfo* aPlayerInfo = mApp->mPlayerInfo;
	if (!aPlayerInfo || aPlayerInfo->mZombatarData.empty())
		return;

	const uint8_t* aRecord = aPlayerInfo->mZombatarData.data() + static_cast<size_t>(theRecordIndex) * ZOMBATAR_RECORD_SIZE;
	ApplyZombatarHead(aRecord);
}

void Zombie::DropPole()
{
	if (mZombieType != ZombieType::ZOMBIE_POLEVAULTER)
		return;

	ReanimShowPrefix("Zombie_polevaulter_innerarm", RENDER_GROUP_HIDDEN);
	ReanimShowPrefix("Zombie_polevaulter_innerhand", RENDER_GROUP_HIDDEN);
	ReanimShowPrefix("Zombie_polevaulter_pole", RENDER_GROUP_HIDDEN);
}

bool Zombie::CanLoseBodyParts()
{
	return
		!mIsBlindBox &&
		mZombieType != ZombieType::ZOMBIE_ZAMBONI &&
		mZombieType != ZombieType::ZOMBIE_BUNGEE &&
		mZombieType != ZombieType::ZOMBIE_CATAPULT &&
		mZombieType != ZombieType::ZOMBIE_GARGANTUAR &&
		mZombieType != ZombieType::ZOMBIE_REDEYE_GARGANTUAR &&
		mZombieType != ZombieType::ZOMBIE_BOSS &&
		mZombieHeight != ZombieHeight::HEIGHT_ZOMBIQUARIUM &&
		!IsFlying() &&
		!IsBobsledTeamWithSled();
}

void Zombie::RefreshExplorerVisualTracks()
{
	if (mZombieType != ZOMBIE_EXPLORER) return;
	auto* body = mApp->ReanimationTryToGet(mBodyReanimID);
	if (!body || body->mReanimationType != REANIM_EXPLORER || body->TrackExists("anim_head1")) return;
	ReanimShowPrefix("fx_flame_", mExplorer.lit ? RENDER_GROUP_NORMAL : RENDER_GROUP_HIDDEN);
	ReanimShowPrefix("part_outer_arm_", mHasArm ? RENDER_GROUP_NORMAL : RENDER_GROUP_HIDDEN);
	ReanimShowPrefix("part_head_", mHasHead ? RENDER_GROUP_NORMAL : RENDER_GROUP_HIDDEN);
}

void Zombie::RefreshTombRaiserVisualTracks()
{
	if (mZombieType != ZOMBIE_TOMB_RAISER) return;
	auto* body = mApp->ReanimationTryToGet(mBodyReanimID);
	if (!body || body->mReanimationType != REANIM_TOMB_RAISER || body->TrackExists("anim_head1")) return;
	ReanimShowPrefix("part_outer_arm_", mHasArm ? RENDER_GROUP_NORMAL : RENDER_GROUP_HIDDEN);
	ReanimShowPrefix("part_head_", mHasHead ? RENDER_GROUP_NORMAL : RENDER_GROUP_HIDDEN);
}

void Zombie::ExtinguishExplorer()
{
	if (mZombieType == ZOMBIE_EXPLORER && mExplorer.Extinguish())
		RefreshExplorerVisualTracks();
}

void Zombie::SetupReanimForLostHead()
{
	RefreshExplorerVisualTracks();
	RefreshTombRaiserVisualTracks();
	ReanimShowPrefix("anim_head", RENDER_GROUP_HIDDEN);
	ReanimShowPrefix("anim_hair", RENDER_GROUP_HIDDEN);
	ReanimShowPrefix("anim_tongue", RENDER_GROUP_HIDDEN);
}

void Zombie::DropHead(unsigned int theDamageFlags)
{
	if (!CanLoseBodyParts() || !mHasHead)
		return;

	if (mButteredCounter > 0)
	{
		mButteredCounter = 0;
		UpdateAnimSpeed();
	}

	// Headless zombies skip CheckIfPreyCaught, including its StopEating path.
	if ((mZombieType == ZOMBIE_EXPLORER || mZombieType == ZOMBIE_TOMB_RAISER) && mIsEating && mBodyHealth > 0 && !IsDeadOrDying())
		StopEating();
	bool aWasTombRaiserCasting = false;
	if (mZombieType == ZOMBIE_TOMB_RAISER && TombRaiserSideTable::IsCasting(*this))
	{
		aWasTombRaiserCasting = true;
		TombRaiserSideTable::CancelCast(*this);
	}
	mHasHead = false;
	SetupReanimForLostHead();
	if (aWasTombRaiserCasting && !mIsEating && mBodyHealth > 0 && !IsDeadOrDying())
		StartWalkAnim(10);
	if (UsesPlainLayeredTracks())
		RefreshLayeredArmorTracks();
	if (mZombieType == ZOMBIE_EXPLORER || mZombieType == ZOMBIE_TOMB_RAISER || TestBit(theDamageFlags, DamageFlags::DAMAGE_DOESNT_LEAVE_BODY))
	{
		return;
	}

	if (Zombie::IsZombotany(mZombieType))
	{
		mApp->ReanimationGet(mSpecialHeadReanimID)->ReanimationDie();
		mSpecialHeadReanimID = ReanimationID::REANIMATIONID_NULL;
		return;
	}

	int aRenderOrder = mRenderOrder + 1;
	ZombieDrawPosition aDrawPos;
	GetDrawPos(aDrawPos);
	float aPosX = mPosX + aDrawPos.mImageOffsetX + aDrawPos.mHeadX + 11.0f;
	float aPosY = mPosY + aDrawPos.mImageOffsetY + aDrawPos.mHeadY + aDrawPos.mBodyY + 21.0f;
	if (mBodyReanimID != ReanimationID::REANIMATIONID_NULL)
	{
		GetTrackPosition("anim_head1", aPosX, aPosY);
	}

	ParticleEffect aEffect = ParticleEffect::PARTICLE_ZOMBIE_HEAD;
	if (mZombiePhase == ZombiePhase::PHASE_ZOMBIE_MOWERED)
	{
		aEffect = ParticleEffect::PARTICLE_MOWERED_ZOMBIE_HEAD;
	}
	else if (mInPool)
	{
		aEffect = ParticleEffect::PARTICLE_ZOMBIE_HEAD_POOL;
	}
	if (mZombieType == ZombieType::ZOMBIE_DANCER)
	{
		aRenderOrder = mRenderOrder - 1;
	}
	if (mZombieType == ZombieType::ZOMBIE_NEWSPAPER)
	{
		aEffect = ParticleEffect::PARTICLE_ZOMBIE_NEWSPAPER_HEAD;
	}
	else if (mZombieType == ZombieType::ZOMBIE_POGO)
	{
		PogoBreak(theDamageFlags);
		aEffect = ParticleEffect::PARTICLE_ZOMBIE_POGO_HEAD;
	}
	else if (mZombieType == ZombieType::ZOMBIE_BALLOON)
	{
		ReanimShowPrefix("anim_hat", RENDER_GROUP_HIDDEN);
		ReanimShowPrefix("hat", RENDER_GROUP_HIDDEN);
		aEffect = ParticleEffect::PARTICLE_ZOMBIE_BALLOON_HEAD;
	}
	else if (mZombieType == ZombieType::ZOMBIE_POLEVAULTER)
	{
		DropPole();
	}
	else if (mZombieType == ZombieType::ZOMBIE_FLAG)
	{
		DropFlag();
	}

	PvzpParticleSystem* aParticle = mApp->AddPvzpParticle(aPosX, aPosY, aRenderOrder, aEffect);
	OverrideParticleColor(aParticle);
	OverrideParticleScale(aParticle);
	if (aParticle)
	{
		if (mZombieType == ZombieType::ZOMBIE_DANCER)
		{
			ReanimShowPrefix("Zombie_disco_chops", RENDER_GROUP_HIDDEN);
			ReanimShowPrefix("Zombie_disco_glasses", RENDER_GROUP_HIDDEN);
			aParticle->OverrideImage(nullptr, IMAGE_ZOMBIEDANCERHEAD);
		}
		else if (mZombieType == ZombieType::ZOMBIE_BACKUP_DANCER)
		{
			ReanimShowPrefix("Zombie_disco_chops", RENDER_GROUP_HIDDEN);
			ReanimShowPrefix("Zombie_backup_stash", RENDER_GROUP_HIDDEN);
			aParticle->OverrideImage(nullptr, IMAGE_ZOMBIEBACKUPDANCERHEAD);
			aParticle->OverrideScale(nullptr, 1.05f);
		}
		else if (mZombieType == ZombieType::ZOMBIE_BOBSLED)
		{
			aParticle->OverrideImage(nullptr, IMAGE_ZOMBIEBOBSLEDHEAD);
		}
		else if (mZombieType == ZombieType::ZOMBIE_LADDER)
		{
			aParticle->OverrideImage(nullptr, IMAGE_ZOMBIELADDERHEAD);
		}
		else if (mZombieType == ZombieType::ZOMBIE_IMP)
		{
			aParticle->OverrideImage(nullptr, IMAGE_ZOMBIEIMPHEAD);
		}
		else if (mZombieType == ZombieType::ZOMBIE_FOOTBALL)
		{
			aParticle->OverrideImage(nullptr, IMAGE_ZOMBIEFOOTBALLHEAD);
		}
		else if (mZombieType == ZombieType::ZOMBIE_POLEVAULTER)
		{
			aParticle->OverrideImage(nullptr, IMAGE_ZOMBIEPOLEVAULTERHEAD);
		}
		else if (mZombieType == ZombieType::ZOMBIE_SNORKEL)
		{
			aParticle->OverrideImage(nullptr, IMAGE_REANIM_ZOMBIE_SNORKLE_HEAD);
		}
		else if (mZombieType == ZombieType::ZOMBIE_DIGGER)
		{
			aParticle->OverrideImage(nullptr, IMAGE_ZOMBIEDIGGERHEAD);
		}
		else if (mZombieType == ZombieType::ZOMBIE_DOLPHIN_RIDER)
		{
			aParticle->OverrideImage(nullptr, IMAGE_ZOMBIEDOLPHINRIDERHEAD);
		}
		else if (mZombieType == ZombieType::ZOMBIE_YETI)
		{
			aParticle->OverrideImage(nullptr, IMAGE_ZOMBIEYETIHEAD);
		}
	}

	Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
	if (mBoard->mMustacheMode && aBodyReanim->TrackExists("Zombie_mustache"))
	{
		ReanimShowPrefix("Zombie_mustache", RENDER_GROUP_HIDDEN);

		PvzpParticleSystem* aMustacheParticle = mApp->AddPvzpParticle(aPosX, aPosY, aRenderOrder, ParticleEffect::PARTICLE_ZOMBIE_MUSTACHE);
		OverrideParticleColor(aMustacheParticle);
		OverrideParticleScale(aMustacheParticle);

		Image* aMustacheImage = aBodyReanim->GetImageOverride("Zombie_mustache");
		if (aMustacheParticle && aMustacheImage)
		{
			aMustacheParticle->OverrideImage(nullptr, aMustacheImage);
		}
	}
	if (mBoard->mFutureMode)
	{
		Image* aHeadImage = aBodyReanim->GetImageOverride("anim_head1");
		int aFrame = -1;
		if (aHeadImage)
		{
			if (aHeadImage == IMAGE_REANIM_ZOMBIE_HEAD_SUNGLASSES1)
			{
				aFrame = 0;
			}
			else if (aHeadImage == IMAGE_REANIM_ZOMBIE_HEAD_SUNGLASSES2)
			{
				aFrame = 1;
			}
			else if (aHeadImage == IMAGE_REANIM_ZOMBIE_HEAD_SUNGLASSES3)
			{
				aFrame = 2;
			}
			else if (aHeadImage == IMAGE_REANIM_ZOMBIE_HEAD_SUNGLASSES4)
			{
				aFrame = 3;
			}
		}

		if (aFrame != -1)
		{
			PvzpParticleSystem* aSunglassParticle = mApp->AddPvzpParticle(aPosX, aPosY, aRenderOrder, ParticleEffect::PARTICLE_ZOMBIE_SUNGLASS);
			OverrideParticleColor(aSunglassParticle);
			OverrideParticleScale(aSunglassParticle);
			if (aSunglassParticle)
			{
				aSunglassParticle->OverrideFrame(nullptr, aFrame);
			}
		}
	}
	if (mBoard->mPinataMode && mZombiePhase != ZombiePhase::PHASE_ZOMBIE_MOWERED)
	{
		mApp->AddPvzpParticle(aPosX, aPosY, aRenderOrder, ParticleEffect::PARTICLE_ZOMBIE_PINATA);
		OverrideParticleScale(aParticle); // Weird, TODO: test the Pinata Mode
	}

	mApp->PlayFoley(FoleyType::FOLEY_LIMBS_POP);
}

void Zombie::SetupReanimForLostArm(unsigned int theDamageFlags)
{
	if (mZombieType == ZOMBIE_EXPLORER)
	{
		RefreshExplorerVisualTracks();
		return;
	}
	if (mZombieType == ZOMBIE_TOMB_RAISER)
	{
		RefreshTombRaiserVisualTracks();
		return;
	}
	switch (mZombieType)
	{
	case ZombieType::ZOMBIE_FOOTBALL:
		ReanimShowPrefix("Zombie_football_leftarm_lower", RENDER_GROUP_HIDDEN);
		ReanimShowPrefix("Zombie_football_leftarm_hand", RENDER_GROUP_HIDDEN);
		break;
	case ZombieType::ZOMBIE_NEWSPAPER:
		ReanimShowTrack("Zombie_paper_hands", RENDER_GROUP_HIDDEN);
		ReanimShowTrack("Zombie_paper_leftarm_lower", RENDER_GROUP_HIDDEN);
		break;
	case ZombieType::ZOMBIE_POLEVAULTER:
		ReanimShowTrack("Zombie_polevaulter_outerarm_lower", RENDER_GROUP_HIDDEN);
		ReanimShowTrack("Zombie_outerarm_hand", RENDER_GROUP_HIDDEN);
		break;
	case ZombieType::ZOMBIE_DANCER:
		ReanimShowTrack("Zombie_disco_outerarm_lower", RENDER_GROUP_HIDDEN);
		ReanimShowTrack("Zombie_disco_outerhand_point", RENDER_GROUP_HIDDEN);
		ReanimShowTrack("Zombie_disco_outerhand", RENDER_GROUP_HIDDEN);
		break;
	case ZombieType::ZOMBIE_BACKUP_DANCER:
		ReanimShowTrack("Zombie_disco_outerarm_lower", RENDER_GROUP_HIDDEN);
		ReanimShowTrack("Zombie_disco_outerhand", RENDER_GROUP_HIDDEN);
		break;
	default:
		ReanimShowPrefix("Zombie_outerarm_lower", RENDER_GROUP_HIDDEN);
		ReanimShowPrefix("Zombie_outerarm_hand", RENDER_GROUP_HIDDEN);
		break;
	}

	ZombieDrawPosition aDrawPos;
	GetDrawPos(aDrawPos);
	float aPosX = mPosX + aDrawPos.mImageOffsetX + 45.0f;
	float aPosY = mPosY + aDrawPos.mImageOffsetY + aDrawPos.mBodyY + 78.0f;
	if (IsWalkingBackwards())
	{
		aPosX += 36.0f;
	}

	Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
	if (aBodyReanim)
	{
		switch (mZombieType)
		{
		case ZombieType::ZOMBIE_FOOTBALL:
			GetTrackPosition("Zombie_football_leftarm_hand", aPosX, aPosY);
			aBodyReanim->SetImageOverride("Zombie_football_leftarm_upper", IMAGE_REANIM_ZOMBIE_FOOTBALL_LEFTARM_UPPER2);
			break;
		case ZombieType::ZOMBIE_NEWSPAPER:
			GetTrackPosition("Zombie_paper_leftarm_lower", aPosX, aPosY);
			aBodyReanim->SetImageOverride("Zombie_paper_leftarm_upper", IMAGE_REANIM_ZOMBIE_PAPER_LEFTARM_UPPER2);
			break;
		case ZombieType::ZOMBIE_POLEVAULTER:
			GetTrackPosition("Zombie_polevaulter_outerarm_lower", aPosX, aPosY);
			aBodyReanim->SetImageOverride("Zombie_polevaulter_outerarm_upper", IMAGE_REANIM_ZOMBIE_POLEVAULTER_OUTERARM_UPPER2);
			break;
		case ZombieType::ZOMBIE_BALLOON:
			GetTrackPosition("Zombie_outerarm_lower", aPosX, aPosY);
			aBodyReanim->SetImageOverride("Zombie_outerarm_upper", IMAGE_REANIM_ZOMBIE_BALLOON_OUTERARM_UPPER2);
			break;
		case ZombieType::ZOMBIE_IMP:
			GetTrackPosition("Zombie_outerarm_lower", aPosX, aPosY);
			aBodyReanim->SetImageOverride("Zombie_imp_outerarm_upper", IMAGE_REANIM_ZOMBIE_IMP_ARM1_BONE);
			break;
		case ZombieType::ZOMBIE_DIGGER:
			GetTrackPosition("Zombie_outerarm_lower", aPosX, aPosY);
			aBodyReanim->SetImageOverride("Zombie_digger_outerarm_upper", IMAGE_REANIM_ZOMBIE_DIGGER_OUTERARM_UPPER2);
			break;
		case ZombieType::ZOMBIE_BOBSLED:
			GetTrackPosition("Zombie_outerarm_lower", aPosX, aPosY);
			aBodyReanim->SetImageOverride("Zombie_dolphinrider_outerarm_upper", IMAGE_REANIM_ZOMBIE_BOBSLED_OUTERARM_UPPER2);
			break;
		case ZombieType::ZOMBIE_JACK_IN_THE_BOX:
			GetTrackPosition("Zombie_jackbox_outerarm_lower", aPosX, aPosY);
			aBodyReanim->SetImageOverride("Zombie_jackbox_outerarm_lower", IMAGE_REANIM_ZOMBIE_JACKBOX_OUTERARM_LOWER2);
			break;
		case ZombieType::ZOMBIE_SNORKEL:
			GetTrackPosition("Zombie_outerarm_lower", aPosX, aPosY);
			aBodyReanim->SetImageOverride("Zombie_snorkle_outerarm_upper", IMAGE_REANIM_ZOMBIE_SNORKLE_OUTERARM_UPPER2);
			break;
		case ZombieType::ZOMBIE_DOLPHIN_RIDER:
			GetTrackPosition("Zombie_outerarm_lower", aPosX, aPosY);
			aBodyReanim->SetImageOverride("Zombie_dolphinrider_outerarm_upper", IMAGE_REANIM_ZOMBIE_DOLPHINRIDER_OUTERARM_UPPER2);
			break;
		case ZombieType::ZOMBIE_POGO:
			GetTrackPosition("Zombie_outerarm_lower", aPosX, aPosY);
			aBodyReanim->SetImageOverride("Zombie_outerarm_upper", IMAGE_REANIM_ZOMBIE_POGO_OUTERARM_UPPER2);
			aBodyReanim->SetImageOverride("Zombie_pogo_stickhands", IMAGE_REANIM_ZOMBIE_POGO_STICKHANDS2);
			aBodyReanim->SetImageOverride("Zombie_pogo_stick", IMAGE_REANIM_ZOMBIE_POGO_STICKDAMAGE2);
			aBodyReanim->SetImageOverride("Zombie_pogo_stick2", IMAGE_REANIM_ZOMBIE_POGO_STICK2DAMAGE2);
			break;
		case ZombieType::ZOMBIE_FLAG:
		{
			GetTrackPosition("Zombie_outerarm_lower", aPosX, aPosY);
			aBodyReanim->SetImageOverride("Zombie_outerarm_upper", IMAGE_REANIM_ZOMBIE_OUTERARM_UPPER2);

			Reanimation* aHeadReanim = mApp->ReanimationTryToGet(mSpecialHeadReanimID);
			if (aHeadReanim)
			{
				aHeadReanim->SetImageOverride("Zombie_flag", IMAGE_REANIM_ZOMBIE_FLAG3);
			}
			break;
		}
		case ZombieType::ZOMBIE_DANCER:
			GetTrackPosition("Zombie_disco_outerarm_lower", aPosX, aPosY);
			aBodyReanim->SetImageOverride("Zombie_disco_outerarm_upper", IMAGE_REANIM_ZOMBIE_DISCO_OUTERARM_UPPER2); // GOTY assets use a different name
			break;
		case ZombieType::ZOMBIE_BACKUP_DANCER:
			GetTrackPosition("Zombie_disco_outerarm_lower", aPosX, aPosY);
			aBodyReanim->SetImageOverride("Zombie_disco_outerarm_upper", IMAGE_REANIM_ZOMBIE_BACKUP_OUTERARM_UPPER2);
			break;
		case ZombieType::ZOMBIE_LADDER:
			GetTrackPosition("Zombie_outerarm_hand", aPosX, aPosY);
			aBodyReanim->SetImageOverride("Zombie_ladder_outerarm_upper", IMAGE_REANIM_ZOMBIE_LADDER_OUTERARM_UPPER2);
			break;
		case ZombieType::ZOMBIE_YETI:
			GetTrackPosition("Zombie_outerarm_hand", aPosX, aPosY);
			aBodyReanim->SetImageOverride("Zombie_yeti_outerarm_upper", IMAGE_REANIM_ZOMBIE_YETI_OUTERARM_UPPER2);
			break;
		default:
			GetTrackPosition("Zombie_outerarm_lower", aPosX, aPosY);
			aBodyReanim->SetImageOverride("Zombie_outerarm_upper", IMAGE_REANIM_ZOMBIE_OUTERARM_UPPER2);
			break;
		}
	}

	if (!mInPool && !TestBit(theDamageFlags, DamageFlags::DAMAGE_DOESNT_LEAVE_BODY))
	{
		ParticleEffect aEffect = ParticleEffect::PARTICLE_ZOMBIE_ARM;
		if (mZombiePhase == ZombiePhase::PHASE_ZOMBIE_MOWERED)
		{
			aEffect = ParticleEffect::PARTICLE_MOWERED_ZOMBIE_ARM;
		}

		PvzpParticleSystem* aParticle = mApp->AddPvzpParticle(aPosX, aPosY, mRenderOrder + 1, aEffect);
		OverrideParticleColor(aParticle);
		OverrideParticleScale(aParticle);

		if (aParticle)
		{
			switch (mZombieType)
			{
			case ZombieType::ZOMBIE_FOOTBALL:
				aParticle->OverrideImage(nullptr, IMAGE_REANIM_ZOMBIE_FOOTBALL_LEFTARM_HAND);
				break;
			case ZombieType::ZOMBIE_NEWSPAPER:
				aParticle->OverrideImage(nullptr, IMAGE_REANIM_ZOMBIE_PAPER_LEFTARM_LOWER);
				break;
			case ZombieType::ZOMBIE_DANCER:
				aParticle->OverrideImage(nullptr, IMAGE_REANIM_ZOMBIE_DISCO_OUTERARM_HAND);
				break;
			case ZombieType::ZOMBIE_BACKUP_DANCER:
				aParticle->OverrideImage(nullptr, IMAGE_REANIM_ZOMBIE_BACKUP_INNERARM_HAND);
				break;
			case ZombieType::ZOMBIE_BOBSLED:
				aParticle->OverrideImage(nullptr, IMAGE_REANIM_ZOMBIE_BOBSLED_OUTERARM_HAND);
				break;
			case ZombieType::ZOMBIE_IMP:
				aParticle->OverrideImage(nullptr, IMAGE_REANIM_ZOMBIE_IMP_ARM2);
				break;
			case ZombieType::ZOMBIE_YETI:
				aParticle->OverrideImage(nullptr, IMAGE_REANIM_ZOMBIE_YETI_OUTERARM_HAND);
				break;
			case ZombieType::ZOMBIE_JACK_IN_THE_BOX:
				aParticle->OverrideImage(nullptr, IMAGE_ZOMBIEJACKBOXARM);
				break;
			case ZombieType::ZOMBIE_DIGGER:
				aParticle->OverrideImage(nullptr, IMAGE_ZOMBIEDIGGERARM);
				break;
			case ZombieType::ZOMBIE_POLEVAULTER:
			case ZombieType::ZOMBIE_BALLOON:
			case ZombieType::ZOMBIE_DOLPHIN_RIDER:
			case ZombieType::ZOMBIE_POGO:
			case ZombieType::ZOMBIE_LADDER:
				aParticle->OverrideImage(nullptr, IMAGE_REANIM_ZOMBIE_OUTERARM_HAND);
				break;
			default:
				break;
			}
		}
	}
}

void Zombie::DropArm(unsigned int theDamageFlags)
{
	if (!CanLoseBodyParts())
	{
		return;
	}
	if (mShieldType == ShieldType::SHIELDTYPE_DOOR || mShieldType == ShieldType::SHIELDTYPE_NEWSPAPER)
	{
		return;
	}
	if (mZombiePhase == ZombiePhase::PHASE_SNORKEL_INTO_POOL || mZombiePhase == ZombiePhase::PHASE_DOLPHIN_WALKING ||
		mZombiePhase == ZombiePhase::PHASE_DOLPHIN_INTO_POOL || mZombiePhase == ZombiePhase::PHASE_DOLPHIN_RIDING ||
		mZombiePhase == ZombiePhase::PHASE_DOLPHIN_IN_JUMP || mZombiePhase == ZombiePhase::PHASE_NEWSPAPER_READING)
	{
		return;
	}
	if (!mHasArm)
	{
		return;
	}

	mHasArm = false;
	SetupReanimForLostArm(theDamageFlags);
	mApp->PlayFoley(FoleyType::FOLEY_LIMBS_POP);
}

void Zombie::UpdateDamageStates(unsigned int theDamageFlags, bool theAshDeath)
{
	if (!CanLoseBodyParts())
		return;

	if (mHasArm && mBodyHealth < 2 * mBodyMaxHealth / 3 && mBodyHealth > 0)
	{
		DropArm(theDamageFlags);
	}

	const bool aJackHasBox = mZombiePhase == PHASE_JACK_IN_THE_BOX_RUNNING || mZombiePhase == PHASE_JACK_IN_THE_BOX_POPPING ||
		(mThrowMotion != ZombieThrowMotion::None && mPhaseBeforeThrow == PHASE_JACK_IN_THE_BOX_RUNNING);
	if (mHasHead && mBodyHealth < mBodyMaxHealth / 3 && (!aJackHasBox || mBodyHealth <= 0))
	{
		DropHead(theDamageFlags);
		DropLoot();
		StopZombieSound();

		if (mBoard->HasLevelAwardDropped())
		{
			PlayDeathAnim(theDamageFlags, theAshDeath);
		}

		if (mZombiePhase == ZombiePhase::PHASE_SNORKEL_WALKING_IN_POOL)
		{
			DieNoLoot();
		}
	}
}

float Zombie::ZombieTargetLeadX(float theTime)
{
	float aSpeed = static_cast<float>(AttributeResolution::ResolveAdditiveValueDouble(mVelX, 0.0, GiantTossImpSpeedBonus() + RelayWaveSpeedBonus()));
	if (mBoard && mBoard->HasRandomProjectilesMutator())
		aSpeed *= 1.5f;
	if (mBoard)
		aSpeed *= mBoard->VaseDropMoveMultiplier(this);
	if (mChilledCounter > 0)
	{
		aSpeed *= CHILLED_SPEED_FACTOR;
	}
	aSpeed *= GroundSlowMultiplier(mChilledCounter > 0 ? CHILLED_SPEED_FACTOR : 1.0f);
	if (mZombieType == ZOMBIE_EXPLORER)
		aSpeed *= ExplorerState::Speed();
	else if (mZombieType == ZOMBIE_TOMB_RAISER)
		aSpeed *= TombRaiserSideTable::Speed();
	aSpeed *= JackRushMoveMultiplier();
	if (IsWalkingBackwards())
	{
		aSpeed = -aSpeed;
	}
	if (ZombieNotWalking())
	{
		aSpeed = 0.0f;
	}

	Rect aZombieRect = GetZombieRect();
	float aCurrentPosX = aZombieRect.mX + aZombieRect.mWidth / 2;
	float aDisplacementX = aSpeed * theTime;
	return aCurrentPosX - aDisplacementX;
}

bool Zombie::ZombieNotWalking()
{
	if (IsJackReservedBySolarSage(*this)) return true;
	if ((mZombieType == ZOMBIE_EXPLORER && mExplorer.stopTicks > 0) ||
		(mZombieType == ZOMBIE_TOMB_RAISER && TombRaiserSideTable::IsCasting(*this)) ||
		mIsEating || IsImmobilizied() || mZombiePhase == PHASE_DOLPHIN_TURNING ||
		(mBoard && mBoard->mHasWaterwayMap &&
			(mZombiePhase == PHASE_DOLPHIN_INTO_POOL || mZombiePhase == PHASE_SNORKEL_INTO_POOL)))
	{
		return true;
	}

	if (mZombiePhase == ZombiePhase::PHASE_JACK_IN_THE_BOX_POPPING ||
		mZombiePhase == ZombiePhase::PHASE_NEWSPAPER_MADDENING ||
		mZombiePhase == ZombiePhase::PHASE_GARGANTUAR_THROWING ||
		mZombiePhase == ZombiePhase::PHASE_GARGANTUAR_SMASHING ||
		mZombiePhase == ZombiePhase::PHASE_CATAPULT_LAUNCHING ||
		mZombiePhase == ZombiePhase::PHASE_CATAPULT_RELOADING ||
		mZombiePhase == ZombiePhase::PHASE_DIGGER_RISING ||
		mZombiePhase == ZombiePhase::PHASE_DIGGER_TUNNELING_PAUSE_WITHOUT_AXE ||
		mZombiePhase == ZombiePhase::PHASE_DIGGER_RISE_WITHOUT_AXE ||
		mZombiePhase == ZombiePhase::PHASE_DIGGER_STUNNED ||
		mZombiePhase == ZombiePhase::PHASE_DANCER_SNAPPING_FINGERS ||
		mZombiePhase == ZombiePhase::PHASE_DANCER_SNAPPING_FINGERS_WITH_LIGHT ||
		mZombiePhase == ZombiePhase::PHASE_DANCER_SNAPPING_FINGERS_HOLD ||
		mZombiePhase == ZombiePhase::PHASE_DANCER_RISING ||
		mZombiePhase == ZombiePhase::PHASE_IMP_GETTING_THROWN ||
		mZombiePhase == ZombiePhase::PHASE_IMP_LANDING ||
		mZombiePhase == ZombiePhase::PHASE_LADDER_PLACING ||
		mZombieHeight == ZombieHeight::HEIGHT_IN_TO_CHIMNEY ||
		mZombieHeight == ZombieHeight::HEIGHT_GETTING_BUNGEE_DROPPED ||
		mZombieHeight == ZombieHeight::HEIGHT_ZOMBIQUARIUM ||
		mZombieType == ZombieType::ZOMBIE_BUNGEE ||
		mZombieType == ZombieType::ZOMBIE_BOSS ||
		mZombiePhase == ZombiePhase::PHASE_DANCER_RAISE_LEFT_1 ||
		mZombiePhase == ZombiePhase::PHASE_DANCER_WALK_TO_RAISE ||
		mZombiePhase == ZombiePhase::PHASE_DANCER_RAISE_LEFT_2)
	{
		return true;
	}

	if (mZombieType == ZombieType::ZOMBIE_DANCER || mZombieType == ZombieType::ZOMBIE_BACKUP_DANCER)
	{
		Zombie* aLeader = nullptr;
		if (mZombieType == ZombieType::ZOMBIE_DANCER)
		{
			aLeader = this;
		}
		else
		{
			aLeader = mBoard->ZombieTryToGet(mRelatedZombieID);
		}

		if (aLeader)
		{
			if (aLeader->IsImmobilizied() || aLeader->mIsEating)
			{
				return true;
			}

			for (int i = 0; i < NUM_BACKUP_DANCERS; i++)
			{
				Zombie* aDancer = mBoard->ZombieTryToGet(aLeader->mFollowerZombieID[i]);
				if (aDancer && (aDancer->IsImmobilizied() || aDancer->mIsEating))
				{
					return true;
				}
			}
		}
	}

	return false;
}

void Zombie::UpdateZamboni()
{
	if (mPosX > 400.0f && !mFlatTires)
	{
		mVelX = PvzpAnimateCurveFloat(700, 300, mPosX, 0.25f, 0.05f, PvzpCurves::CURVE_LINEAR);
	}
	else if (mFlatTires && mVelX > 0.0005f)
	{
		mVelX -= 0.0005f;
	}

	const int aTrackOffset = mAirdropped ? mZombieRect.mX + mZombieRect.mWidth / 2 - 40 : 118;
	int anIceX = static_cast<int>(mPosX) + aTrackOffset;
	if (mAirdropped && mTargetCol >= 1 && mTargetCol < MAX_GRID_SIZE_X)
		anIceX = std::min(anIceX, mBoard->GridToPixelX(mTargetCol, mRow));
	LayZamboniIce(std::max(anIceX, mBoard->StageHasRoof() && !mAirdropped ? 500 : 25));
}

void Zombie::LayZamboniIce(int theIceX)
{
	mBoard->mIceMinX[mRow] = std::min(mBoard->mIceMinX[mRow], theIceX);
	if (theIceX < 800)
	{
		if (!mFlatTires)
		{
			const int aTrackCol = mBoard->PixelToGridX(theIceX + 12, 0);
			if (aTrackCol >= 0 && aTrackCol < MAX_GRID_SIZE_X)
				mBoard->mMeltedIceColumns[mRow] &= ~(1 << aTrackCol);
		}
		mBoard->mIceTimer[mRow] = 3000;
		if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BOBSLED_BONANZA)
		{
			mBoard->mIceTimer[mRow] = INT_MAX;
		}
	}
}

void Zombie::UpdateYeti()
{
	if (mMindControlled || !mHasHead || IsDeadOrDying())
		return;

	if (mZombiePhase == ZombiePhase::PHASE_ZOMBIE_NORMAL && mPhaseCounter == 0)
	{
		mZombiePhase = ZombiePhase::PHASE_YETI_RUNNING;
		mHasObject = false;
		PickRandomSpeed();
	}
}

void Zombie::UpdateLadder()
{
	if (!mHasHead || IsDeadOrDying())
		return;

	const auto aFindTargetColumn = [&] {
		if (!mMindControlled)
		{
			const Plant* aPlant = FindPlantTarget(ATTACKTYPE_LADDER);
			return aPlant ? aPlant->mPlantCol : -1;
		}
		Zombie* aTarget = FindZombieTarget();
		if (!aTarget)
			return -1;
		const Rect aBounds = aTarget->GetZombieRect();
		const int aCol = mBoard->PixelToGridX(aBounds.mX + aBounds.mWidth / 2, aBounds.mY);
		return aCol >= 0 && !mBoard->GetLadderAt(aCol, mRow) ? aCol : -1;
	};

	if (mZombiePhase == ZombiePhase::PHASE_LADDER_CARRYING && mZombieHeight == ZombieHeight::HEIGHT_ZOMBIE_NORMAL)
	{
		if (aFindTargetColumn() >= 0)
		{
			StopEating();
			mZombiePhase = ZombiePhase::PHASE_LADDER_PLACING;
			PlayZombieReanim("anim_placeladder", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 10, 24.0f);
		}
	}
	else if (mZombiePhase == ZombiePhase::PHASE_LADDER_PLACING)
	{
		Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
		if (aBodyReanim->mLoopCount > 0)
		{
			const int aCol = aFindTargetColumn();
			if (aCol >= 0)
			{
				mBoard->AddALadder(aCol, mRow);
				mApp->PlaySample(SOUND_LADDER_ZOMBIE);
				mZombieHeight = ZombieHeight::HEIGHT_UP_LADDER;
				mUseLadderCol = aCol;
				UseCarriedLadder();
			}
			else
			{
				mZombiePhase = ZombiePhase::PHASE_LADDER_CARRYING;
				StartWalkAnim(0);
			}
		}
	}
}

void Zombie::UseCarriedLadder()
{
	if (mCarriedLadders <= 1)
	{
		DetachShield();
		return;
	}

	--mCarriedLadders;
	mShieldHealth = mShieldMaxHealth;
	mZombiePhase = PHASE_LADDER_CARRYING;
	UpdateShieldDamageImage();
	if (mIsEating)
		StopEating();
	else
		StartWalkAnim(0);
}

float Zombie::GroundSlowMultiplier(float theMoveRatio) const
{
	const float aKelpRatio = kelpSlowTimer > 0 ? TangleKelpStars::SlowMultiplier : 1.0f;
	const float aSpikeRatio = spikeSlowTimer > 0 ? SpikeweedStars::SlowMultiplier : 1.0f;
	const float aMistRatio = mElement.mistSlowTicks > 0 ? 0.7f : 1.0f;
	float sage = 1.0f;
    if (auto* state = SolarSageSideTable::Find(mBoard); state && !state->slows.empty())
    {
        const auto it = state->slows.find(mBoard->ZombieGetID(const_cast<Zombie*>(this)));
        if (it != state->slows.end()) sage = it->second.ratio;
    }
    return std::max(EnemyHexSlow(aKelpRatio * aSpikeRatio * aMistRatio * sage), AttributeResolution::MIN_ZOMBIE_MOVE_RATIO / theMoveRatio);
}

void Zombie::UpdateZombieWalking()
{
	if (ZombieNotWalking())
		return;

	const float aMutatorSpeed = static_cast<float>(AttributeResolution::ResolveAdditiveValueDouble(
		mBoard && mBoard->HasRandomProjectilesMutator() ? 1.5 : 1.0, 0.0, GiantTossImpSpeedBonus() + RelayWaveSpeedBonus()));
	const bool aSnowWeather = mBoard && mBoard->HasSnowSkating() && !mBoard->IsRelayScorePrep();
	const bool legacySkating = aSnowWeather && !Weather::Enabled(*mBoard);
	double aFrozenPoolBoost = legacySkating && mBoard->HasFrozenPool() && (mRow == 2 || mRow == 3) && !IsFlying()
		? ActiveGameConfig::Int("stage_mutators.snow_skating.iceMoveBonusPercent", 35, 0, 300) / 100.0 : 0.0;
	double aSnowSkatingRatio = legacySkating
		? 1.0 - ActiveGameConfig::Int("stage_mutators.snow_skating.moveSlowPercent", 15, 0, 100) / 100.0 : 1.0;
	double anIceTrackBoost = 0.0;
	if (mBoard && IsOnBoard() && !IsFlying() && mZombiePhase != PHASE_DIGGER_TUNNELING &&
		mZombieHeight == HEIGHT_ZOMBIE_NORMAL && mAltitude <= (mOnHighGround ? HIGH_GROUND_HEIGHT : 0.0f) + 1.0f)
	{
		const int aCenterX = static_cast<int>(mPosX + mZombieRect.mX + mZombieRect.mWidth * 0.5f);
		const int aCol = mBoard->PixelToGridX(aCenterX, mY);
		if (aCenterX >= mBoard->mIceMinX[mRow] &&
			aCenterX < mBoard->GridToPixelX(MAX_GRID_SIZE_X - 1, mRow) + LAWN_TILE_WIDTH &&
			mBoard->IsIceAt(aCol, mRow))
		{
			anIceTrackBoost = ActiveGameConfig::Int("zombie_mechanics.ice_track_move_bonus_percent", 35, 0, 300) / 100.0;
		}
	}
	if (mBoard && Weather::Enabled(*mBoard) && !mBoard->IsRelayScorePrep())
	{
		const auto kind = Weather::Current(*mBoard);
		const bool activePrecip = Weather::IsPrecipitationActive(*mBoard);
		const bool onFrozenPoolIce = aSnowWeather && !IsFlying() &&
			mBoard->HasFrozenPool() && Weather::FrozenRow(mBoard->HasFullPool(), mRow);
		if (activePrecip && Weather::Precipitation(kind))
		{
			const bool ice = aSnowWeather && (anIceTrackBoost > 0 || onFrozenPoolIce);
			aFrozenPoolBoost = 0;
			if (ice) anIceTrackBoost = 0;
			aSnowSkatingRatio = Weather::MovementSpeed(kind, ice);
		}
		else if (onFrozenPoolIce)
		{
			// Frozen pool stays icy (+12% move speed) even during 40s onset clear or 25s Blover clear.
			aFrozenPoolBoost = 0;
			anIceTrackBoost = 0;
			aSnowSkatingRatio = Weather::Speed(0,
				ActiveGameConfig::Int("weather_system.zombie_speed_modifier.ice_bonus_percent", 12, 0, 100));
		}
	}
	const double aVehicleBoost = mZombieType == ZOMBIE_CATAPULT && mSummonCounter == 0
		? ActiveGameConfig::Int("zombie_mechanics.catapult_empty_speed_percent", 50, 0, 300) / 100.0 : 0.0;
	const double aClimbingBoost = mZombieHeight == HEIGHT_UP_LADDER
		? ActiveGameConfig::Int("zombie_mechanics.ladder_climb_speed_percent", 50, 0, 300) / 100.0 : 0.0;
	const float walkLimit = ActiveGameConfig::WalkLimit(anIceTrackBoost > 0 || aFrozenPoolBoost > 0 || aSnowWeather);
	const float aVaseSpeed = static_cast<float>(AttributeResolution::ResolveAdditiveValueDouble(
		(mBoard ? mBoard->VaseDropMoveMultiplier(this) : 1.0f) * EnemyHexMoveMultiplier(),
		0.0, aFrozenPoolBoost + anIceTrackBoost, aSnowSkatingRatio * (1.0 + aVehicleBoost) * (1.0 + aClimbingBoost)));
	const float aPickupSpeed = mArmorPickupSpeedTicks > 0
		? (1.0f + ActiveGameConfig::Int("enemy_hexes.armor_relay.pickupMoveSpeedPercent", 20, 0, 200) / 100.0f)
		: 1.0f;
	Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
	const float aJackRush = JackRushMoveMultiplier();
	if (aBodyReanim)
	{
		float aSpeed;
		float aMoveRatio = 1.0f;
		bool aUsedGroundTrack = false;
		if (mZombieType == ZOMBIE_EXPLORER || mZombieType == ZOMBIE_TOMB_RAISER || IsBouncingPogo() || mZombiePhase == ZombiePhase::PHASE_BALLOON_FLYING || mZombiePhase == ZombiePhase::PHASE_DOLPHIN_RIDING ||
			mZombiePhase == ZombiePhase::PHASE_SNORKEL_WALKING_IN_POOL || mZombieType == ZombieType::ZOMBIE_CATAPULT)
		{
			aSpeed = mVelX * aMutatorSpeed;
			if (IsMovingAtChilledSpeed())
			{
				aMoveRatio = EnemyHexSlow(CHILLED_SPEED_FACTOR);
				aSpeed *= aMoveRatio;
			}
		}
		else if (mZombieType == ZombieType::ZOMBIE_ZAMBONI || mZombiePhase == ZombiePhase::PHASE_DIGGER_TUNNELING || mZombiePhase == ZombiePhase::PHASE_DOLPHIN_IN_JUMP ||
			IsBobsledTeamWithSled() || mZombiePhase == ZombiePhase::PHASE_POLEVAULTER_IN_VAULT || mZombiePhase == ZombiePhase::PHASE_SNORKEL_INTO_POOL)
		{
			aSpeed = mZombiePhase == ZombiePhase::PHASE_POLEVAULTER_IN_VAULT ? static_cast<float>(AttributeResolution::ResolveAdditiveValueDouble(mVelX, 0.0, RelayWaveSpeedBonus()))
				: mVelX * aMutatorSpeed;
		}
		else if (aBodyReanim->TrackExists("_ground"))
		{
			aUsedGroundTrack = true;
			aSpeed = aBodyReanim->GetTrackVelocity("_ground") * mScaleZombie;
			if (IsMovingAtChilledSpeed())
				aMoveRatio = EnemyHexSlow(CHILLED_ANIM_RATE_FACTOR);
		}
		else
		{
			aSpeed = mVelX * aMutatorSpeed;
			if (IsMovingAtChilledSpeed())
			{
				aMoveRatio = EnemyHexSlow(CHILLED_SPEED_FACTOR);
				aSpeed *= aMoveRatio;
			}
		}

		// Both the ground animation and the velocity path already include the wave bonus.
		const float explorer = mZombieType == ZOMBIE_EXPLORER ? ExplorerState::Speed() :
			mZombieType == ZOMBIE_TOMB_RAISER ? TombRaiserSideTable::Speed() : 1.0f;
		const float aGroundScale = aUsedGroundTrack ? aJackRush : 1.0f;
		const float finalFactor = aVaseSpeed * explorer * aPickupSpeed * (aUsedGroundTrack ? 1.0f : aJackRush) * GroundSlowMultiplier(aMoveRatio);
		aSpeed *= std::min(finalFactor, walkLimit / std::max(1.0f, aMutatorSpeed * aGroundScale));
		if (IsWalkingBackwards() || mZombiePhase == ZombiePhase::PHASE_DANCER_DANCING_IN)
		{
			mPosX += aSpeed;
		}
		else
		{
			mPosX -= aSpeed;
		}

		if (mZombieType == ZombieType::ZOMBIE_FOOTBALL && mFromWave != Zombie::ZOMBIE_WAVE_WINNER)
		{
			if (aBodyReanim->ShouldTriggerTimedEvent(0.03f))
			{
				mApp->AddPvzpParticle(mX + 81, mY + 106, mRenderOrder - 1, ParticleEffect::PARTICLE_DUST_FOOT);
			}
			if (aBodyReanim->ShouldTriggerTimedEvent(0.61f))
			{
				mApp->AddPvzpParticle(mX + 87, mY + 110, mRenderOrder - 1, ParticleEffect::PARTICLE_DUST_FOOT);
			}
		}
		if (mZombiePhase == ZombiePhase::PHASE_POLEVAULTER_PRE_VAULT)
		{
			if (aBodyReanim->ShouldTriggerTimedEvent(0.16f))
			{
				mApp->AddPvzpParticle(mX + 81, mY + 106, mRenderOrder - 1, ParticleEffect::PARTICLE_DUST_FOOT);
			}
			if (aBodyReanim->ShouldTriggerTimedEvent(0.67f))
			{
				mApp->AddPvzpParticle(mX + 87, mY + 110, mRenderOrder - 1, ParticleEffect::PARTICLE_DUST_FOOT);
			}
		}
	}
	else
	{
		bool doWalk = false;
		if (mZombiePhase == ZombiePhase::PHASE_POLEVAULTER_IN_VAULT ||
			mZombiePhase == ZombiePhase::PHASE_DIGGER_TUNNELING ||
			mZombieType == ZombieType::ZOMBIE_DANCER ||
			mZombieType == ZombieType::ZOMBIE_BACKUP_DANCER ||
			mZombieType == ZombieType::ZOMBIE_BOBSLED ||
			mZombieType == ZombieType::ZOMBIE_POGO ||
			mZombieType == ZombieType::ZOMBIE_DOLPHIN_RIDER ||
			mZombieType == ZombieType::ZOMBIE_BALLOON)
		{
			doWalk = true;
		}
		else if (mZombieType == ZombieType::ZOMBIE_SNORKEL && mInPool)
		{
			doWalk = true;
		}
		else if (mFrame >= 0 && mFrame <= 2)
		{
			doWalk = true;
		}
		else if (mFrame >= 6 && mFrame <= 8)
		{
			doWalk = true;
		}

		if (doWalk)
		{
			const float aMoveRatio = IsMovingAtChilledSpeed() ? EnemyHexSlow(CHILLED_SPEED_FACTOR) : 1.0f;
			const float aSpeed = mVelX * aMoveRatio * GroundSlowMultiplier(aMoveRatio) * std::min(walkLimit, aMutatorSpeed * aVaseSpeed * aJackRush * aPickupSpeed);

			if (IsWalkingBackwards())
			{
				mPosX += aSpeed;
			}
			else
			{
				mPosX -= aSpeed;
			}
		}
	}
}

Plant* Zombie::IsStandingOnSpikeweed()
{
	if (mZombieType == ZombieType::ZOMBIE_ZAMBONI || mZombieType == ZombieType::ZOMBIE_CATAPULT)
		return nullptr;

	Rect aZombieRect = GetZombieRect();

	for (Plant* aPlant : mBoard->mPlants)
	{
		if (aPlant->mDead)
			continue;
		if (aPlant->mRow == mRow && aPlant->IsSpiky() && !aPlant->NotOnGround() && (!mOnHighGround || aPlant->IsOnHighGround()))
		{
			Rect aPlantAttackRect = aPlant->GetPlantAttackRect(PlantWeapon::WEAPON_PRIMARY);
			if (GetRectOverlap(aPlantAttackRect, aZombieRect) > 0)
			{
				return aPlant;
			}
		}
	}

	return nullptr;
}

void Zombie::CheckForZombieStep()
{
	if (mZombieType == ZOMBIE_CATAPULT && mMindControlled)
	{
		if (mSummonCounter == 0 && mZombieAge % TICKS_BETWEEN_EATS == 0)
		{
			if (Zombie* aTarget = FindZombieTarget())
				aTarget->TakeDamage(DAMAGE_PER_EAT, 0U, RelayHypnotizedAttackSource(), DamageTag::Normal, mCharmOwnerSeat);
		}
		return;
	}
	if ((mZombieType == ZombieType::ZOMBIE_ZAMBONI || mZombieType == ZombieType::ZOMBIE_CATAPULT) && !mFlatTires)
	{
		CheckSquish(ZombieAttackType::ATTACKTYPE_DRIVE_OVER);
	}
}

void Zombie::UpdateZombiePosition()
{
	if (mZombieType == ZombieType::ZOMBIE_BUNGEE || mZombieType == ZombieType::ZOMBIE_BOSS ||
		mZombiePhase == ZombiePhase::PHASE_RISING_FROM_GRAVE || mZombieHeight == ZombieHeight::HEIGHT_ZOMBIQUARIUM ||
		mZombiePhase == PHASE_DOLPHIN_TURNING)
		return;

	const float anOldX = mPosX;
	UpdateZombieWalking();
	if (mZombieType == ZOMBIE_EXPLORER && !mMindControlled && IsOnBoard())
	{
		const float center = mZombieRect.mX + mZombieRect.mWidth * 0.5f;
		const float left = static_cast<float>(mBoard->GridToPixelX(0, mRow));
		const float right = left + MAX_GRID_SIZE_X * LAWN_TILE_WIDTH;
		mExplorer.distance += std::abs(std::clamp(mPosX + center, left, right) - std::clamp(anOldX + center, left, right));
	}
	if (mZombiePhase == PHASE_JACK_IN_THE_BOX_RUNNING)
	{
		const float aCenterX = mZombieRect.mX + mZombieRect.mWidth * 0.5f;
		const float aLawnLeft = static_cast<float>(mBoard->GridToPixelX(0, mRow));
		const float aLawnRight = aLawnLeft + MAX_GRID_SIZE_X * LAWN_TILE_WIDTH;
		mJackDistance += std::abs(std::clamp(mPosX + aCenterX, aLawnLeft, aLawnRight) -
			std::clamp(anOldX + aCenterX, aLawnLeft, aLawnRight));
	}
	CheckForZombieStep();

	if (mBlowingAway)
	{
		mPosX += 10.0f;
		if (mX > 850)
		{
			DieWithLoot();
			return;
		}
	}

	if (mZombieHeight == ZombieHeight::HEIGHT_ZOMBIE_NORMAL)
	{
		float aDesiredY = GetPosYBasedOnRow(mRow);
		if (mPosY < aDesiredY)
		{
			mPosY += std::min(aDesiredY - mPosY, 1.0f);
		}
		else if (mPosY > aDesiredY)
		{
			mPosY -= std::min(mPosY - aDesiredY, 1.0f);
		}
	}
}

bool Zombie::IsOnBoard() const
{
	if (mFromWave == Zombie::ZOMBIE_WAVE_CUTSCENE || mFromWave == Zombie::ZOMBIE_WAVE_UI)
	{
		return false;
	}

	PVZP_ASSERT(mBoard);
	return true;
}

void Zombie::UpdateBurn()
{
	mPhaseCounter--;
	if (mPhaseCounter == 0)
	{
		DieWithLoot();
	}
}

void Zombie::Update()
{
	if (const auto* st = PuppeteerSideTable::TryGet(*this);
		st && st->boss && (mApp->mAugmentTestActive || st->network || mFromWave == ZOMBIE_WAVE_PUPPETEER) && !IsDeadOrDying())
	{
		UpdatePrototypeBoss();
		return;
	}

	LawnApp::CoopOperatorScope coopScope(*mApp, mMindControlled ? mHypnoCoopOperator : 0);
	if (mZombieHeight == HEIGHT_GETTING_BUNGEE_DROPPED)
		return;
	if (mBoard && mApp->mRelay && mApp->mRelay->IsTransferring(mBoard->ZombieGetID(this)))
		return;
	PVZP_ASSERT(!mDead);

	mZombieAge++;
	bool doUpdate = false;
	if (mApp->mGameScene == GameScenes::SCENE_LEVEL_INTRO && mZombieType == ZombieType::ZOMBIE_BOSS)
	{
		doUpdate = true;
	}
	else if (IsOnBoard() && mBoard->mCutScene->ShouldRunUpsellBoard())
	{
		doUpdate = true;
	}
	else if (mApp->mGameScene == GameScenes::SCENE_PLAYING || !IsOnBoard() || mFromWave == Zombie::ZOMBIE_WAVE_WINNER)
	{
		doUpdate = true;
	}

	if (doUpdate)
	{
		if (mElectricCharred)
		{
			auto* anim = mApp->ReanimationTryToGet(mMoweredReanimID);
			if (anim && mElectricCharTimer > 0 && --mElectricCharTimer > 0)
				return;
			// Hand the still-upright animation back to EffectSystem for normal playback.
			if (anim && anim->mReanimationType == REANIM_ZOMBIE_CHARRED)
			{
				anim->mIsAttachment = false;
				mMoweredReanimID = REANIMATIONID_NULL;
			}
			DieNoLoot();
			return;
		}
		UpdateEnemyHexes();
		if (IsDeadOrDying())
		{
			EgyptSandstormSystem::Remove(*this);
			ClearDeathStatus();
			EnemyHexDeathBurst();
		}
		if (mZombiePhase == ZombiePhase::PHASE_ZOMBIE_BURNED)
		{
			UpdateBurn();
		}
		else if (mZombiePhase == ZombiePhase::PHASE_ZOMBIE_MOWERED)
		{
			UpdateMowered();
		}
		else if (mZombiePhase == ZombiePhase::PHASE_ZOMBIE_DYING)
		{
			UpdateDeath();
			UpdateZombieWalking();
		}
		else if (IsSandstormFlying())
		{
			// Tick combat status, then let the storm own displacement. The shared
			// feedback, attachment and skeletal animation tail still runs below.
			UpdatePlaying();
			if (IsDeadOrDying() || mMindControlled)
				EgyptSandstormSystem::Remove(*this);
			else
				EgyptSandstormSystem::UpdateFlight(*this);
			if (mDead) return;
		}
		else
		{
			if (mPoleRunTicks > 0 && --mPoleRunTicks == 0 && mZombiePhase == PHASE_POLEVAULTER_POST_VAULT)
				PickRandomSpeed();
			if (mPhaseCounter > 0 && mThrowMotion == ZombieThrowMotion::None && !IsJackReservedBySolarSage(*this) &&
				(mZombiePhase == PHASE_JACK_IN_THE_BOX_POPPING || !IsImmobilizied()))
			{
				mPhaseCounter--;
			}

			if (mApp->mGameScene == GameScenes::SCENE_ZOMBIES_WON)
			{
				if (mBoard->mCutScene->ShowZombieWalking())
				{
					UpdateZombieChimney();
					UpdateZombieWalking();

				}
			}
			else if (IsOnBoard())
			{
				UpdatePlaying();
			}

			if (mZombieType == ZombieType::ZOMBIE_BUNGEE)
			{
				UpdateZombieBungee();
			}
			if (mZombieType == ZombieType::ZOMBIE_POGO)
			{
				UpdateZombiePogo();
			}

			Animate();
			if (mDead)
				return;
		}

		mJustGotShotCounter--;
		if (mShieldJustGotShotCounter > 0)
		{
			mShieldJustGotShotCounter--;
		}
		if (mShieldRecoilCounter > 0)
		{
			mShieldRecoilCounter--;
		}
		if (mZombieFade > 0)
		{
			mZombieFade--;
			if (mZombieFade == 0)
			{
				DieNoLoot();
			}
		}

		mX = static_cast<int>(mPosX);
		mY = static_cast<int>(mPosY);

		AttachmentUpdateAndMove(mAttachmentID, mPosX, mPosY);
		UpdateReanim();
	}
}

void Zombie::UpdateClimbingLadder()
{
	float aDistOffGround = mAltitude;
	if (mOnHighGround)
	{
		aDistOffGround -= HIGH_GROUND_HEIGHT;
	}
	const int aLadderOriginX = mUseLadderCol >= 0 ? mUseLadderCol :
		mBoard->PixelToGridXKeepOnBoard(mX + 5 + aDistOffGround * 0.5f, mY);
	if (mBoard->GetLadderAt(aLadderOriginX, mRow) == nullptr)
	{
		mZombieHeight = ZombieHeight::HEIGHT_FALLING;
		return;
	}

	const double aBonus = ActiveGameConfig::Int("zombie_mechanics.ladder_climb_speed_percent", 50, 0, 300) / 100.0;
	mAltitude += static_cast<float>(AttributeResolution::ResolveAdditiveValueDouble(0.8, 0.0, aBonus));
	if (mVelX < 0.5f)
	{
		const float aStep = static_cast<float>(AttributeResolution::ResolveAdditiveValueDouble(0.5, 0.0, aBonus));
		mPosX += IsWalkingBackwards() ? aStep : -aStep;
	}

	float aTargetHeight = 90.0f;
	if (mOnHighGround)
	{
		aTargetHeight += HIGH_GROUND_HEIGHT;
	}
	if (mAltitude >= aTargetHeight)
	{
		mZombieHeight = ZombieHeight::HEIGHT_FALLING;
	}
}

void Zombie::UpdateActions()
{
	if (mZombiePhase == PHASE_DOLPHIN_TURNING)
	{
		if (mZombieHeight == HEIGHT_DRAGGED_UNDER)
			UpdateZombiePool();
		else if (!IsTangleKelpTarget())
			UpdateWaterwayTurn();
		return;
	}
	if (mBoard->mHasWaterwayMap && mZombieType == ZOMBIE_DUCKY_TUBE && TryWaterwayTurn())
		return;
	if (mZombieHeight == ZombieHeight::HEIGHT_UP_LADDER)
	{
		UpdateClimbingLadder();
	}
	if (mZombieHeight == ZombieHeight::HEIGHT_ZOMBIQUARIUM)
	{
		UpdateZombiquarium();
	}
	if (mZombieHeight == ZombieHeight::HEIGHT_OUT_OF_POOL || mZombieHeight == ZombieHeight::HEIGHT_IN_TO_POOL || mInPool)
	{
		UpdateZombiePool();
	}
	if (mZombieHeight == ZombieHeight::HEIGHT_UP_TO_HIGH_GROUND || mZombieHeight == ZombieHeight::HEIGHT_DOWN_OFF_HIGH_GROUND)
	{
		UpdateZombieHighGround();
	}
	if (mZombieHeight == ZombieHeight::HEIGHT_FALLING)
	{
		UpdateZombieFalling();
	}
	if (mZombieHeight == ZombieHeight::HEIGHT_IN_TO_CHIMNEY)
	{
		UpdateZombieChimney();
	}

	if (mZombieType == ZombieType::ZOMBIE_POLEVAULTER)
	{
		UpdateZombiePolevaulter();
	}
	if (mZombieType == ZombieType::ZOMBIE_CATAPULT)
	{
		UpdateZombieCatapult();
	}
	if (mZombieType == ZombieType::ZOMBIE_DOLPHIN_RIDER)
	{
		UpdateZombieDolphinRider();
	}
	if (mZombieType == ZombieType::ZOMBIE_SNORKEL)
	{
		UpdateZombieSnorkel();
	}
	if (mZombieType == ZombieType::ZOMBIE_BALLOON)
	{
		UpdateZombieFlyer();
	}
	if (mZombieType == ZombieType::ZOMBIE_NEWSPAPER)
	{
		UpdateZombieNewspaper();
	}
	if (mZombieType == ZombieType::ZOMBIE_DIGGER)
	{
		UpdateZombieDigger();
	}
	if (mZombieType == ZombieType::ZOMBIE_JACK_IN_THE_BOX)
	{
		UpdateZombieJackInTheBox();
	}
	if (mZombieType == ZombieType::ZOMBIE_GARGANTUAR || mZombieType == ZombieType::ZOMBIE_REDEYE_GARGANTUAR)
	{
		UpdateZombieGargantuar();
	}
	if (mZombieType == ZombieType::ZOMBIE_BOBSLED)
	{
		UpdateZombieBobsled();
	}
	if (mZombieType == ZombieType::ZOMBIE_ZAMBONI)
	{
		UpdateZamboni();
	}
	if (mZombieType == ZombieType::ZOMBIE_LADDER)
	{
		UpdateLadder();
	}
	if (mZombieType == ZombieType::ZOMBIE_YETI)
	{
		UpdateYeti();
	}
	if (mZombieType == ZombieType::ZOMBIE_DANCER)
	{
		UpdateZombieDancer();
	}
	if (mZombieType == ZombieType::ZOMBIE_BACKUP_DANCER)
	{
		UpdateZombieBackupDancer();
	}
	if (mZombieType == ZombieType::ZOMBIE_PEA_HEAD)
	{
		UpdateZombiePeaHead();
	}
	if (mZombieType == ZombieType::ZOMBIE_JALAPENO_HEAD)
	{
		UpdateZombieJalapenoHead();
	}
	if (mZombieType == ZombieType::ZOMBIE_GATLING_HEAD)
	{
		UpdateZombieGatlingHead();
	}
	if (mZombieType == ZombieType::ZOMBIE_SQUASH_HEAD)
	{
		UpdateZombieSquashHead();
	}
}

int Zombie::HouseBreachX() const
{
	if (mZombieType == ZombieType::ZOMBIE_GARGANTUAR || mZombieType == ZombieType::ZOMBIE_REDEYE_GARGANTUAR || mZombieType == ZombieType::ZOMBIE_POLEVAULTER)
		return -150;
	if (mZombieType == ZombieType::ZOMBIE_CATAPULT || mZombieType == ZombieType::ZOMBIE_FOOTBALL || mZombieType == ZombieType::ZOMBIE_ZAMBONI)
		return -175;
	if (mZombieType == ZombieType::ZOMBIE_BACKUP_DANCER || mZombieType == ZombieType::ZOMBIE_DANCER || mZombieType == ZombieType::ZOMBIE_SNORKEL)
		return -130;
	return BOARD_EDGE;
}

void Zombie::CheckForBoardEdge()
{
	if (IsWalkingBackwards() && mPosX > 850.0f)
	{
		if (mMindControlled && mHasHead && !IsDeadOrDying() &&
			mApp->IsRelayRoomMatch() && mApp->mRelay && mApp->mRelay->HasUpstreamSeat())
		{
			mApp->mRelay->ReportBreach(*mBoard, *this, true);
			return;
		}
		DieNoLoot();
		return;
	}
	const int aEdgeX = HouseBreachX();
	if (mX <= aEdgeX && mHasHead)
	{
		if (mMindControlled)
		{
			if (!IsWalkingBackwards())
			{
				if (mApp->IsRelayRoomMatch() && mApp->mRelay && mApp->mRelay->HasDownstreamSeat())
					mApp->mRelay->ReportBreach(*mBoard, *this, false);
				else
					DieNoLoot();
			}
			return;
		}
		if (mApp->IsIZombieLevel())
		{
			DieNoLoot();
		}
		else if (mZombieType == ZombieType::ZOMBIE_YETI && mApp->mRelay)
		{
			mZombiePhase = ZombiePhase::PHASE_YETI_RUNNING;
			mHasObject = false;
			mPosX = static_cast<float>(aEdgeX + 1);
			mX = aEdgeX + 1;
			PickRandomSpeed();
		}
		else
		{
			if (mApp->mRelay)
				mApp->mRelay->ReportBreach(*mBoard, *this);
			else
				mBoard->ZombiesWon(this);
		}
	}
	if (mX <= aEdgeX + 70 && !mHasHead && !IsDeadOrDying() && mBodyHealth > 0)
	{
		TakeBodyDamage(mBodyHealth, 1U << DAMAGE_DOESNT_CAUSE_FLASH, SEED_NONE, -1);
	}
}

Plant* Board::ExplorerTarget(int col, int row)
{
	PlantsOnLawn cell{};
	GetPlantsOnLawn(col, row, &cell);
	// Never fall through an untargetable occupant onto its carrier.
	auto* plant = ExplorerState::Top(cell);
	if (!plant || !plant->IsInPlay() || plant->NotOnGround() || IsGoldenFlowerPot(plant) ||
		plant->BonkActive() || ExplorerState::ProtectedSeed(plant->mSeedType, plant->mIsAsleep))
		return nullptr;
	switch (plant->mState)
	{
	case STATE_FLOWERPOT_INVULNERABLE: case STATE_LILYPAD_INVULNERABLE:
	case STATE_SQUASH_LOOK: case STATE_SQUASH_PRE_LAUNCH: case STATE_SQUASH_RISING:
	case STATE_SQUASH_FALLING: case STATE_SQUASH_DONE_FALLING:
	case STATE_ICEBERG_WINDUP: case STATE_ICEBERG_RELEASE:
	case STATE_POTATO_RISING: case STATE_POTATO_MASHED:
		return nullptr;
	default:
		break;
	}
	if (plant->mSeedType == SEED_POTATOMINE && plant->mState == STATE_NOTREADY)
		return nullptr;
	return plant;
}

void Zombie::UpdateExplorer()
{
	if (mBoard && Weather::IsWetActive(*mBoard)) ExtinguishExplorer();
	if (IsSandstormFlying()) return;
	mExplorer.Tick();
	// Headless zombies can still walk in the normal phase while bleeding out.
	if (!mHasHead || mBodyHealth <= 0 || !IsOnBoard() || mApp->mGameScene != SCENE_PLAYING || mFromWave == ZOMBIE_WAVE_WINNER ||
		mMindControlled || !mExplorer.lit || mBlowingAway || mIsBlindBox || IsDeadOrDying() ||
		mZombiePhase != PHASE_ZOMBIE_NORMAL || mZombieHeight != HEIGHT_ZOMBIE_NORMAL ||
		mThrowMotion != ZombieThrowMotion::None || IsTangleKelpTarget())
		return;

	if (!mExplorer.burnCooldown && !mYuckyFace)
	{
		auto* plant = FindPlantTarget(ATTACKTYPE_CHEW);
		if (plant && plant == mBoard->ExplorerTarget(plant->mPlantCol, mRow))
        {
            if (plant->mSeedType == SEED_SOLAR_SAGE)
            {
                if (plant->TriggerSolarSage(this)) return;
                auto* state = SolarSageSideTable::Find(mBoard);
                const auto id = static_cast<PlantID>(mBoard->mPlants.DataArrayGetID(plant));
                if (!state || !state->casts.contains(id) || state->casts.at(id).age < 40 ||
                    SolarSageSideTable::Locked(plant->mSeedType, plant->mState)) return;
            }
			if (plant->mSeedType == SEED_ICEBERG_LETTUCE)
			{
				plant->TriggerIceberg(this);
				return;
			}
			LawnApp::PlantOwnerScope owner(*mApp, mBoard->SnowPlantOwner(plant));
			LawnApp::CoopOperatorScope op(*mApp, plant->mCoopOperator);
			if (mExplorer.Burn(*plant, *this))
			{
				++mBoard->mPlantsEaten;
				mBoard->mChallenge->ZombieAtePlant(plant);
			}
		}
	}
	if (IsDeadOrDying() || !mExplorer.CanThrow(mMindControlled, mHasHead, LAWN_TILE_WIDTH))
		return;
	int columns[MAX_GRID_SIZE_X], count = 0;
	for (int col = 0; col < MAX_GRID_SIZE_X; ++col)
		if (mBoard->ExplorerTarget(col, mRow))
			columns[count++] = col;
	if (count && mBoard->LaunchExplorerTorch(this, columns[Rand(count)]))
		mExplorer.Thrown();
}

void Zombie::UpdateTombRaiser()
{
	if (!mBoard || !mApp || !mApp->UsesRelayCombatRules())
	{
		if (TombRaiserSideTable::IsCasting(*this))
			TombRaiserSideTable::CancelCast(*this);
		return;
	}
	const bool eligible = mHasHead && mBodyHealth > 0 && IsOnBoard() && mApp->mGameScene == SCENE_PLAYING &&
		mFromWave != ZOMBIE_WAVE_WINNER && !mMindControlled && !mBlowingAway && !mIsBlindBox &&
		!IsDeadOrDying() && !IsSandstormFlying() && !mYuckyFace && mZombiePhase == PHASE_ZOMBIE_NORMAL &&
		mZombieHeight == HEIGHT_ZOMBIE_NORMAL && mThrowMotion == ZombieThrowMotion::None &&
		!IsTangleKelpTarget() && !mIsEating;
	if (!eligible)
	{
		if (TombRaiserSideTable::IsCasting(*this))
		{
			TombRaiserSideTable::CancelCast(*this);
			if (!IsDeadOrDying() && !mIsEating && !mYuckyFace && mHasHead && mBodyHealth > 0)
				StartWalkAnim(10);
		}
		return;
	}

	const auto cfg = TombRaiserSideTable::ReadConfig();
	auto& st = TombRaiserSideTable::GetOrCreate(*this);
	if (st.casting)
	{
		if (st.castRow != mRow)
		{
			st.CancelCast();
			StartWalkAnim(10);
			return;
		}
		Reanimation* body = mApp->ReanimationTryToGet(mBodyReanimID);
		if (body && body->TrackExists("anim_throw") && body->IsAnimPlaying("anim_throw"))
		{
			if (!st.boneReleased && (body->mLoopCount > 0 || body->mAnimTime >= (59.0f / 90.0f)))
			{
				st.boneReleased = true;
				if (st.castTriggerCol >= 0)
					st.furthestCol = (st.furthestCol < 0) ? st.castTriggerCol : std::min(st.furthestCol, st.castTriggerCol);
				if (st.pendingTargetCol >= 0 && st.pendingTargetRow >= 0 &&
					mBoard->LaunchTombRaiserBone(this, st.pendingTargetCol, st.pendingTargetRow))
					++st.throwsUsed;
			}
			if (body->mLoopCount > 0 || body->mAnimTime >= 1.0f)
			{
				st.CancelCast();
				StartWalkAnim(10);
			}
		}
		else
		{
			float step = IsMovingAtChilledSpeed() ? EnemyHexSlow(CHILLED_ANIM_RATE_FACTOR) : 1.0f;
			if (mBoard->HasRandomProjectilesMutator())
				step *= 1.5f;
			st.castProgress += step;
			st.castTicks = static_cast<int>(st.castProgress);
			if (!st.boneReleased && st.castProgress >= static_cast<float>(TombRaiserSideTable::ReleaseTick(cfg)))
			{
				st.boneReleased = true;
				if (st.castTriggerCol >= 0)
					st.furthestCol = (st.furthestCol < 0) ? st.castTriggerCol : std::min(st.furthestCol, st.castTriggerCol);
				if (st.pendingTargetCol >= 0 && st.pendingTargetRow >= 0 &&
					mBoard->LaunchTombRaiserBone(this, st.pendingTargetCol, st.pendingTargetRow))
					++st.throwsUsed;
			}
			if (st.castProgress >= static_cast<float>(TombRaiserSideTable::TotalCastTicks(cfg)))
			{
				st.CancelCast();
				StartWalkAnim(10);
			}
		}
		return;
	}

	const float centerX = mPosX + static_cast<float>(mZombieRect.mX) + static_cast<float>(mZombieRect.mWidth) * 0.5f;
	if (centerX > 760.0f)
		return;
	const int currentCol = std::clamp(
		mBoard->PixelToGridXKeepOnBoard(static_cast<int>(centerX), static_cast<int>(mPosY)),
		0, MAX_GRID_SIZE_X - 1);
	if (st.furthestCol < 0)
	{
		st.furthestCol = currentCol;
		return;
	}
	if (currentCol <= st.furthestCol - cfg.triggerIntervalTiles)
	{
		const uint32_t zid = static_cast<uint32_t>(mBoard->mZombies.DataArrayGetID(this));
		const auto target = TombRaiserSideTable::SelectTargetCell(*mBoard, mRow, currentCol, zid, st.castSeq++, cfg);
		if (target.Valid())
		{
			st.casting = true;
			st.boneReleased = false;
			st.castTicks = 0;
			st.castProgress = 0.0f;
			st.castRow = mRow;
			st.castTriggerCol = currentCol;
			st.pendingTargetRow = target.row;
			st.pendingTargetCol = target.col;
			if (auto* body = mApp->ReanimationTryToGet(mBodyReanimID); body && body->TrackExists("anim_throw"))
				PlayZombieReanim("anim_throw", REANIM_PLAY_ONCE_AND_HOLD, 10, cfg.throwAnimFps);
			UpdateAnimSpeed();
		}
		else
		{
			st.furthestCol = currentCol;
		}
	}
}

void Zombie::TickElementStatus()
{
	mElementResistance.Tick();
	if (mBodyHealth > 0)
		UpdateElement();
}

void Zombie::UpdatePlaying()
{
	if (mThrowMotion == ZombieThrowMotion::Bouncing || mThrowMotion == ZombieThrowMotion::Arriving)
	{
		mElementResistance.Tick();
		UpdateThrownZombie();
		return;
	}
	PVZP_ASSERT(mBodyHealth > 0 || mZombiePhase == ZombiePhase::PHASE_BOBSLED_CRASHING);

	if (const int aDamage = mReflectedStatus.AdvanceDamage(); aDamage > 0)
		TakeDamage(aDamage, (1U << DAMAGE_PYRO_TICK) | (1U << DAMAGE_SOURCE_RESOLVED));
	if (IsDeadOrDying())
		return;
	TickElementStatus();
	if (IsDeadOrDying())
		return;
	ZombieCcImmunitySideTable::TickZombie(*this);
	if (IsDeadOrDying())
		return;

	if (mGarlicWeakTimer > 0)
		--mGarlicWeakTimer;
	if (mBossExecuteCooldown > 0)
		--mBossExecuteCooldown;

	mGroanCounter--;
	int aZombiesCount = mBoard->mZombies.mSize;
	if (mGroanCounter == 0 && Rand(aZombiesCount) == 0 && mHasHead && mZombieType != ZombieType::ZOMBIE_BOSS && !mBoard->HasLevelAwardDropped())
	{
		float aPitch = 0.0f;
		if (mApp->IsLittleTroubleLevel())
		{
			aPitch = RandRangeFloat(40.0f, 50.0f);
		}

		if (mZombieType == ZombieType::ZOMBIE_GARGANTUAR)
		{
			mApp->PlayFoley(FoleyType::FOLEY_LOW_GROAN);
		}
		else if (mVariant)
		{
			mApp->PlayFoleyPitch(FoleyType::FOLEY_BRAINS, aPitch);
		}
		else if (mApp->mSukhbirMode)
		{
			mApp->PlayFoleyPitch(FoleyType::FOLEY_SUKHBIR, aPitch);
		}
		else
		{
			mApp->PlayFoleyPitch(FoleyType::FOLEY_GROAN, aPitch);
		}

		mGroanCounter = Rand(1000) + 500;
	}

	if (kelpSlowTimer > 0)
		--kelpSlowTimer;
	if (spikeSlowTimer > 0)
		--spikeSlowTimer;
	if (mPlantStunTimer > 0 && --mPlantStunTimer == 0)
		UpdateAnimSpeed();
	if (mElementReactions.mShockedVulnTimer > 0)
		--mElementReactions.mShockedVulnTimer;
	if (mElementReactions.mShockOverloadCd > 0)
		--mElementReactions.mShockOverloadCd;
	if (mElementReactions.mShockCdTimer > 0)
		--mElementReactions.mShockCdTimer;
	if (mElementReactions.mSuperconductCd > 0)
		--mElementReactions.mSuperconductCd;
	if (mElementReactions.mOverloadCd > 0)
		--mElementReactions.mOverloadCd;
	if (mElementReactions.mElectroCorrodeCd > 0)
		--mElementReactions.mElectroCorrodeCd;
	if (mElementReactions.mFrostPoisonCd > 0)
		--mElementReactions.mFrostPoisonCd;
	if (mElementReactions.mPyroPoisonCd > 0)
		--mElementReactions.mPyroPoisonCd;
	if (mElementReactions.mPyroPoisonDotTimer > 0)
	{
		--mElementReactions.mPyroPoisonDotTimer;
		mElementReactions.mPyroPoisonDotAccum += 20;
		const int aDotDmg = mElementReactions.mPyroPoisonDotAccum / 100;
		mElementReactions.mPyroPoisonDotAccum %= 100;
		const auto aSource = static_cast<SeedType>(mElementReactions.mPyroSource);
		const int anOwner = mElementReactions.mPyroOwner;
		const auto coopOperator = mElementReactions.mPyroCoopOperator;
		if (!mElementReactions.IsPyroDotActive())
			mElementReactions.EndPyroDot();
		if (aDotDmg > 0)
		{
			LawnApp::CoopOperatorScope coopScope(*mApp, coopOperator);
			constexpr unsigned int aDotFlags = (1U << DAMAGE_BYPASSES_SHIELD) |
				(1U << DAMAGE_DOESNT_CAUSE_FLASH) | (1U << DAMAGE_PYRO_TICK);
			const bool aHadHead = mHasHead;
			TakeDamage(aDotDmg, aDotFlags, aSource, DamageTag::Normal, anOwner, 0, 0, -1, 0, false, -1, 0, true);
			if (!mMindControlled && aSource != SEED_NONE && mApp->mRelay && !mBoard->IsLocalPlantOwner(anOwner) &&
				(IsDeadOrDying() || (aHadHead && !mHasHead)))
			{
				const auto anId = mBoard->ZombieGetID(this);
				mApp->mRelay->ReportPyroKill(*mBoard, *this, anId, aSource, anOwner, IsDeadOrDying());
			}
			if (IsDeadOrDying())
				return;
		}
	}
	if (mElementReactions.mShockParalyzeTimer > 0 && --mElementReactions.mShockParalyzeTimer == 0)
		UpdateAnimSpeed();
	if (IsSandstormFlying()) return;
	if (mIceTrapCounter > 0)
	{
		const int aThawStep = (mBoard && Weather::IsSnowBloverThawActive(*mBoard))
			? ActiveGameConfig::WeatherBloverThawSpeedMultiplier()
			: 1;
		mIceTrapCounter = std::max(0, mIceTrapCounter - aThawStep);
		if (mElement.IsActive(ElementType::Ice))
			mElement.ticks = mIceTrapCounter;
		if (mIceTrapCounter == 0)
		{
			AddAttachedParticle(75, 106, ParticleEffect::PARTICLE_ICE_TRAP_RELEASE);
			FinishFreeze();
			if (IsDeadOrDying())
				return;
		}
	}
	if (mChilledCounter > 0)
	{
		mChilledCounter--;
		if (mChilledCounter == 0)
		{
			UpdateAnimSpeed();
		}
	}
	if (mButteredCounter > 0)
	{
		mButteredCounter--;
		if (mButteredCounter == 0)
		{
			RemoveButter();
		}
	}
	if (mCorrodedTimer > 0)
	{
		mCorrodedTimer--;
		if (mCorrodedTimer == 0)
		{
			mCorrodeBonusPercent = 0;
			mCorrodeArmorExtraPercent = 0;
		}
		// Lightweight acid hint: occasional purple spore bubble, no extra UI bar.
		else if (mCorrodedTimer % 25 == 0)
			AddAttachedParticle(40, 60, ParticleEffect::PARTICLE_PUFF_SPLAT);
	}
	if (mAllyThrowCooldown > 0)
		--mAllyThrowCooldown;
	if (mZombiePhase == PHASE_IMP_GETTING_THROWN || mZombiePhase == PHASE_IMP_LANDING)
	{
		UpdateThrownZombie();
		return;
	}
	if (mZombiePhase == ZombiePhase::PHASE_RISING_FROM_GRAVE)
	{
		UpdateZombieRiseFromGrave();
		return;
	}

	if (mZombieType == ZOMBIE_TOMB_RAISER && IsImmobilizied() && TombRaiserSideTable::IsCasting(*this))
	{
		TombRaiserSideTable::CancelCast(*this);
		StartWalkAnim(10);
	}
	if (!IsImmobilizied())
	{
		if (mZombieType == ZOMBIE_EXPLORER)
		{
			UpdateExplorer();
			if (IsDeadOrDying()) return;
		}
		else if (mZombieType == ZOMBIE_TOMB_RAISER)
		{
			UpdateTombRaiser();
			if (IsDeadOrDying()) return;
		}
		const bool aBiteBeforeEntry = mBoard->mHasWaterwayMap && !mInPool &&
			(mZombiePhase == PHASE_DOLPHIN_WALKING || mZombiePhase == PHASE_DOLPHIN_WALKING_WITHOUT_DOLPHIN ||
				mZombiePhase == PHASE_SNORKEL_WALKING || mZombieType == ZOMBIE_DUCKY_TUBE);
		if (aBiteBeforeEntry)
			CheckIfPreyCaught();
		UpdateActions();
		UpdateZombiePosition();
		if (!aBiteBeforeEntry)
			CheckIfPreyCaught();
		UpdateTorchwoodBiteDamage();
		CheckForPool();
		if (mDead)
			return;
		CheckForHighGround();
		CheckForBoardEdge();
	}
	else if (mZombiePhase == PHASE_JACK_IN_THE_BOX_POPPING)
	{
		UpdateZombieJackInTheBox();
	}
	else if (mPlantStunTimer > 0 && mZombieHeight == ZombieHeight::HEIGHT_FALLING)
	{
		UpdateZombieFalling();
	}

	if (mZombieType == ZombieType::ZOMBIE_BOSS)
	{
		UpdateBoss();
	}

	if (!IsDeadOrDying() && mFromWave != Zombie::ZOMBIE_WAVE_WINNER)
	{
		bool isDying = !mHasHead;
		if (mZombieType == ZombieType::ZOMBIE_ZAMBONI || mZombieType == ZombieType::ZOMBIE_CATAPULT)
		{
			if (mBodyHealth < 200)
			{
				isDying = true;
			}
		}

		if (isDying && mBonkBleed == 0)
		{
			int aDamage = 1;
			if (mZombieType == ZombieType::ZOMBIE_YETI)
			{
				aDamage = 10;
			}
			if (mBodyMaxHealth >= 500)
			{
				aDamage = 3;
			}

			if (Rand(5) == 0)
			{
				// Head loss drains body health even when a helmet is still intact.
				if (!mHasHead)
					TakeBodyDamage(aDamage, 1U << DAMAGE_DOESNT_CAUSE_FLASH, SEED_NONE, -1);
				else
					TakeDamage(aDamage, 9U);
			}
		}
	}
}

bool Zombie::HasYuckyFaceImage()
{
	if (mBoard->mFutureMode)
		return false;

	return
		mZombieType == ZombieType::ZOMBIE_NORMAL ||
		mZombieType == ZombieType::ZOMBIE_TRAFFIC_CONE ||
		mZombieType == ZombieType::ZOMBIE_PAIL ||
		mZombieType == ZombieType::ZOMBIE_FLAG ||
		mZombieType == ZombieType::ZOMBIE_DOOR ||
		mZombieType == ZombieType::ZOMBIE_DUCKY_TUBE ||
		mZombieType == ZombieType::ZOMBIE_DANCER ||
		mZombieType == ZombieType::ZOMBIE_BACKUP_DANCER ||
		mZombieType == ZombieType::ZOMBIE_NEWSPAPER ||
		mZombieType == ZombieType::ZOMBIE_POLEVAULTER;
}

void Zombie::ShowYuckyFace(bool theShow)
{
	Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
	if (aBodyReanim == nullptr)
		return;

	if (HasYuckyFaceImage())
	{
		if (theShow)
		{
			aBodyReanim->SetImageOverride("anim_head1", IMAGE_REANIM_ZOMBIE_HEAD_GROSSOUT);
			aBodyReanim->AssignRenderGroupToTrack("anim_head2", RENDER_GROUP_HIDDEN);
			aBodyReanim->AssignRenderGroupToTrack("anim_head_jaw", RENDER_GROUP_HIDDEN);
			aBodyReanim->AssignRenderGroupToTrack("anim_tongue", RENDER_GROUP_HIDDEN);
		}
		else if (mHasHead)
		{
			aBodyReanim->SetImageOverride("anim_head1", nullptr);
			aBodyReanim->AssignRenderGroupToTrack("anim_head2", RENDER_GROUP_NORMAL);
			aBodyReanim->AssignRenderGroupToTrack("anim_head_jaw", RENDER_GROUP_NORMAL);
			if (mVariant)
			{
				aBodyReanim->AssignRenderGroupToTrack("anim_tongue", RENDER_GROUP_NORMAL);
			}
		}
	}
}

void Zombie::UpdateYuckyFace()
{
	mYuckyFaceCounter++;
	if (mYuckyFaceCounter > 20 && mYuckyFaceCounter < 170 && !HasYuckyFaceImage())
	{
		StopEating();
		mYuckyFaceCounter = 170;
		if (mBoard->CountZombiesOnScreen() <= 5 && mHasHead)
		{
			mApp->PlayFoley(FoleyType::FOLEY_YUCK);
		}
		else if (mBoard->CountZombiesOnScreen() <= 10 && mHasHead && Rand(2) == 0)
		{
			mApp->PlayFoley(FoleyType::FOLEY_YUCK);
		}
	}

	if (mYuckyFaceCounter > 270)
	{
		ShowYuckyFace(false);
		mYuckyFace = false;
		mYuckyFaceCounter = 0;
		return;
	}

	if (mYuckyFaceCounter == 70)
	{
		StopEating();
		ShowYuckyFace(true);
		if (mBoard->CountZombiesOnScreen() <= 5 && mHasHead)
		{
			mApp->PlayFoley(FoleyType::FOLEY_YUCK);
		}
		else if (mBoard->CountZombiesOnScreen() <= 10 && mHasHead && Rand(2) == 0)
		{
			mApp->PlayFoley(FoleyType::FOLEY_YUCK);
		}
	}
	if (mYuckyFaceCounter == 170)
	{
		StartWalkAnim(20);

		bool aCanGoUp = true;
		bool aCanGoDown = true;
		const auto aRowPool = [&](int aRow)
		{
			return mBoard->mHasWaterwayMap ? mBoard->IsPoolSquare(WaterwayColumn(), aRow) :
				mBoard->mPlantRow[aRow] == PLANTROW_POOL;
		};
		const bool aIsPool = aRowPool(mRow);
		if (!mBoard->RowCanHaveZombies(mRow - 1) || (!mBoard->mHasWaterwayMap && aRowPool(mRow - 1) != aIsPool))
		{
			aCanGoUp = false;
		}
		if (!mBoard->RowCanHaveZombies(mRow + 1) || (!mBoard->mHasWaterwayMap && aRowPool(mRow + 1) != aIsPool))
		{
			aCanGoDown = false;
		}

		if (!aCanGoDown && !aCanGoUp)
			return;

		const bool aGoDown = aCanGoDown && (!aCanGoUp || Rand(2) == 0);
		SetRow(mRow + (aGoDown ? 1 : -1));
		RefreshWaterwayAfterDisplacement();
		if (!mApp->IsIZombieLevel() && !mMindControlled && !IsDeadOrDying())
		{
			if (mGarlicWeaknessPending)
				mGarlicWeakTimer = GarlicStars::WeakDuration;
			mGarlicWeaknessPending = false;
			LawnApp::CoopOperatorScope coopScope(*mApp, mGarlicCoopOperator);
			mApp->RecordPlantStat(SEED_GARLIC, PlantStarStat::ZombiesRedirected, 1);
		}
	}
}

static void SettleCharmedYeti(Zombie& theZombie, int theOwnerSeat = -1)
{
	if (theZombie.mZombieType != ZOMBIE_YETI || theZombie.mMindControlled || theZombie.mDroppedLoot ||
		!theZombie.mBoard || !theZombie.mApp || !theZombie.mApp->UsesRelayCombatRules())
		return;

	Board& aBoard = *theZombie.mBoard;
	if (theOwnerSeat > 0 && theZombie.mApp->IsRelayRoomMatch() && !aBoard.IsLocalPlantOwner(theOwnerSeat))
		aBoard.ReportRelayCharmKill(&theZombie, theOwnerSeat);
	else
	{
		LawnApp::PlantOwnerScope aScope(*theZombie.mApp, theOwnerSeat);
		aBoard.ReportRelayKill(&theZombie);
	}
	theZombie.DropLoot();
}

void Zombie::AnimateChewSound()
{
	if (mZombiePhase == ZombiePhase::PHASE_SNORKEL_UP_TO_EAT)
		return;

	Plant* aPlant = FindPlantTarget(ZombieAttackType::ATTACKTYPE_CHEW);
	if (aPlant)
	{
		if (aPlant->mSeedType == SeedType::SEED_HYPNOSHROOM && !aPlant->mIsAsleep)
		{
			// Neither scripted unit may change allegiance.
			if (PuppeteerSideTable::IsUnit(mZombieType))
			{
				mApp->PlayFoley(FoleyType::FOLEY_FLOOP);
				aPlant->Die();
				return;
			}
			mApp->PlayFoley(FoleyType::FOLEY_FLOOP);
			aPlant->Die();

			// First-generation hypnosis: snapshot the current star state and the
			// planting player so death contagion can reuse both later.
			const PlantStarTier aHypnoStar = aPlant->ActiveStarEffects();
			const int anOwnerPlayer = mApp->IsRelayRoomMatch() ? mApp->mRelay->GetRoom().self : -1;
			Zombie* aHypnotized = this;
			if (mApp->GetRelayPerks().HasEffect(RelayPerkEffect::HypnoShroomGeneticMutation, SEED_HYPNOSHROOM))
			{
				constexpr ZombieType aMutations[] = {ZOMBIE_FOOTBALL, ZOMBIE_GARGANTUAR, ZOMBIE_TALLNUT_HEAD, ZOMBIE_JALAPENO_HEAD};
				int aWeights[std::size(aMutations)]{};
				int aTotal = 0;
				for (std::size_t i = 0; i < std::size(aMutations); ++i)
				{
					aWeights[i] = RelayPerkNumber("hypno-shroom-genetic-mutation",
						"mutationWeights." + std::to_string(static_cast<int>(aMutations[i])), 1, 0, 10000);
					aTotal += aWeights[i];
				}
				std::size_t aChoice = 0;
				if (aTotal == 0)
				{
					aChoice = Sexy::Rand(static_cast<int>(std::size(aMutations)));
				}
				else
				{
					int aRoll = Sexy::Rand(aTotal);
					while (aRoll >= aWeights[aChoice])
						aRoll -= aWeights[aChoice++];
				}
				const ZombieType aType = aMutations[aChoice];
				PreloadZombieResources(aType);
				if (aType == ZOMBIE_TALLNUT_HEAD || aType == ZOMBIE_JALAPENO_HEAD)
					Plant::PreloadPlantResources(aType == ZOMBIE_TALLNUT_HEAD ? SEED_TALLNUT : SEED_JALAPENO);
				if (Zombie* aMutation = mBoard->AddZombieInRow(aType, mRow, ZOMBIE_WAVE_DEBUG))
				{
					aMutation->mPosX = mPosX;
					aMutation->mPosY = mPosY;
					aMutation->mX = mX;
					aMutation->mY = mY;
					aMutation->mInPool = mInPool;
					aMutation->mOnHighGround = mOnHighGround;
					aMutation->mAltitude = mOnHighGround ? HIGH_GROUND_HEIGHT : 0.0f;
					aHypnotized = aMutation;
				}
			}
			// Only the original Yeti earns a reward, never the friendly replacement.
			if (aHypnotized != this && mZombieType == ZOMBIE_YETI && mApp->IsRelayScoreMode())
				aHypnotized->mNoSunDrop = true;
			aHypnotized->StartMindControlled();
			aHypnotized->mHypnoCoopOperator = aPlant->mCoopOperator;
			aHypnotized->ApplyHypnoStarSnapshot(aHypnoStar.hypnoHealthPercent, aHypnoStar.hypnoDamagePercent, anOwnerPlayer, aHypnoStar.hypnoContagion);
			if (!mApp->IsIZombieLevel())
			{
				LawnApp::CoopOperatorScope coopScope(*mApp, aPlant->mCoopOperator);
				mApp->RecordPlantStat(SeedType::SEED_HYPNOSHROOM, PlantStarStat::ZombiesHypnotized, 1);
			}
			mApp->AddPvzpParticle(mPosX + 60.0f, mPosY + 40.0f, mRenderOrder + 1, ParticleEffect::PARTICLE_MIND_CONTROL);
			if (aHypnotized != this)
			{
				SettleCharmedYeti(*this);
				DieNoLoot();
			}
			else
			{
				TrySpawnLevelAward();
				mVelX = 0.17f;
				mAnimTicksPerFrame = 18;
			}
			aHypnotized->UpdateAnimSpeed();
		}
		else if (aPlant->mSeedType == SeedType::SEED_GARLIC)
		{
			// Both units ignore garlic: forced lane changes invalidate the tether and recall path.
			if (PuppeteerSideTable::IsUnit(mZombieType))
			{
				mApp->PlayFoley(FoleyType::FOLEY_CHOMP);
				return;
			}
			if (!mYuckyFace)
			{
				mYuckyFace = true;
				mYuckyFaceCounter = 0;
				mGarlicWeaknessPending = aPlant->ActiveStarEffects().garlicWeakness;
				mGarlicCoopOperator = aPlant->mCoopOperator;
				UpdateAnimSpeed();
				mApp->PlayFoley(FoleyType::FOLEY_CHOMP);
			}
		}
		else
		{
			if (aPlant->mSeedType == SeedType::SEED_WALLNUT || aPlant->mSeedType == SeedType::SEED_TALLNUT || aPlant->mSeedType == SeedType::SEED_PUMPKINSHELL)
			{
				mApp->PlayFoley(FoleyType::FOLEY_CHOMP_SOFT);
			}
			else
			{
				mApp->PlayFoley(FoleyType::FOLEY_CHOMP);
			}
		}
	}
	else
	{
		if (mMindControlled)
		{
			mApp->PlayFoley(FoleyType::FOLEY_CHOMP_SOFT);
		}
		else
		{
			mApp->PlayFoley(FoleyType::FOLEY_CHOMP);
		}
	}
}

void Zombie::AnimateChewEffect()
{
	if (mZombiePhase == ZombiePhase::PHASE_SNORKEL_UP_TO_EAT)
		return;

	if (mApp->IsIZombieLevel())
	{
		GridItem* aBrain = mBoard->mChallenge->IZombieGetBrainTarget(this);
		if (aBrain)
		{
			aBrain->mTransparentCounter = std::max(aBrain->mTransparentCounter, 25);
			return;
		}
	}

	Plant* aPlant = FindPlantTarget(ZombieAttackType::ATTACKTYPE_CHEW);
	if (aPlant)
	{
		if (aPlant->mSeedType == SeedType::SEED_WALLNUT || aPlant->mSeedType == SeedType::SEED_TALLNUT)
		{
			int aRenderOrder = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_PROJECTILE, mRow, 0);
			ZombieDrawPosition aDrawPos;
			GetDrawPos(aDrawPos);

			float aPosX = mPosX + 37.0f;
			float aPosY = mPosY + 40.0f + aDrawPos.mBodyY;
			if (mZombieType == ZombieType::ZOMBIE_SNORKEL || mZombieType == ZombieType::ZOMBIE_DOLPHIN_RIDER)
			{
				aPosX -= 7.0f;
				aPosY += 70.0f;
			}
			else if (IsWalkingBackwards())
			{
				aPosX += 47.0f;
			}
			else if (mZombieType == ZombieType::ZOMBIE_BALLOON)
			{
				aPosY += 47.0f;
			}
			else if (mZombieType == ZombieType::ZOMBIE_IMP)
			{
				aPosX += 24.0f;
				aPosY += 40.0f;
			}

			mApp->AddPvzpParticle(aPosX, aPosY, aRenderOrder, ParticleEffect::PARTICLE_WALLNUT_EAT_SMALL);
		}

		aPlant->mEatenFlashCountdown = std::max(aPlant->mEatenFlashCountdown, 25);
	}
}

void Zombie::Animate()
{
	mPrevFrame = mFrame;
	if (mZombiePhase == ZombiePhase::PHASE_JACK_IN_THE_BOX_POPPING ||
		mZombiePhase == ZombiePhase::PHASE_NEWSPAPER_MADDENING ||
		mZombiePhase == ZombiePhase::PHASE_DIGGER_RISING ||
		mZombiePhase == ZombiePhase::PHASE_DIGGER_TUNNELING_PAUSE_WITHOUT_AXE ||
		mZombiePhase == ZombiePhase::PHASE_DIGGER_RISE_WITHOUT_AXE ||
		mZombiePhase == ZombiePhase::PHASE_DIGGER_STUNNED ||
		IsImmobilizied())
		return;

	mAnimCounter++;
	if (mYuckyFace)
	{
		UpdateYuckyFace();
	}

	if (mIsEating && mHasHead)
	{
		int aFrameLength = 6;
		if (mChilledCounter > 0)
		{
			aFrameLength = 12;
		}
		if (mAnimCounter >= mAnimFrames * aFrameLength)
		{
			mAnimCounter = aFrameLength;
		}
		mFrame = mAnimCounter / aFrameLength;

		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		if (aBodyReanim)
		{
			float aLeftHandTime = 0.14f;
			float aRightHandTime = 0.68f;
			if (mZombieType == ZombieType::ZOMBIE_POLEVAULTER)
			{
				aLeftHandTime = 0.38f;
				aRightHandTime = 0.8f;
			}
			else if (mZombieType == ZombieType::ZOMBIE_NEWSPAPER || mZombieType == ZombieType::ZOMBIE_LADDER)
			{
				aLeftHandTime = 0.42f;
				aRightHandTime = 0.42f;
			}
			else if (mZombieType == ZombieType::ZOMBIE_JACK_IN_THE_BOX)
			{
				aLeftHandTime = 0.53f;
				aRightHandTime = 0.53f;
			}
			else if (mZombieType == ZombieType::ZOMBIE_BOBSLED)
			{
				aLeftHandTime = 0.33f;
				aRightHandTime = 0.83f;
			}
			else if (mZombieType == ZombieType::ZOMBIE_IMP)
			{
				aLeftHandTime = 0.33f;
				aRightHandTime = 0.79f;
			}

			if (aBodyReanim->ShouldTriggerTimedEvent(aLeftHandTime) || aBodyReanim->ShouldTriggerTimedEvent(aRightHandTime))
			{
				AnimateChewSound();
				if (mDead)
					return;
				AnimateChewEffect();
			}
		}
		else
		{
			if (mAnimCounter == 4 * aFrameLength)
			{
				AnimateChewSound();
				if (mDead)
					return;
			}
			if (mAnimCounter == 7 * aFrameLength && !mMindControlled)
			{
				AnimateChewEffect();
			}
		}
	}
	else
	{
		if (mAnimCounter >= mAnimFrames * mAnimTicksPerFrame)
		{
			mAnimCounter = 0;
		}
		mFrame = mAnimCounter / mAnimTicksPerFrame;
	}
}

/*
void Zombie::DrawZombie(Graphics* g, const ZombieDrawPosition& theDrawPos)
{
    switch (mZombieType)
    {
    case ZombieType::ZOMBIE_NORMAL:
    case ZombieType::ZOMBIE_FLAG:
    case ZombieType::ZOMBIE_TRAFFIC_CONE:
    case ZombieType::ZOMBIE_PAIL:
    case ZombieType::ZOMBIE_NEWSPAPER:
    case ZombieType::ZOMBIE_DOOR:
    case ZombieType::ZOMBIE_FOOTBALL:
    case ZombieType::ZOMBIE_DOLPHIN_RIDER:
    case ZombieType::ZOMBIE_LADDER:
    //case ZombieType::ZOMBIE_DOG_WALKER:
    //  DrawZombieWithParts(g, theDrawPos);
    //  break;

    //case ZombieType::ZOMBIE_DOG:
    //    DrawZombiePart(g, IMAGE_ZOMBIEDOG, mIsEating ? ZombieParts::PART_HEAD : ZombieParts::PARTS_BODY, mFrame, theDrawPos);
    //    break;

    //case ZombieType::ZOMBIE_PROPELLER:
    //    DrawZombiePart(g, IMAGE_PROPELLERZOMBIE, ZombieParts::PARTS_BODY, mFrame, theDrawPos);
    //    break;

    //case ZombieType::ZOMBIE_POLEVAULTER:
    //case ZombieType::ZOMBIE_DANCER:
    //case ZombieType::ZOMBIE_BACKUP_DANCER:
    //case ZombieType::ZOMBIE_DUCKY_TUBE:
    //case ZombieType::ZOMBIE_SNORKEL:
    //case ZombieType::ZOMBIE_ZAMBONI:
    //case ZombieType::ZOMBIE_BOBSLED:
    //case ZombieType::ZOMBIE_JACK_IN_THE_BOX:
    //case ZombieType::ZOMBIE_BALLOON:
    //case ZombieType::ZOMBIE_DIGGER:
    //case ZombieType::ZOMBIE_POGO:
    //case ZombieType::ZOMBIE_YETI:
    //case ZombieType::ZOMBIE_BUNGEE:
    //case ZombieType::ZOMBIE_CATAPULT:
    //case ZombieType::ZOMBIE_GARGANTUAR:
    //case ZombieType::ZOMBIE_IMP:
    //case ZombieType::ZOMBIE_BOSS:
    //    PVZP_ASSERT(false);
    //    break;

    default:
        PVZP_ASSERT(false);
        break;
    }
}
*/

bool Zombie::IsWalkingBackwards()
{
	if (mZombieType == ZombieType::ZOMBIE_DIGGER)
	{
		bool aDiggerRight = false;
		if (mZombiePhase == ZombiePhase::PHASE_DIGGER_RISING || mZombiePhase == ZombiePhase::PHASE_DIGGER_STUNNED || mZombiePhase == ZombiePhase::PHASE_DIGGER_WALKING)
		{
			aDiggerRight = true;
		}
		else if (mZombiePhase == ZombiePhase::PHASE_ZOMBIE_DYING || mZombiePhase == ZombiePhase::PHASE_ZOMBIE_BURNED || mZombiePhase == ZombiePhase::PHASE_ZOMBIE_MOWERED)
		{
			aDiggerRight = mHasObject;
		}
		return mMindControlled ? !aDiggerRight : aDiggerRight;
	}

	if (mMindControlled)
		return true;

	if (mZombieHeight == ZombieHeight::HEIGHT_ZOMBIQUARIUM)
	{
		if (mVelZ < 1.5707964f || mVelZ > 4.712389f)
		{
			return true;
		}
	}

	return mZombieType == ZombieType::ZOMBIE_YETI && !mHasObject;
}

void Zombie::DrawZombiePart(Graphics* g, Image* theImage, int theFrame, int theRow, const ZombieDrawPosition& theDrawPos)
{
	// normally never called

	int aCelWidth = theImage->GetCelWidth();
	int aCelHeight = theImage->GetCelHeight();
	float anOffsetX = theDrawPos.mImageOffsetX;
	float anOffsetY = theDrawPos.mImageOffsetY + theDrawPos.mBodyY;
	if (mZombiePhase == ZombiePhase::PHASE_POLEVAULTER_IN_VAULT)
	{
		anOffsetX -= 120.0f;
		anOffsetY -= 120.0f;
	}
	if (mZombiePhase == ZombiePhase::PHASE_DIGGER_TUNNELING)
	{
		anOffsetY += 50.0f;
	}
	if (mZombieType == ZombieType::ZOMBIE_ZAMBONI)
	{
		anOffsetY -= 19.0f;
	}

	float aDrawHeight = aCelHeight;
	if (theDrawPos.mClipHeight > CLIP_HEIGHT_LIMIT)
	{
		aDrawHeight = std::clamp(aCelHeight - theDrawPos.mClipHeight, 0.0f, static_cast<float>(aCelHeight));
	}

	int anAlpha = 255;
	if (mZombieFade >= 0)
	{
		anAlpha = std::clamp(255 * mZombieFade / 10, 0, 255);
		g->SetColorizeImages(true);
		g->SetColor(Color(255, 255, 255, anAlpha));
	}

	bool aMirror = false;
	if (mZombiePhase == ZombiePhase::PHASE_DANCER_DANCING_IN || mZombiePhase == ZombiePhase::PHASE_DANCER_DANCING_LEFT)
	{
		int aFrame = GetDancerFrame();
		if (!mIsEating && (aFrame == 12 || aFrame == 13 || aFrame == 14 || aFrame == 18 || aFrame == 19 || aFrame == 20))
		{
			aMirror = true;
			anOffsetX -= 30.0f;
		}
	}
	if (aMirror)
	{
		anOffsetX = -anOffsetX;
	}

	Rect aSrcRect(theFrame * aCelWidth, theRow * aCelHeight, aCelWidth, aDrawHeight);
	Rect aDestRect(anOffsetX, anOffsetY, aCelWidth, aDrawHeight);
	if (mZombiePhase == ZombiePhase::PHASE_ZOMBIE_BURNED)
	{
		if (mMindControlled)
		{
			aMirror = true;
		}

		g->SetColorizeImages(true);
		g->SetColor(Color::Black);
		g->DrawImageMirror(theImage, aDestRect, aSrcRect, aMirror);
	}
	else if (mMindControlled)
	{
		aMirror = true;
		g->SetColorizeImages(true);
		Color aMincontrolledColor = ZOMBIE_MINDCONTROLLED_COLOR;
		aMincontrolledColor.mAlpha = anAlpha;
		g->SetColor(aMincontrolledColor);
		g->DrawImageMirror(theImage, aDestRect, aSrcRect, aMirror);

		g->SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
		g->DrawImageMirror(theImage, aDestRect, aSrcRect, aMirror);
		g->SetDrawMode(Graphics::DRAWMODE_NORMAL);
	}
	else if (mChilledCounter > 0 || mIceTrapCounter > 0)
	{
		g->SetColorizeImages(true);
		g->SetColor(Color(75, 75, 255, anAlpha));
		g->DrawImageMirror(theImage, aDestRect, aSrcRect, aMirror);

		g->SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
		g->DrawImageMirror(theImage, aDestRect, aSrcRect, aMirror);
		g->SetDrawMode(Graphics::DRAWMODE_NORMAL);
	}
	else
	{
		g->DrawImageMirror(theImage, aDestRect, aSrcRect, aMirror);
	}

	if (mJustGotShotCounter > 0)
	{
		g->SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
		g->SetColorizeImages(true);
		int aGrayness = mJustGotShotCounter * 10;
		g->SetColor(Color(aGrayness, aGrayness, aGrayness, 255));
		g->DrawImageMirror(theImage, aDestRect, aSrcRect, aMirror);
		g->SetDrawMode(Graphics::DRAWMODE_NORMAL);
	}

	g->SetColorizeImages(false);
}


/*
void Zombie::DrawZombieHead(Graphics* g, const ZombieDrawPosition& theDrawPos, int theFrame)
{

    if (mYuckyFace)
    {
        DrawZombiePart(g, IMAGE_ZOMBIE, mFrame, ZombieParts::PART_HEAD_YUCKY, theDrawPos);
        return;
    }

    if (mIsEating)
    {
        DrawZombiePart(g, IMAGE_ZOMBIE, mFrame, ZombieParts::PART_HEAD_EATING, theDrawPos);

        if (mHelmHealth == 0)
        {
            DrawZombiePart(g, IMAGE_ZOMBIE, 5, ZombieParts::PART_HAIR, theDrawPos);
        }
    }
    else
    {
        DrawZombiePart(g, IMAGE_ZOMBIE, mFrame, ZombieParts::PART_HEAD, theDrawPos);

        if (mVariant)
        {
            DrawZombiePart(g, IMAGE_ZOMBIE, theFrame, ZombieParts::PART_TONGUE, theDrawPos);
        }

        if (mHelmHealth == 0)
        {
            DrawZombiePart(g, IMAGE_ZOMBIE, theFrame, ZombieParts::PART_HAIR, theDrawPos);
        }
    }

}
*/

/*
void Zombie::DrawZombieWithParts(Graphics* g, const ZombieDrawPosition& theDrawPos)
{

    int aFrame = mIsEating ? 0 : mFrame;
    DrawZombiePart(g, IMAGE_ZOMBIE, aFrame, ZombieParts::PARTS_BODY, theDrawPos);

    if (mHasArm && mBodyReanimID == ReanimationID::REANIMATIONID_NULL)
    {
        if (mZombiePhase == ZombiePhase::PHASE_WALKING_DOG && mHasHead)
        {
            ZombieDrawPosition theDrawPosLeash = theDrawPos;
            theDrawPosLeash.mImageOffsetX -= 14.0f;
            theDrawPosLeash.mImageOffsetY += 10.0f;
            DrawZombiePart(g, IMAGE_ZOMBIE, aFrame, ZombieParts::PART_ARM_LEASH, theDrawPosLeash);
        }
        else
        {
            DrawZombiePart(g, IMAGE_ZOMBIE, aFrame, ZombieParts::PART_ARM, theDrawPos);
        }
    }

    if (mHasHead && mBodyReanimID == ReanimationID::REANIMATIONID_NULL)
    {
        DrawZombieHead(g, theDrawPos, aFrame);
    }

}
*/

void Zombie::UpdateReanim()
{
	if (mElectricCharred)
		return; // The terminal animation slot is frozen, not a mower transform.
	Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
	if (aBodyReanim == nullptr || aBodyReanim->mDead)
		return;

	if (mZombieType == ZombieType::ZOMBIE_CATAPULT)
	{
		if (GetBodyDamageIndex() == 2 || mZombiePhase == ZombiePhase::PHASE_ZOMBIE_DYING)
		{
			Reanimation* aReanim = mApp->ReanimationGet(mBodyReanimID);
			if (mSummonCounter != 0)  // Non-zero means the catapult still carries balls.
			{
				aReanim->SetImageOverride("Zombie_catapult_pole", IMAGE_REANIM_ZOMBIE_CATAPULT_POLE_DAMAGE_WITHBALL);
			}
			else
			{
				aReanim->SetImageOverride("Zombie_catapult_pole", IMAGE_REANIM_ZOMBIE_CATAPULT_POLE_DAMAGE);
			}
		}
		else if (mSummonCounter == 0)
		{
			aBodyReanim->SetImageOverride("Zombie_catapult_pole", IMAGE_REANIM_ZOMBIE_CATAPULT_POLE);
		}
	}

	ZombieDrawPosition aDrawPos;
	GetDrawPos(aDrawPos);
	float anOffsetX = aDrawPos.mImageOffsetX + 15.0f;
	float anOffsetY = aDrawPos.mImageOffsetY + aDrawPos.mBodyY - 28.0f + 20.0f;
	if (aBodyReanim->IsNewspaperLungePose())
	{
		const float anAirProgress = std::clamp(aBodyReanim->mAnimTime * 3.0f - 1.0f, 0.0f, 1.0f);
		const float aHeight = static_cast<float>(ActiveGameConfig::Int("zombie_mechanics.newspaper_lunge_height_pixels", 24, 0, 120));
		anOffsetY -= 4.0f * aHeight * anAirProgress * (1.0f - anAirProgress);
	}
	if ((mZombieType == ZombieType::ZOMBIE_ZAMBONI || mZombieType == ZombieType::ZOMBIE_CATAPULT) && mZombiePhase != ZombiePhase::PHASE_ZOMBIE_BURNED)
	{
		if (mZombiePhase == ZombiePhase::PHASE_ZOMBIE_DYING)
		{
			float aShakeRange = PvzpAnimateCurveFloatTime(0.7f, 1.0f, aBodyReanim->mAnimTime, 0.0f, 1.0f, PvzpCurves::CURVE_EASE_OUT);
			anOffsetX += RandRangeFloat(-aShakeRange, aShakeRange);
			anOffsetY += RandRangeFloat(-aShakeRange, aShakeRange);
		}
		else if (mBodyHealth < 200)
		{
			anOffsetX += RandRangeFloat(-1.0f, 1.0f);
			anOffsetY += RandRangeFloat(-1.0f, 1.0f);
		}
	}
	if (mZombieType == ZombieType::ZOMBIE_FOOTBALL && mScaleZombie < 1.0f)
	{
		anOffsetY += 20.0f - mScaleZombie * 20.0f;
	}

	bool anOpposite = false;
	if (IsWalkingBackwards())
	{
		anOpposite = true;
	}
	if (mZombieType == ZombieType::ZOMBIE_DANCER || mZombieType == ZombieType::ZOMBIE_BACKUP_DANCER)
	{
		anOpposite = false;

		if (mZombiePhase == ZombiePhase::PHASE_DANCER_DANCING_IN)
		{
			if (!mIsEating)
			{
				anOpposite = true;
			}
		}

		if (mMindControlled)
		{
			anOpposite = !anOpposite;
		}
	}
	// The Explorer / Tomb Raiser root is the midpoint between the feet, not the upper left.
	if ((aBodyReanim->mReanimationType == REANIM_EXPLORER || aBodyReanim->mReanimationType == REANIM_TOMB_RAISER) &&
		!aBodyReanim->TrackExists("anim_head1"))
	{
		anOffsetX = aDrawPos.mImageOffsetX + 35.0f + 30.0f * mScaleZombie;
		anOffsetY = aDrawPos.mImageOffsetY + aDrawPos.mBodyY + 120.0f * mScaleZombie;
	}
	else if (anOpposite)
	{
		anOffsetX += 90.0f * mScaleZombie;
	}

	aBodyReanim->mOverlayMatrix.m01 = 0.0f;
	aBodyReanim->mOverlayMatrix.m10 = 0.0f;
	aBodyReanim->mOverlayMatrix.m20 = 0.0f;
	aBodyReanim->mOverlayMatrix.m11 = 0.0f;
	aBodyReanim->mOverlayMatrix.m21 = 0.0f;
	aBodyReanim->OverrideScale(mScaleZombie, mScaleZombie);
	aBodyReanim->SetPosition(anOffsetX + 30.0f - mScaleZombie * 30.0f, anOffsetY + 120.0f - mScaleZombie * 120.0f);
	const auto* protoState = PuppeteerSideTable::TryGet(*this);
	if (mFromWave == ZOMBIE_WAVE_PUPPETEER &&
        protoState && (protoState->boss == 1 || protoState->boss == 11) &&
        aBodyReanim->TrackExists("anchor_shoulder"))
    {
        aBodyReanim->OverrideScale(1.0f, 1.0f);
        aBodyReanim->SetPosition(aDrawPos.mImageOffsetX,
            aDrawPos.mImageOffsetY + aDrawPos.mBodyY);
    }
    else if (anOpposite)
	{
		aBodyReanim->mOverlayMatrix.m00 = -mScaleZombie;
	}
	if (mThrowMotion == ZombieThrowMotion::Bouncing && mZombiePhase == PHASE_IMP_GETTING_THROWN)
	{
		auto& aMatrix = aBodyReanim->mOverlayMatrix;
		const float aPivotX = aMatrix.m02 + 65.0f;
		const float aPivotY = aMatrix.m12 + 72.0f;
		aMatrix.Translate(-aPivotX, -aPivotY);
		aMatrix.RotateRad(mThrowMotionTicks * (mBounceSource == ZombieBounceSource::Blover ? 0.31f : 0.42f));
		aMatrix.Translate(aPivotX, aPivotY);
	}

	Reanimation* aMoweredReanim = mApp->ReanimationTryToGet(mMoweredReanimID);
	if (aMoweredReanim)
	{
		aMoweredReanim->Update();

		SexyTransform2D aOverlayMatrix;
		aMoweredReanim->GetAttachmentOverlayMatrix(0, aOverlayMatrix);
		aOverlayMatrix.m00 *= aBodyReanim->mOverlayMatrix.m00;
		aOverlayMatrix.m10 *= aBodyReanim->mOverlayMatrix.m00;
		aOverlayMatrix.m01 *= aBodyReanim->mOverlayMatrix.m11;
		aOverlayMatrix.m11 *= aBodyReanim->mOverlayMatrix.m11;
		aOverlayMatrix.m02 *= aBodyReanim->mOverlayMatrix.m00;
		aOverlayMatrix.m12 *= aBodyReanim->mOverlayMatrix.m11;
		aOverlayMatrix.m02 += aBodyReanim->mOverlayMatrix.m11;
		aOverlayMatrix.m12 += aBodyReanim->mOverlayMatrix.m12;
		aBodyReanim->mOverlayMatrix = aOverlayMatrix;
	}

	aBodyReanim->Update();
	aBodyReanim->PropogateColorToAttachments();
}

BobsledDrawInfo Zombie::GetBobsledDrawInfo(const ZombieDrawPosition& theDrawPos, bool theBeforeZombie)
{
	int aPosition = GetBobsledPosition();
	bool aDrawFront = false;
	bool aDrawBack = false;
	Zombie* aZombieLeader;
	if (mFromWave == Zombie::ZOMBIE_WAVE_CUTSCENE)
	{
		aZombieLeader = this;
	}
	else
	{
		if (aPosition == -1)
		{
			return {};
		}
		if (aPosition == 0)
		{
			aZombieLeader = this;
		}
		else
		{
			aZombieLeader = mBoard->ZombieGet(mRelatedZombieID);
		}
	}

	if (mFromWave == Zombie::ZOMBIE_WAVE_CUTSCENE)
	{
		if (theBeforeZombie)  // seed-picker cutscene: draw sled back, zombie, then sled front
		{
			aDrawBack = true;
		}
		else
		{
			aDrawFront = true;
		}
	}
	else if (mZombiePhase == ZombiePhase::PHASE_BOBSLED_CRASHING)
	{
		if (aPosition == 0 && !theBeforeZombie)  // crashed: draw sled back and front after the leader zombie
		{
			aDrawFront = true;
			aDrawBack = true;
		}
	}
	else if (mZombiePhase == ZombiePhase::PHASE_BOBSLED_SLIDING || mZombiePhase == ZombiePhase::PHASE_ZOMBIE_BURNED)
	{
		if (aPosition == 2 && theBeforeZombie)  // sliding or burned: draw sled back and front before the 2nd zombie
		{
			aDrawFront = true;
			aDrawBack = true;
		}
	}
	else if (mZombiePhase == ZombiePhase::PHASE_BOBSLED_BOARDING)
	{
		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		if (aBodyReanim->mAnimTime < 0.5f)  // while airborne: draw sled back and front before the 2nd zombie
		{
			if (aPosition == 2 && theBeforeZombie)
			{
				aDrawFront = true;
				aDrawBack = true;
			}
		}
		else if (aPosition == 0 && !theBeforeZombie)  // once boarded: draw sled front after the leader zombie
		{
			aDrawFront = true;
		}
		else if (aPosition == 3 && theBeforeZombie)  // once boarded: draw sled back before the last zombie
		{
			aDrawBack = true;
		}
	}

	if (!aDrawFront && !aDrawBack)
		return {};

	BobsledDrawInfo info;
	info.x = aZombieLeader->mPosX + theDrawPos.mImageOffsetX - mPosX - 76.0f;
	info.y = 15.0f;
	info.drawFront = aDrawFront;
	info.flash = aZombieLeader->mJustGotShotCounter * 10;
	if (mZombiePhase == ZombiePhase::PHASE_BOBSLED_CRASHING)
	{
		info.damageStage = 3;
		info.tint.mAlpha = PvzpAnimateCurve(30, 0, mPhaseCounter, 255, 0, PvzpCurves::CURVE_LINEAR);
		info.x += (BOBSLED_CRASH_TIME - mPhaseCounter) * mVelX / ZOMBIE_LIMP_SPEED_FACTOR;  // rewind to the position where the crash started
		info.x -= PvzpAnimateCurveFloat(BOBSLED_CRASH_TIME, 0, mPhaseCounter, 0.0f, 50.0f, PvzpCurves::CURVE_EASE_OUT);  // horizontal slide from the sled's momentum
		info.y += PvzpAnimateCurveFloat(BOBSLED_CRASH_TIME, 75, mPhaseCounter, 5.0f, 10.0f, PvzpCurves::CURVE_LINEAR);
	}
	else
	{
		info.damageStage = std::min(aZombieLeader->GetHelmDamageIndex(), 3);
	}
	info.drawBack = aDrawBack && info.damageStage != 3;
	if (mZombiePhase == ZombiePhase::PHASE_ZOMBIE_BURNED)
		info.tint = Color::Black;
	return info;
}

void Zombie::DrawBobsledReanim(Graphics* g, const ZombieDrawPosition& theDrawPos, bool theBeforeZombie)
{
	const auto info = GetBobsledDrawInfo(theDrawPos, theBeforeZombie);
	if (!info.drawBack && !info.drawFront)
		return;
	Image* const fronts[] = { IMAGE_ZOMBIE_BOBSLED1, IMAGE_ZOMBIE_BOBSLED2, IMAGE_ZOMBIE_BOBSLED3, IMAGE_ZOMBIE_BOBSLED4 };
	const auto drawSled = [&]
	{
		if (info.drawBack)
			g->DrawImageF(IMAGE_ZOMBIE_BOBSLED_INSIDE, info.x, info.y);
		if (info.drawFront)
			g->DrawImageF(fronts[info.damageStage], info.x, info.y);
	};

	if (info.tint != Color::White)
	{
		g->SetColorizeImages(true);
		g->SetColor(info.tint);
	}
	drawSled();

	if (info.flash > 0)
	{
		g->SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
		g->SetColorizeImages(true);
		g->SetColor(Color(info.flash, info.flash, info.flash, 255));
		drawSled();
		g->SetDrawMode(Graphics::DRAWMODE_NORMAL);
	}

	g->SetColorizeImages(false);
}

void Zombie::DrawBungeeReanim(Graphics* g)
{
	Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
	// float anOffsetY = theDrawPos.mBodyY + theDrawPos.mImageOffsetY + 14.0f;
	DrawBungeeCord(g, -22);
	aBodyReanim->Draw(g);

	if (IsPayloadBungee())
	{
		if (auto* aPayload = GetBungeePayload())
		{
			Graphics aDropGraphics(*g);
			aDropGraphics.mTransX += aPayload->mX - mX;
			aDropGraphics.mTransY += aPayload->mY - mY + BungeePayloadDrawOffsetY(*aPayload);
			ZombieDrawPosition aPayloadPosition;
			aPayload->GetDrawPos(aPayloadPosition);
			aPayload->DrawReanim(&aDropGraphics, aPayloadPosition, RENDER_GROUP_NORMAL);
		}
	}
	else
	{
		Zombie* aDroppedZombie = mBoard->ZombieTryToGet(mRelatedZombieID);
		if (aDroppedZombie)
		{
			Graphics aDropGraphics(*g);
			aDropGraphics.mTransY -= mAltitude;
			aDropGraphics.mTransX += aDroppedZombie->mPosX - mPosX;

			ZombieDrawPosition aDroppedDrawPos;
			aDroppedZombie->GetDrawPos(aDroppedDrawPos);
			aDroppedZombie->DrawReanim(&aDropGraphics, aDroppedDrawPos, RENDER_GROUP_NORMAL);
		}
		else
		{
			Plant* aPlant = mBoard->mPlants.DataArrayTryToGet(static_cast<unsigned int>(mTargetPlantID));
			if (aPlant)
			{
				Graphics aPlantGraphics(*g);
				aPlantGraphics.mTransY += 30.0f - mAltitude;
				if (mZombiePhase == ZombiePhase::PHASE_BUNGEE_RISING)
				{
					if (aPlant->mSeedType == SeedType::SEED_SPIKEWEED || aPlant->mSeedType == SeedType::SEED_SPIKEROCK)
					{
						aPlantGraphics.mTransY -= 34.0f;
					}
				}
				if (aPlant->mPlantCol <= 4 && mBoard->StageHasRoof())
				{
					aPlantGraphics.mTransY += 10;
				}

				aPlant->Draw(&aPlantGraphics);
			}
		}
	}

	aBodyReanim->DrawRenderGroup(g, RENDER_GROUP_ARMS);
}

void Zombie::DrawBungeeTarget(Graphics* g)
{
	float x, y;
	if (GetBungeeTarget(x, y))
		g->DrawImageF(IMAGE_BUNGEETARGET, x, y);
}

bool Zombie::GetBungeeTarget(float& aTargetX, float& aTargetY)
{
	if (!IsOnBoard() || mApp->IsFinalBossLevel())
		return false;

	if (mZombiePhase == ZombiePhase::PHASE_BUNGEE_HIT_OUCHY || mZombiePhase == ZombiePhase::PHASE_BUNGEE_RISING)
		return false;

	if (IsPayloadBungee())
	{
		if (mTargetCol < 1)
			return false;
	}
	else
	{
		if (mTargetCol < 0 || mRelatedZombieID != ZombieID::ZOMBIEID_NULL)
			return false;
	}

	ZombieDrawPosition aDrawPos;
	GetDrawPos(aDrawPos);
	aTargetX = mX + 10.0f;
	aTargetY = mY + 60.0f + aDrawPos.mBodyY + aDrawPos.mImageOffsetY;
	if (mZombiePhase == ZombiePhase::PHASE_BUNGEE_DIVING || mZombiePhase == ZombiePhase::PHASE_BUNGEE_DIVING_SCREAMING)
	{
		aTargetX += PvzpAnimateCurveFloat(BUNGEE_ZOMBIE_HEIGHT, BUNGEE_ZOMBIE_HEIGHT - 400, static_cast<int>(mAltitude), 30.0f, 0.0f, PvzpCurves::CURVE_LINEAR);
		aTargetY += PvzpAnimateCurveFloat(BUNGEE_ZOMBIE_HEIGHT, BUNGEE_ZOMBIE_HEIGHT - 400, static_cast<int>(mAltitude), -600.0f, 0.0f, PvzpCurves::CURVE_LINEAR);
	}

	aTargetY += mAltitude;
	return true;
}

bool Zombie::GetDancerSpotlight(Color& color)
{
	if (mZombiePhase == PHASE_DANCER_DANCING_IN || mZombiePhase == PHASE_DANCER_SNAPPING_FINGERS ||
		mZombiePhase == PHASE_ZOMBIE_NORMAL || mZombiePhase == PHASE_ZOMBIE_DYING || mApp->mGameScene == SCENE_ZOMBIES_WON)
		return false;
	static const Color colors[] = {
		Color(250, 250, 160), Color(114, 234, 170), Color(216, 126, 202), Color(90, 110, 140), Color(240, 90, 130)
	};
	color = colors[mZombieAge >= 700 ? mZombieAge / 100 * 7 % 5 : 0];
	return true;
}

void Zombie::DrawDancerReanim(Graphics* g)
{
	Color aSpotLightColor;
	const bool aDrawSpotLight = GetDancerSpotlight(aSpotLightColor);
	if (aDrawSpotLight)
	{
		g->SetColorizeImages(true);
		g->SetColor(aSpotLightColor);
		PvzpDrawImageScaledF(g, IMAGE_SPOTLIGHT2, -30.0f, 60.0f, 4.0f, 4.0f);
		g->SetColorizeImages(false);
	}

	Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
	aBodyReanim->Draw(g);

	if (aDrawSpotLight)
	{
		g->SetColorizeImages(true);
		g->SetColor(aSpotLightColor);
		PvzpDrawImageScaledF(g, IMAGE_SPOTLIGHT, -30.0f, -480.0f, 4.0f, 4.0f);
		g->SetColorizeImages(false);
	}
}

void Zombie::DrawReanim(Graphics* g, const ZombieDrawPosition& theDrawPos, int theBaseRenderGroup)
{
	Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
	if (aBodyReanim == nullptr)
	{
#ifdef PVZ_DEBUG
		PvzpLogLn("Missing zombie reanimation");
#endif
		return;
	}

	if (theDrawPos.mClipHeight > CLIP_HEIGHT_LIMIT)
	{
		float aDrawHeight = 120.0f - theDrawPos.mClipHeight + 71.0f;
		g->SetClipRect(theDrawPos.mImageOffsetX - 200.0f, theDrawPos.mImageOffsetY + theDrawPos.mBodyY - 78.0f, 520, aDrawHeight);
	}

	Color aColorOverride, aExtraAdditiveColor;
	bool aEnableExtraAdditiveDraw;
	GetBodyDrawColors(aColorOverride, aExtraAdditiveColor, aEnableExtraAdditiveDraw);
	const int aFadeAlpha = aColorOverride.mAlpha;
	aBodyReanim->mColorOverride = aColorOverride;
	aBodyReanim->mExtraAdditiveColor = aExtraAdditiveColor;
	aBodyReanim->mEnableExtraAdditiveDraw = aEnableExtraAdditiveDraw;

	if (mZombieType == ZombieType::ZOMBIE_BOBSLED)
	{
		DrawBobsledReanim(g, theDrawPos, true);
		aBodyReanim->DrawRenderGroup(g, theBaseRenderGroup);
		DrawBobsledReanim(g, theDrawPos, false);
	}
	else if (mZombieType == ZombieType::ZOMBIE_BUNGEE)
	{
		DrawBungeeReanim(g);
	}
	else if (mZombieType == ZombieType::ZOMBIE_DANCER)
	{
		DrawDancerReanim(g);
	}
	else
	{
		aBodyReanim->DrawRenderGroup(g, theBaseRenderGroup);
	}

	const auto aHelms = theBaseRenderGroup == RENDER_GROUP_NORMAL ? GetHelmVisual() : ZombieHelmVisual{};
	const bool aDrawHelms = aHelms.HasOverlay();
	if (aDrawHelms)
	{
		if (mZombatarHeadReanimID != ReanimationID::REANIMATIONID_NULL && mShieldType == SHIELDTYPE_NONE)
			aBodyReanim->DrawRenderGroup(g, RENDER_GROUP_ZOMBATAR_HEAD);
		DrawLayeredHelms(g, aBodyReanim, aHelms);
	}

	if (mShieldType != ShieldType::SHIELDTYPE_NONE)
	{
		if (mZombiePhase == ZombiePhase::PHASE_ZOMBIE_BURNED)
		{
			aBodyReanim->mColorOverride = Color(0, 0, 0, aFadeAlpha);
			aBodyReanim->mExtraAdditiveColor = Color::Black;
			aBodyReanim->mEnableExtraAdditiveDraw = false;
		}
		else if (mShieldJustGotShotCounter > 0)
		{
			int aGrayness = mShieldJustGotShotCounter * 10;
			aBodyReanim->mColorOverride = Color(aGrayness, aGrayness, aGrayness, aFadeAlpha);
			aBodyReanim->mExtraAdditiveColor = Color::White;
			aBodyReanim->mEnableExtraAdditiveDraw = true;
		}
		else if (mMindControlled)
		{
			aBodyReanim->mColorOverride = ZOMBIE_MINDCONTROLLED_COLOR;
			aBodyReanim->mColorOverride.mAlpha = aFadeAlpha;
			aBodyReanim->mExtraAdditiveColor = aBodyReanim->mColorOverride;
			aBodyReanim->mEnableExtraAdditiveDraw = true;
		}
		else
		{
			aBodyReanim->mColorOverride = Color(255, 255, 255, aFadeAlpha);
			aBodyReanim->mExtraAdditiveColor = Color::Black;
			aBodyReanim->mEnableExtraAdditiveDraw = false;
		}

		float aShieldHitOffset = 0.0f;
		if (mShieldRecoilCounter > 0)
		{
			aShieldHitOffset = PvzpAnimateCurveFloat(12, 0, mShieldRecoilCounter, 3.0f, 0.0f, PvzpCurves::CURVE_LINEAR);
		}

		g->mTransX += aShieldHitOffset;
		aBodyReanim->DrawRenderGroup(g, RENDER_GROUP_SHIELD);
		if (UsesPlainLayeredTracks() && mShieldType == SHIELDTYPE_NEWSPAPER && mShieldHealth > 0)
			DrawLayeredNewspaper(g, aBodyReanim);
		g->mTransX -= aShieldHitOffset;
	}

	if (mShieldType == ShieldType::SHIELDTYPE_NEWSPAPER || mShieldType == ShieldType::SHIELDTYPE_DOOR || mShieldType == ShieldType::SHIELDTYPE_LADDER)
	{
		aBodyReanim->mColorOverride = aColorOverride;
		aBodyReanim->mExtraAdditiveColor = aExtraAdditiveColor;
		aBodyReanim->mEnableExtraAdditiveDraw = aEnableExtraAdditiveDraw;
		aBodyReanim->DrawRenderGroup(g, RENDER_GROUP_OVER_SHIELD);
	}

	if (mZombatarHeadReanimID != ReanimationID::REANIMATIONID_NULL &&
		(!aDrawHelms || mShieldType != SHIELDTYPE_NONE))
	{
		aBodyReanim->DrawRenderGroup(g, RENDER_GROUP_ZOMBATAR_HEAD);
	}

	if (mIsBlindBox && theBaseRenderGroup == RENDER_GROUP_NORMAL)
	{
		SexyTransform2D aMatrix;
		if (GetBlindBoxVaseTransform(aMatrix))
			DrawBlindBoxVase(g, aMatrix, aColorOverride, aEnableExtraAdditiveDraw ? aExtraAdditiveColor : Color(0, 0, 0, 0));
	}

	g->ClearClipRect();
}

int Zombie::GetWidescreenSpawnFadeAlpha() const
{
	if (!mBoard || !mBoard->IsWidescreenNonBushFadeActive() || !IsOnBoard())
		return 255;
	constexpr int kFadeTicks = 35; // 0.35s at 100Hz
	if (mZombieAge >= kFadeTicks)
	{
		mWidescreenSpawnFadeState = 2;
		return 255;
	}
	if (mWidescreenSpawnFadeState == 2)
		return 255;
	if (mWidescreenSpawnFadeState == 0)
	{
		const bool aSpecialEntry =
			mZombieAge > 2 ||
			mPosX <= 780.0f ||
			mFromWave == Zombie::ZOMBIE_WAVE_CUTSCENE ||
			mFromWave == Zombie::ZOMBIE_WAVE_UI ||
			mFromWave == Zombie::ZOMBIE_WAVE_WINNER ||
			mZombieType == ZombieType::ZOMBIE_BOSS ||
			mZombieType == ZombieType::ZOMBIE_BUNGEE ||
			mZombieType == ZombieType::ZOMBIE_DIGGER ||
			mAirdropped ||
			mInPool ||
			mZombieHeight != ZombieHeight::HEIGHT_ZOMBIE_NORMAL ||
			mZombiePhase == ZombiePhase::PHASE_RISING_FROM_GRAVE ||
			mZombiePhase == ZombiePhase::PHASE_DANCER_RISING ||
			mZombiePhase == ZombiePhase::PHASE_DIGGER_TUNNELING ||
			mZombiePhase == ZombiePhase::PHASE_IMP_GETTING_THROWN;
		mWidescreenSpawnFadeState = aSpecialEntry ? 2 : 1;
		if (aSpecialEntry)
			return 255;
	}
	if (mDead || mZombiePhase == ZombiePhase::PHASE_ZOMBIE_DYING ||
		mZombiePhase == ZombiePhase::PHASE_ZOMBIE_BURNED ||
		mZombiePhase == ZombiePhase::PHASE_ZOMBIE_MOWERED)
		return 255;
	return std::clamp(mZombieAge * 255 / kFadeTicks, 0, 255);
}

void Zombie::GetBodyDrawColors(Color& aColorOverride, Color& aExtraAdditiveColor, bool& aEnableExtraAdditiveDraw)
{
	int aFadeAlpha = 255;
	if (mZombieFade >= 0)
	{
		aFadeAlpha = std::clamp(255 * mZombieFade / 10, 0, 255);
	}
	const int aSpawnFadeAlpha = GetWidescreenSpawnFadeAlpha();
	if (aSpawnFadeAlpha < aFadeAlpha)
	{
		aFadeAlpha = aSpawnFadeAlpha;
	}

	aColorOverride = Color(255, 255, 255, aFadeAlpha);
	aExtraAdditiveColor = Color::Black;
	aEnableExtraAdditiveDraw = false;
	if (mZombiePhase == ZombiePhase::PHASE_ZOMBIE_BURNED)
	{
		aColorOverride = Color(0, 0, 0, aFadeAlpha);
		aExtraAdditiveColor = Color::Black;
		aEnableExtraAdditiveDraw = false;
	}
	else if (mZombieType == ZombieType::ZOMBIE_BOSS && mZombiePhase != ZombiePhase::PHASE_ZOMBIE_DYING && mBodyHealth < mBodyMaxHealth / BOSS_FLASH_HEALTH_FRACTION)
	{
		int aGrayness = PvzpAnimateCurve(0, 39, mBoard->mMainCounter % 40, 155, 255, PvzpCurves::CURVE_BOUNCE);
		if (mChilledCounter > 0 || mIceTrapCounter > 0)
		{
			int aColdColor = PvzpAnimateCurve(0, 39, mBoard->mMainCounter % 40, 65, 75, PvzpCurves::CURVE_BOUNCE);
			aColorOverride = Color(aColdColor, aColdColor, aGrayness, aFadeAlpha);
		}
		else
		{
			aColorOverride = Color(aGrayness, aGrayness, aGrayness, aFadeAlpha);
		}

		aExtraAdditiveColor = Color::Black;
		aEnableExtraAdditiveDraw = false;
	}
	else if (mMindControlled)
	{
		aColorOverride = ZOMBIE_MINDCONTROLLED_COLOR;
		aColorOverride.mAlpha = aFadeAlpha;
		aExtraAdditiveColor = aColorOverride;
		aEnableExtraAdditiveDraw = true;
	}
	else if (mChilledCounter > 0 || mIceTrapCounter > 0)
	{
		aColorOverride = Color(75, 75, 255, aFadeAlpha);
		aExtraAdditiveColor = aColorOverride;
		aEnableExtraAdditiveDraw = true;
	}
	else if (mElementReactions.mShockParalyzeTimer > 0)
	{
		aColorOverride = Color(210, 250, 255, aFadeAlpha);
		aExtraAdditiveColor = Color(140, 235, 255, aFadeAlpha);
		aEnableExtraAdditiveDraw = true;
	}
	else if (mZombieHeight == ZombieHeight::HEIGHT_ZOMBIQUARIUM && mBodyHealth < 100)
	{
		aColorOverride = Color(100, 150, 25, aFadeAlpha);
		aExtraAdditiveColor = aColorOverride;
		aEnableExtraAdditiveDraw = true;
	}
	if (mZombiePhase == PHASE_JACK_IN_THE_BOX_RUNNING && mJackRushing && !IsDeadOrDying() && mBoard)
	{
		const int aPulse = PvzpAnimateCurve(0, 19, mBoard->mMainCounter % 20, 45, 200, PvzpCurves::CURVE_BOUNCE);
		const Color aRushGlow(aPulse, aPulse / 3, 0, aFadeAlpha);
		aExtraAdditiveColor = ColorAdd(aRushGlow, aExtraAdditiveColor);
		aEnableExtraAdditiveDraw = true;
	}
	if (mBoard && IsOnBoard() && !IsDeadOrDying() && mBoard->PlanternExposureAt(this) > 0)
	{
		aExtraAdditiveColor = ColorAdd(Color(23, 15, 4, aFadeAlpha), aExtraAdditiveColor);
		aEnableExtraAdditiveDraw = true;
	}
	if (ZombieCcImmunitySideTable::IsImmune(*this) && !IsDeadOrDying() && mBoard)
	{
		const float aWave = 0.5f + 0.5f * std::sin(static_cast<float>(mBoard->mMainCounter % 36000u) * 0.06f);
		const int aR = static_cast<int>(std::lround(72.0f + 56.0f * aWave));
		const int aG = static_cast<int>(std::lround(56.0f + 46.0f * aWave));
		const int aB = static_cast<int>(std::lround(16.0f + 32.0f * aWave));
		aExtraAdditiveColor = ColorAdd(Color(aR, aG, aB, aFadeAlpha), aExtraAdditiveColor);
		aEnableExtraAdditiveDraw = true;
	}
	if (mJustGotShotCounter > 0 && !IsBobsledTeamWithSled())
	{
		int aGrayness = mJustGotShotCounter * 10;
		Color aHighlightColor(aGrayness, aGrayness, aGrayness, 255);
		aExtraAdditiveColor = ColorAdd(aHighlightColor, aExtraAdditiveColor);
		aEnableExtraAdditiveDraw = true;
	}
}

static int ArmorDamageIndex(int theHealth, int theMaxHealth)
{
	if (theHealth < theMaxHealth / 3)
		return 2;
	return theHealth < theMaxHealth * 2 / 3 ? 1 : 0;
}

int Zombie::GetHelmDamageIndex()
{
	return ArmorDamageIndex(mHelmHealth, mHelmMaxHealth);
}

int Zombie::GetExtraHelmDamageIndex() const
{
	return ArmorDamageIndex(mExtraHelmHealth, ExtraHelmMaxHealth());
}

int Zombie::LayeredHelmHealth(HelmType theType)
{
	switch (theType)
	{
	case HELMTYPE_TRAFFIC_CONE: return ActiveGameConfig::Int("armor.helm.1", 420, 1, 8000);
	case HELMTYPE_PAIL: return ActiveGameConfig::Int("armor.helm.2", 1300, 1, 8000);
	case HELMTYPE_FOOTBALL: return ActiveGameConfig::Int("armor.helm.3", 1700, 1, 8000);
	default: return 0;
	}
}

int Zombie::LayeredShieldHealth(ShieldType theType)
{
	switch (theType)
	{
	case SHIELDTYPE_DOOR: return ActiveGameConfig::Int("armor.shield.1", 1300, 1, 8000);
	case SHIELDTYPE_NEWSPAPER: return ActiveGameConfig::Int("armor.shield.2", 180, 1, 8000);
	default: return 0;
	}
}

bool Zombie::SupportsLayeredArmor(ZombieType theType)
{
	return theType == ZOMBIE_NORMAL || theType == ZOMBIE_DUCKY_TUBE;
}

bool Zombie::UsesLayeredArmor() const
{
	return SupportsLayeredArmor(mZombieType);
}

bool Zombie::UsesPlainLayeredTracks(ZombieType theType)
{
	return theType == ZOMBIE_NORMAL || theType == ZOMBIE_TRAFFIC_CONE ||
		theType == ZOMBIE_PAIL || theType == ZOMBIE_DOOR || theType == ZOMBIE_DUCKY_TUBE;
}

bool Zombie::UsesPlainLayeredTracks() const
{
	return UsesPlainLayeredTracks(mZombieType);
}

void Zombie::EquipLayeredArmor(HelmType theHelm, HelmType theExtraHelm, ShieldType theShield)
{
	if (theHelm == HELMTYPE_NONE)
		std::swap(theHelm, theExtraHelm);
	RestoreArmor(theHelm, LayeredHelmHealth(theHelm), theExtraHelm, LayeredHelmHealth(theExtraHelm),
		theShield, LayeredShieldHealth(theShield), false);
	if (UsesLayeredArmor())
	{
		constexpr int aHelmExperience[] = {0, 10, 30, 40};
		constexpr int aShieldExperience[] = {0, 30, 10};
		mInitialArmorExperience = aHelmExperience[mHelmType] + aHelmExperience[mExtraHelmType] + aShieldExperience[mShieldType];
		mInitialScoreValueBp = ScoreModeRules::ZombieValueBp(mZombieType, mHelmType, mExtraHelmType, mShieldType);
	}
}

int Zombie::ScoreModeValueBp() const
{
	if (mInitialScoreValueBp >= 0)
		return mInitialScoreValueBp;
	if (mInitialArmorExperience > 0)
		return ScoreModeRules::ZombieValueBpFromArmorXp(mZombieType, mInitialArmorExperience);
	return ScoreModeRules::ZombieValueBp(mZombieType, mHelmType, mExtraHelmType, mShieldType);
}

void Zombie::RestoreArmor(HelmType theHelm, int theHelmHp, HelmType theExtraHelm, int theExtraHelmHp,
	ShieldType theShield, int theShieldHp, bool theEnraged)
{
	if (mZombieType == ZOMBIE_EXPLORER || mZombieType == ZOMBIE_TOMB_RAISER)
		return;
	constexpr unsigned int aFlags = (1U << DAMAGE_DOESNT_LEAVE_BODY) | (1U << DAMAGE_DOESNT_CAUSE_FLASH) |
		(1U << DAMAGE_EXACT_ARMOR_LOSS);
	if (UsesPlainLayeredTracks())
	{
		if (mShieldType != SHIELDTYPE_NONE)
			DetachShield();

		mHelmMaxHealth = LayeredHelmHealth(theHelm);
		mHelmHealth = std::clamp(theHelmHp, 0, mHelmMaxHealth);
		mHelmType = mHelmHealth > 0 ? theHelm : HELMTYPE_NONE;
		mExtraHelmHealth = std::clamp(theExtraHelmHp, 0, LayeredHelmHealth(theExtraHelm));
		mExtraHelmType = mExtraHelmHealth > 0 ? theExtraHelm : HELMTYPE_NONE;

		if (mZombieType == ZOMBIE_DUCKY_TUBE || mInPool ||
			(mBoard && mBoard->mPlantRow[mRow] == PLANTROW_POOL))
			theShield = SHIELDTYPE_NONE;
		mShieldMaxHealth = LayeredShieldHealth(theShield);
		mShieldHealth = std::clamp(theShieldHp, 0, mShieldMaxHealth);
		mShieldType = mShieldHealth > 0 ? theShield : SHIELDTYPE_NONE;
		if (mShieldHealth > 0)
		{
			AttachShield();
			UpdateShieldDamageImage();
		}
		RefreshLayeredArmorTracks();
	}
	else if (mZombieType == ZOMBIE_IMP)
	{
		mHelmMaxHealth = LayeredHelmHealth(theHelm);
		mHelmHealth = std::clamp(theHelmHp, 0, mHelmMaxHealth);
		mHelmType = mHelmHealth > 0 ? theHelm : HELMTYPE_NONE;
	}
	else
	{
		if (mHelmHealth > theHelmHp && (mHelmType == theHelm || theHelm == HELMTYPE_NONE))
			TakeHelmDamage(mHelmHealth - theHelmHp, aFlags);
		if (mShieldHealth > theShieldHp && (mShieldType == theShield || theShield == SHIELDTYPE_NONE))
		{
			// A transferred newspaper has already lost its shield on the sending lawn.
			if (mZombieType == ZOMBIE_NEWSPAPER && theShieldHp == 0 && theEnraged)
				DetachShield();
			else
				TakeShieldDamage(mShieldHealth - theShieldHp, aFlags);
		}
	}
	mIsEnraged = theEnraged;
	if (mIsEnraged && mZombieType == ZOMBIE_NEWSPAPER)
	{
		mZombiePhase = PHASE_NEWSPAPER_MAD;
		mApp->ReanimationGet(mBodyReanimID)->SetImageOverride("anim_head1", IMAGE_REANIM_ZOMBIE_PAPER_MADHEAD);
		StartWalkAnim(0);
	}
	else if (mIsEnraged)
		PickRandomSpeed();
}

namespace
{
const char* StandardHelmTrack(HelmType theType)
{
	return theType == HELMTYPE_TRAFFIC_CONE ? "anim_cone" : "anim_bucket";
}

Image* LayeredHelmImage(HelmType theType, int theStage)
{
	if (theStage < 0 || theStage > 2)
		return nullptr;
	switch (theType)
	{
	case HELMTYPE_TRAFFIC_CONE:
	{
		Image* const aStages[] = {IMAGE_REANIM_ZOMBIE_CONE1, IMAGE_REANIM_ZOMBIE_CONE2, IMAGE_REANIM_ZOMBIE_CONE3};
		return aStages[theStage];
	}
	case HELMTYPE_PAIL:
	{
		Image* const aStages[] = {IMAGE_REANIM_ZOMBIE_BUCKET1, IMAGE_REANIM_ZOMBIE_BUCKET2, IMAGE_REANIM_ZOMBIE_BUCKET3};
		return aStages[theStage];
	}
	case HELMTYPE_FOOTBALL:
	{
		Image* const aStages[] = {IMAGE_REANIM_ZOMBIE_FOOTBALL_HELMET, IMAGE_REANIM_ZOMBIE_FOOTBALL_HELMET2, IMAGE_REANIM_ZOMBIE_FOOTBALL_HELMET3};
		return aStages[theStage];
	}
	default:
		return nullptr;
	}
}

struct ArmorTrackPose
{
	SexyMatrix3 matrix;
	float alpha;
};

bool ReadArmorTrackPose(Reanimation* theBody, const char* theTrack, ArmorTrackPose& thePose)
{
	if (!theBody->TrackExists(theTrack))
		return false;
	const int aTrack = theBody->FindTrackIndex(theTrack);
	if (theBody->mFrameCount <= 0 || theBody->mFrameStart + theBody->mFrameCount >
		theBody->mDefinition->mTracks.tracks[aTrack].mTransforms.count)
		return false;
	ReanimatorTransform aTransform;
	theBody->GetCurrentTransform(aTrack, &aTransform);
	if (FloatRoundToInt(aTransform.mFrame) < 0 || aTransform.mAlpha <= 0.0f)
		return false;

	// This is the track's top-left transform, before DrawTrack applies its image pivot.
	Reanimation::MatrixFromTransform(aTransform, thePose.matrix);
	thePose.matrix = theBody->mOverlayMatrix * thePose.matrix;
	const auto& anInstance = theBody->mTrackInstances[aTrack];
	SexyMatrix3Translation(thePose.matrix, anInstance.mShakeX, anInstance.mShakeY);
	thePose.alpha = aTransform.mAlpha;
	return true;
}

SexyMatrix3 CenterArmorImage(const ArmorTrackPose& thePose, const Image* theImage, float theLeft, float theTop)
{
	SexyTransform2D aPivot;
	SexyMatrix3Translation(aPivot, theLeft + theImage->mWidth * 0.5f, theTop + theImage->mHeight * 0.5f);
	return thePose.matrix * aPivot;
}

void DrawArmorImage(Graphics* g, Reanimation* theBody, Image* theImage, SexyMatrix3 theMatrix, float theAlpha)
{
	SexyMatrix3Translation(theMatrix, g->mTransX, g->mTransY);
	Color aColor = theBody->mColorOverride;
	if (g->GetColorizeImages())
		aColor = ColorsMultiply(aColor, g->GetColor());
	aColor.mAlpha = std::clamp(FloatRoundToInt(theAlpha * aColor.mAlpha), 0, 255);
	const Rect aSrc(0, 0, theImage->mWidth, theImage->mHeight);
	if (theBody->mFilterEffect != FILTER_EFFECT_NONE)
		theImage = FilterEffectGetImage(theImage, theBody->mFilterEffect);
	PvzpBltMatrix(g, theImage, theMatrix, g->mClipRect, aColor, g->mDrawMode, aSrc);
	if (theBody->mEnableExtraAdditiveDraw)
	{
		Color aFlash = theBody->mExtraAdditiveColor;
		aFlash.mAlpha = ColorComponentMultiply(aFlash.mAlpha, aColor.mAlpha);
		PvzpBltMatrix(g, theImage, theMatrix, g->mClipRect, aFlash, Graphics::DRAWMODE_ADDITIVE, aSrc);
	}
}

struct HelmPlacement
{
	Image* image = nullptr;
	SexyMatrix3 matrix;
};

bool GetLayeredHelmPlacements(const ZombieHelmVisual& theVisual, Reanimation* theBody, ArmorTrackPose& thePose,
	HelmPlacement& theInner, HelmPlacement& theOuter, bool theNativeFootball = false)
{
	const bool aHasInner = theVisual.inner.type != HELMTYPE_NONE;
	const auto aBaseType = aHasInner ? theVisual.inner.type : theVisual.outer.type;
	const char* aTrack = theNativeFootball ? "zombie_football_helmet" : StandardHelmTrack(aBaseType);
	if (!ReadArmorTrackPose(theBody, aTrack, thePose))
		return false;

	const Image* aTrackImage = theNativeFootball ? IMAGE_REANIM_ZOMBIE_FOOTBALL_HELMET :
		(aBaseType == HELMTYPE_TRAFFIC_CONE ? IMAGE_REANIM_ZOMBIE_CONE1 : IMAGE_REANIM_ZOMBIE_BUCKET1);
	if (!aTrackImage)
		return false;

	// In track pixels, measured from the bottom center of the native cone or bucket.
	// Rows are inner helmets and columns are outer helmets, in cone, bucket, football order.
	struct Offset { float x, y; };
	constexpr Offset aStackOffsets[3][3] = {
		{{0, -23}, {-2, -23}, {-2, -24}},
		{{1, -24}, {0, -23}, {0, -24}},
		{{1, -26}, {0, -26}, {0, -25}},
	};
	if (aHasInner)
	{
		theInner.image = LayeredHelmImage(theVisual.inner.type, theVisual.inner.damageStage);
		if (theInner.image)
		{
			const bool aFootball = theVisual.inner.type == HELMTYPE_FOOTBALL && !theNativeFootball;
			const float aLeft = aFootball ? (aTrackImage->mWidth - theInner.image->mWidth) * 0.5f : 0.0f;
			const float aTop = aFootball ? aTrackImage->mHeight - theInner.image->mHeight - 2.0f : 0.0f;
			theInner.matrix = CenterArmorImage(thePose, theInner.image, aLeft, aTop);
		}
	}
	if (theVisual.outer.type != HELMTYPE_NONE)
	{
		theOuter.image = LayeredHelmImage(theVisual.outer.type, theVisual.outer.damageStage);
		if (theOuter.image)
		{
			const auto aOffset = theInner.image ? aStackOffsets[theVisual.inner.type - HELMTYPE_TRAFFIC_CONE]
				[theVisual.outer.type - HELMTYPE_TRAFFIC_CONE]
				: Offset{0.0f, aBaseType == HELMTYPE_FOOTBALL ? -2.0f : 0.0f};
			const float aLeft = (aTrackImage->mWidth - theOuter.image->mWidth) * 0.5f + aOffset.x;
			const float aTop = aTrackImage->mHeight - theOuter.image->mHeight + aOffset.y;
			theOuter.matrix = CenterArmorImage(thePose, theOuter.image, aLeft, aTop);
		}
	}
	return true;
}
}

Image* Zombie::LayeredHelmImage(HelmType theType, int theStage)
{
	return ::LayeredHelmImage(theType, theStage);
}

void Zombie::RefreshLayeredArmorTracks()
{
	if (!UsesPlainLayeredTracks())
		return;
	auto* aBody = mApp->ReanimationTryToGet(mBodyReanimID);
	if (!aBody)
		return;
	for (const auto aType : {HELMTYPE_TRAFFIC_CONE, HELMTYPE_PAIL})
	{
		const bool aVisible = mHasHead && mHelmHealth > 0 && mHelmType == aType;
		const char* aTrack = StandardHelmTrack(aType);
		aBody->AssignRenderGroupToTrack(aTrack, aVisible ? RENDER_GROUP_NORMAL : RENDER_GROUP_HIDDEN);
		aBody->SetImageOverride(aTrack, aVisible && GetHelmDamageIndex() != 0 ?
			LayeredHelmImage(aType, GetHelmDamageIndex()) : nullptr);
	}
	ReanimShowPrefix("anim_hair", mHasHead && mHelmHealth <= 0 && mExtraHelmHealth <= 0 ?
		RENDER_GROUP_NORMAL : RENDER_GROUP_HIDDEN);
	if (mShieldType == SHIELDTYPE_NEWSPAPER)
	{
		aBody->AssignRenderGroupToTrack("anim_screendoor", RENDER_GROUP_HIDDEN);
		aBody->SetImageOverride("anim_screendoor", nullptr);
	}
}

void Zombie::RefreshEnemyHexArmorImages()
{
	if (mShieldHealth > 0)
		UpdateShieldDamageImage();
	if (UsesPlainLayeredTracks())
		RefreshLayeredArmorTracks();
	else if (mHelmType == HELMTYPE_PAIL || mHelmType == HELMTYPE_FOOTBALL || mHelmType == HELMTYPE_TRAFFIC_CONE)
	{
		auto* body = mApp->ReanimationTryToGet(mBodyReanimID);
		const char* track = mHelmType == HELMTYPE_FOOTBALL ? "zombie_football_helmet" : StandardHelmTrack(mHelmType);
		if (body && body->TrackExists(track))
			body->SetImageOverride(track, LayeredHelmImage(mHelmType, GetHelmDamageIndex()));
	}
}

ZombieHelmVisual Zombie::GetHelmVisual()
{
	ZombieHelmVisual aVisual;
	if (!mHasHead)
		return aVisual;

	aVisual.headAnchored = !UsesPlainLayeredTracks();
	const bool aCustomInner = (mZombieType == ZOMBIE_IMP && LayeredHelmHealth(mHelmType) > 0) ||
		(mExtraHelmHealth > 0 && mZombieType != ZOMBIE_PAIL && mHelmType == HELMTYPE_PAIL);
	if (mHelmHealth > 0 && (!aVisual.headAnchored || aCustomInner) && LayeredHelmHealth(mHelmType) > 0)
		aVisual.inner = {mHelmType, static_cast<uint8_t>(GetHelmDamageIndex())};
	if (mExtraHelmHealth > 0 && LayeredHelmHealth(mExtraHelmType) > 0)
		aVisual.outer = {mExtraHelmType, static_cast<uint8_t>(GetExtraHelmDamageIndex())};
	if (aVisual.headAnchored && aVisual.HasOverlay())
	{
		ZombieDrawPosition aPosition;
		GetDrawPos(aPosition);
		aVisual.fallbackX = aPosition.mHeadX;
		aVisual.fallbackY = aPosition.mHeadY;
	}
	return aVisual;
}

void Zombie::DrawLayeredHelms(Graphics* g, Reanimation* theBody, const ZombieHelmVisual& theVisual)
{
	ArmorTrackPose aPose;
	if (theVisual.headAnchored)
	{
		const char* headTracks[] = {"anim_head1", "Zombie_imp_head", "Zombie_football_head", "Zombie_paper_head",
			"Zombie_polevaulter_head", "Zombie_digger_head", "Zombie_bobsled_head"};
		const bool hasPose = std::ranges::any_of(headTracks, [&](const char* track) {
			return ReadArmorTrackPose(theBody, track, aPose);
		});
		if (!hasPose)
		{
			aPose.matrix = theBody->mOverlayMatrix;
			SexyMatrix3Translation(aPose.matrix, theVisual.fallbackX, theVisual.fallbackY);
			aPose.alpha = 1.0f;
		}
		if (auto* image = LayeredHelmImage(theVisual.inner.type, theVisual.inner.damageStage))
			DrawArmorImage(g, theBody, image, CenterArmorImage(aPose, image, -3.0f, -24.0f), aPose.alpha);
		if (auto* image = LayeredHelmImage(theVisual.outer.type, theVisual.outer.damageStage))
			DrawArmorImage(g, theBody, image, CenterArmorImage(aPose, image, -3.0f, -42.0f), aPose.alpha);
		return;
	}
	HelmPlacement anInner, anOuter;
	if (!GetLayeredHelmPlacements(theVisual, theBody, aPose, anInner, anOuter))
		return;
	if (anInner.image && theVisual.inner.type == HELMTYPE_FOOTBALL)
		DrawArmorImage(g, theBody, anInner.image, anInner.matrix, aPose.alpha);
	if (anOuter.image)
		DrawArmorImage(g, theBody, anOuter.image, anOuter.matrix, aPose.alpha);
}

bool Zombie::GetLayeredNewspaperDrawInfo(Reanimation* theBody, Image*& theImage, SexyMatrix3& theMatrix, float& theAlpha)
{
	ArmorTrackPose aPose;
	theImage = GetShieldDamageIndex() == 2 ? IMAGE_REANIM_ZOMBIE_PAPER_PAPER3 : IMAGE_REANIM_ZOMBIE_PAPER_PAPER2;
	if (!UsesPlainLayeredTracks() || mShieldType != SHIELDTYPE_NEWSPAPER || mShieldHealth <= 0 ||
		!theBody || !theImage || !IMAGE_REANIM_ZOMBIE_SCREENDOOR1 || !ReadArmorTrackPose(theBody, "anim_screendoor", aPose))
		return false;

	// Match the upper grip on the door track. Aligning the two image centers lowers
	// the shorter newspaper by half the difference in their heights.
	const float aLeft = (IMAGE_REANIM_ZOMBIE_SCREENDOOR1->mWidth - theImage->mWidth) * 0.5f + 5.0f;
	theMatrix = CenterArmorImage(aPose, theImage, aLeft, -4.0f);
	theAlpha = aPose.alpha;
	return true;
}

void Zombie::DrawLayeredNewspaper(Graphics* g, Reanimation* theBody, int theDamageIndex)
{
	ArmorTrackPose aPose;
	Image* anImage = theDamageIndex == 2 ? IMAGE_REANIM_ZOMBIE_PAPER_PAPER3 : IMAGE_REANIM_ZOMBIE_PAPER_PAPER2;
	if (!theBody || !anImage || !IMAGE_REANIM_ZOMBIE_SCREENDOOR1 || !ReadArmorTrackPose(theBody, "anim_screendoor", aPose))
		return;
	const float aLeft = (IMAGE_REANIM_ZOMBIE_SCREENDOOR1->mWidth - anImage->mWidth) * 0.5f + 5.0f;
	DrawArmorImage(g, theBody, anImage, CenterArmorImage(aPose, anImage, aLeft, -4.0f), aPose.alpha);
}

void Zombie::DrawLayeredNewspaper(Graphics* g, Reanimation* theBody)
{
	Image* anImage;
	SexyMatrix3 aMatrix;
	float anAlpha;
	if (GetLayeredNewspaperDrawInfo(theBody, anImage, aMatrix, anAlpha))
		DrawArmorImage(g, theBody, anImage, aMatrix, anAlpha);
}

int Zombie::GetHealthBarY(int theDefaultY)
{
	const bool aHasInner = mHelmHealth > 0;
	const bool aHasOuter = mExtraHelmHealth > 0;
	const auto aRemainingHelm = aHasInner ? mHelmType : mExtraHelmType;
	const bool aTallSingleHelm = aHasInner != aHasOuter && mShieldHealth <= 0 &&
		(aRemainingHelm == HELMTYPE_PAIL || aRemainingHelm == HELMTYPE_FOOTBALL);
	if (!mHasHead || (!aHasInner && !aHasOuter) || (!UsesLayeredArmor() && !aTallSingleHelm))
		return theDefaultY;

	constexpr int aHelmClearance = 9;
	constexpr int aTallSingleHelmLift = 10;
	auto* aBody = mApp->ReanimationTryToGet(mBodyReanimID);
	ArmorTrackPose aPose;
	HelmPlacement anInner, anOuter;
	const ZombieHelmVisual aVisual{
		{aHasInner ? mHelmType : HELMTYPE_NONE, static_cast<uint8_t>(GetHelmDamageIndex())},
		{aHasOuter ? mExtraHelmType : HELMTYPE_NONE, static_cast<uint8_t>(GetExtraHelmDamageIndex())},
	};
	if (!aBody || !GetLayeredHelmPlacements(aVisual, aBody, aPose, anInner, anOuter,
		mZombieType == ZOMBIE_FOOTBALL && aRemainingHelm == HELMTYPE_FOOTBALL))
		return theDefaultY;
	for (const auto& aHelm : {anInner, anOuter})
	{
		if (!aHelm.image)
			continue;
		// Minimum Y of the centered image's four corners, in board coordinates.
		const float aTop = mY + aHelm.matrix.m12 -
			(std::abs(aHelm.matrix.m10) * aHelm.image->mWidth + std::abs(aHelm.matrix.m11) * aHelm.image->mHeight) * 0.5f;
		theDefaultY = std::min(theDefaultY, static_cast<int>(std::floor(aTop)) - aHelmClearance);
	}
	return theDefaultY - (aTallSingleHelm ? aTallSingleHelmLift : 0);
}

int Zombie::GetBodyDamageIndex()
{
	if (mZombieType == ZombieType::ZOMBIE_BOSS)
	{
		if (mBoard && mBoard->IsRelayZombossStage())
			return std::max(0, mBoard->ActiveBossInfo().phase - 1);
		if (mBodyHealth < mBodyMaxHealth / 2)
		{
			return 2;
		}

		if (mBodyHealth < mBodyMaxHealth * 4 / 5)
		{
			return 1;
		}

		return 0;
	}
	else
	{
		if (mBodyHealth < mBodyMaxHealth / 3)
		{
			return 2;
		}

		if (mBodyHealth < mBodyMaxHealth * 2 / 3)
		{
			return 1;
		}

		return 0;
	}
}

int Zombie::GetShieldDamageIndex()
{
	return ArmorDamageIndex(mShieldHealth, mShieldMaxHealth);
}

int Zombie::GetBungeeCordClip()
{
	if (Zombie* aBoss = IsOnBoard() && mApp->IsFinalBossLevel() ? mBoard->GetBossZombie() : nullptr)
	{
		int aClipAmount = 55;
		if (aBoss->mZombiePhase == ZombiePhase::PHASE_BOSS_BUNGEES_LEAVE)
		{
			Reanimation* aBossReanim = mApp->ReanimationGet(aBoss->mBodyReanimID);
			aClipAmount = PvzpAnimateCurveFloatTime(0.0f, 0.2f, aBossReanim->mAnimTime, 55.0f, 0.0f, PvzpCurves::CURVE_LINEAR);
		}

		if (mTargetCol > aBoss->mTargetCol)
			return aClipAmount;
	}
	return 0;
}

void Zombie::DrawBungeeCord(Graphics* g, int theOffsetX)
{
	int aCordCelHeight = IMAGE_BUNGEECORD->GetCelHeight() * mScaleZombie;
	float aPosX, aPosY;
	GetTrackPosition("Zombie_bungi_body", aPosX, aPosY);

	const int clip = GetBungeeCordClip();
	if (clip)
		g->SetClipRect(Rect(-g->mTransX, clip - g->mTransY, BOARD_WIDTH, BOARD_HEIGHT));

	for (float y = aPosY - aCordCelHeight; y > -aCordCelHeight; y -= aCordCelHeight)
	{
		PvzpDrawImageScaledF(g, IMAGE_BUNGEECORD, theOffsetX + 61.0f - 4.0f / mScaleZombie, y - mPosY, mScaleZombie, mScaleZombie);
	}

	if (clip)
	{
		g->ClearClipRect();
	}
}

void Zombie::GetDrawPos(ZombieDrawPosition& theDrawPos)
{
	theDrawPos.mImageOffsetX = mPosX - mX;
	theDrawPos.mImageOffsetY = mPosY - mY;

	if (mIsEating)
	{
		theDrawPos.mHeadX = 47;
		theDrawPos.mHeadY = 4;
	}
	else
	{
		switch (mFrame)
		{
		case 0:
			theDrawPos.mHeadX = 50;
			theDrawPos.mHeadY = 2;
			break;
		case 1:
			theDrawPos.mHeadX = 49;
			theDrawPos.mHeadY = 1;
			break;
		case 2:
			theDrawPos.mHeadX = 49;
			theDrawPos.mHeadY = 2;
			break;
		case 3:
			theDrawPos.mHeadX = 48;
			theDrawPos.mHeadY = 4;
			break;
		case 4:
			theDrawPos.mHeadX = 48;
			theDrawPos.mHeadY = 5;
			break;
		case 5:
			theDrawPos.mHeadX = 48;
			theDrawPos.mHeadY = 4;
			break;
		case 6:
			theDrawPos.mHeadX = 48;
			theDrawPos.mHeadY = 2;
			break;
		case 7:
			theDrawPos.mHeadX = 49;
			theDrawPos.mHeadY = 1;
			break;
		case 8:
			theDrawPos.mHeadX = 49;
			theDrawPos.mHeadY = 2;
			break;
		case 9:
			theDrawPos.mHeadX = 50;
			theDrawPos.mHeadY = 4;
			break;
		case 10:
			theDrawPos.mHeadX = 50;
			theDrawPos.mHeadY = 5;
			break;
		default:
			theDrawPos.mHeadX = 50;
			theDrawPos.mHeadY = 4;
			break;
		}
	}

	theDrawPos.mArmY = theDrawPos.mHeadY / 2;
	if (mThrowMotion == ZombieThrowMotion::Arriving)
	{
		theDrawPos.mBodyY = -mAltitude;
		theDrawPos.mClipHeight = CLIP_HEIGHT_OFF;
		return;
	}

	switch (mZombieType)
	{
	case ZombieType::ZOMBIE_FOOTBALL:
		theDrawPos.mImageOffsetY -= 16.0f;
		break;
	case ZombieType::ZOMBIE_YETI:
		theDrawPos.mImageOffsetY -= 20.0f;
		break;
	case ZombieType::ZOMBIE_CATAPULT:
		theDrawPos.mImageOffsetX -= 25.0f;
		theDrawPos.mImageOffsetY -= 18.0f;
		break;
	case ZombieType::ZOMBIE_POGO:
		theDrawPos.mImageOffsetY += 16.0f;
		break;
	case ZombieType::ZOMBIE_BALLOON:
		theDrawPos.mImageOffsetY += 17.0f;
		break;
	case ZombieType::ZOMBIE_POLEVAULTER:
		theDrawPos.mImageOffsetX -= 6.0f;
		theDrawPos.mImageOffsetY -= 11.0f;
		break;
	case ZombieType::ZOMBIE_ZAMBONI:
		theDrawPos.mImageOffsetX += 68.0f;
		theDrawPos.mImageOffsetY -= 23.0f;
		break;
	case ZombieType::ZOMBIE_GARGANTUAR:
	case ZombieType::ZOMBIE_REDEYE_GARGANTUAR:
		theDrawPos.mImageOffsetY -= 8.0f;
		break;
	case ZombieType::ZOMBIE_BOBSLED:
		theDrawPos.mImageOffsetY -= 12.0f;
		break;
	default:
		break;
	}

	if (mZombiePhase == ZombiePhase::PHASE_RISING_FROM_GRAVE)
	{
		theDrawPos.mBodyY = -mAltitude;

		if (mInPool)
		{
			theDrawPos.mClipHeight = theDrawPos.mBodyY;
		}
		else
		{
			float aHeightLimit = std::min(mPhaseCounter, 40);
			theDrawPos.mClipHeight = theDrawPos.mBodyY + aHeightLimit;
		}

		if (IsOnHighGround())
		{
			theDrawPos.mBodyY -= HIGH_GROUND_HEIGHT;
		}

		return;
	}

	if (mZombieType == ZombieType::ZOMBIE_DOLPHIN_RIDER)
	{
		theDrawPos.mBodyY = -mAltitude;
		theDrawPos.mClipHeight = CLIP_HEIGHT_OFF;

		if (mBoard && mBoard->mHasWaterwayMap && IsOnBoard())
		{
			if (mInPool)
			{
				if (mHasObject)
					theDrawPos.mClipHeight = -mAltitude - 10.0f;
				else
				{
					theDrawPos.mImageOffsetY += 50.0f;
					theDrawPos.mClipHeight = -mAltitude + 36.0f;
				}
			}
			if (mZombiePhase == PHASE_DOLPHIN_IN_JUMP)
				theDrawPos.mImageOffsetX += mAltitude;
		}
		else if (mZombiePhase == ZombiePhase::PHASE_DOLPHIN_INTO_POOL)
		{
			Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);

			if (aBodyReanim->mAnimTime >= 0.56f && aBodyReanim->mAnimTime <= 0.65f)  // jumping onto the dolphin: takeoff
			{
				theDrawPos.mClipHeight = 0.0f;
			}
			else if (aBodyReanim->mAnimTime >= 0.75f)  // jumping onto the dolphin: falling
			{
				theDrawPos.mClipHeight = -mAltitude - 10.0f;
			}
		}
		else if (mZombiePhase == ZombiePhase::PHASE_DOLPHIN_RIDING)
		{
			theDrawPos.mImageOffsetX += 70.0f;  // compensates the mPosX -= 70.0f applied when mounting the dolphin

			if (mZombieHeight == ZombieHeight::HEIGHT_DRAGGED_UNDER)
			{
				theDrawPos.mClipHeight = -mAltitude - 15.0f;
			}
			else
			{
				theDrawPos.mClipHeight = -mAltitude - 10.0f;
			}
		}
		else if (mZombiePhase == ZombiePhase::PHASE_DOLPHIN_IN_JUMP)
		{
			theDrawPos.mImageOffsetX += 70.0f + mAltitude;

			Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
			if (aBodyReanim->mAnimTime <= 0.06f)  // before jumping out of the water
			{
				theDrawPos.mClipHeight = -mAltitude - 10.0f;
			}
			else if (aBodyReanim->mAnimTime >= 0.5f && aBodyReanim->mAnimTime <= 0.76f) // mid-jump (after leaving the water, before re-entering)
			{
				theDrawPos.mClipHeight = -13.0f;
			}
		}
		else if (mZombiePhase == ZombiePhase::PHASE_DOLPHIN_WALKING_IN_POOL || mZombiePhase == ZombiePhase::PHASE_ZOMBIE_DYING)
		{
			theDrawPos.mImageOffsetY += 50.0f;  // compensates for the distance advanced during the jump

			if (mZombiePhase == ZombiePhase::PHASE_ZOMBIE_DYING)
			{
				theDrawPos.mClipHeight = -mAltitude + 44.0f;
			}
			else if (mZombieHeight == ZombieHeight::HEIGHT_DRAGGED_UNDER)
			{
				theDrawPos.mClipHeight = -mAltitude + 36.0f;
			}
		}
		else if (mZombiePhase == ZombiePhase::PHASE_DOLPHIN_WALKING && mZombieHeight == ZombieHeight::HEIGHT_OUT_OF_POOL)
		{
			theDrawPos.mClipHeight = -mAltitude;
		}
		else if (mZombiePhase == ZombiePhase::PHASE_DOLPHIN_WALKING_WITHOUT_DOLPHIN && mZombieHeight == ZombieHeight::HEIGHT_OUT_OF_POOL)
		{
			theDrawPos.mClipHeight = -mAltitude;
		}
	}
	else if (mZombieType == ZombieType::ZOMBIE_SNORKEL)
	{
		theDrawPos.mBodyY = -mAltitude;
		theDrawPos.mClipHeight = CLIP_HEIGHT_OFF;

		if (mZombiePhase == ZombiePhase::PHASE_SNORKEL_INTO_POOL && !(mBoard && mBoard->mHasWaterwayMap))
		{
			Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
			if (aBodyReanim->mAnimTime >= 0.8f)  // after entering the water
			{
				theDrawPos.mClipHeight = -10.0f;
			}
		}
		else if (mInPool)
		{
			theDrawPos.mClipHeight = -mAltitude - 5.0f;
			theDrawPos.mClipHeight += 20.0f - 20.0f * mScaleZombie;
		}
	}
	else if (mInPool)
	{
		theDrawPos.mBodyY = -mAltitude;
		theDrawPos.mClipHeight = -mAltitude - 7.0f;
		theDrawPos.mClipHeight += 10.0f - 10.0f * mScaleZombie;

		if (mIsEating)
		{
			theDrawPos.mClipHeight += 7.0f;
		}
	}
	else if (mZombiePhase == ZombiePhase::PHASE_DANCER_RISING)
	{
		theDrawPos.mBodyY = -mAltitude;
		theDrawPos.mClipHeight = -mAltitude;

		if (IsOnHighGround())
		{
			theDrawPos.mBodyY -= HIGH_GROUND_HEIGHT;
		}
	}
	else if (mZombiePhase == ZombiePhase::PHASE_DIGGER_RISING || mZombiePhase == ZombiePhase::PHASE_DIGGER_RISE_WITHOUT_AXE)
	{
		theDrawPos.mBodyY = -mAltitude;

		if (mPhaseCounter > 20)
		{
			theDrawPos.mClipHeight = -mAltitude;
		}
		else
		{
			theDrawPos.mClipHeight = CLIP_HEIGHT_OFF;
		}
	}
	else if (mZombieType == ZombieType::ZOMBIE_BUNGEE)
	{
		theDrawPos.mBodyY = -mAltitude;
		theDrawPos.mImageOffsetX -= 18.0f;

		if (IsOnHighGround())
		{
			theDrawPos.mBodyY -= HIGH_GROUND_HEIGHT;
		}

		theDrawPos.mClipHeight = CLIP_HEIGHT_OFF;
	}
	else
	{
		theDrawPos.mBodyY = -mAltitude;
		theDrawPos.mClipHeight = CLIP_HEIGHT_OFF;
	}
}

int Zombie::GetDancerFrame()
{
	if (mFromWave == Zombie::ZOMBIE_WAVE_UI || IsImmobilizied())
		return 0;

	int aFrameLength = 20;
	int aFramesCount = 23;
	if (mZombiePhase == ZombiePhase::PHASE_DANCER_DANCING_IN)
	{
		aFramesCount = 11;
		aFrameLength = 10;
	}

#ifdef DO_FIX_BUGS
	if (mBoard)
	{
		return (mBoard->mMainCounter % (aFrameLength * aFramesCount)) / aFrameLength;  // fixes the "maid" cheat
	}
	else
	{
		return (mApp->mAppCounter % (aFrameLength * aFramesCount)) / aFrameLength;
	}
#else
	return (mApp->mAppCounter % (aFrameLength * aFramesCount)) / aFrameLength;
#endif
}

ZombiePhase Zombie::GetDancerPhase()
{
	int aFrame = GetDancerFrame();

	return
		aFrame <= 11 ? ZombiePhase::PHASE_DANCER_DANCING_LEFT :
		aFrame <= 12 ? ZombiePhase::PHASE_DANCER_WALK_TO_RAISE :
		aFrame <= 18 ? ZombiePhase::PHASE_DANCER_RAISE_LEFT_1 :
					   ZombiePhase::PHASE_DANCER_RAISE_LEFT_2;
}

bool Zombie::GetIceTrapDrawInfo(const ZombieDrawPosition& theDrawPos, float& theX, float& theY, float& theScale) const
{
	if (mInPool || mZombieType == ZombieType::ZOMBIE_BOSS)
		return false;

	float aOffsetX = 46.0f;
	float aOffsetY = theDrawPos.mBodyY + 92.0f;
	float aScale = 1.0f;
	switch (mZombieType)
	{
	case ZOMBIE_EXPLORER:
	case ZOMBIE_TOMB_RAISER:
		aOffsetX = theDrawPos.mImageOffsetX + 46.0f;
		aOffsetY = theDrawPos.mImageOffsetY + theDrawPos.mBodyY + 92.0f;
		break;
	case ZombieType::ZOMBIE_POGO:
		aOffsetX -= 10.0f;
		aOffsetY += 20.0f;
		break;
	case ZombieType::ZOMBIE_GARGANTUAR:
	case ZombieType::ZOMBIE_REDEYE_GARGANTUAR:
		aOffsetX -= 20.0f;
		aOffsetY -= 7.0f;
		aScale = 1.6f;
		break;
	case ZombieType::ZOMBIE_BUNGEE:
		aOffsetX -= 45.0f;
		aOffsetY -= 23.0f;
		aScale = 1.2f;
		break;
	case ZombieType::ZOMBIE_DIGGER:
		aOffsetX -= 27.0f;
		break;
	case ZombieType::ZOMBIE_CATAPULT:
		aOffsetX += 32.0f;
		break;
	case ZombieType::ZOMBIE_BALLOON:
		aOffsetX -= 9.0f;
		aOffsetY += 27.0f;
		break;
	default:
		break;
	}

	theX = aOffsetX;
	theY = aOffsetY;
	theScale = aScale;
	return true;
}

void Zombie::DrawIceTrap(Graphics* g, const ZombieDrawPosition& theDrawPos, bool theFront)
{
	float anX, aY, aScale;
	if (GetIceTrapDrawInfo(theDrawPos, anX, aY, aScale))
		PvzpDrawImageScaledF(g, theFront ? IMAGE_ICETRAP : IMAGE_ICETRAP2, anX, aY, aScale, aScale);
}

void Zombie::DrawButter(Graphics* g, const ZombieDrawPosition& theDrawPos)
{
	float aOffsetX = mPosX + theDrawPos.mImageOffsetX + theDrawPos.mHeadX + 11.0f;
	float aOffsetY = mPosY + theDrawPos.mImageOffsetY + theDrawPos.mHeadY + theDrawPos.mBodyY + 21.0f;
	float aScale = 1.0f;
	if (mZombieType == ZombieType::ZOMBIE_CATAPULT)
	{
		GetTrackPosition("Zombie_catapult_driver_head", aOffsetX, aOffsetY);
	}
	else if (mBodyReanimID != ReanimationID::REANIMATIONID_NULL)
	{
		GetTrackPosition("anim_head1", aOffsetX, aOffsetY);
	}
	aOffsetX -= mPosX + 29.0f;
	aOffsetY -= mPosY + 36.0f;

	switch (mZombieType)
	{
	case ZOMBIE_EXPLORER:
	case ZOMBIE_TOMB_RAISER:
		aOffsetY -= 5.0f;
		break;
	case ZombieType::ZOMBIE_POGO:
		aOffsetY -= 5.0f;
		break;
	case ZombieType::ZOMBIE_GARGANTUAR:
	case ZombieType::ZOMBIE_REDEYE_GARGANTUAR:
		aOffsetX -= 5.0f;
		aOffsetY -= 15.0f;
		aScale = 1.2f;
		break;
	case ZombieType::ZOMBIE_SQUASH_HEAD:
		aOffsetX += 6.0f;
		aOffsetY -= 9.0f;
		break;
	case ZombieType::ZOMBIE_WALLNUT_HEAD:
		aOffsetX -= 6.0f;
		aOffsetY -= 1.0f;
		break;
	case ZombieType::ZOMBIE_TALLNUT_HEAD:
		aOffsetX -= 24.0f;
		aOffsetY -= 39.0f;
		break;
	default:
		break;
	}

	PvzpDrawImageScaledF(g, IMAGE_REANIM_CORNPULT_BUTTER_SPLAT, aOffsetX, aOffsetY, aScale, aScale);
}

void Zombie::DrawGroundSlowEffects(Graphics* g, float theFootX, float theFootY, bool theInPool, bool theWalking,
	bool theSpikeSlow, bool theKelpSlow, uint32_t theTick, int theSpikeTimer, int theKelpTimer)
{
	if (!theSpikeSlow && !theKelpSlow)
		return;
	const int aFootX = static_cast<int>(theFootX);
	const int aFootY = static_cast<int>(theFootY);
	Graphics anEffectGraphics(*g);
	anEffectGraphics.SetColorizeImages(true);

	if (theSpikeSlow && IMAGE_DUST_PUFFS)
	{
		constexpr int aPuffDuration = 18;
		constexpr int aPuffInterval = 50;
		const int aTicksSinceHit = theSpikeTimer > 0 ? (SpikeweedStars::SlowDuration - theSpikeTimer) : aPuffDuration;
		const bool aHitPuff = aTicksSinceHit >= 0 && aTicksSinceHit < aPuffDuration;
		const int aPuffAge = aHitPuff ? aTicksSinceHit : static_cast<int>(theTick % aPuffInterval);
		if (aPuffAge >= 0 && aPuffAge < aPuffDuration && (aHitPuff || theWalking))
		{
			const int anAlpha = (aHitPuff ? 200 : 140) * (aPuffDuration - aPuffAge) / aPuffDuration;
			anEffectGraphics.SetColor(Color(170, 128, 81, anAlpha));
			const int aSpread = 4 + aPuffAge / 2;
			const int aLift = PvzpAnimateCurve(0, aPuffDuration, aPuffAge, 0, 6, PvzpCurves::CURVE_BOUNCE);
			anEffectGraphics.DrawImageCel(IMAGE_DUST_PUFFS, Rect(aFootX - aSpread - 5, aFootY - aLift - 4, 9, 7), 0);
			anEffectGraphics.DrawImageCel(IMAGE_DUST_PUFFS, Rect(aFootX + aSpread, aFootY - aLift - 5, 7, 6), 1);
			if (aHitPuff)
				anEffectGraphics.DrawImageCel(IMAGE_DUST_PUFFS, Rect(aFootX - 2, aFootY - aLift - 9, 6, 5), 2);
		}
	}

	if (theKelpSlow && theInPool && IMAGE_ZOMBIE_SEAWEED)
	{
		constexpr int aSinkDuration = 24;
		const int aVisibleTicks = std::clamp(theKelpTimer, 0, aSinkDuration);
		const int aSink = 7 * (aSinkDuration - aVisibleTicks) / aSinkDuration;
		const int aSway = PvzpAnimateCurve(0, 79, static_cast<int>(theTick % 80), -2, 2, PvzpCurves::CURVE_BOUNCE);
		anEffectGraphics.SetColor(Color(153, 190, 138, 220 * aVisibleTicks / aSinkDuration));
		anEffectGraphics.DrawImageCel(IMAGE_ZOMBIE_SEAWEED, Rect(aFootX - 17 + aSway, aFootY - 10 + aSink, 13, 13), 0);
		anEffectGraphics.DrawImageCel(IMAGE_ZOMBIE_SEAWEED, Rect(aFootX + 5 - aSway, aFootY - 8 + aSink, 10, 10), 1);
	}
}

void Zombie::DrawPlantStunStars(Graphics* g, const Rect& theBounds, uint32_t theTick)
{
	if (!IMAGE_PROJECTILE_STAR)
		return;
	for (int i = 0; i < 3; ++i)
	{
		const float anAngle = static_cast<float>(theTick) * 0.12f + i * 2.0943951f;
		const float x = theBounds.mX + theBounds.mWidth * 0.5f + std::cos(anAngle) * 17.0f - 8.0f;
		const float y = theBounds.mY - 9.0f + std::sin(anAngle) * 6.0f;
		PvzpDrawImageScaledF(g, IMAGE_PROJECTILE_STAR, x, y, PlantStunStarScale, PlantStunStarScale);
	}
}

void Zombie::DrawPyroPoisonSparks(Graphics* g, const Rect& theBounds, uint32_t theTick)
{
	const int aBaseX = theBounds.mX;
	const int aBaseY = theBounds.mY;
	for (int i = 0; i < 3; ++i)
	{
		const int aPhase = static_cast<int>((theTick + i * 11u) % 30u);
		const int aPx = aBaseX + ((i * 19 + 11) % std::max(12, theBounds.mWidth - 8));
		const int aPy = aBaseY + theBounds.mHeight - 10 - aPhase * 2;
		g->SetColor(i % 2 == 0 ? Color(220, 80, 190, 210) : Color(255, 100, 60, 210));
		g->FillRect(aPx, aPy, 3, 3);
	}
}

void Zombie::DrawGroundSlowEffects(Graphics* g, const ZombieDrawPosition& theDrawPos)
{
	if ((spikeSlowTimer <= 0 && kelpSlowTimer <= 0) || !IsOnBoard() || IsDeadOrDying() || IsFlying())
		return;
	const float aFootX = theDrawPos.mImageOffsetX + 65.0f * mScaleZombie;
	const float aFootY = theDrawPos.mImageOffsetY +
		(mInPool ? 79.0f : theDrawPos.mBodyY + 106.0f * mScaleZombie);
	DrawGroundSlowEffects(g, aFootX, aFootY, mInPool, !ZombieNotWalking(),
		spikeSlowTimer > 0, kelpSlowTimer > 0, static_cast<uint32_t>(mZombieAge), spikeSlowTimer, kelpSlowTimer);
}

void Zombie::DrawElectricChar(Graphics* g, Reanimation& anim, Rect bounds, unsigned tick, bool reduced)
{
	Graphics fx(*g);
	fx.mTransX += (tick & 1) ? 2 : -2;
	const unsigned sample = tick / 2;
	anim.mEnableExtraOverlayDraw = (sample & 1) != 0;
	anim.mExtraOverlayColor = Color(188, 252, 255);
	anim.Draw(&fx);
	anim.mEnableExtraOverlayDraw = false;

	const float x = bounds.mX + bounds.mWidth * 0.5f;
	const float y = bounds.mY + bounds.mHeight * 0.5f;
	const float w = bounds.mWidth * 0.28f;
	const float h = bounds.mHeight * 0.36f;
	const Color cyan(36, 211, 255);
	const Board::LightningArcVfx arcs[] = {
		{x - w, y - h, x + w, y + h, cyan, 1, 1},
		{x + w, y - h, x - w, y + h, cyan, 1, 1},
		{x - w, y + h * .3f, x + w, y - h * .3f, cyan, 1, 1}
	};
	fx.ClipRect(bounds.mX, bounds.mY, bounds.mWidth, bounds.mHeight);
	Board::DrawLightningArcs(&fx, std::span(arcs).first(reduced ? 1 : 3), sample);
	fx.SetColor(Color(214, 255, 255));
	for (int i = 0; i < (reduced ? 1 : 4); ++i)
	{
		const unsigned hash = (sample + i * 73u) * 2654435761u;
		const float sx = x + ((hash & 1) ? w : -w);
		const float sy = y + (static_cast<int>((hash >> 8) & 31) - 16) * h / 16;
		fx.DrawLine(sx, sy, sx + ((hash & 2) ? 3 : -3), sy - 3);
	}
}

void Zombie::Draw(Graphics* g)
{
	if (const auto* st = PuppeteerSideTable::TryGet(*this);
		st && st->boss && (mApp->mAugmentTestActive || st->network || mFromWave == ZOMBIE_WAVE_PUPPETEER) && !IsDeadOrDying())
	{
		DrawPrototypeBoss(g);
		return;
	}

	if (mElectricCharred)
	{
		if (auto* anim = mApp->ReanimationTryToGet(mMoweredReanimID))
		{
			Graphics world(*g);
			world.mTransX -= mX;
			world.mTransY -= mY;
			DrawElectricChar(&world, *anim, GetZombieRect(), ElectricCharTicks - mElectricCharTimer,
				mApp->mClientSettings.mReduceHighWaveEffects || mBoard->mZombies.mSize > 50 ||
				mBoard->mZombies.mSize + mBoard->mPlants.mSize + mBoard->mProjectiles.mSize > 160);
		}
		return;
	}
	if (mEnemyHexBarrierHealth > 0 && !mMindControlled && !IsDeadOrDying())
	{
		const Rect bounds = GetZombieRect();
		DrawEnemyHexBarrier(g, bounds.mX - mX, bounds.mY - mY + bounds.mHeight / 5, bounds.mWidth);
	}
	if (mZombieHeight == ZombieHeight::HEIGHT_GETTING_BUNGEE_DROPPED)
		return;

	ZombieDrawPosition aDrawPos;
	GetDrawPos(aDrawPos);

	if (mApp->mGameScene == GameScenes::SCENE_ZOMBIES_WON && !SetupDrawZombieWon(g))
		return;
	const float aTransX = g->mTransX;
	const float aShockJitter = (mElementReactions.mShockParalyzeTimer > 0 && !IsDeadOrDying())
		? ((mElementReactions.mShockParalyzeTimer % 4 < 2) ? 1.5f : -1.5f) : 0.0f;
	g->mTransX += GetKnockbackDrawOffset() + aShockJitter;

	if (mIceTrapCounter > 0)
	{
		DrawIceTrap(g, aDrawPos, false);
	}
	if (mApp->mGameMode != GameMode::GAMEMODE_CHALLENGE_INVISIGHOUL || mFromWave == Zombie::ZOMBIE_WAVE_UI)
	{
		if (mBodyReanimID != ReanimationID::REANIMATIONID_NULL)
		{
			DrawReanim(g, aDrawPos, RENDER_GROUP_NORMAL);
		}
		else
		{
			//DrawZombie(g, aDrawPos);
		}
		DrawGroundSlowEffects(g, aDrawPos);
	}
	if (mIceTrapCounter > 0)
	{
		DrawIceTrap(g, aDrawPos, true);
	}
	if (mButteredCounter > 0)
	{
		DrawButter(g, aDrawPos);
	}
	if (!mApp->mClientSettings.mShowHealthBars && mDeathMarks > 0 && !IsDeadOrDying() && mZombieType != ZombieType::ZOMBIE_BOSS)
	{
		const auto aBounds = GetZombieRect();
		ZombieStatusMeter::DrawDeathMark(*g, aBounds.mX + aBounds.mWidth / 2 - mX, aBounds.mY - mY + 8, mDeathMarks);
	}

	if (mAttachmentID != AttachmentID::ATTACHMENTID_NULL)
	{
		Graphics theParticleGraphics(*g);
		MakeParentGraphicsFrame(&theParticleGraphics);
		theParticleGraphics.mTransY += aDrawPos.mBodyY;

		if (aDrawPos.mClipHeight > CLIP_HEIGHT_LIMIT)
		{
			float aDrawHeight = 120.0f - aDrawPos.mClipHeight + 21.0f;
			theParticleGraphics.ClipRect(mX + aDrawPos.mImageOffsetX - 400.0f, mY + aDrawPos.mImageOffsetY - 28.0f, 920, aDrawHeight);
		}

		AttachmentDraw(mAttachmentID, &theParticleGraphics, false);
	}

	g->ClearClipRect();
	if (mPlantStunTimer > 0 && IMAGE_PROJECTILE_STAR &&
		(mApp->mGameMode != GAMEMODE_CHALLENGE_INVISIGHOUL || mFromWave == ZOMBIE_WAVE_UI))
	{
		for (int i = 0; i < 3; ++i)
		{
			float x, y;
			if (GetPlantStunStarPosition(i, x, y))
				PvzpDrawImageScaledF(g, IMAGE_PROJECTILE_STAR, x - mX, y - mY, PlantStunStarScale, PlantStunStarScale);
		}
	}
	if (mElementReactions.mPyroPoisonDotTimer > 0 && !IsDeadOrDying() && IsOnBoard())
	{
		const Rect aBounds = GetZombieRect();
		const int aBaseX = aBounds.mX - mX;
		const int aBaseY = aBounds.mY - mY;
		for (int i = 0; i < 3; ++i)
		{
			const int aPhase = (mElementReactions.mPyroPoisonDotTimer + i * 11) % 30;
			const int aPx = aBaseX + ((i * 19 + 11) % std::max(12, aBounds.mWidth - 8));
			const int aPy = aBaseY + aBounds.mHeight - 10 - aPhase * 2;
			g->SetColor(i % 2 == 0 ? Color(220, 80, 190, 210) : Color(255, 100, 60, 210));
			g->FillRect(aPx, aPy, 3, 3);
		}
	}
	g->mTransX = aTransX;
}

bool Zombie::CanTargetPlant(Plant* thePlant, ZombieAttackType theAttackType)
{
	// Smash targeting also uses ATTACKTYPE_CHEW.
	if (thePlant && theAttackType == ATTACKTYPE_CHEW && thePlant->BonkActive() &&
		mZombieType != ZOMBIE_GARGANTUAR && mZombieType != ZOMBIE_REDEYE_GARGANTUAR &&
		mZombieType != ZOMBIE_ZAMBONI && mZombieType != ZOMBIE_CATAPULT && mZombieType != ZOMBIE_BOSS) return false;
	if (thePlant && SolarSageSideTable::Locked(thePlant->mSeedType, thePlant->mState))
		return false;
    if (thePlant && thePlant->mSeedType == SEED_ICEBERG_LETTUCE &&
		(thePlant->mState == STATE_ICEBERG_WINDUP || thePlant->mState == STATE_ICEBERG_RELEASE))
		return false;
	if (mBoard->IsGoldenFlowerPot(thePlant))
		return false;
	if (mApp->IsWallnutBowlingLevel() && theAttackType != ZombieAttackType::ATTACKTYPE_VAULT)
		return false;

	if (thePlant->NotOnGround() || thePlant->mSeedType == SeedType::SEED_TANGLEKELP)
		return false;

	const bool anAirborneBite = mZombiePhase == PHASE_BALLOON_FLYING && theAttackType == ATTACKTYPE_CHEW;
	if (!mInPool && !anAirborneBite && mBoard->IsPoolSquare(thePlant->mPlantCol, thePlant->mRow))
		return false;

	if (mZombiePhase == ZombiePhase::PHASE_DIGGER_TUNNELING)
	{
		return thePlant->mSeedType == SeedType::SEED_POTATOMINE && thePlant->mState == PlantState::STATE_NOTREADY;
	}

	if (thePlant->IsSpiky())
	{
		if (mZombiePhase == PHASE_NEWSPAPER_MADDENING)
			return false;
		return
			anAirborneBite || mZombieType == ZombieType::ZOMBIE_GARGANTUAR ||
			mZombieType == ZombieType::ZOMBIE_REDEYE_GARGANTUAR ||
			mZombieType == ZombieType::ZOMBIE_ZAMBONI ||
			mBoard->IsPoolSquare(thePlant->mPlantCol, thePlant->mRow) ||
			mBoard->GetFlowerPotAt(thePlant->mPlantCol, thePlant->mRow);  // this lets ladder zombies ladder spikeweed/spikerock planted in flower pots
	}

	if (theAttackType == ZombieAttackType::ATTACKTYPE_DRIVE_OVER)
	{
		if (thePlant->mSeedType == SeedType::SEED_CHERRYBOMB || thePlant->mSeedType == SeedType::SEED_JALAPENO ||
			thePlant->mSeedType == SeedType::SEED_BLOVER || thePlant->mSeedType == SeedType::SEED_SQUASH)
		{
			return false;
		}
		if (thePlant->mSeedType == SeedType::SEED_DOOMSHROOM || thePlant->mSeedType == SeedType::SEED_ICESHROOM)
		{
			return thePlant->mIsAsleep;
		}
	}

	if (mZombiePhase == ZombiePhase::PHASE_LADDER_CARRYING || mZombiePhase == ZombiePhase::PHASE_LADDER_PLACING)
	{
		bool aPlaceLadder = false;
		if (thePlant->mSeedType == SeedType::SEED_WALLNUT || thePlant->mSeedType == SeedType::SEED_TALLNUT || thePlant->mSeedType == SeedType::SEED_PUMPKINSHELL)
		{
			aPlaceLadder = true;
		}

		if (mBoard->GetLadderAt(thePlant->mPlantCol, thePlant->mRow))
		{
			aPlaceLadder = false;
		}

		if ((theAttackType == ZombieAttackType::ATTACKTYPE_CHEW && aPlaceLadder) || (theAttackType == ZombieAttackType::ATTACKTYPE_LADDER && !aPlaceLadder))
		{
			return false;
		}
	}

	if (theAttackType == ZombieAttackType::ATTACKTYPE_CHEW)
	{
		Plant* aTopPlant = mBoard->GetTopPlantAt(thePlant->mPlantCol, thePlant->mRow, PlantPriority::TOPPLANT_EATING_ORDER);
		if (aTopPlant != thePlant && aTopPlant && CanTargetPlant(aTopPlant, theAttackType))
		{
			return false;
		}
	}

	if (theAttackType == ZombieAttackType::ATTACKTYPE_VAULT)
	{
		Plant* aTopPlant = mBoard->GetTopPlantAt(thePlant->mPlantCol, thePlant->mRow, PlantPriority::TOPPLANT_ONLY_NORMAL_POSITION);
		if (aTopPlant != thePlant && aTopPlant && CanTargetPlant(aTopPlant, theAttackType))
		{
			return false;
		}
	}

	return true;
}

Plant* Zombie::FindPlantTarget(ZombieAttackType theAttackType)
{
	Rect aAttackRect = GetZombieAttackRect();

	for (Plant* aPlant : mBoard->mPlants)
	{
		if (aPlant->mDead)
			continue;
		if (aPlant->mRow == mRow)
		{
			Rect aPlantRect = aPlant->GetPlantRect();
			if (GetRectOverlap(aAttackRect, aPlantRect) >= 20 && CanTargetPlant(aPlant, theAttackType))
			{
				return aPlant;
			}
		}
	}

	return nullptr;
}

Zombie* Zombie::FindZombieTarget()
{
	if (mZombiePhase == ZombiePhase::PHASE_DIGGER_TUNNELING)
		return nullptr;

	Rect aAttackRect = GetZombieAttackRect();

	for (Zombie* aZombie : mBoard->mZombies)
	{
		if (aZombie->mDead)
			continue;
		if (!aZombie->IsVaseDropTarget() && mMindControlled != aZombie->mMindControlled &&
			!aZombie->IsFlying() &&
			aZombie->mZombiePhase != ZombiePhase::PHASE_DIGGER_TUNNELING &&
			aZombie->mZombiePhase != ZombiePhase::PHASE_BUNGEE_DIVING &&
			aZombie->mZombiePhase != ZombiePhase::PHASE_BUNGEE_DIVING_SCREAMING &&
			aZombie->mZombiePhase != ZombiePhase::PHASE_BUNGEE_RISING &&
			aZombie->mZombieHeight != ZombieHeight::HEIGHT_GETTING_BUNGEE_DROPPED &&
			!aZombie->IsDeadOrDying() &&
			aZombie->mRow == mRow)
		{
			Rect aZombieRect = aZombie->GetZombieRect();
			int aOverlap = GetRectOverlap(aAttackRect, aZombieRect);
			if (aOverlap >= 20 || (aOverlap >= 0 && aZombie->mIsEating))
			{
				return aZombie;
			}
		}
	}

	return nullptr;
}

void Zombie::SquishAllInSquare(int theX, int theY, ZombieAttackType theAttackType)
{
	const bool aIsGargantuar = mZombieType == ZombieType::ZOMBIE_GARGANTUAR || mZombieType == ZombieType::ZOMBIE_REDEYE_GARGANTUAR;
	if (Plant* aPumpkin = mBoard->LivePumpkinAt(theX, theY))
	{
		if (aPumpkin->HasArmor() && theAttackType == ZombieAttackType::ATTACKTYPE_DRIVE_OVER)
		{
			aPumpkin->BreakArmor(this);
			if (mZombieType != ZombieType::ZOMBIE_BOSS)
			{
			    mPosX = std::min(mPosX + static_cast<float>(LAWN_TILE_WIDTH), 820.0f);
			    mX = static_cast<int>(mPosX);
			}
		}
		else if (aPumpkin->HasArmor() && aIsGargantuar)
			aPumpkin->TakeDamage(1000, this);
		else
		{
			mBoard->mPlantsEaten++;
			aPumpkin->Squish(this);
		}
		return;
	}
	if (theAttackType == ZombieAttackType::ATTACKTYPE_DRIVE_OVER)
	{
		bool aBlockedByArmor = false;
		for (Plant* aPlant : mBoard->mPlants)
		{
			if (aPlant->mDead || aPlant->mRow != theY || aPlant->mPlantCol != theX || aPlant->IsSpiky())
				continue;
			if (aPlant->HasArmor())
			{
				aBlockedByArmor = true;
				aPlant->BreakArmor(this);
			}
		}
		if (aBlockedByArmor)
		{
			// Vehicle zombie is knocked back 1 tile (80px) after breaking plant armor.
			if (mZombieType != ZombieType::ZOMBIE_BOSS)
			{
			    mPosX = std::min(mPosX + 80.0f, 820.0f);
			    mX = static_cast<int>(mPosX);
			}
			return;
		}
	}

	for (Plant* aPlant : mBoard->mPlants)
	{
		if (aPlant->mDead || aPlant->IsSquashInvulnerable())
			continue;
		if (aPlant->mRow == theY && aPlant->mPlantCol == theX)
		{
			if (theAttackType == ZombieAttackType::ATTACKTYPE_DRIVE_OVER && aPlant->IsSpiky())
			{
				continue;
			}

			if (aIsGargantuar && aPlant->mSeedType == SeedType::SEED_SPIKEWEED && !aPlant->NotOnGround())
			{
				if (aPlant->SpikeweedResistCrush())
					continue;
			}

			if ((aIsGargantuar || theAttackType == ATTACKTYPE_DRIVE_OVER) && aPlant->TriggerSolarSage(this))
				continue;

			if (aIsGargantuar && aPlant->HasArmor())
			{
				aPlant->TakeDamage(1000, this);
				continue;
			}

			if (aPlant->mSeedType != SeedType::SEED_SPIKEROCK)
			{
				mBoard->mPlantsEaten++;
				aPlant->Squish(this);
			}
		}
	}
}

void Zombie::ZamboniDeath(unsigned int theDamageFlags)
{
	if (TestBit(theDamageFlags, DamageFlags::DAMAGE_SPIKE))
	{
		mFlatTires = true;
		mApp->PlayFoley(FoleyType::FOLEY_TIRE_POP);
		mZombiePhase = ZombiePhase::PHASE_ZOMBIE_DYING;
		SpreadPoisonOnDeath();
		ClearDeathStatus();
		mApp->AddPvzpParticle(mPosX + 29.0f, mPosY + 114.0f, mRenderOrder + 1, ParticleEffect::PARTICLE_ZAMBONI_TIRE);
		mVelX = 0.0f;

		if (Rand(4) == 0 && mPosX < 600.0f)
		{
			PlayZombieReanim("anim_wheelie2", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 10, 10.0f);
			mPhaseCounter = 280;
		}
		else
		{
			Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
			PvzpParticleSystem* aParticle = mApp->AddPvzpParticle(0.0f, 0.0f, 0, ParticleEffect::PARTICLE_ZAMBONI_SMOKE);
			if (aParticle)
			{
				aBodyReanim->AttachParticleToTrack("zombie_zamboni_1", aParticle, 35.0f, 85.0f);
			}

			mPhaseCounter = 280;
			PlayZombieReanim("anim_wheelie1", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 10, 12.0f);
		}
	}
	else
	{
		mApp->AddPvzpParticle(mPosX + 80.0f, mPosY + 60.0f, mRenderOrder + 1, ParticleEffect::PARTICLE_ZAMBONI_EXPLOSION);
		DieWithLoot();
		mApp->PlayFoley(FoleyType::FOLEY_EXPLOSION);
	}
}

void Zombie::CatapultDeath(unsigned int theDamageFlags)
{
	if (TestBit(theDamageFlags, DamageFlags::DAMAGE_SPIKE))
	{
		mApp->PlayFoley(FoleyType::FOLEY_TIRE_POP);
		mZombiePhase = ZombiePhase::PHASE_ZOMBIE_DYING;
		SpreadPoisonOnDeath();
		ClearDeathStatus();
		mApp->AddPvzpParticle(mPosX + 29.0f, mPosY + 114.0f, mRenderOrder + 1, ParticleEffect::PARTICLE_ZAMBONI_TIRE);
		mVelX = 0.0f;

		AddAttachedParticle(47, 77, ParticleEffect::PARTICLE_ZAMBONI_SMOKE);
		mPhaseCounter = 280;
		PlayZombieReanim("anim_bounce", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 10, 12.0f);
	}
	else
	{
		mApp->AddPvzpParticle(mPosX + 80.0f, mPosY + 60.0f, mRenderOrder + 1, ParticleEffect::PARTICLE_CATAPULT_EXPLOSION);
		DieWithLoot();
		mApp->PlayFoley(FoleyType::FOLEY_EXPLOSION);
	}
}

void Zombie::CheckSquish(ZombieAttackType theAttackType)
{
	Rect aAttackRect = GetZombieAttackRect();

	if (theAttackType == ZombieAttackType::ATTACKTYPE_DRIVE_OVER && !mMindControlled)
	{
		const bool aVehicle = mZombieType == ZombieType::ZOMBIE_ZAMBONI || mZombieType == ZombieType::ZOMBIE_CATAPULT;
		for (Plant* aPlant : mBoard->mPlants)
		{
			const bool aSpikeRock = aVehicle && aPlant->mSeedType == SEED_SPIKEROCK;
			const bool aStarSpikeweed = aPlant->mSeedType == SEED_SPIKEWEED && aPlant->ActiveStarEffects().spikeCrushCharges > 0;
			if ((!aSpikeRock && !aStarSpikeweed) ||
				aPlant->mRow != mRow || aPlant->NotOnGround() || aPlant->IsOnHighGround() != mOnHighGround ||
				GetRectOverlap(aAttackRect, aPlant->GetPlantRect()) < 20)
				continue;
			if (mBoard->LivePumpkinAt(aPlant->mPlantCol, aPlant->mRow))
				continue;
			if (aSpikeRock)
				aPlant->SpikeRockPopVehicle(this);
			else
				aPlant->SpikeweedPopVehicle(this);
			if (IsDeadOrDying())
				return;
		}
	}

	for (Plant* aPlant : mBoard->mPlants)
	{
		if (aPlant->mDead)
			continue;
		if (aPlant->mRow == mRow)
		{
			Rect aPlantRect = aPlant->GetPlantRect();
			if (GetRectOverlap(aAttackRect, aPlantRect) >= 20 && CanTargetPlant(aPlant, theAttackType) && !aPlant->IsSpiky())
			{
				SquishAllInSquare(aPlant->mPlantCol, aPlant->mRow, theAttackType);
				break;
			}
		}
	}

	if (mApp->IsIZombieLevel())
	{
		GridItem* aBrain = mBoard->mChallenge->IZombieGetBrainTarget(this);
		if (aBrain)
		{
			mBoard->mChallenge->IZombieSquishBrain(aBrain);
		}
	}
}

bool Zombie::IsImmobilizied()
{
	return mIceTrapCounter > 0 || mButteredCounter > 0 || mPlantStunTimer > 0 || mElementReactions.mShockParalyzeTimer > 0;
}

bool Zombie::GetPlantStunStarPosition(int theIndex, float& theX, float& theY)
{
	if (mPlantStunTimer <= 0 || IsDeadOrDying() || !IsOnBoard())
		return false;
	const auto aBounds = GetZombieRect();
	const float anAngle = -mPlantStunTimer * 0.12f + theIndex * 2.0943951f;
	theX = aBounds.mX + aBounds.mWidth * 0.5f + std::cos(anAngle) * 17.0f - 8.0f;
	theY = aBounds.mY - 9.0f + std::sin(anAngle) * 6.0f;
	return true;
}

void Zombie::ApplyPlantStun(int theTicks, bool theUseEnemyHexModifiers)
{
	if (theTicks <= 0 || mZombieType == ZombieType::ZOMBIE_BOSS ||
		mZombieType == ZombieType::ZOMBIE_PUPPETEER || mZombiePhase == PHASE_JACK_IN_THE_BOX_POPPING)
		return;
	bool aScaledByHeavyTenacity = false;
	if (theUseEnemyHexModifiers)
	{
		if (HasEnemyHex(EnemyHex::UnyieldingMarch))
			return;
		aScaledByHeavyTenacity = HasEnemyHex(EnemyHex::HeavyTenacity);
		theTicks = EnemyHexControlDuration(theTicks);
	}
	if (theTicks <= mPlantStunTimer || IsDeadOrDying() || mMindControlled ||
		(mApp->mRelay && mApp->mRelay->IsTransferring(mBoard->ZombieGetID(this))))
		return;
	if (ZombieCcImmunitySideTable::TryBlockHardCc(*this))
		return;
	mPlantStunTimer = theTicks;
	ZombieCcImmunitySideTable::OnPlantStunApplied(*this, theTicks, aScaledByHeavyTenacity);
	UpdateAnimSpeed();
}

void Zombie::OnTallnutIntercept(Plant* thePlant)
{
	const int aBaseDamage = thePlant->ActiveStarEffects().tallnutInterceptDamage;
	if (aBaseDamage <= 0 || mMindControlled)
		return;
	constexpr unsigned int aFlags = 1U << DamageFlags::DAMAGE_BYPASSES_SHIELD;
	TakeDamage(thePlant->ResolveDamage(aBaseDamage, 1.0, this, aFlags), aFlags, thePlant->mSeedType);
	ApplyPlantStun(TallnutStars::InterceptStunDuration);
}

void Zombie::UpdateTorchwoodBiteDamage()
{
	if (mTorchwoodBiteTarget == PlantID::PLANTID_NULL)
		return;
	Plant* aPlant = mBoard->mPlants.DataArrayTryToGet(static_cast<unsigned int>(mTorchwoodBiteTarget));
	if (IsDeadOrDying() || mMindControlled || !mIsEating || !mHasHead || mYuckyFace ||
		!aPlant || aPlant->mDead || FindPlantTarget(ZombieAttackType::ATTACKTYPE_CHEW) != aPlant ||
		FindZombieTarget())
	{
		mTorchwoodBiteTarget = PlantID::PLANTID_NULL;
		mTorchwoodBiteTicks = 0;
		return;
	}
	if (++mTorchwoodBiteTicks < TorchwoodStars::BiteDamageInterval)
		return;
	mTorchwoodBiteTicks = 0;
	const int aBaseDamage = aPlant->ActiveStarEffects().torchwoodBiteDamage;
	if (aBaseDamage > 0)
	{
		constexpr unsigned int aFlags = 1U << DamageFlags::DAMAGE_BYPASSES_SHIELD;
		TakeDamage(aPlant->ResolveDamage(aBaseDamage, 1.0, this, aFlags), aFlags, aPlant->mSeedType);
	}
}

bool Zombie::IsMovingAtChilledSpeed()
{
	if (IsSandstormFlying()) return false;
	if (mChilledCounter > 0)
		return true;

	if (mZombieType == ZombieType::ZOMBIE_DANCER || mZombieType == ZombieType::ZOMBIE_BACKUP_DANCER)
	{
		Zombie* aLeader;
		if (mZombieType == ZombieType::ZOMBIE_DANCER)
		{
			aLeader = this;
		}
		else
		{
			aLeader = mBoard->ZombieTryToGet(mRelatedZombieID);
		}

		if (aLeader)
		{
			if (aLeader->mChilledCounter > 0)
			{
				return true;
			}

			for (int i = 0; i < NUM_BACKUP_DANCERS; i++)
			{
				Zombie* aDancer = mBoard->ZombieTryToGet(aLeader->mFollowerZombieID[i]);
				if (aDancer && aDancer->mChilledCounter > 0)
				{
					return true;
				}
			}
		}
	}

	return false;
}

void Zombie::SetAnimRate(float theAnimRate)
{
	mOriginalAnimRate = theAnimRate;
	ApplyAnimRate(theAnimRate);
}

void Zombie::ApplyAnimRate(float theAnimRate)
{
	Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
	if (aBodyReanim)
	{
		float aRate = IsMovingAtChilledSpeed() ? theAnimRate * EnemyHexSlow(CHILLED_ANIM_RATE_FACTOR) : theAnimRate;
		if (mBoard && mBoard->HasRandomProjectilesMutator() && !IsDeadOrDying())
			aRate *= 1.5f;
		const double aSpeedBonus = GiantTossImpSpeedBonus() + RelayWaveSpeedBonus();
		if (aSpeedBonus > 0.0 && !IsDeadOrDying() && (mIsEating || !ZombieNotWalking()))
			aRate = static_cast<float>(AttributeResolution::ResolveAdditiveValueDouble(aRate, 0.0, aSpeedBonus));
		aBodyReanim->mAnimRate = aRate;
	}
}

void Zombie::UpdateAnimSpeed()
{
	if (!IsOnBoard())
		return;

	Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
	if (aBodyReanim == nullptr)
		return;

	if (IsDeadOrDying())
	{
		aBodyReanim->mAnimRate = mOriginalAnimRate;
		return;
	}
	if (aBodyReanim->IsNewspaperLungePose())
	{
		aBodyReanim->mAnimRate = 0.0f;
		return;
	}
	if (IsImmobilizied() || (mYuckyFace && mYuckyFaceCounter < 170))
	{
		ApplyAnimRate(0.0f);
		return;
	}

	if (mZombieType == ZOMBIE_EXPLORER)
	{
		ApplyAnimRate(mIsEating ? 30.0f : 30.0f * ExplorerState::Speed());
		return;
	}
	if (mZombieType == ZOMBIE_TOMB_RAISER)
	{
		ApplyAnimRate(TombRaiserSideTable::IsCasting(*this)
			? TombRaiserSideTable::ReadConfig().throwAnimFps
			: (mIsEating ? 30.0f : 30.0f * TombRaiserSideTable::Speed()));
		return;
	}
	if (mZombiePhase == ZombiePhase::PHASE_SNORKEL_UP_TO_EAT || mZombiePhase == ZombiePhase::PHASE_SNORKEL_DOWN_FROM_EAT)
	{
		ApplyAnimRate(mOriginalAnimRate);
		return;
	}

	if (mIsEating && mZombiePhase == PHASE_NEWSPAPER_MAD)
	{
		aBodyReanim->mAnimRate = static_cast<float>(std::min(100.0, 36.0 * TICKS_BETWEEN_EATS * NewspaperBitesPerTick(*this)));
	}
	else if (mIsEating)
	{
		if (mZombieType == ZombieType::ZOMBIE_POLEVAULTER || mZombieType == ZombieType::ZOMBIE_BALLOON || mZombieType == ZombieType::ZOMBIE_IMP ||
			mZombieType == ZombieType::ZOMBIE_DIGGER || mZombieType == ZombieType::ZOMBIE_JACK_IN_THE_BOX || mZombieType == ZombieType::ZOMBIE_SNORKEL ||
			mZombieType == ZombieType::ZOMBIE_YETI)
		{
			ApplyAnimRate(20.0f);
		}
		else
		{
			ApplyAnimRate(mIsEnraged ? 36.0f * FAST_EAT_RATE_NUMERATOR / FAST_EAT_RATE_DENOMINATOR : 36.0f);
		}
	}
	else
	{
		if (ZombieNotWalking() || IsBobsledTeamWithSled() || mZombieType == ZombieType::ZOMBIE_CATAPULT ||
			mZombiePhase == ZombiePhase::PHASE_DOLPHIN_RIDING || mZombiePhase == ZombiePhase::PHASE_SNORKEL_WALKING_IN_POOL)
		{
			ApplyAnimRate(mOriginalAnimRate);
		}
		else if (aBodyReanim->TrackExists("_ground"))
		{
			ReanimatorTrack* aTrack = &aBodyReanim->mDefinition->mTracks.tracks[aBodyReanim->FindTrackIndex("_ground")];
			float aDistance = aTrack->mTransforms.mTransforms[aBodyReanim->mFrameStart + aBodyReanim->mFrameCount - 1].mTransX - aTrack->mTransforms.mTransforms[aBodyReanim->mFrameStart].mTransX;
			if (aDistance >= 1e-6f)
			{
				float aOneOverSpeed = aBodyReanim->mFrameCount / aDistance;
				float aAnimRate = mVelX * JackRushMoveMultiplier() * aOneOverSpeed * 47.0f / mScaleZombie;
				ApplyAnimRate(aAnimRate);
			}
		}
	}
}

void Zombie::ConvertToNormalZombie()
{
	StopZombieSound();
	mPosY = GetPosYBasedOnRow(mRow);
	mX = static_cast<int>(mPosX);
	mY = static_cast<int>(mPosY);

	mZombieType = ZombieType::ZOMBIE_NORMAL;
	mZombiePhase = ZombiePhase::PHASE_ZOMBIE_NORMAL;
	mJackRushing = false;
	mZombieAttackRect = Rect(50, 0, 20, 115);

	mAnimFrames = 12;
	mAnimTicksPerFrame = 12;
	mPhaseCounter = 0;

	PickRandomSpeed();
}

void Zombie::StartEating()
{
	if (mIsEating)
		return;

	mIsEating = true;

	if (mZombiePhase == ZombiePhase::PHASE_DIGGER_TUNNELING)
		return;

	if (mZombiePhase == ZombiePhase::PHASE_LADDER_CARRYING)
	{
		PlayZombieReanim("anim_laddereat", ReanimLoopType::REANIM_LOOP, 20, 0.0f);
	}
	else if (mZombiePhase == ZombiePhase::PHASE_NEWSPAPER_MAD)
	{
		auto* aBody = mApp->ReanimationTryToGet(mBodyReanimID);
		const int aBlendTicks = aBody && aBody->IsNewspaperLungePose() ? 5 : 20;
		PlayZombieReanim("anim_eat_nopaper", ReanimLoopType::REANIM_LOOP, aBlendTicks, 0.0f);
	}
	else
	{
		if (mZombieType != ZombieType::ZOMBIE_SNORKEL || (mBoard->mHasWaterwayMap && !mInPool))
		{
			PlayZombieReanim("anim_eat", ReanimLoopType::REANIM_LOOP, 20, 0.0f);
			if (mZombiePhase == PHASE_DOLPHIN_WALKING && mBoard->mHasWaterwayMap)
				ReanimShowPrefix("Zombie_dolphinrider_dolphin", RENDER_GROUP_HIDDEN);
		}

		if (mShieldType == SHIELDTYPE_DOOR || (UsesPlainLayeredTracks() && mShieldType == SHIELDTYPE_NEWSPAPER))
		{
			ShowDoorArms(false);
		}
	}
}

void Zombie::StartWalkAnim(int theBlendTime)
{
	Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
	if (aBodyReanim == nullptr)
		return;

	PickRandomSpeed();
	if (mZombieType == ZOMBIE_EXPLORER)
	{
		PlayZombieReanim("anim_walk", REANIM_LOOP, theBlendTime, 30.0f * ExplorerState::Speed());
	}
	else if (mZombieType == ZOMBIE_TOMB_RAISER)
	{
		PlayZombieReanim("anim_walk", REANIM_LOOP, theBlendTime, 30.0f * TombRaiserSideTable::Speed());
	}
	else if (mZombiePhase == PHASE_BALLOON_FLYING)
	{
		PlayZombieReanim("anim_idle", REANIM_LOOP, theBlendTime, 0.0f);
	}
	else if (mZombiePhase == PHASE_DOLPHIN_RIDING && mBoard && mBoard->mHasWaterwayMap)
	{
		PlayZombieReanim("anim_ride", REANIM_LOOP_FULL_LAST_FRAME, theBlendTime, 12.0f);
	}
	else if (mZombiePhase == PHASE_DOLPHIN_WALKING && mBoard && mBoard->mHasWaterwayMap)
	{
		ReanimShowPrefix("Zombie_dolphinrider_dolphin", RENDER_GROUP_NORMAL);
		PlayZombieReanim("anim_walkdolphin", REANIM_LOOP, theBlendTime, 0.0f);
	}
	else if (mZombiePhase == ZombiePhase::PHASE_LADDER_CARRYING)
	{
		PlayZombieReanim("anim_ladderwalk", ReanimLoopType::REANIM_LOOP, theBlendTime, 0.0f);
	}
	else if (mZombiePhase == ZombiePhase::PHASE_NEWSPAPER_MAD)
	{
		PlayZombieReanim("anim_walk_nopaper", ReanimLoopType::REANIM_LOOP, theBlendTime, 0.0f);
	}
	else if (mInPool && mZombieHeight != ZombieHeight::HEIGHT_IN_TO_POOL && mZombieHeight != ZombieHeight::HEIGHT_OUT_OF_POOL && aBodyReanim->TrackExists("anim_swim"))
	{
		PlayZombieReanim("anim_swim", ReanimLoopType::REANIM_LOOP, theBlendTime, 0.0f);
	}
	else if ((mZombieType == ZombieType::ZOMBIE_NORMAL || mZombieType == ZombieType::ZOMBIE_TRAFFIC_CONE || mZombieType == ZombieType::ZOMBIE_PAIL) && mBoard->mDanceMode)
	{
		PlayZombieReanim("anim_dance", ReanimLoopType::REANIM_LOOP, theBlendTime, 0.0f);
	}
	else
	{
		int aWalkAnimVariant = Rand(2);
		if (mZombieType == ZombieType::ZOMBIE_PEA_HEAD)
		{
			aWalkAnimVariant = 0;
		}
		if (mZombieType == ZombieType::ZOMBIE_FLAG)
		{
			aWalkAnimVariant = 0;
		}

		if (aWalkAnimVariant == 0 && aBodyReanim->TrackExists("anim_walk2"))
		{
			PlayZombieReanim("anim_walk2", ReanimLoopType::REANIM_LOOP, theBlendTime, 0.0f);
		}
		else if (aBodyReanim->TrackExists("anim_walk"))
		{
			PlayZombieReanim("anim_walk", ReanimLoopType::REANIM_LOOP, theBlendTime, 0.0f);
		}
	}
}

void Zombie::StopEating()
{
	mTorchwoodBiteTarget = PlantID::PLANTID_NULL;
	mTorchwoodBiteTicks = 0;
	mNewspaperBiteStacks = 0;
	mNewspaperBiteProgress = 0.0f;
	mNewspaperPlantTarget = PLANTID_NULL;
	mNewspaperZombieTarget = ZOMBIEID_NULL;
	if (!mIsEating)
		return;

	mIsEating = false;
	Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);

	if (mZombiePhase == ZombiePhase::PHASE_DIGGER_TUNNELING)
		return;

	if (aBodyReanim && (mZombieType != ZombieType::ZOMBIE_SNORKEL || (mBoard->mHasWaterwayMap && !mInPool)))
	{
		StartWalkAnim(20);
	}

	if (mShieldType == SHIELDTYPE_DOOR || (UsesPlainLayeredTracks() && mShieldType == SHIELDTYPE_NEWSPAPER))
	{
		AttachShield();
	}

	UpdateAnimSpeed();
}

void Zombie::CheckNewspaperBite()
{
	Zombie* aZombie = FindZombieTarget();
	Plant* aPlant = !aZombie && !mMindControlled ? FindPlantTarget(ATTACKTYPE_CHEW) : nullptr;
	const auto aZombieId = aZombie ? mBoard->ZombieGetID(aZombie) : ZOMBIEID_NULL;
	const auto aPlantId = aPlant ? static_cast<PlantID>(mBoard->mPlants.DataArrayGetID(aPlant)) : PLANTID_NULL;
	const bool aHasBrain = !aZombie && !aPlant && mApp->IsIZombieLevel() && mBoard->mChallenge->IZombieGetBrainTarget(this);
	if (!aZombie && !aPlant && !aHasBrain)
	{
		StopEating();
		return;
	}

	const bool aNewTarget = mNewspaperZombieTarget != aZombieId || mNewspaperPlantTarget != aPlantId;
	if (aNewTarget && (mNewspaperPlantTarget != PLANTID_NULL || mNewspaperZombieTarget != ZOMBIEID_NULL))
		StopEating();
	if (mIsEating && !aNewTarget)
	{
		mNewspaperBiteProgress += static_cast<float>(NewspaperBitesPerTick(*this));
		if (mNewspaperBiteProgress < 1.0f)
			return;
		mNewspaperBiteProgress -= 1.0f;
	}

	if (aZombie)
		EatZombie(aZombie);
	else if (aPlant)
		EatPlant(aPlant);
	else if (mBoard->mChallenge->IZombieEatBrain(this))
		AddNewspaperBiteStack();
	if (mIsEating)
	{
		mNewspaperPlantTarget = aPlantId;
		mNewspaperZombieTarget = aZombieId;
	}
}

void Zombie::CheckIfPreyCaught()
{
	if (mZombieType == ZombieType::ZOMBIE_BUNGEE ||
		mZombieType == ZombieType::ZOMBIE_GARGANTUAR ||
		mZombieType == ZombieType::ZOMBIE_REDEYE_GARGANTUAR ||
		mZombieType == ZombieType::ZOMBIE_ZAMBONI ||
		mZombieType == ZombieType::ZOMBIE_CATAPULT ||
		mZombieType == ZombieType::ZOMBIE_BOSS ||
		mZombiePhase == PHASE_JACK_IN_THE_BOX_POPPING ||
		IsBouncingPogo() ||
		IsBobsledTeamWithSled() ||
		mZombiePhase == ZombiePhase::PHASE_POLEVAULTER_IN_VAULT ||
		mZombiePhase == ZombiePhase::PHASE_POLEVAULTER_PRE_VAULT ||
		mZombiePhase == ZombiePhase::PHASE_NEWSPAPER_MADDENING ||
		mZombiePhase == ZombiePhase::PHASE_DIGGER_RISING ||
		mZombiePhase == ZombiePhase::PHASE_DIGGER_TUNNELING_PAUSE_WITHOUT_AXE ||
		mZombiePhase == ZombiePhase::PHASE_DIGGER_RISE_WITHOUT_AXE ||
		mZombiePhase == ZombiePhase::PHASE_DIGGER_STUNNED ||
		mZombiePhase == ZombiePhase::PHASE_RISING_FROM_GRAVE ||
		mZombiePhase == ZombiePhase::PHASE_IMP_GETTING_THROWN ||
		mZombiePhase == ZombiePhase::PHASE_IMP_LANDING ||
		mZombiePhase == ZombiePhase::PHASE_DANCER_RISING ||
		mZombiePhase == ZombiePhase::PHASE_DANCER_SNAPPING_FINGERS ||
		mZombiePhase == ZombiePhase::PHASE_DANCER_SNAPPING_FINGERS_WITH_LIGHT ||
		mZombiePhase == ZombiePhase::PHASE_DANCER_SNAPPING_FINGERS_HOLD ||
		(!mBoard->mHasWaterwayMap && (mZombiePhase == PHASE_DOLPHIN_WALKING ||
			mZombiePhase == PHASE_DOLPHIN_WALKING_WITHOUT_DOLPHIN || mZombiePhase == PHASE_SNORKEL_WALKING)) ||
		mZombiePhase == ZombiePhase::PHASE_DOLPHIN_INTO_POOL ||
		mZombiePhase == ZombiePhase::PHASE_DOLPHIN_RIDING ||
		mZombiePhase == ZombiePhase::PHASE_DOLPHIN_IN_JUMP ||
		mZombiePhase == ZombiePhase::PHASE_SNORKEL_INTO_POOL ||
		mZombiePhase == PHASE_DOLPHIN_TURNING ||
		mZombiePhase == ZombiePhase::PHASE_LADDER_PLACING ||
		mZombieHeight == ZombieHeight::HEIGHT_GETTING_BUNGEE_DROPPED ||
		mZombieHeight == ZombieHeight::HEIGHT_UP_LADDER ||
		mZombieHeight == ZombieHeight::HEIGHT_IN_TO_POOL ||
		mZombieHeight == ZombieHeight::HEIGHT_OUT_OF_POOL ||
		IsTangleKelpTarget() ||
		(mZombieType == ZOMBIE_TOMB_RAISER && TombRaiserSideTable::IsCasting(*this)) ||
		mZombieHeight == ZombieHeight::HEIGHT_FALLING ||
		!mHasHead ||
		mZombiePhase == PHASE_BALLOON_POPPING || mBlowingAway)
		return;

	if (mZombiePhase == PHASE_NEWSPAPER_MAD)
	{
		CheckNewspaperBite();
		return;
	}

	int aTicksBetweenEats = TICKS_BETWEEN_EATS;
	if (mChilledCounter > 0)
	{
		aTicksBetweenEats = HasEnemyHex(EnemyHex::UnyieldingMarch) ? aTicksBetweenEats * 4 / 3 : aTicksBetweenEats * 2;
	}
	const int aRageRate = mIsEnraged ? FAST_EAT_RATE_NUMERATOR : FAST_EAT_RATE_DENOMINATOR;
	const bool aFastMutator = mBoard && mBoard->HasRandomProjectilesMutator();
	const double aBiteSpeedBonus = GiantTossImpSpeedBonus() + RelayWaveSpeedBonus() + (EnemyHexFrenzy() ? 0.35 : 0.0);
	if (mIsEnraged || aFastMutator || aBiteSpeedBonus > 0.0)
	{
		const int aMutatorRate = aFastMutator ? FAST_EAT_RATE_NUMERATOR : FAST_EAT_RATE_DENOMINATOR;
		const int aBase = FAST_EAT_RATE_DENOMINATOR * FAST_EAT_RATE_DENOMINATOR * 100;
		const int aDenom = aTicksBetweenEats * aBase;
		const int aRate = std::min(aBase * 3, AttributeResolution::ResolveAdditiveValue(aRageRate * aMutatorRate * 100, 0.0, aBiteSpeedBonus));
		if ((int64_t{mZombieAge} * aRate) / aDenom == ((int64_t{mZombieAge} - 1) * aRate) / aDenom)
		{
			return;
		}
	}
	else if (mZombieAge % aTicksBetweenEats != 0)
	{
		return;
	}

	Zombie* aZombie = mZombiePhase == PHASE_BALLOON_FLYING ? nullptr : FindZombieTarget();
	if (aZombie)
	{
		EatZombie(aZombie);
		return;
	}

	if (!mMindControlled && !(mZombieType == ZOMBIE_EXPLORER && mExplorer.lit))
	{
		Plant* aPlant = FindPlantTarget(ZombieAttackType::ATTACKTYPE_CHEW);
		if (aPlant)
		{
			EatPlant(aPlant);
			return;
		}
	}

	if (mZombiePhase != PHASE_BALLOON_FLYING && mApp->IsIZombieLevel() && mBoard->mChallenge->IZombieEatBrain(this))
	{
		return;
	}

	if (mIsEating)
	{
		StopEating();
	}
}

void Zombie::PoolSplash(bool theInToPoolSound)
{
	float aOffsetX = 23.0f;
	float aOffsetY = 78.0f;
	if (mZombiePhase == ZombiePhase::PHASE_SNORKEL_WALKING_IN_POOL)
	{
		aOffsetX -= 37.0f;
		aOffsetY -= -8.0f;
	}

	if (auto* splash = mApp->AddReanimation(mX + aOffsetX, mY + aOffsetY, mRenderOrder + 1, ReanimationType::REANIM_SPLASH))
		splash->OverrideScale(0.8f, 0.8f);
	mApp->AddPvzpParticle(mX + aOffsetX + 37.0f, mY + aOffsetY + 42.0f, mRenderOrder + 1, ParticleEffect::PARTICLE_PLANTING_POOL);

	if (theInToPoolSound)
	{
		mApp->PlayFoley(FoleyType::FOLEY_ZOMBIESPLASH);
	}
	else
	{
		mApp->PlayFoley(FoleyType::FOLEY_PLANT_WATER);
	}
}

void Zombie::CheckForPool()
{
	if (mBoard->mHasWaterwayMap && IsOnBoard())
	{
		if (IsFlying() || IsDeadOrDying() || IsTangleKelpTarget() ||
			mZombiePhase == PHASE_DOLPHIN_TURNING || mZombiePhase == PHASE_DOLPHIN_INTO_POOL ||
			mZombiePhase == PHASE_DOLPHIN_IN_JUMP || mZombiePhase == PHASE_SNORKEL_INTO_POOL)
			return;
		const bool aPool = mBoard->IsPoolSquare(WaterwayColumn(), mRow);
		if (aPool && (mZombieType == ZOMBIE_ZAMBONI ||
			(mZombieType == ZOMBIE_DIGGER && IsWalkingBackwards()) ||
			(mZombieType == ZOMBIE_POLEVAULTER && mZombiePhase != PHASE_POLEVAULTER_IN_VAULT && mZombieHeight != HEIGHT_FALLING)))
		{
			mX = static_cast<int>(mPosX);
			PoolSplash(true);
			if (mZombieType == ZOMBIE_ZAMBONI)
				mApp->AddPvzpParticle(mPosX + 80.0f, mPosY + 60.0f, mRenderOrder + 1, PARTICLE_ZAMBONI_EXPLOSION);
			DieWithLoot();
			return;
		}
		if (aPool != mInPool && ZombieTypeCanGoInPool(mZombieType))
		{
			StopEating();
			SetWaterwayPool(aPool, true);
			if (aPool && mZombieType == ZOMBIE_SNORKEL)
			{
				mZombiePhase = PHASE_SNORKEL_INTO_POOL;
				PlayZombieReanim("anim_jumpinpool", REANIM_PLAY_ONCE_AND_HOLD, 20, 16.0f);
			}
		}
		return;
	}
	if (!Zombie::ZombieTypeCanGoInPool(mZombieType) || IsFlying())
	{
		return;
	}
	if (mZombieType == ZombieType::ZOMBIE_DOLPHIN_RIDER || mZombieType == ZombieType::ZOMBIE_SNORKEL)
	{
		return;
	}
	if (mZombieHeight == ZombieHeight::HEIGHT_IN_TO_POOL || mZombieHeight == ZombieHeight::HEIGHT_OUT_OF_POOL)
	{
		return;
	}

	bool aIsPoolSquare =
		mBoard->IsPoolSquare(mBoard->PixelToGridX(mX + 75, mY), mRow) &&
		mBoard->IsPoolSquare(mBoard->PixelToGridX(mX + 45, mY), mRow) &&
		mX < 680;

	if (!mInPool && aIsPoolSquare)
	{
		if (mBoard->mIceTrapCounter > 0)
			ApplyChillForTicks(std::min(mBoard->mIceTrapCounter, ZombieElementComponent::IceDuration));
		mZombieHeight = ZombieHeight::HEIGHT_IN_TO_POOL;
		mInPool = true;
		PoolSplash(true);
	}
	else if (mInPool && !aIsPoolSquare)
	{
		mZombieHeight = ZombieHeight::HEIGHT_OUT_OF_POOL;
		StartWalkAnim(0);
		PoolSplash(false);
	}
}

bool Zombie::IsOnHighGround()
{
	return IsOnBoard() && mBoard->mGridSquareType[mBoard->PixelToGridXKeepOnBoard(mX + 75, mY)][mRow] == GridSquareType::GRIDSQUARE_HIGH_GROUND;
}

void Zombie::CheckForHighGround()
{
	if (mZombieHeight != ZombieHeight::HEIGHT_ZOMBIE_NORMAL || mZombieType == ZombieType::ZOMBIE_BUNGEE)
		return;

	bool aIsHighGround = IsOnHighGround();
	if (!mOnHighGround && aIsHighGround)
	{
		mZombieHeight = ZombieHeight::HEIGHT_UP_TO_HIGH_GROUND;
		mOnHighGround = true;
	}
	else if (mOnHighGround && !aIsHighGround)
	{
		mZombieHeight = ZombieHeight::HEIGHT_DOWN_OFF_HIGH_GROUND;
	}
}

void Zombie::StartMindControlled()
{
	mApp->PlaySample(SOUND_MINDCONTROLLED);
	const bool aWasCharmed = mMindControlled;
	EgyptSandstormSystem::Remove(*this);
	if (!aWasCharmed)
		SettleCharmedYeti(*this);
	ZombieCcImmunitySideTable::Erase(*this);
	mMindControlled = true;
	if (!aWasCharmed && mBoard && mApp && mApp->IsRelayScoreMode() && !mNoSunDrop)
	{
		mBoard->CreditScoreModeZombieKill(this, true);
		mNoSunDrop = true;
	}
	if (mZombieType == ZOMBIE_EXPLORER) mExplorer.stopTicks = 0;
	if (mZombieType == ZOMBIE_TOMB_RAISER && TombRaiserSideTable::IsCasting(*this))
	{
		TombRaiserSideTable::CancelCast(*this);
		StartWalkAnim(10);
	}
	mCharmOwnerSeat = (mBoard && mApp && mApp->IsRelayRoomMatch())
		? (mApp->mPlantCombatOwner > 0 ? mApp->mPlantCombatOwner : mBoard->LocalPlantOwnerId()) : -1;
	mLastPortalX = -1;
	mRelayPortalVisits = 0;

	if (mZombieType == ZombieType::ZOMBIE_DANCER)
	{
		for (int i = 0; i < NUM_BACKUP_DANCERS; i++)
		{
			mFollowerZombieID[i] = ZombieID::ZOMBIEID_NULL;
		}
	}
	else if (mZombieType == ZombieType::ZOMBIE_BACKUP_DANCER)
	{
		Zombie* aLeader = mBoard->ZombieTryToGet(mRelatedZombieID);
		if (aLeader)
		{
			ZombieID aId = mBoard->ZombieGetID(this);
			for (int i = 0; i < NUM_BACKUP_DANCERS; i++)
			{
				if (aLeader->mFollowerZombieID[i] == aId)
				{
					aLeader->mFollowerZombieID[i] = ZombieID::ZOMBIEID_NULL;
					break;
				}
			}
		}

		mRelatedZombieID = ZombieID::ZOMBIEID_NULL;
	}
	else
	{
		Zombie* aZombie = mBoard->ZombieTryToGet(mRelatedZombieID);
		if (aZombie)
		{
			aZombie->mRelatedZombieID = ZombieID::ZOMBIEID_NULL;
			mRelatedZombieID = ZombieID::ZOMBIEID_NULL;
		}
	}
}

int Zombie::ResolveNewspaperBiteDamage(double theBonus)
{
	const double aStackBonus = static_cast<double>(mNewspaperBiteStacks) *
		(ActiveGameConfig::Int("zombie_mechanics.newspaper_bite_damage_per_stack_percent", 5, 0, 100) / 100.0);
	const double aRazorBonus = (PersonalCorruptionActive() ? static_cast<double>(mPersonalCorruption.biteBonusPct) / 100.0 : 0.0);
	const double aDamage = AttributeResolution::ResolveAdditiveValueDouble(
		DAMAGE_PER_EAT, 0.0, theBonus + aStackBonus + aRazorBonus);
	return static_cast<int>(std::clamp(aDamage, 1.0, static_cast<double>(std::numeric_limits<int>::max())));
}

void Zombie::AddNewspaperBiteStack()
{
	if (mZombiePhase == PHASE_NEWSPAPER_MAD && mNewspaperBiteStacks < std::numeric_limits<int>::max())
	{
		++mNewspaperBiteStacks;
		UpdateAnimSpeed();
	}
}

void Zombie::EatPlant(Plant* thePlant)
{
	if (IsJackReservedBySolarSage(*this)) return;
	if (thePlant && (thePlant->TriggerSolarSage(this) || thePlant->BonkActive() || (thePlant->mSeedType == SEED_ICEBERG_LETTUCE && thePlant->TriggerIceberg(this))))
	{
		StopEating();
		return;
	}
	if (mZombiePhase == ZombiePhase::PHASE_DANCER_DANCING_IN)
	{
		mPhaseCounter = 1;
		return;
	}

	if (mYuckyFace)
		return;

	if (mZombiePhase != PHASE_BALLOON_FLYING && mZombieType != ZombieType::ZOMBIE_DIGGER &&
		mBoard->GetLadderAt(thePlant->mPlantCol, thePlant->mRow))
	{
		StopEating();

		if (mZombieHeight == ZombieHeight::HEIGHT_ZOMBIE_NORMAL && mUseLadderCol != thePlant->mPlantCol)
		{
			mZombieHeight = ZombieHeight::HEIGHT_UP_LADDER;
			mUseLadderCol = thePlant->mPlantCol;
		}

		return;
	}

	if (mZombiePhase == PHASE_JACK_IN_THE_BOX_RUNNING && mJackRushing && !IsEmptyJackBasePlant(*mBoard, thePlant))
	{
		BeginJackCountdown();
		return;
	}

	StartEating();
	if (thePlant->mSeedType == SeedType::SEED_JALAPENO ||
		thePlant->mSeedType == SeedType::SEED_CHERRYBOMB ||
		thePlant->mSeedType == SeedType::SEED_DOOMSHROOM ||
		thePlant->mSeedType == SeedType::SEED_ICESHROOM ||
		thePlant->mSeedType == SeedType::SEED_HYPNOSHROOM ||
		thePlant->mState == PlantState::STATE_FLOWERPOT_INVULNERABLE ||
		thePlant->mState == PlantState::STATE_LILYPAD_INVULNERABLE ||
		thePlant->mState == PlantState::STATE_SQUASH_LOOK ||
		thePlant->mState == PlantState::STATE_SQUASH_PRE_LAUNCH)
	{
		if (!thePlant->mIsAsleep)
		{
			return;
		}
	}
	if (thePlant->mSeedType == SeedType::SEED_POTATOMINE && thePlant->mState != PlantState::STATE_NOTREADY)
	{
		return;
	}

	bool triggered = false;
	if (thePlant->mSeedType == SeedType::SEED_BLOVER)
	{
		triggered = true;
	}
	if (thePlant->mSeedType == SeedType::SEED_ICESHROOM  && !thePlant->mIsAsleep)
	{
		triggered = true;
	}
	if (triggered)
	{
		thePlant->DoSpecial();
		return;
	}

	const bool aNewspaperBite = mZombiePhase == PHASE_NEWSPAPER_MAD;
	if (!aNewspaperBite && mChilledCounter > 0 && !(mBoard && mBoard->HasRandomProjectilesMutator()) &&
		mZombieAge % 2 == 1 && GiantTossImpSpeedBonus() == 0.0)
		return;

	const double aBiteBonus = (PersonalCorruptionActive() ? static_cast<double>(mPersonalCorruption.biteBonusPct) / 100.0 : 0.0);
	const int aBiteDamage = aNewspaperBite ? ResolveNewspaperBiteDamage() :
		aBiteBonus > 0.0 ? AttributeResolution::ResolveAdditiveValue(DAMAGE_PER_EAT, 0.0, aBiteBonus) : DAMAGE_PER_EAT;
	if (mApp->IsIZombieLevel() && thePlant->mSeedType == SeedType::SEED_SUNFLOWER)
	{
		const int aSunflowerBiteDamage = aNewspaperBite ? aBiteDamage : DAMAGE_PER_EAT;
		int aStageBeforeChew = thePlant->mPlantHealth / 40;
		int aStageAfterChew = (thePlant->mPlantHealth - aSunflowerBiteDamage) / 40;
		if (aStageAfterChew < aStageBeforeChew || thePlant->mPlantHealth - aSunflowerBiteDamage <= 0)
		{
			mBoard->AddCoin(thePlant->mX, thePlant->mY, CoinType::COIN_SUN, CoinMotion::COIN_MOTION_FROM_PLANT);
		}
	}

	if (thePlant->mSeedType == SeedType::SEED_TORCHWOOD &&
		thePlant->ActiveStarEffects().torchwoodBiteDamage > 0)
	{
		const auto anId = static_cast<PlantID>(mBoard->mPlants.DataArrayGetID(thePlant));
		if (mTorchwoodBiteTarget != anId)
		{
			mTorchwoodBiteTarget = anId;
			mTorchwoodBiteTicks = 0;
		}
	}
	thePlant->TakeDamage(aBiteDamage, this, true);
	if (aNewspaperBite)
		AddNewspaperBiteStack();
	thePlant->mRecentlyEatenCountdown = 50;
	if (mApp->IsIZombieLevel() && mJustGotShotCounter < -500 && (!aNewspaperBite || thePlant->mPlantHealth > 0))
	{
		if (thePlant->mSeedType == SeedType::SEED_WALLNUT || thePlant->mSeedType == SeedType::SEED_TALLNUT || thePlant->mSeedType == SeedType::SEED_PUMPKINSHELL)
		{
			thePlant->TakeDamage(aBiteDamage, this, true);
		}
	}

	if (thePlant->mPlantHealth <= 0)
	{
		mApp->PlaySample(SOUND_GULP);

		mBoard->mPlantsEaten++;
		thePlant->Die();
		mBoard->mChallenge->ZombieAtePlant(thePlant);
		if (aNewspaperBite)
			StopEating();

		if (mBoard->mLevel >= 2 && mBoard->mLevel <= 4 && mApp->IsFirstTimeAdventureMode())
		{
			if (thePlant->mPlantCol > 4 && mBoard->mPlants.mSize < 15 && thePlant->mSeedType == SeedType::SEED_PEASHOOTER)
			{
				mBoard->DisplayAdvice("[ADVICE_PEASHOOTER_DIED]", MessageStyle::MESSAGE_STYLE_HINT_TALL_FAST, AdviceType::ADVICE_PEASHOOTER_DIED);
			}
		}
	}
}

SeedType Zombie::RelayHypnotizedAttackSource() const
{
	return mMindControlled && mApp->IsRelayRoomMatch() ? SEED_HYPNOSHROOM : SEED_NONE;
}

void Zombie::EatZombie(Zombie* theZombie)
{
	if (IsJackReservedBySolarSage(*this)) return;
	if (mZombiePhase == PHASE_JACK_IN_THE_BOX_RUNNING && mJackRushing)
	{
		BeginJackCountdown();
		return;
	}
	// Fervent hypnosis bite bonus lives in the attacker's additive pool.
	const bool aNewspaperBite = mZombiePhase == PHASE_NEWSPAPER_MAD;
	const double aHypnoBonus = mHypnoDamagePercent / 100.0;
	const double aBiteBonus = (PersonalCorruptionActive() ? static_cast<double>(mPersonalCorruption.biteBonusPct) / 100.0 : 0.0);
	const int aBiteDamage = aNewspaperBite ? ResolveNewspaperBiteDamage(aHypnoBonus) :
		AttributeResolution::ResolveAdditiveValue(DAMAGE_PER_EAT, 0.0, aHypnoBonus + aBiteBonus);
	const int fire = mZombieType == ZOMBIE_EXPLORER ? mExplorer.BiteFirePercent(mMindControlled) : 0;
	const int before = theZombie->mBodyHealth + theZombie->mHelmHealth + theZombie->mExtraHelmHealth;
	theZombie->TakeDamage(aBiteDamage, 9U,
		RelayHypnotizedAttackSource(), DamageTag::Normal, mCharmOwnerSeat);
	if (fire && !theZombie->IsDeadOrDying() && theZombie->mBodyHealth > 0 &&
		theZombie->mBodyHealth + theZombie->mHelmHealth + theZombie->mExtraHelmHealth < before)
		theZombie->AddElement(ElementType::Fire, fire, RelayHypnotizedAttackSource(), mCharmOwnerSeat);
	if (theZombie->mBodyHealth <= 0 || theZombie->IsDeadOrDying())
		theZombie->mLastZombieAttackerID = mBoard->ZombieGetID(this);
	StartEating();
	if (aNewspaperBite)
	{
		if (theZombie->mBodyHealth <= 0 || theZombie->IsDeadOrDying())
			StopEating();
		else
			AddNewspaperBiteStack();
	}
	if (theZombie->mBodyHealth <= 0)
	{
		mApp->PlaySample(SOUND_GULP);
	}
}

bool Zombie::TrySpawnLevelAward()
{
	if (mApp->mRelay || mApp->IsRelayRoomMatch() || mApp->mAugmentTestActive || mApp->IsAugmentTestLootBlocked())
		return false;

	if (!IsOnBoard() || mBoard->HasLevelAwardDropped() || mBoard->mLevelComplete || mDroppedLoot)
	{
		return false;
	}

	if (mApp->IsFinalBossLevel())
	{
		if (mZombieType != ZombieType::ZOMBIE_BOSS)
		{
			return false;
		}
	}
	else if (mApp->IsScaryPotterLevel())
	{
		if (!mBoard->mChallenge->ScaryPotterIsCompleted())
		{
			return false;
		}
	}
	else if (mApp->IsContinuousChallenge() || mBoard->mCurrentWave < mBoard->mNumWaves || mBoard->AreEnemyZombiesOnScreen())
	{
		return false;
	}

	if (mApp->IsWhackAZombieLevel() && mBoard->mZombieCountDown > 0)
	{
		return false;
	}

	mBoard->mLevelAwardSpawned = true;
	mApp->mBoardResult = BoardResult::BOARDRESULT_WON;

	Rect aZombieRect = GetZombieRect();
	int aCenterX = aZombieRect.mX + aZombieRect.mWidth / 2;
	int aCenterY = aZombieRect.mY + aZombieRect.mHeight / 2;

	if (!mBoard->IsSurvivalStageWithRepick())
	{
		mBoard->RemoveAllZombies();
	}

	CoinType aCoinType;
	if (mApp->IsScaryPotterLevel() && !mBoard->IsFinalScaryPotterStage())
	{
		aCoinType = CoinType::COIN_NONE;
		mBoard->mChallenge->PuzzlePhaseComplete(mBoard->PixelToGridXKeepOnBoard(mPosX + 75, mPosY), mRow);
	}
	else if (mApp->IsAdventureMode() && mBoard->mLevel <= 50)
	{
		if (mBoard->mLevel == 9 || mBoard->mLevel == 19 || mBoard->mLevel == 29 || mBoard->mLevel == 39 || mBoard->mLevel == 49)
		{
			aCoinType = CoinType::COIN_NOTE;
		}
		else if (mBoard->mLevel == 50)
		{
			aCoinType = mApp->HasFinishedAdventure() ? CoinType::COIN_AWARD_MONEY_BAG : CoinType::COIN_AWARD_SILVER_SUNFLOWER;
		}
		else if (mApp->HasFinishedAdventure())
		{
			aCoinType = CoinType::COIN_AWARD_MONEY_BAG;
		}
		else if (mBoard->mLevel == 4)
		{
			aCoinType = CoinType::COIN_SHOVEL;
		}
		else if (mBoard->mLevel == 14)
		{
			aCoinType = CoinType::COIN_ALMANAC;
		}
		else if (mBoard->mLevel == 24)
		{
			aCoinType = CoinType::COIN_CARKEYS;
		}
		else if (mBoard->mLevel == 34)
		{
			aCoinType = CoinType::COIN_TACO;
		}
		else if (mBoard->mLevel == 44)
		{
			aCoinType = CoinType::COIN_WATERING_CAN;
		}
		else
		{
			aCoinType = CoinType::COIN_FINAL_SEED_PACKET;
		}
	}
	else if (mBoard->IsSurvivalStageWithRepick())
	{
		aCoinType = CoinType::COIN_NONE;
		mBoard->FadeOutLevel();
	}
	else if (mBoard->IsLastStandStageWithRepick())
	{
		aCoinType = CoinType::COIN_NONE;

		mBoard->FadeOutLevel();
		mApp->PlayFoley(FoleyType::FOLEY_SPAWN_SUN);
		for (int i = 0; i < 10; i++)
		{
			mBoard->AddCoin(aCenterX + i * 5, aCenterY, CoinType::COIN_SUN, CoinMotion::COIN_MOTION_COIN);
		}
	}
	else if (!mApp->IsAdventureMode())
	{
		if (mApp->HasBeatenChallenge(mApp->mGameMode))
		{
			aCoinType = CoinType::COIN_AWARD_MONEY_BAG;
		}
		else if (!mApp->IsCustomMinigame() && mApp->TrophiesNeedForGoldSunflower() == 1)
		{
			aCoinType = CoinType::COIN_AWARD_GOLD_SUNFLOWER;
		}
		else
		{
			aCoinType = CoinType::COIN_TROPHY;
		}
	}
	else
	{
		aCoinType = CoinType::COIN_AWARD_MONEY_BAG;
	}

	CoinMotion aCoinMotion = CoinMotion::COIN_MOTION_COIN;
	if (mZombieType == ZombieType::ZOMBIE_BOSS)
	{
		aCoinMotion = CoinMotion::COIN_MOTION_FROM_BOSS;
	}

	if (aCoinType != CoinType::COIN_NONE)
	{
		mApp->PlayFoley(FoleyType::FOLEY_SPAWN_SUN);
		mBoard->AddCoin(aCenterX, aCenterY, aCoinType, aCoinMotion);
	}

	mDroppedLoot = true;
	return true;
}

void Zombie::DropLoot()
{
	if (!IsOnBoard())
		return;
	if (mZombieType == ZombieType::ZOMBIE_PUPPETEER || mZombieType == ZombieType::ZOMBIE_PUPPET)
	{
		mDroppedLoot = true;
		return;
	}
	// Hex test boards (sandbox and LAN "Hex Test") never create coins, presents or chocolate.
	if (mApp->IsAugmentTestLootBlocked())
	{
		if (mZombieType == ZombieType::ZOMBIE_YETI)
			mBoard->mKilledYeti = true;
		mDroppedLoot = true;
		return;
	}

	AlmanacPlayerDefeatedZombie(mZombieType);
	if (mZombieType == ZombieType::ZOMBIE_YETI)
	{
		mBoard->mKilledYeti = true;
	}

	TrySpawnLevelAward();
	if (mDroppedLoot || mBoard->HasLevelAwardDropped() || (!mApp->IsRelayRoomMatch() && !mBoard->CanDropLoot()))
		return;

	mDroppedLoot = true;
	int aZombieValue = (mZombieType == ZOMBIE_EXPLORER || mZombieType == ZOMBIE_TOMB_RAISER) ?
		GetUnitPointCost(mZombieType, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE) :
		GetZombieDefinition(mZombieType).mZombieValue;
	if (mApp->IsLittleTroubleLevel() && Rand(4) != 0)
	{
		return;
	}
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZOMBIQUARIUM || mApp->IsIZombieLevel())
	{
		return;
	}

	Rect aZombieRect = GetZombieRect();
	int aCenterX = aZombieRect.mX + aZombieRect.mWidth / 2;
	int aCenterY = aZombieRect.mY + aZombieRect.mHeight / 4;
	if (mZombieType == ZombieType::ZOMBIE_YETI)
	{
		mApp->PlayFoley(FoleyType::FOLEY_SPAWN_SUN);
		mBoard->AddCoin(aCenterX - 20, aCenterY, CoinType::COIN_DIAMOND, CoinMotion::COIN_MOTION_COIN);
		mBoard->AddCoin(aCenterX - 30, aCenterY, CoinType::COIN_DIAMOND, CoinMotion::COIN_MOTION_COIN);
		mBoard->AddCoin(aCenterX - 40, aCenterY, CoinType::COIN_DIAMOND, CoinMotion::COIN_MOTION_COIN);
		mBoard->AddCoin(aCenterX - 50, aCenterY, CoinType::COIN_DIAMOND, CoinMotion::COIN_MOTION_COIN);
	}
	else
	{
		mBoard->DropLootPiece(aCenterX, aCenterY, aZombieValue);
		// Score mode: high value units add bonus gold or diamonds (0-value helpers excluded).
		if (mBoard->IsRelayScoreMode() && mZombieType != ZombieType::ZOMBIE_BACKUP_DANCER && mZombieType != ZombieType::ZOMBIE_IMP)
			mBoard->DropScoreModeBonusLoot(aCenterX, aCenterY, ScoreModeValueBp() / std::max(1, ScoreModeRules::BpPerValue()));
	}
}

void Zombie::DieWithLoot()
{
	EgyptSandstormSystem::Remove(*this);
	if (const auto* st = PuppeteerSideTable::TryGet(*this); st && st->boss == 1 && mBoard && st->pullCount > 0)
		CancelPrototypePulls();
	if (!mDead) AwardBonkEnergy();
	if (IsVaseDropTarget())
		return;
	TryDropGroundArmorOnDeath();
	DieNoLoot();
	DropLoot();
}

void Zombie::BobsledDie()
{
	if (!IsBobsledTeamWithSled() || !IsOnBoard())
		return;

	Zombie* aLeaderZombie;
	if (mRelatedZombieID == ZombieID::ZOMBIEID_NULL)
	{
		aLeaderZombie = this;
	}
	else
	{
		aLeaderZombie = mBoard->ZombieGet(mRelatedZombieID);
	}

	if (!aLeaderZombie->mDead)
	{
		if (mBoard && mBoard->IsRelayScoreMode() && !mBoard->mScoreEndlessSweepDone)
			mBoard->ReportRelayKill(aLeaderZombie);
		aLeaderZombie->DieNoLoot();
	}
	for (int i = 0; i < NUM_BOBSLED_FOLLOWERS; i++)
	{
		Zombie* aZombie = mBoard->ZombieGet(aLeaderZombie->mFollowerZombieID[i]);
		if (!aZombie->mDead)
		{
			if (mBoard && mBoard->IsRelayScoreMode() && !mBoard->mScoreEndlessSweepDone)
				mBoard->ReportRelayKill(aZombie);
			aZombie->DieNoLoot();
		}
	}
}

Zombie::CharredVisual Zombie::ResolveCharredVisual(ZombieType theType, bool theWalkingBackwards)
{
	CharredVisual aVis;
	if (theType == ZombieType::ZOMBIE_BALLOON)
	{
		aVis.offsetY += 31.0f;
	}
	else if (theType == ZombieType::ZOMBIE_IMP)
	{
		aVis.offsetX -= 6.0f;
		aVis.reanimType = ReanimationType::REANIM_ZOMBIE_CHARRED_IMP;
	}
	else if (theType == ZombieType::ZOMBIE_DIGGER)
	{
		if (theWalkingBackwards)
		{
			aVis.offsetX += 14.0f;
		}
		aVis.reanimType = ReanimationType::REANIM_ZOMBIE_CHARRED_DIGGER;
	}
	else if (theType == ZombieType::ZOMBIE_ZAMBONI)
	{
		aVis.reanimType = ReanimationType::REANIM_ZOMBIE_CHARRED_ZAMBONI;
		aVis.offsetX += 61.0f;
		aVis.offsetY -= 16.0f;
	}
	else if (theType == ZombieType::ZOMBIE_CATAPULT)
	{
		aVis.reanimType = ReanimationType::REANIM_ZOMBIE_CHARRED_CATAPULT;
		aVis.offsetX -= 36.0f;
		aVis.offsetY -= 20.0f;
	}
	else if (theType == ZombieType::ZOMBIE_GARGANTUAR || theType == ZombieType::ZOMBIE_REDEYE_GARGANTUAR)
	{
		aVis.reanimType = ReanimationType::REANIM_ZOMBIE_CHARRED_GARGANTUAR;
		aVis.offsetX -= 15.0f;
		aVis.offsetY -= 10.0f;
	}
	return aVis;
}

Reanimation* Zombie::PlayCharredAnimation()
{
	const CharredVisual aVis = ResolveCharredVisual(mZombieType, IsWalkingBackwards());
	const ReanimationType aReanimType = aVis.reanimType;
	const float aCharredPosX = mPosX + aVis.offsetX;
	const float aCharredPosY = mPosY + aVis.offsetY;

	if (Reanimation* aCharredReanim = mApp->AddReanimation(aCharredPosX, aCharredPosY, mRenderOrder, aReanimType))
	{
		// Extra team visuals must not advance the gameplay random stream.
		if (mZombieType != ZOMBIE_BOBSLED || !IsBobsledTeamWithSled())
			aCharredReanim->mAnimRate *= RandRangeFloat(0.9f, 1.1f);
		if (mZombiePhase == ZombiePhase::PHASE_DIGGER_WALKING_WITHOUT_AXE)
		{
			aCharredReanim->SetFramesForLayer("anim_crumble_noaxe");
		}
		else if (mZombieType == ZombieType::ZOMBIE_DIGGER)
		{
			aCharredReanim->SetFramesForLayer("anim_crumble");
		}
		else if ((mZombieType == ZombieType::ZOMBIE_GARGANTUAR || mZombieType == ZombieType::ZOMBIE_REDEYE_GARGANTUAR) && !mHasObject)
		{
			aCharredReanim->SetImageOverride("impblink", IMAGE_BLANK);
			aCharredReanim->SetImageOverride("imphead", IMAGE_BLANK);
		}

		float aCharredScale = mScaleZombie;
		if (mZombieType == ZombieType::ZOMBIE_DANCER || mZombieType == ZombieType::ZOMBIE_BACKUP_DANCER)
		{
			aCharredScale = 1.0f;
		}

		if (aCharredScale != 1.0f)
		{
			aCharredReanim->mOverlayMatrix.m00 = aCharredScale;
			aCharredReanim->mOverlayMatrix.m11 = aCharredScale;
			aCharredReanim->mOverlayMatrix.m02 += 20.0f - aCharredScale * 20.0f;
			aCharredReanim->mOverlayMatrix.m12 += 120.0f - aCharredScale * 120.0f;
			aCharredReanim->OverrideScale(aCharredScale, aCharredScale);
		}

		if (IsWalkingBackwards())
		{
			aCharredReanim->OverrideScale(-aCharredScale, aCharredScale);
			aCharredReanim->mOverlayMatrix.m02 += 60.0f * aCharredScale;
		}
		return aCharredReanim;
	}
	return nullptr;
}

void Zombie::BobsledBurn(SeedType theSource)
{
	if (!IsBobsledTeamWithSled())
		return;

	Zombie* aLeaderZombie;
	if (mRelatedZombieID == ZombieID::ZOMBIEID_NULL)
	{
		aLeaderZombie = this;
	}
	else
	{
		aLeaderZombie = mBoard->ZombieTryToGet(mRelatedZombieID);
		if (!aLeaderZombie)
			return;
	}

	aLeaderZombie->ApplyBurn(1800, theSource);
	for (int i = 0; i < NUM_BOBSLED_FOLLOWERS; i++)
	{
		Zombie* aFollower = mBoard->ZombieTryToGet(aLeaderZombie->mFollowerZombieID[i]);
		if (!aFollower || aFollower->IsDeadOrDying())
			continue;
		if (theSource != SEED_NONE && aFollower->mHasHead)
			mBoard->ReportRelayKill(aFollower);
		// Keep the no-loot team kill. ApplyBurn would run damage and team resolution again.
		aFollower->PlayCharredAnimation();
		aFollower->DieNoLoot();
	}
}

void Zombie::BungeeDropPlant()
{
	if (!mBoard)
		return;

	if (mZombiePhase == ZombiePhase::PHASE_BUNGEE_GRABBING)
	{
		Plant* aPlant = mBoard->mPlants.DataArrayTryToGet(mTargetPlantID);
		if (aPlant)
		{
			if (aPlant->mOnBungeeState == PlantOnBungeeState::GETTING_GRABBED_BY_BUNGEE)
			{
				aPlant->mOnBungeeState = PlantOnBungeeState::NOT_ON_BUNGEE;
			}
			else if (aPlant->mOnBungeeState == PlantOnBungeeState::RISING_WITH_BUNGEE)
			{
				aPlant->Die();
			}

			mTargetPlantID = PlantID::PLANTID_NULL;
		}
	}
}

void Zombie::BungeeDie()
{
	if (!mBoard)
		return;

	if (IsPayloadBungee())
	{
		auto* aPayload = GetBungeePayload();
		mBungeePayloadID = ZOMBIEID_NULL;
		if (aPayload)
			aPayload->DieNoLoot();
		return;
	}

	BungeeDropPlant();

	Plant* aPlant = mBoard->mPlants.DataArrayTryToGet(static_cast<unsigned int>(mTargetPlantID));
	if (aPlant)
	{
		mBoard->mPlantsEaten++;
		aPlant->Die();
	}

	Zombie* aZombie = mBoard->ZombieTryToGet(mRelatedZombieID);
	if (aZombie && !aZombie->mDead)
	{
		aZombie->DieNoLoot();
	}
}

void Zombie::DieNoLoot()
{
	EgyptSandstormSystem::Remove(*this);
	ZombieCcImmunitySideTable::Erase(*this);
	TombRaiserSideTable::Erase(*this);
	if (const auto* st = PuppeteerSideTable::TryGet(*this))
	{
		if (!mDead && st->network && st->boss == 1 && mBodyHealth <= 0 && mApp->mRelay)
			mApp->mRelay->ReportPuppeteerDeath(*this);
		if (st->boss == 1 && mBoard && st->pullCount > 0)
			CancelPrototypePulls();
		PuppeteerSideTable::Erase(*this);
	}
	if (RelaySyncV2::IsSyncV2CaptureActive() && mBoard && !mDead)
	{
		const uint8_t deathMode = mElectricCharred ? 2 : (mMoweredReanimID != REANIMATIONID_NULL ? 3 : (mZombiePhase == PHASE_ZOMBIE_BURNED ? 1 : 0));
		RelaySyncV2::TapZombieRemoved(*mBoard, static_cast<uint32_t>(mBoard->mZombies.DataArrayGetID(this)), deathMode);
	}
	EnemyHexDeathBurst();
	SpreadPoisonOnDeath();
	ClearDeathStatus();
	StopZombieSound();
	AttachmentDie(mAttachmentID);
	mApp->RemoveReanimation(mBodyReanimID);
	mApp->RemoveReanimation(mMoweredReanimID);
	mApp->RemoveReanimation(mSpecialHeadReanimID);
	mApp->RemoveReanimation(mZombatarHeadReanimID);

	mDead = true;
	TrySpawnLevelAward();
	if (mZombieType == ZombieType::ZOMBIE_BOBSLED)
	{
		BobsledDie();
	}
	if (mZombieType == ZombieType::ZOMBIE_BUNGEE)
	{
		BungeeDie();
	}
	if (mZombieType == ZombieType::ZOMBIE_BOSS && !mBossDeathStarted)
	{
		BossDie();
	}
}

void Zombie::PlayZombieAppearSound()
{
	if (mZombieType == ZombieType::ZOMBIE_DOLPHIN_RIDER)
	{
		mApp->PlayFoley(FoleyType::FOLEY_DOLPHIN_APPEARS);
	}
	else if (mZombieType == ZombieType::ZOMBIE_BALLOON)
	{
		mApp->PlayFoley(FoleyType::FOLEY_BALLOONINFLATE);
	}
	else if (mZombieType == ZombieType::ZOMBIE_ZAMBONI)
	{
		mApp->PlayFoley(FoleyType::FOLEY_ZAMBONI);
	}
}

void Zombie::StartZombieSound()
{
	if (mPlayingSong)
		return;

	if (mZombiePhase == ZombiePhase::PHASE_JACK_IN_THE_BOX_RUNNING && mHasHead)
	{
		mApp->PlayFoley(FoleyType::FOLEY_JACKINTHEBOX);
		mPlayingSong = true;
	}
	else if (mZombiePhase == ZombiePhase::PHASE_DIGGER_TUNNELING)
	{
		mApp->PlayFoley(FoleyType::FOLEY_DIGGER);
		mPlayingSong = true;
	}
}

void Zombie::StopZombieSound()
{
	if (mZombieType == ZombieType::ZOMBIE_DANCER || mZombieType == ZombieType::ZOMBIE_BACKUP_DANCER)
	{
		bool aStopSound = true;

		if (mBoard)
		{
			for (Zombie* aZombie : mBoard->mZombies)
			{
				if (aZombie->mDead)
					continue;
				if (aZombie->mHasHead && !aZombie->IsDeadOrDying() && aZombie->IsOnBoard() &&
					(aZombie->mZombieType == ZombieType::ZOMBIE_DANCER || aZombie->mZombieType == ZombieType::ZOMBIE_BACKUP_DANCER))
				{
					aStopSound = false;
					break;
				}
			}
		}

		if (aStopSound)
		{
			mApp->mSoundSystem->StopFoley(FoleyType::FOLEY_DANCER);
		}
	}

	if (mPlayingSong)
	{
		mPlayingSong = false;

		if (mZombieType == ZombieType::ZOMBIE_JACK_IN_THE_BOX)
		{
			mApp->mSoundSystem->StopFoley(FoleyType::FOLEY_JACKINTHEBOX);
		}
		else if (mZombieType == ZombieType::ZOMBIE_DIGGER)
		{
			mApp->mSoundSystem->StopFoley(FoleyType::FOLEY_DIGGER);
		}
	}
}

void Zombie::ApplyChill(bool theIsIceTrap)
{
	ApplyChillForTicks(theIsIceTrap ? ZombieElementComponent::IceDuration : 1000);
}

void Zombie::ApplyChillForTicks(int theTicks, bool playSound)
{
	if (IsSandstormFlying()) return;
	if (!CanBeChilled() || theTicks <= 0)
		return;
	theTicks = EnemyHexControlDuration(theTicks);

	if (playSound && mChilledCounter == 0)
	{
		mApp->PlayFoley(FoleyType::FOLEY_FROZEN);
	}

	if (theTicks > mChilledCounter)
	{
		mChilledCounter = theTicks;
		UpdateAnimSpeed();
	}
}

void Zombie::DropShield(unsigned int theDamageFlags)
{
	if (mShieldType == ShieldType::SHIELDTYPE_NONE)
		return;

	//ZombieDrawPosition aDrawPos;
	//GetDrawPos(aDrawPos);
	if (mShieldType == ShieldType::SHIELDTYPE_DOOR)
	{
		DetachShield();
		if (!TestBit(theDamageFlags, static_cast<int>(DamageFlags::DAMAGE_DOESNT_LEAVE_BODY)))
		{
			float aPosX, aPosY;
			GetTrackPosition("anim_screendoor", aPosX, aPosY);
			PvzpParticleSystem* aParticle = mApp->AddPvzpParticle(aPosX, aPosY, mRenderOrder + 1, ParticleEffect::PARTICLE_ZOMBIE_DOOR);
			OverrideParticleScale(aParticle);
		}
	}
	else if (mShieldType == ShieldType::SHIELDTYPE_NEWSPAPER)
	{
		StopEating();
		if (mYuckyFace)
		{
			ShowYuckyFace(false);
			mYuckyFace = false;
			mYuckyFaceCounter = 0;
		}

		const bool aNativeNewspaper = mZombieType == ZOMBIE_NEWSPAPER;
		const bool aDropParticle = !TestBit(theDamageFlags, DAMAGE_DOESNT_LEAVE_BODY);
		float aPosX = 0.0f, aPosY = 0.0f;
		if (aDropParticle)
			GetTrackPosition(aNativeNewspaper ? "Zombie_paper_paper" : "anim_screendoor", aPosX, aPosY);
		const bool aBrokenNewspaper = aNativeNewspaper && mShieldHealth <= 0 && mHasHead && IsOnBoard();
		DetachShield();
		if (aBrokenNewspaper && !IsSandstormFlying())
		{
			if (Reanimation* aBody = mApp->ReanimationTryToGet(mBodyReanimID))
			{
				mZombiePhase = PHASE_NEWSPAPER_MADDENING;
				mPhaseCounter = NewspaperLungeTiming{}.Duration();
				aBody->PlayNewspaperLungePose();
				aBody->SetImageOverride("anim_head1", IMAGE_REANIM_ZOMBIE_PAPER_MADHEAD);
				mApp->PlayFoley(FoleyType::FOLEY_NEWSPAPER_RARRGH);
			}
		}
		if (!aNativeNewspaper && mIsEnraged)
			PickRandomSpeed();

		if (aDropParticle)
		{
			PvzpParticleSystem* aParticle = mApp->AddPvzpParticle(aPosX, aPosY, mRenderOrder + 1, ParticleEffect::PARTICLE_ZOMBIE_NEWSPAPER);
			OverrideParticleScale(aParticle);
		}

		if (!TestBit(theDamageFlags, static_cast<int>(DamageFlags::DAMAGE_DOESNT_LEAVE_BODY)) && !TestBit(theDamageFlags, static_cast<int>(DamageFlags::DAMAGE_BYPASSES_SHIELD)))
		{
			mApp->PlayFoley(FoleyType::FOLEY_NEWSPAPER_RIP);
			if (!aNativeNewspaper)
				AddAttachedReanim(-11, 0, ReanimationType::REANIM_ZOMBIE_SURPRISE);
		}
	}
	else if (mShieldType == ShieldType::SHIELDTYPE_LADDER)
	{
		DetachShield();
		if (!TestBit(theDamageFlags, static_cast<int>(DamageFlags::DAMAGE_DOESNT_LEAVE_BODY)))
		{
			float aPosX = mPosX + 31.0f;
			float aPosY = mPosY + 80.0f;
			PvzpParticleSystem* aParticle = mApp->AddPvzpParticle(aPosX, aPosY, mRenderOrder + 1, ParticleEffect::PARTICLE_ZOMBIE_LADDER);
			OverrideParticleScale(aParticle);
		}
	}

	mShieldType = ShieldType::SHIELDTYPE_NONE;
}

static int AbsorbArmorHit(Zombie& theZombie, int theDamage, unsigned int theFlags, int& theArmorHealth)
{
	double aMultiplier = 1.0;
	if (theZombie.mZombieType == ZOMBIE_FOOTBALL && !theZombie.ZombieNotWalking() &&
		!theZombie.IsDeadOrDying() && !TestBit(theFlags, DAMAGE_EXACT_ARMOR_LOSS))
	{
		aMultiplier -= ActiveGameConfig::Int("zombie_mechanics.football_moving_armor_reduction_percent", 35, 0, 99) / 100.0;
	}

	const int aScaledDamage = AttributeResolution::ApplyIndependentMultiplier(theDamage, aMultiplier);
	if (aScaledDamage <= theArmorHealth)
	{
		theArmorHealth -= aScaledDamage;
		return 0;
	}
	// Charge only the damage needed to break this layer before passing the rest through.
	const int aConsumed = AttributeResolution::ApplyIndependentMultiplier(theArmorHealth, 1.0 / aMultiplier);
	theArmorHealth = 0;
	return std::max(0, theDamage - aConsumed);
}

int Zombie::TakeShieldDamage(int theDamage, unsigned int theDamageFlags, SeedType theSource)
{
	if (!TestBit(theDamageFlags, static_cast<int>(DamageFlags::DAMAGE_DOESNT_CAUSE_FLASH)))
	{
		mShieldJustGotShotCounter = 25;
		mJustGotShotCounter = std::max(mJustGotShotCounter, 0);
	}

	if (!TestBit(theDamageFlags, static_cast<int>(DamageFlags::DAMAGE_DOESNT_CAUSE_FLASH)) && !TestBit(theDamageFlags, static_cast<int>(DamageFlags::DAMAGE_HITS_SHIELD_AND_BODY)))
	{
		mShieldRecoilCounter = 12;
		if (mShieldType == ShieldType::SHIELDTYPE_DOOR || mShieldType == ShieldType::SHIELDTYPE_LADDER)
		{
			mApp->PlayFoley(FoleyType::FOLEY_SHIELD_HIT);
		}
	}

	int aDamageIndexBeforeDamage = GetShieldDamageIndex();
	const int aHealthBefore = mShieldHealth;
	const int aDamageRemaining = AbsorbArmorHit(*this, theDamage, theDamageFlags, mShieldHealth);
	if (theSource != SEED_NONE && !IsDeadOrDying())
		RecordRelayDamage(aHealthBefore - mShieldHealth, theSource);
	if (mShieldHealth == 0)
	{
		if (mShieldType == SHIELDTYPE_NEWSPAPER)
			mIsEnraged = true;
		DropShield(theDamageFlags);
	}
	else if (aDamageIndexBeforeDamage != GetShieldDamageIndex())
		UpdateShieldDamageImage();

	return aDamageRemaining;
}

void Zombie::UpdateShieldDamageImage()
{
	Reanimation* aBody = mApp->ReanimationTryToGet(mBodyReanimID);
	if (!aBody)
		return;

	const int aStage = GetShieldDamageIndex();
	switch (mShieldType)
	{
	case SHIELDTYPE_DOOR:
		aBody->SetImageOverride("anim_screendoor", aStage == 0 ? nullptr :
			aStage == 1 ? IMAGE_REANIM_ZOMBIE_SCREENDOOR2 : IMAGE_REANIM_ZOMBIE_SCREENDOOR3);
		break;
	case SHIELDTYPE_NEWSPAPER:
	{
		if (mZombieType == ZOMBIE_NEWSPAPER)
			aBody->SetImageOverride("Zombie_paper_paper", aStage == 2 ? IMAGE_REANIM_ZOMBIE_PAPER_PAPER3 :
				aStage == 1 ? IMAGE_REANIM_ZOMBIE_PAPER_PAPER2 : nullptr);
		break;
	}
	case SHIELDTYPE_LADDER:
		aBody->SetImageOverride("Zombie_ladder_1", aStage == 0 ? nullptr :
			aStage == 1 ? IMAGE_REANIM_ZOMBIE_LADDER_1_DAMAGE1 : IMAGE_REANIM_ZOMBIE_LADDER_1_DAMAGE2);
		break;
	default:
		break;
	}
}

int Zombie::TakeExtraHelmDamage(int theDamage, unsigned int theFlags)
{
	const int aHealthBefore = mExtraHelmHealth;
	const int aRemaining = AbsorbArmorHit(*this, theDamage, theFlags, mExtraHelmHealth);
	if (mExtraHelmHealth < aHealthBefore && !TestBit(theFlags, DAMAGE_DOESNT_CAUSE_FLASH))
		mJustGotShotCounter = 25;
	if (mExtraHelmHealth == 0)
	{
		mExtraHelmType = HELMTYPE_NONE;
		mEnemyHexExtraMaxOverride = 0;
		mSecondhandArmorMask &= ~0x02u;
		if (UsesPlainLayeredTracks())
			RefreshLayeredArmorTracks();
	}
	return aRemaining;
}

void Zombie::DropHelm(unsigned int theDamageFlags)
{
	if (mHelmType == HelmType::HELMTYPE_NONE)
		return;
	mSecondhandArmorMask &= ~0x01u;
	if ((mZombieType == ZOMBIE_IMP && LayeredHelmHealth(mHelmType) > 0) ||
		(mHelmType == HELMTYPE_PAIL && !UsesPlainLayeredTracks() && mZombieType != ZOMBIE_PAIL))
	{
		mHelmType = HELMTYPE_NONE;
		mHelmHealth = mHelmMaxHealth = 0;
		return;
	}

	ZombieDrawPosition aDrawPos;
	GetDrawPos(aDrawPos);
	float aPosX = mPosX + aDrawPos.mImageOffsetX + aDrawPos.mHeadX + 14.0f;
	float aPosY = mPosY + aDrawPos.mImageOffsetY + aDrawPos.mHeadY + aDrawPos.mBodyY + 18.0f;
	ParticleEffect aEffect = ParticleEffect::PARTICLE_NONE;
	if (UsesPlainLayeredTracks())
	{
		mHelmType = HELMTYPE_NONE;
		mHelmHealth = 0;
		mHelmMaxHealth = 0;
		RefreshLayeredArmorTracks();
		return;
	}
	if (mHelmType == HelmType::HELMTYPE_TRAFFIC_CONE)
	{
		GetTrackPosition("anim_cone", aPosX, aPosY);
		ReanimShowPrefix("anim_cone", RENDER_GROUP_HIDDEN);
		ReanimShowPrefix("anim_hair", RENDER_GROUP_NORMAL);
		aEffect = ParticleEffect::PARTICLE_ZOMBIE_TRAFFIC_CONE;
	}
	else if (mHelmType == HelmType::HELMTYPE_PAIL)
	{
		GetTrackPosition("anim_bucket", aPosX, aPosY);
		ReanimShowPrefix("anim_bucket", RENDER_GROUP_HIDDEN);
		ReanimShowPrefix("anim_hair", RENDER_GROUP_NORMAL);
		aEffect = ParticleEffect::PARTICLE_ZOMBIE_PAIL;
	}
	else if (mHelmType == HelmType::HELMTYPE_FOOTBALL)
	{
		GetTrackPosition("zombie_football_helmet", aPosX, aPosY);
		ReanimShowPrefix("zombie_football_helmet", RENDER_GROUP_HIDDEN);
		ReanimShowPrefix("anim_hair", RENDER_GROUP_NORMAL);
		aEffect = ParticleEffect::PARTICLE_ZOMBIE_HELMET;
	}
	else if (mHelmType == HelmType::HELMTYPE_DIGGER)
	{
		GetTrackPosition("Zombie_digger_hardhat", aPosX, aPosY);
		ReanimShowTrack("Zombie_digger_hardhat", RENDER_GROUP_HIDDEN);
		aEffect = ParticleEffect::PARTICLE_ZOMBIE_HEADLIGHT;
	}
	else if (mHelmType == HelmType::HELMTYPE_BOBSLED && !TestBit(theDamageFlags, static_cast<int>(DamageFlags::DAMAGE_DOESNT_LEAVE_BODY)))
	{
		BobsledCrash();
	}

	if (!TestBit(theDamageFlags, static_cast<int>(DamageFlags::DAMAGE_DOESNT_LEAVE_BODY)) && aEffect != ParticleEffect::PARTICLE_NONE)
	{
		PvzpParticleSystem* aParticle = mApp->AddPvzpParticle(aPosX, aPosY, mRenderOrder + 1, aEffect);
		OverrideParticleScale(aParticle);
	}

	mHelmType = HelmType::HELMTYPE_NONE;
}

int Zombie::TakeHelmDamage(int theDamage, unsigned int theDamageFlags, SeedType theSource)
{
	if (!TestBit(theDamageFlags, static_cast<int>(DamageFlags::DAMAGE_DOESNT_CAUSE_FLASH)))
	{
		mJustGotShotCounter = 25;
	}

	int aDamageIndexBeforeDamage = GetHelmDamageIndex();
	const int aHealthBefore = mHelmHealth;
	const int aDamageRemaining = AbsorbArmorHit(*this, theDamage, theDamageFlags, mHelmHealth);
	if (theSource != SEED_NONE && !IsDeadOrDying())
		RecordRelayDamage(aHealthBefore - mHelmHealth, theSource);
	if (mHelmHealth == 0)
	{
		DropHelm(theDamageFlags);
		return aDamageRemaining;
	}

	int aDamageIndexAfterDamage = GetHelmDamageIndex();
	if (aDamageIndexBeforeDamage != aDamageIndexAfterDamage)
	{
		if (UsesPlainLayeredTracks())
		{
			RefreshLayeredArmorTracks();
			return aDamageRemaining;
		}
		Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
		if (mHelmType == HelmType::HELMTYPE_TRAFFIC_CONE && aDamageIndexAfterDamage == 1 && aBodyReanim && aBodyReanim->TrackExists("anim_cone"))
		{
			aBodyReanim->SetImageOverride("anim_cone", IMAGE_REANIM_ZOMBIE_CONE2);
		}
		else if (mHelmType == HelmType::HELMTYPE_TRAFFIC_CONE && aDamageIndexAfterDamage == 2 && aBodyReanim && aBodyReanim->TrackExists("anim_cone"))
		{
			aBodyReanim->SetImageOverride("anim_cone", IMAGE_REANIM_ZOMBIE_CONE3);
		}
		else if (mHelmType == HelmType::HELMTYPE_PAIL && aDamageIndexAfterDamage == 1 && aBodyReanim && aBodyReanim->TrackExists("anim_bucket"))
		{
			aBodyReanim->SetImageOverride("anim_bucket", IMAGE_REANIM_ZOMBIE_BUCKET2);
		}
		else if (mHelmType == HelmType::HELMTYPE_PAIL && aDamageIndexAfterDamage == 2 && aBodyReanim && aBodyReanim->TrackExists("anim_bucket"))
		{
			aBodyReanim->SetImageOverride("anim_bucket", IMAGE_REANIM_ZOMBIE_BUCKET3);
		}
		else if (mHelmType == HelmType::HELMTYPE_DIGGER && aDamageIndexAfterDamage == 1 && aBodyReanim && aBodyReanim->TrackExists("Zombie_digger_hardhat"))
		{
			aBodyReanim->SetImageOverride("Zombie_digger_hardhat", IMAGE_REANIM_ZOMBIE_DIGGER_HARDHAT2);
		}
		else if (mHelmType == HelmType::HELMTYPE_DIGGER && aDamageIndexAfterDamage == 2 && aBodyReanim && aBodyReanim->TrackExists("Zombie_digger_hardhat"))
		{
			aBodyReanim->SetImageOverride("Zombie_digger_hardhat", IMAGE_REANIM_ZOMBIE_DIGGER_HARDHAT3);
		}
		else if (mHelmType == HelmType::HELMTYPE_FOOTBALL && aDamageIndexAfterDamage == 1 && aBodyReanim && aBodyReanim->TrackExists("zombie_football_helmet"))
		{
			aBodyReanim->SetImageOverride("zombie_football_helmet", IMAGE_REANIM_ZOMBIE_FOOTBALL_HELMET2);
		}
		else if (mHelmType == HelmType::HELMTYPE_FOOTBALL && aDamageIndexAfterDamage == 2 && aBodyReanim && aBodyReanim->TrackExists("zombie_football_helmet"))
		{
			aBodyReanim->SetImageOverride("zombie_football_helmet", IMAGE_REANIM_ZOMBIE_FOOTBALL_HELMET3);
		}
		else if (mHelmType == HelmType::HELMTYPE_WALLNUT && aDamageIndexAfterDamage == 1)
		{
			Reanimation* aHeadReanim = mApp->ReanimationGet(mSpecialHeadReanimID);
			aHeadReanim->SetImageOverride("anim_face", IMAGE_REANIM_WALLNUT_CRACKED1);
		}
		else if (mHelmType == HelmType::HELMTYPE_WALLNUT && aDamageIndexAfterDamage == 2)
		{
			Reanimation* aHeadReanim = mApp->ReanimationGet(mSpecialHeadReanimID);
			aHeadReanim->SetImageOverride("anim_face", IMAGE_REANIM_WALLNUT_CRACKED2);
		}
		else if (mHelmType == HelmType::HELMTYPE_TALLNUT && aDamageIndexAfterDamage == 1)
		{
			Reanimation* aHeadReanim = mApp->ReanimationGet(mSpecialHeadReanimID);
			aHeadReanim->SetImageOverride("anim_idle", IMAGE_REANIM_TALLNUT_CRACKED1);
		}
		else if (mHelmType == HelmType::HELMTYPE_TALLNUT && aDamageIndexAfterDamage == 2)
		{
			Reanimation* aHeadReanim = mApp->ReanimationGet(mSpecialHeadReanimID);
			aHeadReanim->SetImageOverride("anim_idle", IMAGE_REANIM_TALLNUT_CRACKED2);
		}
	}
	return aDamageRemaining;
}

int Zombie::TakeFlyingDamage(int theDamage, unsigned int theDamageFlags)
{
	if (!TestBit(theDamageFlags, static_cast<int>(DamageFlags::DAMAGE_DOESNT_CAUSE_FLASH)))
	{
		mJustGotShotCounter = 25;
	}

	int aDamageActual = std::min(mFlyingHealth, theDamage);
	int aDamageRemaining = theDamage - aDamageActual;
	mFlyingHealth -= aDamageActual;
	if (mFlyingHealth == 0)
	{
		LandFlyer(theDamageFlags);
	}

	return aDamageRemaining;
}

namespace
{
double FinalExecutionDirectDamageMultiplier()
{
	return 1.0 - RelayPerkNumber("final-execution", "directDamageReductionPercent", 10, 0, 99) / 100.0;
}
}

bool Zombie::HasFinalExecution(SeedType theSource, unsigned int theDamageFlags, int theOwnerPlayerId, const Projectile* theProjectile) const
{
	constexpr unsigned int aDirectHit = (1U << DAMAGE_PLANT_ATTACK) | (1U << DAMAGE_PLANT_DIRECT);
	return (theDamageFlags & aDirectHit) != 0 && !TestBit(theDamageFlags, DAMAGE_SPIKE) &&
		theSource != SEED_NONE && !mMindControlled && mBoard && mApp->UsesRelayCombatRules() &&
		(mBoard->IsLocalPlantOwner(theOwnerPlayerId) || mApp->mPlantCombatOwner == theOwnerPlayerId) &&
		(theProjectile && theProjectile->mSourceStatsCaptured ? theProjectile->mFinalExecutionDamagePenalty :
			mApp->GetRelayPerks().HasEffect(RelayPerkEffect::FinalExecution, SEED_NONE));
}

bool Zombie::IsEliteOrGiant() const
{
	// Match the relay stage registry's elite types and include both Gargantuar variants.
	switch (mZombieType)
	{
	case ZOMBIE_EXPLORER:
		return ActiveGameConfig::Flag("waves.zombies.33.elite", true);
	case ZOMBIE_TOMB_RAISER:
		return ActiveGameConfig::Flag("waves.zombies.36.elite", false);
	case ZOMBIE_BOSS:
	case ZOMBIE_POLEVAULTER:
	case ZOMBIE_DOLPHIN_RIDER:
	case ZOMBIE_DANCER:
	case ZOMBIE_BALLOON:
	case ZOMBIE_FOOTBALL:
	case ZOMBIE_JACK_IN_THE_BOX:
	case ZOMBIE_POGO:
	case ZOMBIE_DIGGER:
	case ZOMBIE_LADDER:
	case ZOMBIE_CATAPULT:
	case ZOMBIE_BUNGEE:
	case ZOMBIE_ZAMBONI:
	case ZOMBIE_BOBSLED:
	case ZOMBIE_GARGANTUAR:
	case ZOMBIE_REDEYE_GARGANTUAR:
		return true;
	default:
		return false;
	}
}

int Zombie::DeathMarkThresholdCap() const
{
	return IsEliteOrGiant() ? RelayPerkNumber("final-execution", "eliteThresholdCapPercent", 18, 0, 100) :
		RelayPerkNumber("final-execution", "thresholdCapPercent", 35, 0, 100);
}

int Zombie::FinalExecutionThresholdPercent(SeedType theSource) const
{
	if (ResistsInstantKill() || mMindControlled || (mEnemyHexInitialPoints >= 6 && HasEnemyHex(EnemyHex::DamageCap)))
		return 0;
	const int aBaseThreshold = mApp->GetRelayPerks().HasEffect(RelayPerkEffect::Execute, theSource)
		? RelayPerkNumber("execute", "thresholdPercent", AttributeResolution::ExecuteThresholdPercent, 0, 100) : 0;
	return std::min(aBaseThreshold + mDeathMarks, DeathMarkThresholdCap());
}

void Zombie::TriggerSoulBlast(SeedType theSource, int theOwnerPlayerId)
{
	const auto aCenterX = [](Zombie& theZombie) {
		const Rect aBounds = theZombie.GetZombieRect();
		return aBounds.mX + aBounds.mWidth / 2;
	};
	const auto aColumn = [](int theX) {
		return static_cast<int>(std::floor((theX - LAWN_XMIN) / static_cast<double>(LAWN_TILE_WIDTH)));
	};
	const int anX = aCenterX(*this);
	const int aCol = aColumn(anX);
	const int aDamage = AttributeResolution::ApplyIndependentMultiplier(mBodyMaxHealth, RelayPerkNumber("final-execution", "blastHealthPercent", 15, 0, 100) / 100.0);
	mApp->AddPvzpParticle(anX, mPosY + 55.0f, Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_PARTICLE, mRow, 0),
		ParticleEffect::PARTICLE_GLOOMCLOUD);
	mBoard->mSoulBlastVisuals.push_back({static_cast<float>(anX), mPosY + 55.0f, mBoard->mEffectCounter});
	for (const ZombieID anId : mBoard->SnapshotZombieIds())
	{
		Zombie* aTarget = mBoard->ZombieTryToGet(anId);
		if (!aTarget || aTarget == this || std::abs(aTarget->mRow - mRow) > 1 || !aTarget->EffectedByDamage(127U) ||
			std::abs(aColumn(aCenterX(*aTarget)) - aCol) > 1)
			continue;
		// Secondary damage keeps the kill attribution without applying marks or triggering another execution.
		aTarget->TakeDamage(aDamage, 0U, theSource, DamageTag::Explosive, theOwnerPlayerId);
	}
}

bool Zombie::CanBeElectricCharred()
{
	const bool justPopped = mZombieType == ZOMBIE_BALLOON && mZombiePhase == PHASE_BALLOON_POPPING &&
		mFlyingHealth == 0 && mZombieHeight == HEIGHT_FALLING && !mIsBlindBox;
	if (!ElectricDamage::ElectricBody(mZombieType, IsVaseDropTarget()) || !mHasHead || mMindControlled || IsDeadOrDying() ||
		(!justPopped && (!CanLoseBodyParts() || mZombieHeight != HEIGHT_ZOMBIE_NORMAL)) || mInPool ||
		mThrowMotion != ZombieThrowMotion::None || !mBoard || !IsOnBoard() || !mVisible ||
		mBlowingAway || mZombieFade >= 0 || IsTangleKelpTarget() ||
		(!justPopped && mAltitude > (IsOnHighGround() ? HIGH_GROUND_HEIGHT : 0.0f) + 1.0f) ||
		(mApp->mRelay && mApp->mRelay->IsTransferring(mBoard->ZombieGetID(this))))
		return false;

	switch (mZombiePhase)
	{
	case PHASE_ZOMBIE_NORMAL: case PHASE_POLEVAULTER_PRE_VAULT: case PHASE_POLEVAULTER_POST_VAULT:
	case PHASE_NEWSPAPER_READING: case PHASE_NEWSPAPER_MADDENING: case PHASE_NEWSPAPER_MAD:
	case PHASE_SNORKEL_WALKING: case PHASE_DOLPHIN_WALKING: case PHASE_DOLPHIN_WALKING_WITHOUT_DOLPHIN:
	case PHASE_BALLOON_WALKING: case PHASE_LADDER_CARRYING: case PHASE_LADDER_PLACING:
		return true;
	case PHASE_BALLOON_POPPING:
		return justPopped;
	case PHASE_JACK_IN_THE_BOX_RUNNING:
		return mBodyHealth <= 0; // Same box exception as UpdateDamageStates.
	default:
		return mZombiePhase >= PHASE_DANCER_DANCING_IN && mZombiePhase <= PHASE_DANCER_RAISE_RIGHT_2;
	}
}

// Death settlement only. Callers deal damage through TakeDamage, never through ApplyBurn.
void Zombie::ApplyElectricChar(SeedType source, int owner)
{
	if (!CanBeElectricCharred() || (mBodyHealth > 0 && mBodyHealth >= mBodyMaxHealth / 3))
		return;
	mBodyHealth = std::max(0, mBodyHealth);
	RecordStarKill(source, owner);
	SpreadPoisonOnDeath();
	StopZombieSound();
	ClearDeathStatus();
	mIsEating = false;
	mHasHead = false;
	mZombiePhase = PHASE_ZOMBIE_BURNED;
	mElectricCharred = true;
	mElectricCharTimer = ElectricCharTicks;
	EnemyHexDeathBurst();
	TryDropGroundArmorOnDeath();
	DropLoot();
	AttachmentDie(mAttachmentID);
	// Share the terminal animation slot with mower deaths (mutually exclusive phases).
	if (auto* anim = PlayCharredAnimation())
	{
		anim->mIsAttachment = true;
		mMoweredReanimID = mApp->ReanimationGetID(anim);
	}
	else
		DieNoLoot();
}

void Zombie::TakeBodyDamage(int theDamage, unsigned int theDamageFlags, SeedType theSource, int theOwnerPlayerId,
	int theSourcePlantId, uint64_t theRelayIceSequence, bool theDelayedBurn, bool theFinalExecution,
	DamageTag theDamageTag, const Projectile* theProjectile)
{

	if (IsPrototypePuppeteerUnit() && (!PrototypeVulnerable() || mBodyHealth <= 0))
		return;

	if (mElectricCharred)
		return;
	const bool anAshAttack = theSource == SEED_CHERRYBOMB || theSource == SEED_JALAPENO ||
		theSource == SEED_DOOMSHROOM || theSource == SEED_COBCANNON || theSource == SEED_POTATOMINE;
	const bool anAshDeath = theSource == SEED_CHOMPER || theDamageTag == DamageTag::Explosive ||
		(anAshAttack && !theDelayedBurn && !TestBit(theDamageFlags, DAMAGE_PYRO_TICK));
	const bool aSharedHit = TestBit(theDamageFlags, DAMAGE_DANCER_SHARE);
	const bool aWasEnemyWithHead = mHasHead && !mMindControlled && !IsDeadOrDying();
	bool anExecution = false;
	bool aSoulBlast = false;
	if (mZombieType == ZombieType::ZOMBIE_BOSS && mBoard && mBoard->IsRelayZombossStage() &&
		theSource != SEED_NONE && !mMindControlled && !IsDeadOrDying() &&
		(theFinalExecution || TestBit(theDamageFlags, DAMAGE_PLANT_ATTACK)) && mBoard->IsLocalPlantOwner(theOwnerPlayerId))
	{
		const int aBaseThreshold = mApp->GetRelayPerks().HasEffect(RelayPerkEffect::Execute, theSource)
			? RelayPerkNumber("execute", "thresholdPercent", AttributeResolution::ExecuteThresholdPercent, 0, 100) : 0;
		const int aFinalBase = mApp->GetRelayPerks().HasEffect(RelayPerkEffect::FinalExecution, theSource)
			? RelayPerkNumber("final-execution", "thresholdPercent", DeathMarkThresholdCap(), 0, 100) : 0;
		const int aThreshold = std::max(aBaseThreshold, theFinalExecution ? std::min(aBaseThreshold + mDeathMarks, std::max(DeathMarkThresholdCap(), aFinalBase)) : 0);
		if (aThreshold > 0 && mBossExecuteCooldown == 0 &&
			static_cast<int64_t>(mBodyHealth) * 100 <= static_cast<int64_t>(mBodyMaxHealth) * aThreshold)
		{
			const double aFallbackPct = ActiveGameConfig::Number("boss_zomboss.executeFallbackDamagePercent", 3.0, 0.0, 50.0);
			const int aBurst = std::max(1, static_cast<int>(std::lround(mBodyMaxHealth * aFallbackPct / 100.0)));
			theDamage += aBurst;
			mBossExecuteCooldown = 500;
		}
	}
	if (!aSharedHit && !ResistsInstantKill() && theSource != SEED_NONE && mBoard && !mMindControlled && !IsDeadOrDying() &&
		(theFinalExecution || TestBit(theDamageFlags, DAMAGE_PLANT_ATTACK)) && mBoard->IsLocalPlantOwner(theOwnerPlayerId))
	{
		const int aBaseThreshold = mApp->GetRelayPerks().HasEffect(RelayPerkEffect::Execute, theSource)
			? RelayPerkNumber("execute", "thresholdPercent", AttributeResolution::ExecuteThresholdPercent, 0, 100) : 0;
		const int aThreshold = theFinalExecution ? FinalExecutionThresholdPercent(theSource) : aBaseThreshold;
		const int aDamage = mEnemyHexInitialPoints >= 6 && HasEnemyHex(EnemyHex::DamageCap) ? theDamage :
			AttributeResolution::ResolveExecuteDamage(mBodyHealth, mBodyMaxHealth, theDamage, aThreshold);
		anExecution = aDamage > theDamage;
		aSoulBlast = theFinalExecution && aDamage > theDamage;
		theDamage = aDamage;
	}
	if (mZombieType == ZOMBIE_DANCER && mBoard && !IsDeadOrDying() && !mIsBlindBox && !aSharedHit &&
		!anExecution && !anAshDeath && theSource != SEED_SQUASH && !theDelayedBurn && !TestBit(theDamageFlags, DAMAGE_PYRO_TICK))
	{
		std::array<Zombie*, NUM_BACKUP_DANCERS> aFollowers{};
		int aFollowerCount = 0;
		const ZombieID aLeader = mBoard->ZombieGetID(this);
		for (int i = 0; i < NUM_BACKUP_DANCERS; ++i)
		{
			Zombie* aFollower = mBoard->ZombieTryToGet(mFollowerZombieID[i]);
			if (aFollower && aFollower->mRelatedZombieID == aLeader && aFollower->mMindControlled == mMindControlled &&
				aFollower->mBodyHealth > 0 && aFollower->mHasHead && !aFollower->IsDeadOrDying() &&
				(!mApp->mRelay || !mApp->mRelay->IsTransferring(mFollowerZombieID[i])))
			{
				aFollowers[aFollowerCount++] = aFollower;
			}
		}
		if (aFollowerCount > 0)
		{
			const int aPercent = ActiveGameConfig::Int("zombie_mechanics.dancer_share_percent", 45, 0, 100);
			const int aSharedDamage = static_cast<int>((int64_t{theDamage} * aPercent + 50) / 100);
			theDamage -= aSharedDamage;
			for (int i = 0; i < aFollowerCount; ++i)
			{
				const int aSplit = aSharedDamage / aFollowerCount + (i < aSharedDamage % aFollowerCount ? 1 : 0);
				if (aSplit > 0 && !aFollowers[i]->IsDeadOrDying() && aFollowers[i]->mBodyHealth > 0)
					aFollowers[i]->TakeBodyDamage(aSplit, theDamageFlags | (1U << DAMAGE_DANCER_SHARE), theSource,
						theOwnerPlayerId, theSourcePlantId, theRelayIceSequence);
			}
			if (theDamage <= 0)
				return;
		}
	}
	if (mIsBlindBox && theDamage >= mBodyHealth)
	{
		RecordRelayDamage(mBodyHealth, theSource, theOwnerPlayerId, theRelayIceSequence,
			theDelayedBurn, TestBit(theDamageFlags, DAMAGE_PYRO_TICK));
		BreakBlindBox(theDamage - mBodyHealth, theDamageFlags, theSource, theDamageTag, theOwnerPlayerId,
			theSourcePlantId, theProjectile, false);
		return;
	}
	if (!TestBit(theDamageFlags, static_cast<int>(DamageFlags::DAMAGE_DOESNT_CAUSE_FLASH)))
	{
		mJustGotShotCounter = 25;
	}


	int aBodyHealthOrigin = mBodyHealth;
	int aDamageIndexBeforeDamage = GetBodyDamageIndex();
	// Shared boss damage enters the results only through the server's capped receipt.
	if (!IsDeadOrDying() && !(mZombieType == ZOMBIE_BOSS && mBoard && mBoard->IsRelayZombossStage() &&
		mBoard->IsLocalPlantOwner(theOwnerPlayerId)))
	{
		const int aRemaining = mZombieType == ZOMBIE_BOSS ? aBodyHealthOrigin - 1 : aBodyHealthOrigin;
		RecordRelayDamage(std::min(theDamage, aRemaining), theSource, theOwnerPlayerId, theRelayIceSequence,
			theDelayedBurn, TestBit(theDamageFlags, DAMAGE_PYRO_TICK));
	}
	mBodyHealth -= theDamage;
	if (mZombiePhase == PHASE_JACK_IN_THE_BOX_RUNNING && mHasHead && mBodyHealth > 0 &&
		int64_t{mBodyHealth} * 100 < int64_t{mBodyMaxHealth} *
			ActiveGameConfig::Int("zombie_mechanics.jack_forced_health_percent", 30, 0, 100))
	{
		TriggerJackRushOrCountdown();
	}
	if (mZombieType == ZombieType::ZOMBIE_BOSS && mBoard && mBoard->IsRelayZombossStage() &&
		theDamage > 0 && theSource != SEED_NONE && mBoard->IsLocalPlantOwner(theOwnerPlayerId))
	{
		mBoard->ReportBossDamageLocal(static_cast<uint32_t>(theDamage), mBossLastBend,
			theSource == SEED_REPEATER ? theSourcePlantId : -1, theSource);
	}
	// Resolve only the actual post-armor, post-share body hit, before DropHead or PlayDeathAnim.
#ifndef NDEBUG
	// Inspect the raw counter, bypassing the displayed max-star profile override.
	const auto* starSave = (theSource == SEED_STARFRUIT || theSource == SEED_LIGHTNING_REED) && mApp->mCoopOperator == 0 &&
		mBoard && mBoard->IsLocalPlantOwner(theOwnerPlayerId) && !mApp->IsIZombieLevel()
		? mApp->GetPlantStarSave() : nullptr;
	const auto starKills = [&] {
		return starSave->GetStat(PlantStarPlantKey(theSource), PlantStarStatKey(PlantStarStat::ZombiesKilled));
	};
	const auto oldKills = starSave && starSave->IsWritable() ? starKills() : -1;
#endif
	if (!aSharedHit && !TestBit(theDamageFlags, DAMAGE_FREEZE) &&
		mZombieType != ZombieType::ZOMBIE_PUPPETEER && mZombieType != ZombieType::ZOMBIE_PUPPET &&
		(theSource != SEED_LIGHTNING_REED || (mShieldHealth <= 0 && mExtraHelmHealth <= 0 && mHelmHealth <= 0)) &&
		ElectricDamage::ElectricFinisher(theDamageTag, TestBit(theDamageFlags, DAMAGE_ELECTRIC_ARC),
			mElementReactions.mShockedVulnTimer, aBodyHealthOrigin, mBodyHealth, mBodyMaxHealth))
		ApplyElectricChar(theSource, theOwnerPlayerId);
	const bool electric = mElectricCharred;
#ifndef NDEBUG
	if (electric && oldKills >= 0 && oldKills < INT64_MAX)
		PVZP_ASSERT(starKills() == oldKills + 1);
	if (TestBit(theDamageFlags, DAMAGE_ELECTRIC_ARC) && !ElectricDamage::ElectricBody(mZombieType, IsVaseDropTarget()))
		PVZP_ASSERT(!electric && mBodyHealth == aBodyHealthOrigin - theDamage);
#endif
	PVZP_ASSERT(!electric || (theDamageTag != DamageTag::Fire && mElectricCharTimer == ElectricCharTicks &&
		mZombiePhase == PHASE_ZOMBIE_BURNED && IsDeadOrDying() && !EffectedByDamage(127U) &&
		!mIsEating && !mHasHead && mBodyHealth == std::max(0, aBodyHealthOrigin - theDamage)));
	// A surviving front shield prevents charring, but head loss still credits the reed.
	const bool reedHeadLoss = theSource == SEED_LIGHTNING_REED && mHasHead && mBodyHealth > 0 &&
		mBodyHealth < mBodyMaxHealth / 3 && CanLoseBodyParts() &&
		mZombiePhase != PHASE_JACK_IN_THE_BOX_RUNNING && mZombiePhase != PHASE_JACK_IN_THE_BOX_POPPING &&
		!(mThrowMotion != ZombieThrowMotion::None && mPhaseBeforeThrow == PHASE_JACK_IN_THE_BOX_RUNNING);
	if (!electric && (mBodyHealth <= 0 || reedHeadLoss) && mZombieType != ZombieType::ZOMBIE_BOSS && !IsDeadOrDying() && !mMindControlled)
		RecordStarKill(theSource, theOwnerPlayerId);
	// Do not let an uncapped local hit trigger later executes or damage art before the receipt.
	if (mZombieType == ZOMBIE_BOSS && mBoard && mBoard->IsRelayZombossStage())
		mBodyHealth = std::max(1, static_cast<int>(mBoard->ActiveBossInfo().hp));
	int aDamageIndexAfterDamage = GetBodyDamageIndex();
	if (mZombieType == ZombieType::ZOMBIE_ZAMBONI)
	{
		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		if (!TestBit(theDamageFlags, static_cast<int>(DamageFlags::DAMAGE_DOESNT_CAUSE_FLASH)))
		{
			mApp->PlayFoley(FoleyType::FOLEY_SHIELD_HIT);
		}

		if (TestBit(theDamageFlags, static_cast<int>(DamageFlags::DAMAGE_SPIKE)))
		{
			aBodyReanim->SetImageOverride("Zombie_zamboni_1", IMAGE_REANIM_ZOMBIE_ZAMBONI_1_DAMAGE2);
			aBodyReanim->SetImageOverride("Zombie_zamboni_2", IMAGE_REANIM_ZOMBIE_ZAMBONI_2_DAMAGE2);
			ZamboniDeath(theDamageFlags);
		}
		else if (mBodyHealth <= 0)
		{
			ZamboniDeath(theDamageFlags);
		}
		else if (aDamageIndexBeforeDamage != aDamageIndexAfterDamage)
		{
			if (aDamageIndexAfterDamage == 1)
			{
				aBodyReanim->SetImageOverride("Zombie_zamboni_1", IMAGE_REANIM_ZOMBIE_ZAMBONI_1_DAMAGE1);
				aBodyReanim->SetImageOverride("Zombie_zamboni_2", IMAGE_REANIM_ZOMBIE_ZAMBONI_2_DAMAGE1);
			}
			else if (aDamageIndexAfterDamage == 2)
			{
				aBodyReanim->SetImageOverride("Zombie_zamboni_1", IMAGE_REANIM_ZOMBIE_ZAMBONI_1_DAMAGE2);
				aBodyReanim->SetImageOverride("Zombie_zamboni_2", IMAGE_REANIM_ZOMBIE_ZAMBONI_2_DAMAGE2);
				AddAttachedParticle(27, 72, ParticleEffect::PARTICLE_ZAMBONI_SMOKE);
			}
		}
	}
	else if (mZombieType == ZombieType::ZOMBIE_CATAPULT)
	{
		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		if (TestBit(theDamageFlags, static_cast<int>(DamageFlags::DAMAGE_SPIKE)) || mBodyHealth <= 0)
		{
			aBodyReanim->SetImageOverride("Zombie_catapult_siding", IMAGE_REANIM_ZOMBIE_CATAPULT_SIDING_DAMAGE);
			CatapultDeath(theDamageFlags);
		}
		else if (aDamageIndexBeforeDamage != aDamageIndexAfterDamage)
		{
			if (aDamageIndexAfterDamage == 1)
			{
				aBodyReanim->SetImageOverride("Zombie_catapult_siding", IMAGE_REANIM_ZOMBIE_CATAPULT_SIDING_DAMAGE);
			}
			else if (aDamageIndexAfterDamage == 2)
			{
				AddAttachedParticle(47, 77, ParticleEffect::PARTICLE_ZAMBONI_SMOKE);
			}
		}
	}
	else if (mZombieType == ZombieType::ZOMBIE_GARGANTUAR || mZombieType == ZombieType::ZOMBIE_REDEYE_GARGANTUAR)
	{
		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		if (aDamageIndexBeforeDamage != aDamageIndexAfterDamage)
		{
			if (aDamageIndexAfterDamage == 1)
			{
				aBodyReanim->SetImageOverride("Zombie_gargantua_body1", IMAGE_REANIM_ZOMBIE_GARGANTUAR_BODY1_2);
				aBodyReanim->SetImageOverride("Zombie_gargantuar_outerarm_lower", IMAGE_REANIM_ZOMBIE_GARGANTUAR_OUTERARM_LOWER2);
			}
			else if (aDamageIndexAfterDamage == 2)
			{
				aBodyReanim->SetImageOverride("Zombie_gargantua_body1", IMAGE_REANIM_ZOMBIE_GARGANTUAR_BODY1_3);
				aBodyReanim->SetImageOverride("Zombie_gargantuar_outerleg_foot", IMAGE_REANIM_ZOMBIE_GARGANTUAR_FOOT2);
				aBodyReanim->SetImageOverride("Zombie_gargantuar_outerarm_lower", IMAGE_REANIM_ZOMBIE_GARGANTUAR_OUTERARM_LOWER2);
				if (mZombieType == ZombieType::ZOMBIE_REDEYE_GARGANTUAR)
				{
					aBodyReanim->SetImageOverride("anim_head1", IMAGE_REANIM_ZOMBIE_GARGANTUAR_HEAD2_REDEYE);
				}
				else
				{
					aBodyReanim->SetImageOverride("anim_head1", IMAGE_REANIM_ZOMBIE_GARGANTUAR_HEAD2);
				}
			}
		}
	}
	else if (mZombieType == ZombieType::ZOMBIE_BOSS)
	{
		if (!TestBit(theDamageFlags, static_cast<int>(DamageFlags::DAMAGE_DOESNT_CAUSE_FLASH)))
		{
			mApp->PlayFoley(FoleyType::FOLEY_SHIELD_HIT);
		}

		if (aDamageIndexBeforeDamage != aDamageIndexAfterDamage)
			ApplyBossDamageArt(aDamageIndexAfterDamage);

		if (aBodyHealthOrigin >= mBodyMaxHealth / BOSS_FLASH_HEALTH_FRACTION && mBodyHealth < mBodyMaxHealth / BOSS_FLASH_HEALTH_FRACTION)
		{
			mApp->AddPvzpParticle(770.0f, 260.0f, Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_TOP, 0, 0), ParticleEffect::PARTICLE_BOSS_EXPLOSION);
			mApp->PlayFoley(FoleyType::FOLEY_BOSS_EXPLOSION_SMALL);
			ApplyBossSmokeParticles(true);
		}

		if (mBodyHealth <= 0)
		{
			mBodyHealth = 1;
		}
	}
	else if (mZombieType == ZombieType::ZOMBIE_PUPPETEER || mZombieType == ZombieType::ZOMBIE_PUPPET)
	{
		if (mBodyHealth <= 0)
		{
			mBodyHealth = 0;
			if (mZombieType == ZombieType::ZOMBIE_PUPPETEER)
				CancelPrototypePulls();
			auto* body = mApp->ReanimationTryToGet(mBodyReanimID);
			if (!body || !body->TrackExists("anim_death"))
			{
				mApp->AddPvzpParticle(mPosX + 40, mPosY + 55, mRenderOrder + 1, PARTICLE_PUFF_SPLAT);
				DieNoLoot();
			}
		}
	}
	else if (!electric)
	{
		UpdateDamageStates(theDamageFlags, anAshDeath);
	}

	// Relay clearance treats a zombie that has lost its head as defeated immediately.
	const bool aBossDefeated = mZombieType == ZOMBIE_BOSS && aBodyHealthOrigin > 1 && mBodyHealth == 1 &&
		(!mBoard || !mBoard->IsRelayZombossStage());
	if (!PuppeteerSideTable::IsUnit(mZombieType) && theSource != SEED_NONE && mBoard && aWasEnemyWithHead &&
		(!mHasHead || mBodyHealth <= 0 || IsDeadOrDying() || aBossDefeated))
	{
		if (mBoard->IsLocalPlantOwner(theOwnerPlayerId))
		{
			mBoard->ReportRelayKill(this);
			if (theSource == SEED_REPEATER && theSourcePlantId != -1)
				mBoard->RecordRepeaterProjectileKill(theSourcePlantId);
		}
		else if (theOwnerPlayerId > 0 && (mBoard->HasSnowSkating() ||
			(theSource == SEED_HYPNOSHROOM && !TestBit(theDamageFlags, DAMAGE_PYRO_TICK))))
		{
			mBoard->ReportRelayCharmKill(this, theOwnerPlayerId);
		}
	}

	if (!electric && mBodyHealth <= 0 &&
		mZombieType != ZombieType::ZOMBIE_PUPPETEER && mZombieType != ZombieType::ZOMBIE_PUPPET)
	{
		mBodyHealth = 0;
		TryHypnoContagion();
		TryDropGroundArmorOnDeath();
		PlayDeathAnim(theDamageFlags, anAshDeath);
		DropLoot();
	}
	if (aSoulBlast)
		TriggerSoulBlast(theSource, theOwnerPlayerId);
}

bool Zombie::TryPlantDamageCrit(int& theDamage, unsigned int theDamageFlags, SeedType theSource, DamageTag theDamageTag, int theOwnerPlayerId,
	const PlantDamageCritSnapshot* theCritSnapshot, int theSourcePlantId)
{
	if (!TestBit(theDamageFlags, DAMAGE_CAN_PLANT_CRIT) || theSource == SEED_NONE ||
		IsDeadOrDying() || (mZombiePhase == ZombiePhase::PHASE_JACK_IN_THE_BOX_POPPING && !TestBit(theDamageFlags, DAMAGE_HITS_POPPING_JACK)) ||
		(!theCritSnapshot && theDamageTag == DamageTag::Fire && mElement.IsActive(ElementType::Ice) && !mElement.frostbite) ||
		!mBoard || !mApp->mPlayerInfo || !mBoard->IsLocalPlantOwner(theOwnerPlayerId))
		return false;

	const int aBaseDamage = theDamage;
	const auto* aPlant = !theCritSnapshot && theSourcePlantId != -1 ?
		mBoard->mPlants.DataArrayTryToGet(static_cast<unsigned int>(theSourcePlantId)) : nullptr;
	const bool aCritical = theCritSnapshot ? theCritSnapshot->TryApply(theDamage) :
		mApp->mPlayerInfo->mPlantCriticalHits.TryDamageCrit(theSource,
			((aPlant && aPlant->mSeedType == theSource ? aPlant->ChosenBonus() : mBoard->ChosenPlantBonusPercent(theSource)) +
				mApp->GetRelayPerks().CriticalRatePercent(theSource)) / 100.0,
			theDamage);
	if (!aCritical)
		return false;

	if (HasEnemyHex(EnemyHex::DeflectiveArmor))
		theDamage = aBaseDamage + AttributeResolution::ApplyIndependentMultiplier(theDamage - aBaseDamage, 0.6);
	const Rect aBounds = GetZombieRect();
	const int aRenderOrder = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_TOP, mRow, 20);
	if (auto* aSpark = mApp->AddPvzpParticle(aBounds.mX + aBounds.mWidth * 0.5f,
		aBounds.mY + aBounds.mHeight * 0.25f, aRenderOrder, ParticleEffect::PARTICLE_STARBURST))
	{
		aSpark->OverrideScale(nullptr, 0.45f);
	}
	return true;
}

void Zombie::NotifyPlantDamageCrit(SeedType theSource, int theSourcePlantId, int theFinalDamage)
{
	Plant* aPlant = mBoard->mPlants.DataArrayTryToGet(static_cast<unsigned int>(theSourcePlantId));
	if (aPlant && (aPlant->mDead || aPlant->mSeedType != theSource))
		aPlant = nullptr;
	if (aPlant)
		aPlant->RecordCriticalRhythm();
	if (const auto aCallback = mApp->mPlayerInfo->mPlantCriticalHits.OnDamageCrit)
		aCallback({theSource, aPlant}, *this, theFinalDamage);
}

void Zombie::LaunchFamilyCriticalAttack(SeedType theSource, int theSourcePlantId,
	const Projectile* theProjectile, int theAreaBaseDamage, unsigned int theDamageFlags)
{
	const auto& aPerks = mApp->GetRelayPerks();
	const auto* aPerk = aPerks.FamilyCritical(theSource);
	if (!aPerk || aPerk->family != PlantFamily::Mushroom ||
		(theProjectile ? theProjectile->mFamilyDamagePercent > 0 : theAreaBaseDamage <= 0))
		return;
	const int aDamagePercent = RelayPerkNumber(aPerk->id, "damagePercent", aPerk->percentPerLevel, 0, 100);
	if (aDamagePercent == 0)
		return;

	const Rect aBounds = GetZombieRect();
	const int aCenterX = aBounds.mX + aBounds.mWidth / 2;
	const int aCenterY = aBounds.mY + aBounds.mHeight / 2;
	Plant* aPlant = mBoard->mPlants.DataArrayTryToGet(static_cast<unsigned int>(theSourcePlantId));
	auto anElement = aPerks.FamilyElement(theSource);
	const auto aShotType = PROJECTILE_PUFF;
	if (anElement.type == ElementType::None)
		anElement.type = ElementType::Poison;
	anElement.buildupPercent = theSource == SEED_FUMESHROOM ? RelayPerkNumber(aPerk->id, "fumeBuildupPercent", 16, 1, 100) :
		theSource == SEED_GLOOMSHROOM ? RelayPerkNumber(aPerk->id, "gloomBuildupPercent", 6, 1, 100) :
		RelayPerkNumber(aPerk->id, "puffBuildupPercent", 12, 1, 100);

	const auto aSpawn = [&](int theX, int theY, int theRow) -> Projectile* {
		auto* aShot = mBoard->AddProjectile(theX, theY, Board::MakeRenderOrder(RENDER_LAYER_PROJECTILE, theRow, 0),
			theRow, aShotType, theSource);
		if (!aShot)
			return nullptr;
		aShot->mProjectileType = aShotType;
		aShot->mFamilyDamagePercent = aDamagePercent;
		aShot->SetFamilyElement(anElement);
		aShot->mSourcePlantId = theSourcePlantId;
		aShot->mDamageRangeFlags = theProjectile ? theProjectile->mDamageRangeFlags :
			aPlant ? aPlant->GetDamageRangeFlags() : (1 << DAMAGES_GROUND);
		if (theProjectile)
		{
			aShot->mSourceSeat = theProjectile->mSourceSeat;
			aShot->mSourceStatsCaptured = theProjectile->mSourceStatsCaptured;
			aShot->mSourceChosenBonus = theProjectile->mSourceChosenBonus;
			aShot->mSourceDamageBonusPercent = theProjectile->mSourceDamageBonusPercent;
			aShot->mSourceLocalDamageBonusPercent = theProjectile->mSourceLocalDamageBonusPercent;
			aShot->mStarLevelOverride = theProjectile->mStarLevelOverride;
			aShot->mCoopOperator = theProjectile->mCoopOperator;
			aShot->mFinalExecutionDamagePenalty = theProjectile->mFinalExecutionDamagePenalty;
		}
		else
		{
			if (aPlant)
			{
				aShot->mSupportingFlowerPot = aPlant->mSupportingFlowerPot;
				aShot->mSlotMachinePercent = aPlant->mSlotMachinePercent;
				aShot->mStarLevelOverride = aPlant->mStarLevelOverride;
				aShot->mCoopOperator = aPlant->mCoopOperator;
				aShot->mFromBoostedImitater = aPlant->mIsImitaterBoosted;
			}
			aShot->CaptureSourceStats();
		}
		aShot->mDamageCrit = {};
		return aShot;
	};

	if (auto* aWave = aSpawn(aCenterX, aCenterY, mRow))
	{
		aWave->InitSporeWave(theProjectile ? theProjectile->GetProjectileDef().mDamage : theAreaBaseDamage);
		AttachmentDie(aWave->mAttachmentID);
	}
}

namespace
{
// Coalesce a full slot and its secondary reaction into one event per hit.
// Nested damage must finish before the field can damage this zombie again.
struct IcebergEventScope
{
	Zombie& target;
	const bool suppress;
	const bool pendingBefore;
	explicit IcebergEventScope(Zombie& z, bool blast = false)
		: target(z), suppress(blast), pendingBefore(z.mIcebergEventPending)
	{
		++target.mIcebergEventDepth;
	}
	~IcebergEventScope()
	{
		if (suppress) target.mIcebergEventPending = pendingBefore;
		if (--target.mIcebergEventDepth || !target.mIcebergEventPending) return;
		target.mIcebergEventPending = false;
		if (!suppress && !target.mIcebergFields.empty()) target.DispatchIcebergEvent();
	}
};
}

void Zombie::DispatchIcebergEvent()
{
	if (!mBoard) return;
	const auto fields = mIcebergFields; // A blast may remove a plant during damage callbacks.
	for (const auto field : fields)
	{
		auto* plant = mBoard->mPlants.DataArrayTryToGet(static_cast<unsigned>(field));
		if (plant && plant->mSeedType == SEED_ICEBERG_LETTUCE) plant->IcebergBlast(*this);
	}
}

void Zombie::ApplyIcebergPulse(int percent, int chill, int owner)
{
	if (mZombiePhase == PHASE_JACK_IN_THE_BOX_POPPING)
		return;
	ExtinguishExplorer();
	if (IsSandstormFlying()) return;
	IcebergEventScope event(*this);
	// This is a contact effect. Do not fake direct damage to reach the slots.
	const auto previous = mElement;
	if (previous.IsActive(ElementType::Fire))
	{
		const auto carry = mBurnHelmSplitCarry;
		EndEnemyHexElement();
		ResolveElementReaction(previous, ElementType::Ice, SEED_ICEBERG_LETTUCE, owner, carry);
		mIcebergEventPending = true;
		return;
	}
	ApplyChillForTicks(chill, false);
	if (previous.IsActive(ElementType::Poison) && !previous.frostbite)
		TryTriggerReactionPair(ElementType::Poison, ElementType::Ice, ElementType::Ice, false, SEED_ICEBERG_LETTUCE, owner);
	if (mElementReactions.mShockedVulnTimer > 0)
		TryTriggerReactionPair(ElementType::Shock, ElementType::Ice, ElementType::Ice, false, SEED_ICEBERG_LETTUCE, owner);
	AddElement(ElementType::Ice, percent, SEED_ICEBERG_LETTUCE, owner);
}

bool Zombie::TakeDamage(int theDamage, unsigned int theDamageFlags, SeedType theSource, DamageTag theDamageTag, int theOwnerPlayerId, int theSourceBonusPercent, int theFreezeBuildupPercent, int theStarLevelOverride, int theElementBuildupPercent, bool theIceTrapChill, int theSourcePlantId, uint64_t theRelayIceSequence, bool theCriticalResolved, const PlantDamageCritSnapshot* theCritSnapshot, const Projectile* theProjectile, ZombieID theReactionOrigin, int theFamilyAreaBaseDamage, double theElementBuildupRatio, int* resolvedDirect, double theChillDurationRatio)
{
	if (IsPrototypePuppeteerUnit() && (mDead || mBodyHealth <= 0 || !PrototypeVulnerable() || theDamage <= 0))
	{
		if (resolvedDirect) *resolvedDirect = 0;
		return false;
	}

	IcebergEventScope event(*this, theSource == SEED_ICEBERG_LETTUCE && TestBit(theDamageFlags, DAMAGE_FREEZE));
	const auto* plant = mBoard && theSourcePlantId != -1 ? mBoard->mPlants.DataArrayTryToGet(static_cast<unsigned>(theSourcePlantId)) : nullptr;
	LawnApp::CoopOperatorScope coopScope(*mApp, theProjectile ? theProjectile->mCoopOperator :
		plant ? plant->mCoopOperator : mApp->mCoopOperator);
	if (theSource != SEED_NONE && theOwnerPlayerId < 0 && mApp->mPlantCombatOwner > 0)
		theOwnerPlayerId = mApp->mPlantCombatOwner;
	LawnApp::PlantOwnerScope scope(*mApp, theOwnerPlayerId);
	if (IsVaseDropTarget())
	{
		if (mDead || theDamage <= 0)
			return false;
		if (theSource == SEED_LIGHTNING_REED && !theCriticalResolved && !TestBit(theDamageFlags, DAMAGE_SOURCE_RESOLVED))
			TryPlantDamageCrit(theDamage, theDamageFlags, theSource, theDamageTag, theOwnerPlayerId, theCritSnapshot, theSourcePlantId);
		if (resolvedDirect) *resolvedDirect = theDamage;
		mBodyHealth -= theDamage;
		if (mBodyHealth <= 0)
			mBoard->BreakDroppedVase(this);
		return true;
	}
	if (mBoard && mApp->mRelay && mApp->mRelay->IsTransferring(mBoard->ZombieGetID(this)))
		return false;
	if (IsDeadOrDying() || (mZombiePhase == PHASE_JACK_IN_THE_BOX_POPPING && !TestBit(theDamageFlags, DAMAGE_HITS_POPPING_JACK)))
		return false;
	const bool aSourceResolved = TestBit(theDamageFlags, DAMAGE_SOURCE_RESOLVED);
	const bool aCritical = !aSourceResolved && !theCriticalResolved &&
		TryPlantDamageCrit(theDamage, theDamageFlags, theSource, theDamageTag, theOwnerPlayerId, theCritSnapshot, theSourcePlantId);

	const bool aFinalExecution = HasFinalExecution(theSource, theDamageFlags, theOwnerPlayerId);
	if (!aSourceResolved && (theProjectile ? HasFinalExecution(theSource, theDamageFlags, theOwnerPlayerId, theProjectile) : aFinalExecution))
		theDamage = AttributeResolution::ApplyIndependentMultiplier(theDamage, FinalExecutionDirectDamageMultiplier());

	if (resolvedDirect) *resolvedDirect = theDamage;
	bool aPeaShockwaveArmorSettled = false;
	const auto aNotifyCritical = [&] {
		if (theProjectile && theProjectile->IsBarragePea())
			theProjectile->EmitPeaShockwave(this, theDamage, !aPeaShockwaveArmorSettled);
		else
			LaunchFamilyCriticalAttack(theSource, theSourcePlantId, theProjectile, theFamilyAreaBaseDamage, theDamageFlags);
		NotifyPlantDamageCrit(theSource, theSourcePlantId, theDamage);
	};

	if (mIsBlindBox)
	{
		if (theDamage <= 0)
			return false;
		if (mBodyHealth - theDamage <= 0)
		{
			if (aCritical && theProjectile && theProjectile->IsBarragePea())
			{
				theProjectile->DamageGroundArmorInPeaShockwave(this, theDamage);
				aPeaShockwaveArmorSettled = true;
			}
			const int aOverflow = theDamage - mBodyHealth;
			RecordRelayDamage(mBodyHealth, theSource, theOwnerPlayerId, theRelayIceSequence,
				false, TestBit(theDamageFlags, DAMAGE_PYRO_TICK));
			BreakBlindBox(aOverflow, theDamageFlags, theSource, theDamageTag, theOwnerPlayerId,
				theSourcePlantId, theProjectile, false);
			if (aCritical)
				aNotifyCritical();
			return false;
		}
	}

	const bool aBypassesShield = TestBit(theDamageFlags, static_cast<int>(DamageFlags::DAMAGE_BYPASSES_SHIELD));
	const bool aHitsShieldAndBody = TestBit(theDamageFlags, static_cast<int>(DamageFlags::DAMAGE_HITS_SHIELD_AND_BODY));
	const bool anIceHit = TestBit(theDamageFlags, static_cast<int>(DamageFlags::DAMAGE_FREEZE));
	const int anIceDuration = anIceHit && theSource == SEED_ICESHROOM && !theIceTrapChill
		? IceShroomFreezeDuration() : ZombieElementComponent::IceDuration;
	// Pop the balloon independently of damage so the full direct hit reaches the body.
	if (ElectricDamage::PopsBalloon(theSource, mZombiePhase,
		TestBit(theDamageFlags, DAMAGE_ELECTRIC_ARC), theDamageTag))
	{
		if (mBoard->mPlantRow[mRow] == PLANTROW_POOL) RecordStarKill(theSource, theOwnerPlayerId);
		TakeFlyingDamage(mFlyingHealth, theDamageFlags);
		if (mDead) return false;
	}
	const bool aFlying = IsFlying() && !(theSource == SEED_LIGHTNING_REED && mFlyingHealth == 0);
	const auto anElement = anIceHit ? ElementType::Ice : theDamageTag == DamageTag::Fire ? ElementType::Fire :
		theDamageTag == DamageTag::Poison ? ElementType::Poison :
		theDamageTag == DamageTag::Shock ? ElementType::Shock : ElementType::None;
	const auto aPrevious = mElement;
	const double aVulnerability = (1.0 + (mElement.IsActive(ElementType::Poison) ? 0.10 : 0.0) +
		(mElement.corrosionTicks > 0 ? 0.20 : 0.0)) *
		(mElementReactions.mShockedVulnTimer > 0 ? ZombieElementComponent::ShockVulnMultiplier : 1.0);
	theDamage = AttributeResolution::ApplyIndependentMultiplier(theDamage,
		aVulnerability * (anElement == ElementType::Fire && mElement.IsActive(ElementType::Fire) ? ZombieElementComponent::BurningFireMultiplier : 1.0));
	// Reaction multipliers cannot turn a fully blocked hit into a reaction.
	const bool aPiercingOrSplash = TestBit(theDamageFlags, DAMAGE_AREA_OR_PIERCING) ||
		theDamageTag == DamageTag::Explosive;
	const bool aIsExplosion = TestBit(theDamageFlags, DAMAGE_EXPLOSION);
	const bool aGlobalDrExcluded = theSource == SEED_SQUASH ||
		TestBit(theDamageFlags, DAMAGE_BYPASSES_GLOBAL_DR) ||
		TestBit(theDamageFlags, DAMAGE_PYRO_TICK) ||
		(theSource == SEED_NONE && TestBit(theDamageFlags, DAMAGE_DOESNT_CAUSE_FLASH));
	const bool aApplyGlobalDr = !aGlobalDrExcluded;
	double aProvRedMult = 1.0;
	if (aPiercingOrSplash && HasEnemyHex(EnemyHex::DeflectiveArmor))
		aProvRedMult *= 0.85;
	if (aIsExplosion && EffectiveExplosionResistBp() > 0)
		aProvRedMult *= (1.0 - EffectiveExplosionResistBp() / 10000.0);
	if (aApplyGlobalDr && EffectiveGlobalDrBp() > 0)
		aProvRedMult *= (1.0 - EffectiveGlobalDrBp() / 10000.0);
	const int aProvisionalDamage = aProvRedMult < 1.0
		? AttributeResolution::ApplyIndependentMultiplier(theDamage, AttributeResolution::ResolveDamageReduction(aProvRedMult))
		: theDamage;
	const int aCappedDamage = mEnemyHexInitialPoints >= 6 && HasEnemyHex(EnemyHex::DamageCap)
		? std::min(aProvisionalDamage, std::max(250, mEnemyHexInitialMaxHealth / 5)) : aProvisionalDamage;
	const int aBarrier = !mEnemyHexBarrierTriggered && HasEnemyHex(EnemyHex::EmergencyBarrier)
		? std::clamp(mBodyMaxHealth / 4, 150, 500) : mMindControlled ? 0 : mEnemyHexBarrierHealth;
	const int aDamagePastFlight = aCappedDamage - aBarrier - (aFlying ? mFlyingHealth : 0);
	const bool aReacts = mHasHead && anElement != ElementType::None && aPrevious.state == ElementState::Active &&
		!aPrevious.frostbite && anElement != aPrevious.type && aDamagePastFlight > 0 &&
		(mShieldType == ShieldType::SHIELDTYPE_NONE || aBypassesShield || aHitsShieldAndBody || aDamagePastFlight > mShieldHealth);
	const bool aPyroTick = TestBit(theDamageFlags, DAMAGE_PYRO_TICK);
	const bool aJalapenoIceSlotMelt = !aPyroTick && theSource == SEED_JALAPENO && !mElement.IsActive(ElementType::Ice) &&
		FindElementSlot(ElementType::Ice) >= 0 && mElementSlots[FindElementSlot(ElementType::Ice)].mGauge >= 35.0f;
	const bool aIceShroomFireSlotMelt = !aPyroTick && theSource == SEED_ICESHROOM && !mElement.IsActive(ElementType::Fire) &&
		FindElementSlot(ElementType::Fire) >= 0 && mElementSlots[FindElementSlot(ElementType::Fire)].mGauge >= 35.0f;
	const auto aBurnCarry = mBurnHelmSplitCarry;
	const bool aIsMeltPair = (aPrevious.type == ElementType::Ice && anElement == ElementType::Fire) ||
		(aPrevious.type == ElementType::Fire && anElement == ElementType::Ice);
	if ((aReacts && aIsMeltPair) || aJalapenoIceSlotMelt || aIceShroomFireSlotMelt)
		mIcebergEventPending = true;
	if (aReacts && aIsMeltPair)
	{
		if (aPrevious.type == ElementType::Ice)
			theDamage = AttributeResolution::ApplyIndependentMultiplier(theDamage, ZombieElementComponent::MeltMultiplier);
		EndEnemyHexElement();
	}
	else if (aJalapenoIceSlotMelt)
	{
		theDamage = AttributeResolution::ApplyIndependentMultiplier(theDamage, ZombieElementComponent::MeltMultiplier);
		ClearElementSlot(FindElementSlot(ElementType::Ice));
	}
	else if (aIceShroomFireSlotMelt && mBoard)
	{
		mBoard->AddElementMist(mBoard->PixelToGridXKeepOnBoard(mX + mWidth / 2, mY), mRow);
		ClearElementSlot(FindElementSlot(ElementType::Fire));
	}
	const bool aCanApplyHitChill = !TestBit(theDamageFlags, static_cast<int>(DamageFlags::DAMAGE_NO_CHILL));

	theDamage = ApplyEnemyHexDamage(theDamage, aPiercingOrSplash, aIsExplosion, aApplyGlobalDr);
	if (theDamage <= 0)
		return false;
	if (aCritical && theProjectile && theProjectile->IsBarragePea())
	{
		theProjectile->DamageGroundArmorInPeaShockwave(this, theDamage);
		aPeaShockwaveArmorSettled = true;
	}
	int aDamageRemaining = theDamage;
	const bool aPlantAttack = mBoard && !mMindControlled &&
		TestBit(theDamageFlags, static_cast<int>(DamageFlags::DAMAGE_PLANT_ATTACK));
	bool aHitArmor = false;

	if (aFlying)
	{
		const bool aSpikePop = !aPyroTick && (theSource == SEED_CACTUS || theSource == SEED_CATTAIL) &&
			mZombiePhase == ZombiePhase::PHASE_BALLOON_FLYING && mFlyingHealth > 0 && aDamageRemaining >= mFlyingHealth;
		if (aSpikePop && mBoard->mPlantRow[mRow] == PlantRowType::PLANTROW_POOL)
			RecordStarKill(theSource, theOwnerPlayerId);
		aDamageRemaining = TakeFlyingDamage(aDamageRemaining, theDamageFlags);
		RecordRelayDamage(theDamage - aDamageRemaining, theSource, theOwnerPlayerId, theRelayIceSequence,
			false, TestBit(theDamageFlags, DAMAGE_PYRO_TICK));
		aHitArmor = aDamageRemaining < theDamage;
		if (mDead)
		{
			if (aPlantAttack && aHitArmor)
				mBoard->RecordTapDanceHit(theSourcePlantId);
			if (aCritical)
				aNotifyCritical();
			return false;
		}
		if (aSpikePop)
		{
			const auto aStar = mBoard->ActivePlantStarEffects(theSource, theStarLevelOverride);
			const int aFallDamage = theSource == SEED_CACTUS ? aStar.cactusFallDamage : aStar.cattailFallDamage;
			if (aFallDamage > 0)
			{
				const int aFallHit = theProjectile && theProjectile->mSourceStatsCaptured
					? AttributeResolution::ResolveAdditiveValue(aFallDamage, 0.0,
						(theProjectile->mSourceDamageBonusPercent + theSourceBonusPercent + aStar.damagePercent +
							mBoard->PlantTargetDamageBonusPercent(this, theDamageFlags)) / 100.0,
						mBoard->SunflowerTrophyDamageMultiplier())
					: mBoard->RelayPlantDamage(aFallDamage, theSource, 1.0, this, theDamageFlags, theSourceBonusPercent, theStarLevelOverride);
				aDamageRemaining += std::min(aFallHit, INT_MAX - aDamageRemaining);
			}
		}
	}
	int aShieldBreakFreezePercent = 0;
	if (aDamageRemaining > 0 && mShieldType != ShieldType::SHIELDTYPE_NONE && !aBypassesShield)
	{
		const bool aHadShieldHealth = mShieldHealth > 0;
		const int aHealthBeforeShield = mShieldHealth;
		aDamageRemaining = TakeShieldDamage(aDamageRemaining, theDamageFlags);
		RecordRelayDamage(aHealthBeforeShield - mShieldHealth, theSource, theOwnerPlayerId, theRelayIceSequence);
		if (mShieldType == SHIELDTYPE_DOOR && mShieldHealth < aHealthBeforeShield && theProjectile &&
			theProjectile->CanReflectFromDoor(*this))
		{
			const int aThreshold = ActiveGameConfig::Int("zombie_mechanics.iron_door.hits_per_reflection", 7, 1, 1000);
			if (++mDoorReflectionHits >= aThreshold)
			{
				mDoorReflectionHits = 0;
				theProjectile->ReflectFromDoor(*this);
			}
		}
		aHitArmor |= aHadShieldHealth;
		if (aHadShieldHealth && mShieldType == ShieldType::SHIELDTYPE_NONE &&
			TestBit(theDamageFlags, static_cast<int>(DamageFlags::DAMAGE_FREEZE_ON_SHIELD_BREAK)))
		{
			aShieldBreakFreezePercent = RelayPerkNumber("snow-pea-icebreaker", "shieldBreakFreezePercent", 40, 0, 100);
		}
		if (aHitsShieldAndBody)
		{
			aDamageRemaining = theDamage;
		}
	}
	const bool aReachedTarget = aDamageRemaining > 0;
	if (anIceHit && aReachedTarget)
		ExtinguishExplorer();
	// External shields can stop the hit. Helmets protect the body but do not block the mark.
	if (aFinalExecution && aReachedTarget)
		mDeathMarks = std::min(mDeathMarks + RelayPerkNumber("final-execution", "thresholdPercentPerMark", 1, 0, 100), DeathMarkThresholdCap());
	const double aProjScale = theProjectile ? MeteorShowerSideTable::ControlAndElementScale(mBoard, theProjectile) : 1.0;
	if (anIceHit && aReachedTarget && !(aReacts && aPrevious.type == ElementType::Ice) && aCanApplyHitChill)
	{
		const double aChillScale = theChillDurationRatio * aProjScale;
		if (theIceTrapChill)
			ApplyChill(true);
		else if (aChillScale >= 0.9999)
			ApplyChill(false);
		else if (const int aChillTicks = MeteorShowerSideTable::ComputeScaledControlTicks(1000, aChillScale); aChillTicks > 0)
			ApplyChillForTicks(aChillTicks);
	}

	const int aDamageBeforeHelms = aDamageRemaining;
	aDamageRemaining = TakeHelmetLayersDamage(aDamageRemaining, theDamageFlags, theSource, theOwnerPlayerId, theRelayIceSequence);
	aHitArmor |= aDamageRemaining < aDamageBeforeHelms;
	if (aPlantAttack && (aHitArmor || aDamageRemaining > 0))
		mBoard->RecordTapDanceHit(theSourcePlantId);
	if (aDamageRemaining > 0)
	{
		TakeBodyDamage(aDamageRemaining, theDamageFlags, theSource, theOwnerPlayerId, theSourcePlantId, theRelayIceSequence,
			false, aFinalExecution, theDamageTag, theProjectile);
	}
	bool aNewFreeze = false;
	if (aReacts)
	{
		if (aIsMeltPair)
			ResolveElementReaction(aPrevious, anElement, theSource, theOwnerPlayerId, aBurnCarry);
		else if (TryTriggerReactionPair(aPrevious.type, anElement, anElement, false, theSource, theOwnerPlayerId, theReactionOrigin))
		{
			if (aPrevious.type == ElementType::Fire)
				EndEnemyHexElement();
		}
	}
	if (mElementReactions.mShockedVulnTimer > 0 && aReachedTarget && (anElement == ElementType::Ice || anElement == ElementType::Fire) &&
		!(aReacts && aPrevious.type == ElementType::Fire && anElement == ElementType::Ice))
		TryTriggerReactionPair(ElementType::Shock, anElement, anElement, false, theSource, theOwnerPlayerId);

	const double anEffectiveElemRatio = theElementBuildupRatio * aProjScale;
	if (anIceHit && (aReachedTarget || aShieldBreakFreezePercent > 0) && !theIceTrapChill && !aIceShroomFireSlotMelt)
		aNewFreeze = AddElement(ElementType::Ice, (aReachedTarget ? theFreezeBuildupPercent : 0) + aShieldBreakFreezePercent,
			theSource, theOwnerPlayerId, false, false, ZOMBIEID_NULL, anEffectiveElemRatio, true, anIceDuration);
	else if (aReachedTarget && (anElement == ElementType::Fire || anElement == ElementType::Poison || anElement == ElementType::Shock) && !aJalapenoIceSlotMelt && !(aReacts && aIsMeltPair && aPrevious.type == ElementType::Ice))
		AddElement(anElement, theElementBuildupPercent, theSource, theOwnerPlayerId,
			anElement == ElementType::Poison, false, theReactionOrigin, anEffectiveElemRatio);
	if (!anIceHit && aShieldBreakFreezePercent > 0)
		aNewFreeze = AddElement(ElementType::Ice, aShieldBreakFreezePercent, theSource, theOwnerPlayerId);
	if (aCritical)
		aNotifyCritical();
	return aNewFreeze;
}

int Zombie::TakeHelmetLayersDamage(int theDamage, unsigned int theFlags, SeedType theSource,
	int theOwnerPlayerId, uint64_t theRelayIceSequence, bool theDelayedElement)
{
	if (theDamage <= 0 || TestBit(theFlags, DAMAGE_BYPASSES_HELM))
		return theDamage;

	int aRemaining = theDamage;
	if (mExtraHelmHealth > 0)
	{
		const int aHealthBefore = mExtraHelmHealth;
		aRemaining = TakeExtraHelmDamage(theDamage, theFlags);
		RecordRelayDamage(aHealthBefore - mExtraHelmHealth, theSource, theOwnerPlayerId, theRelayIceSequence,
			theDelayedElement, TestBit(theFlags, DAMAGE_PYRO_TICK));
	}
	if (aRemaining > 0 && mHelmType != HELMTYPE_NONE)
	{
		const int aHealthBefore = mHelmHealth;
		aRemaining = TakeHelmDamage(aRemaining, theFlags);
		RecordRelayDamage(aHealthBefore - mHelmHealth, theSource, theOwnerPlayerId, theRelayIceSequence,
			theDelayedElement, TestBit(theFlags, DAMAGE_PYRO_TICK));
	}
	return aRemaining;
}

void Zombie::RecordRelayDamage(int theDamage, SeedType theSource, int theOwnerPlayerId,
	uint64_t theRelayIceSequence, bool theDelayedBurn, bool thePyroTick)
{
	if (theDamage <= 0 || theSource == SEED_NONE || mMindControlled || !mBoard || !mApp->IsRelayRoomMatch())
		return;
	if (mBoard->IsLocalPlantOwner(theOwnerPlayerId))
		mApp->mRelay->RecordZombieDamage(static_cast<uint32_t>(theDamage));
	else if (theDelayedBurn || thePyroTick)
		mApp->mRelay->RecordTransferredElementDamage(mBoard->ZombieGetID(this), theSource, theOwnerPlayerId,
			static_cast<uint32_t>(theDamage), thePyroTick);
	else if (theRelayIceSequence != 0)
		mApp->mRelay->RecordRemoteIceDamage(theOwnerPlayerId, theRelayIceSequence, static_cast<uint32_t>(theDamage));
}

bool Zombie::BonkUppercutReady()
{
	if (IsVaseDropTarget() || mIsBlindBox || !mHasHead || mBodyHealth <= 0 || mBodyHealth >= mBodyMaxHealth ||
		mShieldHealth > 0 || mExtraHelmHealth > 0 || mHelmHealth > 0) return false;
	return int64_t{mBodyHealth} * 100 <= int64_t{mBodyMaxHealth} *
		ActiveGameConfig::Int("bonkchoy.uppercut_health_percent", 35, 0, 100);
}

void Zombie::AwardBonkEnergy()
{
	if (mBonkAssists.empty() || !mBoard || mMindControlled || IsVaseDropTarget() || mIsBlindBox) return;
	const int base = IsEliteOrGiant() ? ActiveGameConfig::Int("bonkchoy.elite_energy", 30, 0, 100)
		: ActiveGameConfig::Int("bonkchoy.energy", 15, 0, 100);
	const int percent = mZombieType == ZOMBIE_IMP || mZombieType == ZOMBIE_BACKUP_DANCER
		? ActiveGameConfig::Int("bonkchoy.summon_percent", 50, 0, 100) : 100;
	for (auto mark : mBonkAssists)
	{
		auto* plant = mBoard->mPlants.DataArrayTryToGet(static_cast<unsigned>(mark.plant));
		if (!plant || plant->mDead || plant->mSquished || plant->mSeedType != SEED_BONKCHOY || plant->BonkActive()) continue;
		LawnApp::PlantOwnerScope owner(*mApp, mBoard->SnowPlantOwner(plant));
		LawnApp::CoopOperatorScope op(*mApp, plant->mCoopOperator);
		const int gain = (base * percent * (100 + plant->ActiveStarEffects().bonkEnergyPercent) + 50) / 100;
		plant->mBonkEnergy = std::min(10000, plant->mBonkEnergy + gain);
	}
	mBonkAssists.clear();
}

void Zombie::UpdateBonkEffects()
{
	if (IsDeadOrDying() || mMindControlled) return;
	if (!mBonkAssists.empty())
		std::erase_if(mBonkAssists, [](BonkAssist& mark) { return --mark.ticks <= 0; });
	if (mBonkBleed <= 0 || mHasHead || mBodyHealth <= 0) return;
	const int drain = (mBodyHealth + mBonkBleed - 1) / mBonkBleed;
	--mBonkBleed;
	LawnApp::CoopOperatorScope op(*mApp, mBonkOperator);
	// Bleeding is individual health loss, never redirect it to backup dancers.
	TakeBodyDamage(drain, (1U << DAMAGE_DOESNT_CAUSE_FLASH) | (1U << DAMAGE_DANCER_SHARE), SEED_BONKCHOY, mBonkOwner);
}

void Zombie::RecordStarKill(SeedType theSource, int theOwnerPlayerId)
{
	if (IsVaseDropTarget()) return;
	if (!mDead) AwardBonkEnergy();
	if (theSource == SEED_NONE && !mHasHead && mBonkOwner >= 0)
	{
		LawnApp::CoopOperatorScope op(*mApp, mBonkOperator);
		RecordStarKill(SEED_BONKCHOY, mBonkOwner);
		return;
	}
	// mDead guard: kelp/chomper kill paths can run twice for the same zombie.
	if (theSource == SEED_NONE || !mBoard || mDead || mApp->IsIZombieLevel())
		return;
	if (theOwnerPlayerId < 0 && mApp->mPlantCombatOwner > 0)
		theOwnerPlayerId = mApp->mPlantCombatOwner;
	if (!mBoard->IsLocalPlantOwner(theOwnerPlayerId))
	{
		if (mBoard->HasSnowSkating() && mHasHead && !IsDeadOrDying())
			mBoard->ReportRelayCharmKill(this, theOwnerPlayerId);
		return;
	}
	if (mHasHead && !IsDeadOrDying())
		mBoard->ReportRelayKill(this);
	mApp->RecordPlantStat(theSource, PlantStarStat::ZombiesKilled, 1);
}

float Zombie::GetPosYBasedOnRow(int theRow)
{
	if (!IsOnBoard())
		return 0.0f;

	if (IsOnHighGround())
	{
		if (mAltitude < HIGH_GROUND_HEIGHT)
		{
			mZombieHeight = ZombieHeight::HEIGHT_UP_TO_HIGH_GROUND;
		}
		mOnHighGround = true;
	}

	float aPosY = mBoard->GetPosYBasedOnRow(mPosX + 40.0f, theRow) - 30.0f;
	if (mZombieType == ZombieType::ZOMBIE_BALLOON)
	{
		aPosY -= 30.0f;
	}
	else if (mZombieType == ZombieType::ZOMBIE_POGO)
	{
		aPosY -= 16.0f;
	}

	return aPosY;
}

Zombie::~Zombie()
{
	AttachmentDie(mAttachmentID);
	StopZombieSound();
}

bool Zombie::IsSandstormFlying() const { return EgyptSandstormSystem::Flying(*this); }

bool Zombie::CanBeChilled()
{
	if (IsSandstormFlying()) return false;
	if (mZombieType == ZombieType::ZOMBIE_ZAMBONI || mZombieType == ZombieType::ZOMBIE_PUPPETEER || IsBobsledTeamWithSled())
		return false;

	if (IsDeadOrDying() || !mHasHead)
		return false;

	if (mZombiePhase == ZombiePhase::PHASE_DIGGER_TUNNELING ||
		mZombiePhase == ZombiePhase::PHASE_DIGGER_RISING ||
		mZombiePhase == ZombiePhase::PHASE_DIGGER_TUNNELING_PAUSE_WITHOUT_AXE ||
		mZombiePhase == ZombiePhase::PHASE_DIGGER_RISE_WITHOUT_AXE ||
		mZombiePhase == ZombiePhase::PHASE_RISING_FROM_GRAVE ||
		mZombiePhase == ZombiePhase::PHASE_DANCER_RISING)
		return false;

	if (mMindControlled)
		return false;

	return
		mZombieType != ZombieType::ZOMBIE_BOSS ||
		mZombiePhase == ZombiePhase::PHASE_BOSS_HEAD_IDLE_BEFORE_SPIT ||
		mZombiePhase == ZombiePhase::PHASE_BOSS_HEAD_IDLE_AFTER_SPIT ||
		mZombiePhase == ZombiePhase::PHASE_BOSS_HEAD_SPIT;
}

bool Zombie::CanBeFrozen()
{
	if (HasEnemyHex(EnemyHex::UnyieldingMarch) || !CanBeChilled())
		return false;

	if (mZombiePhase == ZombiePhase::PHASE_POLEVAULTER_IN_VAULT ||
		mZombiePhase == ZombiePhase::PHASE_JACK_IN_THE_BOX_POPPING ||
		mZombiePhase == ZombiePhase::PHASE_DOLPHIN_INTO_POOL ||
		mZombiePhase == ZombiePhase::PHASE_DOLPHIN_IN_JUMP ||
		mZombiePhase == ZombiePhase::PHASE_SNORKEL_INTO_POOL ||
		IsFlying() ||
		mZombiePhase == ZombiePhase::PHASE_IMP_GETTING_THROWN ||
		mZombiePhase == ZombiePhase::PHASE_IMP_LANDING ||
		mZombiePhase == ZombiePhase::PHASE_BOBSLED_CRASHING ||
		mZombiePhase == ZombiePhase::PHASE_SQUASH_RISING ||
		mZombiePhase == ZombiePhase::PHASE_SQUASH_FALLING ||
		mZombiePhase == ZombiePhase::PHASE_SQUASH_DONE_FALLING ||
		IsBouncingPogo())
		return false;

	return mZombieType != ZombieType::ZOMBIE_BUNGEE || mZombiePhase == ZombiePhase::PHASE_BUNGEE_AT_BOTTOM;
}

bool Zombie::CanHitVaseDrop(unsigned int theRangeFlags) const
{
	return IsVaseDropTarget() && !mDead &&
		TestBit(theRangeFlags, static_cast<int>(DamageRangeFlags::DAMAGES_GROUND)) &&
		!TestBit(theRangeFlags, static_cast<int>(DamageRangeFlags::DAMAGES_ONLY_MINDCONTROLLED));
}

bool Zombie::EffectedByDamage(unsigned int theDamageRangeFlags, bool theIncludeBobsledRiders)
{

	if (const auto* st = PuppeteerSideTable::TryGet(*this);
		st && st->boss && (mApp->mAugmentTestActive || st->network || mFromWave == ZOMBIE_WAVE_PUPPETEER) && !PrototypeVulnerable())
		return false;

	if (mElectricCharred || IsVaseDropTarget() || mThrowMotion == ZombieThrowMotion::Bouncing || mThrowMotion == ZombieThrowMotion::Arriving ||
		(mBoard && mApp->mRelay && mApp->mRelay->IsTransferring(mBoard->ZombieGetID(this))))
		return false;
	if (!TestBit(theDamageRangeFlags, static_cast<int>(DamageRangeFlags::DAMAGES_DYING)) && IsDeadOrDying())
	{
		return false;
	}

	if (TestBit(theDamageRangeFlags, static_cast<int>(DamageRangeFlags::DAMAGES_ONLY_MINDCONTROLLED)))
	{
		if (!mMindControlled)
		{
			return false;
		}
	}
	else if (mMindControlled)
	{
		return false;
	}

	if (mZombieType == ZOMBIE_BUNGEE)
	{
		if (IsPayloadBungee())
		{
			if (!HasPendingBungeePayload())
				return false;
			if (mZombiePhase == PHASE_BUNGEE_DIVING || mZombiePhase == PHASE_BUNGEE_DIVING_SCREAMING)
				return TestBit(theDamageRangeFlags, DAMAGES_OFF_GROUND) || TestBit(theDamageRangeFlags, DAMAGES_FLYING);
		}
		else if (mZombiePhase != ZombiePhase::PHASE_BUNGEE_AT_BOTTOM && mZombiePhase != ZombiePhase::PHASE_BUNGEE_GRABBING)
		{
			return false;  // bungee zombies can only be hit while staying at the bottom
		}
	}

	if (mZombieHeight == ZombieHeight::HEIGHT_GETTING_BUNGEE_DROPPED)
	{
		return false;  // cannot be hit while being airdropped
	}

	if (mZombieType == ZombieType::ZOMBIE_BOSS)
	{
		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		const bool aRelayBossHeadEnter = mBoard && mBoard->IsRelayZombossStage();
		if (aRelayBossHeadEnter && mZombiePhase == ZombiePhase::PHASE_BOSS_HEAD_ENTER && aBodyReanim->mAnimTime < 0.5f)
		{
			return false;
		}
		if (mZombiePhase == ZombiePhase::PHASE_BOSS_HEAD_LEAVE && aBodyReanim->mAnimTime > 0.5f)
		{
			return false;
		}

		if ((!aRelayBossHeadEnter || mZombiePhase != ZombiePhase::PHASE_BOSS_HEAD_ENTER) &&
			mZombiePhase != ZombiePhase::PHASE_BOSS_HEAD_IDLE_BEFORE_SPIT &&
			mZombiePhase != ZombiePhase::PHASE_BOSS_HEAD_IDLE_AFTER_SPIT &&
			mZombiePhase != ZombiePhase::PHASE_BOSS_HEAD_SPIT)
		{
			return false;  // the boss can only be hit while its head is down
		}
	}

	if (!theIncludeBobsledRiders && mZombieType == ZombieType::ZOMBIE_BOBSLED && GetBobsledPosition() > 0)
	{
		return false;  // while the bobsled exists, only the lead zombie can be hit
	}

	if (mZombiePhase == ZombiePhase::PHASE_POLEVAULTER_IN_VAULT ||
		mZombiePhase == ZombiePhase::PHASE_IMP_GETTING_THROWN ||
		mZombiePhase == ZombiePhase::PHASE_DIGGER_RISING ||
		mZombiePhase == ZombiePhase::PHASE_DIGGER_TUNNELING_PAUSE_WITHOUT_AXE ||
		mZombiePhase == ZombiePhase::PHASE_DIGGER_RISE_WITHOUT_AXE ||
		mZombiePhase == ZombiePhase::PHASE_DOLPHIN_INTO_POOL ||
		mZombiePhase == ZombiePhase::PHASE_DOLPHIN_IN_JUMP ||
		mZombiePhase == ZombiePhase::PHASE_SNORKEL_INTO_POOL ||
		mZombiePhase == ZombiePhase::PHASE_BALLOON_POPPING ||
		mZombiePhase == ZombiePhase::PHASE_RISING_FROM_GRAVE ||
		mZombiePhase == ZombiePhase::PHASE_BOBSLED_CRASHING ||
		mZombiePhase == ZombiePhase::PHASE_DANCER_RISING)
	{
		return TestBit(theDamageRangeFlags, static_cast<int>(DamageRangeFlags::DAMAGES_OFF_GROUND));
	}

	if (mZombieType != ZombieType::ZOMBIE_BOBSLED && GetZombieRect().mX > WIDE_BOARD_WIDTH &&
		!EgyptSandstormSystem::TargetableAtEdge(*this))
	{
		return false;  // off-board zombies cannot be hit, except the bobsled team
	}

	bool submerged = mZombieType == ZombieType::ZOMBIE_SNORKEL && mInPool && !mIsEating;
	if (TestBit(theDamageRangeFlags, static_cast<int>(DamageRangeFlags::DAMAGES_SUBMERGED)) && submerged)
	{
		return true;
	}

	bool underground = mZombiePhase == ZombiePhase::PHASE_DIGGER_TUNNELING;
	if (TestBit(theDamageRangeFlags, static_cast<int>(DamageRangeFlags::DAMAGES_UNDERGROUND)) && underground)
	{
		return true;
	}

	if (TestBit(theDamageRangeFlags, static_cast<int>(DamageRangeFlags::DAMAGES_FLYING)) && IsFlying())
	{
		return true;
	}

	return TestBit(theDamageRangeFlags, static_cast<int>(DamageRangeFlags::DAMAGES_GROUND)) && !IsFlying() && !submerged && !underground;
}

void Zombie::SetRow(int theRow)
{
	PVZP_ASSERT(theRow >= 0 && theRow <= MAX_GRID_SIZE_Y);

	const int prevRow = mRow;
	mRow = theRow;
	if (mZombieType == ZOMBIE_TOMB_RAISER && theRow != prevRow && TombRaiserSideTable::IsCasting(*this))
	{
		TombRaiserSideTable::CancelCast(*this);
		if (!IsDeadOrDying() && !mIsEating && mHasHead && mBodyHealth > 0)
			StartWalkAnim(10);
	}
	if (UsesLayeredArmor() && mShieldHealth > 0 && mBoard &&
		theRow < MAX_GRID_SIZE_Y && mBoard->mPlantRow[theRow] == PLANTROW_POOL)
		DetachShield();
	mRenderOrder = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_ZOMBIE, mRow, 4);
}

void Zombie::RiseFromGrave(int theCol, int theRow)
{
	PVZP_ASSERT(mZombiePhase == ZombiePhase::PHASE_ZOMBIE_NORMAL);

	mPosX = mBoard->GridToPixelX(theCol, mRow) - 25;
	mPosY = GetPosYBasedOnRow(theRow);
	SetRow(theRow);
	mX = static_cast<int>(mPosX);
	mY = static_cast<int>(mPosY);
	mAltitude = CLIP_HEIGHT_OFF;
	mZombiePhase = ZombiePhase::PHASE_RISING_FROM_GRAVE;
	mPhaseCounter = 150;

	if (mBoard->IsPoolSquare(theCol, theRow))
	{
		mAltitude = -150.0f;
		mInPool = true;
		mPhaseCounter = 50;
		mZombieHeight = ZombieHeight::HEIGHT_ZOMBIE_NORMAL;

		StartWalkAnim(0);
		ReanimIgnoreClipRect("Zombie_duckytube", false);
		ReanimIgnoreClipRect("Zombie_whitewater", false);
		ReanimIgnoreClipRect("Zombie_outerarm_hand", false);
		ReanimIgnoreClipRect("Zombie_innerarm3", false);

		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		PvzpParticleSystem* aParticle = mApp->AddPvzpParticle(0.0f, 0.0f, 0, ParticleEffect::PARTICLE_ZOMBIE_SEAWEED);
		OverrideParticleScale(aParticle);

		if (mZombieType == ZombieType::ZOMBIE_TRAFFIC_CONE && aParticle)
		{
			aBodyReanim->AttachParticleToTrack("anim_cone", aParticle, 37.0f, 20.0f);
		}
		else if (mZombieType == ZombieType::ZOMBIE_PAIL && aParticle)
		{
			aBodyReanim->AttachParticleToTrack("anim_bucket", aParticle, 37.0f, 20.0f);
		}
		else if (aParticle)
		{
			aBodyReanim->AttachParticleToTrack("anim_head1", aParticle, 30.0f, 20.0f);
		}

		PvzpParticleSystem* aParticle2 = mApp->AddPvzpParticle(0.0f, 0.0f, 0, ParticleEffect::PARTICLE_ZOMBIE_SEAWEED);
		if (aParticle2)
		{
			OverrideParticleScale(aParticle2);
			aBodyReanim->AttachParticleToTrack("Zombie_outerarm_upper", aParticle2, 5.0f, 5.0f);
		}

		PvzpParticleSystem* aParticle3 = mApp->AddPvzpParticle(0.0f, 0.0f, 0, ParticleEffect::PARTICLE_ZOMBIE_SEAWEED);
		if (aParticle3)
		{
			OverrideParticleScale(aParticle3);
			aBodyReanim->AttachParticleToTrack("Zombie_duckytube", aParticle3, 77.0f, 20.0f);
		}

		PoolSplash(false);
	}
	else
	{
		int aParticleX = mPosX + 60;
		int aParticleY = mPosY + 110;
		if (IsOnHighGround())
		{
			aParticleY -= HIGH_GROUND_HEIGHT;
		}

		int aRenderOrder = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_PARTICLE, theRow, 0);
		if (mApp->IsWhackAZombieLevel())
		{
			mApp->PlayFoley(FoleyType::FOLEY_DIRT_RISE);
			mApp->AddPvzpParticle(aParticleX, aParticleY, aRenderOrder, ParticleEffect::PARTICLE_WHACK_A_ZOMBIE_RISE);
		}
		else
		{
			mApp->PlayFoley(FoleyType::FOLEY_GRAVESTONE_RUMBLE);
			mApp->AddPvzpParticle(aParticleX, aParticleY, aRenderOrder, ParticleEffect::PARTICLE_ZOMBIE_RISE);
		}
	}
}

bool Zombie::IsZombotany(ZombieType theZombieType)
{
	return
		theZombieType == ZombieType::ZOMBIE_PEA_HEAD ||
		theZombieType == ZombieType::ZOMBIE_WALLNUT_HEAD ||
		theZombieType == ZombieType::ZOMBIE_TALLNUT_HEAD ||
		theZombieType == ZombieType::ZOMBIE_JALAPENO_HEAD ||
		theZombieType == ZombieType::ZOMBIE_GATLING_HEAD ||
		theZombieType == ZombieType::ZOMBIE_SQUASH_HEAD;
}

bool Zombie::ZombieTypeCanGoInPool(ZombieType theZombieType)
{
	return
		theZombieType == ZombieType::ZOMBIE_NORMAL ||
		theZombieType == ZombieType::ZOMBIE_DUCKY_TUBE ||
		theZombieType == ZombieType::ZOMBIE_TRAFFIC_CONE ||
		theZombieType == ZombieType::ZOMBIE_PAIL ||
		theZombieType == ZombieType::ZOMBIE_FLAG ||
		theZombieType == ZombieType::ZOMBIE_SNORKEL ||
		theZombieType == ZombieType::ZOMBIE_DOLPHIN_RIDER ||
		theZombieType == ZombieType::ZOMBIE_PEA_HEAD ||
		theZombieType == ZombieType::ZOMBIE_WALLNUT_HEAD ||
		theZombieType == ZombieType::ZOMBIE_JALAPENO_HEAD ||
		theZombieType == ZombieType::ZOMBIE_GATLING_HEAD ||
		theZombieType == ZombieType::ZOMBIE_TALLNUT_HEAD;
}

bool Zombie::ZombieTypeCanGoOnHighGround(ZombieType theZombieType)
{
	return theZombieType != ZombieType::ZOMBIE_ZAMBONI && theZombieType != ZombieType::ZOMBIE_BOBSLED;
}

Rect Zombie::GetZombieRect()
{
	Rect aZombieRect = mZombieRect;
	if (IsVaseDropTarget())
	{
		aZombieRect.Offset(mX, mY);
		return aZombieRect;
	}
	if (IsWalkingBackwards())
	{
		aZombieRect.mX = mWidth - aZombieRect.mX - aZombieRect.mWidth;
	}

	ZombieDrawPosition aDrawPos;
	GetDrawPos(aDrawPos);
	aZombieRect.Offset(mX, mY + aDrawPos.mBodyY);
	if (aDrawPos.mClipHeight > CLIP_HEIGHT_LIMIT)
	{
		aZombieRect.mHeight -= aDrawPos.mClipHeight;
		aZombieRect.mHeight = std::max(aZombieRect.mHeight, 0);
	}

	return aZombieRect;
}

Rect Zombie::GetZombieAttackRect()
{
	Rect aAttackRect = mZombieAttackRect;
	if (mZombiePhase == ZombiePhase::PHASE_POLEVAULTER_IN_VAULT || mZombiePhase == ZombiePhase::PHASE_DOLPHIN_IN_JUMP)
	{
		aAttackRect = Rect(-40, 0, 100, 115);
	}

	if (IsWalkingBackwards())
	{
		aAttackRect.mX = mWidth - aAttackRect.mX - aAttackRect.mWidth;
	}

	ZombieDrawPosition aDrawPos;
	GetDrawPos(aDrawPos);
	aAttackRect.Offset(mX, mY + aDrawPos.mBodyY);
	if (aDrawPos.mClipHeight > CLIP_HEIGHT_LIMIT)
	{
		aAttackRect.mHeight -= aDrawPos.mClipHeight;
	}

	return aAttackRect;
}

PvzpParticleSystem* Zombie::AddAttachedParticle(int thePosX, int thePosY, ParticleEffect theEffect)
{
	if (mDead)
		return nullptr;

	if (IsFullOfAttachments(mAttachmentID))
		return nullptr;

	PvzpParticleSystem* aParticle = mApp->AddPvzpParticle(mX + thePosX, mY + thePosY, 0, theEffect);
	if (aParticle)
	{
		AttachParticle(mAttachmentID, aParticle, thePosX, thePosY);
	}

	return aParticle;
}

Reanimation* Zombie::AddAttachedReanim(int thePosX, int thePosY, ReanimationType theReanimType)
{
	if (mDead)
		return nullptr;

	Reanimation* aReanim = mApp->AddReanimation(mX + thePosX, mY + thePosY, 0, theReanimType);
	if (aReanim)
	{
		AttachReanim(mAttachmentID, aReanim, thePosX, thePosY);
	}

	return aReanim;
}

void Zombie::RemoveIceTrap()
{
	mIceTrapCounter = 0;
	if (mElement.IsActive(ElementType::Ice))
		EndEnemyHexElement();
	mHasIceShroomAftershock = false;
	if (mZombieType == ZombieType::ZOMBIE_BALLOON)
	{
		BalloonPropellerHatSpin(true);
	}

	UpdateAnimSpeed();
	StartZombieSound();
}

bool Zombie::CanReceiveMushroomDamage(bool theCanFreezeJack)
{
	(void)theCanFreezeJack;
	return !IsDeadOrDying() && mZombiePhase != PHASE_JACK_IN_THE_BOX_POPPING &&
		!(mApp->mRelay && mApp->mRelay->IsTransferring(mBoard->ZombieGetID(this))) && EffectedByDamage(127U);
}

int Zombie::IceShroomFreezeDuration()
{
	const bool aSlowed = IsMovingAtChilledSpeed() || kelpSlowTimer > 0 || spikeSlowTimer > 0 || mElement.mistSlowTicks > 0;
	return ActiveGameConfig::Int(aSlowed ? "ice_shroom.chilled_freeze_ticks" : "ice_shroom.freeze_ticks",
		aSlowed ? 300 : 450, 1, ZombieElementComponent::MaxIceShroomFreezeDuration);
}

bool Zombie::HitIceTrap(int theBaseDamage, int theFlatDamage, int theOwnerPlayerId, int64_t theDamageBonusPercent,
	bool theAftershock, int theFreezeBuildupPercent, uint64_t theRelayIceSequence, int theSourcePlantId)
{
	if (mZombiePhase == PHASE_JACK_IN_THE_BOX_POPPING || !CanReceiveMushroomDamage(false))
		return false;

	constexpr unsigned int aDamageFlags = (1U << DamageFlags::DAMAGE_BYPASSES_SHIELD) |
		(1U << DamageFlags::DAMAGE_FREEZE) | (1U << DamageFlags::DAMAGE_PLANT_DIRECT) |
		(1U << DamageFlags::DAMAGE_CAN_PLANT_CRIT);
	const auto aBonus = theDamageBonusPercent + mBoard->PlantTargetDamageBonusPercent(this, aDamageFlags);
	const int aDamage = AttributeResolution::ResolveAdditiveValue(theBaseDamage, theFlatDamage, aBonus / 100.0,
		mBoard ? mBoard->SunflowerTrophyDamageMultiplier() : 1.0);
	const bool aReaction = mElement.IsActive(ElementType::Fire) ||
		(FindElementSlot(ElementType::Fire) >= 0 && mElementSlots[FindElementSlot(ElementType::Fire)].mGauge >= 35.0f);
	const int aFreezeTicks = IceShroomFreezeDuration();
	TakeDamage(aDamage, aDamageFlags, SEED_ICESHROOM, DamageTag::Normal,
		theOwnerPlayerId, 0, theFreezeBuildupPercent, -1, 0, true, theSourcePlantId, theRelayIceSequence);
	const bool aNewFreeze = !aReaction && !mInPool && CanBeFrozen() && !mIceTrapCounter;
	if (aNewFreeze)
	{
		StartTimedFreeze(aFreezeTicks);
		if (mIceTrapCounter > 0 && mElement.IsActive(ElementType::Ice))
		{
			mElement.triggerPlant = SEED_ICESHROOM;
			mElement.frostbite = false;
		}
	}
	if (aNewFreeze && theAftershock && mIceTrapCounter > 0 && !IsDeadOrDying())
		MarkIceShroomAftershock(theOwnerPlayerId, theDamageBonusPercent, theRelayIceSequence);
	return aNewFreeze && mIceTrapCounter > 0;
}

void Zombie::MarkIceShroomAftershock(int theOwnerPlayerId, int64_t theDamageBonusPercent, uint64_t theRelayIceSequence)
{
	mHasIceShroomAftershock = true;
	mIceShroomOwnerPlayerId = theOwnerPlayerId;
	mIceShroomCoopOperator = static_cast<uint8_t>(mApp->mCoopOperator);
	mIceShroomDamageBonusPercent = theDamageBonusPercent;
	mIceShroomRelaySequence = theRelayIceSequence;
}

bool Zombie::IsTangleKelpTarget()
{
	if (mZombieHeight == ZombieHeight::HEIGHT_DRAGGED_UNDER)
		return true;

	for (Plant* aPlant : mBoard->mPlants)
	{
		if (aPlant->mDead)
			continue;
		if (aPlant->mSeedType == SeedType::SEED_TANGLEKELP &&
			(aPlant->mTargetZombieID == mBoard->ZombieGetID(this) || aPlant->mKelpSecondTargetID == mBoard->ZombieGetID(this)))
		{
			return true;
		}
	}

	return false;
}

bool Zombie::ResistsInstantKill() const
{
	return mInstantKillImmune || mZombieType == ZombieType::ZOMBIE_BOSS ||
		mZombieType == ZombieType::ZOMBIE_PUPPETEER || mZombieType == ZombieType::ZOMBIE_PUPPET;
}

bool Zombie::IsSquashTarget(Plant* theExcept)
{
	ZombieID anId = mBoard->ZombieGetID(this);

	for (Plant* aPlant : mBoard->mPlants)
	{
		if (aPlant->mDead)
			continue;
		if (aPlant != theExcept && aPlant->mSeedType == SeedType::SEED_SQUASH && aPlant->mTargetZombieID == anId)
		{
			return true;
		}
	}

	return false;
}

bool Zombie::IsFireResistant()
{
	return
		mZombieType == ZombieType::ZOMBIE_CATAPULT ||
		mZombieType == ZombieType::ZOMBIE_ZAMBONI ||
		mShieldType == ShieldType::SHIELDTYPE_DOOR ||
		mShieldType == ShieldType::SHIELDTYPE_LADDER;
}

void Zombie::BalloonPropellerHatSpin(bool theSpinning)
{
	Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
	ReanimatorTrackInstance* aHatTrackInstance = aBodyReanim->GetTrackInstanceByName("hat");
	Reanimation* aPropellerReanim = FindReanimAttachment(aHatTrackInstance->mAttachmentID);
	if (aPropellerReanim)
	{
		if (theSpinning)
		{
			aPropellerReanim->mAnimRate = aPropellerReanim->mDefinition->mFPS;
		}
		else
		{
			aPropellerReanim->mAnimRate = 0.0f;
		}
	}
}

void Zombie::RemoveButter()
{
	if (mZombieType == ZombieType::ZOMBIE_BALLOON)
	{
		BalloonPropellerHatSpin(true);
	}

	if (Zombie::IsZombotany(mZombieType))
	{
		Reanimation* aHeadReanim = mApp->ReanimationTryToGet(mSpecialHeadReanimID);
		if (aHeadReanim)
		{
			if (mZombieType == ZombieType::ZOMBIE_PEA_HEAD && aHeadReanim->IsAnimPlaying("anim_shooting"))
			{
				aHeadReanim->mAnimRate = 35.0f;
			}
			else if (mZombieType == ZombieType::ZOMBIE_GATLING_HEAD && aHeadReanim->IsAnimPlaying("anim_shooting"))
			{
				aHeadReanim->mAnimRate = 38.0f;
			}
			else
			{
				aHeadReanim->mAnimRate = 15.0f;
			}
		}
	}

	UpdateAnimSpeed();
	StartZombieSound();
}

bool Zombie::ApplyButter(int theBaseDuration)
{
	if (IsDeadOrDying() || !mHasHead || !CanBeFrozen() || mZombiePhase == PHASE_JACK_IN_THE_BOX_POPPING ||
		(mApp->mRelay && mApp->mRelay->IsTransferring(mBoard->ZombieGetID(this))))
		return false;

	if (mZombieType == ZombieType::ZOMBIE_ZAMBONI || mZombieType == ZombieType::ZOMBIE_BOSS ||
		mZombieType == ZombieType::ZOMBIE_PUPPETEER || IsTangleKelpTarget() || IsBobsledTeamWithSled() || IsFlying())
		return false;

	if (ZombieCcImmunitySideTable::TryBlockHardCc(*this))
		return false;

	const int aDuration = EnemyHexControlDuration(std::max(1, theBaseDuration));
	mButteredCounter = std::max(mButteredCounter, aDuration);
	Zombie* aZombie = mBoard->ZombieTryToGet(mRelatedZombieID);
	if (aZombie)
	{
		aZombie->mRelatedZombieID = ZombieID::ZOMBIEID_NULL;
		mRelatedZombieID = ZombieID::ZOMBIEID_NULL;
	}

	if (mZombieType == ZombieType::ZOMBIE_POGO)
	{
		mAltitude = 0.0f;
		if (mOnHighGround)
		{
			mAltitude += HIGH_GROUND_HEIGHT;
		}
	}
	else if (mZombieType == ZombieType::ZOMBIE_BALLOON)
	{
		BalloonPropellerHatSpin(false);
	}
	else if (Zombie::IsZombotany(mZombieType))
	{
		Reanimation* aHeadReanim = mApp->ReanimationTryToGet(mSpecialHeadReanimID);
		if (aHeadReanim)
		{
			aHeadReanim->mAnimRate = 0.0f;
		}
	}

	UpdateAnimSpeed();
	StopZombieSound();
	return true;
}

void Zombie::MowDown()
{
	mDeathBoxPending = false;
	mSecondhandArmorMask |= 0x07u;
	SpreadPoisonOnDeath();
	if (mDead || mZombiePhase == ZombiePhase::PHASE_ZOMBIE_MOWERED || mZombieType == ZombieType::ZOMBIE_BOSS ||
		mZombieType == ZombieType::ZOMBIE_PUPPETEER || mZombieType == ZombieType::ZOMBIE_PUPPET)
		return;

	if (mZombieType == ZombieType::ZOMBIE_CATAPULT)
	{
		mApp->AddPvzpParticle(mPosX + 80.0f, mPosY + 60.0f, mRenderOrder + 1, ParticleEffect::PARTICLE_CATAPULT_EXPLOSION);
		mApp->PlayFoley(FoleyType::FOLEY_EXPLOSION);
		DieWithLoot();
		return;
	}

	if (mZombieType == ZombieType::ZOMBIE_ZAMBONI)
	{
		mApp->AddPvzpParticle(mPosX + 80.0f, mPosY + 60.0f, mRenderOrder + 1, ParticleEffect::PARTICLE_ZAMBONI_EXPLOSION);
		mApp->PlayFoley(FoleyType::FOLEY_EXPLOSION);
		DieWithLoot();
		return;
	}

	if (mZombiePhase == ZombiePhase::PHASE_ZOMBIE_DYING ||
		mZombiePhase == ZombiePhase::PHASE_POLEVAULTER_IN_VAULT ||
		mZombiePhase == ZombiePhase::PHASE_RISING_FROM_GRAVE ||
		mZombiePhase == ZombiePhase::PHASE_DANCER_RISING ||
		mZombiePhase == ZombiePhase::PHASE_SNORKEL_INTO_POOL ||
		mZombiePhase == ZombiePhase::PHASE_ZOMBIE_BURNED ||
		mZombieType == ZombieType::ZOMBIE_GARGANTUAR ||
		mZombieType == ZombieType::ZOMBIE_REDEYE_GARGANTUAR ||
		mZombieType == ZombieType::ZOMBIE_BUNGEE ||
		mZombieType == ZombieType::ZOMBIE_DIGGER ||
		mZombieType == ZombieType::ZOMBIE_IMP ||
		mZombieType == ZombieType::ZOMBIE_YETI ||
		mZombieType == ZombieType::ZOMBIE_DOLPHIN_RIDER ||
		IsBobsledTeamWithSled() ||
		IsFlying() ||
		mInPool)
	{
		if (Reanimation* aPuffReanim = mApp->AddReanimation(mPosX - 73.0f, mPosY - 56.0f, mRenderOrder + 2, ReanimationType::REANIM_PUFF))
			aPuffReanim->SetFramesForLayer("anim_puff");
		mApp->AddPvzpParticle(mPosX + 110.0f, mPosY + 0.0f, mRenderOrder + 1, ParticleEffect::PARTICLE_MOWER_CLOUD);

		if (!mInPool)
		{
			DropHead(0U);
			DropArm(0U);
			DropHelm(0U);
			DropShield(0U);
		}

		if (mZombieType == ZombieType::ZOMBIE_YETI && !mMindControlled && mBoard)
			mBoard->ReportRelayKill(this);
		DieWithLoot();
		return;
	}

	ClearDeathStatus();

	DropShield(0U);
	DropHelm(0U);
	if (mZombieType == ZombieType::ZOMBIE_FLAG)
	{
		DropFlag();
	}
	else if (mZombieType == ZombieType::ZOMBIE_POLEVAULTER)
	{
		DropPole();
	}
	else if (mZombieType == ZombieType::ZOMBIE_NEWSPAPER || mZombieType == ZombieType::ZOMBIE_BALLOON)
	{
		DropHead(0U);
	}
	else if (mZombieType == ZombieType::ZOMBIE_POGO)
	{
		DropHead(0U);
		mAltitude = 0.0f;
	}

	Reanimation* aMoweredReanim = mApp->AddReanimation(0.0f, 0.0f, mRenderOrder, ReanimationType::REANIM_LAWN_MOWERED_ZOMBIE);
	if (!aMoweredReanim)
	{
		DieWithLoot();
		return;
	}
	aMoweredReanim->mAnimRate = 8.0f;
	aMoweredReanim->mIsAttachment = false;
	aMoweredReanim->mLoopType = ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD;
	mMoweredReanimID = mApp->ReanimationGetID(aMoweredReanim);
	mZombiePhase = ZombiePhase::PHASE_ZOMBIE_MOWERED;
	DropLoot();
}

void Zombie::RemoveColdEffects()
{
	const bool aWasFrozen = mIceTrapCounter > 0;
	if (mChilledCounter > 0)
	{
		mChilledCounter = 0;
		if (!aWasFrozen)
			UpdateAnimSpeed();
	}
	if (aWasFrozen)
		FinishFreeze();
}

void Zombie::TryTidalKnockback()
{
	if (tidalKnockbackCooldown == 0 && mInPool && TryClampedKnockback(SeaShroomStars::KnockbackPx))
		tidalKnockbackCooldown = SeaShroomStars::KnockbackCooldown;
}

void Zombie::TrySplitRearKnockback()
{
	if (splitRearKnockbackCooldown == 0 && TryClampedKnockback(SplitPeaStars::RearKnockbackPx))
		splitRearKnockbackCooldown = SplitPeaStars::RearKnockbackCooldown;
}

bool Zombie::IsBloverGustTarget()
{
	constexpr unsigned int aGround = 1U << DamageRangeFlags::DAMAGES_GROUND;
	return !mBlowingAway && !IsTangleKelpTarget() && mZombieHeight != ZombieHeight::HEIGHT_FALLING &&
		mZombieHeight != ZombieHeight::HEIGHT_UP_LADDER && mZombieHeight != ZombieHeight::HEIGHT_IN_TO_CHIMNEY &&
		(!IsBouncingPogo() || mAltitude <= (mOnHighGround ? HIGH_GROUND_HEIGHT : 0.0f)) &&
		EffectedByDamage(aGround, true);
}

void Zombie::ApplyRockImpact(bool guaranteed, int bonus)
{
	if (primalControlCooldown || mDead || mIsBlindBox || IsVaseDropTarget() || IsDeadOrDying() ||
		mMindControlled || IsFlying() || mBlowingAway || IsTangleKelpTarget() || IsBobsledTeamWithSled() ||
		mZombieType == ZOMBIE_BOSS || mZombieType == ZOMBIE_ZAMBONI || mZombieType == ZOMBIE_CATAPULT ||
		mZombieType == ZOMBIE_BUNGEE || HasEnemyHex(EnemyHex::UnyieldingMarch) ||
		(mApp->mRelay && mApp->mRelay->IsTransferring(mBoard->ZombieGetID(this)))) return;
	const double chance = AttributeResolution::ResolveChance(
		ActiveGameConfig::Int("primal_peashooter.control_percent", 50, 0, 100) / 100.0, bonus / 100.0);
	if (!guaranteed && Sexy::Rand(10000) >= std::lround(chance * 10000)) return;
	const bool giant = mZombieType == ZOMBIE_GARGANTUAR || mZombieType == ZOMBIE_REDEYE_GARGANTUAR;
	const int distance = giant ? ActiveGameConfig::Int("primal_peashooter.giant_knockback_px", 28, 0, 800)
		: ActiveGameConfig::Int("primal_peashooter.knockback_px", 60, 0, 800);
	primalControlCooldown = ActiveGameConfig::Int("primal_peashooter.control_cooldown_ticks", 200, 1, 60000);
	TryClampedKnockback(static_cast<float>(distance), true);
	ApplyPlantStun(ActiveGameConfig::Int("primal_peashooter.stun_ticks", 50, 0, 6000));
}

bool Zombie::TryClampedKnockback(float theDistance, bool allowGiant)
{
	if (IsSandstormFlying()) return false;
	if (HasEnemyHex(EnemyHex::UnyieldingMarch) || IsVaseDropTarget() || IsDeadOrDying() || mMindControlled || IsFlying() ||
		mZombiePhase == PHASE_JACK_IN_THE_BOX_POPPING ||
		mZombieType == ZombieType::ZOMBIE_BOSS || mZombieType == ZombieType::ZOMBIE_PUPPETEER ||
		mZombieType == ZombieType::ZOMBIE_BUNGEE ||
		mZombieType == ZombieType::ZOMBIE_ZAMBONI || mZombieType == ZombieType::ZOMBIE_CATAPULT ||
		(!allowGiant && (mZombieType == ZOMBIE_GARGANTUAR || mZombieType == ZOMBIE_REDEYE_GARGANTUAR)) ||
		IsBobsledTeamWithSled() || IsTangleKelpTarget() ||
		(mApp->mRelay && mApp->mRelay->IsTransferring(mBoard->ZombieGetID(this))))
		return false;

	const Rect aRect = GetZombieRect();
	const int aRightEdge = std::min(WIDE_BOARD_WIDTH, LAWN_XMIN + MAX_GRID_SIZE_X * LAWN_TILE_WIDTH);
	const float aLimit = static_cast<float>(aRightEdge - (aRect.mX + aRect.mWidth / 2 - mX) - 1);
	const float aDestination = std::min(mPosX + theDistance, aLimit);
	if (aDestination <= mPosX)
		return false;
	ApplyKnockback(aDestination);
	return true;
}

void Zombie::ApplyKnockback(float theDestination)
{
	if (IsSandstormFlying()) return;
	if (HasEnemyHex(EnemyHex::UnyieldingMarch) || mZombiePhase == PHASE_JACK_IN_THE_BOX_POPPING)
		return;
	StopEating();
	if (theDestination != mPosX)
	{
		// Keep the hit position immediate and start the slide from the current visible position.
		mKnockbackDrawOffset = GetKnockbackDrawOffset() + (mPosX - theDestination);
		mKnockbackStartTick = mBoard->mEffectCounter;
	}
	mPosX = theDestination;
	mX = static_cast<int>(mPosX);
	RefreshWaterwayAfterDisplacement();
}

float Zombie::GetKnockbackDrawOffset() const
{
	constexpr uint32_t aDuration = 15;
	if (mKnockbackDrawOffset == 0.0f || !mBoard)
		return 0.0f;
	const auto anAge = mBoard->mEffectCounter - mKnockbackStartTick;
	const float aRemaining = static_cast<float>(aDuration - std::min(anAge, aDuration)) / aDuration;
	return mKnockbackDrawOffset * aRemaining * aRemaining;
}

void Zombie::AddSporeStack(const int (&theDamage)[2][2], SeedType theSource, unsigned int theRangeFlags)
{
	// Stacks persist until the 6th hit detonates or the zombie dies; no decay.
	if (mSporeStacks >= 5)
	{
	mSporeStacks = 0;
	mCorrodedTimer = 0;
	mCorrodeBonusPercent = 0;
	mCorrodeArmorExtraPercent = 0;
		SporeBurst(theDamage, theSource, theRangeFlags);
		return;
	}
	mSporeStacks++;
}

void Zombie::SporeBurst(const int (&theDamage)[2][2], SeedType theSource, unsigned int theRangeFlags)
{
	// 150% is an independent multiplier on the triggering spore's resolved
	// damage, so it inherits the full additive bonus pool of that spore.
	mApp->AddPvzpParticle(mPosX + 20.0f, mPosY + 40.0f, mRenderOrder + 1, ParticleEffect::PARTICLE_PUFF_SPLAT);

	for (const ZombieID anId : mBoard->SnapshotZombieIds())
	{
		Zombie* aZombie = mBoard->ZombieTryToGet(anId);
		if (!aZombie || aZombie->mDead || aZombie->mRow != mRow)
			continue;
		if (!aZombie->EffectedByDamage(theRangeFlags))
			continue;
		if (std::abs(aZombie->mPosX - mPosX) > 40.0f)
			continue;
		// Regular frontal non-piercing damage: secondary armor absorbs first.
		// No Fire tag (no melt/chill clear) and no spore stacks on victims,
		// so dense crowds cannot chain-detonate.
		const int aDamage = theDamage[aZombie->mGarlicWeakTimer > 0][mBoard->PlanternExposureAt(aZombie) > 0];
		aZombie->TakeDamage(AttributeResolution::ApplyIndependentMultiplier(aDamage, 1.5), 0U, theSource);
	}
}

bool Zombie::CanBeHypnotized()
{
	if (mDead || IsDeadOrDying() || mMindControlled)
		return false;
	switch (mZombieType)
	{
	case ZombieType::ZOMBIE_GARGANTUAR:
	case ZombieType::ZOMBIE_REDEYE_GARGANTUAR:
	case ZombieType::ZOMBIE_ZAMBONI:
	case ZombieType::ZOMBIE_CATAPULT:
	case ZombieType::ZOMBIE_BOSS:
	case ZombieType::ZOMBIE_PUPPETEER:
	case ZombieType::ZOMBIE_PUPPET:
	case ZombieType::ZOMBIE_BUNGEE:
		return false;
	default:
		break;
	}
	if (IsFlying())
		return false;
	// Only regular ground-interactive states: no airborne balloon, underground
	// digger, submerged snorkel/dolphin, thrown imp or bungee drop.
	if (mZombiePhase == ZombiePhase::PHASE_DIGGER_TUNNELING ||
		mZombiePhase == ZombiePhase::PHASE_DIGGER_TUNNELING_PAUSE_WITHOUT_AXE ||
		mZombiePhase == ZombiePhase::PHASE_SNORKEL_INTO_POOL ||
		mZombiePhase == ZombiePhase::PHASE_SNORKEL_WALKING_IN_POOL ||
		mZombiePhase == ZombiePhase::PHASE_DOLPHIN_INTO_POOL ||
		mZombiePhase == ZombiePhase::PHASE_DOLPHIN_WALKING_IN_POOL ||
		mZombiePhase == ZombiePhase::PHASE_IMP_GETTING_THROWN ||
		mZombieHeight == ZombieHeight::HEIGHT_GETTING_BUNGEE_DROPPED)
		return false;
	return true;
}

void Zombie::ApplyHypnoStarSnapshot(int theHealthPercent, int theDamagePercent, int theOwnerPlayerId, bool theCanSpread)
{
	mHypnoHealthPercent = theHealthPercent;
	mHypnoDamagePercent = theDamagePercent;
	mHypnoOwnerPlayerId = theOwnerPlayerId;
	mCanSpreadHypnoOnDeath = theCanSpread;
	if (theHealthPercent > 0)
	{
		// Body only: recompute max health through the additive pool and refill;
		// never touch helm/shield type or durability.
		mBodyMaxHealth = AttributeResolution::ResolveAdditiveValue(mBodyMaxHealth, 0.0, static_cast<double>(theHealthPercent) / 100.0);
		mBodyHealth = mBodyMaxHealth;
	}
}

void Zombie::TryHypnoContagion()
{
	if (!mMindControlled || !mCanSpreadHypnoOnDeath || !mBoard)
		return;
	mCanSpreadHypnoOnDeath = false;

	// Pink spore burst plays even when no legal target exists.
	mApp->AddPvzpParticle(mPosX + 60.0f, mPosY + 40.0f, mRenderOrder + 1, ParticleEffect::PARTICLE_MIND_CONTROL);

	Zombie* aTarget = nullptr;
	// Priority: the enemy zombie that landed the lethal hit, same row within
	// 1.5 tiles (120px) and hypnotizable.
	Zombie* aKiller = mBoard->ZombieTryToGet(mLastZombieAttackerID);
	if (aKiller && aKiller != this && aKiller->CanBeHypnotized() && aKiller->mRow == mRow &&
		std::abs(aKiller->mPosX - mPosX) <= 120.0f)
	{
		aTarget = aKiller;
	}
	// Fallback: nearest hypnotizable enemy within ±1.0 tile (80px), same row.
	if (!aTarget)
	{
		float aBestDist = 81.0f;
		for (Zombie* aZombie : mBoard->mZombies)
		{
			if (aZombie == this || aZombie->mRow != mRow || !aZombie->CanBeHypnotized())
				continue;
			const float aDist = std::abs(aZombie->mPosX - mPosX);
			if (aDist <= 80.0f && aDist < aBestDist)
			{
				aBestDist = aDist;
				aTarget = aZombie;
			}
		}
	}
	if (!aTarget)
		return;

	aTarget->StartMindControlled();
	aTarget->mHypnoCoopOperator = mHypnoCoopOperator;
	aTarget->mCharmOwnerSeat = mCharmOwnerSeat >= 0 ? mCharmOwnerSeat : mHypnoOwnerPlayerId;
	// Second generation inherits the snapshot bonuses and owner, but never the
	// contagion marker (no recursive spread). Derived units (imp throws, backup
	// dancers) go through StartMindControlled alone and get none of this.
	aTarget->ApplyHypnoStarSnapshot(mHypnoHealthPercent, mHypnoDamagePercent, mHypnoOwnerPlayerId, false);
	aTarget->mVelX = 0.17f;
	aTarget->mAnimTicksPerFrame = 18;
	aTarget->UpdateAnimSpeed();
	mApp->AddPvzpParticle(aTarget->mPosX + 60.0f, aTarget->mPosY + 40.0f, aTarget->mRenderOrder + 1, ParticleEffect::PARTICLE_MIND_CONTROL);

	// Credit the original planting player; contagion resolves on their lawn,
	// so the local profile is the owner's. Guard against foreign seats anyway.
	const int aLocalSeat = mApp->IsRelayRoomMatch() ? mApp->mRelay->GetRoom().self : -1;
	if (!mApp->IsIZombieLevel() && (mHypnoOwnerPlayerId < 0 || mHypnoOwnerPlayerId == aLocalSeat))
	{
		LawnApp::CoopOperatorScope coopScope(*mApp, mHypnoCoopOperator);
		mApp->RecordPlantStat(SeedType::SEED_HYPNOSHROOM, PlantStarStat::ZombiesHypnotized, 1);
	}
}

void Zombie::StartTimedFreeze(int theDuration, bool theRestored)
{
	if (mZombieType == ZOMBIE_PUPPETEER)
		return;
	if (IsDeadOrDying() || (!theRestored && !mHasHead))
		return;
	if (!theRestored && ZombieCcImmunitySideTable::TryBlockHardCc(*this))
		return;
	mHasIceShroomAftershock = false;
	mIceTrapCounter = theRestored ? theDuration : EnemyHexControlDuration(theDuration);
	if (mElement.IsActive(ElementType::Ice))
		mElement.ticks = mIceTrapCounter;
	StopZombieSound();
	if (mZombieType == ZombieType::ZOMBIE_BALLOON)
	{
		BalloonPropellerHatSpin(false);
	}
	if (mZombiePhase == ZombiePhase::PHASE_BOSS_HEAD_SPIT)
	{
		mBoard->RemoveParticleByType(ParticleEffect::PARTICLE_ZOMBIE_BOSS_FIREBALL);
	}
	UpdateAnimSpeed();
}

void Zombie::FinishFreeze(bool theDispatchAftershock)
{
	const bool anAftershock = mHasIceShroomAftershock;
	mHasIceShroomAftershock = false;
	if (mElement.IsActive(ElementType::Ice))
		EndEnemyHexElement();
	if (IsDeadOrDying())
		mIceTrapCounter = 0;
	else
		RemoveIceTrap();
	if (theDispatchAftershock && anAftershock && mBoard)
	{
		LawnApp::CoopOperatorScope coopScope(*mApp, mIceShroomCoopOperator);
		mBoard->ApplyIceShroomAftershock(*this, mIceShroomOwnerPlayerId, mIceShroomDamageBonusPercent, mIceShroomRelaySequence);
	}
}

int Zombie::FindElementSlot(ElementType theType) const
{
	if (theType == ElementType::None)
		return -1;
	for (int i = 0; i < 2; ++i)
		if (mElementSlots[i].mType == theType)
			return i;
	return -1;
}

void Zombie::ClearElementSlot(int theIdx)
{
	if (theIdx == 0 || theIdx == 1)
		mElementSlots[theIdx] = {};
}

int Zombie::CurrentElementTick() const
{
	return mBoard ? static_cast<int>(mBoard->mEffectCounter) : mZombieAge;
}

int Zombie::ApplyElementToSlots(ElementType theType, float theDeltaGauge, int theCurrentTick)
{
	if (theType == ElementType::None || theDeltaGauge <= 0.0f)
		return -1;

	// 1. Ice / Fire strict mutual exclusion (1:1 cancellation, never coexist in slots).
	if (theType == ElementType::Ice || theType == ElementType::Fire)
	{
		const ElementType anOpposite = theType == ElementType::Ice ? ElementType::Fire : ElementType::Ice;
		const int anOppIdx = FindElementSlot(anOpposite);
		if (anOppIdx >= 0)
		{
			mElementSlots[anOppIdx].mGauge -= theDeltaGauge;
			if (mElementSlots[anOppIdx].mGauge > 0.0f)
				return -1;
			const float anOverflow = -mElementSlots[anOppIdx].mGauge;
			ClearElementSlot(anOppIdx);
			if (anOverflow <= 0.0f)
				return -1;
			theDeltaGauge = anOverflow;
		}
	}

	// 2. Existing same-element slot.
	if (const int anExisting = FindElementSlot(theType); anExisting >= 0)
	{
		mElementSlots[anExisting].mGauge = std::min(100.0f, mElementSlots[anExisting].mGauge + theDeltaGauge);
		mElementSlots[anExisting].mLastHitTick = theCurrentTick;
		return anExisting;
	}

	// 3. Empty slot.
	for (int i = 0; i < 2; ++i)
	{
		if (mElementSlots[i].mType == ElementType::None)
		{
			mElementSlots[i].mType = theType;
			mElementSlots[i].mGauge = std::min(100.0f, theDeltaGauge);
			mElementSlots[i].mLastHitTick = theCurrentTick;
			return i;
		}
	}

	// 4. Both slots occupied by different elements (3rd element replacement).
	constexpr int StaleTicks = 150; // 1.5s LRU
	const bool aStale0 = (theCurrentTick - mElementSlots[0].mLastHitTick) >= StaleTicks;
	const bool aStale1 = (theCurrentTick - mElementSlots[1].mLastHitTick) >= StaleTicks;
	int aVictim = -1;
	if (aStale0 && !aStale1)
		aVictim = 0;
	else if (!aStale0 && aStale1)
		aVictim = 1;
	else if (aStale0 && aStale1)
		aVictim = mElementSlots[0].mLastHitTick <= mElementSlots[1].mLastHitTick ? 0 : 1;
	else if (mElementSlots[0].mGauge >= 50.0f && mElementSlots[1].mGauge >= 50.0f)
		return -1; // Dual high protection.
	else if (mElementSlots[0].mGauge < mElementSlots[1].mGauge)
		aVictim = 0;
	else if (mElementSlots[1].mGauge < mElementSlots[0].mGauge)
		aVictim = 1;
	else
		aVictim = mElementSlots[0].mLastHitTick <= mElementSlots[1].mLastHitTick ? 0 : 1;

	mElementSlots[aVictim].mType = theType;
	mElementSlots[aVictim].mGauge = std::min(100.0f, theDeltaGauge);
	mElementSlots[aVictim].mLastHitTick = theCurrentTick;
	return aVictim;
}

void Zombie::ActivatePoisonState(int theMinTicks, SeedType theSource, int theOwnerPlayerId)
{
	if (IsDeadOrDying() || !mHasHead)
		return;
	using Rules = ZombieElementComponent;
	if (mElement.IsActive(ElementType::Poison))
	{
		const int aMaxTicks = Rules::PoisonDuration + Rules::MaxPoisonExtension;
		const int aTargetTicks = std::min(theMinTicks, aMaxTicks);
		if (mElement.ticks < aTargetTicks)
		{
			const int aDelta = aTargetTicks - mElement.ticks;
			mElement.ticks = aTargetTicks;
			mElement.dotRemainingScaled += mElement.dotRateScaled * aDelta;
		}
		mElement.poisonExtendedTicks = std::clamp(
			std::max(mElement.poisonExtendedTicks, mElement.ticks - Rules::PoisonDuration),
			0, Rules::MaxPoisonExtension);
		return;
	}
	mElement.type = ElementType::Poison;
	mElement.gaugeBp = Rules::FullGauge;
	mElement.state = ElementState::Active;
	mElement.decayTicks = 0;
	mElement.dotCarryScaled = 0;
	mElement.frostbite = false;
	mElement.triggerPlant = theSource;
	mElement.owner = theOwnerPlayerId < 0 && mBoard ? mBoard->LocalPlantOwnerId() : theOwnerPlayerId;
	mElement.coopOperator = static_cast<uint8_t>(mApp->mCoopOperator);
	mElement.ticks = std::clamp(std::max(Rules::PoisonDuration, theMinTicks),
		Rules::PoisonDuration, Rules::PoisonDuration + Rules::MaxPoisonExtension);
	mElement.poisonExtendedTicks = std::clamp(mElement.ticks - Rules::PoisonDuration, 0, Rules::MaxPoisonExtension);
	mElement.dotRateScaled = Rules::PoisonDamagePerTickScaled(mBodyMaxHealth, IsEliteOrGiant());
	mElement.dotRemainingScaled = mElement.dotRateScaled * mElement.ticks;
}

void Zombie::ApplySuperconductArmorDamage(int theBaseDamage)
{
	int aRemaining = theBaseDamage;
	const auto aIsMetalHelm = [](HelmType h) {
		return h == HELMTYPE_PAIL || h == HELMTYPE_FOOTBALL || h == HELMTYPE_DIGGER;
	};
	const auto aIsMetalShield = [](ShieldType s) {
		return s == SHIELDTYPE_DOOR || s == SHIELDTYPE_LADDER;
	};
	if (aRemaining > 0 && mShieldType != SHIELDTYPE_NONE && mShieldHealth > 0)
	{
		const bool aMetal = aIsMetalShield(mShieldType);
		const int aScaled = aMetal ? AttributeResolution::ApplyIndependentMultiplier(aRemaining, 1.30) : aRemaining;
		const int anOverflow = TakeShieldDamage(aScaled, 0U);
		aRemaining = aMetal ? AttributeResolution::ApplyIndependentMultiplier(anOverflow, 1.0 / 1.30) : anOverflow;
	}
	if (aRemaining > 0 && mExtraHelmType != HELMTYPE_NONE && mExtraHelmHealth > 0)
	{
		const bool aMetal = aIsMetalHelm(mExtraHelmType);
		const int aScaled = aMetal ? AttributeResolution::ApplyIndependentMultiplier(aRemaining, 1.30) : aRemaining;
		const int anOverflow = TakeExtraHelmDamage(aScaled, 1U << DAMAGE_DOESNT_CAUSE_FLASH);
		aRemaining = aMetal ? AttributeResolution::ApplyIndependentMultiplier(anOverflow, 1.0 / 1.30) : anOverflow;
	}
	if (aRemaining > 0 && mHelmType != HELMTYPE_NONE && mHelmHealth > 0)
	{
		const bool aMetal = aIsMetalHelm(mHelmType);
		const int aScaled = aMetal ? AttributeResolution::ApplyIndependentMultiplier(aRemaining, 1.30) : aRemaining;
		TakeHelmDamage(aScaled, 0U);
	}
}

bool Zombie::TryTriggerReactionPair(ElementType theElemA, ElementType theElemB, ElementType theTriggerElem,
	bool theTriggeredByFullSlot, SeedType theSource, int theOwnerPlayerId, ZombieID theReactionOrigin)
{
	using Rules = ZombieElementComponent;
	if (theElemA == ElementType::None || theElemB == ElementType::None || theElemA == theElemB ||
		IsVaseDropTarget() || IsDeadOrDying() || !mHasHead || mBodyHealth <= 0 || mMindControlled)
		return false;

	IcebergEventScope event(*this);
	const auto aHasPair = [&](ElementType x, ElementType y) {
		return (theElemA == x && theElemB == y) || (theElemA == y && theElemB == x);
	};
	const Rect aCenterRect = GetZombieRect();
	const float aCx = aCenterRect.mX + aCenterRect.mWidth * 0.5f;
	const float aCy = aCenterRect.mY + aCenterRect.mHeight * 0.5f;
	constexpr unsigned int aSplashFlags = (1U << DamageFlags::DAMAGE_BYPASSES_SHIELD) | (1U << DamageFlags::DAMAGE_AREA_OR_PIERCING);

	if (aHasPair(ElementType::Ice, ElementType::Shock))
	{
		if (mElementReactions.mSuperconductCd > 0)
			return false;
		mIcebergEventPending = true;
		mElementReactions.mSuperconductCd = 350; // 3.5s
		ApplySuperconductArmorDamage(100);
		mElementReactions.mShockedVulnTimer = std::max(mElementReactions.mShockedVulnTimer, 500); // 5.0s
		if (mBoard)
			mBoard->AddReactionVfx(Board::ReactionVfx::Kind::Superconduct, aCx, aCy, 24.0f, 20);
		return true;
	}
	if (aHasPair(ElementType::Fire, ElementType::Shock))
	{
		if (mElementReactions.mOverloadCd > 0)
			return false;
		mElementReactions.mOverloadCd = 300; // 3.0s
		if (mBoard)
		{
			mBoard->AddReactionVfx(Board::ReactionVfx::Kind::Overload, aCx, aCy, 110.0f, 22);
			for (const ZombieID anId : mBoard->SnapshotZombieIds())
			{
				Zombie* aTarget = mBoard->ZombieTryToGet(anId);
				if (!aTarget || aTarget->mDead || aTarget->IsDeadOrDying() || aTarget->mMindControlled ||
					aTarget->IsVaseDropTarget() || !aTarget->IsOnBoard() || !aTarget->EffectedByDamage(127U))
					continue;
				const Rect aR = aTarget->GetZombieRect();
				const float aDx = (aR.mX + aR.mWidth * 0.5f) - aCx;
				const float aDy = (aR.mY + aR.mHeight * 0.5f) - aCy;
				if (aDx * aDx + aDy * aDy > 110.0f * 110.0f)
					continue;
				aTarget->TakeDamage(90, aSplashFlags, theSource, DamageTag::Normal, theOwnerPlayerId, 0, 0, -1, 0, false, -1, 0, true);
				if (!aTarget->IsDeadOrDying() && !aTarget->HasEnemyHex(EnemyHex::UnyieldingMarch) &&
					aTarget->mZombieType != ZOMBIE_BOSS && aTarget->mZombieType != ZOMBIE_ZAMBONI &&
					aTarget->mZombieType != ZOMBIE_CATAPULT && aTarget->mZombieType != ZOMBIE_GARGANTUAR &&
					aTarget->mZombieType != ZOMBIE_REDEYE_GARGANTUAR && aTarget->mZombiePhase == PHASE_ZOMBIE_NORMAL)
				{
					aTarget->mPosX = std::min(aTarget->mPosX + 35.0f, 800.0f);
					aTarget->mX = static_cast<int>(aTarget->mPosX);
					aTarget->RefreshWaterwayAfterDisplacement();
				}
			}
		}
		return true;
	}
	if (aHasPair(ElementType::Poison, ElementType::Shock))
	{
		if (mElementReactions.mElectroCorrodeCd > 0)
			return false;
		mElementReactions.mElectroCorrodeCd = 300; // 3.0s
		TakeDamage(40, aSplashFlags, theSource, DamageTag::Normal, theOwnerPlayerId, 0, 0, -1, 0, false, -1, 0, true);
		if (mBoard)
		{
			const int aTicks = mElement.IsActive(ElementType::Poison) ? std::max(400, mElement.ticks) : 400;
			int anInfected = 0;
			for (Zombie* aTarget : mBoard->mZombies)
			{
				if (anInfected >= 2)
					break;
				if (!aTarget || aTarget == this || aTarget->mDead || aTarget->IsDeadOrDying() ||
					aTarget->mMindControlled || aTarget->IsVaseDropTarget() || !aTarget->IsOnBoard() ||
					aTarget->mElement.IsActive(ElementType::Poison))
					continue;
				const Rect aR = aTarget->GetZombieRect();
				const float aDx = (aR.mX + aR.mWidth * 0.5f) - aCx;
				const float aDy = (aR.mY + aR.mHeight * 0.5f) - aCy;
				if (aDx * aDx + aDy * aDy > 140.0f * 140.0f)
					continue;
				aTarget->ActivatePoisonState(aTicks, theSource, theOwnerPlayerId);
				mBoard->AddLightningArcVfx(aCx, aCy, aR.mX + aR.mWidth * 0.5f, aR.mY + aR.mHeight * 0.5f,
					Color(210, 140, 255), 18);
				++anInfected;
			}
		}
		return true;
	}
	if (aHasPair(ElementType::Ice, ElementType::Poison))
	{
		if (mElementReactions.mFrostPoisonCd > 0)
			return false;
		mIcebergEventPending = true;
		mElementReactions.mFrostPoisonCd = 350; // 3.5s
		const int aDmg = 45 + std::min(200, mBodyMaxHealth * 5 / 100);
		TakeDamage(aDmg, aSplashFlags, theSource, DamageTag::Normal, theOwnerPlayerId, 0, 0, -1, 0, false, -1, 0, true);
		if (!IsDeadOrDying() && mHasHead)
		{
			ActivatePoisonState(400, theSource, theOwnerPlayerId);
			if (theTriggerElem == ElementType::Poison && mIceTrapCounter == 0 &&
				mElement.state != ElementState::Fatigue && !mInPool && CanBeFrozen() &&
				!HasEnemyHex(EnemyHex::UnyieldingMarch))
			{
				StartTimedFreeze(150);
			}
		}
		if (mBoard)
			mBoard->AddReactionVfx(Board::ReactionVfx::Kind::FrostPoison, aCx, aCy, 24.0f, 22);
		return true;
	}
	if (aHasPair(ElementType::Fire, ElementType::Poison))
	{
		if (mElementReactions.mPyroPoisonCd > 0)
			return false;
		mElementReactions.mPyroPoisonCd = 300; // 3.0s
		if (mBoard)
		{
			mBoard->AddReactionVfx(Board::ReactionVfx::Kind::PyroPoison, aCx, aCy, 110.0f, 25);
			for (const ZombieID anId : mBoard->SnapshotZombieIds())
			{
				Zombie* aTarget = mBoard->ZombieTryToGet(anId);
				if (!aTarget || aTarget->mDead || aTarget->IsDeadOrDying() || aTarget->mMindControlled ||
					aTarget->IsVaseDropTarget() || !aTarget->IsOnBoard() || !aTarget->EffectedByDamage(127U))
					continue;
				const Rect aR = aTarget->GetZombieRect();
				const float aDx = (aR.mX + aR.mWidth * 0.5f) - aCx;
				const float aDy = (aR.mY + aR.mHeight * 0.5f) - aCy;
				if (aDx * aDx + aDy * aDy > 110.0f * 110.0f)
					continue;
				const float aMissing = aTarget->mBodyMaxHealth > 0
					? std::clamp(static_cast<float>(aTarget->mBodyMaxHealth - aTarget->mBodyHealth) /
						static_cast<float>(aTarget->mBodyMaxHealth), 0.0f, 1.0f)
					: 0.0f;
				const int aDmg = static_cast<int>(std::lround(75.0f * (1.0f + 0.5f * aMissing)));
				aTarget->TakeDamage(aDmg, aSplashFlags, theSource, DamageTag::Normal, theOwnerPlayerId, 0, 0, -1, 0, false, -1, 0, true);
				if (!aTarget->IsDeadOrDying() && aTarget->mHasHead)
				{
					const int anOwner = theSource != SEED_NONE && theOwnerPlayerId < 0
						? mBoard->LocalPlantOwnerId() : theOwnerPlayerId;
					if (mApp->mRelay)
						mApp->mRelay->SetReactionPyroOrigin(mBoard->ZombieGetID(aTarget), theReactionOrigin, theSource, anOwner);
					auto& aReactions = aTarget->mElementReactions;
					if (aReactions.mPyroSource != theSource || aReactions.mPyroOwner != anOwner ||
						aReactions.mPyroCoopOperator != mApp->mCoopOperator)
						aReactions.mPyroPoisonDotAccum = 0;
					aReactions.mPyroPoisonDotTimer = 300;
					aReactions.mPyroSource = theSource;
					aReactions.mPyroOwner = anOwner;
					aReactions.mPyroCoopOperator = static_cast<uint8_t>(mApp->mCoopOperator);
				}
			}
		}
		return true;
	}
	(void)theTriggeredByFullSlot;
	return false;
}

bool Zombie::TryTriggerDualSlotReaction(int thePrimaryIdx, int theSecondaryIdx,
	SeedType theSource, int theOwnerPlayerId)
{
	if (thePrimaryIdx < 0 || thePrimaryIdx > 1 || theSecondaryIdx < 0 || theSecondaryIdx > 1 ||
		thePrimaryIdx == theSecondaryIdx)
		return false;
	const auto& aPrimary = mElementSlots[thePrimaryIdx];
	const auto& aSecondary = mElementSlots[theSecondaryIdx];
	if (aPrimary.mType == ElementType::None || aSecondary.mType == ElementType::None || aSecondary.mGauge < 35.0f)
		return false;
	return TryTriggerReactionPair(aPrimary.mType, aSecondary.mType, aPrimary.mType, true, theSource, theOwnerPlayerId);
}

int Zombie::CountAliveMetalArmor() const
{
	int aCount = 0;
	if (mHelmHealth > 0 && (mHelmType == HELMTYPE_PAIL || mHelmType == HELMTYPE_FOOTBALL || mHelmType == HELMTYPE_DIGGER))
		++aCount;
	if (mExtraHelmHealth > 0 && (mExtraHelmType == HELMTYPE_PAIL || mExtraHelmType == HELMTYPE_FOOTBALL || mExtraHelmType == HELMTYPE_DIGGER))
		++aCount;
	if (mShieldHealth > 0 && (mShieldType == SHIELDTYPE_DOOR || mShieldType == SHIELDTYPE_LADDER))
		++aCount;
	return aCount;
}

float Zombie::ShockConductivityMultiplier() const
{
	const int aMetalCount = CountAliveMetalArmor();
	const bool aWetEnv = mInPool || (mBoard && (Weather::IsWetActive(*mBoard) || mBoard->HasLightningNight()));
	return std::min(ElectricDamage::Conductivity(aMetalCount, aWetEnv), 2.00f);
}

void Zombie::TriggerShockOverload(SeedType theSource, int theOwnerPlayerId,
	int theBuildupPercent, double theBuildupRatio, bool theAllowChains)
{
	using Rules = ZombieElementComponent;
	if (IsDeadOrDying() || !mHasHead)
		return;
	if (mElementReactions.mShockOverloadCd > 0)
	{
		mElementReactions.mShockedVulnTimer = std::max(mElementReactions.mShockedVulnTimer, Rules::ShockVulnTicks);
		return;
	}
	mElementReactions.mShockOverloadCd = Rules::ShockOverloadCdTicks;

	if (!HasEnemyHex(EnemyHex::UnyieldingMarch) && CanBeChilled() && !IsDeadOrDying() && !mMindControlled && !IsVaseDropTarget() &&
		mZombiePhase != PHASE_JACK_IN_THE_BOX_POPPING)
	{
		if (!ZombieCcImmunitySideTable::TryBlockHardCc(*this))
		{
			const int aParalyze = EnemyHexControlDuration(Rules::ShockParalyzeTicks);
			mElementReactions.mShockParalyzeTimer = std::max(mElementReactions.mShockParalyzeTimer, aParalyze);
			UpdateAnimSpeed();
		}
	}

	std::vector<Zombie*> aHitList;
	aHitList.push_back(this);
	if (mBoard && theAllowChains)
	{
		Zombie* aCurrent = this;
		const bool aFullPool = mBoard->HasFullPool();
		const int aJumps = Rules::ShockMaxChains + (aFullPool
			? ActiveGameConfig::Int("stage_mutators.full_pool.shockExtraJumps", 1, 0, 6) : 0);
		for (int aJump = 0; aJump < aJumps; ++aJump)
		{
			const Rect aCurRect = aCurrent->GetZombieRect();
			const float aCurX = aCurRect.mX + aCurRect.mWidth * 0.5f;
			const float aCurY = aCurRect.mY + aCurRect.mHeight * 0.5f;
			Zombie* aBest = nullptr;
			bool aBestPreferred = false;
			float aBestDistSq = Rules::ShockChainRadiusPx * Rules::ShockChainRadiusPx + 1.0f;
			for (Zombie* aCand : mBoard->mZombies)
			{
				if (!aCand || aCand->mDead || aCand->IsDeadOrDying() || aCand->mMindControlled ||
					aCand->IsVaseDropTarget() || (theSource == SEED_LIGHTNING_REED && aCand->IsFlying()) ||
					!aCand->IsOnBoard() || !aCand->EffectedByDamage(127U) ||
					(!aFullPool && std::abs(aCand->mRow - aCurrent->mRow) > 1) ||
					std::ranges::find(aHitList, aCand) != aHitList.end())
					continue;
				const Rect aCandRect = aCand->GetZombieRect();
				const float aDx = (aCandRect.mX + aCandRect.mWidth * 0.5f) - aCurX;
				const float aDy = (aCandRect.mY + aCandRect.mHeight * 0.5f) - aCurY;
				const float aDistSq = aDx * aDx + aDy * aDy;
				if (aDistSq > Rules::ShockChainRadiusPx * Rules::ShockChainRadiusPx)
					continue;
				const bool aPref = aCand->CountAliveMetalArmor() > 0 || aCand->mInPool;
				if (!aBest || (aPref && !aBestPreferred) || (aPref == aBestPreferred && aDistSq < aBestDistSq))
				{
					aBest = aCand;
					aBestPreferred = aPref;
					aBestDistSq = aDistSq;
				}
			}
			if (!aBest)
				break;
			const Rect aNextRect = aBest->GetZombieRect();
			mBoard->AddLightningArcVfx(aCurX, aCurY,
				aNextRect.mX + aNextRect.mWidth * 0.5f, aNextRect.mY + aNextRect.mHeight * 0.5f,
				Color(255, 224, 64), 18);
			aHitList.push_back(aBest);
			aCurrent = aBest;
		}
	}

	const double aChainBuildupRatio = aHitList.size() > 1
		? theBuildupRatio * ActiveGameConfig::Number("shock_chain_buildup_ratio", 0.0, 0.0, 1.0)
		: 0.0;
	constexpr unsigned int aSplashFlags = (1U << DamageFlags::DAMAGE_BYPASSES_SHIELD) | (1U << DamageFlags::DAMAGE_AREA_OR_PIERCING);
	for (Zombie* aTarget : aHitList)
	{
		if (!aTarget || aTarget->mDead || aTarget->IsDeadOrDying() || aTarget->IsVaseDropTarget())
			continue;
		const int aDamage = aTarget->CountAliveMetalArmor() > 0
			? AttributeResolution::ApplyIndependentMultiplier(Rules::ShockOverloadBaseDamage, Rules::ShockOverloadMetalMultiplier)
			: Rules::ShockOverloadBaseDamage;
		aTarget->TakeDamage(aDamage, aSplashFlags | (1U << DAMAGE_ELECTRIC_ARC), theSource,
			DamageTag::Normal, theOwnerPlayerId, 0, 0, -1, 0, false, -1, 0, true);
		if (aTarget == this)
		{
			if (!IsDeadOrDying() && mHasHead)
				mElementReactions.mShockedVulnTimer = std::max(mElementReactions.mShockedVulnTimer, Rules::ShockVulnTicks);
		}
		else if (aChainBuildupRatio > 0.0)
		{
			// An optional secondary overload stays on its own target.
			aTarget->AddElement(ElementType::Shock, theBuildupPercent, theSource, theOwnerPlayerId,
				false, false, ZOMBIEID_NULL, aChainBuildupRatio, false);
		}
	}
}

bool Zombie::AddElement(ElementType theType, int thePercent, SeedType theSource, int theOwnerPlayerId,
	bool theExtendPoison, bool theEnvironmental, ZombieID theReactionOrigin, double theBuildupRatio, bool theAllowShockChains,
	int theIceDuration, bool theBasisPoints)
{
	using Rules = ZombieElementComponent;
	if (theType == ElementType::None || IsVaseDropTarget() || mIsBlindBox || thePercent <= 0 || theBuildupRatio <= 0.0 || mBodyHealth <= 0 || IsDeadOrDying() || !mHasHead || (mMindControlled && !theEnvironmental) ||
		(mBoard && mApp->mRelay && mApp->mRelay->IsTransferring(mBoard->ZombieGetID(this))))
		return false;
	const bool aRelayBoss = mZombieType == ZOMBIE_BOSS && mBoard && mBoard->IsRelayZombossStage();
	if (mZombieType == ZOMBIE_BOSS && !aRelayBoss)
		return false;
	if (theType == ElementType::Poison && theExtendPoison && mElement.IsActive(ElementType::Poison))
	{
		const int aTicks = std::min(Rules::PoisonExtension, Rules::MaxPoisonExtension - mElement.poisonExtendedTicks);
		mElement.poisonExtendedTicks += aTicks;
		mElement.ticks += aTicks;
		mElement.dotRemainingScaled += mElement.dotRateScaled * aTicks;
		return false;
	}
	if (theType == ElementType::Ice && (mInPool || mIceTrapCounter > 0 ||
		(mElement.IsActive(ElementType::Ice) && mZombieType != ZOMBIE_BOSS && mZombieType != ZOMBIE_PUPPETEER) ||
		(!CanBeFrozen() && mZombieType != ZOMBIE_BOSS && mZombieType != ZOMBIE_PUPPETEER)))
		return false;
	if (theType == ElementType::Shock && mElementReactions.mShockCdTimer > 0)
		return false;
	if (theType != ElementType::Shock && mElement.state == ElementState::Fatigue)
		return false;

	const auto& aDefinition = GetZombieDefinition(mZombieType);
	const int aSusceptibility = 100 - std::clamp(aDefinition.mDebuffResistancePercent, 0, 100);
	const int anIceSusceptibility = theType == ElementType::Ice ?
		100 - std::clamp(aDefinition.mFreezeResistancePercent, 0, 100) : 100;
	const int aBonus = !theEnvironmental && theSource >= 0 && theSource < NUM_SEED_TYPES &&
		mBoard && (mBoard->IsLocalPlantOwner(theOwnerPlayerId) || mApp->mPlantCombatOwner == theOwnerPlayerId)
		? mApp->GetRelayPerks().ElementBuildupBonusPercent() : 0;
	// "Intensity" scales elemental buildup multiplicatively before every
	// resistance and armor multiplier. Keep hundredths of a percent so
	// fractional results such as 1% * 1.30 = 1.3% stay exact.
	const int64_t anEffectivePercentBp = std::min<int64_t>(
		static_cast<int64_t>(thePercent) * (theBasisPoints ? 1 : 100 + aBonus), 10000);
	int anIncrease = theEnvironmental ? static_cast<int>(anEffectivePercentBp) :
		static_cast<int>(anEffectivePercentBp * aSusceptibility * anIceSusceptibility * theBuildupRatio / 10000.0);
	if (!theBasisPoints && theType == ElementType::Poison && mElementReactions.mShockedVulnTimer <= 0)
	{
		const auto aHasMetalHelm = [](HelmType theHelm, int theHealth) {
			return theHealth > 0 && (theHelm == HELMTYPE_PAIL || theHelm == HELMTYPE_FOOTBALL);
		};
		const int aMetalHelms = aHasMetalHelm(mHelmType, mHelmHealth) + aHasMetalHelm(mExtraHelmType, mExtraHelmHealth);
		anIncrease = Rules::ScalePoisonBuildup(anIncrease, aMetalHelms);
	}
	const bool aFixedSnowBuildup = theEnvironmental && (theType == ElementType::Ice || theBasisPoints);
	const int aWardPenaltyPct = (PersonalCorruptionActive() ? static_cast<int>(mPersonalCorruption.elemResistPct) : 0);
	if (!aFixedSnowBuildup && aWardPenaltyPct > 0)
	{
		const int aEfficiencyPct = std::max(40, 100 - aWardPenaltyPct);
		anIncrease = anIncrease * aEfficiencyPct / 100;
	}
	float aDeltaGauge = static_cast<float>(anIncrease) / 100.0f;
	if (theType == ElementType::Shock)
		aDeltaGauge *= ShockConductivityMultiplier();
	const int aDifficulty = mApp->IsRelayRoomMatch() ? mApp->mRelay->GetRoom().difficulty
		: (mApp->mAugmentTestActive && mApp->mAugmentTest.runMode == AugmentTestRunMode::Race ? mApp->mAugmentTest.raceDifficulty : 1);
	const int aScoreStageIdx = mApp->mRelay ? mApp->mRelay->GetRoom().stage.index
		: (mApp->mAugmentTestActive ? mApp->mAugmentTest.scoreStageIndex : 1);
	const bool aElementResistActive = mApp->IsRelayScoreMode()
		? (aScoreStageIdx >= ActiveGameConfig::Int("score_mode.elementResistanceMinStage", 3, 1, 5))
		: ActiveGameConfig::ElementResistanceEnabled(aDifficulty);
	auto& aResistanceTimer = mElementResistance.Timer(theType);
	if (!aFixedSnowBuildup && aResistanceTimer > 0 && aElementResistActive)
	{
		const int anEfficiency = IsEliteOrGiant()
			? ActiveGameConfig::Int("element_resistance.eliteEfficiencyPercent", 50, 0, 100)
			: ActiveGameConfig::Int("element_resistance.normalEfficiencyPercent", 75, 0, 100);
		aDeltaGauge *= anEfficiency / 100.0f;
	}
	if (aRelayBoss &&
		mZombiePhase == PHASE_BOSS_HEAD_IDLE_BEFORE_SPIT && aDeltaGauge > 0.0f)
	{
		const auto& boss = mBoard->ActiveBossInfo();
		const bool aAllowElementInterrupt = boss.phase < 3 || BossActionRules::AllowElementInterruptInPhase3();
		const bool counter = (mIsFireBall && theType == ElementType::Ice) ||
			(!mIsFireBall && theType == ElementType::Fire);
		if (aAllowElementInterrupt && counter && !theEnvironmental && mBoard->IsLocalPlantOwner(theOwnerPlayerId) &&
			boss.actionCol == 0 && boss.action == 1 && boss.actionSeq == mBossActionSeq &&
			boss.actionRemainingMs > 3500)
		{
			// Keep fractional hits. The room applies the boss multiplier to the cumulative report.
			mChargeInterruptProgress = std::min(INT_MAX / 1000.0, mChargeInterruptProgress + aDeltaGauge);
			const int milli = static_cast<int>(std::lround(mChargeInterruptProgress * 1000));
			if (milli > 0)
				mBoard->ReportBossInterruptLocal(mBossActionSeq, milli);
		}
	}
	// Boss element-slot resistance applies even to environmental ice (snow), so a
	// fixed-snow hit cannot bypass the 95% resistance and fill a slot outright.
	// Normal zombies keep the original aFixedSnowBuildup behaviour untouched.
	if (aRelayBoss)
		aDeltaGauge *= static_cast<float>(BossActionRules::BuildupMultiplier());
	const int aSlotIdx = ApplyElementToSlots(theType, aDeltaGauge, CurrentElementTick());
	if (aSlotIdx < 0 || mElementSlots[aSlotIdx].mGauge < 100.0f)
		return false;
	IcebergEventScope event(*this);
	if (theType == ElementType::Ice) mIcebergEventPending = true;
	if (aRelayBoss)
		mBoard->TriggerBossElementReactionFlash(theType);

	const int anOtherIdx = GetOtherSlotIndex(aSlotIdx);
	const ElementType aSecondaryType = mElementSlots[anOtherIdx].mType;
	const float aSecondaryGauge = mElementSlots[anOtherIdx].mGauge;
	ClearElementSlot(aSlotIdx);
	if (aElementResistActive)
		aResistanceTimer = static_cast<int>(std::lround(100.0 * ActiveGameConfig::Number(
			"element_resistance.durationSec", 15.0, 0.0, ZombieElementResistance::MaxTicks / 100.0)));

	if (theType == ElementType::Shock)
	{
		mElementReactions.mShockCdTimer = static_cast<int>(std::lround(100.0 * ActiveGameConfig::Number(
			"shock_internal_cooldown_sec", 7.0, 0.0, ZombieElementReactions::MaxShockCdTicks / 100.0)));
		if (mBoard)
			mBoard->TriggerLocalLightningFlash();
		TriggerShockOverload(theSource, theOwnerPlayerId, thePercent, theBuildupRatio, theAllowShockChains);
	}
	else
	{
		mElement.type = theType;
		mElement.gaugeBp = Rules::FullGauge;
		mElement.state = ElementState::Active;
		mElement.decayTicks = 0;
		mElement.poisonExtendedTicks = 0;
		mElement.dotCarryScaled = 0;
		mElement.frostbite = false;
		mElement.triggerPlant = theSource;
		mElement.owner = !theEnvironmental && theOwnerPlayerId < 0 && mBoard ? mBoard->LocalPlantOwnerId() : theOwnerPlayerId;
		mElement.coopOperator = theEnvironmental ? 0 : static_cast<uint8_t>(mApp->mCoopOperator);
		if (theType == ElementType::Ice)
		{
			const bool independentIce = aRelayBoss || mZombieType == ZOMBIE_PUPPETEER;
			mElement.ticks = independentIce ? Rules::IceDuration : EnemyHexControlDuration(theIceDuration);
			mElement.dotRemainingScaled = 0;
			mElement.dotRateScaled = 0;
			if (!independentIce)
				StartTimedFreeze(theIceDuration);
		}
		else if (theType == ElementType::Fire)
		{
			const int64_t aTotal = std::min<int64_t>(1200,
				static_cast<int64_t>(mBodyMaxHealth) * (IsEliteOrGiant() ? 15 : 25) / 100);
			mElement.ticks = Rules::FireDuration;
			mElement.dotRemainingScaled = aTotal * Rules::DamageScale;
			mElement.dotRateScaled = mElement.dotRemainingScaled / mElement.ticks;
			mBurnHelmSplitCarry = 0;
		}
		else
		{
			mElement.ticks = Rules::PoisonDuration;
			mElement.dotRateScaled = Rules::PoisonDamagePerTickScaled(mBodyMaxHealth, IsEliteOrGiant());
			mElement.dotRemainingScaled = mElement.dotRateScaled * mElement.ticks;
		}
	}

	if (aSecondaryType != ElementType::None && aSecondaryGauge >= 35.0f &&
		TryTriggerReactionPair(theType, aSecondaryType, theType, true, theSource, theOwnerPlayerId, theReactionOrigin))
	{
		ClearElementSlot(anOtherIdx);
	}
	else if (theType == ElementType::Poison && mElementReactions.mShockedVulnTimer > 0 && mElementReactions.mElectroCorrodeCd <= 0)
	{
		TryTriggerReactionPair(ElementType::Poison, ElementType::Shock, ElementType::Poison, true, theSource, theOwnerPlayerId);
	}
	return true;
}

void Zombie::LimitRestoredPoisonDamage()
{
	using Rules = ZombieElementComponent;
	if (!mElement.IsActive(ElementType::Poison))
		return;
	const int64_t aRate = Rules::PoisonDamagePerTickScaled(mBodyMaxHealth, IsEliteOrGiant());
	if (mElement.dotRateScaled <= aRate)
		return;

	// Older snapshots included helmet maximum HP in the rate. Recalculate the unspent damage.
	const int anElapsed = Rules::PoisonDuration + mElement.poisonExtendedTicks - mElement.ticks;
	mElement.dotRateScaled = aRate;
	mElement.dotCarryScaled = static_cast<int>(aRate * anElapsed % Rules::DamageScale);
	mElement.dotRemainingScaled = aRate * mElement.ticks + mElement.dotCarryScaled;
}

void Zombie::MigrateLegacyElementSlot()
{
	if (mElement.state == ElementState::Idle && mElement.type != ElementType::None && mElement.gaugeBp > 0)
	{
		mElementSlots[0].mType = mElement.type;
		mElementSlots[0].mGauge = std::clamp(static_cast<float>(mElement.gaugeBp) / 100.0f, 0.0f, 99.99f);
		mElementSlots[0].mLastHitTick = CurrentElementTick() -
			std::max(0, ZombieElementComponent::DecayDelay - mElement.decayTicks);
		mElement.type = ElementType::None;
		mElement.gaugeBp = 0;
		mElement.decayTicks = 0;
	}
}

void Zombie::RestoreElement(const ZombieElementComponent& theElement)
{
	if (mZombieType == ZOMBIE_BOSS && (!mBoard || !mBoard->IsRelayZombossStage()))
		return;
	mElement = theElement;
	mElementSlots[0] = {};
	mElementSlots[1] = {};
	MigrateLegacyElementSlot();
	LimitRestoredPoisonDamage();
	if (mElement.IsActive(ElementType::Ice) && mZombieType != ZOMBIE_BOSS && mZombieType != ZOMBIE_PUPPETEER)
		StartTimedFreeze(mElement.ticks, true);
}

void Zombie::UpdateElement()
{
	using Rules = ZombieElementComponent;
	if (mElement.corrosionTicks > 0)
		--mElement.corrosionTicks;
	if (mElement.mistSlowTicks > 0)
		--mElement.mistSlowTicks;
	const int aTick = CurrentElementTick();
	const bool aSnowPreserveIce = mBoard && Weather::IsSnowActive(*mBoard) && !mBoard->IsRelayScorePrep();
	for (int i = 0; i < 2; ++i)
	{
		auto& aSlot = mElementSlots[i];
		if (aSlot.mType == ElementType::None)
			continue;
		if (aSnowPreserveIce && aSlot.mType == ElementType::Ice)
			continue;
		if (aTick - aSlot.mLastHitTick >= Rules::DecayDelay)
		{
			aSlot.mGauge = Rules::DecayGaugePercent(aSlot.mGauge);
			if (aSlot.mGauge <= 0.0f)
				ClearElementSlot(i);
		}
	}
	if (mElement.state == ElementState::Idle)
		return;
	if (mElement.state == ElementState::Fatigue)
	{
		mElement.AdvanceIceLifecycle();
		return;
	}
	if (mElement.type == ElementType::Ice)
	{
		// Boss, Puppeteer, and CC-immune zombies have no hard-freeze counter to advance their active ice state.
		const int aThawStep = (mBoard && Weather::IsSnowBloverThawActive(*mBoard))
			? ActiveGameConfig::WeatherBloverThawSpeedMultiplier()
			: 1;
		if (mIceTrapCounter == 0 && (mElement.ticks = std::max(0, mElement.ticks - aThawStep)) == 0)
			EndEnemyHexElement();
		return;
	}

	const bool anEnded = --mElement.ticks == 0;
	const int64_t aScheduled = anEnded ? mElement.dotRemainingScaled :
		std::min(mElement.dotRemainingScaled, mElement.dotRateScaled + mElement.dotCarryScaled);
	int aDamage = static_cast<int>(aScheduled / Rules::DamageScale);
	mElement.dotCarryScaled = static_cast<int>(aScheduled % Rules::DamageScale);
	mElement.dotRemainingScaled -= static_cast<int64_t>(aDamage) * Rules::DamageScale;
	if (mElement.type == ElementType::Poison && (mIceTrapCounter > 0 || mChilledCounter > 0))
		aDamage = AttributeResolution::ApplyIndependentMultiplier(aDamage, 1.30);
	{
		LawnApp::CoopOperatorScope coopScope(*mApp, mElement.coopOperator);
		ApplyElementDamage(aDamage, mElement.triggerPlant, mElement.owner, mElement.type);
	}
	if (anEnded && mElement.state == ElementState::Active)
		EndEnemyHexElement();
}

void Zombie::SpreadElementPoison(SeedType theSource, int theOwnerPlayerId)
{
	if (!mBoard)
		return;
	const int aCol = mBoard->PixelToGridXKeepOnBoard(mX + mWidth / 2, mY);
	for (Zombie* aTarget : mBoard->mZombies)
	{
		if (aTarget != this && std::abs(aTarget->mRow - mRow) <= 1 &&
			std::abs(mBoard->PixelToGridXKeepOnBoard(aTarget->mX + aTarget->mWidth / 2, aTarget->mY) - aCol) <= 1 &&
			aTarget->CanReceiveMushroomDamage() &&
			aTarget->AddElement(ElementType::Poison, ZombieElementComponent::SpreadPercent, theSource, theOwnerPlayerId,
				false, false, mBoard->ZombieGetID(this)) &&
			mApp->mRelay && !mBoard->IsLocalPlantOwner(theOwnerPlayerId))
			mApp->mRelay->InheritPoisonCredit(mBoard->ZombieGetID(aTarget), mBoard->ZombieGetID(this),
				theSource, theOwnerPlayerId);
	}
}

void Zombie::SpreadPoisonOnDeath()
{
	if (mDead || mMindControlled || !mElement.IsActive(ElementType::Poison) ||
		(mBoard && mApp->mRelay && mApp->mRelay->IsTransferring(mBoard->ZombieGetID(this))))
		return;
	const auto aPrevious = mElement;
	EndEnemyHexElement();
	LawnApp::CoopOperatorScope coopScope(*mApp, aPrevious.coopOperator);
	SpreadElementPoison(aPrevious.triggerPlant, aPrevious.owner);
}

void Zombie::ResolveElementReaction(const ZombieElementComponent& thePrevious, ElementType theIncoming,
	SeedType theSource, int theOwnerPlayerId, uint8_t theBurnCarry)
{
	using Rules = ZombieElementComponent;
	const int aCol = mBoard->PixelToGridXKeepOnBoard(mX + mWidth / 2, mY);
	if (thePrevious.type == ElementType::Ice)
	{
		FinishFreeze(false);
		if (theIncoming == ElementType::Poison)
			SpreadElementPoison(theSource, theOwnerPlayerId);
		return;
	}
	// EndEnemyHexElement cleared the live slot. Settle the old burn with its own remainder.
	if (thePrevious.type == ElementType::Fire)
		mBurnHelmSplitCarry = theBurnCarry;
	const int aPending = static_cast<int>(thePrevious.dotRemainingScaled / Rules::DamageScale);
	{
		LawnApp::CoopOperatorScope coopScope(*mApp, thePrevious.coopOperator);
		ApplyElementDamage(aPending, thePrevious.triggerPlant, thePrevious.owner, thePrevious.type);
	}
	if (thePrevious.type == ElementType::Fire)
	{
		mBurnHelmSplitCarry = 0;
		if (theIncoming == ElementType::Ice)
			mBoard->AddElementMist(aCol, mRow);
		else if (!IsDeadOrDying())
			mElement.corrosionTicks = Rules::CorrosionDuration;
		return;
	}
	if (theIncoming == ElementType::Ice)
	{
		if (!IsDeadOrDying())
		{
			mElement.type = ElementType::Ice;
			mElement.state = ElementState::Active;
			mElement.gaugeBp = Rules::FullGauge;
			mElement.ticks = Rules::FrostbiteDuration;
			mElement.frostbite = true;
			mElement.triggerPlant = theSource;
			mElement.owner = theOwnerPlayerId < 0 ? mBoard->LocalPlantOwnerId() : theOwnerPlayerId;
			mElement.coopOperator = static_cast<uint8_t>(mApp->mCoopOperator);
			if (mZombieType != ZombieType::ZOMBIE_BOSS && mZombieType != ZOMBIE_PUPPETEER)
				StartTimedFreeze(mElement.ticks);
		}
		return;
	}

	const int aSplash = aPending / 2;
	if (aSplash <= 0)
		return;
	constexpr unsigned int aFlags = 1U << DamageFlags::DAMAGE_BYPASSES_SHIELD;
	for (const ZombieID anId : mBoard->SnapshotZombieIds())
	{
		Zombie* aTarget = mBoard->ZombieTryToGet(anId);
		if (aTarget && aTarget != this && std::abs(aTarget->mRow - mRow) <= 1 &&
			std::abs(mBoard->PixelToGridXKeepOnBoard(aTarget->mX + aTarget->mWidth / 2, aTarget->mY) - aCol) <= 1 &&
			aTarget->CanReceiveMushroomDamage())
			aTarget->TakeDamage(aSplash, aFlags | (1U << DAMAGE_AREA_OR_PIERCING), theSource, DamageTag::Fire, theOwnerPlayerId);
	}
}

void Zombie::ApplyElementDamage(int theDamage, SeedType theSource, int theOwnerPlayerId, ElementType theType)
{
	if (IsPrototypePuppeteerUnit() && (!PrototypeVulnerable() || mBodyHealth <= 0))
		return;
	if (theDamage <= 0 || IsDeadOrDying() || mZombiePhase == PHASE_JACK_IN_THE_BOX_POPPING)
		return;

	constexpr unsigned int aFlags = 1U << DamageFlags::DAMAGE_DOESNT_CAUSE_FLASH;
	if (mElementReactions.mShockedVulnTimer > 0)
		theDamage = AttributeResolution::ApplyIndependentMultiplier(theDamage, ZombieElementComponent::ShockVulnMultiplier);
	theDamage = ApplyEnemyHexDamage(theDamage, false, false, false);
	// Poison starts at the outer helmet, without running direct-hit modifiers or reactions.
	if (theType == ElementType::Poison)
	{
		theDamage = TakeHelmetLayersDamage(theDamage, aFlags, theSource, theOwnerPlayerId, 0, true);
	}
	else if (theType == ElementType::Fire && (mExtraHelmHealth > 0 || (mHelmType != HELMTYPE_NONE && mHelmHealth > 0)))
	{
		// Exact 70/30 Bresenham split across both single bursts and 1-damage DOT ticks.
		// Tier-2 shields (door/newspaper/ladder) are untouched; outer helm -> inner helm -> body overflow.
		const int aScaledHelm = theDamage * 70 + mBurnHelmSplitCarry;
		const int aHelmShare = aScaledHelm / 100;
		mBurnHelmSplitCarry = static_cast<uint8_t>(aScaledHelm % 100);
		const int aBodyShare = theDamage - aHelmShare;
		const int aHelmOverflow = aHelmShare > 0
			? TakeHelmetLayersDamage(aHelmShare, aFlags, theSource, theOwnerPlayerId, 0, true)
			: 0;
		theDamage = aBodyShare + aHelmOverflow;
	}
	if (theDamage <= 0 || IsDeadOrDying())
		return;

	// The boss enters its scripted defeat at one health.
	const bool aBoss = mZombieType == ZombieType::ZOMBIE_BOSS;
	if (aBoss && theType == ElementType::None && theSource == SEED_NONE && mBoard && mBoard->HasAcidRainMutator())
		theDamage = std::min(theDamage, std::max(0, mBodyHealth - 1));
	const bool aDefeated = aBoss ? (!mBoard || !mBoard->IsRelayZombossStage()) &&
		mBodyHealth > 1 && theDamage >= mBodyHealth - 1 : theDamage >= mBodyHealth;
	const bool aCanCredit = !PuppeteerSideTable::IsUnit(mZombieType) && !mMindControlled && theSource != SEED_NONE && mBoard;
	const bool aRemoteOwner = aCanCredit && mApp->mRelay && !mBoard->IsLocalPlantOwner(theOwnerPlayerId);
	const bool aHadHead = mHasHead;
	if (aDefeated && aBoss && aCanCredit && !aRemoteOwner)
		RecordStarKill(theSource, theOwnerPlayerId);

	if (aRemoteOwner && aDefeated && mBoard->HasSnowSkating())
		mBoard->ReportRelayCharmKill(this, theOwnerPlayerId);
	TakeBodyDamage(theDamage, aFlags, theSource, theOwnerPlayerId, -1, 0, true);
	if (aRemoteOwner && mBoard->HasSnowSkating() && aHadHead && (!mHasHead || IsDeadOrDying()))
		mBoard->ReportRelayCharmKill(this, theOwnerPlayerId);
	if (aRemoteOwner && (aDefeated || (aHadHead && (!mHasHead || IsDeadOrDying()))))
	{
		const auto anId = mBoard->ZombieGetID(this);
		const bool anAwardExperience = mBoard->mRelayCreditedKills.insert(anId).second;
		if (aDefeated || anAwardExperience)
			mApp->mRelay->ReportElementKill(anId, mZombieType, theSource, theOwnerPlayerId, anAwardExperience, aDefeated, mInitialArmorExperience);
	}
}

void Zombie::ApplyBurn(int theDamage, SeedType theSource, DamageTag theDamageTag, unsigned int theDamageFlags,
	int theBurnBuildupPercent, int theOwnerPlayerId, int theSourcePlantId, const PlantDamageCritSnapshot* theCritSnapshot,
	const Projectile* theProjectile, ZombieID theReactionOrigin)
{
	if (IsPrototypePuppeteerUnit() && (!PrototypeVulnerable() || mBodyHealth <= 0))
		return;
	if (theSource != SEED_NONE && theOwnerPlayerId < 0 && mApp->mPlantCombatOwner > 0)
		theOwnerPlayerId = mApp->mPlantCombatOwner;
	LawnApp::PlantOwnerScope scope(*mApp, theOwnerPlayerId);
	if (IsVaseDropTarget())
	{
		TakeDamage(theDamage, theDamageFlags, theSource);
		return;
	}
	if (mBoard && mApp->mRelay && mApp->mRelay->IsTransferring(mBoard->ZombieGetID(this)))
		return;
	if (IsDeadOrDying())
		return;
	SetBit(theDamageFlags, DAMAGE_HITS_POPPING_JACK, true);
	SetBit(theDamageFlags, DAMAGE_EXPLOSION, true);
	const bool aSourceResolved = TestBit(theDamageFlags, DAMAGE_SOURCE_RESOLVED);
	const bool aCritical = !aSourceResolved &&
		TryPlantDamageCrit(theDamage, theDamageFlags, theSource, theDamageTag, theOwnerPlayerId, theCritSnapshot, theSourcePlantId);

	const int aDirectDamage = !aSourceResolved && HasFinalExecution(theSource, theDamageFlags, theOwnerPlayerId, theProjectile)
		? AttributeResolution::ApplyIndependentMultiplier(theDamage, FinalExecutionDirectDamageMultiplier()) : theDamage;
	SetBit(theDamageFlags, DAMAGE_SOURCE_RESOLVED, true);
	if (mIsBlindBox)
	{
		if (aDirectDamage <= 0)
			return;
		if (mBodyHealth - aDirectDamage <= 0)
		{
			const int aOverflow = aDirectDamage - mBodyHealth;
			RecordRelayDamage(mBodyHealth, theSource, theOwnerPlayerId, 0, false, TestBit(theDamageFlags, DAMAGE_PYRO_TICK));
			BreakBlindBox(aOverflow, theDamageFlags, theSource, theDamageTag, theOwnerPlayerId,
				theSourcePlantId, theProjectile, true);
			if (aCritical)
			{
				LaunchFamilyCriticalAttack(theSource, theSourcePlantId, theProjectile, 0, theDamageFlags);
				NotifyPlantDamageCrit(theSource, theSourcePlantId, aDirectDamage);
			}
			return;
		}
		TakeDamage(aDirectDamage, theDamageFlags, theSource, theDamageTag, theOwnerPlayerId,
			0, 0, -1, theBurnBuildupPercent, false, theSourcePlantId, 0, true, nullptr, theProjectile, theReactionOrigin);
		if (aCritical)
		{
			LaunchFamilyCriticalAttack(theSource, theSourcePlantId, theProjectile, 0, theDamageFlags);
			NotifyPlantDamageCrit(theSource, theSourcePlantId, aDirectDamage);
		}
		return;
	}
	const auto aVulnerability = (1.0 + (mElement.IsActive(ElementType::Poison) ? 0.10 : 0.0) +
		(mElement.corrosionTicks > 0 ? 0.20 : 0.0)) *
		(mElementReactions.mShockedVulnTimer > 0 ? ZombieElementComponent::ShockVulnMultiplier : 1.0);
	const int aFinalDamage = AttributeResolution::ApplyIndependentMultiplier(aDirectDamage, aVulnerability *
		(theDamageTag == DamageTag::Fire && mElement.IsActive(ElementType::Fire) ? ZombieElementComponent::BurningFireMultiplier : 1.0));

	if (mBodyHealth >= aFinalDamage || mZombieType == ZombieType::ZOMBIE_BOSS ||
		mZombieType == ZombieType::ZOMBIE_PUPPETEER || mZombieType == ZombieType::ZOMBIE_PUPPET ||
		EffectiveExplosionResistBp() > 0 || EffectiveGlobalDrBp() > 0 ||
		(mEnemyHexInitialPoints >= 6 && HasEnemyHex(EnemyHex::DamageCap)) ||
		((!mEnemyHexBarrierTriggered || mEnemyHexBarrierHealth > 0) && HasEnemyHex(EnemyHex::EmergencyBarrier)) ||
		((TestBit(theDamageFlags, DAMAGE_AREA_OR_PIERCING) || theDamageTag == DamageTag::Explosive) &&
			HasEnemyHex(EnemyHex::DeflectiveArmor)) ||
		(theDamageTag == DamageTag::Fire && mElement.state == ElementState::Active && mElement.type != ElementType::Fire) ||
		(theSource == SEED_JALAPENO && FindElementSlot(ElementType::Ice) >= 0 &&
			mElementSlots[FindElementSlot(ElementType::Ice)].mGauge >= 35.0f))
	{
		TakeDamage(aDirectDamage, theDamageFlags, theSource, theDamageTag, theOwnerPlayerId,
			0, 0, -1, theBurnBuildupPercent, false, theSourcePlantId, 0, true, nullptr, theProjectile, theReactionOrigin);
		if (aCritical)
		{
			LaunchFamilyCriticalAttack(theSource, theSourcePlantId, theProjectile, 0, theDamageFlags);
			NotifyPlantDamageCrit(theSource, theSourcePlantId, aFinalDamage);
		}
		return;
	}

	if (theSource == SeedType::SEED_JALAPENO && IsBobsledTeamWithSled())
	{
		// A sled crew must take tile-scoped fire individually. Dismount before a lethal hit
		// so removing one rider cannot remove survivors on tiles outside the fire.
		Zombie* aLeader = mRelatedZombieID == ZombieID::ZOMBIEID_NULL ? this : mBoard->ZombieGet(mRelatedZombieID);
		if (aLeader->mZombiePhase != ZombiePhase::PHASE_BOBSLED_CRASHING)
			aLeader->BobsledCrash();
		for (ZombieID& anId : aLeader->mFollowerZombieID)
		{
			if (Zombie* aRider = mBoard->ZombieTryToGet(anId))
				aRider->mRelatedZombieID = ZombieID::ZOMBIEID_NULL;
			anId = ZombieID::ZOMBIEID_NULL;
		}
	}

	const SeedType aKillSource = !IsDeadOrDying() && !mMindControlled ? theSource : SEED_NONE;
	SpreadPoisonOnDeath();
	RecordRelayDamage(mBodyHealth, aKillSource, theOwnerPlayerId);
	if (aKillSource != SEED_NONE && mBoard &&
		TestBit(theDamageFlags, static_cast<int>(DamageFlags::DAMAGE_PLANT_ATTACK)))
		mBoard->RecordTapDanceHit(theSourcePlantId);
	if (aKillSource != SEED_NONE && mBoard && mHasHead)
	{
		if (mBoard->IsLocalPlantOwner(theOwnerPlayerId))
			mBoard->ReportRelayKill(this);
		else if (theOwnerPlayerId > 0 && (aKillSource == SEED_HYPNOSHROOM || mBoard->HasSnowSkating()))
			mBoard->ReportRelayCharmKill(this, theOwnerPlayerId);
	}

	// Burn instant-kill is a lethal decision point too; contagion must fire
	// before the various burn death sub-paths remove the zombie.
	TryHypnoContagion();

	if (mZombieType == ZombieType::ZOMBIE_SQUASH_HEAD && !mHasHead)
	{
		mApp->RemoveReanimation(mSpecialHeadReanimID);
		mSpecialHeadReanimID = ReanimationID::REANIMATIONID_NULL;
	}

	if (mIceTrapCounter > 0 && theDamageTag != DamageTag::Fire)
	{
		RemoveIceTrap();
	}
	mButteredCounter = std::min(mButteredCounter, 0);

	AttachmentDetachCrossFadeParticleType(mAttachmentID, ParticleEffect::PARTICLE_ZAMBONI_SMOKE, nullptr);
	if (mZombieType == ZOMBIE_BUNGEE)
	{
		if (IsPayloadBungee())
			ReleaseBungeePayload(true);
		else
			BungeeDropPlant();
	}

	if (mZombiePhase == ZombiePhase::PHASE_ZOMBIE_DYING ||
		mZombiePhase == ZombiePhase::PHASE_POLEVAULTER_IN_VAULT ||
		mZombiePhase == ZombiePhase::PHASE_IMP_GETTING_THROWN ||
		mZombiePhase == ZombiePhase::PHASE_RISING_FROM_GRAVE ||
		mZombiePhase == ZombiePhase::PHASE_DANCER_RISING ||
		mZombiePhase == ZombiePhase::PHASE_DOLPHIN_INTO_POOL ||
		mZombiePhase == ZombiePhase::PHASE_DOLPHIN_IN_JUMP ||
		mZombiePhase == ZombiePhase::PHASE_DOLPHIN_RIDING ||
		mZombiePhase == ZombiePhase::PHASE_SNORKEL_INTO_POOL ||
		mZombiePhase == ZombiePhase::PHASE_DIGGER_TUNNELING ||
		mZombiePhase == ZombiePhase::PHASE_DIGGER_TUNNELING_PAUSE_WITHOUT_AXE ||
		mZombiePhase == ZombiePhase::PHASE_DIGGER_RISING ||
		mZombiePhase == ZombiePhase::PHASE_DIGGER_RISE_WITHOUT_AXE ||
		mZombiePhase == ZombiePhase::PHASE_ZOMBIE_MOWERED ||
		mInPool)
	{
		RecordStarKill(aKillSource, theOwnerPlayerId);
		DieWithLoot();
	}
	else if (mZombieType == ZOMBIE_BUNGEE || mZombieType == ZOMBIE_YETI || Zombie::IsZombotany(mZombieType) || IsBobsledTeamWithSled() || IsFlying() || !mHasHead)
	{
		SetAnimRate(0.0f);
		Reanimation* aHeadReanim = mApp->ReanimationTryToGet(mSpecialHeadReanimID);
		if (aHeadReanim)
		{
			aHeadReanim->mAnimRate = 0.0f;
		}

		mZombiePhase = ZombiePhase::PHASE_ZOMBIE_BURNED;
		ClearDeathStatus();
		mPhaseCounter = 300;
		mJustGotShotCounter = 0;
		RecordStarKill(aKillSource, theOwnerPlayerId);
		TryDropGroundArmorOnDeath();
		DropLoot();

		if (mZombieType == ZombieType::ZOMBIE_BALLOON)
		{
			BalloonPropellerHatSpin(false);
		}
	}
	else
	{
		PlayCharredAnimation();

		RecordStarKill(aKillSource, theOwnerPlayerId);
		DieWithLoot();
	}

	if (mZombieType == ZombieType::ZOMBIE_BOBSLED)
	{
		BobsledBurn(theSource);
	}
	if (aCritical)
	{
		LaunchFamilyCriticalAttack(theSource, theSourcePlantId, theProjectile, 0, theDamageFlags);
		NotifyPlantDamageCrit(theSource, theSourcePlantId, aFinalDamage);
	}
}

void Zombie::AttachShield()
{
	const char* aTrackName;
	Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
	if (!aBodyReanim)
		return;
	if (mShieldType == SHIELDTYPE_DOOR || (UsesPlainLayeredTracks() && mShieldType == SHIELDTYPE_NEWSPAPER))
	{
		ShowDoorArms(true);
		ReanimShowPrefix("Zombie_outerarm_screendoor", RENDER_GROUP_OVER_SHIELD);
		aTrackName = "anim_screendoor";
	}
	else if (mShieldType == ShieldType::SHIELDTYPE_NEWSPAPER)
	{
		ReanimShowPrefix("Zombie_paper_hands", RENDER_GROUP_OVER_SHIELD);
		aTrackName = "Zombie_paper_paper";
	}
	else if (mShieldType == ShieldType::SHIELDTYPE_LADDER)
	{
		ReanimShowPrefix("Zombie_outerarm", RENDER_GROUP_OVER_SHIELD);
		aTrackName = "Zombie_ladder_1";
	}
	else
	{
		PVZP_ASSERT(false);
		return;
	}

	aBodyReanim->AssignRenderGroupToTrack(aTrackName,
		UsesPlainLayeredTracks() && mShieldType == SHIELDTYPE_NEWSPAPER ? RENDER_GROUP_HIDDEN : RENDER_GROUP_SHIELD);
}

void Zombie::DetachShield()
{
	mCarriedLadders = 0;
	mDoorReflectionHits = 0;
	mSecondhandArmorMask &= ~0x04u;
	Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
	if (aBodyReanim)
	{
		if (mShieldType == SHIELDTYPE_DOOR || (UsesPlainLayeredTracks() && mShieldType == SHIELDTYPE_NEWSPAPER))
		{
			ReanimShowTrack("anim_screendoor", RENDER_GROUP_HIDDEN);
			aBodyReanim->SetImageOverride("anim_screendoor", nullptr);
			ShowDoorArms(false);
		}
		else if (mShieldType == ShieldType::SHIELDTYPE_NEWSPAPER)
		{
			ReanimShowPrefix("Zombie_paper_hands", RENDER_GROUP_NORMAL);
			ReanimShowTrack("Zombie_paper_paper", RENDER_GROUP_HIDDEN);
		}
		else if (mShieldType == ShieldType::SHIELDTYPE_LADDER)
		{
#ifdef DO_FIX_BUGS
			if (mHasArm)  // fixes lost arms regrowing after a ladder zombie places its ladder
			{
				ReanimShowPrefix("Zombie_outerarm", RENDER_GROUP_NORMAL);
			}
#else
			ReanimShowPrefix("Zombie_outerarm", RENDER_GROUP_NORMAL);
#endif
			mZombiePhase = ZombiePhase::PHASE_ZOMBIE_NORMAL;
			if (mIsEating)
			{
				PlayZombieReanim("anim_eat", ReanimLoopType::REANIM_LOOP, 20, 0.0f);
			}
			else
			{
				StartWalkAnim(0);
			}
		}
		else
		{
			PVZP_ASSERT(false);
		}
	}

	mShieldType = ShieldType::SHIELDTYPE_NONE;
	mShieldHealth = 0;
	if (UsesLayeredArmor())
		mShieldMaxHealth = 0;
}

void Zombie::ReanimShowPrefix(const char* theTrackPrefix, int theRenderGroup)
{
	Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
	if (aBodyReanim)
	{
		aBodyReanim->AssignRenderGroupToPrefix(theTrackPrefix, theRenderGroup);
	}
}

void Zombie::ReanimShowTrack(const char* theTrackName, int theRenderGroup)
{
	Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
	if (aBodyReanim)
	{
		aBodyReanim->AssignRenderGroupToTrack(theTrackName, theRenderGroup);
	}
}

void Zombie::PlayDeathAnim(unsigned int theDamageFlags, bool theAshDeath)
{
	SpreadPoisonOnDeath();
	if (mZombiePhase == ZombiePhase::PHASE_ZOMBIE_DYING || mZombiePhase == ZombiePhase::PHASE_ZOMBIE_BURNED || mZombiePhase == ZombiePhase::PHASE_ZOMBIE_MOWERED)
		return;

	if (IsPayloadBungee())
		ReleaseBungeePayload(true);

	Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
	if (aBodyReanim == nullptr || !aBodyReanim->TrackExists("anim_death"))
	{
		DieNoLoot();
		return;
	}
	if (mZombieType == ZombieType::ZOMBIE_DOLPHIN_RIDER && mZombiePhase != ZombiePhase::PHASE_DOLPHIN_WALKING_IN_POOL)
	{
		DieNoLoot();
		return;
	}
	if (mZombiePhase == ZombiePhase::PHASE_SNORKEL_INTO_POOL || mZombiePhase == ZombiePhase::PHASE_SNORKEL_WALKING)
	{
		DieNoLoot();
		return;
	}

	if (mIceTrapCounter > 0)
		AddAttachedParticle(75, 106, ParticleEffect::PARTICLE_ICE_TRAP_RELEASE);
	ClearDeathStatus();

	if (TestBit(theDamageFlags, static_cast<int>(DamageFlags::DAMAGE_DOESNT_LEAVE_BODY)))
	{
		if (mZombieType != ZombieType::ZOMBIE_BOSS && mZombieType != ZombieType::ZOMBIE_GARGANTUAR && mZombieType != ZombieType::ZOMBIE_REDEYE_GARGANTUAR)
		{
			DieNoLoot();
			return;
		}
	}

	if (mZombieType == ZombieType::ZOMBIE_POGO)
	{
		mAltitude = 0.0f;
	}

	AttachmentReanimTypeDie(mAttachmentID, ReanimationType::REANIM_ZOMBIE_SURPRISE);
	StopEating();

	if (mShieldType != ShieldType::SHIELDTYPE_NONE)
	{
		DropShield(1U);
	}
	if (mZombieType == ZombieType::ZOMBIE_SQUASH_HEAD && !mHasHead)
	{
		mApp->RemoveReanimation(mSpecialHeadReanimID);
		mSpecialHeadReanimID = ReanimationID::REANIMATIONID_NULL;
	}

	const auto aGroundPhase = mThrowMotion == ZombieThrowMotion::None ? mZombiePhase : mPhaseBeforeThrow;
	mDeathBoxPending = mZombieType == ZOMBIE_JACK_IN_THE_BOX && aGroundPhase == PHASE_JACK_IN_THE_BOX_RUNNING &&
		!theAshDeath && HasEnemyHex(EnemyHex::JackDeathBox);
	if (mThrowMotion != ZombieThrowMotion::None)
	{
		mThrowMotion = ZombieThrowMotion::None;
		mAltitude = IsOnHighGround() ? HIGH_GROUND_HEIGHT : 0.0f;
	}
	mVelX = 0.0f;
	mZombiePhase = ZombiePhase::PHASE_ZOMBIE_DYING;
	if (mZombieHeight == ZombieHeight::HEIGHT_ZOMBIQUARIUM)
	{
		PlayZombieReanim("anim_aquarium_death", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 14.0f);
		return;
	}
	if (mZombieHeight == ZombieHeight::HEIGHT_UP_LADDER)
	{
		mZombieHeight = ZombieHeight::HEIGHT_FALLING;
	}

	float aDeathAnimRate;
	if (mZombieType == ZombieType::ZOMBIE_FOOTBALL)
	{
		aDeathAnimRate = 24.0f;
	}
	else if (mZombieType == ZombieType::ZOMBIE_GARGANTUAR || mZombieType == ZombieType::ZOMBIE_REDEYE_GARGANTUAR)
	{
		aDeathAnimRate = 14.0f;
		mApp->PlayFoley(FoleyType::FOLEY_GARGANTUDEATH);
	}
	else if (mZombieType == ZombieType::ZOMBIE_SNORKEL)
	{
		aDeathAnimRate = 14.0f;
	}
	else if (mZombieType == ZombieType::ZOMBIE_DIGGER)
	{
		aDeathAnimRate = 18.0f;
	}
	else if (mZombieType == ZombieType::ZOMBIE_YETI)
	{
		aDeathAnimRate = 14.0f;
	}
	else if (mZombieType == ZombieType::ZOMBIE_BOSS)
	{
		aDeathAnimRate = 18.0f;

		BossDie();
		Reanimation* aHeadReanim = mApp->ReanimationGet(mSpecialHeadReanimID);
		aHeadReanim->PlayReanim("anim_death", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, aDeathAnimRate);
	}
	else
	{
		aDeathAnimRate = RandRangeFloat(24.0f, 30.0f);
	}

	const char* aDeathTrackName = "anim_death";
	int aDeathAnimHit = Rand(100);
	bool aCanDoSuperLongDeath = mApp->HasFinishedAdventure() || mBoard->mLevel > 5;
	if (mInPool && aBodyReanim->TrackExists("anim_waterdeath"))
	{
		aDeathTrackName = "anim_waterdeath";
		ReanimIgnoreClipRect("Zombie_duckytube", false);
	}
	else if (!mDeathBoxPending && aDeathAnimHit == 99 && aBodyReanim->TrackExists("anim_superlongdeath") && aCanDoSuperLongDeath && mChilledCounter == 0 && mBoard->CountZombiesOnScreen() <= 5)
	{
		aDeathAnimRate = 14.0f;
		aDeathTrackName = "anim_superlongdeath";
	}
	else if (!mDeathBoxPending && aDeathAnimHit > 50 && aBodyReanim->TrackExists("anim_death2"))
	{
		aDeathTrackName = "anim_death2";
	}

	PlayZombieReanim(aDeathTrackName, ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, aDeathAnimRate);
	ReanimShowPrefix("anim_tongue", RENDER_GROUP_HIDDEN);
}

void Zombie::DoDaisies()
{
	if (IsWalkingBackwards())
		return;

	if (mInPool)
		return;

	if (mZombieType == ZombieType::ZOMBIE_BOBSLED || mZombieType == ZombieType::ZOMBIE_ZAMBONI || mZombieType == ZombieType::ZOMBIE_CATAPULT)
		return;

	if (mBoard->StageHasRoof())
		return;

	float aOffsetX = 20.0f;
	float aOffsetY = 100.0f;
	if (mZombieType == ZombieType::ZOMBIE_FOOTBALL || mZombieType == ZombieType::ZOMBIE_DANCER || mZombieType == ZombieType::ZOMBIE_BACKUP_DANCER)
	{
		aOffsetX += 160.0f;
	}
	else if (mZombieType == ZombieType::ZOMBIE_POGO)
	{
		aOffsetY += 120.0f;
	}
	else if (mZombieType == ZombieType::ZOMBIE_BALLOON)
	{
		aOffsetY += 30.0f;
		aOffsetX += 110.0f;
	}
	if (mBoard->StageHasGraveStones())
	{
		aOffsetY += 15.0f;
	}

	int aRenderPosition = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_GRAVE_STONE, mRow, 5);
	mApp->AddPvzpParticle(mX + aOffsetX, mY + aOffsetY, aRenderPosition, ParticleEffect::PARTICLE_ZOMBIE_DAISIES);
}

void Zombie::ClearDeathStatus()
{
	ZombieCcImmunitySideTable::Erase(*this);
	TombRaiserSideTable::Erase(*this);
	mElement = {};
	mElementSlots[0] = {};
	mElementSlots[1] = {};
	mElementReactions = {};
	mElementResistance = {};
	mBurnHelmSplitCarry = 0;
	mHasIceShroomAftershock = false;
	mIceShroomOwnerPlayerId = -1;
	mIceShroomDamageBonusPercent = 0;
	mIceShroomRelaySequence = 0;
	mIceTrapCounter = mChilledCounter = mButteredCounter = mPlantStunTimer = 0;
	mFrostPulseCooldown = 0;
	kelpSlowTimer = spikeSlowTimer = 0;
	mGarlicWeakTimer = mCorrodedTimer = mCorrodeBonusPercent = mCorrodeArmorExtraPercent = 0;
	mDeathMarks = 0;
	mJackRushing = false;
	if (mYuckyFace && mApp->ReanimationTryToGet(mBodyReanimID))
		ShowYuckyFace(false);
	mYuckyFace = false;
	mYuckyFaceCounter = 0;
}

void Zombie::ExplodeDeathBox()
{
	mDeathBoxPending = false;
	const int aOffset = ActiveGameConfig::Int("enemy_hexes.jack_death_box.offset_px", -70, -240, 0);
	const auto aMultiplier = ActiveGameConfig::Number("enemy_hexes.jack_death_box.damage_multiplier", 1.0, 0.0, 10.0);
	const int aX = std::max(0, mX + mWidth / 2 + aOffset);
	float aBoxX = 0.0f;
	float aBoxY = mPosY + mHeight * 0.5f;
	if (auto* aBody = mApp->ReanimationTryToGet(mBodyReanimID);
		aBody && aBody->TrackExists("Zombie_jackbox_box"))
		GetTrackPosition("Zombie_jackbox_box", aBoxX, aBoxY);
	const int aY = static_cast<int>(std::lround(aBoxY));
	if (aMultiplier > 0.0)
	{
		const int aDamage = AttributeResolution::ApplyIndependentMultiplier(1800, aMultiplier);
		mBoard->KillAllPlantsInRadius(aX, aY, JACK_IN_THE_BOX_PLANT_RADIUS, this, aDamage);
		mBoard->KillAllZombiesInRadius(mRow, aX, aY, JACK_IN_THE_BOX_ZOMBIE_RADIUS, 1, true, 255,
			aDamage, SEED_NONE, 1.0, 0, -1, DamageTag::Explosive);
	}
	mApp->AddPvzpParticle(aX, aY, Board::MakeRenderOrder(RENDER_LAYER_TOP, 0, 0), PARTICLE_JACKEXPLODE);
	mApp->PlayFoley(FOLEY_EXPLOSION);
	mBoard->ShakeBoard(4, -6);
	if (mApp->IsScaryPotterLevel())
		mBoard->mChallenge->ScaryPotterJackExplode(aX, aY);
}

void Zombie::UpdateDeath()
{
	Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
	if (aBodyReanim == nullptr || aBodyReanim->mDead)
	{
		DieNoLoot();
		return;
	}

	if (mDeathBoxPending && aBodyReanim->ShouldTriggerTimedEvent(JACK_DEATH_FALL_TIME))
		ExplodeDeathBox();

	if (aBodyReanim->mAnimRate <= 0.0f)
		aBodyReanim->mAnimRate = mOriginalAnimRate > 0.0f ? mOriginalAnimRate : 24.0f;

	if (mZombieHeight == ZombieHeight::HEIGHT_FALLING)
	{
		UpdateZombieFalling();
	}
	if (mZombieType == ZombieType::ZOMBIE_GARGANTUAR || mZombieType == ZombieType::ZOMBIE_REDEYE_GARGANTUAR)
	{
		if (aBodyReanim->ShouldTriggerTimedEvent(0.89f))
		{
			mBoard->ShakeBoard(0, 3);
		}
		else if (aBodyReanim->ShouldTriggerTimedEvent(0.98f))
		{
			mBoard->ShakeBoard(0, 1);
		}
	}

	if (!mInPool)
	{
		float aFallTime;
		switch (mZombieType)
		{
		case ZombieType::ZOMBIE_SNORKEL:
		case ZombieType::ZOMBIE_ZAMBONI:
		case ZombieType::ZOMBIE_DOLPHIN_RIDER:
		case ZombieType::ZOMBIE_BUNGEE:
		case ZombieType::ZOMBIE_CATAPULT:
		case ZombieType::ZOMBIE_IMP:
		case ZombieType::ZOMBIE_BOSS:
			aFallTime = -1.0f;
			break;

		case ZOMBIE_EXPLORER:
		case ZOMBIE_TOMB_RAISER:
			aFallTime = 0.77f;
			break;

		case ZombieType::ZOMBIE_NORMAL:
		case ZombieType::ZOMBIE_FLAG:
		case ZombieType::ZOMBIE_TRAFFIC_CONE:
		case ZombieType::ZOMBIE_PAIL:
		case ZombieType::ZOMBIE_DOOR:
		case ZombieType::ZOMBIE_PEA_HEAD:
		case ZombieType::ZOMBIE_WALLNUT_HEAD:
		case ZombieType::ZOMBIE_TALLNUT_HEAD:
		case ZombieType::ZOMBIE_JALAPENO_HEAD:
		case ZombieType::ZOMBIE_GATLING_HEAD:
		case ZombieType::ZOMBIE_SQUASH_HEAD:
		case ZombieType::ZOMBIE_DUCKY_TUBE:
			if (aBodyReanim->IsAnimPlaying("anim_superlongdeath"))
			{
				aFallTime = 0.788f;
			}
			else if (aBodyReanim->IsAnimPlaying("anim_death2"))
			{
				aFallTime = 0.71f;
			}
			else
			{
				aFallTime = 0.77f;
			}
			break;

		case ZombieType::ZOMBIE_POLEVAULTER:
			aFallTime = 0.68f;
			break;

		case ZombieType::ZOMBIE_FOOTBALL:
			aFallTime = 0.52f;
			break;

		case ZombieType::ZOMBIE_NEWSPAPER:
			aFallTime = 0.63f;
			break;

		case ZombieType::ZOMBIE_DANCER:
		case ZombieType::ZOMBIE_BACKUP_DANCER:
			aFallTime = 0.83f;
			break;

		case ZombieType::ZOMBIE_BOBSLED:
			aFallTime = 0.81f;
			break;

		case ZombieType::ZOMBIE_JACK_IN_THE_BOX:
			aFallTime = JACK_DEATH_FALL_TIME;
			break;

		case ZombieType::ZOMBIE_BALLOON:
			aFallTime = 0.68f;
			break;

		case ZombieType::ZOMBIE_DIGGER:
			aFallTime = 0.85f;
			break;

		case ZombieType::ZOMBIE_POGO:
			aFallTime = 0.84f;
			break;

		case ZombieType::ZOMBIE_YETI:
			aFallTime = 0.68f;
			break;

		case ZombieType::ZOMBIE_LADDER:
			aFallTime = 0.62f;
			break;

		case ZombieType::ZOMBIE_GARGANTUAR:
		case ZombieType::ZOMBIE_REDEYE_GARGANTUAR:
			aFallTime = 0.86f;
			break;

		default:
			aFallTime = -1.0f;
			break;
		}

		if (aFallTime > 0 && aBodyReanim->ShouldTriggerTimedEvent(aFallTime))
		{
			mApp->PlayFoley(FoleyType::FOLEY_ZOMBIE_FALLING);
			if (mZombieType == ZombieType::ZOMBIE_GARGANTUAR || mZombieType == ZombieType::ZOMBIE_REDEYE_GARGANTUAR)
			{
				mApp->PlayFoley(FoleyType::FOLEY_THUMP);
			}

			if (mBoard->mDaisyMode)
			{
				DoDaisies();
			}
		}
	}

	if (mZombieType == ZombieType::ZOMBIE_BOSS)
	{
		if (aBodyReanim->ShouldTriggerTimedEvent(0.1f) ||
			aBodyReanim->ShouldTriggerTimedEvent(0.12f) ||
			aBodyReanim->ShouldTriggerTimedEvent(0.15f) ||
			aBodyReanim->ShouldTriggerTimedEvent(0.19f) ||
			aBodyReanim->ShouldTriggerTimedEvent(0.2f) ||
			aBodyReanim->ShouldTriggerTimedEvent(0.26f) ||
			aBodyReanim->ShouldTriggerTimedEvent(0.3f) ||
			aBodyReanim->ShouldTriggerTimedEvent(0.4f) ||
			aBodyReanim->ShouldTriggerTimedEvent(0.42f) ||
			aBodyReanim->ShouldTriggerTimedEvent(0.5f) ||
			aBodyReanim->ShouldTriggerTimedEvent(0.58f) ||
			aBodyReanim->ShouldTriggerTimedEvent(0.61f) ||
			aBodyReanim->ShouldTriggerTimedEvent(0.71f))
		{
			float aExplosionPosX = RandRangeFloat(600.0f, 750.0f);
			float aExplosionPosY = RandRangeFloat(50.0f, 300.0f);
			mApp->AddPvzpParticle(aExplosionPosX, aExplosionPosY, static_cast<int>(RenderLayer::RENDER_LAYER_TOP), ParticleEffect::PARTICLE_BOSS_EXPLOSION);
			mApp->PlayFoley(FoleyType::FOLEY_BOSS_EXPLOSION_SMALL);
		}

		Reanimation* aHeadReanim = mApp->ReanimationTryToGet(mSpecialHeadReanimID);
		if (aBodyReanim->ShouldTriggerTimedEvent(0.93f))
		{
			mBoard->ShakeBoard(1, 2);
			mApp->PlayFoley(FoleyType::FOLEY_BOSS_EXPLOSION_SMALL);
			mApp->PlayFoley(FoleyType::FOLEY_THUMP);
		}

		if (aBodyReanim->ShouldTriggerTimedEvent(0.99f))
		{
			aHeadReanim->PlayReanim("anim_flag", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 30.0f);
		}

		if (aHeadReanim->IsAnimPlaying("anim_flag") && aHeadReanim->mLoopCount > 0)
		{
			aHeadReanim->PlayReanim("anim_flag_loop", ReanimLoopType::REANIM_LOOP, 20, 17.0f);
		}

		if (aBodyReanim->mLoopCount > 0)
		{
			DropLoot();
		}
	}

	if (mZombieType == ZombieType::ZOMBIE_ZAMBONI && mPhaseCounter > 0)
	{
		mPhaseCounter--;
		if (mPhaseCounter == 0)
		{
			aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
			if (aBodyReanim->IsTrackShowing("anim_wheelie2"))
			{
				mApp->AddPvzpParticle(mPosX + 80.0f, mPosY + 60.0f, mRenderOrder + 1, ParticleEffect::PARTICLE_ZAMBONI_EXPLOSION2);
			}
			else
			{
				mApp->AddPvzpParticle(mPosX + 80.0f, mPosY + 60.0f, mRenderOrder + 1, ParticleEffect::PARTICLE_ZAMBONI_EXPLOSION);
			}

			DieWithLoot();
			mApp->PlayFoley(FoleyType::FOLEY_EXPLOSION);
		}
	}
	else if (mZombieType == ZombieType::ZOMBIE_CATAPULT)
	{
		mPhaseCounter--;
		if (mPhaseCounter == 0)
		{
			mApp->AddPvzpParticle(mPosX + 80.0f, mPosY + 60.0f, mRenderOrder + 1, ParticleEffect::PARTICLE_CATAPULT_EXPLOSION);
			DieWithLoot();
			mApp->PlayFoley(FoleyType::FOLEY_EXPLOSION);
		}
	}
	else if (mZombieFade == -1 && aBodyReanim->mLoopCount > 0 && mZombieType != ZombieType::ZOMBIE_BOSS)
	{
		mZombieFade = mInPool ? 10 : 100;
	}
}

void Zombie::UpdateMowered()
{
	Reanimation* aMoweredReanim = mApp->ReanimationTryToGet(mMoweredReanimID);
	if (aMoweredReanim == nullptr || aMoweredReanim->mLoopCount > 0)
	{
		DropHead(0U);
		DropArm(0U);
		DieWithLoot();
	}
}

bool Zombie::HasShadow()
{
	if (mZombiePhase == ZombiePhase::PHASE_ZOMBIE_DYING ||
		mZombiePhase == ZombiePhase::PHASE_DIGGER_RISING ||
		mZombiePhase == ZombiePhase::PHASE_DIGGER_TUNNELING_PAUSE_WITHOUT_AXE ||
		mZombiePhase == ZombiePhase::PHASE_DIGGER_RISE_WITHOUT_AXE ||
		mZombiePhase == ZombiePhase::PHASE_DIGGER_TUNNELING ||
		mZombiePhase == ZombiePhase::PHASE_RISING_FROM_GRAVE ||
		mZombiePhase == ZombiePhase::PHASE_DANCER_RISING ||
		mZombiePhase == ZombiePhase::PHASE_BOBSLED_BOARDING ||
		mZombiePhase == ZombiePhase::PHASE_POLEVAULTER_IN_VAULT ||
		mZombiePhase == ZombiePhase::PHASE_DOLPHIN_INTO_POOL ||
		mZombiePhase == ZombiePhase::PHASE_SNORKEL_INTO_POOL)
		return false;

	if (mZombieType == ZombieType::ZOMBIE_ZAMBONI ||
		mZombieType == ZombieType::ZOMBIE_CATAPULT ||
		mZombieType == ZombieType::ZOMBIE_BOSS)
		return false;

	if (mZombieType == ZombieType::ZOMBIE_BUNGEE)
	{
		if (!IsOnBoard() || mHitUmbrella)
		{
			return false;
		}
	}

	if (mZombieHeight == ZombieHeight::HEIGHT_DRAGGED_UNDER ||
		mZombieHeight == ZombieHeight::HEIGHT_IN_TO_CHIMNEY ||
		mZombieHeight == ZombieHeight::HEIGHT_GETTING_BUNGEE_DROPPED)
		return false;

	if (mInPool)
		return false;

	return mApp->mGameMode != GameMode::GAMEMODE_CHALLENGE_INVISIGHOUL || mFromWave == Zombie::ZOMBIE_WAVE_UI;
}

bool Zombie::SetupDrawZombieWon(Graphics* g)
{
	if (mFromWave != Zombie::ZOMBIE_WAVE_WINNER)
		return true;

	if (!mBoard->mCutScene->ShowZombieWalking())
		return false;

	switch (mBoard->mBackground)
	{
	case BackgroundType::BACKGROUND_1_DAY:
	case BackgroundType::BACKGROUND_2_NIGHT:
		g->ClipRect(-123 - mX, -mY, BOARD_WIDTH, BOARD_HEIGHT);
		break;
	case BackgroundType::BACKGROUND_3_POOL:
	case BackgroundType::BACKGROUND_4_FOG:
		g->ClipRect(-172 - mX, -mY, BOARD_WIDTH, BOARD_HEIGHT);
		break;
	case BackgroundType::BACKGROUND_5_ROOF:
	case BackgroundType::BACKGROUND_6_BOSS:
		g->ClipRect(-220 - mX, -mY, BOARD_WIDTH, 187);
		break;
	default:
		break;
	}

	return true;
}

void Zombie::DrawShadow(Graphics* g)
{
	if (const auto* st = PuppeteerSideTable::TryGet(*this);
		st && (st->boss == 1 || st->boss == 11) && mFromWave == ZOMBIE_WAVE_PUPPETEER)
		return;

	ZombieDrawPosition aDrawPos;
	GetDrawPos(aDrawPos);
	if (mApp->mGameScene == GameScenes::SCENE_ZOMBIES_WON && !SetupDrawZombieWon(g))
		return;

	// shadows look really dumb in Zombiquarium
	if (mApp->mGameMode == GAMEMODE_CHALLENGE_ZOMBIQUARIUM) return;

	int aShadowType = 0;
	float aShadowOffsetX = aDrawPos.mImageOffsetX + GetKnockbackDrawOffset();
	float aShadowOffsetY = aDrawPos.mImageOffsetY + aDrawPos.mBodyY;
	float aScale = mScaleZombie;
	aShadowOffsetX += mScaleZombie * 20.0f - 20.0f;
	if (IsOnBoard() && mBoard->StageIsNight())
	{
		aShadowType = 1;
	}

	if (mZombieType == ZombieType::ZOMBIE_FOOTBALL)
	{
		if (IsWalkingBackwards())
		{
			aShadowOffsetX -= 11.0f * mScaleZombie;
		}
		else
		{
			aShadowOffsetX += 20.0f + 21.0f * mScaleZombie;
		}
		aShadowOffsetY += 16.0f;
	}
	else if (mZombieType == ZombieType::ZOMBIE_NEWSPAPER)
	{
		if (IsWalkingBackwards())
		{
			aShadowOffsetX += 5.0f;
		}
		else
		{
			aShadowOffsetX += 29.0f;
		}
	}
	else if (mZombieType == ZombieType::ZOMBIE_POLEVAULTER)
	{
		if (IsWalkingBackwards())
		{
			aShadowOffsetX += -5.0f;
		}
		else
		{
			aShadowOffsetX += 36.0f;
		}
		aShadowOffsetY += 11.0f;
	}
	else if (mZombieType == ZombieType::ZOMBIE_BOBSLED)
	{
		if (IsWalkingBackwards())
		{
			aShadowOffsetX += 13.0f;
		}
		else
		{
			aShadowOffsetX += 20.0f;
		}
		aShadowOffsetY += 13.0f;
	}
	else if (mZombieType == ZombieType::ZOMBIE_IMP)
	{
		aScale *= 0.6f;
		aShadowOffsetY += 7.0f;
		if (IsWalkingBackwards())
		{
			aShadowOffsetX += 13.0f;
		}
		else
		{
			aShadowOffsetX += 25.0f;
		}
	}
	else if (mZombieType == ZombieType::ZOMBIE_DIGGER)
	{
		aShadowOffsetY += 5.0f;
		if (IsWalkingBackwards())
		{
			aShadowOffsetX += 14.0f;
		}
		else
		{
			aShadowOffsetX += 17.0f;
		}
	}
	else if (mZombieType == ZombieType::ZOMBIE_SNORKEL)
	{
		aShadowOffsetY += 5.0f;
		if (IsWalkingBackwards())
		{
			aShadowOffsetX -= 2.0f;
		}
		else
		{
			aShadowOffsetX += 35.0f;
		}
	}
	else if (mZombieType == ZombieType::ZOMBIE_DOLPHIN_RIDER)
	{
		aShadowOffsetY += 11.0f;
		if (IsWalkingBackwards())
		{
			aShadowOffsetX += 15.0f;
		}
		else
		{
			aShadowOffsetX += 19.0f;
		}
	}
	else if (mZombieType == ZombieType::ZOMBIE_YETI)
	{
		aShadowOffsetY += 20.0f;
		if (IsWalkingBackwards())
		{
			aShadowOffsetX += 20.0f;
		}
		else
		{
			aShadowOffsetX += 3.0f;
		}
	}
	else if (mZombieType == ZombieType::ZOMBIE_GARGANTUAR || mZombieType == ZombieType::ZOMBIE_REDEYE_GARGANTUAR)
	{
		aScale *= 1.5f;
		aShadowOffsetX += 27.0f;
		aShadowOffsetY += 7.0f;
	}
	else if (mApp->ReanimationTryToGet(mBodyReanimID) != nullptr)
	{
		if (IsWalkingBackwards())
		{
			aShadowOffsetX += 11.0f;
		}
		else
		{
			aShadowOffsetX += 23.0f;
		}
	}
	else
	{
		if (IsWalkingBackwards())
		{
			aShadowOffsetX -= 2.0f;
		}
		else
		{
			aShadowOffsetX += 35.f;
		}
	}

	if (mZombieType == ZombieType::ZOMBIE_NEWSPAPER)
	{
		aShadowOffsetY += 4.0f;
	}
	else if (mZombieType == ZombieType::ZOMBIE_BALLOON)
	{
		aShadowOffsetY += 13.0f;
	}
	else if (mZombieType == ZombieType::ZOMBIE_BUNGEE)
	{
		aShadowOffsetX -= 12.0f;
		aScale = PvzpAnimateCurveFloat(BUNGEE_ZOMBIE_HEIGHT - 1000, 100, mAltitude, 0.1f, 1.5f, PvzpCurves::CURVE_LINEAR);
	}

	if (mZombieHeight == ZombieHeight::HEIGHT_UP_LADDER || mZombieHeight == ZombieHeight::HEIGHT_FALLING ||
		mZombiePhase == ZombiePhase::PHASE_IMP_GETTING_THROWN || mZombieType == ZombieType::ZOMBIE_BUNGEE || IsBouncingPogo() || IsFlying())
	{
		aShadowOffsetY += mAltitude;
		if (mOnHighGround)
		{
			aShadowOffsetY -= HIGH_GROUND_HEIGHT;
		}
	}

	const int aShadowFadeAlpha = GetWidescreenSpawnFadeAlpha();
	if (aShadowFadeAlpha <= 0)
		return;
	Graphics aShadowG(*g);
	if (aShadowFadeAlpha < 255)
	{
		aShadowG.SetColorizeImages(true);
		aShadowG.SetColor(Color(255, 255, 255, aShadowFadeAlpha));
	}
	DrawShadow(&aShadowG, aShadowOffsetX, aShadowOffsetY, aScale, aShadowType != 0, mInPool);
	g->ClearClipRect();
}

void Zombie::DrawShadow(Graphics* g, float x, float y, float scale, bool night, bool pool)
{
	Image* image = pool ? IMAGE_WHITEWATER_SHADOW : night ? IMAGE_PLANTSHADOW2 : IMAGE_PLANTSHADOW;
	PvzpDrawImageCenterScaledF(g, image, x, y + (pool ? 67.0f : 92.0f), scale, scale);
}

void Zombie::DrawEnemyHexBarrier(Graphics* g, int x, int y, int width)
{
	if (!g || width <= 0)
		return;
	g->SetColor(Color(139, 221, 251, 200));
	g->DrawLine(x + width / 4, y, x + 3 * width / 4, y);
	g->DrawLine(x + width / 8, y + 10, x + width / 4, y);
	g->DrawLine(x + 3 * width / 4, y, x + 7 * width / 8, y + 10);
}

void Zombie::GetTrackPosition(const char* theTrackName, float& thePosX, float& thePosY)
{
	Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
	if (aBodyReanim == nullptr)
	{
		thePosX = mPosX;
		thePosY = mPosY;
		return;
	}

	if ((mZombieType == ZOMBIE_EXPLORER || mZombieType == ZOMBIE_TOMB_RAISER) &&
		std::string_view(theTrackName) == "anim_head1" &&
		!aBodyReanim->TrackExists(theTrackName))
	{
		static constexpr const char* kExplorerSkulls[] = {
			"part_head_zombie_expl_skull@r21", "part_head_zombie_expl_skull@r22", nullptr, nullptr
		};
		static constexpr const char* kTombRaiserSkulls[] = {
			"part_head_zombie_egypt_tr_head_top@r16", "part_head_zombie_egypt_tr_head_top@r17",
			"part_head_zombie_egypt_tr_head_top@r18", "part_head_zombie_egypt_tr_head_top@r19"
		};
		const char* const* skulls = mZombieType == ZOMBIE_EXPLORER ? kExplorerSkulls : kTombRaiserSkulls;
		for (int i = 0; i < 4 && skulls[i]; ++i)
		{
			ArmorTrackPose pose;
			if (ReadArmorTrackPose(aBodyReanim, skulls[i], pose))
			{
				// Anchor butter at the head crown.
				thePosX = mPosX + pose.matrix.m02 + 48.5f * pose.matrix.m00 + 24.0f * pose.matrix.m01;
				thePosY = mPosY + pose.matrix.m12 + 48.5f * pose.matrix.m10 + 24.0f * pose.matrix.m11;
				return;
			}
		}
		thePosX = mPosX + 54;
		thePosY = mPosY + 18 - mAltitude;
		return;
	}
	int aTrackIndex = aBodyReanim->FindTrackIndex(theTrackName);
	SexyTransform2D aMatrix;
	aBodyReanim->GetTrackMatrix(aTrackIndex, aMatrix);
	thePosX = aMatrix.m02 + mPosX;
	thePosY = aMatrix.m12 + mPosY;
}

bool Zombie::IsFlying()
{
	return mZombiePhase == ZombiePhase::PHASE_BALLOON_FLYING || mZombiePhase == ZombiePhase::PHASE_BALLOON_POPPING;
}

int Zombie::GetBobsledPosition()
{
	if (mZombieType != ZombieType::ZOMBIE_BOBSLED)
	{
		return -1;
	}

	if (mRelatedZombieID == ZombieID::ZOMBIEID_NULL && mFollowerZombieID[0] == ZombieID::ZOMBIEID_NULL)
	{
		return -1;
	}

	if (mRelatedZombieID == ZombieID::ZOMBIEID_NULL)
	{
		return 0;
	}

	ZombieID anId = mBoard->ZombieGetID(this);
	Zombie* aLeaderZombie = mBoard->ZombieGet(mRelatedZombieID);
	for (int i = 0; i < NUM_BOBSLED_FOLLOWERS; i++)
	{
		if (aLeaderZombie->mFollowerZombieID[i] == anId)
		{
			return i + 1;
		}
	}

	PVZP_ASSERT(false);

	unreachable();
}

bool Zombie::IsBobsledTeamWithSled()
{
	return GetBobsledPosition() != -1;
}

bool Zombie::IsDeadOrDying()
{
	return
		mDead ||
		mZombiePhase == ZombiePhase::PHASE_ZOMBIE_DYING ||
		mZombiePhase == ZombiePhase::PHASE_ZOMBIE_BURNED ||
		mZombiePhase == ZombiePhase::PHASE_ZOMBIE_MOWERED;
}

void Zombie::UpdateZombieChimney()
{
	if (mBoard->mBackground == BackgroundType::BACKGROUND_5_ROOF || mBoard->mBackground == BackgroundType::BACKGROUND_6_BOSS)
	{
		mAltitude = PvzpAnimateCurve(4000, 5000, mBoard->mCutScene->mCutsceneTime, 200, 0, PvzpCurves::CURVE_EASE_IN);
	}
}

void Zombie::WalkIntoHouse()
{
	AttachmentDetachCrossFadeParticleType(mAttachmentID, ParticleEffect::PARTICLE_ZAMBONI_SMOKE, nullptr);
	mFromWave = Zombie::ZOMBIE_WAVE_WINNER;
	ReanimReenableClipping();

	if (mZombiePhase == ZombiePhase::PHASE_POLEVAULTER_PRE_VAULT)
	{
		mZombiePhase = ZombiePhase::PHASE_POLEVAULTER_POST_VAULT;
		StartWalkAnim(0);
	}

	if (mBoard->mBackground == BackgroundType::BACKGROUND_1_DAY || mBoard->mBackground == BackgroundType::BACKGROUND_2_NIGHT ||
		mBoard->mBackground == BackgroundType::BACKGROUND_3_POOL || mBoard->mBackground == BackgroundType::BACKGROUND_4_FOG)
	{
		mPosY = 290.0f;
		mRenderOrder = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_ZOMBIE, 2, 0);

		if (mZombieType == ZombieType::ZOMBIE_GARGANTUAR || mZombieType == ZombieType::ZOMBIE_REDEYE_GARGANTUAR)
		{
			mPosY += 30.0f;
		}
		else if (mZombiePhase == ZombiePhase::PHASE_POLEVAULTER_PRE_VAULT)
		{
			mPosX += 35.0f;
		}
		else if (mZombieType == ZombieType::ZOMBIE_ZAMBONI)
		{
			mPosY += 15.0f;
		}

		if (mBoard->StageHasPool())
		{
			if (mZombieType == ZombieType::ZOMBIE_FOOTBALL)
			{
				mPosX -= 10.0f;
			}
			else
			{
				mPosX -= 80.0f;
			}
		}
	}
	else if (mBoard->mBackground == BackgroundType::BACKGROUND_5_ROOF || mBoard->mBackground == BackgroundType::BACKGROUND_6_BOSS)
	{
		mPosX = -180.0f;
		mPosY = 250.0f;
		mZombieHeight = ZombieHeight::HEIGHT_IN_TO_CHIMNEY;
		mRenderOrder = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_GRAVE_STONE, 0, 2);

		if (mZombieType == ZombieType::ZOMBIE_GARGANTUAR || mZombieType == ZombieType::ZOMBIE_REDEYE_GARGANTUAR)
		{
			mPosY += 5.0f;
		}
		else if (mZombieType == ZombieType::ZOMBIE_FOOTBALL)
		{
			mPosX -= 14.0f;
		}
		else if (mZombieType == ZombieType::ZOMBIE_ZAMBONI)
		{
			mPosX -= 28.0f;
		}

		Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
		if (aBodyReanim && aBodyReanim->TrackExists("anim_idle") && mZombieType != ZombieType::ZOMBIE_POLEVAULTER)
		{
			PlayZombieReanim("anim_idle", ReanimLoopType::REANIM_LOOP, 0, 15.0f);
		}
	}
}

void Zombie::BossPlayIdle()
{
	mZombiePhase = ZombiePhase::PHASE_BOSS_IDLE;
	mPhaseCounter = RandRangeInt(100, 200);
	PlayZombieReanim("anim_idle", ReanimLoopType::REANIM_LOOP, 0, 6.0f);
}

void Zombie::DrawBossFireBall(Graphics* g)
{
	MakeParentGraphicsFrame(g);

	for (const auto& aBall : mBossFireballs)
	{
		Reanimation* aFireBallReanim = mApp->ReanimationTryToGet(aBall.reanimId);
		if (!aFireBallReanim)
			continue;
		aFireBallReanim->DrawRenderGroup(g, RENDER_GROUP_NORMAL);

		g->SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
		aFireBallReanim->DrawRenderGroup(g, RENDER_GROUP_BOSS_FIREBALL_ADDITIVE);

		g->SetDrawMode(Graphics::DRAWMODE_NORMAL);
		aFireBallReanim->DrawRenderGroup(g, RENDER_GROUP_BOSS_FIREBALL_TOP);
	}
}

void Zombie::DrawBossBackArm(Graphics* g, const ZombieDrawPosition& theDrawPos)
{
	float aImageOffsetX = 0.0f;
	float aImageOffsetY = 0.0f;
	if (mZombiePhase == PHASE_BOSS_DROP_RV)
	{
		aImageOffsetY = (mTargetRow - 1) * 85.0f - mTargetCol * 20.0f;
		aImageOffsetX = mTargetCol * 80.0f;
	}
	else if (mZombiePhase == PHASE_BOSS_BUNGEES_ENTER || mZombiePhase == PHASE_BOSS_BUNGEES_DROP || mZombiePhase == PHASE_BOSS_BUNGEES_LEAVE)
	{
		aImageOffsetX = mTargetCol * 80.0f - 23.0f;
	}

	Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
	aBodyReanim->mOverlayMatrix.m02 += aImageOffsetX;
	aBodyReanim->mOverlayMatrix.m12 += aImageOffsetY;
	DrawReanim(g, theDrawPos, RENDER_GROUP_BOSS_BACK_ARM);
	aBodyReanim->mOverlayMatrix.m02 -= aImageOffsetX;
	aBodyReanim->mOverlayMatrix.m12 -= aImageOffsetY;
}

void Zombie::BossRVAttack()
{
	RemoveColdEffects();
	mZombiePhase = ZombiePhase::PHASE_BOSS_DROP_RV;
	mTargetRow = RandRangeInt(0, mBoard->StageHas6Rows() ? 4 : 3);  // pool boss compatibility
	mTargetCol = RandRangeInt(0, 2);

	PlayZombieReanim("anim_RV_1", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 16.0f);
	mApp->PlayFoley(FoleyType::FOLEY_HYDRAULIC_SHORT);
}

void Zombie::BossRVLanding()
{
	mBoard->SquishPlantsInTiles(Rect(mTargetCol, mTargetRow, 3, 2), this);

	mBoard->ShakeBoard(1, 2);
	mApp->PlaySample(SOUND_RVTHROW);

	mSummonCounter = 500;
	mBossHeadCounter = 5000;
	if (mBossMode >= 1)
	{
		mBossStompCounter = 4000;
	}
	if (mBossMode >= 2)
	{
		mBossBungeeCounter = 6500;
	}
}

void Zombie::BossSpawnAttack(int theTargetRow)
{
	RemoveColdEffects();
	mZombiePhase = ZombiePhase::PHASE_BOSS_SPAWNING;
	if (mBossMode == 0)
	{
		mSummonCounter = RandRangeInt(450, 550);
	}
	else if (mBossMode == 1)
	{
		mSummonCounter = RandRangeInt(350, 450);
	}
	else if (mBossMode == 2)
	{
		mSummonCounter = RandRangeInt(150, 250);
	}

	mTargetRow = theTargetRow >= 0 ? std::clamp(theTargetRow, 0, 4) : mBoard->PickRowForNewZombie(ZombieType::ZOMBIE_NORMAL);

	const char* aTrackName;
	switch (mTargetRow)
	{
	case 0:     aTrackName = "anim_spawn_1";    break;
	case 1:     aTrackName = "anim_spawn_2";    break;
	case 2:     aTrackName = "anim_spawn_3";    break;
	case 3:     aTrackName = "anim_spawn_4";    break;
	case 4:     aTrackName = "anim_spawn_5";    break;
	default:    aTrackName = "anim_spawn_5";    break;  // compromise fix for the pool-stage spawn crash without editing the animation
	}
	PlayZombieReanim(aTrackName, ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 12.0f);
	mApp->PlayFoley(FoleyType::FOLEY_HYDRAULIC_SHORT);
}

void Zombie::BossSpawnContact()
{
	if (mBoard && mBoard->IsRelayZombossStage())
	{
		const int aPhase = mBoard->ActiveBossInfo().phase;
		ZombieSpawn aSpawn{};
		if (aPhase <= 1)
		{
			constexpr ZombieType aPool[] = {ZOMBIE_NORMAL, ZOMBIE_TRAFFIC_CONE, ZOMBIE_PAIL};
			aSpawn.kind = aPool[Rand(3)];
		}
		else if (aPhase == 2)
		{
			const int aRoll = Rand(100);
			if (aRoll < 25)
				aSpawn = {ZOMBIE_NORMAL, HELMTYPE_PAIL, HELMTYPE_NONE, SHIELDTYPE_DOOR};
			else if (aRoll < 45)
				aSpawn = {ZOMBIE_NORMAL, HELMTYPE_PAIL, HELMTYPE_PAIL, SHIELDTYPE_NONE};
			else if (aRoll < 65)
				aSpawn.kind = ZOMBIE_FOOTBALL;
			else if (aRoll < 85)
				aSpawn.kind = ZOMBIE_LADDER;
			else
				aSpawn.kind = ZOMBIE_GARGANTUAR;
		}
		else
		{
			const int aRoll = Rand(100);
			if (aRoll < 28)
				aSpawn.kind = ZOMBIE_REDEYE_GARGANTUAR;
			else if (aRoll < 50)
				aSpawn.kind = ZOMBIE_GARGANTUAR;
			else if (aRoll < 75)
				aSpawn = {ZOMBIE_NORMAL, HELMTYPE_FOOTBALL, HELMTYPE_FOOTBALL, SHIELDTYPE_DOOR};
			else
				aSpawn = {ZOMBIE_NORMAL, HELMTYPE_PAIL, HELMTYPE_PAIL, SHIELDTYPE_NEWSPAPER};
		}
		if (Zombie* aZombie = mBoard->AddZombieInRow(aSpawn, mTargetRow, 0))
			aZombie->mPosX = 600.0f;
		return;
	}

	ZombieType aZombieType;
	if (mZombieAge < 3500)
	{
		aZombieType = ZombieType::ZOMBIE_NORMAL;
	}
	else if (mZombieAge < 8000)
	{
		aZombieType = ZombieType::ZOMBIE_TRAFFIC_CONE;
	}
	else if (mZombieAge < 12500)
	{
		aZombieType = ZombieType::ZOMBIE_PAIL;
	}
	else
	{
		int aZombieTypeCount = LENGTH(gBossZombieList);
		if (mTargetRow == 0)
		{
			PVZP_ASSERT(gBossZombieList[aZombieTypeCount - 1] == ZombieType::ZOMBIE_GARGANTUAR);
			aZombieTypeCount--;
		}

		aZombieType = PvzpPickFromArray(gBossZombieList, aZombieTypeCount);
	}

	Zombie* aZombie = mBoard->AddZombieInRow(aZombieType, mTargetRow, 0);
	if (!aZombie)
		return;
	aZombie->mPosX = 600.0f;
}

void Zombie::BossStompAttack()
{
	RemoveColdEffects();
	mZombiePhase = ZombiePhase::PHASE_BOSS_STOMPING;
	mBossStompCounter = RandRangeInt(5500, 6500);

	int aRowsCount = 0;
	intptr_t aRowArray[4];
	for (int i = 0; i < 4; i++)
	{
		if (BossCanStompRow(i))
		{
			aRowArray[aRowsCount] = i;
			aRowsCount++;
		}
	}

	if (aRowsCount == 0)
		return;

	mTargetRow = PvzpPickFromArray(aRowArray, aRowsCount);

	const char* aTrackName;
	switch (mTargetRow)
	{
	case 0:     aTrackName = "anim_stomp_1";    break;
	case 1:     aTrackName = "anim_stomp_2";    break;
	case 2:     aTrackName = "anim_stomp_3";    break;
	case 3:     aTrackName = "anim_stomp_4";    break;
	default:    PVZP_ASSERT(false);                   return;
	}
	PlayZombieReanim(aTrackName, ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 12.0f);
	mApp->PlayFoley(FoleyType::FOLEY_HYDRAULIC_SHORT);
}

bool Zombie::BossCanStompRow(int theRow)
{
	for (Plant* aPlant : mBoard->mPlants)
	{
		if (aPlant->mDead)
			continue;
		if (!aPlant->NotOnGround() && aPlant->mRow >= theRow && aPlant->mRow <= theRow + 1 && aPlant->mPlantCol >= 5)
		{
			return true;
		}
	}
	return false;
}

void Zombie::BossStompContact()
{
	constexpr int aFirstCol = 5;
	mBoard->SquishPlantsInTiles(Rect(aFirstCol, mTargetRow, MAX_GRID_SIZE_X - aFirstCol, 2), this);

	mBoard->ShakeBoard(1, 4);
	mApp->PlayFoley(FoleyType::FOLEY_THUMP);
}

void Zombie::BossBungeeAttack()
{
	RemoveColdEffects();
	mZombiePhase = ZombiePhase::PHASE_BOSS_BUNGEES_ENTER;
	mBossBungeeCounter = RandRangeInt(4000, 5000);
	const bool aRelayBoss = mBoard && mBoard->IsRelayZombossStage();
	mTargetCol = aRelayBoss ? RandRangeInt(1, 3) : RandRangeInt(0, 2);
	if (!aRelayBoss)
		mBossBungeeCount = NUM_BOSS_BUNGEES;

	PlayZombieReanim("anim_bungee_1_enter", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 12.0f);
	mApp->PlayFoley(FoleyType::FOLEY_HYDRAULIC_SHORT);
	mApp->PlayFoley(FoleyType::FOLEY_BUNGEE_SCREAM);
}

void Zombie::BossBungeeSpawn()
{
	mZombiePhase = ZombiePhase::PHASE_BOSS_BUNGEES_DROP;

	if (!mBoard->IsRelayZombossStage())
	{
		for (int i = 0; i < NUM_BOSS_BUNGEES; i++)
		{
			mFollowerZombieID[i] = ZombieID::ZOMBIEID_NULL;
			Zombie* aZombie = mBoard->AddZombieInRow(ZombieType::ZOMBIE_BUNGEE, 0, 0);
			if (!aZombie || aZombie->mDead)
				continue;
			aZombie->mTargetCol = -1;
			aZombie->PickBungeeZombieTarget(mTargetCol + i);
			if (aZombie->mDead)
				continue;
			aZombie->mAltitude = aZombie->mPosY - 30.0f;
			aZombie->UpdateReanim();
			mFollowerZombieID[i] = mBoard->ZombieGetID(aZombie);
		}
		return;
	}

	for (int i = 0; i < mBossBungeeCount; i++)
	{
		mFollowerZombieID[i] = ZOMBIEID_NULL;
		Zombie* aZombie = mBoard->AddUnboxedZombieInRow(ZOMBIE_BUNGEE, 0, mFromWave);
		if (!aZombie)
			continue;
		aZombie->mBossBungeeMinCol = mBossBungeeMinCol;
		aZombie->mBungeeAllowHeavy = mBungeeAllowHeavy;
		aZombie->mTargetCol = -1;
		aZombie->PickBungeeZombieTarget(mTargetCol + i);
		if (aZombie->mTargetCol < 1)
			aZombie->PickBungeeZombieTarget(-1);
		aZombie->mAltitude = aZombie->mPosY - 30.0f;
		aZombie->UpdateReanim();
		mFollowerZombieID[i] = mBoard->ZombieGetID(aZombie);
	}
}

void Zombie::BossBungeeLeave()
{
	mZombiePhase = PHASE_BOSS_BUNGEES_LEAVE;
	if (!mBoard || !mBoard->IsRelayZombossStage())
	{
		for (int i = 0; i < NUM_BOSS_BUNGEES; i++)
		{
			Zombie* aZombie = mBoard->ZombieTryToGet(mFollowerZombieID[i]);
			if (aZombie && aZombie->mButteredCounter > 0)
			{
				aZombie->DieWithLoot();
			}
		}
	}
	PlayZombieReanim("anim_bungee_1_leave", REANIM_PLAY_ONCE_AND_HOLD, 20, 18.0f);
}

bool Zombie::BossAreBungeesDone()
{
	if (!mBoard || !mBoard->IsRelayZombossStage())
	{
		int aBungeesRemaining = 0;
		for (int i = 0; i < NUM_BOSS_BUNGEES; i++)
		{
			Zombie* aZombie = mBoard->ZombieTryToGet(mFollowerZombieID[i]);
			if (aZombie)
			{
				if (aZombie->mZombiePhase == ZombiePhase::PHASE_BUNGEE_RISING)
				{
					return true;
				}
				aBungeesRemaining++;
			}
		}

		return aBungeesRemaining == 0;
	}

	for (int i = 0; i < mBossBungeeCount; ++i)
	{
		auto* aZombie = mBoard->ZombieTryToGet(mFollowerZombieID[i]);
		if (aZombie && !aZombie->IsDeadOrDying() && aZombie->HasPendingBungeePayload())
			return false;
	}
	return true;
}

void Zombie::ApplyBossDamageArt(int index)
{
	Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
	if (index == 1)
	{
		aBodyReanim->SetImageOverride("Boss_head", IMAGE_REANIM_ZOMBIE_BOSS_HEAD_DAMAGE1);
		aBodyReanim->SetImageOverride("Boss_jaw", IMAGE_REANIM_ZOMBIE_BOSS_JAW_DAMAGE1);
		aBodyReanim->SetImageOverride("Boss_outerarm_hand", IMAGE_REANIM_ZOMBIE_BOSS_OUTERARM_HAND_DAMAGE1);
		aBodyReanim->SetImageOverride("Boss_outerarm_thumb2", IMAGE_REANIM_ZOMBIE_BOSS_OUTERARM_THUMB_DAMAGE1);
		aBodyReanim->SetImageOverride("Boss_innerleg_foot", IMAGE_REANIM_ZOMBIE_BOSS_FOOT_DAMAGE1);
	}
	else if (index == 2)
	{
		aBodyReanim->SetImageOverride("Boss_head", IMAGE_REANIM_ZOMBIE_BOSS_HEAD_DAMAGE2);
		aBodyReanim->SetImageOverride("Boss_jaw", IMAGE_REANIM_ZOMBIE_BOSS_JAW_DAMAGE2);
		aBodyReanim->SetImageOverride("Boss_outerarm_hand", IMAGE_REANIM_ZOMBIE_BOSS_OUTERARM_HAND_DAMAGE2);
		aBodyReanim->SetImageOverride("Boss_outerarm_thumb2", IMAGE_REANIM_ZOMBIE_BOSS_OUTERARM_THUMB_DAMAGE2);
		aBodyReanim->SetImageOverride("Boss_outerleg_foot", IMAGE_REANIM_ZOMBIE_BOSS_FOOT_DAMAGE2);
		ApplyBossSmokeParticles(true);
	}
}

void Zombie::BossHeadAttack()
{
	mZombiePhase = ZombiePhase::PHASE_BOSS_HEAD_ENTER;
	mBossHeadCounter = RandRangeInt(4000, 5000);

	PlayZombieReanim("anim_head_enter", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 12.0f);
	mApp->PlayFoley(FoleyType::FOLEY_HYDRAULIC_SHORT);
}

void Zombie::BossHeadSpit()
{
	mBossSpitContacted = false;
	mZombiePhase = ZombiePhase::PHASE_BOSS_HEAD_SPIT;
	const bool aRelayBoss = mBoard && mBoard->IsRelayZombossStage();
	if (!aRelayBoss)
	{
		mFireballRow = RandRangeInt(0, mBoard->StageHas6Rows() ? 5 : 4);  // pool boss compatibility
		mIsFireBall = RandRangeInt(0, 1) == 0;
	}

	const char* aTrackName;
	switch (mFireballRow)
	{
	case 0:     aTrackName = "anim_head_attack_1";      break;
	case 1:     aTrackName = "anim_head_attack_2";      break;
	case 2:     aTrackName = "anim_head_attack_3";      break;
	case 3:     aTrackName = "anim_head_attack_4";      break;
	case 4:     aTrackName = "anim_head_attack_5";      break;
	default:    aTrackName = "anim_head_attack_5";      break;  // compromise fix for the pool-stage ball spit without editing the animation
	}
	PlayZombieReanim(aTrackName, ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 12.0f);

	Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
	if (mIsFireBall)
	{
		aBodyReanim->SetImageOverride("Boss_eyeglow_red", nullptr);
		aBodyReanim->SetImageOverride("Boss_mouthglow_red", nullptr);
	}
	else
	{
		aBodyReanim->SetImageOverride("Boss_eyeglow_red", IMAGE_REANIM_ZOMBIE_BOSS_EYEGLOW_BLUE);
		aBodyReanim->SetImageOverride("Boss_mouthglow_red", IMAGE_REANIM_ZOMBIE_BOSS_MOUTHGLOW_BLUE);
	}

	Reanimation* aHeadReanim = mApp->ReanimationTryToGet(mSpecialHeadReanimID);
	aHeadReanim->PlayReanim("anim_drive", ReanimLoopType::REANIM_LOOP, 20, 36.0f);
}

void Zombie::BossDestroyIceballInRow(int theRow)
{
	bool aRemovedAny = false;
	for (auto it = mBossFireballs.begin(); it != mBossFireballs.end(); )
	{
		if (it->isFire || (theRow >= 0 && it->row != theRow))
		{
			++it;
			continue;
		}
		if (Reanimation* aFireBallReanim = mApp->ReanimationTryToGet(it->reanimId))
		{
			float aPosX = aFireBallReanim->mOverlayMatrix.m02 + 80.0f;
			float aPosY = aFireBallReanim->mOverlayMatrix.m12 + 80.0f;
			mApp->AddPvzpParticle(aPosX, aPosY, 400000, ParticleEffect::PARTICLE_ICEBALL_DEATH);
			aFireBallReanim->ReanimationDie();
		}
		if (it->actionSeq && mBoard->IsRelayZombossStage() && mBoard->ActiveBossInfo().hp)
			mBoard->ReportBossInterruptLocal(it->actionSeq, 0);
		it = mBossFireballs.erase(it);
		aRemovedAny = true;
	}
	if (aRemovedAny)
	{
		mBoard->RemoveParticleByType(ParticleEffect::PARTICLE_ICEBALL_TRAIL,
			theRow < 0 ? -1 : Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_GRAVE_STONE, theRow, 6));
		mBossFireBallReanimID = mBossFireballs.empty() ? ReanimationID::REANIMATIONID_NULL : mBossFireballs.back().reanimId;
	}
}

void Zombie::BossDestroyFireball()
{
	bool aRemovedAny = false;
	for (auto it = mBossFireballs.begin(); it != mBossFireballs.end(); )
	{
		if (!it->isFire)
		{
			++it;
			continue;
		}
		if (Reanimation* aFireBallReanim = mApp->ReanimationTryToGet(it->reanimId))
		{
			float aPosX = aFireBallReanim->mOverlayMatrix.m02 + 80.0f;
			float aPosY = aFireBallReanim->mOverlayMatrix.m12 + 40.0f;
			for (int i = 0; i < 6; i++)
			{
				float aAngle = 2 * PI * i / 6 + PI / 2;
				if (Reanimation* aReanim = mApp->AddReanimation(aPosX + 60.0f * sin(aAngle), aPosY + 60.0f * cos(aAngle), 400000, ReanimationType::REANIM_JALAPENO_FIRE))
				{
					aReanim->mAnimTime = 0.2f;
					aReanim->mLoopType = ReanimLoopType::REANIM_PLAY_ONCE_FULL_LAST_FRAME;
					aReanim->mAnimRate = RandRangeFloat(20.0f, 25.0f);
				}
			}
			aFireBallReanim->ReanimationDie();
		}
		if (it->actionSeq && mBoard->IsRelayZombossStage() && mBoard->ActiveBossInfo().hp)
			mBoard->ReportBossInterruptLocal(it->actionSeq, 0);
		it = mBossFireballs.erase(it);
		aRemovedAny = true;
	}
	if (aRemovedAny)
	{
		mBoard->RemoveParticleByType(ParticleEffect::PARTICLE_FIREBALL_TRAIL);
		mBossFireBallReanimID = mBossFireballs.empty() ? ReanimationID::REANIMATIONID_NULL : mBossFireballs.back().reanimId;
	}
}

void Zombie::BossHeadSpitEffect()
{
	if (mIsFireBall)
	{
		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		int aTrackIndex = aBodyReanim->FindTrackIndex("Boss_jaw");
		ReanimatorTransform aTransform;
		aBodyReanim->GetCurrentTransform(aTrackIndex, &aTransform);
		float aFlamePosX = mPosX + aTransform.mTransX + 100.0f;
		float aFlamePosY = mPosY + aTransform.mTransY + 50.0f;
		mApp->AddPvzpParticle(aFlamePosX, aFlamePosY, mRenderOrder + 2, ParticleEffect::PARTICLE_ZOMBIE_BOSS_FIREBALL);
	}
	else
	{
		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		int aTrackIndex = aBodyReanim->FindTrackIndex("Boss_jaw");
		ReanimatorTransform aTransform;
		aBodyReanim->GetCurrentTransform(aTrackIndex, &aTransform);
		float aFlamePosX = mPosX + aTransform.mTransX + 100.0f;
		float aFlamePosY = mPosY + aTransform.mTransY + 50.0f;
		PvzpParticleSystem* aParticle = mApp->AddPvzpParticle(aFlamePosX, aFlamePosY, mRenderOrder + 2, ParticleEffect::PARTICLE_ZOMBIE_BOSS_FIREBALL);
		if (aParticle)
		{
			aParticle->OverrideImage(nullptr, IMAGE_ZOMBIE_BOSS_ICEBALL_PARTICLES);
		}
	}

	mApp->PlayFoley(FoleyType::FOLEY_BOSS_BOULDER_ATTACK);
}

void Zombie::BossHeadSpitContact()
{
	float aPosY = mBoard->GetPosYBasedOnRow(550.0f, mFireballRow) - 90.0f;
	Reanimation* aFireBallReanim;
	if (mIsFireBall)
	{
		aFireBallReanim = mApp->AddReanimation(455.0f, aPosY, mRenderOrder + 1, ReanimationType::REANIM_BOSS_FIREBALL);
		if (!aFireBallReanim)
			return;
		aFireBallReanim->PlayReanim("anim_form", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 0, 16.0f);
		aFireBallReanim->mIsAttachment = true;
		aFireBallReanim->AssignRenderGroupToTrack("additive", RENDER_GROUP_BOSS_FIREBALL_ADDITIVE);
		aFireBallReanim->AssignRenderGroupToTrack("superglow", RENDER_GROUP_BOSS_FIREBALL_ADDITIVE);
	}
	else
	{
		aFireBallReanim = mApp->AddReanimation(455.0f, aPosY, mRenderOrder + 1, ReanimationType::REANIM_BOSS_ICEBALL);
		if (!aFireBallReanim)
			return;
		aFireBallReanim->PlayReanim("anim_form", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 0, 16.0f);
		aFireBallReanim->mIsAttachment = true;
		aFireBallReanim->AssignRenderGroupToTrack("ice_highlight", RENDER_GROUP_BOSS_FIREBALL_ADDITIVE);
	}

	const ReanimationID aNewId = mApp->ReanimationGetID(aFireBallReanim);
	mBossFireBallReanimID = aNewId;
	mBossSpitContacted = true;
	mBossFireballs.push_back({aNewId, mFireballRow, mIsFireBall, mBossActionSeq});
	mApp->ReanimationTryToGet(mSpecialHeadReanimID)->PlayReanim("anim_laugh", ReanimLoopType::REANIM_LOOP, 20, 18.0f);
	mApp->PlayFoley(FoleyType::FOLEY_HYDRAULIC_SHORT);
}

void Zombie::UpdateBossFireball()
{
	// Squishing a plant can synchronously remove any number of balls, including this one.
	std::vector<ReanimationID> aBallIds;
	aBallIds.reserve(mBossFireballs.size());
	for (const auto& aBall : mBossFireballs)
		aBallIds.push_back(aBall.reanimId);

	for (const ReanimationID aBallId : aBallIds)
	{
		const auto findBall = [this, aBallId]()
		{
			return std::ranges::find(mBossFireballs, aBallId, &BossFireballInstance::reanimId);
		};

		float aPosX, aPosY;
		int aRow;
		{
			const auto it = findBall();
			if (it == mBossFireballs.end())
				continue;
			Reanimation* aReanim = mApp->ReanimationTryToGet(aBallId);
			if (!aReanim || aReanim->mDead)
			{
				mBossFireballs.erase(it);
				continue;
			}

			aRow = it->row;
			const float aSpeed = aReanim->GetTrackVelocity("_ground");
			aReanim->mOverlayMatrix.m02 -= aSpeed;
			aPosX = aReanim->mOverlayMatrix.m02;
			aPosY = mBoard->GetPosYBasedOnRow(aPosX + 75.0f, aRow) - 90.0f;
			aReanim->mOverlayMatrix.m12 = aPosY;

			if (aPosX < -180.0f)
			{
				aReanim->ReanimationDie();
				mBossFireballs.erase(it);
				continue;
			}
		}

		const int col = mBoard->PixelToGridX(aPosX + 75, aPosY);
		SquishAllInSquare(col, aRow, ZombieAttackType::ATTACKTYPE_DRIVE_OVER);
		if (mBossDeathStarted || IsDeadOrDying())
			break;

		Reanimation* aFireballReanim;
		bool aIsFire;
		{
			const auto it = findBall();
			if (it == mBossFireballs.end())
				continue;
			aFireballReanim = mApp->ReanimationTryToGet(aBallId);
			if (!aFireballReanim || aFireballReanim->mDead)
			{
				mBossFireballs.erase(it);
				continue;
			}
			aIsFire = it->isFire;
		}

		for (LawnMower* aLawnMower : mBoard->mLawnMowers)
		{
			if (aLawnMower->mDead)
				continue;
			if (aLawnMower->mMowerState != LawnMowerState::MOWER_SQUISHED && aLawnMower->mRow == aRow &&
				aLawnMower->mPosX > aPosX && aLawnMower->mPosX < aPosX + 50.0f)
			{
				aLawnMower->SquishMower();
			}
		}

		if (aIsFire)
		{
			if (aFireballReanim->mLoopType == ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD && aFireballReanim->mLoopCount > 0)
			{
				aFireballReanim->PlayReanim("anim_role", ReanimLoopType::REANIM_LOOP, 0, 2.0f);
				aFireballReanim->mRenderOrder = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_PARTICLE, aRow, 0);
			}

			if (aFireballReanim->mLoopType == ReanimLoopType::REANIM_LOOP && Rand(10) == 0)
			{
				float aBallPosX = aPosX + 100.0f + RandRangeFloat(0.0f, 20.0f);
				float aBallPosY = mBoard->GetPosYBasedOnRow(aBallPosX - 40.0f, aRow) + 90.0f + RandRangeFloat(-50.0f, 0.0f);
				int aRenderPosition = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_GRAVE_STONE, aRow, 6);
				mApp->AddPvzpParticle(aBallPosX, aBallPosY, aRenderPosition, ParticleEffect::PARTICLE_FIREBALL_TRAIL);
			}
		}
		else
		{
			if (aFireballReanim->mLoopType == ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD && aFireballReanim->mLoopCount > 0)
			{
				aFireballReanim->PlayReanim("anim_role", ReanimLoopType::REANIM_LOOP, 0, 2.0f);
				aFireballReanim->mRenderOrder = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_PARTICLE, aRow, 0);
			}

			if (aFireballReanim->mLoopType == ReanimLoopType::REANIM_LOOP && Rand(10) == 0)
			{
				float aBallPosX = aPosX + 100.0f + RandRangeFloat(0.0f, 20.0f);
				float aBallPosY = mBoard->GetPosYBasedOnRow(aBallPosX - 40.0f, aRow) + 90.0f + RandRangeFloat(-50.0f, 0.0f);
				int aRenderPosition = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_GRAVE_STONE, aRow, 6);
				mApp->AddPvzpParticle(aBallPosX, aBallPosY, aRenderPosition, ParticleEffect::PARTICLE_ICEBALL_TRAIL);
			}
		}

		aFireballReanim->Update();
	}
	mBossFireBallReanimID = mBossFireballs.empty() ? ReanimationID::REANIMATIONID_NULL : mBossFireballs.back().reanimId;
}

void Zombie::BossStartDeath()
{
	mZombiePhase = ZombiePhase::PHASE_BOSS_HEAD_LEAVE;
	PlayZombieReanim("anim_head_leave", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 0, 24.0f);

	mApp->AddPvzpParticle(700.0f, 150.0f, 400000, ParticleEffect::PARTICLE_BOSS_EXPLOSION);
	mApp->PlaySample(SOUND_BOSSEXPLOSION);
	mApp->PlayFoley(FoleyType::FOLEY_GARGANTUDEATH);

	BossDie();
}

void Zombie::UpdateBoss()
{
	Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
	if (mApp->mGameScene == GameScenes::SCENE_LEVEL_INTRO)
	{
		if (aBodyReanim->ShouldTriggerTimedEvent(0.24f) || aBodyReanim->ShouldTriggerTimedEvent(0.79f))
		{
			mApp->PlayFoley(FoleyType::FOLEY_THUMP);
			mBoard->ShakeBoard(1, 4);
		}
		return;
	}

	const bool aRelayBoss = mBoard && mBoard->IsRelayZombossStage();
	if (aRelayBoss && !mBoard->ActiveBossInfo().hp)
	{
		// Death preempts hitstop, a previous head-leave animation and all ball collisions.
		if (!mBossDeathStarted)
		{
			mBossDeathStarted = true;
			BossStartDeath();
		}
		else if (!aBodyReanim || aBodyReanim->mLoopCount > 0)
			mBoard->mBossDeathComplete = true;
		else if (aBodyReanim->mAnimRate == 0.0f)
			aBodyReanim->mAnimRate = 24.0f;
		return;
	}
	Reanimation* aHeadReanim = mApp->ReanimationGet(mSpecialHeadReanimID);
	UpdateBossFireball();
	if (aRelayBoss)
	{
		if (mBoard->mBossHitstopTicks > 0)
		{
			aHeadReanim->mAnimRate = 0.0f;
			aBodyReanim->mAnimRate = 0.0f;
			return;
		}
		if (aBodyReanim->mAnimRate == 0.0f)
			aBodyReanim->mAnimRate = 12.0f;
		const auto& aBoss = mBoard->ActiveBossInfo();
		const int mode = std::max(0, aBoss.phase - 1);
		if (mBossMode != mode)
			ApplyBossDamageArt(mode);
		mBossMode = mode;
		if (mBossMode >= 2)
			ApplyBossSmokeParticles(true);
		// A cancelled ball (column != 0) is no longer charging, and P3 disables element
		// charge interrupts by default; drop stale accumulation so it cannot leak.
		if (aBoss.action != 1 || aBoss.actionCol != 0 || aBoss.actionRemainingMs <= 3500 ||
			(aBoss.phase >= 3 && !BossActionRules::AllowElementInterruptInPhase3()))
			mChargeInterruptProgress = 0;
		if (aBoss.action != 1 &&
			(mZombiePhase == ZombiePhase::PHASE_BOSS_HEAD_ENTER ||
				mZombiePhase == ZombiePhase::PHASE_BOSS_HEAD_IDLE_BEFORE_SPIT ||
				mZombiePhase == ZombiePhase::PHASE_BOSS_HEAD_IDLE_AFTER_SPIT ||
				mZombiePhase == ZombiePhase::PHASE_BOSS_HEAD_SPIT))
		{
			mZombiePhase = ZombiePhase::PHASE_BOSS_HEAD_LEAVE;
			PlayZombieReanim("anim_head_leave", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 0, 12.0f);
			if (Reanimation* head = mApp->ReanimationTryToGet(mSpecialHeadReanimID))
				head->PlayReanim("anim_idle", ReanimLoopType::REANIM_LOOP, 20, 18.0f);
		}
		// Keep the relay tracks on the same clock as the server even after chill or hitstop.
		if (mZombiePhase == PHASE_BOSS_HEAD_LEAVE || mZombiePhase == PHASE_BOSS_HEAD_SPIT)
			aBodyReanim->mAnimRate = aBodyReanim->mFrameCount / 2.0f;
		if (aBoss.actionSeq != mBossActionSeq && mZombiePhase != ZombiePhase::PHASE_BOSS_HEAD_LEAVE)
		{
			mBossActionSeq = aBoss.actionSeq;
			mChargeInterruptProgress = 0;
			switch (aBoss.action)
			{
			case 1:
				mBossLastBend = aBoss.actionSeq;
				BossHeadAttack();
				mFireballRow = std::clamp(aBoss.actionRow, 0, 4);
				mIsFireBall = aBoss.actionIsFire;
				break;
			case 2:
				BossSpawnAttack(std::clamp(aBoss.actionRow, 0, 4));
				break;
			case 3:
			{
				RemoveColdEffects();
				mZombiePhase = ZombiePhase::PHASE_BOSS_STOMPING;
				mTargetRow = std::clamp(aBoss.actionRow, 0, 3);
				static constexpr const char* kStompTracks[] = {"anim_stomp_1", "anim_stomp_2", "anim_stomp_3", "anim_stomp_4"};
				PlayZombieReanim(kStompTracks[mTargetRow], ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 12.0f);
				mApp->PlayFoley(FoleyType::FOLEY_HYDRAULIC_SHORT);
				break;
			}
			case 4:
			{
				BossBungeeAttack();
				// Legacy servers sent row zero and a zero-based column offset.
				const bool legacy = aBoss.actionRow == 0;
				mBossBungeeMinCol = BossActionRules::BungeeMinCol(aBoss.phase);
				mBossBungeeCount = legacy ? BossActionRules::BungeeCount(aBoss.phase,
					BossActionRules::Load(mApp->IsRelayRoomMatch() ? mApp->mRelay->GetRoom().difficulty : 1).countDelta)
					: std::clamp(aBoss.actionRow, 1, MAX_ZOMBIE_FOLLOWERS);
				mBungeeAllowHeavy = legacy ? ActiveGameConfig::Flag(BossActionRules::Phase(aBoss.phase) +
					"bungeeAllowHeavy", aBoss.phase != 1) : aBoss.actionIsFire;
				mTargetCol = legacy ? std::max(mBossBungeeMinCol, 1 + std::clamp(aBoss.actionCol, 0, 2))
					: std::clamp(aBoss.actionCol, mBossBungeeMinCol, MAX_GRID_SIZE_X - 1);
				break;
			}
			case 5:
				RemoveColdEffects();
				mZombiePhase = ZombiePhase::PHASE_BOSS_DROP_RV;
				mTargetRow = std::clamp(aBoss.actionRow, 0, 3);
				mTargetCol = std::clamp(aBoss.actionCol, BossActionRules::RvMinCol(), MAX_GRID_SIZE_X - 3);
				PlayZombieReanim("anim_RV_1", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 16.0f);
				mApp->PlayFoley(FoleyType::FOLEY_HYDRAULIC_SHORT);
				break;
			case 6:
				BossStartDeath();
				return;
			default:
				break;
			}
		}
	}
	if (!aRelayBoss && mPlantStunTimer > 0)
	{
		aHeadReanim->mAnimRate = 0.0f;
		return;
	}
	if (aRelayBoss || mIceTrapCounter == 0)
	{
		if (mSummonCounter > 0)
		{
			mSummonCounter--;
		}
		if (mBossBungeeCounter > 0)
		{
			mBossBungeeCounter--;
		}
		if (mBossStompCounter > 0)
		{
			mBossStompCounter--;
		}
		if (mBossHeadCounter > 0)
		{
			mBossHeadCounter--;
		}

		if (mChilledCounter > 0)
		{
			aHeadReanim->mAnimRate = 6.0f;
		}
		else if (aHeadReanim->mAnimRate == 0.0f)
		{
			aHeadReanim->mAnimRate = 12.0f;
		}
	}
	else
	{
		aHeadReanim->mAnimRate = 0.0f;
	}

	if (mZombiePhase == ZombiePhase::PHASE_BOSS_ENTER)
	{
		BossPlayIdle();
	}
	else if (mZombiePhase == ZombiePhase::PHASE_BOSS_IDLE)
	{
		if (!aRelayBoss && mBodyHealth == 1)
		{
			PlayDeathAnim(0U);
			return;
		}

		if (mPhaseCounter > 0 || aRelayBoss)
			return;

		int aDamageIndex = GetBodyDamageIndex();
		if (aDamageIndex != mBossMode)
		{
			mBossMode = aDamageIndex;
			if (mBossMode == 1)  // on entering damage stage 1, immediately release bungees once
			{
				BossBungeeAttack();
			}
			else  // on entering damage stage 2, immediately throw an RV once
			{
				BossRVAttack();
			}
		}
		else if (mBossStompCounter == 0)
		{
			BossStompAttack();
		}
		else if (mBossBungeeCounter == 0)
		{
			if (Rand(mApp->IsAdventureMode() ? 4 : 2) == 0)  // 1/2 chance to throw an RV (1/4 in adventure mode), otherwise release bungees
			{
				mBossBungeeCounter = RandRangeInt(4000, 5000);
				BossRVAttack();
			}
			else
			{
				BossBungeeAttack();
			}
		}
		else if (mBossHeadCounter == 0)
		{
			BossHeadAttack();
		}
		else if (mSummonCounter == 0)
		{
			BossSpawnAttack();
		}
		else
		{
			mPhaseCounter = RandRangeInt(100, 200);
		}
	}
	else if (mZombiePhase == ZombiePhase::PHASE_BOSS_SPAWNING)
	{
		if (aBodyReanim->ShouldTriggerTimedEvent(0.6f))
		{
			BossSpawnContact();
		}

		if (aBodyReanim->mLoopCount > 0)
		{
			BossPlayIdle();
		}
	}
	else if (mZombiePhase == ZombiePhase::PHASE_BOSS_STOMPING)
	{
		float aTrigger = 0.5f;
		if (mTargetRow >= 2)
		{
			aTrigger = 0.55f;
		}
		if (aBodyReanim->ShouldTriggerTimedEvent(aTrigger))
		{
			BossStompContact();
		}

		if (aBodyReanim->mLoopCount > 0)
		{
			BossPlayIdle();
		}
	}
	else if (mZombiePhase == ZombiePhase::PHASE_BOSS_BUNGEES_ENTER)
	{
		if (aBodyReanim->ShouldTriggerTimedEvent(0.4f))
		{
			BossBungeeSpawn();
		}
	}
	else if (mZombiePhase == ZombiePhase::PHASE_BOSS_BUNGEES_DROP)
	{
		if (BossAreBungeesDone())
		{
			BossBungeeLeave();
		}
	}
	else if (mZombiePhase == ZombiePhase::PHASE_BOSS_BUNGEES_LEAVE)
	{
		if (aBodyReanim->mLoopCount > 0)
		{
			BossPlayIdle();
		}
	}
	else if (mZombiePhase == ZombiePhase::PHASE_BOSS_DROP_RV)
	{
		if (aBodyReanim->ShouldTriggerTimedEvent(0.65f))
		{
			BossRVLanding();
		}

		if (aBodyReanim->mLoopCount > 0)
		{
			BossPlayIdle();
		}
	}
	else if (mZombiePhase == ZombiePhase::PHASE_BOSS_HEAD_ENTER)
	{
		if (GetBodyDamageIndex() == 2 && aBodyReanim->ShouldTriggerTimedEvent(0.37f))
		{
			ApplyBossSmokeParticles(true);
		}

		if (aBodyReanim->ShouldTriggerTimedEvent(0.55f))
		{
			mApp->PlayFoley(FoleyType::FOLEY_HYDRAULIC);
		}

		if (aBodyReanim->mLoopCount > 0)
		{
			mChargeInterruptProgress = 0;
			mZombiePhase = ZombiePhase::PHASE_BOSS_HEAD_IDLE_BEFORE_SPIT;
			PlayZombieReanim("anim_head_idle", ReanimLoopType::REANIM_LOOP, 0, 12.0f);
			mPhaseCounter = aRelayBoss ? 220 : 500;
		}
	}
	else if (mZombiePhase == ZombiePhase::PHASE_BOSS_HEAD_IDLE_BEFORE_SPIT)
	{
		if (!aRelayBoss && mBodyHealth == 1)
		{
			BossStartDeath();
		}
		else if (aRelayBoss ? (mBoard->ActiveBossInfo().action == 1 && mBoard->ActiveBossInfo().actionCol == 0 &&
			mBoard->ActiveBossInfo().actionSeq == mBossActionSeq &&
			mBoard->ActiveBossInfo().actionRemainingMs <= 3500) : mPhaseCounter == 0)
		{
			BossHeadSpit();
			if (aRelayBoss)
				aBodyReanim->mAnimRate = aBodyReanim->mFrameCount / 2.0f;
		}
	}
	else if (mZombiePhase == ZombiePhase::PHASE_BOSS_HEAD_SPIT)
	{
		if (aBodyReanim->ShouldTriggerTimedEvent(0.37f))
		{
			BossHeadSpitEffect();
		}

		if (aRelayBoss ? (!mBossSpitContacted && mBoard->ActiveBossInfo().actionRemainingMs <= 2660)
			: aBodyReanim->ShouldTriggerTimedEvent(0.42f))
		{
			BossHeadSpitContact();
		}

		if (aBodyReanim->mLoopCount > 0)
		{
			aHeadReanim = mApp->ReanimationTryToGet(mSpecialHeadReanimID);
			aHeadReanim->PlayReanim("anim_idle", ReanimLoopType::REANIM_LOOP, 20, 18.0f);
			mZombiePhase = ZombiePhase::PHASE_BOSS_HEAD_IDLE_AFTER_SPIT;
			PlayZombieReanim("anim_head_idle", ReanimLoopType::REANIM_LOOP, 0, 12.0f);
			mPhaseCounter = 300;
		}
	}
	else if (mZombiePhase == ZombiePhase::PHASE_BOSS_HEAD_IDLE_AFTER_SPIT)
	{
		if (!aRelayBoss && mBodyHealth == 1)
		{
			BossStartDeath();
		}
		else if (!aRelayBoss && mPhaseCounter == 0)
		{
			mZombiePhase = ZombiePhase::PHASE_BOSS_HEAD_LEAVE;
			PlayZombieReanim("anim_head_leave", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 0, 12.0f);
		}
	}
	else if (mZombiePhase == ZombiePhase::PHASE_BOSS_HEAD_LEAVE)
	{
		if (aBodyReanim->ShouldTriggerTimedEvent(0.23f))
		{
			mChilledCounter = 0;
			UpdateAnimSpeed();
		}

		if (aBodyReanim->ShouldTriggerTimedEvent(0.48f) || aBodyReanim->ShouldTriggerTimedEvent(0.8f))
		{
			mApp->PlayFoley(FoleyType::FOLEY_THUMP);
		}

		if (aBodyReanim->mLoopCount > 0)
		{
			ApplyBossSmokeParticles(aRelayBoss && mBossMode >= 2);
			BossPlayIdle();
		}
	}
	else
	{
		PVZP_ASSERT(false);
	}
}

void Zombie::BossDie()
{
	if (!IsOnBoard())
		return;

	if (!mBossFireballs.empty())
	{
		BossDestroyIceballInRow(-1);
		BossDestroyFireball();
		mBossFireballs.clear();
		mBossFireBallReanimID = ReanimationID::REANIMATIONID_NULL;
	}

	mApp->mMusic->FadeOut(200);

	for (Zombie* aZombie : mBoard->mZombies)
	{
		if (aZombie->mDead)
			continue;
		if (aZombie != this && !aZombie->IsDeadOrDying())
		{
			aZombie->DieWithLoot();
		}
	}

	RemoveColdEffects();
}

void Zombie::BossSetupReanim()
{
	Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
	aBodyReanim->AssignRenderGroupToPrefix("Boss_innerleg", RENDER_GROUP_BOSS_BACK_LEG);
	aBodyReanim->AssignRenderGroupToPrefix("Boss_outerleg", RENDER_GROUP_BOSS_FRONT_LEG);
	aBodyReanim->AssignRenderGroupToPrefix("Boss_body2", RENDER_GROUP_BOSS_FRONT_LEG);
	aBodyReanim->AssignRenderGroupToPrefix("Boss_innerarm", RENDER_GROUP_BOSS_BACK_ARM);
	aBodyReanim->AssignRenderGroupToPrefix("Boss_RV", RENDER_GROUP_BOSS_BACK_ARM);

	Reanimation* aHeadReanim = mApp->AddReanimation(0.0f, 0.0f, 0, ReanimationType::REANIM_BOSS_DRIVER);
	if (!aHeadReanim)
		return;
	aHeadReanim->PlayReanim("anim_idle", ReanimLoopType::REANIM_LOOP, 0, 18.0f);
	mSpecialHeadReanimID = mApp->ReanimationGetID(aHeadReanim);

	ReanimatorTrackInstance* aTrackInstance = aBodyReanim->GetTrackInstanceByName("Boss_head2");
	AttachEffect* aAttachEffect = AttachReanim(aTrackInstance->mAttachmentID, aHeadReanim, 28.0f, -84.0f);
	aBodyReanim->mFrameBasePose = 0;
	if (aAttachEffect)
	{
		aAttachEffect->mOffset.m00 = 1.2f;
		aAttachEffect->mOffset.m11 = 1.2f;
		aAttachEffect->mDontDrawIfParentHidden = true;
	}
}

void Zombie::DrawBossPart(Graphics* g, BossPart theBossPart)
{
	ZombieDrawPosition aDrawPos;
	GetDrawPos(aDrawPos);

	switch (theBossPart)
	{
	case BossPart::BOSS_PART_BACK_LEG:      DrawReanim(g, aDrawPos, RENDER_GROUP_BOSS_BACK_LEG);    break;
	case BossPart::BOSS_PART_FRONT_LEG:     DrawReanim(g, aDrawPos, RENDER_GROUP_BOSS_FRONT_LEG);   break;
	case BossPart::BOSS_PART_MAIN:          DrawReanim(g, aDrawPos, 0);                             break;
	case BossPart::BOSS_PART_BACK_ARM:      DrawBossBackArm(g, aDrawPos);                           break;
	case BossPart::BOSS_PART_FIREBALL:      DrawBossFireBall(g);                          break;
	default:                                                                                        break;
	}
}

void Zombie::PreloadZombieResources(ZombieType theZombieType)
{
	const ZombieDefinition& aZombieDef = GetZombieDefinition(theZombieType);
	if (aZombieDef.mReanimationType != ReanimationType::REANIM_NONE)
	{
		ReanimatorEnsureDefinitionLoaded(aZombieDef.mReanimationType, true);
	}

	if (theZombieType == ZombieType::ZOMBIE_DIGGER)
	{
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_DIGGER_DIRT, true);
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_ZOMBIE_CHARRED_DIGGER, true);
	}
	else if (theZombieType == ZombieType::ZOMBIE_BOSS)
	{
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_BOSS_DRIVER, true);
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_BOSS_FIREBALL, true);
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_BOSS_ICEBALL, true);

		for (size_t i = 0; i < LENGTH(gBossZombieList); i++)
		{
			const ZombieDefinition& aDef = GetZombieDefinition(gBossZombieList[i]);
			ReanimatorEnsureDefinitionLoaded(aDef.mReanimationType, true);
		}
	}
	else if (theZombieType == ZombieType::ZOMBIE_DANCER)
	{
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_BACKUP_DANCER, true);
	}
	else if (theZombieType == ZombieType::ZOMBIE_GARGANTUAR || theZombieType == ZombieType::ZOMBIE_REDEYE_GARGANTUAR)
	{
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_IMP, true);
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_ZOMBIE_CHARRED_IMP, true);
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_ZOMBIE_CHARRED_GARGANTUAR, true);
	}
	else if (theZombieType == ZombieType::ZOMBIE_ZAMBONI)
	{
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_IMP, true);
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_ZOMBIE_CHARRED_ZAMBONI, true);
	}
	else if (theZombieType == ZombieType::ZOMBIE_CATAPULT)
	{
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_ZOMBIE_CHARRED_CATAPULT, true);
	}

	ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_PUFF, true);
	ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_ZOMBIE_CHARRED, true);
	ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_LAWN_MOWERED_ZOMBIE, true);
}

void Zombie::ApplyBossSmokeParticles(bool theEnable)
{
	const int level = !theEnable ? 0 : mBodyHealth < mBodyMaxHealth / BOSS_FLASH_HEALTH_FRACTION ? 3 : 2;
	if (mBossSmokeLevel == level)
		return;
	mBossSmokeLevel = level;
	Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
	ReanimatorTrackInstance* aTrackInstance = aBodyReanim->GetTrackInstanceByName("Boss_head");
	AttachmentDetachCrossFadeParticleType(aTrackInstance->mAttachmentID, ParticleEffect::PARTICLE_ZAMBONI_SMOKE, nullptr);

	if (theEnable)
	{
		PvzpParticleSystem* aParticle1 = mApp->AddPvzpParticle(0.0f, 0.0f, 0, ParticleEffect::PARTICLE_ZAMBONI_SMOKE);
		PvzpParticleSystem* aParticle2 = mApp->AddPvzpParticle(0.0f, 0.0f, 0, ParticleEffect::PARTICLE_ZAMBONI_SMOKE);
		if (aParticle1)
		{
			AttachEffect* aAttachEffect = aBodyReanim->AttachParticleToTrack("Boss_head", aParticle1, 120.0f, 30.0f);
			if (aAttachEffect)
			{
				aAttachEffect->mDontDrawIfParentHidden = true;
				aAttachEffect->mDontPropogateColor = true;
			}
		}
		if (aParticle2)
		{
			AttachEffect* aAttachEffect = aBodyReanim->AttachParticleToTrack("Boss_head", aParticle2, 205.0f, 58.0f);
			if (aAttachEffect)
			{
				aAttachEffect->mDontDrawIfParentHidden = true;
				aAttachEffect->mDontPropogateColor = true;
			}
		}

		if (mBodyHealth < mBodyMaxHealth / BOSS_FLASH_HEALTH_FRACTION)
		{
			PvzpParticleSystem* aParticle3 = mApp->AddPvzpParticle(0.0f, 0.0f, 0, ParticleEffect::PARTICLE_ZAMBONI_SMOKE);
			if (aParticle3)
			{
				AttachEffect* aAttachEffect = aBodyReanim->AttachParticleToTrack("Boss_head", aParticle3, 193.0f, 27.0f);
				if (aAttachEffect)
				{
					aAttachEffect->mDontDrawIfParentHidden = true;
					aAttachEffect->mDontPropogateColor = true;
				}
			}
		}
	}
}

void Zombie::EnableMustache(bool theEnableMustache)
{
	if (mFromWave == Zombie::ZOMBIE_WAVE_UI)
		return;

	if (!mHasHead || Zombie::IsZombotany(mZombieType))
		return;

	Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
	if (aBodyReanim == nullptr || !aBodyReanim->TrackExists("Zombie_mustache"))
		return;

	if (theEnableMustache)
	{
		aBodyReanim->AssignRenderGroupToPrefix("Zombie_mustache", RENDER_GROUP_NORMAL);

		switch (RandRangeInt(1, 3))
		{
		case 1:     aBodyReanim->SetImageOverride("Zombie_mustache", nullptr);                          break;
		case 2:     aBodyReanim->SetImageOverride("Zombie_mustache", IMAGE_REANIM_ZOMBIE_MUSTACHE2);    break;
		case 3:     aBodyReanim->SetImageOverride("Zombie_mustache", IMAGE_REANIM_ZOMBIE_MUSTACHE3);    break;
		}
	}
	else
	{
		aBodyReanim->AssignRenderGroupToPrefix("Zombie_mustache", RENDER_GROUP_HIDDEN);
	}
}

void Zombie::EnableFuture(bool theEnableFuture)
{
	if (mFromWave == Zombie::ZOMBIE_WAVE_UI || Zombie::IsZombotany(mZombieType))
		return;

	Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
	if (aBodyReanim == nullptr || aBodyReanim->mReanimationType != ReanimationType::REANIM_ZOMBIE)
		return;

	if (theEnableFuture)
	{
		Image* aImage = nullptr;
		switch (static_cast<unsigned int>(mBoard->ZombieGetID(this)) % 4)
		{
		case 0:     aImage = IMAGE_REANIM_ZOMBIE_HEAD_SUNGLASSES1;      break;
		case 1:     aImage = IMAGE_REANIM_ZOMBIE_HEAD_SUNGLASSES2;      break;
		case 2:     aImage = IMAGE_REANIM_ZOMBIE_HEAD_SUNGLASSES3;      break;
		case 3:     aImage = IMAGE_REANIM_ZOMBIE_HEAD_SUNGLASSES4;      break;
		default:    PVZP_ASSERT(false);                                       break;
		}
		aBodyReanim->SetImageOverride("anim_head1", aImage);
	}
	else
	{
		aBodyReanim->SetImageOverride("anim_head1", nullptr);
	}
}

void Zombie::EnableDance()
{
	if (!IsOnBoard())
		return;

	if (ZombieNotWalking() || IsDeadOrDying())
		return;

	if (mZombieType == ZombieType::ZOMBIE_NORMAL || mZombieType == ZombieType::ZOMBIE_TRAFFIC_CONE || mZombieType == ZombieType::ZOMBIE_PAIL)
	{
		StartWalkAnim(0);
	}
}

void Zombie::SetupWaterTrack(const char* theTrackName)
{
	Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
	ReanimatorTrackInstance* aTrackInstance = aBodyReanim->GetTrackInstanceByName(theTrackName);
	aTrackInstance->mIgnoreExtraAdditiveColor = true;
	aTrackInstance->mIgnoreColorOverride = true;
	aTrackInstance->mIgnoreClipRect = true;
}

int Zombie::BlindBoxShellHealth()
{
	return ActiveGameConfig::Int("blind_box.shell_health", DefaultBlindBoxShellHealth, 1, 100000);
}

static int FindBlindBoxPoolRow(Board& theBoard, int theRow)
{
	int aPoolRow = -1;
	for (int aRow = 0; aRow < MAX_GRID_SIZE_Y; ++aRow)
	{
		if (theBoard.RowCanHaveZombieType(aRow, ZOMBIE_DUCKY_TUBE) &&
			(aPoolRow < 0 || std::abs(aRow - theRow) < std::abs(aPoolRow - theRow)))
			aPoolRow = aRow;
	}
	return aPoolRow;
}

void Zombie::ConvertToBlindBoxShell(ZombieType theRealType, HelmType theRealHelm, HelmType theRealExtraHelm, ShieldType theRealShield, bool theSunEgg, int theShellHp, int theRealBodyMaxHealth)
{
	PVZP_ASSERT(mZombieType == ZOMBIE_NORMAL);
	ZombieCcImmunitySideTable::Erase(*this);
	mIsBlindBox = true;
	mBlindBoxSunEgg = theSunEgg;
	mBlindBoxRealType = theRealType;
	mBlindBoxRealHelmType = theRealHelm;
	mBlindBoxRealExtraHelmType = theRealExtraHelm;
	mBlindBoxRealShieldType = theRealShield;
	mBlindBoxRealBodyMaxHealth = theRealBodyMaxHealth;

	mBodyMaxHealth = BlindBoxShellHealth();
	mBodyHealth = theShellHp == 0 ? mBodyMaxHealth : std::clamp(theShellHp, 1, mBodyMaxHealth);
	mHelmType = HelmType::HELMTYPE_NONE;
	mHelmHealth = 0;
	mHelmMaxHealth = 0;
	mExtraHelmType = HelmType::HELMTYPE_NONE;
	mExtraHelmHealth = 0;
	mShieldType = ShieldType::SHIELDTYPE_NONE;
	mShieldHealth = 0;
	mShieldMaxHealth = 0;
	mFlyingHealth = 0;
	mFlyingMaxHealth = 0;
	mHasObject = false;
	mZombiePhase = ZombiePhase::PHASE_ZOMBIE_NORMAL;
	mZombieHeight = ZombieHeight::HEIGHT_ZOMBIE_NORMAL;
	if (!theSunEgg && mBoard && mBoard->IsZombieTypePoolOnly(theRealType))
	{
		const int aPoolRow = FindBlindBoxPoolRow(*mBoard, mRow);
		if (aPoolRow >= 0 && aPoolRow != mRow)
		{
			SetRow(aPoolRow);
			mPosY = GetPosYBasedOnRow(aPoolRow);
			mY = static_cast<int>(mPosY);
			mOnHighGround = false;
		}
	}

	ReanimShowPrefix("anim_head", RENDER_GROUP_HIDDEN);
	ReanimShowPrefix("anim_hair", RENDER_GROUP_HIDDEN);
	ReanimShowPrefix("anim_jaw", RENDER_GROUP_HIDDEN);
	ReanimShowPrefix("anim_tongue", RENDER_GROUP_HIDDEN);
}

bool Zombie::GetBlindBoxVaseTransform(SexyMatrix3& theMatrix) const
{
	auto* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
	if (!mIsBlindBox || !mHasHead || !IMAGE_SCARY_POT || !aBodyReanim || aBodyReanim->mDead ||
		!aBodyReanim->TrackExists("anim_head1"))
		return false;
	SexyTransform2D aHead;
	aBodyReanim->GetTrackMatrix(aBodyReanim->FindTrackIndex("anim_head1"), aHead);
	SexyTransform2D aVase;
	PvzpScaleRotateTransformMatrix(aVase, 0.0f, -5.0f, 0.0f, 0.62f, 0.62f);
	SexyMatrix3Multiply(theMatrix, aHead, aVase);
	return true;
}

void Zombie::DrawBlindBoxVase(Graphics* g, const SexyMatrix3& theMatrix, const Color& theTint, const Color& theFlash)
{
	if (!IMAGE_SCARY_POT || IMAGE_SCARY_POT->mNumCols < 3 || IMAGE_SCARY_POT->mNumRows < 2)
		return;
	const int aWidth = IMAGE_SCARY_POT->GetCelWidth();
	const int aHeight = IMAGE_SCARY_POT->GetCelHeight();
	const Rect aSource(aWidth * 2, aHeight, aWidth, aHeight);
	Graphics aDraw(*g);
	aDraw.SetColorizeImages(true);
	aDraw.SetColor(theTint);
	aDraw.DrawImageMatrix(IMAGE_SCARY_POT, theMatrix, aSource);
	if (theFlash.mAlpha != 0)
	{
		Color aFlash = theFlash;
		aFlash.mAlpha = ColorComponentMultiply(aFlash.mAlpha, theTint.mAlpha);
		aDraw.SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
		aDraw.SetColor(aFlash);
		aDraw.DrawImageMatrix(IMAGE_SCARY_POT, theMatrix, aSource);
	}
}

void Zombie::BreakBlindBox(int theOverflowDamage, unsigned int theDamageFlags, SeedType theSource, DamageTag theDamageTag,
	int theOwnerPlayerId, int theSourcePlantId, const Projectile* theProjectile, bool theFromBurn)
{
	if (!mIsBlindBox || mDead || !mBoard)
		return;

	const float aPosX = mPosX;
	const float aPosY = mPosY;
	const int aRow = mRow;
	const int aFromWave = mFromWave;
	const bool aVariant = mVariant;
	const bool aOnHighGround = mOnHighGround;
	const bool aMindControlled = mMindControlled;
	const int aCharmOwnerSeat = mCharmOwnerSeat;
	const int aHypnoHealthPercent = mHypnoHealthPercent;
	const int aHypnoDamagePercent = mHypnoDamagePercent;
	const bool aSunEgg = mBlindBoxSunEgg && !(mApp && mApp->IsRelayScoreMode());
	const bool aShellNoSunDrop = mNoSunDrop;
	const bool aShellRelayedNoSunDrop = mRelayedNoSunDrop;
	const ZombieType aRealType = mBlindBoxRealType;
	const HelmType aRealHelm = mBlindBoxRealHelmType;
	const HelmType aRealExtraHelm = mBlindBoxRealExtraHelmType;
	const ShieldType aRealShield = mBlindBoxRealShieldType;
	const int aRealBodyMaxHealth = mBlindBoxRealBodyMaxHealth;

	mIsBlindBox = false;
	ClearDeathStatus();

	mApp->PlaySample(SOUND_VASE_BREAKING);
	const int aBreakOrder = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_PARTICLE, aRow, 2);
	mApp->AddPvzpParticle(aPosX + 40.0f, aPosY + 40.0f, aBreakOrder, ParticleEffect::PARTICLE_VASE_SHATTER);

	if (aSunEgg)
	{
		const int aBigSuns = RandRangeInt(2, 3);
		for (int i = 0; i < aBigSuns; ++i)
		{
			mBoard->AddCoin(static_cast<int>(aPosX) + 18 + i * 18, static_cast<int>(aPosY) + 30,
				CoinType::COIN_LARGESUN, CoinMotion::COIN_MOTION_COIN);
		}
		if (!aMindControlled)
		{
			RecordStarKill(theSource, theOwnerPlayerId);
			if (mApp->mRelay)
				mApp->mRelay->ReportKill(*this);
		}
		DieNoLoot();
		return;
	}

	if (mBoard->mZombies.mSize < mBoard->mZombies.mMaxSize && mApp->CanAddReanimations(2) &&
		aRealType >= ZombieType::ZOMBIE_NORMAL && aRealType < ZombieType::NUM_ZOMBIE_TYPES)
	{
		const bool aPoolOnly = mBoard->IsZombieTypePoolOnly(aRealType);
		const int aPoolRow = aPoolOnly ? FindBlindBoxPoolRow(*mBoard, aRow) : -1;
		const int aRevealRow = aPoolRow >= 0 ? aPoolRow : aRow;
		const ZombieType aRevealType = aPoolOnly && aPoolRow < 0 ? ZOMBIE_NORMAL : aRealType;
		const PersonalCorruption aShellCorruption = mPersonalCorruption;
		Zombie* aReal = mBoard->mZombies.DataArrayAlloc();
		const bool aWalkingBobsled = aRevealType == ZombieType::ZOMBIE_BOBSLED;
		aReal->ZombieInitialize(aRevealRow, aRevealType, aVariant, nullptr, aFromWave, aWalkingBobsled);
		aReal->mPersonalCorruption = aShellCorruption;
		aReal->mNoSunDrop = aShellNoSunDrop;
		aReal->mRelayedNoSunDrop = aShellRelayedNoSunDrop;
		aReal->mPosX = aPosX;
		aReal->mPosY = aRevealRow == aRow ? aPosY : aReal->GetPosYBasedOnRow(aRevealRow);
		aReal->mOnHighGround = aRevealRow == aRow && aOnHighGround;
		const bool aSettleYeti = aMindControlled && aRevealType == ZOMBIE_YETI && mApp->UsesRelayCombatRules();
		aReal->mMindControlled = aMindControlled && !aSettleYeti;
		aReal->mCharmOwnerSeat = aCharmOwnerSeat;
		aReal->mHypnoHealthPercent = aHypnoHealthPercent;
		aReal->mHypnoDamagePercent = aHypnoDamagePercent;

		const bool aInitializeStats = aFromWave != Zombie::ZOMBIE_WAVE_DEBUG || (mApp && mApp->mAugmentTestActive);
		if (aRealBodyMaxHealth > 0)
		{
			aReal->mBodyHealth = aRealBodyMaxHealth;
			aReal->mBodyMaxHealth = aRealBodyMaxHealth;
		}
		else if (aInitializeStats)
			aReal->ApplyRelayStageBodyHealth();

		if (aRealHelm != HELMTYPE_NONE || aRealExtraHelm != HELMTYPE_NONE || aRealShield != SHIELDTYPE_NONE)
			aReal->EquipLayeredArmor(aRealHelm, aRealExtraHelm, aRealShield);
		if (aInitializeStats)
		{
			// A transmitted maximum already includes any body health bonuses from the sender.
			if (aRealBodyMaxHealth > 0)
				aReal->InitializeEnemyHexArmor();
			else
				aReal->InitializeEnemyHexes();
		}
		if (mBoard->mIncomingRelayZombies.contains(mBoard->ZombieGetID(this)))
			mBoard->mIncomingRelayZombies.insert(mBoard->ZombieGetID(aReal));

		if (aRealType == ZombieType::ZOMBIE_DIGGER)
		{
			const int aCol = mBoard->PixelToGridX(static_cast<int>(aPosX), static_cast<int>(aPosY));
			if (aCol <= 0 || aPosX < LAWN_XMIN + LAWN_TILE_WIDTH)
			{
				aReal->mAltitude = -120.0f;
				aReal->mZombiePhase = ZombiePhase::PHASE_DIGGER_RISING;
				aReal->mPhaseCounter = 130;
				aReal->PlayZombieReanim("anim_drill", ReanimLoopType::REANIM_LOOP, 0, 20.0f);
				mApp->PlayFoley(FoleyType::FOLEY_DIRT_RISE);
				mApp->PlayFoley(FoleyType::FOLEY_WAKEUP);
				AttachmentDetachCrossFadeParticleType(aReal->mAttachmentID, ParticleEffect::PARTICLE_DIGGER_TUNNEL, nullptr);
				aReal->StopZombieSound();
				mApp->AddPvzpParticle(aReal->mPosX + 60.0f, aReal->mPosY + 118.0f, aReal->mRenderOrder + 1, ParticleEffect::PARTICLE_DIGGER_RISE);
				if (Reanimation* aDirtReanim = mApp->AddReanimation(aReal->mPosX + 13.0f, aReal->mPosY + 97.0f, aReal->mRenderOrder + 1, ReanimationType::REANIM_DIGGER_DIRT))
					aDirtReanim->mAnimRate = 24.0f;
			}
		}
		aReal->SyncSpawnedPoolState(true);
		if (aSettleYeti)
		{
			// ReportRelayKill rejects charmed targets. Settle before restoring allegiance and applying overflow.
			SettleCharmedYeti(*aReal, aCharmOwnerSeat);
			aReal->mMindControlled = true;
		}

		if (theOverflowDamage > 0)
		{
			SetBit(theDamageFlags, DAMAGE_SOURCE_RESOLVED, true);
			if (theFromBurn)
			{
				aReal->ApplyBurn(theOverflowDamage, theSource, theDamageTag, theDamageFlags, 0,
					theOwnerPlayerId, theSourcePlantId, nullptr, theProjectile);
			}
			else
			{
				aReal->TakeDamage(theOverflowDamage, theDamageFlags, theSource, theDamageTag, theOwnerPlayerId,
					0, 0, -1, 0, false, theSourcePlantId, 0, true, nullptr, theProjectile);
			}
		}
	}

	DieNoLoot();
}

#include "System/SandboxBossPrototype.inl"
