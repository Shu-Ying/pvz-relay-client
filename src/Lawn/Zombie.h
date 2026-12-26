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

#ifndef __ZOMBIE_H__
#define __ZOMBIE_H__

#include "System/EnemyHex.h"
#include "System/Explorer.h"
#include <cstdint>
#include "GameObject.h"
#include "ReflectedProjectileStatus.h"
#include "../GameConstants.h"
#include "System/ZombieElementComponent.h"

constexpr const int MAX_ZOMBIE_FOLLOWERS = 4;
constexpr const int NUM_BOBSLED_FOLLOWERS = 3;
constexpr const int NUM_BACKUP_DANCERS = 4;
constexpr const int NUM_BOSS_BUNGEES = 3;

inline constexpr int RENDER_GROUP_SHIELD = 1;
inline constexpr int RENDER_GROUP_OVER_SHIELD = 3;

enum ZombieAttackType : int32_t
{
	ATTACKTYPE_CHEW,
	ATTACKTYPE_DRIVE_OVER,
	ATTACKTYPE_VAULT,
	ATTACKTYPE_LADDER
};

enum ZombieParts : int32_t
{
	PART_BODY,
	PART_HEAD,
	PART_HEAD_EATING,
	PART_TONGUE,
	PART_ARM,
	PART_HAIR,
	PART_HEAD_YUCKY,
	PART_ARM_PICKAXE,
	PART_ARM_POLEVAULT,
	PART_ARM_LEASH,
	PART_ARM_FLAG,
	PART_POGO,
	PART_DIGGER
};

struct ZombieHelmAppearance
{
	HelmType type = HELMTYPE_NONE;
	uint8_t damageStage = 0;
	bool operator==(const ZombieHelmAppearance&) const = default;
};

struct ZombieHelmVisual
{
	ZombieHelmAppearance inner, outer;
	bool headAnchored = false;
	float fallbackX = 0.0f, fallbackY = 0.0f;

	bool HasOverlay() const
	{
		return outer.type != HELMTYPE_NONE ||
			(headAnchored ? inner.type != HELMTYPE_NONE : inner.type == HELMTYPE_FOOTBALL);
	}
};

class ZombieDrawPosition
{
public:
	int                             mHeadX;
	int                             mHeadY;
	int                             mArmY;
	float                           mBodyY;
	float                           mImageOffsetX;
	float                           mImageOffsetY;
	float                           mClipHeight;
};

struct BobsledDrawInfo
{
	float x = 0.0f;
	float y = 0.0f;
	int damageStage = 0;
	int flash = 0;
	Color tint = Color::White;
	bool drawBack = false;
	bool drawFront = false;
};

class Plant;
class Projectile;
class Reanimation;
class PvzpParticleSystem;
enum class ZombieThrowMotion : uint8_t { None, Thrown, Bouncing, Arriving, Landing, Grabbed };
enum class ZombieBounceSource : uint8_t { None, Umbrella, Blover };

