#pragma once

#include "RelayCloudSaveJson.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

class RelayQuickChatStore
{
public:
	static constexpr int kSchemaVersion = 1;
	static constexpr std::size_t kMaxItems = 16;
	static constexpr std::size_t kMaxCodePoints = 32;
	static constexpr std::array<std::string_view, 6> kDefaultItems = {
		"缺阳光！",
		"求赠卡",
		"小心这路！",
		"等我一下",
		"准备催波",
		"干得漂亮"
	};

	enum class MutateResult : std::uint8_t
	{
		Ok,
		Empty,
		LimitReached,
		InvalidIndex,
		NotWritable,
		IoError
	};

	static RelayQuickChatStore& Global();

	RelayQuickChatStore();

	void Load(const std::filesystem::path& thePath);
	void EnsureLoaded();
	void ResetForTest();

	bool IsWritable() const { return mWritable; }
	std::int64_t UpdatedAt() const { return mUpdatedAt; }
	std::uint64_t ChangeSeq() const { return mChangeSeq; }
	const std::vector<std::string>& Items() const { return mItems; }

	static std::size_t CountCodePoints(std::string_view text);
	static std::string SanitizePhrase(std::string_view input, bool* outTruncated = nullptr);
	static std::vector<std::string> SanitizeList(const std::vector<std::string>& raw);

	MutateResult Add(std::string_view text, std::int64_t nowMs = 0);
	MutateResult Edit(std::size_t index, std::string_view text, std::int64_t nowMs = 0);
	MutateResult Remove(std::size_t index, std::int64_t nowMs = 0);
	MutateResult RestoreDefaults(std::int64_t nowMs = 0);

	RelayCloudSave::QuickChatData ExportForSync() const;
	bool MergeFromRemote(const std::optional<RelayCloudSave::QuickChatData>& remote);

private:
	static std::vector<std::string> DefaultItemList();
	std::int64_t NextTimestamp(std::int64_t nowMs) const;
	bool WriteState();

	std::filesystem::path mPath;
	std::vector<std::string> mItems;
	std::int64_t mUpdatedAt = 0;
	std::uint64_t mChangeSeq = 0;
	bool mLoaded = false;
	bool mWritable = true;
};
