#include "RelayQuickChatStore.h"
#include "../../PvzpLib/PvzpDebug.h"
#include "SexyAppFramework/Common.h"
#include "SexyAppFramework/FileSystem.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cstdio>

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

enum class ReadResult
{
	Valid,
	Missing,
	Corrupt,
	Unsupported,
	IoError
};

fs::path WithSuffix(const fs::path& thePath, std::string_view theSuffix)
{
	auto name = thePath.native();
	name.append(fs::path(theSuffix).native());
	return fs::path(std::move(name));
}

bool IsBlocked(ReadResult result)
{
	return result == ReadResult::Unsupported || result == ReadResult::IoError;
}

ReadResult ParseQuickChatJson(std::string_view text, std::int64_t& outUpdatedAt, std::vector<std::string>& outItems)
{
	outUpdatedAt = 0;
	outItems.clear();

	bool hasSchema = false;
	bool hasUpdatedAt = false;
	bool hasItems = false;
	bool unsupported = false;
	std::int64_t schemaVersion = 0;

	RelayCloudSave::Detail::JsonReader r(text);
	const bool parsed = r.Object([&](std::string_view key)
	{
		if (key == "schema_version")
		{
			if (hasSchema || !r.Int64(schemaVersion))
				return false;
			hasSchema = true;
			if (schemaVersion > RelayQuickChatStore::kSchemaVersion)
			{
				unsupported = true;
				return false;
			}
			return schemaVersion >= 1;
		}
		if (key == "updated_at")
		{
			if (hasUpdatedAt || !r.Int64(outUpdatedAt))
				return false;
			hasUpdatedAt = true;
			if (outUpdatedAt < 0)
				outUpdatedAt = 0;
			return true;
		}
		if (key == "items")
		{
			if (hasItems)
				return false;
			hasItems = true;
			outItems.clear();
			return r.Array([&]()
			{
				std::string entry;
				if (!r.String(entry))
					return false;
				outItems.push_back(std::move(entry));
				return true;
			});
		}
		return r.SkipValue();
	});

	if (unsupported)
		return ReadResult::Unsupported;
	if (!parsed || !r.Eof() || !hasSchema || !hasItems)
		return ReadResult::Corrupt;
	return ReadResult::Valid;
}

ReadResult ReadQuickChatFile(const fs::path& thePath, std::string& outBytes, std::int64_t& outUpdatedAt, std::vector<std::string>& outItems)
{
	outBytes.clear();
	std::error_code ec;
	if (!fs::exists(thePath, ec))
		return ec ? ReadResult::IoError : ReadResult::Missing;
#ifdef _WIN32
	FILE* file = nullptr;
	if (_wfopen_s(&file, thePath.c_str(), L"rb") != 0 || !file)
		return errno == ENOENT ? ReadResult::Missing : ReadResult::IoError;
#else
	FILE* file = std::fopen(thePath.c_str(), "rb");
	if (!file)
		return errno == ENOENT ? ReadResult::Missing : ReadResult::IoError;
#endif
	std::array<char, 4096> chunk{};
	while (const std::size_t n = std::fread(chunk.data(), 1, chunk.size(), file))
		outBytes.append(chunk.data(), n);
	const bool ok = std::ferror(file) == 0;
	std::fclose(file);
	if (!ok)
		return ReadResult::IoError;
	return ParseQuickChatJson(outBytes, outUpdatedAt, outItems);
}

bool WriteBytesAtomic(const fs::path& thePath, std::string_view theBytes)
{
	const auto tempPath = WithSuffix(thePath, ".tmp");
#ifdef _WIN32
	FILE* file = nullptr;
	if (_wfopen_s(&file, tempPath.c_str(), L"wb") != 0 || !file)
		return false;
#else
	FILE* file = std::fopen(tempPath.c_str(), "wb");
	if (!file)
		return false;
#endif
	const std::size_t written = std::fwrite(theBytes.data(), 1, theBytes.size(), file);
	const bool flushOk = std::fflush(file) == 0;
#ifdef _WIN32
	const bool syncOk = _commit(_fileno(file)) == 0;
#else
	const bool syncOk = fsync(fileno(file)) == 0;
#endif
	const bool closeOk = std::fclose(file) == 0;
	if (written != theBytes.size() || !flushOk || !syncOk || !closeOk)
	{
		std::error_code ec;
		fs::remove(tempPath, ec);
		return false;
	}
	std::error_code ec;
	fs::rename(tempPath, thePath, ec);
	if (ec)
	{
		fs::remove(tempPath, ec);
		return false;
	}
	return true;
}

