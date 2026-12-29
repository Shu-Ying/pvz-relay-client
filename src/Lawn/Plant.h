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

#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include "GameObject.h"
#include "ReflectedProjectileStatus.h"
#include "System/PlantStars.h"

class Projectile;

constexpr const int MAX_MAGNET_ITEMS = 5;

enum PlantSubClass : int32_t
{
	SUBCLASS_NORMAL = 0,
	SUBCLASS_SHOOTER = 1
};

enum PlantWeapon : int32_t
{
	WEAPON_PRIMARY,
	WEAPON_SECONDARY
};

enum PlantOnBungeeState : int32_t
{
	NOT_ON_BUNGEE,
	GETTING_GRABBED_BY_BUNGEE,
	RISING_WITH_BUNGEE
};

enum PlantState : int32_t
{
	STATE_NOTREADY,
	STATE_READY,
	STATE_DOINGSPECIAL,
	STATE_SQUASH_LOOK,
	STATE_SQUASH_PRE_LAUNCH,
	STATE_SQUASH_RISING,
	STATE_SQUASH_FALLING,
	STATE_SQUASH_DONE_FALLING,
	STATE_GRAVEBUSTER_LANDING,
	STATE_GRAVEBUSTER_EATING,
	STATE_CHOMPER_BITING,
	STATE_CHOMPER_BITING_GOT_ONE,
	STATE_CHOMPER_BITING_MISSED,
	STATE_CHOMPER_DIGESTING,
	STATE_CHOMPER_SWALLOWING,
	STATE_POTATO_RISING,
	STATE_POTATO_ARMED,
	STATE_POTATO_MASHED,
	STATE_SPIKEWEED_ATTACKING,
	STATE_SPIKEWEED_ATTACKING_2,
	STATE_SCAREDYSHROOM_LOWERING,
	STATE_SCAREDYSHROOM_SCARED,
	STATE_SCAREDYSHROOM_RAISING,
	STATE_SUNSHROOM_SMALL,
	STATE_SUNSHROOM_GROWING,
	STATE_SUNSHROOM_BIG,
	STATE_MAGNETSHROOM_SUCKING,
	STATE_MAGNETSHROOM_CHARGING,
	STATE_BOWLING_UP,
	STATE_BOWLING_DOWN,
	STATE_CACTUS_LOW,
	STATE_CACTUS_RISING,
	STATE_CACTUS_HIGH,
	STATE_CACTUS_LOWERING,
	STATE_TANGLEKELP_GRABBING,
	STATE_COBCANNON_ARMING,
	STATE_COBCANNON_LOADING,
	STATE_COBCANNON_READY,
	STATE_COBCANNON_FIRING,
	STATE_KERNELPULT_BUTTER,
	STATE_UMBRELLA_TRIGGERED,
	STATE_UMBRELLA_REFLECTING,
	STATE_IMITATER_MORPHING,
	STATE_ZEN_GARDEN_WATERED,
	STATE_ZEN_GARDEN_NEEDY,
	STATE_ZEN_GARDEN_HAPPY,
	STATE_MARIGOLD_ENDING,
	STATE_FLOWERPOT_INVULNERABLE,
	STATE_LILYPAD_INVULNERABLE,
	STATE_ICEBERG_WINDUP,
	STATE_ICEBERG_RELEASE
};

enum PLANT_LAYER : int32_t
{
	PLANT_LAYER_BELOW = -1,
	PLANT_LAYER_MAIN,
	PLANT_LAYER_REANIM,
	PLANT_LAYER_REANIM_HEAD,
	PLANT_LAYER_REANIM_BLINK,
	PLANT_LAYER_ON_TOP,
	NUM_PLANT_LAYERS
};

enum PLANT_ORDER : int32_t
{
	PLANT_ORDER_LILYPAD,
	PLANT_ORDER_NORMAL,
	PLANT_ORDER_PUMPKIN,
	PLANT_ORDER_FLYER,
	PLANT_ORDER_CHERRYBOMB
};

