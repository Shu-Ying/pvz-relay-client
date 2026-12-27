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
#include "GridItem.h"
#include "Zombie.h"
#include "Challenge.h"
#include "ZenGarden.h"
#include "../LawnApp.h"
#include "SeedPacket.h"
#include "CursorObject.h"
#include "../Resources.h"
#include "MessageWidget.h"
#include "System/MapThemeManager.h"
#include "System/ReanimationLawn.h"
#include "../PvzpLib/Definition.h"
#include "../PvzpLib/PvzpFoley.h"
#include "../PvzpLib/Reanimator.h"
#include "../PvzpLib/PvzpParticle.h"
#include "widget/WidgetManager.h"
#include <algorithm>
#include <cstring>

using namespace Sexy;

GridItem::GridItem()
{
	mApp = (LawnApp*)gSexyAppBase;
	mPosX = 0.0f;
	mPosY = 0.0f;
	mBoard = mApp->mBoard;
	mGoalX = 0.0f;
	mGoalY = 0.0f;
	mGridItemType = GridItemType::GRIDITEM_NONE;
	mGridX = 0;
	mGridY = 0;
	mGridItemCounter = 0;
	mRenderOrder = 0;
	mDead = false;
	mGridItemReanimID = ReanimationID::REANIMATIONID_NULL;
	mGridItemParticleID = ParticleSystemID::PARTICLESYSTEMID_NULL;
	mZombieType = ZombieType::ZOMBIE_INVALID;
	mSeedType = SeedType::SEED_NONE;
	mScaryPotType = ScaryPotType::SCARYPOT_NONE;
	mHighlighted = false;
	mTransparentCounter = 0;
	mSunCount = 0;
	std::memset(&mMotionTrailFrames, 0, sizeof(mMotionTrailFrames));
	mMotionTrailCount = 0;
}

void GridItem::GridItemDie()
{
	mDead = true;

	Reanimation* aGridItemReanim = mApp->ReanimationTryToGet(mGridItemReanimID);
	if (aGridItemReanim)
	{
		aGridItemReanim->ReanimationDie();
		mGridItemReanimID = ReanimationID::REANIMATIONID_NULL;
	}

	PvzpParticleSystem* aGridItemParticle = mApp->ParticleTryToGet(mGridItemParticleID);
	if (aGridItemParticle)
	{
		aGridItemParticle->ParticleSystemDie();
	}
}

void GridItem::DrawGridItemOverlay(Graphics* g)
{
	if (mGridItemType == GridItemType::GRIDITEM_STINKY)
	{
		if (mBoard->mCursorObject->mCursorType == CursorType::CURSOR_TYPE_CHOCOLATE && !mApp->mZenGarden->IsStinkyHighOnChocolate())
		{
			g->DrawImage(IMAGE_PLANTSPEECHBUBBLE, mPosX + 50.0f, mPosY - 36.0f);
			PvzpDrawImageScaledF(g, IMAGE_CHOCOLATE, mPosX + 63.0f, mPosY - 28.0f, 0.44f, 0.44f);
		}
	}
}

void GridItem::DrawGridItem(Graphics* g)
{
	switch (mGridItemType)
	{
	case GridItemType::GRIDITEM_GRAVESTONE:         DrawGraveStone(g);                              break;
	case GridItemType::GRIDITEM_CRATER:             DrawCrater(g);                                  break;
	case GridItemType::GRIDITEM_LADDER:             DrawLadder(g);                                  break;
	case GridItemType::GRIDITEM_PORTAL_CIRCLE:                                                      break;
	case GridItemType::GRIDITEM_PORTAL_SQUARE:                                                      break;
	case GridItemType::GRIDITEM_ZEN_TOOL:                                                           break;
	case GridItemType::GRIDITEM_RAKE:                                                               break;
	case GridItemType::GRIDITEM_BRAIN:              g->DrawImageF(IMAGE_BRAIN, mPosX, mPosY);       break;
	case GridItemType::GRIDITEM_VASE_DROP:
		DrawDroppedVase(g);
		return;
	case GridItemType::GRIDITEM_GROUND_ARMOR:
		DrawGroundArmor(g);
		break;
	case GridItemType::GRIDITEM_SCARY_POT:          DrawScaryPot(g);                                break;
	// squirrels are invisible in the original
	case GridItemType::GRIDITEM_SQUIRREL:                                                           break;
	case GridItemType::GRIDITEM_STINKY:             DrawStinky(g);                                  break;
	case GridItemType::GRIDITEM_IZOMBIE_BRAIN:      DrawIZombieBrain(g);                            break;
	default:                                        PVZP_ASSERT(false);                                   break;
	}

	Reanimation* aGridItemReanim = mApp->ReanimationTryToGet(mGridItemReanimID);
	if (aGridItemReanim)
	{
		aGridItemReanim->Draw(g);
	}

	PvzpParticleSystem* aGridItemParticle = mApp->ParticleTryToGet(mGridItemParticleID);
	if (aGridItemParticle)
	{
		aGridItemParticle->Draw(g);
	}
}

void GridItem::DrawIZombieBrain(Graphics* g)
{
	if (mGridItemState == GridItemState::GRIDITEM_STATE_BRAIN_SQUISHED)
	{
		PvzpDrawImageScaledF(g, IMAGE_BRAIN, mPosX, mPosY + 20.0f, 1.0f, 0.25f);
		return;
	}

	if (mBoard->mAdvice->mDuration > 0 && mBoard->mHelpIndex == AdviceType::ADVICE_I_ZOMBIE_EAT_ALL_BRAINS)
	{
		Color aFlashingColor = GetFlashingColor(mBoard->mMainCounter, 75);
		g->SetColorizeImages(true);
		g->SetColor(aFlashingColor);
	}

	g->DrawImageF(IMAGE_BRAIN, mPosX, mPosY);
	if (mTransparentCounter > 0)
	{
		g->SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
		g->SetColorizeImages(true);
		g->SetColor(Color(255, 255, 255, std::clamp(mTransparentCounter * 3, 0, 255)));
		g->DrawImageF(IMAGE_BRAIN, mPosX, mPosY);
		g->SetDrawMode(Graphics::DRAWMODE_NORMAL);
		g->SetColorizeImages(false);
	}

	g->SetColorizeImages(false);
}

