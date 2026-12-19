#pragma once

#include "AcidRain.h"
#include "ActiveGameConfig.h"
#include <cmath>

namespace UmbrellaWear
{
inline bool Available(auto& board, auto* plant)
{
	return plant && plant->mSeedType == SEED_UMBRELLA && !plant->mDead && plant->mPlantHealth > 0 &&
		!plant->NotOnGround() && !board.IsSnowPlantFrozen(plant);
}

inline void Apply(auto* plant, int damage)
{
	if (!plant || plant->mDead || plant->mPlantHealth <= 0 || damage <= 0)
		return;
	const int loss = std::min(plant->mPlantHealth, damage);
	plant->RecordDamageTakenStat(loss);
	plant->mPlantHealth -= loss;
	plant->mEatenFlashCountdown = std::max(plant->mEatenFlashCountdown, 5);
	if (plant->mPlantHealth == 0)
		plant->Die();
}

inline int RainRate()
{
	return static_cast<int>(std::lround(10000 * ActiveGameConfig::Number(
		"plant_mechanics.umbrella_leaf.acid_rain_damage_per_sec", 2.0, 0, 100000)));
}

inline void RainTick(auto& board, auto* plant, int rate)
{
	if (!rate || board.mPaused || !board.IsAcidRainFalling() || !Available(board, plant))
		return;
	const auto id = static_cast<PlantID>(board.mPlants.DataArrayGetID(plant));
	auto& carry = board.mPlantElements[id].umbrellaRainCarry;
	constexpr int unit = 10000 * AcidRain::TicksPerSecond;
	const int total = carry + rate;
	carry = total % unit;
	Apply(plant, total / unit);
}

// Only the terminal reflection frame consumes the projectile.
inline void FinishReflection(auto& projectile, auto* plant)
{
	if (projectile.mDead)
		return;
	const bool basketball = projectile.mProjectileType == PROJECTILE_BASKETBALL;
	projectile.Die();
	if (basketball)
		Apply(plant, ActiveGameConfig::Int("plant_mechanics.umbrella_leaf.basketball_damage", 5, 0, 100000));
}

inline bool BeginBungee(auto& zombie, auto* plant)
{
	if (!plant || zombie.mHitUmbrella || zombie.IsVaseDropTarget())
		return false;
	zombie.mHitUmbrella = true;
	plant->DoSpecial();
	Apply(plant, ActiveGameConfig::Int("plant_mechanics.umbrella_leaf.bungee_damage", 20, 0, 100000));
	return true;
}

inline bool Bounce(auto* plant, auto& zombie, auto source)
{
	if (!plant || !zombie.TryBounceThrownZombie(source))
		return false;
	plant->DoSpecial();
	// StartThrownZombie resets mHasBeenBounced on a new throw. Charge once per lifetime.
	if (!zombie.mHitUmbrella)
	{
		zombie.mHitUmbrella = true;
		Apply(plant, ActiveGameConfig::Int("plant_mechanics.umbrella_leaf.gargantuar_throw_damage", 20, 0, 100000));
	}
	return true;
}

inline bool InterceptTorch(auto& board, auto* plant)
{
	if (!Available(board, plant))
		return false;
	plant->DoSpecial();
	Apply(plant, ActiveGameConfig::Int("plant_mechanics.umbrella_leaf.torch_damage", 10, 0, 100000));
	if (!plant->mDead && plant->mPlantHealth > 0)
		board.ResolvePlantFireHit(plant, 0, ZombieElementComponent::FullGauge, true);
	return true;
}
}