class Zombie : public GameObject
{
public:
	enum
	{
		ZOMBIE_WAVE_DEBUG = -1,
		ZOMBIE_WAVE_CUTSCENE = -2,
		ZOMBIE_WAVE_UI = -3,
		ZOMBIE_WAVE_WINNER = -4,
		ZOMBIE_WAVE_VASE_DROP = -5,
		ZOMBIE_WAVE_RELAY = -6,
        ZOMBIE_WAVE_PUPPETEER = -7
	};

public:
	ZombieType			            mZombieType;
	ZombiePhase			            mZombiePhase;
	float				            mPosX;
	float				            mPosY;
	float				            mVelX;
	int32_t                         mAnimCounter;
	int32_t                         mGroanCounter;
	int32_t                         mAnimTicksPerFrame;
	int32_t                         mAnimFrames;
	int32_t                         mFrame;
	int32_t                         mPrevFrame;
	bool                            mVariant;
	bool                            mIsEating;
	int32_t                         mJustGotShotCounter;
	int32_t                         mShieldJustGotShotCounter;
	int32_t                         mShieldRecoilCounter;
	int32_t                         mZombieAge;
	ZombieHeight                    mZombieHeight;
	int32_t                         mPhaseCounter;
	int32_t                         mFromWave;
	bool                            mDroppedLoot;
	int32_t                         mZombieFade;
	mutable uint8_t                 mWidescreenSpawnFadeState = 0; // Client-only visual fade state (0=init, 1=fading, 2=off)
	bool                            mFlatTires;
	int32_t                         mUseLadderCol;
	int32_t                         mTargetCol;
	float                           mAltitude;
	bool                            mHitUmbrella;
	Rect                            mZombieRect;
	Rect                            mZombieAttackRect;
	int32_t                         mChilledCounter;
	int32_t                         mButteredCounter;
	int32_t                         mIceTrapCounter;
	float                           mLegacyFreezeMeter = 0.0f;
	int32_t                         mLegacyFreezeImmuneCounter = 0;
	int32_t                         mLegacyFreezeDecayDelayCounter = 0;
	uint8_t                         mSporeStacks;
	int32_t                         mCorrodedTimer;
	int16_t                         mCorrodeBonusPercent = 0;
	int16_t                         mCorrodeArmorExtraPercent = 0;
	bool                            mGarlicWeaknessPending = false;
	// Hypno-shroom star state: contagion marker, owner/bonus snapshot and the
	// last zombie that landed a lethal hit (for contagion target priority).
	bool                            mCanSpreadHypnoOnDeath = false;
	int32_t                         mHypnoOwnerPlayerId = -1;
	int32_t                         mCharmOwnerSeat = -1;
	int32_t                         mHypnoHealthPercent = 0;
	int32_t                         mHypnoDamagePercent = 0;
	ZombieID                        mLastZombieAttackerID = ZombieID::ZOMBIEID_NULL;
	bool                            mMindControlled;
	bool                            mBlowingAway;
	bool                            mHasHead;
	bool                            mHasArm;
	bool                            mHasObject;
	bool                            mInPool;
	bool                            mOnHighGround;
	bool                            mYuckyFace;
	int32_t                         mYuckyFaceCounter;
	HelmType                        mHelmType;
	int32_t                         mBodyHealth;
	int32_t                         mBodyMaxHealth;
	int32_t                         mHelmHealth;
	int32_t                         mHelmMaxHealth;
	ShieldType                      mShieldType;
	int32_t                         mShieldHealth;
	int32_t                         mShieldMaxHealth;
	int32_t                         mFlyingHealth;
	int32_t                         mFlyingMaxHealth;
	bool                            mDead;
	ZombieID                        mRelatedZombieID;
	ZombieID                        mBungeePayloadID = ZombieID::ZOMBIEID_NULL;
	bool                            mAirdropped = false;
	ZombieID                        mFollowerZombieID[MAX_ZOMBIE_FOLLOWERS];
	bool                            mPlayingSong;
	int32_t                         mParticleOffsetX;
	int32_t                         mParticleOffsetY;
	AttachmentID                    mAttachmentID;
	int32_t                         mSummonCounter;
	ReanimationID                   mBodyReanimID;
	float                           mScaleZombie;
	float                           mVelZ;
	float                           mOriginalAnimRate;
	PlantID                         mTargetPlantID;
	int32_t                         mBossMode;
	int32_t                         mTargetRow;
	int32_t                         mBossBungeeCounter;
	int32_t                         mBossStompCounter;
	int32_t                         mBossHeadCounter;
	ReanimationID                   mBossFireBallReanimID;
	ReanimationID                   mSpecialHeadReanimID;
	int32_t                         mFireballRow;
	bool                            mIsFireBall;
	bool                            mBossSpitContacted = false;
	struct BossFireballInstance
	{
		ReanimationID reanimId = ReanimationID::REANIMATIONID_NULL;
		int row = 0;
		bool isFire = false;
		uint64_t actionSeq = 0;
	};
	std::vector<BossFireballInstance> mBossFireballs;
	ReanimationID                   mMoweredReanimID;
	ReanimationID                   mZombatarHeadReanimID;
	int32_t                         mLastPortalX;
	uint8_t                         mRelayPortalVisits = 0;
	bool                            mHasIceShroomAftershock = false;
	std::vector<PlantID> mIcebergFields;
	bool mIcebergEventPending = false;
	int mIcebergEventDepth = 0;
	void ApplyIcebergPulse(int percent, int chill, int owner);
	void DispatchIcebergEvent();
	uint8_t                         mGarlicCoopOperator = 0;
	uint8_t                         mHypnoCoopOperator = 0;
	ZombieElementComponent          mElement;
	struct ElementSlot
	{
		ElementType mType = ElementType::None;
		float mGauge = 0.0f;       // 0.0f ~ 100.0f
		int mLastHitTick = 0;      // Board tick of last hit by same element
	};
	ElementSlot                     mElementSlots[2]{};
	int32_t                         mIceShroomOwnerPlayerId = -1;
	uint8_t                         mIceShroomCoopOperator = 0;
	uint8_t                         mBurnHelmSplitCarry = 0;
	int64_t                         mIceShroomDamageBonusPercent = 0;
	uint64_t                        mIceShroomRelaySequence = 0;
	int32_t                         mFrostPulseCooldown = 0;
	int32_t                         mRadiationTickCooldown = 0;
	int32_t                         mGarlicWeakTimer = 0;
	int                             kelpSlowTimer = 0;
	int                             spikeSlowTimer = 0;
	int                             mPlantStunTimer = 0;
	int32_t                         mDoorReflectionHits = 0;
	ReflectedProjectileStatus       mReflectedStatus{};
	ExplorerState                   mExplorer{};
	ZombieElementReactions          mElementReactions;
	ZombieElementResistance         mElementResistance;
	int                             tidalKnockbackCooldown = 0;
	int                             bloverKnockbackCooldown = 0;
	int                             splitRearKnockbackCooldown = 0;
	int                             primalControlCooldown = 0;
	struct BonkAssist { PlantID plant; int ticks; };
	std::vector<BonkAssist> mBonkAssists;
	int mBonkBleed = 0;
	int mBonkOwner = -1;
	int mBonkOperator = 0;
	static constexpr int ElectricCharTicks = 35;
	bool mElectricCharred = false;
	int mElectricCharTimer = 0;
	void AwardBonkEnergy();
	void UpdateBonkEffects();
	bool BonkUppercutReady();
	void                            ApplyRockImpact(bool guaranteed, int bonus);
	float                           mKnockbackDrawOffset = 0.0f;
	uint32_t                        mKnockbackStartTick = 0;
	PlantID                         mTorchwoodBiteTarget = PlantID::PLANTID_NULL;
	int                             mTorchwoodBiteTicks = 0;
	int                             mNewspaperBiteStacks = 0;
	float                           mNewspaperBiteProgress = 0.0f;
	PlantID                         mNewspaperPlantTarget = PlantID::PLANTID_NULL;
	ZombieID                        mNewspaperZombieTarget = ZombieID::ZOMBIEID_NULL;
	bool                            mInstantKillImmune = false;
	int                             mDeathMarks = 0;
	HelmType                        mExtraHelmType = HELMTYPE_NONE;
	int32_t                         mExtraHelmHealth = 0;
	bool                            mIsEnraged = false;
	uint8_t                         mSecondhandArmorMask = 0; // bit0=inner helm, bit1=outer helm, bit2=shield
	uint16_t                        mArmorPickupSpeedTicks = 0;

