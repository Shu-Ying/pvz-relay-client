#include "RelaySyncReplicaV2.h"

#include "BattleHud.h"
#include "ZombieStatusMeter.h"
#include "WidescreenBush.h"
#include "BattleLighting.h"
#include "ExtensionPlants.h"
#include "LawnEnvironment.h"
#include "LightningReed.h"
#include "PoolEffect.h"
#include "RelayClient.h"
#include "RelayCoop.h"
#include "RelaySpectatorView.h"
#include "ReanimationLawn.h"
#include "../Board.h"
#include "../Coin.h"
#include "../Plant.h"
#include "../Projectile.h"
#include "../SeedPacket.h"
#include "../Zombie.h"
#include "../../GameConstants.h"
#include "../../LawnApp.h"
#include "../../Resources.h"
#include "../../PvzpLib/PvzpCommon.h"
#include "../../PvzpLib/Reanimator.h"
#include "../../SexyAppFramework/graphics/GLInterface.h"
#include "../../SexyAppFramework/graphics/Graphics.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <limits>
#include <unordered_set>

namespace RelaySyncV2
{

namespace
{

constexpr float kTicksPerSec = 100.0f;
constexpr float kSnapJumpThresholdPx = 72.0f;

float Q4ToFloat(int16_t v) { return static_cast<float>(v) / 16.0f; }
float Q8ToFloat(int16_t v) { return static_cast<float>(v) / 256.0f; }

// Cached reusable Reanimation pool per ReanimationType (zero per-frame heap allocation;
// inherits Batch 1-3 GPU atlas batching & Reanimator per-frame group directory!).
struct ReplicaReanimCache
{
    std::array<std::unique_ptr<Reanimation>, static_cast<size_t>(ReanimationType::NUM_REANIMS)> plantHeads;
	WidescreenBush::BushController bush;
	std::array<std::unique_ptr<Reanimation>, static_cast<size_t>(ReanimationType::NUM_REANIMS)> pool;

	Reanimation* Get(ReanimationType type)
	{
		const auto idx = static_cast<size_t>(type);
		if (idx >= pool.size() || !gReanimatorDefArray || idx >= gReanimatorDefCount)
			return nullptr;
		if (!pool[idx])
		{
			if (type >= REANIM_BLOOMERANG && !gReanimatorDefArray[idx].mTracks.tracks) return nullptr;
			ReanimatorEnsureDefinitionLoaded(type, false);
			if (!gReanimatorDefArray[idx].mTracks.count) return nullptr;
			auto r = std::make_unique<Reanimation>();
			r->ReanimationInitializeType(0.0f, 0.0f, type);
			pool[idx] = std::move(r);
		}
		return pool[idx].get();
	}

