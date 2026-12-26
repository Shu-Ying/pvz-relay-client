// Standalone Windows Release regression tests for Enemy Hex Refactor Batch 2:
// - 9-entity sizeof + offsetof(GridItem, mVaseZombieSpawn) == 240
// - GRIDITEM_GROUND_ARMOR 2+1 cap, Chebyshev search avoiding plants/pool, planting block,
//   non-expiring & non-wave-blocking, pool sinking vs frozen pool land drop
// - Caliber-A armor HP + Global DR + Explosion Resist on ground armor, projectile/bloomerang/
//   fume+gloom(no spikeweed)/ash(no enemy jack)/magnet-shroom interaction, low-priority straight
//   shooter cleanup & ignored plants
// - Whitelist pickup, Score conservation (mInitialScoreValueBp lock), 3s +20% walk-capped speed,
//   3s 25% heal (halved on burn/poison), secondhand anti-recursion
// - Easter Egg 1 (1% drop without ArmorRelay) & Easter Egg 2 (Imp air 1% pickup, 0 on Blover/Umbrella)
// - Imp Cone/Pail/Football damage/drop/magnet safety & classic plain layered armor tracks
#include "Lawn/Board.h"
#include "Lawn/Challenge.h"
#include "Lawn/Plant.h"
#include "Lawn/System/ActiveGameConfig.h"
#include "Lawn/System/Music.h"
#include "Lawn/System/PlayerInfo.h"
#include "Lawn/System/SaveGame.h"
#include "Lawn/Zombie.h"
#include "Lawn/Projectile.h"
#include "Lawn/Coin.h"
#include "Lawn/GridItem.h"
#include "Lawn/LawnMower.h"
#include "PvzpLib/Reanimator.h"
#include "Lawn/System/AugmentTest.h"
#include "Lawn/System/EnemyHex.h"
#include "Lawn/System/PuppeteerSideTable.h"
#include "Lawn/System/RelayPerks.h"
#include "Lawn/System/ScoreModeRules.h"
#include "LawnApp.h"
#include "Resources.h"
#include "graphics/Image.h"
#include "PvzpLib/Attachment.h"
#include "PvzpLib/Trail.h"
#include "PvzpLib/PvzpParticle.h"
#include "PvzpLib/EffectSystem.h"
#include "zlib.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "failed at line %d: %s\n", __LINE__, #x); std::abort(); } } while (false)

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

namespace
{

struct TestBoard
{
	Board board;
	explicit TestBoard(LawnApp& app, BackgroundType bg = BackgroundType::BACKGROUND_1_DAY) : board(&app)
	{
		app.mBoard = &board;
		app.mMuteSoundsForCutscene = true;
		if (board.mChallenge)
			board.mChallenge->mBoard = &board;
		board.mBackground = bg;
		board.mLevel = 1;
		board.mCurrentWave = board.mNumWaves = board.mSunMoney = 0;
		std::fill_n(board.mIceTimer, MAX_GRID_SIZE_Y, 0);
		for (int c = 0; c < MAX_GRID_SIZE_X; ++c)
		{
			for (int r = 0; r < MAX_GRID_SIZE_Y; ++r)
			{
				const bool poolRow = (bg == BackgroundType::BACKGROUND_3_POOL || bg == BackgroundType::BACKGROUND_4_FOG) && (r == 2 || r == 3);
				board.mGridSquareType[c][r] = poolRow ? GridSquareType::GRIDSQUARE_POOL : GridSquareType::GRIDSQUARE_GRASS;
			}
		}
		for (int r = 0; r < MAX_GRID_SIZE_Y; ++r)
		{
			const bool poolRow = (bg == BackgroundType::BACKGROUND_3_POOL || bg == BackgroundType::BACKGROUND_4_FOG) && (r == 2 || r == 3);
			board.mPlantRow[r] = poolRow ? PlantRowType::PLANTROW_POOL : PlantRowType::PLANTROW_NORMAL;
		}
	}
	~TestBoard() { board.mApp->mBoard = nullptr; }

	Zombie& AddZombie(ZombieType type, int row, int col, int hp = 270)
	{
		auto& z = *board.mZombies.DataArrayAlloc();
		z.mBoard = &board;
		z.mApp = board.mApp;
		z.mZombieType = type;
		z.mZombiePhase = ZombiePhase::PHASE_ZOMBIE_NORMAL;
		z.mZombieHeight = ZombieHeight::HEIGHT_ZOMBIE_NORMAL;
		z.mRow = row;
		z.mPosX = static_cast<float>(board.GridToPixelX(col, row) - 10);
		z.mPosY = static_cast<float>(board.GridToPixelY(col, row) - 20);
		z.mX = static_cast<int>(z.mPosX);
		z.mY = static_cast<int>(z.mPosY);
		z.mWidth = 100;
		z.mHeight = 115;
		z.mZombieRect = Rect(36, 0, 42, 115);
		z.mHasHead = true;
		z.mDead = false;
		z.mMindControlled = false;
		z.mIsBlindBox = false;
		z.mFromWave = 0;
		z.mDroppedLoot = false;
		z.mBlowingAway = false;
		z.mInPool = false;
		z.mPlayingSong = false;
		z.mIsEating = false;
		z.mOnHighGround = false;
		z.mFlatTires = false;
		z.mHitUmbrella = false;
		z.mYuckyFace = false;
		z.mHelmType = HELMTYPE_NONE;
		z.mHelmHealth = 0;
		z.mHelmMaxHealth = 0;
		z.mShieldType = SHIELDTYPE_NONE;
		z.mShieldHealth = 0;
		z.mShieldMaxHealth = 0;
		z.mBodyReanimID = REANIMATIONID_NULL;
		z.mMoweredReanimID = REANIMATIONID_NULL;
		z.mAttachmentID = ATTACHMENTID_NULL;
		z.mChilledCounter = 0;
		z.mButteredCounter = 0;
		z.mIceTrapCounter = 0;
		z.mPhaseCounter = 0;
		z.mZombieAge = 0;
		z.mAltitude = 0.0f;
		z.mBodyHealth = z.mBodyMaxHealth = hp;
		z.mVelX = 0.25f;
		z.mFrame = 1;
		return z;
	}