	int mEnemyHexInitialPoints = 0;
	int mEnemyHexInitialMaxHealth = 0;
	int mEnemyHexAge = 0;
	int mEnemyHexBarrierHealth = 0;
	int mEnemyHexBarrierTicks = 0;
	int mEnemyHexRepairTicks = 0;
	int mEnemyHexExtraMaxOverride = 0;
	bool mEnemyHexBarrierTriggered = false;
	bool mEnemyHexLethalRelayBuffed = false;
	bool mEnemyHexDeathBurst = false;
	PersonalCorruption mPersonalCorruption{};
	bool mNoSunDrop = false;
	bool mRelayedNoSunDrop = false;
	uint16_t mArmorPickupHealTicks = 0;

	static int GetUnitPointCost(ZombieType theKind, HelmType theHelm, HelmType theExtraHelm, ShieldType theShield);
	bool HasPersonalCorruption() const { return !mPersonalCorruption.Empty(); }
	bool PersonalCorruptionActive() const;
	void StampLocalPersonalCorruption();
	bool HasEnemyHex(EnemyHex theHex) const;
	int EnemyHexControlDuration(int theTicks) const;
	float EnemyHexSlow(float theRatio) const;
	float EnemyHexMoveMultiplier() const;
	double GiantTossImpSpeedBonus() const;
	bool EnemyHexFrenzy() const;
	int ExtraHelmMaxHealth() const;
	void InitializeEnemyHexes();
	void InitializeEnemyHexArmor();
	void ApplyRelayStageBodyHealth();
	double RelayFlagHealthBonus() const;
	double RelayWaveSpeedBonus() const;
	void UpdateEnemyHexes();
	void ApplyEnemyHexArrival();
	int EffectiveGlobalDrBp() const;
	int EffectiveExplosionResistBp() const;
	int ApplyEnemyHexDamage(int theDamage, bool thePiercingOrSplash, bool theIsExplosion = false, bool theApplyGlobalDr = false);
	void EnemyHexDeathBurst();
	void EndEnemyHexElement();
	void RefreshEnemyHexArmorImages();
	static bool UsesPlainLayeredTracks(ZombieType theType);
	bool UsesPlainLayeredTracks() const;
	void TryDropGroundArmorOnDeath();
	void TryPickupGroundArmor();
	void TryImpAirPickupGroundArmor();
	void ApplyArmorPickupBuff();
	int32_t                         mInitialArmorExperience = 0;
	int32_t                         mInitialScoreValueBp = -1;
	int                             ScoreModeValueBp() const;

public:
	static constexpr int            DefaultBlindBoxShellHealth = 75;
	static int                      BlindBoxShellHealth();
	bool                            mIsBlindBox = false;
	bool                            mBlindBoxSunEgg = false;
	ZombieType                      mBlindBoxRealType = ZombieType::ZOMBIE_INVALID;
	HelmType                        mBlindBoxRealHelmType = HelmType::HELMTYPE_NONE;
	HelmType                        mBlindBoxRealExtraHelmType = HelmType::HELMTYPE_NONE;
	ShieldType                      mBlindBoxRealShieldType = ShieldType::SHIELDTYPE_NONE;
	int                             mBlindBoxRealBodyMaxHealth = 0;
	uint64_t                        mBossActionSeq = 0;
	uint64_t                        mBossLastBend = 0;
	bool                            mBossDeathStarted = false;
	int                             mBossSmokeLevel = 0;
	int                             mBossExecuteCooldown = 0;
	uint32_t                        mArmorPickupHealCarry = 0;
	double                          mChargeInterruptProgress = 0;
	int                             mBossBungeeCount = NUM_BOSS_BUNGEES;
	int                             mBossBungeeMinCol = 1;
	bool                            mBungeeAllowHeavy = true;

	void                            ConvertToBlindBoxShell(ZombieType theRealType, HelmType theRealHelm, HelmType theRealExtraHelm, ShieldType theRealShield, bool theSunEgg, int theShellHp = 0, int theRealBodyMaxHealth = 0);
	bool                            GetBlindBoxVaseTransform(SexyMatrix3& theMatrix) const;
	static void                     DrawBlindBoxVase(Graphics* g, const SexyMatrix3& theMatrix, const Color& theTint, const Color& theFlash);
	void                            ClearDeathStatus();
	void                            BreakBlindBox(int theOverflowDamage, unsigned int theDamageFlags, SeedType theSource, DamageTag theDamageTag, int theOwnerPlayerId, int theSourcePlantId, const Projectile* theProjectile, bool theFromBurn);
	Zombie();
	~Zombie();

