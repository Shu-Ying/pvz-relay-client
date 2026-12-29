// Standalone Windows Release unit tests for Tomb Raiser Zombie (ZOMBIE_TOMB_RAISER = 36, slot 10):
// - 9-entity sizeof zero-growth & GridItem offsetof baseline + enum/slot checks
// - Advances 1 tile -> starts cast -> releases bone -> spawns destructible gravestone (HP 350, 0 endwave)
// - Knockback backward & re-crossing same tile does NOT double-trigger (monotonic furthestCol)
// - Mid-flight plant placed on target tile -> bone fizzles without overwriting plant or spawning grave
// - Spawned gravestone can be damaged/destroyed by plants and drops 0 coins/loot
// - Mind-controlled Tomb Raiser disables casting and cancels active cast
// - Umbrella Leaf 3x3 intercepts incoming bone, prevents gravestone spawn, applies tomb_bone_damage wear without fire
// - Row cap (4), board cap (18), and min_target_col (1) respected
// - Single-player adventure mode (!UsesRelayCombatRules) 100% isolated
// - Side-table ABA/cleanup (Erase, ClearBoard, EncodeSubtypeState/DecodeSubtypeState) & Normal-tier CC immunity
#include "Lawn/Board.h"
#include "Lawn/Challenge.h"
#include "Lawn/Plant.h"
#include "Lawn/Zombie.h"
#include "Lawn/Projectile.h"
#include "Lawn/Coin.h"
#include "Lawn/GridItem.h"
#include "Lawn/LawnMower.h"
#include "PvzpLib/Reanimator.h"
#include "Lawn/System/EgyptGravestoneSystem.h"
#include "Lawn/System/ExtensionPlants.h"
#include "Lawn/System/PlayerInfo.h"
#include "Lawn/System/TombRaiserSideTable.h"
#include "Lawn/System/UmbrellaWear.h"
#include "LawnApp.h"
#include "Resources.h"
#include "graphics/Image.h"
#include "PvzpLib/Attachment.h"
#include "PvzpLib/Trail.h"
#include "PvzpLib/PvzpParticle.h"
#include "PvzpLib/EffectSystem.h"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <memory>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "TombRaiserZombieTests failed at line %d: %s\n", __LINE__, #x); std::abort(); } } while (false)

// 9 core entity sizeof zero-growth baseline.
static_assert(sizeof(Board) == 93952);
static_assert(sizeof(Plant) == 832);
static_assert(sizeof(Zombie) == 1136);
static_assert(sizeof(Projectile) == 616);
static_assert(sizeof(Coin) == 248);
static_assert(sizeof(GridItem) == 256);
static_assert(offsetof(GridItem, mVaseZombieSpawn) == 240);
static_assert(sizeof(LawnMower) == 80);
static_assert(sizeof(Reanimation) == 176);
static_assert(sizeof(ReanimatorTrackInstance) == 112);
static_assert(ZOMBIE_TOMB_RAISER == 36);
static_assert(NUM_ZOMBIE_TYPES == 37);
static_assert(ExtensionPlants::TombRaiserSlot == 10);

namespace
{
struct TestBoard
{
	Board board;
	explicit TestBoard(LawnApp& app) : board(&app)
	{
		app.mBoard = &board;
		app.mMuteSoundsForCutscene = true;
		if (board.mChallenge)
			board.mChallenge->mBoard = &board;
		board.mBackground = BackgroundType::BACKGROUND_1_DAY;
		board.mLevel = 1;
		board.mCurrentWave = board.mNumWaves = board.mSunMoney = 0;
		std::fill_n(board.mIceTimer, MAX_GRID_SIZE_Y, 0);
		std::fill_n(board.mIceMinX, MAX_GRID_SIZE_Y, BOARD_ICE_START);
		for (int r = 0; r < MAX_GRID_SIZE_Y; ++r)
		{
			board.mPlantRow[r] = PlantRowType::PLANTROW_NORMAL;
			for (int c = 0; c < MAX_GRID_SIZE_X; ++c)
				board.mGridSquareType[c][r] = GridSquareType::GRIDSQUARE_GRASS;
		}
	}
	~TestBoard()
	{
		TombRaiserSideTable::ClearBoard(&board);
		board.mZombies.DataArrayFreeAll();
		board.mPlants.DataArrayFreeAll();
		board.mProjectiles.DataArrayFreeAll();
		board.mGridItems.DataArrayFreeAll();
		board.mCoins.DataArrayFreeAll();
		board.mApp->mBoard = nullptr;
	}

