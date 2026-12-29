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

#include "Board.h"
#include "Cutscene.h"
#include "LawnMower.h"
#include "../LawnApp.h"
#include "System/ReanimationLawn.h"
#include "System/RelayClient.h"
#include "../PvzpLib/PvzpFoley.h"
#include "../PvzpLib/Reanimator.h"

void LawnMower::LawnMowerInitialize(int theRow)
{
	mApp = (LawnApp*)gSexyAppBase;
	mRow = theRow;
	mPosX = -160.0f;
	mBoard = mApp->mBoard;
	mRenderOrder = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_LAWN_MOWER, theRow, 0);
	mPosY = mBoard->GetPosYBasedOnRow(mPosX + 40.0f, theRow) + 23.0f;
	mDead = false;
	mMowerState = LawnMowerState::MOWER_READY;
	mVisible = true;
	mChompCounter = 0;
	mRollingInCounter = 0;
	mSquishedCounter = 0;
	mLastPortalX = -1;
	mAltitude = 0.0f;
	mMowerHeight = MOWER_HEIGHT_LAND;

	ReanimationType aReanimType;
	if (mBoard->StageHasRoof())
	{
		mMowerType = LawnMowerType::LAWNMOWER_ROOF;
		aReanimType = ReanimationType::REANIM_ROOF_CLEANER;
	}
	else if (mBoard->IsPoolSquare(0, mRow) &&
		(mBoard->mHasWaterwayMap || mApp->UsesRelayCombatRules() || mApp->IsCustomMinigame() ||
			mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_POOL_CLEANER]))
	{
		mMowerType = LawnMowerType::LAWNMOWER_POOL;
		aReanimType = ReanimationType::REANIM_POOL_CLEANER;
	}
	else
	{
		mMowerType = LawnMowerType::LAWNMOWER_LAWN;
		aReanimType = ReanimationType::REANIM_LAWNMOWER;
	}

	if (Reanimation* aMowerReanim = mApp->AddReanimation(0.0f, 18.0f, mRenderOrder, aReanimType))
	{
		aMowerReanim->mAnimRate = 0.0f;
		aMowerReanim->mLoopType = ReanimLoopType::REANIM_LOOP;
		aMowerReanim->mIsAttachment = true;
		aMowerReanim->OverrideScale(0.85f, 0.85f);
		mReanimID = mApp->ReanimationGetID(aMowerReanim);

		if (mMowerType == LawnMowerType::LAWNMOWER_LAWN)
		{
			aMowerReanim->SetFramesForLayer("anim_normal");
		}
		else if (mMowerType == LawnMowerType::LAWNMOWER_POOL)
		{
			aMowerReanim->OverrideScale(0.8f, 0.8f);
			aMowerReanim->SetFramesForLayer("anim_land");
			aMowerReanim->SetTruncateDisappearingFrames(nullptr, false);
		}
	}

	if (mBoard->mSuperMowerMode && mMowerType == LawnMowerType::LAWNMOWER_LAWN)
	{
		EnableSuperMower(true);
	}
}

