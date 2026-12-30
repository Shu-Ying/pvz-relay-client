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
#include "Lawn/System/RelayClient.h"
#include "Lawn/System/ScoreModeRules.h"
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
		z->mBodyHealth = 450;
		z->mBodyMaxHealth = 450;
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

void TestTwoTileTriggerAndKnockbackNoRepeat(LawnApp& app)
{
	app.mAugmentTestActive = true;
	TestBoard tb(app);
	Zombie* z = tb.SpawnTombRaiser(2, 8);
	CHECK(!z->IsEliteOrGiant()); // Normal-tier CC immunity
	const auto cfg = TombRaiserSideTable::ReadConfig();
	CHECK(cfg.triggerIntervalTiles == 2);
	CHECK(cfg.targetRowSpan == 1);

	// Initial entry on col 8 records furthestCol = 8 without casting immediately.
	z->UpdateTombRaiser();
	CHECK(!TombRaiserSideTable::IsCasting(*z));
	const auto* st = TombRaiserSideTable::TryGet(*z);
	CHECK(st != nullptr && st->furthestCol == 8);

	// Advance only 1 tile to col 7 -> must NOT trigger (trigger_interval_tiles = 2).
	tb.PlaceCenterAtCol(*z, 7);
	z->UpdateTombRaiser();
	CHECK(!TombRaiserSideTable::IsCasting(*z));
	CHECK(st->furthestCol == 8);

	// Advance full 2 tiles to col 6 -> starts cast!
	tb.PlaceCenterAtCol(*z, 6);
	z->UpdateTombRaiser();
	CHECK(TombRaiserSideTable::IsCasting(*z));
	CHECK(z->ZombieNotWalking());
	const int targetRow = st->pendingTargetRow;
	const int targetCol = st->pendingTargetCol;
	CHECK(targetRow >= 1 && targetRow <= 3);
	CHECK(targetCol >= 1 && targetCol <= 5);

	// Tick until bone is released and cast completes.
	const int releaseTick = TombRaiserSideTable::ReleaseTick(cfg);
	const int totalTicks = TombRaiserSideTable::TotalCastTicks(cfg);
	for (int t = 0; t < releaseTick; ++t)
		z->UpdateTombRaiser();
	CHECK(tb.board.mProjectiles.mSize == 1);
	CHECK(st->throwsUsed == 1);
	for (int t = releaseTick; t < totalTicks; ++t)
		z->UpdateTombRaiser();
	CHECK(!TombRaiserSideTable::IsCasting(*z));

	// Tick bone projectile to landing -> spawns destructible gravestone at (targetCol, targetRow).
	Projectile* bone = nullptr;
	for (Projectile* p : tb.board.mProjectiles)
		if (p && !p->mDead && p->mProjectileType == PROJECTILE_TOMB_RAISER_BONE) bone = p;
	CHECK(bone != nullptr);
	CHECK(bone->mCobTargetRow == targetRow);
	for (int t = 0; t < cfg.boneFlightTicks + 2 && !bone->mDead; ++t)
		bone->UpdateTombRaiserBone();
	CHECK(bone->mDead);

	GridItem* spawned = nullptr;
	for (GridItem* gi : tb.board.mGridItems)
		if (gi && !gi->mDead && gi->mGridX == targetCol && gi->mGridY == targetRow) spawned = gi;
	CHECK(spawned != nullptr);
	CHECK(spawned->IsDestructibleGraveStone());
	CHECK(spawned->mGraveStone.mHp == cfg.tombHealth);
	CHECK((spawned->mGraveStone.mFlags & GRAVE_FLAG_NO_ENDWAVE_SPAWN) != 0);

	// Knockback backward to col 8 and re-cross col 7 & col 6 -> must NOT double-trigger!
	tb.PlaceCenterAtCol(*z, 8);
	z->UpdateTombRaiser();
	CHECK(!TombRaiserSideTable::IsCasting(*z));
	tb.PlaceCenterAtCol(*z, 7);
	z->UpdateTombRaiser();
	CHECK(!TombRaiserSideTable::IsCasting(*z));
	tb.PlaceCenterAtCol(*z, 6);
	z->UpdateTombRaiser();
	CHECK(!TombRaiserSideTable::IsCasting(*z));
	CHECK(st->furthestCol == 6 && st->throwsUsed == 1);

	// Advance 1 more tile to col 5 -> still not 2 tiles from col 6.
	tb.PlaceCenterAtCol(*z, 5);
	z->UpdateTombRaiser();
	CHECK(!TombRaiserSideTable::IsCasting(*z));

	// Advance 2nd full interval to col 4 -> triggers second cast cleanly; furthestCol commits on bone release.
	tb.PlaceCenterAtCol(*z, 4);
	z->UpdateTombRaiser();
	CHECK(TombRaiserSideTable::IsCasting(*z));
	CHECK(st->castTriggerCol == 4 && st->furthestCol == 6);
	for (int t = 0; t < releaseTick; ++t)
		z->UpdateTombRaiser();
	CHECK(st->furthestCol == 4 && st->throwsUsed == 2);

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
	tb.PlaceCenterAtCol(*z, 6);
	z->UpdateTombRaiser();
	CHECK(TombRaiserSideTable::IsCasting(*z));

	// Mind-controlling cancels active cast and prevents further casting.
	z->mMindControlled = true;
	z->UpdateTombRaiser();
	CHECK(!TombRaiserSideTable::IsCasting(*z));
	tb.PlaceCenterAtCol(*z, 4);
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

	// Fill row 0 up to row cap (4) -> single-row SelectTargetCell rejected, cross-row spills to row 1.
	for (int c = 1; c <= 4; ++c)
		CHECK(TombRaiserSideTable::ResolveBoneImpact(tb.board, c, 0));
	CHECK(TombRaiserSideTable::CountActiveDestructibleTombsInRow(tb.board, 0) == 4);
	auto sameRowCfg = cfg;
	sameRowCfg.targetRowSpan = 0;
	CHECK(!TombRaiserSideTable::SelectTargetCell(tb.board, 0, 7, 1, 0, sameRowCfg).Valid());
	const auto spill = TombRaiserSideTable::SelectTargetCell(tb.board, 0, 7, 1, 0, cfg);
	CHECK(spill.Valid() && spill.row == 1);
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
	CHECK(!TombRaiserSideTable::SelectTargetCell(tb.board, 4, 8, 2, 0, cfg).Valid());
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

	// P1-6: ClearDeathStatus erases side-table entry cleanly.
	TombRaiserSideTable::GetOrCreate(*z);
	CHECK(TombRaiserSideTable::BoardEntryCount(&tb.board) == 1);
	z->ClearDeathStatus();
	CHECK(TombRaiserSideTable::TryGet(*z) == nullptr);
	CHECK(TombRaiserSideTable::BoardEntryCount(&tb.board) == 0);

	// P2-4: centerX > 760.0f (outside col 8 right edge) does NOT register furthestCol.
	Zombie* zEdge = tb.SpawnTombRaiser(1, 8);
	zEdge->mPosX = 770.0f - (zEdge->mZombieRect.mX + zEdge->mZombieRect.mWidth * 0.5f);
	zEdge->mX = static_cast<int>(zEdge->mPosX);
	zEdge->UpdateTombRaiser();
	const auto* edgeSt = TombRaiserSideTable::TryGet(*zEdge);
	CHECK(edgeSt != nullptr && edgeSt->furthestCol == -1 && !edgeSt->casting);

	app.mAugmentTestActive = false;
}

