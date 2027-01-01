#include "RelayHexWarehouseStore.h"

#include "ActiveGameConfig.h"
#include "PlayerInfo.h"
#include "RelayCloudSaveJson.h"
#include "ScoreModeRules.h"
#include "../../LawnApp.h"
#include "../../PvzpLib/PvzpDebug.h"
#include "SexyAppFramework/Common.h"
#include "SexyAppFramework/FileSystem.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <format>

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

std::string_view QualitySuffix(RelayPerkQuality q)
{
	switch (q)
	{
	case RelayPerkQuality::Silver: return "silver";
	case RelayPerkQuality::Gold: return "gold";
	case RelayPerkQuality::Prismatic: return "prismatic";
	default: return {};
	}
}

RelayPerkQuality ParseQualitySuffix(std::string_view suffix)
{
	if (suffix == "silver") return RelayPerkQuality::Silver;
	if (suffix == "gold") return RelayPerkQuality::Gold;
	if (suffix == "prismatic") return RelayPerkQuality::Prismatic;
	return RelayPerkQuality::None;
}

bool ReadFileBytes(const fs::path& thePath, std::string& outBytes, ReadResult& outErr)
{
	outBytes.clear();
	std::error_code ec;
	if (!fs::exists(thePath, ec))
	{
		outErr = ec ? ReadResult::IoError : ReadResult::Missing;
		return false;
	}
#ifdef _WIN32
	FILE* file = nullptr;
	if (_wfopen_s(&file, thePath.c_str(), L"rb") != 0 || !file)
	{
		outErr = errno == ENOENT ? ReadResult::Missing : ReadResult::IoError;
		return false;
	}
#else
	FILE* file = std::fopen(thePath.c_str(), "rb");
	if (!file)
	{
		outErr = errno == ENOENT ? ReadResult::Missing : ReadResult::IoError;
		return false;
	}
#endif
	std::array<char, 4096> chunk{};
	while (const std::size_t n = std::fread(chunk.data(), 1, chunk.size(), file))
		outBytes.append(chunk.data(), n);
	const bool ok = std::ferror(file) == 0;
	std::fclose(file);
	if (!ok)
	{
		outErr = ReadResult::IoError;
		return false;
	}
	outErr = ReadResult::Valid;
	return true;
}

bool WriteBytesAtomic(const fs::path& thePath, std::string_view theBytes)
{
	std::error_code ec;
	if (!thePath.parent_path().empty())
	{
		fs::create_directories(thePath.parent_path(), ec);
		if (ec)
			return false;
	}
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
		fs::remove(tempPath, ec);
		return false;
	}
	fs::rename(tempPath, thePath, ec);
	if (ec)
	{
		fs::remove(tempPath, ec);
		return false;
	}
	return true;
}

struct ParsedWarehouseData
{
	std::int64_t updatedAt = 0;
	std::string modeScope{RelayHexWarehouseStore::kDefaultModeScope};
	int pityGold = 0;
	int pityPrismatic = 0;
	int unlockedSlots = 2;
	bool enabledForPve = true;
	std::vector<std::string> equippedIds;
	std::map<std::string, int, std::less<>> inventory;
};

ReadResult ParseWarehouseJson(std::string_view text, ParsedWarehouseData& out)
{
	out = {};
	bool hasSchema = false;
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
			if (schemaVersion > RelayHexWarehouseStore::kSchemaVersion)
			{
				unsupported = true;
				return false;
			}
			return schemaVersion >= 1;
		}
		if (key == "updated_at")
		{
			if (!r.Int64(out.updatedAt))
				return false;
			if (out.updatedAt < 0)
				out.updatedAt = 0;
			return true;
		}
		if (key == "mode_scope")
			return r.String(out.modeScope);
		if (key == "pity_gold")
			return r.Int(out.pityGold);
		if (key == "pity_prismatic")
			return r.Int(out.pityPrismatic);
		if (key == "unlocked_slots")
			return r.Int(out.unlockedSlots);
		if (key == "enabled_for_pve")
			return r.Bool(out.enabledForPve);
		if (key == "equipped_ids")
		{
			out.equippedIds.clear();
			return r.Array([&]()
			{
				std::string id;
				if (!r.String(id))
					return false;
				out.equippedIds.push_back(std::move(id));
				return true;
			});
		}
		if (key == "inventory")
		{
			out.inventory.clear();
			return r.Object([&](std::string_view itemKey)
			{
				int charges = 0;
				if (!r.Int(charges))
					return false;
				if (charges > 0)
					out.inventory[std::string(itemKey)] = charges;
				return true;
			});
		}
		return r.SkipValue();
	});

	if (unsupported)
		return ReadResult::Unsupported;
	if (!parsed || !r.Eof() || !hasSchema)
		return ReadResult::Corrupt;
	return ReadResult::Valid;
}

