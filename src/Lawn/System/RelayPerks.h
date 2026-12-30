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
	SnowPeaFrostRail,
	SlotMachine,
	DoubleMagazine,
	Reserve,
	Transmutation,
	FamilyElement,
	FamilyCritical,
	WallnutThorns,
	SuperGlove,
	Stats, Production, Haste, Intensity, CriticalRhythm, SlowTempo, SunProductionRate, ProductionOnly,
	BottomlessPocket,
	ScoreRootRecycleSilver, ScoreRootRecycleGold, ScoreSunCompound, ScoreRushHorn, ScoreFrugalReroll,
    CattailMagic,
    BonkMaster,
    FlowerDiscount,
    LobberMeteorShower,
};

namespace ChosenOneRules
{
inline constexpr int BonusPercent = 33;
}

enum class RelayPerkQuality : uint8_t { None, Silver, Gold, Prismatic };

struct RelaySlotMachineBonus
{
	int damagePercent = 0;
	int cooldownReducePercent = 0;
	int sunDiscountPercent = 0;
	int slotCount = 0;
	int idleTicks = 0;
	int purplePityPlantings = 0;
	int jackpotPercent = 0;
};

class LawnApp;
enum class ElementType : uint8_t;
enum class PlantFamily : uint8_t { None, Pea, Lobber, Mushroom };

constexpr PlantFamily GetPlantFamily(SeedType thePlant)
{
	switch (thePlant)
	{
	case SEED_PRIMAL_PEASHOOTER: case SEED_PEASHOOTER: case SEED_SNOWPEA: case SEED_REPEATER:
	case SEED_THREEPEATER: case SEED_SPLITPEA: case SEED_GATLINGPEA:
		return PlantFamily::Pea;
	case SEED_CABBAGEPULT: case SEED_KERNELPULT: case SEED_MELONPULT: case SEED_WINTERMELON:
		return PlantFamily::Lobber;
	case SEED_PUFFSHROOM: case SEED_FUMESHROOM: case SEED_SCAREDYSHROOM:
	case SEED_SEASHROOM: case SEED_GLOOMSHROOM:
		return PlantFamily::Mushroom;
	default:
		return PlantFamily::None;
	}
}

struct PeaBarrageRules
{
	static constexpr int MaxPierces = 8;
	int pierceCount;
	int damagePercent;
	int radiusPx;
	double elementRatio;
	int secondHitPercent;
	int laterHitPercent;

	double ShockwaveMultiplier(int previousHits) const
	{
		const int scale = previousHits == 0 ? 100 : previousHits == 1 ? secondHitPercent : laterHitPercent;
		return damagePercent * scale / 10000.0;
	}
};

PeaBarrageRules GetPeaBarrageRules();

struct FamilyElementHit
{
	ElementType type{};
	int buildupPercent = 0;
	int splashPercent = 0;

	DamageTag Tag() const;
	unsigned int DamageFlags(unsigned int theFlags) const;
};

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
	RelayPerkQuality OfferQuality() const;
	std::array<int, 3> qualityPercents{};
	PlantFamily family = PlantFamily::None;
	ElementType familyElement{};
	constexpr bool IsCommon() const { return quality == RelayPerkQuality::None; }
	bool SupportsQuality(RelayPerkQuality theQuality) const;
	int Percent(RelayPerkQuality theQuality) const;
	int Weight() const;
	int MaxLevel() const;
	bool Enabled() const;
};

std::span<const RelayPerkDefinition> GetRelayPerkDefinitions();
const RelayPerkDefinition* PickWeightedRelayPerk(std::span<const RelayPerkDefinition* const> thePool);
int SuperGloveCooldownTicks();
int RelayPerkNumber(std::string_view theId, std::string_view theField, int theDefault, int theMin, int theMax);
int RelayPerkSecondaryPercent(const RelayPerkDefinition& thePerk, RelayPerkQuality theQuality);
struct WallnutThornsRules
{
	int damageThreshold;
	int damage;
	int rangeTiles;
	int cooldownTicks;
};
WallnutThornsRules GetWallnutThornsRules();
std::string FormatTiles(int thePixels);
std::string RelayPerkTitle(LawnApp* app, const RelayPerkDefinition& perk, RelayPerkQuality quality, bool transformed = false);
std::string RelayQualityLabel(LawnApp* theApp, RelayPerkQuality theQuality);
std::string RelayPerkDescription(LawnApp* theApp, const RelayPerkDefinition& thePerk, RelayPerkQuality theQuality);
std::string RelayPerkAlmanacDescription(LawnApp* theApp, const RelayPerkDefinition& thePerk, RelayPerkQuality theQuality);