struct ScopedHeadlessFxStubs
{
	LawnApp& app;
	std::vector<ReanimationParams> params;
	ReanimatorTrack tracks[5]{};
	ReanimatorTransform frames[5][2]{};

	explicit ScopedHeadlessFxStubs(LawnApp& theApp)
		: app(theApp), params(static_cast<size_t>(ReanimationType::NUM_REANIMS))
	{
		const char* names[5] = { "anim_walk", "anim_walk2", "anim_idle", "anim_death", "anim_shoot" };
		for (int i = 0; i < 5; ++i)
		{
			tracks[i].mName = names[i];
			tracks[i].mTransforms = { frames[i], 2 };
			for (int j = 0; j < 2; ++j)
				frames[i][j].mFrame = 0.0f;
		}
		const auto nReanims = static_cast<size_t>(ReanimationType::NUM_REANIMS);
		gReanimatorDefCount = static_cast<unsigned int>(nReanims);
		gReanimatorDefArray = std::make_unique<ReanimatorDefinition[]>(nReanims);
		for (size_t i = 0; i < nReanims; ++i)
		{
			params[i].mReanimationType = static_cast<ReanimationType>(i);
			params[i].mReanimFileName = "";
			params[i].mReanimParamFlags = 1 << static_cast<int>(ReanimFlags::REANIM_NO_ATLAS);
			gReanimatorDefArray[i].mTracks = { tracks, 5 };
			gReanimatorDefArray[i].mFPS = 12.0f;
			gReanimatorDefArray[i].mReanimAtlas = nullptr;
		}
		gReanimationParamArray = params.data();
		gReanimationParamArraySize = static_cast<unsigned int>(nReanims);

		const auto nParticles = static_cast<int>(ParticleEffect::NUM_PARTICLES);
		gParticleDefCount = nParticles;
		gParticleDefArray = std::make_unique<PvzpParticleDefinition[]>(static_cast<size_t>(nParticles));
		for (int i = 0; i < nParticles; ++i)
		{
			gParticleDefArray[i].mEmitterDefs = nullptr;
			gParticleDefArray[i].mEmitterDefCount = 0;
		}
	}

