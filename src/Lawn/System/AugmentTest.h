#pragma once

#include "RelayPerks.h"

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
	int stars = 0;
	bool noSeedCooldown = false;
	bool deployMowers = false;
	int zombie = 0;
	int row = 0;
	int graveColumn = 6;
	int bossStartPhase = 1;
	AugmentTestStage stage = AugmentTestStage::Standard;
};
