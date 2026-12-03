#include "RelayPerks.h"

#include "AttributeResolution.h"
#include "../../GameConstants.h"
#include "../../LawnApp.h"
#include "PlantStars.h"
#include "Common.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <limits>

namespace
{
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
	{"damage", "RELAY_PERK_DAMAGE_NAME", "Damage", "RELAY_PERK_DAMAGE", "Plants deal {}% more damage.", RelayPerkEffect::Damage, 10, 0, {}, {}, RelayPerkQuality::None, {10, 15, 20}},
	{"plant-speed", "RELAY_PERK_PLANT_SPEED_NAME", "Haste", "RELAY_PERK_PLANT_SPEED", "Plants attack and produce sun {}% more often.", RelayPerkEffect::PlantRate, 10, 0, {}, {}, RelayPerkQuality::None, {10, 15, 20}},
	{"plant-health", "RELAY_PERK_PLANT_HEALTH_NAME", "Health", "RELAY_PERK_PLANT_HEALTH", "Plants have {}% more health.", RelayPerkEffect::PlantHealth, 10, 0, {}, {}, RelayPerkQuality::None, {10, 15, 20}},
	{"seed-cooldown", "RELAY_PERK_SEED_COOLDOWN_NAME", "Cooldown", "RELAY_PERK_SEED_COOLDOWN", "Seed packet recharge time is reduced by {}%.", RelayPerkEffect::SeedCooldown, 5, 0, {}, {}, RelayPerkQuality::None, {5, 8, 10}},
	{"falling-sun-rate", "RELAY_PERK_FALLING_SUN_RATE_NAME", "Falling Sun", "RELAY_PERK_FALLING_SUN_RATE", "Sun falls from the sky {}% more often.", RelayPerkEffect::FallingSunRate, 10, 0, {}, {}, RelayPerkQuality::None, {10, 15, 20}},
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
	 "RELAY_PERK_SUN_SHROOM_COLONY_RESONANCE", "Mature Sun-shrooms produce 5 extra sun. Every fourth production drops 15 sun for each teammate, or for you if you have no teammates.",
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
	 "RELAY_PERK_TAP_DANCE", "Each plant gains +1% attack speed per damaging hit, including hits on armor. Each plant loses its stacks after 3 seconds without a hit.",
	 RelayPerkEffect::TapDance, 0, 1, {}, {}, RelayPerkQuality::Prismatic},
	{"hoarding", "RELAY_PERK_HOARDING_NAME", "Hoarding",
	 "RELAY_PERK_HOARDING", "Every 3 seconds, collect all sun and coins on your lawn.",
	 RelayPerkEffect::Hoarding, 0, 1, {}, {}, RelayPerkQuality::Gold},
	{"final-execution", "RELAY_PERK_FINAL_EXECUTION_NAME", "Final Execution",
	 "RELAY_PERK_FINAL_EXECUTION", "Direct damage -10%. Hits past shields add a Death Mark (+1% execute threshold, cap 35% or 18% for elites and giants). Executes blast 3x3 for 15% of the victim's max HP.",
	 RelayPerkEffect::FinalExecution, 0, 1, {}, {}, RelayPerkQuality::Prismatic},
	{"cob-cannon-compression", "RELAY_PERK_COB_CANNON_COMPRESSION_NAME", "Compression",
	 "RELAY_PERK_COB_CANNON_COMPRESSION", "Cob Cannons now occupy only one tile.",
	 RelayPerkEffect::CobCannonCompression, 0, 1, CobCannonSeeds, {}, RelayPerkQuality::Prismatic},
	{"chosen-one", "RELAY_PERK_CHOSEN_ONE_NAME", "The Chosen One",
	 "RELAY_PERK_CHOSEN_ONE", "Each battle, one random equipped plant gains +33% health, attack speed, damage and projectile speed, plus a 33% chance to deal double damage.",
	 RelayPerkEffect::ChosenOne, 0, 1, {}, {}, RelayPerkQuality::Prismatic},
	{"slot-machine", "RELAY_PERK_SLOT_MACHINE_NAME", "Slot Machine",
	 "RELAY_PERK_SLOT_MACHINE", "Slots that reroll after planting (from the left): {1}. Keep key cards elsewhere. Plants from these slots gain +{0}% max health and damage.",
	 RelayPerkEffect::SlotMachine, 11, 1, {}, {}, RelayPerkQuality::None, {11, 22, 33}},
	{"transmutation", "RELAY_PERK_TRANSMUTATION_NAME", "Transmutation",
	 "RELAY_PERK_TRANSMUTATION_GOLD", "Transform into a random Prismatic augment.",
	 RelayPerkEffect::Transmutation, 0, 1, {}, {}, RelayPerkQuality::None},
};

