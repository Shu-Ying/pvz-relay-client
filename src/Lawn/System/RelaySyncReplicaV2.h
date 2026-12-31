#pragma once

#include "RelaySyncV2.h"
#include "MapThemeManager.h"
#include "PlantStatusView.h"
#include "RelayClient.h"
#include "RelayCoopFrameMath.h"
#include "WidescreenBush.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

class Board;
class Reanimation;
enum ReanimationType : uint32_t;
enum ParticleEffect : int32_t;
class PvzpParticleHolder;
class PvzpParticleSystem;
class LawnApp;
enum BackgroundType : int32_t;
struct ZombieHelmVisual;

namespace BattleHud { struct ElementReadout; }
namespace LawnEnvironment { struct LightSource; }
namespace WeatherOverlaySystem { enum class Kind : uint8_t; enum class Phase : uint8_t; struct HudPhaseInfo; struct TransitionVisual; }
namespace Sexy { class Graphics; class Color; }

namespace RelaySyncV2
{

// Dual-mode adaptive soft-rate playback clock (supports 60 / 120 / 144+ Hz displays).
class PlaybackClockV2
{
public:
	void Reset(bool coopMode = false);
	void SetCoopMode(bool coopMode);
	void OnAuthoritativeFrame(uint32_t boardTick, uint64_t arrivalMs);
	// Advances render tick by wall-clock dtSec; outputs current renderTick and coastMs.
	void Advance(float dtSec, uint64_t nowMs);

