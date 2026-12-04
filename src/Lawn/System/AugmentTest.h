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
	BlindBox
};

struct AugmentTestSetup
{
	std::vector<RelayPerkState::HeldPerk> perks;
	std::vector<SeedType> seeds{SEED_SUNFLOWER, SEED_PEASHOOTER, SEED_WALLNUT};
	SeedType imitater = SEED_PEASHOOTER;
	int map = 0;
	int sun = 3000;
	int stars = 0;
	int zombie = 0;
	int row = 0;
	int graveColumn = 6;
	AugmentTestStage stage = AugmentTestStage::Standard;
};