	Plant& AddPlant(SeedType seed, int row, int col)
	{
		auto& p = *board.mPlants.DataArrayAlloc();
		p.mBoard = &board;
		p.mApp = board.mApp;
		p.mSeedType = seed;
		p.mImitaterType = SEED_NONE;
		p.mRow = row;
		p.mPlantCol = col;
		p.mX = board.GridToPixelX(col, row);
		p.mY = board.GridToPixelY(col, row);
		p.mWidth = 80;
		p.mHeight = 80;
		p.mPlantHealth = p.mPlantMaxHealth = 300;
		p.mDead = false;
		p.mSquished = false;
		p.mIsOnBoard = true;
		p.mIsAsleep = false;
		p.mOnBungeeState = PlantOnBungeeState::NOT_ON_BUNGEE;
		p.mState = PlantState::STATE_NOTREADY;
		p.mBodyReanimID = REANIMATIONID_NULL;
		p.mHeadReanimID = REANIMATIONID_NULL;
		p.mHeadReanimID2 = REANIMATIONID_NULL;
		p.mHeadReanimID3 = REANIMATIONID_NULL;
		p.mBlinkReanimID = REANIMATIONID_NULL;
		p.mLightReanimID = REANIMATIONID_NULL;
		p.mSleepingReanimID = REANIMATIONID_NULL;
		p.mLaunchCounter = 0;
		p.mDoSpecialCountdown = 0;
		p.mDisappearCountdown = 0;
		return p;
	}
};

void TestGridItemCapacitySearchPlantingAndPoolSinking(LawnApp& app)
{
	app.mAugmentTestActive = true;
	app.mAugmentTest.enemyHexes.fill(false);
	app.mAugmentTest.personalCorruptionTiers.fill(0);
	app.mAugmentTest.enemyHexes[size_t(EnemyHex::ArmorRelay)] = true;

	// 1. Land drop, 2+1 cap, Chebyshev search avoiding plants, planting block & restore, non-expiring.
	{
		TestBoard tb(app, BackgroundType::BACKGROUND_1_DAY);
		tb.AddPlant(SEED_PEASHOOTER, 2, 4); // Occupies (4,2)

		// Place 2 helms + 1 shield at (4,2) -> skips occupied (4,2) and lands at (5,2)!
		CHECK(tb.board.PlaceGroundArmorPiece(4, 2, HELMTYPE_TRAFFIC_CONE, SHIELDTYPE_NONE, 420));
		CHECK(tb.board.PlaceGroundArmorPiece(4, 2, HELMTYPE_PAIL, SHIELDTYPE_NONE, 1300));
		CHECK(tb.board.PlaceGroundArmorPiece(4, 2, HELMTYPE_NONE, SHIELDTYPE_DOOR, 1300));
		CHECK(tb.board.GetActiveGroundArmorAt(4, 2) == nullptr);
		GridItem* g = tb.board.GetActiveGroundArmorAt(5, 2);
		CHECK(g != nullptr && g->GroundArmorHelmCount() == 2 && g->mGroundArmor.mShieldType == SHIELDTYPE_DOOR);

		// Planting is blocked on (5,2) while ground armor is active.
		CHECK(tb.board.CanPlantAt(5, 2, SEED_PEASHOOTER) == PlantingReason::PLANTING_NOT_HERE);

		// 3rd helm overflows to next legal neighbor (3,2).
		CHECK(tb.board.PlaceGroundArmorPiece(4, 2, HELMTYPE_FOOTBALL, SHIELDTYPE_NONE, 1700));
		GridItem* g2 = tb.board.GetActiveGroundArmorAt(3, 2);
		CHECK(g2 != nullptr && g2->GroundArmorHelmCount() == 1 && g2->mGroundArmor.mHelmType[0] == HELMTYPE_FOOTBALL);

		// Non-expiring: 5000 ticks of Update() never removes active ground armor, and mZombies is empty (no wave block).
		for (int t = 0; t < 5000; ++t)
			g->UpdateGroundArmor();
		CHECK(!g->mDead && g->IsGroundArmorActive());
		CHECK(tb.board.mZombies.mSize == 0);

		// Clearing all slots destroys GridItem and restores planting on (5,2).
		g->mGroundArmor.mHelmHp[0] = g->mGroundArmor.mHelmHp[1] = g->mGroundArmor.mShieldHp = 0;
		g->UpdateGroundArmor();
		CHECK(g->mDead);
		CHECK(tb.board.GetActiveGroundArmorAt(5, 2) == nullptr);
		CHECK(tb.board.CanPlantAt(5, 2, SEED_PEASHOOTER) == PlantingReason::PLANTING_OK);
	}

	// 2. Pool death triggers sinking animation (not interactive, does not block planting), dies after 60 ticks.
	{
		TestBoard tb(app, BackgroundType::BACKGROUND_3_POOL);
		auto& z = tb.AddZombie(ZOMBIE_DUCKY_TUBE, 2, 4, 270);
		z.mInPool = true;
		z.mHelmType = HELMTYPE_PAIL;
		z.mHelmHealth = z.mHelmMaxHealth = 1300;
		z.TryDropGroundArmorOnDeath();

		CHECK(tb.board.GetActiveGroundArmorAt(4, 2) == nullptr);
		GridItem* sinking = nullptr;
		for (GridItem* it : tb.board.mGridItems)
			if (!it->mDead && it->mGridItemType == GRIDITEM_GROUND_ARMOR && it->mGroundArmor.mIsSinking)
				sinking = it;
		CHECK(sinking != nullptr);
		CHECK(!sinking->IsGroundArmorActive());
		for (int t = 0; t < GridItem::GroundArmorSinkDurationTicks; ++t)
			sinking->UpdateGroundArmor();
		CHECK(sinking->mDead);

		// Frozen pool (mGridSquareType == GRIDSQUARE_ICE -> IsPoolSquare == false) drops normally on land.
		tb.board.mGridSquareType[4][2] = GridSquareType::GRIDSQUARE_ICE;
		CHECK(!tb.board.IsPoolSquare(4, 2));
		auto& z2 = tb.AddZombie(ZOMBIE_NORMAL, 2, 4, 270);
		z2.mHelmType = HELMTYPE_TRAFFIC_CONE;
		z2.mHelmHealth = z2.mHelmMaxHealth = 420;
		z2.TryDropGroundArmorOnDeath();
		CHECK(tb.board.GetActiveGroundArmorAt(4, 2) != nullptr);
	}

	app.mAugmentTestActive = false;
}

void TestGroundArmorDamageTargetingProjectilesAndMagnet(LawnApp& app)
{
	app.mAugmentTestActive = true;
	app.mAugmentTest.enemyHexes.fill(false);
	app.mAugmentTest.personalCorruptionTiers.fill(0);
	app.mAugmentTest.pickedMultiplicativeBp[0] = {1500, 1500}; // Global DR = 2500 bp (25%)
	app.mAugmentTest.pickedMultiplicativeBp[1] = {3500, 3500}; // Expl Resist = 5500 bp (55%)

	TestBoard tb(app, BackgroundType::BACKGROUND_1_DAY);

	// 1. Caliber-A armor scaling (ReinforcedPlating +25% once, never double-counted).
	app.mAugmentTest.enemyHexes[size_t(EnemyHex::ReinforcedPlating)] = true;
	CHECK(tb.board.ScaledGroundArmorMaxHealth(420) == 525); // 420 * 1.25 = 525 (NOT 420 * 1.50 = 630!)

	// 2. Ground armor damage: straight (shield->outer->inner), bypass (outer->inner), explosion (both + ExplResist*GlobalDR).
	CHECK(tb.board.PlaceGroundArmorPiece(5, 2, HELMTYPE_TRAFFIC_CONE, SHIELDTYPE_NONE, 400));
	CHECK(tb.board.PlaceGroundArmorPiece(5, 2, HELMTYPE_PAIL, SHIELDTYPE_NONE, 1000));
	CHECK(tb.board.PlaceGroundArmorPiece(5, 2, HELMTYPE_NONE, SHIELDTYPE_DOOR, 1000));
	GridItem* g = tb.board.GetActiveGroundArmorAt(5, 2);
	CHECK(g != nullptr);

	// Straight shot 100 -> Global DR 25% -> 75 on shield (1000 -> 925).
	CHECK(tb.board.DamageGroundArmor(g, 100, 0U, DamageTag::Normal, false, false));
	CHECK(g->mGroundArmor.mShieldHp == 925 && g->mGroundArmor.mHelmHp[1] == 1000);

	// Bypass shot 200 -> Global DR 25% -> 150 on outer helm (1000 -> 850), shield untouched (925).
	CHECK(tb.board.DamageGroundArmor(g, 200, 1U << DAMAGE_BYPASSES_SHIELD, DamageTag::Normal, true, false));
	CHECK(g->mGroundArmor.mShieldHp == 925 && g->mGroundArmor.mHelmHp[1] == 850);

	// Explosion 1800 -> ExplResist 55% * GlobalDR 25% -> 607 on ALL 3 pieces (Door 925->318, Pail 850->243, Cone 400->0).
	CHECK(tb.board.DamageGroundArmor(g, 1800, 1U << DAMAGE_EXPLOSION, DamageTag::Explosive, false, true));
	CHECK(g->mGroundArmor.mShieldHp == 318 && g->mGroundArmor.mHelmHp[0] == 243 && g->mGroundArmor.mHelmHp[1] == 0);

	// Enemy Jack-in-the-Box (theSource == SEED_NONE) in KillAllZombiesInRadius must NOT damage ground armor!
	tb.board.KillAllZombiesInRadius(2, tb.board.GridToPixelX(5, 2) + 40, tb.board.GridToPixelY(5, 2) + 50,
		115, 1, true, 255, 1800, SEED_NONE);
	CHECK(g->mGroundArmor.mShieldHp == 318 && g->mGroundArmor.mHelmHp[0] == 243);

	// Restore Cone onto tile (5,2) for piercing/fume/magnet checks below: [Cone(400), Pail(243), Door(318)].
	// Note: NormalizeGroundArmorHelms shifted Pail into slot 0, so adding Cone puts Cone in slot 1 (outer).
	// Re-create clean stack [Cone(400), Pail(500), Door(318)] so Pail is outer (slot 1).
	g->mGroundArmor.mHelmType[0] = HELMTYPE_TRAFFIC_CONE;
	g->mGroundArmor.mHelmHp[0] = g->mGroundArmor.mHelmMaxHp[0] = 400;
	g->mGroundArmor.mHelmType[1] = HELMTYPE_PAIL;
	g->mGroundArmor.mHelmHp[1] = g->mGroundArmor.mHelmMaxHp[1] = 500;

	// 3. Targeting: straight shooters & lobbers target ground armor when no zombie in range; chomper/squash/potato/spikeweed ignore it.
	auto& pea = tb.AddPlant(SEED_PEASHOOTER, 2, 1);
	auto& cabbage = tb.AddPlant(SEED_CABBAGEPULT, 2, 0);
	auto& chomper = tb.AddPlant(SEED_CHOMPER, 2, 4);
	auto& squash = tb.AddPlant(SEED_SQUASH, 2, 4);
	CHECK(pea.FindTargetGroundArmor(2, PlantWeapon::WEAPON_PRIMARY) == g);
	CHECK(cabbage.FindTargetGroundArmor(2, PlantWeapon::WEAPON_PRIMARY) == g);
	CHECK(chomper.FindTargetGroundArmor(2, PlantWeapon::WEAPON_PRIMARY) == nullptr);
	CHECK(squash.FindTargetGroundArmor(2, PlantWeapon::WEAPON_PRIMARY) == nullptr);

	// Add a zombie in row 2 -> both straight shooter and lobber yield to zombie (FindTargetGroundArmor returns nullptr).
	auto& zInRow = tb.AddZombie(ZOMBIE_NORMAL, 2, 7);
	CHECK(pea.FindTargetGroundArmor(2, PlantWeapon::WEAPON_PRIMARY) == nullptr);
	CHECK(cabbage.FindTargetGroundArmor(2, PlantWeapon::WEAPON_PRIMARY) == nullptr);
	zInRow.mDead = true;
	CHECK(pea.FindTargetGroundArmor(2, PlantWeapon::WEAPON_PRIMARY) == g);
	CHECK(cabbage.FindTargetGroundArmor(2, PlantWeapon::WEAPON_PRIMARY) == g);

	// 4. Piercing projectile dedup: hits col 5 once, does NOT hit col 5 a second time on same column.
	auto& shot = *tb.board.mProjectiles.DataArrayAlloc();
	shot.mBoard = &tb.board;
	shot.mApp = &app;
	shot.mDead = false;
	shot.mMotionType = ProjectileMotion::MOTION_STRAIGHT;
	shot.mProjectileType = ProjectileType::PROJECTILE_SPIKE;
	shot.mSourcePlant = SEED_CACTUS;
	shot.mRow = 2;
	shot.mPosX = static_cast<float>(tb.board.GridToPixelX(5, 2) + 20);
	shot.mPosY = static_cast<float>(tb.board.GridToPixelY(5, 2) + 35);
	shot.mX = static_cast<int>(shot.mPosX);
	shot.mY = static_cast<int>(shot.mPosY);
	shot.mShadowY = shot.mPosY + 40.0f;
	shot.mPosZ = 0.0f;
	shot.mVelX = 3.33f;
	shot.mVelY = 0.0f;
	shot.mVelZ = 0.0f;
	shot.mWidth = 40;
	shot.mHeight = 40;
	shot.mProjectileAge = 0;
	shot.mOnHighGround = false;
	shot.mHitTorchwoodGridX = -1;
	shot.mAttachmentID = ATTACHMENTID_NULL;
	shot.mDamageRangeFlags = 127;
	shot.mIsBigPea = false;
	shot.remainingPierces = 2;
	shot.mGroundArmorHitCols = 0;
	const int outerBefore1 = g->mGroundArmor.mHelmHp[1];
	const int shieldBefore = g->mGroundArmor.mShieldHp;
	shot.CheckForCollision();
	const int outerAfter1 = g->mGroundArmor.mHelmHp[1];
	CHECK(!shot.mDead && outerAfter1 < outerBefore1 && g->mGroundArmor.mShieldHp == shieldBefore &&
		(shot.mGroundArmorHitCols & (1u << 5)) != 0);
	shot.CheckForCollision();
	CHECK(g->mGroundArmor.mHelmHp[1] == outerAfter1); // Deduped!

	// 5. Fume-shroom / Gloom-shroom hit ALL pieces on the ground armor tile simultaneously, while Spikeweed/Spikerock do NOT!
	{
		auto& fume = tb.AddPlant(SEED_FUMESHROOM, 2, 3);
		auto& spike = tb.AddPlant(SEED_SPIKEWEED, 2, 5);
		const int innerBefore = g->mGroundArmor.mHelmHp[0];
		const int outerBefore = g->mGroundArmor.mHelmHp[1];
		const int shieldBeforeFume = g->mGroundArmor.mShieldHp;
		spike.DoRowAreaDamage(100, 0U);
		CHECK(g->mGroundArmor.mHelmHp[0] == innerBefore && g->mGroundArmor.mHelmHp[1] == outerBefore &&
			g->mGroundArmor.mShieldHp == shieldBeforeFume);
		fume.DoRowAreaDamage(100, 0U);
		CHECK(g->mGroundArmor.mHelmHp[0] < innerBefore && g->mGroundArmor.mHelmHp[1] < outerBefore &&
			g->mGroundArmor.mShieldHp < shieldBeforeFume);
	}

	// 6. Magnet-shroom Stage 2 pulls metal in strict order: Door -> outer Pail -> skips non-metal Cone!
	MagnetItemType pulled = MagnetItemType::MAGNET_ITEM_NONE;
	CHECK(g->HasGroundArmorMetal());
	CHECK(g->PopGroundArmorMetal(pulled) && pulled >= MagnetItemType::MAGNET_ITEM_DOOR_1 && pulled <= MagnetItemType::MAGNET_ITEM_DOOR_3);
	CHECK(g->HasGroundArmorMetal());
	CHECK(g->PopGroundArmorMetal(pulled) && pulled >= MagnetItemType::MAGNET_ITEM_PAIL_1 && pulled <= MagnetItemType::MAGNET_ITEM_PAIL_3);
	CHECK(!g->HasGroundArmorMetal()); // Only Traffic Cone remains
	CHECK(!g->PopGroundArmorMetal(pulled));

	app.mAugmentTest.pickedMultiplicativeBp[0].clear();
	app.mAugmentTest.pickedMultiplicativeBp[1].clear();
	app.mAugmentTestActive = false;
}

void TestPickupWhitelistScoreLockBuffsAndSecondhand(LawnApp& app)
{
	app.mAugmentTestActive = true;
	app.mAugmentTest.enemyHexes.fill(false);
	app.mAugmentTest.personalCorruptionTiers.fill(0);
	app.mAugmentTest.enemyHexes[size_t(EnemyHex::ArmorRelay)] = true;

	TestBoard tb(app, BackgroundType::BACKGROUND_3_POOL);

	// 1. Gargantuar, Zomboni, and Puppeteer boss side-table entries are strictly blocked from pickup.
	CHECK(tb.board.PlaceGroundArmorPiece(4, 1, HELMTYPE_PAIL, SHIELDTYPE_NONE, 1300));
	CHECK(tb.board.PlaceGroundArmorPiece(4, 1, HELMTYPE_TRAFFIC_CONE, SHIELDTYPE_NONE, 420));
	CHECK(tb.board.PlaceGroundArmorPiece(4, 1, HELMTYPE_NONE, SHIELDTYPE_DOOR, 1300));
	for (ZombieType blocked : {ZOMBIE_GARGANTUAR, ZOMBIE_ZAMBONI})
	{
		auto& zb = tb.AddZombie(blocked, 1, 4, 3000);
		zb.TryPickupGroundArmor();
		CHECK(zb.mHelmType == HELMTYPE_NONE && zb.mShieldType == SHIELDTYPE_NONE);
	}
	{
		auto& zProto = tb.AddZombie(ZOMBIE_NORMAL, 1, 4, 270);
		PuppeteerSideTable::GetOrCreate(zProto).boss = 1;
		zProto.TryPickupGroundArmor();
		CHECK(zProto.mHelmType == HELMTYPE_NONE && zProto.mShieldType == SHIELDTYPE_NONE);
	}

	// 2. Normal zombie picks up 2 helms + 1 shield, locks ScoreModeValueBp, marks secondhand (0x7), triggers 3s buff.
	{
		auto& zn = tb.AddZombie(ZOMBIE_NORMAL, 1, 4, 1000);
		zn.mBodyHealth = 500;
		const int scoreBefore = zn.ScoreModeValueBp();
		zn.TryPickupGroundArmor();
		CHECK(zn.mHelmType != HELMTYPE_NONE && zn.mExtraHelmType != HELMTYPE_NONE && zn.mShieldType == SHIELDTYPE_DOOR);
		CHECK(zn.mSecondhandArmorMask == 0x07u);
		CHECK(zn.ScoreModeValueBp() == scoreBefore); // Score conservation locked!
		CHECK(zn.mArmorPickupSpeedTicks == 300 && zn.mArmorPickupHealTicks == 300);
		CHECK(tb.board.GetActiveGroundArmorAt(4, 1) == nullptr); // Emptied & died

		// 3s heal ticks -> +25% of 1000 = +250 HP (500 -> 750).
		for (int t = 0; t < 300; ++t)
			zn.UpdateEnemyHexes();
		CHECK(zn.mBodyHealth == 750 && zn.mArmorPickupHealTicks == 0 && zn.mArmorPickupSpeedTicks == 0);

		// Burn/Poison halves heal: +125 HP over 300 ticks (500 -> 625).
		zn.mBodyHealth = 500;
		zn.mElement.state = ElementState::Active;
		zn.mElement.type = ElementType::Fire;
		zn.ApplyArmorPickupBuff();
		for (int t = 0; t < 300; ++t)
			zn.UpdateEnemyHexes();
		CHECK(zn.mBodyHealth == 625);

		// Secondhand anti-recursion: dying with secondhand armor (mask 0x7) drops NOTHING!
		zn.TryDropGroundArmorOnDeath();
		CHECK(tb.board.GetActiveGroundArmorAt(4, 1) == nullptr);

		// 3s +20% walk speed in UpdateZombieWalking (respects 2.2x hard cap).
		zn.mVelX = 1.0f;
		zn.mFrame = 1;
		zn.mArmorPickupSpeedTicks = 0;
		const float x0 = zn.mPosX;
		zn.UpdateZombieWalking();
		const float stepBase = x0 - zn.mPosX;
		zn.mArmorPickupSpeedTicks = 300;
		const float x1 = zn.mPosX;
		zn.UpdateZombieWalking();
		const float stepBuffed = x1 - zn.mPosX;
		CHECK(stepBase > 0.0f && stepBuffed > stepBase * 1.15f && stepBuffed <= stepBase * 1.25f);
	}

	// 3. Imp picks up at most 1 helm (no shield); full-slot Imp skips ground armor.
	{
		CHECK(tb.board.PlaceGroundArmorPiece(5, 1, HELMTYPE_FOOTBALL, SHIELDTYPE_NONE, 1700));
		CHECK(tb.board.PlaceGroundArmorPiece(5, 1, HELMTYPE_PAIL, SHIELDTYPE_NONE, 1300));
		CHECK(tb.board.PlaceGroundArmorPiece(5, 1, HELMTYPE_NONE, SHIELDTYPE_DOOR, 1300));
		auto& imp = tb.AddZombie(ZOMBIE_IMP, 1, 5, 270);
		imp.TryPickupGroundArmor();
		CHECK(imp.mHelmType == HELMTYPE_PAIL && imp.mExtraHelmType == HELMTYPE_NONE && imp.mShieldType == SHIELDTYPE_NONE);
		CHECK(imp.mSecondhandArmorMask == 0x01u);
		// Second call does not pick up a 2nd helm.
		imp.TryPickupGroundArmor();
		CHECK(imp.mExtraHelmType == HELMTYPE_NONE);
		// Imp helm visual works for Cone, Pail, and Football, and DropHelm/TakeHelmDamage are safe.
		for (HelmType ht : {HELMTYPE_TRAFFIC_CONE, HELMTYPE_PAIL, HELMTYPE_FOOTBALL})
		{
			imp.mHelmType = ht;
			imp.mHelmHealth = imp.mHelmMaxHealth = Zombie::LayeredHelmHealth(ht);
			const auto vis = imp.GetHelmVisual();
			CHECK(vis.headAnchored && vis.inner.type == ht);
			imp.TakeHelmDamage(imp.mHelmMaxHealth / 2, 0U);
			imp.DropHelm(0U);
			CHECK(imp.mHelmType == HELMTYPE_NONE && (imp.mSecondhandArmorMask & 0x01u) == 0);
		}
	}

	// 4. Classic plain zombies use UsesPlainLayeredTracks.
	for (ZombieType pt : {ZOMBIE_NORMAL, ZOMBIE_TRAFFIC_CONE, ZOMBIE_PAIL, ZOMBIE_DOOR, ZOMBIE_DUCKY_TUBE})
		CHECK(Zombie::UsesPlainLayeredTracks(pt));
	CHECK(!Zombie::UsesPlainLayeredTracks(ZOMBIE_IMP) && !Zombie::UsesPlainLayeredTracks(ZOMBIE_GARGANTUAR));

	app.mAugmentTestActive = false;
}

void TestImpAirPickupEggAndBounceGuards(LawnApp& app)
{
	app.mAugmentTestActive = true;
	app.mAugmentTest.enemyHexes.fill(false);

	TestBoard tb(app, BackgroundType::BACKGROUND_1_DAY);
	CHECK(tb.board.PlaceGroundArmorPiece(4, 1, HELMTYPE_FOOTBALL, SHIELDTYPE_NONE, 1700));
	GridItem* g = tb.board.GetActiveGroundArmorAt(4, 1);
	CHECK(g != nullptr);

	// 1. Blover / Umbrella bounce state must NEVER trigger air pickup (0% even across 1000 attempts).
	{
		auto& imp = tb.AddZombie(ZOMBIE_IMP, 1, 4, 270);
		imp.StartThrownZombie(static_cast<float>(tb.board.GridToPixelX(4, 1) - 10), 80.0f, -2.0f, 0.0f);
		imp.mBounceSource = ZombieBounceSource::Blover;
		for (int i = 0; i < 500; ++i)
		{
			imp.mThrowArmorRollState = 0;
			imp.TryImpAirPickupGroundArmor();
		}
		CHECK(imp.mHelmType == HELMTYPE_NONE && imp.mThrowArmorRollState == 0);

		imp.mBounceSource = ZombieBounceSource::Umbrella;
		imp.mHasBeenBounced = true;
		for (int i = 0; i < 500; ++i)
		{
			imp.mThrowArmorRollState = 0;
			imp.TryImpAirPickupGroundArmor();
		}
		CHECK(imp.mHelmType == HELMTYPE_NONE && imp.mThrowArmorRollState == 0);
	}

	// 2. Normal Gargantuar throw: rolls each column at most once (sets col bit), and across many flights picks up at most 1 helm.
	{
		auto& imp = tb.AddZombie(ZOMBIE_IMP, 1, 4, 270);
		imp.StartThrownZombie(static_cast<float>(tb.board.GridToPixelX(4, 1) - 10), 80.0f, -2.0f, 0.0f);
		imp.TryImpAirPickupGroundArmor();
		CHECK((imp.mThrowArmorRollState & (1u << 4)) != 0); // Column 4 marked rolled!
		// Repeated calls on same column 4 do not re-roll.
		const uint16_t stateAfterFirst = imp.mThrowArmorRollState;
		for (int i = 0; i < 500; ++i)
			imp.TryImpAirPickupGroundArmor();
		CHECK(imp.mThrowArmorRollState == stateAfterFirst);
	}

	// 3. Verify 1% air pickup eventually succeeds across repeated fresh flights, locks score + marks secondhand + bit 9,
	//    and grants NO 3s buff without ArmorRelay (grants 300-tick buff WITH ArmorRelay).
	{
		bool picked = false;
		for (int trial = 0; trial < 2000 && !picked; ++trial)
		{
			tb.board.mZombies.DataArrayFreeAll();
			tb.board.mGridItems.DataArrayFreeAll();
			CHECK(tb.board.PlaceGroundArmorPiece(4, 1, HELMTYPE_FOOTBALL, SHIELDTYPE_NONE, 1700));
			auto& imp = tb.AddZombie(ZOMBIE_IMP, 1, 4, 270);
			imp.StartThrownZombie(static_cast<float>(tb.board.GridToPixelX(4, 1) - 10), 80.0f, -2.0f, 0.0f);
			imp.TryImpAirPickupGroundArmor();
			if (imp.mHelmType == HELMTYPE_FOOTBALL)
			{
				CHECK((imp.mSecondhandArmorMask & 0x01u) != 0);
				CHECK((imp.mThrowArmorRollState & (1u << 9)) != 0);
				CHECK(imp.mArmorPickupSpeedTicks == 0 && imp.mArmorPickupHealTicks == 0);
				picked = true;
			}
		}
		CHECK(picked);

		app.mAugmentTest.enemyHexes[size_t(EnemyHex::ArmorRelay)] = true;
		bool pickedRelay = false;
		for (int trial = 0; trial < 2000 && !pickedRelay; ++trial)
		{
			tb.board.mZombies.DataArrayFreeAll();
			tb.board.mGridItems.DataArrayFreeAll();
			CHECK(tb.board.PlaceGroundArmorPiece(4, 1, HELMTYPE_FOOTBALL, SHIELDTYPE_NONE, 1700));
			auto& imp = tb.AddZombie(ZOMBIE_IMP, 1, 4, 270);
			imp.StartThrownZombie(static_cast<float>(tb.board.GridToPixelX(4, 1) - 10), 80.0f, -2.0f, 0.0f);
			imp.TryImpAirPickupGroundArmor();
			if (imp.mHelmType == HELMTYPE_FOOTBALL)
			{
				CHECK(imp.mArmorPickupSpeedTicks == 300 && imp.mArmorPickupHealTicks == 300);
				pickedRelay = true;
			}
		}
		CHECK(pickedRelay);
		app.mAugmentTest.enemyHexes.fill(false);
	}

	// 4. Easter Egg 1: 1% drop without ArmorRelay in Sandbox (0% in solo Adventure).
	{
		bool eggDropped = false;
		for (int trial = 0; trial < 2000 && !eggDropped; ++trial)
		{
			tb.board.mZombies.DataArrayFreeAll();
			tb.board.mGridItems.DataArrayFreeAll();
			auto& z = tb.AddZombie(ZOMBIE_PAIL, 1, 3, 270);
			z.mHelmType = HELMTYPE_PAIL;
			z.mHelmHealth = z.mHelmMaxHealth = 1300;
			z.TryDropGroundArmorOnDeath();
			if (tb.board.GetActiveGroundArmorAt(3, 1) != nullptr)
				eggDropped = true;
		}
		CHECK(eggDropped);

		// Solo Adventure (mAugmentTestActive == false && !IsRelayRoomMatch()): 0 drops.
		app.mAugmentTestActive = false;
		tb.board.mZombies.DataArrayFreeAll();
		tb.board.mGridItems.DataArrayFreeAll();
		for (int trial = 0; trial < 500; ++trial)
		{
			tb.board.mZombies.DataArrayFreeAll();
			auto& z = tb.AddZombie(ZOMBIE_PAIL, 1, 3, 270);
			z.mHelmType = HELMTYPE_PAIL;
			z.mHelmHealth = z.mHelmMaxHealth = 1300;
			z.TryDropGroundArmorOnDeath();
		}
		CHECK(tb.board.GetActiveGroundArmorAt(3, 1) == nullptr);
	}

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
		const char* names[5] = {"anim_walk", "anim_walk2", "anim_idle", "anim_death", "anim_shoot"};
		for (int i = 0; i < 5; ++i)
		{
			tracks[i].mName = names[i];
			tracks[i].mTransforms = {frames[i], 2};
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
			gReanimatorDefArray[i].mTracks = {tracks, 5};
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
				gReanimatorDefArray[i].mTracks = {nullptr, 0};
		}
		gReanimatorDefArray.reset();
		gReanimationParamArray = nullptr;
		gReanimationParamArraySize = 0;
		gReanimatorDefCount = 0;
		gParticleDefArray.reset();
		gParticleDefCount = 0;
	}
};