constexpr bool IsFlagEffect(RelayPerkEffect theEffect)
{
	return theEffect == RelayPerkEffect::PeaDoubleShot || theEffect == RelayPerkEffect::PeaChaos ||
		theEffect == RelayPerkEffect::RepeaterStaggeredVolley || theEffect == RelayPerkEffect::RepeaterGatlingRehearsal ||
		theEffect == RelayPerkEffect::WallnutSelfRepair || theEffect == RelayPerkEffect::PotatoBlazingMine ||
		theEffect == RelayPerkEffect::CherryCheapPowder || theEffect == RelayPerkEffect::SunShroomColonyResonance ||
		theEffect == RelayPerkEffect::GraveBusterBoneConversion || theEffect == RelayPerkEffect::HypnoShroomGeneticMutation ||
		theEffect == RelayPerkEffect::IceShroomAbsoluteZero || theEffect == RelayPerkEffect::IceShroomGlacialEpoch ||
		theEffect == RelayPerkEffect::ThreepeaterLightweight || theEffect == RelayPerkEffect::TangleKelpCheapWeed ||
		theEffect == RelayPerkEffect::StarfruitStarlight || theEffect == RelayPerkEffect::Execute ||
		theEffect == RelayPerkEffect::TapDance || theEffect == RelayPerkEffect::Hoarding ||
		theEffect == RelayPerkEffect::FinalExecution || theEffect == RelayPerkEffect::CobCannonCompression ||
		theEffect == RelayPerkEffect::ChosenOne;
}

constexpr bool ValidRelayPerkDefinitions()
{
	for (const auto& aPerk : RelayPerks)
	{
		if (aPerk.id.empty() || aPerk.id.size() > 64 || aPerk.id == "-" || aPerk.percentPerLevel < 0 || aPerk.maxLevel < 0 ||
			!std::ranges::all_of(aPerk.id, [](char theChar) {
				return (theChar >= 'a' && theChar <= 'z') || (theChar >= '0' && theChar <= '9') || theChar == '-';
			}))
			return false;
		const bool aTransmutation = aPerk.effect == RelayPerkEffect::Transmutation;
		if (!aTransmutation && !IsFlagEffect(aPerk.effect) && aPerk.percentPerLevel == 0)
			return false;
		if ((aPerk.effect == RelayPerkEffect::FallingSunRate && !aPerk.plants.empty()) ||
			(aPerk.effect == RelayPerkEffect::SeedCooldown && aPerk.percentPerLevel > 100))
			return false;
		if (aPerk.IsCommon() && !aTransmutation && (IsFlagEffect(aPerk.effect) || !std::ranges::all_of(aPerk.qualityPercents, [&](int thePercent) {
			return thePercent > 0 && (aPerk.effect != RelayPerkEffect::SeedCooldown || thePercent <= 100);
		})))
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
	return thePerk.plants.empty() ||
		(thePlant != SEED_NONE && std::ranges::find(thePerk.plants, thePlant) != thePerk.plants.end());
}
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
		const int aSlotCount = std::max(1, static_cast<int>(theQuality));
		const auto aSlots = aSlotCount == 1 ? std::string("1") : std::format("1-{}", aSlotCount);
		const int aPercent = thePerk.Percent(theQuality);
		const std::string_view aFormat = aText.find("{0}") != std::string::npos && aText.find("{1}") != std::string::npos ?
			std::string_view(aText) : thePerk.description;
		return std::vformat(aFormat, std::make_format_args(aPercent, aSlots));
	}
	if (!thePerk.IsCommon())
		return aText;
	const int aPercent = thePerk.Percent(theQuality);
	return std::vformat(aText.find("{}") == std::string::npos ? thePerk.description : std::string_view(aText),
		std::make_format_args(aPercent));
}

std::span<const RelayPerkDefinition> GetRelayPerkDefinitions()
{
	return RelayPerks;
}

bool RelayPerkState::AppliesTo(const RelayPerkDefinition& thePerk, SeedType thePlant)
{
	return MatchesPlant(thePerk, thePlant);
}

