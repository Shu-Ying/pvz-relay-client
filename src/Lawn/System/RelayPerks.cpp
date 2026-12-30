#include "ZombieElementComponent.h"
#include "ActiveGameConfig.h"
#include "MeteorShowerSideTable.h"
#include "RelayPerks.h"
#include "ScoreModeRules.h"

#include "AttributeResolution.h"
#include "../../GameConstants.h"
#include "../../LawnApp.h"
#include "../Board.h"
#include "PlantStars.h"
#include "Common.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <limits>

namespace
{
constexpr SeedType BonkMasterSeeds[] = { SEED_BONKCHOY };
constexpr SeedType CattailSeeds[] = { SEED_CATTAIL };
constexpr SeedType PeashooterSeeds[] = { SEED_PEASHOOTER };
constexpr SeedType SunflowerSeeds[] = { SEED_SUNFLOWER };
constexpr SeedType WallnutSeeds[] = { SEED_WALLNUT };
constexpr SeedType PotatoMineSeeds[] = { SEED_POTATOMINE };
constexpr SeedType SnowPeaSeeds[] = { SEED_SNOWPEA };
constexpr SeedType RepeaterSeeds[] = { SEED_REPEATER };
constexpr SeedType CherryBombSeeds[] = { SEED_CHERRYBOMB };
constexpr SeedType PuffShroomSeeds[] = { SEED_PUFFSHROOM };
constexpr SeedType SunShroomSeeds[] = { SEED_SUNSHROOM };
constexpr SeedType GraveBusterSeeds[] = { SEED_GRAVEBUSTER };
constexpr SeedType HypnoShroomSeeds[] = { SEED_HYPNOSHROOM };
constexpr SeedType IceShroomSeeds[] = { SEED_ICESHROOM };
constexpr SeedType LilyPadSeeds[] = { SEED_LILYPAD };
constexpr SeedType ThreepeaterSeeds[] = { SEED_THREEPEATER };
constexpr SeedType TangleKelpSeeds[] = { SEED_TANGLEKELP };
constexpr SeedType StarfruitSeeds[] = { SEED_STARFRUIT };
constexpr SeedType CobCannonSeeds[] = { SEED_COBCANNON };
constexpr PlantStarRequirement WallnutArmorRequirement[] = {{SEED_WALLNUT, 3}};
constexpr int MaxSunflowerProductionSpeedPercent = 30;

constexpr RelayPerkDefinition RelayPerks[] = {
	{"stats", "RELAY_PERK_STATS_NAME", "Stats", "RELAY_PERK_STATS", "Plant damage and maximum health each increase by {}%.", RelayPerkEffect::Stats, 10, 0, {}, {}, RelayPerkQuality::None, {10, 15, 20}},
	{"production", "RELAY_PERK_PRODUCTION_NAME", "Production", "RELAY_PERK_PRODUCTION", "Plant sun production and falling sun frequencies each increase by {}%.", RelayPerkEffect::Production, 10, 0, {}, {}, RelayPerkQuality::None, {10, 15, 20}},
	{"haste", "RELAY_PERK_HASTE_NAME", "Haste", "RELAY_PERK_HASTE", "Seed packet cooldown is reduced by {1}% and plant attack speed increases by {0}%.", RelayPerkEffect::Haste, 10, 0, {}, {}, RelayPerkQuality::None, {10, 15, 20}},
	{"intensity", "RELAY_PERK_INTENSITY_NAME", "Intensity", "RELAY_PERK_INTENSITY", "Plant critical hit chance increases by {0} percentage points. Elemental buildup efficiency is increased by {1}%.", RelayPerkEffect::Intensity, 5, 0, {}, {}, RelayPerkQuality::None, {5, 10, 15}},
	{"pea-double-shot", "RELAY_PERK_PEA_DOUBLE_SHOT_NAME", "Double Shot", "RELAY_PERK_PEA_DOUBLE_SHOT", "Peashooters fire two peas at a time.", RelayPerkEffect::PeaDoubleShot, 0, 1, PeashooterSeeds},
	{"pea-chaos-power", "RELAY_PERK_PEA_CHAOS_POWER_NAME", "Chaos Power", "RELAY_PERK_PEA_CHAOS_POWER", "Peashooter peas have a 50% chance to become fire or snow peas.", RelayPerkEffect::PeaChaos, 0, 1, PeashooterSeeds},
	{"sunflower-grow-toward-the-sun", "RELAY_PERK_SUNFLOWER_GROW_TOWARD_THE_SUN_NAME", "Grow Toward the Sun",
	 "RELAY_PERK_SUNFLOWER_GROW_TOWARD_THE_SUN", "Each Sunflower on the lawn gives all Sunflowers +3% sun production speed, up to +30%.",
	 RelayPerkEffect::SunflowerProductionRate, 3, 1, SunflowerSeeds, {}, RelayPerkQuality::Gold},
	{"wallnut-self-repair", "RELAY_PERK_WALLNUT_SELF_REPAIR_NAME", "Self-Repair",
	 "RELAY_PERK_WALLNUT_SELF_REPAIR", "After 4 seconds without taking a hit, Wall-nuts restore 10 armor per second while their armor is intact.",
	 RelayPerkEffect::WallnutSelfRepair, 0, 1, WallnutSeeds, WallnutArmorRequirement, RelayPerkQuality::Gold},
	{"potato-blazing-mine", "RELAY_PERK_POTATO_BLAZING_MINE_NAME", "Blazing Mine",
	 "RELAY_PERK_POTATO_BLAZING_MINE", "Potato Mine blasts deal fire damage and can melt frozen zombies. Scorched ground deals 60 fire damage per second for 6 seconds.",
	 RelayPerkEffect::PotatoBlazingMine, 0, 1, PotatoMineSeeds, {}, RelayPerkQuality::Gold},
	{"snow-pea-icebreaker", "RELAY_PERK_SNOW_PEA_ICEBREAKER_NAME", "Icebreaker",
	 "RELAY_PERK_SNOW_PEA_ICEBREAKER", "Snow Peas deal 25% more damage to slowed or frozen zombies. When an ice pea breaks a frontal shield, it adds 40% to the zombie's freeze meter.",
	 RelayPerkEffect::SnowPeaIcebreaker, 25, 1, SnowPeaSeeds, {}, RelayPerkQuality::Gold},
	{"snow-pea-frost-rail", "RELAY_PERK_SNOW_PEA_FROST_RAIL_NAME", "Frost Rail",
	 "RELAY_PERK_SNOW_PEA_FROST_RAIL", "Snow Peas have a 20% chance to launch an exploding ice lance, guaranteed after 9 misses. Its ice trail gives friendly horizontal shots +30% speed and +15% critical chance.",
	 RelayPerkEffect::SnowPeaFrostRail, 0, 1, SnowPeaSeeds, {}, RelayPerkQuality::Prismatic},
	{"repeater-staggered-volley", "RELAY_PERK_REPEATER_STAGGERED_VOLLEY_NAME", "Staggered Volley",
	 "RELAY_PERK_REPEATER_STAGGERED_VOLLEY", "If every pea in a Repeater volley hits the same zombie, the last pea pierces through once.",
	 RelayPerkEffect::RepeaterStaggeredVolley, 0, 1, RepeaterSeeds, {}, RelayPerkQuality::Gold},
	{"repeater-gatling-rehearsal", "RELAY_PERK_REPEATER_GATLING_REHEARSAL_NAME", "Gatling Rehearsal",
	 "RELAY_PERK_REPEATER_GATLING_REHEARSAL", "Each Repeater gains +3% attack speed per kill, up to +45%. Its next kill upgrades it to a Gatling Pea and keeps the bonus.",
	 RelayPerkEffect::RepeaterGatlingRehearsal, 0, 1, RepeaterSeeds, {}, RelayPerkQuality::Prismatic},
	{"cherry-cheap-powder", "RELAY_PERK_CHERRY_CHEAP_POWDER_NAME", "Cheap Powder",
	 "RELAY_PERK_CHERRY_CHEAP_POWDER", "Cherry Bomb costs 25 less sun.",
	 RelayPerkEffect::CherryCheapPowder, 0, 1, CherryBombSeeds, {}, RelayPerkQuality::Silver},
	{"puff-night-raid", "RELAY_PERK_PUFF_NIGHT_RAID_NAME", "Night Raid",
	 "RELAY_PERK_PUFF_NIGHT_RAID", "Puff-shroom gains 1 tile of range and +20% attack speed.",
	 RelayPerkEffect::PuffNightRaid, 20, 1, PuffShroomSeeds, {}, RelayPerkQuality::Silver},
	{"sun-shroom-colony-resonance", "RELAY_PERK_SUN_SHROOM_COLONY_RESONANCE_NAME", "Colony Resonance",
	 "RELAY_PERK_SUN_SHROOM_COLONY_RESONANCE", "Mature Sun-shrooms produce 5 extra sun. After every 6 mature sun drops, each teammate gets 15 sun. If alone, you get it.",
	 RelayPerkEffect::SunShroomColonyResonance, 0, 1, SunShroomSeeds, {}, RelayPerkQuality::Gold},
	{"grave-buster-bone-conversion", "RELAY_PERK_GRAVE_BUSTER_BONE_CONVERSION_NAME", "Bone Conversion",
	 "RELAY_PERK_GRAVE_BUSTER_BONE_CONVERSION", "After eating a grave, grow a random plant on its tile, including plants you haven't unlocked.",
	 RelayPerkEffect::GraveBusterBoneConversion, 0, 1, GraveBusterSeeds, {}, RelayPerkQuality::Gold},
	{"hypno-shroom-genetic-mutation", "RELAY_PERK_HYPNO_SHROOM_GENETIC_MUTATION_NAME", "Genetic Mutation",
	 "RELAY_PERK_HYPNO_SHROOM_GENETIC_MUTATION", "Hypno-shroom costs 45 more sun and takes 25 more seconds to recharge. Its hypnotized zombie becomes a Football, Gargantuar, Tall-nut, or Jalapeno Zombie at random.",
	 RelayPerkEffect::HypnoShroomGeneticMutation, 0, 1, HypnoShroomSeeds, {}, RelayPerkQuality::Prismatic},
	{"ice-shroom-absolute-zero", "RELAY_PERK_ICE_SHROOM_ABSOLUTE_ZERO_NAME", "Absolute Zero",
	 "RELAY_PERK_ICE_SHROOM_ABSOLUTE_ZERO", "Ice-shroom slows zombies and adds 20% freeze meter per second for 5 seconds, then deals 500 ice damage across the lawn and adds 0% freeze meter on that hit.",
	 RelayPerkEffect::IceShroomAbsoluteZero, 0, 1, IceShroomSeeds, {}, RelayPerkQuality::Gold},
	{"ice-shroom-glacial-epoch", "RELAY_PERK_ICE_SHROOM_GLACIAL_EPOCH_NAME", "Glacial Epoch",
	 "RELAY_PERK_ICE_SHROOM_GLACIAL_EPOCH", "Ice-shroom also affects every teammate's lawn.",
	 RelayPerkEffect::IceShroomGlacialEpoch, 0, 1, IceShroomSeeds, {}, RelayPerkQuality::Prismatic},
	{"lily-pad-water-supply", "RELAY_PERK_LILY_PAD_WATER_SUPPLY_NAME", "Water Supply",
	 "RELAY_PERK_LILY_PAD_WATER_SUPPLY", "Plants on Lily Pads gain +15% attack speed.",
	 RelayPerkEffect::LilyPadWaterSupply, 15, 1, LilyPadSeeds, {}, RelayPerkQuality::Silver},
	{"threepeater-lightweight", "RELAY_PERK_THREEPEATER_LIGHTWEIGHT_NAME", "Lightweight Upgrade",
	 "RELAY_PERK_THREEPEATER_LIGHTWEIGHT", "Threepeater costs 25 less sun.",
	 RelayPerkEffect::ThreepeaterLightweight, 0, 1, ThreepeaterSeeds, {}, RelayPerkQuality::Silver},
	{"tangle-kelp-cheap-weed", "RELAY_PERK_TANGLE_KELP_CHEAP_WEED_NAME", "Cheap Kelp",
	 "RELAY_PERK_TANGLE_KELP_CHEAP_WEED", "Tangle Kelp costs 10 less sun.",
	 RelayPerkEffect::TangleKelpCheapWeed, 0, 1, TangleKelpSeeds, {}, RelayPerkQuality::Silver},
	{"starfruit-starlight", "RELAY_PERK_STARFRUIT_STARLIGHT_NAME", "Starlight",
	 "RELAY_PERK_STARFRUIT_STARLIGHT", "Starfruit shots bounce off every edge except the zombie entrance. They keep bouncing until they hit a zombie or leave through that edge.",
	 RelayPerkEffect::StarfruitStarlight, 0, 1, StarfruitSeeds, {}, RelayPerkQuality::Gold},
	{"execute", "RELAY_PERK_EXECUTE_NAME", "Execute",
	 "RELAY_PERK_EXECUTE", "Plant attacks that damage a zombie's body execute it if the hit leaves it below 5% of its maximum body health.",
	 RelayPerkEffect::Execute, 0, 1, {}, {}, RelayPerkQuality::Gold},
	{"tap-dance", "RELAY_PERK_TAP_DANCE_NAME", "Tap Dance",
	 "RELAY_PERK_TAP_DANCE", "Each plant gains +1% attack speed per damaging hit, including hits on armor. Each plant loses its stacks after 5 seconds without a hit.",
	 RelayPerkEffect::TapDance, 0, 1, {}, {}, RelayPerkQuality::Prismatic},
	{"hoarding", "RELAY_PERK_HOARDING_NAME", "Hoarding",
	 "RELAY_PERK_HOARDING", "Every {0}s, collect all sun and money on your lawn. Money collected this way is worth {1}% more.",
	 RelayPerkEffect::Hoarding, 0, 1, {}, {}, RelayPerkQuality::Gold},
	{"final-execution", "RELAY_PERK_FINAL_EXECUTION_NAME", "Final Execution",
	 "RELAY_PERK_FINAL_EXECUTION", "Direct damage -10%. Hits past shields add a Death Mark (+1% execute threshold, cap 35% or 18% for elites and giants). Executes blast 3x3 for 15% of the victim's max HP.",
	 RelayPerkEffect::FinalExecution, 0, 1, {}, {}, RelayPerkQuality::Prismatic},
	{"cob-cannon-compression", "RELAY_PERK_COB_CANNON_COMPRESSION_NAME", "Compression",
	 "RELAY_PERK_COB_CANNON_COMPRESSION", "Cob Cannons now occupy only one tile.",
	 RelayPerkEffect::CobCannonCompression, 0, 1, CobCannonSeeds, {}, RelayPerkQuality::Prismatic},
	{"chosen-one", "RELAY_PERK_CHOSEN_ONE_NAME", "The Chosen One",
	 "RELAY_PERK_CHOSEN_ONE", "Each battle, one random seed slot becomes Chosen. Plants from that slot gain +{0}% health, attack speed, damage, projectile speed and production speed, plus {0} percentage points of critical chance, and that slot has {1}% less cooldown.",
	 RelayPerkEffect::ChosenOne, 0, 1, {}, {}, RelayPerkQuality::Prismatic},
	{"bottomless-pocket", "RELAY_PERK_BOTTOMLESS_POCKET_NAME", "Bottomless Pocket",
	 "RELAY_PERK_BOTTOMLESS_POCKET", "Gain 1 extra seed slot.",
	 RelayPerkEffect::BottomlessPocket, 0, 1, {}, {}, RelayPerkQuality::Prismatic},
	{"slot-machine", "RELAY_PERK_SLOT_MACHINE_NAME", "Slot Machine",
	 "RELAY_PERK_SLOT_MACHINE", "The first {1} slots reroll after planting or {4:g}s ready and idle. Plants gain +{0}% damage, cooldown is {2}% shorter, and sun costs {3}% less.",
	 RelayPerkEffect::SlotMachine, 10, 1, {}, {}, RelayPerkQuality::None, {10, 15, 20}},
	{"transmutation", "RELAY_PERK_TRANSMUTATION_NAME", "Transmutation",
	 "RELAY_PERK_TRANSMUTATION_GOLD", "Transform into a random Prismatic augment.",
	 RelayPerkEffect::Transmutation, 0, 1, {}, {}, RelayPerkQuality::None},
	{"family-pea-burn", "RELAY_PERK_FAMILY_PEA_BURN_NAME", "Pea Family: Burn",
	 "RELAY_PERK_FAMILY_PEA_BURN", "Pea family attacks apply burn in place of their native element.",
	 RelayPerkEffect::FamilyElement, 8, 1, {}, {}, RelayPerkQuality::Gold, {}, PlantFamily::Pea, ElementType::Fire},
	{"family-pea-poison", "RELAY_PERK_FAMILY_PEA_POISON_NAME", "Pea Family: Poison",
	 "RELAY_PERK_FAMILY_PEA_POISON", "Pea family attacks apply poison in place of their native element.",
	 RelayPerkEffect::FamilyElement, 8, 1, {}, {}, RelayPerkQuality::Gold, {}, PlantFamily::Pea, ElementType::Poison},
	{"family-pea-freeze", "RELAY_PERK_FAMILY_PEA_FREEZE_NAME", "Pea Family: Freeze",
	 "RELAY_PERK_FAMILY_PEA_FREEZE", "Pea family attacks apply freeze in place of their native element.",
	 RelayPerkEffect::FamilyElement, 8, 1, {}, {}, RelayPerkQuality::Gold, {}, PlantFamily::Pea, ElementType::Ice},
	{"family-pea-shock", "RELAY_PERK_FAMILY_PEA_SHOCK_NAME", "Pea Family: Shock",
	 "RELAY_PERK_FAMILY_PEA_SHOCK", "Pea family attacks apply shock in place of their native element.",
	 RelayPerkEffect::FamilyElement, 8, 1, {}, {}, RelayPerkQuality::Gold, {}, PlantFamily::Pea, ElementType::Shock},
	{"family-pea-barrage", "RELAY_PERK_FAMILY_PEA_BARRAGE_NAME", "Pea Family: Ground-Skimming Impact",
	 "RELAY_PERK_FAMILY_PEA_BARRAGE", "Pea crit +{0}%. Critical shots skim the ground and hit up to {2} targets. Waves hit other zombies within {3} tiles for {1}% / {4}% / {5}% of crit damage on the first / second / later hits per shot.",
	 RelayPerkEffect::FamilyCritical, 40, 1, {}, {}, RelayPerkQuality::Prismatic, {}, PlantFamily::Pea},
	{"family-lobber-burn", "RELAY_PERK_FAMILY_LOBBER_BURN_NAME", "Lobber Family: Burn",
	 "RELAY_PERK_FAMILY_LOBBER_BURN", "Lobber family attacks apply burn in place of their native element.",
	 RelayPerkEffect::FamilyElement, 20, 1, {}, {}, RelayPerkQuality::Gold, {}, PlantFamily::Lobber, ElementType::Fire},
	{"family-lobber-poison", "RELAY_PERK_FAMILY_LOBBER_POISON_NAME", "Lobber Family: Poison",
	 "RELAY_PERK_FAMILY_LOBBER_POISON", "Lobber family attacks apply poison in place of their native element.",
	 RelayPerkEffect::FamilyElement, 20, 1, {}, {}, RelayPerkQuality::Gold, {}, PlantFamily::Lobber, ElementType::Poison},
	{"family-lobber-freeze", "RELAY_PERK_FAMILY_LOBBER_FREEZE_NAME", "Lobber Family: Freeze",
	 "RELAY_PERK_FAMILY_LOBBER_FREEZE", "Lobber family attacks apply freeze in place of their native element.",
	 RelayPerkEffect::FamilyElement, 20, 1, {}, {}, RelayPerkQuality::Gold, {}, PlantFamily::Lobber, ElementType::Ice},
	{"family-lobber-shock", "RELAY_PERK_FAMILY_LOBBER_SHOCK_NAME", "Lobber Family: Shock",
	 "RELAY_PERK_FAMILY_LOBBER_SHOCK", "Lobber family attacks apply shock in place of their native element.",
	 RelayPerkEffect::FamilyElement, 20, 1, {}, {}, RelayPerkQuality::Gold, {}, PlantFamily::Lobber, ElementType::Shock},
	{"family-lobber-meteor-rain", "RELAY_PERK_FAMILY_LOBBER_METEOR_RAIN_NAME", "Lobber Family: Meteor Rain",
	 "RELAY_PERK_FAMILY_LOBBER_METEOR_RAIN",
	 "Lobber attack speed +{0}%. Every {1} attacks triggers Barrage (+1 extra lob per +{2}% bonus speed, {3}% dmg), with a chance to drop {5} mini meteors.",
	 RelayPerkEffect::LobberMeteorShower, 50, 1, {}, {}, RelayPerkQuality::Prismatic, {}, PlantFamily::Lobber},
	{"family-mushroom-burn", "RELAY_PERK_FAMILY_MUSHROOM_BURN_NAME", "Mushroom Family: Burn",
	 "RELAY_PERK_FAMILY_MUSHROOM_BURN", "Mushroom family attacks apply burn in place of their native element.",
	 RelayPerkEffect::FamilyElement, 6, 1, {}, {}, RelayPerkQuality::Gold, {}, PlantFamily::Mushroom, ElementType::Fire},
	{"family-mushroom-freeze", "RELAY_PERK_FAMILY_MUSHROOM_FREEZE_NAME", "Mushroom Family: Freeze",
	 "RELAY_PERK_FAMILY_MUSHROOM_FREEZE", "Mushroom family attacks apply freeze in place of their native element.",
	 RelayPerkEffect::FamilyElement, 6, 1, {}, {}, RelayPerkQuality::Gold, {}, PlantFamily::Mushroom, ElementType::Ice},
	{"family-mushroom-shock", "RELAY_PERK_FAMILY_MUSHROOM_SHOCK_NAME", "Mushroom Family: Shock",
	 "RELAY_PERK_FAMILY_MUSHROOM_SHOCK", "Mushroom family attacks apply shock in place of their native element.",
	 RelayPerkEffect::FamilyElement, 6, 1, {}, {}, RelayPerkQuality::Gold, {}, PlantFamily::Mushroom, ElementType::Shock},
	{"family-mushroom-spore-burst", "RELAY_PERK_FAMILY_MUSHROOM_SPORE_BURST_NAME", "Mushroom Family: Spore Burst",
	 "RELAY_PERK_FAMILY_MUSHROOM_SPORE_BURST", "Mushroom crit +{0}%. Crits release a spore ring. Damage by targets within {4} tiles at release: 0-1 = {1}%, 2 = {2}%, 3+ = {3}%.",
	 RelayPerkEffect::FamilyCritical, 45, 1, {}, {}, RelayPerkQuality::Prismatic, {}, PlantFamily::Mushroom},
	{"wallnut-thorns", "RELAY_PERK_WALLNUT_THORNS_NAME", "Thorn Armor",
	 "RELAY_PERK_WALLNUT_THORNS", "After taking {0} damage, Wall-nut deals {2} area damage up to {1} tile(s) ahead. Internal cooldown: {3}s. Each hit can trigger this at most once.",
	 RelayPerkEffect::WallnutThorns, 0, 1, WallnutSeeds, {}, RelayPerkQuality::Gold},
	{"super-glove", "RELAY_PERK_SUPER_GLOVE_NAME", "Super Glove",
	 "RELAY_PERK_SUPER_GLOVE", "Gain a separate glove slot beside the shovel. Move a plant and its Pumpkin to a valid tile. Cooldown: {0}s. Unbound by default. Set a key in Keyboard Shortcuts.",
	 RelayPerkEffect::SuperGlove, 0, 1, {}, {}, RelayPerkQuality::Prismatic},
	{"critical-rhythm", "RELAY_PERK_CRITICAL_RHYTHM_NAME", "Critical Rhythm",
	 "RELAY_PERK_CRITICAL_RHYTHM", "Plants gain {0} percentage points of critical chance. Each critical hit or critical sun production grants that plant {1}% attack and production speed, up to {2} stacks. All stacks expire after {3}s without a critical.",
	 RelayPerkEffect::CriticalRhythm, 0, 1, {}, {}, RelayPerkQuality::Gold},
	{"slow-tempo", "RELAY_PERK_SLOW_TEMPO_NAME", "Slow Tempo",
	 "RELAY_PERK_SLOW_TEMPO", "Plant projectiles fly {0}% slower and deal {1}% more damage.",
	 RelayPerkEffect::SlowTempo, 0, 1, {}, {}, RelayPerkQuality::Gold},
	{"double_magazine", "RELAY_PERK_DOUBLE_MAGAZINE_NAME", "Double Magazine",
	 "RELAY_PERK_DOUBLE_MAGAZINE", "Your second-to-last slot stores up to {0} charges. Once ready, it can keep charging another use in the background.",
	 RelayPerkEffect::DoubleMagazine, 0, 1, {}, {}, RelayPerkQuality::Gold},
	{"reserve", "RELAY_PERK_RESERVE_NAME", "Reserve",
	 "RELAY_PERK_RESERVE", "+{0} starting sun each stage. Gain {1} extra sun when each flag wave arrives.",
	 RelayPerkEffect::Reserve, 25, 0, {}, {}, RelayPerkQuality::None, {25, 50, 100}},
	{"score_root_recycle_silver", "RELAY_PERK_SCORE_ROOT_RECYCLE_SILVER_NAME", "Root Recycle · Silver",
	 "RELAY_PERK_SCORE_ROOT_RECYCLE_SILVER", "At the end of Stages 1–3, recover {0}% of surviving plants' paid sun into the next stage.",
	 RelayPerkEffect::ScoreRootRecycleSilver, 0, 1, {}, {}, RelayPerkQuality::Silver},
	{"score_root_recycle_gold", "RELAY_PERK_SCORE_ROOT_RECYCLE_GOLD_NAME", "Root Recycle · Gold",
	 "RELAY_PERK_SCORE_ROOT_RECYCLE_GOLD", "At the end of Stages 1–3, recover {0}% of surviving plants' paid sun into the next stage (stacks additively with Silver up to 30%).",
	 RelayPerkEffect::ScoreRootRecycleGold, 0, 1, {}, {}, RelayPerkQuality::Gold},
	{"score_sun_compound", "RELAY_PERK_SCORE_SUN_COMPOUND_NAME", "Sun Compound",
	 "RELAY_PERK_SCORE_SUN_COMPOUND", "At the end of Stages 1–3, gain {0}% bonus interest on unspent carryover sun (up to {1} sun per stage).",
	 RelayPerkEffect::ScoreSunCompound, 0, 1, {}, {}, RelayPerkQuality::Gold},
	{"score_rush_horn", "RELAY_PERK_SCORE_RUSH_HORN_NAME", "Rush Horn",
	 "RELAY_PERK_SCORE_RUSH_HORN", "Calling waves early grants +{0} extra sun and adds +{1:.2f}x to the 15s rush score multiplier tier.",
	 RelayPerkEffect::ScoreRushHorn, 0, 1, {}, {}, RelayPerkQuality::Gold},
	{"score_frugal_reroll", "RELAY_PERK_SCORE_FRUGAL_REROLL_NAME", "Frugal Reroll",
	 "RELAY_PERK_SCORE_FRUGAL_REROLL", "Gain {0} free single-slot refreshes each stage prep (0 coins, 0 sun, without raising refresh cost tiers).",
	 RelayPerkEffect::ScoreFrugalReroll, 0, 1, {}, {}, RelayPerkQuality::Silver},
    {"cattail-magic", "RELAY_PERK_CATTAIL_MAGIC_NAME", "Magic Cat",
     "RELAY_PERK_CATTAIL_MAGIC", "Cattails gain +{}% attack speed and fire random projectiles, with a 1% chance of a cob cannon projectile.",
     RelayPerkEffect::CattailMagic, 20, 1, CattailSeeds, {}, RelayPerkQuality::Gold},
    {"bonk-master", "RELAY_PERK_BONK_MASTER_NAME", "Kung Fu Master",
     "RELAY_PERK_BONK_MASTER", "Bonk Choy gains +200 maximum health, +{}% attack speed, 5% energy per successful strike, and area uppercuts with half-tile knockback.",
     RelayPerkEffect::BonkMaster, 25, 1, BonkMasterSeeds, {}, RelayPerkQuality::Prismatic},
    {"flower-discount", "RELAY_PERK_FLOWER_DISCOUNT_NAME", "Magic Touch",
     "RELAY_PERK_FLOWER_DISCOUNT", "After planting a paid plant at its original cost, the next paid plant planted at its original cost costs {} less sun.",
     RelayPerkEffect::FlowerDiscount, 15, 1, {}, {}, RelayPerkQuality::None, {0, 15, 25}},

};

bool IsUniqueReserve(const RelayPerkDefinition& thePerk)
{
	return thePerk.effect == RelayPerkEffect::Reserve &&
		ActiveGameConfig::Flag("perks.reserve.uniquePerQuality", true);
}

int SecondaryPerkPercent(const RelayPerkDefinition& thePerk, RelayPerkQuality theQuality)
{
	const auto aTier = static_cast<size_t>(theQuality);
	if (aTier < 1 || aTier > 3)
		return 0;
	const auto aKey = std::to_string(aTier);
	constexpr std::array aCooldown{7, 10, 15};
	constexpr std::array anElement{10, 20, 30};
	if (thePerk.effect == RelayPerkEffect::Haste)
		return RelayPerkNumber(thePerk.id, "cooldownReducePercent." + aKey, aCooldown[aTier - 1], 0, 99);
	return RelayPerkNumber(thePerk.id, "elementBuildupPercent." + aKey, anElement[aTier - 1], 0, 100);
}

RelaySlotMachineBonus SlotMachineBonusForQuality(const RelayPerkDefinition& thePerk, RelayPerkQuality theQuality)
{
	constexpr std::array aCooldownPercents{20, 35, 50};
	constexpr std::array aDiscountPercents{30, 40, 50};
	constexpr std::array aIdleSeconds{45.0, 35.0, 25.0};
	constexpr std::array aJackpotPercents{0, 0, 5};
	const auto aTier = static_cast<std::size_t>(theQuality);
	if (aTier == 0 || aTier > aCooldownPercents.size())
		return {};
	const auto aTierKey = std::to_string(aTier);
	return {thePerk.Percent(theQuality),
		RelayPerkNumber(thePerk.id, "cooldownReducePercent." + aTierKey, aCooldownPercents[aTier - 1], 0, 99),
		RelayPerkNumber(thePerk.id, "sunDiscountPercent." + aTierKey, aDiscountPercents[aTier - 1], 0, 100),
		RelayPerkNumber(thePerk.id, "slotCount." + aTierKey, static_cast<int>(aTier), 1, 3),
		static_cast<int>(std::lround(100.0 * ActiveGameConfig::Number(
			"perks.slot-machine.idleRerollSeconds." + aTierKey, aIdleSeconds[aTier - 1], 0.01, 600.0))),
		RelayPerkNumber(thePerk.id, "purplePityPlantings." + aTierKey, 0, 0, 100),
		RelayPerkNumber(thePerk.id, "jackpotPercent." + aTierKey, aJackpotPercents[aTier - 1], 0, 100)};
}

constexpr bool IsFlagEffect(RelayPerkEffect theEffect)
{
	return theEffect == RelayPerkEffect::DoubleMagazine || theEffect == RelayPerkEffect::PeaDoubleShot || theEffect == RelayPerkEffect::PeaChaos ||
		theEffect == RelayPerkEffect::RepeaterStaggeredVolley || theEffect == RelayPerkEffect::RepeaterGatlingRehearsal ||
		theEffect == RelayPerkEffect::WallnutSelfRepair || theEffect == RelayPerkEffect::WallnutThorns ||
		theEffect == RelayPerkEffect::PotatoBlazingMine ||
		theEffect == RelayPerkEffect::CherryCheapPowder || theEffect == RelayPerkEffect::SunShroomColonyResonance ||
		theEffect == RelayPerkEffect::GraveBusterBoneConversion || theEffect == RelayPerkEffect::HypnoShroomGeneticMutation ||
		theEffect == RelayPerkEffect::IceShroomAbsoluteZero || theEffect == RelayPerkEffect::IceShroomGlacialEpoch ||
		theEffect == RelayPerkEffect::ThreepeaterLightweight || theEffect == RelayPerkEffect::TangleKelpCheapWeed ||
		theEffect == RelayPerkEffect::StarfruitStarlight || theEffect == RelayPerkEffect::Execute ||
		theEffect == RelayPerkEffect::TapDance || theEffect == RelayPerkEffect::Hoarding ||
		theEffect == RelayPerkEffect::FinalExecution || theEffect == RelayPerkEffect::CobCannonCompression ||
		theEffect == RelayPerkEffect::ChosenOne || theEffect == RelayPerkEffect::SnowPeaFrostRail ||
		theEffect == RelayPerkEffect::SuperGlove || theEffect == RelayPerkEffect::CriticalRhythm ||
		theEffect == RelayPerkEffect::SlowTempo || theEffect == RelayPerkEffect::BottomlessPocket ||
		theEffect == RelayPerkEffect::ScoreRootRecycleSilver || theEffect == RelayPerkEffect::ScoreRootRecycleGold ||
		theEffect == RelayPerkEffect::ScoreSunCompound || theEffect == RelayPerkEffect::ScoreRushHorn ||
		theEffect == RelayPerkEffect::ScoreFrugalReroll;
}

constexpr bool ValidRelayPerkDefinitions()
{
	for (const auto& aPerk : RelayPerks)
	{
		if (aPerk.id.empty() || aPerk.id.size() > 64 || aPerk.id == "-" || aPerk.percentPerLevel < 0 || aPerk.maxLevel < 0 ||
			!std::ranges::all_of(aPerk.id, [](char theChar) {
				return (theChar >= 'a' && theChar <= 'z') || (theChar >= '0' && theChar <= '9') || theChar == '-' || theChar == '_';
			}))
			return false;
		const bool aTransmutation = aPerk.effect == RelayPerkEffect::Transmutation;
		if (!aTransmutation && !IsFlagEffect(aPerk.effect) && aPerk.percentPerLevel == 0)
			return false;
		if ((aPerk.effect == RelayPerkEffect::FallingSunRate && !aPerk.plants.empty()) ||
			(aPerk.effect == RelayPerkEffect::SeedCooldown && aPerk.percentPerLevel > 100))
			return false;
		if (aPerk.IsCommon() && !aTransmutation && (IsFlagEffect(aPerk.effect) ||
			!std::ranges::all_of(aPerk.qualityPercents, [&](int thePercent) {
				return thePercent >= 0 && (aPerk.effect != RelayPerkEffect::SeedCooldown || thePercent <= 100);
			}) ||
			std::ranges::none_of(aPerk.qualityPercents, [](int thePercent) { return thePercent > 0; })))
			return false;
		if (std::ranges::count(RelayPerks, aPerk.id, &RelayPerkDefinition::id) != 1)
			return false;
		for (const auto& aRequirement : aPerk.starRequirements)
		{
			if (aRequirement.stars < 1 || aRequirement.stars > 3)
				return false;
		}
	}
	return true;
}

static_assert(ValidRelayPerkDefinitions());

bool MatchesPlant(const RelayPerkDefinition& thePerk, SeedType thePlant)
{
	if (thePerk.family != PlantFamily::None)
		return GetPlantFamily(thePlant) == thePerk.family;
	return thePerk.plants.empty() ||
		(thePlant != SEED_NONE && std::ranges::find(thePerk.plants, thePlant) != thePerk.plants.end());
}
}

