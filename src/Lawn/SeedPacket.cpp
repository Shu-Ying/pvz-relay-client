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
#include "Lawn/System/ReanimationLawn.h"
#include "graphics/MemoryImage.h"
#include "imagelib/ImageLib.h"
#include <array>
#include <format>
#include "Board.h"
#include "Widget/CoopHudView.h"
#include "Widget/RelaySlateUi.h"
#include "Cutscene.h"
#include "Challenge.h"
#include "LawnCommon.h"
#include "SeedPacket.h"
#include "System/ScoreModeRules.h"
#include "System/RelayClient.h"
#include "System/RelaySyncV2.h"
#include "System/SeedTrophyFrameStyle.h"
#include "../LawnApp.h"
#include "CursorObject.h"
#include "../Resources.h"
#include "MessageWidget.h"
#include "graphics/Font.h"
#include "../PvzpLib/FilterEffect.h"
#include "misc/SexyMatrix.h"

constexpr const int SLOT_MACHINE_TIME = 400;
constexpr int RelaySlotMachineFlipDuration = 24;

int SeedPacket::RelaySlotMachineFlipOffset() const
{
	return mHeight * mSlotMachineFlipTicks / RelaySlotMachineFlipDuration;
}
RelaySlotMachineBonus SeedPacket::GetRelaySlotMachineBonus() const
{
	if (mBoard && mBoard->IsCoopHost())
	{
		if (mIndex < 0 || RelayCoop::SlotOwner(mIndex) != RelayCoop::Role::P1 ||
			(mIndex == mBoard->StageLockedSlot(mBoard->mSeedBank->mNumPackets) && mBoard->IsStageLockedSeed(mPacketType)))
			return {};
		return mApp->GetRelayPerks().SlotMachineBonus(RelayCoop::SlotDisplayOrder(mIndex));
	}
	if (mIndex < 0 || mIndex >= 3 || !mApp->HasActiveCombatPerks() ||
		(mBoard && mBoard->HasConveyorBeltSeedBank()) ||
		(mIndex == mBoard->StageLockedSlot(mBoard->mSeedBank->mNumPackets) && mBoard->IsStageLockedSeed(mPacketType)) ||
		(mIndex == mBoard->mSeedBank->mNumPackets - 1 &&
		(mBoard->HasGiantTossArenaMutator() || mBoard->HasLightningNight())))
		return {};
	return mApp->GetRelayPerks().SlotMachineBonus(mIndex);
}

int SeedPacket::PreFlowerPlantingCost() const
{
	int aCost = mBoard->GetCurrentPlantCost(mPacketType, mImitaterType);
	const auto aBonus = GetRelaySlotMachineBonus();
	if (aBonus.slotCount != 0 && !(mBoard->HasFullPool() && mPacketType == SEED_LILYPAD))
	{
		if (mSlotMachineJackpot)
			aCost = 0;
		else
			aCost = static_cast<int>(static_cast<int64_t>(aCost) * (100 - aBonus.sunDiscountPercent) / 500) * 5;
	}
	return aCost;
}

bool SeedPacket::IsEligibleForFlowerDiscount() const
{
	if (!mBoard || !mApp || mPacketType == SEED_NONE)
		return false;
	if (mApp->GetRelayPerks().FlowerDiscountSun() <= 0)
		return false;
	if (GetRelaySlotMachineBonus().slotCount != 0)
		return false;
	const SeedType aPlant = mPacketType == SEED_IMITATER && mImitaterType != SEED_NONE ? mImitaterType : mPacketType;
	if (mApp->GetRelayPerks().HasSeedCostModifier(aPlant))
		return false;
	const int baseNativeCost = mBoard->GetNativePlantCost(mPacketType, mImitaterType);
	const int preFlowerCost = PreFlowerPlantingCost();
	return baseNativeCost > 0 && preFlowerCost == baseNativeCost;
}

int SeedPacket::PlantingCost(bool includeFlower) const
{
	int aCost = PreFlowerPlantingCost();
	const int owner = mBoard->IsCoopHost() && mIndex >= 0 ? mIndex % 2 : 0;
	if (includeFlower && mBoard->mFlowerDiscountReady[owner] && IsEligibleForFlowerDiscount())
		aCost = std::max(0, aCost - mApp->GetRelayPerks().FlowerDiscountSun());
	return aCost;
}

bool SeedPacket::PlantingRequirementsMet() const
{
	const auto aSeed = mPacketType == SEED_IMITATER ? mImitaterType : mPacketType;
	return (Plant::IsUpgrade(aSeed) && GetRelaySlotMachineBonus().slotCount > 0) ||
		mBoard->PlantingRequirementsMet(aSeed);
}

void SeedPacket::ResetRelaySlotMachine()
{
	mSlotMachineFlipTicks = 0;
	mSlotMachineIdleTicks = 0;
	mSlotMachineJackpot = false;
	mSlotMachineGuaranteedPurple = false;
}

void SeedPacket::RerollRelaySlotMachine(const RelaySlotMachineBonus& theBonus, bool theGuaranteedPurple)
{
	const bool aGuaranteedPurple = theBonus.purplePityPlantings > 0 && theGuaranteedPurple;

	std::array<SeedType, NUM_SEEDS_IN_CHOOSER> aCandidates{};
	int aCount = 0;
	for (int i = SEED_PEASHOOTER; i < NUM_SEEDS_IN_CHOOSER; ++i)
	{
		const auto aSeed = static_cast<SeedType>(i);
		if (!IsChooserSeed(i) || (i >= SEED_EXT_FIRST && !mApp->HasSeedType(aSeed)) || aSeed == SEED_IMITATER ||
			(mApp->IsRelayScoreMode() && ScoreModeRules::IsBannedSunPlant(aSeed)) ||
			(aGuaranteedPurple && !Plant::IsUpgrade(aSeed)))
			continue;
		if (aSeed != mPacketType)
			aCandidates[aCount++] = aSeed;
	}

	mSlotMachineIdleTicks = 0;
	if (aCount == 0)
		return;
	const auto aNewSeed = aCandidates[Rand(aCount)];
	Plant::PreloadPlantResources(aNewSeed);
	mSlotMachinePreviousSeed = mPacketType;
	mSlotMachinePreviousImitater = mImitaterType;
	mSlotMachineFlipTicks = RelaySlotMachineFlipDuration;
	mPacketType = aNewSeed;
	++mCoopSlotVersion;
	mImitaterType = SEED_NONE;
	mSlotMachineGuaranteedPurple = aGuaranteedPurple;
	mSlotMachineJackpot = false;
	if (theBonus.jackpotPercent > 0)
	{
		// Use a whole number of 100-value buckets for an unbiased percent roll.
		constexpr auto aRange = SEXY_RAND_MAX + 1;
		constexpr auto aLimit = aRange - aRange % 100;
		unsigned long aRoll;
		do
		{
			aRoll = Rand();
		} while (aRoll >= aLimit);
		mSlotMachineJackpot = aRoll % 100 < static_cast<unsigned long>(theBonus.jackpotPercent);
	}
}

constexpr const int CONVEYOR_SPEED = 4;

SeedPacket::SeedPacket()
{
	mSlotMachiningPosition = 0.0f;
	mPacketType = SeedType::SEED_NONE;
	mImitaterType = SeedType::SEED_NONE;
	mIndex = -1;
	mSlotMachiningNextSeed = SeedType::SEED_NONE;
	mWidth = 50;
	mHeight = 70;
	mRefreshCounter = 0;
	mRefreshTime = 0;
	mRefreshing = false;
	mActive = true;
	mOffsetX = 0;
	mSlotMachineCountDown = 0;
	mSlotMachiningNextSeed = SeedType::SEED_NONE;
	mTimesUsed = 0;
}

void SeedPacket::PickNextSlotMachineSeed()
{
	int aPeasCount = mBoard->CountPlantByType(SeedType::SEED_PEASHOOTER);

	SeedType SLOT_SEED_TYPES[] = {
		SeedType::SEED_SUNFLOWER,
		SeedType::SEED_PEASHOOTER,
		SeedType::SEED_SNOWPEA,
		SeedType::SEED_WALLNUT,
		SeedType::SEED_SLOT_MACHINE_SUN,
		SeedType::SEED_SLOT_MACHINE_DIAMOND
	};

	int aSeedsCount = 0;
	PvzpWeightedArray aSeedWeightArray[SeedType::NUM_SEED_TYPES];
	for (size_t i = 0; i < LENGTH(SLOT_SEED_TYPES); i++)
	{
		SeedType aSeedType = SLOT_SEED_TYPES[i];

		int aWeight = 100;
		if (aSeedType == SeedType::SEED_PEASHOOTER)
		{
			aWeight = PvzpAnimateCurve(0, 5, aPeasCount, 200, 100, PvzpCurves::CURVE_LINEAR);
		}
		else if (aSeedType == SeedType::SEED_SLOT_MACHINE_DIAMOND)
		{
			aWeight = 30;
		}

		if (mIndex == 2 && aSeedType != SeedType::SEED_SLOT_MACHINE_DIAMOND)
		{
			if (aSeedType == mBoard->mSeedBank->mSeedPackets[0].mSlotMachiningNextSeed || aSeedType == mBoard->mSeedBank->mSeedPackets[1].mSlotMachiningNextSeed)
			{
				aWeight += aWeight / 2;
			}
		}

		aSeedWeightArray[aSeedsCount].mItem = static_cast<int>(aSeedType);
		aSeedWeightArray[aSeedsCount].mWeight = aWeight;
		aSeedsCount++;
	}

	mSlotMachiningNextSeed = static_cast<SeedType>(PvzpPickFromWeightedArray(aSeedWeightArray, aSeedsCount));
}

void SeedPacket::SlotMachineStart()
{
	mSlotMachineCountDown = 300;
	mSlotMachiningPosition = 0.0f;
	PickNextSlotMachineSeed();
}

void SeedPacket::FlashIfReady()
{
	if (!CanPickUp() || mApp->mEasyPlantingCheat)
		return;

	if (!mBoard->HasConveyorBeltSeedBank())
	{
		int aRenderPosition = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_UI_BOTTOM, 0, 2);
		mApp->AddPvzpParticle((mBoard->IsCoopHost() ? mBoard->GetSeedPacketPositionX(mIndex) : mX) + mBoard->GetSeedBankHudX(), mY + mBoard->mSeedBank->mY, aRenderPosition, ParticleEffect::PARTICLE_SEED_PACKET_FLASH);
	}

	if (mBoard->mTutorialState == TutorialState::TUTORIAL_LEVEL_1_REFRESH_PEASHOOTER)
	{
		mBoard->SetTutorialState(TutorialState::TUTORIAL_LEVEL_1_PICK_UP_PEASHOOTER);
	}
	else if (mBoard->mTutorialState == TutorialState::TUTORIAL_LEVEL_2_REFRESH_SUNFLOWER && mPacketType == SeedType::SEED_SUNFLOWER)
	{
		mBoard->SetTutorialState(TutorialState::TUTORIAL_LEVEL_2_PICK_UP_SUNFLOWER);
	}
	else if (mBoard->mTutorialState == TutorialState::TUTORIAL_MORESUN_REFRESH_SUNFLOWER && mPacketType == SeedType::SEED_SUNFLOWER)
	{
		mBoard->SetTutorialState(TutorialState::TUTORIAL_MORESUN_PICK_UP_SUNFLOWER);
	}
}

void SeedPacket::Activate()
{
	PVZP_ASSERT(mPacketType != SeedType::SEED_NONE);
	mActive = true;
}

