#pragma once

#include "../../ConstEnums.h"

#include <cstddef>
#include <cstdint>
#include <unordered_map>

class Board;

namespace SnapdragonSideTable
{
struct State
{
	uint8_t burstHitCounter = 0;
	int32_t attackElapsed = 0;
	int32_t attackDuration = 0;
	bool attackFired = false;
	bool attackIsBurst = false;
};

struct Key
{
	const Board* board = nullptr;
	uint32_t plantId = 0;

	bool operator==(const Key&) const = default;
};

struct KeyHash
{
	size_t operator()(const Key& k) const noexcept
	{
		const auto a = reinterpret_cast<uintptr_t>(k.board);
		const auto b = static_cast<size_t>(k.plantId);
		return (a >> 4) ^ (b * 2654435761u) ^ (a << 7);
	}
};

inline std::unordered_map<Key, State, KeyHash>& Table()
{
	static std::unordered_map<Key, State, KeyHash> table;
	return table;
}

inline State* TryGet(const Board* board, PlantID id)
{
	if (!board || id == PLANTID_NULL)
		return nullptr;
	auto& table = Table();
	const auto it = table.find(Key{board, static_cast<uint32_t>(id)});
	return it == table.end() ? nullptr : &it->second;
}

inline State& GetOrCreate(const Board* board, PlantID id)
{
	return Table()[Key{board, static_cast<uint32_t>(id)}];
}

inline void Erase(const Board* board, PlantID id)
{
	if (!board || id == PLANTID_NULL)
		return;
	Table().erase(Key{board, static_cast<uint32_t>(id)});
}

inline void ClearBoard(const Board* board)
{
	if (!board)
		return;
	std::erase_if(Table(), [board](const auto& entry) { return entry.first.board == board; });
}

inline size_t BoardEntryCount(const Board* board)
{
	size_t count = 0;
	for (const auto& entry : Table())
		if (entry.first.board == board)
			++count;
	return count;
}

inline size_t TotalEntryCount()
{
	return Table().size();
}
}