	void                            ZombieInitialize(int theRow, ZombieType theType, bool theVariant, Zombie* theParentZombie, int theFromWave, bool theWalkingBobsled = false);
	void                            Animate();
	void                            TryTidalKnockback();
	void                            TrySplitRearKnockback();
	bool                            TryClampedKnockback(float theDistance, bool allowGiant = false);
	void                            ApplyKnockback(float theDestination);
	float                           GetKnockbackDrawOffset() const;
	bool                            IsBloverGustTarget();
	void                            OnTallnutIntercept(Plant* thePlant);
	static constexpr int MaxTallnutThrowStunTicks = 1000;
	static constexpr float PlantStunStarScale = 0.55f;
	bool                            GetPlantStunStarPosition(int theIndex, float& theX, float& theY);
	void                            ApplyPlantStun(int theTicks, bool theUseEnemyHexModifiers = true);
	void                            UpdateTorchwoodBiteDamage();
	float                           GroundSlowMultiplier(float theMoveRatio) const;
	bool                            ResistsInstantKill() const;
	bool                            HasFinalExecution(SeedType theSource, unsigned int theDamageFlags, int theOwnerPlayerId, const Projectile* theProjectile = nullptr) const;
	bool                            IsEliteOrGiant() const;
	int                             DeathMarkThresholdCap() const;
	int                             FinalExecutionThresholdPercent(SeedType theSource = SEED_NONE) const;
	void                            TriggerSoulBlast(SeedType theSource, int theOwnerPlayerId);
	void                            CheckIfPreyCaught();
	void                            EatZombie(Zombie* theZombie);
	void                            EatPlant(Plant* thePlant);
	void                            Update();
	void                            DieNoLoot();
	void                 DieWithLoot();
	void                            Draw(Graphics* g);
	int                             GetWidescreenSpawnFadeAlpha() const;
//  void                            DrawZombie(Graphics* g, const ZombieDrawPosition& theDrawPos);
//  void                            DrawZombieWithParts(Graphics* g, const ZombieDrawPosition& theDrawPos);
	void                            DrawZombiePart(Graphics* g, Image* theImage, int theFrame, int theRow, const ZombieDrawPosition& theDrawPos);
	void                            DrawBungeeCord(Graphics* g, int theOffsetX);
	bool                            TakeDamage(int theDamage, unsigned int theDamageFlags, SeedType theSource = SEED_NONE, DamageTag theDamageTag = DamageTag::Normal, int theOwnerPlayerId = -1, int theSourceBonusPercent = 0, int theFreezeBuildupPercent = 0, int theStarLevelOverride = -1, int theElementBuildupPercent = 0, bool theIceTrapChill = false, int theSourcePlantId = -1, uint64_t theRelayIceSequence = 0, bool theCriticalResolved = false, const struct PlantDamageCritSnapshot* theCritSnapshot = nullptr, const Projectile* theProjectile = nullptr, ZombieID theReactionOrigin = ZombieID::ZOMBIEID_NULL, int theFamilyAreaBaseDamage = 0, double theElementBuildupRatio = 1.0, int* resolvedDirect = nullptr);
	bool                            TryPlantDamageCrit(int& theDamage, unsigned int theDamageFlags, SeedType theSource, DamageTag theDamageTag, int theOwnerPlayerId,
		const struct PlantDamageCritSnapshot* theCritSnapshot = nullptr, int theSourcePlantId = -1);
	void                            NotifyPlantDamageCrit(SeedType theSource, int theSourcePlantId, int theFinalDamage);
	void                            LaunchFamilyCriticalAttack(SeedType theSource, int theSourcePlantId,
		const Projectile* theProjectile, int theAreaBaseDamage, unsigned int theDamageFlags);
	void                            RecordStarKill(SeedType theSource, int theOwnerPlayerId = -1);
	SeedType                        RelayHypnotizedAttackSource() const;
	void                 SetRow(int theRow);
	float                           GetPosYBasedOnRow(int theRow);
	void                            ApplyChill(bool theIsIceTrap);
	void                            ApplyChillForTicks(int theTicks, bool playSound = true);
	void                            UpdateZombieBungee();
	void                            BungeeLanding();
	bool                            EffectedByDamage(unsigned int theDamageRangeFlags, bool theIncludeBobsledRiders = false);
	void                            PickRandomSpeed();
	void                            UpdateZombiePolevaulter();
	void                            UpdateZombieDolphinRider();
	void                            PickBungeeZombieTarget(int theColumn);
	bool                            IsPayloadBungee() const;
	int                             CountBungeesTargetingSunFlowers();
	bool                            HasPendingBungeePayload() const;
	Zombie*                         GetBungeePayload() const;
	float                           BungeePayloadDrawOffsetY(const Zombie& thePayload) const;
	Plant*                          FindPlantTarget(ZombieAttackType theAttackType);
	void                            CheckSquish(ZombieAttackType theAttackType);
	void                            RiseFromGrave(int theCol, int theRow);
	void                            UpdateZombieRiseFromGrave();
	void                            UpdateDamageStates(unsigned int theDamageFlags, bool theAshDeath);
	void                            UpdateZombiePool();
	void                            CheckForPool();
	void                            GetDrawPos(ZombieDrawPosition& theDrawPos);
	void                            UpdateZombieHighGround();
	void                            CheckForHighGround();
	bool                            IsOnHighGround();
	void                            DropLoot();
	bool                            TrySpawnLevelAward();
	void                 StartZombieSound();
	void                            StopZombieSound();
	void                            UpdateZombieJackInTheBox();
	void                            DrawZombieHead(Graphics* g, const ZombieDrawPosition& theDrawPos, int theFrame);
	void                            UpdateZombiePosition();
	Rect                            GetZombieRect();
	Rect                            GetZombieAttackRect();
	void                            UpdateZombieWalking();
	void                            UpdateZombieBobsled();
	void                            BobsledCrash();
	Plant*                          IsStandingOnSpikeweed();
	void                            CheckForZombieStep();
	void                            CountExpectedMowers() { ; }
	void                 OverrideParticleColor(PvzpParticleSystem* aParticle);
	void                 OverrideParticleScale(PvzpParticleSystem* aParticle);
	void                            PoolSplash(bool theInToPoolSound);
	void                            UpdateZombieFlyer();
	void                            UpdateZombiePogo();
	void                            UpdateZombieNewspaper();
	void                            CheckNewspaperBite();
	void                            AddNewspaperBiteStack();
	int                             ResolveNewspaperBiteDamage(double theBonus = 0.0);
	void                            LandFlyer(unsigned int theDamageFlags);
	void                            UpdateZombieDigger();
	bool                            IsWalkingBackwards();
	PvzpParticleSystem*              AddAttachedParticle(int thePosX, int thePosY, ParticleEffect theEffect);
	void                            PogoBreak(unsigned int theDamageFlags);
	void                            UpdateZombieFalling();
	void                            UpdateZombieDancer();
	ZombieID                        SummonBackupDancer(int theRow, int thePosX);
	void                            SummonBackupDancers();
	int                             GetDancerFrame();
	void                            BungeeStealTarget();
	void                            BungeeLiftTarget();
	void                            CreateBungeePayload();
	void                            ReleaseBungeePayload(bool theIntercepted);
	bool                            CheckBungeeUmbrella();
	void                            UpdateYuckyFace();
	void                            DrawIceTrap(Graphics* g, const ZombieDrawPosition& theDrawPos, bool theFront);
	void                            DrawGroundSlowEffects(Graphics* g, const ZombieDrawPosition& theDrawPos);
	static void                     DrawGroundSlowEffects(Graphics* g, float theFootX, float theFootY, bool theInPool, bool theWalking,
		bool theSpikeSlow, bool theKelpSlow, uint32_t theTick, int theSpikeTimer = 0, int theKelpTimer = 24);
	static void                     DrawPlantStunStars(Graphics* g, const Rect& theBounds, uint32_t theTick);
	static void                     DrawPyroPoisonSparks(Graphics* g, const Rect& theBounds, uint32_t theTick);
	bool                            GetIceTrapDrawInfo(const ZombieDrawPosition& theDrawPos, float& theX, float& theY, float& theScale) const;
	bool                            HitIceTrap(int theBaseDamage, int theFlatDamage, int theOwnerPlayerId, int64_t theDamageBonusPercent, bool theAftershock, int theFreezeBuildupPercent, uint64_t theRelayIceSequence, int theSourcePlantId);
	void                            MarkIceShroomAftershock(int theOwnerPlayerId, int64_t theDamageBonusPercent, uint64_t theRelayIceSequence);
	bool                            CanReceiveMushroomDamage(bool theCanFreezeJack = false);
	int                             GetHelmDamageIndex();
	int                             GetExtraHelmDamageIndex() const;
	static int                      LayeredHelmHealth(HelmType theType);
	static Image*                   LayeredHelmImage(HelmType theType, int theStage);
	static int                      LayeredShieldHealth(ShieldType theType);
	static bool                     SupportsLayeredArmor(ZombieType theType);
	bool                            UsesLayeredArmor() const;
	void                            EquipLayeredArmor(HelmType theHelm, HelmType theExtraHelm, ShieldType theShield);
	void                            RestoreArmor(HelmType theHelm, int theHelmHp, HelmType theExtraHelm,
	                                             int theExtraHelmHp, ShieldType theShield, int theShieldHp, bool theEnraged);
	void                            RefreshLayeredArmorTracks();
	ZombieHelmVisual                GetHelmVisual();
	void                            GetBodyDrawColors(Color& theTint, Color& theAdditive, bool& theUseAdditive);
	static void                     DrawLayeredHelms(Graphics* g, Reanimation* theBody, const ZombieHelmVisual& theVisual);
	static void                     DrawLayeredNewspaper(Graphics* g, Reanimation* theBody, int theDamageIndex);
	void                            DrawLayeredNewspaper(Graphics* g, Reanimation* theBody);
	bool                            GetLayeredNewspaperDrawInfo(Reanimation* theBody, Sexy::Image*& theImage,
	                                                            Sexy::SexyMatrix3& theMatrix, float& theAlpha);
	int                             GetHealthBarY(int theDefaultY);
	int                             TakeExtraHelmDamage(int theDamage, unsigned int theFlags);
	void                            UpdateShieldDamageImage();
	int                             GetShieldDamageIndex();
	void                            DrawReanim(Graphics* g, const ZombieDrawPosition& theDrawPos, int theBaseRenderGroup);
	void                            UpdatePlaying();
	bool                            NeedsMoreBackupDancers();
	void                            ConvertToNormalZombie();
	void                            UpdateDancerWalking() { ; }
	void                            StartEating();
	void                            StopEating();
	void                            UpdateAnimSpeed();
	void                 ReanimShowPrefix(const char* theTrackPrefix, int theRenderGroup);
	void                            PlayDeathAnim(unsigned int theDamageFlags, bool theAshDeath = false);
	void                            UpdateDeath();
	void                            DrawShadow(Graphics* g);
	static void DrawShadow(Graphics* g, float x, float y, float scale, bool night, bool pool);
	static void DrawEnemyHexBarrier(Graphics* g, int x, int y, int width);
	bool                            HasShadow();
	Reanimation*                    LoadReanim(ReanimationType theReanimationType);
	int                  TakeFlyingDamage(int theDamage, unsigned int theDamageFlags);
	int                             TakeShieldDamage(int theDamage, unsigned int theDamageFlags, SeedType theSource = SEED_NONE);
	int                             TakeHelmDamage(int theDamage, unsigned int theDamageFlags, SeedType theSource = SEED_NONE);
	void                            TakeBodyDamage(int theDamage, unsigned int theDamageFlags, SeedType theSource, int theOwnerPlayerId, int theSourcePlantId = -1, uint64_t theRelayIceSequence = 0, bool theDelayedBurn = false, bool theFinalExecution = false, DamageTag theDamageTag = DamageTag::Normal, const Projectile* theProjectile = nullptr);
	void                            RecordRelayDamage(int theDamage, SeedType theSource, int theOwnerPlayerId = -1, uint64_t theRelayIceSequence = 0, bool theDelayedBurn = false, bool thePyroTick = false);
	void                            AttachShield();
	void                            DetachShield();
	void                            UpdateReanim();
	void                            GetTrackPosition(const char* theTrackName, float& thePosX, float& thePosY);
	void                            LoadPlainZombieReanim();
	void                            ShowDoorArms(bool theShow);
	void                 ReanimShowTrack(const char* theTrackName, int theRenderGroup);
	void                 PlayZombieAppearSound();
	void                            StartMindControlled();
	bool                            IsFlying();
	void                            DropHead(unsigned int theDamageFlags);
	bool                            CanTargetPlant(Plant* thePlant, ZombieAttackType theAttackType);
	void                            UpdateZombieCatapult();
	Plant*                          FindCatapultTarget();
	void                            ZombieCatapultFire(Plant* thePlant, Zombie* theZombie);
	Zombie*                         FindCatapultZombieTarget();
	void                            UseCarriedLadder();
	void                            BeginJackCountdown();
	bool                            HasValidJackBlastTarget();
	void                            StartJackRush();
	void                            TriggerJackRushOrCountdown();
	float                           JackRushMoveMultiplier() const;
	int32_t                         mPoleRunTicks = 0;
	int32_t                         mCarriedLadders = 0;
	int32_t                         mJackRiskTicks = 0;
	float                           mJackDistance = 0.0f;
	float                           mDolphinJumpTraveled = 0.0f;
	int32_t                         mDolphinJumpStartCol = -1;
	int                             WaterwayColumn(float theAhead = 0.0f);
	bool                            TryWaterwayTurn();
	void                            UpdateWaterwayTurn();
	void                            SyncSpawnedPoolState(bool thePlaySplash);
	void                            SetWaterwayPool(bool theInPool, bool theSplash);
	void                            RefreshWaterwayAfterDisplacement();
	ZombiePhase                     WaterwaySwimmingPhase() const;
	void                            UpdateClimbingLadder();
	void                            UpdateZombieGargantuar();
	int                             GetBodyDamageIndex();
	void                            ApplyBurn(int theDamage = 1800, SeedType theSource = SEED_NONE,
		DamageTag theDamageTag = DamageTag::Explosive, unsigned int theDamageFlags = 18U, int theBurnBuildupPercent = 0,
		int theOwnerPlayerId = -1, int theSourcePlantId = -1,
		const struct PlantDamageCritSnapshot* theCritSnapshot = nullptr, const Projectile* theProjectile = nullptr, ZombieID theReactionOrigin = ZombieID::ZOMBIEID_NULL);
	void                            AddSporeStack(const int (&theDamage)[2][2], SeedType theSource, unsigned int theRangeFlags);
	void                            SporeBurst(const int (&theDamage)[2][2], SeedType theSource, unsigned int theRangeFlags);
	bool                            CanBeHypnotized();
	void                            ApplyHypnoStarSnapshot(int theHealthPercent, int theDamagePercent, int theOwnerPlayerId, bool theCanSpread);
	void                            TryHypnoContagion();
	void                            StartTimedFreeze(int theDuration, bool theRestored = false);
	int                             IceShroomFreezeDuration();
	void                            FinishFreeze(bool theDispatchAftershock = true);
	bool                            AddElement(ElementType theType, int thePercent, SeedType theSource, int theOwnerPlayerId,
		bool theExtendPoison = false, bool theEnvironmental = false, ZombieID theReactionOrigin = ZombieID::ZOMBIEID_NULL,
		double theBuildupRatio = 1.0, bool theAllowShockChains = true,
		int theIceDuration = ZombieElementComponent::IceDuration);
	int                             FindElementSlot(ElementType theType) const;
	static constexpr int            GetOtherSlotIndex(int theIdx) { return theIdx == 0 ? 1 : 0; }
	void                            ClearElementSlot(int theIdx);
	int                             CurrentElementTick() const;
	int                             ApplyElementToSlots(ElementType theType, float theDeltaGauge, int theCurrentTick);
	bool                            TryTriggerDualSlotReaction(int thePrimaryIdx, int theSecondaryIdx, SeedType theSource, int theOwnerPlayerId);
	bool                            TryTriggerReactionPair(ElementType theElemA, ElementType theElemB, ElementType theTriggerElem,
		bool theTriggeredByFullSlot, SeedType theSource, int theOwnerPlayerId, ZombieID theReactionOrigin = ZombieID::ZOMBIEID_NULL);
	void                            ActivatePoisonState(int theMinTicks, SeedType theSource, int theOwnerPlayerId);
	void                            ApplySuperconductArmorDamage(int theBaseDamage);
	int                             CountAliveMetalArmor() const;
	float                           ShockConductivityMultiplier() const;
	void                            TriggerShockOverload(SeedType theSource, int theOwnerPlayerId, int theBuildupPercent, double theBuildupRatio, bool theAllowChains);
	void                            MigrateLegacyElementSlot();
	void                            RestoreElement(const ZombieElementComponent& theElement);
	void                            UpdateElement();
	void                            SpreadPoisonOnDeath();
	void                            SpreadElementPoison(SeedType theSource, int theOwnerPlayerId);
	void                            ResolveElementReaction(const ZombieElementComponent& thePrevious, ElementType theIncoming, SeedType theSource, int theOwnerPlayerId, uint8_t theBurnCarry);
	int                             TakeHelmetLayersDamage(int theDamage, unsigned int theFlags, SeedType theSource,
		int theOwnerPlayerId, uint64_t theRelayIceSequence, bool theDelayedElement = false);
	void                            ApplyElementDamage(int theDamage, SeedType theSource, int theOwnerPlayerId, ElementType theType);
	void                            LimitRestoredPoisonDamage();
	void                            UpdateBurn();
	bool                            ZombieNotWalking();
	Zombie*                         FindZombieTarget();
	void                 PlayZombieReanim(const char* theTrackName, ReanimLoopType theLoopType, int theBlendTime, float theAnimRate);
	void                            UpdateZombieBackupDancer();
	ZombiePhase                     GetDancerPhase();
	bool                            IsMovingAtChilledSpeed();
	void                            RefreshExplorerVisualTracks();
	void                            ExtinguishExplorer();
	void                            UpdateExplorer();
	void                            StartWalkAnim(int theBlendTime);
	Reanimation*                    AddAttachedReanim(int thePosX, int thePosY, ReanimationType theReanimType);
	void                            DragUnder();
	static void          SetupDoorArms(Reanimation* aReanim, bool theShow);
	static void                     SetupReanimLayers(Reanimation* aReanim, ZombieType theZombieType);
	bool                 IsOnBoard() const;
	void                            DrawButter(Graphics* g, const ZombieDrawPosition& theDrawPos);
	bool                            IsImmobilizied();
	bool                            ApplyButter();
	float                           ZombieTargetLeadX(float theTime);
	void                            UpdateThrownZombie();
	void                            LandThrownZombie();
	void                            StartThrownZombie(float theX, float theAltitude, float theVelX, float theVelZ);
	bool                            TryBounceThrownZombie(ZombieBounceSource theSource);
	void                            StartBounceArrival(ZombieBounceSource theSource, int theColumn, bool theMissingObject);
	void                            FinishBounceAsKill();
	bool                            IsGargantuarThrowTarget(Zombie& theTarget);
	Zombie*                         FindGargantuarThrowTarget();
	void                            ExplodeDeathBox();

