#include "EgyptGravestoneSystem.h"

#include "ActiveGameConfig.h"
#include "Lawn/Board.h"
#include "Lawn/GridItem.h"
#include "LawnApp.h"
#include "MapThemeManager.h"
#include "PvzpLib/Definition.h"
#include "RelayClient.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <unordered_map>
#include <vector>

namespace
{
struct BoardEgyptState
{
	uint64_t baseSeed = 0;
	uint32_t spawnNonce = 0;
	bool initialSpawned = false;
	int lastWaveHandled = -1;
	uint32_t lastEndlessBatchHandled = 0;
};

std::unordered_map<const Board*, BoardEgyptState> gBoardStates;

uint64_t SplitMix64(uint64_t& state)
{
	uint64_t z = (state += 0x9E3779B97F4A7C15ULL);
	z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
	z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
	return z ^ (z >> 31);
}

int RollInclusive(uint64_t& rng, int low, int high)
{
	if (high <= low)
		return low;
	const uint64_t span = static_cast<uint64_t>(high - low + 1);
	return low + static_cast<int>(SplitMix64(rng) % span);
}

EgyptGravestoneSystem::TierConfig ReadTierFromConfig(
	const std::string& prefix, const EgyptGravestoneSystem::TierConfig& fallback)
{
	EgyptGravestoneSystem::TierConfig out = fallback;
	out.initialCount = ActiveGameConfig::Int(prefix + ".initialCount", fallback.initialCount, 0, 45);
	out.initialCountMax = ActiveGameConfig::Int(prefix + ".initialCountMax",
		std::max(out.initialCount, fallback.initialCountMax), out.initialCount, 45);
	out.waveChancePercent = ActiveGameConfig::Int(prefix + ".waveChancePercent", fallback.waveChancePercent, 0, 100);
	out.waveCount = ActiveGameConfig::Int(prefix + ".waveCount", fallback.waveCount, 0, 45);
	out.waveCountMax = ActiveGameConfig::Int(prefix + ".waveCountMax",
		std::max(out.waveCount, fallback.waveCountMax), out.waveCount, 45);
	out.flagCount = ActiveGameConfig::Int(prefix + ".flagCount", fallback.flagCount, 0, 45);
	out.flagCountMax = ActiveGameConfig::Int(prefix + ".flagCountMax",
		std::max(out.flagCount, fallback.flagCountMax), out.flagCount, 45);
	out.maxActive = ActiveGameConfig::Int(prefix + ".maxActive", fallback.maxActive, 0, 45);
	out.hp = ActiveGameConfig::Int(prefix + ".hp", fallback.hp, 1, 100000);
	out.initialRowCap = ActiveGameConfig::Int(prefix + ".initialRowCap", fallback.initialRowCap, 1, 9);
	return out;
}

uint64_t ComputeBoardBaseSeed(const Board& board)
{
	if (board.mApp && board.mApp->mAugmentTestActive)
	{
		const auto* room = board.ActiveRelayRoom();
		const uint64_t stageIdx = room ? static_cast<uint64_t>(std::max(0, room->stage.index)) : 1ULL;
		return static_cast<uint64_t>(static_cast<uint32_t>(const_cast<Board&>(board).GetLevelRandSeed())) ^
			(stageIdx * 0x9E3779B97F4A7C15ULL) ^ 0xAE67E671ULL;
	}
	if (const auto* room = board.ActiveRelayRoom())
	{
		if (room->gameMode == RelayClient::GameMode::Score && room->stage.index >= 4 && room->endlessSeed != 0)
			return room->endlessSeed ^ 0xAE67E674ULL;
		const uint64_t matchHash = room->match;
		const uint64_t salt = (static_cast<uint64_t>(std::max(0, room->stage.index)) << 8) |
			static_cast<uint64_t>(std::max(0, room->self));
		uint64_t s = matchHash ^ (salt * 0xBF58476D1CE4E5B9ULL) ^ 0xAE67E670ULL;
		return SplitMix64(s);
	}
	return 0xAE67E679ULL;
}

EgyptGravestoneSystem::TierConfig ResolveBoardTier(const Board& board)
{
	const auto* room = board.ActiveRelayRoom();
	if (!room)
		return EgyptGravestoneSystem::ResolveTier(false, 1, 1, 0.0f);
	const bool isScore = room->gameMode == RelayClient::GameMode::Score;
	return EgyptGravestoneSystem::ResolveTier(isScore, room->difficulty, room->stage.index, room->stage.progress);
}

bool HasHighOccupancyMutator(const Board& board)
{
	return board.HasVaseDropMutator() || board.HasBlindBoxMutator();
}

GridItem* AllocateEgyptGravestone(Board& board, int col, int row, int hp, int initialCounter, bool emitParticlesNow)
{
	GridItem* aGrave = board.mGridItems.TryAlloc();
	if (!aGrave)
		return nullptr;
	aGrave->mGridItemType = GridItemType::GRIDITEM_GRAVESTONE;
	aGrave->mGridItemState = GridItemState::GRIDITEM_STATE_NORMAL;
	aGrave->mGridX = col;
	aGrave->mGridY = row;
	aGrave->mPosX = static_cast<float>(board.GridToPixelX(col, row));
	aGrave->mPosY = static_cast<float>(board.GridToPixelY(col, row));
	aGrave->mGridItemCounter = initialCounter;
	aGrave->mRenderOrder = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_GRAVE_STONE, row, 3);
	aGrave->mGraveStone = {};
	aGrave->mGraveStone.mHp = hp;
	aGrave->mGraveStone.mMaxHp = hp;
	aGrave->mGraveStone.mVariant = GRAVE_VARIANT_ANCIENT_EGYPT;
	aGrave->mGraveStone.mFlags = static_cast<uint8_t>(GRAVE_FLAG_DESTRUCTIBLE | GRAVE_FLAG_NO_ENDWAVE_SPAWN);
	aGrave->mGraveStone.mHitFlashTicks = 0;
	aGrave->mGraveStone.mStyleIndex = 0;
	if (emitParticlesNow && board.mApp && gParticleDefArray)
		aGrave->AddGraveStoneParticles();
	return aGrave;
}

