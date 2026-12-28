#pragma once

#include "GameConstants.h"

// Half-open logical bounds. The base/shading layers use IMAGE_POOL's 1x size,
// not the caustic inset, planting grid or a backing texture's pixel density.
namespace PoolSurface
{
struct Bounds
{
	int x, y, width, height;
	constexpr int Right() const { return x + width; }
	constexpr int Bottom() const { return y + height; }
	constexpr bool Contains(float px, float py) const
	{
		return px >= x && px < Right() && py >= y && py < Bottom();
	}
};

inline constexpr Bounds Basin{35, 279, 720, 159};
constexpr Bounds Water(bool full)
{
	return full ? Bounds{0, 0, BOARD_WIDTH, BOARD_HEIGHT} : Basin;
}

// The upper grass ends before the coping. Below the basin the painted
// lower coping extends into row 4 down to y=449 on both pool backgrounds.
constexpr Bounds Bank(bool lower)
{
	constexpr int rowHeight = 85;
	constexpr int lowerGrass = 450;
	return {LAWN_XMIN, lower ? lowerGrass : LAWN_YMIN, 9 * LAWN_TILE_WIDTH,
		lower ? LAWN_YMIN + 6 * rowHeight - lowerGrass : 2 * rowHeight};
}
}