std::string RelayPerkTitle(LawnApp* app, const RelayPerkDefinition& perk, RelayPerkQuality quality, bool transformed)
{
	std::string title = app->GetString(perk.nameKey, perk.name);
	if (perk.IsCommon())
	{
		switch (quality)
		{
		case RelayPerkQuality::Silver: title += app->GetString("RELAY_AUGMENT_SHORT_SILVER", "·S"); break;
		case RelayPerkQuality::Gold: title += app->GetString("RELAY_AUGMENT_SHORT_GOLD", "·G"); break;
		case RelayPerkQuality::Prismatic: title += app->GetString("RELAY_AUGMENT_SHORT_PRISMATIC", "·P"); break;
		default: break;
		}
	}
	if (transformed)
		title += " " + app->GetString("RELAY_TRANSMUTATION_MARK", "(Transmuted)");
	return title;
}

std::string FormatTiles(int thePixels)
{
	const long long tenths = std::llround(
		static_cast<double>(thePixels) * 10.0 / static_cast<double>(LAWN_TILE_WIDTH));
	if (tenths == 0)
		return "0";
	const bool negative = tenths < 0;
	const unsigned long long absTenths = static_cast<unsigned long long>(negative ? -tenths : tenths);
	const unsigned long long whole = absTenths / 10;
	const unsigned long long frac = absTenths % 10;
	std::string out;
	if (negative)
		out.push_back('-');
	out += std::to_string(whole);
	if (frac != 0)
	{
		out.push_back('.');
		out.push_back(static_cast<char>('0' + frac));
	}
	return out;
}

