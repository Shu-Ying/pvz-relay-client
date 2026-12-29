#pragma once

#include "../../ConstEnums.h"
#include <cstddef>
#include <cstdint>

class Board;
class Zombie;

namespace Sexy
{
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

struct Popup
{
	float x = 0.0f;
	float y = 0.0f;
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
void DrawZombieOverlay(Sexy::Graphics* g, const Zombie& z,
	int shieldCenterX, int shieldCenterY,
	float burstCenterX, float burstCenterY,
	uint32_t boardTick, bool reducedEffects);
void DrawBoardPopups(Sexy::Graphics* g, const Board& board);
void ReleaseSharedResources();
} // namespace ZombieCcImmunitySideTable