std::string SerializeQuickChatJson(std::int64_t updatedAt, const std::vector<std::string>& items)
{
	std::string out = "{\n  \"schema_version\": ";
	out += std::to_string(RelayQuickChatStore::kSchemaVersion);
	out += ",\n  \"updated_at\": ";
	out += std::to_string(updatedAt);
	out += ",\n  \"items\": [";
	for (std::size_t i = 0; i < items.size(); ++i)
	{
		if (i > 0)
			out += ", ";
		RelayCloudSave::Detail::AppendJsonString(out, items[i]);
	}
	out += "]\n}\n";
	return out;
}
} // namespace

RelayQuickChatStore& RelayQuickChatStore::Global()
{
	static RelayQuickChatStore sInstance;
	return sInstance;
}

RelayQuickChatStore::RelayQuickChatStore()
	: mItems(DefaultItemList())
{
}

std::vector<std::string> RelayQuickChatStore::DefaultItemList()
{
	std::vector<std::string> out;
	out.reserve(kDefaultItems.size());
	for (std::string_view item : kDefaultItems)
		out.emplace_back(item);
	return out;
}

void RelayQuickChatStore::ResetForTest()
{
	mPath.clear();
	mItems = DefaultItemList();
	mUpdatedAt = 0;
	mChangeSeq = 0;
	mLoaded = false;
	mWritable = true;
}

void RelayQuickChatStore::EnsureLoaded()
{
	if (Sexy::GetAppDataFolder().empty())
	{
		if (!mLoaded)
		{
			mItems = DefaultItemList();
			mUpdatedAt = 0;
			mWritable = true;
		}
		return;
	}
	const fs::path resolved = Sexy::PathFromU8(Sexy::GetAppDataPath("userdata/relay-quick-chat.json"));
	if (!mLoaded || mPath != resolved)
		Load(resolved);
}

void RelayQuickChatStore::Load(const fs::path& thePath)
{
	if (mLoaded && mPath == thePath)
		return;
	mPath = thePath;
	mLoaded = true;
	mWritable = false;
	mUpdatedAt = 0;
	mItems = DefaultItemList();

	std::string bytes;
	std::int64_t ts = 0;
	std::vector<std::string> loaded;
	const auto mainRes = ReadQuickChatFile(mPath, bytes, ts, loaded);
	if (IsBlocked(mainRes))
		return;

	if (mainRes == ReadResult::Missing)
	{
		mWritable = true;
		mUpdatedAt = 0;
		mItems = DefaultItemList();
		return;
	}

	if (mainRes == ReadResult::Valid)
	{
		mWritable = true;
		mUpdatedAt = ts;
		mItems = (ts == 0 && loaded.empty()) ? DefaultItemList() : SanitizeList(loaded);
		for (const char* suffix : {".tmp", ".bak.tmp"})
		{
			std::error_code ec;
			fs::remove(WithSuffix(mPath, suffix), ec);
		}
		return;
	}

	// Main file corrupt: try .bak fallback
	bytes.clear();
	ts = 0;
	loaded.clear();
	const auto bakRes = ReadQuickChatFile(WithSuffix(mPath, ".bak"), bytes, ts, loaded);
	if (IsBlocked(bakRes))
		return;

	mWritable = true;
	if (bakRes == ReadResult::Valid)
	{
		mUpdatedAt = ts;
		mItems = (ts == 0 && loaded.empty()) ? DefaultItemList() : SanitizeList(loaded);
		WriteBytesAtomic(mPath, bytes);
	}
	else
	{
		mUpdatedAt = 0;
		mItems = DefaultItemList();
	}
}