void GridItem::DrawGraveStone(Graphics* g)
{
	if (mGridItemCounter <= 0)
		return;

	int aExtraTopClip = 0;
	Plant* aPlant = mBoard->GetTopPlantAt(mGridX, mGridY, PlantPriority::TOPPLANT_ONLY_NORMAL_POSITION);
	if (aPlant && aPlant->mState == PlantState::STATE_GRAVEBUSTER_EATING)
	{
		aExtraTopClip = PvzpAnimateCurveFloat(400, 0, aPlant->mStateCountdown, 10.0f, 40.0f, PvzpCurves::CURVE_LINEAR);
	}

	if (IsDestructibleGraveStone() && mGraveStone.mVariant == GRAVE_VARIANT_ANCIENT_EGYPT)
	{
		DrawEgyptGraveStoneVisual(
			g,
			mBoard->GridToPixelX(mGridX, mGridY),
			mBoard->GridToPixelY(mGridX, mGridY),
			mGridItemCounter,
			GetGraveStoneDamageStage(),
			aExtraTopClip,
			mGraveStone.mHitFlashTicks > 0,
			true,
			mBoard->mGridCelLook[mGridX][mGridY],
			mBoard->mGridCelOffset[mGridX][mGridY][0],
			mBoard->mGridCelOffset[mGridX][mGridY][1],
			mGridY,
			mGridItemState);
		return;
	}

	int aHeightPosition = PvzpAnimateCurve(0, 100, mGridItemCounter, 1000, 0, PvzpCurves::CURVE_EASE_IN_OUT);
	int aGridCelLook = mBoard->mGridCelLook[mGridX][mGridY];
	int aGridCelOffsetX = mBoard->mGridCelOffset[mGridX][mGridY][0];
	int aGridCelOffsetY = mBoard->mGridCelOffset[mGridX][mGridY][1];
	int aCelWidth = IMAGE_TOMBSTONES->GetCelWidth();
	int aCelHeight = IMAGE_TOMBSTONES->GetCelHeight();
	int aGraveCol = aGridCelLook % 5;
	int aGraveRow;
	if (mGridY == 0)
	{
		aGraveRow = 1;
	}
	else if (mGridItemState == GridItemState::GRIDITEM_STATE_GRAVESTONE_SPECIAL)
	{
		aGraveRow = 0;
	}
	else
	{
		aGraveRow = 2 + aGridCelLook % 2;
	}

	int aVisibleHeight = PvzpAnimateCurve(0, 1000, aHeightPosition, aCelHeight, 0, PvzpCurves::CURVE_EASE_IN_OUT);
	int aExtraBottomClip = PvzpAnimateCurve(0, 50, aHeightPosition, 0, 14, PvzpCurves::CURVE_EASE_IN_OUT);
	int aVisibleHeightDirt = PvzpAnimateCurve(500, 1000, aHeightPosition, aCelHeight, 0, PvzpCurves::CURVE_EASE_IN_OUT);

	Rect aSrcRect(aCelWidth * aGraveCol, aCelHeight * aGraveRow + aExtraTopClip, aCelWidth, aVisibleHeight - aExtraBottomClip - aExtraTopClip);
	Rect aSrcRectDirt(aCelWidth * aGraveCol, aCelHeight * aGraveRow, aCelWidth, aVisibleHeightDirt);
	int x = mBoard->GridToPixelX(mGridX, mGridY) + aGridCelOffsetX - 4;
	int y = mBoard->GridToPixelY(mGridX, mGridY) + aCelHeight + aGridCelOffsetY - 9;
	g->DrawImage(IMAGE_TOMBSTONES, x, y - aVisibleHeight + aExtraTopClip, aSrcRect);
	g->DrawImage(IMAGE_TOMBSTONE_MOUNDS, x, y - aVisibleHeightDirt, aSrcRectDirt);
}

void GridItem::DrawStinky(Graphics* g)
{
	Reanimation* aStinkyReanim = mApp->ReanimationGet(mGridItemReanimID);
	float aOriginalTime = aStinkyReanim->mAnimTime;

	PVZP_ASSERT(mMotionTrailCount <= NUM_MOTION_TRAIL_FRAMES);
	for (int i = mMotionTrailCount - 1; i >= 0; i--)
	{
		if (i % 2)
		{
			MotionTrailFrame& aFrame = mMotionTrailFrames[i];
			float aDiffX = aFrame.mPosX - mPosX;
			float aDiffY = aFrame.mPosY - mPosY;

			int anAlpha = PvzpAnimateCurve(0, 11, i, 64, 16, PvzpCurves::CURVE_LINEAR);
			g->SetColor(Color(255, 255, 255, anAlpha));
			g->SetColorizeImages(true);
			aStinkyReanim->mAnimTime = aFrame.mAnimTime;

			g->mTransX += aDiffX;
			g->mTransY += aDiffY;
			aStinkyReanim->Draw(g);

			g->SetColorizeImages(false);
			g->mTransX -= aDiffX;
			g->mTransY -= aDiffY;
		}
	}
	aStinkyReanim->mAnimTime = aOriginalTime;

	if (mGridItemType == GridItemType::GRIDITEM_STINKY && mHighlighted)
	{
		aStinkyReanim->mEnableExtraAdditiveDraw = true;
		aStinkyReanim->mExtraAdditiveColor = Color(255, 255, 255, 196);
	}
	aStinkyReanim->Draw(g);
	aStinkyReanim->mEnableExtraAdditiveDraw = false;
}

