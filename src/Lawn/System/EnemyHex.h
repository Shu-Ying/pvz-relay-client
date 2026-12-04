#ifndef PVZ_ENEMY_HEX_H
#define PVZ_ENEMY_HEX_H

#include <array>
#include <string_view>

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
};

struct EnemyHexDefinition
{
	std::string_view id;
	int tier;
	const char* nameKey;
	const char* name;
	const char* descriptionKey;
	const char* description;
};

inline constexpr std::array EnemyHexDefinitions{
	EnemyHexDefinition{"thick_hide", 1, "RELAY_ENEMY_HEX_THICK_HIDE", "Thick Hide", "RELAY_ENEMY_HEX_THICK_HIDE_DESC", "Body health +25%."},
	EnemyHexDefinition{"reinforced_plating", 1, "RELAY_ENEMY_HEX_REINFORCED_PLATING", "Reinforced Plating", "RELAY_ENEMY_HEX_REINFORCED_PLATING_DESC", "Armor durability +25%."},
	EnemyHexDefinition{"forced_march", 1, "RELAY_ENEMY_HEX_FORCED_MARCH", "Forced March", "RELAY_ENEMY_HEX_FORCED_MARCH_DESC", "Movement speed +18%."},
	EnemyHexDefinition{"razor_bite", 1, "RELAY_ENEMY_HEX_RAZOR_BITE", "Razor Bite", "RELAY_ENEMY_HEX_RAZOR_BITE_DESC", "Bite damage +35%."},
	EnemyHexDefinition{"elemental_ward", 1, "RELAY_ENEMY_HEX_ELEMENTAL_WARD", "Elemental Ward", "RELAY_ENEMY_HEX_ELEMENTAL_WARD_DESC", "Ice, fire and poison buildup -25%."},
	EnemyHexDefinition{"relay_momentum", 1, "RELAY_ENEMY_HEX_RELAY_MOMENTUM", "Relay Momentum", "RELAY_ENEMY_HEX_RELAY_MOMENTUM_DESC", "On relay arrival, heal 20% of max body health and surviving armor. Move 20% faster for 3 s."},
	EnemyHexDefinition{"heavy_tenacity", 2, "RELAY_ENEMY_HEX_HEAVY_TENACITY", "Heavy Tenacity", "RELAY_ENEMY_HEX_HEAVY_TENACITY_DESC", "Freeze, slow and stun durations -45%. Element fatigue lasts 8 s."},
	EnemyHexDefinition{"low_hp_frenzy", 2, "RELAY_ENEMY_HEX_LOW_HP_FRENZY", "Low HP Frenzy", "RELAY_ENEMY_HEX_LOW_HP_FRENZY_DESC", "Below 50% body health, movement speed +30% and bite rate +35%."},
	EnemyHexDefinition{"anti_magnet_rivets", 2, "RELAY_ENEMY_HEX_ANTI_MAGNET_RIVETS", "Anti-Magnet Rivets", "RELAY_ENEMY_HEX_ANTI_MAGNET_RIVETS_DESC", "Above 50% durability, metal armor resists removal and loses 45% of maximum durability instead."},
	EnemyHexDefinition{"deflective_armor", 2, "RELAY_ENEMY_HEX_DEFLECTIVE_ARMOR", "Deflective Armor", "RELAY_ENEMY_HEX_DEFLECTIVE_ARMOR_DESC", "Critical bonus damage -40%. Piercing and splash damage -15%."},
	EnemyHexDefinition{"corrosive_deathrattle", 2, "RELAY_ENEMY_HEX_CORROSIVE_DEATHRATTLE", "Corrosive Deathrattle", "RELAY_ENEMY_HEX_CORROSIVE_DEATHRATTLE_DESC", "Enemies worth 5+ points burst on death for 180 plant damage in a 3 by 3 area."},
	EnemyHexDefinition{"emergency_barrier", 2, "RELAY_ENEMY_HEX_EMERGENCY_BARRIER", "Emergency Barrier", "RELAY_ENEMY_HEX_EMERGENCY_BARRIER_DESC", "First hit grants a 4 s barrier worth 25% of max body health, between 150 and 500."},
	EnemyHexDefinition{"damage_cap", 3, "RELAY_ENEMY_HEX_DAMAGE_CAP", "Damage Cap", "RELAY_ENEMY_HEX_DAMAGE_CAP_DESC", "Enemies worth 6+ points cap each hit at 20% of initial total max health, with a minimum cap of 250."},
	EnemyHexDefinition{"unyielding_march", 3, "RELAY_ENEMY_HEX_UNYIELDING_MARCH", "Unyielding March", "RELAY_ENEMY_HEX_UNYIELDING_MARCH_DESC", "Immune to freeze, stun and knockback. Half slow strength. Move speed +5% every 6 s, up to +40%."},
	EnemyHexDefinition{"nano_repair", 3, "RELAY_ENEMY_HEX_NANO_REPAIR", "Nano Repair", "RELAY_ENEMY_HEX_NANO_REPAIR_DESC", "Heal outer armor 8% every 3 s or unarmored body 2% every 1 s. Burning and poison halve healing."},
	EnemyHexDefinition{"lethal_relay", 3, "RELAY_ENEMY_HEX_LETHAL_RELAY", "Lethal Relay", "RELAY_ENEMY_HEX_LETHAL_RELAY_DESC", "Relay adds a 1100 HP metal helmet or refills outer armor, plus a one-time 25% speed boost. Wave intervals -12%."},
	EnemyHexDefinition{"steel_reinforcement", 3, "RELAY_ENEMY_HEX_STEEL_REINFORCEMENT", "Steel Reinforcement", "RELAY_ENEMY_HEX_STEEL_REINFORCEMENT_DESC", "Eligible enemies have a 35% chance for extra armor on flag and every third wave. Thrown imps get a 1100 HP helmet."},
	EnemyHexDefinition{"jack_death_box", 2, "RELAY_ENEMY_HEX_JACK_DEATH_BOX", "Death Box", "RELAY_ENEMY_HEX_JACK_DEATH_BOX_DESC", "Defeated Jack-in-the-Box Zombies detonate their box when they fall. Ash attacks, swallowing and mowers prevent the blast."},
	EnemyHexDefinition{"gargantuar_ally_throw", 3, "RELAY_ENEMY_HEX_GARGANTUAR_ALLY_THROW", "Ally Toss", "RELAY_ENEMY_HEX_GARGANTUAR_ALLY_THROW_DESC", "Low-health Gargantuars throw a nearby ally ahead. Gargantuars can do this once, and red-eye Gargantuars can do it twice with a cooldown."},
};

inline int FindEnemyHex(std::string_view theId)
{
	for (size_t i = 0; i < EnemyHexDefinitions.size(); ++i)
		if (EnemyHexDefinitions[i].id == theId)
			return static_cast<int>(i);
	return -1;
}

#endif
