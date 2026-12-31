// Standalone Windows Release unit tests for Zombie Hard-CC Immunity (霸体):
// - 9-entity sizeof zero-growth & GridItem offsetof baseline
// - Normal (6s) & Elite (9s) trigger thresholds, overlapping-CC single-count, instant break-free
// - 2.0s quiet decay delay + 1.5s/s linear decay + re-CC interruption + auto-cleanup
// - Heavy Tenacity 45% duration reduction nominal compensation (anti-inversion)
// - Immunity blocks Freeze / Butter / PlantStun / ShockParalyze with 0.9s popup throttle
// - Immunity preserves regular slows, 4-element buildup, 2.5x Melt, Shock overload dmg/vuln,
//   Frost-Poison dmg/poison, and active-Ice decay to Fatigue
// - UnyieldingMarch short-circuit, MindControl clear, Boss/Puppeteer/Vehicle/JackPopping/BlindBox/VaseDrop exemptions,
//   Solo Adventure isolation, cross-seat reset & full side-table cleanup
#include "Lawn/Board.h"
#include "Lawn/Challenge.h"
#include "Lawn/Plant.h"
#include "Lawn/SeedPacket.h"
#include "Lawn/Zombie.h"
#include "Lawn/Projectile.h"
#include "Lawn/Coin.h"
#include "Lawn/GridItem.h"
#include "Lawn/LawnMower.h"
#include "PvzpLib/Reanimator.h"
#include "Lawn/System/EnemyHex.h"
#include "Lawn/System/EgyptSandstormSystem.h"
#include "Lawn/System/PlayerInfo.h"
#include "Lawn/System/WeatherOverlaySystem.h"
#include "Lawn/System/ZombieCcImmunitySideTable.h"
#include "LawnApp.h"
#include "Resources.h"
#include "graphics/Image.h"
#include "PvzpLib/Attachment.h"
#include "PvzpLib/Trail.h"
#include "PvzpLib/PvzpParticle.h"
#include "PvzpLib/EffectSystem.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <memory>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "ZombieCcImmunityTests failed at line %d: %s\n", __LINE__, #x); std::abort(); } } while (false)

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
			board.mPlantRow[r] = PlantRowType::PLANTROW_NORMAL;
	}
	~TestBoard()
	{
		ZombieCcImmunitySideTable::ClearBoard(&board);
		board.mApp->mBoard = nullptr;
	}

	static void InitZombieFields(Board& b, Zombie& z, ZombieType type, int hp)
	{
		z.mBoard = &b;
		z.mApp = b.mApp;
		z.mZombieType = type;
		z.mZombiePhase = ZombiePhase::PHASE_ZOMBIE_NORMAL;
		z.mZombieHeight = ZombieHeight::HEIGHT_ZOMBIE_NORMAL;
		z.mRow = 1;
		z.mPosX = 400.0f;
		z.mPosY = 180.0f;
		z.mX = 400;
		z.mY = 180;
		z.mWidth = 100;
		z.mHeight = 115;
		z.mZombieRect = Rect(36, 0, 42, 115);
		z.mZombieAttackRect = Rect(50, 0, 20, 115);
		z.mHasHead = true;
		z.mHasArm = true;
		z.mDead = false;
		z.mMindControlled = false;
		z.mIsBlindBox = false;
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
		z.mFlyingHealth = 0;
		z.mFlyingMaxHealth = 0;
		z.mBodyReanimID = REANIMATIONID_NULL;
		z.mMoweredReanimID = REANIMATIONID_NULL;
		z.mSpecialHeadReanimID = REANIMATIONID_NULL;
		z.mZombatarHeadReanimID = REANIMATIONID_NULL;
		z.mAttachmentID = ATTACHMENTID_NULL;
		z.mRelatedZombieID = ZOMBIEID_NULL;
		for (int i = 0; i < MAX_ZOMBIE_FOLLOWERS; ++i)
			z.mFollowerZombieID[i] = ZOMBIEID_NULL;
		z.mChilledCounter = 0;
		z.mButteredCounter = 0;
		z.mIceTrapCounter = 0;
		z.mCorrodedTimer = 0;
		z.mPhaseCounter = 0;
		z.mGroanCounter = 9999;
		z.mAllyThrowCooldown = 0;
		z.mFromWave = 1;
		z.mZombieAge = 10;
		z.mAltitude = 0.0f;
		z.mVelX = 0.25f;
		z.mFrame = 1;
		z.mScaleZombie = 1.0f;
		z.mOriginalAnimRate = 12.0f;
		z.mBodyHealth = hp;
		z.mBodyMaxHealth = hp;
		z.mEnemyHexInitialMaxHealth = hp;
		z.mEnemyHexInitialPoints = 1;
	}

	Zombie& AddZombie(ZombieType type, int hp = 2000)
	{
		auto& z = *board.mZombies.DataArrayAlloc();
		InitZombieFields(board, z, type, hp);
		return z;
	}
};

void StepCcTick(Zombie& z)
{
	++z.mZombieAge;
	ZombieCcImmunitySideTable::TickZombie(z);
}