void GridItem::DrawCrater(Graphics* g)
{
	float aXPos = mBoard->GridToPixelX(mGridX, mGridY) - 8.0f;
	float aYPos = mBoard->GridToPixelY(mGridX, mGridY) + 40.0f;
	if (mGridItemCounter < 25)
	{
		int anAlpha = PvzpAnimateCurve(25, 0, mGridItemCounter, 255, 0, PvzpCurves::CURVE_LINEAR);
		g->SetColor(Color(255, 255, 255, anAlpha));
		g->SetColorizeImages(true);
	}

	bool fading = mGridItemCounter < 9000;
	Image* aImage = IMAGE_CRATER;
	int aCelCol = 0;

	if (mBoard->IsPoolSquare(mGridX, mGridY))
	{
		if (mBoard->StageIsNight())
		{
			aImage = IMAGE_CRATER_WATER_NIGHT;
		}
		else
		{
			aImage = IMAGE_CRATER_WATER_DAY;
		}

		if (fading)
		{
			aCelCol = 1;
		}

		// sway loops every 200 frames; the local modulo avoids float drift after long runs
		constexpr uint32_t CRATER_ANIM_PERIOD = 200;
		float aPos = mGridY * PI + mGridX * PI * 0.25f;
		float aTime = static_cast<float>(mBoard->mMainCounter % CRATER_ANIM_PERIOD) * (PI * 2.0f / static_cast<float>(CRATER_ANIM_PERIOD));
		aYPos += sin(aPos + aTime) * 2.0f;
	}
	else if (mBoard->StageHasRoof())
	{
		if (mGridX < 5)
		{
			aImage = IMAGE_CRATER_ROOF_LEFT;
			aXPos += 16.0f;
			aYPos += -16.0f;
		}
		else
		{
			aImage = IMAGE_CRATER_ROOF_CENTER;
			aXPos += 18.0f;
			aYPos += -9.0f;
		}

		if (fading)
		{
			aCelCol = 1;
		}
	}
	else if (mBoard->StageIsNight())
	{
		aCelCol = 1;
		if (fading)
		{
			aImage = IMAGE_CRATER_FADING;
		}
	}
	else if (fading)
	{
		aImage = IMAGE_CRATER_FADING;
	}

	PvzpDrawImageCelF(g, aImage, aXPos, aYPos, aCelCol, 0);
	g->SetColorizeImages(false);
}

void GridItem::DrawDroppedVase(Graphics* g)
{
	const int aX = mBoard->GridToPixelX(mGridX, mGridY) - 5;
	const int aY = mBoard->GridToPixelY(mGridX, mGridY) - 15;
	const int aCel = mGridItemState == GRIDITEM_STATE_SCARY_POT_LEAF ? 1 : 0;
	const int aAltitude = std::abs(mGridItemCounter) * 8;
	auto* aCarrier = mApp->ReanimationTryToGet(mGridItemReanimID);
	if (aCarrier)
	{
		const int aCordHeight = IMAGE_BUNGEECORD->GetCelHeight();
		for (int aCordY = aY - aAltitude - 12; aCordHeight > 0 && aCordY >= -aCordHeight; aCordY -= aCordHeight)
			g->DrawImageCel(IMAGE_BUNGEECORD, aX + 36, aCordY, 0, 0);
		aCarrier->Draw(g);
	}

	if (mGridItemCounter < 0)
		g->DrawImageCel(IMAGE_SCARY_POT, aX, aY - aAltitude, aCel, 1);
	else
		DrawScaryPot(g);
	if (aCarrier)
		aCarrier->DrawRenderGroup(g, VaseCarrierArms);
}

void GridItem::DrawScaryPot(Graphics* g)
{
	int aImageCol = static_cast<int>(mGridItemState) - static_cast<int>(GridItemState::GRIDITEM_STATE_SCARY_POT_QUESTION);
	PVZP_ASSERT(aImageCol >= 0 && aImageCol < 3);

	int aXPos = mBoard->GridToPixelX(mGridX, mGridY) - 5;
	int aYPos = mBoard->GridToPixelY(mGridX, mGridY) - 15;
	PvzpDrawImageCelCenterScaledF(g, IMAGE_PLANTSHADOW2, aXPos - 5.0f, aYPos + 72.0f, 0, 1.3f, 1.3f);

	if (mTransparentCounter > 0)
	{
		g->DrawImageCel(IMAGE_SCARY_POT, aXPos, aYPos, aImageCol, 0);

		Graphics aInsideGraphics(*g);
		if (mScaryPotType == ScaryPotType::SCARYPOT_SEED)
		{
			aInsideGraphics.mScaleX = 0.7f;
			aInsideGraphics.mScaleY = 0.7f;
			DrawSeedPacket(&aInsideGraphics, aXPos + 23.0f, aYPos + 33.0f, mSeedType, SeedType::SEED_NONE, 0.0f, 255, false, false);
		}
		else if (mScaryPotType == ScaryPotType::SCARYPOT_ZOMBIE)
		{
			aInsideGraphics.mScaleX = 0.4f;
			aInsideGraphics.mScaleY = 0.4f;
			float aOffsetX = 6.0f;
			float aOffsetY = 19.0f;
			if (mZombieType == ZombieType::ZOMBIE_FOOTBALL)
			{
				aInsideGraphics.mScaleX = 0.4f;
				aInsideGraphics.mScaleY = 0.4f;
				aOffsetX = 1.0f;
				aOffsetY = 16.0f;
			}
			if (mZombieType == ZombieType::ZOMBIE_GARGANTUAR)
			{
				aInsideGraphics.mScaleX = 0.3f;
				aInsideGraphics.mScaleY = 0.3f;
				aOffsetX += 9.0f;
				aOffsetY += 7.0f;
			}
			mApp->mReanimatorCache->DrawCachedZombie(&aInsideGraphics, aXPos + aOffsetX, aYPos + aOffsetY, mZombieType);
		}
		else if (mScaryPotType == ScaryPotType::SCARYPOT_SUN)
		{
			int aSuns = mBoard->mChallenge->ScaryPotterCountSunInPot(this);

			Reanimation aReanim;
			aReanim.ReanimationInitializeType(0.0f, 0.0f, ReanimationType::REANIM_SUN);
			aReanim.OverrideScale(0.5f, 0.5f);

			for (int i = 0; i < aSuns; i++)
			{
				float aOffsetX = 42.0f;
				float aOffsetY = 62.0f;
				switch (i)
				{
				case 1:     aOffsetX += 3.0f;       aOffsetY -= 20.0f;          break;
				case 2:     aOffsetX -= 6.0f;       aOffsetY -= 10.0f;          break;
				case 3:     aOffsetX += 6.0f;       aOffsetY -= 5.0f;           break;
				case 4:     aOffsetX += 5.0f;       aOffsetY -= 15.0f;          break;
				}

				aReanim.SetPosition(aXPos + aOffsetX, aYPos + aOffsetY);
				aReanim.Draw(g);
			}
		}

		int aAlpha = PvzpAnimateCurve(0, 50, mTransparentCounter, 255, 58, PvzpCurves::CURVE_LINEAR);
		g->SetColorizeImages(true);
		g->SetColor(Color(255, 255, 255, aAlpha));
	}

	g->DrawImageCel(IMAGE_SCARY_POT, aXPos, aYPos, aImageCol, 1);
	if (mHighlighted)
	{
		g->SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
		g->SetColorizeImages(true);
		if (mTransparentCounter == 0)
		{
			g->SetColor(Color(255, 255, 255, 196));
		}
		g->DrawImageCel(IMAGE_SCARY_POT, aXPos, aYPos, aImageCol, 1);
		g->SetDrawMode(Graphics::DRAWMODE_NORMAL);
	}

	g->SetColorizeImages(false);
}

