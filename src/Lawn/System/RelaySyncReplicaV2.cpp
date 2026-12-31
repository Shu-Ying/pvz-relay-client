#include "WeatherOverlaySystem.h"
#include "MeteorShowerSideTable.h"
#include "SolarSageSideTable.h"
#include "TombRaiserSideTable.h"
#include "Lawn/System/EgyptSandstormSystem.h"
#include "RelaySyncReplicaV2.h"
#include "RelaySyncEncoderV2.h"

#include "ActiveGameConfig.h"
#include "BattleHud.h"
#include "BossActionRules.h"
#include "PuppeteerVisuals.h"
#include "Chat.h"
#include "ZombieStatusMeter.h"
#include "ZombieCcImmunitySideTable.h"
#include "WidescreenBush.h"
#include "BattleLighting.h"
#include "WeatherVfx.h"
#include "PlantProjection.h"
#include "ExtensionPlants.h"
#include "PlantElements.h"
#include "LawnEnvironment.h"
#include "LightningReed.h"
#include "PoolEffect.h"
#include "RelayClient.h"
#include "RelayCoop.h"
#include "RelaySpectatorView.h"
#include "SeedTrophyFrameStyle.h"
#include "ReanimationLawn.h"
#include "../Board.h"
#include "../Coin.h"
#include "../Plant.h"
#include "../Projectile.h"
#include "../SeedPacket.h"
#include "../Zombie.h"
#include "../../GameConstants.h"
#include "../../SexyAppFramework/imagelib/ImageLib.h"
#include "../../LawnApp.h"
#include "../../Resources.h"
#include "../../PvzpLib/PvzpCommon.h"
#include "../../PvzpLib/PvzpParticle.h"
#include "../../PvzpLib/Reanimator.h"
#include "../../SexyAppFramework/graphics/GLInterface.h"
#include "../../SexyAppFramework/graphics/Graphics.h"
#include "../../SexyAppFramework/widget/WidgetManager.h"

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
	WidescreenBush::BushAssets bushAssets;
	Board::DriftwoodArt driftwoodArt;
	std::array<std::unique_ptr<Reanimation>, static_cast<size_t>(ReanimationType::NUM_REANIMS)> bodies, heads;

	Reanimation* Get(ReanimationType type, bool head = false)
	{
		auto& pool = head ? heads : bodies;
		const auto idx = static_cast<size_t>(type);
		if (idx >= pool.size() || !gReanimatorDefArray || idx >= gReanimatorDefCount)
			return nullptr;
		if (!pool[idx])
		{
			if (type >= REANIM_BLOOMERANG && !gReanimatorDefArray[idx].mTracks.tracks)
			{
				if (!gReanimationParamArray || idx >= static_cast<size_t>(gReanimationParamArraySize) ||
					!ImageLib::HasExtension(gReanimationParamArray[idx].mReanimFileName))
					return nullptr;
			}
			ReanimatorEnsureDefinitionLoaded(type, false);
			if (!gReanimatorDefArray[idx].mTracks.count) return nullptr;
			auto r = std::make_unique<Reanimation>();
			r->ReanimationInitializeType(0.0f, 0.0f, type);
			pool[idx] = std::move(r);
		}
		auto* anim = pool[idx].get();
		anim->mOverlayMatrix.LoadIdentity();
		anim->mFrameBasePose = -1;
		anim->mFrameStart = 0;
		anim->mFrameCount = anim->mDefinition->mTracks.tracks[0].mTransforms.count;
		anim->mAnimTime = 0;
		anim->mAnimRate = 0;
		anim->mLoopType = REANIM_LOOP;
		anim->mColorOverride = Sexy::Color::White;
		anim->mEnableExtraAdditiveDraw = false;
		anim->mExtraAdditiveColor = Sexy::Color::Black;
		anim->mEnableExtraOverlayDraw = false;
		anim->mExtraOverlayColor = Sexy::Color::White;
		anim->mFilterEffect = FilterEffect::FILTER_EFFECT_NONE;
		for (int i = 0; i < anim->mDefinition->mTracks.count; ++i)
		{
			auto& track = anim->mTrackInstances[i];
			track.mImageOverride = nullptr;
			track.mTrackColor = Sexy::Color::White;
			track.mBlendCounter = track.mBlendTime = 0;
			track.mIgnoreClipRect = false;
			track.mIgnoreColorOverride = false;
			track.mIgnoreExtraAdditiveColor = false;
			if (track.mRenderGroup != RENDER_GROUP_NORMAL)
				anim->SetTrackRenderGroup(i, RENDER_GROUP_NORMAL);
		}
		return anim;
	}

	void Reset()
	{
		for (auto& p : bodies) p.reset();
		for (auto& p : heads) p.reset();
		bushAssets = {};
		driftwoodArt = {};
	}
};

ReplicaReanimCache& SharedReanimCache()
{
	static ReplicaReanimCache cache;
	return cache;
}

} // namespace

void ReplicaAnimation::Set(const AnimClip& sample, bool forceSnap)
{
	if (forceSnap)
	{
		blendLeft = 0.0f;
		blendDuration = 0;
		previousStart = sample.start;
		previousCount = sample.count;
		previousLoop = sample.loop;
		phase = sample.phase / 255.0f;
		previousPhase = phase;
		phaseError = 0.0f;
		clip = sample;
		return;
	}
	const bool same = clip.count && clip.start == sample.start && clip.count == sample.count && clip.loop == sample.loop;
	const float target = sample.phase / 255.0f;
	float delta = target - phase;
	if (sample.loop <= REANIM_LOOP_FULL_LAST_FRAME) delta = std::remainder(delta, 1.0f);
	const bool oneShotRestart = same && sample.loop > REANIM_LOOP_FULL_LAST_FRAME && target + 0.08f < phase;
	if (same && !oneShotRestart && std::abs(delta) < 0.12f)
		phaseError = delta;
	else
	{
		blendLeft = (!same && clip.count) ? sample.blend_ticks : 0.0f;
		blendDuration = sample.blend_ticks;
		previousStart = clip.start;
		previousCount = clip.count;
		previousLoop = clip.loop;
		previousPhase = phase;
		phase = target;
		phaseError = 0;
	}
	clip = sample;
}

void ReplicaAnimation::Advance(float seconds)
{
	blendLeft = std::max(0.0f, blendLeft - seconds * kTicksPerSec);
	if (!clip.count || !clip.rate_q8) return;
	const float step = seconds * Q8ToFloat(clip.rate_q8) / clip.count;
	const float limit = std::abs(step) * 0.15f;
	const float correction = std::clamp(phaseError * (1 - std::exp(-8 * seconds)), -limit, limit);
	phaseError -= correction;
	phase += step + correction;
	if (clip.loop <= REANIM_LOOP_FULL_LAST_FRAME)
		phase -= std::floor(phase);
	else
		phase = std::clamp(phase, 0.0f, 1.0f);
}

bool ReplicaAnimation::Apply(Reanimation& anim) const
{
	if (!clip.count || !anim.mDefinition || !anim.mDefinition->mTracks.count ||
		clip.start + clip.count > anim.mDefinition->mTracks.tracks[0].mTransforms.count)
		return false;
	if (anim.mTrackInstances && blendLeft > 0 && previousCount &&
		previousStart + previousCount <= anim.mDefinition->mTracks.tracks[0].mTransforms.count)
	{
		anim.mFrameStart = previousStart;
		anim.mFrameCount = previousCount;
		anim.mLoopType = static_cast<ReanimLoopType>(previousLoop);
		anim.mAnimTime = previousPhase;
		anim.StartBlend(blendDuration);
		for (int i = 0; i < anim.mDefinition->mTracks.count; ++i)
			if (anim.mTrackInstances[i].mBlendCounter)
				anim.mTrackInstances[i].mBlendCounter = static_cast<int>(std::ceil(blendLeft));
	}
	for (const auto& style : clip.styles)
	{
		if (!anim.mTrackInstances || style.index >= anim.mDefinition->mTracks.count) continue;
		anim.SetTrackRenderGroup(style.index, std::clamp<int>(style.group, RENDER_GROUP_HIDDEN, RENDER_GROUP_MAX));
		anim.mTrackInstances[style.index].mImageOverride = RelaySpectatorView::ResolveOverrideImage(style.image);
	}
	anim.mFrameStart = clip.start;
	anim.mFrameCount = clip.count;
	anim.mAnimRate = Q8ToFloat(clip.rate_q8);
	anim.mLoopType = static_cast<ReanimLoopType>(clip.loop);
	anim.mAnimTime = phase;
	return true;
}

void ReplicaPlant::SetClips(const PlantClips& clips)
{
	for (size_t i = 0; i < clips.size(); ++i)
		animations[i].Set(clips[i]);
}

bool ReplicaPlant::IsLiftedDrawLayer() const
{
	const auto eff = (seedType == SEED_IMITATER && imitaterType < NUM_SEEDS_IN_CHOOSER)
		? static_cast<SeedType>(imitaterType) : static_cast<SeedType>(seedType);
	if (eff == SEED_SQUASH)
		return actionTag == STATE_SQUASH_RISING || actionTag == STATE_SQUASH_FALLING;
	if (eff == SEED_UMBRELLA)
		return actionTag == STATE_UMBRELLA_REFLECTING;
	return false;
}

void ResetReplicaRendererCache()
{
	SharedReanimCache().Reset();
}

Sexy::Color ReplicaPlantArmorColor()
{
	return BattleHud::COLOR_PUMPKIN_ARMOR;
}

Sexy::Color ReplicaPlantHpColor(float ratio)
{
	return BattleHud::PlantHpColor(ratio);
}

Sexy::Color ReplicaZombieHpColor()
{
	return BattleHud::COLOR_ZOMBIE_HP;
}

Sexy::Color ReplicaZombieShieldColor()
{
	return BattleHud::COLOR_ARMOR_T2;
}

std::pair<Sexy::Color, Sexy::Color> ReplicaZombieHelmetColors()
{
	return {BattleHud::COLOR_ARMOR_T1, BattleHud::COLOR_ARMOR_T1_ALT};
}

Sexy::Color ReplicaElementColor(uint8_t elemType)
{
	return BattleHud::ElementColor(static_cast<ElementType>(elemType));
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
	case ZOMBIE_TOMB_RAISER:
		return ExtensionPlants::TombRaiserAvailable() ? REANIM_TOMB_RAISER : REANIM_ZOMBIE;
	case ZOMBIE_PUPPETEER:
		return ExtensionPlants::PuppeteerAvailable() ? REANIM_PUPPETEER : REANIM_ZOMBIE;
	case ZOMBIE_PUPPET:
		return ExtensionPlants::PuppeteerAvailable() ? REANIM_PUPPET : REANIM_ZOMBIE;
	default:
		return REANIM_ZOMBIE;
	}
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

Sexy::Image* ProjectileSprite(uint8_t kind, uint16_t visualFlags, float& outScale)
{
	outScale = 1.0f;
	switch (static_cast<ProjectileType>(kind))
	{
	case PROJECTILE_SNOWPEA: return IMAGE_PROJECTILESNOWPEA;
	case PROJECTILE_CABBAGE: return IMAGE_REANIM_CABBAGEPULT_CABBAGE;
	case PROJECTILE_MELON:
		if (visualFlags & ProjVariant) outScale = MelonPultStars::GiantDrawScale;
		return IMAGE_REANIM_MELONPULT_MELON;
	case PROJECTILE_WINTERMELON: return IMAGE_REANIM_WINTERMELON_PROJECTILE;
	case PROJECTILE_KERNEL: outScale = 0.95f; return IMAGE_REANIM_CORNPULT_KERNAL;
	case PROJECTILE_BUTTER: outScale = 0.8f; return IMAGE_REANIM_CORNPULT_BUTTER;
	case PROJECTILE_STAR:
		if (visualFlags & ProjVariant) outScale = 1.45f;
		return IMAGE_PROJECTILE_STAR;
	case PROJECTILE_SPIKE: return IMAGE_PROJECTILECACTUS;
	case PROJECTILE_PUFF:
		if (visualFlags & ProjTidal) outScale = 1.25f;
		return IMAGE_PUFFSHROOM_PUFF1;
	case PROJECTILE_COBBIG: outScale = (visualFlags & ProjCobArtillery) ? 0.9f : 0.72f; return IMAGE_REANIM_COBCANNON_COB;
	case PROJECTILE_BASKETBALL: outScale = 1.1f; return IMAGE_REANIM_ZOMBIE_CATAPULT_BASKETBALL;
	case PROJECTILE_MAGNET_SCRAP: outScale = 0.5f; return IMAGE_REANIM_ZOMBIE_BUCKET3;
	case PROJECTILE_PRIMAL_PEA:
	{
		auto* img = Projectile::RockImage((visualFlags & ProjVariant) ? 1 : 0);
		if (img && img->GetCelWidth() > 0)
			outScale = ((visualFlags & ProjVariant) ? 41.0f : 30.0f) / static_cast<float>(img->GetCelWidth());
		return img;
	}
	case PROJECTILE_FIREBALL:
	case PROJECTILE_PEA:
	case PROJECTILE_ZOMBIE_PEA:
	default:
		return IMAGE_PROJECTILEPEA;
	}
}

