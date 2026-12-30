#pragma once

#include <algorithm>
#include <span>

#include "Lawn/Board.h"
#include "GameConstants.h"

namespace Sexy { class Graphics; }

namespace LawnEnvironment
{
inline constexpr int GridRowHeight(bool hasPool, bool hasRoof)
{
    return hasPool || hasRoof ? 85 : 100;
}

inline constexpr int GridHitTopY(int column, bool hasRoof)
{
    return LAWN_YMIN + (hasRoof && column < 4 ? (4 - column) * 20 : 0);
}

inline constexpr int GridDrawY(int column, int row, bool hasPool, bool hasRoof)
{
    const int roofOffset = hasRoof ? (column < 5 ? (5 - column) * 20 : 0) - 10 : 0;
    return LAWN_YMIN + row * GridRowHeight(hasPool, hasRoof) + roofOffset;
}

inline constexpr bool IsLawnColumn(int x)
{
    return x >= LAWN_XMIN && x < LAWN_XMIN + MAX_GRID_SIZE_X * LAWN_TILE_WIDTH;
}

inline constexpr int GridRowAt(int y, int column, bool hasPool, bool hasRoof)
{
    const int row = (y - GridHitTopY(column, hasRoof)) / GridRowHeight(hasPool, hasRoof);
    return std::clamp(row, 0, MAX_GRID_SIZE_Y - (hasPool && !hasRoof ? 1 : 2));
}

inline constexpr int FogPeriod = 4500; // LCM of the two fog animation periods.
inline constexpr int FogLeftMin = 4;
inline constexpr int FogLeftMax = 6;
inline constexpr int MaxFogOffset = 1065 - FogLeftMin * LAWN_TILE_WIDTH;
inline constexpr int LightningDarkAlpha = 255;
inline constexpr int AcidRainMaxAlpha = 39;

using FogGrid = int[MAX_GRID_SIZE_X][MAX_GRID_SIZE_Y + 1];
using FogLooks = int[MAX_GRID_SIZE_X][MAX_GRID_SIZE_Y];

struct Fog
{
    int left = 0;
    float offset = 0;
    int phase = 0;
};

inline float FogColumnX(const Fog& fog, int column, bool accelerated)
{
    return column * LAWN_TILE_WIDTH + fog.offset - (accelerated ? 15 : 5);
}

inline int FogRowY(int row, bool accelerated)
{
    return row * 85 + (accelerated ? 20 : 23);
}

struct Snow
{
    bool frozenPool = false;
    int phase = 0;
    int fade = 0;
    int slideTicks = 0;
    int columns = 0;
    std::vector<Sexy::Point> warmCells;
    bool reducedEffects = false;
};

void DrawSnowGround(Sexy::Graphics* g, bool night, bool pool, const Snow& snow,
    bool fullPool = false, bool fullLightmap = false, bool heavySnow = true);
void DrawSnowfall(Sexy::Graphics* g, const Snow& snow);

enum class RainLayer { Surface, Air };

struct Rain
{
    int shade = 0;
    int ticksLeft = 0;
    bool hasPool = false;
    bool frozenPool = false;
    bool fullPool = false;
    bool hasRoof = false;
    bool reducedEffects = false;
};

struct LightSource
{
    int x = 0;
    int y = 0;
    int radiusPx = 320;
};

int FogMaxAlpha(int column, int left);
inline bool FogCellAt(const Fog& fog, bool accelerated, float x, float y, int& outCol, int& outRow)
{
    if (!fog.left)
        return false;
    const float first = FogColumnX(fog, fog.left, accelerated);
    if (x < first)
        return false;
    outCol = std::min(MAX_GRID_SIZE_X - 1, fog.left + static_cast<int>((x - first) / LAWN_TILE_WIDTH));
    outRow = std::clamp((static_cast<int>(y) - FogRowY(0, accelerated)) / 85, 0, MAX_GRID_SIZE_Y);
    return true;
}

inline bool IsPointInFog(const Fog& fog, const FogGrid& grid, bool accelerated, float x, float y)
{
    int col = 0, row = 0;
    return FogCellAt(fog, accelerated, x, y, col, row) && grid[col][row] > 0;
}

inline bool IsPointInLightningDarkness(float x, float y, int darkAlpha, std::span<const LightSource> lights)
{
    if (darkAlpha < 180)
        return false;
    for (const auto& light : lights)
    {
        const float dx = x - static_cast<float>(light.x);
        const float dy = y - static_cast<float>(light.y);
        if (dx * dx + dy * dy <= static_cast<float>(light.radiusPx) * static_cast<float>(light.radiusPx))
            return false;
    }
    return true;
}

void ClearFogAroundPlant(FogGrid& grid, const Fog& fog, SeedType seed, int column, int row, int bonus, int amount);
void DrawFog(Sexy::Graphics* g, const Fog& fog, const FogGrid& grid, const FogLooks& looks, bool accelerated);
void DrawAcidRain(Sexy::Graphics* g, const Rain& rain, RainLayer layer);
void DrawLightning(Sexy::Graphics* g, int darkAlpha, std::span<const LightSource> lights);
}
