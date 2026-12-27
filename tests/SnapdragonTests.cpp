#include "../src/Lawn/System/SnapdragonRules.h"
#include "../src/Lawn/System/SnapdragonSideTable.h"
#include "../src/Lawn/System/AttributeResolution.h"
#include <cassert>
#include <cmath>
#include <cstdio>

namespace
{
void ForwardRangeAndBounds()
{
	// Plant at col 2 (mX = 200, row = 2): 0-2 star covers 3x2 forward [240..440], rows 1..3.
	const auto span2 = SnapdragonRules::HorizontalSpan(200, 2);
	assert(span2.xMin == 240 && span2.xMax == 440);

	// 3-star ready covers 3x3 forward [240..520], rows 1..3.
	const auto span3 = SnapdragonRules::HorizontalSpan(200, 3);
	assert(span3.xMin == 240 && span3.xMax == 520);

	// Point-blank biting zombie overlapping front half of plant tile is hit.
	assert(SnapdragonRules::RectOverlapsForwardRange(200, 2, 2, 1, 2, 230, 30));
	// Zombie strictly behind plant is NEVER hit.
	assert(!SnapdragonRules::RectOverlapsForwardRange(200, 2, 2, 1, 2, 160, 80));
	// Adjacent rows (row 1 and row 3) hit; row 0 and row 4 out of range.
	assert(SnapdragonRules::RectOverlapsForwardRange(200, 2, 2, 1, 1, 300, 40));
	assert(SnapdragonRules::RectOverlapsForwardRange(200, 2, 2, 1, 3, 420, 40));
	assert(!SnapdragonRules::RectOverlapsForwardRange(200, 2, 2, 1, 0, 300, 40));
	assert(!SnapdragonRules::RectOverlapsForwardRange(200, 2, 2, 1, 4, 300, 40));
	// Col +3 out of 3x2 normal range, inside 3x3 burst range.
	assert(!SnapdragonRules::RectOverlapsForwardRange(200, 2, 2, 1, 2, 460, 40));
	assert(SnapdragonRules::RectOverlapsForwardRange(200, 2, 3, 1, 2, 460, 40));
	// Boss head band check.
	assert(SnapdragonRules::RectOverlapsForwardRange(200, 2, 2, 1, 0, 360, 60, true, 180, 90, 180, 480));
	assert(!SnapdragonRules::RectOverlapsForwardRange(200, 2, 2, 1, 0, 360, 60, true, 60, 90, 180, 480));
}

void HitKeyframeAndDamageFlags()
{
	// Frame 18..20 of 41-frame attack (0.45 progress).
	assert(!SnapdragonRules::IsHitKeyframeCrossed(0.40f, 0.44f));
	assert(SnapdragonRules::IsHitKeyframeCrossed(0.44f, 0.46f));
	assert(!SnapdragonRules::IsHitKeyframeCrossed(0.46f, 0.50f));

	// Zombie flags: Fire piercing, bypasses front shield, per-zombie crit, NO DAMAGE_EXPLOSION.
	const unsigned zf = SnapdragonRules::ZombieHitFlags();
	assert((zf & (1U << DamageFlags::DAMAGE_PLANT_ATTACK)) != 0);
	assert((zf & (1U << DamageFlags::DAMAGE_BYPASSES_SHIELD)) != 0);
	assert((zf & (1U << DamageFlags::DAMAGE_AREA_OR_PIERCING)) != 0);
	assert((zf & (1U << DamageFlags::DAMAGE_CAN_PLANT_CRIT)) != 0);
	assert((zf & (1U << DamageFlags::DAMAGE_EXPLOSION)) == 0);

	// Ground armor flags: NO crit, NO explosion, bypasses shield.
	const unsigned af = SnapdragonRules::GroundArmorHitFlags();
	assert((af & (1U << DamageFlags::DAMAGE_CAN_PLANT_CRIT)) == 0);
	assert((af & (1U << DamageFlags::DAMAGE_EXPLOSION)) == 0);
	assert((af & (1U << DamageFlags::DAMAGE_BYPASSES_SHIELD)) != 0);
}

void StarProgressionAndFormulas()
{
	// 1-star: +12% attack speed into interval denominator (190 / 1.12 = 170 ticks).
	const int interval1 = AttributeResolution::ResolveInterval(190, 0.12, 12);
	assert(interval1 == static_cast<int>(std::lround(190.0 / 1.12)));

	// 2-star: active elemental state check (strictly excludes vases and partial gauges).
	assert(!SnapdragonRules::HasActiveElementalState(false, false, false, 0, 0));
	assert(SnapdragonRules::HasActiveElementalState(false, true, false, 0, 0));
	assert(SnapdragonRules::HasActiveElementalState(false, false, true, 0, 0));
	assert(SnapdragonRules::HasActiveElementalState(false, false, false, 200, 0));
	assert(SnapdragonRules::HasActiveElementalState(false, false, false, 0, 35));
	assert(!SnapdragonRules::HasActiveElementalState(true, true, true, 200, 35));

	// 2-star + 3-star burn buildup: 20% -> 25% -> 25% * 1.5 = 37.5%.
	const auto burn0 = SnapdragonRules::ComputeBurnBuildup(20, 0, false, 1.5);
	assert(burn0.basePercent == 20 && burn0.ratio == 1.0);
	const auto burn2 = SnapdragonRules::ComputeBurnBuildup(20, 5, false, 1.5);
	assert(burn2.basePercent == 25 && burn2.ratio == 1.0);
	const auto burn3 = SnapdragonRules::ComputeBurnBuildup(20, 5, true, 1.5);
	assert(burn3.basePercent == 25 && burn3.ratio == 1.5);

	// Unified damage formula: 30 * (1 + 0.15) * 1.5 = 51.75 -> 52.
	const int dmg3Elem = AttributeResolution::ResolveAdditiveValue(30, 0.0, 0.15, 1.5);
	assert(dmg3Elem == 52);
}

void Star3CounterAndGroundArmorIsolation()
{
	uint8_t counter = 0;
	// Pure ground-armor clear or empty breath NEVER advances counter.
	SnapdragonRules::UpdateBurstCounterAfterHit(counter, true, 4, false, false);
	assert(counter == 0);

	// 4 valid living-zombie hits charge burst ready state.
	for (int i = 1; i <= 4; ++i)
	{
		SnapdragonRules::UpdateBurstCounterAfterHit(counter, true, 4, false, true);
		assert(counter == static_cast<uint8_t>(i));
	}
	assert(SnapdragonRules::IsBurstReady(true, counter, 4));
	assert(!SnapdragonRules::IsBurstReady(false, counter, 4));

	// Ground Armor Rule 5: ready state with NO living zombie in 3x3 falls back to 3x2 normal breath
	// and preserves ready state without consuming counter.
	const bool shotForArmorOnly = SnapdragonRules::ResolveShotType(true, false);
	assert(!shotForArmorOnly);
	SnapdragonRules::UpdateBurstCounterAfterHit(counter, true, 4, shotForArmorOnly, false);
	assert(counter == 4 && SnapdragonRules::IsBurstReady(true, counter, 4));

	// Even an attempted burst cannot spend a charge without a living hit.
	SnapdragonRules::UpdateBurstCounterAfterHit(counter, true, 4, true, false);
	assert(counter == 4);

	// 5th breath with living zombie in 3x3 upgrades to burst and resets counter to 0.
	const bool shotForZombie = SnapdragonRules::ResolveShotType(true, true);
	assert(shotForZombie);
	SnapdragonRules::UpdateBurstCounterAfterHit(counter, true, 4, shotForZombie, true);
	assert(counter == 0 && !SnapdragonRules::IsBurstReady(true, counter, 4));
}

void SideTableLifecycle()
{
	const auto* b1 = reinterpret_cast<const Board*>(0x1000);
	const auto* b2 = reinterpret_cast<const Board*>(0x2000);
	assert(SnapdragonSideTable::TotalEntryCount() == 0);

	auto& s1 = SnapdragonSideTable::GetOrCreate(b1, static_cast<PlantID>(11));
	s1.burstHitCounter = 3;
	auto& s2 = SnapdragonSideTable::GetOrCreate(b1, static_cast<PlantID>(12));
	s2.burstHitCounter = 4;
	SnapdragonSideTable::GetOrCreate(b2, static_cast<PlantID>(11)).burstHitCounter = 1;
	assert(SnapdragonSideTable::BoardEntryCount(b1) == 2);
	assert(SnapdragonSideTable::BoardEntryCount(b2) == 1);

	SnapdragonSideTable::Erase(b1, static_cast<PlantID>(11));
	assert(SnapdragonSideTable::TryGet(b1, static_cast<PlantID>(11)) == nullptr);
	assert(SnapdragonSideTable::BoardEntryCount(b1) == 1);

	SnapdragonSideTable::ClearBoard(b1);
	assert(SnapdragonSideTable::BoardEntryCount(b1) == 0);
	assert(SnapdragonSideTable::BoardEntryCount(b2) == 1);

	SnapdragonSideTable::ClearBoard(b2);
	assert(SnapdragonSideTable::TotalEntryCount() == 0);
}

void BreathVisualCoverageAndClamping()
{
	// 0-2 star interior (col=2, row=2, 5-row): 3 rows (1,2,3) x 2 cols (3..4), full scale.
	const auto p2 = SnapdragonRules::ComputeBreathVisualPlan(2, 2, 5, 2, 1);
	assert(p2.rowCount == 3);
	assert(p2.rows[0].targetRow == 1 && std::fabs(p2.rows[0].initialPhase - 0.04f) < 1e-5f);
	assert(p2.rows[1].targetRow == 2 && p2.rows[1].initialPhase == 0.0f);
	assert(p2.rows[2].targetRow == 3 && std::fabs(p2.rows[2].initialPhase - 0.04f) < 1e-5f);
	assert(p2.minCol == 3 && p2.maxCol == 4);
	assert(std::fabs(p2.scaleX - 1.0f) < 1e-5f && std::fabs(p2.scaleY - 1.0f) < 1e-5f);

	// 3-star interior (col=2, row=2, 5-row): 3 rows (1,2,3) x 3 cols (3..5), full scale.
	const auto p3 = SnapdragonRules::ComputeBreathVisualPlan(2, 2, 5, 3, 1);
	assert(p3.rowCount == 3 && p3.minCol == 3 && p3.maxCol == 5);
	assert(std::fabs(p3.scaleX - 1.0f) < 1e-5f);

	// Top row (row=0): strictly 2 rows (0, 1), never overflows above row 0.
	const auto top = SnapdragonRules::ComputeBreathVisualPlan(3, 0, 5, 2, 1);
	assert(top.rowCount == 2 && top.rows[0].targetRow == 0 && top.rows[1].targetRow == 1);
	assert(top.rows[0].initialPhase == 0.0f && std::fabs(top.rows[1].initialPhase - 0.04f) < 1e-5f);

	// Bottom row on 5-row map (row=4): strictly 2 rows (3, 4), never overflows below row 4.
	const auto bot5 = SnapdragonRules::ComputeBreathVisualPlan(3, 4, 5, 2, 1);
	assert(bot5.rowCount == 2 && bot5.rows[0].targetRow == 3 && bot5.rows[1].targetRow == 4);
	assert(std::fabs(bot5.scaleY - 1.0f) < 1e-5f);

	// Bottom row on 6-row Pool/Fog map (row=5): strictly 2 rows (4, 5), scaleY=0.90f.
	const auto bot6 = SnapdragonRules::ComputeBreathVisualPlan(3, 5, 6, 3, 1);
	assert(bot6.rowCount == 2 && bot6.rows[0].targetRow == 4 && bot6.rows[1].targetRow == 5);
	assert(std::fabs(bot6.scaleY - 0.90f) < 1e-5f);

	// Right-edge clamping: col=6 (2-col fits full, 3-col clamps), col=7 (both clamp), col=8 (min clamp 0.35).
	const auto c6_2 = SnapdragonRules::ComputeBreathVisualPlan(6, 2, 5, 2, 1);
	const auto c6_3 = SnapdragonRules::ComputeBreathVisualPlan(6, 2, 5, 3, 1);
	const auto c7_2 = SnapdragonRules::ComputeBreathVisualPlan(7, 2, 5, 2, 1);
	const auto c7_3 = SnapdragonRules::ComputeBreathVisualPlan(7, 2, 5, 3, 1);
	const auto c8_2 = SnapdragonRules::ComputeBreathVisualPlan(8, 2, 5, 2, 1);
	assert(c6_2.minCol == 7 && c6_2.maxCol == 8 && std::fabs(c6_2.scaleX - 1.0f) < 1e-5f);
	assert(c6_3.minCol == 7 && c6_3.maxCol == 8 && c6_3.scaleX > 0.70f && c6_3.scaleX < 0.85f);
	assert(c7_2.minCol == 8 && c7_2.maxCol == 8 && c7_2.scaleX > 0.60f && c7_2.scaleX < 0.72f);
	assert(c7_3.minCol == 8 && c7_3.maxCol == 8 && c7_3.scaleX > 0.40f && c7_3.scaleX < 0.52f);
	assert(c8_2.minCol == 8 && c8_2.maxCol == 8 && std::fabs(c8_2.scaleX - 0.35f) < 1e-5f);
}
}

int main()
{
	ForwardRangeAndBounds();
	HitKeyframeAndDamageFlags();
	StarProgressionAndFormulas();
	Star3CounterAndGroundArmorIsolation();
	SideTableLifecycle();
	BreathVisualCoverageAndClamping();
	std::puts("SnapdragonTests passed");
	return 0;
}