std::string RelayQualityLabel(LawnApp* theApp, RelayPerkQuality theQuality)
{
	switch (theQuality)
	{
	case RelayPerkQuality::Silver: return theApp->GetString("RELAY_AUGMENT_SILVER", "Silver");
	case RelayPerkQuality::Gold: return theApp->GetString("RELAY_AUGMENT_GOLD", "Gold");
	case RelayPerkQuality::Prismatic: return theApp->GetString("RELAY_AUGMENT_PRISMATIC", "Prismatic");
	default: return {};
	}
}

std::string RelayPerkDescription(LawnApp* theApp, const RelayPerkDefinition& thePerk, RelayPerkQuality theQuality)
{
	if (thePerk.effect == RelayPerkEffect::Transmutation)
	{
		if (theQuality == RelayPerkQuality::Silver)
			return theApp->GetString("RELAY_PERK_TRANSMUTATION_SILVER", "Transform into a random Gold augment.");
		if (theQuality == RelayPerkQuality::Prismatic)
			return theApp->GetString("RELAY_PERK_TRANSMUTATION_PRISMATIC", "Transform into two different random augments, each with a random quality.");
		return theApp->GetString(thePerk.descriptionKey, thePerk.description);
	}
	const auto aText = theApp->GetString(thePerk.descriptionKey, thePerk.description);
	if (thePerk.effect == RelayPerkEffect::SlotMachine)
	{
		const auto aBonus = SlotMachineBonusForQuality(thePerk, theQuality);
		const double anIdleSeconds = aBonus.idleTicks / 100.0;
		const std::string_view aFormat = aText.find("{4:g}") == std::string::npos ? thePerk.description : std::string_view(aText);
		auto aDescription = std::vformat(aFormat, std::make_format_args(aBonus.damagePercent, aBonus.slotCount,
			aBonus.cooldownReducePercent, aBonus.sunDiscountPercent, anIdleSeconds));
		aDescription += " " + theApp->GetString("RELAY_PERK_SLOT_MACHINE_POOL",
			"Rolls use the full Almanac, and upgrade plants can be planted directly.");
		if (aBonus.purplePityPlantings > 0)
			aDescription += " " + std::vformat(theApp->GetString("RELAY_PERK_SLOT_MACHINE_PITY",
				"Every {} plantings in these slots guarantee an upgrade card on the resulting roll."),
				std::make_format_args(aBonus.purplePityPlantings));
		if (aBonus.jackpotPercent > 0)
			aDescription += " " + std::vformat(theApp->GetString("RELAY_PERK_SLOT_MACHINE_JACKPOT",
				"Each roll independently has a {}% chance at 777 (0 sun for this card)."),
				std::make_format_args(aBonus.jackpotPercent));
		return aDescription;
	}
	if (thePerk.effect == RelayPerkEffect::LobberMeteorShower)
	{
		const auto r = MeteorShowerSideTable::GetMeteorShowerRules();
		const bool aHasShortFields =
			aText.find("{0}") != std::string::npos &&
			aText.find("{1}") != std::string::npos &&
			aText.find("{2}") != std::string::npos &&
			aText.find("{3}") != std::string::npos &&
			aText.find("{5}") != std::string::npos;
		const std::string_view aFormat = aHasShortFields
			? std::string_view(aText) : std::string_view(thePerk.description);
		return std::vformat(aFormat, std::make_format_args(
			r.attackSpeedBonusPercent,
			r.barrageEveryNAttacks,
			r.extraLobPerAttackSpeedPercent,
			r.barrageDamagePercent,
			r.barrageControlAndElementPercent,
			r.meteorDropCount,
			r.meteorDamagePercent,
			r.meteorControlAndElementPercent,
			r.meteorBaseChancePercent,
			r.meteorBaseChanceStepPer50SpeedPercent,
			r.meteorMissBonusPercent));
	}
	if (thePerk.effect == RelayPerkEffect::FamilyCritical)
	{
		const int aPercent = RelayPerkNumber(thePerk.id, "damagePercent", thePerk.percentPerLevel, 0, 100);
		const int aCritRate = RelayPerkNumber(thePerk.id, "critRatePercent",
			thePerk.family == PlantFamily::Pea ? 35 : 25, 0, 100);
		if (thePerk.family == PlantFamily::Pea)
		{
			const auto rules = GetPeaBarrageRules();
			const int hits = rules.pierceCount + 1;
			const std::string radiusTiles = FormatTiles(rules.radiusPx);
			const double second = aPercent * rules.secondHitPercent / 100.0;
			const double later = aPercent * rules.laterHitPercent / 100.0;
			const auto format = aText.find("{5}") == std::string::npos ? thePerk.description : std::string_view(aText);
			return std::vformat(format, std::make_format_args(aCritRate, aPercent, hits, radiusTiles, second, later));
		}
		if (thePerk.family == PlantFamily::Mushroom)
		{
			const int solo = aPercent * RelayPerkNumber(thePerk.id, "soloMultiplier", 4, 1, 100);
			const int pair = aPercent * RelayPerkNumber(thePerk.id, "pairMultiplier", 2, 1, 100);
			const int crowd = aPercent * RelayPerkNumber(thePerk.id, "crowdMultiplier", 1, 1, 100);
			const int radius = RelayPerkNumber(thePerk.id, "radiusPx", 170, 1, 1000);
			const std::string radiusTiles = FormatTiles(radius);
			const auto format = aText.find("{4}") == std::string::npos ? thePerk.description : std::string_view(aText);
			return std::vformat(format, std::make_format_args(aCritRate, solo, pair, crowd, radiusTiles));
		}
		return std::vformat(aText.find("{0}") == std::string::npos || aText.find("{1}") == std::string::npos ?
			thePerk.description : std::string_view(aText), std::make_format_args(aCritRate, aPercent));
	}
	if (thePerk.effect == RelayPerkEffect::WallnutThorns)
	{
		const auto aRules = GetWallnutThornsRules();
		const double aCooldownSeconds = aRules.cooldownTicks / 100.0;
		const std::string_view aFormat = aText.find("{0}") != std::string::npos && aText.find("{1}") != std::string::npos &&
			aText.find("{2}") != std::string::npos && aText.find("{3}") != std::string::npos ? std::string_view(aText) : thePerk.description;
		return std::vformat(aFormat, std::make_format_args(aRules.damageThreshold, aRules.rangeTiles, aRules.damage, aCooldownSeconds));
	}
	const auto aFormatRules = [&](auto... theValues) {
		bool aHasFields = true;
		for (size_t i = 0; i < sizeof...(theValues); ++i)
			aHasFields &= aText.find(std::format("{{{}}}", i)) != std::string::npos;
		return std::vformat(aHasFields ? std::string_view(aText) : thePerk.description, std::make_format_args(theValues...));
	};
	switch (thePerk.effect)
	{
	case RelayPerkEffect::Reserve:
	{
		const int initial = thePerk.Percent(theQuality);
		const int tier = std::clamp(static_cast<int>(theQuality), 1, 3);
		const int supply = RelayPerkNumber(thePerk.id, "flagSun." + std::to_string(tier), 50 * tier, 0, 9990);
		std::string text = supply == 0
			? std::vformat(theApp->GetString("RELAY_PERK_RESERVE_OPENING_ONLY", "+{0} starting sun each stage."), std::make_format_args(initial))
			: aFormatRules(initial, supply);
		if (IsUniqueReserve(thePerk))
			text += theApp->GetString("RELAY_PERK_RESERVE_UNIQUE_PER_QUALITY", " Once per quality.");
		return text;
	}
	case RelayPerkEffect::DoubleMagazine:
		return aFormatRules(RelayPerkNumber(thePerk.id, "max_charges", 2, 1, 2));
	case RelayPerkEffect::SuperGlove:
		return aFormatRules(SuperGloveCooldownTicks() / 100.0);
	case RelayPerkEffect::Hoarding:
		if (theApp->IsRelayScoreMode())
		{
			const double anInterval = RelayPerkNumber(thePerk.id, "intervalTicks", 300, 1, 10000) / 100.0;
			const int aBonus = ScoreModeRules::HoardingCoinBonusPercent();
			return std::vformat(theApp->GetString("RELAY_PERK_HOARDING_SCORE",
				"Every {0}s, collect all sun and money on your lawn. In Score Mode, all money you collect is worth {1}% more."),
				std::make_format_args(anInterval, aBonus));
		}
		return aFormatRules(RelayPerkNumber(thePerk.id, "intervalTicks", 300, 1, 10000) / 100.0,
			RelayPerkNumber(thePerk.id, "moneyBonusPercent", 10, 0, 1000));
	case RelayPerkEffect::ChosenOne:
		return aFormatRules(RelayPerkNumber(thePerk.id, "bonusPercent", ChosenOneRules::BonusPercent, 0, 1000),
			RelayPerkNumber(thePerk.id, "cooldownReducePercent", 15, 0, 99));
	case RelayPerkEffect::CriticalRhythm:
		return aFormatRules(RelayPerkNumber(thePerk.id, "critRatePercent", 15, 0, 100),
			RelayPerkNumber(thePerk.id, "speedPercentPerStack", 5, 0, 100),
			RelayPerkNumber(thePerk.id, "maxStacks", 5, 1, 100),
			RelayPerkNumber(thePerk.id, "durationTicks", 500, 1, 10000) / 100.0);
	case RelayPerkEffect::SlowTempo:
		return aFormatRules(RelayPerkNumber(thePerk.id, "flightSlowPercent", 20, 0, 99),
			RelayPerkNumber(thePerk.id, "damagePercent", 20, 0, 1000));
	case RelayPerkEffect::ScoreRootRecycleSilver:
		return aFormatRules(RelayPerkNumber(thePerk.id, "recyclePercent", 10, 0, 100));
	case RelayPerkEffect::ScoreRootRecycleGold:
		return aFormatRules(RelayPerkNumber(thePerk.id, "recyclePercent", 20, 0, 100));
	case RelayPerkEffect::ScoreSunCompound:
		return aFormatRules(RelayPerkNumber(thePerk.id, "interestPercent", 20, 0, 100),
			RelayPerkNumber(thePerk.id, "maxInterestSun", 400, 0, 5000));
	case RelayPerkEffect::ScoreRushHorn:
	{
		const int bonusSun = RelayPerkNumber(thePerk.id, "bonusSun", 75, 0, 1000);
		const double bonusMult = RelayPerkNumber(thePerk.id, "bonusMultBp", 25, 0, 200) / 100.0;
		const auto aFmt = (aText.find("{0}") != std::string::npos && aText.find("{1") != std::string::npos)
			? std::string_view(aText) : std::string_view(thePerk.description);
		return std::vformat(aFmt, std::make_format_args(bonusSun, bonusMult));
	}
	case RelayPerkEffect::ScoreFrugalReroll:
		return aFormatRules(RelayPerkNumber(thePerk.id, "freeRerollsPerStage", 2, 0, 10));
	default:
		break;
	}
	if (thePerk.effect == RelayPerkEffect::Haste || thePerk.effect == RelayPerkEffect::Intensity)
	{
		const int aPrimary = thePerk.Percent(theQuality);
		const int aSecondary = SecondaryPerkPercent(thePerk, theQuality);
		const auto aFormat = aText.find("{0}") != std::string::npos && aText.find("{1}") != std::string::npos ? std::string_view(aText) : thePerk.description;
		return std::vformat(aFormat, std::make_format_args(aPrimary, aSecondary));
	}
	if (!thePerk.IsCommon() && thePerk.effect != RelayPerkEffect::CattailMagic &&
        thePerk.effect != RelayPerkEffect::BonkMaster)
        return aText;
	const int aPercent = thePerk.Percent(theQuality);
	return std::vformat(aText.find("{}") == std::string::npos ? thePerk.description : std::string_view(aText),
		std::make_format_args(aPercent));
}

