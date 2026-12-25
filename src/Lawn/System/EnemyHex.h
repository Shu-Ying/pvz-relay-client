#ifndef PVZ_ENEMY_HEX_H
#define PVZ_ENEMY_HEX_H

#include "ActiveGameConfig.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <format>
#include <limits>
#include <numeric>
#include <span>
#include <string>
#include <string_view>
#include <vector>

enum class EnemyHex
{
	ThickHide,
	ReinforcedPlating,
	ForcedMarch,
	RazorBite,
	ElementalWard,
	RelayMomentum,
	HeavyTenacity,
	LowHpFrenzy,
	AntiMagnetRivets,
	DeflectiveArmor,
	CorrosiveDeathrattle,
	EmergencyBarrier,
	DamageCap,
	UnyieldingMarch,
	NanoRepair,
	LethalRelay,
	SteelReinforcement,
	JackDeathBox,
	GargantuarAllyThrow,
	ArmorRelay,
};

inline constexpr bool IsEnemyHexRetired(EnemyHex theHex)
{
	return theHex == EnemyHex::RelayMomentum || theHex == EnemyHex::LethalRelay;
}

inline constexpr std::array ScoreTraits{EnemyHex::DamageCap, EnemyHex::UnyieldingMarch, EnemyHex::NanoRepair, EnemyHex::GargantuarAllyThrow, EnemyHex::LethalRelay, EnemyHex::SteelReinforcement};

struct PersonalCorruption
{
	uint16_t hpBonusPct = 0;
	uint16_t armorBonusPct = 0;
	uint16_t speedBonusPct = 0;
	uint16_t biteBonusPct = 0;
	uint16_t elemResistPct = 0;
	uint8_t prismaticMask = 0;
	uint16_t globalDrBp = 0;
	uint16_t explosiveResistBp = 0;

	constexpr bool Empty() const
	{
		return hpBonusPct == 0 && armorBonusPct == 0 && speedBonusPct == 0 &&
			biteBonusPct == 0 && elemResistPct == 0 && prismaticMask == 0 &&
			globalDrBp == 0 && explosiveResistBp == 0;
	}

	constexpr bool HasPrismatic(EnemyHex theHex) const
	{
		switch (theHex)
		{
		case EnemyHex::DamageCap: return (prismaticMask & (1U << 0)) != 0;
		case EnemyHex::UnyieldingMarch: return (prismaticMask & (1U << 1)) != 0;
		case EnemyHex::NanoRepair: return (prismaticMask & (1U << 2)) != 0;
		case EnemyHex::GargantuarAllyThrow: return (prismaticMask & (1U << 3)) != 0;
		case EnemyHex::LethalRelay: return (prismaticMask & (1U << 4)) != 0;
		case EnemyHex::SteelReinforcement: return (prismaticMask & (1U << 5)) != 0;
		default:                             return false;
		}
	}

	constexpr bool operator==(const PersonalCorruption&) const = default;
};
static_assert(sizeof(PersonalCorruption) == 16);

inline int CombineMultiplicativeBp(int curBp, int addBp, int capBp)
{
	curBp = std::clamp(curBp, 0, 10000);
	addBp = std::clamp(addBp, 0, 10000);
	return std::min(capBp, 10000 - ((10000 - curBp) * (10000 - addBp) + 5000) / 10000);
}

