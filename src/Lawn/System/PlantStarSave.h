#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>

class PlantStarSave
{
public:
	using Counters = std::map<std::string, std::map<std::string, int64_t>>;
	using CoopReceipts = std::map<std::string, int64_t>;

	void Load(const std::filesystem::path& thePath);
	void Save();
	bool ToggleMaxStars();
	bool MaxStarsEnabled() const { return mMaxStarsEnabled.value_or(false); }
	void RecordStat(std::string_view thePlant, std::string_view theStat, int64_t theAmount);
	int64_t GetStat(std::string_view thePlant, std::string_view theStat) const;
	void RecordSunflowerSun();
	std::optional<int64_t> GetSunflowerSun() const;
	bool IsWritable() const { return mWritable; }
	uint64_t ChangeSeq() const { return mChangeSeq; }
	Counters ExportCounters() const;
	bool MergeCounters(const Counters& theRemote);
	bool ApplyCoopBatch(std::string_view theRoom, int64_t theBatch, const Counters& theDeltas);

private:
	bool WriteState(std::optional<bool> theMaxStarsEnabled);

	std::filesystem::path mPath;
	Counters mCounters;
	CoopReceipts mCoopReceipts;
	std::optional<bool> mMaxStarsEnabled;
	bool mWritable = false;
	bool mDirty = false;
	uint64_t mChangeSeq = 0;
};
