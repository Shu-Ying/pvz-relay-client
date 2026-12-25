#pragma once
#include "ActiveGameConfig.h"
#include <algorithm>
#include <cmath>
#include <climits>
#include <format>
#include <limits>

namespace BossActionRules
{
inline double Number(std::string_view key, double fallback, double low, double high)
{
	constexpr double limit = std::numeric_limits<double>::max();
	return std::clamp(ActiveGameConfig::Number(key, fallback, -limit, limit), low, high);
}

inline int Integer(std::string_view key, int fallback, int low, int high)
{
	return std::clamp(ActiveGameConfig::Int(key, fallback, INT_MIN, INT_MAX), low, high);
}

inline int CeilProduct(double value)
{
	return static_cast<int>(std::ceil(value - value * (4 * std::numeric_limits<double>::epsilon())));
}

// Boss-only element slot buildup efficiency (0.05 = 95% resistance).
inline double BuildupMultiplier()
{
	return ActiveGameConfig::Number("boss_zomboss.elementBuildupMultiplier", 0.05, 0.0, 1.0);
}

// Charge-interrupt accumulation, independent of the element slot resistance.
// Modern clients send raw BOSS_RAW and the server applies this multiplier; this
// value is only used for the legacy BOSS_INT fallback and the local test boss.
inline double InterruptBuildupMultiplier()
{
	return ActiveGameConfig::Number("boss_zomboss.elementInterruptBuildupMultiplier", 0.5, 0.0, 2.0);
}

inline int RvMinCol()
{
	return Integer("boss_zomboss.actions.rvMinCol", 1, 1, 6);
}

inline std::string Phase(int phase)
{
	return std::format("boss_zomboss.actions.phases.{}.", phase);
}

struct Rates
{
	double rvCooldown, rvWeight, bungeeCooldown, bungeeWeight;
	int countDelta;
	double interrupt;
};

inline Rates Load(int difficulty)
{
	constexpr Rates defaults[] = {
		{1.9, 0.35, 1.7, 0.45, -1, 0.55}, {1.45, 0.6, 1.35, 0.7, -1, 0.75},
		{1.2, 0.8, 1.15, 0.85, 0, 0.85}, {1, 1, 1, 1, 0, 1}
	};
	if (difficulty < 0 || difficulty > 3)
		return defaults[3];
	constexpr const char* names[] = {"fast", "normal", "hard", "extreme"};
	const auto prefix = std::format("boss_zomboss.actions.difficultyModifiers.{}.", names[difficulty]);
	const auto& d = defaults[difficulty];
	return {
		Number(prefix + "rvCooldownMultiplier", d.rvCooldown, 0, 100),
		Number(prefix + "rvWeightMultiplier", d.rvWeight, 0, 100),
		Number(prefix + "bungeeCooldownMultiplier", d.bungeeCooldown, 0, 100),
		Number(prefix + "bungeeWeightMultiplier", d.bungeeWeight, 0, 100),
		Integer(prefix + "bungeeCountDelta", d.countDelta, -4, 4),
		Number(prefix + "interruptThresholdMultiplier", d.interrupt, 0.01, 10)
	};
}

inline int Threshold(int players, double difficulty, int count)
{
	const int index = std::clamp(players, 1, 4) - 1;
	const double scale = Number(std::format("boss_zomboss.iceFireBallInterruptPlayerScale.{}", index),
		1.0 + index * 0.5, 0.01, 10);
	const int base = Integer("boss_zomboss.iceFireBallElementInterruptThreshold", 260, 1, 1000);
	const int step = Integer("boss_zomboss.iceFireBallInterruptEscalationPercent", 25, 0, 1000);
	const int cap = Integer("boss_zomboss.iceFireBallInterruptEscalationMaxPercent", 100, 0, 1000);
	return CeilProduct(base * scale * difficulty * (1.0 + std::min(count * step, cap) / 100.0));
}

inline int MinBendRemainingMs()
{
	return static_cast<int>(std::lround(Number("boss_zomboss.minBendRemainingSecAfterInterrupt", 6.0, 0.0, 20.0) * 1000.0));
}

inline int BendOnlyDurationMs()
{
	return static_cast<int>(std::lround(Number("boss_zomboss.bendOnlyDurationSec", 10.0, 5.0, 20.0) * 1000.0));
}

inline bool AllowElementInterruptInPhase3()
{
	return ActiveGameConfig::Flag("boss_zomboss.allowElementInterruptInPhase3", false);
}

// HeadDown column used when a charging ball was cancelled: still head-down, no ball.
inline constexpr int kBendBallCancelledCol = 2;

inline bool AllowRv(int phase)
{
	return ActiveGameConfig::Flag(Phase(phase) + "allowRvThrow", phase != 1);
}

inline int BungeeCount(int phase, int delta)
{
	return std::clamp(Integer(Phase(phase) + "bungeeCount", phase == 1 ? 2 : 3, 1, 4) + delta, 1, 4);
}

inline int BungeeMinCol(int phase)
{
	return Integer(Phase(phase) + "bungeeMinCol", phase == 3 ? 2 : 3, 1, 8);
}
}