inline int ResolveMultiplicativeBp(std::span<const int> bps, int capBp)
{
	capBp = std::clamp(capBp, 0, 10000);
	if (capBp == 0 || bps.empty())
		return 0;
	std::vector<uint32_t> sorted;
	sorted.reserve(bps.size());
	for (const int raw : bps)
	{
		const uint32_t bp = static_cast<uint32_t>(std::clamp(raw, 0, 10000));
		if (bp == 10000u)
			return capBp;
		if (bp > 0u)
			sorted.push_back(bp);
	}
	if (sorted.empty())
		return 0;
	std::sort(sorted.begin(), sorted.end());

	uint64_t num = 1;
	uint64_t den = 1;
	bool exact = true;
	constexpr uint64_t kMaxDen = std::numeric_limits<uint64_t>::max() / 10ull;
	for (const uint32_t bp : sorted)
	{
		uint64_t factor = 10000ull - bp;
		uint64_t base = 10000ull;
		const uint64_t g0 = std::gcd(factor, base);
		factor /= g0;
		base /= g0;
		const uint64_t g1 = std::gcd(num, base);
		const uint64_t g2 = std::gcd(den, factor);
		const uint64_t nextNum = num / g1;
		const uint64_t nextDen = den / g2;
		const uint64_t nf = factor / g2;
		const uint64_t df = base / g1;
		if (nextDen > kMaxDen / df || nextNum > std::numeric_limits<uint64_t>::max() / nf)
		{
			exact = false;
			break;
		}
		num = nextNum * nf;
		den = nextDen * df;
	}
	if (exact)
	{
		uint64_t q = 0;
		uint64_t r = den - num;
		for (int d = 0; d < 4; ++d)
		{
			r *= 10ull;
			q = q * 10ull + r / den;
			r %= den;
		}
		if (r >= (den + 1ull) / 2ull)
			++q;
		return static_cast<int>(std::min<uint64_t>(q, static_cast<uint64_t>(capBp)));
	}
	double rem = 1.0;
	for (const uint32_t bp : sorted)
		rem *= (1.0 - static_cast<double>(bp) / 10000.0);
	return std::clamp(static_cast<int>(std::lround((1.0 - rem) * 10000.0)), 0, capBp);
}

inline std::string FormatBpPercent(int bp)
{
	bp = std::clamp(bp, 0, 10000);
	return bp % 100 == 0 ? std::format("{}%", bp / 100) : std::format("{:.1f}%", bp / 100.0);
}

struct PersonalCorruptionEntry
{
	std::string id;
	int tier = 1;
	bool operator==(const PersonalCorruptionEntry&) const = default;
};

struct PersonalCorruptionAffixDef
{
	std::string_view id;
	const char* nameKey;
	const char* name;
	const char* descKey;
	const char* desc;
	int silverDefault;
	int goldDefault;
	int prismDefault;
	int cap;

	constexpr bool IsMultiplicativeBp() const
	{
		return id == "global_damage_reduction" || id == "explosion_resistance";
	}

	int Value(int tier) const
	{
		const int maxVal = IsMultiplicativeBp() ? 100 :
			(tier == 3 || id == "corrupt_opening_sun" || id == "corrupt_supply_shortage" ? 1000 :
			id == "corrupt_speed" ? 200 : id == "corrupt_elem_resist" ? 100 : 500);
		return ActiveGameConfig::Int("hex_corruption.affixes." + std::string(id) +
			(tier == 3 ? ".prismatic" : tier == 2 ? ".gold" : ".silver"),
			tier == 3 ? prismDefault : tier == 2 ? goldDefault : silverDefault, 0, maxVal);
	}
	int Cap() const
	{
		const int maxCap = IsMultiplicativeBp() ? 100 :
			(id == "corrupt_armor" ? 100 : id == "corrupt_elem_resist" ? 60 : id == "corrupt_speed" ? 200 :
			id == "corrupt_opening_sun" || id == "corrupt_supply_shortage" ? 1000 : 500);
		return ActiveGameConfig::Int("hex_corruption.affixes." + std::string(id) + ".cap", cap, 0, maxCap);
	}
	int ValueBp(int tier) const { return Value(tier) * 100; }
	int CapBp() const { return Cap() * 100; }
};