ReadResult ReadWarehouseFile(const fs::path& thePath, std::string& outBytes, ParsedWarehouseData& outData)
{
	ReadResult err = ReadResult::Valid;
	if (!ReadFileBytes(thePath, outBytes, err))
		return err;
	return ParseWarehouseJson(outBytes, outData);
}

std::string SerializeWarehouseJson(
	std::int64_t updatedAt,
	std::string_view modeScope,
	int pityGold,
	int pityPrismatic,
	int unlockedSlots,
	bool enabledForPve,
	const std::vector<std::string>& equippedIds,
	const std::map<std::string, int, std::less<>>& inventory)
{
	std::string out = "{\n  \"schema_version\": ";
	out += std::to_string(RelayHexWarehouseStore::kSchemaVersion);
	out += ",\n  \"updated_at\": ";
	out += std::to_string(updatedAt);
	out += ",\n  \"mode_scope\": ";
	RelayCloudSave::Detail::AppendJsonString(out, modeScope);
	out += ",\n  \"pity_gold\": ";
	out += std::to_string(pityGold);
	out += ",\n  \"pity_prismatic\": ";
	out += std::to_string(pityPrismatic);
	out += ",\n  \"unlocked_slots\": ";
	out += std::to_string(unlockedSlots);
	out += ",\n  \"enabled_for_pve\": ";
	out += enabledForPve ? "true" : "false";
	out += ",\n  \"equipped_ids\": [";
	for (std::size_t i = 0; i < equippedIds.size(); ++i)
	{
		if (i > 0)
			out += ", ";
		RelayCloudSave::Detail::AppendJsonString(out, equippedIds[i]);
	}
	out += "],\n  \"inventory\": {";
	bool first = true;
	for (const auto& [id, charges] : inventory)
	{
		if (charges <= 0)
			continue;
		if (!first)
			out += ",";
		first = false;
		out += "\n    ";
		RelayCloudSave::Detail::AppendJsonString(out, id);
		out += ": ";
		out += std::to_string(charges);
	}
	if (!first)
		out += "\n  ";
	out += "}\n}\n";
	return out;
}

fs::path ProfileWarehousePath(std::uint32_t profileId)
{
	return Sexy::PathFromU8(Sexy::GetAppDataPath(
		std::format("userdata/relay-hex-warehouse-{}.json", profileId)));
}

fs::path BattleSnapshotPath(const std::string& saveFilePath)
{
	return WithSuffix(Sexy::PathFromU8(saveFilePath), ".hex.json");
}

int DefaultRng(int bound)
{
	return bound > 1 ? static_cast<int>(Sexy::Rand(bound)) : 0;
}
} // namespace