	void Reset()
	{
		for (auto& p : pool) p.reset();
        for (auto& p : plantHeads) p.reset();
		bush = {};
	}
};

ReplicaReanimCache& SharedReanimCache()
{
	static ReplicaReanimCache cache;
	return cache;
}

} // namespace

static bool DrawReplicaAnimatedPlant(Sexy::Graphics* g, SeedType seed,
    float x, float y, uint8_t action, float phase)
{
    bool hasHead = false;
    switch (seed)
    {
    case SEED_PEASHOOTER: case SEED_SNOWPEA:
    case SEED_REPEATER: case SEED_LEFTPEATER:
    case SEED_GATLINGPEA:
        hasHead = true;
        break;
    case SEED_SUNFLOWER: case SEED_PRIMAL_SUNFLOWER:
    case SEED_PRIMAL_PEASHOOTER: case SEED_BLOOMERANG:
    case SEED_CABBAGEPULT: case SEED_MELONPULT:
    case SEED_WINTERMELON: case SEED_PUFFSHROOM:
    case SEED_FUMESHROOM: case SEED_CATTAIL:
        break;
    default:
        return false;
    }
    auto& cache = SharedReanimCache();
    const auto type = GetPlantDefinition(seed).mReanimationType;
    auto* body = cache.Get(type);
    if (!body || !body->TrackExists("anim_idle"))
        return false;
    if (hasHead && !body->TrackExists("anim_head_idle"))
        return false;

    const char* clip = action == 193 && body->TrackExists("anim_shooting")
        ? "anim_shooting" : "anim_idle";
    body->SetFramesForLayer(clip);
    body->mLoopType = REANIM_LOOP;
    body->mAnimTime = std::clamp(phase, 0.0f, 0.999999f);
    body->mColorOverride = Sexy::Color::White;
    body->mOverlayMatrix.LoadIdentity();
    if (seed == SEED_PUFFSHROOM)
        y += 5.0f;
    body->SetPosition(x, y);
    if (seed == SEED_LEFTPEATER)
    {
        body->mOverlayMatrix.m00 = -1.0f;
        body->mOverlayMatrix.m02 += 80.0f;
    }
    body->DrawAllRenderGroups(g);

    if (hasHead)
    {
        auto& slot = cache.plantHeads[static_cast<size_t>(type)];
        if (!slot)
        {
            slot = std::make_unique<Reanimation>();
            slot->ReanimationInitializeType(0.0f, 0.0f, type);
        }
        auto& head = *slot;
        const char* headClip = action == 192 && head.TrackExists("anim_shooting")
            ? "anim_shooting" : "anim_head_idle";
        head.SetFramesForLayer(headClip);
        head.mLoopType = REANIM_LOOP;
        head.mAnimTime = body->mAnimTime;
        head.mColorOverride = Sexy::Color::White;
        body->mFrameBasePose = body->mFrameStart;
        const char* stem = body->TrackExists("anim_stem") ? "anim_stem" : "anim_idle";
        body->GetAttachmentOverlayMatrix(body->FindTrackIndex(stem), head.mOverlayMatrix);
        head.DrawAllRenderGroups(g);
    }
    return true;
}

void ResetReplicaRendererCache()
{
	SharedReanimCache().Reset();
}

namespace
{

ReanimationType ZombieBodyReanim(ZombieType zt)
{
	switch (zt)
	{
	case ZOMBIE_BOSS: return REANIM_BOSS;
	case ZOMBIE_FOOTBALL: return REANIM_ZOMBIE_FOOTBALL;
	case ZOMBIE_NEWSPAPER: return REANIM_ZOMBIE_NEWSPAPER;
	case ZOMBIE_POLEVAULTER: return REANIM_POLEVAULTER;
	case ZOMBIE_DANCER: return REANIM_DANCER;
	case ZOMBIE_BACKUP_DANCER: return REANIM_BACKUP_DANCER;
	case ZOMBIE_SNORKEL: return REANIM_SNORKEL;
	case ZOMBIE_ZAMBONI: return REANIM_ZOMBIE_ZAMBONI;
	case ZOMBIE_BOBSLED: return REANIM_BOBSLED;
	case ZOMBIE_DOLPHIN_RIDER: return REANIM_ZOMBIE_DOLPHINRIDER;
	case ZOMBIE_JACK_IN_THE_BOX: return REANIM_JACKINTHEBOX;
	case ZOMBIE_BALLOON: return REANIM_BALLOON;
	case ZOMBIE_DIGGER: return REANIM_DIGGER;
	case ZOMBIE_POGO: return REANIM_POGO;
	case ZOMBIE_YETI: return REANIM_YETI;
	case ZOMBIE_BUNGEE: return REANIM_BUNGEE;
	case ZOMBIE_LADDER: return REANIM_LADDER;
	case ZOMBIE_CATAPULT: return REANIM_CATAPULT;
	case ZOMBIE_GARGANTUAR:
	case ZOMBIE_REDEYE_GARGANTUAR: return REANIM_GARGANTUAR;
	case ZOMBIE_IMP: return REANIM_IMP;
	case ZOMBIE_EXPLORER:
		return ExtensionPlants::ExplorerAvailable() ? REANIM_EXPLORER : REANIM_ZOMBIE;
	default:
		return REANIM_ZOMBIE;
	}
}

bool HasBushlessWidescreenEdge(BackgroundType bg)
{
	return bg == BACKGROUND_3_POOL || bg == BACKGROUND_4_FOG ||
		bg == BACKGROUND_5_ROOF || bg == BACKGROUND_6_BOSS;
}

float ComputeRightEdgeOpacity(float x, float spawnFadeTicks, bool bushlessWide)
{
	float op = 1.0f;
	if (bushlessWide && x > 780.0f)
	{
		const float fade = std::clamp(spawnFadeTicks / 35.0f, 0.0f, 1.0f);
		op = std::min(op, fade);
	}
	if (x > 910.0f)
	{
		op = std::min(op, std::clamp((960.0f - x) / 50.0f, 0.0f, 1.0f));
	}
	return std::clamp(op, 0.0f, 1.0f);
}

void DrawCapsuleBar(Sexy::Graphics* g, int x, int y, int w, int h, float ratio, const Sexy::Color& fill, const Sexy::Color& bg = Sexy::Color(20, 20, 24, 190))
{
	if (w <= 0 || h <= 0) return;
	const float r = std::clamp(ratio, 0.0f, 1.0f);
	g->SetColor(bg);
	g->FillRect(x, y, w, h);
	const int fw = static_cast<int>(std::lround(r * static_cast<float>(w - 2)));
	if (fw > 0)
	{
		g->SetColor(fill);
		g->FillRect(x + 1, y + 1, fw, std::max(1, h - 2));
	}
}

Sexy::Color ElementColor(uint8_t elemType)
{
	switch (elemType)
	{
	case 1: return Sexy::Color(92, 198, 255);  // Ice
	case 2: return Sexy::Color(255, 118, 42);  // Fire
	case 3: return Sexy::Color(152, 232, 82);  // Poison
	case 4: return Sexy::Color(186, 128, 255); // Shock
	default: return Sexy::Color(220, 220, 220);
	}
}

Sexy::Image* ProjectileSprite(uint8_t kind, uint16_t visualFlags, int& outCelCol)
{
	outCelCol = 0;
	switch (static_cast<ProjectileType>(kind))
	{
	case PROJECTILE_SNOWPEA: return IMAGE_PROJECTILESNOWPEA;
	case PROJECTILE_CABBAGE: return IMAGE_REANIM_CABBAGEPULT_CABBAGE;
	case PROJECTILE_MELON: return IMAGE_REANIM_MELONPULT_MELON;
	case PROJECTILE_WINTERMELON: return IMAGE_REANIM_WINTERMELON_PROJECTILE;
	case PROJECTILE_KERNEL: return IMAGE_REANIM_CORNPULT_KERNAL;
	case PROJECTILE_BUTTER: return IMAGE_REANIM_CORNPULT_BUTTER;
	case PROJECTILE_STAR: return IMAGE_PROJECTILE_STAR;
	case PROJECTILE_SPIKE: return IMAGE_PROJECTILECACTUS;
	case PROJECTILE_PUFF: return IMAGE_PUFFSHROOM_PUFF1;
	case PROJECTILE_COBBIG: return IMAGE_REANIM_COBCANNON_COB;
	case PROJECTILE_FIREBALL:
	case PROJECTILE_PEA:
	default:
		if ((visualFlags & ProjFire) != 0 || kind == static_cast<uint8_t>(PROJECTILE_FIREBALL))
			return IMAGE_PROJECTILEPEA;
		return IMAGE_PROJECTILEPEA;
	}
}

} // namespace

// ============================================================================
// PlaybackClockV2
// ============================================================================

void PlaybackClockV2::Reset(bool coopMode)
{
	mCoopMode = coopMode;
	mInitialized = false;
	mLatestAuthTick = 0;
	mLastArrivalMs = 0;
	mEwmaIntervalMs = coopMode ? 33.3 : 50.0;
	mEwmaJitterMs = 4.0;
	mTargetDelayMs = coopMode ? 45.0 : 110.0;
	mRenderTick = 0.0;
	mCoastMs = 0.0f;
	mCurrentRate = 1.0f;
}

void PlaybackClockV2::SetCoopMode(bool coopMode)
{
	if (mCoopMode == coopMode) return;
	mCoopMode = coopMode;
	const double lo = mCoopMode ? 35.0 : 90.0;
	const double hi = mCoopMode ? 80.0 : 200.0;
	mTargetDelayMs = std::clamp(mEwmaIntervalMs + 1.5 * mEwmaJitterMs, lo, hi);
}

void PlaybackClockV2::OnAuthoritativeFrame(uint32_t boardTick, uint64_t arrivalMs)
{
	if (!mInitialized)
	{
		mInitialized = true;
		mLatestAuthTick = boardTick;
		mLastArrivalMs = arrivalMs;
		mTargetDelayMs = mCoopMode ? 45.0 : 110.0;
		const double delayTicks = mTargetDelayMs / 10.0;
		mRenderTick = static_cast<double>(boardTick) > delayTicks
			? static_cast<double>(boardTick) - delayTicks
			: 0.0;
		mCoastMs = 0.0f;
		mCurrentRate = 1.0f;
		return;
	}

	if (arrivalMs > mLastArrivalMs)
	{
		const double dtMs = static_cast<double>(std::min<uint64_t>(arrivalMs - mLastArrivalMs, 500));
		const double dev = std::abs(dtMs - mEwmaIntervalMs);
		mEwmaIntervalMs = mEwmaIntervalMs * 0.85 + dtMs * 0.15;
		mEwmaJitterMs = mEwmaJitterMs * 0.85 + dev * 0.15;
		const double lo = mCoopMode ? 35.0 : 90.0;
		const double hi = mCoopMode ? 80.0 : 200.0;
		mTargetDelayMs = std::clamp(mEwmaIntervalMs + 1.5 * mEwmaJitterMs, lo, hi);
		mLastArrivalMs = arrivalMs;
	}

	if (boardTick > mLatestAuthTick)
	{
		mLatestAuthTick = boardTick;
		// Snap render tick forward if vastly behind (e.g., after silent fast-forward / pause resume).
		const double targetTick = static_cast<double>(mLatestAuthTick) - (mTargetDelayMs / 10.0);
		if (targetTick - mRenderTick > 40.0 || mRenderTick > static_cast<double>(mLatestAuthTick) + 20.0)
		{
			mRenderTick = std::max(0.0, targetTick);
			mCoastMs = 0.0f;
		}
	}
}

void PlaybackClockV2::Advance(float dtSec, uint64_t /*nowMs*/)
{
	if (!mInitialized || dtSec <= 0.0f)
		return;
	const float clampedDt = std::min(dtSec, 0.1f);
	const double authTick = static_cast<double>(mLatestAuthTick);
	const double targetTick = std::max(0.0, authTick - (mTargetDelayMs / 10.0));

	if (mRenderTick >= authTick - 0.01)
	{
		// Coasting soft-brake: smoothly decay rate from 1.0 -> 0.35 over 150 ms, then 0.0.
		mCoastMs += clampedDt * 1000.0f;
		if (mCoastMs >= 150.0f)
		{
			mCurrentRate = 0.0f;
		}
		else
		{
			mCurrentRate = std::max(0.25f, 1.0f - 0.65f * (mCoastMs / 150.0f));
		}
		mRenderTick += static_cast<double>(clampedDt * kTicksPerSec * mCurrentRate);
	}
	else
	{
		mCoastMs = 0.0f;
		const double lagTicks = targetTick - mRenderTick;
		if (lagTicks > 2.0)
		{
			// Smooth 1.08x..1.12x catchup back to target buffer watermark.
			const float extra = static_cast<float>(std::clamp(lagTicks * 0.015, 0.08, 0.12));
			mCurrentRate = 1.0f + extra;
		}
		else if (lagTicks < -2.0)
		{
			// Slightly too close to frontier -> gently ease back to target watermark.
			mCurrentRate = 0.94f;
		}
		else
		{
			mCurrentRate = 1.0f;
		}
		mRenderTick += static_cast<double>(clampedDt * kTicksPerSec * mCurrentRate);
		if (mRenderTick > authTick)
			mRenderTick = authTick;
	}
}

// ============================================================================
// ReplicaWorld
// ============================================================================

void ReplicaWorld::Reset(uint8_t seatIndex, bool coopMode)
{
	mSeatIndex = seatIndex & 3u;
	mCoopMode = coopMode;
	mHasAnchor = false;
	mEpochId = 0;
	mLastSeq = 0;
	mHighestSeenSeq = 0;
	mLastBoardTick = 0;
	mLastFrameReceivedMs = 0;
	mMowerMask = 0;
	mClock.Reset(coopMode);
	mEnvHud = {};
	mCoopExt = {};
	mCustomSprites = {};
	mPlants.clear();
	mZombies.clear();
	mProjectiles.clear();
	mLoot.clear();
	mGridItems.clear();
	mEffects.clear();
	mAudioQueue.clear();
	mNextCueMs.fill(0);
	mReorderBuf.clear();
	mGapDetectedAtMs = 0;
	mLastNackSentMs = 0;
	mPoolCounter = 0;
	mStats = {};
}

void ReplicaWorld::SetCoopMode(bool coopMode)
{
	mCoopMode = coopMode;
	mClock.SetCoopMode(coopMode);
}

BackgroundType ReplicaWorld::SceneBackground() const
{
	if (mEnvHud.terrain)
		return static_cast<BackgroundType>(mEnvHud.terrain->bg_type);
	return BACKGROUND_1_DAY;
}

bool ReplicaWorld::IsZombieHardCC(const ReplicaZombie& z) const
{
	return (z.stateFlags & ZombieHardCC) != 0;
}

bool ReplicaWorld::IsZombiePlantWallExempt(const ReplicaZombie& z) const
{
	const auto zt = static_cast<ZombieType>(z.kind);
	if (zt == ZOMBIE_BALLOON || zt == ZOMBIE_DIGGER || zt == ZOMBIE_BUNGEE)
		return true;
	// Pole vaulter still holding pole (vaults over plant instead of stopping on front edge)
	if (zt == ZOMBIE_POLEVAULTER && (z.stateFlags & ZombieHasObject) != 0)
		return true;
	// BlindBox vase/canister state
	if ((z.stateFlags & ZombieBlindBox) != 0)
		return true;
	return false;
}

ReanimationType ReplicaZombie::BodyType() const
{
	return ZombieBodyReanim(static_cast<ZombieType>(kind));
}

bool ReplicaZombie::TorchLit(const Reanimation* body) const
{
	if (kind != ZOMBIE_EXPLORER || !body || body->mReanimationType != REANIM_EXPLORER ||
		!body->mDefinition || !body->mTrackInstances) return false;
	const auto& tracks = body->mDefinition->mTracks;
	for (int i = 0; i < tracks.count && i < 192; ++i)
	{
		const char* name = tracks.tracks[i].mName;
		if (name && std::string_view(name).starts_with("fx_flame_") &&
			static_cast<size_t>(i / 8) < trackBitmap.size() && (trackBitmap[i / 8] & (1u << (i % 8))) &&
			body->mTrackInstances[i].mRenderGroup != RENDER_GROUP_HIDDEN)
			return true;
	}
	return false;
}

float ReplicaWorld::FindEdiblePlantFrontX(uint8_t row, float zombieX) const
{
	float bestFrontX = -1000.0f;
	for (const auto& [_, p] : mPlants)
	{
		if (p.row != row)
			continue;
		const auto st = static_cast<SeedType>(p.seedType);
		if (st == SEED_SPIKEWEED || st == SEED_SPIKEROCK || st == SEED_LILYPAD || st == SEED_FLOWERPOT)
			continue;
		const float frontX = static_cast<float>(LAWN_XMIN + p.col * LAWN_TILE_WIDTH + 52);
		if (frontX <= zombieX + 26.0f && frontX > bestFrontX)
			bestFrontX = frontX;
	}
	return bestFrontX;
}

uint32_t CatchupTargetTick(const WireBatch& packets, uint8_t seat)
{
	uint32_t target = 0;
	std::vector<std::span<const uint8_t>> frames;
	for (const auto& packet : packets)
	{
		RelaySyncHeaderV2 hdr{};
		if (ParseHeader(packet, hdr) != DecodeError::Ok || hdr.SeatIndex() != seat) continue;
		if (!hdr.IsBundle())
		{
			target = std::max(target, hdr.board_tick);
			continue;
		}
		frames.clear();
		if (UnpackSyncBundle(packet, frames) != DecodeError::Ok) continue;
		for (auto frame : frames)
			if (ParseHeader(frame, hdr) == DecodeError::Ok && hdr.SeatIndex() == seat && !hdr.IsBundle())
				target = std::max(target, hdr.board_tick);
	}
	return target;
}

bool ReplicaWorld::IngestWirePacket(std::span<const uint8_t> wire, uint64_t nowMs, bool isLanUdp, uint32_t catchupTarget)
{
	RelaySyncHeaderV2 outer{};
	if (ParseHeader(wire, outer) != DecodeError::Ok)
	{
		++mStats.droppedFrames;
		return false;
	}
	if (outer.SeatIndex() != mSeatIndex)
	{
		++mStats.droppedFrames;
		return false;
	}

	std::vector<std::span<const uint8_t>> subFrames;
	if (outer.IsBundle())
	{
		if (UnpackSyncBundle(wire, subFrames) != DecodeError::Ok || subFrames.empty())
		{
			++mStats.droppedFrames;
			return false;
		}
	}
	else
	{
		subFrames.push_back(wire);
	}

	// Decode all sub-frames in this packet (supports multi-bundle catchup & silent fast-forward).
	std::vector<DecodedFrameItem> batch;
	batch.reserve(subFrames.size());
	uint32_t latestTickInBatch = std::max(catchupTarget, outer.epoch_id == mEpochId ? mLastBoardTick : 0u);
	for (const auto& [_, buffered] : mReorderBuf)
		if (buffered.hdr.epoch_id == outer.epoch_id) latestTickInBatch = std::max(latestTickInBatch, buffered.hdr.board_tick);
	for (const auto sub : subFrames)
	{
		DecodedFrameItem item{};
		if (DecodeSingleFrame(sub, item.hdr, item.payload) != DecodeError::Ok)
		{
			++mStats.droppedFrames;
			return false;
		}
		if (item.hdr.SeatIndex() != mSeatIndex)
		{
			++mStats.droppedFrames;
			return false;
		}
		latestTickInBatch = std::max(latestTickInBatch, item.hdr.board_tick);
		batch.push_back(std::move(item));
	}
	if (batch.empty())
		return false;

	bool anyApplied = false;
	for (auto& item : batch)
	{
		const bool isIFrame = item.hdr.IsIFrame();
		const bool silent = (latestTickInBatch > item.hdr.board_tick) &&
			(latestTickInBatch - item.hdr.board_tick > SilentFastForwardThresholdTicks);

		if (isIFrame)
		{
			bool forceReanchor = false;
			if (mHasAnchor)
			{
				const int32_t epDiff = EpochIdDiff(item.hdr.epoch_id, mEpochId);
				if (epDiff < 0)
				{
					// Stale anchor from an older epoch: ignore to prevent rewind.
					continue;
				}
				if (epDiff == 0 && !FrameSeqAfter(item.hdr.frame_seq, mLastSeq))
				{
					if (item.hdr.board_tick <= mLastBoardTick)
					{
						// Duplicate or older I-frame in the current epoch: never rewind state.
						continue;
					}
					// Publisher reconnected/rebuilt with fresh seq=1 at a newer board_tick: re-anchor immediately.
					forceReanchor = true;
				}
			}
			mReorderBuf.clear();
			mGapDetectedAtMs = 0;
			mHighestSeenSeq = item.hdr.frame_seq;
			if (forceReanchor)
				mHasAnchor = false;
			ApplyDecodedFrame(item.hdr, item.payload, nowMs, silent);
			anyApplied = true;
			DrainReorderWindow(nowMs, latestTickInBatch);
			continue;
		}

		// P-Frame causal check (epoch_id priority + unified wrap-safe sequence comparison).
		if (!mHasAnchor || item.hdr.epoch_id != mEpochId)
		{
			++mStats.droppedFrames;
			continue;
		}
		const int32_t diff = FrameSeqDiff(item.hdr.frame_seq, mLastSeq);
		if (diff <= 0)
		{
			// Duplicate / already applied
			continue;
		}
		if (FrameSeqAfter(item.hdr.frame_seq, mHighestSeenSeq))
			mHighestSeenSeq = item.hdr.frame_seq;

		const uint32_t expectedNext = NextFrameSeq(mLastSeq);
		if (item.hdr.base_seq == mLastSeq && item.hdr.frame_seq == expectedNext)
		{
			ApplyDecodedFrame(item.hdr, item.payload, nowMs, silent);
			anyApplied = true;
			DrainReorderWindow(nowMs, latestTickInBatch);
			continue;
		}

		// Out-of-order future P-Frame: buffer in 4-frame micro-reorder window (LAN UDP or burst reorder).
		if (diff >= 2 && diff <= static_cast<int32_t>(ReorderWindowSize + 1))
		{
			if (mReorderBuf.size() < ReorderWindowSize || mReorderBuf.contains(item.hdr.frame_seq))
			{
				mReorderBuf[item.hdr.frame_seq] = std::move(item);
				++mStats.outOfOrderBuffered;
				if (mGapDetectedAtMs == 0)
					mGapDetectedAtMs = nowMs;
			}
			else
			{
				if (mGapDetectedAtMs == 0)
					mGapDetectedAtMs = nowMs;
				++mStats.droppedFrames;
			}
		}
		else
		{
			// Gap exceeds reorder window: keep mGapDetectedAtMs armed until gap actually heals
			// or epoch switches so 60 ms / 250 ms SYNC_NACK fires reliably.
			if ((isLanUdp || diff > 1) && mGapDetectedAtMs == 0)
				mGapDetectedAtMs = nowMs;
			++mStats.droppedFrames;
		}
	}

	if (mReorderBuf.empty() && !FrameSeqAfter(mHighestSeenSeq, mLastSeq))
		mGapDetectedAtMs = 0;

	return anyApplied;
}

void ReplicaWorld::DrainReorderWindow(uint64_t nowMs, uint32_t latestTick)
{
	while (!mReorderBuf.empty())
	{
		auto it = mReorderBuf.find(NextFrameSeq(mLastSeq));
		if (it == mReorderBuf.end())
			break;
		auto item = std::move(it->second);
		mReorderBuf.erase(it);
		if (item.hdr.epoch_id == mEpochId && item.hdr.base_seq == mLastSeq)
		{
			const bool silent = (latestTick > item.hdr.board_tick) &&
				(latestTick - item.hdr.board_tick > SilentFastForwardThresholdTicks);
			ApplyDecodedFrame(item.hdr, item.payload, nowMs, silent);
		}
	}
	if (mReorderBuf.empty() && !FrameSeqAfter(mHighestSeenSeq, mLastSeq))
		mGapDetectedAtMs = 0;
}

bool ReplicaWorld::TakePendingNack(uint64_t nowMs, SyncNackV2& outNack)
{
	if (!mHasAnchor || mGapDetectedAtMs == 0)
		return false;
	if (nowMs < mGapDetectedAtMs + ReorderGapNackMs)
		return false;
	if (mLastNackSentMs != 0 && nowMs < mLastNackSentMs + NackCooldownMs)
		return false;
	mLastNackSentMs = nowMs;
	++mStats.nacksRequested;
	outNack.seat_index = mSeatIndex;
	outNack.epoch_id = mEpochId;
	outNack.last_good_seq = mLastSeq;
	return true;
}

void ReplicaWorld::ApplyDecodedFrame(
	const RelaySyncHeaderV2& hdr,
	const SyncFramePayloadV2& payload,
	uint64_t nowMs,
	bool stateOnlySilent)
{
	const bool isIFrame = hdr.IsIFrame();
	const bool epochChanged = !mHasAnchor || (hdr.epoch_id != mEpochId);
	if (epochChanged)
	{
		mPlants.clear();
		mZombies.clear();
		mProjectiles.clear();
		mLoot.clear();
		mGridItems.clear();
		mEffects.clear();
		mAudioQueue.clear();
		mNextCueMs.fill(0);
		mClock.Reset(mCoopMode);
	}

	mHasAnchor = true;
	mEpochId = hdr.epoch_id;
	mLastSeq = hdr.frame_seq;
	mLastBoardTick = hdr.board_tick;
	mLastFrameReceivedMs = nowMs;
	++mStats.framesApplied;
	if (isIFrame) ++mStats.iframesApplied;
	else ++mStats.pframesApplied;
	if (stateOnlySilent) ++mStats.silentFastForwardFrames;

	if (payload.env_hud)
		ApplyEnvHud(*payload.env_hud, isIFrame);
	if (payload.plants)
		ApplyPlants(*payload.plants, isIFrame, stateOnlySilent);
	else if (isIFrame)
		mPlants.clear();

	if (payload.zombies)
		ApplyZombies(*payload.zombies, isIFrame, stateOnlySilent);
	else if (isIFrame)
		mZombies.clear();

	if (payload.proj_events)
		ApplyProjectiles(*payload.proj_events, isIFrame, stateOnlySilent, hdr.board_tick);
	else if (isIFrame)
		mProjectiles.clear();

	if (payload.loot_events)
		ApplyLoot(*payload.loot_events, isIFrame, hdr.board_tick);
	else if (isIFrame)
		mLoot.clear();

	if (payload.grid_and_fx)
		ApplyGridAndFx(*payload.grid_and_fx, isIFrame, stateOnlySilent);
	else if (isIFrame)
		mGridItems.clear();

	if (isIFrame) mCoopExt = {};
	if (payload.coop_ext)
	{
		mCoopExt.hotspots = payload.coop_ext->hotspots;
		mCoopExt.tracks = payload.coop_ext->tracks;
		if (isIFrame || payload.coop_ext->p2_slots.empty())
		{
			mCoopExt.butter_cd_ms = payload.coop_ext->butter_cd_ms;
			mCoopExt.p1_cursor = payload.coop_ext->p1_cursor;
			mCoopExt.p2_cursor = payload.coop_ext->p2_cursor;
			if (isIFrame) mCoopExt.p2_slots = payload.coop_ext->p2_slots;
		}
		else
		{
			mCoopExt.butter_cd_ms = payload.coop_ext->butter_cd_ms;
			mCoopExt.p1_cursor = payload.coop_ext->p1_cursor;
			mCoopExt.p2_cursor = payload.coop_ext->p2_cursor;
			for (const auto& s : payload.coop_ext->p2_slots)
			{
				auto it = std::ranges::find(mCoopExt.p2_slots, s.slot_idx, &SeedSlotDelta::slot_idx);
				if (it != mCoopExt.p2_slots.end()) *it = s;
				else mCoopExt.p2_slots.push_back(s);
			}
		}
	}

	if (payload.custom_sprites)
		mCustomSprites = *payload.custom_sprites;
	else if (isIFrame)
		mCustomSprites.entries.clear();

	mClock.OnAuthoritativeFrame(hdr.board_tick, nowMs);
}

void ReplicaWorld::ApplyEnvHud(const EnvHudSection& env, bool isIFrame)
{
	if (isIFrame)
	{
		mEnvHud = env;
		return;
	}
	if (env.core) mEnvHud.core = env.core;
	if (env.score) mEnvHud.score = env.score;
	if (env.terrain) mEnvHud.terrain = env.terrain;
	if (env.boss) mEnvHud.boss = env.boss;
	if (env.slots)
	{
		if (!mEnvHud.slots)
			mEnvHud.slots = env.slots;
		else
		{
			mEnvHud.slots->glove_cd_ms = env.slots->glove_cd_ms;
			for (const auto& ds : env.slots->slots)
			{
				auto it = std::ranges::find(mEnvHud.slots->slots, ds.slot_idx, &SeedSlotDelta::slot_idx);
				if (it != mEnvHud.slots->slots.end()) *it = ds;
				else mEnvHud.slots->slots.push_back(ds);
			}
		}
	}
}

void ReplicaWorld::ApplyPlants(const PlantsSection& sec, bool isIFrame, bool stateOnlySilent)
{
	if (isIFrame)
	{
		std::unordered_map<uint16_t, ReplicaPlant> fresh;
		fresh.reserve(sec.spawns.size());
		for (const auto& s : sec.spawns)
		{
			ReplicaPlant rp{};
			rp.id = s.plant_id;
			rp.row = s.row;
			rp.col = s.col;
			rp.layer = s.layer;
			rp.seedType = s.seed_type;
			rp.imitaterType = s.imitater_type;
			rp.starAndFlags = s.star_and_flags;
			rp.hp = s.hp;
			rp.maxHp = s.max_hp;
			rp.armor = s.armor;
			rp.maxArmor = s.max_armor;
			rp.actionTag = s.action_tag;
			rp.phaseQ8 = s.phase_q8;
			if (auto prev = mPlants.find(s.plant_id); prev != mPlants.end() && prev->second.actionTag == rp.actionTag && rp.actionTag != 192 && rp.actionTag != 193)
				rp.localAnimPhase = prev->second.localAnimPhase;
			else
				rp.localAnimPhase = static_cast<float>(s.phase_q8) / 255.0f;
			fresh[rp.id] = rp;
		}
		mPlants = std::move(fresh);
	}
	else
	{
		for (const auto& rm : sec.removes)
		{
			auto it = mPlants.find(rm.plant_id);
			if (it != mPlants.end())
			{
				if (!stateOnlySilent && rm.remove_reason == 5 && mEffects.size() < 256)
				{
					// Reason 5: Explorer torch 0.40s burn-to-ash transition
					const bool pool = SceneBackground() == BACKGROUND_3_POOL || SceneBackground() == BACKGROUND_4_FOG;
					const bool roof = SceneBackground() == BACKGROUND_5_ROOF || SceneBackground() == BACKGROUND_6_BOSS;
					const float px = static_cast<float>(LAWN_XMIN + it->second.col * LAWN_TILE_WIDTH);
					const float py = static_cast<float>(LawnEnvironment::GridDrawY(it->second.col, it->second.row, pool, roof));
					mEffects.push_back(TransientEffect{5, rm.plant_id, px, py, 0.0f, 0.0f, 0.0f, it->second.seedType, {}, 0.0f, 0.40f});
				}
				mPlants.erase(it);
			}
		}
		for (const auto& s : sec.spawns)
		{
			ReplicaPlant rp{};
			rp.id = s.plant_id;
			rp.row = s.row;
			rp.col = s.col;
			rp.layer = s.layer;
			rp.seedType = s.seed_type;
			rp.imitaterType = s.imitater_type;
			rp.starAndFlags = s.star_and_flags;
			rp.hp = s.hp;
			rp.maxHp = s.max_hp;
			rp.armor = s.armor;
			rp.maxArmor = s.max_armor;
			rp.actionTag = s.action_tag;
			rp.phaseQ8 = s.phase_q8;
			rp.localAnimPhase = static_cast<float>(s.phase_q8) / 255.0f;
			if (auto old = mPlants.find(rp.id); old != mPlants.end() && old->second.actionTag == rp.actionTag && rp.actionTag != 192 && rp.actionTag != 193)
				rp.localAnimPhase = old->second.localAnimPhase;
			mPlants.insert_or_assign(rp.id, rp);
		}
	}

	for (const auto& p : sec.patches)
	{
		auto it = mPlants.find(p.plant_id);
		if (it == mPlants.end()) continue;
		auto& rp = it->second;
		if (p.dirty_bits & PlantDirtyAction)
		{
			rp.actionTag = p.action_tag;
			rp.phaseQ8 = p.phase_q8;
			rp.localAnimPhase = static_cast<float>(p.phase_q8) / 255.0f;
		}
		if (p.dirty_bits & PlantDirtyHealth)
		{
			rp.hp = p.hp;
			rp.armor = p.armor;
		}
		if (p.dirty_bits & PlantDirtyElement)
		{
			rp.elemType = p.elem_type;
			rp.elemGaugeBp = p.elem_gauge_bp;
		}
		if (p.dirty_bits & PlantDirtyRolling)
		{
			rp.rollX = Q4ToFloat(p.roll_x_q4);
			rp.rollY = Q4ToFloat(p.roll_y_q4);
			rp.hasRollPos = true;
		}
	}
}

void ReplicaWorld::ApplyZombies(const ZombiesSection& sec, bool isIFrame, bool stateOnlySilent)
{
	const auto initZombie = [&](const ZombieSpawn& s, const ReplicaZombie* prev) {
		ReplicaZombie rz{};
		rz.id = s.zombie_id;
		rz.kind = s.kind;
		rz.row = s.row;
		rz.xAuth = Q4ToFloat(s.x_q4);
		rz.yAuth = Q4ToFloat(s.y_q4);
		rz.vx = Q8ToFloat(s.vx_q8);
		rz.altitude = Q4ToFloat(s.altitude_q4);
		rz.stateFlags = s.state_flags;
		rz.charmOwnerSeat = s.charm_owner_seat;
		rz.helmType = s.helm_type;
		rz.extraHelmType = s.extra_helm_type;
		rz.shieldType = s.shield_type;
		rz.bodyHp = s.body_hp;
		rz.bodyMaxHp = s.body_max_hp;
		rz.helmHp = s.helm_hp;
		rz.helmMaxHp = s.helm_max_hp;
		rz.extraHelmHp = s.extra_helm_hp;
		rz.extraHelmMaxHp = s.extra_helm_max_hp;
		rz.shieldHp = s.shield_hp;
		rz.shieldMaxHp = s.shield_max_hp;
		rz.trackBitmap = s.track_bitmap;
		for (const auto& tg : s.track_groups)
			if (tg.render_group != 0)
				rz.nonZeroTracks[tg.track_idx] = tg.render_group;

		if (prev && prev->kind == rz.kind && (std::abs(prev->xVis - rz.xAuth) <= kSnapJumpThresholdPx ||
			((prev->stateFlags | rz.stateFlags) & ZombieFreeMotion) ||
			((prev->stateFlags ^ rz.stateFlags) & ZombieHardCC)))
		{
			// Seamless I-Frame refresh: absorb small difference into smooth residual instead of popping.
			rz.errX = prev->xVis - rz.xAuth;
			rz.errY = prev->yVis - rz.yAuth;
			rz.xVis = prev->xVis;
			rz.yVis = prev->yVis;
			rz.prevXVis = prev->xVis;
			rz.settling = prev->settling || ((prev->stateFlags ^ rz.stateFlags) & (ZombieHardCC | ZombieFreeMotion)) != 0;
			rz.spawnFadeTicks = prev->spawnFadeTicks;
			rz.localAnimPhase = prev->localAnimPhase;
		}
		else
		{
			rz.xVis = rz.prevXVis = rz.xAuth;
			rz.yVis = rz.yAuth;
			rz.errX = rz.errY = 0.0f;
			rz.spawnFadeTicks = (rz.xAuth > 780.0f && !isIFrame) ? 0.0f : 35.0f;
		}
		return rz;
	};

	if (isIFrame)
	{
		std::unordered_map<uint16_t, ReplicaZombie> fresh;
		fresh.reserve(sec.spawns.size());
		for (const auto& s : sec.spawns)
		{
			auto prevIt = mZombies.find(s.zombie_id);
			fresh[s.zombie_id] = initZombie(s, prevIt != mZombies.end() ? &prevIt->second : nullptr);
		}
		mZombies = std::move(fresh);
	}
	else
	{
		for (const auto& rm : sec.removes)
		{
			auto it = mZombies.find(rm.zombie_id);
			if (it != mZombies.end())
			{
				if (!stateOnlySilent && (rm.death_mode == 1 || rm.death_mode == 2) && mEffects.size() < 256)
				{
					// death_mode 1=ash burn, 2=0.35s electric char
					mEffects.push_back(TransientEffect{
						static_cast<uint8_t>(rm.death_mode == 2 ? 6 : 5),
						rm.zombie_id, it->second.xVis, it->second.yVis, 0.0f, 0.0f, 0.0f, it->second.kind, {}, 0.0f, 0.35f
					});
				}
				mZombies.erase(it);
			}
		}
		for (const auto& s : sec.spawns)
		{
			const auto prev = mZombies.find(s.zombie_id);
			mZombies.insert_or_assign(s.zombie_id, initZombie(s, prev == mZombies.end() ? nullptr : &prev->second));
		}
	}

	for (const auto& p : sec.patches)
	{
		auto it = mZombies.find(p.zombie_id);
		if (it == mZombies.end()) continue;
		auto& rz = it->second;
		if (p.dirty_bits & ZombieDirtyPos)
		{
			const float newAuthX = Q4ToFloat(p.x_q4);
			const float newAuthY = Q4ToFloat(p.y_q4);
			const float newVx = Q8ToFloat(p.vx_q8);
			const float curVisX = rz.xAuth + rz.errX;
			const float curVisY = rz.yAuth + rz.errY;
			const float jumpDist = std::hypot(newAuthX - curVisX, newAuthY - curVisY);
			const uint16_t nextFlags = p.dirty_bits & ZombieDirtyElements ? p.state_flags : rz.stateFlags;
			const bool freeMotion = ((nextFlags | rz.stateFlags) & ZombieFreeMotion) != 0;
			const bool transition = ((nextFlags ^ rz.stateFlags) & (ZombieHardCC | ZombieFreeMotion)) != 0;
			const bool snap = p.pos_mode == 2 || (!transition && !freeMotion && jumpDist > kSnapJumpThresholdPx);
			rz.settling = !snap && (rz.settling || transition || rz.vx * newVx < 0);

			rz.xAuth = newAuthX;
			rz.yAuth = newAuthY;
			rz.vx = newVx;
			rz.lastPosMode = snap ? 2 : p.pos_mode;
			if (snap)
			{
				rz.errX = 0.0f;
				rz.errY = 0.0f;
				rz.xVis = rz.prevXVis = newAuthX;
				rz.yVis = newAuthY;
				rz.lightSnapReset = true;
			}
			else
			{
				// Decoupled residual guarantees exact sub-pixel continuity on patch arrival frame!
				rz.errX = curVisX - newAuthX;
				rz.errY = curVisY - newAuthY;
				rz.xVis = rz.xAuth + rz.errX;
				rz.yVis = rz.yAuth + rz.errY;
			}
		}
		if (p.dirty_bits & ZombieDirtyHealth)
		{
			rz.bodyHp = p.body_hp;
			rz.helmHp = p.helm_hp;
			rz.extraHelmHp = p.extra_helm_hp;
			rz.shieldHp = p.shield_hp;
		}
		if (p.dirty_bits & ZombieDirtyElements)
		{
			rz.slot0Type = p.slot0_type;
			rz.slot0Bp = p.slot0_bp;
			rz.slot1Type = p.slot1_type;
			rz.slot1Bp = p.slot1_bp;
			rz.deathMarks = p.death_mark_stacks;
			if ((rz.stateFlags ^ p.state_flags) & (ZombieHardCC | ZombieFreeMotion)) rz.settling = true;
			rz.stateFlags = p.state_flags;
		}
		if (p.dirty_bits & ZombieDirtyTracks)
		{
			for (const auto& tg : p.track_changes)
			{
				if (tg.render_group == 0) rz.nonZeroTracks.erase(tg.track_idx);
				else rz.nonZeroTracks[tg.track_idx] = tg.render_group;
				const size_t byteIdx = static_cast<size_t>(tg.track_idx >> 3);
				if (byteIdx >= rz.trackBitmap.size())
					rz.trackBitmap.resize(byteIdx + 1, 0);
				if (tg.render_group == RENDER_GROUP_HIDDEN)
					rz.trackBitmap[byteIdx] &= static_cast<uint8_t>(~(1u << (tg.track_idx & 7)));
				else
					rz.trackBitmap[byteIdx] |= static_cast<uint8_t>(1u << (tg.track_idx & 7));
			}
		}
	}
}

void ReplicaWorld::ApplyProjectiles(const ProjEventsSection& sec, bool isIFrame, bool stateOnlySilent, uint32_t latestTick)
{
	decltype(mProjectiles) previous;
	if (isIFrame) previous.swap(mProjectiles);
	// The same snapshot record anchors I-frame entities and newly sampled P-frame entities.
	for (const auto& s : sec.snapshots)
	{
		ReplicaProjectile pr{};
		pr.id = s.proj_id;
		pr.kind = s.kind;
		pr.row = s.row;
		pr.motionType = s.motion_type;
		pr.visualFlags = s.visual_flags;
		pr.spawnX = pr.xVis = Q4ToFloat(s.x_q4);
		pr.spawnY = pr.yVis = Q4ToFloat(s.y_q4);
		pr.spawnZ = pr.zVis = Q4ToFloat(s.z_q4);
		pr.vx = Q8ToFloat(s.vx_q8);
		pr.vy = Q8ToFloat(s.vy_q8);
		pr.vz = Q8ToFloat(s.vz_q8);
		pr.refTick = latestTick; // Snapshot coordinates are already at latestTick
		pr.targetZombieId = s.target_id;
		auto& priorProjectiles = isIFrame ? previous : mProjectiles;
        if (auto it = priorProjectiles.find(pr.id); it != priorProjectiles.end() && it->second.kind == pr.kind)
		{
			auto& old = it->second;
			pr.releasedTargets = std::move(old.releasedTargets);
			if (old.pendingImpactHold && pr.AllowsHold() && old.row == pr.row)
			{
				pr.pendingImpactHold = true;
				pr.holdElapsedMs = old.holdElapsedMs;
				pr.holdX = pr.xVis = old.holdX;
				pr.holdTargetId = old.holdTargetId;
			}
		}
		mProjectiles.insert_or_assign(s.proj_id, std::move(pr));
	}

	for (const auto& s : sec.spawns)
	{
		ReplicaProjectile pr{};
		pr.id = s.proj_id;
		pr.kind = s.kind;
		pr.row = s.row;
		pr.motionType = s.motion_type;
		pr.visualFlags = s.visual_flags;
		pr.spawnX = pr.xVis = Q4ToFloat(s.x_q4);
		pr.spawnY = pr.yVis = Q4ToFloat(s.y_q4);
		pr.spawnZ = pr.zVis = 0.0f;
		pr.vx = Q8ToFloat(s.vx_q8);
		pr.vy = Q8ToFloat(s.vy_q8);
		pr.vz = Q8ToFloat(s.vz_q8);
		pr.refTick = s.spawn_tick; // Only transient spawn+impact pairs carry the original origin.
		pr.targetZombieId = s.target_id;
		const float dtTicks = static_cast<float>(latestTick > pr.refTick ? (latestTick - pr.refTick) : 0u);
		pr.xVis = pr.spawnX + pr.vx * dtTicks;
		pr.yVis = pr.spawnY + pr.vy * dtTicks;
		mProjectiles[pr.id] = pr;
	}

	for (const auto& m : sec.modifies)
	{
		auto it = mProjectiles.find(m.proj_id);
		if (it == mProjectiles.end()) continue;
		auto& pr = it->second;
		pr.kind = m.new_kind;
		pr.row = m.new_row;
		pr.visualFlags = m.visual_flags;
		pr.targetZombieId = m.target_id;
		// Re-anchor motion smoothly at current visual/modified coordinates
		pr.spawnX = pr.xVis = Q4ToFloat(m.x_q4);
		pr.spawnY = pr.yVis = Q4ToFloat(m.y_q4);
		pr.refTick = latestTick;
		if (m.modify_kind == 3 && pr.vx > 0.0f) // Boomerang turnaround
			pr.vx = -pr.vx;
		if (!pr.AllowsHold() || m.modify_kind == 2) pr.pendingImpactHold = false;
	}

	for (const auto& imp : sec.impacts)
	{
		const bool keepAlive = (imp.vfx_and_keep & 0x80u) != 0;
		const float hitX = Q4ToFloat(imp.hit_x_q4);
		auto it = mProjectiles.find(imp.proj_id);
		if (it != mProjectiles.end())
		{
			auto& pr = it->second;
			if (!stateOnlySilent && mEffects.size() < 256)
			{
				if (keepAlive)
				{
					// Piercing projectile (e.g. Barrage Pea): never stalls; shockwave bursts at clamp(hit_x, x_vis - 20, x_vis)
					const float burstX = std::clamp(hitX, pr.xVis - 20.0f, pr.xVis);
					mEffects.push_back(TransientEffect{2, pr.id, burstX, pr.yVis + pr.zVis, 0.0f, 0.0f, 115.0f, imp.vfx_and_keep, {}, 0.0f, 0.28f});
				}
				else
				{
					// Terminal impact: if within PendingImpactMatchPx (24 px), burst cleanly at xVis (zero teleport!)
					const float splatX = std::abs(pr.xVis - hitX) <= PendingImpactMatchPx ? pr.xVis : hitX;
					mEffects.push_back(TransientEffect{4, pr.id, splatX, pr.yVis + pr.zVis, 0.0f, 0.0f, 18.0f, static_cast<uint16_t>(imp.vfx_and_keep & 0x7Fu), {}, 0.0f, 0.20f});
				}
			}
			if (!keepAlive)
				mProjectiles.erase(it);
		}
	}
}

void ReplicaWorld::ApplyLoot(const LootEventsSection& sec, bool isIFrame, uint32_t latestTick)
{
	auto makeLoot = [&](const LootItem& item) {
		ReplicaLoot l{};
		l.id = item.coin_id;
		l.kind = item.kind;
		l.motionType = item.motion_type;
		l.seedType = item.seed_type;
		l.startX = Q4ToFloat(item.start_x_q4);
		l.startY = Q4ToFloat(item.start_y_q4);
		l.endX = Q4ToFloat(item.end_x_q4);
		l.endY = Q4ToFloat(item.end_y_q4);
		l.spawnTick = item.spawn_tick;
		const float age = static_cast<float>(latestTick > l.spawnTick ? (latestTick - l.spawnTick) : 0u);
		const float t = std::clamp(age / 45.0f, 0.0f, 1.0f);
		l.xVis = std::lerp(l.startX, l.endX, t);
		l.yVis = std::lerp(l.startY, l.endY, t);
		return l;
	};

	if (isIFrame)
	{
		mLoot.clear();
		for (const auto& s : sec.snapshots)
			mLoot[s.coin_id] = makeLoot(s);
		return;
	}
	for (const auto& g : sec.gones)
		mLoot.erase(g.coin_id);
	for (const auto& s : sec.spawns)
		mLoot[s.coin_id] = makeLoot(s);
}

void ReplicaWorld::ApplyGridAndFx(const GridAndFxSection& sec, bool isIFrame, bool stateOnlySilent)
{
	if (sec.mower_mask)
		mMowerMask = *sec.mower_mask;
	if (isIFrame)
		mGridItems.clear();
	for (const auto& op : sec.grid_ops)
	{
		if (op.op == 0)
			mGridItems[op.grid_id] = ReplicaGridItem{op.grid_id, op.kind, op.row, op.col, op.hp, op.aux};
		else
			mGridItems.erase(op.grid_id);
	}
	if (stateOnlySilent)
	{
		mStats.historyAudioSkipped += static_cast<uint32_t>(sec.sounds.size());
		return;
	}
	for (const auto& fx : sec.fx_events)
	{
		if (mEffects.size() >= 256) break;
		TransientEffect te{};
		te.kind = fx.fx_kind;
		te.sourceId = fx.source_id;
		te.x = Q4ToFloat(fx.x_q4);
		te.y = Q4ToFloat(fx.y_q4);
		te.param = fx.param;
		te.targets = fx.targets;
		if (fx.fx_kind == 1 && !fx.targets.empty())
		{
			te.x2 = Q4ToFloat(static_cast<int16_t>(fx.param));
			te.y2 = Q4ToFloat(static_cast<int16_t>(fx.targets[0]));
			te.durationSec = 0.22f;
		}
		else if (fx.fx_kind == 2)
		{
			te.radius = static_cast<float>(fx.param);
			te.durationSec = 0.28f;
		}
		else
		{
			te.durationSec = 0.35f;
		}
		mEffects.push_back(std::move(te));
	}
	for (const uint8_t sid : sec.sounds)
	{
		if (mAudioQueue.size() >= 8) break;
		if (mLastFrameReceivedMs < mNextCueMs[sid]) continue;
		mNextCueMs[sid] = mLastFrameReceivedMs + 45;
		mAudioQueue.push_back(ReplicaAudioCue{mNextAudioEventId++, sid});
	}
}

void ReplicaWorld::StepSimulation(float dtSec, uint64_t nowMs)
{
	if (!mHasAnchor || dtSec <= 0.0f)
		return;
	const float dt = std::min(dtSec, 0.1f);
	mClock.Advance(dt, nowMs);
	const float simTicks = dt * kTicksPerSec * mClock.CurrentRate();
	const float coastMs = mClock.CoastMs();
	const double renderTick = mClock.RenderTick();
	mPoolCounter += static_cast<uint32_t>(std::max(1.0f, dt * 100.0f));

	// 1) Plants: continuous idle animation even when clock coasts at rate = 0
	for (auto& [_, p] : mPlants)
	{
		if (p.actionTag == 192 || p.actionTag == 193)
            p.localAnimPhase = std::min(0.999999f, p.localAnimPhase + dt * 2.0f);
        else
            p.localAnimPhase = std::fmod(p.localAnimPhase + dt * 0.75f, 1.0f);
	}

	// 2) Zombies: 5-regime residual decoupling & coasting plant soft-collision wall
	for (auto& [_, z] : mZombies)
	{
		z.prevXVis = z.xVis;
		z.clampedByPlantWall = false;
		z.spawnFadeTicks = std::min(35.0f, z.spawnFadeTicks + dt * kTicksPerSec);

		const bool hardCC = IsZombieHardCC(z);
		const bool walking = z.RegularWalk();

		if (hardCC)
		{
			// Regime 2: Hard CC (frozen/buttered/shocked) -> vx = 0 & freeze residual e_x (no sliding!)
			z.xVis = z.xAuth + z.errX;
			z.yVis = z.yAuth + z.errY;
			continue;
		}

		z.localAnimPhase = std::fmod(z.localAnimPhase + dt * 0.85f, 1.0f);

		// Advance authoritative dead-reckoning coordinate
		float nextAuthX = z.xAuth + z.vx * simTicks;

		// Regime 4: Coasting soft-collision wall against front edge of closest edible plant in same row
		if (coastMs > 0.0f && walking && z.vx < 0.0f && !IsZombiePlantWallExempt(z))
		{
			const float wallX = FindEdiblePlantFrontX(z.row, z.xAuth);
			if (wallX > -500.0f && nextAuthX <= wallX + 0.01f)
			{
				nextAuthX = wallX;
				z.clampedByPlantWall = true;
			}
		}
		z.xAuth = nextAuthX;

		// Decay residual errX / errY
		if (z.lastPosMode == 1)
		{
			// Regime 3: Mechanical Knockback -> fast ease-out exp(-22 * dt), monotonic clamp lifted
			const float k = std::exp(-22.0f * dt);
			z.errX *= k;
			z.errY *= k;
			z.xVis = z.xAuth + z.errX;
			z.yVis = z.yAuth + z.errY;
			if (std::abs(z.errX) < 0.25f)
			{
				z.errX = 0.0f;
				z.lastPosMode = 0;
			}
		}
		else
		{
			// Regime 1: Normal Walk -> exp(-12 * dt) + strict monotonic non-retreat clamp
			const float k = std::exp(-12.0f * dt);
			z.errX *= k;
			z.errY *= k;
			float candX = z.xAuth + z.errX;
			if (walking && z.vx < 0.0f && candX > z.prevXVis)
			{
				// Prevent moonwalking backwards when coast overshot; hold visually & absorb back into errX
				candX = z.prevXVis;
				z.errX = candX - z.xAuth;
			}
			else if (walking && z.vx > 0.0f && candX < z.prevXVis)
			{
				candX = z.prevXVis;
				z.errX = candX - z.xAuth;
			}
			if (std::abs(z.errX) < 0.25f) z.settling = false;
			if (z.lastPosMode == 2) z.lastPosMode = 0;
			z.xVis = candX;
			z.yVis = z.yAuth + z.errY;
		}
	}

	// 3) Projectiles: absolute-time parametric solver + non-piercing PendingImpactHold
	const bool hasRoof = SceneBackground() == BACKGROUND_5_ROOF || SceneBackground() == BACKGROUND_6_BOSS;
	for (auto& [_, pr] : mProjectiles)
	{
		const double anchorDelta = static_cast<double>(renderTick) - static_cast<double>(pr.refTick);
        const bool reversibleMotion =
            pr.motionType == static_cast<uint8_t>(MOTION_LOBBED) ||
            pr.motionType == static_cast<uint8_t>(MOTION_THREEPEATER);
        const float dtTicks = static_cast<float>(
            std::max(reversibleMotion ? -8.0 : 0.0, anchorDelta));
		const auto motion = static_cast<ProjectileMotion>(pr.motionType);

		float solvedX = pr.spawnX + pr.vx * dtTicks;
		float solvedY = pr.spawnY + pr.vy * dtTicks;
		float solvedZ = pr.spawnZ;

		if (motion == MOTION_LOBBED)
		{
			solvedZ = pr.spawnZ + pr.vz * dtTicks + 0.5f * 0.115f * dtTicks * (dtTicks + 1.0f);
			if (hasRoof)
            {
                const float slope = (std::max(0.0f, 440.0f - solvedX) - std::max(0.0f, 440.0f - pr.spawnX)) * 0.20f;
                solvedY += slope;
                solvedZ -= slope;
            }
		}
		else if (motion == MOTION_THREEPEATER)
        {
            solvedY = pr.spawnY + pr.vy * (1.0f - std::pow(0.97f, dtTicks)) / 0.03f;
        }
        else if (motion == MOTION_HOMING && pr.targetZombieId != 0)
		{
			if (auto zIt = mZombies.find(pr.targetZombieId); zIt != mZombies.end())
			{
				const float tx = zIt->second.xVis + 20.0f;
				const float ty = zIt->second.yVis + 35.0f;
				const float dx = tx - pr.xVis;
				const float dy = ty - pr.yVis;
				const float dist = std::hypot(dx, dy);
				const float speed = std::max(2.5f, std::hypot(pr.vx, pr.vy)) * simTicks;
				if (dist > 1.0f)
				{
					solvedX = pr.xVis + (dx / dist) * std::min(speed, dist);
					solvedY = pr.yVis + (dy / dist) * std::min(speed, dist);
				}
			}
		}

		// Non-piercing PendingImpactHold (max 120 ms) to prevent visual chest-clipping before ProjImpact arrives
		if (pr.AllowsHold() && motion == MOTION_STRAIGHT && pr.vx > 0.0f)
		{
			if (pr.pendingImpactHold)
			{
				pr.holdElapsedMs += dt * 1000.0f;
				const auto target = mZombies.find(pr.holdTargetId);
				const bool targetAlive = target != mZombies.end() && target->second.row == pr.row &&
					!(target->second.stateFlags & ZombieCharmed);
				if (!targetAlive || pr.holdElapsedMs >= PendingImpactMaxHoldMs)
				{
					pr.pendingImpactHold = false;
					if (targetAlive) pr.releasedTargets.push_back(pr.holdTargetId);
					pr.releaseErrX = pr.holdX - solvedX;
				}
				else
				{
					pr.xVis = pr.holdX;
					pr.yVis = solvedY;
					pr.zVis = solvedZ;
					continue;
				}
			}
			else
			{
				float bestEdge = std::numeric_limits<float>::max();
				uint16_t bestZid = 0;
				for (const auto& [zid, z] : mZombies)
				{
					if (z.row != pr.row || (z.stateFlags & ZombieCharmed) ||
						std::ranges::find(pr.releasedTargets, zid) != pr.releasedTargets.end()) continue;
					const float edgeX = z.xVis + 18.0f;
					if (edgeX >= pr.xVis - 8.0f && solvedX >= edgeX && edgeX < bestEdge)
					{
						bestEdge = edgeX;
						bestZid = zid;
					}
				}
				if (bestZid != 0)
				{
					pr.pendingImpactHold = true;
					pr.holdElapsedMs = 0.0f;
					pr.holdX = bestEdge;
					pr.holdTargetId = bestZid;
					pr.xVis = bestEdge;
					pr.yVis = solvedY;
					pr.zVis = solvedZ;
					continue;
				}
			}
		}

		if (std::abs(pr.releaseErrX) > 0.1f)
		{
			pr.releaseErrX *= std::exp(-25.0f * dt);
			solvedX += pr.releaseErrX;
		}
		else
		{
			pr.releaseErrX = 0.0f;
		}
		pr.xVis = solvedX;
		pr.yVis = solvedY;
		pr.zVis = solvedZ;
	}

	// 4) Loot smooth parabolic settle
	for (auto& [_, l] : mLoot)
	{
		const float age = static_cast<float>(std::max(0.0, renderTick - static_cast<double>(l.spawnTick)));
		const float t = std::clamp(age / 45.0f, 0.0f, 1.0f);
		l.xVis = std::lerp(l.startX, l.endX, t);
		l.yVis = std::lerp(l.startY, l.endY, t);
	}

	// 5) Age & prune transient effects
	for (auto& ef : mEffects) ef.ageSec += dt;
	std::erase_if(mEffects, [](const TransientEffect& ef) { return ef.ageSec >= ef.durationSec; });
}

void ReplicaWorld::DrainAudioCues(std::vector<ReplicaAudioCue>& outCues)
{
	outCues.insert(outCues.end(), mAudioQueue.begin(), mAudioQueue.end());
	mAudioQueue.clear();
}

void ReplicaWorld::BuildPlantStatusEntries(std::vector<PlantStatusView::PlantEntry>& outEntries) const
{
	outEntries.clear();
	const bool pool = SceneBackground() == BACKGROUND_3_POOL || SceneBackground() == BACKGROUND_4_FOG;
	const bool roof = SceneBackground() == BACKGROUND_5_ROOF || SceneBackground() == BACKGROUND_6_BOSS;
	outEntries.reserve(mPlants.size());
	for (const auto& [_, p] : mPlants)
	{
		if (!ValidReplicaPlant(p.seedType, p.imitaterType, p.col, p.row)) continue;
		PlantStatusView::PlantEntry e{};
		e.id = p.id;
		e.seed = static_cast<SeedType>(p.seedType);
		e.column = p.col;
		e.row = p.row;
		e.layer = p.layer == 0 ? PlantStatusView::Layer::Support
			: (p.layer == 2 ? PlantStatusView::Layer::Pumpkin : PlantStatusView::Layer::Main);
		e.x = static_cast<int16_t>(LAWN_XMIN + p.col * LAWN_TILE_WIDTH);
		e.y = static_cast<int16_t>(LawnEnvironment::GridDrawY(p.col, p.row, pool, roof));
		e.health = p.hp;
		e.maxHealth = p.maxHp;
		if (p.armor > 0)
			e.effects.push_back({PlantStatusView::Kind::Armor, p.armor, p.maxArmor, 0});
		const uint8_t star = p.starAndFlags & 0x07u;
		if (star > 0)
			e.effects.push_back({PlantStatusView::Kind::Star, star, 0, 0});
		outEntries.push_back(std::move(e));
	}
	std::ranges::sort(outEntries, [](const auto& a, const auto& b) {
		return std::tie(a.row, a.column, a.layer, a.id) < std::tie(b.row, b.column, b.layer, b.id);
	});
}

void ReplicaWorld::BuildCoopHotspots(std::vector<RelayCoopFrame::HotspotEntry>& outHotspots) const
{
	outHotspots = mCoopExt.hotspots;
}

bool ReplicaDrawSet::IsPlaceholder(const CustomSpriteEntry& sprite)
{
	return sprite.asset_hash >= NUM_REANIMS;
}

ReplicaDrawSet ReplicaWorld::BuildDrawSet() const
{
	ReplicaDrawSet set;
	for (const auto& [_, item] : mGridItems)
		if (item.row < set.grid.size() && item.col < MAX_GRID_SIZE_X)
			set.grid[item.row].push_back(&item);
	for (const auto& [_, z] : mZombies)
	{
		const auto row = z.kind == ZOMBIE_BOSS ? uint8_t{0} : z.row;
		if (row < set.zombies.size()) set.zombies[row].push_back(&z);
	}
	for (const auto& sprite : mCustomSprites.entries)
	{
		if ((sprite.flags & SpriteBossPose) && sprite.asset_hash == REANIM_BOSS)
			set.bossPose = &sprite;
		else
			(sprite.flags & SpriteGround ? set.ground : set.foreground).push_back(&sprite);
	}
	return set;
}

namespace
{
void DrawGrid(Sexy::Graphics& g, const ReplicaGridItem& item, bool pool, bool roof, bool night, uint32_t tick)
{
	const int x = LAWN_XMIN + item.col * LAWN_TILE_WIDTH;
	const int y = LawnEnvironment::GridDrawY(item.col, item.row, pool, roof);
	const int cel = (item.col + item.row * 3) % 5;
	switch (item.kind)
	{
	case GRIDITEM_GRAVESTONE:
		if (IMAGE_TOMBSTONES) g.DrawImageCel(IMAGE_TOMBSTONES, x, y, cel);
		if (IMAGE_TOMBSTONE_MOUNDS) g.DrawImageCel(IMAGE_TOMBSTONE_MOUNDS, x, y, cel);
		break;
	case GRIDITEM_CRATER:
	{
		const bool fading = item.hp < 9000;
		const bool water = pool && (item.row == 2 || item.row == 3);
		auto* image = water ? (night ? IMAGE_CRATER_WATER_NIGHT : IMAGE_CRATER_WATER_DAY) :
			roof ? (item.col < 5 ? IMAGE_CRATER_ROOF_LEFT : IMAGE_CRATER_ROOF_CENTER) :
			(fading ? IMAGE_CRATER_FADING : IMAGE_CRATER);
		if (image) g.DrawImageCel(image, x - 8 + (roof ? (item.col < 5 ? 16 : 18) : 0),
			y + 40 - (roof ? (item.col < 5 ? 16 : 9) : 0), water || roof ? fading : night);
		break;
	}
	case GRIDITEM_LADDER:
		if (IMAGE_REANIM_ZOMBIE_LADDER_5) PvzpDrawImageScaledF(&g, IMAGE_REANIM_ZOMBIE_LADDER_5, x + 25.0f, y - 4.0f, 0.8f, 0.8f);
		break;
	case GRIDITEM_BRAIN:
	case GRIDITEM_IZOMBIE_BRAIN:
		if (IMAGE_BRAIN) g.DrawImage(IMAGE_BRAIN, x, y + 24);
		break;
	case GRIDITEM_SCARY_POT:
	case GRIDITEM_VASE_DROP:
		if (IMAGE_SCARY_POT) g.DrawImageCel(IMAGE_SCARY_POT, x, y, 0, 0);
		break;
	case GRIDITEM_PORTAL_CIRCLE:
	case GRIDITEM_PORTAL_SQUARE:
	{
		const bool square = item.kind == GRIDITEM_PORTAL_SQUARE;
		if (auto* anim = SharedReanimCache().Get(square ? REANIM_PORTAL_SQUARE : REANIM_PORTAL_CIRCLE))
		{
			anim->SetPosition(item.col * 80.0f - (square ? 10.0f : 6.0f), y - (square ? 40.0f : 65.0f));
			anim->mAnimTime = (tick % 100) / 100.0f;
			anim->DrawAllRenderGroups(&g);
		}
		break;
	}
	default:
		g.SetColor(Sexy::Color(161, 124, 89, 200));
		g.FillRect(x + 22, y + 40, 36, 22);
	}
}

float SpritePhase(const CustomSpriteEntry& sprite, const Reanimation& anim)
{
	const float count = sprite.flags & SpriteAbsoluteFrame ? static_cast<float>(std::max(1, anim.mFrameCount - 1)) : 1000.0f;
	return std::min(1.0f, sprite.frame_idx / count);
}

void DrawSprite(Sexy::Graphics& g, const CustomSpriteEntry& sprite)
{
	const float x = Q4ToFloat(sprite.x_q4), y = Q4ToFloat(sprite.y_q4);
	auto* anim = ReplicaDrawSet::IsPlaceholder(sprite) ? nullptr :
		SharedReanimCache().Get(static_cast<ReanimationType>(sprite.asset_hash));
	if (!anim)
	{
		g.SetColor(Sexy::Color(255, 202, 99, 210));
		g.FillRect(static_cast<int>(x) - 4, static_cast<int>(y) - 4, 9, 9);
		return;
	}
	Sexy::Graphics draw(g);
	Sexy::GLInterface::ScopedOpacity opacity(sprite.alpha / 255.0f);
	draw.SetScale(std::clamp(Q8ToFloat(sprite.scale_x_q8), -4.0f, 4.0f),
		std::clamp(Q8ToFloat(sprite.scale_y_q8), -4.0f, 4.0f), x, y);
	anim->SetPosition(x, y);
	anim->mAnimTime = SpritePhase(sprite, *anim);
	anim->mColorOverride = Sexy::Color::White;
	if (sprite.asset_hash == REANIM_BOSS_FIREBALL || sprite.asset_hash == REANIM_BOSS_ICEBALL)
	{
		if (sprite.asset_hash == REANIM_BOSS_FIREBALL)
		{
			anim->AssignRenderGroupToTrack("additive", Zombie::BossFireballAdditiveGroup);
			anim->AssignRenderGroupToTrack("superglow", Zombie::BossFireballAdditiveGroup);
		}
		else anim->AssignRenderGroupToTrack("ice_highlight", Zombie::BossFireballAdditiveGroup);
		anim->DrawRenderGroup(&draw, RENDER_GROUP_NORMAL);
		draw.SetDrawMode(Sexy::Graphics::DRAWMODE_ADDITIVE);
		anim->DrawRenderGroup(&draw, Zombie::BossFireballAdditiveGroup);
	}
	else anim->DrawAllRenderGroups(&draw);
}
} // namespace

void ReplicaWorld::Draw(LawnApp& app, Sexy::Graphics* graphics, bool showHealth, bool showElements, Board* hostBoard)
{
	if (!mHasAnchor || !graphics)
		return;

	Sexy::Graphics lawn(*graphics);
	lawn.ClipRect(0, 0, BOARD_WIDTH, BOARD_HEIGHT);
	Sexy::Graphics hud(lawn);
	auto* display = app.mGLInterface.get();
	const bool panoramic = display && display->HasPanoramicViewport() &&
		graphics->mDestImage == display->GetScreenImage();
	std::optional<Sexy::GLInterface::ScopedScreenClip> worldClip;
	if (panoramic)
	{
		worldClip.emplace(*display, nullptr);
		lawn.mClipRect = display->GetLogicalViewport();
		lawn.mAllowWideScreenEffects = true;
	}
	lawn.SetLinearBlend(true);
	hud.SetLinearBlend(true);

	const BackgroundType scene = SceneBackground();
	const bool pool = scene == BACKGROUND_3_POOL || scene == BACKGROUND_4_FOG;
	const bool roof = scene == BACKGROUND_5_ROOF || scene == BACKGROUND_6_BOSS;
	const bool bushlessWide = panoramic && (HasBushlessWidescreenEdge(scene) || !app.mClientSettings.mEnableWidescreenBush);

	// Layer 1: Background, Pool, Ice Lanes
	if (auto* bg = RelaySpectatorView::LoadSceneBackground(scene))
		lawn.DrawImage(bg, -BOARD_OFFSET, 0);
	if (pool && app.mPoolEffect)
		app.mPoolEffect->PoolEffectDraw(&lawn, scene == BACKGROUND_4_FOG, mPoolCounter, false);

	// 2D Lightmap setup (local 0-byte derivation from replica state)
	auto& remoteLighting = BattleLightingFrame::RemoteInstance();
	remoteLighting.Reset();
	const uint8_t weatherKind = mEnvHud.terrain ? mEnvHud.terrain->weather_kind : 0;
	const bool lightning = (weatherKind & WeatherLightning) != 0;
	const bool fog = (weatherKind & WeatherFog) != 0;
	const bool snow = (weatherKind & WeatherSnow) != 0;
	const int darkAlpha = lightning ? mEnvHud.terrain->dark_alpha : 0;
	const bool fullyDark = darkAlpha == LawnEnvironment::LightningDarkAlpha;
	const bool night = scene == BACKGROUND_2_NIGHT || scene == BACKGROUND_4_FOG;
	LawnEnvironment::Snow snowfall{};
	snowfall.phase = mLastBoardTick % 36000;
	snowfall.fade = 30;
	if (snow) LawnEnvironment::DrawSnowGround(&lawn, night, pool, snowfall);
	std::vector<LawnEnvironment::LightSource> lights;
	const bool isFinished = app.IsRelayRoomMatch() && app.mRelay->GetRoom().finish != RelayClient::FinishKind::None;
	const bool lightingActive = app.mClientSettings.IsLightingEnabled() && !fullyDark && !isFinished;
	const bool reduceEffects = app.mClientSettings.mReduceHighWaveEffects;
	const bool fullRequested = app.mClientSettings.mLightingMode == ClientSettings::LightingMode::Full;
	const bool useFullLightmap = lightingActive &&
		BattleLightingFrame::ShouldUseLightmap(fullRequested, reduceEffects, scene, lightning, fullyDark, false, 1.0f);
	const float sceneGlowScale = lightingActive
		? BattleLightingFrame::SceneGlowScale(scene, lightning, fullyDark, false, 1.0f)
		: 0.0f;
	const uint8_t minLightPriority = BattleLightingFrame::MinPriorityForEffects(reduceEffects);
	if (lightingActive && !useFullLightmap)
		remoteLighting.DrawEnvironmentTint(&lawn, scene, lightning, fullyDark, false, 1.0f);
	if (sceneGlowScale > 0.0f)
		remoteLighting.SetVisibleBoundsFromGraphics(&lawn);

	// Layer 2: World Entities (Row-ordered Painter's Algorithm, reusing GLInterface GPU Atlas + Reanimator Bucket Directory)
	if (app.mRelay && app.mRelay->GetRoom().hasStage && app.mRelay->GetRoom().stage.boss.active)
		Board::DrawRelayZombossWarnings(&lawn, app.mRelay->GetRoom().stage.boss, mLastBoardTick);
	{
		auto drawSet = BuildDrawSet();
		for (auto* sprite : drawSet.ground) DrawSprite(lawn, *sprite);
		const int maxRows = (pool && !roof) ? 6 : 5;

		// 2a. Grid items & Lawn Mowers
		for (int row = 0; row < maxRows; ++row)
		{
			if ((mMowerMask & (1u << row)) != 0 && app.mReanimatorCache)
			{
				const float my = static_cast<float>(LawnEnvironment::GridDrawY(0, row, pool, roof) + 25);
				app.mReanimatorCache->DrawCachedMower(&lawn, -20.0f, my, roof ? LAWNMOWER_ROOF : (pool ? LAWNMOWER_POOL : LAWNMOWER_LAWN));
			}
		}

		// 2b. Sort plants and zombies by row for clean Painter's order
		std::array<std::vector<const ReplicaPlant*>, 6> rowPlants;
		auto& rowZombies = drawSet.zombies;
		for (const auto& [_, p] : mPlants)
			if (ValidReplicaPlant(p.seedType, p.imitaterType, p.col, p.row)) rowPlants[p.row].push_back(&p);

		for (int row = 0; row < maxRows; ++row)
		{
			for (auto* item : drawSet.grid[row])
				if (item->kind != GRIDITEM_LADDER) DrawGrid(lawn, *item, pool, roof, night, mLastBoardTick);
			auto& ps = rowPlants[row];
			std::sort(ps.begin(), ps.end(), [](const ReplicaPlant* a, const ReplicaPlant* b) {
				if (a->col != b->col) return a->col < b->col;
				return a->layer < b->layer;
			});
			for (const ReplicaPlant* p : ps)
			{
				const float px = p->hasRollPos ? p->rollX : static_cast<float>(LAWN_XMIN + p->col * LAWN_TILE_WIDTH);
				const float py = p->hasRollPos ? p->rollY : static_cast<float>(LawnEnvironment::GridDrawY(p->col, p->row, pool, roof));
				if (!DrawReplicaAnimatedPlant(&lawn, static_cast<SeedType>(p->seedType),
                    px, py, p->actionTag, p->localAnimPhase))
                    Plant::DrawSeedType(&lawn, static_cast<SeedType>(p->seedType),
					p->imitaterType < NUM_SEEDS_IN_CHOOSER ? static_cast<SeedType>(p->imitaterType) : SEED_NONE,
					VARIATION_NORMAL, px, py);
				if (darkAlpha)
				{
					int radius = 0;
					switch (p->seedType)
					{
					case SEED_PLANTERN: radius = 320; break;
					case SEED_TORCHWOOD: radius = 240; break;
					case SEED_TWINSUNFLOWER: radius = 160; break;
					case SEED_PRIMAL_SUNFLOWER:
					case SEED_SUNFLOWER: radius = 120; break;
					case SEED_SUNSHROOM: radius = p->actionTag == STATE_SUNSHROOM_BIG ? 120 : 80; break;
					}
					if (radius) lights.push_back({static_cast<int>(px) + 40, static_cast<int>(py) + 45, radius});
				}
				if (sceneGlowScale > 0.0f)
				{
					const auto st = static_cast<SeedType>(p->seedType);
					if (st == SEED_TORCHWOOD && minLightPriority <= 2)
						remoteLighting.Submit({px + 40.0f, py + 24.0f, 150.0f, 255, 162, 62, 0.85f * sceneGlowScale, 2, BattleLightCategory::Torchwood});
					else if (st == SEED_PLANTERN && minLightPriority <= 2)
						remoteLighting.Submit({px + 40.0f, py + 32.0f, 220.0f, 255, 240, 150, 0.90f * sceneGlowScale, 2, BattleLightCategory::Plantern});
					else if (st == SEED_LIGHTNING_REED && minLightPriority <= 1)
						remoteLighting.Submit({px + 40.0f, py + 30.0f, 110.0f, 128, 198, 255, 0.55f * sceneGlowScale, 1, BattleLightCategory::LightningReed});
				}
			}

			for (auto* item : drawSet.grid[row])
				if (item->kind == GRIDITEM_LADDER) DrawGrid(lawn, *item, pool, roof, night, mLastBoardTick);
			auto& zs = rowZombies[row];
			std::sort(zs.begin(), zs.end(), [](const ReplicaZombie* a, const ReplicaZombie* b) {
				return a->xVis < b->xVis;
			});
			for (const ReplicaZombie* z : zs)
			{
				const float op = ComputeRightEdgeOpacity(z->xVis, z->spawnFadeTicks, bushlessWide);
				if (op <= 0.0f) continue;
				Sexy::GLInterface::ScopedOpacity fade(op);
				auto* reanim = SharedReanimCache().Get(z->BodyType());
				if (reanim)
				{
					reanim->SetPosition(z->xVis, z->yVis - z->altitude);
					if (z->kind == ZOMBIE_BOSS && drawSet.bossPose)
					{
					    reanim->mFrameStart = 0;
					    reanim->mFrameCount = reanim->mDefinition->mTracks.tracks[0].mTransforms.count;
					    reanim->mAnimTime = SpritePhase(*drawSet.bossPose, *reanim);
					}
					else
					{
					    const char* track = nullptr;
					    if (z->stateFlags & ZombieEating)
					    {
					        if (z->kind == ZOMBIE_NEWSPAPER && (z->stateFlags & ZombieEnraged) &&
					            reanim->TrackExists("anim_eat_nopaper"))
					            track = "anim_eat_nopaper";
					        else if (reanim->TrackExists("anim_eat"))
					            track = "anim_eat";
					    }
					    if (!track && (z->stateFlags & ZombieInPool) && reanim->TrackExists("anim_swim"))
					        track = "anim_swim";
					    if (!track && reanim->TrackExists("anim_walk"))
					        track = "anim_walk";
					    if (!track && reanim->TrackExists("anim_walk2"))
					        track = "anim_walk2";
					    if (!track && reanim->TrackExists("anim_idle"))
					        track = "anim_idle";
					    if (track)
					        reanim->SetFramesForLayer(track);
					    else
					    {
					        reanim->mFrameStart = 0;
					        reanim->mFrameCount = 1;
					    }
					    reanim->mAnimTime = z->localAnimPhase;
					}
					reanim->mColorOverride = Sexy::Color::White;
					if (z->stateFlags & ZombieCharmed)
						reanim->mColorOverride = Sexy::Color(128, 64, 192);
					else if (z->ColdTint())
						reanim->mColorOverride = Sexy::Color(75, 75, 255);
					else if (z->stateFlags & ZombieShocked)
						reanim->mColorOverride = Sexy::Color(210, 250, 255);
					if (reanim->mDefinition && reanim->mTrackInstances)
					{
						const bool placeholder = z->kind == ZOMBIE_EXPLORER && reanim->mReanimationType == REANIM_ZOMBIE;
						const int tc = std::min<int>(reanim->mDefinition->mTracks.count, 192);
						for (int ti = 0; ti < tc; ++ti)
						{
							if (placeholder)
							{
								reanim->mTrackInstances[ti].mRenderGroup = RENDER_GROUP_NORMAL;
								continue;
							}
							auto git = z->nonZeroTracks.find(static_cast<uint8_t>(ti));
							const bool hidden = static_cast<size_t>(ti / 8) < z->trackBitmap.size() && !(z->trackBitmap[ti / 8] & (1u << (ti % 8)));
							const int group = git != z->nonZeroTracks.end() ? git->second : RENDER_GROUP_NORMAL;
							reanim->mTrackInstances[ti].mRenderGroup = hidden ? RENDER_GROUP_HIDDEN :
								std::clamp(group, static_cast<int>(RENDER_GROUP_HIDDEN), static_cast<int>(RENDER_GROUP_MAX));
						}
					}
					reanim->DrawAllRenderGroups(&lawn);
				}
				if (sceneGlowScale > 0.0f && z->TorchLit(reanim) && minLightPriority <= 2)
				{
					remoteLighting.Submit({
						z->xVis + 22.0f, z->yVis + 26.0f, 135.0f, 255, 148, 52,
						0.80f * sceneGlowScale * op, 2, BattleLightCategory::ExplorerTorch
					});
				}
			}
		}

		// 2c. Projectiles
		for (const auto& [_, pr] : mProjectiles)
		{
			const float op = pr.xVis > 880.0f ? std::clamp((940.0f - pr.xVis) / 60.0f, 0.0f, 1.0f) : 1.0f;
			if (op <= 0.0f) continue;
			Sexy::GLInterface::ScopedOpacity fade(op);
			int celCol = 0;
			if (auto* img = ProjectileSprite(pr.kind, pr.visualFlags, celCol))
			{
				Sexy::Graphics pg(lawn);
				const bool isFire = (pr.visualFlags & ProjFire) != 0 || pr.kind == static_cast<uint8_t>(PROJECTILE_FIREBALL);
				const bool isBlueFire = (pr.visualFlags & ProjBlueFire) != 0;
				const bool isBig = (pr.visualFlags & ProjBig) != 0;
				if (isFire)
				{
					pg.SetColorizeImages(true);
					pg.SetColor(isBlueFire ? Sexy::Color(92, 188, 255) : Sexy::Color(255, 152, 52));
				}
				const float scale = isBig ? 1.45f : 1.0f;
				if (scale != 1.0f)
					pg.SetScale(scale, scale, pr.xVis, pr.yVis + pr.zVis);
				pg.DrawImageF(img, pr.xVis, pr.yVis + pr.zVis);
				if (sceneGlowScale > 0.0f && isFire && minLightPriority <= 1)
				{
					remoteLighting.Submit({
						pr.xVis + 14.0f, pr.yVis + pr.zVis + 14.0f, 76.0f,
						static_cast<uint8_t>(isBlueFire ? 86 : 255),
						static_cast<uint8_t>(isBlueFire ? 185 : 140),
						static_cast<uint8_t>(isBlueFire ? 255 : 46),
						0.55f * sceneGlowScale * op, 1, BattleLightCategory::FirePea
					});
				}
			}
		}

		for (auto* sprite : drawSet.foreground)
		{
			DrawSprite(lawn, *sprite);
			const bool fire = sprite->asset_hash == REANIM_BOSS_FIREBALL;
			if (sceneGlowScale > 0 && (fire || sprite->asset_hash == REANIM_BOSS_ICEBALL))
				remoteLighting.Submit({Q4ToFloat(sprite->x_q4) + 80, Q4ToFloat(sprite->y_q4) + 80, 180.0f,
					static_cast<uint8_t>(fire ? 255 : 100), static_cast<uint8_t>(fire ? 132 : 205),
					static_cast<uint8_t>(fire ? 56 : 255), sceneGlowScale, 3,
					fire ? BattleLightCategory::BossFireball : BattleLightCategory::BossIceball});
		}

		// 2d. Transient Effects (Lightning Reed arcs, PeaShockwaves, BurnAsh, ElectricChar, Splats)
		for (const auto& ef : mEffects)
		{
			const float progress = std::clamp(ef.ageSec / std::max(0.01f, ef.durationSec), 0.0f, 1.0f);
			const int alpha = static_cast<int>(std::lround((1.0f - progress) * 255.0f));
			if (ef.kind == 1)
			{
				// Lightning Reed chain arc
				lawn.SetColor(Sexy::Color(150, 224, 255, alpha));
				lawn.DrawLine(static_cast<int>(ef.x), static_cast<int>(ef.y), static_cast<int>(ef.x2), static_cast<int>(ef.y2));
				if (sceneGlowScale > 0.0f && minLightPriority <= 1)
					remoteLighting.Submit({(ef.x + ef.x2) * 0.5f, (ef.y + ef.y2) * 0.5f, 95.0f, 140, 215, 255, 0.65f * (1.0f - progress) * sceneGlowScale, 1, BattleLightCategory::LightningArc});
			}
			else if (ef.kind == 2)
			{
				PeaShockwave::Draw(&lawn, static_cast<int>(ef.x), static_cast<int>(ef.y),
					static_cast<int>(ef.radius * (0.35f + 0.65f * progress)), Sexy::Color(175, 245, 175, alpha));
			}
			else if (ef.kind == 5 || ef.kind == 6)
			{
				// BurnAsh (0.40s) / ElectricChar (0.35s) silhouette fade
				lawn.SetColor(ef.kind == 6 ? Sexy::Color(115, 196, 255, alpha) : Sexy::Color(42, 36, 34, alpha));
				lawn.FillRect(static_cast<int>(ef.x + 12.0f), static_cast<int>(ef.y + 16.0f), 44, 58);
			}
			else
			{
				lawn.SetColor(Sexy::Color(220, 248, 170, alpha));
				lawn.FillRect(static_cast<int>(ef.x - 6.0f), static_cast<int>(ef.y - 6.0f), 12, 12);
			}
		}
	}

	// Layer 3: 2D Lightmap Multiply Composite & Additive Glows (STRICTLY before HUD meters, loot cards & fog!)
	if (!fullyDark && sceneGlowScale > 0.0f)
	{
		remoteLighting.Finalize(BattleLightingFrame::MaxLightsForPlatform(useFullLightmap, reduceEffects));
		if (useFullLightmap)
			remoteLighting.CompositeLightmapAndGlows(&lawn, scene, lightning, fullyDark, false, 1.0f);
		else
			remoteLighting.DrawAdditiveGlows(&lawn, 1.0f);
	}

	// Atmospheric overlays finish before any attached meters, even during a blackout.
	if (panoramic && app.mClientSettings.mEnableWidescreenBush)
	{
		auto& bush = SharedReanimCache().bush;
		bush.Configure({scene, GAMEMODE_ADVENTURE, false, snow});
		bush.UpdateVisibility(0.016f, false);
		bush.Draw(app, &lawn, static_cast<float>(lawn.mClipRect.mX + lawn.mClipRect.mWidth) - lawn.mTransX);
	}
	if (fog && (scene == BACKGROUND_4_FOG || RelaySpectatorView::LoadSceneBackground(BACKGROUND_4_FOG)))
	{
		const auto& t = *mEnvHud.terrain;
		LawnEnvironment::FogGrid grid{};
		LawnEnvironment::FogLooks looks{};
		for (int col = 0; col < MAX_GRID_SIZE_X; ++col)
			for (int row = 0; row <= MAX_GRID_SIZE_Y; ++row)
			{
				grid[col][row] = t.fog_alpha[col * 7 + row];
				if (row < MAX_GRID_SIZE_Y) looks[col][row] = (col * 11 + row * 7) % 20;
			}
		Sexy::Graphics fogLayer(lawn);
		LawnEnvironment::DrawFog(&fogLayer, {std::clamp<int>(t.fog_left, LawnEnvironment::FogLeftMin, LawnEnvironment::FogLeftMax),
			std::clamp(Q4ToFloat(t.fog_offset_q4), 0.0f, static_cast<float>(LawnEnvironment::MaxFogOffset)),
			static_cast<int>(mLastBoardTick % LawnEnvironment::FogPeriod)}, grid, looks, app.Is3DAccelerated());
	}
	if (snow) LawnEnvironment::DrawSnowfall(&lawn, snowfall);
	if (lightning) LawnEnvironment::DrawLightning(&lawn, darkAlpha, lights);

	// Layer 4: Full-brightness Deferred HUD (Loot, Health/Armor/Element Bars, Boss UI)
	for (const auto& [_, l] : mLoot)
	{
		const auto ct = static_cast<CoinType>(l.kind);
		if (ct == COIN_SUN || ct == COIN_SMALLSUN || ct == COIN_LARGESUN)
		{
			lawn.SetColor(Sexy::Color(255, 224, 64, 240));
			lawn.FillRect(static_cast<int>(l.xVis - 14.0f), static_cast<int>(l.yVis - 14.0f), 28, 28);
		}
		else if (ct == COIN_USABLE_SEED_PACKET && IsChooserSeed(l.seedType))
		{
			SeedPacketDrawSeed(&hud, l.xVis - 24.0f, l.yVis - 34.0f, static_cast<SeedType>(l.seedType), SEED_NONE, 0.0f, 0.0f, 1.0f);
		}
		else
		{
			const Sexy::Color col = ct == COIN_DIAMOND ? Sexy::Color(115, 232, 255)
				: (ct == COIN_GOLD ? Sexy::Color(255, 208, 52) : Sexy::Color(210, 218, 226));
			lawn.SetColor(col);
			lawn.FillRect(static_cast<int>(l.xVis - 10.0f), static_cast<int>(l.yVis - 10.0f), 20, 20);
		}
	}

	if (showHealth || showElements)
	{
		// Plant HP + Armor + Element bars (shown in both Coop 2P & Spectator)
		for (const auto& [_, p] : mPlants)
		{
			if (p.maxHp <= 0) continue;
			const bool damaged = p.hp < p.maxHp || p.armor > 0 || p.elemGaugeBp > 0;
			if (!damaged || !ValidReplicaPlant(p.seedType, p.imitaterType, p.col, p.row)) continue;
			const int px = LAWN_XMIN + p.col * LAWN_TILE_WIDTH + 10;
			const int py = LawnEnvironment::GridDrawY(p.col, p.row, pool, roof) + 66;
			if (showHealth) DrawCapsuleBar(&lawn, px, py, 56, 6, static_cast<float>(p.hp) / static_cast<float>(p.maxHp), Sexy::Color(88, 228, 92));
			if (showHealth && p.maxArmor > 0 && p.armor > 0)
				DrawCapsuleBar(&lawn, px, py - 6, 56, 5, static_cast<float>(p.armor) / static_cast<float>(p.maxArmor), Sexy::Color(168, 198, 238));
			if (showElements && p.elemType != 0 && p.elemGaugeBp > 0)
				DrawCapsuleBar(&lawn, px, py + 7, 56, 4, static_cast<float>(p.elemGaugeBp) / 10000.0f, ElementColor(p.elemType));
		}

		// Health and elemental overlays have independent settings.
		{
			for (const auto& [_, z] : mZombies)
			{
				const float op = ComputeRightEdgeOpacity(z.xVis, z.spawnFadeTicks, bushlessWide);
				if (z.kind == ZOMBIE_BOSS || op * 255.0f < 180.0f || z.bodyMaxHp <= 0) continue;
				const int zx = static_cast<int>(z.xVis) + 18;
				const int zy = static_cast<int>(z.yVis - z.altitude) - 6;
				if (showHealth) DrawCapsuleBar(&lawn, zx, zy, 52, 6, static_cast<float>(z.bodyHp) / static_cast<float>(z.bodyMaxHp), Sexy::Color(236, 74, 74));
				if (showHealth && z.helmMaxHp > 0 && z.helmHp > 0)
					DrawCapsuleBar(&lawn, zx, zy - 6, 52, 5, static_cast<float>(z.helmHp) / static_cast<float>(z.helmMaxHp), Sexy::Color(235, 192, 68));
				if (showHealth && z.extraHelmMaxHp > 0 && z.extraHelmHp > 0)
					DrawCapsuleBar(&lawn, zx, zy - 18, 52, 5, static_cast<float>(z.extraHelmHp) / z.extraHelmMaxHp, Sexy::Color(235, 192, 68));
				if (showElements && z.deathMarks) ZombieStatusMeter::DrawDeathMark(lawn, zx + 26, zy - 25, z.deathMarks);
				if (showHealth && z.shieldMaxHp > 0 && z.shieldHp > 0)
					DrawCapsuleBar(&lawn, zx, zy - 12, 52, 5, static_cast<float>(z.shieldHp) / static_cast<float>(z.shieldMaxHp), Sexy::Color(148, 182, 228));
				if (showElements)
				{
					if (z.slot0Type != 0 && z.slot0Bp > 0)
						DrawCapsuleBar(&lawn, zx, zy + 7, 25, 4, static_cast<float>(z.slot0Bp) / 10000.0f, ElementColor(z.slot0Type));
					if (z.slot1Type != 0 && z.slot1Bp > 0)
						DrawCapsuleBar(&lawn, zx + 27, zy + 7, 25, 4, static_cast<float>(z.slot1Bp) / 10000.0f, ElementColor(z.slot1Type));
				}
			}
		}
	}

	if (hostBoard)
	{
		hostBoard->UpdatePlantInfoHover(pool, roof);
		hostBoard->DrawPlantInfoHint(&lawn);
	}
	if (app.mRelay)
	{
		const auto& room = app.mRelay->GetRoom();
		if (room.hasStage && room.stage.boss.active)
		{
			if (!hostBoard && !mCoopMode)
				Board::DrawRelayZombossUI(&hud, room.stage.boss, nullptr, nullptr, nullptr);
		}
	}
}

// ============================================================================
// ReplicaHubV2
// ============================================================================

ReplicaHubV2::ReplicaHubV2()
{
	ResetAll();
}

void ReplicaHubV2::ResetAll()
{
	for (uint8_t i = 0; i < 4; ++i)
		mSeatReplicas[i].Reset(i, false);
	mDesiredSeat1Based = 0;
	mCommittedSeat1Based = 0;
	mSwitchGen = 0;
	mCommittedSwitchGen = 0;
	mPendingCursorSub = false;
	mSwitchRequestedAtMs = 0;
}

void ReplicaHubV2::ResetSeat(uint8_t seatIndex)
{
	mSeatReplicas[seatIndex & 3u].Reset(seatIndex & 3u, false);
}

RouteResult ReplicaHubV2::RouteWirePacketEx(std::span<const uint8_t> wire, uint64_t nowMs, bool isLanUdp, uint32_t catchupTarget)
{
	RouteResult res{};
	RelaySyncHeaderV2 hdr{};
	if (ParseHeader(wire, hdr) != DecodeError::Ok)
		return res;
	const uint8_t seatIdx = hdr.SeatIndex();
	auto& rep = mSeatReplicas[seatIdx];
	res.seatIndex = seatIdx;
	res.applied = rep.IngestWirePacket(wire, nowMs, isLanUdp, catchupTarget);
	if (res.applied)
	{
		res.epochId = rep.EpochId();
		res.frameSeq = rep.LastSeq();
		res.matchesDesiredTarget = !mPendingCursorSub
			&& mCommittedSeat1Based == static_cast<int>(seatIdx) + 1
			&& mDesiredSeat1Based == mCommittedSeat1Based;
	}
	return res;
}

bool ReplicaHubV2::RouteWirePacket(std::span<const uint8_t> wire, uint64_t nowMs, bool isLanUdp, uint32_t catchupTarget)
{
	return RouteWirePacketEx(wire, nowMs, isLanUdp, catchupTarget).applied;
}

void ReplicaHubV2::RequestWatchSeat(int seat1Based, uint64_t nowMs)
{
	mDesiredSeat1Based = std::clamp(seat1Based, 0, 4);
	++mSwitchGen;
	if (mSwitchGen == 0) mSwitchGen = 1;
	mPendingCursorSub = true;
	mSwitchRequestedAtMs = nowMs;
}

bool ReplicaHubV2::PollDebouncedCursorSub(uint64_t nowMs, CursorSubV2& outSub)
{
	if (!mPendingCursorSub)
		return false;
	if (nowMs < mSwitchRequestedAtMs + SwitchDebounceMs)
		return false;
	mPendingCursorSub = false;
	mCommittedSeat1Based = mDesiredSeat1Based;
	mCommittedSwitchGen = mSwitchGen;
	outSub = {};
	outSub.target_seat = static_cast<uint8_t>(mDesiredSeat1Based);
	outSub.switch_gen = mSwitchGen;
	if (mDesiredSeat1Based >= 1 && mDesiredSeat1Based <= 4)
	{
		const auto& rep = mSeatReplicas[static_cast<size_t>(mDesiredSeat1Based - 1)];
		if (rep.HasValidState())
		{
			outSub.have_epoch = rep.EpochId();
			outSub.have_seq = rep.LastSeq();
		}
	}
	return true;
}

void ReplicaHubV2::StepActive(uint8_t activeSeatIndex, float dtSec, uint64_t nowMs)
{
	mSeatReplicas[activeSeatIndex & 3u].StepSimulation(dtSec, nowMs);
}

// ============================================================================
// Automated Batch 5C Self-Test Suite (E2E, Smoothing, LAN Reorder, 2P Loot)
// ============================================================================

ReplicaSelfTestReport RunReplicaSelfTests()
{
	ReplicaSelfTestReport r{};

	auto makeZombieFrame = [](bool iframe, uint8_t seat, uint16_t epoch, uint32_t seq, uint32_t base,
		uint32_t tick, float x, float vx, uint8_t posMode, uint16_t flags, bool addSound) {
		SyncFramePayloadV2 p{};
		if (iframe)
		{
			ZombiesSection zs{};
			ZombieSpawn s{};
			s.zombie_id = 10;
			s.kind = static_cast<uint8_t>(ZOMBIE_FOOTBALL);
			s.row = 2;
			s.x_q4 = static_cast<int16_t>(std::lround(x * 16.0f));
			s.y_q4 = static_cast<int16_t>(260 * 16);
			s.vx_q8 = static_cast<int16_t>(std::lround(vx * 256.0f));
			s.state_flags = flags;
			s.body_hp = 270; s.body_max_hp = 270;
			zs.spawns.push_back(s);
			p.zombies = std::move(zs);
			PlantsSection ps{};
			PlantSpawn pl{};
			pl.plant_id = 1; pl.row = 2; pl.col = 4; pl.layer = 1;
			pl.seed_type = static_cast<uint8_t>(SEED_TALLNUT);
			pl.hp = 8000; pl.max_hp = 8000;
			ps.spawns.push_back(pl);
			p.plants = std::move(ps);
		}
		else
		{
			ZombiesSection zs{};
			ZombiePatch zp{};
			zp.zombie_id = 10;
			zp.dirty_bits = ZombieDirtyPos | ZombieDirtyElements;
			zp.pos_mode = posMode;
			zp.x_q4 = static_cast<int16_t>(std::lround(x * 16.0f));
			zp.y_q4 = static_cast<int16_t>(260 * 16);
			zp.vx_q8 = static_cast<int16_t>(std::lround(vx * 256.0f));
			zp.state_flags = flags;
			zs.patches.push_back(zp);
			p.zombies = std::move(zs);
		}
		if (addSound)
		{
			GridAndFxSection gf{};
			gf.sounds.push_back(7);
			p.grid_and_fx = std::move(gf);
		}
		std::vector<uint8_t> wire;
		EncodeSingleFrame(iframe, true, 0, seat, epoch, seq, base, tick, p, wire);
		return wire;
	};

	// 1) Multi-bundle (>48 KiB / multi-frame) Silent Fast-Forward (>150 ms historical audio skipped)
	{
		std::vector<std::vector<uint8_t>> frames;
		frames.push_back(makeZombieFrame(true, 0, 1, 1, 0, 100, 700.0f, -0.5f, 0, 0, true));
		for (uint32_t seq = 2; seq <= 10; ++seq)
			frames.push_back(makeZombieFrame(false, 0, 1, seq, seq - 1, 100 + (seq - 1) * 5, 700.0f - static_cast<float>(seq) * 2.5f, -0.5f, 0, 0, true));
		std::vector<std::vector<uint8_t>> bundles;
		PackSyncBundles(frames, 48 * 1024, bundles);
		ReplicaWorld rw;
		rw.Reset(0, false);
		for (const auto& b : bundles) rw.IngestWirePacket(b, 1000, false);
		std::vector<ReplicaAudioCue> cues;
		rw.DrainAudioCues(cues);
		// ticks 100..125 are >15 ticks behind latest (145) -> 6 frames suppressed; ticks 130, 135, 140, 145 live -> 4 cues
		r.multiBundleSilentFastForwardOk = (rw.LastSeq() == 10 && rw.Stats().historyAudioSkipped >= 5 && cues.size() <= 4 && rw.Zombies().size() == 1);
	}

	// 2) F8 80 ms trailing-edge debounce & hot delta resume cursor fill
	{
		ReplicaHubV2 hub;
		hub.RouteWirePacket(makeZombieFrame(true, 1, 7, 42, 0, 500, 600.0f, -0.3f, 0, 0, false), 1000);
		hub.RequestWatchSeat(1, 1000);
		hub.RequestWatchSeat(2, 1040); // rapid F8 press coalesced
		CursorSubV2 sub{};
		const bool early = hub.PollDebouncedCursorSub(1100, sub); // only 60 ms since 1040 -> must wait
		const bool ready = hub.PollDebouncedCursorSub(1125, sub); // 85 ms -> fires with seat 2's (epoch=7, seq=42)
		r.f8HotDeltaResumeAndDebounceOk = (!early && ready && sub.target_seat == 2 && sub.have_epoch == 7 && sub.have_seq == 42);
	}

	// 3) LAN UDP 4-frame micro-reorder & SYNC_NACK after >60 ms gap
	{
		ReplicaWorld rw;
		rw.Reset(0, false);
		rw.IngestWirePacket(makeZombieFrame(true, 0, 1, 1, 0, 100, 650.0f, -0.4f, 0, 0, false), 1000, true);
		// Deliver seq 3 & seq 4 before seq 2 (out of order)
		rw.IngestWirePacket(makeZombieFrame(false, 0, 1, 3, 2, 110, 646.0f, -0.4f, 0, 0, false), 1020, true);
		rw.IngestWirePacket(makeZombieFrame(false, 0, 1, 4, 3, 115, 644.0f, -0.4f, 0, 0, false), 1030, true);
		SyncNackV2 nack{};
		const bool nackEarly = rw.TakePendingNack(1050, nack);
		const bool nackFired = rw.TakePendingNack(1090, nack); // >60 ms gap -> fires NACK(last_good=1)
		const bool nackCooldown = rw.TakePendingNack(1150, nack); // within 250 ms cooldown -> suppressed
		// Now seq 2 arrives -> drains 2, 3, 4 in strict causal order!
		rw.IngestWirePacket(makeZombieFrame(false, 0, 1, 2, 1, 105, 648.0f, -0.4f, 0, 0, false), 1160, true);
		r.lanReorderAndNackOk = (!nackEarly && nackFired && nack.last_good_seq == 1 && !nackCooldown && rw.LastSeq() == 4);
	}

	// 4) Zombie 5-Regime Smoothing Tests:
	// 4a. Monotonic non-retreat walk when coast overshot
	{
		ReplicaWorld rw;
		rw.Reset(0, true);
		rw.IngestWirePacket(makeZombieFrame(true, 0, 1, 1, 0, 100, 600.0f, -1.0f, 0, 0, false), 1000);
		for (int i = 0; i < 6; ++i) rw.StepSimulation(0.016f, 1016 + i * 16);
		const float beforePatchX = rw.Zombies().at(10).xVis;
		// Authoritative patch arrives slightly behind (overshoot): zombie slowed down so auth X is larger than xVis
		rw.IngestWirePacket(makeZombieFrame(false, 0, 1, 2, 1, 105, beforePatchX + 8.0f, -0.2f, 0, 0, false), 1120);
		bool everRetreated = false;
		float prevX = beforePatchX;
		for (int i = 0; i < 10; ++i)
		{
			rw.StepSimulation(0.016f, 1136 + i * 16);
			const float x = rw.Zombies().at(10).xVis;
			if (x > prevX + 0.001f) everRetreated = true;
			prevX = x;
		}
		r.zombieMonotonicWalkOk = !everRetreated;
	}
	// 4b. Hard CC (frozen bit 3) freezes residual e_x -> zero sliding!
	{
		ReplicaWorld rw;
		rw.Reset(0, true);
		rw.IngestWirePacket(makeZombieFrame(true, 0, 1, 1, 0, 100, 600.0f, -0.5f, 0, 0, false), 1000);
		rw.IngestWirePacket(makeZombieFrame(false, 0, 1, 2, 1, 105, 594.0f, 0.0f, 0, ZombieFrozen, false), 1050);
		const float x0 = rw.Zombies().at(10).xVis;
		for (int i = 0; i < 10; ++i) rw.StepSimulation(0.016f, 1066 + i * 16);
		r.zombieHardCcFreezeOk = (std::abs(rw.Zombies().at(10).xVis - x0) < 0.001f);
	}
	// 4c. Knockback (pos_mode == 1) lifts monotonic clamp and pushes smoothly right
	{
		ReplicaWorld rw;
		rw.Reset(0, true);
		rw.IngestWirePacket(makeZombieFrame(true, 0, 1, 1, 0, 100, 500.0f, -0.3f, 0, 0, false), 1000);
		rw.IngestWirePacket(makeZombieFrame(false, 0, 1, 2, 1, 105, 530.0f, -0.3f, 1, 0, false), 1050);
		const float xStart = rw.Zombies().at(10).xVis;
		for (int i = 0; i < 8; ++i) rw.StepSimulation(0.016f, 1066 + i * 16);
		const float xAfter = rw.Zombies().at(10).xVis;
		r.zombieKnockbackOk = (xAfter > xStart + 15.0f && xAfter <= 531.0f);
	}
	// 4d. Coasting plant soft-collision wall stops Football zombie at Tall-nut front edge (col 4 -> 40 + 4*80 + 52 = 412)
	{
		ReplicaWorld rw;
		rw.Reset(0, true);
		rw.IngestWirePacket(makeZombieFrame(true, 0, 1, 1, 0, 100, 428.0f, -2.0f, 0, 0, false), 1000);
		for (int i = 0; i < 16; ++i) rw.StepSimulation(0.016f, 1016 + i * 16);
		const auto& z = rw.Zombies().at(10);
		r.zombiePlantWallClampOk = (z.xVis >= 411.5f && z.clampedByPlantWall);
	}
	// 4e. Snap (pos_mode == 2) zeroes residual immediately
	{
		ReplicaWorld rw;
		rw.Reset(0, true);
		rw.IngestWirePacket(makeZombieFrame(true, 0, 1, 1, 0, 100, 600.0f, -0.3f, 0, 0, false), 1000);
		rw.IngestWirePacket(makeZombieFrame(false, 0, 1, 2, 1, 105, 320.0f, -0.3f, 2, 0, false), 1050);
		const auto& z = rw.Zombies().at(10);
		r.zombieSnapOk = (std::abs(z.xVis - 320.0f) < 0.01f && std::abs(z.errX) < 0.001f && z.lightSnapReset);
	}

	// 5) Projectile PendingImpactHold (non-piercing) & Piercing no-hold shockwave
	{
		SyncFramePayloadV2 p1{};
		ZombiesSection zs{};
		ZombieSpawn z{};
		z.zombie_id = 10; z.kind = ZOMBIE_NORMAL; z.row = 1; z.x_q4 = 400 * 16; z.y_q4 = 180 * 16; z.body_hp = 200; z.body_max_hp = 200;
		zs.spawns.push_back(z);
		p1.zombies = std::move(zs);
		ProjEventsSection ps{};
		// Non-piercing pea at x=395 moving +4 px/tick toward zombie edge (418)
		ps.snapshots.push_back(ActiveProjSnapshot{50, PROJECTILE_PEA, 1, MOTION_STRAIGHT, ProjAllowHold, 395 * 16, 180 * 16, 0, 4 * 256, 0, 0, 100, 0});
		// Piercing barrage pea (visual_flags bit 0) at x=395 moving +4 px/tick
		ps.snapshots.push_back(ActiveProjSnapshot{51, PROJECTILE_PEA, 1, MOTION_STRAIGHT, ProjBig, 395 * 16, 180 * 16, 0, 4 * 256, 0, 0, 100, 0});
		p1.proj_events = std::move(ps);
		std::vector<uint8_t> w1;
		EncodeSingleFrame(true, true, 0, 0, 1, 1, 0, 100, p1, w1);

		ReplicaWorld rw;
		rw.Reset(0, true);
		rw.IngestWirePacket(w1, 1000);
		// Advance past 45 ms Coop buffer + flight so both projectiles cross x=418
		for (int i = 0; i < 12; ++i) rw.StepSimulation(0.016f, 1016 + i * 16);
		const auto& nonPierce = rw.Projectiles().at(50);
		const auto& pierce = rw.Projectiles().at(51);
		const bool heldAtEdge = nonPierce.pendingImpactHold && std::abs(nonPierce.xVis - 418.0f) < 1.0f;
		const bool piercePassedThrough = !pierce.pendingImpactHold && pierce.xVis > 425.0f;

		// Now impact arrives for both: terminal (keep_alive=0) within 24 px for 50, piercing (keep_alive=1) for 51
		SyncFramePayloadV2 p2{};
		ProjEventsSection ps2{};
		ps2.impacts.push_back(ProjImpact{50, 422 * 16, 1});
		ps2.impacts.push_back(ProjImpact{51, 422 * 16, static_cast<uint8_t>(0x80u | 1u)});
		p2.proj_events = std::move(ps2);
		std::vector<uint8_t> w2;
		EncodeSingleFrame(false, true, 0, 0, 1, 2, 1, 105, p2, w2);
		rw.IngestWirePacket(w2, 1100);
		r.projPendingImpactHoldOk = heldAtEdge && !rw.Projectiles().contains(50);
		r.projPiercingNoHoldOk = piercePassedThrough && rw.Projectiles().contains(51) &&
			std::ranges::any_of(rw.Effects(), [](const TransientEffect& e) { return e.kind == 2 && e.radius >= 110.0f; });
	}

	// 6) Coop 2P Loot Hotspot synthesis (includes sun/money bag, excludes visual-only coins)
	{
		SyncFramePayloadV2 p{};
		LootEventsSection ls{};
		ls.snapshots.push_back(LootItem{77, static_cast<uint8_t>(COIN_SUN), 0, 255, 300 * 16, 200 * 16, 300 * 16, 200 * 16, 100});
		ls.snapshots.push_back(LootItem{78, static_cast<uint8_t>(COIN_GOLD), 0x80u, 255, 320 * 16, 210 * 16, 320 * 16, 210 * 16, 100}); // visual only!
		p.loot_events = std::move(ls);
		p.coop_ext.emplace().hotspots.push_back({static_cast<uint8_t>(RelayCoop::InputAction::PickUp), 0x1004D, 300, 200, 44});
		std::vector<uint8_t> w;
		EncodeSingleFrame(true, true, 0, 0, 1, 1, 0, 100, p, w);
		ReplicaWorld rw;
		rw.Reset(0, true);
		rw.IngestWirePacket(w, 1000);
		std::vector<RelayCoopFrame::HotspotEntry> hs;
		rw.BuildCoopHotspots(hs);
		r.coopCoinHotspotClosureOk = rw.HasFreshFrame(1500, 1000) && !rw.HasFreshFrame(2100, 1000) &&
			hs.size() == 1 && hs[0].stableId == 0x1004D && hs[0].action == static_cast<uint8_t>(RelayCoop::InputAction::PickUp);
	}

	r.allPassed = r.multiBundleSilentFastForwardOk && r.f8HotDeltaResumeAndDebounceOk &&
		r.lanReorderAndNackOk && r.zombieMonotonicWalkOk && r.zombieHardCcFreezeOk &&
		r.zombieKnockbackOk && r.zombiePlantWallClampOk && r.zombieSnapOk &&
		r.projPendingImpactHoldOk && r.projPiercingNoHoldOk && r.coopCoinHotspotClosureOk;

	r.summary = std::format(
		"all={} bundle_sff={} f8_debounce={} lan_reorder_nack={} z_walk={} z_cc={} z_kb={} z_wall={} z_snap={} proj_hold={} proj_pierce={} coop_loot={}",
		r.allPassed ? 1 : 0, r.multiBundleSilentFastForwardOk ? 1 : 0, r.f8HotDeltaResumeAndDebounceOk ? 1 : 0,
		r.lanReorderAndNackOk ? 1 : 0, r.zombieMonotonicWalkOk ? 1 : 0, r.zombieHardCcFreezeOk ? 1 : 0,
		r.zombieKnockbackOk ? 1 : 0, r.zombiePlantWallClampOk ? 1 : 0, r.zombieSnapOk ? 1 : 0,
		r.projPendingImpactHoldOk ? 1 : 0, r.projPiercingNoHoldOk ? 1 : 0, r.coopCoinHotspotClosureOk ? 1 : 0);
	return r;
}

} // namespace RelaySyncV2
