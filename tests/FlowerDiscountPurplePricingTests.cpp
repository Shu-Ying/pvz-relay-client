// Standalone Windows Release regression tests for Module A (flower-discount rework)
// and Module B (8 shop purple cards +50*N escalating pricing).
#include "Lawn/Board.h"
#include "Lawn/Plant.h"
#include "Lawn/SeedPacket.h"
#include "Lawn/Zombie.h"
#include "Lawn/Projectile.h"
#include "Lawn/Coin.h"
#include "Lawn/GridItem.h"
#include "Lawn/LawnMower.h"
#include "PvzpLib/Reanimator.h"
#include "Lawn/System/ActiveGameConfig.h"
#include "Lawn/System/RelaySyncEncoderV2.h"
#include "Lawn/System/RelaySyncReplicaV2.h"
#include "Lawn/System/ScoreModeRules.h"
#include "Lawn/Widget/AugmentTestDialog.h"
#include "LawnApp.h"
#include "Resources.h"
#include "graphics/Image.h"
#include "PvzpLib/Attachment.h"
#include "PvzpLib/Trail.h"
#include "PvzpLib/PvzpParticle.h"
#include "PvzpLib/EffectSystem.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <utility>
#include <vector>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "failed at line %d: %s\n", __LINE__, #x); std::abort(); } } while (false)

using namespace RelaySyncV2;

// All 8 entity sizes unaffected by upstream PR #7 Zombie fields remain exact.
// (sizeof(Zombie) == 1224 is pre-existing on HEAD 4b4f7a0 from PR #7 / e9d3944.)
static_assert(sizeof(Board) == 93952 && sizeof(Plant) == 832);
static_assert(sizeof(Projectile) == 616 && sizeof(Coin) == 248 && sizeof(GridItem) == 256);
static_assert(sizeof(LawnMower) == 80 && sizeof(Reanimation) == 176 && sizeof(ReanimatorTrackInstance) == 112);

struct TestBoardFixture
{
	Board board;
	RelaySyncEncoderV2 encoder;
	ReplicaWorld world;
	RelaySyncHeaderV2 header{};
	SyncFramePayloadV2 decoded{};

	explicit TestBoardFixture(LawnApp& app) : board(&app)
	{
		board.mLevel = 1;
		board.mCurrentWave = board.mNumWaves = board.mSunMoney = 0;
		std::fill_n(board.mIceTimer, MAX_GRID_SIZE_Y, 0);
		encoder.Configure(0, false, 1, 64);
		world.Reset(0, true);
	}
	~TestBoardFixture() { board.mApp->mBoard = nullptr; }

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

	void Sample(uint32_t tick)
	{
		board.mMainCounter = tick;
		SyncFramePayloadV2 payload;
		uint64_t captureUs = 0;
		CHECK(encoder.CaptureSample(board, tick, true, header, payload, captureUs));
		std::vector<uint8_t> raw, wire;
		CHECK(EncodePayload(payload, raw) == DecodeError::Ok);
		CHECK(DecodePayload(header.section_mask, raw, decoded) == DecodeError::Ok);
		CHECK(EncodeSingleFrame(header.IsIFrame(), true, header.FxTier(), header.SeatIndex(), header.epoch_id,
			header.frame_seq, header.base_seq, tick, payload, wire) == DecodeError::Ok);
		CHECK(world.IngestWirePacket(wire, tick * 10));
	}
};

static const RelayPerkDefinition& FindPerkById(std::string_view id)
{
	for (const auto& perk : GetRelayPerkDefinitions())
		if (perk.id == id)
			return perk;
	CHECK(false);
	return GetRelayPerkDefinitions().front();
}

static void ClearAppPerks(LawnApp& app)
{
	app.mAugmentTest.perks.clear();
	app.ApplyAugmentTestPerks();
}

