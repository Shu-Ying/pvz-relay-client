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
#include "Lawn/System/ActiveGameConfig.h"
#include "Lawn/System/RelaySyncEncoderV2.h"
#include "Lawn/System/MeteorShowerSideTable.h"
#include "Lawn/System/WeatherVfx.h"
#include "imagelib/ImageLib.h"
#include "Board.h"
#include "System/UmbrellaWear.h"
#include "System/Explorer.h"
#include "System/TombRaiserSideTable.h"
#include "Plant.h"
#include "Zombie.h"
#include "Cutscene.h"
#include "Projectile.h"
#include "../LawnApp.h"
#include "../Resources.h"
#include "../GameConstants.h"
#include "../PvzpLib/PvzpFoley.h"
#include "../PvzpLib/PvzpDebug.h"
#include "../PvzpLib/Reanimator.h"
#include "../PvzpLib/Attachment.h"
#include "../PvzpLib/PvzpParticle.h"
#include "Widget/AchievementsScreen.h"
#include "System/AttributeResolution.h"
#include "System/PlayerInfo.h"
#include "System/PlantStars.h"
#include "graphics/MemoryImage.h"
#include "System/RelayClient.h"
#include <algorithm>
#include <cmath>

constinit const ProjectileDefinition gProjectileDefinition[] = {
	{ .mProjectileType = ProjectileType::PROJECTILE_PEA, .mImageRow = 0, .mDamage = 20 },
	{ .mProjectileType = ProjectileType::PROJECTILE_SNOWPEA, .mImageRow = 0, .mDamage = 20, .mFreezeBuildupPercent = 5, .mColdDamage = true },
	{ .mProjectileType = ProjectileType::PROJECTILE_CABBAGE, .mImageRow = 0, .mDamage = 40 },
	{ .mProjectileType = ProjectileType::PROJECTILE_MELON, .mImageRow = 0, .mDamage = 80, .mSplashDamage = 26 },
	{ .mProjectileType = ProjectileType::PROJECTILE_PUFF, .mImageRow = 0, .mDamage = 20,
		.mDirectDamageTag = DamageTag::Poison, .mDirectElementBuildupPercent = ZombieElementComponent::PuffProjectilePercent },
	{ .mProjectileType = ProjectileType::PROJECTILE_WINTERMELON, .mImageRow = 0, .mDamage = 100, .mFreezeBuildupPercent = 5, .mColdDamage = true, .mSplashDamage = 32 },
	{ .mProjectileType = ProjectileType::PROJECTILE_FIREBALL, .mImageRow = 0, .mDamage = 40,
		.mDirectDamageTag = DamageTag::Fire, .mDirectElementBuildupPercent = ZombieElementComponent::FirePeaPercent },
	{ .mProjectileType = ProjectileType::PROJECTILE_STAR, .mImageRow = 0, .mDamage = 20,
		.mDirectDamageTag = DamageTag::Shock, .mDirectElementBuildupPercent = ZombieElementComponent::ShockStarBuildupPercent },
	{ .mProjectileType = ProjectileType::PROJECTILE_SPIKE, .mImageRow = 0, .mDamage = 20 },
	{ .mProjectileType = ProjectileType::PROJECTILE_BASKETBALL, .mImageRow = 0, .mDamage = 75 },
	{ .mProjectileType = ProjectileType::PROJECTILE_KERNEL, .mImageRow = 0, .mDamage = 20 },
	{ .mProjectileType = ProjectileType::PROJECTILE_COBBIG, .mImageRow = 0, .mDamage = 1800 },
	{ .mProjectileType = ProjectileType::PROJECTILE_BUTTER, .mImageRow = 0, .mDamage = 40 },
	{ .mProjectileType = ProjectileType::PROJECTILE_ZOMBIE_PEA, .mImageRow = 0, .mDamage = 20 },
	{ .mProjectileType = ProjectileType::PROJECTILE_MAGNET_SCRAP, .mImageRow = 0, .mDamage = 0 },
	{ .mProjectileType = PROJECTILE_BLOOMERANG, .mImageRow = 0, .mDamage = 20 },
	{ .mProjectileType = PROJECTILE_PRIMAL_PEA, .mImageRow = 0, .mDamage = 50 },
	{ .mProjectileType = PROJECTILE_EXPLORER_TORCH, .mImageRow = 0, .mDamage = 0 },
	{ .mProjectileType = PROJECTILE_TOMB_RAISER_BONE, .mImageRow = 0, .mDamage = 0 }
};

Projectile::Projectile()
{
}

Projectile::~Projectile()
{
	AttachmentDie(mAttachmentID);
}

void Projectile::CaptureSourceStats()
{
	if (mSourcePlant == SEED_NONE)
		return;

	const auto& aPerks = mApp->GetRelayPerks();
	const Plant* aPlant = mSourcePlantId == -1 ? nullptr :
		mBoard->mPlants.DataArrayTryToGet(static_cast<unsigned>(mSourcePlantId));
	const int aChosenBonus = aPlant ? aPlant->ChosenBonus() : mBoard->ChosenPlantBonusPercent(mSourcePlant);
	mSourceChosenBonus = aChosenBonus;
	mStarLevelOverride = static_cast<int8_t>(mBoard->ActivePlantStarLevel(mSourcePlant, mStarLevelOverride));
	mSourceDamageBonusPercent = aPerks.DamageBonusPercent(mSourcePlant) + aChosenBonus +
		aPerks.SlowTempoDamagePercent();
	mSourceLocalDamageBonusPercent = mBoard->ProjectileLocalDamageBonus(this);
	mFinalExecutionDamagePenalty = aPerks.HasEffect(RelayPerkEffect::FinalExecution, SEED_NONE);
	if (mSourcePlant == SEED_SNOWPEA)
	{
		mSnowPeaChilledDamageBonusPercent = aPerks.SnowPeaChilledDamageBonusPercent();
		if (aPerks.HasEffect(RelayPerkEffect::SnowPeaIcebreaker, mSourcePlant))
			mHexTraitFlags |= PROJ_TRAIT_SHIELD_BREAK_FREEZE;
	}
	if (mApp->mPlayerInfo)
		mDamageCrit = mApp->mPlayerInfo->mPlantCriticalHits.SnapshotDamageCrit(mSourcePlant,
			(aChosenBonus + aPerks.CriticalRatePercent(mSourcePlant)) / 100.0);
	if (mProjectileType == ProjectileType::PROJECTILE_COBBIG && mSourcePlant != SeedType::SEED_COBCANNON &&
		mDamageCrit.multiplier > 1.5)
	{
		mDamageCrit.multiplier = 1.5;
	}
	mSourceStatsCaptured = true;
}

const PlantDamageCritSnapshot* Projectile::GetDamageCritSnapshot() const
{
	return mSourceStatsCaptured ? &mDamageCrit : nullptr;
}

namespace
{
constexpr float PeaGroundHeight = 67.0f;
constexpr float PeaGroundOffset = 42.0f;
}

void Projectile::ConfigurePeaBarrage()
{
	if ((mProjectileType != PROJECTILE_PRIMAL_PEA && mProjectileType != PROJECTILE_PEA && mProjectileType != PROJECTILE_SNOWPEA && mProjectileType != PROJECTILE_FIREBALL) ||
		(mMotionType != MOTION_STRAIGHT && mMotionType != MOTION_BACKWARDS && mMotionType != MOTION_THREEPEATER) ||
		GetPlantFamily(mSourcePlant) != PlantFamily::Pea || !mBoard->IsLocalPlantOwner(mSourceSeat) ||
		!mApp->GetRelayPerks().FamilyCritical(mSourcePlant))
		return;

	if (IsIceLance())
	{
		mGroundPea = true;
		FollowPeaGround();
		return;
	}

	RefreshPeaBarrage();
}

void Projectile::RefreshPeaBarrage()
{
	if (IsIceLance())
		return;
	// Ice can raise the chance in flight. The same roll also resolves critical damage.
	if (mDamageCrit.fixedRoll == PlantDamageCritSnapshot::UnsetRoll)
		mDamageCrit.fixedRoll = static_cast<uint32_t>(Sexy::Rand());
	if (!IsBarragePea() && mDamageCrit.RollHit())
	{
		mBarrageHitsLeft = GetPeaBarrageRules().pierceCount + 1;
		mGroundPea = true;
		if (mProjectileType == PROJECTILE_PRIMAL_PEA)
			mRotation = mRotationSpeed = 0.0f;
		FollowPeaGround();
		if (mProjectileType == PROJECTILE_FIREBALL)
			AttachFirePeaAnimation();
	}
}

void Projectile::FollowPeaGround()
{
	mShadowY = mBoard->GetPosYBasedOnRow(mPosX + mWidth * 0.5f, mRow) + PeaGroundHeight;
	mPosY = mShadowY - PeaGroundOffset;
	mPosZ = 0.0f;
	mX = static_cast<int>(mPosX);
	mY = static_cast<int>(mPosY);
}

Color Projectile::GroundPeaColor() const
{
	switch (mFamilyElement.type)
	{
	case ElementType::Fire: return Color(255, 121, 39);
	case ElementType::Ice: return Color(147, 226, 255);
	case ElementType::Poison: return Color(76, 211, 106);
	case ElementType::Shock: return Color(165, 151, 255);
	default:
		if (mProjectileType == PROJECTILE_FIREBALL)
			return mIsBlueFire ? Color(96, 200, 255) : Color(255, 121, 39);
		return Color(157, 255, 77);
	}
}

std::pair<float, float> Projectile::GroundPeaTrailPosition(int theIndex) const
{
	const float aDirection = mMotionType == MOTION_BACKWARDS ? 1.0f : -1.0f;
	const float aX = mPosX + aDirection * (theIndex + 1) * (IsBarragePea() ? 11.0f : 8.0f);
	const float aY = mBoard->GetPosYBasedOnRow(aX + mWidth * 0.5f, mRow) + PeaGroundHeight - PeaGroundOffset;
	return {aX, aY};
}

float Projectile::GroundPeaTrailScale(int theIndex) const
{
	return IsBarragePea() ? 1.15f - 0.16f * theIndex : 0.72f - 0.18f * theIndex;
}

void Projectile::DamageGroundArmorInPeaShockwave(Zombie* theDirectTarget, int theCriticalDamage) const
{
	if (!mBoard || !theDirectTarget || theCriticalDamage <= 0)
		return;
	const auto aRules = GetPeaBarrageRules();
	if (aRules.damagePercent == 0)
		return;
	const Rect aBounds = theDirectTarget->GetZombieRect();
	const int anX = std::clamp(static_cast<int>(mPosX + mWidth * 0.5f), aBounds.mX, aBounds.mX + aBounds.mWidth);
	const int aY = static_cast<int>(mBoard->GetPosYBasedOnRow(static_cast<float>(anX), mRow) + PeaGroundHeight);
	const auto anElement = aRules.elementRatio > 0.0 ? mFamilyElement : FamilyElementHit{};
	const unsigned int aFlags = anElement.DamageFlags(
		(1U << DAMAGE_SOURCE_RESOLVED) | (1U << DAMAGE_AREA_OR_PIERCING) | (1U << DAMAGE_NO_CHILL));
	const int aArmorDamage = AttributeResolution::ApplyIndependentMultiplier(theCriticalDamage, aRules.ShockwaveMultiplier(0));
	if (aArmorDamage <= 0)
		return;
	for (GridItem* aGridItem : mBoard->mGridItems)
	{
		if (!aGridItem || !aGridItem->IsDestructibleObstacleActive())
			continue;
		if (GetCircleRectOverlap(anX, aY, aRules.radiusPx, mBoard->GetDestructibleGridItemRect(aGridItem)))
			mBoard->DamageDestructibleGridItem(aGridItem, aArmorDamage, aFlags, DamageTag::Normal, false, true);
	}
}

void Projectile::EmitPeaShockwave(Zombie* theDirectTarget, int theCriticalDamage, bool theDamageGroundArmor) const
{
	const auto aRules = GetPeaBarrageRules();
	const Rect aBounds = theDirectTarget->GetZombieRect();
	const int anX = std::clamp(static_cast<int>(mPosX + mWidth * 0.5f), aBounds.mX, aBounds.mX + aBounds.mWidth);
	const int aY = static_cast<int>(mBoard->GetPosYBasedOnRow(static_cast<float>(anX), mRow) + PeaGroundHeight);
	mBoard->AddPeaShockwave(anX, aY, aRules.radiusPx, GroundPeaColor());
	theDirectTarget->mJustGotShotCounter = std::max(theDirectTarget->mJustGotShotCounter, 12);

	if (theCriticalDamage <= 0 || aRules.damagePercent == 0)
		return;
	if (theDamageGroundArmor)
		DamageGroundArmorInPeaShockwave(theDirectTarget, theCriticalDamage);
	const auto anElement = aRules.elementRatio > 0.0 ? mFamilyElement : FamilyElementHit{};
	const int aBuildup = anElement.buildupPercent;
	const unsigned int aFlags = anElement.DamageFlags(
		(1U << DAMAGE_SOURCE_RESOLVED) | (1U << DAMAGE_AREA_OR_PIERCING) | (1U << DAMAGE_NO_CHILL));
	for (const ZombieID anId : mBoard->SnapshotZombieIds())
	{
		Zombie* aTarget = mBoard->ZombieTryToGet(anId);
		if (!aTarget || aTarget == theDirectTarget || aTarget->IsDeadOrDying() || aTarget->IsVaseDropTarget() ||
			aTarget->mZombiePhase == PHASE_JACK_IN_THE_BOX_POPPING ||
			aTarget->IsTangleKelpTarget() || aTarget->mBlowingAway ||
			!aTarget->EffectedByDamage(static_cast<unsigned int>(mDamageRangeFlags), true))
			continue;
		const Rect aTargetBounds = aTarget->GetZombieRect();
		const float aTargetX = aTargetBounds.mX + aTargetBounds.mWidth * 0.5f;
		const int aGroundY = static_cast<int>(mBoard->GetPosYBasedOnRow(aTargetX, aTarget->mRow) + PeaGroundHeight);
		const Rect aFootprint(aTargetBounds.mX, aGroundY - 25, aTargetBounds.mWidth, 50);
		if (!GetCircleRectOverlap(anX, aY, aRules.radiusPx, aFootprint))
			continue;
		if (!mWaveHits)
			mWaveHits.emplace();
		auto& aCount = (*mWaveHits)[anId];
		const double aMultiplier = aRules.ShockwaveMultiplier(aCount++);
		if (aMultiplier <= 0.0)
			continue;
		const int aDamage = AttributeResolution::ApplyIndependentMultiplier(theCriticalDamage, aMultiplier);
		aTarget->TakeDamage(aDamage, aFlags, mSourcePlant, anElement.Tag(), mSourceSeat, 0,
			anElement.type == ElementType::Ice ? aBuildup : 0, mStarLevelOverride, aBuildup,
			false, mSourcePlantId, 0, true, nullptr, nullptr, ZOMBIEID_NULL, 0, aRules.elementRatio);
	}
}

void Projectile::ProjectileInitialize(int theX, int theY, int theRenderOrder, int theRow, ProjectileType theProjectileType, bool theIsSniper)
{
	int aGridX = mBoard->PixelToGridXKeepOnBoard(theX, theY);
	mProjectileType = theProjectileType;
	mPosX = theX;
	mPosY = theY;
	mPosZ = 0.0f;
	mVelX = 0.0f;
	mVelY = 0.0f;
	mVelZ = 0.0f;
	mAccZ = 0.0f;
	mShadowY = mBoard->GridToPixelY(aGridX, theRow) + 67.0f;
	mHitTorchwoodGridX = -1;
	mGroundArmorHitCols = 0;
	mFamilyElement = {};
	mFamilyDamagePercent = 0;
	mSporeWaveBaseDamage = 0;
	mSporeConvergence = 1;
	mWaveHits.reset();
	mHexTraitFlags = 0;
	mGroundPea = false;
	mBarrageHitsLeft = 0;
	mBarrageHitIds.fill(ZOMBIEID_NULL);
	mLastPortalX = -1;
	mPortalTeleports = 0;
	mPortalCooldown = 0;
	mPortalExitX = -1;
	mOriginRow = theRow;
	mReflectedKind = ReflectedProjectileKind::None;
	mReflectedFromAlly = false;
	mIceLaneBoosted = false;
	mPuffBoostedSteps = 0;
	mMotionType = ProjectileMotion::MOTION_STRAIGHT;
	mFrame = 0;
	mNumFrames = 1;
	mRow = theRow;
	mCobTargetX = 0.0f;
	mDamageRangeFlags = 0;
	mDead = false;
	mAttachmentID = AttachmentID::ATTACHMENTID_NULL;
	mCobTargetRow = 0;
	mTargetZombieID = ZombieID::ZOMBIEID_NULL;
	mBasketballPlantTarget = PLANTID_NULL;
	mOnHighGround = mBoard->mGridSquareType[aGridX][theRow] == GridSquareType::GRIDSQUARE_HIGH_GROUND;
	if (mBoard->StageHasRoof() && theX < 480)
	{
		mShadowY -= 12.0f;
	}
	mRenderOrder = theRenderOrder;
	mRotation = 0.0f;
	mRotationSpeed = 0.0f;
	mWidth = 40;
	mHeight = 40;
	mProjectileAge = 0;
	mFlightStepRemainder = 0;
	mClickBackoffCounter = 0;
	mAnimTicksPerFrame = 0;
	mIsBigPea = false;
	mSourcePlant = SEED_NONE;
	mSlotMachinePercent = 0;
	mSourceChosenBonus = 0;
	mSourcePlantId = -1;
	mStarLevelOverride = -1;
	mCoopOperator = 0;
	mBurstId = 0;
	mPuffMaxAge = 75;
	mIsSniper = theIsSniper;
	mOriginX = static_cast<float>(theX);
	mRicochetDamage = 0;
	mRicochetExposedDamage = 0;
	mIsRicochet = false;
	mTorchwoodDirectPercent = 0;
	mIsBlueFire = false;
	mIsTidalSpore = false;
	remainingPierces = 0;
	for (auto& anId : mPiercedZombieIds)
		anId = ZombieID::ZOMBIEID_NULL;
	mSplitRearDamagePercent = 0;
	mStarNearDamagePercent = 0;
	mStarNearRangePx = 0;
	mOriginY = static_cast<float>(theY);
	mIsGoldStar = false;
	mMagnetScrapDamage = 0;
	mSupportingFlowerPot = PlantID::PLANTID_NULL;
	mExtraCabbage = false;
	mLobFlightPercent = 0;
	mMelonSplashPercent = 0;
	mIsGiantMelon = false;
	mSpikedRock = false;
	mFromBoostedImitater = false;
	mCabbageHealthyDamagePercent = 0;
	mRicochetDamageWithPot = 0;
	mRicochetExposedDamageWithPot = 0;

	switch (mProjectileType)
	{
	case PROJECTILE_PRIMAL_PEA:
		mRotationSpeed = 0.14f;
		break;
	case PROJECTILE_BLOOMERANG:
	{
		mOriginX = mPosX;
		mTurnX = std::max(theX, ActiveGameConfig::Int("bloomerang.turn_x", 800, 80, 800));
		mPassDamage = ActiveGameConfig::Int("bloomerang.damage", 20, 1, 100000);
		mVelX = 5.0f;
		if (auto* spin = mApp->AddReanimation(mPosX, mPosY, 0, REANIM_BLOOMERANG_PROJ))
		{
			spin->mLoopType = REANIM_LOOP;
			spin->mAnimRate = 30;
			spin->OverrideScale(0.65f, 0.65f);
			AttachReanim(mAttachmentID, spin, 0, 0);
		}
		break;
	}
	case ProjectileType::PROJECTILE_CABBAGE:
	case ProjectileType::PROJECTILE_BUTTER:
		mRotation = -7 * PI / 25;  // DEG_TO_RAD(-50.4f);
		mRotationSpeed = RandRangeFloat(-0.08f, -0.02f);
		break;
	case ProjectileType::PROJECTILE_MELON:
	case ProjectileType::PROJECTILE_WINTERMELON:
		mRotation = -2 * PI / 5;  // DEG_TO_RAD(-72.0f);
		mRotationSpeed = RandRangeFloat(-0.08f, -0.02f);
		break;
	case ProjectileType::PROJECTILE_KERNEL:
		mRotation = 0.0f;
		mRotationSpeed = RandRangeFloat(-0.2f, -0.08f);
		break;
	case ProjectileType::PROJECTILE_SNOWPEA:
	{
		const bool aSuppressTrail = (mApp && mApp->mClientSettings.mReduceHighWaveEffects) ||
			(mBoard && mBoard->mProjectiles.mSize > 24);
		if (!aSuppressTrail)
		{
			PvzpParticleSystem* aParticle = mApp->AddPvzpParticle(mPosX + 8.0f, mPosY + 13.0f, 400000, ParticleEffect::PARTICLE_SNOWPEA_TRAIL);
			AttachParticle(mAttachmentID, aParticle, 8.0f, 13.0f);
		}
		break;
	}
	case ProjectileType::PROJECTILE_FIREBALL:
		AttachFirePeaAnimation();
		break;
	case ProjectileType::PROJECTILE_COBBIG:
		mWidth = IMAGE_REANIM_COBCANNON_COB->GetWidth();
		mHeight = IMAGE_REANIM_COBCANNON_COB->GetHeight();
		mRotation = PI / 2;
		break;
	case ProjectileType::PROJECTILE_PUFF:
	{
		PvzpParticleSystem* aParticle = mApp->AddPvzpParticle(mPosX + 13.0f, mPosY + 13.0f, 400000, ParticleEffect::PARTICLE_PUFFSHROOM_TRAIL);
		if (aParticle && mIsSniper)
		{
			// Brighter purple trail so sniper spores read differently in flight.
			aParticle->OverrideColor(nullptr, Color(230, 170, 255, 255));
			aParticle->OverrideExtraAdditiveDraw(nullptr, true);
		}
		AttachParticle(mAttachmentID, aParticle, 13.0f, 13.0f);
		break;
	}
	case ProjectileType::PROJECTILE_BASKETBALL:
		mRotation = RandRangeFloat(0.0f, 2 * PI);
		mRotationSpeed = RandRangeFloat(0.05f, 0.1f);
		break;
	case ProjectileType::PROJECTILE_MAGNET_SCRAP:
		mRotationSpeed = 0.22f;
		break;
	case ProjectileType::PROJECTILE_STAR:
		mShadowY += 15.0f;
		mRotationSpeed = RandRangeFloat(0.05f, 0.1f);
		if (Rand(2) == 0)
		{
			mRotationSpeed = -mRotationSpeed;
		}
		break;
	default:
		break;
	}

	mAnimCounter = 0;
	mX = static_cast<int>(mPosX);
	mY = static_cast<int>(mPosY);
}