namespace RelayHexWarehouse
{
std::string MakeItemId(const RelayPerkDefinition& def, RelayPerkQuality quality)
{
	if (!def.IsCommon())
		return std::string(def.id);
	const auto suffix = QualitySuffix(quality);
	if (suffix.empty())
		return {};
	return std::string(def.id) + "#" + std::string(suffix);
}

ResolvedItem ResolveItem(std::string_view itemId)
{
	if (itemId.empty())
		return {};
	const auto hashPos = itemId.find('#');
	const std::string_view baseId = (hashPos == std::string_view::npos) ? itemId : itemId.substr(0, hashPos);
	const std::string_view suffix = (hashPos == std::string_view::npos) ? std::string_view{} : itemId.substr(hashPos + 1);

	for (const auto& def : GetRelayPerkDefinitions())
	{
		if (def.id != baseId)
			continue;
		if (def.IsCommon())
		{
			const auto q = ParseQualitySuffix(suffix);
			if (q == RelayPerkQuality::None || !def.SupportsQuality(q))
				return {};
			return {&def, q};
		}
		if (!suffix.empty())
			return {};
		const auto q = def.OfferQuality();
		if (q == RelayPerkQuality::None || !def.SupportsQuality(q))
			return {};
		return {&def, q};
	}
	return {};
}

bool IsSoloEligible(const RelayPerkDefinition& def, RelayPerkQuality quality)
{
	if (!def.SupportsQuality(quality) || !def.Enabled() || def.Weight() <= 0)
		return false;
	if (ScoreModeRules::IsScoreExclusiveHex(def.id))
		return false;
	if (def.effect == RelayPerkEffect::IceShroomGlacialEpoch)
		return false;
	if (def.effect == RelayPerkEffect::Transmutation)
		return false;
	return true;
}

bool IsSoloEligibleId(std::string_view itemId)
{
	const auto resolved = ResolveItem(itemId);
	return resolved.Valid() && IsSoloEligible(*resolved.definition, resolved.quality);
}

std::vector<std::string> GetSoloGachaPool(RelayPerkQuality quality)
{
	std::vector<std::string> out;
	if (quality == RelayPerkQuality::None)
		return out;
	for (const auto& def : GetRelayPerkDefinitions())
	{
		if (!IsSoloEligible(def, quality))
			continue;
		std::string id = MakeItemId(def, quality);
		if (!id.empty())
			out.push_back(std::move(id));
	}
	return out;
}

bool IsModeEligible(GameMode mode, bool usesRelayCombatRules)
{
	if (usesRelayCombatRules)
		return false;
	if (mode == GameMode::GAMEMODE_ADVENTURE)
		return true;
	if (LawnApp::IsCustomMinigame(mode))
		return true;
	switch (mode)
	{
	case GameMode::GAMEMODE_CHALLENGE_WAR_AND_PEAS:
	case GameMode::GAMEMODE_CHALLENGE_RAINING_SEEDS:
	case GameMode::GAMEMODE_CHALLENGE_INVISIGHOUL:
	case GameMode::GAMEMODE_CHALLENGE_SEEING_STARS:
	case GameMode::GAMEMODE_CHALLENGE_LITTLE_TROUBLE:
	case GameMode::GAMEMODE_CHALLENGE_PORTAL_COMBAT:
	case GameMode::GAMEMODE_CHALLENGE_COLUMN:
	case GameMode::GAMEMODE_CHALLENGE_BOBSLED_BONANZA:
	case GameMode::GAMEMODE_CHALLENGE_SPEED:
	case GameMode::GAMEMODE_CHALLENGE_LAST_STAND:
	case GameMode::GAMEMODE_CHALLENGE_WAR_AND_PEAS_2:
	case GameMode::GAMEMODE_CHALLENGE_POGO_PARTY:
	case GameMode::GAMEMODE_CHALLENGE_FINAL_BOSS:
	case GameMode::GAMEMODE_CHALLENGE_SUNNY_DAY:
	case GameMode::GAMEMODE_CHALLENGE_RESODDED:
	case GameMode::GAMEMODE_CHALLENGE_BIG_TIME:
	case GameMode::GAMEMODE_CHALLENGE_AIR_RAID:
	case GameMode::GAMEMODE_CHALLENGE_HIGH_GRAVITY:
	case GameMode::GAMEMODE_CHALLENGE_GRAVE_DANGER:
	case GameMode::GAMEMODE_CHALLENGE_STORMY_NIGHT:
	case GameMode::GAMEMODE_CHALLENGE_BUNGEE_BLITZ:
	case GameMode::GAMEMODE_CHALLENGE_ART_CHALLENGE_WALLNUT:
	case GameMode::GAMEMODE_CHALLENGE_ART_CHALLENGE_SUNFLOWER:
		return true;
	default:
		return false;
	}
}

bool SaveSoloBattleSnapshot(const std::string& saveFilePath, const std::vector<std::string>& activeIds)
{
	if (saveFilePath.empty())
		return false;
	const fs::path path = BattleSnapshotPath(saveFilePath);
	if (activeIds.empty())
	{
		DeleteSoloBattleSnapshot(saveFilePath);
		return true;
	}
	std::string out = "{\n  \"schema_version\": 1,\n  \"active_ids\": [";
	for (std::size_t i = 0; i < activeIds.size(); ++i)
	{
		if (i > 0)
			out += ", ";
		RelayCloudSave::Detail::AppendJsonString(out, activeIds[i]);
	}
	out += "]\n}\n";
	return WriteBytesAtomic(path, out);
}

bool LoadSoloBattleSnapshot(const std::string& saveFilePath, std::vector<std::string>& outActiveIds)
{
	outActiveIds.clear();
	if (saveFilePath.empty())
		return false;
	const fs::path path = BattleSnapshotPath(saveFilePath);
	std::string bytes;
	ReadResult err = ReadResult::Valid;
	if (!ReadFileBytes(path, bytes, err))
		return false;

	bool hasSchema = false;
	std::int64_t schemaVersion = 0;
	std::vector<std::string> parsedIds;
	RelayCloudSave::Detail::JsonReader r(bytes);
	const bool ok = r.Object([&](std::string_view key)
	{
		if (key == "schema_version")
		{
			if (hasSchema || !r.Int64(schemaVersion))
				return false;
			hasSchema = true;
			return schemaVersion == 1;
		}
		if (key == "active_ids")
		{
			parsedIds.clear();
			return r.Array([&]()
			{
				std::string id;
				if (!r.String(id))
					return false;
				if (IsSoloEligibleId(id) && std::ranges::find(parsedIds, id) == parsedIds.end())
					parsedIds.push_back(std::move(id));
				return true;
			});
		}
		return r.SkipValue();
	});
	if (!ok || !r.Eof() || !hasSchema)
		return false;
	outActiveIds = std::move(parsedIds);
	return true;
}

void DeleteSoloBattleSnapshot(const std::string& saveFilePath)
{
	if (saveFilePath.empty())
		return;
	const fs::path path = BattleSnapshotPath(saveFilePath);
	for (const char* suffix : {"", ".tmp", ".bak"})
	{
		std::error_code ec;
		fs::remove(WithSuffix(path, suffix), ec);
	}
}

void DeleteProfileWarehouseFiles(std::uint32_t profileId)
{
	if (Sexy::GetAppDataFolder().empty())
		return;
	const fs::path path = ProfileWarehousePath(profileId);
	for (const char* suffix : {"", ".tmp", ".bak", ".bak.tmp"})
	{
		std::error_code ec;
		fs::remove(WithSuffix(path, suffix), ec);
	}
}
} // namespace RelayHexWarehouse

