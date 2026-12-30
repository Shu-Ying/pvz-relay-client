/*
 * Copyright (C) 2026 Zhou Qiankang <wszqkzqk@qq.com>
 *
 * SPDX-License-Identifier: LGPL-3.0-or-later
 *
 * This file is part of PvZ-Portable.
 *
 * PvZ-Portable is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * PvZ-Portable is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with PvZ-Portable. If not, see <https://www.gnu.org/licenses/>.
 */

#include "Lawn/System/ExtensionPlants.h"
#include <format>
#include <span>
#include <algorithm>
#include <SDL3/SDL_timer.h>
#include "../Board.h"
#include "../Plant.h"
#include "../Zombie.h"
#include "GameButton.h"
#include "../SeedPacket.h"
#include "../../LawnApp.h"
#include "AlmanacDialog.h"
#include "AlmanacHexPage.h"
#include "../System/BattleHud.h"
#include "../../Resources.h"
#include "../System/Music.h"
#include "../../GameConstants.h"
#include "../System/PlayerInfo.h"
#include "../System/PoolEffect.h"
#include "../System/ReanimationLawn.h"
#include "../../PvzpLib/PvzpStringFile.h"
#include "widget/WidgetManager.h"

bool gZombieDefeated[NUM_ZOMBIE_TYPES] = { false };

namespace
{
	// Page-local indices are deliberately independent of the wire IDs.
	constexpr ZombieType ClassicZombies[] = {
		ZOMBIE_NORMAL, ZOMBIE_FLAG, ZOMBIE_TRAFFIC_CONE, ZOMBIE_POLEVAULTER, ZOMBIE_PAIL,
		ZOMBIE_NEWSPAPER, ZOMBIE_DOOR, ZOMBIE_FOOTBALL, ZOMBIE_DANCER, ZOMBIE_BACKUP_DANCER,
		ZOMBIE_DUCKY_TUBE, ZOMBIE_SNORKEL, ZOMBIE_ZAMBONI, ZOMBIE_BOBSLED, ZOMBIE_DOLPHIN_RIDER,
		ZOMBIE_JACK_IN_THE_BOX, ZOMBIE_BALLOON, ZOMBIE_DIGGER, ZOMBIE_POGO, ZOMBIE_YETI,
		ZOMBIE_BUNGEE, ZOMBIE_LADDER, ZOMBIE_CATAPULT, ZOMBIE_GARGANTUAR, ZOMBIE_IMP, ZOMBIE_BOSS
	};
	constexpr ZombieType ExtendedZombies[] = { ZOMBIE_EXPLORER, ZOMBIE_TOMB_RAISER };
	bool IsExtendedAlmanacZombie(ZombieType theType)
	{
		return std::ranges::find(ExtendedZombies, theType) != std::end(ExtendedZombies);
	}
	static_assert(std::size(ClassicZombies) == NUM_ALMANAC_ZOMBIES);
	constexpr int PlantColumns = 8, PlantRows = 6, PlantPitch = 78;
	const Rect PlantGrid(26, 92, PlantColumns * 52, (PlantRows - 1) * PlantPitch + SEED_PACKET_HEIGHT);
	const Rect ImitaterCard(20, 23, 34, 46);
	const Rect PlantPageTitle(64, 14, BOARD_WIDTH - 128, 52);
	constexpr int IndexCardsShiftY = 22;
	const Rect IndexHexBanner(24, 424, 752, 86);
	constexpr uint64_t MaxStarsHoldMs = 10000;

	void DrawAlmanacStar(Graphics* g, int x, int y, bool theReached)
	{
		const Point aStar[] = {
			{x, y - 7}, {x + 2, y - 2}, {x + 7, y - 2}, {x + 4, y + 1},
			{x + 5, y + 6}, {x, y + 3}, {x - 5, y + 6}, {x - 4, y + 1},
			{x - 7, y - 2}, {x - 2, y - 2}
		};
		g->SetColor(theReached ? Color(248, 190, 59) : Color(143, 116, 83));
		g->PolyFill(aStar, std::size(aStar));
		g->SetColor(Color(75, 45, 26));
		for (size_t i = 0; i < std::size(aStar); ++i)
		{
			const auto& aStart = aStar[i];
			const auto& anEnd = aStar[(i + 1) % std::size(aStar)];
			g->DrawLine(aStart.mX, aStart.mY, anEnd.mX, anEnd.mY);
		}
	}

