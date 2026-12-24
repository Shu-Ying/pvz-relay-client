#pragma once

#include "RelaySyncV2.h"

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <mutex>
#include <optional>
#include <thread>
#include <unordered_map>
#include <vector>

class Board;
class Plant;
class Zombie;
class Projectile;
class Coin;
class GridItem;

namespace RelaySyncV2
{

// Global zero-cost fast-path guard checked on every 100 Hz combat tap.
// False whenever there are no spectators, no Coop 2P partner, and no active bench.
extern std::atomic<bool> gSyncV2CaptureActive;

inline bool IsSyncV2CaptureActive() noexcept
{
	return gSyncV2CaptureActive.load(std::memory_order_relaxed);
}

void SetSyncV2CaptureActive(bool active) noexcept;

// Runtime dark-launch switch (`-sync-v2-publish` or PVZ_SYNC_V2_PUBLISH=1).
// Default false so existing v37 / Coop v9 streams remain active until Batch 5C.
bool IsSyncV2PublishEnabled() noexcept;
void SetSyncV2PublishEnabled(bool enabled) noexcept;

// Lightweight 100 Hz event taps (no-op when !IsSyncV2CaptureActive()).
void TapPlantRemoved(const Board& board, uint32_t plantDataId, uint8_t reason);
void TapZombieRemoved(const Board& board, uint32_t zombieDataId, uint8_t deathMode);
void TapProjectileSpawn(const Board& board, const Projectile& proj, uint32_t projDataId);
void TapProjectileModify(const Board& board, uint32_t projDataId, uint8_t modifyKind, uint8_t newKind,
	uint8_t newRow, uint16_t visualFlags, float x, float y, uint32_t targetZombieDataId, uint8_t aux);
void TapProjectileImpact(const Board& board, uint32_t projDataId, float hitX, uint8_t vfxKind, bool keepAlive);
void TapFxEvent(const Board& board, uint8_t fxKind, uint32_t sourcePlantDataId, float x, float y,
	uint16_t param, const uint32_t* targetZombieDataIds, size_t targetCount);
void TapLightningArc(const Board& board, float x1, float y1, float x2, float y2,
	uint8_t r, uint8_t g, uint8_t b, int maxTicks, int reedChain);
void TapPlantAnimRestart(const Board& board, uint32_t plantDataId);
void TapSoundEvent(const Board& board, uint8_t soundId);

// ABA-free DataArray slot -> u16 net_id mapper (O(1) lookup, zero entity sizeof bloat).
class NetIdTable
{
public:
	struct SlotEntry
	{
		uint32_t fullId = 0;
		uint16_t netId = 0;
		uint32_t lastSeenGen = 0;
		bool alive = false;
	};

	struct AcquireResult
	{
		uint16_t netId = 0;
		bool spawned = false;
		uint16_t replacedOldNetId = 0; // Non-zero when same slot suffered ABA reuse
	};

	NetIdTable();
	void Reset();
	AcquireResult Acquire(uint32_t fullId, uint32_t visitGen);
	uint16_t Lookup(uint32_t fullId) const;
	uint32_t LookupFullId(uint16_t netId) const;
	uint16_t AllocTransientNetId();
	void ReleaseByNetId(uint16_t netId);
	void CollectDead(uint32_t visitGen, std::vector<std::pair<uint16_t, uint32_t>>& outRemoved);

private:
	uint16_t AllocNetId();
	void ReleaseNetId(uint16_t netId);

	std::vector<SlotEntry> mSlots;
	std::vector<uint8_t> mInUse;
	std::vector<uint32_t> mNetToFull;
	uint16_t mNextNetId = 1;
};

struct CoinTombstone
{
	uint16_t netCoinId = 0;
	uint32_t fullCoinId = 0;
	uint64_t expiresAtMs = 0;
};

struct EncoderStats
{
	uint64_t captureUs = 0;
	uint64_t encodeUs = 0;
	size_t rawBytes = 0;
	size_t wireBytes = 0;
	bool isIFrame = false;
	bool compressed = false;
	uint32_t frameSeq = 0;
	uint32_t baseSeq = 0;
	uint16_t epochId = 0;
};

// Single-source 1P state diff & event encoder.
class RelaySyncEncoderV2
{
public:
	RelaySyncEncoderV2();
	~RelaySyncEncoderV2();