Plant* Projectile::FindCollisionTargetPlant()
{
	Rect aProjectileRect = GetProjectileRect();

	for (Plant* aPlant : mBoard->mPlants)
	{
		if (aPlant->NotOnGround())
			continue;
		if (aPlant->mRow != mRow)
			continue;

		if (mProjectileType == ProjectileType::PROJECTILE_ZOMBIE_PEA)
		{
			if (aPlant->mSeedType == SeedType::SEED_PUFFSHROOM ||
				aPlant->mSeedType == SeedType::SEED_SUNSHROOM ||
				aPlant->mSeedType == SeedType::SEED_POTATOMINE ||
				aPlant->mSeedType == SeedType::SEED_SPIKEWEED ||
				aPlant->mSeedType == SeedType::SEED_SPIKEROCK ||
				aPlant->mSeedType == SeedType::SEED_LILYPAD)  // zombie peas cannot hit low plants
				continue;
		}

		Rect aPlantRect = aPlant->GetPlantRect();
		if (GetRectOverlap(aProjectileRect, aPlantRect) > 8)
		{
			if (mProjectileType == ProjectileType::PROJECTILE_ZOMBIE_PEA)
			{
				return mBoard->GetTopPlantAt(aPlant->mPlantCol, aPlant->mRow, PlantPriority::TOPPLANT_EATING_ORDER);
			}
			else
			{
				return mBoard->GetTopPlantAt(aPlant->mPlantCol, aPlant->mRow, PlantPriority::TOPPLANT_CATAPULT_ORDER);
			}
		}
	}

	return nullptr;
}

void Projectile::SetRadialMotion(float theVelX, float theVelY)
{
	mMotionType = MOTION_STAR;
	mVelX = theVelX;
	mVelY = theVelY;
}

bool Projectile::CanPassTorchwood() const
{
	return !IsReflected() && !IsIceLance() && !mIsRicochet &&
		(mProjectileType == PROJECTILE_PEA || mProjectileType == PROJECTILE_SNOWPEA ||
		 (mProjectileType == PROJECTILE_PRIMAL_PEA && ActiveGameConfig::Flag("primal_peashooter.canIgniteByTorchwood", false))) &&
		mMotionType != MOTION_LOBBED && mMotionType != MOTION_HOMING;
}

bool Projectile::PeaAboutToHitTorchwood()
{
	if (mMotionType != ProjectileMotion::MOTION_STRAIGHT)
		return false;

	if (!CanPassTorchwood())
		return false;

	for (Plant* aPlant : mBoard->mPlants)
	{
		if (aPlant->mDead)
			continue;
		if (aPlant->mSeedType == SeedType::SEED_TORCHWOOD && aPlant->mRow == mRow && !aPlant->NotOnGround() && mHitTorchwoodGridX != aPlant->mPlantCol)
		{
			Rect aPlantAttackRect = aPlant->GetPlantAttackRect(PlantWeapon::WEAPON_PRIMARY);
			Rect aProjectileRect = GetProjectileRect();
			aProjectileRect.mX += 40;

			if (GetRectOverlap(aPlantAttackRect, aProjectileRect) > 10)
			{
				return true;
			}
		}
	}

	return false;
}

bool Projectile::HasDirectProjectilePath() const
{
	return mMotionType != MOTION_LOBBED && mMotionType != MOTION_HOMING &&
		mMotionType != MOTION_FLOAT_OVER && !IsSporeWave() && mSourcePlant != SEED_CATTAIL;
}

bool Projectile::HitsDoorFromFront(const Zombie& theZombie) const
{
	const float aDirection = IsReflected() || mMotionType == MOTION_STAR || mProjectileType == PROJECTILE_STAR ? mVelX
		: (mMotionType == MOTION_BACKWARDS || mMotionType == MOTION_BEE_BACKWARDS) ? -1.0f : 1.0f;
	return theZombie.mShieldType == SHIELDTYPE_DOOR &&
		(theZombie.mMindControlled ? aDirection < 0.0f : aDirection > 0.0f);
}

bool Projectile::CanReflectFromDoor(const Zombie& theZombie) const
{
	if (IsBarragePea() || IsIceLance() || !HasDirectProjectilePath())
		return false;

	switch (mProjectileType)
	{
	case PROJECTILE_PRIMAL_PEA:
	case PROJECTILE_PEA:
	case PROJECTILE_ZOMBIE_PEA:
	case PROJECTILE_SNOWPEA:
	case PROJECTILE_FIREBALL:
	case PROJECTILE_PUFF:
	case PROJECTILE_SPIKE:
	case PROJECTILE_STAR:
		break;
	default:
		return false;
	}

	return HitsDoorFromFront(theZombie);
}

void Projectile::ReflectFromDoor(Zombie& theZombie) const
{
	using Kind = ReflectedProjectileKind;
	Kind aKind = Kind::Normal;
	const bool aFire = mFamilyElement.type == ElementType::Fire ||
		(mFamilyElement.type == ElementType::None && mProjectileType == PROJECTILE_FIREBALL);
	if (IsReflected())
		aKind = mReflectedKind;
	else if (aFire)
		aKind = Kind::Fire;
	else if (mFamilyElement.type == ElementType::Ice ||
		(mFamilyElement.type == ElementType::None && mProjectileType == PROJECTILE_SNOWPEA))
		aKind = Kind::Cold;
	else if (mFamilyElement.type == ElementType::Poison)
		aKind = Kind::Poison;
	else if (mProjectileType == PROJECTILE_STAR || mFamilyElement.type == ElementType::Shock)
		aKind = Kind::Shock;

	const bool aStar = mProjectileType == PROJECTILE_STAR;
	const bool anAlly = theZombie.mMindControlled;
	const Rect aShieldBounds = theZombie.GetZombieRect();
	const int aRenderOrder = Board::MakeRenderOrder(RENDER_LAYER_PROJECTILE, theZombie.mRow, 0);
	const int aStartX = anAlly ? aShieldBounds.mX + aShieldBounds.mWidth - 20 : aShieldBounds.mX - 20;
	if (mProjectileType == PROJECTILE_PRIMAL_PEA) aKind = Kind::Normal;
	const auto aType = mProjectileType == PROJECTILE_ZOMBIE_PEA || mProjectileType == PROJECTILE_PRIMAL_PEA ? PROJECTILE_PEA : mProjectileType;
	auto* aReflection = mBoard->AddProjectile(aStartX, static_cast<int>(mPosY), aRenderOrder, theZombie.mRow, aType);
	if (!aReflection)
		return;
	aReflection->mReflectedKind = aKind;
	aReflection->mReflectedFromAlly = anAlly;
	aReflection->mMotionType = aStar ? MOTION_STAR : anAlly ? MOTION_STRAIGHT : MOTION_BACKWARDS;
	aReflection->mVelX = aStar ? -mVelX : anAlly ? FORWARD_PROJECTILE_SPEED : -FORWARD_PROJECTILE_SPEED;
	aReflection->mVelY = aStar ? mVelY : 0.0f;
	if (aType == PROJECTILE_FIREBALL)
		aReflection->AttachFirePeaAnimation();
	aReflection->mDamageRangeFlags = (1U << DAMAGES_GROUND) | (1U << DAMAGES_OFF_GROUND);
	mApp->PlayFoley(FOLEY_SHIELD_HIT);
}

void Projectile::UpdateReflected()
{
	if (mBoard && mBoard->IsRelayStageClear() && !mReflectedFromAlly)
	{
		Die();
		return;
	}
	const bool aStar = mProjectileType == PROJECTILE_STAR;
	const float anOldFloor = mBoard->GetPosYBasedOnRow(mPosX, mRow);
	mPosX += mVelX;
	const float aSlope = mBoard->GetPosYBasedOnRow(mPosX, mRow) - anOldFloor;
	mPosY += aStar ? mVelY : aSlope;
	mShadowY += aStar ? mVelY : aSlope;
	mX = static_cast<int>(mPosX);
	mY = static_cast<int>(mPosY);
	if (mPosX >= WIDE_BOARD_WIDTH || mPosX + mWidth <= 0.0f ||
		(aStar && (mPosY + mHeight <= 0.0f || mPosY >= BOARD_HEIGHT)))
	{
		Die();
		return;
	}
	if (aStar)
	{
		mRow = mBoard->PixelToGridYKeepOnBoard(mPosX, mPosY + mHeight / 2.0f);
		mRenderOrder = Board::MakeRenderOrder(RENDER_LAYER_PROJECTILE, mRow, 0);
	}

	const Rect aShot(mX, mY, 26, 26);
	const auto anOverlaps = [&](const Rect& theBounds) {
		return GetRectOverlap(aShot, theBounds) > 0 &&
			(!aStar || (aShot.mY < theBounds.mY + theBounds.mHeight &&
				theBounds.mY < aShot.mY + aShot.mHeight));
	};
	Plant* aPlant = nullptr;
	Zombie* aZombie = nullptr;
	int aBestPosition = 0;
	if (!mReflectedFromAlly)
	{
		for (auto* aTarget : mBoard->mPlants)
		{
			if (!aTarget->IsInPlay() || aTarget->NotOnGround() || (!aStar && aTarget->mRow != mRow) ||
				aTarget->mSeedType == SEED_FLOWERPOT || aTarget->mSeedType == SEED_LILYPAD ||
				Plant::IsFlying(aTarget->mSeedType) ||
				(aTarget->IsSpiky() || aTarget->mSeedType == SEED_PUFFSHROOM ||
					aTarget->mSeedType == SEED_SUNSHROOM || aTarget->mSeedType == SEED_POTATOMINE))
				continue;
			const Rect aBounds = aTarget->GetPlantRect();
			if (!anOverlaps(aBounds))
				continue;
			if (auto* aPumpkin = mBoard->LivePumpkinAt(aTarget->mPlantCol, aTarget->mRow))
				aTarget = aPumpkin;
			if (!aPlant || aBounds.mX + aBounds.mWidth > aBestPosition)
			{
				aPlant = aTarget;
				aBestPosition = aBounds.mX + aBounds.mWidth;
			}
		}
	}
	const unsigned int aZombieFlags = mReflectedFromAlly ? mDamageRangeFlags
		: mDamageRangeFlags | (1U << DAMAGES_ONLY_MINDCONTROLLED);
	for (auto* aTarget : mBoard->mZombies)
	{
		if ((!mReflectedFromAlly && (aTarget->mShieldType != SHIELDTYPE_DOOR || !CanReflectFromDoor(*aTarget))) ||
			!aTarget->EffectedByDamage(aZombieFlags) ||
			(!aStar && aTarget->mRow != mRow) ||
			((!aStar || mVelY == 0.0f) && aTarget->IsPogoAboveProjectile()))
			continue;
		const auto aBounds = aTarget->GetZombieRect();
		const int aPosition = mReflectedFromAlly ? aBounds.mX : aBounds.mX + aBounds.mWidth;
		const bool aCloser = (!aPlant && !aZombie) ||
			(mReflectedFromAlly ? aPosition < aBestPosition : aPosition > aBestPosition);
		if (aCloser && anOverlaps(aBounds))
		{
			aPlant = nullptr;
			aZombie = aTarget;
			aBestPosition = aPosition;
		}
	}
	if (!aPlant && !aZombie)
		return;

	const int aDamage = ReflectedDamage(mReflectedKind);
	const bool fire = mReflectedKind == ReflectedProjectileKind::Fire;
	if (aPlant)
		ResolveReflectedPlantHit(*mBoard, *aPlant, mReflectedKind, aDamage);
	else
	{
		const int aBefore = aZombie->mBodyHealth + aZombie->mHelmHealth + aZombie->mExtraHelmHealth;
		aZombie->TakeDamage(aDamage, 1U << DAMAGE_SOURCE_RESOLVED, SEED_NONE, fire ? DamageTag::Fire : DamageTag::Normal, -1, 0, 0,
			-1, fire ? ActiveGameConfig::ReflectedFireGaugePercent() : 0, false, -1, 0, false, nullptr, this);
		const int aAfter = aZombie->mBodyHealth + aZombie->mHelmHealth + aZombie->mExtraHelmHealth;
		if (!fire && !aZombie->IsDeadOrDying() && aAfter < aBefore)
		{
			ApplyReflectedStatus(aZombie->mReflectedStatus, mReflectedKind);
			if (aZombie->mReflectedStatus.slowTicks > 0)
				aZombie->ApplyChillForTicks(aZombie->mReflectedStatus.slowTicks);
			if (aZombie->mReflectedStatus.paralysisTicks > 0)
				aZombie->ApplyPlantStun(aZombie->mReflectedStatus.paralysisTicks, false);
			aZombie->mReflectedStatus.slowTicks = aZombie->mReflectedStatus.paralysisTicks = 0;
		}
	}
	mApp->PlayFoley(FOLEY_SPLAT);
	Die();
}

Zombie* Projectile::FindCollisionTarget()
{
	if (PeaAboutToHitTorchwood())  // a pea about to hit a torchwood skips zombie collision ("torchwood clip" trick)
		return nullptr;

	Rect aProjectileRect = GetProjectileRect();
	Zombie* aBestZombie = nullptr;
	int aBestPosition = 0;
	const bool aVaseStage = mBoard->mVaseDropCountdown > 0;
	const bool aLeftward = mMotionType == ProjectileMotion::MOTION_BACKWARDS ||
		(mMotionType == ProjectileMotion::MOTION_STAR && mVelX < 0.0f);

	for (Zombie* aZombie : mBoard->mZombies)
	{
		if (aZombie->mDead || (IsIceLance() && mApp->mRelay &&
			mApp->mRelay->IsTransferring(mBoard->ZombieGetID(aZombie))))
			continue;
		if (aZombie->mZombiePhase == PHASE_JACK_IN_THE_BOX_POPPING &&
			!(mProjectileType == ProjectileType::PROJECTILE_COBBIG && mFamilyDamagePercent == 0))
			continue;
		if (HasDirectProjectilePath() && (mMotionType != MOTION_STAR || mVelY == 0.0f) &&
			aZombie->IsPogoAboveProjectile())
			continue;
		if (IsBarragePea())
		{
			const ZombieID anId = mBoard->ZombieGetID(aZombie);
			if (aZombie->IsDeadOrDying() || aZombie->mBlowingAway || aZombie->IsTangleKelpTarget() ||
				(mApp->mRelay && mApp->mRelay->IsTransferring(anId)) ||
				std::ranges::find(mBarrageHitIds, anId) != mBarrageHitIds.end())
				continue;
		}
		if (mSourcePlant == SEED_REPEATER && mBurstId > 0)
		{
			const ZombieID anId = mBoard->ZombieGetID(aZombie);
			if (mPiercedZombieIds[0] == anId || (mApp->mRelay && mApp->mRelay->IsTransferring(anId)))
				continue;
		}
		if (mSourcePlant == SEED_KERNELPULT && (aZombie->mBlowingAway || aZombie->IsTangleKelpTarget() ||
			(mApp->mRelay && mApp->mRelay->IsTransferring(mBoard->ZombieGetID(aZombie)))))
			continue;
		if (mExtraCabbage && (mBoard->ZombieGetID(aZombie) != mTargetZombieID ||
			aZombie->mBlowingAway || aZombie->IsTangleKelpTarget() ||
			(mApp->mRelay && mApp->mRelay->IsTransferring(mTargetZombieID))))
			continue;
		if (mSourcePlant == SeedType::SEED_CACTUS || mIsGoldStar || mProjectileType == ProjectileType::PROJECTILE_MAGNET_SCRAP)
		{
			const ZombieID anId = mBoard->ZombieGetID(aZombie);
			if (aZombie->mRow != mRow || aZombie->mBlowingAway ||
				(mProjectileType == ProjectileType::PROJECTILE_MAGNET_SCRAP && anId != mTargetZombieID) ||
				(mApp->mRelay && mApp->mRelay->IsTransferring(anId)) ||
				std::ranges::find(mPiercedZombieIds, anId) != std::end(mPiercedZombieIds))
				continue;
		}
		if ((aZombie->mZombieType == ZombieType::ZOMBIE_BOSS || aZombie->mRow == mRow) &&
			(aZombie->EffectedByDamage(static_cast<unsigned int>(mDamageRangeFlags)) ||
				aZombie->CanHitVaseDrop(static_cast<unsigned int>(mDamageRangeFlags))))
		{
			if ((aZombie->mZombiePhase == PHASE_SNORKEL_WALKING_IN_POOL ||
					(aZombie->mZombiePhase == PHASE_DOLPHIN_TURNING && aZombie->mZombieType == ZOMBIE_SNORKEL)) &&
				mPosZ <= 45.0f)
			{
				continue;
			}

			if (mProjectileType == ProjectileType::PROJECTILE_STAR && !mIsGoldStar &&
				mProjectileAge < 25 && mVelX >= 0.0f && aZombie->mZombieType == ZombieType::ZOMBIE_DIGGER)
			{
				continue;
			}

			Rect aZombieRect = aZombie->GetZombieRect();
			if (mGroundPea && aZombie->mZombieType != ZOMBIE_BOSS && !aZombie->IsVaseDropTarget() &&
				(aProjectileRect.mY >= aZombieRect.mY + aZombieRect.mHeight ||
				aProjectileRect.mY + aProjectileRect.mHeight <= aZombieRect.mY))
				continue;
			if ((!IsIceLance() || aZombie->mRow == mRow) && GetRectOverlap(aProjectileRect, aZombieRect) >= 0)
			{
				int aPosition = IsIceLance() ? aZombieRect.mX : aZombie->mX;
				if (mGroundPea || aVaseStage || IsFamilyMeteor())
				{
					if (mMotionType == ProjectileMotion::MOTION_LOBBED)
						aPosition = std::abs((aZombieRect.mX + aZombieRect.mWidth / 2) - (aProjectileRect.mX + aProjectileRect.mWidth / 2));
					else
						aPosition = aLeftward ? -(aZombieRect.mX + aZombieRect.mWidth) : aZombieRect.mX;
				}
				if (!aBestZombie || aPosition < aBestPosition)
				{
					aBestZombie = aZombie;
					aBestPosition = aPosition;
				}
			}
		}
	}

	return aBestZombie;
}

