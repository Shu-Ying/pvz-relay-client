#pragma once

#include "ActiveGameConfig.h"
#include "EnemyHex.h"
#include "MapThemeManager.h"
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
	static constexpr int kMapCount = 7; // 0..4 vanilla, 5=Ancient Egypt, 6=Dark Ages

	static constexpr int BaseTerrainMap(int mapIndex)
	{
		if (mapIndex == 5) return 0; // Ancient Egypt -> Day
		if (mapIndex == 6) return 1; // Dark Ages -> Night
		return (mapIndex >= 0 && mapIndex <= 4) ? mapIndex : 0;
	}

	static constexpr MapTheme MapThemeForIndex(int mapIndex)
	{
		if (mapIndex == 5) return MapTheme::AncientEgypt;
		if (mapIndex == 6) return MapTheme::DarkAges;
		return MapTheme::Classic;
	}

	static constexpr MapTheme EffectiveSandboxMapTheme(int mapIndex, AugmentTestStage stage)
	{
		if (stage == AugmentTestStage::WaterwayTracks ||
			stage == AugmentTestStage::FullPool ||
			stage == AugmentTestStage::BossZomboss ||
			stage == AugmentTestStage::Column)
			return MapTheme::Classic;
		const MapTheme theme = MapThemeForIndex(mapIndex);
		if (stage == AugmentTestStage::LightningNight && theme == MapTheme::AncientEgypt)
			return MapTheme::Classic;
		return theme;
	}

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

	// Enemy hexes (20, 2 retired) & Personal corruption (9)
	std::array<bool, 20> enemyHexes{};
	std::array<int, 9> personalCorruptionTiers{}; // 0=Off, 1=Silver, 2=Gold, 3=Prismatic

	// Settlement simulation
	int simPlayerCount = 2; // 1..4
	int simMowersLeft = 5;  // 0..7
	int simSelfTrophy = 0;        // 0=None, 1=Silver, 2=Gold
	int simTeammateTrophyPct = 0; // 0..6 simulated teammate sunflower aura %

	std::vector<EnemyHex> ActiveEnemyHexList() const
	{
		std::vector<EnemyHex> out;
		for (size_t i = 0; i < enemyHexes.size(); ++i)
			if (enemyHexes[i] && !EnemyHexDefinitions[i].retired)
				out.push_back(static_cast<EnemyHex>(i));
		return out;
	}

	std::array<int, 9> pickedStats{};
	std::array<std::vector<int>, 2> pickedMultiplicativeBp{};
	struct PickedCorruptionRecord
	{
		PersonalCorruptionEntry entry;
		bool isPact = false;
	};
	std::vector<PickedCorruptionRecord> pickedCorruptionHistory;
	uint8_t pickedTraits = 0;

	int Effective(size_t i) const
	{
		const auto& def = PersonalCorruptionAffixDefinitions[i];
		const auto tier = personalCorruptionTiers[i];
		if (def.IsMultiplicativeBp())
		{
			std::vector<int> bps = pickedMultiplicativeBp[i - 7];
			if (tier > 0 && !(tier == 3 && draftScoreMode))
				bps.push_back(def.ValueBp(tier));
			return ResolveMultiplicativeBp(bps, def.CapBp());
		}
		constexpr int votes[] = {25, 25, 18, 35, 25};
		int total = pickedStats[i] + (i < 5 && enemyHexes[i] ? votes[i] : 0);
		if (tier > 0 && !(tier == 3 && draftScoreMode))
			total += def.Value(tier);
		return std::min(total, def.Cap());
	}

	PersonalCorruption BuildPersonalCorruption() const
	{
		PersonalCorruption pc{uint16_t(Effective(0)), uint16_t(Effective(1)), uint16_t(Effective(2)),
			uint16_t(Effective(3)), uint16_t(Effective(4)), pickedTraits,
			uint16_t(Effective(7)), uint16_t(Effective(8))};
		for (size_t i = 0; i < ScoreTraits.size(); ++i)
			if (!IsEnemyHexRetired(ScoreTraits[i]) && draftScoreMode && personalCorruptionTiers[i] == 3)
				pc.prismaticMask |= 1U << i;
		return pc;
	}

	int OpeningSunPenalty() const { return Effective(5); }
	int SupplyShortagePenalty() const { return Effective(6); }

};