static void FlowerDiscountReworkAndSymmetry(LawnApp& app)
{
	const auto& flower = FindPerkById("flower-discount");
	CHECK(flower.IsCommon() && flower.MaxLevel() == 1);
	CHECK(flower.Percent(RelayPerkQuality::Silver) == 0);
	CHECK(flower.Percent(RelayPerkQuality::Gold) == 15);
	CHECK(flower.Percent(RelayPerkQuality::Prismatic) == 25);
	CHECK(!flower.SupportsQuality(RelayPerkQuality::Silver));
	CHECK(flower.SupportsQuality(RelayPerkQuality::Gold));
	CHECK(flower.SupportsQuality(RelayPerkQuality::Prismatic));

	const std::array<SeedType, 2> owned{SEED_PEASHOOTER, SEED_SUNFLOWER};
	{
		RelayPerkState state;
		CHECK(!state.CanOffer(flower, RelayPerkQuality::Silver, owned, &app));
		CHECK(state.CanOffer(flower, RelayPerkQuality::Gold, owned, &app));
		CHECK(state.CanOffer(flower, RelayPerkQuality::Prismatic, owned, &app));

		// Legacy/invalid Silver add must be safely ignored with 0 discount.
		state.AddLevel(flower, RelayPerkQuality::Silver);
		CHECK(state.HeldPerks().empty() && state.FlowerDiscountSun() == 0);

		// Gold grants -15 and enforces maxLevel=1 against Prismatic.
		state.AddLevel(flower, RelayPerkQuality::Gold);
		CHECK(state.HeldPerks().size() == 1 && state.FlowerDiscountSun() == 15);
		CHECK(!state.CanOffer(flower, RelayPerkQuality::Prismatic, owned, &app));
		state.AddLevel(flower, RelayPerkQuality::Prismatic);
		CHECK(state.HeldPerks().size() == 1 && state.FlowerDiscountSun() == 15);
	}
	{
		RelayPerkState state;
		state.AddLevel(flower, RelayPerkQuality::Prismatic);
		CHECK(state.HeldPerks().size() == 1 && state.FlowerDiscountSun() == 25);
	}
	{
		const auto& transmute = FindPerkById("transmutation");
		CHECK(transmute.SupportsQuality(RelayPerkQuality::Silver));
		CHECK(transmute.SupportsQuality(RelayPerkQuality::Gold));
		CHECK(transmute.SupportsQuality(RelayPerkQuality::Prismatic));
		for (int trial = 0; trial < 200; ++trial)
		{
			RelayPerkState state;
			const auto rewards = state.ResolveTransmutation(transmute, RelayPerkQuality::Prismatic, owned, &app);
			for (const auto& r : rewards)
				CHECK(!(r.definition->id == "flower-discount" && r.quality == RelayPerkQuality::Silver));
		}
	}

	// AugmentTestDialog: Silver tab hides flower-discount; Gold and Prismatic tabs show it.
	const auto hasFlower = [](const std::vector<const RelayPerkDefinition*>& list) {
		return std::ranges::any_of(list, [](const RelayPerkDefinition* p) { return p->id == "flower-discount"; });
	};
	CHECK(!hasFlower(AugmentTestDialog::VisiblePerksForQuality(RelayPerkQuality::Silver)));
	CHECK(hasFlower(AugmentTestDialog::VisiblePerksForQuality(RelayPerkQuality::Gold)));
	CHECK(hasFlower(AugmentTestDialog::VisiblePerksForQuality(RelayPerkQuality::Prismatic)));

	// Legacy external config with qualityPercents["1"] = 15 must STILL be hard-rejected on Silver.
	{
		struct ScopedConfigReset { ~ScopedConfigReset() { ActiveGameConfig::Reset(); } } configGuard;
		const std::string legacyJson = R"({"perks":{"flower-discount":{"qualityPercents":{"1":15,"2":15,"3":25}}}})";
		constexpr std::string_view legacySha = "58a8c0eda1480ef4a68352bcf32f0f66da0413850fa6844fb7df2eba2ecffa8f";
		CHECK(ActiveGameConfig::Set(legacyJson, legacySha));
		CHECK(flower.Percent(RelayPerkQuality::Silver) == 15);
		CHECK(!flower.SupportsQuality(RelayPerkQuality::Silver));
		CHECK(flower.SupportsQuality(RelayPerkQuality::Gold));
		CHECK(flower.SupportsQuality(RelayPerkQuality::Prismatic));
		RelayPerkState legacyState;
		CHECK(!legacyState.CanOffer(flower, RelayPerkQuality::Silver, owned, &app));
		legacyState.AddLevel(flower, RelayPerkQuality::Silver);
		CHECK(legacyState.HeldPerks().empty() && legacyState.FlowerDiscountSun() == 0);
		CHECK(!hasFlower(AugmentTestDialog::VisiblePerksForQuality(RelayPerkQuality::Silver)));
		const auto& transmute = FindPerkById("transmutation");
		for (int trial = 0; trial < 200; ++trial)
		{
			RelayPerkState state;
			const auto rewards = state.ResolveTransmutation(transmute, RelayPerkQuality::Prismatic, owned, &app);
			for (const auto& r : rewards)
				CHECK(!(r.definition->id == "flower-discount" && r.quality == RelayPerkQuality::Silver));
		}
	}

	// Symmetric state machine & isolation against 0-cost, Slot Machine, and cost-modifying hexes.
	for (const auto [tier, expectedDiscount] : std::array<std::pair<RelayPerkQuality, int>, 2>{
		std::pair{RelayPerkQuality::Gold, 15}, std::pair{RelayPerkQuality::Prismatic, 25}})
	{
		ClearAppPerks(app);
		app.mAugmentTestActive = true;
		app.mGameMode = GAMEMODE_ADVENTURE;
		app.AddRelayPerk(flower, tier);
		CHECK(app.GetRelayPerks().FlowerDiscountSun() == expectedDiscount);

		TestBoardFixture f(app);
		auto& board = f.board;
		auto& bank = *board.mSeedBank;
		bank.mNumPackets = 9;
		const auto initSlot = [&](int idx, SeedType seed, SeedType imit = SEED_NONE) -> SeedPacket& {
			auto& p = bank.mSeedPackets[idx];
			p.mBoard = &board;
			p.mApp = &app;
			p.mIndex = idx;
			p.mPacketType = seed;
			p.mImitaterType = imit;
			p.mSlotMachineJackpot = false;
			return p;
		};
		auto& pea = initSlot(0, SEED_PEASHOOTER);
		auto& potato = initSlot(1, SEED_POTATOMINE);
		auto& sea = initSlot(2, SEED_SEASHROOM);
		auto& iceberg = initSlot(3, SEED_ICEBERG_LETTUCE);
		auto& cherry = initSlot(4, SEED_CHERRYBOMB);
		auto& three = initSlot(5, SEED_THREEPEATER);
		auto& kelp = initSlot(6, SEED_TANGLEKELP);
		auto& hypno = initSlot(7, SEED_HYPNOSHROOM);
		auto& imitCherry = initSlot(8, SEED_IMITATER, SEED_CHERRYBOMB);

		// Ready=false: original-cost paid plant triggers ready; 0-cost does not.
		CHECK(!board.mFlowerDiscountReady[0]);
		CHECK(!sea.IsEligibleForFlowerDiscount() && !iceberg.IsEligibleForFlowerDiscount());
		board.CommitFlowerDiscountPlanting(0, sea.IsEligibleForFlowerDiscount());
		CHECK(!board.mFlowerDiscountReady[0]);
		CHECK(pea.IsEligibleForFlowerDiscount() && pea.PlantingCost(true) == 100 && pea.PlantingCost(false) == 100);
		board.CommitFlowerDiscountPlanting(0, pea.IsEligibleForFlowerDiscount());
		CHECK(board.mFlowerDiscountReady[0] && !board.mFlowerDiscountReady[1]);

		// Ready=true: original-cost paid plant gets discount and syncs via RelaySyncEncoderV2.
		CHECK(pea.PlantingCost(false) == 100 && pea.PlantingCost(true) == 100 - expectedDiscount);
		f.Sample(100);
		CHECK(f.world.EnvHud().slots->slots[0].cost == static_cast<uint16_t>(100 - expectedDiscount));
		// Potato Mine (25 sun): with Prismatic (-25) costs 0 but is still eligible and consumes ready.
		CHECK(potato.IsEligibleForFlowerDiscount() && potato.PlantingCost(true) == std::max(0, 25 - expectedDiscount));
		// 0-cost cards do not consume ready.
		CHECK(!sea.IsEligibleForFlowerDiscount() && sea.PlantingCost(true) == 0);
		board.CommitFlowerDiscountPlanting(0, sea.IsEligibleForFlowerDiscount());
		CHECK(board.mFlowerDiscountReady[0]);

		// Add all 4 cost-modifying hexes: affected cards (incl. Imitater) neither discount nor consume ready.
		app.AddRelayPerk(FindPerkById("cherry-cheap-powder"), RelayPerkQuality::Silver);
		app.AddRelayPerk(FindPerkById("threepeater-lightweight"), RelayPerkQuality::Silver);
		app.AddRelayPerk(FindPerkById("tangle-kelp-cheap-weed"), RelayPerkQuality::Silver);
		app.AddRelayPerk(FindPerkById("hypno-shroom-genetic-mutation"), RelayPerkQuality::Prismatic);
		for (SeedPacket* modified : {&cherry, &three, &kelp, &hypno, &imitCherry})
		{
			CHECK(!modified->IsEligibleForFlowerDiscount());
			CHECK(modified->PlantingCost(true) == modified->PlantingCost(false));
			board.CommitFlowerDiscountPlanting(0, modified->IsEligibleForFlowerDiscount());
			CHECK(board.mFlowerDiscountReady[0]);
		}
		// Unmodified Peashooter remains eligible.
		CHECK(pea.IsEligibleForFlowerDiscount() && pea.PlantingCost(true) == 100 - expectedDiscount);

		// Slot Machine on slot 0 (normal discount AND 777 jackpot): neither discounts nor consumes/triggers.
		app.AddRelayPerk(FindPerkById("slot-machine"), RelayPerkQuality::Silver);
		CHECK(pea.GetRelaySlotMachineBonus().slotCount >= 1);
		CHECK(!pea.IsEligibleForFlowerDiscount() && pea.PlantingCost(true) == pea.PlantingCost(false));
		board.CommitFlowerDiscountPlanting(0, pea.IsEligibleForFlowerDiscount());
		CHECK(board.mFlowerDiscountReady[0]);
		pea.mSlotMachineJackpot = true;
		CHECK(!pea.IsEligibleForFlowerDiscount() && pea.PlantingCost(true) == 0 && pea.PlantingCost(false) == 0);
		board.CommitFlowerDiscountPlanting(0, pea.IsEligibleForFlowerDiscount());
		CHECK(board.mFlowerDiscountReady[0]);

		// Ready=true consumed by eligible slot (Potato Mine at slot 1, outside Silver Slot Machine's 1 slot).
		CHECK(potato.GetRelaySlotMachineBonus().slotCount == 0 && potato.IsEligibleForFlowerDiscount());
		board.CommitFlowerDiscountPlanting(0, potato.IsEligibleForFlowerDiscount());
		CHECK(!board.mFlowerDiscountReady[0]);

		// Ready=false: modified cards and Slot Machine slot do NOT trigger ready.
		for (SeedPacket* ineligible : {&pea, &cherry, &three, &kelp, &hypno, &imitCherry, &sea, &iceberg})
		{
			CHECK(!ineligible->IsEligibleForFlowerDiscount());
			board.CommitFlowerDiscountPlanting(0, ineligible->IsEligibleForFlowerDiscount());
			CHECK(!board.mFlowerDiscountReady[0]);
		}

		// Operator 1 isolation.
		board.CommitFlowerDiscountPlanting(1, potato.IsEligibleForFlowerDiscount());
		CHECK(!board.mFlowerDiscountReady[0] && board.mFlowerDiscountReady[1]);
		board.CommitFlowerDiscountPlanting(1, potato.IsEligibleForFlowerDiscount());
		CHECK(!board.mFlowerDiscountReady[0] && !board.mFlowerDiscountReady[1]);
	}
	ClearAppPerks(app);
	app.mAugmentTestActive = false;
	app.mGameMode = GAMEMODE_ADVENTURE;
}

