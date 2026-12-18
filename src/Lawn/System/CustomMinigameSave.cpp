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

#include "CustomMinigameSave.h"
#include "../../PvzpLib/PvzpDebug.h"

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <cstdio>
#include <format>
#include <limits>
#include <string>

#ifdef _WIN32
#include <io.h>
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace
{
namespace fs = std::filesystem;
constexpr int kSchemaVersion = 1;
constexpr std::array<std::string_view, CustomMinigameSave::kNumCustomMinigames> kModeKeys = {
	"new_column",
	"snow_skating",
	"full_pool_driftwood",
	"random_projectiles",
	"gargantuar_legion",
	"waterway_tracks"
};

enum class ReadResult { Valid, Missing, Corrupt, Unsupported, IoError };

fs::path WithSuffix(const fs::path& thePath, std::string_view theSuffix)
{
	auto aName = thePath.native();
	aName.append(fs::path(theSuffix).native());
	return fs::path(std::move(aName));
}

bool IsBlocked(ReadResult theResult)
{
	return theResult == ReadResult::Unsupported || theResult == ReadResult::IoError;
}

class SaveReader
{
public:
	explicit SaveReader(std::string_view theText) : mRest(theText) {}

	ReadResult Read(std::array<uint32_t, CustomMinigameSave::kNumCustomMinigames>& theRecords)
	{
		int64_t aVersion = 0;
		bool aHasVersion = false;
		bool aHasRecords = false;
		bool aValid = true;
		const bool aParsed = Object([&](std::string_view theKey)
		{
			if (theKey == "schema_version")
			{
				if (aHasVersion || !Integer(aVersion, true))
					return false;
				aHasVersion = true;
				mUnsupported |= aVersion > kSchemaVersion;
				aValid &= aVersion >= 1 && aVersion <= kSchemaVersion;
				return !mUnsupported;
			}
			if (theKey != "records")
			{
				aValid = false;
				return SkipValue(0);
			}
			if (aHasRecords)
				return false;
			aHasRecords = true;
			Space();
			mRecordText = mRest;
			return SkipValue(0);
		});
		if (mUnsupported)
			return ReadResult::Unsupported;
		Space();
		if (!aParsed || !aValid || !aHasVersion || !aHasRecords || !mRest.empty())
			return ReadResult::Corrupt;

		mRest = mRecordText;
		std::array<bool, CustomMinigameSave::kNumCustomMinigames> aSeen{};
		const bool aOk = Object([&](std::string_view theModeKey)
		{
			int64_t aValue = 0;
			if (!Integer(aValue) || aValue < 0 || aValue > static_cast<int64_t>((std::numeric_limits<uint32_t>::max)()))
				return false;
			for (size_t i = 0; i < kModeKeys.size(); ++i)
			{
				if (kModeKeys[i] == theModeKey)
				{
					if (aSeen[i])
						return false;
					aSeen[i] = true;
					theRecords[i] = static_cast<uint32_t>(aValue);
					return true;
				}
			}
			return true; // Ignore unknown keys inside records for forward tolerance.
		});
		return aOk ? ReadResult::Valid : ReadResult::Corrupt;
	}

private:
	void Space()
	{
		while (!mRest.empty() && (mRest.front() == ' ' || mRest.front() == '\t' || mRest.front() == '\r' || mRest.front() == '\n'))
			mRest.remove_prefix(1);
	}

	bool Consume(char theChar)
	{
		Space();
		if (mRest.empty() || mRest.front() != theChar)
			return false;
		mRest.remove_prefix(1);
		return true;
	}

	bool String(std::string_view& theOut)
	{
		if (!Consume('"'))
			return false;
		const size_t aStart = 0;
		for (size_t i = aStart; i < mRest.size(); ++i)
		{
			const unsigned char c = static_cast<unsigned char>(mRest[i]);
			if (c < 0x20 || c == '\\')
				return false;
			if (c == '"')
			{
				theOut = mRest.substr(0, i);
				mRest.remove_prefix(i + 1);
				return true;
			}
		}
		return false;
	}

	bool Integer(int64_t& theOut, bool theAllowOversize = false)
	{
		Space();
		if (mRest.empty())
			return false;
		size_t i = 0;
		if (mRest[i] == '-')
			++i;
		if (i >= mRest.size() || mRest[i] < '0' || mRest[i] > '9')
			return false;
		if (mRest[i] == '0' && i + 1 < mRest.size() && mRest[i + 1] >= '0' && mRest[i + 1] <= '9')
			return false;
		while (i < mRest.size() && mRest[i] >= '0' && mRest[i] <= '9')
			++i;
		const auto [aPtr, anEc] = std::from_chars(mRest.data(), mRest.data() + i, theOut);
		if (anEc == std::errc::result_out_of_range && theAllowOversize && mRest.front() != '-')
		{
			theOut = (std::numeric_limits<int64_t>::max)();
			mRest.remove_prefix(i);
			return true;
		}
		if (anEc != std::errc{} || aPtr != mRest.data() + i)
			return false;
		mRest.remove_prefix(i);
		return true;
	}

	template <typename Callback>
	bool Object(Callback&& theOnMember)
	{
		if (!Consume('{'))
			return false;
		if (Consume('}'))
			return true;
		while (true)
		{
			std::string_view aKey;
			if (!String(aKey) || !Consume(':') || !theOnMember(aKey))
				return false;
			if (Consume('}'))
				return true;
			if (!Consume(','))
				return false;
		}
	}

	bool SkipValue(int theDepth)
	{
		if (theDepth > 16)
			return false;
		Space();
		if (mRest.empty())
			return false;
		switch (mRest.front())
		{
		case '{':
			return Object([&](std::string_view) { return SkipValue(theDepth + 1); });
		case '[':
			mRest.remove_prefix(1);
			if (Consume(']'))
				return true;
			while (true)
			{
				if (!SkipValue(theDepth + 1))
					return false;
				if (Consume(']'))
					return true;
				if (!Consume(','))
					return false;
			}
		case '"':
		{
			std::string_view aUnused;
			return String(aUnused);
		}
		case 't':
			if (!mRest.starts_with("true"))
				return false;
			mRest.remove_prefix(4);
			return true;
		case 'f':
			if (!mRest.starts_with("false"))
				return false;
			mRest.remove_prefix(5);
			return true;
		case 'n':
			if (!mRest.starts_with("null"))
				return false;
			mRest.remove_prefix(4);
			return true;
		default:
		{
			int64_t aUnused = 0;
			return Integer(aUnused);
		}
		}
	}

	std::string_view mRest;
	std::string_view mRecordText;
	bool mUnsupported = false;
};

ReadResult ReadFile(const fs::path& thePath, std::string& theBytes, std::array<uint32_t, CustomMinigameSave::kNumCustomMinigames>& theRecords)
{
	std::error_code anError;
	if (!fs::exists(thePath, anError))
		return anError ? ReadResult::IoError : ReadResult::Missing;
#ifdef _WIN32
	FILE* aFile = nullptr;
	if (_wfopen_s(&aFile, thePath.c_str(), L"rb") != 0 || !aFile)
		return errno == ENOENT ? ReadResult::Missing : ReadResult::IoError;
#else
	FILE* aFile = std::fopen(thePath.c_str(), "rb");
	if (!aFile)
		return errno == ENOENT ? ReadResult::Missing : ReadResult::IoError;
#endif
	std::array<char, 4096> aChunk{};
	while (const size_t aRead = std::fread(aChunk.data(), 1, aChunk.size(), aFile))
		theBytes.append(aChunk.data(), aRead);
	const bool aReadOk = std::ferror(aFile) == 0;
	std::fclose(aFile);
	if (!aReadOk)
		return ReadResult::IoError;
	return SaveReader(theBytes).Read(theRecords);
}

bool WriteBytesAtomic(const fs::path& thePath, std::string_view theBytes)
{
	const auto aTempPath = WithSuffix(thePath, ".tmp");
#ifdef _WIN32
	FILE* aFile = nullptr;
	if (_wfopen_s(&aFile, aTempPath.c_str(), L"wb") != 0 || !aFile)
		return false;
#else
	FILE* aFile = std::fopen(aTempPath.c_str(), "wb");
	if (!aFile)
		return false;
#endif
	const size_t aWritten = std::fwrite(theBytes.data(), 1, theBytes.size(), aFile);
	const bool aFlushOk = std::fflush(aFile) == 0;
#ifdef _WIN32
	const bool aSyncOk = _commit(_fileno(aFile)) == 0;
#else
	const bool aSyncOk = fsync(fileno(aFile)) == 0;
#endif
	const bool aCloseOk = std::fclose(aFile) == 0;
	if (aWritten != theBytes.size() || !aFlushOk || !aSyncOk || !aCloseOk)
	{
		std::error_code anError;
		fs::remove(aTempPath, anError);
		return false;
	}
	std::error_code anError;
	fs::rename(aTempPath, thePath, anError);
	if (anError)
	{
		fs::remove(aTempPath, anError);
		return false;
	}
	return true;
}

std::string Serialize(const std::array<uint32_t, CustomMinigameSave::kNumCustomMinigames>& theRecords)
{
	std::string out = std::format("{{\n  \"schema_version\": {},\n  \"records\": {{\n", kSchemaVersion);
	for (size_t i = 0; i < CustomMinigameSave::kNumCustomMinigames; ++i)
	{
		out += std::format("    \"{}\": {}{}\n", kModeKeys[i], theRecords[i],
			i + 1 < CustomMinigameSave::kNumCustomMinigames ? "," : "");
	}
	out += "  }\n}\n";
	return out;
}
} // namespace