void TestEndToEndDeathAoeSuppressionAndSandboxSpawn(LawnApp& app)
{
	ScopedHeadlessFxStubs fxStubs(app);
	app.mAugmentTestActive = true;
	app.mAugmentTest.enemyHexes.fill(false);
	app.mAugmentTest.personalCorruptionTiers.fill(0);
	app.mAugmentTest.pickedMultiplicativeBp[0].clear();
	app.mAugmentTest.pickedMultiplicativeBp[1].clear();
	app.mAugmentTest.enemyHexes[size_t(EnemyHex::ArmorRelay)] = true;

	// 1. Fume-shroom shield-bypassing kill of ScreenDoor Zombie (passes through <1/3 HP DropLoot -> mDroppedLoot==true).
	{
		TestBoard tb(app, BackgroundType::BACKGROUND_1_DAY);
		auto& fume = tb.AddPlant(SEED_FUMESHROOM, 2, 3);
		auto& z = tb.AddZombie(ZOMBIE_DOOR, 2, 5, 270);
		z.mShieldType = SHIELDTYPE_DOOR;
		z.mShieldHealth = z.mShieldMaxHealth = 1100;
		fume.DoRowAreaDamage(200, 1U << DamageFlags::DAMAGE_BYPASSES_SHIELD);
		CHECK(!z.mHasHead && z.mDroppedLoot && z.mBodyHealth == 70 && z.mShieldHealth == 1100);
		fume.DoRowAreaDamage(100, 1U << DamageFlags::DAMAGE_BYPASSES_SHIELD);
		GridItem* g = tb.board.GetActiveGroundArmorAt(5, 2);
		CHECK(g != nullptr && g->mGroundArmor.mShieldType == SHIELDTYPE_DOOR &&
			g->mGroundArmor.mShieldHp == 550 && g->mGroundArmor.mShieldMaxHp == 1100);
	}

	// 2. Fire Burn DOT 70/30 kill of Buckethead Zombie (allows decapitation & drops bucket at curHp/2).
	{
		TestBoard tb(app, BackgroundType::BACKGROUND_1_DAY);
		auto& z = tb.AddZombie(ZOMBIE_PAIL, 1, 4, 270);
		z.mHelmType = HELMTYPE_PAIL;
		z.mHelmHealth = z.mHelmMaxHealth = 1100;
		// 700 Fire DOT -> 70% = 490 to bucket (1100 -> 610), 30% = 210 to body (270 -> 60, decapitates!).
		z.ApplyElementDamage(700, SEED_PEASHOOTER, -1, ElementType::Fire);
		CHECK(!z.mHasHead && z.mDroppedLoot && z.mBodyHealth == 60 && z.mHelmHealth == 610);
		// 200 Fire DOT -> 140 to bucket (610 -> 470), 60 to body (60 -> 0, dies & drops bucket at 470/2 = 235!).
		z.ApplyElementDamage(200, SEED_PEASHOOTER, -1, ElementType::Fire);
		GridItem* g = tb.board.GetActiveGroundArmorAt(4, 1);
		CHECK(g != nullptr && g->mGroundArmor.mHelmType[0] == HELMTYPE_PAIL &&
			g->mGroundArmor.mHelmHp[0] == 235 && g->mGroundArmor.mHelmMaxHp[0] == 1100);
	}

	// 3. Cherry Bomb & Jalapeno do not evaporate newly-dropped armor, and protect same-tile stacking.
	{
		// 3a. Pre-existing old Cone (370 HP) destroyed first; newly-killed Buckethead drops Pail at curHp/2 unscathed.
		TestBoard tb(app, BackgroundType::BACKGROUND_1_DAY);
		CHECK(tb.board.PlaceGroundArmorPiece(5, 2, HELMTYPE_TRAFFIC_CONE, SHIELDTYPE_NONE, 370));
		auto& z = tb.AddZombie(ZOMBIE_PAIL, 2, 5, 270);
		z.mHelmType = HELMTYPE_PAIL;
		z.mHelmHealth = z.mHelmMaxHealth = 1100;
		tb.board.KillAllZombiesInRadius(2, tb.board.GridToPixelX(5, 2) + 40, tb.board.GridToPixelY(5, 2) + 50,
			115, 1, true, 127, 1800, SEED_CHERRYBOMB);
		GridItem* g = tb.board.GetActiveGroundArmorAt(5, 2);
		CHECK(g != nullptr && g->GroundArmorHelmCount() == 1 &&
			g->mGroundArmor.mHelmType[0] == HELMTYPE_PAIL &&
			g->mGroundArmor.mHelmHp[0] == 550 && g->mGroundArmor.mHelmMaxHp[0] == 1100);
	}
	{
		// 3b. Pre-existing high-HP Football (2500 HP) takes 1800 -> 700; new Pail stacks on same tile at curHp/2 = 550.
		TestBoard tb(app, BackgroundType::BACKGROUND_1_DAY);
		CHECK(tb.board.PlaceGroundArmorPiece(5, 2, HELMTYPE_FOOTBALL, SHIELDTYPE_NONE, 2500));
		auto& z = tb.AddZombie(ZOMBIE_PAIL, 2, 5, 270);
		z.mHelmType = HELMTYPE_PAIL;
		z.mHelmHealth = z.mHelmMaxHealth = 1100;
		tb.board.KillAllZombiesInRadius(2, tb.board.GridToPixelX(5, 2) + 40, tb.board.GridToPixelY(5, 2) + 50,
			115, 1, true, 127, 1800, SEED_CHERRYBOMB);
		GridItem* g = tb.board.GetActiveGroundArmorAt(5, 2);
		CHECK(g != nullptr && g->GroundArmorHelmCount() == 2 &&
			g->mGroundArmor.mHelmType[0] == HELMTYPE_FOOTBALL && g->mGroundArmor.mHelmHp[0] == 700 &&
			g->mGroundArmor.mHelmType[1] == HELMTYPE_PAIL &&
			g->mGroundArmor.mHelmHp[1] == 550 && g->mGroundArmor.mHelmMaxHp[1] == 1100);
	}
	{
		// 3c. Jalapeno BurnRow kills ScreenDoor Zombie: newly-dropped Door survives at curHp/2 = 550.
		TestBoard tb(app, BackgroundType::BACKGROUND_1_DAY);
		auto& jalapeno = tb.AddPlant(SEED_JALAPENO, 2, 2);
		auto& z = tb.AddZombie(ZOMBIE_DOOR, 2, 6, 270);
		z.mShieldType = SHIELDTYPE_DOOR;
		z.mShieldHealth = z.mShieldMaxHealth = 1100;
		jalapeno.BurnRow(2, false);
		GridItem* g = tb.board.GetActiveGroundArmorAt(6, 2);
		CHECK(g != nullptr && g->mGroundArmor.mShieldType == SHIELDTYPE_DOOR &&
			g->mGroundArmor.mShieldHp == 550 && g->mGroundArmor.mShieldMaxHp == 1100);
	}

	// 4. Chomper swallow, Tangle Kelp drag, LawnMower (pool & land) drop ZERO armor; 1% egg rolls strictly once.
	{
		TestBoard tb(app, BackgroundType::BACKGROUND_3_POOL);
		// 4a. Pool LawnMower (LAWNMOWER_POOL) & Land LawnMower (LAWNMOWER_LAWN)
		auto& mPool = *tb.board.mLawnMowers.DataArrayAlloc();
		mPool.mApp = &app;
		mPool.mBoard = &tb.board;
		mPool.mMowerType = LawnMowerType::LAWNMOWER_POOL;
		mPool.mMowerState = LawnMowerState::MOWER_TRIGGERED;
		mPool.mMowerHeight = MowerHeight::MOWER_HEIGHT_IN_POOL;
		mPool.mRow = 2;
		mPool.mReanimID = REANIMATIONID_NULL;
		auto& zPool = tb.AddZombie(ZOMBIE_DUCKY_TUBE, 2, 4, 270);
		zPool.mInPool = true;
		zPool.mHelmType = HELMTYPE_PAIL;
		zPool.mHelmHealth = zPool.mHelmMaxHealth = 1100;
		mPool.MowZombie(&zPool);
		CHECK(zPool.mDead && tb.board.mGridItems.mSize == 0);

		auto& mLand = *tb.board.mLawnMowers.DataArrayAlloc();
		mLand.mApp = &app;
		mLand.mBoard = &tb.board;
		mLand.mMowerType = LawnMowerType::LAWNMOWER_LAWN;
		mLand.mMowerState = LawnMowerState::MOWER_TRIGGERED;
		mLand.mRow = 1;
		mLand.mReanimID = REANIMATIONID_NULL;
		auto& zLand = tb.AddZombie(ZOMBIE_DOOR, 1, 4, 270);
		zLand.mHelmType = HELMTYPE_PAIL;
		zLand.mHelmHealth = zLand.mHelmMaxHealth = 1100;
		zLand.mExtraHelmType = HELMTYPE_TRAFFIC_CONE;
		zLand.mExtraHelmHealth = 370;
		zLand.mShieldType = SHIELDTYPE_DOOR;
		zLand.mShieldHealth = zLand.mShieldMaxHealth = 1100;
		mLand.MowZombie(&zLand);
		CHECK(tb.board.GetActiveGroundArmorAt(4, 1) == nullptr);

		// 4b. Tangle Kelp drag
		auto& kelp = tb.AddPlant(SEED_TANGLEKELP, 2, 5);
		kelp.mState = PlantState::STATE_TANGLEKELP_GRABBING;
		auto& zKelp = tb.AddZombie(ZOMBIE_DUCKY_TUBE, 2, 5, 270);
		zKelp.mInPool = true;
		zKelp.mHelmType = HELMTYPE_PAIL;
		zKelp.mHelmHealth = zKelp.mHelmMaxHealth = 1100;
		kelp.mTargetZombieID = tb.board.ZombieGetID(&zKelp);
		kelp.mKelpSecondTargetID = ZOMBIEID_NULL;
		kelp.Die();
		CHECK(zKelp.mDead && tb.board.mGridItems.mSize == 0);

		// 4c. Chomper swallow
		auto& chomper = tb.AddPlant(SEED_CHOMPER, 1, 3);
		chomper.mState = PlantState::STATE_CHOMPER_BITING;
		chomper.mStateCountdown = 0;
		auto& zChomp = tb.AddZombie(ZOMBIE_PAIL, 1, 4, 270);
		zChomp.mHelmType = HELMTYPE_PAIL;
		zChomp.mHelmHealth = zChomp.mHelmMaxHealth = 1100;
		chomper.UpdateChomper();
		CHECK(zChomp.mDead && tb.board.GetActiveGroundArmorAt(4, 1) == nullptr);
	}
	{
		// 4d. 1% Easter Egg without ArmorRelay rolls strictly once across repeated death hooks.
		app.mAugmentTest.enemyHexes.fill(false);
		TestBoard tb(app, BackgroundType::BACKGROUND_1_DAY);
		Zombie* missed = nullptr;
		for (int attempt = 0; attempt < 50 && !missed; ++attempt)
		{
			tb.board.mZombies.DataArrayFreeAll();
			tb.board.mGridItems.DataArrayFreeAll();
			auto& z = tb.AddZombie(ZOMBIE_PAIL, 1, 3, 270);
			z.mHelmType = HELMTYPE_PAIL;
			z.mHelmHealth = z.mHelmMaxHealth = 1100;
			z.TryDropGroundArmorOnDeath();
			CHECK((z.mSecondhandArmorMask & 0x07u) == 0x07u);
			if (tb.board.GetActiveGroundArmorAt(3, 1) == nullptr)
				missed = &z;
		}
		CHECK(missed != nullptr);
		for (int i = 0; i < 2000; ++i)
			missed->TryDropGroundArmorOnDeath();
		missed->DieWithLoot();
		CHECK(tb.board.GetActiveGroundArmorAt(3, 1) == nullptr);
	}

	// 5. Sandbox manual spawn (mAugmentTestActive + ZOMBIE_WAVE_DEBUG) applies personal corruption & entry hexes.
	{
		app.mAugmentTestActive = true;
		app.mAugmentTest.enemyHexes.fill(false);
		app.mAugmentTest.personalCorruptionTiers = {1, 1, 0, 0, 0, 0, 0, 2, 2};
		TestBoard tb(app, BackgroundType::BACKGROUND_1_DAY);
		const int basePailHp = Zombie::LayeredHelmHealth(HELMTYPE_PAIL);
		Zombie* z = tb.board.AddZombieInRow(ZOMBIE_PAIL, 1, Zombie::ZOMBIE_WAVE_DEBUG);
		CHECK(z != nullptr);
		CHECK(z->mPersonalCorruption.globalDrBp == 1000 && z->mPersonalCorruption.explosiveResistBp == 2200);
		CHECK(z->mBodyMaxHealth > 270 && z->mHelmMaxHealth > basePailHp);

		// Non-sandbox ZOMBIE_WAVE_DEBUG preserves legacy raw-stat behavior.
		app.mAugmentTestActive = false;
		Zombie* z2 = tb.board.AddZombieInRow(ZOMBIE_PAIL, 1, Zombie::ZOMBIE_WAVE_DEBUG);
		CHECK(z2 != nullptr && z2->mPersonalCorruption.Empty() && z2->mBodyMaxHealth == 270 && z2->mHelmMaxHealth == basePailHp);
	}

	// 6. Charmed zombie (mMindControlled) drop, pickup, 3s buffs, anti-recursion, and cross-seat arrival (Branch B).
	{
		app.mAugmentTestActive = true;
		app.mAugmentTest.enemyHexes.fill(false);
		app.mAugmentTest.personalCorruptionTiers.fill(0);
		app.mAugmentTest.enemyHexes[size_t(EnemyHex::ArmorRelay)] = true;
		TestBoard tb(app, BackgroundType::BACKGROUND_1_DAY);

		// 6a. Charmed Buckethead dying with ArmorRelay ON drops Pail at curHp/2 = 235 (after 70/30 burn).
		auto& zCharmedDrop = tb.AddZombie(ZOMBIE_PAIL, 1, 4, 270);
		zCharmedDrop.mMindControlled = true;
		zCharmedDrop.mHelmType = HELMTYPE_PAIL;
		zCharmedDrop.mHelmHealth = zCharmedDrop.mHelmMaxHealth = 1100;
		zCharmedDrop.ApplyElementDamage(700, SEED_PEASHOOTER, -1, ElementType::Fire);
		zCharmedDrop.ApplyElementDamage(200, SEED_PEASHOOTER, -1, ElementType::Fire);
		GridItem* gDrop = tb.board.GetActiveGroundArmorAt(4, 1);
		CHECK(gDrop != nullptr && gDrop->mGroundArmor.mHelmType[0] == HELMTYPE_PAIL &&
			gDrop->mGroundArmor.mHelmHp[0] == 235 && gDrop->mGroundArmor.mHelmMaxHp[0] == 1100);

		// 6b. Charmed Normal picks up Pail + Door via UpdateEnemyHexes(), gets 3s +20% rightward walk & 25% heal, no re-drop.
		CHECK(tb.board.PlaceGroundArmorPiece(4, 1, HELMTYPE_NONE, SHIELDTYPE_DOOR, 1100));
		auto& zCharmedPick = tb.AddZombie(ZOMBIE_NORMAL, 1, 4, 1000);
		zCharmedPick.mMindControlled = true;
		zCharmedPick.mBodyHealth = 500;
		zCharmedPick.mInitialArmorExperience = 0;
		const int scoreBefore = zCharmedPick.ScoreModeValueBp();
		zCharmedPick.UpdateEnemyHexes();
		CHECK(zCharmedPick.mHelmType == HELMTYPE_PAIL && zCharmedPick.mShieldType == SHIELDTYPE_DOOR);
		CHECK(zCharmedPick.mSecondhandArmorMask == 0x05u);
		CHECK(zCharmedPick.ScoreModeValueBp() == scoreBefore && zCharmedPick.mInitialArmorExperience == 0);
		CHECK(zCharmedPick.mArmorPickupSpeedTicks == 300 && zCharmedPick.mArmorPickupHealTicks == 300);
		CHECK(tb.board.GetActiveGroundArmorAt(4, 1) == nullptr);

		// Rightward walking speed +20% with pickup buff.
		zCharmedPick.mVelX = 1.0f;
		zCharmedPick.mFrame = 1;
		zCharmedPick.mArmorPickupSpeedTicks = 0;
		const float x0 = zCharmedPick.mPosX;
		zCharmedPick.UpdateZombieWalking();
		const float stepBase = zCharmedPick.mPosX - x0;
		zCharmedPick.mArmorPickupSpeedTicks = 300;
		const float x1 = zCharmedPick.mPosX;
		zCharmedPick.UpdateZombieWalking();
		const float stepBuffed = zCharmedPick.mPosX - x1;
		CHECK(stepBase > 0.0f && stepBuffed > stepBase * 1.15f && stepBuffed <= stepBase * 1.25f);

		// 300 ticks of UpdateEnemyHexes() heal +25% (500 -> 750) and tick timers cleanly to 0 for mMindControlled!
		for (int t = 0; t < 300; ++t)
			zCharmedPick.UpdateEnemyHexes();
		CHECK(zCharmedPick.mBodyHealth == 750 && zCharmedPick.mArmorPickupSpeedTicks == 0 && zCharmedPick.mArmorPickupHealTicks == 0);

		// Dying with secondhand armor drops NOTHING.
		zCharmedPick.ApplyElementDamage(1000, SEED_PEASHOOTER, -1, ElementType::Fire);
		CHECK(tb.board.GetActiveGroundArmorAt(4, 1) == nullptr);

		// 6c. Cross-seat arrived charmed zombie (Branch B: mSecondhandArmorMask = 0x07u on arrival) can still pick empty slot upstream, never drops on death.
		CHECK(tb.board.PlaceGroundArmorPiece(3, 2, HELMTYPE_NONE, SHIELDTYPE_DOOR, 1100));
		auto& zArrived = tb.AddZombie(ZOMBIE_PAIL, 2, 3, 270);
		zArrived.mMindControlled = true;
		zArrived.mHelmType = HELMTYPE_PAIL;
		zArrived.mHelmHealth = zArrived.mHelmMaxHealth = 900;
		zArrived.mSecondhandArmorMask = 0x07u;
		zArrived.UpdateEnemyHexes();
		CHECK(zArrived.mShieldType == SHIELDTYPE_DOOR && zArrived.mHelmHealth == 900);
		CHECK(tb.board.GetActiveGroundArmorAt(3, 2) == nullptr);
		zArrived.ApplyElementDamage(500, SEED_PEASHOOTER, -1, ElementType::Fire);
		CHECK(tb.board.GetActiveGroundArmorAt(3, 2) == nullptr);
	}

	app.mAugmentTest.personalCorruptionTiers.fill(0);
	app.mAugmentTest.enemyHexes.fill(false);
	app.mAugmentTestActive = false;
}