	double RenderTick() const { return mRenderTick; }
	uint32_t LatestAuthTick() const { return mLatestAuthTick; }
	float CoastMs() const { return mCoastMs; }
	float CurrentRate() const { return mCurrentRate; }
	double TargetDelayMs() const { return mTargetDelayMs; }
	double EwmaIntervalMs() const { return mEwmaIntervalMs; }
	bool HasClock() const { return mInitialized; }

private:
	bool mCoopMode = false;
	bool mInitialized = false;
	uint32_t mLatestAuthTick = 0;
	uint64_t mLastArrivalMs = 0;
	double mEwmaIntervalMs = 50.0;
	double mEwmaJitterMs = 4.0;
	double mTargetDelayMs = 110.0;
	double mRenderTick = 0.0;
	float mCoastMs = 0.0f;
	float mCurrentRate = 1.0f;
};

struct ReplicaAnimation
{
	AnimClip clip{};
	float phase = 0.0f, phaseError = 0.0f;
	float blendLeft = 0.0f, previousPhase = 0.0f;
	uint16_t previousStart = 0, previousCount = 0;
	uint8_t previousLoop = 0, blendDuration = 0;
	void Set(const AnimClip& sample, bool forceSnap = false);
	void Advance(float seconds);
	bool Apply(Reanimation& anim) const;
};

struct ReplicaPlant
{
	uint16_t id = 0;
	uint8_t row = 0, col = 0, layer = 0;
	uint8_t seedType = 0, imitaterType = 255, starAndFlags = 0;
	int32_t hp = 0, maxHp = 0;
	uint16_t armor = 0, maxArmor = 0;
	uint8_t actionTag = 0;
	uint8_t visualFlags = 0;
	float eatenFlashTicks = 0.0f;
	uint8_t elemType = 0;
	uint16_t elemGaugeBp = 0;
	float rollX = 0.0f, rollY = 0.0f;
	float prevRollX = 0.0f, prevRollY = 0.0f;
	float targetRollX = 0.0f, targetRollY = 0.0f;
	float rollLerp = 1.0f;
	bool hasRollPos = false;
	bool wasAsleep = false;
	float wakeBounceTicks = 0.0f;
	std::array<ReplicaAnimation, 4> animations{};
	std::vector<std::pair<uint32_t, PlantClips>> pendingClips;
	void SetClips(const PlantClips& clips);
	bool IsLiftedDrawLayer() const;
};

struct ReplicaZombie
{
	uint16_t id = 0;
	uint8_t kind = 0, row = 0;
	float xAuth = 0.0f, yAuth = 0.0f;
	float vx = 0.0f; // px per 100Hz tick
	float altitude = 0.0f; // smoothed visual altitude (altAuth + errAlt); negative when submerged/rising
	float altAuth = 0.0f;
	float altSample = 0.0f; // latest authoritative altitude sample from encoder
	float errAlt = 0.0f;
	float vz = 0.0f; // px per 100Hz tick
	uint32_t lastAltTick = 0;
	// Decoupled visual residual: xVis = xAuth + errX, yVis = yAuth + errY
	float errX = 0.0f, errY = 0.0f;
	float xVis = 0.0f, yVis = 0.0f;
	float prevXVis = 0.0f;
	uint8_t lastPosMode = 0; // 0=Walk, 1=Knockback, 2=Snap
	uint16_t stateFlags = 0;
	uint8_t charmOwnerSeat = 0;
	uint8_t helmType = 0, extraHelmType = 0, shieldType = 0;
	int32_t bodyHp = 0, bodyMaxHp = 0;
	uint16_t helmHp = 0, helmMaxHp = 0;
	uint16_t extraHelmHp = 0, extraHelmMaxHp = 0;
	uint16_t shieldHp = 0, shieldMaxHp = 0;
	uint8_t slot0Type = 0, slot1Type = 0, deathMarks = 0;
	uint16_t slot0Bp = 0, slot1Bp = 0;
	std::vector<uint8_t> trackBitmap;
	std::map<uint8_t, int8_t> nonZeroTracks;
	float spawnFadeTicks = 35.0f; // 0..35 fade-in for right-edge spawns on bushless wide maps
	ReplicaAnimation animation{};
	bool dying = false;
	bool noShadow = false;
	bool electricCharred = false;
	uint8_t zombiePhase = 0;
	uint8_t visualFlags = 0;
	float electricCharAgeTicks = 0.0f;
	float moweredAgeTicks = 0.0f;
	float bounceSpinTicks = 0.0f;
	float bobsledCrashTicks = 0.0f;
	float corpseFadeTicks = -1.0f;
	float hitFlashTicks = 0.0f;
	float shieldFlashTicks = 0.0f;
	float shieldRecoilTicks = 0.0f;
	bool settling = false;
	bool ColdTint() const { return (stateFlags & ZombieColdTint) != 0; }
	bool RegularWalk() const { return !settling && lastPosMode == 0 && vx != 0 && !(stateFlags & (ZombieFreeMotion | ZombieEating | ZombieHardCC)); }
	ReanimationType BodyType() const;
	bool TorchLit(const Reanimation* body) const;
	bool IsFacingRight(Reanimation* body = nullptr) const;
	float ReanimScale() const;
	void ApplyReanimTransform(Reanimation& body, bool facingRight) const;
	bool HasShadow() const;
	float ComputeShadowY() const;
	int ComputeHpBarBottomY() const;
	std::optional<float> ComputePoolClipBottom(bool waterway) const;
	std::optional<float> ComputeGroundClipBottom(bool waterway) const;
	ZombieHelmVisual BuildHelmVisual() const;
	bool clampedByPlantWall = false;
	bool lightSnapReset = false;
};

struct ReplicaProjectile
{
	uint16_t id = 0;
	uint8_t kind = 0, row = 0, motionType = 0;
	uint16_t visualFlags = 0;
	float spawnX = 0.0f, spawnY = 0.0f, spawnZ = 0.0f;
	float vx = 0.0f, vy = 0.0f, vz = 0.0f;
	uint32_t refTick = 0, spawnTick = 0;
	float accZ = 0, shadowY = 0;
	bool visible = false;
	uint16_t targetZombieId = 0;
	float xVis = 0.0f, yVis = 0.0f, zVis = 0.0f;
	float curX = 0.0f, curY = 0.0f;
	float curVx = 0.0f, curVy = 0.0f, curVz = 0.0f;
	float residualX = 0.0f, residualY = 0.0f;
	float rotation = 0.0f, rotationSpeed = 0.0f;
	float ageTicks = 0.0f, stepRemainder = 0.0f, homingSpeedScale = 1.0f;
	bool simInitialized = false;
	bool pendingImpactHold = false;
	float holdElapsedMs = 0.0f;
	float holdX = 0.0f;
	uint16_t holdTargetId = 0;
	float releaseErrX = 0.0f;
	std::vector<uint16_t> releasedTargets;
	bool AllowsHold() const { return (visualFlags & ProjAllowHold) != 0; }
};

struct ReplicaLoot
{
	std::vector<std::pair<uint32_t, LootItem>> samples;
	uint32_t goneTick = 0;
	float xVis = 0, yVis = 0, scale = 1, age = 0, alpha = 255;
	bool visible = false;
	ReanimationType AnimationType() const;
	void Sample(double tick);
};

struct ReplicaGridItem
{
	uint16_t id = 0;
	uint8_t kind = 0, row = 0, col = 0;
	uint16_t hp = 0, aux = 0;
	uint32_t sinkStartTick = 0;
	uint32_t authTick = 0;
};

struct ReplicaVaseDropEval
{
	float smoothCounter = 0.0f;
	float altitude = 0.0f;
	bool descending = false;
	float animTime = 0.0f;
};
ReplicaVaseDropEval ComputeReplicaVaseDropVisual(uint16_t hp, uint32_t authTick, double renderTickF, int carrierFrameCount) noexcept;
float ComputeSpritePhase(const CustomSpriteEntry& sprite, float frameValue, int frameStart, int frameCount) noexcept;
float InterpolateSpriteFrameValue(float prevFrame, float targetFrame, float lerp, uint8_t flags) noexcept;
std::pair<float, float> ComputeReplicaBossBackArmOffset(uint8_t zombiePhase, int bossPhase, int actionRow, int actionCol) noexcept;

struct TransientEffect
{
	uint8_t kind = 0; // 1=LightningArc, 2=PeaShockwave, 3=SoulBlast, 4=ImpactSplat, 5=BurnAsh, 6=ElectricChar
	uint16_t sourceId = 0;
	float x = 0.0f, y = 0.0f, x2 = 0.0f, y2 = 0.0f;
	float radius = 0.0f;
	uint16_t param = 0;
	std::vector<uint16_t> targets;
	float ageSec = 0.0f;
	float durationSec = 0.35f;
};

struct ReplicaAudioCue
{
	uint32_t eventId = 0;
	uint8_t soundId = 0;
};

struct ReplicaCcState
{
	uint8_t mode = 0; // BoardTransientCcModeWarning / Immune / BurstOnly
	float immuneTicks = 0.0f;
	float immuneDurationTicks = 0.0f;
	float triggerBurstTicks = 0.0f;
	float warningRatio = 0.0f;
};

struct ReplicaCcPopup
{
	uint16_t zombieId = 0;
	float x = 0.0f;
	float y = 0.0f;
	float ageTicks = 0.0f;
	float maxTicks = 70.0f;
	bool isTrigger = false;
};

struct ReplicaStats
{
	uint32_t framesApplied = 0;
	uint32_t iframesApplied = 0;
	uint32_t pframesApplied = 0;
	uint32_t silentFastForwardFrames = 0;
	uint32_t historyAudioSkipped = 0;
	uint32_t outOfOrderBuffered = 0;
	uint32_t nacksRequested = 0;
	uint32_t droppedFrames = 0;
};

using WireBatch = std::vector<std::vector<uint8_t>>;
uint32_t CatchupTargetTick(const WireBatch& packets, uint8_t seat);

enum class PlantDrawPass : uint8_t
{
	Carrier = 0,      // FlowerPot / LilyPad (RENDER_GROUP_NORMAL)
	PumpkinBack = 1,  // Pumpkin back shell (RenderGroup 1)
	Main = 2,         // Main plant body + heads (RENDER_GROUP_NORMAL)
	PumpkinFront = 3, // Pumpkin front carved shell (RENDER_GROUP_NORMAL)
};

struct PlantDrawOp
{
	const ReplicaPlant* plant = nullptr;
	PlantDrawPass pass = PlantDrawPass::Main;
};

struct ReplicaDrawSet
{
	struct BossDrawParts
	{
		int backLegRow = 1;
		int frontLegRow = 3;
		int mainRow = 4;
		int backArmRow = 4;
	};
	std::array<std::vector<const ReplicaGridItem*>, 6> grid;
	std::array<std::vector<const ReplicaZombie*>, 6> zombies;
	std::array<std::vector<const CustomSpriteEntry*>, 6> rowSprites;
	std::vector<const CustomSpriteEntry*> ground, foreground;
	const ReplicaZombie* boss = nullptr;
	BossDrawParts bossParts{};
	const CustomSpriteEntry* bossPose = nullptr;
	static bool IsStaticCustomSprite(uint32_t assetHash);
	static bool IsPlaceholder(const CustomSpriteEntry& sprite);
};

// Single-seat authoritative replica + local smooth simulation & renderer.
class ReplicaWorld
{
public:
	static constexpr size_t ReorderWindowSize = 4;
	static constexpr uint64_t ReorderGapNackMs = 60;
	static constexpr uint64_t NackCooldownMs = 250;
	static constexpr uint32_t SilentFastForwardThresholdTicks = 15; // 150 ms
	static constexpr float PendingImpactMaxHoldMs = 120.0f;
	static constexpr float PendingImpactMatchPx = 24.0f;
	static constexpr size_t MaxReplicaParticleSystems = 192;