void TestNormalAndEliteTriggerAndInstantBreakFree(LawnApp& app)
{
	app.mAugmentTestActive = true;
	app.mGameMode = GAMEMODE_ADVENTURE;
	app.mAugmentTest.enemyHexes.fill(false);
	TestBoard tb(app);

	// 1. Normal zombie: overlapping all 4 hard-CC timers on the same tick only counts ONCE (0.01s/tick).
	auto& normal = tb.AddZombie(ZOMBIE_NORMAL, 2000);
	normal.mIceTrapCounter = 1000;
	normal.mButteredCounter = 1000;
	normal.mPlantStunTimer = 1000;
	normal.mElementReactions.mShockParalyzeTimer = 70;

	for (int i = 0; i < 799; ++i)
	{
		StepCcTick(normal);
		CHECK(!ZombieCcImmunitySideTable::IsImmune(normal));
	}
	const auto* stBefore = ZombieCcImmunitySideTable::TryGet(normal);
	CHECK(stBefore != nullptr && std::abs(stBefore->accumSec - 7.99) < 1e-4);

	// Tick 800 hits 8.00s -> triggers 6.0s (600 ticks) immunity, clears ALL 4 hard-CC timers immediately, spawns "霸体" popup.
	StepCcTick(normal);
	CHECK(ZombieCcImmunitySideTable::IsImmune(normal));
	CHECK(normal.mIceTrapCounter == 0);
	CHECK(normal.mButteredCounter == 0);
	CHECK(normal.mPlantStunTimer == 0);
	CHECK(normal.mElementReactions.mShockParalyzeTimer == 0);
	CHECK(!normal.IsImmobilizied());
	const auto* stAfter = ZombieCcImmunitySideTable::TryGet(normal);
	CHECK(stAfter != nullptr && stAfter->immuneTicks == 600 && stAfter->accumSec == 0.0);
	CHECK(ZombieCcImmunitySideTable::BoardPopupCount(&tb.board) == 1);

	// 2. Elite zombie (Football & Gargantuar): 8.0s trigger -> 9.0s (900 ticks) duration.
	auto& football = tb.AddZombie(ZOMBIE_FOOTBALL, 3000);
	CHECK(football.IsEliteOrGiant());
	football.mButteredCounter = 1000;
	for (int i = 0; i < 800; ++i)
		StepCcTick(football);
	CHECK(ZombieCcImmunitySideTable::IsImmune(football));
	CHECK(football.mButteredCounter == 0);
	const auto* stElite = ZombieCcImmunitySideTable::TryGet(football);
	CHECK(stElite != nullptr && stElite->immuneTicks == 900);

	auto& garg = tb.AddZombie(ZOMBIE_GARGANTUAR, 5000);
	CHECK(garg.IsEliteOrGiant());
	garg.mPlantStunTimer = 1000;
	for (int i = 0; i < 800; ++i)
		StepCcTick(garg);
	CHECK(ZombieCcImmunitySideTable::IsImmune(garg));
	CHECK(garg.mPlantStunTimer == 0);
	CHECK(ZombieCcImmunitySideTable::TryGet(garg)->immuneTicks == 900);

	tb.board.mZombies.DataArrayFreeAll();
	ZombieCcImmunitySideTable::ClearBoard(&tb.board);
	app.mAugmentTestActive = false;
}

void TestDecayDelayAndReCcInterrupt(LawnApp& app)
{
	app.mAugmentTestActive = true;
	app.mGameMode = GAMEMODE_ADVENTURE;
	app.mAugmentTest.enemyHexes.fill(false);
	TestBoard tb(app);

	auto& z = tb.AddZombie(ZOMBIE_NORMAL);
	z.mPlantStunTimer = 400;
	for (int i = 0; i < 400; ++i)
		StepCcTick(z);
	z.mPlantStunTimer = 0;
	CHECK(std::abs(ZombieCcImmunitySideTable::TryGet(z)->accumSec - 4.0) < 1e-4);

	// 200 quiet ticks (2.0s delay): accum must remain 4.0s.
	for (int i = 0; i < 200; ++i)
		StepCcTick(z);
	CHECK(std::abs(ZombieCcImmunitySideTable::TryGet(z)->accumSec - 4.0) < 1e-4);

	// Next 100 quiet ticks (1.0s at 1.5s/s): decays from 4.0s to 2.5s.
	for (int i = 0; i < 100; ++i)
		StepCcTick(z);
	CHECK(std::abs(ZombieCcImmunitySideTable::TryGet(z)->accumSec - 2.5) < 1e-3);

	// Re-applying CC interrupts decay and resets quietSec to 0.
	z.mButteredCounter = 50;
	for (int i = 0; i < 50; ++i)
		StepCcTick(z);
	z.mButteredCounter = 0;
	const auto* mid = ZombieCcImmunitySideTable::TryGet(z);
	CHECK(mid != nullptr && std::abs(mid->accumSec - 3.0) < 1e-3 && mid->quietSec == 0.0);

	// Full decay: 200 delay ticks + 200 decay ticks (3.0 / 1.5 = 2.0s) -> entry auto-erased.
	for (int i = 0; i < 405; ++i)
		StepCcTick(z);
	CHECK(ZombieCcImmunitySideTable::TryGet(z) == nullptr);
	CHECK(ZombieCcImmunitySideTable::BoardEntryCount(&tb.board) == 0);

	tb.board.mZombies.DataArrayFreeAll();
	app.mAugmentTestActive = false;
}

void TestHeavyTenacityCompensation(LawnApp& app)
{
	app.mAugmentTestActive = true;
	app.mGameMode = GAMEMODE_ADVENTURE;
	app.mAugmentTest.enemyHexes.fill(false);
	app.mAugmentTest.enemyHexes[static_cast<size_t>(EnemyHex::HeavyTenacity)] = true;
	TestBoard tb(app);

	auto& z = tb.AddZombie(ZOMBIE_NORMAL);
	CHECK(z.HasEnemyHex(EnemyHex::HeavyTenacity));
	CHECK(z.EnemyHexControlDuration(200) == 110); // 45% reduction -> 55% remaining

	// 4 consecutive 2.0s freezes shortened to 110 ticks each = 440 ticks total.
	// With nominal compensation (0.01 / 0.55 per tick), tick 440 reaches exact 8.0s and triggers!
	z.mIceTrapCounter = 500;
	for (int i = 0; i < 439; ++i)
	{
		StepCcTick(z);
		CHECK(!ZombieCcImmunitySideTable::IsImmune(z));
	}
	StepCcTick(z);
	CHECK(ZombieCcImmunitySideTable::IsImmune(z));
	CHECK(z.mIceTrapCounter == 0);

	tb.board.mZombies.DataArrayFreeAll();
	ZombieCcImmunitySideTable::ClearBoard(&tb.board);
	app.mAugmentTest.enemyHexes.fill(false);
	app.mAugmentTestActive = false;
}

