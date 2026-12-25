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
#include "Lawn/System/PlayerInfo.h"
#include "Lawn/Zombie.h"
#include "Lawn/Projectile.h"
#include "Lawn/Coin.h"
#include "Lawn/GridItem.h"
#include "Lawn/LawnMower.h"
#include "PvzpLib/Reanimator.h"
#include "Lawn/System/AugmentTest.h"
#include "Lawn/System/EnemyHex.h"
#include "Lawn/System/ScoreModeRules.h"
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

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "failed at line %d: %s\n", __LINE__, #x); std::abort(); } } while (false)

static_assert(sizeof(Board) == 93952);
static_assert(sizeof(Plant) == 832);
static_assert(sizeof(Zombie) == 1224);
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

	// Explosion 1800 -> ExplResist 55% * GlobalDR 25% -> 607 on BOTH shield (925->318) and outer helm (850->243).
	CHECK(tb.board.DamageGroundArmor(g, 1800, 1U << DAMAGE_EXPLOSION, DamageTag::Explosive, false, true));
	CHECK(g->mGroundArmor.mShieldHp == 318 && g->mGroundArmor.mHelmHp[1] == 243 && g->mGroundArmor.mHelmHp[0] == 400);

	// Enemy Jack-in-the-Box (theSource == SEED_NONE) in KillAllZombiesInRadius must NOT damage ground armor!
	tb.board.KillAllZombiesInRadius(2, tb.board.GridToPixelX(5, 2) + 40, tb.board.GridToPixelY(5, 2) + 50,
		115, 1, true, 255, 1800, SEED_NONE);
	CHECK(g->mGroundArmor.mShieldHp == 318 && g->mGroundArmor.mHelmHp[1] == 243);

	// 3. Targeting: straight shooter targets ground armor ONLY when no zombie in row; lobber/bonk/cattail/chomper/squash ignore it.
	auto& pea = tb.AddPlant(SEED_PEASHOOTER, 2, 1);
	auto& cabbage = tb.AddPlant(SEED_CABBAGEPULT, 2, 0);
	auto& chomper = tb.AddPlant(SEED_CHOMPER, 2, 4);
	auto& bonk = tb.AddPlant(SEED_BONKCHOY, 2, 4);
	CHECK(pea.FindTargetGroundArmor(2, PlantWeapon::WEAPON_PRIMARY) == g);
	CHECK(cabbage.FindTargetGroundArmor(2, PlantWeapon::WEAPON_PRIMARY) == nullptr);
	CHECK(chomper.FindTargetGroundArmor(2, PlantWeapon::WEAPON_PRIMARY) == nullptr);
	CHECK(bonk.FindTargetGroundArmor(2, PlantWeapon::WEAPON_PRIMARY) == nullptr);

	// Add a zombie in row 2 -> straight shooter yields to zombie (FindTargetGroundArmor returns nullptr).
	auto& zInRow = tb.AddZombie(ZOMBIE_NORMAL, 2, 7);
	CHECK(pea.FindTargetGroundArmor(2, PlantWeapon::WEAPON_PRIMARY) == nullptr);
	zInRow.mDead = true;
	CHECK(pea.FindTargetGroundArmor(2, PlantWeapon::WEAPON_PRIMARY) == g);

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

	// 5. Fume-shroom / Gloom-shroom hit ground armor (bypassing shield), while Spikeweed/Spikerock do NOT!
	{
		auto& fume = tb.AddPlant(SEED_FUMESHROOM, 2, 3);
		auto& spike = tb.AddPlant(SEED_SPIKEWEED, 2, 5);
		const int outerBefore = g->mGroundArmor.mHelmHp[1];
		const int shieldBeforeFume = g->mGroundArmor.mShieldHp;
		spike.DoRowAreaDamage(100, 0U);
		CHECK(g->mGroundArmor.mHelmHp[1] == outerBefore && g->mGroundArmor.mShieldHp == shieldBeforeFume);
		fume.DoRowAreaDamage(100, 0U);
		CHECK(g->mGroundArmor.mHelmHp[1] < outerBefore && g->mGroundArmor.mShieldHp == shieldBeforeFume);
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

	// 1. Gargantuar, Zomboni, and mPrototypeBoss != 0 are strictly blocked from pickup.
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
		zProto.mPrototypeBoss = 1;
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

	// 3. Verify 1% air pickup eventually succeeds across repeated fresh flights and locks score + marks secondhand + bit 9.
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
				CHECK(imp.mArmorPickupSpeedTicks == 300);
				picked = true;
			}
		}
		CHECK(picked);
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
	ReanimatorTrack tracks[4]{};
	ReanimatorTransform frames[4][2]{};

	explicit ScopedHeadlessFxStubs(LawnApp& theApp)
		: app(theApp), params(static_cast<size_t>(ReanimationType::NUM_REANIMS))
	{
		const char* names[4] = {"anim_walk", "anim_walk2", "anim_idle", "anim_death"};
		for (int i = 0; i < 4; ++i)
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
			gReanimatorDefArray[i].mTracks = {tracks, 4};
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
			g->mGroundArmor.mShieldHp == g->mGroundArmor.mShieldMaxHp);
	}

	// 2. Fire Burn DOT kill of Buckethead Zombie (passes through <1/3 HP DropLoot -> mDroppedLoot==true).
	{
		TestBoard tb(app, BackgroundType::BACKGROUND_1_DAY);
		auto& z = tb.AddZombie(ZOMBIE_PAIL, 1, 4, 270);
		z.mHelmType = HELMTYPE_PAIL;
		z.mHelmHealth = z.mHelmMaxHealth = 1100;
		z.ApplyElementDamage(200, SEED_PEASHOOTER, -1, ElementType::Fire);
		CHECK(!z.mHasHead && z.mDroppedLoot && z.mBodyHealth == 70 && z.mHelmHealth == 1100);
		z.ApplyElementDamage(100, SEED_PEASHOOTER, -1, ElementType::Fire);
		GridItem* g = tb.board.GetActiveGroundArmorAt(4, 1);
		CHECK(g != nullptr && g->mGroundArmor.mHelmType[0] == HELMTYPE_PAIL &&
			g->mGroundArmor.mHelmHp[0] == g->mGroundArmor.mHelmMaxHp[0]);
	}

	// 3. Cherry Bomb & Jalapeno do not evaporate newly-dropped armor, and protect same-tile stacking.
	{
		// 3a. Pre-existing old Cone (370 HP) destroyed first; newly-killed Buckethead drops full-HP Pail unscathed.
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
			g->mGroundArmor.mHelmHp[0] == g->mGroundArmor.mHelmMaxHp[0]);
	}
	{
		// 3b. Pre-existing high-HP Football (2500 HP) takes 1800 -> 700; new Pail stacks on same tile at FULL HP.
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
			g->mGroundArmor.mHelmHp[1] == g->mGroundArmor.mHelmMaxHp[1]);
	}
	{
		// 3c. Jalapeno BurnRow kills ScreenDoor Zombie: newly-dropped Door survives at full HP.
		TestBoard tb(app, BackgroundType::BACKGROUND_1_DAY);
		auto& jalapeno = tb.AddPlant(SEED_JALAPENO, 2, 2);
		auto& z = tb.AddZombie(ZOMBIE_DOOR, 2, 6, 270);
		z.mShieldType = SHIELDTYPE_DOOR;
		z.mShieldHealth = z.mShieldMaxHealth = 1100;
		jalapeno.BurnRow(2, false);
		GridItem* g = tb.board.GetActiveGroundArmorAt(6, 2);
		CHECK(g != nullptr && g->mGroundArmor.mShieldType == SHIELDTYPE_DOOR &&
			g->mGroundArmor.mShieldHp == g->mGroundArmor.mShieldMaxHp);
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

		// 6a. Charmed Buckethead dying with ArmorRelay ON drops full-HP Pail.
		auto& zCharmedDrop = tb.AddZombie(ZOMBIE_PAIL, 1, 4, 270);
		zCharmedDrop.mMindControlled = true;
		zCharmedDrop.mHelmType = HELMTYPE_PAIL;
		zCharmedDrop.mHelmHealth = zCharmedDrop.mHelmMaxHealth = 1100;
		zCharmedDrop.ApplyElementDamage(200, SEED_PEASHOOTER, -1, ElementType::Fire);
		zCharmedDrop.ApplyElementDamage(100, SEED_PEASHOOTER, -1, ElementType::Fire);
		GridItem* gDrop = tb.board.GetActiveGroundArmorAt(4, 1);
		CHECK(gDrop != nullptr && gDrop->mGroundArmor.mHelmType[0] == HELMTYPE_PAIL &&
			gDrop->mGroundArmor.mHelmHp[0] == gDrop->mGroundArmor.mHelmMaxHp[0]);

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

	app->mPlayerInfo = nullptr;
	Sexy::IMAGE_SEEDBANK = nullptr;
	app.reset();
	gLawnApp = nullptr;
	std::puts("EnemyHexBatch2Tests: 5 test suites passed. All 9 entity sizes + GridItem offsetof verified (+0B net).");
	return 0;
}
