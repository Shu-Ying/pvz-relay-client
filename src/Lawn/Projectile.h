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

#ifndef __PROJECTILE_H__
#define __PROJECTILE_H__

#include <array>
#include <map>
#include <optional>
#include <cstdint>
#include <utility>
#include "../ConstEnums.h"
#include "GameObject.h"
#include "ReflectedProjectileStatus.h"
#include "System/PlantCriticalHits.h"
#include "System/RelayPerks.h"

class Plant;
class Zombie;
class GridItem;

// Shared forward speed for straight projectiles; puff lifetime extensions
// must divide the range bonus by this value to stay in sync with motion.
constexpr float FORWARD_PROJECTILE_SPEED = 3.33f;
namespace Sexy
{
	class Color;
	class Graphics;
	class Image;
};
using namespace Sexy;

class ProjectileDefinition
{
public:
	ProjectileType          mProjectileType;
	int32_t                 mImageRow;
	int32_t                 mDamage;
	int                     mFreezeBuildupPercent = 0;
	bool                    mColdDamage = false;
	int                     mSplashDamage = 0;
	DamageTag               mDirectDamageTag = DamageTag::Normal;
	int                     mDirectElementBuildupPercent = 0;
};
extern const ProjectileDefinition gProjectileDefinition[NUM_PROJECTILES];

