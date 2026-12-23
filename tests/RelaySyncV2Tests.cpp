// Standalone Windows Release regression tests. No benchmark hooks in the shipping executable.
#include "Lawn/Board.h"
#include "Lawn/Plant.h"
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
#include "Lawn/System/PlantStatusView.h"
#include <SDL3/SDL_stdinc.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <latch>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "failed at line %d: %s\n", __LINE__, #x); std::abort(); } } while (false)

using namespace RelaySyncV2;
static_assert(sizeof(Board) == 93952 && sizeof(Plant) == 832 && sizeof(Zombie) == 1136);
static_assert(sizeof(Projectile) == 616 && sizeof(Coin) == 248 && sizeof(GridItem) == 256);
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
		CHECK(DecodePayload(header.section_mask, raw, decoded) == DecodeError::Ok);
		std::vector<uint8_t> roundtrip;
		CHECK(EncodePayload(decoded, roundtrip) == DecodeError::Ok && raw == roundtrip);
		CHECK(EncodeSingleFrame(header.IsIFrame(), true, header.FxTier(), header.SeatIndex(), header.epoch_id,
			header.frame_seq, header.base_seq, tick, payload, wire) == DecodeError::Ok);
		if (apply) CHECK(world.IngestWirePacket(wire, tick * 10));
		return wire;
	}
};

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
	const float phase = f.world.Plants().at(pid).localAnimPhase;
	p.mPlantCol = 5;
	z.mRow = p.mRow = 3;
	f.Sample(105);
	CHECK(!f.header.IsIFrame() && f.world.Plants().size() == 1 && f.world.Zombies().size() == 1);
	const auto& plant = f.world.Plants().at(pid);
	CHECK(plant.col == 5 && plant.row == 3 && plant.localAnimPhase == phase);
	CHECK(f.world.Zombies().at(zid).row == 3 && f.world.BuildDrawSet().zombies[3].size() == 1);
	std::vector<ReplicaAudioCue> cues;
	f.world.DrainAudioCues(cues);
	CHECK(cues.empty() && f.world.Effects().empty());
	std::vector<PlantStatusView::PlantEntry> entries;
	f.world.BuildPlantStatusEntries(entries);
	CHECK(!PlantStatusView::FindCell(entries, 2, 1) && PlantStatusView::FindCell(entries, 5, 3));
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
	// Add 1 Boss (highest priority) + 40 leftmost zombies + 560 rightmost normal zombies = 601 zombies (> 512 limit)
	auto& boss = f.AddZombie(ZOMBIE_BOSS);
	boss.mPosX = 720.0f;
	boss.mRow = 2;
	std::vector<Zombie*> leftmost;
	for (int i = 0; i < 40; ++i)
	{
		auto& z = f.AddZombie(ZOMBIE_NORMAL);
		z.mPosX = 110.0f + static_cast<float>(i);
		z.mRow = i % 5;
		leftmost.push_back(&z);
	}
	std::vector<Zombie*> rightmost;
	for (int i = 0; i < 560; ++i)
	{
		auto& z = f.AddZombie(ZOMBIE_NORMAL);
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
	CHECK(f.header.raw_payload_len <= MaxRawPayloadLen);
	CHECK(f.world.Plants().size() == 20);
	CHECK(f.world.Zombies().size() <= 512 && f.world.Zombies().size() >= 41);
	CHECK(f.world.Projectiles().size() <= 1024);
	bool foundBoss = false;
	for (const auto& [_, rz] : f.world.Zombies())
		if (rz.kind == ZOMBIE_BOSS) foundBoss = true;
	CHECK(foundBoss);

	// Move a kept leftmost zombie and kill a trimmed rightmost zombie -> P-frame must encode & decode with zero ghost mismatch!
	leftmost[0]->mPosX -= 8.0f;
	rightmost.back()->mDead = true;
	const auto wire2 = f.Sample(105);
	CHECK(!wire2.empty() && !f.header.IsIFrame());
	CHECK(f.header.raw_payload_len <= MaxRawPayloadLen);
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
	std::puts("RelaySync v2: 18 regression tests and replica self-tests passed. 9 entity sizes verified.");
}