	std::string AlmanacStarRewardText(LawnApp* theApp, SeedType theSeed, int theStars)
	{
		switch (theSeed)
		{
		case SEED_SUNFLOWER:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_REWARD_ONE", "+12% sun speed")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_REWARD_TWO", "-15% recharge time")
					: theApp->GetString("ALMANAC_STAR_REWARD_THREE", "instant sun on planting (resets 24s cycle)");
        case SEED_SOLAR_SAGE:
            return theStars == 0 ? theApp->GetString("ALMANAC_STAR_SOLAR_SAGE_ONE", "Gather Light - Seed cooldown reduced by 15%.")
                : theStars == 1 ? theApp->GetString("ALMANAC_STAR_SOLAR_SAGE_TWO", "Twin Blessing - Purify two. The second grants 25 more sun. Smite deals 700 and slows by 40% for 2s.")
                : theApp->GetString("ALMANAC_STAR_SOLAR_SAGE_THREE", "Crown of Light - On contact, a beam purifies up to 3 in a 3x3 area, main foes first by health plus armor. Sun caps at 175 (125+25+25). Smite stays on this tile.");
        case SEED_SNAPDRAGON:
			return theStars == 0 ? theApp->GetString("ALMANAC_STAR_SNAPDRAGON_ONE", "Scorching Breath - Attack speed +12%.")
				: theStars == 1 ? theApp->GetString("ALMANAC_STAR_SNAPDRAGON_TWO", "Flame Resonance - +5% base Burn buildup. +15% damage to zombies already Burning, Poisoned, or Shocked.")
				: theApp->GetString("ALMANAC_STAR_SNAPDRAGON_THREE", "Explosive Dragon Breath - Every 4 valid zombie hits charges the next breath to 3x3 range, 150% damage, and 1.5x Burn buildup.");
		case SEED_LIGHTNING_REED:
			return theStars == 0 ? theApp->GetString("ALMANAC_STAR_LIGHTNING_REED_ONE", "Rapid Flash - Attack speed +12%")
				: theStars == 1 ? theApp->GetString("ALMANAC_STAR_LIGHTNING_REED_TWO", "High Voltage - Two extra jumps. +20% damage to shocked or metal-armored targets.")
				: theApp->GetString("ALMANAC_STAR_LIGHTNING_REED_THREE", "Thunderstrike - Every fifth shot deals 250% damage and double shock. Chains reach 2.3 tiles and deal 150%. Shocked targets release a 25-damage burst within 1.1 tiles.");
		case SEED_BONKCHOY:
			return theStars == 0 ? theApp->GetString("ALMANAC_STAR_BONKCHOY_ONE", "Fast Fists - 12% faster attacks")
				: theStars == 1 ? theApp->GetString("ALMANAC_STAR_BONKCHOY_TWO", "Fighting Spirit - 35% more energy from kills and assists")
				: theApp->GetString("ALMANAC_STAR_BONKCHOY_THREE", "Iron Guard - Start with 500 armor. After a flurry, heal 35% of max health and attack 25% faster for 4s.");
		case SEED_PRIMAL_PEASHOOTER:
			return theStars == 0 ? theApp->GetString("ALMANAC_STAR_PRIMAL_PEASHOOTER_ONE", "Primal Volley - 12% faster attacks")
				: theStars == 1 ? theApp->GetString("ALMANAC_STAR_PRIMAL_PEASHOOTER_TWO", "Heavy Impact - +15% control chance and +20% damage to armored or heavy targets")
				: theApp->GetString("ALMANAC_STAR_PRIMAL_PEASHOOTER_THREE", "Spiked Boulder - Every third shot deals 150% damage, guarantees impact when eligible and splashes 40% to nearby enemies.");
		case SEED_PRIMAL_SUNFLOWER:
			return theStars == 0 ? theApp->GetString("ALMANAC_STAR_PRIMAL_SUNFLOWER_ONE", "First Bloom - 12% faster sun production")
				: theStars == 1 ? theApp->GetString("ALMANAC_STAR_PRIMAL_SUNFLOWER_TWO", "Deep Roots - 15% shorter recharge and 50% more health")
				: theApp->GetString("ALMANAC_STAR_PRIMAL_SUNFLOWER_THREE", "Solar Echo - 25% chance of 75 sun. Enemy kills within 10s of planting refund up to 50 sun, capped at cost paid.");
		case SEED_ICEBERG_LETTUCE:
			return theStars == 0 ? theApp->GetString("ALMANAC_STAR_ICEBERG_LETTUCE_ONE", "Quick Freeze - 15% shorter recharge")
				: theStars == 1 ? theApp->GetString("ALMANAC_STAR_ICEBERG_LETTUCE_TWO", "Spreading Mist - 3x3 area. Outer tiles gain 5% ice and 4s chill per pulse")
				: theApp->GetString("ALMANAC_STAR_ICEBERG_LETTUCE_THREE", "Deep Freeze - 40% more buildup. Full ice gauges and ice reactions in mist deal 80 area ice damage");
		case SEED_BLOOMERANG:
			return theStars == 0 ? theApp->GetString("ALMANAC_STAR_BLOOMERANG_ONE", "+12% attack speed")
				: theStars == 1 ? theApp->GetString("ALMANAC_STAR_BLOOMERANG_TWO", "+1 target each way")
				: theApp->GetString("ALMANAC_STAR_BLOOMERANG_THREE", "+50% return damage");
		case SEED_PEASHOOTER:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_PEASHOOTER_ONE", "+12% attack speed")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_PEASHOOTER_TWO", "+15% direct hit damage")
					: theApp->GetString("ALMANAC_STAR_PEASHOOTER_THREE", "30% big pea (2x direct, 80 fire splash)");
		case SEED_REPEATER:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_REPEATER_ONE", "+12% attack speed")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_REPEATER_TWO", "+30% direct damage on consecutive same-target hits")
					: theApp->GetString("ALMANAC_STAR_REPEATER_THREE", "pulse bursts: alternating 2 and 3 shots");
		case SEED_THREEPEATER:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_THREEPEATER_ONE", "+12% attack speed")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_THREEPEATER_TWO", "Focuses all 3 peas into lanes with targets")
					: theApp->GetString("ALMANAC_STAR_THREEPEATER_THREE", "35% chance per hit to ricochet within 1.5 tiles for 75% damage, preferring adjacent lanes");
		case SEED_TANGLEKELP:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_TANGLEKELP_ONE", "Recharge time -15%")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_TANGLEKELP_TWO", "Vortex within 1 tile in the same lane deals 200 damage and slows by 40% for 3s")
					: theApp->GetString("ALMANAC_STAR_TANGLEKELP_THREE", "Can drag a second water zombie within 0.8 tiles of the first in the same lane");
		case SEED_JALAPENO:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_JALAPENO_ONE", "Recharge time -10%")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_JALAPENO_TWO", "-25% fuse, +15% blast damage")
					: theApp->GetString("ALMANAC_STAR_JALAPENO_THREE", "Column flames deal 50% damage and clear ice");
		case SEED_SPIKEWEED:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_SPIKEWEED_ONE", "+15% attack speed")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_SPIKEWEED_TWO", "Hits slow by 25% for 1.5s")
					: theApp->GetString("ALMANAC_STAR_SPIKEWEED_THREE", "Resists one crush. Both crushes scatter 250-damage spikes within 1 tile");
		case SEED_TORCHWOOD:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_TORCHWOOD_ONE", "+10% direct damage to peas it ignites")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_TORCHWOOD_TWO", "+100% max HP and 30 damage per second to zombies chewing it")
					: theApp->GetString("ALMANAC_STAR_TORCHWOOD_THREE", "Every 5th ignition fires blue flame: +35% direct damage, +50% splash pool, 18 base splash cap per target");
		case SEED_TALLNUT:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_TALLNUT_ONE", "+15% max health")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_TALLNUT_TWO", "15% less bite damage. Blocks deal 150 damage and stun jumpers for 1.5s")
					: theApp->GetString("ALMANAC_STAR_TALLNUT_THREE", "2000 armor. On break, heal 25% max HP and reduce regular damage by 50% for 4s");
		case SEED_SEASHROOM:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_SEASHROOM_ONE", "Recharge time -20%")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_SEASHROOM_TWO", "+1 tile range and +15% attack speed")
					: theApp->GetString("ALMANAC_STAR_SEASHROOM_THREE", "Every 4th shot deals 150% damage and pushes water zombies back 0.5 tiles");
		case SEED_PLANTERN:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_PLANTERN_ONE", "-20% recharge, +50% max health")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_PLANTERN_TWO", "+8% attack and sun production speed to plants in a 3x3 area")
					: theApp->GetString("ALMANAC_STAR_PLANTERN_THREE", "+1 tile fog clearing. Enemies in the 3x3 area take +12% plant damage");
		case SEED_CACTUS:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_CACTUS_ONE", "+12% attack speed")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_CACTUS_TWO", "Rise and retract in half the time. Popped balloons take 100 extra fall damage on land")
					: theApp->GetString("ALMANAC_STAR_CACTUS_THREE", "Ground spikes bypass front shields and hit up to 2 more targets for 60% damage");
		case SEED_BLOVER:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_BLOVER_ONE", "-15% recharge, fog stays away 30% longer")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_BLOVER_TWO", "Gust deals 40 damage and pushes grounded enemies back 0.75 tiles")
					: theApp->GetString("ALMANAC_STAR_BLOVER_THREE", "All allied plants gain +20% attack speed for 5s");
		case SEED_SPLITPEA:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_SPLITPEA_ONE", "+12% attack speed")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_SPLITPEA_TWO", "With no enemy behind, every third forward attack fires a second pea")
					: theApp->GetString("ALMANAC_STAR_SPLITPEA_THREE", "Rear peas deal +35% direct damage and push enemies 0.4 tiles right. Enemies behind grant +25% attack speed");
		case SEED_STARFRUIT:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_STARFRUIT_ONE", "+10% attack speed")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_STARFRUIT_TWO", "Stars fly 20% faster and deal +15% direct damage within 2.5 tiles of launch")
					: theApp->GetString("ALMANAC_STAR_STARFRUIT_THREE", "Every third volley adds a forward gold star that deals 150% damage and can hit two enemies");
		case SEED_KERNELPULT:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_KERNELPULT_ONE", "+12% attack speed")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_KERNELPULT_TWO", "+10 percentage points to butter chance and +25% butter direct damage")
					: theApp->GetString("ALMANAC_STAR_KERNELPULT_THREE", "Kernels deal double damage to buttered enemies and splash nearby enemies for 20 base damage");
		case SEED_INSTANT_COFFEE:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_COFFEE_ONE", "-20% recharge. Caffeine lasts 20 seconds")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_COFFEE_TWO", "Caffeine adds +15% damage. The main target regains 25% of its max body health")
					: theApp->GetString("ALMANAC_STAR_COFFEE_THREE", "Spreads 10 seconds of caffeine to other compatible plants in a 3x3 area");
		case SEED_CABBAGEPULT:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_CABBAGE_ONE", "+12% attack speed")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_CABBAGE_TWO", "+25% flight speed. +15% damage against enemies with at least half their total health")
					: theApp->GetString("ALMANAC_STAR_CABBAGE_THREE", "Every third attack throws an extra cabbage for 75% damage, aimed at a second enemy if available");
		case SEED_FLOWERPOT:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_FLOWERPOT_ONE", "-20% recharge time")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_FLOWERPOT_TWO", "+100% max health. Supported plants gain +15% body health")
					: theApp->GetString("ALMANAC_STAR_FLOWERPOT_THREE", "Supported plants gain +12% damage and sun production speed");
		case SEED_PUMPKINSHELL:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_PUMPKIN_ONE", "-15% recharge time")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_PUMPKIN_TWO", "+15% max health. Sheltered plant gains +8% attack and sun production speed")
					: theApp->GetString("ALMANAC_STAR_PUMPKIN_THREE", "800 armor. On break, stuns enemies within half a tile in its lane for 1s");
		case SEED_MAGNETSHROOM:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_MAGNETSHROOM_ONE", "+25% metal digestion speed")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_MAGNETSHROOM_TWO", "+1 tile attraction range. Stealing metal deals 60 damage straight to the zombie's body")
					: theApp->GetString("ALMANAC_STAR_MAGNETSHROOM_THREE", "After digestion, launches scrap forward for 250 damage and a 1.5s stun");
		case SEED_CHERRYBOMB:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_CHERRYBOMB_ONE", "-10% recharge time")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_CHERRYBOMB_TWO", "-25% fuse, +12% blast radius")
					: theApp->GetString("ALMANAC_STAR_CHERRYBOMB_THREE", "30% chance to leave a mini cherry");
		case SEED_WALLNUT:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_WALLNUT_ONE", "+15% max health")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_WALLNUT_TWO", "-15% recharge time")
					: theApp->GetString("ALMANAC_STAR_WALLNUT_THREE", "1000 armor, 500 dmg & knockback on break");
		case SEED_POTATOMINE:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_POTATOMINE_ONE", "-20% arming time")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_POTATOMINE_TWO", "+25% blast radius")
					: theApp->GetString("ALMANAC_STAR_POTATOMINE_THREE", "30% chance to re-arm after blast");
		case SEED_SNOWPEA:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_SNOWPEA_ONE", "+12% attack speed. Ice peas add 10% freeze buildup per eligible hit.")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_SNOWPEA_TWO", "+15% damage vs chilled zombies")
					: theApp->GetString("ALMANAC_STAR_SNOWPEA_THREE", "Ice peas add 15% freeze buildup per eligible hit (up from 10%).");
		case SEED_PUFFSHROOM:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_PUFFSHROOM_ONE", "-10% recharge time")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_PUFFSHROOM_TWO", "+0.5 tile attack range")
					: theApp->GetString("ALMANAC_STAR_PUFFSHROOM_THREE", "spore burst: 6 stacks detonate for 150% area damage");
		case SEED_SUNSHROOM:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_SUNSHROOM_ONE", "+10% sun production speed")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_SUNSHROOM_TWO", "-20% growth time")
					: theApp->GetString("ALMANAC_STAR_SUNSHROOM_THREE", "mature bloom: 30 sun per cycle, instant sun on growth");
		case SEED_FUMESHROOM:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_FUMESHROOM_ONE", "+10% attack speed")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_FUMESHROOM_TWO", "+15% damage when a spray hits 2+ zombies")
					: theApp->GetString("ALMANAC_STAR_FUMESHROOM_THREE", "acid corrode 3s: +15% damage taken, +25% vs armor");
		case SEED_GRAVEBUSTER:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_GRAVEBUSTER_ONE", "+25% grave eating speed")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_GRAVEBUSTER_TWO", "400 armor on planting")
					: theApp->GetString("ALMANAC_STAR_GRAVEBUSTER_THREE", "50 sun on grave completion");
		case SEED_HYPNOSHROOM:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_HYPNOSHROOM_ONE", "-15% recharge time")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_HYPNOSHROOM_TWO", "hypnotized zombies: full heal, +50% HP, +25% bite")
					: theApp->GetString("ALMANAC_STAR_HYPNOSHROOM_THREE", "death contagion: hypnotize 1 nearby enemy");
		case SEED_SCAREDYSHROOM:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_SCAREDYSHROOM_ONE", "+15% damage at 4+ tiles range")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_SCAREDYSHROOM_TWO", "same-row scare only, -40% damage while hidden")
					: theApp->GetString("ALMANAC_STAR_SCAREDYSHROOM_THREE", "every 5th shot: sniper spore (2x damage, 1.5x speed)");
		case SEED_ICESHROOM:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_ICESHROOM_ONE", "Recharge time -12%")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_ICESHROOM_TWO", "Fuse time -40%; freeze blast +40 base damage")
					: theApp->GetString("ALMANAC_STAR_ICESHROOM_THREE", "On thaw: 60 base damage and chill to enemies within 0.8 tiles in the same row; +35% freeze meter if eligible. One hit per target per 0.5s.");
		case SEED_DOOMSHROOM:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_DOOMSHROOM_ONE", "Blast damage +20%")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_DOOMSHROOM_TWO", "Crater duration -40%")
					: theApp->GetString("ALMANAC_STAR_DOOMSHROOM_THREE", "3x3 radiation for 12s: 20 base damage every 0.5s. Overlapping fields share the same hit limit.");
		case SEED_LILYPAD:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_LILYPAD_ONE", "Recharge time -20%")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_LILYPAD_TWO", "Every 3s, heal self and carried plants (incl. Pumpkin) for 3% max HP (min 15; body HP only)")
					: theApp->GetString("ALMANAC_STAR_LILYPAD_THREE", "+6% attack & sun speed to carried plant per adjacent Lily Pad (up to 3, max +18%)");
		case SEED_SQUASH:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_SQUASH_ONE", "Recharge time -15%")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_SQUASH_TWO", "Smash landing hit range +25% (detection unchanged)")
					: theApp->GetString("ALMANAC_STAR_SQUASH_THREE", "0.4s after landing, re-target within 1.2 tiles for a 50% damage second smash (invulnerable throughout)");
		case SEED_IMITATER:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_IMITATER_ONE", "-12% recharge on the Imitater seed packet")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_IMITATER_TWO", "-25% transform time. If destroyed by an enemy before transforming, refunds half the sun paid, rounded down to a multiple of 5.")
					: theApp->GetString("ALMANAC_STAR_IMITATER_THREE", "Transformed plants gain +10% damage, attack and production speed, and max body health.");
		case SEED_GARLIC:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_GARLIC_ONE", "+25% max health")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_GARLIC_TWO", "Redirected zombies take +10% plant damage for 3s. Redirecting them again refreshes the duration.")
					: theApp->GetString("ALMANAC_STAR_GARLIC_THREE", "After 5s without damage, heals 20 body health per second");
		case SEED_MARIGOLD:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_MARIGOLD_ONE", "+15% coin production speed")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_MARIGOLD_TWO", "+15 percentage points to gold coin chance, -15% recharge")
					: theApp->GetString("ALMANAC_STAR_MARIGOLD_THREE", "Each coin produced has a 25% chance to spawn 25 bonus sun");
		case SEED_MELONPULT:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_MELONPULT_ONE", "+10% attack speed")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_MELONPULT_TWO", "+20% flight speed, splash deals 45% of direct damage")
					: theApp->GetString("ALMANAC_STAR_MELONPULT_THREE", "Every 3rd throw is a giant melon: 1.5x direct and splash damage, +0.5 tile splash radius");
		case SEED_WINTERMELON:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_WINTERMELON_ONE", "-15% seed packet recharge time")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_WINTERMELON_TWO", "+8% attack speed and +20% melon flight speed")
					: theApp->GetString("ALMANAC_STAR_WINTERMELON_THREE",
						"Direct hits add 10% freeze buildup and deal +15% damage to targets already slowed or frozen. Splash still adds 5%.");
		case SEED_SPIKEROCK:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_SPIKEROCK_ONE", "-15% seed packet recharge time")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_SPIKEROCK_TWO", "+10% attack speed and +15% spike damage")
					: theApp->GetString("ALMANAC_STAR_SPIKEROCK_THREE",
						"Spikes deal +25% damage to helmeted or heavy zombies. Losing durability deals 250 base damage back to the surviving attacker, bypassing armor.");
		case SEED_COBCANNON:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_COBCANNON_ONE", "-15% seed packet recharge time")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_COBCANNON_TWO", "+12% reload speed")
					: theApp->GetString("ALMANAC_STAR_COBCANNON_THREE", "-25% cob flight time and +15% blast damage");
		case SEED_GATLINGPEA:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_GATLINGPEA_ONE", "-15% seed packet recharge time")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_GATLINGPEA_TWO", "+10% attack speed and +15% pea flight speed")
					: theApp->GetString("ALMANAC_STAR_GATLINGPEA_THREE", "The fourth pea in each burst gains +25% direct damage, or +50% against armored zombies.");
		case SEED_GLOOMSHROOM:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_GLOOMSHROOM_ONE", "-15% seed packet recharge time")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_GLOOMSHROOM_TWO", "+10% attack speed and +50% max health")
					: theApp->GetString("ALMANAC_STAR_GLOOMSHROOM_THREE", "Every third burst sprays five times.");
		case SEED_CATTAIL:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_CATTAIL_ONE", "-15% seed packet recharge time")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_CATTAIL_TWO", "+10% attack speed and +20% homing spike flight speed")
					: theApp->GetString("ALMANAC_STAR_CATTAIL_THREE", "Every third burst fires three spikes. Popping a balloon deals 100 base fall damage on land.");
		case SEED_TWINSUNFLOWER:
			return theStars == 0
				? theApp->GetString("ALMANAC_STAR_TWINSUNFLOWER_ONE", "-15% seed packet recharge time")
				: theStars == 1
					? theApp->GetString("ALMANAC_STAR_TWINSUNFLOWER_TWO", "+12% sun production speed")
					: theApp->GetString("ALMANAC_STAR_TWINSUNFLOWER_THREE", "Every third round upgrades one sun to 50, for 75 sun total.");
		default:
			return {};
		}
	}

	std::string AlmanacStarCountText(LawnApp* theApp, PlantStarStat theStat, int64_t theTotal, int64_t theTarget, bool theMax)
	{
		const char* aMaxKey = "ALMANAC_STAR_SUN_MAX";
		const char* aMaxDefault = "Sun produced: {TOTAL} · Max rank";
		const char* aCountKey = "ALMANAC_STAR_SUN_COUNT";
		const char* aCountDefault = "Sun produced: {TOTAL} / {TARGET}";
		if (theStat == PlantStarStat::ZombiesKilled)
		{
			aMaxKey = "ALMANAC_STAR_KILLS_MAX";
			aMaxDefault = "Zombies killed: {TOTAL} · Max rank";
			aCountKey = "ALMANAC_STAR_KILLS_COUNT";
			aCountDefault = "Zombies killed: {TOTAL} / {TARGET}";
		}
	else if (theStat == PlantStarStat::PeasIgnited)
	{
		aMaxKey = "ALMANAC_STAR_PEAS_IGNITED_MAX";
		aMaxDefault = "Peas ignited: {TOTAL} · Max rank";
		aCountKey = "ALMANAC_STAR_PEAS_IGNITED_COUNT";
		aCountDefault = "Peas ignited: {TOTAL} / {TARGET}";
	}
	else if (theStat == PlantStarStat::DamageDealt)
	{
		aMaxKey = "ALMANAC_STAR_DAMAGE_DEALT_MAX";
		aMaxDefault = "Damage dealt: {TOTAL} · Max rank";
		aCountKey = "ALMANAC_STAR_DAMAGE_DEALT_COUNT";
		aCountDefault = "Damage dealt: {TOTAL} / {TARGET}";
	}
	else if (theStat == PlantStarStat::DamageTaken)
	{
		aMaxKey = "ALMANAC_STAR_DAMAGE_TAKEN_MAX";
		aMaxDefault = "Damage taken: {TOTAL} · Max rank";
		aCountKey = "ALMANAC_STAR_DAMAGE_TAKEN_COUNT";
		aCountDefault = "Damage taken: {TOTAL} / {TARGET}";
	}
	else if (theStat == PlantStarStat::GravesEaten)
	{
		aMaxKey = "ALMANAC_STAR_GRAVES_MAX";
		aMaxDefault = "Graves eaten: {TOTAL} · Max rank";
		aCountKey = "ALMANAC_STAR_GRAVES_COUNT";
		aCountDefault = "Graves eaten: {TOTAL} / {TARGET}";
	}
	else if (theStat == PlantStarStat::ZombiesHypnotized)
	{
		aMaxKey = "ALMANAC_STAR_HYPNO_MAX";
		aMaxDefault = "Zombies hypnotized: {TOTAL} · Max rank";
		aCountKey = "ALMANAC_STAR_HYPNO_COUNT";
		aCountDefault = "Zombies hypnotized: {TOTAL} / {TARGET}";
	}
	else if (theStat == PlantStarStat::ZombiesFrozen)
	{
		aMaxKey = "ALMANAC_STAR_FROZEN_MAX";
		aMaxDefault = "Zombies frozen: {TOTAL} (max rank)";
		aCountKey = "ALMANAC_STAR_FROZEN_COUNT";
		aCountDefault = "Zombies frozen: {TOTAL} / {TARGET}";
	}
	else if (theStat == PlantStarStat::MetalItemsStolen)
	{
		aMaxKey = "ALMANAC_STAR_METAL_ITEMS_MAX";
		aMaxDefault = "Metal items removed: {TOTAL} · Max rank";
		aCountKey = "ALMANAC_STAR_METAL_ITEMS_COUNT";
		aCountDefault = "Metal items removed: {TOTAL} / {TARGET}";
	}
	else if (theStat == PlantStarStat::ButterApplications)
	{
		aMaxKey = "ALMANAC_STAR_BUTTER_MAX";
		aMaxDefault = "Butter stuns applied: {TOTAL} (max rank)";
		aCountKey = "ALMANAC_STAR_BUTTER_COUNT";
		aCountDefault = "Butter stuns applied: {TOTAL} / {TARGET}";
	}
	else if (theStat == PlantStarStat::ImitaterTransforms)
	{
		aMaxKey = "ALMANAC_STAR_IMITATER_TRANSFORMS_MAX";
		aMaxDefault = "Successful transforms: {TOTAL} (max rank)";
		aCountKey = "ALMANAC_STAR_IMITATER_TRANSFORMS_COUNT";
		aCountDefault = "Successful transforms: {TOTAL} / {TARGET}";
	}
	else if (theStat == PlantStarStat::ZombiesRedirected)
	{
		aMaxKey = "ALMANAC_STAR_REDIRECTED_MAX";
		aMaxDefault = "Zombies redirected: {TOTAL} (max rank)";
		aCountKey = "ALMANAC_STAR_REDIRECTED_COUNT";
		aCountDefault = "Zombies redirected: {TOTAL} / {TARGET}";
	}
	else if (theStat == PlantStarStat::CoinsProduced)
	{
		aMaxKey = "ALMANAC_STAR_COINS_PRODUCED_MAX";
		aMaxDefault = "Coins produced: {TOTAL} (max rank)";
		aCountKey = "ALMANAC_STAR_COINS_PRODUCED_COUNT";
		aCountDefault = "Coins produced: {TOTAL} / {TARGET}";
	}
	else if (theStat == PlantStarStat::SunProductionRounds)
	{
		aMaxKey = "ALMANAC_STAR_SUN_ROUNDS_MAX";
		aMaxDefault = "Sun production rounds: {TOTAL} (max rank)";
		aCountKey = "ALMANAC_STAR_SUN_ROUNDS_COUNT";
		aCountDefault = "Sun production rounds: {TOTAL} / {TARGET}";
	}
	else if (theStat == PlantStarStat::PurifiedZombies)
    {
        aMaxKey = "ALMANAC_STAR_PURIFIED_MAX";
        aMaxDefault = "Zombies purified: {TOTAL} (max rank)";
        aCountKey = "ALMANAC_STAR_PURIFIED_COUNT";
        aCountDefault = "Zombies purified: {TOTAL} / {TARGET}";
    }
    else if (theStat == PlantStarStat::EffectiveCasts)
	{
		aMaxKey = "ALMANAC_STAR_EFFECTIVE_CASTS_MAX";
		aMaxDefault = "Effective casts: {TOTAL} · Max rank";
		aCountKey = "ALMANAC_STAR_EFFECTIVE_CASTS_COUNT";
		aCountDefault = "Effective casts: {TOTAL} / {TARGET}";
	}
	else if (theStat == PlantStarStat::ActiveSeconds)
	{
		aMaxKey = "ALMANAC_STAR_ACTIVE_MIN_MAX";
		aMaxDefault = "Time on the lawn: {TOTAL} min (max rank)";
		aCountKey = "ALMANAC_STAR_ACTIVE_MIN_COUNT";
		aCountDefault = "Time on the lawn: {TOTAL} / {TARGET} min";
		theTotal /= 60;
		theTarget /= 60;
	}
	else if (theStat == PlantStarStat::CarrierSeconds)
	{
		aMaxKey = "ALMANAC_STAR_CARRY_MIN_MAX";
		aMaxDefault = "Carry time: {TOTAL} min (max rank)";
		aCountKey = "ALMANAC_STAR_CARRY_MIN_COUNT";
		aCountDefault = "Carry time: {TOTAL} / {TARGET} min";
		theTotal /= 60;
		theTarget /= 60;
	}
		return theMax
			? PvzpReplaceString(theApp->GetString(aMaxKey, aMaxDefault), "{TOTAL}", std::to_string(theTotal))
			: PvzpReplaceString(PvzpReplaceString(
				theApp->GetString(aCountKey, aCountDefault),
				"{TOTAL}", std::to_string(theTotal)), "{TARGET}", std::to_string(theTarget));
	}

}

