#pragma once

#include "../../ConstEnums.h"
#include <cstdint>
#include <vector>

class Board;

namespace PlantStatusView
{
enum class Kind : uint8_t
{
	Caffeine, Wind, Plantern, Pumpkin, Lily, WaterSupply, FlowerPot, Armor, CrushCharge,
	Imitater, Sunflower, Repeater, TapDance, Star, Perk, SlotMachine, Count,
};
enum class Layer : uint8_t { Main, Pumpkin, Support };

struct Effect
{
	Kind kind;
	uint16_t value = 0;
	uint16_t extra = 0;
	uint16_t ticks = 0;
};

struct PlantEntry
{
	uint32_t id;
	SeedType seed;
	uint8_t column;
	uint8_t row;
	Layer layer;
	int16_t x;
	int16_t y;
	uint16_t criticalRateBasisPoints;
	int32_t health = 0;
	int32_t maxHealth = 0;
	int16_t healthBonusPercent = 0;
	int16_t damageBonusPercent = 0;
	int16_t speedBonusPercent = 0;
	uint16_t projectileSpeedPercent = 0;
	int16_t elementBuildupPercent = 0;
	uint8_t statFlags = 0;
	std::vector<Effect> effects;
};

inline constexpr uint8_t StatFlagAttacks = 1 << 0;
inline constexpr uint8_t StatFlagProduces = 1 << 1;
inline constexpr uint8_t StatFlagFinalExecution = 1 << 2;

inline constexpr unsigned MaxCriticalRateBasisPoints = 10000;
inline constexpr unsigned MaxPlants = 9 * 6 * 3;
inline constexpr unsigned MaxEffects = 48;
std::vector<PlantEntry> Capture(Board& board);
}
