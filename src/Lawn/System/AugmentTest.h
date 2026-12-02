#pragma once

#include "RelayPerks.h"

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
};