int SeedPacket::MagazineCapacity() const
{
	if (mIndex == mBoard->StageLockedSlot(mBoard->mSeedBank->mNumPackets) &&
		((mBoard->HasFullPool() && !mBoard->HasFrozenPool()) || mBoard->HasWaterwayLockedLilyPad()))
		return 1;
	if (mBoard->IsCoopHost())
	{
		if (RelayCoop::SlotOwner(mIndex) != RelayCoop::Role::P2)
			return 1;
		const int partnerSlots = mBoard->mSeedBank->mNumPackets / 2;
		return mApp->GetRelayPerks().MagazineCapacity(RelayCoop::SlotDisplayOrder(mIndex), partnerSlots);
	}
	return mApp->HasActiveCombatPerks() ? mApp->GetRelayPerks().MagazineCapacity(mIndex, mBoard->mSeedBank->mNumPackets) : 1;
}

int SeedPacket::MagazineProgress() const
{
	return mRefreshTime > 0 ? std::clamp(100 * mRefreshCounter / mRefreshTime, 0, 100) : 0;
}

void SeedPacket::StartMagazineRecharge()
{
	const auto aSeed = mPacketType == SEED_IMITATER && mImitaterType != SEED_NONE ? mImitaterType : mPacketType;
	mRefreshTime = mBoard->RelaySeedCooldown(Plant::GetRefreshTime(mPacketType, mImitaterType),
		aSeed, mPacketType == SEED_IMITATER, 0, mIndex);
	mRefreshCounter = 0;
	mRefreshing = true;
}

void SeedPacket::InitMagazine()
{
	if (mMaxCharges == 2 || MagazineCapacity() < 2)
		return;
	mMaxCharges = 2;
	mCharges = mActive ? 1 : 0;
	if (!mRefreshing)
		StartMagazineRecharge();
}

void SeedPacket::Deactivate()
{
	if (mPacketType != SEED_NONE && mApp->mGameScene == GameScenes::SCENE_PLAYING)
		InitMagazine();
	mActive = false;
	if (mMaxCharges == 2)
		return;
	mRefreshCounter = 0;
	mRefreshTime = 0;
	mRefreshing = false;
}

void SeedPacket::SetActivate(bool theActive)
{
	if (theActive)
	{
		Activate();
	}
	else
	{
		Deactivate();
	}
}

void SeedPacket::Update()
{
	if (mApp->mGameScene != GameScenes::SCENE_PLAYING || mPacketType == SeedType::SEED_NONE)
	{
		return;
	}

	if (mSlotMachineFlipTicks > 0)
		--mSlotMachineFlipTicks;

	if (mBoard->mMainCounter == 0)
	{
		FlashIfReady();
	}

	if (mApp->HasActiveCombatPerks() && mActive && !mRefreshing && !mBoard->IsRelayScorePrep())
	{
		const auto aBonus = GetRelaySlotMachineBonus();
		if (aBonus.slotCount > 0 && ++mSlotMachineIdleTicks >= aBonus.idleTicks)
			RerollRelaySlotMachine(aBonus, mSlotMachineGuaranteedPurple);
	}

	InitMagazine();
	if (mMagazineSlideTicks > 0)
		--mMagazineSlideTicks;
	if (mMagazineBurstTicks > 0)
		--mMagazineBurstTicks;

	if (mMaxCharges == 2)
	{
		if (mCharges < mMaxCharges &&
			(++mRefreshCounter >= mRefreshTime || mApp->HasAugmentTestNoSeedCooldown()))
		{
			if (++mCharges == 1)
			{
				Activate();
				FlashIfReady();
				StartMagazineRecharge();
			}
			else
			{
				mRefreshing = false;
				mMagazineBurstTicks = 20;
			}
		}
	}
	else if (!mActive && mRefreshing)
	{
		mRefreshCounter++;
		if (mApp->HasAugmentTestNoSeedCooldown() || mRefreshCounter > mRefreshTime ||
			(mApp->IsRelayRoomMatch() && mRefreshCounter == mRefreshTime))
		{
			mRefreshCounter = 0;
			mRefreshing = false;
			Activate();
			FlashIfReady();
		}
	}

	if (mSlotMachineCountDown > 0)
	{
		mSlotMachineCountDown--;
		float aFlipsPerSecont = PvzpAnimateCurveFloat(SLOT_MACHINE_TIME, 0, mSlotMachineCountDown, 6.0f, 2.0f, PvzpCurves::CURVE_LINEAR);
		mSlotMachiningPosition += aFlipsPerSecont * 0.01f;

		if (mSlotMachiningPosition >= 1.0f)
		{
			mPacketType = mSlotMachiningNextSeed;
			if (mSlotMachineCountDown == 0)
			{
				Activate();
				mSlotMachiningPosition = 0.0f;
			}
			else
			{
				mSlotMachiningPosition -= 1.0f;
				PickNextSlotMachineSeed();
			}
		}
		else if (mSlotMachineCountDown == 0)
		{
			mSlotMachineCountDown = 1;
		}
	}
}

void SeedPacketDrawSeed(Graphics* g, float x, float y, SeedType theSeedType, SeedType theImitaterType, float theOffsetX, float theOffsetY, float theScale)
{
	Image* aImage = IMAGE_PACKET_PLANTS;
	SeedType aSeedType = theSeedType;
	if (theSeedType == SeedType::SEED_IMITATER && theImitaterType != SeedType::SEED_NONE)
	{
		aSeedType = theImitaterType;
		FilterEffect aFilterEffect = FilterEffect::FILTER_EFFECT_WASHED_OUT;
		if (theImitaterType == SeedType::SEED_HYPNOSHROOM || theImitaterType == SeedType::SEED_SQUASH || theImitaterType == SeedType::SEED_POTATOMINE ||
			theImitaterType == SeedType::SEED_GARLIC || theImitaterType == SeedType::SEED_LILYPAD)
			aFilterEffect = FilterEffect::FILTER_EFFECT_LESS_WASHED_OUT;
		if (ExtensionPlants::Index(aSeedType) < 0)
			aImage = FilterEffectGetImage(aImage, aFilterEffect);
	}

	if (const int index = ExtensionPlants::Index(aSeedType); index >= 0)
	{
		Image* icon = ImageLib::ExtensionImage(ExtensionPlants::Units[index].icon);
		if (icon && theSeedType == SEED_IMITATER)
			icon = FilterEffectGetImage(icon, FilterEffect::FILTER_EFFECT_WASHED_OUT);
		if (icon)
		{
			// ExtensionImage already exposes logical dimensions. Center on the
			// original card face above its cost strip, applying only the HUD scale.
			const float dx = (SEED_PACKET_WIDTH - icon->mWidth) * 0.5f;
			const float dy = (54 - icon->mHeight) * 0.5f;
			PvzpDrawImageCelScaledF(g, icon, x + dx * g->mScaleX, y + dy * g->mScaleY, 0, 0, g->mScaleX, g->mScaleY);
		}
		else if (IMAGE_SEEDPACKETSILHOUETTE)
			PvzpDrawImageCelScaledF(g, IMAGE_SEEDPACKETSILHOUETTE, x, y, 0, 0, g->mScaleX, g->mScaleY);
		return;
	}
	if (aSeedType == SeedType::SEED_POTATOMINE && g->mScaleX <= 1.0f)
	{
		PvzpDrawImageCelScaledF(g, aImage, x, y, 0, 0, g->mScaleX, g->mScaleY);
	}
	else if (aSeedType == SeedType::SEED_CHOMPER && g->mScaleX <= 1.0f)
	{
		PvzpDrawImageCelScaledF(g, aImage, x, y, 1, 0, g->mScaleX, g->mScaleY);
	}
	else if (aSeedType == SeedType::SEED_HYPNOSHROOM && g->mScaleX <= 1.0f)
	{
		PvzpDrawImageCelScaledF(g, aImage, x, y, 2, 0, g->mScaleX, g->mScaleY);
	}
	else if (aSeedType == SeedType::SEED_TALLNUT && g->mScaleX <= 1.0f)
	{
		PvzpDrawImageCelScaledF(g, aImage, x, y, 3, 0, g->mScaleX, g->mScaleY);
	}
	else if (aSeedType == SeedType::SEED_BLOVER && g->mScaleX <= 1.0f)
	{
		PvzpDrawImageCelScaledF(g, aImage, x, y, 4, 0, g->mScaleX, g->mScaleY);
	}
	else if (aSeedType == SeedType::SEED_PUMPKINSHELL && g->mScaleX <= 1.0f)
	{
		PvzpDrawImageCelScaledF(g, aImage, x, y, 5, 0, g->mScaleX, g->mScaleY);
	}
	else if (aSeedType == SeedType::SEED_TWINSUNFLOWER && g->mScaleX <= 1.0f)
	{
		PvzpDrawImageCelScaledF(g, aImage, x, y, 6, 0, g->mScaleX, g->mScaleY);
	}
	else if (aSeedType == SeedType::SEED_COBCANNON && g->mScaleX <= 1.0f)
	{
		PvzpDrawImageCelScaledF(g, aImage, x, y, 7, 0, g->mScaleX, g->mScaleY);
	}
	else if (aSeedType == SeedType::SEED_CABBAGEPULT && g->mScaleX <= 1.0f)
	{
		PvzpDrawImageCelScaledF(g, aImage, x, y, 8, 0, g->mScaleX, g->mScaleY);
	}
	else if (aSeedType == SeedType::SEED_KERNELPULT && g->mScaleX <= 1.0f)
	{
		PvzpDrawImageCelScaledF(g, aImage, x, y, 9, 0, g->mScaleX, g->mScaleY);
	}
	else if (aSeedType == SeedType::SEED_MELONPULT && g->mScaleX <= 1.0f)
	{
		PvzpDrawImageCelScaledF(g, aImage, x, y, 10, 0, g->mScaleX, g->mScaleY);
	}
	else if (aSeedType == SeedType::SEED_WINTERMELON && g->mScaleX <= 1.0f)
	{
		PvzpDrawImageCelScaledF(g, aImage, x, y, 11, 0, g->mScaleX, g->mScaleY);
	}
	else if (aSeedType == SeedType::SEED_SPIKEROCK && g->mScaleX <= 1.0f)
	{
		PvzpDrawImageCelScaledF(g, aImage, x, y, 12, 0, g->mScaleX, g->mScaleY);
	}
	else
	{
		Graphics aSeedG(*g);
		aSeedG.mScaleX = theScale * g->mScaleX;
		aSeedG.mScaleY = theScale * g->mScaleY;
		Plant::DrawSeedType(&aSeedG, theSeedType, theImitaterType, DrawVariation::VARIATION_NORMAL, x + theOffsetX, y + theOffsetY);
	}
}

