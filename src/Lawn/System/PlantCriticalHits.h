#pragma once

#include "../../ConstEnums.h"
#include "../../SexyAppFramework/Common.h"
#include "AttributeResolution.h"
#include <array>
#include <limits>

class Plant;
class Zombie;

struct PlantCritSource
{
	SeedType type;
	Plant* instance; // Projectiles can hit after their source plant has disappeared.
};

struct PlantDamageCritSnapshot
{
	static constexpr uint32_t UnsetRoll = UINT32_MAX;
	double chance = 0.0;
	double multiplier = 1.0;
	uint32_t fixedRoll = UnsetRoll;

	static constexpr PlantDamageCritSnapshot Resolve(double theChance, double theMultiplier, uint32_t theFixedRoll = UnsetRoll)
	{
		const double aChance = std::clamp(theChance, 0.0, 1.0);
		const double anOverflow = std::max(0.0, theChance - 1.0);
		return {aChance, theMultiplier + anOverflow * (theMultiplier - 1.0), theFixedRoll};
	}

	bool RollHit() const
	{
		return fixedRoll == UnsetRoll ? Roll(chance) : fixedRoll / (Sexy::SEXY_RAND_MAX + 1.0) < chance;
	}

	bool TryApply(int& theDamage) const
	{
		if (theDamage <= 0 || !RollHit())
			return false;
		theDamage = AttributeResolution::ApplyIndependentMultiplier(theDamage, multiplier);
		return true;
	}

private:
	friend class PlantCriticalHits;

	static bool Roll(double theChance)
	{
		return theChance >= 1.0 || (theChance > 0.0 && Sexy::Rand() / 2147483648.0 < theChance);
	}
};

static_assert(PlantDamageCritSnapshot::Resolve(1.2, 2.0).chance == 1.0);
static_assert(PlantDamageCritSnapshot::Resolve(1.2, 2.0).multiplier == 2.2);
static_assert(PlantDamageCritSnapshot::Resolve(1.2, 1.5).multiplier == 1.6);

class PlantCriticalHits
{
public:
	double globalCritRate = 0.0;
	std::array<double, NUM_SEED_TYPES> plantCritRates{};
	bool highDamageCanCrit = true;
	// finalDamage is the resolved hit strength before armor absorption and lethal clamping.
	void (*OnDamageCrit)(PlantCritSource plant, Zombie& zombie, int finalDamage) = nullptr;
	void (*OnSunCrit)(Plant& plant, int sunAmount) = nullptr;

	PlantDamageCritSnapshot SnapshotDamageCrit(SeedType thePlant, double theBonusRate) const
	{
		const bool aHighDamage = IsHighDamagePlant(thePlant);
		if (aHighDamage && !highDamageCanCrit)
			return {};
		return PlantDamageCritSnapshot::Resolve(RawChance(thePlant, theBonusRate),
			aHighDamage ? 1.5 : CriticalMultiplier);
	}

	bool TryDamageCrit(SeedType thePlant, double theBonusRate, int& theDamage) const
	{
		return SnapshotDamageCrit(thePlant, theBonusRate).TryApply(theDamage);
	}

	double SunCritRate(SeedType thePlant, double theBonusRate) const
	{
		return AttributeResolution::ResolveChance(0.0, RawChance(thePlant, theBonusRate));
	}

	static constexpr bool SpendSunCharge(int& theCharge)
	{
		if (theCharge < 100)
			return false;
		theCharge = std::min(theCharge - 100, 99);
		return true;
	}

	bool TrySunCrit(SeedType thePlant, double theBonusRate, int theMissBonusBasisPoints, int& theMisses) const
	{
		const double aBaseChance = SunCritRate(thePlant, theBonusRate);
		const double aChance = AttributeResolution::ResolveChance(aBaseChance,
			theMisses * theMissBonusBasisPoints / 10000.0);
		if (PlantDamageCritSnapshot::Roll(aChance))
		{
			theMisses = 0;
			return true;
		}
		theMisses = std::min(theMisses + 1, 10000);
		return false;
	}

private:
	static constexpr double CriticalMultiplier = 2.0;

	double RawChance(SeedType thePlant, double theBonusRate = 0.0) const
	{
		const auto anIndex = static_cast<size_t>(thePlant);
		const double aPlantRate = anIndex < plantCritRates.size() ? plantCritRates[anIndex] : 0.0;
		return globalCritRate + aPlantRate + theBonusRate;
	}

	static bool IsHighDamagePlant(SeedType thePlant)
	{
		switch (thePlant)
		{
		case SEED_CHERRYBOMB:
		case SEED_JALAPENO:
		case SEED_POTATOMINE:
		case SEED_SQUASH:
		case SEED_DOOMSHROOM:
		case SEED_COBCANNON:
		case SEED_EXPLODE_O_NUT:
		case SEED_GIANT_WALLNUT:
			return true;
		default:
			return false;
		}
	}
};