std::string GetAlmanacStarRewardText(LawnApp* theApp, SeedType theSeed, int theTierIndex)
{
	return AlmanacStarRewardText(theApp, theSeed, theTierIndex);
}

AlmanacDialog::AlmanacDialog(LawnApp* theApp) : LawnDialog(theApp, DIALOG_ALMANAC, true, theApp->GetString("ALMANAC_HEADER", "Almanac"), "", "", BUTTONS_NONE)
{
	mApp = (LawnApp*)gSexyAppBase;
	mOpenPage = ALMANAC_PAGE_INDEX;
	mSelectedSeed = SEED_PEASHOOTER;
	mSelectedZombie = ZOMBIE_NORMAL;
	mDrawStandardBack = false;
	mLoadedResourceNames.push_back("DelayLoad_Almanac");
	LawnDialog::Resize(0, 0, BOARD_WIDTH, BOARD_HEIGHT);

	for (std::string& resource : mLoadedResourceNames)
		PvzpLoadResources(resource.c_str());

	mCloseButton = std::make_unique<GameButton>(AlmanacDialog::ALMANAC_BUTTON_CLOSE);
	mCloseButton->SetLabel("[CLOSE_BUTTON]");
	mCloseButton->mButtonImage = Sexy::IMAGE_ALMANAC_CLOSEBUTTON;
	mCloseButton->mOverImage = Sexy::IMAGE_ALMANAC_CLOSEBUTTONHIGHLIGHT;
	mCloseButton->mDownImage = nullptr;
	mCloseButton->SetFont(Sexy::FONT_BRIANNETOD12);
	Color aColor = Color(42, 42, 90);
	mCloseButton->SetLabelColor(aColor);
	mCloseButton->SetLabelHiliteColor(aColor);
	mCloseButton->Resize(676, 567, 89, 26);
	mCloseButton->mParentWidget = this;
	mCloseButton->mTextOffsetX = -8;
	mCloseButton->mTextOffsetY = 1;

	mIndexButton = std::make_unique<GameButton>(AlmanacDialog::ALMANAC_BUTTON_INDEX);
	mIndexButton->SetLabel("[ALMANAC_INDEX]");
	mIndexButton->mButtonImage = Sexy::IMAGE_ALMANAC_INDEXBUTTON;
	mIndexButton->mOverImage = Sexy::IMAGE_ALMANAC_INDEXBUTTONHIGHLIGHT;
	mIndexButton->mDownImage = nullptr;
	mIndexButton->SetFont(Sexy::FONT_BRIANNETOD12);
	mIndexButton->SetLabelColor(aColor);
	mIndexButton->SetLabelHiliteColor(aColor);
	mIndexButton->Resize(32, 567, 164, 26);
	mIndexButton->mParentWidget = this;
	mIndexButton->mTextOffsetX = 8;
	mIndexButton->mTextOffsetY = 1;

	mPlantButton = std::make_unique<GameButton>(AlmanacDialog::ALMANAC_BUTTON_PLANT);
	mPlantButton->SetLabel("[VIEW_PLANTS]");
	mPlantButton->mButtonImage = Sexy::IMAGE_SEEDCHOOSER_BUTTON;
	mPlantButton->mOverImage = nullptr;
	mPlantButton->mDownImage = nullptr;
	mPlantButton->mDisabledImage = Sexy::IMAGE_SEEDCHOOSER_BUTTON_DISABLED;
	mPlantButton->mOverOverlayImage = Sexy::IMAGE_SEEDCHOOSER_BUTTON_GLOW;
	mPlantButton->SetFont(Sexy::FONT_DWARVENTODCRAFT18YELLOW);
	mPlantButton->SetLabelColor(Color::White);
	mPlantButton->SetLabelHiliteColor(Color::White);
	mPlantButton->Resize(130, 345 - IndexCardsShiftY, 156, 42);
	mPlantButton->mTextOffsetY = -1;
	mPlantButton->mParentWidget = this;

	mZombieButton = std::make_unique<GameButton>(AlmanacDialog::ALMANAC_BUTTON_ZOMBIE);
	mZombieButton->SetLabel("[VIEW_ZOMBIES]");
	mZombieButton->Resize(487, 345 - IndexCardsShiftY, 210, 48);
	mZombieButton->mDrawStoneButton = true;
	mZombieButton->mParentWidget = this;

	mHexButton = std::make_unique<GameButton>(AlmanacDialog::ALMANAC_BUTTON_HEX);
	mHexButton->SetLabel(mApp->GetString("ALMANAC_HEX_VIEW_BUTTON", "View Hexes"));
	const int aHexBtnWidth = GetStoneButtonWidth(156, mHexButton->mLabel);
	const int aButtonHeight = Sexy::IMAGE_BUTTON_LEFT->mHeight;
	mHexButton->Resize(IndexHexBanner.mX + IndexHexBanner.mWidth - aHexBtnWidth - 22,
		IndexHexBanner.mY + (IndexHexBanner.mHeight - aButtonHeight) / 2,
		aHexBtnWidth, aButtonHeight);
	mHexButton->mDrawStoneButton = true;
	mHexButton->mParentWidget = this;

	mClassicButton = MakeButton(ALMANAC_BUTTON_CLASSIC, this, mApp->GetString("ALMANAC_ZOMBIE_CLASSIC", "Classic"));
	mExtendedButton = MakeButton(ALMANAC_BUTTON_EXTENDED, this, mApp->GetString("ALMANAC_ZOMBIE_EXTENDED", "Extended"));
	mClassicButton->Resize(300, BOARD_HEIGHT - aButtonHeight - 2, 128, aButtonHeight);
	mExtendedButton->Resize(436, BOARD_HEIGHT - aButtonHeight - 2, 128, aButtonHeight);
	mStarEffectsButton = MakeButton(ALMANAC_BUTTON_STAR_EFFECTS, this, mApp->GetString("ALMANAC_STAR_EFFECTS", "Star Effects"));
	mRelatedHexButton = MakeButton(ALMANAC_BUTTON_RELATED_HEX, this, mApp->GetString("ALMANAC_HEX_RELATED_BUTTON", "Related Hexes"));
	constexpr int aRelatedHexWidth = 108;
	constexpr int aStarEffectsWidth = 100;
	constexpr int aPlantBtnGap = 8;
	const int aRelatedHexX = mCloseButton->mX - aRelatedHexWidth - 10;
	const int aStarEffectsX = aRelatedHexX - aPlantBtnGap - aStarEffectsWidth;
	mRelatedHexButton->Resize(aRelatedHexX, BOARD_HEIGHT - aButtonHeight - 2, aRelatedHexWidth, aButtonHeight);
	mStarEffectsButton->Resize(aStarEffectsX, BOARD_HEIGHT - aButtonHeight - 2, aStarEffectsWidth, aButtonHeight);

	mRelatedPlantButton = MakeButton(ALMANAC_BUTTON_RELATED_PLANT, this, mApp->GetString("ALMANAC_HEX_RELATED_PLANT_BUTTON", "Related Plant"));
	mReturnToPlantButton = MakeButton(ALMANAC_BUTTON_RETURN_PLANT, this, mApp->GetString("ALMANAC_HEX_RETURN_PLANT_BUTTON", "Back to Plant"));
	mHexPage = std::make_unique<AlmanacHexPage>(theApp);

#if !defined(__ANDROID__) && !defined(__IPHONEOS__)
	for (const KeyCode aKey : {KEYCODE_UP, KEYCODE_DOWN, KEYCODE_UP, KEYCODE_DOWN,
		KEYCODE_LEFT, KEYCODE_RIGHT, KEYCODE_LEFT, KEYCODE_RIGHT})
		mMaxUnlockedStarsCode.AddKeyCode(aKey);
	mMaxUnlockedStarsCode.SetPhrase("baba");
#endif

	SetPage(ALMANAC_PAGE_INDEX);
	if (!mApp->mBoard || !mApp->mBoard->mPaused)
		mApp->mMusic->MakeSureMusicIsPlaying(MUSIC_TUNE_CHOOSE_YOUR_SEEDS);
}