RelayHexWarehouseStore& RelayHexWarehouseStore::Global()
{
	static RelayHexWarehouseStore sInstance;
	return sInstance;
}

RelayHexWarehouseStore::RelayHexWarehouseStore()
{
	ResetToDefaults();
}

void RelayHexWarehouseStore::ResetToDefaults()
{
	mModeScope = std::string(kDefaultModeScope);
	mPityGold = 0;
	mPityPrismatic = 0;
	mUnlockedSlots = std::clamp(ActiveGameConfig::SoloHexDefaultSlots(), 1, ActiveGameConfig::SoloHexMaxSlots());
	mEnabledForPve = true;
	mEquippedIds.clear();
	mInventory.clear();
	mUpdatedAt = 0;
}

void RelayHexWarehouseStore::ResetForTest()
{
	mPath.clear();
	mProfileId = 0;
	mLoaded = false;
	mWritable = true;
	ResetToDefaults();
}

void RelayHexWarehouseStore::EnsureLoadedForProfile(std::uint32_t profileId)
{
	if (Sexy::GetAppDataFolder().empty())
	{
		if (!mLoaded || mProfileId != profileId)
		{
			mProfileId = profileId;
			mLoaded = true;
			mWritable = true;
			mPath.clear();
			ResetToDefaults();
		}
		return;
	}
	const fs::path resolved = ProfileWarehousePath(profileId);
	if (!mLoaded || mProfileId != profileId || mPath != resolved)
	{
		mProfileId = profileId;
		Load(resolved);
	}
}

void RelayHexWarehouseStore::SanitizeLoadedState()
{
	const int defSlots = ActiveGameConfig::SoloHexDefaultSlots();
	const int maxSlots = ActiveGameConfig::SoloHexMaxSlots();
	if (mModeScope.empty())
		mModeScope = std::string(kDefaultModeScope);
	mPityGold = std::max(0, mPityGold);
	mPityPrismatic = std::max(0, mPityPrismatic);
	mUnlockedSlots = std::clamp(mUnlockedSlots, defSlots, maxSlots);

	const int maxStack = ActiveGameConfig::SoloHexMaxStackCharges();
	for (auto it = mInventory.begin(); it != mInventory.end();)
	{
		if (it->second <= 0 || !RelayHexWarehouse::IsSoloEligibleId(it->first))
		{
			it = mInventory.erase(it);
		}
		else
		{
			it->second = std::min(it->second, maxStack);
			++it;
		}
	}

	std::vector<std::string> cleanEquipped;
	cleanEquipped.reserve(static_cast<std::size_t>(mUnlockedSlots));
	for (const auto& id : mEquippedIds)
	{
		if (static_cast<int>(cleanEquipped.size()) >= mUnlockedSlots)
			break;
		if (!RelayHexWarehouse::IsSoloEligibleId(id))
			continue;
		if (std::ranges::find(cleanEquipped, id) != cleanEquipped.end())
			continue;
		cleanEquipped.push_back(id);
	}
	mEquippedIds = std::move(cleanEquipped);
}

