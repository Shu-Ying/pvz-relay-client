/*
 * Copyright (C) 2026 Zhou Qiankang <wszqkzqk@qq.com>
 *
 * SPDX-License-Identifier: LGPL-3.0-or-later
 *
 * This file is part of PvZ-Portable.
 *
 * PvZ-Portable is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * PvZ-Portable is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with PvZ-Portable. If not, see <https://www.gnu.org/licenses/>.
 */

#pragma once

#include "../../ConstEnums.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>

class CustomMinigameSave
{
public:
	static constexpr size_t kNumCustomMinigames = 6;
	using Records = std::map<std::string, uint32_t>;

	void Load(const std::filesystem::path& thePath);
	void Save();
	void Reset();
	uint32_t GetRecord(GameMode theGameMode) const;
	void IncrementRecord(GameMode theGameMode);
	void ResetRecord(GameMode theGameMode);
	bool IsDirty() const { return mDirty; }
	bool IsWritable() const { return mWritable; }
	uint64_t ChangeSeq() const { return mChangeSeq; }
	Records ExportRecords() const;
	bool MergeRecords(const Records& theRemote);

	static int ModeToSlot(GameMode theGameMode);
	static std::string_view SlotKey(int theSlot);

private:
	bool WriteState();

	std::filesystem::path mPath;
	std::array<uint32_t, kNumCustomMinigames> mRecords{};
	bool mLoaded = false;
	bool mWritable = false;
	bool mDirty = false;
	uint64_t mChangeSeq = 0;
};