int CustomMinigameSave::ModeToSlot(GameMode theGameMode)
{
	switch (theGameMode)
	{
	case GameMode::GAMEMODE_CHALLENGE_NEW_COLUMN: return 0;
	case GameMode::GAMEMODE_CHALLENGE_SNOW_SKATING: return 1;
	case GameMode::GAMEMODE_CHALLENGE_FULL_POOL_DRIFTWOOD: return 2;
	case GameMode::GAMEMODE_CHALLENGE_RANDOM_PROJECTILES: return 3;
	case GameMode::GAMEMODE_CHALLENGE_GARGANTUAR_LEGION: return 4;
	case GameMode::GAMEMODE_CHALLENGE_WATERWAY_TRACKS: return 5;
	default: return -1;
	}
}

std::string_view CustomMinigameSave::SlotKey(int theSlot)
{
	if (theSlot < 0 || static_cast<size_t>(theSlot) >= kModeKeys.size())
		return {};
	return kModeKeys[static_cast<size_t>(theSlot)];
}

void CustomMinigameSave::Reset()
{
	mRecords.fill(0);
	mDirty = false;
}

void CustomMinigameSave::Load(const fs::path& thePath)
{
	if (mLoaded && mPath == thePath)
		return;
	mPath = thePath;
	mLoaded = true;
	mWritable = false;
	mDirty = false;
	mRecords.fill(0);

	std::string aBytes;
	std::array<uint32_t, kNumCustomMinigames> aRecords{};
	const auto aMainResult = ReadFile(mPath, aBytes, aRecords);
	if (IsBlocked(aMainResult))
		return;
	if (aMainResult == ReadResult::Valid || aMainResult == ReadResult::Missing)
	{
		mRecords = aRecords;
		mWritable = true;
		for (const auto* aSuffix : {".tmp", ".bak.tmp"})
		{
			std::error_code anError;
			fs::remove(WithSuffix(mPath, aSuffix), anError);
		}
		return;
	}

	aBytes.clear();
	aRecords.fill(0);
	const auto aBackupResult = ReadFile(WithSuffix(mPath, ".bak"), aBytes, aRecords);
	if (IsBlocked(aBackupResult))
		return;
	mWritable = true;
	if (aBackupResult == ReadResult::Valid)
	{
		mRecords = aRecords;
		mDirty = !WriteBytesAtomic(mPath, aBytes);
	}
}

