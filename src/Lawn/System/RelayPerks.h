#pragma once

#include "../../ConstEnums.h"

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

enum class RelayPerkEffect
{
	Damage,
	PlantRate,
	PlantHealth,
	SeedCooldown,
	FallingSunRate,
	PeaDoubleShot,
	PeaChaos,
	SunflowerProductionRate,
	WallnutSelfRepair,
	PotatoBlazingMine,
	SnowPeaIcebreaker,
	RepeaterStaggeredVolley,
	RepeaterGatlingRehearsal,
	CherryCheapPowder,
	PuffNightRaid,
	SunShroomColonyResonance,
	GraveBusterBoneConversion,
	HypnoShroomGeneticMutation,
	IceShroomAbsoluteZero,
	IceShroomGlacialEpoch,
	LilyPadWaterSupply,
	ThreepeaterLightweight,
	TangleKelpCheapWeed,
	StarfruitStarlight,
	Execute,
	TapDance,
	Hoarding,
	FinalExecution,
	CobCannonCompression,
	ChosenOne,
	SlotMachine,
	Transmutation
};

namespace ChosenOneRules
{
inline constexpr int BonusPercent = 33;
inline constexpr double CriticalMultiplier = 2.0;
}

enum class RelayPerkQuality : uint8_t { None, Silver, Gold, Prismatic };

class LawnApp;

struct PlantStarRequirement
{
	SeedType plant;
	int stars;
};

struct RelayPerkDefinition
{
	std::string_view id;
	const char* nameKey;
	const char* name;
	const char* descriptionKey;
	const char* description;
	RelayPerkEffect effect;
	int percentPerLevel;
	int maxLevel = 0;
	std::span<const SeedType> plants{};
	// All entries must be met (AND) before the perk can be offered.
	std::span<const PlantStarRequirement> starRequirements{};
	RelayPerkQuality quality = RelayPerkQuality::Gold;
	std::array<int, 3> qualityPercents{};
	constexpr bool IsCommon() const { return quality == RelayPerkQuality::None; }
	int Percent(RelayPerkQuality theQuality) const
	{
		const auto aTier = static_cast<std::size_t>(theQuality);
		return IsCommon() && aTier >= 1 && aTier <= qualityPercents.size() ? qualityPercents[aTier - 1] : percentPerLevel;
	}
};

std::span<const RelayPerkDefinition> GetRelayPerkDefinitions();
std::string RelayQualityLabel(LawnApp* theApp, RelayPerkQuality theQuality);
std::string RelayPerkDescription(LawnApp* theApp, const RelayPerkDefinition& thePerk, RelayPerkQuality theQuality);

class RelayPerkState
{
public:
	bool CanOffer(const RelayPerkDefinition& thePerk, std::span<const SeedType> theOwnedSeeds, LawnApp* theApp = nullptr) const;
	void AddLevel(const RelayPerkDefinition& thePerk, RelayPerkQuality theQuality);
	int Damage(int theBase, SeedType thePlant, int theExtraPercent = 0, double theIndependentMultiplier = 1.0) const;
	std::int64_t DamageBonusPercent(SeedType thePlant) const;
	std::int64_t SnowPeaChilledDamageBonusPercent() const;
	int PlantHealth(int theBase, SeedType thePlant, int theExtraPercent = 0) const;
	int Interval(int theBase, RelayPerkEffect theEffect, SeedType thePlant = SEED_NONE, int theExtraPercent = 0, int theMinInterval = 12) const;
	int SunflowerProductionSpeedPercent(int theSunflowerCount) const;
	int SeedCost(int theBaseCost, SeedType thePlant) const;
	int PuffShroomRangeBonusPx() const;
	int MatureSunShroomYield(int theBaseYield) const;
	int LilyPadCarrierAttackPercent() const;
	int SeedCooldown(int theBase, SeedType thePlant, int theExtraReducePercent = 0, int theImitaterReducePercent = 0) const;
	int ArmTime(int theBase, SeedType thePlant, int theReducePercent = 0) const;
	bool HasEffect(RelayPerkEffect theEffect, SeedType thePlant) const;
	struct HeldPerk
	{
		const RelayPerkDefinition* definition;
		RelayPerkQuality quality;
		int level;
	};
	std::span<const HeldPerk> HeldPerks() const { return mHeldPerks; }
	std::vector<HeldPerk> ResolveTransmutation(const RelayPerkDefinition& thePerk, RelayPerkQuality theQuality, std::span<const SeedType> theOwnedSeeds, LawnApp* theApp);
	int SlotMachineBonusPercent(int theSlot) const;
	static bool AppliesTo(const RelayPerkDefinition& thePerk, SeedType thePlant);

private:
	std::vector<HeldPerk> mHeldPerks;
	bool mTransmutationUsed = false;
	std::int64_t SelectedCount(const RelayPerkDefinition& thePerk) const;

	std::int64_t SumPercent(RelayPerkEffect theEffect, SeedType thePlant) const;
};