void GridItem::DrawLadder(Graphics* g)
{
	int aXPos = mBoard->GridToPixelX(mGridX, mGridY);
	int aYPos = mBoard->GridToPixelY(mGridX, mGridY);
	PvzpDrawImageScaledF(g, IMAGE_REANIM_ZOMBIE_LADDER_5, aXPos + 25.0f, aYPos - 4.0f, 0.8f, 0.8f);
}

void GridItem::AddGraveStoneParticles()
{
	int aXOffset = mBoard->mGridCelOffset[mGridX][mGridY][0];
	int aYOffset = mBoard->mGridCelOffset[mGridX][mGridY][1];
	int aXPos = mBoard->GridToPixelX(mGridX, mGridY) + 14 + aXOffset;
	int aYPos = mBoard->GridToPixelY(mGridX, mGridY) + 78 + aYOffset;
	mApp->AddPvzpParticle(aXPos, aYPos, mRenderOrder + 1, ParticleEffect::PARTICLE_GRAVE_STONE_RISE);
	mApp->PlayFoley(FoleyType::FOLEY_DIRT_RISE);
}

void GridItem::OpenPortal()
{
	float aXPos = mGridX * 80.0f - 6.0f;
	float aYPos = mBoard->GridToPixelY(mGridX, mGridY) - 65.0f;
	const bool aSquare = mGridItemType == GRIDITEM_PORTAL_SQUARE;
	if (aSquare)
	{
		aYPos += 25.0f;
		aXPos -= 4.0f;
	}
	Reanimation* aPortalReanim = mApp->ReanimationTryToGet(mGridItemReanimID);
	if (aPortalReanim == nullptr)
	{
		const auto aReanimType = aSquare ? REANIM_PORTAL_SQUARE : REANIM_PORTAL_CIRCLE;
		aPortalReanim = mApp->AddReanimation(aXPos, aYPos, 0, aReanimType);
		if (!aPortalReanim)
			return;
		aPortalReanim->mIsAttachment = true;
		mGridItemReanimID = mApp->ReanimationGetID(aPortalReanim);
	}
	else
	{
		aPortalReanim->SetPosition(aXPos, aYPos);
	}

	PvzpParticleSystem* aPortalParticle = mApp->ParticleTryToGet(mGridItemParticleID);
	if (aPortalParticle)
	{
		aPortalParticle->ParticleSystemDie();
		mGridItemParticleID = ParticleSystemID::PARTICLESYSTEMID_NULL;
	}

	aPortalReanim->PlayReanim("anim_appear", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 0, 12.0f);
	mApp->PlayFoley(FoleyType::FOLEY_PORTAL);
}

void GridItem::ClosePortal()
{
	Reanimation* aPortalReanim = mApp->ReanimationTryToGet(mGridItemReanimID);
	if (aPortalReanim)
	{
		aPortalReanim->PlayReanim("anim_dissapear", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 0, 12.0f);
	}

	PvzpParticleSystem* aPortalParticle = mApp->ParticleTryToGet(mGridItemParticleID);
	if (aPortalParticle)
	{
		aPortalParticle->ParticleSystemDie();
		mGridItemParticleID = ParticleSystemID::PARTICLESYSTEMID_NULL;
	}

	mGridItemState = GridItemState::GRIDITEM_STATE_PORTAL_CLOSED;
}

bool GridItem::IsOpenPortal()
{
	return mGridItemState != GridItemState::GRIDITEM_STATE_PORTAL_CLOSED &&
		(mGridItemType == GridItemType::GRIDITEM_PORTAL_CIRCLE || mGridItemType == GridItemType::GRIDITEM_PORTAL_SQUARE);
}

void GridItem::UpdatePortal()
{
	Reanimation* aPortalReanim = mApp->ReanimationTryToGet(mGridItemReanimID);
	if (!aPortalReanim)
	{
		GridItemDie();
		return;
	}
	if (mGridItemState == GridItemState::GRIDITEM_STATE_PORTAL_CLOSED)
	{
		if (aPortalReanim->mLoopCount > 0)
		{
			GridItemDie();
		}
	}
	else if (aPortalReanim->mLoopType == ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD && aPortalReanim->mLoopCount > 0)
	{
		aPortalReanim->PlayReanim("anim_pulse", ReanimLoopType::REANIM_LOOP, 0, 12.0f);

		ParticleEffect aEffect = ParticleEffect::PARTICLE_PORTAL_CIRCLE;
		float aXPos = mGridX * 80.0f + 13.0f;
		float aYPos = mBoard->GridToPixelY(mGridX, mGridY) - 39.0f;
		if (mGridItemType == GridItemType::GRIDITEM_PORTAL_SQUARE)
		{
			aEffect = ParticleEffect::PARTICLE_PORTAL_SQUARE;
			aXPos -= 8.0f;
			aYPos += 15.0f;
		}

		if (auto* aParticle = mApp->AddPvzpParticle(aXPos, aYPos, 0, aEffect))
			mGridItemParticleID = mApp->ParticleGetID(aParticle);
	}
}

void GridItem::UpdateScaryPot()
{
	if (mApp->mCheatKeys && mApp->mWidgetManager->mKeyDown[KeyCode::KEYCODE_SHIFT])
	{
		if (mTransparentCounter < 50)
		{
			mTransparentCounter++;
		}
		return;
	}

	for (Plant* aPlant : mBoard->mPlants)
	{
		if (aPlant->mDead)
			continue;
		if (aPlant->mSeedType == SeedType::SEED_PLANTERN && !aPlant->NotOnGround())
		{
			int aDiffX = abs(aPlant->mPlantCol - mGridX);
			int aDiffY = abs(aPlant->mRow - mGridY);
			if (std::max(aDiffX, aDiffY) <= 1)
			{
				if (mTransparentCounter < 50)
				{
					mTransparentCounter++;
				}
				return;
			}
		}
	}

	if (mTransparentCounter > 0)
	{
		mTransparentCounter--;
	}
}