class Projectile : public GameObject
{
public:
	int32_t                 mFrame;
	int32_t                 mNumFrames;
	int32_t                 mAnimCounter;
	float                   mPosX;
	float                   mPosY;
	float                   mPosZ;
	float                   mVelX;
	float                   mVelY;
	float                   mVelZ;
	float                   mAccZ;
	float                   mShadowY;
	bool                    mDead;
	int32_t                 mAnimTicksPerFrame;
	ProjectileMotion        mMotionType;
	ProjectileType          mProjectileType;
	int32_t                 mProjectileAge;
	int                     mFlightStepRemainder = 0;
	int32_t                 mClickBackoffCounter;
	float                   mRotation;
	float                   mRotationSpeed;
	bool                    mOnHighGround;
	int32_t                 mDamageRangeFlags;
	int32_t                 mHitTorchwoodGridX;
	AttachmentID            mAttachmentID;
	float                   mCobTargetX;
	int32_t                 mCobTargetRow;
	ZombieID                mTargetZombieID;
	PlantID                 mBasketballPlantTarget = PLANTID_NULL;
	static constexpr int    BasketballFlightTicks = 120;
	int32_t                 mLastPortalX = -1;
	uint8_t                 mPortalTeleports = 0;
	int32_t                 mPortalCooldown = 0;
	int32_t                 mPortalExitX = -1;
	int32_t                 mOriginRow = -1;
	static constexpr int    MaxPortalTeleports = 4;
	bool                    TryPortalTeleport(GridItem* thePortal, GridItem* theDestinationPortal);
	bool                    mIsBigPea;
	bool                    mSpikedRock = false;
	void                    RockImpact(Zombie& primary, int damage, bool allowControl = true);
	static Image*           RockImage(int variant);
	int                     RockVariant() const { return IsBarragePea() ? 2 : mSpikedRock ? 1 : 0; }
	SeedType                mSourcePlant = SEED_NONE;
	int32_t                 mSourceSeat = -1;
	int                     mSlotMachinePercent = 0;
	int32_t                 mSourcePlantId = -1;
	int8_t                  mStarLevelOverride = -1;
	int32_t                 mBurstId;
	int32_t                 mPuffMaxAge = 75;
	bool                    mIsSniper = false;
	std::array<ZombieID, 8> mHitSetOut{}, mHitSetBack{};
	int                     mPassLimit = 3, mReturnBonus = 0, mTurnX = 800, mPassDamage = 20;
	bool                    mReturning = false;
	uint16_t                mGroundArmorHitCols = 0; // bits 0..8 dedup per column for piercing/bloomerang
	void                    UpdateExplorerTorch();
	void                    UpdateTombRaiserBone();
	void                    UpdateBloomerang();
	float                   mOriginX = 0.0f;
	alignas(void*) int32_t  mRicochetDamage = 0;
	uint8_t                 mCoopOperator = 0;
	bool                    mIsRicochet = false;
	int32_t                 mTorchwoodDirectPercent = 0;
	bool                    mIsBlueFire = false;
	bool                    mIsTidalSpore = false;
	int32_t                 mRicochetExposedDamage = 0;
	uint8_t                 remainingPierces = 0;
	ZombieID                mPiercedZombieIds[2]{};
	int32_t                 mSplitRearDamagePercent = 0;
	int32_t                 mStarNearDamagePercent = 0;
	int32_t                 mStarNearRangePx = 0;
	float                   mOriginY = 0.0f;
	bool                    mIsGoldStar = false;
	int32_t                 mMagnetScrapDamage = 0;
	PlantID                 mSupportingFlowerPot = PlantID::PLANTID_NULL;
	bool                    mExtraCabbage = false;
	int32_t                 mLobFlightPercent = 0;
	int32_t                 mCabbageHealthyDamagePercent = 0;
	int32_t                 mRicochetDamageWithPot = 0;
	int32_t                 mRicochetExposedDamageWithPot = 0;
	int32_t                 mRicochetWeakDamage[2][2]{};
	int32_t                 mMelonSplashPercent = 0;
	bool                    mIsGiantMelon = false;
	bool                    mFromBoostedImitater = false;
	int32_t                 mGatlingSpeedPercent = 0;
	int32_t                 mGatlingTailDamagePercent = 0;
	int32_t                 mGatlingTailArmorPercent = 0;
	int32_t                 mCattailSpikeSpeedPercent = 0;
	int32_t                 mCobFlightReducePercent = 0;
	FamilyElementHit         mFamilyElement{};
	void                     SetFamilyElement(FamilyElementHit theElement);
	Color                    FamilyElementTint() const;
	int32_t                  mFamilyDamagePercent = 0;
	int32_t                  mSporeWaveBaseDamage = 0;
	int32_t                  mSporeRadius = 170;
	int32_t                  mSporeDuration = 15;
	int32_t                  mSporeConvergence = 1;
	// Lazily allocated per projectile. Spore waves only use the first hit.
	mutable std::optional<std::map<ZombieID, int32_t>> mWaveHits;
	double                   FamilyDamageMultiplier() const { return mFamilyDamagePercent * mSporeConvergence / 100.0; }
	void                     InitSporeWave(int theBaseDamage);
	bool                     CanHitSporeTarget(Zombie& theZombie, float theRadius) const;
	bool                     IsSporeWave() const { return mSporeWaveBaseDamage > 0; }
	bool                     IsFamilyMeteor() const { return mFamilyDamagePercent > 0 && mMotionType == MOTION_LOBBED; }
	static constexpr int     SporeWaveSpriteCount = 16;
	std::pair<float, float>  SporeWaveSpritePosition(int theIndex) const;
	float                    SporeWaveRadius() const;
	void                     UpdateSporeWave();
	void                     SetRadialMotion(float theVelX, float theVelY);
	bool                     CanPassTorchwood() const;
	DamageTag                GetDirectDamageTag() const;
	bool                    mSourceStatsCaptured = false;
	int64_t                 mSourceDamageBonusPercent = 0;
	int                     mSourceLocalDamageBonusPercent = 0;
	int                     mSourceChosenBonus = 0;
	int64_t                 mSnowPeaChilledDamageBonusPercent = 0;
	static constexpr uint32_t PROJ_TRAIT_SHIELD_BREAK_FREEZE = 1U << 0;
	static constexpr uint32_t PROJ_TRAIT_ICE_LANCE = 1U << 1;
	static constexpr float IceLanceBlastRadius = 110.0f;
	bool                    IsIceLance() const { return (mHexTraitFlags & PROJ_TRAIT_ICE_LANCE) != 0; }
	uint32_t                mHexTraitFlags = 0;
	bool                    mIceLaneBoosted = false;
	uint16_t                mPuffBoostedSteps = 0;
	bool                    mFinalExecutionDamagePenalty = false;
	PlantDamageCritSnapshot mDamageCrit;
	bool                    mGroundPea = false;
	int                     mBarrageHitsLeft = 0;
	std::array<ZombieID, PeaBarrageRules::MaxPierces + 1> mBarrageHitIds{};
	ReflectedProjectileKind  mReflectedKind = ReflectedProjectileKind::None;
	bool                    mReflectedFromAlly = false;
	bool                    IsBarragePea() const { return mBarrageHitsLeft > 0; }
	void                    ConfigurePeaBarrage();
	void                    RefreshPeaBarrage();
	void                    FollowPeaGround();
	void                    DamageGroundArmorInPeaShockwave(Zombie* theDirectTarget, int theCriticalDamage) const;
	void                    EmitPeaShockwave(Zombie* theDirectTarget, int theCriticalDamage, bool theDamageGroundArmor = true) const;
	Color                   GroundPeaColor() const;
	static constexpr int    GroundPeaFrameSpriteLimit = 240;
	int                     GroundPeaTrailCount() const { return IsBarragePea() ? 5 : 2; }
	std::pair<float, float> GroundPeaTrailPosition(int theIndex) const;
	float                   GroundPeaTrailScale(int theIndex) const;

public:
	Projectile();
	~Projectile();