static void PurpleCardEscalatingPricing(LawnApp& app)
{
	constexpr std::array<std::pair<SeedType, int>, 8> kPurpleCards{{
		{SEED_GATLINGPEA, 450},
		{SEED_TWINSUNFLOWER, 150},
		{SEED_GLOOMSHROOM, 300},
		{SEED_CATTAIL, 300},
		{SEED_WINTERMELON, 500},
		{SEED_GOLD_MAGNET, 50},
		{SEED_SPIKEROCK, 250},
		{SEED_COBCANNON, 700},
	}};
	for (const auto& [seed, _] : kPurpleCards)
		CHECK(Plant::IsShopPurpleCard(seed));
	CHECK(!Plant::IsShopPurpleCard(SEED_PEASHOOTER) && !Plant::IsShopPurpleCard(SEED_REPEATER));
	CHECK(!Plant::IsShopPurpleCard(SEED_MELONPULT) && !Plant::IsShopPurpleCard(SEED_IMITATER));
	CHECK(Plant::IsUpgrade(SEED_GOLD_MAGNET) && !Plant::IsUpgrade(SEED_GATLINGPEA) && !Plant::IsUpgrade(SEED_CATTAIL));

	TestBoardFixture f(app);
	auto& board = f.board;

	// 1. Solo Adventure: no escalating pricing for any purple card.
	ClearAppPerks(app);
	app.mAugmentTestActive = false;
	app.mGameMode = GAMEMODE_ADVENTURE;
	CHECK(!app.UsesRelayCombatRules());
	f.AddPlant(SEED_GATLINGPEA);
	f.AddPlant(SEED_CATTAIL);
	for (const auto& [seed, baseCost] : kPurpleCards)
	{
		CHECK(!board.PlantUsesAcceleratedPricing(seed));
		CHECK(board.GetCurrentPlantCost(seed, SEED_NONE) == baseCost);
	}
	board.mPlants.DataArrayFreeAll();

	// 2. Original Survival Endless: Gold Magnet escalates by +50*N ONCE (never +100*N); others stay base.
	app.mGameMode = GAMEMODE_SURVIVAL_ENDLESS_STAGE_1;
	CHECK(!app.UsesRelayCombatRules());
	f.AddPlant(SEED_GOLD_MAGNET);
	f.AddPlant(SEED_GOLD_MAGNET);
	f.AddPlant(SEED_GATLINGPEA);
	CHECK(board.PlantUsesAcceleratedPricing(SEED_GOLD_MAGNET));
	CHECK(board.GetCurrentPlantCost(SEED_GOLD_MAGNET, SEED_NONE) == 150);
	CHECK(!board.PlantUsesAcceleratedPricing(SEED_GATLINGPEA));
	CHECK(board.GetCurrentPlantCost(SEED_GATLINGPEA, SEED_NONE) == 450);
	board.mPlants.DataArrayFreeAll();

	// 3. Relay Combat Rules (Standard Race & Score modes): all 8 shop purple cards escalate +50*N.
	app.mGameMode = GAMEMODE_ADVENTURE;
	app.mAugmentTestActive = true;
	for (const auto runMode : {AugmentTestRunMode::Standard, AugmentTestRunMode::Score})
	{
		app.mAugmentTest.runMode = runMode;
		CHECK(app.UsesRelayCombatRules());
		for (const auto& [seed, baseCost] : kPurpleCards)
		{
			CHECK(board.PlantUsesAcceleratedPricing(seed));
			CHECK(board.GetCurrentPlantCost(seed, SEED_NONE) == baseCost);
			auto& p1 = f.AddPlant(seed);
			CHECK(board.GetCurrentPlantCost(seed, SEED_NONE) == baseCost + 50);
			auto& p2 = f.AddPlant(seed);
			CHECK(board.GetCurrentPlantCost(seed, SEED_NONE) == baseCost + 100);
			// Death / shovel drop-back
			p1.mDead = true;
			CHECK(board.GetCurrentPlantCost(seed, SEED_NONE) == baseCost + 50);
			// Squish drop-back
			p2.mSquished = true;
			CHECK(board.GetCurrentPlantCost(seed, SEED_NONE) == baseCost);
			board.mPlants.DataArrayFreeAll();
		}
	}

	// 4. Imitater loop closure + Flower Discount + Slot Machine + Score Mode Root Recycle.
	app.mAugmentTest.runMode = AugmentTestRunMode::Score;
	auto& c1 = f.AddPlant(SEED_CATTAIL);
	c1.mPlantCol = 1; c1.mRow = 1; c1.mPlantedSunCost = 300;
	CHECK(board.GetCurrentPlantCost(SEED_CATTAIL, SEED_NONE) == 350);
	CHECK(board.GetCurrentPlantCost(SEED_IMITATER, SEED_CATTAIL) == 350);

	// Morphing Imitater counts immediately toward alive count (prevents rapid double-plant exploit).
	auto& im = f.AddPlant(SEED_IMITATER);
	im.mImitaterType = SEED_CATTAIL;
	im.mPlantCol = 2; im.mRow = 1; im.mPlantedSunCost = 350;
	CHECK(board.CountAlivePlantsForPricing(SEED_CATTAIL) == 2);
	CHECK(board.GetCurrentPlantCost(SEED_CATTAIL, SEED_NONE) == 400);
	CHECK(board.GetCurrentPlantCost(SEED_IMITATER, SEED_CATTAIL) == 400);

	// Morph completes: Imitater dies and morphed Cattail spawns -> count stays 2 (no double count).
	im.mDead = true;
	auto& c2 = f.AddPlant(SEED_CATTAIL);
	c2.mImitaterType = SEED_IMITATER;
	c2.mPlantCol = 2; c2.mRow = 1; c2.mPlantedSunCost = 350;
	CHECK(board.CountAlivePlantsForPricing(SEED_CATTAIL) == 2);
	CHECK(board.GetCurrentPlantCost(SEED_CATTAIL, SEED_NONE) == 400);

	// Escalated purple cost (400) is a valid original cost for Flower Discount.
	app.AddRelayPerk(FindPerkById("flower-discount"), RelayPerkQuality::Prismatic);
	auto& bank = *board.mSeedBank;
	bank.mNumPackets = 4;
	auto& catSlot = bank.mSeedPackets[2];
	catSlot.mBoard = &board;
	catSlot.mApp = &app;
	catSlot.mIndex = 2;
	catSlot.mPacketType = SEED_CATTAIL;
	catSlot.mImitaterType = SEED_NONE;
	board.mFlowerDiscountReady[0] = true;
	CHECK(catSlot.IsEligibleForFlowerDiscount());
	CHECK(catSlot.PlantingCost(false) == 400 && catSlot.PlantingCost(true) == 375);
	f.Sample(150);
	CHECK(f.world.EnvHud().slots->slots[2].cost == 375);

	// Slot Machine applies on top of escalated 400 and is excluded from Flower Discount.
	app.AddRelayPerk(FindPerkById("slot-machine"), RelayPerkQuality::Silver);
	auto& smCat = bank.mSeedPackets[0];
	smCat.mBoard = &board;
	smCat.mApp = &app;
	smCat.mIndex = 0;
	smCat.mPacketType = SEED_CATTAIL;
	smCat.mImitaterType = SEED_NONE;
	smCat.mSlotMachineJackpot = false;
	CHECK(!smCat.IsEligibleForFlowerDiscount());
	CHECK(smCat.PlantingCost(true) == smCat.PlantingCost(false));
	CHECK(smCat.PlantingCost(false) == static_cast<int>(static_cast<int64_t>(400) * (100 - smCat.GetRelaySlotMachineBonus().sunDiscountPercent) / 500) * 5);

	// Score Mode Root Recycle: paid 300 + 350 + 375 while current card cost is 450 -> refunds based on paid sun (no arbitrage).
	auto& c3 = f.AddPlant(SEED_CATTAIL);
	c3.mPlantCol = 3; c3.mRow = 1; c3.mPlantedSunCost = 375;
	CHECK(board.GetCurrentPlantCost(SEED_CATTAIL, SEED_NONE) == 450);
	app.AddRelayPerk(FindPerkById("score_root_recycle_silver"), RelayPerkQuality::Silver);
	app.AddRelayPerk(FindPerkById("score_root_recycle_gold"), RelayPerkQuality::Gold);
	const int expectedRecycle =
		ScoreModeRules::ComputePlantRefundSun(300, 450, 30) +
		ScoreModeRules::ComputePlantRefundSun(350, 450, 30) +
		ScoreModeRules::ComputePlantRefundSun(375, 450, 30);
	CHECK(board.ComputeScoreModeRecycleSun() == expectedRecycle);

	board.mPlants.DataArrayFreeAll();
	ClearAppPerks(app);
	app.mAugmentTestActive = false;
	app.mAugmentTest.runMode = AugmentTestRunMode::Standard;
	app.mGameMode = GAMEMODE_ADVENTURE;
}

int main()
{
	std::setvbuf(stdout, nullptr, _IONBF, 0);
	auto app = std::make_unique<LawnApp>();
	gLawnApp = app.get();
	Sexy::Image bank;
	Sexy::IMAGE_SEEDBANK = &bank;
	app->mGameScene = SCENE_PLAYING;
	app->mEffectSystem = std::make_unique<EffectSystem>();
	app->mEffectSystem->EffectSystemInitialize();

	FlowerDiscountReworkAndSymmetry(*app);
	std::puts("FlowerDiscountReworkAndSymmetry passed");
	PurpleCardEscalatingPricing(*app);
	std::puts("PurpleCardEscalatingPricing passed");

	Sexy::IMAGE_SEEDBANK = nullptr;
	app.reset();
	gLawnApp = nullptr;
	std::puts("FlowerDiscountPurplePricingTests: 2 test suites passed. 8 unchanged entity sizes verified.");
	return 0;
}