void RelayHexWarehouseStore::Load(const fs::path& thePath)
{
	if (mLoaded && mPath == thePath)
		return;
	mPath = thePath;
	mLoaded = true;
	mWritable = false;
	ResetToDefaults();

	std::string bytes;
	ParsedWarehouseData loaded;
	const auto mainRes = ReadWarehouseFile(mPath, bytes, loaded);
	if (IsBlocked(mainRes))
		return;

	if (mainRes == ReadResult::Missing)
	{
		mWritable = true;
		ResetToDefaults();
		return;
	}

	if (mainRes == ReadResult::Valid)
	{
		mWritable = true;
		mUpdatedAt = loaded.updatedAt;
		mModeScope = std::move(loaded.modeScope);
		mPityGold = loaded.pityGold;
		mPityPrismatic = loaded.pityPrismatic;
		mUnlockedSlots = loaded.unlockedSlots;
		mEnabledForPve = loaded.enabledForPve;
		mEquippedIds = std::move(loaded.equippedIds);
		mInventory = std::move(loaded.inventory);
		SanitizeLoadedState();
		for (const char* suffix : {".tmp", ".bak.tmp"})
		{
			std::error_code ec;
			fs::remove(WithSuffix(mPath, suffix), ec);
		}
		return;
	}

	// Main file corrupt: try .bak fallback
	bytes.clear();
	loaded = {};
	const auto bakRes = ReadWarehouseFile(WithSuffix(mPath, ".bak"), bytes, loaded);
	if (IsBlocked(bakRes))
		return;

	mWritable = true;
	if (bakRes == ReadResult::Valid)
	{
		mUpdatedAt = loaded.updatedAt;
		mModeScope = std::move(loaded.modeScope);
		mPityGold = loaded.pityGold;
		mPityPrismatic = loaded.pityPrismatic;
		mUnlockedSlots = loaded.unlockedSlots;
		mEnabledForPve = loaded.enabledForPve;
		mEquippedIds = std::move(loaded.equippedIds);
		mInventory = std::move(loaded.inventory);
		SanitizeLoadedState();
		WriteBytesAtomic(mPath, bytes);
	}
	else
	{
		ResetToDefaults();
	}
}

RelayHexWarehouseStore::SnapshotState RelayHexWarehouseStore::CaptureState() const
{
	return {
		mModeScope,
		mPityGold,
		mPityPrismatic,
		mUnlockedSlots,
		mEnabledForPve,
		mEquippedIds,
		mInventory,
		mUpdatedAt
	};
}

void RelayHexWarehouseStore::RestoreState(const SnapshotState& s)
{
	mModeScope = s.modeScope;
	mPityGold = s.pityGold;
	mPityPrismatic = s.pityPrismatic;
	mUnlockedSlots = s.unlockedSlots;
	mEnabledForPve = s.enabledForPve;
	mEquippedIds = s.equippedIds;
	mInventory = s.inventory;
	mUpdatedAt = s.updatedAt;
}

std::int64_t RelayHexWarehouseStore::NextTimestamp(std::int64_t nowMs) const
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

bool RelayHexWarehouseStore::WriteState()
{
	if (mPath.empty())
		return true; // In-memory mode for tests without AppData path
	std::error_code ec;
	if (!mPath.parent_path().empty())
	{
		fs::create_directories(mPath.parent_path(), ec);
		if (ec)
		{
			PvzpLogLn("Hex warehouse save: cannot create userdata directory ({})", ec.message());
			return false;
		}
	}

	std::string existingBytes;
	ParsedWarehouseData existingData;
	const auto mainRes = ReadWarehouseFile(mPath, existingBytes, existingData);
	if (IsBlocked(mainRes))
		return false;

	const auto bakPath = WithSuffix(mPath, ".bak");
	std::string bakBytes;
	ParsedWarehouseData bakData;
	if (IsBlocked(ReadWarehouseFile(bakPath, bakBytes, bakData)))
		return false;

	if (mainRes == ReadResult::Valid && !WriteBytesAtomic(bakPath, existingBytes))
		return false;

	const std::string payload = SerializeWarehouseJson(
		mUpdatedAt, mModeScope, mPityGold, mPityPrismatic,
		mUnlockedSlots, mEnabledForPve, mEquippedIds, mInventory);
	return WriteBytesAtomic(mPath, payload);
}

int RelayHexWarehouseStore::RemainingCharges(std::string_view itemId) const
{
	const auto it = mInventory.find(itemId);
	return it != mInventory.end() ? std::max(0, it->second) : 0;
}

bool RelayHexWarehouseStore::IsEquipped(std::string_view itemId) const
{
	return std::ranges::find(mEquippedIds, itemId) != mEquippedIds.end();
}

int RelayHexWarehouseStore::ActiveEquippedCount() const
{
	int count = 0;
	const int limit = std::min<int>(mUnlockedSlots, static_cast<int>(mEquippedIds.size()));
	for (int i = 0; i < limit; ++i)
	{
		if (RemainingCharges(mEquippedIds[static_cast<std::size_t>(i)]) > 0)
			++count;
	}
	return count;
}