enum MagnetItemType : int32_t
{
	MAGNET_ITEM_NONE,
	MAGNET_ITEM_PAIL_1,
	MAGNET_ITEM_PAIL_2,
	MAGNET_ITEM_PAIL_3,
	MAGNET_ITEM_FOOTBALL_HELMET_1,
	MAGNET_ITEM_FOOTBALL_HELMET_2,
	MAGNET_ITEM_FOOTBALL_HELMET_3,
	MAGNET_ITEM_DOOR_1,
	MAGNET_ITEM_DOOR_2,
	MAGNET_ITEM_DOOR_3,
	//MAGNET_ITEM_PROPELLER,
	MAGNET_ITEM_POGO_1,
	MAGNET_ITEM_POGO_2,
	MAGNET_ITEM_POGO_3,
	MAGNET_ITEM_JACK_IN_THE_BOX,
	MAGNET_ITEM_LADDER_1,
	MAGNET_ITEM_LADDER_2,
	MAGNET_ITEM_LADDER_3,
	MAGNET_ITEM_LADDER_PLACED,
	MAGNET_ITEM_SILVER_COIN,
	MAGNET_ITEM_GOLD_COIN,
	MAGNET_ITEM_DIAMOND,
	MAGNET_ITEM_PICK_AXE
};

class MagnetItem
{
public:
	float                   mPosX;
	float                   mPosY;
	float                   mDestOffsetX;
	float                   mDestOffsetY;
	MagnetItemType          mItemType;
};

class Coin;
class Zombie;
class GridItem;
class Reanimation;
class PvzpParticleSystem;

class Plant : public GameObject
{
public:
	SeedType                mSeedType;
	int32_t                 mPlantCol;
	int32_t                 mAnimCounter;
	int32_t                 mFrame;
	int32_t                 mFrameLength;
	int32_t                 mNumFrames;
	PlantState              mState;
	int32_t                 mPlantHealth;
	int32_t                 mPlantMaxHealth;
	int32_t                 mArmorHealth;
	ReflectedProjectileStatus mReflectedStatus{};
	int32_t                 mArmorMaxHealth;
	int32_t                 mSubclass;
	int32_t                 mDisappearCountdown;
	int32_t                 mDoSpecialCountdown;
	int32_t                 mStateCountdown;
	int32_t                 mLaunchCounter;
	int32_t                 mLaunchRate;
	Rect                    mPlantRect;
	Rect                    mPlantAttackRect;
	int32_t                 mTargetX;
	int32_t                 mTargetY;
	int32_t                 mStartRow;
	ParticleSystemID        mParticleID;
	int32_t                 mShootingCounter;
	ReanimationID           mBodyReanimID;
	ReanimationID           mHeadReanimID;
	ReanimationID           mHeadReanimID2;
	ReanimationID           mHeadReanimID3;
	ReanimationID           mBlinkReanimID;
	ReanimationID           mLightReanimID;
	ReanimationID           mSleepingReanimID;
	int32_t                 mBlinkCountdown;
	int32_t                 mRecentlyEatenCountdown;
	int32_t                 mEatenFlashCountdown;
	int32_t                 mBeghouledFlashCountdown;
	float                   mShakeOffsetX;
	float                   mShakeOffsetY;
	MagnetItem              mMagnetItems[MAX_MAGNET_ITEMS];
	ZombieID                mTargetZombieID;
	int32_t                 mWakeUpCounter;
	PlantOnBungeeState      mOnBungeeState;
	SeedType                mImitaterType;
	int32_t                 mPottedPlantIndex;
	bool                    mAnimPing;
	bool                    mDead;
	bool                    mSquished;
	bool                    mIsAsleep;
	bool                    mIsOnBoard;
	bool                    mHighlighted;
	bool                    mSkipStarArmor;
	bool                    mIsMiniCherry;