	~ScopedHeadlessFxStubs()
	{
		if (app.mEffectSystem)
			app.mEffectSystem->EffectSystemFreeAll();
		if (gReanimatorDefArray)
		{
			for (unsigned int i = 0; i < gReanimatorDefCount; ++i)
				gReanimatorDefArray[i].mTracks = { nullptr, 0 };
		}
		gReanimatorDefArray.reset();
		gReanimationParamArray = nullptr;
		gReanimationParamArraySize = 0;
		gReanimatorDefCount = 0;
		gParticleDefArray.reset();
		gParticleDefCount = 0;
	}
};

void TestBlindBoxExclusionAndWireReject(LawnApp& app)
{
	// P0-1 wire contract: ReadRelayBlindBox rejects realKind == ZOMBIE_TOMB_RAISER (36)
	// while accepting valid normal zombies (realKind == 0).
	const int validShellHp = std::max(1, Zombie::BlindBoxShellHealth());
	CHECK(!RelayClient::ParseRelayBlindBoxLineForTest("1 " + std::to_string(validShellHp) + " 0 36 0 0 0 500"));
	CHECK(RelayClient::ParseRelayBlindBoxLineForTest("1 " + std::to_string(validShellHp) + " 0 0 0 0 0 270"));

	// P0-1 Board::AddZombieInRow both overloads skip blind-box wrapping for ZOMBIE_TOMB_RAISER.
	app.mAugmentTestActive = true;
	const auto savedStage = app.mAugmentTest.stage;
	app.mAugmentTest.stage = AugmentTestStage::BlindBox;
	{
		ScopedHeadlessFxStubs fx(app);
		TestBoard tb(app);
		CHECK(tb.board.HasBlindBoxMutator());

		Zombie* z1 = tb.board.AddZombieInRow(ZOMBIE_TOMB_RAISER, 2, 0, false);
		CHECK(z1 != nullptr && z1->mZombieType == ZOMBIE_TOMB_RAISER && !z1->mIsBlindBox);
		CHECK(z1->mBodyHealth == 450 && z1->mBodyMaxHealth == 450);
		ZombieSpawn sp{};
		sp.kind = ZOMBIE_TOMB_RAISER;
		Zombie* z2 = tb.board.AddZombieInRow(sp, 3, 0);
		CHECK(z2 != nullptr && z2->mZombieType == ZOMBIE_TOMB_RAISER && !z2->mIsBlindBox);

		// Control: normal zombie under BlindBox mutator IS wrapped in a blind-box shell.
		Zombie* zNorm = tb.board.AddZombieInRow(ZOMBIE_NORMAL, 1, 0, false);
		CHECK(zNorm != nullptr && zNorm->mIsBlindBox);
	}
	if (app.mEffectSystem)
		app.mEffectSystem->EffectSystemInitialize();
	app.mAugmentTest.stage = savedStage;
	app.mAugmentTestActive = false;
}

