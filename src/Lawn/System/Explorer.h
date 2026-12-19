#pragma once

#include "../../ConstEnums.h"
#include "ActiveGameConfig.h"

struct ExplorerState
{
	bool lit = true;
	int throwsUsed = 0;
	int burnCooldown = 0;
	int throwCooldown = 0;
	int stopTicks = 0;
	float distance = 0;

	int Encode() const { return (throwsUsed << 1) | !lit; }

	void Decode(int value)
	{
		*this = {};
		lit = !(value & 1);
		throwsUsed = (value >> 1) & 3;
	}

	static ReanimationType Body(bool available) { return available ? REANIM_EXPLORER : REANIM_ZOMBIE; }

	static float Speed()
	{
		return static_cast<float>(ActiveGameConfig::Number("zombie_mechanics.explorer.speed_multiplier", 1.35, 0.01, 10));
	}

	bool Extinguish()
	{
		if (!lit) return false;
		lit = false;
		stopTicks = 0;
		return true;
	}

	// Called only on active, unrestrained gameplay ticks.
	void Tick()
	{
		if (burnCooldown > 0) --burnCooldown;
		if (stopTicks > 0) --stopTicks;
		else if (throwCooldown > 0) --throwCooldown;
	}

	bool CanThrow(bool charmed, bool hasHead, int tileWidth) const
	{
		return lit && !charmed && hasHead && !stopTicks && !throwCooldown &&
			throwsUsed < ActiveGameConfig::Int("zombie_mechanics.explorer.throw_max_count", 3, 0, 3) &&
			distance >= tileWidth * ActiveGameConfig::Number("zombie_mechanics.explorer.throw_min_distance_tiles", 1.5, 0, 100);
	}

	void Thrown()
	{
		++throwsUsed;
		stopTicks = ActiveGameConfig::Int("zombie_mechanics.explorer.throw_stop_ticks", 35, 0, 6000);
		throwCooldown = ActiveGameConfig::Int("zombie_mechanics.explorer.throw_interval_ticks", 600, 0, 60000);
	}

	int BiteFirePercent(bool charmed) const
	{
		return lit && charmed ? ActiveGameConfig::Int("zombie_mechanics.explorer.charmed_bite_fire_gauge_percent", 20, 0, 100) : 0;
	}

	static bool ProtectedSeed(SeedType seed, bool asleep)
	{
		switch (seed)
		{
		case SEED_SPIKEWEED: case SEED_SPIKEROCK: case SEED_TANGLEKELP:
			return true;
		case SEED_JALAPENO: case SEED_CHERRYBOMB: case SEED_DOOMSHROOM:
		case SEED_ICESHROOM: case SEED_HYPNOSHROOM:
			return !asleep;
		default:
			return false;
		}
	}

	static auto Top(const auto& cell)
	{
		for (auto* plant : {cell.mPumpkinPlant, cell.mNormalPlant, cell.mUnderPlant})
			if (plant && !plant->mDead && plant->mPlantHealth > 0)
				return plant;
		return decltype(cell.mNormalPlant){};
	}

	// Use the same layer callbacks as Plant::TakeDamage, without allowing
	// damage reduction or a broken armor layer to save a lethal contact.
	bool Burn(auto& target, auto& attacker)
	{
		if (!lit || attacker.mMindControlled || burnCooldown || target.mDead || target.mPlantHealth <= 0)
			return false;
		burnCooldown = ActiveGameConfig::Int("zombie_mechanics.explorer.burn_plant_cooldown_ticks", 30, 0, 6000);
		if (target.mArmorHealth > 0)
			target.ApplyDamageToLayer(target.mArmorHealth, &attacker);
		if (!target.mDead && target.mPlantHealth > 0)
			target.ApplyDamageToLayer(target.mPlantHealth, &attacker);
		if (!target.mDead && target.mPlantHealth <= 0)
			target.StartBurnToAsh();
		return true;
	}

	static void ResolveImpact(auto& board, int col, int row, int damage, int gaugeBp)
	{
		if (auto* umbrella = board.FindUmbrellaPlant(col, row); umbrella && board.HandleUmbrellaTorchIntercept(umbrella))
			return;
		if (auto* plant = board.ExplorerTarget(col, row))
			board.ResolvePlantFireHit(plant, damage, gaugeBp, false);
	}
};