	ReplicaWorld();
	~ReplicaWorld();
	ReplicaWorld(ReplicaWorld&&) noexcept;
	ReplicaWorld& operator=(ReplicaWorld&&) noexcept;

	void Reset(uint8_t seatIndex = 0, bool coopMode = false);
	void ClearTransientVisualsOnSeatSwitch();
	void SetCoopMode(bool coopMode);

	// Ingest a raw wire packet (single frame or SyncBundle). Supports multi-bundle catchup,
	// 4-frame LAN UDP micro-reordering, and 150 ms Silent Fast-Forward audio/FX gating.
	bool IngestWirePacket(std::span<const uint8_t> wire, uint64_t nowMs, bool isLanUdp = false, uint32_t catchupTarget = 0);

	// Advance local high-refresh simulation (60 / 120 / 144+ Hz) with zombie 5-regime residual
	// smoothing, coasting plant soft-collision wall, and projectile absolute-time + PendingImpactHold.
	void StepSimulation(float dtSec, uint64_t nowMs);

	// Returns pending SYNC_NACK if a LAN/stream gap persisted > 60 ms (respects 250 ms cooldown).
	bool TakePendingNack(uint64_t nowMs, SyncNackV2& outNack);

	// Render the replica world in strict 4-layer Z-order with local 2D Lightmap FBO derivation,
	// widescreen bush + 35-tick fade-in, BurnAsh / ElectricChar, and Lightning Reed arcs.
	void Draw(LawnApp& app, Sexy::Graphics* g, bool showHealth, bool showElements, Board* hostBoard = nullptr);

