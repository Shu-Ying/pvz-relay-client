#pragma once

#include "ConstEnums.h"
#include <cstddef>
#include <cstdint>

class Board;
class Zombie;

namespace PuppeteerSideTable
{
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
	int puppetHP = 2700;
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
