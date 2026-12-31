#include "WeatherOverlaySystem.h"
#include "SolarSageSideTable.h"
#include "Lawn/System/EgyptSandstormSystem.h"
#include "RelaySyncEncoderV2.h"
#include "ActiveGameConfig.h"
#include "AttributeResolution.h"
#include "LawnEnvironment.h"
#include "MapThemeManager.h"
#include "PlantStars.h"
#include "PuppeteerSideTable.h"
#include "SnapdragonSideTable.h"
#include "ZombieCcImmunitySideTable.h"
#include "RelaySpectatorView.h"

#include "LawnApp.h"
#include "Lawn/Board.h"
#include "Lawn/Coin.h"
#include "Lawn/CursorObject.h"
#include "Lawn/GridItem.h"
#include "Lawn/LawnMower.h"
#include "Lawn/Plant.h"
#include "Lawn/Projectile.h"
#include "Lawn/SeedPacket.h"
#include "Lawn/Zombie.h"
#include "PvzpLib/Attachment.h"
#include "PvzpLib/EffectSystem.h"
#include "PvzpLib/PvzpParticle.h"
#include "PvzpLib/Reanimator.h"

#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_timer.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <unordered_set>

namespace RelaySyncV2
{

std::atomic<bool> gSyncV2CaptureActive{false};

namespace
{
std::atomic<bool> gSyncV2PublishEnabled{true};

using SteadyClock = std::chrono::steady_clock;

int16_t ClampQ4(float px)
{
	const float scaled = std::round(px * 16.0f);
	return static_cast<int16_t>(std::clamp(scaled, -32768.0f, 32767.0f));
}

int16_t ClampQ8(float val)
{
	const float scaled = std::round(val * 256.0f);
	return static_cast<int16_t>(std::clamp(scaled, -32768.0f, 32767.0f));
}

uint16_t ClampU16(int val)
{
	return static_cast<uint16_t>(std::clamp(val, 0, 65535));
}

uint8_t ClampU8(int val)
{
	return static_cast<uint8_t>(std::clamp(val, 0, 255));
}

// 100 Hz lightweight event tap ring (protected by a light spin/mutex, only touched when active).
struct TapEventBuffers
{
	std::mutex mutex;
	const Board* board = nullptr;
	std::unordered_map<uint32_t, uint8_t> plantRemoveReasons;
	std::unordered_map<uint32_t, uint8_t> zombieDeathModes;

	struct TappedProjSpawn
	{
		uint32_t projDataId = 0;
		uint8_t kind = 0;
		uint8_t row = 0;
		uint8_t motion = 0;
		uint16_t visualFlags = 0;
		int16_t xQ4 = 0;
		int16_t yQ4 = 0;
		int16_t vxQ8 = 0;
		int16_t vyQ8 = 0;
		int16_t vzQ8 = 0;
		uint32_t spawnTick = 0;
		uint32_t targetZombieDataId = 0;
	};
	struct TappedProjModify
	{
		uint32_t projDataId = 0;
		uint8_t modifyKind = 0;
		uint8_t newKind = 0;
		uint8_t newRow = 0;
		uint16_t visualFlags = 0;
		int16_t xQ4 = 0;
		int16_t yQ4 = 0;
		uint32_t targetZombieDataId = 0;
		uint8_t aux = 0;
	};
	struct TappedProjImpact
	{
		uint32_t projDataId = 0;
		int16_t hitXQ4 = 0;
		uint8_t vfxKind = 0;
		bool keepAlive = false;
	};
	struct TappedFx
	{
		uint8_t fxKind = 0;
		uint32_t sourcePlantDataId = 0;
		int16_t xQ4 = 0;
		int16_t yQ4 = 0;
		uint16_t param = 0;
		std::vector<uint32_t> targetZombieDataIds;
	};
	struct TappedParticle
	{
		uint32_t particleSysId = 0;
		ParticleEffect effect = PARTICLE_NONE;
		float x = 0.0f;
		float y = 0.0f;
		int renderOrder = 0;
	};
	struct TappedIceBlast
	{
		float x = 0.0f;
		float y = 0.0f;
	};
	struct TappedShake
	{
		bool active = false;
		int dx = 0;
		int dy = 0;
	};

	std::unordered_map<uint32_t, TappedProjSpawn> projSpawns;
	std::vector<TappedProjModify> projModifies;
	std::vector<TappedProjImpact> projImpacts;
	std::vector<TappedFx> fxEvents;
	std::vector<TappedParticle> particlesP0;
	std::vector<TappedParticle> particlesP1;
	std::vector<TappedParticle> particlesP2;
	std::vector<TappedIceBlast> iceBlasts;
	struct TappedCcPopup
	{
		uint32_t zombieDataId = 0;
		float x = 0.0f;
		float y = 0.0f;
		bool isTrigger = false;
	};
	std::vector<TappedCcPopup> ccPopups;
	TappedShake pendingShake{};
	std::vector<FxEvent> lightningArcs;
	std::unordered_set<uint32_t> plantAnimRestarts;
	std::vector<uint8_t> sounds;