uint8_t ReplicaDamageIndex(int hp, int maxHp)
{
	if (maxHp <= 0 || hp >= maxHp)
		return 0;
	if (hp < maxHp / 3)
		return 2;
	if (hp < (maxHp * 2) / 3)
		return 1;
	return 0;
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
			mRenderTick = std::max(mRenderTick, targetTick);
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

ReplicaVaseDropEval ComputeReplicaVaseDropVisual(uint16_t hp, uint32_t authTick, double renderTickF, int carrierFrameCount) noexcept
{
	ReplicaVaseDropEval out{};
	if (hp == 0)
		return out;
	const float travel = static_cast<float>(GridItem::VaseCarrierTravelTicks);
	const float baseCounter = static_cast<float>(static_cast<int>(hp) - 1000);
	const float deltaTicks = static_cast<float>(std::clamp(renderTickF - static_cast<double>(authTick), -15.0, 20.0));
	out.smoothCounter = std::clamp(baseCounter + deltaTicks, -travel, travel);
	out.altitude = std::abs(out.smoothCounter) * 8.0f;
	out.descending = out.smoothCounter < 0.0f;
	const float frameSpan = static_cast<float>(std::max(1, carrierFrameCount));
	if (out.descending)
	{
		const float elapsedSec = std::max(0.0f, out.smoothCounter + travel) * 0.01f;
		out.animTime = std::fmod((elapsedSec * 24.0f) / frameSpan, 1.0f);
		if (out.animTime < 0.0f) out.animTime += 1.0f;
	}
	else
	{
		const float elapsedSec = out.smoothCounter * 0.01f;
		out.animTime = std::clamp((elapsedSec * 36.0f) / frameSpan, 0.0f, 1.0f);
	}
	return out;
}

float ComputeSpritePhase(const CustomSpriteEntry& sprite, float frameValue, int frameStart, int frameCount) noexcept
{
	if ((sprite.flags & SpriteAbsoluteFrame) != 0)
	{
		const float denom = static_cast<float>(std::max(1, frameCount - 1));
		return std::clamp((frameValue - static_cast<float>(frameStart)) / denom, 0.0f, 1.0f);
	}
	return std::clamp(frameValue / 1000.0f, 0.0f, 1.0f);
}

float InterpolateSpriteFrameValue(float prevFrame, float targetFrame, float lerp, uint8_t flags) noexcept
{
	const float t = std::clamp(lerp, 0.0f, 1.0f);
	if ((flags & SpriteAbsoluteFrame) == 0)
	{
		float forwardDelta = targetFrame - prevFrame;
		if (forwardDelta < 0.0f)
			forwardDelta += 1000.0f;
		if (forwardDelta <= 500.0f)
		{
			float wrapped = std::fmod(prevFrame + forwardDelta * t, 1000.0f);
			if (wrapped < 0.0f)
				wrapped += 1000.0f;
			return wrapped;
		}
		return targetFrame;
	}
	return targetFrame >= prevFrame ? (prevFrame + (targetFrame - prevFrame) * t) : targetFrame;
}

std::pair<float, float> ComputeReplicaBossBackArmOffset(uint8_t zombiePhase, int bossPhase, int actionRow, int actionCol) noexcept
{
	if (zombiePhase == PHASE_BOSS_DROP_RV)
	{
		const int targetRow = std::clamp(actionRow, 0, 3);
		const int targetCol = std::clamp(actionCol, BossActionRules::RvMinCol(), MAX_GRID_SIZE_X - 3);
		return {
			static_cast<float>(targetCol) * 80.0f,
			static_cast<float>(targetRow - 1) * 85.0f - static_cast<float>(targetCol) * 20.0f
		};
	}
	if (zombiePhase == PHASE_BOSS_BUNGEES_ENTER ||
		zombiePhase == PHASE_BOSS_BUNGEES_DROP ||
		zombiePhase == PHASE_BOSS_BUNGEES_LEAVE)
	{
		const int minCol = BossActionRules::BungeeMinCol(std::clamp(bossPhase, 1, 3));
		const bool legacy = actionRow == 0;
		const int targetCol = legacy
			? std::max(minCol, 1 + std::clamp(actionCol, 0, 2))
			: std::clamp(actionCol, minCol, MAX_GRID_SIZE_X - 1);
		return {static_cast<float>(targetCol) * 80.0f - 23.0f, 0.0f};
	}
	return {0.0f, 0.0f};
}

// ============================================================================
// ReplicaWorld
// ============================================================================

namespace
{

int RenderOrderForParticleBucket(uint8_t bucket) noexcept
{
	if (bucket <= 5)
		return Board::MakeRenderOrder(RENDER_LAYER_PARTICLE, static_cast<int>(bucket), 0);
	if (bucket == ParticleLayerGround)
		return RENDER_LAYER_GROUND;
	if (bucket == ParticleLayerAboveFog)
		return RENDER_LAYER_FOG + 1000;
	return RENDER_LAYER_TOP;
}

uint8_t ParticleBucketFromRenderOrder(int renderOrder) noexcept
{
	if (renderOrder < RENDER_LAYER_LAWN)
		return ParticleLayerGround;
	if (renderOrder >= RENDER_LAYER_FOG)
		return ParticleLayerAboveFog;
	if (renderOrder >= RENDER_LAYER_TOP)
		return ParticleLayerTop;
	return static_cast<uint8_t>(std::clamp((renderOrder - RENDER_LAYER_LAWN) / RENDER_LAYER_ROW_OFFSET, 0, 5));
}

} // namespace

ReplicaWorld::ReplicaWorld() = default;
ReplicaWorld::~ReplicaWorld()
{
	ResetReplicaParticles();
}
ReplicaWorld::ReplicaWorld(ReplicaWorld&&) noexcept = default;
ReplicaWorld& ReplicaWorld::operator=(ReplicaWorld&&) noexcept = default;

void ReplicaWorld::ResetReplicaParticles()
{
	if (mParticleHolder)
	{
		mParticleHolder->DisposeHolder();
		mParticleHolder.reset();
	}
	mParticleTickAccum = 0.0f;
	mDerivedParticles.clear();
	mShakeCounter = 0;
	mShakeAmountX = 0;
	mShakeAmountY = 0;
	mIceBlasts.clear();
	mBurnAsh.clear();
}

PvzpParticleHolder* ReplicaWorld::EnsureParticleHolder()
{
	if (!mParticleHolder)
	{
		mParticleHolder = std::make_unique<PvzpParticleHolder>();
		mParticleHolder->InitializeHolder();
	}
	return mParticleHolder.get();
}

PvzpParticleSystem* ReplicaWorld::SpawnReplicaParticle(ParticleEffect effect, float x, float y, uint8_t layerBucket,
	uint8_t imageOverrideId, const Sexy::Color* colorOverride, float scaleOverride, bool isDerived)
{
	const int idx = static_cast<int>(effect);
	if (!gParticleDefArray || idx < 0 || idx >= gParticleDefCount)
		return nullptr;
	PvzpParticleHolder* holder = EnsureParticleHolder();
	if (!holder)
		return nullptr;

	// Enforce replica-private particle system capacity; P0 explosions evict oldest non-derived system if full.
	size_t activeCount = 0;
	PvzpParticleSystem* oldestVictim = nullptr;
	for (PvzpParticleSystem* ps : holder->mParticleSystems)
	{
		if (!ps || ps->mDead) continue;
		++activeCount;
		if (!oldestVictim && !ps->mIsAttachment)
			oldestVictim = ps;
	}
	if (activeCount >= MaxReplicaParticleSystems)
	{
		if (ClassifyParticleEffect(effect) == ParticleSyncClass::Burst_P0 && oldestVictim)
		{
			oldestVictim->ParticleSystemDie();
			holder->mParticleSystems.DataArrayFree(oldestVictim);
		}
		else
		{
			return nullptr;
		}
	}

	const int renderOrder = RenderOrderForParticleBucket(layerBucket);
	// Strictly allocate directly on replica-private mParticleHolder — NEVER via LawnApp::AddPvzpParticle.
	PvzpParticleSystem* sys = holder->AllocParticleSystem(x, y, renderOrder, effect);
	if (!sys)
		return nullptr;
	sys->mIsAttachment = isDerived;
	if (imageOverrideId != 0)
	{
		if (Sexy::Image* img = RelaySpectatorView::ResolveOverrideImage(imageOverrideId))
			sys->OverrideImage(nullptr, img);
	}
	if (colorOverride && *colorOverride != Sexy::Color::White)
		sys->OverrideColor(nullptr, *colorOverride);
	if (std::abs(scaleOverride - 1.0f) > 0.01f)
		sys->OverrideScale(nullptr, scaleOverride);
	return sys;
}

size_t ReplicaWorld::ActiveReplicaParticleCount() const
{
	if (!mParticleHolder)
		return 0;
	size_t count = 0;
	for (const PvzpParticleSystem* ps : mParticleHolder->mParticleSystems)
	{
		if (ps && !ps->mDead)
			++count;
	}
	return count;
}

bool ReplicaWorld::HasActiveReplicaParticle(ParticleEffect effect) const
{
	if (!mParticleHolder)
		return false;
	for (const PvzpParticleSystem* ps : mParticleHolder->mParticleSystems)
	{
		if (ps && !ps->mDead && ps->mEffectType == effect)
			return true;
	}
	return false;
}

size_t ReplicaWorld::ActiveIceBlastCount() const
{
	size_t count = 0;
	for (const auto& ib : mIceBlasts)
	{
		if (ib.timer > 0)
			++count;
	}
	return count;
}

void ReplicaWorld::UpdateDerivedReplicaParticles()
{
	if (!gParticleDefArray || gParticleDefCount <= 0)
		return;
	const BackgroundType scene = SceneBackground();
	const bool pool = scene == BACKGROUND_3_POOL || scene == BACKGROUND_4_FOG;
	const bool roof = scene == BACKGROUND_5_ROOF || scene == BACKGROUND_6_BOSS;
	const uint8_t weatherKind = mEnvHud.terrain ? mEnvHud.terrain->weather_kind : 0;
	const bool frozenPool = (weatherKind & WeatherSnowDetails) != 0 && mEnvHud.terrain->snow_frozen_pool != 0;

	std::unordered_set<uint64_t> activeKeys;
	auto syncDerived = [&](uint64_t key, ParticleEffect eff, float x, float y, uint8_t bucket) {
		activeKeys.insert(key);
		auto it = mDerivedParticles.find(key);
		if (it != mDerivedParticles.end() && mParticleHolder)
		{
			if (auto* ps = mParticleHolder->mParticleSystems.DataArrayTryToGet(it->second); ps && !ps->mDead)
			{
				ps->SystemMove(x, y);
				return;
			}
			mDerivedParticles.erase(it);
		}
		if (auto* ps = SpawnReplicaParticle(eff, x, y, bucket, 0, nullptr, 1.0f, true))
		{
			mDerivedParticles[key] = mParticleHolder->mParticleSystems.DataArrayGetID(ps);
		}
	};

	const bool lowFxSnowTrail = (gLawnApp && gLawnApp->mClientSettings.mReduceHighWaveEffects) || mProjectiles.size() > 24u;
	for (const auto& [_, pr] : mProjectiles)
	{
		if (!pr.visible) continue;
		if (pr.kind == PROJECTILE_SNOWPEA && !lowFxSnowTrail)
			syncDerived((1ULL << 32) | pr.id, PARTICLE_SNOWPEA_TRAIL, pr.xVis + 12.0f, pr.yVis + pr.zVis + 12.0f, pr.row);
		else if (pr.kind == PROJECTILE_PUFF)
			syncDerived((2ULL << 32) | pr.id, PARTICLE_PUFFSHROOM_TRAIL, pr.xVis + 12.0f, pr.yVis + pr.zVis + 12.0f, pr.row);
	}
	for (const auto& [_, p] : mPlants)
	{
		const auto eff = (p.seedType == SEED_IMITATER && p.imitaterType < NUM_SEEDS_IN_CHOOSER)
			? static_cast<SeedType>(p.imitaterType) : static_cast<SeedType>(p.seedType);
		const float px = p.hasRollPos ? p.rollX : static_cast<float>(LAWN_XMIN + p.col * LAWN_TILE_WIDTH);
		const float py = p.hasRollPos ? p.rollY : static_cast<float>(LawnEnvironment::GridDrawY(p.col, p.row, pool, roof));
		if (eff == SEED_PLANTERN && (p.starAndFlags & 0x40u) == 0)
			syncDerived((3ULL << 32) | p.id, PARTICLE_LANTERN_SHINE, px + 40.0f, py + 40.0f, p.row);
		else if (eff == SEED_GRAVEBUSTER)
			syncDerived((4ULL << 32) | p.id, PARTICLE_GRAVE_BUSTER, px + 40.0f, py + 45.0f, p.row);
	}
	for (const auto& [_, z] : mZombies)
	{
		if ((z.kind == ZOMBIE_ZAMBONI || z.kind == ZOMBIE_CATAPULT) &&
			((z.bodyMaxHp > 0 && z.bodyHp * 2 < z.bodyMaxHp) || z.dying))
			syncDerived((5ULL << 32) | z.id, PARTICLE_ZAMBONI_SMOKE, z.xVis + 55.0f, z.yVis + 35.0f, z.row);
		else if (!z.dying && z.kind == ZOMBIE_DIGGER && z.altitude < -10.0f)
			syncDerived((6ULL << 32) | z.id, PARTICLE_DIGGER_TUNNEL, z.xVis + 40.0f, z.yVis + 85.0f, z.row);
	}
	for (const auto& [_, gi] : mGridItems)
	{
		if (gi.kind == GRIDITEM_PORTAL_CIRCLE || gi.kind == GRIDITEM_PORTAL_SQUARE)
		{
			const float gx = static_cast<float>(LAWN_XMIN + gi.col * LAWN_TILE_WIDTH + 40);
			const float gy = static_cast<float>(LawnEnvironment::GridDrawY(gi.col, gi.row, pool, roof) + 45);
			syncDerived((7ULL << 32) | gi.id,
				gi.kind == GRIDITEM_PORTAL_CIRCLE ? PARTICLE_PORTAL_CIRCLE : PARTICLE_PORTAL_SQUARE,
				gx, gy, gi.row);
		}
	}
	if (mEnvHud.terrain)
	{
		for (const auto& lane : mEnvHud.terrain->ice_lanes)
		{
			if (lane.min_x_q4 > 0)
			{
				const float ix = Q4ToFloat(lane.min_x_q4);
				const float iy = static_cast<float>(LawnEnvironment::GridDrawY(0, lane.row, pool, roof) + 40);
				syncDerived((8ULL << 32) | lane.row, PARTICLE_ICE_SPARKLE, ix, iy, ParticleLayerGround);
			}
		}
	}
	for (const auto& sp : mCustomSprites.entries)
	{
		if (sp.asset_hash == REANIM_BOSS_FIREBALL || sp.asset_hash == REANIM_BOSS_ICEBALL)
		{
			const auto [sx, sy] = InterpolatedSpritePos(sp);
			const uint8_t bucket = (sp.flags & SpriteRowSorted) != 0 && DecodeSpriteRowBucket(sp.flags) < 6
				? DecodeSpriteRowBucket(sp.flags) : ParticleLayerTop;
			syncDerived((9ULL << 32) | sp.sprite_id,
				sp.asset_hash == REANIM_BOSS_FIREBALL ? PARTICLE_FIREBALL_TRAIL : PARTICLE_ICEBALL_TRAIL,
				sx + 80.0f, sy + 80.0f, bucket);
		}
	}
	if (pool && !frozenPool)
		syncDerived((10ULL << 32) | 1ULL, PARTICLE_POOL_SPARKLY, 450.0f, 380.0f, ParticleLayerGround);

	for (auto it = mDerivedParticles.begin(); it != mDerivedParticles.end();)
	{
		if (!activeKeys.contains(it->first))
		{
			if (mParticleHolder)
			{
				if (auto* ps = mParticleHolder->mParticleSystems.DataArrayTryToGet(it->second))
					ps->ParticleSystemDie();
			}
			it = mDerivedParticles.erase(it);
		}
		else
		{
			++it;
		}
	}
}

void ReplicaWorld::DrawReplicaParticleBucket(Sexy::Graphics& g, uint8_t bucket, bool radialLantern) const
{
	if (!mParticleHolder)
		return;
	for (PvzpParticleSystem* ps : mParticleHolder->mParticleSystems)
	{
		if (!ps || ps->mDead)
			continue;
		if (radialLantern && ps->mEffectType == PARTICLE_LANTERN_SHINE)
			continue;
		if (ParticleBucketFromRenderOrder(ps->mRenderOrder) == bucket)
			ps->Draw(&g);
	}
}

void ReplicaWorld::Reset(uint8_t seatIndex, bool coopMode)
{
	mSeatIndex = seatIndex & 3u;
	mCoopMode = coopMode;
	mHasAnchor = false;
	mEpochId = 0;
	mLastSeq = 0;
	mHighestSeenSeq = 0;
	mLastBoardTick = 0;
	mNextStormDustMs = 0;
	mSandstorms.clear();
	mLastFrameReceivedMs = 0;
	mMowerMask = 0;
	mClock.Reset(coopMode);
	mEnvHud = {};
	mCoopExt = {};
	mCustomSprites = {};
	mWeatherAnim = {};
	mPlants.clear();
	mZombies.clear();
	mProjectiles.clear();
	mPendingProjectiles.clear();
	mLoot.clear();
	mGridItems.clear();
	mEffects.clear();
	mCcStates.clear();
	mCcPopups.clear();
	mAudioQueue.clear();
	mNextCueMs.fill(0);
	mReorderBuf.clear();
	mGapDetectedAtMs = 0;
	mLastNackSentMs = 0;
	mPoolCounter = 0;
	mFullPool = false;
	ResetBushState();
	ResetReplicaParticles();
	mSpriteInterp.clear();
	mStats = {};
}

void ReplicaWorld::ClearTransientVisualsOnSeatSwitch()
{
	ResetReplicaParticles();
	mSpriteInterp.clear();
	mWeatherAnim.blowOutSec = 0.0f;
	mCcPopups.clear();
}

void ReplicaWorld::ReconcileSpriteInterpolation()
{
	std::unordered_set<uint16_t> alive;
	alive.reserve(mCustomSprites.entries.size());
	for (const auto& sp : mCustomSprites.entries)
	{
		alive.insert(sp.sprite_id);
		const float nx = Q4ToFloat(sp.x_q4);
		const float ny = Q4ToFloat(sp.y_q4);
		const float nf = static_cast<float>(sp.frame_idx);
		auto it = mSpriteInterp.find(sp.sprite_id);
		if (it != mSpriteInterp.end() && it->second.assetHash == sp.asset_hash &&
			std::hypot(nx - it->second.x, ny - it->second.y) <= 160.0f)
		{
			auto& st = it->second;
			st.prevX = st.x;
			st.prevY = st.y;
			st.targetX = nx;
			st.targetY = ny;
			st.prevFrame = st.frame;
			st.targetFrame = nf;
			st.lerp = 0.0f;
			st.flags = sp.flags;
		}
		else
		{
			mSpriteInterp[sp.sprite_id] = SpriteInterpState{
				nx, ny, nx, ny, nx, ny, nf, nf, nf, 1.0f, sp.asset_hash, sp.flags
			};
		}
	}
	for (auto it = mSpriteInterp.begin(); it != mSpriteInterp.end();)
	{
		if (!alive.contains(it->first)) it = mSpriteInterp.erase(it);
		else ++it;
	}
}

std::pair<float, float> ReplicaWorld::InterpolatedSpritePos(const CustomSpriteEntry& sprite) const
{
	if (auto it = mSpriteInterp.find(sprite.sprite_id); it != mSpriteInterp.end() && it->second.assetHash == sprite.asset_hash)
		return {it->second.x, it->second.y};
	return {Q4ToFloat(sprite.x_q4), Q4ToFloat(sprite.y_q4)};
}

float ReplicaWorld::InterpolatedSpriteFrame(const CustomSpriteEntry& sprite) const
{
	if (auto it = mSpriteInterp.find(sprite.sprite_id); it != mSpriteInterp.end() && it->second.assetHash == sprite.asset_hash)
		return it->second.frame;
	return static_cast<float>(sprite.frame_idx);
}

std::pair<float, float> ReplicaWorld::SpriteVisualPos(uint16_t spriteId) const
{
	if (auto it = mSpriteInterp.find(spriteId); it != mSpriteInterp.end())
		return {it->second.x, it->second.y};
	return {0.0f, 0.0f};
}

bool ReplicaWorld::IsBushEnabledScene(BackgroundType bg, bool fullPool, uint8_t mapTheme)
{
	WidescreenBush::BushContext ctx{};
	ctx.background = bg;
	ctx.gameMode = GameMode::GAMEMODE_ADVENTURE;
	ctx.fullPool = fullPool;
	ctx.mapTheme = mapTheme;
	return WidescreenBush::GetWidescreenBushProfile(ctx).IsEnabled();
}

MapTheme ReplicaWorld::EffectiveRemoteMapTheme() const
{
	if (!mEnvHud.terrain || (mEnvHud.terrain->weather_kind & WeatherMapTheme) == 0)
		return MapTheme::Classic;
	const MapTheme theme = MapThemeManager::FromUint8(mEnvHud.terrain->map_theme);
	const BackgroundType scene = SceneBackground();
	if (theme == MapTheme::Classic || !MapThemeManager::IsCompatibleWithBackground(theme, scene) ||
		!MapThemeManager::IsThemeInstalled(theme) || MapThemeManager::IsLoadFailed(theme))
		return MapTheme::Classic;
	return theme;
}

void ReplicaWorld::SetFullPool(bool fullPool)
{
	if (mFullPool == fullPool)
		return;
	mFullPool = fullPool;
	if (!IsBushEnabledScene(SceneBackground(), mFullPool, MapThemeManager::ToUint8(EffectiveRemoteMapTheme())))
		ResetBushState();
}

void ReplicaWorld::ResetBushState()
{
	mBush.Reset();
	mPendingBushRustleSound = false;
}

bool ReplicaWorld::TakePendingBushRustleSound()
{
	const bool pending = mPendingBushRustleSound;
	mPendingBushRustleSound = false;
	return pending;
}

std::vector<LawnEnvironment::LightSource> ReplicaWorld::BuildLightningLightSources(bool pool, bool roof) const
{
	std::vector<LawnEnvironment::LightSource> lights;
	for (const auto& [_, p] : mPlants)
	{
		if (p.hp <= 0 || (p.visualFlags & PlantVisualSquished) || (p.starAndFlags & 0x10u) ||
			!ValidReplicaPlant(p.seedType, p.imitaterType, p.col, p.row))
			continue;
		int radius = 0;
		switch (static_cast<SeedType>(p.seedType))
		{
		case SEED_PLANTERN: radius = 4 * LAWN_TILE_WIDTH; break;
		case SEED_TORCHWOOD: radius = 3 * LAWN_TILE_WIDTH; break;
		case SEED_TWINSUNFLOWER: radius = 2 * LAWN_TILE_WIDTH; break;
		case SEED_SUNFLOWER:
		case SEED_PRIMAL_SUNFLOWER: radius = LAWN_TILE_WIDTH * 3 / 2; break;
		case SEED_SUNSHROOM: radius = p.actionTag == STATE_SUNSHROOM_BIG ? (LAWN_TILE_WIDTH * 3 / 2) : LAWN_TILE_WIDTH; break;
		default: break;
		}
		if (radius > 0)
		{
			const int px = LAWN_XMIN + p.col * LAWN_TILE_WIDTH + LAWN_TILE_WIDTH / 2;
			const int py = LawnEnvironment::GridDrawY(p.col, p.row, pool, roof) + 45;
			lights.push_back({px, py, radius});
		}
	}
	return lights;
}

bool ReplicaWorld::IsPointInLightningDarkness(float x, float y, int darkAlpha,
	std::span<const LawnEnvironment::LightSource> lights) const
{
	return PuppeteerVisuals::InDarkness(x, y, darkAlpha, lights);
}

bool ReplicaWorld::IsPointInFog(float x, float y, bool accelerated) const
{
	if (!mEnvHud.terrain || (mEnvHud.terrain->weather_kind & WeatherFog) == 0)
		return false;
	const auto& t = *mEnvHud.terrain;
	const LawnEnvironment::Fog fog{
		std::clamp<int>(t.fog_left, LawnEnvironment::FogLeftMin, LawnEnvironment::FogLeftMax),
		std::clamp(Q4ToFloat(t.fog_offset_q4), 0.0f, static_cast<float>(LawnEnvironment::MaxFogOffset)),
		static_cast<int>(SmoothRenderTick() % LawnEnvironment::FogPeriod)
	};
	int col = 0, row = 0;
	return LawnEnvironment::FogCellAt(fog, accelerated, x, y, col, row) && t.fog_alpha[col * 7 + row] > 0;
}

bool ReplicaWorld::IsCellOccluded(int col, int row, bool pool, bool roof, bool accelerated,
	int darkAlpha, std::span<const LawnEnvironment::LightSource> lights, bool fogEnabled) const
{
	const float cx = static_cast<float>(LAWN_XMIN + col * LAWN_TILE_WIDTH + LAWN_TILE_WIDTH / 2);
	const float cy = static_cast<float>(LawnEnvironment::GridDrawY(col, row, pool, roof) + 45);
	return (fogEnabled && IsPointInFog(cx, cy, accelerated)) ||
		IsPointInLightningDarkness(cx, cy, darkAlpha, lights);
}

bool ReplicaWorld::IsCellOccluded(int col, int row, bool accelerated) const
{
	if (!mHasAnchor || !mEnvHud.terrain)
		return false;
	const uint8_t weatherKind = mEnvHud.terrain->weather_kind;
	const bool fogEnabled = (weatherKind & WeatherFog) != 0;
	const bool lightning = (weatherKind & WeatherLightning) != 0;
	const int darkAlpha = lightning ? mEnvHud.terrain->dark_alpha : 0;
	if (!fogEnabled && darkAlpha < 180)
		return false;
	const BackgroundType scene = SceneBackground();
	const bool pool = scene == BACKGROUND_3_POOL || scene == BACKGROUND_4_FOG;
	const bool roof = scene == BACKGROUND_5_ROOF || scene == BACKGROUND_6_BOSS;
	const auto lights = darkAlpha >= 180 ? BuildLightningLightSources(pool, roof) : std::vector<LawnEnvironment::LightSource>{};
	return IsCellOccluded(col, row, pool, roof, accelerated, darkAlpha, lights, fogEnabled);
}

bool ReplicaWorld::ShouldSuppressZombieHud(const ReplicaZombie& z, bool bushEnabled, bool bushlessWide,
	int darkAlpha, std::span<const LawnEnvironment::LightSource> lights, bool fogEnabled, bool accelerated) const
{
	if (z.kind == ZOMBIE_BOSS || z.dying || z.bodyHp <= 0 || z.bodyMaxHp <= 0)
		return true;
	const bool bush = bushEnabled && mBush.IsRowActive(z.row) && z.xVis > WidescreenBush::kHudSuppressX;
	const float op = ComputeRightEdgeOpacity(z.xVis, z.spawnFadeTicks, bushlessWide);
	const float cx = z.xVis + 44.0f;
	const float cy = z.yVis - z.altitude + 55.0f;
	return !PuppeteerVisuals::Visible(z.kind == ZOMBIE_PUPPETEER ? z.altitude : 0.0f,
		fogEnabled && IsPointInFog(cx, cy, accelerated),
		IsPointInLightningDarkness(cx, cy, darkAlpha, lights), bush, op * 255.0f);
}

void ReplicaWorld::UpdateBushSimulation(float dt)
{
	const BackgroundType scene = SceneBackground();
	const uint8_t remoteThemeId = MapThemeManager::ToUint8(EffectiveRemoteMapTheme());
	if (!IsBushEnabledScene(scene, mFullPool, remoteThemeId))
	{
		if (mBush.mInitialized || mBush.mVisibilityAlpha > 0.0f || !mBush.mLeaves.empty())
			mBush.Reset();
		mPendingBushRustleSound = false;
		return;
	}
	const bool snow = mEnvHud.terrain && (mEnvHud.terrain->weather_kind & WeatherSnow) != 0;
	mBush.Configure({scene, GAMEMODE_ADVENTURE, mFullPool, snow, remoteThemeId});
	mBush.UpdateVisibility(dt, false);
	mBush.UpdateTimers(dt);

	for (const auto& [_, z] : mZombies)
	{
		if (z.dying || z.kind == ZOMBIE_BOSS || !mBush.IsRowActive(z.row))
			continue;
		if (z.xVis >= 775.0f && z.xVis <= 825.0f)
		{
			if (mBush.mTriggeredZombies.insert(z.id).second)
			{
				bool playSound = false;
				mBush.TriggerRustle(z.row, playSound);
				if (playSound)
					mPendingBushRustleSound = true;
			}
		}
	}
	if (mBush.mTriggeredZombies.size() > 128)
	{
		std::erase_if(mBush.mTriggeredZombies, [this](uint32_t id) {
			const auto it = mZombies.find(static_cast<uint16_t>(id));
			return it == mZombies.end() || it->second.dying || it->second.xVis < 760.0f;
		});
	}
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

std::optional<WeatherOverlaySystem::Kind> ReplicaWorld::SyncedWeather() const
{
	if (!mHasAnchor || !mEnvHud.terrain)
		return std::nullopt;
	const auto& t = *mEnvHud.terrain;
	if ((t.weather_kind & WeatherSnowDetails) == 0)
		return std::nullopt;
	const unsigned raw = (t.snow_slide_columns >> 9) & 0x7u;
	if (raw == 0u && (t.weather_kind & WeatherSnow) != 0)
		return std::nullopt; // Legacy STAGE_MOD_SNOW_SKATING, not unified weather
	if (raw > 5u)
		return std::nullopt;
	return WeatherOverlaySystem::Decode(raw);
}

bool ReplicaWorld::SyncedFrozenPool() const
{
	if (!mHasAnchor || !mEnvHud.terrain)
		return false;
	const auto& t = *mEnvHud.terrain;
	return (t.weather_kind & WeatherSnowDetails) != 0 && t.snow_frozen_pool != 0;
}

std::optional<WeatherOverlaySystem::HudPhaseInfo> ReplicaWorld::SyncedWeatherInfo() const
{
	const auto synced = SyncedWeather();
	if (!synced)
		return std::nullopt;
	WeatherOverlaySystem::HudPhaseInfo info{};
	info.kind = *synced;
	info.frozenPool = SyncedFrozenPool();
	if (mWeatherAnim.hasSample && static_cast<WeatherOverlaySystem::Kind>(mWeatherAnim.kind) == *synced)
	{
		info.phase = static_cast<WeatherOverlaySystem::Phase>(mWeatherAnim.phase);
		info.remainingSec = mWeatherAnim.remainingSec;
		info.totalSec = mWeatherAnim.totalSec;
	}
	return info;
}

WeatherOverlaySystem::TransitionVisual ReplicaWorld::SyncedWeatherVisual() const
{
	const auto synced = SyncedWeather();
	if (!synced || *synced == WeatherOverlaySystem::Kind::Clear)
		return {0.0f, 0.0f, false};
	if (!mWeatherAnim.hasSample || static_cast<WeatherOverlaySystem::Kind>(mWeatherAnim.kind) != *synced)
		return {1.0f, 0.0f, false};
	const auto ph = static_cast<WeatherOverlaySystem::Phase>(mWeatherAnim.phase);
	if (ph == WeatherOverlaySystem::Phase::OnsetClear)
		return {0.0f, 0.0f, false};
	if (ph == WeatherOverlaySystem::Phase::BloverCleared)
	{
		const float maxBlow = static_cast<float>(WeatherOverlaySystem::kBlowOutTicks) * 0.01f;
		if (mWeatherAnim.blowOutSec > 0.001f && maxBlow > 0.0f)
		{
			const float p = std::clamp(1.0f - mWeatherAnim.blowOutSec / maxBlow, 0.0f, 1.0f);
			const float fade = (1.0f - p) * (1.0f - p);
			return {fade, p, true};
		}
		return {0.0f, 1.0f, false};
	}
	const float maxFade = static_cast<float>(WeatherOverlaySystem::kFadeInTicks) * 0.01f;
	const float t = maxFade > 0.0f ? std::clamp(mWeatherAnim.fadeInSec / maxFade, 0.0f, 1.0f) : 1.0f;
	return {t * t * (3.0f - 2.0f * t), 0.0f, false};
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

bool ReplicaZombie::IsFacingRight(Reanimation* body) const
{
	const bool charmed = (stateFlags & ZombieCharmed) != 0;
	const auto zt = static_cast<ZombieType>(kind);
	if (zt == ZOMBIE_DANCER || zt == ZOMBIE_BACKUP_DANCER)
	{
		const bool moonwalk = body && body->mDefinition && body->TrackExists("anim_moonwalk") &&
			body->IsAnimPlaying("anim_moonwalk") && !(stateFlags & ZombieEating);
		return charmed ? !moonwalk : moonwalk;
	}
	if (zt == ZOMBIE_DIGGER)
	{
		const bool hasAxe = (stateFlags & ZombieHasObject) != 0;
		bool diggerRight = false;
		if (dying)
		{
			diggerRight = hasAxe;
		}
		else if (!hasAxe)
		{
			diggerRight = false;
		}
		else if (body && body->mDefinition && body->TrackExists("anim_dig") && body->IsAnimPlaying("anim_dig"))
		{
			diggerRight = false;
		}
		else if (body && body->mDefinition &&
			(body->TrackExists("anim_drill") || body->TrackExists("anim_dizzy") ||
			 body->TrackExists("anim_landing") || body->TrackExists("anim_walk") || body->TrackExists("anim_eat")))
		{
			diggerRight = true;
		}
		else
		{
			diggerRight = !(vx < -0.01f && !charmed);
		}
		return charmed ? !diggerRight : diggerRight;
	}
	if (charmed)
		return true;
	return zt == ZOMBIE_YETI && !(stateFlags & ZombieHasObject);
}

float ReplicaZombie::ReanimScale() const
{
	const auto zt = static_cast<ZombieType>(kind);
	return (zt == ZOMBIE_DANCER || zt == ZOMBIE_BACKUP_DANCER) ? 0.8f : 1.0f;
}

void ReplicaZombie::ApplyReanimTransform(Reanimation& body, bool facingRight) const
{
	body.mOverlayMatrix.LoadIdentity();
	if (kind == ZOMBIE_BOSS)
	{
		// Mirror native Zombie::UpdateReanim() offset (+15, -8) so Boss body aligns with REANIM_BOSS_DRIVER.
		body.SetPosition(xVis + 15.0f, yVis - altitude - 8.0f);
		return;
	}
	// Custom rigs already contain the body offset. Mirror Zombie::UpdateReanim.
	if ((kind == ZOMBIE_PUPPETEER || kind == ZOMBIE_PUPPET) &&
		body.TrackExists("anchor_shoulder"))
	{
		body.SetPosition(xVis, yVis - altitude);
		return;
	}
	const float scale = ReanimScale();
	if ((body.mReanimationType == REANIM_EXPLORER || body.mReanimationType == REANIM_TOMB_RAISER) &&
		body.mDefinition && !body.TrackExists("anim_head1"))
	{
		body.OverrideScale(scale, scale);
		body.SetPosition(xVis + 35.0f + 30.0f * scale, yVis - altitude + 120.0f * scale);
		if (facingRight)
			body.mOverlayMatrix.m00 = -scale;
		return;
	}
	// Exact mirror of Zombie::UpdateReanim() offset, scale, and horizontal flip formula + static Zombie::GetDrawPos offsets.
	float offsetX = 15.0f + (facingRight ? 90.0f * scale : 0.0f);
	float offsetY = -8.0f;
	switch (static_cast<ZombieType>(kind))
	{
	case ZOMBIE_FOOTBALL: offsetY -= 16.0f; break;
	case ZOMBIE_YETI: offsetY -= 20.0f; break;
	case ZOMBIE_CATAPULT: offsetX -= 25.0f; offsetY -= 18.0f; break;
	case ZOMBIE_POGO: offsetY += 16.0f; break;
	case ZOMBIE_BALLOON: offsetY += 17.0f; break;
	case ZOMBIE_POLEVAULTER: offsetX -= 6.0f; offsetY -= 11.0f; break;
	case ZOMBIE_ZAMBONI: offsetX += 68.0f; offsetY -= 23.0f; break;
	case ZOMBIE_GARGANTUAR:
	case ZOMBIE_REDEYE_GARGANTUAR: offsetY -= 8.0f; break;
	case ZOMBIE_BOBSLED: offsetY -= 12.0f; break;
	case ZOMBIE_BUNGEE: offsetX -= 18.0f; break;
	default: break;
	}
	if (body.IsNewspaperLungePose())
	{
		const float airProgress = std::clamp(body.mAnimTime * 3.0f - 1.0f, 0.0f, 1.0f);
		offsetY -= 4.0f * 24.0f * airProgress * (1.0f - airProgress);
	}
	if ((kind == ZOMBIE_ZAMBONI || kind == ZOMBIE_CATAPULT) && zombiePhase != PHASE_ZOMBIE_BURNED)
	{
		const uint32_t h = (static_cast<uint32_t>(id) * 2654435761u) ^ static_cast<uint32_t>(animation.phase * 1000.0f);
		if (zombiePhase == PHASE_ZOMBIE_DYING)
		{
			const float range = PvzpAnimateCurveFloatTime(0.7f, 1.0f, body.mAnimTime, 0.0f, 1.0f, PvzpCurves::CURVE_EASE_OUT);
			offsetX += ((h & 1u) ? range : -range);
			offsetY += ((h & 2u) ? range : -range);
		}
		else if (bodyHp > 0 && bodyHp < 200)
		{
			offsetX += ((h & 1u) ? 1.0f : -1.0f);
			offsetY += ((h & 2u) ? 1.0f : -1.0f);
		}
	}
	body.OverrideScale(scale, scale);
	body.SetPosition(xVis + offsetX + 30.0f - scale * 30.0f, yVis - altitude + offsetY + 120.0f - scale * 120.0f);
	if (facingRight)
		body.mOverlayMatrix.m00 = -scale;
	if ((visualFlags & ZombieVisualBouncingSpin) != 0)
	{
		auto& mat = body.mOverlayMatrix;
		const float pivotX = mat.m02 + 65.0f;
		const float pivotY = mat.m12 + 72.0f;
		mat.Translate(-pivotX, -pivotY);
		mat.RotateRad(bounceSpinTicks * 0.42f);
		mat.Translate(pivotX, pivotY);
	}
	if ((visualFlags & ZombieVisualMowered) != 0)
	{
		if (auto* mowered = SharedReanimCache().Get(REANIM_LAWN_MOWERED_ZOMBIE))
		{
			const float fps = mowered->mDefinition ? mowered->mDefinition->mFPS : 12.0f;
			mowered->mAnimTime = std::clamp((moweredAgeTicks * 0.01f * fps) /
				static_cast<float>(std::max(1, static_cast<int>(mowered->mFrameCount))), 0.0f, 1.0f);
			Sexy::SexyTransform2D overlayMat;
			mowered->GetAttachmentOverlayMatrix(0, overlayMat);
			overlayMat.m00 *= body.mOverlayMatrix.m00;
			overlayMat.m10 *= body.mOverlayMatrix.m00;
			overlayMat.m01 *= body.mOverlayMatrix.m11;
			overlayMat.m11 *= body.mOverlayMatrix.m11;
			overlayMat.m02 *= body.mOverlayMatrix.m00;
			overlayMat.m12 *= body.mOverlayMatrix.m11;
			overlayMat.m02 += body.mOverlayMatrix.m02;
			overlayMat.m12 += body.mOverlayMatrix.m12;
			body.mOverlayMatrix = overlayMat;
		}
	}
}

bool ReplicaZombie::HasShadow() const
{
	return kind != ZOMBIE_BOSS && !dying && !noShadow;
}

float ReplicaZombie::ComputeShadowY() const
{
	// Native Zombie::DrawShadow (Zombie.cpp:15360, 15519): pool zombies keep mBodyY = -mAltitude
	// so IMAGE_WHITEWATER_SHADOW sinks into the water lane with the zombie; land airborne zombies stay on ground.
	return (stateFlags & ZombieInPool) != 0 ? (yVis - altitude) : yVis;
}

int ReplicaZombie::ComputeHpBarBottomY() const
{
	return static_cast<int>(yVis - altitude) - 2;
}

std::optional<float> ReplicaZombie::ComputePoolClipBottom(bool waterway) const
{
	if ((stateFlags & ZombieInPool) == 0 || altitude >= 5.0f || kind == ZOMBIE_BOSS)
		return std::nullopt;
	// Native Zombie::GetDrawPos + DrawReanim (Zombie.cpp:8233, 9127-9238):
	// clipBottom = mPosY + mImageOffsetY - mAltitude - mClipHeight + 113.
	if (kind == ZOMBIE_DOLPHIN_RIDER)
	{
		if ((stateFlags & ZombieHasObject) != 0)
			return yVis + 123.0f; // PHASE_DOLPHIN_RIDING: mClipHeight = -mAltitude - 10
		if (dying)
			return yVis + 69.0f;  // PHASE_ZOMBIE_DYING: mImageOffsetY = +50 baked in yVis, mClipHeight = -mAltitude + 44
		if (waterway)
			return yVis + 77.0f;  // Waterway walking in pool: mImageOffsetY = +50 baked in yVis, mClipHeight = -mAltitude + 36
		return std::nullopt;      // Standard pool PHASE_DOLPHIN_WALKING_IN_POOL uses CLIP_HEIGHT_OFF
	}
	if (kind == ZOMBIE_SNORKEL)
		return yVis + 118.0f;     // mClipHeight = -mAltitude - 5
	const float baseOffset = (stateFlags & ZombieEating) != 0 ? 113.0f : 120.0f;
	return yVis + baseOffset - 10.0f * (1.0f - ReanimScale());
}

std::optional<float> ReplicaZombie::ComputeGroundClipBottom(bool waterway) const
{
	if (kind == ZOMBIE_DOLPHIN_RIDER && !waterway)
	{
		if (zombiePhase == PHASE_DOLPHIN_INTO_POOL)
		{
			if (animation.phase >= 0.56f && animation.phase <= 0.65f)
				return yVis - altitude + 113.0f;
			if (animation.phase >= 0.75f)
				return yVis + 123.0f;
			return std::nullopt;
		}
		if (zombiePhase == PHASE_DOLPHIN_IN_JUMP)
		{
			if (animation.phase <= 0.06f)
				return yVis + 123.0f;
			if (animation.phase >= 0.50f && animation.phase <= 0.76f)
				return yVis - altitude + 126.0f;
			return std::nullopt;
		}
		if (zombiePhase == PHASE_DOLPHIN_RIDING)
			return yVis + 123.0f;
		if (zombiePhase == PHASE_ZOMBIE_DYING && (stateFlags & ZombieInPool) != 0)
			return yVis + 69.0f;
	}
	if (kind == ZOMBIE_SNORKEL && !waterway && zombiePhase == PHASE_SNORKEL_INTO_POOL)
	{
		if (animation.phase >= 0.80f)
			return yVis - altitude + 123.0f;
		return std::nullopt;
	}
	if ((stateFlags & ZombieInPool) != 0)
		return ComputePoolClipBottom(waterway);
	if (kind != ZOMBIE_BOSS && altitude < -1.0f)
		return yVis + 113.0f;
	return std::nullopt;
}

ZombieHelmVisual ReplicaZombie::BuildHelmVisual() const
{
	ZombieHelmVisual visual{};
	if ((stateFlags & ZombieHeadless) != 0)
		return visual;
	const auto zt = static_cast<ZombieType>(kind);
	const auto ht = static_cast<HelmType>(helmType);
	const auto eht = static_cast<HelmType>(extraHelmType);
	visual.headAnchored = !Zombie::UsesPlainLayeredTracks(zt);
	const bool customInner = (zt == ZOMBIE_IMP && Zombie::LayeredHelmHealth(ht) > 0) ||
		(zt != ZOMBIE_PAIL && ht == HELMTYPE_PAIL);
	if (helmHp > 0 && (!visual.headAnchored || customInner) && Zombie::LayeredHelmHealth(ht) > 0)
		visual.inner = {ht, ReplicaDamageIndex(helmHp, helmMaxHp)};
	if (extraHelmHp > 0 && Zombie::LayeredHelmHealth(eht) > 0)
		visual.outer = {eht, ReplicaDamageIndex(extraHelmHp, extraHelmMaxHp)};
	if (visual.headAnchored && visual.HasOverlay())
	{
		visual.fallbackX = 49.0f;
		visual.fallbackY = 2.0f;
	}
	return visual;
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
		mCcStates.clear();
		mCcPopups.clear();
		mAudioQueue.clear();
		mNextCueMs.fill(0);
		ResetBushState();
		ResetReplicaParticles();
		mSpriteInterp.clear();
		mClock.Reset(mCoopMode);
	}

	mHasAnchor = true;
	mEpochId = hdr.epoch_id;
	mLastSeq = hdr.frame_seq;
	mLastBoardTick = hdr.board_tick;
	mSandstorms.clear();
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

	if (isIFrame || stateOnlySilent) mPendingProjectiles.clear();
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
	{
		mGridItems.clear();
		mCcStates.clear();
	}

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
	{
		mCustomSprites = *payload.custom_sprites;
		ReconcileSpriteInterpolation();
	}
	else if (isIFrame)
	{
		mCustomSprites.entries.clear();
		mSpriteInterp.clear();
	}

	mClock.OnAuthoritativeFrame(hdr.board_tick, nowMs);
}

void ReplicaWorld::UpdateWeatherFromTerrain(const EnvTerrainData& terrain, bool isScoreMode)
{
	if ((terrain.weather_kind & WeatherSnowDetails) == 0)
	{
		mWeatherAnim = {};
		return;
	}
	const unsigned rawKind = (terrain.snow_slide_columns >> 9) & 0x7u;
	if (rawKind > 5u || (rawKind == 0u && (terrain.weather_kind & WeatherSnow) != 0))
	{
		mWeatherAnim = {};
		return;
	}
	const auto kind = WeatherOverlaySystem::Decode(rawKind);
	const uint8_t code = WeatherOverlaySystem::UnpackSyncPhaseCode(terrain.snow_slide_columns);
	const auto decoded = WeatherOverlaySystem::DecodeSyncPhaseCode(code);
	const float onsetTotal = std::max(1.0f, static_cast<float>(
		isScoreMode ? ActiveGameConfig::WeatherOnsetDelaySecScore() : ActiveGameConfig::WeatherOnsetDelaySecRace()));
	const float bloverTotal = std::max(1.0f, static_cast<float>(ActiveGameConfig::WeatherBloverClearDurationSec()));
	const float maxFadeSec = static_cast<float>(WeatherOverlaySystem::kFadeInTicks) * 0.01f;
	const float maxBlowSec = static_cast<float>(WeatherOverlaySystem::kBlowOutTicks) * 0.01f;

	if (!mWeatherAnim.hasSample || static_cast<WeatherOverlaySystem::Kind>(mWeatherAnim.kind) != kind)
	{
		mWeatherAnim = {};
		mWeatherAnim.hasSample = true;
		mWeatherAnim.kind = static_cast<uint8_t>(kind);
		mWeatherAnim.lastPhaseCode = code;
		mWeatherAnim.phase = static_cast<uint8_t>(decoded.phase);
		if (decoded.phase == WeatherOverlaySystem::Phase::OnsetClear)
		{
			mWeatherAnim.totalSec = onsetTotal;
			mWeatherAnim.remainingSec = decoded.midRatio * onsetTotal;
			mWeatherAnim.fadeInSec = 0.0f;
		}
		else if (decoded.phase == WeatherOverlaySystem::Phase::BloverCleared)
		{
			mWeatherAnim.totalSec = bloverTotal;
			mWeatherAnim.remainingSec = decoded.midRatio * bloverTotal;
			mWeatherAnim.fadeInSec = 0.0f;
		}
		else
		{
			mWeatherAnim.fadeInSec = maxFadeSec;
		}
	}
	else if (code != mWeatherAnim.lastPhaseCode)
	{
		const auto prevPhase = static_cast<WeatherOverlaySystem::Phase>(mWeatherAnim.phase);
		const uint8_t prevCode = mWeatherAnim.lastPhaseCode;
		mWeatherAnim.lastPhaseCode = code;
		mWeatherAnim.phase = static_cast<uint8_t>(decoded.phase);
		if (decoded.phase == WeatherOverlaySystem::Phase::BloverCleared)
		{
			mWeatherAnim.totalSec = bloverTotal;
			if (prevPhase != WeatherOverlaySystem::Phase::BloverCleared)
			{
				mWeatherAnim.remainingSec = (code == 15u) ? bloverTotal : (decoded.midRatio * bloverTotal);
				mWeatherAnim.blowOutSec = maxBlowSec;
				mWeatherAnim.fadeInSec = 0.0f;
			}
			else if (code + 1u == prevCode)
			{
				mWeatherAnim.remainingSec = decoded.maxRatio * bloverTotal;
			}
			else
			{
				mWeatherAnim.remainingSec = decoded.midRatio * bloverTotal;
			}
		}
		else if (decoded.phase == WeatherOverlaySystem::Phase::OnsetClear)
		{
			mWeatherAnim.totalSec = onsetTotal;
			mWeatherAnim.blowOutSec = 0.0f;
			mWeatherAnim.fadeInSec = 0.0f;
			if (prevPhase == WeatherOverlaySystem::Phase::OnsetClear && code + 1u == prevCode)
				mWeatherAnim.remainingSec = decoded.maxRatio * onsetTotal;
			else
				mWeatherAnim.remainingSec = (code == 8u) ? onsetTotal : (decoded.midRatio * onsetTotal);
		}
		else
		{
			mWeatherAnim.totalSec = 0.0f;
			mWeatherAnim.remainingSec = 0.0f;
			mWeatherAnim.blowOutSec = 0.0f;
			if (prevPhase != WeatherOverlaySystem::Phase::Active)
				mWeatherAnim.fadeInSec = 0.0f;
		}
	}
	if (decoded.phase == WeatherOverlaySystem::Phase::Active && terrain.snow_fade > 0)
		mWeatherAnim.lastActiveSnowFade = terrain.snow_fade;
}

void ReplicaWorld::ApplyEnvHud(const EnvHudSection& env, bool isIFrame)
{
	if (isIFrame) mEnvHud = {};
	if (env.core) mEnvHud.core = env.core;
	if (env.score) mEnvHud.score = env.score;
	if (env.terrain) mEnvHud.terrain = env.terrain;
	if (env.boss) mEnvHud.boss = env.boss;
	if (env.slots)
	{
		if (!mEnvHud.slots) mEnvHud.slots.emplace();
		auto& bank = *mEnvHud.slots;
		bank.glove_cd_ms = env.slots->glove_cd_ms;
		bank.tools = env.slots->tools;
		bank.slot_count = env.slots->slot_count;
		bank.slots.resize(bank.slot_count, SeedSlotDelta{0, 255, 255});
		for (const auto& slot : env.slots->slots)
			bank.slots[slot.slot_idx] = slot;
	}
	if (mEnvHud.terrain)
		UpdateWeatherFromTerrain(*mEnvHud.terrain, mEnvHud.score.has_value());
}

void ReplicaWorld::ApplyPlants(const PlantsSection& sec, bool isIFrame, bool stateOnlySilent)
{
	auto initCarryOver = [&](ReplicaPlant& rp, const ReplicaPlant& prev, bool preserveAnim) {
		if (preserveAnim)
		{
			rp.animations = prev.animations;
			rp.pendingClips = prev.pendingClips;
		}
		if (prev.hasRollPos)
		{
			rp.rollX = prev.rollX;
			rp.rollY = prev.rollY;
			rp.prevRollX = prev.prevRollX;
			rp.prevRollY = prev.prevRollY;
			rp.targetRollX = prev.targetRollX;
			rp.targetRollY = prev.targetRollY;
			rp.rollLerp = prev.rollLerp;
			rp.hasRollPos = true;
		}
		const bool nowAsleep = (rp.starAndFlags & 0x40u) != 0;
		if (prev.wasAsleep && !nowAsleep && !stateOnlySilent)
			rp.wakeBounceTicks = 70.0f;
		else
			rp.wakeBounceTicks = prev.wakeBounceTicks;
		rp.wasAsleep = nowAsleep;
		rp.eatenFlashTicks = (rp.visualFlags & PlantVisualEatenFlash) != 0 ? 25.0f : prev.eatenFlashTicks;
	};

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
			rp.visualFlags = s.visual_flags;
			if ((rp.visualFlags & PlantVisualEatenFlash) != 0 && !stateOnlySilent)
				rp.eatenFlashTicks = 25.0f;
			if (auto old = mPlants.find(rp.id); old != mPlants.end() && old->second.seedType == rp.seedType && !stateOnlySilent)
			{
				initCarryOver(rp, old->second, true);
				rp.pendingClips.emplace_back(mLastBoardTick, s.clips);
			}
			else
			{
				rp.wasAsleep = (rp.starAndFlags & 0x40u) != 0;
				rp.SetClips(s.clips);
			}
			fresh[rp.id] = std::move(rp);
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
				if (!stateOnlySilent && rm.remove_reason == 5 && mBurnAsh.size() < 32)
				{
					// Reason 5: Explorer torch native burn-to-ash transition
					const bool pool = SceneBackground() == BACKGROUND_3_POOL || SceneBackground() == BACKGROUND_4_FOG;
					const bool roof = SceneBackground() == BACKGROUND_5_ROOF || SceneBackground() == BACKGROUND_6_BOSS;
					const float px = it->second.hasRollPos ? it->second.rollX
						: static_cast<float>(LAWN_XMIN + it->second.col * LAWN_TILE_WIDTH);
					const float py = it->second.hasRollPos ? it->second.rollY
						: static_cast<float>(LawnEnvironment::GridDrawY(it->second.col, it->second.row, pool, roof));
					mBurnAsh.push_back(ReplicaBurnAsh{
						it->second.seedType, it->second.imitaterType, it->second.row, it->second.col,
						px, py, Plant::BurnAshDuration
					});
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
			rp.visualFlags = s.visual_flags;
			if ((rp.visualFlags & PlantVisualEatenFlash) != 0 && !stateOnlySilent)
				rp.eatenFlashTicks = 25.0f;
			if (auto old = mPlants.find(rp.id); old != mPlants.end() && old->second.seedType == rp.seedType && !stateOnlySilent)
			{
				initCarryOver(rp, old->second, true);
				rp.pendingClips.emplace_back(mLastBoardTick, s.clips);
			}
			else
			{
				rp.wasAsleep = (rp.starAndFlags & 0x40u) != 0;
				rp.SetClips(s.clips);
			}
			mPlants.insert_or_assign(rp.id, std::move(rp));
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
			if (!stateOnlySilent && mClock.RenderTick() < mLastBoardTick)
				rp.pendingClips.emplace_back(mLastBoardTick, p.clips);
			else rp.SetClips(p.clips);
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
			if (p.roll_x_q4 == 0 && p.roll_y_q4 == 0)
			{
				rp.rollX = rp.rollY = 0.0f;
				rp.prevRollX = rp.prevRollY = 0.0f;
				rp.targetRollX = rp.targetRollY = 0.0f;
				rp.rollLerp = 1.0f;
				rp.hasRollPos = false;
			}
			else
			{
				const float nx = Q4ToFloat(p.roll_x_q4);
				const float ny = Q4ToFloat(p.roll_y_q4);
				const bool snap = !rp.hasRollPos || stateOnlySilent ||
					std::hypot(nx - rp.rollX, ny - rp.rollY) > 120.0f;
				if (snap)
				{
					rp.rollX = rp.prevRollX = rp.targetRollX = nx;
					rp.rollY = rp.prevRollY = rp.targetRollY = ny;
					rp.rollLerp = 1.0f;
				}
				else
				{
					rp.prevRollX = rp.rollX;
					rp.prevRollY = rp.rollY;
					rp.targetRollX = nx;
					rp.targetRollY = ny;
					rp.rollLerp = 0.0f;
				}
				rp.hasRollPos = true;
			}
		}
		if (p.dirty_bits & PlantDirtyVisual)
		{
			rp.visualFlags = p.visual_flags;
			if ((rp.visualFlags & PlantVisualEatenFlash) != 0 && !stateOnlySilent)
				rp.eatenFlashTicks = 25.0f;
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
		if (prev && prev->kind == rz.kind && !stateOnlySilent) rz.animation = prev->animation;
		rz.animation.Set(s.clip);
		rz.dying = (s.dying & ZombieDyingFlag) != 0;
		rz.noShadow = (s.dying & ZombieNoShadowFlag) != 0;
		rz.electricCharred = (s.dying & ZombieElectricCharFlag) != 0;
		rz.zombiePhase = s.zombie_phase;
		rz.visualFlags = s.visual_flags;
		if (prev && prev->electricCharred && rz.electricCharred)
			rz.electricCharAgeTicks = prev->electricCharAgeTicks;
		if (prev && (prev->visualFlags & ZombieVisualMowered) != 0 && (rz.visualFlags & ZombieVisualMowered) != 0)
			rz.moweredAgeTicks = prev->moweredAgeTicks;
		if (prev && (prev->visualFlags & ZombieVisualBouncingSpin) != 0 && (rz.visualFlags & ZombieVisualBouncingSpin) != 0)
			rz.bounceSpinTicks = prev->bounceSpinTicks;
		if (prev && prev->zombiePhase == PHASE_BOBSLED_CRASHING && rz.zombiePhase == PHASE_BOBSLED_CRASHING)
			rz.bobsledCrashTicks = prev->bobsledCrashTicks;
		if (prev && prev->dying && rz.dying)
			rz.corpseFadeTicks = prev->corpseFadeTicks;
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
		rz.altAuth = rz.altitude;
		rz.altSample = rz.altitude;
		rz.lastAltTick = mLastBoardTick;

		const bool sameRow = prev && prev->row == rz.row;
		const float dx = prev ? std::abs(prev->xVis - rz.xAuth) : 0.0f;
		const float dy = prev ? std::abs(prev->yVis - rz.yAuth) : 0.0f;
		const bool clipSwitched = prev && (prev->animation.clip.start != s.clip.start || prev->animation.clip.count != s.clip.count);
		const bool atomicClipHandoff = clipSwitched && (dx > 40.0f || dy > 40.0f);
		const bool canPreserve = !rz.dying && prev && prev->kind == rz.kind && sameRow && !atomicClipHandoff &&
			dx <= kSnapJumpThresholdPx && dy <= kSnapJumpThresholdPx;

		if (canPreserve)
		{
			// Seamless I-Frame / altitude update: preserve animation state and absorb small diffs into smooth residuals.
			rz.animation = prev->animation;
			rz.animation.Set(s.clip);
			rz.errX = prev->xVis - rz.xAuth;
			rz.errY = prev->yVis - rz.yAuth;
			rz.xVis = prev->xVis;
			rz.yVis = prev->yVis;
			rz.prevXVis = prev->xVis;
			const float dAlt = rz.altAuth - prev->altAuth;
			const float maxAltDelta = rz.kind == ZOMBIE_BUNGEE ? 160.0f : 80.0f;
			if (std::abs(dAlt) <= maxAltDelta)
			{
				rz.errAlt = prev->altitude - rz.altAuth;
				rz.altitude = prev->altitude;
				if (mLastBoardTick > prev->lastAltTick)
					rz.vz = std::clamp(dAlt / static_cast<float>(mLastBoardTick - prev->lastAltTick), -10.0f, 10.0f);
				else
					rz.vz = prev->vz;
			}
			else
			{
				rz.altitude = rz.altAuth;
				rz.errAlt = 0.0f;
				rz.vz = 0.0f;
			}
			rz.settling = prev->settling || ((prev->stateFlags ^ rz.stateFlags) & (ZombieHardCC | ZombieFreeMotion)) != 0;
			rz.spawnFadeTicks = prev->spawnFadeTicks;
			rz.hitFlashTicks = prev->hitFlashTicks;
			rz.shieldFlashTicks = prev->shieldFlashTicks;
			rz.shieldRecoilTicks = prev->shieldRecoilTicks;
		}
		else
		{
			rz.xVis = rz.prevXVis = rz.xAuth;
			rz.yVis = rz.yAuth;
			rz.errX = rz.errY = 0.0f;
			rz.altitude = rz.altAuth;
			rz.errAlt = 0.0f;
			rz.vz = 0.0f;
			if (prev)
			{
				rz.animation.Set(s.clip, true);
				rz.lightSnapReset = true;
			}
			rz.spawnFadeTicks = (rz.xAuth > 780.0f && !isIFrame && !prev) ? 0.0f : 35.0f;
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
		std::erase_if(mCcStates, [&](const auto& pair) {
			const auto it = mZombies.find(pair.first);
			return it == mZombies.end() || it->second.dying || (it->second.stateFlags & ZombieCharmed) != 0;
		});
	}
	else
	{
		for (const auto& rm : sec.removes)
		{
			mCcStates.erase(rm.zombie_id);
			auto it = mZombies.find(rm.zombie_id);
			if (it != mZombies.end())
			{
				const bool alreadyElectricCharred = rm.death_mode == 2 && it->second.electricCharred;
				if (!stateOnlySilent && !alreadyElectricCharred && (rm.death_mode == 1 || rm.death_mode == 2) && mEffects.size() < 256)
				{
					// death_mode 1=ash burn, 2=0.35s electric char (only if not already rendered live)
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
			if ((s.dying & ZombieDyingFlag) != 0 || (s.state_flags & ZombieCharmed) != 0)
				mCcStates.erase(s.zombie_id);
		}
		// Encoder emits ZombieSpawn whenever cur.altQ4 != prev.altQ4; any surviving zombie not in sec.spawns
		// has stabilized at its last authoritative altSample, so stop vz extrapolation cleanly.
		for (auto& [_, z] : mZombies)
		{
			if (z.lastAltTick != mLastBoardTick)
			{
				z.errAlt = (z.altAuth + z.errAlt) - z.altSample;
				z.altAuth = z.altSample;
				z.vz = 0.0f;
				z.lastAltTick = mLastBoardTick;
			}
		}
	}

	for (const auto& p : sec.patches)
	{
		auto it = mZombies.find(p.zombie_id);
		if (it == mZombies.end()) continue;
		auto& rz = it->second;
		bool posSnap = false;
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
			posSnap = snap;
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
		if (p.dirty_bits & ZombieDirtyAnim)
		{
			// Atomic handoff (pos_mode == 2) commits landing clip with zero blend on the exact same frame as xAuth.
			rz.animation.Set(p.clip, posSnap);
			rz.dying = (p.dying & ZombieDyingFlag) != 0;
			if (rz.dying)
				mCcStates.erase(p.zombie_id);
			rz.noShadow = (p.dying & ZombieNoShadowFlag) != 0;
			const bool nextElectric = (p.dying & ZombieElectricCharFlag) != 0;
			if (nextElectric && !rz.electricCharred)
				rz.electricCharAgeTicks = 0.0f;
			rz.electricCharred = nextElectric;
		}
		if (p.dirty_bits & ZombieDirtyHealth)
		{
			if (!stateOnlySilent)
			{
				if (p.body_hp < rz.bodyHp || p.helm_hp < rz.helmHp || p.extra_helm_hp < rz.extraHelmHp)
					rz.hitFlashTicks = 25.0f;
				if (p.shield_hp < rz.shieldHp)
				{
					rz.shieldFlashTicks = 25.0f;
					rz.shieldRecoilTicks = 12.0f;
				}
			}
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
			if ((rz.stateFlags & ZombieCharmed) != 0)
				mCcStates.erase(p.zombie_id);
		}
		if (p.dirty_bits & ZombieDirtyTracks)
		{
			for (const auto& tg : p.track_changes)
			{
				if (tg.render_group == 0) rz.nonZeroTracks.erase(tg.track_idx);
				else rz.nonZeroTracks[tg.track_idx] = tg.render_group;
				const size_t byteIdx = static_cast<size_t>(tg.track_idx >> 3);
				if (byteIdx >= rz.trackBitmap.size())
					rz.trackBitmap.resize(byteIdx + 1, 0xff);
				if (tg.render_group == RENDER_GROUP_HIDDEN)
					rz.trackBitmap[byteIdx] &= static_cast<uint8_t>(~(1u << (tg.track_idx & 7)));
				else
					rz.trackBitmap[byteIdx] |= static_cast<uint8_t>(1u << (tg.track_idx & 7));
			}
		}
		if (p.dirty_bits & ZombieDirtyVisual)
		{
			if (p.zombie_phase == PHASE_BOBSLED_CRASHING && rz.zombiePhase != PHASE_BOBSLED_CRASHING)
				rz.bobsledCrashTicks = 0.0f;
			if ((p.visual_flags & ZombieVisualMowered) != 0 && (rz.visualFlags & ZombieVisualMowered) == 0)
				rz.moweredAgeTicks = 0.0f;
			if ((p.visual_flags & ZombieVisualBouncingSpin) != 0 && (rz.visualFlags & ZombieVisualBouncingSpin) == 0)
				rz.bounceSpinTicks = 0.0f;
			rz.zombiePhase = p.zombie_phase;
			rz.visualFlags = p.visual_flags;
		}
	}
}

void ReplicaWorld::ApplyProjectiles(const ProjEventsSection& sec, bool isIFrame, bool stateOnlySilent, uint32_t latestTick)
{
	decltype(mProjectiles) previous;
	if (isIFrame) previous.swap(mProjectiles);
	// The same snapshot record anchors I-frame entities and newly sampled P-frame entities.
	auto& oldProjectiles = isIFrame ? previous : mProjectiles;
	for (const auto& s : sec.snapshots)
	{
		ReplicaProjectile pr{};
		pr.id = s.proj_id;
		pr.kind = s.kind;
		pr.row = s.row;
		pr.motionType = s.motion_type;
		pr.visualFlags = s.visual_flags;
		pr.spawnX = pr.curX = pr.xVis = Q4ToFloat(s.x_q4);
		pr.spawnY = pr.curY = pr.yVis = Q4ToFloat(s.y_q4);
		pr.spawnZ = pr.zVis = Q4ToFloat(s.z_q4);
		pr.vx = pr.curVx = Q8ToFloat(s.vx_q8);
		pr.vy = pr.curVy = Q8ToFloat(s.vy_q8);
		pr.vz = pr.curVz = Q8ToFloat(s.vz_q8);
		pr.refTick = latestTick;
		pr.spawnTick = std::min(s.spawn_tick, latestTick);
		pr.ageTicks = static_cast<float>(latestTick - pr.spawnTick);
		pr.accZ = s.acc_z_q12 / 4096.0f;
		pr.shadowY = Q4ToFloat(s.shadow_y_q4);
		pr.targetZombieId = s.target_id;
		const auto motion = static_cast<ProjectileMotion>(pr.motionType);
		const auto pt = static_cast<ProjectileType>(pr.kind);
		if (motion == MOTION_HOMING)
		{
			const float spd = std::hypot(pr.vx, pr.vy);
			pr.homingSpeedScale = spd > 0.05f ? std::max(0.5f, spd / 2.0f) : 1.0f;
			pr.rotation = spd > 0.01f ? -std::atan2(pr.vy, pr.vx) : 0.0f;
		}
		else if ((pr.visualFlags & ProjCobArtillery) != 0)
		{
			pr.rotation = pr.vz < 0.0f ? (static_cast<float>(PI) * 0.5f) : (-static_cast<float>(PI) * 0.5f);
		}
		else if (pt == PROJECTILE_PRIMAL_PEA)
		{
			pr.rotationSpeed = 0.14f;
			pr.rotation = pr.ageTicks * pr.rotationSpeed;
		}
		else if (motion == MOTION_STAR)
		{
			pr.rotationSpeed = (pr.id & 1u) ? 0.075f : -0.075f;
			pr.rotation = pr.ageTicks * pr.rotationSpeed;
		}
		else if (motion == MOTION_LOBBED && pt != PROJECTILE_COBBIG &&
			pt != PROJECTILE_EXPLORER_TORCH && pt != PROJECTILE_TOMB_RAISER_BONE &&
			!(pr.visualFlags & ProjFamilyMeteor))
		{
			if (pt == PROJECTILE_CABBAGE || pt == PROJECTILE_BUTTER) { pr.rotation = -7.0f * static_cast<float>(PI) / 25.0f; pr.rotationSpeed = -0.05f; }
			else if (pt == PROJECTILE_MELON || pt == PROJECTILE_WINTERMELON) { pr.rotation = -2.0f * static_cast<float>(PI) / 5.0f; pr.rotationSpeed = -0.05f; }
			else if (pt == PROJECTILE_KERNEL) { pr.rotation = 0.0f; pr.rotationSpeed = -0.14f; }
			else if (pt == PROJECTILE_BASKETBALL) { pr.rotation = static_cast<float>(pr.id % 6) * 1.0f; pr.rotationSpeed = 0.075f; }
			pr.rotation += pr.ageTicks * pr.rotationSpeed;
		}
		if (auto it = oldProjectiles.find(pr.id); it != oldProjectiles.end() && it->second.kind == pr.kind)
		{
			auto& old = it->second;
			pr.releasedTargets = std::move(old.releasedTargets);
			const bool cobDescentTeleport = (pr.visualFlags & ProjCobArtillery) != 0 &&
				(old.row != pr.row || (old.vz < 0.0f && pr.vz > 0.0f));
			if (old.visible && !cobDescentTeleport)
			{
				const bool statefulPath = motion == MOTION_HOMING || pt == PROJECTILE_BLOOMERANG ||
					(pr.visualFlags & ProjRicochet) != 0 || motion == MOTION_STAR;
				if (statefulPath)
				{
					const float errX = old.xVis - pr.spawnX;
					const float errY = old.yVis - pr.spawnY;
					pr.visible = true;
					pr.simInitialized = true;
					pr.xVis = old.xVis;
					pr.yVis = old.yVis;
					pr.zVis = old.zVis;
					if (std::hypot(errX, errY) <= 60.0f)
					{
						pr.residualX = errX;
						pr.residualY = errY;
					}
					if (motion == MOTION_STAR || pt == PROJECTILE_PRIMAL_PEA)
						pr.rotation = old.rotation;
				}
				else if (old.row == pr.row && old.vx * pr.vx > 0)
				{
					pr.visible = true;
					pr.xVis = old.xVis;
					pr.yVis = old.yVis;
					pr.zVis = old.zVis;
					pr.releaseErrX = old.xVis - (pr.spawnX + pr.vx * static_cast<float>(mClock.RenderTick() - latestTick));
				}
			}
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
		pr.spawnTick = pr.refTick = s.spawn_tick;
		pr.shadowY = pr.spawnY + 60; // Only transient spawn+impact pairs carry the original origin.
		pr.targetZombieId = s.target_id;
		const float dtTicks = static_cast<float>(latestTick > pr.refTick ? (latestTick - pr.refTick) : 0u);
		pr.xVis = pr.spawnX + pr.vx * dtTicks;
		pr.yVis = pr.spawnY + pr.vy * dtTicks;
		mProjectiles[pr.id] = pr;
	}

	// Keep the old trajectory until the presentation clock crosses the event.
	if (!stateOnlySilent && latestTick > mClock.RenderTick() && (!sec.modifies.empty() || !sec.impacts.empty()))
	{
		auto& pending = mPendingProjectiles.emplace_back(latestTick, ProjEventsSection{}).second;
		pending.modifies = sec.modifies;
		pending.impacts = sec.impacts;
		return;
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
		if (m.modify_kind == 2 || m.modify_kind == 3)
		{
			pr.spawnX = Q4ToFloat(m.x_q4);
			pr.spawnY = Q4ToFloat(m.y_q4);
			pr.refTick = latestTick;
			pr.releaseErrX = 0;
			pr.visible = false;
		}
		if (m.modify_kind == 3 && pr.vx > 0.0f) // Boomerang turnaround
			pr.vx = -pr.vx;
		if (!pr.AllowsHold() || m.modify_kind == 2) pr.pendingImpactHold = false;
	}

	for (const auto& imp : sec.impacts)
	{
		const bool keepAlive = (imp.vfx_and_keep & 0x80u) != 0;
		auto it = mProjectiles.find(imp.proj_id);
		if (it != mProjectiles.end())
		{
			if (!keepAlive)
				mProjectiles.erase(it);
		}
	}
}

void ReplicaWorld::ApplyLoot(const LootEventsSection& sec, bool isIFrame, uint32_t latestTick)
{
	// Positions are samples of Coin::Update, including its accelerating collection path.
	if (isIFrame)
		for (auto& [_, loot] : mLoot) loot.goneTick = latestTick;
	for (const auto& gone : sec.gones)
		if (auto it = mLoot.find(gone.coin_id); it != mLoot.end()) it->second.goneTick = latestTick;
	for (const auto& item : isIFrame ? sec.snapshots : sec.spawns)
	{
		auto& loot = mLoot[item.coin_id];
		if (!loot.samples.empty() && (loot.samples.back().second.kind != item.kind ||
			loot.samples.back().second.spawn_tick != item.spawn_tick))
			loot = {};
		loot.goneTick = 0;
		// A stationary item may have skipped hundreds of unchanged samples.
		if (!loot.samples.empty() && loot.samples.back().first < mClock.LatestAuthTick())
			loot.samples.emplace_back(mClock.LatestAuthTick(), loot.samples.back().second);
		while (loot.samples.size() >= 32) loot.samples.erase(loot.samples.begin());
		loot.samples.emplace_back(latestTick, item);
		loot.Sample(mClock.RenderTick());
	}
}

void ReplicaLoot::Sample(double tick)
{
	while (samples.size() > 1 && samples[1].first <= tick) samples.erase(samples.begin());
	const auto& [t0, a] = samples.front();
	const auto& [t1, b] = samples[samples.size() > 1 ? 1 : 0];
	visible = tick >= a.spawn_tick;
	age = static_cast<float>(std::max(0.0, tick - a.spawn_tick));
	const float f = t1 > t0 ? std::clamp(static_cast<float>((tick - t0) / (t1 - t0)), 0.0f, 1.0f) : 0;
	xVis = std::lerp(Q4ToFloat(a.start_x_q4), Q4ToFloat(b.start_x_q4), f);
	yVis = std::lerp(Q4ToFloat(a.start_y_q4), Q4ToFloat(b.start_y_q4), f);
	scale = std::lerp(a.scale_q8 / 256.0f, b.scale_q8 / 256.0f, f);
	alpha = std::lerp(static_cast<float>(a.alpha), static_cast<float>(b.alpha), f);
}

ReanimationType ReplicaLoot::AnimationType() const
{
	const auto& item = samples.front().second;
	switch (item.kind)
	{
	case COIN_SUN: case COIN_SMALLSUN: case COIN_LARGESUN: return REANIM_SUN;
	case COIN_DIAMOND: return REANIM_DIAMOND;
	case COIN_GOLD: case COIN_SILVER:
		if ((item.flags & (LootGrounded | LootCollecting)) == LootGrounded)
			return item.kind == COIN_GOLD ? REANIM_COIN_GOLD : REANIM_COIN_SILVER;
	}
	return REANIM_NONE;
}

static void DrawLoot(Sexy::Graphics& g, LawnApp& app, const ReplicaLoot& loot)
{
	if (loot.samples.empty() || !loot.visible || loot.alpha <= 0 || loot.scale <= 0) return;
	const auto& item = loot.samples.front().second;
	if (item.kind <= COIN_NONE || item.kind > COIN_PRESENT_SURVIVAL_MODE) return;
	if (item.kind == COIN_USABLE_SEED_PACKET &&
		(!IsChooserSeed(item.seed_type) || (item.seed_type == SEED_IMITATER && !IsChooserSeed(item.imitater)))) return;

	// A detached draw-only coin never allocates an attachment or enters the local Board.
	Coin coin;
	coin.mAttachmentID = ATTACHMENTID_NULL;
	coin.mBoard = nullptr;
	coin.mApp = &app;
	coin.mType = static_cast<CoinType>(item.kind);
	coin.mCoinMotion = static_cast<CoinMotion>(item.motion_type & 0x7f);
	coin.mWidth = item.width;
	coin.mHeight = item.height;
	coin.mPosX = loot.xVis;
	coin.mPosY = loot.yVis;
	coin.mScale = loot.scale;
	coin.mCoinAge = static_cast<int>(loot.age);
	coin.mDisappearCounter = coin.mFadeCount = 0;
	coin.mCollectionDistance = 100;
	coin.mHasBouncyArrow = false;
	coin.mHitGround = (item.flags & LootGrounded) != 0;
	coin.mIsVaseDropCard = (item.flags & LootVaseCard) != 0;
	coin.mIsBeingCollected = (item.flags & LootCollecting) && item.kind != COIN_PRESENT_PLANT && item.kind != COIN_AWARD_PRESENT;
	coin.mUsableSeedType = IsChooserSeed(item.seed_type) ? static_cast<SeedType>(item.seed_type) : SEED_NONE;
	coin.mUsableSeedImitater = IsChooserSeed(item.imitater) ? static_cast<SeedType>(item.imitater) : SEED_NONE;
	const auto type = loot.AnimationType();
	auto* anim = SharedReanimCache().Get(type);
	if (anim)
	{
		const bool sun = type == REANIM_SUN, diamond = type == REANIM_DIAMOND;
		const float x = sun ? item.width * 0.5f : diamond ? -3 + 18 * (1 - loot.scale) : 9;
		const float y = sun ? item.height * 0.5f : diamond ? 4 + 13 * (1 - loot.scale) : 9;
		anim->SetPosition(loot.xVis + x, loot.yVis + y);
		anim->OverrideScale(loot.scale, loot.scale);
		anim->mAnimRate = sun ? 6.0f : diamond ? 65.0f : anim->mDefinition->mFPS;
		anim->mAnimTime = std::fmod(loot.age * anim->mAnimRate / (kTicksPerSec * std::max(1, anim->mFrameCount)), 1.0f);
		if (item.kind == COIN_LARGESUN && loot.scale > 2)
		{
			anim->mEnableExtraAdditiveDraw = true;
			anim->mExtraAdditiveColor = Sexy::Color(255, 185, 55, 48);
		}
	}
	Sexy::GLInterface::ScopedOpacity opacity(loot.alpha / 255.0f);
	Sexy::Graphics draw(g);
	coin.Draw(&draw, anim);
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
		{
			auto prevIt = mGridItems.find(op.grid_id);
			const bool wasSinking = prevIt != mGridItems.end() &&
				prevIt->second.kind == GRIDITEM_GROUND_ARMOR && (prevIt->second.hp & 1u) != 0;
			const bool nowSinking = op.kind == GRIDITEM_GROUND_ARMOR && (op.hp & 1u) != 0;
			uint32_t sinkStart = wasSinking ? prevIt->second.sinkStartTick : 0;
			if (nowSinking && !wasSinking)
				sinkStart = mLastBoardTick;
			const uint32_t prevAuthTick = (prevIt != mGridItems.end() && prevIt->second.kind == op.kind &&
				prevIt->second.hp == op.hp && prevIt->second.aux == op.aux)
				? prevIt->second.authTick : mLastBoardTick;
			mGridItems[op.grid_id] = ReplicaGridItem{op.grid_id, op.kind, op.row, op.col, op.hp, op.aux, sinkStart, prevAuthTick};
		}
		else
			mGridItems.erase(op.grid_id);
	}
	const bool dustDue = !stateOnlySilent && mLastFrameReceivedMs >= mNextStormDustMs;
	mCcStates.clear();
	for (const auto& fx : sec.fx_events)
	{
		if (fx.fx_kind == FxKindBoardTransient &&
			(fx.param & BoardTransientSubTypeMask) == BoardTransientCcState &&
			fx.source_id != 0)
		{
			const auto zit = mZombies.find(fx.source_id);
			if (zit != mZombies.end() && !zit->second.dying && (zit->second.stateFlags & ZombieCharmed) == 0)
			{
				uint8_t mode = 0;
				uint8_t burstTicks = 0;
				DecodeBoardTransientCcStateParam(fx.param, mode, burstTicks);
				ReplicaCcState cs{};
				cs.mode = mode;
				cs.triggerBurstTicks = static_cast<float>(burstTicks);
				if (mode == BoardTransientCcModeImmune)
				{
					cs.immuneTicks = static_cast<float>(std::max<int>(1, fx.x_q4));
					cs.immuneDurationTicks = static_cast<float>(std::max<int>(1, fx.y_q4));
				}
				else if (mode == BoardTransientCcModeWarning)
				{
					cs.warningRatio = std::clamp(static_cast<float>(fx.x_q4) / 10000.0f, 0.0f, 1.0f);
				}
				if (mode != 0)
					mCcStates[fx.source_id] = cs;
			}
			continue;
		}
		if (fx.fx_kind != FxKindEgyptSandstorm || (fx.param & 3) > 2 ||
			((fx.param >> 2) & 7) >= 5 || !(fx.param >> 5) || mSandstorms.size() >= 32) continue;
		mSandstorms.push_back(fx);
		if (dustDue && !EgyptSandstormSystem::Ready())
		{
			mNextStormDustMs = mLastFrameReceivedMs + 90;
			SpawnReplicaParticle(PARTICLE_DUST_SQUASH, Q4ToFloat(fx.x_q4), Q4ToFloat(fx.y_q4), ParticleLayerTop);
		}
	}
	if (stateOnlySilent)
	{
		mStats.historyAudioSkipped += static_cast<uint32_t>(sec.sounds.size());
		return;
	}
	for (const auto& fx : sec.fx_events)
	{
		if (fx.fx_kind == FxKindEgyptSandstorm) continue;
		if (fx.fx_kind == FxKindNativeParticle)
		{
			const auto effect = static_cast<ParticleEffect>(fx.param & 0xFFu);
			const uint8_t bucket = static_cast<uint8_t>((fx.param >> 8) & 0xFFu);
			uint8_t imgId = 0;
			Sexy::Color col = Sexy::Color::White;
			const Sexy::Color* colPtr = nullptr;
			float scale = 1.0f;
			if (fx.targets.size() >= 4)
			{
				imgId = static_cast<uint8_t>(fx.targets[0] & 0xFFu);
				col = Sexy::Color(
					static_cast<int>((fx.targets[1] >> 8) & 0xFFu),
					static_cast<int>(fx.targets[1] & 0xFFu),
					static_cast<int>((fx.targets[2] >> 8) & 0xFFu),
					static_cast<int>(fx.targets[2] & 0xFFu));
				colPtr = &col;
				scale = static_cast<float>(fx.targets[3]) / 256.0f;
			}
			SpawnReplicaParticle(effect, Q4ToFloat(fx.x_q4), Q4ToFloat(fx.y_q4), bucket, imgId, colPtr, scale, false);
			continue;
		}
		if (fx.fx_kind == FxKindBoardTransient)
		{
			if (fx.param == BoardTransientIceBlast)
			{
				if (mIceBlasts.size() >= 16)
					mIceBlasts.erase(mIceBlasts.begin());
				mIceBlasts.push_back({Q4ToFloat(fx.x_q4), Q4ToFloat(fx.y_q4), Board::IceBlastLifetime});
			}
			else if (fx.param == BoardTransientShake)
			{
				mShakeCounter = 12;
				mShakeAmountX = static_cast<int>(std::lround(Q4ToFloat(fx.x_q4)));
				mShakeAmountY = static_cast<int>(std::lround(Q4ToFloat(fx.y_q4)));
			}
			else if (fx.param == BoardTransientCcPopupTrigger || fx.param == BoardTransientCcPopupBlocked)
			{
				if (mCcPopups.size() >= 48)
					mCcPopups.erase(mCcPopups.begin());
				const bool isTrigger = fx.param == BoardTransientCcPopupTrigger;
				mCcPopups.push_back(ReplicaCcPopup{
					fx.source_id,
					Q4ToFloat(fx.x_q4),
					Q4ToFloat(fx.y_q4),
					0.0f,
					isTrigger ? 76.0f : 62.0f,
					isTrigger
				});
			}
			continue;
		}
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
			const int maxTicks = fx.targets.size() >= 3 ? std::max(1, static_cast<int>(fx.targets[2] & 0xFFu)) : 20;
			te.durationSec = static_cast<float>(maxTicks) / kTicksPerSec;
		}
		else if (fx.fx_kind == 2)
		{
			te.radius = static_cast<float>(fx.param);
			te.durationSec = static_cast<float>(PeaShockwave::Duration) / kTicksPerSec;
		}
		else if (fx.fx_kind == 3)
		{
			te.durationSec = static_cast<float>(Board::SoulBlastVisualTicks) / kTicksPerSec;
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
	const double oldTick = mClock.RenderTick();
	mClock.Advance(dt, nowMs);
	const float coastMs = mClock.CoastMs();
	const double renderTick = mClock.RenderTick();
	const float simTicks = static_cast<float>(renderTick - oldTick);
	mPoolCounter += static_cast<uint32_t>(std::max(1.0f, dt * 100.0f));
	if (mWeatherAnim.hasSample)
	{
		if (mWeatherAnim.blowOutSec > 0.0f)
			mWeatherAnim.blowOutSec = std::max(0.0f, mWeatherAnim.blowOutSec - dt);
		const auto ph = static_cast<WeatherOverlaySystem::Phase>(mWeatherAnim.phase);
		if (ph == WeatherOverlaySystem::Phase::Active)
		{
			const float maxFadeSec = static_cast<float>(WeatherOverlaySystem::kFadeInTicks) * 0.01f;
			mWeatherAnim.fadeInSec = std::min(maxFadeSec, mWeatherAnim.fadeInSec + dt);
		}
		else
		{
			const auto dec = WeatherOverlaySystem::DecodeSyncPhaseCode(mWeatherAnim.lastPhaseCode);
			const float minBound = dec.minRatio * mWeatherAnim.totalSec;
			mWeatherAnim.remainingSec = std::max(minBound, mWeatherAnim.remainingSec - dt);
		}
	}

	for (auto& [_, p] : mPlants)
	{
		double cursor = oldTick;
		auto advance = [&](double tick) {
			for (auto& anim : p.animations) anim.Advance(static_cast<float>(tick - cursor) / kTicksPerSec);
			cursor = tick;
		};
		while (!p.pendingClips.empty() && p.pendingClips.front().first <= renderTick)
		{
			advance(std::max(cursor, static_cast<double>(p.pendingClips.front().first)));
			p.SetClips(p.pendingClips.front().second);
			p.pendingClips.erase(p.pendingClips.begin());
		}
		advance(renderTick);
		if (p.hasRollPos && p.rollLerp < 1.0f)
		{
			p.rollLerp = std::min(1.0f, p.rollLerp + dt * 20.0f);
			p.rollX = p.prevRollX + (p.targetRollX - p.prevRollX) * p.rollLerp;
			p.rollY = p.prevRollY + (p.targetRollY - p.prevRollY) * p.rollLerp;
		}
		if (p.wakeBounceTicks > 0.0f)
			p.wakeBounceTicks = std::max(0.0f, p.wakeBounceTicks - simTicks);
		if (p.eatenFlashTicks > 0.0f)
			p.eatenFlashTicks = std::max(0.0f, p.eatenFlashTicks - simTicks);
	}

	const float spriteLerpRate = static_cast<float>(1000.0 / std::clamp(mClock.EwmaIntervalMs(), 25.0, 120.0));
	for (auto& [_, sp] : mSpriteInterp)
	{
		if (sp.lerp < 1.0f)
		{
			sp.lerp = std::min(1.0f, sp.lerp + dt * spriteLerpRate);
			sp.x = sp.prevX + (sp.targetX - sp.prevX) * sp.lerp;
			sp.y = sp.prevY + (sp.targetY - sp.prevY) * sp.lerp;
			sp.frame = InterpolateSpriteFrameValue(sp.prevFrame, sp.targetFrame, sp.lerp, sp.flags);
		}
	}

	// 2) Zombies: 5-regime residual decoupling & coasting plant soft-collision wall
	for (auto& [_, z] : mZombies)
	{
		z.prevXVis = z.xVis;
		z.clampedByPlantWall = false;
		z.spawnFadeTicks = std::min(35.0f, z.spawnFadeTicks + dt * kTicksPerSec);
		if (z.hitFlashTicks > 0.0f)
			z.hitFlashTicks = std::max(0.0f, z.hitFlashTicks - simTicks);
		if (z.shieldFlashTicks > 0.0f)
			z.shieldFlashTicks = std::max(0.0f, z.shieldFlashTicks - simTicks);
		if (z.shieldRecoilTicks > 0.0f)
			z.shieldRecoilTicks = std::max(0.0f, z.shieldRecoilTicks - simTicks);
		if (z.electricCharred)
			z.electricCharAgeTicks += simTicks;
		if ((z.visualFlags & ZombieVisualMowered) != 0)
			z.moweredAgeTicks += simTicks;
		if ((z.visualFlags & ZombieVisualBouncingSpin) != 0)
			z.bounceSpinTicks += simTicks;
		if (z.zombiePhase == PHASE_BOBSLED_CRASHING)
			z.bobsledCrashTicks = std::min(100.0f, z.bobsledCrashTicks + simTicks);
		if (z.dying && z.kind != ZOMBIE_BOSS && z.kind != ZOMBIE_ZAMBONI && z.kind != ZOMBIE_CATAPULT &&
			z.zombiePhase != PHASE_ZOMBIE_BURNED && z.zombiePhase != PHASE_ZOMBIE_MOWERED &&
			z.animation.phase >= 0.99f)
		{
			if (z.corpseFadeTicks < 0.0f)
				z.corpseFadeTicks = (z.stateFlags & ZombieInPool) != 0 ? 10.0f : 100.0f;
			else
				z.corpseFadeTicks = std::max(0.0f, z.corpseFadeTicks - simTicks);
		}

		const bool hardCC = IsZombieHardCC(z);
		const bool walking = !(z.stateFlags & ZombieSpecialMotion) && z.RegularWalk();

		if (z.dying)
		{
			z.animation.Advance(dt);
			z.xVis = z.xAuth;
			z.yVis = z.yAuth;
			z.altitude = z.altAuth + z.errAlt;
			continue;
		}
		if (hardCC && z.kind != ZOMBIE_BOSS)
		{
			// Regime 2: Hard CC (frozen/buttered/shocked) -> vx = 0 & freeze residual e_x (no sliding!)
			z.xVis = z.xAuth + z.errX;
			z.yVis = z.yAuth + z.errY;
			z.altitude = z.altAuth + z.errAlt;
			continue;
		}

		z.animation.Advance(simTicks / kTicksPerSec);
		// Smooth 100 Hz altitude extrapolation + residual damping (pool submersion/rising, Pogo, Dolphin, Ladder, Gargantuar, Bungee).
		// Preserve negative altitudes (e.g. -40 pool depth, -32 dancer, -90 snorkel, -150 ambush rising) and bound coasting vz drift.
		if (z.vz != 0.0f && renderTick <= static_cast<double>(z.lastAltTick) + 8.0)
			z.altAuth = std::clamp(z.altAuth + z.vz * simTicks, -220.0f, 1200.0f);
		else if (z.vz != 0.0f)
			z.vz = 0.0f;
		z.errAlt *= std::exp(-16.0f * dt);
		if (std::abs(z.errAlt) < 0.05f) z.errAlt = 0.0f;
		z.altitude = z.altAuth + z.errAlt;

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
	while (!mPendingProjectiles.empty() && mPendingProjectiles.front().first <= renderTick)
	{
		auto& [tick, events] = mPendingProjectiles.front();
		ApplyProjectiles(events, false, false, tick);
		mPendingProjectiles.pop_front();
	}
	const bool hasRoof = SceneBackground() == BACKGROUND_5_ROOF || SceneBackground() == BACKGROUND_6_BOSS;
	for (auto& [_, pr] : mProjectiles)
	{
		if (renderTick < pr.spawnTick) continue;
		const bool wasVisible = pr.visible;
		pr.visible = true;
		const float dtTicks = static_cast<float>(renderTick - pr.refTick);
		const float totalAge = std::max(0.0f, static_cast<float>(renderTick - pr.spawnTick));
		const auto motion = static_cast<ProjectileMotion>(pr.motionType);
		const auto pt = static_cast<ProjectileType>(pr.kind);

		float solvedX = pr.spawnX + pr.vx * dtTicks;
		float solvedY = pr.spawnY + pr.vy * dtTicks;
		float solvedZ = pr.spawnZ;

		if (motion == MOTION_HOMING)
		{
			if (!pr.simInitialized)
			{
				pr.simInitialized = true;
				pr.curX = pr.spawnX;
				pr.curY = pr.spawnY;
				pr.curVx = pr.vx;
				pr.curVy = pr.vy;
				pr.ageTicks = static_cast<float>(pr.refTick - pr.spawnTick);
				pr.stepRemainder = std::max(0.0f, dtTicks);
			}
			else
			{
				pr.stepRemainder += std::max(0.0f, simTicks);
			}
			// Exact 100 Hz mirror of Projectile.cpp:1391-1416 (angular velocity-vector steering + tangent rotation).
			const int steps = std::min(25, static_cast<int>(std::floor(pr.stepRemainder)));
			pr.stepRemainder -= static_cast<float>(steps);
			for (int step = 0; step < steps; ++step)
			{
				pr.ageTicks += 1.0f;
				if (pr.targetZombieId != 0)
				{
					if (auto zIt = mZombies.find(pr.targetZombieId); zIt != mZombies.end() && !zIt->second.dying)
					{
						const float tx = zIt->second.xVis + 40.0f;
						const float ty = zIt->second.yVis - zIt->second.altitude + 58.0f;
						const float px = pr.curX + 20.0f;
						const float py = pr.curY + 20.0f;
						const float dx = tx - px;
						const float dy = ty - py;
						const float dist = std::hypot(dx, dy);
						if (dist > 0.001f)
						{
							const float invScale = 1.0f / std::max(0.5f, pr.homingSpeedScale);
							float mx = pr.curVx * invScale + (dx / dist) * (0.001f * pr.ageTicks);
							float my = pr.curVy * invScale + (dy / dist) * (0.001f * pr.ageTicks);
							const float mLen = std::hypot(mx, my);
							if (mLen > 0.0001f)
							{
								mx = (mx / mLen) * 2.0f;
								my = (my / mLen) * 2.0f;
								pr.curVx = mx * pr.homingSpeedScale;
								pr.curVy = my * pr.homingSpeedScale;
								pr.rotation = -std::atan2(pr.curVy, pr.curVx);
							}
						}
					}
				}
				pr.curX += pr.curVx;
				pr.curY += pr.curVy;
			}
			const float kRes = std::exp(-18.0f * dt);
			pr.residualX *= kRes;
			pr.residualY *= kRes;
			solvedX = pr.curX + pr.curVx * pr.stepRemainder + pr.residualX;
			solvedY = pr.curY + pr.curVy * pr.stepRemainder + pr.residualY;
		}
		else if (pt == PROJECTILE_BLOOMERANG)
		{
			if (!pr.simInitialized)
			{
				pr.simInitialized = true;
				pr.curX = pr.spawnX;
				pr.curY = pr.spawnY;
				pr.curVx = pr.vx;
				pr.stepRemainder = std::max(0.0f, dtTicks);
			}
			else
			{
				pr.stepRemainder += std::max(0.0f, simTicks);
			}
			const bool returning = (pr.visualFlags & ProjReturning) != 0;
			const int steps = std::min(25, static_cast<int>(std::floor(pr.stepRemainder)));
			pr.stepRemainder -= static_cast<float>(steps);
			for (int step = 0; step < steps; ++step)
			{
				if (!returning)
					pr.curVx = std::clamp((800.0f - pr.curX) * 0.25f, 1.0f, 5.0f);
				else
					pr.curVx = std::max(-5.0f, pr.curVx - 0.65f);
				pr.curX = std::min(800.0f, pr.curX + pr.curVx);
			}
			const float kRes = std::exp(-18.0f * dt);
			pr.residualX *= kRes;
			pr.residualY *= kRes;
			solvedX = pr.curX + pr.curVx * pr.stepRemainder + pr.residualX;
			if (!returning)
				solvedX = std::min(800.0f, solvedX);
			solvedY = pr.curY + pr.residualY;
		}
		else if ((pr.visualFlags & ProjRicochet) != 0)
		{
			if (!pr.simInitialized)
			{
				pr.simInitialized = true;
				pr.curX = pr.spawnX;
				pr.curY = pr.spawnY;
				pr.curVx = pr.vx;
				pr.curVy = pr.vy;
				pr.stepRemainder = std::max(0.0f, dtTicks);
			}
			else
			{
				pr.stepRemainder += std::max(0.0f, simTicks);
			}
			const int steps = std::min(25, static_cast<int>(std::floor(pr.stepRemainder)));
			pr.stepRemainder -= static_cast<float>(steps);
			for (int step = 0; step < steps; ++step)
			{
				if (pr.targetZombieId != 0)
				{
					if (auto zIt = mZombies.find(pr.targetZombieId); zIt != mZombies.end() && !zIt->second.dying)
					{
						const float dx = (zIt->second.xVis + 40.0f) - (pr.curX + 20.0f);
						const float dy = (zIt->second.yVis - zIt->second.altitude + 58.0f) - (pr.curY + 20.0f);
						const float dist = std::hypot(dx, dy);
						if (dist > 0.01f)
						{
							const float speed = 3.0f * FORWARD_PROJECTILE_SPEED;
							pr.curVx = (dx / dist) * speed;
							pr.curVy = (dy / dist) * speed;
						}
					}
				}
				pr.curX += pr.curVx;
				pr.curY += pr.curVy;
			}
			const float kRes = std::exp(-18.0f * dt);
			pr.residualX *= kRes;
			pr.residualY *= kRes;
			solvedX = pr.curX + pr.curVx * pr.stepRemainder + pr.residualX;
			solvedY = pr.curY + pr.curVy * pr.stepRemainder + pr.residualY;
		}
		else if (pt == PROJECTILE_EXPLORER_TORCH)
		{
			const float t = std::clamp(totalAge / 60.0f, 0.0f, 1.0f);
			solvedZ = -640.0f * t * (1.0f - t);
			pr.rotation = totalAge * (4.0f * static_cast<float>(PI) / 60.0f);
		}
		else if (pt == PROJECTILE_TOMB_RAISER_BONE)
		{
			const float flight = static_cast<float>(std::max(25, TombRaiserSideTable::ReadConfig().boneFlightTicks));
			const float t = std::clamp(totalAge / flight, 0.0f, 1.0f);
			solvedZ = -580.0f * t * (1.0f - t);
			pr.rotation = totalAge * (6.0f * static_cast<float>(PI) / flight);
		}
		else if ((pr.visualFlags & ProjCobArtillery) != 0)
		{
			solvedX = pr.spawnX;
			solvedY = pr.spawnY;
			solvedZ = pr.spawnZ + pr.vz * dtTicks;
			pr.rotation = pr.vz < 0.0f ? (static_cast<float>(PI) * 0.5f) : (-static_cast<float>(PI) * 0.5f);
		}
		else if ((pr.visualFlags & ProjFamilyMeteor) != 0)
		{
			solvedZ = std::min(0.0f, pr.spawnZ + pr.vz * dtTicks);
		}
		else if (motion == MOTION_LOBBED)
		{
			solvedZ = pr.spawnZ + pr.vz * dtTicks + 0.5f * pr.accZ * dtTicks * (dtTicks + 1.0f);
			if (hasRoof && pt != PROJECTILE_COBBIG)
			{
				// Board::GetPosYBasedOnRow and Projectile::UpdateMotion offset Y and Z in opposite directions.
				const float slope = (std::max(0.0f, 440.0f - solvedX) - std::max(0.0f, 440.0f - pr.spawnX)) * 0.25f;
				solvedY += slope;
				solvedZ -= slope;
			}
			if (pt == PROJECTILE_COBBIG)
			{
				const float vzNow = pr.vz + pr.accZ * dtTicks;
				pr.rotation = -std::atan2(vzNow, std::abs(pr.vx) > 0.01f ? pr.vx : 0.01f);
			}
			else if (pr.rotationSpeed != 0.0f)
			{
				pr.rotation += pr.rotationSpeed * simTicks;
			}
		}
		else if (motion == MOTION_THREEPEATER)
		{
			solvedY = pr.spawnY + pr.vy * (1.0f - std::pow(0.97f, dtTicks)) / 0.03f;
			if (pt == PROJECTILE_COBBIG)
			{
				const float vyNow = pr.vy * std::pow(0.97f, std::max(0.0f, dtTicks));
				pr.rotation = -std::atan2(vyNow, std::abs(pr.vx) > 0.01f ? pr.vx : 3.33f);
			}
		}
		else if (motion == MOTION_BEE || motion == MOTION_BEE_BACKWARDS)
		{
			solvedY = pr.spawnY - 0.5f * std::min(totalAge, 60.0f);
		}
		else if (motion == MOTION_FLOAT_OVER)
		{
			const float curVz = std::min(0.0f, pr.vz + 0.002f * dtTicks);
			solvedY = pr.spawnY + (pr.vz + curVz) * 0.5f * dtTicks;
			pr.rotation = 0.3f - 0.7f * curVz * static_cast<float>(PI) * 0.25f;
		}
		else if (motion == MOTION_STAR || pt == PROJECTILE_PRIMAL_PEA)
		{
			if (std::abs(pr.residualX) > 0.05f || std::abs(pr.residualY) > 0.05f)
			{
				const float kRes = std::exp(-18.0f * dt);
				pr.residualX *= kRes;
				pr.residualY *= kRes;
				solvedX += pr.residualX;
				solvedY += pr.residualY;
			}
			pr.rotation += pr.rotationSpeed * simTicks;
		}
		else if (pt == PROJECTILE_COBBIG)
		{
			pr.rotation = -std::atan2(pr.vy, std::abs(pr.vx) > 0.01f ? pr.vx : 0.01f);
		}

		// Non-piercing PendingImpactHold (max 120 ms) to prevent visual chest-clipping before ProjImpact arrives
		if (wasVisible && pr.AllowsHold() && motion == MOTION_STRAIGHT && pr.vx > 0.0f)
		{
			if (pr.pendingImpactHold)
			{
				pr.holdElapsedMs += dt * 1000.0f;
				const auto target = mZombies.find(pr.holdTargetId);
				const bool targetAlive = target != mZombies.end() && target->second.row == pr.row && !target->second.dying &&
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
					if (z.row != pr.row || z.dying || std::abs(z.yVis - z.altitude - solvedY - solvedZ) > 90 || (z.stateFlags & ZombieCharmed) ||
						std::ranges::find(pr.releasedTargets, zid) != pr.releasedTargets.end()) continue;
					const float edgeX = z.xVis + 18.0f;
					if (edgeX >= pr.xVis && solvedX >= edgeX && solvedX - edgeX <= PendingImpactMatchPx && edgeX < bestEdge)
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
		if (wasVisible && motion == MOTION_STRAIGHT && (solvedX - pr.xVis) * pr.vx < 0)
			solvedX = pr.xVis;
		pr.xVis = solvedX;
		pr.yVis = solvedY;
		pr.zVis = solvedZ;
	}

	// 4) Sample loot on the same buffered clock as the world.
	std::erase_if(mLoot, [renderTick](const auto& pair) {
		return pair.second.goneTick && pair.second.goneTick <= renderTick;
	});
	for (auto& [_, loot] : mLoot) loot.Sample(renderTick);

	// 5) Age & prune transient effects + CC immunity countdowns/popups + step replica-private native particles at fixed 100 Hz
	for (auto& ef : mEffects) ef.ageSec += dt;
	std::erase_if(mEffects, [](const TransientEffect& ef) { return ef.ageSec >= ef.durationSec; });

	const float ccStepTicks = dt * kTicksPerSec;
	for (auto it = mCcStates.begin(); it != mCcStates.end(); )
	{
		const auto zit = mZombies.find(it->first);
		if (zit == mZombies.end() || zit->second.dying || (zit->second.stateFlags & ZombieCharmed) != 0)
		{
			it = mCcStates.erase(it);
			continue;
		}
		auto& cs = it->second;
		if (cs.triggerBurstTicks > 0.0f)
			cs.triggerBurstTicks = std::max(0.0f, cs.triggerBurstTicks - ccStepTicks);
		if (cs.mode == BoardTransientCcModeImmune)
		{
			cs.immuneTicks = std::max(0.0f, cs.immuneTicks - ccStepTicks);
			if (cs.immuneTicks <= 0.0f && cs.triggerBurstTicks <= 0.0f)
			{
				it = mCcStates.erase(it);
				continue;
			}
		}
		else if (cs.mode == BoardTransientCcModeBurstOnly && cs.triggerBurstTicks <= 0.0f)
		{
			it = mCcStates.erase(it);
			continue;
		}
		++it;
	}
	for (auto& pop : mCcPopups)
		pop.ageTicks += ccStepTicks;
	std::erase_if(mCcPopups, [](const ReplicaCcPopup& pop) { return pop.ageTicks >= pop.maxTicks; });

	mParticleTickAccum += dt * kTicksPerSec;
	const int particleSteps = std::min(10, static_cast<int>(std::floor(mParticleTickAccum)));
	mParticleTickAccum -= static_cast<float>(particleSteps);
	if (particleSteps > 0)
	{
		for (int s = 0; s < particleSteps; ++s)
		{
			if (mShakeCounter > 0)
				--mShakeCounter;
			for (auto& ib : mIceBlasts)
			{
				if (ib.timer > 0) --ib.timer;
			}
			std::erase_if(mIceBlasts, [](const ReplicaIceBlast& ib) { return ib.timer <= 0; });
			for (auto& ba : mBurnAsh)
			{
				if (ba.timer > 0) --ba.timer;
			}
			std::erase_if(mBurnAsh, [](const ReplicaBurnAsh& ba) { return ba.timer <= 0; });

			UpdateDerivedReplicaParticles();
			if (mParticleHolder)
			{
				for (PvzpParticleSystem* ps : mParticleHolder->mParticleSystems)
				{
					if (!ps) continue;
					if (!ps->mDead)
						ps->Update();
					if (ps->mDead)
						mParticleHolder->mParticleSystems.DataArrayFree(ps);
				}
			}
		}
	}

	// 6) Advance per-seat widescreen bush fade-in, rustle damping, falling leaves & zombie triggers
	UpdateBushSimulation(dt);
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
		if (SolarSageSideTable::Locked(static_cast<SeedType>(p.seedType), static_cast<PlantState>(p.actionTag))) continue;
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
		e.armor = p.armor;
		e.maxArmor = p.maxArmor;
		const uint8_t star = p.starAndFlags & 0x07u;
		e.starLevel = std::min<uint8_t>(star, 3);
		if (p.armor > 0)
			e.effects.push_back({PlantStatusView::Kind::Armor, p.armor, p.maxArmor, 0});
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

void ReplicaWorld::BuildTilePlantDrawOrder(uint8_t row, uint8_t col, std::vector<PlantDrawOp>& outOps) const
{
	outOps.clear();
	std::vector<const ReplicaPlant*> carriers, pumpkins, mains;
	for (const auto& [_, p] : mPlants)
	{
		if (p.row != row || p.col != col || !ValidReplicaPlant(p.seedType, p.imitaterType, p.col, p.row))
			continue;
		const auto effective = (p.seedType == SEED_IMITATER && p.imitaterType < NUM_SEEDS_IN_CHOOSER)
			? static_cast<SeedType>(p.imitaterType) : static_cast<SeedType>(p.seedType);
		if (p.layer == 0 || effective == SEED_FLOWERPOT || effective == SEED_LILYPAD)
			carriers.push_back(&p);
		else if (p.layer == 2 || effective == SEED_PUMPKINSHELL)
			pumpkins.push_back(&p);
		else
			mains.push_back(&p);
	}
	const auto byId = [](const ReplicaPlant* a, const ReplicaPlant* b) { return a->id < b->id; };
	std::ranges::sort(carriers, byId);
	std::ranges::sort(pumpkins, byId);
	std::ranges::sort(mains, byId);

	// Exact native Board/Plant::Draw layering: Carrier -> PumpkinBack (Group 1) -> Main -> PumpkinFront (Group 0)
	for (const auto* p : carriers)
		outOps.push_back({p, PlantDrawPass::Carrier});
	for (const auto* p : pumpkins)
		outOps.push_back({p, PlantDrawPass::PumpkinBack});
	for (const auto* p : mains)
		outOps.push_back({p, PlantDrawPass::Main});
	for (const auto* p : pumpkins)
		outOps.push_back({p, PlantDrawPass::PumpkinFront});
}

std::optional<RelayClient::StageInfo::BossInfo> ReplicaWorld::ResolveBossInfo(const LawnApp* app) const
{
	if (app && app->mRelay)
	{
		const auto& room = app->mRelay->GetRoom();
		if (room.hasStage && room.stage.boss.active)
			return room.stage.boss;
	}
	if (mEnvHud.boss && mEnvHud.boss->boss_max_hp > 0)
	{
		const auto& b = *mEnvHud.boss;
		RelayClient::StageInfo::BossInfo info{};
		info.active = true;
		info.hp = b.boss_hp;
		info.maxHp = b.boss_max_hp;
		const double p2 = ActiveGameConfig::Number("boss_zomboss.phaseThresholds.p2", 0.80, 0.05, 0.99);
		const double p3 = ActiveGameConfig::Number("boss_zomboss.phaseThresholds.p3", 0.25, 0.01, 0.95);
		const double ratio = static_cast<double>(b.boss_hp) / static_cast<double>(b.boss_max_hp);
		info.phase = ratio <= p3 ? 3 : (ratio <= p2 ? 2 : 1);
		info.action = b.action_kind;
		info.actionRow = b.action_row;
		info.actionCol = b.action_col;
		info.actionIsFire = (b.warn_mask & 1u) != 0;
		info.actionRemainingMs = b.action_remaining_ms;
		return info;
	}
	return std::nullopt;
}

int ReplicaWorld::ReadBossElements(std::array<BattleHud::ElementReadout, 2>& out) const
{
	for (const auto& [_, z] : mZombies)
	{
		if (z.kind != ZOMBIE_BOSS || z.dying)
			continue;
		int count = 0;
		auto addSlot = [&](uint8_t typeVal, uint16_t bp) {
			if (count >= 2 || typeVal == 0 || bp == 0)
				return;
			const auto type = static_cast<ElementType>(typeVal);
			if (count == 1 && out[0].type == type)
				return;
			const float ratio = std::clamp(static_cast<float>(bp) / 10000.0f, 0.0f, 1.0f);
			out[count++] = {type, ratio, std::clamp(static_cast<int>(std::lround(ratio * 100.0f)), 1, 100), 0};
		};
		addSlot(z.slot0Type, z.slot0Bp);
		addSlot(z.slot1Type, z.slot1Bp);
		return count;
	}
	return 0;
}

bool ReplicaDrawSet::IsStaticCustomSprite(uint32_t assetHash)
{
	return (assetHash >= SpriteAssetMagnetBase && assetHash < SpriteAssetMagnetBase + 64u) ||
		assetHash == SpriteAssetCobTarget;
}

bool ReplicaDrawSet::IsPlaceholder(const CustomSpriteEntry& sprite)
{
	return sprite.asset_hash >= NUM_REANIMS && !IsStaticCustomSprite(sprite.asset_hash);
}

ReplicaDrawSet ReplicaWorld::BuildDrawSet() const
{
	ReplicaDrawSet set;
	for (const auto& [_, item] : mGridItems)
		if (item.kind < GridKindPotatoScorch && item.row < set.grid.size() && item.col < MAX_GRID_SIZE_X)
			set.grid[item.row].push_back(&item);
	for (const auto& sprite : mCustomSprites.entries)
	{
		if ((sprite.flags & SpriteBossPose) && sprite.asset_hash == REANIM_BOSS)
			set.bossPose = &sprite;
		else if (sprite.flags & SpriteGround)
			set.ground.push_back(&sprite);
		else if ((sprite.flags & SpriteRowSorted) != 0 && DecodeSpriteRowBucket(sprite.flags) < set.rowSprites.size())
			set.rowSprites[DecodeSpriteRowBucket(sprite.flags)].push_back(&sprite);
		else
			set.foreground.push_back(&sprite);
	}
	for (const auto& [_, z] : mZombies)
	{
		if (z.kind == ZOMBIE_BOSS)
		{
			set.boss = &z;
			set.bossParts = {};
			if (z.dying)
			{
				set.bossParts.backArmRow = 1;
			}
			else if (z.zombiePhase == PHASE_BOSS_STOMPING || (mEnvHud.boss && mEnvHud.boss->action_kind == 3))
			{
				const float phase = z.animation.phase;
				if (phase > 0.25f && phase < 0.75f)
				{
					const uint8_t stompRow = mEnvHud.boss ? mEnvHud.boss->action_row : z.row;
					if (stompRow == 1)
						set.bossParts.backLegRow = 2;
					else if (stompRow == 3)
						set.bossParts.frontLegRow = 4;
				}
			}
			continue;
		}
		if (z.row < set.zombies.size()) set.zombies[z.row].push_back(&z);
	}
	return set;
}

namespace
{
void RefreshReplicaLayeredArmorTracks(Reanimation& reanim, const ReplicaZombie& z)
{
	if (!reanim.mDefinition || !reanim.mTrackInstances)
		return;
	const bool headless = (z.stateFlags & ZombieHeadless) != 0;
	const auto zt = static_cast<ZombieType>(z.kind);
	const auto ht = static_cast<HelmType>(z.helmType);
	const auto st = static_cast<ShieldType>(z.shieldType);
	const int helmDmg = ReplicaDamageIndex(z.helmHp, z.helmMaxHp);
	const int shieldDmg = ReplicaDamageIndex(z.shieldHp, z.shieldMaxHp);

	if (reanim.mReanimationType == REANIM_ZOMBIE && Zombie::UsesPlainLayeredTracks(zt))
	{
		const bool showCone = !headless && z.helmHp > 0 && ht == HELMTYPE_TRAFFIC_CONE;
		const bool showBucket = !headless && z.helmHp > 0 && ht == HELMTYPE_PAIL;
		if (reanim.TrackExists("anim_cone"))
		{
			reanim.AssignRenderGroupToTrack("anim_cone", showCone ? RENDER_GROUP_NORMAL : RENDER_GROUP_HIDDEN);
			reanim.SetImageOverride("anim_cone",
				showCone && helmDmg != 0 ? Zombie::LayeredHelmImage(HELMTYPE_TRAFFIC_CONE, helmDmg) : nullptr);
		}
		if (reanim.TrackExists("anim_bucket"))
		{
			reanim.AssignRenderGroupToTrack("anim_bucket", showBucket ? RENDER_GROUP_NORMAL : RENDER_GROUP_HIDDEN);
			reanim.SetImageOverride("anim_bucket",
				showBucket && helmDmg != 0 ? Zombie::LayeredHelmImage(HELMTYPE_PAIL, helmDmg) : nullptr);
		}
		reanim.AssignRenderGroupToPrefix("anim_hair",
			(!headless && z.helmHp <= 0 && z.extraHelmHp <= 0 && !(z.stateFlags & ZombieBlindBox))
				? RENDER_GROUP_NORMAL : RENDER_GROUP_HIDDEN);
		if (reanim.TrackExists("anim_screendoor"))
		{
			if (st == SHIELDTYPE_NEWSPAPER || z.shieldHp <= 0)
			{
				reanim.AssignRenderGroupToTrack("anim_screendoor", RENDER_GROUP_HIDDEN);
				reanim.SetImageOverride("anim_screendoor", nullptr);
			}
			else if (st == SHIELDTYPE_DOOR)
			{
				reanim.AssignRenderGroupToTrack("anim_screendoor", RENDER_GROUP_SHIELD);
				reanim.SetImageOverride("anim_screendoor", shieldDmg == 2 ? IMAGE_REANIM_ZOMBIE_SCREENDOOR3 :
					(shieldDmg == 1 ? IMAGE_REANIM_ZOMBIE_SCREENDOOR2 : nullptr));
			}
		}
	}
	else
	{
		if (!headless && z.helmHp > 0)
		{
			if (ht == HELMTYPE_TRAFFIC_CONE && reanim.TrackExists("anim_cone"))
			{
				reanim.AssignRenderGroupToTrack("anim_cone", RENDER_GROUP_NORMAL);
				if (helmDmg != 0)
					reanim.SetImageOverride("anim_cone", Zombie::LayeredHelmImage(HELMTYPE_TRAFFIC_CONE, helmDmg));
			}
			else if (ht == HELMTYPE_PAIL && zt == ZOMBIE_PAIL && reanim.TrackExists("anim_bucket"))
			{
				reanim.AssignRenderGroupToTrack("anim_bucket", RENDER_GROUP_NORMAL);
				if (helmDmg != 0)
					reanim.SetImageOverride("anim_bucket", Zombie::LayeredHelmImage(HELMTYPE_PAIL, helmDmg));
			}
			else if (ht == HELMTYPE_FOOTBALL && reanim.TrackExists("zombie_football_helmet"))
			{
				reanim.AssignRenderGroupToTrack("zombie_football_helmet", RENDER_GROUP_NORMAL);
				if (helmDmg != 0)
					reanim.SetImageOverride("zombie_football_helmet", Zombie::LayeredHelmImage(HELMTYPE_FOOTBALL, helmDmg));
			}
		}
		if (st == SHIELDTYPE_DOOR && z.shieldHp > 0 && reanim.TrackExists("anim_screendoor"))
		{
			reanim.SetImageOverride("anim_screendoor", shieldDmg == 2 ? IMAGE_REANIM_ZOMBIE_SCREENDOOR3 :
				(shieldDmg == 1 ? IMAGE_REANIM_ZOMBIE_SCREENDOOR2 : nullptr));
		}
		else if (st == SHIELDTYPE_LADDER && z.shieldHp > 0 && reanim.TrackExists("Zombie_ladder_1"))
		{
			reanim.SetImageOverride("Zombie_ladder_1", shieldDmg == 2 ? IMAGE_REANIM_ZOMBIE_LADDER_1_DAMAGE2 :
				(shieldDmg == 1 ? IMAGE_REANIM_ZOMBIE_LADDER_1_DAMAGE1 : nullptr));
		}
	}

	if (zt == ZOMBIE_FLAG && !headless && (z.stateFlags & ZombieHasObject) != 0 && reanim.TrackExists("Zombie_flaghand"))
		reanim.AssignRenderGroupToTrack("Zombie_flaghand", RENDER_GROUP_NORMAL);

	if ((z.stateFlags & ZombieBlindBox) != 0)
	{
		reanim.AssignRenderGroupToPrefix("anim_head", RENDER_GROUP_HIDDEN);
		reanim.AssignRenderGroupToPrefix("anim_hair", RENDER_GROUP_HIDDEN);
		reanim.AssignRenderGroupToPrefix("anim_jaw", RENDER_GROUP_HIDDEN);
		reanim.AssignRenderGroupToPrefix("anim_tongue", RENDER_GROUP_HIDDEN);
	}

	if ((z.stateFlags & ZombieInPool) != 0)
	{
		auto setupWaterTrack = [&](const char* name, bool ignoreColor) {
			if (!reanim.TrackExists(name))
				return;
			auto& inst = reanim.mTrackInstances[reanim.FindTrackIndex(name)];
			inst.mIgnoreClipRect = true;
			if (ignoreColor)
			{
				inst.mIgnoreColorOverride = true;
				inst.mIgnoreExtraAdditiveColor = true;
			}
		};
		if (reanim.mReanimationType == REANIM_ZOMBIE)
		{
			setupWaterTrack("Zombie_duckytube", false);
			setupWaterTrack("Zombie_outerarm_hand", false);
			setupWaterTrack("Zombie_innerarm3", false);
			setupWaterTrack("Zombie_whitewater", true);
			setupWaterTrack("Zombie_whitewater2", true);
		}
		else if (reanim.mReanimationType == REANIM_SNORKEL)
		{
			setupWaterTrack("Zombie_snorkle_whitewater", true);
			setupWaterTrack("Zombie_snorkle_whitewater2", true);
		}
		else if (reanim.mReanimationType == REANIM_ZOMBIE_DOLPHINRIDER)
		{
			setupWaterTrack("zombie_dolphinrider_whitewater", true);
			setupWaterTrack("zombie_dolphinrider_dolphininwater", true);
		}
	}
}

void SetupReplicaBodyTracks(Reanimation* reanim, const ReplicaZombie* z, bool placeholder)
{
	if (placeholder && reanim->mReanimationType == REANIM_ZOMBIE)
		Zombie::SetupReanimLayers(reanim, ZOMBIE_NORMAL);
	else if (z->trackBitmap.empty() && reanim->mReanimationType == REANIM_ZOMBIE)
		Zombie::SetupReanimLayers(reanim, static_cast<ZombieType>(z->kind));
	else if (!placeholder && reanim->mDefinition && reanim->mTrackInstances)
	{
		const int tc = std::min<int>(reanim->mDefinition->mTracks.count, 192);
		for (int ti = 0; ti < tc; ++ti)
		{
			auto git = z->nonZeroTracks.find(static_cast<uint8_t>(ti));
			const bool hidden = static_cast<size_t>(ti / 8) < z->trackBitmap.size() && !(z->trackBitmap[ti / 8] & (1u << (ti % 8)));
			const int group = git != z->nonZeroTracks.end() ? git->second : RENDER_GROUP_NORMAL;
			reanim->SetTrackRenderGroup(ti, hidden ? RENDER_GROUP_HIDDEN :
				std::clamp(group, static_cast<int>(RENDER_GROUP_HIDDEN), static_cast<int>(RENDER_GROUP_MAX)));
		}
	}
	RefreshReplicaLayeredArmorTracks(*reanim, *z);
}

void DrawReplicaIceStrip(Sexy::Graphics& g, int iceMinX, int posY)
{
	if (!IMAGE_ICE || !IMAGE_ICE_CAP)
		return;
	const int height = IMAGE_ICE->GetHeight();
	const int width = IMAGE_ICE->GetWidth();
	if (width <= 0 || height <= 0)
		return;
	const int beginX = iceMinX + 13;
	int deltaX = 0;
	for (int posX = beginX; posX < BOARD_WIDTH; posX += deltaX)
	{
		if (posX == beginX)
		{
			deltaX = (BOARD_WIDTH - beginX) % width;
			if (!deltaX) deltaX = width;
		}
		else
		{
			deltaX = width;
		}
		Sexy::Rect src(width - deltaX, 0, deltaX, height);
		Sexy::Rect dst(posX, posY, deltaX, height);
		g.DrawImage(IMAGE_ICE, dst, src);
	}
	g.DrawImage(IMAGE_ICE_CAP, iceMinX, posY);
}

void DrawReplicaIceLanes(Sexy::Graphics& lawn, const EnvTerrainData& terr, bool pool, bool roof, bool waterway)
{
	if (!IMAGE_ICE || !IMAGE_ICE_CAP)
		return;
	for (const auto& lane : terr.ice_lanes)
	{
		if (lane.row >= MAX_GRID_SIZE_Y)
			continue;
		const int posY = LawnEnvironment::GridDrawY(8, lane.row, pool, roof) + 20;
		const int iceMinX = static_cast<int>(std::lround(Q4ToFloat(lane.min_x_q4)));
		uint16_t meltedMask = 0;
		if (waterway && lane.row < WaterwayTracks::RowCount)
			meltedMask = terr.waterway_pool_mask[lane.row];
		if (meltedMask == 0)
		{
			DrawReplicaIceStrip(lawn, iceMinX, posY);
			continue;
		}
		int left = 0;
		for (int col = 0; col < MAX_GRID_SIZE_X; ++col)
		{
			if ((meltedMask & (1u << col)) == 0)
				continue;
			const int right = LAWN_XMIN + col * LAWN_TILE_WIDTH;
			if (right > left)
			{
				Sexy::Graphics strip(lawn);
				strip.ClipRect(left, 0, right - left, BOARD_HEIGHT);
				DrawReplicaIceStrip(strip, iceMinX, posY);
			}
			left = right + LAWN_TILE_WIDTH;
		}
		if (left < BOARD_WIDTH && (meltedMask & (1u << (MAX_GRID_SIZE_X - 1))) == 0)
		{
			Sexy::Graphics strip(lawn);
			strip.ClipRect(left, 0, BOARD_WIDTH - left, BOARD_HEIGHT);
			DrawReplicaIceStrip(strip, iceMinX, posY);
		}
	}
}

void DrawReplicaIceTrap(Sexy::Graphics& lawn, const ReplicaZombie& z, bool front)
{
	Sexy::Image* img = front ? IMAGE_ICETRAP : IMAGE_ICETRAP2;
	if (!img || (z.stateFlags & ZombieInPool) != 0 || z.kind == ZOMBIE_BOSS)
		return;
	float ox = 46.0f;
	float oy = -z.altitude + 92.0f;
	float scale = 1.0f;
	switch (static_cast<ZombieType>(z.kind))
	{
	case ZOMBIE_POGO: ox -= 10.0f; oy += 20.0f; break;
	case ZOMBIE_GARGANTUAR:
	case ZOMBIE_REDEYE_GARGANTUAR: ox -= 20.0f; oy -= 7.0f; scale = 1.6f; break;
	case ZOMBIE_BUNGEE: ox -= 45.0f; oy -= 23.0f; scale = 1.2f; break;
	case ZOMBIE_DIGGER: ox -= 27.0f; break;
	case ZOMBIE_CATAPULT: ox += 32.0f; break;
	case ZOMBIE_BALLOON: ox -= 9.0f; oy += 27.0f; break;
	default: break;
	}
	PvzpDrawImageScaledF(&lawn, img, z.xVis + ox, z.yVis + oy, scale, scale);
}

void DrawReplicaButter(Sexy::Graphics& lawn, const ReplicaZombie& z, Reanimation* reanim)
{
	if (!IMAGE_REANIM_CORNPULT_BUTTER_SPLAT || (z.stateFlags & ZombieHeadless) != 0)
		return;
	float bx = z.xVis + 60.0f;
	float by = z.yVis - z.altitude + 25.0f;
	float scale = 1.0f;
	if (reanim)
	{
		const char* headTrack = z.kind == ZOMBIE_CATAPULT ? "Zombie_catapult_driver_head" : "anim_head1";
		if (reanim->TrackExists(headTrack))
		{
			Sexy::SexyTransform2D mat;
			reanim->GetTrackMatrix(reanim->FindTrackIndex(headTrack), mat);
			bx = mat.m02;
			by = mat.m12;
		}
	}
	bx -= 29.0f;
	by -= 36.0f;
	switch (static_cast<ZombieType>(z.kind))
	{
	case ZOMBIE_EXPLORER:
	case ZOMBIE_TOMB_RAISER:
	case ZOMBIE_POGO: by -= 5.0f; break;
	case ZOMBIE_GARGANTUAR:
	case ZOMBIE_REDEYE_GARGANTUAR: bx -= 5.0f; by -= 15.0f; scale = 1.2f; break;
	default: break;
	}
	PvzpDrawImageScaledF(&lawn, IMAGE_REANIM_CORNPULT_BUTTER_SPLAT, bx, by, scale, scale);
}

void DrawGrid(Sexy::Graphics& g, const ReplicaGridItem& item, bool pool, bool roof, bool night, double renderTickF, MapTheme remoteTheme)
{
	if (item.kind >= GridKindPotatoScorch)
		return;
	const uint32_t tick = static_cast<uint32_t>(std::max(0.0, std::floor(renderTickF)));
	const int x = LAWN_XMIN + item.col * LAWN_TILE_WIDTH;
	const int y = LawnEnvironment::GridDrawY(item.col, item.row, pool, roof);
	const int cel = (item.col + item.row * 3) % 5;
	switch (item.kind)
	{
	case GRIDITEM_GRAVESTONE:
	{
		const auto decoded = DecodeDestructibleGraveAux(item.aux);
		if (decoded.destructible && decoded.wireVariant == GridGraveWireEgyptDestructible)
		{
			if (decoded.riseCounter > 0)
			{
				const int smoothRise = decoded.riseCounter < 100
					? std::clamp(decoded.riseCounter + static_cast<int>(std::floor(std::clamp(renderTickF - static_cast<double>(item.authTick), -15.0, 20.0))), 1, 100)
					: decoded.riseCounter;
				GridItem::DrawEgyptGraveStoneVisual(
					&g, x, y, smoothRise, decoded.damageStage, 0, decoded.hitFlash,
					true,
					item.col + item.row * 3, 0, 0, item.row, GRIDITEM_STATE_NORMAL);
			}
			break;
		}
		if (IMAGE_TOMBSTONES) g.DrawImageCel(IMAGE_TOMBSTONES, x, y, cel);
		if (IMAGE_TOMBSTONE_MOUNDS) g.DrawImageCel(IMAGE_TOMBSTONE_MOUNDS, x, y, cel);
		break;
	}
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
		if (IMAGE_SCARY_POT)
		{
			const int potCel = std::clamp(static_cast<int>(item.aux) - static_cast<int>(GRIDITEM_STATE_SCARY_POT_QUESTION), 0, 2);
			PvzpDrawImageCelCenterScaledF(&g, IMAGE_PLANTSHADOW2, x - 10.0f, y + 57.0f, 0, 1.3f, 1.3f);
			g.DrawImageCel(IMAGE_SCARY_POT, x - 5, y - 15, potCel, 1);
		}
		break;
	case GRIDITEM_VASE_DROP:
		if (IMAGE_SCARY_POT)
		{
			const int ax = x - 5;
			const int ay = y - 15;
			const int potCel = item.aux == GRIDITEM_STATE_SCARY_POT_LEAF ? 1 : 0;
			if (item.hp != 0)
			{
				auto* carrier = SharedReanimCache().Get(REANIM_BUNGEE, true);
				const auto eval = ComputeReplicaVaseDropVisual(item.hp, item.authTick, renderTickF,
					carrier ? carrier->mFrameCount : 1);
				const int alt = static_cast<int>(std::lround(eval.altitude));
				if (IMAGE_BUNGEECORD)
				{
					const int cordH = IMAGE_BUNGEECORD->GetCelHeight();
					for (int cordY = ay - alt - 12; cordH > 0 && cordY >= -cordH; cordY -= cordH)
						g.DrawImageCel(IMAGE_BUNGEECORD, ax + 36, cordY, 0, 0);
				}
				struct ScopedBungeeArmsGuard
				{
					Reanimation* target = nullptr;
					~ScopedBungeeArmsGuard()
					{
						if (!target) return;
						target->AssignRenderGroupToPrefix("Zombie_bungi_rightarm_lower2", RENDER_GROUP_NORMAL);
						target->AssignRenderGroupToPrefix("Zombie_bungi_rightarm_hand2", RENDER_GROUP_NORMAL);
						target->AssignRenderGroupToPrefix("Zombie_bungi_leftarm_lower2", RENDER_GROUP_NORMAL);
						target->AssignRenderGroupToPrefix("Zombie_bungi_leftarm_hand2", RENDER_GROUP_NORMAL);
					}
				} armsGuard{carrier};
				if (carrier)
				{
					carrier->SetFramesForLayer(eval.descending ? "anim_drop" : "anim_raise");
					const auto layerEval = ComputeReplicaVaseDropVisual(item.hp, item.authTick, renderTickF, carrier->mFrameCount);
					carrier->mLoopType = layerEval.descending ? REANIM_LOOP : REANIM_PLAY_ONCE_AND_HOLD;
					carrier->mAnimTime = layerEval.animTime;
					carrier->SetPosition(static_cast<float>(x) - 19.0f, static_cast<float>(y) - 56.0f - layerEval.altitude);
					carrier->AssignRenderGroupToPrefix("Zombie_bungi_rightarm_lower2", GridItem::VaseCarrierArms);
					carrier->AssignRenderGroupToPrefix("Zombie_bungi_rightarm_hand2", GridItem::VaseCarrierArms);
					carrier->AssignRenderGroupToPrefix("Zombie_bungi_leftarm_lower2", GridItem::VaseCarrierArms);
					carrier->AssignRenderGroupToPrefix("Zombie_bungi_leftarm_hand2", GridItem::VaseCarrierArms);
					carrier->Draw(&g);
				}
				if (eval.descending)
					g.DrawImageCel(IMAGE_SCARY_POT, ax, ay - alt, potCel, 1);
				else
				{
					PvzpDrawImageCelCenterScaledF(&g, IMAGE_PLANTSHADOW2, ax - 5.0f, ay + 72.0f, 0, 1.3f, 1.3f);
					g.DrawImageCel(IMAGE_SCARY_POT, ax, ay, potCel, 1);
				}
				if (carrier)
					carrier->DrawRenderGroup(&g, GridItem::VaseCarrierArms);
			}
			else
			{
				PvzpDrawImageCelCenterScaledF(&g, IMAGE_PLANTSHADOW2, ax - 5.0f, ay + 72.0f, 0, 1.3f, 1.3f);
				g.DrawImageCel(IMAGE_SCARY_POT, ax, ay, potCel, 1);
			}
		}
		break;
	case GRIDITEM_GROUND_ARMOR:
	{
		const auto innerType = static_cast<HelmType>(item.aux & 0xFu);
		const int innerDmg = static_cast<int>((item.aux >> 4) & 0x3u);
		const auto outerType = static_cast<HelmType>((item.aux >> 6) & 0xFu);
		const int outerDmg = static_cast<int>((item.aux >> 10) & 0x3u);
		const auto shieldType = static_cast<ShieldType>((item.aux >> 12) & 0x3u);
		const int shieldDmg = static_cast<int>((item.aux >> 14) & 0x3u);
		const bool isSinking = (item.hp & 1u) != 0;
		const bool hitFlash = (item.hp & 2u) != 0;
		const int sinkTicks = isSinking && tick >= item.sinkStartTick ? static_cast<int>(tick - item.sinkStartTick) : 0;
		GridItem::DrawGroundArmorVisual(&g, static_cast<float>(x), static_cast<float>(y),
			innerType, innerDmg, outerType, outerDmg, shieldType, shieldDmg, isSinking, sinkTicks, hitFlash);
		if (isSinking && sinkTicks < 35)
		{
			if (auto* splash = SharedReanimCache().Get(REANIM_SPLASH))
			{
				splash->SetPosition(static_cast<float>(x) + 10.0f, static_cast<float>(y) + 29.0f);
				splash->OverrideScale(0.65f, 0.65f);
				splash->mAnimTime = std::clamp(static_cast<float>(sinkTicks) / 35.0f, 0.0f, 1.0f);
				splash->Draw(&g);
			}
		}
		break;
	}
	case GRIDITEM_PORTAL_CIRCLE:
	case GRIDITEM_PORTAL_SQUARE:
	{
		const bool square = item.kind == GRIDITEM_PORTAL_SQUARE;
		if (auto* anim = SharedReanimCache().Get(square ? REANIM_PORTAL_SQUARE : REANIM_PORTAL_CIRCLE))
		{
			const char* layer = item.aux == GRIDITEM_STATE_PORTAL_CLOSED ? "anim_dissapear" : "anim_pulse";
			if (anim->TrackExists(layer))
				anim->SetFramesForLayer(layer);
			anim->SetPosition(item.col * 80.0f - (square ? 10.0f : 6.0f), y - (square ? 40.0f : 65.0f));
			anim->mAnimTime = (tick % 100) / 100.0f;
			anim->DrawRenderGroup(&g, RENDER_GROUP_NORMAL);
		}
		break;
	}
	default:
		break;
	}
}

bool DrawPlantPass(Sexy::Graphics& g, const ReplicaPlant& plant, PlantDrawPass pass, float x, float y,
	bool hasPot, bool isPoolSquare, bool roof, bool has6Rows, uint32_t boardTick,
	bool isCompressedCob, bool isBigTime, float closestZombieDistPx, int burnAshTicks = 0,
	const ReanimProjection* projection = nullptr)
{
	const auto seed = static_cast<SeedType>(plant.seedType);
	const auto effectiveSeed = (seed == SEED_IMITATER && plant.imitaterType < NUM_SEEDS_IN_CHOOSER)
		? static_cast<SeedType>(plant.imitaterType) : seed;
	const bool squished = (plant.visualFlags & PlantVisualSquished) != 0;
	float offsetY = PlantDrawHeightOffset(effectiveSeed, plant.col, plant.row,
		hasPot, isPoolSquare, roof, has6Rows, boardTick, squished);
	if (squished)
	{
		if (pass != PlantDrawPass::Main && pass != PlantDrawPass::Carrier)
			return true;
		float sx = x;
		float sy = offsetY;
		if (effectiveSeed == SEED_FLOWERPOT) sy -= 15.0f;
		if (effectiveSeed == SEED_INSTANT_COFFEE) sy -= 20.0f;
		const bool compCob = effectiveSeed == SEED_COBCANNON && isCompressedCob;
		if (compCob) sx += CobCannonTuning::CompressedOffsetX;
		Sexy::Graphics sq(g);
		sq.SetScale(compCob ? CobCannonTuning::CompressedScaleX : 1.0f, 0.25f, 0.0f, 0.0f);
		Plant::DrawSeedType(&sq, seed,
			plant.imitaterType < NUM_SEEDS_IN_CHOOSER ? static_cast<SeedType>(plant.imitaterType) : SEED_NONE,
			VARIATION_NORMAL, sx, y + 60.0f + sy);
		return true;
	}
	if (Plant::IsFlying(effectiveSeed))
	{
		const float waveTime = static_cast<float>(std::fmod((plant.row * 97.0 + plant.col * 61.0 + static_cast<double>(boardTick)) * 0.03, 2.0 * PI));
		offsetY += std::sin(waveTime) * 2.0f;
	}

	const bool isAsh = burnAshTicks > 0 || (plant.starAndFlags & 0x10u) != 0;
	const auto type = GetPlantDefinition(seed).mReanimationType;
	auto* body = SharedReanimCache().Get(type);
	const bool hasAnim = plant.animations[0].clip.count != 0 && body && plant.animations[0].Apply(*body);
	if (projection && (!hasAnim || isAsh)) return false;
	if (!hasAnim)
	{
		if (pass == PlantDrawPass::PumpkinBack)
			return true; // Cached DrawSeedType fallback draws complete pumpkin once in PumpkinFront.
		if (isAsh && body)
		{
			// Freeze on idle frame so native AshPose squash/tint still renders cleanly on removed burn-ash plants.
			if (body->TrackExists("anim_idle"))
				body->SetFramesForLayer("anim_idle");
			else
				body->mFrameCount = 1;
			body->mAnimTime = 0.0f;
		}
		else
		{
			Plant::DrawSeedType(&g, seed,
				plant.imitaterType < NUM_SEEDS_IN_CHOOSER ? static_cast<SeedType>(plant.imitaterType) : SEED_NONE,
				VARIATION_NORMAL, x, y + offsetY);
			return true;
		}
	}

	const bool isMiniCherry = (plant.visualFlags & PlantVisualMiniCherry) != 0 ||
		(effectiveSeed == SEED_CHERRYBOMB &&
			body->TrackExists("CherryBomb_right") && !body->IsTrackShowing("CherryBomb_right"));
	const float graveSinkPx = (effectiveSeed == SEED_GRAVEBUSTER && plant.actionTag == STATE_GRAVEBUSTER_EATING)
		? std::clamp(plant.animations[0].phase * 30.0f, 0.0f, 30.0f) : 0.0f;
	const Plant::VisualTransform vt = Plant::ComputeVisualTransform(
		effectiveSeed, static_cast<PlantState>(plant.actionTag),
		isCompressedCob, isMiniCherry, isBigTime, graveSinkPx, plant.wakeBounceTicks);

	body->mFrameBasePose = (effectiveSeed == SEED_SUNSHROOM) ? 6 : -1;
	body->mOverlayMatrix.LoadIdentity();
	body->OverrideScale(vt.scaleX, vt.scaleY);
	body->SetPosition(x + vt.offsetX, y + offsetY + vt.offsetY);

	FilterEffect plantFilter = FILTER_EFFECT_NONE;
	if (plant.imitaterType == SEED_IMITATER)
	{
		plantFilter = (seed == SEED_HYPNOSHROOM || seed == SEED_SQUASH || seed == SEED_POTATOMINE ||
			seed == SEED_GARLIC || seed == SEED_LILYPAD)
			? FILTER_EFFECT_LESS_WASHED_OUT : FILTER_EFFECT_WASHED_OUT;
	}
	body->mFilterEffect = plantFilter;

	body->mEnableExtraAdditiveDraw = false;
	if (isAsh)
	{
		const int ticks = burnAshTicks > 0 ? burnAshTicks : 20;
		const float t = std::min(1.0f, static_cast<float>(ticks) / 20.0f);
		const float opacity = t * t * (3.0f - 2.0f * t);
		const float scaleYMul = 0.58f + 0.42f * opacity;
		const int alpha = static_cast<int>(std::lround(255.0f * opacity));
		const int heat = std::clamp(ticks - 31, 0, 4);
		body->mColorOverride = Sexy::Color(11 + 61 * heat, 8 + 48 * heat, 6 + 32 * heat, alpha);
		body->mExtraAdditiveColor = Sexy::Color(255, 139, 54, 50 * heat);
		body->mEnableExtraAdditiveDraw = heat > 0;
		const float foot = y + offsetY + 75.0f;
		body->mOverlayMatrix.m11 *= scaleYMul;
		body->mOverlayMatrix.m12 = foot + (body->mOverlayMatrix.m12 - foot) * scaleYMul;
	}
	else if (seed == SEED_EXPLODE_O_NUT)
		body->mColorOverride = Sexy::Color(255, 64, 64);
	else if ((plant.starAndFlags & 0x80u) != 0)
		body->mColorOverride = Sexy::Color(255, 216, 91);
	else if (seed == SEED_COBCANNON && plant.actionTag == STATE_COBCANNON_READY && body->TrackExists("CobCannon_cob"))
	{
		const int cobTrack = body->FindTrackIndex("CobCannon_cob");
		if (cobTrack >= 0 && body->mTrackInstances)
			body->mTrackInstances[cobTrack].mTrackColor = GetFlashingColor(static_cast<int>(boardTick), 75);
	}
	if (!isAsh)
	{
		if ((plant.visualFlags & PlantVisualCaffeine) != 0 && body->mColorOverride == Sexy::Color::White)
			body->mColorOverride = Sexy::Color(255, 248, 205);
		if ((plant.visualFlags & PlantVisualBurning) != 0)
			body->mColorOverride = Sexy::Color(255, 120 + static_cast<int>(boardTick % 40u), 65);
		else if ((plant.visualFlags & PlantVisualReflectedParalyze) != 0)
			body->mColorOverride = GetFlashingColor(static_cast<int>(boardTick), 20);
		else if ((plant.visualFlags & PlantVisualReflectedSlow) != 0)
			body->mColorOverride = Sexy::Color(152, 201, 255);
		else if ((plant.visualFlags & PlantVisualReflectedBurn) != 0)
			body->mColorOverride = Sexy::Color(255, 170, 112);

		if ((plant.visualFlags & PlantVisualEatenFlash) != 0 || plant.eatenFlashTicks > 0.0f)
		{
			const float flashT = (plant.visualFlags & PlantVisualEatenFlash) != 0
				? std::max(plant.eatenFlashTicks, 18.0f) : plant.eatenFlashTicks;
			const int maxGray = plant.imitaterType == SEED_IMITATER ? 128 : 255;
			const int gval = std::clamp(static_cast<int>(flashT * 3.0f), 0, maxGray);
			body->mExtraAdditiveColor = Sexy::Color(gval, gval, gval);
			body->mEnableExtraAdditiveDraw = true;
		}
		else if (effectiveSeed == SEED_SNAPDRAGON && plant.actionTag == 162)
		{
			const int alpha = PvzpAnimateCurve(60, 0, static_cast<int>(boardTick % 60u), 28, 96, PvzpCurves::CURVE_BOUNCE);
			body->mExtraAdditiveColor = Sexy::Color(255, 140, 40, alpha);
			body->mEnableExtraAdditiveDraw = true;
		}
	}

	const bool doomHeadShake = !isAsh && effectiveSeed == SEED_DOOMSHROOM && plant.actionTag == STATE_DOINGSPECIAL;
	struct ScopedDoomShakeReset
	{
		Reanimation* anim = nullptr;
		bool active = false;
		~ScopedDoomShakeReset()
		{
			if (active && anim)
			{
				if (anim->TrackExists("DoomShroom_head1")) anim->SetShakeOverride("DoomShroom_head1", 0.0f);
				if (anim->TrackExists("DoomShroom_head2")) anim->SetShakeOverride("DoomShroom_head2", 0.0f);
				if (anim->TrackExists("DoomShroom_head3")) anim->SetShakeOverride("DoomShroom_head3", 0.0f);
			}
		}
	} doomReset{body, doomHeadShake};
	if (doomHeadShake)
	{
		if (body->TrackExists("DoomShroom_head1")) body->SetShakeOverride("DoomShroom_head1", 1.0f);
		if (body->TrackExists("DoomShroom_head2")) body->SetShakeOverride("DoomShroom_head2", 2.0f);
		if (body->TrackExists("DoomShroom_head3")) body->SetShakeOverride("DoomShroom_head3", 2.0f);
	}

	if (seed == SEED_PUMPKINSHELL)
	{
		// Exact native Plant::PlantInitialize & Plant::AnimatePumpkin rules:
		// Pumpkin_back lives in RenderGroup 1, Pumpkin_front lives in RenderGroup 0 with 3 damage states.
		if (body->TrackExists("Pumpkin_back"))
			body->AssignRenderGroupToTrack("Pumpkin_back", 1);
		if (pass == PlantDrawPass::PumpkinFront && body->TrackExists("Pumpkin_front") && plant.maxHp > 0)
		{
			if (!body->GetImageOverride("Pumpkin_front"))
			{
				if (plant.hp < plant.maxHp / 3)
					body->SetImageOverride("Pumpkin_front", IMAGE_REANIM_PUMPKIN_DAMAGE3);
				else if (plant.hp < (plant.maxHp * 2) / 3)
					body->SetImageOverride("Pumpkin_front", IMAGE_REANIM_PUMPKIN_DAMAGE1);
			}
		}
		body->DrawRenderGroup(&g, pass == PlantDrawPass::PumpkinBack ? 1 : RENDER_GROUP_NORMAL);
		return true;
	}

	if (projection) body->DrawProjectedGroup(&g, *projection);
	else body->DrawRenderGroup(&g, RENDER_GROUP_NORMAL);
	static constexpr const char* threepeaterTracks[] = {"anim_head1", "anim_head2", "anim_head3"};
	for (size_t i = 1; i < plant.animations.size(); ++i)
	{
		if (!plant.animations[i].clip.count) continue;
		auto* head = SharedReanimCache().Get(type, true);
		if (!head || !plant.animations[i].Apply(*head)) continue;
		head->mFilterEffect = plantFilter;
		head->mColorOverride = body->mColorOverride;
		head->mExtraAdditiveColor = body->mExtraAdditiveColor;
		head->mEnableExtraAdditiveDraw = body->mEnableExtraAdditiveDraw;
		const char* track = seed == SEED_THREEPEATER ? threepeaterTracks[i - 1] :
			(seed != SEED_SPLITPEA && body->TrackExists("anim_stem") ? "anim_stem" : "anim_idle");
		if (body->TrackExists(track) && body->mFrameStart + 1 < body->mDefinition->mTracks.tracks[0].mTransforms.count)
			body->GetAttachmentOverlayMatrix(body->FindTrackIndex(track), head->mOverlayMatrix);
		else
		{
			head->mOverlayMatrix.LoadIdentity();
			head->OverrideScale(vt.scaleX, vt.scaleY);
			head->SetPosition(x + vt.offsetX, y + offsetY + vt.offsetY);
		}
		if (projection) head->DrawProjectedGroup(&g, *projection);
		else head->DrawRenderGroup(&g, RENDER_GROUP_NORMAL);
	}

	if (projection) return true;
	if (!isAsh && pass == PlantDrawPass::Main)
	{
		// Snapdragon 3-star ready native snout ember glow (zero geometry, synced via actionTag 162)
		if (effectiveSeed == SEED_SNAPDRAGON && plant.actionTag == 162)
		{
			static const std::string kGlowPath = "ext_plants/snapdragon/IMAGE_PLANT_SNAPDRAGON_SNAPDRAGON_89X88.png";
			if (ImageLib::HasExtension(kGlowPath))
			{
				if (MemoryImage* glow = ImageLib::ExtensionImage(kGlowPath))
				{
					const int alpha = PvzpAnimateCurve(48, 0, static_cast<int>(boardTick % 48u), 70, 175, PvzpCurves::CURVE_BOUNCE);
					g.SetDrawMode(Sexy::Graphics::DRAWMODE_ADDITIVE);
					g.SetColorizeImages(true);
					g.SetColor(Sexy::Color(255, 165, 55, alpha));
					PvzpDrawImageScaledF(&g, glow, x + 26.0f, y + offsetY + 6.0f, 0.72f, 0.72f);
					g.SetDrawMode(Sexy::Graphics::DRAWMODE_NORMAL);
					g.SetColorizeImages(false);
				}
			}
		}
		// Potato Mine armed pulsing red glow light (locally derived, distance-modulated to closest same-row zombie)
		if (effectiveSeed == SEED_POTATOMINE && plant.actionTag == STATE_POTATO_ARMED && body->TrackExists("anim_light"))
		{
			if (auto* glow = SharedReanimCache().Get(REANIM_POTATOMINE, true); glow && glow->TrackExists("anim_glow"))
			{
				glow->SetFramesForLayer("anim_glow");
				glow->mFrameCount = PvzpAnimateCurve(200, 50, static_cast<int>(closestZombieDistPx), 10, 3, PvzpCurves::CURVE_LINEAR);
				glow->ShowOnlyTrack("anim_glow");
				glow->SetTruncateDisappearingFrames("anim_glow", false);
				glow->mAnimTime = std::fmod(static_cast<float>(boardTick) * 0.01f * 11.0f / std::max(1, static_cast<int>(glow->mFrameCount)), 1.0f);
				body->GetAttachmentOverlayMatrix(body->FindTrackIndex("anim_light"), glow->mOverlayMatrix);
				glow->DrawRenderGroup(&g, RENDER_GROUP_NORMAL);
			}
		}
		// Sleeping nocturnal plant Zzz reanimation (locally derived from starAndFlags & 0x40)
		if ((plant.starAndFlags & 0x40u) != 0)
		{
			if (auto* sleepAnim = SharedReanimCache().Get(REANIM_SLEEPING))
			{
				float sx = x + 50.0f;
				float sy = y + offsetY + 40.0f;
				if (effectiveSeed == SEED_FUMESHROOM) sx += 12.0f;
				else if (effectiveSeed == SEED_SCAREDYSHROOM) sy -= 20.0f;
				else if (effectiveSeed == SEED_GLOOMSHROOM) sy -= 12.0f;
				sleepAnim->SetPosition(sx, sy);
				sleepAnim->mAnimTime = std::fmod(static_cast<float>(boardTick) * 0.07f + static_cast<float>(plant.id) * 0.17f, 1.0f);
				sleepAnim->Draw(&g);
			}
		}
	}
	return true;
}

void DrawReplicaProjectile(Sexy::Graphics& lawn, const ReplicaProjectile& pr, uint32_t boardTick, float op,
	bool reducedEffects)
{
	const float py = pr.yVis + pr.zVis;
	const auto pt = static_cast<ProjectileType>(pr.kind);
	const bool isFire = (pr.visualFlags & ProjFire) != 0 || pt == PROJECTILE_FIREBALL;
	const bool isBlueFire = (pr.visualFlags & ProjBlueFire) != 0;
	const bool isBig = (pr.visualFlags & ProjBig) != 0;
	const bool isIceLance = (pr.visualFlags & ProjIceLance) != 0;
	const float velX = std::abs(pr.curVx) > 0.01f ? pr.curVx : pr.vx;
	const float velY = (std::abs(pr.curVy) > 0.01f ? pr.curVy : pr.vy) + (std::abs(pr.curVz) > 0.01f ? pr.curVz : pr.vz);

	if (!isIceLance)
	{
		if (pt == PROJECTILE_FIREBALL)
		{
			WeatherVfx::DrawProjectileTrail(&lawn,
				isBlueFire ? WeatherVfx::ProjectileTrailKind::BlueFire : WeatherVfx::ProjectileTrailKind::Fire,
				pr.xVis + 18.0f, py + 14.0f, velX, velY,
				isBig ? 56.0f : 44.0f, isBig ? 16.0f : 12.5f, op, reducedEffects);
		}
		else if (pt == PROJECTILE_SNOWPEA)
		{
			WeatherVfx::DrawProjectileTrail(&lawn,
				WeatherVfx::ProjectileTrailKind::Frost,
				pr.xVis + 12.0f, py + 12.0f, velX, velY,
				isBig ? 46.0f : 36.0f, isBig ? 13.0f : 10.0f, op, reducedEffects);
		}
		else if (pt == PROJECTILE_WINTERMELON)
		{
			WeatherVfx::DrawProjectileTrail(&lawn,
				WeatherVfx::ProjectileTrailKind::Frost,
				pr.xVis + 20.0f, py + 20.0f, velX, velY,
				isBig ? 62.0f : 48.0f, isBig ? 19.0f : 14.5f, op, reducedEffects);
		}
	}

	if (pt == PROJECTILE_FIREBALL || pt == PROJECTILE_BLOOMERANG ||
		pt == PROJECTILE_EXPLORER_TORCH || pt == PROJECTILE_TOMB_RAISER_BONE)
	{
		const ReanimationType rt = pt == PROJECTILE_FIREBALL ? REANIM_FIRE_PEA :
			pt == PROJECTILE_BLOOMERANG ? REANIM_BLOOMERANG_PROJ :
			pt == PROJECTILE_EXPLORER_TORCH ? REANIM_EXPLORER_TORCH_PROJ :
			REANIM_TOMB_RAISER_BONE_PROJ;
		if (auto* anim = SharedReanimCache().Get(rt))
		{
			anim->mOverlayMatrix.LoadIdentity();
			if (pt == PROJECTILE_BLOOMERANG)
			{
				const float dirX = (pr.curVx < 0.0f || ((pr.visualFlags & ProjReturning) != 0 && pr.vx < 0.0f)) ? -0.65f : 0.65f;
				anim->OverrideScale(dirX, 0.65f);
				anim->SetPosition(pr.xVis + 20.0f, py + 20.0f);
			}
			else if (pt == PROJECTILE_EXPLORER_TORCH || pt == PROJECTILE_TOMB_RAISER_BONE)
			{
				PvzpScaleRotateTransformMatrix(anim->mOverlayMatrix, pr.xVis + 20.0f, py + 20.0f, pr.rotation, 1.0f, 1.0f);
			}
			else
			{
				const float scale = isBig ? 1.4f : 1.0f;
				const bool backwards = pr.vx < 0.0f;
				anim->OverrideScale(backwards ? -scale : scale, scale);
				anim->SetPosition(pr.xVis + (backwards ? 55.0f : (isBig ? -35.0f : -25.0f)) + 37.0f,
					py + (isBig ? -35.0f : -25.0f) + 37.0f);
			}
			anim->mAnimTime = std::fmod(static_cast<float>(boardTick - pr.spawnTick) * 0.04f, 1.0f);
			anim->mColorOverride = (pt == PROJECTILE_FIREBALL && isBlueFire) ? Sexy::Color(92, 188, 255) : Sexy::Color::White;
			anim->DrawRenderGroup(&lawn, RENDER_GROUP_NORMAL);
			return;
		}
	}

	if ((pr.visualFlags & ProjIceLance) != 0)
	{
		Sexy::Graphics lg(lawn);
		lg.TranslateF(pr.xVis, py);
		Projectile::DrawIceLance(&lg);
		return;
	}

	if ((pr.visualFlags & ProjSporeWave) != 0 && IMAGE_PUFFSHROOM_PUFF1)
	{
		const float age = static_cast<float>(boardTick >= pr.spawnTick ? (boardTick - pr.spawnTick) : 0u);
		const float radius = 96.0f * std::min(1.0f, age / 24.0f);
		for (int i = 0; i < 16; ++i)
		{
			const float ang = static_cast<float>(i) * (2.0f * static_cast<float>(PI) / 16.0f);
			PvzpDrawImageCelCenterScaledF(&lawn, IMAGE_PUFFSHROOM_PUFF1,
				pr.xVis + std::cos(ang) * radius, py + std::sin(ang) * radius, 0, 0.48f, 0.48f);
		}
		return;
	}

	float scale = 1.0f;
	if (auto* img = ProjectileSprite(pr.kind, pr.visualFlags, scale))
	{
		Sexy::Color tint = Sexy::Color::White;
		if (isFire)
			tint = isBlueFire ? Sexy::Color(92, 188, 255) : Sexy::Color(255, 152, 52);
		else if (pt == PROJECTILE_STAR && ((pr.visualFlags & ProjVariant) || (pr.visualFlags & ProjGoldStar)))
			tint = Sexy::Color(255, 229, 112);
		if (pt == PROJECTILE_PUFF && !(pr.visualFlags & ProjTidal))
		{
			const float age = static_cast<float>(boardTick >= pr.spawnTick ? (boardTick - pr.spawnTick) : 0u);
			scale *= std::min(1.0f, 0.3f + 0.7f * (age / 30.0f));
		}
		if ((pr.visualFlags & ProjFamilyMeteor) != 0)
			scale *= 0.55f;
		if (isBig)
			scale *= (isFire ? 1.4f : 1.45f);
		const bool mirrorX = (static_cast<ProjectileMotion>(pr.motionType) == MOTION_BEE_BACKWARDS) ||
			((pr.visualFlags & ProjReflected) != 0 && pr.vx < 0.0f);
		const float scaleX = mirrorX ? -scale : scale;
		const bool needMatrix = std::abs(pr.rotation) > 0.001f || mirrorX || std::abs(scale - 1.0f) > 0.001f;
		if (needMatrix)
		{
			const int cw = img->GetCelWidth();
			const int ch = img->GetCelHeight();
			const Sexy::Rect srcRect(0, 0, cw, ch);
			Sexy::SexyTransform2D transform;
			PvzpScaleRotateTransformMatrix(transform, pr.xVis + cw * 0.5f, py + ch * 0.5f, pr.rotation, scaleX, scale);
			PvzpBltMatrix(&lawn, img, transform, lawn.mClipRect, tint, lawn.mDrawMode, srcRect);
		}
		else
		{
			Sexy::Graphics pg(lawn);
			if (tint != Sexy::Color::White)
			{
				pg.SetColorizeImages(true);
				pg.SetColor(tint);
			}
			pg.DrawImageF(img, pr.xVis, py);
		}
	}
}

void DrawReplicaLightningArcs(Sexy::Graphics& lawn, const std::vector<TransientEffect>& effects, uint32_t boardTick)
{
	std::vector<Board::LightningArcVfx> arcs;
	for (const auto& ef : effects)
	{
		if (ef.kind != 1)
			continue;
		const float progress = std::clamp(ef.ageSec / std::max(0.01f, ef.durationSec), 0.0f, 1.0f);
		int maxTicks = 20;
		Sexy::Color col(48, 245, 165);
		if (ef.targets.size() >= 3)
		{
			const int r = static_cast<int>((ef.targets[1] >> 8) & 0xFFu);
			const int g = static_cast<int>(ef.targets[1] & 0xFFu);
			const int b = static_cast<int>((ef.targets[2] >> 8) & 0xFFu);
			maxTicks = std::max(1, static_cast<int>(ef.targets[2] & 0xFFu));
			col = Sexy::Color(r, g, b);
		}
		else if (ef.y < 0.0f)
		{
			col = Sexy::Color(130, 250, 255);
			maxTicks = 24;
		}
		else if (ef.sourceId == 0)
		{
			col = Sexy::Color(150, 224, 255);
		}
		const int remTicks = std::clamp(static_cast<int>(std::lround((1.0f - progress) * maxTicks)), 1, maxTicks);
		arcs.push_back(Board::LightningArcVfx{ef.x, ef.y, ef.x2, ef.y2, col, remTicks, maxTicks, static_cast<int>(ef.sourceId)});

	}
	if (!arcs.empty())
		Board::DrawLightningArcs(&lawn, arcs, boardTick);
}

float SpritePhase(const CustomSpriteEntry& sprite, const Reanimation& anim)
{
	return ComputeSpritePhase(sprite, static_cast<float>(sprite.frame_idx), anim.mFrameStart, anim.mFrameCount);
}

void DrawSprite(Sexy::Graphics& g, const CustomSpriteEntry& sprite, float x, float y, float interpFrame)
{
	if (sprite.asset_hash >= SpriteAssetMagnetBase && sprite.asset_hash < SpriteAssetMagnetBase + 64u)
	{
		Sexy::Graphics draw(g);
		Sexy::GLInterface::ScopedOpacity opacity(sprite.alpha / 255.0f);
		Plant::DrawMagnetItem(&draw, static_cast<MagnetItemType>(sprite.asset_hash - SpriteAssetMagnetBase), x, y);
		return;
	}
	if (sprite.asset_hash == SpriteAssetCobTarget)
	{
		if (IMAGE_COBCANNON_TARGET)
		{
			Sexy::Graphics draw(g);
			Sexy::GLInterface::ScopedOpacity opacity(sprite.alpha / 255.0f);
			draw.DrawImageCel(IMAGE_COBCANNON_TARGET, static_cast<int>(std::lround(x)), static_cast<int>(std::lround(y)), 0);
		}
		return;
	}
	if (sprite.asset_hash == REANIM_SOLARSAGE_ENLIGHTENED && !ExtensionPlants::Available(SEED_SOLAR_SAGE)) return;
	auto* anim = ReplicaDrawSet::IsPlaceholder(sprite) ? nullptr :
		SharedReanimCache().Get(static_cast<ReanimationType>(sprite.asset_hash));
	if (!anim) return;
	Sexy::Graphics draw(g);
	Sexy::GLInterface::ScopedOpacity opacity(sprite.alpha / 255.0f);
	draw.SetScale(std::clamp(Q8ToFloat(sprite.scale_x_q8), -4.0f, 4.0f),
		std::clamp(Q8ToFloat(sprite.scale_y_q8), -4.0f, 4.0f), x, y);
	anim->SetPosition(x, y);
	if (sprite.asset_hash == REANIM_SOLARSAGE_ENLIGHTENED || sprite.asset_hash == REANIM_SNAPDRAGON_FIRE || sprite.asset_hash == REANIM_SNAPDRAGON_BURST)
		anim->mLoopType = ReanimLoopType::REANIM_PLAY_ONCE_FULL_LAST_FRAME_AND_HOLD;
	anim->mAnimTime = sprite.asset_hash == REANIM_SOLARSAGE_ENLIGHTENED && (sprite.flags & SpriteAbsoluteFrame)
		? std::clamp((interpFrame - static_cast<float>(anim->mFrameStart)) / std::max(1, anim->mFrameCount), 0.0f, 1.0f)
		: ComputeSpritePhase(sprite, interpFrame, anim->mFrameStart, anim->mFrameCount);
	anim->mColorOverride = Sexy::Color::White;
	const bool hideImp = sprite.asset_hash == REANIM_ZOMBIE_CHARRED_GARGANTUAR && (sprite.flags & SpriteHideImp) != 0;
	struct ScopedImpHideGuard
	{
		Reanimation* target = nullptr;
		bool active = false;
		~ScopedImpHideGuard()
		{
			if (active && target)
			{
				if (target->TrackExists("impblink")) target->SetImageOverride("impblink", nullptr);
				if (target->TrackExists("imphead")) target->SetImageOverride("imphead", nullptr);
			}
		}
	} impHideGuard{anim, hideImp};
	if (hideImp)
	{
		if (anim->TrackExists("impblink")) anim->SetImageOverride("impblink", IMAGE_BLANK);
		if (anim->TrackExists("imphead")) anim->SetImageOverride("imphead", IMAGE_BLANK);
	}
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
		draw.SetDrawMode(Sexy::Graphics::DRAWMODE_NORMAL);
		anim->DrawRenderGroup(&draw, Zombie::BossFireballTopGroup);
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
	if (mShakeCounter > 0)
	{
		const int sign = (mShakeCounter & 1) ? 1 : -1;
		lawn.mTransX += static_cast<float>(mShakeAmountX * sign);
		lawn.mTransY += static_cast<float>(mShakeAmountY * sign);
	}

	const BackgroundType scene = SceneBackground();
	const bool pool = scene == BACKGROUND_3_POOL || scene == BACKGROUND_4_FOG;
	const bool roof = scene == BACKGROUND_5_ROOF || scene == BACKGROUND_6_BOSS;
	const bool night = scene == BACKGROUND_2_NIGHT || scene == BACKGROUND_4_FOG;
	const uint8_t weatherKind = mEnvHud.terrain ? mEnvHud.terrain->weather_kind : 0;
	const bool fullPool = mEnvHud.terrain
		? ((weatherKind & WeatherFullPool) != 0)
		: (app.IsRelayRoomMatch() && app.mRelay->GetRoom().hasStage &&
			app.mRelay->GetRoom().stage.activeMutatorId == "full_pool");
	SetFullPool(fullPool);
	const bool lightning = (weatherKind & WeatherLightning) != 0;
	const bool fog = (weatherKind & WeatherFog) != 0;
	const bool snow = (weatherKind & WeatherSnow) != 0;
	const bool snowDetails = (weatherKind & WeatherSnowDetails) != 0;
	const bool frozenPool = snowDetails && mEnvHud.terrain->snow_frozen_pool != 0;
	const auto climate = snowDetails ? Weather::Decode((mEnvHud.terrain->snow_slide_columns >> 9) & 0x7u)
		: fog ? Weather::Kind::Fog : Weather::Kind::Clear;
	const bool waterway = (weatherKind & WeatherWaterway) != 0;
	const bool hasWaterwayTracks = waterway && (mEnvHud.terrain->waterway_flags & 1u) != 0;

	// Layer 1: Background, Pool, FrozenPool / SnowGround, Waterway Tracks, Ice Lanes
	const MapTheme remoteTheme = EffectiveRemoteMapTheme();
	bool customBackdropDrawn = false;
	if (remoteTheme != MapTheme::Classic && MapThemeManager::DrawBackdrop(&lawn, scene, remoteTheme))
		customBackdropDrawn = true;
	else if (auto* bg = RelaySpectatorView::LoadSceneBackground(scene))
		lawn.DrawImage(bg, -BOARD_OFFSET, 0);
	const uint8_t effectiveRemoteTheme = customBackdropDrawn ? MapThemeManager::ToUint8(remoteTheme) : 0;
	const bool bushEnabled = panoramic && app.mClientSettings.mEnableWidescreenBush &&
		IsBushEnabledScene(scene, mFullPool, effectiveRemoteTheme);
	const bool bushlessWide = panoramic && !bushEnabled;
	if ((pool || fullPool || waterway) && app.mPoolEffect)
	{
		if (!IMAGE_POOL || !IMAGE_POOL_BASE || !IMAGE_POOL_SHADING)
			RelaySpectatorView::LoadSceneBackground(BACKGROUND_3_POOL);
		if (night && (!IMAGE_POOL_BASE_NIGHT || !IMAGE_POOL_SHADING_NIGHT))
			RelaySpectatorView::LoadSceneBackground(BACKGROUND_4_FOG);
	}
	const bool reduceEffects = app.mClientSettings.mReduceHighWaveEffects;
	if (pool || fullPool)
	{
		if (frozenPool)
			WeatherVfx::DrawFrozenPool(lawn, night, fullPool);
		else if (app.mPoolEffect)
			app.mPoolEffect->PoolEffectDraw(&lawn, night, mPoolCounter, fullPool);
	}

	const double renderTickF = SmoothRenderTickF();
	const uint32_t smoothTick = static_cast<uint32_t>(std::floor(renderTickF));
	const float subTick = static_cast<float>(std::clamp(renderTickF - std::floor(renderTickF), 0.0, 1.0));

	LawnEnvironment::Snow snowfall{};
	if (snowDetails)
	{
		snowfall.frozenPool = frozenPool;
		const bool unifiedWeatherPrecip = Weather::Precipitation(climate);
		snowfall.phase = unifiedWeatherPrecip
			? static_cast<int>(smoothTick % 36000u)
			: static_cast<int>((static_cast<int64_t>(mEnvHud.terrain->snow_phase) +
				static_cast<int64_t>(smoothTick) - static_cast<int64_t>(mLastBoardTick) + 36000) % 36000);
		snowfall.fade = mEnvHud.terrain->snow_fade;
		snowfall.slideTicks = mEnvHud.terrain->snow_slide_ticks;
		snowfall.columns = mEnvHud.terrain->snow_slide_columns & 0x1ff;
	}
	else
	{
		snowfall.phase = static_cast<int>(smoothTick % 36000u);
		snowfall.fade = 30;
	}
	snowfall.reducedEffects = reduceEffects;
	if (snow && !Weather::Snow(climate))
	{
		for (const auto& [_, p] : mPlants)
		{
			const auto eff = (p.seedType == SEED_IMITATER && p.imitaterType < NUM_SEEDS_IN_CHOOSER)
				? static_cast<SeedType>(p.imitaterType) : static_cast<SeedType>(p.seedType);
			if (eff == SEED_TORCHWOOD && ValidReplicaPlant(p.seedType, p.imitaterType, p.col, p.row))
				snowfall.warmCells.push_back(Sexy::Point(p.col, p.row));
		}
		const bool legacyFullLightmap = app.mClientSettings.IsLightingEnabled() &&
			app.mClientSettings.mLightingMode == ClientSettings::LightingMode::Full &&
			!reduceEffects && !fog && !lightning;
		LawnEnvironment::DrawSnowGround(&lawn, night || scene == BACKGROUND_6_BOSS, pool, snowfall,
			fullPool, legacyFullLightmap, true);
	}
	if (waterway && app.mPoolEffect)
		app.mPoolEffect->DrawWaterway(&lawn, night, mPoolCounter, mEnvHud.terrain->waterway_pool_mask);
	const auto isPoolSquare = [&](int col, int row) -> bool {
		if (fullPool)
			return !frozenPool;
		if (waterway && row >= 0 && row < WaterwayTracks::RowCount && col >= 0 && col < MAX_GRID_SIZE_X)
			return (mEnvHud.terrain->waterway_pool_mask[static_cast<size_t>(row)] & (1u << col)) != 0;
		return pool && !frozenPool && (row == 2 || row == 3);
	};
	// Precompute flower-pot presence per tile for native PlantDrawHeightOffset alignment.
	std::array<std::array<bool, MAX_GRID_SIZE_X>, MAX_GRID_SIZE_Y> hasPotGrid{};
	for (const auto& [_, p] : mPlants)
	{
		if (!ValidReplicaPlant(p.seedType, p.imitaterType, p.col, p.row))
			continue;
		if (p.seedType == SEED_FLOWERPOT || (p.seedType == SEED_IMITATER && p.imitaterType == SEED_FLOWERPOT))
			hasPotGrid[p.row][p.col] = true;
	}
	Weather::SurfaceGrid grid{pool, fullPool, roof, frozenPool};
	if (Weather::Wet(climate) && !app.mClientSettings.mReduceHighWaveEffects)
	{
		for (int row = 0; row < 6; ++row)
			for (int col = 0; col < 9; ++col)
			{
				if (isPoolSquare(col, row)) grid.water[row] |= 1u << col;
				if (hasPotGrid[row][col]) grid.pots[row] |= 1u << col;
			}
	}
	if (hasWaterwayTracks)
	{
		WaterwayTracks::Visuals visuals{};
		for (size_t i = 0; i < WaterwayTracks::WireTrackCount; ++i)
		{
			visuals[i].position = mEnvHud.terrain->waterway_track_pos[i];
			visuals[i].owner = mEnvHud.terrain->waterway_track_owner[i];
		}
		Board::DrawWaterwayTrackLayout(&lawn, visuals);
	}
	if (mEnvHud.terrain && !mEnvHud.terrain->ice_lanes.empty())
		DrawReplicaIceLanes(lawn, *mEnvHud.terrain, pool, roof, waterway);

	// 2D Lightmap setup (local 0-byte derivation from replica state)
	auto& remoteLighting = BattleLightingFrame::RemoteInstance();
	remoteLighting.Reset();
	std::vector<LawnEnvironment::LightSource> lights;
	if (lightning)
		lights = BuildLightningLightSources(pool, roof);
	const int darkAlpha = lightning ? mEnvHud.terrain->dark_alpha : 0;
	const bool fullyDark = darkAlpha == LawnEnvironment::LightningDarkAlpha;
	const bool isFinished = app.IsRelayRoomMatch() && app.mRelay->GetRoom().finish != RelayClient::FinishKind::None;
	const bool lightingActive = app.mClientSettings.IsLightingEnabled() && !fullyDark && !isFinished;
	const bool fullRequested = app.mClientSettings.mLightingMode == ClientSettings::LightingMode::Full;
	const bool useFullLightmap = lightingActive &&
		!fog && BattleLightingFrame::ShouldUseLightmap(fullRequested, reduceEffects, scene, lightning, fullyDark, false, 1.0f);
	const float sceneGlowScale = lightingActive
		? BattleLightingFrame::SceneGlowScale(scene, lightning, fullyDark, false, 1.0f)
		: 0.0f;
	const uint8_t minLightPriority = BattleLightingFrame::MinPriorityForEffects(reduceEffects);
	if (lightingActive && !useFullLightmap)
		remoteLighting.DrawEnvironmentTint(&lawn, scene, lightning, fullyDark, false, 1.0f, effectiveRemoteTheme);
	if (sceneGlowScale > 0.0f)
		remoteLighting.SetVisibleBoundsFromGraphics(&lawn);

	const auto bossInfo = ResolveBossInfo(&app);
	const int maxRows = (pool && !roof) ? 6 : 5;
	const bool has6Rows = maxRows == 6;

	{
		auto drawSet = BuildDrawSet();
		auto drawCustomSprite = [&](const CustomSpriteEntry& sprite) {
			const auto [sx, sy] = InterpolatedSpritePos(sprite);
			DrawSprite(lawn, sprite, sx, sy, InterpolatedSpriteFrame(sprite));
		};

		const bool isCompressedCob = hostBoard ? hostBoard->IsCobCannonCompressed()
			: (app.UsesRelayCombatRules() && app.GetRelayPerks().HasEffect(RelayPerkEffect::CobCannonCompression, SEED_COBCANNON));
		const bool isBigTime = app.mGameMode == GAMEMODE_CHALLENGE_BIG_TIME;
		const auto meteorRules = MeteorShowerSideTable::GetMeteorShowerRules();
		const int replicaL1Threshold = MeteorShowerSideTable::ComputeEffectiveL1Threshold(
			MeteorShowerSideTable::kDefaultProjectilePoolCapacity, meteorRules);
		const bool skipMeteorVfx = reduceEffects || static_cast<int>(mProjectiles.size()) >= replicaL1Threshold;
		{
			const bool project = sceneGlowScale > 0 && !reduceEffects && !lightning;
			PlantProjectionScene projections(remoteLighting);
			for (const auto& [_, p] : mPlants)
			{
				if (!ValidReplicaPlant(p.seedType, p.imitaterType, p.col, p.row) || p.row >= maxRows || p.hasRollPos ||
					(p.visualFlags & PlantVisualSquished) || (p.starAndFlags & 0x10u)) continue;
				const auto seed = static_cast<SeedType>(p.seedType == SEED_IMITATER && p.imitaterType < NUM_SEEDS_IN_CHOOSER
					? p.imitaterType : p.seedType);
				if (Plant::IsFlying(seed)) continue;
				const bool water = isPoolSquare(p.col, p.row) && !frozenPool;
				const float x = static_cast<float>(LAWN_XMIN + p.col * LAWN_TILE_WIDTH);
				const float y = static_cast<float>(LawnEnvironment::GridDrawY(p.col, p.row, pool, roof));
				if (sceneGlowScale > 0)
					remoteLighting.SubmitPlant(seed, x, y, sceneGlowScale, minLightPriority, (p.starAndFlags & 0x40u) != 0,
						p.actionTag == STATE_SUNSHROOM_SMALL, p.actionTag == 162);
				if (!project && seed != SEED_LILYPAD) continue;
				const bool pot = hasPotGrid[p.row][p.col];
				const float offset = PlantDrawHeightOffset(seed, p.col, p.row, pot, water, roof, has6Rows, smoothTick, false);
				if (water && seed == SEED_LILYPAD)
					projections.AddLily(x + 40, y + offset + 56, p.col, p.row);
				if (!project || seed == SEED_LILYPAD || !p.animations[0].clip.count) continue;
				projections.Add(seed, p.row, x, y, offset, water,
					[&, plant = &p, x, y, water, pot](Sexy::Graphics& layer, const ReanimProjection& projection) {
						DrawPlantPass(layer, *plant, PlantDrawPass::Main, x, y, pot, water, roof, has6Rows, smoothTick,
							isCompressedCob, isBigTime, 200.0f, 0, &projection);
					});
			}
			const bool darkScene = night || scene == BACKGROUND_6_BOSS;
			const bool reflect = project && (pool || fullPool) && !frozenPool;
			if (sceneGlowScale > 0)
			{
				for (const auto& sprite : mCustomSprites.entries)
				{
					const auto [sx, sy] = InterpolatedSpritePos(sprite);
					const bool fire = sprite.asset_hash == REANIM_BOSS_FIREBALL;
					if (fire || sprite.asset_hash == REANIM_BOSS_ICEBALL)
						remoteLighting.Submit({sx + 80.0f, sy + 80.0f, 180.0f,
							static_cast<uint8_t>(fire ? 255 : 100), static_cast<uint8_t>(fire ? 132 : 205),
							static_cast<uint8_t>(fire ? 56 : 255), sceneGlowScale, 3,
							fire ? BattleLightCategory::BossFireball : BattleLightCategory::BossIceball});
				}
				if (minLightPriority <= 1)
					for (const auto& ef : mEffects)
					{
						if (ef.kind != 1) continue;
						const float progress = std::clamp(ef.ageSec / std::max(0.01f, ef.durationSec), 0.f, 1.f);
						remoteLighting.Submit({(ef.x + ef.x2) * 0.5f, (ef.y + ef.y2) * 0.5f, 95, 140, 215, 255,
							0.65f * (1 - progress) * sceneGlowScale, 1, BattleLightCategory::LightningArc});
					}
				if (minLightPriority <= 3)
					for (const auto& ef : mEffects)
					{
						if (ef.kind != 2 || ef.radius <= 0.0f) continue;
						const float progress = std::clamp(ef.ageSec / std::max(0.01f, ef.durationSec), 0.0f, 1.0f);
						const int alpha = std::clamp(static_cast<int>(std::lround(235.0f * (1.0f - progress))), 0, 255);
						const int curRadius = std::max(1, static_cast<int>(std::lround(ef.radius * progress)));
						Sexy::Color waveCol(157, 255, 77, alpha);
						if (ef.targets.size() >= 2)
						{
							waveCol = Sexy::Color(
								static_cast<int>((ef.targets[0] >> 8) & 0xFFu),
								static_cast<int>(ef.targets[0] & 0xFFu),
								static_cast<int>((ef.targets[1] >> 8) & 0xFFu),
								alpha);
						}
						remoteLighting.Submit({ef.x, ef.y, std::max(85.0f, static_cast<float>(curRadius)),
							static_cast<uint8_t>(waveCol.mRed), static_cast<uint8_t>(waveCol.mGreen), static_cast<uint8_t>(waveCol.mBlue),
							0.30f * (static_cast<float>(alpha) / 255.0f) * sceneGlowScale, 3, BattleLightCategory::PeaShockwave});
					}
				for (const auto& [_, z] : mZombies)
					if (z.kind == ZOMBIE_EXPLORER && !z.dying && !(z.stateFlags & ZombieBlindBox) &&
						z.TorchLit(SharedReanimCache().Get(z.BodyType())))
						remoteLighting.Submit({z.xVis + 22, z.yVis + 56, 100, 255, 155, 50,
							0.36f * sceneGlowScale * ComputeRightEdgeOpacity(z.xVis, z.spawnFadeTicks, bushlessWide),
							4, BattleLightCategory::ExplorerTorch});
				for (const auto& [_, loot] : mLoot)
				{
					if (!loot.visible || loot.samples.empty() || loot.alpha <= 0 || loot.scale <= 0) continue;
					const auto& item = loot.samples.front().second;
					if (!(item.flags & LootCollecting))
						remoteLighting.SubmitSun(static_cast<CoinType>(item.kind), loot.xVis + item.width * 0.5f,
							loot.yVis + item.height * 0.5f, loot.scale, sceneGlowScale * loot.alpha / 255.f);
				}
				if (minLightPriority <= 2)
					for (const auto& [_, pr] : mProjectiles)
					{
						if (!pr.visible) continue;
						const auto type = (pr.visualFlags & ProjFire) ? PROJECTILE_FIREBALL : static_cast<ProjectileType>(pr.kind);
						const float vx = std::abs(pr.curVx) > 0.01f ? pr.curVx : pr.vx;
						const float ground = pr.shadowY + pr.yVis - pr.spawnY;
						const bool big = (pr.visualFlags & ProjBig) != 0, blue = (pr.visualFlags & ProjBlueFire) != 0;
						const bool skipLight = ((pr.visualFlags & ProjFamilyMeteor) != 0) && skipMeteorVfx;
						if (!skipLight)
						{
							const float strength = sceneGlowScale * std::clamp((940.f - pr.xVis) / 60.f, 0.f, 1.f);
							if (type == PROJECTILE_FIREBALL)
								remoteLighting.SubmitFire(pr.xVis + 18, pr.yVis + pr.zVis + 14, ground, vx, big, blue, strength);
							else if ((pr.visualFlags & ProjIceLance) || type == PROJECTILE_SNOWPEA || type == PROJECTILE_WINTERMELON)
							{
								const float off = type == PROJECTILE_WINTERMELON ? 22.f : 14.f;
								remoteLighting.Submit({pr.xVis + off, pr.yVis + pr.zVis + off, 62, 100, 210, 255,
									0.24f * strength, 1, BattleLightCategory::IceProjectile});
							}
						}
						if (reflect) projections.AddShot(type, pr.xVis, ground, pr.zVis, vx, big, blue, fullPool);
					}
				if (useFullLightmap && bossInfo)
				{
					const auto& aBoss = *bossInfo;
					constexpr float aWarnIntensity = 0.85f;
					if (aBoss.action == 1 && aBoss.actionCol == 0 && aBoss.actionRow >= 0 && aBoss.actionRow < 5)
					{
						const int r = aBoss.actionRow;
						for (int c = 0; c <= 8; c += 2)
						{
							remoteLighting.Submit({
								static_cast<float>(LAWN_XMIN + c * LAWN_TILE_WIDTH + LAWN_TILE_WIDTH / 2),
								static_cast<float>(LawnEnvironment::GridDrawY(c, r, pool, roof) + 42),
								195.0f, 255, 255, 255, aWarnIntensity, 6, BattleLightCategory::WarningProtection
							});
						}
					}
					else if (aBoss.action == 3)
					{
						const int r0 = std::max(0, aBoss.actionRow);
						const int r1 = std::min(4, aBoss.actionRow + 1);
						if (r0 <= r1)
						{
							const float yLeft = 0.5f * static_cast<float>(LawnEnvironment::GridDrawY(5, r0, pool, roof) +
								LawnEnvironment::GridDrawY(6, r1, pool, roof)) + 42.0f;
							const float yRight = 0.5f * static_cast<float>(LawnEnvironment::GridDrawY(7, r0, pool, roof) +
								LawnEnvironment::GridDrawY(8, r1, pool, roof)) + 42.0f;
							remoteLighting.Submit({
								0.5f * static_cast<float>((LAWN_XMIN + 5 * LAWN_TILE_WIDTH) + (LAWN_XMIN + 6 * LAWN_TILE_WIDTH)) + LAWN_TILE_WIDTH * 0.5f,
								yLeft, 195.0f, 255, 255, 255, aWarnIntensity, 6, BattleLightCategory::WarningProtection
							});
							remoteLighting.Submit({
								0.5f * static_cast<float>((LAWN_XMIN + 7 * LAWN_TILE_WIDTH) + (LAWN_XMIN + 8 * LAWN_TILE_WIDTH)) + LAWN_TILE_WIDTH * 0.5f,
								yRight, 195.0f, 255, 255, 255, aWarnIntensity, 6, BattleLightCategory::WarningProtection
							});
						}
					}
					else if (aBoss.action == 5)
					{
						const int rvCol = std::clamp(aBoss.actionCol, BossActionRules::RvMinCol(), MAX_GRID_SIZE_X - 3);
						const int r0 = std::max(0, aBoss.actionRow);
						const int r1 = std::min(4, aBoss.actionRow + 1);
						if (r0 <= r1)
						{
							const float yLeft = 0.5f * static_cast<float>(LawnEnvironment::GridDrawY(rvCol, r0, pool, roof) +
								LawnEnvironment::GridDrawY(rvCol, r1, pool, roof)) + 42.0f;
							const float yRight = 0.5f * static_cast<float>(LawnEnvironment::GridDrawY(rvCol + 2, r0, pool, roof) +
								LawnEnvironment::GridDrawY(rvCol + 2, r1, pool, roof)) + 42.0f;
							remoteLighting.Submit({
								static_cast<float>(LAWN_XMIN + rvCol * LAWN_TILE_WIDTH) + LAWN_TILE_WIDTH * 0.65f,
								yLeft, 190.0f, 255, 255, 255, aWarnIntensity, 6, BattleLightCategory::WarningProtection
							});
							remoteLighting.Submit({
								static_cast<float>(LAWN_XMIN + (rvCol + 2) * LAWN_TILE_WIDTH) + LAWN_TILE_WIDTH * 0.35f,
								yRight, 190.0f, 255, 255, 255, aWarnIntensity, 6, BattleLightCategory::WarningProtection
							});
						}
					}
				}
				remoteLighting.Finalize(BattleLightingFrame::MaxLightsForPlatform(useFullLightmap, reduceEffects),
					night && !reduceEffects && !lightning, smoothTick);
			}
			if (reflect)
			{
				for (const auto& [_, z] : mZombies)
				{
					if (projections.WakesFull()) break;
					if (z.dying || z.electricCharred || (z.stateFlags & ZombieBlindBox)) continue;
					const auto bottom = z.ComputePoolClipBottom(waterway);
					if (!bottom) continue;
					projections.AddSwimmer(static_cast<ZombieType>(z.kind), z.row, z.xVis + 65.0f * z.ReanimScale(),
						*bottom, z.altitude, (z.stateFlags & ZombieEating) != 0, fullPool,
						[swimmer = &z](Sexy::Graphics& layer, const ReanimProjection& projection) {
							auto* body = SharedReanimCache().Get(swimmer->BodyType());
							if (!body || !swimmer->animation.Apply(*body)) return;
							swimmer->ApplyReanimTransform(*body, swimmer->IsFacingRight(body));
							SetupReplicaBodyTracks(body, swimmer, false);
							body->DrawProjectedGroup(&layer, projection);
						});
				}
			}
			// 7-step surface order matching Board.cpp: DrawWater -> Weather::Surface -> DrawGround -> ground overlays.
			projections.DrawWater(lawn, darkScene, pool, fullPool, frozenPool, smoothTick, project, reduceEffects);
			const auto replicaWeatherVis = SyncedWeatherVisual();
			const int weatherDrawPhase = snowfall.phase ? snowfall.phase : static_cast<int>(smoothTick % 36000u);
			const int weatherDrawFade = snowfall.fade ? snowfall.fade : static_cast<int>(mWeatherAnim.lastActiveSnowFade);
			if (Weather::Precipitation(climate) && replicaWeatherVis.density > 0.005f)
			{
				grid.night = darkScene;
				grid.fullLightmap = useFullLightmap;
				Weather::Surface(app, &lawn, climate, weatherDrawPhase, weatherDrawFade, grid, replicaWeatherVis);
			}
			projections.DrawGround(lawn, darkScene, pool, fullPool, frozenPool, project, reduceEffects);
		}

		// Layer 1: World Ground Overlays (Strict Native Board::DrawGameObjects Order)
		if (bossInfo)
			Board::DrawRelayZombossWarnings(&lawn, *bossInfo, smoothTick);

		// Collect continuous board ground fields (GridOp::kind 100/101/102) for 100% native rendering.
		std::vector<PotatoScorchField> scorchFields;
		std::vector<ElementMistField> mistFields;
		std::array<std::vector<Board::FriendlyIceSegment>, MAX_GRID_SIZE_Y> friendlyIceRows;
		for (const auto& [_, gi] : mGridItems)
		{
			if (gi.kind == GridKindPotatoScorch && gi.hp > 0)
				scorchFields.push_back(PotatoScorchField{gi.col, gi.row, static_cast<int>(gi.hp), -1, 0, 0});
			else if (gi.kind == GridKindElementMist && gi.hp > 0)
				mistFields.push_back(ElementMistField{gi.col, gi.row, static_cast<int>(gi.hp)});
			else if (gi.kind == GridKindFriendlyIce && gi.row < MAX_GRID_SIZE_Y && gi.hp != gi.aux)
			{
				Board::FriendlyIceSegment seg{};
				seg.startX = static_cast<float>(static_cast<int16_t>(gi.hp));
				seg.endX = static_cast<float>(static_cast<int16_t>(gi.aux));
				seg.growing = (gi.col & 0x80u) != 0;
				seg.timer = std::min<int>(static_cast<int>(gi.col & 0x7Fu), 50);
				if (seg.timer > 0)
					friendlyIceRows[gi.row].push_back(seg);
			}
		}
		if (!mistFields.empty())
			Board::DrawElementMist(&lawn, mistFields, pool, roof);

		// Real PeaShockwave ground rings draw at RENDER_ITEM_BACKDROP (below plants/zombies), matching Board.cpp.
		for (const auto& ef : mEffects)
		{
			if (ef.kind != 2 || ef.radius <= 0.0f)
				continue;
			const float progress = std::clamp(ef.ageSec / std::max(0.01f, ef.durationSec), 0.0f, 1.0f);
			const int alpha = std::clamp(static_cast<int>(std::lround(235.0f * (1.0f - progress))), 0, 255);
			const int curRadius = std::max(1, static_cast<int>(std::lround(ef.radius * progress)));
			Sexy::Color waveCol(157, 255, 77, alpha);
			if (ef.targets.size() >= 2)
			{
				waveCol = Sexy::Color(
					static_cast<int>((ef.targets[0] >> 8) & 0xFFu),
					static_cast<int>(ef.targets[0] & 0xFFu),
					static_cast<int>((ef.targets[1] >> 8) & 0xFFu),
					alpha);
			}
			PeaShockwave::Draw(&lawn, static_cast<int>(ef.x), static_cast<int>(ef.y), curRadius, waveCol);
		}
		if (!scorchFields.empty())
			Board::DrawPotatoScorchFields(&lawn, scorchFields, pool, roof);

		for (auto* sprite : drawSet.ground) drawCustomSprite(*sprite);
		DrawReplicaParticleBucket(lawn, ParticleLayerGround);

		// Ground shadows share native geometry and lighting, below all moving sprites.
		for (const auto& [_, p] : mPlants)
		{
			if (!ValidReplicaPlant(p.seedType, p.imitaterType, p.col, p.row) || p.row >= maxRows) continue;
			if ((p.visualFlags & PlantVisualSquished) != 0) continue;
			const float gridY = static_cast<float>(LawnEnvironment::GridDrawY(p.col, p.row, pool, roof));
			const float x = p.hasRollPos ? p.rollX : static_cast<float>(LAWN_XMIN + p.col * LAWN_TILE_WIDTH);
			const float y = p.hasRollPos ? p.rollY : gridY;
			const auto effectiveSeed = (p.seedType == SEED_IMITATER && p.imitaterType < NUM_SEEDS_IN_CHOOSER)
				? static_cast<SeedType>(p.imitaterType) : static_cast<SeedType>(p.seedType);
			const bool isPoolSq = isPoolSquare(p.col, p.row);
			const float oy = PlantDrawHeightOffset(effectiveSeed, p.col, p.row,
				hasPotGrid[p.row][p.col], isPoolSq, roof, has6Rows, smoothTick, false);
			Plant::DrawShadow(&lawn, x, y + oy, static_cast<SeedType>(p.seedType), static_cast<PlantState>(p.actionTag),
				night, p.animations[0].phase, nullptr, gridY + oy);
		}
		for (const auto& [_, z] : mZombies)
		{
			if (!z.HasShadow() || z.row >= maxRows) continue;
			Sexy::GLInterface::ScopedOpacity fade(ComputeRightEdgeOpacity(z.xVis, z.spawnFadeTicks, bushlessWide));
			const float scale = z.kind == ZOMBIE_IMP ? 0.6f :
				(z.kind == ZOMBIE_GARGANTUAR || z.kind == ZOMBIE_REDEYE_GARGANTUAR) ? 1.5f : z.ReanimScale();
			Zombie::DrawShadow(&lawn, z.xVis + 23, z.ComputeShadowY(), scale, night, (z.stateFlags & ZombieInPool) != 0);
		}
		for (const auto& [_, pr] : mProjectiles)
		{
			if (!pr.visible) continue;
			if ((pr.visualFlags & ProjFamilyMeteor) != 0 && skipMeteorVfx) continue;
			const auto type = (pr.visualFlags & ProjFire) ? PROJECTILE_FIREBALL : static_cast<ProjectileType>(pr.kind);
			if ((pool || fullPool) && !frozenPool &&
				PlantProjectionScene::ShotOverWater(type, pr.xVis, pr.shadowY + pr.yVis - pr.spawnY, fullPool)) continue;
			Projectile::DrawShadow(&lawn, static_cast<ProjectileType>(pr.kind), pr.motionType == MOTION_LOBBED,
				pr.kind == PROJECTILE_COBBIG, pr.xVis, pr.shadowY + pr.yVis - pr.spawnY, pr.zVis, night ? 1 : 0);
		}
		for (const auto& [_, loot] : mLoot)
		{
			if (!loot.visible || loot.samples.empty()) continue;
			const auto& item = loot.samples.front().second;
			if (item.flags & LootCollecting) continue;
			if ((pool || fullPool) && !frozenPool && Coin::IsSun(static_cast<CoinType>(item.kind)) &&
				PlantProjectionScene::OverWater(loot.xVis + item.width * 0.5f, Q4ToFloat(item.end_y_q4) + item.height * 0.8f, fullPool))
				continue;
			Sexy::GLInterface::ScopedOpacity fade(loot.alpha / 255.0f);
			const float scale = std::clamp(loot.scale * 0.5f, 0.1f, 1.0f);
			PvzpDrawImageCelCenterScaledF(&lawn, night ? IMAGE_PLANTSHADOW2 : IMAGE_PLANTSHADOW,
				loot.xVis + item.width * 0.5f - 40 * scale, Q4ToFloat(item.end_y_q4) + item.height * 0.8f, 0, scale, scale);
		}

		// 1a. Lawn Mowers
		for (int row = 0; row < maxRows; ++row)
		{
			if ((mMowerMask & (1u << row)) != 0 && app.mReanimatorCache)
			{
				const float my = static_cast<float>(LawnEnvironment::GridDrawY(0, row, pool, roof) + 25);
				const LawnMowerType mowerType = roof ? LAWNMOWER_ROOF
					: (isPoolSquare(0, row) ? LAWNMOWER_POOL : LAWNMOWER_LAWN);
				app.mReanimatorCache->DrawCachedMower(&lawn, -20.0f, my, mowerType);
			}
		}

		// 1b. Per-row entities: GridItems -> Plants (Carrier -> PumpkinBack -> Main -> PumpkinFront) -> Ladders -> Zombies -> Lifted Plants -> Row Particles

		auto& rowZombies = drawSet.zombies;
		std::vector<PlantDrawOp> tileOps;
		tileOps.reserve(8);
		struct LiftedPlantDraw
		{
			const ReplicaPlant* plant;
			float x, y;
			bool hasPot, isPoolTile;
			float closestZombieDist;
		};
		std::vector<LiftedPlantDraw> liftedPlants;
		liftedPlants.reserve(4);

		// Prepare Zomboss reanimation once for 5-stage per-row Z-Order rendering.
		Reanimation* preparedBossReanim = nullptr;
		if (drawSet.boss)
		{
			const ReplicaZombie* bz = drawSet.boss;
			if (auto* bossReanim = SharedReanimCache().Get(REANIM_BOSS))
			{
				if (!bz->animation.Apply(*bossReanim) && drawSet.bossPose)
					bossReanim->mAnimTime = SpritePhase(*drawSet.bossPose, *bossReanim);
				bz->ApplyReanimTransform(*bossReanim, false);
				Sexy::Color bossColor = Sexy::Color::White;
				if (!bz->dying && bz->bodyMaxHp > 0 && bz->bodyHp < bz->bodyMaxHp / 10)
				{
					const int g = PvzpAnimateCurve(0, 39, static_cast<int>(smoothTick % 40u), 155, 255, PvzpCurves::CURVE_BOUNCE);
					if (bz->ColdTint())
					{
						const int c = PvzpAnimateCurve(0, 39, static_cast<int>(smoothTick % 40u), 65, 75, PvzpCurves::CURVE_BOUNCE);
						bossColor = Sexy::Color(c, c, g);
					}
					else
					{
						bossColor = Sexy::Color(g, g, g);
					}
				}
				else if (bz->ColdTint()) bossColor = Sexy::Color(75, 75, 255);
				else if (bz->stateFlags & ZombieShocked) bossColor = Sexy::Color(210, 250, 255);
				bossReanim->mColorOverride = bossColor;
				if (bz->hitFlashTicks > 0.0f)
				{
					const int gval = std::clamp(static_cast<int>(bz->hitFlashTicks * 10.0f), 0, 255);
					bossReanim->mExtraAdditiveColor = Sexy::Color(gval, gval, gval, 255);
					bossReanim->mEnableExtraAdditiveDraw = true;
				}
				else
				{
					bossReanim->mExtraAdditiveColor = Sexy::Color::Black;
					bossReanim->mEnableExtraAdditiveDraw = false;
				}
				if (bz->trackBitmap.empty())
				{
					bossReanim->AssignRenderGroupToPrefix("Boss_innerleg", Zombie::BossBackLegGroup);
					bossReanim->AssignRenderGroupToPrefix("Boss_outerleg", Zombie::BossFrontLegGroup);
					bossReanim->AssignRenderGroupToPrefix("Boss_body2", Zombie::BossFrontLegGroup);
					bossReanim->AssignRenderGroupToPrefix("Boss_innerarm", Zombie::BossBackArmGroup);
					bossReanim->AssignRenderGroupToPrefix("Boss_RV", Zombie::BossBackArmGroup);
				}
				else if (bossReanim->mDefinition && bossReanim->mTrackInstances)
				{
					const int tc = std::min<int>(bossReanim->mDefinition->mTracks.count, 192);
					for (int ti = 0; ti < tc; ++ti)
					{
						auto git = bz->nonZeroTracks.find(static_cast<uint8_t>(ti));
						const bool hidden = static_cast<size_t>(ti / 8) < bz->trackBitmap.size() && !(bz->trackBitmap[ti / 8] & (1u << (ti % 8)));
						const int group = git != bz->nonZeroTracks.end() ? git->second : RENDER_GROUP_NORMAL;
						bossReanim->SetTrackRenderGroup(ti, hidden ? RENDER_GROUP_HIDDEN :
							std::clamp(group, static_cast<int>(RENDER_GROUP_HIDDEN), static_cast<int>(RENDER_GROUP_MAX)));
					}
				}
				preparedBossReanim = bossReanim;
			}
		}

		for (int row = 0; row < maxRows; ++row)
		{
			liftedPlants.clear();
			if (!friendlyIceRows[row].empty())
			{
				const float iceY = static_cast<float>(LawnEnvironment::GridDrawY(8, row, pool, roof));
				Board::DrawFriendlyIce(&lawn, friendlyIceRows[row], iceY, roof);
			}
			auto closestZombieDistForPlant = [&](float plantX) -> float {
				float best = 200.0f;
				for (const ReplicaZombie* z : rowZombies[row])
				{
					if (z->dying || (z->stateFlags & ZombieCharmed) != 0) continue;
					const float dist = std::abs(z->xVis - plantX);
					if (dist < best) best = dist;
				}
				return best;
			};

			for (auto* item : drawSet.grid[row])
				if (item->kind != GRIDITEM_LADDER) DrawGrid(lawn, *item, pool, roof, night, renderTickF, MapThemeManager::FromUint8(effectiveRemoteTheme));

			for (int col = 0; col < MAX_GRID_SIZE_X; ++col)
			{
				const bool isPoolTile = isPoolSquare(col, row);
				BuildTilePlantDrawOrder(static_cast<uint8_t>(row), static_cast<uint8_t>(col), tileOps);
				for (const auto& op : tileOps)
				{
					const ReplicaPlant* p = op.plant;
					const float px = p->hasRollPos ? p->rollX : static_cast<float>(LAWN_XMIN + p->col * LAWN_TILE_WIDTH);
					const float py = p->hasRollPos ? p->rollY : static_cast<float>(LawnEnvironment::GridDrawY(p->col, p->row, pool, roof));
					const float zDist = (p->seedType == SEED_POTATOMINE || p->imitaterType == SEED_POTATOMINE)
						? closestZombieDistForPlant(px) : 200.0f;
					if (op.pass == PlantDrawPass::Main && p->IsLiftedDrawLayer())
					{
						liftedPlants.push_back({p, px, py, hasPotGrid[row][col], isPoolTile, zDist});
					}
					else
					{
						DrawPlantPass(lawn, *p, op.pass, px, py, hasPotGrid[row][col], isPoolTile && !frozenPool, roof, has6Rows,
							smoothTick, isCompressedCob, isBigTime, zDist, 0);
					}


				}
			}

			for (const auto& ba : mBurnAsh)
			{
				if (ba.row != row || ba.timer <= 0) continue;
				ReplicaPlant ashPlant{};
				ashPlant.row = ba.row;
				ashPlant.col = ba.col;
				ashPlant.seedType = ba.seedType;
				ashPlant.imitaterType = ba.imitaterType;
				ashPlant.starAndFlags = 0x10u;
				DrawPlantPass(lawn, ashPlant, PlantDrawPass::Main, ba.x, ba.y,
					ba.col < MAX_GRID_SIZE_X ? hasPotGrid[row][ba.col] : false,
					isPoolSquare(ba.col, row), roof, has6Rows, smoothTick,
					isCompressedCob, isBigTime, 200.0f, ba.timer);
			}

			for (auto* item : drawSet.grid[row])
				if (item->kind == GRIDITEM_LADDER) DrawGrid(lawn, *item, pool, roof, night, renderTickF, MapThemeManager::FromUint8(effectiveRemoteTheme));

			auto& zs = rowZombies[row];
			std::sort(zs.begin(), zs.end(), [](const ReplicaZombie* a, const ReplicaZombie* b) {
				return a->xVis < b->xVis;
			});

			// Deduplicated Bobsled 4-man team rendering driven by authoritative zombiePhase.
			struct BobsledTeamDraw
			{
				const ReplicaZombie* leader = nullptr;
				float x = 0.0f, y = 0.0f;
				int damageStage = 0;
				Sexy::Color tint = Sexy::Color::White;
				bool drawBackBefore = false, drawFrontBefore = false, drawFrontAfter = false;
				int flash = 0;
			};
			std::vector<BobsledTeamDraw> bobsledTeams;
			{
				auto isSledPhase = [](uint8_t phase) {
					return phase == PHASE_BOBSLED_SLIDING || phase == PHASE_BOBSLED_BOARDING ||
						phase == PHASE_BOBSLED_CRASHING || phase == PHASE_ZOMBIE_BURNED;
				};
				float lastTeamLeaderX = -10000.0f;
				uint8_t lastTeamPhase = 255;
				int teamCount = 0;
				for (const ReplicaZombie* z : zs)
				{
					if (z->kind != ZOMBIE_BOBSLED || !isSledPhase(z->zombiePhase))
						continue;
					if (z->zombiePhase != PHASE_BOBSLED_CRASHING && (z->helmType != HELMTYPE_BOBSLED || z->helmHp <= 0))
						continue;
					const bool sameTeam = teamCount > 0 && teamCount < 4 &&
						z->zombiePhase == lastTeamPhase && std::abs(z->xVis - lastTeamLeaderX) <= 130.0f;
					if (sameTeam)
					{
						++teamCount;
						continue;
					}
					lastTeamLeaderX = z->xVis;
					lastTeamPhase = z->zombiePhase;
					teamCount = 1;
					BobsledTeamDraw td{};
					td.leader = z;
					td.x = z->xVis - 76.0f;
					td.y = z->yVis - z->altitude + 15.0f;
					td.flash = z->hitFlashTicks > 0.0f ? std::clamp(static_cast<int>(z->hitFlashTicks * 10.0f), 0, 255) : 0;
					if (z->zombiePhase == PHASE_BOBSLED_CRASHING)
					{
						const int rem = std::clamp(100 - static_cast<int>(z->bobsledCrashTicks), 0, 100);
						td.damageStage = 3;
						td.tint.mAlpha = PvzpAnimateCurve(30, 0, rem, 255, 0, PvzpCurves::CURVE_LINEAR);
						td.x -= PvzpAnimateCurveFloat(100, 0, rem, 0.0f, 50.0f, PvzpCurves::CURVE_EASE_OUT);
						td.y += PvzpAnimateCurveFloat(100, 75, rem, 5.0f, 10.0f, PvzpCurves::CURVE_LINEAR);
						td.drawFrontAfter = true;
					}
					else if (z->zombiePhase == PHASE_BOBSLED_BOARDING)
					{
						td.damageStage = std::min<int>(ReplicaDamageIndex(z->helmHp, z->helmMaxHp), 2);
						if (z->animation.phase < 0.5f)
						{
							td.drawBackBefore = true;
							td.drawFrontBefore = true;
						}
						else
						{
							td.drawBackBefore = true;
							td.drawFrontAfter = true;
						}
					}
					else
					{
						td.damageStage = std::min<int>(ReplicaDamageIndex(z->helmHp, z->helmMaxHp), 2);
						td.drawBackBefore = true;
						td.drawFrontBefore = true;
						if (z->zombiePhase == PHASE_ZOMBIE_BURNED)
							td.tint = Sexy::Color::Black;
					}
					bobsledTeams.push_back(td);
				}
			}
			auto drawSledPass = [&](const BobsledTeamDraw& td, bool before) {
				const bool drawBack = before && td.drawBackBefore && IMAGE_ZOMBIE_BOBSLED_INSIDE;
				Sexy::Image* const fronts[] = {IMAGE_ZOMBIE_BOBSLED1, IMAGE_ZOMBIE_BOBSLED2, IMAGE_ZOMBIE_BOBSLED3, IMAGE_ZOMBIE_BOBSLED4};
				Sexy::Image* frontImg = fronts[std::clamp(td.damageStage, 0, 3)];
				const bool drawFront = ((before && td.drawFrontBefore) || (!before && td.drawFrontAfter)) && frontImg;
				if (!drawBack && !drawFront) return;
				const float op = ComputeRightEdgeOpacity(td.leader->xVis, td.leader->spawnFadeTicks, bushlessWide);
				if (op <= 0.0f) return;
				Sexy::GLInterface::ScopedOpacity fade(op);
				auto emitImgs = [&]() {
					if (drawBack) lawn.DrawImageF(IMAGE_ZOMBIE_BOBSLED_INSIDE, td.x, td.y);
					if (drawFront) lawn.DrawImageF(frontImg, td.x, td.y);
				};
				if (td.tint != Sexy::Color::White)
				{
					lawn.SetColorizeImages(true);
					lawn.SetColor(td.tint);
				}
				emitImgs();
				if (td.flash > 0 && td.tint != Sexy::Color::Black)
				{
					lawn.SetDrawMode(Sexy::Graphics::DRAWMODE_ADDITIVE);
					lawn.SetColorizeImages(true);
					lawn.SetColor(Sexy::Color(td.flash, td.flash, td.flash, 255));
					emitImgs();
					lawn.SetDrawMode(Sexy::Graphics::DRAWMODE_NORMAL);
				}
				lawn.SetColorizeImages(false);
			};
			for (const auto& td : bobsledTeams) drawSledPass(td, true);

			for (const ReplicaZombie* z : zs)
			{
				const float corpseOp = z->corpseFadeTicks >= 0.0f
					? std::clamp(z->corpseFadeTicks / 10.0f, 0.0f, 1.0f) : 1.0f;
				const float op = ComputeRightEdgeOpacity(z->xVis, z->spawnFadeTicks, bushlessWide) * corpseOp;
				if (op <= 0.0f) continue;
				Sexy::GLInterface::ScopedOpacity fade(op);
				if (z->electricCharred)
				{
					const bool facingRight = z->IsFacingRight(nullptr);
					const auto vis = Zombie::ResolveCharredVisual(static_cast<ZombieType>(z->kind), facingRight);
					if (auto* charAnim = SharedReanimCache().Get(vis.reanimType))
					{
						charAnim->mOverlayMatrix.LoadIdentity();
						const float scale = (z->kind == ZOMBIE_DANCER || z->kind == ZOMBIE_BACKUP_DANCER) ? 1.0f : z->ReanimScale();
						charAnim->SetPosition(z->xVis + vis.offsetX, z->yVis - z->altitude + vis.offsetY);
						if (scale != 1.0f)
							charAnim->OverrideScale(scale, scale);
						if (facingRight)
						{
							charAnim->OverrideScale(-scale, scale);
							charAnim->mOverlayMatrix.m02 += 60.0f * scale;
						}
						charAnim->mAnimTime = std::clamp(z->electricCharAgeTicks / 35.0f, 0.0f, 1.0f);
						const Sexy::Rect bounds(static_cast<int>(z->xVis + 29.0f), static_cast<int>(z->yVis - z->altitude + 2.0f), 42, 115);
						Zombie::DrawElectricChar(&lawn, *charAnim, bounds, static_cast<unsigned>(z->electricCharAgeTicks), reduceEffects);
					}
					continue;
				}
				if (z->kind == ZOMBIE_PUPPETEER && z->altitude >= 899.0f)
					continue;
				auto* reanim = SharedReanimCache().Get(z->BodyType());
				if (reanim)
				{
					const bool isExtZombie = z->kind == ZOMBIE_EXPLORER ||
						z->kind == ZOMBIE_TOMB_RAISER ||
						z->kind == ZOMBIE_PUPPETEER || z->kind == ZOMBIE_PUPPET;
					const bool missingPuppeteerRig = (z->kind == ZOMBIE_PUPPETEER || z->kind == ZOMBIE_PUPPET) &&
						!reanim->TrackExists("anchor_shoulder");
					const bool placeholder = (isExtZombie && reanim->mReanimationType == REANIM_ZOMBIE) || missingPuppeteerRig;
					if (!placeholder && z->animation.Apply(*reanim))
					{
					}
					else if (z->kind == ZOMBIE_BOSS && drawSet.bossPose)
					{
						reanim->mAnimTime = SpritePhase(*drawSet.bossPose, *reanim);
					}
					else
					{
						const char* layer = z->dying ? "anim_death" : (z->stateFlags & ZombieEating) ? "anim_eat" : "anim_walk";
						if (reanim->TrackExists(layer)) reanim->SetFramesForLayer(layer);
						else reanim->mFrameCount = 1;
					}
					const bool facingRight = z->IsFacingRight(reanim);
					z->ApplyReanimTransform(*reanim, facingRight);
					const bool burnedBlack = (z->visualFlags & ZombieVisualBurnedBlack) != 0 || z->zombiePhase == PHASE_ZOMBIE_BURNED;
					Sexy::Color bodyColor = Sexy::Color::White;
					if (burnedBlack)
						bodyColor = Sexy::Color::Black;
					else if (z->stateFlags & ZombieCharmed)
						bodyColor = Sexy::Color(128, 64, 192);
					else if (z->ColdTint())
						bodyColor = Sexy::Color(75, 75, 255);
					else if (z->stateFlags & ZombieShocked)
						bodyColor = Sexy::Color(210, 250, 255);
					reanim->mColorOverride = bodyColor;
					SetupReplicaBodyTracks(reanim, z, placeholder);
					auto drawStorm = [&](bool front) {
						for (const auto& fx : mSandstorms)
							if (fx.source_id == z->id && (fx.param & 3) == EgyptSandstormSystem::FlightActive)
								EgyptSandstormSystem::DrawLayer(lawn, EgyptSandstormSystem::FlightActive,
									fx.param >> 5, z->xVis + 40, z->yVis + 110, front);
					};
					drawStorm(false);

					if ((z->stateFlags & ZombieBarrier) != 0 && !(z->stateFlags & ZombieCharmed) && !z->dying)
					{
						const int bx = static_cast<int>(z->xVis + 29.0f);
						const int by = static_cast<int>(z->yVis - z->altitude + 25.0f);
						Zombie::DrawEnemyHexBarrier(&lawn, bx, by, 42);
					}
					if ((z->stateFlags & ZombieFrozen) != 0)
						DrawReplicaIceTrap(lawn, *z, false);

					const bool drawDancerSpotlight = z->kind == ZOMBIE_DANCER && !z->dying &&
						!(reanim->TrackExists("anim_moonwalk") && reanim->IsAnimPlaying("anim_moonwalk"));
					Sexy::Color dancerSpotColor(250, 250, 160);
					if (drawDancerSpotlight)
					{
						static const Sexy::Color kSpotColors[] = {
							Sexy::Color(250, 250, 160), Sexy::Color(114, 234, 170),
							Sexy::Color(216, 126, 202), Sexy::Color(90, 110, 140), Sexy::Color(240, 90, 130)
						};
						dancerSpotColor = kSpotColors[((smoothTick / 100) * 7) % 5];
						if (IMAGE_SPOTLIGHT2)
						{
							lawn.SetColorizeImages(true);
							lawn.SetColor(dancerSpotColor);
							PvzpDrawImageScaledF(&lawn, IMAGE_SPOTLIGHT2, z->xVis - 30.0f, z->yVis + 60.0f, 4.0f, 4.0f);
							lawn.SetColorizeImages(false);
						}
					}

					if (z->kind == ZOMBIE_BUNGEE)
					{
						const bool showTarget = IMAGE_BUNGEETARGET &&
							z->zombiePhase != PHASE_BUNGEE_HIT_OUCHY &&
							z->zombiePhase != PHASE_BUNGEE_RISING &&
							z->altitude > 2.0f;
						if (showTarget)
						{
							float tx = z->xVis + 10.0f;
							float ty = z->yVis + 60.0f;
							if (z->zombiePhase == PHASE_BUNGEE_DIVING || z->zombiePhase == PHASE_BUNGEE_DIVING_SCREAMING)
							{
								tx += PvzpAnimateCurveFloat(3000, 2600, static_cast<int>(z->altitude), 30.0f, 0.0f, PvzpCurves::CURVE_LINEAR);
								ty += PvzpAnimateCurveFloat(3000, 2600, static_cast<int>(z->altitude), -600.0f, 0.0f, PvzpCurves::CURVE_LINEAR);
							}
							lawn.DrawImageF(IMAGE_BUNGEETARGET, tx, ty);
						}
						if (IMAGE_BUNGEECORD)
						{
							const int cordX = static_cast<int>(z->xVis + 55.0f);
							const int cordBottom = static_cast<int>(z->yVis - z->altitude + 24.0f);
							for (int cy = cordBottom - IMAGE_BUNGEECORD->GetHeight(); cy > -IMAGE_BUNGEECORD->GetHeight(); cy -= IMAGE_BUNGEECORD->GetHeight())
								lawn.DrawImage(IMAGE_BUNGEECORD, cordX, cy);
						}
					}

					Sexy::Graphics zDraw(lawn);
					if ((z->stateFlags & ZombieShocked) != 0 && !z->dying)
						zDraw.mTransX += ((smoothTick + z->id) & 1u) ? 1.5f : -1.5f;
					if (const auto groundBottom = z->ComputeGroundClipBottom(waterway))
					{
						const int clipBottomScreen = static_cast<int>(std::lround(*groundBottom + zDraw.mTransY));
						const int clippedHeight = std::max(0, clipBottomScreen - zDraw.mClipRect.mY);
						zDraw.mClipRect.mHeight = std::min(zDraw.mClipRect.mHeight, clippedHeight);
					}

					if (z->kind == ZOMBIE_BOSS)
					{
						reanim->DrawAllRenderGroups(&zDraw);
					}
					else
					{
						// Exact native Zombie::DrawReanim pass sequence (mirrors helms & shields automatically via mOverlayMatrix!).
						Sexy::Color extraAdd = Sexy::Color::Black;
						bool enableExtraAdd = false;
						if (!burnedBlack)
						{
							if ((z->visualFlags & ZombieVisualJackRushing) != 0 && !z->dying)
							{
								const int pulse = PvzpAnimateCurve(0, 19, static_cast<int>(smoothTick % 20u), 45, 200, PvzpCurves::CURVE_BOUNCE);
								extraAdd = Sexy::Color(pulse, pulse / 3, 0, 255);
								enableExtraAdd = true;
							}
							if (!z->dying && !(z->stateFlags & ZombieCharmed))
							{
								if (const auto ccIt = mCcStates.find(z->id);
									ccIt != mCcStates.end() && ccIt->second.mode == BoardTransientCcModeImmune &&
									ccIt->second.immuneTicks > 0.0f)
								{
									const Sexy::Color glow = ZombieCcImmunitySideTable::ComputeImmuneBodyGlow(smoothTick, 255);
									extraAdd = Sexy::Color(
										std::min(255, extraAdd.mRed + glow.mRed),
										std::min(255, extraAdd.mGreen + glow.mGreen),
										std::min(255, extraAdd.mBlue + glow.mBlue), 255);
									enableExtraAdd = true;
								}
							}
							if (z->hitFlashTicks > 0.0f)
							{
								const int gval = std::clamp(static_cast<int>(z->hitFlashTicks * 10.0f), 0, 255);
								extraAdd = Sexy::Color(
									std::min(255, extraAdd.mRed + gval),
									std::min(255, extraAdd.mGreen + gval),
									std::min(255, extraAdd.mBlue + gval), 255);
								enableExtraAdd = true;
							}
						}
						reanim->mExtraAdditiveColor = extraAdd;
						reanim->mEnableExtraAdditiveDraw = enableExtraAdd;
						reanim->DrawRenderGroup(&zDraw, RENDER_GROUP_NORMAL);
						reanim->mEnableExtraAdditiveDraw = false;
						reanim->mExtraAdditiveColor = Sexy::Color::Black;
						const auto helms = z->BuildHelmVisual();
						if (helms.HasOverlay())
							Zombie::DrawLayeredHelms(&zDraw, reanim, helms);

						if (z->kind == ZOMBIE_PUPPETEER)
						{
							const float phase = static_cast<float>(renderTickF) * 0.03f;
							if (z->altitude > 1.0f && z->altitude < 899.0f)
							{
								PuppeteerVisuals::DrawLift(lawn, {placeholder ? nullptr : reanim,
									z->xVis, z->yVis - z->altitude, true}, phase);
							}
							const bool exposed = (z->stateFlags & ZombieHasObject) == 0;
							if (exposed && !z->dying && z->bodyHp > 0 && z->altitude <= 1.0f && IMAGE_PROJECTILE_STAR)
								lawn.DrawImage(IMAGE_PROJECTILE_STAR, static_cast<int>(z->xVis + 35.0f), static_cast<int>(z->yVis + 30.0f), 24, 24);
						}
						else if (z->kind == ZOMBIE_PUPPET && !z->dying && z->bodyHp > 0)
						{
							for (const auto& [_, boss] : mZombies)
							{
								if (boss.kind == ZOMBIE_PUPPETEER && !boss.dying && boss.bodyHp > 0 && boss.altitude < 899.0f)
								{
									const float phase = static_cast<float>(renderTickF) * 0.025f;
									auto* parent = SharedReanimCache().Get(boss.BodyType());
									if (parent && parent != reanim && parent->TrackExists("anchor_controller"))
									{
										boss.animation.Apply(*parent);
										boss.ApplyReanimTransform(*parent, boss.IsFacingRight(parent));
									}
									else
										parent = nullptr;
									PuppeteerVisuals::DrawTethers(lawn,
										{parent, boss.xVis, boss.yVis - boss.altitude, true},
										{placeholder ? nullptr : reanim, z->xVis, z->yVis - z->altitude, true}, phase);
									break;
								}
							}
						}

						// Native ZOMBIE_FLAG flagpole sub-animation attached to Zombie_flaghand.
						if (z->kind == ZOMBIE_FLAG && (z->stateFlags & ZombieHasObject) != 0 && !(z->stateFlags & ZombieHeadless) &&
							reanim->TrackExists("Zombie_flaghand"))
						{
							if (auto* flagAnim = SharedReanimCache().Get(REANIM_FLAG, true))
							{
								if (flagAnim->TrackExists("Zombie_flag"))
									flagAnim->SetFramesForLayer("Zombie_flag");
								flagAnim->mLoopType = REANIM_LOOP;
								flagAnim->mAnimTime = std::fmod((static_cast<float>(renderTickF) * 0.01f * 15.0f) /
									static_cast<float>(std::max(1, flagAnim->mFrameCount)), 1.0f);
								flagAnim->mColorOverride = bodyColor;
								if ((z->stateFlags & ZombieArmless) != 0 && IMAGE_REANIM_ZOMBIE_FLAG3 && flagAnim->TrackExists("Zombie_flag"))
									flagAnim->SetImageOverride("Zombie_flag", IMAGE_REANIM_ZOMBIE_FLAG3);
								reanim->mFrameBasePose = 0;
								reanim->GetAttachmentOverlayMatrix(reanim->FindTrackIndex("Zombie_flaghand"), flagAnim->mOverlayMatrix);
								flagAnim->Draw(&zDraw);
							}
						}

						// Native ZOMBIE_BALLOON spinning propeller hat attachment on "hat".
						if (z->kind == ZOMBIE_BALLOON && !(z->stateFlags & ZombieHeadless) && reanim->TrackExists("hat"))
						{
							if (auto* propAnim = SharedReanimCache().Get(REANIM_BALLOON, true))
							{
								if (propAnim->TrackExists("Propeller"))
									propAnim->SetFramesForLayer("Propeller");
								propAnim->mLoopType = REANIM_LOOP_FULL_LAST_FRAME;
								const bool spinning = !z->dying && !IsZombieHardCC(*z) && z->altitude > 1.0f;
								const float fps = propAnim->mDefinition ? propAnim->mDefinition->mFPS : 12.0f;
								propAnim->mAnimTime = spinning
									? std::fmod((static_cast<float>(renderTickF) * 0.01f * fps) /
										static_cast<float>(std::max(1, propAnim->mFrameCount)), 1.0f)
									: 0.0f;
								propAnim->mColorOverride = bodyColor;
								reanim->GetAttachmentOverlayMatrix(reanim->FindTrackIndex("hat"), propAnim->mOverlayMatrix);
								propAnim->Draw(&zDraw);
							}
						}

						if (z->shieldType != SHIELDTYPE_NONE)
						{
							if (z->shieldFlashTicks > 0.0f)
							{
								const int sg = std::clamp(static_cast<int>(z->shieldFlashTicks * 10.0f), 0, 255);
								reanim->mColorOverride = Sexy::Color(sg, sg, sg, 255);
								reanim->mExtraAdditiveColor = Sexy::Color::White;
								reanim->mEnableExtraAdditiveDraw = true;
							}
							else
							{
								reanim->mColorOverride = (z->stateFlags & ZombieCharmed) ? bodyColor : Sexy::Color::White;
								reanim->mExtraAdditiveColor = Sexy::Color::Black;
								reanim->mEnableExtraAdditiveDraw = false;
							}
							const float shieldRecoilX = z->shieldRecoilTicks > 0.0f ? (3.0f * (z->shieldRecoilTicks / 12.0f)) : 0.0f;
							zDraw.mTransX += shieldRecoilX;
							reanim->DrawRenderGroup(&zDraw, RENDER_GROUP_SHIELD);
							if (Zombie::UsesPlainLayeredTracks(static_cast<ZombieType>(z->kind)) &&
								z->shieldType == SHIELDTYPE_NEWSPAPER && z->shieldHp > 0)
							{
								Zombie::DrawLayeredNewspaper(&zDraw, reanim, ReplicaDamageIndex(z->shieldHp, z->shieldMaxHp));
							}
							zDraw.mTransX -= shieldRecoilX;
							reanim->mEnableExtraAdditiveDraw = false;
							reanim->mExtraAdditiveColor = Sexy::Color::Black;
							reanim->mColorOverride = bodyColor;
						}
						for (int grp = RENDER_GROUP_SHIELD + 1; grp <= RENDER_GROUP_MAX; ++grp)
							reanim->DrawRenderGroup(&zDraw, grp);

						// Native mIsBlindBox mystery vase shell on head.
						if ((z->stateFlags & ZombieBlindBox) != 0 && !(z->stateFlags & ZombieHeadless) &&
							IMAGE_SCARY_POT && reanim->TrackExists("anim_head1"))
						{
							Sexy::SexyTransform2D headMat, vaseLocal, vaseWorld;
							reanim->GetTrackMatrix(reanim->FindTrackIndex("anim_head1"), headMat);
							PvzpScaleRotateTransformMatrix(vaseLocal, 0.0f, -5.0f, 0.0f, 0.62f, 0.62f);
							SexyMatrix3Multiply(vaseWorld, headMat, vaseLocal);
							Zombie::DrawBlindBoxVase(&zDraw, vaseWorld, bodyColor, Sexy::Color(0, 0, 0, 0));
						}
					}

					if ((z->visualFlags & (ZombieVisualSpikeSlow | ZombieVisualKelpSlow)) != 0 && !z->dying)
					{
						const float zScale = z->ReanimScale();
						const bool inPool = (z->stateFlags & ZombieInPool) != 0;
						Zombie::DrawGroundSlowEffects(&zDraw,
							z->xVis + 65.0f * zScale,
							z->yVis + (inPool ? 79.0f : -z->altitude + 106.0f * zScale),
							inPool, z->RegularWalk(),
							(z->visualFlags & ZombieVisualSpikeSlow) != 0,
							(z->visualFlags & ZombieVisualKelpSlow) != 0,
							smoothTick + z->id * 7u);
					}
					if ((z->visualFlags & ZombieVisualPlantStunned) != 0 && !z->dying)
					{
						const Sexy::Rect bounds(static_cast<int>(z->xVis + 29.0f), static_cast<int>(z->yVis - z->altitude + 2.0f), 42, 115);
						Zombie::DrawPlantStunStars(&lawn, bounds, smoothTick);
					}
					if ((z->visualFlags & ZombieVisualPyroPoisonDot) != 0 && !z->dying)
					{
						const Sexy::Rect bounds(static_cast<int>(z->xVis + 29.0f), static_cast<int>(z->yVis - z->altitude + 2.0f), 42, 115);
						Zombie::DrawPyroPoisonSparks(&lawn, bounds, smoothTick);
					}
					if (drawDancerSpotlight && IMAGE_SPOTLIGHT)
					{
						lawn.SetColorizeImages(true);
						lawn.SetColor(dancerSpotColor);
						PvzpDrawImageScaledF(&lawn, IMAGE_SPOTLIGHT, z->xVis - 30.0f, z->yVis - 480.0f, 4.0f, 4.0f);
						lawn.SetColorizeImages(false);
					}
					if ((z->stateFlags & ZombieFrozen) != 0)
						DrawReplicaIceTrap(lawn, *z, true);
					if ((z->stateFlags & ZombieButtered) != 0)
						DrawReplicaButter(lawn, *z, reanim);
					drawStorm(true);
				}

			}
			for (const auto& td : bobsledTeams) drawSledPass(td, false);
			for (const auto& lp : liftedPlants)
			{
				DrawPlantPass(lawn, *lp.plant, PlantDrawPass::Main, lp.x, lp.y, lp.hasPot, lp.isPoolTile && !frozenPool,
					roof, has6Rows, smoothTick, isCompressedCob, isBigTime, lp.closestZombieDist, 0);
			}
			if (preparedBossReanim)
			{
				if (row == drawSet.bossParts.backLegRow)
					preparedBossReanim->DrawRenderGroup(&lawn, Zombie::BossBackLegGroup);
				if (row == drawSet.bossParts.frontLegRow)
					preparedBossReanim->DrawRenderGroup(&lawn, Zombie::BossFrontLegGroup);
				if (row == drawSet.bossParts.mainRow)
					preparedBossReanim->DrawRenderGroup(&lawn, RENDER_GROUP_NORMAL);
				if (row == drawSet.bossParts.backArmRow)
				{
					float armOffX = 0.0f;
					float armOffY = 0.0f;
					if (drawSet.boss)
					{
						const int bPhase = bossInfo ? bossInfo->phase : 1;
						const int bRow = bossInfo ? bossInfo->actionRow : (mEnvHud.boss ? static_cast<int>(mEnvHud.boss->action_row) : 0);
						const int bCol = bossInfo ? bossInfo->actionCol : (mEnvHud.boss ? static_cast<int>(mEnvHud.boss->action_col) : 0);
						std::tie(armOffX, armOffY) = ComputeReplicaBossBackArmOffset(drawSet.boss->zombiePhase, bPhase, bRow, bCol);
					}
					preparedBossReanim->mOverlayMatrix.m02 += armOffX;
					preparedBossReanim->mOverlayMatrix.m12 += armOffY;
					preparedBossReanim->DrawRenderGroup(&lawn, Zombie::BossBackArmGroup);
					preparedBossReanim->mOverlayMatrix.m02 -= armOffX;
					preparedBossReanim->mOverlayMatrix.m12 -= armOffY;
				}
			}
			for (auto* sprite : drawSet.rowSprites[row])
				drawCustomSprite(*sprite);
			DrawReplicaParticleBucket(lawn, static_cast<uint8_t>(row), sceneGlowScale > 0.0f);
		}
		if (preparedBossReanim)
		{
			preparedBossReanim->mEnableExtraAdditiveDraw = false;
			preparedBossReanim->mExtraAdditiveColor = Sexy::Color::Black;
		}

		// 1c. Projectiles (native Reanimations & sprites)
		for (const auto& [_, pr] : mProjectiles)
		{
			if (!pr.visible) continue;
			const float op = pr.xVis > 880.0f ? std::clamp((940.0f - pr.xVis) / 60.0f, 0.0f, 1.0f) : 1.0f;
			if (op <= 0.0f) continue;
			Sexy::GLInterface::ScopedOpacity fade(op);
			DrawReplicaProjectile(lawn, pr, smoothTick, op, reduceEffects);
		}

		bool drewCobTarget = false;
		for (auto* sprite : drawSet.foreground)
		{
			if (sprite->asset_hash == SpriteAssetCobTarget)
				drewCobTarget = true;
			drawCustomSprite(*sprite);
		}
		if (!drewCobTarget && mCoopExt.p1_cursor.tool_kind == CURSOR_TYPE_COBCANNON_TARGET && IMAGE_COBCANNON_TARGET)
		{
			const int cx = static_cast<int>(std::lround(Q4ToFloat(mCoopExt.p1_cursor.x_q4))) - 11;
			const int cy = static_cast<int>(std::lround(Q4ToFloat(mCoopExt.p1_cursor.y_q4))) + 7;
			if (cy >= 80)
				lawn.DrawImageCel(IMAGE_COBCANNON_TARGET, cx, cy, 0);
		}

		// 1d. Native World-Layer Transient Effects (SoulBlast, BurnAsh, ElectricChar, Splats)
		for (const auto& ef : mEffects)
		{
			if (ef.kind == 1 || ef.kind == 2)
				continue; // LightningArcs draw via Board::DrawLightningArcs; PeaShockwaves drew in Layer 1 backdrop.
			const float progress = std::clamp(ef.ageSec / std::max(0.01f, ef.durationSec), 0.0f, 1.0f);
			const int alpha = static_cast<int>(std::lround((1.0f - progress) * 255.0f));
			if (alpha <= 0)
				continue;
			if (ef.kind == 3)
			{
				// SoulBlast native purple puff cloud expansion (matches RelaySpectatorView.cpp:3445-3455)
				if (IMAGE_PUFFSHROOM_PUFF1)
				{
					Sexy::Graphics sb(lawn);
					sb.SetColorizeImages(true);
					sb.SetColor(Sexy::Color(192, 108, 255, std::clamp(static_cast<int>(235.0f * (1.0f - progress)), 0, 255)));
					const float scale = 0.8f + 1.8f * progress;
					PvzpDrawImageCelCenterScaledF(&sb, IMAGE_PUFFSHROOM_PUFF1, ef.x, ef.y, 0, scale, scale);
				}
			}
			else if (ef.kind == 6)
			{
				const auto vis = Zombie::ResolveCharredVisual(static_cast<ZombieType>(ef.param), false);
				if (auto* anim = SharedReanimCache().Get(vis.reanimType))
				{
					anim->mOverlayMatrix.LoadIdentity();
					anim->SetPosition(ef.x + vis.offsetX, ef.y + vis.offsetY);
					anim->mAnimTime = progress;
					const Sexy::Rect bounds(static_cast<int>(ef.x + 29.0f), static_cast<int>(ef.y + 2.0f), 42, 115);
					Zombie::DrawElectricChar(&lawn, *anim, bounds, static_cast<unsigned>(ef.ageSec * kTicksPerSec), reduceEffects);
				}
			}
		}

		// Native top-layer particles & IceBlast rings (drawn BEFORE lightmap, bush, HUD & Fog!)
		for (const auto& fx : mSandstorms)
		{
			const auto phase = static_cast<EgyptSandstormSystem::Phase>(fx.param & 3);
			if (phase == EgyptSandstormSystem::FlightActive) continue;
			for (bool front : {false,true})
				EgyptSandstormSystem::DrawLayer(lawn, phase, fx.param >> 5, Q4ToFloat(fx.x_q4), Q4ToFloat(fx.y_q4), front);
		}
		DrawReplicaParticleBucket(lawn, ParticleLayerTop);
		if (!mIceBlasts.empty())
		{
			std::vector<Board::IceBlastEffect> blasts;
			blasts.reserve(mIceBlasts.size());
			for (const auto& ib : mIceBlasts)
			{
				if (ib.timer > 0)
					blasts.push_back(Board::IceBlastEffect{ib.x, ib.y, ib.timer});
			}
			if (!blasts.empty())
				Board::DrawIceBlasts(&lawn, blasts);
		}
	}

	DrawReplicaLightningArcs(lawn, mEffects, smoothTick);

	// Full-pool driftwood sits in the world layer before lighting, bush, weather, fog, lightning darkness, and coin bank.
	if (fullPool && mEnvHud.terrain && !mEnvHud.terrain->driftwood.empty())
	{
		std::vector<Board::DriftwoodVisual> driftwoodVisuals;
		driftwoodVisuals.reserve(mEnvHud.terrain->driftwood.size());
		for (const auto& d : mEnvHud.terrain->driftwood)
		{
			driftwoodVisuals.push_back(Board::DriftwoodVisual{
				Q4ToFloat(d.x_q4), Q4ToFloat(d.y_q4), static_cast<float>(d.angle_q7) / 128.0f,
				static_cast<int>(d.kind), static_cast<int>(d.value)
			});
		}
		Board::DrawDriftwoodVisuals(app, &lawn, driftwoodVisuals, SharedReanimCache().driftwoodArt);
	}

	// The light budget was closed before all projections.
	if (!fullyDark && sceneGlowScale > 0.0f)
	{
		if (useFullLightmap)
			remoteLighting.CompositeLightmapAndGlows(&lawn, scene, lightning, fullyDark, false, 1.0f, effectiveRemoteTheme);
		else
			remoteLighting.DrawAdditiveGlows(&lawn, 1.0f);
	}
	// Widescreen bush overlays world entities before entity health bars, matching RENDER_ITEM_WIDESCREEN_BUSH < RENDER_ITEM_HEALTH_BARS.
	if (bushEnabled)
	{
		mBush.Configure({scene, GAMEMODE_ADVENTURE, mFullPool, snow, effectiveRemoteTheme});
		if (mBush.mVisibilityAlpha <= 0.001f)
			mBush.UpdateVisibility(0.016f, false);
		if (TakePendingBushRustleSound())
			app.PlayFoley(FoleyType::FOLEY_GRASSSTEP);
		mBush.DrawWithAssets(app, SharedReanimCache().bushAssets, &lawn,
			static_cast<float>(lawn.mClipRect.mX + lawn.mClipRect.mWidth) - lawn.mTransX);
	}
	else
	{
		if (mBush.mInitialized || mBush.mVisibilityAlpha > 0.0f || !mBush.mLeaves.empty())
			mBush.Reset();
		mPendingBushRustleSound = false;
	}

	// Shared Entity Attached HUD drawer (Plant & Zombie HP/Armor/Element bars via BattleHud.h).
	// Visibility is checked per entity. Draw the surviving bars after weather and darkness.
	if (hostBoard) hostBoard->UpdatePlantInfoHover(pool, roof);
	const auto drawEntityAttachedHud = [&]() {
		if (showHealth || showElements)
		{

		struct ReplicaPlantCell
		{
			const ReplicaPlant* carrier = nullptr;
			const ReplicaPlant* main = nullptr;
			const ReplicaPlant* pumpkin = nullptr;
		};
		std::array<std::array<ReplicaPlantCell, MAX_GRID_SIZE_X>, MAX_GRID_SIZE_Y> plantCells{};
		for (const auto& [_, p] : mPlants)
		{
			if (p.maxHp <= 0 || !ValidReplicaPlant(p.seedType, p.imitaterType, p.col, p.row)) continue;
			const auto effective = (p.seedType == SEED_IMITATER && p.imitaterType < NUM_SEEDS_IN_CHOOSER)
				? static_cast<SeedType>(p.imitaterType) : static_cast<SeedType>(p.seedType);
			if (effective == SEED_INSTANT_COFFEE) continue;
			if (SolarSageSideTable::Locked(static_cast<SeedType>(p.seedType), static_cast<PlantState>(p.actionTag))) continue;
			auto& cell = plantCells[p.row][p.col];
			if (p.layer == 0 || effective == SEED_FLOWERPOT || effective == SEED_LILYPAD) { if (!cell.carrier) cell.carrier = &p; }
			else if (p.layer == 2 || effective == SEED_PUMPKINSHELL) { if (!cell.pumpkin) cell.pumpkin = &p; }
			else { if (!cell.main) cell.main = &p; }
		}

		const bool alwaysShowFull = app.mClientSettings.mAlwaysShowFullHpBars;
		const bool accel = app.Is3DAccelerated();
		const int hudDarkAlpha = lightning ? darkAlpha : 0;
		for (int row = 0; row < maxRows; ++row)
		{
			for (int col = 0; col < MAX_GRID_SIZE_X; ++col)
			{
				const auto& cell = plantCells[row][col];
				if (!cell.carrier && !cell.main && !cell.pumpkin) continue;
				if (IsCellOccluded(col, row, pool, roof, accel, hudDarkAlpha, lights, fog)) continue;

				BattleHud::PlantCellTrackConfig cfg{};
				if (cell.carrier) cfg.carrier = {cell.carrier->hp, cell.carrier->maxHp, cell.carrier->armor, cell.carrier->maxArmor, true};
				if (cell.pumpkin) cfg.pumpkin = {cell.pumpkin->hp, cell.pumpkin->maxHp, cell.pumpkin->armor, cell.pumpkin->maxArmor, true};
				if (cell.main)
				{
					cfg.main = {cell.main->hp, cell.main->maxHp, cell.main->armor, cell.main->maxArmor, true};
					cfg.mainIsBonkChoy = cell.main->seedType == SEED_BONKCHOY;
				}

				const bool allFull = cfg.carrier.IsFull() && cfg.main.IsFull() && cfg.pumpkin.IsFull();

				std::array<BattleHud::ElementReadout, 2> elems{};
				int elemCount = 0;
				auto addElem = [&](const ReplicaPlant* p) {
					if (!p || elemCount >= 2 || p->elemType == 0 || p->elemGaugeBp == 0) return;
					const auto type = static_cast<ElementType>(p->elemType);
					if (type == ElementType::Ice && IsFireElementPlant(static_cast<SeedType>(p->seedType))) return;
					if (elemCount == 1 && elems[0].type == type) return;
					const float ratio = std::clamp(static_cast<float>(p->elemGaugeBp) / 10000.0f, 0.0f, 1.0f);
					elems[elemCount++] = {type, ratio, std::clamp(static_cast<int>(std::lround(ratio * 100.0f)), 1, 100), 0};
				};
				addElem(cell.pumpkin);
				addElem(cell.main);
				addElem(cell.carrier);

				if (!alwaysShowFull && allFull && elemCount == 0 &&
					!PlantStatusView::IsCellRevealed(hostBoard ? static_cast<const void*>(hostBoard) :
						static_cast<const void*>(app.mCoopStageWidget.get()), row, col)) continue;

				std::array<BattleHud::PlantTrack, 6> tracks{};
				const int trackCount = BattleHud::BuildPlantCellTracks(cfg, tracks);
				if (trackCount <= 0) continue;

				const int centerX = LAWN_XMIN + col * LAWN_TILE_WIDTH + (cell.main && cell.main->seedType == SEED_COBCANNON ? 80 : 40);
				const int anchorY = LawnEnvironment::GridDrawY(col, row, pool, roof) + 74;
				const auto trackSpan = std::span<const BattleHud::PlantTrack>(tracks.data(), static_cast<size_t>(trackCount));
				const Sexy::Rect frame = BattleHud::ComputePlantCellFrameRect(centerX, anchorY, trackSpan);

				if (showHealth)
					BattleHud::DrawPlantCellTracks(&lawn, frame, trackSpan);
				if (showElements && elemCount > 0)
					BattleHud::DrawDualElementBar(&lawn, frame.mX, frame.mY, frame.mWidth - 2,
						std::span<const BattleHud::ElementReadout>(elems.data(), static_cast<size_t>(elemCount)));
			}
		}

		// Zombie HP + Armor + Element bars (strictly suppressed in bush, right-edge fade, lightning dark zone, and fog!)
		for (const auto& [_, z] : mZombies)
		{
			if (ShouldSuppressZombieHud(z, bushEnabled, bushlessWide, hudDarkAlpha, lights, fog, accel))
				continue;

			const bool isLarge = z.kind == ZOMBIE_GARGANTUAR || z.kind == ZOMBIE_REDEYE_GARGANTUAR ||
				z.kind == ZOMBIE_ZAMBONI || z.kind == ZOMBIE_CATAPULT;
			const bool prototype = z.kind == ZOMBIE_PUPPETEER || z.kind == ZOMBIE_PUPPET;
			auto* rig = z.kind == ZOMBIE_PUPPETEER ? SharedReanimCache().Get(z.BodyType()) : nullptr;
			const auto layout = prototype ? PuppeteerVisuals::Layout(z.xVis, z.yVis, z.altitude,
				rig && rig->TrackExists("anchor_shoulder")) : Sexy::Rect{};
			const int innerW = prototype ? layout.mWidth - 2 : (isLarge ? 48 : 44);
			const int frameW = innerW + 2;

			std::array<float, 2> t1Ratios{};
			int t1Count = 0;
			if (z.helmMaxHp > 0 && z.helmHp > 0)
				t1Ratios[t1Count++] = static_cast<float>(z.helmHp) / static_cast<float>(z.helmMaxHp);
			if (z.extraHelmMaxHp > 0 && z.extraHelmHp > 0)
				t1Ratios[t1Count++] = static_cast<float>(z.extraHelmHp) / static_cast<float>(z.extraHelmMaxHp);
			const bool hasT2 = z.shieldMaxHp > 0 && z.shieldHp > 0;

			int trackCount = 1;
			int sumTrackH = 4;
			if (t1Count > 0) { ++trackCount; sumTrackH += 3; }
			if (hasT2) { ++trackCount; sumTrackH += 3; }

			const int frameH = prototype ? layout.mHeight : sumTrackH + (trackCount - 1) + 2;
			const int centerX = prototype ? layout.mX + frameW / 2 : static_cast<int>(z.xVis) + 44;
			const int frameX = centerX - frameW / 2;
			const int frameY = prototype ? layout.mY : z.ComputeHpBarBottomY() - frameH;
			const int frameBottomY = frameY + frameH;

			const auto hud = PuppeteerVisuals::Layers(prototype, showHealth, showElements);
			if (hud.prototypeHealth)
				PuppeteerVisuals::DrawHealth(lawn, layout, float(z.bodyHp) / z.bodyMaxHp,
					z.kind == ZOMBIE_PUPPETEER && (z.stateFlags & ZombieHasObject));
			else if (hud.standardHealth)
			{
				BattleHud::DrawBeveledRect(&lawn, frameX, frameY, frameW, frameH, 1, BattleHud::COLOR_HUD_FRAME);
				const int innerX = frameX + 1;
				int cursorY = frameY + 1;
				if (hasT2)
				{
					BattleHud::DrawHBarFill(&lawn, innerX, cursorY, innerW, 3,
						static_cast<float>(z.shieldHp) / static_cast<float>(z.shieldMaxHp), ReplicaZombieShieldColor());
					cursorY += 4;
				}
				if (t1Count > 0)
				{
					BattleHud::DrawHelmetSegments(&lawn, innerX, cursorY, innerW, std::span(t1Ratios).first(static_cast<size_t>(t1Count)));
					cursorY += 4;
				}
				BattleHud::DrawHBarFill(&lawn, innerX, cursorY, innerW, 4,
					static_cast<float>(z.bodyHp) / static_cast<float>(z.bodyMaxHp), ReplicaZombieHpColor());
			}

			int topSlotY = frameY;
			if (hud.elements)
			{
				std::array<BattleHud::ElementReadout, 2> zElems{};
				int zElemCount = 0;
				auto addZElem = [&](uint8_t typeVal, uint16_t bp) {
					if (zElemCount >= 2 || typeVal == 0 || bp == 0) return;
					const auto type = static_cast<ElementType>(typeVal);
					if (zElemCount == 1 && zElems[0].type == type) return;
					const float ratio = std::clamp(static_cast<float>(bp) / 10000.0f, 0.0f, 1.0f);
					zElems[zElemCount++] = {type, ratio, std::clamp(static_cast<int>(std::lround(ratio * 100.0f)), 1, 100), 0};
				};
				addZElem(z.slot0Type, z.slot0Bp);
				addZElem(z.slot1Type, z.slot1Bp);
				if (zElemCount > 0)
				{
					topSlotY = BattleHud::DrawDualElementBar(&lawn, frameX, frameY, innerW,
						std::span<const BattleHud::ElementReadout>(zElems.data(), static_cast<size_t>(zElemCount)));
				}
				if (z.deathMarks)
					ZombieStatusMeter::DrawDeathMark(lawn, centerX, topSlotY - 12, z.deathMarks);
				if (z.stateFlags & ZombieShocked)
					ZombieStatusMeter::DrawShockIcon(lawn, frameX + frameW + 3, frameBottomY - 8);
			}
		}
		} // if (showHealth || showElements)

		// Zombie CC Immunity overlays & floating popups render even when HP/Element bars are toggled off (mirrors Board.cpp).
		if (!mCcStates.empty() || !mCcPopups.empty())
		{
			const bool accel = app.Is3DAccelerated();
			const int hudDarkAlpha = lightning ? darkAlpha : 0;
			for (const auto& [zid, cs] : mCcStates)
			{
				const auto zit = mZombies.find(zid);
				if (zit == mZombies.end())
					continue;
				const auto& z = zit->second;
				if (z.kind == ZOMBIE_BOSS || z.dying || (z.stateFlags & ZombieCharmed) != 0)
					continue;
				if (ShouldSuppressZombieHud(z, bushEnabled, bushlessWide, hudDarkAlpha, lights, fog, accel))
					continue;

				const bool isLarge = z.kind == ZOMBIE_GARGANTUAR || z.kind == ZOMBIE_REDEYE_GARGANTUAR ||
					z.kind == ZOMBIE_ZAMBONI || z.kind == ZOMBIE_CATAPULT;
				const int frameW = (isLarge ? 48 : 44) + 2;
				const int centerX = static_cast<int>(z.xVis) + 44;
				const int frameX = centerX - frameW / 2;
				const int frameBottomY = z.ComputeHpBarBottomY();
				int shieldCx = centerX;
				int shieldCy = frameBottomY - 10;
				if (showHealth)
				{
					shieldCx = frameX - 11;
					shieldCy = frameBottomY - 6;
				}
				else if (showElements && ((z.slot0Type != 0 && z.slot0Bp > 0) || (z.slot1Type != 0 && z.slot1Bp > 0)))
				{
					const bool hasT1 = (z.helmMaxHp > 0 && z.helmHp > 0) || (z.extraHelmMaxHp > 0 && z.extraHelmHp > 0);
					const bool hasT2 = z.shieldMaxHp > 0 && z.shieldHp > 0;
					const int trackCount = 1 + (hasT1 ? 1 : 0) + (hasT2 ? 1 : 0);
					const int sumTrackH = 4 + (hasT1 ? 3 : 0) + (hasT2 ? 3 : 0);
					const int frameH = sumTrackH + (trackCount - 1) + 2;
					const int frameY = frameBottomY - frameH;
					shieldCx = frameX - 11;
					shieldCy = frameY - 5;
				}
				const float burstCx = z.xVis + 44.0f;
				const float burstCy = z.yVis - z.altitude + 55.0f;

				ZombieCcImmunitySideTable::VisualState vis{};
				vis.triggerBurstTicks = cs.triggerBurstTicks;
				vis.activeImmune = cs.mode == BoardTransientCcModeImmune && cs.immuneTicks > 0.0f;
				vis.immuneTicks = cs.immuneTicks;
				vis.immuneDurationTicks = cs.immuneDurationTicks;
				vis.warning = cs.mode == BoardTransientCcModeWarning && cs.warningRatio > 0.0f;
				vis.warningRatio = cs.warningRatio;
				ZombieCcImmunitySideTable::DrawOverlayVisual(
					&lawn, vis, shieldCx, shieldCy, burstCx, burstCy, smoothTick, reduceEffects);
			}
			for (const auto& pop : mCcPopups)
			{
				bool occluded = false;
				float bx = pop.x;
				float by = pop.y + 40.0f;
				if (pop.zombieId != 0)
				{
					if (const auto zit = mZombies.find(pop.zombieId); zit != mZombies.end())
					{
						const auto& z = zit->second;
						if (ComputeRightEdgeOpacity(z.xVis, z.spawnFadeTicks, bushlessWide) < (180.0f / 255.0f))
							occluded = true;
						if (!occluded && bushEnabled && z.xVis > WidescreenBush::kHudSuppressX)
							occluded = true;
						bx = z.xVis + 44.0f;
						by = z.yVis - z.altitude + 55.0f;
					}
				}
				if (!occluded && fog && IsPointInFog(bx, by, accel))
					occluded = true;
				if (!occluded && hudDarkAlpha > 0 && IsPointInLightningDarkness(bx, by, hudDarkAlpha, lights))
					occluded = true;
				if (occluded)
					continue;
				ZombieCcImmunitySideTable::DrawPopupVisual(&lawn, app, ZombieCcImmunitySideTable::PopupVisual{
					pop.x, pop.y, pop.ageTicks, pop.maxTicks, pop.isTrigger
				});
			}
		}

		if (hostBoard)
		{
			hostBoard->DrawPlantInfoHint(&lawn);
		}
	};

	const auto replicaAirVis = SyncedWeatherVisual();
	const int airDrawPhase = snowfall.phase ? snowfall.phase : static_cast<int>(smoothTick % 36000u);
	const int airDrawFade = snowfall.fade ? snowfall.fade : static_cast<int>(mWeatherAnim.lastActiveSnowFade);
	const bool acidDomeActive = climate == Weather::Kind::AcidRain &&
		(!mWeatherAnim.hasSample || static_cast<WeatherOverlaySystem::Phase>(mWeatherAnim.phase) == WeatherOverlaySystem::Phase::Active);
	if (acidDomeActive)
		for (const auto& [_, p] : mPlants)
			if (p.seedType == SEED_UMBRELLA && p.hp > 0 && !(p.visualFlags & PlantVisualSquished) &&
				!(p.elemType == static_cast<uint8_t>(ElementType::Ice) && p.elemGaugeBp == ZombieElementComponent::FullGauge) &&
				ValidReplicaPlant(p.seedType, p.imitaterType, p.col, p.row))
				Weather::Dome(app, &lawn, LAWN_XMIN + p.col * LAWN_TILE_WIDTH, LawnEnvironment::GridDrawY(p.col, p.row, pool, roof), static_cast<int>(smoothTick % 36000u));
	if (replicaAirVis.density > 0.005f)
		Weather::Air(app, &lawn, climate, airDrawPhase, airDrawFade, replicaAirVis, subTick);
	if (snow && !Weather::Snow(climate))
		LawnEnvironment::DrawSnowfall(&lawn, snowfall);

	// Draw attached entity HUD above weather particles and below fog / lightning darkness, matching Board.cpp.
	drawEntityAttachedHud();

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
			static_cast<int>(smoothTick % LawnEnvironment::FogPeriod)}, grid, looks, app.Is3DAccelerated());
	}
	DrawReplicaParticleBucket(lawn, ParticleLayerAboveFog);
	if (lightning)
	{
		LawnEnvironment::DrawLightning(&lawn, darkAlpha, lights);
	}
	// Draw ALL Coin entities (sun, money, dropped cards, presents, chocolate) strictly above Fog and Lightning darkness,
	// and strictly below Layer 3 Control HUD / TOP_UI / modals (uncollected first, collecting on top).
	const auto isCollectingLoot = [](const ReplicaLoot& loot) {
		return !loot.samples.empty() && (loot.samples.front().second.flags & LootCollecting) != 0;
	};
	for (const auto& [_, loot] : mLoot)
		if (!isCollectingLoot(loot)) DrawLoot(lawn, app, loot);
	for (const auto& [_, loot] : mLoot)
		if (isCollectingLoot(loot)) DrawLoot(lawn, app, loot);

	// Layer 3: Full-brightness Control HUD (SeedBank, Shovel/Glove, Wave Progress, Zomboss Vertical HP Bar)
	if (!mCoopMode && mEnvHud.core && (!app.mRelay || !app.mRelay->IsSpectatingCoopDualHud()))
	{
		const auto& core = *mEnvHud.core;
		if (mEnvHud.slots)
		{
			Sexy::Graphics top(*graphics);
			top.SetLinearBlend(true);
			const uint8_t seatTrophyTier = SeedTrophyFrameStyle::ResolveSeatTrophyTier(app, static_cast<int>(mSeatIndex) + 1);
			SeedBank bank;
			bank.Draw(&top, &mEnvHud, smoothTick, seatTrophyTier);
			const auto& slots = *mEnvHud.slots;
			if (slots.tools & HudShovel)
			{
				const auto shovel = Board::SoloShovelRect(app, slots.slot_count);
				const auto glove = (slots.tools & HudGlove) ? Board::SoloGloveRect(shovel) : Sexy::Rect();
				Board::DrawShovel(&top, app, shovel, glove, (slots.tools & HudShovelHeld) != 0,
					(slots.tools & HudGloveHeld) != 0, slots.glove_cd_ms / 10, nullptr, seatTrophyTier);
			}
		}
		if (core.total_waves && core.total_waves <= MAX_ZOMBIE_WAVES)
			Board::DrawProgressMeter(&hud, app, core.wave, core.total_waves, core.progress, core.waves_per_flag, core.flag_raise);
	}

	if (bossInfo && !hostBoard && !mCoopMode)
	{
		std::array<BattleHud::ElementReadout, 2> bossElems{};
		const int bossElemCount = ReadBossElements(bossElems);
		const bool canHoverBoss = app.mActive && app.mWidgetManager && app.mWidgetManager->mMouseIn &&
			!app.HasVisibleDialog() && !Chat::IsOpen();
		const Sexy::Point bossMouse = canHoverBoss
			? Sexy::Point(app.mWidgetManager->mLastMouseX, app.mWidgetManager->mLastMouseY)
			: Sexy::Point(-1, -1);
		Board::DrawRelayZombossUI(&hud, *bossInfo, nullptr, canHoverBoss ? &bossMouse : nullptr, nullptr,
			std::span<const BattleHud::ElementReadout>(bossElems.data(), static_cast<size_t>(bossElemCount)));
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
	const int prevDesired = mDesiredSeat1Based;
	const int nextDesired = std::clamp(seat1Based, 0, 4);
	if (prevDesired >= 1 && prevDesired <= 4)
	{
		mSeatReplicas[static_cast<size_t>(prevDesired - 1)].ResetBushState();
		mSeatReplicas[static_cast<size_t>(prevDesired - 1)].ClearTransientVisualsOnSeatSwitch();
	}
	if (nextDesired >= 1 && nextDesired <= 4)
	{
		mSeatReplicas[static_cast<size_t>(nextDesired - 1)].ResetBushState();
		mSeatReplicas[static_cast<size_t>(nextDesired - 1)].ClearTransientVisualsOnSeatSwitch();
	}
	mDesiredSeat1Based = nextDesired;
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
			std::ranges::none_of(rw.Effects(), [](const TransientEffect& e) { return e.kind == 2; });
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