void Projectile::CheckForCollision()
{
	if (mPosX > WIDE_BOARD_WIDTH || mPosX + mWidth < 0.0f)
	{
		Die();
		return;
	}

	if (mMotionType == ProjectileMotion::MOTION_HOMING)
	{
		Zombie* aZombie = mBoard->ZombieTryToGet(mTargetZombieID);
		if (aZombie && aZombie->mZombiePhase != PHASE_JACK_IN_THE_BOX_POPPING &&
			(aZombie->EffectedByDamage(static_cast<unsigned int>(mDamageRangeFlags)) ||
			aZombie->CanHitVaseDrop(static_cast<unsigned int>(mDamageRangeFlags))))
		{
			Rect aProjectileRect = GetProjectileRect();
			Rect aZombieRect = aZombie->GetZombieRect();
			if (GetRectOverlap(aProjectileRect, aZombieRect) >= 0 && mPosY > aZombieRect.mY&& mPosY < aZombieRect.mY + aZombieRect.mHeight)
			{
				DoImpact(aZombie);
			}
		}
		else if (mTargetZombieID == ZombieID::ZOMBIEID_NULL && mCobTargetRow >= 0)
		{
			const Rect aProjRect = GetProjectileRect();
			auto overlapsArmor = [&](GridItem* aItem) {
				if (!aItem || !aItem->IsDestructibleObstacleActive())
					return false;
				const Rect aArmorRect = mBoard->GetDestructibleGridItemRect(aItem);
				return GetRectOverlap(aProjRect, aArmorRect) >= 0 &&
					aProjRect.mY + aProjRect.mHeight >= aArmorRect.mY &&
					aProjRect.mY <= aArmorRect.mY + aArmorRect.mHeight;
			};
			GridItem* aHitArmor = mBoard->GetActiveDestructibleGridItemAt(static_cast<int>(mCobTargetX), mCobTargetRow);
			if (!overlapsArmor(aHitArmor))
			{
				aHitArmor = nullptr;
				for (GridItem* aItem : mBoard->mGridItems)
				{
					if (overlapsArmor(aItem))
					{
						aHitArmor = aItem;
						break;
					}
				}
			}
			if (aHitArmor)
			{
				unsigned int aFlags = GetDamageFlags(nullptr);
				const int aDamage = mBoard->RelayProjectileDamage(GetProjectileDef().mDamage, this, true, nullptr, false, aFlags);
				mBoard->DamageDestructibleGridItem(aHitArmor, aDamage, aFlags, DamageTag::Normal,
					TestBit(aFlags, DAMAGE_BYPASSES_SHIELD), false);
				mApp->AddPvzpParticle(mPosX - 3.0f, mPosY + 17.0f, mRenderOrder + 1, ParticleEffect::PARTICLE_PEA_SPLAT);
				Die();
			}
		}
		return;
	}

	if ((mProjectileType == ProjectileType::PROJECTILE_STAR || mMotionType == ProjectileMotion::MOTION_STAR) &&
		(mPosY > 600.0f || mPosY < 40.0f))
	{
		Die();
		return;
	}

	if ((mProjectileType == PROJECTILE_PRIMAL_PEA || mProjectileType == ProjectileType::PROJECTILE_PEA || mProjectileType == ProjectileType::PROJECTILE_STAR) && mShadowY - mPosY > 90.0f)
	{
		return;
	}

	if (mMotionType == ProjectileMotion::MOTION_FLOAT_OVER)
	{
		return;
	}

	if (mProjectileType == ProjectileType::PROJECTILE_ZOMBIE_PEA)
	{
		Plant* aPlant = FindCollisionTargetPlant();
		Zombie* aDoor = nullptr;
		const auto aShot = GetProjectileRect();
		int aBestRight = aPlant ? aPlant->GetPlantRect().mX + aPlant->GetPlantRect().mWidth : 0;
		for (auto* aTarget : mBoard->mZombies)
		{
			if (aTarget->mRow != mRow || aTarget->mShieldType != SHIELDTYPE_DOOR || aTarget->mShieldHealth <= 0 ||
				!aTarget->EffectedByDamage((1U << DAMAGES_GROUND) | (1U << DAMAGES_ONLY_MINDCONTROLLED)) ||
				!CanReflectFromDoor(*aTarget))
				continue;
			const auto aBounds = aTarget->GetZombieRect();
			const int aRight = aBounds.mX + aBounds.mWidth;
			if (((!aPlant && !aDoor) || aRight > aBestRight) && GetRectOverlap(aShot, aBounds) > 8)
			{
				aDoor = aTarget;
				aBestRight = aRight;
			}
		}
		if (aDoor)
		{
			aDoor->TakeDamage(GetProjectileDef().mDamage, 0U, SEED_NONE, DamageTag::Normal, -1, 0, 0, -1, 0,
				false, -1, 0, false, nullptr, this);
			Die();
			return;
		}
		if (aPlant)
		{
			const ProjectileDefinition& aProjectileDef = GetProjectileDef();
			aPlant->TakeDamage(aProjectileDef.mDamage, nullptr);
			aPlant->mEatenFlashCountdown = std::max(aPlant->mEatenFlashCountdown, 25);

			mApp->PlayFoley(FoleyType::FOLEY_SPLAT);
			mApp->AddPvzpParticle(mPosX - 3.0f, mPosY + 17.0f, mRenderOrder + 1, ParticleEffect::PARTICLE_PEA_SPLAT);
			Die();
		}
		return;
	}

	const bool aPiercing = remainingPierces > 0 || IsBarragePea() || mIsGoldStar || IsIceLance();
	const bool aGravePiercing = IsBarragePea() || mIsGoldStar || IsIceLance() ||
		(mSourcePlant == SeedType::SEED_CACTUS && mProjectileType == ProjectileType::PROJECTILE_SPIKE && remainingPierces > 0);
	std::vector<unsigned int> aPreArmorIds;
	if (aPiercing)
	{
		for (GridItem* aGridItem : mBoard->mGridItems)
		{
			if (aGridItem && aGridItem->IsDestructibleObstacleActive())
				aPreArmorIds.push_back(mBoard->mGridItems.DataArrayGetID(aGridItem));
		}
	}

	const bool aCanHitObstacles = mProjectileType != ProjectileType::PROJECTILE_MAGNET_SCRAP &&
		!PeaAboutToHitTorchwood() &&
		(mDamageRangeFlags & (1u << DAMAGES_GROUND)) != 0;
	const bool aStarLike = mProjectileType == ProjectileType::PROJECTILE_STAR ||
		mMotionType == ProjectileMotion::MOTION_STAR;
	const bool aMovingLeft = mMotionType == ProjectileMotion::MOTION_BACKWARDS || (aStarLike && mVelX < 0.0f);
	const bool aVerticalStar = aStarLike && mVelX == 0.0f && mVelY != 0.0f;
	const bool aMovingUp = aVerticalStar && mVelY < 0.0f;

	// Note: mGroundArmorHitCols is a 9-bit column mask (preserving sizeof(Projectile) == 616);
	// vertical piercing gold stars deduplicate per column (known boundary for multi-row same-column obstacles).
	auto findFrontGraveStone = [&]() -> GridItem* {
		if (!aCanHitObstacles)
			return nullptr;
		const Rect aProjRect = GetProjectileRect();
		GridItem* aBest = nullptr;
		int aBestEdge = (aVerticalStar ? aMovingUp : aMovingLeft) ? INT_MIN : INT_MAX;
		for (GridItem* aGridItem : mBoard->mGridItems)
		{
			if (!aGridItem || !aGridItem->IsDestructibleGraveStoneActive())
				continue;
			if (!aStarLike && aGridItem->mGridY != mRow)
				continue;
			if (aGridItem->mGridX < 0 || aGridItem->mGridX >= MAX_GRID_SIZE_X)
				continue;
			if ((mGroundArmorHitCols & static_cast<uint16_t>(1u << aGridItem->mGridX)) != 0)
				continue;
			if (mBoard->mGridSquareType[aGridItem->mGridX][aGridItem->mGridY] == GridSquareType::GRIDSQUARE_HIGH_GROUND &&
				CantHitHighGround())
				continue;
			const Rect aRect = mBoard->GetDestructibleGridItemRect(aGridItem);
			if (GetRectOverlap(aProjRect, aRect) < 0)
				continue;
			if (aStarLike && (aProjRect.mY + aProjRect.mHeight < aRect.mY || aProjRect.mY > aRect.mY + aRect.mHeight))
				continue;
			const int aEdge = aVerticalStar
				? (aMovingUp ? (aRect.mY + aRect.mHeight) : aRect.mY)
				: (aMovingLeft ? (aRect.mX + aRect.mWidth) : aRect.mX);
			const bool aReverse = aVerticalStar ? aMovingUp : aMovingLeft;
			if (!aBest || (aReverse ? (aEdge > aBestEdge) : (aEdge < aBestEdge)))
			{
				aBest = aGridItem;
				aBestEdge = aEdge;
			}
		}
		return aBest;
	};

	while (!mDead)
	{
		Zombie* aZombie = FindCollisionTarget();
		GridItem* aGrave = findFrontGraveStone();
		if (aGrave)
		{
			bool aGraveFirst = (aZombie == nullptr);
			if (aZombie)
			{
				const Rect aGraveRect = mBoard->GetDestructibleGridItemRect(aGrave);
				const Rect aZombieRect = aZombie->GetZombieRect();
				if (aVerticalStar)
				{
					aGraveFirst = aMovingUp
						? (aGraveRect.mY + aGraveRect.mHeight >= aZombieRect.mY + aZombieRect.mHeight)
						: (aGraveRect.mY <= aZombieRect.mY);
				}
				else
				{
					aGraveFirst = aMovingLeft
						? (aGraveRect.mX + aGraveRect.mWidth >= aZombieRect.mX + aZombieRect.mWidth)
						: (aGraveRect.mX <= aZombieRect.mX);
				}
			}
			if (aGraveFirst)
			{
				mGroundArmorHitCols |= static_cast<uint16_t>(1u << aGrave->mGridX);
				unsigned int aFlags = GetDamageFlags(nullptr);
				SetBit(aFlags, static_cast<int>(DamageFlags::DAMAGE_CAN_PLANT_CRIT), false);
				if (aGravePiercing)
					SetBit(aFlags, DAMAGE_AREA_OR_PIERCING, true);
				const int aDamage = mBoard->RelayProjectileDamage(GetProjectileDef().mDamage, this, true, nullptr, false, aFlags);
				mBoard->DamageDestructibleGridItem(aGrave, aDamage, aFlags, DamageTag::Normal,
					TestBit(aFlags, DAMAGE_BYPASSES_SHIELD), false);
				const bool aFireballSplash = !aGravePiercing &&
					mProjectileType == ProjectileType::PROJECTILE_FIREBALL &&
					IsSplashDamage(nullptr);
				if (aFireballSplash)
				{
					DoSplashDamage(nullptr, aGrave);
					if (mApp)
					{
						if (gParticleDefArray)
							mApp->AddPvzpParticle(mPosX + 38.0f, mPosY + 44.0f, mRenderOrder + 1, ParticleEffect::PARTICLE_FIREBALL_DEATH);
						if (mApp->mSoundSystem)
							mApp->PlayFoley(FoleyType::FOLEY_IGNITE);
					}
				}
				if (!aGravePiercing)
				{
					if (!aFireballSplash && mApp && gParticleDefArray)
						mApp->AddPvzpParticle(mPosX - 3.0f, mPosY + 17.0f, mRenderOrder + 1, ParticleEffect::PARTICLE_PEA_SPLAT);
					Die();
					return;
				}
				continue;
			}
		}

		if (!aZombie)
			break;
		if (aZombie->mOnHighGround && CantHitHighGround())
		{
			return;
		}

		DoImpact(aZombie);
		if (mDead)
			break;
	}

	if (!mDead && aCanHitObstacles)
	{
		const Rect aProjRect = GetProjectileRect();
		for (GridItem* aGridItem : mBoard->mGridItems)
		{
			if (!aGridItem || !aGridItem->IsDestructibleObstacleActive())
				continue;
			if (aPiercing && std::ranges::find(aPreArmorIds, mBoard->mGridItems.DataArrayGetID(aGridItem)) == aPreArmorIds.end())
				continue;
			if (!aStarLike && aGridItem->mGridY != mRow)
				continue;
			if (aGridItem->mGridX < 0 || aGridItem->mGridX >= MAX_GRID_SIZE_X)
				continue;
			if ((mGroundArmorHitCols & static_cast<uint16_t>(1u << aGridItem->mGridX)) != 0)
				continue;
			if (mBoard->mGridSquareType[aGridItem->mGridX][aGridItem->mGridY] == GridSquareType::GRIDSQUARE_HIGH_GROUND &&
				CantHitHighGround())
				continue;
			const Rect aArmorRect = mBoard->GetDestructibleGridItemRect(aGridItem);
			if (GetRectOverlap(aProjRect, aArmorRect) < 0)
				continue;
			if (aStarLike && (aProjRect.mY + aProjRect.mHeight < aArmorRect.mY || aProjRect.mY > aArmorRect.mY + aArmorRect.mHeight))
				continue;

			const bool aIsGrave = aGridItem->IsDestructibleGraveStone();
			mGroundArmorHitCols |= static_cast<uint16_t>(1u << aGridItem->mGridX);
			unsigned int aFlags = GetDamageFlags(nullptr);
			if (aIsGrave)
				SetBit(aFlags, static_cast<int>(DamageFlags::DAMAGE_CAN_PLANT_CRIT), false);
			if (aIsGrave ? aGravePiercing : aPiercing)
				SetBit(aFlags, DAMAGE_AREA_OR_PIERCING, true);
			const int aDamage = mBoard->RelayProjectileDamage(GetProjectileDef().mDamage, this, true, nullptr, false, aFlags);
			mBoard->DamageDestructibleGridItem(aGridItem, aDamage, aFlags, DamageTag::Normal,
				TestBit(aFlags, DAMAGE_BYPASSES_SHIELD), false);
			if (aIsGrave)
			{
				const bool aFireballSplash = !aGravePiercing &&
					mProjectileType == ProjectileType::PROJECTILE_FIREBALL &&
					IsSplashDamage(nullptr);
				if (aFireballSplash)
				{
					DoSplashDamage(nullptr, aGridItem);
					if (mApp)
					{
						if (gParticleDefArray)
							mApp->AddPvzpParticle(mPosX + 38.0f, mPosY + 44.0f, mRenderOrder + 1, ParticleEffect::PARTICLE_FIREBALL_DEATH);
						if (mApp->mSoundSystem)
							mApp->PlayFoley(FoleyType::FOLEY_IGNITE);
					}
				}
				if (aGravePiercing)
					continue;
				if (!aFireballSplash && mApp && gParticleDefArray)
					mApp->AddPvzpParticle(mPosX - 3.0f, mPosY + 17.0f, mRenderOrder + 1, ParticleEffect::PARTICLE_PEA_SPLAT);
				Die();
				break;
			}

			if (IsBarragePea())
			{
				if (mBarrageHitsLeft > 0 && --mBarrageHitsLeft == 0)
				{
					Die();
					break;
				}
			}
			else if (remainingPierces > 0)
			{
				--remainingPierces;
			}
			else if (!mIsGoldStar && !IsIceLance())
			{
				if (mApp && gParticleDefArray)
					mApp->AddPvzpParticle(mPosX - 3.0f, mPosY + 17.0f, mRenderOrder + 1, ParticleEffect::PARTICLE_PEA_SPLAT);
				Die();
				break;
			}
		}
	}
}

bool Projectile::CantHitHighGround()
{
	if (mGroundPea)
		return false;
	if (mMotionType == ProjectileMotion::MOTION_BACKWARDS ||
		mMotionType == ProjectileMotion::MOTION_HOMING ||
		mMotionType == ProjectileMotion::MOTION_LOBBED ||
		mMotionType == ProjectileMotion::MOTION_FLOAT_OVER)
		return false;

	return !mOnHighGround;
}

static constexpr float StraightShotGroundClearance = 28.0f;

void Projectile::CheckForHighGround()
{
	if (mGroundPea)
		return;
	if (mMotionType == ProjectileMotion::MOTION_HOMING || mMotionType == ProjectileMotion::MOTION_FLOAT_OVER)
		return;

	float aShadowDelta = mShadowY - mPosY;

	// Random shots from puff shooters still travel at spore height.
	if (mMotionType == MOTION_PUFF || mProjectileType == PROJECTILE_PUFF)
	{
		if (aShadowDelta < 0.0f)
		{
			DoImpact(nullptr);
			return;
		}
	}
	else if (mProjectileType == PROJECTILE_PRIMAL_PEA || mProjectileType == ProjectileType::PROJECTILE_PEA ||
		mProjectileType == ProjectileType::PROJECTILE_SNOWPEA ||
		mProjectileType == ProjectileType::PROJECTILE_FIREBALL ||
		mProjectileType == ProjectileType::PROJECTILE_SPIKE ||
		mProjectileType == ProjectileType::PROJECTILE_COBBIG ||
		mProjectileType == ProjectileType::PROJECTILE_CABBAGE ||
		mProjectileType == ProjectileType::PROJECTILE_KERNEL ||
		mProjectileType == ProjectileType::PROJECTILE_BUTTER ||
		mProjectileType == ProjectileType::PROJECTILE_MELON ||
		mProjectileType == ProjectileType::PROJECTILE_WINTERMELON)
	{
		if (aShadowDelta < StraightShotGroundClearance)
		{
			DoImpact(nullptr);
			return;
		}
	}

	else if (mProjectileType == ProjectileType::PROJECTILE_STAR && aShadowDelta < 23.0f)
	{
		DoImpact(nullptr);
		return;
	}

	if (CantHitHighGround())
	{
		int aGridX = mBoard->PixelToGridXKeepOnBoard(mPosX + 30, mPosY);
		if (mBoard->mGridSquareType[aGridX][mRow] == GridSquareType::GRIDSQUARE_HIGH_GROUND)
		{
			DoImpact(nullptr);
		}
	}
}

bool Projectile::IsMelonProjectile() const
{
	return mProjectileType == ProjectileType::PROJECTILE_MELON || mProjectileType == ProjectileType::PROJECTILE_WINTERMELON;
}

bool Projectile::IsSplashDamage(Zombie* theZombie)
{
	if (mIsRicochet || IsBarragePea())
		return false;
	if (mProjectileType == ProjectileType::PROJECTILE_FIREBALL && theZombie && theZombie->IsFireResistant())
		return false;

	return IsMelonProjectile() || mProjectileType == ProjectileType::PROJECTILE_FIREBALL;
}

unsigned int Projectile::GetDamageFlags(Zombie* theZombie)
{
	unsigned int aDamageFlags = 0U;
	if (mSourcePlantId != -1)
		SetBit(aDamageFlags, static_cast<int>(DamageFlags::DAMAGE_PLANT_ATTACK), true);
	if (mSourcePlant != SEED_NONE && mFamilyDamagePercent == 0)
		SetBit(aDamageFlags, static_cast<int>(DamageFlags::DAMAGE_CAN_PLANT_CRIT), true);

	const bool aHasPierced = mPiercedZombieIds[0] != ZOMBIEID_NULL;
	const bool aPierces = mIsGoldStar || (mSourcePlant == SEED_REPEATER && aHasPierced) ||
		(mSourcePlant == SEED_CACTUS && mProjectileType == PROJECTILE_SPIKE && (remainingPierces > 0 || aHasPierced));
	if (aPierces || mMotionType == ProjectileMotion::MOTION_LOBBED || mMotionType == ProjectileMotion::MOTION_BACKWARDS)
	{
		SetBit(aDamageFlags, static_cast<int>(DamageFlags::DAMAGE_BYPASSES_SHIELD), true);
	}
	else if (mMotionType == ProjectileMotion::MOTION_STAR && mVelX < 0.0f)
	{
		SetBit(aDamageFlags, static_cast<int>(DamageFlags::DAMAGE_BYPASSES_SHIELD), true);
	}

	if (GetProjectileDef().mColdDamage)
	{
		SetBit(aDamageFlags, static_cast<int>(DamageFlags::DAMAGE_FREEZE), true);
	}
	if ((mHexTraitFlags & PROJ_TRAIT_SHIELD_BREAK_FREEZE) != 0)
	{
		SetBit(aDamageFlags, static_cast<int>(DamageFlags::DAMAGE_FREEZE_ON_SHIELD_BREAK), true);
	}

	if (IsBarragePea())
		SetBit(aDamageFlags, DAMAGE_AREA_OR_PIERCING, true);
	if (theZombie && (CanReflectFromDoor(*theZombie) ||
		(IsBarragePea() && HasDirectProjectilePath() && HitsDoorFromFront(*theZombie))))
		SetBit(aDamageFlags, DAMAGE_BYPASSES_SHIELD, false);
	if (IsBarragePea() && mProjectileType == PROJECTILE_PRIMAL_PEA)
		SetBit(aDamageFlags, DAMAGE_BYPASSES_SHIELD, true);
	return mFamilyElement.DamageFlags(aDamageFlags);
}

Color Projectile::FamilyElementTint() const
{
	switch (mFamilyElement.type)
	{
	case ElementType::Fire: return Color(255, 127, 49);
	case ElementType::Poison: return Color(205, 101, 255);
	case ElementType::Ice: return Color(116, 215, 255);
	case ElementType::Shock: return Color(255, 229, 90);
	default: return Color::White;
	}
}

void Projectile::SetFamilyElement(FamilyElementHit theElement)
{
	mFamilyElement = theElement;
	if (theElement.type != ElementType::None)
		AttachmentOverrideColor(mAttachmentID, FamilyElementTint());
}

DamageTag Projectile::GetDirectDamageTag() const
{
	return mFamilyElement.type == ElementType::None ? GetProjectileDef().mDirectDamageTag : mFamilyElement.Tag();
}

int Projectile::GetFreezeBuildupPercent(bool theDirectHit) const
{
	if (mFamilyElement.type != ElementType::None)
		return mFamilyElement.type == ElementType::Ice ? mFamilyElement.buildupPercent : 0;
	if (mProjectileType == ProjectileType::PROJECTILE_SNOWPEA && mSourcePlant == SEED_SNOWPEA && mBoard)
	{
		const int aStarBuildup = mBoard->ActivePlantStarEffects(mSourcePlant, mStarLevelOverride).freezeBuildupPercent;
		if (aStarBuildup > 0)
			return aStarBuildup;
	}
	int aPercent = GetProjectileDef().mFreezeBuildupPercent;
	if (theDirectHit && mProjectileType == ProjectileType::PROJECTILE_WINTERMELON &&
		mSourcePlant == SEED_WINTERMELON && mBoard)
		aPercent += mBoard->ActivePlantStarEffects(mSourcePlant, mStarLevelOverride).directFreezeBonusPercent;
	return aPercent;
}

int Projectile::GetElementBuildupPercent() const
{
	if (mFamilyElement.type != ElementType::None)
		return mFamilyElement.buildupPercent;
	if (mProjectileType == PROJECTILE_PUFF && (mSourcePlant == SEED_PUFFSHROOM || mSourcePlant == SEED_SEASHROOM))
		return ZombieElementComponent::ShortRangeSporePercent;
	return GetProjectileDef().mDirectElementBuildupPercent;
}

bool Projectile::IsZombieHitBySplash(Zombie* theZombie, int theSplashCenterX)
{
	if (mSourcePlant == SEED_REPEATER && mPiercedZombieIds[0] == mBoard->ZombieGetID(theZombie))
		return false;

	Rect aProjectileRect = GetProjectileRect();
	if (theZombie->mZombiePhase == PHASE_JACK_IN_THE_BOX_POPPING)
		return false;
	if (mProjectileType == ProjectileType::PROJECTILE_FIREBALL)
	{
		aProjectileRect.mWidth = 100;
	}

	int aRowDeviation = theZombie->mRow - mRow;
	Rect aZombieRect = theZombie->GetZombieRect();
	if (IsFamilyMeteor())
	{
		const int aTargetX = aZombieRect.mX + aZombieRect.mWidth / 2;
		return aRowDeviation == 0 &&
			std::abs(aTargetX - theSplashCenterX) <= LAWN_TILE_WIDTH / 2 &&
			theZombie->EffectedByDamage(static_cast<unsigned int>(mDamageRangeFlags));
	}

	if (theZombie->IsFireResistant() && mProjectileType == ProjectileType::PROJECTILE_FIREBALL)
	{
		return false;
	}

	if (theZombie->mZombieType == ZombieType::ZOMBIE_BOSS)
	{
		aRowDeviation = 0;
	}
	if (IsMelonProjectile())
	{
		const int aExtraRadius = mIsGiantMelon ? MelonPultStars::GiantSplashBonusPx : 0;
		const int aImpactX = static_cast<int>(mPosX) + (aProjectileRect.mX - mX) + aProjectileRect.mWidth / 2;
		const int aTargetX = aZombieRect.mX + aZombieRect.mWidth / 2;
		const int aCol = mBoard->PixelToGridXKeepOnBoard(aImpactX, mY);
		// Use lane spacing at a single column so the roof slope cannot offset the splash.
		const int aLaneHeight = mBoard->GridToPixelY(aCol, 1) - mBoard->GridToPixelY(aCol, 0);
		return std::abs(aTargetX - aImpactX) <= 3 * LAWN_TILE_WIDTH / 2 + aExtraRadius &&
			std::abs(aRowDeviation) * aLaneHeight <= 3 * aLaneHeight / 2 + aExtraRadius &&
			theZombie->EffectedByDamage(static_cast<unsigned int>(mDamageRangeFlags));
	}
	if (mProjectileType == ProjectileType::PROJECTILE_FIREBALL)
	{
		if (aRowDeviation != 0)
		{
			return false;
		}
	}
	else if (aRowDeviation > 1 || aRowDeviation < -1)
	{
		return false;
	}

	return theZombie->EffectedByDamage(static_cast<unsigned int>(mDamageRangeFlags)) && GetRectOverlap(aProjectileRect, aZombieRect) >= 0;
}