	void ClearLocked(const Board* b)
	{
		board = b;
		plantRemoveReasons.clear();
		zombieDeathModes.clear();
		projSpawns.clear();
		projModifies.clear();
		projImpacts.clear();
		fxEvents.clear();
		particlesP0.clear();
		particlesP1.clear();
		particlesP2.clear();
		iceBlasts.clear();
		ccPopups.clear();
		pendingShake = {};
		lightningArcs.clear();
		plantAnimRestarts.clear();
		sounds.clear();
	}
};

TapEventBuffers& TapBus()
{
	static TapEventBuffers bus;
	return bus;
}

uint8_t ComputePlantLayer(const Plant& p)
{
	if (p.mSeedType == SEED_LILYPAD || p.mSeedType == SEED_FLOWERPOT) return 0;
	if (p.mSeedType == SEED_PUMPKINSHELL) return 2;
	if (p.mSeedType == SEED_COBCANNON) return 1;
	return 1;
}

uint8_t ComputePlantStarAndFlags(Board& board, Plant& p)
{
	const int star = p.mStarLevelOverride >= 0 ? static_cast<int>(p.mStarLevelOverride) : 0;
	uint8_t out = static_cast<uint8_t>(star & 0x07);
	if (board.mChosenPlant == p.mSeedType || p.mGiftChosen > 0)
		out |= 0x08;
	if (p.IsBurningToAsh())
		out |= 0x10;
	if (p.mIsImitaterBoosted)
		out |= 0x20;
	if (p.mIsAsleep)
		out |= 0x40;
	if (board.IsGoldenSunflower(&p) || board.IsGoldenFlowerPot(&p))
		out |= 0x80;
	return out;
}

static_assert(CobReadyAction == STATE_COBCANNON_READY);
static_assert(MAX_GRID_SIZE_X == 9 && MAX_GRID_SIZE_Y == 6);

uint8_t ComputePlantActionTag(const Plant& p)
{
	if (p.mSeedType == SEED_BONKCHOY && p.mBonkAction != Plant::BonkIdle)
		return static_cast<uint8_t>(128 + (p.mBonkAction & 0x1F));
	if (p.mSeedType == SEED_LIGHTNING_REED && p.mReedElapsed > 0)
		return 160;
	if (p.mSeedType == SEED_SNAPDRAGON)
	{
		if (p.mBoard)
		{
			const auto pid = static_cast<PlantID>(p.mBoard->mPlants.DataArrayGetID(const_cast<Plant*>(&p)));
			if (const auto* st = SnapdragonSideTable::TryGet(p.mBoard, pid); st && st->attackDuration > 0 &&
				!(st->attackFired && p.IsSnapdragonBurstReady()))
				return st->attackIsBurst ? 164 : 163;
		}
		return p.IsSnapdragonBurstReady() ? 162 : 161;
	}
	return static_cast<uint8_t>(static_cast<int>(p.mState) & 0x7F);
}

AnimClip CaptureClip(const Board& board, ReanimationID id, bool zombie = false)
{
	const auto* anim = id == REANIMATIONID_NULL ? nullptr : board.mApp->ReanimationTryToGet(id);
	if (!anim || anim->mDead || anim->mFrameCount <= 0) return {};
	AnimClip clip{ClampU16(anim->mFrameStart), ClampU16(anim->mFrameCount), ClampQ8(anim->mAnimRate),
		ClampU8(static_cast<int>(std::round(anim->mAnimTime * 255.0f))), ClampU8(anim->mLoopType)};
	if (anim->mDefinition && anim->mTrackInstances)
	{
		const int count = std::min(255, anim->mDefinition->mTracks.count);
		for (int i = 0; i < count; ++i)
		{
			const auto& track = anim->mTrackInstances[i];
			clip.blend_ticks = std::max(clip.blend_ticks, ClampU8(track.mBlendCounter));
			const auto image = RelaySpectatorView::OverrideImageId(track.mImageOverride);
			// Zombie groups already use a bitmap and sparse deltas.
			if (image || (!zombie && track.mRenderGroup != RENDER_GROUP_NORMAL))
				clip.styles.push_back({static_cast<uint8_t>(i), static_cast<int8_t>(track.mRenderGroup), image});
		}
	}
	return clip;
}

PlantClips CapturePlantClips(const Board& board, const Plant& p)
{
	return {CaptureClip(board, p.mBodyReanimID), CaptureClip(board, p.mHeadReanimID),
		CaptureClip(board, p.mHeadReanimID2), CaptureClip(board, p.mHeadReanimID3)};
}

// Continuous playback is local. Resend a clip on a switch, restart, or seek while stopped.
bool SamePlayback(const AnimClip& a, const AnimClip& b)
{
	return a.start == b.start && a.count == b.count && a.rate_q8 == b.rate_q8 && a.loop == b.loop && a.styles == b.styles &&
		(a.phase == b.phase || (a.rate_q8 && (a.loop <= REANIM_LOOP_FULL_LAST_FRAME ||
			(a.rate_q8 > 0 ? a.phase > b.phase : a.phase < b.phase))));
}

uint16_t ComputeZombieStateFlags(Zombie& z)
{
	uint16_t f = 0;
	if (z.mMindControlled) f |= ZombieCharmed;
	if (z.mIsBlindBox) f |= ZombieBlindBox;
	if (z.mInPool) f |= ZombieInPool;
	if (z.mIsEnraged) f |= ZombieEnraged;
	if (z.mChilledCounter > 0) f |= ZombieChilled;
	if (z.mButteredCounter > 0) f |= ZombieButtered;
	if (z.mIceTrapCounter > 0) f |= ZombieFrozen;
	if (z.mIsEating) f |= ZombieEating;
	if (!z.mHasHead) f |= ZombieHeadless;
	if (!z.mHasArm) f |= ZombieArmless;
	if (z.mZombieType == ZOMBIE_PUPPETEER)
	{
		if (!z.PrototypeVulnerable() && z.mBodyHealth > 0)
			f |= ZombieHasObject;
	}
	else if (z.mHasObject)
	{
		f |= ZombieHasObject;
	}
	if (z.mBlowingAway) f |= ZombieBlowingAway;
	if (z.mElementReactions.mShockParalyzeTimer > 0 ||
		(z.mElement.state == ElementState::Active && z.mElement.type == ElementType::Shock)) f |= ZombieShocked;
	if (z.mEnemyHexBarrierHealth > 0) f |= ZombieBarrier;
	if (z.GetKnockbackDrawOffset() != 0.0f) f |= ZombieKnockback;
	if (z.IsSandstormFlying() || z.mZombiePhase != PHASE_ZOMBIE_NORMAL || z.mZombieHeight != HEIGHT_ZOMBIE_NORMAL || z.mThrowMotion != ZombieThrowMotion::None ||
		z.mZombieType == ZOMBIE_DIGGER || z.mZombieType == ZOMBIE_POLEVAULTER ||
		z.mZombieType == ZOMBIE_POGO || z.mZombieType == ZOMBIE_DOLPHIN_RIDER ||
		z.mZombieType == ZOMBIE_BOBSLED || z.mZombieType == ZOMBIE_BOSS ||
		z.mZombieType == ZOMBIE_PUPPETEER || z.mZombieType == ZOMBIE_PUPPET ||
		z.mZombieType == ZOMBIE_BUNGEE || z.mZombieType == ZOMBIE_BALLOON ||
		(z.mBoard && z.mBoard->mSnowSlideTicks && z.mBoard->mSnowSlidingZombies.contains(z.mBoard->ZombieGetID(&z))))
		f |= ZombieSpecialMotion;
	return f;
}

float SignedZombieSpeed(Zombie& z, uint16_t flags)
{
	if (z.IsSandstormFlying()) return EgyptSandstormSystem::Velocity(z);
	if (z.IsDeadOrDying() || (flags & (ZombieEating | ZombieHardCC))) return 0.0f;
	if (z.mThrowMotion == ZombieThrowMotion::Grabbed || z.mZombiePhase == PHASE_LADDER_PLACING)
		return 0.0f;
	if (z.mZombiePhase == PHASE_DOLPHIN_IN_JUMP)
	{
		const float tiles = static_cast<float>(ActiveGameConfig::Number("zombie_mechanics.dolphin_jump_tiles", 2.0, 0.5, 6.0));
		return (z.IsWalkingBackwards() ? 1.0f : -1.0f) * (tiles * 80.0f / 120.0f);
	}
	if (flags & ZombieKnockback)
	{
		// First sample inside the 15-tick quadratic draw slide. The offset points back to the hit.
		const float offset = z.GetKnockbackDrawOffset();
		const auto age = z.mBoard->mEffectCounter - z.mKnockbackStartTick;
		const float left = static_cast<float>(15u - std::min<uint32_t>(age, 14u));
		return offset * ((left - 1) * (left - 1) / (left * left) - 1);
	}
	if (z.mThrowMotion != ZombieThrowMotion::None) return -z.mVelX;
	return (z.IsWalkingBackwards() || z.mZombiePhase == PHASE_DANCER_DANCING_IN ? z.mVelX : -z.mVelX) *
		z.JackRushMoveMultiplier();
}

void ComputeDolphinPhaseDrawDelta(const Board& board, const Zombie& z, float& outDx, float& outDy)
{
	outDx = 0.0f;
	outDy = 0.0f;
	if (z.mZombieType != ZOMBIE_DOLPHIN_RIDER)
		return;
	if (board.mHasWaterwayMap && z.IsOnBoard())
	{
		if (z.mInPool && !z.mHasObject)
			outDy += 50.0f;
		if (z.mZombiePhase == PHASE_DOLPHIN_IN_JUMP)
			outDx += z.mAltitude;
		return;
	}
	if (z.mZombiePhase == PHASE_DOLPHIN_RIDING)
		outDx += 70.0f;
	else if (z.mZombiePhase == PHASE_DOLPHIN_IN_JUMP)
		outDx += 70.0f + z.mAltitude;
	else if (z.mZombiePhase == PHASE_DOLPHIN_WALKING_IN_POOL || z.mZombiePhase == PHASE_ZOMBIE_DYING)
		outDy += 50.0f;
}

void ExtractZombieTracks(
	const Board& board,
	const Zombie& z,
	std::vector<int8_t>& outDenseGroups,
	std::vector<uint8_t>& outBitmap,
	std::vector<TrackGroupChange>& outNonZero)
{
	outDenseGroups.clear();
	outBitmap.clear();
	outNonZero.clear();
	if (z.mBodyReanimID == REANIMATIONID_NULL)
		return;
	const Reanimation* reanim = board.mApp->ReanimationTryToGet(z.mBodyReanimID);
	if (!reanim || !reanim->mDefinition || !reanim->mTrackInstances)
		return;
	const int count = std::min<int>(static_cast<int>(reanim->mDefinition->mTracks.count), 192);
	if (count <= 0)
		return;
	outDenseGroups.resize(static_cast<size_t>(count), 0);
	const size_t bmpBytes = static_cast<size_t>((count + 7) / 8);
	outBitmap.assign(bmpBytes, 0);
	for (int i = 0; i < count; ++i)
	{
		const int32_t rg = reanim->mTrackInstances[i].mRenderGroup;
		const int8_t clamped = static_cast<int8_t>(std::clamp(rg, -128, 127));
		outDenseGroups[static_cast<size_t>(i)] = clamped;
		if (clamped != RENDER_GROUP_HIDDEN)
		{
			outBitmap[static_cast<size_t>(i >> 3)] |= static_cast<uint8_t>(1u << (i & 7));
		}
		if (clamped != RENDER_GROUP_HIDDEN && clamped != RENDER_GROUP_NORMAL && outNonZero.size() < 64)
		{
			outNonZero.push_back(TrackGroupChange{static_cast<uint8_t>(i), clamped});
		}
	}
}

LootItem CaptureLoot(Coin& coin, uint16_t netId, uint32_t boardTick)
{
	// High bit of motion_type marks non-credit decorative visual coins (e.g. variant money bag shower)
	uint8_t motion = static_cast<uint8_t>(static_cast<int>(coin.mCoinMotion) & 0x7F);
	if (coin.mVisualOnlyNoCredit)
		motion |= 0x80u;
	LootItem item{
		netId,
		ClampU8(static_cast<int>(coin.mType)),
		motion,
		coin.mUsableSeedType >= 0 ? ClampU8(static_cast<int>(coin.mUsableSeedType)) : static_cast<uint8_t>(255),
		ClampQ4(coin.mPosX),
		ClampQ4(coin.mPosY),
		ClampQ4(coin.mPosX),
		ClampQ4(static_cast<float>(coin.mGroundY)),
		boardTick - std::min(boardTick, static_cast<uint32_t>(std::max(0, coin.mCoinAge))),
		ClampU16(static_cast<int>(std::round(coin.mScale * 256.0f))), ClampU8(coin.GetColor().mAlpha),
		static_cast<uint8_t>((coin.mIsBeingCollected ? LootCollecting : 0) | (coin.mHitGround ? LootGrounded : 0)
			| (coin.mIsVaseDropCard ? LootVaseCard : 0)), static_cast<uint8_t>(coin.mUsableSeedImitater),
		ClampU8(coin.mWidth), ClampU8(coin.mHeight)
	};
	if (coin.mType == COIN_FINAL_SEED_PACKET) item.seed_type = static_cast<uint8_t>(coin.GetFinalSeedPacketType());
	return item;
}

void ProjectileVelocity(const Projectile& pr, const Board* board, float& outVx, float& outVy, float& outVz)
{
	outVz = pr.mVelZ;
	if (pr.IsCobCannonArtillery())
	{
		using namespace CobCannonTuning;
		const double ratio = 1.0 - pr.mCobFlightReducePercent / 100.0;
		const int ascent = std::max(1, AttributeResolution::ResolveReducedDuration(AscentDuration, ratio, AttributeResolution::MIN_CD_RATIO));
		const int descent = std::max(1, AttributeResolution::ResolveReducedDuration(DescentDuration, ratio, AttributeResolution::MIN_CD_RATIO));
		outVx = 0.0f;
		outVy = 0.0f;
		outVz = pr.mProjectileAge < ascent
			? (ApexHeight / static_cast<float>(ascent))
			: ((ImpactHeight - ApexHeight) / static_cast<float>(descent));
		return;
	}
	if (pr.mIsRicochet)
	{
		if (board && pr.mTargetZombieID != ZOMBIEID_NULL)
		{
			if (Zombie* z = const_cast<Board*>(board)->ZombieTryToGet(pr.mTargetZombieID))
			{
				const Rect zr = z->GetZombieRect();
				const float dx = (zr.mX + zr.mWidth * 0.5f) - (pr.mPosX + pr.mWidth * 0.5f);
				const float dy = (zr.mY + zr.mHeight * 0.5f) - (pr.mPosY + pr.mHeight * 0.5f);
				const float dist = std::hypot(dx, dy);
				if (dist > 0.01f)
				{
					const float speed = 3.0f * FORWARD_PROJECTILE_SPEED;
					outVx = (dx / dist) * speed;
					outVy = (dy / dist) * speed;
					return;
				}
			}
		}
		outVx = pr.mVelX;
		outVy = pr.mVelY;
		return;
	}
	if (pr.IsReflected() || pr.mProjectileType == PROJECTILE_BLOOMERANG)
	{
		outVx = pr.mVelX;
		outVy = pr.mVelY;
		return;
	}
	switch (pr.mMotionType)
	{
	case MOTION_STRAIGHT: case MOTION_PUFF:
		outVx = pr.ForwardStep();
		outVy = pr.mVelY;
		return;
	case MOTION_BACKWARDS: case MOTION_BEE_BACKWARDS:
		outVx = -FORWARD_PROJECTILE_SPEED;
		outVy = pr.mVelY;
		return;
	case MOTION_BEE: case MOTION_THREEPEATER:
		outVx = FORWARD_PROJECTILE_SPEED;
		outVy = pr.mVelY;
		return;
	case MOTION_FLOAT_OVER:
		outVx = 0.4f;
		outVy = pr.mVelY;
		return;
	case MOTION_HOMING:
	{
		const float speedScale = 1.0f + pr.mCattailSpikeSpeedPercent / 100.0f;
		outVx = pr.mVelX * speedScale;
		outVy = pr.mVelY * speedScale;
		return;
	}
	default:
		outVx = pr.mVelX;
		outVy = pr.mVelY;
		return;
	}
}

float ProjectileStepX(const Projectile& pr)
{
	float vx = 0.0f, vy = 0.0f, vz = 0.0f;
	ProjectileVelocity(pr, nullptr, vx, vy, vz);
	return vx;
}

uint16_t ComputeProjVisualFlags(const Projectile& pr)
{
	uint16_t f = 0;
	if (pr.mIsBigPea || pr.IsBarragePea()) f |= ProjBig;
	if (pr.mProjectileType == PROJECTILE_FIREBALL) f |= ProjFire;
	if (pr.mIsBlueFire) f |= ProjBlueFire;
	if (pr.mIsRicochet) f |= ProjRicochet;
	if (pr.mSpikedRock || pr.mIsGiantMelon || pr.mIsGoldStar) f |= ProjVariant;
	if (pr.mReturning) f |= ProjReturning;
	if (pr.mPortalTeleports > 0) f |= ProjPortal;
	if (pr.mGroundPea) f |= ProjGround;
	if (pr.mIsTidalSpore) f |= ProjTidal;
	if (pr.IsCobCannonArtillery()) f |= ProjCobArtillery;
	if (pr.IsFamilyMeteor()) f |= ProjFamilyMeteor;
	if (pr.IsIceLance()) f |= ProjIceLance;
	if (pr.IsSporeWave()) f |= ProjSporeWave;
	if (pr.IsReflected()) f |= ProjReflected;
	if (pr.mIsGoldStar) f |= ProjGoldStar;
	if (pr.mMotionType == MOTION_STRAIGHT && pr.HasDirectProjectilePath() && ProjectileStepX(pr) > 0 &&
		pr.mProjectileType != PROJECTILE_BLOOMERANG && !pr.mReturning && !pr.mGroundPea &&
		!pr.IsBarragePea() && !pr.mIsRicochet && !pr.mIsGoldStar && !pr.mIsTidalSpore &&
		!pr.IsSporeWave() && !pr.IsReflected() &&
		!pr.remainingPierces && pr.mPiercedZombieIds[0] == ZOMBIEID_NULL)
		f |= ProjAllowHold;
	return f;
}

uint8_t ComputeFxTier(const Board& board, size_t zombieCount)
{
	if (board.mApp && board.mApp->mClientSettings.mReduceHighWaveEffects)
		return zombieCount > 50 ? 2 : 1;
	if (zombieCount > 120) return 2;
	if (zombieCount > 50) return 1;
	return 0;
}

} // namespace

void SetSyncV2CaptureActive(bool active) noexcept
{
	gSyncV2CaptureActive.store(active, std::memory_order_relaxed);
}

bool IsSyncV2PublishEnabled() noexcept
{
	static const bool envInit = []() {
		if (const char* env = SDL_getenv("PVZ_SYNC_V2_PUBLISH"); env)
		{
			if (*env == '0' || *env == 'f' || *env == 'F')
			{
				gSyncV2PublishEnabled.store(false, std::memory_order_relaxed);
				return false;
			}
			if (*env == '1' || *env == 't' || *env == 'T')
			{
				gSyncV2PublishEnabled.store(true, std::memory_order_relaxed);
				return true;
			}
		}
		return true;
	}();
	(void)envInit;
	return gSyncV2PublishEnabled.load(std::memory_order_relaxed);
}

void SetSyncV2PublishEnabled(bool enabled) noexcept
{
	(void)IsSyncV2PublishEnabled(); // Finish one-time environment defaults before any explicit override.
	gSyncV2PublishEnabled.store(enabled, std::memory_order_relaxed);
}

void TapPlantRemoved(const Board& board, uint32_t plantDataId, uint8_t reason)
{
	if (!IsSyncV2CaptureActive()) return;
	auto& bus = TapBus();
	std::lock_guard lock(bus.mutex);
	if (bus.board != &board) bus.ClearLocked(&board);
	if (bus.plantRemoveReasons.size() < 512)
		bus.plantRemoveReasons[plantDataId] = reason;
}

void TapZombieRemoved(const Board& board, uint32_t zombieDataId, uint8_t deathMode)
{
	if (!IsSyncV2CaptureActive()) return;
	auto& bus = TapBus();
	std::lock_guard lock(bus.mutex);
	if (bus.board != &board) bus.ClearLocked(&board);
	if (bus.zombieDeathModes.size() < 512)
		bus.zombieDeathModes[zombieDataId] = deathMode;
}

void TapProjectileSpawn(const Board& board, const Projectile& proj, uint32_t projDataId)
{
	if (!IsSyncV2CaptureActive()) return;
	auto& bus = TapBus();
	std::lock_guard lock(bus.mutex);
	if (bus.board != &board) bus.ClearLocked(&board);
	if (bus.projSpawns.size() < 512)
	{
		TapEventBuffers::TappedProjSpawn sp{};
		sp.projDataId = projDataId;
		sp.kind = ClampU8(static_cast<int>(proj.mProjectileType));
		sp.row = ClampU8(proj.mRow);
		sp.motion = ClampU8(static_cast<int>(proj.mMotionType));
		sp.visualFlags = ComputeProjVisualFlags(proj);
		sp.xQ4 = ClampQ4(proj.mPosX);
		sp.yQ4 = ClampQ4(proj.mPosY);
		sp.vxQ8 = ClampQ8(ProjectileStepX(proj));
		sp.vyQ8 = ClampQ8(proj.mVelY);
		sp.vzQ8 = ClampQ8(proj.mVelZ);
		sp.spawnTick = board.mMainCounter;
		sp.targetZombieDataId = proj.mTargetZombieID != ZOMBIEID_NULL ? static_cast<uint32_t>(proj.mTargetZombieID) : 0;
		bus.projSpawns[projDataId] = sp;
	}
}

void TapProjectileModify(const Board& board, uint32_t projDataId, uint8_t modifyKind, uint8_t newKind,
	uint8_t newRow, uint16_t visualFlags, float x, float y, uint32_t targetZombieDataId, uint8_t aux)
{
	if (!IsSyncV2CaptureActive()) return;
	auto& bus = TapBus();
	std::lock_guard lock(bus.mutex);
	if (bus.board != &board) bus.ClearLocked(&board);
	if (bus.projModifies.size() < 512)
	{
		bus.projModifies.push_back({
			projDataId, modifyKind, newKind, newRow, visualFlags,
			ClampQ4(x), ClampQ4(y), targetZombieDataId, aux
		});
	}
}

void TapProjectileImpact(const Board& board, uint32_t projDataId, float hitX, uint8_t vfxKind, bool keepAlive)
{
	if (!IsSyncV2CaptureActive()) return;
	auto& bus = TapBus();
	std::lock_guard lock(bus.mutex);
	if (bus.board != &board) bus.ClearLocked(&board);
	if (bus.projImpacts.size() < 1024)
	{
		bus.projImpacts.push_back({projDataId, ClampQ4(hitX), vfxKind, keepAlive});
	}
}

void TapFxEvent(const Board& board, uint8_t fxKind, uint32_t sourcePlantDataId, float x, float y,
	uint16_t param, const uint32_t* targetZombieDataIds, size_t targetCount)
{
	if (!IsSyncV2CaptureActive()) return;
	auto& bus = TapBus();
	std::lock_guard lock(bus.mutex);
	if (bus.board != &board) bus.ClearLocked(&board);
	if (bus.fxEvents.size() < 256)
	{
		TapEventBuffers::TappedFx ev{};
		ev.fxKind = fxKind;
		ev.sourcePlantDataId = sourcePlantDataId;
		ev.xQ4 = ClampQ4(x);
		ev.yQ4 = ClampQ4(y);
		ev.param = param;
		const size_t n = std::min<size_t>(targetCount, 16);
		if (targetZombieDataIds && n > 0)
			ev.targetZombieDataIds.assign(targetZombieDataIds, targetZombieDataIds + n);
		bus.fxEvents.push_back(std::move(ev));
	}
}

void TapNativeParticleSpawn(const Board& board, uint32_t particleSysId, ParticleEffect effect,
	float x, float y, int renderOrder)
{
	if (!IsSyncV2CaptureActive()) return;
	const auto cls = ClassifyParticleEffect(effect);
	if (cls != ParticleSyncClass::Burst_P0 &&
		cls != ParticleSyncClass::Burst_P1 &&
		cls != ParticleSyncClass::Burst_P2)
		return;
	auto& bus = TapBus();
	std::lock_guard lock(bus.mutex);
	if (bus.board != &board) bus.ClearLocked(&board);
	auto& bucket = cls == ParticleSyncClass::Burst_P0 ? bus.particlesP0
		: (cls == ParticleSyncClass::Burst_P1 ? bus.particlesP1 : bus.particlesP2);
	if (bucket.size() < 96)
		bucket.push_back({particleSysId, effect, x, y, renderOrder});
}

void TapBoardIceBlast(const Board& board, float x, float y)
{
	if (!IsSyncV2CaptureActive()) return;
	auto& bus = TapBus();
	std::lock_guard lock(bus.mutex);
	if (bus.board != &board) bus.ClearLocked(&board);
	if (bus.iceBlasts.size() < 16)
		bus.iceBlasts.push_back({x, y});
}

void TapBoardShake(const Board& board, int dx, int dy)
{
	if (!IsSyncV2CaptureActive()) return;
	auto& bus = TapBus();
	std::lock_guard lock(bus.mutex);
	if (bus.board != &board) bus.ClearLocked(&board);
	bus.pendingShake = {true, dx, dy};
}

void TapCcImmunityPopup(const Board& board, uint32_t zombieDataId, float x, float y, bool isTrigger)
{
	if (!IsSyncV2CaptureActive()) return;
	auto& bus = TapBus();
	std::lock_guard lock(bus.mutex);
	if (bus.board != &board) bus.ClearLocked(&board);
	if (bus.ccPopups.size() < 32)
		bus.ccPopups.push_back({zombieDataId, x, y, isTrigger});
}

void TapLightningArc(const Board& board, float x1, float y1, float x2, float y2,
	uint8_t r, uint8_t g, uint8_t b, int maxTicks, int reedChain)
{
	if (!IsSyncV2CaptureActive()) return;
	auto& bus = TapBus();
	std::lock_guard lock(bus.mutex);
	if (bus.board != &board) bus.ClearLocked(&board);
	if (bus.lightningArcs.size() < 256)
	{
		const uint16_t rg = static_cast<uint16_t>((static_cast<uint16_t>(r) << 8) | g);
		const uint16_t bt = static_cast<uint16_t>((static_cast<uint16_t>(b) << 8) | std::clamp(maxTicks, 1, 255));
		bus.lightningArcs.push_back(FxEvent{
			1, static_cast<uint16_t>(reedChain & 0xFFFF),
			ClampQ4(x1), ClampQ4(y1),
			static_cast<uint16_t>(ClampQ4(x2)),
			{static_cast<uint16_t>(ClampQ4(y2)), rg, bt}
		});
	}
}

void TapPlantAnimRestart(const Board& board, uint32_t plantDataId)
{
	if (!IsSyncV2CaptureActive()) return;
	auto& bus = TapBus();
	std::lock_guard lock(bus.mutex);
	if (bus.board != &board) bus.ClearLocked(&board);
	if (bus.plantAnimRestarts.size() < 512)
		bus.plantAnimRestarts.insert(plantDataId);
}

void TapSoundEvent(const Board& board, uint8_t soundId)
{
	if (!IsSyncV2CaptureActive()) return;
	auto& bus = TapBus();
	std::lock_guard lock(bus.mutex);
	if (bus.board != &board) bus.ClearLocked(&board);
	if (bus.sounds.size() < 64)
		bus.sounds.push_back(soundId);
}

// ---------------------------------------------------------------------------
// NetIdTable
// ---------------------------------------------------------------------------

NetIdTable::NetIdTable()
	: mInUse(65536, 0), mNetToFull(65536, 0)
{
	mSlots.reserve(1024);
}

void NetIdTable::Reset()
{
	for (auto& s : mSlots)
	{
		if (s.alive)
		{
			mInUse[s.netId] = 0;
			mNetToFull[s.netId] = 0;
			s = {};
		}
	}
}

uint16_t NetIdTable::AllocNetId()
{
	for (uint32_t tries = 0; tries < 65535; ++tries)
	{
		uint16_t candidate = mNextNetId++;
		if (candidate == 0) candidate = mNextNetId++;
		if (!mInUse[candidate])
		{
			mInUse[candidate] = 1;
			return candidate;
		}
	}
	return 0;
}

void NetIdTable::ReleaseNetId(uint16_t netId)
{
	if (netId != 0)
	{
		mInUse[netId] = 0;
		mNetToFull[netId] = 0;
	}
}

NetIdTable::AcquireResult NetIdTable::Acquire(uint32_t fullId, uint32_t visitGen)
{
	const uint16_t slotIdx = static_cast<uint16_t>(fullId & 0xFFFFu);
	if (slotIdx >= mSlots.size())
		mSlots.resize(static_cast<size_t>(slotIdx) + 64);
	auto& slot = mSlots[slotIdx];
	if (slot.alive && slot.fullId == fullId)
	{
		slot.lastSeenGen = visitGen;
		return {slot.netId, false, 0};
	}
	AcquireResult res{};
	if (slot.alive && slot.fullId != fullId)
	{
		res.replacedOldNetId = slot.netId;
		ReleaseNetId(slot.netId);
	}
	const uint16_t fresh = AllocNetId();
	slot.fullId = fullId;
	slot.netId = fresh;
	slot.lastSeenGen = visitGen;
	slot.alive = (fresh != 0);
	if (fresh != 0)
		mNetToFull[fresh] = fullId;
	res.netId = fresh;
	res.spawned = true;
	return res;
}

uint16_t NetIdTable::Lookup(uint32_t fullId) const
{
	const uint16_t slotIdx = static_cast<uint16_t>(fullId & 0xFFFFu);
	if (slotIdx < mSlots.size() && mSlots[slotIdx].alive && mSlots[slotIdx].fullId == fullId)
		return mSlots[slotIdx].netId;
	return 0;
}

uint32_t NetIdTable::LookupFullId(uint16_t netId) const
{
	return netId != 0 ? mNetToFull[netId] : 0;
}

uint16_t NetIdTable::AllocTransientNetId()
{
	for (uint32_t tries = 0; tries < 65535; ++tries)
	{
		uint16_t cand = mNextNetId++;
		if (cand == 0) cand = mNextNetId++;
		if (!mInUse[cand])
			return cand;
	}
	return 0;
}

void NetIdTable::ReleaseByNetId(uint16_t netId)
{
	if (netId == 0) return;
	const uint32_t fullId = mNetToFull[netId];
	if (fullId != 0)
	{
		const uint16_t slotIdx = static_cast<uint16_t>(fullId & 0xFFFFu);
		if (slotIdx < mSlots.size() && mSlots[slotIdx].alive && mSlots[slotIdx].netId == netId)
			mSlots[slotIdx] = {};
	}
	ReleaseNetId(netId);
}

void NetIdTable::CollectDead(uint32_t visitGen, std::vector<std::pair<uint16_t, uint32_t>>& outRemoved)
{
	outRemoved.clear();
	for (auto& slot : mSlots)
	{
		if (slot.alive && slot.lastSeenGen != visitGen)
		{
			outRemoved.emplace_back(slot.netId, slot.fullId);
			ReleaseNetId(slot.netId);
			slot = {};
		}
	}
}

// ---------------------------------------------------------------------------
// RelaySyncEncoderV2
// ---------------------------------------------------------------------------

RelaySyncEncoderV2::RelaySyncEncoderV2() = default;
RelaySyncEncoderV2::~RelaySyncEncoderV2() = default;

void RelaySyncEncoderV2::Configure(uint8_t seatIndex, bool includeCoopExt, int sampleIntervalTicks, int gopFrames)
{
	mSeatIndex = seatIndex & 0x03;
	mIncludeCoopExt = includeCoopExt;
	mSampleIntervalTicks = std::clamp(sampleIntervalTicks, 1, 20);
	mGopFrames = std::clamp(gopFrames, 2, 64);
}

void RelaySyncEncoderV2::SetSampleIntervalTicks(int ticks)
{
	mSampleIntervalTicks = std::clamp(ticks, 1, 20);
}

void RelaySyncEncoderV2::ClearAll()
{
	mPlantIds.Reset();
	mZombieIds.Reset();
	mProjIds.Reset();
	mCoinIds.Reset();
	mGridIds.Reset();
	mPlantShadow.clear();
	mZombieShadow.clear();
	mProjShadow.clear();
	mGridShadow.clear();
	mGroundFieldShadow.clear();
	mCoinTombstones.clear();
	mLootShadow.clear();
	mPickupIds.clear();
	mHasEnvShadow = false;
	mHadCustomSprites = false;
	mHadCcStates = false;
	mEnvShadow = {};
	mMowerMaskShadow.reset();
	mHasCoopShadow = false;
	mCoopShadow = {};
	mLastShockwaveTick = 0;
	mLastSoulBlastTick = 0;
	mLastLightningArcCount = 0;
	mHasSampled = false;
	mForceIFrame = true;
	mFramesSinceIFrame = 0;
}

void RelaySyncEncoderV2::ResetForNewEpoch(const Board* board)
{
	ClearAll();
	++mEpochId;
	if (mEpochId == 0) mEpochId = 1;
	mBoundBoard = board;
	mLastBackground = board ? static_cast<int>(board->mBackground) : -1;
	mLastScorePrep = board ? board->IsRelayScorePrep() : false;
	mLastStageIndex = (board && board->ActiveRelayRoom() && board->ActiveRelayRoom()->hasStage)
		? board->ActiveRelayRoom()->stage.index : -1;
	{
		auto& bus = TapBus();
		std::lock_guard lock(bus.mutex);
		bus.ClearLocked(board);
	}
}

void RelaySyncEncoderV2::ForceNextIFrame()
{
	mForceIFrame = true;
}

uint32_t RelaySyncEncoderV2::ResolveCoinDataArrayId(uint16_t netCoinId, uint64_t nowMs) const
{
	if (const auto live = mPickupIds.find(netCoinId); live != mPickupIds.end())
		return live->second;
	for (auto it = mCoinTombstones.rbegin(); it != mCoinTombstones.rend(); ++it)
	{
		if (it->netCoinId == netCoinId && nowMs <= it->expiresAtMs)
			return it->fullCoinId;
	}
	return 0;
}

void RelaySyncEncoderV2::CheckEpochBoundary(const Board& board)
{
	const int bg = static_cast<int>(board.mBackground);
	const bool scorePrep = board.IsRelayScorePrep();
	const int stageIdx = (board.ActiveRelayRoom() && board.ActiveRelayRoom()->hasStage)
		? board.ActiveRelayRoom()->stage.index : -1;
	if (mEpochId == 0 || mBoundBoard != &board || mLastBackground != bg ||
		mLastScorePrep != scorePrep || mLastStageIndex != stageIdx)
	{
		ResetForNewEpoch(&board);
	}
}

bool RelaySyncEncoderV2::CaptureSample(
	Board& board,
	uint32_t boardTick,
	bool forceSample,
	RelaySyncHeaderV2& outMeta,
	SyncFramePayloadV2& outPayload,
	uint64_t& outCaptureUs)
{
	return CaptureSampleWithCadence(board, boardTick, forceSample, mSampleIntervalTicks, outMeta, outPayload, outCaptureUs);
}

bool RelaySyncEncoderV2::CaptureSampleWithCadence(
	Board& board,
	uint32_t boardTick,
	bool forceSample,
	int effectiveIntervalTicks,
	RelaySyncHeaderV2& outMeta,
	SyncFramePayloadV2& outPayload,
	uint64_t& outCaptureUs)
{
	CheckEpochBoundary(board);
	if (!mHasSampled && mIncludeCoopExt)
		board.mCoopHotspotHistory.Clear();
	const int cadence = std::clamp(std::max(mSampleIntervalTicks, effectiveIntervalTicks), 1, 20);
	if (!forceSample && !mForceIFrame && mHasSampled &&
		static_cast<int>(boardTick - mLastSampleTick) < cadence)
	{
		return false;
	}

	const auto tStart = SteadyClock::now();
	// P2-01: proactively roll epoch_id (skipping 0) and reset frame_seq to 1 with a clean I-Frame
	// before approaching UINT32_MAX so no wrap-around ever lands inside a P-Frame chain.
	if (mFrameSeq >= FrameSeqRolloverThreshold)
	{
		ClearAll();
		++mEpochId;
		if (mEpochId == 0) mEpochId = 1;
		mFrameSeq = 0;
	}
	const bool isIFrame = mForceIFrame || !mHasSampled || (mFramesSinceIFrame >= mGopFrames);
	const uint32_t prevSeq = mFrameSeq;
	mFrameSeq = NextFrameSeq(mFrameSeq);
	const uint32_t baseSeq = isIFrame ? 0u : prevSeq;

	mLastSampleTick = boardTick;
	mHasSampled = true;
	mForceIFrame = false;
	mFramesSinceIFrame = isIFrame ? 1 : (mFramesSinceIFrame + 1);
	++mVisitGen;

	outPayload = {};
	BuildEnvHud(board, isIFrame, outPayload);
	BuildPlants(board, isIFrame, mVisitGen, outPayload);
	BuildZombies(board, isIFrame, mVisitGen, boardTick, outPayload);
	BuildProjectiles(board, isIFrame, mVisitGen, boardTick, outPayload);
	BuildLoot(board, isIFrame, mVisitGen, boardTick, outPayload);
	const uint8_t fxTier = ComputeFxTier(board, mZombieShadow.size());
	BuildGridAndFx(board, isIFrame, mVisitGen, fxTier, outPayload);
	if (mIncludeCoopExt)
		BuildCoopExt(board, isIFrame, outPayload);

	BuildCustomSprites(board, fxTier, outPayload);

	// P1-09: deterministic tiered budget trimming guaranteeing raw payload <= 32,768 B
	// and all section array counts within protocol bounds while keeping shadow tables exact.
	EnforcePayloadBudget(isIFrame, outPayload);

	// Drain tap bus after consumption
	{
		auto& bus = TapBus();
		std::lock_guard lock(bus.mutex);
		bus.ClearLocked(&board);
	}

	const uint16_t secMask = outPayload.SectionMask();
	uint8_t flags = ProtocolVersion & 0x0F;
	if (isIFrame) flags |= FlagIFrame;
	if (secMask & SecCoopExt) flags |= FlagHasCoopExt;

	outMeta = {};
	outMeta.magic[0] = MagicFrame[0];
	outMeta.magic[1] = MagicFrame[1];
	outMeta.version_flags = flags;
	outMeta.codec_and_seat = static_cast<uint8_t>((fxTier << 2) | ((mSeatIndex & 0x03) << 4));
	outMeta.raw_payload_len = 0;
	outMeta.epoch_id = mEpochId;
	outMeta.section_mask = secMask;
	outMeta.bundle_count = 0;
	outMeta.frame_seq = mFrameSeq;
	outMeta.base_seq = baseSeq;
	outMeta.board_tick = boardTick;

	outCaptureUs = static_cast<uint64_t>(
		std::chrono::duration_cast<std::chrono::microseconds>(SteadyClock::now() - tStart).count());
	return true;
}

uint8_t ComputePlantVisualFlags(Board& board, Plant& p)
{
	uint8_t f = 0;
	if (p.mSquished) f |= PlantVisualSquished;
	if (p.mEatenFlashCountdown > 0) f |= PlantVisualEatenFlash;
	if (p.caffeineTimer > 0) f |= PlantVisualCaffeine;
	if (board.IsPlantBurning(&p)) f |= PlantVisualBurning;
	if (p.mReflectedStatus.slowTicks > 0) f |= PlantVisualReflectedSlow;
	if (p.mReflectedStatus.paralysisTicks > 0) f |= PlantVisualReflectedParalyze;
	if (p.mReflectedStatus.burn.ticks > 0) f |= PlantVisualReflectedBurn;
	if (p.mIsMiniCherry) f |= PlantVisualMiniCherry;
	return f;
}

uint8_t ComputeZombieVisualFlags(const Zombie& z)
{
	uint8_t f = 0;
	const bool alive = !const_cast<Zombie&>(z).IsDeadOrDying();
	if (z.mZombiePhase == PHASE_ZOMBIE_BURNED) f |= ZombieVisualBurnedBlack;
	if (z.mZombiePhase == PHASE_ZOMBIE_MOWERED) f |= ZombieVisualMowered;
	if (z.mZombiePhase == PHASE_JACK_IN_THE_BOX_RUNNING && z.mJackRushing && alive) f |= ZombieVisualJackRushing;
	if (z.mPlantStunTimer > 0 && alive) f |= ZombieVisualPlantStunned;
	if (z.mElementReactions.mPyroPoisonDotTimer > 0 && alive) f |= ZombieVisualPyroPoisonDot;
	if (z.spikeSlowTimer > 0 && alive) f |= ZombieVisualSpikeSlow;
	if (z.kelpSlowTimer > 0 && z.mInPool && alive) f |= ZombieVisualKelpSlow;
	if (z.mThrowMotion == ZombieThrowMotion::Bouncing && z.mZombiePhase == PHASE_IMP_GETTING_THROWN)
		f |= ZombieVisualBouncingSpin;
	return f;
}

uint16_t PackSignedCoordU16(float value)
{
	const int clamped = std::clamp(static_cast<int>(std::lround(value)), -32768, 32767);
	return static_cast<uint16_t>(static_cast<int16_t>(clamped));
}

void RelaySyncEncoderV2::CaptureSameTickVerifyIFrame(Board& board, uint32_t boardTick, SyncFramePayloadV2& outPayload) const
{
	outPayload = {};

	{
		PlantsSection sec{};
		for (Plant* p : board.mPlants)
		{
			if (!p || p->mDead || !p->mVisible || p->mOnBungeeState != NOT_ON_BUNGEE) continue;
			const uint32_t fullId = static_cast<uint32_t>(board.mPlants.DataArrayGetID(p));
			const uint16_t netId = mPlantIds.Lookup(fullId);
			if (netId == 0) continue;
			const uint8_t row = ClampU8(p->mRow);
			const uint8_t col = ClampU8(p->mPlantCol);
			const uint8_t layer = ComputePlantLayer(*p);
			const uint8_t seedType = ClampU8(static_cast<int>(p->mSeedType));
			const uint8_t imitaterType = static_cast<uint8_t>(p->mImitaterType);
			const uint8_t starFlags = ComputePlantStarAndFlags(board, *p);
			const int32_t hp = p->mPlantHealth;
			const int32_t maxHp = p->mPlantMaxHealth;
			const uint16_t armor = ClampU16(p->mArmorHealth);
			const uint16_t maxArmor = ClampU16(p->mArmorMaxHealth);
			uint8_t elemType = 0;
			uint16_t elemBp = 0;
			if (auto it = board.mPlantElements.find(static_cast<PlantID>(fullId)); it != board.mPlantElements.end())
			{
				if (!(IsFireElementPlant(p->mSeedType) && it->second.slot.type == ElementType::Ice))
				{
					elemType = static_cast<uint8_t>(it->second.slot.type);
					elemBp = ClampU16(it->second.slot.gaugeBp);
				}
			}
			sec.spawns.push_back(PlantSpawn{
				netId, row, col, layer, seedType, imitaterType, starFlags,
				hp, maxHp, armor, maxArmor, ComputePlantActionTag(*p), CapturePlantClips(board, *p),
				ComputePlantVisualFlags(board, *p)
			});
			if (elemType != 0 || elemBp != 0)
			{
				PlantPatch ep{};
				ep.plant_id = netId;
				ep.dirty_bits = PlantDirtyElement;
				ep.elem_type = elemType;
				ep.elem_gauge_bp = elemBp;
				sec.patches.push_back(ep);
			}
		}
		if (!sec.spawns.empty() || !sec.patches.empty())
			outPayload.plants = std::move(sec);
	}

	{
		ZombiesSection sec{};
		std::vector<int8_t> denseTracks;
		std::vector<uint8_t> trackBitmap;
		std::vector<TrackGroupChange> nonZeroTracks;
		for (Zombie* z : board.mZombies)
		{
			if (!z || z->mDead) continue;
			const uint32_t fullId = static_cast<uint32_t>(board.mZombies.DataArrayGetID(z));
			const uint16_t netId = mZombieIds.Lookup(fullId);
			if (netId == 0) continue;
			ExtractZombieTracks(board, *z, denseTracks, trackBitmap, nonZeroTracks);
			const uint8_t kind = ClampU8(static_cast<int>(z->mZombieType));
			const uint8_t row = ClampU8(z->mRow);
			const uint8_t helmType = ClampU8(static_cast<int>(z->mHelmType));
			const uint8_t extraHelmType = ClampU8(static_cast<int>(z->mExtraHelmType));
			const uint8_t shieldType = ClampU8(static_cast<int>(z->mShieldType));
			const int32_t bodyHp = z->mBodyHealth;
			const int32_t bodyMaxHp = z->mBodyMaxHealth;
			const uint16_t helmHp = ClampU16(z->mHelmHealth);
			const uint16_t helmMaxHp = ClampU16(z->mHelmMaxHealth);
			const uint16_t extraHelmHp = ClampU16(z->mExtraHelmHealth);
			const uint16_t extraHelmMaxHp = ClampU16(z->ExtraHelmMaxHealth());
			const uint16_t shieldHp = ClampU16(z->mShieldHealth);
			const uint16_t shieldMaxHp = ClampU16(z->mShieldMaxHealth);
			const uint8_t s0Type = static_cast<uint8_t>(z->mElementSlots[0].mType);
			const uint16_t s0Bp = ClampU16(static_cast<int>(std::lround(z->mElementSlots[0].mGauge * 100.0f)));
			const uint8_t s1Type = static_cast<uint8_t>(z->mElementSlots[1].mType);
			const uint16_t s1Bp = ClampU16(static_cast<int>(std::lround(z->mElementSlots[1].mGauge * 100.0f)));
			const uint8_t dMarks = ClampU8(z->mDeathMarks);
			const auto flags = ComputeZombieStateFlags(*z);
			const uint8_t dyingFlags = static_cast<uint8_t>(
				(z->IsDeadOrDying() ? ZombieDyingFlag : 0u) |
				(!z->HasShadow() ? ZombieNoShadowFlag : 0u) |
				(z->mElectricCharred ? ZombieElectricCharFlag : 0u));
			sec.spawns.push_back(ZombieSpawn{
				netId, kind, row, ClampQ4(z->mPosX + z->GetKnockbackDrawOffset()),
				ClampQ4(z->mPosY + board.SnowSlideOffset(z)), ClampQ8(SignedZombieSpeed(*z, flags)), ClampQ4(z->mAltitude),
				flags, ClampU8(z->mCharmOwnerSeat), helmType, extraHelmType, shieldType,
				bodyHp, bodyMaxHp, helmHp, helmMaxHp, extraHelmHp, extraHelmMaxHp, shieldHp, shieldMaxHp,
				trackBitmap, nonZeroTracks, CaptureClip(board, z->mBodyReanimID, true), dyingFlags,
				ClampU8(static_cast<int>(z->mZombiePhase)), ComputeZombieVisualFlags(*z)
			});
			if (s0Type != 0 || s1Type != 0 || dMarks != 0)
			{
				ZombiePatch ep{};
				ep.zombie_id = netId;
				ep.dirty_bits = ZombieDirtyElements;
				ep.slot0_type = s0Type;
				ep.slot0_bp = s0Bp;
				ep.slot1_type = s1Type;
				ep.slot1_bp = s1Bp;
				ep.death_mark_stacks = dMarks;
				ep.state_flags = flags;
				sec.patches.push_back(std::move(ep));
			}
		}
		if (!sec.spawns.empty() || !sec.patches.empty())
			outPayload.zombies = std::move(sec);
	}

	{
		ProjEventsSection sec{};
		for (Projectile* pr : board.mProjectiles)
		{
			if (!pr || pr->mDead || !pr->mVisible) continue;
			const uint32_t fullId = static_cast<uint32_t>(board.mProjectiles.DataArrayGetID(pr));
			const uint16_t netId = mProjIds.Lookup(fullId);
			if (netId == 0) continue;
			sec.snapshots.push_back(ActiveProjSnapshot{
				netId, ClampU8(static_cast<int>(pr->mProjectileType)), ClampU8(pr->mRow),
				ClampU8(static_cast<int>(pr->mMotionType)), ComputeProjVisualFlags(*pr),
				ClampQ4(pr->mPosX), ClampQ4(pr->mPosY), ClampQ4(pr->mPosZ),
				ClampQ8(ProjectileStepX(*pr)), ClampQ8(pr->mVelY), ClampQ8(pr->mVelZ),
				boardTick - std::min(boardTick, static_cast<uint32_t>(std::max(0, pr->mProjectileAge))),
				mZombieIds.Lookup(static_cast<uint32_t>(pr->mTargetZombieID)),
				ClampQ8(pr->mAccZ * (board.mApp->mGameMode == GAMEMODE_CHALLENGE_HIGH_GRAVITY ? 32.0f : 16.0f)),
				ClampQ4(pr->mShadowY)
			});
		}
		if (!sec.snapshots.empty())
			outPayload.proj_events = std::move(sec);
	}

	{
		LootEventsSection sec{};
		for (Coin* c : board.mCoins)
		{
			if (!c || c->mDead || !c->mVisible) continue;
			const uint32_t fullId = static_cast<uint32_t>(board.mCoins.DataArrayGetID(c));
			const uint16_t netId = mCoinIds.Lookup(fullId);
			if (netId == 0) continue;
			sec.snapshots.push_back(CaptureLoot(*c, netId, boardTick));
		}
		if (!sec.snapshots.empty())
			outPayload.loot_events = std::move(sec);
	}

	{
		GridAndFxSection sec{};
		for (GridItem* gi : board.mGridItems)
		{
			if (!gi || gi->mDead) continue;
			const uint32_t fullId = static_cast<uint32_t>(board.mGridItems.DataArrayGetID(gi));
			const uint16_t netId = mGridIds.Lookup(fullId);
			if (netId == 0) continue;
			sec.grid_ops.push_back(GridOp{
				0, netId, ClampU8(static_cast<int>(gi->mGridItemType)),
				ClampU8(gi->mGridY), ClampU8(gi->mGridX), 0, 0
			});
		}
		for (const auto& f : board.mPotatoScorchFields)
		{
			if (f.mRemainingTicks <= 0 || f.mCol < 0 || f.mCol >= MAX_GRID_SIZE_X || f.mRow < 0 || f.mRow >= MAX_GRID_SIZE_Y)
				continue;
			const uint16_t gid = static_cast<uint16_t>(GridIdScorchBase + f.mRow * MAX_GRID_SIZE_X + f.mCol);
			sec.grid_ops.push_back(GridOp{0, gid, GridKindPotatoScorch, ClampU8(f.mRow), ClampU8(f.mCol), ClampU16(f.mRemainingTicks), 0});
		}
		for (const auto& f : board.mElementMistFields)
		{
			if (f.ticks <= 0 || f.col < 0 || f.col >= MAX_GRID_SIZE_X || f.row < 0 || f.row >= MAX_GRID_SIZE_Y)
				continue;
			const uint16_t gid = static_cast<uint16_t>(GridIdMistBase + f.row * MAX_GRID_SIZE_X + f.col);
			sec.grid_ops.push_back(GridOp{0, gid, GridKindElementMist, ClampU8(f.row), ClampU8(f.col), ClampU16(f.ticks), 0});
		}
		for (int row = 0; row < MAX_GRID_SIZE_Y; ++row)
		{
			for (int slot = 0; slot < Board::FriendlyIceSegmentsPerRow; ++slot)
			{
				const auto& seg = board.mFriendlyIce[row][slot];
				if (seg.timer <= 0 || seg.startX == seg.endX)
					continue;
				const auto [lo, hi] = std::minmax(seg.startX, seg.endX);
				const uint16_t gid = static_cast<uint16_t>(GridIdFriendlyIceBase + row * Board::FriendlyIceSegmentsPerRow + slot);
				const uint8_t packedCol = static_cast<uint8_t>((seg.growing ? 0x80u : 0u) |
					static_cast<uint8_t>(std::clamp(seg.timer, 1, 51)));
				sec.grid_ops.push_back(GridOp{
					0, gid, GridKindFriendlyIce, ClampU8(row), packedCol,
					PackSignedCoordU16(lo), PackSignedCoordU16(hi)
				});
			}
		}
		if (!sec.grid_ops.empty())
			outPayload.grid_and_fx = std::move(sec);
	}
}

void RelaySyncEncoderV2::BuildEnvHud(Board& board, bool isIFrame, SyncFramePayloadV2& out)
{
	EnvHudSection cur{};
	const auto* room = board.ActiveRelayRoom();

	EnvCoreData core{};
	core.sun = board.mSunMoney;
	core.wave = ClampU16(board.mCurrentWave);
	core.total_waves = ClampU16(board.mNumWaves);
	core.game_mode = board.IsRelayScoreMode() ? 1 : 0;
	core.flags = (board.IsRelayScorePrep() ? 1u : 0u)
		| (board.mPaused ? 2u : 0u)
		| (board.mScoreRushUnlocked ? 4u : 0u);
	core.progress = ClampU8(std::clamp(board.mProgressMeterWidth, 0, PROGRESS_METER_COUNTER));
	core.waves_per_flag = board.ProgressMeterHasFlags() ? ClampU8(board.GetNumWavesPerFlag()) : 0;
	core.flag_raise = ClampU8(std::clamp(board.mFlagRaiseCounter, 0, 100));
	cur.core = core;

	if (board.IsRelayScoreMode())
	{
		EnvScoreData sc{};
		if (room)
		{
			sc.team_score = room->teamPublicScore;
			sc.rush_layers = ClampU8(static_cast<int>(room->rushCapsules.size()));
			sc.rush_mult_bp = ClampU16(static_cast<int>(room->rushTotalMultBp));
			uint64_t maxRem = 0;
			for (const auto& c : room->rushCapsules)
				maxRem = std::max(maxRem, c.remainingMs);
			sc.rush_remaining_ms = static_cast<uint32_t>(std::min<uint64_t>(maxRem, UINT32_MAX));
		}
		sc.hoard_cur = ClampU16(board.mScoreHoardingCoinRemainder);
		sc.hoard_cap = 100;
		cur.score = sc;
	}

	EnvTerrainData terr{};
	terr.bg_type = ClampU8(static_cast<int>(board.mBackground));
	if (board.mSnowTicksLeft > 0 || board.mSnowFadeTicks > 0 || board.HasSnowSkating())
		terr.weather_kind |= WeatherSnow;
	if (const int alpha = board.RelayLightningDarkAlpha(); alpha >= 0)
	{
		terr.weather_kind |= WeatherLightning;
		terr.dark_alpha = ClampU8(alpha);
	}
	if (const auto fog = board.FogVisual(); fog.left > 0)
	{
		terr.weather_kind |= WeatherFog;
		terr.fog_left = ClampU8(fog.left);
		terr.fog_offset_q4 = ClampQ4(fog.offset);
		static_assert(MAX_GRID_SIZE_X == 9 && MAX_GRID_SIZE_Y == 6);
		for (int col = 0; col < MAX_GRID_SIZE_X; ++col)
			for (int row = 0; row <= MAX_GRID_SIZE_Y; ++row)
				terr.fog_alpha[col * 7 + row] = ClampU8(board.mGridCelFog[col][row]);
	}
	if (board.HasFullPool())
	{
		terr.weather_kind |= WeatherFullPool;
		const auto visuals = board.DriftwoodVisuals();
		const size_t count = std::min<size_t>(visuals.size(), 64);
		terr.driftwood.reserve(count);
		for (size_t i = 0; i < count; ++i)
		{
			const auto& v = visuals[i];
			const int16_t angleQ7 = static_cast<int16_t>(std::clamp(std::round(v.angle * 128.0f), -32768.0f, 32767.0f));
			terr.driftwood.push_back(DriftwoodEntry{
				ClampQ4(v.x), ClampQ4(v.y), angleQ7, ClampU8(v.kind), ClampU8(v.value)
			});
		}
	}
	if (const auto rain = board.AcidRainVisual(); rain.shade > 0)
	{
		terr.weather_kind |= WeatherAcidRain;
		terr.acid_shade = ClampU8(rain.shade);
		terr.acid_ticks_left = ClampU16(rain.ticksLeft);
	}
	if (board.mHasWaterwayMap || board.HasWaterwayTracks())
	{
		terr.weather_kind |= WeatherWaterway;
		for (int row = 0; row < WaterwayTracks::RowCount; ++row)
		{
			uint16_t mask = 0;
			for (int col = 0; col < MAX_GRID_SIZE_X; ++col)
				if (board.IsPoolSquare(col, row))
					mask |= static_cast<uint16_t>(1u << col);
			terr.waterway_pool_mask[static_cast<size_t>(row)] = mask;
		}
		if (board.HasWaterwayTracks())
		{
			terr.waterway_flags |= 1u;
			static_assert(WaterwayTracks::WireTrackCount == 2);
			for (size_t i = 0; i < 2; ++i)
			{
				const auto& track = board.mWaterwayTracks[i];
				terr.waterway_track_pos[i] = ClampU8(track.position);
				terr.waterway_track_owner[i] = ClampU8(track.moveOwnerSeat ? track.moveOwnerSeat : track.lockOwnerSeat);
			}
		}
	}
	const bool unifiedWeather = Weather::Enabled(board);
	const Weather::Kind weatherEnum = unifiedWeather ? Weather::Current(board) : Weather::Kind::Clear;
	if (unifiedWeather || board.HasSnowSkating())
	{
		terr.weather_kind |= WeatherSnowDetails;
		const uint8_t phaseCode = unifiedWeather ? Weather::SyncPhaseCode(board) : 0u;
		const bool precipVisualActive = !unifiedWeather || phaseCode == 0u;
		if (Weather::Precipitation(weatherEnum) || board.HasSnowSkating())
		{
			const auto snow = board.SnowVisual();
			terr.snow_frozen_pool = snow.frozenPool ? 1 : 0;
			terr.snow_phase = precipVisualActive ? ClampU16(snow.phase) : 0u;
			terr.snow_fade = precipVisualActive ? ClampU8(snow.fade) : 0u;
			terr.snow_slide_ticks = ClampU8(snow.slideTicks);
			terr.snow_slide_columns = static_cast<uint16_t>(snow.columns & 0x01ffu);
		}
		else
		{
			// Clear / Fog under unified weather: static zero snow fields prevent P-frame churn
			// and never trigger snowfall or frozen pool on replicas.
			terr.snow_frozen_pool = 0;
			terr.snow_phase = 0;
			terr.snow_fade = 0;
			terr.snow_slide_ticks = 0;
			terr.snow_slide_columns = 0;
		}
		terr.snow_slide_columns = Weather::PackSnowSlideWeatherBits(
			terr.snow_slide_columns, weatherEnum, phaseCode);
	}
	for (int row = 0; row < MAX_GRID_SIZE_Y; ++row)
	{
		if (board.mIceTimer[row] > 0)
			terr.ice_lanes.push_back(IceLaneEntry{static_cast<uint8_t>(row), ClampQ4(static_cast<float>(board.mIceMinX[row]))});
	}
	const bool allowCustomTheme = board.mApp && (board.mApp->IsRelayRoomMatch() || board.mApp->mAugmentTestActive);
	const MapTheme activeTheme = MapThemeManager::EffectiveTheme(board.mBackground, allowCustomTheme);
	if (activeTheme != MapTheme::Classic)
	{
		terr.weather_kind |= WeatherMapTheme;
		terr.map_theme = MapThemeManager::ToUint8(activeTheme);
	}
	cur.terrain = std::move(terr);

	if (board.mSeedBank)
	{
		EnvSlotsData sl{};
		sl.glove_cd_ms = ClampU16(board.mSuperGloveCooldown * 10);
		const int n = std::clamp(board.mSeedBank->mNumPackets, 0, SEEDBANK_MAX);
		sl.slot_count = static_cast<uint8_t>(n);
		const auto* cursor = board.mCursorObject.get();
		if (board.mShowShovel) sl.tools |= HudShovel;
		if (board.HasSuperGlove()) sl.tools |= HudGlove;
		if (cursor && cursor->mCursorType == CURSOR_TYPE_SHOVEL) sl.tools |= HudShovelHeld;
		if (cursor && (cursor->mCursorType == CURSOR_TYPE_GLOVE || cursor->mCursorType == CURSOR_TYPE_PLANT_FROM_GLOVE))
			sl.tools |= HudGloveHeld;
		sl.slots.reserve(static_cast<size_t>(n));
		for (int i = 0; i < n; ++i)
		{
			const auto& pkt = board.mSeedBank->mSeedPackets[i];
			SeedSlotDelta d{};
			d.slot_idx = static_cast<uint8_t>(i);
			const bool valid = IsPlantSeed(pkt.mPacketType);
			d.seed_type = static_cast<uint8_t>(valid ? pkt.mPacketType : SEED_NONE);
			d.imitater_type = static_cast<uint8_t>(pkt.mImitaterType);
			d.charges = ClampU8(pkt.mCharges);
			d.flags = (pkt.mActive ? SlotActive : 0) | (pkt.mRefreshing ? SlotRefreshing : 0)
				| (pkt.mSlotMachineJackpot ? SlotJackpot : 0);
			if (pkt.mMaxCharges == 2)
			{
				d.flags |= SlotMagazine;
				if (cursor && cursor->mCursorType == CURSOR_TYPE_PLANT_FROM_BANK && cursor->mSeedBankIndex == i)
					d.flags |= SlotHeld;
				d.slide = ClampU8(pkt.mMagazineSlideTicks);
				d.burst = ClampU8(pkt.mMagazineBurstTicks);
			}
			if (valid)
			{
				d.cost = ClampU16(pkt.PlantingCost());
				if (!board.CanTakeSunMoney(d.cost) || !pkt.PlantingRequirementsMet()) d.flags |= SlotDim;
				if (pkt.GetRelaySlotMachineBonus().slotCount > 0) d.flags |= SlotMachine;
				if (board.ChosenSlotBonusPercent(i) > 0) d.flags |= SlotChosen;
				d.stars = ClampU8(board.ActivePlantStarLevel(pkt.mPacketType));
			}
			d.cd_remaining_cs = ClampU16(pkt.mRefreshing ? std::max(0, pkt.mRefreshTime - pkt.mRefreshCounter) : 0);
			d.cd_total_cs = ClampU16(pkt.mRefreshTime);
			sl.slots.push_back(d);
		}
		cur.slots = std::move(sl);
	}

	if (room && room->hasStage && room->stage.boss.active)
	{
		const auto& b = room->stage.boss;
		EnvBossData bd{};
		bd.boss_hp = static_cast<uint32_t>(std::min<uint64_t>(b.hp, UINT32_MAX));
		bd.boss_max_hp = static_cast<uint32_t>(std::min<uint64_t>(b.maxHp, UINT32_MAX));
		bd.action_kind = ClampU8(b.action);
		bd.action_row = static_cast<int8_t>(std::clamp(b.actionRow, -128, 127));
		bd.action_col = static_cast<int8_t>(std::clamp(b.actionCol, -128, 127));
		bd.warn_mask = static_cast<uint8_t>((b.actionIsFire ? 1u : 0u) | (b.action == 1 ? 2u : 0u));
		bd.action_remaining_ms = static_cast<uint32_t>(std::min<uint64_t>(b.actionRemainingMs, UINT32_MAX));
		bd.warn_progress_bp = 0;
		cur.boss = bd;
	}

	if (isIFrame || !mHasEnvShadow)
	{
		mEnvShadow = cur;
		mHasEnvShadow = true;
		out.env_hud = std::move(cur);
		return;
	}

	EnvHudSection diff{};
	bool any = false;
	if (cur.core != mEnvShadow.core) { diff.core = cur.core; mEnvShadow.core = cur.core; any = true; }
	if (cur.score != mEnvShadow.score) { diff.score = cur.score; mEnvShadow.score = cur.score; any = true; }
	if (cur.terrain != mEnvShadow.terrain) { diff.terrain = cur.terrain; mEnvShadow.terrain = cur.terrain; any = true; }
	if (cur.slots != mEnvShadow.slots)
	{
		// Emit only dirty slots in delta P-Frames
		if (cur.slots && mEnvShadow.slots && cur.slots->slots.size() == mEnvShadow.slots->slots.size())
		{
			EnvSlotsData dsl{};
			dsl.glove_cd_ms = cur.slots->glove_cd_ms;
			dsl.slot_count = cur.slots->slot_count;
			dsl.tools = cur.slots->tools;
			for (size_t i = 0; i < cur.slots->slots.size(); ++i)
			{
				if (!(cur.slots->slots[i] == mEnvShadow.slots->slots[i]))
					dsl.slots.push_back(cur.slots->slots[i]);
			}
			diff.slots = std::move(dsl);
		}
		else
		{
			diff.slots = cur.slots;
		}
		mEnvShadow.slots = cur.slots;
		any = true;
	}
	if (cur.boss != mEnvShadow.boss) { diff.boss = cur.boss; mEnvShadow.boss = cur.boss; any = true; }
	if (any)
		out.env_hud = std::move(diff);
}

void RelaySyncEncoderV2::BuildPlants(Board& board, bool isIFrame, uint32_t visitGen, SyncFramePayloadV2& out)
{
	PlantsSection sec{};
	std::unordered_map<uint32_t, uint8_t> removeReasons;
	std::unordered_set<uint32_t> animRestarts;
	{
		auto& bus = TapBus();
		std::lock_guard lock(bus.mutex);
		if (bus.board == &board)
		{
			removeReasons = bus.plantRemoveReasons;
			animRestarts = bus.plantAnimRestarts;
		}
	}

	for (Plant* p : board.mPlants)
	{
		if (!p || p->mDead || !p->mVisible || p->mOnBungeeState != NOT_ON_BUNGEE)
			continue;
		const uint32_t fullId = static_cast<uint32_t>(board.mPlants.DataArrayGetID(p));
		if (!ValidReplicaPlant(p->mSeedType, static_cast<uint8_t>(p->mImitaterType), p->mPlantCol, p->mRow))
			continue;
		const auto acq = mPlantIds.Acquire(fullId, visitGen);
		if (acq.netId == 0)
			continue;
		if (!isIFrame && acq.replacedOldNetId != 0)
		{
			sec.removes.push_back(PlantRemove{acq.replacedOldNetId, 0});
			mPlantShadow.erase(acq.replacedOldNetId);
		}

		PlantShadow cur{};
		cur.row = ClampU8(p->mRow);
		cur.col = ClampU8(p->mPlantCol);
		cur.layer = ComputePlantLayer(*p);
		cur.seedType = ClampU8(static_cast<int>(p->mSeedType));
		cur.imitaterType = static_cast<uint8_t>(p->mImitaterType);
		cur.starAndFlags = ComputePlantStarAndFlags(board, *p);
		cur.hp = p->mPlantHealth;
		cur.maxHp = p->mPlantMaxHealth;
		cur.armor = ClampU16(p->mArmorHealth);
		cur.maxArmor = ClampU16(p->mArmorMaxHealth);
		cur.actionTag = ComputePlantActionTag(*p);
		cur.visualFlags = ComputePlantVisualFlags(board, *p);
		cur.clips = CapturePlantClips(board, *p);
		if (auto it = board.mPlantElements.find(static_cast<PlantID>(fullId)); it != board.mPlantElements.end())
		{
			if (!(IsFireElementPlant(p->mSeedType) && it->second.slot.type == ElementType::Ice))
			{
				cur.elemType = static_cast<uint8_t>(it->second.slot.type);
				cur.elemGaugeBp = ClampU16(it->second.slot.gaugeBp);
			}
		}
		const float snowOffset = board.SnowSlideOffset(p);
		const int baseGridX = board.GridToPixelX(p->mPlantCol, p->mRow);
		const int baseGridY = board.GridToPixelY(p->mPlantCol, p->mRow);
		const bool hasExplicitPos = (p->mX != 0 || p->mY != 0);
		const bool offGrid = hasExplicitPos && (p->mX != baseGridX || p->mY != baseGridY);
		if (offGrid || snowOffset != 0.0f)
		{
			const float gridX = static_cast<float>(LAWN_XMIN + p->mPlantCol * LAWN_TILE_WIDTH);
			const float gridY = static_cast<float>(LawnEnvironment::GridDrawY(p->mPlantCol, p->mRow,
				board.StageHasPool(), board.StageHasRoof()));
			const float dx = offGrid ? static_cast<float>(p->mX - baseGridX) : 0.0f;
			const float dy = offGrid ? static_cast<float>(p->mY - baseGridY) : 0.0f;
			cur.rollXQ4 = ClampQ4(gridX + dx);
			cur.rollYQ4 = ClampQ4(gridY + dy + snowOffset);
		}

		const auto previous = mPlantShadow.find(acq.netId);
		if (isIFrame || acq.spawned || previous == mPlantShadow.end() ||
			cur.row != previous->second.row || cur.col != previous->second.col ||
			cur.starAndFlags != previous->second.starAndFlags)
		{
			sec.spawns.push_back(PlantSpawn{
				acq.netId, cur.row, cur.col, cur.layer, cur.seedType, cur.imitaterType,
				cur.starAndFlags, cur.hp, cur.maxHp, cur.armor, cur.maxArmor, cur.actionTag, cur.clips,
				cur.visualFlags
			});
			if (cur.elemType != 0 || cur.elemGaugeBp != 0 || cur.rollXQ4 != 0 || cur.rollYQ4 != 0)
			{
				PlantPatch ep{};
				ep.plant_id = acq.netId;
				if (cur.elemType != 0 || cur.elemGaugeBp != 0)
				{
					ep.dirty_bits |= PlantDirtyElement;
					ep.elem_type = cur.elemType;
					ep.elem_gauge_bp = cur.elemGaugeBp;
				}
				if (cur.rollXQ4 != 0 || cur.rollYQ4 != 0)
				{
					ep.dirty_bits |= PlantDirtyRolling;
					ep.roll_x_q4 = cur.rollXQ4;
					ep.roll_y_q4 = cur.rollYQ4;
				}
				sec.patches.push_back(ep);
			}
			mPlantShadow[acq.netId] = cur;
		}
		else
		{
			auto& sh = mPlantShadow[acq.netId];
			uint8_t dirty = 0;
			if (cur.actionTag != sh.actionTag || animRestarts.contains(fullId) ||
				!std::ranges::equal(cur.clips, sh.clips, SamePlayback))
				dirty |= PlantDirtyAction;
			sh.clips = cur.clips;
			if (cur.hp != sh.hp || cur.armor != sh.armor) dirty |= PlantDirtyHealth;
			if (cur.elemType != sh.elemType || cur.elemGaugeBp != sh.elemGaugeBp) dirty |= PlantDirtyElement;
			if (cur.rollXQ4 != sh.rollXQ4 || cur.rollYQ4 != sh.rollYQ4) dirty |= PlantDirtyRolling;
			if (cur.visualFlags != sh.visualFlags) dirty |= PlantDirtyVisual;
			if (dirty != 0)
			{
				PlantPatch patch{};
				patch.plant_id = acq.netId;
				patch.dirty_bits = dirty;
				patch.action_tag = cur.actionTag;
				patch.clips = cur.clips;
				patch.hp = cur.hp;
				patch.armor = cur.armor;
				patch.elem_type = cur.elemType;
				patch.elem_gauge_bp = cur.elemGaugeBp;
				patch.roll_x_q4 = cur.rollXQ4;
				patch.roll_y_q4 = cur.rollYQ4;
				patch.visual_flags = cur.visualFlags;
				sec.patches.push_back(patch);
				sh = cur;
			}
		}
	}

	std::vector<std::pair<uint16_t, uint32_t>> dead;
	mPlantIds.CollectDead(visitGen, dead);
	for (const auto& [netId, fullId] : dead)
	{
		mPlantShadow.erase(netId);
		if (!isIFrame)
		{
			uint8_t reason = 0;
			if (auto it = removeReasons.find(fullId); it != removeReasons.end())
				reason = it->second;
			sec.removes.push_back(PlantRemove{netId, reason});
		}
	}

	if (!sec.spawns.empty() || !sec.patches.empty() || !sec.removes.empty())
		out.plants = std::move(sec);
}

void RelaySyncEncoderV2::BuildZombies(Board& board, bool isIFrame, uint32_t visitGen, uint32_t boardTick, SyncFramePayloadV2& out)
{
	ZombiesSection sec{};
	std::unordered_map<uint32_t, uint8_t> deathModes;
	{
		auto& bus = TapBus();
		std::lock_guard lock(bus.mutex);
		if (bus.board == &board)
			deathModes = bus.zombieDeathModes;
	}

	std::vector<int8_t> denseTracks;
	std::vector<uint8_t> trackBitmap;
	std::vector<TrackGroupChange> nonZeroTracks;

	// P1-09: deterministically prioritize Boss > Elite/Special > leftmost zombies when > 512.
	std::vector<Zombie*> candidates;
	for (Zombie* z : board.mZombies)
	{
		if (!z || z->mDead || !z->mVisible || z->mZombieHeight == HEIGHT_GETTING_BUNGEE_DROPPED)
			continue;
		if (const auto* st = PuppeteerSideTable::TryGet(*z); st && st->departureReady)
			continue;
		candidates.push_back(z);
	}
	auto zombiePriorityKey = [](const Zombie* z) -> std::pair<int, float> {
		int tier = 0;
		if (z->mZombieType == ZOMBIE_BOSS || z->mZombieType == ZOMBIE_PUPPETEER) tier = 3;
		else if (z->mZombieType == ZOMBIE_GARGANTUAR || z->mZombieType == ZOMBIE_REDEYE_GARGANTUAR ||
			z->mZombieType == ZOMBIE_ZAMBONI || z->mZombieType == ZOMBIE_CATAPULT ||
			z->mZombieType == ZOMBIE_FOOTBALL || z->mZombieType == ZOMBIE_JACK_IN_THE_BOX ||
			z->mZombieType == ZOMBIE_BALLOON || z->mZombieType == ZOMBIE_BUNGEE ||
			z->mZombieType == ZOMBIE_DIGGER || z->mZombieType == ZOMBIE_LADDER ||
			z->mZombieType == ZOMBIE_YETI || z->mZombieType == ZOMBIE_EXPLORER || z->mZombieType == ZOMBIE_TOMB_RAISER ||
			z->mZombieType == ZOMBIE_PUPPET ||
			z->mMindControlled || z->mEnemyHexBarrierHealth > 0)
			tier = 2;
		else if (z->mHelmHealth > 0 || z->mExtraHelmHealth > 0 || z->mShieldHealth > 0 || z->mIsBlindBox)
			tier = 1;
		return {-tier, z->mPosX};
	};
	if (candidates.size() > 512)
	{
		std::ranges::stable_sort(candidates, [&](const Zombie* a, const Zombie* b) {
			return zombiePriorityKey(a) < zombiePriorityKey(b);
		});
		candidates.resize(512);
	}
	else if (isIFrame && candidates.size() > 1)
	{
		// Keep I-frame spawns ordered highest-priority first so byte-budget trimming pops
		// the rightmost lowest-threat zombies from the back deterministically.
		std::ranges::stable_sort(candidates, [&](const Zombie* a, const Zombie* b) {
			return zombiePriorityKey(a) < zombiePriorityKey(b);
		});
	}

	for (Zombie* z : candidates)
	{
		const uint32_t fullId = static_cast<uint32_t>(board.mZombies.DataArrayGetID(z));
		const auto acq = mZombieIds.Acquire(fullId, visitGen);
		if (acq.netId == 0)
			continue;
		if (!isIFrame && acq.replacedOldNetId != 0)
		{
			sec.removes.push_back(ZombieRemove{acq.replacedOldNetId, 0});
			mZombieShadow.erase(acq.replacedOldNetId);
		}

		ExtractZombieTracks(board, *z, denseTracks, trackBitmap, nonZeroTracks);

		ZombieShadow cur{};
		cur.kind = ClampU8(static_cast<int>(z->mZombieType));
		cur.row = ClampU8(z->mRow);
		float dolphinDx = 0.0f, dolphinDy = 0.0f;
		ComputeDolphinPhaseDrawDelta(board, *z, dolphinDx, dolphinDy);
		cur.xQ4 = ClampQ4(z->mPosX + z->GetKnockbackDrawOffset() + dolphinDx);
		cur.yQ4 = ClampQ4(z->mPosY + board.SnowSlideOffset(z) + dolphinDy);
		cur.stateFlags = ComputeZombieStateFlags(*z);
		cur.clip = CaptureClip(board, z->mBodyReanimID, true);
		const bool isPuppeteerBoss = z->mZombieType == ZOMBIE_PUPPETEER && z->IsPrototypePuppeteerUnit();
		const float puppeteerLift = isPuppeteerBoss ? z->GetPrototypeStageLift() : 0.0f;
		const bool puppeteerTransit = isPuppeteerBoss && z->IsPrototypeTransit();
		cur.dyingFlags = static_cast<uint8_t>(
			(z->IsDeadOrDying() ? ZombieDyingFlag : 0u) |
			((!z->HasShadow() || puppeteerTransit || (isPuppeteerBoss && puppeteerLift <= -350.0f)) ? ZombieNoShadowFlag : 0u) |
			(z->mElectricCharred ? ZombieElectricCharFlag : 0u));
		cur.vxQ8 = ClampQ8(SignedZombieSpeed(*z, cur.stateFlags));
		cur.altQ4 = ClampQ4(isPuppeteerBoss ? (puppeteerTransit ? 900.0f : std::max(0.0f, -puppeteerLift)) : z->mAltitude);
		cur.charmOwnerSeat = z->mCharmOwnerSeat > 0 ? ClampU8(z->mCharmOwnerSeat) : 0;
		cur.helmType = ClampU8(static_cast<int>(z->mHelmType));
		cur.extraHelmType = ClampU8(static_cast<int>(z->mExtraHelmType));
		cur.shieldType = ClampU8(static_cast<int>(z->mShieldType));
		cur.bodyHp = z->mBodyHealth;
		cur.bodyMaxHp = z->mBodyMaxHealth;
		cur.helmHp = ClampU16(z->mHelmHealth);
		cur.helmMaxHp = ClampU16(z->mHelmMaxHealth);
		cur.extraHelmHp = ClampU16(z->mExtraHelmHealth);
		cur.extraHelmMaxHp = ClampU16(z->ExtraHelmMaxHealth());
		cur.shieldHp = ClampU16(z->mShieldHealth);
		cur.shieldMaxHp = ClampU16(z->mShieldMaxHealth);
		cur.slot0Type = static_cast<uint8_t>(z->mElementSlots[0].mType);
		cur.slot0Bp = ClampU16(static_cast<int>(std::lround(z->mElementSlots[0].mGauge * 100.0f)));
		cur.slot1Type = static_cast<uint8_t>(z->mElementSlots[1].mType);
		cur.slot1Bp = ClampU16(static_cast<int>(std::lround(z->mElementSlots[1].mGauge * 100.0f)));
		cur.deathMarks = ClampU8(z->mDeathMarks);
		cur.lastPosTick = boardTick;
		cur.zombiePhase = ClampU8(static_cast<int>(z->mZombiePhase));
		cur.zombieHeight = ClampU8(static_cast<int>(z->mZombieHeight));
		cur.throwMotion = static_cast<uint8_t>(z->mThrowMotion);
		cur.visualFlags = ComputeZombieVisualFlags(*z);
		cur.lastPortalX = z->mLastPortalX;
		cur.inPool = z->mInPool;
		cur.trackGroups = denseTracks;

		const auto previous = mZombieShadow.find(acq.netId);
		bool atomicHandoff = false;
		if (previous != mZombieShadow.end())
		{
			const auto& prev = previous->second;
			const float rawDxPx = std::abs(static_cast<float>(cur.xQ4 - prev.sampleX)) / 16.0f;
			const float rawDyPx = std::abs(static_cast<float>(cur.yQ4 - prev.sampleY)) / 16.0f;
			const bool clipSwitched = cur.clip.start != prev.clip.start || cur.clip.count != prev.clip.count;
			const bool poleVaultLand = prev.zombiePhase == static_cast<uint8_t>(PHASE_POLEVAULTER_IN_VAULT) &&
				cur.zombiePhase != static_cast<uint8_t>(PHASE_POLEVAULTER_IN_VAULT);
			const bool dolphinJumpLand = prev.zombiePhase == static_cast<uint8_t>(PHASE_DOLPHIN_IN_JUMP) &&
				cur.zombiePhase != static_cast<uint8_t>(PHASE_DOLPHIN_IN_JUMP);
			const bool dolphinWaterwaySnap = prev.zombiePhase == static_cast<uint8_t>(PHASE_DOLPHIN_INTO_POOL) &&
				cur.inPool != prev.inPool && rawDxPx > 20.0f;
			const bool gargGrabSnap = cur.throwMotion == static_cast<uint8_t>(ZombieThrowMotion::Grabbed) &&
				prev.throwMotion != static_cast<uint8_t>(ZombieThrowMotion::Grabbed);
			const bool throwTallNutSnap = prev.throwMotion == static_cast<uint8_t>(ZombieThrowMotion::Thrown) &&
				cur.throwMotion == static_cast<uint8_t>(ZombieThrowMotion::Landing) && rawDxPx > 24.0f;
			const bool portalTeleport = cur.lastPortalX != prev.lastPortalX ||
				(cur.row != prev.row && (rawDxPx > 32.0f || rawDyPx > 48.0f));
			const bool genericClipHandoff = clipSwitched && (rawDxPx > 40.0f || rawDyPx > 40.0f);
			atomicHandoff = poleVaultLand || dolphinJumpLand || dolphinWaterwaySnap ||
				gargGrabSnap || throwTallNutSnap || portalTeleport || genericClipHandoff;
			if (atomicHandoff)
				cur.clip.blend_ticks = 0;

			const float sampleDt = boardTick > prev.sampleTick ? static_cast<float>(boardTick - prev.sampleTick) : 0.0f;
			const float maxPlausibleStepPx = 36.0f * std::max(1.0f, sampleDt / 5.0f);
			const bool allowFiniteDiff = sampleDt > 0.0f && !atomicHandoff && cur.row == prev.row &&
				rawDxPx <= maxPlausibleStepPx && rawDyPx <= 36.0f &&
				z->mThrowMotion != ZombieThrowMotion::Grabbed &&
				z->mZombiePhase != PHASE_DOLPHIN_IN_JUMP &&
				!(cur.dyingFlags & ZombieDyingFlag) && !(cur.stateFlags & (ZombieEating | ZombieHardCC)) && ((cur.stateFlags & ZombieFreeMotion) ||
					(cur.xQ4 != prev.sampleX && !(prev.stateFlags & (ZombieHardCC | ZombieFreeMotion))));
			if (allowFiniteDiff)
			{
				// Include actual walk modifiers and slides. Never average across root-motion handoffs or teleports.
				cur.vxQ8 = ClampQ8(static_cast<float>(cur.xQ4 - prev.sampleX) / (16.0f * sampleDt));
			}
		}
		cur.sampleTick = boardTick;
		cur.sampleX = cur.xQ4;
		cur.sampleY = cur.yQ4;
		if (isIFrame || acq.spawned || previous == mZombieShadow.end() ||
			cur.row != previous->second.row || cur.kind != previous->second.kind ||
			cur.helmType != previous->second.helmType || cur.extraHelmType != previous->second.extraHelmType ||
			cur.shieldType != previous->second.shieldType || cur.altQ4 != previous->second.altQ4)
		{
			sec.spawns.push_back(ZombieSpawn{
				acq.netId, cur.kind, cur.row, cur.xQ4, cur.yQ4, cur.vxQ8, cur.altQ4,
				cur.stateFlags, cur.charmOwnerSeat, cur.helmType, cur.extraHelmType, cur.shieldType,
				cur.bodyHp, cur.bodyMaxHp, cur.helmHp, cur.helmMaxHp,
				cur.extraHelmHp, cur.extraHelmMaxHp, cur.shieldHp, cur.shieldMaxHp,
				trackBitmap, nonZeroTracks, cur.clip, cur.dyingFlags, cur.zombiePhase, cur.visualFlags
			});
			if (cur.slot0Type != 0 || cur.slot1Type != 0 || cur.deathMarks != 0)
			{
				ZombiePatch ep{};
				ep.zombie_id = acq.netId;
				ep.dirty_bits = ZombieDirtyElements;
				ep.slot0_type = cur.slot0Type;
				ep.slot0_bp = cur.slot0Bp;
				ep.slot1_type = cur.slot1Type;
				ep.slot1_bp = cur.slot1Bp;
				ep.death_mark_stacks = cur.deathMarks;
				ep.state_flags = cur.stateFlags;
				sec.patches.push_back(std::move(ep));
			}
			mZombieShadow[acq.netId] = std::move(cur);
		}
		else
		{
			auto& sh = mZombieShadow[acq.netId];
			const uint8_t prevPhase = sh.zombiePhase;
			sh.sampleTick = cur.sampleTick;
			sh.sampleX = cur.sampleX;
			sh.sampleY = cur.sampleY;
			sh.zombiePhase = cur.zombiePhase;
			sh.zombieHeight = cur.zombieHeight;
			sh.throwMotion = cur.throwMotion;
			sh.lastPortalX = cur.lastPortalX;
			sh.inPool = cur.inPool;
			uint8_t dirty = 0;
			const int32_t dt = static_cast<int32_t>(boardTick - sh.lastPosTick);
			const int32_t predXQ4 = static_cast<int32_t>(sh.xQ4) + (static_cast<int32_t>(sh.vxQ8) * dt) / 16;
			const int32_t errXQ4 = std::abs(static_cast<int32_t>(cur.xQ4) - predXQ4);
			const int32_t errYQ4 = std::abs(static_cast<int32_t>(cur.yQ4) - static_cast<int32_t>(sh.yQ4));
			const int32_t errVx = std::abs(static_cast<int32_t>(cur.vxQ8) - static_cast<int32_t>(sh.vxQ8));
			const bool knockback = (cur.stateFlags & ZombieKnockback) != 0;
			const bool transition = ((cur.stateFlags ^ sh.stateFlags) & (ZombieHardCC | ZombieFreeMotion)) != 0;
			const bool snap = atomicHandoff ||
				((cur.dyingFlags & ZombieDyingFlag) != 0 && (sh.dyingFlags & ZombieDyingFlag) == 0) ||
				(!transition && !(cur.stateFlags & ZombieFreeMotion) && (errXQ4 > 1152 || errYQ4 > 1152));
			if (atomicHandoff || cur.dyingFlags != sh.dyingFlags || !SamePlayback(cur.clip, sh.clip)) dirty |= ZombieDirtyAnim;
			sh.clip = cur.clip;
			sh.dyingFlags = cur.dyingFlags;
			if (errXQ4 >= 8 || errYQ4 >= 8 || errVx >= 4 || transition || knockback || snap)
				dirty |= ZombieDirtyPos;

			if (cur.bodyHp != sh.bodyHp || cur.helmHp != sh.helmHp ||
				cur.extraHelmHp != sh.extraHelmHp || cur.shieldHp != sh.shieldHp)
				dirty |= ZombieDirtyHealth;

			if (cur.slot0Type != sh.slot0Type || cur.slot0Bp != sh.slot0Bp ||
				cur.slot1Type != sh.slot1Type || cur.slot1Bp != sh.slot1Bp ||
				cur.deathMarks != sh.deathMarks || cur.stateFlags != sh.stateFlags)
				dirty |= ZombieDirtyElements;

			std::vector<TrackGroupChange> trackDelta;
			const size_t tCount = std::max(cur.trackGroups.size(), sh.trackGroups.size());
			for (size_t i = 0; i < tCount && trackDelta.size() < 64; ++i)
			{
				const int8_t a = i < cur.trackGroups.size() ? cur.trackGroups[i] : 0;
				const int8_t b = i < sh.trackGroups.size() ? sh.trackGroups[i] : 0;
				if (a != b)
					trackDelta.push_back(TrackGroupChange{static_cast<uint8_t>(i), a});
			}
			if (!trackDelta.empty())
				dirty |= ZombieDirtyTracks;
			if (cur.zombiePhase != prevPhase || cur.visualFlags != sh.visualFlags)
				dirty |= ZombieDirtyVisual;

			if (dirty != 0)
			{
				ZombiePatch patch{};
				patch.zombie_id = acq.netId;
				patch.dirty_bits = dirty;
				patch.clip = cur.clip;
				patch.dying = cur.dyingFlags;
				patch.zombie_phase = cur.zombiePhase;
				patch.visual_flags = cur.visualFlags;
				sh.visualFlags = cur.visualFlags;
				if (dirty & ZombieDirtyPos)
				{
					patch.pos_mode = snap ? 2 : (knockback ? 1 : 0);
					patch.x_q4 = cur.xQ4;
					patch.y_q4 = cur.yQ4;
					patch.vx_q8 = cur.vxQ8;
					sh.xQ4 = cur.xQ4;
					sh.yQ4 = cur.yQ4;
					sh.vxQ8 = cur.vxQ8;
					sh.lastPosTick = boardTick;
				}
				if (dirty & ZombieDirtyHealth)
				{
					patch.body_hp = cur.bodyHp;
					patch.helm_hp = cur.helmHp;
					patch.extra_helm_hp = cur.extraHelmHp;
					patch.shield_hp = cur.shieldHp;
					sh.bodyHp = cur.bodyHp;
					sh.helmHp = cur.helmHp;
					sh.extraHelmHp = cur.extraHelmHp;
					sh.shieldHp = cur.shieldHp;
				}
				if (dirty & ZombieDirtyElements)
				{
					patch.slot0_type = cur.slot0Type;
					patch.slot0_bp = cur.slot0Bp;
					patch.slot1_type = cur.slot1Type;
					patch.slot1_bp = cur.slot1Bp;
					patch.death_mark_stacks = cur.deathMarks;
					patch.state_flags = cur.stateFlags;
					sh.slot0Type = cur.slot0Type;
					sh.slot0Bp = cur.slot0Bp;
					sh.slot1Type = cur.slot1Type;
					sh.slot1Bp = cur.slot1Bp;
					sh.deathMarks = cur.deathMarks;
					sh.stateFlags = cur.stateFlags;
				}
				if (dirty & ZombieDirtyTracks)
				{
					patch.track_changes = std::move(trackDelta);
					sh.trackGroups = cur.trackGroups;
				}
				sec.patches.push_back(std::move(patch));
			}
		}
	}

	std::vector<std::pair<uint16_t, uint32_t>> dead;
	mZombieIds.CollectDead(visitGen, dead);
	for (const auto& [netId, fullId] : dead)
	{
		mZombieShadow.erase(netId);
		if (!isIFrame)
		{
			uint8_t mode = 0;
			if (auto it = deathModes.find(fullId); it != deathModes.end())
				mode = it->second;
			sec.removes.push_back(ZombieRemove{netId, mode});
		}
	}

	if (!sec.spawns.empty() || !sec.patches.empty() || !sec.removes.empty())
		out.zombies = std::move(sec);
}

void RelaySyncEncoderV2::BuildProjectiles(Board& board, bool isIFrame, uint32_t visitGen, uint32_t boardTick, SyncFramePayloadV2& out)
{
	ProjEventsSection sec{};
	std::unordered_map<uint32_t, TapEventBuffers::TappedProjSpawn> tapSpawns;
	std::vector<TapEventBuffers::TappedProjModify> tapMods;
	std::vector<TapEventBuffers::TappedProjImpact> tapImps;
	{
		auto& bus = TapBus();
		std::lock_guard lock(bus.mutex);
		if (bus.board == &board)
		{
			tapSpawns = bus.projSpawns;
			tapMods = bus.projModifies;
			tapImps = bus.projImpacts;
		}
	}

	// P1-09: deterministically prioritize special/piercing/lobbed/near-target projectiles when > 1024.
	std::vector<Projectile*> projCandidates;
	for (Projectile* pr : board.mProjectiles)
	{
		if (!pr || pr->mDead || !pr->mVisible)
			continue;
		projCandidates.push_back(pr);
	}
	auto projPriorityKey = [](const Projectile* pr) -> std::pair<int, float> {
		const bool special = pr->mProjectileType == PROJECTILE_COBBIG ||
			pr->mProjectileType == PROJECTILE_MELON || pr->mProjectileType == PROJECTILE_WINTERMELON ||
			pr->mProjectileType == PROJECTILE_CABBAGE || pr->mProjectileType == PROJECTILE_BUTTER ||
			pr->mProjectileType == PROJECTILE_FIREBALL || pr->mProjectileType == PROJECTILE_BLOOMERANG ||
			pr->mMotionType == MOTION_LOBBED || pr->mMotionType == MOTION_HOMING ||
			pr->mIsBigPea || pr->IsBarragePea() || pr->mIsRicochet || pr->mReturning ||
			pr->remainingPierces > 0 || pr->mIsTidalSpore || pr->mIsGoldStar || pr->mSpikedRock ||
			pr->mIsGiantMelon;
		return {special ? 0 : 1, -pr->mPosX};
	};
	if (projCandidates.size() > 1024)
	{
		std::ranges::stable_sort(projCandidates, [&](const Projectile* a, const Projectile* b) {
			return projPriorityKey(a) < projPriorityKey(b);
		});
		projCandidates.resize(1024);
	}
	else if (isIFrame && projCandidates.size() > 1)
	{
		std::ranges::stable_sort(projCandidates, [&](const Projectile* a, const Projectile* b) {
			return projPriorityKey(a) < projPriorityKey(b);
		});
	}

	for (Projectile* pr : projCandidates)
	{
		const uint32_t fullId = static_cast<uint32_t>(board.mProjectiles.DataArrayGetID(pr));
		const auto acq = mProjIds.Acquire(fullId, visitGen);
		if (acq.netId == 0)
			continue;
		if (!isIFrame && acq.replacedOldNetId != 0)
		{
			int16_t hx = 0;
			if (auto it = mProjShadow.find(acq.replacedOldNetId); it != mProjShadow.end())
				hx = it->second.xQ4;
			sec.impacts.push_back(ProjImpact{acq.replacedOldNetId, hx, 0});
			mProjShadow.erase(acq.replacedOldNetId);
		}

		const uint8_t kind = ClampU8(static_cast<int>(pr->mProjectileType));
		const uint8_t row = ClampU8(pr->mRow);
		const uint8_t motion = ClampU8(static_cast<int>(pr->mMotionType));
		const uint16_t vflags = ComputeProjVisualFlags(*pr);
		const int16_t xQ4 = ClampQ4(pr->mPosX);
		const int16_t yQ4 = ClampQ4(pr->mPosY);
		const int16_t zQ4 = ClampQ4(pr->mPosZ);
		float velX = 0.0f, velY = 0.0f, velZ = 0.0f;
		ProjectileVelocity(*pr, &board, velX, velY, velZ);
		const int16_t vxQ8 = ClampQ8(velX);
		const int16_t vyQ8 = ClampQ8(velY);
		const int16_t vzQ8 = ClampQ8(velZ);
		const uint16_t targetNetId = pr->mTargetZombieID != ZOMBIEID_NULL
			? mZombieIds.Lookup(static_cast<uint32_t>(pr->mTargetZombieID)) : 0;

		const auto prevIt = mProjShadow.find(acq.netId);
		bool resnapshot = isIFrame || acq.spawned || prevIt == mProjShadow.end();
		if (!resnapshot)
		{
			const auto& sh = prevIt->second;
			const bool starBounce = motion == MOTION_STAR &&
				(std::abs(vxQ8 - sh.vxQ8) >= 32 || std::abs(vyQ8 - sh.vyQ8) >= 32);
			const bool bloomerangCurve = kind == PROJECTILE_BLOOMERANG &&
				(sh.returning != pr->mReturning || std::abs(vxQ8 - sh.vxQ8) >= 64);
			const bool cobPhaseShift = (vflags & ProjCobArtillery) != 0 &&
				(sh.row != row || (sh.vzQ8 < 0 && vzQ8 > 0) || std::abs(xQ4 - sh.xQ4) > 256);
			const bool homingSync = (motion == MOTION_HOMING || (vflags & ProjRicochet) != 0) &&
				(sh.targetNetId != targetNetId || std::abs(vxQ8 - sh.vxQ8) >= 64 || std::abs(vyQ8 - sh.vyQ8) >= 64);
			resnapshot = starBounce || bloomerangCurve || cobPhaseShift || homingSync;
		}

		if (resnapshot)
		{
			sec.snapshots.push_back(ActiveProjSnapshot{
				acq.netId, kind, row, motion, vflags, xQ4, yQ4, zQ4, vxQ8, vyQ8, vzQ8,
				boardTick - std::min(boardTick, static_cast<uint32_t>(std::max(0, pr->mProjectileAge))), targetNetId,
				ClampQ8(pr->mAccZ * (board.mApp->mGameMode == GAMEMODE_CHALLENGE_HIGH_GRAVITY ? 32.0f : 16.0f)),
				ClampQ4(pr->mShadowY)
			});
			mProjShadow[acq.netId] = ProjShadow{kind, row, motion, vflags, targetNetId, xQ4, yQ4, zQ4, vxQ8, vyQ8, vzQ8, pr->mPortalTeleports, pr->mReturning};
		}
		else
		{
			auto& sh = prevIt->second;
			if (sh.kind != kind || sh.row != row || sh.visualFlags != vflags ||
				sh.targetNetId != targetNetId || sh.returning != pr->mReturning ||
				sh.portalTeleports != pr->mPortalTeleports)
			{
				uint8_t modKind = 1;
				if (sh.portalTeleports != pr->mPortalTeleports) modKind = 2;
				else if (sh.returning != pr->mReturning) modKind = 3;
				else if (sh.targetNetId != targetNetId) modKind = 4;
				sec.modifies.push_back(ProjModify{
					acq.netId, modKind, kind, row, vflags, xQ4, yQ4, targetNetId, pr->mPortalTeleports
				});
			}
			sh = ProjShadow{kind, row, motion, vflags, targetNetId, xQ4, yQ4, zQ4, vxQ8, vyQ8, vzQ8, pr->mPortalTeleports, pr->mReturning};
		}
	}

	// Emit piercing (keepAlive=true) impacts from 100 Hz tap on still-live projectiles
	if (!isIFrame)
	{
		for (const auto& imp : tapImps)
		{
			if (!imp.keepAlive) continue;
			if (const uint16_t netId = mProjIds.Lookup(imp.projDataId); netId != 0 && sec.impacts.size() < 1024)
			{
				sec.impacts.push_back(ProjImpact{netId, imp.hitXQ4, static_cast<uint8_t>(0x80u | (imp.vfxKind & 0x7Fu))});
			}
		}
		for (const auto& mod : tapMods)
		{
			if (const uint16_t netId = mProjIds.Lookup(mod.projDataId); netId != 0 && sec.modifies.size() < 512)
			{
				const uint16_t targetNet = mod.targetZombieDataId ? mZombieIds.Lookup(mod.targetZombieDataId) : 0;
				sec.modifies.push_back(ProjModify{
					netId, mod.modifyKind, mod.newKind, mod.newRow, mod.visualFlags,
					mod.xQ4, mod.yQ4, targetNet, mod.aux
				});
			}
		}
	}

	std::vector<std::pair<uint16_t, uint32_t>> dead;
	mProjIds.CollectDead(visitGen, dead);
	std::unordered_map<uint32_t, uint16_t> deadByFullId;
	for (const auto& [netId, fullId] : dead)
	{
		deadByFullId[fullId] = netId;
		int16_t hx = 0;
		if (auto it = mProjShadow.find(netId); it != mProjShadow.end())
		{
			hx = it->second.xQ4;
			mProjShadow.erase(it);
		}
		if (!isIFrame)
		{
			uint8_t vfx = 0;
			for (const auto& imp : tapImps)
			{
				if (imp.projDataId == fullId && !imp.keepAlive)
				{
					hx = imp.hitXQ4;
					vfx = imp.vfxKind & 0x7Fu;
					break;
				}
			}
			sec.impacts.push_back(ProjImpact{netId, hx, vfx});
		}
	}

	if (!isIFrame && !tapSpawns.empty())
	{
		for (const auto& imp : tapImps)
		{
			if (imp.keepAlive) continue;
			if (mProjIds.Lookup(imp.projDataId) != 0 || deadByFullId.contains(imp.projDataId))
				continue;
			auto spIt = tapSpawns.find(imp.projDataId);
			if (spIt == tapSpawns.end() || sec.spawns.size() >= 512 || sec.impacts.size() >= 1024)
				continue;
			const uint16_t transientId = mProjIds.AllocTransientNetId();
			if (transientId == 0) continue;
			const auto& sp = spIt->second;
			const uint16_t targetNet = sp.targetZombieDataId ? mZombieIds.Lookup(sp.targetZombieDataId) : 0;
			sec.spawns.push_back(ProjSpawn{
				transientId, sp.kind, sp.row, sp.motion, sp.visualFlags,
				sp.xQ4, sp.yQ4, sp.vxQ8, sp.vyQ8, sp.vzQ8, sp.spawnTick, targetNet
			});
			sec.impacts.push_back(ProjImpact{transientId, imp.hitXQ4, static_cast<uint8_t>(imp.vfxKind & 0x7Fu)});
			tapSpawns.erase(spIt);
		}
	}

	if (!sec.snapshots.empty() || !sec.spawns.empty() || !sec.modifies.empty() || !sec.impacts.empty())
		out.proj_events = std::move(sec);
}

void RelaySyncEncoderV2::BuildLoot(Board& board, bool isIFrame, uint32_t visitGen, uint32_t boardTick, SyncFramePayloadV2& out)
{
	const auto nowMs = SDL_GetTicks();
	const auto retire = [&](uint16_t netId) {
		mLootShadow.erase(netId);
		if (auto old = mPickupIds.extract(netId); !old.empty())
		{
			mCoinTombstones.push_back({netId, old.mapped(), nowMs + 600});
			if (mCoinTombstones.size() > 512) mCoinTombstones.pop_front();
		}
	};
	while (!mCoinTombstones.empty() && nowMs > mCoinTombstones.front().expiresAtMs)
		mCoinTombstones.pop_front();

	LootEventsSection sec{};
	std::vector<Coin*> coinCandidates;
	for (Coin* c : board.mCoins)
	{
		if (!c || c->mDead || !c->mVisible)
			continue;
		coinCandidates.push_back(c);
	}
	if (coinCandidates.size() > 512)
	{
		std::ranges::stable_sort(coinCandidates, [](const Coin* a, const Coin* b) {
			return static_cast<int>(a->mVisualOnlyNoCredit) < static_cast<int>(b->mVisualOnlyNoCredit);
		});
		coinCandidates.resize(512);
	}
	for (Coin* c : coinCandidates)
	{
		const uint32_t fullId = static_cast<uint32_t>(board.mCoins.DataArrayGetID(c));
		const auto acq = mCoinIds.Acquire(fullId, visitGen);
		if (acq.replacedOldNetId) retire(acq.replacedOldNetId);
		if (acq.netId == 0)
			continue;
		if (!c->mVisualOnlyNoCredit && (c->IsSun() || c->IsMoney() || c->mType == COIN_USABLE_SEED_PACKET))
			mPickupIds[acq.netId] = fullId;
		if (!isIFrame && acq.replacedOldNetId != 0)
		{
			sec.gones.push_back(LootGone{acq.replacedOldNetId, 0});
		}

		const auto item = CaptureLoot(*c, acq.netId, boardTick);
		if (isIFrame)
			sec.snapshots.push_back(item);
		else if (acq.spawned || mLootShadow[acq.netId] != item)
			sec.spawns.push_back(item); // upsert moving, collecting and fading loot
		mLootShadow[acq.netId] = item;
	}

	std::vector<std::pair<uint16_t, uint32_t>> dead;
	mCoinIds.CollectDead(visitGen, dead);
	for (const auto& item : dead)
	{
		const auto netId = item.first;
		retire(netId);
		if (!isIFrame)
			sec.gones.push_back(LootGone{netId, 1});
	}

	if (!sec.snapshots.empty() || !sec.spawns.empty() || !sec.gones.empty())
		out.loot_events = std::move(sec);
}

void RelaySyncEncoderV2::BuildGridAndFx(Board& board, bool isIFrame, uint32_t visitGen, uint8_t fxTier, SyncFramePayloadV2& out)
{
	GridAndFxSection sec{};

	uint8_t mowerMask = 0;
	for (const LawnMower* m : board.mLawnMowers)
	{
		if (m && !m->mDead && m->mVisible && m->mMowerState == LawnMowerState::MOWER_READY && m->mRow >= 0 && m->mRow < 7)
			mowerMask |= static_cast<uint8_t>(1u << m->mRow);
	}
	if (isIFrame || !mMowerMaskShadow || *mMowerMaskShadow != mowerMask)
	{
		sec.mower_mask = mowerMask;
		mMowerMaskShadow = mowerMask;
	}

	for (GridItem* g : board.mGridItems)
	{
		if (!g || g->mDead)
			continue;
		const uint32_t fullId = static_cast<uint32_t>(board.mGridItems.DataArrayGetID(g));
		const auto acq = mGridIds.Acquire(fullId, visitGen);
		if (acq.netId == 0)
			continue;
		if (!isIFrame && acq.replacedOldNetId != 0)
		{
			sec.grid_ops.push_back(GridOp{1, acq.replacedOldNetId, 0, 0, 0, 0, 0});
			mGridShadow.erase(acq.replacedOldNetId);
		}
		uint16_t gridHp = ClampU16(g->mGridItemCounter);
		uint16_t gridAux = ClampU16(static_cast<int>(g->mGridItemState));
		if (g->mGridItemType == GRIDITEM_VASE_DROP)
		{
			gridHp = g->mGridItemReanimID != ReanimationID::REANIMATIONID_NULL
				? ClampU16(g->mGridItemCounter + 1000) : 0;
		}
		else if (g->mGridItemType == GRIDITEM_GRAVESTONE && g->IsDestructibleGraveStone())
		{
			const uint8_t wireVariant = g->mGraveStone.mVariant == GRAVE_VARIANT_ANCIENT_EGYPT
				? GridGraveWireEgyptDestructible : 0u;
			gridAux = EncodeDestructibleGraveAux(
				wireVariant,
				g->GetGraveStoneDamageStage(),
				g->mGridItemCounter,
				g->mGraveStone.mHitFlashTicks > 0);
			gridHp = EncodeDestructibleGraveHpBp(g->mGraveStone.mHp, g->mGraveStone.mMaxHp);
		}
		else if (g->mGridItemType == GRIDITEM_GROUND_ARMOR)
		{
			const auto& a = g->mGroundArmor;
			const uint16_t innerType = a.mHelmHp[0] > 0 ? (static_cast<uint16_t>(a.mHelmType[0]) & 0xFu) : 0u;
			const uint16_t innerDmg = a.mHelmHp[0] > 0
				? (static_cast<uint16_t>(GridItem::GroundArmorDamageIndex(a.mHelmHp[0], a.mHelmMaxHp[0])) & 0x3u) : 0u;
			const uint16_t outerType = a.mHelmHp[1] > 0 ? (static_cast<uint16_t>(a.mHelmType[1]) & 0xFu) : 0u;
			const uint16_t outerDmg = a.mHelmHp[1] > 0
				? (static_cast<uint16_t>(GridItem::GroundArmorDamageIndex(a.mHelmHp[1], a.mHelmMaxHp[1])) & 0x3u) : 0u;
			const uint16_t shieldType = a.mShieldHp > 0 ? (static_cast<uint16_t>(a.mShieldType) & 0x3u) : 0u;
			const uint16_t shieldDmg = a.mShieldHp > 0
				? (static_cast<uint16_t>(GridItem::GroundArmorDamageIndex(a.mShieldHp, a.mShieldMaxHp)) & 0x3u) : 0u;
			gridAux = static_cast<uint16_t>(
				innerType | (innerDmg << 4) | (outerType << 6) | (outerDmg << 10) |
				(shieldType << 12) | (shieldDmg << 14));
			gridHp = static_cast<uint16_t>((a.mIsSinking ? 1u : 0u) | (a.mHitFlashTicks > 0 ? 2u : 0u));
		}
		GridShadow cur{
			ClampU8(static_cast<int>(g->mGridItemType)),
			ClampU8(g->mGridY),
			ClampU8(g->mGridX),
			gridHp,
			gridAux
		};
		auto it = mGridShadow.find(acq.netId);
		if (isIFrame || acq.spawned || it == mGridShadow.end() ||
			it->second.kind != cur.kind || it->second.row != cur.row || it->second.col != cur.col ||
			it->second.hp != cur.hp || it->second.aux != cur.aux)
		{
			if (sec.grid_ops.size() < 256)
				sec.grid_ops.push_back(GridOp{0, acq.netId, cur.kind, cur.row, cur.col, cur.hp, cur.aux});
			mGridShadow[acq.netId] = cur;
		}
	}

	std::vector<std::pair<uint16_t, uint32_t>> dead;
	mGridIds.CollectDead(visitGen, dead);
	for (const auto& [netId, fullId] : dead)
	{
		(void)fullId;
		mGridShadow.erase(netId);
		if (!isIFrame && sec.grid_ops.size() < 256)
			sec.grid_ops.push_back(GridOp{1, netId, 0, 0, 0, 0, 0});
	}

	// Continuous board ground fields (zero wire-change via GridOp::kind 100/101/102).
	{
		std::unordered_map<uint16_t, GridShadow> curFields;
		for (const auto& f : board.mPotatoScorchFields)
		{
			if (f.mRemainingTicks <= 0 || f.mCol < 0 || f.mCol >= MAX_GRID_SIZE_X || f.mRow < 0 || f.mRow >= MAX_GRID_SIZE_Y)
				continue;
			const uint16_t gid = static_cast<uint16_t>(GridIdScorchBase + f.mRow * MAX_GRID_SIZE_X + f.mCol);
			uint16_t hp = ClampU16(f.mRemainingTicks);
			if (auto prev = mGroundFieldShadow.find(gid); prev != mGroundFieldShadow.end() &&
				prev->second.kind == GridKindPotatoScorch && prev->second.hp > 60 && hp > 60)
			{
				hp = prev->second.hp;
			}
			curFields[gid] = GridShadow{GridKindPotatoScorch, ClampU8(f.mRow), ClampU8(f.mCol), hp, 0};
		}
		for (const auto& f : board.mElementMistFields)
		{
			if (f.ticks <= 0 || f.col < 0 || f.col >= MAX_GRID_SIZE_X || f.row < 0 || f.row >= MAX_GRID_SIZE_Y)
				continue;
			const uint16_t gid = static_cast<uint16_t>(GridIdMistBase + f.row * MAX_GRID_SIZE_X + f.col);
			uint16_t hp = ClampU16(f.ticks);
			if (auto prev = mGroundFieldShadow.find(gid); prev != mGroundFieldShadow.end() &&
				prev->second.kind == GridKindElementMist && prev->second.hp > 42 && hp > 42)
			{
				hp = prev->second.hp;
			}
			curFields[gid] = GridShadow{GridKindElementMist, ClampU8(f.row), ClampU8(f.col), hp, 0};
		}
		for (int row = 0; row < MAX_GRID_SIZE_Y; ++row)
		{
			for (int slot = 0; slot < Board::FriendlyIceSegmentsPerRow; ++slot)
			{
				const auto& seg = board.mFriendlyIce[row][slot];
				if (seg.timer <= 0 || seg.startX == seg.endX)
					continue;
				const auto [lo, hi] = std::minmax(seg.startX, seg.endX);
				const uint16_t gid = static_cast<uint16_t>(GridIdFriendlyIceBase + row * Board::FriendlyIceSegmentsPerRow + slot);
				uint8_t packedCol = static_cast<uint8_t>((seg.growing ? 0x80u : 0u) |
					static_cast<uint8_t>(std::clamp(seg.timer, 1, 51)));
				const uint16_t startX = PackSignedCoordU16(lo);
				const uint16_t endX = PackSignedCoordU16(hi);
				if (auto prev = mGroundFieldShadow.find(gid); prev != mGroundFieldShadow.end() &&
					prev->second.kind == GridKindFriendlyIce &&
					prev->second.hp == startX && prev->second.aux == endX &&
					(prev->second.col & 0x80u) == (packedCol & 0x80u) &&
					(prev->second.col & 0x7Fu) >= 51u && (packedCol & 0x7Fu) >= 51u)
				{
					packedCol = prev->second.col;
				}
				curFields[gid] = GridShadow{GridKindFriendlyIce, ClampU8(row), packedCol, startX, endX};
			}
		}
		for (const auto& [gid, cur] : curFields)
		{
			auto prev = mGroundFieldShadow.find(gid);
			if (isIFrame || prev == mGroundFieldShadow.end() ||
				prev->second.kind != cur.kind || prev->second.row != cur.row || prev->second.col != cur.col ||
				prev->second.hp != cur.hp || prev->second.aux != cur.aux)
			{
				if (sec.grid_ops.size() < 256)
					sec.grid_ops.push_back(GridOp{0, gid, cur.kind, cur.row, cur.col, cur.hp, cur.aux});
			}
		}
		if (!isIFrame)
		{
			for (const auto& [gid, old] : mGroundFieldShadow)
			{
				(void)old;
				if (!curFields.contains(gid) && sec.grid_ops.size() < 256)
					sec.grid_ops.push_back(GridOp{1, gid, 0, 0, 0, 0, 0});
			}
		}
		mGroundFieldShadow = std::move(curFields);
	}

	for (const auto& v : EgyptSandstormSystem::Snapshot(board))
	{
		if (sec.fx_events.size() >= 256) break;
		const uint16_t source = v.id == ZOMBIEID_NULL ? 0 : mZombieIds.Lookup(static_cast<uint32_t>(v.id));
		const auto param = static_cast<uint16_t>((std::clamp(v.remaining, 1, 2047) << 5) | (v.row << 2) | v.phase);
		sec.fx_events.push_back({FxKindEgyptSandstorm, source, ClampQ4(v.x), ClampQ4(v.y), param, {}});
	}

	// Capture newly spawned Lightning Reed arcs (via 100 Hz tap), Pea Shockwaves, and Soul Blasts
	for (const auto& sw : board.mPeaShockwaves)
	{
		if (sw.startTick > mLastShockwaveTick && sec.fx_events.size() < 256)
		{
			const uint16_t rg = static_cast<uint16_t>((ClampU8(sw.color.mRed) << 8) | ClampU8(sw.color.mGreen));
			const uint16_t b = static_cast<uint16_t>((ClampU8(sw.color.mBlue) << 8) | 255u);
			sec.fx_events.push_back(FxEvent{2, 0, ClampQ4(static_cast<float>(sw.x)), ClampQ4(static_cast<float>(sw.y)),
				static_cast<uint16_t>(sw.radius), {rg, b}});
			mLastShockwaveTick = std::max(mLastShockwaveTick, sw.startTick);
		}
	}
	for (const auto& sb : board.mSoulBlastVisuals)
	{
		if (sb.tick > mLastSoulBlastTick && sec.fx_events.size() < 256)
		{
			sec.fx_events.push_back(FxEvent{3, 0, ClampQ4(sb.x), ClampQ4(sb.y), 0, {}});
			mLastSoulBlastTick = std::max(mLastSoulBlastTick, sb.tick);
		}
	}

	// Merge 100 Hz tapped Lightning arcs, FX, native particles, board transients & sounds
	bool hadTappedArcs = false;
	{
		auto& bus = TapBus();
		std::lock_guard lock(bus.mutex);
		if (bus.board == &board)
		{
			hadTappedArcs = !bus.lightningArcs.empty();
			for (const auto& arc : bus.lightningArcs)
			{
				if (sec.fx_events.size() >= 256) break;
				sec.fx_events.push_back(arc);
			}
			for (const auto& ev : bus.fxEvents)
			{
				if (sec.fx_events.size() >= 256) break;
				FxEvent outEv{};
				outEv.fx_kind = ev.fxKind;
				outEv.source_id = ev.sourcePlantDataId ? mPlantIds.Lookup(ev.sourcePlantDataId) : 0;
				outEv.x_q4 = ev.xQ4;
				outEv.y_q4 = ev.yQ4;
				outEv.param = ev.param;
				for (uint32_t zid : ev.targetZombieDataIds)
				{
					if (const uint16_t zn = mZombieIds.Lookup(zid); zn != 0)
						outEv.targets.push_back(zn);
				}
				sec.fx_events.push_back(std::move(outEv));
			}

			auto classifyLayerBucket = [](int renderOrder) -> uint8_t {
				if (renderOrder == 0)
					return ParticleLayerTop;
				if (renderOrder < RENDER_LAYER_LAWN)
					return ParticleLayerGround;
				if (renderOrder >= RENDER_LAYER_FOG)
					return ParticleLayerAboveFog;
				if (renderOrder >= RENDER_LAYER_TOP)
					return ParticleLayerTop;
				return static_cast<uint8_t>(std::clamp((renderOrder - RENDER_LAYER_LAWN) / RENDER_LAYER_ROW_OFFSET, 0, 5));
			};
			auto emitParticles = [&](const std::vector<TapEventBuffers::TappedParticle>& src, size_t maxEmit) {
				size_t emitted = 0;
				for (const auto& ev : src)
				{
					if (emitted >= maxEmit || sec.fx_events.size() >= 256)
						break;
					float px = ev.x;
					float py = ev.y;
					int renderOrder = ev.renderOrder;
					uint8_t imgId = 0;
					Color col = Color::White;
					float scale = 1.0f;
					if (board.mApp && board.mApp->mEffectSystem && board.mApp->mEffectSystem->mParticleHolder &&
						ev.particleSysId != 0)
					{
						if (auto* sys = board.mApp->ParticleTryToGet(static_cast<ParticleSystemID>(ev.particleSysId));
							sys && !sys->mDead)
						{
							if (sys->mIsAttachment && ClassifyParticleEffect(ev.effect) == ParticleSyncClass::ReplicaDerived)
								continue;
							renderOrder = sys->mRenderOrder;
							if (auto* head = sys->mEmitterList.GetHead())
							{
								if (auto* em = sys->mParticleHolder->mEmitters.DataArrayTryToGet(static_cast<unsigned int>(head->mValue)))
								{
									px = em->mSystemCenter.x;
									py = em->mSystemCenter.y;
									if (em->mImageOverride)
										imgId = RelaySpectatorView::OverrideImageId(em->mImageOverride);
									col = em->mColorOverride;
									scale = em->mScaleOverride;
								}
							}
						}
					}
					const uint8_t bucket = classifyLayerBucket(renderOrder);
					FxEvent outEv{};
					outEv.fx_kind = FxKindNativeParticle;
					outEv.source_id = 0;
					outEv.x_q4 = ClampQ4(px);
					outEv.y_q4 = ClampQ4(py);
					outEv.param = static_cast<uint16_t>((static_cast<uint16_t>(ev.effect) & 0xFFu) |
						(static_cast<uint16_t>(bucket) << 8));
					const bool hasOverride = imgId != 0 || col != Color::White || std::abs(scale - 1.0f) > 0.01f;
					if (hasOverride)
					{
						const uint16_t rg = static_cast<uint16_t>((ClampU8(col.mRed) << 8) | ClampU8(col.mGreen));
						const uint16_t ba = static_cast<uint16_t>((ClampU8(col.mBlue) << 8) | ClampU8(col.mAlpha));
						outEv.targets = {
							static_cast<uint16_t>(imgId),
							rg,
							ba,
							static_cast<uint16_t>(std::clamp(static_cast<int>(std::lround(scale * 256.0f)), 1, 65535))
						};
					}
					sec.fx_events.push_back(std::move(outEv));
					++emitted;
				}
			};
			// Priority-tiered particle emission: P0 always emitted first, P1 at fxTier<=1, P2 at fxTier==0.
			emitParticles(bus.particlesP0, fxTier >= 2 ? 24u : 48u);
			if (fxTier <= 1)
				emitParticles(bus.particlesP1, 24u);
			if (fxTier == 0)
				emitParticles(bus.particlesP2, 24u);

			// Board transient visuals: IceBlast & ShakeBoard
			for (const auto& ib : bus.iceBlasts)
			{
				if (sec.fx_events.size() >= 256) break;
				sec.fx_events.push_back(FxEvent{FxKindBoardTransient, 0, ClampQ4(ib.x), ClampQ4(ib.y),
					BoardTransientIceBlast, {}});
			}
			if (bus.pendingShake.active && sec.fx_events.size() < 256)
			{
				sec.fx_events.push_back(FxEvent{FxKindBoardTransient, 0,
					ClampQ4(static_cast<float>(bus.pendingShake.dx)),
					ClampQ4(static_cast<float>(bus.pendingShake.dy)),
					BoardTransientShake, {}});
			}
			for (const auto& pop : bus.ccPopups)
			{
				if (sec.fx_events.size() >= 256) break;
				const uint16_t zNetId = pop.zombieDataId != 0 ? mZombieIds.Lookup(pop.zombieDataId) : 0u;
				sec.fx_events.push_back(FxEvent{
					FxKindBoardTransient, zNetId,
					ClampQ4(pop.x), ClampQ4(pop.y),
					pop.isTrigger ? BoardTransientCcPopupTrigger : BoardTransientCcPopupBlocked,
					{}
				});
			}

			sec.sounds = bus.sounds;
		}
	}
	// Zombie CC Immunity active/warning/burst states (zero protocol bump via FxKindBoardTransient subType=3).
	static_assert(sizeof(FxEvent::param) == 2, "FxEvent::param must remain u16 on wire");
	static_assert(ZombieCcImmunitySideTable::State::TriggerBurstMaxTicks <= BoardTransientCcBurstMaxTicks,
		"TriggerBurstMaxTicks must fit in 6-bit CC state burst field");
	bool curHasCcStates = false;
	if (ZombieCcImmunitySideTable::IsSystemEnabled(&board))
	{
		const auto cfg = ActiveGameConfig::ZombieCcImmunity();
		for (Zombie* z : board.mZombies)
		{
			if (!z || z->mDead || !z->mVisible || z->IsDeadOrDying() || !z->IsOnBoard() ||
				z->mMindControlled || z->mZombieType == ZombieType::ZOMBIE_BOSS ||
				z->mZombieHeight == ZombieHeight::HEIGHT_GETTING_BUNGEE_DROPPED ||
				z->mBodyHealth <= 0 || z->mBodyMaxHealth <= 0 ||
				ZombieCcImmunitySideTable::IsExempt(*z))
				continue;
			const auto* st = ZombieCcImmunitySideTable::TryGet(*z);
			if (!st)
				continue;
			const uint32_t fullId = static_cast<uint32_t>(board.mZombies.DataArrayGetID(z));
			const uint16_t netId = mZombieIds.Lookup(fullId);
			if (netId == 0 || sec.fx_events.size() >= 256)
				continue;

			uint8_t mode = 0;
			int16_t valX = 0;
			int16_t valY = 0;
			if (st->immuneTicks > 0)
			{
				mode = BoardTransientCcModeImmune;
				valX = static_cast<int16_t>(std::clamp(st->immuneTicks, 1, 32767));
				valY = static_cast<int16_t>(std::clamp(std::max(1, st->immuneDurationTicks), 1, 32767));
			}
			else if (st->accumSec > 0.0)
			{
				const double triggerSec = z->IsEliteOrGiant() ? cfg.eliteTriggerSec : cfg.normalTriggerSec;
				const double ratio = st->accumSec / std::max(0.1, triggerSec);
				if (ratio >= cfg.warningThresholdRatio)
				{
					mode = BoardTransientCcModeWarning;
					valX = static_cast<int16_t>(std::clamp(static_cast<int>(std::lround(ratio * 10000.0)), 1, 10000));
				}
			}
			if (mode == 0 && st->triggerBurstTicks > 0)
				mode = BoardTransientCcModeBurstOnly;
			if (mode == 0)
				continue;

			sec.fx_events.push_back(FxEvent{
				FxKindBoardTransient, netId, valX, valY,
				EncodeBoardTransientCcStateParam(mode, st->triggerBurstTicks), {}
			});
			curHasCcStates = true;
		}
	}
	const bool ccCleared = mHadCcStates && !curHasCcStates;
	mHadCcStates = curHasCcStates;
	// Fallback for direct mLightningArcs pushes when tap capture is inactive (e.g. headless unit fixtures):
	// only emit brand-new arcs (timer == maxTimer) past the previous watermark so shrinking never re-emits old arcs.
	if (!hadTappedArcs && !IsSyncV2CaptureActive())
	{
		if (mLastLightningArcCount > board.mLightningArcs.size())
			mLastLightningArcCount = 0;
		for (size_t i = mLastLightningArcCount; i < board.mLightningArcs.size() && sec.fx_events.size() < 256; ++i)
		{
			const auto& arc = board.mLightningArcs[i];
			if (arc.timer < arc.maxTimer)
				continue;
			const uint16_t rg = static_cast<uint16_t>((ClampU8(arc.color.mRed) << 8) | ClampU8(arc.color.mGreen));
			const uint16_t bt = static_cast<uint16_t>((ClampU8(arc.color.mBlue) << 8) | std::clamp(arc.maxTimer, 1, 255));
			sec.fx_events.push_back(FxEvent{
				1, static_cast<uint16_t>(arc.reedChain & 0xFFFF),
				ClampQ4(arc.x1), ClampQ4(arc.y1),
				static_cast<uint16_t>(ClampQ4(arc.x2)),
				{static_cast<uint16_t>(ClampQ4(arc.y2)), rg, bt}
			});
		}
	}
	mLastLightningArcCount = board.mLightningArcs.size();

	if (sec.mower_mask || !sec.grid_ops.empty() || !sec.fx_events.empty() || !sec.sounds.empty() || ccCleared)
		out.grid_and_fx = std::move(sec);
}

void RelaySyncEncoderV2::BuildCoopExt(Board& board, bool isIFrame, SyncFramePayloadV2& out)
{
	CoopExtSection cur{};
	const uint64_t capturedAt = SDL_GetTicks();
	for (const auto& h : board.CoopHotspots())
	{
		// Keep the interaction set in lockstep with this sample's entity set.
		const uint32_t fullId = static_cast<uint32_t>(h.netId);
		if (h.action == RelayCoop::InputAction::FireCannon)
		{
			const auto plant = mPlantShadow.find(mPlantIds.Lookup(fullId));
			if (plant == mPlantShadow.end() || plant->second.actionTag != CobReadyAction) continue;
		}
		if ((h.action == RelayCoop::InputAction::PickUp || h.action == RelayCoop::InputAction::SelectableDropCard) &&
			ResolveCoinDataArrayId(mCoinIds.Lookup(fullId), capturedAt) != fullId)
			continue;
		cur.hotspots.push_back({static_cast<uint8_t>(h.action), h.netId,
			static_cast<int16_t>(std::clamp(h.x, -32768, 32767)),
			static_cast<int16_t>(std::clamp(h.y, -32768, 32767)), ClampU16(h.radius)});
	}
	// Also record unchanged/empty sets. Stamped planting validates the frame, not the delta.
	board.RecordCoopHotspotSnapshot(mFrameSeq, capturedAt, cur.hotspots);
	if (board.HasWaterwayTracks())
	{
		static_assert(WaterwayTracks::WireTrackCount == 2);
		auto& values = cur.tracks.emplace();
		size_t i = 0;
		for (const auto& track : board.mWaterwayTracks)
		{
			values[i++] = ClampU8(track.position);
			values[i++] = ClampU8(track.moveOwnerSeat ? track.moveOwnerSeat : track.lockOwnerSeat);
		}
	}
	cur.butter_cd_ms = ClampU16(board.mCoopButterCooldown * 10);
	if (board.mCursorObject)
	{
		cur.p1_cursor.tool_kind = ClampU8(static_cast<int>(board.mCursorObject->mCursorType));
		cur.p1_cursor.seed_type = board.mCursorObject->mType >= 0
			? ClampU8(static_cast<int>(board.mCursorObject->mType)) : static_cast<uint8_t>(255);
		cur.p1_cursor.x_q4 = ClampQ4(static_cast<float>(board.mCursorObject->mX));
		cur.p1_cursor.y_q4 = ClampQ4(static_cast<float>(board.mCursorObject->mY));
	}
	if (isIFrame || !mHasCoopShadow || !(cur == mCoopShadow))
	{
		mCoopShadow = cur;
		mHasCoopShadow = true;
		out.coop_ext = std::move(cur);
	}
}

void RelaySyncEncoderV2::BuildCustomSprites(Board& board, uint8_t fxTier, SyncFramePayloadV2& out)
{
	const size_t cap = fxTier == 2 ? 32 : (fxTier == 1 ? 48 : 64);
	CustomSpritesSection sec{};
	if (board.mApp && board.mApp->mEffectSystem && board.mApp->mEffectSystem->mReanimationHolder)
	{
		auto& animations = board.mApp->mEffectSystem->mReanimationHolder->mReanimations;
		std::unordered_set<ReanimationID> owned;
		std::unordered_set<uint16_t> usedSpriteIds;
		auto stableId = [&](Reanimation& anim, uint16_t salt) -> uint16_t {
			const uint32_t raw = static_cast<uint32_t>(board.mApp->ReanimationGetID(&anim));
			uint16_t id = raw != 0
				? static_cast<uint16_t>((((raw & 0x0FFFu) + 1u) | (((raw >> 16) & 0x0Fu) << 12)) ^ salt)
				: static_cast<uint16_t>((sec.entries.size() + 1u) ^ salt);
			if (id == 0) id = 1;
			while (usedSpriteIds.contains(id))
			{
				++id;
				if (id == 0) id = 1;
			}
			usedSpriteIds.insert(id);
			return id;
		};
		auto appendAt = [&](Reanimation& anim, float x, float y, float sx, float sy, uint8_t flags, uint16_t salt = 0) {
			if (anim.mDead || sec.entries.size() >= cap) return;
			uint16_t frame = ClampU16(static_cast<int>(anim.mAnimTime * 1000.0f));
			if (anim.mDefinition && anim.mFrameCount > 0)
			{
				ReanimatorFrameTime time{};
				anim.GetFrameTime(&time);
				frame = ClampU16(time.mAnimFrameBeforeInt);
				flags |= SpriteAbsoluteFrame;
			}
			sec.entries.push_back(CustomSpriteEntry{
				stableId(anim, salt), static_cast<uint32_t>(anim.mReanimationType),
				ClampQ4(x), ClampQ4(y),
				ClampQ8(sx), ClampQ8(sy),
				ClampU8(anim.mColorOverride.mAlpha), flags, frame
			});
		};
		auto append = [&](Reanimation& anim, uint8_t flags, uint16_t salt = 0) {
			appendAt(anim, anim.mOverlayMatrix.m02, anim.mOverlayMatrix.m12,
				anim.mOverlayMatrix.m00, anim.mOverlayMatrix.m11, flags, salt);
		};
		auto rowFlagsForRenderOrder = [](int renderOrder) -> uint8_t {
			if (renderOrder < RENDER_LAYER_PLANT)
				return static_cast<uint8_t>(SpriteGround | EncodeSpriteRowFlags(SpriteRowTop, false));
			if (renderOrder >= RENDER_LAYER_TOP)
				return EncodeSpriteRowFlags(SpriteRowTop, false);
			const uint8_t row = static_cast<uint8_t>(std::clamp((renderOrder - RENDER_LAYER_LAWN) / RENDER_LAYER_ROW_OFFSET, 0, 5));
			return EncodeSpriteRowFlags(row, true);
		};
		auto isPlantHeadZombie = [](ZombieType type) -> bool {
			return type == ZOMBIE_PEA_HEAD || type == ZOMBIE_WALLNUT_HEAD ||
				type == ZOMBIE_JALAPENO_HEAD || type == ZOMBIE_GATLING_HEAD ||
				type == ZOMBIE_SQUASH_HEAD || type == ZOMBIE_TALLNUT_HEAD;
		};

		// 1. Reserve space for Boss pose, Driver (world matrix), and row-sorted charged balls.
		for (Zombie* z : board.mZombies)
		{
			if (!z) continue;
			owned.insert(z->mBodyReanimID);
			if ((z->mElectricCharred || z->mZombiePhase == PHASE_ZOMBIE_MOWERED) &&
				z->mMoweredReanimID != ReanimationID::REANIMATIONID_NULL)
				owned.insert(z->mMoweredReanimID);
			if (z->mZombieType != ZOMBIE_BOSS || z->mDead || !z->mVisible) continue;
			if (auto* body = board.mApp->ReanimationTryToGet(z->mBodyReanimID))
			{
				append(*body, SpriteBossPose);
				if (body->mDefinition && body->mFrameCount > 0 && body->TrackExists("Boss_head2") && body->IsTrackShowing("Boss_head2"))
				{
					if (auto* driver = board.mApp->ReanimationTryToGet(z->mSpecialHeadReanimID))
					{
						owned.insert(z->mSpecialHeadReanimID);
						float dx = z->mPosX + driver->mOverlayMatrix.m02;
						float dy = z->mPosY - z->mAltitude + driver->mOverlayMatrix.m12;
						float sx = driver->mOverlayMatrix.m00;
						float sy = driver->mOverlayMatrix.m11;
						const bool driverMatrixDefault =
							std::abs(driver->mOverlayMatrix.m02) < 0.01f &&
							std::abs(driver->mOverlayMatrix.m12) < 0.01f;
						if (driverMatrixDefault)
						{
							SexyTransform2D attachMat;
							body->GetAttachmentOverlayMatrix(body->FindTrackIndex("Boss_head2"), attachMat);
							dx = z->mPosX + attachMat.m02 + 28.0f * attachMat.m00 - 84.0f * attachMat.m01;
							dy = z->mPosY - z->mAltitude + attachMat.m12 + 28.0f * attachMat.m10 - 84.0f * attachMat.m11;
							sx = attachMat.m00 * 1.2f;
							sy = attachMat.m11 * 1.2f;
						}
						appendAt(*driver, dx, dy, sx, sy, EncodeSpriteRowFlags(4, true));
					}
				}
			}
			for (const auto& ball : z->mBossFireballs)
			{
				owned.insert(ball.reanimId);
				if (auto* anim = board.mApp->ReanimationTryToGet(ball.reanimId))
				{
					if (anim->mDead || sec.entries.size() >= cap) continue;
					const uint8_t ballRow = static_cast<uint8_t>(std::clamp(ball.row, 0, 5));
					const uint8_t ballFlags = EncodeSpriteRowFlags(ballRow, true);
					const uint16_t normFrame = ClampU16(static_cast<int>(std::clamp(anim->mAnimTime, 0.0f, 1.0f) * 1000.0f));
					sec.entries.push_back(CustomSpriteEntry{
						stableId(*anim, 0), static_cast<uint32_t>(anim->mReanimationType),
						ClampQ4(anim->mOverlayMatrix.m02), ClampQ4(anim->mOverlayMatrix.m12),
						ClampQ8(anim->mOverlayMatrix.m00), ClampQ8(anim->mOverlayMatrix.m11),
						ClampU8(anim->mColorOverride.mAlpha), ballFlags, normFrame
					});
				}
			}
		}

		// 2. High-value attachment whitelist: triggered/moving LawnMowers (non-MOWER_READY).
		for (LawnMower* m : board.mLawnMowers)
		{
			if (!m) continue;
			owned.insert(m->mReanimID);
			if (m->mDead || !m->mVisible || m->mMowerState == LawnMowerState::MOWER_READY)
				continue;
			if (auto* mreanim = board.mApp->ReanimationTryToGet(m->mReanimID))
			{
				const uint8_t mrow = static_cast<uint8_t>(std::clamp(m->mRow, 0, 5));
				appendAt(*mreanim,
					m->mPosX + mreanim->mOverlayMatrix.m02,
					m->mPosY - m->mAltitude + mreanim->mOverlayMatrix.m12,
					mreanim->mOverlayMatrix.m00, mreanim->mOverlayMatrix.m11,
					EncodeSpriteRowFlags(mrow, true));
			}
		}

		// 3. High-value attachment whitelists on Zombies:
		//    - Tangle Kelp grab vines (REANIM_TANGLEKELP)
		//    - Plant-Head zombie special heads (mSpecialHeadReanimID)
		//    - Bungee carried plants & airdropped zombies
		for (Zombie* z : board.mZombies)
		{
			if (!z || z->mDead || !z->mVisible) continue;
			const uint8_t zrow = static_cast<uint8_t>(std::clamp(z->mRow, 0, 5));

			// 3a. Tangle Kelp vines attached to zombie
			if (z->mAttachmentID != AttachmentID::ATTACHMENTID_NULL && board.mApp->mEffectSystem->mAttachmentHolder)
			{
				if (auto* att = board.mApp->mEffectSystem->mAttachmentHolder->mAttachments.DataArrayTryToGet(
						static_cast<unsigned int>(z->mAttachmentID)); att && !att->mDead)
				{
					for (int i = 0; i < att->mNumEffects && i < MAX_EFFECTS_PER_ATTACHMENT; ++i)
					{
						if (att->mEffectArray[i].mEffectType != EffectType::EFFECT_REANIM)
							continue;
						const auto kelpId = static_cast<ReanimationID>(att->mEffectArray[i].mEffectID);
						if (auto* kelp = board.mApp->ReanimationTryToGet(kelpId);
							kelp && !kelp->mDead && kelp->mReanimationType == REANIM_TANGLEKELP)
						{
							owned.insert(kelpId);
							const bool hasMatrixPos = std::abs(kelp->mOverlayMatrix.m02) > 0.01f ||
								std::abs(kelp->mOverlayMatrix.m12) > 0.01f;
							const float kx = hasMatrixPos ? kelp->mOverlayMatrix.m02 : z->mPosX;
							const float ky = hasMatrixPos ? kelp->mOverlayMatrix.m12 : z->mPosY;
							appendAt(*kelp, kx, ky, kelp->mOverlayMatrix.m00, kelp->mOverlayMatrix.m11,
								EncodeSpriteRowFlags(zrow, true));
						}
					}
				}
			}

			// 3b. Plant-Head zombie special head reanim
			if (isPlantHeadZombie(z->mZombieType) && z->mSpecialHeadReanimID != ReanimationID::REANIMATIONID_NULL)
			{
				owned.insert(z->mSpecialHeadReanimID);
				if (auto* head = board.mApp->ReanimationTryToGet(z->mSpecialHeadReanimID); head && !head->mDead)
				{
					const float hx = z->mPosX + z->GetKnockbackDrawOffset() + head->mOverlayMatrix.m02;
					const float hy = z->mPosY + board.SnowSlideOffset(z) - z->mAltitude + head->mOverlayMatrix.m12;
					appendAt(*head, hx, hy, head->mOverlayMatrix.m00, head->mOverlayMatrix.m11,
						EncodeSpriteRowFlags(zrow, true));
				}
			}

			// 3c. Bungee carried plant / airdropped zombie
			if (z->mZombieType == ZOMBIE_BUNGEE)
			{
				if (Zombie* payload = z->IsPayloadBungee() ? z->GetBungeePayload() : nullptr; payload && !payload->mDead)
				{
					if (auto* preanim = board.mApp->ReanimationTryToGet(payload->mBodyReanimID); preanim && !preanim->mDead)
					{
						appendAt(*preanim,
							payload->mPosX + preanim->mOverlayMatrix.m02,
							payload->mPosY + z->BungeePayloadDrawOffsetY(*payload) - z->mAltitude + preanim->mOverlayMatrix.m12,
							preanim->mOverlayMatrix.m00, preanim->mOverlayMatrix.m11,
							EncodeSpriteRowFlags(zrow, true), 0x4000u);
					}
				}
				else if (Zombie* dropped = board.ZombieTryToGet(z->mRelatedZombieID); dropped && !dropped->mDead)
				{
					if (auto* dreanim = board.mApp->ReanimationTryToGet(dropped->mBodyReanimID); dreanim && !dreanim->mDead)
					{
						appendAt(*dreanim,
							dropped->mPosX + dreanim->mOverlayMatrix.m02,
							z->mPosY - z->mAltitude + dreanim->mOverlayMatrix.m12,
							dreanim->mOverlayMatrix.m00, dreanim->mOverlayMatrix.m11,
							EncodeSpriteRowFlags(zrow, true), 0x4000u);
					}
				}
				else if (Plant* carried = board.mPlants.DataArrayTryToGet(static_cast<unsigned int>(z->mTargetPlantID));
					carried && !carried->mDead && carried->mOnBungeeState == PlantOnBungeeState::RISING_WITH_BUNGEE)
				{
					if (auto* preanim = board.mApp->ReanimationTryToGet(carried->mBodyReanimID); preanim && !preanim->mDead)
					{
						appendAt(*preanim,
							z->mPosX + preanim->mOverlayMatrix.m02,
							z->mPosY + 30.0f - z->mAltitude + preanim->mOverlayMatrix.m12,
							preanim->mOverlayMatrix.m00, preanim->mOverlayMatrix.m11,
							EncodeSpriteRowFlags(zrow, true), 0x4000u);
					}
				}
			}
		}

		for (Plant* p : board.mPlants)
		{
			if (!p) continue;
			owned.insert(p->mBodyReanimID);
			owned.insert(p->mHeadReanimID);
			owned.insert(p->mHeadReanimID2);
			owned.insert(p->mHeadReanimID3);
			owned.insert(p->mSleepingReanimID);
			if (!p->mDead && p->mVisible &&
				(p->mSeedType == SEED_MAGNETSHROOM || p->mSeedType == SEED_GOLD_MAGNET))
			{
				const uint32_t plantFullId = static_cast<uint32_t>(board.mPlants.DataArrayGetID(p));
				const float heightOffset = PlantDrawHeightOffset(&board, p, p->mSeedType, p->mPlantCol, p->mRow);
				const uint8_t mFlags = p->DrawMagnetItemsOnTop()
					? EncodeSpriteRowFlags(SpriteRowTop, false)
					: EncodeSpriteRowFlags(ClampU8(std::clamp(p->mRow, 0, 5)), true);
				for (int i = 0; i < MAX_MAGNET_ITEMS && sec.entries.size() < cap; ++i)
				{
					const auto& item = p->mMagnetItems[i];
					if (item.mItemType == MAGNET_ITEM_NONE)
						continue;
					uint16_t sid = static_cast<uint16_t>(0x8000u | (((plantFullId & 0x03FFu) << 3) | (static_cast<uint32_t>(i) & 0x07u)));
					while (usedSpriteIds.contains(sid))
					{
						++sid;
						if (sid == 0) sid = 1;
					}
					usedSpriteIds.insert(sid);
					sec.entries.push_back(CustomSpriteEntry{
						sid,
						SpriteAssetMagnetBase + static_cast<uint32_t>(item.mItemType),
						ClampQ4(item.mPosX),
						ClampQ4(item.mPosY + heightOffset),
						ClampQ8(1.0f), ClampQ8(1.0f), 255, mFlags, 0
					});
				}
			}
		}
		// 1P Cob Cannon aiming reticle (visible to all spectators & Coop 2P via static CustomSprite).
		if (board.mCursorObject && board.mCursorObject->mCursorType == CURSOR_TYPE_COBCANNON_TARGET &&
			board.mPrevMouseY >= 80 && sec.entries.size() < cap)
		{
			constexpr uint16_t kCobTargetSpriteId = 0xFFFEu;
			usedSpriteIds.insert(kCobTargetSpriteId);
			sec.entries.push_back(CustomSpriteEntry{
				kCobTargetSpriteId, SpriteAssetCobTarget,
				ClampQ4(static_cast<float>(board.mPrevMouseX - 11)),
				ClampQ4(static_cast<float>(board.mPrevMouseY + 7)),
				ClampQ8(1.0f), ClampQ8(1.0f), 255, EncodeSpriteRowFlags(SpriteRowTop, false), 0
			});
		}
		// Reserve the native spirit clips before optional world effects. Absolute
        // frames distinguish eat [0,21) from intro [21,52), including the fade.
        if (const auto* state = SolarSageSideTable::Find(&board))
            for (const auto& spirit : state->spirits)
                if (auto* anim = board.mApp->ReanimationTryToGet(spirit.anim))
                {
                    owned.insert(spirit.anim);
                    append(*anim, EncodeSpriteRowFlags(static_cast<uint8_t>(spirit.row), true));
                }
        for (GridItem* item : board.mGridItems) owned.insert(item->mGridItemReanimID);
		for (Reanimation* anim : animations)
		{
			if (sec.entries.size() >= cap) break;
			if (!anim || anim->mDead || anim->mIsAttachment || anim->mRenderOrder < RENDER_LAYER_GROUND ||
				anim->mRenderOrder >= RENDER_LAYER_FOG || owned.contains(board.mApp->ReanimationGetID(anim))) continue;
			uint8_t flags = rowFlagsForRenderOrder(anim->mRenderOrder);
			if (anim->mReanimationType == REANIM_ZOMBIE_CHARRED_GARGANTUAR &&
				anim->mDefinition && anim->TrackExists("imphead") &&
				anim->GetTrackInstanceByName("imphead")->mImageOverride == IMAGE_BLANK)
			{
				flags |= SpriteHideImp;
			}
			append(*anim, flags);
		}
	}
	// Complete set per sample, including the transition to empty.
	if (!sec.entries.empty() || mHadCustomSprites)
	{
		mHadCustomSprites = !sec.entries.empty();
		out.custom_sprites = std::move(sec);
	}
}

size_t RelaySyncEncoderV2::EstimatePayloadBytes(const SyncFramePayloadV2& payload)
{
	size_t bytes = 0;
	if (payload.env_hud)
	{
		const auto& env = *payload.env_hud;
		bytes += 2;
		if (env.core) bytes += 13;
		if (env.score) bytes += 19;
		if (env.terrain)
		{
			bytes += 4 + env.terrain->ice_lanes.size() * 3;
			if (env.terrain->weather_kind & WeatherFog)
				bytes += 1 + 2 + env.terrain->fog_alpha.size();
			if (env.terrain->weather_kind & WeatherFullPool)
				bytes += 1 + env.terrain->driftwood.size() * 8;
			if (env.terrain->weather_kind & WeatherAcidRain)
				bytes += 3;
			if (env.terrain->weather_kind & WeatherWaterway)
				bytes += 1 + 10 + ((env.terrain->waterway_flags & 1u) ? 4 : 0);
			if (env.terrain->weather_kind & WeatherSnowDetails)
				bytes += 7;
			if ((env.terrain->weather_kind & WeatherMapTheme) && env.terrain->map_theme != 0)
				bytes += 1;
		}
		if (env.slots) bytes += 5 + env.slots->slots.size() * 14;
		if (env.boss) bytes += 18;
	}
	if (payload.plants)
	{
		const auto& pl = *payload.plants;
		const auto clipBytes = [](const PlantClips& clips) {
			size_t size = 0;
			for (const auto& clip : clips)
				if (clip.count) size += 10 + 3 * clip.styles.size();
			return size;
		};
		bytes += 6 + pl.spawns.size() * 23 + pl.removes.size() * 3;
		for (const auto& s : pl.spawns) bytes += clipBytes(s.clips);
		for (const auto& p : pl.patches)
		{
			bytes += 3;
			if (p.dirty_bits & PlantDirtyAction) bytes += 2 + clipBytes(p.clips);
			if (p.dirty_bits & PlantDirtyHealth) bytes += 6;
			if (p.dirty_bits & PlantDirtyElement) bytes += 3;
			if (p.dirty_bits & PlantDirtyRolling) bytes += 4;
			if (p.dirty_bits & PlantDirtyVisual) bytes += 1;
		}
	}
	if (payload.zombies)
	{
		const auto& zb = *payload.zombies;
		bytes += 6 + zb.removes.size() * 3;
		for (const auto& s : zb.spawns)
			bytes += 53 + 3 * s.clip.styles.size() + s.track_bitmap.size() + s.track_groups.size() * 2;
		for (const auto& p : zb.patches)
		{
			bytes += 3;
			if (p.dirty_bits & ZombieDirtyAnim) bytes += 11 + 3 * p.clip.styles.size();
			if (p.dirty_bits & ZombieDirtyPos) bytes += 7;
			if (p.dirty_bits & ZombieDirtyHealth) bytes += 10;
			if (p.dirty_bits & ZombieDirtyElements) bytes += 9;
			if (p.dirty_bits & ZombieDirtyTracks) bytes += 1 + p.track_changes.size() * 2;
			if (p.dirty_bits & ZombieDirtyVisual) bytes += 2;
		}
	}
	if (payload.proj_events)
	{
		const auto& pr = *payload.proj_events;
		bytes += 8 + pr.snapshots.size() * 29 + pr.spawns.size() * 23
			+ pr.modifies.size() * 14 + pr.impacts.size() * 5;
	}
	if (payload.loot_events)
	{
		const auto& lt = *payload.loot_events;
		bytes += 6 + (lt.snapshots.size() + lt.spawns.size()) * 24 + lt.gones.size() * 3;
	}
	if (payload.grid_and_fx)
	{
		const auto& gf = *payload.grid_and_fx;
		bytes += (gf.mower_mask ? 2 : 1) + 2 + gf.grid_ops.size() * 10 + 2 + 1 + gf.sounds.size();
		for (const auto& fx : gf.fx_events)
			bytes += 10 + fx.targets.size() * 2;
	}
	if (payload.coop_ext)
	{
		const auto& ce = *payload.coop_ext;
		bytes += 2 + 6 + 6 + 1 + ce.p2_slots.size() * 14;
		if (!ce.hotspots.empty() || ce.tracks.has_value())
			bytes += 2 + ce.hotspots.size() * 15 + 1 + (ce.tracks ? 4 : 0);
	}
	if (payload.custom_sprites)
		bytes += 2 + payload.custom_sprites->entries.size() * 18;
	return bytes;
}

void RelaySyncEncoderV2::EnforcePayloadBudget(bool isIFrame, SyncFramePayloadV2& out)
{
	// First enforce hard protocol array caps on all sections so EncodePayload never returns CountOutOfBounds.
	if (out.plants)
	{
		auto& pl = *out.plants;
		if (pl.spawns.size() > 512)
		{
			for (size_t i = 512; i < pl.spawns.size(); ++i)
			{
				mPlantShadow.erase(pl.spawns[i].plant_id);
				if (isIFrame) mPlantIds.ReleaseByNetId(pl.spawns[i].plant_id);
			}
			pl.spawns.resize(512);
		}
		if (pl.patches.size() > 512) pl.patches.resize(512);
		if (pl.removes.size() > 512) pl.removes.resize(512);
	}
	if (out.zombies)
	{
		auto& zb = *out.zombies;
		if (zb.spawns.size() > 512)
		{
			for (size_t i = 512; i < zb.spawns.size(); ++i)
			{
				mZombieShadow.erase(zb.spawns[i].zombie_id);
				if (isIFrame) mZombieIds.ReleaseByNetId(zb.spawns[i].zombie_id);
			}
			zb.spawns.resize(512);
		}
		if (zb.patches.size() > 512) zb.patches.resize(512);
		if (zb.removes.size() > 512) zb.removes.resize(512);
	}
	if (out.proj_events)
	{
		auto& pr = *out.proj_events;
		if (pr.snapshots.size() > 1024)
		{
			for (size_t i = 1024; i < pr.snapshots.size(); ++i)
			{
				mProjShadow.erase(pr.snapshots[i].proj_id);
				if (isIFrame) mProjIds.ReleaseByNetId(pr.snapshots[i].proj_id);
			}
			pr.snapshots.resize(1024);
		}
		if (pr.spawns.size() > 1024) pr.spawns.resize(1024);
		if (pr.modifies.size() > 512) pr.modifies.resize(512);
		if (pr.impacts.size() > 1024) pr.impacts.resize(1024);
	}
	if (out.loot_events)
	{
		auto& lt = *out.loot_events;
		if (lt.snapshots.size() > 512) lt.snapshots.resize(512);
		if (lt.spawns.size() > 512) lt.spawns.resize(512);
		if (lt.gones.size() > 512) lt.gones.resize(512);
	}
	if (out.grid_and_fx)
	{
		auto& gf = *out.grid_and_fx;
		if (gf.grid_ops.size() > 256) gf.grid_ops.resize(256);
		if (gf.fx_events.size() > 256) gf.fx_events.resize(256);
		if (gf.sounds.size() > 64) gf.sounds.resize(64);
	}
	if (out.custom_sprites && out.custom_sprites->entries.size() > 256)
		out.custom_sprites->entries.resize(256);

	if (EstimatePayloadBytes(out) <= MaxRawPayloadLen)
		return;

	// Tier 5a: Drop non-boss, non-mower secondary custom sprites first.
	if (out.custom_sprites && !out.custom_sprites->entries.empty())
	{
		std::erase_if(out.custom_sprites->entries, [](const CustomSpriteEntry& e) {
			return (e.flags & SpriteBossPose) == 0
				&& e.asset_hash != static_cast<uint32_t>(REANIM_BOSS_DRIVER)
				&& e.asset_hash != static_cast<uint32_t>(REANIM_BOSS_FIREBALL)
				&& e.asset_hash != static_cast<uint32_t>(REANIM_BOSS_ICEBALL)
				&& e.asset_hash != static_cast<uint32_t>(REANIM_LAWNMOWER)
				&& e.asset_hash != static_cast<uint32_t>(REANIM_POOL_CLEANER)
				&& e.asset_hash != static_cast<uint32_t>(REANIM_ROOF_CLEANER)
				&& e.asset_hash != SpriteAssetCobTarget;
		});
		if (out.custom_sprites->entries.empty() && !mHadCustomSprites)
			out.custom_sprites.reset();
	}
	if (EstimatePayloadBytes(out) <= MaxRawPayloadLen)
		return;

	// Tier 5b: Drop non-critical transient FX events (P2 -> P1 -> remaining) and sounds.
	if (out.grid_and_fx)
	{
		auto dropParticleClass = [&](ParticleSyncClass targetClass) {
			std::erase_if(out.grid_and_fx->fx_events, [targetClass](const FxEvent& ev) {
				if (ev.fx_kind != FxKindNativeParticle) return false;
				const auto eff = static_cast<ParticleEffect>(ev.param & 0xFFu);
				return ClassifyParticleEffect(eff) == targetClass;
			});
		};
		dropParticleClass(ParticleSyncClass::Burst_P2);
		if (EstimatePayloadBytes(out) > MaxRawPayloadLen)
			dropParticleClass(ParticleSyncClass::Burst_P1);
		if (EstimatePayloadBytes(out) > MaxRawPayloadLen)
		{
			// Preserve Burst_P0 explosions, LightningArc (kind==1), Sandstorm, and CC immunity state before final fallback.
			std::erase_if(out.grid_and_fx->fx_events, [](const FxEvent& ev) {
				if (ev.fx_kind == 1 || ev.fx_kind == FxKindEgyptSandstorm) return false;
				if (ev.fx_kind == FxKindBoardTransient &&
					(ev.param & BoardTransientSubTypeMask) == BoardTransientCcState)
					return false;
				if (ev.fx_kind == FxKindNativeParticle)
				{
					const auto eff = static_cast<ParticleEffect>(ev.param & 0xFFu);
					return ClassifyParticleEffect(eff) != ParticleSyncClass::Burst_P0;
				}
				return true;
			});
		}
		if (EstimatePayloadBytes(out) > MaxRawPayloadLen)
			out.grid_and_fx->fx_events.clear();
		if (EstimatePayloadBytes(out) > MaxRawPayloadLen)
			out.grid_and_fx->sounds.clear();
		if (!out.grid_and_fx->mower_mask && out.grid_and_fx->grid_ops.empty() &&
			out.grid_and_fx->fx_events.empty() && out.grid_and_fx->sounds.empty())
			out.grid_and_fx.reset();
	}
	if (EstimatePayloadBytes(out) <= MaxRawPayloadLen)
		return;

	// Keep visibility bitmaps and track deltas atomic with the retained bodies.
	// Dropping them would resurrect missing limbs and armor until the next keyframe.
	// Tier 4: Trim lowest-priority projectiles (already sorted highest-priority first on I-frames).
	if (out.proj_events)
	{
		auto& pr = *out.proj_events;
		while (!pr.spawns.empty() && EstimatePayloadBytes(out) > MaxRawPayloadLen)
			pr.spawns.pop_back();
		while (!pr.modifies.empty() && EstimatePayloadBytes(out) > MaxRawPayloadLen)
			pr.modifies.pop_back();
		while (!pr.snapshots.empty() && EstimatePayloadBytes(out) > MaxRawPayloadLen)
		{
			const uint16_t id = pr.snapshots.back().proj_id;
			pr.snapshots.pop_back();
			mProjShadow.erase(id);
			if (isIFrame) mProjIds.ReleaseByNetId(id);
		}
		if (pr.snapshots.empty() && pr.spawns.empty() && pr.modifies.empty() && pr.impacts.empty())
			out.proj_events.reset();
	}
	if (EstimatePayloadBytes(out) <= MaxRawPayloadLen)
		return;

	// Tier 3: Trim rightmost lowest-threat zombies while keeping mZombieShadow & mZombieIds exact.
	if (out.zombies)
	{
		auto& zb = *out.zombies;
		std::unordered_set<uint16_t> trimmedZombieIds;
		while (!zb.spawns.empty() && EstimatePayloadBytes(out) > MaxRawPayloadLen)
		{
			// Prefer popping non-boss zombies from the back (rightmost / lowest-threat).
			auto isProtectedBoss = [](uint8_t k) {
				return k == static_cast<uint8_t>(ZOMBIE_BOSS) || k == static_cast<uint8_t>(ZOMBIE_PUPPETEER);
			};
			size_t victim = zb.spawns.size() - 1;
			if (isProtectedBoss(zb.spawns[victim].kind))
			{
				bool foundNonBoss = false;
				for (size_t i = zb.spawns.size(); i > 0; --i)
				{
					if (!isProtectedBoss(zb.spawns[i - 1].kind))
					{
						victim = i - 1;
						foundNonBoss = true;
						break;
					}
				}
				if (!foundNonBoss) break;
			}
			const uint16_t zid = zb.spawns[victim].zombie_id;
			zb.spawns.erase(zb.spawns.begin() + static_cast<std::ptrdiff_t>(victim));
			trimmedZombieIds.insert(zid);
			mZombieShadow.erase(zid);
			if (isIFrame) mZombieIds.ReleaseByNetId(zid);
		}
		if (!trimmedZombieIds.empty())
		{
			std::erase_if(zb.patches, [&](const ZombiePatch& p) {
				return trimmedZombieIds.contains(p.zombie_id);
			});
		}
		if (!isIFrame)
		{
			while (!zb.patches.empty() && EstimatePayloadBytes(out) > MaxRawPayloadLen)
			{
				mZombieShadow.erase(zb.patches.back().zombie_id);
				zb.patches.pop_back();
			}
		}
		if (zb.spawns.empty() && zb.patches.empty() && zb.removes.empty())
			out.zombies.reset();
	}
	if (EstimatePayloadBytes(out) <= MaxRawPayloadLen)
		return;

	// Safety net: trim decorative visual-only loot and non-essential sprites (NEVER env_hud or coop_ext).
	if (out.loot_events)
	{
		auto& lt = *out.loot_events;
		auto decorative = [&](const LootItem& item) {
			if (!(item.motion_type & 0x80u)) return false;
			mLootShadow.erase(item.coin_id);
			return true;
		};
		std::erase_if(lt.snapshots, decorative);
		std::erase_if(lt.spawns, decorative);
		if (lt.snapshots.empty() && lt.spawns.empty() && lt.gones.empty())
			out.loot_events.reset();
	}
	if (EstimatePayloadBytes(out) > MaxRawPayloadLen && out.custom_sprites)
	{
		out.custom_sprites->entries.clear();
		if (!mHadCustomSprites) out.custom_sprites.reset();
	}
	// Full banks of multi-track plants plus moving loot can alone exceed the raw limit.
	// Invalidate each omitted sample so it is retried on the next capture.
	if (out.loot_events)
	{
		auto& items = isIFrame ? out.loot_events->snapshots : out.loot_events->spawns;
		while (!items.empty() && EstimatePayloadBytes(out) > MaxRawPayloadLen)
		{
			mLootShadow.erase(items.back().coin_id);
			items.pop_back();
		}
	}
	if (out.plants)
	{
		auto& pl = *out.plants;
		while (!pl.spawns.empty() && EstimatePayloadBytes(out) > MaxRawPayloadLen)
		{
			const auto id = pl.spawns.back().plant_id;
			pl.spawns.pop_back();
			std::erase_if(pl.patches, [id](const PlantPatch& p) { return p.plant_id == id; });
			mPlantShadow.erase(id);
			if (isIFrame) mPlantIds.ReleaseByNetId(id);
		}
		while (!pl.patches.empty() && EstimatePayloadBytes(out) > MaxRawPayloadLen)
		{
			mPlantShadow.erase(pl.patches.back().plant_id);
			pl.patches.pop_back();
		}
	}
}

// ---------------------------------------------------------------------------
// RelaySyncEncodePipelineV2
// ---------------------------------------------------------------------------

RelaySyncEncodePipelineV2::RelaySyncEncodePipelineV2()
{
	mFreePool.reserve(QueueCapacity);
	mWorker = std::thread([this]() { WorkerLoop(); });
}

RelaySyncEncodePipelineV2::~RelaySyncEncodePipelineV2()
{
	{
		std::lock_guard lock(mMutex);
		mStopping = true;
	}
	mInputCv.notify_all();
	if (mWorker.joinable())
		mWorker.join();
}

void RelaySyncEncodePipelineV2::InvalidatePendingLocked(const Board* board)
{
	++mWorkGen;
	mInputQueue.clear();
	mOutputQueue.clear();
	mOverflowForceIFrame = false;
	mEncoder.ForceNextIFrame();
	{
		auto& bus = TapBus();
		std::lock_guard busLock(bus.mutex);
		if (!board || bus.board == board)
			bus.ClearLocked(board ? board : bus.board);
	}
}

void RelaySyncEncodePipelineV2::Configure(uint8_t seatIndex, bool includeCoopExt, int sampleIntervalTicks, int gopFrames)
{
	std::lock_guard lock(mMutex);
	const uint8_t normSeat = seatIndex & 0x03;
	const int normInterval = std::clamp(sampleIntervalTicks, 1, 20);
	const int normGop = std::clamp(gopFrames, 2, 64);
	const bool changed = mConfigured && (
		mEncoder.SeatIndex() != normSeat ||
		mEncoder.IncludeCoopExt() != includeCoopExt ||
		mEncoder.SampleIntervalTicks() != normInterval ||
		mEncoder.GopFrames() != normGop);
	mEncoder.Configure(normSeat, includeCoopExt, normInterval, normGop);
	mConfigured = true;
	if (changed)
		InvalidatePendingLocked(nullptr);
}

void RelaySyncEncodePipelineV2::Reset(const Board* board)
{
	std::lock_guard lock(mMutex);
	++mWorkGen;
	mInputQueue.clear();
	mOutputQueue.clear();
	mOverflowForceIFrame = false;
	if (!board && mEncoder.IsIdle())
		return;
	mEncoder.ResetForNewEpoch(board);
}

void RelaySyncEncodePipelineV2::ForceNextIFrame()
{
	std::lock_guard lock(mMutex);
	mEncoder.ForceNextIFrame();
}

void RelaySyncEncodePipelineV2::HandleSendBackpressure(const Board* board)
{
	std::lock_guard lock(mMutex);
	InvalidatePendingLocked(board);
}

size_t RelaySyncEncodePipelineV2::PendingBacklog() const
{
	std::lock_guard lock(mMutex);
	return mInputQueue.size() + mOutputQueue.size() + (mWorkerBusy ? 1u : 0u);
}

bool RelaySyncEncodePipelineV2::TickCapture(Board& board, uint32_t boardTick, bool forceSample, int minIntervalTicks)
{
	EncodeJob job{};
	{
		std::lock_guard lock(mMutex);
		const uint64_t nowMs = SDL_GetTicks();
		if (!mOutputQueue.empty() && nowMs > mOutputQueue.front().enqueuedAtMs + MaxQueuedPacketAgeMs)
		{
			InvalidatePendingLocked(&board);
		}
		if (mOverflowForceIFrame)
		{
			InvalidatePendingLocked(&board);
		}
		const size_t backlog = mInputQueue.size() + mOutputQueue.size() + (mWorkerBusy ? 1u : 0u);
		if (!forceSample && backlog >= 4)
			return false;
		int effectiveInterval = std::max(mEncoder.SampleIntervalTicks(), std::clamp(minIntervalTicks, 0, 20));
		if (!forceSample && backlog >= 2)
			effectiveInterval = std::min(20, effectiveInterval * 2);

		if (!mFreePool.empty())
		{
			job = std::move(mFreePool.back());
			mFreePool.pop_back();
		}
		const auto epoch = mEncoder.CurrentEpoch();
		if (!mEncoder.CaptureSampleWithCadence(board, boardTick, forceSample, effectiveInterval, job.meta, job.payload, job.captureUs))
		{
			if (mFreePool.size() < QueueCapacity)
				mFreePool.push_back(std::move(job));
			return false;
		}
		if (epoch != mEncoder.CurrentEpoch())
		{
			++mWorkGen;
			mInputQueue.clear();
			mOutputQueue.clear();
		}
		job.workGen = mWorkGen;
		job.capturedAtMs = nowMs;
		if (mInputQueue.size() >= QueueCapacity)
		{
			// Drop unsent queued P-Frames and force clean next I-Frame to prevent broken chain!
			InvalidatePendingLocked(&board);
			if (mFreePool.size() < QueueCapacity)
				mFreePool.push_back(std::move(job));
			return false;
		}
		job.compressZlib = true;
		mInputQueue.push_back(std::move(job));
	}
	mInputCv.notify_one();
	return true;
}

bool RelaySyncEncodePipelineV2::PollEncoded(EncodedPacket& outPacket)
{
	std::lock_guard lock(mMutex);
	if (mOutputQueue.empty())
		return false;
	const uint64_t nowMs = SDL_GetTicks();
	if (nowMs > mOutputQueue.front().enqueuedAtMs + MaxQueuedPacketAgeMs)
	{
		InvalidatePendingLocked(nullptr);
		return false;
	}
	outPacket = std::move(mOutputQueue.front());
	mOutputQueue.pop_front();
	return true;
}

void RelaySyncEncodePipelineV2::DrainAll(std::vector<EncodedPacket>& outPackets)
{
	std::unique_lock lock(mMutex);
	mDoneCv.wait(lock, [&]() { return mInputQueue.empty() && !mWorkerBusy; });
	while (!mOutputQueue.empty())
	{
		outPackets.push_back(std::move(mOutputQueue.front()));
		mOutputQueue.pop_front();
	}
}

void RelaySyncEncodePipelineV2::WorkerLoop()
{
	for (;;)
	{
		EncodeJob job{};
		{
			std::unique_lock lock(mMutex);
			mInputCv.wait(lock, [&]() { return mStopping || !mInputQueue.empty(); });
			if (mStopping && mInputQueue.empty())
				return;
			job = std::move(mInputQueue.front());
			mInputQueue.pop_front();
			mWorkerBusy = true;
		}

		const auto tStart = SteadyClock::now();
		std::vector<uint8_t> wire;
		const auto err = EncodeSingleFrame(
			job.meta.IsIFrame(),
			job.compressZlib,
			job.meta.FxTier(),
			job.meta.SeatIndex(),
			job.meta.epoch_id,
			job.meta.frame_seq,
			job.meta.base_seq,
			job.meta.board_tick,
			job.payload,
			wire);
		const uint64_t encodeUs = static_cast<uint64_t>(
			std::chrono::duration_cast<std::chrono::microseconds>(SteadyClock::now() - tStart).count());

		FinishJob(std::move(job), err, std::move(wire), encodeUs);
	}
}

void RelaySyncEncodePipelineV2::FinishJob(EncodeJob&& job, DecodeError err, std::vector<uint8_t>&& wire, uint64_t encodeUs)
{
	std::lock_guard lock(mMutex);
	if (job.workGen != mWorkGen)
	{
		mWorkerBusy = false;
		mDoneCv.notify_all();
		return;
	}
	if (err == DecodeError::Ok)
	{
		RelaySyncHeaderV2 finalHdr{};
		ParseHeader(wire, finalHdr);
		EncodedPacket pkt{};
		pkt.stats.captureUs = job.captureUs;
		pkt.stats.encodeUs = encodeUs;
		pkt.stats.rawBytes = HeaderSize + finalHdr.raw_payload_len;
		pkt.stats.wireBytes = wire.size();
		pkt.stats.isIFrame = finalHdr.IsIFrame();
		pkt.stats.compressed = finalHdr.IsCompressed();
		pkt.stats.frameSeq = finalHdr.frame_seq;
		pkt.stats.baseSeq = finalHdr.base_seq;
		pkt.stats.epochId = finalHdr.epoch_id;
		pkt.wire = std::move(wire);
		pkt.enqueuedAtMs = job.capturedAtMs ? job.capturedAtMs : SDL_GetTicks();
		if (mOutputQueue.size() < OutputQueueCapacity)
		{
			mOutputQueue.push_back(std::move(pkt));
		}
		else
		{
			// Output queue hit cap: atomically drop invalidated dependent frames and force a clean next I-Frame.
			++mWorkGen;
			mInputQueue.clear();
			mOutputQueue.clear();
			mOverflowForceIFrame = true;
		}
	}
	else
	{
		++mWorkGen;
		mInputQueue.clear();
		mOutputQueue.clear();
		mOverflowForceIFrame = true;
	}
	if (mFreePool.size() < QueueCapacity)
		mFreePool.push_back(std::move(job));
	mWorkerBusy = false;
	if (mInputQueue.empty())
		mDoneCv.notify_all();
}

// ---------------------------------------------------------------------------
// RelaySyncClosureVerifierV2
// ---------------------------------------------------------------------------

void RelaySyncClosureVerifierV2::Reset()
{
	mHasAnchor = false;
	mEpochId = 0;
	mLastSeq = 0;
	mPlants.clear();
	mZombies.clear();
	mProjs.clear();
	mLoot.clear();
	mGrid.clear();
	mReport = {};
}

bool RelaySyncClosureVerifierV2::VerifyWireFrame(std::span<const uint8_t> wire)
{
	RelaySyncHeaderV2 hdr{};
	SyncFramePayloadV2 payload{};
	if (DecodeSingleFrame(wire, hdr, payload) != DecodeError::Ok)
	{
		++mReport.decodeErrors;
		return false;
	}
	++mReport.framesVerified;

	if (hdr.IsIFrame())
	{
		++mReport.iframesVerified;
		if (mHasAnchor && hdr.epoch_id == mEpochId && hdr.frame_seq != NextFrameSeq(mLastSeq))
			++mReport.causalBreaks;
		ApplyIFrame(payload);
		mHasAnchor = true;
		mEpochId = hdr.epoch_id;
		mLastSeq = hdr.frame_seq;
		return true;
	}

	++mReport.pframesVerified;
	if (!mHasAnchor || hdr.epoch_id != mEpochId || hdr.base_seq != mLastSeq || hdr.frame_seq != NextFrameSeq(mLastSeq))
	{
		++mReport.causalBreaks;
		return false;
	}
	ApplyPFrame(payload);
	mLastSeq = hdr.frame_seq;
	return true;
}

bool RelaySyncClosureVerifierV2::VerifySameTickClosure(const SyncFramePayloadV2& authoritativeIFrame)
{
	if (!mHasAnchor)
		return false;
	const uint32_t before = mReport.ghostEntities + mReport.missingEntities
		+ mReport.plantFieldMismatches + mReport.zombieArmorMismatches
		+ mReport.zombieElementMismatches + mReport.zombieTrackMismatches;
	ReconcileAgainstIFrame(authoritativeIFrame);
	++mReport.gopClosuresChecked;
	const uint32_t after = mReport.ghostEntities + mReport.missingEntities
		+ mReport.plantFieldMismatches + mReport.zombieArmorMismatches
		+ mReport.zombieElementMismatches + mReport.zombieTrackMismatches;
	return after == before;
}

void RelaySyncClosureVerifierV2::ApplyIFrame(const SyncFramePayloadV2& payload)
{
	mPlants.clear();
	mZombies.clear();
	mProjs.clear();
	mLoot.clear();
	mGrid.clear();

	if (payload.plants)
	{
		for (const auto& s : payload.plants->spawns)
		{
			++mReport.totalPlantSpawns;
			mPlants[s.plant_id] = ReplicaPlant{s.row, s.col, s.seed_type, s.hp, s.armor, 0, 0};
		}
		for (const auto& p : payload.plants->patches)
		{
			if (auto it = mPlants.find(p.plant_id); it != mPlants.end())
			{
				if (p.dirty_bits & PlantDirtyHealth) { it->second.hp = p.hp; it->second.armor = p.armor; }
				if (p.dirty_bits & PlantDirtyElement) { it->second.elemType = p.elem_type; it->second.elemGaugeBp = p.elem_gauge_bp; }
			}
		}
	}
	if (payload.zombies)
	{
		for (const auto& s : payload.zombies->spawns)
		{
			++mReport.totalZombieSpawns;
			ReplicaZombie rz{};
			rz.kind = s.kind;
			rz.row = s.row;
			rz.helmType = s.helm_type;
			rz.extraHelmType = s.extra_helm_type;
			rz.shieldType = s.shield_type;
			rz.bodyHp = s.body_hp;
			rz.helmHp = s.helm_hp;
			rz.extraHelmHp = s.extra_helm_hp;
			rz.shieldHp = s.shield_hp;
			for (const auto& tg : s.track_groups)
				if (tg.render_group != 0)
					rz.nonZeroTracks[tg.track_idx] = tg.render_group;
			mZombies[s.zombie_id] = std::move(rz);
		}
		for (const auto& p : payload.zombies->patches)
		{
			if (auto it = mZombies.find(p.zombie_id); it != mZombies.end())
			{
				if (p.dirty_bits & ZombieDirtyElements)
				{
					it->second.slot0Type = p.slot0_type;
					it->second.slot0Bp = p.slot0_bp;
					it->second.slot1Type = p.slot1_type;
					it->second.slot1Bp = p.slot1_bp;
					it->second.deathMarks = p.death_mark_stacks;
				}
			}
		}
	}
	if (payload.proj_events)
	{
		for (const auto& s : payload.proj_events->snapshots)
			mProjs[s.proj_id] = s.kind;
	}
	if (payload.loot_events)
	{
		for (const auto& s : payload.loot_events->snapshots)
			mLoot[s.coin_id] = s.kind;
	}
	if (payload.grid_and_fx)
	{
		for (const auto& op : payload.grid_and_fx->grid_ops)
		{
			++mReport.totalGridOps;
			if (op.op == 0) mGrid[op.grid_id] = op.kind;
		}
		mReport.totalFxEvents += static_cast<uint32_t>(payload.grid_and_fx->fx_events.size());
	}
}

void RelaySyncClosureVerifierV2::ApplyPFrame(const SyncFramePayloadV2& payload)
{
	if (payload.plants)
	{
		for (const auto& rm : payload.plants->removes)
		{
			++mReport.totalPlantRemoves;
			mPlants.erase(rm.plant_id);
		}
		for (const auto& s : payload.plants->spawns)
		{
			++mReport.totalPlantSpawns;
			mPlants[s.plant_id] = ReplicaPlant{s.row, s.col, s.seed_type, s.hp, s.armor, 0, 0};
		}
		for (const auto& p : payload.plants->patches)
		{
			if (auto it = mPlants.find(p.plant_id); it != mPlants.end())
			{
				if (p.dirty_bits & PlantDirtyHealth) { it->second.hp = p.hp; it->second.armor = p.armor; }
				if (p.dirty_bits & PlantDirtyElement) { it->second.elemType = p.elem_type; it->second.elemGaugeBp = p.elem_gauge_bp; }
			}
		}
	}
	if (payload.zombies)
	{
		for (const auto& rm : payload.zombies->removes)
		{
			++mReport.totalZombieRemoves;
			mZombies.erase(rm.zombie_id);
		}
		for (const auto& s : payload.zombies->spawns)
		{
			++mReport.totalZombieSpawns;
			ReplicaZombie rz{};
			rz.kind = s.kind;
			rz.row = s.row;
			rz.helmType = s.helm_type;
			rz.extraHelmType = s.extra_helm_type;
			rz.shieldType = s.shield_type;
			rz.bodyHp = s.body_hp;
			rz.helmHp = s.helm_hp;
			rz.extraHelmHp = s.extra_helm_hp;
			rz.shieldHp = s.shield_hp;
			for (const auto& tg : s.track_groups)
				if (tg.render_group != 0)
					rz.nonZeroTracks[tg.track_idx] = tg.render_group;
			mZombies[s.zombie_id] = std::move(rz);
		}
		for (const auto& p : payload.zombies->patches)
		{
			if (auto it = mZombies.find(p.zombie_id); it != mZombies.end())
			{
				if (p.dirty_bits & ZombieDirtyHealth)
				{
					it->second.bodyHp = p.body_hp;
					it->second.helmHp = p.helm_hp;
					it->second.extraHelmHp = p.extra_helm_hp;
					it->second.shieldHp = p.shield_hp;
				}
				if (p.dirty_bits & ZombieDirtyElements)
				{
					it->second.slot0Type = p.slot0_type;
					it->second.slot0Bp = p.slot0_bp;
					it->second.slot1Type = p.slot1_type;
					it->second.slot1Bp = p.slot1_bp;
					it->second.deathMarks = p.death_mark_stacks;
				}
				if (p.dirty_bits & ZombieDirtyTracks)
				{
					for (const auto& tg : p.track_changes)
					{
						if (tg.render_group == 0) it->second.nonZeroTracks.erase(tg.track_idx);
						else it->second.nonZeroTracks[tg.track_idx] = tg.render_group;
					}
				}
			}
		}
	}
	if (payload.proj_events)
	{
		for (const auto& s : payload.proj_events->snapshots)
		{
			++mReport.totalProjSpawns;
			mProjs[s.proj_id] = s.kind;
		}
		for (const auto& s : payload.proj_events->spawns)
		{
			++mReport.totalProjSpawns;
			mProjs[s.proj_id] = s.kind;
		}
		for (const auto& m : payload.proj_events->modifies)
		{
			++mReport.totalProjModifies;
			if (auto it = mProjs.find(m.proj_id); it != mProjs.end())
				it->second = m.new_kind;
		}
		for (const auto& imp : payload.proj_events->impacts)
		{
			++mReport.totalProjImpacts;
			const bool keepAlive = (imp.vfx_and_keep & 0x80u) != 0;
			if (!keepAlive)
				mProjs.erase(imp.proj_id);
		}
	}
	if (payload.loot_events)
	{
		for (const auto& g : payload.loot_events->gones)
		{
			++mReport.totalLootGones;
			mLoot.erase(g.coin_id);
		}
		for (const auto& s : payload.loot_events->spawns)
		{
			++mReport.totalLootSpawns;
			mLoot[s.coin_id] = s.kind;
		}
	}
	if (payload.grid_and_fx)
	{
		for (const auto& op : payload.grid_and_fx->grid_ops)
		{
			++mReport.totalGridOps;
			if (op.op == 0) mGrid[op.grid_id] = op.kind;
			else mGrid.erase(op.grid_id);
		}
		mReport.totalFxEvents += static_cast<uint32_t>(payload.grid_and_fx->fx_events.size());
	}
}

void RelaySyncClosureVerifierV2::ReconcileAgainstIFrame(const SyncFramePayloadV2& iframe)
{
	// Reconstruct fresh authoritative maps from the new I-Frame
	RelaySyncClosureVerifierV2 expected;
	expected.ApplyIFrame(iframe);

	auto diffEntitySets = [&](const auto& replicaMap, const auto& authMap) {
		for (const auto& [id, _] : replicaMap)
			if (!authMap.contains(id)) ++mReport.ghostEntities;
		for (const auto& [id, _] : authMap)
			if (!replicaMap.contains(id)) ++mReport.missingEntities;
	};

	diffEntitySets(mPlants, expected.mPlants);
	diffEntitySets(mZombies, expected.mZombies);
	diffEntitySets(mProjs, expected.mProjs);
	diffEntitySets(mLoot, expected.mLoot);
	diffEntitySets(mGrid, expected.mGrid);

	for (const auto& [id, auth] : expected.mPlants)
	{
		auto it = mPlants.find(id);
		if (it == mPlants.end()) continue;
		const auto& rep = it->second;
		if (rep.row != auth.row || rep.col != auth.col || rep.seedType != auth.seedType ||
			rep.hp != auth.hp || rep.armor != auth.armor ||
			rep.elemType != auth.elemType || rep.elemGaugeBp != auth.elemGaugeBp)
		{
			++mReport.plantFieldMismatches;
		}
	}

	for (const auto& [id, auth] : expected.mZombies)
	{
		auto it = mZombies.find(id);
		if (it == mZombies.end()) continue;
		const auto& rep = it->second;
		if (rep.kind != auth.kind || rep.helmType != auth.helmType ||
			rep.extraHelmType != auth.extraHelmType || rep.shieldType != auth.shieldType ||
			rep.bodyHp != auth.bodyHp || rep.helmHp != auth.helmHp ||
			rep.extraHelmHp != auth.extraHelmHp || rep.shieldHp != auth.shieldHp)
		{
			++mReport.zombieArmorMismatches;
		}
		if (rep.slot0Type != auth.slot0Type || rep.slot0Bp != auth.slot0Bp ||
			rep.slot1Type != auth.slot1Type || rep.slot1Bp != auth.slot1Bp ||
			rep.deathMarks != auth.deathMarks)
		{
			++mReport.zombieElementMismatches;
		}
		// Compare track visibility on all tracks included in the I-Frame nonZeroTracks
		for (const auto& [tIdx, authGroup] : auth.nonZeroTracks)
		{
			const auto repIt = rep.nonZeroTracks.find(tIdx);
			const int8_t repGroup = repIt != rep.nonZeroTracks.end() ? repIt->second : 0;
			if (repGroup != authGroup)
			{
				++mReport.zombieTrackMismatches;
				break;
			}
		}
	}
}

} // namespace RelaySyncV2