bool RelayPerkState::CanOffer(const RelayPerkDefinition& thePerk, std::span<const SeedType> theOwnedSeeds, LawnApp* theApp) const
{
	if (thePerk.maxLevel != 0 && SelectedCount(thePerk) >= thePerk.maxLevel)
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

int RelayPerkState::SlotMachineBonusPercent(int theSlot) const
{
	for (const auto& aPerk : mHeldPerks)
	{
		if (aPerk.definition->effect == RelayPerkEffect::SlotMachine && theSlot >= 0 &&
			theSlot < static_cast<int>(aPerk.quality))
			return aPerk.definition->Percent(aPerk.quality);
	}
	return 0;
}

void RelayPerkState::AddLevel(const RelayPerkDefinition& thePerk, RelayPerkQuality theQuality)
{
	if (theQuality == RelayPerkQuality::None || (!thePerk.IsCommon() && thePerk.quality != theQuality) ||
		(thePerk.maxLevel != 0 && SelectedCount(thePerk) >= thePerk.maxLevel))
		return;
	if (thePerk.effect == RelayPerkEffect::Transmutation)
	{
		mTransmutationUsed = true;
		return;
	}
	const auto anEntry = std::ranges::find_if(mHeldPerks, [&](const HeldPerk& theHeld) {
		return theHeld.definition->id == thePerk.id && theHeld.quality == theQuality;
	});
	if (anEntry == mHeldPerks.end())
		mHeldPerks.push_back({&thePerk, theQuality, 1});
	else if (anEntry->level < std::numeric_limits<int>::max())
		++anEntry->level;
}

std::vector<RelayPerkState::HeldPerk> RelayPerkState::ResolveTransmutation(const RelayPerkDefinition& thePerk,
	RelayPerkQuality theQuality, std::span<const SeedType> theOwnedSeeds, LawnApp* theApp)
{
	if (thePerk.effect != RelayPerkEffect::Transmutation || theQuality == RelayPerkQuality::None ||
		!CanOffer(thePerk, theOwnedSeeds, theApp))
		return {};
	AddLevel(thePerk, theQuality);
	std::vector<HeldPerk> aRewards;
	const int aCount = theQuality == RelayPerkQuality::Prismatic ? 2 : 1;
	for (int i = 0; i < aCount; ++i)
	{
		const auto aQuality = static_cast<RelayPerkQuality>(theQuality == RelayPerkQuality::Prismatic
			? 1 + Sexy::Rand(3) : static_cast<int>(theQuality) + 1);
		std::vector<const RelayPerkDefinition*> aPool;
		for (const auto& aCandidate : RelayPerks)
			if (aCandidate.effect != RelayPerkEffect::Transmutation && (aCandidate.IsCommon() || aCandidate.quality == aQuality) &&
				CanOffer(aCandidate, theOwnedSeeds, theApp) && (aRewards.empty() || aRewards.front().definition != &aCandidate))
				aPool.push_back(&aCandidate);
		// The five repeatable common augments guarantee an eligible result at every quality.
		const auto* aReward = aPool[Sexy::Rand(static_cast<int>(aPool.size()))];
		AddLevel(*aReward, aQuality);
		aRewards.push_back({aReward, aQuality, 1});
	}
	return aRewards;
}

std::int64_t RelayPerkState::SumPercent(RelayPerkEffect theEffect, SeedType thePlant) const
{
	std::int64_t aTotal = 0;
	for (const auto& anEntry : mHeldPerks)
	{
		const auto& aPerk = *anEntry.definition;
		if (aPerk.effect == theEffect && MatchesPlant(aPerk, thePlant))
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

int RelayPerkState::PlantHealth(int theBase, SeedType thePlant, int theExtraPercent) const
{
	const auto aPercent = SumPercent(RelayPerkEffect::PlantHealth, thePlant) + theExtraPercent;
	return AttributeResolution::ResolveAdditiveValue(
		theBase,
		0.0,
		static_cast<double>(aPercent) / 100.0);
}

int RelayPerkState::Interval(int theBase, RelayPerkEffect theEffect, SeedType thePlant, int theExtraPercent, int theMinInterval) const
{
	const auto aPlantBonus = theEffect == RelayPerkEffect::PlantRate && thePlant == SEED_PUFFSHROOM
		? SumPercent(RelayPerkEffect::PuffNightRaid, thePlant) : 0;
	const auto aPercent = SumPercent(theEffect, thePlant) + theExtraPercent + aPlantBonus;
	if (aPercent == 0)
		return theBase;
	return AttributeResolution::ResolveInterval(theBase, static_cast<double>(aPercent) / 100.0, theMinInterval);
}

int RelayPerkState::SunflowerProductionSpeedPercent(int theSunflowerCount) const
{
	const auto aPercentPerSunflower = SumPercent(RelayPerkEffect::SunflowerProductionRate, SEED_SUNFLOWER);
	return static_cast<int>(std::min<std::int64_t>(MaxSunflowerProductionSpeedPercent, aPercentPerSunflower * theSunflowerCount));
}

int RelayPerkState::SeedCost(int theBaseCost, SeedType thePlant) const
{
	if (thePlant == SEED_CHERRYBOMB && HasEffect(RelayPerkEffect::CherryCheapPowder, thePlant))
		return std::max(0, theBaseCost - 25);
	if (thePlant == SEED_HYPNOSHROOM && HasEffect(RelayPerkEffect::HypnoShroomGeneticMutation, thePlant))
		return theBaseCost + 45;
	if (thePlant == SEED_THREEPEATER && HasEffect(RelayPerkEffect::ThreepeaterLightweight, thePlant))
		return std::max(0, theBaseCost - 25);
	if (thePlant == SEED_TANGLEKELP && HasEffect(RelayPerkEffect::TangleKelpCheapWeed, thePlant))
		return std::max(0, theBaseCost - 10);
	return theBaseCost;
}

int RelayPerkState::PuffShroomRangeBonusPx() const
{
	return HasEffect(RelayPerkEffect::PuffNightRaid, SEED_PUFFSHROOM) ? LAWN_TILE_WIDTH : 0;
}

int RelayPerkState::MatureSunShroomYield(int theBaseYield) const
{
	return theBaseYield + (HasEffect(RelayPerkEffect::SunShroomColonyResonance, SEED_SUNSHROOM) ? 5 : 0);
}

int RelayPerkState::LilyPadCarrierAttackPercent() const
{
	return static_cast<int>(SumPercent(RelayPerkEffect::LilyPadWaterSupply, SEED_LILYPAD));
}

int RelayPerkState::SeedCooldown(int theBase, SeedType thePlant, int theExtraReducePercent, int theImitaterReducePercent) const
{
	double aRemainingRatio = 1.0;
	for (const auto& anEntry : mHeldPerks)
	{
		const auto& aPerk = *anEntry.definition;
		if (aPerk.effect == RelayPerkEffect::SeedCooldown && MatchesPlant(aPerk, thePlant))
			aRemainingRatio *= std::pow((100.0 - aPerk.Percent(anEntry.quality)) / 100.0, anEntry.level);
	}
	if (theExtraReducePercent > 0)
		aRemainingRatio *= (100.0 - std::min(theExtraReducePercent, 99)) / 100.0;
	if (theImitaterReducePercent > 0)
		aRemainingRatio *= (100.0 - std::min(theImitaterReducePercent, 99)) / 100.0;
	const int aCooldown = aRemainingRatio == 1.0 ? theBase : AttributeResolution::ResolveSeedCooldown(theBase, aRemainingRatio);
	return thePlant == SEED_HYPNOSHROOM && HasEffect(RelayPerkEffect::HypnoShroomGeneticMutation, thePlant)
		? aCooldown + 2500 : aCooldown;
}

int RelayPerkState::ArmTime(int theBase, SeedType thePlant, int theReducePercent) const
{
	const double aHaste = static_cast<double>(SumPercent(RelayPerkEffect::PlantRate, thePlant)) / 100.0;
	const double aRemainingRatio = theReducePercent > 0
		? (100.0 - std::min(theReducePercent, 99)) / 100.0
		: 1.0;
	if (aHaste == 0.0 && aRemainingRatio == 1.0)
		return theBase;
	return AttributeResolution::ResolveArmTime(theBase, aRemainingRatio, aHaste);
}

bool RelayPerkState::HasEffect(RelayPerkEffect theEffect, SeedType thePlant) const
{
	return std::ranges::any_of(mHeldPerks, [theEffect, thePlant](const HeldPerk& theHeld) {
		return theHeld.definition->effect == theEffect && MatchesPlant(*theHeld.definition, thePlant);
	});
}