inline constexpr std::array PersonalCorruptionAffixDefinitions{
	PersonalCorruptionAffixDef{"corrupt_hp", "RELAY_CORRUPT_HP_NAME", "Corrupted Hide", "RELAY_CORRUPT_HP_DESC", "Zombie max body HP +%d%%.", 15, 28, 45, 100},
	PersonalCorruptionAffixDef{"corrupt_armor", "RELAY_CORRUPT_ARMOR_NAME", "Hardened Shell", "RELAY_CORRUPT_ARMOR_DESC", "Zombie armor durability +%d%%.", 18, 32, 50, 100},
	PersonalCorruptionAffixDef{"corrupt_speed", "RELAY_CORRUPT_SPEED_NAME", "Feverish Stride", "RELAY_CORRUPT_SPEED_DESC", "Zombie base move speed +%d%%.", 6, 12, 18, 36},
	PersonalCorruptionAffixDef{"corrupt_bite", "RELAY_CORRUPT_BITE_NAME", "Ravenous Bite", "RELAY_CORRUPT_BITE_DESC", "Zombie melee bite damage +%d%%.", 20, 38, 60, 120},
	PersonalCorruptionAffixDef{"corrupt_elem_resist", "RELAY_CORRUPT_ELEM_RESIST_NAME", "Elemental Dampening", "RELAY_CORRUPT_ELEM_RESIST_DESC", "Element buildup efficiency -%d%%.", 12, 22, 35, 60},
	PersonalCorruptionAffixDef{"corrupt_opening_sun", "RELAY_CORRUPT_OPENING_SUN_NAME", "Barren Start", "RELAY_CORRUPT_OPENING_SUN_DESC", "Stage opening sun -%d (min 50).", 25, 50, 75, 125},
	PersonalCorruptionAffixDef{"corrupt_supply_shortage", "RELAY_CORRUPT_SUPPLY_SHORTAGE_NAME", "Scarce Supply", "RELAY_CORRUPT_SUPPLY_SHORTAGE_DESC", "Stage transition base supply sun -%d (min 100).", 100, 200, 0, 300},
	PersonalCorruptionAffixDef{"global_damage_reduction", "RELAY_CORRUPT_GLOBAL_DR_NAME", "Resilient Body", "RELAY_CORRUPT_GLOBAL_DR_DESC", "Zombie incoming damage -%d%% (multiplicative).", 5, 10, 15, 25},
	PersonalCorruptionAffixDef{"explosion_resistance", "RELAY_CORRUPT_EXPLOSION_RESIST_NAME", "Blast Plating", "RELAY_CORRUPT_EXPLOSION_RESIST_DESC", "Zombie ash & explosion damage -%d%%, blocks ash instant-kill.", 12, 22, 35, 55},
};

inline const PersonalCorruptionAffixDef* FindPersonalCorruptionAffix(std::string_view theId)
{
	for (const auto& def : PersonalCorruptionAffixDefinitions)
		if (def.id == theId)
			return &def;
	return nullptr;
}

struct EnemyHexDefinition
{
	std::string_view id;
	int tier;
	const char* nameKey;
	const char* name;
	const char* descriptionKey;
	const char* description;
	bool retired = false;
};