void Projectile::DoSplashDamage(Zombie* theZombie, const GridItem* theSkipObstacle)
{
	const ProjectileDefinition& aProjectileDef = GetProjectileDef();
	const bool aMelon = IsMelonProjectile();
	const Rect aSplashCenter = theZombie ? theZombie->GetZombieRect() : GetProjectileRect();
	const int aSplashCenterX = aSplashCenter.mX + aSplashCenter.mWidth / 2;

	int aZombiesGetSplashed = 0;
	if (!aMelon)
	{
		for (Zombie* aZombie : mBoard->mZombies)
		{
			if (!aZombie->mDead && aZombie != theZombie && IsZombieHitBySplash(aZombie, aSplashCenterX))
				++aZombiesGetSplashed;
		}
	}

	int aOriginalDamage = aProjectileDef.mDamage;
	int aSplashDamage = aMelon ? aProjectileDef.mSplashDamage : aOriginalDamage / 3;
	if (mProjectileType == ProjectileType::PROJECTILE_MELON)
	{
		const int aMelonStar = mSourcePlant == SEED_MELONPULT ? mStarLevelOverride : -1;
		const int aSplashPercent = mMelonSplashPercent > 0 ? mMelonSplashPercent :
			mBoard->ActivePlantStarEffects(SEED_MELONPULT, aMelonStar).melonSplashPercent;
		if (aSplashPercent > 0)
			aSplashDamage = AttributeResolution::ApplyIndependentMultiplier(aOriginalDamage, aSplashPercent / 100.0);
	}
	int aMaxSplashDamageAmount = aOriginalDamage * 7;
	int aSplashRemainder = 0;
	if (mProjectileType == ProjectileType::PROJECTILE_FIREBALL)
	{
		aMaxSplashDamageAmount = mIsBigPea ? TorchwoodStars::BigFireSplashPool : aOriginalDamage;
		if (mIsBlueFire && aZombiesGetSplashed > 0)
		{
			aMaxSplashDamageAmount = AttributeResolution::ApplyIndependentMultiplier(aMaxSplashDamageAmount, TorchwoodStars::BlueFireSplashPoolMultiplier);
			aSplashDamage = std::min(TorchwoodStars::BlueFireSplashTargetCap, aMaxSplashDamageAmount / aZombiesGetSplashed);
			if (aSplashDamage < TorchwoodStars::BlueFireSplashTargetCap)
				aSplashRemainder = aMaxSplashDamageAmount % aZombiesGetSplashed;
		}
	}
	int aSplashDamageAmount = aSplashDamage * aZombiesGetSplashed;
	if (!mIsBlueFire && aSplashDamageAmount > aMaxSplashDamageAmount)
	{
		if (mProjectileType == ProjectileType::PROJECTILE_FIREBALL && mIsBigPea)
		{
			aSplashDamage = std::max(1, aMaxSplashDamageAmount / aZombiesGetSplashed);
		}
		else
		{
			//aSplashDamage *= aMaxSplashDamageAmount / aSplashDamage;
			aSplashDamage = aOriginalDamage * aMaxSplashDamageAmount / (aSplashDamageAmount * 3);
			aSplashDamage = std::max(aSplashDamage, 1);
		}
	}

	const DamageTag aDirectTag = GetDirectDamageTag();
	const bool aFamilySplash = aMelon && mFamilyElement.type != ElementType::None;
	// Damage pre-existing ground armor before zombies so newly dropped armor from killed zombies is never splashed.
	if (aMelon)
	{
		const bool aMeteorSplash = IsFamilyMeteor();
		const Rect aProjRect = GetProjectileRect();
		const int aExtraRadius = mIsGiantMelon ? MelonPultStars::GiantSplashBonusPx : 0;
		const int aImpactX = static_cast<int>(mPosX) + (aProjRect.mX - mX) + aProjRect.mWidth / 2;
		const int aImpactCol = mBoard->PixelToGridXKeepOnBoard(aImpactX, mY);
		const int aLaneHeight = mBoard->GridToPixelY(aImpactCol, 1) - mBoard->GridToPixelY(aImpactCol, 0);
		unsigned int aArmorSplashFlags = GetDamageFlags(nullptr);
		SetBit(aArmorSplashFlags, static_cast<int>(DamageFlags::DAMAGE_BYPASSES_SHIELD), true);
		SetBit(aArmorSplashFlags, DAMAGE_AREA_OR_PIERCING, true);
		SetBit(aArmorSplashFlags, static_cast<int>(DamageFlags::DAMAGE_CAN_PLANT_CRIT), false);
		for (GridItem* aGridItem : mBoard->mGridItems)
		{
			if (!aGridItem || aGridItem == theSkipObstacle || !aGridItem->IsDestructibleObstacleActive())
				continue;
			const Rect aArmorRect = mBoard->GetDestructibleGridItemRect(aGridItem);
			const int aArmorCenterX = aArmorRect.mX + aArmorRect.mWidth / 2;
			const int aRowDev = aGridItem->mGridY - mRow;
			if (aMeteorSplash)
			{
				if (aRowDev != 0 || std::abs(aArmorCenterX - aImpactX) > LAWN_TILE_WIDTH / 2)
					continue;
			}
			else if (std::abs(aArmorCenterX - aImpactX) > 3 * LAWN_TILE_WIDTH / 2 + aExtraRadius ||
				std::abs(aRowDev) * aLaneHeight > 3 * aLaneHeight / 2 + aExtraRadius)
				continue;
			const bool aDirectArmorTile = (theZombie == nullptr && aRowDev == 0 && aGridItem->mGridX == aImpactCol);
			const int aBase = aDirectArmorTile ? aOriginalDamage : aSplashDamage;
			if (aBase <= 0)
				continue;
			const int aArmorDmg = mBoard->RelayProjectileDamage(aBase, this, aDirectArmorTile, nullptr, false, aArmorSplashFlags);
			mBoard->DamageDestructibleGridItem(aGridItem, aArmorDmg, aArmorSplashFlags, DamageTag::Normal, true, true);
		}
	}
	else if (mProjectileType == ProjectileType::PROJECTILE_FIREBALL && (theZombie != nullptr || theSkipObstacle != nullptr) && aSplashDamage > 0)
	{
		Rect aSplashRect = GetProjectileRect();
		aSplashRect.mWidth = 100;
		unsigned int aArmorSplashFlags = GetDamageFlags(nullptr);
		SetBit(aArmorSplashFlags, static_cast<int>(DamageFlags::DAMAGE_BYPASSES_SHIELD), true);
		SetBit(aArmorSplashFlags, DAMAGE_AREA_OR_PIERCING, true);
		SetBit(aArmorSplashFlags, static_cast<int>(DamageFlags::DAMAGE_CAN_PLANT_CRIT), false);
		const int aArmorDmg = mBoard->RelayProjectileDamage(aSplashDamage, this, false, nullptr, false, aArmorSplashFlags);
		for (GridItem* aGridItem : mBoard->mGridItems)
		{
			if (!aGridItem || aGridItem == theSkipObstacle || !aGridItem->IsDestructibleObstacleActive() || aGridItem->mGridY != mRow)
				continue;
			if (GetRectOverlap(aSplashRect, mBoard->GetDestructibleGridItemRect(aGridItem)) >= 0)
				mBoard->DamageDestructibleGridItem(aGridItem, aArmorDmg, aArmorSplashFlags, DamageTag::Normal, true, true);
		}
	}
	for (const ZombieID anId : mBoard->SnapshotZombieIds())
	{
		Zombie* aZombie = mBoard->ZombieTryToGet(anId);
		if (!aZombie || aZombie->mDead)
			continue;
		if ((aZombie == theZombie && (aMelon || aZombie->IsVaseDropTarget())) ||
			IsZombieHitBySplash(aZombie, aSplashCenterX))
		{
			unsigned int aDamageFlags = GetDamageFlags(aZombie);
			if (aZombie == theZombie)
			{
				const int aDirectDamage = mBoard->RelayProjectileDamage(aOriginalDamage, this, true, aZombie, false, aDamageFlags);
				TryRicochet(aZombie, aDamageFlags);
				aZombie->TakeDamage(
					aDirectDamage,
					aDamageFlags,
					mBoard->RelayProjectileSource(this),
					aDirectTag, mSourceSeat, 0, GetFreezeBuildupPercent(), mStarLevelOverride,
					GetElementBuildupPercent(), false, mSourcePlantId, 0, false, GetDamageCritSnapshot(), this);
				if (mSplitRearDamagePercent > 0)
					aZombie->TrySplitRearKnockback();
				mBoard->RecordProjectileBurstHit(this, aZombie);
			}
			else
			{
				const int aBaseSplash = aSplashDamage + (aSplashRemainder > 0 ? 1 : 0);
				if (aSplashRemainder > 0)
					--aSplashRemainder;
				if (aBaseSplash <= 0)
					continue;
				// Fireball splash is never tagged as DamageTag::Fire and never melts or clears cold.
				SetBit(aDamageFlags, static_cast<int>(DamageFlags::DAMAGE_BYPASSES_SHIELD), true);
				SetBit(aDamageFlags, DAMAGE_AREA_OR_PIERCING, true);
				if (!aMelon)
					SetBit(aDamageFlags, static_cast<int>(DamageFlags::DAMAGE_CAN_PLANT_CRIT), false);
				aZombie->TakeDamage(
					mBoard->RelayProjectileDamage(aBaseSplash, this, false, aZombie, false, aDamageFlags),
					aDamageFlags,
					mBoard->RelayProjectileSource(this),
					aFamilySplash ? aDirectTag : DamageTag::Normal, mSourceSeat, 0,
					aFamilySplash ? (mFamilyElement.type == ElementType::Ice ? mFamilyElement.splashPercent : 0) :
						GetFreezeBuildupPercent(false), mStarLevelOverride,
					aFamilySplash ? mFamilyElement.splashPercent : 0, false, mSourcePlantId, 0, false, GetDamageCritSnapshot(), this);
			}
		}
	}
}

void Projectile::UpdateLobMotion()
{
	if (IsFamilyMeteor())
	{
		mPosZ = std::min(0.0f, mPosZ + mVelZ);
		if (mPosZ == 0.0f)
		{
			mY = static_cast<int>(mPosY);
			DoImpact(FindCollisionTarget());
		}
		return;
	}

	if (IsCobCannonArtillery())
	{
		using namespace CobCannonTuning;
		const double aRatio = 1.0 - mCobFlightReducePercent / 100.0;
		const int anAscent = AttributeResolution::ResolveReducedDuration(AscentDuration, aRatio, AttributeResolution::MIN_CD_RATIO);
		const int aDescent = AttributeResolution::ResolveReducedDuration(DescentDuration, aRatio, AttributeResolution::MIN_CD_RATIO);
		if (mProjectileAge < anAscent)
		{
			mPosZ = ApexHeight * mProjectileAge / anAscent;
			mPosX += AscentHorizontalSpeed;
			return;
		}

		mRow = mCobTargetRow;
		mPosX = mCobTargetX;
		int aCobTargetCol = mBoard->PixelToGridXKeepOnBoard(mCobTargetX, 0);
		mPosY = mBoard->GridToPixelY(aCobTargetCol, mCobTargetRow);
		mShadowY = mPosY + 67.0f;
		mRotation = -PI / 2;
		const int anElapsedDescent = std::min(mProjectileAge - anAscent, aDescent);
		mPosZ = std::lerp(ApexHeight, ImpactHeight, static_cast<float>(anElapsedDescent) / aDescent);
		if (anElapsedDescent == aDescent)
		{
			const int aBeforeGargantuars = mBoard->GetLiveGargantuarCount();
			mBoard->KillAllZombiesInRadius(mRow, mPosX + 80, mPosY + 40, BlastRadius, BlastRowRange, true, mDamageRangeFlags,
				GetProjectileDef().mDamage, mSourcePlant, 1.0, mBoard->ProjectileLocalDamageBonus(this),
				mStarLevelOverride, DamageTag::Explosive, 0, mSourcePlantId, this);
			const int aAfterGargantuars = mBoard->GetLiveGargantuarCount();
			mBoard->mGargantuarsKillsByCornCob += aBeforeGargantuars - aAfterGargantuars;
			if (mBoard->mGargantuarsKillsByCornCob >= 2)
				ReportAchievement::GiveAchievement(mApp, PopcornParty, true);
			DoImpact(nullptr);
		}
		return;
	}

	const bool anAimedBasketball = mProjectileType == PROJECTILE_BASKETBALL &&
		(mBasketballPlantTarget != PLANTID_NULL || mTargetZombieID != ZOMBIEID_NULL);
	if (!anAimedBasketball || mProjectileAge <= BasketballFlightTicks)
	{
		mVelZ += mAccZ;
		if (mApp->mGameMode == GAMEMODE_CHALLENGE_HIGH_GRAVITY)
			mVelZ += mAccZ;
		mPosX += mVelX;
		mPosY += mVelY;
		mPosZ += mVelZ;
	}
	if (mProjectileType == ProjectileType::PROJECTILE_COBBIG)
	{
		mRotation = -atan2(mVelZ, mVelX);
	}

	bool isRising = mVelZ < 0.0f;
	if (anAimedBasketball && mProjectileAge < BasketballFlightTicks)
		return;
	if (!anAimedBasketball && isRising && mProjectileType == ProjectileType::PROJECTILE_BASKETBALL)
	{
		return;
	}
	constexpr int aCollisionStartAge = 20;
	if (!anAimedBasketball && static_cast<int64_t>(mProjectileAge) * (100 + mLobFlightPercent) > aCollisionStartAge * 100)
	{
		if (isRising)
		{
			return;
		}

		float aMinCollisionZ = -30.0f;
		if (mProjectileType == ProjectileType::PROJECTILE_BUTTER)
		{
			aMinCollisionZ = -32.0f;
		}
		else if (mProjectileType == ProjectileType::PROJECTILE_BASKETBALL)
		{
			aMinCollisionZ = 60.0f;
		}
		else if (mProjectileType == ProjectileType::PROJECTILE_MELON || mProjectileType == ProjectileType::PROJECTILE_WINTERMELON)
		{
			aMinCollisionZ = -35.0f;
		}
		if (mBoard->mPlantRow[mRow] == PlantRowType::PLANTROW_POOL)
		{
			aMinCollisionZ += 40.0f;
		}

		if (mPosZ <= aMinCollisionZ)
		{
			return;
		}
	}

	Plant* aPlant = nullptr;
	Zombie* aZombie = nullptr;
	if (anAimedBasketball)
	{
		aPlant = mBoard->mPlants.DataArrayTryToGet(static_cast<unsigned int>(mBasketballPlantTarget));
		if (aPlant && (aPlant->mDead || aPlant->NotOnGround()))
			aPlant = nullptr;
		Zombie* aLockedZombie = mBoard->ZombieTryToGet(mTargetZombieID);
		if (aLockedZombie && aLockedZombie->mRow == mRow &&
			aLockedZombie->EffectedByDamage((1U << DAMAGES_GROUND) | (1U << DAMAGES_OFF_GROUND)))
		{
			const SeedType aSource = mApp->IsRelayRoomMatch() ? SEED_HYPNOSHROOM : SEED_NONE;
			aLockedZombie->TakeDamage(GetProjectileDef().mDamage, 0U, aSource, DamageTag::Normal, mSourceSeat);
		}
	}
	else if (mProjectileType == ProjectileType::PROJECTILE_BASKETBALL || mProjectileType == ProjectileType::PROJECTILE_ZOMBIE_PEA)
	{
		aPlant = FindCollisionTargetPlant();
	}
	else
	{
		aZombie = FindCollisionTarget();
	}

	const bool hitGround = mPosZ > 80.0f;
	GridItem* aGroundArmor = nullptr;
	if (aZombie == nullptr && aPlant == nullptr && !anAimedBasketball &&
		mProjectileType != ProjectileType::PROJECTILE_BASKETBALL &&
		mProjectileType != ProjectileType::PROJECTILE_ZOMBIE_PEA &&
		(mPosZ >= 10.0f || hitGround))
	{
		const Rect aProjRect = GetProjectileRect();
		const int aProjCenterX = aProjRect.mX + aProjRect.mWidth / 2;
		int aBestDist = INT_MAX;
		for (GridItem* aItem : mBoard->mGridItems)
		{
			if (!aItem || !aItem->IsDestructibleObstacleActive() || aItem->mGridY != mRow)
				continue;
			const Rect aArmorRect = mBoard->GetDestructibleGridItemRect(aItem);
			if (GetRectOverlap(aProjRect, aArmorRect) < 0)
				continue;
			const int aDist = std::abs((aArmorRect.mX + aArmorRect.mWidth / 2) - aProjCenterX);
			if (aDist < aBestDist)
			{
				aBestDist = aDist;
				aGroundArmor = aItem;
			}
		}
	}
	if (aZombie == nullptr && aPlant == nullptr && aGroundArmor == nullptr && !hitGround && !anAimedBasketball)
	{
		return;
	}

	if (aPlant)
	{
		Plant* aUmbrellaPlant = mBoard->FindUmbrellaPlant(aPlant->mPlantCol, aPlant->mRow);
		if (aUmbrellaPlant)
		{
			if (aUmbrellaPlant->mState == PlantState::STATE_UMBRELLA_REFLECTING)
			{
				mApp->PlayFoley(FoleyType::FOLEY_SPLAT);
				int aRenderPosition = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_TOP, 0, 1);
				mApp->AddPvzpParticle(mPosX + 20.0f, mPosY + 20.0f, aRenderPosition, ParticleEffect::PARTICLE_UMBRELLA_REFLECT);
				UmbrellaWear::FinishReflection(*this, aUmbrellaPlant);
			}
			else if (aUmbrellaPlant->mState != PlantState::STATE_UMBRELLA_TRIGGERED)
			{
				mApp->PlayFoley(FoleyType::FOLEY_UMBRELLA);
				aUmbrellaPlant->DoSpecial();
			}
		}
		else
		{
			aPlant->TakeDamage(GetProjectileDef().mDamage, nullptr);
			aPlant->mEatenFlashCountdown = std::max(aPlant->mEatenFlashCountdown, 25);
			mApp->PlayFoley(FoleyType::FOLEY_SPLAT);
			Die();
		}
	}
	else
	{
		if (aZombie == nullptr && aGroundArmor != nullptr && !IsMelonProjectile())
		{
			unsigned int aFlags = GetDamageFlags(nullptr);
			const int aDamage = mBoard->RelayProjectileDamage(GetProjectileDef().mDamage, this, true, nullptr, false, aFlags);
			mBoard->DamageDestructibleGridItem(aGroundArmor, aDamage, aFlags, DamageTag::Normal,
				TestBit(aFlags, DAMAGE_BYPASSES_SHIELD), false);
		}
		DoImpact(aZombie);
	}
}

float Projectile::ForwardStep() const
{
	const float aBaseStep = mProjectileType == PROJECTILE_MAGNET_SCRAP
		? mVelX : FORWARD_PROJECTILE_SPEED * (mIsSniper ? 1.5f : 1.0f) * (1.0f + mGatlingSpeedPercent / 100.0f);
	float aStepScale = IsIceLance()
		? 1.0f + RelayPerkNumber("snow-pea-frost-rail", "lanceSpeedPercent", 15, 0, 200) / 100.0f
		: mIceLaneBoosted ? 1.0f + RelayPerkNumber("snow-pea-frost-rail", "trailSpeedPercent", 30, 0, 200) / 100.0f : 1.0f;
	if (mMotionType == MOTION_PUFF)
	{
		// Count distance in tenths of the original step, including the final partial step.
		const int aDistanceBefore = 10 * (mProjectileAge - 1) + 3 * mPuffBoostedSteps;
		const int aDistanceLeft = 10 * mPuffMaxAge - aDistanceBefore;
		aStepScale = std::min(aStepScale, std::max(0, aDistanceLeft) / 10.0f);
	}
	return aBaseStep * aStepScale;
}