void TestCodeReviewHardeningAndFixes(LawnApp& app)
{
	ScopedHeadlessFxStubs fxStubs(app);
	app.mAugmentTestActive = true;
	app.mAugmentTest.enemyHexes.fill(false);
	app.mAugmentTest.personalCorruptionTiers.fill(0);
	app.mAugmentTest.pickedMultiplicativeBp[0].clear();
	app.mAugmentTest.pickedMultiplicativeBp[1].clear();
	app.mAugmentTest.enemyHexes[size_t(EnemyHex::ArmorRelay)] = true;

	// 1. [P0-1] mGridItems at 127 / 128 / 129 capacity: TryAlloc safe degradation, no overflow.
	{
		TestBoard tb(app, BackgroundType::BACKGROUND_3_POOL);
		CHECK(tb.board.mGridItems.mMaxSize == 128U);
		for (int i = 0; i < 127; ++i)
		{
			GridItem* grave = tb.board.mGridItems.TryAlloc();
			CHECK(grave != nullptr);
			grave->mGridItemType = GridItemType::GRIDITEM_GRAVESTONE;
			grave->mGridX = 0;
			grave->mGridY = 0;
			grave->mDead = false;
		}
		CHECK(tb.board.mGridItems.mSize == 127U);

		// 128th slot succeeds as ground armor at (5, 1).
		CHECK(tb.board.PlaceGroundArmorPiece(5, 1, HELMTYPE_TRAFFIC_CONE, SHIELDTYPE_NONE, 420));
		CHECK(tb.board.mGridItems.mSize == 128U);
		GridItem* existing = tb.board.GetActiveGroundArmorAt(5, 1);
		CHECK(existing != nullptr && existing->GroundArmorHelmCount() == 1);

		// At 128/128: pool sinking safely skips without crash or overflow.
		GroundArmorData vis{};
		vis.mHelmType[0] = HELMTYPE_PAIL;
		vis.mHelmHp[0] = vis.mHelmMaxHp[0] = 1300;
		tb.board.SpawnGroundArmorSinking(4, 2, vis);
		CHECK(tb.board.mGridItems.mSize == 128U);

		// At 128/128: placing at empty (4, 1) skips empty tile (TryAlloc fails) and stacks onto adjacent existing armor at (5, 1).
		CHECK(tb.board.PlaceGroundArmorPiece(4, 1, HELMTYPE_PAIL, SHIELDTYPE_NONE, 1300));
		CHECK(tb.board.mGridItems.mSize == 128U);
		CHECK(existing->GroundArmorHelmCount() == 2);

		// At 128/128: placing at (8, 0) with no adjacent non-full ground armor safely returns false (129th refused).
		CHECK(!tb.board.PlaceGroundArmorPiece(8, 0, HELMTYPE_FOOTBALL, SHIELDTYPE_NONE, 1700));
		CHECK(tb.board.mGridItems.mSize == 128U);
	}

	// 2. [P1-1] Enraged plain zombie refuses SHIELDTYPE_NEWSPAPER, still picks helmet and SHIELDTYPE_DOOR.
	{
		TestBoard tb(app, BackgroundType::BACKGROUND_1_DAY);
		CHECK(tb.board.PlaceGroundArmorPiece(4, 1, HELMTYPE_TRAFFIC_CONE, SHIELDTYPE_NONE, 420));
		CHECK(tb.board.PlaceGroundArmorPiece(4, 1, HELMTYPE_NONE, SHIELDTYPE_NEWSPAPER, 180));
		auto& z = tb.AddZombie(ZOMBIE_NORMAL, 1, 4, 270);
		z.mIsEnraged = true;
		z.TryPickupGroundArmor();
		CHECK(z.mHelmType == HELMTYPE_TRAFFIC_CONE);
		CHECK(z.mShieldType == SHIELDTYPE_NONE && z.mShieldHealth == 0);
		GridItem* remain = tb.board.GetActiveGroundArmorAt(4, 1);
		CHECK(remain != nullptr && remain->mGroundArmor.mShieldType == SHIELDTYPE_NEWSPAPER && remain->mGroundArmor.mShieldHp == 180);

		// Same enraged zombie CAN still pick up SHIELDTYPE_DOOR from another tile.
		CHECK(tb.board.PlaceGroundArmorPiece(5, 1, HELMTYPE_NONE, SHIELDTYPE_DOOR, 1300));
		z.mPosX = static_cast<float>(tb.board.GridToPixelX(5, 1) - 10);
		z.TryPickupGroundArmor();
		CHECK(z.mShieldType == SHIELDTYPE_DOOR && z.mShieldHealth == 1300);
		CHECK(tb.board.GetActiveGroundArmorAt(5, 1) == nullptr);
	}

	// 3. [P2-1] Charmed native ScreenDoor via real RestoreArmor keeps mSecondhandArmorMask = 0x07u and never re-drops door.
	{
		TestBoard tb(app, BackgroundType::BACKGROUND_1_DAY);
		auto& z = tb.AddZombie(ZOMBIE_DOOR, 1, 4, 270);
		z.mShieldType = SHIELDTYPE_DOOR;
		z.mShieldHealth = z.mShieldMaxHealth = 1300;
		z.mMindControlled = true;
		// RestoreArmor calls DetachShield() for plain layered zombies; setting 0x07u afterward (as RelayClient now does) preserves all 3 bits.
		z.RestoreArmor(HELMTYPE_NONE, 0, HELMTYPE_NONE, 0, SHIELDTYPE_DOOR, 1100, false);
		z.mSecondhandArmorMask = 0x07u;
		CHECK(z.mShieldType == SHIELDTYPE_DOOR && z.mShieldHealth == 1100 && z.mSecondhandArmorMask == 0x07u);
		z.ApplyElementDamage(500, SEED_PEASHOOTER, -1, ElementType::Fire);
		CHECK(tb.board.GetActiveGroundArmorAt(4, 1) == nullptr);
	}

	// 4. [P2-2] Pea Barrage critical shockwave damages pre-existing ground armor, never newly dropped main/secondary armor.
	{
		const RelayPerkDefinition* barragePerk = nullptr;
		for (const auto& p : GetRelayPerkDefinitions())
			if (p.id == "family-pea-barrage")
				barragePerk = &p;
		CHECK(barragePerk != nullptr);
		app.mAugmentTest.perks.clear();
		app.ApplyAugmentTestPerks();
		app.AddRelayPerk(*barragePerk, RelayPerkQuality::Prismatic);

		TestBoard tb(app, BackgroundType::BACKGROUND_1_DAY);
		// Pre-existing Cone on (5, 2) at 1000 HP.
		CHECK(tb.board.PlaceGroundArmorPiece(5, 2, HELMTYPE_TRAFFIC_CONE, SHIELDTYPE_NONE, 1000));
		GridItem* pre = tb.board.GetActiveGroundArmorAt(5, 2);
		CHECK(pre != nullptr);

		// Main target: low-HP ScreenDoor on (5, 2) (shield bypassed by Primal Barrage Pea -> drops Door onto (5, 2)).
		auto& zMain = tb.AddZombie(ZOMBIE_DOOR, 2, 5, 270);
		zMain.mBodyHealth = 50;
		zMain.mShieldType = SHIELDTYPE_DOOR;
		zMain.mShieldHealth = zMain.mShieldMaxHealth = 1300;

		// Secondary target within shockwave radius: low-HP Buckethead on (6, 2) -> killed by shockwave, drops Pail.
		auto& zSec = tb.AddZombie(ZOMBIE_PAIL, 2, 6, 270);
		zSec.mBodyHealth = 10;
		zSec.mHelmType = HELMTYPE_PAIL;
		zSec.mHelmHealth = zSec.mHelmMaxHealth = 1300;

		auto& shot = *tb.board.mProjectiles.DataArrayAlloc();
		shot.mBoard = &tb.board;
		shot.mApp = &app;
		shot.mDead = false;
		shot.mProjectileType = PROJECTILE_PRIMAL_PEA;
		shot.mMotionType = MOTION_STRAIGHT;
		shot.mSourcePlant = SEED_PEASHOOTER;
		shot.mSourceSeat = -1;
		shot.mRow = 2;
		shot.mPosX = static_cast<float>(tb.board.GridToPixelX(5, 2) + 20);
		shot.mPosY = static_cast<float>(tb.board.GridToPixelY(5, 2) + 25);
		shot.mWidth = 40;
		shot.mHeight = 40;
		shot.mDamageRangeFlags = 127;
		shot.mBarrageHitsLeft = 2;
		shot.mGroundPea = true;
		shot.mSourceStatsCaptured = true;
		shot.mDamageCrit.chance = 1.0;
		shot.mDamageCrit.multiplier = 2.0;
		shot.mDamageCrit.fixedRoll = 0;

		const unsigned int flags = shot.GetDamageFlags(&zMain);
		zMain.TakeDamage(100, flags, SEED_PEASHOOTER, DamageTag::Normal, -1,
			0, 0, -1, 0, false, -1, 0, false, shot.GetDamageCritSnapshot(), &shot);

		// Pre-existing Cone took shockwave damage (1000 -> <1000); newly dropped Door on same tile is at curHp/2 = 650 (unscathed by shockwave)!
		GridItem* gMain = tb.board.GetActiveGroundArmorAt(5, 2);
		CHECK(gMain != nullptr);
		CHECK(gMain->mGroundArmor.mHelmType[0] == HELMTYPE_TRAFFIC_CONE && gMain->mGroundArmor.mHelmHp[0] < 1000);
		CHECK(gMain->mGroundArmor.mShieldType == SHIELDTYPE_DOOR &&
			gMain->mGroundArmor.mShieldHp == 650 && gMain->mGroundArmor.mShieldMaxHp == 1300);
		// If secondary target died from shockwave, its dropped armor (if any) must also be at curHp/2 = 650 (unscathed).
		if (GridItem* gSec = tb.board.GetActiveGroundArmorAt(6, 2))
		{
			CHECK(gSec->mGroundArmor.mHelmType[0] == HELMTYPE_PAIL &&
				gSec->mGroundArmor.mHelmHp[0] == 650 && gSec->mGroundArmor.mHelmMaxHp[0] == 1300);
		}

		app.mAugmentTest.perks.clear();
		app.ApplyAugmentTestPerks();
	}

	// 5. [P2-3] Long duration (10s) & mid-buff burn/poison toggle heal precision.
	{
		struct ScopedConfigReset { ~ScopedConfigReset() { ActiveGameConfig::Reset(); } } configGuard;
		const std::string cfgJson = R"({"enemy_hexes":{"armor_relay":{"pickupDurationSec":10.0}}})";
		constexpr std::string_view cfgSha = "67c2aaf2bc4009a8d46a2225f83d7d0c44a226e7fd98ce82c8f4160f22b1c4bc";
		CHECK(ActiveGameConfig::Set(cfgJson, cfgSha));

		TestBoard tb(app, BackgroundType::BACKGROUND_1_DAY);
		// 10s (1000 ticks) on 270 max HP: 25% = 67.5 -> heals 67 HP (previously 0 due to uint16_t carry cap!).
		auto& z1 = tb.AddZombie(ZOMBIE_NORMAL, 1, 4, 270);
		z1.mBodyHealth = 100;
		z1.ApplyArmorPickupBuff();
		CHECK(z1.mArmorPickupHealTicks == 1000);
		for (int t = 0; t < 1000; ++t)
			z1.UpdateEnemyHexes();
		CHECK(z1.mBodyHealth == 167 && z1.mArmorPickupHealTicks == 0);

		// 500 ticks normal + 500 ticks Fire on 1000 max HP: 125 + 62.5 = 187.5 -> 187 HP.
		auto& z2 = tb.AddZombie(ZOMBIE_NORMAL, 2, 4, 1000);
		z2.mBodyHealth = 100;
		z2.ApplyArmorPickupBuff();
		for (int t = 0; t < 500; ++t)
			z2.UpdateEnemyHexes();
		z2.mElement.state = ElementState::Active;
		z2.mElement.type = ElementType::Fire;
		for (int t = 0; t < 500; ++t)
			z2.UpdateEnemyHexes();
		CHECK(z2.mBodyHealth == 287);

		// Alternating normal/Fire every single tick over 1000 ticks yields exact same 187 HP (zero carry distortion).
		auto& z3 = tb.AddZombie(ZOMBIE_NORMAL, 3, 4, 1000);
		z3.mBodyHealth = 100;
		z3.ApplyArmorPickupBuff();
		for (int t = 0; t < 1000; ++t)
		{
			z3.mElement.state = (t % 2 == 0) ? ElementState::Idle : ElementState::Active;
			z3.mElement.type = (t % 2 == 0) ? ElementType::None : ElementType::Poison;
			z3.UpdateEnemyHexes();
		}
		CHECK(z3.mBodyHealth == 287);
	}

	// 6. [P2-4] Sandbox ZOMBIE_WAVE_DEBUG derived spawns (BlindBox, Gargantuar Imp, Dancer Backup).
	{
		app.mAugmentTestActive = true;
		app.mAugmentTest.enemyHexes.fill(false);
		app.mAugmentTest.personalCorruptionTiers = {1, 1, 0, 0, 0, 0, 0, 2, 0}; // +15% HP, +18% Armor, 10% GlobalDR
		TestBoard tb(app, BackgroundType::BACKGROUND_1_DAY);
		const int basePailHp = Zombie::LayeredHelmHealth(HELMTYPE_PAIL);

		// 6a. BlindBox spawned in sandbox with ZOMBIE_WAVE_DEBUG -> BreakBlindBox initializes real zombie's HP & armor.
		ZombieSpawn spawn{ZOMBIE_PAIL, HELMTYPE_PAIL, HELMTYPE_NONE, SHIELDTYPE_NONE};
		Zombie* box = tb.board.AddBlindBoxZombieInRow(spawn, 1, Zombie::ZOMBIE_WAVE_DEBUG);
		CHECK(box != nullptr && box->mIsBlindBox && box->mPersonalCorruption.hpBonusPct == 15);
		box->BreakBlindBox(0, 0U, SEED_PEASHOOTER, DamageTag::Normal, -1, -1, nullptr, false);
		Zombie* revealed = nullptr;
		for (Zombie* z : tb.board.mZombies)
			if (!z->mDead && z != box && z->mZombieType == ZOMBIE_PAIL)
				revealed = z;
		CHECK(revealed != nullptr && revealed->mBodyMaxHealth > 270 && revealed->mHelmMaxHealth > basePailHp &&
			revealed->mPersonalCorruption.globalDrBp == 1000);

		// 6b. Dancing Zombie spawned in sandbox -> SummonBackupDancer initializes Backup Dancer's HP & corruption.
		Zombie* dancer = tb.board.AddZombieInRow(ZOMBIE_DANCER, 2, Zombie::ZOMBIE_WAVE_DEBUG);
		CHECK(dancer != nullptr);
		const ZombieID backupId = dancer->SummonBackupDancer(2, 500);
		Zombie* backup = tb.board.ZombieTryToGet(backupId);
		CHECK(backup != nullptr && backup->mBodyMaxHealth > 270 && backup->mPersonalCorruption.globalDrBp == 1000);

		// 6c. Gargantuar spawned in sandbox -> throwing Imp initializes Imp's HP & corruption.
		Zombie* garg = tb.board.AddZombieInRow(ZOMBIE_GARGANTUAR, 3, Zombie::ZOMBIE_WAVE_DEBUG);
		CHECK(garg != nullptr && garg->mHasObject);
		garg->mZombiePhase = ZombiePhase::PHASE_GARGANTUAR_THROWING;
		if (Reanimation* gargReanim = app.ReanimationTryToGet(garg->mBodyReanimID))
		{
			gargReanim->mLastFrameTime = 0.70f;
			gargReanim->mAnimTime = 0.75f;
			garg->UpdateZombieGargantuar();
		}
		Zombie* thrownImp = nullptr;
		for (Zombie* z : tb.board.mZombies)
			if (!z->mDead && z->mZombieType == ZOMBIE_IMP && z->mRow == 3)
				thrownImp = z;
		CHECK(thrownImp != nullptr && thrownImp->mBodyMaxHealth > 270 && thrownImp->mPersonalCorruption.globalDrBp == 1000);
	}

	// 7. [Hardening-2] PORTABLE_FIELD_GROUND_ARMOR (TLV 154) roundtrip & type-mismatch safe skip.
	{
		const bool hadMusic = app.mMusic != nullptr;
		if (!hadMusic)
			app.mMusic = std::make_unique<Music>();

		const auto tmpDir = std::filesystem::temp_directory_path();
		const std::string savePath = (tmpDir / "pvz_tlv154_roundtrip.dat").string();
		const std::string mutatedPath = (tmpDir / "pvz_tlv154_mutated.dat").string();
		struct ScopedTempCleanup
		{
			std::string p1, p2;
			~ScopedTempCleanup()
			{
				std::error_code ec;
				std::filesystem::remove(p1, ec);
				std::filesystem::remove(p2, ec);
			}
		} tmpCleanup{savePath, mutatedPath};

		{
			TestBoard tb(app, BackgroundType::BACKGROUND_1_DAY);
			CHECK(tb.board.PlaceGroundArmorPiece(4, 1, HELMTYPE_TRAFFIC_CONE, SHIELDTYPE_NONE, 420));
			CHECK(tb.board.PlaceGroundArmorPiece(4, 1, HELMTYPE_PAIL, SHIELDTYPE_NONE, 1300));
			CHECK(tb.board.PlaceGroundArmorPiece(4, 1, HELMTYPE_NONE, SHIELDTYPE_DOOR, 1100));
			GridItem* stinky = tb.board.mGridItems.TryAlloc();
			CHECK(stinky != nullptr);
			stinky->mGridItemType = GridItemType::GRIDITEM_STINKY;
			stinky->mGridX = 2;
			stinky->mGridY = 2;
			stinky->mDead = false;
			stinky->mMotionTrailFrames[0] = {123.5f, 456.25f, 0.75f};
			stinky->mMotionTrailCount = 3;
			CHECK(LawnSaveGame(&tb.board, savePath));
		}

		// 7a. Normal roundtrip preserves both GRIDITEM_GROUND_ARMOR and GRIDITEM_STINKY.
		{
			TestBoard tbLoad(app, BackgroundType::BACKGROUND_1_DAY);
			CHECK(LawnLoadGame(&tbLoad.board, savePath));
			GridItem* gArmor = tbLoad.board.GetActiveGroundArmorAt(4, 1);
			CHECK(gArmor != nullptr && gArmor->GroundArmorHelmCount() == 2 &&
				gArmor->mGroundArmor.mHelmType[0] == HELMTYPE_TRAFFIC_CONE && gArmor->mGroundArmor.mHelmHp[0] == 420 &&
				gArmor->mGroundArmor.mHelmType[1] == HELMTYPE_PAIL && gArmor->mGroundArmor.mHelmHp[1] == 1300 &&
				gArmor->mGroundArmor.mShieldType == SHIELDTYPE_DOOR && gArmor->mGroundArmor.mShieldHp == 1100);
			GridItem* gStinky = nullptr;
			for (GridItem* it : tbLoad.board.mGridItems)
				if (!it->mDead && it->mGridItemType == GridItemType::GRIDITEM_STINKY)
					gStinky = it;
			CHECK(gStinky != nullptr && gStinky->mMotionTrailCount == 3 &&
				gStinky->mMotionTrailFrames[0].mPosX == 123.5f && gStinky->mMotionTrailFrames[0].mPosY == 456.25f);
		}

		// 7b. Mutate V4 binary: copy TLV 154 from item 0 (GROUND_ARMOR) onto item 1 (STINKY), update sizes & CRC32.
		{
			std::ifstream in(savePath, std::ios::binary);
			std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
			CHECK(bytes.size() > 24);
			auto readU32 = [&](size_t off) -> uint32_t {
				uint32_t v = 0;
				std::memcpy(&v, bytes.data() + off, 4);
				return v;
			};
			auto writeU32 = [&](std::vector<uint8_t>& buf, size_t off, uint32_t v) {
				std::memcpy(buf.data() + off, &v, 4);
			};

			// Locate SAVE4_CHUNK_GRIDITEMS (chunkType == 7) after 24-byte SaveFileHeaderV4.
			size_t pos = 24;
			size_t gridChunkHeaderOff = 0;
			uint32_t gridChunkSize = 0;
			while (pos + 8 <= bytes.size())
			{
				const uint32_t cType = readU32(pos);
				const uint32_t cSize = readU32(pos + 4);
				if (cType == 7U)
				{
					gridChunkHeaderOff = pos;
					gridChunkSize = cSize;
					break;
				}
				pos += 8 + cSize;
			}
			CHECK(gridChunkHeaderOff > 0 && gridChunkSize > 20);

			// Parse 12-byte WriteChunkV4 sub-header (version, count=1, fieldLen) + 20-byte DataArray header (5 * u32),
			// then item 0 (extract TLV 154) and item 1 (append TLV 154).
			const size_t fieldLenOff = gridChunkHeaderOff + 8 + 8;
			const uint32_t fieldLen = readU32(fieldLenOff);
			size_t p = gridChunkHeaderOff + 8 + 12 + 20;
			const uint32_t item0Size = readU32(p + 4);
			const size_t item0DataOff = p + 8;
			std::vector<uint8_t> tlv154;
			for (size_t f = item0DataOff; f + 8 <= item0DataOff + item0Size; )
			{
				const uint32_t fid = readU32(f);
				const uint32_t fsz = readU32(f + 4);
				if (fid == 154U)
				{
					tlv154.assign(bytes.begin() + f, bytes.begin() + f + 8 + fsz);
					break;
				}
				f += 8 + fsz;
			}
			CHECK(!tlv154.empty());

			const size_t item1Off = item0DataOff + item0Size;
			const uint32_t item1Size = readU32(item1Off + 4);
			const size_t item1EndOff = item1Off + 8 + item1Size;
			bytes.insert(bytes.begin() + item1EndOff, tlv154.begin(), tlv154.end());
			writeU32(bytes, item1Off + 4, item1Size + static_cast<uint32_t>(tlv154.size()));
			writeU32(bytes, fieldLenOff, fieldLen + static_cast<uint32_t>(tlv154.size()));
			writeU32(bytes, gridChunkHeaderOff + 4, gridChunkSize + static_cast<uint32_t>(tlv154.size()));
			const uint32_t newPayloadSize = static_cast<uint32_t>(bytes.size() - 24);
			writeU32(bytes, 16, newPayloadSize);
			const uint32_t newCrc = crc32(0, reinterpret_cast<const Bytef*>(bytes.data() + 24), newPayloadSize);
			writeU32(bytes, 20, newCrc);

			std::ofstream out(mutatedPath, std::ios::binary);
			out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
			out.close();

			TestBoard tbMut(app, BackgroundType::BACKGROUND_1_DAY);
			CHECK(LawnLoadGame(&tbMut.board, mutatedPath));
			GridItem* gStinky = nullptr;
			for (GridItem* it : tbMut.board.mGridItems)
				if (!it->mDead && it->mGridItemType == GridItemType::GRIDITEM_STINKY)
					gStinky = it;
			CHECK(gStinky != nullptr && gStinky->mMotionTrailCount == 3 &&
				gStinky->mMotionTrailFrames[0].mPosX == 123.5f && gStinky->mMotionTrailFrames[0].mPosY == 456.25f);
		}

		if (!hadMusic)
			app.mMusic.reset();
	}

	// 8. [Solo Isolation] Zomboss PHASE_BOSS_HEAD_ENTER hit window restricted to IsRelayZombossStage().
	{
		TestBoard tb(app, BackgroundType::BACKGROUND_5_ROOF);
		auto& boss = tb.AddZombie(ZOMBIE_BOSS, 2, 7, 40000);
		Reanimation* reanim = app.AddReanimation(0.0f, 0.0f, 0, ReanimationType::REANIM_BOSS);
		CHECK(reanim != nullptr);
		boss.mBodyReanimID = app.ReanimationGetID(reanim);
		boss.mZombiePhase = ZombiePhase::PHASE_BOSS_HEAD_ENTER;
		reanim->mAnimTime = 0.7f;

		// Solo Adventure 5-10 (IsFinalBossLevel -> HasConveyorBeltSeedBank -> !IsRelayZombossStage): NOT hittable.
		app.mAugmentTestActive = false;
		app.mGameMode = GameMode::GAMEMODE_ADVENTURE;
		tb.board.mLevel = 50;
		CHECK(!tb.board.IsRelayZombossStage());
		CHECK(!boss.EffectedByDamage(127U));

		// Dr. Zomboss's Revenge minigame: NOT hittable in PHASE_BOSS_HEAD_ENTER.
		app.mGameMode = GameMode::GAMEMODE_CHALLENGE_FINAL_BOSS;
		CHECK(!tb.board.IsRelayZombossStage());
		CHECK(!boss.EffectedByDamage(127U));

		// Sandbox Boss test (IsRelayZombossStage == true): < 0.5f NOT hittable, >= 0.5f hittable!
		app.mGameMode = GameMode::GAMEMODE_ADVENTURE;
		tb.board.mLevel = 1;
		app.mAugmentTestActive = true;
		app.mAugmentTest.stage = AugmentTestStage::BossZomboss;
		tb.board.mTestBoss.active = true;
		CHECK(tb.board.IsRelayZombossStage());
		reanim->mAnimTime = 0.3f;
		CHECK(!boss.EffectedByDamage(127U));
		reanim->mAnimTime = 0.7f;
		CHECK(boss.EffectedByDamage(127U));

		tb.board.mTestBoss.active = false;
		app.mAugmentTest.stage = AugmentTestStage::Standard;
	}

	app.mAugmentTest.personalCorruptionTiers.fill(0);
	app.mAugmentTest.enemyHexes.fill(false);
	app.mAugmentTestActive = false;
}

