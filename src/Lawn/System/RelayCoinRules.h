#pragma once

// Pure coin arithmetic shared by the race clear money bag, score-mode Hoarding
// and score-mode coin drops. No game or config dependencies so tests can
// include it directly.

namespace RelayCoinRules
{
// PlayerInfo::mCoins stores money in $10 units.
inline constexpr int kDisplayDollarsPerUnit = 10;

// Each combat player adds perPlayerBonusPercent to the base amount; the result
// is rounded up to the next $10 unit.
constexpr int VariantBagCoinUnits(int theBaseDisplay, int thePerPlayerBonusPercent, int theActivePlayers)
{
	if (theBaseDisplay <= 0)
		return 0;
	const int players = theActivePlayers < 1 ? 1 : theActivePlayers;
	const int bonus = thePerPlayerBonusPercent < 0 ? 0 : thePerPlayerBonusPercent;
	const long long multPercent = 100LL + static_cast<long long>(bonus) * players;
	const long long scaled = static_cast<long long>(theBaseDisplay) * multPercent;
	const long long divisor = 100LL * kDisplayDollarsPerUnit;
	return static_cast<int>((scaled + divisor - 1) / divisor);
}

struct PercentBonusResult
{
	int amount = 0;
	int remainder = 0;
};

// Adds thePercent of theAmount and carries the fractional hundredths in
// theRemainder, so small pickups still earn their exact share over time.
constexpr PercentBonusResult ApplyPercentBonus(int theAmount, int thePercent, int theRemainder)
{
	if (theAmount <= 0 || thePercent <= 0)
		return {theAmount, theRemainder < 0 ? 0 : theRemainder % 100};
	const long long scaled = static_cast<long long>(theAmount) * thePercent + (theRemainder < 0 ? 0 : theRemainder);
	return {theAmount + static_cast<int>(scaled / 100), static_cast<int>(scaled % 100)};
}

// Scales a base drop threshold (out of the 30000 roll) by the zombie drop factor
// and a percentage multiplier expressed in hundredths (160 = 1.6x).
constexpr int ScaledDropThreshold(int theBase, int theDropFactor, int theMultHundredths)
{
	const long long value = static_cast<long long>(theBase) * theDropFactor * theMultHundredths / 100;
	return value > 0x3fffffff ? 0x3fffffff : static_cast<int>(value);
}

struct ScoreExtraLoot
{
	int extraGold = 0;
	int diamondChancePercent = 0;
	int eliteGoldChancePercent = 0;
};

// Bonus loot for high value score-mode units. Callers exclude zero-value and
// special units (backup dancer, imp, yeti) before calling.
constexpr ScoreExtraLoot ScoreModeExtraLoot(int theCost, int theEliteMinCost, int theEliteGoldChancePercent,
	int theGargMinCost, int theGargExtraGold, int theGargDiamondChancePercent)
{
	if (theCost <= 0)
		return {};
	if (theCost >= theGargMinCost)
		return {theGargExtraGold, theGargDiamondChancePercent, 0};
	if (theCost >= theEliteMinCost)
		return {0, 0, theEliteGoldChancePercent};
	return {};
}

constexpr bool CanSpawnGroundCoin(int theGroundCoins, int theSoftCap)
{
	return theSoftCap <= 0 || theGroundCoins < theSoftCap;
}

struct KillSunResult
{
	int accumBp = 0;
	int sunDrops = 0;
};

// Evaluate each threshold only once. Carry alone never triggers a drop.
template<class Threshold>
constexpr KillSunResult AccumulateKillSun(int carry, int gain, Threshold thresholdAtOffset)
{
	KillSunResult result{carry, 0};
	if (gain <= 0)
		return result;
	result.accumBp += gain;
	int threshold = thresholdAtOffset(0);
	while (threshold > 0 && result.accumBp >= threshold)
	{
		result.accumBp -= threshold;
		threshold = thresholdAtOffset(++result.sunDrops);
	}
	return result;
}

constexpr bool AugmentTestLootBlocked(bool theSandboxActive, bool theLanHexTest)
{
	return theSandboxActive || theLanHexTest;
}
}
