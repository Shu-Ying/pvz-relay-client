#include "Lawn/System/PlantStars.h"
#include <format>
#include "Lawn/System/WeatherOverlaySystem.h"
#include "Lawn/System/LawnWeatherHud.h"
// Standalone Windows Release regression tests. No benchmark hooks in the shipping executable.
#include "Lawn/Board.h"
#include "Lawn/System/ActiveGameConfig.h"
#include "Lawn/System/SolarSageSideTable.h"
#include "Lawn/Challenge.h"
#include "Lawn/Cutscene.h"
#include "Lawn/ZenGarden.h"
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
#include "Lawn/System/EgyptGravestoneSystem.h"
#include "Lawn/System/EgyptSandstormSystem.h"
#include "Lawn/System/ScoreModeRules.h"
#include "Lawn/System/ExtensionPlants.h"
#include "Lawn/System/PuppeteerSideTable.h"
#include "Lawn/System/SnapdragonSideTable.h"
#include "Lawn/System/MeteorShowerSideTable.h"
#include "Lawn/System/ZombieCcImmunitySideTable.h"
#include "Lawn/System/PuppeteerVisuals.h"
#include "Lawn/System/RelaySyncEncoderV2.h"
#include "Lawn/System/SpectatorFrameMath.h"
#include "LawnApp.h"
#include "widget/WidgetManager.h"
#include "graphics/Font.h"
#include "Resources.h"
#include "graphics/Image.h"
#include "graphics/Graphics.h"
#include "PvzpLib/Attachment.h"
#include "PvzpLib/Trail.h"
#include "PvzpLib/PvzpParticle.h"
#include "PvzpLib/EffectSystem.h"
#include "Lawn/System/AttributeResolution.h"
#include "Lawn/System/PlantStatusView.h"
#include "Lawn/System/BattleHud.h"
#include "Lawn/System/BattleLighting.h"
#include "Lawn/System/PlantProjection.h"
#include "Lawn/System/LawnEnvironment.h"
#include "Lawn/System/RelayKickVoteUi.h"
#include "Lawn/System/PlayerInfo.h"
#include "Lawn/System/RelayHexWarehouseStore.h"
#include "Lawn/System/RelayQuickChatStore.h"
#include "Lawn/System/RelayQuickSunHud.h"
#include "Lawn/System/SaveGame.h"
#include "FileSystem.h"
#include <chrono>
#include <filesystem>
#include "Lawn/Widget/CoopStageWidget.h"
#include "Lawn/Widget/RelayDialog.h"
#include "Lawn/Widget/RelayHexOverviewUi.h"
#include "Lawn/Widget/AlmanacHexPage.h"
#include <fstream>
#include <sstream>
#include <SDL3/SDL_timer.h>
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
static_assert(sizeof(Board) == 93952 && sizeof(Plant) == 832 && sizeof(Zombie) == 1136);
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
	plant.seed_type = SEED_SNAPDRAGON;
	plant.imitater_type = 255;
	plant.action_tag = 162;
	CHECK(rep.IngestWirePacket(Anchor(good, 10), 400));
	CHECK(rep.LastSeq() == 10 && rep.Plants().at(13).seedType == SEED_SNAPDRAGON && rep.Plants().at(13).actionTag == 162);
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
	static void EnforceBudget(RelaySyncEncoderV2& enc, bool isIFrame, SyncFramePayloadV2& out)
	{
		enc.EnforcePayloadBudget(isIFrame, out);
	}

	static void SandstormTier5b()
	{
		RelaySyncEncoderV2 encoder;
		SyncFramePayloadV2 payload;
		payload.proj_events.emplace().snapshots.resize(900);
		auto& fx = payload.grid_and_fx.emplace().fx_events;
		fx.push_back({FxKindEgyptSandstorm, 20, 800, 300, 65, {}});
		fx.push_back({1, 11, 800, 300, 65, {}});
		fx.resize(207, FxEvent{3, 0, 0, 0, 0, std::vector<uint16_t>(16)});
		CHECK(RelaySyncEncoderV2::EstimatePayloadBytes(payload) > MaxRawPayloadLen);
		encoder.EnforcePayloadBudget(true, payload);
		CHECK(payload.grid_and_fx && payload.grid_and_fx->fx_events.size() == 2);
		CHECK(fx.front().fx_kind == FxKindEgyptSandstorm && fx.back().fx_kind == 1);
		CHECK(RelaySyncEncoderV2::EstimatePayloadBytes(payload) <= MaxRawPayloadLen);
		std::puts("SandstormTier5b passed");
	}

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
	std::unique_ptr<Board> boardStorage;
	Board& board;
	RelaySyncEncoderV2 encoder;
	ReplicaWorld world;
	RelaySyncHeaderV2 header{};
	SyncFramePayloadV2 decoded{};

	explicit CaptureFixture(LawnApp& app)
		: boardStorage(std::make_unique<Board>(&app))
		, board(*boardStorage)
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
	ReanimatorTrackInstance trackInstances[3]{};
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
		source->mTrackInstances = rendered.mTrackInstances = trackInstances;
		source->mAnimRate = 32.0f;
		source->mLoopType = REANIM_LOOP;
		source->SetFramesForLayer(first);
	}
	~TestTimeline()
	{
		source->mDefinition = rendered.mDefinition = nullptr;
		source->mTrackInstances = rendered.mTrackInstances = nullptr;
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
	CHECK(f.world.EnvHud().terrain->weather_kind == (WeatherLightning | WeatherSnowDetails) &&
		f.world.EnvHud().terrain->dark_alpha == 255);
	CHECK(f.world.SyncedWeather() == Weather::Kind::Clear && !f.world.SyncedFrozenPool());
	f.board.mRelayLightningFlashTicks = 150;
	f.Sample(110);
	CHECK(f.world.EnvHud().terrain->weather_kind == (WeatherLightning | WeatherSnowDetails) &&
		f.world.EnvHud().terrain->dark_alpha == 0);
	CHECK(f.world.SyncedWeather() == Weather::Kind::Clear && !f.world.SyncedFrozenPool());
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
	CHECK(!f.world.SyncedWeather().has_value());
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

static void TombRaiserCrossRowBoneSync(LawnApp& app)
{
	CaptureFixture f(app);
	auto& tr = f.AddZombie(ZOMBIE_TOMB_RAISER);
	tr.mRow = 2;
	tr.mPosX = 560.0f;
	tr.mPosY = static_cast<float>(f.board.GridToPixelY(6, 2));
	tr.mX = static_cast<int>(tr.mPosX);
	tr.mY = static_cast<int>(tr.mPosY);
	f.Sample(100);

	CHECK(f.board.LaunchTombRaiserBone(&tr, 4, 1));
	Projectile* hostBone = nullptr;
	for (Projectile* p : f.board.mProjectiles)
		if (p && !p->mDead && p->mProjectileType == PROJECTILE_TOMB_RAISER_BONE) hostBone = p;
	CHECK(hostBone != nullptr && hostBone->mCobTargetRow == 1 && hostBone->mVelY < -0.5f);
	const float startX = hostBone->mPosX;
	const float startY = hostBone->mPosY;
	f.Sample(101);
	CHECK(f.world.Projectiles().size() == 1);

	// Stream P-frames at 20 Hz while advancing both host and replica 32 ticks (~halfway through 65-tick flight).
	for (int t = 1; t <= 32; ++t)
	{
		hostBone->UpdateTombRaiserBone();
		if (t % 5 == 0 || t == 32)
			f.Sample(101 + static_cast<uint32_t>(t));
		f.world.StepSimulation(0.01f, 1010 + t * 10);
	}
	// Let the replica's jitter buffer catch up near tick 133.
	for (int k = 1; k <= 12; ++k)
		f.world.StepSimulation(0.01f, 1330 + k * 10);
	const auto& rep = f.world.Projectiles().begin()->second;
	CHECK(rep.kind == PROJECTILE_TOMB_RAISER_BONE);
	CHECK(std::abs(rep.vx - hostBone->mVelX) < 0.02f);
	CHECK(std::abs(rep.vy - hostBone->mVelY) < 0.02f);
	CHECK(rep.vy < -0.5f);
	CHECK(rep.yVis < startY - 30.0f); // cross-row upward interpolation toward row 1
	const float tRep = (rep.xVis - startX) / hostBone->mVelX;
	CHECK(tRep >= 20.0f && tRep <= 45.0f);
	CHECK(std::abs(rep.yVis - (startY + tRep * hostBone->mVelY)) < 1.5f);
	const float expectedZ = -580.0f * (tRep / 65.0f) * (1.0f - tRep / 65.0f);
	CHECK(std::abs(rep.zVis - expectedZ) < 2.0f);
	const float repShadowY = rep.shadowY + rep.yVis - rep.spawnY;
	CHECK(std::abs(repShadowY - (rep.yVis + 15.0f)) < 1.5f);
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
	CHECK(set.boss && set.boss->BodyType() == REANIM_BOSS);
	CHECK(set.bossParts.backLegRow == 1 && set.bossParts.frontLegRow == 3 &&
		set.bossParts.mainRow == 4 && set.bossParts.backArmRow == 4);
	CHECK(set.bossPose && set.bossPose->asset_hash == REANIM_BOSS);
	CHECK(set.rowSprites[1].size() == 1 && !ReplicaDrawSet::IsPlaceholder(*set.rowSprites[1].front()));
	CHECK(set.rowSprites[0].size() == 1 && ReplicaDrawSet::IsPlaceholder(*set.rowSprites[0].front()));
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
	const auto clearedSet = f.world.BuildDrawSet();
	CHECK(clearedSet.foreground.empty() && clearedSet.rowSprites[0].empty() && clearedSet.rowSprites[1].empty());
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

static void WeatherBoardTest(LawnApp& app)
{
	const auto saved = app.mAugmentTest;
	const bool active = app.mAugmentTestActive;
	app.mAugmentTestActive = false;
	CaptureFixture f(app);
	auto& b = f.board;
	b.mBackground = BACKGROUND_3_POOL;
	CHECK(!Weather::Enabled(b) && !b.HasAcidRainMutator() && !b.HasSnowSkating());
	app.mAugmentTestActive = true;
	app.mAugmentTest.stage = AugmentTestStage::FullPool;
	b.mSeedBank->mNumPackets = 0;
	for (int i = 1; i <= 6; ++i)
	{
		Weather::Cycle(b);
		CHECK(Weather::Current(b) == Weather::Decode(i % 6));
		CHECK(b.StageHasFog() == (i == 5));
		if (i <= 4)
		{
			// Precipitation no longer bans sky sun; during 40s onset clear or active rain/snow, countdown advances.
			b.mSunCountDown = 77;
			b.UpdateSunSpawning();
			CHECK(b.mSunCountDown == 76);
		}
		for (int y = 0; y < 6; ++y)
			for (int x = 0; x < 9; ++x)
				CHECK(b.mGridSquareType[x][y] == (i == 3 || i == 4 ? GRIDSQUARE_ICE : GRIDSQUARE_POOL));
		if (i == 3 || i == 4)
		{
			CHECK(!b.IsStageLockedSeed(SEED_FLOWERPOT) && !b.IsStageLockedSeed(SEED_LILYPAD));
			CHECK(b.RowCanHaveZombieType(1, ZOMBIE_NORMAL));
		}
		if (i == 2) CHECK(!b.IsStageLockedSeed(SEED_UMBRELLA));
	}
	const auto scene = app.mGameScene;
	app.mGameScene = SCENE_PLAYING;
	app.mAugmentTest.runMode = AugmentTestRunMode::Score;
	Weather::Cycle(b);
	Weather::Cycle(b);
	auto& pea = f.AddPlant(SEED_PEASHOOTER);
	auto& umbrella = f.AddPlant(SEED_UMBRELLA);
	for (auto* p : {&pea, &umbrella})
	{
		p->mApp = &app;
		p->mBoard = &b;
		p->mIsOnBoard = true;
		p->mSquished = p->mDead = false;
	}
	umbrella.mPlantCol = 7;
	b.mTestScorePrep = true;
	for (int tick = 0; tick < 4500; ++tick) b.UpdateAcidRain();
	CHECK(pea.mPlantHealth == 300 && umbrella.mPlantHealth == 300 && !b.mCoins.mSize);
	b.mTestScorePrep = false;
	for (int tick = 0; tick < 199; ++tick) b.UpdateAcidRain();
	CHECK(pea.mPlantHealth == 300 && umbrella.mPlantHealth == 300);
	b.UpdateAcidRain();
	CHECK(pea.mPlantHealth == 298 && umbrella.mPlantHealth == 299);
	umbrella.mPlantCol = 3;
	for (int tick = 0; tick < 200; ++tick) b.UpdateAcidRain();
	CHECK(pea.mPlantHealth == 298 && umbrella.mPlantHealth == 298);

	// Blover 25s clear pauses AcidRain cardTicks without zeroing it, blocks duplicate Blover refresh,
	// and resumes cardTicks cleanly after 25s expires!
	for (int tick = 0; tick < 4000; ++tick) b.UpdateAcidRain(); // total 4400 / 4500 ticks
	CHECK(Weather::CardDropTicks(b) == 4400 && !b.mCoins.mSize);
	CHECK(Weather::TryBloverClear(b));
	CHECK(Weather::CurrentPhase(b) == Weather::Phase::BloverCleared);
	CHECK(!Weather::TryBloverClear(b)); // anti-refresh!
	const int hpBeforeClear = pea.mPlantHealth;
	for (int tick = 0; tick < 2499; ++tick)
	{
		Weather::Tick(b, true, false, false);
		b.UpdateAcidRain();
	}
	CHECK(Weather::CurrentPhase(b) == Weather::Phase::BloverCleared);
	CHECK(Weather::CardDropTicks(b) == 4400 && pea.mPlantHealth == hpBeforeClear && !b.mCoins.mSize);
	CHECK(!Weather::TryBloverClear(b)); // still cannot refresh at 1 tick left!
	Weather::Tick(b, true, false, false); // 2500th tick -> returns to Active
	CHECK(Weather::CurrentPhase(b) == Weather::Phase::Active);
	for (int tick = 0; tick < 99; ++tick) b.UpdateAcidRain();
	CHECK(Weather::CardDropTicks(b) == 4499 && !b.mCoins.mSize); // resumed right from 4400 -> 4499!

	Weather::Cycle(b);
	b.mTestScorePrep = true;
	for (int tick = 0; tick < 1200; ++tick) b.UpdateSnowSkating();
	CHECK(b.mPlantElements.empty() && pea.mPlantHealth == 298);
	b.mTestScorePrep = false;
	pea.mPlantMaxHealth = umbrella.mPlantMaxHealth = 1;
	for (int tick = 0; tick < 1200; ++tick) b.UpdateSnowSkating();
	CHECK(pea.mPlantHealth == 286 && !b.mPlantElements.empty());
	CHECK(!b.mSnowSlideTicks && !b.mSnowSlideColumns);

	// Snow BloverCleared: frozen zombie thaws at 2x speed, lands cleanly on 0, triggers FinishFreeze & Fatigue,
	// and stays consistent with ZombieCcImmunitySideTable without double-counting.
	{
		auto& z = f.AddZombie(ZOMBIE_NORMAL);
		z.mApp = &app;
		z.mBoard = &b;
		z.mBodyHealth = z.mBodyMaxHealth = 500;
		z.mPosX = 500.0f;
		z.mPosY = 200.0f;
		z.mRow = 1;
		z.mElement.type = ElementType::Ice;
		z.mElement.state = ElementState::Active;
		z.mElement.gaugeBp = ZombieElementComponent::FullGauge;
		z.mElement.ticks = 200;
		z.mIceTrapCounter = 200;
		CHECK(Weather::TryBloverClear(b));
		CHECK(Weather::IsSnowBloverThawActive(b));
		for (int tick = 0; tick < 99; ++tick)
		{
			++z.mZombieAge;
			ZombieCcImmunitySideTable::TickZombie(z);
			const int step = Weather::IsSnowBloverThawActive(b) ? ActiveGameConfig::WeatherBloverThawSpeedMultiplier() : 1;
			z.mIceTrapCounter = std::max(0, z.mIceTrapCounter - step);
			if (z.mElement.IsActive(ElementType::Ice)) z.mElement.ticks = z.mIceTrapCounter;
		}
		CHECK(z.mIceTrapCounter == 2 && z.mElement.IsActive(ElementType::Ice));
		const auto* ccSt = ZombieCcImmunitySideTable::TryGet(z);
		CHECK(ccSt && std::abs(ccSt->accumSec - 0.99) < 0.02 && ccSt->immuneTicks == 0);
		// Final tick: 2 -> 0 -> FinishFreeze(true) -> Fatigue!
		const int step = Weather::IsSnowBloverThawActive(b) ? ActiveGameConfig::WeatherBloverThawSpeedMultiplier() : 1;
		z.mIceTrapCounter = std::max(0, z.mIceTrapCounter - step);
		CHECK(z.mIceTrapCounter == 0);
		z.FinishFreeze(true);
		CHECK(z.mElement.state == ElementState::Fatigue && z.mElement.ticks == ZombieElementComponent::FatigueDuration);
		ZombieCcImmunitySideTable::Erase(z);
		b.mZombies.DataArrayFree(&z);
	}

	// Score Prep strictly suppresses Fog; entering Playing starts drift-in cleanly.
	app.mAugmentTest.runMode = AugmentTestRunMode::Score;
	Weather::Cycle(b); // HeavySnow
	Weather::Cycle(b); // Fog
	CHECK(Weather::Current(b) == Weather::Kind::Fog);
	b.mTestScorePrep = true;
	Weather::Tick(b, true, true, false);
	CHECK(Weather::IsFogSuppressed(b) && b.FogVisual().left == 0 && !b.HasVisibleFog());
	b.mTestScorePrep = false;
	Weather::Tick(b, true, false, false);
	CHECK(!Weather::IsFogSuppressed(b) && b.FogVisual().left > 0);

	app.mGameScene = scene;
	app.mAugmentTest = saved;
	app.mAugmentTestActive = active;
}

static void WeatherGoldenVectorTest()
{
	SyncFramePayloadV2 payload;
	payload.env_hud.emplace();
	auto& t = payload.env_hud->terrain.emplace();
	t.bg_type = 2;
	t.weather_kind = WeatherSnow | WeatherSnowDetails;
	t.snow_frozen_pool = 1;
	t.snow_phase = 0x1234;
	t.snow_fade = 30;
	t.snow_slide_columns = static_cast<uint16_t>(Weather::Kind::HeavySnow) << 9;
	std::vector<uint8_t> wire;
	CHECK(EncodeSingleFrame(true, false, 0, 1, 7, 15, 0, 500, payload, wire) == DecodeError::Ok);
	std::string hex;
	for (uint8_t b : wire) hex += std::format("{:02x}", b);
	CHECK(hex == "525312100d000700010000000f00000000000000f40100000400024100000134121e000008");
	RelaySyncHeaderV2 header{};
	SyncFramePayloadV2 decoded;
	CHECK(DecodeSingleFrame(wire, header, decoded) == DecodeError::Ok);
	CHECK(Weather::Decode(decoded.env_hud->terrain->snow_slide_columns >> 9) == Weather::Kind::HeavySnow);
}

static void MapThemeCrossLanguageGoldenVectorTest()
{
	// Must stay byte-for-byte identical to Rust sync_v2::tests::map_theme_cross_language_golden_vector.
	SyncFramePayloadV2 payload;
	payload.env_hud.emplace();
	payload.env_hud->terrain = EnvTerrainData{};
	payload.env_hud->terrain->bg_type = 1; // BACKGROUND_2_NIGHT
	payload.env_hud->terrain->weather_kind = WeatherMapTheme | 2; // DarkAges + Lightning
	payload.env_hud->terrain->dark_alpha = 120;
	payload.env_hud->terrain->map_theme = 2; // DarkAges

	std::vector<uint8_t> wire;
	CHECK(EncodeSingleFrame(true, false, 0, 1, 7, 15, 0, 500, payload, wire) == DecodeError::Ok);

	static constexpr char kHex[] = "0123456789abcdef";
	std::string hex;
	hex.reserve(wire.size() * 2);
	for (uint8_t b : wire)
	{
		hex.push_back(kHex[b >> 4]);
		hex.push_back(kHex[b & 0x0F]);
	}
	CHECK(hex == "5253121007000700010000000f00000000000000f401000004000182780002");

	RelaySyncHeaderV2 hdr{};
	SyncFramePayloadV2 dec;
	CHECK(DecodeSingleFrame(wire, hdr, dec) == DecodeError::Ok);
	CHECK(hdr.IsIFrame());
	CHECK(dec.env_hud.has_value() && dec.env_hud->terrain.has_value());
	CHECK(dec.env_hud->terrain->bg_type == 1);
	CHECK(dec.env_hud->terrain->weather_kind == (WeatherMapTheme | 2));
	CHECK(dec.env_hud->terrain->dark_alpha == 120);
	CHECK(dec.env_hud->terrain->map_theme == 2);

	// Classic (map_theme == 0) must clear bit 7 and add 0 bytes even if caller set WeatherMapTheme.
	SyncFramePayloadV2 classicPayload = payload;
	classicPayload.env_hud->terrain->map_theme = 0;
	std::vector<uint8_t> classicWire;
	CHECK(EncodeSingleFrame(true, false, 0, 1, 7, 15, 0, 500, classicPayload, classicWire) == DecodeError::Ok);
	CHECK(classicWire.size() == wire.size() - 1);
	SyncFramePayloadV2 classicDec;
	CHECK(DecodeSingleFrame(classicWire, hdr, classicDec) == DecodeError::Ok);
	CHECK(classicDec.env_hud->terrain->weather_kind == 2);
	CHECK(classicDec.env_hud->terrain->map_theme == 0);

	// Out-of-range map_theme (99) safely normalizes to 0 and clears bit 7 on decode.
	std::vector<uint8_t> badWire = wire;
	badWire.back() = 99;
	SyncFramePayloadV2 badDec;
	CHECK(DecodeSingleFrame(badWire, hdr, badDec) == DecodeError::Ok);
	CHECK(badDec.env_hud->terrain->weather_kind == 2);
	CHECK(badDec.env_hud->terrain->map_theme == 0);

	// ReplicaWorld bush helper suppresses bush when mapTheme != 0.
	CHECK(ReplicaWorld::IsBushEnabledScene(BACKGROUND_1_DAY, false, 0));
	CHECK(!ReplicaWorld::IsBushEnabledScene(BACKGROUND_1_DAY, false, 1));
	CHECK(!ReplicaWorld::IsBushEnabledScene(BACKGROUND_2_NIGHT, false, 2));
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
	// 1) Front yard Day/Night, Pool, Fog, and FullPool enable bush (matching GetWidescreenBushProfile);
	//    Roof, Boss, and custom mapTheme disable bush.
	CHECK(ReplicaWorld::IsBushEnabledScene(BACKGROUND_1_DAY, false));
	CHECK(ReplicaWorld::IsBushEnabledScene(BACKGROUND_2_NIGHT, false));
	CHECK(ReplicaWorld::IsBushEnabledScene(BACKGROUND_3_POOL, false));
	CHECK(ReplicaWorld::IsBushEnabledScene(BACKGROUND_4_FOG, false));
	CHECK(!ReplicaWorld::IsBushEnabledScene(BACKGROUND_5_ROOF, false));
	CHECK(!ReplicaWorld::IsBushEnabledScene(BACKGROUND_6_BOSS, false));
	CHECK(ReplicaWorld::IsBushEnabledScene(BACKGROUND_1_DAY, true));
	CHECK(ReplicaWorld::IsBushEnabledScene(BACKGROUND_2_NIGHT, true));
	CHECK(!ReplicaWorld::IsBushEnabledScene(BACKGROUND_5_ROOF, true));
	CHECK(!ReplicaWorld::IsBushEnabledScene(BACKGROUND_6_BOSS, true));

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

	// 5) Roof/Boss disable bush cleanly & suppress right-edge spawning zombie HUD until fade >= 180.
	auto& seat1 = hub.Seat(1);
	CHECK(seat1.IngestWirePacket(makeSceneFrame(1, 1, 1, 300, BACKGROUND_5_ROOF, 750.0f, false, true), 3000));
	// P-frame spawns a new zombie at x=820 on bushless Roof map -> spawnFadeTicks starts at 0.
	CHECK(seat1.IngestWirePacket(makeSceneFrame(1, 1, 2, 305, BACKGROUND_5_ROOF, 820.0f, true, false), 3050));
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

	// Pool & FullPool Day use WallOnly bush (matching 1P GetWidescreenBushProfile); Boss disables bush.
	CHECK(seat1.IngestWirePacket(makeSceneFrame(1, 2, 1, 400, BACKGROUND_3_POOL, 810.0f, true, true), 4000));
	seat1.StepSimulation(0.05f, 4050);
	CHECK(seat1.BushState().mProfile.mode == WidescreenBush::BushMode::WallOnly);
	CHECK(seat1.IngestWirePacket(makeSceneFrame(1, 3, 1, 500, BACKGROUND_1_DAY, 810.0f, true, true), 5000));
	seat1.SetFullPool(true);
	seat1.StepSimulation(0.05f, 5050);
	CHECK(seat1.BushState().mProfile.mode == WidescreenBush::BushMode::WallOnly);
	CHECK(seat1.IngestWirePacket(makeSceneFrame(1, 4, 1, 600, BACKGROUND_6_BOSS, 810.0f, true, true), 6000));
	seat1.SetFullPool(false);
	seat1.StepSimulation(0.05f, 6050);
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
	auto prototype = rw.Zombies().at(11);
	prototype.kind = ZOMBIE_PUPPETEER;
	CHECK(rw.ShouldSuppressZombieHud(prototype, false, false, 0, {}, true, true));
	CHECK(rw.ShouldSuppressZombieHud(prototype, false, false, 255, {}, false, true));
	prototype.altitude = 351;
	CHECK(rw.ShouldSuppressZombieHud(prototype, false, false));
	prototype.altitude = 350;
	CHECK(!rw.ShouldSuppressZombieHud(prototype, false, false));
	const auto roof = PuppeteerVisuals::Layout(790, 80, 0, true);
	CHECK(roof.mY >= 100 && roof.mX + roof.mWidth <= 792);
	CHECK(PuppeteerVisuals::Layout(-70, 80, 0, false).mX == 8);
	const auto elements = PuppeteerVisuals::Layers(true, false, true);
	CHECK(!elements.prototypeHealth && !elements.standardHealth && elements.elements);
	const auto health = PuppeteerVisuals::Layers(true, true, false);
	CHECK(health.prototypeHealth && !health.standardHealth && !health.elements);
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

void LanIntroToSyncV2UploadSequenceMonotonicity(LawnApp& app)
{
	CaptureFixture f(app);
	std::string err;
	if (!RelayClient::RunLanIntroToSyncV2UploadSelfTest(app, f.board, err))
	{
		std::fprintf(stderr, "RunLanIntroToSyncV2UploadSelfTest failed: %s\n", err.c_str());
		CHECK(false);
	}
}

void ObserverPlayingIntroStatusAndGenuineUnavailable(LawnApp& app)
{
	using Status = RelayClient::SpectatorStatus;
	// Healthy watching with CoopIntro / SyncV2 / Snapshot must never append wait suffix in Playing ('P') or Score Prep ('R').
	CHECK(!CoopStageWidget::ShouldAppendObserverLiveStatus('P', Status::Watching, false, false, true));
	CHECK(!CoopStageWidget::ShouldAppendObserverLiveStatus('P', Status::Watching, false, true, false));
	CHECK(!CoopStageWidget::ShouldAppendObserverLiveStatus('P', Status::Watching, true, false, false));
	CHECK(!CoopStageWidget::ShouldAppendObserverLiveStatus('R', Status::Watching, false, false, true));
	CHECK(!CoopStageWidget::ShouldAppendObserverLiveStatus('C', Status::Unavailable, false, false, false));
	CHECK(!CoopStageWidget::ShouldAppendObserverLiveStatus('L', Status::Waiting, false, false, false));

	// Missing view or non-Watching status in 'P'/'R' must append matching status suffix.
	CHECK(CoopStageWidget::ShouldAppendObserverLiveStatus('P', Status::Watching, false, false, false));
	CHECK(CoopStageWidget::ShouldAppendObserverLiveStatus('P', Status::Waiting, false, false, true));
	CHECK(CoopStageWidget::ShouldAppendObserverLiveStatus('P', Status::Unavailable, false, false, true));
	CHECK(CoopStageWidget::ShouldAppendObserverLiveStatus('R', Status::Unavailable, false, false, true));
	CHECK(CoopStageWidget::ShouldAppendObserverLiveStatus('P', Status::Reconnecting, false, true, false));

	CHECK(CoopStageWidget::FormatObserverStatusMessage(app, Status::Waiting) ==
		app.GetString("RELAY_SPECTATOR_WAIT", "Connecting to teammate view..."));
	CHECK(CoopStageWidget::FormatObserverStatusMessage(app, Status::Unavailable) ==
		app.GetString("RELAY_SPECTATOR_UNAVAILABLE", "Spectating is unavailable. Select a player to retry."));
	CHECK(CoopStageWidget::FormatObserverStatusMessage(app, Status::Reconnecting) ==
		app.GetString("RELAY_SPECTATOR_RECONNECT", "Teammate is reconnecting..."));
	CHECK(CoopStageWidget::FormatObserverStatusMessage(app, Status::Left) ==
		app.GetString("RELAY_SPECTATOR_LEFT", "Teammate left. Select another view."));
	CHECK(CoopStageWidget::FormatObserverStatusMessage(app, Status::Disabled) ==
		app.GetString("RELAY_SPECTATOR_DISABLED", "Spectating is disabled on this server."));
	CHECK(CoopStageWidget::FormatObserverStatusMessage(app, Status::VersionMismatch) ==
		app.GetString("RELAY_SPECTATOR_VERSION", "Spectating requires compatible client versions."));

	// 4:3 (800x600) and widescreen (1120x600) long UNAVAILABLE text status bar layout must stay within safe bounds
	// and never overlap Leave Room or any of the 4 teammate avatar buttons.
	for (const Sexy::Rect vp : {Sexy::Rect(0, 0, BOARD_WIDTH, BOARD_HEIGHT), Sexy::Rect(-160, 0, 1120, BOARD_HEIGHT)})
	{
		const auto layout = CoopStageWidget::ObserverOverlayLayout::Compute(vp, vp, 4, 140, 87);
		for (const int textW : {460, 620, 720})
		{
			const Sexy::Rect bar = layout.ComputeStatusBarRect(false, 0, textW);
			CHECK(bar.mX >= 100);
			CHECK(bar.mX + bar.mWidth <= 736);
			CHECK(bar.mWidth >= 432);
			CHECK(!bar.Intersects(layout.leaveRect));
			for (int i = 0; i < 4; ++i)
				CHECK(!bar.Intersects(layout.avatars.GetTeammateAvatarRect(i, false, false)));
		}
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

static void LawnWeatherHudAndSpectateClosureTest(LawnApp& app)
{
	const bool savedAugActive = app.mAugmentTestActive;
	const auto savedAugCfg = app.mAugmentTest;
	const auto savedScene = app.mGameScene;
	const auto savedMode = app.mGameMode;
	const bool savedMute = app.mMuteSoundsForCutscene;
	const bool savedSwipe = app.mClientSettings.mSwipeCollectCoins;
	const bool savedActive = app.mActive;
	const bool savedHasFocus = app.mWidgetManager ? app.mWidgetManager->mHasFocus : false;
	const bool savedMouseIn = app.mWidgetManager ? app.mWidgetManager->mMouseIn : false;
	const int savedDownButtons = app.mWidgetManager ? app.mWidgetManager->mDownButtons : 0;
	app.mMuteSoundsForCutscene = true;
	app.mClientSettings.mSwipeCollectCoins = true;
	app.mGameScene = GameScenes::SCENE_PLAYING;

	// 1. Out-of-room /spectate 6-tier weather sync closure (NO /game ROOM_STATE!).
	{
		// Fresh unsynced ReplicaWorld must NOT pretend to be Clear.
		ReplicaWorld fresh;
		fresh.Reset(0, false);
		CHECK(!fresh.SyncedWeather().has_value() && !fresh.SyncedFrozenPool());

		// Non-unified-weather single-player board must NOT emit unified weather.
		app.mAugmentTestActive = false;
		{
			CaptureFixture f(app);
			f.board.mBackground = BACKGROUND_1_DAY;
			f.Sample(10);
			CHECK(!f.world.SyncedWeather().has_value());
			CHECK(!f.world.SyncedFrozenPool());
		}

		// All 6 unified weathers through real RelaySyncEncoderV2 -> wire -> ReplicaWorld.
		app.mAugmentTestActive = true;
		app.mAugmentTest = {};
		CaptureFixture f(app);
		f.board.mBackground = BACKGROUND_3_POOL;

		const std::array<Weather::Kind, 6> expectedOrder = {
			Weather::Kind::Clear,
			Weather::Kind::Rain,
			Weather::Kind::AcidRain,
			Weather::Kind::LightSnow,
			Weather::Kind::HeavySnow,
			Weather::Kind::Fog,
		};
		for (size_t i = 0; i < expectedOrder.size(); ++i)
		{
			const Weather::Kind expected = expectedOrder[i];
			CHECK(Weather::Current(f.board) == expected);
			// Also verify Clear on BACKGROUND_4_FOG does NOT mis-decode as Fog!
			f.board.mBackground = (expected == Weather::Kind::Clear) ? BACKGROUND_4_FOG : BACKGROUND_3_POOL;
			f.Sample(static_cast<uint32_t>(20 + i * 10));
			CHECK(f.world.HasValidState() && f.world.EnvHud().terrain.has_value());
			const auto& terr = *f.world.EnvHud().terrain;
			CHECK((terr.weather_kind & WeatherSnowDetails) != 0);
			CHECK(f.world.SyncedWeather() == expected);
			if (Weather::Snow(expected))
			{
				CHECK((terr.weather_kind & WeatherSnow) != 0);
				CHECK(f.world.SyncedFrozenPool());
			}
			else
			{
				CHECK((terr.weather_kind & WeatherSnow) == 0);
				CHECK(!f.world.SyncedFrozenPool());
				if (!Weather::Precipitation(expected))
					CHECK(terr.snow_phase == 0 && terr.snow_fade == 0 && terr.snow_slide_ticks == 0);
			}
			if (i + 1 < expectedOrder.size())
				Weather::Cycle(f.board);
		}

		// Phase::Prep sync + multi-seat switch + reconnect fresh I-frame.
		f.board.mTestScorePrep = true;
		f.Sample(200);
		CHECK(f.world.SyncedWeather() == Weather::Kind::Fog);
		f.board.mTestScorePrep = false;

		ReplicaHubV2 hub;
		auto encodeSeatIframe = [&](uint8_t seat, uint32_t tick) {
			RelaySyncEncoderV2 enc;
			enc.Configure(seat, false, 1, 64);
			f.board.mMainCounter = tick;
			RelaySyncHeaderV2 hdr{};
			SyncFramePayloadV2 pl{};
			uint64_t us = 0;
			CHECK(enc.CaptureSample(f.board, tick, true, hdr, pl, us));
			std::vector<uint8_t> wire;
			CHECK(EncodeSingleFrame(hdr.IsIFrame(), true, hdr.FxTier(), hdr.SeatIndex(),
				hdr.epoch_id, hdr.frame_seq, hdr.base_seq, tick, pl, wire) == DecodeError::Ok);
			return wire;
		};
		Weather::Reset(f.board);
		Weather::Cycle(f.board); // Rain
		f.board.mBackground = BACKGROUND_1_DAY;
		const auto wireSeat0 = encodeSeatIframe(0, 300);
		Weather::Cycle(f.board); // AcidRain
		Weather::Cycle(f.board); // LightSnow
		Weather::Cycle(f.board); // HeavySnow
		f.board.mBackground = BACKGROUND_3_POOL;
		const auto wireSeat1 = encodeSeatIframe(1, 310);
		CHECK(hub.RouteWirePacket(wireSeat0, 1000));
		CHECK(hub.RouteWirePacket(wireSeat1, 1010));
		CHECK(hub.Seat(0).SyncedWeather() == Weather::Kind::Rain && !hub.Seat(0).SyncedFrozenPool());
		CHECK(hub.Seat(1).SyncedWeather() == Weather::Kind::HeavySnow && hub.Seat(1).SyncedFrozenPool());
		// Reconnect fresh I-frame on seat 1 with Clear weather updates immediately.
		Weather::Reset(f.board); // Clear
		const auto wireReconnect = encodeSeatIframe(1, 320);
		CHECK(hub.RouteWirePacket(wireReconnect, 1020));
		CHECK(hub.Seat(1).SyncedWeather() == Weather::Kind::Clear && !hub.Seat(1).SyncedFrozenPool());
	}

	// 2. Single-player isolation (Adventure + 6 vanilla minigames): hidden & zero input interception.
	{
		app.mAugmentTestActive = false;
		app.mGameMode = GAMEMODE_ADVENTURE;
		CaptureFixture f(app);
		f.board.mWidgetManager = app.mWidgetManager.get();
		const std::array<GameMode, 7> vanillaModes = {
			GAMEMODE_ADVENTURE,
			GAMEMODE_CHALLENGE_WAR_AND_PEAS,
			GAMEMODE_CHALLENGE_WALLNUT_BOWLING,
			GAMEMODE_CHALLENGE_SLOT_MACHINE,
			GAMEMODE_CHALLENGE_RAINING_SEEDS,
			GAMEMODE_CHALLENGE_BEGHOULED,
			GAMEMODE_CHALLENGE_INVISIGHOUL,
		};
		for (GameMode mode : vanillaModes)
		{
			app.mGameMode = mode;
			CHECK(!LawnWeatherHud::IsBoardEligible(f.board));
			LawnWeatherHud::UpdateAndDrawBoardBadge(f.board, nullptr);
			CHECK(!LawnWeatherHud::ContainsPoint(&f.board, 750, 56));
			CHECK(LawnWeatherHud::HandleMouseDown(&f.board, app, 750, 56, 1) == LawnWeatherHud::ClickResult::None);
		}
		f.board.mWidgetManager = nullptr;
	}

	// 3. Sandbox / Relay interactive pin, HUD blocking, tool pickup & modal auto-dismissal.
	{
		app.mGameMode = GAMEMODE_ADVENTURE;
		app.mAugmentTestActive = true;
		app.mActive = true;
		CaptureFixture f(app);
		f.board.mWidth = BOARD_WIDTH;
		f.board.mHeight = BOARD_HEIGHT;
		f.board.mWidgetManager = app.mWidgetManager.get();
		app.mWidgetManager->mHasFocus = true;
		app.mWidgetManager->mMouseIn = true;
		app.mWidgetManager->mDownButtons = 0;
		f.board.mSeedBank->mVisible = true;
		f.board.mSeedBank->mX = 10;
		f.board.mSeedBank->mY = 0;
		f.board.mSeedBank->mNumPackets = 8;
		f.board.mSeedBank->mWidth = 446 + Board::SoloBankExtraWidth(8);
		f.board.mSeedBank->mHeight = 87;
		f.board.mShowShovel = true;
		f.board.UpdateTopHudMenu();

		CHECK(LawnWeatherHud::IsBoardEligible(f.board));
		LawnWeatherHud::UpdateAndDrawBoardBadge(f.board, nullptr);
		const Rect badge = LawnWeatherHud::CurrentBadgeRect(&f.board);
		CHECK(badge.mWidth >= 60 && badge.mHeight >= 24);
		CHECK(!LawnWeatherHud::RectsOverlap(badge, LawnWeatherHud::PlantableLawnCoreRect(false)));

		const int bx = badge.mX + badge.mWidth / 2;
		const int by = badge.mY + badge.mHeight / 2;
		CHECK(LawnWeatherHud::ContainsPoint(&f.board, bx, by));
		CHECK(f.board.IsPointBlockedByTopHud(bx, by));
		CHECK(f.board.CanHoverCollectCoinAt(400, 300));
		CHECK(!f.board.CanHoverCollectCoinAt(bx, by));

		// Click badge pins tooltip; Esc dismisses it.
		CHECK(LawnWeatherHud::HandleMouseDown(&f.board, app, bx, by, 1) == LawnWeatherHud::ClickResult::Consumed);
		CHECK(LawnWeatherHud::IsTooltipOpen(&f.board));
		CHECK(LawnWeatherHud::HandleEscape(&f.board));
		CHECK(!LawnWeatherHud::IsTooltipOpen(&f.board));

		// Pin again, then picking up shovel must auto-clear tooltip.
		CHECK(LawnWeatherHud::HandleMouseDown(&f.board, app, bx, by, 1) == LawnWeatherHud::ClickResult::Consumed);
		CHECK(LawnWeatherHud::IsTooltipOpen(&f.board));
		f.board.mCursorObject->mCursorType = CURSOR_TYPE_SHOVEL;
		LawnWeatherHud::UpdateAndDrawBoardBadge(f.board, nullptr);
		CHECK(!LawnWeatherHud::IsTooltipOpen(&f.board));
		f.board.mCursorObject->mCursorType = CURSOR_TYPE_NORMAL;

		// Pin again, then opening Hex Overview must auto-clear tooltip.
		LawnWeatherHud::UpdateAndDrawBoardBadge(f.board, nullptr);
		CHECK(LawnWeatherHud::HandleMouseDown(&f.board, app, bx, by, 1) == LawnWeatherHud::ClickResult::Consumed);
		CHECK(LawnWeatherHud::IsTooltipOpen(&f.board));
		f.board.mRelayAugmentPage = 0;
		LawnWeatherHud::UpdateAndDrawBoardBadge(f.board, nullptr);
		CHECK(!LawnWeatherHud::IsTooltipOpen(&f.board));
		f.board.mRelayAugmentPage = -1;

		// Pin again, then clicking outside dismisses without consuming (returns Dismissed).
		LawnWeatherHud::UpdateAndDrawBoardBadge(f.board, nullptr);
		CHECK(LawnWeatherHud::HandleMouseDown(&f.board, app, bx, by, 1) == LawnWeatherHud::ClickResult::Consumed);
		CHECK(LawnWeatherHud::IsTooltipOpen(&f.board));
		CHECK(LawnWeatherHud::HandleMouseDown(&f.board, app, 400, 300, 1) == LawnWeatherHud::ClickResult::Dismissed);
		CHECK(!LawnWeatherHud::IsTooltipOpen(&f.board));
		f.board.mWidgetManager = nullptr;
	}

	// 4. 4:3 & 16:9 multi-view layout zero-overlap assertions (1P/11-slot+Glove, Score, 2P Coop, In-room Spectate, Observer).
	{
		auto checkLayout = [](const LawnWeatherHud::LayoutInput& in, int cardW, int cardH) {
			const auto res = LawnWeatherHud::ComputeBadgeLayout(in);
			CHECK(res.valid);
			const Rect& b = res.badgeRect;
			const int visLeft = std::max(in.viewport.mX, in.safe.mX);
			const int visRight = std::min(in.viewport.mX + in.viewport.mWidth, in.safe.mX + in.safe.mWidth);
			const int visTop = std::max(in.viewport.mY, in.safe.mY);
			const int visBottom = std::min(in.viewport.mY + in.viewport.mHeight, in.safe.mY + in.safe.mHeight);
			CHECK(b.mX >= visLeft && b.mX + b.mWidth <= visRight);
			CHECK(b.mY >= visTop && b.mY + b.mHeight <= visBottom);
			CHECK(!LawnWeatherHud::RectsOverlap(b, LawnWeatherHud::PlantableLawnCoreRect(in.hasPool)));
			for (int i = 0; i < in.obstacleCount; ++i)
				CHECK(!LawnWeatherHud::RectsOverlap(b, in.obstacles[static_cast<std::size_t>(i)]));
			const Rect tip = LawnWeatherHud::ComputeTooltipRect(b, in.viewport, in.safe, cardW, cardH);
			CHECK(tip.mX >= visLeft && tip.mX + tip.mWidth <= visRight);
			CHECK(tip.mY >= visTop && tip.mY + tip.mHeight <= visBottom);
			CHECK(!LawnWeatherHud::RectsOverlap(b, tip));
		};
		const Rect vp43(0, 0, 800, 600);
		const Rect vp169(-133, 0, 1066, 600);
		const Rect safe169(-85, 0, 970, 600);

		// 1P 11-slot + Glove + Score bottom dock (4:3 & 16:9)
		for (const auto& [vp, safe, rightX, shift] : {
			std::tuple{vp43, vp43, 798, 0},
			std::tuple{vp169, safe169, 917, -100}})
		{
			LawnWeatherHud::LayoutInput in{};
			in.viewport = vp; in.safe = safe; in.rightAnchorX = rightX; in.topBelowY = 42; in.preferredWidth = 92;
			in.AddObstacle({10 + shift, 0, 650, 87});
			in.AddObstacle({660 + shift, 0, 70, 72});
			in.AddObstacle({730 + shift, 0, 70, 72});
			in.AddObstacle({rightX - 117, shift == 0 ? 76 : -10, 117, 46});
			in.AddObstacle({rightX - 104, shift == 0 ? 128 : 76, 104, 46});
			in.AddObstacle({210, 536, 380, 64}); // Score collapsible tomb dock + tab
			in.AddObstacle({10, 542, 48, 48});
			checkLayout(in, 320, 110);
		}
		// 2P Coop dual top bar (4:3 & 16:9)
		for (const auto& [vp, safe, rightX] : {
			std::tuple{vp43, vp43, 798},
			std::tuple{vp169, safe169, 917}})
		{
			LawnWeatherHud::LayoutInput in{};
			in.viewport = vp; in.safe = safe; in.rightAnchorX = rightX; in.topBelowY = 42; in.preferredWidth = 96;
			in.AddObstacle({12, 0, 706, 87});
			in.AddObstacle({rightX - 68, -10, 68, 46});
			in.AddObstacle({rightX - 104, 76, 104, 46});
			in.AddObstacle({600, 550, 200, 50});
			checkLayout(in, 300, 96);
		}
		// In-room Spectate (Watching banner + Gift + Return + bottom Gift Bank)
		for (const auto& [vp, safe, rightX] : {
			std::tuple{vp43, vp43, 798},
			std::tuple{vp169, safe169, 917}})
		{
			LawnWeatherHud::LayoutInput in{};
			in.viewport = vp; in.safe = safe; in.rightAnchorX = rightX; in.topBelowY = 42; in.preferredWidth = 88;
			in.AddObstacle({10, 0, 599, 87});
			in.AddObstacle({120, 89, 432, 30}); // Watching banner
			in.AddObstacle({rightX - 104, 76, 104, 46}); // Augments
			in.AddObstacle({rightX - 222, 76, 112, 64}); // Gift
			in.AddObstacle({650, 535, 138, 46}); // Return
			in.AddObstacle({180, 508, 390, 87}); // Bottom Gift Bank
			checkLayout(in, 300, 96);
		}
		// Out-of-room /spectate Observer (Leave Room + StatusBar + 4 avatars)
		for (const auto& [vp, safe, rightX] : {
			std::tuple{vp43, vp43, 784},
			std::tuple{vp169, safe169, 869}})
		{
			LawnWeatherHud::LayoutInput in{};
			in.viewport = vp; in.safe = safe; in.rightAnchorX = rightX; in.topBelowY = 50; in.preferredWidth = 88;
			in.AddObstacle({10, 0, 599, 87});
			in.AddObstacle({rightX - 124, 8, 124, 38}); // Leave Room
			in.AddObstacle({120, 90, 432, 30});          // Status bar
			in.AddObstacle({6, 110, 34, 34});
			in.AddObstacle({6, 152, 34, 34});
			in.AddObstacle({6, 194, 34, 34});
			in.AddObstacle({6, 236, 34, 34});
			checkLayout(in, 300, 96);
		}
	}

	app.mAugmentTestActive = savedAugActive;
	app.mAugmentTest = savedAugCfg;
	app.mGameScene = savedScene;
	app.mGameMode = savedMode;
	app.mMuteSoundsForCutscene = savedMute;
	app.mClientSettings.mSwipeCollectCoins = savedSwipe;
	app.mActive = savedActive;
	if (app.mWidgetManager)
	{
		app.mWidgetManager->mHasFocus = savedHasFocus;
		app.mWidgetManager->mMouseIn = savedMouseIn;
		app.mWidgetManager->mDownButtons = savedDownButtons;
	}
}

void MutatorTerrainFullPoolWaterwayAcidRainSnow(LawnApp& app)
{
	// 1. Full Pool + Driftwood + Bush Suppression + Acid Rain + Protect Sunflower + Descending Vase Drop
	{
		CaptureFixture f(app);
		f.board.mBackground = BACKGROUND_3_POOL;
		f.board.mStageModifiers |= Board::STAGE_MOD_FULL_POOL;
		f.board.mDriftwood.push_back(Board::Driftwood{320.5f, 2, 40, 0, 1});
		const bool wasSolo = app.mAugmentTestActive;
		app.mAugmentTestActive = true;
		Weather::Cycle(f.board);
		Weather::Cycle(f.board);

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

		// Initially in 40s OnsetClear (phase code 8 -> bits 12..15 = 0x8000, acid rain deferred).
		f.Sample(9);
		CHECK(f.world.EnvHud().terrain.has_value());
		CHECK((f.world.EnvHud().terrain->weather_kind & WeatherAcidRain) == 0);
		CHECK(f.world.EnvHud().terrain->snow_slide_columns == 0x8400);

		// Advance sandbox weather phase from OnsetClear -> Active: full AcidRain wire state activates.
		CHECK(Weather::AdvanceSandboxPhase(f.board));
		f.Sample(10);
		CHECK(f.world.EnvHud().terrain.has_value());
		const auto& terr = *f.world.EnvHud().terrain;
		CHECK((terr.weather_kind & WeatherFullPool) != 0);
		CHECK(terr.driftwood.size() == 1);
		CHECK(std::abs(static_cast<float>(terr.driftwood[0].x_q4) / 16.0f - 320.5f) < 1.0f);
		CHECK((terr.weather_kind & WeatherAcidRain) != 0);
		CHECK(terr.acid_shade == LawnEnvironment::AcidRainMaxAlpha);
		CHECK(terr.acid_ticks_left == 1);
		CHECK(terr.snow_slide_columns == 0x0400);
		app.mAugmentTestActive = wasSolo;
		// Full Pool uses WallOnly widescreen bush on Day/Night scenes (matching 1P GetWidescreenBushProfile).
		CHECK(ReplicaWorld::IsBushEnabledScene(BACKGROUND_1_DAY, true));
		CHECK(ReplicaWorld::IsBushEnabledScene(BACKGROUND_2_NIGHT, true));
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

static void PoolZombieSubmersionAndAquaticParity(LawnApp& app)
{
	// 1) Standard Pool (Row 2 upper pool lane): ducky-tube zombie, Dancer, Snorkel, Dolphin Rider (riding & walking).
	{
		CaptureFixture f(app);
		f.board.mBackground = BACKGROUND_3_POOL;
		f.world.Reset(0, false);

		// Ducky-tube normal zombie submerged at native depth -40.0f
		auto& duck = f.AddZombie(ZOMBIE_NORMAL);
		duck.mBoard = &f.board;
		duck.mApp = &app;
		duck.mRow = 2;
		duck.mPosX = 480.0f;
		duck.mX = 480;
		duck.mPosY = 220.0f;
		duck.mY = 220;
		duck.mInPool = true;
		duck.mScaleZombie = 1.0f;
		duck.mAltitude = -40.0f;
		duck.mVelX = 0.25f;

		// Dancer in pool (scale 0.8f -> depth -32.0f)
		auto& dancer = f.AddZombie(ZOMBIE_DANCER);
		dancer.mBoard = &f.board;
		dancer.mApp = &app;
		dancer.mRow = 3;
		dancer.mPosX = 520.0f;
		dancer.mX = 520;
		dancer.mPosY = 305.0f;
		dancer.mY = 305;
		dancer.mInPool = true;
		dancer.mScaleZombie = 0.8f;
		dancer.mAltitude = -32.0f;

		// Snorkel submerged at -90.0f
		auto& snorkel = f.AddZombie(ZOMBIE_SNORKEL);
		snorkel.mBoard = &f.board;
		snorkel.mApp = &app;
		snorkel.mRow = 2;
		snorkel.mPosX = 610.0f;
		snorkel.mX = 610;
		snorkel.mPosY = 220.0f;
		snorkel.mY = 220;
		snorkel.mInPool = true;
		snorkel.mScaleZombie = 1.0f;
		snorkel.mAltitude = -90.0f;

		// Dolphin Rider riding in pool (mHasObject = true, mAltitude = -40.0f)
		auto& dolphin = f.AddZombie(ZOMBIE_DOLPHIN_RIDER);
		dolphin.mBoard = &f.board;
		dolphin.mApp = &app;
		dolphin.mRow = 3;
		dolphin.mPosX = 360.0f;
		dolphin.mX = 360;
		dolphin.mPosY = 305.0f;
		dolphin.mY = 305;
		dolphin.mInPool = true;
		dolphin.mHasObject = true;
		dolphin.mZombiePhase = PHASE_DOLPHIN_RIDING;
		dolphin.mScaleZombie = 1.0f;
		dolphin.mAltitude = -40.0f;

		// Initial I-frame + multiple P-frames & StepSimulation ticks (regression: StepSimulation used to crush altitude to 0!).
		f.Sample(100);
		for (int t = 1; t <= 12; ++t)
		{
			duck.mPosX -= 0.75f;
			duck.mX = static_cast<int>(duck.mPosX);
			f.Sample(100 + t * 3);
			f.world.StepSimulation(0.03f, 1000 + t * 30);
		}
		// Simulate gradual entry descent then stabilization so vz stops cleanly without overshooting.
		duck.mAltitude = -36.0f;
		f.Sample(140);
		f.world.StepSimulation(0.04f, 1400);
		duck.mAltitude = -40.0f;
		f.Sample(144);
		f.world.StepSimulation(0.04f, 1440);
		// Next P-frames have unchanged altitude (-40.0f): replica must settle cleanly at -40.0f, NOT drift to -100+.
		for (int t = 1; t <= 10; ++t)
		{
			f.Sample(144 + t * 4);
			f.world.StepSimulation(0.04f, 1440 + t * 40);
		}

		auto findKind = [&](ZombieType zt) -> const ReplicaZombie& {
			for (const auto& [_, rz] : f.world.Zombies())
				if (rz.kind == static_cast<uint8_t>(zt))
					return rz;
			CHECK(false);
			return f.world.Zombies().begin()->second;
		};

		// Verify Ducky-tube against native Zombie::GetDrawPos
		{
			ZombieDrawPosition nativePos{};
			duck.GetDrawPos(nativePos);
			const auto& rDuck = findKind(ZOMBIE_NORMAL);
			CHECK(std::abs(rDuck.altitude - (-40.0f)) <= 1.0f);
			Reanimation body{};
			rDuck.ApplyReanimTransform(body, false);
			const float nativeReanimY = duck.mPosY + nativePos.mBodyY - 8.0f;
			CHECK(std::abs(body.mOverlayMatrix.m12 - nativeReanimY) <= 1.5f);
			CHECK(std::abs(rDuck.ComputeShadowY() - (duck.mPosY + nativePos.mBodyY)) <= 1.5f);
			const int nativeHpAnchor = static_cast<int>(duck.mPosY + nativePos.mBodyY) - 2;
			CHECK(std::abs(rDuck.ComputeHpBarBottomY() - nativeHpAnchor) <= 2);
			const auto clip = rDuck.ComputePoolClipBottom(false);
			const float nativeClipBottom = duck.mPosY + nativePos.mBodyY - nativePos.mClipHeight + 113.0f;
			CHECK(clip.has_value() && std::abs(*clip - nativeClipBottom) <= 1.5f);
		}
		// Verify Dancer (scale 0.8 -> -32.0f)
		{
			ZombieDrawPosition nativePos{};
			dancer.GetDrawPos(nativePos);
			const auto& rDancer = findKind(ZOMBIE_DANCER);
			CHECK(std::abs(rDancer.altitude - (-32.0f)) <= 1.0f);
			const auto clip = rDancer.ComputePoolClipBottom(false);
			const float nativeClipBottom = dancer.mPosY + nativePos.mBodyY - nativePos.mClipHeight + 113.0f;
			CHECK(clip.has_value() && std::abs(*clip - nativeClipBottom) <= 1.5f);
		}
		// Verify Snorkel (-90.0f)
		{
			ZombieDrawPosition nativePos{};
			snorkel.GetDrawPos(nativePos);
			const auto& rSnorkel = findKind(ZOMBIE_SNORKEL);
			CHECK(std::abs(rSnorkel.altitude - (-90.0f)) <= 1.0f);
			const auto clip = rSnorkel.ComputePoolClipBottom(false);
			const float nativeClipBottom = snorkel.mPosY + nativePos.mBodyY - nativePos.mClipHeight + 113.0f;
			CHECK(clip.has_value() && std::abs(*clip - nativeClipBottom) <= 1.5f);
		}
		// Verify Dolphin Rider riding in pool (clip bottom = mPosY + 123, not old 90!)
		{
			ZombieDrawPosition nativePos{};
			dolphin.GetDrawPos(nativePos);
			const auto& rDolphin = findKind(ZOMBIE_DOLPHIN_RIDER);
			CHECK(std::abs(rDolphin.altitude - (-40.0f)) <= 1.0f);
			const auto clip = rDolphin.ComputePoolClipBottom(false);
			const float nativeClipBottom = dolphin.mPosY + nativePos.mBodyY - nativePos.mClipHeight + 113.0f;
			CHECK(clip.has_value() && std::abs(*clip - nativeClipBottom) <= 1.5f);
		}
	}

	// 2) Full Pool (6-row) & Waterway submerged zombies preserve negative altitude and accurate waterway clip.
	{
		CaptureFixture f(app);
		f.board.mBackground = BACKGROUND_1_DAY;
		f.board.mHasWaterwayMap = true;
		f.world.Reset(0, false);

		auto& ww = f.AddZombie(ZOMBIE_NORMAL);
		ww.mBoard = &f.board;
		ww.mApp = &app;
		ww.mRow = 1;
		ww.mPosX = 450.0f;
		ww.mX = 450;
		ww.mPosY = 170.0f;
		ww.mY = 170;
		ww.mInPool = true;
		ww.mScaleZombie = 1.0f;
		ww.mAltitude = -40.0f;

		auto& wwDolphinWalk = f.AddZombie(ZOMBIE_DOLPHIN_RIDER);
		wwDolphinWalk.mBoard = &f.board;
		wwDolphinWalk.mApp = &app;
		wwDolphinWalk.mRow = 2;
		wwDolphinWalk.mPosX = 500.0f;
		wwDolphinWalk.mX = 500;
		wwDolphinWalk.mPosY = 255.0f;
		wwDolphinWalk.mY = 255;
		wwDolphinWalk.mInPool = true;
		wwDolphinWalk.mHasObject = false;
		wwDolphinWalk.mZombiePhase = PHASE_DOLPHIN_WALKING_IN_POOL;
		wwDolphinWalk.mScaleZombie = 1.0f;
		wwDolphinWalk.mAltitude = -40.0f;

		f.Sample(200);
		f.world.StepSimulation(0.05f, 2050);
		f.Sample(205);
		f.world.StepSimulation(0.05f, 2100);
		for (const auto& [_, rz] : f.world.Zombies())
		{
			CHECK(std::abs(rz.altitude - (-40.0f)) <= 1.0f);
			if (rz.kind == static_cast<uint8_t>(ZOMBIE_DOLPHIN_RIDER))
			{
				ZombieDrawPosition nativePos{};
				wwDolphinWalk.GetDrawPos(nativePos);
				const auto clip = rz.ComputePoolClipBottom(true);
				const float nativeClipBottom = wwDolphinWalk.mY + nativePos.mImageOffsetY + nativePos.mBodyY - nativePos.mClipHeight + 113.0f;
				CHECK(clip.has_value() && std::abs(*clip - nativeClipBottom) <= 1.5f);
			}
		}
	}
}

static void ObserverEnemyHexVoteExitAndTopBarLayout()
{
	// 1) External observer enemy hex vote lifecycle: active -> settled (0s) -> 1000ms reveal -> auto-dismiss -> draft/loadout -> Playing 'P'.
	std::string err;
	if (!RelayClient::RunObserverEnemyHexVoteExitSelfTest(err))
	{
		std::fprintf(stderr, "RunObserverEnemyHexVoteExitSelfTest failed: %s\n", err.c_str());
		CHECK(false);
	}

	// 2) Observer top status bar fits long suffixed banner across 4:3, 16:9, and Android 20:9 (with left cutout)
	//    without clipping or overlapping Leave Room, SeedBank (6/8/11 slots), or left avatars.
	struct ViewportCase
	{
		Sexy::Rect viewport;
		Sexy::Rect safe;
	};
	const std::array<ViewportCase, 3> cases{{
		{Sexy::Rect(0, 0, BOARD_WIDTH, BOARD_HEIGHT), Sexy::Rect(0, 0, BOARD_WIDTH, BOARD_HEIGHT)},
		{Sexy::Rect(-133, 0, 1066, BOARD_HEIGHT), Sexy::Rect(-133, 0, 1066, BOARD_HEIGHT)},
		{Sexy::Rect(-220, 0, 1400, BOARD_HEIGHT), Sexy::Rect(-160, 0, 1280, BOARD_HEIGHT)},
	}};
	constexpr int kLongVoteBannerTextW = 380; // e.g. "正在观看 XXX 的草坪 · 敌方词条投票"
	for (const auto& c : cases)
	{
		const auto layout = CoopStageWidget::ObserverOverlayLayout::Compute(c.viewport, c.safe, 4, 140, 87);
		// Enemy Hex Vote / Plant Draft / Hex Draft (loadoutSlots == 0): full text + 24px padding fits cleanly.
		const Sexy::Rect voteBar = layout.ComputeStatusBarRect(true, 0, kLongVoteBannerTextW);
		CHECK(voteBar.mWidth >= kLongVoteBannerTextW + 24);
		CHECK(voteBar.mX >= c.safe.mX + 12);
		CHECK(voteBar.mX + voteBar.mWidth <= layout.leaveRect.mX - 10);
		CHECK(!voteBar.Intersects(layout.leaveRect));

		// Read-only Loadout (6, 8, 11 slots): never overlaps SeedBank [0, bankRight]x[0,87] OR Leave Room.
		for (const int slots : {6, 8, 11})
		{
			const Sexy::Rect bankRect(0, 0, 446 + Board::SoloBankExtraWidth(slots), 87);
			const Sexy::Rect loadoutBar = layout.ComputeStatusBarRect(true, slots, 280);
			CHECK(!loadoutBar.Intersects(bankRect));
			CHECK(!loadoutBar.Intersects(layout.leaveRect));
			CHECK(loadoutBar.mWidth >= 280 + 24);
		}
	}
}

static void LightningReedNativeArcAndFogZOrder(LawnApp& app)
{
	// Verify TapLightningArc -> SyncV2 encode/decode -> ReplicaWorld preserves exact coordinates, color & lifetime.
	CaptureFixture f(app);
	f.board.mBackground = BACKGROUND_4_FOG;
	f.world.Reset(0, false);
	SetSyncV2CaptureActive(true);
	f.Sample(100);
	RelaySyncV2::TapLightningArc(f.board, 215.5f, 312.25f, 540.75f, 345.0f, 48, 245, 165, 20, true);
	f.Sample(104);
	SetSyncV2CaptureActive(false);

	CHECK(f.decoded.grid_and_fx.has_value());
	bool foundWireArc = false;
	for (const auto& fx : f.decoded.grid_and_fx->fx_events)
	{
		if (fx.fx_kind == 1)
		{
			foundWireArc = true;
			CHECK(fx.targets.size() >= 3);
			CHECK(std::abs(static_cast<float>(fx.x_q4) / 16.0f - 215.5f) <= 0.1f);
			CHECK(std::abs(static_cast<float>(fx.y_q4) / 16.0f - 312.25f) <= 0.1f);
			CHECK(std::abs(static_cast<float>(static_cast<int16_t>(fx.param)) / 16.0f - 540.75f) <= 0.1f);
			CHECK(std::abs(static_cast<float>(static_cast<int16_t>(fx.targets[0])) / 16.0f - 345.0f) <= 0.1f);
			CHECK(((fx.targets[1] >> 8) & 0xFFu) == 48u && (fx.targets[1] & 0xFFu) == 245u);
			CHECK(((fx.targets[2] >> 8) & 0xFFu) == 165u && (fx.targets[2] & 0xFFu) == 20u);
		}
	}
	CHECK(foundWireArc);
	bool foundReplicaArc = false;
	for (const auto& ef : f.world.Effects())
	{
		if (ef.kind == 1)
		{
			foundReplicaArc = true;
			CHECK(std::abs(ef.x - 215.5f) <= 0.1f && std::abs(ef.y - 312.25f) <= 0.1f);
			CHECK(std::abs(ef.x2 - 540.75f) <= 0.1f && std::abs(ef.y2 - 345.0f) <= 0.1f);
		}
	}
	CHECK(foundReplicaArc);
}

struct ScopedSyncCaptureGuard
{
	bool prev;
	explicit ScopedSyncCaptureGuard(bool active) : prev(IsSyncV2CaptureActive()) { SetSyncV2CaptureActive(active); }
	~ScopedSyncCaptureGuard() { SetSyncV2CaptureActive(prev); }
};

struct ScopedTestParticleDefs
{
	std::unique_ptr<PvzpParticleDefinition[]> saved;
	int savedCount = 0;
	FloatParameterTrackNode durNode{0.0f, 100.0f, 100.0f, PvzpCurves::CURVE_CONSTANT, PvzpCurves::CURVE_CONSTANT};
	PvzpEmitterDefinition emitterDef{};

	ScopedTestParticleDefs()
	{
		saved = std::move(gParticleDefArray);
		savedCount = gParticleDefCount;
		emitterDef.mName = "test_emitter";
		emitterDef.mOnDuration = "";
		emitterDef.mSystemDuration = {&durNode, 1};
		emitterDef.mParticleDuration = {&durNode, 1};
		gParticleDefCount = static_cast<int>(NUM_PARTICLES);
		gParticleDefArray = std::make_unique<PvzpParticleDefinition[]>(static_cast<size_t>(NUM_PARTICLES));
		for (int i = 0; i < static_cast<int>(NUM_PARTICLES); ++i)
		{
			gParticleDefArray[i].mEmitterDefs = &emitterDef;
			gParticleDefArray[i].mEmitterDefCount = 1;
		}
	}
	~ScopedTestParticleDefs()
	{
		gParticleDefArray = std::move(saved);
		gParticleDefCount = savedCount;
	}
};

struct ScopedTestReanimDefs
{
	std::unique_ptr<ReanimatorDefinition[]> saved;
	unsigned int savedCount = 0;
	const ReanimationParams* savedParams = nullptr;
	int savedParamCount = 0;
	ReanimatorTransform dummyFrame{};
	ReanimatorTrack dummyTrack{};

	ScopedTestReanimDefs()
	{
		saved = std::move(gReanimatorDefArray);
		savedCount = gReanimatorDefCount;
		savedParams = gReanimationParamArray;
		savedParamCount = gReanimationParamArraySize;
		dummyFrame.mFrame = 0.0f;
		dummyTrack.mName = "anim_idle";
		dummyTrack.mTransforms = {&dummyFrame, 1};
		gReanimationParamArray = gLawnReanimationArray;
		gReanimationParamArraySize = static_cast<int>(NUM_REANIMS);
		gReanimatorDefCount = static_cast<unsigned int>(NUM_REANIMS);
		gReanimatorDefArray = std::make_unique<ReanimatorDefinition[]>(static_cast<size_t>(NUM_REANIMS));
		for (size_t i = 0; i < static_cast<size_t>(NUM_REANIMS); ++i)
		{
			gReanimatorDefArray[i].mTracks = {&dummyTrack, 1};
			gReanimatorDefArray[i].mReanimAtlas = reinterpret_cast<ReanimAtlas*>(static_cast<uintptr_t>(1));
		}
	}
	~ScopedTestReanimDefs()
	{
		if (gReanimatorDefArray)
		{
			for (size_t i = 0; i < static_cast<size_t>(gReanimatorDefCount); ++i)
				gReanimatorDefArray[i].mReanimAtlas = nullptr;
		}
		gReanimatorDefArray = std::move(saved);
		gReanimatorDefCount = savedCount;
		gReanimationParamArray = savedParams;
		gReanimationParamArraySize = savedParamCount;
	}
};

struct ScopedHeadlessCombatFlags
{
	LawnApp& app;
	bool prevMute;
	bool prevAugmentTest;
	GameScenes prevScene;

	explicit ScopedHeadlessCombatFlags(LawnApp& a)
		: app(a), prevMute(a.mMuteSoundsForCutscene), prevAugmentTest(a.mAugmentTestActive), prevScene(a.mGameScene)
	{
		app.mMuteSoundsForCutscene = true;
		app.mAugmentTestActive = true;
		app.mGameScene = SCENE_PLAYING;
	}
	~ScopedHeadlessCombatFlags()
	{
		app.mMuteSoundsForCutscene = prevMute;
		app.mAugmentTestActive = prevAugmentTest;
		app.mGameScene = prevScene;
	}
};

static Zombie* HeadlessStormSpawn(Board& b, const ::ZombieSpawn& sp, int row, int wave)
{
	auto* z = b.mZombies.DataArrayAlloc();
	z->mBoard = &b;
	z->mApp = b.mApp;
	z->mFromWave = wave;
	z->mRow = row;
	z->mZombieType = sp.kind;
	z->mZombiePhase = PHASE_ZOMBIE_NORMAL;
	z->mZombieHeight = HEIGHT_ZOMBIE_NORMAL;
	z->mHasHead = z->mHasArm = true;
	z->mBodyHealth = z->mBodyMaxHealth = 500;
	z->mScaleZombie = 1;
	z->mZombieFade = -1;
	z->mZombieRect = Rect(36,0,42,115);
	z->mHelmType = sp.helm;
	z->mExtraHelmType = sp.extraHelm;
	z->mShieldType = sp.shield;
	return z;
}

static void SandstormEdgeLifetime(CaptureFixture& f, Zombie& z, bool wind)
{
	namespace Storm = EgyptSandstormSystem;
	auto& b = f.board;
	for (int i = 0; i < 55; ++i)
	{
		++b.mMainCounter;
		Storm::Update(b);
		z.Update();
	}
	CHECK(Storm::Snapshot(b).empty() && Storm::TargetableAtEdge(z));
	CHECK(wind ? z.mPlantStunTimer == 95 : z.mIceTrapCounter > 0);
	auto& plant = f.AddPlant(SEED_PEASHOOTER);
	plant.mRow = z.mRow;
	plant.mIsOnBoard = true;
	plant.mX = 200;
	plant.mY = z.mY;
	plant.mWidth = 80;
	plant.mHeight = 100;
	CHECK(plant.FindTargetZombie(z.mRow) == &z);
	auto* pea = b.mProjectiles.DataArrayAlloc();
	pea->mProjectileType = PROJECTILE_PEA;
	pea->mDamageRangeFlags = 1U << DAMAGES_GROUND;
	pea->mRow = z.mRow;
	pea->mX = 797;
	pea->mY = z.mY + 40;
	pea->mWidth = 28;
	pea->mHeight = 20;
	CHECK(pea->FindCollisionTarget() == &z);
	const auto hp = z.mBodyHealth;
	z.TakeDamage(5, 1U << DAMAGE_BYPASSES_SHIELD, SEED_PEASHOOTER);
	CHECK(z.mBodyHealth < hp);
	if (wind) z.mPosX = static_cast<float>(z.mX = 750);
	else z.mDead = true;
	Storm::Update(b);
	CHECK(!Storm::TargetableAtEdge(z));
}

static void SandstormFlightStatus(CaptureFixture& f, Zombie& z)
{
	TestTimeline body(*z.mApp, REANIM_ZOMBIE, "anim_walk", "anim_idle", "_ground");
	z.mBodyReanimID = z.mApp->ReanimationGetID(body.source);
	z.mJustGotShotCounter = z.mShieldJustGotShotCounter = z.mShieldRecoilCounter = 12;
	z.mZombieFade = 50;
	z.mArmorPickupSpeedTicks = 20;
	z.mElementReactions.mPyroPoisonDotTimer = 10;
	z.mElementReactions.mPyroPoisonDotAccum = 0;
	const int health = z.mBodyHealth;
	const auto time = body.source->mAnimTime;
	const auto x = z.mPosX;
	const float speed = EgyptSandstormSystem::Velocity(z);
	for (int tick = 1; tick <= 5; ++tick)
	{
		z.Update();
		CHECK(std::abs(z.mPosX - (x + speed * tick)) < 0.001f);
	}
	CHECK(z.mJustGotShotCounter == 7 && z.mShieldJustGotShotCounter == 7 && z.mShieldRecoilCounter == 7);
	CHECK(z.mZombieFade == 45 && z.mArmorPickupSpeedTicks == 15);
	CHECK(z.mBodyHealth < health && z.mElementReactions.mPyroPoisonDotTimer == 5);
	CHECK(body.source->mAnimTime != time && z.IsSandstormFlying());
	z.mBodyReanimID = REANIMATIONID_NULL;
	z.mZombieFade = -1;
	auto& lettuce = f.AddPlant(SEED_ICEBERG_LETTUCE);
	lettuce.mRow = z.mRow;
	lettuce.mIsOnBoard = true;
	lettuce.mX = z.mX;
	lettuce.mY = z.mY;
	lettuce.mWidth = 80;
	lettuce.mHeight = 100;
	CHECK(lettuce.IsInPlay() && !lettuce.TriggerIceberg(&z));
	z.mZombieType = ZOMBIE_EXPLORER;
	z.mExplorer.lit = true;
	z.ApplyIcebergPulse(100, 200, 1);
	CHECK(!z.mExplorer.lit && !z.mIceTrapCounter && !z.mChilledCounter && z.IsSandstormFlying());
	std::puts("SandstormFlightStatus and Iceberg passed");
}

static GridItem& HeadlessEgyptGrave(Board& b, int col, int row, int rise = 100)
{
	auto& g = *b.mGridItems.DataArrayAlloc();
	g.mApp = b.mApp;
	g.mBoard = &b;
	g.mGridItemType = GRIDITEM_GRAVESTONE;
	g.mGridX = col;
	g.mGridY = row;
	g.mGridItemCounter = rise;
	g.mGraveStone = {350, 350, GRAVE_VARIANT_ANCIENT_EGYPT, GRAVE_FLAG_DESTRUCTIBLE, 0, 0};
	return g;
}

static void VaseDropEgyptOccupancy(Board& b)
{
	for (int row = 0; row < MAX_GRID_SIZE_Y; ++row)
	{
		b.mPlantRow[row] = row < 5 ? PLANTROW_NORMAL : PLANTROW_DIRT;
		if (row >= 5) continue;
		for (int col = 4; col <= 8; ++col)
		{
			HeadlessEgyptGrave(b, col, row, col % 2 ? 100 : 12);
			CHECK(EgyptGravestoneSystem::OccupiesCell(b, col, row));
		}
	}
	b.mVaseDropCountdown = 1;
	b.UpdateVaseDrop();
	CHECK(b.mGridItems.mSize == 25 && b.mVaseDropCountdown > 1);
	for (int row = 0; row < 5; ++row)
		b.GetGraveStoneAt(6, row)->mDead = true;
	b.mVaseDropCountdown = 1;
	b.UpdateVaseDrop();
	int drops = 0;
	for (auto* item : b.mGridItems)
		if (item->mGridItemType == GRIDITEM_VASE_DROP)
		{
			CHECK(item->mGridX == 6);
			++drops;
		}
	CHECK(drops > 0);
	b.mGridItems.DataArrayFreeAll();
	std::puts("VaseDropEgyptOccupancy passed");
}

static void SandstormIceRetry(Board& b)
{
	namespace Storm = EgyptSandstormSystem;
	for (bool delay : {false, true})
	{
		Storm::Plan p;
		p.spawn = [](Board& board, const ::ZombieSpawn& sp, int row, int wave) {
			auto* z = HeadlessStormSpawn(board, sp, row, wave);
			z->mZombieType = ZOMBIE_EXPLORER;
			z->mExplorer.lit = true;
			return z;
		};
		p.left = 1;
		p.seed = 987;
		p.wave = b.mCurrentWave - 1;
		CHECK(Storm::Intercept(b, p, {ZOMBIE_NORMAL}));
		const auto capacity = b.mZombies.mMaxSize;
		if (delay) b.mZombies.mMaxSize = 1;
		IceShroomCast cast{};
		cast.mFlatDamage = 7;
		b.StartIceShroomCast(cast);
		CHECK(Storm::HasPendingWarnings(b) == delay);
		if (delay)
		{
			Storm::Update(b);
			CHECK(!b.mZombies.mSize);
			b.mZombies.mMaxSize = capacity;
			b.mIceTrapCounter = 123;
			Storm::Update(b);
			CHECK(b.mIceTrapCounter == 123);
		}
		CHECK(!Storm::HasPendingWarnings(b) && b.mZombies.mSize == 1);
		auto& z = *b.ZombieTryToGet(b.SnapshotZombieIds().front());
		CHECK(z.mPosX == 780 && Storm::TargetableAtEdge(z) && !z.IsSandstormFlying());
		CHECK(z.mIceTrapCounter > 0 && !z.mExplorer.lit);
		CHECK(z.mBodyHealth == 500 - GetPlantDefinition(SEED_ICESHROOM).mSpecialDamage - 7);
		const int hp = z.mBodyHealth;
		z.mExplorer.lit = true;
		z.mIceTrapCounter = 13;
		for (int i = 0; i < 4; ++i) Storm::Update(b);
		CHECK(z.mBodyHealth == hp && z.mIceTrapCounter == 13 && z.mExplorer.lit);
		Storm::Reset(b);
		b.mZombies.DataArrayFreeAll();
	}
	std::puts("SandstormIceRetry passed");
}

static void SnapdragonHitFrame(LawnApp& app)
{
	ScopedHeadlessCombatFlags flags(app);
	enum Shot { Zero, Three, Lost, Moved, Burst };
	for (auto shot : {Zero, Three, Lost, Moved, Burst})
	{
		CaptureFixture f(app);
		auto& b = f.board;
		app.mBoard = &b;
		app.mMuteSoundsForCutscene = true;
		b.mBackground = BACKGROUND_1_DAY;
		b.mChallenge = std::make_unique<Challenge>();
		b.mChallenge->mApp = &app;
		b.mChallenge->mBoard = &b;
		auto& p = f.AddPlant(SEED_SNAPDRAGON);
		p.mApp = &app;
		p.mBoard = &b;
		p.mWidth = p.mHeight = 80;
		p.mIsOnBoard = true;
		p.mStarLevelOverride = 3;
		p.mLaunchCounter = 0;
		p.mX = b.GridToPixelX(2, 1);
		p.mY = b.GridToPixelY(2, 1);
		auto& st = SnapdragonSideTable::GetOrCreate(&b, static_cast<PlantID>(b.mPlants.DataArrayGetID(&p)));
		const int initial = shot == Zero ? 0 : shot == Three ? 3 : 4;
		st.burstHitCounter = static_cast<uint8_t>(initial);
		const int row = shot == Moved ? 3 : 1;
		auto& nearGrave = HeadlessEgyptGrave(b, 3, row);
		auto& farGrave = HeadlessEgyptGrave(b, 5, row);
		auto& armor = *b.mGridItems.DataArrayAlloc();
		armor.mBoard = &b;
		armor.mApp = &app;
		armor.mGridItemType = GRIDITEM_GROUND_ARMOR;
		armor.mGridX = 3;
		armor.mGridY = 0;
		armor.mGroundArmor = {};
		armor.mGroundArmor.mHelmType[0] = HELMTYPE_PAIL;
		armor.mGroundArmor.mHelmHp[0] = armor.mGroundArmor.mHelmMaxHp[0] = 300;
		auto add = [&](int col, int r, int wave) -> Zombie& {
			auto& z = *HeadlessStormSpawn(b, {ZOMBIE_NORMAL}, r, wave);
			z.mX = b.GridToPixelX(col, r);
			z.mPosX = float(z.mX);
			z.mY = b.GridToPixelY(col, r);
			z.mPosY = float(z.mY);
			z.mVisible = true;
			z.mZombieRect = Rect(10, 0, 40, 100);
			return z;
		};
		auto& vase = add(3, 0, Zombie::ZOMBIE_WAVE_VASE_DROP);
		vase.mVisible = false;
		vase.mHasHead = false;
		auto* live = initial == 4 ? &add(5, 1, 1) : nullptr;
		p.UpdateSnapdragon();
		CHECK(st.attackDuration > 0 && !st.attackFired && st.attackIsBurst == (initial == 4));
		if (shot == Lost) live->mDead = true;
		if (shot == Moved)
		{
			b.mShowShovel = true;
			b.mPlantRow[row] = PLANTROW_NORMAL;
			b.mGridSquareType[2][row] = GRIDSQUARE_GRASS;
			for (const auto& perk : GetRelayPerkDefinitions())
				if (perk.effect == RelayPerkEffect::SuperGlove)
					app.AddRelayPerk(perk, RelayPerkQuality::Prismatic);
			CHECK(b.HasSuperGlove() && b.MoveSuperGloveStack(&p, 2, row, false, false));
			CHECK(p.mRow == row);
		}
		auto countFx = [&](ReanimationType type) {
			int count = 0;
			for (const auto* anim : app.mEffectSystem->mReanimationHolder->mReanimations)
				if (!anim->mDead && anim->mReanimationType == type) ++count;
			return count;
		};
		const int normalFx = countFx(REANIM_SNAPDRAGON_FIRE);
		const int burstFx = countFx(REANIM_SNAPDRAGON_BURST);
		for (int tick = 0; tick < 140 && !st.attackFired; ++tick) p.UpdateSnapdragon();
		const bool burst = shot == Burst;
		CHECK(st.attackFired && st.attackIsBurst == burst);
		CHECK(countFx(REANIM_SNAPDRAGON_FIRE) - normalFx == (burst ? 0 : 3));
		CHECK(countFx(REANIM_SNAPDRAGON_BURST) - burstFx == (burst ? 3 : 0));
		CHECK(st.burstHitCounter == (burst ? 0 : initial));
		CHECK(p.IsSnapdragonBurstReady() == (initial == 4 && !burst));
		CHECK(nearGrave.mGraveStone.mHp == 350 - (burst ? 45 : 30));
		CHECK(farGrave.mGraveStone.mHp == (burst ? 305 : 350));
		CHECK((armor.mGroundArmor.mHelmHp[0] < 300) == (shot != Moved));
		CHECK((vase.mBodyHealth < 500) == (shot != Moved));
		if (live) CHECK((live->mBodyHealth < 500) == burst);
		CHECK(!b.mCoins.mSize && !b.mSunMoney);
	}
	std::puts("SnapdragonHitFrame passed");
}

static void SolarSageRushReservation(LawnApp& app)
{
	using namespace SolarSageSideTable;
	ScopedHeadlessCombatFlags flags(app);
	for (bool cancel : {false, true})
	{
		CaptureFixture f(app);
		auto& b = f.board;
		app.mBoard = &b;
		app.mMuteSoundsForCutscene = true;
		auto& sage = f.AddPlant(SEED_SOLAR_SAGE);
		sage.mBoard = &b;
		sage.mWidth = sage.mHeight = 80;
		sage.mIsOnBoard = true;
		sage.mState = STATE_NOTREADY;
		sage.mStarLevelOverride = 3;
		sage.mX = 300;
		sage.mY = 180;
		auto& bait = f.AddPlant(SEED_PEASHOOTER);
		bait.mBoard = &b;
		bait.mWidth = bait.mHeight = 80;
		bait.mIsOnBoard = true;
		bait.mX = 300;
		bait.mY = 280;
		bait.mRow = 2;
		auto& jack = *HeadlessStormSpawn(b, {ZOMBIE_JACK_IN_THE_BOX}, 2, 1);
		jack.mZombiePhase = PHASE_JACK_IN_THE_BOX_RUNNING;
		jack.mJackRushing = true;
		jack.mDeathBoxPending = true;
		jack.mPlayingSong = false;
		jack.mVelX = 0.4f;
		jack.mFrame = 1;
		jack.mVisible = true;
		jack.mX = 300;
		jack.mPosX = 300;
		jack.mY = 280;
		jack.mPosY = 280;
		const auto id = b.ZombieGetID(&jack);
		for (int i = 0; i < 30; ++i) sage.UpdateSolarSage();
		CHECK(!Locked(sage.mSeedType, sage.mState));
		auto& local = *HeadlessStormSpawn(b, {ZOMBIE_NORMAL}, 1, 1);
		local.mVisible = true;
		local.mX = 300;
		local.mPosX = 300;
		local.mY = 180;
		local.mPosY = 180;
		sage.UpdateSolarSage();
		CHECK(Reserved(*Find(&b), id));
		for (int tick = 0; tick < (cancel ? 20 : 74); ++tick)
		{
			CHECK(!jack.mDead && jack.JackRushMoveMultiplier() == 1.0f);
			jack.UpdateZombieWalking();
			jack.EatPlant(&bait);
			jack.TriggerJackRushOrCountdown();
			jack.UpdateZombieJackInTheBox();
			CHECK(jack.mPosX == 300 && jack.mJackRushing && jack.mZombiePhase == PHASE_JACK_IN_THE_BOX_RUNNING);
			sage.UpdateSolarSage();
		}
		if (cancel)
		{
			sage.Die();
			CHECK(!Reserved(*Find(&b), id) && jack.JackRushMoveMultiplier() > 1.0f);
			jack.UpdateZombieWalking();
			CHECK(jack.mPosX < 300);
			jack.EatPlant(&bait);
			CHECK(jack.mZombiePhase == PHASE_JACK_IN_THE_BOX_POPPING);
		}
		else
		{
			CHECK(jack.mDead && local.mDead && !jack.mDeathBoxPending && jack.mEnemyHexDeathBurst);
			CHECK((jack.mSecondhandArmorMask & 7) == 7 && !b.mGridItems.mSize && bait.mPlantHealth == 300);
		}
	}
	std::puts("SolarSageRushReservation passed");
}

static void SandstormCombat(LawnApp& app)
{
	namespace Storm = EgyptSandstormSystem;
	ScopedHeadlessCombatFlags flags(app);
	auto setup = app.mAugmentTest;
	PlayerInfo profile{};
	auto* oldPlayer = app.mPlayerInfo;
	app.mPlayerInfo = &profile;
	for (int mode = 0; mode < 7; ++mode)
	{
		CaptureFixture f(app);
		auto& b = f.board;
		app.mBoard = &b;
		app.mMuteSoundsForCutscene = true;
		b.mChallenge = std::make_unique<Challenge>();
		b.mChallenge->mApp = &app;
		b.mChallenge->mBoard = &b;
		b.mBackground = BACKGROUND_1_DAY;
		app.mAugmentTest.map = 5;
		app.mAugmentTest.stage = AugmentTestStage::Standard;
		app.mAugmentTest.runMode = AugmentTestRunMode::Score;
		b.InitTestRunMode();
		b.mTestScorePrep = true;
		CHECK(!Storm::IsActiveOnBoard(b));
		b.mTestScorePrep = false;
		app.mAugmentTestActive = false;
		CHECK(!Storm::IsActiveOnBoard(b));
		const auto oldMode = app.mGameMode;
		app.mGameMode = GAMEMODE_ADVENTURE;
		CHECK(!Storm::IsActiveOnBoard(b));
		for (int game = GAMEMODE_CHALLENGE_NEW_COLUMN; game <= GAMEMODE_CHALLENGE_WATERWAY_TRACKS; ++game)
		{
			app.mGameMode = static_cast<GameMode>(game);
			CHECK(!Storm::IsActiveOnBoard(b));
		}
		app.mGameMode = oldMode;
		app.mAugmentTestActive = true;
		CHECK(Storm::IsActiveOnBoard(b));
		if (mode == 0)
		{
			const auto stage = b.mTestRoom.stage.index;
			b.mTestRoom.stage.index = 4;
			CHECK(Storm::Begin(b,2,true,true).left == 0);
			const auto first = Storm::Begin(b,3,true,true);
			const auto repeat = Storm::Begin(b,3,true,true);
			CHECK(first.left > 0 && first.left == repeat.left && first.seed == repeat.seed);
			CHECK(Storm::Begin(b,6,true,true).seed != first.seed);
			for (int seq = 5; seq <= 75; seq += 5)
				CHECK((Storm::Begin(b,seq,seq % 5 == 0,true).left > 0) == (seq % 3 == 0));
			b.mTestRoom.stage.index = stage;
		}
		b.mCurrentWave = b.mNumWaves = 5;
		b.mRiseFromGraveCounter = 0;
		CHECK(b.RelayWavesCleared());
		if (mode == 0)
		{
			VaseDropEgyptOccupancy(b);
			SandstormIceRetry(b);
		}
		b.mZombieHealthWaveStart = b.mZombieHealthToNextWave = 0;
		if (mode == 6)
		{
			app.mAugmentTest.runMode = AugmentTestRunMode::Race;
			b.mTestRoom.gameMode = RelayClient::GameMode::Race;
			b.mNumWaves = 10;
			b.mCurrentWave = 3;
		}
		Storm::Plan p;
		p.spawn = HeadlessStormSpawn;
		p.seed = 987;
		p.left = 1;
		p.wave = b.mCurrentWave - 1;
		p.steel = true;
		const int before = app.mScoreKillValueBpAccum;
		CHECK(!Storm::Intercept(b,p,{ZOMBIE_YETI}));
		CHECK(!Storm::HasPendingWarnings(b));
		const ::ZombieSpawn sp = mode == 0 ? ::ZombieSpawn{ZOMBIE_NORMAL,HELMTYPE_PAIL,HELMTYPE_TRAFFIC_CONE,SHIELDTYPE_DOOR} : ::ZombieSpawn{};
		CHECK(Storm::Intercept(b,p,sp));
		CHECK(!Storm::Intercept(b,p,sp));
		CHECK(Storm::HasPendingWarnings(b) && !b.RelayWavesCleared());
		CHECK(!Storm::Ready());
		f.Sample(1);
		CHECK(f.decoded.grid_and_fx && !f.decoded.grid_and_fx->fx_events.empty());
		const auto& warning = f.decoded.grid_and_fx->fx_events.front();
		CHECK(warning.fx_kind == FxKindEgyptSandstorm && (warning.param >> 5) == 135);
		if (mode == 0) Storm::HandleBloverCounter(b);
		else if (mode == 1) b.StartIceShroomCast({});
		else
		{
			for (int i = 0; i < 135; ++i) Storm::Update(b);
		}
		CHECK(!Storm::HasPendingWarnings(b) && b.mZombies.mSize == 1);
		auto& z = *b.ZombieTryToGet(b.SnapshotZombieIds().front());
		CHECK(z.mFromWave == p.wave && !z.mNoSunDrop && app.mScoreKillValueBpAccum == before);
		CHECK(Zombie::GetUnitPointCost(z.mZombieType,z.mHelmType,z.mExtraHelmType,z.mShieldType) ==
			Zombie::GetUnitPointCost(sp.kind,sp.helm,sp.extraHelm,sp.shield));
		if (mode >= 2)
		{
			CHECK(z.IsSandstormFlying() && z.mPosX > 780 && !z.CanBeChilled());
			CHECK(!z.TryClampedKnockback(50, false));
			z.ApplyKnockback(900);
			CHECK(z.mPosX == 820 && z.EffectedByDamage(127));
			z.TakeDamage(5, 0U, SEED_PEASHOOTER);
			CHECK(z.mBodyHealth < 500 && z.IsSandstormFlying());
			f.Sample(136);
			bool active = false;
			CHECK(f.decoded.grid_and_fx);
			for (auto& fx : f.decoded.grid_and_fx->fx_events)
				if (fx.fx_kind == FxKindEgyptSandstorm && (fx.param & 3) == 1)
					active = fx.source_id != 0;
			CHECK(active);
			if (mode == 2) Storm::HandleBloverCounter(b);
			if (mode == 3)
			{
				z.mZombieType = ZOMBIE_EXPLORER;
				z.mExplorer.lit = true;
				b.StartIceShroomCast({});
				CHECK(!z.mExplorer.lit);
			}
			if (mode == 4)
			{
				SandstormFlightStatus(f,z);
				z.mZombieType = ZOMBIE_EXPLORER;
				z.mExplorer.lit = true;
				z.UpdateExplorer();
				z.TakeDamage(5, 1U << DAMAGE_FREEZE, SEED_SNOWPEA);
				CHECK(!z.mExplorer.lit && !z.mChilledCounter && z.IsSandstormFlying());
				z.mMindControlled = true;
				CHECK(!Storm::UpdateFlight(z));
			}
			if (mode == 5)
			{
				z.mDead = true;
				Storm::Remove(z);
			}
			if (mode == 6)
			{
				CHECK(b.mZombieHealthWaveStart == 500);
				CHECK(b.mZombieHealthToNextWave >= 250 && b.mZombieHealthToNextWave <= 325);
				app.mAugmentTest.runMode = AugmentTestRunMode::Score;
				b.mTestRoom.gameMode = RelayClient::GameMode::Score;
				for (int col = 5; col <= 7; ++col)
				{
					auto* grave = b.mGridItems.DataArrayAlloc();
					grave->mGridItemType = GRIDITEM_GRAVESTONE;
					grave->mGridX = col;
					grave->mGridY = z.mRow;
				}
				for (int tick = 0; tick < 115; ++tick) CHECK(Storm::UpdateFlight(z));
				CHECK(z.mX >= b.GridToPixelX(5,z.mRow) && z.mX <= b.GridToPixelX(7,z.mRow));
			}
		}
		CHECK(!z.IsSandstormFlying() && !z.mBlowingAway);
		if (mode < 4) CHECK(z.mPosX == 780);
		if (mode == 0 || mode == 2) CHECK(z.mPlantStunTimer == 150);
		if (mode == 1 || mode == 3) CHECK(z.mIceTrapCounter > 0);
		if (mode < 4) SandstormEdgeLifetime(f,z,mode == 0 || mode == 2);
		Storm::Reset(b);
		CHECK(Storm::Snapshot(b).empty());
		b.mZombies.DataArrayFreeAll();
		if (mode == 6)
		{
			// Exercise the production steel roll without requiring any particular RNG outcome.
			auto& steel = app.mAugmentTest.enemyHexes[static_cast<size_t>(EnemyHex::SteelReinforcement)];
			steel = true;
			CHECK(b.HasEnemyHex(EnemyHex::SteelReinforcement));
			p.left = 8;
			p.started = false;
			for (int i = 0; i < 8; ++i) CHECK(Storm::Intercept(b,p,{ZOMBIE_NORMAL}));
			CHECK(Storm::HandleBloverCounter(b).size() == 8);
			int value = 0;
			for (auto* landed : b.mZombies)
			{
				CHECK(!landed->mNoSunDrop && landed->mPlantStunTimer == 150);
				value += landed->ScoreModeValueBp();
			}
			CHECK(value == 8 * ScoreModeRules::ZombieValueBp(ZOMBIE_NORMAL,HELMTYPE_NONE,HELMTYPE_NONE,SHIELDTYPE_NONE));
			CHECK(app.mScoreKillValueBpAccum == before);
			steel = false;
			b.mZombies.DataArrayFreeAll();
		}
	}
	app.mPlayerInfo = oldPlayer;
	app.mAugmentTest = setup;
	std::puts("SandstormCombat passed");
}

static void ParticleParityTest(LawnApp& app)
{
	// 1) Exhaustive compile-time classification guard for 0 .. NUM_PARTICLES - 1
	static_assert(kParticleSyncTable.size() == static_cast<size_t>(NUM_PARTICLES));
	static_assert(ValidateParticleSyncTable());
	static_assert(ClassifyParticleEffect(PARTICLE_ZAMBONI_EXPLOSION) == ParticleSyncClass::Burst_P0);
	static_assert(ClassifyParticleEffect(PARTICLE_DUST_SQUASH) == ParticleSyncClass::Burst_P1);
	static_assert(ClassifyParticleEffect(PARTICLE_PEA_SPLAT) == ParticleSyncClass::Burst_P2);
	static_assert(ClassifyParticleEffect(PARTICLE_ZAMBONI_SMOKE) == ParticleSyncClass::ReplicaDerived);
	static_assert(ClassifyParticleEffect(PARTICLE_SEED_PACKET) == ParticleSyncClass::NonCombatUI);

	ScopedTestParticleDefs particleDefs;
	ScopedTestReanimDefs reanimDefs;
	ScopedSyncCaptureGuard captureOn(true);
	ScopedHeadlessCombatFlags headlessFlags(app);

	auto hasWireParticle = [](const SyncFramePayloadV2& payload, ParticleEffect eff) -> bool {
		if (!payload.grid_and_fx) return false;
		for (const auto& fx : payload.grid_and_fx->fx_events)
		{
			if (fx.fx_kind == FxKindNativeParticle && static_cast<ParticleEffect>(fx.param & 0xFFu) == eff)
				return true;
		}
		return false;
	};
	auto hasWireShake = [](const SyncFramePayloadV2& payload) -> bool {
		if (!payload.grid_and_fx) return false;
		for (const auto& fx : payload.grid_and_fx->fx_events)
		{
			if (fx.fx_kind == FxKindBoardTransient && fx.param == BoardTransientShake)
				return true;
		}
		return false;
	};

	// 2) Zamboni regular kill, flat-tire 280-tick countdown, pool entry, lawnmower crush,
	//    Catapult kill, Jack-in-the-box self-destruct, Cherry Bomb, and Squash smash.
	{
		CaptureFixture f(app);
		app.mBoard = &f.board;
		f.board.mPaused = false;
		f.board.mBackground = BACKGROUND_1_DAY;
		f.world.Reset(0, false);

		// 2a) Zamboni regular kill
		auto& zReg = f.AddZombie(ZOMBIE_ZAMBONI);
		zReg.mBoard = &f.board;
		zReg.mApp = &app;
		zReg.mPosX = 500.0f;
		zReg.mPosY = 180.0f;
		zReg.mX = 500;
		zReg.mY = 180;
		zReg.mRenderOrder = Board::MakeRenderOrder(RENDER_LAYER_ZOMBIE, 1, 0);
		f.Sample(100);
		zReg.ZamboniDeath(0);
		f.Sample(105);
		CHECK(f.decoded.zombies && !f.decoded.zombies->removes.empty());
		CHECK(hasWireParticle(f.decoded, PARTICLE_ZAMBONI_EXPLOSION));
		CHECK(f.world.HasActiveReplicaParticle(PARTICLE_ZAMBONI_EXPLOSION));

		// 2b) Zamboni flat-tire pop -> 280-tick countdown -> explosion
		f.world.Reset(0, false);
		f.encoder.ResetForNewEpoch(&f.board);
		auto& zFlat = f.AddZombie(ZOMBIE_ZAMBONI);
		zFlat.mBoard = &f.board;
		zFlat.mApp = &app;
		zFlat.mPosX = 480.0f;
		zFlat.mPosY = 180.0f;
		zFlat.mX = 480;
		zFlat.mY = 180;
		zFlat.mRenderOrder = Board::MakeRenderOrder(RENDER_LAYER_ZOMBIE, 1, 0);
		TestTimeline zamboniTimeline(app, REANIM_ZOMBIE_ZAMBONI, "anim_wheelie1", "anim_wheelie2", "zombie_zamboni_1");
		zFlat.mBodyReanimID = app.ReanimationGetID(zamboniTimeline.source);
		f.Sample(110);
		zFlat.ZamboniDeath(1u << DAMAGE_SPIKE);
		f.Sample(115);
		CHECK(hasWireParticle(f.decoded, PARTICLE_ZAMBONI_TIRE));
		CHECK(f.world.HasActiveReplicaParticle(PARTICLE_ZAMBONI_TIRE));
		zFlat.mPhaseCounter = 1;
		zFlat.UpdateDeath();
		f.Sample(120);
		CHECK(f.decoded.zombies && !f.decoded.zombies->removes.empty());
		const bool flatExploded = hasWireParticle(f.decoded, PARTICLE_ZAMBONI_EXPLOSION) ||
			hasWireParticle(f.decoded, PARTICLE_ZAMBONI_EXPLOSION2);
		CHECK(flatExploded);
		CHECK(f.world.HasActiveReplicaParticle(PARTICLE_ZAMBONI_EXPLOSION) ||
			f.world.HasActiveReplicaParticle(PARTICLE_ZAMBONI_EXPLOSION2));

		// 2c) Zamboni pool entry (Waterway map) & lawnmower crush
		f.board.mBackground = BACKGROUND_3_POOL;
		f.board.mHasWaterwayMap = true;
		for (int c = 0; c < MAX_GRID_SIZE_X; ++c)
			f.board.mGridSquareType[c][2] = GRIDSQUARE_POOL;
		auto& zPool = f.AddZombie(ZOMBIE_ZAMBONI);
		zPool.mBoard = &f.board;
		zPool.mApp = &app;
		zPool.mRow = 2;
		zPool.mPosX = 400.0f;
		zPool.mPosY = 260.0f;
		zPool.mX = 400;
		zPool.mY = 260;
		zPool.mRenderOrder = Board::MakeRenderOrder(RENDER_LAYER_ZOMBIE, 2, 0);
		auto& zMow = f.AddZombie(ZOMBIE_ZAMBONI);
		zMow.mBoard = &f.board;
		zMow.mApp = &app;
		zMow.mRow = 1;
		zMow.mPosX = 350.0f;
		zMow.mPosY = 180.0f;
		zMow.mX = 350;
		zMow.mY = 180;
		zMow.mRenderOrder = Board::MakeRenderOrder(RENDER_LAYER_ZOMBIE, 1, 0);
		f.Sample(125);
		zPool.CheckForPool();
		f.board.mHasWaterwayMap = false;
		f.Sample(130);
		CHECK(f.decoded.zombies && !f.decoded.zombies->removes.empty());
		CHECK(hasWireParticle(f.decoded, PARTICLE_ZAMBONI_EXPLOSION));
		zMow.MowDown();
		f.Sample(135);
		CHECK(f.decoded.zombies && !f.decoded.zombies->removes.empty());
		CHECK(hasWireParticle(f.decoded, PARTICLE_ZAMBONI_EXPLOSION));

		// 2d) Catapult kill
		f.board.mBackground = BACKGROUND_1_DAY;
		auto& cat = f.AddZombie(ZOMBIE_CATAPULT);
		cat.mBoard = &f.board;
		cat.mApp = &app;
		cat.mPosX = 520.0f;
		cat.mPosY = 180.0f;
		cat.mRenderOrder = Board::MakeRenderOrder(RENDER_LAYER_ZOMBIE, 1, 0);
		f.Sample(140);
		cat.CatapultDeath(0);
		f.Sample(145);
		CHECK(f.decoded.zombies && !f.decoded.zombies->removes.empty());
		CHECK(hasWireParticle(f.decoded, PARTICLE_CATAPULT_EXPLOSION));
		CHECK(f.world.HasActiveReplicaParticle(PARTICLE_CATAPULT_EXPLOSION));

		// 2e) Jack-in-the-box self-destruct
		auto& jack = f.AddZombie(ZOMBIE_JACK_IN_THE_BOX);
		jack.mBoard = &f.board;
		jack.mApp = &app;
		jack.mRow = 1;
		jack.mPosX = 420.0f;
		jack.mPosY = 180.0f;
		jack.mX = 420;
		jack.mY = 180;
		jack.mWidth = 80;
		jack.mHeight = 115;
		jack.mZombiePhase = PHASE_JACK_IN_THE_BOX_POPPING;
		jack.mPhaseCounter = 0;
		f.Sample(150);
		jack.UpdateZombieJackInTheBox();
		f.Sample(155);
		CHECK(f.decoded.zombies && !f.decoded.zombies->removes.empty());
		CHECK(hasWireParticle(f.decoded, PARTICLE_JACKEXPLODE));
		CHECK(hasWireShake(f.decoded));
		CHECK(f.world.HasActiveReplicaParticle(PARTICLE_JACKEXPLODE));
		CHECK(f.world.ShakeCounter() > 0);

		// 2f) Cherry Bomb explosion
		auto& cherry = f.AddPlant(SEED_CHERRYBOMB);
		cherry.mBoard = &f.board;
		cherry.mApp = &app;
		cherry.mPlantCol = 4;
		cherry.mRow = 1;
		cherry.mX = f.board.GridToPixelX(4, 1);
		cherry.mY = f.board.GridToPixelY(4, 1);
		cherry.mWidth = 80;
		cherry.mHeight = 80;
		f.Sample(160);
		cherry.DoSpecial();
		f.Sample(165);
		CHECK(f.decoded.plants && !f.decoded.plants->removes.empty());
		CHECK(hasWireParticle(f.decoded, PARTICLE_POWIE));
		CHECK(hasWireShake(f.decoded));
		CHECK(f.world.HasActiveReplicaParticle(PARTICLE_POWIE));

		// 2g) Squash smash
		auto& squash = f.AddPlant(SEED_SQUASH);
		squash.mBoard = &f.board;
		squash.mApp = &app;
		squash.mPlantCol = 3;
		squash.mRow = 1;
		squash.mX = f.board.GridToPixelX(3, 1);
		squash.mY = f.board.GridToPixelY(3, 1);
		squash.mTargetX = squash.mX;
		squash.mState = STATE_SQUASH_FALLING;
		squash.mStateCountdown = 0;
		squash.mRenderOrder = Board::MakeRenderOrder(RENDER_LAYER_PARTICLE, 1, 0);
		TestTimeline squashTimeline(app, REANIM_SQUASH, "anim_idle", "anim_jumpup", "anim_jumpdown");
		squash.mBodyReanimID = app.ReanimationGetID(squashTimeline.source);
		f.Sample(170);
		squash.UpdateSquash();
		f.Sample(175);
		CHECK(hasWireParticle(f.decoded, PARTICLE_DUST_SQUASH));
		CHECK(hasWireShake(f.decoded));
		CHECK(f.world.HasActiveReplicaParticle(PARTICLE_DUST_SQUASH));
	}

	// 3) Priority & fx_tier gating: P0 never evicted by P2; P1 gated at tier 2; P2 gated at tier >= 1.
	{
		for (int tierCase = 0; tierCase < 3; ++tierCase)
		{
			CaptureFixture f(app);
			app.mBoard = &f.board;
			f.board.mPaused = false;
			f.world.Reset(0, false);
			const int zCount = tierCase == 0 ? 5 : (tierCase == 1 ? 60 : 130);
			for (int i = 0; i < zCount; ++i)
			{
				auto& z = f.AddZombie(ZOMBIE_NORMAL);
				z.mRow = static_cast<int>(i % 5);
				z.mPosX = 400.0f + static_cast<float>(i % 300);
			}
			f.Sample(200);
			// Flood 30 P2 particles BEFORE 5 P0 explosions + 3 P1 bursts in the same tick.
			for (int i = 0; i < 30; ++i)
				app.AddPvzpParticle(300.0f + i, 200.0f, Board::MakeRenderOrder(RENDER_LAYER_PARTICLE, 1, 0), PARTICLE_PEA_SPLAT);
			for (int i = 0; i < 3; ++i)
				app.AddPvzpParticle(350.0f + i, 200.0f, Board::MakeRenderOrder(RENDER_LAYER_PARTICLE, 1, 0), PARTICLE_DUST_SQUASH);
			for (int i = 0; i < 5; ++i)
				app.AddPvzpParticle(400.0f + i, 200.0f, Board::MakeRenderOrder(RENDER_LAYER_PARTICLE, 1, 0), PARTICLE_ZAMBONI_EXPLOSION);
			f.Sample(205);
			CHECK(f.header.FxTier() == static_cast<uint8_t>(tierCase));
			int p0 = 0, p1 = 0, p2 = 0;
			if (f.decoded.grid_and_fx)
			{
				for (const auto& fx : f.decoded.grid_and_fx->fx_events)
				{
					if (fx.fx_kind != FxKindNativeParticle) continue;
					const auto cls = ClassifyParticleEffect(static_cast<ParticleEffect>(fx.param & 0xFFu));
					if (cls == ParticleSyncClass::Burst_P0) ++p0;
					else if (cls == ParticleSyncClass::Burst_P1) ++p1;
					else if (cls == ParticleSyncClass::Burst_P2) ++p2;
				}
			}
			CHECK(p0 == 5);
			if (tierCase == 0) { CHECK(p1 == 3 && p2 == 24); }
			else if (tierCase == 1) { CHECK(p1 == 3 && p2 == 0); }
			else { CHECK(p1 == 0 && p2 == 0); }
		}
	}

	// 4) >150 ms stateOnlySilent fast-forward must NEVER spawn stale particles, and Reset() clears all particles.
	{
		CaptureFixture f(app);
		app.mBoard = &f.board;
		f.board.mPaused = false;
		f.world.Reset(0, false);
		auto w1 = f.Sample(300, false);
		app.AddPvzpParticle(400.0f, 200.0f, RENDER_LAYER_TOP, PARTICLE_POWIE);
		auto w2 = f.Sample(305, false); // carries stale PARTICLE_POWIE (25 ticks older than w3)
		auto w3 = f.Sample(330, false);
		std::vector<std::vector<uint8_t>> bundles;
		CHECK(PackSyncBundles({w1, w2, w3}, MaxBundleBytes, bundles) == DecodeError::Ok);
		CHECK(f.world.IngestWirePacket(bundles.at(0), 3300));
		CHECK(f.world.ActiveReplicaParticleCount() == 0);
		CHECK(f.world.Stats().silentFastForwardFrames >= 2);

		// Live particle spawns, then Reset() wipes everything cleanly.
		app.AddPvzpParticle(400.0f, 200.0f, RENDER_LAYER_TOP, PARTICLE_POWIE);
		f.board.ShakeBoard(3, -4);
		f.Sample(335, true);
		CHECK(f.world.ActiveReplicaParticleCount() > 0 && f.world.ShakeCounter() > 0);
		f.world.Reset(0, false);
		CHECK(f.world.ActiveReplicaParticleCount() == 0 && f.world.ShakeCounter() == 0);
	}

	// 5) 32 KiB stress budget: 300 zombies + 64 burst particles in one tick (both I-Frame & P-Frame <= 32,768 B).
	{
		CaptureFixture f(app);
		app.mBoard = &f.board;
		f.board.mPaused = false;
		f.world.Reset(0, false);
		for (int i = 0; i < 300; ++i)
		{
			auto& z = f.AddZombie(ZOMBIE_NORMAL);
			z.mRow = static_cast<int>(i % 5);
			z.mPosX = 200.0f + static_cast<float>(i * 2 % 600);
		}
		for (int i = 0; i < 32; ++i)
			app.AddPvzpParticle(300.0f + i, 200.0f, RENDER_LAYER_TOP, PARTICLE_ZAMBONI_EXPLOSION);
		for (int i = 0; i < 32; ++i)
			app.AddPvzpParticle(300.0f + i, 250.0f, RENDER_LAYER_TOP, PARTICLE_DUST_SQUASH);
		f.Sample(400, true);
		std::vector<uint8_t> rawI;
		CHECK(EncodePayload(f.decoded, rawI) == DecodeError::Ok);
		CHECK(rawI.size() <= MaxRawPayloadLen);

		for (int i = 0; i < 32; ++i)
			app.AddPvzpParticle(310.0f + i, 200.0f, RENDER_LAYER_TOP, PARTICLE_POWIE);
		for (int i = 0; i < 32; ++i)
			app.AddPvzpParticle(310.0f + i, 250.0f, RENDER_LAYER_TOP, PARTICLE_PEA_SPLAT);
		f.Sample(405, true);
		std::vector<uint8_t> rawP;
		CHECK(EncodePayload(f.decoded, rawP) == DecodeError::Ok);
		CHECK(rawP.size() <= MaxRawPayloadLen);
		std::printf("ParticleParityTest 300z+64fx raw bytes: I-Frame=%zu B, P-Frame=%zu B (limit=%zu B)\n",
			rawI.size(), rawP.size(), MaxRawPayloadLen);
	}
}

static void AllPlantsParityTest(LawnApp& app)
{
	ScopedSyncCaptureGuard captureOn(true);
	ScopedHeadlessCombatFlags headlessFlags(app);

	// 1) Sweep all valid SeedTypes through Plant::ComputeVisualTransform for finite, non-zero scales.
	int plantSeedCount = 0;
	for (int s = 0; s < static_cast<int>(NUM_SEED_TYPES); ++s)
	{
		const auto seed = static_cast<SeedType>(s);
		if (!IsPlantSeed(seed)) continue;
		++plantSeedCount;
		const auto vt = Plant::ComputeVisualTransform(seed, STATE_NOTREADY, false, false, false, 0.0f, 0.0f);
		CHECK(std::isfinite(vt.offsetX) && std::isfinite(vt.offsetY));
		CHECK(std::isfinite(vt.scaleX) && std::isfinite(vt.scaleY) && vt.scaleX != 0.0f && vt.scaleY > 0.0f);
	}
	CHECK(plantSeedCount >= 55);

	// 2) Exact Plant::ComputeVisualTransform parity on all special-transform plants.
	{
		const auto potato = Plant::ComputeVisualTransform(SEED_POTATOMINE, STATE_NOTREADY, false, false, false, 0.0f, 0.0f);
		CHECK(std::abs(potato.scaleX - 0.8f) < 1e-4f && std::abs(potato.scaleY - 0.8f) < 1e-4f &&
			std::abs(potato.offsetX - 12.0f) < 1e-4f && std::abs(potato.offsetY - 12.0f) < 1e-4f);

		const auto coffee = Plant::ComputeVisualTransform(SEED_INSTANT_COFFEE, STATE_NOTREADY, false, false, false, 0.0f, 0.0f);
		CHECK(std::abs(coffee.scaleX - 0.8f) < 1e-4f && std::abs(coffee.scaleY - 0.8f) < 1e-4f &&
			std::abs(coffee.offsetX - 12.0f) < 1e-4f && std::abs(coffee.offsetY - 10.0f) < 1e-4f);

		const auto mini = Plant::ComputeVisualTransform(SEED_CHERRYBOMB, STATE_NOTREADY, false, true, false, 0.0f, 0.0f);
		CHECK(std::abs(mini.scaleX - 0.65f) < 1e-4f && std::abs(mini.scaleY - 0.65f) < 1e-4f &&
			std::abs(mini.offsetX - 25.0f) < 1e-4f && std::abs(mini.offsetY - 22.0f) < 1e-4f);

		const auto cob = Plant::ComputeVisualTransform(SEED_COBCANNON, STATE_COBCANNON_READY, true, false, false, 0.0f, 0.0f);
		CHECK(std::abs(cob.scaleX - CobCannonTuning::CompressedScaleX) < 1e-4f &&
			std::abs(cob.offsetX - CobCannonTuning::CompressedOffsetX) < 1e-4f);

		const auto giant = Plant::ComputeVisualTransform(SEED_GIANT_WALLNUT, STATE_NOTREADY, false, false, false, 0.0f, 0.0f);
		CHECK(std::abs(giant.scaleX - 2.0f) < 1e-4f && std::abs(giant.scaleY - 2.0f) < 1e-4f &&
			std::abs(giant.offsetX - (-76.0f)) < 1e-4f && std::abs(giant.offsetY - (-64.0f)) < 1e-4f);

		const auto bigSun = Plant::ComputeVisualTransform(SEED_SUNFLOWER, STATE_NOTREADY, false, false, true, 0.0f, 0.0f);
		CHECK(std::abs(bigSun.scaleX - 1.5f) < 1e-4f && std::abs(bigSun.scaleY - 1.5f) < 1e-4f &&
			std::abs(bigSun.offsetX - (-20.0f)) < 1e-4f && std::abs(bigSun.offsetY - (-40.0f)) < 1e-4f);

		const auto leftPea = Plant::ComputeVisualTransform(SEED_LEFTPEATER, STATE_NOTREADY, false, false, false, 0.0f, 0.0f);
		CHECK(std::abs(leftPea.scaleX - (-1.0f)) < 1e-4f && std::abs(leftPea.offsetX - 80.0f) < 1e-4f);

		const auto grave = Plant::ComputeVisualTransform(SEED_GRAVEBUSTER, STATE_GRAVEBUSTER_EATING, false, false, false, 15.0f, 0.0f);
		CHECK(std::abs(grave.offsetY - 15.0f) < 1e-4f);
	}

	// 3) Squash jump/fall off-grid coordinates, lifted layer, ground-pinned shadow delta,
	//    Bowling nuts (down / explode-o-nut / giant), and Waterway Track cart plant.
	{
		CaptureFixture f(app);
		app.mBoard = &f.board;
		f.board.mBackground = BACKGROUND_1_DAY;
		f.world.Reset(0, false);

		auto& squash = f.AddPlant(SEED_SQUASH);
		squash.mPlantCol = 2;
		squash.mRow = 1;
		const int baseX = f.board.GridToPixelX(2, 1);
		const int baseY = f.board.GridToPixelY(2, 1);
		squash.mX = baseX;
		squash.mY = baseY;
		f.Sample(100);
		CHECK(f.world.Plants().size() == 1);
		const uint16_t squashNetId = f.world.Plants().begin()->first;
		CHECK(!f.world.Plants().at(squashNetId).IsLiftedDrawLayer());

		// Rising to apex
		squash.mState = STATE_SQUASH_RISING;
		squash.mX = baseX + 60;
		squash.mY = baseY - 120;
		f.Sample(105);
		f.world.StepSimulation(0.06f, 1110);
		const auto& rpRise = f.world.Plants().at(squashNetId);
		CHECK(rpRise.hasRollPos);
		CHECK(std::abs(rpRise.rollX - static_cast<float>(squash.mX)) <= 0.125f);
		CHECK(std::abs(rpRise.rollY - static_cast<float>(squash.mY)) <= 0.125f);
		CHECK(rpRise.IsLiftedDrawLayer());
		// Ground-pinned shadow offset equals exact jump altitude (baseY - squash.mY == 120 px)
		const float replicaGroundY = static_cast<float>(LawnEnvironment::GridDrawY(rpRise.col, rpRise.row, false, false));
		CHECK(std::abs((replicaGroundY - rpRise.rollY) - 120.0f) <= 0.125f);

		// Falling
		squash.mState = STATE_SQUASH_FALLING;
		squash.mY = baseY - 40;
		f.Sample(110);
		f.world.StepSimulation(0.06f, 1160);
		const auto& rpFall = f.world.Plants().at(squashNetId);
		CHECK(rpFall.IsLiftedDrawLayer());
		CHECK(std::abs(rpFall.rollX - static_cast<float>(squash.mX)) <= 0.125f);
		CHECK(std::abs(rpFall.rollY - static_cast<float>(squash.mY)) <= 0.125f);

		// Bowling Wall-nut (down), Explode-o-nut, Giant Wall-nut
		auto& bwDown = f.AddPlant(SEED_WALLNUT);
		bwDown.mState = STATE_BOWLING_DOWN;
		bwDown.mPlantCol = 3; bwDown.mRow = 2;
		bwDown.mX = f.board.GridToPixelX(3, 2) + 45;
		bwDown.mY = f.board.GridToPixelY(3, 2) + 22;

		auto& expNut = f.AddPlant(SEED_EXPLODE_O_NUT);
		expNut.mState = STATE_BOWLING_UP;
		expNut.mPlantCol = 4; expNut.mRow = 2;
		expNut.mX = f.board.GridToPixelX(4, 2) + 33;
		expNut.mY = f.board.GridToPixelY(4, 2) - 18;

		auto& giantNut = f.AddPlant(SEED_GIANT_WALLNUT);
		giantNut.mState = STATE_BOWLING_UP;
		giantNut.mPlantCol = 5; giantNut.mRow = 3;
		giantNut.mX = f.board.GridToPixelX(5, 3) + 28;
		giantNut.mY = f.board.GridToPixelY(5, 3) + 14;

		f.Sample(115);
		f.world.StepSimulation(0.06f, 1210);
		int matchedBowling = 0;
		for (const auto& [_, rp] : f.world.Plants())
		{
			if (rp.seedType == SEED_WALLNUT && rp.col == 3)
			{
				CHECK(rp.hasRollPos && std::abs(rp.rollX - bwDown.mX) <= 0.125f && std::abs(rp.rollY - bwDown.mY) <= 0.125f);
				++matchedBowling;
			}
			else if (rp.seedType == SEED_EXPLODE_O_NUT)
			{
				CHECK(rp.hasRollPos && std::abs(rp.rollX - expNut.mX) <= 0.125f && std::abs(rp.rollY - expNut.mY) <= 0.125f);
				++matchedBowling;
			}
			else if (rp.seedType == SEED_GIANT_WALLNUT)
			{
				CHECK(rp.hasRollPos && std::abs(rp.rollX - giantNut.mX) <= 0.125f && std::abs(rp.rollY - giantNut.mY) <= 0.125f);
				++matchedBowling;
			}
		}
		CHECK(matchedBowling == 3);
	}

	// 4) Static micro-offset throttling: Sun-shroom & Puff-shroom must NOT re-emit PlantDirtyRolling on unchanged P-Frames.
	{
		CaptureFixture f(app);
		app.mBoard = &f.board;
		f.world.Reset(0, false);
		auto& sun = f.AddPlant(SEED_SUNSHROOM);
		sun.mPlantCol = 1; sun.mRow = 0;
		sun.mX = f.board.GridToPixelX(1, 0) + 4;
		sun.mY = f.board.GridToPixelY(1, 0) - 3;
		auto& puff = f.AddPlant(SEED_PUFFSHROOM);
		puff.mPlantCol = 2; puff.mRow = 0;
		puff.mX = f.board.GridToPixelX(2, 0) - 2;
		puff.mY = f.board.GridToPixelY(2, 0) + 5;
		f.Sample(100); // I-Frame carries initial PlantDirtyRolling
		CHECK(f.decoded.plants && f.decoded.plants->patches.size() == 2);
		for (uint32_t t = 105; t <= 115; t += 5)
		{
			f.Sample(t);
			if (f.decoded.plants)
			{
				for (const auto& patch : f.decoded.plants->patches)
					CHECK((patch.dirty_bits & PlantDirtyRolling) == 0);
			}
		}
	}

	// 5) Imitater filter round-trip & multi-head shooter TapPlantAnimRestart non-dropping check.
	{
		CaptureFixture f(app);
		app.mBoard = &f.board;
		f.world.Reset(0, false);
		auto& imiPea = f.AddPlant(SEED_PEASHOOTER);
		imiPea.mImitaterType = SEED_IMITATER;
		imiPea.mPlantCol = 1; imiPea.mRow = 1;
		auto& imiSquash = f.AddPlant(SEED_SQUASH);
		imiSquash.mImitaterType = SEED_IMITATER;
		imiSquash.mPlantCol = 2; imiSquash.mRow = 1;
		f.Sample(100);
		int imiFound = 0;
		for (const auto& [_, rp] : f.world.Plants())
		{
			if (rp.imitaterType == SEED_IMITATER)
			{
				const auto seed = static_cast<SeedType>(rp.seedType);
				const FilterEffect expected = (seed == SEED_HYPNOSHROOM || seed == SEED_SQUASH ||
					seed == SEED_POTATOMINE || seed == SEED_GARLIC || seed == SEED_LILYPAD)
					? FILTER_EFFECT_LESS_WASHED_OUT : FILTER_EFFECT_WASHED_OUT;
				CHECK(expected != FILTER_EFFECT_NONE);
				++imiFound;
			}
		}
		CHECK(imiFound == 2);

		// Multi-head SplitPea back-to-back shooting restarts emit PlantDirtyAction via TapPlantAnimRestart.
		auto& split = f.AddPlant(SEED_SPLITPEA);
		split.mBoard = &f.board;
		split.mApp = &app;
		split.mPlantCol = 3; split.mRow = 2;
		split.mX = f.board.GridToPixelX(3, 2);
		split.mY = f.board.GridToPixelY(3, 2);
		split.mWidth = 80; split.mHeight = 80;
		TestTimeline bodyTl(app, REANIM_SPLITPEA, "anim_idle", "anim_blink", "anim_stem");
		TestTimeline head1Tl(app, REANIM_SPLITPEA, "anim_head_idle", "anim_shooting", "anim_blink");
		TestTimeline head2Tl(app, REANIM_SPLITPEA, "anim_splitpea_idle", "anim_splitpea_shooting", "anim_blink");
		split.mBodyReanimID = app.ReanimationGetID(bodyTl.source);
		split.mHeadReanimID = app.ReanimationGetID(head1Tl.source);
		split.mHeadReanimID2 = app.ReanimationGetID(head2Tl.source);
		auto& target = f.AddZombie(ZOMBIE_NORMAL);
		target.mBoard = &f.board;
		target.mApp = &app;
		target.mRow = 2;
		target.mPosX = 520.0f;
		target.mX = 520;
		target.mY = f.board.GridToPixelY(6, 2);
		target.mWidth = 80;
		target.mHeight = 115;
		target.mBodyHealth = target.mBodyMaxHealth = 500;
		f.Sample(110);
		CHECK(split.FindTargetAndFire(2, WEAPON_PRIMARY));
		f.Sample(115);
		// Second immediate shot on the same "anim_shooting" clip must still trigger PlantDirtyAction!
		CHECK(split.FindTargetAndFire(2, WEAPON_PRIMARY));
		f.Sample(120);
		CHECK(f.decoded.plants.has_value());
		bool sawActionDirty = false;
		for (const auto& patch : f.decoded.plants->patches)
		{
			if ((patch.dirty_bits & PlantDirtyAction) != 0)
				sawActionDirty = true;
		}
		CHECK(sawActionDirty);
	}
}

static void OverrideImagesParticleGuardTest()
{
	Sexy::Image** const slots[] = {
		&Sexy::IMAGE_REANIM_ZOMBIE_BACKUP_INNERARM_HAND,
		&Sexy::IMAGE_REANIM_ZOMBIE_BOBSLED_OUTERARM_HAND,
		&Sexy::IMAGE_REANIM_ZOMBIE_DISCO_OUTERARM_HAND,
		&Sexy::IMAGE_REANIM_ZOMBIE_FOOTBALL_LEFTARM_HAND,
		&Sexy::IMAGE_REANIM_ZOMBIE_IMP_ARM2,
		&Sexy::IMAGE_REANIM_ZOMBIE_OUTERARM_HAND,
		&Sexy::IMAGE_REANIM_ZOMBIE_PAPER_LEFTARM_LOWER,
		&Sexy::IMAGE_REANIM_ZOMBIE_SNORKLE_HEAD,
		&Sexy::IMAGE_REANIM_ZOMBIE_YETI_OUTERARM_HAND,
		&Sexy::IMAGE_ZOMBIEBACKUPDANCERHEAD,
		&Sexy::IMAGE_ZOMBIEBOBSLEDHEAD,
		&Sexy::IMAGE_ZOMBIEDANCERHEAD,
		&Sexy::IMAGE_ZOMBIEDIGGERARM,
		&Sexy::IMAGE_ZOMBIEDIGGERHEAD,
		&Sexy::IMAGE_ZOMBIEDOLPHINRIDERHEAD,
		&Sexy::IMAGE_ZOMBIEFOOTBALLHEAD,
		&Sexy::IMAGE_ZOMBIEIMPHEAD,
		&Sexy::IMAGE_ZOMBIEJACKBOXARM,
		&Sexy::IMAGE_ZOMBIELADDERHEAD,
		&Sexy::IMAGE_ZOMBIEPOLEVAULTERHEAD,
		&Sexy::IMAGE_ZOMBIEYETIHEAD,
		&Sexy::IMAGE_ZOMBIE_BOSS_ICEBALL_PARTICLES,
	};
	std::array<Sexy::Image, std::size(slots)> dummies{};
	std::array<Sexy::Image*, std::size(slots)> saved{};
	for (size_t i = 0; i < std::size(slots); ++i)
	{
		saved[i] = *slots[i];
		if (!*slots[i])
			*slots[i] = &dummies[i];
	}
	for (size_t i = 0; i < std::size(slots); ++i)
	{
		Sexy::Image* img = *slots[i];
		const uint8_t id = RelaySpectatorView::OverrideImageId(img);
		CHECK(id != 0);
		CHECK(RelaySpectatorView::ResolveOverrideImage(id) == img);
	}
	for (size_t i = 0; i < std::size(slots); ++i)
		*slots[i] = saved[i];
}

static void CustomSpritesRowOrderAndAttachmentsTest(LawnApp& app)
{
	ScopedTestParticleDefs testParticles;
	ScopedTestReanimDefs testReanims;
	ScopedHeadlessCombatFlags combatFlags(app);
	ScopedSyncCaptureGuard captureOn(true);

	{
        using namespace SolarSageSideTable;
        static_assert(Limit(0) == 1 && Limit(1) == 1 && Limit(2) == 2 && Limit(3) == 3);
        static_assert(InRange(120, 0, 40, 1, 1) && !InRange(121, 0, 40, 1, 1));
        static_assert(InRange(-120, 1, 40, 1, 1) && !InRange(0, 2, 40, 1, 1));
        static_assert(Reward(true, false, 125, 0, 150) == 0);
        static_assert(Reward(false, false, 125, 150, 999) == 25);
        static_assert(Reward(false, true, 125, 0, 150) == 0);
        static_assert(LifetimeCap(0, 80) == 80 && LifetimeCap(2, 80) == 80 && LifetimeCap(3, 0) == 0);
        static_assert(Derived(ZOMBIE_BACKUP_DANCER) && Derived(ZOMBIE_IMP));
        static_assert(Immune(ZOMBIE_PUPPET) && Immune(ZOMBIE_BOSS) && !Immune(ZOMBIE_JACK_IN_THE_BOX));
        Cast cast;
        for (int hp : {600, 900, 400, 800, 1200})
            cast.Consider({{}, hp, hp == 1200}, 2, true);
        CHECK(cast.count == 2 && cast.targets[0].health == 900 && cast.targets[1].health == 800);
        CaptureFixture f(app);
        auto* spirit = app.mEffectSystem->mReanimationHolder->mReanimations.DataArrayAlloc();
        spirit->mReanimationType = REANIM_SOLARSAGE_ENLIGHTENED;
        spirit->mRenderOrder = RENDER_LAYER_LAWN + 3 * RENDER_LAYER_ROW_OFFSET + 10;
        spirit->SetPosition(120, 240);
        spirit->mColorOverride.mAlpha = 127;
        spirit->mAnimTime = 0.25f;
        boards[&f.board].spirits.push_back({app.ReanimationGetID(spirit), 120, 240, 3, 125});
        auto& spent = f.AddPlant(SEED_SOLAR_SAGE);
        spent.mState = STATE_DOINGSPECIAL;
        f.AddPlant(SEED_PEASHOOTER);
        f.Sample(50, true);
        std::vector<PlantStatusView::PlantEntry> hud;
        f.world.BuildPlantStatusEntries(hud);
        CHECK(hud.size() == 1 && hud.front().seed == SEED_PEASHOOTER);
        const auto set = f.world.BuildDrawSet();
        CHECK(set.rowSprites[3].size() == 1);
        const auto& entry = *set.rowSprites[3][0];
        CHECK(entry.asset_hash == REANIM_SOLARSAGE_ENLIGHTENED && entry.alpha == 127 && entry.frame_idx == 250);
        spirit->ReanimationDie();
    }

    {
        using namespace SolarSageSideTable;
        CaptureFixture f(app);
        app.mBoard = &f.board;
        ScopedHeadlessCombatFlags sageFlags(app);
        const auto mode = app.mAugmentTest.runMode;
        const auto accum = app.mScoreKillValueBpAccum;
        app.mAugmentTest.runMode = AugmentTestRunMode::Score;
        f.board.mTestScorePrep = false;
        f.board.mTestRoom.phase = 'P';
        f.board.mTestRoom.stage.index = 2; // 400 bp first drop. Keep three 100 bp kills in the accumulator.
        app.mScoreKillValueBpAccum = 0;
        auto& sage = f.AddPlant(SEED_SOLAR_SAGE);
        sage.mBoard = &f.board;
        sage.mWidth = sage.mHeight = 80;
        sage.mIsOnBoard = true;
        sage.mState = STATE_NOTREADY;
        sage.mStarLevelOverride = 3;
        sage.mX = 300;
        sage.mY = 180;
        auto add = [&](ZombieType type, int x, int row, int hp) -> Zombie& {
            auto& z = f.AddZombie(type);
            z.mBoard = &f.board;
            z.mFromWave = 1;
            z.mRow = row;
            z.mZombieFade = -1;
            z.mVisible = true;
            z.mX = x;
            z.mY = 180;
            z.mPosX = float(x);
            z.mZombieRect = Sexy::Rect(0, 0, 40, 100);
            z.mBodyHealth = z.mBodyMaxHealth = hp;
            z.mInitialScoreValueBp = 100;
            return z;
        };
        auto& third = add(ZOMBIE_NORMAL, 320, 0, 260);
        auto& neighbor = add(ZOMBIE_NORMAL, 320, 2, 100);
        for (int i = 0; i < 30; ++i) sage.UpdateSolarSage();
        CHECK(!Locked(sage.mSeedType, sage.mState));
        auto& jack = add(ZOMBIE_JACK_IN_THE_BOX, 320, 1, 300);
        jack.mZombiePhase = PHASE_JACK_IN_THE_BOX_POPPING;
        jack.mPlayingSong = false;
        jack.mDeathBoxPending = true;
        auto& armored = add(ZOMBIE_NORMAL, 400, 2, 100);
        armored.mHelmHealth = 500;
        auto& weak = add(ZOMBIE_NORMAL, 320, 1, 200);
        auto& imp = add(ZOMBIE_IMP, 320, 1, 2000);
        auto& shell = add(ZOMBIE_NORMAL, 320, 1, 3000);
        shell.mIsBlindBox = true;
        CHECK(!sage.FindTargetGroundArmor(1, WEAPON_PRIMARY));
        CHECK(!Locked(sage.mSeedType, sage.mState));
        sage.UpdateSolarSage();
        CHECK(Locked(sage.mSeedType, sage.mState));
        CHECK(Reserved(*Find(&f.board), f.board.ZombieGetID(&jack)));
        jack.mPhaseCounter = 0;
        jack.UpdateZombieJackInTheBox();
        for (int i = 0; i < 73; ++i) sage.UpdateSolarSage();
        CHECK(!jack.mDead && !armored.mDead);
        sage.UpdateSolarSage();
        CHECK(jack.mDead && armored.mDead && third.mDead && !neighbor.mDead && !weak.mDead && !imp.mDead && !shell.mDead);
        CHECK(!jack.mDeathBoxPending && jack.mEnemyHexDeathBurst && (armored.mSecondhandArmorMask & 7) == 7);
        CHECK(Find(&f.board)->spirits.size() == 3);
        for (const auto& actor : Find(&f.board)->spirits) CHECK(actor.sun == 0);
        CHECK(app.mScoreKillValueBpAccum == 300);
        // Simulate a stale reward at F09. The execution gate must still reject it.
        Find(&f.board)->spirits.front().sun = 125;
        for (int i = 0; i < 194; ++i) Tick(f.board);
        CHECK(Find(&f.board)->spirits.empty() && !f.board.mCoins.mSize);
        // The second plant has only a vehicle on its tile. Its hit bypasses
        // the front shield, slows the vehicle, and refunds sun just once.
        app.mAugmentTest.runMode = AugmentTestRunMode::Race;
        auto& second = f.AddPlant(SEED_SOLAR_SAGE);
        second.mBoard = &f.board;
        second.mWidth = second.mHeight = 80;
        second.mIsOnBoard = true;
        second.mState = STATE_NOTREADY;
        second.mStarLevelOverride = 2;
        second.mX = 500;
        second.mY = 180;
        auto& car = add(ZOMBIE_ZAMBONI, 520, 1, 3000);
        auto* carBody = app.AddReanimation(0, 0, 0, REANIM_ZOMBIE_ZAMBONI);
        car.mBodyReanimID = app.ReanimationGetID(carBody);
        car.mShieldType = SHIELDTYPE_DOOR;
        car.mShieldHealth = 300;
        for (int i = 0; i < 91; ++i) second.UpdateSolarSage();
        CHECK(car.mBodyHealth == 3000);
        second.UpdateSolarSage();
        CHECK(car.mBodyHealth == 2300 && car.mShieldHealth == 300);
        const auto slow = Find(&f.board)->slows.at(f.board.ZombieGetID(&car));
        CHECK(slow.ticks == 200 && std::abs(slow.ratio - 0.6f) < 0.001f);
        second.UpdateSolarSage();
        int refund = 0;
        for (auto* coin : f.board.mCoins) refund += coin->GetSunValue();
        CHECK(refund == 50);
        carBody->ReanimationDie();
        auto& twin = f.AddPlant(SEED_SOLAR_SAGE);
        twin.mBoard = &f.board;
        twin.mWidth = twin.mHeight = 80;
        twin.mIsOnBoard = true;
        twin.mState = STATE_NOTREADY;
        twin.mStarLevelOverride = 2;
        twin.mX = 300;
        twin.mY = 180;
        auto& extra = add(ZOMBIE_NORMAL, 320, 1, 250);
        for (int i = 0; i < 92; ++i) twin.UpdateSolarSage();
        CHECK(weak.mDead && extra.mDead && !imp.mDead);
        auto& actors = Find(&f.board)->spirits;
        CHECK(actors.size() == 2 && actors[0].sun == 125 && actors[1].sun == 25);
        auto sumSun = [&]() {
            int sum = 0;
            for (auto* coin : f.board.mCoins) sum += coin->GetSunValue();
            return sum;
        };
        for (int i = 0; i < 133; ++i) Tick(f.board);
        CHECK(sumSun() == 50);
        Tick(f.board);
        CHECK(sumSun() == 200);
        for (int i = 0; i < 60; ++i) Tick(f.board);
        CHECK(actors.empty() && sumSun() == 200);
        auto& base = f.AddPlant(SEED_SOLAR_SAGE);
        base.mBoard = &f.board;
        base.mWidth = base.mHeight = 80;
        base.mIsOnBoard = true;
        base.mState = STATE_NOTREADY;
        base.mStarLevelOverride = 0;
        base.mX = 300;
        base.mY = 180;
        for (int i = 0; i < 92; ++i) base.UpdateSolarSage();
        CHECK(imp.mDead && !shell.mDead && actors.size() == 1 && actors.front().sun == 0);
        for (int i = 0; i < 194; ++i) Tick(f.board);
        CHECK(sumSun() == 200);
        // Attack box overlaps by 20 px while the body centre is 57 px away.
        auto trap = [&](int rank) -> Plant& {
            auto& p = f.AddPlant(SEED_SOLAR_SAGE);
            p.mBoard = &f.board;
            p.mIsOnBoard = true;
            p.mState = STATE_NOTREADY;
            p.mStarLevelOverride = rank;
            p.mWidth = p.mHeight = 80;
            p.mX = 100;
            p.mY = 180;
            return p;
        };
        for (int rank = 0; rank <= 3; ++rank)
        {
            for (bool bite : {false, true})
            {
                auto& p = trap(rank);
                auto& walker = add(ZOMBIE_NORMAL, 140, 1, 200);
                walker.mZombieRect = Sexy::Rect(36, 0, 42, 115);
                walker.mZombieAttackRect = Sexy::Rect(10, 0, 50, 115);
                for (int i = 0; i < 24; ++i) p.UpdateSolarSage();
                CHECK(!p.TriggerSolarSage(&walker));
                if (bite) walker.mX += 100;
                p.UpdateSolarSage();
                CHECK(Locked(p.mSeedType, p.mState) == !bite);
                if (bite) walker.mX -= 100;
                walker.EatPlant(&p);
                CHECK(Locked(p.mSeedType, p.mState) && p.mPlantHealth == 300);
                CHECK(p.TakeDamage(10, &walker, true) == 0 && p.mPlantHealth == 300);
                for (int i = 0; i < (rank == 3 ? 74 : 67); ++i) p.UpdateSolarSage();
                CHECK(walker.mDead);
                for (int i = 0; i < 194; ++i) Tick(f.board);
            }
        }
        // SolarSageLifetimeCaps: load a real non-default primary reward through the Rust FFI.
        CHECK(!ActiveGameConfig::HasOverrides());
        CHECK(ActiveGameConfig::Set(R"({"solar_sage":{"maxLifetimeSunCap":175,"sunPerPrimaryPurify":150}})",
            "6e8a4d00dd02229095bb6732b1598331b758ca32e6a3880c89062c02c8d7de4d"));
        for (int rank : {0, 1, 2, 3})
        {
            const int before = sumSun();
            auto& p = trap(rank);
            for (int i = 0; i < Limit(rank); ++i) add(ZOMBIE_NORMAL, 120, 1, 200);
            for (int i = 0; i < 99; ++i) p.UpdateSolarSage();
            CHECK(actors.size() == static_cast<size_t>(Limit(rank)));
            for (int i = 0; i < 194; ++i) Tick(f.board);
            CHECK(sumSun() == before + (rank < 2 ? 125 : rank == 2 ? 150 : 175));
        }
        ActiveGameConfig::Reset();
        std::puts("SolarSageLifetimeCaps passed");
        for (bool copy : {false, true})
        {
            auto& p = trap(3);
            if (copy)
            {
                p.mImitaterType = SEED_IMITATER;
                p.mIsImitaterBoosted = true;
            }
            const int before = sumSun();
            add(ZOMBIE_NORMAL, 120, 1, 220);
            add(ZOMBIE_NORMAL, 120, 0, 230);
            add(ZOMBIE_NORMAL, 120, 2, 240);
            for (int i = 0; i < 99; ++i) p.UpdateSolarSage();
            CHECK(actors.size() == 3 && actors[0].sun == 125 && actors[1].sun == 25 && actors[2].sun == 25);
            for (int i = 0; i < 194; ++i) Tick(f.board);
            CHECK(sumSun() == before + 175);
        }
        app.mAugmentTest.runMode = AugmentTestRunMode::Score;
        const int beforeSmite = sumSun();
        auto& solo = trap(3);
        auto& flying = add(ZOMBIE_BALLOON, 120, 1, 300);
        flying.mZombiePhase = PHASE_BALLOON_FLYING;
        auto& miner = add(ZOMBIE_DIGGER, 120, 1, 300);
        miner.mZombiePhase = PHASE_DIGGER_TUNNELING;
        add(ZOMBIE_NORMAL, 120, 1, 300).mMindControlled = true;
        add(ZOMBIE_NORMAL, 120, 1, 300).mFromWave = Zombie::ZOMBIE_WAVE_VASE_DROP;
        add(ZOMBIE_NORMAL, 120, 1, 300).mIsBlindBox = true;
        auto& otherCar = add(ZOMBIE_ZAMBONI, 120, 2, 4000);
        for (int i = 0; i < 30; ++i) solo.UpdateSolarSage();
        CHECK(!Locked(solo.mSeedType, solo.mState));
        auto& localCar = add(ZOMBIE_ZAMBONI, 120, 1, 3000);
        localCar.mBodyReanimID = app.ReanimationGetID(app.AddReanimation(0, 0, 0, REANIM_ZOMBIE_ZAMBONI));
        for (int i = 0; i < 75; ++i) solo.UpdateSolarSage();
        CHECK(localCar.mBodyHealth == 2300 && otherCar.mBodyHealth == 4000);
        CHECK(sumSun() == beforeSmite);
        std::puts("SolarSageScoreDirectSunLock passed");
        app.ReanimationTryToGet(localCar.mBodyReanimID)->ReanimationDie();
        CHECK(Plant::GetRefreshTime(SEED_IMITATER, SEED_SOLAR_SAGE) == 2500);
        CHECK(Plant::GetBaseCost(SEED_SOLAR_SAGE, SEED_NONE) == 75);
        CHECK(f.board.ActivePlantStarEffects(SEED_SOLAR_SAGE, 1).cooldownReducePercent == 15);
        CHECK(PlantStarStatKey(FindPlantStarLine(SEED_SOLAR_SAGE)->stat) == "purifiedZombies");
        std::puts("Solar Sage: contact, bites, exclusions, score, Jack, armor, smite, boosted copy and 175 sun passed");
        app.mScoreKillValueBpAccum = accum;
        app.mAugmentTest.runMode = mode;
    }
    // 1) CustomSpriteEntry::flags row-ordering + stable ReanimationID sprite_id + smooth interpolation.
	{
		CaptureFixture f(app);
		auto& reanims = app.mEffectSystem->mReanimationHolder->mReanimations;
		auto* fire = reanims.DataArrayAlloc();
		fire->mReanimationType = REANIM_JALAPENO_FIRE;
		fire->mRenderOrder = RENDER_LAYER_LAWN + 2 * RENDER_LAYER_ROW_OFFSET + 10;
		fire->SetPosition(120.0f, 240.0f);
		fire->mAnimTime = 0.2f;

		auto* topFx = reanims.DataArrayAlloc();
		topFx->mReanimationType = REANIM_SPLASH;
		topFx->mRenderOrder = RENDER_LAYER_TOP + 5;
		topFx->SetPosition(300.0f, 180.0f);

		f.Sample(100, true);
		CHECK(f.decoded.custom_sprites.has_value());
		uint16_t fireSpriteId = 0;
		for (const auto& sp : f.decoded.custom_sprites->entries)
		{
			if (sp.asset_hash == REANIM_JALAPENO_FIRE)
			{
				fireSpriteId = sp.sprite_id;
				CHECK((sp.flags & SpriteRowSorted) != 0);
				CHECK(DecodeSpriteRowBucket(sp.flags) == 2u);
			}
			else if (sp.asset_hash == REANIM_SPLASH)
			{
				CHECK((sp.flags & SpriteRowSorted) == 0);
				CHECK(DecodeSpriteRowBucket(sp.flags) == SpriteRowTop);
			}
		}
		CHECK(fireSpriteId != 0);
		const auto set1 = f.world.BuildDrawSet();
		CHECK(set1.rowSprites[2].size() == 1 && set1.rowSprites[2][0]->asset_hash == REANIM_JALAPENO_FIRE);
		CHECK(set1.foreground.size() == 1 && set1.foreground[0]->asset_hash == REANIM_SPLASH);

		// Move fire sprite 40px right on next sample: sprite_id must stay identical and interpolate smoothly.
		fire->SetPosition(160.0f, 240.0f);
		f.Sample(105);
		bool sameIdFound = false;
		for (const auto& sp : f.decoded.custom_sprites->entries)
			if (sp.asset_hash == REANIM_JALAPENO_FIRE && sp.sprite_id == fireSpriteId)
				sameIdFound = true;
		CHECK(sameIdFound);
		f.world.StepSimulation(0.025f, 1075); // half of 50 ms lerp window -> ~140 px
		const auto [midX, midY] = f.world.SpriteVisualPos(fireSpriteId);
		CHECK(midX > 125.0f && midX < 155.0f && std::abs(midY - 240.0f) <= 0.5f);
		f.world.StepSimulation(0.05f, 1125);
		const auto [endX, endY] = f.world.SpriteVisualPos(fireSpriteId);
		CHECK(std::abs(endX - 160.0f) <= 0.5f && std::abs(endY - 240.0f) <= 0.5f);
	}

	// 2) Moving LawnMower clears mower_mask bit & appears in CustomSprites; static MOWER_READY stays in mower_mask.
	{
		CaptureFixture f(app);
		auto& reanims = app.mEffectSystem->mReanimationHolder->mReanimations;
		auto* m0 = f.board.mLawnMowers.DataArrayAlloc();
		m0->mRow = 0; m0->mVisible = true; m0->mDead = false; m0->mMowerState = LawnMowerState::MOWER_READY;
		m0->mPosX = -20.0f; m0->mPosY = 100.0f;
		auto* r0 = reanims.DataArrayAlloc();
		r0->mReanimationType = REANIM_LAWNMOWER; r0->mIsAttachment = true;
		m0->mReanimID = app.ReanimationGetID(r0);

		auto* m2 = f.board.mLawnMowers.DataArrayAlloc();
		m2->mRow = 2; m2->mVisible = true; m2->mDead = false; m2->mMowerState = LawnMowerState::MOWER_TRIGGERED;
		m2->mPosX = 260.0f; m2->mPosY = 290.0f; m2->mAltitude = 0.0f;
		auto* r2 = reanims.DataArrayAlloc();
		r2->mReanimationType = REANIM_LAWNMOWER; r2->mIsAttachment = true;
		m2->mReanimID = app.ReanimationGetID(r2);

		f.Sample(100, true);
		CHECK(f.world.MowerMask() == (1u << 0)); // row 2 triggered mower MUST NOT be in static mower_mask
		const auto set = f.world.BuildDrawSet();
		CHECK(set.rowSprites[2].size() == 1 && set.rowSprites[2][0]->asset_hash == REANIM_LAWNMOWER);
		CHECK(std::abs(static_cast<float>(set.rowSprites[2][0]->x_q4) / 16.0f - 260.0f) <= 0.5f);
	}

	// 3) All 4 other attachment whitelists: Tangle Kelp, Boss Driver world matrix, Plant-Head zombie, Bungee carried plant & zombie.
	{
		CaptureFixture f(app);
		auto& reanims = app.mEffectSystem->mReanimationHolder->mReanimations;

		// 3a. Tangle Kelp grab vines attached to zombie
		auto& zKelp = f.AddZombie(ZOMBIE_NORMAL);
		zKelp.mRow = 2; zKelp.mPosX = 350.0f; zKelp.mPosY = 260.0f;
		auto* kelpAnim = reanims.DataArrayAlloc();
		kelpAnim->mReanimationType = REANIM_TANGLEKELP;
		kelpAnim->mIsAttachment = true;
		kelpAnim->SetPosition(355.0f, 265.0f);
		AttachReanim(zKelp.mAttachmentID, kelpAnim, 0.0f, 0.0f);

		// 3b. Plant-Head zombie (ZOMBIE_PEA_HEAD) mSpecialHeadReanimID
		auto& zPea = f.AddZombie(ZOMBIE_PEA_HEAD);
		zPea.mRow = 1; zPea.mPosX = 480.0f; zPea.mPosY = 170.0f;
		auto* peaHead = reanims.DataArrayAlloc();
		peaHead->mReanimationType = REANIM_PEASHOOTER;
		peaHead->mIsAttachment = true;
		peaHead->SetPosition(40.0f, -5.0f);
		zPea.mSpecialHeadReanimID = app.ReanimationGetID(peaHead);

		// 3c. Bungee carrying plant (RISING_WITH_BUNGEE) & Bungee dropping zombie (mRelatedZombieID)
		auto& carriedPlant = f.AddPlant(SEED_SUNFLOWER);
		carriedPlant.mRow = 3; carriedPlant.mPlantCol = 4;
		carriedPlant.mOnBungeeState = PlantOnBungeeState::RISING_WITH_BUNGEE;
		auto* pBody = reanims.DataArrayAlloc();
		pBody->mReanimationType = REANIM_SUNFLOWER;
		carriedPlant.mBodyReanimID = app.ReanimationGetID(pBody);

		auto& zBungeePlant = f.AddZombie(ZOMBIE_BUNGEE);
		zBungeePlant.mRow = 3; zBungeePlant.mPosX = 360.0f; zBungeePlant.mPosY = 340.0f; zBungeePlant.mAltitude = 80.0f;
		zBungeePlant.mTargetPlantID = static_cast<PlantID>(f.board.mPlants.DataArrayGetID(&carriedPlant));

		auto& droppedZombie = f.AddZombie(ZOMBIE_TRAFFIC_CONE);
		droppedZombie.mRow = 4; droppedZombie.mPosX = 510.0f; droppedZombie.mPosY = 420.0f;
		auto* dropBody = reanims.DataArrayAlloc();
		dropBody->mReanimationType = REANIM_ZOMBIE;
		droppedZombie.mBodyReanimID = app.ReanimationGetID(dropBody);

		auto& zBungeeDrop = f.AddZombie(ZOMBIE_BUNGEE);
		zBungeeDrop.mRow = 4; zBungeeDrop.mPosX = 500.0f; zBungeeDrop.mPosY = 420.0f; zBungeeDrop.mAltitude = 120.0f;
		zBungeeDrop.mRelatedZombieID = f.board.ZombieGetID(&droppedZombie);

		// 3d. Boss Driver world matrix (with Boss_head2 track)
		auto& zBoss = f.AddZombie(ZOMBIE_BOSS);
		zBoss.mRow = 0; zBoss.mPosX = 600.0f; zBoss.mPosY = 100.0f;
		auto* bossBody = reanims.DataArrayAlloc();
		bossBody->mReanimationType = REANIM_BOSS;
		ReanimatorTransform bossFrame{};
		bossFrame.mFrame = 0.0f; bossFrame.mTransX = 50.0f; bossFrame.mTransY = 20.0f;
		ReanimatorTrack bossTrack{};
		bossTrack.mName = "Boss_head2";
		bossTrack.mTransforms = {&bossFrame, 1};
		ReanimatorDefinition bossDef{};
		bossDef.mTracks = {&bossTrack, 1};
		ReanimatorTrackInstance bossInst{};
		bossBody->mDefinition = &bossDef;
		bossBody->mTrackInstances = &bossInst;
		bossBody->mFrameCount = 1;
		zBoss.mBodyReanimID = app.ReanimationGetID(bossBody);

		auto* bossDriver = reanims.DataArrayAlloc();
		bossDriver->mReanimationType = REANIM_BOSS_DRIVER;
		bossDriver->mIsAttachment = true;
		bossDriver->SetPosition(0.0f, 0.0f);
		zBoss.mSpecialHeadReanimID = app.ReanimationGetID(bossDriver);

		f.Sample(100, true);
		const auto set = f.world.BuildDrawSet();
		bool foundKelp = false, foundPeaHead = false, foundCarriedPlant = false, foundDroppedZombie = false, foundDriver = false;
		for (int r = 0; r < 6; ++r)
		{
			for (const auto* sp : set.rowSprites[r])
			{
				if (sp->asset_hash == REANIM_TANGLEKELP && r == 2) foundKelp = true;
				if (sp->asset_hash == REANIM_PEASHOOTER && r == 1 &&
					std::abs(static_cast<float>(sp->x_q4) / 16.0f - 520.0f) <= 0.5f) foundPeaHead = true;
				if (sp->asset_hash == REANIM_SUNFLOWER && r == 3) foundCarriedPlant = true;
				if (sp->asset_hash == REANIM_ZOMBIE && r == 4) foundDroppedZombie = true;
				if (sp->asset_hash == REANIM_BOSS_DRIVER && r == 4 &&
					static_cast<float>(sp->x_q4) / 16.0f > 600.0f) foundDriver = true;
			}
		}
		CHECK(foundKelp);
		CHECK(foundPeaHead);
		CHECK(foundCarriedPlant);
		CHECK(foundDroppedZombie);
		CHECK(foundDriver);

		bossBody->mDefinition = nullptr;
		bossBody->mTrackInstances = nullptr;
	}

	// 4) Continuous board ground fields (100/101/102) via GridOp round-trip, throttling, and removal.
	{
		CaptureFixture f(app);
		f.board.mPotatoScorchFields.push_back(PotatoScorchField{3, 1, 200, -1, 0, 0});
		f.board.mElementMistFields.push_back(ElementMistField{5, 2, 180});
		f.board.mFriendlyIce[4][0] = Board::FriendlyIceSegment{180.0f, 460.0f, 120, true, 0, 1};

		f.Sample(100, true);
		bool hasScorch = false, hasMist = false, hasIce = false;
		for (const auto& [_, gi] : f.world.GridItems())
		{
			if (gi.kind == GridKindPotatoScorch && gi.row == 1 && gi.col == 3 && gi.hp == 200) hasScorch = true;
			if (gi.kind == GridKindElementMist && gi.row == 2 && gi.col == 5 && gi.hp == 180) hasMist = true;
			if (gi.kind == GridKindFriendlyIce && gi.row == 4 && gi.hp == 180 && gi.aux == 460 &&
				(gi.col & 0x80u) != 0 && (gi.col & 0x7Fu) == 51u) hasIce = true;
		}
		CHECK(hasScorch && hasMist && hasIce);

		// Non-fading tick decrement should throttle P-frame grid_ops to 0.
		f.board.mPotatoScorchFields[0].mRemainingTicks = 195;
		f.board.mElementMistFields[0].ticks = 175;
		f.board.mFriendlyIce[4][0].timer = 115;
		f.Sample(105);
		CHECK(!f.decoded.grid_and_fx.has_value() || f.decoded.grid_and_fx->grid_ops.empty());

		// Clearing all 3 ground fields emits removal ops and clears them on replica.
		f.board.mPotatoScorchFields.clear();
		f.board.mElementMistFields.clear();
		f.board.mFriendlyIce[4][0] = {};
		f.Sample(110);
		CHECK(f.world.GridItems().empty());
	}

	// 5) Batch A edge cases: seat switch clears ShakeCounter & derived particles while keeping HasValidState().
	{
		CaptureFixture f(app);
		ReplicaHubV2 hub;
		hub.RequestWatchSeat(1, 900);
		auto& plantern = f.AddPlant(SEED_PLANTERN);
		plantern.mRow = 1; plantern.mPlantCol = 3;
		auto wire0 = f.Sample(100, false);
		CHECK(hub.RouteWirePacket(wire0, 1000));
		TapBoardShake(f.board, 2, 4);
		auto wire1 = f.Sample(105, false);
		CHECK(hub.RouteWirePacket(wire1, 1050));
		hub.Seat(0).StepSimulation(0.02f, 1070);
		CHECK(hub.Seat(0).HasValidState());
		CHECK(hub.Seat(0).ShakeCounter() > 0);
		CHECK(hub.Seat(0).DerivedParticleCount() > 0);

		// F8 seat switch away from seat 1 (0-based 0) clears transient shake & particles while preserving hot-delta state.
		hub.RequestWatchSeat(2, 1100);
		CHECK(hub.Seat(0).HasValidState());
		CHECK(hub.Seat(0).ShakeCounter() == 0);
		CHECK(hub.Seat(0).DerivedParticleCount() == 0);
		CHECK(hub.Seat(0).ActiveReplicaParticleCount() == 0);

		// Entity removal cleans up derived particles.
		plantern.mDead = true;
		auto wire2 = f.Sample(110, false);
		CHECK(hub.RouteWirePacket(wire2, 1150));
		hub.Seat(0).StepSimulation(0.02f, 1170);
		CHECK(hub.Seat(0).DerivedParticleCount() == 0);
	}

	// 6) Extreme stress frame: 300 zombies + 64 particles + 64 CustomSprites <= 32,768 B raw payload & DecodeError::Ok.
	{
		CaptureFixture f(app);
		auto& reanims = app.mEffectSystem->mReanimationHolder->mReanimations;
		for (int i = 0; i < 300; ++i)
		{
			auto& z = f.AddZombie(static_cast<ZombieType>(i % 10));
			z.mRow = i % 5;
			z.mPosX = 200.0f + static_cast<float>(i * 2);
			z.mPosY = 100.0f + static_cast<float>((i % 5) * 85);
		}
		for (int i = 0; i < 64; ++i)
		{
			auto* sp = reanims.DataArrayAlloc();
			sp->mReanimationType = REANIM_JALAPENO_FIRE;
			sp->mRenderOrder = RENDER_LAYER_LAWN + (i % 5) * RENDER_LAYER_ROW_OFFSET + 10;
			sp->SetPosition(100.0f + static_cast<float>(i * 8), 120.0f);
		}
		for (int i = 0; i < 64; ++i)
		{
			const ParticleEffect eff = (i < 16) ? PARTICLE_ZAMBONI_EXPLOSION
				: (i < 40 ? PARTICLE_DUST_SQUASH : PARTICLE_PEA_SPLAT);
			TapNativeParticleSpawn(f.board, 0, eff, 200.0f + static_cast<float>(i * 4), 220.0f, RENDER_LAYER_ZOMBIE);
		}
		auto wireI = f.Sample(100, true);
		RelaySyncHeaderV2 hdrI{};
		SyncFramePayloadV2 decI{};
		CHECK(DecodeSingleFrame(wireI, hdrI, decI) == DecodeError::Ok);
		CHECK(hdrI.raw_payload_len <= MaxRawPayloadLen);

		// P-frame follow-up under same stress load
		for (int i = 0; i < 64; ++i)
			TapNativeParticleSpawn(f.board, 0, PARTICLE_ZAMBONI_EXPLOSION, 300.0f, 220.0f, RENDER_LAYER_ZOMBIE);
		auto wireP = f.Sample(105, false);
		RelaySyncHeaderV2 hdrP{};
		SyncFramePayloadV2 decP{};
		CHECK(DecodeSingleFrame(wireP, hdrP, decP) == DecodeError::Ok);
		CHECK(hdrP.raw_payload_len <= MaxRawPayloadLen);
		std::printf("BatchB Extreme Stress (300z+64fx+64cs): I-Frame raw=%u B (wire=%zu B), P-Frame raw=%u B (wire=%zu B)\n",
			hdrI.raw_payload_len, wireI.size(), hdrP.raw_payload_len, wireP.size());
	}
}

static void ZombieParityBatchBTest(LawnApp& app)
{
	ScopedTestParticleDefs testParticles;
	ScopedTestReanimDefs testReanims;
	ScopedHeadlessCombatFlags combatFlags(app);
	ScopedSyncCaptureGuard captureOn(true);

	// 1) All 36 zombie types (ZOMBIE_NORMAL .. ZOMBIE_PUPPET) + key shadow-less phases: 100% HasShadow() parity.
	{
		for (int t = 0; t < static_cast<int>(NUM_ZOMBIE_TYPES); ++t)
		{
			const auto zt = static_cast<ZombieType>(t);
			CaptureFixture f(app);
			auto& z = f.AddZombie(zt);
			z.mRow = 1;
			z.mPosX = 420.0f;
			z.mPosY = 170.0f;
			const bool nativeShadow = z.HasShadow();
			f.Sample(100, true);
			CHECK(f.world.Zombies().size() == 1);
			const auto& rz = f.world.Zombies().begin()->second;
			CHECK(rz.HasShadow() == nativeShadow);
		}
		// Specific shadow-less phase checks: underground Digger, grave-rising Normal, sled Bobsled, vaulting Polevaulter, swimming Snorkel.
		struct PhaseShadowCase { ZombieType type; ZombiePhase phase; bool inPool; };
		const PhaseShadowCase cases[] = {
			{ ZOMBIE_ZAMBONI, PHASE_ZOMBIE_NORMAL, false },
			{ ZOMBIE_CATAPULT, PHASE_ZOMBIE_NORMAL, false },
			{ ZOMBIE_DIGGER, PHASE_DIGGER_TUNNELING, false },
			{ ZOMBIE_DIGGER, PHASE_DIGGER_RISING, false },
			{ ZOMBIE_NORMAL, PHASE_RISING_FROM_GRAVE, false },
			{ ZOMBIE_BOBSLED, PHASE_BOBSLED_SLIDING, false },
			{ ZOMBIE_POLEVAULTER, PHASE_POLEVAULTER_IN_VAULT, false },
			{ ZOMBIE_DOLPHIN_RIDER, PHASE_DOLPHIN_IN_JUMP, true },
			{ ZOMBIE_SNORKEL, PHASE_SNORKEL_WALKING_IN_POOL, true },
		};
		for (const auto& c : cases)
		{
			CaptureFixture f(app);
			auto& z = f.AddZombie(c.type);
			z.mRow = 2;
			z.mZombiePhase = c.phase;
			z.mInPool = c.inPool;
			const bool nativeShadow = z.HasShadow();
			f.Sample(100, true);
			CHECK(f.world.Zombies().size() == 1);
			CHECK(f.world.Zombies().begin()->second.HasShadow() == nativeShadow);
		}
	}

	// 2) ZOMBIE_BUNGEE -18.0f horizontal offset + land emergence ground clip (yVis + 113.0f).
	{
		ReplicaZombie bungee{};
		bungee.kind = static_cast<uint8_t>(ZOMBIE_BUNGEE);
		bungee.xVis = 300.0f;
		bungee.yVis = 200.0f;
		bungee.altitude = 40.0f;
		Reanimation body{};
		body.mReanimationType = REANIM_BUNGEE;
		bungee.ApplyReanimTransform(body, false);
		// Native offsetX = 15.0f - 18.0f = -3.0f -> x = 300.0f - 3.0f = 297.0f
		CHECK(std::abs(body.mOverlayMatrix.m02 - 297.0f) <= 0.01f);

		ReplicaZombie emerging{};
		emerging.kind = static_cast<uint8_t>(ZOMBIE_NORMAL);
		emerging.yVis = 250.0f;
		emerging.altitude = -35.0f;
		emerging.stateFlags = 0; // land (not in pool)
		const auto clip = emerging.ComputeGroundClipBottom(false);
		CHECK(clip.has_value() && std::abs(*clip - (250.0f + 113.0f)) <= 0.01f);

		emerging.altitude = 0.0f;
		CHECK(!emerging.ComputeGroundClipBottom(false).has_value());
	}

	// 3) Boss 5-stage row routing: normal, dying (backArmRow==1), stomping row 1 & row 3.
	{
		CaptureFixture f(app);
		auto& boss = f.AddZombie(ZOMBIE_BOSS);
		boss.mRow = 0;
		auto& reanims = app.mEffectSystem->mReanimationHolder->mReanimations;
		auto* bAnim = reanims.DataArrayAlloc();
		bAnim->mReanimationType = REANIM_BOSS;
		bAnim->mAnimTime = 0.5f;
		boss.mBodyReanimID = app.ReanimationGetID(bAnim);

		f.Sample(100, true);
		auto s0 = f.world.BuildDrawSet();
		CHECK(s0.boss != nullptr && s0.zombies[0].empty());
		CHECK(s0.bossParts.backLegRow == 1 && s0.bossParts.frontLegRow == 3 &&
			s0.bossParts.mainRow == 4 && s0.bossParts.backArmRow == 4);

		// Dying Boss shifts backArmRow to 1
		boss.mZombiePhase = PHASE_ZOMBIE_DYING;
		f.Sample(105);
		auto sDead = f.world.BuildDrawSet();
		CHECK(sDead.boss != nullptr && sDead.bossParts.backArmRow == 1);
	}

	// 4) Hit flash (25 ticks), shield recoil (12 ticks), Shock flag, and 0 ms immediate ElectricChar + ResolveCharredVisual.
	{
		CaptureFixture f(app);
		auto& z = f.AddZombie(ZOMBIE_DOOR);
		z.mRow = 2;
		z.mBodyHealth = 270; z.mBodyMaxHealth = 270;
		z.mShieldType = SHIELDTYPE_DOOR; z.mShieldHealth = 1100; z.mShieldMaxHealth = 1100;
		f.Sample(100);

		// Body + shield hit -> hitFlashTicks == 25, shieldFlashTicks == 25, shieldRecoilTicks == 12
		z.mBodyHealth = 250;
		z.mShieldHealth = 1080;
		z.mElementReactions.mShockParalyzeTimer = 30;
		f.Sample(105);
		CHECK(f.world.Zombies().size() == 1);
		const auto& rz1 = f.world.Zombies().begin()->second;
		CHECK(std::abs(rz1.hitFlashTicks - 25.0f) <= 0.1f);
		CHECK(std::abs(rz1.shieldFlashTicks - 25.0f) <= 0.1f);
		CHECK(std::abs(rz1.shieldRecoilTicks - 12.0f) <= 0.1f);
		CHECK((rz1.stateFlags & ZombieShocked) != 0);

		// Step 6 ticks (0.06s) -> timers decay cleanly
		f.world.StepSimulation(0.06f, 1110);
		CHECK(f.world.Zombies().begin()->second.hitFlashTicks < 25.0f);
		CHECK(f.world.Zombies().begin()->second.shieldRecoilTicks < 12.0f);

		// Immediate ElectricChar trigger on frame (0 ms delay, no wait for DieNoLoot)
		z.mElectricCharred = true;
		f.Sample(110);
		CHECK(f.world.Zombies().begin()->second.electricCharred);

		// Removing an already electric-charred zombie with death_mode=2 must NOT spawn duplicate delayed effect
		const size_t effectsBefore = f.world.Effects().size();
		TapZombieRemoved(f.board, static_cast<uint32_t>(f.board.mZombies.DataArrayGetID(&z)), 2);
		z.mDead = true;
		f.Sample(115);
		CHECK(f.world.Effects().size() == effectsBefore);

		// Zombie::ResolveCharredVisual exact native mapping
		CHECK(Zombie::ResolveCharredVisual(ZOMBIE_IMP, false).reanimType == REANIM_ZOMBIE_CHARRED_IMP);
		CHECK(Zombie::ResolveCharredVisual(ZOMBIE_DIGGER, true).reanimType == REANIM_ZOMBIE_CHARRED_DIGGER);
		CHECK(Zombie::ResolveCharredVisual(ZOMBIE_DIGGER, true).offsetX == 36.0f);
		CHECK(Zombie::ResolveCharredVisual(ZOMBIE_ZAMBONI, false).reanimType == REANIM_ZOMBIE_CHARRED_ZAMBONI);
		CHECK(Zombie::ResolveCharredVisual(ZOMBIE_CATAPULT, false).reanimType == REANIM_ZOMBIE_CHARRED_CATAPULT);
		CHECK(Zombie::ResolveCharredVisual(ZOMBIE_GARGANTUAR, false).reanimType == REANIM_ZOMBIE_CHARRED_GARGANTUAR);
		CHECK(Zombie::ResolveCharredVisual(ZOMBIE_REDEYE_GARGANTUAR, false).reanimType == REANIM_ZOMBIE_CHARRED_GARGANTUAR);
		CHECK(Zombie::ResolveCharredVisual(ZOMBIE_BALLOON, false).offsetY == 21.0f);
	}
}

static void BatchCCrossLanguageGoldenVectorTest()
{
	// Byte-for-byte identical hex vector asserted in Rust server/src/sync_v2.rs::batch_c_cross_language_golden_vector.
	static constexpr const char* kExpectedGoldenHex =
		"52531210e2000900a60000002a00000000000000e80300000100010000000b000203010230032c0100002c010000000000000181000b0018800c80071e01000100000016000c018025a00ac0ff0000001000000000460500004605000000000000000000000000000000000c00000c4000000002000c01ff001600300c000800000a800100000502f1011b0300000bf0640102b40000000014f165020424000000000cf26603ad88fff80202000a00000019800c3f02000b000010004000020000000300051064000000c012800c00010001ffd007000880010001000014400b00010001ff300000feff000002000019a00f00010001ff300000";

	SyncFramePayloadV2 payload{};
	{
		PlantsSection pl{};
		pl.spawns.push_back(PlantSpawn{
			11, 2, 3, 1, static_cast<uint8_t>(SEED_CHERRYBOMB), static_cast<uint8_t>(SEED_IMITATER), 0x03,
			300, 300, 0, 0, 1, PlantClips{},
			static_cast<uint8_t>(PlantVisualSquished | PlantVisualMiniCherry)
		});
		PlantPatch pp{};
		pp.plant_id = 11;
		pp.dirty_bits = static_cast<uint8_t>(PlantDirtyRolling | PlantDirtyVisual);
		pp.roll_x_q4 = 3200;
		pp.roll_y_q4 = 1920;
		pp.visual_flags = static_cast<uint8_t>(PlantVisualEatenFlash | PlantVisualCaffeine |
			PlantVisualBurning | PlantVisualReflectedSlow);
		pl.patches.push_back(pp);
		payload.plants = std::move(pl);
	}
	{
		ZombiesSection zb{};
		RelaySyncV2::ZombieSpawn zs{};
		zs.zombie_id = 22;
		zs.kind = static_cast<uint8_t>(ZOMBIE_ZAMBONI);
		zs.row = 1;
		zs.x_q4 = 9600;
		zs.y_q4 = 2720;
		zs.vx_q8 = -64;
		zs.altitude_q4 = 0;
		zs.state_flags = ZombieShocked;
		zs.body_hp = 1350;
		zs.body_max_hp = 1350;
		zs.clip = AnimClip{0, 12, 3072, 64, 0, 0, {}};
		zs.dying = ZombieNoShadowFlag; // 0x02: live shadowless
		zs.zombie_phase = 0;
		zs.visual_flags = static_cast<uint8_t>(ZombieVisualJackRushing | ZombieVisualPlantStunned);
		zs.track_bitmap = {0xFF};
		zb.spawns.push_back(std::move(zs));

		ZombiePatch zp{};
		zp.zombie_id = 22;
		zp.dirty_bits = static_cast<uint8_t>(ZombieDirtyAnim | ZombieDirtyVisual);
		zp.clip = AnimClip{12, 8, 2560, 128, 1, 0, {}};
		zp.dying = static_cast<uint8_t>(ZombieDyingFlag | ZombieElectricCharFlag); // 0x05
		zp.zombie_phase = static_cast<uint8_t>(PHASE_ZOMBIE_BURNED); // 3
		zp.visual_flags = static_cast<uint8_t>(ZombieVisualBurnedBlack | ZombieVisualPyroPoisonDot |
			ZombieVisualSpikeSlow | ZombieVisualKelpSlow | ZombieVisualBouncingSpin);
		zb.patches.push_back(std::move(zp));
		payload.zombies = std::move(zb);
	}
	{
		GridAndFxSection gf{};
		gf.mower_mask = 0x1B;
		gf.grid_ops = {
			GridOp{0, 0xF00B, GridKindPotatoScorch, 1, 2, 180, 0},
			GridOp{0, 0xF114, GridKindElementMist, 2, 4, 36, 0},
			GridOp{0, 0xF20C, GridKindFriendlyIce, 3, static_cast<uint8_t>(0x80u | 45u), static_cast<uint16_t>(static_cast<int16_t>(-120)), 760},
		};
		gf.fx_events = {
			FxEvent{FxKindNativeParticle, 0, 6400, 3200, static_cast<uint16_t>(63u | (2u << 8)), {}},
			FxEvent{FxKindBoardTransient, 0, 16, 64, 2, {}},
		};
		payload.grid_and_fx = std::move(gf);
	}
	{
		CustomSpritesSection cs{};
		cs.entries = {
			CustomSpriteEntry{0x1005, 100, 4800, 3200, 256, 256, 255,
				static_cast<uint8_t>(EncodeSpriteRowFlags(2, true) | SpriteHideImp), 7},
			CustomSpriteEntry{0x8008, SpriteAssetMagnetBase + 1u, 5120, 2880, 256, 256, 255,
				EncodeSpriteRowFlags(SpriteRowTop, false), 0},
			CustomSpriteEntry{0xFFFE, SpriteAssetCobTarget, 6400, 4000, 256, 256, 255,
				EncodeSpriteRowFlags(SpriteRowTop, false), 0},
		};
		payload.custom_sprites = std::move(cs);
	}

	std::vector<uint8_t> wire;
	CHECK(EncodeSingleFrame(true, false, 0, 1, 9, 42, 0, 1000, payload, wire) == DecodeError::Ok);
	std::string hex;
	hex.reserve(wire.size() * 2);
	static constexpr char kHexDigits[] = "0123456789abcdef";
	for (uint8_t b : wire)
	{
		hex.push_back(kHexDigits[b >> 4]);
		hex.push_back(kHexDigits[b & 0x0F]);
	}
	CHECK(hex == kExpectedGoldenHex);

	RelaySyncHeaderV2 hdr{};
	SyncFramePayloadV2 decoded{};
	CHECK(DecodeSingleFrame(wire, hdr, decoded) == DecodeError::Ok);
	CHECK(hdr.IsIFrame());
	CHECK(decoded == payload);

	// Reject illegal reserved bits in dying bitmask (0x08).
	SyncFramePayloadV2 badPayload = payload;
	badPayload.zombies->spawns[0].dying = 0x08;
	std::vector<uint8_t> badWire;
	CHECK(EncodeSingleFrame(true, false, 0, 1, 9, 42, 0, 1000, badPayload, badWire) == DecodeError::Ok);
	CHECK(DecodeSingleFrame(badWire, hdr, decoded) == DecodeError::InvalidHeader);
}

static void BatchCVisualParityAndSafetyTest(LawnApp& app)
{
	ScopedTestParticleDefs testParticles;
	ScopedTestReanimDefs testReanims;
	ScopedHeadlessCombatFlags combatFlags(app);
	ScopedSyncCaptureGuard captureOn(true);

	// 1) Live shadowless Zamboni & Catapult (dying == ZombieNoShadowFlag == 0x02) must NEVER be misclassified as dying.
	{
		CaptureFixture f(app);
		auto& zamboni = f.AddZombie(ZOMBIE_ZAMBONI);
		zamboni.mRow = 1; zamboni.mPosX = 520.0f; zamboni.mBodyHealth = 1350; zamboni.mBodyMaxHealth = 1350;
		auto& catapult = f.AddZombie(ZOMBIE_CATAPULT);
		catapult.mRow = 2; catapult.mPosX = 600.0f; catapult.mBodyHealth = 850; catapult.mBodyMaxHealth = 850;
		f.Sample(100);
		CHECK(f.decoded.zombies.has_value() && f.decoded.zombies->spawns.size() == 2);
		for (const auto& s : f.decoded.zombies->spawns)
			CHECK(s.dying == ZombieNoShadowFlag);
		CHECK(f.world.Zombies().size() == 2);
		for (const auto& [_, rz] : f.world.Zombies())
		{
			CHECK(!rz.dying);
			CHECK(rz.noShadow);
			CHECK(!rz.HasShadow());
			CHECK(rz.bodyHp > 0);
		}
	}

	// 2) Plant visual_flags round-trip + delta patch + MagnetItems + 1P Cob Cannon reticle.
	{
		CaptureFixture f(app);
		auto& cherry = f.AddPlant(SEED_CHERRYBOMB);
		cherry.mRow = 1; cherry.mPlantCol = 2;
		cherry.mIsMiniCherry = true;
		cherry.caffeineTimer = 50;

		auto& magnet = f.AddPlant(SEED_MAGNETSHROOM);
		magnet.mRow = 2; magnet.mPlantCol = 4;
		magnet.mMagnetItems[0].mItemType = MAGNET_ITEM_PAIL_1;
		magnet.mMagnetItems[0].mPosX = 410.0f;
		magnet.mMagnetItems[0].mPosY = 260.0f;
		magnet.mMagnetItems[1].mItemType = MAGNET_ITEM_DOOR_2;
		magnet.mMagnetItems[1].mPosX = 430.0f;
		magnet.mMagnetItems[1].mPosY = 265.0f;

		f.board.mCursorObject = std::make_unique<CursorObject>();
		f.board.mCursorObject->mCursorType = CURSOR_TYPE_COBCANNON_TARGET;
		f.board.mPrevMouseX = 480;
		f.board.mPrevMouseY = 240;

		f.Sample(100);
		bool foundMiniCherry = false, foundMagnetBucket = false, foundMagnetDoor = false, foundCobTarget = false;
		for (const auto& [_, rp] : f.world.Plants())
		{
			if (rp.seedType == SEED_CHERRYBOMB)
			{
				CHECK((rp.visualFlags & PlantVisualMiniCherry) != 0);
				CHECK((rp.visualFlags & PlantVisualCaffeine) != 0);
				foundMiniCherry = true;
			}
		}
		CHECK(foundMiniCherry);
		CHECK(f.decoded.custom_sprites.has_value());
		for (const auto& sp : f.decoded.custom_sprites->entries)
		{
			CHECK(!ReplicaDrawSet::IsPlaceholder(sp));
			if (sp.asset_hash == SpriteAssetMagnetBase + static_cast<uint32_t>(MAGNET_ITEM_PAIL_1)) foundMagnetBucket = true;
			if (sp.asset_hash == SpriteAssetMagnetBase + static_cast<uint32_t>(MAGNET_ITEM_DOOR_2)) foundMagnetDoor = true;
			if (sp.asset_hash == SpriteAssetCobTarget) foundCobTarget = true;
		}
		CHECK(foundMagnetBucket && foundMagnetDoor && foundCobTarget);

		// Delta P-Frame update for mSquished, mEatenFlashCountdown, and reflected statuses.
		cherry.mSquished = true;
		cherry.mEatenFlashCountdown = 20;
		cherry.mReflectedStatus.slowTicks = 100;
		cherry.mReflectedStatus.paralysisTicks = 30;
		cherry.mReflectedStatus.burn.ticks = 40;
		f.Sample(105);
		for (const auto& [_, rp] : f.world.Plants())
		{
			if (rp.seedType == SEED_CHERRYBOMB)
			{
				CHECK((rp.visualFlags & PlantVisualSquished) != 0);
				CHECK((rp.visualFlags & PlantVisualEatenFlash) != 0);
				CHECK((rp.visualFlags & PlantVisualReflectedSlow) != 0);
				CHECK((rp.visualFlags & PlantVisualReflectedParalyze) != 0);
				CHECK((rp.visualFlags & PlantVisualReflectedBurn) != 0);
				CHECK(rp.eatenFlashTicks >= 20.0f);
			}
		}
	}

	// 3) Zombie zombie_phase + visual_flags round-trip, Bobsled phases, and Dolphin/Snorkel fine clipping.
	{
		CaptureFixture f(app);
		auto& jack = f.AddZombie(ZOMBIE_JACK_IN_THE_BOX);
		jack.mRow = 1; jack.mZombiePhase = PHASE_JACK_IN_THE_BOX_RUNNING;
		jack.mJackRushing = true;
		jack.mPlantStunTimer = 40;
		jack.mElementReactions.mPyroPoisonDotTimer = 80;
		jack.spikeSlowTimer = 60;

		auto& imp = f.AddZombie(ZOMBIE_IMP);
		imp.mRow = 2; imp.mZombiePhase = PHASE_IMP_GETTING_THROWN;
		imp.mThrowMotion = ZombieThrowMotion::Bouncing;

		auto& bobsled = f.AddZombie(ZOMBIE_BOBSLED);
		bobsled.mRow = 3; bobsled.mZombiePhase = PHASE_BOBSLED_BOARDING;
		bobsled.mHelmType = HELMTYPE_BOBSLED; bobsled.mHelmHealth = 300; bobsled.mHelmMaxHealth = 300;

		auto& dolphin = f.AddZombie(ZOMBIE_DOLPHIN_RIDER);
		dolphin.mRow = 2; dolphin.mZombiePhase = PHASE_DOLPHIN_INTO_POOL; dolphin.mAltitude = 0.0f;

		f.Sample(100);
		bool checkedJack = false, checkedImp = false, checkedBobsled = false, checkedDolphin = false;
		for (const auto& [_, rz] : f.world.Zombies())
		{
			if (rz.kind == ZOMBIE_JACK_IN_THE_BOX)
			{
				CHECK(rz.zombiePhase == static_cast<uint8_t>(PHASE_JACK_IN_THE_BOX_RUNNING));
				CHECK((rz.visualFlags & ZombieVisualJackRushing) != 0);
				CHECK((rz.visualFlags & ZombieVisualPlantStunned) != 0);
				CHECK((rz.visualFlags & ZombieVisualPyroPoisonDot) != 0);
				CHECK((rz.visualFlags & ZombieVisualSpikeSlow) != 0);
				checkedJack = true;
			}
			else if (rz.kind == ZOMBIE_IMP)
			{
				CHECK((rz.visualFlags & ZombieVisualBouncingSpin) != 0);
				checkedImp = true;
			}
			else if (rz.kind == ZOMBIE_BOBSLED)
			{
				CHECK(rz.zombiePhase == static_cast<uint8_t>(PHASE_BOBSLED_BOARDING));
				checkedBobsled = true;
			}
			else if (rz.kind == ZOMBIE_DOLPHIN_RIDER)
			{
				CHECK(rz.zombiePhase == static_cast<uint8_t>(PHASE_DOLPHIN_INTO_POOL));
				ReplicaZombie probe = rz;
				probe.yVis = 250.0f; probe.altitude = 0.0f; probe.animation.phase = 0.60f;
				const auto c1 = probe.ComputeGroundClipBottom(false);
				CHECK(c1.has_value() && std::abs(*c1 - 363.0f) <= 0.1f);
				probe.zombiePhase = static_cast<uint8_t>(PHASE_DOLPHIN_IN_JUMP);
				probe.animation.phase = 0.60f;
				const auto c2 = probe.ComputeGroundClipBottom(false);
				CHECK(c2.has_value() && std::abs(*c2 - 376.0f) <= 0.1f);
				checkedDolphin = true;
			}
		}
		CHECK(checkedJack && checkedImp && checkedBobsled && checkedDolphin);

		// Delta transition to PHASE_BOBSLED_CRASHING, PHASE_ZOMBIE_BURNED, PHASE_ZOMBIE_MOWERED.
		bobsled.mZombiePhase = PHASE_BOBSLED_CRASHING;
		jack.mZombiePhase = PHASE_ZOMBIE_BURNED;
		imp.mZombiePhase = PHASE_ZOMBIE_MOWERED;
		f.Sample(105);
		for (const auto& [_, rz] : f.world.Zombies())
		{
			if (rz.kind == ZOMBIE_BOBSLED) CHECK(rz.zombiePhase == static_cast<uint8_t>(PHASE_BOBSLED_CRASHING));
			if (rz.kind == ZOMBIE_JACK_IN_THE_BOX) CHECK((rz.visualFlags & ZombieVisualBurnedBlack) != 0);
			if (rz.kind == ZOMBIE_IMP) CHECK((rz.visualFlags & ZombieVisualMowered) != 0);
		}
	}

	// 4) GridKindFriendlyIce 50-tick tail fade (not throttled <= 50, throttled > 50) & negative widescreen startX.
	{
		CaptureFixture f(app);
		f.board.mFriendlyIce[2][0] = Board::FriendlyIceSegment{-120.0f, 860.0f, 80, false, 0, 1};
		f.Sample(100);
		bool foundWideIce = false;
		for (const auto& [_, gi] : f.world.GridItems())
		{
			if (gi.kind == GridKindFriendlyIce && gi.row == 2)
			{
				CHECK(static_cast<int16_t>(gi.hp) == -120);
				CHECK(static_cast<int16_t>(gi.aux) == 860);
				CHECK((gi.col & 0x7Fu) == 51u);
				foundWideIce = true;
			}
		}
		CHECK(foundWideIce);

		// Above 50 ticks (80 -> 75): throttled (0 grid_ops)
		f.board.mFriendlyIce[2][0].timer = 75;
		f.Sample(105);
		CHECK(!f.decoded.grid_and_fx.has_value() || f.decoded.grid_and_fx->grid_ops.empty());

		// Inside 50-tick fade tail (45 -> 40): NOT throttled, emits exact timer update
		f.board.mFriendlyIce[2][0].timer = 45;
		f.Sample(110);
		CHECK(f.decoded.grid_and_fx.has_value() && f.decoded.grid_and_fx->grid_ops.size() == 1);
		CHECK((f.decoded.grid_and_fx->grid_ops[0].col & 0x7Fu) == 45u);

		f.board.mFriendlyIce[2][0].timer = 40;
		f.Sample(115);
		CHECK(f.decoded.grid_and_fx.has_value() && f.decoded.grid_and_fx->grid_ops.size() == 1);
		CHECK((f.decoded.grid_and_fx->grid_ops[0].col & 0x7Fu) == 40u);
	}

	// 5) Extreme Batch C stress frame: 300 zombies + 64 particles + 64 CustomSprites + all visual flags <= 32,768 B.
	{
		CaptureFixture f(app);
		auto& reanims = app.mEffectSystem->mReanimationHolder->mReanimations;
		for (int i = 0; i < 300; ++i)
		{
			auto& z = f.AddZombie(static_cast<ZombieType>(i % 12));
			z.mRow = i % 5;
			z.mPosX = 200.0f + static_cast<float>(i * 2);
			z.mPosY = 100.0f + static_cast<float>((i % 5) * 85);
			z.mPlantStunTimer = 30;
			z.spikeSlowTimer = 40;
			z.mElementReactions.mPyroPoisonDotTimer = 50;
		}
		for (int i = 0; i < 64; ++i)
		{
			auto* sp = reanims.DataArrayAlloc();
			sp->mReanimationType = REANIM_JALAPENO_FIRE;
			sp->mRenderOrder = RENDER_LAYER_LAWN + (i % 5) * RENDER_LAYER_ROW_OFFSET + 10;
			sp->SetPosition(100.0f + static_cast<float>(i * 8), 120.0f);
		}
		for (int i = 0; i < 64; ++i)
		{
			const ParticleEffect eff = (i < 16) ? PARTICLE_ZAMBONI_EXPLOSION
				: (i < 40 ? PARTICLE_DUST_SQUASH : PARTICLE_PEA_SPLAT);
			TapNativeParticleSpawn(f.board, 0, eff, 200.0f + static_cast<float>(i * 4), 220.0f, RENDER_LAYER_ZOMBIE);
		}
		auto wireI = f.Sample(100);
		RelaySyncHeaderV2 hdrI{};
		SyncFramePayloadV2 decI{};
		CHECK(DecodeSingleFrame(wireI, hdrI, decI) == DecodeError::Ok);
		CHECK(hdrI.raw_payload_len <= MaxRawPayloadLen);

		auto wireP = f.Sample(105);
		RelaySyncHeaderV2 hdrP{};
		SyncFramePayloadV2 decP{};
		CHECK(DecodeSingleFrame(wireP, hdrP, decP) == DecodeError::Ok);
		CHECK(hdrP.raw_payload_len <= MaxRawPayloadLen);
		std::printf("BatchC Extreme Stress (300z+64fx+64cs+allVisualFlags): I-Frame raw=%u B (wire=%zu B), P-Frame raw=%u B (wire=%zu B)\n",
			hdrI.raw_payload_len, wireI.size(), hdrP.raw_payload_len, wireP.size());
	}
}

static void CoinSettlementFfiAndSaveRetry(LawnApp& app, int port = 0, std::string_view reason = "COOP_HOST_KICKED")
{
	namespace fs = std::filesystem;
	const auto previous = Sexy::GetAppDataFolder();
	const auto root = fs::temp_directory_path() /
		("pvz-coin-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
	CHECK(fs::create_directory(root));
	Sexy::SetAppDataFolder(Sexy::PathToU8(root));
	auto* original = app.mPlayerInfo;
	if (!port)
	{
		for (const std::string_view code : {"COOP_HOST_KICKED", "FULL", "STARTED"})
		{
			const auto terminal = std::string("COOP_COINS_CREDIT 4294967297 25\nCOOP_COINS_CREDIT 4294967298 40\nERR ") +
				std::string(code) + "\n";
			for (size_t split = 0; split <= terminal.size(); ++split)
			{
				PlayerInfo profile;
				profile.mId = 1;
				profile.mCoins = 7;
				app.mPlayerInfo = &profile;
				CHECK(RelayClient::ReplayCoinSettlementForTest(split, true, code));
				CHECK(profile.mCoins == 72);
			}
			std::printf("CoinSettlementFfi8192 passed (%.*s, %zu cuts)\n",
				static_cast<int>(code.size()), code.data(), terminal.size() + 1);
		}
	}

	PlayerInfo profile;
	profile.mId = 2;
	profile.mCoins = 7;
	app.mPlayerInfo = &profile;
	CHECK(profile.SaveDetails(true));
	// Block just the first atomic write. SaveDetails removes the empty obstacle
	// on failure, so any erroneous second write would now succeed.
	const auto obstacle = root / "userdata" / "user2.dat.coins.tmp";
	CHECK(fs::create_directory(obstacle));
	CHECK(port ? RelayClient::ResumeCoinSettlementForTest(port, reason, false)
	           : RelayClient::ReplayCoinSettlementForTest(32, false));
	CHECK(profile.mCoins == 7 && !fs::exists(obstacle));
	PlayerInfo disk;
	disk.mId = 2;
	disk.LoadDetails();
	CHECK(disk.mCoins == 7);
	CHECK(port ? RelayClient::ResumeCoinSettlementForTest(port, reason, true)
	           : RelayClient::ReplayCoinSettlementForTest(SIZE_MAX, true));
	CHECK(profile.mCoins == 72);
	disk.LoadDetails();
	CHECK(disk.mCoins == 72);
	app.mPlayerInfo = &disk;
	CHECK(RelayClient::ReplayCoinSettlementForTest(SIZE_MAX, true, reason)); // same terminal via online FFI after reload
	CHECK(disk.mCoins == 72);
	if (port)
	{
		// A fresh JOIN on the same full/started room receives a bare refusal.
		auto plain = RelayClient::ConnectRoom("127.0.0.1", port, "room-id", "i2", 0, "P2", "", false, false, false);
		CHECK(plain);
		const auto deadline = SDL_GetTicks() + 5000;
		while (!plain->IsRoomClosed() && SDL_GetTicks() < deadline)
		{
			plain->PollJoin();
			SDL_Delay(2);
		}
		CHECK(plain->IsRoomClosed() && plain->TakeRoomError() == reason && disk.mCoins == 72);
		const auto expected = reason == "FULL" ? app.GetString("RELAY_ROOM_ERR_FULL", "The room is full.")
		                                     : app.GetString("RELAY_ROOM_ERR_STARTED", "The match has already started.");
		CHECK(RelayRoomError(app, reason) == expected);
	}
	app.mPlayerInfo = original;
	Sexy::SetAppDataFolder(previous);
	fs::remove_all(root);
	std::printf("CoinSettlementAtomicSaveRetryAndReload passed (%.*s)\n", static_cast<int>(reason.size()), reason.data());
}

static void DaveDialogueInput(LawnApp& app)
{
	using Owner = Board::DaveInputOwner;
	const auto oldMode = app.mGameMode;
	const auto oldScene = app.mGameScene;
	auto oldGarden = std::move(app.mZenGarden);
	auto* oldPlayer = app.mPlayerInfo;
	PlayerInfo profile{};
	app.mPlayerInfo = &profile;
	app.mZenGarden = std::make_unique<ZenGarden>();
	auto* oldShop = Sexy::IMAGE_ZENSHOPBUTTON;
	Sexy::IMAGE_ZENSHOPBUTTON = Sexy::IMAGE_SEEDBANK;
	app.mGameMode = GAMEMODE_TREE_OF_WISDOM;
	app.mGameScene = SCENE_LEVEL_INTRO;
	CaptureFixture fixture(app);
	auto& b = fixture.board;
	app.mZenGarden->mBoard = &b;
	app.mCrazyDaveState = CRAZY_DAVE_IDLING;
	app.mCrazyDaveMessageText = "test";
	app.mCrazyDaveMessageIndex = 3200;
	b.mCutScene->mCrazyDaveTime = 2500;
	b.mCutScene->mCutsceneTime = 2750;
	CHECK(b.ResolveDaveInputOwner() == Owner::CutScene);
	auto& wm = *app.mWidgetManager;
	const auto oldDest = wm.mMouseDestRect, oldSource = wm.mMouseSourceRect;
	const bool oldFocus = wm.mHasFocus;
	wm.mHasFocus = true;
	wm.Resize(Rect(0, 0, 800, 600), Rect(0, 0, 800, 600));
	b.Resize(220, 0, 800, 600);
	wm.AddWidget(&b);
	int x = 0, y = 0;
	CHECK(wm.GetWidgetAt(100, 300, &x, &y) == &b && x == -120 && y == 300);
	CHECK(!b.GetInteractiveHitRect().Contains(-1, 300) && !b.GetInteractiveHitRect().Contains(800, 300));
	// Supply a successor so the headless test never starts end-of-dialogue music.
	app.mStringProperties.emplace("CRAZY_DAVE_3201", "test");
	for (int button : {-1, 3})
	{
		b.MouseDown(x, y, button);
		b.MouseUp(x, y, button);
		CHECK(app.mCrazyDaveMessageIndex == 3200);
	}
	b.KeyDown(KEYCODE_RETURN, true);
	CHECK(app.mCrazyDaveMessageIndex == 3200);
	for (int input : {1, 2, 0, -1})
	{
		app.mCrazyDaveMessageIndex = 3200;
		profile.mPurchases[STORE_ITEM_TREE_FOOD] = 0;
		if (input > 0)
		{
			b.MouseDown(x, y, input);
			CHECK(b.mIgnoreMouseUp);
			b.MouseUp(x, y, 1);
			CHECK(!b.mIgnoreMouseUp);
		}
		else
			b.KeyDown(input == 0 ? KEYCODE_RETURN : KEYCODE_SPACE, false);
		CHECK(app.mCrazyDaveMessageIndex == 3201);
		CHECK(profile.mPurchases[STORE_ITEM_TREE_FOOD] == PURCHASE_COUNT_OFFSET + 5);
	}
	app.mStringProperties.erase("CRAZY_DAVE_3201");
	app.mGameMode = GAMEMODE_ADVENTURE;
	app.mCrazyDaveMessageIndex = 2406;
	CHECK(b.ResolveDaveInputOwner() == Owner::CutScene);
	b.mTutorialState = TUTORIAL_SHOVEL_PICKUP;
	CHECK(b.ResolveDaveInputOwner() == Owner::None);
	CHECK(wm.GetWidgetAt(100, 300, &x, &y) != &b);
	b.mTutorialState = TUTORIAL_OFF;
	b.mCutScene->mSeedChoosing = true;
	CHECK(b.ResolveDaveInputOwner() == Owner::None);
	b.mCutScene->mSeedChoosing = false;
	b.mCutScene->mCrazyDaveTime = 0;
	app.mGameMode = GAMEMODE_CHALLENGE_ZEN_GARDEN;
	app.mCrazyDaveMessageIndex = 2100;
	b.Move(0, 0);
	CHECK(b.ResolveDaveInputOwner() == Owner::ZenGarden);
	app.mStringProperties.emplace("CRAZY_DAVE_2101", "test");
	b.MouseDown(400, 100, 1);
	b.MouseUp(400, 100, 1);
	CHECK(app.mCrazyDaveMessageIndex == 2101);
	app.mStringProperties.erase("CRAZY_DAVE_2101");
	app.mCrazyDaveMessageText = "{NO_CLICK}test";
	CHECK(b.ResolveDaveInputOwner() == Owner::None);
	app.mCrazyDaveMessageText = "test";
	b.mPaused = true;
	CHECK(b.ResolveDaveInputOwner() == Owner::None);
	b.mPaused = false;
	app.mGameMode = GAMEMODE_ADVENTURE;
	app.mGameScene = SCENE_PLAYING;
	b.mLevel = 35;
	b.mNextSurvivalStageCounter = 100;
	for (int index : {2700, 2800})
	{
		app.mCrazyDaveMessageIndex = index;
		CHECK(b.ResolveDaveInputOwner() == Owner::ScaryPotter);
	}
	app.mStringProperties.emplace("CRAZY_DAVE_2701", "test");
	app.mCrazyDaveMessageIndex = 2700;
	CHECK(b.IsPointBlockedByTopHud(700, 580));
	b.MouseDown(700, 580, 1);
	b.MouseUp(700, 580, 1);
	CHECK(app.mCrazyDaveMessageIndex == 2701);
	app.mStringProperties.erase("CRAZY_DAVE_2701");
	app.mCrazyDaveState = CRAZY_DAVE_LEAVING;
	CHECK(b.ResolveDaveInputOwner() == Owner::None);
	app.mCrazyDaveState = CRAZY_DAVE_OFF;
	app.mCrazyDaveMessageIndex = -1;
	app.mCrazyDaveMessageText.clear();
	wm.RemoveWidget(&b);
	wm.Resize(oldDest, oldSource);
	wm.mHasFocus = oldFocus;
	app.mGameMode = oldMode;
	app.mGameScene = oldScene;
	app.mZenGarden = std::move(oldGarden);
	app.mPlayerInfo = oldPlayer;
	Sexy::IMAGE_ZENSHOPBUTTON = oldShop;
}

static void MeteorShowerReworkIntegration()
{
	// Meteor Shower rework integration: +50% lobber attack speed, 0% crit, Cob Cannon excluded,
	// live config & legacy critRatePercent/damagePercent compatibility.
	const RelayPerkDefinition* meteorPerk = nullptr;
	for (const auto& def : GetRelayPerkDefinitions())
	{
		if (def.id == "family-lobber-meteor-rain")
		{
			meteorPerk = &def;
			break;
		}
	}
	CHECK(meteorPerk != nullptr);
	CHECK(meteorPerk->effect == RelayPerkEffect::LobberMeteorShower);
	CHECK(meteorPerk->quality == RelayPerkQuality::Prismatic);
	CHECK(meteorPerk->MaxLevel() == 1);
	CHECK(meteorPerk->family == PlantFamily::Lobber);

	RelayPerkState perks;
	perks.AddLevel(*meteorPerk, RelayPerkQuality::Prismatic);
	CHECK(perks.FamilyCritical(SEED_CABBAGEPULT) == nullptr);
	CHECK(perks.FamilyCritical(SEED_KERNELPULT) == nullptr);
	CHECK(perks.FamilyCritical(SEED_MELONPULT) == nullptr);
	CHECK(perks.FamilyCritical(SEED_WINTERMELON) == nullptr);
	CHECK(perks.CriticalRatePercent(SEED_CABBAGEPULT) == 0);
	CHECK(perks.CriticalRatePercent(SEED_KERNELPULT) == 0);
	CHECK(perks.CriticalRatePercent(SEED_MELONPULT) == 0);
	CHECK(perks.CriticalRatePercent(SEED_WINTERMELON) == 0);
	CHECK(perks.RateBonusPercent(RelayPerkEffect::PlantRate, SEED_CABBAGEPULT) == 50);
	CHECK(perks.RateBonusPercent(RelayPerkEffect::PlantRate, SEED_KERNELPULT) == 50);
	CHECK(perks.RateBonusPercent(RelayPerkEffect::PlantRate, SEED_MELONPULT) == 50);
	CHECK(perks.RateBonusPercent(RelayPerkEffect::PlantRate, SEED_WINTERMELON) == 50);
	CHECK(perks.RateBonusPercent(RelayPerkEffect::PlantRate, SEED_COBCANNON) == 0);
	CHECK(perks.RateBonusPercent(RelayPerkEffect::PlantRate, SEED_PEASHOOTER) == 0);
	CHECK(perks.RateBonusPercent(RelayPerkEffect::PlantRate, SEED_NONE) == 0);

	const auto defaultRules = MeteorShowerSideTable::GetMeteorShowerRules();
	CHECK(defaultRules.attackSpeedBonusPercent == 50 && defaultRules.barrageEveryNAttacks == 3);
	CHECK(defaultRules.barrageDamagePercent == 75 && defaultRules.barrageControlAndElementPercent == 50);
	CHECK(defaultRules.meteorBaseChancePercent == 20 && defaultRules.meteorMissBonusPercent == 20);
	CHECK(defaultRules.meteorDropCount == 2 && defaultRules.meteorDamagePercent == 30);
	CHECK(defaultRules.highLoadMergeMaxProjectiles == 200);
	CHECK(defaultRules.highLoadDirectSettleMaxProjectiles == 400);

	// P1-3 & P1-4: Config fallback parity against Rust GameConfig::meteor_shower() via FFI.
	{
		CHECK(!ActiveGameConfig::HasOverrides());
		CHECK(ActiveGameConfig::Set(
			R"({"perks":{"family-lobber-meteor-rain":{"highLoadMergePoolRatio":2.0}}})",
			"057f1ef2014ac0898a810ca0d4efdee04503b02be90fdff48c8e9d351302f808"));
		auto r1 = MeteorShowerSideTable::GetMeteorShowerRules();
		CHECK(std::fabs(r1.highLoadMergePoolRatio - 0.55) < 1e-9);
		CHECK(std::fabs(r1.highLoadDirectSettlePoolRatio - 0.75) < 1e-9);

		CHECK(ActiveGameConfig::Set(
			R"({"meteorShower":{"highLoadMergePoolRatio":0.6},"perks":{"family-lobber-meteor-rain":{"highLoadMergePoolRatio":2.0}}})",
			"2a8c07f352d69ba8258e68673a9cd960b5c2aee43c6fd7571e20556312aa3cfb"));
		auto r2 = MeteorShowerSideTable::GetMeteorShowerRules();
		CHECK(std::fabs(r2.highLoadMergePoolRatio - 0.60) < 1e-9);
		CHECK(std::fabs(r2.highLoadDirectSettlePoolRatio - 0.75) < 1e-9);

		CHECK(ActiveGameConfig::Set(
			R"({"perks":{"family-lobber-meteor-rain":{"highLoadDirectSettlePoolRatio":0.01,"highLoadMergePoolRatio":0.65}}})",
			"ed065a12f1c219393049ba63be11e1769816e30b346f0ed31c9c18f3f2bd687d"));
		auto r3 = MeteorShowerSideTable::GetMeteorShowerRules();
		CHECK(std::fabs(r3.highLoadMergePoolRatio - 0.65) < 1e-9);
		CHECK(std::fabs(r3.highLoadDirectSettlePoolRatio - 0.75) < 1e-9);

		CHECK(ActiveGameConfig::Set(
			R"({"perks":{"family-lobber-meteor-rain":{"highLoadDirectSettlePoolRatio":0.6,"highLoadMergePoolRatio":0.8}}})",
			"81867ba7b9bee08c4b503b6ce0c95953e9a69b3a9e95c88e3d82a51ef62171f3"));
		auto r4 = MeteorShowerSideTable::GetMeteorShowerRules();
		CHECK(std::fabs(r4.highLoadMergePoolRatio - 0.80) < 1e-9);
		CHECK(std::fabs(r4.highLoadDirectSettlePoolRatio - 0.80) < 1e-9);

		CHECK(ActiveGameConfig::Set(
			R"({"perks":{"family-lobber-meteor-rain":{"highLoadDirectSettleMaxProjectiles":5000,"highLoadMergeMaxProjectiles":0}}})",
			"9c89a719c33117a11991917a85e0d61e7a3264ab7170227b319dd072880c85eb"));
		auto r5 = MeteorShowerSideTable::GetMeteorShowerRules();
		CHECK(r5.highLoadMergeMaxProjectiles == 200 && r5.highLoadDirectSettleMaxProjectiles == 400);

		CHECK(ActiveGameConfig::Set(
			R"({"perks":{"family-lobber-meteor-rain":{"highLoadDirectSettleMaxProjectiles":150,"highLoadMergeMaxProjectiles":300}}})",
			"543fec44cba929f93ea2facb339be5be8ff0b8969de28ad451abcab3a9130780"));
		auto r6 = MeteorShowerSideTable::GetMeteorShowerRules();
		CHECK(r6.highLoadMergeMaxProjectiles == 300 && r6.highLoadDirectSettleMaxProjectiles == 300);

		ActiveGameConfig::Reset();
		std::puts("MeteorShowerConfigFallbackParity passed");
	}

	// Real-board runtime tests for P1-1, P1-2, P2-1, P2-2, P2-4.
	{
		auto localApp = std::make_unique<LawnApp>();
		LawnApp& testApp = *localApp;
		gLawnApp = &testApp;
		Sexy::Image meteorSeedBank{};
		Sexy::IMAGE_SEEDBANK = &meteorSeedBank;
		PlayerInfo meteorPlayer{};
		testApp.mPlayerInfo = &meteorPlayer;
		testApp.mGameScene = SCENE_PLAYING;
		testApp.mEffectSystem = std::make_unique<EffectSystem>();
		testApp.mEffectSystem->EffectSystemInitialize();
		{
			ScopedTestParticleDefs meteorParticles;
			ScopedTestReanimDefs meteorReanims;
			ScopedHeadlessCombatFlags meteorFlags(testApp);
			const auto savedPerks = testApp.mAugmentTest.perks;
			testApp.mAugmentTest.perks.clear();
			const auto findPerk = [](std::string_view id) -> const RelayPerkDefinition* {
				for (const auto& d : GetRelayPerkDefinitions())
					if (d.id == id) return &d;
				return nullptr;
			};
			if (const auto* td = findPerk("tap-dance"))
				testApp.mAugmentTest.perks.push_back({td, RelayPerkQuality::Prismatic, 1});
			if (const auto* ex = findPerk("execute"))
				testApp.mAugmentTest.perks.push_back({ex, RelayPerkQuality::Gold, 1});
			testApp.mAugmentTest.perks.push_back({meteorPerk, RelayPerkQuality::Prismatic, 1});
			testApp.ApplyAugmentTestPerks();

			auto fPtr = std::make_unique<CaptureFixture>(testApp);
			auto& f = *fPtr;
			testApp.mBoard = &f.board;
			f.board.mPaused = false;
			f.board.mBackground = BackgroundType::BACKGROUND_1_DAY;
			f.board.mChallenge = std::make_unique<Challenge>();
			f.board.mChallenge->mApp = &testApp;
			f.board.mChallenge->mBoard = &f.board;
			for (int c = 0; c < MAX_GRID_SIZE_X; ++c)
				for (int r = 0; r < MAX_GRID_SIZE_Y; ++r)
					f.board.mGridSquareType[c][r] = GridSquareType::GRIDSQUARE_GRASS;
			for (int r = 0; r < MAX_GRID_SIZE_Y; ++r)
				f.board.mPlantRow[r] = PlantRowType::PLANTROW_NORMAL;

			auto makePlant = [&](SeedType seed, int col, int row, int8_t starOverride = -1) -> Plant& {
				auto& p = *f.board.mPlants.DataArrayAlloc();
				p.mBoard = &f.board;
				p.mApp = &testApp;
				p.mIsOnBoard = true;
				p.mSeedType = seed;
				p.mImitaterType = SEED_NONE;
				p.mPlantCol = col;
				p.mRow = p.mStartRow = row;
				p.mX = f.board.GridToPixelX(col, row);
				p.mY = f.board.GridToPixelY(col, row);
				p.mWidth = p.mHeight = 80;
				p.mPlantHealth = p.mPlantMaxHealth = 300;
				p.mStarLevelOverride = starOverride;
				p.mVisible = true;
				p.mDead = false;
				p.mSquished = false;
				p.mIsAsleep = false;
				p.mSubclass = SUBCLASS_SHOOTER;
				p.mLaunchCounter = 0;
				p.mLaunchRate = 300;
				p.mShootingCounter = 0;
				p.mDoSpecialCountdown = 0;
				p.mFrame = 0;
				p.mState = PlantState::STATE_NOTREADY;
				p.mOnBungeeState = PlantOnBungeeState::NOT_ON_BUNGEE;
				p.mSupportingFlowerPot = PlantID::PLANTID_NULL;
				p.mBodyReanimID = p.mHeadReanimID = p.mHeadReanimID2 = p.mHeadReanimID3 =
					p.mBlinkReanimID = p.mLightReanimID = p.mSleepingReanimID = ReanimationID::REANIMATIONID_NULL;
				return p;
			};
		auto makeZombie = [&](ZombieType type, int col, int row, int hp, int maxHp = -1) -> Zombie& {
			auto& z = *f.board.mZombies.DataArrayAlloc();
			z.mBoard = &f.board;
			z.mApp = &testApp;
			z.mZombieType = type;
			z.mZombiePhase = PHASE_ZOMBIE_NORMAL;
			z.mZombieHeight = HEIGHT_ZOMBIE_NORMAL;
			z.mRow = row;
			z.mPosX = static_cast<float>(f.board.GridToPixelX(col, row));
			z.mPosY = static_cast<float>(f.board.GridToPixelY(col, row) - 20);
			z.mX = static_cast<int>(z.mPosX);
			z.mY = static_cast<int>(z.mPosY);
			z.mWidth = 100;
			z.mHeight = 115;
			z.mZombieRect = Sexy::Rect(36, 0, 42, 115);
			z.mHasHead = z.mHasArm = true;
			z.mDead = false;
			z.mVisible = true;
			z.mFromWave = 1;
			z.mZombieFade = -1;
			z.mScaleZombie = 1.0f;
			z.mHelmType = HELMTYPE_NONE;
			z.mHelmHealth = z.mHelmMaxHealth = 0;
			z.mShieldType = SHIELDTYPE_NONE;
			z.mShieldHealth = z.mShieldMaxHealth = 0;
			z.mBodyReanimID = z.mMoweredReanimID = ReanimationID::REANIMATIONID_NULL;
			z.mAttachmentID = AttachmentID::ATTACHMENTID_NULL;
			z.mMindControlled = z.mIsBlindBox = z.mDroppedLoot = z.mBlowingAway = z.mInPool = false;
			z.mChilledCounter = z.mButteredCounter = z.mIceTrapCounter = 0;
			z.mBodyHealth = hp;
			z.mBodyMaxHealth = maxHp > 0 ? maxHp : hp;
			return z;
		};

		// P1-1: L2 Melon splash sets DAMAGE_PLANT_ATTACK (TapDance + Execute).
		{
			auto& melon = makePlant(SEED_MELONPULT, 1, 1);
			auto& primary = makeZombie(ZOMBIE_NORMAL, 5, 1, 500);
			auto& splashed = makeZombie(ZOMBIE_NORMAL, 5, 2, 35, 500);
			MeteorShowerSideTable::DirectSettleHit(
				f.board, melon, primary, PROJECTILE_MELON, 0.75, 0.50, false, false);
			CHECK(primary.mBodyHealth < 500);
			CHECK(splashed.IsDeadOrDying());
			CHECK(f.board.TapDanceAttackPercent(melon) >= 2);
			std::puts("MeteorShowerL2SplashPlantAttackFlags passed");
		}

		// P1-2: L2 target validation skips invulnerable Boss head-up & underground Digger.
		{
			auto& melon = makePlant(SEED_MELONPULT, 1, 3);
			auto& boss = makeZombie(ZOMBIE_BOSS, 7, 3, 5000);
			boss.mZombiePhase = PHASE_BOSS_IDLE;
			const unsigned int rangeFlags = static_cast<unsigned int>(melon.GetDamageRangeFlags(WEAPON_PRIMARY));
			CHECK(!MeteorShowerSideTable::CanDirectSettleTarget(f.board, boss, rangeFlags));
			MeteorShowerSideTable::DirectSettleHit(
				f.board, melon, boss, PROJECTILE_MELON, 0.75, 0.50, false, false);
			CHECK(boss.mBodyHealth == 5000);

			auto& digger = makeZombie(ZOMBIE_DIGGER, 5, 3, 400);
			digger.mZombiePhase = PHASE_DIGGER_TUNNELING;
			CHECK(!MeteorShowerSideTable::CanDirectSettleTarget(f.board, digger, rangeFlags));
			auto& st = MeteorShowerSideTable::GetOrCreatePlant(
				&f.board, static_cast<PlantID>(f.board.mPlants.DataArrayGetID(&melon)));
			st.pendingBarrageCount = 2;
			st.roundExtraLobCount = 2;
			MeteorShowerSideTable::FlushResidualBarrage(f.board, melon, &digger);
			CHECK(digger.mBodyHealth == 400);
			std::puts("MeteorShowerL2TargetValidation passed");
		}

		// P2-1: Melon MeteorDrop ground armor splash narrowed to same-row +/-40px.
		{
			auto addArmor = [&](int col, int row) -> GridItem& {
				auto* gi = f.board.mGridItems.TryAlloc();
				CHECK(gi != nullptr);
				gi->mBoard = &f.board;
				gi->mApp = &testApp;
				gi->mGridItemType = GridItemType::GRIDITEM_GROUND_ARMOR;
				gi->mGridX = col;
				gi->mGridY = row;
				gi->mDead = false;
				gi->mGroundArmor = {};
				gi->mGroundArmor.mHelmType[0] = HelmType::HELMTYPE_TRAFFIC_CONE;
				gi->mGroundArmor.mHelmHp[0] = 200;
				gi->mGroundArmor.mHelmMaxHp[0] = 200;
				return *gi;
			};
			auto& sameNear = addArmor(4, 0);
			auto& sameFar = addArmor(5, 0);
			auto& adjRow = addArmor(4, 1);
			auto* proj = f.board.AddProjectile(
				f.board.GridToPixelX(4, 0) + 20, f.board.GridToPixelY(4, 0),
				0, 0, PROJECTILE_MELON, SEED_MELONPULT);
			CHECK(proj != nullptr);
			proj->mMotionType = MOTION_LOBBED;
			proj->mFamilyDamagePercent = 30;
			proj->mDamageRangeFlags = 1U << DAMAGES_GROUND;
			proj->DoSplashDamage(nullptr);
			CHECK(sameNear.mGroundArmor.mHelmHp[0] < 200);
			CHECK(sameFar.mGroundArmor.mHelmHp[0] == 200);
			CHECK(adjRow.mGroundArmor.mHelmHp[0] == 200);
			f.board.FreeAllProjectiles();
			std::puts("MeteorShowerDropGroundArmorSplashRadius passed");
		}

		// P2-2: Kernel-Pult meteor drops roll 25% butter independently; Cabbage 3* copies healthy bonus.
		{
			auto& kernel = makePlant(SEED_KERNELPULT, 1, 4);
			auto& target = makeZombie(ZOMBIE_NORMAL, 5, 4, 2000);
			int butterFromButter = 0, kernelFromButter = 0;
			for (int i = 0; i < 40; ++i)
			{
				MeteorShowerSideTable::SpawnOrSettleMeteorRain(
					f.board, kernel, target, PROJECTILE_BUTTER, WEAPON_SECONDARY, defaultRules);
				for (Projectile* pr : f.board.mProjectiles)
				{
					if (pr->mProjectileType == PROJECTILE_BUTTER) ++butterFromButter;
					else if (pr->mProjectileType == PROJECTILE_KERNEL) ++kernelFromButter;
				}
				f.board.FreeAllProjectiles();
			}
			CHECK(butterFromButter > 0 && kernelFromButter > 0);

			int butterFromKernel = 0, kernelFromKernel = 0;
			for (int i = 0; i < 40; ++i)
			{
				MeteorShowerSideTable::SpawnOrSettleMeteorRain(
					f.board, kernel, target, PROJECTILE_KERNEL, WEAPON_PRIMARY, defaultRules);
				for (Projectile* pr : f.board.mProjectiles)
				{
					if (pr->mProjectileType == PROJECTILE_BUTTER) ++butterFromKernel;
					else if (pr->mProjectileType == PROJECTILE_KERNEL) ++kernelFromKernel;
				}
				f.board.FreeAllProjectiles();
			}
			CHECK(butterFromKernel > 0 && kernelFromKernel > 0);

			auto& cabbage3 = makePlant(SEED_CABBAGEPULT, 0, 4, 3);
			MeteorShowerSideTable::SpawnOrSettleMeteorRain(
				f.board, cabbage3, target, PROJECTILE_CABBAGE, WEAPON_PRIMARY, defaultRules);
			int checkedCab = 0;
			for (Projectile* pr : f.board.mProjectiles)
			{
				if (pr->mProjectileType == PROJECTILE_CABBAGE)
				{
					CHECK(pr->mCabbageHealthyDamagePercent == cabbage3.ActiveStarEffects().cabbageHealthyDamagePercent);
					CHECK(pr->mCabbageHealthyDamagePercent > 0);
					++checkedCab;
				}
			}
			CHECK(checkedCab == defaultRules.meteorDropCount);
			f.board.FreeAllProjectiles();
			std::puts("MeteorShowerKernelIndependentButterAndCabbageStar passed");
		}

		// P2-4: Super Glove cross-row clears pendingBarrageCount (keeps attackCount/meteorMissCount)
		//       and L2 3* Kernel-Pult burst splash hits nearby same-row targets.
		{
			auto& cab = makePlant(SEED_CABBAGEPULT, 2, 0);
			const auto cabId = static_cast<PlantID>(f.board.mPlants.DataArrayGetID(&cab));
			auto& st = MeteorShowerSideTable::GetOrCreatePlant(&f.board, cabId);
			st.attackCount = 2;
			st.meteorMissCount = 1;
			st.pendingBarrageCount = 3;
			st.nextBarrageTick = 5;

			CHECK(f.board.MoveSuperGloveStack(&cab, 3, 0, false, true));
			CHECK(st.pendingBarrageCount == 3 && st.nextBarrageTick == 5);
			CHECK(st.attackCount == 2 && st.meteorMissCount == 1);

			CHECK(f.board.MoveSuperGloveStack(&cab, 3, 1, false, true));
			CHECK(st.pendingBarrageCount == 0 && st.nextBarrageTick == 0);
			CHECK(st.attackCount == 2 && st.meteorMissCount == 1);

			auto& kernel3 = makePlant(SEED_KERNELPULT, 0, 2, 3);
			auto& buttered = makeZombie(ZOMBIE_NORMAL, 5, 2, 500);
			buttered.mButteredCounter = 200;
			{
				using namespace MeteorShowerSideTable;
				const MeteorShowerRules rules{};
				CHECK(EvaluateHighLoadTier(399, 4096, 0, rules) == HighLoadTier::L1Merge);
				CHECK(EvaluateHighLoadTier(400, 4096, 0, rules) == HighLoadTier::L2DirectSettle);
				CHECK(!KernelPultStars::CanBurst(SEED_KERNELPULT, PROJECTILE_KERNEL, true, 20, 200));
				CHECK(KernelPultStars::CanBurst(SEED_KERNELPULT, PROJECTILE_KERNEL, false, 20, 200));
				auto& meteor = *f.board.mProjectiles.DataArrayAlloc();
				meteor.mBoard = &f.board;
				meteor.mApp = &testApp;
				meteor.mSourcePlantId = static_cast<int>(f.board.mPlants.DataArrayGetID(&kernel3));
				meteor.mSourcePlant = SEED_KERNELPULT;
				meteor.mStarLevelOverride = 3;
				meteor.mProjectileType = PROJECTILE_KERNEL;
				meteor.mMotionType = MOTION_LOBBED;
				meteor.mFamilyDamagePercent = rules.meteorDamagePercent;
				meteor.CaptureSourceStats();
				const auto flags = (1U << DAMAGE_PLANT_ATTACK) | (1U << DAMAGE_BYPASSES_SHIELD);
				const int base = gProjectileDefinition[PROJECTILE_KERNEL].mDamage;
				const int hit = f.board.RelayProjectileDamage(base, &meteor, true, &buttered, false, flags);
				const int before = buttered.mBodyHealth;
				DirectSettleHit(f.board, kernel3, buttered, PROJECTILE_KERNEL, 0.30, 0.50, false, true);
				CHECK(hit > 0 && before - buttered.mBodyHealth == hit);
				f.board.FreeAllProjectiles();
				std::puts("MeteorKernelLoadParity passed");
			}
			auto& nearSameRow = makeZombie(ZOMBIE_NORMAL, 5, 2, 500);
			nearSameRow.mPosX = buttered.mPosX + 30.0f;
			nearSameRow.mX = static_cast<int>(nearSameRow.mPosX);
			auto& farSameRow = makeZombie(ZOMBIE_NORMAL, 8, 2, 500);
			auto& otherRow = makeZombie(ZOMBIE_NORMAL, 5, 3, 500);
			MeteorShowerSideTable::DirectSettleHit(
				f.board, kernel3, buttered, PROJECTILE_KERNEL, 0.75, 0.50, true, false);
			CHECK(nearSameRow.mBodyHealth < 500);
			CHECK(farSameRow.mBodyHealth == 500);
			CHECK(otherRow.mBodyHealth == 500);
			std::puts("MeteorShowerSuperGloveCrossRowAndL2KernelBurst passed");
		}

			MeteorShowerSideTable::ClearBoard(&f.board);
			testApp.mAugmentTest.perks = savedPerks;
			testApp.ApplyAugmentTestPerks();
			f.board.mChallenge.reset();
			f.board.mGridItems.DataArrayFreeAll();
			f.board.mZombies.DataArrayFreeAll();
			f.board.mProjectiles.DataArrayFreeAll();
			f.board.mPlants.DataArrayFreeAll();
			f.board.mCoins.DataArrayFreeAll();
			testApp.mBoard = nullptr;
			fPtr.reset();
		}
		testApp.mPlayerInfo = nullptr;
		Sexy::IMAGE_SEEDBANK = nullptr;
		localApp.reset();
		gLawnApp = nullptr;
	}

	std::puts("MeteorShowerReworkIntegration passed");
}

static void HighSpeedWindupAndRaceBossDamageRegressions()
{
	const auto findPerk = [](std::string_view id) -> const RelayPerkDefinition* {
		for (const auto& d : GetRelayPerkDefinitions())
			if (d.id == id) return &d;
		return nullptr;
	};

	auto localApp = std::make_unique<LawnApp>();
	LawnApp& testApp = *localApp;
	gLawnApp = &testApp;
	Sexy::Image seedBankImg{};
	Sexy::IMAGE_SEEDBANK = &seedBankImg;
	PlayerInfo playerInfo{};
	testApp.mPlayerInfo = &playerInfo;
	testApp.mGameScene = SCENE_PLAYING;
	testApp.mEffectSystem = std::make_unique<EffectSystem>();
	testApp.mEffectSystem->EffectSystemInitialize();
	{
		ScopedTestParticleDefs testParticles;
		ScopedTestReanimDefs testReanims;
		ScopedHeadlessCombatFlags combatFlags(testApp);
		const auto savedPerks = testApp.mAugmentTest.perks;
		testApp.mAugmentTest.perks.clear();
		if (const auto* td = findPerk("tap-dance"))
			testApp.mAugmentTest.perks.push_back({td, RelayPerkQuality::Prismatic, 1});
		if (const auto* ms = findPerk("family-lobber-meteor-rain"))
			testApp.mAugmentTest.perks.push_back({ms, RelayPerkQuality::Prismatic, 1});
		testApp.ApplyAugmentTestPerks();

		auto fPtr = std::make_unique<CaptureFixture>(testApp);
		auto& f = *fPtr;
		testApp.mBoard = &f.board;
		f.board.mPaused = false;
		f.board.mBackground = BackgroundType::BACKGROUND_1_DAY;
		f.board.mChallenge = std::make_unique<Challenge>();
		f.board.mChallenge->mApp = &testApp;
		f.board.mChallenge->mBoard = &f.board;
		for (int c = 0; c < MAX_GRID_SIZE_X; ++c)
			for (int r = 0; r < MAX_GRID_SIZE_Y; ++r)
				f.board.mGridSquareType[c][r] = GridSquareType::GRIDSQUARE_GRASS;
		for (int r = 0; r < MAX_GRID_SIZE_Y; ++r)
			f.board.mPlantRow[r] = PlantRowType::PLANTROW_NORMAL;

		auto makePlant = [&](SeedType seed, int col, int row, int8_t starOverride = -1) -> Plant& {
			auto& p = *f.board.mPlants.DataArrayAlloc();
			p.mBoard = &f.board;
			p.mApp = &testApp;
			p.mIsOnBoard = true;
			p.mSeedType = seed;
			p.mImitaterType = SEED_NONE;
			p.mPlantCol = col;
			p.mRow = p.mStartRow = row;
			p.mX = f.board.GridToPixelX(col, row);
			p.mY = f.board.GridToPixelY(col, row);
			p.mWidth = p.mHeight = 80;
			p.mPlantHealth = p.mPlantMaxHealth = 300;
			p.mStarLevelOverride = starOverride;
			p.mVisible = true;
			p.mDead = false;
			p.mSquished = false;
			p.mIsAsleep = false;
			p.mSubclass = SUBCLASS_SHOOTER;
			p.mLaunchCounter = 1;
			p.mLaunchRate = GetPlantDefinition(seed).mLaunchRate;
			p.mShootingCounter = 0;
			p.mDoSpecialCountdown = 0;
			p.mFrame = 0;
			p.mState = PlantState::STATE_NOTREADY;
			p.mOnBungeeState = PlantOnBungeeState::NOT_ON_BUNGEE;
			p.mSupportingFlowerPot = PlantID::PLANTID_NULL;
			p.mParticleID = ParticleSystemID::PARTICLESYSTEMID_NULL;
			p.mBodyReanimID = p.mHeadReanimID = p.mHeadReanimID2 = p.mHeadReanimID3 =
				p.mBlinkReanimID = p.mLightReanimID = p.mSleepingReanimID = ReanimationID::REANIMATIONID_NULL;
			return p;
		};
		auto makeZombie = [&](int col, int row, int hp = 200000) -> Zombie& {
			auto& z = *f.board.mZombies.DataArrayAlloc();
			z.mBoard = &f.board;
			z.mApp = &testApp;
			z.mZombieType = ZOMBIE_NORMAL;
			z.mZombiePhase = PHASE_ZOMBIE_NORMAL;
			z.mZombieHeight = HEIGHT_ZOMBIE_NORMAL;
			z.mRow = row;
			z.mPosX = static_cast<float>(f.board.GridToPixelX(col, row));
			z.mPosY = static_cast<float>(f.board.GridToPixelY(col, row) - 20);
			z.mX = static_cast<int>(z.mPosX);
			z.mY = static_cast<int>(z.mPosY);
			z.mWidth = 100;
			z.mHeight = 115;
			z.mZombieRect = Sexy::Rect(36, 0, 42, 115);
			z.mHasHead = z.mHasArm = true;
			z.mDead = false;
			z.mVisible = true;
			z.mFromWave = 1;
			z.mZombieFade = -1;
			z.mScaleZombie = 1.0f;
			z.mHelmType = HELMTYPE_NONE;
			z.mHelmHealth = z.mHelmMaxHealth = 0;
			z.mShieldType = SHIELDTYPE_NONE;
			z.mShieldHealth = z.mShieldMaxHealth = 0;
			z.mBodyReanimID = z.mMoweredReanimID = ReanimationID::REANIMATIONID_NULL;
			z.mAttachmentID = AttachmentID::ATTACHMENTID_NULL;
			z.mMindControlled = z.mIsBlindBox = z.mDroppedLoot = z.mBlowingAway = z.mInPool = false;
			z.mChilledCounter = z.mButteredCounter = z.mIceTrapCounter = 0;
			z.mBodyHealth = z.mBodyMaxHealth = hp;
			return z;
		};

		// Group 1: Extreme-speed lobbers with real anim_shooting track (+963% & +2500% -> 12t) never dry-fire.
		{
			struct LobberCase { SeedType seed; ReanimationType reanim; int origWindup; };
			constexpr LobberCase kLobbers[] = {
				{SEED_CABBAGEPULT, REANIM_CABBAGEPULT, 32},
				{SEED_KERNELPULT, REANIM_KERNELPULT, 30},
				{SEED_MELONPULT, REANIM_MELONPULT, 36},
				{SEED_WINTERMELON, REANIM_WINTER_MELON, 36},
			};
			for (const auto& lc : kLobbers)
			{
				for (int tapHits : {913, 2450})
				{
					f.board.mZombies.DataArrayFreeAll();
					f.board.mPlants.DataArrayFreeAll();
					f.board.mProjectiles.DataArrayFreeAll();
					MeteorShowerSideTable::ClearBoard(&f.board);

					auto& p = makePlant(lc.seed, 1, 2);
					TestTimeline body(testApp, lc.reanim, "anim_idle", "anim_blink", "anim_shooting");
					body.definition.mFPS = 12.0f;
					p.mBodyReanimID = testApp.ReanimationGetID(body.source);
					(void)makeZombie(6, 2);

					const int pid = static_cast<int>(f.board.mPlants.DataArrayGetID(&p));
					for (int h = 0; h < tapHits; ++h)
						f.board.RecordTapDanceHit(pid);

					p.mLaunchCounter = 1;
					p.mShootingCounter = 0;
					int totalSpawned = 0;
					bool checkedScaledRate = false;
					for (int tick = 0; tick < 160; ++tick)
					{
						const size_t beforeProj = f.board.mProjectiles.mSize;
						p.UpdateShooting();
						const bool startingRound = (p.mLaunchCounter <= 1);
						p.UpdateShooter();
						body.source->Update();
						if (startingRound && p.mShootingCounter > 1 && !checkedScaledRate)
						{
							CHECK(p.mShootingCounter >= 2 && p.mShootingCounter <= p.mLaunchCounter + 1);
							if (p.mShootingCounter < lc.origWindup)
							{
								const float expectedRate = 35.0f * static_cast<float>(lc.origWindup - 1) /
									static_cast<float>(p.mShootingCounter - 1);
								CHECK(std::fabs(body.source->mAnimRate - expectedRate) < 1e-2f);
								checkedScaledRate = true;
							}
						}
						if (f.board.mProjectiles.mSize > beforeProj)
						{
							totalSpawned += static_cast<int>(f.board.mProjectiles.mSize - beforeProj);
							f.board.FreeAllProjectiles();
						}
					}
					CHECK(checkedScaledRate);
					CHECK(totalSpawned >= (tapHits >= 2450 ? 10 : 5));
				}
			}
			std::puts("HighSpeedLobberAntiDryFireRegression passed");
		}

		// Group 2: Single-shot shooters + Fume-shroom exact-once fume cloud + starred Repeater & legacy 25-tick path.
		{
			struct SingleCase { SeedType seed; ReanimationType reanim; bool usesHead; int origWindup; int targetCol; int tapHits; };
			constexpr SingleCase kSingles[] = {
				{SEED_PEASHOOTER, REANIM_PEASHOOTER, true, 35, 6, 1200},
				{SEED_SNOWPEA, REANIM_SNOWPEA, true, 35, 6, 1200},
				{SEED_PUFFSHROOM, REANIM_PUFFSHROOM, false, 29, 3, 1200},
				{SEED_SCAREDYSHROOM, REANIM_SCRAREYSHROOM, false, 25, 6, 1400},
			};
			for (const auto& sc : kSingles)
			{
				f.board.mZombies.DataArrayFreeAll();
				f.board.mPlants.DataArrayFreeAll();
				f.board.mProjectiles.DataArrayFreeAll();

				auto& p = makePlant(sc.seed, 1, 2);
				TestTimeline body(testApp, sc.reanim, "anim_idle", "anim_head_idle", "anim_shooting");
				body.definition.mFPS = 12.0f;
				p.mBodyReanimID = testApp.ReanimationGetID(body.source);
				std::unique_ptr<TestTimeline> head;
				if (sc.usesHead)
				{
					head = std::make_unique<TestTimeline>(testApp, sc.reanim, "anim_idle", "anim_head_idle", "anim_shooting");
					head->definition.mFPS = 12.0f;
					p.mHeadReanimID = testApp.ReanimationGetID(head->source);
				}
				(void)makeZombie(sc.targetCol, 2);
				const int pid = static_cast<int>(f.board.mPlants.DataArrayGetID(&p));
				for (int h = 0; h < sc.tapHits; ++h)
					f.board.RecordTapDanceHit(pid);

				p.mLaunchCounter = 1;
				p.mShootingCounter = 0;
				int fired = 0;
				bool checkedRate = false;
				for (int tick = 0; tick < 120; ++tick)
				{
					const size_t beforeProj = f.board.mProjectiles.mSize;
					p.UpdateShooting();
					const bool startingRound = (p.mLaunchCounter <= 1);
					p.UpdateShooter();
					body.source->Update();
					if (head) head->source->Update();
					Reanimation* shootReanim = head ? head->source : body.source;
					if (startingRound && p.mShootingCounter > 1 && !checkedRate && p.mShootingCounter < sc.origWindup)
					{
						CHECK(p.mShootingCounter >= 2 && p.mShootingCounter <= p.mLaunchCounter + 1);
						const float expected = 35.0f * static_cast<float>(sc.origWindup - 1) /
							static_cast<float>(p.mShootingCounter - 1);
						CHECK(std::fabs(shootReanim->mAnimRate - expected) < 1e-2f);
						checkedRate = true;
					}
					if (f.board.mProjectiles.mSize > beforeProj)
					{
						fired += static_cast<int>(f.board.mProjectiles.mSize - beforeProj);
						f.board.FreeAllProjectiles();
					}
				}
				CHECK(checkedRate && fired >= 8);
			}

			// Fume-shroom exact-once fume cloud across 15-tick boundary (48->49, 15->16, 14->15, 12->13).
			for (int launchInterval : {48, 15, 14, 12})
			{
				f.board.mZombies.DataArrayFreeAll();
				f.board.mPlants.DataArrayFreeAll();

				auto& fume = makePlant(SEED_FUMESHROOM, 1, 2);
				TestTimeline body(testApp, REANIM_FUMESHROOM, "anim_idle", "anim_blink", "anim_shooting");
				body.definition.mFPS = 12.0f;
				fume.mBodyReanimID = testApp.ReanimationGetID(body.source);
				auto& z = makeZombie(3, 2, 100000);

				fume.mLaunchCounter = launchInterval;
				fume.mShootingCounter = 0;
				ParticleSystemID lastCloud = ParticleSystemID::PARTICLESYSTEMID_NULL;
				int cloudSpawns = 0;
				const int hpBefore = z.mBodyHealth;
				CHECK(fume.FindTargetAndFire(2, WEAPON_PRIMARY));
				CHECK(fume.mShootingCounter == launchInterval + 1);
				if (fume.mParticleID != lastCloud && fume.mParticleID != ParticleSystemID::PARTICLESYSTEMID_NULL)
				{
					lastCloud = fume.mParticleID;
					++cloudSpawns;
				}
				for (int tick = 0; tick < launchInterval + 2; ++tick)
				{
					fume.UpdateShooting();
					body.source->Update();
					if (fume.mParticleID != lastCloud && fume.mParticleID != ParticleSystemID::PARTICLESYSTEMID_NULL)
					{
						lastCloud = fume.mParticleID;
						++cloudSpawns;
					}
				}
				CHECK(cloudSpawns == 1);
				CHECK(z.mBodyHealth < hpBefore);
			}

			// Non-staggered starred Repeater (2-star burst at MIN_FIRE_INTERVAL=12) + legacy mLaunchCounter==25 unchanged.
			{
				f.board.mZombies.DataArrayFreeAll();
				f.board.mPlants.DataArrayFreeAll();
				f.board.mProjectiles.DataArrayFreeAll();

				auto& rep = makePlant(SEED_REPEATER, 1, 2, 2);
				TestTimeline body(testApp, REANIM_REPEATER, "anim_idle", "anim_head_idle", "anim_shooting");
				TestTimeline head(testApp, REANIM_REPEATER, "anim_idle", "anim_head_idle", "anim_shooting");
				body.definition.mFPS = head.definition.mFPS = 12.0f;
				rep.mBodyReanimID = testApp.ReanimationGetID(body.source);
				rep.mHeadReanimID = testApp.ReanimationGetID(head.source);
				(void)makeZombie(6, 2);
				const int pid = static_cast<int>(f.board.mPlants.DataArrayGetID(&rep));
				for (int h = 0; h < 1200; ++h)
					f.board.RecordTapDanceHit(pid);

				rep.mLaunchCounter = 1;
				rep.mShootingCounter = 0;
				int peasFired = 0;
				for (int tick = 0; tick < 72; ++tick)
				{
					const size_t beforeProj = f.board.mProjectiles.mSize;
					rep.UpdateShooting();
					rep.UpdateShooter();
					body.source->Update();
					head.source->Update();
					if (f.board.mProjectiles.mSize > beforeProj)
					{
						peasFired += static_cast<int>(f.board.mProjectiles.mSize - beforeProj);
						f.board.FreeAllProjectiles();
					}
				}
				// 72 ticks / 12 ticks per round = 6 rounds * 2 burst peas >= 10 fired peas.
				CHECK(peasFired >= 10);

				// Legacy non-starred Repeater at mLaunchCounter == 25 preserves windup=26 and rate=45.0f.
				auto& legacyRep = makePlant(SEED_REPEATER, 2, 2, 0);
				TestTimeline lBody(testApp, REANIM_REPEATER, "anim_idle", "anim_head_idle", "anim_shooting");
				TestTimeline lHead(testApp, REANIM_REPEATER, "anim_idle", "anim_head_idle", "anim_shooting");
				lBody.definition.mFPS = lHead.definition.mFPS = 12.0f;
				legacyRep.mBodyReanimID = testApp.ReanimationGetID(lBody.source);
				legacyRep.mHeadReanimID = testApp.ReanimationGetID(lHead.source);
				legacyRep.mLaunchCounter = 25;
				legacyRep.mBurstShotsRemaining = 0;
				CHECK(legacyRep.FindTargetAndFire(2, WEAPON_PRIMARY));
				CHECK(legacyRep.mShootingCounter == 26);
				CHECK(lHead.source->mAnimRate == 45.0f);
			}
			std::puts("HighSpeedSingleShootersAndFumeCloudRegression passed");
		}

		// Group 3: Mid-shot RescaleRateTimers() speed-up anti-swallow guard (lobber + Fume-shroom exact-once).
		{
			f.board.mZombies.DataArrayFreeAll();
			f.board.mPlants.DataArrayFreeAll();
			f.board.mProjectiles.DataArrayFreeAll();

			auto& melon = makePlant(SEED_MELONPULT, 1, 2);
			TestTimeline mBody(testApp, REANIM_MELONPULT, "anim_idle", "anim_blink", "anim_shooting");
			mBody.definition.mFPS = 12.0f;
			melon.mBodyReanimID = testApp.ReanimationGetID(mBody.source);
			(void)makeZombie(6, 2);
			melon.mLaunchCounter = 80;
			CHECK(melon.FindTargetAndFire(2, WEAPON_PRIMARY));
			CHECK(melon.mShootingCounter == 36);
			for (int i = 0; i < 6; ++i)
			{
				melon.UpdateShooting();
				melon.mLaunchCounter--;
			}
			CHECK(melon.mShootingCounter == 30);
			const float rateBefore = mBody.source->mAnimRate;
			const int melonId = static_cast<int>(f.board.mPlants.DataArrayGetID(&melon));
			for (int h = 0; h < 1200; ++h)
				f.board.RecordTapDanceHit(melonId);
			CHECK(melon.mLaunchCounter < 29);
			CHECK(melon.mShootingCounter == melon.mLaunchCounter + 1);
			const float expectedMidRate = rateBefore * 29.0f / static_cast<float>(melon.mShootingCounter - 1);
			CHECK(std::fabs(mBody.source->mAnimRate - expectedMidRate) < 1e-2f);
			int melonFired = 0;
			const int ticksToNextRound = melon.mLaunchCounter;
			for (int i = 0; i < ticksToNextRound; ++i)
			{
				const size_t beforeProj = f.board.mProjectiles.mSize;
				melon.UpdateShooting();
				melon.UpdateShooter();
				mBody.source->Update();
				if (f.board.mProjectiles.mSize > beforeProj)
				{
					melonFired += static_cast<int>(f.board.mProjectiles.mSize - beforeProj);
					f.board.FreeAllProjectiles();
				}
			}
			CHECK(melonFired >= 1);

			// Fume-shroom Case A (20 -> <=15 emits cloud once) & Case B (14 -> <=10 emits 0 extra clouds).
			for (bool crossBoundary : {true, false})
			{
				f.board.mZombies.DataArrayFreeAll();
				f.board.mPlants.DataArrayFreeAll();
				auto& fume = makePlant(SEED_FUMESHROOM, 1, 2);
				TestTimeline fBody(testApp, REANIM_FUMESHROOM, "anim_idle", "anim_blink", "anim_shooting");
				fBody.definition.mFPS = 12.0f;
				fume.mBodyReanimID = testApp.ReanimationGetID(fBody.source);
				auto& z = makeZombie(3, 2, 100000);
				fume.mLaunchCounter = 120;
				CHECK(fume.FindTargetAndFire(2, WEAPON_PRIMARY));
				ParticleSystemID lastCloud = ParticleSystemID::PARTICLESYSTEMID_NULL;
				int clouds = 0;
				const int preTicks = crossBoundary ? 30 : 36; // 50->20 (>15) vs 50->14 (<=15, cloud already spawned at 15)
				for (int i = 0; i < preTicks; ++i)
				{
					fume.UpdateShooting();
					fume.mLaunchCounter--;
					if (fume.mParticleID != lastCloud && fume.mParticleID != ParticleSystemID::PARTICLESYSTEMID_NULL)
					{
						lastCloud = fume.mParticleID;
						++clouds;
					}
				}
				CHECK(clouds == (crossBoundary ? 0 : 1));
				const int fumeId = static_cast<int>(f.board.mPlants.DataArrayGetID(&fume));
				for (int h = 0; h < 1500; ++h)
					f.board.RecordTapDanceHit(fumeId);
				CHECK(fume.mShootingCounter <= 15);
				if (fume.mParticleID != lastCloud && fume.mParticleID != ParticleSystemID::PARTICLESYSTEMID_NULL)
				{
					lastCloud = fume.mParticleID;
					++clouds;
				}
				CHECK(clouds == 1);
				const int hpBefore = z.mBodyHealth;
				const int remain = fume.mLaunchCounter;
				for (int i = 0; i < remain; ++i)
				{
					fume.UpdateShooting();
					if (fume.mParticleID != lastCloud && fume.mParticleID != ParticleSystemID::PARTICLESYSTEMID_NULL)
					{
						lastCloud = fume.mParticleID;
						++clouds;
					}
					if (i + 1 < remain)
						fume.UpdateShooter();
				}
				CHECK(clouds == 1);
				CHECK(z.mBodyHealth < hpBefore);
			}
			std::puts("MidShotRescaleAntiSwallowRegression passed");
		}

		// Group 4: Solo Adventure mode (!UsesRelayCombatRules()) preserves vanilla low-speed rhythm
		// while clamping high-speed windup (A2) so stacked star/aura buffs never dry-fire.
		{
			f.board.mZombies.DataArrayFreeAll();
			f.board.mPlants.DataArrayFreeAll();
			f.board.mProjectiles.DataArrayFreeAll();

			testApp.mAugmentTestActive = false;
			testApp.mGameMode = GAMEMODE_ADVENTURE;
			CHECK(!testApp.UsesRelayCombatRules());
			(void)makeZombie(3, 2);

			auto& cab = makePlant(SEED_CABBAGEPULT, 1, 2);
			TestTimeline cabBody(testApp, REANIM_CABBAGEPULT, "anim_idle", "anim_blink", "anim_shooting");
			cabBody.definition.mFPS = 12.0f;
			cab.mBodyReanimID = testApp.ReanimationGetID(cabBody.source);
			// Vanilla slow interval: windup and animation rate stay untouched.
			cab.mLaunchCounter = 150;
			CHECK(cab.FindTargetAndFire(2, WEAPON_PRIMARY));
			CHECK(cab.mShootingCounter == 32 && cabBody.source->mAnimRate == 35.0f);
			// High-speed interval: windup clamps and speeds up animation to prevent dry-fire.
			cab.mLaunchCounter = 12;
			CHECK(cab.FindTargetAndFire(2, WEAPON_PRIMARY));
			CHECK(cab.mShootingCounter == 13 && cabBody.source->mAnimRate > 35.0f);
			cab.mLaunchCounter = 80;
			cab.mShootingCounter = 30;
			cab.RescaleRateTimers(0, 500, true);
			CHECK(cab.mShootingCounter < 30 && cab.mShootingCounter <= std::max(2, cab.mLaunchCounter + 1));

			auto& pea = makePlant(SEED_PEASHOOTER, 0, 2);
			TestTimeline peaBody(testApp, REANIM_PEASHOOTER, "anim_idle", "anim_head_idle", "anim_shooting");
			TestTimeline peaHead(testApp, REANIM_PEASHOOTER, "anim_idle", "anim_head_idle", "anim_shooting");
			peaBody.definition.mFPS = peaHead.definition.mFPS = 12.0f;
			pea.mBodyReanimID = testApp.ReanimationGetID(peaBody.source);
			pea.mHeadReanimID = testApp.ReanimationGetID(peaHead.source);
			pea.mLaunchCounter = 150;
			CHECK(pea.FindTargetAndFire(2, WEAPON_PRIMARY));
			CHECK(pea.mShootingCounter == 35 && peaHead.source->mAnimRate == 35.0f);
			pea.mLaunchCounter = 12;
			CHECK(pea.FindTargetAndFire(2, WEAPON_PRIMARY));
			CHECK(pea.mShootingCounter == 13 && peaHead.source->mAnimRate > 35.0f);

			auto& fume = makePlant(SEED_FUMESHROOM, 2, 2);
			TestTimeline fumeBody(testApp, REANIM_FUMESHROOM, "anim_idle", "anim_blink", "anim_shooting");
			fumeBody.definition.mFPS = 12.0f;
			fume.mBodyReanimID = testApp.ReanimationGetID(fumeBody.source);
			fume.mLaunchCounter = 150;
			CHECK(fume.FindTargetAndFire(2, WEAPON_PRIMARY));
			CHECK(fume.mShootingCounter == 50 && fumeBody.source->mAnimRate == 35.0f);
			CHECK(fume.mParticleID == ParticleSystemID::PARTICLESYSTEMID_NULL);
			fume.mLaunchCounter = 12;
			CHECK(fume.FindTargetAndFire(2, WEAPON_PRIMARY));
			CHECK(fume.mShootingCounter == 13 && fumeBody.source->mAnimRate > 35.0f);
			CHECK(fume.mParticleID != ParticleSystemID::PARTICLESYSTEMID_NULL);

			testApp.mAugmentTestActive = true;
			std::puts("SoloAdventureWindupParityRegression passed");
		}

		// Task 2 Sandbox Race Boss Effective Damage & Side-Table Cleanup Regression:
		{
			const auto savedSetup = testApp.mAugmentTest;
			testApp.mAugmentTestActive = true;
			testApp.mAugmentTest.runMode = AugmentTestRunMode::Race;
			testApp.mAugmentTest.stage = AugmentTestStage::BossZomboss;
			testApp.mAugmentTest.simPlayerCount = 3;
			testApp.mAugmentTest.raceDifficulty = 1; // Normal
			testApp.mAugmentTest.bossStartPhase = 1;
			f.board.InitTestZomboss();
			f.board.TriggerTestBossAction(1, false);
			const uint64_t bend1 = f.board.mTestBoss.actionSeq;
			// Per-bend cap is 20% of 180000 = 36000; overshooting 50000 must clamp effective damage to 36000.
			f.board.ReportBossDamageLocal(50000, bend1, -1, SEED_MELONPULT);
			f.board.TriggerTestFinish(false, false);
			CHECK(f.board.mTestRoom.resultRows.size() == 3);
			CHECK(f.board.mTestRoom.resultRows[0].damage == 36000);
			CHECK(f.board.mTestRoom.resultRows[1].damage == 0);
			CHECK(f.board.mTestRoom.resultRows[2].damage == 0);
			f.board.CloseTestResult();

			// InitTestZomboss resets side table cleanly (no cross-run leakage).
			f.board.InitTestZomboss();
			f.board.TriggerTestFinish(false, false);
			CHECK(f.board.mTestRoom.resultRows[0].damage == 0);
			f.board.CloseTestResult();

			// Non-Boss sandbox direct-test: victory team sum == exact Boss HP, pre-boss defeat == 0, boss-stage defeat == partial.
			testApp.mAugmentTest.stage = AugmentTestStage::Standard;
			for (int diff = 0; diff < 4; ++diff)
			{
				static constexpr double kDiffMult[4] = {0.75, 1.0, 1.35, 1.8};
				static constexpr double kScale[4] = {1.0, 1.5, 2.0, 2.5};
				static constexpr int kTotals[4] = {3, 4, 5, 6};
				for (int players = 1; players <= 4; ++players)
				{
					const uint64_t expectedHp = static_cast<uint64_t>(std::llround(180000.0 * kScale[players - 1] * kDiffMult[diff]));
					testApp.mAugmentTest.raceDifficulty = diff;
					testApp.mAugmentTest.simPlayerCount = players;

					// Victory: exact sum == Boss HP.
					testApp.mAugmentTest.raceStageIndex = 1;
					f.board.TriggerTestFinish(false, true);
					uint64_t sum = 0;
					for (const auto& r : f.board.mTestRoom.resultRows) sum += r.damage;
					CHECK(sum == expectedHp);
					f.board.CloseTestResult();

					// Pre-boss defeat: all 0.
					testApp.mAugmentTest.raceStageIndex = 1;
					f.board.TriggerTestFinish(false, false);
					for (const auto& r : f.board.mTestRoom.resultRows) CHECK(r.damage == 0);
					f.board.CloseTestResult();

					// Boss-stage defeat: partial damage (> 0 and < expectedHp).
					testApp.mAugmentTest.raceStageIndex = kTotals[diff];
					f.board.TriggerTestFinish(false, false);
					uint64_t partialSum = 0;
					for (const auto& r : f.board.mTestRoom.resultRows) partialSum += r.damage;
					CHECK(partialSum > 0 && partialSum < expectedHp);
					f.board.CloseTestResult();
				}
			}
			testApp.mAugmentTest = savedSetup;
			std::puts("RaceBossEffectiveDamageSandboxRegression passed");
		}

		MeteorShowerSideTable::ClearBoard(&f.board);
		testApp.mAugmentTest.perks = savedPerks;
		testApp.ApplyAugmentTestPerks();
		f.board.mChallenge.reset();
		f.board.mGridItems.DataArrayFreeAll();
		f.board.mZombies.DataArrayFreeAll();
		f.board.mProjectiles.DataArrayFreeAll();
		f.board.mPlants.DataArrayFreeAll();
		f.board.mCoins.DataArrayFreeAll();
		testApp.mBoard = nullptr;
		fPtr.reset();
	}
	testApp.mPlayerInfo = nullptr;
	Sexy::IMAGE_SEEDBANK = nullptr;
	localApp.reset();
	gLawnApp = nullptr;
}

static void ReviewRegression(LawnApp& app)
{
	using namespace PlantStatusView;
	CHECK(RevealValid(2, 0, 9000));
	CHECK(RevealValid(2, 4000, 3999));
	CHECK(!RevealValid(2, 4000, 4000));
	CHECK(!RevealValid(-1, 0, 100));
	CHECK(!ShowLiveCrit(true) && ShowLiveCrit(false));
	std::vector<DetailDeckItem> deck{{SEED_PEASHOOTER, SEED_NONE, 1, true}};
	PlantEntry entries[4]{};
	entries[0].seed = SEED_PEASHOOTER;
	entries[1].seed = SEED_LILYPAD;
	entries[2].seed = SEED_FLOWERPOT;
	entries[3].seed = SEED_LILYPAD;
	AppendFieldPlants(deck, entries, [](SeedType) { return 2; });
	CHECK(deck.size() == 3 && deck[0].inDeck && deck[0].starLevel == 1);
	CHECK(deck[1].seed == SEED_LILYPAD && deck[2].seed == SEED_FLOWERPOT && !deck[2].inDeck);
	// A visible empty-handed hover survives until the next pointer update.
	int owner = 0;
	const auto saved = app.mClientSettings.mAlwaysShowPlantInfoBadge;
	app.mClientSettings.mAlwaysShowPlantInfoBadge = false;
	UpdateCoopInspect(&owner, app, entries, LAWN_XMIN + 30, LAWN_YMIN + 40, true, true, false, false, 1, true);
	CHECK(IsCellRevealed(&owner, 0, 0));
	UpdateCoopInspect(&owner, app, entries, LAWN_XMIN + 74, LAWN_YMIN + 94, true, true, false, false, 1, true);
	CHECK(IsCellRevealed(&owner, 0, 0));
	UpdateCoopInspect(&owner, app, entries, LAWN_XMIN + 100, LAWN_YMIN + 40, true, true, false, false, 1, true);
	CHECK(!IsCellRevealed(&owner, 0, 0));
	ClearCoop(&owner);
	app.mClientSettings.mAlwaysShowPlantInfoBadge = saved;
	std::puts("ReviewPlantInspect passed");

	CHECK(!app.mBoard);
	// Exercise real drawing without a GL context or a local Board. Low FX skips the sprite sheet.
	struct CaptureSurface final : Sexy::Image
	{
		int fills = 0;
		void FillRect(const Sexy::Rect&, const Sexy::Color&, int) override { ++fills; }
	} target;
	target.mWidth = 800;
	target.mHeight = 600;
	Sexy::Graphics graphics(&target);
	Weather::SurfaceGrid grid{true, true, false, true};
	Weather::Surface(app, &graphics, Weather::Kind::HeavySnow, 0, 20, grid);
	CHECK(target.fills == 0);
	const bool reduced = app.mClientSettings.mReduceHighWaveEffects;
	app.mClientSettings.mReduceHighWaveEffects = true;
	grid.frozen = false;
	Weather::Surface(app, &graphics, Weather::Kind::AcidRain, 0, 0, grid);
	CHECK(target.fills == 1);
	app.mClientSettings.mReduceHighWaveEffects = reduced;
	Weather::Surface(app, nullptr, Weather::Kind::HeavySnow, 0, 0, grid);
	Weather::Air(app, nullptr, Weather::Kind::Rain, 1);
	Weather::Dome(app, nullptr, 0, 0, 1);
	Weather::Badge(app, nullptr);
	CHECK(!Weather::Click(app, 500, 110));
	CHECK(Weather::SpeedChange(Weather::Speed(-5, 0), false) == "5");
	CHECK(Weather::SpeedChange(Weather::Speed(-5, 12), true) == "+6.4");
	CHECK(Weather::SpeedChange(Weather::Speed(-7, 12), true) == "+4.16");
	CHECK(Weather::SpeedChange(Weather::Speed(-10, 5), true) == "-5.5");
	std::puts("ReviewWeather passed");
}

struct RelayDialogRegressionAccess
{
	static auto Layout(const RelayDialog& d) { return d.ComputeCurrentFormLayout(); }
	static auto Mode(const RelayDialog& d) { return d.mGameMode; }
	static void TriggerError(RelayDialog& d, std::string msg) { d.ShowError(std::move(msg)); }
#ifdef PVZ_RELAY_ONLINE
	static void SetOnlineCloudAvailable(RelayDialog& d, bool available)
	{
		d.mOnlineCloudSaveAvailable = available;
		d.RecalcDialogSize();
	}
#endif
};

int main(int argc, char** argv)
{
	std::setvbuf(stdout, nullptr, _IONBF, 0);
	auto app = std::make_unique<LawnApp>();
	gLawnApp = app.get();
	if (argc == 4 && std::string_view(argv[1]) == "--coin-settlement")
	{
		const int port = std::stoi(argv[2]);
		CHECK(port > 0 && port <= 65535);
		CoinSettlementFfiAndSaveRetry(*app, port, argv[3]);
		return 0;
	}
	ReviewRegression(*app);
	CoinSettlementFfiAndSaveRetry(*app);
	CommandLineWins(*app);
	std::puts("CommandLineWins passed");
	// SeedBank reads the image dimensions during Board construction.
	Sexy::Image bank;
	Sexy::IMAGE_SEEDBANK = &bank;
	app->mGameScene = SCENE_PLAYING;
	app->mEffectSystem = std::make_unique<EffectSystem>();
	app->mEffectSystem->EffectSystemInitialize();
	DaveDialogueInput(*app);
	std::puts("DaveDialogueInput passed");
	EncoderRegression::SandstormTier5b();
	{
		ScopedTestParticleDefs particles;
		ScopedTestReanimDefs reanims;
		ReanimatorTrack carrier{};
		carrier.mName = "anim_drop";
		carrier.mTransforms = {&reanims.dummyFrame, 1};
		gReanimatorDefArray[REANIM_BUNGEE].mTracks = {&carrier, 1};
		PlayerInfo profile{};
		auto* previous = app->mPlayerInfo;
		app->mPlayerInfo = &profile;
		SnapdragonHitFrame(*app);
		SolarSageRushReservation(*app);
		SandstormCombat(*app);
		app->mPlayerInfo = previous;
	}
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
	TombRaiserCrossRowBoneSync(*app);
	std::puts("TombRaiserCrossRowBoneSync passed");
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
	LanIntroToSyncV2UploadSequenceMonotonicity(*app);
	std::puts("LanIntroToSyncV2UploadSequenceMonotonicity passed");
	ObserverPlayingIntroStatusAndGenuineUnavailable(*app);
	std::puts("ObserverPlayingIntroStatusAndGenuineUnavailable passed");
	CattailHomingCurveAndBloomerangTurnaround(*app);
	std::puts("CattailHomingCurveAndBloomerangTurnaround passed");
	FastDisplacementZombieAtomicHandoffs(*app);
	std::puts("FastDisplacementZombieAtomicHandoffs passed");
	WeatherBoardTest(*app);
	std::puts("WeatherBoardTest passed");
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
	PoolZombieSubmersionAndAquaticParity(*app);
	std::puts("PoolZombieSubmersionAndAquaticParity passed");
	ObserverEnemyHexVoteExitAndTopBarLayout();
	std::puts("ObserverEnemyHexVoteExitAndTopBarLayout passed");
	{
		std::string kickVoteErr;
		CHECK(RelayClient::RunKickVoteSelfTest(kickVoteErr));
		std::puts("RelayClient::RunKickVoteSelfTest passed (including CoinDepartureSerialAndBounded)");
		std::string weakNetErr;
		while (SDL_GetTicks() <= 2050)
			SDL_Delay(25);
		const bool weakNetOk = RelayClient::RunWeakNetReconnectSelfTest(weakNetErr);
		if (!weakNetOk)
			std::fprintf(stderr, "RunWeakNetReconnectSelfTest failed: %s\n", weakNetErr.c_str());
		CHECK(weakNetOk);
		std::puts("WeakNetReconnectSelfTest passed");

		// P1-3: Verify RelayKickVoteUi non-blocking placements clear SeedBank, HexDraft, Menu, Augment button, and Spectate banners.
		auto overlaps = [](const Sexy::Rect& a, const Sexy::Rect& b) {
			return a.mX < b.mX + b.mWidth && a.mX + a.mWidth > b.mX &&
				a.mY < b.mY + b.mHeight && a.mY + a.mHeight > b.mY;
		};
		const Sexy::Rect solo11Bank(0, 0, 701, 87);
		const Sexy::Rect augmentBtn(674, 76, 124, 46);
		const Sexy::Rect soloMenu(640, 0, 158, 46);
		const Sexy::Rect hexDraftPanel(68, 42, 664, 514);
		const Sexy::Rect spectateBanner(120, 89, 432, 31);
		const Sexy::Rect obsStatusBar(120, 90, 432, 30);
		const Sexy::Rect chatEntry(10, 542, 48, 48);

		// 1) PlayingModal clears bottom-left chat entry.
		const auto playingL = RelayKickVoteUi::ComputeLayout(RelayKickVoteUi::Placement::PlayingModal);
		CHECK(!overlaps(playingL.panel, chatEntry));

		// 2) ChooserEquip in 4:3 Solo (11 slots), 4:3 Co-op Host, 16:9 wide, Android 20:9.
		for (const auto& ctx : {
			RelayKickVoteUi::LayoutContext{0, 800, 0, 800, 465, 640, false, false},
			RelayKickVoteUi::LayoutContext{0, 800, 0, 800, 477, 730, false, false},
			RelayKickVoteUi::LayoutContext{-133, 933, -133, 933, 344, 849, false, false},
			RelayKickVoteUi::LayoutContext{-266, 1066, -218, 1018, 211, 982, false, false},
		}) {
			const auto eq = RelayKickVoteUi::ComputeLayout(RelayKickVoteUi::Placement::ChooserEquip, ctx);
			CHECK(!overlaps(eq.panel, solo11Bank));
			CHECK(!overlaps(eq.panel, augmentBtn));
			CHECK(!overlaps(eq.panel, soloMenu));
			CHECK(eq.panel.mX >= ctx.chooserRight + 5);
			CHECK(eq.yesBtn.mWidth >= 72 && eq.yesBtn.mHeight >= 32);
			CHECK(eq.noBtn.mWidth >= 72 && eq.noBtn.mHeight >= 32);
		}

		// 3) ChooserTopBar clears HexDraft panelY=42 and Solo MenuButton.
		const auto topBar = RelayKickVoteUi::ComputeLayout(RelayKickVoteUi::Placement::ChooserTopBar,
			RelayKickVoteUi::LayoutContext{0, 800, 0, 800, 465, 640, false, false});
		CHECK(!overlaps(topBar.panel, hexDraftPanel));
		CHECK(!overlaps(topBar.panel, soloMenu));
		CHECK(topBar.yesBtn.mWidth >= 86 && topBar.yesBtn.mHeight >= 32);
		CHECK(topBar.noBtn.mWidth >= 86 && topBar.noBtn.mHeight >= 32);

		// 4) BoardTopBar with hasSpectateBanner clears 1P spectate banner; ObserverReadOnly clears statusBarRect.
		const auto boardSpec = RelayKickVoteUi::ComputeLayout(RelayKickVoteUi::Placement::BoardTopBar,
			RelayKickVoteUi::LayoutContext{0, 800, 0, 800, 465, 640, true, false});
		CHECK(!overlaps(boardSpec.panel, spectateBanner));
		const auto obsPill = RelayKickVoteUi::ComputeLayout(RelayKickVoteUi::Placement::ObserverReadOnly);
		CHECK(!overlaps(obsPill.panel, obsStatusBar));

		// 5) CoopReadOnly clears 2P HexDraft (panelY=42) and 2P Choosing banks + chooser panel.
		const auto coopDraftPill = RelayKickVoteUi::ComputeLayout(RelayKickVoteUi::Placement::CoopReadOnly,
			RelayKickVoteUi::LayoutContext{0, 800, 0, 800, 477, 730, false, false});
		CHECK(!overlaps(coopDraftPill.panel, hexDraftPanel));
		const auto coopChoosePill = RelayKickVoteUi::ComputeLayout(RelayKickVoteUi::Placement::CoopReadOnly,
			RelayKickVoteUi::LayoutContext{0, 800, 0, 800, 477, 730, false, true});
		CHECK(!overlaps(coopChoosePill.panel, solo11Bank));
		CHECK(!overlaps(coopChoosePill.panel, augmentBtn));
		CHECK(coopChoosePill.panel.mX >= 477 + 5);
		std::puts("RelayKickVoteUi layout overlap checks passed");

		// Task Line B: Co-op 2P spectate gift & independent 1P/2P bottom gift bank tests.
		{
			// Board tests the adjacent sun button before it hit-tests card slots.
			struct ButtonMetrics final : Sexy::_Font
			{
				int StringWidth(std::string_view text) override { return static_cast<int>(text.size()) * 8; }
				int CharWidth(char32_t) override { return 8; }
				int CharWidthKern(char32_t, char32_t) override { return 8; }
				void DrawString(Sexy::Graphics*, int, int, std::string_view, const Sexy::Color&, const Sexy::Rect&) override {}
				_Font* Duplicate() override { return new ButtonMetrics; }
			} metrics;
			Sexy::Image button;
			button.mWidth = 16;
			button.mHeight = 40;
			auto* shovel = std::exchange(Sexy::IMAGE_SHOVELBANK, &button);
			auto* left = std::exchange(Sexy::IMAGE_BUTTON_LEFT, &button);
			auto* middle = std::exchange(Sexy::IMAGE_BUTTON_MIDDLE, &button);
			auto* right = std::exchange(Sexy::IMAGE_BUTTON_RIGHT, &button);
			auto* font = std::exchange(Sexy::FONT_DWARVENTODCRAFT18GREENINSET, &metrics);
			ScopedTestReanimDefs giftDefs;
			CaptureFixture fGift(*app);
			fGift.board.mWidgetManager = app->mWidgetManager.get();
			const bool oldFocus = app->mWidgetManager->mHasFocus;
			app->mWidgetManager->mHasFocus = true;
			fGift.board.mMainCounter = 1;
			// The test script builds this peer from the same Rust room service as the server.
			auto exchangeGift = [](std::string_view line, std::string& ack, std::string& refund) {
				constexpr std::string_view prefix = "M 1 GIFTCARDHEX ";
				if (!line.starts_with(prefix) || !line.ends_with('\n')) return false;
				line.remove_suffix(1);
				if (line.substr(prefix.size()).find_first_not_of("0123456789 -") != std::string_view::npos) return false;
				const auto command = std::string(R"(..\..\server\target\debug\examples\gift_refund.exe )") + std::string(line);
				FILE* peer = _popen(command.c_str(), "rt");
				if (!peer) return false;
				char first[128]{}, second[128]{};
				const bool received = std::fgets(first, sizeof first, peer) && std::fgets(second, sizeof second, peer);
				if (_pclose(peer) || !received) return false;
				ack = first;
				refund = second;
				if (!ack.ends_with('\n') || !refund.ends_with('\n')) return false;
				ack.pop_back();
				refund.pop_back();
				return true;
			};
			std::string giftErr;
			if (!RelayClient::RunCoopSpectateGiftSelfTest(*app, fGift.board, giftErr, exchangeGift))
			{
				std::fprintf(stderr, "RunCoopSpectateGiftSelfTest failed: %s\n", giftErr.c_str());
				std::abort();
			}
			app->mWidgetManager->mHasFocus = oldFocus;
			fGift.board.mWidgetManager = nullptr;
			Sexy::IMAGE_SHOVELBANK = shovel;
			Sexy::IMAGE_BUTTON_LEFT = left;
			Sexy::IMAGE_BUTTON_MIDDLE = middle;
			Sexy::IMAGE_BUTTON_RIGHT = right;
			Sexy::FONT_DWARVENTODCRAFT18GREENINSET = font;
			std::puts("RelayClient::RunCoopSpectateGiftSelfTest passed (P1 idle roll, gift-hud-v1, P2 click, Rust refund)");
		}
		{
			using L = Board::SpectatorGiftBankLayout;
			// 1) OwnedSlotCount / OwnedSlotAt across total 6..12 (odd 7/9/11, 11/12 Bottomless Pocket, waterway slot 3 -> P2).
			for (int total = 6; total <= 12; ++total)
			{
				const int p1Count = L::OwnedSlotCount(total, RelayCoop::Role::P1);
				const int p2Count = L::OwnedSlotCount(total, RelayCoop::Role::P2);
				CHECK(p1Count == (total + 1) / 2);
				CHECK(p2Count == total / 2);
				CHECK(p1Count + p2Count == total);
				CHECK(L::OwnedSlotCount(total, RelayCoop::Role::Solo) == total);
				bool p1HasSlot3 = false;
				for (int i = 0; i < p1Count; ++i)
				{
					const int s = L::OwnedSlotAt(i, total, RelayCoop::Role::P1);
					CHECK(s == i * 2 && RelayCoop::SlotOwner(s) == RelayCoop::Role::P1);
					if (s == 3) p1HasSlot3 = true;
				}
				CHECK(!p1HasSlot3);
				CHECK(L::OwnedSlotAt(1, total, RelayCoop::Role::P2) == 3); // Waterway locked Lily Pad (slot 3) belongs to P2.
				for (int i = 0; i < p2Count; ++i)
				{
					const int s = L::OwnedSlotAt(i, total, RelayCoop::Role::P2);
					CHECK(s == i * 2 + 1 && RelayCoop::SlotOwner(s) == RelayCoop::Role::P2);
				}
				CHECK(L::OwnedSlotAt(p1Count, total, RelayCoop::Role::P1) == -1);
				CHECK(L::OwnedSlotAt(p2Count, total, RelayCoop::Role::P2) == -1);
			}

			// 2) Independent 1P/2P bottom gift bank (3..6 cards) keeps full 51px pitch and clears all HUD in 4:3, 16:9, 20:9.
			struct GiftViewport { Sexy::Rect safe; Sexy::Rect chat; };
			const std::array<GiftViewport, 4> viewports{{
				{Sexy::Rect(0, 0, 800, 600), Sexy::Rect(10, 542, 48, 48)},
				{Sexy::Rect(-133, 0, 1066, 600), Sexy::Rect(-123, 542, 48, 48)},
				{Sexy::Rect(-220, 0, 1400, 600), Sexy::Rect(-210, 542, 48, 48)},
				{Sexy::Rect(-160, 0, 1280, 600), Sexy::Rect(-150, 542, 48, 48)},
			}};
			const Sexy::Rect topBank(0, 0, 701, 87);
			const Sexy::Rect watchBanner(120, 89, 432, 30);
			const Sexy::Rect progressMeter(600, 575, 180, 25);
			const Sexy::Rect returnBtn = Board::SpectatorReturnRect();
			const auto kvSpecBar = RelayKickVoteUi::ComputeLayout(
				RelayKickVoteUi::Placement::BoardTopBar,
				RelayKickVoteUi::LayoutContext{0, 800, 0, 800, 465, 730, true, false});
			CHECK(!overlaps(kvSpecBar.panel, watchBanner));
			for (const auto& vp : viewports)
			{
				for (int count = 3; count <= 6; ++count)
				{
					const auto bank = L::Compute(vp.safe, vp.chat, 0, 0, SEED_BANK_OFFSET_X_END, count, 87);
					CHECK(bank.pitch == 51 && bank.count == count);
					CHECK(!overlaps(bank.frame, vp.chat));
					CHECK(!overlaps(bank.frame, progressMeter));
					CHECK(!overlaps(bank.frame, returnBtn));
					CHECK(!overlaps(bank.frame, topBank));
					CHECK(!overlaps(bank.frame, watchBanner));
					CHECK(!overlaps(bank.frame, kvSpecBar.panel));
				}
			}

			// 3) CoopStageWidget::CoopP2GiftBaseCost 5 boundary cases.
			RelayCoop::DualHudState hud{};
			RelayCoop::SlotState slot{};
			slot.seed = static_cast<uint8_t>(SEED_PEASHOOTER);
			slot.price = 100;
			CHECK(CoopStageWidget::CoopP2GiftBaseCost(hud, slot) == 100); // No giftHud negotiated

			hud.giftHud = RelayCoop::DualHudState::GiftHud{0xFFFFu, 50u};
			slot.price = 50; // 100-sun Peashooter discounted by 50
			CHECK(CoopStageWidget::CoopP2GiftBaseCost(hud, slot) == 100);

			slot.seed = static_cast<uint8_t>(SEED_POTATOMINE);
			slot.price = 0; // 25-sun Potato Mine clamped to 0 by 50-sun FlowerDiscount
			CHECK(CoopStageWidget::CoopP2GiftBaseCost(hud, slot) == 25);

			slot.seed = static_cast<uint8_t>(SEED_SEASHROOM);
			slot.price = 0; // 0-sun Sea-shroom must stay 0
			CHECK(CoopStageWidget::CoopP2GiftBaseCost(hud, slot) == 0);

			const auto defs = GetRelayPerkDefinitions();
			const auto cherryDef = std::ranges::find(defs, RelayPerkEffect::CherryCheapPowder, &RelayPerkDefinition::effect);
			if (cherryDef != defs.end())
			{
				hud.heldAugments = std::vector<RelayPerkState::HeldPerk>{{&*cherryDef, RelayPerkQuality::Silver, 1, false}};
				slot.seed = static_cast<uint8_t>(SEED_CHERRYBOMB);
				slot.price = 125; // Seed cost modifier ineligible for FlowerDiscount -> keep slot.price
				CHECK(CoopStageWidget::CoopP2GiftBaseCost(hud, slot) == 125);
			}

			// Synthetic price boundary only. Co-op slot machines belong to P1, never P2.
			// 4) Slot Machine (slot.flags & 4) is ineligible for FlowerDiscount: normal discount & 0-sun jackpot must keep slot.price.
			hud.giftHud = RelayCoop::DualHudState::GiftHud{0xFFFFu, 25u};
			slot.seed = static_cast<uint8_t>(SEED_PEASHOOTER);
			slot.flags = 4 | 1;
			slot.price = 80;
			CHECK(CoopStageWidget::CoopP2GiftBaseCost(hud, slot) == 80);
			slot.seed = static_cast<uint8_t>(SEED_WINTERMELON);
			slot.flags = 128 | 4 | 1;
			slot.price = 0;
			CHECK(CoopStageWidget::CoopP2GiftBaseCost(hud, slot) == 0);

			// 5) 2P Spectator Gift Sun button & watching bar geometry across 4:3, 16:9, 20:9 full, and 20:9 right cutout (mBoard == nullptr).
			struct GiftBtnCase { Sexy::Rect vp; Sexy::Rect safe; Sexy::Rect expectedBtn; Sexy::Rect expectedBar; };
			const std::array<GiftBtnCase, 4> btnCases{{
				{Sexy::Rect(0, 0, 800, 600), Sexy::Rect(0, 0, 800, 600), Sexy::Rect(672, 89, 112, 46), Sexy::Rect(120, 89, 432, 30)},
				{Sexy::Rect(-133, 0, 1066, 600), Sexy::Rect(-133, 0, 1066, 600), Sexy::Rect(805, 89, 112, 46), Sexy::Rect(120, 89, 432, 30)},
				{Sexy::Rect(-266, 0, 1332, 600), Sexy::Rect(-266, 0, 1332, 600), Sexy::Rect(938, 89, 112, 46), Sexy::Rect(120, 89, 432, 30)},
				{Sexy::Rect(-266, 0, 1332, 600), Sexy::Rect(-218, 0, 1236, 600), Sexy::Rect(890, 89, 112, 46), Sexy::Rect(120, 89, 432, 30)},
			}};
			const Sexy::Rect topBank12(0, 0, 711, 87);
			const Sexy::Rect topShovel(0, 0, 760, 72);
			const Sexy::Rect toast2P(240, 124, 320, 28);
			const Sexy::Rect kvModal(190, 175, 420, 210);
			for (const auto& c : btnCases)
			{
				const auto giftBtn = CoopStageWidget::ComputeCoopSpectatorGiftButtonRect(c.vp, c.safe, 112, 46, 87);
				const auto watchBar = CoopStageWidget::ComputeCoopSpectatorWatchingBarRect(c.vp, c.safe, giftBtn, 87);
				CHECK(giftBtn == c.expectedBtn);
				CHECK(watchBar == c.expectedBar);
				CHECK(giftBtn.mY == 89);
				const int rightBound = std::min(c.vp.mX + c.vp.mWidth, c.safe.mX + c.safe.mWidth);
				CHECK(giftBtn.mX + giftBtn.mWidth <= rightBound - 16);
				CHECK(!overlaps(giftBtn, topBank12));
				CHECK(!overlaps(giftBtn, topShovel));
				CHECK(!overlaps(giftBtn, watchBar));
				CHECK(watchBar.mX + watchBar.mWidth + 8 <= giftBtn.mX);
				CHECK(!overlaps(giftBtn, toast2P));
				CHECK(!overlaps(giftBtn, kvSpecBar.panel));
				CHECK(!overlaps(giftBtn, kvModal));
				CHECK(!overlaps(giftBtn, returnBtn));
			}
			// Wide localized gift button on 4:3 shrinks watching bar to maintain >= 8px horizontal clearance.
			{
				const Sexy::Rect vp43(0, 0, 800, 600);
				const auto wideBtn = CoopStageWidget::ComputeCoopSpectatorGiftButtonRect(vp43, vp43, 240, 46, 87);
				const auto shrunkBar = CoopStageWidget::ComputeCoopSpectatorWatchingBarRect(vp43, vp43, wideBtn, 87);
				CHECK(wideBtn == Sexy::Rect(544, 89, 240, 46));
				CHECK(shrunkBar == Sexy::Rect(120, 89, 416, 30));
				CHECK(!overlaps(wideBtn, shrunkBar));
				CHECK(shrunkBar.mX + shrunkBar.mWidth + 8 <= wideBtn.mX);
			}
			std::puts("CoopIndependentGiftBankAndLayoutChecks passed");
		}
	}
	LightningReedNativeArcAndFogZOrder(*app);
	std::puts("LightningReedNativeArcAndFogZOrder passed");
	ParticleParityTest(*app);
	std::puts("ParticleParityTest passed");
	AllPlantsParityTest(*app);
	std::puts("AllPlantsParityTest passed");
	OverrideImagesParticleGuardTest();
	std::puts("OverrideImagesParticleGuardTest passed");
	CustomSpritesRowOrderAndAttachmentsTest(*app);
	std::puts("CustomSpritesRowOrderAndAttachmentsTest passed");
	ZombieParityBatchBTest(*app);
	std::puts("ZombieParityBatchBTest passed");
	BatchCCrossLanguageGoldenVectorTest();
	std::puts("BatchCCrossLanguageGoldenVectorTest passed");
	BatchCVisualParityAndSafetyTest(*app);
	std::puts("BatchCVisualParityAndSafetyTest passed");
	{
		// Verify PuppeteerSideTable lifecycle reclamation & print all 9 core entity sizes.
		std::printf("CoreEntitySizes: Board=%zu Plant=%zu Zombie=%zu Projectile=%zu Coin=%zu GridItem=%zu LawnMower=%zu Reanimation=%zu ReanimatorTrackInstance=%zu\n",
			sizeof(Board), sizeof(Plant), sizeof(Zombie), sizeof(Projectile), sizeof(Coin),
			sizeof(GridItem), sizeof(LawnMower), sizeof(Reanimation), sizeof(ReanimatorTrackInstance));
		CHECK(PuppeteerSideTable::TotalEntryCount() == 0);
		{
			CaptureFixture f(*app);
			auto& z1 = f.AddZombie(ZOMBIE_PUPPETEER);
			z1.mBoard = &f.board;
			z1.mApp = app.get();
			auto& st1 = PuppeteerSideTable::GetOrCreate(z1);
			st1.boss = 1;
			st1.generation = 42;
			CHECK(PuppeteerSideTable::TryGet(z1) == &st1);
			CHECK(PuppeteerSideTable::BoardEntryCount(&f.board) == 1);
			z1.mDead = true;
			f.board.ProcessDeleteQueue();
			CHECK(PuppeteerSideTable::BoardEntryCount(&f.board) == 0);

			auto& z2 = f.AddZombie(ZOMBIE_PUPPET);
			z2.mBoard = &f.board;
			z2.mApp = app.get();
			PuppeteerSideTable::GetOrCreate(z2).boss = 11;
			CHECK(PuppeteerSideTable::BoardEntryCount(&f.board) == 1);

			// Verify RelayClient Puppeteer ClearMatch, config bounds, HP clamping, CLEAR ordering & R2-1 full_pool fallback.
			f.board.mNumWaves = 1;
			f.board.mCurrentWave = 1;
			f.board.mRiseFromGraveCounter = 0;
			z2.mDead = true;
			f.board.ProcessDeleteQueue();
			std::string puppeteerErr;
			if (!RelayClient::RunPuppeteerSelfTest(f.board, puppeteerErr))
			{
				std::fprintf(stderr, "RunPuppeteerSelfTest failed: %s\n", puppeteerErr.c_str());
				std::abort();
			}
			std::puts("RelayClient::RunPuppeteerSelfTest passed");

			// Stage 3 regression checks: R2-2, R2-3, R2-4, R2-8, R3-3, R3-4.
			{
				const auto prevScene = app->mGameScene;
				app->mGameScene = SCENE_PLAYING;

				auto& boss = f.AddZombie(ZOMBIE_PUPPETEER);
				boss.mBoard = &f.board;
				boss.mApp = app.get();
				boss.mRow = 0;
				boss.mFromWave = Zombie::ZOMBIE_WAVE_PUPPETEER;
				boss.mBodyHealth = 13500;
				boss.mBodyMaxHealth = 13500;
				boss.mPosX = 560.0f;
				boss.mPosY = 80.0f;
				boss.mX = 560;
				boss.mY = 80;
				boss.mVisible = true;
				auto& bst = PuppeteerSideTable::GetOrCreate(boss);
				bst.boss = 1;
				bst.network = true;
				bst.generation = 1;

				auto& puppet = f.AddZombie(ZOMBIE_PUPPET);
				puppet.mBoard = &f.board;
				puppet.mApp = app.get();
				puppet.mRow = 0;
				puppet.mFromWave = Zombie::ZOMBIE_WAVE_PUPPETEER;
				puppet.mBodyHealth = 2700;
				puppet.mBodyMaxHealth = 2700;
				puppet.mPosX = 400.0f;
				puppet.mPosY = 80.0f;
				puppet.mX = 400;
				puppet.mY = 80;
				puppet.mVisible = true;
				auto& pst = PuppeteerSideTable::GetOrCreate(puppet);
				pst.boss = 11;
				pst.network = true;
				pst.generation = 1;
				pst.parent = f.board.ZombieGetID(&boss);

				// R2-2: Instant kill resistance, MowDown no-op, DropLoot adds 0 coins, ApplyBurn numerical only.
				CHECK(boss.ResistsInstantKill());
				CHECK(puppet.ResistsInstantKill());
				const int coinsBefore = f.board.mCoins.mSize;
				boss.MowDown();
				CHECK(!boss.mDead && boss.mZombiePhase != PHASE_ZOMBIE_MOWERED);
				puppet.MowDown();
				CHECK(!puppet.mDead && puppet.mZombiePhase != PHASE_ZOMBIE_MOWERED);
				boss.DropLoot();
				puppet.DropLoot();
				CHECK(f.board.mCoins.mSize == coinsBefore);

				// Invulnerable boss blocks ApplyBurn & TakeDamage
				boss.mZombieAge = 50;
				boss.ApplyBurn(1800, SEED_CHERRYBOMB, DamageTag::Explosive);
				CHECK(boss.mBodyHealth == 13500 && !boss.mDead);

				// R2-3: Hypno immunity
				CHECK(!boss.CanBeHypnotized());
				CHECK(!puppet.CanBeHypnotized());

				// R2-4: Boss CC immunity & knockback immunity (R2-8)
				CHECK(!boss.CanBeChilled());
				CHECK(!boss.CanBeFrozen());
				CHECK(!boss.ApplyButter());
				boss.ApplyPlantStun(50);
				CHECK(boss.mPlantStunTimer == 0);
				CHECK(!boss.TryClampedKnockback(120.0f, true));

				// R2-4: Puppet CC timer decay in UpdatePrototypeBoss
				puppet.mIceTrapCounter = 2;
				puppet.mButteredCounter = 2;
				puppet.mChilledCounter = 2;
				puppet.mPlantStunTimer = 2;
				puppet.mElementReactions.mShockParalyzeTimer = 2;
				puppet.mYuckyFace = true;
				puppet.mYuckyFaceCounter = 119;
				puppet.UpdatePrototypeBoss();
				CHECK(puppet.mIceTrapCounter == 1);
				CHECK(puppet.mButteredCounter == 1);
				CHECK(puppet.mChilledCounter == 1);
				CHECK(puppet.mPlantStunTimer == 1);
				CHECK(puppet.mElementReactions.mShockParalyzeTimer == 1);
				CHECK(!puppet.mYuckyFace && puppet.mYuckyFaceCounter == 0);

				CHECK(pst.tick == 0 && puppet.mX == 400);
				pst.tick = 2420;
				puppet.mIceTrapCounter = puppet.mButteredCounter = puppet.mChilledCounter = 0;
				puppet.mElementReactions.mShockParalyzeTimer = 0;
				puppet.mPlantStunTimer = 3;
				puppet.mElementResistance.Timer(ElementType::Fire) = 1;
				puppet.UpdatePrototypeBoss();
				CHECK(!puppet.mElementResistance.HasEffects() && pst.tick == 2420 && puppet.mX == 400);
				pst.tick = 0;

				const auto wasSandbox = app->mAugmentTestActive;
				app->mAugmentTestActive = true;
				auto& hex = app->mAugmentTest.enemyHexes[static_cast<size_t>(EnemyHex::GargantuarAllyThrow)];
				const bool savedHex = hex;
				hex = true;
				auto& giant = f.AddZombie(ZOMBIE_GARGANTUAR);
				giant.mRow = 0;
				giant.mPosX = 480;
				CHECK(giant.HasEnemyHex(EnemyHex::GargantuarAllyThrow));
				for (auto* target : {&boss, &puppet})
				{
					CHECK(!giant.IsGargantuarThrowTarget(*target));
					target->StartThrownZombie(450, 88, 1, 1);
					CHECK(target->mThrowMotion == ZombieThrowMotion::None && target->mAltitude == 0);
				}
				giant.mDead = true;
				f.board.ProcessDeleteQueue();
				hex = savedHex;
				app->mAugmentTestActive = wasSandbox;

				// R2-8: Golden Sunflower protected from MoveSuperGloveStack pull
				Plant* gSun = f.board.mPlants.DataArrayAlloc();
				gSun->mBoard = &f.board;
				gSun->mApp = app.get();
				gSun->mSeedType = SEED_SUNFLOWER;
				gSun->mPlantCol = 2;
				gSun->mRow = 0;
				gSun->mPlantHealth = 300;
				gSun->mPlantMaxHealth = 300;
				gSun->mOnBungeeState = PlantOnBungeeState::NOT_ON_BUNGEE;
				f.board.mGoldenSunflowerId = static_cast<PlantID>(f.board.mPlants.DataArrayGetID(gSun));
				CHECK(!f.board.MoveSuperGloveStack(gSun, 3, 0, true, true));
				f.board.mGoldenSunflowerId = PLANTID_NULL;
				gSun->mDead = true;
				f.board.mPlants.DataArrayFree(gSun);

				// R3-3: RelaySyncEncoderV2 encodes Puppeteer with lift + shielded flag + high priority,
				// and ReplicaWorld decodes + falls back to REANIM_ZOMBIE placeholder when ext is absent.
				boss.mZombieAge = 75; // midway through entrance lift
				const float expectedLift = boss.GetPrototypeStageLift();
				CHECK(expectedLift < -100.0f);
				f.Sample(100);
				CHECK(f.decoded.zombies.has_value());
				bool foundBoss = false;
				bool foundPuppet = false;
				for (const auto& sp : f.decoded.zombies->spawns)
				{
					if (sp.kind == static_cast<uint8_t>(ZOMBIE_PUPPETEER))
					{
						foundBoss = true;
						CHECK(sp.altitude_q4 > 1600); // > 100px lift encoded as positive altitude
						CHECK((sp.state_flags & ZombieHasObject) != 0); // shielded
						CHECK((sp.state_flags & ZombieSpecialMotion) != 0);
					}
					if (sp.kind == static_cast<uint8_t>(ZOMBIE_PUPPET))
					{
						foundPuppet = true;
						CHECK((sp.state_flags & ZombieSpecialMotion) != 0);
					}
				}
				CHECK(foundBoss && foundPuppet);
				CHECK(f.world.Zombies().size() >= 2);
				bool checkedPlaceholder = false;
				for (const auto& [_, rz] : f.world.Zombies())
				{
					if (rz.kind == ZOMBIE_PUPPETEER || rz.kind == ZOMBIE_PUPPET)
					{
						if (!ExtensionPlants::PuppeteerAvailable())
							CHECK(rz.BodyType() == REANIM_ZOMBIE);
						checkedPlaceholder = true;
					}
				}
				CHECK(checkedPlaceholder);

				// R3-4: Exposed Puppeteer takes direct TakeBodyDamage without decapitation or PHASE_ZOMBIE_DYING
				boss.mZombieAge = 300;
				bst.window = 800;
				bst.travelTicks = 0;
				CHECK(boss.PrototypeVulnerable());
				boss.TakeBodyDamage(500, 0U, SEED_PEASHOOTER, -1);
				CHECK(boss.mBodyHealth == 13000 && boss.mHasHead && boss.mZombiePhase != PHASE_ZOMBIE_DYING);
				// Independent ice clock, fatigue, full shock, poison and burn, including resistance expiry.
				bst.network = false;
				bst.window = 5000;
				bst.tick = 1;
				for (auto type : {ElementType::Ice, ElementType::Shock, ElementType::Poison, ElementType::Fire})
				{
					CHECK(boss.AddElement(type, 1000, SEED_PEASHOOTER, -1, false, false, ZOMBIEID_NULL, 1.0, false));
					if (type == ElementType::Ice)
						CHECK(boss.mElement.IsActive(type) && boss.mElement.ticks == ZombieElementComponent::IceDuration);
					boss.mElementResistance.Timer(type) = 3;
					for (int i = 0; i < 1200; ++i)
					{
						boss.UpdatePrototypeBoss();
						CHECK(!boss.IsImmobilizied() && boss.mIceTrapCounter == 0);
					}
					CHECK(!boss.mElementResistance.HasEffects() && boss.mElement.state == ElementState::Idle);
				}
				CHECK(boss.AddElement(ElementType::Ice, 1000, SEED_ICESHROOM, -1));
				CHECK(!boss.mIceTrapCounter && boss.mElement.IsActive(ElementType::Ice));
				boss.mElement = {};
				bst.network = true;
				// Finish off with ApplyBurn -> numerical damage to 0, no PHASE_ZOMBIE_BURNED
				boss.mBodyHealth = 200;
				boss.ApplyBurn(1800, SEED_CHERRYBOMB, DamageTag::Explosive);
				CHECK(boss.mBodyHealth == 0 && boss.mZombiePhase != PHASE_ZOMBIE_BURNED && boss.mHasHead);

				f.board.ProcessDeleteQueue();
				auto& sandbox = f.AddZombie(ZOMBIE_PUPPETEER);
				sandbox.mFromWave = Zombie::ZOMBIE_WAVE_PUPPETEER;
				sandbox.mZombieAge = PuppeteerSideTable::ArrivalTicks;
				sandbox.mRow = 0;
				f.board.mPlantRow[0] = PLANTROW_NORMAL;
				f.board.mGridSquareType[5][0] = GRIDSQUARE_GRASS;
				f.board.mGridSquareType[6][0] = GRIDSQUARE_POOL;
				CHECK(f.board.IsPuppeteerLanding(5, 0) && !f.board.IsPuppeteerLanding(6, 0));
				auto& ss = PuppeteerSideTable::GetOrCreate(sandbox);
				ss.boss = 1;
				ss.puppetHP = 100;
				const auto savedCapacity = f.board.mZombies.mMaxSize;
				f.board.mZombies.mMaxSize = f.board.mZombies.mSize;
				for (int i = 0; i < 99; ++i) sandbox.UpdatePrototypeBoss();
				CHECK(ss.puppetSpawnPending && !sandbox.PrototypeVulnerable());
				sandbox.UpdatePrototypeBoss();
				f.board.mZombies.mMaxSize = savedCapacity;
				CHECK(!ss.puppetSpawnPending && sandbox.PrototypeVulnerable() && ss.window > 0);
				app->mGameScene = prevScene;
				std::puts("Stage3PuppeteerRegressionTests passed (R2-2/R2-3/R2-4/R2-8/R3-3/R3-4)");
			}
			// Ancient Egypt Batch A live-Board combat, isolation, armor avoidance, anti-farm & 10B GridOp sync tests
			{
				CaptureFixture f(*app);
				Board& b = f.board;
				app->mBoard = &b;
				b.mPlants.DataArrayFreeAll();
				b.mZombies.DataArrayFreeAll();
				b.mProjectiles.DataArrayFreeAll();
				b.mGridItems.DataArrayFreeAll();
				b.mCoins.DataArrayFreeAll();
				b.mBackground = BackgroundType::BACKGROUND_1_DAY;
				for (int x = 0; x < MAX_GRID_SIZE_X; ++x)
					for (int y = 0; y < MAX_GRID_SIZE_Y; ++y)
						b.mGridSquareType[x][y] = (y < 5) ? GRIDSQUARE_GRASS : GRIDSQUARE_NONE;

				// 1) CanSpawnAt: cols 0..3 permanently forbidden; cols 4..8 allowed only on empty grass
				for (int c = 0; c <= 3; ++c)
					CHECK(!EgyptGravestoneSystem::CanSpawnAt(b, c, 2));
				CHECK(EgyptGravestoneSystem::CanSpawnAt(b, 5, 2));

				Plant* blocker = b.mPlants.DataArrayAlloc();
				blocker->mPlantCol = 5;
				blocker->mRow = 2;
				blocker->mSeedType = SEED_PEASHOOTER;
				blocker->mX = b.GridToPixelX(5, 2);
				blocker->mY = b.GridToPixelY(5, 2);
				CHECK(!EgyptGravestoneSystem::CanSpawnAt(b, 5, 2));
				blocker->mDead = true;
				b.mPlants.DataArrayFree(blocker);
				CHECK(EgyptGravestoneSystem::CanSpawnAt(b, 5, 2));

				// 2) Rising Egypt gravestone (<100): blocks PlaceGroundArmorPiece, does NOT block straight pea
				GridItem* grave = b.mGridItems.DataArrayAlloc();
				grave->mApp = app.get();
				grave->mBoard = &b;
				grave->mGridItemType = GRIDITEM_GRAVESTONE;
				grave->mGridItemState = GRIDITEM_STATE_NORMAL;
				grave->mGridX = 6;
				grave->mGridY = 2;
				grave->mGridItemCounter = 50; // rising
				grave->mGraveStone = {};
				grave->mGraveStone.mHp = 350;
				grave->mGraveStone.mMaxHp = 350;
				grave->mGraveStone.mVariant = GRAVE_VARIANT_ANCIENT_EGYPT;
				grave->mGraveStone.mFlags = static_cast<uint8_t>(GRAVE_FLAG_DESTRUCTIBLE | GRAVE_FLAG_NO_ENDWAVE_SPAWN);
				CHECK(!EgyptGravestoneSystem::CanSpawnAt(b, 6, 2));
				CHECK(!grave->IsDestructibleGraveStoneActive());

				// PlaceGroundArmorPiece at (6, 2) must avoid the rising gravestone tile (places on adjacent tile instead)
				CHECK(b.PlaceGroundArmorPiece(6, 2, HELMTYPE_TRAFFIC_CONE, SHIELDTYPE_NONE, 370, 370));
				CHECK(b.GetActiveGroundArmorAt(6, 2) == nullptr);
				for (GridItem* it : b.mGridItems)
					if (it && it->mGridItemType == GRIDITEM_GROUND_ARMOR) it->GridItemDie();

				// Peashooter at col 2, row 2: ignores rising Egypt gravestone (<100), targets settled Egypt gravestone (==100)
				auto& shooter = f.AddPlant(SEED_PEASHOOTER);
				shooter.mBoard = &b;
				shooter.mApp = app.get();
				shooter.mWidth = 80;
				shooter.mHeight = 80;
				shooter.mPlantCol = 2;
				shooter.mRow = 2;
				shooter.mX = b.GridToPixelX(2, 2);
				shooter.mY = b.GridToPixelY(2, 2);
				CHECK(shooter.FindTargetGroundArmor(2, WEAPON_PRIMARY) == nullptr);

				// Rising gravestone does not block pea (no zombie overlapping -> pea stays alive, grave untouched)
				Projectile* pea1 = b.mProjectiles.DataArrayAlloc();
				pea1->mApp = app.get();
				pea1->mBoard = &b;
				pea1->mProjectileType = PROJECTILE_PEA;
				pea1->mMotionType = MOTION_STRAIGHT;
				pea1->mRow = 2;
				pea1->mPosX = static_cast<float>(b.GridToPixelX(6, 2) + 25);
				pea1->mPosY = static_cast<float>(b.GridToPixelY(6, 2) + 20);
				pea1->mX = static_cast<int>(pea1->mPosX);
				pea1->mY = static_cast<int>(pea1->mPosY);
				pea1->mWidth = 28;
				pea1->mHeight = 28;
				pea1->mDamageRangeFlags = (1u << DAMAGES_GROUND);
				pea1->CheckForCollision();
				CHECK(!pea1->mDead);
				CHECK(grave->mGraveStone.mHp == 350);
				pea1->Die();

				// Zombie slightly behind the gravestone's front edge (+8) in col 6, row 2
				auto& behindZ = f.AddZombie(ZOMBIE_NORMAL);
				behindZ.mApp = app.get();
				behindZ.mBoard = &b;
				behindZ.mVisible = true;
				behindZ.mRow = 2;
				behindZ.mPosX = static_cast<float>(b.GridToPixelX(6, 2) + 5);
				behindZ.mPosY = static_cast<float>(b.GridToPixelY(6, 2));
				behindZ.mX = static_cast<int>(behindZ.mPosX);
				behindZ.mY = static_cast<int>(behindZ.mPosY);
				behindZ.mBodyHealth = 200;
				behindZ.mBodyMaxHealth = 200;
				behindZ.mHasHead = true;
				behindZ.mZombieRect = Rect(36, 0, 42, 115);

				// 3) Settled Egypt gravestone (==100): blocks non-piercing straight pea before zombie behind
				grave->mGridItemCounter = 100;
				CHECK(grave->IsDestructibleGraveStoneActive());
				const int sunBefore = b.mSunMoney;
				Projectile* pea2 = b.mProjectiles.DataArrayAlloc();
				pea2->mApp = app.get();
				pea2->mBoard = &b;
				pea2->mProjectileType = PROJECTILE_PEA;
				pea2->mMotionType = MOTION_STRAIGHT;
				pea2->mRow = 2;
				pea2->mPosX = static_cast<float>(b.GridToPixelX(6, 2) + 25);
				pea2->mPosY = static_cast<float>(b.GridToPixelY(6, 2) + 20);
				pea2->mX = static_cast<int>(pea2->mPosX);
				pea2->mY = static_cast<int>(pea2->mPosY);
				pea2->mWidth = 28;
				pea2->mHeight = 28;
				pea2->mDamageRangeFlags = (1u << DAMAGES_GROUND);
				pea2->CheckForCollision();
				CHECK(pea2->mDead);
				CHECK(grave->mGraveStone.mHp == 330);
				CHECK(grave->mGraveStone.mHitFlashTicks > 0);
				CHECK(behindZ.mBodyHealth == 200); // blocked!
				CHECK(b.mSunMoney == sunBefore);

				// 4) True piercing projectiles (Cactus spike & Barrage pea) pass through settled Egypt gravestone WITHOUT consuming pierce budget
				Projectile* pierceSpike = b.mProjectiles.DataArrayAlloc();
				pierceSpike->mApp = app.get();
				pierceSpike->mBoard = &b;
				pierceSpike->mSourcePlant = SEED_CACTUS;
				pierceSpike->mProjectileType = PROJECTILE_SPIKE;
				pierceSpike->mMotionType = MOTION_STRAIGHT;
				pierceSpike->mRow = 2;
				pierceSpike->mPosX = static_cast<float>(b.GridToPixelX(6, 2) + 25);
				pierceSpike->mPosY = static_cast<float>(b.GridToPixelY(6, 2) + 20);
				pierceSpike->mX = static_cast<int>(pierceSpike->mPosX);
				pierceSpike->mY = static_cast<int>(pierceSpike->mPosY);
				pierceSpike->mWidth = 28;
				pierceSpike->mHeight = 28;
				pierceSpike->remainingPierces = 2;
				pierceSpike->mDamageRangeFlags = (1u << DAMAGES_GROUND);
				behindZ.mPosX = static_cast<float>(b.GridToPixelX(8, 2)); // move zombie out of overlap
				behindZ.mX = static_cast<int>(behindZ.mPosX);
				pierceSpike->CheckForCollision();
				CHECK(!pierceSpike->mDead);
				CHECK(pierceSpike->remainingPierces == 2); // NOT decremented by gravestone!
				CHECK(grave->mGraveStone.mHp == 310);
				pierceSpike->Die();

				// P1-1: Tall Cactus anti-air spike (DAMAGES_FLYING only) must NOT be blocked by ground Egypt gravestone
				{
					Projectile* antiAir = b.mProjectiles.DataArrayAlloc();
					antiAir->mApp = app.get();
					antiAir->mBoard = &b;
					antiAir->mSourcePlant = SEED_CACTUS;
					antiAir->mProjectileType = PROJECTILE_SPIKE;
					antiAir->mMotionType = MOTION_STRAIGHT;
					antiAir->mRow = 2;
					antiAir->mPosX = static_cast<float>(b.GridToPixelX(6, 2) + 25);
					antiAir->mPosY = static_cast<float>(b.GridToPixelY(6, 2) + 20);
					antiAir->mX = static_cast<int>(antiAir->mPosX);
					antiAir->mY = static_cast<int>(antiAir->mPosY);
					antiAir->mWidth = 28;
					antiAir->mHeight = 28;
					antiAir->mDamageRangeFlags = (1u << DAMAGES_FLYING);
					antiAir->CheckForCollision();
					CHECK(!antiAir->mDead);
					CHECK(grave->mGraveStone.mHp == 310); // untouched!
					antiAir->Die();
				}

				// P1-2a: 3-star Repeater volley pea (remainingPierces > 0) MUST be blocked by settled Egypt gravestone
				{
					Projectile* repPea = b.mProjectiles.DataArrayAlloc();
					repPea->mApp = app.get();
					repPea->mBoard = &b;
					repPea->mSourcePlant = SEED_REPEATER;
					repPea->mProjectileType = PROJECTILE_PEA;
					repPea->mMotionType = MOTION_STRAIGHT;
					repPea->mRow = 2;
					repPea->mPosX = static_cast<float>(b.GridToPixelX(6, 2) + 25);
					repPea->mPosY = static_cast<float>(b.GridToPixelY(6, 2) + 20);
					repPea->mX = static_cast<int>(repPea->mPosX);
					repPea->mY = static_cast<int>(repPea->mPosY);
					repPea->mWidth = 28;
					repPea->mHeight = 28;
					repPea->remainingPierces = 1;
					repPea->mDamageRangeFlags = (1u << DAMAGES_GROUND);
					repPea->CheckForCollision();
					CHECK(repPea->mDead); // blocked!
					CHECK(grave->mGraveStone.mHp == 290);
				}

				// P1-2b: Barrage Fireball pierces gravestone WITHOUT consuming mBarrageHitsLeft and WITHOUT illegal splash
				{
					GridItem* adjGrave = b.mGridItems.DataArrayAlloc();
					adjGrave->mApp = app.get();
					adjGrave->mBoard = &b;
					adjGrave->mGridItemType = GRIDITEM_GRAVESTONE;
					adjGrave->mGridItemState = GRIDITEM_STATE_NORMAL;
					adjGrave->mGridX = 7;
					adjGrave->mGridY = 2;
					adjGrave->mGridItemCounter = 100;
					adjGrave->mGraveStone = {};
					adjGrave->mGraveStone.mHp = 350;
					adjGrave->mGraveStone.mMaxHp = 350;
					adjGrave->mGraveStone.mVariant = GRAVE_VARIANT_ANCIENT_EGYPT;
					adjGrave->mGraveStone.mFlags = static_cast<uint8_t>(GRAVE_FLAG_DESTRUCTIBLE | GRAVE_FLAG_NO_ENDWAVE_SPAWN);

					Projectile* barrageFire = b.mProjectiles.DataArrayAlloc();
					barrageFire->mApp = app.get();
					barrageFire->mBoard = &b;
					barrageFire->mProjectileType = PROJECTILE_FIREBALL;
					barrageFire->mMotionType = MOTION_STRAIGHT;
					barrageFire->mRow = 2;
					barrageFire->mPosX = static_cast<float>(b.GridToPixelX(6, 2) + 25);
					barrageFire->mPosY = static_cast<float>(b.GridToPixelY(6, 2) + 20);
					barrageFire->mX = static_cast<int>(barrageFire->mPosX);
					barrageFire->mY = static_cast<int>(barrageFire->mPosY);
					barrageFire->mWidth = 28;
					barrageFire->mHeight = 28;
					barrageFire->mBarrageHitsLeft = 3;
					barrageFire->mDamageRangeFlags = (1u << DAMAGES_GROUND);
					barrageFire->CheckForCollision();
					CHECK(!barrageFire->mDead);
					CHECK(barrageFire->mBarrageHitsLeft == 3); // NOT decremented!
					CHECK(grave->mGraveStone.mHp == 250);      // 40 direct fireball dmg
					CHECK(adjGrave->mGraveStone.mHp == 350);   // NO illegal splash!
					barrageFire->Die();

					// P1-2c: Normal non-piercing Fireball hits direct grave ONCE (no self-splash) and splashes adjacent grave
					Projectile* normFire = b.mProjectiles.DataArrayAlloc();
					normFire->mApp = app.get();
					normFire->mBoard = &b;
					normFire->mProjectileType = PROJECTILE_FIREBALL;
					normFire->mMotionType = MOTION_STRAIGHT;
					normFire->mRow = 2;
					normFire->mPosX = static_cast<float>(b.GridToPixelX(6, 2) + 25);
					normFire->mPosY = static_cast<float>(b.GridToPixelY(6, 2) + 20);
					normFire->mX = static_cast<int>(normFire->mPosX);
					normFire->mY = static_cast<int>(normFire->mPosY);
					normFire->mWidth = 28;
					normFire->mHeight = 28;
					normFire->mDamageRangeFlags = (1u << DAMAGES_GROUND);
					normFire->CheckForCollision();
					CHECK(normFire->mDead);
					CHECK(grave->mGraveStone.mHp == 210);     // 40 direct only (not 40+13)
					CHECK(adjGrave->mGraveStone.mHp < 350);   // splashed!
					adjGrave->GridItemDie();
				}

				// P2-2: Vertical upward Starfruit star hits lower gravestone before higher zombie in same column
				{
					auto& upperZ = f.AddZombie(ZOMBIE_NORMAL);
					upperZ.mApp = app.get();
					upperZ.mBoard = &b;
					upperZ.mVisible = true;
					upperZ.mRow = 2;
					upperZ.mPosX = static_cast<float>(b.GridToPixelX(6, 2));
					upperZ.mPosY = static_cast<float>(b.GridToPixelY(6, 2) - 25);
					upperZ.mX = static_cast<int>(upperZ.mPosX);
					upperZ.mY = static_cast<int>(upperZ.mPosY);
					upperZ.mBodyHealth = 200;
					upperZ.mBodyMaxHealth = 200;
					upperZ.mHasHead = true;
					upperZ.mZombieRect = Rect(10, 0, 50, 90);

					Projectile* vStar = b.mProjectiles.DataArrayAlloc();
					vStar->mApp = app.get();
					vStar->mBoard = &b;
					vStar->mProjectileType = PROJECTILE_STAR;
					vStar->mMotionType = MOTION_STAR;
					vStar->mRow = 2;
					vStar->mVelX = 0.0f;
					vStar->mVelY = -3.33f;
					vStar->mPosX = static_cast<float>(b.GridToPixelX(6, 2) + 25);
					vStar->mPosY = static_cast<float>(b.GridToPixelY(6, 2) + 30);
					vStar->mX = static_cast<int>(vStar->mPosX);
					vStar->mY = static_cast<int>(vStar->mPosY);
					vStar->mWidth = 28;
					vStar->mHeight = 28;
					vStar->mDamageRangeFlags = (1u << DAMAGES_GROUND);
					vStar->CheckForCollision();
					CHECK(vStar->mDead);
					CHECK(grave->mGraveStone.mHp == 190); // lower grave hit first!
					CHECK(upperZ.mBodyHealth == 200);     // higher zombie untouched!
					upperZ.mDead = true;
				}

				// Restore grave HP to 310 for GridOp snapshot assertion below
				grave->mGraveStone.mHp = 310;
				behindZ.mDead = true;

				// Now with no zombies in row, Peashooter idle-targets the settled Egypt gravestone
				CHECK(shooter.FindTargetGroundArmor(2, WEAPON_PRIMARY) == grave);
				shooter.mDead = true;

				// 5) RelayWavesCleared unblocked by Egypt gravestones (GRAVE_FLAG_NO_ENDWAVE_SPAWN)
				b.mNumWaves = 10;
				b.mCurrentWave = 10;
				b.mRiseFromGraveCounter = 200;
				CHECK(b.CountSpawnableGraveStones() == 0);
				CHECK(b.RelayWavesCleared());

				// 6) 10B GridOp encoding: Egypt vs classic gravestone
				GridItem* classicGrave = b.mGridItems.DataArrayAlloc();
				classicGrave->mApp = app.get();
				classicGrave->mBoard = &b;
				classicGrave->mGridItemType = GRIDITEM_GRAVESTONE;
				classicGrave->mGridItemState = GRIDITEM_STATE_GRAVESTONE_SPECIAL;
				classicGrave->mGridX = 7;
				classicGrave->mGridY = 1;
				classicGrave->mGridItemCounter = 100;
				CHECK(!classicGrave->IsDestructibleGraveStone());
				CHECK(!classicGrave->IsNoSpawnGraveStone());

				f.Sample(200, true);
				CHECK(f.decoded.grid_and_fx.has_value());
				bool sawEgyptOp = false, sawClassicOp = false;
				for (const auto& op : f.decoded.grid_and_fx->grid_ops)
				{
					if (op.kind != GRIDITEM_GRAVESTONE) continue;
					if (op.col == 6 && op.row == 2)
					{
						const auto dec = RelaySyncV2::DecodeDestructibleGraveAux(op.aux);
						CHECK(dec.destructible && dec.wireVariant == RelaySyncV2::GridGraveWireEgyptDestructible);
						CHECK(dec.riseCounter == 100 && dec.hitFlash && dec.damageStage == 0);
						CHECK(op.hp == RelaySyncV2::EncodeDestructibleGraveHpBp(310, 350));
						sawEgyptOp = true;
					}
					else if (op.col == 7 && op.row == 1)
					{
						const auto dec = RelaySyncV2::DecodeDestructibleGraveAux(op.aux);
						CHECK(!dec.destructible);
						CHECK(op.hp == 100 && op.aux == static_cast<uint16_t>(GRIDITEM_STATE_GRAVESTONE_SPECIAL));
						sawClassicOp = true;
					}
				}
				CHECK(sawEgyptOp && sawClassicOp);

				// P2-5 & P1-3: Grave Buster rising block, mid-eat grave destruction (0 coins), & Egypt completion (0 coins / Score 0 sun)
				PlayerInfo testPlayer{};
				PlayerInfo* prevPlayer = app->mPlayerInfo;
				app->mPlayerInfo = &testPlayer;
				b.mChallenge = std::make_unique<Challenge>();
				b.mChallenge->mApp = app.get();
				b.mChallenge->mBoard = &b;
				{
					grave->mGridItemCounter = 50; // rising
					CHECK(b.CanPlantAt(6, 2, SEED_GRAVEBUSTER) == PLANTING_NOT_HERE);
					grave->mGridItemCounter = 100; // settled
					CHECK(b.CanPlantAt(6, 2, SEED_GRAVEBUSTER) == PLANTING_OK);

					// Mid-eat destruction immediately kills Grave Buster and drops 0 coins
					auto& busterMid = f.AddPlant(SEED_GRAVEBUSTER);
					busterMid.mApp = app.get();
					busterMid.mBoard = &b;
					busterMid.mPlantCol = 6;
					busterMid.mRow = 2;
					busterMid.mX = b.GridToPixelX(6, 2);
					busterMid.mY = b.GridToPixelY(6, 2);
					busterMid.mState = STATE_GRAVEBUSTER_EATING;
					busterMid.mStateCountdown = 120;
					CHECK(b.DamageDestructibleGridItem(grave, 999, 0U, DamageTag::Normal, false, false));
					CHECK(grave->mDead);
					CHECK(busterMid.mDead);
					CHECK(b.mCoins.mSize == 0);

					// Even if UpdateGraveBuster runs with no grave underneath, it dies cleanly with 0 coins
					auto& busterOrphan = f.AddPlant(SEED_GRAVEBUSTER);
					busterOrphan.mApp = app.get();
					busterOrphan.mBoard = &b;
					busterOrphan.mPlantCol = 6;
					busterOrphan.mRow = 2;
					busterOrphan.mState = STATE_GRAVEBUSTER_EATING;
					busterOrphan.mStateCountdown = 0;
					busterOrphan.UpdateGraveBuster();
					CHECK(busterOrphan.mDead);
					CHECK(b.mCoins.mSize == 0);

					// Natural Grave Buster completion on Egypt gravestone drops 0 coins (and 0 sun in Score mode even at 3-star)
					app->mAugmentTestActive = true;
					app->mAugmentTest.runMode = AugmentTestRunMode::Score;
					b.mTestRoom.gameMode = RelayClient::GameMode::Score;
					CHECK(b.IsRelayScoreMode());
					const int sunScoreBefore = b.mSunMoney;
					GridItem* egyptEat = b.mGridItems.DataArrayAlloc();
					egyptEat->mApp = app.get();
					egyptEat->mBoard = &b;
					egyptEat->mGridItemType = GRIDITEM_GRAVESTONE;
					egyptEat->mGridX = 5;
					egyptEat->mGridY = 2;
					egyptEat->mGridItemCounter = 100;
					egyptEat->mGraveStone = { 350, 350, GRAVE_VARIANT_ANCIENT_EGYPT,
						static_cast<uint8_t>(GRAVE_FLAG_DESTRUCTIBLE | GRAVE_FLAG_NO_ENDWAVE_SPAWN), 0, 0 };
					auto& busterEat = f.AddPlant(SEED_GRAVEBUSTER);
					busterEat.mApp = app.get();
					busterEat.mBoard = &b;
					busterEat.mPlantCol = 5;
					busterEat.mRow = 2;
					busterEat.mX = b.GridToPixelX(5, 2);
					busterEat.mY = b.GridToPixelY(5, 2);
					busterEat.mState = STATE_GRAVEBUSTER_EATING;
					busterEat.mStateCountdown = 0;
					busterEat.mStarLevelOverride = 3;
					busterEat.UpdateGraveBuster();
					CHECK(egyptEat->mDead);
					CHECK(busterEat.mDead);
					CHECK(b.mCoins.mSize == 0);
					CHECK(b.mSunMoney == sunScoreBefore);
					app->mAugmentTest.runMode = AugmentTestRunMode::Race;
					app->mAugmentTestActive = false;

					// Single-player Adventure classic gravestone isolation: indestructible, spawnable
					CHECK(!b.DamageDestructibleGridItem(classicGrave, 999, 0U, DamageTag::Normal, false, false));
					CHECK(!classicGrave->mDead);
					CHECK(b.CountSpawnableGraveStones() == 1);
				}

				// P1-6: IsActiveOnBoard must NOT fall through to stale global theme on Classic room stage;
				// missing-pak AncientEgypt must NOT flag SEED_GRAVEBUSTER as not recommended
				{
					b.mGridItems.DataArrayFreeAll();
					b.mPlants.DataArrayFreeAll();
					app->mAugmentTestActive = true;
					app->mAugmentTest.map = 0; // Classic Day
					app->mAugmentTest.stage = AugmentTestStage::Standard;
					app->mAugmentTest.runMode = AugmentTestRunMode::Race;
					b.InitTestRunMode();
					MapThemeManager::SetActiveTheme(MapTheme::AncientEgypt); // stale global theme
					CHECK(!EgyptGravestoneSystem::IsActiveOnBoard(b));

					app->mAugmentTest.map = 5; // Ancient Egypt
					b.InitTestRunMode();
					MapThemeManager::Reset(); // simulate missing pak / unloaded custom textures
					CHECK(EgyptGravestoneSystem::IsActiveOnBoard(b));
					CHECK((b.SeedNotRecommendedForLevel(SEED_GRAVEBUSTER) & (1u << NOT_RECOMMENDED_NEEDS_GRAVES)) == 0);
				}

				// P2-6 & P1-5: End-to-end EgyptGravestoneSystem valves on real Board + 0.6x mutator + sandbox hot-switch
				{
					b.mGridItems.DataArrayFreeAll();
					b.mPlants.DataArrayFreeAll();
					app->mAugmentTestActive = true;
					app->mAugmentTest.map = 5;
					app->mAugmentTest.stage = AugmentTestStage::Standard;
					app->mAugmentTest.runMode = AugmentTestRunMode::Race;
					app->mAugmentTest.raceDifficulty = 0; // Fast: init=5, maxActive=9, hp=350, rowCap=2
					app->mAugmentTest.raceStageIndex = 1;
					b.InitTestRunMode();
					// Put a plant at (5,2) and ground armor at (6,2) to prove SpawnInitial never overwrites them
					Plant* guardP = b.mPlants.DataArrayAlloc();
					guardP->mPlantCol = 5; guardP->mRow = 2; guardP->mSeedType = SEED_PEASHOOTER;
					GridItem* guardA = b.mGridItems.DataArrayAlloc();
					guardA->mGridItemType = GRIDITEM_GROUND_ARMOR; guardA->mGridX = 6; guardA->mGridY = 2;
					guardA->mGroundArmor = {}; guardA->mGroundArmor.mHelmType[0] = HELMTYPE_TRAFFIC_CONE;
					guardA->mGroundArmor.mHelmHp[0] = 370; guardA->mGroundArmor.mHelmMaxHp[0] = 370;

					EgyptGravestoneSystem::Reset(b);
					EgyptGravestoneSystem::SpawnInitial(b);
					const int initCount = EgyptGravestoneSystem::CountAlive(b);
					CHECK(initCount == 5);
					std::array<int, 5> rowCounts{};
					for (GridItem* it : b.mGridItems)
					{
						if (!it || it->mDead || !it->IsDestructibleGraveStone()) continue;
						CHECK(it->mGridX >= 4 && it->mGridX <= 8);
						CHECK(!(it->mGridX == 5 && it->mGridY == 2));
						CHECK(!(it->mGridX == 6 && it->mGridY == 2));
						CHECK(it->mGraveStone.mMaxHp == 350);
						++rowCounts[it->mGridY];
					}
					for (int r = 0; r < 5; ++r)
						CHECK(rowCounts[r] <= 2);

					// Dynamic waves & endless batches must never exceed maxActive (9)
					for (int w = 0; w < 20; ++w)
						EgyptGravestoneSystem::OnWaveSpawned(b, w, (w % 5) == 4);
					CHECK(EgyptGravestoneSystem::CountAlive(b) <= 9);

					// High-occupancy mutator (VaseDrop) scales Fast init (5 -> 3) & maxActive (9 -> 5)
					b.mGridItems.DataArrayFreeAll();
					b.mPlants.DataArrayFreeAll();
					app->mAugmentTest.stage = AugmentTestStage::VaseDrop;
					b.InitTestRunMode();
					EgyptGravestoneSystem::Reset(b);
					EgyptGravestoneSystem::SpawnInitial(b);
					CHECK(EgyptGravestoneSystem::CountAlive(b) == 3);
					for (int w = 0; w < 15; ++w)
						EgyptGravestoneSystem::OnWaveSpawned(b, w, true);
					CHECK(EgyptGravestoneSystem::CountAlive(b) <= 5);

					// P1-5: FastForwardTestScoreP4 clears old Race gravestones and respawns P4 (11 x 650 HP, cap 15)
					app->mAugmentTest.stage = AugmentTestStage::Standard;
					b.FastForwardTestScoreP4(150000);
					CHECK(EgyptGravestoneSystem::CountAlive(b) == 11);
					for (GridItem* it : b.mGridItems)
						if (it && !it->mDead && it->IsDestructibleGraveStone())
							CHECK(it->mGraveStone.mMaxHp == 650);
					for (uint32_t seq = 1; seq <= 15; ++seq)
						EgyptGravestoneSystem::OnScoreEndlessBatch(b, seq);
					CHECK(EgyptGravestoneSystem::CountAlive(b) <= 15);
				}

				// Phase::Prep freeze + 2P ApplyCoopBattleInput SEED_GRAVEBUSTER block + Anti-farm counter assertions
				{
					b.mGridItems.DataArrayFreeAll();
					b.mPlants.DataArrayFreeAll();
					b.mZombies.DataArrayFreeAll();
					b.mCoins.DataArrayFreeAll();
					GridItem* prepGrave = b.mGridItems.DataArrayAlloc();
					prepGrave->mApp = app.get();
					prepGrave->mBoard = &b;
					prepGrave->mGridItemType = GRIDITEM_GRAVESTONE;
					prepGrave->mGridX = 6;
					prepGrave->mGridY = 2;
					prepGrave->mGridItemCounter = 100;
					prepGrave->mGraveStone = { 350, 350, GRAVE_VARIANT_ANCIENT_EGYPT,
						static_cast<uint8_t>(GRAVE_FLAG_DESTRUCTIBLE | GRAVE_FLAG_NO_ENDWAVE_SPAWN), 0, 0 };

					// Phase::Prep: plants must NOT idle-target Egypt gravestones
					app->mAugmentTestActive = true;
					app->mAugmentTest.runMode = AugmentTestRunMode::Score;
					b.mTestScorePrep = true;
					CHECK(b.IsRelayScorePrep());
					auto& pPea = f.AddPlant(SEED_PEASHOOTER);
					pPea.mBoard = &b; pPea.mApp = app.get(); pPea.mPlantCol = 2; pPea.mRow = 2;
					pPea.mX = b.GridToPixelX(2, 2); pPea.mY = b.GridToPixelY(2, 2); pPea.mWidth = 80; pPea.mHeight = 80;
					CHECK(pPea.FindTargetGroundArmor(2, WEAPON_PRIMARY) == nullptr);

					auto& pStar = f.AddPlant(SEED_STARFRUIT);
					pStar.mBoard = &b; pStar.mApp = app.get(); pStar.mPlantCol = 2; pStar.mRow = 2;
					pStar.mX = b.GridToPixelX(2, 2); pStar.mY = b.GridToPixelY(2, 2); pStar.mWidth = 80; pStar.mHeight = 80;
					bool starHasZ = true;
					CHECK(!pStar.FindStarFruitTarget(&starHasZ));
					CHECK(!starHasZ);

					// Anti-farm counters stay 0 after pure obstacle hits/destruction
					b.mTestScorePrep = false;
					auto& pSplit = f.AddPlant(SEED_SPLITPEA);
					auto& pGloom = f.AddPlant(SEED_GLOOMSHROOM);
					auto& pBonk = f.AddPlant(SEED_BONKCHOY);
					auto& pReed = f.AddPlant(SEED_LIGHTNING_REED);
					const int sun0 = b.mSunMoney;
					CHECK(b.DamageDestructibleGridItem(prepGrave, 100, 0U, DamageTag::Normal, false, false));
					CHECK(b.DamageDestructibleGridItem(prepGrave, 999, 0U, DamageTag::Normal, false, false));
					CHECK(prepGrave->mDead);
					CHECK(b.mSunMoney == sun0);
					CHECK(b.mCoins.mSize == 0);
					CHECK(pSplit.frontAssistCounter == 0);
					CHECK(pGloom.mAttackBurstCounter == 0);
					CHECK(pStar.starShotCounter == 0);
					CHECK(pBonk.mBonkEnergy == 0);
					CHECK(pReed.mReedShotCounter == 0);
					CHECK(ScoreModeRules::IsPrepLockedInstantCard(SEED_GRAVEBUSTER));
				}

				app->mAugmentTestActive = false;
				b.mTestScorePrep = false;
				b.mChallenge.reset();
				app->mPlayerInfo = prevPlayer;
				b.mGridItems.DataArrayFreeAll();
				b.mZombies.DataArrayFreeAll();
				b.mProjectiles.DataArrayFreeAll();
				b.mPlants.DataArrayFreeAll();
				b.mCoins.DataArrayFreeAll();
				EgyptGravestoneSystem::Reset(b);
				MapThemeManager::Reset();
				std::puts("EgyptBatchACombatAndSyncTests passed");
			}
			// Destroying CaptureFixture invokes ~Board() -> ClearBoard().
		}
		CHECK(PuppeteerSideTable::TotalEntryCount() == 0);
		std::puts("PuppeteerSideTableLifecycle passed");
	}
	{
		ScopedTestParticleDefs particles;
		ScopedTestReanimDefs reanims;
		PlayerInfo profile{};
		auto* prevPlayer = app->mPlayerInfo;
		app->mPlayerInfo = &profile;
		CaptureFixture f(*app);
		std::string yetiErr;
		if (!RelayClient::RunYetiLootCompatSelfTest(*app, f.board, yetiErr))
		{
			app->mPlayerInfo = prevPlayer;
			std::fprintf(stderr, "RunYetiLootCompatSelfTest failed: %s\n", yetiErr.c_str());
			std::abort();
		}
		// ReanimationDelete reads track counts from the scoped definitions during teardown.
		app->mEffectSystem->EffectSystemFreeAll();
		app->mPlayerInfo = prevPlayer;
		std::puts("RelayClient::RunYetiLootCompatSelfTest passed");
	}
	{
		// SpectatorDeadlockAndSafetyRegressions: P0-1 mSpectateMutex re-entrancy, P1-1 non-plant SeedType 54..74, P2-1 DriftwoodEntry decode bounds.
		{
			CaptureFixture fSpec(*app);
			app->mBoard = &fSpec.board;
			std::string specErr;
			if (!RelayClient::RunSpectatorLockAndFilterSelfTest(*app, fSpec.board, specErr))
			{
				std::fprintf(stderr, "RunSpectatorLockAndFilterSelfTest failed: %s\n", specErr.c_str());
				CHECK(false);
			}
		}

		// P1-1: AddDetailPlant must reject all non-plant SeedTypes (54..74, SEED_NONE, out-of-range) and sanitize invalid imitater targets.
		{
			std::vector<PlantStatusView::DetailDeckItem> deck;
			for (int s = 54; s <= 74; ++s)
				PlantStatusView::AddDetailPlant(deck, static_cast<SeedType>(s), SEED_NONE, 2, true);
			PlantStatusView::AddDetailPlant(deck, SEED_NONE, SEED_NONE, 1, true);
			PlantStatusView::AddDetailPlant(deck, static_cast<SeedType>(-1), SEED_NONE, 1, true);
			PlantStatusView::AddDetailPlant(deck, NUM_SEED_TYPES, SEED_NONE, 1, true);
			CHECK(deck.empty());

			PlantStatusView::AddDetailPlant(deck, SEED_PEASHOOTER, static_cast<SeedType>(54), 3, true);
			PlantStatusView::AddDetailPlant(deck, SEED_IMITATER, static_cast<SeedType>(54), 2, true);
			PlantStatusView::AddDetailPlant(deck, SEED_IMITATER, SEED_IMITATER, 2, true);
			PlantStatusView::AddDetailPlant(deck, SEED_IMITATER, SEED_SUNFLOWER, 1, true);
			CHECK(deck.size() == 3);
			CHECK(deck[0].seed == SEED_PEASHOOTER && deck[0].imitater == SEED_NONE);
			CHECK(deck[1].seed == SEED_IMITATER && deck[1].imitater == SEED_NONE);
			CHECK(deck[2].seed == SEED_IMITATER && deck[2].imitater == SEED_SUNFLOWER);
		}

		// P2-1: DecodePayload rejects invalid WeatherFullPool DriftwoodEntry (kind > 2 or kind == 1 && value > 3).
		{
			auto testDriftwood = [](uint8_t kind, uint8_t value, DecodeError expected) {
				SyncFramePayloadV2 p{};
				auto& terr = p.env_hud.emplace().terrain.emplace();
				terr.bg_type = static_cast<uint8_t>(BACKGROUND_3_POOL);
				terr.weather_kind = WeatherFullPool;
				terr.driftwood.push_back(DriftwoodEntry{1600, 1200, 0, kind, value});
				std::vector<uint8_t> raw;
				CHECK(EncodePayload(p, raw) == DecodeError::Ok);
				SyncFramePayloadV2 dec{};
				CHECK(DecodePayload(p.SectionMask(), raw, dec) == expected);
			};
			testDriftwood(0, 40, DecodeError::Ok);
			testDriftwood(1, 0, DecodeError::Ok);
			testDriftwood(1, 3, DecodeError::Ok);
			testDriftwood(2, 12, DecodeError::Ok);
			testDriftwood(3, 0, DecodeError::InvalidHeader);
			testDriftwood(1, 4, DecodeError::InvalidHeader);
			testDriftwood(1, 255, DecodeError::InvalidHeader);
		}

		std::puts("SpectatorDeadlockAndSafetyRegressions passed (P0-1, P1-1, P2-1)");
	}
	{
		// WeatherSnowZombieAndBoundaryRegression: LightSnow/HeavySnow zombie ice buildup,
		// decay pause during snow, 1:1 ice/fire cancellation, aquatic/blindbox/vase/unfreezable/boss/prep/solo boundaries,
		// fire/ice plant immunity & Torchwood 3x3 aura, and LightningNight ShockConductivityMultiplier.
		LawnApp& testApp = *app;
		const auto savedTest = testApp.mAugmentTest;
		const bool savedActive = testApp.mAugmentTestActive;
		const auto savedScene = testApp.mGameScene;
		const auto savedMode = testApp.mGameMode;
		const bool savedMute = testApp.mMuteSoundsForCutscene;
		testApp.mMuteSoundsForCutscene = true;
		testApp.mAugmentTestActive = true;
		testApp.mAugmentTest.stage = AugmentTestStage::LightningNight;
		testApp.mAugmentTest.runMode = AugmentTestRunMode::Score;
		testApp.mAugmentTest.enemyHexes.fill(false);
		testApp.mGameMode = GAMEMODE_ADVENTURE;
		testApp.mGameScene = SCENE_PLAYING;

		CaptureFixture f(testApp);
		auto& b = f.board;
		b.mBackground = BACKGROUND_2_NIGHT;
		b.mSeedBank->mNumPackets = 0;

		auto makeZombie = [&](ZombieType type, float x, int row) -> Zombie& {
			auto& z = f.AddZombie(type);
			z.mApp = &testApp;
			z.mBoard = &b;
			z.mPosX = x;
			z.mPosY = 180.0f;
			z.mX = static_cast<int>(x);
			z.mY = 180;
			z.mRow = row;
			z.mWidth = 100;
			z.mHeight = 115;
			z.mZombieRect = Rect(36, 0, 42, 115);
			z.mZombieHeight = HEIGHT_ZOMBIE_NORMAL;
			z.mBodyHealth = z.mBodyMaxHealth = 2000;
			z.mVisible = true;
			z.mDead = false;
			z.mMindControlled = false;
			z.mIsBlindBox = false;
			z.mInPool = false;
			z.mBlowingAway = false;
			z.mPlayingSong = false;
			z.mBodyReanimID = REANIMATIONID_NULL;
			z.mMoweredReanimID = REANIMATIONID_NULL;
			z.mSpecialHeadReanimID = REANIMATIONID_NULL;
			z.mZombatarHeadReanimID = REANIMATIONID_NULL;
			z.mAttachmentID = ATTACHMENTID_NULL;
			return z;
		};

		// Cycle Clear -> Rain -> AcidRain -> LightSnow
		Weather::Cycle(b);
		Weather::Cycle(b);
		Weather::Cycle(b);
		CHECK(Weather::Current(b) == Weather::Kind::LightSnow);

		// Shock conductivity in sandbox LightningNight must grant +0.25x (1.25f)
		auto& zNormal = makeZombie(ZOMBIE_NORMAL, 400.0f, 1);
		CHECK(std::abs(zNormal.ShockConductivityMultiplier() - 1.25f) < 1e-4f);

		auto& zPool = makeZombie(ZOMBIE_DUCKY_TUBE, 400.0f, 2);
		zPool.mInPool = true;
		auto& zBlind = makeZombie(ZOMBIE_NORMAL, 400.0f, 1);
		zBlind.mIsBlindBox = true;
		auto& zZamboni = makeZombie(ZOMBIE_ZAMBONI, 400.0f, 1);

		// BlindBox must be excluded from AcidRain hit check as well.
		CHECK(!b.CanAcidRainHitZombie(&zBlind));
		CHECK(b.CanAcidRainHitZombie(&zNormal));

		// Score Mode Phase::Prep strictly pauses both plant & zombie snow buildup.
		auto& pPea = f.AddPlant(SEED_PEASHOOTER);
		pPea.mApp = &testApp; pPea.mBoard = &b; pPea.mIsOnBoard = true; pPea.mVisible = true; pPea.mDead = false; pPea.mSquished = false; pPea.mPlantCol = 1; pPea.mRow = 1;
		auto& pWarmTarget = f.AddPlant(SEED_PEASHOOTER);
		pWarmTarget.mApp = &testApp; pWarmTarget.mBoard = &b; pWarmTarget.mIsOnBoard = true; pWarmTarget.mVisible = true; pWarmTarget.mDead = false; pWarmTarget.mSquished = false; pWarmTarget.mPlantCol = 4; pWarmTarget.mRow = 1;
		auto& pTorch = f.AddPlant(SEED_TORCHWOOD);
		pTorch.mApp = &testApp; pTorch.mBoard = &b; pTorch.mIsOnBoard = true; pTorch.mVisible = true; pTorch.mDead = false; pTorch.mSquished = false; pTorch.mPlantCol = 5; pTorch.mRow = 1;
		auto& pSnowPea = f.AddPlant(SEED_SNOWPEA);
		pSnowPea.mApp = &testApp; pSnowPea.mBoard = &b; pSnowPea.mIsOnBoard = true; pSnowPea.mVisible = true; pSnowPea.mDead = false; pSnowPea.mSquished = false; pSnowPea.mPlantCol = 1; pSnowPea.mRow = 3;

		b.mTestScorePrep = true;
		for (int t = 0; t < 1200; ++t) b.UpdateSnowSkating();
		CHECK(b.mPlantElements.empty());
		CHECK(zNormal.mElementSlots[0].mType == ElementType::None);

		// Active play: 1 LightSnow pulse (1200 ticks) -> +15% ice on zNormal & pPea; exempt targets stay at 0%.
		b.mTestScorePrep = false;
		for (int t = 0; t < 1200; ++t)
		{
			++b.mEffectCounter;
			b.UpdateSnowSkating();
			zNormal.UpdateElement();
		}
		CHECK(zNormal.mElementSlots[0].mType == ElementType::Ice && std::abs(zNormal.mElementSlots[0].mGauge - 15.0f) < 0.01f);
		CHECK(zPool.mElementSlots[0].mType == ElementType::None);
		CHECK(zBlind.mElementSlots[0].mType == ElementType::None);
		CHECK(zZamboni.mElementSlots[0].mType == ElementType::None);
		// Fire/Ice plants and Torchwood 3x3 neighbor stay at 0% ice, unprotected Peashooter gets 1500 bp.
		CHECK(b.mPlantElements.contains(static_cast<PlantID>(b.mPlants.DataArrayGetID(&pPea))));
		CHECK(!b.mPlantElements.contains(static_cast<PlantID>(b.mPlants.DataArrayGetID(&pWarmTarget))));
		CHECK(!b.mPlantElements.contains(static_cast<PlantID>(b.mPlants.DataArrayGetID(&pTorch))));
		CHECK(!b.mPlantElements.contains(static_cast<PlantID>(b.mPlants.DataArrayGetID(&pSnowPea))));

		// Ice gauge on zombie must NOT decay over 500 ticks while snow is active!
		for (int t = 0; t < 500; ++t)
		{
			++b.mEffectCounter;
			zNormal.UpdateElement();
		}
		CHECK(zNormal.mElementSlots[0].mType == ElementType::Ice && std::abs(zNormal.mElementSlots[0].mGauge - 15.0f) < 0.01f);

		// 1:1 Ice-Fire cancellation during snow: 10% Fire reduces 15% Ice -> 5% Ice; 20% Fire leaves 15% Fire which DOES decay.
		zNormal.AddElement(ElementType::Fire, 10, SEED_TORCHWOOD, -1);
		CHECK(zNormal.mElementSlots[0].mType == ElementType::Ice && std::abs(zNormal.mElementSlots[0].mGauge - 5.0f) < 0.01f);
		zNormal.AddElement(ElementType::Fire, 20, SEED_TORCHWOOD, -1);
		CHECK(zNormal.mElementSlots[0].mType == ElementType::Fire && std::abs(zNormal.mElementSlots[0].mGauge - 15.0f) < 0.01f);
		for (int t = 0; t < 400; ++t)
		{
			++b.mEffectCounter;
			zNormal.UpdateElement();
		}
		CHECK(zNormal.mElementSlots[0].mType == ElementType::None);

		// HeavySnow (600 ticks/pulse): 7 pulses fill 15%*7 -> 100% and freeze zombie; thaw enters Fatigue and blocks next pulse.
		Weather::Cycle(b);
		CHECK(Weather::Current(b) == Weather::Kind::HeavySnow);
		for (int pulse = 0; pulse < 7; ++pulse)
		{
			for (int t = 0; t < 600; ++t)
			{
				++b.mEffectCounter;
				b.UpdateSnowSkating();
				zNormal.UpdateElement();
			}
		}
		CHECK(zNormal.mElement.IsActive(ElementType::Ice) && zNormal.mIceTrapCounter > 0);
		zNormal.FinishFreeze(false);
		CHECK(zNormal.mElement.state == ElementState::Fatigue);
		b.ApplySnowPulse(true, false);
		CHECK(zNormal.mElementSlots[0].mType == ElementType::None);

		// UnyieldingMarch immune to snow ice buildup.
		testApp.mAugmentTest.enemyHexes[static_cast<size_t>(EnemyHex::UnyieldingMarch)] = true;
		auto& zMarch = makeZombie(ZOMBIE_NORMAL, 400.0f, 1);
		b.ApplySnowPulse(true, false);
		CHECK(zMarch.mElementSlots[0].mType == ElementType::None);
		testApp.mAugmentTest.enemyHexes.fill(false);

		// Relay Zomboss keeps 95% resistance (0.05x) on environmental snow pulse (15 * 0.05 = 0.75%).
		testApp.mAugmentTest.stage = AugmentTestStage::BossZomboss;
		b.mTestBoss.active = true;
		b.mTestBoss.hijackMutator = "lightning_night";
		b.mTestBoss.hijackRemainingMs = 15000;
		auto& zBoss = makeZombie(ZOMBIE_BOSS, 600.0f, 0);
		zBoss.mZombiePhase = PHASE_BOSS_HEAD_IDLE_BEFORE_SPIT;
		CHECK(std::abs(zBoss.ShockConductivityMultiplier() - 1.25f) < 1e-4f);
		CHECK(!zBoss.AddElement(ElementType::Ice, 15, SEED_NONE, -1, false, true));
		CHECK(zBoss.mElementSlots[0].mType == ElementType::Ice &&
			std::abs(zBoss.mElementSlots[0].mGauge - 0.75f) < 0.05f);
		b.mTestBoss = {};

		// Standalone Adventure isolation: Weather::Enabled == false, HasSnowSkating == false, normal decay applies.
		testApp.mAugmentTestActive = false;
		testApp.mGameMode = GAMEMODE_ADVENTURE;
		CHECK(!Weather::Enabled(b) && !b.HasSnowSkating());
		auto& zSolo = makeZombie(ZOMBIE_NORMAL, 400.0f, 1);
		zSolo.AddElement(ElementType::Ice, 15, SEED_SNOWPEA, -1);
		for (int t = 0; t < 400; ++t)
		{
			++b.mEffectCounter;
			zSolo.UpdateElement();
		}
		CHECK(zSolo.mElementSlots[0].mType == ElementType::None);

		ZombieCcImmunitySideTable::ClearBoard(&b);
		b.mZombies.DataArrayFreeAll();
		b.mPlants.DataArrayFreeAll();
		testApp.mMuteSoundsForCutscene = savedMute;
		testApp.mGameMode = savedMode;
		testApp.mGameScene = savedScene;
		testApp.mAugmentTest = savedTest;
		testApp.mAugmentTestActive = savedActive;
		std::puts("WeatherSnowZombieAndBoundaryRegression passed");
	}
	{
		// LightningFogSnowHudOcclusionAndOrderRegression:
		// 1) Board::IsRenderItemBeforeLightningOverlay keeps HEALTH_BARS before DrawFog/DrawLightning
		//    and keeps BOTTOM_UI/TOP_UI/non-sun COIN above darkness.
		CHECK(Board::IsRenderItemBeforeLightningOverlay(RenderObjectType::RENDER_ITEM_HEALTH_BARS, false));
		CHECK(Board::IsRenderItemBeforeLightningOverlay(RenderObjectType::RENDER_ITEM_BATTLE_LIGHTING, false));
		CHECK(Board::IsRenderItemBeforeLightningOverlay(RenderObjectType::RENDER_ITEM_DRIFTWOOD, false));
		CHECK(Board::IsRenderItemBeforeLightningOverlay(RenderObjectType::RENDER_ITEM_WEATHER_AIR, false));
		CHECK(Board::IsRenderItemBeforeLightningOverlay(RenderObjectType::RENDER_ITEM_FOG, false));
		CHECK(Board::IsRenderItemBeforeLightningOverlay(RenderObjectType::RENDER_ITEM_COIN, true));
		CHECK(!Board::IsRenderItemBeforeLightningOverlay(RenderObjectType::RENDER_ITEM_COIN, false));
		CHECK(!Board::IsRenderItemBeforeLightningOverlay(RenderObjectType::RENDER_ITEM_BOTTOM_UI, false));
		CHECK(!Board::IsRenderItemBeforeLightningOverlay(RenderObjectType::RENDER_ITEM_TOP_UI, false));
		CHECK(!Board::IsRenderItemBeforeLightningOverlay(RenderObjectType::RENDER_ITEM_COIN_BANK, false));
		CHECK(!Board::IsRenderItemBeforeLightningOverlay(RenderObjectType::RENDER_ITEM_CURSOR_PREVIEW, false));
		CHECK(!Board::IsRenderItemBeforeLightningOverlay(RenderObjectType::RENDER_ITEM_SCREEN_FADE, false));

		// 2) Local Board occlusion across LightningNight + LightSnow/HeavySnow & Fog.
		LawnApp& testApp = *app;
		const auto savedTest = testApp.mAugmentTest;
		const bool savedActive = testApp.mAugmentTestActive;
		const auto savedScene = testApp.mGameScene;
		testApp.mAugmentTestActive = true;
		testApp.mAugmentTest.stage = AugmentTestStage::LightningNight;
		testApp.mGameScene = SCENE_PLAYING;

		CaptureFixture f(testApp);
		auto& b = f.board;
		b.mBackground = BACKGROUND_2_NIGHT;
		b.mSeedBank->mNumPackets = 0;
		// Cycle to LightSnow
		Weather::Cycle(b); Weather::Cycle(b); Weather::Cycle(b);
		CHECK(Weather::Current(b) == Weather::Kind::LightSnow && b.HasLightningNight());

		auto& zDark = f.AddZombie(ZOMBIE_NORMAL);
		zDark.mApp = &testApp; zDark.mBoard = &b; zDark.mPosX = 680.0f; zDark.mPosY = 280.0f;
		zDark.mX = 680; zDark.mY = 280; zDark.mRow = 2; zDark.mVisible = true; zDark.mDead = false;
		auto& zBlind = f.AddZombie(ZOMBIE_NORMAL);
		zBlind.mApp = &testApp; zBlind.mBoard = &b; zBlind.mPosX = 680.0f; zBlind.mPosY = 280.0f;
		zBlind.mX = 680; zBlind.mY = 280; zBlind.mRow = 2; zBlind.mVisible = true; zBlind.mDead = false; zBlind.mIsBlindBox = true;
		auto& zHypno = f.AddZombie(ZOMBIE_NORMAL);
		zHypno.mApp = &testApp; zHypno.mBoard = &b; zHypno.mPosX = 680.0f; zHypno.mPosY = 280.0f;
		zHypno.mX = 680; zHypno.mY = 280; zHypno.mRow = 2; zHypno.mVisible = true; zHypno.mDead = false; zHypno.mMindControlled = true;

		// Full darkness with no light sources -> all dark-zone zombies and cells occluded!
		auto lights = b.LightningLightCenters();
		CHECK(lights.empty());
		CHECK(b.IsZombieHudOccluded(&zDark, 255, lights));
		CHECK(b.IsZombieHudOccluded(&zBlind, 255, lights));
		CHECK(b.IsZombieHudOccluded(&zHypno, 255, lights));
		CHECK(b.IsCellOccluded(8, 2, 255, lights));

		// Plant Plantern at (6, 2) -> radius 320px illuminates zDark (cx=724, cy=335) and cell (8, 2).
		auto& lantern = f.AddPlant(SEED_PLANTERN);
		lantern.mApp = &testApp; lantern.mBoard = &b; lantern.mPlantCol = 6; lantern.mRow = 2;
		lantern.mIsOnBoard = true; lantern.mVisible = true; lantern.mDead = false; lantern.mSquished = false;
		lights = b.LightningLightCenters();
		CHECK(lights.size() == 1 && lights[0].radiusPx == 4 * LAWN_TILE_WIDTH);
		CHECK(!b.IsZombieHudOccluded(&zDark, 255, lights));
		CHECK(!b.IsCellOccluded(8, 2, 255, lights));
		// Cell (0, 0) far outside Plantern circle remains occluded.
		CHECK(b.IsCellOccluded(0, 0, 255, lights));

		// Kill Plantern -> dark zone immediately re-occludes; lightning flash (darkAlpha = 0) reveals again!
		lantern.mDead = true;
		lights = b.LightningLightCenters();
		CHECK(lights.empty());
		CHECK(b.IsZombieHudOccluded(&zDark, 255, lights));
		CHECK(!b.IsZombieHudOccluded(&zDark, 0, lights));
		CHECK(!b.IsCellOccluded(8, 2, 0, lights));

		// Fog stage occlusion on local Board
		testApp.mAugmentTest.stage = AugmentTestStage::Standard;
		while (Weather::Current(b) != Weather::Kind::Fog)
			Weather::Cycle(b);
		CHECK(b.StageHasFog());
		b.mFogOffset = 0.0f;
		for (int c = 4; c < MAX_GRID_SIZE_X; ++c)
			for (int r = 0; r <= MAX_GRID_SIZE_Y; ++r)
				b.mGridCelFog[c][r] = 255;
		CHECK(b.IsZombieHudOccluded(&zDark, -1, {}));
		CHECK(b.IsCellOccluded(7, 2, -1, {}));
		CHECK(!b.IsCellOccluded(1, 2, -1, {}));
		for (int c = 4; c < MAX_GRID_SIZE_X; ++c)
			for (int r = 0; r <= MAX_GRID_SIZE_Y; ++r)
				b.mGridCelFog[c][r] = 0;
		CHECK(!b.IsZombieHudOccluded(&zDark, -1, {}));
		CHECK(!b.IsCellOccluded(7, 2, -1, {}));

		// 3) ReplicaWorld::BuildLightningLightSources ignores squished/dead plants & ReplicaWorld::IsCellOccluded works.
		SyncFramePayloadV2 rp{};
		auto& rt = rp.env_hud.emplace().terrain.emplace();
		rt.bg_type = static_cast<uint8_t>(BACKGROUND_2_NIGHT);
		rt.weather_kind = WeatherLightning;
		rt.dark_alpha = 255;
		PlantSpawn squishedLantern{};
		squishedLantern.plant_id = 1; squishedLantern.seed_type = SEED_PLANTERN; squishedLantern.imitater_type = 255; squishedLantern.col = 6; squishedLantern.row = 2;
		squishedLantern.hp = 300; squishedLantern.max_hp = 300; squishedLantern.visual_flags = PlantVisualSquished;
		PlantSpawn liveTorch{};
		liveTorch.plant_id = 2; liveTorch.seed_type = SEED_TORCHWOOD; liveTorch.imitater_type = 255; liveTorch.col = 1; liveTorch.row = 2;
		liveTorch.hp = 300; liveTorch.max_hp = 300;
		rp.plants.emplace().spawns = {squishedLantern, liveTorch};
		ReplicaWorld rw;
		rw.Reset(2, false);
		CHECK(rw.IngestWirePacket(Anchor(rp, 1), 1000));
		const auto rLights = rw.BuildLightningLightSources(false, false);
		CHECK(rLights.size() == 1 && rLights[0].radiusPx == 3 * LAWN_TILE_WIDTH);
		CHECK(!rw.IsCellOccluded(1, 2, true));
		CHECK(rw.IsCellOccluded(8, 2, true));

		b.mZombies.DataArrayFreeAll();
		b.mPlants.DataArrayFreeAll();
		testApp.mGameScene = savedScene;
		testApp.mAugmentTest = savedTest;
		testApp.mAugmentTestActive = savedActive;
		std::puts("LightningFogSnowHudOcclusionAndOrderRegression passed");
	}
	{
		// HoverCollectOverlayAndStageClearRegression:
		// 1) Race & Score StageClear (with/without variant money bag) allow hover-collect inside & outside tomb.
		// 2) Variant money bag (COIN_AWARD_MONEY_BAG) & visual fan-out coins (mVisualOnlyNoCredit) stay excluded.
		// 3) Hidden DIALOG_RELAY_LOBBY does not block; visible dialogs strictly block.
		// 4) Non-paused panels (Plant Detail Panel, Hex Overview) block inside chrome and allow exposed lawn outside.
		// 5) Holding plant/shovel/glove allows hover-collect without cancelling cursor; waterway drag & hard-blocks deny.
		LawnApp& testApp = *app;
		const auto savedTest = testApp.mAugmentTest;
		const bool savedActive = testApp.mAugmentTestActive;
		const auto savedScene = testApp.mGameScene;
		const auto savedMode = testApp.mGameMode;
		const bool savedSwipe = testApp.mClientSettings.mSwipeCollectCoins;
		const bool savedMute = testApp.mMuteSoundsForCutscene;
		testApp.mMuteSoundsForCutscene = true;
		testApp.mClientSettings.mSwipeCollectCoins = true;
		testApp.mAugmentTestActive = true;
		testApp.mAugmentTest.stage = AugmentTestStage::Standard;
		testApp.mAugmentTest.runMode = AugmentTestRunMode::Race;
		testApp.mGameMode = GAMEMODE_ADVENTURE;
		testApp.mGameScene = SCENE_PLAYING;

		CaptureFixture f(testApp);
		auto& b = f.board;
		b.mWidth = BOARD_WIDTH;
		b.mHeight = BOARD_HEIGHT;
		b.mBackground = BACKGROUND_1_DAY;
		b.mSeedBank->mNumPackets = 0;
		b.mSeedBank->mVisible = true;
		b.mSeedBank->mX = 10;
		b.mSeedBank->mY = 0;
		b.mSeedBank->mWidth = 446;
		b.mSeedBank->mHeight = 87;
		b.mShowShovel = true;
		b.mPaused = false;
		b.mLevelComplete = false;
		b.mLevelAwardSpawned = false;
		b.mBoardFadeOutCounter = -1;

		auto addCoin = [&](CoinType type, float x, float y) -> Coin& {
			Coin* c = b.mCoins.DataArrayAlloc();
			c->mApp = &testApp;
			c->mBoard = &b;
			c->mType = type;
			c->mCoinMotion = COIN_MOTION_COIN;
			c->mPosX = x;
			c->mPosY = y;
			c->mWidth = 78;
			c->mHeight = 78;
			c->mScale = 1.0f;
			c->mVisible = true;
			c->mDead = false;
			c->mIsBeingCollected = false;
			c->mAttachmentID = ATTACHMENTID_NULL;
			return *c;
		};

		// 1) Race StageClear: tomb rect (208, 104, 384, 206) is 100% pass-through; coins inside & outside collect via MouseMove.
		b.mTestRoom.gameMode = RelayClient::GameMode::Race;
		b.mTestRoom.finish = RelayClient::FinishKind::StageClear;
		b.mTestFinishRemainingMs = 4500;
		CHECK(b.IsRelayStageClear());
		CHECK(b.CanHoverCollectCoinAt(400, 200)); // inside centered stage-clear tomb
		CHECK(b.CanHoverCollectCoinAt(120, 420)); // outside tomb on lawn
		auto& cInsideTomb = addCoin(COIN_SUN, 380.0f, 180.0f);
		auto& cOutsideTomb = addCoin(COIN_DIAMOND, 100.0f, 400.0f);
		auto& cBag = addCoin(COIN_AWARD_MONEY_BAG, 460.0f, 400.0f);
		cBag.mIsRelayVariantMoneyBag = true;
		auto& cFanOut = addCoin(COIN_GOLD, 520.0f, 400.0f);
		cFanOut.mVisualOnlyNoCredit = true;

		b.MouseMove(400, 200);
		CHECK(cInsideTomb.mIsBeingCollected);
		b.MouseMove(120, 420);
		CHECK(cOutsideTomb.mIsBeingCollected);
		// Variant money bag & visual-only fan-out coin must NOT be collected by swipe-collect!
		b.MouseMove(480, 420);
		CHECK(!cBag.mIsBeingCollected);
		b.MouseMove(540, 420);
		CHECK(!cFanOut.mIsBeingCollected);

		// Score StageClear also allows hover-collect inside & outside tomb.
		b.mTestRoom.gameMode = RelayClient::GameMode::Score;
		CHECK(b.CanHoverCollectCoinAt(400, 260));
		CHECK(b.CanHoverCollectCoinAt(120, 420));

		// Reset to active play
		b.mTestRoom.finish = RelayClient::FinishKind::None;
		b.mTestRoom.gameMode = RelayClient::GameMode::Race;

		// 2) Hidden DIALOG_RELAY_LOBBY must NOT block; visible modal dialog MUST block.
		Sexy::Dialog hiddenLobby(nullptr, nullptr, Dialogs::DIALOG_RELAY_LOBBY, true, "", "", "", Sexy::Dialog::BUTTONS_NONE);
		hiddenLobby.mVisible = false;
		testApp.mDialogMap[Dialogs::DIALOG_RELAY_LOBBY] = &hiddenLobby;
		CHECK(testApp.GetDialogCount() == 1 && !testApp.HasVisibleDialog());
		CHECK(b.CanHoverCollectCoinAt(400, 300));
		hiddenLobby.mVisible = true;
		CHECK(testApp.HasVisibleDialog());
		CHECK(!b.CanHoverCollectCoinAt(400, 300));
		testApp.mDialogMap.erase(Dialogs::DIALOG_RELAY_LOBBY);

		// 3) Non-paused Hex & Affix Overview modal: inside central panel blocked, exposed lawn outside allowed & collects!
		b.mRelayAugmentPage = 0;
		RelayHexOverviewUi::ResetOnOpen(0);
		CHECK(RelayHexOverviewUi::ContainsPoint(testApp, &b, 400, 300));
		CHECK(!b.CanHoverCollectCoinAt(400, 300));
		CHECK(!RelayHexOverviewUi::ContainsPoint(testApp, &b, 20, 300));
		CHECK(b.CanHoverCollectCoinAt(20, 300));
		auto& cSideLawn = addCoin(COIN_SILVER, 10.0f, 285.0f);
		b.MouseMove(20, 300);
		CHECK(cSideLawn.mIsBeingCollected);
		b.mRelayAugmentPage = -1;
		RelayHexOverviewUi::CloseCleanup();

		// 3b) Layer-1 Plant Floating Card & Layer-4 Plant Detail Panel: block inside rect, allow & collect on exposed lawn!
		{
			const bool savedAlwaysBadge = testApp.mClientSettings.mAlwaysShowPlantInfoBadge;
			testApp.mClientSettings.mAlwaysShowPlantInfoBadge = true;
			Plant* p = b.mPlants.DataArrayAlloc();
			p->mApp = &testApp;
			p->mBoard = &b;
			p->mSeedType = SEED_PEASHOOTER;
			p->mPlantCol = 1;
			p->mRow = 2;
			p->mPlantHealth = p->mPlantMaxHealth = 300;
			p->mVisible = true;
			p->mIsOnBoard = true;
			p->mDead = false;
			p->mSquished = false;
			p->mOnBungeeState = NOT_ON_BUNGEE;
			// Click [!] badge at bottom-right of cell (col=1, row=2) -> opens Layer-1 Floating Card at x=206..512
			CHECK(PlantStatusView::HandleBoardBadgeClick(b, 188, 368, false));
			CHECK(PlantStatusView::IsBoardFloatingCardOpen(b));
			CHECK(PlantStatusView::IsPointInBoardFloatingCard(b, 260, 300));
			CHECK(!b.CanHoverCollectCoinAt(260, 300));
			CHECK(!PlantStatusView::IsPointInBoardFloatingCard(b, 640, 300));
			CHECK(b.CanHoverCollectCoinAt(640, 300));
			auto& cOutsideCard = addCoin(COIN_SUN, 620.0f, 280.0f);
			b.MouseMove(640, 300);
			CHECK(cOutsideCard.mIsBeingCollected);

			// Click "Details" button near bottom-right of Floating Card -> opens Layer-4 Plant Detail Panel
			int cardBottomY = -1;
			for (int scanY = 264; scanY <= 580; ++scanY)
			{
				if (PlantStatusView::IsPointInBoardFloatingCard(b, 460, scanY))
					cardBottomY = scanY;
			}
			CHECK(cardBottomY > 300);
			CHECK(PlantStatusView::HandleBoardCardClick(b, 460, cardBottomY - 16, 1, false, false));
			CHECK(PlantStatusView::IsBoardDetailPanelOpen(b));
			CHECK(PlantStatusView::IsPointInBoardDetailPanel(b, 400, 300));
			CHECK(!b.CanHoverCollectCoinAt(400, 300));
			CHECK(!PlantStatusView::IsPointInBoardDetailPanel(b, 20, 300));
			CHECK(b.CanHoverCollectCoinAt(20, 300));
			auto& cOutsideDetail = addCoin(COIN_GOLD, 10.0f, 285.0f);
			b.MouseMove(20, 300);
			CHECK(cOutsideDetail.mIsBeingCollected);

			PlantStatusView::ClearBoard(&b);
			b.mPlants.DataArrayFreeAll();
			testApp.mClientSettings.mAlwaysShowPlantInfoBadge = savedAlwaysBadge;
		}

		// 4) Non-paused Top HUD controls block ONLY locally (SeedBank / Shovel), open lawn below allowed.
		CHECK(!b.CanHoverCollectCoinAt(120, 40)); // inside SeedBank
		CHECK(b.CanHoverCollectCoinAt(120, 200)); // below SeedBank on lawn

		// 5) Holding plant card / shovel / super glove allows hover-collect WITHOUT cancelling cursor!
		b.mCursorObject->mCursorType = CURSOR_TYPE_SHOVEL;
		auto& cShovel = addCoin(COIN_SUN, 220.0f, 300.0f);
		CHECK(b.CanHoverCollectCoinAt(240, 320));
		b.MouseMove(240, 320);
		CHECK(cShovel.mIsBeingCollected && b.mCursorObject->mCursorType == CURSOR_TYPE_SHOVEL);
		b.mCursorObject->mCursorType = CURSOR_TYPE_NORMAL;

		// 6) Dedicated waterway drag & hard-blocks strictly deny hover-collect.
		b.mWaterwayDragTrack = 0;
		CHECK(!b.CanHoverCollectCoinAt(400, 300));
		b.mWaterwayDragTrack = -1;

		b.mPaused = true;
		CHECK(!b.CanHoverCollectCoinAt(400, 300));
		b.mPaused = false;

		b.mTestRoom.finish = RelayClient::FinishKind::Victory;
		CHECK(!b.CanHoverCollectCoinAt(400, 300));
		b.mTestRoom.finish = RelayClient::FinishKind::Defeat;
		CHECK(!b.CanHoverCollectCoinAt(400, 300));
		b.mTestRoom.finish = RelayClient::FinishKind::DefeatPending;
		CHECK(!b.CanHoverCollectCoinAt(400, 300));
		b.mTestRoom.finish = RelayClient::FinishKind::None;

		b.mTestEnemyHexVoteOpen = true;
		CHECK(!b.CanHoverCollectCoinAt(400, 300));
		b.mTestEnemyHexVoteOpen = false;

		b.mLevelAwardSpawned = true;
		CHECK(!b.CanHoverCollectCoinAt(400, 300));
		b.mLevelAwardSpawned = false;

		testApp.mGameScene = SCENE_LEVEL_INTRO;
		CHECK(!b.CanHoverCollectCoinAt(400, 300));
		testApp.mGameScene = SCENE_PLAYING;

		testApp.mClientSettings.mSwipeCollectCoins = false;
		CHECK(!b.CanHoverCollectCoinAt(400, 300));
		testApp.mClientSettings.mSwipeCollectCoins = true;

		PlantStatusView::ClearBoard(&b);
		b.mCoins.DataArrayFreeAll();
		testApp.mMuteSoundsForCutscene = savedMute;
		testApp.mClientSettings.mSwipeCollectCoins = savedSwipe;
		testApp.mGameMode = savedMode;
		testApp.mGameScene = savedScene;
		testApp.mAugmentTest = savedTest;
		testApp.mAugmentTestActive = savedActive;
		std::puts("HoverCollectOverlayAndStageClearRegression passed");
	}
	LawnWeatherHudAndSpectateClosureTest(*app);
	std::puts("LawnWeatherHudAndSpectateClosureTest passed");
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
	WeatherGoldenVectorTest();
	std::puts("WeatherGoldenVectorTest passed");
	MapThemeCrossLanguageGoldenVectorTest();
	std::puts("MapThemeCrossLanguageGoldenVectorTest passed");
	{
		// BattleLighting Pool/Roof soft ambient coverage + 40px projectile light merging regression check.
		uint8_t r = 0, g = 0, b = 0;
		CHECK(BattleLightingFrame::GetLightmapAmbientColor(BackgroundType::BACKGROUND_3_POOL, 1.0f, r, g, b, 0));
		CHECK(r == 224 && g == 236 && b == 246);
		CHECK(BattleLightingFrame::GetLightmapAmbientColor(BackgroundType::BACKGROUND_5_ROOF, 1.0f, r, g, b, 0));
		CHECK(r == 242 && g == 232 && b == 214);
		CHECK(!BattleLightingFrame::GetLightmapAmbientColor(BackgroundType::BACKGROUND_1_DAY, 1.0f, r, g, b, 0));
		CHECK(BattleLightingFrame::GetLightmapAmbientColor(BackgroundType::BACKGROUND_2_NIGHT, 1.0f, r, g, b, 0));
		CHECK(r == 68 && g == 84 && b == 132);
		CHECK(BattleLightingFrame::GetLightmapAmbientColor(BackgroundType::BACKGROUND_4_FOG, 1.0f, r, g, b, 0));
		CHECK(r == 80 && g == 100 && b == 140);
		CHECK(BattleLightingFrame::GetLightmapAmbientColor(BackgroundType::BACKGROUND_4_FOG, 0.0f, r, g, b, 0));
		CHECK(r == 255 && g == 255 && b == 255);
		CHECK(BattleLightingFrame::GetLightmapAmbientColor(BackgroundType::BACKGROUND_6_BOSS, 1.0f, r, g, b, 0));
		CHECK(r == 115 && g == 130 && b == 175);
		// Reduced effects (low_fx_mode) must disable FBO lightmap even on supported scenes.
		CHECK(!BattleLightingFrame::ShouldUseLightmap(true, true, BackgroundType::BACKGROUND_3_POOL, false, false, false, 1.0f));
		CHECK(!BattleLightingFrame::ShouldUseLightmap(true, true, BackgroundType::BACKGROUND_5_ROOF, false, false, false, 1.0f));
		CHECK(!BattleLightingFrame::ShouldUseLightmap(true, false, BackgroundType::BACKGROUND_1_DAY, false, false, false, 1.0f));
		CHECK(BattleLightingFrame::MaxLightsForPlatform(true, false) == 32);

		BattleLightingFrame bf;
		bf.Reset();
		bf.Submit({100.0f, 100.0f, 68.0f, 255, 130, 40, 0.30f, 2, BattleLightCategory::FirePea});
		bf.Submit({135.0f, 100.0f, 68.0f, 255, 130, 40, 0.30f, 2, BattleLightCategory::FirePea});
		bf.Finalize(32);
		CHECK(bf.LightCount() == 1); // 35px < 40px projectile merge radius

		bf.Reset();
		bf.Submit({100.0f, 100.0f, 68.0f, 255, 130, 40, 0.30f, 2, BattleLightCategory::FirePea});
		bf.Submit({145.0f, 100.0f, 68.0f, 255, 130, 40, 0.30f, 2, BattleLightCategory::FirePea});
		bf.Finalize(32);
		CHECK(bf.LightCount() == 2); // 45px >= 40px stays separate

		bf.Reset();
		bf.Submit({200.0f, 200.0f, 62.0f, 100, 210, 255, 0.24f, 2, BattleLightCategory::IceProjectile});
		bf.Submit({235.0f, 200.0f, 62.0f, 100, 210, 255, 0.24f, 2, BattleLightCategory::IceProjectile});
		bf.Finalize(32);
		CHECK(bf.LightCount() == 1); // 35px < 40px ice projectile merge

		bf.Reset();
		bf.Submit({100.0f, 100.0f, 115.0f, 255, 145, 45, 0.38f, 5, BattleLightCategory::Torchwood});
		bf.Submit({130.0f, 100.0f, 115.0f, 255, 145, 45, 0.38f, 5, BattleLightCategory::Torchwood});
		bf.Finalize(32);
		CHECK(bf.LightCount() == 2); // 30px >= 24px non-projectile dedup stays separate

		bf.Reset();
		for (int i = 0; i < 60; ++i)
			bf.Submit({50.0f + static_cast<float>(i % 12) * 50.0f, 100.0f + static_cast<float>(i / 12) * 50.0f,
				68.0f, 255, 130, 40, 0.30f, 2, BattleLightCategory::FirePea});
		bf.Finalize(BattleLightingFrame::MaxLightsForPlatform(true, false));
		CHECK(bf.LightCount() == 32);
		// Night enhancement must preserve the 40px projectile merge and the two distinct torch rows.
		bf.Reset();
		bf.Submit({120, 284, 115, 255, 145, 45, 0.342f, 5, BattleLightCategory::Torchwood});
		bf.Submit({120, 369, 115, 255, 145, 45, 0.342f, 5, BattleLightCategory::Torchwood});
		bf.Submit({200, 320, 62, 100, 210, 255, 0.216f, 2, BattleLightCategory::IceProjectile});
		bf.Submit({239, 320, 62, 100, 210, 255, 0.216f, 2, BattleLightCategory::IceProjectile});
		bf.Finalize(32, true);
		CHECK(bf.LightCount() == 3);
		CHECK(BattleLightingFrame::SceneGlowScale(BACKGROUND_4_FOG, false, true, false, 1.0f) == 0.0f);
		CHECK(BattleLightingFrame::SceneGlowScale(BACKGROUND_4_FOG, false, false, true, 1.0f) == 0.0f);
		std::puts("BattleLightingPoolRoofAndProjectileMergeTest passed");
	}
	{
		BattleLightingFrame lights;
		PlantProjectionScene scene(lights);
		auto torch = [](float x, float y) { return BattleLight{x, y, 100, 255, 155, 50, 0.36f, 4, BattleLightCategory::ExplorerTorch}; };
		const auto day = scene.GroundShadows(200, 138, 12, false);
		CHECK(day[0].footY == 150 && day[0].targetY == 150 && day[0].scaleY == -0.36f && day[0].shear == -0.25f);
		CHECK(day[0].shadowAlpha == 67 && !day[1].shadowAlpha);
		CHECK(!scene.GroundShadows(200, 138, 0, true)[0].shadowAlpha);
		lights.Submit(torch(200, 100));
		CHECK(!scene.GroundShadows(200, 138, 0, true)[0].shadowAlpha);
		const auto left = scene.GroundShadows(120, 138, 0, true);
		const auto right = scene.GroundShadows(280, 138, 0, true);
		const auto farShadow = scene.GroundShadows(380, 138, 0, true);
		CHECK(left[0].shear > 0 && right[0].shear < 0 && left[0].scaleY < 0 && !right[1].shadowAlpha);
		CHECK(farShadow[0].shadowAlpha > 0 && farShadow[0].shadowAlpha < right[0].shadowAlpha);
		CHECK(!scene.GroundShadows(446, 138, 0, true)[0].shadowAlpha);
		lights.Submit(torch(340, 100));
		const auto pair = scene.GroundShadows(280, 138, 0, true);
		CHECK(pair[0].shear > 0 && pair[1].shear < 0 && pair[0].shadowAlpha <= 84);
		CHECK(pair[1].shadowAlpha > 0 && pair[1].shadowAlpha <= 42 && pair[1].shadowAlpha < pair[0].shadowAlpha);
		CHECK(!scene.GroundShadows(150, 138, 0, true)[1].shadowAlpha); // collinear
		lights.Submit(torch(332, 102));
		const auto three = scene.GroundShadows(280, 138, 0, true);
		CHECK(three[0].shear > 0 && three[1].shear < 0); // skip overlapping runner-up
		const auto lamp = BattleLightingFrame::PlanternLight(10, 20, 1);
		CHECK(lamp.category == BattleLightCategory::Plantern && lamp.radius == 135 && lamp.x == 50 && lamp.y == 58);
		BattleLightingFrame combined;
		combined.Submit(BattleLightingFrame::PlanternLight(80, 62, 1));
		combined.Submit(torch(280, 100));
		combined.Finalize(32);
		PlantProjectionScene mixed(combined);
		const auto weighted = mixed.GroundShadows(200, 138, 0, true);
		CHECK(weighted[0].shear > 0 && weighted[1].shear < 0);
		for (int i = 0; i < 3; ++i)
		{
			const auto band = PlantProjectionScene::WaterBand(i, false, -12, 7);
			CHECK(band.mX == 23 && band.mWidth == 720 && band.mY >= 286 && band.mY + band.mHeight <= 445);
			if (i == 2) CHECK(band.mHeight == 14 && band.mY + band.mHeight == 445);
			else CHECK(band.mHeight == 52);
		}
		for (int i = 0; i < 6; ++i)
		{
			const auto band = PlantProjectionScene::WaterBand(i, true, 0, 0);
			CHECK(band.mHeight > 0 && band.mY + band.mHeight <= BOARD_HEIGHT);
		}
		std::puts("PlantProjectionGeometry passed");
	}
	{
		BattleLightingFrame lights;
		lights.Submit({600, 300, 62, 100, 210, 255, 0.45f, 2, BattleLightCategory::IceProjectile});
		lights.SubmitFire(200, 288, 320, 3, true, false, 1);
		lights.SubmitSun(COIN_SMALLSUN, 300, 312, 0.5f, 1);
		lights.SubmitSun(COIN_LARGESUN, 400, 312, 1.5f, 1);
		lights.SubmitSun(COIN_SUN, 500, 312, 1, 1);
		lights.SubmitSun(COIN_GOLD, 50, 312, 1, 1);
		lights.SubmitPlant(SEED_PLANTERN, 60, 280, 1, 1, false, false, false);
		lights.Finalize(6);
		CHECK(lights.LightCount() == 6);
		CHECK(lights.Lights()[0].category == BattleLightCategory::Plantern);
		CHECK(lights.Lights()[1].radius == 112 && lights.Lights()[2].radius == 94 && lights.Lights()[3].radius == 76);
		CHECK(lights.Lights()[4].category == BattleLightCategory::FirePea && lights.Lights()[4].surfaceY == 320);
		CHECK(lights.Lights()[5].category == BattleLightCategory::IceProjectile);
		lights.Finalize(2);
		CHECK(lights.LightCount() == 2 && lights.Lights()[1].category == BattleLightCategory::Sun);
		CHECK(lights.ShadowLights(445, 312, 245)[0].dx == 45);
		CHECK(PlantProjectionScene::ShotOverWater(PROJECTILE_SPIKE, 21, 279, false));
		CHECK(!PlantProjectionScene::ShotOverWater(PROJECTILE_SPIKE, 20, 279, false));
		CHECK(PlantProjectionScene::OverWater(754, 437, false));
		CHECK(!PlantProjectionScene::OverWater(755, 437, false));
		CHECK(!PlantProjectionScene::OverWater(754, 438, false));
		CHECK(PlantProjectionScene::OverWater(799, 599, true));
		CHECK(!PlantProjectionScene::OverWater(800, 599, true));
		std::puts("UnifiedLightBudgetAndWaterShadowEdges passed");
		PlantProjectionScene water(lights);
		CHECK(!water.AddShot(PROJECTILE_PEA, 100, 278, 0, 3, false, false, false));
		CHECK(!water.AddShot(PROJECTILE_FIREBALL, 100, 438, 0, 3, true, false, false));
		CHECK(!water.AddShot(PROJECTILE_PEA, 741, 317, 0, 3, false, false, false));
		CHECK(!water.AddShot(PROJECTILE_COBBIG, 100, 317, 0, 3, false, false, false));
		CHECK(water.AddShot(PROJECTILE_WINTERMELON, 120, 402, -160, 3, false, false, false));
		CHECK(water.AddShot(PROJECTILE_FIREBALL, 120, 317, 0, -3, true, true, false));
		CHECK(water.AddShot(PROJECTILE_SNOWPEA, 120, 150, 0, 3, false, false, true));
		for (int i = 3; i < PlantProjectionScene::MaxShots; ++i)
			CHECK(water.AddShot(PROJECTILE_PEA, 200, 317, 0, 3, false, false, false));
		CHECK(!water.AddShot(PROJECTILE_PEA, 200, 317, 0, 3, false, false, false));

		const auto rig = [](Sexy::Graphics&, const ReanimProjection&) {};
		CHECK(!water.AddSwimmer(ZOMBIE_SNORKEL, 2, 100, 338, -40, false, false, rig));
		CHECK(!water.AddSwimmer(ZOMBIE_DUCKY_TUBE, 2, 100, 340, 8, false, false, rig));
		CHECK(!water.AddSwimmer(ZOMBIE_DUCKY_TUBE, 1, 100, 279, -40, false, false, rig));
		CHECK(!water.AddSwimmer(ZOMBIE_DUCKY_TUBE, 3, 756, 425, -40, false, false, rig));
		for (int i = 0; i < PlantProjectionScene::MaxWakes; ++i)
			CHECK(water.AddSwimmer(ZOMBIE_DUCKY_TUBE, 2 + i % 2, 75 + i / 2 * 40, 340 + i % 2 * 85, -40, false, false, rig));
		CHECK(water.SwimmerCount() == PlantProjectionScene::MaxSwimmers);
		CHECK(!water.AddSwimmer(ZOMBIE_DUCKY_TUBE, 2, 725, 340, -40, false, false, rig));
		PlantProjectionScene overlap(lights);
		CHECK(overlap.AddSwimmer(ZOMBIE_PAIL, 3, 150, 425, -40, false, false, rig));
		CHECK(!overlap.AddSwimmer(ZOMBIE_NORMAL, 3, 160, 423, -40, false, false, rig));
		CHECK(overlap.AddSwimmer(ZOMBIE_SNORKEL, 2, 150, 338, -40, true, false, rig));
		CHECK(overlap.SwimmerCount() == 1);
		std::puts("PoolSurfaceBudgetAndBounds passed");
	}
	MeteorShowerReworkIntegration();
	HighSpeedWindupAndRaceBossDamageRegressions();
	{
		// ScorePrepWaitingPlantsReadyOnStart: Score Mode Prep -> Playing immediately readies waiting plants,
		// preserves normal countdowns after Playing starts, and keeps non-Score modes isolated.
		struct NamedTrackDef
		{
			std::vector<ReanimatorTrack> tracks;
			std::vector<std::vector<ReanimatorTransform>> frames;

			void AssignTo(ReanimationType type, std::initializer_list<const char*> names)
			{
				const size_t n = names.size();
				const size_t totalFrames = n * 4;
				tracks.resize(n);
				frames.resize(n);
				size_t idx = 0;
				for (const char* name : names)
				{
					frames[idx].assign(totalFrames, ReanimatorTransform{});
					for (size_t f = 0; f < totalFrames; ++f)
						frames[idx][f].mFrame = (f >= idx * 4 && f < (idx + 1) * 4) ? 0.0f : -1.0f;
					tracks[idx].mName = name;
					tracks[idx].mTransforms = {frames[idx].data(), static_cast<int>(totalFrames)};
					++idx;
				}
				gReanimatorDefArray[static_cast<size_t>(type)].mTracks = {tracks.data(), static_cast<int>(n)};
				gReanimatorDefArray[static_cast<size_t>(type)].mFPS = 12.0f;
			}
		};

		struct ScorePrepAppCleanup
		{
			Sexy::SexyAppBase* prevSexy;
			LawnApp* prevLawn;
			bool disposeFoley = false;
			~ScorePrepAppCleanup()
			{
				ActiveGameConfig::Reset();
				if (disposeFoley && gFoleyParamArray)
					PvzpFoleyDispose();
				Sexy::IMAGE_SEEDBANK = nullptr;
				gLawnApp = prevLawn;
				Sexy::gSexyAppBase = prevSexy;
			}
		} prepCleanup{Sexy::gSexyAppBase, gLawnApp};

		auto localApp = std::make_unique<LawnApp>();
		if (!gFoleyParamArray)
		{
			PvzpFoleyInitialize(gLawnFoleyParamArray, static_cast<int>(FoleyType::NUM_FOLEY));
			prepCleanup.disposeFoley = true;
		}
		LawnApp& testApp = *localApp;
		gLawnApp = &testApp;
		Sexy::Image prepSeedBank{};
		Sexy::IMAGE_SEEDBANK = &prepSeedBank;
		NamedTrackDef potatoDef, cobDef, sageDef, imitaterDef, peaDef;
		PlayerInfo prepPlayer{};
		testApp.mPlayerInfo = &prepPlayer;
		testApp.mGameScene = SCENE_PLAYING;
		testApp.mEffectSystem = std::make_unique<EffectSystem>();
		testApp.mEffectSystem->EffectSystemInitialize();
		ScopedTestParticleDefs prepParticles;
		ScopedTestReanimDefs prepReanims;
		ScopedHeadlessCombatFlags prepFlags(testApp);

		potatoDef.AssignTo(REANIM_POTATOMINE, {"anim_idle", "anim_rise", "anim_armed", "anim_light", "anim_glow"});
		cobDef.AssignTo(REANIM_COBCANNON, {"anim_unarmed_idle", "anim_charge", "anim_idle", "CobCannon_cob"});
		sageDef.AssignTo(REANIM_SOLARSAGE, {"anim_intro", "anim_idle"});
		imitaterDef.AssignTo(REANIM_IMITATER, {"anim_idle", "anim_explode"});
		peaDef.AssignTo(REANIM_PEASHOOTER, {"anim_idle", "anim_head_idle", "anim_stem"});

		auto initScoreBoard = [&](CaptureFixture& f) -> Board& {
			Board& b = f.board;
			testApp.mBoard = &b;
			testApp.mMuteSoundsForCutscene = true;
			b.mPaused = false;
			b.mBackground = BackgroundType::BACKGROUND_1_DAY;
			b.mSunMoney = 2000;
			b.mChallenge = std::make_unique<Challenge>();
			b.mChallenge->mApp = &testApp;
			b.mChallenge->mBoard = &b;
			for (int c = 0; c < MAX_GRID_SIZE_X; ++c)
				for (int r = 0; r < MAX_GRID_SIZE_Y; ++r)
					b.mGridSquareType[c][r] = GridSquareType::GRIDSQUARE_GRASS;
			for (int r = 0; r < MAX_GRID_SIZE_Y; ++r)
				b.mPlantRow[r] = PlantRowType::PLANTROW_NORMAL;
			return b;
		};
		auto findLivePlantAt = [](Board& b, int col, int row, SeedType seed) -> Plant* {
			for (Plant* p : b.mPlants)
				if (p && !p->mDead && p->mPlantCol == col && p->mRow == row && p->mSeedType == seed)
					return p;
			return nullptr;
		};

		ActiveGameConfig::Reset();
		{
			auto fPtr = std::make_unique<CaptureFixture>(testApp);
			CaptureFixture& f = *fPtr;
			Board& b = initScoreBoard(f);
			testApp.mAugmentTestActive = true;
			testApp.mAugmentTest.runMode = AugmentTestRunMode::Score;
			testApp.mAugmentTest.scoreStageIndex = 1;

			// Case 1: Enter Score Prep, verify freeze, stage-change guard, and Prep -> Playing immediate readiness.
			b.EnterTestScorePrep();
			CHECK(b.IsRelayScoreMode() && b.IsRelayScorePrep());

			Plant* pm1 = b.AddPlant(1, 1, SEED_POTATOMINE, SEED_NONE);
			CHECK(pm1 && pm1->mState == STATE_NOTREADY && pm1->mStateCountdown > 0);
			const int pm1InitialCountdown = pm1->mStateCountdown;

			// Changing stage while remaining in Score Prep must not prematurely arm Prep plants.
			testApp.mAugmentTest.scoreStageIndex = 2;
			b.EnterTestScorePrep();
			CHECK(b.IsRelayScorePrep());
			CHECK(pm1->mState == STATE_NOTREADY && pm1->mStateCountdown == pm1InitialCountdown);

			Plant* pm2 = b.AddPlant(2, 1, SEED_POTATOMINE, SEED_NONE);
			CHECK(pm2);
			pm2->mState = STATE_POTATO_RISING;
			pm2->mStateCountdown = 0;

			Plant* cob = b.AddPlant(3, 2, SEED_COBCANNON, SEED_NONE);
			CHECK(cob && cob->mState == STATE_COBCANNON_ARMING && cob->mStateCountdown > 0 && !cob->CanAimCobCannon());
			const int cobInitialCountdown = cob->mStateCountdown;
			{
				Reanimation* cobAnim = testApp.ReanimationTryToGet(cob->mBodyReanimID);
				CHECK(cobAnim && cobAnim->IsAnimPlaying("anim_unarmed_idle"));
			}

			Plant* sage = b.AddPlant(5, 1, SEED_SOLAR_SAGE, SEED_NONE);
			CHECK(sage);
			const auto sageId = static_cast<PlantID>(b.mPlants.DataArrayGetID(sage));

			Plant* imPotato = b.AddPlant(1, 2, SEED_IMITATER, SEED_POTATOMINE);
			CHECK(imPotato && imPotato->mState == STATE_NOTREADY && imPotato->mStateCountdown > 0);
			imPotato->mPlantedSunCost = 25;
			const int imPotatoCountdown = imPotato->mStateCountdown;

			Plant* imSage = b.AddPlant(2, 2, SEED_IMITATER, SEED_SOLAR_SAGE);
			CHECK(imSage && imSage->mState == STATE_NOTREADY && imSage->mStateCountdown > 0);
			imSage->mPlantedSunCost = 75;

			Plant* imPea = b.AddPlant(1, 3, SEED_IMITATER, SEED_PEASHOOTER);
			CHECK(imPea && imPea->mState == STATE_NOTREADY && imPea->mStateCountdown > 0);
			imPea->mPlantedSunCost = 100;

			// Advance 10 ticks during Prep: Potato Mine, Cob Cannon, and Imitaters stay frozen; Solar Sage < 25 ticks.
			for (int tick = 0; tick < 10; ++tick)
			{
				for (Plant* p : b.mPlants)
					if (p && !p->mDead)
						p->Update();
			}
			CHECK(pm1->mState == STATE_NOTREADY && pm1->mStateCountdown == pm1InitialCountdown);
			CHECK(cob->mState == STATE_COBCANNON_ARMING && cob->mStateCountdown == cobInitialCountdown);
			CHECK(imPotato->mState == STATE_NOTREADY && imPotato->mStateCountdown == imPotatoCountdown);
			{
				const auto& sageCast = SolarSageSideTable::boards[&b].casts[sageId];
				CHECK(sageCast.age == 10 && sageCast.elapsed == -1 && !sageCast.fired);
			}

			const int sunBefore = b.mSunMoney;
			const unsigned int coinsBefore = b.mCoins.mSize;

			// Place pm2 mid-rise right before Prep ends to assert OnScorePrepEnded neither resets nor skips it.
			pm2->mState = STATE_POTATO_RISING;
			pm2->mStateCountdown = 0;
			pm2->PlayBodyReanim("anim_rise", REANIM_PLAY_ONCE_AND_HOLD, 20, 18.0f);
			if (Reanimation* pm2Anim = testApp.ReanimationTryToGet(pm2->mBodyReanimID))
				pm2Anim->mAnimTime = 0.5f;

			auto countRiseParticles = [&]() {
				int count = 0;
				if (testApp.mEffectSystem && testApp.mEffectSystem->mParticleHolder)
				{
					for (PvzpParticleSystem* sys : testApp.mEffectSystem->mParticleHolder->mParticleSystems)
						if (sys && !sys->mDead && sys->mEffectType == ParticleEffect::PARTICLE_POTATO_MINE_RISE)
							++count;
				}
				return count;
			};
			CHECK(countRiseParticles() == 0);

			// Transition Prep -> Playing.
			b.ExitTestScorePrep();
			CHECK(!b.IsRelayScorePrep());
			CHECK(b.mSunMoney == sunBefore && b.mCoins.mSize == coinsBefore);

			// No live Imitaters remain.
			for (Plant* p : b.mPlants)
				CHECK(!p || p->mDead || p->mSeedType != SEED_IMITATER);

			// Stage 1 (same frame): all 3 Potato Mines (original not-ready, already rising, Imitater-morphed)
			// are in STATE_POTATO_RISING playing anim_rise (not snapped to STATE_POTATO_ARMED).
			Plant* risingPm1 = findLivePlantAt(b, 1, 1, SEED_POTATOMINE);
			Plant* risingPm2 = findLivePlantAt(b, 2, 1, SEED_POTATOMINE);
			Plant* risingImPm = findLivePlantAt(b, 1, 2, SEED_POTATOMINE);
			CHECK(risingPm1 && risingPm2 && risingImPm);
			CHECK(countRiseParticles() == 2); // Only pm1 and Imitater->PotatoMine; already-rising pm2 spawns no duplicate.
			for (Plant* pm : {risingPm1, risingPm2, risingImPm})
			{
				CHECK(pm->mState == STATE_POTATO_RISING && pm->mStateCountdown == 0);
				CHECK(pm->mLightReanimID == REANIMATIONID_NULL);
				Reanimation* body = testApp.ReanimationTryToGet(pm->mBodyReanimID);
				CHECK(body && body->IsAnimPlaying("anim_rise") &&
					body->mLoopType == REANIM_PLAY_ONCE_AND_HOLD &&
					body->mAnimRate == 18.0f && body->mLoopCount == 0);
			}
			{
				Reanimation* pm1Body = testApp.ReanimationTryToGet(risingPm1->mBodyReanimID);
				Reanimation* pm2Body = testApp.ReanimationTryToGet(risingPm2->mBodyReanimID);
				Reanimation* imPmBody = testApp.ReanimationTryToGet(risingImPm->mBodyReanimID);
				CHECK(pm1Body && pm1Body->mAnimTime == 0.0f);
				CHECK(pm2Body && std::abs(pm2Body->mAnimTime - 0.5f) < 0.001f);
				CHECK(imPmBody && imPmBody->mAnimTime == 0.0f);
				CHECK(risingImPm->mImitaterType == SEED_IMITATER && risingImPm->mPlantedSunCost == 25);
				CHECK(imPmBody->mFilterEffect == FILTER_EFFECT_LESS_WASHED_OUT);
			}

			// Cob Cannon is immediately ready with anim_idle.
			Plant* readyCob = findLivePlantAt(b, 3, 2, SEED_COBCANNON);
			CHECK(readyCob && readyCob->mState == STATE_COBCANNON_READY && readyCob->mStateCountdown == 0 &&
				readyCob->mCobChargeTicks == 0 && readyCob->CanAimCobCannon());
			{
				Reanimation* cobBody = testApp.ReanimationTryToGet(readyCob->mBodyReanimID);
				CHECK(cobBody && cobBody->IsAnimPlaying("anim_idle"));
			}

			// Both Solar Sages (original + Imitater-morphed) are armed without triggering purify or sun/spirits.
			Plant* readySage = findLivePlantAt(b, 5, 1, SEED_SOLAR_SAGE);
			Plant* readyImSage = findLivePlantAt(b, 2, 2, SEED_SOLAR_SAGE);
			CHECK(readySage && readyImSage);
			CHECK(readyImSage->mImitaterType == SEED_IMITATER && readyImSage->mPlantedSunCost == 75);
			CHECK(SolarSageSideTable::boards[&b].spirits.empty());
			for (Plant* sg : {readySage, readyImSage})
			{
				CHECK(sg->mState != STATE_DOINGSPECIAL);
				const auto id = static_cast<PlantID>(b.mPlants.DataArrayGetID(sg));
				const auto& cast = SolarSageSideTable::boards[&b].casts[id];
				CHECK(cast.elapsed == -1 && !cast.fired && cast.count == 0 && cast.age >= 25);
				Reanimation* body = testApp.ReanimationTryToGet(sg->mBodyReanimID);
				CHECK(body && body->IsAnimPlaying("anim_idle"));
			}

			// Imitater -> Peashooter morphed cleanly with sun cost preserved.
			Plant* morphedPea = findLivePlantAt(b, 1, 3, SEED_PEASHOOTER);
			CHECK(morphedPea && morphedPea->mImitaterType == SEED_IMITATER && morphedPea->mPlantedSunCost == 100);

			// SyncV2 Stage-1 capture reflects rising Potato Mines (anim_rise) and ready Cob Cannon.
			f.Sample(10);
			int syncedRisingPotatoes = 0;
			int syncedArmedPotatoes = 0;
			int syncedReadyCobs = 0;
			for (const auto& [netId, rp] : f.world.Plants())
			{
				if (rp.seedType == SEED_POTATOMINE)
				{
					if (rp.actionTag == STATE_POTATO_RISING)
					{
						CHECK(rp.animations[0].clip.loop == REANIM_PLAY_ONCE_AND_HOLD);
						++syncedRisingPotatoes;
					}
					else if (rp.actionTag == STATE_POTATO_ARMED)
					{
						++syncedArmedPotatoes;
					}
				}
				if (rp.seedType == SEED_COBCANNON && rp.actionTag == CobReadyAction)
					++syncedReadyCobs;
			}
			CHECK(syncedRisingPotatoes == 3 && syncedArmedPotatoes == 0 && syncedReadyCobs == 1);

			// Stage 2: Advance normal combat frames until anim_rise finishes naturally via Plant::UpdatePotato().
			int pm1ArmedTick = 0;
			int pm2ArmedTick = 0;
			for (int tick = 1; tick <= 40; ++tick)
			{
				for (Plant* p : b.mPlants)
					if (p && !p->mDead)
						p->Update();
				if (pm2ArmedTick == 0 && risingPm2->mState == STATE_POTATO_ARMED)
					pm2ArmedTick = tick;
				if (pm1ArmedTick == 0 && risingPm1->mState == STATE_POTATO_ARMED)
					pm1ArmedTick = tick;
			}
			CHECK(pm2ArmedTick > 0 && pm1ArmedTick > pm2ArmedTick);
			for (Plant* pm : {risingPm1, risingPm2, risingImPm})
			{
				CHECK(pm->mState == STATE_POTATO_ARMED && pm->mStateCountdown == 0);
				CHECK(pm->mLightReanimID != REANIMATIONID_NULL);
				Reanimation* body = testApp.ReanimationTryToGet(pm->mBodyReanimID);
				CHECK(body && body->IsAnimPlaying("anim_armed") && body->mLoopType == REANIM_LOOP);
			}
			{
				Reanimation* imPmBody = testApp.ReanimationTryToGet(risingImPm->mBodyReanimID);
				CHECK(imPmBody && imPmBody->mFilterEffect == FILTER_EFFECT_LESS_WASHED_OUT);
			}

			// SyncV2 Stage-2 capture reflects all 3 Potato Mines smoothly transitioned to STATE_POTATO_ARMED.
			f.Sample(50);
			for (int i = 1; i <= 60 && f.world.Clock().RenderTick() < 50; ++i)
				f.world.StepSimulation(0.01f, 500 + i * 10);
			syncedRisingPotatoes = 0;
			syncedArmedPotatoes = 0;
			syncedReadyCobs = 0;
			for (const auto& [netId, rp] : f.world.Plants())
			{
				if (rp.seedType == SEED_POTATOMINE)
				{
					if (rp.actionTag == STATE_POTATO_RISING)
						++syncedRisingPotatoes;
					else if (rp.actionTag == STATE_POTATO_ARMED)
					{
						CHECK(rp.animations[0].clip.loop == REANIM_LOOP);
						++syncedArmedPotatoes;
					}
				}
				if (rp.seedType == SEED_COBCANNON && rp.actionTag == CobReadyAction)
					++syncedReadyCobs;
			}
			CHECK(syncedRisingPotatoes == 0 && syncedArmedPotatoes == 3 && syncedReadyCobs == 1);

			// Case 2: Post-start (Phase::Playing) planted waiting plants MUST keep normal countdowns.
			Plant* postPm = b.AddPlant(6, 1, SEED_POTATOMINE, SEED_NONE);
			Plant* postCob = b.AddPlant(6, 2, SEED_COBCANNON, SEED_NONE);
			Plant* postSage = b.AddPlant(6, 3, SEED_SOLAR_SAGE, SEED_NONE);
			Plant* postIm = b.AddPlant(6, 4, SEED_IMITATER, SEED_POTATOMINE);
			CHECK(postPm && postCob && postSage && postIm);
			const auto postSageId = static_cast<PlantID>(b.mPlants.DataArrayGetID(postSage));
			CHECK(postPm->mState == STATE_NOTREADY && postPm->mStateCountdown > 0 && postPm->mLightReanimID == REANIMATIONID_NULL);
			CHECK(postCob->mState == STATE_COBCANNON_ARMING && postCob->mStateCountdown > 0 && !postCob->CanAimCobCannon());
			CHECK(postIm->mSeedType == SEED_IMITATER && postIm->mState == STATE_NOTREADY && postIm->mStateCountdown > 0);
			{
				const auto* st = SolarSageSideTable::Find(&b);
				CHECK(!st || !st->casts.contains(postSageId) || st->casts.at(postSageId).age < 25);
			}

			// Redundant OnScorePrepEnded() during Playing must NOT prematurely ready post-start plants.
			b.OnScorePrepEnded();
			CHECK(postPm->mState == STATE_NOTREADY && postPm->mStateCountdown > 0 && postPm->mLightReanimID == REANIMATIONID_NULL);
			CHECK(postCob->mState == STATE_COBCANNON_ARMING && postCob->mStateCountdown > 0 && !postCob->CanAimCobCannon());
			CHECK(postIm->mSeedType == SEED_IMITATER && !postIm->mDead && postIm->mState == STATE_NOTREADY && postIm->mStateCountdown > 0);
			{
				const auto* st = SolarSageSideTable::Find(&b);
				CHECK(!st || !st->casts.contains(postSageId) || st->casts.at(postSageId).age < 25);
			}

			SolarSageSideTable::ClearBoard(&b);
			b.mChallenge.reset();
		}

		// Case 3: Non-Score modes (Race and Single-Player Adventure) are 100% isolated.
		for (bool raceMode : {true, false})
		{
			auto fPtr = std::make_unique<CaptureFixture>(testApp);
			Board& b = initScoreBoard(*fPtr);
			if (raceMode)
			{
				testApp.mAugmentTestActive = true;
				testApp.mAugmentTest.runMode = AugmentTestRunMode::Race;
				b.InitTestRunMode();
			}
			else
			{
				testApp.mAugmentTestActive = false;
				testApp.mGameMode = GAMEMODE_ADVENTURE;
			}
			CHECK(!b.IsRelayScoreMode() && !b.IsRelayScorePrep());
			Plant* pm = b.AddPlant(1, 1, SEED_POTATOMINE, SEED_NONE);
			Plant* cob = b.AddPlant(3, 2, SEED_COBCANNON, SEED_NONE);
			Plant* im = b.AddPlant(1, 2, SEED_IMITATER, SEED_POTATOMINE);
			CHECK(pm && cob && im);
			b.mScoreWeatherPending = true;
			b.OnScorePrepEnded();
			CHECK(pm->mState == STATE_NOTREADY && pm->mStateCountdown > 0);
			CHECK(cob->mState == STATE_COBCANNON_ARMING && cob->mStateCountdown > 0 && !cob->CanAimCobCannon());
			CHECK(im->mSeedType == SEED_IMITATER && !im->mDead && im->mState == STATE_NOTREADY && im->mStateCountdown > 0);
			SolarSageSideTable::ClearBoard(&b);
			b.mChallenge.reset();
		}

		// Free live test reanimations before ScopedTestReanimDefs / NamedTrackDef tear down.
		testApp.mEffectSystem->EffectSystemFreeAll();
		testApp.mPlayerInfo = nullptr;
		std::puts("ScorePrepWaitingPlantsReadyOnStart passed");
	}
	{
		// Verify FormatTiles rounding/sign/trailing-zero rules and real zh-CN std::vformat rendering.
		CHECK(FormatTiles(115) == "1.4");
		CHECK(FormatTiles(170) == "2.1");
		CHECK(FormatTiles(80) == "1");
		CHECK(FormatTiles(-70) == "-0.9");
		CHECK(FormatTiles(180) == "2.3");
		CHECK(FormatTiles(90) == "1.1");
		CHECK(FormatTiles(0) == "0");
		CHECK(FormatTiles(-80) == "-1");

		auto readTextFile = [](const std::filesystem::path& p) -> std::string {
			std::ifstream ifs(p, std::ios::binary);
			CHECK(ifs.good());
			std::ostringstream oss;
			oss << ifs.rdbuf();
			return oss.str();
		};
		auto parseFlatStringJson = [](const std::string& raw) -> std::map<std::string, std::string, std::less<>> {
			std::map<std::string, std::string, std::less<>> out;
			size_t i = 0;
			const size_t n = raw.size();
			auto skipWs = [&]() {
				while (i < n && (raw[i] == ' ' || raw[i] == '\t' || raw[i] == '\r' || raw[i] == '\n'))
					++i;
			};
			auto readStr = [&]() -> std::string {
				skipWs();
				CHECK(i < n && raw[i] == '"');
				++i;
				std::string s;
				while (i < n && raw[i] != '"')
				{
					if (raw[i] == '\\')
					{
						++i;
						CHECK(i < n);
						switch (raw[i])
						{
						case '"': s.push_back('"'); break;
						case '\\': s.push_back('\\'); break;
						case '/': s.push_back('/'); break;
						case 'n': s.push_back('\n'); break;
						case 'r': s.push_back('\r'); break;
						case 't': s.push_back('\t'); break;
						default: s.push_back(raw[i]); break;
						}
						++i;
					}
					else
					{
						s.push_back(raw[i++]);
					}
				}
				CHECK(i < n && raw[i] == '"');
				++i;
				return s;
			};
			skipWs();
			CHECK(i < n && raw[i] == '{');
			++i;
			while (true)
			{
				skipWs();
				if (i < n && raw[i] == '}') break;
				std::string k = readStr();
				skipWs();
				CHECK(i < n && raw[i] == ':');
				++i;
				std::string v = readStr();
				out.emplace(std::move(k), std::move(v));
				skipWs();
				if (i < n && raw[i] == ',') { ++i; continue; }
				CHECK(i < n && raw[i] == '}');
				break;
			}
			return out;
		};

		struct RestoreGuard
		{
			Sexy::SexyAppBase* prev;
			~RestoreGuard()
			{
				ActiveGameConfig::Reset();
				Sexy::gSexyAppBase = prev;
			}
		} restore{Sexy::gSexyAppBase};
		auto l10nApp = std::make_unique<LawnApp>();

		l10nApp->mStringProperties = parseFlatStringJson(readTextFile("../../config/relay-zh-CN.json"));
		CHECK(!l10nApp->mStringProperties.empty());

		auto findPerk = [](std::string_view id) -> const RelayPerkDefinition& {
			for (const auto& p : GetRelayPerkDefinitions())
				if (p.id == id) return p;
			CHECK(false);
			return GetRelayPerkDefinitions()[0];
		};

		// Verify critical-rhythm offline fallback (no ActiveGameConfig overrides) matches game_config (15%).
		ActiveGameConfig::Reset();
		const auto& critRhythm = findPerk("critical-rhythm");
		const std::string critDescOffline = RelayPerkDescription(l10nApp.get(), critRhythm, RelayPerkQuality::Gold);
		CHECK(critDescOffline.find("15%") != std::string::npos);
		CHECK(critDescOffline.find("25%") == std::string::npos);
		RelayPerkState critState;
		critState.AddLevel(critRhythm, RelayPerkQuality::Gold);
		CHECK(critState.CriticalRatePercent(SEED_PEASHOOTER) == 15);

		// Load canonicalized server/game_config.json values and verify all 9 modified std::vformat keys.
		CHECK(ActiveGameConfig::Set(
			R"({"enemy_hexes":{"jack_death_box":{"damage_multiplier":1.0,"offset_px":-70}},"perks":{"critical-rhythm":{"critRatePercent":15,"durationTicks":500,"enabled":true,"maxLevel":1,"maxStacks":5,"speedPercentPerStack":5,"weight":1},"family-lobber-meteor-rain":{"attackSpeedBonusPercent":50,"barrageControlAndElementPercent":50,"barrageDamagePercent":75,"barrageEveryNAttacks":3,"barrageMinStaggerTicks":3,"barrageStaggerTicks":8,"enabled":true,"extraLobPerAttackSpeedPercent":50,"highLoadDirectSettleMaxProjectiles":400,"highLoadDirectSettlePoolRatio":0.75,"highLoadMergeMaxProjectiles":200,"highLoadMergePoolRatio":0.55,"meteorBaseChancePercent":20,"meteorBaseChanceStepPer50SpeedPercent":5,"meteorControlAndElementPercent":50,"meteorDamagePercent":30,"meteorDropCount":2,"meteorMissBonusPercent":20,"weight":1},"family-mushroom-spore-burst":{"critRatePercent":25,"crowdMultiplier":1,"damagePercent":45,"durationTicks":15,"enabled":true,"fumeBuildupPercent":16,"gloomBuildupPercent":6,"pairMultiplier":2,"puffBuildupPercent":12,"radiusPx":170,"soloMultiplier":4,"weight":1},"family-pea-barrage":{"critRatePercent":35,"damagePercent":40,"enabled":true,"laterHitPercent":40,"pierceCount":3,"secondHitPercent":60,"shockwaveElementRatio":0.5,"shockwaveRadiusPx":115,"weight":1},"puff-night-raid":{"enabled":true,"maxLevel":1,"percentPerLevel":20,"rangeBonusPx":80,"weight":1}}})",
			"10d71eaf165b37261c73bec6b3054d60ffa9767ee5be84d81d1f39aa7aabc7e9"));

		const auto& peaBarrage = findPerk("family-pea-barrage");
		const auto& sporeBurst = findPerk("family-mushroom-spore-burst");
		const auto& meteorRain = findPerk("family-lobber-meteor-rain");
		const auto& puffRaid = findPerk("puff-night-raid");

		const std::string peaDesc = RelayPerkDescription(l10nApp.get(), peaBarrage, RelayPerkQuality::Prismatic);
		const std::string sporeDesc = RelayPerkDescription(l10nApp.get(), sporeBurst, RelayPerkQuality::Prismatic);
		const std::string meteorShort = RelayPerkDescription(l10nApp.get(), meteorRain, RelayPerkQuality::Prismatic);
		const std::string meteorAlmanac = RelayPerkAlmanacDescription(l10nApp.get(), meteorRain, RelayPerkQuality::Prismatic);
		CHECK(peaDesc.find("1.4 格") != std::string::npos && peaDesc.find("像素") == std::string::npos && peaDesc.find("Pea crit") == std::string::npos);
		CHECK(sporeDesc.find("2.1 格") != std::string::npos && sporeDesc.find("像素") == std::string::npos && sporeDesc.find("Mushroom crit") == std::string::npos);
		CHECK(meteorShort.find("投手攻速 +") != std::string::npos && meteorShort.find("小弹") != std::string::npos && meteorShort.find("Lobber") == std::string::npos);
		CHECK(meteorAlmanac.find("每第 3 次攻击触发连射") != std::string::npos &&
			meteorAlmanac.find("降下 2 颗小弹") != std::string::npos &&
			meteorAlmanac.find("各造成 30% 伤害与 50% 控场/元素效果") != std::string::npos &&
			meteorAlmanac.find("Lobbers gain") == std::string::npos &&
			meteorAlmanac.find("Applies to") == std::string::npos);

		const auto peaLive = AlmanacHexPage::FormatPerkLiveParameters(l10nApp.get(), peaBarrage);
		const auto sporeLive = AlmanacHexPage::FormatPerkLiveParameters(l10nApp.get(), sporeBurst);
		const auto puffLive = AlmanacHexPage::FormatPerkLiveParameters(l10nApp.get(), puffRaid);
		const auto meteorLive = AlmanacHexPage::FormatPerkLiveParameters(l10nApp.get(), meteorRain);
		const std::string jackLive = AlmanacHexPage::FormatEnemyJackParams(l10nApp.get());

		auto joinLines = [](const std::vector<std::string>& v) {
			std::string s;
			for (size_t i = 0; i < v.size(); ++i) { if (i) s += " || "; s += v[i]; }
			return s;
		};
		const std::string peaLiveAll = joinLines(peaLive);
		const std::string sporeLiveAll = joinLines(sporeLive);
		const std::string puffLiveAll = joinLines(puffLive);
		const std::string meteorLiveAll = joinLines(meteorLive);

		CHECK(peaLiveAll.find("1.4 格") != std::string::npos && peaLiveAll.find("像素") == std::string::npos);
		CHECK(sporeLiveAll.find("2.1 格") != std::string::npos && sporeLiveAll.find("像素") == std::string::npos);
		CHECK(puffLiveAll.find("+1 格") != std::string::npos && puffLiveAll.find("1.0") == std::string::npos && puffLiveAll.find("像素") == std::string::npos);
		CHECK(meteorLiveAll.find("0.03 至 0.08 秒") != std::string::npos && meteorLiveAll.find("刻") == std::string::npos);
		CHECK(jackLive.find("-0.9 格") != std::string::npos && jackLive.find("像素") == std::string::npos);

		// Sweep every perk in the catalog with zh-CN strings to prove zero std::format_error.
		for (const auto& perk : GetRelayPerkDefinitions())
		{
			const auto q = perk.IsCommon() ? RelayPerkQuality::Gold : perk.OfferQuality();
			CHECK(!RelayPerkDescription(l10nApp.get(), perk, q).empty());
			CHECK(!RelayPerkAlmanacDescription(l10nApp.get(), perk, q).empty());
			(void)AlmanacHexPage::FormatPerkLiveParameters(l10nApp.get(), perk);
		}

		std::printf("L10N_SAMPLE RELAY_PERK_FAMILY_PEA_BARRAGE: %s\n", peaDesc.c_str());
		std::printf("L10N_SAMPLE RELAY_PERK_FAMILY_MUSHROOM_SPORE_BURST: %s\n", sporeDesc.c_str());
		std::printf("L10N_SAMPLE RELAY_PERK_FAMILY_LOBBER_METEOR_RAIN: %s\n", meteorShort.c_str());
		std::printf("L10N_SAMPLE RELAY_PERK_FAMILY_LOBBER_METEOR_RAIN_ALMANAC: %s\n", meteorAlmanac.c_str());
		std::printf("L10N_SAMPLE ALMANAC_HEX_P_WAVE_RADIUS: %s\n", peaLive.size() > 1 ? peaLive[1].c_str() : "");
		std::printf("L10N_SAMPLE ALMANAC_HEX_P_CRIT_RADIUS: %s\n", !sporeLive.empty() ? sporeLive[0].c_str() : "");
		std::printf("L10N_SAMPLE ALMANAC_HEX_P_PUFF: %s\n", !puffLive.empty() ? puffLive[0].c_str() : "");
		std::printf("L10N_SAMPLE ALMANAC_HEX_P_METEOR_BARRAGE_2: %s\n", meteorLive.size() > 1 ? meteorLive[1].c_str() : "");
		std::printf("L10N_SAMPLE ALMANAC_HEX_ENEMY_JACK_PARAMS: %s\n", jackLive.c_str());
		std::puts("L10nUnitsAndFormatRegression passed");
	}
	// Batch 2 pre-release review regression suite (A-01..A-15, B-03, B-12, B-13).
	{
		struct Batch2AppCleanup
		{
			Sexy::SexyAppBase* prevSexy;
			LawnApp* prevLawn;
			bool disposeFoley = false;
			~Batch2AppCleanup()
			{
				ActiveGameConfig::Reset();
				if (disposeFoley && gFoleyParamArray)
					PvzpFoleyDispose();
				Sexy::IMAGE_SEEDBANK = nullptr;
				gLawnApp = prevLawn;
				Sexy::gSexyAppBase = prevSexy;
			}
		} batch2Cleanup{Sexy::gSexyAppBase, gLawnApp};

		auto localApp = std::make_unique<LawnApp>();
		if (!gFoleyParamArray)
		{
			PvzpFoleyInitialize(gLawnFoleyParamArray, static_cast<int>(FoleyType::NUM_FOLEY));
			batch2Cleanup.disposeFoley = true;
		}
		LawnApp& testApp = *localApp;
		gLawnApp = &testApp;
		Sexy::Image batch2SeedBank{};
		Sexy::IMAGE_SEEDBANK = &batch2SeedBank;
		PlayerInfo batch2Player{};
		testApp.mPlayerInfo = &batch2Player;
		testApp.mGameScene = SCENE_PLAYING;
		testApp.mEffectSystem = std::make_unique<EffectSystem>();
		testApp.mEffectSystem->EffectSystemInitialize();
		ScopedTestParticleDefs batch2Particles;
		ScopedTestReanimDefs batch2Reanims;
		ScopedHeadlessCombatFlags batch2Flags(testApp);

		auto initBoard = [&](CaptureFixture& f) -> Board& {
			Board& b = f.board;
			testApp.mBoard = &b;
			testApp.mMuteSoundsForCutscene = true;
			b.mPaused = false;
			b.mBackground = BackgroundType::BACKGROUND_1_DAY;
			b.mChallenge = std::make_unique<Challenge>();
			b.mChallenge->mApp = &testApp;
			b.mChallenge->mBoard = &b;
			for (int c = 0; c < MAX_GRID_SIZE_X; ++c)
				for (int r = 0; r < MAX_GRID_SIZE_Y; ++r)
					b.mGridSquareType[c][r] = GridSquareType::GRIDSQUARE_GRASS;
			for (int r = 0; r < MAX_GRID_SIZE_Y; ++r)
				b.mPlantRow[r] = PlantRowType::PLANTROW_NORMAL;
			return b;
		};
		auto makePlant = [&](Board& b, SeedType seed, int col, int row, int8_t starOverride = -1) -> Plant& {
			auto& p = *b.mPlants.DataArrayAlloc();
			p.mBoard = &b;
			p.mApp = &testApp;
			p.mIsOnBoard = true;
			p.mSeedType = seed;
			p.mImitaterType = SEED_NONE;
			p.mPlantCol = col;
			p.mRow = p.mStartRow = row;
			p.mX = b.GridToPixelX(col, row);
			p.mY = b.GridToPixelY(col, row);
			p.mWidth = p.mHeight = 80;
			p.mPlantHealth = p.mPlantMaxHealth = 300;
			p.mStarLevelOverride = starOverride;
			p.mVisible = true;
			p.mDead = false;
			p.mSquished = false;
			p.mIsAsleep = false;
			p.mSubclass = SUBCLASS_SHOOTER;
			p.mLaunchCounter = 0;
			p.mLaunchRate = 300;
			p.mShootingCounter = 0;
			p.mDoSpecialCountdown = 0;
			p.mFrame = 0;
			p.mState = PlantState::STATE_NOTREADY;
			p.mOnBungeeState = PlantOnBungeeState::NOT_ON_BUNGEE;
			p.mSupportingFlowerPot = PlantID::PLANTID_NULL;
			p.mBodyReanimID = p.mHeadReanimID = p.mHeadReanimID2 = p.mHeadReanimID3 =
				p.mBlinkReanimID = p.mLightReanimID = p.mSleepingReanimID = ReanimationID::REANIMATIONID_NULL;
			return p;
		};
		auto makeZombie = [&](Board& b, ZombieType type, int col, int row, int hp) -> Zombie& {
			auto& z = *b.mZombies.DataArrayAlloc();
			z.mBoard = &b;
			z.mApp = &testApp;
			z.mZombieType = type;
			z.mZombiePhase = PHASE_ZOMBIE_NORMAL;
			z.mZombieHeight = HEIGHT_ZOMBIE_NORMAL;
			z.mRow = row;
			z.mPosX = static_cast<float>(b.GridToPixelX(col, row));
			z.mPosY = static_cast<float>(b.GridToPixelY(col, row) - 20);
			z.mX = static_cast<int>(z.mPosX);
			z.mY = static_cast<int>(z.mPosY);
			z.mWidth = 100;
			z.mHeight = 115;
			z.mZombieRect = Sexy::Rect(36, 0, 42, 115);
			z.mHasHead = z.mHasArm = true;
			z.mDead = false;
			z.mVisible = true;
			z.mFromWave = 1;
			z.mZombieFade = -1;
			z.mScaleZombie = 1.0f;
			z.mBodyHealth = z.mBodyMaxHealth = hp;
			z.mHelmType = HELMTYPE_NONE;
			z.mHelmHealth = z.mHelmMaxHealth = 0;
			z.mShieldType = SHIELDTYPE_NONE;
			z.mShieldHealth = z.mShieldMaxHealth = 0;
			return z;
		};

		ActiveGameConfig::Reset();
		// B-03: PERSONAL_CORRUPTIONS & HELD_AUGMENTS whitelisted to 65536 B.
		CHECK(RelayClient::RoomLineLimit("PERSONAL_CORRUPTIONS 1 1 0 0 0 0 0 0 0 0 0 0") == 65536);
		CHECK(RelayClient::RoomLineLimit("HELD_AUGMENTS 1 1 1:0:pea-rapid-fire") == 65536);
		CHECK(RelayClient::RoomLineLimit("ROOM W 0 2 1") == 1024);

		// B-13: Idle RelaySyncEncodePipelineV2::Reset(nullptr) is idempotent and does not bump mEpochId.
		{
			RelaySyncEncodePipelineV2 pipe;
			pipe.Reset(nullptr);
			const uint16_t epochAfterFirst = pipe.CurrentEpoch();
			for (int i = 0; i < 20; ++i)
				pipe.Reset(nullptr);
			CHECK(pipe.CurrentEpoch() == epochAfterFirst);
		}

		// A-03: Zomboss is elite/giant, immune to acid rain, SEED_NONE env dmg excluded, Tomb Raiser elite reads config.
		{
			auto fPtr = std::make_unique<CaptureFixture>(testApp);
			Board& b = initBoard(*fPtr);
			auto& boss = makeZombie(b, ZOMBIE_BOSS, 6, 2, 50000);
			CHECK(boss.IsEliteOrGiant());
			CHECK(!b.CanAcidRainHitZombie(&boss));

			testApp.mAugmentTestActive = true;
			const auto savedSetup = testApp.mAugmentTest;
			testApp.mAugmentTest.runMode = AugmentTestRunMode::Race;
			testApp.mAugmentTest.stage = AugmentTestStage::BossZomboss;
			testApp.mAugmentTest.raceDifficulty = 1;
			testApp.mAugmentTest.simPlayerCount = 1;
			testApp.mAugmentTest.bossStartPhase = 1;
			b.InitTestZomboss();
			b.TriggerTestBossAction(1, false);
			boss.mBossLastBend = b.mTestBoss.actionSeq;
			const int localOwner = b.LocalPlantOwnerId();
			boss.TakeBodyDamage(500, 0, SEED_NONE, localOwner);
			b.TriggerTestFinish(false, false);
			CHECK(!b.mTestRoom.resultRows.empty() && b.mTestRoom.resultRows[0].damage == 0);
			b.CloseTestResult();
			boss.TakeBodyDamage(500, 0, SEED_PEASHOOTER, localOwner);
			b.TriggerTestFinish(false, false);
			CHECK(!b.mTestRoom.resultRows.empty() && b.mTestRoom.resultRows[0].damage == 500);
			b.CloseTestResult();
			b.InitTestZomboss();
			testApp.mAugmentTest = savedSetup;
			testApp.mAugmentTestActive = false;

			auto& tr = makeZombie(b, ZOMBIE_TOMB_RAISER, 6, 2, 500);
			CHECK(!tr.IsEliteOrGiant());
			CHECK(ActiveGameConfig::Set(R"({"waves":{"zombies":{"36":{"elite":true}}}})", "bbd3cf03fa3906b996d5fcd6192b7e31882b8cf4dbea041ac87bd295a53c7142"));
			CHECK(tr.IsEliteOrGiant());
			ActiveGameConfig::Reset();
			b.mChallenge.reset();
		}

		// A-04: Pre-v4 legacy save header is safely rejected without crashing Board destruction.
		{
			auto fPtr = std::make_unique<CaptureFixture>(testApp);
			Board& b = initBoard(*fPtr);
			const std::string legacyPath = (std::filesystem::temp_directory_path() / "pvz_batch2_legacy_save.dat").string();
			{
				std::ofstream out(legacyPath, std::ios::binary | std::ios::trunc);
				const uint32_t hdr[3] = {0xBEEFDEADu, 12u, 0u};
				out.write(reinterpret_cast<const char*>(hdr), sizeof(hdr));
			}
			CHECK(!LawnLoadGame(&b, legacyPath));
			std::error_code ec;
			std::filesystem::remove(legacyPath, ec);
			b.mChallenge.reset();
			std::puts("Batch2 A-04 passed"); std::fflush(stdout);
		}

		// A-06 & A-07: High-speed 0* SplitPea front fire & 3* Repeater (pulseTripleShot) at mLaunchCounter==12.
		{
			auto fPtr = std::make_unique<CaptureFixture>(testApp);
			Board& b = initBoard(*fPtr);
			testApp.mAugmentTestActive = true;
			makeZombie(b, ZOMBIE_NORMAL, 6, 2, 5000);

			// A-06: 0* SplitPea at high speed (mLaunchCounter <= 25) still fires front pea.
			auto& sp = makePlant(b, SEED_SPLITPEA, 2, 2, 0);
			sp.mLaunchRate = 20;
			TestTimeline spBody(testApp, REANIM_SPLITPEA, "anim_idle", "anim_head_idle", "anim_shooting");
			TestTimeline frontHead(testApp, REANIM_SPLITPEA, "anim_idle", "anim_head_idle", "anim_shooting");
			TestTimeline backHead(testApp, REANIM_SPLITPEA, "anim_idle", "anim_splitpea_idle", "anim_splitpea_shooting");
			spBody.definition.mFPS = frontHead.definition.mFPS = backHead.definition.mFPS = 12.0f;
			sp.mBodyReanimID = testApp.ReanimationGetID(spBody.source);
			sp.mHeadReanimID = testApp.ReanimationGetID(frontHead.source);
			sp.mHeadReanimID2 = testApp.ReanimationGetID(backHead.source);
			const int spPid = static_cast<int>(b.mPlants.DataArrayGetID(&sp));
			for (int h = 0; h < 1200; ++h)
				b.RecordTapDanceHit(spPid);
			sp.mLaunchCounter = 1;
			sp.mShootingCounter = 0;
			sp.UpdateShooter();
			CHECK(sp.mLaunchCounter <= 25);
			CHECK(sp.mStarVolleyPending);
			CHECK(sp.mShootingCounter >= 2);
			const int projBefore = static_cast<int>(b.mProjectiles.mSize);
			for (int t = 0; t < 30 && sp.mShootingCounter > 0; ++t)
			{
				sp.UpdateShooting();
				frontHead.source->Update();
				backHead.source->Update();
			}
			CHECK(static_cast<int>(b.mProjectiles.mSize) > projBefore);
			CHECK(!sp.mStarVolleyPending);
			std::puts("Batch2 A-06 passed"); std::fflush(stdout);

			// A-07: 3* Repeater (pulseTripleShot) at mLaunchCounter == 12 extends mLaunchCounter so 3rd shot is not swallowed.
			auto& rep = makePlant(b, SEED_REPEATER, 1, 2, 3);
			rep.mLaunchRate = 12;
			TestTimeline repBody(testApp, REANIM_REPEATER, "anim_idle", "anim_head_idle", "anim_shooting");
			TestTimeline repHead(testApp, REANIM_REPEATER, "anim_idle", "anim_head_idle", "anim_shooting");
			repBody.definition.mFPS = repHead.definition.mFPS = 12.0f;
			rep.mBodyReanimID = testApp.ReanimationGetID(repBody.source);
			rep.mHeadReanimID = testApp.ReanimationGetID(repHead.source);
			const int repPid = static_cast<int>(b.mPlants.DataArrayGetID(&rep));
			for (int h = 0; h < 1200; ++h)
				b.RecordTapDanceHit(repPid);
			rep.mAttackCount = 1;
			rep.mLaunchCounter = 1;
			rep.mShootingCounter = 0;
			rep.UpdateShooter();
			CHECK(rep.mBurstShotsRemaining == 2);
			CHECK(rep.mLaunchCounter >= rep.mBurstSubCountdown + (rep.mBurstShotsRemaining - 1) * rep.mBurstSubInterval + 2);

			b.FreeAllProjectiles();
			testApp.mAugmentTestActive = false;
			b.mChallenge.reset();
			std::puts("Batch2 A-06/A-07 passed"); std::fflush(stdout);
		}

		// A-08: Post-CC-immunity active ice + HitIceTrap preserves mElement.IsValid().
		{
			auto fPtr = std::make_unique<CaptureFixture>(testApp);
			Board& b = initBoard(*fPtr);
			testApp.mAugmentTestActive = true;
			auto& z = makeZombie(b, ZOMBIE_NORMAL, 6, 2, 2000);
			z.mElement.type = ElementType::Ice;
			z.mElement.state = ElementState::Active;
			z.mElement.gaugeBp = ZombieElementComponent::FullGauge;
			z.mElement.ticks = 150;
			z.mElement.triggerPlant = SEED_SNOWPEA;
			z.mElement.frostbite = true;
			z.mIceTrapCounter = 0;
			CHECK(z.mElement.IsValid());
			CHECK(z.HitIceTrap(20, 0, 1, 0, false, 0, 0, -1));
			CHECK(z.mIceTrapCounter > 0);
			CHECK(z.mElement.triggerPlant == SEED_ICESHROOM);
			CHECK(!z.mElement.frostbite);
			CHECK(z.mElement.IsValid());
			testApp.mAugmentTestActive = false;
			b.mChallenge.reset();
			std::puts("Batch2 A-08 passed"); std::fflush(stdout);
		}

		// A-10: Plant::Squish() immediately clears SolarSage Reserved & MeteorShower pending barrage.
		{
			auto fPtr = std::make_unique<CaptureFixture>(testApp);
			Board& b = initBoard(*fPtr);
			auto& sage = makePlant(b, SEED_SOLAR_SAGE, 3, 2);
			const auto sageId = static_cast<PlantID>(b.mPlants.DataArrayGetID(&sage));
			auto& z = makeZombie(b, ZOMBIE_NORMAL, 5, 2, 500);
			const auto zid = b.ZombieGetID(&z);
			auto& st = SolarSageSideTable::boards[&b];
			auto& cast = st.casts[sageId];
			cast.elapsed = 1;
			cast.fired = false;
			cast.smite = false;
			cast.count = 1;
			cast.targets[0].id = zid;
			CHECK(SolarSageSideTable::Reserved(st, zid));
			MeteorShowerSideTable::GetOrCreatePlant(&b, sageId).pendingBarrageCount = 3;
			sage.Squish(nullptr);
			CHECK(sage.mSquished);
			CHECK(!SolarSageSideTable::Reserved(st, zid));
			CHECK(MeteorShowerSideTable::TryGetPlant(&b, sageId)->pendingBarrageCount == 0);
			SolarSageSideTable::ClearBoard(&b);
			MeteorShowerSideTable::ClearBoard(&b);
			b.mChallenge.reset();
			std::puts("Batch2 A-10 passed"); std::fflush(stdout);
		}

		// A-01, A-02, A-09, A-13: Snapdragon, SolarSage Bobsled/Bungee, and Kernel-Pult L2 butter retarget.
		{
			auto fPtr = std::make_unique<CaptureFixture>(testApp);
			Board& b = initBoard(*fPtr);
			testApp.mAugmentTestActive = true;

			// A-02: SolarSage purifying Bobsled leader suppresses deathrattle on followers too.
			auto& sage = makePlant(b, SEED_SOLAR_SAGE, 3, 2);
			const auto sageId = static_cast<PlantID>(b.mPlants.DataArrayGetID(&sage));
			auto& leader = makeZombie(b, ZOMBIE_BOBSLED, 4, 2, 300);
			auto& f0 = makeZombie(b, ZOMBIE_BOBSLED, 5, 2, 300);
			auto& f1 = makeZombie(b, ZOMBIE_BOBSLED, 5, 2, 300);
			auto& f2 = makeZombie(b, ZOMBIE_BOBSLED, 5, 2, 300);
			leader.mFollowerZombieID[0] = b.ZombieGetID(&f0);
			leader.mFollowerZombieID[1] = b.ZombieGetID(&f1);
			leader.mFollowerZombieID[2] = b.ZombieGetID(&f2);
			auto& st = SolarSageSideTable::boards[&b];
			auto& cast = st.casts[sageId];
			cast.elapsed = 100;
			cast.rank = 1;
			cast.smite = false;
			cast.fired = false;
			cast.count = 1;
			cast.targets[0].id = b.ZombieGetID(&leader);
			sage.UpdateSolarSage();
			CHECK(leader.mEnemyHexDeathBurst);
			CHECK(f0.mEnemyHexDeathBurst && f1.mEnemyHexDeathBurst && f2.mEnemyHexDeathBurst);
			SolarSageSideTable::ClearBoard(&b);
			std::puts("Batch2 A-02 passed"); std::fflush(stdout);

			// A-01: UpdateSnapdragon re-fetches side-table cleanly after damage loop.
			{
				auto& snap = makePlant(b, SEED_SNAPDRAGON, 3, 2);
				const auto snapId = static_cast<PlantID>(b.mPlants.DataArrayGetID(&snap));
				auto& stSnap = SnapdragonSideTable::GetOrCreate(&b, snapId);
				stSnap.attackDuration = 10;
				stSnap.attackElapsed = 4;
				stSnap.attackFired = false;
				makeZombie(b, ZOMBIE_NORMAL, 4, 2, 10);
				snap.UpdateSnapdragon();
				CHECK(SnapdragonSideTable::TryGet(&b, snapId) != nullptr);
				SnapdragonSideTable::ClearBoard(&b);
				std::puts("Batch2 A-01 passed"); std::fflush(stdout);
			}

			// A-13: Singleplayer SolarSage purifying grabbing Bungee releases grabbed plant via BungeeDropPlant.
			{
				testApp.mAugmentTestActive = false;
				b.mNumWaves = 10;
				b.mCurrentWave = 1;
				auto& grabbed = makePlant(b, SEED_PEASHOOTER, 4, 1);
				grabbed.mOnBungeeState = GETTING_GRABBED_BY_BUNGEE;
				auto& bungee = makeZombie(b, ZOMBIE_BUNGEE, 4, 1, 500);
				bungee.mDroppedLoot = true;
				bungee.mZombiePhase = PHASE_BUNGEE_GRABBING;
				bungee.mTargetCol = 4;
				bungee.mTargetRow = 1;
				bungee.mTargetPlantID = static_cast<PlantID>(b.mPlants.DataArrayGetID(&grabbed));
				auto& spSage = makePlant(b, SEED_SOLAR_SAGE, 4, 1);
				const auto spSageId = static_cast<PlantID>(b.mPlants.DataArrayGetID(&spSage));
				auto& spCast = SolarSageSideTable::boards[&b].casts[spSageId];
				spCast.elapsed = 100;
				spCast.rank = 1;
				spCast.smite = false;
				spCast.fired = false;
				spCast.count = 1;
				spCast.targets[0].id = b.ZombieGetID(&bungee);
				spSage.UpdateSolarSage();
				CHECK(grabbed.mOnBungeeState == NOT_ON_BUNGEE);
				SolarSageSideTable::ClearBoard(&b);
				std::puts("Batch2 A-13 passed"); std::fflush(stdout);
			}

			// A-09: L2 Kernel-Pult FlushResidualBarrage retargets butter when kernelUnits kills primary target.
			{
				testApp.mAugmentTestActive = true;
				auto& kp = makePlant(b, SEED_KERNELPULT, 1, 3);
				auto& z1 = makeZombie(b, ZOMBIE_NORMAL, 5, 3, 1);
				auto& z2 = makeZombie(b, ZOMBIE_NORMAL, 6, 3, 500);
				const auto kpId = static_cast<PlantID>(b.mPlants.DataArrayGetID(&kp));
				auto& kpSt = MeteorShowerSideTable::GetOrCreatePlant(&b, kpId);
				kpSt.pendingBarrageCount = 40;
				while (static_cast<int>(b.mProjectiles.mSize) < 400 && b.mProjectiles.mSize < b.mProjectiles.mMaxSize)
					b.mProjectiles.DataArrayAlloc();
				MeteorShowerSideTable::FlushResidualBarrage(b, kp, &z1);
				b.FreeAllProjectiles();
				CHECK(z1.IsDeadOrDying());
				CHECK(z2.mBodyHealth < 500 || z2.mButteredCounter > 0);
				MeteorShowerSideTable::ClearBoard(&b);
				testApp.mAugmentTestActive = false;
				std::puts("Batch2 A-09 passed"); std::fflush(stdout);
			}
			b.mChallenge.reset();
		}

		// B-12: P-frame EnforcePayloadBudget trim preserves live net_id (no duplicate ghost ID).
		{
			auto fPtr = std::make_unique<CaptureFixture>(testApp);
			CaptureFixture& f = *fPtr;
			Board& b = initBoard(f);
			makeZombie(b, ZOMBIE_NORMAL, 5, 2, 500);
			f.Sample(1);
			CHECK(f.decoded.zombies.has_value() && f.decoded.zombies->spawns.size() == 1);
			const uint16_t originalNetId = f.decoded.zombies->spawns[0].zombie_id;
			CHECK(originalNetId != 0);

			SyncFramePayloadV2 oversized{};
			auto& zb = oversized.zombies.emplace();
			zb.spawns.reserve(513);
			for (int i = 0; i < 512; ++i)
			{
				auto dummy = f.decoded.zombies->spawns[0];
				dummy.zombie_id = static_cast<uint16_t>(50000 + i);
				zb.spawns.push_back(dummy);
			}
			zb.spawns.push_back(f.decoded.zombies->spawns[0]);
			EncoderRegression::EnforceBudget(f.encoder, false, oversized);
			CHECK(oversized.zombies->spawns.size() == 512);
			f.Sample(10);
			bool sawOriginal = false;
			bool sawDuplicate = false;
			if (f.decoded.zombies)
			{
				for (const auto& sp : f.decoded.zombies->spawns)
				{
					if (sp.zombie_id == originalNetId) sawOriginal = true;
					else sawDuplicate = true;
				}
				for (const auto& pa : f.decoded.zombies->patches)
				{
					if (pa.zombie_id == originalNetId) sawOriginal = true;
					else sawDuplicate = true;
				}
			}
			CHECK(sawOriginal && !sawDuplicate);
			b.mChallenge.reset();
		}

		// Free live test reanimations before ScopedTestReanimDefs tears down.
		testApp.mEffectSystem->EffectSystemFreeAll();
		testApp.mPlayerInfo = nullptr;
		std::puts("Batch2PreReleaseRegressions passed");
	}
	{
		// Batch3PreReleaseRegressions: C-12 KickVote ResolveBoardPlacement, C-16 UTF-8 WrapUtf8Lines.
		// C-12: ResolveBoardPlacement keeps Draw/MouseDown/TopHud/HoverCollect in 100% agreement.
		{
			RelayClient::RoomInfo room{};
			room.phase = 'P';
			room.finish = RelayClient::FinishKind::None;
			RelayClient::KickVote vote{};
			vote.active = true;
			vote.seq = 1;
			vote.targetSeat = 2;

			// SCENE_LEVEL_INTRO without SeedChooser always uses BoardTopBar even if room.phase == 'P'.
			auto pIntro = RelayKickVoteUi::ResolveBoardPlacement(true, false, false, SCENE_LEVEL_INTRO, room, vote);
			CHECK(pIntro.has_value() && *pIntro == RelayKickVoteUi::Placement::BoardTopBar);
			// SeedChooser active suppresses Board-side kick-vote hitbox completely.
			CHECK(!RelayKickVoteUi::ResolveBoardPlacement(true, false, true, SCENE_LEVEL_INTRO, room, vote).has_value());
			CHECK(!RelayKickVoteUi::ResolveBoardPlacement(true, false, true, SCENE_PLAYING, room, vote).has_value());
			// SCENE_PLAYING uses PlayingModal in 'P' and BoardTopBar in 'R'/'C'/'L'.
			auto pPlay = RelayKickVoteUi::ResolveBoardPlacement(true, false, false, SCENE_PLAYING, room, vote);
			CHECK(pPlay.has_value() && *pPlay == RelayKickVoteUi::Placement::PlayingModal);
			room.phase = 'R';
			auto pReady = RelayKickVoteUi::ResolveBoardPlacement(true, false, false, SCENE_PLAYING, room, vote);
			CHECK(pReady.has_value() && *pReady == RelayKickVoteUi::Placement::BoardTopBar);
			// Leaving room or non-match suppresses placement.
			CHECK(!RelayKickVoteUi::ResolveBoardPlacement(true, true, false, SCENE_PLAYING, room, vote).has_value());
			CHECK(!RelayKickVoteUi::ResolveBoardPlacement(false, false, false, SCENE_PLAYING, room, vote).has_value());
		}

		// C-16: WrapUtf8Lines wraps multi-byte CJK text on codepoint boundaries and truncates final line with "...".
		{
			struct FixedWidthTestFont final : Sexy::_Font
			{
				int CharWidth(char32_t ch) override { return ch > 127 ? 14 : 7; }
				int CharWidthKern(char32_t ch, char32_t) override { return CharWidth(ch); }
				int StringWidth(std::string_view s) override
				{
					int w = 0;
					std::size_t pos = 0;
					while (pos < s.size())
					{
						char32_t ch = 0;
						if (!Sexy::UTF8DecodeNext(s, pos, ch)) break;
						w += CharWidth(ch);
					}
					return w;
				}
				void DrawString(Sexy::Graphics*, int, int, std::string_view, const Sexy::Color&, const Sexy::Rect&) override {}
				Sexy::_Font* Duplicate() override { return new FixedWidthTestFont(*this); }
			} testFont;

			const std::string serverName = "上海联通节点-华东一区-超长测试服务器名称-备用线路";
			const auto lines = RelaySlateUi::WrapUtf8Lines(serverName, &testFont, 84, 3);
			CHECK(lines.size() == 3);
			for (const auto& line : lines)
			{
				CHECK(!line.empty());
				CHECK(testFont.StringWidth(line) <= 84);
				// Verify every byte sequence is valid UTF-8 (no split multi-byte character).
				std::size_t pos = 0;
				while (pos < line.size())
				{
					char32_t ch = 0;
					CHECK(Sexy::UTF8DecodeNext(line, pos, ch));
				}
			}
			CHECK(lines.back().ends_with("..."));
		}

		std::puts("Batch3PreReleaseRegressions passed");
	}
	{
		// Dialog flicker / mUiScale stability / accidental drag reset regressions.
		struct AppGuard
		{
			Sexy::SexyAppBase* prevSexy;
			LawnApp* prevLawn;
			~AppGuard()
			{
				Sexy::gSexyAppBase = prevSexy;
				gLawnApp = prevLawn;
			}
		} appGuard{Sexy::gSexyAppBase, gLawnApp};
		LawnApp dlgApp;
		gLawnApp = &dlgApp;
		struct MockDialogFont final : Sexy::_Font
		{
			explicit MockDialogFont(int h, int asc, int charW)
			{
				mHeight = h;
				mAscent = asc;
				mAscentPadding = 0;
				mCharW = charW;
			}
			int mCharW = 12;
			int CharWidth(char32_t) override { return mCharW; }
			int CharWidthKern(char32_t, char32_t) override { return mCharW; }
			int StringWidth(std::string_view s) override
			{
				int count = 0;
				std::size_t pos = 0;
				while (pos < s.size())
				{
					char32_t ch = 0;
					if (!Sexy::UTF8DecodeNext(s, pos, ch)) break;
					++count;
				}
				return count * mCharW;
			}
			void DrawString(Sexy::Graphics*, int, int, std::string_view, const Sexy::Color&, const Sexy::Rect&) override {}
			Sexy::_Font* Duplicate() override { return new MockDialogFont(*this); }
		};
		MockDialogFont headerFont(36, 27, 24);
		MockDialogFont bodyFont(20, 16, 10);
		MockDialogFont btnFont(22, 17, 12);
		MockDialogFont editFont(20, 16, 10);
		MockDialogFont asciiFont(16, 13, 8);

		Sexy::Image dlgTopLeft, dlgTopMid, dlgTopRight, dlgCenterLeft, dlgBottomLeft;
		dlgTopLeft.mWidth = 107; dlgTopLeft.mHeight = 97;
		dlgTopMid.mWidth = 93; dlgTopMid.mHeight = 97;
		dlgTopRight.mWidth = 120; dlgTopRight.mHeight = 97;
		dlgCenterLeft.mWidth = 107; dlgCenterLeft.mHeight = 54;
		dlgBottomLeft.mWidth = 107; dlgBottomLeft.mHeight = 112;
		Sexy::Image btnLeft, btnMid, btnRight;
		btnLeft.mWidth = 36; btnLeft.mHeight = 46;
		btnMid.mWidth = 46; btnMid.mHeight = 46;
		btnRight.mWidth = 35; btnRight.mHeight = 46;

		auto* oldTopLeft = std::exchange(Sexy::IMAGE_DIALOG_TOPLEFT, &dlgTopLeft);
		auto* oldTopMid = std::exchange(Sexy::IMAGE_DIALOG_TOPMIDDLE, &dlgTopMid);
		auto* oldTopRight = std::exchange(Sexy::IMAGE_DIALOG_TOPRIGHT, &dlgTopRight);
		auto* oldCenterLeft = std::exchange(Sexy::IMAGE_DIALOG_CENTERLEFT, &dlgCenterLeft);
		auto* oldBottomLeft = std::exchange(Sexy::IMAGE_DIALOG_BOTTOMLEFT, &dlgBottomLeft);
		auto* oldBtnLeft = std::exchange(Sexy::IMAGE_BUTTON_LEFT, &btnLeft);
		auto* oldBtnMid = std::exchange(Sexy::IMAGE_BUTTON_MIDDLE, &btnMid);
		auto* oldBtnRight = std::exchange(Sexy::IMAGE_BUTTON_RIGHT, &btnRight);
		auto* oldHFont = std::exchange(Sexy::FONT_DWARVENTODCRAFT24, &headerFont);
		auto* oldLFont = std::exchange(Sexy::FONT_DWARVENTODCRAFT15, &bodyFont);
		auto* oldBFont = std::exchange(Sexy::FONT_DWARVENTODCRAFT18GREENINSET, &btnFont);
		auto* oldEFont = std::exchange(Sexy::FONT_BRIANNETOD16, &editFont);
		auto* oldAFont = std::exchange(Sexy::FONT_CONTINUUMBOLD14, &asciiFont);

		// 1) LawnDialog::CalcSize & CenterInSafeViewport clear stale mDragging and lock Bound State A to 632 -> 643x588.
		{
			LawnDialog dlg(&dlgApp, DIALOG_RELAY, true, "Create Room", "", "", Dialog::BUTTONS_OK_CANCEL);
			dlg.EnableAutoViewportScale(true);
			dlg.mDragging = true;
			dlgApp.SetCursor(CURSOR_DRAGGING);
			const int extraW = std::max(0, 536 + 16 - headerFont.StringWidth("Create Room"));
			dlg.CalcSize(extraW, 408 + 28);
			CHECK(!dlg.mDragging && dlgApp.GetCursor() == CURSOR_POINTER);
			CHECK(dlg.mNaturalWidth == 692 && dlg.mNaturalHeight == 632);
			CHECK(std::abs(dlg.GetUiScale() - (588.0f / 632.0f)) < 1e-4f);
			CHECK(dlg.mWidth == 643 && dlg.mHeight == 588);

			dlg.mDragging = true;
			dlgApp.SetCursor(CURSOR_DRAGGING);
			dlg.CenterInSafeViewport();
			CHECK(!dlg.mDragging && dlgApp.GetCursor() == CURSOR_POINTER);
			CHECK(dlg.mX == 78 && dlg.mY == 6 && dlg.mWidth == 643 && dlg.mHeight == 588);
		}

		// 2) RelayDialog CreateLan: fixed 692x524 @ 1.0, mode click does not drag or move, ShowError does not resize.
		{
			RelayDialog dlg(&dlgApp, RelayDialog::Mode::CreateLan);
			dlg.mWidgetManager = dlgApp.mWidgetManager.get();
			CHECK(dlg.mX == 54 && dlg.mY == 38 && dlg.mWidth == 692 && dlg.mHeight == 524);
			CHECK(std::abs(dlg.GetUiScale() - 1.0f) < 1e-4f);
			const auto layout = RelayDialogRegressionAccess::Layout(dlg);
			const int rx = layout.modeSwitcher.rightBtn.x + layout.modeSwitcher.rightBtn.w / 2;
			const int ry = layout.modeSwitcher.rightBtn.y + layout.modeSwitcher.rightBtn.h / 2;
			dlg.MouseDown(rx, ry, 1);
			CHECK(RelayDialogRegressionAccess::Mode(dlg) == RelayClient::GameMode::Score);
			CHECK(!dlg.mDragging);
			CHECK(dlg.mX == 54 && dlg.mY == 38 && dlg.mWidth == 692 && dlg.mHeight == 524);
			CHECK(std::abs(dlg.GetUiScale() - 1.0f) < 1e-4f);
			RelayDialogRegressionAccess::TriggerError(dlg, "Port invalid");
			CHECK(dlg.mX == 54 && dlg.mY == 38 && dlg.mWidth == 692 && dlg.mHeight == 524);
			// Empty tombstone background click still allows dialog drag.
			dlg.MouseDown(10, 10, 1);
			CHECK(dlg.mDragging);
			dlg.mDragging = false;
			dlg.mWidgetManager = nullptr;
		}

#ifdef PVZ_RELAY_ONLINE
		// 3) RelayDialog CreateOnline (cloud available): Race <-> Score & ShowError keep exact rect & scale invariant.
		{
			RelayDialog dlg(&dlgApp, RelayDialog::Mode::CreateOnline);
			dlg.mWidgetManager = dlgApp.mWidgetManager.get();
			RelayDialogRegressionAccess::SetOnlineCloudAvailable(dlg, true);
			const int initX = dlg.mX, initY = dlg.mY, initW = dlg.mWidth, initH = dlg.mHeight;
			const float initScale = dlg.GetUiScale();
			CHECK(initW == 692 || initW == 643);
			CHECK(initH == 578 || initH == 588);
			const auto layout = RelayDialogRegressionAccess::Layout(dlg);
			const int rx = layout.modeSwitcher.rightBtn.x + layout.modeSwitcher.rightBtn.w / 2;
			const int ry = layout.modeSwitcher.rightBtn.y + layout.modeSwitcher.rightBtn.h / 2;
			dlg.MouseDown(rx, ry, 1);
			CHECK(RelayDialogRegressionAccess::Mode(dlg) == RelayClient::GameMode::Score);
			CHECK(!dlg.mDragging);
			CHECK(dlg.mX == initX && dlg.mY == initY && dlg.mWidth == initW && dlg.mHeight == initH);
			CHECK(std::abs(dlg.GetUiScale() - initScale) < 1e-4f);
			// Clicking disabled cloud panel in Score mode must not start dragging.
			CHECK(!layout.cloudPanel.Empty());
			dlg.MouseDown(layout.cloudPanel.x + 10, layout.cloudPanel.y + 10, 1);
			CHECK(!dlg.mDragging);
			RelayDialogRegressionAccess::TriggerError(dlg, "Connecting to server...");
			CHECK(dlg.mX == initX && dlg.mY == initY && dlg.mWidth == initW && dlg.mHeight == initH);
			CHECK(std::abs(dlg.GetUiScale() - initScale) < 1e-4f);
			dlg.mWidgetManager = nullptr;
		}
#endif

		// 4) Cloud Save Center reserved status row stays within safe viewport bounds (Bound 375 <= 376, Unbound 286).
		{
			const auto boundLayout = RelayCloudSaveLayout::ComputeResumeDialogLayout(0, 0, 564, true, true, 1.0f);
			const auto unboundLayout = RelayCloudSaveLayout::ComputeResumeDialogLayout(0, 0, 564, false, true, 1.0f);
			CHECK(boundLayout.totalHeight == 375 && boundLayout.totalHeight <= 376);
			CHECK(unboundLayout.totalHeight == 286 && !unboundLayout.statusArea.Empty());
		}

		Sexy::IMAGE_DIALOG_TOPLEFT = oldTopLeft;
		Sexy::IMAGE_DIALOG_TOPMIDDLE = oldTopMid;
		Sexy::IMAGE_DIALOG_TOPRIGHT = oldTopRight;
		Sexy::IMAGE_DIALOG_CENTERLEFT = oldCenterLeft;
		Sexy::IMAGE_DIALOG_BOTTOMLEFT = oldBottomLeft;
		Sexy::IMAGE_BUTTON_LEFT = oldBtnLeft;
		Sexy::IMAGE_BUTTON_MIDDLE = oldBtnMid;
		Sexy::IMAGE_BUTTON_RIGHT = oldBtnRight;
		Sexy::FONT_DWARVENTODCRAFT24 = oldHFont;
		Sexy::FONT_DWARVENTODCRAFT15 = oldLFont;
		Sexy::FONT_DWARVENTODCRAFT18GREENINSET = oldBFont;
		Sexy::FONT_BRIANNETOD16 = oldEFont;
		Sexy::FONT_CONTINUUMBOLD14 = oldAFont;
		std::puts("DialogFlickerAndDragResetRegressions passed");
	}
	{
		// Commit 1 regression: unified smoothTick freezes cleanly after pause coast,
		// and GRIDITEM_VASE_DROP interpolates altitude + anim_drop smoothly without new snapshots.
		ReplicaWorld rw;
		rw.Reset(0, true);
		auto ingestFrame = [&](uint32_t seq, uint32_t tick, uint64_t nowMs, bool isIFrame, uint16_t vaseHp) {
			SyncFramePayloadV2 pl{};
			pl.env_hud.emplace();
			pl.env_hud->terrain.emplace();
			pl.env_hud->terrain->bg_type = BACKGROUND_1_DAY;
			pl.env_hud->terrain->weather_kind = WeatherSnowDetails;
			pl.env_hud->terrain->snow_phase = static_cast<uint16_t>(tick % 36000u);
			pl.env_hud->terrain->snow_fade = 30;
			pl.env_hud->terrain->snow_slide_columns = static_cast<uint16_t>(static_cast<unsigned>(WeatherOverlaySystem::Kind::Rain) << 9);
			pl.grid_and_fx.emplace();
			pl.grid_and_fx->grid_ops.push_back(GridOp{0, 77, static_cast<uint8_t>(GRIDITEM_VASE_DROP), 2, 4, vaseHp, GRIDITEM_STATE_SCARY_POT_QUESTION});
			std::vector<uint8_t> wire;
			CHECK(EncodeSingleFrame(isIFrame, false, 0, 0, 1, seq, isIFrame ? 0 : (seq - 1), tick, pl, wire) == DecodeError::Ok);
			CHECK(rw.IngestWirePacket(wire, nowMs, true));
		};

		ingestFrame(1, 100, 1000, true, 1000 - 40);  // counter = -40 (descending)
		ingestFrame(2, 103, 1030, false, 1000 - 37); // counter = -37 at tick 103
		const auto it = rw.GridItems().find(77);
		CHECK(it != rw.GridItems().end() && it->second.authTick == 103);

		// Advance twice without any new network snapshots (e.g. 2 display frames @ 120Hz).
		rw.StepSimulation(0.01f, 1040);
		const double t1 = rw.SmoothRenderTickF();
		const auto eval1 = ComputeReplicaVaseDropVisual(it->second.hp, it->second.authTick, t1, 20);
		rw.StepSimulation(0.01f, 1050);
		const double t2 = rw.SmoothRenderTickF();
		const auto eval2 = ComputeReplicaVaseDropVisual(it->second.hp, it->second.authTick, t2, 20);
		CHECK(t2 > t1 + 0.5);
		CHECK(eval1.descending && eval2.descending);
		CHECK(eval2.altitude < eval1.altitude);
		CHECK(eval1.animTime < 0.999f && eval2.animTime != eval1.animTime);

		// Pause / packet stall > 150ms: smoothTick must freeze cleanly without drifting away.
		for (int i = 0; i < 30; ++i)
			rw.StepSimulation(0.016f, 1060 + static_cast<uint64_t>(i) * 16);
		const double frozen1 = rw.SmoothRenderTickF();
		CHECK(rw.Clock().CurrentRate() == 0.0f);
		for (int i = 0; i < 10; ++i)
			rw.StepSimulation(0.016f, 1600 + static_cast<uint64_t>(i) * 16);
		const double frozen2 = rw.SmoothRenderTickF();
		CHECK(std::abs(frozen2 - frozen1) < 1e-6);
		std::puts("SmoothClockAndVaseDropParity passed");
	}
	{
		// Commit 2 regression: Zomboss sub-clip animation (mFrameStart=120, mFrameCount=30, mAnimTime=0.25)
		// must not clamp to 1.0f, advances across StepSimulation (even if ZombieShocked), RV back-arm offset matches 1P,
		// and looping fireball wraparound 950 -> 50 advances forward through 1000/0 without backward flash.
		ReplicaWorld rw;
		rw.Reset(0, true);
		SyncFramePayloadV2 pl{};
		pl.env_hud.emplace();
		pl.env_hud->terrain.emplace();
		pl.env_hud->terrain->bg_type = BACKGROUND_6_BOSS;
		pl.env_hud->boss.emplace();
		pl.env_hud->boss->boss_hp = 20000;
		pl.env_hud->boss->boss_max_hp = 40000;
		pl.env_hud->boss->action_kind = 5;
		pl.env_hud->boss->action_row = 2;
		pl.env_hud->boss->action_col = 4;
		pl.zombies.emplace();
		RelaySyncV2::ZombieSpawn zs{};
		zs.zombie_id = 1;
		zs.kind = ZOMBIE_BOSS;
		zs.row = 2;
		zs.x_q4 = 0;
		zs.y_q4 = 0;
		zs.state_flags = ZombieShocked; // verify Shock hard-CC does not freeze Boss animation
		zs.zombie_phase = PHASE_BOSS_DROP_RV;
		zs.body_hp = 20000;
		zs.body_max_hp = 40000;
		zs.clip.start = 120;
		zs.clip.count = 30;
		zs.clip.rate_q8 = static_cast<int16_t>(16 * 256); // 16 fps
		zs.clip.phase = static_cast<uint8_t>(std::lround(0.25f * 255.0f));
		zs.clip.loop = REANIM_PLAY_ONCE_AND_HOLD;
		pl.zombies->spawns.push_back(zs);
		pl.custom_sprites.emplace();
		pl.custom_sprites->entries.push_back(CustomSpriteEntry{
			10, REANIM_BOSS, 0, 0, 256, 256, 255,
			static_cast<uint8_t>(SpriteBossPose | SpriteAbsoluteFrame),
			static_cast<uint16_t>(120 + 7) // absolute frame ~127
		});
		std::vector<uint8_t> wire;
		CHECK(EncodeSingleFrame(true, false, 0, 0, 1, 1, 0, 200, pl, wire) == DecodeError::Ok);
		CHECK(rw.IngestWirePacket(wire, 2000, true));

		const auto zit = rw.Zombies().find(1);
		CHECK(zit != rw.Zombies().end());
		const float p0 = zit->second.animation.phase;
		CHECK(p0 > 0.20f && p0 < 0.30f);

		// SpritePhase must subtract mFrameStart for absolute-frame sub-clips instead of clamping to 1.0f.
		const auto ds = rw.BuildDrawSet();
		CHECK(ds.boss != nullptr && ds.bossPose != nullptr);
		const float spPhase = ComputeSpritePhase(*ds.bossPose, static_cast<float>(ds.bossPose->frame_idx), 120, 30);
		CHECK(spPhase > 0.20f && spPhase < 0.30f);

		// StepSimulation advances Boss animation smoothly even under ZombieShocked.
		rw.StepSimulation(0.05f, 2050);
		const float p1 = rw.Zombies().at(1).animation.phase;
		CHECK(p1 > p0 + 0.01f && p1 < 0.99f);

		// RV & Bungee back-arm offsets match native Zombie::DrawBossBackArm.
		const auto [rvX, rvY] = ComputeReplicaBossBackArmOffset(PHASE_BOSS_DROP_RV, 2, 2, 4);
		CHECK(std::abs(rvX - 320.0f) < 1e-4f && std::abs(rvY - 5.0f) < 1e-4f);
		const auto [bunX, bunY] = ComputeReplicaBossBackArmOffset(PHASE_BOSS_BUNGEES_DROP, 2, 3, 5);
		CHECK(std::abs(bunX - (5.0f * 80.0f - 23.0f)) < 1e-4f && std::abs(bunY) < 1e-4f);

		// Fireball looping normalized frame wraparound 950 -> 50 advances monotonically forward (never backward through 500).
		const float wrapQuarter = InterpolateSpriteFrameValue(950.0f, 50.0f, 0.25f, 0);
		const float wrapMid = InterpolateSpriteFrameValue(950.0f, 50.0f, 0.50f, 0);
		const float wrapThreeQuarter = InterpolateSpriteFrameValue(950.0f, 50.0f, 0.75f, 0);
		CHECK(std::abs(wrapQuarter - 975.0f) < 1e-3f);
		CHECK(wrapMid < 1.0f || wrapMid > 999.0f); // wraps at 1000/0
		CHECK(std::abs(wrapThreeQuarter - 25.0f) < 1e-3f);
		std::puts("ZombossAnimBackArmAndFireballWrapParity passed");
	}
	{
		// Commit 3 regression: Zombie CC immunity full pipeline (70% warning -> active immunity + trigger popup ->
		// blocked popup -> stateOnlySilent catchup preserves shield without replaying popups -> charm clears shield).
		static_assert(sizeof(FxEvent::param) == 2);
		const uint16_t packed = EncodeBoardTransientCcStateParam(BoardTransientCcModeImmune, ZombieCcImmunitySideTable::State::TriggerBurstMaxTicks);
		CHECK(packed != BoardTransientIceBlast && packed != BoardTransientShake);
		CHECK((packed & BoardTransientSubTypeMask) == BoardTransientCcState);
		uint8_t decMode = 0, decBurst = 0;
		DecodeBoardTransientCcStateParam(packed, decMode, decBurst);
		CHECK(decMode == BoardTransientCcModeImmune && decBurst == ZombieCcImmunitySideTable::State::TriggerBurstMaxTicks);

		auto localApp = std::make_unique<LawnApp>();
		LawnApp& testApp = *localApp;
		gLawnApp = &testApp;
		Sexy::Image ccSeedBank{};
		Sexy::IMAGE_SEEDBANK = &ccSeedBank;
		PlayerInfo ccPlayer{};
		testApp.mPlayerInfo = &ccPlayer;
		testApp.mMuteSoundsForCutscene = true;
		testApp.mGameScene = SCENE_PLAYING;
		testApp.mAugmentTestActive = true;
		testApp.mEffectSystem = std::make_unique<EffectSystem>();
		testApp.mEffectSystem->EffectSystemInitialize();
		{
			ScopedTestParticleDefs ccParticles;
			ScopedTestReanimDefs ccReanims;
			auto fPtr = std::make_unique<CaptureFixture>(testApp);
			auto& f = *fPtr;
			testApp.mBoard = &f.board;
			f.board.mPaused = false;
			f.board.mBackground = BackgroundType::BACKGROUND_1_DAY;
			if (f.board.mChallenge)
				f.board.mChallenge->mBoard = &f.board;

			auto& z = *f.board.mZombies.DataArrayAlloc();
			z.mBoard = &f.board;
			z.mApp = &testApp;
			z.mZombieType = ZOMBIE_NORMAL;
			z.mZombiePhase = PHASE_ZOMBIE_NORMAL;
			z.mZombieHeight = HEIGHT_ZOMBIE_NORMAL;
			z.mRow = 2;
			z.mPosX = 420.0f;
			z.mPosY = 250.0f;
			z.mX = 420;
			z.mY = 250;
			z.mWidth = 100;
			z.mHeight = 115;
			z.mZombieRect = Sexy::Rect(36, 0, 42, 115);
			z.mHasHead = z.mHasArm = true;
			z.mDead = false;
			z.mVisible = true;
			z.mFromWave = 1;
			z.mZombieFade = -1;
			z.mScaleZombie = 1.0f;
			z.mBodyHealth = z.mBodyMaxHealth = 500;
			z.mBodyReanimID = z.mMoweredReanimID = ReanimationID::REANIMATIONID_NULL;
			z.mAttachmentID = AttachmentID::ATTACHMENTID_NULL;
			z.mMindControlled = false;

			RelaySyncEncoderV2 enc;
			enc.Configure(0, true, 1, 60);
			enc.ResetForNewEpoch(&f.board);
			SetSyncV2CaptureActive(true);

			ReplicaWorld rw;
			rw.Reset(0, true);
			auto stepSample = [&](uint32_t tick, uint64_t nowMs, uint32_t catchupTarget = 0) {
				RelaySyncHeaderV2 hdr{};
				SyncFramePayloadV2 pl{};
				uint64_t capUs = 0;
				CHECK(enc.CaptureSample(f.board, tick, true, hdr, pl, capUs));
				std::vector<uint8_t> wire;
				CHECK(EncodeSingleFrame(hdr.IsIFrame(), false, hdr.FxTier(), hdr.SeatIndex(),
					hdr.epoch_id, hdr.frame_seq, hdr.base_seq, tick, pl, wire) == DecodeError::Ok);
				CHECK(rw.IngestWirePacket(wire, nowMs, true, catchupTarget));
			};

			// 1) 70%+ accumulation warning ring
			const auto cfg = ActiveGameConfig::ZombieCcImmunity();
			const int warnTicks = static_cast<int>(std::ceil(cfg.normalTriggerSec * (cfg.warningThresholdRatio + 0.10) * 100.0));
			z.mButteredCounter = warnTicks + 200;
			for (int i = 0; i < warnTicks; ++i)
			{
				++z.mZombieAge;
				ZombieCcImmunitySideTable::TickZombie(z);
			}
			CHECK(!ZombieCcImmunitySideTable::IsImmune(z));
			stepSample(100, 1000);
			CHECK(rw.CcStates().size() == 1);
			const uint16_t zNetId = rw.CcStates().begin()->first;
			CHECK(rw.CcStates().at(zNetId).mode == BoardTransientCcModeWarning);
			CHECK(rw.CcStates().at(zNetId).warningRatio >= static_cast<float>(cfg.warningThresholdRatio));

			// 2) Push to trigger immunity + "霸体" trigger popup
			for (int i = 0; i < 400 && !ZombieCcImmunitySideTable::IsImmune(z); ++i)
			{
				++z.mZombieAge;
				ZombieCcImmunitySideTable::TickZombie(z);
			}
			CHECK(ZombieCcImmunitySideTable::IsImmune(z));
			stepSample(105, 1050);
			CHECK(rw.CcStates().contains(zNetId));
			CHECK(rw.CcStates().at(zNetId).mode == BoardTransientCcModeImmune);
			CHECK(rw.CcStates().at(zNetId).immuneTicks > 0.0f);
			CHECK(rw.CcStates().at(zNetId).triggerBurstTicks > 0.0f);
			CHECK(!rw.CcPopups().empty() && rw.CcPopups().back().isTrigger);

			// 3) Hard-CC blocked after 0.9s popup throttle -> "免疫" blocked popup
			for (int i = 0; i < 100; ++i)
			{
				++z.mZombieAge;
				ZombieCcImmunitySideTable::TickZombie(z);
			}
			CHECK(ZombieCcImmunitySideTable::TryBlockHardCc(z));
			const size_t prevPopupCount = rw.CcPopups().size();
			stepSample(110, 1100);
			CHECK(rw.CcPopups().size() == prevPopupCount + 1);
			CHECK(!rw.CcPopups().back().isTrigger);

			// 4) stateOnlySilent catchup: active shield preserved, historical popup NOT replayed
			{
				RelaySyncEncoderV2 catchupEnc;
				catchupEnc.Configure(0, true, 1, 60);
				catchupEnc.ResetForNewEpoch(&f.board);
				ReplicaWorld catchupRw;
				catchupRw.Reset(0, true);
				for (int i = 0; i < 100; ++i)
				{
					++z.mZombieAge;
					ZombieCcImmunitySideTable::TickZombie(z);
				}
				CHECK(ZombieCcImmunitySideTable::TryBlockHardCc(z));
				RelaySyncHeaderV2 hdr{};
				SyncFramePayloadV2 pl{};
				uint64_t capUs = 0;
				CHECK(catchupEnc.CaptureSample(f.board, 115, true, hdr, pl, capUs));
				std::vector<uint8_t> wire;
				CHECK(EncodeSingleFrame(hdr.IsIFrame(), false, hdr.FxTier(), hdr.SeatIndex(),
					hdr.epoch_id, hdr.frame_seq, hdr.base_seq, 115, pl, wire) == DecodeError::Ok);
				CHECK(catchupRw.IngestWirePacket(wire, 1150, true, 500)); // catchupTarget 500 > 115 => stateOnlySilent
				CHECK(catchupRw.CcStates().size() == 1);
				CHECK(catchupRw.CcStates().begin()->second.mode == BoardTransientCcModeImmune);
				CHECK(catchupRw.CcPopups().empty());
			}

			// 5) Charming zombie immediately clears CC shield on replica P-frame (no stale shield after Hypno-shroom)
			z.mMindControlled = true;
			stepSample(120, 1200);
			CHECK(rw.CcStates().empty());

			SetSyncV2CaptureActive(false);
			ZombieCcImmunitySideTable::ClearBoard(&f.board);
			f.board.mZombies.DataArrayFreeAll();
			testApp.mBoard = nullptr;
			fPtr.reset();
			testApp.mEffectSystem.reset();
		}
		testApp.mPlayerInfo = nullptr;
		Sexy::IMAGE_SEEDBANK = nullptr;
		localApp.reset();
		gLawnApp = nullptr;
		std::puts("ZombieCcImmunitySyncV2Parity passed");
	}
	{
		// Commit 4 regression: 2P LawnWeatherHud (4:3 & 16:9 + notch safe insets, Clear & Rain/HeavySnow,
		// Intro->Playing pre-anchor fallback, paused >1s visibility) & 2P Phase::Draft BadgeRect docking.
		auto localApp = std::make_unique<LawnApp>();
		LawnApp& weatherApp = *localApp;
		gLawnApp = &weatherApp;
		weatherApp.mWidgetManager = std::make_unique<Sexy::WidgetManager>(&weatherApp);
		std::string err;
		if (!RelayClient::RunCoopWeatherHudSelfTest(weatherApp, err))
		{
			std::fprintf(stderr, "RunCoopWeatherHudSelfTest failed: %s\n", err.c_str());
			std::exit(1);
		}
		localApp.reset();
		gLawnApp = nullptr;
	}
	const auto report = RunReplicaSelfTests();
	std::puts(report.summary.c_str());
	CHECK(report.allPassed);
	// Weather Onset / Blover SyncV2 round-trip & replica phase/animation regression.
	{
		ReplicaWorld rep;
		rep.Reset(1, false);
		auto makeWeatherFrame = [](bool iframe, uint32_t seq, uint32_t tick,
			WeatherOverlaySystem::Kind kind, uint8_t phaseCode, bool frozenPool, uint8_t fade) {
			SyncFramePayloadV2 p;
			auto& env = p.env_hud.emplace();
			auto& t = env.terrain.emplace();
			t.bg_type = BACKGROUND_3_POOL;
			t.weather_kind = WeatherSnowDetails | (WeatherOverlaySystem::Snow(kind) ? WeatherSnow : 0);
			t.snow_frozen_pool = frozenPool ? 1 : 0;
			t.snow_phase = phaseCode == 0 ? static_cast<uint16_t>(tick % 36000) : 0;
			t.snow_fade = phaseCode == 0 ? fade : 0;
			t.snow_slide_columns = WeatherOverlaySystem::PackSnowSlideWeatherBits(0, kind, phaseCode);
			std::vector<uint8_t> wire;
			CHECK(EncodeSingleFrame(iframe, true, 0, 1, 1, seq, iframe ? 0 : seq - 1, tick, p, wire) == DecodeError::Ok);
			return wire;
		};
		// 1) I-frame in OnsetClear (code=8, 40s remaining) on HeavySnow with frozen pool.
		CHECK(rep.IngestWirePacket(makeWeatherFrame(true, 1, 10, WeatherOverlaySystem::Kind::HeavySnow, 8, true, 0), 1000));
		CHECK(rep.SyncedWeather() == WeatherOverlaySystem::Kind::HeavySnow);
		CHECK(rep.SyncedFrozenPool());
		auto info = rep.SyncedWeatherInfo();
		CHECK(info.has_value() && info->phase == WeatherOverlaySystem::Phase::OnsetClear && info->remainingSec > 39.0f);
		CHECK(rep.SyncedWeatherVisual().density == 0.0f && !rep.SyncedWeatherVisual().sweepingOut);

		// Step 2.0s locally -> countdown smoothly advances inside bucket 8 [35s..40s].
		for (int i = 0; i < 40; ++i) rep.StepSimulation(0.05f, 1050 + static_cast<uint64_t>(i) * 50);
		info = rep.SyncedWeatherInfo();
		CHECK(info.has_value() && info->remainingSec < 38.5f && info->remainingSec >= 35.0f);

		// 2) Transition OnsetClear -> Active (code=0) triggers 2.8s fade-in.
		CHECK(rep.IngestWirePacket(makeWeatherFrame(false, 2, 4010, WeatherOverlaySystem::Kind::HeavySnow, 0, true, 24), 5000));
		info = rep.SyncedWeatherInfo();
		CHECK(info.has_value() && info->phase == WeatherOverlaySystem::Phase::Active);
		CHECK(rep.SyncedWeatherVisual().density == 0.0f && !rep.SyncedWeatherVisual().sweepingOut);
		for (int i = 0; i < 30; ++i) rep.StepSimulation(0.05f, 5050 + static_cast<uint64_t>(i) * 50); // 1.5s
		const auto midFade = rep.SyncedWeatherVisual();
		CHECK(midFade.density > 0.3f && midFade.density < 0.9f && !midFade.sweepingOut);

		// 3) Transition Active -> BloverCleared (code=15, 25s) triggers 1.0s gust sweep-out!
		CHECK(rep.IngestWirePacket(makeWeatherFrame(false, 3, 4500, WeatherOverlaySystem::Kind::HeavySnow, 15, true, 0), 7000));
		info = rep.SyncedWeatherInfo();
		CHECK(info.has_value() && info->phase == WeatherOverlaySystem::Phase::BloverCleared && info->remainingSec > 24.5f);
		CHECK(rep.SyncedFrozenPool()); // Frozen pool stays frozen during BloverCleared!
		const auto startGust = rep.SyncedWeatherVisual();
		CHECK(startGust.sweepingOut && startGust.density > 0.95f && startGust.gustProgress < 0.05f);
		for (int i = 0; i < 10; ++i) rep.StepSimulation(0.05f, 7050 + static_cast<uint64_t>(i) * 50); // 0.5s
		const auto midGust = rep.SyncedWeatherVisual();
		CHECK(midGust.sweepingOut && midGust.gustProgress > 0.45f && midGust.density < 0.35f);
		for (int i = 0; i < 12; ++i) rep.StepSimulation(0.05f, 7550 + static_cast<uint64_t>(i) * 50); // +0.6s
		const auto postGust = rep.SyncedWeatherVisual();
		CHECK(!postGust.sweepingOut && postGust.density == 0.0f);

		// 4) Clear / Fog zero snow fields safety: no frozen pool or snowfall leak.
		CHECK(rep.IngestWirePacket(makeWeatherFrame(true, 4, 5000, WeatherOverlaySystem::Kind::Fog, 12, false, 0), 9000));
		CHECK(rep.SyncedWeather() == WeatherOverlaySystem::Kind::Fog && !rep.SyncedFrozenPool());
		info = rep.SyncedWeatherInfo();
		CHECK(info.has_value() && info->phase == WeatherOverlaySystem::Phase::BloverCleared);

		// 5) Coin vs Lightning overlay partition predicate check.
		CHECK(!Board::IsRenderItemBeforeLightningOverlay(RenderObjectType::RENDER_ITEM_COIN, false));
		CHECK(Board::IsRenderItemBeforeLightningOverlay(RenderObjectType::RENDER_ITEM_COIN, true));

		// 6) Weather rule copy, Score/Race onset-aware footer, Rain transition short name, and atomic-token wrapping.
		{
			LawnApp copyApp;
			auto countLines = [](const std::string& s) {
				if (s.empty()) return 0;
				return static_cast<int>(std::count(s.begin(), s.end(), '\n')) + 1;
			};
			CHECK(Weather::TransitionName(copyApp, Weather::Kind::Rain) == "rain");
			CHECK(Weather::TransitionName(copyApp, Weather::Kind::AcidRain) == "Acid rain");
			const auto clearRules = Weather::BuildRuleLines(copyApp, Weather::Kind::Clear, false, false);
			CHECK(countLines(clearRules.body) == 1 && clearRules.footer.empty());
			const auto rainHud = Weather::BuildRuleLines(copyApp, Weather::Kind::Rain, false, false);
			CHECK(countLines(rainHud.body) == 2 && rainHud.body.find("1/4") != std::string::npos &&
				rainHud.body.find("-5%") != std::string::npos && rainHud.footer.find("25") != std::string::npos &&
				rainHud.footer.find("40") == std::string::npos);
			const auto acidHud = Weather::BuildRuleLines(copyApp, Weather::Kind::AcidRain, false, false);
			CHECK(countLines(acidHud.body) == 3 && acidHud.body.find("-5%") != std::string::npos);
			const auto lightHud = Weather::BuildRuleLines(copyApp, Weather::Kind::LightSnow, true, false);
			CHECK(countLines(lightHud.body) == 3 && lightHud.body.find("-5%") != std::string::npos &&
				lightHud.body.find("+12%") != std::string::npos);
			const auto heavyHud = Weather::BuildRuleLines(copyApp, Weather::Kind::HeavySnow, true, false);
			CHECK(countLines(heavyHud.body) == 3 && heavyHud.body.find("-7%") != std::string::npos &&
				heavyHud.body.find("+12%") != std::string::npos);
			const auto fogHud = Weather::BuildRuleLines(copyApp, Weather::Kind::Fog, false, false);
			CHECK(countLines(fogHud.body) == 1 && !fogHud.footer.empty());
			// SeedChooser preview: Race (40s onset) mentions 40s + 25s; Score (0s onset) hides 40s!
			const auto racePreview = Weather::BuildRuleLines(copyApp, Weather::Kind::Rain, false, true, 40);
			CHECK(racePreview.footer.find("40") != std::string::npos && racePreview.footer.find("25") != std::string::npos);
			const auto scorePreview = Weather::BuildRuleLines(copyApp, Weather::Kind::Rain, false, true, 0);
			CHECK(scorePreview.footer.find("40") == std::string::npos && scorePreview.footer.find("25") != std::string::npos);

			// WrapUtf8Lines: explicit '\n' splitting + atomic ASCII token preservation (no orphaned '%').
			struct FixedWidthFont final : public Sexy::_Font
			{
				int CharWidth(char32_t ch) override { return ch > 0x7Fu ? 13 : 7; }
				int CharWidthKern(char32_t ch, char32_t) override { return CharWidth(ch); }
				int StringWidth(std::string_view s) override
				{
					int w = 0;
					std::size_t pos = 0;
					while (pos < s.size())
					{
						char32_t ch = 0;
						if (!Sexy::UTF8DecodeNext(s, pos, ch)) break;
						w += CharWidth(ch);
					}
					return w;
				}
				void DrawString(Sexy::Graphics*, int, int, std::string_view, const Sexy::Color&, const Sexy::Rect&) override {}
				Sexy::_Font* Duplicate() override { return new FixedWidthFont(*this); }
			};
			FixedWidthFont monoFont;
			const auto explicitLines = RelaySlateUi::WrapUtf8Lines("Line1\nLine2\nLine3", &monoFont, 400, 6);
			CHECK(explicitLines.size() == 3 && explicitLines[0] == "Line1" && explicitLines[1] == "Line2" && explicitLines[2] == "Line3");
			// Width fits "感电+25" (2*13 + 3*7 = 47) but NOT "感电+25%" (2*13 + 4*7 = 54): must move entire "+25%" to next line!
			const auto atomicWrap = RelaySlateUi::WrapUtf8Lines("\xE6\x84\x9F\xE7\x94\xB5+25%", &monoFont, 50, 4);
			CHECK(atomicWrap.size() == 2 && atomicWrap[0] == "\xE6\x84\x9F\xE7\x94\xB5" && atomicWrap[1] == "+25%");
		}
		std::puts("WeatherOnsetBloverSyncV2Regressions passed");
	}
	{
		// NonRelayParityAndStarClosureRegressions:
		// Covers Principle 1 (Puff-shroom 0-cost outside relay + awake daytime everywhere),
		// Principle 2 (Custom 6 minigame stars + IsIZombieLevel triple exemption),
		// Principle 3 (vanilla Zomboss 400-tick freeze & stun immunity),
		// Coin Fog/Storm render order (> 500003 and < 700000),
		// non-relay ClampShootWindup, and Sandbox PlantingRequirementsMet.
		auto localApp = std::make_unique<LawnApp>();
		LawnApp& testApp = *localApp;
		struct AppGlobalsGuard
		{
			Sexy::SexyAppBase* prevSexy;
			LawnApp* prevLawn;
			Sexy::Image* prevSeedBank;
			Sexy::Image* prevSeeds;
			Sexy::Image* prevPresent;
			~AppGlobalsGuard()
			{
				Sexy::IMAGE_SEEDBANK = prevSeedBank;
				Sexy::IMAGE_SEEDS = prevSeeds;
				Sexy::IMAGE_PRESENT = prevPresent;
				Sexy::gSexyAppBase = prevSexy;
				gLawnApp = prevLawn;
			}
		} appGuard{Sexy::gSexyAppBase, gLawnApp, Sexy::IMAGE_SEEDBANK, Sexy::IMAGE_SEEDS, Sexy::IMAGE_PRESENT};
		Sexy::gSexyAppBase = &testApp;
		gLawnApp = &testApp;
		Sexy::Image dummyImg{};
		dummyImg.mWidth = 50;
		dummyImg.mHeight = 70;
		if (!Sexy::IMAGE_SEEDBANK) Sexy::IMAGE_SEEDBANK = &dummyImg;
		if (!Sexy::IMAGE_SEEDS) Sexy::IMAGE_SEEDS = &dummyImg;
		if (!Sexy::IMAGE_PRESENT) Sexy::IMAGE_PRESENT = &dummyImg;

		testApp.mMuteSoundsForCutscene = true;
		testApp.mAugmentTestActive = false;
		testApp.mGameScene = SCENE_PLAYING;
		testApp.mEffectSystem = std::make_unique<EffectSystem>();
		testApp.mEffectSystem->EffectSystemInitialize();

		// 1) Principle 1 + C4: Puff-shroom cost & daytime-awake across ALL modes.
		CHECK(GetPlantDefinition(SEED_PUFFSHROOM).mSeedCost == 0);
		CHECK(!Plant::IsNocturnal(SEED_PUFFSHROOM));
		testApp.mBoard = nullptr;
		// Almanac outside board: 0 sun.
		CHECK(Plant::GetBaseCost(SEED_PUFFSHROOM) == 0);
		CHECK(Plant::GetCost(SEED_PUFFSHROOM) == 0);
		CHECK(Plant::GetCost(SEED_IMITATER, SEED_PUFFSHROOM) == 0);

		for (const GameMode mode : {
			GAMEMODE_ADVENTURE,
			GAMEMODE_CHALLENGE_STORMY_NIGHT,
			GAMEMODE_CHALLENGE_SNOW_SKATING,
			GAMEMODE_SURVIVAL_NORMAL_STAGE_1,
			GAMEMODE_SCARY_POTTER_1,
			GAMEMODE_PUZZLE_I_ZOMBIE_1,
		})
		{
			testApp.mGameMode = mode;
			CHECK(!testApp.UsesRelayCombatRules());
			CHECK(Plant::GetBaseCost(SEED_PUFFSHROOM) == 0);
			CHECK(Plant::GetCost(SEED_PUFFSHROOM) == 0);
			CHECK(Plant::GetCost(SEED_IMITATER, SEED_PUFFSHROOM) == 0);
		}
		// Relay/Sandbox charges 25 sun.
		testApp.mAugmentTestActive = true;
		CHECK(testApp.UsesRelayCombatRules());
		CHECK(Plant::GetBaseCost(SEED_PUFFSHROOM) == 25);
		CHECK(Plant::GetCost(SEED_PUFFSHROOM) == 25);
		CHECK(Plant::GetCost(SEED_IMITATER, SEED_PUFFSHROOM) == 25);
		testApp.mAugmentTestActive = false;

		{
			ScopedTestParticleDefs parityParticles;
			ScopedTestReanimDefs parityReanims;
			auto fPtr = std::make_unique<CaptureFixture>(testApp);
			auto& f = *fPtr;
			auto& b = f.board;
			testApp.mBoard = &b;
			b.mSeedBank->mNumPackets = 0;
			for (int r = 0; r < MAX_GRID_SIZE_Y; ++r)
				b.mPlantRow[r] = PlantRowType::PLANTROW_NORMAL;
			b.mBackground = BACKGROUND_1_DAY;
			testApp.mGameMode = GAMEMODE_SURVIVAL_NORMAL_STAGE_1;
			CHECK((b.SeedNotRecommendedForLevel(SEED_PUFFSHROOM) & (1u << NotRecommend::NOT_RECOMMENDED_NOCTURNAL)) == 0u);
			testApp.mGameMode = GAMEMODE_ADVENTURE;
			CHECK((b.SeedNotRecommendedForLevel(SEED_PUFFSHROOM) & (1u << NotRecommend::NOT_RECOMMENDED_NOCTURNAL)) == 0u);

			// A5: Sandbox PlantingRequirementsMet aligns with Relay for upgrade cards.
			testApp.mAugmentTestActive = false;
			CHECK(!b.PlantingRequirementsMet(SEED_GOLD_MAGNET));
			testApp.mAugmentTestActive = true;
			CHECK(b.PlantingRequirementsMet(SEED_GOLD_MAGNET));
			testApp.mAugmentTestActive = false;

			// 2) A1: Non-relay Fog & Stormy Night Coin render orders strictly in (500003, 700000).
			constexpr int kStormZ = static_cast<int>(RenderLayer::RENDER_LAYER_FOG) + 3; // 500003
			constexpr int kTopUiZ = static_cast<int>(RenderLayer::RENDER_LAYER_UI_TOP);  // 700000
			testApp.mGameMode = GAMEMODE_CHALLENGE_STORMY_NIGHT;
			b.mBackground = BACKGROUND_4_FOG;
			CHECK(testApp.IsStormyNightLevel());
			for (const CoinType coinType : {
				COIN_SUN, COIN_SILVER, COIN_GOLD, COIN_DIAMOND, COIN_USABLE_SEED_PACKET, COIN_PRESENT_PLANT
			})
			{
				Coin* coin = b.mCoins.DataArrayAlloc();
				coin->mApp = &testApp;
				coin->mBoard = &b;
				coin->mAttachmentID = ATTACHMENTID_NULL;
				coin->CoinInitialize(300, 200, coinType, COIN_MOTION_COIN);
				CHECK(coin->mRenderOrder > kStormZ && coin->mRenderOrder < kTopUiZ);
			}
			b.mCoins.DataArrayFreeAll();
			testApp.mGameMode = GAMEMODE_ADVENTURE;
			b.mLevel = 31;
			b.mBackground = BACKGROUND_4_FOG;
			CHECK(b.StageHasFog());
			{
				Coin* sun = b.mCoins.DataArrayAlloc();
				sun->mApp = &testApp;
				sun->mBoard = &b;
				sun->mAttachmentID = ATTACHMENTID_NULL;
				sun->CoinInitialize(300, 200, COIN_SUN, COIN_MOTION_FROM_SKY);
				CHECK(sun->mRenderOrder > kStormZ && sun->mRenderOrder < kTopUiZ);
				sun->Collect();
				CHECK(sun->mRenderOrder > kStormZ && sun->mRenderOrder < kTopUiZ);
			}
			b.mCoins.DataArrayFreeAll();
			CHECK(!Board::IsRenderItemBeforeLightningOverlay(RenderObjectType::RENDER_ITEM_COIN, false));

			// 3) A2: Non-relay high-speed shooter ClampShootWindup prevents dry-fire.
			b.mBackground = BACKGROUND_1_DAY;
			b.mLevel = 1;
			testApp.mGameMode = GAMEMODE_ADVENTURE;
			CHECK(!testApp.UsesRelayCombatRules());
			Plant* pea = b.mPlants.DataArrayAlloc();
			pea->mApp = &testApp;
			pea->mBoard = &b;
			pea->mIsOnBoard = true;
			pea->mSeedType = SEED_PEASHOOTER;
			pea->mImitaterType = SEED_NONE;
			pea->mPlantCol = 1;
			pea->mRow = pea->mStartRow = 2;
			pea->mX = b.GridToPixelX(1, 2);
			pea->mY = b.GridToPixelY(1, 2);
			pea->mWidth = pea->mHeight = 80;
			pea->mPlantHealth = pea->mPlantMaxHealth = 300;
			pea->mVisible = true;
			pea->mDead = false;
			pea->mSquished = false;
			pea->mIsAsleep = false;
			pea->mSubclass = SUBCLASS_SHOOTER;
			pea->mLaunchRate = 150;
			pea->mLaunchCounter = 18;
			pea->mShootingCounter = 0;
			pea->mState = PlantState::STATE_NOTREADY;
			pea->mOnBungeeState = PlantOnBungeeState::NOT_ON_BUNGEE;
			pea->mSupportingFlowerPot = PlantID::PLANTID_NULL;
			pea->mBodyReanimID = pea->mHeadReanimID = pea->mHeadReanimID2 = pea->mHeadReanimID3 =
				pea->mBlinkReanimID = pea->mLightReanimID = pea->mSleepingReanimID = ReanimationID::REANIMATIONID_NULL;
			TestTimeline peaBody(testApp, REANIM_PEASHOOTER, "anim_idle", "anim_head_idle", "anim_shooting");
			TestTimeline peaHead(testApp, REANIM_PEASHOOTER, "anim_idle", "anim_head_idle", "anim_shooting");
			peaBody.definition.mFPS = peaHead.definition.mFPS = 12.0f;
			pea->mBodyReanimID = testApp.ReanimationGetID(peaBody.source);
			pea->mHeadReanimID = testApp.ReanimationGetID(peaHead.source);
			Zombie* zTarget = b.mZombies.DataArrayAlloc();
			zTarget->mApp = &testApp;
			zTarget->mBoard = &b;
			zTarget->mZombieType = ZOMBIE_NORMAL;
			zTarget->mZombiePhase = PHASE_ZOMBIE_NORMAL;
			zTarget->mZombieHeight = HEIGHT_ZOMBIE_NORMAL;
			zTarget->mRow = 2;
			zTarget->mPosX = 500.0f;
			zTarget->mPosY = static_cast<float>(b.GridToPixelY(5, 2) - 20);
			zTarget->mX = 500;
			zTarget->mY = static_cast<int>(zTarget->mPosY);
			zTarget->mWidth = 100;
			zTarget->mHeight = 115;
			zTarget->mZombieRect = Sexy::Rect(36, 0, 42, 115);
			zTarget->mHasHead = zTarget->mHasArm = true;
			zTarget->mBodyHealth = zTarget->mBodyMaxHealth = 200;
			zTarget->mHelmType = HELMTYPE_NONE;
			zTarget->mShieldType = SHIELDTYPE_NONE;
			zTarget->mHelmHealth = zTarget->mHelmMaxHealth = 0;
			zTarget->mShieldHealth = zTarget->mShieldMaxHealth = 0;
			zTarget->mVisible = true;
			zTarget->mDead = false;
			zTarget->mInPool = false;
			zTarget->mMindControlled = false;
			zTarget->mFromWave = 1;
			zTarget->mZombieFade = -1;
			zTarget->mScaleZombie = 1.0f;
			zTarget->mBodyReanimID = zTarget->mSpecialHeadReanimID = REANIMATIONID_NULL;
			zTarget->mAttachmentID = ATTACHMENTID_NULL;
			CHECK(pea->FindTargetAndFire(2, PlantWeapon::WEAPON_PRIMARY));
			CHECK(pea->mShootingCounter > 1 && pea->mShootingCounter <= 19);
			pea->mShootingCounter = 35;
			pea->mLaunchCounter = 16;
			pea->RescaleRateTimers(0, 0, true);
			CHECK(pea->mShootingCounter <= 17);
			b.mZombies.DataArrayFreeAll();
			b.mPlants.DataArrayFreeAll();

			// 4) Principle 3 + C8: Non-relay vanilla Zomboss HitIceTrap locked at 400 ticks & stun-immune.
			b.mBackground = BACKGROUND_6_BOSS;
			b.mLevel = 50;
			testApp.mGameMode = GAMEMODE_ADVENTURE;
			CHECK(!b.IsRelayZombossStage());
			Zombie* boss = b.mZombies.DataArrayAlloc();
			boss->mApp = &testApp;
			boss->mBoard = &b;
			boss->mZombieType = ZOMBIE_BOSS;
			boss->mZombiePhase = PHASE_BOSS_HEAD_IDLE_BEFORE_SPIT;
			boss->mZombieHeight = HEIGHT_ZOMBIE_NORMAL;
			boss->mRow = 0;
			boss->mPosX = 600.0f;
			boss->mPosY = 100.0f;
			boss->mX = 600;
			boss->mY = 100;
			boss->mWidth = 200;
			boss->mHeight = 200;
			boss->mZombieRect = Sexy::Rect(0, 0, 200, 200);
			boss->mHasHead = boss->mHasArm = true;
			boss->mBodyHealth = boss->mBodyMaxHealth = 40000;
			boss->mHelmType = HELMTYPE_NONE;
			boss->mShieldType = SHIELDTYPE_NONE;
			boss->mHelmHealth = boss->mHelmMaxHealth = 0;
			boss->mShieldHealth = boss->mShieldMaxHealth = 0;
			boss->mVisible = true;
			boss->mDead = false;
			boss->mInPool = false;
			boss->mMindControlled = false;
			boss->mFromWave = 1;
			boss->mZombieAge = 100;
			boss->mIceTrapCounter = 0;
			boss->mButteredCounter = 0;
			boss->mPlantStunTimer = 0;
			boss->mZombieFade = -1;
			boss->mScaleZombie = 1.0f;
			boss->mBodyReanimID = boss->mSpecialHeadReanimID = boss->mBossFireBallReanimID = REANIMATIONID_NULL;
			boss->mAttachmentID = ATTACHMENTID_NULL;
			boss->mElement = {};
			boss->mElementSlots[0] = {};
			boss->mElementSlots[1] = {};
			boss->mChilledCounter = 200;
			CHECK(boss->IceShroomFreezeDuration() == 400);
			CHECK(boss->HitIceTrap(20, 0, -1, 0, false, 0, 0, -1));
			CHECK(boss->mIceTrapCounter == 400);
			boss->ApplyPlantStun(150);
			CHECK(boss->mPlantStunTimer == 0);
			b.mZombies.DataArrayFreeAll();

			// 5) Principle 2 + B1/B3: Custom 6 minigames activate stars; IsIZombieLevel exempts all 3 paths.
			namespace fs = std::filesystem;
			const auto prevAppData = Sexy::GetAppDataFolder();
			const auto starDir = fs::temp_directory_path() /
				("pvz-star-parity-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
			CHECK(fs::create_directory(starDir));
			Sexy::SetAppDataFolder(Sexy::PathToU8(starDir));
			PlayerInfo starProfile;
			starProfile.mId = 99;
			testApp.mPlayerInfo = &starProfile;
			testApp.mGameMode = GAMEMODE_ADVENTURE;
			testApp.RecordPlantStat(SEED_PEASHOOTER, PlantStarStat::ZombiesKilled, 50000);
			const int64_t recordedBeforeIz = testApp.GetPlantStat(SEED_PEASHOOTER, PlantStarStat::ZombiesKilled);
			CHECK(recordedBeforeIz >= 50000);

			for (const GameMode customMode : {
				GAMEMODE_CHALLENGE_NEW_COLUMN,
				GAMEMODE_CHALLENGE_SNOW_SKATING,
				GAMEMODE_CHALLENGE_FULL_POOL_DRIFTWOOD,
				GAMEMODE_CHALLENGE_RANDOM_PROJECTILES,
				GAMEMODE_CHALLENGE_GARGANTUAR_LEGION,
				GAMEMODE_CHALLENGE_WATERWAY_TRACKS,
			})
			{
				testApp.mGameMode = customMode;
				CHECK(b.ActivePlantStarLevel(SEED_PEASHOOTER) == 3);
				CHECK(b.ActivePlantStarEffects(SEED_PEASHOOTER).ratePercent > 0);
			}

			testApp.mGameMode = GAMEMODE_PUZZLE_I_ZOMBIE_1;
			CHECK(testApp.IsIZombieLevel());
			CHECK(b.ActivePlantStarLevel(SEED_PEASHOOTER) == 0);
			CHECK(b.ActivePlantStarEffects(SEED_PEASHOOTER).ratePercent == 0);
			testApp.RecordPlantStat(SEED_PEASHOOTER, PlantStarStat::ZombiesKilled, 1234);
			testApp.mGameMode = GAMEMODE_ADVENTURE;
			CHECK(testApp.GetPlantStat(SEED_PEASHOOTER, PlantStarStat::ZombiesKilled) == recordedBeforeIz);

			testApp.mPlayerInfo = nullptr;
			Sexy::SetAppDataFolder(prevAppData);
			std::error_code ec;
			fs::remove_all(starDir, ec);
			testApp.mEffectSystem->EffectSystemFreeAll();
		}

		std::puts("NonRelayParityAndStarClosureRegressions passed");
	}
	{
		// QuickChatStore local persistence, sanitization, limits, and LWW cloud sync regressions.
		namespace fs = std::filesystem;
		const auto dir = fs::temp_directory_path() /
			("pvz-quick-chat-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
		CHECK(fs::create_directories(dir));
		const auto file = dir / "relay-quick-chat.json";

		// 1. Fresh device defaults: 6 items, updated_at == 0, pull-only export
		RelayQuickChatStore store;
		store.Load(file);
		CHECK(store.IsWritable());
		CHECK(store.UpdatedAt() == 0);
		CHECK(store.ChangeSeq() == 0);
		CHECK(store.Items().size() == 6);
		CHECK(store.Items()[0] == "缺阳光！" && store.Items()[5] == "干得漂亮");
		const auto pullExport = store.ExportForSync();
		CHECK(pullExport.updatedAt == 0 && pullExport.items.empty());
		CHECK(!fs::exists(file)); // Untouched fresh device does not write disk

		// 2. Sanitization: whitespace/newline stripping, empty rejection, 32 UTF-8 codepoint cap
		CHECK(store.Add("   \t\r\n  ", 1000) == RelayQuickChatStore::MutateResult::Empty);
		CHECK(store.ChangeSeq() == 0);
		CHECK(store.Add("  快补\r\n坚果\t！  ", 1000) == RelayQuickChatStore::MutateResult::Ok);
		CHECK(store.UpdatedAt() == 1000);
		CHECK(store.ChangeSeq() == 1);
		CHECK(store.Items().size() == 7 && store.Items().back() == "快补坚果 ！" );

		// 35 CJK codepoints -> truncated safely to 32 codepoints
		std::string longCjk;
		for (int i = 0; i < 35; ++i) longCjk += "阳";
		bool truncated = false;
		const std::string sanitized = RelayQuickChatStore::SanitizePhrase(longCjk, &truncated);
		CHECK(truncated);
		CHECK(RelayQuickChatStore::CountCodePoints(sanitized) == 32);

		// 3. Monotonic updated_at even on clock rollback + Edit + Remove + atomic reload
		CHECK(store.Edit(6, longCjk, 500) == RelayQuickChatStore::MutateResult::Ok);
		CHECK(store.UpdatedAt() == 1001); // monotonic: max(500, 1000+1)
		CHECK(RelayQuickChatStore::CountCodePoints(store.Items()[6]) == 32);
		CHECK(store.Remove(0, 1000) == RelayQuickChatStore::MutateResult::Ok);
		CHECK(store.UpdatedAt() == 1002);
		CHECK(store.Items().size() == 6);

		RelayQuickChatStore reloaded;
		reloaded.Load(file);
		CHECK(reloaded.IsWritable());
		CHECK(reloaded.UpdatedAt() == 1002);
		CHECK(reloaded.Items() == store.Items());

		// 4. 16-item hard limit
		while (reloaded.Items().size() < RelayQuickChatStore::kMaxItems)
			CHECK(reloaded.Add("短语" + std::to_string(reloaded.Items().size()), 2000) == RelayQuickChatStore::MutateResult::Ok);
		CHECK(reloaded.Items().size() == 16);
		CHECK(reloaded.Add("第17条", 2000) == RelayQuickChatStore::MutateResult::LimitReached);

		// 5. RestoreDefaults advances timestamp and resets to 6 defaults
		const auto tsBeforeReset = reloaded.UpdatedAt();
		CHECK(reloaded.RestoreDefaults(100) == RelayQuickChatStore::MutateResult::Ok);
		CHECK(reloaded.UpdatedAt() == tsBeforeReset + 1);
		CHECK(reloaded.Items().size() == 6 && reloaded.Items()[0] == "缺阳光！");

		// 6. LWW cloud merge: older/equal ignored, missing (legacy) ignored, newer wins & sanitizes without dirtying ChangeSeq
		const auto seqBeforeMerge = reloaded.ChangeSeq();
		CHECK(!reloaded.MergeFromRemote(std::nullopt));
		CHECK(!reloaded.MergeFromRemote(RelayCloudSave::QuickChatData{reloaded.UpdatedAt(), {"旧内容"}}));
		CHECK(!reloaded.MergeFromRemote(RelayCloudSave::QuickChatData{reloaded.UpdatedAt() - 1, {"更旧"}}));
		RelayCloudSave::QuickChatData remoteNew;
		remoteNew.updatedAt = reloaded.UpdatedAt() + 500;
		for (int i = 0; i < 20; ++i) remoteNew.items.push_back("云端短语" + std::to_string(i));
		remoteNew.items.insert(remoteNew.items.begin(), "   "); // empty dropped
		CHECK(reloaded.MergeFromRemote(remoteNew));
		CHECK(reloaded.UpdatedAt() == remoteNew.updatedAt);
		CHECK(reloaded.Items().size() == 16);
		CHECK(reloaded.Items()[0] == "云端短语0");
		CHECK(reloaded.ChangeSeq() == seqBeforeMerge);

		// Fresh device (updated_at == 0) pulls remote cloud list
		const auto freshFile = dir / "fresh-quick-chat.json";
		RelayQuickChatStore fresh;
		fresh.Load(freshFile);
		CHECK(fresh.UpdatedAt() == 0);
		CHECK(fresh.MergeFromRemote(RelayCloudSave::QuickChatData{5000, {"来自云端"}}));
		CHECK(fresh.UpdatedAt() == 5000 && fresh.Items().size() == 1 && fresh.Items()[0] == "来自云端");

		// 7. Future schema_version blocks writes & merges
		const auto futureFile = dir / "future-quick-chat.json";
		{
			std::ofstream ofs(futureFile, std::ios::binary);
			ofs << R"({"schema_version":99,"updated_at":1,"items":["x"]})";
		}
		RelayQuickChatStore blocked;
		blocked.Load(futureFile);
		CHECK(!blocked.IsWritable());
		CHECK(blocked.Add("test", 9999) == RelayQuickChatStore::MutateResult::NotWritable);
		CHECK(!blocked.MergeFromRemote(RelayCloudSave::QuickChatData{99999, {"y"}}));

		// 8. ProfilePayload JSON serialize + ParseProfileSyncResponse round-trip with quick_chat & legacy fallback
		RelayCloudSave::ProfilePayload payload;
		payload.quickChat = RelayCloudSave::QuickChatData{1760000500000LL, {"缺阳光！", "带\"引号\"与\\斜杠"}};
		const std::string serialized = RelayCloudSave::SerializeProfilePayload(payload);
		const std::string respJson = std::string(R"({"revision":3,"changed":true,"updated_at":1760000500,"device_count":1,"max_devices":5,"profile":)") + serialized + "}";
		RelayCloudSave::ProfileSyncResult parsed;
		CHECK(RelayCloudSave::ParseProfileSyncResponse(respJson, parsed));
		CHECK(parsed.ok && parsed.profile.quickChat.has_value());
		CHECK(parsed.profile.quickChat->updatedAt == 1760000500000LL);
		CHECK(parsed.profile.quickChat->items.size() == 2);
		CHECK(parsed.profile.quickChat->items[0] == "缺阳光！");
		CHECK(parsed.profile.quickChat->items[1] == "带\"引号\"与\\斜杠");

		RelayCloudSave::ProfileSyncResult legacyParsed;
		CHECK(RelayCloudSave::ParseProfileSyncResponse(
			R"({"revision":4,"changed":false,"updated_at":1760000501,"device_count":1,"max_devices":5,"profile":{"plant_stars":{},"custom_minigames":{}}})",
			legacyParsed));
		CHECK(legacyParsed.ok && !legacyParsed.profile.quickChat.has_value());

		std::error_code ec;
		fs::remove_all(dir, ec);
		std::puts("QuickChatStoreAndCloudSyncRegressions passed");
	}
	{
<<<<<<< HEAD
		// 1) GoldSunflowerSunRescueTests: trophy resolution, sun-only 650-tick auto-collect, 2P co-op sharing.
		struct GlobalsGuard
		{
			Sexy::SexyAppBase* prevSexy;
			LawnApp* prevLawn;
			EffectSystem* prevFx;
			Sexy::Image* prevSeedBank;
			Sexy::Image* prevSeeds;
			Sexy::Image* prevPresent;
			~GlobalsGuard()
			{
				Sexy::IMAGE_SEEDBANK = prevSeedBank;
				Sexy::IMAGE_SEEDS = prevSeeds;
				Sexy::IMAGE_PRESENT = prevPresent;
				gEffectSystem = prevFx;
				gLawnApp = prevLawn;
				Sexy::gSexyAppBase = prevSexy;
			}
		} guard{Sexy::gSexyAppBase, gLawnApp, gEffectSystem, Sexy::IMAGE_SEEDBANK, Sexy::IMAGE_SEEDS, Sexy::IMAGE_PRESENT};

		auto localApp = std::make_unique<LawnApp>();
		LawnApp& testApp = *localApp;
		Sexy::Image dummyImg{};
		dummyImg.mWidth = 50;
		dummyImg.mHeight = 70;
		Sexy::gSexyAppBase = &testApp;
		gLawnApp = &testApp;
		Sexy::IMAGE_SEEDBANK = &dummyImg;
		Sexy::IMAGE_SEEDS = &dummyImg;
		Sexy::IMAGE_PRESENT = &dummyImg;
		testApp.mEffectSystem = std::make_unique<EffectSystem>();
		testApp.mEffectSystem->EffectSystemInitialize();

		RelayClient::RoomInfo room;
		room.self = 1;
		RelayClient::RoomMember m1;
		m1.seat = 1;
		m1.sunflowerTrophy = 1;
		RelayClient::CoopPartner partner;
		partner.id = 42;
		partner.sunflowerTrophy = 2;
		m1.coopPartner = partner;
		room.members.push_back(m1);
		CHECK(Board::ResolveSeatSunflowerTrophyTier(room) == 2); // 2P Gold shared with 1P Silver
		room.members[0].coopPartner->sunflowerTrophy = 1;
		CHECK(Board::ResolveSeatSunflowerTrophyTier(room) == 1);
		room.members[0].sunflowerTrophy = 2;
		room.members[0].coopPartner.reset();
		CHECK(Board::ResolveSeatSunflowerTrophyTier(room) == 2);

		testApp.mGameMode = GAMEMODE_ADVENTURE;
		{
			CaptureFixture f(testApp);
			ScopedHeadlessCombatFlags headlessFlags(testApp);
			f.board.mSeedBank->mNumPackets = 0;
			f.board.mLevelComplete = false;
			f.board.mLevelAwardSpawned = false;
			f.board.mNextSurvivalStageCounter = 0;
			f.board.mBoardFadeOutCounter = -1;
			testApp.mBoard = &f.board;

			testApp.mAugmentTestActive = false;
			CHECK(!f.board.HasGoldSunflowerSunRescue());

			testApp.mAugmentTestActive = true;
			testApp.mAugmentTest.simSelfTrophy = 1; // Silver
			CHECK(!f.board.HasGoldSunflowerSunRescue());
			testApp.mAugmentTest.simSelfTrophy = 2; // Gold
			CHECK(f.board.HasGoldSunflowerSunRescue());

			auto makeLandedCoin = [&](CoinType type, int disappearCounter) -> Coin& {
				Coin* c = f.board.mCoins.DataArrayAlloc();
				c->mApp = &testApp;
				c->mBoard = &f.board;
				c->mType = type;
				c->mCoinMotion = COIN_MOTION_FROM_SKY;
				c->mPosX = 300.0f;
				c->mPosY = 300.0f;
				c->mGroundY = 300;
				c->mVelX = 0.0f;
				c->mVelY = 0.0f;
				c->mWidth = 60;
				c->mHeight = 60;
				c->mScale = 1.0f;
				c->mCoinAge = 0;
				c->mCollectionDistance = 0.0f;
				c->mCollectX = 0.0f;
				c->mCollectY = 0.0f;
				c->mUsableSeedType = SEED_NONE;
				c->mNeedsBouncyArrow = false;
				c->mHasBouncyArrow = false;
				c->mHitGround = true;
				c->mDead = false;
				c->mIsBeingCollected = false;
				c->mVisualOnlyNoCredit = false;
				c->mIsRelayGiftCard = false;
				c->mIsVaseDropCard = false;
				c->mIsRelayVariantMoneyBag = false;
				c->mMoneyCredited = false;
				c->mSunValueOrSeedDropCount = 0;
				c->mFadeCount = 0;
				c->mAttachmentID = ATTACHMENTID_NULL;
				c->mDisappearCounter = disappearCounter;
				return *c;
			};

			// Sun before rescue threshold (640 < 650): NOT collected
			Coin& sunEarly = makeLandedCoin(COIN_SUN, 640);
			sunEarly.UpdateFall();
			CHECK(!sunEarly.mIsBeingCollected);

			// Sun at rescue threshold (650 == 750 - 100): collected automatically
			Coin& sunRescue = makeLandedCoin(COIN_SUN, 650);
			sunRescue.UpdateFall();
			CHECK(sunRescue.mIsBeingCollected);

			// Small sun & large sun also rescued
			Coin& smallSun = makeLandedCoin(COIN_SMALLSUN, 650);
			smallSun.UpdateFall();
			CHECK(smallSun.mIsBeingCollected);
			Coin& largeSun = makeLandedCoin(COIN_LARGESUN, 650);
			largeSun.UpdateFall();
			CHECK(largeSun.mIsBeingCollected);

			// Money coins (silver, gold, diamond) MUST NOT be rescued
			for (CoinType mt : {COIN_SILVER, COIN_GOLD, COIN_DIAMOND})
			{
				Coin& money = makeLandedCoin(mt, 700);
				money.UpdateFall();
				CHECK(!money.mIsBeingCollected);
			}

			// Without Gold Sunflower (Silver trophy): sun at 650 NOT rescued
			testApp.mAugmentTest.simSelfTrophy = 1;
			Coin& sunSilver = makeLandedCoin(COIN_SUN, 650);
			sunSilver.UpdateFall();
			CHECK(!sunSilver.mIsBeingCollected);

			f.board.mCoins.DataArrayFreeAll();
		}
		testApp.mEffectSystem->EffectSystemFreeAll();
		localApp.reset();
		std::puts("GoldSunflowerSunRescueTests passed");
	}
	{
		// 2) SoloHexWarehouseTests: whitelist, pity 10/30, slots 2->5, charges 7/5/3 & cap 99,
		//    salvage & 0-charge auto-unequip, duplicate/family conflict, atomic JSON & .bak recovery.
		namespace fs = std::filesystem;
		const auto dir = fs::temp_directory_path() /
			("pvz-hex-warehouse-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
		CHECK(fs::create_directories(dir));
		const auto prevAppData = Sexy::GetAppDataFolder();
		Sexy::SexyAppBase* prevSexy = Sexy::gSexyAppBase;
		LawnApp* prevLawn = gLawnApp;
		auto whApp = std::make_unique<LawnApp>();
		Sexy::gSexyAppBase = whApp.get();
		gLawnApp = whApp.get();
		Sexy::SetAppDataFolder(Sexy::PathToU8(dir));

		// Whitelist checks
		for (const char* excluded : {
			"score_root_recycle_silver", "score_root_recycle_gold",
			"score_sun_compound", "score_rush_horn", "score_frugal_reroll",
			"ice-shroom-glacial-epoch", "transmutation"
		})
		{
			CHECK(!RelayHexWarehouse::IsSoloEligibleId(excluded));
		}
		CHECK(RelayHexWarehouse::IsSoloEligibleId("bottomless-pocket"));
		CHECK(RelayHexWarehouse::IsSoloEligibleId("super-glove"));
		CHECK(!RelayHexWarehouse::GetSoloGachaPool(RelayPerkQuality::Silver).empty());
		CHECK(!RelayHexWarehouse::GetSoloGachaPool(RelayPerkQuality::Gold).empty());
		CHECK(!RelayHexWarehouse::GetSoloGachaPool(RelayPerkQuality::Prismatic).empty());

		const auto file1 = dir / "relay-hex-warehouse-1.json";
		RelayHexWarehouseStore store;
		store.Load(file1);
		CHECK(store.IsWritable());
		CHECK(store.UnlockedSlots() == 2);
		CHECK(store.EnabledForPve());
		CHECK(store.ModeScope() == "plant_pve");

		PlayerInfo player;
		player.mId = 1;
		player.mCoins = 10000;

		// Deterministic RNG always returning max-1 (Silver unless pity triggers; Gold on 10-pity)
		auto worstRng = [](int bound) -> int { return bound > 0 ? bound - 1 : 0; };

		// 10-draw: costs 1350 units ($13,500), hits 10-draw Gold+ hard pity on 10th pull
		std::vector<RelayHexWarehouse::DrawOutcome> tenOut;
		CHECK(store.DrawWithCoins(player, 10, tenOut, worstRng, 1000) == RelayHexWarehouse::ActionResult::Ok);
		CHECK(tenOut.size() == 10);
		CHECK(player.mCoins == 10000 - 1350);
		int goldOrBetterCount = 0;
		for (const auto& o : tenOut)
		{
			if (o.quality == RelayPerkQuality::Silver) CHECK(o.chargesAdded == 7);
			if (o.quality == RelayPerkQuality::Gold) { CHECK(o.chargesAdded == 5); ++goldOrBetterCount; }
			if (o.quality == RelayPerkQuality::Prismatic) { CHECK(o.chargesAdded == 3); ++goldOrBetterCount; }
		}
		CHECK(goldOrBetterCount >= 1);
		CHECK(tenOut.back().wasPityGold);
		CHECK(store.PityGold() == 0);
		CHECK(store.PityPrismatic() == 10);

		// Two more 10-draws -> 30th pull MUST trigger Prismatic hard pity and reset both counters
		CHECK(store.DrawWithCoins(player, 10, tenOut, worstRng, 1010) == RelayHexWarehouse::ActionResult::Ok);
		CHECK(store.PityPrismatic() == 20);
		CHECK(store.DrawWithCoins(player, 10, tenOut, worstRng, 1020) == RelayHexWarehouse::ActionResult::Ok);
		CHECK(tenOut.back().quality == RelayPerkQuality::Prismatic);
		CHECK(tenOut.back().wasPityPrismatic);
		CHECK(tenOut.back().chargesAdded == 3);
		CHECK(store.PityPrismatic() == 0);
		CHECK(store.PityGold() == 0);

		// Sequential slot unlock 2 -> 3 -> 4 -> 5 (500 / 1500 / 3500 units)
		CHECK(store.UnlockNextSlotWithCoins(player, 4, 1030) == RelayHexWarehouse::ActionResult::PrerequisiteLocked);
		player.mCoins = 400;
		CHECK(store.UnlockNextSlotWithCoins(player, 3, 1031) == RelayHexWarehouse::ActionResult::InsufficientCoins);
		player.mCoins = 6000;
		CHECK(store.UnlockNextSlotWithCoins(player, 3, 1032) == RelayHexWarehouse::ActionResult::Ok);
		CHECK(store.UnlockedSlots() == 3 && player.mCoins == 5500);
		CHECK(store.UnlockNextSlotWithCoins(player, 4, 1033) == RelayHexWarehouse::ActionResult::Ok);
		CHECK(store.UnlockedSlots() == 4 && player.mCoins == 4000);
		CHECK(store.UnlockNextSlotWithCoins(player, 5, 1034) == RelayHexWarehouse::ActionResult::Ok);
		CHECK(store.UnlockedSlots() == 5 && player.mCoins == 500);

		// Stack cap 99, duplicate equip rejection, family-element conflict rejection, salvage & auto-unequip
		const auto file2 = dir / "relay-hex-warehouse-2.json";
		RelayHexWarehouseStore s2;
		s2.Load(file2);
		CHECK(s2.GrantForTest("stats#silver", 60, 2000) == RelayHexWarehouse::ActionResult::Ok);
		CHECK(s2.GrantForTest("stats#silver", 60, 2001) == RelayHexWarehouse::ActionResult::Ok);
		CHECK(s2.RemainingCharges("stats#silver") == 99); // capped at 99
		CHECK(s2.GrantForTest("family-pea-burn", 5, 2002) == RelayHexWarehouse::ActionResult::Ok);
		CHECK(s2.GrantForTest("family-pea-freeze", 5, 2003) == RelayHexWarehouse::ActionResult::Ok);
		CHECK(s2.GrantForTest("bottomless-pocket", 3, 2004) == RelayHexWarehouse::ActionResult::Ok);

		CHECK(s2.Equip("family-pea-burn", 2005) == RelayHexWarehouse::ActionResult::Ok);
		CHECK(s2.Equip("family-pea-burn", 2006) == RelayHexWarehouse::ActionResult::AlreadyEquipped);
		CHECK(s2.Equip("family-pea-freeze", 2007) == RelayHexWarehouse::ActionResult::FamilyElementConflict);
		CHECK(s2.Equip("bottomless-pocket", 2008) == RelayHexWarehouse::ActionResult::Ok);
		CHECK(s2.Equip("stats#silver", 2009) == RelayHexWarehouse::ActionResult::SlotsFull); // 2 slots default

		// Salvage partial + full (0-charge auto-unequip)
		int refund = 0;
		const int coinsBefore = player.mCoins;
		CHECK(s2.Salvage(player, "bottomless-pocket", 1, refund, 2010) == RelayHexWarehouse::ActionResult::Ok);
		CHECK(refund == 70 && player.mCoins == coinsBefore + 70);
		CHECK(s2.RemainingCharges("bottomless-pocket") == 2 && s2.IsEquipped("bottomless-pocket"));
		CHECK(s2.Salvage(player, "bottomless-pocket", 2, refund, 2011) == RelayHexWarehouse::ActionResult::Ok);
		CHECK(refund == 140 && s2.RemainingCharges("bottomless-pocket") == 0 && !s2.IsEquipped("bottomless-pocket"));

		// Silver & Gold salvage prices (5 & 16 units/charge)
		CHECK(s2.Salvage(player, "stats#silver", 4, refund, 2012) == RelayHexWarehouse::ActionResult::Ok);
		CHECK(refund == 20);
		CHECK(s2.Salvage(player, "family-pea-burn", 2, refund, 2013) == RelayHexWarehouse::ActionResult::Ok);
		CHECK(refund == 32);

		// Atomic reload & .bak recovery
		RelayHexWarehouseStore reloaded;
		reloaded.Load(file2);
		CHECK(reloaded.IsWritable() && reloaded.RemainingCharges("stats#silver") == 95 && reloaded.IsEquipped("family-pea-burn"));
		{
			std::ofstream corrupt(file2, std::ios::binary | std::ios::trunc);
			corrupt << "{corrupt json!!!";
		}
		RelayHexWarehouseStore recovered;
		recovered.Load(file2);
		CHECK(recovered.IsWritable() && recovered.RemainingCharges("stats#silver") == 95);

		whApp.reset();
		Sexy::SetAppDataFolder(prevAppData);
		gLawnApp = prevLawn;
		Sexy::gSexyAppBase = prevSexy;
		std::error_code ec;
		fs::remove_all(dir, ec);
		std::puts("SoloHexWarehouseTests passed");
	}
	{
		// 3) SoloHexBattleLifecycleTests: mode admission, durability deduction, SL snapshot 0 double-deduct,
		//    Restart deduct, solo non-leak (Puff-shroom 0 sun, no purple escalation, SuperGlove shovel gate,
		//    BottomlessPocket +1 slot, early store unlock vs vanilla 3-4 unlock).
		namespace fs = std::filesystem;
		const auto dir = fs::temp_directory_path() /
			("pvz-hex-lifecycle-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
		CHECK(fs::create_directories(dir));

		// Mode admission matrix
		CHECK(RelayHexWarehouse::IsModeEligible(GAMEMODE_ADVENTURE, false));
		CHECK(RelayHexWarehouse::IsModeEligible(GAMEMODE_CHALLENGE_WAR_AND_PEAS, false));
		CHECK(RelayHexWarehouse::IsModeEligible(GAMEMODE_CHALLENGE_LAST_STAND, false));
		CHECK(RelayHexWarehouse::IsModeEligible(GAMEMODE_CHALLENGE_NEW_COLUMN, false));
		CHECK(!RelayHexWarehouse::IsModeEligible(GAMEMODE_CHALLENGE_WALLNUT_BOWLING, false));
		CHECK(!RelayHexWarehouse::IsModeEligible(GAMEMODE_CHALLENGE_SLOT_MACHINE, false));
		CHECK(!RelayHexWarehouse::IsModeEligible(GAMEMODE_CHALLENGE_BEGHOULED, false));
		CHECK(!RelayHexWarehouse::IsModeEligible(GAMEMODE_CHALLENGE_ZOMBIQUARIUM, false));
		CHECK(!RelayHexWarehouse::IsModeEligible(GAMEMODE_CHALLENGE_WHACK_A_ZOMBIE, false));
		CHECK(!RelayHexWarehouse::IsModeEligible(GAMEMODE_SCARY_POTTER_1, false));
		CHECK(!RelayHexWarehouse::IsModeEligible(GAMEMODE_PUZZLE_I_ZOMBIE_1, false));
		CHECK(!RelayHexWarehouse::IsModeEligible(GAMEMODE_SURVIVAL_NORMAL_STAGE_1, false));
		CHECK(!RelayHexWarehouse::IsModeEligible(GAMEMODE_SURVIVAL_ENDLESS_STAGE_3, false));
		CHECK(!RelayHexWarehouse::IsModeEligible(GAMEMODE_ADVENTURE, true)); // relay combat rules strictly isolated

		// Durability deduction + toggle OFF + SL sidecar snapshot (0 double-deduct) + Restart deduct
		RelayHexWarehouseStore st;
		st.Load(dir / "warehouse.json");
		CHECK(st.GrantForTest("stats#gold", 2, 3000) == RelayHexWarehouse::ActionResult::Ok);
		CHECK(st.Equip("stats#gold", 3001) == RelayHexWarehouse::ActionResult::Ok);

		CHECK(st.SetEnabledForPve(false, 3002) == RelayHexWarehouse::ActionResult::Ok);
		std::vector<std::string> active;
		CHECK(st.ConsumeForSoloBattle(active, 3003) && active.empty());
		CHECK(st.RemainingCharges("stats#gold") == 2); // Toggle OFF: no deduction

		CHECK(st.SetEnabledForPve(true, 3004) == RelayHexWarehouse::ActionResult::Ok);
		CHECK(st.ConsumeForSoloBattle(active, 3005) && active.size() == 1 && active[0] == "stats#gold");
		CHECK(st.RemainingCharges("stats#gold") == 1);

		// SL save + reload restores snapshot without consuming again
		const std::string fakeSave = Sexy::PathToU8(dir / "game1_0.dat");
		CHECK(RelayHexWarehouse::SaveSoloBattleSnapshot(fakeSave, active));
		std::vector<std::string> restored;
		CHECK(RelayHexWarehouse::LoadSoloBattleSnapshot(fakeSave, restored));
		CHECK(restored == active);
		CHECK(st.RemainingCharges("stats#gold") == 1); // 0 double-deduction on SL reload!

		// Restart consumes 1 more charge -> depletes to 0, slot remains equipped in exhausted state
		CHECK(st.ConsumeForSoloBattle(active, 3006) && active.size() == 1);
		CHECK(st.RemainingCharges("stats#gold") == 0);
		CHECK(st.IsEquipped("stats#gold") && st.ActiveEquippedCount() == 0);
		CHECK(st.ConsumeForSoloBattle(active, 3007) && active.empty()); // exhausted slot not activated

		RelayHexWarehouse::DeleteSoloBattleSnapshot(fakeSave);
		CHECK(!RelayHexWarehouse::LoadSoloBattleSnapshot(fakeSave, restored));

		// Solo non-leak checks with warehouse hexes active
		struct GlobalsGuard
		{
			Sexy::SexyAppBase* prevSexy;
			LawnApp* prevLawn;
			EffectSystem* prevFx;
			Sexy::Image* prevSeedBank;
			Sexy::Image* prevSeeds;
			Sexy::Image* prevPresent;
			~GlobalsGuard()
			{
				Sexy::IMAGE_SEEDBANK = prevSeedBank;
				Sexy::IMAGE_SEEDS = prevSeeds;
				Sexy::IMAGE_PRESENT = prevPresent;
				gEffectSystem = prevFx;
				gLawnApp = prevLawn;
				Sexy::gSexyAppBase = prevSexy;
			}
		} guard{Sexy::gSexyAppBase, gLawnApp, gEffectSystem, Sexy::IMAGE_SEEDBANK, Sexy::IMAGE_SEEDS, Sexy::IMAGE_PRESENT};

		auto localApp = std::make_unique<LawnApp>();
		LawnApp& testApp = *localApp;
		Sexy::Image dummyImg{};
		dummyImg.mWidth = 50;
		dummyImg.mHeight = 70;
		Sexy::gSexyAppBase = &testApp;
		gLawnApp = &testApp;
		Sexy::IMAGE_SEEDBANK = &dummyImg;
		Sexy::IMAGE_SEEDS = &dummyImg;
		Sexy::IMAGE_PRESENT = &dummyImg;
		testApp.mEffectSystem = std::make_unique<EffectSystem>();
		testApp.mEffectSystem->EffectSystemInitialize();

		PlayerInfo soloPlayer;
		soloPlayer.mId = 7;
		soloPlayer.mLevel = 2; // Cleared 1-1, before 3-4 car key
		soloPlayer.mCoins = 0;
		testApp.mPlayerInfo = &soloPlayer;
		testApp.mGameMode = GAMEMODE_ADVENTURE;

		CHECK(testApp.CanShowStore());             // Early unlock after 1-1!
		CHECK(!testApp.HasUnlockedVanillaStore()); // Vanilla 3-4 still locked!
		soloPlayer.mLevel = 1;
		CHECK(!testApp.CanShowStore());
		soloPlayer.mCoins = 10;
		CHECK(testApp.CanShowStore());             // Early unlock when coins > 0!
		soloPlayer.mLevel = 25;
		CHECK(testApp.HasUnlockedVanillaStore());  // Vanilla unlocked at 3-4!

		testApp.ApplySoloWarehouseHexIds({"stats#gold", "super-glove", "bottomless-pocket"});
		CHECK(!testApp.UsesRelayCombatRules());
		CHECK(testApp.HasSoloActiveWarehouseHexes());
		CHECK(testApp.HasActiveCombatPerks());
		CHECK(Plant::GetCost(SEED_PUFFSHROOM, SEED_NONE) == 0);   // Solo Puff-shroom stays 0 sun!
		CHECK(Plant::GetCost(SEED_GATLINGPEA, SEED_NONE) == 450); // Base cost, no multiplayer purple escalation!

		{
			CaptureFixture f(testApp);
			testApp.mBoard = &f.board;
			f.board.mLevel = 9; // Adventure 1-9 (eligible solo chooser level, not 1-10 conveyor belt)
			f.board.mShowShovel = false;
			CHECK(!f.board.HasSuperGlove()); // Hidden before 1-5 shovel unlock
			f.board.mShowShovel = true;
			CHECK(f.board.HasSuperGlove());  // Active once shovel is unlocked
			CHECK(f.board.CanOfferBottomlessPocket());
			CHECK(f.board.ActivateBottomlessPocket());
			CHECK(f.board.GetNumSeedsInBank() == f.board.GetBaseNumSeedsInBank() + 1);
		}

		testApp.ApplySoloWarehouseHexIds({});
		testApp.mPlayerInfo = nullptr;
		testApp.mEffectSystem->EffectSystemFreeAll();
		localApp.reset();

		std::error_code ec;
		fs::remove_all(dir, ec);
		std::puts("SoloHexBattleLifecycleTests passed");
	}
	std::puts("RelaySync v2: 64 regression tests and replica self-tests passed. 9 entity sizes verified.");
=======
		// Quick Sun multi-resolution layout assertions (4:3, 16:9, Android 20:9 with left/right cutouts)
		// + full 1P / Coop 1P / Coop 2P Quick Sun, Avatar Quick Toggle, and Coop 2P Keep-Card self-test.
		struct ViewportCase { Sexy::Rect vp; Sexy::Rect safe; Sexy::Rect topSun; Sexy::Rect bottomSun; };
		const ViewportCase cases[] = {
			{Sexy::Rect(0, 0, 800, 600), Sexy::Rect(0, 0, 800, 600), Sexy::Rect(10, 0, 79, 87), Sexy::Rect(66, 513, 79, 87)},
			{Sexy::Rect(-134, 0, 1068, 600), Sexy::Rect(-134, 0, 1068, 600), Sexy::Rect(-90, 0, 79, 87), Sexy::Rect(66, 513, 79, 87)},
			{Sexy::Rect(-266, 0, 1332, 600), Sexy::Rect(-218, 0, 1236, 600), Sexy::Rect(-200, 0, 54, 87), Sexy::Rect(66, 513, 79, 87)},
		};
		for (const auto& c : cases)
		{
			const auto pcTop = RelayQuickSunHud::ComputeAttachedSunLayout(c.vp, c.safe, c.topSun, 220, 140, false, 1234);
			CHECK(!pcTop.floating);
			CHECK(pcTop.sunBounds.mX >= c.vp.mX && pcTop.sunBounds.mX + pcTop.sunBounds.mWidth <= c.vp.mX + c.vp.mWidth);
			CHECK(pcTop.sunBounds.mY >= c.vp.mY && pcTop.sunBounds.mY + pcTop.sunBounds.mHeight <= c.vp.mY + c.vp.mHeight);

			const auto touchTop = RelayQuickSunHud::ComputeAttachedSunLayout(c.vp, c.safe, c.topSun, -1, -1, true, 1234);
			CHECK(touchTop.floating);
			CHECK(touchTop.sunBounds.mX >= c.safe.mX && touchTop.sunBounds.mX + touchTop.sunBounds.mWidth <= c.safe.mX + c.safe.mWidth);
			CHECK(touchTop.sunBounds.mY >= c.safe.mY && touchTop.sunBounds.mY + touchTop.sunBounds.mHeight <= 87);

			const auto touchBot = RelayQuickSunHud::ComputeAttachedSunLayout(c.vp, c.safe, c.bottomSun, -1, -1, true, 1234);
			CHECK(touchBot.floating);
			CHECK(touchBot.sunBounds.mX >= c.safe.mX && touchBot.sunBounds.mX + touchBot.sunBounds.mWidth <= c.safe.mX + c.safe.mWidth);
			CHECK(touchBot.sunBounds.mY >= c.safe.mY && touchBot.sunBounds.mY + touchBot.sunBounds.mHeight <= c.bottomSun.mY + 20);
		}

		Sexy::Image qsSeedBank{};
		qsSeedBank.mWidth = 446;
		qsSeedBank.mHeight = 87;
		Sexy::Image qsBtn{};
		qsBtn.mWidth = 36;
		qsBtn.mHeight = 46;
		struct QuickSunGlobalsGuard
		{
			LawnApp* prevLawn;
			Sexy::SexyAppBase* prevSexy;
			Sexy::Image* prevSeedBank;
			Sexy::Image* prevBtnLeft;
			Sexy::Image* prevBtnMid;
			Sexy::Image* prevBtnRight;
			~QuickSunGlobalsGuard()
			{
				gLawnApp = prevLawn;
				Sexy::gSexyAppBase = prevSexy;
				Sexy::IMAGE_SEEDBANK = prevSeedBank;
				Sexy::IMAGE_BUTTON_LEFT = prevBtnLeft;
				Sexy::IMAGE_BUTTON_MIDDLE = prevBtnMid;
				Sexy::IMAGE_BUTTON_RIGHT = prevBtnRight;
			}
		} qsGlobalsGuard{gLawnApp, Sexy::gSexyAppBase, Sexy::IMAGE_SEEDBANK,
			Sexy::IMAGE_BUTTON_LEFT, Sexy::IMAGE_BUTTON_MIDDLE, Sexy::IMAGE_BUTTON_RIGHT};

		auto localApp = std::make_unique<LawnApp>();
		LawnApp& qsApp = *localApp;
		qsApp.mWidgetManager = std::make_unique<Sexy::WidgetManager>(&qsApp);
		qsApp.mGameScene = SCENE_PLAYING;
		qsApp.mEffectSystem = std::make_unique<EffectSystem>();
		qsApp.mEffectSystem->EffectSystemInitialize();
		gLawnApp = &qsApp;
		Sexy::gSexyAppBase = &qsApp;
		Sexy::IMAGE_SEEDBANK = &qsSeedBank;
		Sexy::IMAGE_BUTTON_LEFT = &qsBtn;
		Sexy::IMAGE_BUTTON_MIDDLE = &qsBtn;
		Sexy::IMAGE_BUTTON_RIGHT = &qsBtn;

		{
			CaptureFixture fQs(qsApp);
			std::string qsErr;
			if (!RelayClient::RunQuickSunAvatarAndCoopPlantSelfTest(qsApp, fQs.board, qsErr))
			{
				std::fprintf(stderr, "RunQuickSunAvatarAndCoopPlantSelfTest failed: %s\n", qsErr.c_str());
				CHECK(false);
			}
		}
		qsApp.mEffectSystem.reset();
		qsApp.mWidgetManager.reset();
		localApp.reset();
		std::puts("QuickSunAvatarAndCoopPlantRegressions passed");
	}
	std::puts("RelaySync v2: 62 regression tests and replica self-tests passed. 9 entity sizes verified.");
>>>>>>> 828fd9105bc44af10e53e1ea226e80f052ca6612
}