void TestBurnSplitAndBaseHp(LawnApp& app)
{
	ScopedHeadlessFxStubs fxStubs(app);
	app.mAugmentTestActive = true;
	app.mAugmentTest.enemyHexes.fill(false);
	app.mAugmentTest.personalCorruptionTiers.fill(0);
	app.mAugmentTest.enemyHexes[size_t(EnemyHex::ArmorRelay)] = true;

	// 1. Ignition base is strictly mBodyMaxHealth (270 HP Buckethead with 1300 HP bucket -> 25% = 67 over 300 ticks, NOT 392!).
	{
		TestBoard tb(app, BackgroundType::BACKGROUND_1_DAY);
		auto& z = tb.AddZombie(ZOMBIE_PAIL, 1, 5, 270);
		z.mBodyHealth = 200; // Current body < max body: base still uses mBodyMaxHealth (270).
		z.mHelmType = HELMTYPE_PAIL;
		z.mHelmHealth = z.mHelmMaxHealth = 1300;
		CHECK(z.AddElement(ElementType::Fire, 100, SEED_PEASHOOTER, -1));
		CHECK(z.mElement.IsActive(ElementType::Fire));
		CHECK(z.mElement.ticks == ZombieElementComponent::FireDuration);
		CHECK(z.mElement.dotRemainingScaled == 67LL * ZombieElementComponent::DamageScale);

		for (int t = 0; t < ZombieElementComponent::FireDuration; ++t)
			z.UpdateElement();
		// Exact 70/30 split across 67 1-dmg ticks: 46 to bucket (1300 -> 1254), 21 to body (200 -> 179), head intact!
		CHECK(z.mHasHead && !z.IsDeadOrDying());
		CHECK(z.mHelmHealth == 1254 && z.mBodyHealth == 179);
	}

	// Evaporating after the first point must retain its 70/100 bucket remainder.
	{
		TestBoard tb(app, BackgroundType::BACKGROUND_1_DAY);
		auto& z = tb.AddZombie(ZOMBIE_PAIL, 1, 5, 200);
		z.mHelmType = HELMTYPE_PAIL;
		z.mHelmHealth = z.mHelmMaxHealth = 1300;
		CHECK(z.AddElement(ElementType::Fire, 100, SEED_PEASHOOTER, -1));
		CHECK(z.mElement.dotRemainingScaled == 50LL * ZombieElementComponent::DamageScale);
		for (int t = 0; t < ZombieElementComponent::FireDuration && !z.mBurnHelmSplitCarry; ++t)
			z.UpdateElement();
		CHECK(z.mBurnHelmSplitCarry == 70 && z.mBodyHealth == 199);
		z.ApplyIcebergPulse(100, 0, -1);
		CHECK(z.mHelmHealth == 1265 && z.mBodyHealth == 185);
		CHECK(!z.mBurnHelmSplitCarry && !z.mElement.IsActive(ElementType::Fire));
	}

	// 2. Elite/Giant 15% and cap 1200.
	{
		TestBoard tb(app, BackgroundType::BACKGROUND_1_DAY);
		auto& garg = tb.AddZombie(ZOMBIE_GARGANTUAR, 2, 6, 3800);
		CHECK(garg.AddElement(ElementType::Fire, 100, SEED_PEASHOOTER, -1));
		CHECK(garg.mElement.dotRemainingScaled == 570LL * ZombieElementComponent::DamageScale); // 3800 * 15% = 570

		auto& huge = tb.AddZombie(ZOMBIE_REDEYE_GARGANTUAR, 3, 6, 12000);
		CHECK(huge.AddElement(ElementType::Fire, 100, SEED_PEASHOOTER, -1));
		CHECK(huge.mElement.dotRemainingScaled == 1200LL * ZombieElementComponent::DamageScale); // capped at 1200
	}

	// 3. Dual helmets (outer Cone 30 HP + inner Pail 20 HP): 70% hits outer -> overflows inner -> overflows body.
	{
		TestBoard tb(app, BackgroundType::BACKGROUND_1_DAY);
		auto& z = tb.AddZombie(ZOMBIE_NORMAL, 1, 5, 270);
		z.mHelmType = HELMTYPE_PAIL;
		z.mHelmHealth = 20;
		z.mHelmMaxHealth = 1300;
		z.mExtraHelmType = HELMTYPE_TRAFFIC_CONE;
		z.mExtraHelmHealth = 30;
		z.mEnemyHexExtraMaxOverride = 420;
		// 100 Fire DOT -> 70 helm share breaks outer (30) + inner (20) + 20 overflow -> body takes 30 + 20 = 50 (270 -> 220).
		z.ApplyElementDamage(100, SEED_PEASHOOTER, -1, ElementType::Fire);
		CHECK(z.mExtraHelmHealth == 0 && z.mHelmHealth == 0 && z.mBodyHealth == 220);
	}

	// 4. Tier-2 shield (Screen Door) does NOT participate in 70/30 split.
	{
		TestBoard tb(app, BackgroundType::BACKGROUND_1_DAY);
		auto& zDoorOnly = tb.AddZombie(ZOMBIE_DOOR, 1, 5, 270);
		zDoorOnly.mShieldType = SHIELDTYPE_DOOR;
		zDoorOnly.mShieldHealth = zDoorOnly.mShieldMaxHealth = 1300;
		zDoorOnly.ApplyElementDamage(100, SEED_PEASHOOTER, -1, ElementType::Fire);
		CHECK(zDoorOnly.mShieldHealth == 1300 && zDoorOnly.mBodyHealth == 170);

		// Screen Door + Bucket: Door untouched (1300), Bucket takes 70 (1300 -> 1230), Body takes 30 (270 -> 240).
		auto& zBoth = tb.AddZombie(ZOMBIE_DOOR, 2, 5, 270);
		zBoth.mShieldType = SHIELDTYPE_DOOR;
		zBoth.mShieldHealth = zBoth.mShieldMaxHealth = 1300;
		zBoth.mHelmType = HELMTYPE_PAIL;
		zBoth.mHelmHealth = zBoth.mHelmMaxHealth = 1300;
		zBoth.ApplyElementDamage(100, SEED_PEASHOOTER, -1, ElementType::Fire);
		CHECK(zBoth.mShieldHealth == 1300 && zBoth.mHelmHealth == 1230 && zBoth.mBodyHealth == 240);
	}

	// 5. Decapitation allowed & naturally drops remaining helmet at curHp/2.
	{
		TestBoard tb(app, BackgroundType::BACKGROUND_1_DAY);
		auto& z = tb.AddZombie(ZOMBIE_PAIL, 1, 5, 270);
		z.mBodyHealth = 25;
		z.mHelmType = HELMTYPE_PAIL;
		z.mHelmHealth = z.mHelmMaxHealth = 1000;
		z.ApplyElementDamage(100, SEED_PEASHOOTER, -1, ElementType::Fire);
		CHECK(!z.mHasHead && z.mBodyHealth == 0);
		GridItem* g = tb.board.GetActiveGroundArmorAt(5, 1);
		CHECK(g != nullptr && g->mGroundArmor.mHelmType[0] == HELMTYPE_PAIL &&
			g->mGroundArmor.mHelmHp[0] == 465 && g->mGroundArmor.mHelmMaxHp[0] == 1000);
		CHECK(GridItem::GroundArmorDamageIndex(g->mGroundArmor.mHelmHp[0], g->mGroundArmor.mHelmMaxHp[0]) == 1);
	}

	app.mAugmentTest.enemyHexes.fill(false);
	app.mAugmentTestActive = false;
}