AlmanacDialog::~AlmanacDialog()
{
	ClearPlantsAndZombies();
}

void AlmanacDialog::ClearPlantsAndZombies()
{
	if (mPlant)
	{
		mPlant->Die();
		mPlant.reset();
	}
	if (mZombie)
	{
		mZombie->DieNoLoot();
		mZombie.reset();
	}
	for (std::unique_ptr<Zombie>& aZombie : mZombiePerfTest)
	{
		if (aZombie)
		{
			aZombie->DieNoLoot();
			aZombie.reset();
		}
	}
}

void AlmanacDialog::AddedToManager(WidgetManager* theWidgetManager)
{
	LawnDialog::AddedToManager(theWidgetManager);
	AddWidget(mClassicButton.get());
	AddWidget(mExtendedButton.get());
	AddWidget(mStarEffectsButton.get());
	AddWidget(mRelatedHexButton.get());
	AddWidget(mRelatedPlantButton.get());
	AddWidget(mReturnToPlantButton.get());
}

void AlmanacDialog::RemovedFromManager(WidgetManager* theWidgetManager)
{
	RemoveWidget(mClassicButton.get());
	RemoveWidget(mExtendedButton.get());
	RemoveWidget(mStarEffectsButton.get());
	RemoveWidget(mRelatedHexButton.get());
	RemoveWidget(mRelatedPlantButton.get());
	RemoveWidget(mReturnToPlantButton.get());
	LawnDialog::RemovedFromManager(theWidgetManager);
	ClearPlantsAndZombies();
}

void AlmanacDialog::SetupPlant()
{
	ClearPlantsAndZombies();

	float aPosX = ALMANAC_PLANT_POSITION_X;
	float aPosY = ALMANAC_PLANT_POSITION_Y;
	if (mSelectedSeed == SEED_TALLNUT)				aPosY += 18;
	else if (mSelectedSeed == SEED_COBCANNON)		aPosX -= 40;
	else if (mSelectedSeed == SEED_FLOWERPOT)		aPosY -= 20;
	else if (mSelectedSeed == SEED_INSTANT_COFFEE)	aPosY += 20;
	else if (mSelectedSeed == SEED_GRAVEBUSTER)		aPosY += 55;

	if (!mApp->CanAddReanimations(4))
		return;
	mPlant = std::make_unique<Plant>();
	mPlant->mBoard = nullptr;
	mPlant->mIsOnBoard = false;
	mPlant->PlantInitialize(0, 0, mSelectedSeed, SEED_NONE);
	mPlant->mX = aPosX;
	mPlant->mY = aPosY;
}

void AlmanacDialog::SetupZombie()
{
	ClearPlantsAndZombies();

	if (!mApp->CanAddReanimations(2))
		return;
	mZombie = std::make_unique<Zombie>();
	mZombie->mBoard = nullptr;
	mZombie->ZombieInitialize(0, mSelectedZombie, false, nullptr, Zombie::ZOMBIE_WAVE_UI);
	mZombie->mPosX = ALMANAC_ZOMBIE_POSITION_X;
	mZombie->mPosY = ALMANAC_ZOMBIE_POSITION_Y;
}

void AlmanacDialog::SetPlantScroll(int offset)
{
	mPlantScroll = std::clamp(offset, 0, mMaxPlantScroll);
	MarkDirty();
}

void AlmanacDialog::UpdatePlantPage()
{
	mDragStartY.reset();
	if (mOpenPage != ALMANAC_PAGE_PLANTS) return;

	mGridSeeds.clear();
	for (int i = 0; i < SEED_IMITATER; ++i)
		mGridSeeds.push_back(static_cast<SeedType>(i));
	for (const auto& unit : ExtensionPlants::Units)
		if (unit.Available()) mGridSeeds.push_back(unit.seed);

	const int rows = (static_cast<int>(mGridSeeds.size()) + PlantColumns - 1) / PlantColumns;
	mMaxPlantScroll = std::max(0, rows - PlantRows) * PlantPitch;
	if (mSelectedSeed != SEED_IMITATER && std::ranges::find(mGridSeeds, mSelectedSeed) == mGridSeeds.end())
		mSelectedSeed = SEED_PEASHOOTER;

	// Reveal a plant opened directly from another screen.
	int x, y;
	GetSeedPosition(mSelectedSeed, x, y);
	const int top = PlantGrid.mY;
	const int last = top + (PlantRows - 1) * PlantPitch;
	SetPlantScroll(mPlantScroll + y - std::clamp(y, top, last));
}

void AlmanacDialog::SetPage(AlmanacPage thePage)
{
	mTitlePressStart.reset();
	mOpenPage = thePage;
	const bool pages = thePage == ALMANAC_PAGE_ZOMBIES &&
		(ExtensionPlants::ExplorerAvailable() || ExtensionPlants::TombRaiserAvailable());
	if (!pages && IsExtendedAlmanacZombie(mSelectedZombie))
		mSelectedZombie = ZOMBIE_NORMAL;
	mClassicButton->SetVisible(pages);
	mExtendedButton->SetVisible(pages);
	mClassicButton->SetDisabled(!IsExtendedAlmanacZombie(mSelectedZombie));
	mExtendedButton->SetDisabled(IsExtendedAlmanacZombie(mSelectedZombie));
	UpdatePlantPage();
	ClearPlantsAndZombies();

	if (mOpenPage == AlmanacPage::ALMANAC_PAGE_INDEX)
	{
		if (!mApp->CanAddReanimations(4))
			return;
		mPlant = std::make_unique<Plant>();
		mPlant->mBoard = nullptr;
		mPlant->mIsOnBoard = false;
		mPlant->PlantInitialize(0, 0, SeedType::SEED_SUNFLOWER, SeedType::SEED_NONE);
		mPlant->mX = ALMANAC_INDEXPLANT_POSITION_X;
		mPlant->mY = ALMANAC_INDEXPLANT_POSITION_Y - IndexCardsShiftY;

		if (!mApp->CanAddReanimations(2))
			return;
		mZombie = std::make_unique<Zombie>();
		mZombie->mBoard = nullptr;
		mZombie->ZombieInitialize(0, ZombieType::ZOMBIE_NORMAL, false, nullptr, Zombie::ZOMBIE_WAVE_UI);
		mZombie->mPosX = ALMANAC_INDEXZOMBIE_POSITION_X;
		mZombie->mPosY = ALMANAC_INDEXZOMBIE_POSITION_Y - IndexCardsShiftY;

		mIndexButton->mBtnNoDraw = true;
		mPlantButton->mBtnNoDraw = false;
		mZombieButton->mBtnNoDraw = false;
		mHexButton->mBtnNoDraw = false;
	}
	else
	{
		if (mOpenPage == AlmanacPage::ALMANAC_PAGE_PLANTS)
			SetupPlant();
		else if (mOpenPage == AlmanacPage::ALMANAC_PAGE_ZOMBIES)
			SetupZombie();
		else if (mOpenPage != AlmanacPage::ALMANAC_PAGE_HEX)
			return;

		mIndexButton->mBtnNoDraw = false;
		mPlantButton->mBtnNoDraw = true;
		mZombieButton->mBtnNoDraw = true;
		mHexButton->mBtnNoDraw = true;
	}
	UpdateStarEffectsButton();
	UpdateHexNavigationButtons();
}

void AlmanacDialog::UpdateStarEffectsButton()
{
	mStarEffectsButton->SetVisible(mOpenPage == ALMANAC_PAGE_PLANTS && FindPlantStarLine(mSelectedSeed));
	const bool aOnPlants = (mOpenPage == ALMANAC_PAGE_PLANTS);
	mRelatedHexButton->SetVisible(aOnPlants);
	if (aOnPlants)
		mRelatedHexButton->SetDisabled(!AlmanacHexPage::HasPlantRelatedPerks(mSelectedSeed));
}

void AlmanacDialog::UpdateHexNavigationButtons()
{
	const bool aOnHex = (mOpenPage == ALMANAC_PAGE_HEX && mHexPage);
	const bool aShowReturn = aOnHex && mHexPage->ReturnToPlantSeed().has_value();
	const bool aShowRelatedPlant = aOnHex && mHexPage->SelectedExclusivePlant().has_value();

	mReturnToPlantButton->SetVisible(aShowReturn);
	mRelatedPlantButton->SetVisible(aShowRelatedPlant);
	if (!aOnHex)
		return;

	const int aBtnH = Sexy::IMAGE_BUTTON_LEFT->mHeight;
	const int aBtnY = BOARD_HEIGHT - aBtnH - 2; // matches Star Effects baseline
	// Align with the right wood detail card (x=466..782, center=624) while staying >=12px clear of Close X (x=676)
	constexpr int aRightSlotLeft = 466;
	const int aRightSlotRight = mCloseButton->mX - 12; // 664
	const int aRightSlotWidth = aRightSlotRight - aRightSlotLeft; // 198
	constexpr int aRightCardCenter = 624;
	constexpr int aGap = 8;

	if (aShowReturn && aShowRelatedPlant)
	{
		const int aEachW = (aRightSlotWidth - aGap) / 2; // 95
		mReturnToPlantButton->Resize(aRightSlotLeft, aBtnY, aEachW, aBtnH);
		mRelatedPlantButton->Resize(aRightSlotLeft + aEachW + aGap, aBtnY, aEachW, aBtnH);
	}
	else if (aShowReturn)
	{
		const int aReturnW = std::min(aRightSlotWidth, GetStoneButtonWidth(120, mReturnToPlantButton->mLabel));
		const int aX = std::clamp(aRightCardCenter - aReturnW / 2, aRightSlotLeft, aRightSlotRight - aReturnW);
		mReturnToPlantButton->Resize(aX, aBtnY, aReturnW, aBtnH);
	}
	else if (aShowRelatedPlant)
	{
		const int aPlantW = std::min(aRightSlotWidth, GetStoneButtonWidth(120, mRelatedPlantButton->mLabel));
		const int aX = std::clamp(aRightCardCenter - aPlantW / 2, aRightSlotLeft, aRightSlotRight - aPlantW);
		mRelatedPlantButton->Resize(aX, aBtnY, aPlantW, aBtnH);
	}
}