void TestScoreModeEndlessAndSandboxWaveInclusion()
{
	auto hasTombRaiserCand = [](const std::vector<ScoreModeRules::EndlessCandidate>& cands) {
		for (const auto& c : cands)
			if (c.spawn.kind == ZOMBIE_TOMB_RAISER) return true;
		return false;
	};
	auto hasTombRaiserSpawn = [](const std::vector<ZombieSpawn>& spawns) {
		for (const auto& s : spawns)
			if (s.kind == ZOMBIE_TOMB_RAISER) return true;
		return false;
	};

	// P0-2: BuildEndlessCandidates includes Tomb Raiser iff enabled & non-water-excluded.
	CHECK(hasTombRaiserCand(ScoreModeRules::BuildEndlessCandidates(0, "", false, 0, true)));
	CHECK(!hasTombRaiserCand(ScoreModeRules::BuildEndlessCandidates(0, "", false, 0, false)));
	CHECK(!hasTombRaiserCand(ScoreModeRules::BuildEndlessCandidates(2, "full_pool", false, 0, true)));
	CHECK(!hasTombRaiserCand(ScoreModeRules::BuildEndlessCandidates(0, "waterway_tracks", false, 0, true)));

	// Stage 1 (P1, stageIndex == 0) must strictly forbid Tomb Raiser across all waves & themes,
	// while Stage 2..4 (P2..P4, stageIndex >= 1) allow Tomb Raiser when enabled.
	for (int wave = 1; wave <= 12; ++wave)
	{
		CHECK(!ScoreModeRules::AllowedSpawn(0, wave, ZOMBIE_TOMB_RAISER));
		for (int stage0 = 1; stage0 <= 3; ++stage0)
			CHECK(ScoreModeRules::AllowedSpawn(stage0, wave, ZOMBIE_TOMB_RAISER));
	}
	for (uint8_t theme : {uint8_t{0}, uint8_t{1}})
	{
		CHECK(!hasTombRaiserCand(ScoreModeRules::BuildStageCandidates(0, "", false, 0, theme, true)));
		for (int stage0 = 1; stage0 <= 3; ++stage0)
		{
			CHECK(hasTombRaiserCand(ScoreModeRules::BuildStageCandidates(0, "", false, stage0, theme, true)));
			CHECK(!hasTombRaiserCand(ScoreModeRules::BuildStageCandidates(0, "", false, stage0, theme, false)));
		}
		for (uint64_t seed = 1; seed <= 40; ++seed)
		{
			auto p1Waves = ScoreModeRules::GenerateStageWaves(0, 0, "", false, seed, theme, true);
			for (const auto& w : p1Waves)
				CHECK(!hasTombRaiserSpawn(w));
			for (int wave = 1; wave <= 8; ++wave)
				CHECK(!hasTombRaiserSpawn(ScoreModeRules::GenerateRushTempZombies(seed, seed, wave, 0, 0, "", false, theme, true)));
		}
	}

	// GenerateStageWaves (P2 & P3), GenerateRushTempZombies, GenerateEndlessBatch forward theHasTombRaiser.
	bool sawStageP2 = false, sawStageP3 = false, sawRush = false, sawEndless = false;
	for (uint64_t seed = 1; seed <= 40 && !(sawStageP2 && sawStageP3 && sawRush && sawEndless); ++seed)
	{
		if (!sawStageP2)
		{
			auto waves = ScoreModeRules::GenerateStageWaves(1, 0, "", false, seed, 1, true);
			for (const auto& w : waves)
				if (hasTombRaiserSpawn(w)) { sawStageP2 = true; break; }
		}
		if (!sawStageP3)
		{
			auto waves = ScoreModeRules::GenerateStageWaves(2, 0, "", false, seed, 1, true);
			for (const auto& w : waves)
				if (hasTombRaiserSpawn(w)) { sawStageP3 = true; break; }
		}
		if (!sawRush)
		{
			auto rush = ScoreModeRules::GenerateRushTempZombies(seed, seed, 6, 1, 0, "", false, 1, true);
			if (hasTombRaiserSpawn(rush)) sawRush = true;
		}
		if (!sawEndless)
		{
			auto batch = ScoreModeRules::GenerateEndlessBatch(seed, static_cast<uint32_t>(seed), 0, "", false, 1, true);
			if (hasTombRaiserSpawn(batch)) sawEndless = true;
		}
	}
	CHECK(sawStageP2 && sawStageP3 && sawRush && sawEndless);

	// Disabled -> strictly never spawned across all 3 generators.
	for (uint64_t seed = 1; seed <= 20; ++seed)
	{
		auto waves = ScoreModeRules::GenerateStageWaves(1, 0, "", false, seed, 1, false);
		for (const auto& w : waves)
			CHECK(!hasTombRaiserSpawn(w));
		CHECK(!hasTombRaiserSpawn(ScoreModeRules::GenerateRushTempZombies(seed, seed, 6, 1, 0, "", false, 1, false)));
		CHECK(!hasTombRaiserSpawn(ScoreModeRules::GenerateEndlessBatch(seed, static_cast<uint32_t>(seed), 0, "", false, 1, false)));
	}
}

void TestGarlicYuckyFaceAndRowChangeCancelCast(LawnApp& app)
{
	app.mAugmentTestActive = true;
	TestBoard tb(app);
	Zombie* z = tb.SpawnTombRaiser(2, 8);
	z->UpdateTombRaiser();
	tb.PlaceCenterAtCol(*z, 6);
	z->UpdateTombRaiser();
	CHECK(TombRaiserSideTable::IsCasting(*z));
	const auto* st = TombRaiserSideTable::TryGet(*z);
	CHECK(st != nullptr && st->castRow == 2);

	// P1-1a: mYuckyFace immediately cancels active cast and blocks further casting.
	z->mYuckyFace = true;
	z->UpdateTombRaiser();
	CHECK(!TombRaiserSideTable::IsCasting(*z));
	CHECK(st->castRow == -1 && st->pendingTargetRow == -1 && st->pendingTargetCol == -1);
	tb.PlaceCenterAtCol(*z, 4);
	z->UpdateTombRaiser();
	CHECK(!TombRaiserSideTable::IsCasting(*z));

	// P1-1b: Recover from yucky face, start cast on row 2, then SetRow(3) cancels cast immediately.
	z->mYuckyFace = false;
	z->UpdateTombRaiser();
	CHECK(TombRaiserSideTable::IsCasting(*z));
	CHECK(st->castRow == 2);
	z->SetRow(3);
	CHECK(!TombRaiserSideTable::IsCasting(*z));
	CHECK(st->castRow == -1 && st->pendingTargetRow == -1 && st->pendingTargetCol == -1);
	CHECK(tb.board.mProjectiles.mSize == 0);

	app.mAugmentTestActive = false;
}