void DrawPocketSlotLight(Graphics* g, int x, int y, int theTick, bool theDim)
{
	constexpr int aSweepTicks = 65;
	constexpr int aBandHalfWidth = 11; // A diagonal band is narrower than its horizontal projection.
	const int aPhase = theTick % PocketSlotLightPeriodTicks;
	const int anAlphaDivisor = theDim ? 2 : 1;
	g->PushState();
	g->ClipRect(x + 2, y + 2, SEED_PACKET_WIDTH - 4, SEED_PACKET_HEIGHT - 4);
	g->SetColor(Color(139, 178, 201, 29 / anAlphaDivisor));
	g->FillRect(x, y, SEED_PACKET_WIDTH, SEED_PACKET_HEIGHT);
	if (aPhase < aSweepTicks)
	{
		const int aDistance = SEED_PACKET_WIDTH + SEED_PACKET_HEIGHT + aBandHalfWidth * 2;
		const int aCenter = -aBandHalfWidth + aDistance * aPhase / (aSweepTicks - 1);
		const int aFade = std::min({aPhase, aSweepTicks - 1 - aPhase, 8});
		for (int offset = -aBandHalfWidth; offset <= aBandHalfWidth; ++offset)
		{
			const int anAlpha = 80 * (aBandHalfWidth + 1 - std::abs(offset)) * aFade /
				((aBandHalfWidth + 1) * 8 * anAlphaDivisor);
			const int aLine = aCenter + offset;
			g->SetColor(Color(168 + 3 * std::max(0, offset), 204, 222 + std::max(0, offset), anAlpha));
			g->DrawLineAA(x + aLine, y, x + aLine - SEED_PACKET_HEIGHT, y + SEED_PACKET_HEIGHT);
		}
	}
	g->PopState();
}

void DrawSeedPacket(Graphics* g, float x, float y, SeedType theSeedType, SeedType theImitaterType, float thePercentDark, int theGrayness, bool theDrawCost, bool theUseCurrentCost, int theExtraCost, int theCostOverride, bool theMagazineTexture, bool theFreeSeedDrop, bool theUseLocalBoardArt, int thePocketTick, bool thePocketDim)
{
	SeedType aSeedType = theSeedType;
	if (aSeedType == SeedType::SEED_IMITATER && theImitaterType != SeedType::SEED_NONE)
	{
		aSeedType = theImitaterType;
	}

	if (theGrayness != 255)
	{
		g->SetColor(Color(theGrayness, theGrayness, theGrayness));
		g->SetColorizeImages(true);
	}
	else if (thePercentDark > 0)
	{
		g->SetColor(Color(128, 128, 128, 255));
		g->SetColorizeImages(true);
	}

	int aPacketBackground = theSeedType == SeedType::SEED_IMITATER ? 0 :
		theFreeSeedDrop ? 2 :
		(Plant::IsUpgrade(aSeedType) || aSeedType == SEED_GATLINGPEA || aSeedType == SEED_TWINSUNFLOWER ||
			aSeedType == SEED_GLOOMSHROOM || aSeedType == SEED_CATTAIL || aSeedType == SEED_WINTERMELON ||
			aSeedType == SEED_SPIKEROCK || aSeedType == SEED_COBCANNON) ? 1 :
		theSeedType == SeedType::SEED_BEGHOULED_BUTTON_CRATER ? 3 :
		theSeedType == SeedType::SEED_BEGHOULED_BUTTON_SHUFFLE ? 4 :
		theSeedType == SeedType::SEED_SLOT_MACHINE_SUN ? 5 :
		theSeedType == SeedType::SEED_SLOT_MACHINE_DIAMOND ? 6 :
		theSeedType == SeedType::SEED_ZOMBIQUARIUM_SNORKLE ? 7 :
		theSeedType == SeedType::SEED_ZOMBIQUARIUM_TROPHY ? 8 : 2;

	if (g->mScaleX > 1 && theSeedType != SEED_IMITATER && aPacketBackground == 2)
	{
		PvzpDrawImageCelScaledF(g, Sexy::IMAGE_SEEDPACKET_LARGER, x, y, 0, 0, g->mScaleX * 0.5f, g->mScaleY * 0.5f);
	}
	else
	{
		PvzpDrawImageCelScaledF(g, Sexy::IMAGE_SEEDS, x, y, aPacketBackground, 0, g->mScaleX, g->mScaleY);
	}

	if (theMagazineTexture)
	{
		Graphics aTexture(*g);
		const int aX = static_cast<int>(x), aY = static_cast<int>(y);
		aTexture.ClipRect(aX + 2, aY + 2, SEED_PACKET_WIDTH - 4, SEED_PACKET_HEIGHT - 4);
		aTexture.SetColor(Color(255, 217, 133, 30));
		for (int i = -SEED_PACKET_HEIGHT; i < SEED_PACKET_WIDTH; i += 5)
			aTexture.DrawLine(aX + i, aY + SEED_PACKET_HEIGHT, aX + i + SEED_PACKET_HEIGHT, aY);
	}

	float aScale = 0.5f;
	bool aDrawSeedInMiddle = true;
	float aOffsetX = 5.0f;
	float aOffsetY = 8.0f;
	switch (aSeedType)
	{
	case SeedType::SEED_TALLNUT:
		aScale = 0.3f;
		aOffsetX = 12.0f;
		aOffsetY = 22.0f;
		break;

	case SeedType::SEED_INSTANT_COFFEE:
		aScale = 0.55f;
		aOffsetX = 0;
		aOffsetY = 9.0f;
		break;

	case SeedType::SEED_COBCANNON:
		aScale = 0.26f;
		aOffsetX = 6.0f;
		aOffsetY = 22.0f;
		break;

	case SeedType::SEED_CACTUS:
		aOffsetX = 9.0f;
		aOffsetY = 13.0f;
		break;

	case SeedType::SEED_POTATOMINE:
		aScale = 0.4f;
		aOffsetX = 8.0f;
		aOffsetY = 12.0f;
		break;

	case SeedType::SEED_MAGNETSHROOM:
		aOffsetY = 12.0f;
		break;

	case SeedType::SEED_FUMESHROOM:
	case SeedType::SEED_PUMPKINSHELL:
	case SeedType::SEED_CHOMPER:
	case SeedType::SEED_DOOMSHROOM:
	case SeedType::SEED_SQUASH:
	case SeedType::SEED_HYPNOSHROOM:
	case SeedType::SEED_SPIKEWEED:
	case SeedType::SEED_SPIKEROCK:
	case SeedType::SEED_PLANTERN:
	case SeedType::SEED_TORCHWOOD:
	case SeedType::SEED_TANGLEKELP:
		aScale = 0.4f;
		aOffsetX = 8.0f;
		aOffsetY = 12.0f;
		break;

	case SeedType::SEED_TWINSUNFLOWER:
	case SeedType::SEED_GLOOMSHROOM:
		aScale = 0.45f;
		aOffsetX = 7.0f;
		aOffsetY = 14.0f;
		break;

	case SeedType::SEED_CATTAIL:
		aScale = 0.45f;
		aOffsetX = 8.0f;
		aOffsetY = 13.0f;
		break;

	case SeedType::SEED_UMBRELLA:
		aScale = 0.5f;
		aOffsetX = 5.0f;
		aOffsetY = 10.0f;
		break;

	case SeedType::SEED_KERNELPULT:
		aScale = 0.4f;
		aOffsetX = 13.0f;
		aOffsetY = 14.0f;
		break;

	case SeedType::SEED_CABBAGEPULT:
		aScale = 0.4f;
		aOffsetX = 15.0f;
		aOffsetY = 14.0f;
		break;

	case SeedType::SEED_MELONPULT:
	case SeedType::SEED_WINTERMELON:
		aScale = 0.35f;
		aOffsetX = 18.0f;
		aOffsetY = 19.0f;
		break;

	case SeedType::SEED_GRAVEBUSTER:
		aScale = 0.4f;
		aOffsetX = 10.0f;
		aOffsetY = 15.0f;
		break;

	case SeedType::SEED_SPLITPEA:
		aScale = 0.45f;
		aOffsetX = 12.0f;
		aOffsetY = 12.0f;
		break;

	case SeedType::SEED_BLOVER:
		aScale = 0.4f;
		aOffsetX = 8.0f;
		aOffsetY = 17.0f;
		break;

	case SeedType::SEED_STARFRUIT:
		aScale = 0.5f;
		aOffsetX = 6.0f;
		aOffsetY = 8.0f;
		break;

	case SeedType::SEED_THREEPEATER:
		aScale = 0.5f;
		aOffsetX = 5.0f;
		aOffsetY = 10.0f;
		break;

	case SeedType::SEED_GATLINGPEA:
		aScale = 0.5f;
		aOffsetX = 2.0f;
		aOffsetY = 8.0f;
		break;

	case SeedType::SEED_ZOMBIE_NORMAL:
	case SeedType::SEED_ZOMBIE_TRAFFIC_CONE:
	case SeedType::SEED_ZOMBIE_PAIL:
		aScale = 0.35f;
		aOffsetX = -3.0f;
		aOffsetY = -7.0f;
		break;

	case SeedType::SEED_ZOMBIE_DANCER:
		aScale = 0.375f;
		aOffsetX = -19.0f;
		aOffsetY = -40.0f;
		break;

	case SeedType::SEED_ZOMBIE_POLEVAULTER:
		aScale = 0.35f;
		aOffsetX = -8.0f;
		aOffsetY = -12.0f;
		break;

	case SeedType::SEED_ZOMBIE_LADDER:
	case SeedType::SEED_ZOMBIE_DIGGER:
	case SeedType::SEED_ZOMBIE_SCREEN_DOOR:
	case SeedType::SEED_ZOMBIE_POGO:
		aScale = 0.35f;
		aOffsetX = -3.0f;
		aOffsetY = -10.0f;
		break;

	case SeedType::SEED_ZOMBIE_BUNGEE:
		aScale = 0.3f;
		aOffsetX = 1.0f;
		aOffsetY = -1.0f;
		break;

	case SeedType::SEED_ZOMBIE_FOOTBALL:
		aScale = 0.33f;
		aOffsetX = -7.0f;
		aOffsetY = -9.0f;
		break;

	case SeedType::SEED_ZOMBIE_BALLOON:
		aScale = 0.35f;
		aOffsetX = -3.0f;
		aOffsetY = -5.0f;
		break;

	case SeedType::SEED_ZOMBIE_IMP:
		aScale = 0.4f;
		aOffsetX = -12.0f;
		aOffsetY = -17.0f;
		break;

	case SeedType::SEED_ZOMBONI:
		aScale = 0.23f;
		aOffsetX = 12.0f;
		aOffsetY = 3.0f;
		break;

	case SeedType::SEED_ZOMBIE_GARGANTUAR:
		aScale = 0.23f;
		aOffsetX = 4.0f;
		aOffsetY = 3.0f;
		break;

	case SeedType::SEED_BEGHOULED_BUTTON_SHUFFLE:
	case SeedType::SEED_BEGHOULED_BUTTON_CRATER:
	case SeedType::SEED_SLOT_MACHINE_SUN:
	case SeedType::SEED_SLOT_MACHINE_DIAMOND:
	case SeedType::SEED_ZOMBIQUARIUM_SNORKLE:
	case SeedType::SEED_ZOMBIQUARIUM_TROPHY:
		aDrawSeedInMiddle = false;
		break;
	default:
		break;
	}
	if (theUseLocalBoardArt && ((LawnApp*)gSexyAppBase)->mGameMode == GameMode::GAMEMODE_CHALLENGE_BIG_TIME)
	{
		if (aSeedType == SeedType::SEED_WALLNUT || aSeedType == SeedType::SEED_SUNFLOWER || aSeedType == SeedType::SEED_MARIGOLD)
		{
			aOffsetX = 16.0f;
			aOffsetY = 34.0f;
		}
	}
	if (aSeedType == SeedType::SEED_GIANT_WALLNUT)
	{
		aScale *= 0.75f;
		aOffsetX = 52.0f;
		aOffsetY = 58.0f;
	}
	aOffsetX = g->mScaleX * aOffsetX;
	aOffsetY = g->mScaleY * (aOffsetY + 1.0f);
	if (aDrawSeedInMiddle)
	{
		SeedPacketDrawSeed(g, x, y, theSeedType, theImitaterType, aOffsetX, aOffsetY, aScale);
	}

	if (thePocketTick >= 0)
		DrawPocketSlotLight(g, FloatRoundToInt(x), FloatRoundToInt(y), thePocketTick, thePocketDim);

	if (thePercentDark > 0.0f)
	{
		int aDarknessHeight = FloatRoundToInt(68.0f * thePercentDark) + 2;
		Graphics aPlantG(*g);
		aPlantG.SetColor(Color(64, 64, 64, 255));
		aPlantG.SetColorizeImages(true);
		aPlantG.ClipRect(x, y, SEED_PACKET_WIDTH, aDarknessHeight);
		PvzpDrawImageCelScaledF(&aPlantG, Sexy::IMAGE_SEEDS, x, y, aPacketBackground, 0, aPlantG.mScaleX, aPlantG.mScaleY);
		if (aDrawSeedInMiddle)
		{
			SeedPacketDrawSeed(&aPlantG, x, y, theSeedType, theImitaterType, aOffsetX, aOffsetY, aScale);
		}
	}

	if (theDrawCost)
	{
		std::string aCostStr;
		if (theCostOverride >= 0)
			aCostStr = std::to_string(theCostOverride + theExtraCost);
		else if (theExtraCost)
		{
			aCostStr = std::to_string(gLawnApp->mBoard->GetCurrentPlantCost(theSeedType, theImitaterType) + theExtraCost);
		}
		else if (gLawnApp->mBoard && gLawnApp->mBoard->PlantUsesAcceleratedPricing(aSeedType))
		{
			if (theUseCurrentCost)
			{
				aCostStr = std::to_string(gLawnApp->mBoard->GetCurrentPlantCost(theSeedType, theImitaterType));
			}
			else
			{
				aCostStr = std::format("{}+", Plant::GetCost(theSeedType, theImitaterType));
			}
		}
		else
		{
			aCostStr = std::to_string(Plant::GetCost(theSeedType, theImitaterType));
		}

		_Font* aTextFont = Sexy::FONT_PICO129;
		int aTextOffsetX = 32 - aTextFont->StringWidth(aCostStr);
		int aTextOffsetY = aTextFont->GetAscent() + 54;
		if (g->mScaleX == 1.0f && g->mScaleY == 1.0f)
		{
			PvzpDrawString(g, aCostStr, x + aTextOffsetX, y + aTextOffsetY, aTextFont, Color::Black, DS_ALIGN_LEFT);
		}
		else
		{
			SexyMatrix3 aMatrix;
			PvzpScaleTransformMatrix(aMatrix,
				x + aTextOffsetX * g->mScaleX + g->mTransX,
				y + aTextOffsetY * g->mScaleY + g->mTransY,
				g->mScaleX, g->mScaleY);
			if (g->mScaleX > 1.8f)
			{
				g->SetLinearBlend(false);
			}
			PvzpDrawStringMatrix(g, aTextFont, aMatrix, aCostStr, Color::Black);
			g->SetLinearBlend(true);
		}
	}

	g->SetColorizeImages(false);
}