std::string RelayPerkAlmanacDescription(LawnApp* theApp, const RelayPerkDefinition& thePerk, RelayPerkQuality theQuality)
{
	if (thePerk.effect == RelayPerkEffect::LobberMeteorShower)
	{
		const auto r = MeteorShowerSideTable::GetMeteorShowerRules();
		constexpr const char* kFallback =
			"Lobbers gain +{0}% attack speed. Every {1} attacks triggers Barrage, launching 1 extra matching projectile per +{2}% bonus attack speed for {3}% damage and {4}% control/element effect.\n"
			"During Barrage, Meteor Rain can trigger once, dropping {5} mini projectiles flanking the target for {6}% damage and {7}% control/element effect each.";
		const auto aText = theApp->GetString("RELAY_PERK_FAMILY_LOBBER_METEOR_RAIN_ALMANAC", kFallback);
		const bool aHasAlmanacFields =
			aText.find("{0}") != std::string::npos &&
			aText.find("{1}") != std::string::npos &&
			aText.find("{2}") != std::string::npos &&
			aText.find("{3}") != std::string::npos &&
			aText.find("{4}") != std::string::npos &&
			aText.find("{5}") != std::string::npos &&
			aText.find("{6}") != std::string::npos &&
			aText.find("{7}") != std::string::npos &&
			aText.find("{8}") == std::string::npos &&
			aText.find("{9}") == std::string::npos &&
			aText.find("{10}") == std::string::npos;
		const std::string_view aFormat = aHasAlmanacFields
			? std::string_view(aText) : std::string_view(kFallback);
		return std::vformat(aFormat, std::make_format_args(
			r.attackSpeedBonusPercent,
			r.barrageEveryNAttacks,
			r.extraLobPerAttackSpeedPercent,
			r.barrageDamagePercent,
			r.barrageControlAndElementPercent,
			r.meteorDropCount,
			r.meteorDamagePercent,
			r.meteorControlAndElementPercent));
	}
	return RelayPerkDescription(theApp, thePerk, theQuality);
}

