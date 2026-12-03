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
	double chance = 0.0;
	double multiplier = 1.0;

	static constexpr PlantDamageCritSnapshot Resolve(double theChance, double theMultiplier)
	{
		const double aChance = std::clamp(theChance, 0.0, 1.0);
		const double anOverflow = std::max(0.0, theChance - 1.0);
		return {aChance, theMultiplier + anOverflow * (theMultiplier - 1.0)};
	}

	bool TryApply(int& theDamage) const
	{
		if (theDamage <= 0 || !Roll(chance))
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

	bool TrySunCrit(SeedType thePlant, int& theAmount)
	{
		const double aChance = AttributeResolution::ResolveChance(0.0, RawChance(thePlant));
		if (theAmount <= 0 || !(aChance > 0.0))
			return false;

		// If G1 and G2 are geometric with parameter q, the waiting time
		// G1 + G2 - 1 has mean 2/q - 1 = 1/chance. This is its hazard after n misses.
		const double q = 2.0 * aChance / (1.0 + aChance);
		const double n = sun_crit_miss_count;
		if (!PlantDamageCritSnapshot::Roll(q * (q * (n + 1.0) / (1.0 + n * q))))
		{
			if (sun_crit_miss_count < std::numeric_limits<uint32_t>::max())
				++sun_crit_miss_count;
			return false;
		}

		sun_crit_miss_count = 0;
		theAmount = AttributeResolution::ApplyIndependentMultiplier(theAmount, CriticalMultiplier);
		return true;
	}

private:
	static constexpr double CriticalMultiplier = 2.0;
	uint32_t sun_crit_miss_count = 0;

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
