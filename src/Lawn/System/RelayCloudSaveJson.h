#pragma once

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace RelayCloudSave
{
struct HeldAugment
{
	int tier = 0;
	std::string id;
	bool fromTransmutation = false;
};

struct Settings
{
	std::string clientUid;
	std::string cloudSaveKey;
};

struct SeatSummary
{
	int seatId = 0;
	std::string lastNickname;
	std::string coopPartnerNickname;
	int level = 1;
	int cardSlotLimit = 6;
	int unlockedPlantCount = 0;
	std::vector<HeldAugment> coreHexes;
};

struct RunSummary
{
	int difficulty = 1;
	std::string difficultyName;
	int stageIndex = 1;
	int totalStages = 1;
	int seatCount = 1;
	int lawnRows = 5;
	unsigned usedMowerRows = 0;
	int mowersRemaining = 0;
	int mowersTotal = 0;
	std::string activeMutatorId;
	std::vector<std::string> enemyHexes;
	std::vector<SeatSummary> seats;
};

struct SlotInfo
{
	int slotIndex = 0;
	std::string saveCode;
	RunSummary summary;
	std::int64_t updatedAt = 0;
	std::string updatedAtText;
	std::uint64_t snapshotSeq = 0;
};

struct AuthResult
{
	bool valid = false;
	std::string error;
	int maxSlots = 3;
	std::vector<SlotInfo> slots;
};

struct MissingExtension
{
	int seatId = 0;
	std::string playerName;
	bool isCoopPartner = false;
	std::vector<int> missingSlots;
};

struct RoomState
{
	bool isResumedRoom = false;
	std::string resumeSaveCode;
	int resumeStageIndex = 0;
	int resumeTotalStages = 0;
	int resumeMowersRemaining = 0;
	int resumeMowersTotal = 0;
	int recommendedCoopSeat = 0;
	std::vector<SeatSummary> seatPreviews;
	std::vector<MissingExtension> missingExtensions;
};

struct RestoreBuild
{
	int seatId = 0;
	std::string runId;
	int stageIndex = -1;
	std::vector<int> ownedSeeds;
	std::vector<HeldAugment> heldAugments;
	bool transmutationUsed = false;
	int baseSeedSlots = 6;
	int bonusSlotIndex = -1;
	bool skipStageRewards = false;
};

struct CreateOptions
{
	std::string clientUid;
	std::string cloudSaveKey;
	std::uint8_t cloudSaveSlot = 0;
	std::string resumeCode;
	bool allowSpectate = true;
	bool useQqAvatar = false;
	std::string avatarSaveKey;
};

enum class StatusKind : std::uint8_t
{
	None,
	Saved,
	Failed,
	WipedOnDefeat,
	ClearedOnVictory
};

struct StatusInfo
{
	StatusKind kind = StatusKind::None;
	std::string saveCode;
	std::string detail;
	std::string rawLine;
};

struct QuickChatData
{
	std::int64_t updatedAt = 0;
	std::vector<std::string> items;
};

struct ProfilePayload
{
	std::map<std::string, std::map<std::string, std::int64_t>> plantStars;
	std::map<std::string, std::uint32_t> customMinigames;
	std::optional<QuickChatData> quickChat;
};

struct ProfileSyncResult
{
	bool ok = false;
	std::string error;
	int retryAfterSec = 0;
	std::uint64_t revision = 0;
	bool changed = false;
	std::int64_t updatedAt = 0;
	int deviceCount = 0;
	int maxDevices = 5;
	ProfilePayload profile;
};

namespace Detail
{
inline void AppendJsonString(std::string& out, std::string_view s)
{
	out.push_back('"');
	for (unsigned char c : s)
	{
		switch (c)
		{
		case '"': out += "\\\""; break;
		case '\\': out += "\\\\"; break;
		case '\b': out += "\\b"; break;
		case '\f': out += "\\f"; break;
		case '\n': out += "\\n"; break;
		case '\r': out += "\\r"; break;
		case '\t': out += "\\t"; break;
		default:
			if (c < 0x20u)
			{
				constexpr char kHex[] = "0123456789abcdef";
				out += "\\u00";
				out.push_back(kHex[(c >> 4) & 0x0Fu]);
				out.push_back(kHex[c & 0x0Fu]);
			}
			else
			{
				out.push_back(static_cast<char>(c));
			}
			break;
		}
	}
	out.push_back('"');
}
} // namespace Detail

inline std::string SerializeProfilePayload(const ProfilePayload& payload)
{
	std::string json = "{\"plant_stars\":{";
	bool firstPlant = true;
	for (const auto& [plant, stats] : payload.plantStars)
	{
		if (stats.empty())
			continue;
		if (!firstPlant)
			json += ',';
		firstPlant = false;
		json += '"';
		json += plant;
		json += "\":{";
		bool firstStat = true;
		for (const auto& [stat, val] : stats)
		{
			if (!firstStat)
				json += ',';
			firstStat = false;
			json += '"';
			json += stat;
			json += "\":";
			json += std::to_string(val);
		}
		json += '}';
	}
	json += "},\"custom_minigames\":{";
	bool firstMode = true;
	for (const auto& [mode, count] : payload.customMinigames)
	{
		if (!firstMode)
			json += ',';
		firstMode = false;
		json += '"';
		json += mode;
		json += "\":";
		json += std::to_string(count);
	}
	json += '}';
	if (payload.quickChat.has_value())
	{
		json += ",\"quick_chat\":{\"updated_at\":";
		json += std::to_string(payload.quickChat->updatedAt);
		json += ",\"items\":[";
		bool firstItem = true;
		for (const auto& item : payload.quickChat->items)
		{
			if (!firstItem)
				json += ',';
			firstItem = false;
			Detail::AppendJsonString(json, item);
		}
		json += "]}";
	}
	json += '}';
	return json;
}

template<class PollFn>
inline int PollQueryDynamic(PollFn&& pollFn, std::string& buffer, std::string& out,
	std::size_t maxBytes = 131072)
{
	if (buffer.empty())
		buffer.resize(16384);
	for (;;)
	{
		const auto n = pollFn(reinterpret_cast<unsigned char*>(buffer.data()), buffer.size());
		if (n == 0)
			return 0;
		if (n == -2)
		{
			if (buffer.size() >= maxBytes)
				return -2;
			buffer.resize((std::min)(buffer.size() * 2, maxBytes));
			continue;
		}
		if (n > 0 && static_cast<std::size_t>(n) <= buffer.size())
		{
			out.assign(buffer.data(), static_cast<std::size_t>(n));
			return 1;
		}
		return -1;
	}
}

inline std::string TrimText(std::string_view input)
{
	while (!input.empty() && (input.front() == ' ' || input.front() == '\t' || input.front() == '\r' || input.front() == '\n'))
		input.remove_prefix(1);
	while (!input.empty() && (input.back() == ' ' || input.back() == '\t' || input.back() == '\r' || input.back() == '\n'))
		input.remove_suffix(1);
	std::string out;
	out.reserve(input.size());
	for (char c : input)
	{
		if (c != '\r' && c != '\n')
			out.push_back(c);
	}
	return out;
}

inline std::string NormalizeSaveCode(std::string_view input)
{
	std::string clean;
	clean.reserve(input.size());
	for (unsigned char ch : input)
	{
		if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n')
			continue;
		if (ch >= 'a' && ch <= 'z')
			ch = static_cast<unsigned char>(ch - 'a' + 'A');
		clean.push_back(static_cast<char>(ch));
	}
	if (clean.size() == 8 && clean.find('-') == std::string::npos)
		clean.insert(4, 1, '-');
	return clean;
}

namespace Detail
{
inline void AppendUtf8(std::string& out, std::uint32_t cp)
{
	if (cp <= 0x7Fu)
	{
		out.push_back(static_cast<char>(cp));
	}
	else if (cp <= 0x7FFu)
	{
		out.push_back(static_cast<char>(0xC0u | (cp >> 6)));
		out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
	}
	else if (cp <= 0xFFFFu)
	{
		out.push_back(static_cast<char>(0xE0u | (cp >> 12)));
		out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
		out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
	}
	else if (cp <= 0x10FFFFu)
	{
		out.push_back(static_cast<char>(0xF0u | (cp >> 18)));
		out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
		out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
		out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
	}
}

class JsonReader
{
public:
	explicit JsonReader(std::string_view text) : mRest(text) {}

	void SkipWs()
	{
		while (!mRest.empty() && (mRest.front() == ' ' || mRest.front() == '\t' || mRest.front() == '\r' || mRest.front() == '\n'))
			mRest.remove_prefix(1);
	}

	bool Eof()
	{
		SkipWs();
		return mRest.empty();
	}

	bool Consume(char ch)
	{
		SkipWs();
		if (mRest.empty() || mRest.front() != ch)
			return false;
		mRest.remove_prefix(1);
		return true;
	}

	bool Peek(char ch)
	{
		SkipWs();
		return !mRest.empty() && mRest.front() == ch;
	}

	bool TryNull()
	{
		SkipWs();
		if (mRest.starts_with("null"))
		{
			mRest.remove_prefix(4);
			return true;
		}
		return false;
	}

	bool Bool(bool& out)
	{
		SkipWs();
		if (mRest.starts_with("true"))
		{
			mRest.remove_prefix(4);
			out = true;
			return true;
		}
		if (mRest.starts_with("false"))
		{
			mRest.remove_prefix(5);
			out = false;
			return true;
		}
		return false;
	}

	bool Int64(std::int64_t& out)
	{
		SkipWs();
		if (mRest.empty())
			return false;
		const char* begin = mRest.data();
		const char* end = begin + mRest.size();
		std::int64_t val = 0;
		const auto res = std::from_chars(begin, end, val);
		if (res.ec != std::errc{} || res.ptr == begin)
			return false;
		mRest.remove_prefix(static_cast<std::size_t>(res.ptr - begin));
		out = val;
		return true;
	}

	bool UInt64(std::uint64_t& out)
	{
		SkipWs();
		if (mRest.empty())
			return false;
		const char* begin = mRest.data();
		const char* end = begin + mRest.size();
		std::uint64_t val = 0;
		const auto res = std::from_chars(begin, end, val);
		if (res.ec != std::errc{} || res.ptr == begin)
			return false;
		mRest.remove_prefix(static_cast<std::size_t>(res.ptr - begin));
		out = val;
		return true;
	}

	bool Int(int& out)
	{
		std::int64_t v = 0;
		if (!Int64(v))
			return false;
		out = static_cast<int>(v);
		return true;
	}

	bool String(std::string& out)
	{
		SkipWs();
		if (mRest.empty() || mRest.front() != '"')
			return false;
		mRest.remove_prefix(1);
		out.clear();
		while (!mRest.empty())
		{
			const char ch = mRest.front();
			mRest.remove_prefix(1);
			if (ch == '"')
				return true;
			if (ch == '\\')
			{
				if (mRest.empty())
					return false;
				const char esc = mRest.front();
				mRest.remove_prefix(1);
				switch (esc)
				{
				case '"': out.push_back('"'); break;
				case '\\': out.push_back('\\'); break;
				case '/': out.push_back('/'); break;
				case 'b': out.push_back('\b'); break;
				case 'f': out.push_back('\f'); break;
				case 'n': out.push_back('\n'); break;
				case 'r': out.push_back('\r'); break;
				case 't': out.push_back('\t'); break;
				case 'u':
				{
					std::uint32_t u1 = 0;
					if (!ReadHex4(u1))
						return false;
					if (u1 >= 0xD800u && u1 <= 0xDBFFu && mRest.starts_with("\\u"))
					{
						mRest.remove_prefix(2);
						std::uint32_t u2 = 0;
						if (!ReadHex4(u2) || u2 < 0xDC00u || u2 > 0xDFFFu)
							return false;
						const std::uint32_t cp = 0x10000u + (((u1 - 0xD800u) << 10) | (u2 - 0xDC00u));
						AppendUtf8(out, cp);
					}
					else
					{
						AppendUtf8(out, u1);
					}
					break;
				}
				default:
					return false;
				}
			}
			else
			{
				out.push_back(ch);
			}
		}
		return false;
	}

	template<class Fn>
	bool Object(Fn&& onField)
	{
		if (!Consume('{'))
			return false;
		if (Consume('}'))
			return true;
		for (;;)
		{
			std::string key;
			if (!String(key) || !Consume(':'))
				return false;
			if (!onField(std::string_view(key)))
				return false;
			if (Consume('}'))
				return true;
			if (!Consume(','))
				return false;
		}
	}

	template<class Fn>
	bool Array(Fn&& onElem)
	{
		if (!Consume('['))
			return false;
		if (Consume(']'))
			return true;
		for (;;)
		{
			if (!onElem())
				return false;
			if (Consume(']'))
				return true;
			if (!Consume(','))
				return false;
		}
	}

	bool SkipValue(int depth = 0)
	{
		if (depth > 32)
			return false;
		SkipWs();
		if (mRest.empty())
			return false;
		const char ch = mRest.front();
		if (ch == '"')
		{
			std::string ignored;
			return String(ignored);
		}
		if (ch == '{')
			return Object([&](std::string_view) { return SkipValue(depth + 1); });
		if (ch == '[')
			return Array([&]() { return SkipValue(depth + 1); });
		if (ch == 't' || ch == 'f')
		{
			bool ignored = false;
			return Bool(ignored);
		}
		if (ch == 'n')
			return TryNull();
		if (ch == '-' || (ch >= '0' && ch <= '9'))
		{
			while (!mRest.empty() && std::string_view("0123456789+-.eE").find(mRest.front()) != std::string_view::npos)
				mRest.remove_prefix(1);
			return true;
		}
		return false;
	}

private:
	bool ReadHex4(std::uint32_t& out)
	{
		if (mRest.size() < 4)
			return false;
		std::uint32_t val = 0;
		for (int i = 0; i < 4; ++i)
		{
			const char c = mRest[static_cast<std::size_t>(i)];
			std::uint32_t d = 0;
			if (c >= '0' && c <= '9') d = static_cast<std::uint32_t>(c - '0');
			else if (c >= 'a' && c <= 'f') d = static_cast<std::uint32_t>(c - 'a' + 10);
			else if (c >= 'A' && c <= 'F') d = static_cast<std::uint32_t>(c - 'A' + 10);
			else return false;
			val = (val << 4) | d;
		}
		mRest.remove_prefix(4);
		out = val;
		return true;
	}

	std::string_view mRest;
};

inline bool ReadAugment(JsonReader& r, HeldAugment& out)
{
	bool origin = false;
	return r.Object([&](std::string_view key)
	{
		if (key == "tier") return r.Int(out.tier);
		if (key == "id") return r.String(out.id);
		if (key == "from_transmutation") return origin = r.Bool(out.fromTransmutation);
		return r.SkipValue();
	}) && origin && out.tier >= 1 && out.tier <= 3 && !out.id.empty();
}

inline bool ReadSeatSummary(JsonReader& r, SeatSummary& out)
{
	out = {};
	return r.Object([&](std::string_view key)
	{
		if (key == "seat_id") return r.Int(out.seatId);
		if (key == "last_nickname") return r.String(out.lastNickname);
		if (key == "coop_partner_nickname")
		{
			if (r.TryNull()) { out.coopPartnerNickname.clear(); return true; }
			return r.String(out.coopPartnerNickname);
		}
		if (key == "level") return r.Int(out.level);
		if (key == "card_slot_limit") return r.Int(out.cardSlotLimit);
		if (key == "unlocked_plant_count") return r.Int(out.unlockedPlantCount);
		if (key == "core_hexes")
		{
			out.coreHexes.clear();
			return r.Array([&]()
			{
				HeldAugment entry;
				if (!ReadAugment(r, entry))
					return false;
				out.coreHexes.push_back(std::move(entry));
				return true;
			});
		}
		return r.SkipValue();
	});
}

inline bool ReadRunSummary(JsonReader& r, RunSummary& out)
{
	out = {};
	return r.Object([&](std::string_view key)
	{
		if (key == "difficulty") return r.Int(out.difficulty);
		if (key == "difficulty_name") return r.String(out.difficultyName);
		if (key == "stage_index") return r.Int(out.stageIndex);
		if (key == "total_stages") return r.Int(out.totalStages);
		if (key == "seat_count") return r.Int(out.seatCount);
		if (key == "lawn_rows") return r.Int(out.lawnRows);
		if (key == "used_mower_rows")
		{
			std::uint64_t v = 0;
			if (!r.UInt64(v)) return false;
			out.usedMowerRows = static_cast<unsigned>(v);
			return true;
		}
		if (key == "mowers_remaining") return r.Int(out.mowersRemaining);
		if (key == "mowers_total") return r.Int(out.mowersTotal);
		if (key == "active_mutator_id")
		{
			if (r.TryNull()) { out.activeMutatorId.clear(); return true; }
			return r.String(out.activeMutatorId);
		}
		if (key == "enemy_hexes")
		{
			out.enemyHexes.clear();
			return r.Array([&]()
			{
				std::string id;
				if (!r.String(id)) return false;
				out.enemyHexes.push_back(std::move(id));
				return true;
			});
		}
		if (key == "seats")
		{
			out.seats.clear();
			return r.Array([&]()
			{
				SeatSummary seat;
				if (!ReadSeatSummary(r, seat)) return false;
				out.seats.push_back(std::move(seat));
				return true;
			});
		}
		return r.SkipValue();
	});
}
} // namespace Detail

inline bool ParseSettings(std::string_view json, Settings& out)
{
	out = {};
	Detail::JsonReader r(json);
	const bool ok = r.Object([&](std::string_view key)
	{
		if (key == "client_uid") return r.String(out.clientUid);
		if (key == "cloud_save_key")
		{
			if (r.TryNull()) { out.cloudSaveKey.clear(); return true; }
			return r.String(out.cloudSaveKey);
		}
		return r.SkipValue();
	});
	return ok && r.Eof() && !out.clientUid.empty();
}

inline bool ParseAuthResult(std::string_view json, AuthResult& out)
{
	out = {};
	Detail::JsonReader r(json);
	const bool ok = r.Object([&](std::string_view key)
	{
		if (key == "valid") return r.Bool(out.valid);
		if (key == "error")
		{
			if (r.TryNull()) { out.error.clear(); return true; }
			return r.String(out.error);
		}
		if (key == "max_slots") return r.Int(out.maxSlots);
		if (key == "slots")
		{
			out.slots.clear();
			return r.Array([&]()
			{
				SlotInfo slot;
				const bool slotOk = r.Object([&](std::string_view sk)
				{
					if (sk == "slot_index") return r.Int(slot.slotIndex);
					if (sk == "save_code") return r.String(slot.saveCode);
					if (sk == "summary") return Detail::ReadRunSummary(r, slot.summary);
					if (sk == "updated_at")
					{
						if (r.Peek('"')) return r.String(slot.updatedAtText);
						return r.Int64(slot.updatedAt);
					}
					if (sk == "snapshot_seq") return r.UInt64(slot.snapshotSeq);
					return r.SkipValue();
				});
				if (!slotOk) return false;
				out.slots.push_back(std::move(slot));
				return true;
			});
		}
		return r.SkipValue();
	});
	return ok && r.Eof();
}

inline bool ParseRoomState(std::string_view json, RoomState& out)
{
	out = {};
	Detail::JsonReader r(json);
	const bool ok = r.Object([&](std::string_view key)
	{
		if (key == "is_resumed_room") return r.Bool(out.isResumedRoom);
		if (key == "resume_save_code")
		{
			if (r.TryNull()) { out.resumeSaveCode.clear(); return true; }
			return r.String(out.resumeSaveCode);
		}
		if (key == "resume_stage_index") return r.Int(out.resumeStageIndex);
		if (key == "resume_total_stages") return r.Int(out.resumeTotalStages);
		if (key == "resume_mowers_remaining") return r.Int(out.resumeMowersRemaining);
		if (key == "resume_mowers_total") return r.Int(out.resumeMowersTotal);
		if (key == "recommended_coop_seat")
		{
			if (r.TryNull()) { out.recommendedCoopSeat = 0; return true; }
			return r.Int(out.recommendedCoopSeat);
		}
		if (key == "save_seat_preview")
		{
			out.seatPreviews.clear();
			return r.Array([&]()
			{
				SeatSummary seat;
				if (!Detail::ReadSeatSummary(r, seat)) return false;
				out.seatPreviews.push_back(std::move(seat));
				return true;
			});
		}
		if (key == "missing_extensions")
		{
			out.missingExtensions.clear();
			return r.Array([&]()
			{
				MissingExtension item;
				const bool itemOk = r.Object([&](std::string_view mk)
				{
					if (mk == "seat_id") return r.Int(item.seatId);
					if (mk == "player_name") return r.String(item.playerName);
					if (mk == "is_coop_partner") return r.Bool(item.isCoopPartner);
					if (mk == "missing_slots")
					{
						item.missingSlots.clear();
						return r.Array([&]()
						{
							int slot = 0;
							if (!r.Int(slot) || slot < 0 || slot >= 64) return false;
							item.missingSlots.push_back(slot);
							return true;
						});
					}
					return r.SkipValue();
				});
				if (!itemOk) return false;
				out.missingExtensions.push_back(std::move(item));
				return true;
			});
		}
		return r.SkipValue();
	});
	return ok && r.Eof();
}

inline bool ParseRestoreBuild(std::string_view json, RestoreBuild& out)
{
	const int savedSeat = out.seatId;
	const std::string savedRunId = out.runId;
	const int savedStage = out.stageIndex;
	out = {};
	out.seatId = savedSeat;
	out.runId = savedRunId;
	out.stageIndex = savedStage;
	Detail::JsonReader r(json);
	const bool ok = r.Object([&](std::string_view key)
	{
		if (key == "owned_seeds")
		{
			out.ownedSeeds.clear();
			return r.Array([&]()
			{
				int seed = 0;
				if (!r.Int(seed)) return false;
				out.ownedSeeds.push_back(seed);
				return true;
			});
		}
		if (key == "held_augments")
		{
			out.heldAugments.clear();
			return r.Array([&]()
			{
				HeldAugment entry;
				if (!Detail::ReadAugment(r, entry)) return false;
				out.heldAugments.push_back(std::move(entry));
				return true;
			});
		}
		if (key == "transmutation_used") return r.Bool(out.transmutationUsed);
		if (key == "base_seed_slots") return r.Int(out.baseSeedSlots);
		if (key == "bonus_slot_index") return r.Int(out.bonusSlotIndex);
		if (key == "skip_stage_rewards") return r.Bool(out.skipStageRewards);
		return r.SkipValue();
	});
	return ok && r.Eof();
}

inline bool ParseProfileSyncResponse(std::string_view json, ProfileSyncResult& out)
{
	out = {};
	Detail::JsonReader r(json);
	const bool ok = r.Object([&](std::string_view key)
	{
		if (key == "revision") return r.UInt64(out.revision);
		if (key == "changed") return r.Bool(out.changed);
		if (key == "updated_at") return r.Int64(out.updatedAt);
		if (key == "device_count") return r.Int(out.deviceCount);
		if (key == "max_devices") return r.Int(out.maxDevices);
		if (key == "profile")
		{
			if (r.TryNull())
				return true;
			return r.Object([&](std::string_view pk)
			{
				if (pk == "plant_stars")
				{
					if (r.TryNull())
						return true;
					return r.Object([&](std::string_view plantKey)
					{
						if (r.TryNull())
							return true;
						std::string plantStr(plantKey);
						return r.Object([&](std::string_view statKey)
						{
							std::int64_t val = 0;
							if (!r.Int64(val))
								return false;
							if (val > 0)
								out.profile.plantStars[plantStr][std::string(statKey)] = val;
							return true;
						});
					});
				}
				if (pk == "custom_minigames")
				{
					if (r.TryNull())
						return true;
					return r.Object([&](std::string_view modeKey)
					{
						std::uint64_t val = 0;
						if (!r.UInt64(val))
							return false;
						if (val > 0)
						{
							const auto clamped = val > 0xFFFFFFFFull ? 0xFFFFFFFFu : static_cast<std::uint32_t>(val);
							out.profile.customMinigames[std::string(modeKey)] = clamped;
						}
						return true;
					});
				}
				if (pk == "quick_chat")
				{
					if (r.TryNull())
						return true;
					QuickChatData qc;
					const bool qcOk = r.Object([&](std::string_view qk)
					{
						if (qk == "updated_at")
						{
							std::int64_t ts = 0;
							if (!r.Int64(ts))
								return false;
							qc.updatedAt = ts < 0 ? 0 : ts;
							return true;
						}
						if (qk == "items")
						{
							if (r.TryNull())
								return true;
							qc.items.clear();
							return r.Array([&]()
							{
								std::string item;
								if (!r.String(item))
									return false;
								qc.items.push_back(std::move(item));
								return true;
							});
						}
						return r.SkipValue();
					});
					if (!qcOk)
						return false;
					out.profile.quickChat = std::move(qc);
					return true;
				}
				return r.SkipValue();
			});
		}
		return r.SkipValue();
	});
	out.ok = ok && r.Eof();
	return out.ok;
}
} // namespace RelayCloudSave
