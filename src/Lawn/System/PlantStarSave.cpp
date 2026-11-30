#include "PlantStarSave.h"
#include "../../PvzpLib/PvzpDebug.h"

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <cstdio>
#include <limits>
#include <string_view>

#ifdef _WIN32
#include <windows.h>
#include <io.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace
{
namespace fs = std::filesystem;
constexpr int kSchemaVersion = 1;
enum class ReadResult { Valid, Missing, Corrupt, Unsupported, IoError };

// Version 1 uses two nested objects with fixed ASCII identifiers and integer values.
class SaveReader
{
public:
	explicit SaveReader(std::string_view theText) : mRest(theText) {}

	ReadResult Read(PlantStarSave::Counters& theCounters)
	{
		bool aHasVersion = false;
		bool aHasCounters = false;
		bool aValid = true;
		const bool aParsed = Object([&](std::string_view theKey)
		{
			if (theKey == "schema_version")
			{
				int64_t aVersion = 0;
				if (aHasVersion || !Integer(aVersion, true))
					return false;
				aHasVersion = true;
				mUnsupported |= aVersion > kSchemaVersion;
				aValid &= aVersion == kSchemaVersion;
				return !mUnsupported;
			}
			if (theKey != "counters")
			{
				aValid = false;
				return SkipValue(0);
			}
			if (aHasCounters)
				return false;
			aHasCounters = true;
			// Validate the version before interpreting any counters, regardless of field order.
			Space();
			mCounterText = mRest;
			return SkipValue(0);
		});
		if (mUnsupported)
			return ReadResult::Unsupported;
		Space();
		if (!aParsed || !aValid || !aHasVersion || !aHasCounters || !mRest.empty())
			return ReadResult::Corrupt;
		mRest = mCounterText;
		return Object([&](std::string_view thePlant)
		{
			if (thePlant != "sunflower" && thePlant != "sunshroom" && thePlant != "twinsunflower" &&
				thePlant != "peashooter" && thePlant != "torchwood" && thePlant != "imitater")
				return false;
			auto [anEntry, anInserted] = theCounters.try_emplace(std::string(thePlant));
			return anInserted && Object([&](std::string_view theStat)
			{
				if (theStat != "sunProduced" && theStat != "zombiesKilled" &&
					theStat != "projectilesConverted" && theStat != "timesUsed")
					return false;
				int64_t aValue = 0;
				return Integer(aValue) && aValue >= 0 &&
					anEntry->second.emplace(std::string(theStat), aValue).second;
			});
		}) ? ReadResult::Valid : ReadResult::Corrupt;
	}

private:
	std::string_view mRest;
	std::string_view mCounterText;
	bool mUnsupported = false;

	void Space()
	{
		while (!mRest.empty() && std::string_view(" \t\r\n").find(mRest.front()) != std::string_view::npos)
			mRest.remove_prefix(1);
	}

	bool Eat(char theToken)
	{
		Space();
		if (mRest.empty() || mRest.front() != theToken)
			return false;
		mRest.remove_prefix(1);
		return true;
	}

	bool String(std::string& theValue)
	{
		if (!Eat('"'))
			return false;
		size_t aLength = 0;
		while (aLength < mRest.size() && mRest[aLength] != '"')
		{
			const unsigned char aChar = mRest[aLength++];
			if (aChar < 0x20)
				return false;
			if (aChar == '\\')
			{
				if (aLength == mRest.size())
					return false;
				const char anEscape = mRest[aLength++];
				if (anEscape == 'u')
				{
					if (mRest.size() - aLength < 4)
						return false;
					unsigned int aCode = 0;
					const char* anEnd = mRest.data() + aLength + 4;
					const auto aParsed = std::from_chars(mRest.data() + aLength, anEnd, aCode, 16);
					if (aParsed.ec != std::errc{} || aParsed.ptr != anEnd)
						return false;
					aLength += 4;
					// Only ASCII identifiers are meaningful in this format.
					theValue += aCode < 128 ? static_cast<char>(aCode) : '\0';
				}
				else
				{
					const auto anIndex = std::string_view("\"\\/bfnrt").find(anEscape);
					if (anIndex == std::string_view::npos)
						return false;
					theValue += std::string_view("\"\\/\b\f\n\r\t")[anIndex];
				}
			}
			else
				theValue += static_cast<char>(aChar);
		}
		if (aLength == mRest.size())
			return false;
		mRest.remove_prefix(aLength + 1);
		return true;
	}

	bool Integer(int64_t& theValue, bool theVersion = false)
	{
		Space();
		if (mRest.empty())
			return false;
		const char* anEnd = mRest.data() + mRest.size();
		auto [aPtr, anError] = std::from_chars(mRest.data(), anEnd, theValue);
		const size_t aSign = mRest.front() == '-' ? 1 : 0;
		const size_t aLength = aPtr - mRest.data();
		if ((aLength > aSign + 1 && mRest[aSign] == '0') ||
			(aPtr != anEnd && std::string_view(" \t\r\n,}").find(*aPtr) == std::string_view::npos))
			return false;
		if (theVersion && !aSign && anError == std::errc::result_out_of_range)
			mUnsupported = true;
		else if (anError != std::errc{})
			return false;
		mRest.remove_prefix(aLength);
		return true;
	}

	template<typename Member>
	bool Object(Member theReadMember)
	{
		if (!Eat('{'))
			return false;
		if (Eat('}'))
			return true;
		do
		{
			std::string aKey;
			if (!String(aKey) || !Eat(':') || !theReadMember(aKey))
				return false;
		} while (Eat(','));
		return Eat('}');
	}

	bool SkipValue(int theDepth)
	{
		Space();
		if (theDepth >= 32 || mRest.empty())
			return false;
		switch (mRest.front())
		{
		case '{':
			return Object([&](std::string_view) { return SkipValue(theDepth + 1); });
		case '[':
			mRest.remove_prefix(1);
			if (Eat(']'))
				return true;
			do
			{
				if (!SkipValue(theDepth + 1))
					return false;
			} while (Eat(','));
			return Eat(']');
		case '"':
		{
			std::string aString;
			return String(aString);
		}
		default:
			// Only the version and version 1 counters require integer tokens.
			const auto anEnd = mRest.find_first_of(" \t\r\n,]}");
			const auto aToken = mRest.substr(0, anEnd);
			mRest.remove_prefix(aToken.size());
			return !aToken.empty();
		}
	}
};

fs::path WithSuffix(fs::path thePath, const char* theSuffix)
{
	thePath += theSuffix;
	return thePath;
}

FILE* OpenFile(const fs::path& thePath, bool theWrite)
{
#ifdef _WIN32
	return _wfopen(thePath.c_str(), theWrite ? L"wb" : L"rb");
#else
	return std::fopen(thePath.c_str(), theWrite ? "wb" : "rb");
#endif
}

ReadResult ReadFile(const fs::path& thePath, std::string& theBytes, PlantStarSave::Counters& theCounters)
{
	FILE* aFile = OpenFile(thePath, false);
	if (!aFile)
	{
		const int anError = errno;
		if (anError == ENOENT)
			return ReadResult::Missing;
		PvzpLogLn("Plant star save: open failed (errno {})", anError);
		return ReadResult::IoError;
	}
	char aBuffer[4096];
	while (const auto aRead = std::fread(aBuffer, 1, sizeof(aBuffer), aFile))
		theBytes.append(aBuffer, aRead);
	const bool aReadOk = !std::ferror(aFile);
	const bool aCloseOk = std::fclose(aFile) == 0;
	if (!aReadOk || !aCloseOk)
	{
		PvzpLogLn("Plant star save: file read failed");
		return ReadResult::IoError;
	}
	const auto aResult = SaveReader(theBytes).Read(theCounters);
	if (aResult == ReadResult::Unsupported)
		PvzpLogLn("Plant star save: unsupported newer schema_version");
	return aResult;
}

bool SyncFile(FILE* theFile)
{
#ifdef _WIN32
	const auto aHandle = reinterpret_cast<HANDLE>(_get_osfhandle(_fileno(theFile)));
	return aHandle != INVALID_HANDLE_VALUE && FlushFileBuffers(aHandle);
#else
	return fsync(fileno(theFile)) == 0;
#endif
}

bool ReplaceFileDurably(const fs::path& theTemporary, const fs::path& theTarget)
{
#ifdef _WIN32
	DWORD anError = ERROR_SUCCESS;
	constexpr int kAttempts = 5;
	for (int i = 0; i < kAttempts; ++i)
	{
		if (MoveFileExW(theTemporary.c_str(), theTarget.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
			return true;
		anError = GetLastError();
		if (anError != ERROR_SHARING_VIOLATION && anError != ERROR_ACCESS_DENIED)
			break;
		if (i + 1 < kAttempts)
			Sleep(5);
	}
	PvzpLogLn("Plant star save: replacement failed (Windows error {})", anError);
	return false;
#else
	if (rename(theTemporary.c_str(), theTarget.c_str()) != 0)
	{
		PvzpLogLn("Plant star save: replacement failed (errno {})", errno);
		return false;
	}
	const int aDirectory = open(theTarget.parent_path().c_str(), O_RDONLY | O_DIRECTORY);
	if (aDirectory < 0)
	{
		PvzpLogLn("Plant star save: directory open failed (errno {})", errno);
		return false;
	}
	const bool aSynced = fsync(aDirectory) == 0;
	const bool aClosed = close(aDirectory) == 0;
	if (!aSynced || !aClosed)
		PvzpLogLn("Plant star save: directory sync or close failed");
	return aSynced && aClosed;
#endif
}

bool WriteFile(const fs::path& theTarget, std::string_view theBytes)
{
	const auto aTemporary = WithSuffix(theTarget, ".tmp");
	FILE* aFile = OpenFile(aTemporary, true);
	if (!aFile)
	{
		PvzpLogLn("Plant star save: temporary file open failed (errno {})", errno);
		return false;
	}
	const bool aSynced = std::fwrite(theBytes.data(), 1, theBytes.size(), aFile) == theBytes.size() &&
		std::fflush(aFile) == 0 && SyncFile(aFile);
	const bool aClosed = std::fclose(aFile) == 0;
	if (!aSynced || !aClosed)
	{
		PvzpLogLn("Plant star save: temporary file write, sync or close failed");
		return false;
	}
	return ReplaceFileDurably(aTemporary, theTarget);
}

bool IsBlocked(ReadResult theResult)
{
	return theResult == ReadResult::IoError || theResult == ReadResult::Unsupported;
}

std::string Serialize(const PlantStarSave::Counters& theCounters)
{
	std::string aJson = "{\"schema_version\":1,\"counters\":{";
	bool aFirstPlant = true;
	for (const auto& [aPlant, aStats] : theCounters)
	{
		if (!aFirstPlant)
			aJson += ',';
		aFirstPlant = false;
		aJson += "\"" + aPlant + "\":{";
		bool aFirstStat = true;
		for (const auto& [aStat, aValue] : aStats)
		{
			if (!aFirstStat)
				aJson += ',';
			aFirstStat = false;
			aJson += "\"" + aStat + "\":" + std::to_string(aValue);
		}
		aJson += '}';
	}
	return aJson + "}}\n";
}
}

void PlantStarSave::Load(const fs::path& thePath)
{
	if (mPath == thePath)
		return;
	mPath = thePath;
	mWritable = false;
	mDirty = false;
	mCounters.clear();

	std::string aBytes;
	Counters aCounters;
	const auto aMainResult = ReadFile(mPath, aBytes, aCounters);
	if (IsBlocked(aMainResult))
		return;
	if (aMainResult == ReadResult::Valid)
	{
		mCounters.swap(aCounters);
		mWritable = true;
		for (const auto* aSuffix : {".tmp", ".bak.tmp"})
		{
			std::error_code anError;
			fs::remove(WithSuffix(mPath, aSuffix), anError);
			if (anError)
				PvzpLogLn("Plant star save: temporary file cleanup failed ({})", anError.message());
		}
		return;
	}

	aBytes.clear();
	aCounters.clear();
	const auto aBackupResult = ReadFile(WithSuffix(mPath, ".bak"), aBytes, aCounters);
	if (IsBlocked(aBackupResult))
		return;
	mWritable = true;
	if (aBackupResult == ReadResult::Valid)
	{
		mCounters.swap(aCounters);
		// Retry the repair at the next checkpoint if this write fails.
		mDirty = !WriteFile(mPath, aBytes);
	}
}

void PlantStarSave::Save()
{
	if (!mDirty || !mWritable)
		return;
	std::error_code anError;
	fs::create_directories(mPath.parent_path(), anError);
	if (anError)
	{
		PvzpLogLn("Plant star save: cannot create userdata directory ({})", anError.message());
		return;
	}

	std::string aBytes;
	Counters aCounters;
	const auto aMainResult = ReadFile(mPath, aBytes, aCounters);
	if (IsBlocked(aMainResult))
		return;
	const auto aBackupPath = WithSuffix(mPath, ".bak");
	std::string aBackupBytes;
	Counters aBackupCounters;
	if (IsBlocked(ReadFile(aBackupPath, aBackupBytes, aBackupCounters)))
		return;
	if (aMainResult == ReadResult::Valid && !WriteFile(aBackupPath, aBytes))
		return;
	if (WriteFile(mPath, Serialize(mCounters)))
		mDirty = false;
}

void PlantStarSave::RecordSunflowerSun()
{
	if (!mWritable)
		return;
	auto& aSun = mCounters["sunflower"]["sunProduced"];
	const auto anIncrement = std::min<int64_t>(25, std::numeric_limits<int64_t>::max() - aSun);
	aSun += anIncrement;
	mDirty |= anIncrement > 0;
}

std::optional<int64_t> PlantStarSave::GetSunflowerSun() const
{
	if (!mWritable)
		return std::nullopt;
	const auto aPlant = mCounters.find("sunflower");
	if (aPlant == mCounters.end())
		return 0;
	const auto aStat = aPlant->second.find("sunProduced");
	return aStat == aPlant->second.end() ? 0 : aStat->second;
}