std::vector<std::string> RelayHexWarehouseStore::PreviewActiveIdsForBattle() const
{
	std::vector<std::string> out;
	if (!mEnabledForPve)
		return out;
	const int limit = std::min<int>(mUnlockedSlots, static_cast<int>(mEquippedIds.size()));
	for (int i = 0; i < limit; ++i)
	{
		const auto& id = mEquippedIds[static_cast<std::size_t>(i)];
		if (RemainingCharges(id) > 0 && RelayHexWarehouse::IsSoloEligibleId(id))
			out.push_back(id);
	}
	return out;
}

RelayHexWarehouse::ActionResult RelayHexWarehouseStore::DrawWithCoins(
	PlayerInfo& player,
	int drawCount,
	std::vector<RelayHexWarehouse::DrawOutcome>& outOutcomes,
	RngFn rng,
	std::int64_t nowMs)
{
	using namespace RelayHexWarehouse;
	outOutcomes.clear();
	if (!mWritable)
		return ActionResult::NotWritable;
	if (drawCount != 1 && drawCount != 10)
		return ActionResult::InvalidCount;

	const int cost = drawCount == 10
		? ActiveGameConfig::SoloHexTenDrawCostUnits()
		: ActiveGameConfig::SoloHexSingleDrawCostUnits();
	if (player.mCoins < cost)
		return ActionResult::InsufficientCoins;

	if (!rng)
		rng = DefaultRng;

	const auto silverPool = GetSoloGachaPool(RelayPerkQuality::Silver);
	const auto goldPool = GetSoloGachaPool(RelayPerkQuality::Gold);
	const auto prismaticPool = GetSoloGachaPool(RelayPerkQuality::Prismatic);
	if (silverPool.empty() || goldPool.empty() || prismaticPool.empty())
		return ActionResult::InvalidItem;

	const int wSilver = ActiveGameConfig::SoloHexWeightSilver();
	const int wGold = ActiveGameConfig::SoloHexWeightGold();
	const int wPris = ActiveGameConfig::SoloHexWeightPrismatic();
	const int pityGoldEvery = ActiveGameConfig::SoloHexPityGoldEvery();
	const int pityPrisEvery = ActiveGameConfig::SoloHexPityPrismaticEvery();
	const int maxStack = ActiveGameConfig::SoloHexMaxStackCharges();

	const auto prev = CaptureState();
	const int prevCoins = player.mCoins;

	auto pickFromPool = [&](const std::vector<std::string>& pool) -> std::string
	{
		int totalWeight = 0;
		for (const auto& id : pool)
		{
			const auto res = ResolveItem(id);
			totalWeight += res.Valid() ? std::max(1, res.definition->Weight()) : 1;
		}
		int roll = rng(std::max(1, totalWeight));
		roll = std::clamp(roll, 0, std::max(0, totalWeight - 1));
		for (const auto& id : pool)
		{
			const auto res = ResolveItem(id);
			const int w = res.Valid() ? std::max(1, res.definition->Weight()) : 1;
			if (roll < w)
				return id;
			roll -= w;
		}
		return pool.front();
	};

	outOutcomes.reserve(static_cast<std::size_t>(drawCount));
	for (int i = 0; i < drawCount; ++i)
	{
		++mPityGold;
		++mPityPrismatic;

		RelayPerkQuality quality = RelayPerkQuality::Silver;
		bool triggeredPityGold = false;
		bool triggeredPityPris = false;

		if (mPityPrismatic >= pityPrisEvery)
		{
			quality = RelayPerkQuality::Prismatic;
			triggeredPityPris = true;
		}
		else if (mPityGold >= pityGoldEvery)
		{
			triggeredPityGold = true;
			const int gpTotal = wGold + wPris;
			if (gpTotal <= 0)
			{
				quality = RelayPerkQuality::Gold;
			}
			else
			{
				const int r = std::clamp(rng(gpTotal), 0, gpTotal - 1);
				quality = (r < wPris) ? RelayPerkQuality::Prismatic : RelayPerkQuality::Gold;
			}
		}
		else
		{
			const int total = wSilver + wGold + wPris;
			if (total <= 0)
			{
				quality = RelayPerkQuality::Silver;
			}
			else
			{
				const int r = std::clamp(rng(total), 0, total - 1);
				if (r < wPris)
					quality = RelayPerkQuality::Prismatic;
				else if (r < wPris + wGold)
					quality = RelayPerkQuality::Gold;
				else
					quality = RelayPerkQuality::Silver;
			}
		}

		if (quality == RelayPerkQuality::Prismatic)
		{
			mPityPrismatic = 0;
			mPityGold = 0;
		}
		else if (quality == RelayPerkQuality::Gold)
		{
			mPityGold = 0;
		}

		const auto& pool = (quality == RelayPerkQuality::Prismatic) ? prismaticPool
			: (quality == RelayPerkQuality::Gold) ? goldPool : silverPool;
		const std::string pickedId = pickFromPool(pool);
		const auto resolved = ResolveItem(pickedId);
		const int addCharges = ActiveGameConfig::SoloHexChargesPerDraw(static_cast<int>(quality));
		const int before = RemainingCharges(pickedId);
		const int after = std::min(maxStack, before + addCharges);
		mInventory[pickedId] = after;

		DrawOutcome outcome;
		outcome.itemId = pickedId;
		outcome.definition = resolved.definition;
		outcome.quality = quality;
		outcome.chargesAdded = addCharges;
		outcome.newTotalCharges = after;
		outcome.wasPityGold = triggeredPityGold;
		outcome.wasPityPrismatic = triggeredPityPris;
		outOutcomes.push_back(std::move(outcome));
	}

	mUpdatedAt = NextTimestamp(nowMs);
	player.AddCoins(-cost);
	if (!WriteState())
	{
		RestoreState(prev);
		player.mCoins = prevCoins;
		outOutcomes.clear();
		return ActionResult::IoError;
	}
	if (!mPath.empty())
		player.SaveDetails(true);
	return ActionResult::Ok;
}

