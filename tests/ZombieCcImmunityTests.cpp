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
#include "Lawn/Plant.h"
#include "Lawn/Zombie.h"
#include "Lawn/Projectile.h"
#include "Lawn/Coin.h"
#include "Lawn/GridItem.h"
#include "Lawn/LawnMower.h"
#include "PvzpLib/Reanimator.h"
#include "Lawn/System/EnemyHex.h"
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
		board.mLevel = 1;
		board.mCurrentWave = board.mNumWaves = board.mSunMoney = 0;
		std::fill_n(board.mIceTimer, MAX_GRID_SIZE_Y, 0);
	}
	~TestBoard()
	{
		ZombieCcImmunitySideTable::ClearBoard(&board);
		board.mApp->mBoard = nullptr;
	}

	Zombie& AddZombie(ZombieType type, int hp = 2000)
	{
		auto& z = *board.mZombies.DataArrayAlloc();
		z.mBoard = &board;
		z.mApp = board.mApp;
		z.mZombieType = type;
		z.mZombiePhase = ZombiePhase::PHASE_ZOMBIE_NORMAL;
		z.mRow = 1;
		z.mPosX = 400.0f;
		z.mPosY = 180.0f;
		z.mX = 400;
		z.mY = 180;
		z.mWidth = 100;
		z.mHeight = 115;
		z.mZombieRect = Rect(36, 0, 42, 115);
		z.mHasHead = true;
		z.mDead = false;
		z.mMindControlled = false;
		z.mIsBlindBox = false;
		z.mFromWave = 1;
		z.mZombieAge = 10;
		z.mBodyHealth = hp;
		z.mBodyMaxHealth = hp;
		z.mEnemyHexInitialMaxHealth = hp;
		z.mEnemyHexInitialPoints = 1;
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
	// Clear the initial trigger popup so we can precisely test "免疫" popup throttling.
	for (int i = 0; i < 80; ++i)
		ZombieCcImmunitySideTable::TickBoardPopups(tb.board);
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
} // namespace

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

	Sexy::IMAGE_SEEDBANK = nullptr;
	app.reset();
	gLawnApp = nullptr;
	std::printf("ZombieCcImmunityTests: ALL PASSED (sizeof: Board=%zu Plant=%zu Zombie=%zu Projectile=%zu Coin=%zu GridItem=%zu LawnMower=%zu Reanimation=%zu Track=%zu)\n",
		sizeof(Board), sizeof(Plant), sizeof(Zombie), sizeof(Projectile), sizeof(Coin),
		sizeof(GridItem), sizeof(LawnMower), sizeof(Reanimation), sizeof(ReanimatorTrackInstance));
	return 0;
}