	void                    ProjectileInitialize(int theX, int theY, int theRenderOrder, int theRow, ProjectileType theProjectileType, bool theIsSniper = false);
	void                    CaptureSourceStats();
	void                    ApplyFriendlyIceBoost();
	void                    DetonateIceLance(Zombie* thePrimary, double theDamageMultiplier);
	static void             DrawIceLance(Graphics* g);
	const PlantDamageCritSnapshot* GetDamageCritSnapshot() const;
	void                    Update();
	void                    Draw(Graphics* g, int& thePeaSpritesLeft);
	void                    DrawShadow(Graphics* g);
	static void DrawShadow(Graphics* g, ProjectileType type, bool lobbed, bool artillery, float x, float y, float z, int cel);
	Image*                  GetDrawAppearance(float& theScale, Color& theTint) const;
	void                    Die();
	void                    DoImpact(Zombie* theZombie);
	void                    UpdateMotion();
	void                    UpdateFlightStep();
	bool                    IsReflected() const { return mReflectedKind != ReflectedProjectileKind::None; }
	bool                    HasDirectProjectilePath() const;
	bool                    HitsDoorFromFront(const Zombie& theZombie) const;
	bool                    CanReflectFromDoor(const Zombie& theZombie) const;
	void                    ReflectFromDoor(Zombie& theZombie) const;
	void                    UpdateReflected();
	void                    CheckForCollision();
	Zombie*                 FindCollisionTarget();
	void                    UpdateLobMotion();
	void                    CheckForHighGround();
	bool                    CantHitHighGround();
	void                    DoSplashDamage(Zombie* theZombie, const GridItem* theSkipObstacle = nullptr);
	void                    TryRicochet(Zombie* theZombie, unsigned int theDamageFlags);
	bool                    CanRicochetTo(Zombie* theZombie);
	void                    UpdateRicochetMotion();
	static constexpr float  FirePeaPivotX = 39.8f;
	static constexpr float  FirePeaPivotY = 38.9f;
	float                   PeaDrawScale() const;
	void                    AttachFirePeaAnimation();
	const ProjectileDefinition&   GetProjectileDef() const;
	bool                    IsCobCannonArtillery() const { return mProjectileType == ProjectileType::PROJECTILE_COBBIG && mSourcePlant == SeedType::SEED_COBCANNON; }
	unsigned int            GetDamageFlags(Zombie* theZombie/* = nullptr*/);
	int                     GetFreezeBuildupPercent(bool theDirectHit = true) const;
	int                     GetElementBuildupPercent() const;
	bool                    IsMelonProjectile() const;
	Rect                    GetProjectileRect();
	void                    UpdateNormalMotion();
	float                   ForwardStep() const;
	Plant*                  FindCollisionTargetPlant();
	bool                    ConvertToFireball(int theGridX, int theTorchwoodDirectPercent = 0, bool theBlueFire = false);
	bool                    IsSplashDamage(Zombie* theZombie/* = nullptr*/);
	void                    PlayImpactSound(Zombie* theZombie);
	bool                    IsZombieHitBySplash(Zombie* theZombie, int theSplashCenterX);
	bool                    PeaAboutToHitTorchwood();

};

#endif