void TestImmunityBlockingPopupThrottleSlowAndElementReactions(LawnApp& app)
{
	app.mAugmentTestActive = true;
	app.mGameMode = GAMEMODE_ADVENTURE;
	app.mAugmentTest.enemyHexes.fill(false);
	TestBoard tb(app);

	auto& z = tb.AddZombie(ZOMBIE_NORMAL, 5000);
	z.mPlantStunTimer = 900;
	for (int i = 0; i < 800; ++i)
		StepCcTick(z);
	CHECK(ZombieCcImmunitySideTable::IsImmune(z));
	// Trigger frame itself has popupCooldownTicks > 0 so an immediate hard-CC hit does NOT overlap "免疫" onto "霸体".
	CHECK(ZombieCcImmunitySideTable::BoardPopupCount(&tb.board) == 1);
	CHECK(!z.ApplyButter());
	CHECK(z.mButteredCounter == 0);
	z.ApplyPlantStun(50);
	CHECK(z.mPlantStunTimer == 0);
	CHECK(ZombieCcImmunitySideTable::BoardPopupCount(&tb.board) == 1);

	// Advance 90 ticks so both the initial trigger popup expires and the trigger popup cooldown finishes.
	for (int i = 0; i < 90; ++i)
	{
		StepCcTick(z);
		ZombieCcImmunitySideTable::TickBoardPopups(tb.board);
	}
	CHECK(ZombieCcImmunitySideTable::BoardPopupCount(&tb.board) == 0);

	// 1. Blocked Butter spawns 1 "免疫" popup, rapid follow-up PlantStun/Freeze within 0.9s is throttled.
	CHECK(!z.ApplyButter());
	CHECK(z.mButteredCounter == 0);
	CHECK(ZombieCcImmunitySideTable::BoardPopupCount(&tb.board) == 1);

	z.ApplyPlantStun(100);
	CHECK(z.mPlantStunTimer == 0);
	z.StartTimedFreeze(200);
	CHECK(z.mIceTrapCounter == 0);
	CHECK(ZombieCcImmunitySideTable::BoardPopupCount(&tb.board) == 1); // still throttled!

	// Advance 89 ticks -> still throttled; tick 90 -> cooldown expires and next block spawns a 2nd popup.
	for (int i = 0; i < 89; ++i)
		StepCcTick(z);
	z.ApplyPlantStun(50);
	CHECK(z.mPlantStunTimer == 0);
	CHECK(ZombieCcImmunitySideTable::BoardPopupCount(&tb.board) == 1);

	StepCcTick(z); // tick 90: popupCooldownTicks reaches 0
	z.ApplyPlantStun(50);
	CHECK(z.mPlantStunTimer == 0);
	CHECK(ZombieCcImmunitySideTable::BoardPopupCount(&tb.board) == 2);

	// 2. Regular slows still work during CC immunity.
	z.ApplyChillForTicks(300, false);
	CHECK(z.mChilledCounter == 300);

	// 3. Ice gauge still fills to 100% -> Active Ice without freeze -> Fire triggers 2.5x Melt!
	CHECK(z.AddElement(ElementType::Ice, 100, SEED_SNOWPEA, -1));
	CHECK(z.mElement.IsActive(ElementType::Ice));
	CHECK(z.mIceTrapCounter == 0); // hard freeze blocked!
	const int hpBeforeMelt = z.mBodyHealth;
	z.TakeDamage(100, 1U << DamageFlags::DAMAGE_BYPASSES_SHIELD, SEED_TORCHWOOD, DamageTag::Fire);
	CHECK(z.mBodyHealth == hpBeforeMelt - 250); // exact 2.5x Melt!
	CHECK(z.mElement.state == ElementState::Fatigue);

	// Clear fatigue and verify active Ice on CC-immune zombie decays cleanly into Fatigue (no infinite hang).
	z.mElement = {};
	z.mElementSlots[0] = {};
	z.mElementSlots[1] = {};
	CHECK(z.AddElement(ElementType::Ice, 100, SEED_SNOWPEA, -1));
	CHECK(z.mElement.IsActive(ElementType::Ice) && z.mIceTrapCounter == 0);
	for (int i = 0; i < ZombieElementComponent::IceDuration; ++i)
		z.UpdateElement();
	CHECK(z.mElement.state == ElementState::Fatigue);

	// 4. Shock Overload still deals 80 piercing damage + applies 400-tick Shocked Vulnerability,
	//    while blocking only mShockParalyzeTimer!
	const int hpBeforeShock = z.mBodyHealth;
	z.TriggerShockOverload(SEED_STARFRUIT, -1, 100, 1.0, false);
	CHECK(z.mBodyHealth == hpBeforeShock - 80);
	CHECK(z.mElementReactions.mShockedVulnTimer == ZombieElementComponent::ShockVulnTicks);
	CHECK(z.mElementReactions.mShockParalyzeTimer == 0);

	// 5. Frost-Poison reaction triggered by Poison still deals damage + activates Poison, blocking only 150-tick freeze.
	z.mElement = {};
	z.mElementReactions.mFrostPoisonCd = 0;
	const int hpBeforeFp = z.mBodyHealth;
	CHECK(z.TryTriggerReactionPair(ElementType::Ice, ElementType::Poison, ElementType::Poison, false, SEED_FUMESHROOM, -1));
	CHECK(z.mBodyHealth < hpBeforeFp);
	CHECK(z.mElement.IsActive(ElementType::Poison));
	CHECK(z.mIceTrapCounter == 0);

	tb.board.mZombies.DataArrayFreeAll();
	ZombieCcImmunitySideTable::ClearBoard(&tb.board);
	app.mAugmentTestActive = false;
}

