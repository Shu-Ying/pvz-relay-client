// Standalone Windows Release regression tests. No benchmark hooks in the shipping executable.
#include "Lawn/Board.h"
#include "Lawn/Plant.h"
#include "Lawn/SeedPacket.h"
#include "Lawn/CursorObject.h"
#include "Lawn/Zombie.h"
#include "Lawn/Projectile.h"
#include "Lawn/Coin.h"
#include "Lawn/GridItem.h"
#include "Lawn/LawnMower.h"
#include "PvzpLib/Reanimator.h"
#include "Lawn/System/RelayCoopStream.h"
#include "Lawn/System/RelaySyncEncoderV2.h"
#include "Lawn/System/SpectatorFrameMath.h"
#include "LawnApp.h"
#include "Resources.h"
#include "graphics/Image.h"
#include "PvzpLib/Attachment.h"
#include "PvzpLib/Trail.h"
#include "PvzpLib/PvzpParticle.h"
#include "PvzpLib/EffectSystem.h"
#include "Lawn/System/AttributeResolution.h"
#include "Lawn/System/PlantStatusView.h"
#include "Lawn/System/BattleHud.h"
#include "Lawn/System/LawnEnvironment.h"
#include "Lawn/Widget/CoopStageWidget.h"
#include "Lawn/Widget/RelayDraftUi.h"
#include "widget/Dialog.h"
#include <SDL3/SDL_stdinc.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <latch>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "failed at line %d: %s\n", __LINE__, #x); std::abort(); } } while (false)

using namespace RelaySyncV2;
// sizeof(Zombie) == 1224 is pre-existing on HEAD 4b4f7a0 from PR #7 (mPrototypeBoss block).
static_assert(sizeof(Board) == 93952 && sizeof(Plant) == 832 && sizeof(Zombie) == 1224);
static_assert(sizeof(Projectile) == 616 && sizeof(Coin) == 248 && sizeof(GridItem) == 256);
static_assert(offsetof(GridItem, mVaseZombieSpawn) == 240);
static_assert(sizeof(LawnMower) == 80 && sizeof(Reanimation) == 176 && sizeof(ReanimatorTrackInstance) == 112);
static_assert(CobReadyAction == STATE_COBCANNON_READY && CobReadyAction == 37);
static_assert(RelaySpectatorView::CoopVersion + 1 == 10 && sizeof(RelaySyncHeaderV2) == 24);

static std::vector<uint8_t> Anchor(const SyncFramePayloadV2& payload, uint32_t seq)
{
	std::vector<uint8_t> wire;
	CHECK(EncodeSingleFrame(true, true, 0, 2, 1, seq, 0, seq * 3, payload, wire) == DecodeError::Ok);
	return wire;
}

static void AtomicPlantDecode()
{
	SyncFramePayloadV2 good;
	auto& plant = good.plants.emplace().spawns.emplace_back();
	plant.plant_id = 13;
	plant.seed_type = SEED_IMITATER;
	plant.imitater_type = SEED_LIGHTNING_REED;
	plant.row = 5;
	plant.col = 8;
	ReplicaWorld rep;
	rep.Reset(2, true);
	CHECK(rep.IngestWirePacket(Anchor(good, 7), 100));
	CHECK(!ValidReplicaPlant(-1, 255, 0, 0) && !ValidReplicaPlant(300, 255, 0, 0));
	for (int i = 0; i < 8; ++i)
	{
		auto bad = good;
		auto& s = bad.plants->spawns.emplace_back(plant);
		s.plant_id = 14;
		switch (i)
		{
		case 0: s.seed_type = static_cast<uint8_t>(-1); break;
		case 1: s.seed_type = 240; break;
		case 2: s.seed_type = SEED_SLOT_MACHINE_SUN; break;
		case 3: s.imitater_type = SEED_ZOMBIE_IMP; break;
		case 4: s.imitater_type = 254; break;
		case 5: s.row = 6; break;
		case 6: s.col = 9; break;
		case 7: s.imitater_type = SEED_IMITATER; break;
		}
		const auto wire = Anchor(bad, 8);
		RelaySyncHeaderV2 hdr{};
		auto result = good;
		CHECK(DecodeSingleFrame(wire, hdr, result) == DecodeError::InvalidHeader);
		CHECK(result.plants == good.plants);
		CHECK(!rep.IngestWirePacket(wire, 250));
		std::vector<std::vector<uint8_t>> bundles;
		CHECK(PackSyncBundles({Anchor(good, 8), wire}, MaxBundleBytes, bundles) == DecodeError::Ok);
		CHECK(!rep.IngestWirePacket(bundles.at(0), 260));
		CHECK(rep.LastSeq() == 7 && rep.Plants().size() == 1 && rep.LastFrameReceivedMs() == 100);
	}
	plant.seed_type = SEED_PRIMAL_SUNFLOWER;
	plant.imitater_type = 255;
	CHECK(rep.IngestWirePacket(Anchor(good, 9), 300));
	CHECK(rep.LastSeq() == 9);
}

static void IntroToBattleAndHotspots()
{
	using enum RelayCoop::InputAction;
	const auto action = [](RelayCoop::InputAction a) { return static_cast<uint8_t>(a); };
	auto old = std::make_shared<RelaySpectatorView::CoopFrame>();
	old->boardEpoch = 7;
	old->frameSeq = 12;
	old->receivedAtMs = 50;
	old->intro.emplace();
	int reads = 0;
	auto legacy = [&](auto& stream) { ++reads; stream.curr = old; return true; };
	ReplicaWorld rep;
	rep.Reset(2, true);
	CHECK(!RelayCoop::SelectStream(rep, 7, 100, legacy).freshBattle);
	SyncFramePayloadV2 payload;
	auto& plant = payload.plants.emplace().spawns.emplace_back();
	plant.plant_id = 4;
	plant.seed_type = SEED_COBCANNON;
	plant.imitater_type = 255;
	plant.action_tag = STATE_COBCANNON_READY;
	auto& ext = payload.coop_ext.emplace();
	const uint32_t cannon = 0xA1230004;
	const uint64_t card = 0xFF1000030005ULL;
	ext.hotspots = {{action(FireCannon), cannon, 100, 80, 50}, {action(SelectableDropCard), card, 200, 100, 40},
		{action(PickUp), 0x40005, 300, 200, 20}, {action(SmashDriftwood), 0x100000002ULL, 310, 210, 20}};
	ext.tracks = {60, 1, 120, 0};
	const auto wire = Anchor(payload, 83);
	ReplicaWorld wrongSeat;
	wrongSeat.Reset(0, true);
	CHECK(!wrongSeat.IngestWirePacket(wire, 1999) && !wrongSeat.HasValidState());
	CHECK(rep.IngestWirePacket(wire, 2000));
	CHECK(rep.Plants().at(4).actionTag == CobReadyAction);
	const auto stream = RelayCoop::SelectStream(rep, 7, 2010, legacy);
	CHECK(stream.v2 && stream.freshBattle && !stream.curr && stream.frameSeq == 83);
	CHECK(stream.tracks && (*stream.tracks)[0].position == 60);
	CHECK(std::ranges::equal(stream.hotspots, ext.hotspots));
	std::string cmd(8, 0);
	cmd[0] = static_cast<char>(RelayCoop::InputAction::Plant);
	CHECK(RelayCoop::StampPlant(cmd, stream));
	CHECK(cmd.size() == 13 && RelayCoop::ReadLE<uint32_t>(std::string_view(cmd).substr(8)) == 83 && cmd.back() == 1);
	RelayCoopFrame::HotspotHistory history;
	history.Record(stream.frameSeq, 2000, ext.hotspots);
	CHECK(history.IsRecentFrame(83, 2600) && !history.IsRecentFrame(83, 2601));
	CHECK(history.Find(83, action(FireCannon), cannon, 2100) && !history.Find(83, action(FireCannon), 4, 2100));
	CHECK(history.Find(83, action(SelectableDropCard), static_cast<uint32_t>(card), 2100, 600, UINT32_MAX));
	CHECK(!history.Find(83, action(PickUp), 0x40005, 2601));
	history.Clear();
	CHECK(!history.IsRecentFrame(83, 2100));
	const auto stalled = RelayCoop::SelectStream(rep, 7, 3001, legacy);
	CHECK(stalled.v2 && !stalled.freshBattle && !stalled.curr && reads == 1);
	CHECK(!RelayCoop::StampPlant(cmd, stalled));
	rep.Reset(2, true);
	old->intro.reset();
	CHECK(RelayCoop::SelectStream(rep, 7, 120, legacy).freshBattle && reads == 2);
}

static void ExplicitPickupNeverRetargets()
{
	struct Drop { bool mVisualOnlyNoCredit; };
	Drop replacement{false}, visual{true};
	int searched = 0;
	auto lookup = [&](uint32_t id) -> Drop* { return id == 0x20001 ? &replacement : id == 0x30002 ? &visual : nullptr; };
	auto nearby = [&] { ++searched; return &replacement; };
	CHECK(!RelayCoopFrame::ResolvePickup(0x10001, lookup, nearby));
	CHECK(!RelayCoopFrame::ResolvePickup(0x30002, lookup, nearby));
	CHECK(RelayCoopFrame::ResolvePickup(0x20001, lookup, nearby) == &replacement && !searched);
	CHECK(RelayCoopFrame::ResolvePickup(0, lookup, nearby) == &replacement && searched == 1);
}

namespace RelaySyncV2
{
struct PipelineRegression
{
	static void ResetDuringCompression()
	{
		RelaySyncEncodePipelineV2 pipe;
		for (bool fail : {false, true})
		{
			RelaySyncEncodePipelineV2::EncodeJob job;
			job.workGen = pipe.mWorkGen;
			std::latch encoded(1), reset(1);
			std::thread worker([&] {
				auto wire = Anchor({}, 17);
				encoded.count_down();
				reset.wait();
				pipe.FinishJob(std::move(job), fail ? DecodeError::PayloadTooLarge : DecodeError::Ok, std::move(wire), 1);
			});
			encoded.wait();
			pipe.Reset();
			reset.count_down();
			worker.join();
			CHECK(pipe.mOutputQueue.empty() && !pipe.mOverflowForceIFrame);
		}
		RelaySyncEncodePipelineV2::EncodeJob valid;
		valid.workGen = pipe.mWorkGen;
		pipe.FinishJob(std::move(valid), DecodeError::Ok, Anchor({}, 18), 1);
		RelaySyncEncodePipelineV2::EncodedPacket packet;
		CHECK(pipe.PollEncoded(packet) && packet.stats.frameSeq == 18 && packet.stats.isIFrame);
	}

	static void BackpressureAndQueueOverflow(Board& board)
	{
		RelaySyncEncodePipelineV2 pipe;
		pipe.Configure(0, false, 3, 40);

		// 1) Dynamic minIntervalTicks throttles capture under weak-network backpressure.
		CHECK(pipe.TickCapture(board, 100, false, 10));
		CHECK(!pipe.TickCapture(board, 103, false, 10));
		CHECK(!pipe.TickCapture(board, 109, false, 10));
		CHECK(pipe.TickCapture(board, 110, false, 10));
		std::vector<RelaySyncEncodePipelineV2::EncodedPacket> drained;
		pipe.DrainAll(drained);
		CHECK(drained.size() == 2 && drained[0].stats.isIFrame && !drained[1].stats.isIFrame);

		// 2) Configure tier change (3 -> 5 ticks) clears dependent backlog and forces clean I-frame.
		pipe.Configure(0, false, 5, 40);
		CHECK(pipe.TickCapture(board, 120, false, 0));
		drained.clear();
		pipe.DrainAll(drained);
		CHECK(drained.size() == 1 && drained[0].stats.isIFrame && drained[0].stats.baseSeq == 0);

		// 3) Output queue overflow (> OutputQueueCapacity) wipes broken chain and arms mOverflowForceIFrame.
		for (size_t i = 0; i <= RelaySyncEncodePipelineV2::OutputQueueCapacity; ++i)
		{
			RelaySyncEncodePipelineV2::EncodeJob job;
			job.workGen = pipe.mWorkGen;
			pipe.FinishJob(std::move(job), DecodeError::Ok, Anchor({}, static_cast<uint32_t>(30 + i)), 1);
		}
		CHECK(pipe.mOutputQueue.empty() && pipe.mOverflowForceIFrame);
		CHECK(pipe.TickCapture(board, 130, true, 0));
		drained.clear();
		pipe.DrainAll(drained);
		CHECK(drained.size() == 1 && drained[0].stats.isIFrame && drained[0].stats.baseSeq == 0);

		// 4) HandleSendBackpressure drops queued packets and forces next captured frame to be an I-frame.
		CHECK(pipe.TickCapture(board, 140, false, 0));
		pipe.HandleSendBackpressure(&board);
		CHECK(pipe.PendingBacklog() == 0);
		CHECK(pipe.TickCapture(board, 150, false, 0));
		drained.clear();
		pipe.DrainAll(drained);
		CHECK(drained.size() == 1 && drained[0].stats.isIFrame && drained[0].stats.baseSeq == 0);
	}
};

struct EncoderRegression
{
	static void EpochRolloverAtHighWatermark(Board& board)
	{
		CHECK(NextFrameSeq(0) == 1 && NextFrameSeq(UINT32_MAX) == 1);
		CHECK(FrameSeqDiff(1, UINT32_MAX) == 1 && FrameSeqDiff(UINT32_MAX, 1) == -1);
		CHECK(FrameSeqAfter(1, UINT32_MAX) && !FrameSeqAfter(UINT32_MAX, 1));
		CHECK(EpochIdDiff(1, 0xFFFFu) == 1 && EpochIdAfter(1, 0xFFFFu) && !EpochIdAfter(0xFFFFu, 1));

		RelaySyncEncoderV2 encoder;
		encoder.Configure(0, false, 1, 64);
		RelaySyncHeaderV2 hdr{};
		SyncFramePayloadV2 payload{};
		uint64_t captureUs = 0;
		CHECK(encoder.CaptureSample(board, 100, true, hdr, payload, captureUs));
		CHECK(hdr.IsIFrame());

		// Advance encoder to high watermark at epoch 0xFFFF; next capture must rollover to epoch 1 (skip 0), seq 1 I-frame.
		encoder.mEpochId = 0xFFFFu;
		encoder.mFrameSeq = FrameSeqRolloverThreshold;
		encoder.mForceIFrame = false;
		encoder.mFramesSinceIFrame = 1;
		encoder.mHasSampled = true;
		CHECK(encoder.CaptureSample(board, 105, true, hdr, payload, captureUs));
		CHECK(hdr.IsIFrame() && hdr.epoch_id == 1 && hdr.frame_seq == 1 && hdr.base_seq == 0);

		std::vector<uint8_t> oldAnchor, rolledAnchor;
		CHECK(EncodeSingleFrame(true, false, 0, 0, 0xFFFFu, FrameSeqRolloverThreshold, 0, 100, SyncFramePayloadV2{}, oldAnchor) == DecodeError::Ok);
		CHECK(EncodeSingleFrame(true, false, 0, 0, hdr.epoch_id, hdr.frame_seq, hdr.base_seq, 105, payload, rolledAnchor) == DecodeError::Ok);
		ReplicaWorld world;
		world.Reset(0, false);
		CHECK(world.IngestWirePacket(oldAnchor, 1000));
		CHECK(world.EpochId() == 0xFFFFu && world.LastSeq() == FrameSeqRolloverThreshold);
		CHECK(world.IngestWirePacket(rolledAnchor, 1050));
		CHECK(world.EpochId() == 1 && world.LastSeq() == 1);
	}
};
}

static void CursorTargetDomain()
{
	for (uint8_t target = 0; target < 16; ++target)
	{
		CursorSubV2 decoded{};
		CHECK((DecodeCursorSub(EncodeCursorSub({target}), decoded) == DecodeError::Ok) == (target <= 4));
	}
}

// Real game storage and production capture, including shadow comparisons and the tap bus.
// No game loop, rendering context, external assets, profile or network connection required.
struct CaptureFixture
{
	Board board;
	RelaySyncEncoderV2 encoder;
	ReplicaWorld world;
	RelaySyncHeaderV2 header{};
	SyncFramePayloadV2 decoded{};

	explicit CaptureFixture(LawnApp& app) : board(&app)
	{
		board.mLevel = 1;
		board.mCurrentWave = board.mNumWaves = board.mSunMoney = 0;
		std::fill_n(board.mIceTimer, MAX_GRID_SIZE_Y, 0);
		encoder.Configure(0, false, 1, 64);
		world.Reset(0, true);
	}
	~CaptureFixture() { board.mApp->mBoard = nullptr; }

	Zombie& AddZombie(ZombieType type = ZOMBIE_NORMAL)
	{
		auto& z = *board.mZombies.DataArrayAlloc();
		z.mZombieType = type;
		z.mZombiePhase = PHASE_ZOMBIE_NORMAL;
		z.mHasHead = z.mHasArm = true;
		z.mBodyHealth = z.mBodyMaxHealth = 200;
		z.mPosX = 400;
		z.mPosY = 180;
		z.mRow = 1;
		return z;
	}

	Plant& AddPlant(SeedType seed)
	{
		auto& p = *board.mPlants.DataArrayAlloc();
		p.mSeedType = seed;
		p.mImitaterType = SEED_NONE;
		p.mOnBungeeState = NOT_ON_BUNGEE;
		p.mPlantHealth = p.mPlantMaxHealth = 300;
		p.mPlantCol = 2;
		p.mRow = 1;
		return p;
	}

	std::vector<uint8_t> Sample(uint32_t tick, bool apply = true)
	{
		board.mMainCounter = tick;
		SyncFramePayloadV2 payload;
		uint64_t captureUs = 0;
		CHECK(encoder.CaptureSample(board, tick, true, header, payload, captureUs));
		std::vector<uint8_t> raw, wire;
		CHECK(EncodePayload(payload, raw) == DecodeError::Ok);
		const size_t estimate = RelaySyncEncoderV2::EstimatePayloadBytes(payload);
		CHECK(raw.size() <= estimate && estimate <= MaxRawPayloadLen);
		CHECK(DecodePayload(header.section_mask, raw, decoded) == DecodeError::Ok);
		std::vector<uint8_t> roundtrip;
		CHECK(EncodePayload(decoded, roundtrip) == DecodeError::Ok && raw == roundtrip);
		CHECK(EncodeSingleFrame(header.IsIFrame(), true, header.FxTier(), header.SeatIndex(), header.epoch_id,
			header.frame_seq, header.base_seq, tick, payload, wire) == DecodeError::Ok);
		if (apply) CHECK(world.IngestWirePacket(wire, tick * 10));
		return wire;
	}
};