void Projectile::UpdateNormalMotion()
{
	if (mMotionType == ProjectileMotion::MOTION_BACKWARDS)
	{
		mPosX -= 3.33f;
	}
	else if (mMotionType == ProjectileMotion::MOTION_HOMING)
	{
		Zombie* aZombie = mBoard->ZombieTryToGet(mTargetZombieID);
		if (aZombie && aZombie->mZombiePhase != PHASE_JACK_IN_THE_BOX_POPPING &&
			(aZombie->EffectedByDamage(static_cast<unsigned int>(mDamageRangeFlags)) ||
			aZombie->CanHitVaseDrop(static_cast<unsigned int>(mDamageRangeFlags))))
		{
			Rect aZombieRect = aZombie->GetZombieRect();
			SexyVector2 aTargetCenter(aZombie->ZombieTargetLeadX(0.0f), aZombieRect.mY + aZombieRect.mHeight / 2);
			SexyVector2 aProjectileCenter(mPosX + mWidth / 2, mPosY + mHeight / 2);
			SexyVector2 aToTarget = (aTargetCenter - aProjectileCenter).Normalize();
			SexyVector2 aMotion(mVelX, mVelY);

			aMotion += aToTarget * (0.001f * mProjectileAge);
			aMotion = aMotion.Normalize();
			aMotion *= CattailSpikeBaseSpeed;

			mVelX = aMotion.x;
			mVelY = aMotion.y;
			mRotation = -atan2(mVelY, mVelX);
		}
		else if (mTargetZombieID == ZombieID::ZOMBIEID_NULL && mCobTargetRow >= 0)
		{
			GridItem* aArmor = mBoard->GetActiveDestructibleGridItemAt(static_cast<int>(mCobTargetX), mCobTargetRow);
			if (!aArmor)
			{
				float aBestDistSq = FLT_MAX;
				for (GridItem* aItem : mBoard->mGridItems)
				{
					if (!aItem || !aItem->IsDestructibleObstacleActive())
						continue;
					const Rect aArmorRect = mBoard->GetDestructibleGridItemRect(aItem);
					const float aDx = (aArmorRect.mX + aArmorRect.mWidth * 0.5f) - (mPosX + mWidth * 0.5f);
					const float aDy = (aArmorRect.mY + aArmorRect.mHeight * 0.5f) - (mPosY + mHeight * 0.5f);
					const float aDistSq = aDx * aDx + aDy * aDy;
					if (aDistSq < aBestDistSq)
					{
						aBestDistSq = aDistSq;
						aArmor = aItem;
					}
				}
				if (aArmor)
				{
					mCobTargetX = static_cast<float>(aArmor->mGridX);
					mCobTargetRow = aArmor->mGridY;
				}
				else
				{
					mCobTargetX = -1.0f;
					mCobTargetRow = -1;
				}
			}
			if (aArmor)
			{
				const Rect aArmorRect = mBoard->GetDestructibleGridItemRect(aArmor);
				SexyVector2 aTargetCenter(aArmorRect.mX + aArmorRect.mWidth * 0.5f, aArmorRect.mY + aArmorRect.mHeight * 0.5f);
				SexyVector2 aProjectileCenter(mPosX + mWidth * 0.5f, mPosY + mHeight * 0.5f);
				SexyVector2 aToTarget = (aTargetCenter - aProjectileCenter).Normalize();
				SexyVector2 aMotion(mVelX, mVelY);
				aMotion += aToTarget * std::max(0.08f, 0.002f * mProjectileAge);
				if (aMotion.Magnitude() < 1e-4f)
					aMotion = aToTarget;
				aMotion = aMotion.Normalize();
				aMotion *= CattailSpikeBaseSpeed;
				mVelX = aMotion.x;
				mVelY = aMotion.y;
				mRotation = -atan2(mVelY, mVelX);
			}
		}

		const float aSpeedScale = 1.0f + mCattailSpikeSpeedPercent / 100.0f;
		mPosY += mVelY * aSpeedScale;
		mPosX += mVelX * aSpeedScale;
		mShadowY += mVelY * aSpeedScale;
		mRow = mBoard->PixelToGridYKeepOnBoard(mPosX, mPosY);
	}
	else if (mMotionType == ProjectileMotion::MOTION_STAR)
	{
		const float anOldY = mPosY;
		const bool aBounces = mSourcePlant == SEED_STARFRUIT &&
			(!mIsGoldStar || mPiercedZombieIds[0] == ZombieID::ZOMBIEID_NULL) &&
			mApp->GetRelayPerks().HasEffect(RelayPerkEffect::StarfruitStarlight, mSourcePlant);
		mPosY += mVelY;
		mPosX += mVelX;
		if (aBounces)
		{
			if (mPosX <= 0.0f && mVelX < 0.0f)
			{
				mPosX = -mPosX;
				mVelX = -mVelX;
			}

			constexpr float aTop = 40.0f;
			const float aBottom = static_cast<float>(BOARD_HEIGHT - mHeight);
			if ((mPosY <= aTop && mVelY < 0.0f) || (mPosY >= aBottom && mVelY > 0.0f))
			{
				const float anEdge = mVelY < 0.0f ? aTop : aBottom;
				mPosY = 2.0f * anEdge - mPosY;
				mVelY = -mVelY;
				// A vertical shot needs a rightward component to reach the exit.
				if (mVelX == 0.0f)
				{
					mVelX = std::abs(mVelY) * 0.5f;
					mVelY *= std::sqrt(0.75f);
				}
			}
			mX = static_cast<int>(mPosX);
			mY = static_cast<int>(mPosY + mPosZ);
		}
		mShadowY += aBounces ? mPosY - anOldY : mVelY;

		if (mVelY != 0.0f)
		{
			mRow = mBoard->PixelToGridYKeepOnBoard(mPosX, mPosY);
		}
	}
	else if (mMotionType == ProjectileMotion::MOTION_BEE)
	{
		if (mProjectileAge < 60)
		{
			mPosY -= 0.5f;
		}
		mPosX += 3.33f;
	}
	else if (mMotionType == ProjectileMotion::MOTION_FLOAT_OVER)
	{
		if (mVelZ < 0.0f)
		{
			mVelZ += 0.002f;
			mVelZ = std::min(mVelZ, 0.0f);
			mPosY += mVelZ;
			mRotation = 0.3f - 0.7f * mVelZ * PI * 0.25f;
		}
		mPosX += 0.4f;
	}
	else if (mMotionType == ProjectileMotion::MOTION_BEE_BACKWARDS)
	{
		if (mProjectileAge < 60)
		{
			mPosY -= 0.5f;
		}
		mPosX -= 3.33f;
	}
	else if (mMotionType == ProjectileMotion::MOTION_THREEPEATER)
	{
		mPosX += 3.33f;
		mPosY += mVelY;
		mVelY *= 0.97f;
		mShadowY += mVelY;
	}
	else
	{
		mPosX += ForwardStep();
		if (mMotionType == MOTION_PUFF && mIceLaneBoosted)
			++mPuffBoostedSteps;
	}

	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_HIGH_GRAVITY)
	{
		if (mMotionType == ProjectileMotion::MOTION_FLOAT_OVER)
		{
			mVelZ += 0.004f;
		}
		else
		{
			mVelZ += 0.2f;
		}

		mPosY += mVelZ;
	}

	if (mGroundPea)
		FollowPeaGround();
	if (IsIceLance())
		mBoard->ExtendFriendlyIce(this);
	if (mMotionType == MOTION_PUFF && 10 * mProjectileAge + 3 * mPuffBoostedSteps >= 10 * mPuffMaxAge)
		Die();
	else
	{
		ApplyFriendlyIceBoost();
		CheckForCollision();
	}
	if (!mDead)
		CheckForHighGround();
}

void Projectile::UpdateMotion()
{
	if (mIsRicochet)
	{
		UpdateRicochetMotion();
		return;
	}

	if (mAnimTicksPerFrame > 0)
	{
		mAnimCounter = (mAnimCounter + 1) % (mNumFrames * mAnimTicksPerFrame);
		mFrame = mAnimCounter / mAnimTicksPerFrame;
	}

	int aOldRow = mRow;
	float aOldY = mBoard->GetPosYBasedOnRow(mPosX, mRow);
	if (mMotionType == ProjectileMotion::MOTION_LOBBED)
	{
		UpdateLobMotion();
	}
	else
	{
		UpdateNormalMotion();
	}

	if (mGroundPea)
		return;
	float aSlopeHeightChange = mBoard->GetPosYBasedOnRow(mPosX, aOldRow) - aOldY;
	if (IsCobCannonArtillery())
	{
		aSlopeHeightChange = 0.0f;  // Fix The Roof Offset Bug of Corn Cob
	}
	if (mMotionType == ProjectileMotion::MOTION_FLOAT_OVER)
	{
		mPosY += aSlopeHeightChange;
	}
	if (mMotionType == ProjectileMotion::MOTION_LOBBED)
	{
		mPosY += aSlopeHeightChange;
		mPosZ -= aSlopeHeightChange;
	}
	mShadowY += aSlopeHeightChange;
	mX = static_cast<int>(mPosX);
	mY = static_cast<int>(mPosY + mPosZ);
}

bool Projectile::CanRicochetTo(Zombie* theZombie)
{
	return theZombie && !theZombie->IsDeadOrDying() && !theZombie->IsTangleKelpTarget() &&
		theZombie->mZombiePhase != PHASE_JACK_IN_THE_BOX_POPPING &&
		!(mApp->mRelay && mApp->mRelay->IsTransferring(mBoard->ZombieGetID(theZombie))) &&
		theZombie->EffectedByDamage(static_cast<unsigned int>(mDamageRangeFlags));
}

void Projectile::TryRicochet(Zombie* theZombie, unsigned int theDamageFlags)
{
	if (mFamilyDamagePercent > 0 || mIsRicochet || IsBarragePea() || mSourcePlant != SeedType::SEED_THREEPEATER ||
		(mProjectileType != ProjectileType::PROJECTILE_PEA && mProjectileType != ProjectileType::PROJECTILE_FIREBALL &&
			mProjectileType != ProjectileType::PROJECTILE_SNOWPEA))
		return;
	if (mApp->mRelay && mApp->mRelay->IsTransferring(mBoard->ZombieGetID(theZombie)))
		return;

	const auto aStar = mBoard->ActivePlantStarEffects(mSourcePlant, mStarLevelOverride);
	const double aChance = AttributeResolution::ResolveChance(0.0, aStar.ricochetChancePercent / 100.0);
	if (aChance <= 0.0 || RandRangeFloat(0.0f, 1.0f) >= aChance)
		return;

	const Rect anImpactRect = theZombie->GetZombieRect();
	const int anImpactX = anImpactRect.mX + anImpactRect.mWidth / 2;
	Zombie* aTarget = nullptr;
	int aBestRowPriority = 2;
	int aBestDistance = ThreepeaterStars::RicochetRangePx + 1;
	for (Zombie* aZombie : mBoard->mZombies)
	{
		const int aRowDistance = std::abs(aZombie->mRow - theZombie->mRow);
		if (aZombie == theZombie || aRowDistance > 1 || !CanRicochetTo(aZombie))
			continue;

		const Rect aRect = aZombie->GetZombieRect();
		const int aDeltaX = aRect.mX + aRect.mWidth / 2 - anImpactX;
		const int aDistance = std::abs(aDeltaX);
		if (aDistance > ThreepeaterStars::RicochetRangePx || (aRowDistance == 0 && aDeltaX <= 0))
			continue;
		const int aRowPriority = aRowDistance == 1 ? 0 : 1;
		if (aRowPriority < aBestRowPriority || (aRowPriority == aBestRowPriority && aDistance < aBestDistance))
		{
			aTarget = aZombie;
			aBestRowPriority = aRowPriority;
			aBestDistance = aDistance;
		}
	}
	if (!aTarget)
		return;

	Projectile* aChild = mBoard->AddProjectile(static_cast<int>(mPosX), static_cast<int>(mPosY + mPosZ),
		mRenderOrder, mRow,
		mProjectileType == ProjectileType::PROJECTILE_FIREBALL ? ProjectileType::PROJECTILE_PEA : mProjectileType, mSourcePlant);
	if (!aChild)
		return;
	aChild->mProjectileType = mProjectileType;
	aChild->mStarLevelOverride = mStarLevelOverride;
	aChild->mIsRicochet = true;
	aChild->SetFamilyElement(mFamilyElement);
	if (mSourceStatsCaptured)
	{
		aChild->mSourceStatsCaptured = true;
		aChild->mSourceDamageBonusPercent = mSourceDamageBonusPercent;
		aChild->mSourceLocalDamageBonusPercent = mSourceLocalDamageBonusPercent;
		aChild->mSourceChosenBonus = mSourceChosenBonus;
		aChild->mDamageCrit = mDamageCrit;
		aChild->mFinalExecutionDamagePenalty = mFinalExecutionDamagePenalty;
		aChild->mIsBigPea = mIsBigPea;
		aChild->mTorchwoodDirectPercent = mTorchwoodDirectPercent;
	}
	else
	{
		// Shots from older saves carry separate damage amounts for each exposure and pot state.
		const auto aResolve = [&](int theExposure, bool theIncludePot)
		{
			const int aDamage = mBoard->RelayProjectileDamage(GetProjectileDef().mDamage, this, true, theZombie, false,
				theDamageFlags, theExposure, theIncludePot);
			return AttributeResolution::ApplyIndependentMultiplier(aDamage, ThreepeaterStars::RicochetDamageMultiplier);
		};
		aChild->mRicochetDamage = aResolve(0, false);
		aChild->mRicochetExposedDamage = aResolve(PlanternStars::ExposurePercent, false);
		for (int anExposure = 0; anExposure < 2; ++anExposure)
			aChild->mRicochetWeakDamage[0][anExposure] = aResolve(GarlicStars::WeakDamagePercent + anExposure * PlanternStars::ExposurePercent, false);
		if (mBoard->FlowerPotDamagePercent(mSupportingFlowerPot) > 0)
		{
			aChild->mSupportingFlowerPot = mSupportingFlowerPot;
			aChild->mRicochetDamageWithPot = aResolve(0, true);
			aChild->mRicochetExposedDamageWithPot = aResolve(PlanternStars::ExposurePercent, true);
			for (int anExposure = 0; anExposure < 2; ++anExposure)
				aChild->mRicochetWeakDamage[1][anExposure] = aResolve(GarlicStars::WeakDamagePercent + anExposure * PlanternStars::ExposurePercent, true);
		}
	}
	aChild->mHexTraitFlags = mHexTraitFlags & PROJ_TRAIT_SHIELD_BREAK_FREEZE;
	aChild->mTargetZombieID = mBoard->ZombieGetID(aTarget);
	aChild->mDamageRangeFlags = mDamageRangeFlags;
	aChild->mSourcePlantId = mSourcePlantId;
	aChild->mSourceSeat = mSourceSeat;
	aChild->mCoopOperator = mCoopOperator;
	aChild->mIsBlueFire = mIsBlueFire;
	if (mProjectileType == ProjectileType::PROJECTILE_FIREBALL)
		aChild->AttachFirePeaAnimation();
}

void Projectile::UpdateRicochetMotion()
{
	Zombie* aTarget = mBoard->ZombieTryToGet(mTargetZombieID);
	if (!CanRicochetTo(aTarget))
	{
		Die();
		return;
	}

	const Rect aRect = aTarget->GetZombieRect();
	const float aDx = aRect.mX + aRect.mWidth * 0.5f - mWidth * 0.5f - mPosX;
	const float aDy = aRect.mY + aRect.mHeight * 0.5f - mHeight * 0.5f - mPosY;
	const float aDistance = std::hypot(aDx, aDy);
	constexpr float aSpeed = 3.0f * FORWARD_PROJECTILE_SPEED;
	const float aStep = aDistance > aSpeed ? aSpeed / aDistance : 1.0f;
	mPosX += aDx * aStep;
	mPosY += aDy * aStep;
	mX = static_cast<int>(mPosX);
	mY = static_cast<int>(mPosY);
	mRow = mBoard->PixelToGridYKeepOnBoard(mX, mY);
	mShadowY = mBoard->GetPosYBasedOnRow(mPosX, mRow) + 67.0f;
	if (aStep == 1.0f)
		DoImpact(aTarget);
}

void Projectile::PlayImpactSound(Zombie* theZombie)
{
	bool aPlayHelmSound = true;
	bool aPlaySplatSound = true;
	if (mProjectileType == ProjectileType::PROJECTILE_KERNEL)
	{
		mApp->PlayFoley(FoleyType::FOLEY_KERNEL_SPLAT);
		aPlayHelmSound = false;
		aPlaySplatSound = false;
	}
	else if (mProjectileType == ProjectileType::PROJECTILE_BUTTER)
	{
		mApp->PlayFoley(FoleyType::FOLEY_BUTTER);
		aPlaySplatSound = false;
	}
	else if (mProjectileType == ProjectileType::PROJECTILE_FIREBALL && IsSplashDamage(theZombie))
	{
		mApp->PlayFoley(FoleyType::FOLEY_IGNITE);
		aPlayHelmSound = false;
		aPlaySplatSound = false;
	}
	else if (mProjectileType == ProjectileType::PROJECTILE_MELON || mProjectileType == ProjectileType::PROJECTILE_WINTERMELON)
	{
		mApp->PlayFoley(FoleyType::FOLEY_MELONIMPACT);
		aPlaySplatSound = false;
	}

	if (aPlayHelmSound && theZombie)
	{
		const auto aHelm = theZombie->mExtraHelmHealth > 0 ? theZombie->mExtraHelmType : theZombie->mHelmType;
		if (aHelm == HELMTYPE_PAIL)
		{
			mApp->PlayFoley(FoleyType::FOLEY_SHIELD_HIT);
			aPlaySplatSound = false;
		}
		else if (aHelm == HELMTYPE_TRAFFIC_CONE || aHelm == HELMTYPE_DIGGER || aHelm == HELMTYPE_FOOTBALL)
		{
			mApp->PlayFoley(FoleyType::FOLEY_PLASTIC_HIT);
		}
	}

	if (aPlaySplatSound)
	{
		mApp->PlayFoley(FoleyType::FOLEY_SPLAT);
	}
}

namespace
{
constexpr bool CanProjectilePierce(ProjectileType theType, uint32_t theTraits)
{
	return theType != PROJECTILE_COBBIG && (theTraits & Projectile::PROJ_TRAIT_ICE_LANCE) == 0;
}
}

void Projectile::RockImpact(Zombie& primary, int damage, bool allowControl)
{
	const auto star = mBoard->ActivePlantStarEffects(mSourcePlant, mStarLevelOverride);
	const Rect bounds = primary.GetZombieRect();
	// A live secondary front armor (door / newspaper / ladder) absorbs the direct hit.
	// Such a hit must neither knock back nor stun, and must not spend the control cooldown.
	// The 3-star spiked-rock splash and base damage are unaffected.
	if (allowControl)
	{
		const bool guaranteed = mSpikedRock && (!IsBarragePea() || mBarrageHitIds[0] == ZOMBIEID_NULL);
		primary.ApplyRockImpact(guaranteed, star.rockControlBonus);
	}
	if (!mSpikedRock || star.rockSplashPercent <= 0) return;

	// Use the pre-knockback centre. Crit and source bonuses are already in damage.
	const int center = bounds.mX + bounds.mWidth / 2;
	const int splash = AttributeResolution::ApplyIndependentMultiplier(damage, star.rockSplashPercent / 100.0);
	constexpr unsigned flags = (1U << DAMAGE_SOURCE_RESOLVED) | (1U << DAMAGE_BYPASSES_SHIELD) |
		(1U << DAMAGE_AREA_OR_PIERCING) | (1U << DAMAGE_NO_CHILL);
	for (auto id : mBoard->SnapshotZombieIds())
	{
		auto* target = mBoard->ZombieTryToGet(id);
		if (!target || target == &primary || target->mRow != mRow || target->mMindControlled ||
			target->IsDeadOrDying() || target->mZombiePhase == PHASE_JACK_IN_THE_BOX_POPPING ||
			!target->EffectedByDamage(mDamageRangeFlags)) continue;
		const auto rect = target->GetZombieRect();
		if (std::abs(rect.mX + rect.mWidth / 2 - center) <= star.rockRadiusPx)
			target->TakeDamage(splash, flags, mSourcePlant, DamageTag::Normal, mSourceSeat, 0, 0,
				mStarLevelOverride, 0, false, mSourcePlantId);
	}
}

