// Standalone checks for relay coin arithmetic. Build:
//   cl /std:c++20 /EHsc /I src tests\RelayCoinRulesTests.cpp
#include "Lawn/System/RelayCoinRules.h"
#include <cassert>

using namespace RelayCoinRules;

// Race clear bag: +25% per combat player, rounded up to $10 units.
static_assert(VariantBagCoinUnits(1000, 25, 1) == 125);
static_assert(VariantBagCoinUnits(1000, 25, 2) == 150);
static_assert(VariantBagCoinUnits(1000, 25, 3) == 175);
static_assert(VariantBagCoinUnits(1000, 25, 4) == 200);
static_assert(VariantBagCoinUnits(1000, 25, 8) == 300);
static_assert(VariantBagCoinUnits(500, 25, 1) == 63);
static_assert(VariantBagCoinUnits(500, 25, 2) == 75);
static_assert(VariantBagCoinUnits(500, 25, 3) == 88);
static_assert(VariantBagCoinUnits(500, 25, 4) == 100);
static_assert(VariantBagCoinUnits(500, 25, 5) == 113);
static_assert(VariantBagCoinUnits(1000, 25, 0) == 125, "player count never drops below 1");
static_assert(VariantBagCoinUnits(0, 25, 4) == 0);

constexpr auto late = [](int) { return 1000; };
constexpr auto p1 = [](int n) { return n < 2 ? 100 : 200; };
constexpr auto p2 = [](int n) { return n == 0 ? 400 : 600; };
static_assert(AccumulateKillSun(0, 200, p1).sunDrops == 2);
static_assert(AccumulateKillSun(0, 200, p1).accumBp == 0);
static_assert(AccumulateKillSun(500, 0, p2).sunDrops == 0);
static_assert(AccumulateKillSun(500, 100, p2).accumBp == 200);
static_assert(AccumulateKillSun(900, 100, late).sunDrops == 1);
static_assert(AccumulateKillSun(900, 100, late).accumBp == 0);
static_assert(AccumulateKillSun(0, 400, late).sunDrops == 0);
static_assert(AccumulateKillSun(800, 2500, late).sunDrops == 3);
static_assert(AccumulateKillSun(800, 2500, late).accumBp == 300);

// Test-board loot guard covers both the sandbox and the LAN "Hex Test" room.
static_assert(AugmentTestLootBlocked(true, false));
static_assert(AugmentTestLootBlocked(false, true));
static_assert(!AugmentTestLootBlocked(false, false));

// Score-mode bonus loot tiers.
static_assert(ScoreModeExtraLoot(10, 5, 35, 10, 2, 8).extraGold == 2);
static_assert(ScoreModeExtraLoot(10, 5, 35, 10, 2, 8).diamondChancePercent == 8);
static_assert(ScoreModeExtraLoot(10, 5, 35, 10, 2, 8).eliteGoldChancePercent == 0);
static_assert(ScoreModeExtraLoot(6, 5, 35, 10, 2, 8).eliteGoldChancePercent == 35);
static_assert(ScoreModeExtraLoot(6, 5, 35, 10, 2, 8).extraGold == 0);
static_assert(ScoreModeExtraLoot(4, 5, 35, 10, 2, 8).eliteGoldChancePercent == 0);
static_assert(ScoreModeExtraLoot(0, 5, 35, 10, 2, 8).extraGold == 0, "0-value units get nothing");

// Ground coin soft cap.
static_assert(CanSpawnGroundCoin(23, 24));
static_assert(!CanSpawnGroundCoin(24, 24));
static_assert(!CanSpawnGroundCoin(30, 24));
static_assert(CanSpawnGroundCoin(99, 0), "0 disables the cap");

// Drop thresholds scale by 1.6x (P1-P3) and 1.1x (P4).
static_assert(ScaledDropThreshold(2514, 1, 160) == 4022);
static_assert(ScaledDropThreshold(264, 1, 110) == 290);
static_assert(ScaledDropThreshold(2514, 2, 100) == 5028);

int main()
{
	// Five silver coins (1 unit each) with +20%: the fifth pickup carries the extra unit.
	int remainder = 0;
	int total = 0;
	for (int i = 0; i < 5; ++i)
	{
		const auto r = ApplyPercentBonus(1, 20, remainder);
		remainder = r.remainder;
		total += r.amount;
		assert(r.amount == (i == 4 ? 2 : 1));
	}
	assert(total == 6 && remainder == 0);

	// Gold ($50) -> $60, diamond ($1,000) -> $1,200, no rounding drift.
	assert(ApplyPercentBonus(5, 20, 0).amount == 6);
	assert(ApplyPercentBonus(5, 20, 0).remainder == 0);
	assert(ApplyPercentBonus(100, 20, 0).amount == 120);
	assert(ApplyPercentBonus(100, 20, 0).remainder == 0);
	assert(ApplyPercentBonus(3, 0, 40).amount == 3);
	return 0;
}
