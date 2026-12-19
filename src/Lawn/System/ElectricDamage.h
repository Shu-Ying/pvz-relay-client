#pragma once
#include "ConstEnums.h"

namespace ElectricDamage
{
constexpr float Conductivity(int metals, bool wet)
{
	return (metals >= 2 ? 1.70f : metals == 1 ? 1.35f : 1.0f) + (wet ? .25f : 0.0f);
}

constexpr bool PopsBalloon(SeedType source, ZombiePhase phase, bool arc, DamageTag tag)
{
	return source == SEED_LIGHTNING_REED && phase == PHASE_BALLOON_FLYING && arc && tag == DamageTag::Shock;
}

constexpr bool ElectricFinisher(DamageTag tag, bool arc, int shocked, int before, int after, int maximum)
{
	return ((arc && (tag == DamageTag::Normal || tag == DamageTag::Shock)) || (tag == DamageTag::Shock && shocked > 0)) &&
		before > 0 && after < before && (after <= 0 || (before >= maximum / 3 && after < maximum / 3));
}

constexpr bool ElectricBody(ZombieType type, bool vase)
{
	if (vase) return false;
	switch (type)
	{
	case ZOMBIE_NORMAL: case ZOMBIE_FLAG: case ZOMBIE_TRAFFIC_CONE: case ZOMBIE_PAIL:
	case ZOMBIE_DOOR: case ZOMBIE_FOOTBALL: case ZOMBIE_POLEVAULTER: case ZOMBIE_NEWSPAPER:
	case ZOMBIE_DANCER: case ZOMBIE_BACKUP_DANCER: case ZOMBIE_DUCKY_TUBE: case ZOMBIE_SNORKEL:
	case ZOMBIE_DOLPHIN_RIDER: case ZOMBIE_JACK_IN_THE_BOX: case ZOMBIE_BALLOON:
	case ZOMBIE_POGO: case ZOMBIE_LADDER: case ZOMBIE_BOBSLED:
		return true;
	default:
		return false;
	}
}

static_assert(ElectricBody(ZOMBIE_NORMAL, false) && ElectricFinisher(DamageTag::Normal, true, 0, 169, 89, 270));
static_assert(!ElectricFinisher(DamageTag::Normal, true, 0, 170, 90, 270));
static_assert(ElectricFinisher(DamageTag::Shock, false, 400, 80, 0, 270));
static_assert(!ElectricFinisher(DamageTag::Shock, false, 0, 80, 0, 270));
static_assert(!ElectricFinisher(DamageTag::Normal, false, 400, 80, 0, 270));
static_assert(!ElectricFinisher(DamageTag::Fire, true, 400, 80, 0, 270));
static_assert(!ElectricBody(ZOMBIE_NORMAL, true) && !ElectricBody(ZOMBIE_GARGANTUAR, false) &&
	!ElectricBody(ZOMBIE_REDEYE_GARGANTUAR, false) && !ElectricBody(ZOMBIE_ZAMBONI, false) &&
	!ElectricBody(ZOMBIE_CATAPULT, false) && !ElectricBody(ZOMBIE_BOSS, false) && !ElectricBody(ZOMBIE_BUNGEE, false));
}