void TestExemptionsIsolationAndCleanup(LawnApp& app)
{
	app.mAugmentTestActive = true;
	app.mGameMode = GAMEMODE_ADVENTURE;
	app.mAugmentTest.enemyHexes.fill(false);

	{
		TestBoard tb(app);

		// 1. UnyieldingMarch short-circuits and clears any existing state.
		auto& zUnyield = tb.AddZombie(ZOMBIE_NORMAL);
		zUnyield.mPlantStunTimer = 100;
		StepCcTick(zUnyield);
		CHECK(ZombieCcImmunitySideTable::TryGet(zUnyield) != nullptr);
		app.mAugmentTest.enemyHexes[static_cast<size_t>(EnemyHex::UnyieldingMarch)] = true;
		StepCcTick(zUnyield);
		CHECK(ZombieCcImmunitySideTable::TryGet(zUnyield) == nullptr);
		CHECK(!ZombieCcImmunitySideTable::IsImmune(zUnyield));
		app.mAugmentTest.enemyHexes[static_cast<size_t>(EnemyHex::UnyieldingMarch)] = false;

		// 2. MindControlled clears active state and never accumulates.
		auto& zCharm = tb.AddZombie(ZOMBIE_NORMAL);
		zCharm.mPlantStunTimer = 900;
		for (int i = 0; i < 800; ++i)
			StepCcTick(zCharm);
		CHECK(ZombieCcImmunitySideTable::IsImmune(zCharm));
		zCharm.StartMindControlled();
		CHECK(zCharm.mMindControlled);
		CHECK(ZombieCcImmunitySideTable::TryGet(zCharm) == nullptr);
		zCharm.mPlantStunTimer = 100;
		StepCcTick(zCharm);
		CHECK(ZombieCcImmunitySideTable::TryGet(zCharm) == nullptr);

		// 3. Exempt types & phases: Boss, Puppeteer, Puppet, Zamboni, Catapult, Jack POPPING, BlindBox, VaseDrop.
		const ZombieType exemptTypes[] = {
			ZOMBIE_BOSS, ZOMBIE_PUPPETEER, ZOMBIE_PUPPET, ZOMBIE_ZAMBONI, ZOMBIE_CATAPULT
		};
		for (ZombieType t : exemptTypes)
		{
			auto& ze = tb.AddZombie(t);
			ze.mPlantStunTimer = 900;
			for (int i = 0; i < 10; ++i)
				StepCcTick(ze);
			CHECK(ZombieCcImmunitySideTable::TryGet(ze) == nullptr);
		}

		auto& jack = tb.AddZombie(ZOMBIE_JACK_IN_THE_BOX);
		jack.mZombiePhase = PHASE_JACK_IN_THE_BOX_RUNNING;
		jack.mPlantStunTimer = 900;
		for (int i = 0; i < 800; ++i)
			StepCcTick(jack);
		CHECK(ZombieCcImmunitySideTable::IsImmune(jack));
		jack.mZombiePhase = PHASE_JACK_IN_THE_BOX_POPPING;
		StepCcTick(jack);
		CHECK(ZombieCcImmunitySideTable::TryGet(jack) == nullptr);

		auto& blind = tb.AddZombie(ZOMBIE_NORMAL);
		blind.mIsBlindBox = true;
		blind.mPlantStunTimer = 100;
		StepCcTick(blind);
		CHECK(ZombieCcImmunitySideTable::TryGet(blind) == nullptr);

		auto& vase = tb.AddZombie(ZOMBIE_NORMAL);
		vase.mFromWave = Zombie::ZOMBIE_WAVE_VASE_DROP;
		vase.mPlantStunTimer = 100;
		StepCcTick(vase);
		CHECK(ZombieCcImmunitySideTable::TryGet(vase) == nullptr);

		// 4. Solo Adventure isolation (UsesRelayCombatRules() == false).
		app.mAugmentTestActive = false;
		auto& solo = tb.AddZombie(ZOMBIE_NORMAL);
		solo.mPlantStunTimer = 900;
		for (int i = 0; i < 800; ++i)
			StepCcTick(solo);
		CHECK(ZombieCcImmunitySideTable::TryGet(solo) == nullptr);
		CHECK(!ZombieCcImmunitySideTable::IsImmune(solo));

		// 5. Cross-seat relay reset & DieNoLoot / ProcessDeleteQueue cleanup.
		app.mAugmentTestActive = true;
		auto& sender = tb.AddZombie(ZOMBIE_NORMAL);
		sender.mPlantStunTimer = 900;
		for (int i = 0; i < 800; ++i)
			StepCcTick(sender);
		CHECK(ZombieCcImmunitySideTable::IsImmune(sender));
		// Sender zombie leaves board -> DieNoLoot + ProcessDeleteQueue frees it.
		sender.DieNoLoot();
		tb.board.ProcessDeleteQueue();
		CHECK(ZombieCcImmunitySideTable::BoardEntryCount(&tb.board) == 0);

		// Receiver spawns fresh zombie (even reusing the same DataArray slot/ZombieID) -> starts completely clean!
		auto& receiver = tb.AddZombie(ZOMBIE_NORMAL);
		CHECK(ZombieCcImmunitySideTable::TryGet(receiver) == nullptr);
		CHECK(!ZombieCcImmunitySideTable::IsImmune(receiver));

		tb.board.mZombies.DataArrayFreeAll();
	}

	// Board destructor cleaned up everything cleanly.
	CHECK(ZombieCcImmunitySideTable::TotalEntryCount() == 0);
	app.mAugmentTestActive = false;
}