	Zombie* SpawnTombRaiser(int row, int startCol)
	{
		Zombie* z = board.mZombies.DataArrayAlloc();
		CHECK(z != nullptr);
		z->mBoard = &board;
		z->mApp = board.mApp;
		z->mZombieType = ZOMBIE_TOMB_RAISER;
		z->mZombiePhase = ZombiePhase::PHASE_ZOMBIE_NORMAL;
		z->mZombieHeight = ZombieHeight::HEIGHT_ZOMBIE_NORMAL;
		z->mRow = row;
		z->mZombieRect = Rect(36, 0, 42, 115);
		z->mZombieAttackRect = Rect(20, 0, 50, 115);
		const float centerTarget = static_cast<float>(board.GridToPixelX(startCol, row)) + 40.0f;
		z->mPosX = centerTarget - (z->mZombieRect.mX + z->mZombieRect.mWidth * 0.5f);
		z->mPosY = static_cast<float>(board.GridToPixelY(startCol, row));
		z->mX = static_cast<int>(z->mPosX);
		z->mY = static_cast<int>(z->mPosY);
		z->mWidth = 100;
		z->mHeight = 115;
		z->mHasHead = true;
		z->mHasArm = true;
		z->mDead = false;
		z->mMindControlled = false;
		z->mIsBlindBox = false;
		z->mDroppedLoot = false;
		z->mBlowingAway = false;
		z->mInPool = false;
		z->mPlayingSong = false;
		z->mIsEating = false;
		z->mOnHighGround = false;
		z->mFlatTires = false;
		z->mHitUmbrella = false;
		z->mYuckyFace = false;
		z->mBodyHealth = 500;
		z->mBodyMaxHealth = 500;
		z->mHelmType = HELMTYPE_NONE;
		z->mHelmHealth = 0;
		z->mHelmMaxHealth = 0;
		z->mShieldType = SHIELDTYPE_NONE;
		z->mShieldHealth = 0;
		z->mShieldMaxHealth = 0;
		z->mFlyingHealth = 0;
		z->mFlyingMaxHealth = 0;
		z->mBodyReanimID = REANIMATIONID_NULL;
		z->mMoweredReanimID = REANIMATIONID_NULL;
		z->mSpecialHeadReanimID = REANIMATIONID_NULL;
		z->mZombatarHeadReanimID = REANIMATIONID_NULL;
		z->mAttachmentID = ATTACHMENTID_NULL;
		z->mRelatedZombieID = ZOMBIEID_NULL;
		for (int i = 0; i < MAX_ZOMBIE_FOLLOWERS; ++i)
			z->mFollowerZombieID[i] = ZOMBIEID_NULL;
		z->mFromWave = 0;
		z->mZombieAge = 1;
		return z;
	}

	void PlaceCenterAtCol(Zombie& z, int col)
	{
		const float centerTarget = static_cast<float>(board.GridToPixelX(col, z.mRow)) + 40.0f;
		z.mPosX = centerTarget - (z.mZombieRect.mX + z.mZombieRect.mWidth * 0.5f);
		z.mX = static_cast<int>(z.mPosX);
	}