int RelayPerkNumber(std::string_view theId, std::string_view theField, int theDefault, int theMin, int theMax)
{
	if (!ActiveGameConfig::HasOverrides())
		return theDefault;
	return ActiveGameConfig::Int(std::string("perks.") + std::string(theId) + "." + std::string(theField), theDefault, theMin, theMax);
}

int RelayPerkSecondaryPercent(const RelayPerkDefinition& thePerk, RelayPerkQuality theQuality)
{
	return SecondaryPerkPercent(thePerk, theQuality);
}

WallnutThornsRules GetWallnutThornsRules()
{
	constexpr std::string_view anId = "wallnut-thorns";
	return {
		RelayPerkNumber(anId, "damageThreshold", 200, 1, 100000),
		RelayPerkNumber(anId, "damage", 20, 1, 100000),
		RelayPerkNumber(anId, "rangeTiles", 1, 1, 9),
		RelayPerkNumber(anId, "cooldownTicks", 100, 1, 10000)
	};
}

int SuperGloveCooldownTicks()
{
	return RelayPerkNumber("super-glove", "cooldownTicks", 500, 1, 10000);
}

bool RelayPerkDefinition::SupportsQuality(RelayPerkQuality theQuality) const
{
	if (theQuality == RelayPerkQuality::None)
		return false;
	if (!IsCommon())
		return OfferQuality() == theQuality;
	if (effect == RelayPerkEffect::Transmutation)
		return true;
	if (effect == RelayPerkEffect::FlowerDiscount &&
		theQuality != RelayPerkQuality::Gold && theQuality != RelayPerkQuality::Prismatic)
		return false;
	return Percent(theQuality) > 0;
}