void Projectile::DoImpact(Zombie* theZombie)
{
	if (mProjectileType != PROJECTILE_PRIMAL_PEA)
		PlayImpactSound(theZombie);
	else if (theZombie)
	{
		mApp->PlayExtensionAudio(ExtensionAudio::Slot::RockHit);
		mBoard->AddRockChips(mPosX + 20, mPosY + mPosZ + 20);
	}
	const bool aPiercingShot = mIsGoldStar ||
		(mSourcePlant == SeedType::SEED_CACTUS && mProjectileType == ProjectileType::PROJECTILE_SPIKE);
	bool aVolleyPierce = false;
	if (theZombie && !IsBarragePea() && mSourcePlant == SEED_REPEATER && remainingPierces > 0)
	{
		const Plant* aSource = mBoard->mPlants.DataArrayTryToGet(static_cast<unsigned int>(mSourcePlantId));
		aVolleyPierce = aSource && !aSource->mDead &&
			aSource->HasMatchingBurstHits(mBurstId, mBoard->ZombieGetID(theZombie), remainingPierces);
	}
	const bool aCanPierce = CanProjectilePierce(mProjectileType, mHexTraitFlags);
	const double aVolleyDamageMultiplier = aVolleyPierce && !aCanPierce ? 1.25 : 1.0;
	const bool aContinues = aCanPierce &&
		(aVolleyPierce || (theZombie && aPiercingShot && remainingPierces > 0 &&
		(!mIsGoldStar || mPiercedZombieIds[0] == ZombieID::ZOMBIEID_NULL)));
	if (IsIceLance())
	{
		if (theZombie)
			DetonateIceLance(theZombie, aVolleyDamageMultiplier);
		Die();
		return;
	}
	bool aButterBlockedByShield = false;
	int aCobBlastRow = mCobTargetRow;
	float aCobBlastX = mPosX + 80.0f;
	float aCobBlastY = mPosY + 40.0f;

	if (mProjectileType == ProjectileType::PROJECTILE_COBBIG && !IsCobCannonArtillery() && mFamilyDamagePercent == 0)
	{
		if (theZombie)
		{
			const Rect aRect = theZombie->GetZombieRect();
			aCobBlastRow = theZombie->mRow;
			aCobBlastX = aRect.mX + aRect.mWidth * 0.5f;
			aCobBlastY = aRect.mY + aRect.mHeight * 0.5f;
		}
		else
		{
			aCobBlastX = mPosX + mWidth * 0.5f;
			aCobBlastY = mPosY + mPosZ + mHeight * 0.5f;
			aCobBlastRow = mBoard->PixelToGridYKeepOnBoard(static_cast<int>(aCobBlastX), static_cast<int>(aCobBlastY));
		}
		const int aBeforeGargantuars = mBoard->GetLiveGargantuarCount();
		mBoard->KillAllZombiesInRadius(aCobBlastRow, static_cast<int>(aCobBlastX), static_cast<int>(aCobBlastY),
			CobCannonTuning::BlastRadius, CobCannonTuning::BlastRowRange, true, 127,
			GetProjectileDef().mDamage, mSourcePlant, aVolleyDamageMultiplier, mBoard->ProjectileLocalDamageBonus(this),
			mStarLevelOverride, DamageTag::Explosive, 0, mSourcePlantId, this);
		if (theZombie)
			mBoard->RecordProjectileBurstHit(this, theZombie);
		const int aAfterGargantuars = mBoard->GetLiveGargantuarCount();
		mBoard->mGargantuarsKillsByCornCob += aBeforeGargantuars - aAfterGargantuars;
		if (mBoard->mGargantuarsKillsByCornCob >= 2)
			ReportAchievement::GiveAchievement(mApp, PopcornParty, true);
	}
	else if (IsSplashDamage(theZombie))
	{
		DoSplashDamage(theZombie);
	}
	else if (theZombie && mProjectileType == ProjectileType::PROJECTILE_MAGNET_SCRAP)
	{
		constexpr unsigned int aFlags = (1U << DamageFlags::DAMAGE_BYPASSES_SHIELD) |
			(1U << DamageFlags::DAMAGE_PLANT_ATTACK) | (1U << DamageFlags::DAMAGE_CAN_PLANT_CRIT);
		theZombie->TakeDamage(mBoard->RelayProjectileDamage(mMagnetScrapDamage, this, true, theZombie, false, aFlags),
			aFlags, mSourcePlant, DamageTag::Normal, mSourceSeat, 0, 0, mStarLevelOverride, 0,
			false, mSourcePlantId, 0, false, GetDamageCritSnapshot(), this);
		theZombie->ApplyPlantStun(MagnetShroomStars::ScrapStunDuration);
	}
	else if (theZombie && mIsRicochet)
	{
		const auto aFlags = GetDamageFlags(theZombie);
		int aDamage;
		if (mSourceStatsCaptured)
			aDamage = mBoard->RelayProjectileDamage(GetProjectileDef().mDamage, this, true, theZombie, false, aFlags);
		else
		{
			const bool anExposed = mBoard->PlanternExposureAt(theZombie) > 0;
			const bool aHasPot = mRicochetDamageWithPot > 0 && mBoard->FlowerPotDamagePercent(mSupportingFlowerPot) > 0;
			aDamage = aHasPot ? (anExposed ? mRicochetExposedDamageWithPot : mRicochetDamageWithPot) :
				(anExposed && mRicochetExposedDamage > 0 ? mRicochetExposedDamage : mRicochetDamage);
			if (theZombie->mGarlicWeakTimer > 0 && mRicochetWeakDamage[aHasPot][anExposed] > 0)
				aDamage = mRicochetWeakDamage[aHasPot][anExposed];
		}
		theZombie->TakeDamage(aDamage, aFlags, mSourcePlant, GetDirectDamageTag(), mSourceSeat, 0,
			GetFreezeBuildupPercent(), mStarLevelOverride, GetElementBuildupPercent(),
			false, mSourcePlantId, 0, false, GetDamageCritSnapshot(), this);
	}
	else if (theZombie)
	{
		unsigned int aDamageFlags = GetDamageFlags(theZombie);
		if (aVolleyPierce && !(theZombie->mShieldType == SHIELDTYPE_DOOR && CanReflectFromDoor(*theZombie)))
			SetBit(aDamageFlags, DAMAGE_BYPASSES_SHIELD, true);
		const int aStarBurst = mProjectileType == PROJECTILE_KERNEL
			? mBoard->ActivePlantStarEffects(mSourcePlant, mStarLevelOverride).kernelBurstDamage : 0;
		const int aBurstDamage = KernelPultStars::CanBurst(mSourcePlant, mProjectileType,
			mFamilyDamagePercent > 0, aStarBurst, theZombie->mButteredCounter) ? aStarBurst : 0;
		const Rect aBurstBounds = aBurstDamage > 0 ? theZombie->GetZombieRect() : Rect();
		const auto aBurstTargets = aBurstDamage > 0 ? mBoard->SnapshotZombieIds() : std::vector<ZombieID>{};
		const int aBaseNoChilled = mBoard->RelayProjectileDamage(GetProjectileDef().mDamage, this, true, theZombie, true, aDamageFlags);
		const bool aBlockedBySecondaryArmor = theZombie->mShieldType != ShieldType::SHIELDTYPE_NONE &&
			!TestBit(aDamageFlags, static_cast<int>(DamageFlags::DAMAGE_BYPASSES_SHIELD)) &&
			!TestBit(aDamageFlags, static_cast<int>(DamageFlags::DAMAGE_HITS_SHIELD_AND_BODY)) &&
			theZombie->mShieldHealth >= aBaseNoChilled;
		const int aFinalDamage = aBlockedBySecondaryArmor
			? aBaseNoChilled
			: mBoard->RelayProjectileDamage(GetProjectileDef().mDamage, this, true, theZombie, false, aDamageFlags);
		TryRicochet(theZombie, aDamageFlags);
		const bool aSporeBurst = mFamilyDamagePercent == 0 && mProjectileType == ProjectileType::PROJECTILE_PUFF &&
			mBoard->RelayProjectileSource(this) == SeedType::SEED_PUFFSHROOM &&
			mBoard->ActivePlantStarEffects(SeedType::SEED_PUFFSHROOM, mStarLevelOverride).sporeBurst;
		int aSporeDamage[2][2]{};
		if (aSporeBurst && theZombie->mSporeStacks == 5)
		{
			for (int aWeakness = 0; aWeakness < 2; ++aWeakness)
				for (int anExposure = 0; anExposure < 2; ++anExposure)
					aSporeDamage[aWeakness][anExposure] = mBoard->RelayProjectileDamage(GetProjectileDef().mDamage, this,
						true, theZombie, aBlockedBySecondaryArmor, aDamageFlags,
						aWeakness * GarlicStars::WeakDamagePercent + anExposure * PlanternStars::ExposurePercent);
		}
		const bool aHadShield = theZombie->mShieldType != ShieldType::SHIELDTYPE_NONE && theZombie->mShieldHealth > 0;
		const int aBodyHelmBefore = theZombie->mBodyHealth + theZombie->mHelmHealth + theZombie->mExtraHelmHealth;
		int resolved = 0;
		theZombie->TakeDamage(aFinalDamage, aDamageFlags, mSourcePlant, GetDirectDamageTag(), mSourceSeat,
			(mSourcePlant == SEED_CACTUS || mSourcePlant == SEED_CATTAIL) ? mBoard->ProjectileLocalDamageBonus(this) : 0,
			GetFreezeBuildupPercent(), mStarLevelOverride, GetElementBuildupPercent(),
			false, mSourcePlantId, 0, false, GetDamageCritSnapshot(), this, ZOMBIEID_NULL, 0, 1.0, &resolved);
		if (resolved > 0 && mProjectileType == PROJECTILE_PRIMAL_PEA)
		{
			// A hit absorbed by a live secondary front armor (door / newspaper / ladder)
			// counts as blocked by armor: no knockback, no stun, and no control cooldown.
			// A hit that reaches body or helmet (helmet alone, or armor already gone)
			// keeps the normal control roll.
			const bool aPrimalBlockedByFrontArmor = aHadShield &&
				!TestBit(aDamageFlags, static_cast<int>(DamageFlags::DAMAGE_BYPASSES_SHIELD)) &&
				!TestBit(aDamageFlags, static_cast<int>(DamageFlags::DAMAGE_HITS_SHIELD_AND_BODY)) &&
				(theZombie->mBodyHealth + theZombie->mHelmHealth + theZombie->mExtraHelmHealth >= aBodyHelmBefore);
			RockImpact(*theZombie, resolved, !aPrimalBlockedByFrontArmor);
		}
		aButterBlockedByShield = aHadShield &&
			!TestBit(aDamageFlags, static_cast<int>(DamageFlags::DAMAGE_BYPASSES_SHIELD)) &&
			!TestBit(aDamageFlags, static_cast<int>(DamageFlags::DAMAGE_HITS_SHIELD_AND_BODY)) &&
			(theZombie->mBodyHealth + theZombie->mHelmHealth + theZombie->mExtraHelmHealth >= aBodyHelmBefore);
		if (aBurstDamage > 0)
		{
			const int aCenterX = aBurstBounds.mX + aBurstBounds.mWidth / 2;
			constexpr unsigned int aSplashFlags = 1U << DamageFlags::DAMAGE_BYPASSES_SHIELD;
			const int aSourceBonus = mBoard->ProjectileLocalDamageBonus(this);
			for (const ZombieID anId : aBurstTargets)
			{
				Zombie* aOther = mBoard->ZombieTryToGet(anId);
				if (!aOther || aOther == theZombie || aOther->mRow != theZombie->mRow || aOther->mDead || aOther->mBlowingAway ||
					aOther->IsTangleKelpTarget() || !aOther->EffectedByDamage(mDamageRangeFlags, true))
					continue;
				const Rect aBounds = aOther->GetZombieRect();
				if (std::abs(aBounds.mX + aBounds.mWidth / 2 - aCenterX) > KernelPultStars::BurstRangePx)
					continue;
				const double aBarrageScale = MeteorShowerSideTable::BarrageDamageScale(mBoard, this);
				const int aDamage = mSourceStatsCaptured
					? AttributeResolution::ResolveAdditiveValue(aBurstDamage, 0.0,
						(mSourceDamageBonusPercent + aSourceBonus + mBoard->StarDamagePercent(mSourcePlant, mStarLevelOverride) +
							mBoard->PlantTargetDamageBonusPercent(aOther, aSplashFlags)) / 100.0,
						aBarrageScale * mBoard->SunflowerTrophyDamageMultiplier())
					: mBoard->RelayPlantDamage(aBurstDamage, mSourcePlant, aBarrageScale, aOther, aSplashFlags, aSourceBonus, mStarLevelOverride);
				aOther->TakeDamage(aDamage, aSplashFlags, mSourcePlant, DamageTag::Normal, mSourceSeat);
			}
		}
		mBoard->RecordProjectileBurstHit(this, theZombie);
		if (mIsTidalSpore)
			theZombie->TryTidalKnockback();
		if (mSplitRearDamagePercent > 0)
			theZombie->TrySplitRearKnockback();
		if (aSporeBurst && !theZombie->IsVaseDropTarget())
			theZombie->AddSporeStack(aSporeDamage, SeedType::SEED_PUFFSHROOM, static_cast<unsigned int>(mDamageRangeFlags));
	}

	if (IsBarragePea() && theZombie)
	{
		const auto aSlot = std::ranges::find(mBarrageHitIds, ZOMBIEID_NULL);
		PVZP_ASSERT(aSlot != mBarrageHitIds.end());
		if (aSlot != mBarrageHitIds.end())
			*aSlot = mBoard->ZombieGetID(theZombie);
		const bool keepAlive = (--mBarrageHitsLeft > 0);
		if (RelaySyncV2::IsSyncV2CaptureActive() && mBoard)
			RelaySyncV2::TapProjectileImpact(*mBoard, static_cast<uint32_t>(mBoard->mProjectiles.DataArrayGetID(this)), mPosX, 1, keepAlive);
		if (!keepAlive)
			Die();
		return;
	}

	float aLastPosX = mPosX - mVelX;
	float aLastPosY = mPosY + mPosZ - mVelY - mVelZ;
	ParticleEffect aEffect = ParticleEffect::PARTICLE_NONE;
	float aSplatPosX = mPosX + 12.0f;
	float aSplatPosY = mPosY + 12.0f;
	switch (mProjectileType)
	{
	case ProjectileType::PROJECTILE_MELON:
		mApp->AddPvzpParticle(aLastPosX + 30.0f, aLastPosY + 30.0f, mRenderOrder + 1, ParticleEffect::PARTICLE_MELONSPLASH);
		break;
	case ProjectileType::PROJECTILE_WINTERMELON:
		mApp->AddPvzpParticle(aLastPosX + 30.0f, aLastPosY + 30.0f, mRenderOrder + 1, ParticleEffect::PARTICLE_WINTERMELON);
		break;
	case ProjectileType::PROJECTILE_COBBIG:
	{
		if (mFamilyDamagePercent > 0)
		{
			aEffect = PARTICLE_POPCORNSPLASH;
			break;
		}
		int aRenderOrder = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_GROUND, aCobBlastRow, 2);
		mApp->AddPvzpParticle(aCobBlastX, aCobBlastY, aRenderOrder, ParticleEffect::PARTICLE_BLASTMARK);
		mApp->AddPvzpParticle(aCobBlastX, aCobBlastY, mRenderOrder + 1, ParticleEffect::PARTICLE_POPCORNSPLASH);
		mApp->PlaySample(SOUND_DOOMSHROOM);
		mBoard->ShakeBoard(3, -4);
		break;
	}
	case PROJECTILE_PRIMAL_PEA: break;
	case ProjectileType::PROJECTILE_PEA:
		aSplatPosX -= 15.0f;
		aEffect = ParticleEffect::PARTICLE_PEA_SPLAT;
		break;
	case ProjectileType::PROJECTILE_SNOWPEA:
		aSplatPosX -= 15.0f;
		aEffect = ParticleEffect::PARTICLE_SNOWPEA_SPLAT;
		break;
	case ProjectileType::PROJECTILE_FIREBALL:
	{
		if (IsSplashDamage(theZombie))
		{
			if (Reanimation* aFireReanim = mApp->AddReanimation(mPosX + 38.0f, mPosY - 20.0f, mRenderOrder + 1, ReanimationType::REANIM_JALAPENO_FIRE))
			{
				aFireReanim->mAnimTime = 0.25f;
				aFireReanim->mAnimRate = 24.0f;
				aFireReanim->OverrideScale(0.7f, 0.4f);
				if (mIsBlueFire)
					aFireReanim->mColorOverride = Color(75, 160, 255);
			}
		}
		break;
	}
	case ProjectileType::PROJECTILE_STAR:
		aEffect = ParticleEffect::PARTICLE_STAR_SPLAT;
		break;
	case ProjectileType::PROJECTILE_PUFF:
		aSplatPosX -= 20.0f;
		aEffect = ParticleEffect::PARTICLE_PUFF_SPLAT;
		break;
	case ProjectileType::PROJECTILE_CABBAGE:
		aSplatPosX = aLastPosX - 38.0f;
		aSplatPosY = aLastPosY + 23.0f;
		aEffect = ParticleEffect::PARTICLE_CABBAGE_SPLAT;
		break;
	case ProjectileType::PROJECTILE_BUTTER:
		aSplatPosX = aLastPosX - 20.0f;
		aSplatPosY = aLastPosY + 63.0f;
		aEffect = ParticleEffect::PARTICLE_BUTTER_SPLAT;

		if (theZombie && !aButterBlockedByShield)
		{
			const double aCtrlScale = MeteorShowerSideTable::ControlAndElementScale(mBoard, this);
			const int aButterTicks = MeteorShowerSideTable::ComputeScaledControlTicks(KernelPultStars::ButterDuration, aCtrlScale);
			if (aButterTicks > 0 && theZombie->ApplyButter(aButterTicks) && mSourcePlant == SEED_KERNELPULT && !mApp->IsIZombieLevel())
				mApp->RecordPlantStat(mSourcePlant, PlantStarStat::ButterApplications, 1);
		}
		break;
	default:
		break;
	}

	if (aEffect != ParticleEffect::PARTICLE_NONE)
	{
		if (theZombie && !theZombie->IsVaseDropTarget())
		{
			float aPosX = aSplatPosX + 52.0f - theZombie->mX;
			float aPosY = aSplatPosY - theZombie->mY;
			if (theZombie->mZombiePhase == ZombiePhase::PHASE_SNORKEL_WALKING_IN_POOL || theZombie->mZombiePhase == ZombiePhase::PHASE_DOLPHIN_WALKING_IN_POOL)
			{
				aPosY += 60.0f;
			}
			if (mMotionType == ProjectileMotion::MOTION_BACKWARDS)
			{
				aPosX -= 80.0f;
			}
			else if (mPosX > theZombie->mX + 40 && mMotionType != ProjectileMotion::MOTION_LOBBED)
			{
				aPosX -= 60.0f;
			}

			aPosY = std::clamp(aPosY, 20.0f, 100.0f);
			theZombie->AddAttachedParticle(aPosX, aPosY, aEffect);
		}
		else
		{
			mApp->AddPvzpParticle(aSplatPosX, aSplatPosY, mRenderOrder + 1, aEffect);
		}
	}

	if (RelaySyncV2::IsSyncV2CaptureActive() && mBoard)
		RelaySyncV2::TapProjectileImpact(*mBoard, static_cast<uint32_t>(mBoard->mProjectiles.DataArrayGetID(this)), mPosX, static_cast<uint8_t>(aEffect), aContinues);
	if (aContinues)
	{
		const int aSlot = mPiercedZombieIds[0] == ZombieID::ZOMBIEID_NULL ? 0 : 1;
		mPiercedZombieIds[aSlot] = mBoard->ZombieGetID(theZombie);
		remainingPierces = aVolleyPierce ? 0 : remainingPierces - 1;
	}
	else
		Die();
}

bool Projectile::TryPortalTeleport(GridItem* thePortal, GridItem* theDestinationPortal)
{
	if (mDead || !thePortal || !theDestinationPortal)
		return false;
	if (mProjectileType != PROJECTILE_PRIMAL_PEA && mProjectileType != PROJECTILE_BLOOMERANG)
		return false;
	if (mPortalTeleports >= MaxPortalTeleports || mPortalCooldown > 0)
		return false;
	if (mRow != thePortal->mGridY)
		return false;
	if (mProjectileType == PROJECTILE_PRIMAL_PEA)
	{
		if (mMotionType != MOTION_STRAIGHT && mMotionType != MOTION_THREEPEATER)
			return false;
		if (mLastPortalX == thePortal->mGridX)
			return false;
	}
	else if (mPortalExitX >= 0 && std::abs(mPosX - static_cast<float>(mPortalExitX)) <= 45.0f)
		return false;

	Rect aProjectileRect = GetProjectileRect();
	const int aProjectileX = aProjectileRect.mX + aProjectileRect.mWidth / 2;
	const int aPortalX = thePortal->mGridX * 80 + 55;
	if (std::abs(aProjectileX - aPortalX) > 40)
		return false;

	if (mProjectileType == PROJECTILE_PRIMAL_PEA)
	{
		const int aSourceRow = mRow;
		const float aSourceY = mBoard->GetPosYBasedOnRow(mPosX, aSourceRow);
		mPosX += theDestinationPortal->mGridX * 80 - aProjectileX + 60;
		mRow = theDestinationPortal->mGridY;
		if (mGroundPea)
		{
			FollowPeaGround();
		}
		else
		{
			const float aDeltaY = mBoard->GetPosYBasedOnRow(mPosX, mRow) - aSourceY;
			mPosY += aDeltaY;
			mShadowY += aDeltaY;
			mX = static_cast<int>(mPosX);
			mY = static_cast<int>(mPosY + mPosZ);
		}
		mRenderOrder = Board::MakeRenderOrder(RENDER_LAYER_PROJECTILE, mRow, 0);
		mLastPortalX = theDestinationPortal->mGridX;
		mPortalExitX = theDestinationPortal->mGridX * 80 + 55;
		++mPortalTeleports;
		return true;
	}

	const float aFlightDirection = (mReturning && mVelX <= 0.0f) ? -1.0f : 1.0f;
	mPosX += theDestinationPortal->mGridX * 80 - aProjectileX + 60;
	mPosX += aFlightDirection * 18.0f;
	mRow = theDestinationPortal->mGridY;
	mX = static_cast<int>(mPosX);
	mY = static_cast<int>(mPosY);
	mShadowY = mBoard->GetPosYBasedOnRow(mPosX, mRow) + 67.0f;
	mRenderOrder = Board::MakeRenderOrder(RENDER_LAYER_PROJECTILE, mRow, 0);
	mLastPortalX = theDestinationPortal->mGridX;
	mPortalExitX = theDestinationPortal->mGridX * 80 + 55;
	mPortalCooldown = 10;
	++mPortalTeleports;
	AttachmentUpdateAndMove(mAttachmentID, mPosX, mPosY);
	return true;
}

void Projectile::UpdateBloomerang()
{
	constexpr int BloomerangMaxAge = 1200;
	++mProjectileAge;
	if (mProjectileAge > BloomerangMaxAge)
	{
		Die();
		return;
	}
	const float aPrevX = mPosX;
	if (mReturning)
	{
		const bool wasOutbound = mVelX >= 0;
		mVelX = std::max(-5.0f, mVelX - 0.65f);
		if (wasOutbound && mVelX < 0)
			if (auto* spin = FindReanimAttachment(mAttachmentID)) spin->OverrideScale(-0.65f, 0.65f);
	}
	else
		mVelX = std::clamp((mTurnX - mPosX) * 0.25f, 1.0f, 5.0f);
	mPosX = std::min(static_cast<float>(mTurnX), mPosX + mVelX);
	// Keep the launch height on both passes. Only the shadow follows the roof.
	mShadowY = mBoard->GetPosYBasedOnRow(mPosX, mRow) + 67.0f;
	if (mBoard->StageHasRoof() && mShadowY - mPosY < StraightShotGroundClearance)
	{
		Die();
		return;
	}
	mX = static_cast<int>(mPosX);
	mY = static_cast<int>(mPosY);
	AttachmentUpdateAndMove(mAttachmentID, mPosX, mPosY);
	// After the last outbound hit, coast briefly without starting a second hit pass.
	if (mReturning && mVelX >= 0) return;
	auto& hits = mReturning ? mHitSetBack : mHitSetOut;
	auto end = hits.begin() + mPassLimit;
	auto next = std::find(hits.begin(), end, ZOMBIEID_NULL);
	for (GridItem* aGridItem : mBoard->mGridItems)
	{
		if (!aGridItem || !aGridItem->IsDestructibleObstacleActive() || aGridItem->mGridY != mRow)
			continue;
		if (aGridItem->mGridX < 0 || aGridItem->mGridX >= MAX_GRID_SIZE_X)
			continue;
		if ((mGroundArmorHitCols & static_cast<uint16_t>(1u << aGridItem->mGridX)) != 0)
			continue;
		const Rect aArmorRect = mBoard->GetDestructibleGridItemRect(aGridItem);
		if (mPosX + 12 < aArmorRect.mX || mPosX - 12 > aArmorRect.mX + aArmorRect.mWidth)
			continue;
		mGroundArmorHitCols |= static_cast<uint16_t>(1u << aGridItem->mGridX);
		unsigned int aFlags = GetDamageFlags(nullptr);
		SetBit(aFlags, DAMAGE_BYPASSES_SHIELD, true);
		SetBit(aFlags, DAMAGE_AREA_OR_PIERCING, true);
		const int aDamage = mBoard->RelayProjectileDamage(mPassDamage, this, true, nullptr, false, aFlags);
		mBoard->DamageDestructibleGridItem(aGridItem, aDamage, aFlags, DamageTag::Normal, true, true);
		mApp->PlayExtensionAudio(ExtensionAudio::Slot::BloomerangHit);
	}
	for (Zombie* z : mBoard->mZombies)
	{
		if (next == end) break;
		if (z->mRow != mRow || z->mDead || (!z->IsVaseDropTarget() && z->IsDeadOrDying()) || z->mBlowingAway || z->IsTangleKelpTarget() ||
			z->mZombiePhase == PHASE_JACK_IN_THE_BOX_POPPING ||
			(!z->EffectedByDamage(mDamageRangeFlags) && !z->CanHitVaseDrop(mDamageRangeFlags))) continue;
		const auto id = mBoard->ZombieGetID(z);
		const auto box = z->GetZombieRect();
		if (mPosX + 12 < box.mX || mPosX - 12 > box.mX + box.mWidth ||
			(mApp->mRelay && mApp->mRelay->IsTransferring(id)) || std::find(hits.begin(), next, id) != next) continue;
		*next++ = id;
		// Reuse the common projectile flag setup so both the outbound and return hit
		// go through the shared damage hooks. In particular DAMAGE_PLANT_ATTACK gates
		// 终焉处刑/斩杀 (HasFinalExecution + ResolveExecuteDamage) and DAMAGE_CAN_PLANT_CRIT
		// gates 暴击率/暴伤 (TryPlantDamageCrit). Keep the bloomerang-specific pierce flags.
		unsigned int flags = GetDamageFlags(z);
		SetBit(flags, DAMAGE_BYPASSES_SHIELD, true);
		SetBit(flags, DAMAGE_AREA_OR_PIERCING, true);
		const int damage = mBoard->RelayProjectileDamage(mPassDamage, this, true, z, false, flags);
		z->TakeDamage(damage, flags, mSourcePlant, GetDirectDamageTag(), mSourceSeat, 0, 0, mStarLevelOverride, 0,
			false, mSourcePlantId, 0, false, GetDamageCritSnapshot(), this);
		mApp->PlayExtensionAudio(ExtensionAudio::Slot::BloomerangHit);
		if (ImageLib::HasExtension(ExtensionPlants::Units[ExtensionPlants::Index(SEED_BLOOMERANG)].hit))
		{
			if (auto* hit = mApp->AddReanimation(mPosX, mPosY, mRenderOrder + 1, REANIM_BLOOMERANG_HIT))
			{
				hit->mLoopType = REANIM_PLAY_ONCE_FULL_LAST_FRAME;
				hit->OverrideScale(0.5f, 0.5f);
			}
		}
	}
	const int aOriginRow = mOriginRow >= 0 ? mOriginRow : mRow;
	const bool aCrossedOrigin = mReturning && mRow == aOriginRow && aPrevX > mOriginX && mPosX <= mOriginX;
	if (!mReturning && (next == end || mPosX >= mTurnX))
	{
		mReturning = true;
		mGroundArmorHitCols = 0;
		if (mPosX >= mTurnX) mVelX = 0;
	}
	else if (mReturning && (aCrossedOrigin || mPosX < -60.0f))
		Die();
}

