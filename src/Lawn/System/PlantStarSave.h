#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>

class PlantStarSave
{
public:
	using Counters = std::map<std::string, std::map<std::string, int64_t>>;
	static constexpr int64_t SunflowerThresholds[] = {100000, 1000000, 1000000000};

	void Load(const std::filesystem::path& thePath);
	void Save();
	void RecordSunflowerSun();
	std::optional<int64_t> GetSunflowerSun() const;

private:
	std::filesystem::path mPath;
	Counters mCounters;
	bool mWritable = false;
	bool mDirty = false;
};
