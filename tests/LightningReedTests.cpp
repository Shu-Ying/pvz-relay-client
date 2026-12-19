#include "Lawn/System/LightningReed.h"
#include "Lawn/System/ElectricDamage.h"
#include "Lawn/System/AttributeResolution.h"
#include <cassert>
#include <cstdio>

using namespace Reed;
using namespace ElectricDamage;

int main()
{
	assert(InWindow(2, 200, 1, 100, 40, 60, 360));
	assert(InWindow(2, 200, 3, 560, 40, 60, 360));
	assert(!InWindow(2, 200, 2, 99, 40, 60, 360));
	assert(!InWindow(2, 200, 2, 561, 40, 60, 360));
	assert(!InWindow(2, 200, 4, 200, 40, 60, 360));
	std::puts("1 PASS: three rows and inclusive horizontal bounds");

	for (bool airCloser : {true, false})
	{
		const auto air = Rank(true, true, airCloser ? 25.f : 400.f, 120, 1);
		const auto ground = Rank(true, false, 100, 110, 2);
		assert((air < ground) == airCloser);
		assert(CanHitAir(true, true) && !CanHitAir(false, true) && CanHitAir(false, false));
		assert(PopsBalloon(SEED_LIGHTNING_REED, PHASE_BALLOON_FLYING, true, DamageTag::Shock));
		assert(!PopsBalloon(SEED_LIGHTNING_REED, PHASE_BALLOON_FLYING, true, DamageTag::Normal));
	}
	assert(Rank(false, true, 100, 3, 2) < Rank(false, false, 10, 2, 1));
	assert(Rank(false, true, 100, 3, 2) < Rank(false, true, 100, 3, 3));
	std::puts("2 PASS: balloon primary order, pop, ground-only jumps and burst");

	for (int duration = 12; duration <= 100; ++duration)
	{
		int releases = 0;
		for (int t = 1; t <= duration; ++t)
			releases += Release(float(t-1)/duration, float(t)/duration);
		assert(releases == 1);
	}
	assert(InWindow(2, 200, 2, 300, 40, 60, 360));
	assert(!InWindow(2, 200, 2, 700, 40, 60, 360));
	assert(!InWindow(2, 200, 5, 300, 40, 60, 360));
	assert(InWindow(4, 560, 5, 700, 40, 60, 360));
	std::puts("3 PASS: release crossing, portal exit, row and plant movement");

	for (bool burst : {false, true})
	{
		assert(Flags(burst) & (1u << DAMAGE_BYPASSES_SHIELD));
		assert(bool(Flags(burst) & (1u << DAMAGE_CAN_PLANT_CRIT)) == !burst);
		assert(Flags(burst) & (1u << DAMAGE_ELECTRIC_ARC));
	}
	assert(Conductivity(1, false) == 1.35f && Conductivity(2, true) == 1.95f);
	std::puts("4 PASS: bypass flags, crit isolation and metal conductivity");

	assert(HitLimit(3, 0) == 4 && HitLimit(3, 2) == 6);
	assert(!InRadius(180*180, 140) && InRadius(180*180, 180));
	assert(InRadius(90*90, 90) && !InRadius(91*91, 90));
	assert(AttributeResolution::ResolveInterval(140, .12) == 125);
	assert(Bonus(true,true,20) == 20 && Bonus(false,true,20) == 20 && Bonus(false,false,20) == 0);
	int counter = 0;
	for (int shot = 1; shot <= 10; ++shot)
	{
		const bool thunder = Advance(counter, 5);
		assert(thunder == (shot % 5 == 0));
		assert(Scale(12, thunder, 250) == (thunder ? 30 : 12));
		assert(Scale(12, thunder, 200) == (thunder ? 24 : 12));
		assert(Scale(10, thunder, 150) == (thunder ? 15 : 10));
	}
	assert(Burst(true, false, 1) && !Burst(true, false, 0) && !Burst(true, true, 400));
	assert(Buildup(false, true, 12) == 0);
	std::puts("5 PASS: speed, nonstacking bonus, fifth hit, no recursive burst");

	assert(ElectricFinisher(DamageTag::Shock, true, 0, 100, 88, 270));
	assert(ElectricBody(ZOMBIE_NORMAL, false));
	for (auto type : {ZOMBIE_GARGANTUAR, ZOMBIE_REDEYE_GARGANTUAR, ZOMBIE_ZAMBONI, ZOMBIE_CATAPULT, ZOMBIE_BOSS, ZOMBIE_BUNGEE})
		assert(!ElectricBody(type, false));
	assert(VisibleTarget(true, false, false) && !VisibleTarget(false, false, false));
	assert(!ElectricBody(ZOMBIE_NORMAL, true) && !Buildup(true, false, 12));
	std::puts("6 PASS: electric threshold, immune types and vase exclusion");
}
