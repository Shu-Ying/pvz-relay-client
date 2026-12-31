#pragma once

#include "ZombieElementComponent.h"
#include <cmath>

// Single source of truth for fire-element plants immune to snow-skating freezing.
// Imitater is evaluated post-morph by its resulting Plant::mSeedType.
inline constexpr bool IsFireElementPlant(SeedType theSeed) noexcept
{
	return theSeed == SEED_TORCHWOOD || theSeed == SEED_JALAPENO || theSeed == SEED_SNAPDRAGON;
}

inline constexpr bool IsIceElementPlant(SeedType seed) noexcept
{
	return seed == SEED_SNOWPEA || seed == SEED_WINTERMELON || seed == SEED_ICESHROOM || seed == SEED_ICEBERG_LETTUCE;
}

struct PlantElements
{
	using Rules = ZombieElementComponent;
	Rules slot;
	int iceFatigue = 0;
	int fireFatigue = 0;
	int burnTotal = 0;
	int umbrellaRainCarry = 0; // Transient per-plant remainder, cleared with the board map.

	bool Empty() const { return !slot.gaugeBp && !iceFatigue && !fireFatigue && !umbrellaRainCarry; }

	// Fatigue blocks only the overflow into that element, never cancellation.
	void Add(ElementType type, int bp, int health = 0)
	{
		if (type == ElementType::Ice ? iceFatigue : fireFatigue)
			bp = slot.type == type ? 0 : std::min(bp, slot.gaugeBp);
		if (!slot.Add(type, bp))
			return;
		slot.state = ElementState::Active;
		slot.decayTicks = 0;
		slot.ticks = type == ElementType::Ice ? Rules::IceDuration : Rules::FireDuration;
		if (type == ElementType::Fire)
			burnTotal = std::max(1, static_cast<int>((int64_t{health} + 2) / 4));
	}

	// A lethal callback may erase the entry. Reacquire it only for a surviving hit.
	static bool FireHit(auto& elements, auto id, auto& plant, int damage, int bp, bool force)
	{
		const auto it = elements.find(id);
		const bool melt = it != elements.end() && it->second.slot.IsActive(ElementType::Ice);
		if (melt)
		{
			it->second.slot = {};
			it->second.iceFatigue = Rules::FatigueDuration;
			damage = static_cast<int>(std::lround(damage * Rules::MeltMultiplier));
		}
		plant.TakeDamage(damage, nullptr, false, true);
		if (!melt && !plant.mDead && plant.mPlantHealth > 0)
			elements[id].AddFire(bp, plant.mPlantHealth, force);
		return melt;
	}

	void AddFire(int bp, int health, bool force = false)
	{
		if (force && !slot.IsActive(ElementType::Ice))
		{
			fireFatigue = 0;
			slot = {};
			bp = Rules::FullGauge;
		}
		Add(ElementType::Fire, bp, health);
	}

	int Advance(int iceDecayBpPerTick = Rules::DecayPerTick, int iceThawSteps = 1)
	{
		if (iceFatigue) --iceFatigue;
		if (fireFatigue) --fireFatigue;
		if (slot.state != ElementState::Active)
		{
			if (slot.type == ElementType::Ice)
			{
				if (slot.decayTicks > 0)
					--slot.decayTicks;
				else if (slot.gaugeBp > 0 && iceDecayBpPerTick > 0)
				{
					slot.gaugeBp = std::max(0, slot.gaugeBp - iceDecayBpPerTick);
					if (slot.gaugeBp == 0)
						slot.type = ElementType::None;
				}
			}
			else
			{
				slot.AdvanceGauge();
			}
			return 0;
		}
		const bool burning = slot.type == ElementType::Fire;
		const int elapsed = Rules::FireDuration - slot.ticks;
		const int64_t total = burnTotal;
		const int damage = burning
			? static_cast<int>(total * (elapsed + 1) / Rules::FireDuration -
				total * elapsed / Rules::FireDuration)
			: 0;
		const int step = burning ? 1 : std::max(1, iceThawSteps);
		slot.ticks = std::max(0, slot.ticks - step);
		if (slot.ticks == 0)
		{
			(burning ? fireFatigue : iceFatigue) = Rules::FatigueDuration;
			slot = {};
			burnTotal = 0;
		}
		return damage;
	}

	// SNOWSTACK has only ice fields. Never reinterpret a fire gauge as ice.
	Rules SnowState() const
	{
		if (iceFatigue)
			return {.state = ElementState::Fatigue, .ticks = iceFatigue};
		return slot.type == ElementType::Ice ? slot : Rules{};
	}

	// Clears any residual snow-skating ice state without disturbing Explorer fire burn.
	bool ClearSnowIce()
	{
		bool cleared = false;
		if (slot.type == ElementType::Ice)
		{
			slot = {};
			cleared = true;
		}
		if (iceFatigue != 0)
		{
			iceFatigue = 0;
			cleared = true;
		}
		return cleared;
	}

	static void ApplyBurn(auto& plant, int damage)
	{
		if (plant.mArmorHealth > 0)
			damage -= plant.ApplyDamageToLayer(std::min(damage, plant.mArmorHealth), nullptr);
		if (damage > 0 && !plant.mDead)
			plant.ApplyDamageToLayer(damage, nullptr);
		if (!plant.mDead && plant.mPlantHealth <= 0)
			plant.Die();
	}
};
