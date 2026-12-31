#pragma once

#include "RelayCoopFrameMath.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace RelaySyncV2
{
constexpr std::array<uint8_t, 2> MagicFrame{'R', 'S'};
constexpr std::array<uint8_t, 2> MagicReqIframe{'R', 'I'};
constexpr std::array<uint8_t, 2> MagicSyncNack{'R', 'N'};
constexpr std::array<uint8_t, 2> MagicCursorSub{'R', 'C'};

constexpr uint8_t ProtocolVersion = 2;
constexpr size_t HeaderSize = 24;
constexpr size_t ReqIframeSize = 6;
constexpr size_t SyncNackSize = 10;
constexpr size_t CursorSubSize = 12;

constexpr uint8_t FlagIFrame = 0x10;
constexpr uint8_t FlagCompressed = 0x20;
constexpr uint8_t FlagHasCoopExt = 0x40;
constexpr uint8_t FlagBundle = 0x80;

constexpr uint8_t CodecRaw = 0;
constexpr uint8_t CodecZlib = 1;
constexpr uint8_t CodecLz4 = 2;

constexpr uint16_t SecEnvHud = 1u << 0;
constexpr uint16_t SecPlants = 1u << 1;
constexpr uint16_t SecZombies = 1u << 2;
constexpr uint16_t SecProjEvents = 1u << 3;
constexpr uint16_t SecLootEvents = 1u << 4;
constexpr uint16_t SecGridAndFx = 1u << 5;
constexpr uint16_t SecCoopExt = 1u << 6;
constexpr uint16_t SecCustomSprites = 1u << 7;
constexpr uint16_t AllSectionsMask = 0x00FF;

constexpr uint16_t EnvSubCore = 1u << 0;
constexpr uint16_t EnvSubScore = 1u << 1;
constexpr uint16_t EnvSubTerrain = 1u << 2;
constexpr uint16_t EnvSubSlots = 1u << 3;
constexpr uint16_t EnvSubBoss = 1u << 4;

constexpr uint8_t PlantDirtyAction = 1u << 0;
constexpr uint8_t PlantDirtyHealth = 1u << 1;
constexpr uint8_t PlantDirtyElement = 1u << 2;
constexpr uint8_t PlantDirtyRolling = 1u << 3;
constexpr uint8_t PlantDirtyVisual = 1u << 4;

// PlantSpawn::visual_flags / PlantPatch::visual_flags (shared with server/src/sync_v2.rs).
constexpr uint8_t PlantVisualSquished = 1u << 0;
constexpr uint8_t PlantVisualEatenFlash = 1u << 1;
constexpr uint8_t PlantVisualCaffeine = 1u << 2;
constexpr uint8_t PlantVisualBurning = 1u << 3;
constexpr uint8_t PlantVisualReflectedSlow = 1u << 4;
constexpr uint8_t PlantVisualReflectedParalyze = 1u << 5;
constexpr uint8_t PlantVisualReflectedBurn = 1u << 6;
constexpr uint8_t PlantVisualMiniCherry = 1u << 7;

// Shared bit assignments. Weather flags may coexist. See server/src/sync_v2.rs.
constexpr uint16_t ZombieCharmed = 1u << 0;
constexpr uint16_t ZombieBlindBox = 1u << 1;
constexpr uint16_t ZombieInPool = 1u << 2;
constexpr uint16_t ZombieEnraged = 1u << 3;
constexpr uint16_t ZombieChilled = 1u << 4;
constexpr uint16_t ZombieButtered = 1u << 5;
constexpr uint16_t ZombieFrozen = 1u << 6;
constexpr uint16_t ZombieEating = 1u << 7;
constexpr uint16_t ZombieHeadless = 1u << 8;
constexpr uint16_t ZombieArmless = 1u << 9;
constexpr uint16_t ZombieHasObject = 1u << 10;
constexpr uint16_t ZombieBlowingAway = 1u << 11;
constexpr uint16_t ZombieShocked = 1u << 12;
constexpr uint16_t ZombieBarrier = 1u << 13;
constexpr uint16_t ZombieKnockback = 1u << 14;
constexpr uint16_t ZombieSpecialMotion = 1u << 15;
constexpr uint16_t ProjBig = 1u << 0;
constexpr uint16_t ProjFire = 1u << 1;
constexpr uint16_t ProjBlueFire = 1u << 2;
constexpr uint16_t ProjRicochet = 1u << 3;
constexpr uint16_t ProjVariant = 1u << 4;
constexpr uint16_t ProjReturning = 1u << 5;
constexpr uint16_t ProjPortal = 1u << 6;
constexpr uint16_t ProjGround = 1u << 7;
constexpr uint16_t ProjTidal = 1u << 8;
constexpr uint16_t ProjAllowHold = 1u << 9;
constexpr uint16_t ProjCobArtillery = 1u << 10;
constexpr uint16_t ProjFamilyMeteor = 1u << 11;
constexpr uint16_t ProjIceLance = 1u << 12;
constexpr uint16_t ProjSporeWave = 1u << 13;
constexpr uint16_t ProjReflected = 1u << 14;
constexpr uint16_t ProjGoldStar = 1u << 15;
constexpr uint8_t WeatherNone = 0;
constexpr uint8_t WeatherSnow = 1;
constexpr uint8_t WeatherLightning = 2;
constexpr uint8_t WeatherFog = 4;
constexpr uint8_t WeatherFullPool = 1u << 3;
constexpr uint8_t WeatherAcidRain = 1u << 4;
constexpr uint8_t WeatherWaterway = 1u << 5;
constexpr uint8_t WeatherSnowDetails = 1u << 6;
constexpr uint8_t WeatherMapTheme = 1u << 7;
constexpr uint8_t SpriteBossPose = 1;
constexpr uint8_t SpriteGround = 2;
constexpr uint8_t SpriteAbsoluteFrame = 4;
constexpr uint8_t SpriteRowShift = 3;
constexpr uint8_t SpriteRowMask = 0x38u;     // bits 3..5: row 0..5, 6 = Top
constexpr uint8_t SpriteRowTop = 6u;
constexpr uint8_t SpriteRowSorted = 1u << 6; // bit 6: row-interleaved draw
constexpr uint8_t SpriteHideImp = 1u << 7;   // bit 7: hide imphead/impblink on burned Gargantuar

constexpr uint32_t SpriteAssetMagnetBase = 0x00010000u; // + MagnetItemType
constexpr uint32_t SpriteAssetCobTarget = 0x00020000u;  // 1P Cob Cannon aiming reticle

constexpr uint8_t FxKindNativeParticle = 10;
constexpr uint8_t FxKindBoardTransient = 11;
// Q4 ground pivot, zombie net_id or zero. param 0..1 warning/active/outro,
// 2..4 row, 5..15 remaining 100 Hz ticks. Refreshed on every sample.
constexpr uint8_t FxKindEgyptSandstorm = 12;

// FxKindBoardTransient (11) u16 param sub-types (bits 0..2).
// Old clients only handle param == 1 (IceBlast) and param == 2 (Shake) and silently skip any other param.
constexpr uint16_t BoardTransientSubTypeMask = 0x0007u;
constexpr uint16_t BoardTransientCcState = 3u;
constexpr uint16_t BoardTransientCcPopupTrigger = 4u;
constexpr uint16_t BoardTransientCcPopupBlocked = 5u;

constexpr uint8_t BoardTransientCcModeWarning = 1u;
constexpr uint8_t BoardTransientCcModeImmune = 2u;
constexpr uint8_t BoardTransientCcModeBurstOnly = 3u;
constexpr uint16_t BoardTransientCcBurstMaxTicks = 63u; // 6 bits (bits 5..10), holds TriggerBurstMaxTicks (28)

constexpr uint16_t EncodeBoardTransientCcStateParam(uint8_t mode, int burstTicks) noexcept
{
	const uint16_t m = static_cast<uint16_t>(mode & 0x03u);
	const uint16_t b = static_cast<uint16_t>(burstTicks < 0 ? 0 : (burstTicks > static_cast<int>(BoardTransientCcBurstMaxTicks) ? static_cast<int>(BoardTransientCcBurstMaxTicks) : burstTicks));
	return static_cast<uint16_t>(BoardTransientCcState | (m << 3) | (b << 5));
}

constexpr void DecodeBoardTransientCcStateParam(uint16_t param, uint8_t& outMode, uint8_t& outBurstTicks) noexcept
{
	outMode = static_cast<uint8_t>((param >> 3) & 0x03u);
	outBurstTicks = static_cast<uint8_t>((param >> 5) & 0x3Fu);
}

constexpr uint8_t GridKindPotatoScorch = 100;
constexpr uint8_t GridKindElementMist = 101;
constexpr uint8_t GridKindFriendlyIce = 102;

constexpr uint8_t EncodeSpriteRowFlags(uint8_t rowBucket, bool rowSorted) noexcept
{
	return static_cast<uint8_t>(((rowBucket & 0x07u) << SpriteRowShift) | (rowSorted ? SpriteRowSorted : 0u));
}

constexpr uint8_t DecodeSpriteRowBucket(uint8_t flags) noexcept
{
	return static_cast<uint8_t>((flags & SpriteRowMask) >> SpriteRowShift);
}

constexpr uint16_t ZombieHardCC = ZombieFrozen | ZombieButtered | ZombieShocked;
constexpr uint16_t ZombieFreeMotion = ZombieSpecialMotion | ZombieKnockback | ZombieCharmed | ZombieBlowingAway;
constexpr uint16_t ZombieColdTint = ZombieChilled | ZombieFrozen;

constexpr uint8_t ZombieDirtyPos = 1u << 0;
constexpr uint8_t ZombieDirtyHealth = 1u << 1;
constexpr uint8_t ZombieDirtyElements = 1u << 2;
constexpr uint8_t ZombieDirtyTracks = 1u << 3;
constexpr uint8_t ZombieDirtyAnim = 1u << 4;
constexpr uint8_t ZombieDirtyVisual = 1u << 5;

// ZombieSpawn::dying / ZombiePatch::dying packed 3-bit mask (shared with server/src/sync_v2.rs).
constexpr uint8_t ZombieDyingFlag = 1u << 0;
constexpr uint8_t ZombieNoShadowFlag = 1u << 1;
constexpr uint8_t ZombieElectricCharFlag = 1u << 2;
constexpr uint8_t ZombieDyingFlagsMask = ZombieDyingFlag | ZombieNoShadowFlag | ZombieElectricCharFlag;

// ZombieSpawn::visual_flags / ZombiePatch::visual_flags (shared with server/src/sync_v2.rs).
constexpr uint8_t ZombieVisualBurnedBlack = 1u << 0;
constexpr uint8_t ZombieVisualMowered = 1u << 1;
constexpr uint8_t ZombieVisualJackRushing = 1u << 2;
constexpr uint8_t ZombieVisualPlantStunned = 1u << 3;
constexpr uint8_t ZombieVisualPyroPoisonDot = 1u << 4;
constexpr uint8_t ZombieVisualSpikeSlow = 1u << 5;
constexpr uint8_t ZombieVisualKelpSlow = 1u << 6;
constexpr uint8_t ZombieVisualBouncingSpin = 1u << 7;

constexpr size_t MaxRawPayloadLen = 32768;
constexpr size_t MaxWireFrameBytes = 33000;
constexpr size_t MaxBundleBytes = 48 * 1024;
constexpr uint8_t MaxSeatIndex = 3;
constexpr uint32_t FrameSeqRolloverThreshold = 0xFFFFFF00u;

// Unified wrap-safe non-zero sequence & epoch comparison (mirrors server/src/sync_v2_cache.rs).
constexpr uint32_t NextFrameSeq(uint32_t seq) noexcept
{
	return seq == 0xFFFFFFFFu ? 1u : (seq + 1u);
}

constexpr int32_t FrameSeqDiff(uint32_t a, uint32_t b) noexcept
{
	if (a == b) return 0;
	const uint32_t fwd = (a > b) ? (a - b) : ((0xFFFFFFFFu - b) + a);
	return fwd < 0x80000000u ? static_cast<int32_t>(fwd) : -static_cast<int32_t>(0xFFFFFFFFu - fwd);
}

constexpr bool FrameSeqAfter(uint32_t a, uint32_t b) noexcept
{
	return FrameSeqDiff(a, b) > 0;
}

constexpr bool FrameSeqInRange(uint32_t seq, uint32_t lo, uint32_t hi) noexcept
{
	return FrameSeqDiff(seq, lo) >= 0 && FrameSeqDiff(hi, seq) >= 0;
}

constexpr int32_t EpochIdDiff(uint16_t a, uint16_t b) noexcept
{
	if (a == b) return 0;
	const uint16_t fwd = (a > b) ? static_cast<uint16_t>(a - b) : static_cast<uint16_t>((0xFFFFu - b) + a);
	return fwd < 0x8000u ? static_cast<int32_t>(fwd) : -static_cast<int32_t>(0xFFFFu - fwd);
}

constexpr bool EpochIdAfter(uint16_t a, uint16_t b) noexcept
{
	return EpochIdDiff(a, b) > 0;
}

enum class DecodeError : uint8_t
{
	Ok = 0,
	Truncated,
	InvalidMagic,
	UnsupportedVersion,
	InvalidHeader,
	UnsupportedCodec,
	PayloadTooLarge,
	CountOutOfBounds,
	TrailingBytes,
	DecompressFailed,
	NestedBundle,
};

struct RelaySyncHeaderV2
{
	uint8_t magic[2]{'R', 'S'};
	uint8_t version_flags = ProtocolVersion;
	uint8_t codec_and_seat = 0;
	uint16_t raw_payload_len = 0;
	uint16_t epoch_id = 0;
	uint16_t section_mask = 0;
	uint16_t bundle_count = 0;
	uint32_t frame_seq = 0;
	uint32_t base_seq = 0;
	uint32_t board_tick = 0;

	uint8_t Version() const { return version_flags & 0x0F; }
	bool IsIFrame() const { return (version_flags & FlagIFrame) != 0; }
	bool IsCompressed() const { return (version_flags & FlagCompressed) != 0; }
	bool HasCoopExt() const { return (version_flags & FlagHasCoopExt) != 0; }
	bool IsBundle() const { return (version_flags & FlagBundle) != 0; }
	uint8_t Codec() const { return codec_and_seat & 0x03; }
	uint8_t FxTier() const { return (codec_and_seat >> 2) & 0x03; }
	uint8_t SeatIndex() const { return (codec_and_seat >> 4) & 0x03; }

	bool operator==(const RelaySyncHeaderV2&) const = default;
};
static_assert(sizeof(RelaySyncHeaderV2) == 24);

struct ReqIframeV2
{
	uint8_t seat_index = 0;
	uint16_t expected_epoch = 0;
	bool operator==(const ReqIframeV2&) const = default;
};

struct SyncNackV2
{
	uint8_t seat_index = 0;
	uint16_t epoch_id = 0;
	uint32_t last_good_seq = 0;
	bool operator==(const SyncNackV2&) const = default;
};

struct CursorSubV2
{
	uint8_t target_seat = 0;
	uint8_t switch_gen = 0;
	uint16_t have_epoch = 0;
	uint32_t have_seq = 0;
	uint16_t flags = 0;
	bool operator==(const CursorSubV2&) const = default;
};

struct IceLaneEntry
{
	uint8_t row = 0;
	int16_t min_x_q4 = 0;
	bool operator==(const IceLaneEntry&) const = default;
};

constexpr uint8_t HudShovel = 1, HudGlove = 2, HudShovelHeld = 4, HudGloveHeld = 8;
constexpr uint8_t SlotActive = 1, SlotRefreshing = 2, SlotJackpot = 4, SlotMagazine = 8,
	SlotDim = 16, SlotHeld = 32, SlotChosen = 64, SlotMachine = 128;

struct SeedSlotDelta
{
	uint8_t slot_idx = 0;
	uint8_t seed_type = 0;
	uint8_t imitater_type = 0;
	uint8_t charges = 0;
	uint8_t flags = 0;
	uint16_t cd_remaining_cs = 0;
	uint16_t cd_total_cs = 0;
	uint16_t cost = 0;
	uint8_t slide = 0, burst = 0, stars = 0;
	bool operator==(const SeedSlotDelta&) const = default;
};

struct EnvCoreData
{
	int32_t sun = 0;
	uint16_t wave = 0;
	uint16_t total_waves = 0;
	uint8_t game_mode = 0;
	uint8_t flags = 0;
	uint8_t progress = 0, waves_per_flag = 0, flag_raise = 0;
	bool operator==(const EnvCoreData&) const = default;
};

struct EnvScoreData
{
	int64_t team_score = 0;
	uint8_t rush_layers = 0;
	uint16_t rush_mult_bp = 0;
	uint32_t rush_remaining_ms = 0;
	uint16_t hoard_cur = 0;
	uint16_t hoard_cap = 0;
	bool operator==(const EnvScoreData&) const = default;
};

struct DriftwoodEntry
{
	int16_t x_q4 = 0;
	int16_t y_q4 = 0;
	int16_t angle_q7 = 0;
	uint8_t kind = 0;
	uint8_t value = 0;
	bool operator==(const DriftwoodEntry&) const = default;
};

struct EnvTerrainData
{
	uint8_t bg_type = 0;
	uint8_t weather_kind = 0;
	uint8_t dark_alpha = 0; // Authoritative opacity, including 0 during a full flash.
	uint8_t fog_left = 0;
	int16_t fog_offset_q4 = 0;
	std::array<uint8_t, 9 * 7> fog_alpha{}; // column-major, only when WeatherFog is set
	std::vector<IceLaneEntry> ice_lanes;
	std::vector<DriftwoodEntry> driftwood; // only when WeatherFullPool is set
	uint8_t acid_shade = 0;
	uint16_t acid_ticks_left = 0; // only when WeatherAcidRain is set
	uint8_t waterway_flags = 0; // bit 0 = has_tracks, only when WeatherWaterway is set
	std::array<uint16_t, 5> waterway_pool_mask{};
	std::array<uint8_t, 2> waterway_track_pos{};
	std::array<uint8_t, 2> waterway_track_owner{};
	uint8_t snow_frozen_pool = 0; // only when WeatherSnowDetails is set
	uint16_t snow_phase = 0;
	uint8_t snow_fade = 0;
	uint8_t snow_slide_ticks = 0;
	uint16_t snow_slide_columns = 0;
	uint8_t map_theme = 0; // only when WeatherMapTheme (bit 7) is set
	bool operator==(const EnvTerrainData&) const = default;
};

struct EnvSlotsData
{
	uint16_t glove_cd_ms = 0;
	std::vector<SeedSlotDelta> slots;
	uint8_t slot_count = 0, tools = 0;
	bool operator==(const EnvSlotsData&) const = default;
};

struct EnvBossData
{
	uint32_t boss_hp = 0;
	uint32_t boss_max_hp = 0;
	uint8_t action_kind = 0;
	int8_t action_row = 0;
	int8_t action_col = 0;
	uint8_t warn_mask = 0;
	uint32_t action_remaining_ms = 0;
	uint16_t warn_progress_bp = 0;
	bool operator==(const EnvBossData&) const = default;
};

struct EnvHudSection
{
	std::optional<EnvCoreData> core;
	std::optional<EnvScoreData> score;
	std::optional<EnvTerrainData> terrain;
	std::optional<EnvSlotsData> slots;
	std::optional<EnvBossData> boss;
	bool operator==(const EnvHudSection&) const = default;
};

// mAnimTime is normalized within [start, start + count), never the whole definition.
struct TrackStyle
{
	uint8_t index = 0;
	int8_t group = 0;
	uint8_t image = 0; // one-based index into the shared spectator override table
	bool operator==(const TrackStyle&) const = default;
};

struct AnimClip
{
	uint16_t start = 0, count = 0;
	int16_t rate_q8 = 0;
	uint8_t phase = 0, loop = 0;
	uint8_t blend_ticks = 0;
	std::vector<TrackStyle> styles;
	bool operator==(const AnimClip&) const = default;
};
using PlantClips = std::array<AnimClip, 4>; // body, then heads 1..3

struct PlantSpawn
{
	uint16_t plant_id = 0;
	uint8_t row = 0;
	uint8_t col = 0;
	uint8_t layer = 0;
	uint8_t seed_type = 0;
	uint8_t imitater_type = 0;
	uint8_t star_and_flags = 0;
	int32_t hp = 0;
	int32_t max_hp = 0;
	uint16_t armor = 0;
	uint16_t max_armor = 0;
	uint8_t action_tag = 0;
	PlantClips clips{};
	uint8_t visual_flags = 0;
	bool operator==(const PlantSpawn&) const = default;
};

struct PlantPatch
{
	uint16_t plant_id = 0;
	uint8_t dirty_bits = 0;
	uint8_t action_tag = 0;
	PlantClips clips{};
	int32_t hp = 0;
	uint16_t armor = 0;
	uint8_t elem_type = 0;
	uint16_t elem_gauge_bp = 0;
	int16_t roll_x_q4 = 0;
	int16_t roll_y_q4 = 0;
	uint8_t visual_flags = 0;
	bool operator==(const PlantPatch&) const = default;
};

struct PlantRemove
{
	uint16_t plant_id = 0;
	uint8_t remove_reason = 0;
	bool operator==(const PlantRemove&) const = default;
};

struct PlantsSection
{
	std::vector<PlantSpawn> spawns;
	std::vector<PlantPatch> patches;
	std::vector<PlantRemove> removes;
	bool operator==(const PlantsSection&) const = default;
};

struct TrackGroupChange
{
	uint8_t track_idx = 0;
	int8_t render_group = 0;
	bool operator==(const TrackGroupChange&) const = default;
};

struct ZombieSpawn
{
	uint16_t zombie_id = 0;
	uint8_t kind = 0;
	uint8_t row = 0;
	int16_t x_q4 = 0;
	int16_t y_q4 = 0;
	int16_t vx_q8 = 0;
	int16_t altitude_q4 = 0;
	uint16_t state_flags = 0;
	uint8_t charm_owner_seat = 0;
	uint8_t helm_type = 0;
	uint8_t extra_helm_type = 0;
	uint8_t shield_type = 0;
	int32_t body_hp = 0;
	int32_t body_max_hp = 0;
	uint16_t helm_hp = 0;
	uint16_t helm_max_hp = 0;
	uint16_t extra_helm_hp = 0;
	uint16_t extra_helm_max_hp = 0;
	uint16_t shield_hp = 0;
	uint16_t shield_max_hp = 0;
	std::vector<uint8_t> track_bitmap;
	std::vector<TrackGroupChange> track_groups;
	AnimClip clip{};
	uint8_t dying = 0; // Bitmask: ZombieDyingFlag | ZombieNoShadowFlag | ZombieElectricCharFlag
	uint8_t zombie_phase = 0;
	uint8_t visual_flags = 0;
	bool operator==(const ZombieSpawn&) const = default;
};

struct ZombiePatch
{
	uint16_t zombie_id = 0;
	uint8_t dirty_bits = 0;
	uint8_t pos_mode = 0;
	int16_t x_q4 = 0;
	int16_t y_q4 = 0;
	int16_t vx_q8 = 0;
	int32_t body_hp = 0;
	uint16_t helm_hp = 0;
	uint16_t extra_helm_hp = 0;
	uint16_t shield_hp = 0;
	uint8_t slot0_type = 0;
	uint16_t slot0_bp = 0;
	uint8_t slot1_type = 0;
	uint16_t slot1_bp = 0;
	uint8_t death_mark_stacks = 0;
	uint16_t state_flags = 0;
	std::vector<TrackGroupChange> track_changes;
	AnimClip clip{};
	uint8_t dying = 0; // Bitmask: ZombieDyingFlag | ZombieNoShadowFlag | ZombieElectricCharFlag
	uint8_t zombie_phase = 0;
	uint8_t visual_flags = 0;
	bool operator==(const ZombiePatch&) const = default;
};

struct ZombieRemove
{
	uint16_t zombie_id = 0;
	uint8_t death_mode = 0;
	bool operator==(const ZombieRemove&) const = default;
};

struct ZombiesSection
{
	std::vector<ZombieSpawn> spawns;
	std::vector<ZombiePatch> patches;
	std::vector<ZombieRemove> removes;
	bool operator==(const ZombiesSection&) const = default;
};

struct ActiveProjSnapshot
{
	uint16_t proj_id = 0;
	uint8_t kind = 0;
	uint8_t row = 0;
	uint8_t motion_type = 0;
	uint16_t visual_flags = 0;
	int16_t x_q4 = 0;
	int16_t y_q4 = 0;
	int16_t z_q4 = 0;
	int16_t vx_q8 = 0;
	int16_t vy_q8 = 0;
	int16_t vz_q8 = 0;
	uint32_t spawn_tick = 0;
	uint16_t target_id = 0;
	int16_t acc_z_q12 = 0, shadow_y_q4 = 0;
	bool operator==(const ActiveProjSnapshot&) const = default;
};

struct ProjSpawn
{
	uint16_t proj_id = 0;
	uint8_t kind = 0;
	uint8_t row = 0;
	uint8_t motion_type = 0;
	uint16_t visual_flags = 0;
	int16_t x_q4 = 0;
	int16_t y_q4 = 0;
	int16_t vx_q8 = 0;
	int16_t vy_q8 = 0;
	int16_t vz_q8 = 0;
	uint32_t spawn_tick = 0;
	uint16_t target_id = 0;
	bool operator==(const ProjSpawn&) const = default;
};

struct ProjModify
{
	uint16_t proj_id = 0;
	uint8_t modify_kind = 0;
	uint8_t new_kind = 0;
	uint8_t new_row = 0;
	uint16_t visual_flags = 0;
	int16_t x_q4 = 0;
	int16_t y_q4 = 0;
	uint16_t target_id = 0;
	uint8_t aux = 0;
	bool operator==(const ProjModify&) const = default;
};

struct ProjImpact
{
	uint16_t proj_id = 0;
	int16_t hit_x_q4 = 0;
	uint8_t vfx_and_keep = 0;
	bool operator==(const ProjImpact&) const = default;
};

struct ProjEventsSection
{
	std::vector<ActiveProjSnapshot> snapshots;
	std::vector<ProjSpawn> spawns;
	std::vector<ProjModify> modifies;
	std::vector<ProjImpact> impacts;
	bool operator==(const ProjEventsSection&) const = default;
};

constexpr uint8_t LootCollecting = 1, LootGrounded = 2, LootVaseCard = 4;

struct LootItem
{
	uint16_t coin_id = 0;
	uint8_t kind = 0;
	uint8_t motion_type = 0;
	uint8_t seed_type = 0;
	int16_t start_x_q4 = 0;
	int16_t start_y_q4 = 0;
	int16_t end_x_q4 = 0;
	int16_t end_y_q4 = 0;
	uint32_t spawn_tick = 0;
	uint16_t scale_q8 = 256;
	uint8_t alpha = 255, flags = 0, imitater = 255, width = 60, height = 60;
	bool operator==(const LootItem&) const = default;
};

struct LootGone
{
	uint16_t coin_id = 0;
	uint8_t reason = 0;
	bool operator==(const LootGone&) const = default;
};

struct LootEventsSection
{
	std::vector<LootItem> snapshots;
	std::vector<LootItem> spawns;
	std::vector<LootGone> gones;
	bool operator==(const LootEventsSection&) const = default;
};

struct GridOp
{
	uint8_t op = 0;
	uint16_t grid_id = 0;
	uint8_t kind = 0;
	uint8_t row = 0;
	uint8_t col = 0;
	uint16_t hp = 0;
	uint16_t aux = 0;
	bool operator==(const GridOp&) const = default;
};

constexpr uint8_t GridGraveWireEgyptDestructible = 2;
constexpr uint16_t GridGraveAuxHitFlashBit = 1u << 12;
constexpr uint16_t GridGraveAuxDestructibleBit = 1u << 13;

struct DecodedDestructibleGraveAux
{
	bool destructible = false;
	uint8_t wireVariant = 0;
	uint8_t damageStage = 0;
	uint8_t riseCounter = 0;
	bool hitFlash = false;
};

inline uint16_t EncodeDestructibleGraveAux(uint8_t wireVariant, int damageStage, int riseCounter, bool hitFlash)
{
	const uint16_t v = static_cast<uint16_t>(wireVariant & 0x7u);
	const uint16_t d = static_cast<uint16_t>((damageStage < 0 ? 0 : (damageStage > 2 ? 2 : damageStage)) & 0x3u);
	const uint16_t r = static_cast<uint16_t>((riseCounter < 0 ? 0 : (riseCounter > 100 ? 100 : riseCounter)) & 0x7Fu);
	return static_cast<uint16_t>(
		v | (d << 3) | (r << 5) |
		(hitFlash ? GridGraveAuxHitFlashBit : 0u) |
		GridGraveAuxDestructibleBit);
}

inline uint16_t EncodeDestructibleGraveHpBp(int hp, int maxHp)
{
	if (hp <= 0 || maxHp <= 0)
		return 0;
	const int64_t bp = (static_cast<int64_t>(hp) * 10000) / static_cast<int64_t>(maxHp);
	return static_cast<uint16_t>(bp < 0 ? 0 : (bp > 10000 ? 10000 : bp));
}

inline DecodedDestructibleGraveAux DecodeDestructibleGraveAux(uint16_t aux)
{
	DecodedDestructibleGraveAux out{};
	out.destructible = (aux & GridGraveAuxDestructibleBit) != 0;
	out.wireVariant = static_cast<uint8_t>(aux & 0x7u);
	out.damageStage = static_cast<uint8_t>((aux >> 3) & 0x3u);
	out.riseCounter = static_cast<uint8_t>((aux >> 5) & 0x7Fu);
	out.hitFlash = (aux & GridGraveAuxHitFlashBit) != 0;
	return out;
}

struct FxEvent
{
	uint8_t fx_kind = 0;
	uint16_t source_id = 0;
	int16_t x_q4 = 0;
	int16_t y_q4 = 0;
	uint16_t param = 0;
	std::vector<uint16_t> targets;
	bool operator==(const FxEvent&) const = default;
};

struct GridAndFxSection
{
	std::optional<uint8_t> mower_mask;
	std::vector<GridOp> grid_ops;
	std::vector<FxEvent> fx_events;
	std::vector<uint8_t> sounds;
	bool operator==(const GridAndFxSection&) const = default;
};

struct CoopCursorState
{
	uint8_t tool_kind = 0;
	uint8_t seed_type = 0;
	int16_t x_q4 = 0;
	int16_t y_q4 = 0;
	bool operator==(const CoopCursorState&) const = default;
};

bool ValidReplicaPlant(int seed, int imitater, int col, int row);
constexpr uint8_t CobReadyAction = 37;

struct CoopExtSection
{
	uint16_t butter_cd_ms = 0;
	CoopCursorState p1_cursor;
	CoopCursorState p2_cursor;
	std::vector<SeedSlotDelta> p2_slots;
	// A complete replacement, including on delta frames. IDs are authoritative, never net IDs.
	std::vector<RelayCoopFrame::HotspotEntry> hotspots;
	std::optional<std::array<uint8_t, 4>> tracks; // position + owner per wire track
	bool operator==(const CoopExtSection&) const = default;
};

struct CustomSpriteEntry
{
	uint16_t sprite_id = 0;
	uint32_t asset_hash = 0;
	int16_t x_q4 = 0;
	int16_t y_q4 = 0;
	int16_t scale_x_q8 = 0;
	int16_t scale_y_q8 = 0;
	uint8_t alpha = 0;
	uint8_t flags = 0;
	uint16_t frame_idx = 0;
	bool operator==(const CustomSpriteEntry&) const = default;
};

struct CustomSpritesSection
{
	std::vector<CustomSpriteEntry> entries;
	bool operator==(const CustomSpritesSection&) const = default;
};

struct SyncFramePayloadV2
{
	std::optional<EnvHudSection> env_hud;
	std::optional<PlantsSection> plants;
	std::optional<ZombiesSection> zombies;
	std::optional<ProjEventsSection> proj_events;
	std::optional<LootEventsSection> loot_events;
	std::optional<GridAndFxSection> grid_and_fx;
	std::optional<CoopExtSection> coop_ext;
	std::optional<CustomSpritesSection> custom_sprites;

	uint16_t SectionMask() const;
	bool operator==(const SyncFramePayloadV2&) const = default;
};

inline bool IsV2FrameMagic(std::span<const uint8_t> bytes) noexcept
{
	return bytes.size() >= 2 && bytes[0] == MagicFrame[0] && bytes[1] == MagicFrame[1];
}

inline bool IsV2ControlMagic(std::span<const uint8_t> bytes) noexcept
{
	return bytes.size() >= 2 && bytes[0] == 'R' && (bytes[1] == 'I' || bytes[1] == 'N' || bytes[1] == 'C');
}

void WriteHeader(const RelaySyncHeaderV2& hdr, std::vector<uint8_t>& out);
DecodeError ParseHeader(std::span<const uint8_t> bytes, RelaySyncHeaderV2& out);

std::array<uint8_t, ReqIframeSize> EncodeReqIframe(const ReqIframeV2& msg);
DecodeError DecodeReqIframe(std::span<const uint8_t> bytes, ReqIframeV2& out);

std::array<uint8_t, SyncNackSize> EncodeSyncNack(const SyncNackV2& msg);
DecodeError DecodeSyncNack(std::span<const uint8_t> bytes, SyncNackV2& out);

std::array<uint8_t, CursorSubSize> EncodeCursorSub(const CursorSubV2& msg);
DecodeError DecodeCursorSub(std::span<const uint8_t> bytes, CursorSubV2& out);

DecodeError EncodePayload(const SyncFramePayloadV2& payload, std::vector<uint8_t>& out);
DecodeError DecodePayload(uint16_t sectionMask, std::span<const uint8_t> raw, SyncFramePayloadV2& out);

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
	std::vector<uint8_t>& outWire);

DecodeError DecodeSingleFrame(
	std::span<const uint8_t> wire,
	RelaySyncHeaderV2& outHeader,
	SyncFramePayloadV2& outPayload);

DecodeError PackSyncBundles(
	const std::vector<std::vector<uint8_t>>& frames,
	size_t maxBundleBytes,
	std::vector<std::vector<uint8_t>>& outBundles);

DecodeError UnpackSyncBundle(
	std::span<const uint8_t> wire,
	std::vector<std::span<const uint8_t>>& outSubFrames);

} // namespace RelaySyncV2