	void Configure(uint8_t seatIndex, bool includeCoopExt, int sampleIntervalTicks = 5, int gopFrames = 40);
	void ResetForNewEpoch(const Board* board = nullptr);
	void ForceNextIFrame();
	void ClearAll();

	// Resolve a network coin_id (including 600ms tombstones) back to CoinID for 2P CoopHotspots.
	uint32_t ResolveCoinDataArrayId(uint16_t netCoinId, uint64_t nowMs) const;

	// Returns true when a sync frame was captured (either I-Frame or P-Frame).
	bool CaptureSample(
		Board& board,
		uint32_t boardTick,
		bool forceSample,
		RelaySyncHeaderV2& outMeta,
		SyncFramePayloadV2& outPayload,
		uint64_t& outCaptureUs);

	// Read-only authoritative snapshot of current Board at the exact same tick for GOP closure verification.
	void CaptureSameTickVerifyIFrame(Board& board, uint32_t boardTick, SyncFramePayloadV2& outPayload) const;

	uint16_t CurrentEpoch() const { return mEpochId; }
	uint32_t LastFrameSeq() const { return mFrameSeq; }
	uint8_t SeatIndex() const { return mSeatIndex; }
	bool IncludeCoopExt() const { return mIncludeCoopExt; }
	int GopFrames() const { return mGopFrames; }
	int SampleIntervalTicks() const { return mSampleIntervalTicks; }
	void SetSampleIntervalTicks(int ticks);
	bool CaptureSampleWithCadence(
		Board& board,
		uint32_t boardTick,
		bool forceSample,
		int effectiveIntervalTicks,
		RelaySyncHeaderV2& outMeta,
		SyncFramePayloadV2& outPayload,
		uint64_t& outCaptureUs);

	static size_t EstimatePayloadBytes(const SyncFramePayloadV2& payload);

private:
	friend struct EncoderRegression;
	struct PlantShadow
	{
		uint8_t row = 0, col = 0, layer = 0, seedType = 0, imitaterType = 0, starAndFlags = 0;
		int32_t hp = 0, maxHp = 0;
		uint16_t armor = 0, maxArmor = 0;
		uint8_t actionTag = 0;
		PlantClips clips{};
		uint8_t elemType = 0;
		uint16_t elemGaugeBp = 0;
		int16_t rollXQ4 = 0, rollYQ4 = 0;
	};

	struct ZombieShadow
	{
		uint8_t kind = 0, row = 0;
		int16_t xQ4 = 0, yQ4 = 0, vxQ8 = 0, altQ4 = 0;
		uint16_t stateFlags = 0;
		AnimClip clip{};
		bool dying = false;
		uint8_t charmOwnerSeat = 0;
		uint8_t helmType = 0, extraHelmType = 0, shieldType = 0;
		int32_t bodyHp = 0, bodyMaxHp = 0;
		uint16_t helmHp = 0, helmMaxHp = 0;
		uint16_t extraHelmHp = 0, extraHelmMaxHp = 0;
		uint16_t shieldHp = 0, shieldMaxHp = 0;
		uint8_t slot0Type = 0, slot1Type = 0, deathMarks = 0;
		uint16_t slot0Bp = 0, slot1Bp = 0;
		uint32_t lastPosTick = 0, sampleTick = 0;
		int16_t sampleX = 0, sampleY = 0;
		uint8_t zombiePhase = 0, zombieHeight = 0, throwMotion = 0;
		int lastPortalX = -1;
		bool inPool = false;
		std::vector<int8_t> trackGroups; // indexed by track index (up to 192)
	};

	struct ProjShadow
	{
		uint8_t kind = 0, row = 0, motionType = 0;
		uint16_t visualFlags = 0;
		uint16_t targetNetId = 0;
		int16_t xQ4 = 0, yQ4 = 0, zQ4 = 0;
		int16_t vxQ8 = 0, vyQ8 = 0, vzQ8 = 0;
		uint8_t portalTeleports = 0;
		bool returning = false;
	};

	struct GridShadow
	{
		uint8_t kind = 0, row = 0, col = 0;
		uint16_t hp = 0, aux = 0;
	};