void TestChilledCastTimingSyncedWithSlowRate(LawnApp& app)
{
	app.mAugmentTestActive = true;
	TestBoard tb(app);
	Zombie* z = tb.SpawnTombRaiser(2, 8);
	z->mChilledCounter = 600;
	z->UpdateTombRaiser();
	tb.PlaceCenterAtCol(*z, 6);
	z->UpdateTombRaiser();
	CHECK(TombRaiserSideTable::IsCasting(*z));

	const auto cfg = TombRaiserSideTable::ReadConfig();
	const int normalRelease = TombRaiserSideTable::ReleaseTick(cfg);
	// P1-2: At normal release tick, chilled zombie must NOT have released the bone yet.
	for (int t = 0; t < normalRelease; ++t)
		z->UpdateTombRaiser();
	CHECK(tb.board.mProjectiles.mSize == 0);
	CHECK(TombRaiserSideTable::IsCasting(*z));

	// After ~2x normal release ticks, bone IS released.
	for (int t = normalRelease; t < normalRelease * 2 + 5; ++t)
		z->UpdateTombRaiser();
	CHECK(tb.board.mProjectiles.mSize == 1);

	app.mAugmentTestActive = false;
}

void TestConcurrentTwoTombRaisersDisjointTargetsAndCap(LawnApp& app)
{
	app.mAugmentTestActive = true;
	TestBoard tb(app);

	// P2-1a: Two Tomb Raisers in same row pick disjoint (row, col) targets on the same tick.
	Zombie* z1 = tb.SpawnTombRaiser(2, 8);
	Zombie* z2 = tb.SpawnTombRaiser(2, 8);
	z1->UpdateTombRaiser();
	z2->UpdateTombRaiser();
	tb.PlaceCenterAtCol(*z1, 6);
	tb.PlaceCenterAtCol(*z2, 6);
	z1->UpdateTombRaiser();
	z2->UpdateTombRaiser();
	CHECK(TombRaiserSideTable::IsCasting(*z1) && TombRaiserSideTable::IsCasting(*z2));
	const auto* st1 = TombRaiserSideTable::TryGet(*z1);
	const auto* st2 = TombRaiserSideTable::TryGet(*z2);
	CHECK(st1 != nullptr && st2 != nullptr);
	CHECK(st1->pendingTargetRow != st2->pendingTargetRow || st1->pendingTargetCol != st2->pendingTargetCol);

	// P2-1b: With 3 existing tombs in row 0 AND row 1 full (cap = 4 each), only 1 of 2 concurrent Tomb Raisers on row 0 casts.
	for (int c = 1; c <= 3; ++c)
		CHECK(TombRaiserSideTable::ResolveBoneImpact(tb.board, c, 0));
	for (int c = 1; c <= 4; ++c)
		CHECK(TombRaiserSideTable::ResolveBoneImpact(tb.board, c, 1));
	Zombie* r1 = tb.SpawnTombRaiser(0, 8);
	Zombie* r2 = tb.SpawnTombRaiser(0, 8);
	r1->UpdateTombRaiser();
	r2->UpdateTombRaiser();
	tb.PlaceCenterAtCol(*r1, 6);
	tb.PlaceCenterAtCol(*r2, 6);
	r1->UpdateTombRaiser();
	r2->UpdateTombRaiser();
	CHECK(TombRaiserSideTable::IsCasting(*r1));
	CHECK(TombRaiserSideTable::TryGet(*r1)->pendingTargetRow == 0);
	CHECK(!TombRaiserSideTable::IsCasting(*r2));

	// P2-1c: In-flight cross-row bone projectile reserves its (mCobTargetRow, targetCol) & target row cap.
	TombRaiserSideTable::CancelCast(*r1);
	const auto cfg = TombRaiserSideTable::ReadConfig();
	Projectile* bone = tb.board.AddProjectile(0, 0, 0, 0, PROJECTILE_TOMB_RAISER_BONE);
	CHECK(bone != nullptr);
	bone->mRow = 0;
	bone->mCobTargetRow = 0;
	bone->mCobTargetX = static_cast<float>(tb.board.GridToPixelX(4, 0) + 40);
	CHECK(!TombRaiserSideTable::SelectTargetCell(tb.board, 0, 7, 999, 0, cfg).Valid());

	app.mAugmentTestActive = false;
}

void TestCrossRowSpreadAndRowSpanZero(LawnApp& app)
{
	app.mAugmentTestActive = true;
	TestBoard tb(app);
	auto cfg = TombRaiserSideTable::ReadConfig();
	CHECK(cfg.targetRowSpan == 1);

	bool hitAbove = false, hitSame = false, hitBelow = false;
	for (uint32_t seq = 0; seq < 64 && !(hitAbove && hitSame && hitBelow); ++seq)
	{
		const auto cell = TombRaiserSideTable::SelectTargetCell(tb.board, 2, 7, 100 + seq, seq, cfg);
		CHECK(cell.Valid() && cell.row >= 1 && cell.row <= 3 && cell.col >= 1 && cell.col <= 6);
		if (cell.row == 1) hitAbove = true;
		if (cell.row == 2) hitSame = true;
		if (cell.row == 3) hitBelow = true;
	}
	CHECK(hitAbove && hitSame && hitBelow);

	// target_row_span = 0 strictly restricts to caster's own row.
	cfg.targetRowSpan = 0;
	for (uint32_t seq = 0; seq < 24; ++seq)
	{
		const auto cell = TombRaiserSideTable::SelectTargetCell(tb.board, 2, 7, 200 + seq, seq, cfg);
		CHECK(cell.Valid() && cell.row == 2);
	}

	app.mAugmentTestActive = false;
}