	static bool IsBushEnabledScene(BackgroundType bg, bool fullPool = false, uint8_t mapTheme = 0);
	MapTheme EffectiveRemoteMapTheme() const;
	void SetFullPool(bool fullPool);
	void ResetBushState();
	std::vector<LawnEnvironment::LightSource> BuildLightningLightSources(bool pool, bool roof) const;
	bool IsPointInLightningDarkness(float x, float y, int darkAlpha, std::span<const LawnEnvironment::LightSource> lights) const;
	bool IsPointInFog(float x, float y, bool accelerated) const;
	bool IsCellOccluded(int col, int row, bool pool, bool roof, bool accelerated,
		int darkAlpha, std::span<const LawnEnvironment::LightSource> lights, bool fogEnabled) const;
	bool IsCellOccluded(int col, int row, bool accelerated) const;
	bool ShouldSuppressZombieHud(const ReplicaZombie& z, bool bushEnabled, bool bushlessWide,
		int darkAlpha = 0, std::span<const LawnEnvironment::LightSource> lights = {},
		bool fogEnabled = false, bool accelerated = true) const;
	void BuildTilePlantDrawOrder(uint8_t row, uint8_t col, std::vector<PlantDrawOp>& outOps) const;
	std::optional<RelayClient::StageInfo::BossInfo> ResolveBossInfo(const LawnApp* app = nullptr) const;
	int ReadBossElements(std::array<BattleHud::ElementReadout, 2>& out) const;
	const WidescreenBush::BushController& BushState() const { return mBush; }
	bool TakePendingBushRustleSound();

	ReplicaDrawSet BuildDrawSet() const;
	bool IsZombieHardCC(const ReplicaZombie& z) const;

	// Synthesize single-tile multi-layer [i] PlantStatusView entries directly from replica state.
	void BuildPlantStatusEntries(std::vector<PlantStatusView::PlantEntry>& outEntries) const;

	// Copy the authoritative hotspot set for the last applied frame.
	void BuildCoopHotspots(std::vector<RelayCoopFrame::HotspotEntry>& outHotspots) const;

	// Drain newly triggered live audio cues (historical >150ms cues already suppressed).
	void DrainAudioCues(std::vector<ReplicaAudioCue>& outCues);

