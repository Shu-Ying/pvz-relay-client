#pragma once

#include "../../ConstEnums.h"

#include <cstddef>
#include <cstdint>
#include <string>

class Board;
class Zombie;

namespace TombRaiserSideTable
{
struct Config
{
	float speedMultiplier = 0.88f;
	int triggerIntervalTiles = 2;
	int targetRowSpan = 1;
	int minTargetCol = 1;
	int maxActiveTombsPerRow = 4;
	int maxActiveTombsOnBoard = 18;
	int tombHealth = 350;
	float throwAnimFps = 45.0f;
	int boneFlightTicks = 65;
	bool umbrellaCanBlockBone = true;
	bool nearestTargetMode = false;
};

struct TargetCell
{
	int row = -1;
	int col = -1;
	bool Valid() const noexcept { return row >= 0 && col >= 0; }
};

struct State
{
	const Zombie* zombiePtr = nullptr;
	ZombieType zombieType = ZombieType::ZOMBIE_INVALID;
	int lastSeenAge = -1;
	int furthestCol = -1;
	int throwsUsed = 0;
	bool casting = false;
	bool boneReleased = false;
	int castTicks = 0;
	float castProgress = 0.0f;
	int castRow = -1;
	int castTriggerCol = -1;
	int pendingTargetRow = -1;
	int pendingTargetCol = -1;
	uint32_t castSeq = 0;

	void CancelCast()
	{
		casting = false;
		boneReleased = false;
		castTicks = 0;
		castProgress = 0.0f;
		castRow = -1;
		castTriggerCol = -1;
		pendingTargetRow = -1;
		pendingTargetCol = -1;
	}
};

Config ReadConfig();
float Speed();
int TotalCastTicks(const Config& cfg);
int ReleaseTick(const Config& cfg);
ReanimationType Body(bool available);
ReanimationType BoneProj(bool available);

bool CanSpawnTombAt(const Board& board, int col, int row, int minTargetCol);
int CountActiveDestructibleTombsInRow(const Board& board, int row);
int CountActiveDestructibleTombsOnBoard(const Board& board);
TargetCell SelectTargetCell(const Board& board, int casterRow, int currentCol, uint32_t zombieId, uint32_t castSeq, const Config& cfg);
bool ResolveBoneImpact(Board& board, int col, int row);

State* TryGet(const Zombie& zombie);
State& GetOrCreate(const Zombie& zombie);
bool IsCasting(const Zombie& zombie);
void CancelCast(const Zombie& zombie);

int EncodeSubtypeState(const Zombie& zombie);
void DecodeSubtypeState(const Zombie& zombie, int subtypeState);

void Erase(const Board* board, ZombieID id);
void Erase(const Zombie& zombie);
void ClearBoard(const Board* board);
size_t BoardEntryCount(const Board* board);
size_t TotalEntryCount();
} // namespace TombRaiserSideTable
