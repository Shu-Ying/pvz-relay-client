#include "ActiveGameConfig.h"

#include <algorithm>
#include <memory>
#include <utility>

namespace ActiveGameConfig
{
#ifdef PVZ_RELAY_ONLINE
struct ParsedGameConfig;
extern "C" int pvz_score_threshold(const ParsedGameConfig*, std::uint32_t, std::uint32_t);
extern "C" ParsedGameConfig* pvz_game_config_open(const void*, std::size_t, const char*);
extern "C" void pvz_game_config_free(ParsedGameConfig*);
extern "C" std::uint8_t pvz_game_config_element_resistance_enabled(const ParsedGameConfig*, std::uint8_t);
extern "C" std::uint8_t pvz_game_config_day_waterways(const ParsedGameConfig*, std::uint8_t*);
extern "C" double pvz_game_config_number(const ParsedGameConfig*, const char*, std::size_t, double, double, double, std::uint8_t);
#endif

namespace
{
#ifdef PVZ_RELAY_ONLINE
std::unique_ptr<ParsedGameConfig, decltype(&pvz_game_config_free)> gConfig{nullptr, pvz_game_config_free};
#endif
std::string gJson;
std::string gHash;
std::uint64_t gRevision = 0;

double Read(std::string_view path, double fallback, double minimum, double maximum, std::uint8_t kind)
{
#ifdef PVZ_RELAY_ONLINE
	return pvz_game_config_number(gConfig.get(), path.data(), path.size(), fallback, minimum, maximum, kind);
#else
	(void)path; (void)minimum; (void)maximum; (void)kind;
	return fallback;
#endif
}
}

bool Set(std::string json, std::string_view hash)
{
	if (hash == gHash && json == gJson && !gHash.empty())
		return true;
	if (json.size() > MaxBytes || hash.size() != 64)
		return false;
#ifdef PVZ_RELAY_ONLINE
	const std::string expected(hash);
	decltype(gConfig) parsed(pvz_game_config_open(json.data(), json.size(), expected.c_str()), pvz_game_config_free);
	if (!parsed)
		return false;
	gConfig = std::move(parsed);
#else
	if (json != "{}" || hash != "44136fa355b3678a1146ad16f7e8649e94fb4fc21fe77e8310c060f61caaff8a")
		return false;
#endif
	gJson = std::move(json);
	gHash = hash;
	++gRevision;
	return true;
}

void Reset()
{
	if (gHash.empty())
		return;
	++gRevision;
#ifdef PVZ_RELAY_ONLINE
	gConfig.reset();
#endif
	gJson.clear();
	gHash.clear();
}

std::uint64_t Revision() { return gRevision; }
bool HasOverrides() { return !gJson.empty() && gJson != "{}"; }

std::string LanHostRequest()
{
	if (gJson.empty() || gJson == "{}")
		return {};
	std::string request = "GAMECFG " + gHash + " " + std::to_string(gJson.size()) + '\n';
	constexpr std::string_view digits = "0123456789abcdef";
	for (std::size_t offset = 0; offset < gJson.size(); offset += 480)
	{
		request += "GAMECFG_DATA ";
		for (unsigned char byte : std::string_view(gJson).substr(offset, 480))
		{
			request += digits[byte >> 4];
			request += digits[byte & 15];
		}
		request += '\n';
	}
	return request;
}

bool ElementResistanceEnabled(int difficulty)
{
#ifdef PVZ_RELAY_ONLINE
	return difficulty >= 0 && difficulty < 4 &&
		pvz_game_config_element_resistance_enabled(gConfig.get(), static_cast<std::uint8_t>(difficulty)) != 0;
#else
	return difficulty == 2 || difficulty == 3;
#endif
}

int ScoreThreshold(int stage, std::uint32_t drops)
{
#ifdef PVZ_RELAY_ONLINE
	if (gConfig)
		return pvz_score_threshold(gConfig.get(), stage, drops);
#endif
	// Offline sandbox defaults mirror the shipped configuration.
	static constexpr int steps[][9] = {
		{1,1,2,2,4,4,6,8,10}, {4,6,8,10}, {6,8,10}, {10}
	};
	return stage >= 1 && stage <= 4 && drops < 9 && steps[stage-1][drops] > 0
		? steps[stage-1][drops] : 10;
}

int Int(std::string_view path, int fallback, int minimum, int maximum)
{
	return static_cast<int>(Read(path, fallback, minimum, maximum, 0));
}

std::int64_t Counter(std::string_view path, std::int64_t fallback)
{
	return static_cast<std::int64_t>(Read(path, static_cast<double>(fallback), 1, 1'000'000'000'000.0, 0));
}

double Number(std::string_view path, double fallback, double minimum, double maximum)
{
	return Read(path, fallback, minimum, maximum, 1);
}

bool Flag(std::string_view path, bool fallback)
{
	return Read(path, fallback, 0, 1, 2) != 0;
}

bool DayWaterways(std::uint8_t (&cells)[5][9])
{
#ifdef PVZ_RELAY_ONLINE
	return pvz_game_config_day_waterways(gConfig.get(), &cells[0][0]) != 0;
#else
	(void)cells;
	return false;
#endif
}

std::vector<std::string> BossMutatorHijackPool()
{
	std::vector<std::string> result;
	if (!gJson.empty())
	{
		const auto bossPos = gJson.find("\"boss_zomboss\"");
		const auto hijackPos = bossPos != std::string::npos ? gJson.find("\"mutatorHijack\"", bossPos) : std::string::npos;
		const auto poolPos = hijackPos != std::string::npos ? gJson.find("\"pool\"", hijackPos) : std::string::npos;
		const auto arrStart = poolPos != std::string::npos ? gJson.find('[', poolPos) : std::string::npos;
		const auto arrEnd = arrStart != std::string::npos ? gJson.find(']', arrStart) : std::string::npos;
		if (arrStart != std::string::npos && arrEnd != std::string::npos && arrEnd > arrStart)
		{
			std::size_t pos = arrStart + 1;
			while (pos < arrEnd)
			{
				const auto q1 = gJson.find('"', pos);
				if (q1 == std::string::npos || q1 >= arrEnd)
					break;
				const auto q2 = gJson.find('"', q1 + 1);
				if (q2 == std::string::npos || q2 >= arrEnd)
					break;
				auto item = gJson.substr(q1 + 1, q2 - q1 - 1);
				if (!item.empty() && item != "-" && item != "acid_rain" && item != "snow_skating")
					result.push_back(std::move(item));
				pos = q2 + 1;
			}
		}
	}
	if (result.empty())
		result = {"lightning_night", "blind_box"};
	return result;
}

}
