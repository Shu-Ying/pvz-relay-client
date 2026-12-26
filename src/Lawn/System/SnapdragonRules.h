#pragma once

#include "../../ConstEnums.h"
#include "../../GameConstants.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

namespace SnapdragonRules
{
inline constexpr int IdleFrames = 40;
inline constexpr int AttackFrames = 41;
inline constexpr float AttackHitProgress = 0.45f; // Frames 18..20 of 41-frame attack

struct HorizontalBounds
{
	int xMin = 0;
	int xMax = 0;
};

// Covers from the plant's own front half (preventing point-blank biting misses)
// forward through `colsForward` tiles. Strictly never hits behind the plant.
inline constexpr HorizontalBounds HorizontalSpan(int plantX, int colsForward) noexcept
{
	const int cols = colsForward < 1 ? 1 : colsForward;
	return {plantX + LAWN_TILE_WIDTH / 2, plantX + LAWN_TILE_WIDTH * (1 + cols)};
}

inline constexpr bool RectOverlapsForwardRange(
	int plantX, int plantRow, int colsForward, int rowsHalf,
	int targetRow, int targetX, int targetWidth,
	bool isBoss = false, int targetY = 0, int targetHeight = 0,
	int bandTopY = 0, int bandBottomY = 0) noexcept
{
	const auto [xMin, xMax] = HorizontalSpan(plantX, colsForward);
	if (targetX >= xMax || targetX + targetWidth <= xMin)
		return false;
	if (isBoss)
		return targetY < bandBottomY && targetY + targetHeight > bandTopY;
	const int rowDiff = targetRow >= plantRow ? (targetRow - plantRow) : (plantRow - targetRow);
	return rowDiff <= rowsHalf;
}

inline constexpr bool IsHitKeyframeCrossed(float prevPhase, float curPhase) noexcept
{
	return prevPhase < AttackHitProgress && curPhase >= AttackHitProgress;
}

// 2-star +15% damage applies ONLY to zombies already in an active Burning,
// Poisoned, or Shocked state before this breath lands (never partial gauges or vases).
inline constexpr bool HasActiveElementalState(
	bool isVase, bool isBurning, bool isPoisoned,
	int shockedVulnTimer, int shockedParalyzeTimer) noexcept
{
	return !isVase && (isBurning || isPoisoned || shockedVulnTimer > 0 || shockedParalyzeTimer > 0);
}

inline constexpr bool IsBurstReady(bool hasStar3, int burstHitCounter, int hitsPerBurst) noexcept
{
	return hasStar3 && hitsPerBurst > 0 && burstHitCounter >= hitsPerBurst;
}

// 3-star ready state expands to 3x3 ONLY for living zombies.
// Pure ground-armor clears fall back to 3x2 normal breath and preserve ready state.
inline constexpr bool ResolveShotType(bool burstReady, bool hasLivingZombieInBurstRange) noexcept
{
	return burstReady && hasLivingZombieInBurstRange;
}

inline constexpr void UpdateBurstCounterAfterHit(
	uint8_t& counter, bool hasStar3, int hitsPerBurst,
	bool firedBurst, bool hitValidLivingZombie) noexcept
{
	if (firedBurst)
	{
		counter = 0;
		return;
	}
	if (hasStar3 && hitsPerBurst > 0 && hitValidLivingZombie)
	{
		const int next = static_cast<int>(counter) + 1;
		counter = static_cast<uint8_t>(next > hitsPerBurst ? hitsPerBurst : next);
	}
}

struct BurnBuildup
{
	int basePercent = 0;
	double ratio = 1.0;
};

inline constexpr BurnBuildup ComputeBurnBuildup(
	int basePercent, int star2FlatBonus, bool firedBurst, double burstMultiplier) noexcept
{
	return {basePercent + star2FlatBonus, firedBurst ? burstMultiplier : 1.0};
}

// Fire piercing breath: bypasses front shields, subject to Deflective Armor & Global DR,
// independent per-zombie crit, strictly NO DAMAGE_EXPLOSION.
inline constexpr unsigned int ZombieHitFlags() noexcept
{
	return (1U << DamageFlags::DAMAGE_PLANT_ATTACK) |
		(1U << DamageFlags::DAMAGE_BYPASSES_SHIELD) |
		(1U << DamageFlags::DAMAGE_AREA_OR_PIERCING) |
		(1U << DamageFlags::DAMAGE_CAN_PLANT_CRIT);
}

// Ground armor: zero crit hooks, zero explosion flag, bypasses shield, hits all stacked pieces.
inline constexpr unsigned int GroundArmorHitFlags() noexcept
{
	return (1U << DamageFlags::DAMAGE_PLANT_ATTACK) |
		(1U << DamageFlags::DAMAGE_BYPASSES_SHIELD) |
		(1U << DamageFlags::DAMAGE_AREA_OR_PIERCING);
}
}
