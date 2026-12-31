#pragma once

#include "../../ConstEnums.h"
#include "LawnEnvironment.h"
#include <cstddef>
#include <cstdint>
#include <span>

class Board;
class LawnApp;
class Zombie;

namespace Sexy
{
class Color;
class Graphics;
}

namespace ZombieCcImmunitySideTable
{
struct State
{
	static constexpr int32_t TriggerBurstMaxTicks = 28;

	const Zombie* zombiePtr = nullptr;
	ZombieType zombieType = ZOMBIE_INVALID;
	int32_t lastSeenAge = -1;
	double accumSec = 0.0;
	double quietSec = 0.0;
	int32_t immuneTicks = 0;
	int32_t immuneDurationTicks = 0;
	int32_t popupCooldownTicks = 0;
	int32_t triggerBurstTicks = 0;
	int32_t scaledPlantStunTicks = 0;
};

struct VisualState
{
	float immuneTicks = 0.0f;
	float immuneDurationTicks = 0.0f;
	float triggerBurstTicks = 0.0f;
	float warningRatio = 0.0f;
	bool activeImmune = false;
	bool warning = false;
};

struct PopupVisual
{
	float x = 0.0f;
	float y = 0.0f;
	float ageTicks = 0.0f;
	float maxTicks = 70.0f;
	bool isTrigger = false;
};

struct Popup
{
	float x = 0.0f;
	float y = 0.0f;
	float bodyX = 0.0f;
	float bodyY = 0.0f;
	int32_t row = -1;
	uint32_t zombieId = 0;
	int32_t ageTicks = 0;
	int32_t maxTicks = 70;
	bool isTrigger = false; // true = "霸体" (amber gold), false = "免疫" (light gray-white)
};

bool IsSystemEnabled(const Board* board);
bool IsExempt(const Zombie& z);

// Advances per-zombie hard-CC accumulation, decay, immunity countdown, and instant break-free.
void TickZombie(Zombie& z);

// Called by hard-CC application paths. Returns true if CC immunity blocked the hard CC.
bool TryBlockHardCc(Zombie& z);

// Records whether an applied mPlantStunTimer duration was scaled by HeavyTenacity.
void OnPlantStunApplied(Zombie& z, int32_t appliedTicks, bool scaledByHeavyTenacity);

bool IsImmune(const Zombie& z);

// Advances per-board floating popup animations (once per Board::UpdateGame tick).
void TickBoardPopups(const Board& board);

void Erase(const Board* board, ZombieID id);
void Erase(const Zombie& z);
void ClearBoard(const Board* board);

const State* TryGet(const Zombie& z);
size_t BoardEntryCount(const Board* board);
size_t BoardPopupCount(const Board* board);
size_t TotalEntryCount();

bool HasBoardVisuals(const Board* board);
bool IsPopupOccluded(const Popup& pop, Board& board, int darkAlpha,
	std::span<const LawnEnvironment::LightSource> lights);
Sexy::Color ComputeImmuneBodyGlow(uint32_t boardTick, int fadeAlpha = 255) noexcept;
void DrawOverlayVisual(Sexy::Graphics* g, const VisualState& state,
	int shieldCenterX, int shieldCenterY,
	float burstCenterX, float burstCenterY,
	uint32_t boardTick, bool reducedEffects);
void DrawPopupVisual(Sexy::Graphics* g, LawnApp& app, const PopupVisual& pop);
void DrawZombieOverlay(Sexy::Graphics* g, const Zombie& z,
	int shieldCenterX, int shieldCenterY,
	float burstCenterX, float burstCenterY,
	uint32_t boardTick, bool reducedEffects);
void DrawBoardPopups(Sexy::Graphics* g, Board& board, int darkAlpha = -1,
	std::span<const LawnEnvironment::LightSource> lights = {});
void ReleaseSharedResources();
} // namespace ZombieCcImmunitySideTable