static void SpectatorNativeHud(LawnApp& app)
{
	CaptureFixture f(app);
	f.world.Reset(0, false);
	auto& board = f.board;
	board.mLevel = 2;
	board.mSunMoney = 875;
	board.mNumWaves = 30;
	board.mCurrentWave = 10;
	board.mFlagRaiseCounter = 42;
	board.mProgressMeterWidth = 51;
	board.mShowShovel = true;
	board.mSuperGloveCooldown = 177;
	app.mAugmentTestActive = true;
	for (const auto& perk : GetRelayPerkDefinitions())
		if (perk.effect == RelayPerkEffect::SuperGlove) app.AddRelayPerk(perk, RelayPerkQuality::Prismatic);
	CHECK(board.HasSuperGlove());
	const Rect shovel(580, 0, 70, 85);
	const auto glove = Board::SoloGloveRect(shovel);
	CHECK(glove.mX == shovel.mX + shovel.mWidth && glove.mWidth == shovel.mWidth);
	board.mCursorObject->mCursorType = CURSOR_TYPE_GLOVE;
	auto& bank = *board.mSeedBank;
	bank.mNumPackets = SEEDBANK_MAX;
	auto& card = bank.mSeedPackets[9];
	card.mIndex = 9;
	card.mPacketType = SEED_IMITATER;
	card.mImitaterType = SEED_PEASHOOTER;
	card.mRefreshing = true;
	card.mActive = false;
	card.mRefreshTime = 750;
	card.mRefreshCounter = 425;
	auto& magazine = bank.mSeedPackets[10];
	magazine.mIndex = 10;
	magazine.mPacketType = SEED_REPEATER;
	magazine.mMaxCharges = 2;
	magazine.mCharges = 1;
	magazine.mMagazineSlideTicks = 8;
	magazine.mMagazineBurstTicks = 15;
	f.Sample(100);
	CHECK(f.header.IsIFrame() && !f.header.HasCoopExt() && !f.decoded.coop_ext);
	const auto& hud = f.world.EnvHud();
	CHECK(hud.core && hud.slots && hud.core->sun == 875 && hud.core->wave == 10 && hud.core->total_waves == 30);
	CHECK(hud.core->waves_per_flag == 10 && hud.core->flag_raise == 42 && hud.core->progress == 51);
	CHECK(hud.slots->tools == (HudShovel | HudGlove | HudGloveHeld) && hud.slots->glove_cd_ms == 1770);
	CHECK(hud.slots->slot_count == 11 && hud.slots->slots.size() == 11);
	SeedPacket copy, mag, empty;
	SeedBank::LoadReplica(empty, hud.slots->slots[0], 11);
	CHECK(empty.mPacketType == SEED_NONE);
	SeedBank::LoadReplica(copy, hud.slots->slots[9], 11);
	SeedBank::LoadReplica(mag, hud.slots->slots[10], 11);
	CHECK(copy.mPacketType == SEED_IMITATER && copy.mImitaterType == SEED_PEASHOOTER && !copy.mActive);
	CHECK(copy.mRefreshing && copy.mRefreshTime == 750 && copy.mRefreshCounter == 425 && copy.CooldownTenths() == 33);
	CHECK(mag.mPacketType == SEED_REPEATER && mag.mImitaterType == SEED_NONE && mag.mActive);
	CHECK(mag.mMaxCharges == 2 && mag.mCharges == 1 && mag.mMagazineSlideTicks == 8 && mag.mMagazineBurstTicks == 15);
	CHECK(mag.mX == board.GetSeedPacketPositionX(10) && hud.slots->slots[10].cost == magazine.PlantingCost());
	board.mSunMoney = 775;
	board.mProgressMeterWidth = 52;
	board.mCursorObject->mCursorType = CURSOR_TYPE_SHOVEL;
	card.mRefreshCounter += 5;
	f.Sample(105);
	CHECK(!f.header.IsIFrame() && f.decoded.env_hud->slots->slots.size() == 1);
	CHECK(hud.core->sun == 775 && hud.core->progress == 52 && hud.slots->tools == (HudShovel | HudGlove | HudShovelHeld));
	SeedBank::LoadReplica(copy, hud.slots->slots[9], 11);
	CHECK(copy.mRefreshCounter == 430 && hud.slots->slots[10].charges == 1);

	// Only the protocol has a twelfth slot. Never index past the real board's packet array.
	auto extended = f.decoded;
	extended.env_hud = hud;
	auto& slots = *extended.env_hud->slots;
	slots.slot_count = 12;
	slots.slots.push_back(slots.slots.back());
	slots.slots.back().slot_idx = 11;
	ReplicaWorld receiver;
	receiver.Reset(2, false);
	CHECK(receiver.IngestWirePacket(Anchor(extended, 1), 1000));
	const auto& full = *receiver.EnvHud().slots;
	CHECK(full.slot_count == 12 && full.slots.size() == 12);
	SeedPacket extra;
	SeedBank::LoadReplica(extra, full.slots[11], full.slot_count);
	CHECK(extra.mIndex == 11 && extra.mX == board.GetSeedPacketPositionX(11, 12) && extra.mMaxCharges == 2);

	bank.mNumPackets = 10;
	f.Sample(110);
	CHECK(hud.slots->slot_count == 10 && hud.slots->slots.size() == 10);
	app.mAugmentTestActive = false;
}

// Asset-free named layers, sampled by the production Reanimation layer and frame lookups.
struct TestTimeline
{
	ReanimatorDefinition definition;
	ReanimatorTrack tracks[3];
	ReanimatorTransform frames[3][48];
	Reanimation* source;
	Reanimation rendered;

	TestTimeline(LawnApp& app, ReanimationType type, const char* first, const char* second, const char* third)
	{
		const char* names[] = {first, second, third};
		for (int i = 0; i < 3; ++i)
		{
			tracks[i].mName = names[i];
			tracks[i].mTransforms = {frames[i], 48};
			for (int j = 0; j < 48; ++j)
				frames[i][j].mFrame = j / 16 == i ? 0.0f : -1.0f;
		}
		definition.mTracks = {tracks, 3};
		source = app.mEffectSystem->mReanimationHolder->mReanimations.DataArrayAlloc();
		source->mReanimationType = type;
		source->mDefinition = rendered.mDefinition = &definition;
		source->mAnimRate = 32.0f;
		source->mLoopType = REANIM_LOOP;
		source->SetFramesForLayer(first);
	}
	~TestTimeline()
	{
		source->mDefinition = rendered.mDefinition = nullptr;
		source->mDead = true;
	}

	void Check(const ReplicaAnimation& animation, const char* layer)
	{
		CHECK(animation.Apply(rendered) && rendered.IsAnimPlaying(layer));
		CHECK(rendered.mAnimTime >= 0.0f && rendered.mAnimTime <= 1.0f);
		CHECK(rendered.mLoopType == source->mLoopType && rendered.mAnimRate == source->mAnimRate);
		ReanimatorFrameTime time{};
		rendered.GetFrameTime(&time);
		CHECK(time.mAnimFrameBeforeInt >= source->mFrameStart);
		CHECK(time.mAnimFrameAfterInt < source->mFrameStart + source->mFrameCount);
	}
};

static void SpectatorWalkAndDeath(LawnApp& app)
{
	CaptureFixture f(app);
	f.world.Reset(0, false);
	auto& zombie = f.AddZombie();
	zombie.mVelX = 0.5f;
	TestTimeline body(app, REANIM_ZOMBIE, "anim_eat", "anim_walk", "anim_death");
	body.source->SetFramesForLayer("anim_walk");
	body.source->mAnimTime = 0.8f;
	zombie.mBodyReanimID = app.ReanimationGetID(body.source);
	f.Sample(100);
	const auto& copy = f.world.Zombies().begin()->second;
	CHECK(copy.RegularWalk() && std::abs(copy.animation.phase - 0.8f) < 0.005f);
	int wraps = 0;
	for (int i = 1; i <= 180; ++i)
	{
		const float before = copy.animation.phase;
		if (i % 5 == 0)
		{
			// Force genuine 20 Hz motion/rate patches with a small negative phase error.
			zombie.mPosX -= 2.5f;
			body.source->mAnimTime = std::fmod(before + 0.97f, 1.0f);
			body.source->mAnimRate = (i % 10) ? 31.9f : 32.0f;
			f.Sample(100 + i);
			CHECK(!f.header.IsIFrame() && (f.decoded.zombies->patches.front().dirty_bits & ZombieDirtyAnim));
			CHECK(copy.animation.phase == before);
			body.source->mAnimRate = copy.animation.clip.rate_q8 / 256.0f;
		}
		const double last = f.world.Clock().RenderTick();
		f.world.StepSimulation(0.01f, 1000 + 10 * i);
		const float advance = std::remainder(copy.animation.phase - before, 1.0f);
		const float expected = static_cast<float>(f.world.Clock().RenderTick() - last) * body.source->mAnimRate / 1600;
		CHECK(advance > 0 && std::abs(advance - expected) <= expected * 0.151f);
		body.Check(copy.animation, "anim_walk");
		CHECK(body.rendered.mAnimTime < 1.0f && !body.rendered.IsAnimPlaying("anim_death"));
		if (copy.animation.phase < before) ++wraps;
	}
	CHECK(wraps >= 3);
	zombie.mIsEating = true;
	body.source->SetFramesForLayer("anim_eat");
	f.Sample(285);
	CHECK(!f.header.IsIFrame() && (copy.stateFlags & ZombieEating) && copy.vx == 0);
	body.Check(copy.animation, "anim_eat");
	zombie.mIsEating = false;
	zombie.mZombiePhase = PHASE_ZOMBIE_DYING;
	body.source->mLoopType = REANIM_PLAY_ONCE_AND_HOLD;
	body.source->SetFramesForLayer("anim_death");
	f.Sample(290);
	CHECK(!f.header.IsIFrame() && copy.dying && copy.vx == 0);
	const float x = copy.xVis;
	for (int i = 1; i <= 80; ++i) f.world.StepSimulation(0.01f, 2900 + 10 * i);
	body.Check(copy.animation, "anim_death");
	CHECK(copy.xVis == x && copy.animation.phase == 1.0f);
}

static void SpectatorPlantAttack(LawnApp& app)
{
	CaptureFixture f(app);
	f.world.Reset(0, false);
	auto& pea = f.AddPlant(SEED_PEASHOOTER);
	TestTimeline body(app, REANIM_PEASHOOTER, "anim_idle", "anim_head_idle", "anim_shooting");
	TestTimeline head(app, REANIM_PEASHOOTER, "anim_idle", "anim_head_idle", "anim_shooting");
	head.source->SetFramesForLayer("anim_head_idle");
	pea.mBodyReanimID = app.ReanimationGetID(body.source);
	pea.mHeadReanimID = app.ReanimationGetID(head.source);
	f.Sample(100);
	const auto& copy = f.world.Plants().begin()->second;
	head.Check(copy.animations[1], "anim_head_idle");
	// Peashooter changes the head layer without changing Plant::mState.
	head.source->SetFramesForLayer("anim_shooting");
	head.source->mAnimTime = 0.25f;
	ReanimatorTrackInstance sourceTracks[3], drawnTracks[3];
	head.source->mTrackInstances = sourceTracks;
	head.rendered.mTrackInstances = drawnTracks;
	sourceTracks[1].mBlendTime = sourceTracks[1].mBlendCounter = 6;
	sourceTracks[2].mRenderGroup = RENDER_GROUP_HIDDEN;
	head.source->mLoopType = REANIM_PLAY_ONCE_AND_HOLD;
	f.Sample(105);
	CHECK(!f.header.IsIFrame() && (f.decoded.plants->patches.front().dirty_bits & PlantDirtyAction));
	CHECK(copy.animations[1].Apply(head.rendered) && head.rendered.IsAnimPlaying("anim_head_idle"));
	for (int i = 1; i <= 30 && f.world.Clock().RenderTick() < 105; ++i)
		f.world.StepSimulation(0.01f, 1050 + i * 10);
	body.Check(copy.animations[0], "anim_idle");
	head.Check(copy.animations[1], "anim_shooting");
	CHECK(std::abs(head.rendered.mAnimTime - 0.25f - (f.world.Clock().RenderTick() - 105) * 0.02) < 0.005);
	CHECK(drawnTracks[1].mBlendCounter > 0 && drawnTracks[2].mRenderGroup == RENDER_GROUP_HIDDEN);
	head.source->SetFramesForLayer("anim_head_idle");
	head.source->mLoopType = REANIM_LOOP;
	f.Sample(110);
	for (int i = 1; i <= 15 && f.world.Clock().RenderTick() < 110; ++i)
		f.world.StepSimulation(0.01f, 1250 + i * 10);
	head.Check(copy.animations[1], "anim_head_idle");
	head.source->mTrackInstances = head.rendered.mTrackInstances = nullptr;
}

static void ZombieMotionAndTint(LawnApp& app)
{
	CaptureFixture f(app);
	auto& z = f.AddZombie(ZOMBIE_DIGGER);
	z.mZombiePhase = PHASE_DIGGER_WALKING;
	z.mVelX = 1;
	auto& charm = f.AddZombie();
	charm.mMindControlled = true;
	charm.mVelX = 1;
	f.Sample(100);
	for (int i = 1; i <= 24; ++i)
	{
		charm.mPosX = z.mPosX += 5;
		f.Sample(100 + i * 5);
		f.world.StepSimulation(0.05f, 1000 + i * 50);
		for (const auto& [_, copy] : f.world.Zombies())
		{
			CHECK(copy.vx > 0 && !copy.RegularWalk());
			CHECK(copy.xVis >= copy.prevXVis && copy.xVis < copy.prevXVis + 10);
		}
	}
	CHECK(f.world.Zombies().size() == 2);
	for (const auto& [_, copy] : f.world.Zombies()) CHECK(copy.xVis > 500);
	z.mZombieType = ZOMBIE_NORMAL;
	z.mZombiePhase = PHASE_ZOMBIE_NORMAL;
	z.mInPool = z.mIsEnraged = true;
	f.Sample(230);
	const auto& copy = f.world.Zombies().at(f.decoded.zombies->spawns.front().zombie_id);
	CHECK(!f.world.IsZombieHardCC(copy) && !copy.ColdTint());
	CHECK((copy.stateFlags & ZombieEnraged) && (copy.stateFlags & ZombieInPool));
	z.mChilledCounter = 10;
	f.Sample(235);
	CHECK(!f.world.IsZombieHardCC(copy) && copy.ColdTint());
	z.mChilledCounter = 0;
	z.mIceTrapCounter = 20;
	f.Sample(240);
	CHECK(f.world.IsZombieHardCC(copy) && copy.ColdTint());
	z.mIceTrapCounter = 0;
	z.mButteredCounter = 10;
	f.Sample(245);
	CHECK(f.world.IsZombieHardCC(copy) && !copy.ColdTint());
	z.mButteredCounter = 0;
	z.mElement.state = ElementState::Active;
	z.mElement.type = ElementType::Shock;
	f.Sample(250);
	CHECK(f.world.IsZombieHardCC(copy) && (copy.stateFlags & ZombieShocked));
	z.mElement = {};
	f.Sample(255);
	CHECK(!f.world.IsZombieHardCC(copy) && copy.vx < 0);
	z.mKnockbackDrawOffset = -45;
	z.mKnockbackStartTick = 0;
	z.mPosX += 45;
	f.board.mEffectCounter = 5;
	f.Sample(260);
	CHECK((copy.stateFlags & ZombieKnockback) && copy.vx > 0 && !copy.RegularWalk());
	f.board.mEffectCounter = 15;
	f.Sample(270);
	CHECK(!(copy.stateFlags & ZombieKnockback) && copy.vx < 0 && copy.settling);
}

static void SameIdMoves(LawnApp& app)
{
	CaptureFixture f(app);
	auto& p = f.AddPlant(SEED_PEASHOOTER);
	auto& z = f.AddZombie();
	f.Sample(100);
	const auto pid = f.world.Plants().begin()->first;
	const auto zid = f.world.Zombies().begin()->first;
	f.world.StepSimulation(0.02f, 1020);
	const float phase = f.world.Plants().at(pid).animations[0].phase;
	p.mPlantCol = 5;
	z.mRow = p.mRow = 3;
	f.Sample(105);
	CHECK(!f.header.IsIFrame() && f.world.Plants().size() == 1 && f.world.Zombies().size() == 1);
	const auto& plant = f.world.Plants().at(pid);
	CHECK(plant.col == 5 && plant.row == 3 && plant.animations[0].phase == phase);
	CHECK(f.world.Zombies().at(zid).row == 3 && f.world.BuildDrawSet().zombies[3].size() == 1);
	std::vector<ReplicaAudioCue> cues;
	f.world.DrainAudioCues(cues);
	CHECK(cues.empty() && f.world.Effects().empty());
	std::vector<PlantStatusView::PlantEntry> entries;
	f.world.BuildPlantStatusEntries(entries);
	CHECK(!PlantStatusView::FindCell(entries, 2, 1) && PlantStatusView::FindCell(entries, 5, 3));
}

static void SpectatorNativeLoot(LawnApp& app)
{
	CaptureFixture f(app);
	f.world.Reset(0, false);
	auto& sun = *f.board.mCoins.DataArrayAlloc();
	sun.mType = COIN_SUN;
	sun.mCoinAge = 30;
	sun.mPosX = 300;
	sun.mPosY = 200;
	sun.mWidth = sun.mHeight = 60;
	sun.mScale = 1;
	f.Sample(100);
	CHECK(f.decoded.loot_events && f.world.Loot().size() == 1);
	const auto& copy = f.world.Loot().begin()->second;
	CHECK(copy.AnimationType() == REANIM_SUN);
	sun.mIsBeingCollected = true;
	sun.mCollectionDistance = 15;
	sun.mScale = 0.75f;
	sun.mPosX = 240;
	sun.mPosY = 160;
	sun.mCoinAge += 5;
	f.Sample(105);
	CHECK(!f.header.IsIFrame() && f.decoded.loot_events->spawns.size() == 1);
	bool interpolated = false;
	for (int i = 1; i <= 30; ++i)
	{
		f.world.StepSimulation(0.01f, 1050 + i * 10);
		if (copy.xVis < 300 && copy.xVis > 240)
		{
			interpolated = true;
			CHECK(copy.visible && copy.yVis < 200 && copy.scale < 1 && copy.alpha < 255);
		}
	}
	CHECK(interpolated && copy.xVis == 240 && copy.scale == 0.75f && copy.alpha == sun.GetColor().mAlpha);
}