	// Repeater star burst state: round counter, current burst id and a small
	// ring of recent bursts tracking the last directly-hit zombie per burst.
	struct BurstHit
	{
		int32_t             mBurstId;
		int32_t             mZombieId;
	};
	int32_t                 mAttackCount;
	int32_t                 mCurrentBurstId;
	int32_t                 mBurstShotsRemaining;
	int32_t                 mBurstSubCountdown;
	int32_t                 mBurstSubInterval;
	BurstHit                mBurstHits[8];
	int32_t                 mBurstHitCount;
	int32_t                 mGraveBusterDuration;
	// Scaredy-shroom sniper cycle: 4 normal shots then a sniper; standing up
	// from hiding can ready a sniper early, gated by an internal cooldown.
	uint8_t                 mShotCounter;
	int32_t                 mStandUpSnipeCooldown;
	bool                    mNextShotSniper;
	// Uses padding before the next int32_t to preserve the raw legacy save layout.
	int16_t                 mWallnutArmorRegenTimer = 0;
	// Lily Pad star state: carrier second accumulator, heal timer, cached adjacent
	// count, and cached rate aura (%) applied to plants carried on a Lily Pad.
	int32_t                 mLilyCarryTickAccum;
	int32_t                 mLilyHealTimer;
	int32_t                 mLilyAdjacentCount;
	int32_t                 mLilyAuraRatePercent;
	// Squash 3-star second smash state & launch origin.
	bool                    mHasDoneSecondSmash;
	int32_t                 mSquashLaunchX;
	int32_t                 mSquashLaunchY;
	alignas(void*) ZombieID mKelpSecondTargetID = ZombieID::ZOMBIEID_NULL;
	static constexpr int BurnAshDuration = 40;
	int                     mBurnAshTimer = 0;
	bool                    IsBurningToAsh() const { return mBurnAshTimer > 0; }
	void                    StartBurnToAsh();
	int32_t                 mThreepeaterLaneMask = 0;
	int32_t                 mThreepeaterBurstRow = 0;
	uint8_t                 crushCharges = 0;
	int32_t                 mSpikeCrushImmunity = 0;
	int32_t                 mSpikeHitCountdown = 0;
	uint8_t                 igniteCounter = 0;
	int                     postBreakDRTimer = 0;
	int32_t                 mTallnutDamageRemainder = 0;
	uint8_t                 mSeaShotCounter = 0;
	bool                    mSeaShotPending = false;
	uint8_t                 mLilyCarrierAttackPercent = 0;
	int32_t                 mPlanternActiveTicks = 0;
	int32_t                 mSpikeRockSecondHitCountdown = 0;
	uint8_t                 frontAssistCounter = 0;
	uint8_t                 starShotCounter = 0;
	bool                    mStarVolleyPending = false;
	int32_t                 mSplitAttackBaseInterval = 0;
	float                   mSplitAttackProgress = 0.0f;
	int32_t                 mSplitFrontCountdown = 0;
	int32_t                 mSplitRearCountdown = 0;
	int32_t                 mSplitFrontSubInterval = 0;
	int32_t                 mSplitRearSubInterval = 0;
	uint8_t                 mSplitFrontShots = 0;
	uint8_t                 mSplitRearShots = 0;
	bool                    mSplitLateRearChecked = false;
	int32_t                 mPumpkinAuraRatePercent = 0;
	int32_t                 mFlowerPotCarryTicks = 0;
	int32_t                 mFlowerPotBodyBonus = 0;
	int32_t                 mBaseBodyHealth = 0;
	int                     mSlotMachinePercent = 0;
	int                     mGiftChosen = -1;
	int                     ChosenBonus() const;
	int                     ChosenBonusAdjustment() const;
	int32_t                 mFlowerPotSunRate = 0;
	PlantID                 mSupportingFlowerPot = PlantID::PLANTID_NULL;
	PlantID                 mFlowerPotOccupants[2] = {};
	uint8_t                 throwCounter = 0;
	int32_t                 mCabbageExtraDelay = 0;
	int32_t                 mCabbageAttackInterval = 0;
	ZombieID                mCabbageExtraTarget = ZombieID::ZOMBIEID_NULL;
	int32_t                 caffeineTimer = 0;
	int32_t                 mCaffeineDamagePercent = 0;
	int32_t                 mGarlicOutOfCombatTimer = GarlicStars::OutOfCombatDuration;
	int32_t                 mGarlicRegenTickTimer = GarlicStars::RegenInterval;
	int32_t                 mMelonThrowCounter = 0;
	int32_t                 mPlantedSunCost = 0;
	int32_t                 mImitaterPaidSun = 0;
	int32_t                 mImitaterMorphDuration = 0;
	bool                    mIsImitaterBoosted = false;
	// These bytes occupy the alignment gap before mSunProductionRoundCounter.
	uint8_t                 mRepeaterKillCount = 0;
	uint8_t                 mBurstMixedTargets = 0;
	uint8_t                 mBurstHasTwoHits = 0;
	int32_t                 mSunProductionRoundCounter = 0;
	uint8_t                 mAttackBurstCounter = 0;
	uint8_t                 mFrostRailMissCount = 0;
	int32_t                 mSpikeRockDurability = -1;
	int32_t                 mCobChargeTicks = 0;
	PlantID                 mCoffeeTarget = PlantID::PLANTID_NULL;
	bool                    mCoffeeTargetLoaded = false;
	int8_t                  mStarLevelOverride = -1;
	uint8_t                 mCoopOperator = 0;
	int8_t                  mImitaterTargetStarLevel = -1;
	int32_t                 mWallnutThornsDamage = 0;
	int32_t                 mWallnutThornsCooldown = 0;
	int32_t                 mSunCritMisses = 0;
	int32_t                 mSunCritChargePercent = 0;
	int32_t                 mCriticalRhythmStacks = 0;
	int32_t                 mCriticalRhythmTicks = 0;
	bool                    mIcebergHit = false;
	enum BonkAction { BonkIdle, PunchRight, PunchLeft, PunchBoth, UpperRight, UpperLeft, FlurryStart, Flurry, FlurryEnd };
	int                     mBonkAction = BonkIdle;
	int                     mBonkElapsed = 0;
	int                     mBonkDuration = 0;
	int                     mBonkEnergy = 0; // hundredths of a point
	int                     mBonkSpeedTicks = 0;
	int                     mReedShotCounter = 0;
	int                     mReedElapsed = 0;
	int                     mReedDuration = 0;
	void                    UpdateLightningReed();
	void                    UpdateSnapdragon();
    void                    UpdateSolarSage();
    bool                    TriggerSolarSage(Zombie* attacker);
	bool                    IsSnapdragonBurstReady() const;
	bool                    BonkActive() const { return mSeedType == SEED_BONKCHOY && mBonkAction >= FlurryStart; }
	void                    UpdateBonk(bool advance);
	void                    BonkHit(Zombie& target, bool upper, bool area);

public:
	Plant();