void AlmanacDialog::OpenHexPage()
{
	if (mHexPage)
		mHexPage->OpenDefault();
	SetPage(ALMANAC_PAGE_HEX);
}

void AlmanacDialog::OpenHexPageForPlant(SeedType theSeed)
{
	if (!AlmanacHexPage::HasPlantRelatedPerks(theSeed))
		return;
	if (mHexPage)
		mHexPage->OpenForPlant(theSeed);
	SetPage(ALMANAC_PAGE_HEX);
}

void AlmanacDialog::ShowStarEffects()
{
	const PlantStarLine* aLine = mOpenPage == ALMANAC_PAGE_PLANTS ? FindPlantStarLine(mSelectedSeed) : nullptr;
	if (!aLine || mApp->GetDialog(DIALOG_ALMANAC_STAR_EFFECTS))
		return;

	const int aMaxStars = static_cast<int>(aLine->tiers.size());
	std::string aLines = Plant::GetNameString(mSelectedSeed, SEED_NONE) + "\n";
	if (const auto aValue = mApp->GetPlantStatOptional(mSelectedSeed, aLine->stat))
	{
		const int aStars = PlantStarLevel(*aLine, *aValue);
		aLines += PvzpReplaceString(mApp->GetString("ALMANAC_STAR_RANK", "Current rank: {STARS}/3"),
			"{STARS}", std::to_string(aStars));
		const bool aMax = aStars == aMaxStars;
		const int64_t aTarget = aMax ? 0 : aLine->tiers[aStars].threshold;
		aLines += "\n" + AlmanacStarCountText(mApp, aLine->stat, *aValue, aTarget, aMax);
	}
	else
	{
		aLines += mApp->GetString("ALMANAC_STAR_UNAVAILABLE", "Progress unavailable");
	}
	aLines += "\n";

	const std::string aTierFormat = mApp->GetString("ALMANAC_STAR_TIER", "{STARS}-star: {EFFECT}");
	for (int i = 0; i < aMaxStars; ++i)
	{
		aLines += "\n" + PvzpReplaceString(PvzpReplaceString(aTierFormat, "{STARS}", std::to_string(i + 1)),
			"{EFFECT}", AlmanacStarRewardText(mApp, mSelectedSeed, i));
	}

	auto* aDialog = new LawnDialog(mApp, DIALOG_ALMANAC_STAR_EFFECTS, true,
		mApp->GetString("ALMANAC_STAR_EFFECTS", "Star Effects"), aLines, "[CLOSE_BUTTON]", BUTTONS_FOOTER);
	aDialog->mTextAlign = -1;
	aDialog->mVerticalCenterText = false;
	aDialog->CalcSize(std::max(0, 500 - aDialog->mWidth), 0);
	mApp->CenterDialog(aDialog, aDialog->mWidth, aDialog->mHeight);
	mApp->AddDialog(aDialog);
	mApp->mWidgetManager->SetFocus(aDialog);
}

void AlmanacDialog::ShowPlant(SeedType theSeedType)
{
	mSelectedSeed = theSeedType;
	SetPage(ALMANAC_PAGE_PLANTS);
}

void AlmanacDialog::ShowZombie(ZombieType theZombieType)
{
	mSelectedZombie = ZombieIsShown(theZombieType) ? theZombieType : ZombieType::ZOMBIE_NORMAL;
	SetPage(ALMANAC_PAGE_ZOMBIES);
}

void AlmanacDialog::CheckTitleHold()
{
	if (mTitlePressStart && SDL_GetTicks() - *mTitlePressStart >= MaxStarsHoldMs)
	{
		mTitlePressStart.reset();
		mApp->ToggleMaxUnlockedPlantStars();
	}
}

void AlmanacDialog::Update()
{
	CheckTitleHold();
	mCloseButton->Update();
	mIndexButton->Update();
	mPlantButton->Update();
	mZombieButton->Update();
	mHexButton->Update();
	if (mPlant) mPlant->Update();
	if (mZombie) mZombie->Update();
	for (const std::unique_ptr<Zombie>& aZombie : mZombiePerfTest)
	{
		if (aZombie)
		{
			aZombie->Update();
		}
	}

	int aMouseX = mApp->mWidgetManager->mLastMouseX;
	int aMouseY = mApp->mWidgetManager->mLastMouseY;
	const bool aHexHover = (mOpenPage == ALMANAC_PAGE_HEX && mHexPage && mHexPage->IsMouseOverInteractive(aMouseX, aMouseY)) ||
		(mOpenPage == ALMANAC_PAGE_INDEX && IndexHexBanner.Contains(aMouseX, aMouseY));
	if (SeedHitTest(aMouseX, aMouseY) != SeedType::SEED_NONE || ZombieHitTest(aMouseX, aMouseY) != ZombieType::ZOMBIE_INVALID ||
		mCloseButton->IsMouseOver() || mIndexButton->IsMouseOver() || mPlantButton->IsMouseOver() || mZombieButton->IsMouseOver() ||
		mHexButton->IsMouseOver() || aHexHover ||
		(mClassicButton->mVisible && !mClassicButton->mDisabled && mClassicButton->mIsOver) ||
		(mExtendedButton->mVisible && !mExtendedButton->mDisabled && mExtendedButton->mIsOver) ||
		(mStarEffectsButton->mVisible && mStarEffectsButton->mIsOver) ||
		(mRelatedHexButton->mVisible && !mRelatedHexButton->mDisabled && mRelatedHexButton->mIsOver) ||
		(mRelatedPlantButton->mVisible && mRelatedPlantButton->mIsOver) ||
		(mReturnToPlantButton->mVisible && mReturnToPlantButton->mIsOver))
	{
		mApp->SetCursor(CURSOR_HAND);
	}
	else
	{
		mApp->SetCursor(CURSOR_POINTER);
	}

	mApp->mPoolEffect->PoolEffectUpdate();
	MarkDirty();
}

ZombieType AlmanacDialog::GetZombieType(int index) const
{
	const std::span<const ZombieType> page = IsExtendedAlmanacZombie(mSelectedZombie)
		? std::span<const ZombieType>(ExtendedZombies) : std::span<const ZombieType>(ClassicZombies);
	return static_cast<size_t>(index) < page.size() ? page[index] : ZOMBIE_INVALID;
}

void AlmanacDialog::DrawIndex(Graphics* g)
{
	// Shift the original Plant / Zombie frames slightly upward by IndexCardsShiftY (22px)
	// to make room for the full-width Hex Almanac stone banner card below them.
	g->DrawImage(Sexy::IMAGE_ALMANAC_INDEXBACK, Rect(0, 0, BOARD_WIDTH, 144), Rect(0, 0, BOARD_WIDTH, 144));
	g->DrawImage(Sexy::IMAGE_ALMANAC_INDEXBACK, Rect(0, 144, BOARD_WIDTH, 260), Rect(0, 144 + IndexCardsShiftY, BOARD_WIDTH, 260));
	g->DrawImage(Sexy::IMAGE_ALMANAC_INDEXBACK, Rect(0, 404, BOARD_WIDTH, IndexCardsShiftY), Rect(0, 440, BOARD_WIDTH, IndexCardsShiftY));
	g->DrawImage(Sexy::IMAGE_ALMANAC_INDEXBACK, Rect(0, 404 + IndexCardsShiftY, BOARD_WIDTH, BOARD_HEIGHT - (404 + IndexCardsShiftY)),
		Rect(0, 404 + IndexCardsShiftY, BOARD_WIDTH, BOARD_HEIGHT - (404 + IndexCardsShiftY)));

	PvzpDrawString(g, "[SUBURBAN_ALMANAC_INDEX]", BOARD_WIDTH / 2, 60, Sexy::FONT_HOUSEOFTERROR28, Color(220, 220, 220), DrawStringJustification::DS_ALIGN_CENTER);

	if (mPlant)
	{
		Graphics aPlantGraphics = Graphics(*g);
		mPlant->BeginDraw(&aPlantGraphics);
		mPlant->Draw(&aPlantGraphics);
	}
	if (mZombie)
	{
		Graphics aZombieGraphics = Graphics(*g);
		mZombie->BeginDraw(&aZombieGraphics);
		mZombie->Draw(&aZombieGraphics);
	}

	// Full-width tactile warm stone banner card for Hex Almanac (harmonized with wood & stone frames above)
	const int aMouseX = mApp->mWidgetManager->mLastMouseX;
	const int aMouseY = mApp->mWidgetManager->mLastMouseY;
	const bool aBannerHover = IndexHexBanner.Contains(aMouseX, aMouseY);
	BattleHud::DrawBeveledRect(g, IndexHexBanner.mX, IndexHexBanner.mY, IndexHexBanner.mWidth, IndexHexBanner.mHeight, 4,
		aBannerHover ? Color(0x88, 0x7E, 0x72) : Color(0x7A, 0x72, 0x68));
	g->SetColor(Color(0xB6, 0xAE, 0xA2));
	g->FillRect(IndexHexBanner.mX + 4, IndexHexBanner.mY + 1, IndexHexBanner.mWidth - 8, 2);
	g->SetColor(Color(0x4A, 0x43, 0x3B));
	g->FillRect(IndexHexBanner.mX + 4, IndexHexBanner.mY + IndexHexBanner.mHeight - 3, IndexHexBanner.mWidth - 8, 2);
	BattleHud::DrawBeveledOutline(g, IndexHexBanner.mX, IndexHexBanner.mY, IndexHexBanner.mWidth, IndexHexBanner.mHeight, 4,
		aBannerHover ? Color(0xFC, 0xE7, 0x9C) : Color(0x3B, 0x34, 0x2D));
	BattleHud::DrawBeveledOutline(g, IndexHexBanner.mX + 3, IndexHexBanner.mY + 3, IndexHexBanner.mWidth - 6, IndexHexBanner.mHeight - 6, 3,
		Color(0x5A, 0x52, 0x48));

	// Decorative left 6px tri-tier color strip (silver / gold / prismatic)
	const int aStripH = IndexHexBanner.mHeight - 16;
	const int aSeg = aStripH / 3;
	g->SetColor(Color(0xCF, 0xD8, 0xE3));
	g->FillRect(IndexHexBanner.mX + 12, IndexHexBanner.mY + 8, 6, aSeg);
	g->SetColor(Color(0xFF, 0xD4, 0x5C));
	g->FillRect(IndexHexBanner.mX + 12, IndexHexBanner.mY + 8 + aSeg, 6, aSeg);
	g->SetColor(Color(0xE4, 0x56, 0xC2));
	g->FillRect(IndexHexBanner.mX + 12, IndexHexBanner.mY + 8 + 2 * aSeg, 6, aStripH - 2 * aSeg);

	const int aTextCenterX = IndexHexBanner.mX + (IndexHexBanner.mWidth - mHexButton->mWidth - 28) / 2;
	const std::string aHexTitle = mApp->GetString("ALMANAC_HEX_INDEX_TITLE", "Hex Almanac");
	PvzpDrawString(g, aHexTitle, aTextCenterX + 1, IndexHexBanner.mY + 39, Sexy::FONT_HOUSEOFTERROR20, Color(0x2E, 0x1A, 0x08), DS_ALIGN_CENTER);
	PvzpDrawString(g, aHexTitle, aTextCenterX, IndexHexBanner.mY + 38, Sexy::FONT_HOUSEOFTERROR20, Color(0xFC, 0xE7, 0x9C), DS_ALIGN_CENTER);
	PvzpDrawString(g, mApp->GetString("ALMANAC_HEX_INDEX_SUBTITLE", "Player Hexes · Enemy Hexes · Stage Variants"),
		aTextCenterX, IndexHexBanner.mY + 66, Sexy::FONT_BRIANNETOD16, Color(0xF2, 0xEA, 0xD8), DS_ALIGN_CENTER);
}