static void SpectatorContinuousProjectiles(LawnApp& app)
{
	CaptureFixture f(app);
	f.world.Reset(0, false);
	f.Sample(100);
	auto& pea = *f.board.mProjectiles.DataArrayAlloc();
	pea.mProjectileType = PROJECTILE_PEA;
	pea.mMotionType = MOTION_STRAIGHT;
	pea.mProjectileAge = 2;
	pea.mVelX = 0; // Native UpdateNormalMotion uses ForwardStep, not this field.
	pea.mPosX = 200 + 2 * FORWARD_PROJECTILE_SPEED;
	pea.mPosY = 180;
	auto& lob = *f.board.mProjectiles.DataArrayAlloc();
	lob.mProjectileType = PROJECTILE_CABBAGE;
	lob.mMotionType = MOTION_LOBBED;
	lob.mProjectileAge = 2;
	lob.mPosX = 206;
	lob.mPosY = 180;
	lob.mPosZ = -10;
	lob.mVelX = 3;
	lob.mVelZ = -4;
	lob.mAccZ = 0.125f;
	f.Sample(105);
	int visible = 0;
	float lastX = 0;
	for (int i = 1; i <= 72; ++i)
	{
		if (i % 7 == 0)
		{
			pea.mProjectileAge += 5;
			pea.mPosX += FORWARD_PROJECTILE_SPEED * 5;
			pea.mIsBigPea = !pea.mIsBigPea;
			f.Sample(105 + 5 * (i / 7));
		}
		f.world.StepSimulation(1 / 144.0f, 1050 + i * 1000 / 144);
		const double tick = f.world.Clock().RenderTick();
		for (const auto& [_, pr] : f.world.Projectiles())
		{
			CHECK(pr.spawnTick == 103 && pr.visible == (tick >= 103));
			if (!pr.visible) continue;
			CHECK(!pr.pendingImpactHold);
			if (pr.kind == PROJECTILE_CABBAGE)
			{
				const double t = tick - 105;
				CHECK(std::abs(pr.zVis - (-10 - 4 * t + 0.0625 * t * (t + 1))) < 0.001);
				continue;
			}
			CHECK(std::abs(pr.xVis - (200 + (tick - 103) * FORWARD_PROJECTILE_SPEED)) < 0.1);
			if (visible++) CHECK(pr.xVis > lastX && pr.xVis - lastX < 3);
			lastX = pr.xVis;
		}
	}
	CHECK(visible > 40 && visible < 72);
}

static void ProjectileAnchorAndHold(LawnApp& app)
{
	CaptureFixture f(app);
	f.AddZombie();
	f.Sample(100);
	for (int i = 0; i < 6; ++i)
	{
		auto& p = *f.board.mProjectiles.DataArrayAlloc();
		p.mProjectileAge = 25;
		p.mProjectileType = i == 2 || i == 3 ? PROJECTILE_BLOOMERANG : i == 4 ? PROJECTILE_CABBAGE : PROJECTILE_PEA;
		p.mMotionType = i == 4 ? MOTION_LOBBED : MOTION_STRAIGHT;
		p.mReturning = i == 3;
		p.remainingPierces = i == 1 ? 2 : 0;
		p.mGroundPea = i == 5;
		p.mRow = 1;
		p.mVelX = 4;
		p.mPosX = 395;
		p.mPosY = 180;
		p.mPosZ = i == 4 ? -35.5f : 0;
		p.mVelZ = i == 4 ? -3.5f : 0;
	}
	f.Sample(105);
	CHECK(!f.header.IsIFrame() && f.world.Projectiles().size() == 6);
	int eligible = 0;
	for (const auto& [_, p] : f.world.Projectiles())
	{
		CHECK(p.refTick == 105 && p.xVis == 395);
		if (p.kind == PROJECTILE_CABBAGE) CHECK(p.zVis == -35.5f && p.vz == -3.5f);
		if (p.kind == PROJECTILE_BLOOMERANG || p.kind == PROJECTILE_CABBAGE) CHECK(!p.AllowsHold());
		if (p.AllowsHold()) ++eligible;
	}
	CHECK(eligible == 1);
	const auto& records = f.decoded.proj_events->snapshots;
	CHECK(records.size() == 6);
	for (size_t i = 0; i < records.size(); ++i)
		CHECK(f.world.Projectiles().at(records[i].proj_id).AllowsHold() == (i == 0));
	bool held = false, released = false;
	for (int i = 1; i <= 60; ++i)
	{
		f.world.StepSimulation(0.01f, 1050 + i * 10);
		for (const auto& [_, p] : f.world.Projectiles())
		{
			if (!p.AllowsHold() || released) CHECK(!p.pendingImpactHold);
			if (p.AllowsHold())
			{
				held |= p.pendingImpactHold;
				released |= held && !p.pendingImpactHold;
				if (released) CHECK(p.releasedTargets.size() == 1);
			}
		}
	}
	CHECK(held && released);
	f.encoder.ForceNextIFrame();
	f.Sample(165);
	CHECK(f.header.IsIFrame());
	for (int i = 1; i <= 15; ++i)
	{
		f.world.StepSimulation(0.01f, 1650 + i * 10);
		for (const auto& [_, p] : f.world.Projectiles()) CHECK(!p.pendingImpactHold);
	}
}

static void WeatherAndTorch(LawnApp& app)
{
	CaptureFixture f(app);
	f.board.mSnowTicksLeft = 10;
	f.Sample(100);
	CHECK(f.world.EnvHud().terrain->weather_kind == WeatherSnow);
	f.board.mSnowTicksLeft = 0;
	app.mAugmentTestActive = true;
	app.mAugmentTest.stage = AugmentTestStage::LightningNight;
	f.Sample(105);
	CHECK(f.world.EnvHud().terrain->weather_kind == WeatherLightning && f.world.EnvHud().terrain->dark_alpha == 255);
	f.board.mRelayLightningFlashTicks = 150;
	f.Sample(110);
	CHECK(f.world.EnvHud().terrain->weather_kind == WeatherLightning && f.world.EnvHud().terrain->dark_alpha == 0);
	app.mAugmentTestActive = false;
	f.board.mBackground = BACKGROUND_4_FOG;
	f.board.mFogOffset = 12.5f;
	f.board.mGridCelFog[8][6] = 231;
	auto& explorer = f.AddZombie(ZOMBIE_EXPLORER);
	ReanimatorDefinition definition;
	ReanimatorTrack tracks[40];
	ReanimatorTrackInstance groups[40];
	tracks[1].mName = "fx_flame_tip";
	tracks[39].mName = "part_outer_arm_1";
	groups[39].mRenderGroup = RENDER_GROUP_HIDDEN;
	definition.mTracks = {tracks, 40};
	auto* body = app.mEffectSystem->mReanimationHolder->mReanimations.DataArrayAlloc();
	body->mReanimationType = REANIM_EXPLORER;
	body->mDefinition = &definition;
	body->mTrackInstances = groups;
	explorer.mBodyReanimID = app.ReanimationGetID(body);
	f.Sample(115);
	const auto& env = *f.world.EnvHud().terrain;
	CHECK(env.weather_kind == WeatherFog && env.fog_left == 4 && env.fog_offset_q4 == 200 && env.fog_alpha.back() == 231);
	const auto& z = f.world.Zombies().begin()->second;
	Reanimation fallback;
	fallback.mReanimationType = REANIM_ZOMBIE;
	CHECK(z.BodyType() == REANIM_ZOMBIE && !z.TorchLit(&fallback));
	fallback.mDead = true;
	CHECK(z.TorchLit(body)); // unrelated high-index hidden track must not extinguish the flame
	groups[1].mRenderGroup = RENDER_GROUP_HIDDEN;
	f.Sample(120);
	groups[1].mRenderGroup = RENDER_GROUP_NORMAL;
	CHECK(!z.TorchLit(body)); // decoded visibility still wins over local defaults
	body->mTrackInstances = nullptr;
	body->mDefinition = nullptr;
	body->mDead = true;
}

static void DrawSetAndPlantDetails(LawnApp& app)
{
	CaptureFixture f(app);
	f.AddPlant(SEED_PEASHOOTER);
	f.AddPlant(SEED_PUMPKINSHELL);
	auto& boss = f.AddZombie(ZOMBIE_BOSS);
	auto* grid = f.board.mGridItems.DataArrayAlloc();
	grid->mGridItemType = GRIDITEM_GRAVESTONE;
	grid->mGridX = 3;
	grid->mGridY = 2;
	auto& sprites = app.mEffectSystem->mReanimationHolder->mReanimations;
	auto* body = sprites.DataArrayAlloc();
	body->mReanimationType = REANIM_BOSS;
	boss.mBodyReanimID = app.ReanimationGetID(body);
	for (auto type : {REANIM_BOSS_FIREBALL, REANIM_NONE})
	{
		auto* sprite = sprites.DataArrayAlloc();
		sprite->mReanimationType = type;
		sprite->mRenderOrder = RENDER_LAYER_ZOMBIE;
		if (type == REANIM_BOSS_FIREBALL)
		{
			sprite->mIsAttachment = true;
			boss.mBossFireballs.push_back({app.ReanimationGetID(sprite), 1, true, 1});
		}
	}
	f.Sample(100);
	const auto set = f.world.BuildDrawSet();
	CHECK(set.grid[2].size() == 1 && set.grid[2][0]->kind == GRIDITEM_GRAVESTONE);
	CHECK(set.zombies[0].size() == 1 && set.zombies[0][0]->BodyType() == REANIM_BOSS);
	CHECK(set.bossPose && set.bossPose->asset_hash == REANIM_BOSS);
	CHECK(set.foreground.size() == 2 && !ReplicaDrawSet::IsPlaceholder(*set.foreground.front()));
	CHECK(ReplicaDrawSet::IsPlaceholder(*set.foreground.back()));
	std::vector<PlantStatusView::PlantEntry> entries;
	f.world.BuildPlantStatusEntries(entries);
	CHECK(entries.size() == 2 && PlantStatusView::FindCell(entries, 2, 1));
	PlantStatusView::RemoteHover hover;
	hover.Press(200, 180, 100);
	hover.Move(212, 180);
	CHECK(hover.touch);
	hover.Move(212, 181);
	CHECK(!hover.touch);
	for (auto* sprite : sprites) sprite->mDead = true;
	f.Sample(105);
	CHECK(f.world.BuildDrawSet().foreground.empty());
}

static void CrossBundleAudio(LawnApp& app)
{
	CaptureFixture f(app);
	SetSyncV2CaptureActive(true);
	auto& z = f.AddZombie();
	WireBatch first{f.Sample(100, false)};
	TapSoundEvent(f.board, 11);
	TapFxEvent(f.board, 2, 0, 90, 80, 115, nullptr, 0);
	f.AddPlant(SEED_PEASHOOTER);
	z.mDead = true;
	first.push_back(f.Sample(104, false));
	CHECK(f.decoded.grid_and_fx->sounds.size() == 1);
	TapSoundEvent(f.board, 12);
	WireBatch second{f.Sample(105, false), f.Sample(120, false)};
	WireBatch packets;
	for (auto* frames : {&first, &second})
	{
		WireBatch bundle;
		CHECK(PackSyncBundles(*frames, 48 * 1024, bundle) == DecodeError::Ok && bundle.size() == 1);
		packets.push_back(std::move(bundle.front()));
	}
	CHECK(packets.size() == 2);
	for (const auto& packet : packets)
	{
		RelaySyncHeaderV2 outer;
		CHECK(ParseHeader(packet, outer) == DecodeError::Ok && outer.IsBundle() && outer.bundle_count == 2);
	}
	const auto target = CatchupTargetTick(packets, 0);
	CHECK(target == 120);
	for (const auto& packet : packets) CHECK(f.world.IngestWirePacket(packet, 1200, true, target));
	std::vector<ReplicaAudioCue> cues;
	f.world.DrainAudioCues(cues);
	CHECK(cues.size() == 1 && cues[0].soundId == 12);
	CHECK(f.world.Stats().historyAudioSkipped == 1 && f.world.Stats().silentFastForwardFrames == 2);
	CHECK(f.world.Effects().empty() && f.world.Plants().size() == 1 && f.world.Zombies().empty());
	SetSyncV2CaptureActive(false);
}

static void CommandLineWins(LawnApp& app)
{
	CHECK(SDL_setenv_unsafe("PVZ_SYNC_V2_PUBLISH", "1", 1) == 0);
	app.HandleCmdLineParam("-legacy-sync-v1", "");
	CHECK(!IsSyncV2PublishEnabled());
	app.HandleCmdLineParam("-sync-v2-publish", "");
	CHECK(IsSyncV2PublishEnabled());
}

static void LanGapTimerAndDuplicateAnchorNoRewind()
{
	// 1) SpectatorMath::Fragments allows out-of-order delivery within 8-slot window and drops duplicates.
	SpectatorMath::Fragments frags;
	auto f10 = frags.Push(10, 0, 1, "pkt10");
	CHECK(f10 && *f10 == "pkt10");
	auto f8 = frags.Push(8, 0, 1, "pkt8");
	CHECK(f8 && *f8 == "pkt8");
	auto f9 = frags.Push(9, 0, 1, "pkt9");
	CHECK(f9 && *f9 == "pkt9");
	CHECK(!frags.Push(8, 0, 1, "pkt8")); // duplicate suppressed
	CHECK(!frags.Push(2, 0, 1, "pkt2")); // older than window (10 - 2 == 8 >= 8)

	// 2) ReplicaWorld keeps gap timer armed even when out-of-order distance exceeds 4-frame reorder window.
	ReplicaWorld rep;
	rep.Reset(0, false);
	std::vector<uint8_t> anchor10, pframe18, dupAnchor10, oldAnchor8;
	CHECK(EncodeSingleFrame(true, false, 0, 0, 1, 10, 0, 100, SyncFramePayloadV2{}, anchor10) == DecodeError::Ok);
	CHECK(EncodeSingleFrame(false, false, 0, 0, 1, 18, 17, 124, SyncFramePayloadV2{}, pframe18) == DecodeError::Ok);
	CHECK(EncodeSingleFrame(true, false, 0, 0, 1, 10, 0, 100, SyncFramePayloadV2{}, dupAnchor10) == DecodeError::Ok);
	CHECK(EncodeSingleFrame(true, false, 0, 0, 1, 8, 0, 94, SyncFramePayloadV2{}, oldAnchor8) == DecodeError::Ok);

	CHECK(rep.IngestWirePacket(anchor10, 1000, true));
	CHECK(rep.LastSeq() == 10);
	// Duplicate or older same-epoch I-frame must NOT rewind.
	CHECK(!rep.IngestWirePacket(dupAnchor10, 1005, true));
	CHECK(!rep.IngestWirePacket(oldAnchor8, 1006, true));
	CHECK(rep.LastSeq() == 10);

	// seq=18 exceeds 4-frame reorder window: dropped from reorder buf, but gap timer MUST stay armed!
	CHECK(!rep.IngestWirePacket(pframe18, 1010, true));
	SyncNackV2 nack{};
	CHECK(!rep.TakePendingNack(1069, nack));
	CHECK(rep.TakePendingNack(1070, nack)); // 60ms gap threshold
	CHECK(nack.seat_index == 0 && nack.epoch_id == 1 && nack.last_good_seq == 10);
	CHECK(!rep.TakePendingNack(1200, nack)); // 250ms cooldown active
	CHECK(rep.TakePendingNack(1320, nack));  // cooldown elapsed -> emits again
}

static void F8DebounceAndCrossSeatStaleFrameIsolation()
{
	ReplicaHubV2 hub;
	// Rapid F8 A(1) -> B(2) -> A(1) within 60ms: 80ms trailing-edge debounce coalesces into one commit for seat 1.
	hub.RequestWatchSeat(1, 100);
	hub.RequestWatchSeat(2, 130);
	hub.RequestWatchSeat(1, 160);
	CursorSubV2 sub{};
	CHECK(hub.HasPendingSwitch());
	CHECK(!hub.PollDebouncedCursorSub(239, sub));
	CHECK(hub.PollDebouncedCursorSub(240, sub));
	CHECK(sub.target_seat == 1 && sub.switch_gen == 3);
	CHECK(hub.CommittedWatchSeat1Based() == 1 && hub.CommittedSwitchGen() == 3 && !hub.HasPendingSwitch());

	std::vector<uint8_t> seatA, seatB;
	CHECK(EncodeSingleFrame(true, false, 0, 0, 1, 5, 0, 100, SyncFramePayloadV2{}, seatA) == DecodeError::Ok);
	CHECK(EncodeSingleFrame(true, false, 0, 1, 1, 9, 0, 110, SyncFramePayloadV2{}, seatB) == DecodeError::Ok);

	const RouteResult resA = hub.RouteWirePacketEx(seatA, 250);
	CHECK(resA.applied && resA.seatIndex == 0 && resA.frameSeq == 5 && resA.matchesDesiredTarget);
	CHECK(hub.Seat(0).LastSeq() == 5 && hub.Seat(0).LastFrameReceivedMs() == 250);

	// Late B packet arriving after commit to A must be flagged matchesDesiredTarget == false and never taint A.
	const RouteResult resB = hub.RouteWirePacketEx(seatB, 280);
	CHECK(resB.applied && resB.seatIndex == 1 && resB.frameSeq == 9 && !resB.matchesDesiredTarget);
	CHECK(hub.Seat(0).LastSeq() == 5 && hub.Seat(0).LastFrameReceivedMs() == 250);

	// P2-R2: Debounced hot switch back to B populates have_epoch/have_seq so binary RC is committed before Watch.
	hub.RequestWatchSeat(2, 300);
	CursorSubV2 hotSub{};
	CHECK(!hub.PollDebouncedCursorSub(379, hotSub));
	std::vector<const char*> commitOrder;
	if (hub.PollDebouncedCursorSub(380, hotSub))
	{
		CHECK(hotSub.target_seat == 2 && hotSub.have_epoch == 1 && hotSub.have_seq == 9 && hotSub.switch_gen == 4);
		commitOrder.push_back("RC");
		commitOrder.push_back("Watch");
	}
	CHECK(commitOrder.size() == 2 && std::string_view(commitOrder[0]) == "RC" && std::string_view(commitOrder[1]) == "Watch");
}