void LawnMower::UpdatePool()
{
	bool isPoolRange = false;
	if (mBoard->mHasWaterwayMap ? mBoard->IsPoolSquare(mBoard->WaterwayColumn(mPosX + 40.0f), mRow) :
		mPosX > 26.0f && mPosX < 660.0f)
	{
		isPoolRange = true;
	}

	Reanimation* aMowerReanim = mApp->ReanimationTryToGet(mReanimID);
	if (isPoolRange && mMowerHeight == MowerHeight::MOWER_HEIGHT_LAND)
	{
		if (Reanimation* aSplashReanim = mApp->AddReanimation(mPosX + 0.0f, mPosY + 25.0f, mRenderOrder + 1, ReanimationType::REANIM_SPLASH))
			aSplashReanim->OverrideScale(1.2f, 0.8f);
		mApp->AddPvzpParticle(mPosX + 0.0f + 50.0f, mPosY + 0.0f + 42.0f, mRenderOrder + 1, ParticleEffect::PARTICLE_PLANTING_POOL);
		mApp->PlayFoley(FoleyType::FOLEY_ZOMBIESPLASH);
		mMowerHeight = MowerHeight::MOWER_HEIGHT_DOWN_TO_POOL;
	}
	else if (mMowerHeight == MowerHeight::MOWER_HEIGHT_DOWN_TO_POOL)
	{
		mAltitude -= 2.0f;
		if (mAltitude <= -28.0f)
		{
			mAltitude = 0.0f;
			mMowerHeight = MowerHeight::MOWER_HEIGHT_IN_POOL;
			if (aMowerReanim)
				aMowerReanim->PlayReanim("anim_water", ReanimLoopType::REANIM_LOOP, 0, 0.0f);
		}
	}
	else if (mMowerHeight == MowerHeight::MOWER_HEIGHT_IN_POOL)
	{
		if (!isPoolRange)
		{
			mAltitude = -28.0f;
			mMowerHeight = MowerHeight::MOWER_HEIGHT_UP_TO_LAND;
			if (Reanimation* aSplashReanim = mApp->AddReanimation(mPosX + 0.0f, mPosY + 25.0f, mRenderOrder + 1, ReanimationType::REANIM_SPLASH))
				aSplashReanim->OverrideScale(1.2f, 0.8f);
			mApp->AddPvzpParticle(mPosX + 0.0f + 50.0f, mPosY + 0.0f + 42.0f, mRenderOrder + 1, ParticleEffect::PARTICLE_PLANTING_POOL);
			mApp->PlayFoley(FoleyType::FOLEY_PLANT_WATER);
			if (aMowerReanim)
				aMowerReanim->PlayReanim("anim_land", ReanimLoopType::REANIM_LOOP, 0, 0.0f);
		}
	}
	else if (mMowerHeight == MowerHeight::MOWER_HEIGHT_UP_TO_LAND)
	{
		mAltitude += 2.0f;
		if (mAltitude >= 0.0f)
		{
			mAltitude = 0.0f;
			mMowerHeight = MowerHeight::MOWER_HEIGHT_LAND;
		}
	}

	if (aMowerReanim && mMowerHeight == MowerHeight::MOWER_HEIGHT_IN_POOL && aMowerReanim->mLoopType == ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD && aMowerReanim->mLoopCount > 0)
	{
		aMowerReanim->PlayReanim("anim_water", ReanimLoopType::REANIM_LOOP, 10, 35.0f);
	}
}

void LawnMower::MowZombie(Zombie* theZombie)
{
	if (!theZombie || theZombie->mZombieType == ZombieType::ZOMBIE_PUPPETEER ||
		theZombie->mZombieType == ZombieType::ZOMBIE_PUPPET)
		return;
	if (mMowerState == LawnMowerState::MOWER_READY)
	{
		StartMower();
		mChompCounter = 25;
	}
	else if (mMowerState == LawnMowerState::MOWER_TRIGGERED)
	{
		mChompCounter = 50;
	}

	if (mMowerType == LawnMowerType::LAWNMOWER_POOL)
	{
		mApp->PlayFoley(FoleyType::FOLEY_SHOOP);
		if (auto* reanim = mApp->ReanimationTryToGet(mReanimID))
		{
			const char* layer = mMowerHeight == MowerHeight::MOWER_HEIGHT_IN_POOL ? "anim_suck" : "anim_landsuck";
			reanim->PlayReanim(layer, ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 10, 35.0f);
		}

		if (mBoard && !theZombie->mDead && theZombie->mZombieType == ZombieType::ZOMBIE_YETI && !theZombie->mMindControlled)
			mBoard->ReportRelayKill(theZombie);
		theZombie->mSecondhandArmorMask |= 0x07u;
		theZombie->DieWithLoot();
	}
	else
	{
		mApp->PlayFoley(FoleyType::FOLEY_SPLAT);
		theZombie->MowDown();
	}
}