void GridItem::UpdateBrain()
{
	if (mGridItemState == GridItemState::GRIDITEM_STATE_BRAIN_SQUISHED)
	{
		mGridItemCounter--;
		if (mGridItemCounter <= 0)
		{
			GridItemDie();
		}
	}

	if (mTransparentCounter > 0)
	{
		mTransparentCounter--;
	}
}

void GridItem::Update()
{
	if (mGridItemType == GRIDITEM_VASE_DROP && mGridItemReanimID != ReanimationID::REANIMATIONID_NULL)
	{
		++mGridItemCounter;
		auto* aCarrier = mApp->ReanimationTryToGet(mGridItemReanimID);
		if (mGridItemCounter == 0)
		{
			mBoard->LandDroppedVase(this);
			if (mDead)
				return;
			if (aCarrier)
				aCarrier->PlayReanim("anim_raise", REANIM_PLAY_ONCE_AND_HOLD, 0, 36.0f);
		}
		if (mGridItemCounter >= VaseCarrierTravelTicks)
		{
			mApp->RemoveReanimation(mGridItemReanimID);
			mGridItemReanimID = ReanimationID::REANIMATIONID_NULL;
			mRenderOrder = Board::MakeRenderOrder(RENDER_LAYER_PLANT, mGridY, 9);
		}
		else if (aCarrier)
		{
			aCarrier->SetPosition(mBoard->GridToPixelX(mGridX, mGridY) - 19.0f,
				mBoard->GridToPixelY(mGridX, mGridY) - 56.0f - std::abs(mGridItemCounter) * 8.0f);
		}
	}

	Reanimation* aGridItemReanim = mApp->ReanimationTryToGet(mGridItemReanimID);
	if (aGridItemReanim)
	{
		aGridItemReanim->Update();
	}

	PvzpParticleSystem* aGridItemParticle = mApp->ParticleTryToGet(mGridItemParticleID);
	if (aGridItemParticle)
	{
		aGridItemParticle->Update();
	}

	if (mGridItemType == GridItemType::GRIDITEM_PORTAL_CIRCLE || mGridItemType == GridItemType::GRIDITEM_PORTAL_SQUARE)
	{
		UpdatePortal();
	}
	if (mGridItemType == GridItemType::GRIDITEM_SCARY_POT)
	{
		UpdateScaryPot();
	}
	if (mGridItemType == GridItemType::GRIDITEM_RAKE)
	{
		UpdateRake();
	}
	if (mGridItemType == GridItemType::GRIDITEM_IZOMBIE_BRAIN)
	{
		UpdateBrain();
	}
	if (mGridItemType == GridItemType::GRIDITEM_GROUND_ARMOR)
	{
		UpdateGroundArmor();
	}
	if (mGridItemType == GridItemType::GRIDITEM_GRAVESTONE && mGraveStone.mHitFlashTicks > 0)
	{
		--mGraveStone.mHitFlashTicks;
	}
}

Zombie* GridItem::RakeFindZombie()
{
	Rect aRakeRect(mPosX, mPosY, 63, 80);

	for (Zombie* aZombie : mBoard->mZombies)
	{
		if (aZombie->mDead)
			continue;
		if (!aZombie->IsDeadOrDying() && !aZombie->IsBobsledTeamWithSled() && aZombie->mRow - mGridY == 0 && aZombie->EffectedByDamage(1U))
		{
			Rect aZombieRect = aZombie->GetZombieRect();
			if (GetRectOverlap(aRakeRect, aZombieRect) >= 0)
			{
				return aZombie;
			}
		}
	}

	return nullptr;
}

void GridItem::UpdateRake()
{
	if (mGridItemState == GridItemState::GRIDITEM_STATE_RAKE_ATTRACTING || mGridItemState == GridItemState::GRIDITEM_STATE_RAKE_WAITING)
	{
		if (RakeFindZombie())
		{
			Reanimation* aRakeReanim = mApp->ReanimationGet(mGridItemReanimID);
			aRakeReanim->mAnimRate = 20.0f;
			mGridItemCounter = 200;
			mGridItemState = GridItemState::GRIDITEM_STATE_RAKE_TRIGGERED;
			mApp->PlayFoley(FoleyType::FOLEY_SWING);
		}
	}
	else if (mGridItemState == GridItemState::GRIDITEM_STATE_RAKE_TRIGGERED)
	{
		Reanimation* aRakeReanim = mApp->ReanimationGet(mGridItemReanimID);
		if (aRakeReanim && aRakeReanim->ShouldTriggerTimedEvent(0.8f))
		{
			Zombie* aZombie = RakeFindZombie();
			if (aZombie)
			{
				aZombie->TakeDamage(1800, 0U);
				mApp->PlayFoley(FoleyType::FOLEY_BONK);
			}
		}

		mGridItemCounter--;
		if (mGridItemCounter == 0)
		{
			GridItemDie();
		}
	}
}

int GridItem::GroundArmorDamageIndex(int theHp, int theMaxHp)
{
	if (theHp <= 0 || theMaxHp <= 0)
		return 0;
	if (theHp * 3 <= theMaxHp)
		return 2;
	if (theHp * 3 <= theMaxHp * 2)
		return 1;
	return 0;
}

bool GridItem::IsGroundArmorActive() const
{
	return mGridItemType == GridItemType::GRIDITEM_GROUND_ARMOR && !mDead && !mGroundArmor.mIsSinking;
}

bool GridItem::GroundArmorEmpty() const
{
	return mGroundArmor.mHelmHp[0] <= 0 && mGroundArmor.mHelmHp[1] <= 0 && mGroundArmor.mShieldHp <= 0;
}

int GridItem::GroundArmorHelmCount() const
{
	return (mGroundArmor.mHelmHp[0] > 0 && mGroundArmor.mHelmType[0] != HELMTYPE_NONE ? 1 : 0) +
		(mGroundArmor.mHelmHp[1] > 0 && mGroundArmor.mHelmType[1] != HELMTYPE_NONE ? 1 : 0);
}

bool GridItem::HasGroundArmorMetal() const
{
	if (mGroundArmor.mShieldHp > 0 && mGroundArmor.mShieldType == SHIELDTYPE_DOOR)
		return true;
	for (int i = 0; i < 2; ++i)
	{
		if (mGroundArmor.mHelmHp[i] > 0 &&
			(mGroundArmor.mHelmType[i] == HELMTYPE_PAIL || mGroundArmor.mHelmType[i] == HELMTYPE_FOOTBALL))
			return true;
	}
	return false;
}