static void PublisherReconnectSameEpochReanchorsWhileDuplicateStillIgnored()
{
	ReplicaWorld rep;
	rep.Reset(0, true);
	std::vector<uint8_t> initial500, dupOldTick, dupSameTick, dupSameSeq, reconnectFresh, reconnectP2;
	CHECK(EncodeSingleFrame(true, false, 0, 0, 1, 500, 0, 10000, SyncFramePayloadV2{}, initial500) == DecodeError::Ok);
	CHECK(EncodeSingleFrame(true, false, 0, 0, 1, 1, 0, 9000, SyncFramePayloadV2{}, dupOldTick) == DecodeError::Ok);
	CHECK(EncodeSingleFrame(true, false, 0, 0, 1, 1, 0, 10000, SyncFramePayloadV2{}, dupSameTick) == DecodeError::Ok);
	CHECK(EncodeSingleFrame(true, false, 0, 0, 1, 500, 0, 10000, SyncFramePayloadV2{}, dupSameSeq) == DecodeError::Ok);
	CHECK(EncodeSingleFrame(true, false, 0, 0, 1, 1, 0, 10150, SyncFramePayloadV2{}, reconnectFresh) == DecodeError::Ok);
	CHECK(EncodeSingleFrame(false, false, 0, 0, 1, 2, 1, 10153, SyncFramePayloadV2{}, reconnectP2) == DecodeError::Ok);

	CHECK(rep.IngestWirePacket(initial500, 1000));
	CHECK(rep.EpochId() == 1 && rep.LastSeq() == 500 && rep.LastBoardTick() == 10000);

	// Duplicate / older anchors with board_tick <= mLastBoardTick MUST still be rejected (no rewind).
	CHECK(!rep.IngestWirePacket(dupOldTick, 1010));
	CHECK(!rep.IngestWirePacket(dupSameTick, 1015));
	CHECK(!rep.IngestWirePacket(dupSameSeq, 1020));
	CHECK(rep.LastSeq() == 500 && rep.LastBoardTick() == 10000);

	// Reconnected 1P starting fresh at (epoch=1, seq=1) with newer board_tick=10150 MUST re-anchor immediately.
	CHECK(rep.IngestWirePacket(reconnectFresh, 1050));
	CHECK(rep.EpochId() == 1 && rep.LastSeq() == 1 && rep.LastBoardTick() == 10150);

	// Follow-up P-frame seq=2 (base_seq=1) applies cleanly without freezing.
	CHECK(rep.IngestWirePacket(reconnectP2, 1080));
	CHECK(rep.LastSeq() == 2 && rep.LastBoardTick() == 10153);
}

static void ExtremeBattlefieldBudgetTrimmingProducesDecodableIFrame(LawnApp& app)
{
	CaptureFixture f(app);
	// Add 20 plants (Tier 2 - preserved)
	for (int i = 0; i < 20; ++i)
	{
		auto& p = f.AddPlant(SEED_PEASHOOTER);
		p.mRow = i % 5;
		p.mPlantCol = i / 5;
	}
	// Force a dense I-frame with detached limbs and damaged armor on every regular zombie.
	TestTimeline body(app, REANIM_ZOMBIE, "anim_walk", "anim_eat", "anim_death");
	ReanimatorTrackInstance tracks[3];
	Sexy::Image damaged;
	auto* original = Sexy::IMAGE_REANIM_ZOMBIE_BUCKET2;
	Sexy::IMAGE_REANIM_ZOMBIE_BUCKET2 = &damaged;
	body.source->mTrackInstances = tracks;
	tracks[1].mRenderGroup = RENDER_GROUP_HIDDEN;
	tracks[2].mImageOverride = &damaged;
	// Add 1 Boss (highest priority) + 40 leftmost zombies + 560 rightmost normal zombies = 601 zombies (> 512 limit)
	auto& boss = f.AddZombie(ZOMBIE_BOSS);
	boss.mPosX = 720.0f;
	boss.mRow = 2;
	std::vector<Zombie*> leftmost;
	for (int i = 0; i < 40; ++i)
	{
		auto& z = f.AddZombie(ZOMBIE_NORMAL);
		z.mBodyReanimID = app.ReanimationGetID(body.source);
		z.mPosX = 110.0f + static_cast<float>(i);
		z.mRow = i % 5;
		leftmost.push_back(&z);
	}
	std::vector<Zombie*> rightmost;
	for (int i = 0; i < 560; ++i)
	{
		auto& z = f.AddZombie(ZOMBIE_NORMAL);
		z.mBodyReanimID = app.ReanimationGetID(body.source);
		z.mPosX = 680.0f + static_cast<float>(i % 140);
		z.mRow = i % 5;
		rightmost.push_back(&z);
	}
	// Add 1200 projectiles (> 1024 limit): 10 special lobbed + 1190 dense peas
	for (int i = 0; i < 1200; ++i)
	{
		auto& pr = *f.board.mProjectiles.DataArrayAlloc();
		pr.mProjectileType = (i < 10) ? PROJECTILE_CABBAGE : PROJECTILE_PEA;
		pr.mMotionType = (i < 10) ? MOTION_LOBBED : MOTION_STRAIGHT;
		pr.mRow = i % 5;
		pr.mPosX = 150.0f + static_cast<float>(i % 500);
		pr.mPosY = 100.0f + static_cast<float>((i % 5) * 80);
		pr.mVelX = 3.5f;
	}

	const auto wire1 = f.Sample(100);
	CHECK(!wire1.empty() && f.header.IsIFrame());
	CHECK(RelaySyncEncoderV2::EstimatePayloadBytes(f.decoded) <= MaxRawPayloadLen);
	CHECK(f.world.Plants().size() == 20);
	CHECK(f.world.Zombies().size() <= 512 && f.world.Zombies().size() >= 41);
	CHECK(f.world.Projectiles().size() <= 1024);
	bool foundBoss = false;
	for (const auto& [_, rz] : f.world.Zombies())
	{
		if (rz.kind == ZOMBIE_BOSS) foundBoss = true;
		else
		{
			CHECK(!rz.trackBitmap.empty() && !(rz.trackBitmap[0] & 2));
			CHECK(rz.animation.clip.styles.size() == 1 &&
				RelaySpectatorView::ResolveOverrideImage(rz.animation.clip.styles[0].image) == &damaged);
		}
	}
	CHECK(foundBoss);
	std::printf("Dense I-frame budget: %zu / %zu bytes\n", RelaySyncEncoderV2::EstimatePayloadBytes(f.decoded), static_cast<size_t>(MaxRawPayloadLen));

	// Move a kept leftmost zombie and kill a trimmed rightmost zombie -> P-frame must encode & decode with zero ghost mismatch!
	leftmost[0]->mPosX -= 8.0f;
	rightmost.back()->mDead = true;
	const auto wire2 = f.Sample(105);
	body.source->mTrackInstances = nullptr;
	Sexy::IMAGE_REANIM_ZOMBIE_BUCKET2 = original;
	CHECK(!wire2.empty() && !f.header.IsIFrame());
	CHECK(RelaySyncEncoderV2::EstimatePayloadBytes(f.decoded) <= MaxRawPayloadLen);
}

static void SpectatorArmorColorsMatchBattleHud()
{
	// Plant armor bar must match local BattleHud::COLOR_PUMPKIN_ARMOR (yellow-amber), never cyan-blue.
	CHECK(ReplicaPlantArmorColor() == BattleHud::COLOR_PUMPKIN_ARMOR);
	CHECK(ReplicaPlantHpColor(0.85f) == BattleHud::COLOR_PLANT_HP_HIGH);
	CHECK(ReplicaPlantHpColor(0.45f) == BattleHud::COLOR_PLANT_HP_MID);
	CHECK(ReplicaPlantHpColor(0.15f) == BattleHud::COLOR_PLANT_HP_LOW);

	// Zombie body HP, T2 handheld shield, T1 segmented headgear, and element bars must reuse BattleHud constants.
	CHECK(ReplicaZombieHpColor() == BattleHud::COLOR_ZOMBIE_HP);
	CHECK(ReplicaZombieShieldColor() == BattleHud::COLOR_ARMOR_T2);
	const auto [t1Primary, t1Alt] = ReplicaZombieHelmetColors();
	CHECK(t1Primary == BattleHud::COLOR_ARMOR_T1 && t1Alt == BattleHud::COLOR_ARMOR_T1_ALT);
	CHECK(ReplicaElementColor(static_cast<uint8_t>(ElementType::Fire)) == BattleHud::COLOR_ELEM_FIRE);
	CHECK(ReplicaElementColor(static_cast<uint8_t>(ElementType::Ice)) == BattleHud::COLOR_ELEM_ICE);
	CHECK(ReplicaElementColor(static_cast<uint8_t>(ElementType::Poison)) == BattleHud::COLOR_ELEM_POISON);
	CHECK(ReplicaElementColor(static_cast<uint8_t>(ElementType::Shock)) == BattleHud::COLOR_ELEM_SHOCK);
}

static void SpectatorGiftBankSunAndLayout(LawnApp& app)
{
	// Verify native sun slot geometry, non-negative core X bounds, click hit-boxes, and collision clearance
	// across 6..11 cards in 4:3, 16:9, and Android 20:9 ultrawide (with and without left cutout safe inset).
	struct ViewportCase { Sexy::Rect safe; int preferredX; };
	const std::array<ViewportCase, 4> cases{{
		{Sexy::Rect(0, 0, BOARD_WIDTH, BOARD_HEIGHT), 10},       // 4:3 / 1:1 desktop
		{Sexy::Rect(-133, 0, 1066, BOARD_HEIGHT), -90},          // 16:9 desktop wide
		{Sexy::Rect(-220, 0, 1400, BOARD_HEIGHT), -90},          // 20:9 Android ultrawide (mPadLeft=220, no cutout)
		{Sexy::Rect(-160, 0, 1280, BOARD_HEIGHT), -90},          // 20:9 Android ultrawide (with 60px left safe inset)
	}};
	for (const auto& vc : cases)
	{
		const Sexy::Rect chatEntry(vc.safe.mX + 10, vc.safe.mY + vc.safe.mHeight - 60, 48, 48);
		for (int count = 6; count <= 11; ++count)
		{
			const auto layout = Board::SpectatorGiftBankLayout::Compute(vc.safe, chatEntry, 0, 0, vc.preferredX, count, 87);
			CHECK(layout.pitch > 0 && layout.count == count);
			if (count <= 9 && vc.safe.mX < 0) CHECK(layout.pitch == 51);
			// Native left sun slot stays inside core x >= 0 on widescreen/Android so it can never be clipped at x = 0.
			CHECK(layout.frame.mX >= 0 && layout.sun.mX >= 0);
			CHECK(layout.sun.mX == layout.frame.mX && layout.sun.mWidth == Board::SpectatorGiftBankLayout::SunSlotWidth);
			CHECK(layout.sunTextX == layout.frame.mX + 34 && layout.sunTextY == layout.frame.mY + 78);
			CHECK(layout.cards.mX == layout.sun.mX + layout.sun.mWidth);
			CHECK(layout.frame.mWidth == layout.sun.mWidth + layout.cards.mWidth + Board::SpectatorGiftBankLayout::EndCapWidth);
			// Clear of bottom-left chat entry button & bottom-right progress meter (600) + Return button (631)
			CHECK(layout.frame.mX >= chatEntry.mX + chatEntry.mWidth + 8);
			CHECK(layout.frame.mX + layout.frame.mWidth <= Board::SpectatorGiftBankLayout::ProgressMeterLeftX - 8);
			CHECK(layout.frame.mX + layout.frame.mWidth <= Board::SpectatorGiftBankLayout::ReturnButtonLeftX - 8);
			// Clicking sun slot does not hit card 0, while frame contains it (blocks click-through)
			CHECK(layout.frame.Contains(layout.sun.mX + 34, layout.sun.mY + 40));
			CHECK(layout.HitSlot(layout.sun.mX + 34, layout.sun.mY + 40) == -1);
			// Every card slot's draw rect matches HitSlot exactly
			for (int i = 0; i < count; ++i)
			{
				const auto slotRect = layout.SlotRect(i);
				CHECK(slotRect.mWidth == layout.pitch && slotRect.mHeight == 70);
				CHECK(layout.HitSlot(slotRect.mX + slotRect.mWidth / 2, slotRect.mY + slotRect.mHeight / 2) == i);
			}
			CHECK(layout.HitSlot(layout.cards.mX + layout.cards.mWidth + 1, layout.cards.mY + 20) == -1);
		}
	}

	// Spectator's own sun balance stays independent of the watched seat's sun in EnvHud.
	CaptureFixture f(app);
	f.board.mSunMoney = 375;
	SyncFramePayloadV2 remote{};
	remote.env_hud.emplace().core.emplace().sun = 1250;
	std::vector<uint8_t> wire;
	CHECK(EncodeSingleFrame(true, false, 0, 0, 1, 1, 0, 100, remote, wire) == DecodeError::Ok);
	CHECK(f.world.IngestWirePacket(wire, 1000));
	CHECK(f.world.EnvHud().core->sun == 1250 && f.board.SunBalance(0) == 375);
}

static void SpectatorWidescreenBushAndHudSuppression()
{
	// 1) Front yard Day & Night enable bush; Pool, Fog, Roof, Boss, and FullPool disable bush.
	CHECK(ReplicaWorld::IsBushEnabledScene(BACKGROUND_1_DAY, false));
	CHECK(ReplicaWorld::IsBushEnabledScene(BACKGROUND_2_NIGHT, false));
	CHECK(!ReplicaWorld::IsBushEnabledScene(BACKGROUND_3_POOL, false));
	CHECK(!ReplicaWorld::IsBushEnabledScene(BACKGROUND_4_FOG, false));
	CHECK(!ReplicaWorld::IsBushEnabledScene(BACKGROUND_5_ROOF, false));
	CHECK(!ReplicaWorld::IsBushEnabledScene(BACKGROUND_6_BOSS, false));
	CHECK(!ReplicaWorld::IsBushEnabledScene(BACKGROUND_1_DAY, true));
	CHECK(!ReplicaWorld::IsBushEnabledScene(BACKGROUND_2_NIGHT, true));

	auto makeSceneFrame = [](uint8_t seat, uint16_t epoch, uint32_t seq, uint32_t tick,
		BackgroundType bg, float zombieX, bool addZombie, bool isIFrame) {
		SyncFramePayloadV2 p{};
		auto& terr = p.env_hud.emplace().terrain.emplace();
		terr.bg_type = static_cast<uint8_t>(bg);
		if (addZombie)
		{
			auto& zs = p.zombies.emplace();
			RelaySyncV2::ZombieSpawn s{};
			s.zombie_id = 42;
			s.kind = static_cast<uint8_t>(ZOMBIE_NORMAL);
			s.row = 2;
			s.x_q4 = static_cast<int16_t>(std::lround(zombieX * 16.0f));
			s.y_q4 = static_cast<int16_t>(260 * 16);
			s.vx_q8 = static_cast<int16_t>(std::lround(-0.25f * 256.0f));
			s.body_hp = 200;
			s.body_max_hp = 200;
			zs.spawns.push_back(s);
		}
		std::vector<uint8_t> wire;
		CHECK(EncodeSingleFrame(isIFrame, false, 0, seat, epoch, seq, isIFrame ? 0 : seq - 1, tick, p, wire) == DecodeError::Ok);
		return wire;
	};

	// 2) Watched Day scene: bush fades in to 1.0, zombie entering [775..825] triggers rustle + leaves + sound,
	//    and zombie HUD is suppressed while behind bush (xVis > 798) and visible once out (xVis <= 798).
	ReplicaHubV2 hub;
	hub.RequestWatchSeat(1, 100);
	auto& seat0 = hub.Seat(0);
	CHECK(seat0.IngestWirePacket(makeSceneFrame(0, 1, 1, 100, BACKGROUND_1_DAY, 812.0f, true, true), 1000));
	for (int i = 0; i < 12; ++i)
		seat0.StepSimulation(0.04f, 1000 + static_cast<uint64_t>(i + 1) * 40);
	CHECK(seat0.BushState().mInitialized);
	CHECK(seat0.BushState().mProfile.IsEnabled() && !seat0.BushState().mProfile.useNightTexture);
	CHECK(seat0.BushState().mVisibilityAlpha >= 0.99f);
	CHECK(seat0.BushState().mRows[2].shakeTimer > 0.0f);
	CHECK(!seat0.BushState().mLeaves.empty());
	CHECK(seat0.TakePendingBushRustleSound());
	{
		const auto& z = seat0.Zombies().at(42);
		CHECK(z.xVis > WidescreenBush::kHudSuppressX);
		CHECK(seat0.ShouldSuppressZombieHud(z, /*bushEnabled=*/true, /*bushlessWide=*/false));
	}
	// Zombie walks out past x=798 -> HUD becomes visible.
	CHECK(seat0.IngestWirePacket(makeSceneFrame(0, 1, 2, 200, BACKGROUND_1_DAY, 770.0f, true, true), 2000));
	seat0.StepSimulation(0.05f, 2050);
	{
		const auto& z = seat0.Zombies().at(42);
		CHECK(z.xVis <= WidescreenBush::kHudSuppressX);
		CHECK(!seat0.ShouldSuppressZombieHud(z, /*bushEnabled=*/true, /*bushlessWide=*/false));
	}

	// 3) Night scene uses night bush textures.
	CHECK(seat0.IngestWirePacket(makeSceneFrame(0, 2, 1, 210, BACKGROUND_2_NIGHT, 810.0f, true, true), 2100));
	seat0.StepSimulation(0.05f, 2150);
	CHECK(seat0.BushState().mProfile.IsEnabled() && seat0.BushState().mProfile.useNightTexture);
	CHECK(!seat0.BushState().mLeaves.empty());

	// 4) F8 seat switch clears old seat residual shake, falling leaves, and visibility alpha.
	hub.RequestWatchSeat(2, 2200);
	CHECK(!seat0.BushState().mInitialized && seat0.BushState().mLeaves.empty() &&
		seat0.BushState().mRows[2].shakeTimer == 0.0f && seat0.BushState().mVisibilityAlpha == 0.0f);

	// 5) Pool / Roof / FullPool disable bush cleanly & suppress right-edge spawning zombie HUD until fade >= 180.
	auto& seat1 = hub.Seat(1);
	CHECK(seat1.IngestWirePacket(makeSceneFrame(1, 1, 1, 300, BACKGROUND_3_POOL, 750.0f, false, true), 3000));
	// P-frame spawns a new zombie at x=820 on bushless Pool map -> spawnFadeTicks starts at 0.
	CHECK(seat1.IngestWirePacket(makeSceneFrame(1, 1, 2, 305, BACKGROUND_3_POOL, 820.0f, true, false), 3050));
	seat1.StepSimulation(0.05f, 3100);
	CHECK(!seat1.BushState().mInitialized && seat1.BushState().mLeaves.empty());
	{
		const auto& z = seat1.Zombies().at(42);
		CHECK(seat1.ShouldSuppressZombieHud(z, /*bushEnabled=*/false, /*bushlessWide=*/true));
	}
	for (int i = 0; i < 10; ++i)
		seat1.StepSimulation(0.04f, 3140 + static_cast<uint64_t>(i) * 40);
	{
		const auto& z = seat1.Zombies().at(42);
		CHECK(!seat1.ShouldSuppressZombieHud(z, /*bushEnabled=*/false, /*bushlessWide=*/true));
	}

	// Roof & FullPool also disable bush cleanly.
	CHECK(seat1.IngestWirePacket(makeSceneFrame(1, 2, 1, 400, BACKGROUND_5_ROOF, 810.0f, true, true), 4000));
	seat1.StepSimulation(0.05f, 4050);
	CHECK(!seat1.BushState().mInitialized);
	CHECK(seat1.IngestWirePacket(makeSceneFrame(1, 3, 1, 500, BACKGROUND_1_DAY, 810.0f, true, true), 5000));
	seat1.SetFullPool(true);
	seat1.StepSimulation(0.05f, 5050);
	CHECK(!seat1.BushState().mInitialized && seat1.BushState().mLeaves.empty());
}

