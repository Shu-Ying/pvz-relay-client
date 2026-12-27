#pragma once

#include "../Plant.h"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <unordered_map>
#include <vector>

class Board;
namespace SolarSageSideTable
{
constexpr bool Derived(ZombieType type)
{
    return type == ZOMBIE_BACKUP_DANCER || type == ZOMBIE_IMP;
}

constexpr bool Immune(ZombieType type)
{
    return type == ZOMBIE_GARGANTUAR || type == ZOMBIE_REDEYE_GARGANTUAR ||
        type == ZOMBIE_ZAMBONI || type == ZOMBIE_CATAPULT || type == ZOMBIE_BOSS ||
        type == ZOMBIE_PUPPETEER || type == ZOMBIE_PUPPET;
}

constexpr bool InRange(int dx, int dy, int radius, int cols, int rows)
{
    return dy >= -rows && dy <= rows && dx >= -radius - 80 * cols && dx <= radius + 80 * cols;
}

constexpr int Limit(int rank, int base = 1, int extra = 1, int precision = 2)
{
    return std::min({2, base + (rank >= 2 ? extra : 0), rank >= 3 ? precision : 2});
}

constexpr int Reward(bool score, bool enabled, bool derived, int amount, int spent, int cap)
{
    return derived || (score && !enabled) ? 0 : std::clamp(amount, 0, std::max(0, std::min(150, cap) - spent));
}

struct Pick
{
    ZombieID id{};
    int health = 0;
    bool derived = false;
};

struct Cast
{
    int age = 0;
    int elapsed = -1;
    int rank = 0;
    bool smite = false;
    bool fired = false;
    std::array<Pick, 2> targets{};
    int count = 0;

    void Consider(Pick next, int limit, bool prioritizeMain)
    {
        int pos = 0;
        for (; pos < count; ++pos)
        {
            const auto& current = targets[pos];
            if (prioritizeMain && current.derived != next.derived ? current.derived : current.health < next.health)
                break;
        }
        if (pos >= limit) return;
        if (!pos && count && limit > 1) targets[1] = targets[0];
        targets[pos] = next;
        count = std::min(count + 1, limit);
    }
};

struct Spirit
{
    ReanimationID anim;
    int x, y, row, sun;
    int age = 0;
};

struct Slow
{
    int ticks;
    float ratio;
};

struct State
{
    std::unordered_map<PlantID, Cast> casts;
    std::vector<Spirit> spirits;
    std::unordered_map<ZombieID, Slow> slows;
};
inline std::unordered_map<const Board*, State> boards;
inline State* Find(const Board* board)
{
    auto it = boards.find(board);
    return it == boards.end() ? nullptr : &it->second;
}
inline bool Reserved(const State& state, ZombieID id)
{
    for (const auto& [plant, cast] : state.casts)
    {
        if (cast.elapsed < 0 || cast.fired || cast.smite) continue;
        for (int i = 0; i < cast.count; ++i)
            if (cast.targets[i].id == id) return true;
    }
    return false;
}

constexpr bool Locked(SeedType seed, PlantState phase)
{
    return seed == SEED_SOLAR_SAGE && phase == STATE_DOINGSPECIAL;
}

inline void ClearBoard(const Board* board) { boards.erase(board); }
void Tick(Board& board);
}
