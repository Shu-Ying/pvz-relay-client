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
	NoPreview = 1,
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
	int previewSlot = 0;
	AugmentTestRefreshOverride refreshOverride = AugmentTestRefreshOverride::Default;
	std::array<unsigned, 3> plantInheritTiers{}; // Inherited plant slot sun tiers (0..5)

	// Enemy hexes (19) & Personal corruption (7)
	std::array<bool, 19> enemyHexes{};
	std::array<int, 7> personalCorruptionTiers{}; // 0=Off, 1=Silver, 2=Gold, 3=Prismatic

	// Settlement simulation
	int simPlayerCount = 2; // 1..4
	int simMowersLeft = 5;  // 0..7
	int simSelfTrophy = 0;        // 0=None, 1=Silver, 2=Gold
	int simTeammateTrophyPct = 0; // 0..6 simulated teammate sunflower aura %

	std::vector<EnemyHex> ActiveEnemyHexList() const
	{
		std::vector<EnemyHex> out;
		for (size_t i = 0; i < enemyHexes.size(); ++i)
			if (enemyHexes[i])
				out.push_back(static_cast<EnemyHex>(i));
		return out;
	}

	std::array<int,7> pickedStats{};
	uint8_t pickedTraits = 0;

	int Effective(size_t i) const
	{
		const auto& def = PersonalCorruptionAffixDefinitions[i];
		const auto tier = personalCorruptionTiers[i];
		constexpr int votes[] = {25,25,18,35,25};
		int total = pickedStats[i] + (i < 5 && enemyHexes[i] ? votes[i] : 0);
		if (tier > 0 && !(tier == 3 && draftScoreMode))
			total += def.Value(tier);
		return std::min(total,def.Cap());
	}

	PersonalCorruption BuildPersonalCorruption() const
	{
		PersonalCorruption pc{uint16_t(Effective(0)),uint16_t(Effective(1)),uint16_t(Effective(2)),
			uint16_t(Effective(3)),uint16_t(Effective(4)),pickedTraits};
		for (size_t i=0; i<ScoreTraits.size(); ++i)
			if (draftScoreMode && personalCorruptionTiers[i]==3) pc.prismaticMask |= 1U<<i;
		if (simPlayerCount==1) pc.prismaticMask &= ~(1U<<4);
		return pc;
	}

	int OpeningSunPenalty() const { return Effective(5); }
	int SupplyShortagePenalty() const { return Effective(6); }

};