void TestUnscaledStunVsScaledStunUnderHeavyTenacity(LawnApp& app)
{
	app.mAugmentTestActive = true;
	app.mGameMode = GAMEMODE_ADVENTURE;
	app.mAugmentTest.enemyHexes.fill(false);
	app.mAugmentTest.enemyHexes[static_cast<size_t>(EnemyHex::HeavyTenacity)] = true;
	TestBoard tb(app);

	auto stepWithPlantStun = [](Zombie& z, int ticks) {
		for (int i = 0; i < ticks; ++i)
		{
			StepCcTick(z);
			if (z.mPlantStunTimer > 0)
				--z.mPlantStunTimer;
		}
	};

	// 1. Pure unscaled stun (e.g. Blover sandstorm counter / Tallnut imp intercept / reflected paralysis)
	//    accumulates at 1.0x (1.50s), NOT 1.82x (2.727s).
	auto& zUnscaled = tb.AddZombie(ZOMBIE_NORMAL);
	zUnscaled.ApplyPlantStun(150, false);
	CHECK(zUnscaled.mPlantStunTimer == 150);
	stepWithPlantStun(zUnscaled, 150);
	CHECK(zUnscaled.mPlantStunTimer == 0);
	CHECK(!ZombieCcImmunitySideTable::IsImmune(zUnscaled));
	const auto* stUnscaled = ZombieCcImmunitySideTable::TryGet(zUnscaled);
	CHECK(stUnscaled != nullptr && std::abs(stUnscaled->accumSec - 1.50) < 1e-4);
	CHECK(stUnscaled->scaledPlantStunTicks == 0);

	// 2. Default scaled stun (theUseEnemyHexModifiers = true): 150 -> 82 ticks, compensated by /0.55 (~1.4909s).
	auto& zScaled = tb.AddZombie(ZOMBIE_NORMAL);
	zScaled.ApplyPlantStun(150, true);
	CHECK(zScaled.mPlantStunTimer == 82);
	stepWithPlantStun(zScaled, 82);
	CHECK(zScaled.mPlantStunTimer == 0);
	const auto* stScaled = ZombieCcImmunitySideTable::TryGet(zScaled);
	CHECK(stScaled != nullptr && std::abs(stScaled->accumSec - (82.0 * 0.01 / 0.55)) < 1e-4);
	CHECK(stScaled->scaledPlantStunTicks == 0);

	// 3. Mixed overlap: scaled stun (100 -> 55 ticks) followed after 10 ticks by longer unscaled stun (150 ticks).
	//    First 55 ticks accumulate at 1/0.55 (1.00s), remaining 105 unscaled ticks accumulate at 1.0x (1.05s) -> 2.05s total.
	auto& zMixed = tb.AddZombie(ZOMBIE_NORMAL);
	zMixed.ApplyPlantStun(100, true);
	CHECK(zMixed.mPlantStunTimer == 55);
	stepWithPlantStun(zMixed, 10);
	zMixed.ApplyPlantStun(150, false);
	CHECK(zMixed.mPlantStunTimer == 150);
	stepWithPlantStun(zMixed, 150);
	CHECK(zMixed.mPlantStunTimer == 0);
	const auto* stMixed = ZombieCcImmunitySideTable::TryGet(zMixed);
	CHECK(stMixed != nullptr && std::abs(stMixed->accumSec - 2.05) < 1e-3);
	CHECK(stMixed->scaledPlantStunTicks == 0);

	tb.board.mZombies.DataArrayFreeAll();
	ZombieCcImmunitySideTable::ClearBoard(&tb.board);
	app.mAugmentTest.enemyHexes.fill(false);
	app.mAugmentTestActive = false;
}

