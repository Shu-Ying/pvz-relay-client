#include "RelaySyncV2.h"
#include "ConstEnums.h"

#include <algorithm>
#include <cstring>
#include <limits>
#include <zlib.h>

namespace RelaySyncV2
{
namespace
{
void PushU8(std::vector<uint8_t>& out, uint8_t v) { out.push_back(v); }
void PushI8(std::vector<uint8_t>& out, int8_t v) { out.push_back(static_cast<uint8_t>(v)); }
void PushU16(std::vector<uint8_t>& out, uint16_t v)
{
	out.push_back(static_cast<uint8_t>(v & 0xFF));
	out.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
}
void PushI16(std::vector<uint8_t>& out, int16_t v) { PushU16(out, static_cast<uint16_t>(v)); }
void PushU32(std::vector<uint8_t>& out, uint32_t v)
{
	out.push_back(static_cast<uint8_t>(v & 0xFF));
	out.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
	out.push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
	out.push_back(static_cast<uint8_t>((v >> 24) & 0xFF));
}
void PushI32(std::vector<uint8_t>& out, int32_t v) { PushU32(out, static_cast<uint32_t>(v)); }
void PushI64(std::vector<uint8_t>& out, int64_t v)
{
	const auto u = static_cast<uint64_t>(v);
	for (int i = 0; i < 8; ++i)
		out.push_back(static_cast<uint8_t>((u >> (i * 8)) & 0xFF));
}

struct Reader
{
	std::span<const uint8_t> data;
	size_t pos = 0;