void GridItem::NormalizeGroundArmorHelms()
{
	for (int i = 0; i < 2; ++i)
	{
		if (mGroundArmor.mHelmHp[i] <= 0 || mGroundArmor.mHelmType[i] == HELMTYPE_NONE)
		{
			mGroundArmor.mHelmType[i] = HELMTYPE_NONE;
			mGroundArmor.mHelmHp[i] = 0;
			mGroundArmor.mHelmMaxHp[i] = 0;
		}
	}
	if (mGroundArmor.mHelmHp[0] <= 0 && mGroundArmor.mHelmHp[1] > 0)
	{
		mGroundArmor.mHelmType[0] = mGroundArmor.mHelmType[1];
		mGroundArmor.mHelmHp[0] = mGroundArmor.mHelmHp[1];
		mGroundArmor.mHelmMaxHp[0] = mGroundArmor.mHelmMaxHp[1];
		mGroundArmor.mHelmType[1] = HELMTYPE_NONE;
		mGroundArmor.mHelmHp[1] = 0;
		mGroundArmor.mHelmMaxHp[1] = 0;
	}
	if (mGroundArmor.mShieldHp <= 0 || mGroundArmor.mShieldType == SHIELDTYPE_NONE)
	{
		mGroundArmor.mShieldType = SHIELDTYPE_NONE;
		mGroundArmor.mShieldHp = 0;
		mGroundArmor.mShieldMaxHp = 0;
	}
}

bool GridItem::AddGroundArmorHelm(HelmType theType, int theMaxHp, int theCurrentHp)
{
	if (theMaxHp <= 0 || (theType != HELMTYPE_TRAFFIC_CONE && theType != HELMTYPE_PAIL && theType != HELMTYPE_FOOTBALL))
		return false;
	const int aHp = theCurrentHp > 0 ? std::min(theCurrentHp, theMaxHp) : theMaxHp;
	if (aHp <= 0)
		return false;
	NormalizeGroundArmorHelms();
	for (int i = 0; i < 2; ++i)
	{
		if (mGroundArmor.mHelmHp[i] <= 0)
		{
			mGroundArmor.mHelmType[i] = theType;
			mGroundArmor.mHelmHp[i] = aHp;
			mGroundArmor.mHelmMaxHp[i] = theMaxHp;
			return true;
		}
	}
	return false;
}

bool GridItem::AddGroundArmorShield(ShieldType theType, int theMaxHp, int theCurrentHp)
{
	if (theMaxHp <= 0 || (theType != SHIELDTYPE_DOOR && theType != SHIELDTYPE_NEWSPAPER))
		return false;
	const int aHp = theCurrentHp > 0 ? std::min(theCurrentHp, theMaxHp) : theMaxHp;
	if (aHp <= 0)
		return false;
	NormalizeGroundArmorHelms();
	if (mGroundArmor.mShieldHp > 0)
		return false;
	mGroundArmor.mShieldType = theType;
	mGroundArmor.mShieldHp = aHp;
	mGroundArmor.mShieldMaxHp = theMaxHp;
	return true;
}

bool GridItem::PopGroundArmorHelm(HelmType& outType, int& outHp, int& outMaxHp)
{
	NormalizeGroundArmorHelms();
	for (int i = 1; i >= 0; --i)
	{
		if (mGroundArmor.mHelmHp[i] > 0 && mGroundArmor.mHelmType[i] != HELMTYPE_NONE)
		{
			outType = mGroundArmor.mHelmType[i];
			outHp = mGroundArmor.mHelmHp[i];
			outMaxHp = mGroundArmor.mHelmMaxHp[i];
			mGroundArmor.mHelmType[i] = HELMTYPE_NONE;
			mGroundArmor.mHelmHp[i] = 0;
			mGroundArmor.mHelmMaxHp[i] = 0;
			NormalizeGroundArmorHelms();
			return true;
		}
	}
	return false;
}

bool GridItem::PopGroundArmorShield(ShieldType& outType, int& outHp, int& outMaxHp)
{
	NormalizeGroundArmorHelms();
	if (mGroundArmor.mShieldHp <= 0 || mGroundArmor.mShieldType == SHIELDTYPE_NONE)
		return false;
	outType = mGroundArmor.mShieldType;
	outHp = mGroundArmor.mShieldHp;
	outMaxHp = mGroundArmor.mShieldMaxHp;
	mGroundArmor.mShieldType = SHIELDTYPE_NONE;
	mGroundArmor.mShieldHp = 0;
	mGroundArmor.mShieldMaxHp = 0;
	return true;
}

bool GridItem::PopGroundArmorMetal(MagnetItemType& outMagnetType)
{
	NormalizeGroundArmorHelms();
	if (mGroundArmor.mShieldHp > 0 && mGroundArmor.mShieldType == SHIELDTYPE_DOOR)
	{
		const int aStage = GroundArmorDamageIndex(mGroundArmor.mShieldHp, mGroundArmor.mShieldMaxHp);
		outMagnetType = static_cast<MagnetItemType>(static_cast<int>(MagnetItemType::MAGNET_ITEM_DOOR_1) + aStage);
		mGroundArmor.mShieldType = SHIELDTYPE_NONE;
		mGroundArmor.mShieldHp = 0;
		mGroundArmor.mShieldMaxHp = 0;
		return true;
	}
	for (int i = 1; i >= 0; --i)
	{
		if (mGroundArmor.mHelmHp[i] > 0 &&
			(mGroundArmor.mHelmType[i] == HELMTYPE_PAIL || mGroundArmor.mHelmType[i] == HELMTYPE_FOOTBALL))
		{
			const int aStage = GroundArmorDamageIndex(mGroundArmor.mHelmHp[i], mGroundArmor.mHelmMaxHp[i]);
			const auto aBase = mGroundArmor.mHelmType[i] == HELMTYPE_PAIL
				? MagnetItemType::MAGNET_ITEM_PAIL_1
				: MagnetItemType::MAGNET_ITEM_FOOTBALL_HELMET_1;
			outMagnetType = static_cast<MagnetItemType>(static_cast<int>(aBase) + aStage);
			mGroundArmor.mHelmType[i] = HELMTYPE_NONE;
			mGroundArmor.mHelmHp[i] = 0;
			mGroundArmor.mHelmMaxHp[i] = 0;
			NormalizeGroundArmorHelms();
			return true;
		}
	}
	return false;
}