	bool HasValidState() const { return mHasAnchor; }
	bool HasFreshFrame(uint64_t nowMs, uint64_t maxAgeMs = 1000) const
	{
		return mHasAnchor && mLastFrameReceivedMs > 0 && nowMs >= mLastFrameReceivedMs &&
			(nowMs - mLastFrameReceivedMs) <= maxAgeMs;
	}
	uint8_t SeatIndex() const { return mSeatIndex; }
	uint16_t EpochId() const { return mEpochId; }
	uint32_t LastSeq() const { return mLastSeq; }
	uint32_t LastBoardTick() const { return mLastBoardTick; }
	double SmoothRenderTickF() const { return mClock.HasClock() ? std::max(0.0, mClock.RenderTick()) : static_cast<double>(mLastBoardTick); }
	uint32_t SmoothRenderTick() const { return static_cast<uint32_t>(std::floor(SmoothRenderTickF())); }
	uint64_t LastFrameReceivedMs() const { return mLastFrameReceivedMs; }
	BackgroundType SceneBackground() const;
	std::optional<WeatherOverlaySystem::Kind> SyncedWeather() const;
	bool SyncedFrozenPool() const;
	std::optional<WeatherOverlaySystem::HudPhaseInfo> SyncedWeatherInfo() const;
	WeatherOverlaySystem::TransitionVisual SyncedWeatherVisual() const;
	uint8_t MowerMask() const { return mMowerMask; }
	const EnvHudSection& EnvHud() const { return mEnvHud; }
	const CoopExtSection& CoopExt() const { return mCoopExt; }
	const PlaybackClockV2& Clock() const { return mClock; }
	const ReplicaStats& Stats() const { return mStats; }

	const std::unordered_map<uint16_t, ReplicaPlant>& Plants() const { return mPlants; }
	const std::unordered_map<uint16_t, ReplicaZombie>& Zombies() const { return mZombies; }
	const std::unordered_map<uint16_t, ReplicaProjectile>& Projectiles() const { return mProjectiles; }
	const std::unordered_map<uint16_t, ReplicaLoot>& Loot() const { return mLoot; }
	const std::unordered_map<uint16_t, ReplicaGridItem>& GridItems() const { return mGridItems; }
	const std::vector<TransientEffect>& Effects() const { return mEffects; }
	const std::unordered_map<uint16_t, ReplicaCcState>& CcStates() const { return mCcStates; }
	const std::vector<ReplicaCcPopup>& CcPopups() const { return mCcPopups; }

	// Read-only particle & board-transient diagnostics (for automated Parity tests).
	size_t ActiveReplicaParticleCount() const;
	bool HasActiveReplicaParticle(ParticleEffect effect) const;
	size_t DerivedParticleCount() const { return mDerivedParticles.size(); }
	std::pair<float, float> SpriteVisualPos(uint16_t spriteId) const;
	int ShakeCounter() const { return mShakeCounter; }
	size_t ActiveIceBlastCount() const;

private:
	struct DecodedFrameItem
	{
		RelaySyncHeaderV2 hdr{};
		SyncFramePayloadV2 payload{};
	};

	struct ReplicaIceBlast
	{
		float x = 0.0f;
		float y = 0.0f;
		int timer = 0;
	};

	struct ReplicaBurnAsh
	{
		uint8_t seedType = 0;
		uint8_t imitaterType = 255;
		uint8_t row = 0;
		uint8_t col = 0;
		float x = 0.0f;
		float y = 0.0f;
		int timer = 0;
	};

	struct SpriteInterpState
	{
		float prevX = 0.0f, prevY = 0.0f;
		float targetX = 0.0f, targetY = 0.0f;
		float x = 0.0f, y = 0.0f;
		float prevFrame = 0.0f, targetFrame = 0.0f, frame = 0.0f;
		float lerp = 1.0f;
		uint32_t assetHash = 0;
		uint8_t flags = 0;
	};

	void ReconcileSpriteInterpolation();
	std::pair<float, float> InterpolatedSpritePos(const CustomSpriteEntry& sprite) const;
	float InterpolatedSpriteFrame(const CustomSpriteEntry& sprite) const;