	void                    PlantInitialize(int theGridX, int theGridY, SeedType theSeedType, SeedType theImitaterType, bool theImitaterBoosted = false, int8_t theStarLevelOverride = -1, int8_t theImitaterTargetStarLevel = -1, int theSlotMachinePercent = 0, int theGiftChosen = -1);
	PlantStarTier           ActiveStarEffects() const;
	int                     PlantInterval(int theTicks, int theExtraRatePercent = 0, bool theIsAttack = true) const;
	int                     TotalAttackSpeedBonusPercent() const;
	int                     PlantArmTime(int theTicks) const;
	int                     PlantHealth(int theHealth, int theExtraPercent = 0) const;
	int                     PlantRadius(int theBaseRadius) const;
	void                    Update();
	void                    Animate();
	void                    Draw(Graphics* g);
	void                    MouseDown(int x, int y, int theClickCount);
	void                    DoSpecial();
	void                    Fire(Zombie* theTargetZombie, int theRow, PlantWeapon thePlantWeapon = PlantWeapon::WEAPON_PRIMARY, bool theExtraCabbage = false, bool theGatlingTail = false, uint8_t theVolleyPriorShots = 0);
	Projectile*             FireMeteorBarrageLob(Zombie* theTargetZombie, int theRow, PlantWeapon thePlantWeapon, double theDamageScale, double theControlAndElementScale, bool theIsMergedHighLoad);
	void                    RecordRepeaterKill();
	void                    EvolveRepeater();
	bool                    HasMatchingBurstHits(int theBurstId, int theZombieId, int thePriorShots) const;
	Zombie*                 FindTargetZombie(int theRow, PlantWeapon thePlantWeapon = PlantWeapon::WEAPON_PRIMARY, bool theFocusThreepeater = false, const Zombie* theExcludedZombie = nullptr);
	GridItem*               FindTargetGroundArmor(int theRow, PlantWeapon thePlantWeapon = PlantWeapon::WEAPON_PRIMARY);
	void                    Die();
	bool                    HasArmor() const { return mArmorHealth > 0; }
	bool                    IsSquashInvulnerable() const;
	void                    RecordDamageTakenStat(int theAmount);
	void                    TryWallnutThorns(int theDamageTaken);
	int                     ApplyDamageToLayer(int damage, Zombie* attacker);
	int                     TakeDamage(int theDamage, Zombie* theAttacker = nullptr, bool theIsBite = false, bool theOnTarget = false);
	void                    BreakArmor(Zombie* theAttacker = nullptr);
	void                    OnArmorBroken(Zombie* theAttacker = nullptr);
	void                    UpdateWallnutArmorRegen();
	void                    UpdateProductionPlant();
	void                    TriggerProductionEvent(bool theAllowSunCrit);
	void                    UpdateShooter();
	bool                    FindTargetAndFire(int theRow, PlantWeapon thePlantWeapon = PlantWeapon::WEAPON_PRIMARY);
	void                    BeginBurst(int theBurstId, int theBurstCount, int theFinalInterval);
	bool                    HasBurstHit(int theBurstId, int theZombieId) const;
	void                    RecordBurstHit(int theBurstId, int theZombieId);
	void                    LaunchThreepeater();
	int                     RateAuraPercent(bool theIsAttack = true) const;
	void                    SetLilypadCarrierAttackPercent(int thePercent);
	void                    SetPumpkinAuraRate(int thePercent);
	void                    RecordCriticalRhythm();
	int                     CriticalRhythmSpeedPercent() const;
	static bool             ProducesSun(SeedType theSeed);
	void                    RescaleRateTimers(int theOldBonus, int theNewBonus, bool theAttackOnly = false);
	bool                    CanReceiveCaffeine();
	void                    ApplyCaffeine(int theDuration, int theDamagePercent);
	int                     CaffeineDamagePercent() const;
	int                     SunAuraPercent() const;
	void                    SetFlowerPotSupport(Plant* thePot, bool theAdjustTimer);
	bool                    CountsActiveBattleTime();
	int                     FlowerPotDamagePercent() const;
	int                     ResolveDamage(int theBase, double theMultiplier, const Zombie* theTarget, unsigned int theFlags, int theExtraPercent = 0) const;
	void                    CompleteSeaShot();
	void                    UpdatePlantern();
	void                    FireThreepeaterLanes();
	void                    UpdateThreepeaterHeads();
	bool                    CanTargetWithTangleKelp(Zombie* theZombie);
	void                    GrabTangleKelpTarget(Zombie* theZombie);
	static Image*           GetImage(SeedType theSeedType);
	static int              GetBaseCost(SeedType theSeedType, SeedType theImitaterType = SeedType::SEED_NONE);
	static int              GetCost(SeedType theSeedType, SeedType theImitaterType = SeedType::SEED_NONE);
	static std::string       GetNameString(SeedType theSeedType, SeedType theImitaterType = SeedType::SEED_NONE);
	static std::string       GetToolTip(SeedType theSeedType);
	static int              GetRefreshTime(SeedType theSeedType, SeedType theImitaterType = SeedType::SEED_NONE);
	static bool  IsNocturnal(SeedType theSeedtype);
	static bool  IsFungus(SeedType theSeedType);
	static bool  IsAquatic(SeedType theSeedType);
	static bool  IsFlying(SeedType theSeedtype);
	static bool  IsUpgrade(SeedType theSeedtype);
	static bool  IsShopPurpleCard(SeedType theSeedType);
	void                    UpdateAbilities(bool theRateTick, bool theParalyzed);
	void                    UpdateGarlicRegen();
	void                    Squish(const Zombie* theAttacker = nullptr);
	void                    DoRowAreaDamage(int theDamage, unsigned int theDamageFlags);
	int                     GetDamageRangeFlags(PlantWeapon thePlantWeapon = PlantWeapon::WEAPON_PRIMARY);
	Rect                    GetPlantRect();
	bool                    OccupiesColumn(int theColumn) const;
	Rect                    GetPlantAttackRect(PlantWeapon thePlantWeapon = PlantWeapon::WEAPON_PRIMARY);
	Zombie*                 FindSquashTarget();
	Zombie*                 FindSquashSecondTarget();
	void                    UpdateSquash();
	bool         NotOnGround();
	void                    DoSquashDamage();
	void                    BurnRow(int theRow, bool theCrossFire);
	void                    SpikeweedHit(Zombie* theZombie, int theDamage, unsigned int theDamageFlags, bool theApplySlow);
	void                    SpikeweedPopVehicle(Zombie* theZombie);
	bool                    SpikeweedResistCrush();
	void                    IceZombies();
	void                    BlowAwayFliers();
	void                    UpdateGraveBuster();
	PvzpParticleSystem*      AddAttachedParticle(int thePosX, int thePosY, int theRenderPosition, ParticleEffect theEffect);
	void                    GetPeaHeadOffset(int& theOffsetX, int& theOffsetY);
	bool         MakesSun();
	static void             DrawSeedType(Graphics* g, SeedType theSeedType, SeedType theImitaterType, DrawVariation theDrawVariation, float thePosX, float thePosY);
	void                    KillAllPlantsNearDoom();
	bool                    IsOnHighGround();
	void                    UpdateTorchwood();
	void                    LaunchStarFruit();
	bool                    FindStarFruitTarget(bool* outHasZombieTarget = nullptr);
	void                    UpdateChomper();
	void                    DoBlink();
	void                    UpdateBlink();
	void                    PlayBodyReanim(const char* theTrackName, ReanimLoopType theLoopType, int theBlendTime, float theAnimRate);
	void                    UpdateMagnetShroom();
	MagnetItem*             GetFreeMagnetItem();
	static void             DrawMagnetItem(Graphics* g, MagnetItemType theItemType, float theX, float theY);
	void                    DrawMagnetItems(Graphics* g);
	void                    UpdateDoomShroom();
	void                    UpdateIceShroom();
	void                    UpdatePotato();
	void                    UpdateIceberg();
	bool                    TriggerIceberg(Zombie* target);
	int                     IcebergZone(Zombie& target) const;
	void                    IcebergBlast(Zombie& target);
	int                     CalcRenderOrder();
	void                    AnimateNuts();
	void                    SetSleeping(bool theIsAsleep);
	void                    UpdateShooting();
	void                    DrawShadow(Graphics* g, float theOffsetX, float theOffsetY);
	static void DrawShadow(Graphics* g, float x, float y, SeedType type, PlantState state, bool night,
		float phase, Plant* local = nullptr, std::optional<float> groundY = std::nullopt);
	struct VisualTransform
	{
		float offsetX = 0.0f;
		float offsetY = 0.0f;
		float scaleX = 1.0f;
		float scaleY = 1.0f;
	};
	static VisualTransform ComputeVisualTransform(SeedType seed, PlantState state,
		bool isCompressedCob, bool isMiniCherry, bool isBigTime,
		float graveBusterSinkPx, float wakeUpCounter);
	void                    UpdateScaredyShroom();
	int                     DistanceToClosestZombie();
	void                    UpdateSpikeweed();
	void                    MagnetShroomAttactItem(Zombie* theZombie);
	void                    BeginMagnetDigestion(bool theStoleItem = true);
	void                    FinishMagnetDigestion();
	void                    UpdateSunShroom();
	void                    UpdateBowling();
	void                    AnimatePumpkin();
	void                    UpdateBlover();
	void                    UpdateCactus();
	void                    StarFruitFire(bool theGoldShot = false);
	bool                    UpdateStarredSplitPea();
	void                    UpdateSplitPeaHeads();
	void                    UpdateTanglekelp();
	Reanimation*            AttachBlinkAnim(Reanimation* theReanimBody);
	void                    UpdateReanimColor();
	bool                    IsUpgradableTo(SeedType theUpgradedType);
	void                    UpdateCobCannon();
	bool                    CanAimCobCannon();
	void                    CobCannonFire(int theTargetX, int theTargetY);
	void                    UpdateGoldMagnetShroom();
	bool         IsOnBoard();
	void                    RemoveEffects();
	void                    UpdateCoffeeBean();
	void                    UpdateUmbrella();
	void                    EndBlink();
	void                    AnimateGarlic();
	Coin*                   FindGoldMagnetTarget();
	void                    SpikeweedAttack();
	void                    ImitaterMorph();
	void                    UpdateImitater();
	bool                    IsImitaterBattle();
	void                    RefundDestroyedPlantSun(const Zombie* theAttacker);
	int                     ImitaterBoostPercent() const;
	int                     RepeaterKillRatePercent() const;
	int                     LocalDamageBonusPercent() const;
	void                    UpdateReanim(bool theAdvanceAnimation = true);
	void                    SpikeRockTakeDamage(Zombie* theAttacker);
	void                    SpikeRockPopVehicle(Zombie* theAttacker);
	bool                    AbsorbSpikeVehicleHitWithPumpkin(Zombie* theAttacker);
	bool                    IsSpiky();
	static void  PreloadPlantResources(SeedType theSeedType);
	bool         IsInPlay();
	void                    UpdateNeedsFood() { ; }
	void                    PlayIdleAnim(float theRate);
	void                    UpdateFlowerPot();
	void                    UpdateLilypad();
	void                    GoldMagnetFindTargets();
	bool                    IsAGoldMagnetAboutToSuck();
	bool                    DrawMagnetItemsOnTop();
};