void AlmanacDialog::DrawPlants(Graphics* g)
{
	g->DrawImage(Sexy::IMAGE_ALMANAC_PLANTBACK, 0, 0);
	PvzpDrawString(g, "[SUBURBAN_ALMANAC_PLANTS]", BOARD_WIDTH / 2, 48, Sexy::FONT_HOUSEOFTERROR20, Color(213, 159, 43), DrawStringJustification::DS_ALIGN_CENTER);

	SeedType aSeedMouseOn = SeedHitTest(mApp->mWidgetManager->mLastMouseX, mApp->mWidgetManager->mLastMouseY);
	g->DrawImage(Sexy::IMAGE_ALMANAC_IMITATER, ImitaterCard.mX, ImitaterCard.mY);
	g->PushState();
	g->ClipRect(PlantGrid);
	for (int slot = 0; slot < static_cast<int>(mGridSeeds.size()); ++slot)
	{
		const SeedType aSeedType = mGridSeeds[slot];
		const int aPosX = PlantGrid.mX + slot % PlantColumns * 52;
		const int aPosY = PlantGrid.mY + slot / PlantColumns * PlantPitch - mPlantScroll;
		if (aPosY + SEED_PACKET_HEIGHT <= PlantGrid.mY || aPosY >= PlantGrid.mY + PlantGrid.mHeight)
			continue;
		DrawSeedPacket(g, aPosX, aPosY, aSeedType, SeedType::SEED_NONE, 0, 255, true, false);
		if (aSeedType == aSeedMouseOn || aSeedType == mSelectedSeed)
			g->DrawImage(Sexy::IMAGE_SEEDPACKETFLASH, aPosX, aPosY);
		if (const auto* aLine = FindPlantStarLine(aSeedType))
		{
			const auto aValue = mApp->GetPlantStatOptional(aSeedType, aLine->stat);
			if (aValue && PlantStarLevel(*aLine, *aValue) == static_cast<int>(aLine->tiers.size()))
				DrawAlmanacStar(g, aPosX + 41, aPosY + 13, true);
		}
	}
	g->PopState();
	if (mMaxPlantScroll > 0)
	{
		const int h = PlantGrid.mHeight;
		const int thumb = std::max(24, h * h / (h + mMaxPlantScroll));
		const int y = PlantGrid.mY + (h - thumb) * mPlantScroll / mMaxPlantScroll;
		g->PushState();
		g->SetColor(Color(62, 46, 30, 175));
		g->FillRect(14, PlantGrid.mY, 7, h);
		g->SetColor(Color(222, 183, 100));
		g->FillRect(15, y + 1, 5, thumb - 2);
		g->PopState();
	}

	if (mSelectedSeed == SeedType::SEED_LILYPAD || mSelectedSeed == SeedType::SEED_TANGLEKELP ||
		mSelectedSeed == SeedType::SEED_CATTAIL || mSelectedSeed == SeedType::SEED_SEASHROOM)
	{
		bool aNight = mSelectedSeed == SeedType::SEED_SEASHROOM;
		g->DrawImage(aNight ? Sexy::IMAGE_ALMANAC_GROUNDNIGHTPOOL : Sexy::IMAGE_ALMANAC_GROUNDPOOL, 521, 107);

		if (mApp->Is3DAccelerated())
		{
			g->SetClipRect(475, 0, 397, 500);
			g->mTransY -= 145;
			mApp->mPoolEffect->PoolEffectDraw(g, aNight);
			g->mTransY += 145;
			g->ClearClipRect();
		}
	}
	else
	{
		g->DrawImage(
			Plant::IsNocturnal(mSelectedSeed) || mSelectedSeed == SeedType::SEED_GRAVEBUSTER || mSelectedSeed == SeedType::SEED_PLANTERN ? Sexy::IMAGE_ALMANAC_GROUNDNIGHT :
			mSelectedSeed == SeedType::SEED_FLOWERPOT ? Sexy::IMAGE_ALMANAC_GROUNDROOF : Sexy::IMAGE_ALMANAC_GROUNDDAY,
			521, 107
		);
	}

	if (mPlant)
	{
		Graphics aPlantGraphics = Graphics(*g);
		mPlant->BeginDraw(&aPlantGraphics);
		mPlant->Draw(&aPlantGraphics);
	}

	g->DrawImage(Sexy::IMAGE_ALMANAC_PLANTCARD, 459, 86);
	const PlantDefinition& aPlantDef = GetPlantDefinition(mSelectedSeed);
	std::string aName = Plant::GetNameString(mSelectedSeed, SEED_NONE);
	std::string aDescription;
	switch (mSelectedSeed)
	{
	case SEED_SOLAR_SAGE:
        aDescription = mApp->GetString("SOLAR_SAGE_DESCRIPTION",
            "Solar Sage can float on water. At every rank she arms in 0.25s and waits for contact on her tile. At base rank she purifies one zombie for 125 sun or smites an immune foe for 400 damage and refunds 50 sun.\n{SHORTLINE}{KEYWORD}Score: {STAT}No direct sun. Summons grant no rewards.\n{SHORTLINE}{FLAVOR}She teaches the restless to sit still. Her pupils rarely stay for a second lesson.");
        break;
    case SEED_SNAPDRAGON:
        aDescription = mApp->GetString("SNAPDRAGON_DESCRIPTION",
			"Snapdragon breathes scorching dragon fire across a 3x2 area in front, roasting groups of zombies.\n{SHORTLINE}{KEYWORD}Damage: {STAT}Medium (3x2 piercing, bypasses front shields)\n{KEYWORD}Element: {STAT}Fire, attacks build Burn\n{KEYWORD}Special: {STAT}Cannot hit zombies behind or airborne balloons\n{SHORTLINE}{FLAVOR}Snapdragon insists ancient dragon blood runs through its petals, though its neighbors mostly catch it warming Sunflowers' hands in winter. Still, any zombie bold enough to step within two tiles learns to stop questioning its lineage in three lanes of fire.");
		break;
	case SEED_LIGHTNING_REED:
		aDescription = mApp->GetString("LIGHTNING_REED_DESCRIPTION",
			"Lightning Reed strikes the nearest enemy in three lanes.\n{SHORTLINE}\n{KEYWORD}Chain lightning: {STAT}Jumps to three more targets, favoring metal armor and water. Bypasses shields. Only the first bolt can pop balloons.");
		break;
	case SEED_BONKCHOY:
		aDescription = mApp->GetString("BONKCHOY_DESCRIPTION",
			"Bonk Choy punches enemies in front and behind.\n{SHORTLINE}\n"
			"{KEYWORD}Uppercut {STAT}Finishes weakened unarmored foes. Heavy hits against giants and vehicles.\n"
			"{KEYWORD}Flurry {STAT}Kills and assists charge a shield-piercing 3x3 flurry triggered by nearby enemies.\n{SHORTLINE}\n"
			"{FLAVOR}He never skips a day of training. Neither does the punching bag behind him.");
		break;
	case SEED_PRIMAL_PEASHOOTER:
		aDescription = mApp->GetString("PRIMAL_PEASHOOTER_DESCRIPTION",
			"Primal Peashooters hurl heavy stone peas that knock back and stun zombies.\n{SHORTLINE}\n"
			"{KEYWORD}Damage:{STAT} high\n{KEYWORD}Special:{STAT} stone peas knock back and control zombies\n{SHORTLINE}\n"
			"{FLAVOR}The Primal Peashooter never studied aerodynamics. Bigger rocks simply hit harder.");
		break;
	case SEED_PRIMAL_SUNFLOWER:
		aDescription = mApp->GetString("PRIMAL_SUNFLOWER_DESCRIPTION",
			"Primal Sunflowers are hardy producers of high-value sun.\n{SHORTLINE}\n"
			"{KEYWORD}Sun production:{STAT} high (large sun each round)\n{KEYWORD}Special:{STAT} prolific ancient producer\n{SHORTLINE}\n"
			"{FLAVOR}Even before sun had a name, the Primal Sunflower was already making warmth in bigger chunks.");
		break;
	case SEED_ICEBERG_LETTUCE:
		aDescription = mApp->GetString("ICEBERG_LETTUCE_DESCRIPTION",
			"Iceberg Lettuce is ready on planting and releases a chilling mist when a zombie steps onto its tile.\n{SHORTLINE}\n"
			"{KEYWORD}Effect:{STAT} 1.5-second mist, chills through shields and builds freeze until frozen\n{KEYWORD}Usage:{STAT} single use, contact triggered\n{SHORTLINE}\n"
			"{FLAVOR}Do not stare at Iceberg Lettuce too long, or you will start to shiver too.");
		break;
	case SEED_BLOOMERANG:
		aDescription = mApp->GetString("BLOOMERANG_DESCRIPTION",
			"Bloomerangs throw a returning boomerang that strikes zombies on both legs of its flight.\n{SHORTLINE}\n"
			"{KEYWORD}Damage:{STAT} medium, bypasses front shields\n{KEYWORD}Special:{STAT} up to three targets each way\n{SHORTLINE}\n"
			"{FLAVOR}Everyone says the Bloomerang is cool. Really, he just likes catching what he throws.");
		break;
	case SEED_SUNSHROOM:
		aDescription = mApp->GetString("SUN_SHROOM_DESCRIPTION",
			"Sun-shrooms produce a little sun at first, then settle into normal production.\n{SHORTLINE}\n"
			"{KEYWORD}Sun production:{STAT} low at first, then normal\n{KEYWORD}Special:{STAT} active day and night\n{SHORTLINE}\n"
			"{FLAVOR}Sun-shrooms hate sun. The moment they make a little, they spit it out as fast as they can.");
		break;
	case SEED_SEASHROOM:
		aDescription = mApp->GetString("SEA_SHROOM_DESCRIPTION",
			"Sea-shrooms are aquatic plants that fire short-range spores.\n{SHORTLINE}\n"
			"{KEYWORD}Damage:{STAT} normal\n{KEYWORD}Range:{STAT} short\n{KEYWORD}Special:{STAT} water only; active day and night\n{SHORTLINE}\n"
			"{FLAVOR}Sea-shrooms have never seen the sea, though it is right there in their name.");
		break;
	case SEED_INSTANT_COFFEE:
		aDescription = mApp->GetString("COFFEE_BEAN_DESCRIPTION",
			"Coffee Beans can be planted on a friendly plant for a short caffeine boost.\n{SHORTLINE}\n"
			"{KEYWORD}Effect:{STAT} +30% attack and sun production speed for 15 seconds\n{KEYWORD}Usage:{STAT} single use, planted on a non-instant ally\n{SHORTLINE}\n"
			"{FLAVOR}Coffee Beans are easy to excite. Just ask anyone about a lion.");
		break;
	case SEED_MAGNETSHROOM:
		aDescription = mApp->GetString("MAGNET_SHROOM_DESCRIPTION",
			"Magnet-shrooms pull helmets and other metal gear off zombies.\n{SHORTLINE}\n"
			"{KEYWORD}Range:{STAT} nearby zombies\n{KEYWORD}Special:{STAT} removes metal armor and items; active day and night\n{SHORTLINE}\n"
			"{FLAVOR}Magnetism is a powerful force. Sometimes it scares even Magnet-shroom.");
		break;
	case SEED_SNOWPEA:
		aDescription = mApp->GetString("ALMANAC_SNOWPEA_DESCRIPTION",
			"Fires ice peas that slow zombies. At rank 0, each eligible hit adds 5% freeze buildup. A full meter freezes the target for 2 seconds.");
		break;
	case SEED_ICESHROOM:
		aDescription = mApp->GetString("ICE_SHROOM_DESCRIPTION",
			"Ice-shrooms temporarily immobilize every zombie on the screen.\n{SHORTLINE}\n"
			"{KEYWORD}Damage:{STAT} very light, immobilizes zombies\n{KEYWORD}Range:{STAT} every zombie on the screen\n"
			"{KEYWORD}Special:{STAT} single use, instant; active day and night\n{SHORTLINE}\n"
			"{FLAVOR}Ice-shroom frowns not out of anger, but from a childhood facial paralysis.");
		break;
	case SEED_DOOMSHROOM:
		aDescription = mApp->GetString("DOOM_SHROOM_DESCRIPTION",
			"Doom-shrooms wipe out zombies in a wide area and leave a crater that cannot be planted on.\n{SHORTLINE}\n"
			"{KEYWORD}Damage:{STAT} massive\n{KEYWORD}Range:{STAT} every zombie in a wide area\n"
			"{KEYWORD}Special:{STAT} single use, leaves a crater; active day and night\n{SHORTLINE}\n"
			"{FLAVOR}You are lucky Doom-shroom is on your side; it can destroy anything you treasure.");
		break;
	case SEED_JALAPENO:
		aDescription = PvzpReplaceString(
			mApp->GetString("ALMANAC_JALAPENO_DESCRIPTION",
				"Burns zombies across one lane for {DAMAGE} base damage and melts the ice trail.\n{SHORTLINE}\n{KEYWORD}Damage type:{STAT} Fire"),
			"{DAMAGE}", std::to_string(aPlantDef.mSpecialDamage));
		break;
	default:
		aDescription = std::format("[{}_DESCRIPTION]", aPlantDef.mPlantName);
		break;
	}
	PvzpDrawString(g, aName, 617, 288, Sexy::FONT_DWARVENTODCRAFT18YELLOW, Color::White, DS_ALIGN_CENTER);
	PvzpDrawStringWrapped(g, aDescription, Rect(485, 309, 258, 230),
		Sexy::FONT_BRIANNETOD12, Color(40, 50, 90), DS_ALIGN_LEFT);

	if (mSelectedSeed != SeedType::SEED_IMITATER)
	{
		const int aCost = mSelectedSeed >= SEED_EXT_FIRST || (mApp->mBoard && mApp->IsSoloAdventure()) ? Plant::GetCost(mSelectedSeed, SEED_NONE) : aPlantDef.mSeedCost;
		std::string aCostStr = PvzpReplaceString(std::format("{{KEYWORD}}{{COST}}:{{STAT}} {}", aCost), "{COST}", "[COST]");
		PvzpDrawStringWrapped(g, aCostStr, Rect(485, 520, 134, 50), Sexy::FONT_BRIANNETOD12, Color::White, DS_ALIGN_LEFT);

		std::string aRecharge = aPlantDef.mRefreshTime == 750 ? "[WAIT_TIME_SHORT]" :
			aPlantDef.mRefreshTime == 3000 ? "[WAIT_TIME_LONG]" : "[WAIT_TIME_VERY_LONG]";
		if (mSelectedSeed >= SEED_EXT_FIRST)
		{
			const auto seconds = std::format("{:.4g}", Plant::GetRefreshTime(mSelectedSeed) / 100.0);
			aRecharge = PvzpReplaceString(mApp->GetString("ALMANAC_RECHARGE_SECONDS", "{SECONDS}s"), "{SECONDS}", seconds);
		}
		else if (mSelectedSeed == SEED_ICESHROOM || mSelectedSeed == SEED_DOOMSHROOM ||
			mSelectedSeed == SEED_JALAPENO || mSelectedSeed == SEED_INSTANT_COFFEE)
		{
			aRecharge = PvzpReplaceString(mApp->GetString("ALMANAC_RECHARGE_SECONDS", "{SECONDS}s"),
				"{SECONDS}", std::to_string(aPlantDef.mRefreshTime / 100));
		}
		std::string aRechargeStr = PvzpReplaceString(
			"{KEYWORD}{WAIT_TIME}: {STAT}{WAIT_TIME_LENGTH}",
			"{WAIT_TIME_LENGTH}",
			aRecharge
		);
		aRechargeStr = PvzpReplaceString(aRechargeStr, "{WAIT_TIME}", "[WAIT_TIME]");
		PvzpDrawStringWrapped(g, aRechargeStr, Rect(600, 520, 139, 50), Sexy::FONT_BRIANNETOD12, Color(40, 50, 90), DS_ALIGN_RIGHT);
	}
}