bool PickWeightedCandidate(
	const std::vector<std::pair<int, int>>& candidates, int minCol, uint64_t& rng, std::pair<int, int>& outCell)
{
	if (candidates.empty())
		return false;
	uint64_t totalWeight = 0;
	for (const auto& [col, row] : candidates)
	{
		(void)row;
		totalWeight += (col > minCol) ? 3ULL : 1ULL;
	}
	if (totalWeight == 0)
		return false;
	uint64_t pick = SplitMix64(rng) % totalWeight;
	for (const auto& cell : candidates)
	{
		const uint64_t w = (cell.first > minCol) ? 3ULL : 1ULL;
		if (pick < w)
		{
			outCell = cell;
			return true;
		}
		pick -= w;
	}
	outCell = candidates.back();
	return true;
}
} // namespace

EgyptGravestoneSystem::TierConfig EgyptGravestoneSystem::ResolveTier(
	bool isScore, int raceDifficulty, int stageIndex1Based, float stageProgress)
{
	if (isScore)
	{
		const int idx = std::clamp(stageIndex1Based, 1, 4);
		switch (idx)
		{
		case 1:
			return ReadTierFromConfig("map_mechanics.ancient_egypt.gravestones.score.p1",
				{5, 5, 50, 1, 1, 2, 2, 9, 350, 2});
		case 2:
			return ReadTierFromConfig("map_mechanics.ancient_egypt.gravestones.score.p2",
				{7, 7, 100, 1, 1, 2, 2, 11, 450, 3});
		case 3:
			return ReadTierFromConfig("map_mechanics.ancient_egypt.gravestones.score.p3",
				{9, 9, 100, 1, 2, 3, 3, 13, 550, 3});
		default:
			return ReadTierFromConfig("map_mechanics.ancient_egypt.gravestones.score.p4",
				{11, 11, 100, 2, 2, 3, 3, 15, 650, 3});
		}
	}

	const int diff = std::clamp(raceDifficulty, 0, 3);
	const bool isEarly = stageProgress < 0.5f || stageIndex1Based <= 1;
	switch (diff)
	{
	case 0:
		return ReadTierFromConfig("map_mechanics.ancient_egypt.gravestones.race.fast",
			{5, 5, 50, 1, 1, 2, 2, 9, 350, 2});
	case 1:
		return ReadTierFromConfig("map_mechanics.ancient_egypt.gravestones.race.normal",
			{6, 7, 100, 1, 1, 2, 2, 11, 450, 3});
	case 2:
		return isEarly
			? ReadTierFromConfig("map_mechanics.ancient_egypt.gravestones.race.hardEarly",
				{7, 7, 100, 1, 2, 3, 3, 12, 550, 3})
			: ReadTierFromConfig("map_mechanics.ancient_egypt.gravestones.race.hardLate",
				{10, 10, 100, 1, 2, 3, 3, 14, 550, 3});
	default:
		return isEarly
			? ReadTierFromConfig("map_mechanics.ancient_egypt.gravestones.race.extremeEarly",
				{9, 9, 100, 2, 2, 3, 4, 14, 650, 3})
			: ReadTierFromConfig("map_mechanics.ancient_egypt.gravestones.race.extremeLate",
				{12, 12, 100, 2, 2, 3, 4, 16, 650, 3});
	}
}