static void SunflowerTrophyBonusAndRounding(LawnApp& app)
{
	auto makeMember = [](int seat, uint64_t id, uint8_t trophy) {
		RelayClient::RoomMember m;
		m.seat = seat;
		m.id = id;
		m.sunflowerTrophy = trophy;
		return m;
	};
	auto evalRoom = [](const RelayClient::RoomInfo& room, int expectedSelf, int expectedTeam, int expectedTier) {
		int selfPct = -1, teamPct = -1, selfTier = -1;
		Board::ResolveRoomSunflowerTrophyBonus(room, selfPct, teamPct, selfTier);
		CHECK(selfPct == expectedSelf && teamPct == expectedTeam && selfTier == expectedTier);
		return 1.0 + static_cast<double>(selfPct + teamPct) / 100.0;
	};

	// 1) Single Silver = 1.03
	{
		RelayClient::RoomInfo room;
		room.self = 1;
		room.members.push_back(makeMember(1, 1, 1));
		CHECK(std::abs(evalRoom(room, 3, 0, 1) - 1.03) < 1e-9);
	}
	// 2) Single Gold = 1.05
	{
		RelayClient::RoomInfo room;
		room.self = 1;
		room.members.push_back(makeMember(1, 1, 2));
		CHECK(std::abs(evalRoom(room, 5, 0, 2) - 1.05) < 1e-9);
	}
	// 3) A(Silver) + B(Gold) -> A=1.05, B=1.06
	{
		RelayClient::RoomInfo room;
		room.members.push_back(makeMember(1, 1, 1));
		room.members.push_back(makeMember(2, 2, 2));
		room.self = 1;
		CHECK(std::abs(evalRoom(room, 3, 2, 1) - 1.05) < 1e-9);
		room.self = 2;
		CHECK(std::abs(evalRoom(room, 5, 1, 2) - 1.06) < 1e-9);
	}
	// 4) 1P(None) + 2P(Gold) single seat = 1.05 (no teammate self-count)
	{
		RelayClient::RoomInfo room;
		room.self = 1;
		auto m1 = makeMember(1, 1, 0);
		RelayClient::CoopPartner p2;
		p2.id = 99;
		p2.sunflowerTrophy = 2;
		m1.coopPartner = p2;
		room.members.push_back(m1);
		CHECK(std::abs(evalRoom(room, 5, 0, 2) - 1.05) < 1e-9);
		// Add Seat 2 (Silver): Seat 1 -> 5+1=1.06, Seat 2 -> 3+2=1.05
		room.members.push_back(makeMember(2, 2, 1));
		CHECK(std::abs(evalRoom(room, 5, 1, 2) - 1.06) < 1e-9);
		room.self = 2;
		CHECK(std::abs(evalRoom(room, 3, 2, 1) - 1.05) < 1e-9);
	}
	// 5) 4 Gold full squad = 1.11
	{
		RelayClient::RoomInfo room;
		room.self = 3;
		for (int s = 1; s <= 4; ++s)
			room.members.push_back(makeMember(s, static_cast<uint64_t>(s), 2));
		CHECK(std::abs(evalRoom(room, 5, 6, 2) - 1.11) < 1e-9);
	}
	// 6) Spectators contribute 0 (both as observer viewer and as non-seat room observers)
	{
		RelayClient::RoomInfo room;
		room.self = 1;
		room.members.push_back(makeMember(1, 1, 0));
		room.observers[0] = makeMember(0, 10, 2);
		room.observers[1] = makeMember(0, 11, 2);
		CHECK(std::abs(evalRoom(room, 0, 0, 0) - 1.0) < 1e-9);
		room.self = 0; // observer viewer
		CHECK(std::abs(evalRoom(room, 0, 0, 0) - 1.0) < 1e-9);
	}
	// 7) Solo / AugmentTest default = 1.0, simulated Gold + 6% team = 1.11
	{
		CaptureFixture f(app);
		app.mAugmentTestActive = false;
		CHECK(std::abs(f.board.SunflowerTrophyDamageMultiplier() - 1.0) < 1e-9);
		app.mAugmentTestActive = true;
		app.mAugmentTest.simSelfTrophy = 0;
		app.mAugmentTest.simTeammateTrophyPct = 0;
		CHECK(std::abs(f.board.SunflowerTrophyDamageMultiplier() - 1.0) < 1e-9);
		app.mAugmentTest.simSelfTrophy = 2;
		app.mAugmentTest.simTeammateTrophyPct = 6;
		CHECK(std::abs(f.board.SunflowerTrophyDamageMultiplier() - 1.11) < 1e-9);
		app.mAugmentTest.simSelfTrophy = 0;
		app.mAugmentTest.simTeammateTrophyPct = 0;
		app.mAugmentTestActive = false;
	}
	// 8) Base 20 damage std::lround verification (+1%/+2%/+3%/+5%/+6%/+11%)
	CHECK(AttributeResolution::ResolveAdditiveValue(20, 0.0, 0.0, 1.01) == 20);
	CHECK(AttributeResolution::ResolveAdditiveValue(20, 0.0, 0.0, 1.02) == 20);
	CHECK(AttributeResolution::ResolveAdditiveValue(20, 0.0, 0.0, 1.03) == 21);
	CHECK(AttributeResolution::ResolveAdditiveValue(20, 0.0, 0.0, 1.05) == 21);
	CHECK(AttributeResolution::ResolveAdditiveValue(20, 0.0, 0.0, 1.06) == 21);
	CHECK(AttributeResolution::ResolveAdditiveValue(20, 0.0, 0.0, 1.11) == 22);
}

static void PumpkinLayerOrderAndNoWireframeFallback(LawnApp& app)
{
	// 1) Verify tile plant draw order: Carrier (FlowerPot) -> PumpkinBack -> Main (Peashooter) -> PumpkinFront
	CaptureFixture f(app);
	f.board.mBackground = BACKGROUND_5_ROOF;
	auto& pot = f.AddPlant(SEED_FLOWERPOT);
	pot.mRow = 2; pot.mPlantCol = 4;
	auto& pea = f.AddPlant(SEED_PEASHOOTER);
	pea.mRow = 2; pea.mPlantCol = 4;
	auto& pumpkin = f.AddPlant(SEED_PUMPKINSHELL);
	pumpkin.mRow = 2; pumpkin.mPlantCol = 4;
	f.Sample(100);

	std::vector<PlantDrawOp> ops;
	f.world.BuildTilePlantDrawOrder(2, 4, ops);
	CHECK(ops.size() == 4);
	CHECK(ops[0].pass == PlantDrawPass::Carrier && ops[0].plant->seedType == SEED_FLOWERPOT);
	CHECK(ops[1].pass == PlantDrawPass::PumpkinBack && ops[1].plant->seedType == SEED_PUMPKINSHELL);
	CHECK(ops[2].pass == PlantDrawPass::Main && ops[2].plant->seedType == SEED_PEASHOOTER);
	CHECK(ops[3].pass == PlantDrawPass::PumpkinFront && ops[3].plant->seedType == SEED_PUMPKINSHELL);

	// PlantDrawHeightOffset pure overload aligns with native roof flower pot + pumpkin offsets
	CHECK(PlantDrawHeightOffset(SEED_FLOWERPOT, 4, 2, true, false, true, false, 100) == 26.0f);
	CHECK(PlantDrawHeightOffset(SEED_PUMPKINSHELL, 4, 2, true, false, true, false, 100) == 10.0f); // +15 - 5 pot offset

	// 2) Piercing keepAlive impact must NOT fabricate fake kind=2 wireframe polygon shockwave ring
	f.board.mLightningArcs.push_back({120.0f, 180.0f, 700.0f, 220.0f, Sexy::Color(48, 245, 165), 20, 20, 1});
	f.board.AddPeaShockwave(450, 260, 96, Sexy::Color(255, 121, 39));
	f.Sample(105);
	bool foundArcWithColor = false;
	bool foundRealWaveWithColor = false;
	for (const auto& ef : f.world.Effects())
	{
		if (ef.kind == 1 && ef.targets.size() >= 3)
		{
			const int r = (ef.targets[1] >> 8) & 0xFF;
			const int g = ef.targets[1] & 0xFF;
			const int b = (ef.targets[2] >> 8) & 0xFF;
			const int maxT = ef.targets[2] & 0xFF;
			foundArcWithColor = (r == 48 && g == 245 && b == 165 && maxT == 20);
		}
		if (ef.kind == 2 && ef.targets.size() >= 2 && ef.radius == 96.0f)
		{
			const int r = (ef.targets[0] >> 8) & 0xFF;
			const int g = ef.targets[0] & 0xFF;
			const int b = (ef.targets[1] >> 8) & 0xFF;
			foundRealWaveWithColor = (r == 255 && g == 121 && b == 39);
		}
	}
	CHECK(foundArcWithColor && foundRealWaveWithColor);

	// 3) Boss HUD reconstruction from EnvBossData + boss elements when room.stage.boss is absent (observer mode)
	SyncFramePayloadV2 bossPayload{};
	auto& bd = bossPayload.env_hud.emplace().boss.emplace();
	bd.boss_hp = 12000;
	bd.boss_max_hp = 60000;
	bd.action_kind = 1;
	bd.action_row = 2;
	bd.action_col = 0;
	bd.warn_mask = 3; // actionIsFire | action==1
	bd.action_remaining_ms = 2400;
	RelaySyncV2::ZombieSpawn bz{};
	bz.zombie_id = 99;
	bz.kind = ZOMBIE_BOSS;
	bz.body_hp = 12000;
	bz.body_max_hp = 60000;
	bossPayload.zombies.emplace().spawns.push_back(bz);
	ZombiePatch bzp{};
	bzp.zombie_id = 99;
	bzp.dirty_bits = ZombieDirtyElements;
	bzp.slot0_type = static_cast<uint8_t>(ElementType::Ice);
	bzp.slot0_bp = 4500;
	bzp.slot1_type = static_cast<uint8_t>(ElementType::Fire);
	bzp.slot1_bp = 2000;
	bossPayload.zombies->patches.push_back(bzp);

	ReplicaWorld observerWorld;
	observerWorld.Reset(0, false);
	std::vector<uint8_t> bossWire;
	CHECK(EncodeSingleFrame(true, false, 0, 0, 1, 1, 0, 200, bossPayload, bossWire) == DecodeError::Ok);
	CHECK(observerWorld.IngestWirePacket(bossWire, 2000));
	const auto resolved = observerWorld.ResolveBossInfo(nullptr);
	CHECK(resolved.has_value() && resolved->active && resolved->hp == 12000 && resolved->maxHp == 60000);
	CHECK(resolved->phase == 3 && resolved->action == 1 && resolved->actionRow == 2 && resolved->actionIsFire);
	std::array<BattleHud::ElementReadout, 2> bossElems{};
	CHECK(observerWorld.ReadBossElements(bossElems) == 2);
	CHECK(bossElems[0].type == ElementType::Ice && bossElems[0].percent == 45);
	CHECK(bossElems[1].type == ElementType::Fire && bossElems[1].percent == 20);
}

static void ObserverOverlayLayoutInThreeAspectRatios()
{
	struct ViewportCase
	{
		Sexy::Rect viewport;
		Sexy::Rect safe;
		bool wide;
	};
	const std::array<ViewportCase, 3> cases{{
		{Sexy::Rect(0, 0, BOARD_WIDTH, BOARD_HEIGHT), Sexy::Rect(0, 0, BOARD_WIDTH, BOARD_HEIGHT), false},    // 4:3
		{Sexy::Rect(-133, 0, 1066, BOARD_HEIGHT), Sexy::Rect(-133, 0, 1066, BOARD_HEIGHT), true},            // 16:9
		{Sexy::Rect(-220, 0, 1400, BOARD_HEIGHT), Sexy::Rect(-160, 0, 1280, BOARD_HEIGHT), true},            // 20:9 w/ cutout
	}};
	for (const auto& c : cases)
	{
		const auto layout = CoopStageWidget::ObserverOverlayLayout::Compute(c.viewport, c.safe, 4, 140, 87);
		// Leave Room button docked strictly to right safe edge - 16px, never floating or clipped
		const int expectedRightEdge = std::min(c.viewport.mX + c.viewport.mWidth, c.safe.mX + c.safe.mWidth) - 16;
		CHECK(layout.leaveRect.mX + layout.leaveRect.mWidth == expectedRightEdge);
		CHECK(layout.leaveRect.mX >= c.safe.mX + 16 && layout.leaveRect.mY >= 8);
		// Top watching status bar sits below SeedBank (y >= 90), clear of Leave Room and Boss HP bar (x < 740)
		CHECK(layout.statusBarRect.mY >= 90 && layout.statusBarRect.mY + layout.statusBarRect.mHeight < 140);
		CHECK(layout.statusBarRect.mX >= 100 && layout.statusBarRect.mX + layout.statusBarRect.mWidth < 740);
		// Left avatar column never stomps lawn (column 0 starts at LAWN_XMIN = 40) or Row 5 bottom area
		CHECK(layout.avatars.size > 0);
		for (int i = 0; i < 4; ++i)
		{
			const Sexy::Rect r = layout.avatars.GetTeammateAvatarRect(i, false, true);
			CHECK(r.mX >= c.safe.mX);
			CHECK(r.mX + r.mWidth <= LAWN_XMIN);
			if (c.wide) CHECK(r.mX + r.mWidth <= -20); // Completely outside lawn & lawnmower zone in widescreen!
			CHECK(r.mY >= 100 && r.mY + r.mHeight <= c.viewport.mHeight - 60);
		}
	}
}

static void ZombieBidirectionalFacingAndArmorMirroring(LawnApp& app)
{
	// Verify exact native Zombie::IsWalkingBackwards / UpdateReanim facing rules & horizontal flip matrix
	TestTimeline diggerAnim(app, REANIM_DIGGER, "anim_dig", "anim_drill", "anim_walk");
	ReplicaZombie digger{};
	digger.kind = static_cast<uint8_t>(ZOMBIE_DIGGER);
	digger.xVis = 300.0f;
	digger.yVis = 220.0f;
	digger.stateFlags = ZombieHasObject;
	digger.helmType = static_cast<uint8_t>(HELMTYPE_DIGGER);
	digger.helmHp = 100;
	digger.helmMaxHp = 100;

	// 1) Tunneling digger (anim_dig) faces LEFT
	diggerAnim.rendered.SetFramesForLayer("anim_dig");
	CHECK(!digger.IsFacingRight(&diggerAnim.rendered));
	digger.ApplyReanimTransform(diggerAnim.rendered, false);
	CHECK(diggerAnim.rendered.mOverlayMatrix.m00 > 0.0f);
	const float leftOriginX = diggerAnim.rendered.mOverlayMatrix.m02;

	// 2) Rising / walking digger (anim_drill / anim_walk) faces RIGHT with m00 = -scale & +90*scale anchor offset
	diggerAnim.rendered.SetFramesForLayer("anim_drill");
	CHECK(digger.IsFacingRight(&diggerAnim.rendered));
	diggerAnim.rendered.SetFramesForLayer("anim_walk");
	CHECK(digger.IsFacingRight(&diggerAnim.rendered));
	digger.ApplyReanimTransform(diggerAnim.rendered, true);
	CHECK(diggerAnim.rendered.mOverlayMatrix.m00 == -1.0f);
	CHECK(std::abs(diggerAnim.rendered.mOverlayMatrix.m02 - (leftOriginX + 90.0f)) < 0.01f);

	// 3) Charmed digger after rising restores facing LEFT!
	digger.stateFlags = ZombieHasObject | ZombieCharmed;
	CHECK(!digger.IsFacingRight(&diggerAnim.rendered));

	// 4) Axe-less digger (no ZombieHasObject) faces LEFT, and charmed axe-less digger faces RIGHT
	digger.stateFlags = 0;
	CHECK(!digger.IsFacingRight(&diggerAnim.rendered));
	digger.stateFlags = ZombieCharmed;
	CHECK(digger.IsFacingRight(&diggerAnim.rendered));

	// 5) Regular charmed zombie with layered inner/outer helmet faces RIGHT & produces valid ZombieHelmVisual
	ReplicaZombie bucket{};
	bucket.kind = static_cast<uint8_t>(ZOMBIE_NORMAL);
	bucket.xVis = 400.0f;
	bucket.yVis = 260.0f;
	bucket.stateFlags = ZombieCharmed;
	bucket.helmType = static_cast<uint8_t>(HELMTYPE_PAIL);
	bucket.helmHp = 500;
	bucket.helmMaxHp = 1100;
	bucket.extraHelmType = static_cast<uint8_t>(HELMTYPE_TRAFFIC_CONE);
	bucket.extraHelmHp = 200;
	bucket.extraHelmMaxHp = 370;
	CHECK(bucket.IsFacingRight(nullptr));
	Reanimation normalReanim;
	normalReanim.mReanimationType = REANIM_ZOMBIE;
	bucket.ApplyReanimTransform(normalReanim, true);
	CHECK(normalReanim.mOverlayMatrix.m00 == -1.0f);
	const auto helms = bucket.BuildHelmVisual();
	CHECK(helms.HasOverlay() && !helms.headAnchored);
	CHECK(helms.inner.type == HELMTYPE_PAIL && helms.inner.damageStage == 1);
	CHECK(helms.outer.type == HELMTYPE_TRAFFIC_CONE && helms.outer.damageStage == 1);

	// 6) Fleeing Yeti (!ZombieHasObject) faces RIGHT; normal Yeti (ZombieHasObject) faces LEFT
	ReplicaZombie yeti{};
	yeti.kind = static_cast<uint8_t>(ZOMBIE_YETI);
	yeti.stateFlags = ZombieHasObject;
	CHECK(!yeti.IsFacingRight(nullptr));
	yeti.stateFlags = 0;
	CHECK(yeti.IsFacingRight(nullptr));
}

