// Standalone Windows Release regression tests for Enemy Hex Refactor Batch 1:
// - 9-entity sizeof zero-growth & PersonalCorruption 16B layout
// - ApplyBurn ash instant-kill interception & Jalapeno 2.5x Melt ordering
// - Global DR exclusions (Squash, Squash-Head, DAMAGE_PYRO_TICK, internal self-damage,
//   Burn/Poison %HP DOT, Anti-Magnet Rivets, Execute) and Soul Blast inclusion
// - Multiplicative stacking, 50% real-increment threshold, retired relay hexes, Score 5-trait pool
#include "Lawn/Board.h"
#include "Lawn/Plant.h"
#include "Lawn/Zombie.h"
#include "Lawn/Projectile.h"
#include "Lawn/Coin.h"
#include "Lawn/GridItem.h"
#include "Lawn/LawnMower.h"
#include "PvzpLib/Reanimator.h"
#include "Lawn/System/AugmentTest.h"
#include "Lawn/System/EnemyHex.h"
#include "Lawn/System/RelayPerks.h"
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
#include <string>
#include <vector>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "failed at line %d: %s\n", __LINE__, #x); std::abort(); } } while (false)

// Verify all 9 core entity sizes (sizeof(Zombie) == 1224 is pre-existing on HEAD 4b4f7a0;
// Batch 1 net delta is strictly +0B across all 9 entities).
static_assert(sizeof(Board) == 93952);
static_assert(sizeof(Plant) == 832);
static_assert(sizeof(Zombie) == 1224);
static_assert(sizeof(Projectile) == 616);
static_assert(sizeof(Coin) == 248);
static_assert(sizeof(GridItem) == 256);
static_assert(sizeof(LawnMower) == 80);
static_assert(sizeof(Reanimation) == 176);
static_assert(sizeof(ReanimatorTrackInstance) == 112);
static_assert(sizeof(PersonalCorruption) == 16);

namespace
{

const RelayPerkDefinition& FindPerkById(std::string_view id)
{
	for (const auto& perk : GetRelayPerkDefinitions())
		if (perk.id == id)
			return perk;
	CHECK(false);
	return GetRelayPerkDefinitions().front();
}

struct TestBoard
{
	Board board;
	explicit TestBoard(LawnApp& app) : board(&app)
	{
		board.mLevel = 1;
		board.mCurrentWave = board.mNumWaves = board.mSunMoney = 0;
		std::fill_n(board.mIceTimer, MAX_GRID_SIZE_Y, 0);
	}
	~TestBoard() { board.mApp->mBoard = nullptr; }