void CustomMinigameSave::Save()
{
	if (mDirty && mWritable && WriteState())
		mDirty = false;
}

bool CustomMinigameSave::WriteState()
{
	if (mPath.empty())
		return false;
	std::error_code anError;
	fs::create_directories(mPath.parent_path(), anError);
	if (anError)
	{
		PvzpLogLn("Custom minigame save: cannot create userdata directory ({})", anError.message());
		return false;
	}

	std::string aBytes;
	std::array<uint32_t, kNumCustomMinigames> aRecords{};
	const auto aMainResult = ReadFile(mPath, aBytes, aRecords);
	if (IsBlocked(aMainResult))
		return false;
	const auto aBackupPath = WithSuffix(mPath, ".bak");
	std::string aBackupBytes;
	std::array<uint32_t, kNumCustomMinigames> aBackupRecords{};
	if (IsBlocked(ReadFile(aBackupPath, aBackupBytes, aBackupRecords)))
		return false;
	if (aMainResult == ReadResult::Valid && !WriteBytesAtomic(aBackupPath, aBytes))
		return false;
	return WriteBytesAtomic(mPath, Serialize(mRecords));
}

uint32_t CustomMinigameSave::GetRecord(GameMode theGameMode) const
{
	const int aSlot = ModeToSlot(theGameMode);
	return aSlot >= 0 ? mRecords[static_cast<size_t>(aSlot)] : 0;
}

void CustomMinigameSave::IncrementRecord(GameMode theGameMode)
{
	const int aSlot = ModeToSlot(theGameMode);
	if (aSlot < 0)
		return;
	auto& aValue = mRecords[static_cast<size_t>(aSlot)];
	if (aValue < (std::numeric_limits<uint32_t>::max)())
	{
		++aValue;
		mDirty = true;
		++mChangeSeq;
	}
}

CustomMinigameSave::Records CustomMinigameSave::ExportRecords() const
{
	Records out;
	for (size_t i = 0; i < kNumCustomMinigames; ++i)
		out.emplace(std::string(kModeKeys[i]), mRecords[i]);
	return out;
}

bool CustomMinigameSave::MergeRecords(const Records& theRemote)
{
	if (!mWritable)
		return false;
	bool changed = false;
	auto previousRecords = mRecords;
	for (const auto& [key, val] : theRemote)
	{
		for (size_t i = 0; i < kNumCustomMinigames; ++i)
		{
			if (kModeKeys[i] == key)
			{
				if (val > mRecords[i])
				{
					mRecords[i] = val;
					changed = true;
				}
				break;
			}
		}
	}
	if (!changed)
		return false;
	if (WriteState())
	{
		mDirty = false;
		return true;
	}
	mRecords = previousRecords;
	return false;
}

void CustomMinigameSave::ResetRecord(GameMode theGameMode)
{
	const int aSlot = ModeToSlot(theGameMode);
	if (aSlot < 0)
		return;
	if (mRecords[static_cast<size_t>(aSlot)] != 0)
	{
		mRecords[static_cast<size_t>(aSlot)] = 0;
		mDirty = true;
	}
}
