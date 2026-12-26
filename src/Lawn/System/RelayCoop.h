#pragma once

#include "ConstEnums.h"
#include "../../GameConstants.h"
#include "RelayPerks.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace RelayCoop
{
inline constexpr uint8_t Version = 1;
inline constexpr uint32_t Capabilities = 1;
inline constexpr size_t HeaderBytes = 40;
inline constexpr size_t MaxControlBytes = 4096;
inline constexpr size_t MaxFrameBytes = 32956; // legacy envelope
inline constexpr size_t MaxFrameMessage = 64 * 1024; // includes v2 catch-up bundles

enum class Phase : uint8_t { Loading = 1, Choosing, Draft, Intro, Playing, Settling, Transition };
enum class Kind : uint8_t
{
	PhaseSync = 1, PauseSync, PartnerStarTableSync, InputCmd, InputAck,
	DualHudState, CursorSync, ResyncRequest, ResyncSnapshot
};
enum class Role : uint8_t { Solo = 0, P1, P2, Spectator };
enum class Result : uint8_t
{
	Applied = 0, StaleBoard, StalePhase, Unsupported, Expired,
	InvalidTarget, ToolCoolingDown, NoButterTarget,
	WrongOwner, StaleSlot, CardUnavailable, InsufficientSun, CardAlreadyChosen, NotReady
};
enum class InputAction : uint8_t
{
	Probe = 0, Pause, ButterRain, PickUp, SmashDriftwood, FireCannon, Plant, VotePerk,
	ChooseCard, RemoveCard, Ready, StatsSaved, ChooseOpeningPlant, LockCart, MoveCart, ReleaseCarts, CommitCartDrag,
	RefreshOpeningOption, SelectableDropCard, PlantDropCard, RefreshReceipt, GiftSun, GiftCard
};
inline constexpr uint8_t StatsSnapshotKind = 1;
inline constexpr size_t StatsSnapshotHeaderBytes = 11;
inline constexpr size_t StatsEntryBytes = 10;
inline constexpr size_t MaxStatsEntries = 64;
inline constexpr std::string_view CoinCreditCapability = "room-coins";
inline constexpr std::string_view BattleSyncCapability = "battle-sync-v1";
inline constexpr std::string_view SuperGloveCapability = "super-glove";
inline constexpr std::string_view GloveSlotCapability = "glove-slot";
inline constexpr std::string_view HeldAugmentsCapability = "held-augments";
inline constexpr std::string_view GiftHudCapability = "gift-hud-v1";

constexpr Role SlotOwner(int index) { return index % 2 == 0 ? Role::P1 : Role::P2; }
constexpr int SlotDisplayOrder(int index) { return index / 2; }
constexpr int SlotIndex(Role owner, int displayOrder) { return displayOrder * 2 + (owner == Role::P2); }
constexpr int LastP1Slot(int count) { return (count - 1) / 2 * 2; }
static_assert(LastP1Slot(6) == 4 && LastP1Slot(7) == 6 && LastP1Slot(8) == 6 &&
	LastP1Slot(9) == 8 && LastP1Slot(10) == 8);

struct PauseState
{
	bool paused = false;
	Role initiator = Role::Solo;
	uint8_t reason = 0;
	bool operator==(const PauseState&) const = default;
};

struct OpeningSun
{
	int baseSun = 0, seatBonusSun = 0;
};

constexpr int OpeningBonusPerPlayer(int amount)
{
	return static_cast<int>(static_cast<int64_t>(amount) * 65 / 500) * 5;
}

constexpr int PickupSunPerPlayer(int amount)
{
	switch (amount)
	{
	case 15: return 10;
	case 25: return 15;
	case 50: return 35;
	default:
		const int folded = OpeningBonusPerPlayer(amount);
		return folded < 5 ? 5 : folded;
	}
}

static_assert(OpeningBonusPerPlayer(0) == 0 && OpeningBonusPerPlayer(125) == 80 &&
	OpeningBonusPerPlayer(200) == 130);
static_assert(PickupSunPerPlayer(15) == 10 && PickupSunPerPlayer(25) == 15 &&
	PickupSunPerPlayer(50) == 35 && PickupSunPerPlayer(1) == 5 && PickupSunPerPlayer(30) == 15);

constexpr int ResolvePerkVote(int p1, int p2, bool partnerOnline, bool expired, int count, auto&& roll)
{
	if (count <= 0)
		return -1;
	if (p1 >= 0 && (!partnerOnline || p1 == p2))
		return p1;
	if (!expired)
		return -1;
	if (p1 < 0 && p2 < 0)
		return roll(count);
	if (p2 < 0)
		return p1;
	if (p1 < 0)
		return p2;
	return roll(2) == 0 ? p1 : p2;
}

// Local press snapshot only. The wire command still contains the slot and version.
struct GiftQuote
{
	uint32_t version;
	int seed, imitater, total;
	bool operator==(const GiftQuote&) const = default;
};

struct SlotState
{
	uint16_t slotId = 0;
	Role owner = Role::Solo;
	uint8_t displayOrder = 0;
	uint8_t seed = 255, imitater = 255, charges = 0, maxCharges = 0;
	uint16_t price = 0, cooldownTicks = 0, cooldownTotalTicks = 0;
	uint16_t slotMachineTicks = 0;
	uint8_t flags = 0;
	uint32_t version = 0;
};

struct PartnerStarEntry
{
	uint8_t seed = 0, level = 0;
};

struct CursorState
{
	// tool: 0=None/PlantCard, 1=Shovel, 2=Butter, 3=GloveIdle, 4=GloveHoldingPlant (seed/imitater packed in slotVersion)
	uint8_t col = 255, row = 255, slotId = 255, tool = 0;
	uint32_t slotVersion = 0;
	// Optional logical pixels, negotiated by the host's CursorSync cmdSeq.
	uint16_t x = 0xffff, y = 0xffff;
	bool operator==(const CursorState&) const = default;
};

constexpr uint8_t CursorToolNone = 0;
constexpr uint8_t CursorToolShovel = 1;
constexpr uint8_t CursorToolButter = 2;
constexpr uint8_t CursorToolGloveIdle = 3;
constexpr uint8_t CursorToolGloveHolding = 4;

constexpr uint32_t PackGlovePlant(uint8_t seed, uint8_t imitater)
{
	return static_cast<uint32_t>(seed) | (static_cast<uint32_t>(imitater) << 16);
}

constexpr uint8_t UnpackGloveSeed(uint32_t packed)
{
	return static_cast<uint8_t>(packed & 0xffu);
}

constexpr uint8_t UnpackGloveImitater(uint32_t packed)
{
	return static_cast<uint8_t>((packed >> 16) & 0xffu);
}

// Receivers echo voteRevision verbatim. Tag new revisions with quality without changing the HUD payload.
constexpr uint32_t PackVoteRevision(uint32_t revision, uint8_t quality)
{
	return 0x80000000u | ((revision & 0x1fffffffu) << 2) | (quality & 3u);
}

constexpr uint8_t VoteRevisionQuality(uint32_t revision)
{
	return (revision & 0x80000000u) ? static_cast<uint8_t>(revision & 3u) : 0;
}

struct DualHudState
{
	struct Progress
	{
		uint8_t wave = 0, waves = 0, wavesPerFlag = 0, width = 0, flagRaise = 0;
		uint8_t map = 0, flags = 0; // bit 0: lightning, bit 1: Zomboss
		uint16_t stage = 0, stages = 0;
	};
	uint64_t stateVersion = 0;
	uint16_t p1Sun = 0, p2Sun = 0, butterCooldownTicks = 0;
	bool superGloveReady = false;
	bool superGloveOwned = false;
	uint16_t superGloveCooldown = 0;
	// Presence negotiates frame-stamped planting. 255 means a pending sun gift.
	std::optional<uint8_t> giftWaitSeconds;
	uint32_t voteRemainingMs = 0;
	uint32_t voteRevision = 0;
	uint8_t p1Vote = 255, p2Vote = 255;
	std::vector<std::string> voteOptions;
	std::vector<SlotState> slots;
	uint32_t loadoutRevision = 0;
	uint8_t readyMask = 0;
	std::vector<uint8_t> seedPool;
	std::optional<Progress> progress;
	int bonusSlotIndex = -1;
	uint8_t plantRound = 0, plantRounds = 0;
	std::vector<uint8_t> plantOptions;
	std::optional<std::array<uint16_t, 3>> refreshCosts; // zero means no replacement
	std::optional<std::vector<RelayPerkState::HeldPerk>> heldAugments;
	struct GiftHud
	{
		uint16_t giftableMask = 0;
		uint16_t p2GiftFlowerOffset = 0;
		bool operator==(const GiftHud&) const = default;
	};
	std::optional<GiftHud> giftHud;
};

struct Header
{
	Kind kind;
	Phase phase;
	uint64_t match = 0, boardEpoch = 0;
	uint32_t roundRevision = 0;
	uint64_t connGen = 0, cmdSeq = 0;
};

template<class Integer> inline Integer ReadLE(std::string_view bytes)
{
	Integer result = 0;
	for (size_t i = 0; i < sizeof(Integer); ++i)
		result |= static_cast<Integer>(static_cast<unsigned char>(bytes[i])) << (8 * i);
	return result;
}

template<class Integer> inline void AppendLE(std::string& bytes, Integer value)
{
	for (size_t i = 0; i < sizeof(Integer); ++i)
		bytes.push_back(static_cast<char>((value >> (8 * i)) & 0xff));
}

inline constexpr uint64_t PixelCursorCapability = 0x435001;
inline std::string EncodeCursor(CursorState cursor, bool pixels = false)
{
	std::string data{static_cast<char>(cursor.col), static_cast<char>(cursor.row),
		static_cast<char>(cursor.slotId), static_cast<char>(cursor.tool)};
	AppendLE(data, cursor.slotVersion);
	if (pixels)
	{
		AppendLE(data, cursor.x);
		AppendLE(data, cursor.y);
	}
	return data;
}

inline std::optional<CursorState> DecodeCursor(std::string_view data)
{
	if (data.size() != 8 && data.size() != 12)
		return std::nullopt;
	CursorState cursor{static_cast<uint8_t>(data[0]), static_cast<uint8_t>(data[1]),
		static_cast<uint8_t>(data[2]), static_cast<uint8_t>(data[3]), ReadLE<uint32_t>(data.substr(4))};
	if (((cursor.col >= 9 || cursor.row >= 6) && (cursor.col != 255 || cursor.row != 255)) ||
		(cursor.slotId >= SEEDBANK_MAX && cursor.slotId != 255) || cursor.tool > CursorToolGloveHolding ||
		(cursor.slotId != 255 && cursor.tool))
		return std::nullopt;
	if (data.size() == 12)
	{
		cursor.x = ReadLE<uint16_t>(data.substr(8));
		cursor.y = ReadLE<uint16_t>(data.substr(10));
		if ((cursor.x >= 800 || cursor.y >= 600) && (cursor.x != 0xffff || cursor.y != 0xffff))
			return std::nullopt;
	}
	return cursor;
}

inline std::string EncodeHud(const DualHudState& hud)
{
	std::string data;
	AppendLE(data, hud.stateVersion);
	AppendLE(data, hud.p1Sun);
	AppendLE(data, hud.p2Sun);
	AppendLE(data, hud.butterCooldownTicks);
	AppendLE(data, hud.voteRemainingMs);
	AppendLE(data, hud.voteRevision);
	data.push_back(static_cast<char>(hud.p1Vote));
	data.push_back(static_cast<char>(hud.p2Vote));
	data.push_back(static_cast<char>(hud.voteOptions.size()));
	for (const auto& option : hud.voteOptions)
	{
		data.push_back(static_cast<char>(option.size()));
		data.append(option);
	}
	data.push_back(static_cast<char>(hud.slots.size()));
	for (const auto& slot : hud.slots)
	{
		AppendLE(data, slot.slotId);
		data.push_back(static_cast<char>(slot.owner));
		data.push_back(static_cast<char>(slot.displayOrder));
		data.push_back(static_cast<char>(slot.seed));
		data.push_back(static_cast<char>(slot.imitater));
		data.push_back(static_cast<char>(slot.charges));
		data.push_back(static_cast<char>(slot.maxCharges));
		AppendLE(data, slot.price);
		AppendLE(data, slot.cooldownTicks);
		AppendLE(data, slot.cooldownTotalTicks);
		AppendLE(data, slot.slotMachineTicks);
		data.push_back(static_cast<char>(slot.flags));
		AppendLE(data, slot.version);
	}
	AppendLE(data, hud.loadoutRevision);
	data.push_back(static_cast<char>(hud.readyMask));
	data.push_back(static_cast<char>(hud.seedPool.size()));
	for (const auto seed : hud.seedPool)
		data.push_back(static_cast<char>(seed));
	const uint8_t ext = static_cast<uint8_t>((hud.progress ? 1 : 0) | (hud.plantOptions.empty() ? 0 : 2) |
		(hud.bonusSlotIndex >= 0 ? 4 : 0) | (hud.refreshCosts ? 8 : 0) | (hud.heldAugments ? 16 : 0) |
		(hud.superGloveReady ? 32 : 0) | (hud.giftWaitSeconds ? 64 : 0) | (hud.superGloveOwned ? 128 : 0));
	if (ext != 0 || (hud.giftHud && hud.plantOptions.empty()))
		data.push_back(static_cast<char>(ext));
	if (hud.superGloveOwned)
		AppendLE(data, hud.superGloveCooldown);
	if (hud.progress)
	{
		const auto& p = *hud.progress;
		for (const auto value : {p.wave, p.waves, p.wavesPerFlag, p.width, p.flagRaise, p.map, p.flags})
			data.push_back(static_cast<char>(value));
		AppendLE(data, p.stage);
		AppendLE(data, p.stages);
	}
	if (hud.bonusSlotIndex >= 0)
		data.push_back(static_cast<char>(hud.bonusSlotIndex));
	if (hud.refreshCosts)
		for (const auto cost : *hud.refreshCosts)
			AppendLE(data, cost);
	if (hud.giftWaitSeconds)
		data.push_back(static_cast<char>(*hud.giftWaitSeconds));
	if (hud.heldAugments)
	{
		const auto definitions = GetRelayPerkDefinitions();
		const auto& perks = *hud.heldAugments;
		const auto count = std::min<size_t>(perks.size(), 255);
		data.push_back(static_cast<char>(count));
		for (size_t i = 0; i < count; ++i)
		{
			const auto& perk = perks[i];
			AppendLE(data, static_cast<uint16_t>(perk.definition - definitions.data()));
			data.push_back(static_cast<char>(static_cast<unsigned>(perk.quality) | (perk.fromTransmutation ? 0x80 : 0)));
			AppendLE(data, static_cast<uint16_t>(std::clamp(perk.level, 1, 65535)));
		}
	}
	if (hud.giftHud && hud.plantOptions.empty())
	{
		AppendLE(data, hud.giftHud->giftableMask);
		AppendLE(data, hud.giftHud->p2GiftFlowerOffset);
	}
	if (!hud.plantOptions.empty())
	{
		data.push_back(static_cast<char>(hud.plantRound));
		data.push_back(static_cast<char>(hud.plantRounds));
		for (const auto plant : hud.plantOptions)
			data.push_back(static_cast<char>(plant));
	}
	return data;
}

inline std::optional<DualHudState> DecodeHud(std::string_view data)
{
	if (data.size() < 32)
		return std::nullopt;
	DualHudState hud;
	hud.stateVersion = ReadLE<uint64_t>(data);
	hud.p1Sun = ReadLE<uint16_t>(data.substr(8));
	hud.p2Sun = ReadLE<uint16_t>(data.substr(10));
	hud.butterCooldownTicks = ReadLE<uint16_t>(data.substr(12));
	hud.voteRemainingMs = ReadLE<uint32_t>(data.substr(14));
	hud.voteRevision = ReadLE<uint32_t>(data.substr(18));
	hud.p1Vote = static_cast<uint8_t>(data[22]);
	hud.p2Vote = static_cast<uint8_t>(data[23]);
	const auto options = static_cast<uint8_t>(data[24]);
	if (options > 3 || hud.butterCooldownTicks > 4500)
		return std::nullopt;
	data.remove_prefix(25);
	for (int i = 0; i < options; ++i)
	{
		if (data.empty())
			return std::nullopt;
		const auto length = static_cast<uint8_t>(data.front());
		if (!length || length > 64 || data.size() <= length)
			return std::nullopt;
		hud.voteOptions.emplace_back(data.substr(1, length));
		data.remove_prefix(1 + length);
	}
	if (data.empty())
		return std::nullopt;
	const auto slots = static_cast<uint8_t>(data.front());
	data.remove_prefix(1);
	constexpr size_t slotBytes = 21;
	if (slots > SEEDBANK_MAX || data.size() < slots * slotBytes + 6)
		return std::nullopt;
	for (int i = 0; i < slots; ++i)
	{
		const auto id = ReadLE<uint16_t>(data);
		const auto owner = static_cast<Role>(data[2]);
		const auto order = static_cast<uint8_t>(data[3]);
		const auto seed = static_cast<uint8_t>(data[4]);
		const auto imitater = static_cast<uint8_t>(data[5]);
		if ((seed != 255 && !IsChooserSeed(seed)) || (seed == SEED_IMITATER ? !IsImitaterTarget(imitater) : imitater != 255) ||
			id != i || owner != SlotOwner(i) || order != SlotDisplayOrder(i))
			return std::nullopt;
		hud.slots.push_back({
			id, owner, order, static_cast<uint8_t>(data[4]), static_cast<uint8_t>(data[5]),
			static_cast<uint8_t>(data[6]), static_cast<uint8_t>(data[7]),
			ReadLE<uint16_t>(data.substr(8)), ReadLE<uint16_t>(data.substr(10)),
			ReadLE<uint16_t>(data.substr(12)), ReadLE<uint16_t>(data.substr(14)),
			static_cast<uint8_t>(data[16]), ReadLE<uint32_t>(data.substr(17))
		});
		data.remove_prefix(slotBytes);
	}
	hud.loadoutRevision = ReadLE<uint32_t>(data);
	hud.readyMask = static_cast<uint8_t>(data[4]);
	const auto poolSize = static_cast<uint8_t>(data[5]);
	data.remove_prefix(6);
	if (hud.readyMask > 3 || poolSize > NUM_SEEDS_IN_CHOOSER || data.size() < poolSize)
		return std::nullopt;
	for (const auto value : data.substr(0, poolSize))
	{
		const auto seed = static_cast<uint8_t>(value);
		if (!IsChooserSeed(seed))
			return std::nullopt;
		hud.seedPool.push_back(seed);
	}
	data.remove_prefix(poolSize);
	uint8_t extensions = 0;
	if (!data.empty())
	{
		extensions = static_cast<uint8_t>(data.front());
		data.remove_prefix(1);
		if (!extensions && data.size() != 4)
			return std::nullopt;
	}
	hud.superGloveReady = (extensions & 32) != 0;
	hud.superGloveOwned = (extensions & 128) != 0;
	if (hud.superGloveOwned)
	{
		if (data.size() < 2)
			return std::nullopt;
		hud.superGloveCooldown = ReadLE<uint16_t>(data);
		if (hud.superGloveCooldown > 10000)
			return std::nullopt;
		data.remove_prefix(2);
	}
	if (extensions & 1)
	{
		if (data.size() < 11)
			return std::nullopt;
		const auto byte = [&](size_t offset) { return static_cast<uint8_t>(data[offset]); };
		DualHudState::Progress p{byte(0), byte(1), byte(2), byte(3), byte(4), byte(5), byte(6),
			ReadLE<uint16_t>(data.substr(7)), ReadLE<uint16_t>(data.substr(9))};
		if (p.wave > p.waves || p.width > 150 || p.flagRaise > 100 || p.map > 4 || p.flags > 3 || p.stage > p.stages)
			return std::nullopt;
		hud.progress = p;
		data.remove_prefix(11);
	}
	if (extensions & 4)
	{
		if (data.empty() || static_cast<uint8_t>(data.front()) >= slots)
			return std::nullopt;
		hud.bonusSlotIndex = static_cast<uint8_t>(data.front());
		data.remove_prefix(1);
	}
	if (extensions & 8)
	{
		if (data.size() < 6)
			return std::nullopt;
		auto& costs = hud.refreshCosts.emplace();
		for (auto& cost : costs)
		{
			cost = ReadLE<uint16_t>(data);
			data.remove_prefix(2);
		}
	}
	if (extensions & 64)
	{
		if (data.empty())
			return std::nullopt;
		hud.giftWaitSeconds = static_cast<uint8_t>(data.front());
		data.remove_prefix(1);
	}
	if (extensions & 16)
	{
		constexpr size_t entryBytes = 5;
		if (data.empty())
			return std::nullopt;
		const auto count = static_cast<uint8_t>(data.front());
		data.remove_prefix(1);
		if (data.size() < count * entryBytes)
			return std::nullopt;
		const auto definitions = GetRelayPerkDefinitions();
		auto& perks = hud.heldAugments.emplace();
		perks.reserve(count);
		for (int i = 0; i < count; ++i)
		{
			const auto definition = ReadLE<uint16_t>(data);
			const auto encoded = data[2];
			const auto quality = static_cast<RelayPerkQuality>(encoded & 0x7f);
			const auto level = ReadLE<uint16_t>(data.substr(3));
			if (definition >= definitions.size() || quality < RelayPerkQuality::Silver ||
				quality > RelayPerkQuality::Prismatic || !level)
				return std::nullopt;
			perks.push_back({&definitions[definition], quality, level, (encoded & 0x80) != 0});
			data.remove_prefix(entryBytes);
		}
	}
	if (!(extensions & 2) && data.size() == 4)
	{
		const auto mask = ReadLE<uint16_t>(data);
		const auto flowerOffset = ReadLE<uint16_t>(data.substr(2));
		if (flowerOffset > 1000)
			return std::nullopt;
		hud.giftHud = DualHudState::GiftHud{mask, flowerOffset};
		data.remove_prefix(4);
	}
	if (extensions & 2)
	{
		if (options || data.size() < 3 || data.size() > 5)
			return std::nullopt;
		hud.plantRound = static_cast<uint8_t>(data[0]);
		hud.plantRounds = static_cast<uint8_t>(data[1]);
		if (!hud.plantRound || hud.plantRound > hud.plantRounds)
			return std::nullopt;
		for (char value : data.substr(2))
		{
			if (!IsChooserSeed(static_cast<uint8_t>(value)))
				return std::nullopt;
			hud.plantOptions.push_back(static_cast<uint8_t>(value));
		}
		data = {};
	}
	const auto voteCount = options + hud.plantOptions.size();
	if (!data.empty() || (hud.p1Vote != 255 && hud.p1Vote >= voteCount) ||
		(hud.p2Vote != 255 && hud.p2Vote >= voteCount))
		return std::nullopt;
	return hud;
}

inline std::optional<Header> DecodeHeader(std::string_view packet)
{
	if (packet.size() < HeaderBytes || packet.size() > MaxControlBytes || packet[0] != Version || packet[3] != 0 ||
		packet[1] < static_cast<char>(Kind::PhaseSync) || packet[1] > static_cast<char>(Kind::ResyncSnapshot) ||
		packet[2] < static_cast<char>(Phase::Loading) || packet[2] > static_cast<char>(Phase::Transition))
		return std::nullopt;
	return Header{static_cast<Kind>(packet[1]), static_cast<Phase>(packet[2]), ReadLE<uint64_t>(packet.substr(4)),
		ReadLE<uint64_t>(packet.substr(12)), ReadLE<uint32_t>(packet.substr(20)),
		ReadLE<uint64_t>(packet.substr(24)), ReadLE<uint64_t>(packet.substr(32))};
}

inline std::string Encode(Header header, std::string_view payload = {})
{
	std::string data{static_cast<char>(Version), static_cast<char>(header.kind), static_cast<char>(header.phase), 0};
	AppendLE(data, header.match);
	AppendLE(data, header.boardEpoch);
	AppendLE(data, header.roundRevision);
	AppendLE(data, header.connGen);
	AppendLE(data, header.cmdSeq);
	data.append(payload);
	return data;
}

class Channel
{
public:
	virtual ~Channel() = default;
	virtual bool Active() const = 0;
	virtual uint64_t Generation() const = 0;
	virtual uint16_t UploadSpacingMs(uint16_t& serverMs) const { serverMs = 0; return 17; }
	virtual bool Send(std::string_view bytes) = 0;
	virtual size_t Poll(std::span<char> bytes) = 0;
};
}