int EgyptGravestoneSystem::ApplyHighOccupancyScale(int value, bool highOccupancy, double scale)
{
	if (!highOccupancy || value <= 0)
		return std::max(0, value);
	const double clamped = std::clamp(scale, 0.1, 1.0);
	return std::max(0, static_cast<int>(std::floor(static_cast<double>(value) * clamped)));
}

uint64_t EgyptGravestoneSystem::BoardSeed(const Board& board) { return ComputeBoardBaseSeed(board); }
uint64_t EgyptGravestoneSystem::NextRandom(uint64_t& seed) { return SplitMix64(seed); }

bool EgyptGravestoneSystem::IsActiveOnBoard(const Board& board)
{
	if (!board.mApp)
		return false;
	const bool allowCustom = board.mApp->IsRelayRoomMatch() || board.mApp->mAugmentTestActive;
	if (!allowCustom)
		return false;
	if (board.IsRelayZombossStage() || board.HasFullPool() || board.HasColumnMutator() || board.HasWaterwayTracks())
		return false;
	if (board.mBackground != BackgroundType::BACKGROUND_1_DAY)
		return false;
	if (const auto* room = board.ActiveRelayRoom(); room && room->hasStage)
	{
		return MapThemeManager::FromUint8(room->stage.mapTheme) == MapTheme::AncientEgypt &&
			!board.HasLightningNight();
	}
	return MapThemeManager::EffectiveTheme(board.mBackground, allowCustom) == MapTheme::AncientEgypt;
}

bool EgyptGravestoneSystem::OccupiesCell(Board& board, int col, int row)
{
	const auto* grave = board.GetGraveStoneAt(col, row);
	// A rising stone already owns its cell, even before it can take damage.
	return grave && grave->IsDestructibleGraveStone() && grave->mGraveStone.mVariant == GRAVE_VARIANT_ANCIENT_EGYPT;
}

bool EgyptGravestoneSystem::CanSpawnAt(const Board& board, int col, int row)
{
	const int minCol = std::max(4, ActiveGameConfig::AncientEgyptGravestoneMinCol());
	const int maxCol = std::clamp(ActiveGameConfig::AncientEgyptGravestoneMaxCol(), minCol, MAX_GRID_SIZE_X - 1);
	const int maxRows = const_cast<Board&>(board).StageHas6Rows() ? 6 : 5;
	if (col < minCol || col > maxCol || row < 0 || row >= maxRows)
		return false;
	if (const_cast<Board&>(board).IsIceAt(col, row))
		return false;
	const GridSquareType sq = board.mGridSquareType[col][row];
	if (sq != GridSquareType::GRIDSQUARE_GRASS && sq != GridSquareType::GRIDSQUARE_HIGH_GROUND)
		return false;
	PlantsOnLawn plants{};
	const_cast<Board&>(board).GetPlantsOnLawn(col, row, &plants);
	if (plants.mUnderPlant || plants.mNormalPlant || plants.mPumpkinPlant || plants.mFlyingPlant)
		return false;
	for (GridItem* item : board.mGridItems)
	{
		if (!item || item->mDead || item->mGridX != col || item->mGridY != row)
			continue;
		switch (item->mGridItemType)
		{
		case GridItemType::GRIDITEM_GRAVESTONE:
		case GridItemType::GRIDITEM_GROUND_ARMOR:
		case GridItemType::GRIDITEM_VASE_DROP:
		case GridItemType::GRIDITEM_SCARY_POT:
		case GridItemType::GRIDITEM_CRATER:
		case GridItemType::GRIDITEM_PORTAL_CIRCLE:
		case GridItemType::GRIDITEM_PORTAL_SQUARE:
		case GridItemType::GRIDITEM_LADDER:
		case GridItemType::GRIDITEM_RAKE:
			return false;
		default:
			break;
		}
	}
	return true;
}

