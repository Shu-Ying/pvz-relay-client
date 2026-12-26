#include "Lawn/System/AugmentTest.h"
#include "Lawn/System/ActiveGameConfig.h"
#include <cassert>

int main()
{
	AugmentTestSetup setup;
	assert(setup.runMode == AugmentTestRunMode::Standard);
	assert(setup.coins == 2000);
	assert(setup.ActiveEnemyHexList().empty());
	assert(setup.BuildPersonalCorruption().Empty());
	assert(setup.OpeningSunPenalty() == 0);
	assert(setup.SupplyShortagePenalty() == 0);

	// Toggle enemy hexes
	setup.enemyHexes[static_cast<size_t>(EnemyHex::ThickHide)] = true;
	setup.enemyHexes[static_cast<size_t>(EnemyHex::GargantuarAllyThrow)] = true;
	const auto hexes = setup.ActiveEnemyHexList();
	assert(hexes.size() == 2);
	assert(hexes[0] == EnemyHex::ThickHide);
	assert(hexes[1] == EnemyHex::GargantuarAllyThrow);

	setup.enemyHexes.fill(false); // Isolate personal stats from team vote bonuses.
	// Personal corruption tiers (Silver, Gold, Prismatic, OpeningSun, SupplyShortage)
	setup.personalCorruptionTiers[0] = 1; // corrupt_hp silver (15%)
	setup.personalCorruptionTiers[1] = 2; // corrupt_armor gold (32%)
	setup.personalCorruptionTiers[2] = 3; // corrupt_speed prismatic
	setup.personalCorruptionTiers[5] = 2; // corrupt_opening_sun gold (50)
	setup.personalCorruptionTiers[6] = 1; // corrupt_supply_shortage silver (100 sun)
	const auto pc = setup.BuildPersonalCorruption();
	assert(pc.hpBonusPct == 15);
	assert(pc.armorBonusPct == 32);
	assert(pc.speedBonusPct == 0); // Score uses the trait instead of numeric speed.
	assert(pc.HasPrismatic(EnemyHex::NanoRepair));
	setup.draftScoreMode = false;
	assert(setup.BuildPersonalCorruption().speedBonusPct == 18);
	assert(setup.OpeningSunPenalty() == 50);
	assert(setup.SupplyShortagePenalty() == 100);

	// Boss hijack pool fallback
	const auto pool = ActiveGameConfig::BossMutatorHijackPool();
	assert(pool.size() == 3);
	return 0;
}
