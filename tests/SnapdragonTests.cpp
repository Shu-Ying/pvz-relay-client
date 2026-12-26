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
}

int main()
{
	ForwardRangeAndBounds();
	HitKeyframeAndDamageFlags();
	StarProgressionAndFormulas();
	Star3CounterAndGroundArmorIsolation();
	SideTableLifecycle();
	std::puts("SnapdragonTests passed");
	return 0;
}