	void CheckEpochBoundary(const Board& board);
	void BuildEnvHud(Board& board, bool isIFrame, SyncFramePayloadV2& out);
	void BuildPlants(Board& board, bool isIFrame, uint32_t visitGen, SyncFramePayloadV2& out);
	void BuildZombies(Board& board, bool isIFrame, uint32_t visitGen, uint32_t boardTick, SyncFramePayloadV2& out);
	void BuildProjectiles(Board& board, bool isIFrame, uint32_t visitGen, uint32_t boardTick, SyncFramePayloadV2& out);
	void BuildLoot(Board& board, bool isIFrame, uint32_t visitGen, uint32_t boardTick, SyncFramePayloadV2& out);
	void BuildGridAndFx(Board& board, bool isIFrame, uint32_t visitGen, SyncFramePayloadV2& out);
	void BuildCoopExt(Board& board, bool isIFrame, SyncFramePayloadV2& out);
	void BuildCustomSprites(Board& board, uint8_t fxTier, SyncFramePayloadV2& out);
	void EnforcePayloadBudget(bool isIFrame, SyncFramePayloadV2& out);

	uint8_t mSeatIndex = 0;
	bool mIncludeCoopExt = false;
	int mSampleIntervalTicks = 5;
	int mGopFrames = 40;
	uint16_t mEpochId = 0;
	uint32_t mFrameSeq = 0;
	int mFramesSinceIFrame = 0;
	uint32_t mLastSampleTick = 0;
	bool mHasSampled = false;
	bool mForceIFrame = true;
	uint32_t mVisitGen = 0;

	// Epoch boundary fingerprint
	const Board* mBoundBoard = nullptr;
	int mLastBackground = -1;
	bool mLastScorePrep = false;
	int mLastStageIndex = -1;

	// Shadow state
	EnvHudSection mEnvShadow{};
	bool mHasEnvShadow = false;
	bool mHadCustomSprites = false;
	std::optional<uint8_t> mMowerMaskShadow;
	CoopExtSection mCoopShadow{};
	bool mHasCoopShadow = false;
	uint32_t mLastShockwaveTick = 0;
	uint32_t mLastSoulBlastTick = 0;
	size_t mLastLightningArcCount = 0;

	NetIdTable mPlantIds;
	NetIdTable mZombieIds;
	NetIdTable mProjIds;
	NetIdTable mCoinIds;
	NetIdTable mGridIds;

	std::unordered_map<uint16_t, PlantShadow> mPlantShadow;
	std::unordered_map<uint16_t, ZombieShadow> mZombieShadow;
	std::unordered_map<uint16_t, ProjShadow> mProjShadow;
	std::unordered_map<uint16_t, GridShadow> mGridShadow;
	std::unordered_map<uint16_t, uint32_t> mPickupIds;
	std::deque<CoinTombstone> mCoinTombstones;
	std::unordered_map<uint16_t, LootItem> mLootShadow;
};

// Causal FIFO background compression pipeline (zero main-thread zlib work).
class RelaySyncEncodePipelineV2
{
public:
	static constexpr size_t QueueCapacity = 16;
	static constexpr size_t OutputQueueCapacity = 16;
	static constexpr uint64_t MaxQueuedPacketAgeMs = 750;

	struct EncodedPacket
	{
		std::vector<uint8_t> wire;
		EncoderStats stats{};
		uint64_t enqueuedAtMs = 0;
	};

	RelaySyncEncodePipelineV2();
	~RelaySyncEncodePipelineV2();

	void Configure(uint8_t seatIndex, bool includeCoopExt, int sampleIntervalTicks = 5, int gopFrames = 40);
	void Reset(const Board* board = nullptr);
	void ForceNextIFrame();
	// Atomically drops invalidated dependent queues & stale transient events and forces a clean next I-Frame.
	void HandleSendBackpressure(const Board* board = nullptr);
	size_t PendingBacklog() const;

	// Called on main thread at 100 Hz; samples at configured/backpressure interval and enqueues into FIFO.
	bool TickCapture(Board& board, uint32_t boardTick, bool forceSample = false, int minIntervalTicks = 0);

	// Pop next causally ordered encoded wire frame (empty if none ready).
	bool PollEncoded(EncodedPacket& outPacket);

	// Flush pending worker jobs synchronously (used by benchmarks/tests).
	void DrainAll(std::vector<EncodedPacket>& outPackets);

private:
	friend struct PipelineRegression;
	struct EncodeJob
	{
		uint64_t workGen = 0;
		uint64_t capturedAtMs = 0;
		RelaySyncHeaderV2 meta{};
		SyncFramePayloadV2 payload{};
		uint64_t captureUs = 0;
		bool compressZlib = true;
	};

