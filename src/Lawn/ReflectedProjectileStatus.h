#pragma once

#include "System/ActiveGameConfig.h"
#include "System/ZombieElementComponent.h"
#include <algorithm>
#include <array>
#include <cstdint>

enum class ReflectedProjectileKind : int32_t
{
	None, Normal, Cold, Fire, Poison, Shock
};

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

inline int ReflectedDamage(ReflectedProjectileKind theKind)
{
	using Kind = ReflectedProjectileKind;
	switch (theKind)
	{
	case Kind::Cold: return ActiveGameConfig::Int("zombie_mechanics.iron_door.cold_damage", 40, 0, 100000);
	case Kind::Fire: return ActiveGameConfig::Int("zombie_mechanics.iron_door.fire_damage", 40, 0, 100000);
	case Kind::Poison: return ActiveGameConfig::Int("zombie_mechanics.iron_door.poison_damage", 35, 0, 100000);
	case Kind::Shock: return ActiveGameConfig::Int("zombie_mechanics.iron_door.shock_damage", 40, 0, 100000);
	default: return ActiveGameConfig::Int("zombie_mechanics.iron_door.normal_damage", 40, 0, 100000);
	}
}

inline void ApplyReflectedStatus(ReflectedProjectileStatus& theStatus, ReflectedProjectileKind theKind)
{
	using Kind = ReflectedProjectileKind;
	switch (theKind)
	{
	case Kind::Cold:
		theStatus.slowTicks = ActiveGameConfig::Int("zombie_mechanics.iron_door.slow_ticks", 300, 0, 10000);
		break;
	case Kind::Poison:
		theStatus.AddPoison(ActiveGameConfig::Int("zombie_mechanics.iron_door.poison_ticks", 400, 0, 10000));
		break;
	case Kind::Shock:
		theStatus.paralysisTicks = ActiveGameConfig::Int("zombie_mechanics.iron_door.paralysis_ticks", 80, 0, 10000);
		break;
	default:
		break;
	}
}

inline void ResolveReflectedPlantHit(auto& board, auto& plant, ReflectedProjectileKind kind, int damage)
{
	if (kind == ReflectedProjectileKind::Fire)
	{
		board.ResolvePlantFireHit(&plant, damage, ActiveGameConfig::ReflectedFireGaugePercent() * 100);
		return;
	}
	plant.TakeDamage(damage, nullptr);
	if (!plant.mDead && plant.mPlantHealth > 0)
		ApplyReflectedStatus(plant.mReflectedStatus, kind);
}
