#pragma once

#include "../../ConstEnums.h"
#include "RelayPerks.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

class PlayerInfo;

namespace RelayHexWarehouse
{
struct ResolvedItem
{
	const RelayPerkDefinition* definition = nullptr;
	RelayPerkQuality quality = RelayPerkQuality::None;

	bool Valid() const { return definition != nullptr && quality != RelayPerkQuality::None; }
};

struct DrawOutcome
{
	std::string itemId;
	const RelayPerkDefinition* definition = nullptr;
	RelayPerkQuality quality = RelayPerkQuality::None;
	int chargesAdded = 0;
	int newTotalCharges = 0;
	bool wasPityGold = false;
	bool wasPityPrismatic = false;
};

enum class ActionResult : std::uint8_t
{
	Ok,
	NotWritable,
	InvalidItem,
	NotOwned,
	InsufficientCoins,
	AlreadyUnlocked,
	PrerequisiteLocked,
	AlreadyEquipped,
	SlotsFull,
	FamilyElementConflict,
	InvalidCount,
	IoError
};

std::string MakeItemId(const RelayPerkDefinition& def, RelayPerkQuality quality);
ResolvedItem ResolveItem(std::string_view itemId);
bool IsSoloEligible(const RelayPerkDefinition& def, RelayPerkQuality quality);
bool IsSoloEligibleId(std::string_view itemId);
std::vector<std::string> GetSoloGachaPool(RelayPerkQuality quality);
bool IsModeEligible(GameMode mode, bool usesRelayCombatRules);

// Sidecar SL snapshot helpers (zero changes to SaveGame.cpp binary format or user*.dat).
bool SaveSoloBattleSnapshot(const std::string& saveFilePath, const std::vector<std::string>& activeIds);
bool LoadSoloBattleSnapshot(const std::string& saveFilePath, std::vector<std::string>& outActiveIds);
void DeleteSoloBattleSnapshot(const std::string& saveFilePath);
void DeleteProfileWarehouseFiles(std::uint32_t profileId);
} // namespace RelayHexWarehouse

class RelayHexWarehouseStore
{
public:
	static constexpr int kSchemaVersion = 1;
	static constexpr std::string_view kDefaultModeScope = "plant_pve";

	// Returns an integer in [0, bound) when bound > 0.
	using RngFn = std::function<int(int bound)>;

	static RelayHexWarehouseStore& Global();

	RelayHexWarehouseStore();

	void EnsureLoadedForProfile(std::uint32_t profileId);
	void Load(const std::filesystem::path& thePath);
	void ResetForTest();

	bool IsWritable() const { return mWritable; }
	std::uint32_t LoadedProfileId() const { return mProfileId; }
	std::int64_t UpdatedAt() const { return mUpdatedAt; }
	const std::string& ModeScope() const { return mModeScope; }
	int PityGold() const { return mPityGold; }
	int PityPrismatic() const { return mPityPrismatic; }
	int UnlockedSlots() const { return mUnlockedSlots; }
	bool EnabledForPve() const { return mEnabledForPve; }
	const std::vector<std::string>& EquippedIds() const { return mEquippedIds; }
	const std::map<std::string, int, std::less<>>& Inventory() const { return mInventory; }

	int RemainingCharges(std::string_view itemId) const;
	bool IsEquipped(std::string_view itemId) const;
	int ActiveEquippedCount() const;
	std::vector<std::string> PreviewActiveIdsForBattle() const;

	RelayHexWarehouse::ActionResult DrawWithCoins(
		PlayerInfo& player,
		int drawCount,
		std::vector<RelayHexWarehouse::DrawOutcome>& outOutcomes,
		RngFn rng = {},
		std::int64_t nowMs = 0);

	RelayHexWarehouse::ActionResult UnlockNextSlotWithCoins(
		PlayerInfo& player,
		int targetSlot,
		std::int64_t nowMs = 0);

	RelayHexWarehouse::ActionResult Equip(std::string_view itemId, std::int64_t nowMs = 0);
	RelayHexWarehouse::ActionResult Unequip(std::string_view itemId, std::int64_t nowMs = 0);
	RelayHexWarehouse::ActionResult UnequipSlot(std::size_t slotIndex, std::int64_t nowMs = 0);
	RelayHexWarehouse::ActionResult SetEnabledForPve(bool enabled, std::int64_t nowMs = 0);

	RelayHexWarehouse::ActionResult Salvage(
		PlayerInfo& player,
		std::string_view itemId,
		int count,
		int& outRefundUnits,
		std::int64_t nowMs = 0);

	// Called at exact SCENE_PLAYING entry in eligible solo modes.
	bool ConsumeForSoloBattle(std::vector<std::string>& outActivatedIds, std::int64_t nowMs = 0);

	// Test helper: grant charges directly without coins.
	RelayHexWarehouse::ActionResult GrantForTest(std::string_view itemId, int charges, std::int64_t nowMs = 0);

private:
	struct SnapshotState
	{
		std::string modeScope;
		int pityGold = 0;
		int pityPrismatic = 0;
		int unlockedSlots = 2;
		bool enabledForPve = true;
		std::vector<std::string> equippedIds;
		std::map<std::string, int, std::less<>> inventory;
		std::int64_t updatedAt = 0;
	};

	SnapshotState CaptureState() const;
	void RestoreState(const SnapshotState& s);
	void ResetToDefaults();
	void SanitizeLoadedState();
	std::int64_t NextTimestamp(std::int64_t nowMs) const;
	bool WriteState();

	std::filesystem::path mPath;
	std::uint32_t mProfileId = 0;
	bool mLoaded = false;
	bool mWritable = true;

	std::string mModeScope{kDefaultModeScope};
	int mPityGold = 0;
	int mPityPrismatic = 0;
	int mUnlockedSlots = 2;
	bool mEnabledForPve = true;
	std::vector<std::string> mEquippedIds;
	std::map<std::string, int, std::less<>> mInventory;
	std::int64_t mUpdatedAt = 0;
};