	void InvalidatePendingLocked(const Board* board);
	void WorkerLoop();
	void FinishJob(EncodeJob&& job, DecodeError error, std::vector<uint8_t>&& wire, uint64_t encodeUs);

	RelaySyncEncoderV2 mEncoder;
	mutable std::mutex mMutex;
	std::condition_variable mInputCv;
	std::condition_variable mDoneCv;
	std::deque<EncodeJob> mInputQueue;
	std::deque<EncodedPacket> mOutputQueue;
	std::vector<EncodeJob> mFreePool;
	std::thread mWorker;
	bool mStopping = false;
	bool mConfigured = false;
	uint64_t mWorkGen = 0;
	bool mOverflowForceIFrame = false;
	bool mWorkerBusy = false;
};

// GOP Closure Zero-Drift Verifier:
// Consumes compressed wire packets and reconciles P-Frame-evolved replica state
// against every subsequent authoritative I-Frame snapshot.
struct ClosureReport
{
	uint32_t framesVerified = 0;
	uint32_t iframesVerified = 0;
	uint32_t pframesVerified = 0;
	uint32_t gopClosuresChecked = 0;

	uint32_t totalPlantSpawns = 0;
	uint32_t totalPlantRemoves = 0;
	uint32_t totalZombieSpawns = 0;
	uint32_t totalZombieRemoves = 0;
	uint32_t totalProjSpawns = 0;
	uint32_t totalProjModifies = 0;
	uint32_t totalProjImpacts = 0;
	uint32_t totalLootSpawns = 0;
	uint32_t totalLootGones = 0;
	uint32_t totalGridOps = 0;
	uint32_t totalFxEvents = 0;

	uint32_t decodeErrors = 0;
	uint32_t causalBreaks = 0;
	uint32_t ghostEntities = 0;
	uint32_t missingEntities = 0;
	uint32_t plantFieldMismatches = 0;
	uint32_t zombieArmorMismatches = 0;
	uint32_t zombieElementMismatches = 0;
	uint32_t zombieTrackMismatches = 0;

	bool IsZeroDrift() const
	{
		return decodeErrors == 0 && causalBreaks == 0 && ghostEntities == 0 && missingEntities == 0
			&& plantFieldMismatches == 0 && zombieArmorMismatches == 0
			&& zombieElementMismatches == 0 && zombieTrackMismatches == 0;
	}
};

class RelaySyncClosureVerifierV2
{
public:
	void Reset();
	bool VerifyWireFrame(std::span<const uint8_t> wire);
	bool VerifySameTickClosure(const SyncFramePayloadV2& authoritativeIFrame);
	const ClosureReport& Report() const { return mReport; }

private:
	struct ReplicaPlant
	{
		uint8_t row = 0, col = 0, seedType = 0;
		int32_t hp = 0;
		uint16_t armor = 0;
		uint8_t elemType = 0;
		uint16_t elemGaugeBp = 0;
	};

	struct ReplicaZombie
	{
		uint8_t kind = 0, row = 0;
		uint8_t helmType = 0, extraHelmType = 0, shieldType = 0;
		int32_t bodyHp = 0;
		uint16_t helmHp = 0, extraHelmHp = 0, shieldHp = 0;
		uint8_t slot0Type = 0, slot1Type = 0, deathMarks = 0;
		uint16_t slot0Bp = 0, slot1Bp = 0;
		std::map<uint8_t, int8_t> nonZeroTracks; // sparse track_idx -> render_group (0 omitted)
	};

	void ApplyIFrame(const SyncFramePayloadV2& payload);
	void ApplyPFrame(const SyncFramePayloadV2& payload);
	void ReconcileAgainstIFrame(const SyncFramePayloadV2& iframe);

	bool mHasAnchor = false;
	uint16_t mEpochId = 0;
	uint32_t mLastSeq = 0;
	std::map<uint16_t, ReplicaPlant> mPlants;
	std::map<uint16_t, ReplicaZombie> mZombies;
	std::map<uint16_t, uint8_t> mProjs; // netId -> kind
	std::map<uint16_t, uint8_t> mLoot;  // netId -> kind
	std::map<uint16_t, uint8_t> mGrid;  // netId -> kind
	ClosureReport mReport{};
};

} // namespace RelaySyncV2