void DrawExtZombieCardPortrait(Graphics* g, ZombieType theZombieType, float x, float y, float width, float height, bool theSilhouette)
{
	if (!g || width <= 0.0f || height <= 0.0f)
		return;

	Graphics aPortraitG(*g);
	aPortraitG.ClipRect(
		FloatRoundToInt(x),
		FloatRoundToInt(y),
		FloatRoundToInt(width * g->mScaleX),
		FloatRoundToInt(height * g->mScaleY));
	if (theSilhouette)
	{
		aPortraitG.SetColor(Color(0, 0, 0, 40));
		aPortraitG.SetColorizeImages(true);
	}

	if (Sexy::MemoryImage* img = ExtensionPlants::GetExtZombieCardImage(theZombieType);
		img && img->mWidth > 0 && img->mHeight > 0)
	{
		const float fit = std::min(
			width / static_cast<float>(img->mWidth),
			height / static_cast<float>(img->mHeight));
		const float drawX = x + (width - static_cast<float>(img->mWidth) * fit) * 0.5f * g->mScaleX;
		const float drawY = y + (height - static_cast<float>(img->mHeight) * fit) * 0.5f * g->mScaleY;
		PvzpDrawImageScaledF(&aPortraitG, img, drawX, drawY, fit * g->mScaleX, fit * g->mScaleY);
	}
	else if (gLawnApp && gLawnApp->mReanimatorCache)
	{
		// Safe fallback when ext_zombies.pak or card PNG is unavailable.
		const float fbScale = (width / 144.0f) * g->mScaleX;
		aPortraitG.Translate(FloatRoundToInt(x), FloatRoundToInt(y));
		aPortraitG.mScaleX = fbScale;
		aPortraitG.mScaleY = fbScale;
		gLawnApp->mReanimatorCache->DrawCachedZombie(&aPortraitG, -4.0f * fbScale, -12.0f * fbScale, ZOMBIE_NORMAL);
	}
	aPortraitG.SetColorizeImages(false);
}

void DrawExtZombieSeedPacket(Graphics* g, float x, float y, ZombieType theZombieType, int theCost, float thePercentDark, int theGrayness, bool theDrawCost, bool theUsePurpleBack)
{
	if (!g)
		return;
	if (theGrayness != 255)
	{
		g->SetColor(Color(theGrayness, theGrayness, theGrayness));
		g->SetColorizeImages(true);
	}
	else if (thePercentDark > 0.0f)
	{
		g->SetColor(Color(128, 128, 128, 255));
		g->SetColorizeImages(true);
	}

	const int aPacketBackground = theUsePurpleBack ? 1 : 2;
	PvzpDrawImageCelScaledF(g, Sexy::IMAGE_SEEDS, x, y, aPacketBackground, 0, g->mScaleX, g->mScaleY);
	DrawExtZombieCardPortrait(g, theZombieType, x + 3.0f * g->mScaleX, y + 4.0f * g->mScaleY, 44.0f, 46.0f, false);

	if (thePercentDark > 0.0f)
	{
		const int aDarknessHeight = FloatRoundToInt(68.0f * thePercentDark) + 2;
		Graphics aDarkG(*g);
		aDarkG.SetColor(Color(64, 64, 64, 255));
		aDarkG.SetColorizeImages(true);
		aDarkG.ClipRect(FloatRoundToInt(x), FloatRoundToInt(y),
			FloatRoundToInt(SEED_PACKET_WIDTH * g->mScaleX),
			FloatRoundToInt(aDarknessHeight * g->mScaleY));
		PvzpDrawImageCelScaledF(&aDarkG, Sexy::IMAGE_SEEDS, x, y, aPacketBackground, 0, aDarkG.mScaleX, aDarkG.mScaleY);
		DrawExtZombieCardPortrait(&aDarkG, theZombieType, x + 3.0f * aDarkG.mScaleX, y + 4.0f * aDarkG.mScaleY, 44.0f, 46.0f, false);
	}

	if (theDrawCost && Sexy::FONT_PICO129)
	{
		const std::string aCostStr = std::to_string(std::max(0, theCost));
		_Font* aTextFont = Sexy::FONT_PICO129;
		const int aTextOffsetX = 32 - aTextFont->StringWidth(aCostStr);
		const int aTextOffsetY = aTextFont->GetAscent() + 54;
		if (g->mScaleX == 1.0f && g->mScaleY == 1.0f)
		{
			PvzpDrawString(g, aCostStr, x + aTextOffsetX, y + aTextOffsetY, aTextFont, Color::Black, DS_ALIGN_LEFT);
		}
		else
		{
			SexyMatrix3 aMatrix;
			PvzpScaleTransformMatrix(aMatrix,
				x + aTextOffsetX * g->mScaleX + g->mTransX,
				y + aTextOffsetY * g->mScaleY + g->mTransY,
				g->mScaleX, g->mScaleY);
			if (g->mScaleX > 1.8f)
				g->SetLinearBlend(false);
			PvzpDrawStringMatrix(g, aTextFont, aMatrix, aCostStr, Color::Black);
			g->SetLinearBlend(true);
		}
	}

	g->SetColorizeImages(false);
}

int SeedPacket::CooldownTenths() const
{
	if (mPacketType == SEED_NONE || !mRefreshing || (mMaxCharges == 2 ? mCharges > 0 : mActive))
		return 0;
	// Round up so the display never reads 0.0 while the slot is still cooling down.
	const int remaining = std::max(0, mRefreshTime - mRefreshCounter);
	return remaining / 10 + (remaining % 10 != 0);
}

void DrawSeedStarBadge(Graphics* g, int x, int y, int stars, bool locked)
{
	if (stars <= 0 || !IMAGE_PROJECTILE_STAR)
		return;
	Graphics card(*g);
	x += locked ? 15 : 3;
	PvzpDrawImageScaledF(&card, IMAGE_PROJECTILE_STAR, x, y + 3, 0.4f, 0.4f);
	if (_Font* aFont = RelaySlateUi::HudFont(11))
		PvzpDrawString(&card, std::to_string(stars), x + 10, y + 12,
			aFont, Color(255, 236, 151), DS_ALIGN_LEFT);
}

void DrawSeedCooldown(Graphics* g, int x, int y, int tenths)
{
	if (tenths <= 0)
		return;
	const auto text = std::to_string(tenths / 10) + "." + std::to_string(tenths % 10);
	const int center = x + SEED_PACKET_WIDTH / 2;
	const int baseline = y + SEED_PACKET_HEIGHT / 2 + 1; // shifted up 4px to avoid overlapping sun price
	BattleHud::DrawOutlinedString(g, text, center, baseline, FONT_CONTINUUMBOLD14, Color::White, 1);
}