int RelayPerkDefinition::Percent(RelayPerkQuality theQuality) const
{
	const auto aTier = static_cast<std::size_t>(theQuality);
	const int aLimit = effect == RelayPerkEffect::SeedCooldown ? 99 : 1000;
	if (IsCommon() && aTier >= 1 && aTier <= qualityPercents.size())
		return RelayPerkNumber(id, "qualityPercents." + std::to_string(aTier), qualityPercents[aTier - 1], 0, aLimit);
	return RelayPerkNumber(id, "percentPerLevel", percentPerLevel, 0, aLimit);
}

RelayPerkQuality RelayPerkDefinition::OfferQuality() const
{
	return effect == RelayPerkEffect::DoubleMagazine
		? static_cast<RelayPerkQuality>(RelayPerkNumber(id, "quality", static_cast<int>(quality), 1, 3))
		: quality;
}

int RelayPerkDefinition::Weight() const
{
	if (effect == RelayPerkEffect::LobberMeteorShower)
		return MeteorShowerSideTable::GetMeteorShowerRules().weight;
	return RelayPerkNumber(id, "weight", 1, 0, 10000);
}
int RelayPerkDefinition::MaxLevel() const
{
	return family != PlantFamily::None || effect == RelayPerkEffect::BottomlessPocket
		? 1 : RelayPerkNumber(id, "maxLevel", maxLevel, 0, 100);
}

bool RelayPerkDefinition::Enabled() const
{
	if (effect == RelayPerkEffect::LobberMeteorShower)
		return MeteorShowerSideTable::GetMeteorShowerRules().enabled;
	return !ActiveGameConfig::HasOverrides() ||
		ActiveGameConfig::Flag(std::string("perks.") + std::string(id) + ".enabled", true);
}

const RelayPerkDefinition* PickWeightedRelayPerk(std::span<const RelayPerkDefinition* const> thePool)
{
	int aTotal = 0;
	for (const auto* aPerk : thePool)
		aTotal += aPerk->Weight();
	if (aTotal == 0)
		return nullptr;
	int aRoll = Sexy::Rand(aTotal);
	for (const auto* aPerk : thePool)
	{
		aRoll -= aPerk->Weight();
		if (aRoll < 0)
			return aPerk;
	}
	return nullptr;
}

std::span<const RelayPerkDefinition> GetRelayPerkDefinitions()
{
	return RelayPerks;
}

bool RelayPerkState::AppliesTo(const RelayPerkDefinition& thePerk, SeedType thePlant)
{
	return MatchesPlant(thePerk, thePlant);
}

bool RelayPerkState::CanOffer(const RelayPerkDefinition& thePerk, RelayPerkQuality theQuality,
	std::span<const SeedType> theOwnedSeeds, LawnApp* theApp) const
{
	if (!thePerk.SupportsQuality(theQuality))
		return false;
	if (theApp && theApp->IsRelayScoreMode() && ScoreModeRules::IsBannedHex(thePerk.id))
		return false;
	if (ScoreModeRules::IsScoreExclusiveHex(thePerk.id))
	{
		if (!theApp || !theApp->IsRelayScoreMode())
			return false;
		int aStage = 1;
		if (theApp->mRelay && theApp->mRelay->GetRoom().hasStage)
			aStage = theApp->mRelay->GetRoom().stage.index;
		else if (theApp->mAugmentTestActive)
			aStage = std::clamp(theApp->mAugmentTest.scoreStageIndex, 1, ScoreModeRules::kStageCount);
		if (aStage > ScoreModeRules::ScoreExclusiveHexMaxStage(thePerk.id))
			return false;
	}
	if (thePerk.effect == RelayPerkEffect::BottomlessPocket &&
		(!theApp || !theApp->mBoard || !theApp->mBoard->CanOfferBottomlessPocket()))
		return false;
	const int aMaxLevel = thePerk.MaxLevel();
	if (IsUniqueReserve(thePerk) && std::ranges::any_of(mHeldPerks, [&](const HeldPerk& theHeld) {
		return theHeld.definition->id == thePerk.id && theHeld.quality == theQuality;
	}))
		return false;
	if (HasFamilyElementConflict(thePerk) || !thePerk.Enabled() || thePerk.Weight() == 0 || (aMaxLevel != 0 && SelectedCount(thePerk) >= aMaxLevel))
		return false;
	if (!thePerk.plants.empty() && !std::ranges::any_of(theOwnedSeeds, [&thePerk](SeedType thePlant) {
		return MatchesPlant(thePerk, thePlant);
	}))
		return false;
	for (const auto& aRequirement : thePerk.starRequirements)
	{
		const auto* aLine = FindPlantStarLine(aRequirement.plant);
		if (!aLine || !theApp)
			return false;
		const auto aCounter = theApp->GetPlantStat(aRequirement.plant, aLine->stat);
		if (PlantStarLevel(*aLine, aCounter) < aRequirement.stars)
			return false;
	}
	return true;
}

bool RelayPerkState::HasFamilyElementConflict(const RelayPerkDefinition& thePerk) const
{
	return thePerk.effect == RelayPerkEffect::FamilyElement && std::ranges::any_of(mHeldPerks, [&](const HeldPerk& theHeld) {
		const auto& aHeld = *theHeld.definition;
		return aHeld.effect == RelayPerkEffect::FamilyElement &&
			(aHeld.family == thePerk.family || aHeld.familyElement == thePerk.familyElement);
	});
}

FamilyElementHit RelayPerkState::FamilyElement(SeedType thePlant) const
{
	const auto aFamily = GetPlantFamily(thePlant);
	if (aFamily == PlantFamily::None)
		return {};
	for (const auto& aHeld : mHeldPerks)
	{
		const auto& aPerk = *aHeld.definition;
		if (aPerk.effect == RelayPerkEffect::FamilyElement && aPerk.family == aFamily)
			return {aPerk.familyElement, RelayPerkNumber(aPerk.id, "buildupPercent", aPerk.percentPerLevel, 0, 100),
				aFamily == PlantFamily::Lobber ? RelayPerkNumber(aPerk.id, "splashBuildupPercent", 5, 0, 100) : 0};
	}
	return {};
}

const RelayPerkDefinition* RelayPerkState::FamilyCritical(SeedType thePlant) const
{
	const auto aFamily = GetPlantFamily(thePlant);
	if (aFamily == PlantFamily::None)
		return nullptr;
	for (const auto& aHeld : mHeldPerks)
	{
		const auto& aPerk = *aHeld.definition;
		if (aPerk.effect == RelayPerkEffect::FamilyCritical && aPerk.family == aFamily)
			return &aPerk;
	}
	return nullptr;
}

