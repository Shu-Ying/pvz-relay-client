#pragma once
#include "ConstEnums.h"
#include <tuple>

namespace Reed
{
constexpr bool InWindow(int row, int x, int targetRow, int left, int width, int back, int front)
{
	return targetRow >= row - 1 && targetRow <= row + 1 && left <= x + front && left + width >= x - back;
}

constexpr auto Rank(bool primary, bool conductive, float distanceSquared, int left, unsigned id)
{
	return std::tuple{!primary && !conductive, distanceSquared, left, id};
}

// LandDroppedVase hides its zombie proxy and draws the grid item instead.
constexpr bool VisibleTarget(bool vase, bool visible, bool head)
{
	return vase || (visible && head);
}
constexpr bool InRadius(float squared, int radius) { return squared <= radius * radius; }
constexpr int HitLimit(int extra, int bonus) { return 1 + extra + bonus; }
constexpr bool CanHitAir(bool primary, bool flying) { return primary || !flying; }
constexpr bool Release(float previous, float current)
{
	return previous < .5f && current >= .5f;
}
constexpr int Scale(int base, bool thunder, int percent)
{
	return thunder ? (base * percent + 50) / 100 : base;
}
constexpr bool Burst(bool thunder, bool vase, int shockTimer) { return thunder && !vase && shockTimer > 0; }
constexpr bool Advance(int& counter, int every)
{
	if (!every) return false;
	if (++counter < every) return false;
	counter = 0;
	return true;
}
constexpr int Bonus(bool shocked, bool metal, int percent) { return shocked || metal ? percent : 0; }
constexpr unsigned Flags(bool blast)
{
	return (1u << DAMAGE_PLANT_ATTACK) | (1u << DAMAGE_BYPASSES_SHIELD) | (1u << DAMAGE_ELECTRIC_ARC) |
		(blast ? (1u << DAMAGE_AREA_OR_PIERCING) : (1u << DAMAGE_CAN_PLANT_CRIT));
}
constexpr int Buildup(bool vase, bool blast, int percent) { return vase || blast ? 0 : percent; }
}
