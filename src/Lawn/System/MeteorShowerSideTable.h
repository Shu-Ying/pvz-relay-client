#pragma once

#include "../../ConstEnums.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>

class Board;
class Plant;
class Projectile;
class Zombie;
enum PlantWeapon : int32_t;

namespace MeteorShowerSideTable
{
inline constexpr int kDefaultProjectilePoolCapacity = 4096;

struct MeteorShowerRules
{
	bool enabled = true;
	int weight = 1;
	int attackSpeedBonusPercent = 50;
	int barrageEveryNAttacks = 3;
	int extraLobPerAttackSpeedPercent = 50;
	int barrageDamagePercent = 75;
	int barrageControlAndElementPercent = 50;
	int barrageStaggerTicks = 8;
	int barrageMinStaggerTicks = 3;
	int meteorBaseChancePercent = 20;
	int meteorBaseChanceStepPer50SpeedPercent = 5;
	int meteorMissBonusPercent = 20;
	int meteorDropCount = 2;
	int meteorDamagePercent = 30;
	int meteorControlAndElementPercent = 50;
	double highLoadMergePoolRatio = 0.55;
	double highLoadDirectSettlePoolRatio = 0.75;
	int highLoadMergeMaxProjectiles = 200;
	int highLoadDirectSettleMaxProjectiles = 400;
};

MeteorShowerRules GetMeteorShowerRules();

constexpr bool IsEligibleLobber(SeedType seed)
{
	return seed == SEED_CABBAGEPULT || seed == SEED_KERNELPULT ||
		seed == SEED_MELONPULT || seed == SEED_WINTERMELON;
}

inline int ComputeExtraLobCount(int totalExtraAttackSpeedPercent, int extraLobPerAttackSpeedPercent = 50)
{
	if (extraLobPerAttackSpeedPercent <= 0 || totalExtraAttackSpeedPercent < extraLobPerAttackSpeedPercent)
		return 0;
	return totalExtraAttackSpeedPercent / extraLobPerAttackSpeedPercent;
}

inline int ComputeBarrageStepTicks(int currentAttackIntervalTicks, int extraLobCount,
	int defaultStaggerTicks = 8, int minStaggerTicks = 3)
{
	const int lo = std::max(1, std::min(minStaggerTicks, defaultStaggerTicks));
	const int hi = std::max(lo, defaultStaggerTicks);
	if (extraLobCount <= 0 || currentAttackIntervalTicks <= 0)
		return hi;
	const int scaled = static_cast<int>(std::floor(
		static_cast<double>(currentAttackIntervalTicks) * 0.6 / static_cast<double>(extraLobCount)));
	return std::clamp(scaled, lo, hi);
}

inline int ComputeMeteorBaseChancePercent(int totalExtraAttackSpeedPercent, const MeteorShowerRules& rules)
{
	const int step = std::max(1, rules.extraLobPerAttackSpeedPercent);
	const int extraSteps = totalExtraAttackSpeedPercent > step
		? (totalExtraAttackSpeedPercent - step) / step
		: 0;
	return std::clamp(
		rules.meteorBaseChancePercent + extraSteps * rules.meteorBaseChanceStepPer50SpeedPercent,
		0, 100);
}

inline int ComputeMeteorCurrentChancePercent(int totalExtraAttackSpeedPercent, int meteorMissCount,
	const MeteorShowerRules& rules)
{
	const int baseChance = ComputeMeteorBaseChancePercent(totalExtraAttackSpeedPercent, rules);
	const int misses = std::max(0, meteorMissCount);
	return std::clamp(baseChance + misses * rules.meteorMissBonusPercent, 0, 100);
}

inline bool ResolveMeteorTriggerRoll(int totalExtraAttackSpeedPercent, int& meteorMissCount,
	int roll0To99, const MeteorShowerRules& rules)
{
	const int chance = ComputeMeteorCurrentChancePercent(totalExtraAttackSpeedPercent, meteorMissCount, rules);
	if (chance >= 100 || (chance > 0 && roll0To99 >= 0 && roll0To99 < chance))
	{
		meteorMissCount = 0;
		return true;
	}
	++meteorMissCount;
	return false;
}

inline bool RollBarrageKernelButter(int roll0To99)
{
	return roll0To99 >= 0 && roll0To99 < 25;
}

enum class HighLoadTier : uint8_t
{
	Normal = 0,
	L1Merge = 1,
	L2DirectSettle = 2,
};

inline int ComputeEffectiveL1Threshold(int poolCapacity, const MeteorShowerRules& rules)
{
	const int absL1 = std::max(1, rules.highLoadMergeMaxProjectiles);
	if (poolCapacity <= 0)
		return absL1;
	const int ratioL1 = std::max(1, static_cast<int>(std::ceil(
		static_cast<double>(poolCapacity) * rules.highLoadMergePoolRatio - 1e-9)));
	return std::min(ratioL1, absL1);
}

inline int ComputeEffectiveL2Threshold(int poolCapacity, const MeteorShowerRules& rules)
{
	const int effL1 = ComputeEffectiveL1Threshold(poolCapacity, rules);
	const int absL2 = std::max(1, rules.highLoadDirectSettleMaxProjectiles);
	if (poolCapacity <= 0)
		return std::max(effL1, absL2);
	const int ratioL2 = std::max(1, static_cast<int>(std::ceil(
		static_cast<double>(poolCapacity) * rules.highLoadDirectSettlePoolRatio - 1e-9)));
	return std::max(effL1, std::min(ratioL2, absL2));
}

inline HighLoadTier EvaluateHighLoadTier(int activeProjectiles, int poolCapacity,
	int roundExtraLobCount, const MeteorShowerRules& rules)
{
	if (poolCapacity <= 0)
		return HighLoadTier::L2DirectSettle;
	const int effL1 = ComputeEffectiveL1Threshold(poolCapacity, rules);
	const int effL2 = ComputeEffectiveL2Threshold(poolCapacity, rules);
	if (activeProjectiles >= effL2)
		return HighLoadTier::L2DirectSettle;
	if (activeProjectiles >= effL1 || roundExtraLobCount >= 5)
		return HighLoadTier::L1Merge;
	return HighLoadTier::Normal;
}

struct BarrageDispatchStep
{
	int consumedUnits = 0;
	double damageScale = 0.0;
	double controlAndElementScale = 0.0;
	bool directSettle = false;
	bool isMergedHighLoad = false;
};

inline BarrageDispatchStep PlanBarrageLaunch(int pendingUnits, HighLoadTier tier, const MeteorShowerRules& rules)
{
	if (pendingUnits <= 0)
		return {};
	const double baseDmg = static_cast<double>(rules.barrageDamagePercent) / 100.0;
	const double ctrl = static_cast<double>(rules.barrageControlAndElementPercent) / 100.0;
	if (tier == HighLoadTier::L2DirectSettle)
		return {1, baseDmg, ctrl, true, true};
	if (tier == HighLoadTier::L1Merge)
	{
		const int units = pendingUnits >= 2 ? 2 : 1;
		return {units, baseDmg * units, ctrl, false, true};
	}
	return {1, baseDmg, ctrl, false, false};
}

inline BarrageDispatchStep PlanResidualFlush(int pendingUnits, HighLoadTier tier, const MeteorShowerRules& rules)
{
	if (pendingUnits <= 0)
		return {};
	const double baseDmg = static_cast<double>(rules.barrageDamagePercent) / 100.0;
	const double ctrl = static_cast<double>(rules.barrageControlAndElementPercent) / 100.0;
	return {pendingUnits, baseDmg * pendingUnits, ctrl, tier == HighLoadTier::L2DirectSettle, true};
}

inline int ComputeScaledControlTicks(int baseTicks, double scale)
{
	if (baseTicks <= 0 || scale <= 0.0)
		return 0;
	return std::max(1, static_cast<int>(std::lround(static_cast<double>(baseTicks) * scale)));
}

inline std::vector<int> ComputeMeteorOffsetsPx(int dropCount)
{
	std::vector<int> offsets;
	if (dropCount <= 0)
		return offsets;
	if (dropCount == 1)
	{
		offsets.push_back(0);
		return offsets;
	}
	if (dropCount == 2)
	{
		offsets.push_back(-44);
		offsets.push_back(44);
		return offsets;
	}
	offsets.reserve(static_cast<size_t>(dropCount));
	for (int i = 0; i < dropCount; ++i)
		offsets.push_back(-44 + (88 * i) / (dropCount - 1));
	return offsets;
}

struct PlantState
{
	int attackCount = 0;
	int meteorMissCount = 0;
	int pendingBarrageCount = 0;
	int roundExtraLobCount = 0;
	int nextBarrageTick = 0;
	int barrageStepTicks = 8;
	ZombieID lastTargetId = ZombieID::ZOMBIEID_NULL;
};

enum class ProjectileKind : uint8_t
{
	None = 0,
	BarrageExtra = 1,
	MeteorDrop = 2,
};

struct ProjectileMeta
{
	ProjectileKind kind = ProjectileKind::None;
	double damageScale = 1.0;
	double controlAndElementScale = 1.0;
	bool isMergedHighLoad = false;
};

inline bool ShouldSkipShadowAndLightForMeta(bool isFamilyMeteor, const ProjectileMeta* meta,
	bool lowFxMode, bool poolAtOrAboveL1)
{
	if (meta && meta->isMergedHighLoad)
		return true;
	const bool isMeteor = isFamilyMeteor || (meta && meta->kind == ProjectileKind::MeteorDrop);
	return isMeteor && (lowFxMode || poolAtOrAboveL1);
}

struct BoardEntry
{
	std::unordered_map<uint32_t, PlantState> plants;
	std::unordered_map<uint32_t, ProjectileMeta> projectiles;
};

inline std::unordered_map<const Board*, BoardEntry>& Boards()
{
	static std::unordered_map<const Board*, BoardEntry> boards;
	return boards;
}

inline PlantState* TryGetPlant(const Board* board, PlantID id)
{
	if (!board || id == PlantID::PLANTID_NULL)
		return nullptr;
	auto& boards = Boards();
	const auto bit = boards.find(board);
	if (bit == boards.end())
		return nullptr;
	const auto pit = bit->second.plants.find(static_cast<uint32_t>(id));
	return pit == bit->second.plants.end() ? nullptr : &pit->second;
}

inline PlantState& GetOrCreatePlant(const Board* board, PlantID id)
{
	return Boards()[board].plants[static_cast<uint32_t>(id)];
}

inline void ErasePlant(const Board* board, PlantID id)
{
	if (!board || id == PlantID::PLANTID_NULL)
		return;
	auto& boards = Boards();
	const auto bit = boards.find(board);
	if (bit == boards.end())
		return;
	bit->second.plants.erase(static_cast<uint32_t>(id));
	if (bit->second.plants.empty() && bit->second.projectiles.empty())
		boards.erase(bit);
}

inline void ClearPendingBarrage(const Board* board, PlantID id)
{
	if (PlantState* st = TryGetPlant(board, id))
	{
		st->pendingBarrageCount = 0;
		st->nextBarrageTick = 0;
	}
}

inline bool HasProjectilesForBoard(const Board* board)
{
	if (!board)
		return false;
	const auto& boards = Boards();
	const auto bit = boards.find(board);
	return bit != boards.end() && !bit->second.projectiles.empty();
}

inline const ProjectileMeta* TryGetProjectile(const Board* board, uint32_t id)
{
	if (!board || id == 0u)
		return nullptr;
	const auto& boards = Boards();
	const auto bit = boards.find(board);
	if (bit == boards.end())
		return nullptr;
	const auto pit = bit->second.projectiles.find(id);
	return pit == bit->second.projectiles.end() ? nullptr : &pit->second;
}

inline void SetProjectile(const Board* board, uint32_t id, const ProjectileMeta& meta)
{
	if (!board || id == 0u)
		return;
	Boards()[board].projectiles[id] = meta;
}

inline void EraseProjectile(const Board* board, uint32_t id)
{
	if (!board || id == 0u)
		return;
	auto& boards = Boards();
	const auto bit = boards.find(board);
	if (bit == boards.end())
		return;
	bit->second.projectiles.erase(id);
	if (bit->second.plants.empty() && bit->second.projectiles.empty())
		boards.erase(bit);
}

inline void ClearProjectiles(const Board* board)
{
	if (!board)
		return;
	auto& boards = Boards();
	const auto bit = boards.find(board);
	if (bit == boards.end())
		return;
	bit->second.projectiles.clear();
	if (bit->second.plants.empty())
		boards.erase(bit);
}

inline void ClearBoard(const Board* board)
{
	if (!board)
		return;
	Boards().erase(board);
}

inline size_t PlantEntryCount(const Board* board)
{
	const auto& boards = Boards();
	const auto bit = boards.find(board);
	return bit == boards.end() ? 0 : bit->second.plants.size();
}

inline size_t ProjectileEntryCount(const Board* board)
{
	const auto& boards = Boards();
	const auto bit = boards.find(board);
	return bit == boards.end() ? 0 : bit->second.projectiles.size();
}

inline size_t TotalEntryCount()
{
	size_t total = 0;
	for (const auto& [_, entry] : Boards())
		total += entry.plants.size() + entry.projectiles.size();
	return total;
}

bool CanDirectSettleTarget(Board& board, Zombie& target, unsigned int rangeFlags);
void OnRegularLobberAttack(Board& board, Plant& plant, Zombie* targetZombie, PlantWeapon weapon);
void TickPlantBarrage(Board& board, Plant& plant);
void FlushResidualBarrage(Board& board, Plant& plant, Zombie* fallbackTarget);
void SpawnOrSettleMeteorRain(Board& board, Plant& plant, Zombie& target, ProjectileType shotType,
	PlantWeapon weapon, const MeteorShowerRules& rules);
void DirectSettleHit(Board& board, Plant& plant, Zombie& primaryTarget, ProjectileType projType,
	double damageScale, double controlAndElementScale, bool allowCrit, bool isMeteorLocalSplash);
double BarrageDamageScale(const Board* board, const Projectile* projectile);
double ControlAndElementScale(const Board* board, const Projectile* projectile);
bool ShouldSkipShadowAndLight(const Board* board, const Projectile* projectile, bool lowFxMode);
}