void TestExemptNonGroundStatesAndSandstormCounter(LawnApp& app)
{
	app.mAugmentTestActive = true;
	app.mGameMode = GAMEMODE_ADVENTURE;
	app.mAugmentTest.enemyHexes.fill(false);
	app.mAugmentTest.enemyHexes[static_cast<size_t>(EnemyHex::HeavyTenacity)] = true;
	TestBoard tb(app);

	// 1. Flying Balloon hit by Shock Overload is exempt and never accumulates or triggers immunity.
	auto& balloon = tb.AddZombie(ZOMBIE_BALLOON, 2000);
	balloon.mZombiePhase = PHASE_BALLOON_FLYING;
	balloon.mAltitude = 40.0f;
	CHECK(balloon.IsFlying());
	CHECK(ZombieCcImmunitySideTable::IsExempt(balloon));
	balloon.TriggerShockOverload(SEED_STARFRUIT, -1, 100, 1.0, false);
	for (int i = 0; i < 20; ++i)
		StepCcTick(balloon);
	CHECK(ZombieCcImmunitySideTable::TryGet(balloon) == nullptr);

	// 2. Full Bobsled with sled (leader + follower linked) is exempt.
	auto& sled = tb.AddZombie(ZOMBIE_BOBSLED, 2000);
	auto& sledFollower = tb.AddZombie(ZOMBIE_BOBSLED, 2000);
	sled.mZombiePhase = PHASE_BOBSLED_SLIDING;
	sledFollower.mZombiePhase = PHASE_BOBSLED_SLIDING;
	sled.mFollowerZombieID[0] = tb.board.ZombieGetID(&sledFollower);
	sledFollower.mRelatedZombieID = tb.board.ZombieGetID(&sled);
	CHECK(sled.IsBobsledTeamWithSled());
	CHECK(sledFollower.IsBobsledTeamWithSled());
	CHECK(ZombieCcImmunitySideTable::IsExempt(sled));
	CHECK(ZombieCcImmunitySideTable::IsExempt(sledFollower));
	sled.ApplyPlantStun(100);
	for (int i = 0; i < 20; ++i)
		StepCcTick(sled);
	CHECK(ZombieCcImmunitySideTable::TryGet(sled) == nullptr);

	// 3. Unlanded / rising Bungee is exempt.
	auto& bungee = tb.AddZombie(ZOMBIE_BUNGEE, 2000);
	for (ZombiePhase ph : {PHASE_BUNGEE_DIVING, PHASE_BUNGEE_DIVING_SCREAMING, PHASE_BUNGEE_GRABBING, PHASE_BUNGEE_RISING})
	{
		bungee.mZombiePhase = ph;
		CHECK(ZombieCcImmunitySideTable::IsExempt(bungee));
		bungee.mPlantStunTimer = 50;
		StepCcTick(bungee);
		CHECK(ZombieCcImmunitySideTable::TryGet(bungee) == nullptr);
	}

	// 4. Underground Digger, rising from grave, dancer rising, thrown/landing imp are exempt.
	auto& digger = tb.AddZombie(ZOMBIE_DIGGER, 2000);
	for (ZombiePhase ph : {
			PHASE_DIGGER_TUNNELING, PHASE_DIGGER_RISING,
			PHASE_DIGGER_TUNNELING_PAUSE_WITHOUT_AXE, PHASE_DIGGER_RISE_WITHOUT_AXE,
			PHASE_RISING_FROM_GRAVE, PHASE_DANCER_RISING,
			PHASE_IMP_GETTING_THROWN, PHASE_IMP_LANDING})
	{
		digger.mZombiePhase = ph;
		CHECK(ZombieCcImmunitySideTable::IsExempt(digger));
		digger.mPlantStunTimer = 50;
		StepCcTick(digger);
		CHECK(ZombieCcImmunitySideTable::TryGet(digger) == nullptr);
	}

	// 5. Sandstorm Blover counter: exits flight BEFORE ApplyPlantStun(150, false), so landing stun takes effect
	//    and accumulates at 1.0x under HeavyTenacity.
	EgyptSandstormSystem::Plan plan{};
	plan.left = 1;
	plan.wave = 1;
	plan.spawn = [](Board& b, const ZombieSpawn& spawn, int row, int wave) -> Zombie* {
		auto* z = b.mZombies.DataArrayAlloc();
		TestBoard::InitZombieFields(b, *z, spawn.kind, 2000);
		z->mRow = row;
		z->mPosX = 820.0f;
		z->mX = 820;
		z->mFromWave = wave;
		return z;
	};
	CHECK(EgyptSandstormSystem::Intercept(tb.board, plan, ZombieSpawn{ZOMBIE_NORMAL}));
	for (int i = 0; i < 140; ++i)
		EgyptSandstormSystem::Update(tb.board);

	Zombie* stormZombie = nullptr;
	for (Zombie* z : tb.board.mZombies)
	{
		if (z && z->IsSandstormFlying())
		{
			stormZombie = z;
			break;
		}
	}
	CHECK(stormZombie != nullptr);
	CHECK(ZombieCcImmunitySideTable::IsExempt(*stormZombie));

	const auto countered = EgyptSandstormSystem::HandleBloverCounter(tb.board);
	CHECK(!countered.empty());
	CHECK(!stormZombie->IsSandstormFlying());
	CHECK(!ZombieCcImmunitySideTable::IsExempt(*stormZombie));
	CHECK(stormZombie->mPlantStunTimer == 150);
	for (int i = 0; i < 150; ++i)
	{
		StepCcTick(*stormZombie);
		if (stormZombie->mPlantStunTimer > 0)
			--stormZombie->mPlantStunTimer;
	}
	const auto* stStorm = ZombieCcImmunitySideTable::TryGet(*stormZombie);
	CHECK(stStorm != nullptr && std::abs(stStorm->accumSec - 1.50) < 1e-4);

	EgyptSandstormSystem::Reset(tb.board);
	tb.board.mZombies.DataArrayFreeAll();
	ZombieCcImmunitySideTable::ClearBoard(&tb.board);
	app.mAugmentTest.enemyHexes.fill(false);
	app.mAugmentTestActive = false;
}

void TestRealUpdatePlayingHitIceTrapAndAftershockPreserved(LawnApp& app)
{
	app.mAugmentTestActive = true;
	app.mGameMode = GAMEMODE_ADVENTURE;
	app.mAugmentTest.enemyHexes.fill(false);
	TestBoard tb(app);

	auto& target = tb.AddZombie(ZOMBIE_NORMAL, 5000);
	target.mPosX = 600.0f;
	target.mX = 600;
	target.mGroanCounter = 9999;

	auto& neighbor = tb.AddZombie(ZOMBIE_NORMAL, 5000);
	neighbor.mPosX = 620.0f;
	neighbor.mX = 620;
	neighbor.mGroanCounter = 9999;

	// First HitIceTrap (450 ticks, no aftershock) advanced via real Zombie::UpdatePlaying().
	CHECK(target.HitIceTrap(20, 0, -1, 0, false, 0, 0, -1));
	CHECK(target.mIceTrapCounter == 450);
	for (int i = 0; i < 450; ++i)
	{
		++target.mZombieAge;
		target.UpdatePlaying();
	}
	CHECK(target.mIceTrapCounter == 0);
	CHECK(!ZombieCcImmunitySideTable::IsImmune(target));
	const auto* stMid = ZombieCcImmunitySideTable::TryGet(target);
	CHECK(stMid != nullptr && std::abs(stMid->accumSec - 4.50) < 1e-3);

	// Second HitIceTrap WITH 3-star aftershock: chill expired during first 450-tick freeze so this freezes
	// for 450 ticks and crosses 8.0s on tick 350 mid-freeze, triggering immunity & firing aftershock.
	CHECK(target.HitIceTrap(20, 0, -1, 0, true, 0, 0, -1));
	CHECK(target.mIceTrapCounter == 450 && target.mHasIceShroomAftershock);
	const int targetHpBeforeBreak = target.mBodyHealth;
	const int neighborHpBeforeBreak = neighbor.mBodyHealth;

	bool triggered = false;
	for (int i = 0; i < 400; ++i)
	{
		++target.mZombieAge;
		target.UpdatePlaying();
		if (ZombieCcImmunitySideTable::IsImmune(target))
		{
			triggered = true;
			break;
		}
	}
	CHECK(triggered);
	CHECK(target.mIceTrapCounter == 0);
	CHECK(!target.IsImmobilizied());
	CHECK(!target.mHasIceShroomAftershock);
	// 3-star Ice-shroom aftershock must have fired on break-free (not silently dropped).
	CHECK(target.mBodyHealth < targetHpBeforeBreak);
	CHECK(neighbor.mBodyHealth < neighborHpBeforeBreak);

	tb.board.mZombies.DataArrayFreeAll();
	ZombieCcImmunitySideTable::ClearBoard(&tb.board);
	app.mAugmentTestActive = false;
}

