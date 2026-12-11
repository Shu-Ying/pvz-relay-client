#pragma once

#include <array>
#include <cstdint>

namespace WaterwayTracks
{
inline constexpr int FirstCol = 3;
inline constexpr int RowCount = 5;
inline constexpr int CellUnits = 60;
inline constexpr int CooldownTicks = 60;
inline constexpr int DragThreshold = 14;
inline constexpr uint64_t LockMs = 2000;

// LAND = 0, followed by POOL with END, LEFT, UP or DOWN.
inline constexpr uint8_t Map[5][9] = {
	{0, 0, 0, 0, 0, 0, 0, 0, 0},
	{0, 0, 0, 0, 4, 2, 2, 2, 2},
	{2, 2, 2, 2, 2, 0, 0, 0, 0},
	{0, 0, 0, 0, 3, 2, 2, 2, 2},
	{0, 0, 0, 0, 0, 0, 0, 0, 0}
};

struct Track
{
	int position = 2 * CellUnits;
	int row = 2;
	int targetRow = 2;
	int speed = 2;
	int cooldown = 0;
	int lockOwnerSeat = 0;
	uint64_t lockExpireTimer = 0;
	int lockFrame = -1;
	int moveOwnerSeat = 0;
	int pendingRow = -1;
	bool Moving() const { return position != targetRow * CellUnits; }
};

struct CartMoveCmd
{
	int trackId;
	int targetRow;
	int seatId;
};

struct Visual
{
	int position = 2 * CellUnits;
	int owner = 0;
};

using Visuals = std::array<Visual, 2>;

inline constexpr std::array<uint16_t, RowCount> PoolMask = [] {
	std::array<uint16_t, RowCount> rows{};
	for (int row = 0; row < RowCount; ++row)
		for (int col = 0; col < 9; ++col)
			if (Map[row][col] != 0)
				rows[row] |= 1 << col;
	return rows;
}();
}