class RelayPerkState
{
public:
	bool CanOffer(const RelayPerkDefinition& thePerk, RelayPerkQuality theQuality, std::span<const SeedType> theOwnedSeeds, LawnApp* theApp = nullptr) const;
	void AddLevel(const RelayPerkDefinition& thePerk, RelayPerkQuality theQuality, bool fromTransmutation = false,
		std::string_view pollutionId = {}, int pollutionTier = 0);
	int Damage(int theBase, SeedType thePlant, int theExtraPercent = 0, double theIndependentMultiplier = 1.0) const;
	std::int64_t DamageBonusPercent(SeedType thePlant) const;
	std::int64_t HealthBonusPercent(SeedType thePlant) const;
	std::int64_t RateBonusPercent(RelayPerkEffect theEffect, SeedType thePlant) const;
	std::int64_t SnowPeaChilledDamageBonusPercent() const;
	int PlantHealth(int theBase, SeedType thePlant, int theExtraPercent = 0) const;
	int Interval(int theBase, RelayPerkEffect theEffect, SeedType thePlant = SEED_NONE, int theExtraPercent = 0, int theMinInterval = 12) const;
	int SunflowerProductionSpeedPercent(int theSunflowerCount) const;
	int SeedCost(int theBaseCost, SeedType thePlant) const;
	bool HasSeedCostModifier(SeedType thePlant) const;
	int PuffShroomRangeBonusPx() const;
	int MatureSunShroomYield(int theBaseYield) const;
	int LilyPadCarrierAttackPercent() const;
	int SeedCooldown(int theBase, SeedType thePlant, int theExtraReducePercent = 0, int theImitaterReducePercent = 0,
		int theSlotReducePercent = 0, int theChosenReducePercent = 0, int theStageReducePercent = 0, double theSeatReduction = 0.0) const;
	double GlobalCooldownRemainingRatio(double theSeatReduction = 0.0) const;
	int CriticalRatePercent(SeedType thePlant) const;
	int ElementBuildupBonusPercent() const;
	int SlowTempoDamagePercent() const;
	int ProjectileSpeedBasisPoints(int theChosenSpeedPercent) const;
	int ArmTime(int theBase, int theReducePercent) const;
	FamilyElementHit FamilyElement(SeedType thePlant) const;
	const RelayPerkDefinition* FamilyCritical(SeedType thePlant) const;
	int FamilyCriticalRatePercent(SeedType thePlant) const;
	bool HasEffect(RelayPerkEffect theEffect, SeedType thePlant) const;
	struct HeldPerk
	{
		const RelayPerkDefinition* definition;
		RelayPerkQuality quality;
		int level;
		bool fromTransmutation = false;
		std::string pollutionId;
		int pollutionTier = 0;
	};
	std::span<const HeldPerk> HeldPerks() const { return mHeldPerks; }
	bool TransmutationUsed() const { return mTransmutationUsed; }
	void SetTransmutationUsed(bool theUsed) { mTransmutationUsed = theUsed; }
	std::vector<HeldPerk> ResolveTransmutation(const RelayPerkDefinition& thePerk, RelayPerkQuality theQuality, std::span<const SeedType> theOwnedSeeds, LawnApp* theApp);
	RelaySlotMachineBonus SlotMachineBonus(int theSlot) const;
	int MagazineCapacity(int slot, int totalSlots) const;
	int ReserveOpeningSun() const;
	int ReserveFlagSun() const;
	int ScoreRootRecyclePercent() const;
	bool HasScoreSunCompound() const;
	bool HasScoreRushHorn() const;
	bool HasScoreFrugalReroll() const;
	static bool AppliesTo(const RelayPerkDefinition& thePerk, SeedType thePlant);

private:
	bool HasFamilyElementConflict(const RelayPerkDefinition& thePerk) const;
	std::vector<HeldPerk> mHeldPerks;
	bool mTransmutationUsed = false;
	std::int64_t SelectedCount(const RelayPerkDefinition& thePerk) const;

public:
    int FlowerDiscountSun() const;
private:
	std::int64_t SumPercent(RelayPerkEffect theEffect, SeedType thePlant) const;
};
