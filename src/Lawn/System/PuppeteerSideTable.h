#pragma once

#include "ConstEnums.h"
#include <cstddef>
#include <cstdint>

class Board;
class Zombie;

namespace PuppeteerSideTable
{
inline constexpr bool IsUnit(ZombieType kind)
{
	return kind == ZOMBIE_PUPPETEER || kind == ZOMBIE_PUPPET;
}

// Values only. IDs, plant pulls and pointers belong to the old board.
struct PuppetRound
{
	int tick = 0, travelTicks = 0, row = 0;
	float x = 0, y = 0, startX = 0, startY = 0, endX = 0, endY = 0;
	int age = 0;
	bool active = false;
};

inline constexpr int ArrivalTicks = 150 + 50;

struct Progress
{
	int visitTicks = 0, exposedTicks = 0, tick = 0, skill = 0, spawnFailures = 0;
	bool arrived = false, departing = false;
	PuppetRound round;
};

struct State
{
	uint64_t generation = 0;
	bool network = false;
	bool departing = false;
	bool departureReady = false;
	bool puppetSpawnPending = false;
	int boss = 0;
	int tick = 0;
	int skill = 0;
	int puppetHP = 0;
	int spawnFailures = 0;
	PuppetRound resume;
	int window = 0;
	int lastCell = -1;
	float startX = 0.0f;
	float startY = 0.0f;
	float endX = 0.0f;
	float endY = 0.0f;
	int pullCount = 0;
	unsigned int pullMembers[3][3] = {};
	int pullOriginalX[3][3] = {};
	int pullOriginalY[3][3] = {};
	bool pullMoving[3] = {};
	int travelTicks = 0;
	unsigned int pullIDs[3] = {};
	int pullFrom[3] = {};
	int pullTo[3] = {};
	ZombieID parent = ZOMBIEID_NULL;
};

State* TryGet(const Board* board, ZombieID id);
State* TryGet(const Zombie& zombie);
State& GetOrCreate(const Board* board, ZombieID id);
State& GetOrCreate(const Zombie& zombie);
void Erase(const Board* board, ZombieID id);
void Erase(const Zombie& zombie);
void ClearBoard(const Board* board);
size_t BoardEntryCount(const Board* board);
size_t TotalEntryCount();
}