namespace
{
constexpr int TorchFlightTicks = 60;
}

bool Board::LaunchExplorerTorch(Zombie* zombie, int col)
{
	if (!zombie || zombie->mDead || col < 0 || col >= MAX_GRID_SIZE_X ||
		mApp->mGameScene != SCENE_PLAYING || !zombie->IsOnBoard())
		return false;
	const int row = zombie->mRow;
	auto* shot = AddProjectile(static_cast<int>(zombie->mPosX + 15), static_cast<int>(zombie->mPosY + 54 - zombie->mAltitude),
		MakeRenderOrder(RENDER_LAYER_PROJECTILE, row, 0), row, PROJECTILE_EXPLORER_TORCH);
	if (!shot) return false;
	// Use the portable lob destination and velocity fields. The plant is resolved again on landing.
	shot->mMotionType = MOTION_LOBBED;
	shot->mCobTargetX = static_cast<float>(GridToPixelX(col, row)) + LAWN_TILE_WIDTH * 0.5f;
	shot->mCobTargetRow = row;
	shot->mVelX = (shot->mCobTargetX - shot->mPosX) / TorchFlightTicks;
	shot->mVelY = (GridToPixelY(col, row) + 45.0f - shot->mPosY) / TorchFlightTicks;
	shot->mRotationSpeed = 4.0f * PI / TorchFlightTicks;
	if (auto* spin = mApp->AddReanimation(shot->mPosX, shot->mPosY, 0,
		ExtensionPlants::ExplorerAvailable() ? REANIM_EXPLORER_TORCH_PROJ : REANIM_FIRE_PEA))
	{
		spin->mLoopType = REANIM_LOOP;
		spin->mAnimRate = 30;
		AttachReanim(shot->mAttachmentID, spin, 0, 0);
	}
	return true;
}

void Projectile::UpdateExplorerTorch()
{
	if (++mProjectileAge >= TorchFlightTicks)
	{
		const int col = mBoard->PixelToGridXKeepOnBoard(mCobTargetX, 0);
		ExplorerState::ResolveImpact(*mBoard, col, mRow,
			ActiveGameConfig::Int("zombie_mechanics.explorer.throw_direct_damage", 50, 0, 100000),
			ActiveGameConfig::Int("zombie_mechanics.explorer.throw_fire_gauge_percent", 100, 0, 100) * 100);
		Die();
		return;
	}
	const float t = static_cast<float>(mProjectileAge) / TorchFlightTicks;
	mPosX += mVelX;
	mPosY += mVelY;
	mPosZ = -4.0f * 160.0f * t * (1.0f - t);
	mX = static_cast<int>(mPosX);
	mY = static_cast<int>(mPosY + mPosZ);
	mShadowY = mBoard->GetPosYBasedOnRow(mPosX, mRow) + 67.0f;
	mRotation += mRotationSpeed;
	AttachmentUpdateAndMove(mAttachmentID, mPosX, mPosY + mPosZ);
	if (auto* spin = FindReanimAttachment(mAttachmentID))
	{
		auto& matrix = spin->mOverlayMatrix;
		matrix.m00 = matrix.m11 = std::cos(mRotation);
		matrix.m10 = std::sin(mRotation);
		matrix.m01 = -matrix.m10;
	}
}

bool Board::LaunchTombRaiserBone(Zombie* zombie, int targetCol, int targetRow)
{
	const int maxRows = StageHas6Rows() ? 6 : 5;
	if (!zombie || zombie->mDead || targetCol < 0 || targetCol >= MAX_GRID_SIZE_X ||
		targetRow < 0 || targetRow >= maxRows ||
		mApp->mGameScene != SCENE_PLAYING || !zombie->IsOnBoard())
		return false;
	const auto cfg = TombRaiserSideTable::ReadConfig();
	const int flightTicks = std::max(25, cfg.boneFlightTicks);
	const int renderRow = std::max(zombie->mRow, targetRow);
	auto* shot = AddProjectile(static_cast<int>(zombie->mPosX + 22), static_cast<int>(zombie->mPosY + 48 - zombie->mAltitude),
		MakeRenderOrder(RENDER_LAYER_PROJECTILE, renderRow, 0), targetRow, PROJECTILE_TOMB_RAISER_BONE);
	if (!shot) return false;
	shot->mMotionType = MOTION_LOBBED;
	shot->mCobTargetX = static_cast<float>(GridToPixelX(targetCol, targetRow)) + LAWN_TILE_WIDTH * 0.5f;
	shot->mCobTargetRow = targetRow;
	shot->mVelX = (shot->mCobTargetX - shot->mPosX) / static_cast<float>(flightTicks);
	shot->mVelY = (static_cast<float>(GridToPixelY(targetCol, targetRow)) + 52.0f - shot->mPosY) / static_cast<float>(flightTicks);
	shot->mShadowY = shot->mPosY + 15.0f;
	shot->mRotationSpeed = 6.0f * PI / static_cast<float>(flightTicks);
	if (gReanimatorDefArray)
	{
		if (auto* spin = mApp->AddReanimation(shot->mPosX, shot->mPosY, 0,
			TombRaiserSideTable::BoneProj(ExtensionPlants::TombRaiserAvailable())))
		{
			spin->mLoopType = REANIM_LOOP;
			spin->mAnimRate = 30.0f;
			AttachReanim(shot->mAttachmentID, spin, 0, 0);
		}
	}
	if (mApp && mApp->mSoundSystem) mApp->PlayFoley(FoleyType::FOLEY_THROW);
	return true;
}

void Projectile::UpdateTombRaiserBone()
{
	const int flightTicks = std::max(25, TombRaiserSideTable::ReadConfig().boneFlightTicks);
	if (++mProjectileAge >= flightTicks)
	{
		const int maxRows = mBoard->StageHas6Rows() ? 6 : 5;
		const int col = mBoard->PixelToGridXKeepOnBoard(mCobTargetX, 0);
		const int row = (mCobTargetRow >= 0 && mCobTargetRow < maxRows) ? mCobTargetRow : mRow;
		TombRaiserSideTable::ResolveBoneImpact(*mBoard, col, row);
		Die();
		return;
	}
	const float t = static_cast<float>(mProjectileAge) / static_cast<float>(flightTicks);
	mPosX += mVelX;
	mPosY += mVelY;
	mPosZ = -4.0f * 145.0f * t * (1.0f - t);
	mX = static_cast<int>(mPosX);
	mY = static_cast<int>(mPosY + mPosZ);
	mShadowY = mPosY + 15.0f;
	mRotation += mRotationSpeed;
	AttachmentUpdateAndMove(mAttachmentID, mPosX, mPosY + mPosZ);
	if (auto* spin = FindReanimAttachment(mAttachmentID))
	{
		auto& matrix = spin->mOverlayMatrix;
		matrix.m00 = matrix.m11 = std::cos(mRotation);
		matrix.m10 = std::sin(mRotation);
		matrix.m01 = -matrix.m10;
	}
}

void Projectile::Update()
{
	LawnApp::CoopOperatorScope coopScope(*mApp, mCoopOperator);
	LawnApp::PlantOwnerScope aScope(*mApp, mSourceSeat);
	if (mApp->mGameScene != GameScenes::SCENE_PLAYING && !mBoard->mCutScene->ShouldRunUpsellBoard())
	{
		if (!IsSporeWave())
			++mProjectileAge;
		return;
	}

	if (mPortalCooldown > 0)
		--mPortalCooldown;
	if (mProjectileType == PROJECTILE_EXPLORER_TORCH)
	{
		UpdateExplorerTorch();
		return;
	}
	if (mProjectileType == PROJECTILE_TOMB_RAISER_BONE)
	{
		UpdateTombRaiserBone();
		return;
	}
	if (mProjectileType == PROJECTILE_BLOOMERANG)
	{
		UpdateBloomerang();
		return;
	}
	// Waves advance once per simulation tick regardless of projectile speed.
	if (IsSporeWave())
	{
		UpdateSporeWave();
		return;
	}

	// Advance the original trajectory in full steps so collision checks and landing times stay aligned.
	const int aSpeed = mSourcePlant != SEED_NONE ?
		mApp->GetRelayPerks().ProjectileSpeedBasisPoints(mSourceStatsCaptured ? mSourceChosenBonus : mBoard->ChosenPlantBonusPercent(mSourcePlant)) : 10000;
	mFlightStepRemainder += aSpeed;
	const int aSteps = mFlightStepRemainder / 10000;
	mFlightStepRemainder %= 10000;
	for (int i = 0; i < aSteps && !mDead; ++i)
		UpdateFlightStep();
	AttachmentUpdateAndMove(mAttachmentID, mPosX, mPosY + mPosZ);
}

void Projectile::ApplyFriendlyIceBoost()
{
	if (mFamilyDamagePercent > 0 || mIceLaneBoosted || IsIceLance() || mIsRicochet ||
		(mMotionType != MOTION_STRAIGHT && mMotionType != MOTION_PUFF) ||
		mProjectileType == PROJECTILE_ZOMBIE_PEA || mProjectileType == PROJECTILE_BASKETBALL ||
		!mBoard->HasFriendlyIceAt(mRow, mPosX))
		return;

	mIceLaneBoosted = true;
	if (!mSourceStatsCaptured)
		CaptureSourceStats();
	if (mSourceStatsCaptured && mDamageCrit.multiplier > 1.0)
	{
		const double aBonus = RelayPerkNumber("snow-pea-frost-rail", "trailCritPercent", 15, 0, 100) / 100.0;
		mDamageCrit = PlantDamageCritSnapshot::Resolve(mDamageCrit.chance + aBonus, mDamageCrit.multiplier, mDamageCrit.fixedRoll);
		if (mGroundPea)
			RefreshPeaBarrage();
		else
			ConfigurePeaBarrage();
	}
}

void Projectile::DetonateIceLance(Zombie* thePrimary, double theDamageMultiplier)
{
	const Rect aPrimaryBounds = thePrimary->GetZombieRect();
	const float aHitX = std::clamp(mPosX + 46.0f, static_cast<float>(aPrimaryBounds.mX),
		static_cast<float>(aPrimaryBounds.mX + aPrimaryBounds.mWidth));
	mBoard->AddIceBlast(aHitX, mPosY + 20.0f, mRow);
	mApp->PlayFoley(FOLEY_SNOW_PEA_SPARKLES);

	const unsigned int aBlastFlags = GetDamageFlags(thePrimary) | (1U << DAMAGE_BYPASSES_SHIELD) |
		(1U << DAMAGE_AREA_OR_PIERCING);
	std::vector<ZombieID> aTargets;
	for (Zombie* aTarget : mBoard->mZombies)
	{
		if (aTarget->mDead || aTarget->mRow != mRow || aTarget->mZombiePhase == PHASE_JACK_IN_THE_BOX_POPPING ||
			!(aTarget->EffectedByDamage(mDamageRangeFlags) || aTarget->CanHitVaseDrop(mDamageRangeFlags)))
			continue;
		const Rect aBounds = aTarget->GetZombieRect();
		if (aBounds.mX <= aHitX + IceLanceBlastRadius && aBounds.mX + aBounds.mWidth >= aHitX - IceLanceBlastRadius)
			aTargets.push_back(mBoard->ZombieGetID(aTarget));
	}
	for (const auto anId : aTargets)
	{
		auto* aTarget = mBoard->ZombieTryToGet(anId);
		if (!aTarget || aTarget->mDead)
			continue;
		const bool aPrimary = aTarget == thePrimary;
		const unsigned int aFlags = aPrimary && HitsDoorFromFront(*aTarget)
			? aBlastFlags & ~(1U << DAMAGE_BYPASSES_SHIELD) : aBlastFlags;
		const int aLanceDamage = RelayPerkNumber("snow-pea-frost-rail", "lanceDamage", 60, 0, 100000);
		const int aDamage = aTarget->IsVaseDropTarget()
			? AttributeResolution::ApplyIndependentMultiplier(aLanceDamage, theDamageMultiplier * mBoard->SunflowerTrophyDamageMultiplier())
			: AttributeResolution::ApplyIndependentMultiplier(
				mBoard->RelayProjectileDamage(aLanceDamage, this, aPrimary, aTarget, false, aFlags), theDamageMultiplier);
		aTarget->TakeDamage(aDamage, aFlags, mSourcePlant, DamageTag::Normal, mSourceSeat, 0,
			aPrimary ? 35 : 25, mStarLevelOverride, 0, false, mSourcePlantId, 0, false, GetDamageCritSnapshot(), this);
	}
	mBoard->RecordProjectileBurstHit(this, thePrimary);
}

bool Projectile::CanHitSporeTarget(Zombie& theZombie, float theRadius) const
{
	return !theZombie.IsDeadOrDying() && theZombie.mZombiePhase != PHASE_JACK_IN_THE_BOX_POPPING &&
		theZombie.EffectedByDamage(static_cast<unsigned int>(mDamageRangeFlags)) &&
		GetCircleRectOverlap(mX, mY, theRadius, theZombie.GetZombieRect()) &&
		!(mApp->mRelay && mApp->mRelay->IsTransferring(mBoard->ZombieGetID(&theZombie)));
}

void Projectile::InitSporeWave(int theBaseDamage)
{
	constexpr auto id = "family-mushroom-spore-burst";
	mSporeWaveBaseDamage = theBaseDamage;
	mSporeRadius = RelayPerkNumber(id, "radiusPx", 170, 1, 1000);
	mSporeDuration = RelayPerkNumber(id, "durationTicks", 15, 1, 600);
	int targets = 0;
	for (Zombie* zombie : mBoard->mZombies)
		if (CanHitSporeTarget(*zombie, static_cast<float>(mSporeRadius)) && ++targets == 3)
			break; // All larger populations use the same tier.
	mSporeConvergence = targets <= 1 ? RelayPerkNumber(id, "soloMultiplier", 4, 1, 100) :
		targets == 2 ? RelayPerkNumber(id, "pairMultiplier", 2, 1, 100) :
		RelayPerkNumber(id, "crowdMultiplier", 1, 1, 100);
}

float Projectile::SporeWaveRadius() const
{
	return static_cast<float>(mSporeRadius) * std::min(mProjectileAge, mSporeDuration) / mSporeDuration;
}

std::pair<float, float> Projectile::SporeWaveSpritePosition(int theIndex) const
{
	const float anAngle = 2.0f * PI * theIndex / SporeWaveSpriteCount;
	const float aRadius = SporeWaveRadius();
	return {mPosX + std::cos(anAngle) * aRadius - 10.0f, mPosY + std::sin(anAngle) * aRadius - 10.0f};
}

void Projectile::UpdateSporeWave()
{
	// Leave the final radius visible for the frame that resolved it.
	if (mProjectileAge >= mSporeDuration)
	{
		Die();
		return;
	}
	++mProjectileAge;
	const float aRadius = SporeWaveRadius();
	if (!mWaveHits)
		mWaveHits.emplace();

	const auto aFlags = mFamilyElement.DamageFlags((1U << DAMAGE_BYPASSES_SHIELD) |
		(1U << DAMAGE_PLANT_ATTACK) | (1U << DAMAGE_AREA_OR_PIERCING));
	for (const ZombieID anId : mBoard->SnapshotZombieIds())
	{
		Zombie* aZombie = mBoard->ZombieTryToGet(anId);
		if (!aZombie || mWaveHits->contains(anId) || !CanHitSporeTarget(*aZombie, aRadius))
			continue;
		mWaveHits->emplace(anId, 1);
		aZombie->TakeDamage(mBoard->RelayProjectileDamage(mSporeWaveBaseDamage, this, true, aZombie, false, aFlags),
			aFlags, mSourcePlant, mFamilyElement.Tag(), mSourceSeat, 0,
			mFamilyElement.type == ElementType::Ice ? mFamilyElement.buildupPercent : 0,
			mStarLevelOverride, mFamilyElement.buildupPercent, false, mSourcePlantId, 0, true, GetDamageCritSnapshot(), this);
	}
}

void Projectile::UpdateFlightStep()
{
	++mProjectileAge;
	if (IsReflected())
	{
		UpdateReflected();
		return;
	}
	// Older saves omitted the flame attachment on ground fireballs.
	if (mProjectileType == PROJECTILE_FIREBALL && mGroundPea && mAttachmentID == AttachmentID::ATTACHMENTID_NULL)
		AttachFirePeaAnimation();
	// Early barrage saves recorded the chance but didn't store the roll.
	if (mGroundPea && mDamageCrit.fixedRoll == PlantDamageCritSnapshot::UnsetRoll)
		RefreshPeaBarrage();
	ApplyFriendlyIceBoost();
	if (IsIceLance() && mProjectileAge % 4 == 0)
		mApp->AddPvzpParticle(mPosX + 10.0f, mPosY + 20.0f, mRenderOrder, PARTICLE_SNOWPEA_PUFF);
	int aTime = 20;
	if (mProjectileType == PROJECTILE_PRIMAL_PEA || mProjectileType == ProjectileType::PROJECTILE_PEA ||
		mProjectileType == ProjectileType::PROJECTILE_SNOWPEA ||
		mProjectileType == ProjectileType::PROJECTILE_CABBAGE ||
		mProjectileType == ProjectileType::PROJECTILE_MELON ||
		mProjectileType == ProjectileType::PROJECTILE_WINTERMELON ||
		mProjectileType == ProjectileType::PROJECTILE_KERNEL ||
		mProjectileType == ProjectileType::PROJECTILE_BUTTER ||
		mProjectileType == ProjectileType::PROJECTILE_COBBIG ||
		mProjectileType == ProjectileType::PROJECTILE_ZOMBIE_PEA ||
		mProjectileType == ProjectileType::PROJECTILE_SPIKE)
	{
		aTime = 0;
	}
	if (mProjectileAge > aTime)
	{
		mRenderOrder = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_PROJECTILE, mRow, 0);
	}

	if (mClickBackoffCounter > 0)
	{
		mClickBackoffCounter--;
	}
	mRotation += mRotationSpeed;

	UpdateMotion();
}

Image* Projectile::RockImage(int variant)
{
	static const std::string paths[] = {
		"ext_plants/primalpeashooter/rock.png", "ext_plants/primalpeashooter/spike.png",
		"ext_plants/primalpeashooter/trail.png", "ext_plants/primalpeashooter/chip.png"
	};
	if (auto* image = ImageLib::ExtensionImage(paths[variant])) return image;
	return IMAGE_PROJECTILEPEA;
}

float Projectile::PeaDrawScale() const
{
	const float aBigScale = mProjectileType == PROJECTILE_FIREBALL ? 1.4f : 1.45f;
	return (mIsBigPea ? aBigScale : 1.0f) * (IsBarragePea() ? 2.5f : 1.0f);
}