	Zombie& AddZombie(int hp, const PersonalCorruption& pc)
	{
		auto& z = *board.mZombies.DataArrayAlloc();
		z.mBoard = &board;
		z.mApp = board.mApp;
		z.mZombieType = ZombieType::ZOMBIE_NORMAL;
		z.mZombiePhase = ZombiePhase::PHASE_ZOMBIE_NORMAL;
		z.mRow = 1;
		z.mPosX = 400.0f;
		z.mPosY = 180.0f;
		z.mX = 400;
		z.mY = 180;
		z.mWidth = 100;
		z.mHeight = 115;
		z.mHasHead = true;
		z.mDead = false;
		z.mMindControlled = false;
		z.mIsBlindBox = false;
		z.mBodyHealth = hp;
		z.mBodyMaxHealth = hp;
		z.mEnemyHexInitialMaxHealth = hp;
		z.mEnemyHexInitialPoints = 1;
		z.mPersonalCorruption = pc;
		return z;
	}
};

void TestApplyBurnInterceptionAndMeltOrder(LawnApp& app)
{
	app.mAugmentTestActive = true;
	app.mGameMode = GAMEMODE_ADVENTURE;
	app.mAugmentTest.perks.clear();
	app.ApplyAugmentTestPerks();
	TestBoard tb(app);

	// 1. Only Explosion Resistance (55%): 1500 HP zombie would be instant-killed by 1800,
	//    but ApplyBurn falls back to TakeDamage and deals round(1800 * 0.45) = 810.
	{
		PersonalCorruption pc{};
		pc.explosiveResistBp = 5500;
		auto& z = tb.AddZombie(1500, pc);
		CHECK(z.EffectiveExplosionResistBp() == 5500);
		CHECK(z.EffectiveGlobalDrBp() == 0);
		z.ApplyBurn(1800, SEED_CHERRYBOMB, DamageTag::Explosive);
		CHECK(!z.IsDeadOrDying());
		CHECK(z.mBodyHealth == 1500 - 810);
	}

	// 2. Only Global DR (25%): 1500 HP zombie survives ApplyBurn(1800) with round(1800 * 0.75) = 1350.
	{
		PersonalCorruption pc{};
		pc.globalDrBp = 2500;
		auto& z = tb.AddZombie(1500, pc);
		CHECK(z.EffectiveExplosionResistBp() == 0);
		CHECK(z.EffectiveGlobalDrBp() == 2500);
		z.ApplyBurn(1800, SEED_CHERRYBOMB, DamageTag::Explosive);
		CHECK(!z.IsDeadOrDying());
		CHECK(z.mBodyHealth == 1500 - 1350);
	}

	// 3. Stacked Explosion Resistance (55%) + Global DR (25%): round(1800 * 0.45 * 0.75) = 607.
	{
		PersonalCorruption pc{};
		pc.globalDrBp = 2500;
		pc.explosiveResistBp = 5500;
		auto& z = tb.AddZombie(2000, pc);
		z.ApplyBurn(1800, SEED_CHERRYBOMB, DamageTag::Explosive);
		CHECK(!z.IsDeadOrDying());
		CHECK(z.mBodyHealth == 2000 - 607);
	}

	// 4. Jalapeno + Ice 2.5x Melt ordering:
	//    1800 * 2.5 = 4500 -> round(4500 * 0.45 * 0.75) = 1519.
	{
		PersonalCorruption pc{};
		pc.globalDrBp = 2500;
		pc.explosiveResistBp = 5500;
		auto& z = tb.AddZombie(5000, pc);
		z.mElement.state = ElementState::Active;
		z.mElement.type = ElementType::Ice;
		z.mElement.frostbite = false;
		z.mElement.ticks = 300;
		z.ApplyBurn(1800, SEED_JALAPENO, DamageTag::Fire);
		CHECK(!z.IsDeadOrDying());
		CHECK(z.mBodyHealth == 5000 - 1519);
	}

	tb.board.mZombies.DataArrayFreeAll();
	app.mAugmentTestActive = false;
}

void TestGlobalDrExclusionsAndSoulBlastInclusion(LawnApp& app)
{
	app.mAugmentTestActive = true;
	app.mGameMode = GAMEMODE_ADVENTURE;
	app.mAugmentTest.perks.clear();
	app.ApplyAugmentTestPerks();
	TestBoard tb(app);

	PersonalCorruption fullPc{};
	fullPc.globalDrBp = 2500;
	fullPc.explosiveResistBp = 5500;

	// 1. SEED_SQUASH bypasses Global DR.
	{
		auto& z = tb.AddZombie(2000, fullPc);
		z.TakeDamage(1000, 18U, SEED_SQUASH, DamageTag::Normal);
		CHECK(z.mBodyHealth == 1000);
	}

	// 2. DAMAGE_BYPASSES_GLOBAL_DR (Squash-Head zombie crush/self-destruct) bypasses Global DR.
	{
		auto& z = tb.AddZombie(2000, fullPc);
		z.TakeDamage(1000, 18U | (1U << DamageFlags::DAMAGE_BYPASSES_GLOBAL_DR), SEED_NONE, DamageTag::Normal);
		CHECK(z.mBodyHealth == 1000);
	}

	// 3. DAMAGE_PYRO_TICK (Scorched Earth / 20/s DOT) bypasses Global DR.
	{
		auto& z = tb.AddZombie(2000, fullPc);
		z.TakeDamage(100, (1U << DamageFlags::DAMAGE_PYRO_TICK) | (1U << DamageFlags::DAMAGE_DOESNT_CAUSE_FLASH),
			SEED_JALAPENO, DamageTag::Fire);
		CHECK(z.mBodyHealth == 1900);
	}

	// 4. Internal non-combat self-damage (SEED_NONE + DAMAGE_DOESNT_CAUSE_FLASH) bypasses Global DR.
	{
		auto& z = tb.AddZombie(2000, fullPc);
		z.TakeDamage(500, 1U << DamageFlags::DAMAGE_DOESNT_CAUSE_FLASH, SEED_NONE, DamageTag::Normal);
		CHECK(z.mBodyHealth == 1500);
	}

	// 5. ApplyElementDamage (Burn & Poison %HP DOT) bypasses Global DR and Explosion Resistance.
	{
		auto& z = tb.AddZombie(2000, fullPc);
		z.ApplyElementDamage(200, SEED_NONE, 0, ElementType::Fire);
		CHECK(z.mBodyHealth == 1800);
		z.ApplyElementDamage(200, SEED_NONE, 0, ElementType::Poison);
		CHECK(z.mBodyHealth == 1600);
	}

	// 6. Anti-Magnet Rivets 45% durability deduction passes (false, false, false) -> unreduced.
	{
		auto& z = tb.AddZombie(2000, fullPc);
		CHECK(z.ApplyEnemyHexDamage(495, false, false, false) == 495);
	}

	// 7. Soul Blast / regular plant attack without DAMAGE_EXPLOSION: takes Global DR (25%), NOT Explosion Resist (55%).
	{
		auto& z = tb.AddZombie(2000, fullPc);
		z.TakeDamage(1000, (1U << DamageFlags::DAMAGE_AREA_OR_PIERCING) | (1U << DamageFlags::DAMAGE_PLANT_ATTACK),
			SEED_PEASHOOTER, DamageTag::Normal);
		CHECK(z.mBodyHealth == 2000 - 750);
	}

	// 8. Execute perk in TakeBodyDamage still executes a low-HP zombie after Global DR reduces direct hit.
	{
		app.AddRelayPerk(FindPerkById("execute"), RelayPerkQuality::Gold);
		auto& z = tb.AddZombie(1000, fullPc);
		z.mBodyHealth = 60; // 60 - 15 (20 * 0.75) = 45 <= 5% (50) Execute threshold -> executes cleanly
		z.TakeDamage(20, (1U << DamageFlags::DAMAGE_PLANT_ATTACK) | (1U << DamageFlags::DAMAGE_DOESNT_LEAVE_BODY),
			SEED_PEASHOOTER, DamageTag::Normal, -1);
		CHECK(z.mBodyHealth <= 0);
		app.mAugmentTest.perks.clear();
		app.ApplyAugmentTestPerks();
	}

	tb.board.mZombies.DataArrayFreeAll();
	app.mAugmentTestActive = false;
}

void TestSandboxMultiplicativeStackingAndRetiredHexes()
{
	// 1. Multiplicative stacking verification points (order-independent).
	{
		const std::array<int, 2> g1{500, 500};
		const std::array<int, 2> g2{1000, 1000};
		const std::array<int, 2> g3{1000, 1500};
		const std::array<int, 2> g3rev{1500, 1000};
		const std::array<int, 2> g4{1500, 1500};
		CHECK(ResolveMultiplicativeBp(g1, 2500) == 975);
		CHECK(ResolveMultiplicativeBp(g2, 2500) == 1900);
		CHECK(ResolveMultiplicativeBp(g3, 2500) == 2350);
		CHECK(ResolveMultiplicativeBp(g3rev, 2500) == 2350);
		CHECK(ResolveMultiplicativeBp(g4, 2500) == 2500);

		// Half-bp boundary order invariance: 5% + 5% + 10% = exact 1877.5 bp -> 1878 bp across all 3 permutations
		for (const auto& perm : std::array<std::array<int, 3>, 3>{{{500, 500, 1000}, {500, 1000, 500}, {1000, 500, 500}}})
			CHECK(ResolveMultiplicativeBp(perm, 2500) == 1878);
		for (const auto& perm : std::array<std::array<int, 3>, 3>{{{1200, 1200, 2200}, {1200, 2200, 1200}, {2200, 1200, 1200}}})
			CHECK(ResolveMultiplicativeBp(perm, 5500) == 3960);

		const std::array<int, 2> e1{1200, 1200};
		const std::array<int, 2> e2{2200, 2200};
		const std::array<int, 2> e3{2200, 3500};
		const std::array<int, 2> e3rev{3500, 2200};
		const std::array<int, 2> e4{3500, 3500};
		CHECK(ResolveMultiplicativeBp(e1, 5500) == 2256);
		CHECK(ResolveMultiplicativeBp(e2, 5500) == 3916);
		CHECK(ResolveMultiplicativeBp(e3, 5500) == 4930);
		CHECK(ResolveMultiplicativeBp(e3rev, 5500) == 4930);
		CHECK(ResolveMultiplicativeBp(e4, 5500) == 5500);
	}

	// 2. 50% real-increment threshold boundaries via CombineMultiplicativeBp.
	{
		const auto passes50 = [](int curBp, int valBp, int capBp) {
			const int nextBp = CombineMultiplicativeBp(curBp, valBp, capBp);
			return (nextBp - curBp) * 2 >= valBp;
		};
		CHECK(passes50(2250, 500, 2500) && !passes50(2251, 500, 2500));
		CHECK(passes50(2000, 1000, 2500) && !passes50(2001, 1000, 2500));
		CHECK(passes50(1750, 1500, 2500) && !passes50(1751, 1500, 2500));

		CHECK(passes50(4900, 1200, 5500) && !passes50(4901, 1200, 5500));
		CHECK(passes50(4400, 2200, 5500) && !passes50(4401, 2200, 5500));
		CHECK(passes50(3750, 3500, 5500) && !passes50(3751, 3500, 5500));
	}

	// 3. AugmentTestSetup stacking + BuildPersonalCorruption + retired hex exclusion.
	{
		AugmentTestSetup setup{};
		setup.personalCorruptionTiers[7] = 2; // Gold Global DR = 1000 bp
		setup.pickedMultiplicativeBp[0].push_back(1500); // Prismatic = 1500 bp -> 2350 bp
		setup.personalCorruptionTiers[8] = 2; // Gold Expl Resist = 2200 bp
		setup.pickedMultiplicativeBp[1].push_back(3500); // Prismatic = 3500 bp -> 4930 bp
		setup.enemyHexes[size_t(EnemyHex::RelayMomentum)] = true;
		setup.enemyHexes[size_t(EnemyHex::LethalRelay)] = true;
		setup.enemyHexes[size_t(EnemyHex::SteelReinforcement)] = true;
		setup.pickedTraits = 1U << 5;

		CHECK(setup.Effective(7) == 2350);
		CHECK(setup.Effective(8) == 4930);
		const auto pc = setup.BuildPersonalCorruption();
		CHECK(pc.globalDrBp == 2350);
		CHECK(pc.explosiveResistBp == 4930);
		CHECK(pc.HasPrismatic(EnemyHex::SteelReinforcement));
		CHECK((pc.prismaticMask & (1U << 5)) != 0);

		const auto active = setup.ActiveEnemyHexList();
		CHECK(std::ranges::find(active, EnemyHex::RelayMomentum) == active.end());
		CHECK(std::ranges::find(active, EnemyHex::LethalRelay) == active.end());
		CHECK(std::ranges::find(active, EnemyHex::SteelReinforcement) != active.end());
	}

	// 4. Retired flags, active Score trait count == 5, and FormatBpPercent formatting.
	{
		CHECK(IsEnemyHexRetired(EnemyHex::RelayMomentum));
		CHECK(IsEnemyHexRetired(EnemyHex::LethalRelay));
		CHECK(!IsEnemyHexRetired(EnemyHex::SteelReinforcement));

		int activeScoreTraits = 0;
		for (auto hex : ScoreTraits)
			if (!IsEnemyHexRetired(hex))
				++activeScoreTraits;
		CHECK(activeScoreTraits == 5);

		CHECK(FormatBpPercent(1500) == "15%");
		CHECK(FormatBpPercent(975) == "9.8%");
		CHECK(FormatBpPercent(2256) == "22.6%");
	}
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

	TestApplyBurnInterceptionAndMeltOrder(*app);
	std::puts("TestApplyBurnInterceptionAndMeltOrder passed");
	TestGlobalDrExclusionsAndSoulBlastInclusion(*app);
	std::puts("TestGlobalDrExclusionsAndSoulBlastInclusion passed");
	TestSandboxMultiplicativeStackingAndRetiredHexes();
	std::puts("TestSandboxMultiplicativeStackingAndRetiredHexes passed");

	Sexy::IMAGE_SEEDBANK = nullptr;
	app.reset();
	gLawnApp = nullptr;
	std::puts("EnemyHexBatch1Tests: 3 test suites passed. All 9 entity sizes verified (+0B net).");
	return 0;
}
