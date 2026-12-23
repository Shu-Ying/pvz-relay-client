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

int main()
{
	AtomicPlantDecode();
	IntroToBattleAndHotspots();
	ExplicitPickupNeverRetargets();
	PipelineRegression::ResetDuringCompression();
	CursorTargetDomain();
	const auto report = RunReplicaSelfTests();
	std::puts(report.summary.c_str());
	CHECK(report.allPassed);
	std::puts("RelaySync v2: 5 regression tests and replica self-tests passed. 9 entity sizes verified.");
}
