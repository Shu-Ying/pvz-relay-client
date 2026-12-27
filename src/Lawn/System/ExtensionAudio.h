#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include "PvzpLib/PvzpFoley.h"

namespace ExtensionAudio
{
// Wire codes are stable across installations, even with no local expansion.
// Allocate contiguous variants per action, below the co-op loop mask (248).
enum class Slot : uint8_t { BloomerangThrow, BloomerangHit, IcebergFreeze, RockShoot, RockHit, BonkPunch, BonkUppercut, BonkFlurry, ReedShot, ReedThunder, ExplorerBurn, SnapdragonFire, SnapdragonBurst, SageIntro, SageAttack, SagePlantFood, SageEnlighten, Storm, StormEnd, Count };
struct Action
{
	uint8_t firstCode;
	uint8_t variants;
	const char* prefix;
	uint16_t cooldownMs;
	uint8_t maxVoices;
	double gain;
	FoleyType fallback;
	double pitch = 1.0;
	double jitter = 0.0;
};
inline constexpr std::array<Action, static_cast<size_t>(Slot::Count)> Actions{{
	{160, 3, "ext_plants/bloomerang/sounds/throw_", 90, 3, 0.55, FOLEY_THROW},
	{163, 2, "ext_plants/bloomerang/sounds/hit_", 55, 3, 0.45, FOLEY_SPLAT},
	{165, 1, "ext_plants/iceberg/sounds/freeze", 150, 2, 0.65, FOLEY_FROZEN},
	{166, 3, "ext_plants/primalpeashooter/sounds/shoot_", 90, 3, 0.55, FOLEY_THROW},
	{169, 5, "ext_plants/primalpeashooter/sounds/hit_", 60, 3, 0.45, FOLEY_SPLAT},
	{174, 1, "ext_plants/bonkchoy/sounds/punch", 65, 3, 0.53, FOLEY_THUMP, 1.05, 0.084},
	{175, 1, "ext_plants/bonkchoy/sounds/punch", 90, 2, 0.67, FOLEY_THUMP, 0.74},
	{176, 1, "ext_plants/bonkchoy/sounds/ult_hit", 75, 3, 0.41, FOLEY_THUMP, 1.05, 0.10},
	{177, 3, "ext_plants/lightningreed/sounds/shoot_", 90, 3, 1.0, FOLEY_THUMP, 1.01, 0.07},
	{180, 3, "ext_plants/lightningreed/sounds/shoot_", 90, 3, 1.15, FOLEY_THUMP, 0.75},
	{183, 1, "ext_zombies/explorer/sounds/burn_plant", 90, 3, 0.65, FOLEY_FIREPEA},
	{184, 3, "ext_plants/snapdragon/sounds/fire_", 90, 3, 0.72, FOLEY_FIREPEA},
	{187, 2, "ext_plants/snapdragon/sounds/burst_", 90, 3, 0.85, FOLEY_JALAPENO_IGNITE},
	{189, 2, "ext_plants/solarsage/sounds/intro_", 90, 3, 1.0, FOLEY_THUMP},
	{191, 2, "ext_plants/solarsage/sounds/attack_", 90, 3, 1.0, FOLEY_THUMP},
	{193, 1, "ext_plants/solarsage/sounds/plantfood", 90, 3, 1.0, FOLEY_THUMP},
	{194, 2, "ext_plants/solarsage/sounds/enlighten_", 0, 4, 1.0, FOLEY_THUMP},
	{196, 3, "ext_maps/ancient_egypt/sandstorm/sounds/storm_", 150, 2, 0.55, FOLEY_THROW},
	{199, 3, "ext_maps/ancient_egypt/sandstorm/sounds/end_", 150, 2, 0.55, FOLEY_THROW},
}};
static_assert([] {
	unsigned next = 160;
	for (const auto& action : Actions)
	{
		if (action.firstCode < next || !action.variants) return false;
		next = action.firstCode + action.variants;
	}
	return next <= 248;
}());

constexpr Slot Lookup(uint8_t code)
{
	for (size_t i = 0; i < Actions.size(); ++i)
		if (code >= Actions[i].firstCode && code < Actions[i].firstCode + Actions[i].variants)
			return static_cast<Slot>(i);
	return Slot::Count;
}
using Cooldowns = std::array<uint64_t, Actions.size()>;
}