PeaBarrageRules GetPeaBarrageRules()
{
	return {
		RelayPerkNumber("family-pea-barrage", "pierceCount", 3, 0, PeaBarrageRules::MaxPierces),
		RelayPerkNumber("family-pea-barrage", "damagePercent", 40, 0, 100),
		RelayPerkNumber("family-pea-barrage", "shockwaveRadiusPx", 115, 1, 200),
		ActiveGameConfig::Number("perks.family-pea-barrage.shockwaveElementRatio", 0.5, 0.0, 1.0),
		RelayPerkNumber("family-pea-barrage", "secondHitPercent", 60, 0, 100),
		RelayPerkNumber("family-pea-barrage", "laterHitPercent", 40, 0, 100)
	};
}

int RelayPerkState::FamilyCriticalRatePercent(SeedType thePlant) const
{
	const auto* aPerk = FamilyCritical(thePlant);
	return aPerk ? RelayPerkNumber(aPerk->id, "critRatePercent",
		aPerk->family == PlantFamily::Pea ? 35 : 25, 0, 100) : 0;
}

DamageTag FamilyElementHit::Tag() const
{
	switch (type)
	{
	case ElementType::Fire: return DamageTag::Fire;
	case ElementType::Poison: return DamageTag::Poison;
	case ElementType::Shock: return DamageTag::Shock;
	default: return DamageTag::Normal;
	}
}

unsigned int FamilyElementHit::DamageFlags(unsigned int theFlags) const
{
	if (type == ElementType::None)
		return theFlags;
	theFlags &= ~((1U << DAMAGE_FREEZE) | (1U << DAMAGE_FREEZE_ON_SHIELD_BREAK));
	return type == ElementType::Ice ? theFlags | (1U << DAMAGE_FREEZE) : theFlags;
}

std::int64_t RelayPerkState::SelectedCount(const RelayPerkDefinition& thePerk) const
{
	if (thePerk.effect == RelayPerkEffect::Transmutation)
		return mTransmutationUsed ? 1 : 0;
	std::int64_t aCount = 0;
	for (const auto& aHeld : mHeldPerks)
		if (aHeld.definition->id == thePerk.id)
			aCount += aHeld.level;
	return aCount;
}

RelaySlotMachineBonus RelayPerkState::SlotMachineBonus(int theSlot) const
{
	for (const auto& aPerk : mHeldPerks)
	{
		if (aPerk.definition->effect != RelayPerkEffect::SlotMachine)
			continue;
		const auto aBonus = SlotMachineBonusForQuality(*aPerk.definition, aPerk.quality);
		if (theSlot >= 0 && theSlot < aBonus.slotCount)
			return aBonus;
	}
	return {};
}

int RelayPerkState::ReserveOpeningSun() const
{
	const int cap = ActiveGameConfig::Int("openingSun.hexCap", 175, 0, 5000);
	int total = 0;
	for (const auto& perk : mHeldPerks)
		if (perk.definition->effect == RelayPerkEffect::Reserve)
			total += perk.definition->Percent(perk.quality) * perk.level;
	return std::min(total, cap);
}

int RelayPerkState::ReserveFlagSun() const
{
	int total = 0;
	for (const auto& perk : mHeldPerks)
	{
		if (perk.definition->effect != RelayPerkEffect::Reserve)
			continue;
		const int tier = static_cast<int>(perk.quality);
		total += RelayPerkNumber(perk.definition->id, "flagSun." + std::to_string(tier), 50 * tier, 0, 9990) * perk.level;
	}
	return std::min(total, 9990);
}

int RelayPerkState::MagazineCapacity(int slot, int totalSlots) const
{
	if (slot != std::max(0, totalSlots - 2) || !HasEffect(RelayPerkEffect::DoubleMagazine, SEED_NONE))
		return 1;
	return RelayPerkNumber("double_magazine", "max_charges", 2, 1, 2);
}

void RelayPerkState::AddLevel(const RelayPerkDefinition& thePerk, RelayPerkQuality theQuality, bool fromTransmutation,
	std::string_view pollutionId, int pollutionTier)
{
	const int aMaxLevel = thePerk.MaxLevel();
	if (HasFamilyElementConflict(thePerk) || !thePerk.Enabled() || !thePerk.SupportsQuality(theQuality) ||
		(aMaxLevel != 0 && SelectedCount(thePerk) >= aMaxLevel))
		return;
	if (thePerk.effect == RelayPerkEffect::Transmutation)
	{
		mTransmutationUsed = true;
		return;
	}
	const auto anEntry = std::ranges::find_if(mHeldPerks, [&](const HeldPerk& theHeld) {
		return theHeld.definition->id == thePerk.id && theHeld.quality == theQuality &&
			theHeld.fromTransmutation == fromTransmutation && theHeld.pollutionId == pollutionId &&
			theHeld.pollutionTier == pollutionTier;
	});
	if (anEntry == mHeldPerks.end())
		mHeldPerks.push_back({&thePerk, theQuality, 1, fromTransmutation, std::string(pollutionId), pollutionTier});
	else if (!IsUniqueReserve(thePerk) && anEntry->level < std::numeric_limits<int>::max())
		++anEntry->level;
}

std::vector<RelayPerkState::HeldPerk> RelayPerkState::ResolveTransmutation(const RelayPerkDefinition& thePerk,
	RelayPerkQuality theQuality, std::span<const SeedType> theOwnedSeeds, LawnApp* theApp)
{
	if (thePerk.effect != RelayPerkEffect::Transmutation || theQuality == RelayPerkQuality::None ||
		!CanOffer(thePerk, theQuality, theOwnedSeeds, theApp))
		return {};
	AddLevel(thePerk, theQuality);
	std::vector<HeldPerk> aRewards;
	const int aCount = theQuality == RelayPerkQuality::Prismatic ? 2 : 1;
	for (int i = 0; i < aCount; ++i)
	{
		const auto aQuality = static_cast<RelayPerkQuality>(theQuality == RelayPerkQuality::Prismatic
			? 1 + Sexy::Rand(3) : static_cast<int>(theQuality) + 1);
		std::vector<const RelayPerkDefinition*> aPool;
		for (const auto& aCandidate : GetRelayPerkDefinitions())
			if (aCandidate.effect != RelayPerkEffect::Transmutation && aCandidate.SupportsQuality(aQuality) &&
				CanOffer(aCandidate, aQuality, theOwnedSeeds, theApp) && (aRewards.empty() || aRewards.front().definition != &aCandidate))
				aPool.push_back(&aCandidate);
		const auto* aReward = PickWeightedRelayPerk(aPool);
		if (!aReward)
			continue;
		AddLevel(*aReward, aQuality, true);
		aRewards.push_back({aReward, aQuality, 1, true});
	}
	return aRewards;
}

std::int64_t RelayPerkState::SumPercent(RelayPerkEffect theEffect, SeedType thePlant) const
{
	std::int64_t aTotal = 0;
	for (const auto& anEntry : mHeldPerks)
	{
		const auto& aPerk = *anEntry.definition;
		const auto anEffect = aPerk.effect;
		const bool aCombined = (anEffect == RelayPerkEffect::Stats &&
			(theEffect == RelayPerkEffect::Damage || theEffect == RelayPerkEffect::PlantHealth)) ||
			(anEffect == RelayPerkEffect::Production &&
			(theEffect == RelayPerkEffect::SunProductionRate || theEffect == RelayPerkEffect::FallingSunRate)) ||
			(anEffect == RelayPerkEffect::Haste && theEffect == RelayPerkEffect::PlantRate);
		if ((anEffect == theEffect || aCombined) && MatchesPlant(aPerk, thePlant))
		aTotal += static_cast<std::int64_t>(aPerk.Percent(anEntry.quality)) * anEntry.level;
	}
	return aTotal;
}

std::int64_t RelayPerkState::DamageBonusPercent(SeedType thePlant) const
{
	return SumPercent(RelayPerkEffect::Damage, thePlant);
}

int RelayPerkState::Damage(int theBase, SeedType thePlant, int theExtraPercent, double theIndependentMultiplier) const
{
	const auto aPercent = DamageBonusPercent(thePlant) + theExtraPercent;
	return AttributeResolution::ResolveAdditiveValue(
		theBase,
		0.0,
		static_cast<double>(aPercent) / 100.0,
		theIndependentMultiplier);
}

std::int64_t RelayPerkState::SnowPeaChilledDamageBonusPercent() const
{
	return SumPercent(RelayPerkEffect::SnowPeaIcebreaker, SEED_SNOWPEA);
}

std::int64_t RelayPerkState::HealthBonusPercent(SeedType thePlant) const
{
	return SumPercent(RelayPerkEffect::PlantHealth, thePlant);
}

std::int64_t RelayPerkState::RateBonusPercent(RelayPerkEffect theEffect, SeedType thePlant) const
{
	const auto aPlantBonus = theEffect == RelayPerkEffect::PlantRate && thePlant == SEED_PUFFSHROOM
		? SumPercent(RelayPerkEffect::PuffNightRaid, thePlant) : 0;
	const auto aMeteorBonus = theEffect == RelayPerkEffect::PlantRate &&
		GetPlantFamily(thePlant) == PlantFamily::Lobber &&
		HasEffect(RelayPerkEffect::LobberMeteorShower, thePlant)
		? static_cast<std::int64_t>(MeteorShowerSideTable::GetMeteorShowerRules().attackSpeedBonusPercent) : 0;
	return SumPercent(theEffect, thePlant) + aPlantBonus + aMeteorBonus +
        (theEffect == RelayPerkEffect::PlantRate && thePlant == SEED_CATTAIL
            ? SumPercent(RelayPerkEffect::CattailMagic, thePlant) : 0) +
        (theEffect == RelayPerkEffect::PlantRate && thePlant == SEED_BONKCHOY
            ? SumPercent(RelayPerkEffect::BonkMaster, thePlant) : 0);
}