void AlmanacDialog::DrawZombies(Graphics* g)
{
	g->DrawImage(Sexy::IMAGE_ALMANAC_ZOMBIEBACK, 0, 0);
	PvzpDrawString(g, "[SUBURBAN_ALMANAC_ZOMBIES]", BOARD_WIDTH / 2, 54, Sexy::FONT_DWARVENTODCRAFT24, Color(0, 196, 0), DS_ALIGN_CENTER);

	ZombieType aZombieMouseOn = ZombieHitTest(mApp->mWidgetManager->mLastMouseX, mApp->mWidgetManager->mLastMouseY);
	for (int i = 0; i < NUM_ALMANAC_ZOMBIES; i++)
	{
		ZombieType aZombieType = GetZombieType(i);
		int aPosX, aPosY;
		GetZombiePosition(i, aPosX, aPosY);
		if (aZombieType != ZombieType::ZOMBIE_INVALID)
		{
			if (!ZombieIsShown(aZombieType))
				g->DrawImage(Sexy::IMAGE_ALMANAC_ZOMBIEBLANK, aPosX, aPosY);
			else
			{
				g->DrawImage(Sexy::IMAGE_ALMANAC_ZOMBIEWINDOW, aPosX, aPosY);
				if (aZombieType == aZombieMouseOn || aZombieType == mSelectedZombie)
				{
					g->SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
					g->SetColor(Color(255, 255, 255, 48));
					g->SetColorizeImages(true);
					g->DrawImage(Sexy::IMAGE_ALMANAC_ZOMBIEWINDOW, aPosX, aPosY);
					g->SetDrawMode(Graphics::DRAWMODE_NORMAL);
					g->SetColorizeImages(false);
				}

				if (ExtensionPlants::ExtZombieCardPath(aZombieType) != nullptr)
				{
					DrawExtZombieCardPortrait(
						g,
						aZombieType,
						static_cast<float>(aPosX + 2),
						static_cast<float>(aPosY + 2),
						72.0f,
						72.0f,
						ZombieHasSilhouette(aZombieType));
				}
				else
				{
					ZombieType aZombieTypeToDraw = aZombieType;
					Graphics aZombieGraphics = Graphics(*g);
					aZombieGraphics.SetClipRect(aPosX + 2, aPosY + 2, 72, 72);
					aZombieGraphics.Translate(aPosX + 1, aPosY - 6);
					aZombieGraphics.mScaleX = 0.5f;
					aZombieGraphics.mScaleY = 0.5f;
					switch (aZombieType)
					{
					case ZombieType::ZOMBIE_POLEVAULTER:
						aZombieGraphics.TranslateF(2, -3);
						aZombieTypeToDraw = ZombieType::ZOMBIE_CACHED_POLEVAULTER_WITH_POLE;		break;
					case ZombieType::ZOMBIE_FLAG:			aZombieGraphics.TranslateF(2, 10);	break;
					case ZombieType::ZOMBIE_TRAFFIC_CONE:	aZombieGraphics.TranslateF(0, 12);	break;
					case ZombieType::ZOMBIE_PAIL:			aZombieGraphics.TranslateF(0, 9);		break;
					case ZombieType::ZOMBIE_FOOTBALL:		aZombieGraphics.TranslateF(-15, -1);	break;
					case ZombieType::ZOMBIE_ZAMBONI:		aZombieGraphics.TranslateF(0, 3);		break;
					case ZombieType::ZOMBIE_DOLPHIN_RIDER:	aZombieGraphics.TranslateF(-2, -10);	break;
					case ZombieType::ZOMBIE_POGO:			aZombieGraphics.TranslateF(0, -3);	break;
					case ZombieType::ZOMBIE_GARGANTUAR:		aZombieGraphics.TranslateF(15, 17);	break;
					case ZombieType::ZOMBIE_IMP:			aZombieGraphics.TranslateF(-8, -7);	break;
					case ZombieType::ZOMBIE_BUNGEE:			aZombieGraphics.TranslateF(-4, 3);	break;
					case ZombieType::ZOMBIE_DANCER:			aZombieGraphics.TranslateF(0, 15);	break;
					case ZombieType::ZOMBIE_BACKUP_DANCER:	aZombieGraphics.TranslateF(-4, 20);	break;
					case ZombieType::ZOMBIE_SNORKEL:		aZombieGraphics.TranslateF(-10, 0);	break;
					case ZombieType::ZOMBIE_YETI:			aZombieGraphics.TranslateF(0, 4);		break;
					case ZombieType::ZOMBIE_CATAPULT:		aZombieGraphics.TranslateF(-24, -1);	break;
					case ZombieType::ZOMBIE_BOBSLED:		aZombieGraphics.TranslateF(0, -8);	break;
					case ZombieType::ZOMBIE_LADDER:			aZombieGraphics.TranslateF(0, -3);	break;
					default: break;
					}
					if (ZombieHasSilhouette(aZombieType))
					{
						aZombieGraphics.SetColor(Color(0, 0, 0, 40));
						aZombieGraphics.SetColorizeImages(true);
					}
					mApp->mReanimatorCache->DrawCachedZombie(&aZombieGraphics, 0, 0, aZombieTypeToDraw);
					aZombieGraphics.SetColorizeImages(false);
				}

				g->DrawImage(Sexy::IMAGE_ALMANAC_ZOMBIEWINDOW2, aPosX, aPosY);
				if (aZombieType == aZombieMouseOn || aZombieType == mSelectedZombie)
				{
					g->SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
					g->SetColor(Color(255, 255, 255, 48));
					g->SetColorizeImages(true);
					g->DrawImage(Sexy::IMAGE_ALMANAC_ZOMBIEWINDOW2, aPosX, aPosY);
					g->SetDrawMode(Graphics::DRAWMODE_NORMAL);
					g->SetColorizeImages(false);
				}
			}
		}
	}

	g->DrawImage(mSelectedZombie == ZombieType::ZOMBIE_ZAMBONI || mSelectedZombie == ZombieType::ZOMBIE_BOBSLED ?
		Sexy::IMAGE_ALMANAC_GROUNDICE : Sexy::IMAGE_ALMANAC_GROUNDDAY, 518, 110);
	if (mZombie && !ZombieHasSilhouette(mZombie->mZombieType))
	{
		Graphics aZombieGraphics = Graphics(*g);
		mZombie->BeginDraw(&aZombieGraphics);
		aZombieGraphics.SetClipRect(-42, -51, 197, 187);
		switch (mZombie->mZombieType)
		{
		case ZombieType::ZOMBIE_ZAMBONI:		aZombieGraphics.TranslateF(-30, 5);		break;
		case ZombieType::ZOMBIE_GARGANTUAR:		aZombieGraphics.TranslateF(0, 40);		break;
		case ZombieType::ZOMBIE_FOOTBALL:		aZombieGraphics.TranslateF(-10, 0);		break;
		case ZombieType::ZOMBIE_BALLOON:		aZombieGraphics.TranslateF(0, -20);		break;
		case ZombieType::ZOMBIE_BUNGEE:			aZombieGraphics.TranslateF(15, 0);		break;
		case ZombieType::ZOMBIE_CATAPULT:		aZombieGraphics.TranslateF(-10, 0);		break;
		case ZombieType::ZOMBIE_BOSS:			aZombieGraphics.TranslateF(-540, -175);	break;
		default: break;
		}
		if (mZombie->mZombieType != ZombieType::ZOMBIE_BUNGEE && mZombie->mZombieType != ZombieType::ZOMBIE_BOSS &&
			mZombie->mZombieType != ZombieType::ZOMBIE_ZAMBONI && mZombie->mZombieType != ZombieType::ZOMBIE_CATAPULT)
			mZombie->DrawShadow(&aZombieGraphics);
		mZombie->Draw(&aZombieGraphics);
	}
	g->DrawImage(Sexy::IMAGE_ALMANAC_ZOMBIECARD, 455, 78);

	const ZombieDefinition& aZombieDef = GetZombieDefinition(mSelectedZombie);
	std::string aName = mSelectedZombie == ZOMBIE_EXPLORER ? mApp->GetString("ZOMBIE_EXPLORER", "Explorer Zombie") :
		mSelectedZombie == ZOMBIE_TOMB_RAISER ? mApp->GetString("ZOMBIE_TOMB_RAISER", "Tomb Raiser Zombie") :
		mSelectedZombie == ZOMBIE_PUPPETEER ? mApp->GetString("ZOMBIE_PUPPETEER", "Puppeteer") :
		mSelectedZombie == ZOMBIE_PUPPET ? mApp->GetString("ZOMBIE_PUPPET", "Puppet") :
		ZombieHasSilhouette(mSelectedZombie) ? "???" : std::format("[{}]", aZombieDef.mZombieName);
	PvzpDrawString(g, aName, 613, 362, Sexy::FONT_DWARVENTODCRAFT18GREENINSET, Color(190, 255, 235, 255), DS_ALIGN_CENTER);

	std::string aDescription;
	DrawStringJustification aAlign;
	if (ZombieHasDescription(mSelectedZombie))
	{
		if (mSelectedZombie == ZOMBIE_EXPLORER)
			aDescription = mApp->GetString("ZOMBIE_EXPLORER_DESCRIPTION",
				"His torch burns plants on contact. He also throws torches down his lane. Umbrella Leaves can block them, but catch fire. Hit him with ice to put out his torch for good.");
		else if (mSelectedZombie == ZOMBIE_TOMB_RAISER)
			aDescription = mApp->GetString("ZOMBIE_TOMB_RAISER_DESCRIPTION",
				"Every two tiles he advances, he hurls a bone to raise a destructible gravestone on an empty land or frozen-ice tile in his lane or an adjacent lane (never in open water). Umbrella Leaves can deflect incoming bones.");
		else
			aDescription = PvzpStringTranslate(std::format("[{}_DESCRIPTION]", aZombieDef.mZombieName));
		aAlign = DS_ALIGN_LEFT;
	}
	else
	{
		aDescription = "[NOT_ENCOUNTERED_YET]";
		aAlign = DS_ALIGN_CENTER_VERTICAL_MIDDLE;
	}
	for (PvzpStringListFormat& aFormat : gLawnStringFormats)
	{
		if (TestBit(aFormat.mFormatFlags, PvzpStringFormatFlag::PVZP_FORMAT_HIDE_UNTIL_MAGNETSHROOM))
		{
			aFormat.mNewColor.mAlpha = 255;
			aFormat.mLineSpacingOffset = 0;
		}
	}
	// todo: fix stuff that have another formatter after them, ex: "{KEYWORD}Weakness:{STAT} fume-shroom{METAL} and magnet-shroom{KEYWORD}" (magnet-shroom will show with the {KEYWORD} colors)
	PvzpDrawStringWrapped(g, aDescription, Rect(484, mSelectedZombie == ZombieType::ZOMBIE_ZAMBONI ? 372 : 377, 258, 170), Sexy::FONT_BRIANNETOD12, Color(40, 50, 90), aAlign);
}