void LawnMower::Update()
{
	if (mMowerState == LawnMowerState::MOWER_SQUISHED)
	{
		mSquishedCounter--;
		if (mSquishedCounter <= 0)
		{
			Die();
		}
		return;
	}

	if (mMowerState == LawnMowerState::MOWER_ROLLING_IN)
	{
		mRollingInCounter++;
		mPosX = PvzpAnimateCurveFloat(0, 100, mRollingInCounter, -160.0f, -21.0f, PvzpCurves::CURVE_EASE_IN_OUT);
		if (mRollingInCounter == 100)
		{
			mMowerState = LawnMowerState::MOWER_READY;
		}
		return;
	}

	if (mApp->mGameScene != GameScenes::SCENE_PLAYING && !mBoard->mCutScene->ShouldRunUpsellBoard())
	{
		return;
	}

	Rect aAttackRect = GetLawnMowerAttackRect();
	for (Zombie* aZombie : mBoard->mZombies)
	{
		if (aZombie->mDead || aZombie->mMindControlled)
			continue;
		if (aZombie->mZombieType == ZombieType::ZOMBIE_BOSS ||
			aZombie->mZombieType == ZombieType::ZOMBIE_PUPPETEER ||
			aZombie->mZombieType == ZombieType::ZOMBIE_PUPPET)
			continue;

		if (aZombie->mRow - mRow)
			continue;
		if (mApp->IsRelayRoomMatch() && mApp->mRelay->IsTransferring(mBoard->ZombieGetID(aZombie)))
			continue;

		if (aZombie->mZombieType != ZombieType::ZOMBIE_BOSS &&
			aZombie->mZombieType != ZombieType::ZOMBIE_PUPPETEER &&
			aZombie->mZombieType != ZombieType::ZOMBIE_PUPPET &&
			aZombie->mRow - mRow == 0 &&
			aZombie->mZombiePhase != ZombiePhase::PHASE_ZOMBIE_MOWERED &&
			!aZombie->IsTangleKelpTarget() &&
			aZombie->EffectedByDamage(127U))
		{
			Rect aZombieRect = aZombie->GetZombieRect();
			int aOverlap = GetRectOverlap(aAttackRect, aZombieRect);
			const bool aSnowAntiTunnel = mMowerState == LawnMowerState::MOWER_READY &&
				mBoard->HasSnowSkating() &&
				aZombie->mZombieType != ZombieType::ZOMBIE_BALLOON &&
				aZombieRect.mX < aAttackRect.mX + aAttackRect.mWidth &&
				aZombieRect.mX + aZombieRect.mWidth >= aZombie->HouseBreachX() - 40;
			if (aOverlap > (aZombie->mZombieType == ZombieType::ZOMBIE_BALLOON ? 20 : 0) || aSnowAntiTunnel)
			{
				// bungee zombies and dead zombies cannot trigger the mower themselves
				if (mMowerState != LawnMowerState::MOWER_READY || (aZombie->mZombieType != ZombieType::ZOMBIE_BUNGEE && aZombie->mHasHead))
				{
					MowZombie(aZombie);
				}
			}
		}
	}

	if (mMowerState != LawnMowerState::MOWER_TRIGGERED && mMowerState != LawnMowerState::MOWER_SQUISHED)
	{
		return;
	}

	float aSpeed = 3.33f;
	if (mMowerType == LawnMowerType::LAWNMOWER_POOL)
	{
		aSpeed = 2.5f;
	}
	if (mChompCounter > 0)
	{
		mChompCounter--;
		aSpeed = PvzpAnimateCurveFloat(50, 0, mChompCounter, aSpeed, 1.0f, PvzpCurves::CURVE_BOUNCE_SLOW_MIDDLE);
	}
	mPosX += aSpeed;
	mPosY = mBoard->GetPosYBasedOnRow(mPosX + 40.0f, mRow) + 23.0f;

	if (mBoard->mHasWaterwayMap)
	{
		const int aCol = mBoard->WaterwayColumn(mPosX + 40.0f);
		const bool aCleaner = mMowerType == LAWNMOWER_POOL;
		if (aCol >= 0 && aCleaner != mBoard->IsPoolSquare(aCol, mRow))
		{
			if (aCleaner)
				mApp->AddPvzpParticle(mPosX + 40.0f, mPosY + 40.0f, mRenderOrder + 1, PARTICLE_MOWER_CLOUD);
			else
				mApp->AddPvzpParticle(mPosX + 40.0f, mPosY + 40.0f, mRenderOrder + 1, PARTICLE_PLANTING_POOL);
			mApp->mSoundSystem->StopFoley(aCleaner ? FOLEY_POOL_CLEANER : FOLEY_LAWNMOWER);
			mApp->PlayFoley(aCleaner ? FOLEY_SQUISH : FOLEY_ZOMBIESPLASH);
			FinishMowing();
			return;
		}
	}
	if (mMowerType == LawnMowerType::LAWNMOWER_POOL)
	{
		UpdatePool();
	}
	if (mMowerType == LawnMowerType::LAWNMOWER_LAWN && mBoard->mPlantRow[mRow] == PlantRowType::PLANTROW_POOL && mPosX > 50.0f)
	{
		if (Reanimation* aSplashReanim = mApp->AddReanimation(mPosX, mPosY + 25.0f, mRenderOrder + 1, ReanimationType::REANIM_SPLASH))
			aSplashReanim->OverrideScale(1.2f, 0.8f);
		mApp->AddPvzpParticle(mPosX + 50.0f, mPosY + 67.0f, mRenderOrder + 1, ParticleEffect::PARTICLE_PLANTING_POOL);
		mApp->PlaySample(SOUND_ZOMBIE_ENTERING_WATER);
		mApp->mSoundSystem->StopFoley(FoleyType::FOLEY_LAWNMOWER);
		Die();
		return;
	}
	if (mPosX > WIDE_BOARD_WIDTH)
	{
		FinishMowing();
		return;
	}

	if (auto* reanim = mApp->ReanimationTryToGet(mReanimID))
		reanim->Update();
}

