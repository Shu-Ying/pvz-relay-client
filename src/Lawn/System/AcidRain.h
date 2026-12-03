#pragma once

#include "ZombieElementComponent.h"

namespace AcidRain
{
constexpr int TicksPerSecond = 100;
constexpr int WarningTicks = 3 * TicksPerSecond;
constexpr int RainTicks = 5 * TicksPerSecond;
constexpr int ArmorDamage = 50;
constexpr int PoisonPercent = 10;

struct Corrosion
{
	int ticksLeft = 0;
	int pulseTicks = TicksPerSecond;
	int damageRemainder = 0;

	constexpr void Refresh() { ticksLeft = RainTicks; }

	constexpr bool Advance()
	{
		if (ticksLeft <= 0)
			return false;
		--ticksLeft;
		if (--pulseTicks != 0)
			return false;
		pulseTicks = TicksPerSecond;
		return true;
	}

	constexpr int Damage(int theMaxHealth)
	{
		// Carry fractional damage between pulses. 1.5% is exactly 3/200.
		const int64_t aScaled = static_cast<int64_t>(theMaxHealth) * 3 + damageRemainder;
		damageRemainder = static_cast<int>(aScaled % 200);
		return 10 + static_cast<int>(aScaled / 200);
	}
};

struct PlantExposure
{
	Corrosion corrosion;
	ZombieElementComponent element;
};

static_assert([] {
	Corrosion acid;
	acid.Refresh();
	for (int i = 0; i < 50; ++i)
		if (acid.Advance())
			return false;
	acid.Refresh();
	int pulses = 0, damage = 0;
	for (int i = 0; i < 500; ++i)
		if (acid.Advance())
		{
			++pulses;
			damage += acid.Damage(333);
		}
	return pulses == 5 && damage == 74 && acid.ticksLeft == 0 && !acid.Advance();
}());
}