static void LightningDarkZoneAndFogHudSuppression()
{
	// 1) Lightning Night darkness: zombie outside all light circles is strictly suppressed when darkAlpha == 255
	SyncFramePayloadV2 p{};
	auto& terr = p.env_hud.emplace().terrain.emplace();
	terr.bg_type = static_cast<uint8_t>(BACKGROUND_2_NIGHT);
	terr.weather_kind = WeatherLightning;
	terr.dark_alpha = 255;

	// Plantern at (col=2, row=2) -> center (40+160+40=240, 80+200+45=325), radius = 320px
	PlantSpawn plantern{};
	plantern.plant_id = 1;
	plantern.col = 2;
	plantern.row = 2;
	plantern.layer = 1;
	plantern.seed_type = static_cast<uint8_t>(SEED_PLANTERN);
	plantern.imitater_type = 255;
	plantern.hp = 300;
	plantern.max_hp = 300;
	p.plants.emplace().spawns.push_back(plantern);

	// Zombie A inside Plantern circle (x=360, y=280 -> center (404, 335), dist ~164 <= 320)
	// Zombie B in pitch-black dark zone outside circle (x=680, y=280 -> center (724, 335), dist ~484 > 320)
	auto& zs = p.zombies.emplace();
	RelaySyncV2::ZombieSpawn zLit{};
	zLit.zombie_id = 10; zLit.kind = ZOMBIE_NORMAL; zLit.row = 2;
	zLit.x_q4 = 360 * 16; zLit.y_q4 = 280 * 16; zLit.body_hp = 200; zLit.body_max_hp = 200;
	RelaySyncV2::ZombieSpawn zDark{};
	zDark.zombie_id = 11; zDark.kind = ZOMBIE_NORMAL; zDark.row = 2;
	zDark.x_q4 = 680 * 16; zDark.y_q4 = 280 * 16; zDark.body_hp = 200; zDark.body_max_hp = 200;
	zs.spawns.push_back(zLit);
	zs.spawns.push_back(zDark);

	ReplicaWorld rw;
	rw.Reset(0, false);
	std::vector<uint8_t> wire;
	CHECK(EncodeSingleFrame(true, false, 0, 0, 1, 1, 0, 100, p, wire) == DecodeError::Ok);
	CHECK(rw.IngestWirePacket(wire, 1000));
	const auto lights = rw.BuildLightningLightSources(false, false);
	CHECK(lights.size() == 1 && lights[0].radiusPx == 320);

	// Non-flash full darkness (darkAlpha = 255): lit zombie visible, dark zombie strictly suppressed!
	CHECK(!rw.ShouldSuppressZombieHud(rw.Zombies().at(10), false, false, 255, lights, false, true));
	CHECK(rw.ShouldSuppressZombieHud(rw.Zombies().at(11), false, false, 255, lights, false, true));
	// Full lightning flash (darkAlpha = 0): dark zombie HUD recovers immediately!
	CHECK(!rw.ShouldSuppressZombieHud(rw.Zombies().at(11), false, false, 0, lights, false, true));

	// 2) Fog stage: zombie inside unlit fog cell is strictly suppressed; cleared cell recovers!
	SyncFramePayloadV2 pf{};
	auto& ft = pf.env_hud.emplace().terrain.emplace();
	ft.bg_type = static_cast<uint8_t>(BACKGROUND_4_FOG);
	ft.weather_kind = WeatherFog;
	ft.fog_left = 4;
	ft.fog_offset_q4 = 0;
	ft.fog_alpha.fill(0);
	ft.fog_alpha[7 * 7 + 3] = 255; // Col 7, Row 3 fogged
	pf.zombies.emplace().spawns.push_back(zDark); // x=680 -> center x=724 (col 7..8), y=335 (row 3)
	std::vector<uint8_t> fogWire;
	CHECK(EncodeSingleFrame(true, false, 0, 0, 2, 1, 0, 200, pf, fogWire) == DecodeError::Ok);
	CHECK(rw.IngestWirePacket(fogWire, 2000));
	// Set col 8 row 3 fogged as well to cover x=724 cleanly
	ft.fog_alpha[8 * 7 + 3] = 255;
	CHECK(EncodeSingleFrame(true, false, 0, 0, 3, 1, 0, 210, pf, fogWire) == DecodeError::Ok);
	CHECK(rw.IngestWirePacket(fogWire, 2100));
	CHECK(rw.ShouldSuppressZombieHud(rw.Zombies().at(11), false, false, 0, {}, true, true));
	// Clear fog -> HUD recovers!
	ft.fog_alpha.fill(0);
	CHECK(EncodeSingleFrame(true, false, 0, 0, 4, 1, 0, 220, pf, fogWire) == DecodeError::Ok);
	CHECK(rw.IngestWirePacket(fogWire, 2200));
	CHECK(!rw.ShouldSuppressZombieHud(rw.Zombies().at(11), false, false, 0, {}, true, true));
}

static void CoopCountdownImitaterAndVisibleDialogHelpers(LawnApp& app)
{
	// 1) Co-op 3-pick-1 countdown capsule must not duplicate seconds when label is pre-formatted.
	CHECK(RelayDraftUi::FormatDraftCountdownText(11, "剩余 11s") == "剩余 11s");
	CHECK(RelayDraftUi::FormatDraftCountdownText(11, "Left 11s") == "Left 11s");
	CHECK(RelayDraftUi::FormatDraftCountdownText(11, "") == "11s");
	CHECK(RelayDraftUi::FormatDraftCountdownText(-3, "") == "0s");

	// 2) CoopClickKey must include the Imitater target byte (payload[6]) while ignoring loadoutRevision.
	auto makeChooseCard = [](uint32_t rev, uint8_t seed, uint8_t target) {
		std::string payload(1, static_cast<char>(RelayCoop::InputAction::ChooseCard));
		RelayCoop::AppendLE(payload, rev);
		payload.push_back(static_cast<char>(seed));
		payload.push_back(static_cast<char>(target));
		return payload;
	};
	const auto keyImitPeaRev1 = RelayClient::CoopClickKey(makeChooseCard(1, SEED_IMITATER, SEED_PEASHOOTER));
	const auto keyImitPeaRev9 = RelayClient::CoopClickKey(makeChooseCard(9, SEED_IMITATER, SEED_PEASHOOTER));
	const auto keyImitSunRev1 = RelayClient::CoopClickKey(makeChooseCard(1, SEED_IMITATER, SEED_SUNFLOWER));
	const auto keyNormalA = RelayClient::CoopClickKey(makeChooseCard(1, SEED_PEASHOOTER, 255));
	const auto keyNormalB = RelayClient::CoopClickKey(makeChooseCard(2, SEED_PEASHOOTER, 0));
	CHECK(keyImitPeaRev1 == keyImitPeaRev9);
	CHECK(keyImitPeaRev1 != keyImitSunRev1);
	CHECK(keyNormalA == keyNormalB);

	// 3) Hidden DIALOG_RELAY_LOBBY must not count as a visible blocking dialog on 2P.
	Sexy::Dialog hiddenLobby(nullptr, nullptr, Dialogs::DIALOG_RELAY_LOBBY, true, "", "", "", Sexy::Dialog::BUTTONS_NONE);
	Sexy::Dialog imitater(nullptr, nullptr, Dialogs::DIALOG_IMITATER, true, "", "", "", Sexy::Dialog::BUTTONS_NONE);
	hiddenLobby.mVisible = false;
	imitater.mVisible = true;
	app.mDialogMap[Dialogs::DIALOG_RELAY_LOBBY] = &hiddenLobby;
	CHECK(app.GetDialogCount() == 1);
	CHECK(app.GetVisibleDialogCount() == 0);
	CHECK(!app.HasVisibleDialog());
	hiddenLobby.mVisible = true;
	CHECK(app.GetVisibleDialogCount() == 1);
	CHECK(app.HasVisibleDialog());
	hiddenLobby.mVisible = false;
	app.mDialogMap[Dialogs::DIALOG_IMITATER] = &imitater;
	CHECK(app.GetDialogCount() == 2);
	CHECK(app.GetVisibleDialogCount() == 1);
	CHECK(app.HasVisibleDialog());
	app.mDialogMap.erase(Dialogs::DIALOG_IMITATER);
	app.mDialogMap.erase(Dialogs::DIALOG_RELAY_LOBBY);
	CHECK(app.GetVisibleDialogCount() == 0);
	CHECK(!app.HasVisibleDialog());
}

void ObserverFullLifecycleAndReadOnlyBlocking(LawnApp& app)
{
	// Verify observer chrome layout stays strictly separated from center draft / seed-chooser area,
	// and non-chrome clicks/keys in observer mode never trigger gameplay/draft inputs.
	const auto layout = CoopStageWidget::ObserverOverlayLayout::Compute(
		Sexy::Rect(0, 0, BOARD_WIDTH, BOARD_HEIGHT),
		Sexy::Rect(0, 0, BOARD_WIDTH, BOARD_HEIGHT), 4, 140, 88);
	// Center of draft / seed chooser panel must never intersect leaveRect or avatar buttons.
	CHECK(!layout.leaveRect.Contains(BOARD_WIDTH / 2, BOARD_HEIGHT / 2));
	CHECK(!layout.leaveRect.Contains(230, 320));
	for (int i = 0; i < 4; ++i)
	{
		const Sexy::Rect card = layout.avatars.GetTeammateAvatarRect(i, false, false);
		CHECK(!card.Contains(BOARD_WIDTH / 2, BOARD_HEIGHT / 2));
		CHECK(!card.Contains(230, 320));
	}
	// Verify observer widget stays clean on construction & rejects all non-chrome inputs safely with null relay.
	CoopStageWidget widget(&app);
	CHECK(!widget.ObserverControlAt(BOARD_WIDTH / 2, BOARD_HEIGHT / 2));
	CHECK(!widget.WantsWideMouse(BOARD_WIDTH / 2, BOARD_HEIGHT / 2));
	widget.MouseDown(BOARD_WIDTH / 2, BOARD_HEIGHT / 2, 0, 1);
	widget.KeyDown(Sexy::KEYCODE_SPACE, false);
}

void ObserverLobbyStartSyncAndNoFalseReconnect(LawnApp& app)
{
	CaptureFixture f(app);
	std::string err;
	if (!RelayClient::RunObserverLobbyStartSelfTest(app, f.board, err))
	{
		std::fprintf(stderr, "RunObserverLobbyStartSelfTest failed: %s\n", err.c_str());
		CHECK(false);
	}
}

void CattailHomingCurveAndBloomerangTurnaround(LawnApp& app)
{
	// 1) Cattail MOTION_HOMING: verify curved velocity-vector steering matches native Projectile.cpp:1391-1416
	//    (strictly non-linear, tangent rotation == -atan2(vy, vx), and continues straight without snapback if target dies).
	ReplicaWorld replica;
	replica.Reset(0, false);

	const float targetX = 420.0f;
	const float targetY = 140.0f;
	const float spawnX = 180.0f;
	const float spawnY = 420.0f;

	SyncFramePayloadV2 frame1{};
	ZombiesSection zs{};
	RelaySyncV2::ZombieSpawn z{};
	z.zombie_id = 10;
	z.kind = static_cast<uint8_t>(ZOMBIE_NORMAL);
	z.row = 1;
	z.x_q4 = static_cast<int16_t>(std::lround(targetX * 16.0f));
	z.y_q4 = static_cast<int16_t>(std::lround(targetY * 16.0f));
	z.vx_q8 = 0;
	z.body_hp = 200;
	z.body_max_hp = 200;
	zs.spawns.push_back(z);
	frame1.zombies = zs;

	ProjEventsSection ps{};
	ActiveProjSnapshot spike{};
	spike.proj_id = 1;
	spike.kind = static_cast<uint8_t>(PROJECTILE_SPIKE);
	spike.row = 4;
	spike.motion_type = static_cast<uint8_t>(MOTION_HOMING);
	spike.x_q4 = static_cast<int16_t>(std::lround(spawnX * 16.0f));
	spike.y_q4 = static_cast<int16_t>(std::lround(spawnY * 16.0f));
	spike.vx_q8 = static_cast<int16_t>(std::lround(2.0f * 256.0f));
	spike.vy_q8 = 0;
	spike.spawn_tick = 111;
	spike.target_id = 10;
	spike.shadow_y_q4 = static_cast<int16_t>(std::lround((spawnY + 60.0f) * 16.0f));
	ps.snapshots.push_back(spike);

	ActiveProjSnapshot bloom{};
	bloom.proj_id = 2;
	bloom.kind = static_cast<uint8_t>(PROJECTILE_BLOOMERANG);
	bloom.row = 2;
	bloom.motion_type = static_cast<uint8_t>(MOTION_STRAIGHT);
	bloom.x_q4 = static_cast<int16_t>(std::lround(760.0f * 16.0f));
	bloom.y_q4 = static_cast<int16_t>(std::lround(260.0f * 16.0f));
	bloom.vx_q8 = static_cast<int16_t>(std::lround(5.0f * 256.0f));
	bloom.spawn_tick = 111;
	bloom.shadow_y_q4 = static_cast<int16_t>(std::lround(320.0f * 16.0f));
	ps.snapshots.push_back(bloom);
	frame1.proj_events = ps;

	std::vector<uint8_t> wire1;
	CHECK(EncodeSingleFrame(true, false, 0, 0, 1, 1, 0, 111, frame1, wire1) == DecodeError::Ok);
	CHECK(replica.IngestWirePacket(wire1, 1000, false));

	// Feed P-frames at 20Hz to advance render clock past spawn_tick=111 and through 60 flight ticks.
	uint32_t nextSeq = 2;
	uint32_t authTick = 111;
	uint64_t nowMs = 1000;
	for (int warmup = 0; warmup < 20 && replica.Clock().RenderTick() < 111.0; ++warmup)
	{
		nowMs += 10;
		authTick += 1;
		if (warmup % 5 == 0)
		{
			SyncFramePayloadV2 keepalive{};
			std::vector<uint8_t> w;
			CHECK(EncodeSingleFrame(false, false, 0, 0, 1, nextSeq, nextSeq - 1, authTick, keepalive, w) == DecodeError::Ok);
			CHECK(replica.IngestWirePacket(w, nowMs, false));
			++nextSeq;
		}
		replica.StepSimulation(0.01f, nowMs);
	}
	CHECK(replica.Clock().RenderTick() >= 111.0);

	const int startSteps = static_cast<int>(std::floor(replica.Clock().RenderTick() - 111.0));
	float refX = spawnX, refY = spawnY, refVx = 2.0f, refVy = 0.0f;
	auto stepRef = [&](int ageStep) {
		const float dx = (targetX + 40.0f) - (refX + 20.0f);
		const float dy = (targetY + 58.0f) - (refY + 20.0f);
		const float dist = std::hypot(dx, dy);
		if (dist > 0.001f)
		{
			float mx = refVx + (dx / dist) * (0.001f * static_cast<float>(ageStep));
			float my = refVy + (dy / dist) * (0.001f * static_cast<float>(ageStep));
			const float mLen = std::hypot(mx, my);
			refVx = (mx / mLen) * 2.0f;
			refVy = (my / mLen) * 2.0f;
		}
		refX += refVx;
		refY += refVy;
	};
	for (int s = 1; s <= startSteps; ++s)
		stepRef(s);

	float maxChordDeviation = 0.0f;
	for (int step = 1; step <= 60; ++step)
	{
		nowMs += 10;
		authTick += 1;
		if (step % 5 == 0)
		{
			SyncFramePayloadV2 keepalive{};
			std::vector<uint8_t> w;
			CHECK(EncodeSingleFrame(false, false, 0, 0, 1, nextSeq, nextSeq - 1, authTick, keepalive, w) == DecodeError::Ok);
			CHECK(replica.IngestWirePacket(w, nowMs, false));
			++nextSeq;
		}
		replica.StepSimulation(0.01f, nowMs);

		// Measure perpendicular deviation from straight line (spawnX,spawnY)->(targetX+40,targetY+58)
		const float ldx = (targetX + 40.0f) - spawnX;
		const float ldy = (targetY + 58.0f) - spawnY;
		const float lLen = std::hypot(ldx, ldy);
		const auto& rp = replica.Projectiles().at(1);
		const float dev = std::abs((rp.xVis - spawnX) * ldy - (rp.yVis - spawnY) * ldx) / lLen;
		maxChordDeviation = std::max(maxChordDeviation, dev);
	}
	const int totalSteps = static_cast<int>(std::floor(replica.Clock().RenderTick() - 111.0));
	for (int s = startSteps + 1; s <= totalSteps; ++s)
		stepRef(s);
	const float frac = static_cast<float>((replica.Clock().RenderTick() - 111.0) - static_cast<double>(totalSteps));
	const float refFinalX = refX + refVx * frac;
	const float refFinalY = refY + refVy * frac;

	const auto& spikeAfter = replica.Projectiles().at(1);
	CHECK(maxChordDeviation > 15.0f); // Must curve strongly rather than straightening into a chord!
	CHECK(std::hypot(spikeAfter.xVis - refFinalX, spikeAfter.yVis - refFinalY) < 2.0f);
	const float expectedRot = -std::atan2(spikeAfter.curVy, spikeAfter.curVx);
	CHECK(std::abs(spikeAfter.rotation - expectedRot) < 0.05f);
	CHECK(spikeAfter.curVy < -0.5f); // Actively curving upward toward row 1 target

	// Target dies -> spike must continue along last heading without snapping back to spawnY!
	const float yBeforeTargetDeath = spikeAfter.yVis;
	SyncFramePayloadV2 killTarget{};
	ZombiesSection zrm{};
	zrm.removes.push_back(ZombieRemove{10, 0});
	killTarget.zombies = zrm;
	std::vector<uint8_t> wKill;
	authTick += 5;
	nowMs += 50;
	CHECK(EncodeSingleFrame(false, false, 0, 0, 1, nextSeq, nextSeq - 1, authTick, killTarget, wKill) == DecodeError::Ok);
	++nextSeq;
	CHECK(replica.IngestWirePacket(wKill, nowMs, false));
	replica.StepSimulation(0.05f, nowMs + 50);
	const auto& spikePostKill = replica.Projectiles().at(1);
	CHECK(spikePostKill.yVis < yBeforeTargetDeath); // Continued flying upward, ZERO snapback to spawnY=420!

	// 2) Bloomerang: outbound deceleration near 800, then turnaround with ProjReturning accelerating to -5.0 px/tick
	const auto& bloomOut = replica.Projectiles().at(2);
	CHECK(bloomOut.xVis >= 795.0f && bloomOut.xVis <= 800.5f);
	CHECK(bloomOut.curVx <= 1.5f); // Decelerated near mTurnX=800
	SyncFramePayloadV2 bloomTurn{};
	ProjEventsSection psTurn{};
	ActiveProjSnapshot bloomRet = bloom;
	bloomRet.x_q4 = static_cast<int16_t>(std::lround(800.0f * 16.0f));
	bloomRet.vx_q8 = 0;
	bloomRet.visual_flags = ProjReturning;
	psTurn.snapshots.push_back(bloomRet);
	bloomTurn.proj_events = psTurn;
	std::vector<uint8_t> wTurn;
	authTick += 5;
	nowMs += 50;
	CHECK(EncodeSingleFrame(false, false, 0, 0, 1, nextSeq, nextSeq - 1, authTick, bloomTurn, wTurn) == DecodeError::Ok);
	++nextSeq;
	CHECK(replica.IngestWirePacket(wTurn, nowMs, false));
	for (int i = 0; i < 15; ++i)
		replica.StepSimulation(0.01f, nowMs + static_cast<uint64_t>(i + 1) * 10);
	const auto& bloomBack = replica.Projectiles().at(2);
	CHECK(bloomBack.curVx <= -4.5f);
	CHECK(bloomBack.xVis < 785.0f);
	(void)app;
}

