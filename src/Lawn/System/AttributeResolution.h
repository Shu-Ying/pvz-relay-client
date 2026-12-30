#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

namespace AttributeResolution
{
// Global floor constants per docs/attribute-resolution.md.
// Game runs at 100 ticks/sec; 12 ticks = 0.12s (within 0.1s - 0.15s).
constexpr int MIN_FIRE_INTERVAL = 12;
// Hard floor for intra-burst shot spacing (Repeater pulse bursts), 6 ticks = 0.06s.
constexpr int MIN_SUB_INTERVAL = 6;
constexpr double MIN_CD_RATIO = 0.25;
constexpr float MIN_ZOMBIE_MOVE_RATIO = 0.25f;
constexpr double MIN_ARM_TIME_RATIO = 0.25;
constexpr double MIN_GROW_TIME_RATIO = 0.25;
constexpr double MIN_CRATER_DURATION_RATIO = 0.25;
constexpr double MIN_REDUCTION_MULTIPLIER = 1e-6;

// Positive additive multiplier zone:
// finalValue = (baseValue + flatBonusSum) * (1.0 + generalPercentSum) * independentMultiplierProduct
inline double ResolveAdditiveValueDouble(
	double theBaseValue,
	double theFlatBonusSum = 0.0,
	double theGeneralBonusSum = 0.0,
	double theIndependentMultiplierProduct = 1.0)
{
	return (theBaseValue + theFlatBonusSum) * (1.0 + theGeneralBonusSum) * theIndependentMultiplierProduct;
}

inline int RoundPositiveValue(double theValue)
{
	constexpr int aMax = std::numeric_limits<int>::max();
	if (!(theValue > 1.0))
		return 1;
	if (theValue >= aMax)
		return aMax;
	return static_cast<int>(std::lround(theValue));
}

inline int ResolveAdditiveValue(
	int theBaseValue,
	double theFlatBonusSum = 0.0,
	double theGeneralBonusSum = 0.0,
	double theIndependentMultiplierProduct = 1.0)
{
	if (theBaseValue <= 0 && theFlatBonusSum <= 0.0)
		return 0;
	const double aResolved = ResolveAdditiveValueDouble(
		static_cast<double>(theBaseValue),
		theFlatBonusSum,
		theGeneralBonusSum,
		theIndependentMultiplierProduct);
	return RoundPositiveValue(aResolved);
}

inline int ApplyIndependentMultiplier(int theValue, double theIndependentMultiplier)
{
	if (theValue <= 0)
		return 0;
	return RoundPositiveValue(static_cast<double>(theValue) * theIndependentMultiplier);
}

inline int RestoreExistingArmor(int theArmor, int theMaxArmor, int theRestoration)
{
	if (theArmor <= 0 || theArmor >= theMaxArmor || theRestoration <= 0)
		return theArmor;
	return theArmor + std::min(theRestoration, theMaxArmor - theArmor);
}

inline constexpr int ExecuteThresholdPercent = 5;

inline int ResolveExecuteDamage(int theHealth, int theMaxHealth, int theDamage, int theThresholdPercent)
{
	const auto aRemaining = static_cast<int64_t>(theHealth) - theDamage;
	const auto aThreshold = static_cast<int64_t>(theMaxHealth) * theThresholdPercent;
	return theDamage > 0 && aRemaining > 0 && aRemaining * 100 < aThreshold ? theHealth : theDamage;
}

// Frequency/speed additive zone:
// finalInterval = max(minInterval, baseInterval / (1.0 + speedBonusSum))
inline int ResolveInterval(int theBaseInterval, double theSpeedBonusSum, int theMinInterval = MIN_FIRE_INTERVAL)
{
	if (theBaseInterval <= 0)
		return 0;
	const int aFloor = std::max(1, std::min(theBaseInterval, theMinInterval));
	const double aDivisor = std::max(1e-6, 1.0 + theSpeedBonusSum);
	const int aResolved = static_cast<int>(std::lround(static_cast<double>(theBaseInterval) / aDivisor));
	return std::max(aFloor, aResolved);
}

// Multiplicative reduction zone ("reduce by X%"):
// finalDuration = max(ceil(baseDuration * minRatio), round(baseDuration * prod(1 - r_i)))
inline int ResolveReducedDuration(int theBaseDuration, double theRemainingRatioProduct, double theMinRatio)
{
	if (theBaseDuration <= 0)
		return 0;
	const int aFloor = std::max(1, static_cast<int>(std::ceil(static_cast<double>(theBaseDuration) * theMinRatio)));
	const double aClampedRatio = std::max(MIN_REDUCTION_MULTIPLIER, theRemainingRatioProduct);
	const int aResolved = static_cast<int>(std::lround(static_cast<double>(theBaseDuration) * aClampedRatio));
	return std::max(aFloor, aResolved);
}

// Haste reduction zone ("cooldown/arm haste +X%"):
// finalDuration = max(ceil(baseDuration * minRatio), round(baseDuration / (1 + sum(h_i))))
inline int ResolveHasteDuration(int theBaseDuration, double theHasteSum, double theMinRatio)
{
	if (theBaseDuration <= 0)
		return 0;
	const int aFloor = std::max(1, static_cast<int>(std::ceil(static_cast<double>(theBaseDuration) * theMinRatio)));
	const double aDivisor = std::max(1e-6, 1.0 + theHasteSum);
	const int aResolved = static_cast<int>(std::lround(static_cast<double>(theBaseDuration) / aDivisor));
	return std::max(aFloor, aResolved);
}

inline int ResolveSeedCooldown(int theBaseCooldown, double theRemainingRatioProduct)
{
	return ResolveReducedDuration(theBaseCooldown, theRemainingRatioProduct, MIN_CD_RATIO);
}

// Arm/fuse time may combine multiplicative reductions ("reduce by X%") and haste ("+X% speed").
inline int ResolveArmTime(int theBaseArmTime, double theRemainingRatioProduct, double theHasteSum = 0.0)
{
	if (theBaseArmTime <= 0)
		return 0;
	const int aFloor = std::max(1, static_cast<int>(std::ceil(static_cast<double>(theBaseArmTime) * MIN_ARM_TIME_RATIO)));
	const double aClampedRatio = std::max(MIN_REDUCTION_MULTIPLIER, theRemainingRatioProduct);
	const double aDivisor = std::max(1e-6, 1.0 + theHasteSum);
	const int aResolved = static_cast<int>(std::lround(static_cast<double>(theBaseArmTime) * aClampedRatio / aDivisor));
	return std::max(aFloor, aResolved);
}

inline double ResolveDamageReduction(double theRemainingRatioProduct)
{
	return std::max(MIN_REDUCTION_MULTIPLIER, theRemainingRatioProduct);
}

inline double ResolveChance(double theBaseChance, double theBonusChanceSum = 0.0)
{
	return std::clamp(theBaseChance + theBonusChanceSum, 0.0, 1.0);
}

// Clamp single-shot / lobber shoot windup so firing (mShootingCounter == 1)
// completes before the next round (mLaunchCounter) or non-staggered burst shot resets it.
inline int ClampShootWindup(int theOrigWindup, int theLaunchCounter, int theBurstCap = 0)
{
	if (theOrigWindup <= 1)
		return theOrigWindup;
	int aMaxWindup = std::max(2, theLaunchCounter + 1);
	if (theBurstCap > 0)
		aMaxWindup = std::min(aMaxWindup, std::max(2, theBurstCap));
	return std::clamp(theOrigWindup, 2, aMaxWindup);
}

// Scale shooting animation playback rate proportionally to the trimmed windup duration
// so the visual release frame stays synchronized with the firing tick.
inline float ScaleShootWindupAnimRate(float theBaseRate, int theOrigWindup, int theClampedWindup)
{
	if (theOrigWindup <= 1 || theClampedWindup <= 1 || theClampedWindup >= theOrigWindup)
		return theBaseRate;
	return theBaseRate * static_cast<float>(theOrigWindup - 1) / static_cast<float>(theClampedWindup - 1);
}
}