void TestHeavyTenacityActiveIceWindowDuringImmunity(LawnApp& app)
{
	app.mAugmentTestActive = true;
	app.mGameMode = GAMEMODE_ADVENTURE;
	app.mAugmentTest.enemyHexes.fill(false);
	app.mAugmentTest.enemyHexes[static_cast<size_t>(EnemyHex::HeavyTenacity)] = true;
	TestBoard tb(app);

	auto& z = tb.AddZombie(ZOMBIE_NORMAL, 5000);
	z.mIceTrapCounter = 500;
	for (int i = 0; i < 440; ++i)
		StepCcTick(z);
	CHECK(ZombieCcImmunitySideTable::IsImmune(z));
	CHECK(z.mIceTrapCounter == 0);

	// 1. Full Ice gauge during CC immunity + HeavyTenacity: mElement.ticks is scaled by EnemyHexControlDuration (110, not 200).
	CHECK(z.AddElement(ElementType::Ice, 100, SEED_SNOWPEA, -1));
	CHECK(z.mElement.IsActive(ElementType::Ice));
	CHECK(z.mIceTrapCounter == 0);
	const int expectedTicks = z.EnemyHexControlDuration(ZombieElementComponent::IceDuration);
	CHECK(expectedTicks == 110);
	CHECK(z.mElement.ticks == expectedTicks);

	for (int i = 0; i < expectedTicks - 1; ++i)
	{
		z.UpdateElement();
		CHECK(z.mElement.IsActive(ElementType::Ice));
	}
	z.UpdateElement();
	CHECK(z.mElement.state == ElementState::Fatigue);
	CHECK(z.mElement.ticks == ZombieElementComponent::TenaciousFatigueDuration);

	// 2. Fire hits CC-immune Active Ice -> exact 2.5x Melt once, then immediately enters Fatigue (2nd Fire deals 1x).
	z.mElement = {};
	z.mElementSlots[0] = {};
	z.mElementSlots[1] = {};
	CHECK(z.AddElement(ElementType::Ice, 100, SEED_SNOWPEA, -1));
	CHECK(z.mElement.IsActive(ElementType::Ice) && z.mElement.ticks == expectedTicks && z.mIceTrapCounter == 0);
	const int hp0 = z.mBodyHealth;
	z.TakeDamage(100, 1U << DamageFlags::DAMAGE_BYPASSES_SHIELD, SEED_TORCHWOOD, DamageTag::Fire);
	CHECK(z.mBodyHealth == hp0 - 250);
	CHECK(z.mElement.state == ElementState::Fatigue);
	z.TakeDamage(100, 1U << DamageFlags::DAMAGE_BYPASSES_SHIELD, SEED_TORCHWOOD, DamageTag::Fire);
	CHECK(z.mBodyHealth == hp0 - 350);

	tb.board.mZombies.DataArrayFreeAll();
	ZombieCcImmunitySideTable::ClearBoard(&tb.board);
	app.mAugmentTest.enemyHexes.fill(false);
	app.mAugmentTestActive = false;
}