	Plant* SpawnPlant(SeedType seed, int col, int row, int hp = 300)
	{
		Plant* p = board.mPlants.DataArrayAlloc();
		CHECK(p != nullptr);
		p->mBoard = &board;
		p->mApp = board.mApp;
		p->mSeedType = seed;
		p->mPlantCol = col;
		p->mRow = row;
		p->mX = board.GridToPixelX(col, row);
		p->mY = board.GridToPixelY(col, row);
		p->mWidth = 80;
		p->mHeight = 80;
		p->mPlantHealth = hp;
		p->mPlantMaxHealth = hp;
		p->mDead = false;
		p->mSquished = false;
		p->mIsAsleep = false;
		p->mState = PlantState::STATE_NOTREADY;
		p->mBodyReanimID = REANIMATIONID_NULL;
		p->mHeadReanimID = REANIMATIONID_NULL;
		p->mHeadReanimID2 = REANIMATIONID_NULL;
		p->mHeadReanimID3 = REANIMATIONID_NULL;
		p->mBlinkReanimID = REANIMATIONID_NULL;
		p->mLightReanimID = REANIMATIONID_NULL;
		p->mSleepingReanimID = REANIMATIONID_NULL;
		return p;
	}
};

void TestOneTileTriggerAndKnockbackNoRepeat(LawnApp& app)
{
	app.mAugmentTestActive = true;
	TestBoard tb(app);
	Zombie* z = tb.SpawnTombRaiser(2, 8);
	CHECK(!z->IsEliteOrGiant()); // Normal-tier CC immunity

	// Initial entry on col 8 records furthestCol = 8 without casting immediately.
	z->UpdateTombRaiser();
	CHECK(!TombRaiserSideTable::IsCasting(*z));
	const auto* st = TombRaiserSideTable::TryGet(*z);
	CHECK(st != nullptr && st->furthestCol == 8);

	// Advance 1 tile to col 7 -> starts cast!
	tb.PlaceCenterAtCol(*z, 7);
	z->UpdateTombRaiser();
	CHECK(TombRaiserSideTable::IsCasting(*z));
	CHECK(z->ZombieNotWalking());
	const int targetCol = st->pendingTargetCol;
	CHECK(targetCol >= 1 && targetCol <= 6);

	// Tick until bone is released and cast completes.
	const auto cfg = TombRaiserSideTable::ReadConfig();
	const int releaseTick = TombRaiserSideTable::ReleaseTick(cfg);
	const int totalTicks = TombRaiserSideTable::TotalCastTicks(cfg);
	for (int t = 0; t < releaseTick; ++t)
		z->UpdateTombRaiser();
	CHECK(tb.board.mProjectiles.mSize == 1);
	CHECK(st->throwsUsed == 1);
	for (int t = releaseTick; t < totalTicks; ++t)
		z->UpdateTombRaiser();
	CHECK(!TombRaiserSideTable::IsCasting(*z));

	// Tick bone projectile to landing -> spawns destructible gravestone at (targetCol, row 2).
	Projectile* bone = nullptr;
	for (Projectile* p : tb.board.mProjectiles)
		if (p && !p->mDead && p->mProjectileType == PROJECTILE_TOMB_RAISER_BONE) bone = p;
	CHECK(bone != nullptr);
	for (int t = 0; t < cfg.boneFlightTicks + 2 && !bone->mDead; ++t)
		bone->UpdateTombRaiserBone();
	CHECK(bone->mDead);

	GridItem* spawned = nullptr;
	for (GridItem* gi : tb.board.mGridItems)
		if (gi && !gi->mDead && gi->mGridX == targetCol && gi->mGridY == 2) spawned = gi;
	CHECK(spawned != nullptr);
	CHECK(spawned->IsDestructibleGraveStone());
	CHECK(spawned->mGraveStone.mHp == cfg.tombHealth);
	CHECK((spawned->mGraveStone.mFlags & GRAVE_FLAG_NO_ENDWAVE_SPAWN) != 0);

	// Knockback backward to col 8 and re-cross col 7 -> must NOT double-trigger!
	tb.PlaceCenterAtCol(*z, 8);
	z->UpdateTombRaiser();
	CHECK(!TombRaiserSideTable::IsCasting(*z));
	tb.PlaceCenterAtCol(*z, 7);
	z->UpdateTombRaiser();
	CHECK(!TombRaiserSideTable::IsCasting(*z));
	CHECK(st->furthestCol == 7 && st->throwsUsed == 1);

	// Advance to new col 6 -> triggers second cast cleanly.
	tb.PlaceCenterAtCol(*z, 6);
	z->UpdateTombRaiser();
	CHECK(TombRaiserSideTable::IsCasting(*z));
	CHECK(st->furthestCol == 6);

	app.mAugmentTestActive = false;
}

void TestMidFlightPlantProtectionAndDestructibleZeroDrop(LawnApp& app)
{
	app.mAugmentTestActive = true;
	TestBoard tb(app);

	// Plant placed on target tile before bone lands -> ResolveBoneImpact returns false, plant untouched.
	Plant* blocker = tb.SpawnPlant(SEED_PEASHOOTER, 4, 1, 300);
	CHECK(!TombRaiserSideTable::ResolveBoneImpact(tb.board, 4, 1));
	CHECK(!blocker->mDead && blocker->mPlantHealth == 300);
	CHECK(TombRaiserSideTable::CountActiveDestructibleTombsOnBoard(tb.board) == 0);

	// Empty tile -> spawns destructible grave, then damage to 0 -> dies with 0 coins dropped.
	CHECK(TombRaiserSideTable::ResolveBoneImpact(tb.board, 5, 1));
	GridItem* grave = nullptr;
	for (GridItem* gi : tb.board.mGridItems)
		if (gi && !gi->mDead && gi->mGridX == 5 && gi->mGridY == 1) grave = gi;
	CHECK(grave != nullptr && grave->IsDestructibleGraveStone());
	grave->mGridItemCounter = 100; // finish rising so gravestone is active & targetable
	CHECK(grave->IsDestructibleGraveStoneActive());
	const int coinsBefore = tb.board.mCoins.mSize;
	CHECK(tb.board.DamageDestructibleGridItem(grave, 500, 0U, DamageTag{}, false, false));
	CHECK(grave->mDead);
	CHECK(tb.board.mCoins.mSize == coinsBefore);

	app.mAugmentTestActive = false;
}

void TestMindControlDisablesAndCancelsCast(LawnApp& app)
{
	app.mAugmentTestActive = true;
	TestBoard tb(app);
	Zombie* z = tb.SpawnTombRaiser(1, 8);
	z->UpdateTombRaiser();
	tb.PlaceCenterAtCol(*z, 7);
	z->UpdateTombRaiser();
	CHECK(TombRaiserSideTable::IsCasting(*z));

	// Mind-controlling cancels active cast and prevents further casting.
	z->mMindControlled = true;
	z->UpdateTombRaiser();
	CHECK(!TombRaiserSideTable::IsCasting(*z));
	tb.PlaceCenterAtCol(*z, 6);
	z->UpdateTombRaiser();
	CHECK(!TombRaiserSideTable::IsCasting(*z));
	CHECK(tb.board.mProjectiles.mSize == 0);

	app.mAugmentTestActive = false;
}

void TestUmbrellaInterceptWithoutFire(LawnApp& app)
{
	app.mAugmentTestActive = true;
	TestBoard tb(app);
	Plant* umbrella = tb.SpawnPlant(SEED_UMBRELLA, 3, 2, 300);
	// Headless test has no Reanim definition table; STATE_UMBRELLA_TRIGGERED exercises
	// FindUmbrellaPlant + HandleUmbrellaTombBoneIntercept + UmbrellaWear::Apply without PlayBodyReanim.
	umbrella->mState = PlantState::STATE_UMBRELLA_TRIGGERED;

	// Target (4, 2) is inside Umbrella Leaf 3x3 protection zone.
	CHECK(tb.board.FindUmbrellaPlant(4, 2) == umbrella);
	CHECK(!TombRaiserSideTable::ResolveBoneImpact(tb.board, 4, 2));
	CHECK(TombRaiserSideTable::CountActiveDestructibleTombsOnBoard(tb.board) == 0);
	CHECK(umbrella->mPlantHealth == 290); // tomb_bone_damage = 10
	CHECK(!umbrella->mDead);

	app.mAugmentTestActive = false;
}

void TestRowCapBoardCapAndMinTargetCol(LawnApp& app)
{
	app.mAugmentTestActive = true;
	TestBoard tb(app);
	const auto cfg = TombRaiserSideTable::ReadConfig();
	CHECK(cfg.minTargetCol == 1);
	CHECK(cfg.maxActiveTombsPerRow == 4);
	CHECK(cfg.maxActiveTombsOnBoard == 18);

	// Col 0 is protected by min_target_col = 1.
	CHECK(!TombRaiserSideTable::CanSpawnTombAt(tb.board, 0, 0, cfg.minTargetCol));
	CHECK(!TombRaiserSideTable::ResolveBoneImpact(tb.board, 0, 0));

	// Fill row 0 up to row cap (4) -> 5th attempt rejected.
	for (int c = 1; c <= 4; ++c)
		CHECK(TombRaiserSideTable::ResolveBoneImpact(tb.board, c, 0));
	CHECK(TombRaiserSideTable::CountActiveDestructibleTombsInRow(tb.board, 0) == 4);
	CHECK(TombRaiserSideTable::SelectTargetCol(tb.board, 0, 7, 1, 0, cfg) == -1);
	CHECK(!TombRaiserSideTable::ResolveBoneImpact(tb.board, 5, 0));

	// Fill across rows until board cap (18) -> further spawn rejected on another row too.
	for (int r = 1; r < 5; ++r)
	{
		for (int c = 1; c <= 4; ++c)
		{
			if (TombRaiserSideTable::CountActiveDestructibleTombsOnBoard(tb.board) < 18)
				CHECK(TombRaiserSideTable::ResolveBoneImpact(tb.board, c, r));
		}
	}
	CHECK(TombRaiserSideTable::CountActiveDestructibleTombsOnBoard(tb.board) == 18);
	CHECK(TombRaiserSideTable::SelectTargetCol(tb.board, 4, 8, 2, 0, cfg) == -1);
	CHECK(!TombRaiserSideTable::ResolveBoneImpact(tb.board, 5, 4));

	app.mAugmentTestActive = false;
}

void TestSinglePlayerAdventureIsolation(LawnApp& app)
{
	app.mAugmentTestActive = false;
	app.mGameMode = GameMode::GAMEMODE_ADVENTURE;
	TestBoard tb(app);
	CHECK(!app.UsesRelayCombatRules());

	Zombie* z = tb.SpawnTombRaiser(2, 8);
	z->UpdateTombRaiser();
	tb.PlaceCenterAtCol(*z, 7);
	z->UpdateTombRaiser();
	CHECK(!TombRaiserSideTable::IsCasting(*z));
	CHECK(TombRaiserSideTable::TryGet(*z) == nullptr);
	CHECK(tb.board.mProjectiles.mSize == 0);
}

void TestSideTableSubtypeStateAndCleanup(LawnApp& app)
{
	app.mAugmentTestActive = true;
	TestBoard tb(app);
	Zombie* z = tb.SpawnTombRaiser(0, 8);
	TombRaiserSideTable::DecodeSubtypeState(*z, 17);
	CHECK(TombRaiserSideTable::EncodeSubtypeState(*z) == 17);
	CHECK(TombRaiserSideTable::BoardEntryCount(&tb.board) == 1);

	// ABA check: age rollback invalidates stale entry.
	z->mZombieAge = 50;
	auto& st = TombRaiserSideTable::GetOrCreate(*z);
	st.throwsUsed = 9;
	z->mZombieAge = 1;
	CHECK(TombRaiserSideTable::TryGet(*z) == nullptr);

	TombRaiserSideTable::Erase(*z);
	CHECK(TombRaiserSideTable::BoardEntryCount(&tb.board) == 0);

	app.mAugmentTestActive = false;
}
} // namespace