void SeedPacket::Draw(Graphics* g, const RelaySyncV2::SeedSlotDelta* remote, unsigned tick)
{
	using namespace RelaySyncV2;
	const bool playing = remote || mApp->mGameScene == SCENE_PLAYING;
	if (!remote) tick = mBoard->mMainCounter;
	const bool aMagazine = mMaxCharges == 2 && playing;
	if (aMagazine && (remote ? (remote->flags & SlotHeld) != 0 : mBoard->mCursorObject->mCursorType == CursorType::CURSOR_TYPE_PLANT_FROM_BANK &&
		mBoard->mCursorObject->mSeedBankIndex == mIndex))
		return;
	float aPercentDark = 0.0f;
	if (mMaxCharges == 2 ? mCharges == 0 : !mActive)
	{
		if (mRefreshTime == 0)
		{
			aPercentDark = 1.0f;
		}
		else
		{
			aPercentDark = static_cast<float>(mRefreshTime - mRefreshCounter) / static_cast<float>(mRefreshTime);
		}
	}

	if (mSlotMachineCountDown > 0)
	{
		int aOffsetY = FloatRoundToInt(-mHeight * mSlotMachiningPosition);

		Graphics aClipG(*g);
		aClipG.ClipRect(0, 0, mWidth, mHeight);

		DrawSeedPacket(&aClipG, 0.0f, aOffsetY, mPacketType, SeedType::SEED_NONE, 0.0f, 128, false, false);
		DrawSeedPacket(&aClipG, 0.0f, mHeight + aOffsetY, mSlotMachiningNextSeed, SeedType::SEED_NONE, 0.0f, 128, false, false);
	}
	else
	{
		SeedType aUseSeedType = mPacketType;
		if (mPacketType == SeedType::SEED_IMITATER && mImitaterType != SeedType::SEED_NONE)
		{
			aUseSeedType = mImitaterType;
		}

		bool aDrawCost = true;
		if (!remote && (mBoard->HasConveyorBeltSeedBank() || mApp->IsSlotMachineLevel()))
		{
			aDrawCost = false;
		}
		const auto* aRelay = mApp->mRelay.get();
		const int aGiftTarget = !remote && aRelay ? aRelay->SpectatorTarget() : 0;
		const bool aSlotMachine = remote ? (remote->flags & SlotMachine) != 0 : GetRelaySlotMachineBonus().slotCount > 0;
		const int aPocketTick = !remote && !aSlotMachine && mIndex == mBoard->BonusSlotIndex() ? mBoard->mMainCounter : -1;
		const bool aPocketDim = !remote && mApp->mGameScene == SCENE_PLAYING &&
			(aPercentDark > 0.0f || !mBoard->CanTakeSunMoney(PlantingCost(), mBoard->IsCoopHost() ? mIndex % 2 : 0));

		int aGrayness = 255;
		if (remote)
			aGrayness = (remote->flags & SlotDim) ? 128 : 255;
		else if (aGiftTarget)
		{
			aGrayness = aRelay->CanGiftPlant(*mBoard, aGiftTarget, mIndex) ? 255 : 128;
		}
		else if ((mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED && !mActive) ||
			(mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED_TWIST && !mActive))
		{
			aGrayness = 64;
		}
		else if (mApp->mGameScene != GameScenes::SCENE_PLAYING)
		{
			aGrayness = mBoard->mSeedBank->mCutSceneDarken;
			aPercentDark = 0.0f;
		}
		else if (mBoard->mTutorialState == TutorialState::TUTORIAL_LEVEL_1_PICK_UP_PEASHOOTER && mBoard->mTutorialTimer == -1 && mPacketType == SeedType::SEED_PEASHOOTER)
		{
			aGrayness = GetFlashingColor(mBoard->mMainCounter, 75).mRed;
		}
		else if (mBoard->mTutorialState == TutorialState::TUTORIAL_LEVEL_2_PICK_UP_SUNFLOWER && mPacketType == SeedType::SEED_SUNFLOWER)
		{
			aGrayness = GetFlashingColor(mBoard->mMainCounter, 75).mRed;
		}
		else if (mBoard->mTutorialState == TutorialState::TUTORIAL_MORESUN_PICK_UP_SUNFLOWER && mPacketType == SeedType::SEED_SUNFLOWER)
		{
			aGrayness = GetFlashingColor(mBoard->mMainCounter, 75).mRed;
		}
		else if (mBoard->mTutorialState == TutorialState::TUTORIAL_WHACK_A_ZOMBIE_PICK_SEED)
		{
			aGrayness = GetFlashingColor(mBoard->mMainCounter, 75).mRed;
		}
		else if (mApp->mEasyPlantingCheat)
		{
			aPercentDark = 0.0f;
		}
		else if ((aDrawCost && !mBoard->CanTakeSunMoney(PlantingCost(), mBoard->IsCoopHost() ? mIndex % 2 : 0)) ||
			aPercentDark > 1.0f || !PlantingRequirementsMet())
		{
			aGrayness = 128;
		}

		const bool prepLocked = !remote && !aGiftTarget && mBoard->IsRelayScorePrep() && ScoreModeRules::IsPrepLockedInstantCard(aUseSeedType);
		if (prepLocked)
			aPercentDark = 0.0f;
		if (mSlotMachineFlipTicks > 0)
		{
			Graphics aReel(*g);
			aReel.ClipRect(mOffsetX, 0, mWidth, mHeight);
			const int anOffsetY = RelaySlotMachineFlipOffset();
			DrawSeedPacket(&aReel, mOffsetX, anOffsetY - mHeight, mSlotMachinePreviousSeed, mSlotMachinePreviousImitater,
				aPercentDark, aGrayness, aDrawCost, true);
			DrawSeedPacket(&aReel, mOffsetX, anOffsetY, mPacketType, mImitaterType, aPercentDark, aGrayness, aDrawCost, true,
				aGiftTarget && !aRelay->IsInScorePrep() ? RelayClient::PlantGiftFee : 0, PlantingCost(!aGiftTarget));
		}
		else
		{
			if (aMagazine)
				DrawMagazineCardBack(g, mOffsetX, 0, mPacketType, mImitaterType, mCharges, mMagazineSlideTicks, mMagazineBurstTicks);
			DrawSeedPacket(g, mOffsetX, aMagazine && mMagazineBurstTicks > 14 ? -1.0f : 0.0f,
				mPacketType, mImitaterType, aPercentDark, aGrayness, aDrawCost, true,
				aGiftTarget && !aRelay->IsInScorePrep() ? RelayClient::PlantGiftFee : 0, remote ? remote->cost : PlantingCost(!aGiftTarget), aMagazine, false, !remote, aPocketTick, aPocketDim);
		}
		DrawRelaySeedPacketEffects(g, mOffsetX, 0, tick,
			remote ? (remote->flags & SlotChosen) != 0 : mBoard->ChosenSlotBonusPercent(mIndex) > 0,
			aSlotMachine, aSlotMachine && mSlotMachineJackpot);
		if (aMagazine)
			DrawMagazineDetails(g, mOffsetX, 0, tick, mCharges, MagazineProgress(), mMagazineBurstTicks);
		if (prepLocked)
		{
			Graphics overlay(*g);
			overlay.SetColor(Color(14, 18, 26, 128));
			overlay.FillRect(mOffsetX, 0, mWidth, mHeight);
			overlay.SetColor(Color(14, 18, 26, 190));
			overlay.FillRect(mOffsetX, mHeight / 2 - 10, mWidth, 20);
			RelaySlateUi::DrawTextClipped(&overlay, mApp->GetString("RELAY_SCORE_PREP_UNLOCK", "On start"),
				RelaySlateUi::HudFont(10), Color(255, 231, 163), {mOffsetX, 0, mWidth, mHeight}, DS_ALIGN_CENTER, true);
		}
		else if (playing)
			DrawSeedCooldown(g, mOffsetX, 0, CooldownTenths());
		const bool aCoopGiftBank = !remote && aGiftTarget && mBoard->IsCoopHost();
		const bool aLocked = !remote && (!mBoard->IsCoopHost() || aCoopGiftBank) &&
			mIndex == mBoard->StageLockedSlot(mBoard->mSeedBank->mNumPackets) &&
			mBoard->IsStageLockedSeed(mPacketType);
		if (remote || (!mApp->IsIZombieLevel() &&
			(!mBoard->IsCoopHost() || aCoopGiftBank) && mSlotMachineFlipTicks == 0))
			DrawSeedStarBadge(g, mOffsetX, 0,
				remote ? remote->stars : (aCoopGiftBank ? mBoard->CoopStarLevel(mPacketType, 0) : mBoard->ActivePlantStarLevel(mPacketType)),
				aLocked);
		if (aLocked && mSlotMachineFlipTicks == 0 && IMAGE_LOCK)
			PvzpDrawImageScaledF(g, IMAGE_LOCK, mOffsetX + 3, 3,
				12.0f / IMAGE_LOCK->GetWidth(), 12.0f / IMAGE_LOCK->GetHeight());
	}
}

static void DrawMagazineCount(Graphics* g, int x, int baseline, int charges, const Color& color)
{
	g->SetColor(color);
	g->DrawLine(x - 5, baseline - 6, x - 1, baseline - 2);
	g->DrawLine(x - 5, baseline - 2, x - 1, baseline - 6);
	PvzpDrawString(g, charges == 2 ? "2" : "1", x + 1, baseline, FONT_PICO129, color, DS_ALIGN_LEFT);
}

void DrawMagazineBase(Graphics* g, int x, int y)
{
	Graphics plate(*g);
	plate.Translate(x, y);
	constexpr int w = SEED_PACKET_WIDTH, h = SEED_PACKET_HEIGHT;
	plate.SetColor(Color(58, 53, 48));
	plate.FillRect(-3, -3, w + 6, h + 6);
	plate.SetColor(Color(32, 25, 20));
	plate.DrawRect(-1, -1, w + 1, h + 1);
	plate.SetColor(Color(144, 117, 70));
	plate.DrawRect(-2, -2, w + 3, h + 3);
	for (int rx : {-3, w + 1})
		for (int ry : {-3, h + 1})
		{
			plate.SetColor(Color(28, 23, 16));
			plate.FillRect(rx + 1, ry + 1, 2, 2);
			plate.SetColor(Color(212, 175, 55));
			plate.FillRect(rx, ry, 2, 2);
		}
	DrawMagazineCount(&plate, w / 2, h / 2 + 4, 2, Color(182, 160, 112, 155));
}

void DrawMagazineCardBack(Graphics* g, int x, int y, SeedType seed, SeedType imitater, int charges, int slide, int burst)
{
	if (charges < 2 && slide <= 0)
		return;
	const int offset = charges == 2 ? 4 : (4 * slide * slide + 224) / 225;
	Graphics back(*g);
	back.ClipRect(x, y - 4, SEED_PACKET_WIDTH + 4, SEED_PACKET_HEIGHT);
	DrawSeedPacket(&back, x + offset, y - offset - (burst > 14 ? 1 : 0), seed, imitater, 0.0f, 217, false, false);
}

void DrawMagazineDetails(Graphics* g, int x, int y, unsigned tick, int charges, int progress, int burst)
{
	Graphics frame(*g);
	frame.Translate(x, y);
	constexpr int w = SEED_PACKET_WIDTH, h = SEED_PACKET_HEIGHT;
	frame.SetColor(Color(139, 101, 8));
	frame.DrawRect(-1, -1, w + 1, h + 1);
	frame.SetColor(Color(255, 215, 0));
	frame.DrawRect(2, 2, w - 5, h - 5);
	if (charges == 1)
	{
		frame.SetColor(Color(51, 40, 24));
		frame.FillRect(3, 16, 3, h - 22);
		const int fill = (h - 22) * progress / 100;
		frame.SetColor(Color(249, 211, 89));
		frame.FillRect(3, h - 6 - fill, 3, fill);
	}
	else if (charges == 2)
	{
		const int pulse = std::abs(static_cast<int>(tick % 100) - 50);
		frame.SetColor(Color(255, 212, 89, 22 + pulse));
		frame.DrawRect(-2, -2, w + 3, h + 3);
	}
	if (charges > 0)
	{
		frame.SetColor(Color(170, 132, 61));
		frame.FillRect(w - 16, 3, 12, 13);
		frame.FillRect(w - 17, 5, 14, 9);
		frame.SetColor(Color(47, 34, 21));
		frame.FillRect(w - 15, 4, 10, 11);
		frame.FillRect(w - 16, 6, 12, 7);
		DrawMagazineCount(&frame, w - 10, 13, charges, charges == 2 ? Color(255, 215, 0) : Color::White);
	}
	if (burst > 0)
	{
		frame.SetColor(Color(255, 216, 97, burst * 12));
		const int spread = (20 - burst) / 3;
		for (int i = 0; i < 8; ++i)
		{
			const int sx = i % 2 == 0 ? 2 - spread : w - 3 + spread;
			const int sy = 7 + i / 2 * 16;
			frame.FillRect(sx - 1, sy, 3, 1);
			frame.FillRect(sx, sy - 1, 1, 3);
		}
	}
}