	void ResetReplicaParticles();
	PvzpParticleHolder* EnsureParticleHolder();
	PvzpParticleSystem* SpawnReplicaParticle(ParticleEffect effect, float x, float y, uint8_t layerBucket,
		uint8_t imageOverrideId = 0, const Sexy::Color* colorOverride = nullptr, float scaleOverride = 1.0f,
		bool isDerived = false);
	void UpdateDerivedReplicaParticles();
	void DrawReplicaParticleBucket(Sexy::Graphics& g, uint8_t bucket, bool radialLantern = false) const;

	void ApplyDecodedFrame(const RelaySyncHeaderV2& hdr, const SyncFramePayloadV2& payload,
		uint64_t nowMs, bool stateOnlySilent);
	void DrainReorderWindow(uint64_t nowMs, uint32_t latestTick);
	void ApplyEnvHud(const EnvHudSection& env, bool isIFrame);
	void UpdateWeatherFromTerrain(const EnvTerrainData& terrain, bool isScoreMode);
	void ApplyPlants(const PlantsSection& sec, bool isIFrame, bool stateOnlySilent);
	void ApplyZombies(const ZombiesSection& sec, bool isIFrame, bool stateOnlySilent);
	void ApplyProjectiles(const ProjEventsSection& sec, bool isIFrame, bool stateOnlySilent, uint32_t latestTick);
	void ApplyLoot(const LootEventsSection& sec, bool isIFrame, uint32_t latestTick);
	void ApplyGridAndFx(const GridAndFxSection& sec, bool isIFrame, bool stateOnlySilent);
	void UpdateBushSimulation(float dt);
	float FindEdiblePlantFrontX(uint8_t row, float zombieX) const;
	bool IsZombiePlantWallExempt(const ReplicaZombie& z) const;

	uint8_t mSeatIndex = 0;
	bool mCoopMode = false;
	bool mHasAnchor = false;
	uint16_t mEpochId = 0;
	uint32_t mLastSeq = 0;
	uint32_t mHighestSeenSeq = 0;
	std::vector<FxEvent> mSandstorms;
	uint64_t mNextStormDustMs = 0;
	uint32_t mLastBoardTick = 0;
	uint64_t mLastFrameReceivedMs = 0;
	uint32_t mNextAudioEventId = 1;
	std::array<uint64_t, 256> mNextCueMs{};
	uint8_t mMowerMask = 0;

	PlaybackClockV2 mClock;
	EnvHudSection mEnvHud{};
	CoopExtSection mCoopExt{};
	CustomSpritesSection mCustomSprites{};

	std::unordered_map<uint16_t, ReplicaPlant> mPlants;
	std::unordered_map<uint16_t, ReplicaZombie> mZombies;
	std::unordered_map<uint16_t, ReplicaProjectile> mProjectiles;
	std::deque<std::pair<uint32_t, ProjEventsSection>> mPendingProjectiles;
	std::unordered_map<uint16_t, ReplicaLoot> mLoot;
	std::unordered_map<uint16_t, ReplicaGridItem> mGridItems;
	std::vector<TransientEffect> mEffects;
	std::unordered_map<uint16_t, ReplicaCcState> mCcStates;
	std::vector<ReplicaCcPopup> mCcPopups;
	std::vector<ReplicaAudioCue> mAudioQueue;

	// LAN UDP 4-frame micro-reorder buffer keyed by frame_seq
	std::map<uint32_t, DecodedFrameItem> mReorderBuf;
	uint64_t mGapDetectedAtMs = 0;
	uint64_t mLastNackSentMs = 0;
	uint32_t mPoolCounter = 0;
	WidescreenBush::BushController mBush;
	bool mFullPool = false;
	bool mPendingBushRustleSound = false;
	ReplicaStats mStats{};