int main()
{
	std::setvbuf(stdout, nullptr, _IONBF, 0);
	auto app = std::make_unique<LawnApp>();
	gLawnApp = app.get();
	Sexy::Image bank;
	Sexy::IMAGE_SEEDBANK = &bank;
	PlayerInfo playerInfo{};
	app->mPlayerInfo = &playerInfo;
	app->mGameScene = SCENE_PLAYING;
	app->mMuteSoundsForCutscene = true;
	app->mEffectSystem = std::make_unique<EffectSystem>();
	app->mEffectSystem->EffectSystemInitialize();

	TestOneTileTriggerAndKnockbackNoRepeat(*app);
	std::puts("TestOneTileTriggerAndKnockbackNoRepeat passed");
	TestMidFlightPlantProtectionAndDestructibleZeroDrop(*app);
	std::puts("TestMidFlightPlantProtectionAndDestructibleZeroDrop passed");
	TestMindControlDisablesAndCancelsCast(*app);
	std::puts("TestMindControlDisablesAndCancelsCast passed");
	TestUmbrellaInterceptWithoutFire(*app);
	std::puts("TestUmbrellaInterceptWithoutFire passed");
	TestRowCapBoardCapAndMinTargetCol(*app);
	std::puts("TestRowCapBoardCapAndMinTargetCol passed");
	TestSinglePlayerAdventureIsolation(*app);
	std::puts("TestSinglePlayerAdventureIsolation passed");
	TestSideTableSubtypeStateAndCleanup(*app);
	std::puts("TestSideTableSubtypeStateAndCleanup passed");

	CHECK(TombRaiserSideTable::TotalEntryCount() == 0);
	app->mPlayerInfo = nullptr;
	Sexy::IMAGE_SEEDBANK = nullptr;
	app.reset();
	gLawnApp = nullptr;
	std::printf("TombRaiserZombieTests: ALL PASSED (sizeof: Board=%zu Plant=%zu Zombie=%zu Projectile=%zu Coin=%zu GridItem=%zu LawnMower=%zu Reanimation=%zu Track=%zu)\n",
		sizeof(Board), sizeof(Plant), sizeof(Zombie), sizeof(Projectile), sizeof(Coin),
		sizeof(GridItem), sizeof(LawnMower), sizeof(Reanimation), sizeof(ReanimatorTrackInstance));
	return 0;
}