void TestLiquidPoolForbiddenAndFrozenIceAllowed(LawnApp& app)
{
	app.mAugmentTestActive = true;
	TestBoard tb(app);
	tb.board.mBackground = BackgroundType::BACKGROUND_3_POOL;
	const auto cfg = TombRaiserSideTable::ReadConfig();

	// 1) Liquid pool rows 2-3: strictly forbidden for gravestone spawn & cross-row targeting.
	for (int r = 2; r <= 3; ++r)
	{
		tb.board.mPlantRow[r] = PlantRowType::PLANTROW_POOL;
		for (int c = 0; c < MAX_GRID_SIZE_X; ++c)
			tb.board.mGridSquareType[c][r] = GridSquareType::GRIDSQUARE_POOL;
	}
	CHECK(!TombRaiserSideTable::CanSpawnTombAt(tb.board, 4, 2, cfg.minTargetCol));
	CHECK(!TombRaiserSideTable::CanSpawnTombAt(tb.board, 4, 3, cfg.minTargetCol));
	CHECK(!TombRaiserSideTable::ResolveBoneImpact(tb.board, 4, 2));
	// Caster on land row 1 must NEVER select liquid pool row 2.
	for (uint32_t seq = 0; seq < 32; ++seq)
	{
		const auto cell = TombRaiserSideTable::SelectTargetCell(tb.board, 1, 7, 300 + seq, seq, cfg);
		CHECK(cell.Valid() && cell.row != 2 && cell.row != 3);
	}

	// 2) Frozen pool rows 2-3 (snow weather): GRIDSQUARE_ICE + PLANTROW_NORMAL -> ALLOWED!
	for (int r = 2; r <= 3; ++r)
	{
		tb.board.mPlantRow[r] = PlantRowType::PLANTROW_NORMAL;
		for (int c = 0; c < MAX_GRID_SIZE_X; ++c)
			tb.board.mGridSquareType[c][r] = GridSquareType::GRIDSQUARE_ICE;
	}
	CHECK(TombRaiserSideTable::CanSpawnTombAt(tb.board, 4, 2, cfg.minTargetCol));
	// Fill rows 0 and 1 to cap (4 each) so caster on row 1 MUST target frozen ice row 2.
	for (int r = 0; r <= 1; ++r)
		for (int c = 1; c <= 4; ++c)
			CHECK(TombRaiserSideTable::ResolveBoneImpact(tb.board, c, r));
	const auto iceCell = TombRaiserSideTable::SelectTargetCell(tb.board, 1, 7, 400, 1, cfg);
	CHECK(iceCell.Valid() && iceCell.row == 2 && iceCell.col >= 1 && iceCell.col <= 6);

	// Spawn gravestone on frozen ice tile -> Grave Buster allowed, plant damage destroys it with 0 coins!
	CHECK(TombRaiserSideTable::ResolveBoneImpact(tb.board, iceCell.col, 2));
	GridItem* iceGrave = nullptr;
	for (GridItem* gi : tb.board.mGridItems)
		if (gi && !gi->mDead && gi->mGridX == iceCell.col && gi->mGridY == 2) iceGrave = gi;
	CHECK(iceGrave != nullptr && iceGrave->IsDestructibleGraveStone());
	iceGrave->mGridItemCounter = 100;
	CHECK(iceGrave->IsDestructibleGraveStoneActive());
	CHECK(tb.board.CanPlantAt(iceCell.col, 2, SeedType::SEED_GRAVEBUSTER) == PlantingReason::PLANTING_OK);
	const int coinsBefore = tb.board.mCoins.mSize;
	CHECK(tb.board.DamageDestructibleGridItem(iceGrave, 500, 0U, DamageTag{}, false, false));
	CHECK(iceGrave->mDead);
	CHECK(tb.board.mCoins.mSize == coinsBefore);

	app.mAugmentTestActive = false;
}