	// Isolated replica-private native particle holder (never touches LawnApp::AddPvzpParticle / 1P TapBus).
	std::unique_ptr<PvzpParticleHolder> mParticleHolder;
	float mParticleTickAccum = 0.0f;
	std::unordered_map<uint64_t, uint32_t> mDerivedParticles;
	int mShakeCounter = 0;
	int mShakeAmountX = 0;
	int mShakeAmountY = 0;
	std::vector<ReplicaIceBlast> mIceBlasts;
	std::vector<ReplicaBurnAsh> mBurnAsh;
	struct ReplicaWeatherAnim
	{
		bool hasSample = false;
		uint8_t kind = 0;
		uint8_t lastPhaseCode = 0;
		uint8_t phase = 0;
		float remainingSec = 0.0f;
		float totalSec = 0.0f;
		float blowOutSec = 0.0f;
		float fadeInSec = 2.8f;
		uint8_t lastActiveSnowFade = 0;
	};
	ReplicaWeatherAnim mWeatherAnim{};
	std::unordered_map<uint16_t, SpriteInterpState> mSpriteInterp;
};

// 4-seat isolated replica hub with F8 80 ms trailing-edge cursor-sub debounce.
struct RouteResult
{
	bool applied = false;
	uint8_t seatIndex = 0;
	uint16_t epochId = 0;
	uint32_t frameSeq = 0;
	bool matchesDesiredTarget = false;
};

class ReplicaHubV2
{
public:
	static constexpr uint64_t SwitchDebounceMs = 80;

	ReplicaHubV2();
	void ResetAll();
	void ResetSeat(uint8_t seatIndex);

	// Route incoming wire packet strictly by header seat_index (0..3); zero cross-seat bleed.
	// Returns the exact landed seat/frame identity and whether it matches the active committed target.
	RouteResult RouteWirePacketEx(std::span<const uint8_t> wire, uint64_t nowMs, bool isLanUdp = false, uint32_t catchupTarget = 0);
	bool RouteWirePacket(std::span<const uint8_t> wire, uint64_t nowMs, bool isLanUdp = false, uint32_t catchupTarget = 0);

	// Request watching a 1-based seat (0 = exit spectate). Queues 80 ms trailing-edge debounced CURSOR_SUB.
	void RequestWatchSeat(int seat1Based, uint64_t nowMs);
	// Poll ready debounced CURSOR_SUB to transmit upstream (fills local replica's have_epoch / have_seq).
	bool PollDebouncedCursorSub(uint64_t nowMs, CursorSubV2& outSub);

	// Step simulation for the active seat (or Coop seat) at native display frame rate.
	void StepActive(uint8_t activeSeatIndex, float dtSec, uint64_t nowMs);

	ReplicaWorld& Seat(uint8_t seatIndex) { return mSeatReplicas[seatIndex & 3u]; }
	const ReplicaWorld& Seat(uint8_t seatIndex) const { return mSeatReplicas[seatIndex & 3u]; }
	int DesiredWatchSeat1Based() const { return mDesiredSeat1Based; }
	int CommittedWatchSeat1Based() const { return mCommittedSeat1Based; }
	bool HasPendingSwitch() const { return mPendingCursorSub; }
	uint8_t SwitchGen() const { return mSwitchGen; }
	uint8_t CommittedSwitchGen() const { return mCommittedSwitchGen; }

private:
	std::array<ReplicaWorld, 4> mSeatReplicas;
	int mDesiredSeat1Based = 0;
	int mCommittedSeat1Based = 0;
	uint8_t mSwitchGen = 0;
	uint8_t mCommittedSwitchGen = 0;
	bool mPendingCursorSub = false;
	uint64_t mSwitchRequestedAtMs = 0;
};

void ResetReplicaRendererCache();

// Shared BattleHud color bindings used by ReplicaWorld::Draw (single source of truth with local battle).
Sexy::Color ReplicaPlantArmorColor();
Sexy::Color ReplicaPlantHpColor(float ratio);
Sexy::Color ReplicaZombieHpColor();
Sexy::Color ReplicaZombieShieldColor();
std::pair<Sexy::Color, Sexy::Color> ReplicaZombieHelmetColors();
Sexy::Color ReplicaElementColor(uint8_t elemType);

// Automated unit & E2E self-test suite for Batch 5C verification (runs headless in <20 ms).
struct ReplicaSelfTestReport
{
	bool allPassed = false;
	bool multiBundleSilentFastForwardOk = false;
	bool f8HotDeltaResumeAndDebounceOk = false;
	bool lanReorderAndNackOk = false;
	bool zombieMonotonicWalkOk = false;
	bool zombieHardCcFreezeOk = false;
	bool zombieKnockbackOk = false;
	bool zombiePlantWallClampOk = false;
	bool zombieSnapOk = false;
	bool projPendingImpactHoldOk = false;
	bool projPiercingNoHoldOk = false;
	bool coopCoinHotspotClosureOk = false;
	std::string summary;
};

ReplicaSelfTestReport RunReplicaSelfTests();

} // namespace RelaySyncV2