RelayHexWarehouse::ActionResult RelayHexWarehouseStore::UnlockNextSlotWithCoins(
	PlayerInfo& player,
	int targetSlot,
	std::int64_t nowMs)
{
	using namespace RelayHexWarehouse;
	if (!mWritable)
		return ActionResult::NotWritable;
	const int maxSlots = ActiveGameConfig::SoloHexMaxSlots();
	if (targetSlot < 3 || targetSlot > maxSlots)
		return ActionResult::InvalidItem;
	if (mUnlockedSlots >= targetSlot)
		return ActionResult::AlreadyUnlocked;
	if (targetSlot > mUnlockedSlots + 1)
		return ActionResult::PrerequisiteLocked;

	const int cost = ActiveGameConfig::SoloHexSlotUnlockCostUnits(targetSlot);
	if (cost <= 0)
		return ActionResult::InvalidItem;
	if (player.mCoins < cost)
		return ActionResult::InsufficientCoins;

	const auto prev = CaptureState();
	const int prevCoins = player.mCoins;
	mUnlockedSlots = targetSlot;
	mUpdatedAt = NextTimestamp(nowMs);
	player.AddCoins(-cost);
	if (!WriteState())
	{
		RestoreState(prev);
		player.mCoins = prevCoins;
		return ActionResult::IoError;
	}
	if (!mPath.empty())
		player.SaveDetails(true);
	return ActionResult::Ok;
}

RelayHexWarehouse::ActionResult RelayHexWarehouseStore::Equip(std::string_view itemId, std::int64_t nowMs)
{
	using namespace RelayHexWarehouse;
	if (!mWritable)
		return ActionResult::NotWritable;
	const auto resolved = ResolveItem(itemId);
	if (!resolved.Valid() || !IsSoloEligible(*resolved.definition, resolved.quality))
		return ActionResult::InvalidItem;
	if (RemainingCharges(itemId) <= 0)
		return ActionResult::NotOwned;
	if (IsEquipped(itemId))
		return ActionResult::AlreadyEquipped;
	if (static_cast<int>(mEquippedIds.size()) >= mUnlockedSlots)
		return ActionResult::SlotsFull;

	if (resolved.definition->effect == RelayPerkEffect::FamilyElement)
	{
		for (const auto& existingId : mEquippedIds)
		{
			const auto existing = ResolveItem(existingId);
			if (existing.Valid() &&
				existing.definition->effect == RelayPerkEffect::FamilyElement &&
				existing.definition->family == resolved.definition->family)
			{
				return ActionResult::FamilyElementConflict;
			}
		}
	}

	const auto prev = CaptureState();
	mEquippedIds.emplace_back(itemId);
	mUpdatedAt = NextTimestamp(nowMs);
	if (!WriteState())
	{
		RestoreState(prev);
		return ActionResult::IoError;
	}
	return ActionResult::Ok;
}

RelayHexWarehouse::ActionResult RelayHexWarehouseStore::Unequip(std::string_view itemId, std::int64_t nowMs)
{
	using namespace RelayHexWarehouse;
	if (!mWritable)
		return ActionResult::NotWritable;
	const auto it = std::ranges::find(mEquippedIds, itemId);
	if (it == mEquippedIds.end())
		return ActionResult::NotOwned;

	const auto prev = CaptureState();
	mEquippedIds.erase(it);
	mUpdatedAt = NextTimestamp(nowMs);
	if (!WriteState())
	{
		RestoreState(prev);
		return ActionResult::IoError;
	}
	return ActionResult::Ok;
}

