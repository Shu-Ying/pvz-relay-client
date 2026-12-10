#pragma once

#include "System/ActiveGameConfig.h"
#include <algorithm>
#include <array>
#include <cstdint>

struct ReflectedProjectileStatus
{
	struct DamageOverTime
	{
		int32_t ticks = 0;
		int32_t remainder = 0;

		int Advance(int theDamagePerSecond)
		{
			if (ticks <= 0)
				return 0;
			--ticks;
			const int aDamage = remainder + theDamagePerSecond;
			remainder = ticks > 0 ? aDamage % 100 : 0;
			return aDamage / 100;
		}
	};

	int32_t slowTicks = 0;
	int32_t paralysisTicks = 0;
	int32_t slowProgress = 0;
	DamageOverTime burn;
	std::array<DamageOverTime, 8> poison{};

	bool IsActive() const
	{
		return slowTicks > 0 || paralysisTicks > 0 || burn.ticks > 0 ||
			std::ranges::any_of(poison, [](const auto& aStack) { return aStack.ticks > 0; });
	}

	void AddPoison(int theTicks)
	{
		const int aLimit = ActiveGameConfig::Int("zombie_mechanics.iron_door.poison_max_stacks", 2, 1, poison.size());
		auto anEnd = poison.begin() + aLimit;
		auto aStack = std::min_element(poison.begin(), anEnd,
			[](const auto& a, const auto& b) { return a.ticks < b.ticks; });
		aStack->ticks = theTicks;
	}

	int AdvanceDamage()
	{
		int aDamage = burn.ticks > 0 ? burn.Advance(
			ActiveGameConfig::Int("zombie_mechanics.iron_door.burn_damage_per_second", 10, 0, 100000)) : 0;
		if (std::ranges::any_of(poison, [](const auto& aStack) { return aStack.ticks > 0; }))
		{
			const int aRate = ActiveGameConfig::Int("zombie_mechanics.iron_door.poison_damage_per_second", 8, 0, 100000);
			for (auto& aStack : poison)
				aDamage += aStack.Advance(aRate);
		}
		return aDamage;
	}
};