Image* Projectile::GetDrawAppearance(float& theScale, Color& theTint) const
{
	if (mProjectileType == PROJECTILE_PRIMAL_PEA)
	{
		auto* image = RockImage(RockVariant());
		theScale = (IsBarragePea() ? 90.0f : mSpikedRock ? 41.0f : 30.0f) / image->GetCelWidth();
		theTint = FamilyElementTint();
		return image;
	}
	Image* aImage = nullptr;
	float aScale = 1.0f;
	switch (mProjectileType)
	{
	case ProjectileType::PROJECTILE_COBBIG:
		aImage = IMAGE_REANIM_COBCANNON_COB;
		aScale = IsCobCannonArtillery() ? 0.9f : 0.72f;
		break;
	case ProjectileType::PROJECTILE_PEA:
	case ProjectileType::PROJECTILE_ZOMBIE_PEA:
		aImage = IMAGE_PROJECTILEPEA;
		break;
	case ProjectileType::PROJECTILE_SNOWPEA:
		aImage = IMAGE_PROJECTILESNOWPEA;
		break;
	case ProjectileType::PROJECTILE_FIREBALL:
		// REANIM_FIRE_PEA includes both the rotating core and flame.
		break;
	case ProjectileType::PROJECTILE_SPIKE:
		aImage = IMAGE_PROJECTILECACTUS;
		break;
	case ProjectileType::PROJECTILE_MAGNET_SCRAP:
		aImage = IMAGE_REANIM_ZOMBIE_BUCKET3;
		aScale = 0.5f;
		break;
	case ProjectileType::PROJECTILE_STAR:
		aImage = IMAGE_PROJECTILE_STAR;
		if (mIsGoldStar)
			aScale *= 1.45f;
		break;
	case ProjectileType::PROJECTILE_PUFF:
		aImage = IMAGE_PUFFSHROOM_PUFF1;
		aScale = PvzpAnimateCurveFloat(0, 30, mProjectileAge, 0.3f, 1.0f, PvzpCurves::CURVE_LINEAR);
		if (mIsTidalSpore)
			aScale *= 1.25f;
		break;
	case ProjectileType::PROJECTILE_BASKETBALL:
		aImage = IMAGE_REANIM_ZOMBIE_CATAPULT_BASKETBALL;
		aScale = 1.1f;
		break;
	case ProjectileType::PROJECTILE_CABBAGE:
		aImage = IMAGE_REANIM_CABBAGEPULT_CABBAGE;
		aScale = 1.0f;
		break;
	case ProjectileType::PROJECTILE_KERNEL:
		aImage = IMAGE_REANIM_CORNPULT_KERNAL;
		aScale = 0.95f;
		break;
	case ProjectileType::PROJECTILE_BUTTER:
		aImage = IMAGE_REANIM_CORNPULT_BUTTER;
		aScale = 0.8f;
		break;
	case ProjectileType::PROJECTILE_MELON:
		aImage = IMAGE_REANIM_MELONPULT_MELON;
		aScale = 1.0f;
		break;
	case ProjectileType::PROJECTILE_WINTERMELON:
		aImage = IMAGE_REANIM_WINTERMELON_PROJECTILE;
		aScale = 1.0f;
		break;
	default:
		PVZP_ASSERT(false);
		break;
	}

	if (aImage)
		aScale *= PeaDrawScale();
	if (mIsSniper && aImage)
	{
		aScale *= 1.25f;
	}
	if (mIsGiantMelon)
		aScale *= MelonPultStars::GiantDrawScale;

	if (IsFamilyMeteor())
		aScale *= 0.55f;
	if (IsSporeWave())
		aScale = 0.48f;
	theScale = aScale;
	theTint = mIsGoldStar ? Color(255, 229, 112) : FamilyElementTint();
	if (IsReflected())
	{
		switch (mReflectedKind)
		{
		case ReflectedProjectileKind::Cold: theTint = Color(165, 198, 255); break;
		case ReflectedProjectileKind::Fire: theTint = Color(255, 137, 64); break;
		case ReflectedProjectileKind::Poison: theTint = Color(195, 125, 255); break;
		case ReflectedProjectileKind::Shock: theTint = Color(239, 175, 255); break;
		default: theTint = Color(255, 125, 165); break;
		}
	}
	return aImage;
}

void Projectile::DrawIceLance(Graphics* g)
{
	Graphics aLance(*g);
	aLance.SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
	for (int i = 3; i >= 0; --i)
	{
		const int x = -4 - 10 * i;
		const int aWidth = 5 - i;
		const Point aTail[] = {{x - 18, 20}, {x, 20 - aWidth}, {x + 11, 20}, {x, 20 + aWidth}};
		aLance.SetColor(Color(90, 220, 255, 105 - 24 * i));
		aLance.PolyFill(aTail, 4, true);
	}
	const Point aGlow[] = {{-10, 7}, {9, 11}, {22, 7}, {50, 20}, {22, 33}, {-10, 33}, {-4, 20}};
	const Point anOutline[] = {{-6, 11}, {9, 14}, {22, 11}, {46, 20}, {22, 29}, {-6, 29}, {0, 20}};
	const Point aFace[] = {{-2, 14}, {10, 16}, {22, 13}, {42, 20}, {22, 27}, {-2, 26}, {3, 20}};
	const Point aCore[] = {{6, 20}, {19, 16}, {39, 20}, {19, 24}};
	aLance.SetColor(Color(90, 220, 255, 70));
	aLance.PolyFill(aGlow, 7);
	aLance.SetDrawMode(Graphics::DRAWMODE_NORMAL);
	aLance.SetColor(Color(30, 110, 185, 255));
	aLance.PolyFill(anOutline, 7);
	aLance.SetColor(Color(125, 230, 255, 235));
	aLance.PolyFill(aFace, 7);
	aLance.SetColor(Color(240, 252, 255, 240));
	aLance.PolyFill(aCore, 4, true);
	aLance.DrawLineAA(8, 18, 37, 19);
}

void Projectile::Draw(Graphics* g, int& thePeaSpritesLeft)
{
	if (mProjectileType == PROJECTILE_BLOOMERANG || mProjectileType == PROJECTILE_EXPLORER_TORCH || mProjectileType == PROJECTILE_TOMB_RAISER_BONE)
	{
		Graphics frame(*g);
		MakeParentGraphicsFrame(&frame);
		AttachmentDraw(mAttachmentID, &frame, false);
		return;
	}
	if (mGroundPea && !IsIceLance() && thePeaSpritesLeft > 0)
	{
		Graphics aTrail(*g);
		aTrail.SetColorizeImages(true);
		Color aColor = GroundPeaColor();
		auto* anImage = mProjectileType == PROJECTILE_SNOWPEA ? IMAGE_PROJECTILESNOWPEA : IMAGE_PROJECTILEPEA;
		const int aTrailCount = std::min(GroundPeaTrailCount(), thePeaSpritesLeft);
		for (int i = aTrailCount - 1; i >= 0; --i)
		{
			const auto [x, y] = GroundPeaTrailPosition(i);
			aColor.mAlpha = (IsBarragePea() ? 174 : 106) - i * 27;
			aTrail.SetColor(aColor);
			const float aScale = GroundPeaTrailScale(i);
			const float aCenterX = (1.0f - aScale) * anImage->GetCelWidth() * 0.5f;
			const float aCenterY = (1.0f - aScale) * anImage->GetCelHeight() * 0.5f;
			PvzpDrawImageCelScaledF(&aTrail, anImage, x - mX + aCenterX, y - mY + aCenterY, 0, 0, aScale, aScale);
		}
		thePeaSpritesLeft -= aTrailCount;
	}
	if (IsIceLance())
	{
		DrawIceLance(g);
		return;
	}
	{
		const bool aReduced = mApp && mApp->mClientSettings.mReduceHighWaveEffects;
		const float aVelX = mVelX;
		const float aVelY = mVelY + mVelZ;
		if (mProjectileType == ProjectileType::PROJECTILE_FIREBALL)
		{
			const bool aLarge = mIsBigPea || IsBarragePea();
			WeatherVfx::DrawProjectileTrail(g,
				mIsBlueFire ? WeatherVfx::ProjectileTrailKind::BlueFire : WeatherVfx::ProjectileTrailKind::Fire,
				mPosX - static_cast<float>(mX) + 18.0f,
				mPosY + mPosZ - static_cast<float>(mY) + 14.0f,
				aVelX, aVelY,
				aLarge ? 56.0f : 44.0f, aLarge ? 16.0f : 12.5f, 1.0f, aReduced);
		}
		else if (mProjectileType == ProjectileType::PROJECTILE_SNOWPEA)
		{
			const bool aLarge = mIsBigPea || IsBarragePea();
			WeatherVfx::DrawProjectileTrail(g,
				WeatherVfx::ProjectileTrailKind::Frost,
				mPosX - static_cast<float>(mX) + 12.0f,
				mPosY + mPosZ - static_cast<float>(mY) + 12.0f,
				aVelX, aVelY,
				aLarge ? 46.0f : 36.0f, aLarge ? 13.0f : 10.0f, 1.0f, aReduced);
		}
		else if (mProjectileType == ProjectileType::PROJECTILE_WINTERMELON)
		{
			WeatherVfx::DrawProjectileTrail(g,
				WeatherVfx::ProjectileTrailKind::Frost,
				mPosX - static_cast<float>(mX) + 20.0f,
				mPosY + mPosZ - static_cast<float>(mY) + 20.0f,
				aVelX, aVelY,
				mIsGiantMelon ? 62.0f : 48.0f, mIsGiantMelon ? 19.0f : 14.5f, 1.0f, aReduced);
		}
	}
	const ProjectileDefinition& aProjectileDef = GetProjectileDef();
	float aScale;
	Color aTint;
	Image* aImage = GetDrawAppearance(aScale, aTint);
	if (mProjectileType == PROJECTILE_PRIMAL_PEA)
	{
		SexyTransform2D transform;
		PvzpScaleRotateTransformMatrix(transform, mPosX + mBoard->mX + (IsBarragePea() ? 0 : 20),
			mPosY + mPosZ + mBoard->mY + 20, mRotation, aScale, aScale);
		PvzpBltMatrix(g, aImage, transform, g->mClipRect, aTint, g->mDrawMode,
			Rect(0, 0, aImage->GetCelWidth(), aImage->GetCelHeight()));
		return;
	}
	if (aImage)
	{
		PVZP_ASSERT(aProjectileDef.mImageRow < aImage->mNumRows);
		PVZP_ASSERT(mFrame < aImage->mNumCols);

		int aCelWidth = aImage->GetCelWidth();
		int aCelHeight = aImage->GetCelHeight();
		Rect aSrcRect(aCelWidth * mFrame, aCelHeight * aProjectileDef.mImageRow, aCelWidth, aCelHeight);
		if (IsSporeWave())
		{
			for (int i = 0; i < SporeWaveSpriteCount; ++i)
			{
				const auto [aX, aY] = SporeWaveSpritePosition(i);
				SexyTransform2D aTransform;
				PvzpScaleRotateTransformMatrix(aTransform, aX + aCelWidth * 0.5f + mBoard->mX,
					aY + aCelHeight * 0.5f + mBoard->mY, 0.0f, aScale, aScale);
				PvzpBltMatrix(g, aImage, aTransform, g->mClipRect, aTint, g->mDrawMode, aSrcRect);
			}
		}
		else if (!IsReflected() && FloatApproxEqual(mRotation, 0.0f) && FloatApproxEqual(aScale, 1.0f))
		{
			Rect aDestRect(0, 0, aCelWidth, aCelHeight);
			const bool aMirror = mMotionType == ProjectileMotion::MOTION_BEE_BACKWARDS;
			if (!mGroundPea && mFamilyElement.type == ElementType::None)
				g->DrawImageMirror(aImage, aDestRect, aSrcRect, aMirror);
			else
			{
				Graphics aTintedGraphics(*g);
				aTintedGraphics.SetColor(aTint);
				aTintedGraphics.SetColorizeImages(true);
				aTintedGraphics.DrawImageMirror(aImage, aDestRect, aSrcRect, aMirror);
			}
		}
		else
		{
			float aOffsetX = mPosX + aCelWidth * 0.5f;
			float aOffsetY = mPosZ + mPosY + aCelHeight * 0.5f;
			SexyTransform2D aTransform;
			const float aScaleX = IsReflected() && mVelX < 0.0f ? -aScale : aScale;
			PvzpScaleRotateTransformMatrix(aTransform, aOffsetX + mBoard->mX, aOffsetY + mBoard->mY, mRotation, aScaleX, aScale);
			PvzpBltMatrix(g, aImage, aTransform, g->mClipRect, aTint, g->mDrawMode, aSrcRect);
		}
	}

	if (IsBarragePea() && mProjectileType != PROJECTILE_FIREBALL && thePeaSpritesLeft > 0)
	{
		--thePeaSpritesLeft;
		Graphics aCore(*g);
		aCore.SetColorizeImages(true);
		aCore.SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
		aCore.SetColor(Color(255, 255, 255, 180));
		constexpr float aCoreScale = 0.56f;
		auto* aCoreImage = mProjectileType == PROJECTILE_SNOWPEA ? IMAGE_PROJECTILESNOWPEA : IMAGE_PROJECTILEPEA;
		const float aCenterX = (1.0f - aCoreScale) * aCoreImage->GetCelWidth() * 0.5f;
		const float aCenterY = (1.0f - aCoreScale) * aCoreImage->GetCelHeight() * 0.5f;
		PvzpDrawImageCelScaledF(&aCore, aCoreImage, aCenterX, aCenterY, 0, 0, aCoreScale, aCoreScale);
	}

	if (mAttachmentID != AttachmentID::ATTACHMENTID_NULL)
	{
		Graphics theParticleGraphics(*g);
		MakeParentGraphicsFrame(&theParticleGraphics);
		AttachmentDraw(mAttachmentID, &theParticleGraphics, false);
	}
}

void Projectile::DrawShadow(Graphics* g)
{
	int aCelCol = 0;
	float aOffsetX = mPosX - mX;
	float aOffsetY = mPosY - mY;

	int aGridX = mBoard->PixelToGridXKeepOnBoard(mX, mY);
	bool isHighGround = false;
	if (mBoard->mGridSquareType[aGridX][mRow] == GridSquareType::GRIDSQUARE_HIGH_GROUND)
	{
		isHighGround = true;
	}
	if (mOnHighGround && !isHighGround)
	{
		aOffsetY += HIGH_GROUND_HEIGHT;
	}
	else if (!mOnHighGround && isHighGround)
	{
		aOffsetY -= HIGH_GROUND_HEIGHT;
	}

	if (mBoard->StageIsNight())
	{
		aCelCol = 1;
	}

	DrawShadow(g, mProjectileType, mMotionType == MOTION_LOBBED, IsCobCannonArtillery(),
		aOffsetX, mShadowY - mPosY + aOffsetY, mPosZ, aCelCol);
}

void Projectile::DrawShadow(Graphics* g, ProjectileType type, bool lobbed, bool artillery,
	float aOffsetX, float aOffsetY, float z, int aCelCol)
{
	float aScale = 1.0f;
	float aStretch = 1.0f;
	switch (type)
	{
	case ProjectileType::PROJECTILE_PEA:
	case ProjectileType::PROJECTILE_ZOMBIE_PEA:
		aOffsetX += 3.0f;
		break;

	case ProjectileType::PROJECTILE_SNOWPEA:
		aOffsetX += -1.0f;
		aScale = 1.3f;
		break;

	case ProjectileType::PROJECTILE_STAR:
		aOffsetX += 7.0f;
		break;

	case ProjectileType::PROJECTILE_CABBAGE:
	case ProjectileType::PROJECTILE_KERNEL:
	case ProjectileType::PROJECTILE_BUTTER:
	case ProjectileType::PROJECTILE_MELON:
	case ProjectileType::PROJECTILE_WINTERMELON:
		aOffsetX += 3.0f;
		aOffsetY += 10.0f;
		aScale = 1.6f;
		break;

	case ProjectileType::PROJECTILE_PUFF:
		return;

	case ProjectileType::PROJECTILE_COBBIG:
		aScale = 1.0f;
		if (artillery)
		{
			aStretch = 3.0f;
			aOffsetX += 57.0f;
		}
		else
		{
			aStretch = 1.6f;
			aOffsetX += 10.0f;
		}
		break;

	case ProjectileType::PROJECTILE_FIREBALL:
		aScale = 1.4f;
		break;
	default:
		break;
	}

	if (lobbed)
	{
		float aHeight = std::clamp(-z, 0.0f, 200.0f);
		aScale *= 200.0f / (aHeight + 200.0f);
	}

	PvzpDrawImageCelScaledF(g, IMAGE_PEA_SHADOWS, aOffsetX, aOffsetY, aCelCol, 0, aScale * aStretch, aScale);
}

void Projectile::Die()
{
	if (mBoard)
		MeteorShowerSideTable::EraseProjectile(mBoard, static_cast<uint32_t>(mBoard->mProjectiles.DataArrayGetID(this)));
	mDead = true;
	mHexTraitFlags = 0;
	mIceLaneBoosted = false;
	mPuffBoostedSteps = 0;

	if (mProjectileType == ProjectileType::PROJECTILE_PUFF || mProjectileType == ProjectileType::PROJECTILE_SNOWPEA)
	{
		AttachmentCrossFade(mAttachmentID, "FadeOut");
		AttachmentDetach(mAttachmentID);
	}
	else
	{
		AttachmentDie(mAttachmentID);
	}
}

Rect Projectile::GetProjectileRect()
{
	if (IsFamilyMeteor())
		return Rect(mX, mY, 36, 36);
	if (IsIceLance())
		return Rect(static_cast<int>(mPosX) - 6, static_cast<int>(mPosY) + 11, 52, 18);
	if (mProjectileType == PROJECTILE_PRIMAL_PEA || mProjectileType == ProjectileType::PROJECTILE_PEA ||
		mProjectileType == ProjectileType::PROJECTILE_SNOWPEA ||
		mProjectileType == ProjectileType::PROJECTILE_ZOMBIE_PEA)
	{
		return Rect(mX - 15, mY, mWidth + 15, mHeight);
	}
	else if (IsCobCannonArtillery())
	{
		return Rect(mX + mWidth / 2 - 115, mY + mHeight / 2 - 115, 230, 230);
	}
	else if (mProjectileType == ProjectileType::PROJECTILE_COBBIG)
	{
		return Rect(mX, mY, 40, 40);
	}
	else if (mProjectileType == ProjectileType::PROJECTILE_MELON || mProjectileType == ProjectileType::PROJECTILE_WINTERMELON)
	{
		return Rect(mX + 20, mY, 60, mHeight);
	}
	else if (mProjectileType == ProjectileType::PROJECTILE_FIREBALL)
	{
		return Rect(mX, mY, mWidth - 10, mHeight);
	}
	else if (mProjectileType == ProjectileType::PROJECTILE_SPIKE)
	{
		return Rect(mX - 25, mY, mWidth + 25, mHeight);
	}
	else
	{
		return Rect(mX, mY, mWidth, mHeight);
	}
}

bool Projectile::ConvertToFireball(int theGridX, int theTorchwoodDirectPercent, bool theBlueFire)
{
	if (!CanPassTorchwood() || mHitTorchwoodGridX == theGridX)
		return false;

	const bool anIcePea = mProjectileType == PROJECTILE_SNOWPEA &&
		(mFamilyElement.type == ElementType::None || mFamilyElement.type == ElementType::Ice);
	mFamilyElement = {};
	if (mProjectileType == PROJECTILE_SNOWPEA)
		AttachmentDie(mAttachmentID);
	mHexTraitFlags &= ~PROJ_TRAIT_SHIELD_BREAK_FREEZE;
	mHitTorchwoodGridX = theGridX;
	if (anIcePea)
	{
		mProjectileType = PROJECTILE_PEA;
		mApp->AddPvzpParticle(mPosX, mPosY, mRenderOrder, PARTICLE_SNOWPEA_PUFF);
		return false; // Thawing does not consume a blue-fire charge.
	}

	if (mProjectileType == PROJECTILE_PRIMAL_PEA) mRotation = mRotationSpeed = 0.0f;
	mProjectileType = ProjectileType::PROJECTILE_FIREBALL;
	mTorchwoodDirectPercent = theTorchwoodDirectPercent;
	mIsBlueFire = theBlueFire;
	mApp->PlayFoley(FoleyType::FOLEY_FIREPEA);
	AttachFirePeaAnimation();
	return true;
}

void Projectile::AttachFirePeaAnimation()
{
	const bool aBackwards = mMotionType == MOTION_BACKWARDS || (mMotionType == MOTION_STAR && mVelX < 0.0f);
	const float aScale = PeaDrawScale();
	const float aScaleX = aBackwards ? -aScale : aScale;
	// Preserve the original airborne offsets. FirePea.reanim rotates a 38px core
	// around (20.8 + 19, 19.9 + 19). Its opaque radius is about 11px.
	float aOffsetX = aBackwards ? 55.0f : mIsBigPea ? -35.0f : -25.0f;
	float aOffsetY = !aBackwards && mIsBigPea ? -35.0f : -25.0f;
	if (IsBarragePea())
	{
		aOffsetX = GetProjectileRect().mWidth * 0.5f - FirePeaPivotX * aScaleX;
		aOffsetY = PeaGroundOffset - (FirePeaPivotY + 11.0f) * aScale;
	}

	// A fireball owns one reanimation. Retarget it in place on a late crit
	// so AttachmentUpdateAndMove keeps the same phase, color and offset.
	Reanimation* aFire = FindReanimAttachment(mAttachmentID);
	if (aFire)
	{
		auto* aEffect = FindFirstAttachment(mAttachmentID);
		aEffect->mOffset.m02 = aOffsetX;
		aEffect->mOffset.m12 = aOffsetY;
	}
	else
	{
		aFire = mApp->AddReanimation(0.0f, 0.0f, 0, REANIM_FIRE_PEA);
		if (!aFire || !AttachReanim(mAttachmentID, aFire, aOffsetX, aOffsetY))
			return;
		aFire->mLoopType = REANIM_LOOP;
		aFire->mAnimRate = RandRangeFloat(50.0f, 80.0f);
		if (mIsBlueFire)
		{
			aFire->mColorOverride = Color(70, 155, 255);
			aFire->mEnableExtraAdditiveDraw = true;
			aFire->mExtraAdditiveColor = Color(60, 125, 255);
		}
		else if (mFamilyElement.type != ElementType::None)
			aFire->mColorOverride = FamilyElementTint();
	}
	aFire->OverrideScale(aScaleX, aScale);
	aFire->SetPosition(mPosX + aOffsetX, mPosY + mPosZ + aOffsetY);
}

const ProjectileDefinition& Projectile::GetProjectileDef() const
{
	const ProjectileDefinition& aProjectileDef = gProjectileDefinition[mProjectileType];
	PVZP_ASSERT(aProjectileDef.mProjectileType == mProjectileType);

	return aProjectileDef;
}