	ZombieThrowMotion               mThrowMotion = ZombieThrowMotion::None;
	ZombieBounceSource              mBounceSource = ZombieBounceSource::None;
	uint16_t                        mThrowArmorRollState = 0; // bits 0..8 rolled cols, bit 9 picked in flight
	ZombiePhase                     mPhaseBeforeThrow = PHASE_ZOMBIE_NORMAL;
	ZombieID                        mGargantuarThrowTarget = ZOMBIEID_NULL;
	ZombieID                        mThrowGrabber = ZOMBIEID_NULL;
	int32_t                         mThrowMotionTicks = 0;
	float                           mThrowStartX = 0.0f;
	float                           mThrowLandX = 0.0f;
	int32_t                         mAllyThrowCount = 0;
	int32_t                         mAllyThrowCooldown = 0;
	bool                            mHasBeenBounced = false;
	bool                            mDeathBoxPending = false;
	bool                            mJackRushing = false;
	void                            SquishAllInSquare(int theX, int theY, ZombieAttackType theAttackType);
	void                            RemoveIceTrap();
	bool                            IsBouncingPogo();
	float                           PogoBouncePeakHeight() const;
	bool                            IsPogoAboveProjectile();
	int                             GetBobsledPosition();
	BobsledDrawInfo                 GetBobsledDrawInfo(const ZombieDrawPosition& theDrawPos, bool theBeforeZombie);
	void                            DrawBobsledReanim(Graphics* g, const ZombieDrawPosition& theDrawPos, bool theBeforeZombie);
	void                            BobsledDie();
	struct CharredVisual
	{
		ReanimationType reanimType = REANIM_ZOMBIE_CHARRED;
		float offsetX = 22.0f;
		float offsetY = -10.0f;
	};
	static CharredVisual            ResolveCharredVisual(ZombieType theType, bool theWalkingBackwards);
	Reanimation*                    PlayCharredAnimation();
	bool                            CanBeElectricCharred();
	void                            ApplyElectricChar(SeedType source, int owner);
	static void                     DrawElectricChar(Graphics* g, Reanimation& anim, Rect bounds, unsigned tick, bool reduced);
	void                            BobsledBurn(SeedType theSource = SEED_NONE);
	bool                            IsBobsledTeamWithSled();
	bool                            CanBeFrozen();
	bool                            CanBeChilled();
	void                            UpdateZombieSnorkel();
	void                            ReanimIgnoreClipRect(const char* theTrackName, bool theIgnoreClipRect);
	void                            SetAnimRate(float theAnimRate);
	void                            ApplyAnimRate(float theAnimRate);
	bool                 IsDeadOrDying();
	void                            DrawDancerReanim(Graphics* g);
	void                            DrawBungeeReanim(Graphics* g);
	void                            DrawBungeeTarget(Graphics* g);
	bool                            GetBungeeTarget(float& x, float& y);
	int                             GetBungeeCordClip();
	bool                            GetDancerSpotlight(Color& color);
	void                            BungeeDie();
	void                            ZamboniDeath(unsigned int theDamageFlags);
	void                            CatapultDeath(unsigned int theDamageFlags);
	bool                            SetupDrawZombieWon(Graphics* g);
	void                            WalkIntoHouse();
	int                             HouseBreachX() const;
	void                            UpdateZamboni();
	void                            UpdateZombieChimney();
	void                            UpdateLadder();
	void                            DropArm(unsigned int theDamageFlags);
	bool                            CanLoseBodyParts();
	void                            DropHelm(unsigned int theDamageFlags);
	void                            DropShield(unsigned int theDamageFlags);
	void                            ReanimReenableClipping();
	void                            UpdateBoss();
	void                            BossPlayIdle();
	void                            BossRVLanding();
	void                            BossStompContact();
	bool                            BossAreBungeesDone();
	void                            BossBungeeSpawn();
	void                            BossSpawnAttack(int theTargetRow = -1);
	void                            BossBungeeAttack();
	void                            BossRVAttack();
	void                            BossSpawnContact();
	void                            BossBungeeLeave();
	void                            BossStompAttack();
	bool                            BossCanStompRow(int theRow);
	void                            BossDie();
	void                            ApplyBossDamageArt(int theIndex);
	void                            BossHeadAttack();
	void                            BossHeadSpitContact();
	void                            BossHeadSpit();
	void                            UpdateBossFireball();
	void                            BossDestroyFireball();
	void                            BossDestroyIceballInRow(int theRow = -1);
	void                            DiggerLoseAxe();
	void                            BungeeDropZombie(Zombie* theDroppedZombie, int theGridX, int theGridY);
	void                            ShowYuckyFace(bool theShow);
	void                            AnimateChewSound();
	void                            AnimateChewEffect();
	void                            UpdateActions();
	void                            CheckForBoardEdge();
	void                            UpdateYeti();
	void                            DrawBossPart(Graphics* g, BossPart theBossPart);
	void                            BossSetupReanim();
	void                            MowDown();
	void                            UpdateMowered();
	void                            DropFlag();
	void                            SetupZombatarFlagReanim(int theRecordIndex);
	void                            ApplyZombatarHead(const uint8_t* theRecord);
	void                            DropPole();
	void                            DrawBossBackArm(Graphics* g, const ZombieDrawPosition& theDrawPos);
	static void                     PreloadZombieResources(ZombieType theZombieType);
	void                            BossStartDeath();
	void                            RemoveColdEffects();
	void                            BossHeadSpitEffect();
	static constexpr int            BossBackLegGroup = 4;
	static constexpr int            BossFrontLegGroup = 5;
	static constexpr int            BossBackArmGroup = 6;
	static constexpr int            BossFireballAdditiveGroup = 7;
	void                            DrawBossFireBall(Graphics* g);
	void                            UpdateZombiePeaHead();
	void                            UpdateZombieJalapenoHead();
	void                            ApplyBossSmokeParticles(bool theEnable);
	void                            UpdateZombiquarium();
	bool                            ZombiquariumFindClosestBrain();
	void                            UpdateZombieGatlingHead();
	void                            UpdateZombieSquashHead();
	bool                            IsTanglekelpTarget();
	bool                            HasYuckyFaceImage();
	bool                            IsTangleKelpTarget();
	bool                            IsFireResistant();
	void                 EnableMustache(bool theEnableMustache);
	void                 EnableFuture(bool theEnableFuture);
	void                 EnableDance();
	void                            LayZamboniIce(int theIceX);
	void                            BungeeDropPlant();
	void                            RemoveButter();
	void                            BalloonPropellerHatSpin(bool theSpinning);
	void                            DoDaisies();
	static bool          ZombieTypeCanGoOnHighGround(ZombieType theZombieType);
	bool IsVaseDropTarget() const { return mFromWave == ZOMBIE_WAVE_VASE_DROP; }
	bool CanHitVaseDrop(unsigned int theRangeFlags) const;
	static bool          ZombieTypeCanGoInPool(ZombieType theZombieType);
	void                            SetupWaterTrack(const char* theTrackName);
	void                            BurnRow(int theRow);
	void                            SetupReanimForLostHead();
	void                            SetupReanimForLostArm(unsigned int theDamageFlags);
	bool                            IsSquashTarget(Plant* theExcept);
	static bool			IsZombotany(ZombieType theZombieType);
    uint64_t mPrototypeGeneration = 0;
    bool mPrototypeNetwork = false;
    bool mPrototypeDeparting = false;
    bool mPrototypeDepartureReady = false;
    int mPrototypeBoss = 0;
    int mPrototypeTick = 0;
    int mPrototypeSkill = 0;
    int mPrototypePuppetHP = 2700;
    int mPrototypeWindow = 0;
    int mPrototypeLastCell = -1;
    float mPrototypeStartX = 0, mPrototypeStartY = 0;
    float mPrototypeEndX = 0, mPrototypeEndY = 0;
    int mPrototypePullCount = 0;
    unsigned int mPrototypePullMembers[3][3] = {};
    int mPrototypePullOriginalX[3][3] = {};
    int mPrototypePullOriginalY[3][3] = {};
    bool mPrototypePullMoving[3] = {};
    void ResetPrototypePull(int index);
    void CancelPrototypePulls();
    int mPrototypeTravelTicks = 0;
    unsigned int mPrototypePullIDs[3] = {};
    int mPrototypePullFrom[3] = {};
    int mPrototypePullTo[3] = {};
    ZombieID mPrototypeParent = ZOMBIEID_NULL;
    bool PrototypeVulnerable() const;
    void UpdatePrototypeBoss();
    void DrawPrototypeBoss(Graphics* g);
};

class ZombieDefinition
{
public:
	ZombieType                      mZombieType;
	ReanimationType                 mReanimationType;
	int                             mZombieValue;
	int                             mStartingLevel;
	int                             mFirstAllowedWave;
	int                             mPickWeight;
	const char*                 mZombieName;
	int                             mFreezeResistancePercent = 0;
	int                             mDebuffResistancePercent = 0;
};
extern const ZombieDefinition gZombieDefs[NUM_ZOMBIE_TYPES];

const ZombieDefinition&            GetZombieDefinition(ZombieType theZombieType);

#endif