RelayHexWarehouse::ActionResult RelayHexWarehouseStore::UnequipSlot(std::size_t slotIndex, std::int64_t nowMs)
{
	using namespace RelayHexWarehouse;
	if (!mWritable)
		return ActionResult::NotWritable;
	if (slotIndex >= mEquippedIds.size())
		return ActionResult::InvalidItem;

	const auto prev = CaptureState();
	mEquippedIds.erase(mEquippedIds.begin() + static_cast<std::ptrdiff_t>(slotIndex));
	mUpdatedAt = NextTimestamp(nowMs);
	if (!WriteState())
	{
		RestoreState(prev);
		return ActionResult::IoError;
	}
	return ActionResult::Ok;
}

RelayHexWarehouse::ActionResult RelayHexWarehouseStore::SetEnabledForPve(bool enabled, std::int64_t nowMs)
{
	using namespace RelayHexWarehouse;
	if (!mWritable)
		return ActionResult::NotWritable;
	if (mEnabledForPve == enabled)
		return ActionResult::Ok;

	const auto prev = CaptureState();
	mEnabledForPve = enabled;
	mUpdatedAt = NextTimestamp(nowMs);
	if (!WriteState())
	{
		RestoreState(prev);
		return ActionResult::IoError;
	}
	return ActionResult::Ok;
}

RelayHexWarehouse::ActionResult RelayHexWarehouseStore::Salvage(
	PlayerInfo& player,
	std::string_view itemId,
	int count,
	int& outRefundUnits,
	std::int64_t nowMs)
{
	using namespace RelayHexWarehouse;
	outRefundUnits = 0;
	if (!mWritable)
		return ActionResult::NotWritable;
	const auto resolved = ResolveItem(itemId);
	if (!resolved.Valid())
		return ActionResult::InvalidItem;
	const int have = RemainingCharges(itemId);
	if (have <= 0)
		return ActionResult::NotOwned;
	if (count < 1 || count > have)
		return ActionResult::InvalidCount;

	const int unitPrice = ActiveGameConfig::SoloHexSalvageUnitsPerCharge(static_cast<int>(resolved.quality));
	outRefundUnits = count * unitPrice;

	const auto prev = CaptureState();
	const int prevCoins = player.mCoins;
	const int left = have - count;
	if (left <= 0)
	{
		mInventory.erase(std::string(itemId));
		std::erase(mEquippedIds, itemId);
	}
	else
	{
		mInventory[std::string(itemId)] = left;
	}
	mUpdatedAt = NextTimestamp(nowMs);
	player.AddCoins(outRefundUnits);
	if (!WriteState())
	{
		RestoreState(prev);
		player.mCoins = prevCoins;
		outRefundUnits = 0;
		return ActionResult::IoError;
	}
	if (!mPath.empty())
		player.SaveDetails(true);
	return ActionResult::Ok;
}

bool RelayHexWarehouseStore::ConsumeForSoloBattle(std::vector<std::string>& outActivatedIds, std::int64_t nowMs)
{
	outActivatedIds.clear();
	if (!mEnabledForPve || !mWritable)
		return true;

	const auto prev = CaptureState();
	const int limit = std::min<int>(mUnlockedSlots, static_cast<int>(mEquippedIds.size()));
	for (int i = 0; i < limit; ++i)
	{
		const auto& id = mEquippedIds[static_cast<std::size_t>(i)];
		if (!RelayHexWarehouse::IsSoloEligibleId(id))
			continue;
		auto it = mInventory.find(id);
		if (it == mInventory.end() || it->second <= 0)
			continue;
		outActivatedIds.push_back(id);
		if (--it->second <= 0)
			mInventory.erase(it);
		// Intentionally keep `id` in `mEquippedIds` when depleted so warehouse displays "0 charges / exhausted".
	}
	if (outActivatedIds.empty())
		return true;

	mUpdatedAt = NextTimestamp(nowMs);
	if (!WriteState())
	{
		RestoreState(prev);
		outActivatedIds.clear();
		return false;
	}
	return true;
}

RelayHexWarehouse::ActionResult RelayHexWarehouseStore::GrantForTest(std::string_view itemId, int charges, std::int64_t nowMs)
{
	using namespace RelayHexWarehouse;
	if (!mWritable)
		return ActionResult::NotWritable;
	if (!IsSoloEligibleId(itemId))
		return ActionResult::InvalidItem;
	if (charges <= 0)
		return ActionResult::InvalidCount;
	const int maxStack = ActiveGameConfig::SoloHexMaxStackCharges();
	const auto prev = CaptureState();
	mInventory[std::string(itemId)] = std::min(maxStack, RemainingCharges(itemId) + charges);
	mUpdatedAt = NextTimestamp(nowMs);
	if (!WriteState())
	{
		RestoreState(prev);
		return ActionResult::IoError;
	}
	return ActionResult::Ok;
}
