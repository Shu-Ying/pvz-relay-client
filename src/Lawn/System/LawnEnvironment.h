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

void DrawSnowGround(Sexy::Graphics* g, bool night, bool pool, const Snow& snow);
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
void ClearFogAroundPlant(FogGrid& grid, const Fog& fog, SeedType seed, int column, int row, int bonus, int amount);
void DrawFog(Sexy::Graphics* g, const Fog& fog, const FogGrid& grid, const FogLooks& looks, bool accelerated);
void DrawAcidRain(Sexy::Graphics* g, const Rain& rain, RainLayer layer);
void DrawLightning(Sexy::Graphics* g, int darkAlpha, std::span<const LightSource> lights);
}