float                       PlantDrawHeightOffset(Board* theBoard, Plant* thePlant, SeedType theSeedType, int theCol, int theRow);
float                       PlantDrawHeightOffset(SeedType theSeedType, int theCol, int theRow,
	bool theHasFlowerPot, bool theIsPoolSquare, bool theHasRoof, bool theHas6Rows, uint32_t theCounter, bool theSquished = false);
float                       PlantFlowerPotHeightOffset(SeedType theSeedType, float theFlowerPotScale);

class PlantDefinition
{
public:
	SeedType                mSeedType;
	Image**                 mPlantImage;
	ReanimationType         mReanimationType;
	int                     mPacketIndex;
	int                     mSeedCost;
	int                     mRefreshTime;
	PlantSubClass           mSubClass;
	int                     mLaunchRate;
	const char*         mPlantName;
	int                     mSpecialFuseTime = 0;
	int                     mSpecialDamage = 0;
	int                     mFreezeBuildupPercent = 0;
	int                     mCraterDuration = 0;
	int                     mGoldCoinChancePercent = 0;
	int                     mTransformWindup = 0;
	DamageTag               mDamageTag = DamageTag::Normal;
	int                     mAttackInterval = 0;
	int                     mAttackDamage = 0;
	int                     mBaseHealth = 300;
	int                     mAttackRangePx = 0;
	int                     mFogHorizontalRadius = 0;
	int                     mFogVerticalRadius = 0;
};
extern const std::array<PlantDefinition, NUM_SEED_TYPES> gPlantDefs;

const PlantDefinition& GetPlantDefinition(SeedType theSeedType);
