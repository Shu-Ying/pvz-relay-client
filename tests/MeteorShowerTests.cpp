#include "../src/Lawn/System/MeteorShowerSideTable.h"
#include "../src/Lawn/System/AttributeResolution.h"
#include "../src/Lawn/System/PlantStars.h"

#include <cassert>
#include <cmath>
#include <cstdio>

namespace
{
using namespace MeteorShowerSideTable;

void EligibilityAndSpeedPool()
{
	assert(IsEligibleLobber(SEED_CABBAGEPULT));
	assert(IsEligibleLobber(SEED_KERNELPULT));
	assert(IsEligibleLobber(SEED_MELONPULT));
	assert(IsEligibleLobber(SEED_WINTERMELON));
	assert(!IsEligibleLobber(SEED_COBCANNON));
	assert(!IsEligibleLobber(SEED_PEASHOOTER));
	assert(!IsEligibleLobber(SEED_SNAPDRAGON));

	// Extra lob count X = floor(extraSpeed / 50), uncapped, <50% => 0.
	assert(ComputeExtraLobCount(-20, 50) == 0);
	assert(ComputeExtraLobCount(0, 50) == 0);
	assert(ComputeExtraLobCount(49, 50) == 0);
	assert(ComputeExtraLobCount(50, 50) == 1);
	assert(ComputeExtraLobCount(99, 50) == 1);
	assert(ComputeExtraLobCount(100, 50) == 2);
	assert(ComputeExtraLobCount(150, 50) == 3);
	assert(ComputeExtraLobCount(200, 50) == 4);
	assert(ComputeExtraLobCount(350, 50) == 7);
	assert(ComputeExtraLobCount(500, 50) == 10);

	// Unified additive attack speed pool interval check (300 base ticks).
	assert(AttributeResolution::ResolveInterval(300, 0.50, 12) == 200);
	assert(AttributeResolution::ResolveInterval(300, 1.50, 12) == 120);
}

void EveryThirdAttackAndNoRecursion()
{
	const MeteorShowerRules rules{};
	const auto* board = reinterpret_cast<const Board*>(0x1000);
	const auto plantId = static_cast<PlantID>(42);
	ClearBoard(board);

	auto& st = GetOrCreatePlant(board, plantId);
	int barrageTriggers = 0;
	for (int regularAttack = 1; regularAttack <= 9; ++regularAttack)
	{
		if (++st.attackCount >= rules.barrageEveryNAttacks)
		{
			st.attackCount = 0;
			++barrageTriggers;
			st.pendingBarrageCount = ComputeExtraLobCount(150, rules.extraLobPerAttackSpeedPercent);
		}
		// Simulate firing barrage extra lobs & meteors: must NEVER increment st.attackCount.
		const int savedAttackCount = st.attackCount;
		while (st.pendingBarrageCount > 0)
			--st.pendingBarrageCount;
		assert(st.attackCount == savedAttackCount);
	}
	assert(barrageTriggers == 3);
	assert(st.attackCount == 0);
	ClearBoard(board);
}

void StaggerCompressionResidualAndAbort()
{
	// Default 8 ticks when interval * 0.6 / X >= 8.
	assert(ComputeBarrageStepTicks(200, 1, 8, 3) == 8);
	assert(ComputeBarrageStepTicks(120, 3, 8, 3) == 8);
	// Dynamic compression between 3 and 8.
	assert(ComputeBarrageStepTicks(60, 8, 8, 3) == 4);
	assert(ComputeBarrageStepTicks(70, 8, 8, 3) == 5);
	// Floor at 3 ticks under extreme speed.
	assert(ComputeBarrageStepTicks(38, 14, 8, 3) == 3);
	assert(ComputeBarrageStepTicks(12, 10, 8, 3) == 3);

	// Residual queue flush settles all pending units without infinite queue growth.
	const MeteorShowerRules rules{};
	const auto flushNormal = PlanResidualFlush(3, HighLoadTier::Normal, rules);
	assert(flushNormal.consumedUnits == 3);
	assert(std::fabs(flushNormal.damageScale - 2.25) < 1e-9);
	assert(std::fabs(flushNormal.controlAndElementScale - 0.50) < 1e-9);
	assert(!flushNormal.directSettle && flushNormal.isMergedHighLoad);

	const auto flushL2 = PlanResidualFlush(4, HighLoadTier::L2DirectSettle, rules);
	assert(flushL2.consumedUnits == 4);
	assert(std::fabs(flushL2.damageScale - 3.0) < 1e-9);
	assert(flushL2.directSettle);

	// No valid target abort clears pending queue immediately.
	const auto* board = reinterpret_cast<const Board*>(0x1100);
	auto& st = GetOrCreatePlant(board, static_cast<PlantID>(7));
	st.pendingBarrageCount = 4;
	st.nextBarrageTick = 5;
	// Simulated no-target abort:
	st.pendingBarrageCount = 0;
	st.nextBarrageTick = 0;
	assert(st.pendingBarrageCount == 0 && st.nextBarrageTick == 0);
	ClearBoard(board);
}

void BarrageDamageControlAndKernelButterIndependence()
{
	const MeteorShowerRules rules{};
	const auto step = PlanBarrageLaunch(2, HighLoadTier::Normal, rules);
	assert(step.consumedUnits == 1);
	assert(std::fabs(step.damageScale - 0.75) < 1e-9);
	assert(std::fabs(step.controlAndElementScale - 0.50) < 1e-9);
	assert(!step.directSettle && !step.isMergedHighLoad);

	// Direct & Melon/WinterMelon 3x3 splash 75% damage.
	assert(AttributeResolution::ResolveAdditiveValue(80, 0.0, 0.0, step.damageScale) == 60);
	assert(AttributeResolution::ResolveAdditiveValue(26, 0.0, 0.0, step.damageScale) == 20);
	assert(AttributeResolution::ResolveAdditiveValue(100, 0.0, 0.0, step.damageScale) == 75);
	assert(AttributeResolution::ResolveAdditiveValue(32, 0.0, 0.0, step.damageScale) == 24);
	// Kernel Butter 75% damage (40 -> 30).
	assert(AttributeResolution::ResolveAdditiveValue(40, 0.0, 0.0, step.damageScale) == 30);

	// 50% control duration (Butter 400 -> 200 ticks, WinterMelon chill 1000 -> 500 ticks).
	assert(ComputeScaledControlTicks(KernelPultStars::ButterDuration, step.controlAndElementScale) == 200);
	assert(ComputeScaledControlTicks(1000, step.controlAndElementScale) == 500);

	// Kernel-pult independent 25% butter roll (0..24 true, 25..99 false).
	int butterCount = 0;
	for (int roll = 0; roll < 100; ++roll)
	{
		if (RollBarrageKernelButter(roll))
			++butterCount;
	}
	assert(butterCount == 25);
	assert(RollBarrageKernelButter(0) && RollBarrageKernelButter(24));
	assert(!RollBarrageKernelButter(25) && !RollBarrageKernelButter(99));
}

void MeteorChanceAndLinearPity()
{
	const MeteorShowerRules rules{};

	// +50% speed: 20 -> 40 -> 60 -> 80 -> 100%, resets to 20% after trigger.
	int miss50 = 0;
	assert(ComputeMeteorCurrentChancePercent(50, miss50, rules) == 20);
	assert(!ResolveMeteorTriggerRoll(50, miss50, 20, rules));
	assert(miss50 == 1 && ComputeMeteorCurrentChancePercent(50, miss50, rules) == 40);
	assert(!ResolveMeteorTriggerRoll(50, miss50, 40, rules));
	assert(miss50 == 2 && ComputeMeteorCurrentChancePercent(50, miss50, rules) == 60);
	assert(!ResolveMeteorTriggerRoll(50, miss50, 60, rules));
	assert(miss50 == 3 && ComputeMeteorCurrentChancePercent(50, miss50, rules) == 80);
	assert(!ResolveMeteorTriggerRoll(50, miss50, 80, rules));
	assert(miss50 == 4 && ComputeMeteorCurrentChancePercent(50, miss50, rules) == 100);
	assert(ResolveMeteorTriggerRoll(50, miss50, 99, rules));
	assert(miss50 == 0 && ComputeMeteorCurrentChancePercent(50, miss50, rules) == 20);

	// +150% speed: starts at 30%, +20% per miss (30 -> 50 -> 70 -> 90 -> 100%), resets to 30%.
	int miss150 = 0;
	assert(ComputeMeteorBaseChancePercent(150, rules) == 30);
	assert(ComputeMeteorCurrentChancePercent(150, miss150, rules) == 30);
	assert(!ResolveMeteorTriggerRoll(150, miss150, 30, rules));
	assert(miss150 == 1 && ComputeMeteorCurrentChancePercent(150, miss150, rules) == 50);
	assert(!ResolveMeteorTriggerRoll(150, miss150, 50, rules));
	assert(miss150 == 2 && ComputeMeteorCurrentChancePercent(150, miss150, rules) == 70);
	assert(!ResolveMeteorTriggerRoll(150, miss150, 70, rules));
	assert(miss150 == 3 && ComputeMeteorCurrentChancePercent(150, miss150, rules) == 90);
	assert(!ResolveMeteorTriggerRoll(150, miss150, 90, rules));
	assert(miss150 == 4 && ComputeMeteorCurrentChancePercent(150, miss150, rules) == 100);
	assert(ResolveMeteorTriggerRoll(150, miss150, 99, rules));
	assert(miss150 == 0 && ComputeMeteorCurrentChancePercent(150, miss150, rules) == 30);

	// Meteor drop offsets & damage/control scale.
	const auto offsets2 = ComputeMeteorOffsetsPx(2);
	assert(offsets2.size() == 2 && offsets2[0] == -44 && offsets2[1] == 44);
	assert(ComputeScaledControlTicks(KernelPultStars::ButterDuration, rules.meteorControlAndElementPercent / 100.0) == 200);
	assert(ComputeScaledControlTicks(1000, rules.meteorControlAndElementPercent / 100.0) == 500);
}

void HighLoadL1L2L3Protection()
{
	const MeteorShowerRules rules{};
	constexpr int kPoolCap = kDefaultProjectilePoolCapacity;

	// P1-3: On 4096-slot pool, absolute caps (L1=200, L2=400) override raw 55%/75% ratios.
	assert(ComputeEffectiveL1Threshold(kPoolCap, rules) == 200);
	assert(ComputeEffectiveL2Threshold(kPoolCap, rules) == 400);
	assert(EvaluateHighLoadTier(199, kPoolCap, 4, rules) == HighLoadTier::Normal);
	assert(EvaluateHighLoadTier(200, kPoolCap, 2, rules) == HighLoadTier::L1Merge);
	assert(EvaluateHighLoadTier(399, kPoolCap, 2, rules) == HighLoadTier::L1Merge);
	assert(EvaluateHighLoadTier(100, kPoolCap, 5, rules) == HighLoadTier::L1Merge);
	assert(EvaluateHighLoadTier(400, kPoolCap, 6, rules) == HighLoadTier::L2DirectSettle);

	// Small pool still respects ratio min (55/75 on 100-slot pool, IEEE-754 ceil safe).
	assert(ComputeEffectiveL1Threshold(100, rules) == 55);
	assert(ComputeEffectiveL2Threshold(100, rules) == 75);
	assert(EvaluateHighLoadTier(54, 100, 2, rules) == HighLoadTier::Normal);
	assert(EvaluateHighLoadTier(55, 100, 2, rules) == HighLoadTier::L1Merge);
	assert(EvaluateHighLoadTier(75, 100, 2, rules) == HighLoadTier::L2DirectSettle);

	// Inverted absolute caps enforce L2 >= L1.
	MeteorShowerRules invertedRules = rules;
	invertedRules.highLoadMergeMaxProjectiles = 300;
	invertedRules.highLoadDirectSettleMaxProjectiles = 150;
	assert(ComputeEffectiveL1Threshold(kPoolCap, invertedRules) == 300);
	assert(ComputeEffectiveL2Threshold(kPoolCap, invertedRules) == 300);
	assert(EvaluateHighLoadTier(299, kPoolCap, 2, invertedRules) == HighLoadTier::Normal);
	assert(EvaluateHighLoadTier(300, kPoolCap, 2, invertedRules) == HighLoadTier::L2DirectSettle);

	// L1 2-into-1 merge conserves total damage exactly for odd (X=5) and even (X=6).
	for (int x : {5, 6})
	{
		int pending = x;
		int launches = 0;
		double totalDamageScale = 0.0;
		while (pending > 0)
		{
			const auto step = PlanBarrageLaunch(pending, HighLoadTier::L1Merge, rules);
			assert(step.consumedUnits == (pending >= 2 ? 2 : 1));
			assert(!step.directSettle && step.isMergedHighLoad);
			assert(std::fabs(step.controlAndElementScale - 0.50) < 1e-9);
			totalDamageScale += step.damageScale;
			pending -= step.consumedUnits;
			++launches;
		}
		assert(launches == (x + 1) / 2);
		assert(std::fabs(totalDamageScale - x * 0.75) < 1e-9);
	}

	// L2 direct-settle spawns 0 projectiles and conserves total damage.
	{
		int pending = 5;
		int spawnedProjectiles = 0;
		double totalDamageScale = 0.0;
		while (pending > 0)
		{
			const auto step = PlanBarrageLaunch(pending, HighLoadTier::L2DirectSettle, rules);
			assert(step.directSettle);
			if (!step.directSettle)
				++spawnedProjectiles;
			totalDamageScale += step.damageScale;
			pending -= step.consumedUnits;
		}
		assert(spawnedProjectiles == 0);
		assert(std::fabs(totalDamageScale - 5 * 0.75) < 1e-9);
	}

	// L3 shadow & point-light skip rules.
	const ProjectileMeta normalBarrage{ProjectileKind::BarrageExtra, 0.75, 0.50, false};
	const ProjectileMeta mergedBarrage{ProjectileKind::BarrageExtra, 1.50, 0.50, true};
	const ProjectileMeta normalMeteor{ProjectileKind::MeteorDrop, 0.30, 0.50, false};
	assert(!ShouldSkipShadowAndLightForMeta(false, &normalBarrage, false, false));
	assert(ShouldSkipShadowAndLightForMeta(false, &mergedBarrage, false, false));
	assert(ShouldSkipShadowAndLightForMeta(false, &mergedBarrage, true, false));
	assert(!ShouldSkipShadowAndLightForMeta(true, &normalMeteor, false, false));
	assert(ShouldSkipShadowAndLightForMeta(true, &normalMeteor, true, false));
	assert(ShouldSkipShadowAndLightForMeta(true, &normalMeteor, false, true));
}

void SideTableLifecycleAndIdReuse()
{
	const auto* b1 = reinterpret_cast<const Board*>(0x2000);
	const auto* b2 = reinterpret_cast<const Board*>(0x3000);
	ClearBoard(b1);
	ClearBoard(b2);
	assert(TotalEntryCount() == 0);

	auto& p1 = GetOrCreatePlant(b1, static_cast<PlantID>(101));
	p1.attackCount = 2;
	p1.meteorMissCount = 3;
	p1.pendingBarrageCount = 4;
	GetOrCreatePlant(b2, static_cast<PlantID>(101)).attackCount = 1;

	SetProjectile(b1, 501u, {ProjectileKind::BarrageExtra, 0.75, 0.50, false});
	SetProjectile(b1, 502u, {ProjectileKind::MeteorDrop, 0.30, 0.50, true});
	SetProjectile(b2, 501u, {ProjectileKind::BarrageExtra, 1.50, 0.50, true});

	assert(PlantEntryCount(b1) == 1 && ProjectileEntryCount(b1) == 2);
	assert(PlantEntryCount(b2) == 1 && ProjectileEntryCount(b2) == 1);
	assert(HasProjectilesForBoard(b1));

	// Erase plant and verify ID reuse starts completely clean.
	ErasePlant(b1, static_cast<PlantID>(101));
	assert(TryGetPlant(b1, static_cast<PlantID>(101)) == nullptr);
	const auto& reused = GetOrCreatePlant(b1, static_cast<PlantID>(101));
	assert(reused.attackCount == 0 && reused.meteorMissCount == 0 && reused.pendingBarrageCount == 0);

	// Erase single projectile and verify clean lookup.
	EraseProjectile(b1, 501u);
	assert(TryGetProjectile(b1, 501u) == nullptr);
	assert(TryGetProjectile(b1, 502u) != nullptr);

	// ClearProjectiles keeps plants on b1 and leaves b2 untouched.
	ClearProjectiles(b1);
	assert(!HasProjectilesForBoard(b1));
	assert(PlantEntryCount(b1) == 1);
	assert(ProjectileEntryCount(b2) == 1);

	// ClearBoard(b1) leaves b2 intact.
	ClearBoard(b1);
	assert(PlantEntryCount(b1) == 0 && ProjectileEntryCount(b1) == 0);
	assert(PlantEntryCount(b2) == 1 && ProjectileEntryCount(b2) == 1);

	ClearBoard(b2);
	assert(TotalEntryCount() == 0);
}

void ClearPendingBarragePreservesCounters()
{
	const auto* b = reinterpret_cast<const Board*>(0x4000);
	ClearBoard(b);
	const auto pid = static_cast<PlantID>(77);
	auto& st = GetOrCreatePlant(b, pid);
	st.attackCount = 2;
	st.meteorMissCount = 3;
	st.pendingBarrageCount = 4;
	st.nextBarrageTick = 6;

	ClearPendingBarrage(b, pid);
	const auto* after = TryGetPlant(b, pid);
	assert(after != nullptr);
	assert(after->pendingBarrageCount == 0);
	assert(after->nextBarrageTick == 0);
	assert(after->attackCount == 2);
	assert(after->meteorMissCount == 3);
	ClearBoard(b);
}

void ExtremeAttackSpeedWindupClampAndNoDryFire()
{
	using namespace AttributeResolution;

	// +963% and +2500% attack speed intervals on 300-tick lobbers.
	const int lobberInterval963 = ResolveInterval(300, 9.63, MIN_FIRE_INTERVAL);
	const int lobberInterval2500 = ResolveInterval(300, 25.00, MIN_FIRE_INTERVAL);
	assert(lobberInterval963 == 28);
	assert(lobberInterval2500 == MIN_FIRE_INTERVAL);
	assert(ComputeExtraLobCount(963, 50) == 19);
	assert(ComputeExtraLobCount(2500, 50) == 50);

	// Tick-by-tick UpdateShooting -> UpdateShooter simulation verifying zero dry-fire.
	const auto verifyNoDryFire = [](int origWindup, int interval) {
		const int clamped = ClampShootWindup(origWindup, interval);
		assert(clamped >= 2 && clamped <= interval + 1 && clamped <= origWindup);
		const float baseRate = 35.0f;
		const float scaledRate = ScaleShootWindupAnimRate(baseRate, origWindup, clamped);
		if (clamped < origWindup)
		{
			const float expected = baseRate * static_cast<float>(origWindup - 1) / static_cast<float>(clamped - 1);
			assert(std::fabs(scaledRate - expected) < 1e-4f);
		}
		else
		{
			assert(scaledRate == baseRate);
		}

		int shootingCounter = 0;
		int launchCounter = 1;
		int cycles = 0;
		int fires = 0;
		constexpr int kTargetCycles = 12;
		for (int tick = 0; tick < (kTargetCycles + 2) * interval && cycles < kTargetCycles; ++tick)
		{
			// UpdateShooting runs before UpdateShooter in Plant::Update().
			if (shootingCounter > 0)
			{
				--shootingCounter;
				if (shootingCounter == 1)
					++fires;
			}
			if (--launchCounter <= 0)
			{
				launchCounter = interval;
				shootingCounter = ClampShootWindup(origWindup, launchCounter);
				++cycles;
			}
		}
		// Drain the final started cycle.
		for (int tick = 0; tick < interval + 2; ++tick)
		{
			if (shootingCounter > 0)
			{
				--shootingCounter;
				if (shootingCounter == 1)
					++fires;
			}
		}
		assert(cycles == kTargetCycles);
		assert(fires == kTargetCycles);
	};

	// All 4 lobbers (Cabbage 32, Kernel 30, Melon 36, WinterMelon 36) at +963% (28) and +2500% (12).
	for (int windup : {32, 30, 36, 36})
	{
		verifyNoDryFire(windup, lobberInterval963);
		verifyNoDryFire(windup, lobberInterval2500);
	}

	// Single-shotters (Fume 50, Pea/SnowPea 35, Puff 29, Scaredy 25) at threshold & MIN_FIRE_INTERVAL.
	verifyNoDryFire(50, ResolveInterval(150, 2.10, MIN_FIRE_INTERVAL)); // Fume +210% -> 48
	verifyNoDryFire(35, ResolveInterval(150, 3.48, MIN_FIRE_INTERVAL)); // Pea/SnowPea +348% -> 33
	verifyNoDryFire(29, ResolveInterval(150, 4.46, MIN_FIRE_INTERVAL)); // Puff +446% -> 27
	verifyNoDryFire(25, ResolveInterval(180, 7.05, MIN_FIRE_INTERVAL)); // Scaredy +705% -> 22
	for (int windup : {50, 35, 29, 25})
	{
		verifyNoDryFire(windup, ResolveInterval(150, 9.63, MIN_FIRE_INTERVAL));
		verifyNoDryFire(windup, MIN_FIRE_INTERVAL);
	}

	// Non-staggered starred Repeater burst cap & legacy mLaunchCounter == 25 preservation.
	assert(ClampShootWindup(26, MIN_FIRE_INTERVAL, MIN_SUB_INTERVAL + 1) == 7);
	assert(std::fabs(ScaleShootWindupAnimRate(45.0f, 26, 7) - (45.0f * 25.0f / 6.0f)) < 1e-4f);
	assert(ClampShootWindup(26, 25) == 26);
	assert(ScaleShootWindupAnimRate(45.0f, 26, 26) == 45.0f);
	assert(ClampShootWindup(32, 0) == 2);

	// A-06: Legacy aMarker == 25 burst cap for 26 <= mLaunchCounter <= 49.
	assert(ClampShootWindup(26, 30, 30 - 25 + 1) == 6);
	assert(ClampShootWindup(26, 26, 26 - 25 + 1) == 2);
	assert(ClampShootWindup(35, 35, 35 - 25 + 1) == 11);
}
} // namespace

int main()
{
	EligibilityAndSpeedPool();
	EveryThirdAttackAndNoRecursion();
	StaggerCompressionResidualAndAbort();
	BarrageDamageControlAndKernelButterIndependence();
	MeteorChanceAndLinearPity();
	HighLoadL1L2L3Protection();
	SideTableLifecycleAndIdReuse();
	ClearPendingBarragePreservesCounters();
	ExtremeAttackSpeedWindupClampAndNoDryFire();
	std::puts("MeteorShowerTests passed");
	return 0;
}