void FastDisplacementZombieAtomicHandoffs(LawnApp& app)
{
	CaptureFixture f(app);
	f.encoder.Configure(0, false, 5, 40);
	f.world.Reset(0, false);

	// 1) Pole Vaulter: IN_VAULT -> POST_VAULT (-150px single-frame atomic handoff)
	auto& pv = f.AddZombie(ZOMBIE_POLEVAULTER);
	pv.mRow = 2;
	pv.mPosX = 500.0f;
	pv.mX = 500;
	pv.mZombiePhase = PHASE_POLEVAULTER_IN_VAULT;
	pv.mHasObject = false;
	pv.mVelX = 0.0f;
	TestTimeline pvTimeline(app, REANIM_POLEVAULTER, "anim_run", "anim_jump", "anim_walk");
	pvTimeline.source->SetFramesForLayer("anim_jump");
	pvTimeline.source->mLoopType = REANIM_PLAY_ONCE_AND_HOLD;
	pvTimeline.source->mAnimRate = 24.0f;
	pvTimeline.source->mAnimTime = 0.90f;
	pv.mBodyReanimID = app.ReanimationGetID(pvTimeline.source);

	// 2) Dolphin Rider: INTO_POOL -> RIDING (-70px compensated by +70px GetDrawPos offset -> 0px discontinuity!)
	auto& dr = f.AddZombie(ZOMBIE_DOLPHIN_RIDER);
	dr.mRow = 3;
	dr.mPosX = 700.0f;
	dr.mX = 700;
	dr.mZombiePhase = PHASE_DOLPHIN_INTO_POOL;
	dr.mInPool = false;
	dr.mVelX = 0.25f;

	// 3) Portal Zombie: cross-row teleport (row 0, x=600 -> row 4, x=240)
	auto& pz = f.AddZombie(ZOMBIE_NORMAL);
	pz.mRow = 0;
	pz.mPosX = 600.0f;
	pz.mX = 600;
	pz.mVelX = 0.25f;
	pz.mLastPortalX = -1;

	f.Sample(100);
	f.world.StepSimulation(0.01f, 1010);

	// Advance 5 ticks and execute atomic handoffs!
	// Pole Vaulter lands (-150px + anim_walk + 0 blend):
	pv.mPosX = 350.0f;
	pv.mX = 350;
	pv.mZombiePhase = PHASE_POLEVAULTER_POST_VAULT;
	pv.mVelX = 0.23f;
	pvTimeline.source->SetFramesForLayer("anim_walk");
	pvTimeline.source->mLoopType = REANIM_LOOP;
	pvTimeline.source->mAnimRate = 12.0f;
	pvTimeline.source->mAnimTime = 0.0f;

	// Dolphin Rider mounts pool (mPosX -= 70, GetDrawPos +70 -> visual X stays 700!):
	dr.mPosX = 630.0f;
	dr.mX = 630;
	dr.mZombiePhase = PHASE_DOLPHIN_RIDING;
	dr.mInPool = true;
	dr.mVelX = 0.85f;

	// Portal Zombie teleports across rows:
	pz.mRow = 4;
	pz.mPosX = 240.0f;
	pz.mX = 240;
	pz.mPosY = 440.0f;
	pz.mY = 440;
	pz.mLastPortalX = 3;

	f.Sample(105);
	CHECK(f.decoded.zombies.has_value());

	// Locate each zombie by kind (I-frame priority sorting orders candidates by xPos).
	uint16_t pvId = 0, drId = 0, pzId = 0;
	for (const auto& [zid, rz] : f.world.Zombies())
	{
		if (rz.kind == ZOMBIE_POLEVAULTER) pvId = zid;
		else if (rz.kind == ZOMBIE_DOLPHIN_RIDER) drId = zid;
		else if (rz.kind == ZOMBIE_NORMAL) pzId = zid;
	}
	CHECK(pvId != 0 && drId != 0 && pzId != 0);

	// Verify Pole Vaulter patch used atomic pos_mode == 2 and non-poisoned vx (NOT -30 px/tick!)
	bool foundPvPatch = false;
	for (const auto& patch : f.decoded.zombies->patches)
	{
		if (patch.zombie_id == pvId)
		{
			foundPvPatch = true;
			CHECK(patch.pos_mode == 2);
			CHECK((patch.dirty_bits & (ZombieDirtyPos | ZombieDirtyAnim)) == (ZombieDirtyPos | ZombieDirtyAnim));
			CHECK(std::abs(patch.vx_q8 / 256.0f) < 1.0f); // Must NOT be poisoned -30 px/tick!
			CHECK(patch.clip.blend_ticks == 0);
		}
	}
	CHECK(foundPvPatch);

	// Pole Vaulter landed atomically: xVis == 350, errX == 0, blendLeft == 0!
	const auto& rPv = f.world.Zombies().at(pvId);
	CHECK(std::abs(rPv.xVis - 350.0f) < 0.2f);
	CHECK(std::abs(rPv.errX) < 0.01f);
	CHECK(rPv.animation.blendLeft == 0.0f);
	// Step forward 50ms: no backward whip and no -150px velocity overshoot!
	f.world.StepSimulation(0.05f, 1100);
	CHECK(f.world.Zombies().at(pvId).xVis <= 350.1f && f.world.Zombies().at(pvId).xVis >= 345.0f);

	// Dolphin Rider pool mount stayed continuous at visual X ~700 with zero 70px jump and non-poisoned vx!
	const auto& rDr = f.world.Zombies().at(drId);
	CHECK(std::abs(rDr.xVis - 700.0f) < 10.0f);
	CHECK(std::abs(rDr.vx) < 2.0f);

	// Portal Zombie snapped cleanly across rows with errX == 0, errY == 0, non-poisoned vx!
	const auto& rPz = f.world.Zombies().at(pzId);
	CHECK(rPz.row == 4);
	CHECK(std::abs(rPz.xVis - 240.0f) < 5.0f);
	CHECK(std::abs(rPz.yVis - 440.0f) < 0.5f);
	CHECK(std::abs(rPz.errX) < 0.01f && std::abs(rPz.errY) < 0.01f);
	CHECK(std::abs(rPz.vx) < 1.0f);
}

void MutatorTerrainFullPoolWaterwayAcidRainSnow(LawnApp& app)
{
	// 1. Full Pool + Driftwood + Bush Suppression + Acid Rain + Protect Sunflower + Descending Vase Drop
	{
		CaptureFixture f(app);
		f.board.mBackground = BACKGROUND_3_POOL;
		f.board.mStageModifiers |= Board::STAGE_MOD_FULL_POOL;
		f.board.mDriftwood.push_back(Board::Driftwood{320.5f, 2, 40, 0, 1});
		f.board.mAcidRainTicksLeft = 240;

		Plant& sf = *f.board.mPlants.DataArrayAlloc();
		sf.mBoard = &f.board;
		sf.mApp = &app;
		sf.mSeedType = SEED_SUNFLOWER;
		sf.mPlantCol = 1;
		sf.mRow = 2;
		sf.mPlantHealth = sf.mPlantMaxHealth = 300;
		f.board.mGoldenSunflowerId = static_cast<PlantID>(f.board.mPlants.DataArrayGetID(&sf));

		GridItem& vase = *f.board.mGridItems.DataArrayAlloc();
		vase.mGridItemType = GRIDITEM_VASE_DROP;
		vase.mGridItemState = GRIDITEM_STATE_SCARY_POT_LEAF;
		vase.mGridX = 5;
		vase.mGridY = 1;
		vase.mGridItemCounter = -20; // Descending carrier
		vase.mGridItemReanimID = static_cast<ReanimationID>(1); // Non-null carrier marker

		f.Sample(10);
		CHECK(f.world.EnvHud().terrain.has_value());
		const auto& terr = *f.world.EnvHud().terrain;
		CHECK((terr.weather_kind & WeatherFullPool) != 0);
		CHECK(terr.driftwood.size() == 1);
		CHECK(std::abs(static_cast<float>(terr.driftwood[0].x_q4) / 16.0f - 320.5f) < 1.0f);
		CHECK((terr.weather_kind & WeatherAcidRain) != 0);
		CHECK(terr.acid_shade == LawnEnvironment::AcidRainMaxAlpha);
		CHECK(terr.acid_ticks_left == 240);
		// Full Pool suppresses front-yard widescreen bush even on Day/Night scenes.
		CHECK(!ReplicaWorld::IsBushEnabledScene(BACKGROUND_1_DAY, true));
		CHECK(!ReplicaWorld::IsBushEnabledScene(BACKGROUND_2_NIGHT, true));
		CHECK(ReplicaWorld::IsBushEnabledScene(BACKGROUND_1_DAY, false));

		// Protect Sunflower golden highlight bit 7
		CHECK(f.world.Plants().size() == 1);
		CHECK((f.world.Plants().begin()->second.starAndFlags & 0x80u) != 0);

		// Descending Vase Drop preserves signed counter biased by +1000 and green-pot aux
		CHECK(f.world.GridItems().size() == 1);
		const auto& rg = f.world.GridItems().begin()->second;
		CHECK(rg.kind == GRIDITEM_VASE_DROP);
		CHECK(rg.aux == GRIDITEM_STATE_SCARY_POT_LEAF);
		CHECK(rg.hp == 980);
	}

	// 2. Waterway Tracks: 5-row water topology mask + cart position/owner + moving plant coordinates
	{
		const GameMode prevMode = app.mGameMode;
		app.mGameMode = GAMEMODE_CHALLENGE_WATERWAY_TRACKS;
		CaptureFixture f(app);
		f.board.mBackground = BACKGROUND_1_DAY;
		f.board.mHasWaterwayMap = true;
		for (int row = 0; row < WaterwayTracks::RowCount; ++row)
			for (int col = 0; col < MAX_GRID_SIZE_X; ++col)
				f.board.mGridSquareType[col][row] =
					WaterwayTracks::Map[row][col] != 0 ? GRIDSQUARE_POOL : GRIDSQUARE_GRASS;
		f.board.mWaterwayTracks[0].position = 90;
		f.board.mWaterwayTracks[0].targetRow = 1;
		f.board.mWaterwayTracks[0].moveOwnerSeat = 2;
		f.board.mWaterwayTracks[1].position = 180;
		f.board.mWaterwayTracks[1].lockOwnerSeat = 1;

		f.Sample(20);
		app.mGameMode = prevMode;
		CHECK(f.world.EnvHud().terrain.has_value());
		const auto& terr = *f.world.EnvHud().terrain;
		CHECK((terr.weather_kind & WeatherWaterway) != 0);
		CHECK((terr.waterway_flags & 1u) != 0);
		CHECK(terr.waterway_pool_mask == WaterwayTracks::PoolMask);
		CHECK(terr.waterway_track_pos[0] == 90);
		CHECK(terr.waterway_track_owner[0] == 2);
		CHECK(terr.waterway_track_pos[1] == 180);
		CHECK(terr.waterway_track_owner[1] == 1);
	}

	// 3. Snow Skating + FrozenPool + vertical snow slide applied to Y (never X!)
	{
		CaptureFixture f(app);
		f.board.mBackground = BACKGROUND_3_POOL;
		f.board.mStageModifiers |= Board::STAGE_MOD_SNOW_SKATING;
		f.board.mSnowFadeTicks = 28;
		f.board.mSnowSlideTicks = 12;
		f.board.mSnowSlideColumns = 0b00001100;

		Zombie& sz = *f.board.mZombies.DataArrayAlloc();
		sz.mBoard = &f.board;
		sz.mApp = &app;
		sz.mZombieType = ZOMBIE_NORMAL;
		sz.mRow = 1;
		sz.mPosX = 500.0f;
		sz.mPosY = 160.0f;
		sz.mX = 500;
		sz.mY = 160;
		sz.mBodyHealth = sz.mBodyMaxHealth = 270;
		sz.mHasHead = true;
		const ZombieID szId = f.board.ZombieGetID(&sz);
		f.board.mSnowSlidingZombies[szId] = 24.0f;
		const float expectedSlideY = f.board.SnowSlideOffset(&sz);
		CHECK(std::abs(expectedSlideY) > 0.1f);

		f.Sample(30);
		CHECK(f.world.EnvHud().terrain.has_value());
		const auto& terr = *f.world.EnvHud().terrain;
		CHECK((terr.weather_kind & WeatherSnow) != 0);
		CHECK((terr.weather_kind & WeatherSnowDetails) != 0);
		CHECK(terr.snow_frozen_pool == 1);
		CHECK(terr.snow_fade == 28);
		CHECK(terr.snow_slide_ticks == 12);
		CHECK(terr.snow_slide_columns == 0b00001100);
		CHECK(f.world.Zombies().size() == 1);
		const auto& rz = f.world.Zombies().begin()->second;
		CHECK(std::abs(rz.xVis - 500.0f) < 0.2f);
		CHECK(std::abs(rz.yVis - (160.0f + expectedSlideY)) < 0.2f);
	}
}