void TestCrossRowUmbrellaInterceptAtLandingCell(LawnApp& app)
{
	app.mAugmentTestActive = true;
	TestBoard tb(app);
	Zombie* z = tb.SpawnTombRaiser(2, 7);
	Plant* umbrella = tb.SpawnPlant(SEED_UMBRELLA, 4, 1, 300);
	umbrella->mState = PlantState::STATE_UMBRELLA_TRIGGERED;

	// Launch bone from row 2 targeting row 1 col 5 (inside Umbrella's 3x3 at (4,1)).
	CHECK(tb.board.LaunchTombRaiserBone(z, 5, 1));
	Projectile* bone = nullptr;
	for (Projectile* p : tb.board.mProjectiles)
		if (p && !p->mDead && p->mProjectileType == PROJECTILE_TOMB_RAISER_BONE) bone = p;
	CHECK(bone != nullptr && bone->mCobTargetRow == 1);
	CHECK(bone->mVelY < -0.5f); // flying upward from row 2 to row 1
	const auto cfg = TombRaiserSideTable::ReadConfig();
	for (int t = 0; t < cfg.boneFlightTicks + 2 && !bone->mDead; ++t)
		bone->UpdateTombRaiserBone();
	CHECK(bone->mDead);
	CHECK(TombRaiserSideTable::CountActiveDestructibleTombsOnBoard(tb.board) == 0);
	CHECK(umbrella->mPlantHealth == 290);

	// Bone landing at (1, 1) outside Umbrella (4, 1)'s 3x3 is NOT blocked.
	CHECK(tb.board.LaunchTombRaiserBone(z, 1, 1));
	bone = nullptr;
	for (Projectile* p : tb.board.mProjectiles)
		if (p && !p->mDead && p->mProjectileType == PROJECTILE_TOMB_RAISER_BONE) bone = p;
	CHECK(bone != nullptr);
	for (int t = 0; t < cfg.boneFlightTicks + 2 && !bone->mDead; ++t)
		bone->UpdateTombRaiserBone();
	CHECK(TombRaiserSideTable::CountActiveDestructibleTombsInRow(tb.board, 1) == 1);
	CHECK(umbrella->mPlantHealth == 290);

	app.mAugmentTestActive = false;
}

void TestEatingAndPreReleaseInterruptPreserveTileProgress(LawnApp& app)
{
	app.mAugmentTestActive = true;
	TestBoard tb(app);
	const auto cfg = TombRaiserSideTable::ReadConfig();
	const int releaseTick = TombRaiserSideTable::ReleaseTick(cfg);
	const int totalTicks = TombRaiserSideTable::TotalCastTicks(cfg);

	// 1) Eating a plant between trigger columns (col 7) does NOT reset furthestCol (8).
	Zombie* z = tb.SpawnTombRaiser(2, 8);
	z->UpdateTombRaiser();
	const auto* st = TombRaiserSideTable::TryGet(*z);
	CHECK(st != nullptr && st->furthestCol == 8);
	tb.PlaceCenterAtCol(*z, 7);
	z->mIsEating = true;
	for (int t = 0; t < 20; ++t)
		z->UpdateTombRaiser();
	CHECK(st->furthestCol == 8 && !TombRaiserSideTable::IsCasting(*z));
	z->mIsEating = false;

	// 2) Advancing to col 6 starts cast; CheckIfPreyCaught does NOT interrupt an in-progress throw.
	tb.PlaceCenterAtCol(*z, 6);
	z->UpdateTombRaiser();
	CHECK(TombRaiserSideTable::IsCasting(*z));
	CHECK(st->castTriggerCol == 6 && st->furthestCol == 8);
	Plant* nut = tb.SpawnPlant(SEED_WALLNUT, 6, 2, 4000);
	constexpr int kEatCadenceTicks = 4;
	z->mZombieAge = kEatCadenceTicks; // align with chew cadence
	z->CheckIfPreyCaught();
	CHECK(!z->mIsEating && TombRaiserSideTable::IsCasting(*z));
	for (int t = 0; t < totalTicks; ++t)
		z->UpdateTombRaiser();
	CHECK(!TombRaiserSideTable::IsCasting(*z));
	CHECK(st->furthestCol == 6 && st->throwsUsed == 1);
	// Once cast completes, CheckIfPreyCaught starts eating the Wall-nut cleanly.
	z->mZombieAge = kEatCadenceTicks * 2;
	z->CheckIfPreyCaught();
	CHECK(z->mIsEating);
	nut->mDead = true;
	z->mIsEating = false;

	// 3) Pre-release interruption (forced mIsEating before ReleaseTick) preserves furthestCol (6)
	//    so once eating finishes, Tomb Raiser immediately throws the owed bone at col 4!
	tb.PlaceCenterAtCol(*z, 4);
	z->UpdateTombRaiser();
	CHECK(TombRaiserSideTable::IsCasting(*z));
	CHECK(st->castTriggerCol == 4 && st->furthestCol == 6);
	for (int t = 0; t < releaseTick / 2; ++t)
		z->UpdateTombRaiser();
	CHECK(!st->boneReleased && st->furthestCol == 6);
	z->mIsEating = true;
	z->UpdateTombRaiser();
	CHECK(!TombRaiserSideTable::IsCasting(*z));
	CHECK(st->furthestCol == 6 && st->throwsUsed == 1);

	// Finish eating at col 4 -> next UpdateTombRaiser immediately re-triggers the owed throw!
	z->mIsEating = false;
	z->UpdateTombRaiser();
	CHECK(TombRaiserSideTable::IsCasting(*z));
	for (int t = 0; t < totalTicks; ++t)
		z->UpdateTombRaiser();
	CHECK(!TombRaiserSideTable::IsCasting(*z));
	CHECK(st->furthestCol == 4 && st->throwsUsed == 2);

	// Knockback backward to col 6 and re-crossing col 4 still does NOT double-trigger!
	tb.PlaceCenterAtCol(*z, 6);
	z->UpdateTombRaiser();
	tb.PlaceCenterAtCol(*z, 4);
	z->UpdateTombRaiser();
	CHECK(!TombRaiserSideTable::IsCasting(*z) && st->throwsUsed == 2);

	app.mAugmentTestActive = false;
}