int EgyptGravestoneSystem::CountAlive(const Board& board)
{
	int count = 0;
	for (GridItem* item : board.mGridItems)
	{
		if (item && !item->mDead && item->IsDestructibleGraveStone() &&
			item->mGraveStone.mVariant == GRAVE_VARIANT_ANCIENT_EGYPT)
		{
			++count;
		}
	}
	return count;
}

void EgyptGravestoneSystem::Reset(const Board& board)
{
	gBoardStates.erase(&board);
}

void EgyptGravestoneSystem::SpawnInitial(Board& board)
{
	if (!IsActiveOnBoard(board))
		return;
	auto& st = gBoardStates[&board];
	if (st.initialSpawned)
		return;
	st.initialSpawned = true;
	st.baseSeed = ComputeBoardBaseSeed(board);
	st.spawnNonce = 0;
	st.lastWaveHandled = -1;
	st.lastEndlessBatchHandled = 0;

	const TierConfig tier = ResolveBoardTier(board);
	const bool highOcc = HasHighOccupancyMutator(board);
	const double scale = ActiveGameConfig::AncientEgyptHighOccupancyMutatorScale();
	const int minInitial = ApplyHighOccupancyScale(tier.initialCount, highOcc, scale);
	const int maxInitial = std::max(minInitial, ApplyHighOccupancyScale(tier.initialCountMax, highOcc, scale));
	const int maxActive = ApplyHighOccupancyScale(tier.maxActive, highOcc, scale);

	uint64_t rng = st.baseSeed ^ 0x1A2B3C4D5E6F7081ULL;
	const int desired = std::min(RollInclusive(rng, minInitial, maxInitial), std::max(0, maxActive - CountAlive(board)));
	const int minCol = std::max(4, ActiveGameConfig::AncientEgyptGravestoneMinCol());
	const int maxCol = std::clamp(ActiveGameConfig::AncientEgyptGravestoneMaxCol(), minCol, MAX_GRID_SIZE_X - 1);
	const int maxRows = board.StageHas6Rows() ? 6 : 5;

	std::array<int, MAX_GRID_SIZE_Y> rowCounts{};
	for (GridItem* item : board.mGridItems)
	{
		if (item && !item->mDead && item->IsDestructibleGraveStone() &&
			item->mGraveStone.mVariant == GRAVE_VARIANT_ANCIENT_EGYPT &&
			item->mGridY >= 0 && item->mGridY < MAX_GRID_SIZE_Y)
		{
			++rowCounts[item->mGridY];
		}
	}

	for (int i = 0; i < desired; ++i)
	{
		std::vector<std::pair<int, int>> candidates;
		for (int row = 0; row < maxRows; ++row)
		{
			if (rowCounts[row] >= tier.initialRowCap)
				continue;
			for (int col = minCol; col <= maxCol; ++col)
			{
				if (CanSpawnAt(board, col, row))
					candidates.emplace_back(col, row);
			}
		}
		if (candidates.empty())
			break;
		std::pair<int, int> chosen{};
		if (!PickWeightedCandidate(candidates, minCol, rng, chosen))
			break;
		const int stagger = -static_cast<int>(SplitMix64(rng) % 30ULL);
		if (AllocateEgyptGravestone(board, chosen.first, chosen.second, tier.hp, stagger, false))
		{
			++rowCounts[chosen.second];
			++st.spawnNonce;
		}
	}
}

