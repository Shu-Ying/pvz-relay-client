#pragma once

#include "../../ConstEnums.h"
#include <algorithm>
#include <cstdint>

enum class ElementType : uint8_t { None, Ice, Fire, Poison };
enum class ElementState : uint8_t { Idle, Active, Fatigue };

struct ZombieElementComponent
{
	static constexpr int FullGauge = 10000;
	static constexpr int DamageScale = 10000;
	static constexpr int DecayDelay = 200;
	static constexpr int DecayPerTick = 10;
	static constexpr int IceDuration = 200;
	static constexpr int FireDuration = 300;
	static constexpr int PoisonDuration = 600;
	static constexpr int PoisonExtension = 50;
	static constexpr int MaxPoisonExtension = 300;
	static constexpr int FatigueDuration = 500;
	static constexpr int TenaciousFatigueDuration = 800;
	static constexpr int FrostbiteDuration = 150;
	static constexpr int CorrosionDuration = 400;
	static constexpr int MistDuration = 300;
	static constexpr double MeltMultiplier = 2.5;
	static constexpr double BurningFireMultiplier = 1.05;
	static constexpr int SpreadPercent = 25;
	static constexpr int FirePeaPercent = 5;
	static constexpr int LargeFireHitPercent = 80;
	static constexpr int ScorchPercent = 2;
	static constexpr int PuffProjectilePercent = 6;
	static constexpr int ShortRangeSporePercent = 4;
	static constexpr int FumeSprayPercent = 12;
	static constexpr int GloomRoundCapPercent = 15;

	static constexpr int ScalePoisonBuildup(int theAmountBp, int theMetalHelms)
	{
		return theAmountBp * (100 - 35 * theMetalHelms) / 100;
	}

	static constexpr int64_t PoisonDamagePerTickScaled(int theBodyMaxHealth, bool theEliteOrGiant)
	{
		const int64_t aRate = (15 * DamageScale + 150LL * theBodyMaxHealth) / 100;
		return theEliteOrGiant ? std::min<int64_t>(aRate, 90 * DamageScale / 100) : aRate;
	}

	ElementType type = ElementType::None;
	ElementState state = ElementState::Idle;
	int gaugeBp = 0;
	int ticks = 0;
	int decayTicks = 0;
	int poisonExtendedTicks = 0;
	int64_t dotRemainingScaled = 0;
	SeedType triggerPlant = SEED_NONE;
	int owner = -1;
	int64_t dotRateScaled = 0;
	int dotCarryScaled = 0;
	bool frostbite = false;
	int corrosionTicks = 0;
	int mistSlowTicks = 0;

	constexpr bool IsActive(ElementType theType) const
	{
		return state == ElementState::Active && type == theType;
	}

	// Returns true exactly on the hit that fills the gauge.
	constexpr bool Add(ElementType theType, int theAmountBp)
	{
		if (state != ElementState::Idle || theType == ElementType::None || theAmountBp <= 0)
			return false;
		if (type == theType || type == ElementType::None)
		{
			type = theType;
			gaugeBp = std::min(FullGauge, gaugeBp + theAmountBp);
			decayTicks = DecayDelay;
		}
		else if (theAmountBp < gaugeBp)
			gaugeBp -= theAmountBp;
		else
		{
			gaugeBp = std::min(FullGauge, theAmountBp - gaugeBp);
			type = gaugeBp > 0 ? theType : ElementType::None;
			decayTicks = gaugeBp > 0 ? DecayDelay : 0;
		}
		return gaugeBp == FullGauge;
	}

	constexpr void AdvanceGauge()
	{
		if (decayTicks > 0)
			--decayTicks;
		else if (gaugeBp > 0)
		{
			gaugeBp = std::max(0, gaugeBp - DecayPerTick);
			if (gaugeBp == 0)
				type = ElementType::None;
		}
	}

	constexpr void End()
	{
		const int aCorrosion = corrosionTicks;
		const int aMistSlow = mistSlowTicks;
		*this = {.state = ElementState::Fatigue, .ticks = FatigueDuration,
			.corrosionTicks = aCorrosion, .mistSlowTicks = aMistSlow};
	}

	constexpr bool IsValid() const
	{
		if (type > ElementType::Poison || state > ElementState::Fatigue ||
			gaugeBp < 0 || gaugeBp > FullGauge || ticks < 0 ||
			decayTicks < 0 || decayTicks > DecayDelay || poisonExtendedTicks < 0 ||
			poisonExtendedTicks > MaxPoisonExtension || dotRemainingScaled < 0 ||
			dotRateScaled < 0 || dotCarryScaled < 0 || dotCarryScaled >= DamageScale ||
			dotRemainingScaled > INT64_C(2147483647) * DamageScale ||
			dotRateScaled > INT64_C(2147483647) * DamageScale ||
			corrosionTicks < 0 || corrosionTicks > CorrosionDuration ||
			mistSlowTicks < 0 || mistSlowTicks > MistDuration ||
			triggerPlant < SEED_NONE || triggerPlant >= NUM_SEEDS_IN_CHOOSER ||
			(owner != -1 && (owner < 1 || owner > 4)))
			return false;
		const bool aHasDot = dotRemainingScaled || dotRateScaled || dotCarryScaled;
		if (state == ElementState::Active)
		{
			if (gaugeBp != FullGauge || ticks == 0 || decayTicks != 0 || type == ElementType::None)
				return false;
			if (type == ElementType::Ice)
				return ticks <= (frostbite ? FrostbiteDuration : IceDuration) && !poisonExtendedTicks && !aHasDot;
			if (type == ElementType::Fire)
				return ticks <= FireDuration && !frostbite && !poisonExtendedTicks;
			return ticks <= PoisonDuration + poisonExtendedTicks && !frostbite;
		}
		if (aHasDot || poisonExtendedTicks || frostbite || triggerPlant != SEED_NONE || owner != -1)
			return false;
		if (state == ElementState::Fatigue)
			return type == ElementType::None && gaugeBp == 0 && decayTicks == 0 && ticks > 0 && ticks <= TenaciousFatigueDuration;
		return ticks == 0 && gaugeBp < FullGauge &&
			(gaugeBp > 0 ? type != ElementType::None : type == ElementType::None && decayTicks == 0);
	}
};

static_assert(ZombieElementComponent::ScalePoisonBuildup(400, 0) == 400);
static_assert(ZombieElementComponent::ScalePoisonBuildup(400, 1) == 260);
static_assert(ZombieElementComponent::ScalePoisonBuildup(400, 2) == 120);
static_assert(ZombieElementComponent::PoisonDamagePerTickScaled(270, false) == 1905);
static_assert(ZombieElementComponent::PoisonDamagePerTickScaled(6000, true) == 9000);

static_assert([] {
	ZombieElementComponent gauge;
	gauge.Add(ElementType::Fire, 500);
	gauge.Add(ElementType::Ice, 800);
	return gauge.type == ElementType::Ice && gauge.gaugeBp == 300;
}());
static_assert([] {
	ZombieElementComponent gauge;
	gauge.End();
	return !gauge.Add(ElementType::Poison, 10000) && gauge.IsValid();
}());
static_assert([] {
	ZombieElementComponent gauge;
	gauge.Add(ElementType::Fire, 500);
	for (int i = 0; i < ZombieElementComponent::DecayDelay; ++i)
		gauge.AdvanceGauge();
	if (gauge.gaugeBp != 500)
		return false;
	gauge.AdvanceGauge();
	gauge.Add(ElementType::Poison, 490);
	return gauge.gaugeBp == 0 && gauge.type == ElementType::None && gauge.IsValid();
}());