void AlmanacDialog::Draw(Graphics* g)
{
	g->SetLinearBlend(true);
	switch (mOpenPage)
	{
	case AlmanacPage::ALMANAC_PAGE_INDEX:	DrawIndex(g);	break;
	case AlmanacPage::ALMANAC_PAGE_PLANTS:	DrawPlants(g);	break;
	case AlmanacPage::ALMANAC_PAGE_ZOMBIES:	DrawZombies(g);	break;
	case AlmanacPage::ALMANAC_PAGE_HEX:
		if (mHexPage)
			mHexPage->Draw(g, mApp->mWidgetManager->mLastMouseX, mApp->mWidgetManager->mLastMouseY);
		break;
	}

	for (const std::unique_ptr<Zombie>& aZombie : mZombiePerfTest)
	{
		if (aZombie)
		{
			Graphics aTestGraphics = Graphics(*g);
			aZombie->Draw(&aTestGraphics);
		}
	}

	mCloseButton->Draw(g);
	mIndexButton->Draw(g);
	mPlantButton->Draw(g);
	mZombieButton->Draw(g);
	mHexButton->Draw(g);
}

void AlmanacDialog::GetSeedPosition(SeedType theSeedType, int& x, int& y)
{
	if (theSeedType == SEED_IMITATER)
	{
		x = ImitaterCard.mX;
		y = ImitaterCard.mY;
		return;
	}
	const auto found = std::ranges::find(mGridSeeds, theSeedType);
	if (found == mGridSeeds.end())
	{
		x = y = -1000;
		return;
	}
	const int slot = static_cast<int>(found - mGridSeeds.begin());
	x = PlantGrid.mX + slot % PlantColumns * 52;
	y = PlantGrid.mY + slot / PlantColumns * PlantPitch - mPlantScroll;
}

SeedType AlmanacDialog::SeedHitTest(int x, int y)
{
	if (!mMouseVisible || mOpenPage != ALMANAC_PAGE_PLANTS) return SEED_NONE;
	if (ImitaterCard.Contains(x, y)) return SEED_IMITATER;
	if (!PlantGrid.Contains(x, y)) return SEED_NONE;
	const int dx = x - PlantGrid.mX, dy = y - PlantGrid.mY + mPlantScroll;
	if (dx % 52 >= SEED_PACKET_WIDTH || dy % PlantPitch >= SEED_PACKET_HEIGHT) return SEED_NONE;
	const int slot = dy / PlantPitch * PlantColumns + dx / 52;
	return slot < static_cast<int>(mGridSeeds.size()) ? mGridSeeds[slot] : SEED_NONE;
}

bool AlmanacDialog::ZombieHasSilhouette([[maybe_unused]] ZombieType theZombieType)
{
	// All standard Almanac zombies are directly visible without silhouette gating.
	return false;
}

bool AlmanacDialog::ZombieIsShown(ZombieType theZombieType)
{
	// Unlock all 26 standard Almanac zombies (ZOMBIE_NORMAL .. ZOMBIE_BOSS) at the display layer
	// without exposing internal/derived zombie enums outside the Almanac grid.
	return std::ranges::find(ClassicZombies, theZombieType) != std::end(ClassicZombies) ||
		(theZombieType == ZOMBIE_EXPLORER && ExtensionPlants::ExplorerAvailable()) ||
		(theZombieType == ZOMBIE_TOMB_RAISER && ExtensionPlants::TombRaiserAvailable());
}

bool AlmanacDialog::ZombieHasDescription(ZombieType theZombieType)
{
	return ZombieIsShown(theZombieType);
}

void AlmanacDialog::GetZombiePosition(int index, int& x, int& y)
{
	if (GetZombieType(index) == ZOMBIE_BOSS)
		x = 192, y = 486;
	else
	{
		x = index % 5 * 85 + 22;
		y = index / 5 * 80 + 86;
	}
}

ZombieType AlmanacDialog::ZombieHitTest(int x, int y)
{
	if (mMouseVisible && mOpenPage == AlmanacPage::ALMANAC_PAGE_ZOMBIES)
	{
		for (int i = 0; i < NUM_ALMANAC_ZOMBIES; i++)
		{
			ZombieType aZombieType = GetZombieType(i);
			if (aZombieType != ZombieType::ZOMBIE_INVALID && ZombieIsShown(aZombieType))
			{
				int aZombieX, aZombieY;
				GetZombiePosition(i, aZombieX, aZombieY);
				if (Rect(aZombieX, aZombieY, 76, 76).Contains(x, y))
					return aZombieType;
			}
		}
	}
	return ZombieType::ZOMBIE_INVALID;
}

void AlmanacDialog::MouseWheel(int delta)
{
	if (mOpenPage == ALMANAC_PAGE_PLANTS && !mDragStartY)
		SetPlantScroll(mPlantScroll - delta * PlantPitch);
	else if (mOpenPage == ALMANAC_PAGE_HEX && mHexPage)
	{
		if (mHexPage->MouseWheel(mApp->mWidgetManager->mLastMouseX, mApp->mWidgetManager->mLastMouseY, delta))
			MarkDirty();
	}
}

void AlmanacDialog::SelectPlant(SeedType seed)
{
	if (seed == SEED_NONE || seed == mSelectedSeed) return;
	mSelectedSeed = seed;
	SetupPlant();
	UpdateStarEffectsButton();
	mApp->PlaySample(Sexy::SOUND_TAP);
}

void AlmanacDialog::MouseUp(int x, int y, int theClickCount)
{
	if (mOpenPage == ALMANAC_PAGE_HEX && mHexPage)
	{
		if (mHexPage->MouseUp(x, y, theClickCount))
		{
			UpdateHexNavigationButtons();
			MarkDirty();
			return;
		}
	}
	if (mDragStartY)
	{
		MouseDrag(x, y);
		mDragStartY.reset();
		if (!mGridDragged && mPressedSeed == SeedHitTest(x, y))
			SelectPlant(mPressedSeed);
		return;
	}
	if (mTitlePressed)
	{
		if (PlantPageTitle.Contains(x, y))
			CheckTitleHold();
		mTitlePressed = false;
		mTitlePressStart.reset();
		return;
	}

	if (mPlantButton->IsMouseOver())		SetPage(ALMANAC_PAGE_PLANTS);
	else if (mZombieButton->IsMouseOver())	SetPage(ALMANAC_PAGE_ZOMBIES);
	else if (mHexButton->IsMouseOver() || (mOpenPage == ALMANAC_PAGE_INDEX && IndexHexBanner.Contains(x, y)))
		OpenHexPage();
	else if (mCloseButton->IsMouseOver())	mApp->KillAlmanacDialog();
	else if (mIndexButton->IsMouseOver())	SetPage(ALMANAC_PAGE_INDEX);
}

void AlmanacDialog::MouseDown(int x, int y, int theClickCount)
{
	if (theClickCount < 0 && mOpenPage == ALMANAC_PAGE_HEX)
	{
		mApp->PlaySample(Sexy::SOUND_TAP);
		SetPage(ALMANAC_PAGE_INDEX);
		return;
	}

#if defined(__ANDROID__)
	if ((theClickCount == 1 || theClickCount == 2) && mOpenPage == ALMANAC_PAGE_PLANTS && PlantPageTitle.Contains(x, y))
	{
		mTitlePressed = true;
		mTitlePressStart = SDL_GetTicks();
		return;
	}
#endif

	if (mPlantButton->IsMouseOver() || mCloseButton->IsMouseOver() || mIndexButton->IsMouseOver())
		mApp->PlaySample(Sexy::SOUND_TAP);
	if (mZombieButton->IsMouseOver() || mHexButton->IsMouseOver() ||
		(mOpenPage == ALMANAC_PAGE_INDEX && IndexHexBanner.Contains(x, y)))
		mApp->PlaySample(Sexy::SOUND_GRAVEBUTTON);

	if (mOpenPage == ALMANAC_PAGE_HEX && mHexPage)
	{
		if (mHexPage->MouseDown(x, y, theClickCount))
		{
			UpdateHexNavigationButtons();
			MarkDirty();
			return;
		}
	}

	if (mOpenPage == ALMANAC_PAGE_PLANTS && mMaxPlantScroll > 0 && PlantGrid.Contains(x, y))
	{
		mDragStartY = y;
		mDragStartScroll = mPlantScroll;
		mGridDragged = false;
		mPressedSeed = SeedHitTest(x, y);
		return;
	}
	SelectPlant(SeedHitTest(x, y));
	ZombieType aZombieType = ZombieHitTest(x, y);
	if (aZombieType != ZombieType::ZOMBIE_INVALID && aZombieType != mSelectedZombie)
	{
		mSelectedZombie = aZombieType;
		SetupZombie();
		mApp->PlaySample(Sexy::SOUND_TAP);
	}
}

void AlmanacDialog::MouseDrag(int x, int y)
{
	if (mOpenPage == ALMANAC_PAGE_HEX && mHexPage && mHexPage->MouseDrag(x, y))
	{
		MarkDirty();
		return;
	}
	if (mDragStartY)
	{
		const int delta = *mDragStartY - y;
		if (std::abs(delta) >= 5) mGridDragged = true;
		if (mGridDragged) SetPlantScroll(mDragStartScroll + delta);
		return;
	}
	if (mTitlePressed)
	{
		if (!PlantPageTitle.Contains(x, y))
			mTitlePressStart.reset();
		return;
	}
	LawnDialog::MouseDrag(x, y);
}

void AlmanacDialog::LostFocus()
{
	mDragStartY.reset();
	mTitlePressStart.reset();
	if (mHexPage)
		mHexPage->LostFocus();
	LawnDialog::LostFocus();
}

void AlmanacDialog::KeyDown(KeyCode theKey, [[maybe_unused]] bool theIsRepeat)
{
#if !defined(__ANDROID__) && !defined(__IPHONEOS__)
	if (!theIsRepeat && mMaxUnlockedStarsCode.Check(theKey))
	{
		mApp->ToggleMaxUnlockedPlantStars();
		return;
	}
#endif

	if (theKey == KeyCode::KEYCODE_RETURN && mStarEffectsButton->mVisible)
	{
		ShowStarEffects();
		return;
	}

	if (theKey == KeyCode::KEYCODE_ESCAPE)
	{
		if (mOpenPage == AlmanacPage::ALMANAC_PAGE_INDEX)
			mApp->KillAlmanacDialog();
		else
			SetPage(AlmanacPage::ALMANAC_PAGE_INDEX);
		return;
	}

	LawnDialog::KeyDown(theKey);
}

void AlmanacDialog::ButtonDepress(int theId)
{
	if (theId == ALMANAC_BUTTON_CLASSIC)
		ShowZombie(ClassicZombies[0]);
	else if (theId == ALMANAC_BUTTON_EXTENDED)
		ShowZombie(ExtensionPlants::ExplorerAvailable() ? ZOMBIE_EXPLORER : ZOMBIE_TOMB_RAISER);
	else if (theId == ALMANAC_BUTTON_STAR_EFFECTS)
		ShowStarEffects();
	else if (theId == ALMANAC_BUTTON_RELATED_HEX)
		OpenHexPageForPlant(mSelectedSeed);
	else if (theId == ALMANAC_BUTTON_RELATED_PLANT)
	{
		if (mHexPage)
		{
			if (const auto aSeed = mHexPage->SelectedExclusivePlant())
				ShowPlant(*aSeed);
		}
	}
	else if (theId == ALMANAC_BUTTON_RETURN_PLANT)
	{
		if (mHexPage)
		{
			if (const auto aSeed = mHexPage->ReturnToPlantSeed())
				ShowPlant(*aSeed);
		}
	}
	else
		LawnDialog::ButtonDepress(theId);
}

void AlmanacInitForPlayer()
{
	for (int i = 0; i < ZombieType::NUM_ZOMBIE_TYPES; i++)
		gZombieDefeated[i] = false;
}

void AlmanacPlayerDefeatedZombie(ZombieType theZombieType)
{
	gZombieDefeated[theZombieType] = true;
}