static void SpawnDynamicWaveGravestones(Board& board, uint64_t eventTag, bool isFlagEvent)
{
	if (!EgyptGravestoneSystem::IsActiveOnBoard(board))
		return;
	auto& st = gBoardStates[&board];
	if (st.baseSeed == 0)
		st.baseSeed = ComputeBoardBaseSeed(board);

	const auto tier = ResolveBoardTier(board);
	const bool highOcc = HasHighOccupancyMutator(board);
	const double scale = ActiveGameConfig::AncientEgyptHighOccupancyMutatorScale();
	const int maxActive = EgyptGravestoneSystem::ApplyHighOccupancyScale(tier.maxActive, highOcc, scale);
	const int alive = EgyptGravestoneSystem::CountAlive(board);
	if (alive >= maxActive)
		return;

	uint64_t rng = st.baseSeed ^ (eventTag * 0x9E3779B97F4A7C15ULL) ^ (static_cast<uint64_t>(st.spawnNonce) << 16);
	if (!isFlagEvent)
	{
		if (tier.waveChancePercent <= 0)
			return;
		if (tier.waveChancePercent < 100 &&
			static_cast<int>(SplitMix64(rng) % 100ULL) >= tier.waveChancePercent)
		{
			return;
		}
	}

	const int low = isFlagEvent ? tier.flagCount : tier.waveCount;
	const int high = isFlagEvent ? tier.flagCountMax : tier.waveCountMax;
	const int toSpawn = std::min(RollInclusive(rng, low, high), maxActive - alive);
	if (toSpawn <= 0)
		return;

	const int minCol = std::max(4, ActiveGameConfig::AncientEgyptGravestoneMinCol());
	const int maxCol = std::clamp(ActiveGameConfig::AncientEgyptGravestoneMaxCol(), minCol, MAX_GRID_SIZE_X - 1);
	const int maxRows = board.StageHas6Rows() ? 6 : 5;

	for (int n = 0; n < toSpawn; ++n)
	{
		std::array<int, MAX_GRID_SIZE_Y> rowCounts{};
		for (GridItem* item : board.mGridItems)
		{
			if (item && !item->mDead && item->IsDestructibleGraveStone() &&
				item->mGraveStone.mVariant == GRAVE_VARIANT_ANCIENT_EGYPT &&
				item->mGridY >= 0 && item->mGridY < MAX_GRID_SIZE_Y)
			{
				++rowCounts[item->mGridY];
			}
		}

		int minRowCount = 999;
		for (int row = 0; row < maxRows; ++row)
		{
			bool rowHasFree = false;
			for (int col = minCol; col <= maxCol; ++col)
			{
				if (EgyptGravestoneSystem::CanSpawnAt(board, col, row))
				{
					rowHasFree = true;
					break;
				}
			}
			if (rowHasFree && rowCounts[row] < minRowCount)
				minRowCount = rowCounts[row];
		}
		if (minRowCount == 999)
			break;

		std::vector<std::pair<int, int>> candidates;
		for (int row = 0; row < maxRows; ++row)
		{
			if (rowCounts[row] != minRowCount)
				continue;
			for (int col = minCol; col <= maxCol; ++col)
			{
				if (EgyptGravestoneSystem::CanSpawnAt(board, col, row))
					candidates.emplace_back(col, row);
			}
		}
		std::pair<int, int> chosen{};
		if (!PickWeightedCandidate(candidates, minCol, rng, chosen))
			break;
		if (AllocateEgyptGravestone(board, chosen.first, chosen.second, tier.hp, 1, true))
			++st.spawnNonce;
	}
}

void EgyptGravestoneSystem::OnWaveSpawned(Board& board, int waveIndex0Based, bool isFlagWave)
{
	if (!IsActiveOnBoard(board))
		return;
	auto& st = gBoardStates[&board];
	if (waveIndex0Based <= st.lastWaveHandled)
		return;
	st.lastWaveHandled = waveIndex0Based;
	SpawnDynamicWaveGravestones(board, static_cast<uint64_t>(waveIndex0Based + 1), isFlagWave);
}

void EgyptGravestoneSystem::OnScoreEndlessBatch(Board& board, uint32_t batchSeq)
{
	if (!IsActiveOnBoard(board) || batchSeq == 0)
		return;
	auto& st = gBoardStates[&board];
	if (batchSeq <= st.lastEndlessBatchHandled)
		return;
	st.lastEndlessBatchHandled = batchSeq;
	SpawnDynamicWaveGravestones(board, 0x40000000ULL + static_cast<uint64_t>(batchSeq), (batchSeq % 5u) == 0u);
}

GridItem* EgyptGravestoneSystem::SpawnTombRaiserGravestone(Board& board, int col, int row, int hp)
{
	return AllocateEgyptGravestone(board, col, row, std::max(1, hp), 1, true);
}