void TestActiveZamboniIceTrailForbidsTombButFrozenPoolAllows(LawnApp& app)
{
	app.mAugmentTestActive = true;
	TestBoard tb(app);
	const auto cfg = TombRaiserSideTable::ReadConfig();

	// Active Zamboni ice trail on row 2 covering cols >= 4 must forbid Tomb Raiser & Egypt gravestones.
	tb.board.mIceTimer[2] = 3000;
	tb.board.mIceMinX[2] = tb.board.GridToPixelX(4, 2);
	tb.board.mMeltedIceColumns[2] = 0;
	CHECK(tb.board.IsIceAt(5, 2));
	CHECK(!TombRaiserSideTable::CanSpawnTombAt(tb.board, 5, 2, cfg.minTargetCol));
	CHECK(!EgyptGravestoneSystem::CanSpawnAt(tb.board, 5, 2));
	// Col 3 (left of mIceMinX) is not iced -> allowed for Tomb Raiser.
	CHECK(!tb.board.IsIceAt(3, 2));
	CHECK(TombRaiserSideTable::CanSpawnTombAt(tb.board, 3, 2, cfg.minTargetCol));

	// Frozen pool (GRIDSQUARE_ICE without Zamboni mIceTimer) remains allowed for Tomb Raiser.
	tb.board.mPlantRow[3] = PlantRowType::PLANTROW_NORMAL;
	tb.board.mGridSquareType[5][3] = GridSquareType::GRIDSQUARE_ICE;
	tb.board.mIceTimer[3] = 0;
	CHECK(!tb.board.IsIceAt(5, 3));
	CHECK(TombRaiserSideTable::CanSpawnTombAt(tb.board, 5, 3, cfg.minTargetCol));

	// A-12: StartThrownZombie cancels active Tomb Raiser cast cleanly.
	Zombie* tr = tb.SpawnTombRaiser(1, 8);
	tr->UpdateTombRaiser();
	tb.PlaceCenterAtCol(*tr, 6);
	tr->UpdateTombRaiser();
	CHECK(TombRaiserSideTable::IsCasting(*tr));
	tr->StartThrownZombie(tr->mPosX - 20.0f, 88.0f, 0.0f, 0.0f);
	CHECK(!TombRaiserSideTable::IsCasting(*tr));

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

	TestTwoTileTriggerAndKnockbackNoRepeat(*app);
	std::puts("TestTwoTileTriggerAndKnockbackNoRepeat passed");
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
	TestBlindBoxExclusionAndWireReject(*app);
	std::puts("TestBlindBoxExclusionAndWireReject passed");
	TestScoreModeEndlessAndSandboxWaveInclusion();
	std::puts("TestScoreModeEndlessAndSandboxWaveInclusion passed");
	TestGarlicYuckyFaceAndRowChangeCancelCast(*app);
	std::puts("TestGarlicYuckyFaceAndRowChangeCancelCast passed");
	TestChilledCastTimingSyncedWithSlowRate(*app);
	std::puts("TestChilledCastTimingSyncedWithSlowRate passed");
	TestConcurrentTwoTombRaisersDisjointTargetsAndCap(*app);
	std::puts("TestConcurrentTwoTombRaisersDisjointTargetsAndCap passed");
	TestCrossRowSpreadAndRowSpanZero(*app);
	std::puts("TestCrossRowSpreadAndRowSpanZero passed");
	TestLiquidPoolForbiddenAndFrozenIceAllowed(*app);
	std::puts("TestLiquidPoolForbiddenAndFrozenIceAllowed passed");
	TestCrossRowUmbrellaInterceptAtLandingCell(*app);
	std::puts("TestCrossRowUmbrellaInterceptAtLandingCell passed");
	TestEatingAndPreReleaseInterruptPreserveTileProgress(*app);
	std::puts("TestEatingAndPreReleaseInterruptPreserveTileProgress passed");
	TestActiveZamboniIceTrailForbidsTombButFrozenPoolAllows(*app);
	std::puts("TestActiveZamboniIceTrailForbidsTombButFrozenPoolAllows passed");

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