int RelayPerkState::PlantHealth(int theBase, SeedType thePlant, int theExtraPercent) const
{
	const auto aPercent = HealthBonusPercent(thePlant) + theExtraPercent;
	return AttributeResolution::ResolveAdditiveValue(
		theBase,
		thePlant == SEED_BONKCHOY && HasEffect(RelayPerkEffect::BonkMaster, thePlant)
            ? RelayPerkNumber("bonk-master", "extraHealth", 200, 0, 100000) : 0,
		static_cast<double>(aPercent) / 100.0);
}

int RelayPerkState::Interval(int theBase, RelayPerkEffect theEffect, SeedType thePlant, int theExtraPercent, int theMinInterval) const
{
	const auto aPercent = RateBonusPercent(theEffect, thePlant) + theExtraPercent;
	if (aPercent == 0)
		return theBase;
	return AttributeResolution::ResolveInterval(theBase, static_cast<double>(aPercent) / 100.0, theMinInterval);
}

int RelayPerkState::SunflowerProductionSpeedPercent(int theSunflowerCount) const
{
	const auto aPercentPerSunflower = SumPercent(RelayPerkEffect::SunflowerProductionRate, SEED_SUNFLOWER);
	return static_cast<int>(std::min<std::int64_t>(RelayPerkNumber("sunflower-grow-toward-the-sun", "maxSpeedPercent", MaxSunflowerProductionSpeedPercent, 0, 1000), aPercentPerSunflower * theSunflowerCount));
}

int RelayPerkState::SeedCost(int theBaseCost, SeedType thePlant) const
{
	if (thePlant == SEED_CHERRYBOMB && HasEffect(RelayPerkEffect::CherryCheapPowder, thePlant))
		return std::max(0, theBaseCost - RelayPerkNumber("cherry-cheap-powder", "sunDiscount", 25, 0, 9990));
	if (thePlant == SEED_HYPNOSHROOM && HasEffect(RelayPerkEffect::HypnoShroomGeneticMutation, thePlant))
		return theBaseCost + RelayPerkNumber("hypno-shroom-genetic-mutation", "extraSunCost", 45, 0, 9990);
	if (thePlant == SEED_THREEPEATER && HasEffect(RelayPerkEffect::ThreepeaterLightweight, thePlant))
		return std::max(0, theBaseCost - RelayPerkNumber("threepeater-lightweight", "sunDiscount", 25, 0, 9990));
	if (thePlant == SEED_TANGLEKELP && HasEffect(RelayPerkEffect::TangleKelpCheapWeed, thePlant))
		return std::max(0, theBaseCost - RelayPerkNumber("tangle-kelp-cheap-weed", "sunDiscount", 10, 0, 9990));
	return theBaseCost;
}

bool RelayPerkState::HasSeedCostModifier(SeedType thePlant) const
{
	return (thePlant == SEED_CHERRYBOMB && HasEffect(RelayPerkEffect::CherryCheapPowder, thePlant)) ||
		(thePlant == SEED_HYPNOSHROOM && HasEffect(RelayPerkEffect::HypnoShroomGeneticMutation, thePlant)) ||
		(thePlant == SEED_THREEPEATER && HasEffect(RelayPerkEffect::ThreepeaterLightweight, thePlant)) ||
		(thePlant == SEED_TANGLEKELP && HasEffect(RelayPerkEffect::TangleKelpCheapWeed, thePlant));
}

int RelayPerkState::PuffShroomRangeBonusPx() const
{
	return HasEffect(RelayPerkEffect::PuffNightRaid, SEED_PUFFSHROOM) ? RelayPerkNumber("puff-night-raid", "rangeBonusPx", LAWN_TILE_WIDTH, 0, 1000) : 0;
}

int RelayPerkState::MatureSunShroomYield(int theBaseYield) const
{
	return theBaseYield + (HasEffect(RelayPerkEffect::SunShroomColonyResonance, SEED_SUNSHROOM) ? RelayPerkNumber("sun-shroom-colony-resonance", "extraMatureSun", 5, 0, 9990) : 0);
}

int RelayPerkState::LilyPadCarrierAttackPercent() const
{
	return static_cast<int>(SumPercent(RelayPerkEffect::LilyPadWaterSupply, SEED_LILYPAD));
}

int RelayPerkState::CriticalRatePercent(SeedType thePlant) const
{
	return FamilyCriticalRatePercent(thePlant) + static_cast<int>(SumPercent(RelayPerkEffect::Intensity, thePlant)) +
		(HasEffect(RelayPerkEffect::CriticalRhythm, thePlant) ? RelayPerkNumber("critical-rhythm", "critRatePercent", 15, 0, 100) : 0);
}

int RelayPerkState::ElementBuildupBonusPercent() const
{
	int aPercent = 0;
	for (const auto& aHeld : mHeldPerks)
		if (aHeld.definition->effect == RelayPerkEffect::Intensity)
			aPercent += SecondaryPerkPercent(*aHeld.definition, aHeld.quality) * aHeld.level;
	return aPercent;
}

int RelayPerkState::SlowTempoDamagePercent() const
{
	return HasEffect(RelayPerkEffect::SlowTempo, SEED_NONE) ? RelayPerkNumber("slow-tempo", "damagePercent", 20, 0, 1000) : 0;
}

int RelayPerkState::ProjectileSpeedBasisPoints(int theChosenSpeedPercent) const
{
	const int aSlow = HasEffect(RelayPerkEffect::SlowTempo, SEED_NONE) ?
		RelayPerkNumber("slow-tempo", "flightSlowPercent", 20, 0, 99) : 0;
	return (100 + theChosenSpeedPercent) * (100 - aSlow);
}

double RelayPerkState::GlobalCooldownRemainingRatio(double theSeatReduction) const
{
	double aRemainingRatio = 1.0 - theSeatReduction;
	for (const auto& anEntry : mHeldPerks)
	{
		const auto& aPerk = *anEntry.definition;
		if (aPerk.effect == RelayPerkEffect::Haste && MatchesPlant(aPerk, SEED_NONE))
			aRemainingRatio *= std::pow((100.0 - SecondaryPerkPercent(aPerk, anEntry.quality)) / 100.0, anEntry.level);
	}
	return aRemainingRatio;
}

int RelayPerkState::SeedCooldown(int theBase, SeedType thePlant, int theExtraReducePercent, int theImitaterReducePercent,
	int theSlotReducePercent, int theChosenReducePercent, int theStageReducePercent, double theSeatReduction) const
{
	double aRemainingRatio = 1.0 - theSeatReduction;
	for (const auto& anEntry : mHeldPerks)
	{
		const auto& aPerk = *anEntry.definition;
		if (aPerk.effect == RelayPerkEffect::Haste && MatchesPlant(aPerk, thePlant))
			aRemainingRatio *= std::pow((100.0 - SecondaryPerkPercent(aPerk, anEntry.quality)) / 100.0, anEntry.level);
	}
	if (theExtraReducePercent > 0)
		aRemainingRatio *= (100.0 - std::min(theExtraReducePercent, 99)) / 100.0;
	if (theImitaterReducePercent > 0)
		aRemainingRatio *= (100.0 - std::min(theImitaterReducePercent, 99)) / 100.0;
	if (theSlotReducePercent > 0)
		aRemainingRatio *= (100.0 - std::min(theSlotReducePercent, 99)) / 100.0;
	if (theChosenReducePercent > 0)
		aRemainingRatio *= (100.0 - theChosenReducePercent) / 100.0;
	if (theStageReducePercent > 0)
		aRemainingRatio *= (100.0 - std::min(theStageReducePercent, 99)) / 100.0;
	const int aCooldown = AttributeResolution::ResolveSeedCooldown(std::max(1, theBase), aRemainingRatio);
	const int anExtraCooldown = thePlant == SEED_HYPNOSHROOM && HasEffect(RelayPerkEffect::HypnoShroomGeneticMutation, thePlant)
		? RelayPerkNumber("hypno-shroom-genetic-mutation", "extraCooldownTicks", 2500, 0, 100000) : 0;
	return aCooldown + std::min(anExtraCooldown, std::numeric_limits<int>::max() - aCooldown);
}

int RelayPerkState::ArmTime(int theBase, int theReducePercent) const
{
	if (theReducePercent <= 0)
		return theBase;
	return AttributeResolution::ResolveArmTime(theBase, (100.0 - std::min(theReducePercent, 99)) / 100.0, 0.0);
}

bool RelayPerkState::HasEffect(RelayPerkEffect theEffect, SeedType thePlant) const
{
	return std::ranges::any_of(mHeldPerks, [theEffect, thePlant](const HeldPerk& theHeld) {
		return theHeld.definition->effect == theEffect && MatchesPlant(*theHeld.definition, thePlant);
	});
}

int RelayPerkState::ScoreRootRecyclePercent() const
{
	int pct = ScoreModeRules::DefaultPlantRefundPercent();
	if (HasEffect(RelayPerkEffect::ScoreRootRecycleSilver, SEED_NONE))
		pct += RelayPerkNumber(ScoreModeRules::kHexRootRecycleSilver, "recyclePercent", 10, 0, 100);
	if (HasEffect(RelayPerkEffect::ScoreRootRecycleGold, SEED_NONE))
		pct += RelayPerkNumber(ScoreModeRules::kHexRootRecycleGold, "recyclePercent", 20, 0, 100);
	return std::clamp(pct, 0, 100);
}

bool RelayPerkState::HasScoreSunCompound() const
{
	return HasEffect(RelayPerkEffect::ScoreSunCompound, SEED_NONE);
}

bool RelayPerkState::HasScoreRushHorn() const
{
	return HasEffect(RelayPerkEffect::ScoreRushHorn, SEED_NONE);
}

bool RelayPerkState::HasScoreFrugalReroll() const
{
	return HasEffect(RelayPerkEffect::ScoreFrugalReroll, SEED_NONE);
}

int RelayPerkState::FlowerDiscountSun() const
{
	return std::max(0, static_cast<int>(SumPercent(RelayPerkEffect::FlowerDiscount, SEED_PEASHOOTER)));
}