void TestSnowIntegrationAndHudPopupOcclusion(LawnApp& app)
{
	app.mAugmentTestActive = true;
	app.mGameMode = GAMEMODE_ADVENTURE;
	app.mAugmentTest.stage = AugmentTestStage::LightningNight;
	app.mAugmentTest.enemyHexes.fill(false);
	TestBoard tb(app);
	tb.board.mBackground = BACKGROUND_2_NIGHT;
	tb.board.mSeedBank->mNumPackets = 0;

	// Cycle Clear -> Rain -> AcidRain -> LightSnow -> HeavySnow
	Weather::Cycle(tb.board);
	Weather::Cycle(tb.board);
	Weather::Cycle(tb.board);
	Weather::Cycle(tb.board);
	CHECK(Weather::Current(tb.board) == Weather::Kind::HeavySnow);

	auto& z = tb.AddZombie(ZOMBIE_NORMAL, 5000);
	z.mPosX = 680.0f;
	z.mPosY = 280.0f;
	z.mX = 680;
	z.mY = 280;
	z.mRow = 2;

	// Trigger CC immunity (8s = 800 ticks).
	z.mPlantStunTimer = 900;
	for (int i = 0; i < 800; ++i)
		StepCcTick(z);
	CHECK(ZombieCcImmunitySideTable::IsImmune(z));

	// Clear initial trigger popup & cooldown.
	for (int i = 0; i < 95; ++i)
	{
		StepCcTick(z);
		ZombieCcImmunitySideTable::TickBoardPopups(tb.board);
	}
	CHECK(ZombieCcImmunitySideTable::BoardPopupCount(&tb.board) == 0);

	// 7 HeavySnow pulses fill Ice to 100%: Active Ice is entered (enabling Melt), hard freeze is blocked,
	// and an "Immune" popup is spawned.
	for (int pulse = 0; pulse < 7; ++pulse)
		tb.board.ApplySnowPulse(true, false);
	CHECK(z.mElement.IsActive(ElementType::Ice));
	CHECK(z.mIceTrapCounter == 0);
	CHECK(ZombieCcImmunitySideTable::BoardPopupCount(&tb.board) == 1);

	// Popup occlusion checks: dark zone (255, no lights) -> occluded; inside light circle -> visible;
	// lightning flash (darkAlpha = 0) -> visible; fogged cell -> occluded.
	ZombieCcImmunitySideTable::Popup pop{};
	pop.bodyX = z.mPosX + 44.0f;
	pop.bodyY = z.mPosY + 55.0f;
	pop.row = z.mRow;
	pop.zombieId = static_cast<uint32_t>(tb.board.ZombieGetID(&z));

	std::vector<LawnEnvironment::LightSource> noLights;
	CHECK(ZombieCcImmunitySideTable::IsPopupOccluded(pop, tb.board, 255, noLights));
	CHECK(!ZombieCcImmunitySideTable::IsPopupOccluded(pop, tb.board, 0, noLights));

	std::vector<LawnEnvironment::LightSource> nearLight{{680, 280, 320}};
	CHECK(!ZombieCcImmunitySideTable::IsPopupOccluded(pop, tb.board, 255, nearLight));

	// Fog occlusion check (account for 40s weather onset buffer introduced by unified weather phase)
	app.mAugmentTest.stage = AugmentTestStage::Standard;
	Weather::Cycle(tb.board); // HeavySnow -> Fog
	CHECK(tb.board.StageHasFog());
	if (Weather::IsFogSuppressed(tb.board))
	{
		tb.board.mFogOffset = 0.0f;
		for (int c = 4; c < MAX_GRID_SIZE_X; ++c)
			for (int r = 0; r <= MAX_GRID_SIZE_Y; ++r)
				tb.board.mGridCelFog[c][r] = 255;
		CHECK(!ZombieCcImmunitySideTable::IsPopupOccluded(pop, tb.board, -1, noLights));
		for (int tick = 0; tick < 4500 && Weather::IsFogSuppressed(tb.board); ++tick)
			Weather::Tick(tb.board, true, false, false);
	}
	CHECK(!Weather::IsFogSuppressed(tb.board));
	tb.board.mFogOffset = 0.0f;
	for (int c = 4; c < MAX_GRID_SIZE_X; ++c)
		for (int r = 0; r <= MAX_GRID_SIZE_Y; ++r)
			tb.board.mGridCelFog[c][r] = 255;
	CHECK(ZombieCcImmunitySideTable::IsPopupOccluded(pop, tb.board, -1, noLights));
	for (int c = 4; c < MAX_GRID_SIZE_X; ++c)
		for (int r = 0; r <= MAX_GRID_SIZE_Y; ++r)
			tb.board.mGridCelFog[c][r] = 0;
	CHECK(!ZombieCcImmunitySideTable::IsPopupOccluded(pop, tb.board, -1, noLights));

	tb.board.mZombies.DataArrayFreeAll();
	ZombieCcImmunitySideTable::ClearBoard(&tb.board);
	app.mAugmentTest.stage = AugmentTestStage::Standard;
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

	TestNormalAndEliteTriggerAndInstantBreakFree(*app);
	std::puts("TestNormalAndEliteTriggerAndInstantBreakFree passed");
	TestDecayDelayAndReCcInterrupt(*app);
	std::puts("TestDecayDelayAndReCcInterrupt passed");
	TestHeavyTenacityCompensation(*app);
	std::puts("TestHeavyTenacityCompensation passed");
	TestImmunityBlockingPopupThrottleSlowAndElementReactions(*app);
	std::puts("TestImmunityBlockingPopupThrottleSlowAndElementReactions passed");
	TestExemptionsIsolationAndCleanup(*app);
	std::puts("TestExemptionsIsolationAndCleanup passed");
	TestUnscaledStunVsScaledStunUnderHeavyTenacity(*app);
	std::puts("TestUnscaledStunVsScaledStunUnderHeavyTenacity passed");
	TestExemptNonGroundStatesAndSandstormCounter(*app);
	std::puts("TestExemptNonGroundStatesAndSandstormCounter passed");
	TestRealUpdatePlayingHitIceTrapAndAftershockPreserved(*app);
	std::puts("TestRealUpdatePlayingHitIceTrapAndAftershockPreserved passed");
	TestHeavyTenacityActiveIceWindowDuringImmunity(*app);
	std::puts("TestHeavyTenacityActiveIceWindowDuringImmunity passed");
	TestSnowIntegrationAndHudPopupOcclusion(*app);
	std::puts("TestSnowIntegrationAndHudPopupOcclusion passed");

	app->mPlayerInfo = nullptr;
	Sexy::IMAGE_SEEDBANK = nullptr;
	app.reset();
	gLawnApp = nullptr;
	std::printf("ZombieCcImmunityTests: ALL PASSED (sizeof: Board=%zu Plant=%zu Zombie=%zu Projectile=%zu Coin=%zu GridItem=%zu LawnMower=%zu Reanimation=%zu Track=%zu)\n",
		sizeof(Board), sizeof(Plant), sizeof(Zombie), sizeof(Projectile), sizeof(Coin),
		sizeof(GridItem), sizeof(LawnMower), sizeof(Reanimation), sizeof(ReanimatorTrackInstance));
	return 0;
}