void TestPermanentDropThresholdHalfHpAndRelayGate(LawnApp& app)
{
	ScopedHeadlessFxStubs fxStubs(app);
	app.mAugmentTestActive = true;
	app.mAugmentTest.enemyHexes.fill(false);
	app.mAugmentTest.personalCorruptionTiers.fill(0);

	// 1. 15% shatter threshold boundary & curHp/2 (floor >= 1) under ArmorRelay (100%).
	app.mAugmentTest.enemyHexes[size_t(EnemyHex::ArmorRelay)] = true;
	{
		TestBoard tb(app, BackgroundType::BACKGROUND_1_DAY);
		// 149 / 1000 (< 15%) -> shatters, NO drop.
		auto& zLow = tb.AddZombie(ZOMBIE_PAIL, 1, 4, 270);
		zLow.mHelmType = HELMTYPE_PAIL;
		zLow.mHelmHealth = 149;
		zLow.mHelmMaxHealth = 1000;
		zLow.TryDropGroundArmorOnDeath();
		CHECK(tb.board.GetActiveGroundArmorAt(4, 1) == nullptr);

		// 150 / 1000 (== 15%) -> drops at 150 / 2 = 75, maxHp = 1000.
		auto& zExact = tb.AddZombie(ZOMBIE_PAIL, 2, 4, 270);
		zExact.mHelmType = HELMTYPE_PAIL;
		zExact.mHelmHealth = 150;
		zExact.mHelmMaxHealth = 1000;
		zExact.TryDropGroundArmorOnDeath();
		GridItem* gExact = tb.board.GetActiveGroundArmorAt(4, 2);
		CHECK(gExact != nullptr && gExact->mGroundArmor.mHelmHp[0] == 75 && gExact->mGroundArmor.mHelmMaxHp[0] == 1000);

		// 1 / 5 (20% >= 15%) -> curHp / 2 = 0 -> clamped to 1 (<= curHp).
		auto& zMin = tb.AddZombie(ZOMBIE_TRAFFIC_CONE, 3, 4, 270);
		zMin.mHelmType = HELMTYPE_TRAFFIC_CONE;
		zMin.mHelmHealth = 1;
		zMin.mHelmMaxHealth = 5;
		zMin.TryDropGroundArmorOnDeath();
		GridItem* gMin = tb.board.GetActiveGroundArmorAt(4, 3);
		CHECK(gMin != nullptr && gMin->mGroundArmor.mHelmHp[0] == 1 && gMin->mGroundArmor.mHelmMaxHp[0] == 5);
	}

	// 2. Permanent 30% drop without ArmorRelay: independent per-piece roll produces partial drops (1 or 2 of 3 pieces).
	app.mAugmentTest.enemyHexes.fill(false);
	{
		TestBoard tb(app, BackgroundType::BACKGROUND_1_DAY);
		int partialCount = 0;
		int totalPiecesDropped = 0;
		constexpr int kTrials = 400;
		for (int i = 0; i < kTrials; ++i)
		{
			tb.board.mZombies.DataArrayFreeAll();
			tb.board.mGridItems.DataArrayFreeAll();
			auto& z = tb.AddZombie(ZOMBIE_NORMAL, 2, 5, 270);
			z.mHelmType = HELMTYPE_PAIL;
			z.mHelmHealth = z.mHelmMaxHealth = 1000;
			z.mExtraHelmType = HELMTYPE_TRAFFIC_CONE;
			z.mExtraHelmHealth = 400;
			z.mEnemyHexExtraMaxOverride = 400;
			z.mShieldType = SHIELDTYPE_DOOR;
			z.mShieldHealth = z.mShieldMaxHealth = 1000;
			z.TryDropGroundArmorOnDeath();
			GridItem* g = tb.board.GetActiveGroundArmorAt(5, 2);
			int count = 0;
			if (g)
			{
				count = g->GroundArmorHelmCount() + (g->mGroundArmor.mShieldHp > 0 ? 1 : 0);
				if (g->mGroundArmor.mShieldHp > 0)
					CHECK(g->mGroundArmor.mShieldHp == 500 && g->mGroundArmor.mShieldMaxHp == 1000);
			}
			if (count == 1 || count == 2)
				++partialCount;
			totalPiecesDropped += count;
		}
		CHECK(partialCount > 50); // Strictly independent per-piece roll, never all-or-nothing!
		CHECK(totalPiecesDropped > 200 && totalPiecesDropped < 520); // ~30% of 1200 = 360
	}

	// 3. Pickup buff isolation: without ArmorRelay, zombie wears damaged armor with ZERO speed/heal buff; WITH ArmorRelay, gets 300 ticks!
	{
		TestBoard tb(app, BackgroundType::BACKGROUND_1_DAY);
		CHECK(tb.board.PlaceGroundArmorPiece(4, 1, HELMTYPE_PAIL, SHIELDTYPE_NONE, 1000, 500));
		auto& zNoRelay = tb.AddZombie(ZOMBIE_NORMAL, 1, 4, 1000);
		zNoRelay.mBodyHealth = 500;
		zNoRelay.TryPickupGroundArmor();
		CHECK(zNoRelay.mHelmType == HELMTYPE_PAIL && zNoRelay.mHelmHealth == 500 && zNoRelay.mHelmMaxHealth == 1000);
		CHECK(zNoRelay.mArmorPickupSpeedTicks == 0 && zNoRelay.mArmorPickupHealTicks == 0);

		app.mAugmentTest.enemyHexes[size_t(EnemyHex::ArmorRelay)] = true;
		CHECK(tb.board.PlaceGroundArmorPiece(4, 2, HELMTYPE_PAIL, SHIELDTYPE_NONE, 1000, 500));
		auto& zRelay = tb.AddZombie(ZOMBIE_NORMAL, 2, 4, 1000);
		zRelay.mBodyHealth = 500;
		zRelay.TryPickupGroundArmor();
		CHECK(zRelay.mHelmType == HELMTYPE_PAIL && zRelay.mHelmHealth == 500 && zRelay.mHelmMaxHealth == 1000);
		CHECK(zRelay.mArmorPickupSpeedTicks == 300 && zRelay.mArmorPickupHealTicks == 300);
	}

	app.mAugmentTest.enemyHexes.fill(false);
	app.mAugmentTestActive = false;
}