std::size_t RelayQuickChatStore::CountCodePoints(std::string_view text)
{
	std::size_t count = 0;
	std::size_t pos = 0;
	char32_t ch = 0;
	while (pos < text.size())
	{
		const std::size_t start = pos;
		if (!Sexy::UTF8DecodeNext(text, pos, ch) || pos == start)
			break;
		++count;
	}
	return count;
}

std::string RelayQuickChatStore::SanitizePhrase(std::string_view input, bool* outTruncated)
{
	if (outTruncated)
		*outTruncated = false;

	// Strip \r, \n, and control characters < 0x20 (convert \t to space), validate UTF-8
	std::string cleaned;
	cleaned.reserve(input.size());
	std::size_t pos = 0;
	while (pos < input.size())
	{
		const std::size_t start = pos;
		char32_t cp = 0;
		if (!Sexy::UTF8DecodeNext(input, pos, cp) || pos == start)
		{
			++pos;
			continue;
		}
		if (cp > 0x10FFFFu || (cp >= 0xD800u && cp <= 0xDFFFu))
			continue;
		if (cp == '\t')
		{
			cleaned.push_back(' ');
			continue;
		}
		if (cp < 0x20u || cp == 0x7Fu)
			continue;
		cleaned.append(input.data() + start, pos - start);
	}

	// Trim leading & trailing ASCII whitespace
	std::size_t begin = 0;
	while (begin < cleaned.size() && (cleaned[begin] == ' ' || cleaned[begin] == '\t'))
		++begin;
	std::size_t end = cleaned.size();
	while (end > begin && (cleaned[end - 1] == ' ' || cleaned[end - 1] == '\t'))
		--end;
	if (begin >= end)
		return {};

	const std::string_view trimmed(cleaned.data() + begin, end - begin);

	// Enforce max kMaxCodePoints UTF-8 code points
	std::size_t cpCount = 0;
	std::size_t cut = 0;
	std::size_t cursor = 0;
	while (cursor < trimmed.size())
	{
		const std::size_t start = cursor;
		char32_t cp = 0;
		if (!Sexy::UTF8DecodeNext(trimmed, cursor, cp) || cursor == start)
			break;
		if (cpCount >= kMaxCodePoints)
		{
			if (outTruncated)
				*outTruncated = true;
			break;
		}
		++cpCount;
		cut = cursor;
	}

	std::string result(trimmed.data(), cut);
	// Re-trim trailing space in case truncation landed on a space
	while (!result.empty() && result.back() == ' ')
		result.pop_back();
	return result;
}

std::vector<std::string> RelayQuickChatStore::SanitizeList(const std::vector<std::string>& raw)
{
	std::vector<std::string> out;
	out.reserve((std::min)(raw.size(), kMaxItems));
	for (const auto& entry : raw)
	{
		if (out.size() >= kMaxItems)
			break;
		std::string clean = SanitizePhrase(entry);
		if (!clean.empty())
			out.push_back(std::move(clean));
	}
	return out;
}

std::int64_t RelayQuickChatStore::NextTimestamp(std::int64_t nowMs) const
{
	if (nowMs <= 0)
	{
		nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(
			std::chrono::system_clock::now().time_since_epoch()).count();
	}
	if (nowMs < 1)
		nowMs = 1;
	return (std::max)(nowMs, mUpdatedAt + 1);
}

bool RelayQuickChatStore::WriteState()
{
	if (mPath.empty())
		return true; // In-memory only if no AppData path yet
	std::error_code ec;
	if (!mPath.parent_path().empty())
	{
		fs::create_directories(mPath.parent_path(), ec);
		if (ec)
		{
			PvzpLogLn("Quick chat save: cannot create userdata directory ({})", ec.message());
			return false;
		}
	}

	std::string existingBytes;
	std::int64_t existingTs = 0;
	std::vector<std::string> existingItems;
	const auto mainRes = ReadQuickChatFile(mPath, existingBytes, existingTs, existingItems);
	if (IsBlocked(mainRes))
		return false;

	const auto bakPath = WithSuffix(mPath, ".bak");
	std::string bakBytes;
	std::int64_t bakTs = 0;
	std::vector<std::string> bakItems;
	if (IsBlocked(ReadQuickChatFile(bakPath, bakBytes, bakTs, bakItems)))
		return false;

	if (mainRes == ReadResult::Valid && !WriteBytesAtomic(bakPath, existingBytes))
		return false;
	return WriteBytesAtomic(mPath, SerializeQuickChatJson(mUpdatedAt, mItems));
}