	bool ReadU8(uint8_t& out)
	{
		if (pos + 1 > data.size()) return false;
		out = data[pos++];
		return true;
	}
	bool ReadI8(int8_t& out)
	{
		uint8_t v = 0;
		if (!ReadU8(v)) return false;
		out = static_cast<int8_t>(v);
		return true;
	}
	bool ReadU16(uint16_t& out)
	{
		if (pos + 2 > data.size()) return false;
		out = static_cast<uint16_t>(data[pos]) | (static_cast<uint16_t>(data[pos + 1]) << 8);
		pos += 2;
		return true;
	}
	bool ReadI16(int16_t& out)
	{
		uint16_t v = 0;
		if (!ReadU16(v)) return false;
		out = static_cast<int16_t>(v);
		return true;
	}
	bool ReadU32(uint32_t& out)
	{
		if (pos + 4 > data.size()) return false;
		out = static_cast<uint32_t>(data[pos])
			| (static_cast<uint32_t>(data[pos + 1]) << 8)
			| (static_cast<uint32_t>(data[pos + 2]) << 16)
			| (static_cast<uint32_t>(data[pos + 3]) << 24);
		pos += 4;
		return true;
	}
	bool ReadI32(int32_t& out)
	{
		uint32_t v = 0;
		if (!ReadU32(v)) return false;
		out = static_cast<int32_t>(v);
		return true;
	}
	bool ReadI64(int64_t& out)
	{
		if (pos + 8 > data.size()) return false;
		uint64_t u = 0;
		for (int i = 0; i < 8; ++i)
			u |= static_cast<uint64_t>(data[pos + i]) << (i * 8);
		pos += 8;
		out = static_cast<int64_t>(u);
		return true;
	}
	bool ReadBytes(size_t len, std::vector<uint8_t>& out)
	{
		if (pos + len > data.size()) return false;
		out.assign(data.begin() + pos, data.begin() + pos + len);
		pos += len;
		return true;
	}
};

void WriteClip(std::vector<uint8_t>& out, const AnimClip& c)
{
	PushU16(out, c.start);
	PushU16(out, c.count);
	PushI16(out, c.rate_q8);
	PushU8(out, c.phase);
	PushU8(out, c.loop);
	PushU8(out, c.blend_ticks);
	PushU8(out, static_cast<uint8_t>(c.styles.size()));
	for (const auto& style : c.styles)
	{
		PushU8(out, style.index);
		PushI8(out, style.group);
		PushU8(out, style.image);
	}
}

bool ReadClip(Reader& r, AnimClip& c)
{
	uint8_t count = 0;
	if (!r.ReadU16(c.start) || !r.ReadU16(c.count) || !r.ReadI16(c.rate_q8) ||
		!r.ReadU8(c.phase) || !r.ReadU8(c.loop) || c.loop > 5 ||
		!r.ReadU8(c.blend_ticks) || !r.ReadU8(count)) return false;
	c.styles.resize(count);
	for (auto& style : c.styles)
		if (!r.ReadU8(style.index) || !r.ReadI8(style.group) || !r.ReadU8(style.image)) return false;
	return true;
}

void WritePlantClips(std::vector<uint8_t>& out, const PlantClips& clips)
{
	uint8_t mask = 0;
	for (size_t i = 0; i < clips.size(); ++i)
		if (clips[i].count) mask |= 1u << i;
	PushU8(out, mask);
	for (const auto& clip : clips)
		if (clip.count) WriteClip(out, clip);
}

bool ReadPlantClips(Reader& r, PlantClips& clips)
{
	uint8_t mask = 0;
	if (!r.ReadU8(mask) || mask > 15) return false;
	for (size_t i = 0; i < clips.size(); ++i)
		if ((mask & (1u << i)) && !ReadClip(r, clips[i])) return false;
	return true;
}

void WriteSlot(std::vector<uint8_t>& out, const SeedSlotDelta& s)
{
	PushU8(out, s.slot_idx);
	PushU8(out, s.seed_type);
	PushU8(out, s.imitater_type);
	PushU8(out, s.charges);
	PushU8(out, s.flags);
	PushU16(out, s.cd_remaining_cs);
	PushU16(out, s.cd_total_cs);
	PushU16(out, s.cost);
	PushU8(out, s.slide);
	PushU8(out, s.burst);
	PushU8(out, s.stars);
}

bool ReadSlot(Reader& r, SeedSlotDelta& s)
{
	return r.ReadU8(s.slot_idx) && r.ReadU8(s.seed_type) && r.ReadU8(s.imitater_type)
		&& r.ReadU8(s.charges) && r.ReadU8(s.flags)
		&& r.ReadU16(s.cd_remaining_cs) && r.ReadU16(s.cd_total_cs)
		&& r.ReadU16(s.cost) && r.ReadU8(s.slide) && r.ReadU8(s.burst) && r.ReadU8(s.stars);
}

void WriteLootItem(std::vector<uint8_t>& out, const LootItem& item)
{
	PushU16(out, item.coin_id);
	PushU8(out, item.kind);
	PushU8(out, item.motion_type);
	PushU8(out, item.seed_type);
	PushI16(out, item.start_x_q4);
	PushI16(out, item.start_y_q4);
	PushI16(out, item.end_x_q4);
	PushI16(out, item.end_y_q4);
	PushU32(out, item.spawn_tick);
	PushU16(out, item.scale_q8);
	PushU8(out, item.alpha);
	PushU8(out, item.flags);
	PushU8(out, item.imitater);
	PushU8(out, item.width);
	PushU8(out, item.height);
}

bool ReadLootItem(Reader& r, LootItem& item)
{
	return r.ReadU16(item.coin_id) && r.ReadU8(item.kind) && r.ReadU8(item.motion_type)
		&& r.ReadU8(item.seed_type) && r.ReadI16(item.start_x_q4) && r.ReadI16(item.start_y_q4)
		&& r.ReadI16(item.end_x_q4) && r.ReadI16(item.end_y_q4) && r.ReadU32(item.spawn_tick)
		&& r.ReadU16(item.scale_q8) && r.ReadU8(item.alpha) && r.ReadU8(item.flags)
		&& r.ReadU8(item.imitater) && r.ReadU8(item.width) && r.ReadU8(item.height);
}
} // namespace

uint16_t SyncFramePayloadV2::SectionMask() const
{
	uint16_t mask = 0;
	if (env_hud) mask |= SecEnvHud;
	if (plants) mask |= SecPlants;
	if (zombies) mask |= SecZombies;
	if (proj_events) mask |= SecProjEvents;
	if (loot_events) mask |= SecLootEvents;
	if (grid_and_fx) mask |= SecGridAndFx;
	if (coop_ext) mask |= SecCoopExt;
	if (custom_sprites) mask |= SecCustomSprites;
	return mask;
}

void WriteHeader(const RelaySyncHeaderV2& hdr, std::vector<uint8_t>& out)
{
	PushU8(out, hdr.magic[0]);
	PushU8(out, hdr.magic[1]);
	PushU8(out, hdr.version_flags);
	PushU8(out, hdr.codec_and_seat);
	PushU16(out, hdr.raw_payload_len);
	PushU16(out, hdr.epoch_id);
	PushU16(out, hdr.section_mask);
	PushU16(out, hdr.bundle_count);
	PushU32(out, hdr.frame_seq);
	PushU32(out, hdr.base_seq);
	PushU32(out, hdr.board_tick);
}

DecodeError ParseHeader(std::span<const uint8_t> bytes, RelaySyncHeaderV2& out)
{
	if (bytes.size() < HeaderSize)
		return DecodeError::Truncated;
	if (bytes[0] != MagicFrame[0] || bytes[1] != MagicFrame[1])
		return DecodeError::InvalidMagic;
	const uint8_t vf = bytes[2];
	const uint8_t version = vf & 0x0F;
	if (version != ProtocolVersion)
		return DecodeError::UnsupportedVersion;
	const uint8_t cs = bytes[3];
	if ((cs & 0xC0) != 0)
		return DecodeError::InvalidHeader;
	const uint8_t codec = cs & 0x03;
	if (codec > CodecLz4)
		return DecodeError::UnsupportedCodec;
	const uint8_t fxTier = (cs >> 2) & 0x03;
	if (fxTier > 2)
		return DecodeError::InvalidHeader;

	Reader r{bytes, 4};
	RelaySyncHeaderV2 h{};
	h.magic[0] = MagicFrame[0];
	h.magic[1] = MagicFrame[1];
	h.version_flags = vf;
	h.codec_and_seat = cs;
	if (!r.ReadU16(h.raw_payload_len) || !r.ReadU16(h.epoch_id) || !r.ReadU16(h.section_mask)
		|| !r.ReadU16(h.bundle_count) || !r.ReadU32(h.frame_seq) || !r.ReadU32(h.base_seq)
		|| !r.ReadU32(h.board_tick))
		return DecodeError::Truncated;

	if (h.epoch_id == 0 || h.frame_seq == 0)
		return DecodeError::InvalidHeader;
	if ((h.section_mask & ~AllSectionsMask) != 0)
		return DecodeError::InvalidHeader;

	const bool isBundle = (vf & FlagBundle) != 0;
	const bool isIFrame = (vf & FlagIFrame) != 0;
	const bool isCompressed = (vf & FlagCompressed) != 0;
	if (isBundle)
	{
		if (isCompressed || h.raw_payload_len != 0 || h.bundle_count == 0)
			return DecodeError::InvalidHeader;
	}
	else
	{
		if (h.bundle_count != 0)
			return DecodeError::InvalidHeader;
		if (h.raw_payload_len > MaxRawPayloadLen)
			return DecodeError::PayloadTooLarge;
		if (isIFrame && h.base_seq != 0)
			return DecodeError::InvalidHeader;
		if (!isIFrame && h.base_seq == 0)
			return DecodeError::InvalidHeader;
		if (!isCompressed && codec != CodecRaw)
			return DecodeError::InvalidHeader;
	}
	out = h;
	return DecodeError::Ok;
}

std::array<uint8_t, ReqIframeSize> EncodeReqIframe(const ReqIframeV2& msg)
{
	return {
		MagicReqIframe[0], MagicReqIframe[1], ProtocolVersion,
		static_cast<uint8_t>(msg.seat_index & 0x03),
		static_cast<uint8_t>(msg.expected_epoch & 0xFF),
		static_cast<uint8_t>((msg.expected_epoch >> 8) & 0xFF),
	};
}

DecodeError DecodeReqIframe(std::span<const uint8_t> bytes, ReqIframeV2& out)
{
	if (bytes.size() < ReqIframeSize) return DecodeError::Truncated;
	if (bytes.size() > ReqIframeSize) return DecodeError::TrailingBytes;
	if (bytes[0] != MagicReqIframe[0] || bytes[1] != MagicReqIframe[1]) return DecodeError::InvalidMagic;
	if (bytes[2] != ProtocolVersion) return DecodeError::UnsupportedVersion;
	if (bytes[3] > MaxSeatIndex) return DecodeError::InvalidHeader;
	out.seat_index = bytes[3];
	out.expected_epoch = static_cast<uint16_t>(bytes[4]) | (static_cast<uint16_t>(bytes[5]) << 8);
	return DecodeError::Ok;
}

std::array<uint8_t, SyncNackSize> EncodeSyncNack(const SyncNackV2& msg)
{
	return {
		MagicSyncNack[0], MagicSyncNack[1], ProtocolVersion,
		static_cast<uint8_t>(msg.seat_index & 0x03),
		static_cast<uint8_t>(msg.epoch_id & 0xFF),
		static_cast<uint8_t>((msg.epoch_id >> 8) & 0xFF),
		static_cast<uint8_t>(msg.last_good_seq & 0xFF),
		static_cast<uint8_t>((msg.last_good_seq >> 8) & 0xFF),
		static_cast<uint8_t>((msg.last_good_seq >> 16) & 0xFF),
		static_cast<uint8_t>((msg.last_good_seq >> 24) & 0xFF),
	};
}

DecodeError DecodeSyncNack(std::span<const uint8_t> bytes, SyncNackV2& out)
{
	if (bytes.size() < SyncNackSize) return DecodeError::Truncated;
	if (bytes.size() > SyncNackSize) return DecodeError::TrailingBytes;
	if (bytes[0] != MagicSyncNack[0] || bytes[1] != MagicSyncNack[1]) return DecodeError::InvalidMagic;
	if (bytes[2] != ProtocolVersion) return DecodeError::UnsupportedVersion;
	if (bytes[3] > MaxSeatIndex) return DecodeError::InvalidHeader;
	Reader r{bytes, 4};
	out.seat_index = bytes[3];
	if (!r.ReadU16(out.epoch_id) || !r.ReadU32(out.last_good_seq))
		return DecodeError::Truncated;
	return DecodeError::Ok;
}

std::array<uint8_t, CursorSubSize> EncodeCursorSub(const CursorSubV2& msg)
{
	const uint8_t verSeat = (ProtocolVersion & 0x0F) | static_cast<uint8_t>((msg.target_seat & 0x0F) << 4);
	return {
		MagicCursorSub[0], MagicCursorSub[1], verSeat, msg.switch_gen,
		static_cast<uint8_t>(msg.have_epoch & 0xFF),
		static_cast<uint8_t>((msg.have_epoch >> 8) & 0xFF),
		static_cast<uint8_t>(msg.have_seq & 0xFF),
		static_cast<uint8_t>((msg.have_seq >> 8) & 0xFF),
		static_cast<uint8_t>((msg.have_seq >> 16) & 0xFF),
		static_cast<uint8_t>((msg.have_seq >> 24) & 0xFF),
		static_cast<uint8_t>(msg.flags & 0xFF),
		static_cast<uint8_t>((msg.flags >> 8) & 0xFF),
	};
}

DecodeError DecodeCursorSub(std::span<const uint8_t> bytes, CursorSubV2& out)
{
	if (bytes.size() < CursorSubSize) return DecodeError::Truncated;
	if (bytes.size() > CursorSubSize) return DecodeError::TrailingBytes;
	if (bytes[0] != MagicCursorSub[0] || bytes[1] != MagicCursorSub[1]) return DecodeError::InvalidMagic;
	if ((bytes[2] & 0x0F) != ProtocolVersion) return DecodeError::UnsupportedVersion;
	if ((bytes[2] >> 4) > 4) return DecodeError::InvalidHeader;
	out.target_seat = static_cast<uint8_t>(bytes[2] >> 4);
	out.switch_gen = bytes[3];
	Reader r{bytes, 4};
	if (!r.ReadU16(out.have_epoch) || !r.ReadU32(out.have_seq) || !r.ReadU16(out.flags))
		return DecodeError::Truncated;
	return DecodeError::Ok;
}

DecodeError EncodePayload(const SyncFramePayloadV2& payload, std::vector<uint8_t>& out)
{
	out.clear();
	out.reserve(256);

	if (payload.env_hud)
	{
		const auto& env = *payload.env_hud;
		uint16_t subMask = 0;
		if (env.core) subMask |= EnvSubCore;
		if (env.score) subMask |= EnvSubScore;
		if (env.terrain) subMask |= EnvSubTerrain;
		if (env.slots) subMask |= EnvSubSlots;
		if (env.boss) subMask |= EnvSubBoss;
		PushU16(out, subMask);
		if (env.core)
		{
			PushI32(out, env.core->sun);
			PushU16(out, env.core->wave);
			PushU16(out, env.core->total_waves);
			PushU8(out, env.core->game_mode);
			PushU8(out, env.core->flags);
			PushU8(out, env.core->progress);
			PushU8(out, env.core->waves_per_flag);
			PushU8(out, env.core->flag_raise);
		}
		if (env.score)
		{
			PushI64(out, env.score->team_score);
			PushU8(out, env.score->rush_layers);
			PushU16(out, env.score->rush_mult_bp);
			PushU32(out, env.score->rush_remaining_ms);
			PushU16(out, env.score->hoard_cur);
			PushU16(out, env.score->hoard_cap);
		}
		if (env.terrain)
		{
			if (env.terrain->ice_lanes.size() > 6) return DecodeError::CountOutOfBounds;
			const bool hasTheme = (env.terrain->weather_kind & WeatherMapTheme) != 0 && env.terrain->map_theme != 0;
			const uint8_t wireWeather = hasTheme
				? static_cast<uint8_t>(env.terrain->weather_kind | WeatherMapTheme)
				: static_cast<uint8_t>(env.terrain->weather_kind & ~WeatherMapTheme);
			PushU8(out, env.terrain->bg_type);
			PushU8(out, wireWeather);
			PushU8(out, env.terrain->dark_alpha);
			PushU8(out, static_cast<uint8_t>(env.terrain->ice_lanes.size()));
			for (const auto& lane : env.terrain->ice_lanes)
			{
				PushU8(out, lane.row);
				PushI16(out, lane.min_x_q4);
			}
			if (env.terrain->weather_kind & WeatherFog)
			{
				PushU8(out, env.terrain->fog_left);
				PushI16(out, env.terrain->fog_offset_q4);
				for (auto alpha : env.terrain->fog_alpha) PushU8(out, alpha);
			}
			if (env.terrain->weather_kind & WeatherFullPool)
			{
				if (env.terrain->driftwood.size() > 64) return DecodeError::CountOutOfBounds;
				PushU8(out, static_cast<uint8_t>(env.terrain->driftwood.size()));
				for (const auto& dw : env.terrain->driftwood)
				{
					PushI16(out, dw.x_q4);
					PushI16(out, dw.y_q4);
					PushI16(out, dw.angle_q7);
					PushU8(out, dw.kind);
					PushU8(out, dw.value);
				}
			}
			if (env.terrain->weather_kind & WeatherAcidRain)
			{
				PushU8(out, env.terrain->acid_shade);
				PushU16(out, env.terrain->acid_ticks_left);
			}
			if (env.terrain->weather_kind & WeatherWaterway)
			{
				PushU8(out, env.terrain->waterway_flags);
				for (const uint16_t rowMask : env.terrain->waterway_pool_mask)
					PushU16(out, rowMask);
				if (env.terrain->waterway_flags & 1u)
				{
					for (const uint8_t pos : env.terrain->waterway_track_pos) PushU8(out, pos);
					for (const uint8_t owner : env.terrain->waterway_track_owner) PushU8(out, owner);
				}
			}
			if (env.terrain->weather_kind & WeatherSnowDetails)
			{
				PushU8(out, env.terrain->snow_frozen_pool);
				PushU16(out, env.terrain->snow_phase);
				PushU8(out, env.terrain->snow_fade);
				PushU8(out, env.terrain->snow_slide_ticks);
				PushU16(out, env.terrain->snow_slide_columns);
			}
			if (hasTheme)
			{
				PushU8(out, env.terrain->map_theme);
			}
		}
		if (env.slots)
		{
			if (env.slots->slots.size() > 12) return DecodeError::CountOutOfBounds;
			PushU16(out, env.slots->glove_cd_ms);
			PushU8(out, env.slots->slot_count);
			PushU8(out, env.slots->tools);
			PushU8(out, static_cast<uint8_t>(env.slots->slots.size()));
			for (const auto& s : env.slots->slots)
				WriteSlot(out, s);
		}
		if (env.boss)
		{
			PushU32(out, env.boss->boss_hp);
			PushU32(out, env.boss->boss_max_hp);
			PushU8(out, env.boss->action_kind);
			PushI8(out, env.boss->action_row);
			PushI8(out, env.boss->action_col);
			PushU8(out, env.boss->warn_mask);
			PushU32(out, env.boss->action_remaining_ms);
			PushU16(out, env.boss->warn_progress_bp);
		}
	}

	if (payload.plants)
	{
		const auto& pl = *payload.plants;
		if (pl.spawns.size() > 512 || pl.patches.size() > 512 || pl.removes.size() > 512)
			return DecodeError::CountOutOfBounds;
		PushU16(out, static_cast<uint16_t>(pl.spawns.size()));
		PushU16(out, static_cast<uint16_t>(pl.patches.size()));
		PushU16(out, static_cast<uint16_t>(pl.removes.size()));
		for (const auto& s : pl.spawns)
		{
			PushU16(out, s.plant_id);
			PushU8(out, s.row);
			PushU8(out, s.col);
			PushU8(out, s.layer);
			PushU8(out, s.seed_type);
			PushU8(out, s.imitater_type);
			PushU8(out, s.star_and_flags);
			PushI32(out, s.hp);
			PushI32(out, s.max_hp);
			PushU16(out, s.armor);
			PushU16(out, s.max_armor);
			PushU8(out, s.action_tag);
			PushU8(out, s.visual_flags);
			WritePlantClips(out, s.clips);
		}
		for (const auto& p : pl.patches)
		{
			PushU16(out, p.plant_id);
			PushU8(out, p.dirty_bits);
			if (p.dirty_bits & PlantDirtyAction)
			{
				PushU8(out, p.action_tag);
				WritePlantClips(out, p.clips);
			}
			if (p.dirty_bits & PlantDirtyHealth)
			{
				PushI32(out, p.hp);
				PushU16(out, p.armor);
			}
			if (p.dirty_bits & PlantDirtyElement)
			{
				PushU8(out, p.elem_type);
				PushU16(out, p.elem_gauge_bp);
			}
			if (p.dirty_bits & PlantDirtyRolling)
			{
				PushI16(out, p.roll_x_q4);
				PushI16(out, p.roll_y_q4);
			}
			if (p.dirty_bits & PlantDirtyVisual)
			{
				PushU8(out, p.visual_flags);
			}
		}
		for (const auto& rm : pl.removes)
		{
			PushU16(out, rm.plant_id);
			PushU8(out, rm.remove_reason);
		}
	}

	if (payload.zombies)
	{
		const auto& zb = *payload.zombies;
		if (zb.spawns.size() > 512 || zb.patches.size() > 512 || zb.removes.size() > 512)
			return DecodeError::CountOutOfBounds;
		PushU16(out, static_cast<uint16_t>(zb.spawns.size()));
		PushU16(out, static_cast<uint16_t>(zb.patches.size()));
		PushU16(out, static_cast<uint16_t>(zb.removes.size()));
		for (const auto& s : zb.spawns)
		{
			if (s.track_bitmap.size() > 24 || s.track_groups.size() > 64)
				return DecodeError::CountOutOfBounds;
			PushU16(out, s.zombie_id);
			PushU8(out, s.kind);
			PushU8(out, s.row);
			PushI16(out, s.x_q4);
			PushI16(out, s.y_q4);
			PushI16(out, s.vx_q8);
			PushI16(out, s.altitude_q4);
			PushU16(out, s.state_flags);
			PushU8(out, s.charm_owner_seat);
			PushU8(out, s.helm_type);
			PushU8(out, s.extra_helm_type);
			PushU8(out, s.shield_type);
			PushI32(out, s.body_hp);
			PushI32(out, s.body_max_hp);
			PushU16(out, s.helm_hp);
			PushU16(out, s.helm_max_hp);
			PushU16(out, s.extra_helm_hp);
			PushU16(out, s.extra_helm_max_hp);
			PushU16(out, s.shield_hp);
			PushU16(out, s.shield_max_hp);
			WriteClip(out, s.clip);
			PushU8(out, s.dying);
			PushU8(out, s.zombie_phase);
			PushU8(out, s.visual_flags);
			PushU8(out, static_cast<uint8_t>(s.track_bitmap.size()));
			out.insert(out.end(), s.track_bitmap.begin(), s.track_bitmap.end());
			PushU8(out, static_cast<uint8_t>(s.track_groups.size()));
			for (const auto& g : s.track_groups)
			{
				PushU8(out, g.track_idx);
				PushI8(out, g.render_group);
			}
		}
		for (const auto& p : zb.patches)
		{
			PushU16(out, p.zombie_id);
			PushU8(out, p.dirty_bits);
			if (p.dirty_bits & ZombieDirtyAnim)
			{
				WriteClip(out, p.clip);
				PushU8(out, p.dying);
			}
			if (p.dirty_bits & ZombieDirtyPos)
			{
				PushU8(out, p.pos_mode);
				PushI16(out, p.x_q4);
				PushI16(out, p.y_q4);
				PushI16(out, p.vx_q8);
			}
			if (p.dirty_bits & ZombieDirtyHealth)
			{
				PushI32(out, p.body_hp);
				PushU16(out, p.helm_hp);
				PushU16(out, p.extra_helm_hp);
				PushU16(out, p.shield_hp);
			}
			if (p.dirty_bits & ZombieDirtyElements)
			{
				PushU8(out, p.slot0_type);
				PushU16(out, p.slot0_bp);
				PushU8(out, p.slot1_type);
				PushU16(out, p.slot1_bp);
				PushU8(out, p.death_mark_stacks);
				PushU16(out, p.state_flags);
			}
			if (p.dirty_bits & ZombieDirtyTracks)
			{
				if (p.track_changes.size() > 64) return DecodeError::CountOutOfBounds;
				PushU8(out, static_cast<uint8_t>(p.track_changes.size()));
				for (const auto& g : p.track_changes)
				{
					PushU8(out, g.track_idx);
					PushI8(out, g.render_group);
				}
			}
			if (p.dirty_bits & ZombieDirtyVisual)
			{
				PushU8(out, p.zombie_phase);
				PushU8(out, p.visual_flags);
			}
		}
		for (const auto& rm : zb.removes)
		{
			PushU16(out, rm.zombie_id);
			PushU8(out, rm.death_mode);
		}
	}

	if (payload.proj_events)
	{
		const auto& pr = *payload.proj_events;
		if (pr.snapshots.size() > 1024 || pr.spawns.size() > 1024 || pr.modifies.size() > 512 || pr.impacts.size() > 1024)
			return DecodeError::CountOutOfBounds;
		PushU16(out, static_cast<uint16_t>(pr.snapshots.size()));
		PushU16(out, static_cast<uint16_t>(pr.spawns.size()));
		PushU16(out, static_cast<uint16_t>(pr.modifies.size()));
		PushU16(out, static_cast<uint16_t>(pr.impacts.size()));
		for (const auto& s : pr.snapshots)
		{
			PushU16(out, s.proj_id);
			PushU8(out, s.kind);
			PushU8(out, s.row);
			PushU8(out, s.motion_type);
			PushU16(out, s.visual_flags);
			PushI16(out, s.x_q4);
			PushI16(out, s.y_q4);
			PushI16(out, s.z_q4);
			PushI16(out, s.vx_q8);
			PushI16(out, s.vy_q8);
			PushI16(out, s.vz_q8);
			PushU32(out, s.spawn_tick);
			PushU16(out, s.target_id);
			PushI16(out, s.acc_z_q12);
			PushI16(out, s.shadow_y_q4);
		}
		for (const auto& s : pr.spawns)
		{
			PushU16(out, s.proj_id);
			PushU8(out, s.kind);
			PushU8(out, s.row);
			PushU8(out, s.motion_type);
			PushU16(out, s.visual_flags);
			PushI16(out, s.x_q4);
			PushI16(out, s.y_q4);
			PushI16(out, s.vx_q8);
			PushI16(out, s.vy_q8);
			PushI16(out, s.vz_q8);
			PushU32(out, s.spawn_tick);
			PushU16(out, s.target_id);
		}
		for (const auto& m : pr.modifies)
		{
			PushU16(out, m.proj_id);
			PushU8(out, m.modify_kind);
			PushU8(out, m.new_kind);
			PushU8(out, m.new_row);
			PushU16(out, m.visual_flags);
			PushI16(out, m.x_q4);
			PushI16(out, m.y_q4);
			PushU16(out, m.target_id);
			PushU8(out, m.aux);
		}
		for (const auto& imp : pr.impacts)
		{
			PushU16(out, imp.proj_id);
			PushI16(out, imp.hit_x_q4);
			PushU8(out, imp.vfx_and_keep);
		}
	}

	if (payload.loot_events)
	{
		const auto& lt = *payload.loot_events;
		if (lt.snapshots.size() > 512 || lt.spawns.size() > 512 || lt.gones.size() > 512)
			return DecodeError::CountOutOfBounds;
		PushU16(out, static_cast<uint16_t>(lt.snapshots.size()));
		PushU16(out, static_cast<uint16_t>(lt.spawns.size()));
		PushU16(out, static_cast<uint16_t>(lt.gones.size()));
		for (const auto& s : lt.snapshots) WriteLootItem(out, s);
		for (const auto& s : lt.spawns) WriteLootItem(out, s);
		for (const auto& g : lt.gones)
		{
			PushU16(out, g.coin_id);
			PushU8(out, g.reason);
		}
	}

	if (payload.grid_and_fx)
	{
		const auto& gf = *payload.grid_and_fx;
		if (gf.grid_ops.size() > 256 || gf.fx_events.size() > 256 || gf.sounds.size() > 64)
			return DecodeError::CountOutOfBounds;
		if (gf.mower_mask)
		{
			PushU8(out, 1);
			PushU8(out, *gf.mower_mask);
		}
		else
		{
			PushU8(out, 0);
		}
		PushU16(out, static_cast<uint16_t>(gf.grid_ops.size()));
		for (const auto& op : gf.grid_ops)
		{
			PushU8(out, op.op);
			PushU16(out, op.grid_id);
			PushU8(out, op.kind);
			PushU8(out, op.row);
			PushU8(out, op.col);
			PushU16(out, op.hp);
			PushU16(out, op.aux);
		}
		PushU16(out, static_cast<uint16_t>(gf.fx_events.size()));
		for (const auto& fx : gf.fx_events)
		{
			if (fx.targets.size() > 16) return DecodeError::CountOutOfBounds;
			PushU8(out, fx.fx_kind);
			PushU16(out, fx.source_id);
			PushI16(out, fx.x_q4);
			PushI16(out, fx.y_q4);
			PushU16(out, fx.param);
			PushU8(out, static_cast<uint8_t>(fx.targets.size()));
			for (uint16_t t : fx.targets) PushU16(out, t);
		}
		PushU8(out, static_cast<uint8_t>(gf.sounds.size()));
		out.insert(out.end(), gf.sounds.begin(), gf.sounds.end());
	}

	if (payload.coop_ext)
	{
		const auto& ce = *payload.coop_ext;
		if (ce.p2_slots.size() > 12) return DecodeError::CountOutOfBounds;
		PushU16(out, ce.butter_cd_ms);
		for (const auto* cur : {&ce.p1_cursor, &ce.p2_cursor})
		{
			PushU8(out, cur->tool_kind);
			PushU8(out, cur->seed_type);
			PushI16(out, cur->x_q4);
			PushI16(out, cur->y_q4);
		}
		const bool interactive = !ce.hotspots.empty() || ce.tracks.has_value();
		PushU8(out, static_cast<uint8_t>(ce.p2_slots.size() | (interactive ? 0x80 : 0)));
		for (const auto& s : ce.p2_slots) WriteSlot(out, s);
		if (interactive)
		{
			if (ce.hotspots.size() > 1024) return DecodeError::CountOutOfBounds;
			PushU16(out, static_cast<uint16_t>(ce.hotspots.size()));
			for (const auto& h : ce.hotspots)
			{
				PushU8(out, h.action);
				PushI64(out, static_cast<int64_t>(h.stableId));
				PushI16(out, h.x);
				PushI16(out, h.y);
				PushU16(out, h.radius);
			}
			PushU8(out, ce.tracks ? 1 : 0);
			if (ce.tracks)
				for (auto value : *ce.tracks) PushU8(out, value);
		}
	}

	if (payload.custom_sprites)
	{
		const auto& cs = *payload.custom_sprites;
		if (cs.entries.size() > 256) return DecodeError::CountOutOfBounds;
		PushU16(out, static_cast<uint16_t>(cs.entries.size()));
		for (const auto& e : cs.entries)
		{
			PushU16(out, e.sprite_id);
			PushU32(out, e.asset_hash);
			PushI16(out, e.x_q4);
			PushI16(out, e.y_q4);
			PushI16(out, e.scale_x_q8);
			PushI16(out, e.scale_y_q8);
			PushU8(out, e.alpha);
			PushU8(out, e.flags);
			PushU16(out, e.frame_idx);
		}
	}

	if (out.size() > MaxRawPayloadLen)
		return DecodeError::PayloadTooLarge;
	return DecodeError::Ok;
}

bool ValidReplicaPlant(int seed, int imitater, int col, int row)
{
	// A transformed imitater retains SEED_IMITATER as a marker on its resulting plant.
	return IsPlantSeed(seed) && (imitater == static_cast<uint8_t>(SEED_NONE) ||
		IsImitaterTarget(imitater) || (seed != SEED_IMITATER && imitater == SEED_IMITATER)) &&
		col >= 0 && col < 9 && row >= 0 && row < 6;
}

DecodeError DecodePayload(uint16_t sectionMask, std::span<const uint8_t> raw, SyncFramePayloadV2& result)
{
	SyncFramePayloadV2 out{};
	if ((sectionMask & ~AllSectionsMask) != 0)
		return DecodeError::InvalidHeader;
	if (raw.size() > MaxRawPayloadLen)
		return DecodeError::PayloadTooLarge;
	Reader r{raw, 0};

	if (sectionMask & SecEnvHud)
	{
		uint16_t subMask = 0;
		if (!r.ReadU16(subMask)) return DecodeError::Truncated;
		if ((subMask & ~0x001Fu) != 0) return DecodeError::InvalidHeader;
		EnvHudSection env{};
		if (subMask & EnvSubCore)
		{
			EnvCoreData c{};
			if (!r.ReadI32(c.sun) || !r.ReadU16(c.wave) || !r.ReadU16(c.total_waves)
				|| !r.ReadU8(c.game_mode) || !r.ReadU8(c.flags)
				|| !r.ReadU8(c.progress) || !r.ReadU8(c.waves_per_flag) || !r.ReadU8(c.flag_raise))
				return DecodeError::Truncated;
			env.core = c;
		}
		if (subMask & EnvSubScore)
		{
			EnvScoreData sc{};
			if (!r.ReadI64(sc.team_score) || !r.ReadU8(sc.rush_layers) || !r.ReadU16(sc.rush_mult_bp)
				|| !r.ReadU32(sc.rush_remaining_ms) || !r.ReadU16(sc.hoard_cur) || !r.ReadU16(sc.hoard_cap))
				return DecodeError::Truncated;
			env.score = sc;
		}
		if (subMask & EnvSubTerrain)
		{
			EnvTerrainData t{};
			uint8_t n = 0;
			if (!r.ReadU8(t.bg_type) || !r.ReadU8(t.weather_kind) || !r.ReadU8(t.dark_alpha) || !r.ReadU8(n))
				return DecodeError::Truncated;
			if (n > 6) return DecodeError::CountOutOfBounds;
			t.ice_lanes.resize(n);
			for (auto& lane : t.ice_lanes)
				if (!r.ReadU8(lane.row) || !r.ReadI16(lane.min_x_q4))
					return DecodeError::Truncated;
			if (t.weather_kind & WeatherFog)
			{
				if (!r.ReadU8(t.fog_left) || !r.ReadI16(t.fog_offset_q4)) return DecodeError::Truncated;
				for (auto& alpha : t.fog_alpha)
					if (!r.ReadU8(alpha)) return DecodeError::Truncated;
			}
			if (t.weather_kind & WeatherFullPool)
			{
				uint8_t dwCount = 0;
				if (!r.ReadU8(dwCount)) return DecodeError::Truncated;
				if (dwCount > 64) return DecodeError::CountOutOfBounds;
				t.driftwood.resize(dwCount);
				for (auto& dw : t.driftwood)
				{
					if (!r.ReadI16(dw.x_q4) || !r.ReadI16(dw.y_q4) || !r.ReadI16(dw.angle_q7) ||
						!r.ReadU8(dw.kind) || !r.ReadU8(dw.value))
						return DecodeError::Truncated;
					if (dw.kind > 2 || (dw.kind == 1 && dw.value > 3))
						return DecodeError::InvalidHeader;
				}
			}
			if (t.weather_kind & WeatherAcidRain)
			{
				if (!r.ReadU8(t.acid_shade) || !r.ReadU16(t.acid_ticks_left)) return DecodeError::Truncated;
			}
			if (t.weather_kind & WeatherWaterway)
			{
				if (!r.ReadU8(t.waterway_flags)) return DecodeError::Truncated;
				for (auto& rowMask : t.waterway_pool_mask)
					if (!r.ReadU16(rowMask)) return DecodeError::Truncated;
				if (t.waterway_flags & 1u)
				{
					for (auto& pos : t.waterway_track_pos)
						if (!r.ReadU8(pos)) return DecodeError::Truncated;
					for (auto& owner : t.waterway_track_owner)
						if (!r.ReadU8(owner)) return DecodeError::Truncated;
				}
			}
			if (t.weather_kind & WeatherSnowDetails)
			{
				if (!r.ReadU8(t.snow_frozen_pool) || !r.ReadU16(t.snow_phase) || !r.ReadU8(t.snow_fade) ||
					!r.ReadU8(t.snow_slide_ticks) || !r.ReadU16(t.snow_slide_columns))
					return DecodeError::Truncated;
			}
			if (t.weather_kind & WeatherMapTheme)
			{
				uint8_t rawTheme = 0;
				if (!r.ReadU8(rawTheme)) return DecodeError::Truncated;
				t.map_theme = rawTheme <= 2 ? rawTheme : 0;
				if (t.map_theme == 0)
					t.weather_kind &= static_cast<uint8_t>(~WeatherMapTheme);
			}
			else
			{
				t.map_theme = 0;
			}
			env.terrain = std::move(t);
		}
		if (subMask & EnvSubSlots)
		{
			EnvSlotsData sl{};
			uint8_t n = 0;
			if (!r.ReadU16(sl.glove_cd_ms) || !r.ReadU8(sl.slot_count) || !r.ReadU8(sl.tools) || !r.ReadU8(n))
				return DecodeError::Truncated;
			if (sl.slot_count > 12 || n > sl.slot_count) return DecodeError::CountOutOfBounds;
			sl.slots.resize(n);
			for (auto& s : sl.slots)
				if (!ReadSlot(r, s) || s.slot_idx >= sl.slot_count) return DecodeError::InvalidHeader;
			env.slots = std::move(sl);
		}
		if (subMask & EnvSubBoss)
		{
			EnvBossData b{};
			if (!r.ReadU32(b.boss_hp) || !r.ReadU32(b.boss_max_hp) || !r.ReadU8(b.action_kind)
				|| !r.ReadI8(b.action_row) || !r.ReadI8(b.action_col) || !r.ReadU8(b.warn_mask)
				|| !r.ReadU32(b.action_remaining_ms) || !r.ReadU16(b.warn_progress_bp))
				return DecodeError::Truncated;
			env.boss = b;
		}
		out.env_hud = std::move(env);
	}

	if (sectionMask & SecPlants)
	{
		uint16_t sn = 0, pn = 0, rn = 0;
		if (!r.ReadU16(sn) || !r.ReadU16(pn) || !r.ReadU16(rn)) return DecodeError::Truncated;
		if (sn > 512 || pn > 512 || rn > 512) return DecodeError::CountOutOfBounds;
		PlantsSection pl{};
		pl.spawns.resize(sn);
		for (auto& s : pl.spawns)
		{
			if (!r.ReadU16(s.plant_id) || !r.ReadU8(s.row) || !r.ReadU8(s.col) || !r.ReadU8(s.layer)
				|| !r.ReadU8(s.seed_type) || !r.ReadU8(s.imitater_type) || !r.ReadU8(s.star_and_flags)
				|| !r.ReadI32(s.hp) || !r.ReadI32(s.max_hp) || !r.ReadU16(s.armor) || !r.ReadU16(s.max_armor)
				|| !r.ReadU8(s.action_tag) || !r.ReadU8(s.visual_flags) || !ReadPlantClips(r, s.clips))
				return DecodeError::Truncated;
			if (!ValidReplicaPlant(s.seed_type, s.imitater_type, s.col, s.row))
				return DecodeError::InvalidHeader;
		}
		pl.patches.resize(pn);
		for (auto& p : pl.patches)
		{
			if (!r.ReadU16(p.plant_id) || !r.ReadU8(p.dirty_bits)) return DecodeError::Truncated;
			if (p.dirty_bits & PlantDirtyAction)
				if (!r.ReadU8(p.action_tag) || !ReadPlantClips(r, p.clips)) return DecodeError::Truncated;
			if (p.dirty_bits & PlantDirtyHealth)
				if (!r.ReadI32(p.hp) || !r.ReadU16(p.armor)) return DecodeError::Truncated;
			if (p.dirty_bits & PlantDirtyElement)
				if (!r.ReadU8(p.elem_type) || !r.ReadU16(p.elem_gauge_bp)) return DecodeError::Truncated;
			if (p.dirty_bits & PlantDirtyRolling)
				if (!r.ReadI16(p.roll_x_q4) || !r.ReadI16(p.roll_y_q4)) return DecodeError::Truncated;
			if (p.dirty_bits & PlantDirtyVisual)
				if (!r.ReadU8(p.visual_flags)) return DecodeError::Truncated;
		}
		pl.removes.resize(rn);
		for (auto& rm : pl.removes)
			if (!r.ReadU16(rm.plant_id) || !r.ReadU8(rm.remove_reason)) return DecodeError::Truncated;
		out.plants = std::move(pl);
	}

	if (sectionMask & SecZombies)
	{
		uint16_t sn = 0, pn = 0, rn = 0;
		if (!r.ReadU16(sn) || !r.ReadU16(pn) || !r.ReadU16(rn)) return DecodeError::Truncated;
		if (sn > 512 || pn > 512 || rn > 512) return DecodeError::CountOutOfBounds;
		ZombiesSection zb{};
		zb.spawns.resize(sn);
		for (auto& s : zb.spawns)
		{
			uint8_t bmpLen = 0, grpLen = 0;
			if (!r.ReadU16(s.zombie_id) || !r.ReadU8(s.kind) || !r.ReadU8(s.row)
				|| !r.ReadI16(s.x_q4) || !r.ReadI16(s.y_q4) || !r.ReadI16(s.vx_q8) || !r.ReadI16(s.altitude_q4)
				|| !r.ReadU16(s.state_flags) || !r.ReadU8(s.charm_owner_seat) || !r.ReadU8(s.helm_type)
				|| !r.ReadU8(s.extra_helm_type) || !r.ReadU8(s.shield_type)
				|| !r.ReadI32(s.body_hp) || !r.ReadI32(s.body_max_hp)
				|| !r.ReadU16(s.helm_hp) || !r.ReadU16(s.helm_max_hp)
				|| !r.ReadU16(s.extra_helm_hp) || !r.ReadU16(s.extra_helm_max_hp)
				|| !r.ReadU16(s.shield_hp) || !r.ReadU16(s.shield_max_hp) || !ReadClip(r, s.clip)
				|| !r.ReadU8(s.dying) || !r.ReadU8(s.zombie_phase) || !r.ReadU8(s.visual_flags) || !r.ReadU8(bmpLen))
				return DecodeError::Truncated;
			if ((s.dying & ~ZombieDyingFlagsMask) != 0) return DecodeError::InvalidHeader;
			if (bmpLen > 24) return DecodeError::CountOutOfBounds;
			if (!r.ReadBytes(bmpLen, s.track_bitmap) || !r.ReadU8(grpLen)) return DecodeError::Truncated;
			if (grpLen > 64) return DecodeError::CountOutOfBounds;
			s.track_groups.resize(grpLen);
			for (auto& g : s.track_groups)
				if (!r.ReadU8(g.track_idx) || !r.ReadI8(g.render_group)) return DecodeError::Truncated;
		}
		zb.patches.resize(pn);
		for (auto& p : zb.patches)
		{
			if (!r.ReadU16(p.zombie_id) || !r.ReadU8(p.dirty_bits)) return DecodeError::Truncated;
			if (p.dirty_bits & ZombieDirtyAnim)
			{
				if (!ReadClip(r, p.clip) || !r.ReadU8(p.dying))
					return DecodeError::Truncated;
				if ((p.dying & ~ZombieDyingFlagsMask) != 0)
					return DecodeError::InvalidHeader;
			}
			if (p.dirty_bits & ZombieDirtyPos)
			{
				if (!r.ReadU8(p.pos_mode) || !r.ReadI16(p.x_q4) || !r.ReadI16(p.y_q4) || !r.ReadI16(p.vx_q8))
					return DecodeError::Truncated;
				if (p.pos_mode > 2) return DecodeError::InvalidHeader;
			}
			if (p.dirty_bits & ZombieDirtyHealth)
				if (!r.ReadI32(p.body_hp) || !r.ReadU16(p.helm_hp) || !r.ReadU16(p.extra_helm_hp) || !r.ReadU16(p.shield_hp))
					return DecodeError::Truncated;
			if (p.dirty_bits & ZombieDirtyElements)
				if (!r.ReadU8(p.slot0_type) || !r.ReadU16(p.slot0_bp) || !r.ReadU8(p.slot1_type)
					|| !r.ReadU16(p.slot1_bp) || !r.ReadU8(p.death_mark_stacks) || !r.ReadU16(p.state_flags))
					return DecodeError::Truncated;
			if (p.dirty_bits & ZombieDirtyTracks)
			{
				uint8_t n = 0;
				if (!r.ReadU8(n)) return DecodeError::Truncated;
				if (n > 64) return DecodeError::CountOutOfBounds;
				p.track_changes.resize(n);
				for (auto& g : p.track_changes)
					if (!r.ReadU8(g.track_idx) || !r.ReadI8(g.render_group)) return DecodeError::Truncated;
			}
			if (p.dirty_bits & ZombieDirtyVisual)
				if (!r.ReadU8(p.zombie_phase) || !r.ReadU8(p.visual_flags)) return DecodeError::Truncated;
		}
		zb.removes.resize(rn);
		for (auto& rm : zb.removes)
			if (!r.ReadU16(rm.zombie_id) || !r.ReadU8(rm.death_mode)) return DecodeError::Truncated;
		out.zombies = std::move(zb);
	}

	if (sectionMask & SecProjEvents)
	{
		uint16_t snapN = 0, spN = 0, modN = 0, impN = 0;
		if (!r.ReadU16(snapN) || !r.ReadU16(spN) || !r.ReadU16(modN) || !r.ReadU16(impN))
			return DecodeError::Truncated;
		if (snapN > 1024 || spN > 1024 || modN > 512 || impN > 1024)
			return DecodeError::CountOutOfBounds;
		ProjEventsSection pr{};
		pr.snapshots.resize(snapN);
		for (auto& s : pr.snapshots)
		{
			if (!r.ReadU16(s.proj_id) || !r.ReadU8(s.kind) || !r.ReadU8(s.row) || !r.ReadU8(s.motion_type)
				|| !r.ReadU16(s.visual_flags) || !r.ReadI16(s.x_q4) || !r.ReadI16(s.y_q4) || !r.ReadI16(s.z_q4)
				|| !r.ReadI16(s.vx_q8) || !r.ReadI16(s.vy_q8) || !r.ReadI16(s.vz_q8)
				|| !r.ReadU32(s.spawn_tick) || !r.ReadU16(s.target_id)
				|| !r.ReadI16(s.acc_z_q12) || !r.ReadI16(s.shadow_y_q4))
				return DecodeError::Truncated;
		}
		pr.spawns.resize(spN);
		for (auto& s : pr.spawns)
		{
			if (!r.ReadU16(s.proj_id) || !r.ReadU8(s.kind) || !r.ReadU8(s.row) || !r.ReadU8(s.motion_type)
				|| !r.ReadU16(s.visual_flags) || !r.ReadI16(s.x_q4) || !r.ReadI16(s.y_q4)
				|| !r.ReadI16(s.vx_q8) || !r.ReadI16(s.vy_q8) || !r.ReadI16(s.vz_q8)
				|| !r.ReadU32(s.spawn_tick) || !r.ReadU16(s.target_id))
				return DecodeError::Truncated;
		}
		pr.modifies.resize(modN);
		for (auto& m : pr.modifies)
		{
			if (!r.ReadU16(m.proj_id) || !r.ReadU8(m.modify_kind) || !r.ReadU8(m.new_kind) || !r.ReadU8(m.new_row)
				|| !r.ReadU16(m.visual_flags) || !r.ReadI16(m.x_q4) || !r.ReadI16(m.y_q4)
				|| !r.ReadU16(m.target_id) || !r.ReadU8(m.aux))
				return DecodeError::Truncated;
		}
		pr.impacts.resize(impN);
		for (auto& imp : pr.impacts)
			if (!r.ReadU16(imp.proj_id) || !r.ReadI16(imp.hit_x_q4) || !r.ReadU8(imp.vfx_and_keep))
				return DecodeError::Truncated;
		out.proj_events = std::move(pr);
	}

	if (sectionMask & SecLootEvents)
	{
		uint16_t snapN = 0, spN = 0, gn = 0;
		if (!r.ReadU16(snapN) || !r.ReadU16(spN) || !r.ReadU16(gn)) return DecodeError::Truncated;
		if (snapN > 512 || spN > 512 || gn > 512) return DecodeError::CountOutOfBounds;
		LootEventsSection lt{};
		lt.snapshots.resize(snapN);
		for (auto& s : lt.snapshots)
			if (!ReadLootItem(r, s)) return DecodeError::Truncated;
		lt.spawns.resize(spN);
		for (auto& s : lt.spawns)
			if (!ReadLootItem(r, s)) return DecodeError::Truncated;
		lt.gones.resize(gn);
		for (auto& g : lt.gones)
			if (!r.ReadU16(g.coin_id) || !r.ReadU8(g.reason)) return DecodeError::Truncated;
		out.loot_events = std::move(lt);
	}

	if (sectionMask & SecGridAndFx)
	{
		uint8_t hasMower = 0;
		if (!r.ReadU8(hasMower)) return DecodeError::Truncated;
		GridAndFxSection gf{};
		if (hasMower == 1)
		{
			uint8_t m = 0;
			if (!r.ReadU8(m)) return DecodeError::Truncated;
			gf.mower_mask = m;
		}
		else if (hasMower != 0)
		{
			return DecodeError::InvalidHeader;
		}
		uint16_t opN = 0;
		if (!r.ReadU16(opN)) return DecodeError::Truncated;
		if (opN > 256) return DecodeError::CountOutOfBounds;
		gf.grid_ops.resize(opN);
		for (auto& op : gf.grid_ops)
			if (!r.ReadU8(op.op) || !r.ReadU16(op.grid_id) || !r.ReadU8(op.kind)
				|| !r.ReadU8(op.row) || !r.ReadU8(op.col) || !r.ReadU16(op.hp) || !r.ReadU16(op.aux))
				return DecodeError::Truncated;
		uint16_t fxN = 0;
		if (!r.ReadU16(fxN)) return DecodeError::Truncated;
		if (fxN > 256) return DecodeError::CountOutOfBounds;
		gf.fx_events.resize(fxN);
		for (auto& fx : gf.fx_events)
		{
			uint8_t tn = 0;
			if (!r.ReadU8(fx.fx_kind) || !r.ReadU16(fx.source_id) || !r.ReadI16(fx.x_q4)
				|| !r.ReadI16(fx.y_q4) || !r.ReadU16(fx.param) || !r.ReadU8(tn))
				return DecodeError::Truncated;
			if (tn > 16) return DecodeError::CountOutOfBounds;
			fx.targets.resize(tn);
			for (auto& t : fx.targets)
				if (!r.ReadU16(t)) return DecodeError::Truncated;
		}
		uint8_t sndN = 0;
		if (!r.ReadU8(sndN)) return DecodeError::Truncated;
		if (sndN > 64) return DecodeError::CountOutOfBounds;
		if (!r.ReadBytes(sndN, gf.sounds)) return DecodeError::Truncated;
		out.grid_and_fx = std::move(gf);
	}

	if (sectionMask & SecCoopExt)
	{
		CoopExtSection ce{};
		if (!r.ReadU16(ce.butter_cd_ms)) return DecodeError::Truncated;
		for (auto* cur : {&ce.p1_cursor, &ce.p2_cursor})
			if (!r.ReadU8(cur->tool_kind) || !r.ReadU8(cur->seed_type)
				|| !r.ReadI16(cur->x_q4) || !r.ReadI16(cur->y_q4))
				return DecodeError::Truncated;
		uint8_t n = 0;
		if (!r.ReadU8(n)) return DecodeError::Truncated;
		const bool interactive = (n & 0x80) != 0;
		n &= 0x7F;
		if (n > 12) return DecodeError::CountOutOfBounds;
		ce.p2_slots.resize(n);
		for (auto& s : ce.p2_slots)
			if (!ReadSlot(r, s)) return DecodeError::Truncated;
		if (interactive)
		{
			uint16_t count = 0;
			if (!r.ReadU16(count)) return DecodeError::Truncated;
			if (count > 1024) return DecodeError::CountOutOfBounds;
			ce.hotspots.resize(count);
			for (auto& h : ce.hotspots)
			{
				int64_t id = 0;
				if (!r.ReadU8(h.action) || !r.ReadI64(id) || !r.ReadI16(h.x) ||
					!r.ReadI16(h.y) || !r.ReadU16(h.radius)) return DecodeError::Truncated;
				h.stableId = static_cast<uint64_t>(id);
			}
			uint8_t tracks = 0;
			if (!r.ReadU8(tracks)) return DecodeError::Truncated;
			if (tracks > 1) return DecodeError::InvalidHeader;
			if (tracks)
			{
				auto& values = ce.tracks.emplace();
				for (size_t i = 0; i < values.size(); ++i)
				{
					if (!r.ReadU8(values[i])) return DecodeError::Truncated;
					if (values[i] > (i % 2 ? 2 : 240)) return DecodeError::InvalidHeader;
				}
			}
		}
		out.coop_ext = std::move(ce);
	}

	if (sectionMask & SecCustomSprites)
	{
		uint16_t n = 0;
		if (!r.ReadU16(n)) return DecodeError::Truncated;
		if (n > 256) return DecodeError::CountOutOfBounds;
		CustomSpritesSection cs{};
		cs.entries.resize(n);
		for (auto& e : cs.entries)
			if (!r.ReadU16(e.sprite_id) || !r.ReadU32(e.asset_hash) || !r.ReadI16(e.x_q4) || !r.ReadI16(e.y_q4)
				|| !r.ReadI16(e.scale_x_q8) || !r.ReadI16(e.scale_y_q8) || !r.ReadU8(e.alpha)
				|| !r.ReadU8(e.flags) || !r.ReadU16(e.frame_idx))
				return DecodeError::Truncated;
		out.custom_sprites = std::move(cs);
	}

	if (r.pos != raw.size())
		return DecodeError::TrailingBytes;
	result = std::move(out);
	return DecodeError::Ok;
}

DecodeError EncodeSingleFrame(
	bool iframe,
	bool compressZlib,
	uint8_t fxTier,
	uint8_t seatIndex,
	uint16_t epochId,
	uint32_t frameSeq,
	uint32_t baseSeq,
	uint32_t boardTick,
	const SyncFramePayloadV2& payload,
	std::vector<uint8_t>& outWire)
{
	std::vector<uint8_t> raw;
	if (const auto err = EncodePayload(payload, raw); err != DecodeError::Ok)
		return err;

	std::vector<uint8_t> body;
	bool usedCompression = false;
	uint8_t codec = CodecRaw;
	if (compressZlib && !raw.empty())
	{
		uLongf bound = compressBound(static_cast<uLong>(raw.size()));
		std::vector<uint8_t> compressed(bound);
		if (compress2(compressed.data(), &bound, raw.data(), static_cast<uLong>(raw.size()), Z_BEST_SPEED) == Z_OK
			&& bound < raw.size())
		{
			compressed.resize(bound);
			body = std::move(compressed);
			usedCompression = true;
			codec = CodecZlib;
		}
	}
	if (!usedCompression)
		body = std::move(raw);

	const uint16_t sectionMask = payload.SectionMask();
	uint8_t flags = ProtocolVersion & 0x0F;
	if (iframe) flags |= FlagIFrame;
	if (usedCompression) flags |= FlagCompressed;
	if (sectionMask & SecCoopExt) flags |= FlagHasCoopExt;

	RelaySyncHeaderV2 hdr{};
	hdr.magic[0] = MagicFrame[0];
	hdr.magic[1] = MagicFrame[1];
	hdr.version_flags = flags;
	hdr.codec_and_seat = static_cast<uint8_t>((codec & 0x03) | ((fxTier & 0x03) << 2) | ((seatIndex & 0x03) << 4));
	hdr.raw_payload_len = static_cast<uint16_t>(usedCompression ? raw.size() : body.size());
	hdr.epoch_id = epochId;
	hdr.section_mask = sectionMask;
	hdr.bundle_count = 0;
	hdr.frame_seq = frameSeq;
	hdr.base_seq = baseSeq;
	hdr.board_tick = boardTick;

	if (HeaderSize + body.size() > MaxWireFrameBytes)
		return DecodeError::PayloadTooLarge;

	outWire.clear();
	outWire.reserve(HeaderSize + body.size());
	WriteHeader(hdr, outWire);
	outWire.insert(outWire.end(), body.begin(), body.end());
	return DecodeError::Ok;
}

DecodeError DecodeSingleFrame(
	std::span<const uint8_t> wire,
	RelaySyncHeaderV2& outHeader,
	SyncFramePayloadV2& outPayload)
{
	if (const auto err = ParseHeader(wire, outHeader); err != DecodeError::Ok)
		return err;
	if (outHeader.IsBundle())
		return DecodeError::InvalidHeader;

	const auto body = wire.subspan(HeaderSize);
	std::vector<uint8_t> decompressed;
	std::span<const uint8_t> rawSpan;

	if (!outHeader.IsCompressed())
	{
		if (body.size() < outHeader.raw_payload_len) return DecodeError::Truncated;
		if (body.size() > outHeader.raw_payload_len) return DecodeError::TrailingBytes;
		rawSpan = body;
	}
	else if (outHeader.Codec() == CodecZlib)
	{
		decompressed.resize(outHeader.raw_payload_len);
		uLongf destLen = static_cast<uLongf>(decompressed.size());
		if (uncompress(decompressed.data(), &destLen, body.data(), static_cast<uLong>(body.size())) != Z_OK
			|| destLen != outHeader.raw_payload_len)
			return DecodeError::DecompressFailed;
		rawSpan = decompressed;
	}
	else
	{
		return DecodeError::UnsupportedCodec;
	}
	return DecodePayload(outHeader.section_mask, rawSpan, outPayload);
}

DecodeError PackSyncBundles(
	const std::vector<std::vector<uint8_t>>& frames,
	size_t maxBundleBytes,
	std::vector<std::vector<uint8_t>>& outBundles)
{
	outBundles.clear();
	if (frames.empty()) return DecodeError::Ok;
	const size_t limit = std::max<size_t>(maxBundleBytes, HeaderSize + 2);
	size_t start = 0;
	while (start < frames.size())
	{
		size_t end = start;
		size_t size = HeaderSize;
		while (end < frames.size())
		{
			const auto& wire = frames[end];
			RelaySyncHeaderV2 h{};
			if (const auto err = ParseHeader(wire, h); err != DecodeError::Ok)
				return err;
			if (h.IsBundle()) return DecodeError::NestedBundle;
			if (wire.size() > std::numeric_limits<uint16_t>::max())
				return DecodeError::PayloadTooLarge;
			const size_t entryLen = 2 + wire.size();
			if (end > start && size + entryLen > limit)
				break;
			size += entryLen;
			++end;
			if (end - start >= std::numeric_limits<uint16_t>::max())
				break;
		}
		const size_t count = end - start;
		if (count == 1 && HeaderSize + 2 + frames[start].size() > limit)
		{
			outBundles.push_back(frames[start]);
		}
		else
		{
			RelaySyncHeaderV2 first{}, last{};
			ParseHeader(frames[start], first);
			ParseHeader(frames[end - 1], last);
			uint8_t flags = (ProtocolVersion & 0x0F) | FlagBundle;
			if (first.IsIFrame()) flags |= FlagIFrame;
			for (size_t i = start; i < end; ++i)
			{
				RelaySyncHeaderV2 sub{};
				if (ParseHeader(frames[i], sub) == DecodeError::Ok && sub.HasCoopExt())
				{
					flags |= FlagHasCoopExt;
					break;
				}
			}
			RelaySyncHeaderV2 hdr{};
			hdr.magic[0] = MagicFrame[0];
			hdr.magic[1] = MagicFrame[1];
			hdr.version_flags = flags;
			hdr.codec_and_seat = static_cast<uint8_t>((first.FxTier() << 2) | (first.SeatIndex() << 4));
			hdr.raw_payload_len = 0;
			hdr.epoch_id = first.epoch_id;
			hdr.section_mask = 0;
			hdr.bundle_count = static_cast<uint16_t>(count);
			hdr.frame_seq = first.frame_seq;
			hdr.base_seq = last.frame_seq;
			hdr.board_tick = last.board_tick;

			std::vector<uint8_t> buf;
			buf.reserve(size);
			WriteHeader(hdr, buf);
			for (size_t i = start; i < end; ++i)
			{
				PushU16(buf, static_cast<uint16_t>(frames[i].size()));
				buf.insert(buf.end(), frames[i].begin(), frames[i].end());
			}
			outBundles.push_back(std::move(buf));
		}
		start = end;
	}
	return DecodeError::Ok;
}

DecodeError UnpackSyncBundle(
	std::span<const uint8_t> wire,
	std::vector<std::span<const uint8_t>>& outSubFrames)
{
	outSubFrames.clear();
	RelaySyncHeaderV2 hdr{};
	if (const auto err = ParseHeader(wire, hdr); err != DecodeError::Ok)
		return err;
	if (!hdr.IsBundle())
	{
		outSubFrames.push_back(wire);
		return DecodeError::Ok;
	}
	size_t pos = HeaderSize;
	outSubFrames.reserve(hdr.bundle_count);
	for (uint16_t i = 0; i < hdr.bundle_count; ++i)
	{
		if (pos + 2 > wire.size()) return DecodeError::Truncated;
		const size_t subLen = static_cast<size_t>(wire[pos]) | (static_cast<size_t>(wire[pos + 1]) << 8);
		pos += 2;
		if (subLen < HeaderSize || pos + subLen > wire.size()) return DecodeError::Truncated;
		const auto sub = wire.subspan(pos, subLen);
		RelaySyncHeaderV2 subHdr{};
		if (const auto err = ParseHeader(sub, subHdr); err != DecodeError::Ok)
			return err;
		if (subHdr.IsBundle()) return DecodeError::NestedBundle;
		outSubFrames.push_back(sub);
		pos += subLen;
	}
	if (pos != wire.size()) return DecodeError::TrailingBytes;
	return DecodeError::Ok;
}

} // namespace RelaySyncV2
