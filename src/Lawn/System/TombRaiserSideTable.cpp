#include "TombRaiserSideTable.h"

#include "ActiveGameConfig.h"
#include "EgyptGravestoneSystem.h"
#include "UmbrellaWear.h"
#include "../Board.h"
#include "../GridItem.h"
#include "../Plant.h"
#include "../Projectile.h"
#include "../Zombie.h"
#include "../../LawnApp.h"
#include "../../Resources.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <vector>

namespace TombRaiserSideTable
{
namespace
{
constexpr double kPamThrowTotalFrames = 90.0;
constexpr double kPamThrowReleaseFrame = 59.0;

struct Key
{
	const Board* board = nullptr;
	uint32_t zombieId = 0;

	bool operator==(const Key&) const = default;
};

struct KeyHash
{
	size_t operator()(const Key& k) const noexcept
	{
		const auto a = reinterpret_cast<uintptr_t>(k.board);
		const auto b = static_cast<size_t>(k.zombieId);
		return (a >> 4) ^ (b * 2654435761u) ^ (a << 7);
	}
};

std::unordered_map<Key, State, KeyHash>& Table()
{
	static std::unordered_map<Key, State, KeyHash> table;
	return table;
}

ZombieID ResolveZombieId(const Zombie& z)
{
	if (!z.mBoard)
		return ZOMBIEID_NULL;
	return static_cast<ZombieID>(z.mBoard->mZombies.DataArrayTryGetID(&z));
}

bool IsStateValidFor(const State& st, const Zombie& z)
{
	return st.zombiePtr == &z && st.zombieType == z.mZombieType && z.mZombieAge >= st.lastSeenAge;
}

void StampState(State& st, const Zombie& z)
{
	st.zombiePtr = &z;
	st.zombieType = z.mZombieType;
	st.lastSeenAge = z.mZombieAge;
}

uint64_t SplitMix64(uint64_t x)
{
	uint64_t z = x + 0x9E3779B97F4A7C15ULL;
	z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
	z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
	return z ^ (z >> 31);
}
} // namespace

Config ReadConfig()
{
	Config cfg{};
	cfg.speedMultiplier = static_cast<float>(
		ActiveGameConfig::Number("zombie_mechanics.tomb_raiser.speed_multiplier", 0.88, 0.05, 5.0));
	cfg.triggerIntervalTiles =
		ActiveGameConfig::Int("zombie_mechanics.tomb_raiser.trigger_interval_tiles", 2, 1, 9);
	cfg.targetRowSpan =
		ActiveGameConfig::Int("zombie_mechanics.tomb_raiser.target_row_span", 1, 0, MAX_GRID_SIZE_Y - 1);
	cfg.minTargetCol =
		ActiveGameConfig::Int("zombie_mechanics.tomb_raiser.min_target_col", 1, 0, MAX_GRID_SIZE_X - 1);
	cfg.maxActiveTombsPerRow =
		ActiveGameConfig::Int("zombie_mechanics.tomb_raiser.max_active_tombs_per_row", 4, 1, MAX_GRID_SIZE_X);
	cfg.maxActiveTombsOnBoard =
		ActiveGameConfig::Int("zombie_mechanics.tomb_raiser.max_active_tombs_on_board", 18, 1, 45);
	cfg.tombHealth =
		ActiveGameConfig::Int("zombie_mechanics.tomb_raiser.tomb_health", 350, 1, 100000);
	cfg.throwAnimFps = static_cast<float>(
		ActiveGameConfig::Number("zombie_mechanics.tomb_raiser.throw_anim_fps", 45.0, 10.0, 120.0));
	cfg.boneFlightTicks =
		ActiveGameConfig::Int("zombie_mechanics.tomb_raiser.bone_flight_ticks", 65, 25, 150);
	cfg.umbrellaCanBlockBone =
		ActiveGameConfig::Flag("zombie_mechanics.tomb_raiser.umbrella_can_block_bone", true);
	cfg.nearestTargetMode =
		ActiveGameConfig::Flag("zombie_mechanics.tomb_raiser.nearest_target_mode", false);
	return cfg;
}

float Speed()
{
	return static_cast<float>(
		ActiveGameConfig::Number("zombie_mechanics.tomb_raiser.speed_multiplier", 0.88, 0.05, 5.0));
}

int TotalCastTicks(const Config& cfg)
{
	const double fps = std::clamp<double>(cfg.throwAnimFps, 10.0, 120.0);
	return std::max(20, static_cast<int>(std::lround((kPamThrowTotalFrames / fps) * 100.0)));
}

int ReleaseTick(const Config& cfg)
{
	const double fps = std::clamp<double>(cfg.throwAnimFps, 10.0, 120.0);
	const int total = TotalCastTicks(cfg);
	return std::clamp(static_cast<int>(std::lround((kPamThrowReleaseFrame / fps) * 100.0)), 1, total - 1);
}

ReanimationType Body(bool available)
{
	return available ? REANIM_TOMB_RAISER : REANIM_ZOMBIE;
}

ReanimationType BoneProj(bool available)
{
	return available ? REANIM_TOMB_RAISER_BONE_PROJ : REANIM_FIRE_PEA;
}

bool CanSpawnTombAt(const Board& board, int col, int row, int minTargetCol)
{
	const int maxRows = const_cast<Board&>(board).StageHas6Rows() ? 6 : 5;
	if (col < minTargetCol || col >= MAX_GRID_SIZE_X || row < 0 || row >= maxRows)
		return false;
	if (board.WaterwayTrackIndexAt(col) >= 0)
		return false;
	if (board.mPlantRow[row] == PlantRowType::PLANTROW_POOL)
		return false;
	if (const_cast<Board&>(board).IsIceAt(col, row))
		return false;
	const GridSquareType sq = board.mGridSquareType[col][row];
	if (sq != GridSquareType::GRIDSQUARE_GRASS &&
		sq != GridSquareType::GRIDSQUARE_HIGH_GROUND &&
		sq != GridSquareType::GRIDSQUARE_ICE)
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

int CountActiveDestructibleTombsInRow(const Board& board, int row)
{
	int count = 0;
	for (GridItem* item : board.mGridItems)
	{
		if (item && !item->mDead && item->mGridY == row && item->IsDestructibleGraveStone())
			++count;
	}
	return count;
}

int CountActiveDestructibleTombsOnBoard(const Board& board)
{
	int count = 0;
	for (GridItem* item : board.mGridItems)
	{
		if (item && !item->mDead && item->IsDestructibleGraveStone())
			++count;
	}
	return count;
}

TargetCell SelectTargetCell(const Board& board, int casterRow, int currentCol, uint32_t zombieId, uint32_t castSeq, const Config& cfg)
{
	const int maxRows = const_cast<Board&>(board).StageHas6Rows() ? 6 : 5;
	if (casterRow < 0 || casterRow >= maxRows)
		return {};

	int pendingPerRow[MAX_GRID_SIZE_Y]{};
	int pendingBoard = 0;
	bool reserved[MAX_GRID_SIZE_Y][MAX_GRID_SIZE_X]{};

	for (Projectile* p : board.mProjectiles)
	{
		if (!p || p->mDead || p->mProjectileType != PROJECTILE_TOMB_RAISER_BONE)
			continue;
		++pendingBoard;
		const int tRow = (p->mCobTargetRow >= 0 && p->mCobTargetRow < maxRows) ? p->mCobTargetRow : p->mRow;
		if (tRow >= 0 && tRow < maxRows)
		{
			++pendingPerRow[tRow];
			const int targetCol = const_cast<Board&>(board).PixelToGridXKeepOnBoard(p->mCobTargetX, 0);
			if (targetCol >= 0 && targetCol < MAX_GRID_SIZE_X)
				reserved[tRow][targetCol] = true;
		}
	}
	for (const auto& [key, st] : Table())
	{
		if (key.board != &board || key.zombieId == zombieId ||
			!st.casting || st.boneReleased || st.pendingTargetRow < 0 || st.pendingTargetCol < 0 ||
			!st.zombiePtr || st.zombiePtr->mDead)
			continue;
		++pendingBoard;
		if (st.pendingTargetRow < maxRows)
		{
			++pendingPerRow[st.pendingTargetRow];
			if (st.pendingTargetCol < MAX_GRID_SIZE_X)
				reserved[st.pendingTargetRow][st.pendingTargetCol] = true;
		}
	}

	if (CountActiveDestructibleTombsOnBoard(board) + pendingBoard >= cfg.maxActiveTombsOnBoard)
		return {};

	const int maxCol = std::min(currentCol - 1, MAX_GRID_SIZE_X - 1);
	if (maxCol < cfg.minTargetCol)
		return {};

	const int rowSpan = std::clamp(cfg.targetRowSpan, 0, maxRows - 1);
	const int rMin = std::max(0, casterRow - rowSpan);
	const int rMax = std::min(maxRows - 1, casterRow + rowSpan);

	std::vector<TargetCell> candidates;
	for (int r = rMin; r <= rMax; ++r)
	{
		if (CountActiveDestructibleTombsInRow(board, r) + pendingPerRow[r] >= cfg.maxActiveTombsPerRow)
			continue;
		for (int col = maxCol; col >= cfg.minTargetCol; --col)
		{
			if (!reserved[r][col] && CanSpawnTombAt(board, col, r, cfg.minTargetCol))
				candidates.push_back(TargetCell{r, col});
		}
	}
	if (candidates.empty())
		return {};
	if (cfg.nearestTargetMode)
	{
		return *std::min_element(candidates.begin(), candidates.end(), [&](const TargetCell& a, const TargetCell& b) {
			const int da = std::abs(a.row - casterRow);
			const int db = std::abs(b.row - casterRow);
			if (da != db) return da < db;
			return a.col > b.col;
		});
	}

	const uint64_t seed = EgyptGravestoneSystem::BoardSeed(board) ^
		(static_cast<uint64_t>(zombieId) * 0x9E3779B97F4A7C15ULL) ^
		(static_cast<uint64_t>(castSeq) * 0xBF58476D1CE4E5B9ULL) ^
		(static_cast<uint64_t>(casterRow) << 8);
	return candidates[static_cast<size_t>(SplitMix64(seed) % candidates.size())];
}

bool ResolveBoneImpact(Board& board, int col, int row)
{
	const Config cfg = ReadConfig();
	if (cfg.umbrellaCanBlockBone)
	{
		if (Plant* umbrella = board.FindUmbrellaPlant(col, row);
			umbrella && board.HandleUmbrellaTombBoneIntercept(umbrella))
		{
			return false;
		}
	}
	if (CountActiveDestructibleTombsInRow(board, row) >= cfg.maxActiveTombsPerRow ||
		CountActiveDestructibleTombsOnBoard(board) >= cfg.maxActiveTombsOnBoard)
	{
		return false;
	}
	if (!CanSpawnTombAt(board, col, row, cfg.minTargetCol))
		return false;

	GridItem* grave = EgyptGravestoneSystem::SpawnTombRaiserGravestone(board, col, row, cfg.tombHealth);
	if (!grave)
		return false;
	if (board.mApp && board.mApp->mSoundSystem)
		board.mApp->PlayFoley(FoleyType::FOLEY_DIRT_RISE);
	return true;
}

State* TryGet(const Zombie& zombie)
{
	if (!zombie.mBoard || zombie.mZombieType != ZOMBIE_TOMB_RAISER)
		return nullptr;
	const ZombieID id = ResolveZombieId(zombie);
	if (id == ZOMBIEID_NULL)
		return nullptr;
	auto& table = Table();
	const auto it = table.find(Key{zombie.mBoard, static_cast<uint32_t>(id)});
	if (it == table.end() || !IsStateValidFor(it->second, zombie))
		return nullptr;
	return &it->second;
}

State& GetOrCreate(const Zombie& zombie)
{
	const ZombieID id = ResolveZombieId(zombie);
	auto& table = Table();
	const Key key{zombie.mBoard, static_cast<uint32_t>(id)};
	auto it = table.find(key);
	if (it == table.end())
	{
		it = table.emplace(key, State{}).first;
		StampState(it->second, zombie);
	}
	else if (!IsStateValidFor(it->second, zombie))
	{
		it->second = State{};
		StampState(it->second, zombie);
	}
	else
	{
		it->second.lastSeenAge = zombie.mZombieAge;
	}
	return it->second;
}

bool IsCasting(const Zombie& zombie)
{
	const State* st = TryGet(zombie);
	return st != nullptr && st->casting;
}

void CancelCast(const Zombie& zombie)
{
	if (State* st = TryGet(zombie))
		st->CancelCast();
}

int EncodeSubtypeState(const Zombie& zombie)
{
	const State* st = TryGet(zombie);
	return st ? std::clamp(st->throwsUsed, 0, 63) : 0;
}

void DecodeSubtypeState(const Zombie& zombie, int subtypeState)
{
	if (!zombie.mBoard || zombie.mZombieType != ZOMBIE_TOMB_RAISER)
		return;
	State& st = GetOrCreate(zombie);
	st.throwsUsed = std::clamp(subtypeState, 0, 63);
	st.furthestCol = -1;
	st.CancelCast();
}

void Erase(const Board* board, ZombieID id)
{
	if (!board || id == ZOMBIEID_NULL)
		return;
	Table().erase(Key{board, static_cast<uint32_t>(id)});
}

void Erase(const Zombie& zombie)
{
	if (!zombie.mBoard)
		return;
	const ZombieID id = ResolveZombieId(zombie);
	if (id != ZOMBIEID_NULL)
		Table().erase(Key{zombie.mBoard, static_cast<uint32_t>(id)});
}

void ClearBoard(const Board* board)
{
	if (!board)
		return;
	std::erase_if(Table(), [board](const auto& entry) { return entry.first.board == board; });
}

size_t BoardEntryCount(const Board* board)
{
	if (!board)
		return 0;
	size_t count = 0;
	for (const auto& entry : Table())
		if (entry.first.board == board)
			++count;
	return count;
}

size_t TotalEntryCount()
{
	return Table().size();
}
} // namespace TombRaiserSideTable