void GridItem::UpdateGroundArmor()
{
	if (mGroundArmor.mHitFlashTicks > 0)
		--mGroundArmor.mHitFlashTicks;
	if (mGroundArmor.mIsSinking)
	{
		++mGroundArmor.mSinkTicks;
		if (mGroundArmor.mSinkTicks >= GroundArmorSinkDurationTicks)
			GridItemDie();
		return;
	}
	NormalizeGroundArmorHelms();
	if (GroundArmorEmpty())
		GridItemDie();
}

static Image* GroundArmorShieldImage(ShieldType theType, int theStage)
{
	if (theType == SHIELDTYPE_DOOR)
	{
		return theStage >= 2 ? IMAGE_REANIM_ZOMBIE_SCREENDOOR3 :
			theStage == 1 ? IMAGE_REANIM_ZOMBIE_SCREENDOOR2 : IMAGE_REANIM_ZOMBIE_SCREENDOOR1;
	}
	if (theType == SHIELDTYPE_NEWSPAPER)
	{
		return theStage >= 2 ? IMAGE_REANIM_ZOMBIE_PAPER_PAPER3 : IMAGE_REANIM_ZOMBIE_PAPER_PAPER2;
	}
	return nullptr;
}

void GridItem::DrawGroundArmorVisual(Graphics* g, float theX, float theY,
	HelmType theInnerHelm, int theInnerDmg, HelmType theOuterHelm, int theOuterDmg,
	ShieldType theShield, int theShieldDmg, bool theIsSinking, int theSinkTicks, bool theHitFlash)
{
	if (!g)
		return;
	const int aClampedSink = std::clamp(theSinkTicks, 0, GroundArmorSinkDurationTicks);
	const float aSinkY = theIsSinking
		? PvzpAnimateCurveFloat(0, GroundArmorSinkDurationTicks, aClampedSink, 0.0f, 44.0f, PvzpCurves::CURVE_EASE_IN)
		: 0.0f;
	const int anAlpha = theIsSinking
		? PvzpAnimateCurve(0, GroundArmorSinkDurationTicks, aClampedSink, 255, 0, PvzpCurves::CURVE_LINEAR)
		: 255;
	if (anAlpha <= 0)
		return;

	Graphics aDraw(*g);
	if (theIsSinking)
	{
		const int aWaterlineY = static_cast<int>(theY + 68.0f);
		aDraw.ClipRect(static_cast<int>(theX) - 20, static_cast<int>(theY) - 40, 120, aWaterlineY - (static_cast<int>(theY) - 40));
	}
	else if (IMAGE_PLANTSHADOW)
	{
		PvzpDrawImageScaledF(&aDraw, IMAGE_PLANTSHADOW, theX + 4.0f, theY + 54.0f, 0.9f, 0.85f);
	}

	auto drawPiece = [&](Image* img, float px, float py, float scale) {
		if (!img)
			return;
		if (anAlpha < 255)
		{
			aDraw.SetColorizeImages(true);
			aDraw.SetColor(Color(255, 255, 255, anAlpha));
		}
		PvzpDrawImageScaledF(&aDraw, img, px, py + aSinkY, scale, scale);
		if (theHitFlash && !theIsSinking)
		{
			aDraw.SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
			aDraw.SetColorizeImages(true);
			aDraw.SetColor(Color(255, 255, 255, 160));
			PvzpDrawImageScaledF(&aDraw, img, px, py + aSinkY, scale, scale);
			aDraw.SetDrawMode(Graphics::DRAWMODE_NORMAL);
		}
		aDraw.SetColorizeImages(false);
	};

	if (theInnerHelm != HELMTYPE_NONE)
	{
		if (Image* img = Zombie::LayeredHelmImage(theInnerHelm, theInnerDmg))
			drawPiece(img, theX + 16.0f, theY + 26.0f, 0.85f);
	}
	if (theOuterHelm != HELMTYPE_NONE)
	{
		if (Image* img = Zombie::LayeredHelmImage(theOuterHelm, theOuterDmg))
			drawPiece(img, theX + 12.0f, theY + 8.0f, 0.88f);
	}
	if (theShield != SHIELDTYPE_NONE)
	{
		if (Image* img = GroundArmorShieldImage(theShield, theShieldDmg))
			drawPiece(img, theX + 34.0f, theY + 18.0f, theShield == SHIELDTYPE_DOOR ? 0.78f : 0.82f);
	}
}

void GridItem::DrawGroundArmor(Graphics* g)
{
	if (!mBoard || mDead)
		return;
	const float aX = static_cast<float>(mBoard->GridToPixelX(mGridX, mGridY));
	const float aY = static_cast<float>(mBoard->GridToPixelY(mGridX, mGridY));
	const HelmType aInner = mGroundArmor.mHelmHp[0] > 0 ? mGroundArmor.mHelmType[0] : HELMTYPE_NONE;
	const HelmType aOuter = mGroundArmor.mHelmHp[1] > 0 ? mGroundArmor.mHelmType[1] : HELMTYPE_NONE;
	const ShieldType aShield = mGroundArmor.mShieldHp > 0 ? mGroundArmor.mShieldType : SHIELDTYPE_NONE;
	DrawGroundArmorVisual(
		g, aX, aY,
		aInner, GroundArmorDamageIndex(mGroundArmor.mHelmHp[0], mGroundArmor.mHelmMaxHp[0]),
		aOuter, GroundArmorDamageIndex(mGroundArmor.mHelmHp[1], mGroundArmor.mHelmMaxHp[1]),
		aShield, GroundArmorDamageIndex(mGroundArmor.mShieldHp, mGroundArmor.mShieldMaxHp),
		mGroundArmor.mIsSinking != 0, mGroundArmor.mSinkTicks, mGroundArmor.mHitFlashTicks > 0);
}

bool GridItem::IsDestructibleGraveStone() const
{
	return mGridItemType == GridItemType::GRIDITEM_GRAVESTONE &&
		(mGraveStone.mFlags & GRAVE_FLAG_DESTRUCTIBLE) != 0 &&
		mGraveStone.mMaxHp > 0;
}

bool GridItem::IsDestructibleGraveStoneActive() const
{
	return !mDead && IsDestructibleGraveStone() && mGridItemCounter >= 100 && mGraveStone.mHp > 0;
}