void DrawRelaySeedPacketEffects(Graphics* graphics, int x, int y, unsigned tick, bool chosen, bool slotMachine, bool jackpot)
{
	if (!chosen && !slotMachine && !jackpot)
		return;
	Graphics translated(*graphics);
	translated.Translate(x, y);
	Graphics* g = &translated;
	if (chosen)
	{
		Graphics aEffect(*g);
		aEffect.ClipRect(0, 0, SEED_PACKET_WIDTH, SEED_PACKET_HEIGHT);
		aEffect.SetColor(Color(106, 16, 9));
		aEffect.DrawRect(0, 0, SEED_PACKET_WIDTH - 1, SEED_PACKET_HEIGHT - 1);
		aEffect.SetColor(Color(255, 65, 38));
		aEffect.DrawRect(0 + 1, 1, SEED_PACKET_WIDTH - 3, SEED_PACKET_HEIGHT - 3);

		// Keep the embers along the edges so the plant, price and recharge shading stay readable.
		constexpr int anEmberLifetime = 92;
		for (int i = 0; i < 8; ++i)
		{
			const int anAge = static_cast<int>((tick + i * 21) % anEmberLifetime);
			const int aDrift = (anAge / 9 + i * 3) % 5;
			const int anX = 0 + (i % 2 == 0 ? 2 + aDrift : SEED_PACKET_WIDTH - 4 - aDrift);
			const int aY = SEED_PACKET_HEIGHT - 6 - anAge * (SEED_PACKET_HEIGHT - 10) / anEmberLifetime;
			const int anAlpha = 230 - anAge * 200 / anEmberLifetime;
			aEffect.SetColor(Color(255, 61, 18, anAlpha / 2));
			aEffect.FillRect(anX - 1, aY - 1, 4, 5);
			aEffect.SetColor(Color(255, 196 - anAge, 50, anAlpha));
			aEffect.FillRect(anX, aY, 2, 3);
		}
	}
	if (jackpot)
	{
		const int aPulse = 155 + 100 * std::abs(static_cast<int>(tick % 40) - 20) / 20;
		g->SetColor(Color(255, aPulse, 32));
		g->DrawRect(0, 0, SEED_PACKET_WIDTH - 1, SEED_PACKET_HEIGHT - 1);
		g->DrawRect(1, 1, SEED_PACKET_WIDTH - 3, SEED_PACKET_HEIGHT - 3);
		PvzpDrawString(g, "777", SEED_PACKET_WIDTH / 2, 13, FONT_PICO129, Color(255, 234, 92), DS_ALIGN_CENTER);
	}
	if (slotMachine)
	{
		Graphics aRibbon(*g);
		const std::array aColors = {Color(255, 99, 126), Color(252, 202, 91), Color(99, 215, 171), Color(123, 165, 255)};
		aRibbon.SetColor(Color(53, 33, 62));
		aRibbon.DrawRect(0 + 2, 2, SEED_PACKET_WIDTH - 5, SEED_PACKET_HEIGHT - 5);
		const int aSideLength = SEED_PACKET_HEIGHT - 4;
		const int aPerimeter = 2 * (SEED_PACKET_WIDTH + aSideLength);
		const int aColorCount = static_cast<int>(aColors.size());
		const int aPhase = static_cast<int>(tick % aPerimeter);
		int anEdgeStart = 0;
		for (int anEdge = 0; anEdge < 4; ++anEdge)
		{
			const int anEdgeLength = anEdge % 2 == 0 ? SEED_PACKET_WIDTH : aSideLength;
			for (int anOffset = 0; anOffset < anEdgeLength;)
			{
				const int aPosition = (anEdgeStart + anOffset + aPerimeter - aPhase) % aPerimeter;
				const int aColorIndex = aPosition * aColorCount / aPerimeter;
				const int aColorEnd = ((aColorIndex + 1) * aPerimeter + aColorCount - 1) / aColorCount;
				const int aLength = std::min(anEdgeLength - anOffset, aColorEnd - aPosition);
				aRibbon.SetColor(aColors[aColorIndex]);
				switch (anEdge)
				{
				case 0: aRibbon.FillRect(0 + anOffset, 0, aLength, 2); break;
				case 1: aRibbon.FillRect(0 + SEED_PACKET_WIDTH - 2, 2 + anOffset, 2, aLength); break;
				case 2: aRibbon.FillRect(0 + SEED_PACKET_WIDTH - anOffset - aLength, SEED_PACKET_HEIGHT - 2, aLength, 2); break;
				case 3: aRibbon.FillRect(0, SEED_PACKET_HEIGHT - 2 - anOffset - aLength, 2, aLength); break;
				}
				anOffset += aLength;
			}
			anEdgeStart += anEdgeLength;
		}
	}
}

bool SeedPacket::CanPickUp()
{
	if (mBoard->mPaused || mApp->mGameScene != GameScenes::SCENE_PLAYING || mPacketType == SeedType::SEED_NONE)
	{
		return false;
	}

	if (mApp->IsSlotMachineLevel())
	{
		return false;
	}

	if (mBoard->IsRelayScorePrep())
	{
		if (mApp->mRelay && mApp->mRelay->GetRoom().prepSelfReady)
			return false;
		const SeedType aEffective = mPacketType == SEED_IMITATER && mImitaterType != SEED_NONE ? mImitaterType : mPacketType;
		if (ScoreModeRules::IsPrepLockedInstantCard(aEffective))
			return false;
	}

	if (!mApp->mEasyPlantingCheat)
	{
		if (!mActive)
		{
			return false;
		}

		int aCost = PlantingCost();
		if (!mBoard->CanTakeSunMoney(aCost) && !mBoard->HasConveyorBeltSeedBank())
		{
			return false;
		}

		if (!PlantingRequirementsMet())
		{
			return false;
		}
	}

	return true;
}

void SeedPacket::MouseDown([[maybe_unused]] int x, [[maybe_unused]] int y, [[maybe_unused]] int theClickCount)
{
	if (mBoard->mPaused || mApp->mGameScene != GameScenes::SCENE_PLAYING || mPacketType == SeedType::SEED_NONE)
	{
		return;
	}

	const bool aPartnerSlot = mBoard->IsCoopHost() && RelayCoop::SlotOwner(mIndex) == RelayCoop::Role::P2;
	if (aPartnerSlot && !mBoard->CoopPartnerTakeover())
		return;

	if (mApp->IsSlotMachineLevel())
	{
		if (!mBoard->mAdvice->IsBeingDisplayed())
		{
			mBoard->DisplayAdvice("[ADVICE_SLOT_MACHINE_PULL]", MessageStyle::MESSAGE_STYLE_HINT_TALL_FAST, AdviceType::ADVICE_NONE);
		}
		mBoard->mChallenge->mSlotMachineRollCount = std::min(mBoard->mChallenge->mSlotMachineRollCount, 2);
		return;
	}

	SeedType aUseSeedType = mPacketType;
	if (mPacketType == SeedType::SEED_IMITATER && mImitaterType != SeedType::SEED_NONE)
	{
		aUseSeedType = mImitaterType;
	}

	if (mBoard->IsRelayScorePrep())
	{
		if (mApp->mRelay && mApp->mRelay->GetRoom().prepSelfReady)
		{
			mApp->PlaySample(SOUND_BUZZER);
			return;
		}
		if (ScoreModeRules::IsPrepLockedInstantCard(aUseSeedType))
		{
			mApp->PlaySample(SOUND_BUZZER);
			mBoard->DisplayAdvice(
				mApp->GetString("RELAY_SCORE_PREP_LOCKED_CARD", "Instant and ash plants are locked during Prep"),
				MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_NONE);
			return;
		}
	}

	if (!mApp->mEasyPlantingCheat)
	{
		if (!mActive)
		{
			mApp->PlaySample(SOUND_BUZZER);
			if (mApp->IsFirstTimeAdventureMode() && mBoard->mLevel == 1 && mBoard->mHelpDisplayed[AdviceType::ADVICE_CLICK_ON_SUN])
			{
				mBoard->DisplayAdvice("[ADVICE_SEED_REFRESH]", MessageStyle::MESSAGE_STYLE_TUTORIAL_LEVEL1, AdviceType::ADVICE_SEED_REFRESH);
			}
			return;
		}

		int aCost = PlantingCost();
		if (!mBoard->CanTakeSunMoney(aCost, aPartnerSlot ? 1 : 0) && !mBoard->HasConveyorBeltSeedBank())
		{
			mApp->PlaySample(SOUND_BUZZER);
			mBoard->mOutOfMoneyCounter = 70;
			if (mApp->IsFirstTimeAdventureMode() && mBoard->mLevel == 1 && mBoard->mHelpDisplayed[AdviceType::ADVICE_CLICK_ON_SUN])
			{
				mBoard->DisplayAdvice("[ADVICE_CANT_AFFORD_PLANT]", MessageStyle::MESSAGE_STYLE_TUTORIAL_LEVEL1, AdviceType::ADVICE_CANT_AFFORD_PLANT);
			}
			return;
		}

		if (!PlantingRequirementsMet())
		{
			mApp->PlaySample(SOUND_BUZZER);
			switch (aUseSeedType)
			{
			case SeedType::SEED_GOLD_MAGNET:
				mBoard->DisplayAdvice("[ADVICE_PLANT_NEEDS_MAGNETSHROOM]", MessageStyle::MESSAGE_STYLE_HINT_LONG, AdviceType::ADVICE_PLANT_NEEDS_MAGNETSHROOM);
				break;
			default:
				PVZP_ASSERT(false);
				break;
			}

			return;
		}
	}

	mBoard->ClearAdvice(AdviceType::ADVICE_CANT_AFFORD_PLANT);
	mBoard->ClearAdvice(AdviceType::ADVICE_PLANT_NEEDS_REPEATER);
	mBoard->ClearAdvice(AdviceType::ADVICE_PLANT_NEEDS_MELONPULT);
	mBoard->ClearAdvice(AdviceType::ADVICE_PLANT_NEEDS_SUNFLOWER);
	mBoard->ClearAdvice(AdviceType::ADVICE_PLANT_NEEDS_KERNELPULT);
	mBoard->ClearAdvice(AdviceType::ADVICE_PLANT_NEEDS_SPIKEWEED);
	mBoard->ClearAdvice(AdviceType::ADVICE_PLANT_NEEDS_MAGNETSHROOM);
	mBoard->ClearAdvice(AdviceType::ADVICE_PLANT_NEEDS_FUMESHROOM);
	mBoard->ClearAdvice(AdviceType::ADVICE_PLANT_NEEDS_LILYPAD);

	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED || mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED_TWIST)
	{
		mBoard->mChallenge->BeghouledPacketClicked(this);
	}
	else if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZOMBIQUARIUM)
	{
		mBoard->mChallenge->ZombiquariumPacketClicked(this);
	}
	else
	{
		mBoard->mCursorObject->mType = mPacketType;
		mBoard->mCursorObject->mImitaterType = mImitaterType;
		mBoard->mCursorObject->mCursorType = CursorType::CURSOR_TYPE_PLANT_FROM_BANK;
		mBoard->mCursorObject->mSeedBankIndex = mIndex;
		mBoard->mCoopGrabbedSlotVersion = mCoopSlotVersion;
		mApp->PlaySample(SOUND_SEEDLIFT);

		if (mBoard->mTutorialState == TutorialState::TUTORIAL_LEVEL_1_PICK_UP_PEASHOOTER)
		{
			mBoard->SetTutorialState(TutorialState::TUTORIAL_LEVEL_1_PLANT_PEASHOOTER);
		}
		else if (mBoard->mTutorialState == TutorialState::TUTORIAL_LEVEL_2_PICK_UP_SUNFLOWER)
		{
			if (mPacketType == SeedType::SEED_SUNFLOWER)
			{
				mBoard->SetTutorialState(TutorialState::TUTORIAL_LEVEL_2_PLANT_SUNFLOWER);
			}
			else
			{
				mBoard->SetTutorialState(TutorialState::TUTORIAL_LEVEL_2_REFRESH_SUNFLOWER);
			}
		}
		else if (mBoard->mTutorialState == TutorialState::TUTORIAL_MORESUN_PICK_UP_SUNFLOWER)
		{
			if (mPacketType == SeedType::SEED_SUNFLOWER)
			{
				mBoard->SetTutorialState(TutorialState::TUTORIAL_MORESUN_PLANT_SUNFLOWER);
			}
			else
			{
				mBoard->SetTutorialState(TutorialState::TUTORIAL_MORESUN_REFRESH_SUNFLOWER);
			}
		}
		else if (mBoard->mTutorialState == TutorialState::TUTORIAL_WHACK_A_ZOMBIE_PICK_SEED || mBoard->mTutorialState == TutorialState::TUTORIAL_WHACK_A_ZOMBIE_BEFORE_PICK_SEED)
		{
			mBoard->SetTutorialState(TutorialState::TUTORIAL_WHACK_A_ZOMBIE_COMPLETED);
		}

		Deactivate();
	}
}