RelayQuickChatStore::MutateResult RelayQuickChatStore::Add(std::string_view text, std::int64_t nowMs)
{
	if (!mWritable)
		return MutateResult::NotWritable;
	if (mItems.size() >= kMaxItems)
		return MutateResult::LimitReached;
	std::string clean = SanitizePhrase(text);
	if (clean.empty())
		return MutateResult::Empty;

	auto prevItems = mItems;
	const auto prevTs = mUpdatedAt;
	mItems.push_back(std::move(clean));
	mUpdatedAt = NextTimestamp(nowMs);
	if (!WriteState())
	{
		mItems = std::move(prevItems);
		mUpdatedAt = prevTs;
		return MutateResult::IoError;
	}
	++mChangeSeq;
	return MutateResult::Ok;
}

RelayQuickChatStore::MutateResult RelayQuickChatStore::Edit(std::size_t index, std::string_view text, std::int64_t nowMs)
{
	if (!mWritable)
		return MutateResult::NotWritable;
	if (index >= mItems.size())
		return MutateResult::InvalidIndex;
	std::string clean = SanitizePhrase(text);
	if (clean.empty())
		return MutateResult::Empty;

	auto prevItems = mItems;
	const auto prevTs = mUpdatedAt;
	mItems[index] = std::move(clean);
	mUpdatedAt = NextTimestamp(nowMs);
	if (!WriteState())
	{
		mItems = std::move(prevItems);
		mUpdatedAt = prevTs;
		return MutateResult::IoError;
	}
	++mChangeSeq;
	return MutateResult::Ok;
}

RelayQuickChatStore::MutateResult RelayQuickChatStore::Remove(std::size_t index, std::int64_t nowMs)
{
	if (!mWritable)
		return MutateResult::NotWritable;
	if (index >= mItems.size())
		return MutateResult::InvalidIndex;

	auto prevItems = mItems;
	const auto prevTs = mUpdatedAt;
	mItems.erase(mItems.begin() + static_cast<std::ptrdiff_t>(index));
	mUpdatedAt = NextTimestamp(nowMs);
	if (!WriteState())
	{
		mItems = std::move(prevItems);
		mUpdatedAt = prevTs;
		return MutateResult::IoError;
	}
	++mChangeSeq;
	return MutateResult::Ok;
}

RelayQuickChatStore::MutateResult RelayQuickChatStore::RestoreDefaults(std::int64_t nowMs)
{
	if (!mWritable)
		return MutateResult::NotWritable;

	auto prevItems = mItems;
	const auto prevTs = mUpdatedAt;
	mItems = DefaultItemList();
	mUpdatedAt = NextTimestamp(nowMs);
	if (!WriteState())
	{
		mItems = std::move(prevItems);
		mUpdatedAt = prevTs;
		return MutateResult::IoError;
	}
	++mChangeSeq;
	return MutateResult::Ok;
}

RelayCloudSave::QuickChatData RelayQuickChatStore::ExportForSync() const
{
	if (mUpdatedAt <= 0)
		return {0, {}};
	return {mUpdatedAt, mItems};
}

bool RelayQuickChatStore::MergeFromRemote(const std::optional<RelayCloudSave::QuickChatData>& remote)
{
	if (!mWritable || !remote.has_value())
		return false;
	if (remote->updatedAt <= mUpdatedAt)
		return false;

	auto prevItems = mItems;
	const auto prevTs = mUpdatedAt;
	mItems = SanitizeList(remote->items);
	mUpdatedAt = remote->updatedAt;
	if (!WriteState())
	{
		mItems = std::move(prevItems);
		mUpdatedAt = prevTs;
		return false;
	}
	return true;
}