bool GridItem::IsNoSpawnGraveStone() const
{
	return mGridItemType == GridItemType::GRIDITEM_GRAVESTONE &&
		(mGraveStone.mFlags & GRAVE_FLAG_NO_ENDWAVE_SPAWN) != 0;
}

bool GridItem::IsDestructibleObstacleActive() const
{
	return IsGroundArmorActive() || IsDestructibleGraveStoneActive();
}

int GridItem::GetGraveStoneDamageStage() const
{
	if (!IsDestructibleGraveStone() || mGraveStone.mMaxHp <= 0)
		return 0;
	const int64_t hp = std::max<int64_t>(0, mGraveStone.mHp);
	const int64_t maxHp = mGraveStone.mMaxHp;
	if (hp * 3 > maxHp * 2)
		return 0;
	if (hp * 3 > maxHp)
		return 1;
	return 2;
}

void GridItem::DrawEgyptGraveStoneVisual(Graphics* g, int theCellX, int theCellY,
	int theRiseCounter, int theDamageStage, int theExtraTopClip, bool theHitFlash,
	bool theAllowCustomTexture, int theCelLook, int theCelOffsetX, int theCelOffsetY,
	int theGridY, GridItemState theState)
{
	if (!g || theRiseCounter <= 0)
		return;

	const int aClampedCounter = std::clamp(theRiseCounter, 0, 100);
	const int aHeightPosition = PvzpAnimateCurve(0, 100, aClampedCounter, 1000, 0, PvzpCurves::CURVE_EASE_IN_OUT);
	MemoryImage* aImg = theAllowCustomTexture
		? MapThemeManager::GetGraveStoneImage(MapTheme::AncientEgypt, theDamageStage)
		: nullptr;
	if (aImg && aImg->mWidth > 0 && aImg->mHeight > 0)
	{
		// 2x 180x212 -> logical 1x 90x106, anchor (45, 99), stone base aligned to cell_bottom - 5 (cellY + 95)
		const int aImgW = aImg->mWidth;
		const int aImgH = aImg->mHeight;
		const int aAnchorX = aImgW / 2;
		const int aAnchorY = aImgH - 7;
		const int aDrawX = theCellX + 40 - aAnchorX;
		const int aDrawY = (theCellY + 95) - aAnchorY;
		const int aVisibleHeight = PvzpAnimateCurve(0, 1000, aHeightPosition, aImgH, 0, PvzpCurves::CURVE_EASE_IN_OUT);
		const int aExtraBottomClip = PvzpAnimateCurve(0, 50, aHeightPosition, 0, 7, PvzpCurves::CURVE_EASE_IN_OUT);
		const int aTopClip = std::clamp(theExtraTopClip, 0, aImgH);
		const int aClipH = aVisibleHeight - aExtraBottomClip - aTopClip;
		if (aClipH <= 0)
			return;
		const Rect aSrcRect(0, aTopClip, aImgW, aClipH);
		const int aFinalY = aDrawY + aImgH - aVisibleHeight + aTopClip;
		const bool aPrevLinear = g->GetLinearBlend();
		const bool aPrevColorize = g->GetColorizeImages();
		g->SetLinearBlend(true);
		g->SetColorizeImages(false);
		g->DrawImage(aImg, aDrawX, aFinalY, aSrcRect);
		if (theHitFlash)
		{
			g->SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
			g->SetColorizeImages(true);
			g->SetColor(Color(255, 255, 255, 160));
			g->DrawImage(aImg, aDrawX, aFinalY, aSrcRect);
			g->SetDrawMode(Graphics::DRAWMODE_NORMAL);
		}
		g->SetColorizeImages(aPrevColorize);
		g->SetLinearBlend(aPrevLinear);
		return;
	}

	if (!IMAGE_TOMBSTONES)
		return;
	const int aCelWidth = IMAGE_TOMBSTONES->GetCelWidth();
	const int aCelHeight = IMAGE_TOMBSTONES->GetCelHeight();
	const int aGraveCol = (theCelLook >= 0 ? theCelLook : 0) % 5;
	int aGraveRow = 2 + ((theCelLook >= 0 ? theCelLook : 0) % 2);
	if (theGridY == 0)
		aGraveRow = 1;
	else if (theState == GridItemState::GRIDITEM_STATE_GRAVESTONE_SPECIAL)
		aGraveRow = 0;

	const int aVisibleHeight = PvzpAnimateCurve(0, 1000, aHeightPosition, aCelHeight, 0, PvzpCurves::CURVE_EASE_IN_OUT);
	const int aExtraBottomClip = PvzpAnimateCurve(0, 50, aHeightPosition, 0, 14, PvzpCurves::CURVE_EASE_IN_OUT);
	const int aVisibleHeightDirt = PvzpAnimateCurve(500, 1000, aHeightPosition, aCelHeight, 0, PvzpCurves::CURVE_EASE_IN_OUT);
	const int aTopClip = std::clamp(theExtraTopClip, 0, aCelHeight);
	const int aStoneH = aVisibleHeight - aExtraBottomClip - aTopClip;
	const int x = theCellX + theCelOffsetX - 4;
	const int y = theCellY + aCelHeight + theCelOffsetY - 9;
	if (aStoneH > 0)
	{
		const Rect aSrcRect(aCelWidth * aGraveCol, aCelHeight * aGraveRow + aTopClip, aCelWidth, aStoneH);
		g->DrawImage(IMAGE_TOMBSTONES, x, y - aVisibleHeight + aTopClip, aSrcRect);
		if (theHitFlash)
		{
			g->SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
			g->SetColorizeImages(true);
			g->SetColor(Color(255, 255, 255, 160));
			g->DrawImage(IMAGE_TOMBSTONES, x, y - aVisibleHeight + aTopClip, aSrcRect);
			g->SetDrawMode(Graphics::DRAWMODE_NORMAL);
			g->SetColorizeImages(false);
		}
	}
	if (IMAGE_TOMBSTONE_MOUNDS && aVisibleHeightDirt > 0)
	{
		const Rect aSrcRectDirt(aCelWidth * aGraveCol, aCelHeight * aGraveRow, aCelWidth, aVisibleHeightDirt);
		g->DrawImage(IMAGE_TOMBSTONE_MOUNDS, x, y - aVisibleHeightDirt, aSrcRectDirt);
	}
}