void SeedPacket::WasPlanted(bool thePlantedOnLawn)
{
	if (mBoard->IsCoopHost())
		++mCoopSlotVersion;
	PVZP_ASSERT(mPacketType != SeedType::SEED_NONE);

	if (mBoard->HasConveyorBeltSeedBank())
	{
		mBoard->mSeedBank->RemoveSeed(mIndex);
	}
	else if (mApp->IsSlotMachineLevel())
	{
		Deactivate();
	}
	else if ((mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND && mBoard->mChallenge->mChallengeState != ChallengeState::STATECHALLENGE_LAST_STAND_ONSLAUGHT) ||
		mBoard->IsRelayScorePrep())
	{
		mTimesUsed++;
		mActive = true;
		FlashIfReady();
	}
	else
	{
		mTimesUsed++;
		InitMagazine();
		if (mMaxCharges == 2)
		{
			if (mCharges == mMaxCharges)
			{
				StartMagazineRecharge();
				mMagazineSlideTicks = 15;
				mMagazineBurstTicks = 0;
			}
			mCharges = std::max(0, mCharges - 1);
			mActive = mCharges > 0;
			return;
		}
		const auto aBonus = GetRelaySlotMachineBonus();
		if (mApp->HasAugmentTestNoSeedCooldown())
		{
			mRefreshing = false;
			mRefreshCounter = mRefreshTime = 0;
			Activate();
		}
		else
		{
			mRefreshing = true;
			const SeedType aPlant = mPacketType == SEED_IMITATER && mImitaterType != SEED_NONE ? mImitaterType : mPacketType;
			mRefreshTime = mBoard->RelaySeedCooldown(Plant::GetRefreshTime(mPacketType, mImitaterType), aPlant,
				mPacketType == SEED_IMITATER, aBonus.cooldownReducePercent, mIndex);
		}
		if (aBonus.slotCount == 0)
			return;

		bool aGuaranteedPurple = !thePlantedOnLawn && mSlotMachineGuaranteedPurple;
		if (thePlantedOnLawn && aBonus.purplePityPlantings > 0)
		{
			auto& aPlantings = mBoard->mSeedBank->mSlotMachinePlantings;
			aGuaranteedPurple = ++aPlantings >= aBonus.purplePityPlantings;
			if (aGuaranteedPurple)
				aPlantings = 0;
		}
		RerollRelaySlotMachine(aBonus, aGuaranteedPurple);
	}
}

bool SeedPacket::MouseHitTest(int theX, int theY, HitResult* theHitResult)
{
	if (mSlotMachineCountDown > 0 || mPacketType == SeedType::SEED_NONE)
	{
		theHitResult->mObject = nullptr;
		theHitResult->mObjectType = GameObjectType::OBJECT_TYPE_NONE;
		return false;
	}

	if (theX >= mX + mOffsetX && theX < mX + mOffsetX + mWidth && theY >= mY && theY < mY + mHeight)
	{
		theHitResult->mObject = this;
		theHitResult->mObjectType = GameObjectType::OBJECT_TYPE_SEEDPACKET;
		return true;
	}

	theHitResult->mObject = nullptr;
	theHitResult->mObjectType = GameObjectType::OBJECT_TYPE_NONE;
	return false;
}

SeedBank::SeedBank()
{
	mWidth = IMAGE_SEEDBANK->GetWidth();
	mHeight = IMAGE_SEEDBANK->GetHeight();

	mNumPackets = 0;
	mConveyorBeltCounter = 0;
	mCutSceneDarken = 255;
}

void DrawRelaySunSupply(Graphics* g, int amount, int ticks)
{
	if (amount <= 0 || ticks <= 0)
		return;
	const int y = 106 - (100 - ticks) / 5;
	const int alpha = std::min(255, ticks * 12);
	const auto text = "+" + std::to_string(amount);
	PvzpDrawString(g, text, 35, y + 1, FONT_CONTINUUMBOLD14, Color(52, 35, 13, alpha), DS_ALIGN_CENTER);
	PvzpDrawString(g, text, 34, y, FONT_CONTINUUMBOLD14, Color(255, 224, 101, alpha), DS_ALIGN_CENTER);
}

void SeedBank::LoadReplica(SeedPacket& packet, const RelaySyncV2::SeedSlotDelta& slot, int count)
{
	using namespace RelaySyncV2;
	packet.mIndex = slot.slot_idx;
	packet.mX = Board::SoloPacketX(packet.mIndex, count);
	packet.mY = 8;
	packet.mPacketType = IsPlantSeed(slot.seed_type) ? static_cast<SeedType>(slot.seed_type) : SEED_NONE;
	packet.mImitaterType = IsImitaterTarget(slot.imitater_type) ? static_cast<SeedType>(slot.imitater_type) : SEED_NONE;
	packet.mActive = (slot.flags & SlotActive) != 0;
	packet.mRefreshing = (slot.flags & SlotRefreshing) != 0;
	packet.mSlotMachineJackpot = (slot.flags & SlotJackpot) != 0;
	packet.mMaxCharges = (slot.flags & SlotMagazine) ? 2 : 1;
	packet.mCharges = std::min<int>(slot.charges, packet.mMaxCharges);
	packet.mMagazineSlideTicks = slot.slide;
	packet.mMagazineBurstTicks = slot.burst;
	packet.mRefreshTime = slot.cd_total_cs;
	packet.mRefreshCounter = std::max(0, packet.mRefreshTime - slot.cd_remaining_cs);
}

void SeedBank::Draw(Graphics* g, const RelaySyncV2::EnvHudSection* remote, unsigned tick, int remoteTrophyTier)
{
	if (!remote && mBoard->mCutScene && mBoard->mCutScene->IsBeforePreloading())
	{
		return;
	}

	// The wire supports 12 slots. Keep the spare packet outside the persisted 11-slot bank.
	const int count = remote ? remote->slots->slot_count : mNumPackets;
	std::optional<SeedPacket> extra;
	if (remote && count > SEEDBANK_MAX) extra.emplace();
	auto packetAt = [&](int i) -> SeedPacket& { return i < SEEDBANK_MAX ? mSeedPackets[i] : *extra; };
	if (remote)
		for (int i = 0; i < count; ++i)
			LoadReplica(packetAt(i), remote->slots->slots[i], count);

	Graphics bankGraphics(*g);
	const auto viewportClip = g->mClipRect;
	g = &bankGraphics;
	const bool coop = !remote && mBoard->IsCoopHost();
	const bool conveyor = !remote && mBoard->HasConveyorBeltSeedBank();
	const bool slotMachine = !remote && mApp->IsSlotMachineLevel();
	const int bankX = remote ? SEED_BANK_OFFSET_X_END + CoopHudView::GetLayout(*mApp, count).SoloShift() :
		(coop ? 0 : mBoard->GetSeedBankHudX());
	g->Translate(bankX - mX, 0);
	if (!remote && mApp->mGameScene != GameScenes::SCENE_PLAYING)
	{
		g->mTransX -= mBoard->mX;
		g->mTransY -= mBoard->mY;
	}

	if (coop)
	{
		const bool choosing = mApp->mGameScene != SCENE_PLAYING;
		if (choosing || (mApp->mRelay && mApp->mRelay->SpectatorSnapshot()))
		{
			CoopHudView::DualHudDrawContext context;
			context.drawTools = false;
			context.giftBank = !choosing;
			context.localRole = RelayCoop::Role::P1;
			context.drawCards = !mBoard->mCutScene || !mBoard->mCutScene->mSeedChoosing;
			context.drawLawnCursors = false;
			context.drawProgress = false;
			CoopHudView::DrawDualHud(*mApp, g, mBoard->CoopHud(), context);
		}
		return;
	}
	if (slotMachine)
	{
		g->DrawImage(IMAGE_SUNBANK, 0, 0);
	}
	else if (conveyor)
	{
		g->DrawImage(IMAGE_CONVEYORBELT_BACKDROP, 83, 0);
		g->DrawImageCel(IMAGE_CONVEYORBELT, 90, 63, mConveyorBeltCounter / 4 % 6);
		g->SetClipRect(90, 0, 501, BOARD_HEIGHT);
	}
	else
	{
		const uint8_t aTrophyTier = remoteTrophyTier >= 0
			? static_cast<uint8_t>(std::clamp(remoteTrophyTier, 0, 2))
			: (remote ? SeedTrophyFrameStyle::ResolveSpectatorTargetTrophyTier(mApp)
					  : SeedTrophyFrameStyle::ResolveBoardSeedFrameTrophyTier(mBoard));
		Image* aBankImage = SeedTrophyFrameStyle::GetTrophyImage(IMAGE_SEEDBANK, aTrophyTier);
		int aExtraWidth = Board::SoloBankExtraWidth(count);
		Rect theSrcRect(aBankImage->mWidth - aExtraWidth - 12, 0, aExtraWidth + 12, aBankImage->mHeight);
		g->DrawImage(aBankImage, 0, 0);
		g->DrawImage(aBankImage, aBankImage->mWidth - 12, 0, theSrcRect);
		if (aTrophyTier > 0)
			SeedTrophyFrameStyle::DrawSeedBankTrophyOverlay(g, 0, 0, aBankImage->mWidth + aExtraWidth, aBankImage->mHeight, aTrophyTier);
	}

	const bool aShowShortcuts = !remote && mApp->mGameScene == GameScenes::SCENE_PLAYING && !mApp->IsSlotMachineLevel();
	const auto& aSlotKeys = mApp->mClientSettings.mSeedSlotKeys;
	if (aShowShortcuts)
		DrawRelaySunSupply(g, mBoard->mRelaySupplySun, mBoard->RelaySupplyTicks());
	if (remote || (mApp->HasActiveCombatPerks() && mApp->mGameScene == GameScenes::SCENE_PLAYING && count > 0))
	{
		for (int i = 0; i < count; ++i)
		{
			const auto& packet = packetAt(i);
			if ((remote ? packet.mMaxCharges : packet.MagazineCapacity()) == 2)
				DrawMagazineBase(g, packet.mX, packet.mY);
		}
	}
	for (int i = 0; i < count; i++)
	{
		SeedPacket* aSeedPacket = &packetAt(i);
		if ((remote || (aShowShortcuts && mApp->IsRelayRoomMatch())) && aSeedPacket->mPacketType == SEED_NONE)
		{
			Graphics aSlot(*g);
			const Rect aRect(aSeedPacket->mX + 1, aSeedPacket->mY + 1, aSeedPacket->mWidth - 2, aSeedPacket->mHeight - 2);
			aSlot.SetColor(Color(0, 0, 0, 65));
			aSlot.FillRect(aRect);
			aSlot.SetColor(Color(213, 198, 163, 110));
			aSlot.DrawRect(aRect);
		}
		if (!remote && aSeedPacket->mPacketType == SEED_NONE && i == mBoard->BonusSlotIndex() &&
			(!mBoard->mCutScene || !mBoard->mCutScene->mSeedChoosing))
			DrawPocketSlotLight(g, aSeedPacket->mX, aSeedPacket->mY, mBoard->mMainCounter, true);
		if (aSeedPacket->mPacketType != SeedType::SEED_NONE && aSeedPacket->BeginDraw(g))
		{
			aSeedPacket->Draw(g, remote ? &remote->slots->slots[i] : nullptr, tick);
			if (aShowShortcuts && (!mApp->mRelay || !mApp->mRelay->SpectatorTarget()) &&
				i < SEEDBANK_BASE_MAX && i < static_cast<int>(aSlotKeys.size()) && aSeedPacket->mSlotMachineCountDown == 0 &&
				aSeedPacket->mX + aSeedPacket->mOffsetX <= mWidth - 5)
			{
				// The tab straddles the packet's bottom edge, below the price.
				int aLabelBottom = std::min(aSeedPacket->mHeight + 7, mHeight - aSeedPacket->mY - 2);
				DrawShortcutLabel(g, mApp->GetClientShortcutLabel(aSlotKeys[i]),
					aSeedPacket->mOffsetX + aSeedPacket->mWidth - 2, aLabelBottom, aSeedPacket->mWidth - 4);
			}
			aSeedPacket->EndDraw(g);
		}
	}

	g->mClipRect = viewportClip;
	if (slotMachine && mY > -IMAGE_SEEDBANK->GetHeight())
	{
		g->DrawImage(IMAGE_SLOTMACHINE_OVERLAY, 189, -2);
	}

	if (!conveyor)
	{
		std::string aMoneyLabel = std::to_string(std::max(remote ? remote->core->sun : mBoard->mSunMoney, 0));
		Color aMoneyColor(0, 0, 0);
		if (!remote && mBoard->mOutOfMoneyCounter > 0 && mBoard->mOutOfMoneyCounter % 20 < 10)
		{
			aMoneyColor = Color(255, 0, 0);
		}

		PvzpDrawString(g, aMoneyLabel, 34, 78, FONT_CONTINUUMBOLD14, aMoneyColor, DrawStringJustification::DS_ALIGN_CENTER);
	}

}