void TestAllPlantsGroundArmorCleanupAndAntiFarm(LawnApp& app)
{
	ScopedHeadlessFxStubs fxStubs(app);
	app.mAugmentTestActive = true;
	app.mAugmentTest.enemyHexes.fill(false);
	app.mAugmentTest.personalCorruptionTiers.fill(0);

	// 1. Single-target topmost-1-piece (no overflow) & lone-shield fallback vs AOE all-pieces.
	{
		TestBoard tb(app, BackgroundType::BACKGROUND_1_DAY);
		CHECK(tb.board.PlaceGroundArmorPiece(5, 2, HELMTYPE_TRAFFIC_CONE, SHIELDTYPE_NONE, 400, 400));
		CHECK(tb.board.PlaceGroundArmorPiece(5, 2, HELMTYPE_PAIL, SHIELDTYPE_NONE, 1000, 1000));
		CHECK(tb.board.PlaceGroundArmorPiece(5, 2, HELMTYPE_NONE, SHIELDTYPE_DOOR, 1000, 20));
		GridItem* g = tb.board.GetActiveGroundArmorAt(5, 2);
		CHECK(g != nullptr);
		// Single-target 50 dmg destroys 20 HP Door with ZERO overflow into Pail (1000) or Cone (400)!
		CHECK(tb.board.DamageGroundArmor(g, 50, 0U, DamageTag::Normal, false, false));
		CHECK(g->mGroundArmor.mShieldHp == 0 && g->mGroundArmor.mHelmHp[1] == 1000 && g->mGroundArmor.mHelmHp[0] == 400);

		// Lone shield on tile (6, 2): bypass-shield single-target (lobber/Cactus/Reed) falls back and damages Door!
		CHECK(tb.board.PlaceGroundArmorPiece(6, 2, HELMTYPE_NONE, SHIELDTYPE_DOOR, 1000, 500));
		GridItem* gDoor = tb.board.GetActiveGroundArmorAt(6, 2);
		CHECK(tb.board.DamageGroundArmor(gDoor, 80, 1U << DAMAGE_BYPASSES_SHIELD, DamageTag::Normal, true, false));
		CHECK(gDoor->mGroundArmor.mShieldHp == 420);
	}

	// 2. Class A Lobbers (Cabbage/Melon) on Roof: slope col 2 lobber clears flat col 6 ground armor, straight shooter skips it.
	{
		TestBoard tb(app, BackgroundType::BACKGROUND_5_ROOF);
		CHECK(tb.board.PlaceGroundArmorPiece(6, 2, HELMTYPE_PAIL, SHIELDTYPE_NONE, 1000, 500));
		GridItem* g = tb.board.GetActiveGroundArmorAt(6, 2);
		auto& pea = tb.AddPlant(SEED_PEASHOOTER, 2, 2);
		auto& cabbage = tb.AddPlant(SEED_CABBAGEPULT, 2, 1);
		CHECK(pea.FindTargetGroundArmor(2, WEAPON_PRIMARY) == nullptr);
		CHECK(cabbage.FindTargetGroundArmor(2, WEAPON_PRIMARY) == g);

		// Fire cabbage at ground armor across roof slope and step flight until landing!
		cabbage.Fire(nullptr, 2, WEAPON_PRIMARY);
		CHECK(tb.board.mProjectiles.mSize == 1);
		for (int tick = 0; tick < 180 && tb.board.mProjectiles.mSize > 0; ++tick)
		{
			for (Projectile* p : tb.board.mProjectiles)
				if (!p->mDead) p->Update();
		}
		CHECK(g->mGroundArmor.mHelmHp[0] < 500); // Landed & dealt damage!
	}

	// 3. Melon incidental splash hits pre-existing 3x3 ground armor (all pieces) and does NOT splash newly dropped armor.
	{
		app.mAugmentTest.enemyHexes[size_t(EnemyHex::ArmorRelay)] = true;
		TestBoard tb(app, BackgroundType::BACKGROUND_1_DAY);
		CHECK(tb.board.PlaceGroundArmorPiece(6, 2, HELMTYPE_TRAFFIC_CONE, SHIELDTYPE_NONE, 400, 400));
		CHECK(tb.board.PlaceGroundArmorPiece(6, 2, HELMTYPE_NONE, SHIELDTYPE_DOOR, 1000, 500));
		GridItem* gPre = tb.board.GetActiveGroundArmorAt(6, 2);
		auto& z = tb.AddZombie(ZOMBIE_PAIL, 2, 5, 270);
		z.mBodyHealth = 10;
		z.mHelmType = HELMTYPE_PAIL;
		z.mHelmHealth = z.mHelmMaxHealth = 1000;
		auto& melon = tb.AddPlant(SEED_MELONPULT, 2, 1);
		melon.Fire(&z, 2, WEAPON_PRIMARY);
		for (int tick = 0; tick < 180 && tb.board.mProjectiles.mSize > 0; ++tick)
		{
			for (Projectile* p : tb.board.mProjectiles)
				if (!p->mDead) p->Update();
		}
		CHECK(gPre->mGroundArmor.mHelmHp[0] < 400 && gPre->mGroundArmor.mShieldHp < 500);
		app.mAugmentTest.enemyHexes.fill(false);
	}

	// 4. Class B short-range/local AOE: Puff/Fume/Gloom keep clearing nearby ground armor even when far zombie spawns at col 8!
	{
		TestBoard tb(app, BackgroundType::BACKGROUND_1_DAY);
		CHECK(tb.board.PlaceGroundArmorPiece(3, 2, HELMTYPE_PAIL, SHIELDTYPE_NONE, 1000, 500));
		CHECK(tb.board.PlaceGroundArmorPiece(4, 3, HELMTYPE_TRAFFIC_CONE, SHIELDTYPE_NONE, 400, 200));
		GridItem* gNear = tb.board.GetActiveGroundArmorAt(3, 2);
		GridItem* gDiag = tb.board.GetActiveGroundArmorAt(4, 3);
		auto& puff = tb.AddPlant(SEED_PUFFSHROOM, 2, 1);
		auto& fume = tb.AddPlant(SEED_FUMESHROOM, 2, 1);
		auto& gloom = tb.AddPlant(SEED_GLOOMSHROOM, 2, 3);
		auto& zFar = tb.AddZombie(ZOMBIE_NORMAL, 2, 8, 270); // Far away at col 8, outside all three plants' attack rects!
		CHECK(puff.FindTargetGroundArmor(2, WEAPON_PRIMARY) == gNear);
		CHECK(fume.FindTargetGroundArmor(2, WEAPON_PRIMARY) == gNear);
		CHECK(gloom.FindTargetGroundArmor(2, WEAPON_PRIMARY) == gNear || gloom.FindTargetGroundArmor(2, WEAPON_PRIMARY) == gDiag);
		zFar.mDead = true;
	}

	// 5. Bonk Choy + BonkMaster ("功夫大师") anti-farm: punches ground armor (all pieces) with ZERO energy gain!
	{
		const RelayPerkDefinition* masterPerk = nullptr;
		for (const auto& p : GetRelayPerkDefinitions())
			if (p.id == "bonkchoy-master")
				masterPerk = &p;
		app.mAugmentTest.perks.clear();
		app.ApplyAugmentTestPerks();
		if (masterPerk)
			app.AddRelayPerk(*masterPerk, RelayPerkQuality::Prismatic);

		TestBoard tb(app, BackgroundType::BACKGROUND_1_DAY);
		CHECK(tb.board.PlaceGroundArmorPiece(4, 2, HELMTYPE_TRAFFIC_CONE, SHIELDTYPE_NONE, 400, 400));
		CHECK(tb.board.PlaceGroundArmorPiece(4, 2, HELMTYPE_NONE, SHIELDTYPE_DOOR, 1000, 500));
		GridItem* g = tb.board.GetActiveGroundArmorAt(4, 2);
		auto& bonk = tb.AddPlant(SEED_BONKCHOY, 2, 3);
		bonk.mBonkEnergy = 0;
		for (int t = 0; t < 40; ++t)
			bonk.UpdateBonk(true);
		CHECK(g->mGroundArmor.mHelmHp[0] < 400 && g->mGroundArmor.mShieldHp < 500); // Hit ALL pieces!
		CHECK(bonk.mBonkEnergy == 0); // Strictly ZERO energy even with BonkMaster!
		CHECK(!bonk.BonkActive());    // Never triggers Flurry on ground armor!

		app.mAugmentTest.perks.clear();
		app.ApplyAugmentTestPerks();
	}

	// 6. Starfruit: detects ground armor on 5 rays, fires stars that hit it, does NOT charge 3-star gold volley.
	{
		TestBoard tb(app, BackgroundType::BACKGROUND_1_DAY);
		auto& star = tb.AddPlant(SEED_STARFRUIT, 2, 4);
		Reanimation* starReanim = app.AddReanimation(0.0f, 0.0f, 0, ReanimationType::REANIM_STARFRUIT);
		CHECK(starReanim != nullptr);
		star.mBodyReanimID = app.ReanimationGetID(starReanim);
		CHECK(!star.FindStarFruitTarget());
		// Armor on col 8, row 2 (far straight right) is NOT on Starfruit's 5 normal rays.
		CHECK(tb.board.PlaceGroundArmorPiece(8, 2, HELMTYPE_PAIL, SHIELDTYPE_NONE, 1000, 500));
		CHECK(!star.FindStarFruitTarget());
		// Armor on col 4, row 1 (straight up) IS on Starfruit's up ray!
		CHECK(tb.board.PlaceGroundArmorPiece(4, 1, HELMTYPE_TRAFFIC_CONE, SHIELDTYPE_NONE, 400, 200));
		GridItem* gUp = tb.board.GetActiveGroundArmorAt(4, 1);
		bool hasZombie = true;
		CHECK(star.FindStarFruitTarget(&hasZombie) && !hasZombie);
		star.LaunchStarFruit();
		CHECK(!star.mStarVolleyPending);
		star.StarFruitFire(false);
		for (int tick = 0; tick < 80; ++tick)
		{
			for (Projectile* p : tb.board.mProjectiles)
				if (!p->mDead) p->Update();
		}
		CHECK(gUp->mGroundArmor.mHelmHp[0] < 200);
	}

	// 7. Lightning Reed: chains ground armor when no zombie in window, does NOT advance mReedShotCounter, yields to zombie.
	{
		TestBoard tb(app, BackgroundType::BACKGROUND_1_DAY);
		CHECK(tb.board.PlaceGroundArmorPiece(4, 2, HELMTYPE_PAIL, SHIELDTYPE_NONE, 1000, 500));
		CHECK(tb.board.PlaceGroundArmorPiece(5, 2, HELMTYPE_NONE, SHIELDTYPE_DOOR, 1000, 500));
		GridItem* g1 = tb.board.GetActiveGroundArmorAt(4, 2);
		GridItem* g2 = tb.board.GetActiveGroundArmorAt(5, 2);
		auto& reed = tb.AddPlant(SEED_LIGHTNING_REED, 2, 2);
		reed.mLaunchCounter = 0;
		reed.mReedShotCounter = 0;
		for (int t = 0; t < 120; ++t)
			reed.UpdateLightningReed();
		CHECK(g1->mGroundArmor.mHelmHp[0] < 500 && g2->mGroundArmor.mShieldHp < 500);
		CHECK(reed.mReedShotCounter == 0); // No thunder counter farming!
	}

	// 8. Cattail: strict priority Balloon -> Ground Zombie anywhere -> Ground Armor anywhere; spike homes & hits armor.
	{
		TestBoard tb(app, BackgroundType::BACKGROUND_3_POOL);
		auto& cat = tb.AddPlant(SEED_CATTAIL, 2, 3);
		CHECK(tb.board.PlaceGroundArmorPiece(6, 0, HELMTYPE_PAIL, SHIELDTYPE_NONE, 1000, 500));
		GridItem* g = tb.board.GetActiveGroundArmorAt(6, 0);
		auto& zGround = tb.AddZombie(ZOMBIE_NORMAL, 5, 7, 270);
		auto& zBalloon = tb.AddZombie(ZOMBIE_BALLOON, 1, 7, 270);
		zBalloon.mZombiePhase = PHASE_BALLOON_FLYING;
		zBalloon.mAltitude = 25.0f;
		// Priority 1: Balloon Zombie.
		CHECK(cat.FindTargetZombie(2, WEAPON_PRIMARY) == &zBalloon);
		CHECK(cat.FindTargetGroundArmor(2, WEAPON_PRIMARY) == nullptr);
		// Priority 2: Ground Zombie anywhere on board.
		zBalloon.mDead = true;
		CHECK(cat.FindTargetZombie(2, WEAPON_PRIMARY) == &zGround);
		CHECK(cat.FindTargetGroundArmor(2, WEAPON_PRIMARY) == nullptr);
		// Priority 3: Ground Armor anywhere on board.
		zGround.mDead = true;
		CHECK(cat.FindTargetGroundArmor(2, WEAPON_PRIMARY) == g);

		// Fire homing spike and step until it hits ground armor at (6, 0)!
		cat.Fire(nullptr, 2, WEAPON_PRIMARY);
		CHECK(tb.board.mProjectiles.mSize == 1);
		for (int tick = 0; tick < 300 && tb.board.mProjectiles.mSize > 0; ++tick)
		{
			for (Projectile* p : tb.board.mProjectiles)
				if (!p->mDead) p->Update();
		}
		CHECK(g->mGroundArmor.mHelmHp[0] < 500);
	}

	// 9. Class D exempt plants never target ground armor.
	{
		TestBoard tb(app, BackgroundType::BACKGROUND_1_DAY);
		CHECK(tb.board.PlaceGroundArmorPiece(4, 2, HELMTYPE_PAIL, SHIELDTYPE_NONE, 1000, 500));
		for (SeedType exempt : {SEED_SQUASH, SEED_CHOMPER, SEED_POTATOMINE, SEED_CHERRYBOMB, SEED_JALAPENO,
			SEED_DOOMSHROOM, SEED_ICESHROOM, SEED_COBCANNON, SEED_HYPNOSHROOM, SEED_SPIKEWEED, SEED_SPIKEROCK})
		{
			auto& p = tb.AddPlant(exempt, 2, 3);
			CHECK(p.FindTargetGroundArmor(2, WEAPON_PRIMARY) == nullptr);
		}
	}

	app.mAugmentTest.enemyHexes.fill(false);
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

	TestGridItemCapacitySearchPlantingAndPoolSinking(*app);
	std::puts("TestGridItemCapacitySearchPlantingAndPoolSinking passed");
	TestGroundArmorDamageTargetingProjectilesAndMagnet(*app);
	std::puts("TestGroundArmorDamageTargetingProjectilesAndMagnet passed");
	TestPickupWhitelistScoreLockBuffsAndSecondhand(*app);
	std::puts("TestPickupWhitelistScoreLockBuffsAndSecondhand passed");
	TestImpAirPickupEggAndBounceGuards(*app);
	std::puts("TestImpAirPickupEggAndBounceGuards passed");
	TestEndToEndDeathAoeSuppressionAndSandboxSpawn(*app);
	std::puts("TestEndToEndDeathAoeSuppressionAndSandboxSpawn passed");
	TestCodeReviewHardeningAndFixes(*app);
	std::puts("TestCodeReviewHardeningAndFixes passed");
	TestBurnSplitAndBaseHp(*app);
	std::puts("TestBurnSplitAndBaseHp passed");
	TestPermanentDropThresholdHalfHpAndRelayGate(*app);
	std::puts("TestPermanentDropThresholdHalfHpAndRelayGate passed");
	TestAllPlantsGroundArmorCleanupAndAntiFarm(*app);
	std::puts("TestAllPlantsGroundArmorCleanupAndAntiFarm passed");

	app->mPlayerInfo = nullptr;
	Sexy::IMAGE_SEEDBANK = nullptr;
	app.reset();
	gLawnApp = nullptr;
	std::puts("EnemyHexBatch2Tests: 9 test suites passed. All 9 entity sizes + GridItem offsetof verified (+0B net).");
	return 0;
}