void LawnMower::Draw(Graphics* g)
{
	if (!mVisible)
		return;

	if (mMowerHeight != MowerHeight::MOWER_HEIGHT_UP_TO_LAND &&
		mMowerHeight != MowerHeight::MOWER_HEIGHT_DOWN_TO_POOL &&
		mMowerHeight != MowerHeight::MOWER_HEIGHT_IN_POOL &&
		mMowerState != LawnMowerState::MOWER_SQUISHED)
	{
		int aShadowType = 0;
		float aScaleX = 1.0f;
		float aScaleY = 1.0f;
		if (mBoard->StageIsNight())
		{
			aShadowType = 1;
		}

		float aShadowX = mPosX - 7.0f;
		float aShadowY = mPosY - mAltitude + 47.0f;
		if (mMowerType == LawnMowerType::LAWNMOWER_POOL)
		{
			aShadowX -= 17.0f;
			aShadowY -= 8.0f;
		}
		if (mMowerType == LawnMowerType::LAWNMOWER_ROOF)
		{
			aShadowX -= 9.0f;
			aShadowY -= 36.0f;
			aScaleY = 1.2f;
			if (mMowerState == LawnMowerState::MOWER_TRIGGERED)
			{
				aShadowY += 36.0f;
			}
		}

		if (aShadowType == 0)
		{
			PvzpDrawImageCelCenterScaledF(g, IMAGE_PLANTSHADOW, aShadowX, aShadowY, 0, aScaleX, aScaleY);
		}
		else
		{
			PvzpDrawImageCelCenterScaledF(g, IMAGE_PLANTSHADOW2, aShadowX, aShadowY, 0, aScaleX, aScaleY);
		}
	}

	Graphics aMowerGraphics(*g);
	aMowerGraphics.mTransX += mPosX + 6.0f;
	aMowerGraphics.mTransY += mPosY - mAltitude;
	if (mMowerType == LawnMowerType::LAWNMOWER_POOL)
	{
		if (mMowerState == LawnMowerState::MOWER_TRIGGERED)
		{
			aMowerGraphics.mTransY -= 7.0f;
			aMowerGraphics.mTransX -= 10.0f;
		}
		else
		{
			aMowerGraphics.mTransY -= 33.0f;
		}

		if (mMowerHeight == MowerHeight::MOWER_HEIGHT_UP_TO_LAND || mMowerHeight == MowerHeight::MOWER_HEIGHT_DOWN_TO_POOL)
		{
			aMowerGraphics.SetClipRect(-50, -50, 150, 132 + mAltitude);
		}
	}
	else if (mMowerType == LawnMowerType::LAWNMOWER_ROOF)
	{
		if (mMowerState == LawnMowerState::MOWER_TRIGGERED)
		{
			aMowerGraphics.mTransY -= 4.0f;
			aMowerGraphics.mTransX -= 10.0f;
		}
		else
		{
			aMowerGraphics.mTransY -= 40.0f;
		}
	}

	auto* reanim = mApp->ReanimationTryToGet(mReanimID);
	if (reanim && (mMowerState == LawnMowerState::MOWER_TRIGGERED || mMowerState == LawnMowerState::MOWER_SQUISHED))
	{
		reanim->Draw(&aMowerGraphics);
	}
	else
	{
		LawnMowerType aMowerType = mMowerType;
		if (mMowerType == LawnMowerType::LAWNMOWER_LAWN && mBoard->mSuperMowerMode)
		{
			aMowerType = LawnMowerType::LAWNMOWER_SUPER_MOWER;
		}
		mApp->mReanimatorCache->DrawCachedMower(&aMowerGraphics, 0.0f, 19.0f, aMowerType);
	}
}