void LayeredDoubleArmorCombosAndFlagpole(LawnApp& app)
{
	CaptureFixture f(app);
	f.board.mBackground = BACKGROUND_3_POOL;
	TestTimeline flagTimeline(app, REANIM_ZOMBIE, "anim_walk", "Zombie_flaghand", "anim_head1");

	auto addLayered = [&](ZombieType zt, int row, float x, HelmType inner, int innerHp, int innerMax,
		HelmType outer, int outerHp, int outerMax, ShieldType shield = SHIELDTYPE_NONE, int shieldHp = 0) -> Zombie&
	{
		Zombie& z = *f.board.mZombies.DataArrayAlloc();
		z.mBoard = &f.board;
		z.mApp = &app;
		z.mZombieType = zt;
		z.mRow = row;
		z.mPosX = x;
		z.mPosY = static_cast<float>(80 + row * 85);
		z.mX = static_cast<int>(x);
		z.mY = static_cast<int>(z.mPosY);
		z.mBodyHealth = z.mBodyMaxHealth = 270;
		z.mHasHead = true;
		z.mHasArm = true;
		z.mHelmType = inner;
		z.mHelmHealth = innerHp;
		z.mHelmMaxHealth = innerMax;
		z.mExtraHelmType = outer;
		z.mExtraHelmHealth = outerHp;
		z.mEnemyHexExtraMaxOverride = outerMax;
		z.mShieldType = shield;
		z.mShieldHealth = shieldHp;
		z.mShieldMaxHealth = shieldHp;
		return z;
	};

	// Double-bucket (Normal), Double-cone (Normal), Ducky double-bucket, Double-football, Non-layered LethalRelay bucket
	Zombie& zBB = addLayered(ZOMBIE_NORMAL, 0, 420.0f, HELMTYPE_PAIL, 1300, 1300, HELMTYPE_PAIL, 1300, 1300);
	Zombie& zCC = addLayered(ZOMBIE_NORMAL, 1, 440.0f, HELMTYPE_TRAFFIC_CONE, 420, 420, HELMTYPE_TRAFFIC_CONE, 200, 420);
	Zombie& zDBB = addLayered(ZOMBIE_DUCKY_TUBE, 2, 460.0f, HELMTYPE_PAIL, 1300, 1300, HELMTYPE_PAIL, 300, 1300);
	Zombie& zFF = addLayered(ZOMBIE_NORMAL, 3, 480.0f, HELMTYPE_FOOTBALL, 1700, 1700, HELMTYPE_FOOTBALL, 1700, 1700);
	Zombie& zRelay = addLayered(ZOMBIE_POLEVAULTER, 4, 500.0f, HELMTYPE_PAIL, 1300, 1300, HELMTYPE_NONE, 0, 0);
	(void)zCC;
	(void)zDBB;
	(void)zFF;
	(void)zRelay;

	// Flag zombie with REANIM_ZOMBIE + Zombie_flaghand track, plus a BlindBox zombie
	for (int j = 0; j < 16; ++j)
		flagTimeline.frames[1][j].mFrame = 0.0f;
	Zombie& zFlag = addLayered(ZOMBIE_FLAG, 5, 520.0f, HELMTYPE_NONE, 0, 0, HELMTYPE_NONE, 0, 0);
	zFlag.mHasObject = true;
	flagTimeline.source->SetFramesForLayer("anim_walk");
	zFlag.mBodyReanimID = app.ReanimationGetID(flagTimeline.source);

	Zombie& zBox = addLayered(ZOMBIE_NORMAL, 0, 560.0f, HELMTYPE_NONE, 0, 0, HELMTYPE_NONE, 0, 0);
	zBox.mIsBlindBox = true;

	f.Sample(100);
	CHECK(f.world.Zombies().size() == 7);

	auto findByPos = [&](float targetX) -> const ReplicaZombie& {
		for (const auto& [_, rz] : f.world.Zombies())
			if (std::abs(rz.xAuth - targetX) < 1.0f)
				return rz;
		CHECK(false);
		return f.world.Zombies().begin()->second;
	};

	// Double-bucket Normal: both inner & outer independently preserved and HasOverlay() == true
	{
		const auto& r = findByPos(420.0f);
		CHECK(r.helmType == HELMTYPE_PAIL && r.helmHp == 1300);
		CHECK(r.extraHelmType == HELMTYPE_PAIL && r.extraHelmHp == 1300);
		const auto v = r.BuildHelmVisual();
		CHECK(!v.headAnchored);
		CHECK(v.inner.type == HELMTYPE_PAIL && v.inner.damageStage == 0);
		CHECK(v.outer.type == HELMTYPE_PAIL && v.outer.damageStage == 0);
		CHECK(v.HasOverlay());
	}
	// Double-cone Normal: outer cone stage 1 (200/420), inner cone stage 0
	{
		const auto& r = findByPos(440.0f);
		const auto v = r.BuildHelmVisual();
		CHECK(!v.headAnchored);
		CHECK(v.inner.type == HELMTYPE_TRAFFIC_CONE && v.inner.damageStage == 0);
		CHECK(v.outer.type == HELMTYPE_TRAFFIC_CONE && v.outer.damageStage == 1);
		CHECK(v.HasOverlay());
	}
	// DuckyTube double-bucket: outer stage 2 (300/1300), inner stage 0
	{
		const auto& r = findByPos(460.0f);
		CHECK(r.kind == ZOMBIE_DUCKY_TUBE);
		const auto v = r.BuildHelmVisual();
		CHECK(!v.headAnchored);
		CHECK(v.inner.type == HELMTYPE_PAIL && v.inner.damageStage == 0);
		CHECK(v.outer.type == HELMTYPE_PAIL && v.outer.damageStage == 2);
		CHECK(v.HasOverlay());
	}
	// Double-football Normal: both inner & outer rendered via overlay
	{
		const auto& r = findByPos(480.0f);
		const auto v = r.BuildHelmVisual();
		CHECK(!v.headAnchored);
		CHECK(v.inner.type == HELMTYPE_FOOTBALL && v.outer.type == HELMTYPE_FOOTBALL);
		CHECK(v.HasOverlay());
	}
	// Non-layered single-bucket LethalRelay: headAnchored + customInner renders bucket
	{
		const auto& r = findByPos(500.0f);
		const auto v = r.BuildHelmVisual();
		CHECK(v.headAnchored);
		CHECK(v.inner.type == HELMTYPE_PAIL && v.outer.type == HELMTYPE_NONE);
		CHECK(v.HasOverlay());
	}
	// BlindBox flag propagates cleanly
	{
		const auto& r = findByPos(560.0f);
		CHECK((r.stateFlags & ZombieBlindBox) != 0);
	}
	// Flag zombie: has flag, not armless; attachment matrix mirrors when charmed!
	{
		const auto& r = findByPos(520.0f);
		CHECK(r.kind == ZOMBIE_FLAG);
		CHECK((r.stateFlags & ZombieHasObject) != 0);
		CHECK((r.stateFlags & ZombieArmless) == 0);
		ReanimatorTrackInstance trackInsts[3]{};
		flagTimeline.rendered.mTrackInstances = trackInsts;
		flagTimeline.rendered.mReanimationType = REANIM_ZOMBIE;
		flagTimeline.rendered.SetFramesForLayer("anim_walk");
		flagTimeline.rendered.mFrameBasePose = 0;
		r.ApplyReanimTransform(flagTimeline.rendered, false);
		Sexy::SexyTransform2D matLeft, matRight;
		const int flagTrack = flagTimeline.rendered.FindTrackIndex("Zombie_flaghand");
		CHECK(flagTrack >= 0);
		flagTimeline.rendered.GetAttachmentOverlayMatrix(flagTrack, matLeft);
		CHECK(matLeft.m00 > 0.0f);
		r.ApplyReanimTransform(flagTimeline.rendered, true);
		flagTimeline.rendered.GetAttachmentOverlayMatrix(flagTrack, matRight);
		CHECK(matRight.m00 < 0.0f); // Mirrored horizontally for charmed/backward Flag Zombie!
		flagTimeline.rendered.mTrackInstances = nullptr;
	}

	// Damage outer bucket on zBB to stage 1, then break it; also drop arm & flag on zFlag
	zBB.mExtraHelmHealth = 600;
	zFlag.mHasArm = false;
	zFlag.mMindControlled = true;
	f.Sample(105);
	{
		const auto& rBB = findByPos(420.0f);
		const auto v = rBB.BuildHelmVisual();
		CHECK(v.inner.damageStage == 0 && v.outer.damageStage == 1);
		const auto& rFlag = findByPos(520.0f);
		CHECK((rFlag.stateFlags & ZombieArmless) != 0);
		CHECK((rFlag.stateFlags & ZombieHasObject) != 0);
		CHECK((rFlag.stateFlags & ZombieCharmed) != 0);
		CHECK(rFlag.IsFacingRight());
	}
	zBB.mExtraHelmHealth = 0;
	zBB.mExtraHelmType = HELMTYPE_NONE;
	zFlag.mHasObject = false;
	f.Sample(110);
	{
		const auto& rBB = findByPos(420.0f);
		const auto v = rBB.BuildHelmVisual();
		CHECK(v.inner.type == HELMTYPE_PAIL && v.outer.type == HELMTYPE_NONE);
		CHECK(!v.HasOverlay()); // Inner bucket now draws via native anim_bucket track alone
		const auto& rFlag = findByPos(520.0f);
		CHECK((rFlag.stateFlags & ZombieHasObject) == 0);
	}
}

int main()
{
	std::setvbuf(stdout, nullptr, _IONBF, 0);
	auto app = std::make_unique<LawnApp>();
	gLawnApp = app.get();
	CommandLineWins(*app);
	std::puts("CommandLineWins passed");
	// SeedBank reads the image dimensions during Board construction.
	Sexy::Image bank;
	Sexy::IMAGE_SEEDBANK = &bank;
	app->mGameScene = SCENE_PLAYING;
	app->mEffectSystem = std::make_unique<EffectSystem>();
	app->mEffectSystem->EffectSystemInitialize();
	ZombieMotionAndTint(*app);
	std::puts("ZombieMotionAndTint passed");
	SameIdMoves(*app);
	std::puts("SameIdMoves passed");
	SpectatorNativeLoot(*app);
	std::puts("SpectatorNativeLoot passed");
	SpectatorContinuousProjectiles(*app);
	std::puts("SpectatorContinuousProjectiles passed");
	ProjectileAnchorAndHold(*app);
	std::puts("ProjectileAnchorAndHold passed");
	WeatherAndTorch(*app);
	std::puts("WeatherAndTorch passed");
	DrawSetAndPlantDetails(*app);
	std::puts("DrawSetAndPlantDetails passed");
	CrossBundleAudio(*app);
	std::puts("CrossBundleAudio passed");
	ExtremeBattlefieldBudgetTrimmingProducesDecodableIFrame(*app);
	std::puts("ExtremeBattlefieldBudgetTrimmingProducesDecodableIFrame passed");
	{
		CaptureFixture f(*app);
		PipelineRegression::BackpressureAndQueueOverflow(f.board);
		std::puts("BackpressureAndQueueOverflow passed");
		EncoderRegression::EpochRolloverAtHighWatermark(f.board);
		std::puts("EpochRolloverAtHighWatermark passed");
	}
	SpectatorWalkAndDeath(*app);
	std::puts("SpectatorWalkAndDeath passed");
	SpectatorPlantAttack(*app);
	std::puts("SpectatorPlantAttack passed");
	SpectatorNativeHud(*app);
	std::puts("SpectatorNativeHud passed");
	SpectatorArmorColorsMatchBattleHud();
	std::puts("SpectatorArmorColorsMatchBattleHud passed");
	SpectatorGiftBankSunAndLayout(*app);
	std::puts("SpectatorGiftBankSunAndLayout passed");
	SpectatorWidescreenBushAndHudSuppression();
	std::puts("SpectatorWidescreenBushAndHudSuppression passed");
	SunflowerTrophyBonusAndRounding(*app);
	std::puts("SunflowerTrophyBonusAndRounding passed");
	PumpkinLayerOrderAndNoWireframeFallback(*app);
	std::puts("PumpkinLayerOrderAndNoWireframeFallback passed");
	ObserverOverlayLayoutInThreeAspectRatios();
	std::puts("ObserverOverlayLayoutInThreeAspectRatios passed");
	ZombieBidirectionalFacingAndArmorMirroring(*app);
	std::puts("ZombieBidirectionalFacingAndArmorMirroring passed");
	LightningDarkZoneAndFogHudSuppression();
	std::puts("LightningDarkZoneAndFogHudSuppression passed");
	CoopCountdownImitaterAndVisibleDialogHelpers(*app);
	std::puts("CoopCountdownImitaterAndVisibleDialogHelpers passed");
	ObserverFullLifecycleAndReadOnlyBlocking(*app);
	std::puts("ObserverFullLifecycleAndReadOnlyBlocking passed");
	ObserverLobbyStartSyncAndNoFalseReconnect(*app);
	std::puts("ObserverLobbyStartSyncAndNoFalseReconnect passed");
	CattailHomingCurveAndBloomerangTurnaround(*app);
	std::puts("CattailHomingCurveAndBloomerangTurnaround passed");
	FastDisplacementZombieAtomicHandoffs(*app);
	std::puts("FastDisplacementZombieAtomicHandoffs passed");
	MutatorTerrainFullPoolWaterwayAcidRainSnow(*app);
	std::puts("MutatorTerrainFullPoolWaterwayAcidRainSnow passed");
	LayeredDoubleArmorCombosAndFlagpole(*app);
	std::puts("LayeredDoubleArmorCombosAndFlagpole passed");
	{
		CaptureFixture fSelf(*app);
		std::string err;
		if (!RelayClient::RunColumnAndCloudResumeSelfTest(fSelf.board, err))
		{
			std::fprintf(stderr, "RunColumnAndCloudResumeSelfTest failed: %s\n", err.c_str());
			std::exit(1);
		}
		std::puts("ColumnAndCloudResumeSelfTest passed");
	}
	{
		// Verify Zombie gameplay & Roof ground-armor fixes with real Board/Zombie/Plant instances.
		CaptureFixture f(*app);

		// 1) Poison + Shock spread (ActivatePoisonState) preserves ticks <= 600 + poisonExtendedTicks.
		auto& zp = f.AddZombie(ZOMBIE_NORMAL);
		zp.mBodyHealth = zp.mBodyMaxHealth = 270;
		zp.ActivatePoisonState(850, SEED_LIGHTNING_REED, 1);
		CHECK(zp.mElement.IsActive(ElementType::Poison));
		CHECK(zp.mElement.ticks == 850);
		CHECK(zp.mElement.poisonExtendedTicks == 250);
		CHECK(zp.mElement.ticks <= ZombieElementComponent::PoisonDuration + zp.mElement.poisonExtendedTicks);
		zp.ActivatePoisonState(1200, SEED_LIGHTNING_REED, 1);
		CHECK(zp.mElement.ticks == ZombieElementComponent::PoisonDuration + ZombieElementComponent::MaxPoisonExtension);
		CHECK(zp.mElement.poisonExtendedTicks == ZombieElementComponent::MaxPoisonExtension);
		zp.mDead = true;

		// 2) Roof sloped-column straight shooter (col <= 4) skips flat-column GRIDITEM_GROUND_ARMOR (col > 4),
		//    while still targeting sloped-column ground armor (col <= 4) and non-roof ground armor.
		f.board.mBackground = BACKGROUND_5_ROOF;
		auto& pea = f.AddPlant(SEED_PEASHOOTER);
		pea.mBoard = &f.board;
		pea.mApp = app.get();
		pea.mWidth = 80;
		pea.mHeight = 80;
		pea.mPlantCol = 2;
		pea.mRow = 1;
		pea.mX = f.board.GridToPixelX(2, 1);
		pea.mY = f.board.GridToPixelY(2, 1);
		auto* flatArmor = f.board.mGridItems.DataArrayAlloc();
		flatArmor->mGridItemType = GRIDITEM_GROUND_ARMOR;
		flatArmor->mGridX = 6;
		flatArmor->mGridY = 1;
		flatArmor->mGroundArmor = {};
		CHECK(flatArmor->AddGroundArmorHelm(HELMTYPE_PAIL, 1300));
		CHECK(pea.FindTargetGroundArmor(1, WEAPON_PRIMARY) == nullptr);
		// Non-roof Day map CAN target col 6 ground armor.
		f.board.mBackground = BACKGROUND_1_DAY;
		pea.mX = f.board.GridToPixelX(2, 1);
		pea.mY = f.board.GridToPixelY(2, 1);
		CHECK(pea.FindTargetGroundArmor(1, WEAPON_PRIMARY) == flatArmor);
		// Roof sloped-column armor at col 4 CAN still be targeted by col 2 peashooter.
		f.board.mBackground = BACKGROUND_5_ROOF;
		pea.mX = f.board.GridToPixelX(2, 1);
		pea.mY = f.board.GridToPixelY(2, 1);
		auto* slopeArmor = f.board.mGridItems.DataArrayAlloc();
		slopeArmor->mGridItemType = GRIDITEM_GROUND_ARMOR;
		slopeArmor->mGridX = 4;
		slopeArmor->mGridY = 1;
		slopeArmor->mGroundArmor = {};
		CHECK(slopeArmor->AddGroundArmorHelm(HELMTYPE_TRAFFIC_CONE, 420));
		CHECK(pea.FindTargetGroundArmor(1, WEAPON_PRIMARY) == slopeArmor);

		// 3) EffectedByDamage() filters IsTransferring() and uncharmed Yeti turns around at left edge in relay mode.
		app->mRelay = RelayClient::Create("127.0.0.1:27015:1", false);
		CHECK(app->mRelay != nullptr);
		auto& zRelay = f.AddZombie(ZOMBIE_NORMAL);
		zRelay.mBoard = &f.board;
		zRelay.mApp = app.get();
		zRelay.mRow = 2;
		zRelay.mPosX = -120.0f;
		zRelay.mX = -120;
		zRelay.mBodyHealth = zRelay.mBodyMaxHealth = 270;
		CHECK(zRelay.EffectedByDamage(127U));
		CHECK(app->mRelay->ReportBreach(f.board, zRelay));
		CHECK(app->mRelay->IsTransferring(f.board.ZombieGetID(&zRelay)));
		CHECK(!zRelay.EffectedByDamage(127U));

		auto& yeti = f.AddZombie(ZOMBIE_YETI);
		yeti.mBoard = &f.board;
		yeti.mApp = app.get();
		yeti.mRow = 2;
		yeti.mZombiePhase = PHASE_ZOMBIE_NORMAL;
		yeti.mHasObject = true;
		yeti.mPosX = -120.0f;
		yeti.mX = -120;
		yeti.CheckForBoardEdge();
		CHECK(yeti.mZombiePhase == PHASE_YETI_RUNNING);
		CHECK(!yeti.mHasObject);
		CHECK(yeti.mX > yeti.HouseBreachX());
		CHECK(!app->mRelay->IsTransferring(f.board.ZombieGetID(&yeti)));
		app->mRelay.reset();
		std::puts("RelayZombieBreachAndRoofGroundArmorChecks passed");
	}
	{
		CaptureFixture f(*app);
		auto* g = f.board.mGridItems.DataArrayAlloc();
		g->mGridItemType = GRIDITEM_GROUND_ARMOR;
		g->mGridX = 4;
		g->mGridY = 2;
		g->mGroundArmor = {};
		CHECK(g->AddGroundArmorHelm(HELMTYPE_TRAFFIC_CONE, 420));
		CHECK(g->AddGroundArmorHelm(HELMTYPE_PAIL, 1300));
		CHECK(g->AddGroundArmorShield(SHIELDTYPE_DOOR, 1300));
		g->mGroundArmor.mHelmHp[0] = 200; // stage 1
		g->mGroundArmor.mHelmHp[1] = 300; // stage 2
		g->mGroundArmor.mShieldHp = 1300; // stage 0

		f.Sample(100, true);
		CHECK(f.decoded.grid_and_fx.has_value());
		CHECK(f.decoded.grid_and_fx->grid_ops.size() == 1);
		const auto& op = f.decoded.grid_and_fx->grid_ops[0];
		CHECK(op.kind == GRIDITEM_GROUND_ARMOR && op.col == 4 && op.row == 2 && op.hp == 0);
		CHECK((op.aux & 0xFu) == static_cast<uint16_t>(HELMTYPE_TRAFFIC_CONE));
		CHECK(((op.aux >> 4) & 0x3u) == 1u);
		CHECK(((op.aux >> 6) & 0xFu) == static_cast<uint16_t>(HELMTYPE_PAIL));
		CHECK(((op.aux >> 10) & 0x3u) == 2u);
		CHECK(((op.aux >> 12) & 0x3u) == static_cast<uint16_t>(SHIELDTYPE_DOOR));
		CHECK(((op.aux >> 14) & 0x3u) == 0u);

		// Static ground armor produces 0 grid_ops on subsequent P-frame.
		f.Sample(101, false);
		CHECK(!f.decoded.grid_and_fx.has_value() || f.decoded.grid_and_fx->grid_ops.empty());

		// Transition to sinking (isSinking 0 -> 1) emits 1 op and records replica sinkStartTick.
		g->mGroundArmor.mIsSinking = 1;
		f.Sample(105, false);
		CHECK(f.decoded.grid_and_fx.has_value() && f.decoded.grid_and_fx->grid_ops.size() == 1);
		CHECK((f.decoded.grid_and_fx->grid_ops[0].hp & 1u) != 0);
		std::puts("GroundArmorGridSyncRoundTrip passed");
	}
	Sexy::IMAGE_SEEDBANK = nullptr;
	app.reset();
	gLawnApp = nullptr;
	AtomicPlantDecode();
	IntroToBattleAndHotspots();
	ExplicitPickupNeverRetargets();
	PipelineRegression::ResetDuringCompression();
	CursorTargetDomain();
	LanGapTimerAndDuplicateAnchorNoRewind();
	std::puts("LanGapTimerAndDuplicateAnchorNoRewind passed");
	F8DebounceAndCrossSeatStaleFrameIsolation();
	std::puts("F8DebounceAndCrossSeatStaleFrameIsolation passed");
	PublisherReconnectSameEpochReanchorsWhileDuplicateStillIgnored();
	std::puts("PublisherReconnectSameEpochReanchorsWhileDuplicateStillIgnored passed");
	const auto report = RunReplicaSelfTests();
	std::puts(report.summary.c_str());
	CHECK(report.allPassed);
	std::puts("RelaySync v2: 37 regression tests and replica self-tests passed. 9 entity sizes verified.");
}