inline constexpr std::array EnemyHexDefinitions{
	EnemyHexDefinition{"thick_hide", 1, "RELAY_ENEMY_HEX_THICK_HIDE", "Thick Hide", "RELAY_ENEMY_HEX_THICK_HIDE_DESC", "Body health +25%."},
	EnemyHexDefinition{"reinforced_plating", 1, "RELAY_ENEMY_HEX_REINFORCED_PLATING", "Reinforced Plating", "RELAY_ENEMY_HEX_REINFORCED_PLATING_DESC", "Armor durability +25%."},
	EnemyHexDefinition{"forced_march", 1, "RELAY_ENEMY_HEX_FORCED_MARCH", "Forced March", "RELAY_ENEMY_HEX_FORCED_MARCH_DESC", "Movement speed +18%."},
	EnemyHexDefinition{"razor_bite", 1, "RELAY_ENEMY_HEX_RAZOR_BITE", "Razor Bite", "RELAY_ENEMY_HEX_RAZOR_BITE_DESC", "Bite damage +35%."},
	EnemyHexDefinition{"elemental_ward", 1, "RELAY_ENEMY_HEX_ELEMENTAL_WARD", "Elemental Ward", "RELAY_ENEMY_HEX_ELEMENTAL_WARD_DESC", "Ice, fire and poison buildup -25%."},
	EnemyHexDefinition{"relay_momentum", 1, "RELAY_ENEMY_HEX_RELAY_MOMENTUM", "Relay Momentum", "RELAY_ENEMY_HEX_RELAY_MOMENTUM_DESC", "On relay arrival, heal 20% of max body health and surviving armor. Move 20% faster for 3 s.", true},
	EnemyHexDefinition{"heavy_tenacity", 2, "RELAY_ENEMY_HEX_HEAVY_TENACITY", "Heavy Tenacity", "RELAY_ENEMY_HEX_HEAVY_TENACITY_DESC", "Freeze, slow and stun durations -45%. Element fatigue lasts 8 s."},
	EnemyHexDefinition{"low_hp_frenzy", 2, "RELAY_ENEMY_HEX_LOW_HP_FRENZY", "Low HP Frenzy", "RELAY_ENEMY_HEX_LOW_HP_FRENZY_DESC", "Below 50% body health, movement speed +30% and bite rate +35%."},
	EnemyHexDefinition{"anti_magnet_rivets", 2, "RELAY_ENEMY_HEX_ANTI_MAGNET_RIVETS", "Anti-Magnet Rivets", "RELAY_ENEMY_HEX_ANTI_MAGNET_RIVETS_DESC", "Above 50% durability, metal armor resists removal and loses 45% of maximum durability instead."},
	EnemyHexDefinition{"deflective_armor", 2, "RELAY_ENEMY_HEX_DEFLECTIVE_ARMOR", "Deflective Armor", "RELAY_ENEMY_HEX_DEFLECTIVE_ARMOR_DESC", "Critical bonus damage -40%. Piercing and splash damage -15%."},
	EnemyHexDefinition{"corrosive_deathrattle", 2, "RELAY_ENEMY_HEX_CORROSIVE_DEATHRATTLE", "Corrosive Deathrattle", "RELAY_ENEMY_HEX_CORROSIVE_DEATHRATTLE_DESC", "Enemies worth 5+ points burst on death for 180 plant damage in a 3 by 3 area."},
	EnemyHexDefinition{"emergency_barrier", 2, "RELAY_ENEMY_HEX_EMERGENCY_BARRIER", "Emergency Barrier", "RELAY_ENEMY_HEX_EMERGENCY_BARRIER_DESC", "First hit grants a 4 s barrier worth 25% of max body health, between 150 and 500."},
	EnemyHexDefinition{"damage_cap", 3, "RELAY_ENEMY_HEX_DAMAGE_CAP", "Damage Cap", "RELAY_ENEMY_HEX_DAMAGE_CAP_DESC", "Enemies worth 6+ points cap each hit at 20% of initial total max health, with a minimum cap of 250."},
	EnemyHexDefinition{"unyielding_march", 3, "RELAY_ENEMY_HEX_UNYIELDING_MARCH", "Unyielding March", "RELAY_ENEMY_HEX_UNYIELDING_MARCH_DESC", "Immune to freeze, stun and knockback. Half slow strength. Move speed +5% every 6 s, up to +40%."},
	EnemyHexDefinition{"nano_repair", 3, "RELAY_ENEMY_HEX_NANO_REPAIR", "Nano Repair", "RELAY_ENEMY_HEX_NANO_REPAIR_DESC", "Heal outer armor 8% every 3 s or unarmored body 2% every 1 s. Burning and poison halve healing."},
	EnemyHexDefinition{"lethal_relay", 3, "RELAY_ENEMY_HEX_LETHAL_RELAY", "Lethal Relay", "RELAY_ENEMY_HEX_LETHAL_RELAY_DESC", "Relay adds a 1100 HP metal helmet or refills outer armor, plus a one-time 25% speed boost. Wave intervals -12%.", true},
	EnemyHexDefinition{"steel_reinforcement", 3, "RELAY_ENEMY_HEX_STEEL_REINFORCEMENT", "Steel Reinforcement", "RELAY_ENEMY_HEX_STEEL_REINFORCEMENT_DESC", "Eligible enemies have a 35% chance for extra armor on flag and every third wave. Thrown imps get a 1100 HP helmet."},
	EnemyHexDefinition{"jack_death_box", 2, "RELAY_ENEMY_HEX_JACK_DEATH_BOX", "Death Box", "RELAY_ENEMY_HEX_JACK_DEATH_BOX_DESC", "Defeated Jack-in-the-Box Zombies detonate their box when they fall. Ash attacks, swallowing and mowers prevent the blast."},
	EnemyHexDefinition{"gargantuar_ally_throw", 3, "RELAY_ENEMY_HEX_GARGANTUAR_ALLY_THROW", "Ally Toss", "RELAY_ENEMY_HEX_GARGANTUAR_ALLY_THROW_DESC", "Low-health Gargantuars can also throw eligible special zombies in their lane."},
	EnemyHexDefinition{"armor_relay", 2, "RELAY_ENEMY_HEX_ARMOR_RELAY", "Armor Relay", "RELAY_ENEMY_HEX_ARMOR_RELAY_DESC", "Zombies drop intact armor to a nearby land tile on death (sinks in pool). Dropped armor blocks shots and can be picked up by eligible zombies for +20% speed and 25% HP regen over 3 s."},
};

inline int FindEnemyHex(std::string_view theId)
{
	for (size_t i = 0; i < EnemyHexDefinitions.size(); ++i)
		if (EnemyHexDefinitions[i].id == theId)
			return static_cast<int>(i);
	return -1;
}

#endif