void LawnMower::FinishMowing()
{
	if (mApp->IsRelayRoomMatch())
		mApp->mRelay->RecordMowerExited(mBoard->PortalMowerOriginRow(this), mBoard->StageHas6Rows());
	Die();
}

void LawnMower::Die()
{
	mDead = true;
	mApp->RemoveReanimation(mReanimID);
	if (mBoard->mBonusLawnMowersRemaining > 0 && !mBoard->HasLevelAwardDropped())
	{
		LawnMower* aLawnMower = mBoard->mLawnMowers.DataArrayAlloc();
		aLawnMower->LawnMowerInitialize(mRow);
		aLawnMower->mMowerState = LawnMowerState::MOWER_ROLLING_IN;
		mBoard->mBonusLawnMowersRemaining--;
	}
}

void LawnMower::StartRelayedMower()
{
	mPosX = -100.0f;
	mPosY = mBoard->GetPosYBasedOnRow(mPosX + 40.0f, mRow) + 23.0f;
	StartMower(true);
}

void LawnMower::StartMower(bool theRelayed)
{
	if (mMowerState == LawnMowerState::MOWER_TRIGGERED)
	{
		return;
	}

	const bool pool = mMowerType == LawnMowerType::LAWNMOWER_POOL;
	if (auto* reanim = mApp->ReanimationTryToGet(mReanimID))
		reanim->mAnimRate = pool ? 35.0f : 70.0f;
	mApp->PlayFoley(pool ? FoleyType::FOLEY_POOL_CLEANER : FoleyType::FOLEY_LAWNMOWER);

	mBoard->mWaveRowGotLawnMowered[mRow] = mBoard->mCurrentWave;
	mBoard->mTriggeredLawnMowers++;
	mMowerState = LawnMowerState::MOWER_TRIGGERED;
	if (!theRelayed && mApp->IsRelayRoomMatch())
		mApp->mRelay->RecordMowerTriggered(mRow, mBoard->StageHas6Rows());
}

void LawnMower::SquishMower()
{
	if (auto* reanim = mApp->ReanimationTryToGet(mReanimID))
	{
		reanim->OverrideScale(0.85f, 0.22f);
		reanim->SetPosition(-11.0f, 65.0f);
	}

	mMowerState = LawnMowerState::MOWER_SQUISHED;
	mSquishedCounter = 500;
	mApp->PlayFoley(FoleyType::FOLEY_SQUISH);
}

Rect LawnMower::GetLawnMowerAttackRect()
{
	return Rect(mPosX, mPosY, 50, 80);
}

void LawnMower::EnableSuperMower([[maybe_unused]] bool theEnable) // Is theEnable being unused a bug?
{
	if (mMowerType == LawnMowerType::LAWNMOWER_LAWN)
	{
		if (auto* reanim = mApp->ReanimationTryToGet(mReanimID))
			reanim->SetFramesForLayer("anim_tricked");
	}
}