bool SeedBank::MouseHitTest(int x, int y, HitResult* theHitResult)
{
	if (mBoard->IsCoopHost())
	{
		const auto layout = CoopHudView::GetLayout(*mApp, mNumPackets);
		for (int i = 0; i < mNumPackets; ++i)
		{
			auto& packet = mSeedPackets[i];
			if (CoopHudView::SlotRect(layout, i % 2, RelayCoop::SlotDisplayOrder(i)).Contains(x, y - mY) &&
				packet.MouseHitTest(packet.mX + packet.mOffsetX, packet.mY, theHitResult))
				return true;
		}
	}
	else
	{
		const int bankX = mBoard->GetSeedBankHudX();
		if (x - bankX <= mWidth - 5)
		{
			for (int i = 0; i < mNumPackets; ++i)
			{
				if (mSeedPackets[i].MouseHitTest(x - bankX, y - mY, theHitResult))
					return true;
			}
		}
	}

	theHitResult->mObject = nullptr;
	theHitResult->mObjectType = GameObjectType::OBJECT_TYPE_NONE;
	return false;
}

bool SeedBank::ContainsPoint(int theX, int theY)
{
	const int bankX = mBoard->GetSeedBankHudX();
	const int width = mBoard->IsCoopHost() ?
		CoopHudView::GetLayout(*mApp, mNumPackets).End() - bankX : mWidth;
	return Rect(bankX, mY, width, mHeight).Contains(theX, theY);
}

void SeedBank::AddSeed(SeedType theSeedType, bool thePlaceOnLeft)
{
	PVZP_ASSERT(mBoard->HasConveyorBeltSeedBank());
	PVZP_ASSERT(theSeedType != SeedType::SEED_NONE);

	int aNumSeeds = GetNumSeedsOnConveyorBelt();
	if (aNumSeeds == mNumPackets)
	{
		return;
	}

	SeedPacket* aSeedPacket = &mSeedPackets[aNumSeeds];
	aSeedPacket->mPacketType = theSeedType;
	aSeedPacket->mRefreshCounter = 0;
	aSeedPacket->mRefreshTime = 0;
	aSeedPacket->mRefreshing = false;
	aSeedPacket->mActive = true;
	aSeedPacket->mOffsetX = 515 - (SEED_PACKET_WIDTH + 1) * aNumSeeds;
	if (thePlaceOnLeft)
	{
		aSeedPacket->mOffsetX = 0;
	}
	if (aNumSeeds > 0)
	{
		SeedPacket* aPrevPacket = &mSeedPackets[aNumSeeds - 1];
		if (aSeedPacket->mOffsetX < aPrevPacket->mOffsetX)
		{
			aSeedPacket->mOffsetX = aPrevPacket->mOffsetX + 40;
		}
	}
}

void SeedBank::RemoveSeed(int theIndex)
{
	PVZP_ASSERT(mBoard->HasConveyorBeltSeedBank());
	PVZP_ASSERT(theIndex >= 0 && theIndex < GetNumSeedsOnConveyorBelt());

	for (int i = theIndex; i < mNumPackets; i++)
	{
		SeedPacket* aSeedPacket = &mSeedPackets[i];
		if (aSeedPacket->mPacketType == SeedType::SEED_NONE)
		{
			break;
		}

		if (i == mNumPackets - 1)
		{
			aSeedPacket->mPacketType = SeedType::SEED_NONE;
			aSeedPacket->mImitaterType = SEED_NONE;
			aSeedPacket->mOffsetX = 0;
		}
		else
		{
			SeedPacket* aNextPacket = &mSeedPackets[i + 1];
			aSeedPacket->mPacketType = aNextPacket->mPacketType;
			aSeedPacket->mImitaterType = aNextPacket->mImitaterType;
			aSeedPacket->mOffsetX = aNextPacket->mOffsetX + SEED_PACKET_WIDTH + 1;
		}

		aSeedPacket->mRefreshCounter = 0;
		aSeedPacket->mRefreshTime = 0;
		aSeedPacket->mRefreshing = false;
		aSeedPacket->mActive = true;
	}
}

int SeedBank::GetNumSeedsOnConveyorBelt()
{
	for (int i = 0; i < mNumPackets; i++)
	{
		if (mSeedPackets[i].mPacketType == SeedType::SEED_NONE)
		{
			return i;
		}
	}
	return mNumPackets;
}

int SeedBank::CountOfTypeOnConveyorBelt(SeedType theSeedType)
{
	int aCount = 0;
	for (int i = 0; i < mNumPackets; i++)
	{
		if (mSeedPackets[i].mPacketType == theSeedType)
		{
			aCount++;
		}
	}
	return aCount;
}

void SeedPacket::SetPacketType(SeedType theSeedType, SeedType theImitaterType)
{
	if (mBoard && (theSeedType == SEED_LILYPAD || theImitaterType == SEED_LILYPAD) && mBoard->HasFrozenPool())
	{
		if (theSeedType == SEED_LILYPAD) theSeedType = SEED_FLOWERPOT;
		if (theImitaterType == SEED_LILYPAD) theImitaterType = SEED_FLOWERPOT;
	}
	++mCoopSlotVersion;
	ResetRelaySlotMachine();
	mCharges = mMaxCharges = 1;
	mMagazineSlideTicks = mMagazineBurstTicks = 0;
	mPacketType = theSeedType;
	mImitaterType = theImitaterType;
	mRefreshCounter = 0;
	mRefreshTime = 0;
	mRefreshing = false;
	mActive = true;

	if (mApp->HasAugmentTestNoSeedCooldown())
		return;

	SeedType aUseSeedType = theSeedType;
	if (theSeedType == SeedType::SEED_IMITATER && theImitaterType != SeedType::SEED_NONE)
	{
		aUseSeedType = theImitaterType;
	}

	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED || mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED_TWIST ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZOMBIQUARIUM || mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND ||
		mApp->IsIZombieLevel() || mApp->IsScaryPotterLevel() || mApp->IsWhackAZombieLevel() || (mApp->IsSurvivalMode() && mBoard->mChallenge->mSurvivalStage > 0))
		return;

	if ((Plant::IsUpgrade(aUseSeedType) && !gLawnApp->IsSurvivalMode()) || Plant::GetRefreshTime(mPacketType, mImitaterType) == 5000)
	{
		mRefreshTime = mBoard->RelaySeedCooldown(3500, aUseSeedType, mPacketType == SEED_IMITATER, 0, mIndex);
		mRefreshing = true;
		mActive = false;
	}
	else if (Plant::IsUpgrade(aUseSeedType) && gLawnApp->IsSurvivalMode())
	{
		mRefreshTime = 8000;
		mRefreshing = true;
		mActive = false;
	}
	else if (Plant::GetRefreshTime(mPacketType, mImitaterType) == 3000)
	{
		mRefreshTime = mBoard->RelaySeedCooldown(2000, aUseSeedType, mPacketType == SEED_IMITATER, 0, mIndex);
		mRefreshing = true;
		mActive = false;
	}
}

void SeedBank::UpdateConveyorBelt()
{
	mConveyorBeltCounter++;
	if (mConveyorBeltCounter % CONVEYOR_SPEED == 0)
	{
		for (int i = 0; i < mNumPackets; i++)
		{
			SeedPacket* aSeedPacket = &mSeedPackets[i];
			if (aSeedPacket->mOffsetX > 0)
			{
				aSeedPacket->mOffsetX = std::max(aSeedPacket->mOffsetX - 1, 0);
			}
		}

		mBoard->UpdateToolTip();
	}
}

void SeedBank::UpdateWidth()
{
	mNumPackets = mBoard->GetNumSeedsInBank();
	if (mBoard->IsCoopHost())
	{
		const auto layout = CoopHudView::GetLayout(*mApp, mNumPackets);
		mWidth = layout.End() - layout.BankX(0) + 5;
	}
	else
		mWidth = IMAGE_SEEDBANK->GetWidth() + mBoard->GetSeedBankExtraWidth();
	for (int i = 0; i < mNumPackets; i++)
	{
		mSeedPackets[i].mX = mBoard->GetSeedPacketPositionX(i);
	}
}

void SeedBank::RefreshAllPackets()
{
	for (int i = 0; i < mNumPackets; i++)
	{
		SeedPacket* aSeedPacket = &mSeedPackets[i];
		if (aSeedPacket->mPacketType == SeedType::SEED_NONE)
		{
			break;
		}

		if (aSeedPacket->mRefreshing)
		{
			aSeedPacket->mRefreshCounter = 0;
			aSeedPacket->mRefreshing = false;
			aSeedPacket->mCharges = aSeedPacket->mMaxCharges;
			aSeedPacket->mActive = true;
			aSeedPacket->FlashIfReady();
		}
	}
}
