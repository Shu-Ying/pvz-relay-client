#pragma once

#include <cstdint>

class Board;
class GridItem;

namespace EgyptGravestoneSystem
{
struct TierConfig
{
	int initialCount = 5;
	int initialCountMax = 5;
	int waveChancePercent = 50;
	int waveCount = 1;
	int waveCountMax = 1;
	int flagCount = 2;
	int flagCountMax = 2;
	int maxActive = 9;
	int hp = 350;
	int initialRowCap = 2;
};

TierConfig ResolveTier(bool isScore, int raceDifficulty, int stageIndex1Based, float stageProgress);
int ApplyHighOccupancyScale(int value, bool highOccupancy, double scale);

bool IsActiveOnBoard(const Board& board);
bool OccupiesCell(Board& board, int col, int row);
bool CanSpawnAt(const Board& board, int col, int row);
int CountAlive(const Board& board);

uint64_t BoardSeed(const Board& board);
uint64_t NextRandom(uint64_t& seed);
void Reset(const Board& board);
void SpawnInitial(Board& board);
void OnWaveSpawned(Board& board, int waveIndex0Based, bool isFlagWave);
void OnScoreEndlessBatch(Board& board, uint32_t batchSeq);
GridItem* SpawnTombRaiserGravestone(Board& board, int col, int row, int hp);
} // namespace EgyptGravestoneSystem
