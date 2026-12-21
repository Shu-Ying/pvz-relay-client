#pragma once

#include "ActiveGameConfig.h"
#include "EnemyHex.h"
#include "RelayPerks.h"
#include <array>
#include <cstdint>
#include <vector>

enum class AugmentTestStage
{
	Standard,
	Portal,
	PortalHard,
	ProtectSunflower,
	AcidRain,
	VaseDrop,
	RandomProjectiles,
	BlindBox,
	GiantTossArena,
	LightningNight,
	FullPool,
	SnowSkating,
	BossZomboss,
	Column,
	WaterwayTracks
};

enum class AugmentTestRunMode
{
	Standard = 0,
	Score = 1,
	Race = 2,
};

enum class AugmentTestDraftPreset
{
	Random = 0,
	CleanThreeTiers = 1,
	PollutedThreeTiers = 2,
	FourStateMixed = 3,
	DoublePromoteReady = 4,
};

enum class AugmentTestRefreshOverride
{
	Default = 0,
	ForcePollute = 1,
	ForceAmplify = 2,
	ForcePact = 3,
	ForceDoublePrismatic = 4,
};

inline constexpr bool IsGiantTossCounterSeed(SeedType theSeed)
{
	return theSeed == SEED_BLOVER || theSeed == SEED_UMBRELLA;
}

struct AugmentTestSetup
{
	std::vector<RelayPerkState::HeldPerk> perks;
	std::vector<SeedType> seeds{SEED_SUNFLOWER, SEED_PEASHOOTER, SEED_WALLNUT};
	SeedType imitater = SEED_PEASHOOTER;
	int map = 0;
	int sun = 3000;
	int coins = 2000; // Display coin balance for draft testing ($2,000)
	int stars = 0;
	bool noSeedCooldown = false;
	bool deployMowers = false;
	bool autoWaves = false;
	int zombie = 0;
	int row = 0;
	int graveColumn = 6;
	int bossStartPhase = 1;
	bool bossVictoryOnKill = false;
	AugmentTestStage stage = AugmentTestStage::Standard;

	// Run mode & Score/Race simulation
	AugmentTestRunMode runMode = AugmentTestRunMode::Standard;
	int scoreStageIndex = 1; // 1..4
	int raceDifficulty = 1;  // 0=Fast, 1=Normal, 2=Hard, 3=Extreme
	int raceStageIndex = 1;  // 1..totalStages

	// Draft & 4-state testing
	bool draftScoreMode = true;
	AugmentTestDraftPreset hexPreset = AugmentTestDraftPreset::Random;
	AugmentTestRefreshOverride refreshOverride = AugmentTestRefreshOverride::Default;
	std::array<unsigned, 3> plantInheritTiers{}; // Inherited plant slot sun tiers (0..5)

	// Enemy hexes (19) & Personal corruption (7)
	std::array<bool, 19> enemyHexes{};
	std::array<int, 7> personalCorruptionTiers{}; // 0=Off, 1=Silver, 2=Gold, 3=Prismatic

	// Settlement simulation
	int simPlayerCount = 2; // 1..4
	int simMowersLeft = 5;  // 0..6

	std::vector<EnemyHex> ActiveEnemyHexList() const
	{
		std::vector<EnemyHex> out;
		for (size_t i = 0; i < enemyHexes.size(); ++i)
			if (enemyHexes[i])
				out.push_back(static_cast<EnemyHex>(i));
		return out;
	}

	PersonalCorruption BuildPersonalCorruption() const
	{
		PersonalCorruption pc{};
		const auto pctFor = [](std::string_view id, int tier, int silverDef, int goldDef) -> uint16_t {
			if (tier <= 0)
				return 0;
			const char* key = tier == 1 ? "silver" : "gold";
			const int def = tier == 1 ? silverDef : goldDef;
			return static_cast<uint16_t>(ActiveGameConfig::Int(
				std::string("hex_corruption.affixes.") + std::string(id) + "." + key, def, 0, 500));
		};
		for (size_t i = 0; i < PersonalCorruptionAffixDefinitions.size() && i < personalCorruptionTiers.size(); ++i)
		{
			const int tier = personalCorruptionTiers[i];
			if (tier <= 0)
				continue;
			const auto& def = PersonalCorruptionAffixDefinitions[i];
			if (def.id == "corrupt_hp")
				pc.hpBonusPct = pctFor(def.id, tier, def.silverDefault, def.goldDefault);
			else if (def.id == "corrupt_armor")
				pc.armorBonusPct = pctFor(def.id, tier, def.silverDefault, def.goldDefault);
			else if (def.id == "corrupt_speed")
				pc.speedBonusPct = pctFor(def.id, tier, def.silverDefault, def.goldDefault);
			else if (def.id == "corrupt_bite")
				pc.biteBonusPct = pctFor(def.id, tier, def.silverDefault, def.goldDefault);
			else if (def.id == "corrupt_elem_resist")
				pc.elemResistPct = pctFor(def.id, tier, def.silverDefault, def.goldDefault);
			if (tier >= 3)
			{
				// Map first 6 affixes to prismaticMask bits 0..5 if tier==3
				if (i < 6)
					pc.prismaticMask |= static_cast<uint8_t>(1U << i);
			}
		}
		return pc;
	}

	int OpeningSunPenalty() const
	{
		if (personalCorruptionTiers[5] <= 0)
			return 0;
		const auto& def = PersonalCorruptionAffixDefinitions[5];
		const int tier = personalCorruptionTiers[5];
		const char* key = tier == 1 ? "silver" : "gold";
		const int defVal = tier == 1 ? def.silverDefault : def.goldDefault;
		return ActiveGameConfig::Int(std::string("hex_corruption.affixes.corrupt_opening_sun.") + key, defVal, 0, 500);
	}

	int RecycleLossPct() const
	{
		if (personalCorruptionTiers[6] <= 0)
			return 0;
		const auto& def = PersonalCorruptionAffixDefinitions[6];
		const int tier = personalCorruptionTiers[6];
		const char* key = tier == 1 ? "silver" : "gold";
		const int defVal = tier == 1 ? def.silverDefault : def.goldDefault;
		return ActiveGameConfig::Int(std::string("hex_corruption.affixes.corrupt_recycle_loss.") + key, defVal, 0, 90);
	}
};
