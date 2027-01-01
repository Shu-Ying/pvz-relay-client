#include "../System/WeatherOverlaySystem.h"
#include "Lawn/System/ExtensionPlants.h"
#include "../System/MapThemeManager.h"
#include "../System/ActiveGameConfig.h"
#include "../System/ScoreModeRules.h"
#include "../System/SeedTrophyFrameStyle.h"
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

#include "../Board.h"
#include "../Zombie.h"
#include "GameButton.h"
#include "StoreScreen.h"
#include "../Cutscene.h"
#include "../SeedPacket.h"
#include "../../LawnApp.h"
#include "AlmanacDialog.h"
#include "AwardScreen.h"
#include "ImitaterDialog.h"
#include "../System/Music.h"
#include "../../Resources.h"
#include "../../Lawn/Plant.h"
#include "../ToolTipWidget.h"
#include "SeedChooserScreen.h"
#include "../../PvzpLib/PvzpDebug.h"
#include "CoopHudView.h"
#include "RelayDraftUi.h"
#include "RelayHexCardUi.h"
#include "RelayHexOverviewUi.h"
#include "RelayHexWarehouseUi.h"
#include "RelaySlateUi.h"
#include "RelayTombUi.h"
#include "../../GameConstants.h"
#include "../System/PlayerInfo.h"
#include "../System/RelayClient.h"
#include "../System/RelayHexWarehouseStore.h"
#include "../System/RelayKickVoteUi.h"
#include "../System/Chat.h"
#include "../System/BattleHud.h"
#include "../System/ReanimationLawn.h"
#include <SDL3/SDL_timer.h>
#include "misc/Debug.h"
#include "widget/Dialog.h"
#include "misc/MTRand.h"
#include "../../PvzpLib/PvzpStringFile.h"
#include "widget/WidgetManager.h"
#include "graphics/GLInterface.h"
#include "graphics/GLImage.h"
#include <algorithm>
#include <format>
#include <vector>

namespace
{
constexpr int RelayOpeningFooter = 4;
constexpr int TransmutationCollapseTicks = 18;
constexpr int TransmutationRevealTicks = 24;
constexpr int TransmutationDuration = SeedChooserScreen::TransmutationAnimationTicks;
static_assert(TransmutationDuration == TransmutationCollapseTicks + TransmutationRevealTicks);
constexpr int RelayOpeningRefreshFirst = 5;
constexpr SeedType RelayStarterSeeds[] = {SEED_SUNFLOWER, SEED_PEASHOOTER, SEED_WALLNUT, SEED_POTATOMINE};
constexpr size_t RelayOpeningPlantPicks = 4;
static_assert(RoomSeedPoolSize - std::size(RelayStarterSeeds) >= RelayOpeningPlantPicks);
// One stored coin unit is worth ten in the balance display.
constexpr int RelayRefreshCosts[] = {20, 100, 300, 1000};
constexpr int RelayAugmentRefreshCosts[] = {20, 100, 500};

Rect RelayOpeningFooterRect(int theWidth)
{
	return Rect(theWidth / 2 - 120, 514, 240, 46);
}

int DraftWeight(SeedType seed)
{
	const int i = ExtensionPlants::Index(seed);
	return i >= 0 ? ActiveGameConfig::Int(ExtensionPlants::Units[i].weightKey, 100, 0, 10000) : 100;
}

size_t DrawSeedIndex(const std::vector<SeedType>& pool, size_t start)
{
	int total = 0;
	for (size_t i = start; i < pool.size(); ++i) total += DraftWeight(pool[i]);
	int roll = Rand(std::max(1, total));
	for (size_t i = start; i < pool.size(); ++i)
		if ((roll -= DraftWeight(pool[i])) < 0) return i;
	return start;
}

template <typename Option, size_t Size>
void RollRelayOptions(std::vector<Option> thePool, std::array<Option, Size>& theOptions)
{
	for (size_t i = 0; i < std::min(Size, thePool.size()); ++i)
	{
		std::swap(thePool[i], thePool[DrawSeedIndex(thePool, i)]);
		theOptions[i] = thePool[i];
	}
}

template <typename Option, size_t Size>
Option RollRelayReplacement(std::vector<Option> thePool, const std::array<Option, Size>& theOptions)
{
	std::erase_if(thePool, [&theOptions](Option theOption) {
		return std::find(theOptions.begin(), theOptions.end(), theOption) != theOptions.end();
	});
	return thePool[DrawSeedIndex(thePool, 0)];
}

void DrawRelaySlab(Graphics* g, const Rect& theRect, bool theHovered, bool thePressed)
{
	const int x = theRect.mX;
	const int y = theRect.mY;
	const int w = theRect.mWidth;
	const int h = theRect.mHeight;
	g->SetColor(Color(15, 15, 21, 190));
	g->FillRect(x + 3, y + 5, w, h);
	g->SetColor(theHovered ? Color(170, 162, 125) : Color(112, 111, 129));
	g->FillRect(theRect);
	g->SetColor(Color(49, 48, 63));
	g->FillRect(x + 3, y + 3, w - 3, h - 3);
	g->SetColor(thePressed ? Color(51, 52, 64) : theHovered ? Color(79, 77, 90) : Color(64, 64, 78));
	g->FillRect(x + 7, y + 7, w - 14, h - 14);
	g->SetColor(theHovered ? Color(179, 172, 139) : Color(123, 120, 138));
	g->DrawLine(x + 8, y + 8, x + w - 9, y + 8);
	g->DrawLine(x + 8, y + 8, x + 8, y + h - 10);
	g->SetColor(Color(96, 93, 110));
	g->DrawLine(x + 20, y + 67, x + w - 21, y + 67);
}

Rect RelayAugmentAvatarRect(int theWidth, int theSeat, int theSelf)
{
	// Reserve three teammate slots below the observer back button, skipping our own seat.
	const int index = theSeat - 1 - (theSeat > theSelf ? 1 : 0);
	const int right = theWidth - 28;
	return Rect(right - 60 - (2 - index) * 68, 560, 60, 40);
}
}

Rect SeedChooserScreen::RelayRefreshButtonRect(int theWidth, int theCount, int theIndex)
{
	const Rect aCard = RelayDraftCardRect(theWidth, theCount, theIndex);
	const int aCapWidth = IMAGE_BUTTON_LEFT->mWidth + IMAGE_BUTTON_RIGHT->mWidth;
	const int aTileWidth = IMAGE_BUTTON_MIDDLE->mWidth;
	// DrawStoneButton renders only whole middle tiles.
	const int aButtonWidth = aCapWidth + std::max(0, (aCard.mWidth - aCapWidth) / aTileWidth) * aTileWidth;
	return Rect(aCard.mX + (aCard.mWidth - aButtonWidth) / 2, 434, aButtonWidth, 44);
}

Rect SeedChooserScreen::RelayDraftCardRect(int theWidth, int theCount, int theIndex)
{
	return Rect((theWidth - (222 * theCount - 18)) / 2 + 222 * theIndex, 180, 204, 244);
}

void SeedChooserScreen::DrawRelayDraftPanel(Graphics* g, int theWidth, const std::string& theTitle)
{
	Graphics panelG(*g);
	const int center = theWidth / 2;
	const Rect panel(center - 342, 103, 684, 466);
	// Subtle panel-only drop shadow so the opening lawn, zombies, and top seed banks stay at full brightness.
	BattleHud::DrawBeveledRect(&panelG, panel.mX - 4, panel.mY - 2, panel.mWidth + 8, panel.mHeight + 8, 2, Color(0, 0, 0, 72));
	BattleHud::DrawBeveledRect(&panelG, panel.mX, panel.mY, panel.mWidth, panel.mHeight, 2, Color(22, 24, 28, 232));
	BattleHud::DrawBeveledOutline(&panelG, panel.mX, panel.mY, panel.mWidth, panel.mHeight, 2, Color(185, 165, 145, 110));
	PvzpDrawString(&panelG, theTitle, center, 139, FONT_DWARVENTODCRAFT18YELLOW,
		Color(255, 246, 207), DS_ALIGN_CENTER);
}

void SeedChooserScreen::DrawSeedChooserBackground(Graphics* g, bool theHasImitater, uint8_t theTrophyTier)
{
	g->SetLinearBlend(true);
	Image* aBg = SeedTrophyFrameStyle::GetTrophyImage(IMAGE_SEEDCHOOSER_BACKGROUND, theTrophyTier);
	g->DrawImage(aBg, 0, 87);
	if (theHasImitater)
		g->DrawImage(SeedTrophyFrameStyle::GetTrophyImage(IMAGE_SEEDCHOOSER_IMITATERADDON, theTrophyTier), 459, 503);
	if (theTrophyTier > 0)
		SeedTrophyFrameStyle::DrawSeedChooserTrophyOverlay(g, 0, 87, aBg->GetWidth(), aBg->GetHeight(), theTrophyTier, theHasImitater);
}

void SeedChooserScreen::DrawRelayAugmentCard(Graphics* g, LawnApp* theApp, const Rect& theRect,
	const RelayPerkDefinition& thePerk, RelayPerkQuality theQuality, bool theHovered, bool theMarked, bool transformed)
{
	if (!g || !theApp)
		return;
	RelayDraftUi::HexSlotBoxes boxes{};
	boxes.card = {theRect.mX, theRect.mY, theRect.mWidth, theRect.mHeight};
	boxes.promoBanner = {theRect.mX + 4, theRect.mY + 4, std::max(1, theRect.mWidth - 8), 20};
	const int bodyTop = theRect.mY + (theRect.mHeight >= 280 ? 24 : 8);
	const int bodyH = std::max(40, theRect.mY + theRect.mHeight - bodyTop - 6);
	boxes.innerBody = {theRect.mX + 6, bodyTop, std::max(1, theRect.mWidth - 12), bodyH};
	boxes.singleTierPill = {boxes.innerBody.x + 8, boxes.innerBody.y + 6, std::max(1, boxes.innerBody.w - 16), 20};
	boxes.singleTitleBox = {boxes.innerBody.x + 4, boxes.innerBody.y + 30, std::max(1, boxes.innerBody.w - 8), 36};
	boxes.singleDescBox = {boxes.innerBody.x + 6, boxes.innerBody.y + 70,
		std::max(1, boxes.innerBody.w - 12), std::max(24, boxes.innerBody.Bottom() - (boxes.innerBody.y + 72))};
	RelayDraftUi::DraftRefreshSlotState noRefresh;
	const auto slot = RelayDraftUi::BuildHexSlotState(*theApp, thePerk, theQuality, transformed, noRefresh);
	const double timeSec = static_cast<double>(SDL_GetTicks()) / 1000.0;
	RelayDraftUi::DrawHexCard(g, *theApp, boxes, slot, theHovered, theMarked, timeSec);
}

void SeedChooserScreen::DrawPageButton(LawnApp& app, Graphics* g, int offset, bool extension)
{
	const Rect r = PageButton(offset);
	DrawStoneButton(g, r.mX, r.mY, r.mWidth, r.mHeight, false, false,
		extension ? app.GetString("RELAY_ROOM_COOP_CHOOSE_CLASSIC", "Classic") :
			app.GetString("RELAY_ROOM_COOP_CHOOSE_EXT", "Extra"));
}

Rect SeedChooserScreen::RelaySeedRect(SeedType theSeed)
{
	if (theSeed == SEED_IMITATER)
		return Rect(464, 515, IMAGE_IMITATERSEED->mWidth, IMAGE_IMITATERSEED->mHeight);
	const int index = theSeed >= SEED_EXT_FIRST ? ExtensionPlants::Index(theSeed) : int(theSeed);
	return Rect(index % 8 * 53 + 22, index / 8 * 70 + 123, SEED_PACKET_WIDTH, SEED_PACKET_HEIGHT);
}

Rect SeedChooserScreen::ImitaterRect() const
{
	auto rect = RelaySeedRect(SEED_IMITATER);
	if (mBoard->IsCoopHost())
		rect.mX += CoopHudView::GetLayout(*mApp, mBoard->mSeedBank->mNumPackets).coopX;
	return rect;
}

SeedChooserScreen::SeedChooserScreen()
{
	mApp = (LawnApp*)gSexyAppBase;
	mBoard = mApp->mBoard;
	mClip = false;
	// mSeedChooserAge is deliberately not initialized here
	if (mApp->IsRelayRoomMatch())
		mSeedChooserAge = 0;
	mSeedsInFlight = 0;
	mSeedsInBank = 0;
	mLastMouseX = -1;
	mLastMouseY = -1;
	mChooseState = CHOOSE_NORMAL;
	mViewLawnTime = 0;
	mToolTip = std::make_unique<ToolTipWidget>();
	mToolTip->mMaxLinesWidth = mApp->GetInteger("SEED_CHOOSER_SCREEN_TOOL_TIP_MAX_LINE_WIDTH", 0);
	mToolTipSeed = -1;

	mStartButton = std::make_unique<GameButton>(SeedChooserScreen::SeedChooserScreen_Start);
	mStartButton->SetLabel("[LETS_ROCK_BUTTON]"); // the localization key name is wrong
	mStartButton->mButtonImage = Sexy::IMAGE_SEEDCHOOSER_BUTTON;
	mStartButton->mOverImage = nullptr;
	mStartButton->mDownImage = nullptr;
	mStartButton->mDisabledImage = Sexy::IMAGE_SEEDCHOOSER_BUTTON_DISABLED;
	mStartButton->mOverOverlayImage = Sexy::IMAGE_SEEDCHOOSER_BUTTON_GLOW;
	mStartButton->SetFont(Sexy::FONT_DWARVENTODCRAFT18YELLOW);
	mStartButton->SetLabelHiliteColor(Color::White);
	mStartButton->Resize(154, 545, 156, 42);
	mStartButton->mTextOffsetY = -1;
	EnableStartButton(false);

	mMenuButton = std::make_unique<GameButton>(SeedChooserScreen::SeedChooserScreen_Menu);
	mMenuButton->SetLabel("[MENU_BUTTON]");
	mMenuButton->Resize(681, -10, 117, 46);
	mMenuButton->mDrawStoneButton = true;

	mRandomButton = std::make_unique<GameButton>(SeedChooserScreen::SeedChooserScreen_Random);
	mRandomButton->SetLabel("(Debug Play)");
	mRandomButton->mButtonImage = Sexy::IMAGE_BLANK;
	mRandomButton->mOverImage = Sexy::IMAGE_BLANK;
	mRandomButton->mDownImage = Sexy::IMAGE_BLANK;
	mRandomButton->SetFont(Sexy::FONT_BRIANNETOD12);
	mRandomButton->SetLabelColor(Color(255, 240, 0));
	mRandomButton->SetLabelHiliteColor(Color(200, 200, 255));
	mRandomButton->Resize(332, 546, 100, 30);
	if (mApp->IsRelayRoomMatch() || !mApp->mCheatKeys)
	{
		mRandomButton->mBtnNoDraw = true;
		mRandomButton->mDisabled = true;
	}

	Color aBtnColor = Color(42, 42, 90);
	Image* aBtnImage = Sexy::IMAGE_SEEDCHOOSER_BUTTON2;
	Image* aOverImage = Sexy::IMAGE_SEEDCHOOSER_BUTTON2_GLOW;
	int aImageWidth = aBtnImage->GetWidth();
	int aImageHeight = aOverImage->GetHeight();

	mViewLawnButton = std::make_unique<GameButton>(SeedChooserScreen::SeedChooserScreen_ViewLawn);
	mViewLawnButton->SetLabel("[VIEW_LAWN]");
	mViewLawnButton->mButtonImage = aBtnImage;
	mViewLawnButton->mOverImage = aOverImage;
	mViewLawnButton->mDownImage = nullptr;
	mViewLawnButton->SetFont(Sexy::FONT_BRIANNETOD12);
	mViewLawnButton->SetLabelColor(aBtnColor);
	mViewLawnButton->SetLabelHiliteColor(aBtnColor);
	mViewLawnButton->Resize(22, 561, aImageWidth, aImageHeight);
	mViewLawnButton->mParentWidget = this;
	mViewLawnButton->mTextOffsetY = 1;
	if (!mBoard->mCutScene->IsSurvivalRepick())
	{
		mViewLawnButton->mBtnNoDraw = true;
		mViewLawnButton->mDisabled = true;
	}

	mAlmanacButton = std::make_unique<GameButton>(SeedChooserScreen::SeedChooserScreen_Almanac);
	mAlmanacButton->SetLabel("[ALMANAC_BUTTON]");
	mAlmanacButton->mButtonImage = aBtnImage;
	mAlmanacButton->mOverImage = aOverImage;
	mAlmanacButton->mDownImage = nullptr;
	mAlmanacButton->SetFont(Sexy::FONT_BRIANNETOD12);
	mAlmanacButton->SetLabelColor(aBtnColor);
	mAlmanacButton->SetLabelHiliteColor(aBtnColor);
	mAlmanacButton->Resize(560, 572, aImageWidth, aImageHeight);
	mAlmanacButton->mParentWidget = this;
	mAlmanacButton->mTextOffsetY = 1;

	mStoreButton = std::make_unique<GameButton>(SeedChooserScreen::SeedChooserScreen_Store);
	mStoreButton->SetLabel("[SHOP_BUTTON]");
	mStoreButton->mButtonImage = aBtnImage;
	mStoreButton->mOverImage = aOverImage;
	mStoreButton->mDownImage = nullptr;
	mStoreButton->SetFont(Sexy::FONT_BRIANNETOD12);
	mStoreButton->SetLabelColor(aBtnColor);
	mStoreButton->SetLabelHiliteColor(aBtnColor);
	mStoreButton->Resize(680, 572, aImageWidth, aImageHeight);
	mStoreButton->mParentWidget = this;
	mStoreButton->mTextOffsetY = 1;

	mImitaterButton = std::make_unique<GameButton>(SeedChooserScreen::SeedChooserScreen_Imitater);
	mImitaterButton->mButtonImage = Sexy::IMAGE_IMITATERSEED;
	mImitaterButton->mOverImage = Sexy::IMAGE_IMITATERSEED;
	mImitaterButton->mDownImage = Sexy::IMAGE_IMITATERSEED;
	mImitaterButton->mDisabledImage = Sexy::IMAGE_IMITATERSEEDDISABLED;
	mImitaterButton->mParentWidget = this;

	if (mApp->IsRelayRoomMatch() || !mApp->CanShowAlmanac())
	{
		mAlmanacButton->mBtnNoDraw = true;
		mAlmanacButton->mDisabled = true;
	}
	if (mApp->IsRelayRoomMatch() || !mApp->CanShowStore())
	{
		mStoreButton->mBtnNoDraw = true;
		mStoreButton->mDisabled = true;
	}

	DBG_ASSERT(mApp->GetSeedsAvailable() < NUM_SEED_TYPES);
	memset(mChosenSeeds, 0, sizeof(mChosenSeeds));
	for (SeedType aSeedType = SEED_PEASHOOTER; aSeedType < NUM_SEEDS_IN_CHOOSER; aSeedType = (SeedType)(aSeedType + 1))
	{
		ChosenSeed& aChosenSeed = mChosenSeeds[aSeedType];
		aChosenSeed.mSeedType = aSeedType;
		GetSeedPositionInChooser(aSeedType, aChosenSeed.mX, aChosenSeed.mY);
		aChosenSeed.mTimeStartMotion = 0;
		aChosenSeed.mTimeEndMotion = 0;
		aChosenSeed.mStartX = aChosenSeed.mX;
		aChosenSeed.mStartY = aChosenSeed.mY;
		aChosenSeed.mEndX = aChosenSeed.mX;
		aChosenSeed.mEndY = aChosenSeed.mY;
		aChosenSeed.mSeedState = aSeedType == SEED_IMITATER ? SEED_PACKET_HIDDEN : SEED_IN_CHOOSER;
		aChosenSeed.mSeedIndexInBank = 0;
		aChosenSeed.mRefreshCounter = 0;
		aChosenSeed.mRefreshing = false;
		aChosenSeed.mImitaterType = SEED_NONE;
		aChosenSeed.mCrazyDavePicked = false;
	}
	if (mBoard->mCutScene->IsSurvivalRepick())
	{
		for (int anIdx = 0; anIdx < mBoard->mSeedBank->mNumPackets; anIdx++)
		{
			SeedPacket* aSeedPacket = &mBoard->mSeedBank->mSeedPackets[anIdx];
			if (!IsChooserSeed(aSeedPacket->mPacketType)) continue;
			ChosenSeed& aChosenSeed = mChosenSeeds[aSeedPacket->mPacketType];
			aChosenSeed.mRefreshing = aSeedPacket->mRefreshing;
			aChosenSeed.mRefreshCounter = aSeedPacket->mRefreshCounter;
		}
		mBoard->mSeedBank->mNumPackets = 0;
	}
	if (mApp->mGameMode == GAMEMODE_CHALLENGE_SEEING_STARS)
	{
		ChosenSeed& aStarFruit = mChosenSeeds[SEED_STARFRUIT];
		int aX = mBoard->GetSeedPacketPositionX(0);
		aStarFruit.mX = aX, aStarFruit.mY = 8;
		aStarFruit.mStartX = aX, aStarFruit.mStartY = 8;
		aStarFruit.mEndX = aX, aStarFruit.mEndY = 8;
		aStarFruit.mSeedState = SEED_IN_BANK;
		aStarFruit.mSeedIndexInBank = 0;
		mSeedsInBank++;
	}
	if (mApp->IsRelayRoomMatch())
	{
		const auto& aRoom = mApp->mRelay->GetRoom();
		if (PvzpLoadResources("DelayLoad_AwardScreen"))
			mLoadedResourceNames.emplace_back("DelayLoad_AwardScreen");
		const auto aMenuLabel = aRoom.self == aRoom.host && aRoom.serverAddress.empty()
			? mApp->GetString("RELAY_MATCH_CANCEL", "Cancel Start")
			: mApp->GetString("RELAY_MATCH_ROOM_LEAVE", "Leave Room");
		if (mBoard->IsCoopHost())
		{
			const auto menu = CoopHudView::MenuRect(*mApp);
			mMenuButton->SetLabel("[MENU_BUTTON]");
			mMenuButton->Resize(menu.mX, menu.mY, menu.mWidth, menu.mHeight);
		}
		else
		{
			const int aMenuWidth = GetStoneButtonWidth(158, aMenuLabel);
			mMenuButton->SetLabel(aMenuLabel);
			mMenuButton->Resize(mApp->mWidth - 2 - aMenuWidth, -10, aMenuWidth, 46);
		}
		if (mApp->UsesRelayCombatRules() && !mBoard->HasConveyorBeltSeedBank())
			InitRelayOpening();
	}
	else if (mBoard->HasWaterwayLockedLilyPad() && !mBoard->HasConveyorBeltSeedBank() &&
		mBoard->StageLockedSlot(mBoard->mSeedBank->mNumPackets) >= 0)
	{
		mRelayLockedSeed = SEED_LILYPAD;
		Plant::PreloadPlantResources(mRelayLockedSeed);
		PlaceRelayLockedSeed();
	}
	else if (mApp->IsAdventureMode() && !mApp->IsFirstTimeAdventureMode())
		CrazyDavePickSeeds();
	UpdateImitaterButton();
}

void SeedChooserScreen::InitRelayOpening()
{
	if (mApp->mRelay)
	{
		if (auto aRestore = mApp->mRelay->TakePendingRestoreBuild())
			mApp->ApplyRelayRestoreBuild(*aRestore);
	}
	auto& aSavedOwned = mApp->RelayOwnedSeeds();
	if (aSavedOwned.empty())
	{
		if (mApp->IsRelayScoreMode())
		{
			aSavedOwned = {SEED_PEASHOOTER, SEED_CABBAGEPULT, SEED_WALLNUT,
				SEED_POTATOMINE, SEED_LILYPAD, SEED_FLOWERPOT};
		}
		else
		{
			aSavedOwned.assign(std::begin(RelayStarterSeeds), std::end(RelayStarterSeeds));
		}
	}
	mRelayOwnedSeeds = aSavedOwned;
	const auto& aRoom = mApp->mRelay->GetRoom();
	if (mBoard->HasFrozenPool() && std::erase(mRelayOwnedSeeds, SEED_LILYPAD) &&
		std::ranges::find(mRelayOwnedSeeds, SEED_FLOWERPOT) == mRelayOwnedSeeds.end())
		mRelayOwnedSeeds.push_back(SEED_FLOWERPOT);
	if ((mBoard->HasFullPool() && !mBoard->HasFrozenPool()) || mBoard->HasWaterwayLockedLilyPad())
		mRelayLockedSeed = SEED_LILYPAD;
	else if (mBoard->HasLightningNight() && !mApp->IsRelayScoreMode())
		mRelayLockedSeed = SEED_PLANTERN;
	else if (mBoard->IsRelayZombossStage() && ActiveGameConfig::Flag("boss_zomboss.lockFlowerPotSlot4", false))
		mRelayLockedSeed = SEED_FLOWERPOT;
	else if (mBoard->HasGiantTossArenaMutator())
	{
		const bool aHasBlover = std::ranges::find(aSavedOwned, SEED_BLOVER) != aSavedOwned.end();
		const bool aHasUmbrella = std::ranges::find(aSavedOwned, SEED_UMBRELLA) != aSavedOwned.end();
		mRelayLockedSeed = (aHasBlover == aHasUmbrella ? Rand(2) == 0 : aHasBlover) ? SEED_BLOVER : SEED_UMBRELLA;
		const auto aSelf = std::ranges::find(aRoom.members, aRoom.self, &RelayClient::RoomMember::seat);
		if (aSelf != aRoom.members.end() && !aSelf->loadoutCards.empty())
		{
			const auto aLast = aSelf->loadoutCards.size() - 1;
			const auto aCardIndex = mBoard->BonusSlotIndex() >= 0
				? std::min(static_cast<size_t>(mBoard->StageLockedSlot(aSelf->loadoutSlots)), aLast) : aLast;
			const auto aPrevious = aSelf->loadoutCards[aCardIndex].first;
			if (aPrevious == SEED_BLOVER || aPrevious == SEED_UMBRELLA)
				mRelayLockedSeed = aPrevious;
		}
	}
	if (mRelayLockedSeed != SEED_NONE)
		Plant::PreloadPlantResources(mRelayLockedSeed);

	mRelayPlantPicksTotal = aRoom.hasStage ? aRoom.stage.plantPicks : static_cast<int>(RelayOpeningPlantPicks);
	mRelayPlantPicksRemaining = mRelayPlantPicksTotal;
	mRelayAugmentRound = 1;
	SyncScoreModeStageSun();
	if (mApp->ConsumeRelaySkipStageRewards())
	{
		mBoard->ApplyRelayOpeningResources();
		BeginRelayLoadout();
		return;
	}
	if (aRoom.enemyHexVote.ready)
	{
		mBoard->ApplyRelayOpeningResources();
		mRelayOpeningStage = RelayOpeningStage::EnemyVote;
		return;
	}
	if (mApp->IsLanAugmentTest())
	{
		mRelayOpeningStage = RelayOpeningStage::Perk;
		BeginRelayAugment();
		return;
	}

	for (int i = SEED_PEASHOOTER; i < RoomSeedPoolSize; ++i)
	{
		const auto aSeed = static_cast<SeedType>(i);
		if (mApp->IsRelayScoreMode() && ScoreModeRules::IsBannedSunPlant(aSeed))
			continue;
		const auto offered = Weather::Card(aSeed, mBoard->HasFrozenPool());
		if (mApp->HasSeedType(aSeed) && DraftWeight(offered) > 0 && !HasSeedForChooser(offered) &&
			std::ranges::find(mRelayPlantPool, offered) == mRelayPlantPool.end())
			mRelayPlantPool.push_back(offered);
	}
	RollRelayOptions(mRelayPlantPool, mRelayPlantOptions);
	if (mBoard->IsCoopHost() && mRelayPlantPicksRemaining > 0 && !mRelayPlantPool.empty())
	{
		++mCoopVoteRevision;
		mCoopVotes.fill(-1);
	}
	if (mRelayPlantPicksRemaining <= 0 || mRelayPlantPool.empty())
	{
		mRelayOpeningStage = RelayOpeningStage::Perk;
		BeginRelayAugment();
	}
}

const RelayClient::AugmentDraft* SeedChooserScreen::RelayAugmentFor(int theSeat, int theRound) const
{
	const auto& aRoom = mApp->mRelay->GetRoom();
	const auto aMember = std::ranges::find(aRoom.members, theSeat, &RelayClient::RoomMember::seat);
	if (aMember == aRoom.members.end())
		return nullptr;
	if (theRound > 0)
	{
		for (const auto& aDraft : aRoom.augments)
			if (aDraft.member == aMember->id && aDraft.round == theRound)
				return &aDraft;
		return nullptr;
	}
	const RelayClient::AugmentDraft* aLatest = nullptr;
	for (const auto& aDraft : aRoom.augments)
	{
		if (aDraft.member != aMember->id || aDraft.revision == 0)
			continue;
		if (!aLatest || aDraft.round > aLatest->round)
			aLatest = &aDraft;
	}
	return aLatest;
}

const RelayPerkDefinition* SeedChooserScreen::RollRelayAugmentForTier(RelayPerkQuality theQuality) const
{
	if (theQuality == RelayPerkQuality::None)
		return nullptr;
	const int aCommonChance = ActiveGameConfig::Int("perk_pool.commonChancePercent", 70, 0, 100);
	std::vector<const RelayPerkDefinition*> aCommon, aNative;
	for (const auto& aPerk : GetRelayPerkDefinitions())
	{
		if (!aPerk.SupportsQuality(theQuality))
			continue;
		if (!mApp->GetRelayPerks().CanOffer(aPerk, theQuality, mRelayOwnedSeeds, mApp))
			continue;
		if (std::ranges::find(mRelayPerkOptions, &aPerk) != mRelayPerkOptions.end())
			continue;
		(aPerk.IsCommon() ? aCommon : aNative).push_back(&aPerk);
	}
	if (!aCommon.empty() && (aNative.empty() || Rand(100) < aCommonChance))
		return PickWeightedRelayPerk(aCommon);
	return PickWeightedRelayPerk(aNative);
}

const RelayPerkDefinition* SeedChooserScreen::RollRelayAugment(int theReplaceIndex) const
{
	const RelayPerkQuality aQuality = (theReplaceIndex >= 0 && theReplaceIndex < 3 &&
		mRelayPerkSlots[static_cast<size_t>(theReplaceIndex)].effectiveTier >= 1 &&
		mRelayPerkSlots[static_cast<size_t>(theReplaceIndex)].effectiveTier <= 3)
		? static_cast<RelayPerkQuality>(mRelayPerkSlots[static_cast<size_t>(theReplaceIndex)].effectiveTier)
		: mRelayPerkQuality;
	return RollRelayAugmentForTier(aQuality);
}

void SeedChooserScreen::RollRelayAugmentReplacements()
{
	mRelayPerkReplacements = {};
	mRelayPerkTierReplacements = {};
	for (int i = 0; i < RelayOpeningOptionCount(); ++i)
	{
		for (int tier = 1; tier <= 3; ++tier)
			mRelayPerkTierReplacements[static_cast<size_t>(i)][static_cast<size_t>(tier - 1)] =
				RollRelayAugmentForTier(static_cast<RelayPerkQuality>(tier));
		const int eff = std::clamp(mRelayPerkSlots[static_cast<size_t>(i)].effectiveTier, 1, 3);
		mRelayPerkReplacements[static_cast<size_t>(i)] =
			mRelayPerkTierReplacements[static_cast<size_t>(i)][static_cast<size_t>(eff - 1)];
		if (!mRelayPerkReplacements[static_cast<size_t>(i)])
		{
			for (int t = 0; t < 3 && !mRelayPerkReplacements[static_cast<size_t>(i)]; ++t)
				mRelayPerkReplacements[static_cast<size_t>(i)] = mRelayPerkTierReplacements[static_cast<size_t>(i)][static_cast<size_t>(t)];
		}
	}
}

void SeedChooserScreen::BeginRelayAugment()
{
	const auto& aRoom = mApp->mRelay->GetRoom();
	if (aRoom.phase == 'C' && aRoom.hasStage && aRoom.stage.augmentRounds == 0)
	{
		mBoard->ApplyRelayOpeningResources();
		BeginRelayLoadout();
		return;
	}
	const auto* aDraft = RelayAugmentFor(aRoom.self, mRelayAugmentRound);
	if (!aDraft)
		return;
	mRelayPerkOptions = {};
	mRelayPerkReplacements = {};
	mRelayPerkTierReplacements = {};
	mRelayPerkPool.clear();
	mRelaySelectedPerk = nullptr;
	mRelaySelectedSlot = -1;
	mRelayDraftRevision = 0;
	mRelayPerkRefreshes = 0;
	mRelayPerkRefreshCounts.fill(0);
	mRelayPerkPurifiedTimers.fill(0.0f);
	mRelayPerkPromotedTimers.fill(0.0f);
	mRelayPerkRerollPending = false;
	mRelayPerkRerollRevision = 0;
	mRelayPerkRerollSlot = -1;
	mRelayPerkRerollCandidates = {};
	mRelayPerkQuality = aDraft->quality;
	mRelayPerkSlots = aDraft->slots;
	for (auto& s : mRelayPerkSlots)
	{
		if (s.effectiveTier < 1 || s.effectiveTier > 3)
			s.effectiveTier = std::clamp(static_cast<int>(mRelayPerkQuality), 1, 3);
	}
	if (mApp->IsLanAugmentTest())
	{
		FinishRelayAugment(RelayClient::AugmentStatus::Empty);
		return;
	}
	int aCount = 0;
	for (size_t i = 0; i < mRelayPerkOptions.size(); ++i)
	{
		const auto aSlotTier = static_cast<RelayPerkQuality>(mRelayPerkSlots[i].effectiveTier);
		const auto* aPerk = RollRelayAugmentForTier(aSlotTier);
		if (!aPerk)
			aPerk = RollRelayAugmentForTier(mRelayPerkQuality);
		if (aPerk)
			mRelayPerkOptions[aCount++] = aPerk;
	}
	if (aCount == 0)
	{
		FinishRelayAugment(RelayClient::AugmentStatus::Empty);
		return;
	}
	RollRelayAugmentReplacements();
	QueueRelayAugment(RelayClient::AugmentStatus::Choosing);
	if (mBoard->IsCoopHost())
	{
		++mCoopVoteRevision;
		mCoopVotes.fill(-1);
		StartCoopDraftClock();
	}
}

void SeedChooserScreen::StartCoopDraftClock()
{
	if (mBoard->IsCoopHost() && mBoard->mCutScene->mSeedChoosing &&
		(mRelayOpeningStage == RelayOpeningStage::Perk || mRelayOpeningStage == RelayOpeningStage::Plant) &&
		RelayOpeningOptionCount() > 0)
		mCoopVoteDeadline = SDL_GetTicks() + 20000;
}

uint32_t SeedChooserScreen::CoopVoteRevision() const
{
	return RelayCoop::PackVoteRevision(mCoopVoteRevision, static_cast<uint8_t>(mRelayPerkQuality));
}

void SeedChooserScreen::FillCoopVoteHud(RelayCoop::DualHudState& theHud) const
{
	if (!mMouseVisible || !mCoopVoteDeadline || (mRelayOpeningStage != RelayOpeningStage::Perk && mRelayOpeningStage != RelayOpeningStage::Plant))
		return;
	theHud.voteRevision = CoopVoteRevision();
	theHud.voteRemainingMs = static_cast<uint32_t>(mCoopVoteDeadline - std::min<uint64_t>(mCoopVoteDeadline, SDL_GetTicks()));
	theHud.p1Vote = static_cast<uint8_t>(mCoopVotes[0]);
	theHud.p2Vote = static_cast<uint8_t>(mCoopVotes[1]);
	if (HasRelayOpeningRefresh())
	{
		auto& costs = theHud.refreshCosts.emplace();
		for (int i = 0; i < RelayOpeningOptionCount(); ++i)
			if (HasRelayOpeningReplacement(i))
				costs[i] = static_cast<uint16_t>(GetRelayOpeningRefreshCost(i));
	}
	if (mRelayOpeningStage == RelayOpeningStage::Plant)
	{
		theHud.plantRound = mRelayPlantPicksTotal - mRelayPlantPicksRemaining + 1;
		theHud.plantRounds = mRelayPlantPicksTotal;
		for (const auto seed : std::span(mRelayPlantOptions).first(RelayOpeningOptionCount()))
			theHud.plantOptions.push_back(static_cast<uint8_t>(seed));
		return;
	}
	for (const auto* option : mRelayPerkOptions)
		if (option)
			theHud.voteOptions.emplace_back(option->id);
}

RelayCoop::Result SeedChooserScreen::ApplyCoopPerkVote(std::string_view thePayload)
{
	using namespace RelayCoop;
	if (thePayload.size() != 6)
		return Result::Unsupported;
	if (!mBoard->IsCoopHost() || !mCoopVoteDeadline || mRelayOpeningStage != RelayOpeningStage::Perk ||
		ReadLE<uint32_t>(thePayload.substr(1)) != CoopVoteRevision() || SDL_GetTicks() >= mCoopVoteDeadline)
		return Result::StalePhase;
	const auto option = static_cast<uint8_t>(thePayload[5]);
	if (option >= mRelayPerkOptions.size() || !mRelayPerkOptions[option])
		return Result::InvalidTarget;
	mCoopVotes[1] = option;
	ResolveCoopVote(false);
	MarkDirty();
	return Result::Applied;
}

RelayCoop::Result SeedChooserScreen::ApplyCoopOpeningPlant(std::string_view thePayload)
{
	using RelayCoop::Result;
	if (thePayload.size() != 6)
		return Result::Unsupported;
	if (!mBoard->IsCoopHost() || mRelayOpeningStage != RelayOpeningStage::Plant || !mCoopVoteDeadline ||
		RelayCoop::ReadLE<uint32_t>(thePayload.substr(1)) != CoopVoteRevision() || SDL_GetTicks() >= mCoopVoteDeadline ||
		mApp->IsLeavingRelayRoom())
		return Result::StalePhase;

	const auto option = static_cast<uint8_t>(thePayload[5]);
	if (option >= RelayOpeningOptionCount())
		return Result::InvalidTarget;

	mRelayPressedOption = -1;
	mApp->PlaySample(SOUND_TAP);
	mCoopVotes[1] = option;
	ResolveCoopVote(false);
	MarkDirty();
	return Result::Applied;
}

RelayCoop::Result SeedChooserScreen::ApplyCoopOpeningRefresh(std::string_view thePayload)
{
	using namespace RelayCoop;
	if (thePayload.size() != 8)
		return Result::Unsupported;
	if (!mBoard->IsCoopHost() || !mMouseVisible || !mCoopVoteDeadline || !HasRelayOpeningRefresh() ||
		mApp->IsLeavingRelayRoom() || SDL_GetTicks() >= mCoopVoteDeadline ||
		ReadLE<uint32_t>(thePayload.substr(1)) != CoopVoteRevision())
		return Result::StalePhase;
	const int option = static_cast<uint8_t>(thePayload[5]);
	if (option >= RelayOpeningOptionCount() || !HasRelayOpeningReplacement(option) ||
		ReadLE<uint16_t>(thePayload.substr(6)) != GetRelayOpeningRefreshCost(option))
		return Result::InvalidTarget;
	ReplaceRelayOpeningOption(option);
	return Result::Applied;
}

void SeedChooserScreen::ResolveCoopVote(bool theDeadline)
{
	const auto [p1, p2] = mCoopVotes;
	const int winner = RelayCoop::ResolvePerkVote(p1, p2, !mBoard->CoopPartnerTakeover(), theDeadline,
		RelayOpeningOptionCount(), [](int count) { return Rand(count); });
	if (winner < 0)
		return;

	mCoopVoteDeadline = 0;
	if (mRelayOpeningStage == RelayOpeningStage::Plant)
	{
		AddRelayOpeningPlant(mRelayPlantOptions[winner]);
		return;
	}
	mRelaySelectedSlot = winner;
	mRelaySelectedPerk = mRelayPerkOptions[winner];
	FinishRelayAugment(RelayClient::AugmentStatus::Selected);
}

void SeedChooserScreen::QueueRelayAugment(RelayClient::AugmentStatus theStatus)
{
	const auto& aRoom = mApp->mRelay->GetRoom();
	int aReportTier = static_cast<int>(mRelayPerkQuality);
	if (theStatus == RelayClient::AugmentStatus::Selected && mRelaySelectedSlot >= 0 && mRelaySelectedSlot < 3)
		aReportTier = std::clamp(mRelayPerkSlots[static_cast<size_t>(mRelaySelectedSlot)].effectiveTier, 1, 3);
	std::string aCommand = std::format("AUGMENT {} {} {} {} {} {} {}", aRoom.match, mRelayAugmentRound,
		aReportTier, ++mRelayDraftRevision, mRelayPerkRefreshes, static_cast<int>(theStatus),
		mRelaySelectedPerk ? mRelaySelectedPerk->id : "-");
	for (const auto* aPerk : mRelayPerkOptions)
		if (aPerk)
			aCommand += std::format(" {}", aPerk->id);
	for (const auto& aReward : mTransmutationRewards)
		aCommand += std::format(" {}:{}", static_cast<int>(aReward.quality), aReward.definition->id);
	mRelayDraftPending.emplace_back(mRelayAugmentRound, mRelayDraftRevision, std::move(aCommand));
}

void SeedChooserScreen::SyncRelayPlantPreview()
{
	const auto& aRoom = mApp->mRelay->GetRoom();
	const auto aNow = SDL_GetTicks();
	if (aRoom.phase != 'C' || !mApp->mRelay->IsRoomConnected() || aNow < mRelayPlantPreviewSendAt)
		return;
	const auto aSelf = std::ranges::find(aRoom.members, aRoom.self, &RelayClient::RoomMember::seat);
	if (aSelf == aRoom.members.end())
		return;

	const bool aChoosing = mRelayOpeningStage == RelayOpeningStage::Plant;
	const int aRound = aChoosing ? mRelayPlantPicksTotal - mRelayPlantPicksRemaining + 1 : 0;
	const auto aOptions = std::span(mRelayPlantOptions).first(aChoosing ? RelayOpeningOptionCount() : 0);
	if (aSelf->plantDraftRound == aRound && std::ranges::equal(aSelf->plantDraftCandidates, aOptions))
		return;

	auto aCommand = std::format("PLANT_PREVIEW {} {}", aRoom.match, aRound);
	for (const auto aSeed : aOptions)
		aCommand += std::format(" {}", static_cast<int>(aSeed));
	mApp->mRelay->SendRoomCommand(aCommand);
	mRelayPlantPreviewSendAt = aNow + 250;
}

void SeedChooserScreen::SyncRelayAugment()
{
	const auto& aRoom = mApp->mRelay->GetRoom();
	if (aRoom.phase != 'C' || !mApp->mRelay->IsRoomConnected())
		return;
	while (!mRelayDraftPending.empty())
	{
		const auto& [aRound, aRev, _] = mRelayDraftPending.front();
		const auto* aRoundDraft = RelayAugmentFor(aRoom.self, aRound);
		if (!aRoundDraft || aRev > aRoundDraft->revision)
			break;
		mRelayDraftPending.pop_front();
		mRelayDraftSendAt = 0;
	}
	if (mRelayPerkRerollPending)
	{
		const auto* aRoundDraft = RelayAugmentFor(aRoom.self, mRelayAugmentRound);
		if (aRoundDraft && aRoundDraft->revision >= mRelayPerkRerollRevision)
		{
			const auto aDefinitions = GetRelayPerkDefinitions();
			const size_t aCount = std::min<size_t>(aRoundDraft->candidates.size(), 3);
			for (size_t i = 0; i < aCount; ++i)
			{
				const auto aPerk = std::ranges::find(aDefinitions, aRoundDraft->candidates[i], &RelayPerkDefinition::id);
				if (aPerk != aDefinitions.end())
					mRelayPerkOptions[i] = &*aPerk;
			}
			mRelayPerkSlots = aRoundDraft->slots;
			if (const auto fx = mApp->mRelay->TakeAugmentRerollFx())
			{
				if (fx->round == mRelayAugmentRound && fx->slot >= 0 && fx->slot < 3)
				{
					if (fx->justPurified)
						mRelayPerkPurifiedTimers[static_cast<size_t>(fx->slot)] = 0.45f;
					if (fx->justPromoted)
						mRelayPerkPromotedTimers[static_cast<size_t>(fx->slot)] = 0.50f;
				}
			}
			mRelayPerkRerollPending = false;
			mRelayPerkRerollSlot = -1;
			RollRelayAugmentReplacements();
			if (mCoopVoteDeadline)
			{
				++mCoopVoteRevision;
				mCoopVotes.fill(-1);
			}
			MarkDirty();
		}
		else if (mRelayDraftPending.empty() && SDL_GetTicks() >= mRelayPerkRerollSendAt)
		{
			mApp->mRelay->SendAugmentReroll(mRelayAugmentRound, mRelayPerkRerollRevision, mRelayPerkRerollSlot,
				mRelayPerkRerollCandidates[0], mRelayPerkRerollCandidates[1], mRelayPerkRerollCandidates[2]);
			mRelayPerkRerollSendAt = SDL_GetTicks() + 250;
		}
	}
	if (mRelayOpeningStage == RelayOpeningStage::Equip || mRelayOpeningStage == RelayOpeningStage::Ready)
		ReportCloudLoadout();
	const auto aNow = SDL_GetTicks();
	if (aNow < mRelayDraftSendAt)
		return;
	if (!mRelayDraftPending.empty())
		mApp->mRelay->SendRoomCommand(std::get<2>(mRelayDraftPending.front()));
	else
	{
		const auto aSelf = std::ranges::find(aRoom.members, aRoom.self, &RelayClient::RoomMember::seat);
		if (aSelf == aRoom.members.end())
			return;
		if (mRelayCancelReadyPending)
		{
			if (aSelf->loadoutReady)
				mApp->mRelay->SendRoomCommand(std::format("UNPICK {}", aRoom.match));
			else
			{
				mRelayCancelReadyPending = false;
				ReopenRelayLoadout();
			}
		}
		else if (mApp->IsRelayReady() && !aSelf->loadoutReady)
			mApp->SendRelayReady();
		else
			return;
	}
	mRelayDraftSendAt = aNow + 250;
}

void SeedChooserScreen::FinishRelayAugment(RelayClient::AugmentStatus theStatus)
{
	RelayPerkQuality aEffectiveQuality = mRelayPerkQuality;
	std::string aPollutionId;
	int aPollutionTier = 0;
	if (mRelaySelectedSlot >= 0 && mRelaySelectedSlot < 3)
	{
		const auto& aSlot = mRelayPerkSlots[static_cast<size_t>(mRelaySelectedSlot)];
		aEffectiveQuality = static_cast<RelayPerkQuality>(std::clamp(aSlot.effectiveTier, 1, 3));
		if (!aSlot.pollutionId.empty())
		{
			aPollutionId = aSlot.pollutionId;
			aPollutionTier = static_cast<int>(aEffectiveQuality);
		}
	}
	if (mRelaySelectedPerk && mRelaySelectedPerk->effect == RelayPerkEffect::Transmutation)
	{
		mTransmutationRewards = mApp->ResolveTransmutation(*mRelaySelectedPerk, aEffectiveQuality, mRelayOwnedSeeds);
		RefreshBottomlessPocket();
		mTransmutationTicks = 0;
		QueueRelayAugment(theStatus);
		return;
	}
	QueueRelayAugment(theStatus);
	if (mRelaySelectedPerk)
	{
		mApp->AddRelayPerk(*mRelaySelectedPerk, aEffectiveQuality, aPollutionId, aPollutionTier);
		RefreshBottomlessPocket();
	}
	AdvanceRelayAugment();
}

void SeedChooserScreen::AdvanceRelayAugment()
{
	mRelayRefreshSaveFailed = false;
	const auto& aRoom = mApp->mRelay->GetRoom();
	if (RelayAugmentFor(aRoom.self, mRelayAugmentRound + 1))
	{
		++mRelayAugmentRound;
		BeginRelayAugment();
		return;
	}
	mBoard->ApplyRelayOpeningResources();
	if (aRoom.enemyHexVote.tier)
		mRelayOpeningStage = RelayOpeningStage::EnemyVote;
	else
		BeginRelayLoadout();
}

void SeedChooserScreen::AddRelayOpeningPlant(SeedType theSeed)
{
	mRelayOwnedSeeds.push_back(theSeed);
	mApp->RelayOwnedSeeds().push_back(theSeed);
	std::erase(mRelayPlantPool, theSeed);
	--mRelayPlantPicksRemaining;
	if (mRelayPlantPicksRemaining <= 0 || mRelayPlantPool.empty())
	{
		mRelayOpeningStage = RelayOpeningStage::Perk;
		mRelayRefreshSaveFailed = false;
		BeginRelayAugment();
		return;
	}
	RollRelayOptions(mRelayPlantPool, mRelayPlantOptions);
	mRelayRefreshSaveFailed = false;
	mRelayOpeningStage = RelayOpeningStage::Plant;
	if (mBoard->IsCoopHost())
	{
		++mCoopVoteRevision;
		mCoopVotes.fill(-1);
		mCoopVoteDeadline = SDL_GetTicks() + 20000;
	}
}

void SeedChooserScreen::PlaceRelayLockedSeed()
{
	if (mRelayLockedSeed == SEED_NONE)
		return;
	const int aSlot = mBoard->StageLockedSlot(mBoard->mSeedBank->mNumPackets);
	if (aSlot < 0 || aSlot >= mBoard->mSeedBank->mNumPackets)
		return;
	auto& aChosen = mChosenSeeds[mRelayLockedSeed];
	aChosen.mSeedState = SEED_IN_BANK;
	aChosen.mSeedIndexInBank = aSlot;
	GetSeedPositionInBank(aChosen.mSeedIndexInBank, aChosen.mX, aChosen.mY);
	aChosen.mStartX = aChosen.mX;
	aChosen.mStartY = aChosen.mY;
	aChosen.mEndX = aChosen.mX;
	aChosen.mEndY = aChosen.mY;
	++mSeedsInBank;
}

void SeedChooserScreen::RefreshBottomlessPocket()
{
	if (mApp->mRelay->GetRoom().phase != 'C' || !mBoard->ActivateBottomlessPocket())
		return;
	mBoard->mSeedBank->UpdateWidth();
	for (auto& aCard : std::span(mChosenSeeds).first(NUM_SEEDS_IN_CHOOSER))
	{
		if (aCard.mSeedState == SEED_IN_BANK)
			GetSeedPositionInBank(aCard.mSeedIndexInBank, aCard.mX, aCard.mY);
		else if (aCard.mSeedState == SEED_FLYING_TO_BANK)
			GetSeedPositionInBank(aCard.mSeedIndexInBank, aCard.mEndX, aCard.mEndY);
	}
	if (mBoard->IsCoopHost() && mRelayOpeningStage == RelayOpeningStage::Equip)
	{
		const int anOwner = mBoard->BonusSlotIndex() % 2;
		mCoopReadyMask &= ~(1 << anOwner);
		++mCoopLoadoutRevision;
	}
	mRelayLoadoutSendAt = 0;
	MarkDirty();
}

void SeedChooserScreen::ReportCloudLoadout()
{
	// The FFI sends directly. Wait until SYNC acknowledges the final AUGMENT.
	if (!mApp->mRelay || !mRelayDraftPending.empty())
		return;
	const auto& aRoom = mApp->mRelay->GetRoom();
	if (aRoom.phase == 'C' && mApp->mRelay->IsRoomConnected() && !aRoom.serverAddress.empty() &&
		aRoom.coopRole != RelayCoop::Role::P2 && !aRoom.observerSeat &&
		!aRoom.cloudRunId.empty() && aRoom.cloudRunStageIndex >= 0 &&
		mApp->ShouldReportCloudLoadout(aRoom.cloudRunId, aRoom.cloudRunStageIndex))
	{
		std::vector<std::int32_t> aSeeds;
		aSeeds.reserve(mApp->RelayOwnedSeeds().size());
		for (const auto aSeed : mApp->RelayOwnedSeeds())
		{
			const auto aVal = static_cast<std::int32_t>(aSeed);
			if (std::ranges::find(aSeeds, aVal) == aSeeds.end())
				aSeeds.push_back(aVal);
		}
		const auto aBaseSlots = static_cast<std::uint8_t>(std::clamp(mBoard->GetBaseNumSeedsInBank(), 6, SEEDBANK_BASE_MAX));
		const std::int32_t aBonusSlot = mBoard->BonusSlotIndex();
		const bool queued = !aSeeds.empty() && mApp->mRelay->SendLoadoutReady(
			aRoom.cloudRunId, static_cast<std::size_t>(aRoom.cloudRunStageIndex),
			aSeeds, mApp->GetRelayPerks().TransmutationUsed(), aBaseSlots, aBonusSlot);
		PvzpLogLn("[cloud] LOADOUT_READY seat={} stage={} seeds={} used={} base={} bonus={} queued={}",
			aRoom.self, aRoom.cloudRunStageIndex, aSeeds.size(), mApp->GetRelayPerks().TransmutationUsed(),
			aBaseSlots, aBonusSlot, queued);
		if (queued)
		{
			mApp->MarkCloudLoadoutReported(aRoom.cloudRunId, aRoom.cloudRunStageIndex);
		}
	}
}

void SeedChooserScreen::BeginRelayLoadout()
{
	RefreshBottomlessPocket();
	ReportCloudLoadout();
	SeedBank& aBank = *mBoard->mSeedBank;
	const bool aLockedSeed = mRelayLockedSeed != SEED_NONE;
	const bool aTemporarySeed = aLockedSeed && std::ranges::find(mRelayOwnedSeeds, mRelayLockedSeed) == mRelayOwnedSeeds.end();
	if (mApp->IsLanAugmentTest())
	{
		const int aLockedSlot = aLockedSeed ? mBoard->StageLockedSlot(aBank.mNumPackets) : -1;
		int i = 0;
		for (const auto aSeed : mRelayOwnedSeeds)
		{
			if (aSeed == mRelayLockedSeed)
				continue;
			if (i == aLockedSlot)
				++i;
			if (i >= aBank.mNumPackets)
				break;
			const auto anImitater = aSeed == SEED_IMITATER ? mApp->mAugmentTest.imitater : SEED_NONE;
			aBank.mSeedPackets[i].SetPacketType(aSeed, anImitater);
			aBank.mSeedPackets[i++].Activate();
		}
		if (aLockedSeed)
		{
			aBank.mSeedPackets[aLockedSlot].SetPacketType(mRelayLockedSeed, SEED_NONE);
			aBank.mSeedPackets[aLockedSlot].Activate();
		}
		ShowRelayReady();
		return;
	}
	if (!mBoard->IsCoopHost() && !mApp->IsRelayScoreMode() && !HasSeedForChooser(SEED_IMITATER) &&
		mRelayOwnedSeeds.size() + aTemporarySeed <= static_cast<size_t>(aBank.mNumPackets))
	{
		int aSlot = 0;
		for (const auto aSeed : mRelayOwnedSeeds)
		{
			if (aSeed != mRelayLockedSeed)
			{
				if (aLockedSeed && aSlot == mBoard->StageLockedSlot(aBank.mNumPackets))
					++aSlot;
				aBank.mSeedPackets[aSlot++].SetPacketType(aSeed, SEED_NONE);
			}
		}
		if (aLockedSeed)
			aBank.mSeedPackets[mBoard->StageLockedSlot(aBank.mNumPackets)].SetPacketType(mRelayLockedSeed, SEED_NONE);
		ShowRelayReady();
		return;
	}

	mRelayOpeningStage = RelayOpeningStage::Equip;
	mStartButton->SetLabel(mApp->GetString("RELAY_MATCH_PICK_CONFIRM", "Confirm"));
	PlaceRelayLockedSeed();
	UpdateImitaterButton();
	if (mBoard->IsCoopHost())
		mCoopLoadoutStartRevision = ++mCoopLoadoutRevision;
}

int SeedChooserScreen::CoopFreeSlot(int theOperator)
{
	for (int i = theOperator; i < mBoard->mSeedBank->mNumPackets; i += 2)
		if (FindSeedInBank(i) == SEED_NONE)
			return i;
	return -1;
}

bool SeedChooserScreen::CoopCanReady(int theOperator) const
{
	const int slots = mBoard->mSeedBank->mNumPackets;
	const int quota = (slots + 1 - theOperator) / 2;
	const auto count = std::ranges::count_if(std::span(mChosenSeeds).first(NUM_SEEDS_IN_CHOOSER), [theOperator](const ChosenSeed& card) {
		return card.mSeedState == SEED_IN_BANK && card.mSeedIndexInBank % 2 == theOperator;
	});
	return count == quota;
}

RelayCoop::Result SeedChooserScreen::ChooseCoopCard(SeedType theSeed, SeedType theImitater, int theOperator)
{
	using RelayCoop::Result;
	if (mRelayOpeningStage != RelayOpeningStage::Equip || (mCoopReadyMask & (1 << theOperator)))
		return Result::NotReady;
	if (theSeed < SEED_PEASHOOTER || theSeed >= NUM_SEEDS_IN_CHOOSER || !HasSeedForChooser(theSeed) ||
		SeedNotAllowedToPick(theSeed))
		return Result::InvalidTarget;
	const auto effective = theSeed == SEED_IMITATER ? theImitater : theSeed;
	if (!ExtensionPlants::CanBeImitated(effective) ||
		(theSeed == SEED_IMITATER && (!HasSeedForChooser(effective) || SeedNotAllowedToPick(effective))))
		return Result::InvalidTarget;

	// Imitater occupies its own card, regardless of which player holds the original.
	auto& chosen = mChosenSeeds[theSeed];
	if (chosen.mSeedState == SEED_IN_BANK)
		return Result::CardAlreadyChosen;
	const int slot = CoopFreeSlot(theOperator);
	if (slot < 0)
		return Result::NotReady;

	chosen.mImitaterType = theSeed == SEED_IMITATER ? theImitater : SEED_NONE;
	chosen.mSeedIndexInBank = slot;
	chosen.mSeedState = SEED_IN_BANK;
	GetSeedPositionInBank(slot, chosen.mX, chosen.mY);
	++mSeedsInBank;
	++mCoopLoadoutRevision;
	UpdateImitaterButton();
	MarkDirty();
	return Result::Applied;
}

RelayCoop::Result SeedChooserScreen::RemoveCoopCard(SeedType theSeed, int theOperator)
{
	using RelayCoop::Result;
	if (mRelayOpeningStage != RelayOpeningStage::Equip || (mCoopReadyMask & (1 << theOperator)))
		return Result::NotReady;
	if (theSeed < SEED_PEASHOOTER || theSeed >= NUM_SEEDS_IN_CHOOSER || theSeed == mRelayLockedSeed)
		return Result::InvalidTarget;
	auto& chosen = mChosenSeeds[theSeed];
	if (chosen.mSeedState != SEED_IN_BANK || chosen.mSeedIndexInBank % 2 != theOperator)
		return Result::WrongOwner;
	chosen.mSeedState = theSeed == SEED_IMITATER ? SEED_PACKET_HIDDEN : SEED_IN_CHOOSER;
	chosen.mImitaterType = SEED_NONE;
	GetSeedPositionInChooser(theSeed, chosen.mX, chosen.mY);
	--mSeedsInBank;
	++mCoopLoadoutRevision;
	UpdateImitaterButton();
	MarkDirty();
	return Result::Applied;
}

RelayCoop::Result SeedChooserScreen::ApplyCoopLoadoutInput(std::string_view thePayload)
{
	using namespace RelayCoop;
	if (thePayload.size() < 5 || !mBoard->IsCoopHost())
		return Result::Unsupported;
	const auto revision = ReadLE<uint32_t>(thePayload.substr(1));
	// Recheck the card against current ownership and slots so simultaneous picks can share a loadout.
	if (mRelayOpeningStage != RelayOpeningStage::Equip || revision < mCoopLoadoutStartRevision ||
		revision > mCoopLoadoutRevision)
		return Result::StalePhase;
	switch (static_cast<InputAction>(thePayload[0]))
	{
	case InputAction::ChooseCard:
		if (thePayload.size() == 7)
			return ChooseCoopCard(static_cast<SeedType>(static_cast<uint8_t>(thePayload[5])),
				static_cast<SeedType>(static_cast<uint8_t>(thePayload[6])), 1);
		break;
	case InputAction::RemoveCard:
		if (thePayload.size() == 6)
			return RemoveCoopCard(static_cast<SeedType>(static_cast<uint8_t>(thePayload[5])), 1);
		break;
	case InputAction::Ready:
		if (thePayload.size() != 6 || (thePayload[5] != 0 && thePayload[5] != 1))
			break;
		if (thePayload[5] && !CoopCanReady(1))
			return Result::NotReady;
		mCoopReadyMask = static_cast<uint8_t>((mCoopReadyMask & 1) | (thePayload[5] ? 2 : 0));
		++mCoopLoadoutRevision;
		return Result::Applied;
	default:
		break;
	}
	return Result::Unsupported;
}

void SeedChooserScreen::FillCoopLoadoutHud(RelayCoop::DualHudState& theHud)
{
	if (!mMouseVisible || mRelayOpeningStage != RelayOpeningStage::Equip)
		return;
	theHud.loadoutRevision = mCoopLoadoutRevision;
	theHud.readyMask = mCoopReadyMask;
	for (const auto seed : mRelayOwnedSeeds)
		theHud.seedPool.push_back(static_cast<uint8_t>(seed));
	if (mRelayLockedSeed != SEED_NONE && std::ranges::find(mRelayOwnedSeeds, mRelayLockedSeed) == mRelayOwnedSeeds.end())
		theHud.seedPool.push_back(static_cast<uint8_t>(mRelayLockedSeed));
	for (auto& slot : theHud.slots)
	{
		const auto seed = FindSeedInBank(slot.slotId);
		const auto imitater = seed == SEED_IMITATER ? mChosenSeeds[seed].mImitaterType : SEED_NONE;
		slot.seed = static_cast<uint8_t>(seed);
		slot.imitater = static_cast<uint8_t>(imitater);
		if (seed == SEED_NONE)
			continue;
		slot.price = static_cast<uint16_t>(std::clamp(mBoard->GetCurrentPlantCost(seed, imitater), 0, 65535));
		slot.flags = 1 | (seed == mRelayLockedSeed ? 8 : 0) |
			(std::clamp(mBoard->CoopStarLevel(seed, slot.owner == RelayCoop::Role::P2), 0, 3) << 4);
	}
}

void SeedChooserScreen::ConfirmCoopLoadout()
{
	if (mRelayOpeningStage != RelayOpeningStage::Equip || mCoopReadyMask != 3 ||
		!mRelayDraftPending.empty() || !CanChooseRelayOpeningOption() ||
		(!mBoard->mCoopPartnerStars && !mBoard->CoopPartnerTakeover()))
		return;
	auto& bank = *mBoard->mSeedBank;
	for (int i = 0; i < bank.mNumPackets; ++i)
	{
		const auto seed = FindSeedInBank(i);
		bank.mSeedPackets[i].SetPacketType(seed, seed == SEED_IMITATER ? mChosenSeeds[seed].mImitaterType : SEED_NONE);
	}
	ShowRelayReady();
	mRelayLoadoutSendAt = 0;
	SyncRelayLoadoutPreview();
	mApp->ConfirmRelayReady();
}

bool SeedChooserScreen::CanConfirmRelayLoadout() const
{
	if (mRelayOpeningStage != RelayOpeningStage::Equip || mSeedsInFlight != 0)
		return false;
	if (mBoard->IsCoopHost())
		return (mCoopReadyMask & 1) || CoopCanReady(0);

	int aRequiredSeeds = static_cast<int>(mRelayOwnedSeeds.size());
	if (mRelayLockedSeed != SEED_NONE && std::ranges::find(mRelayOwnedSeeds, mRelayLockedSeed) == mRelayOwnedSeeds.end())
		++aRequiredSeeds;
	if (HasSeedForChooser(SEED_IMITATER) && mChosenSeeds[SEED_IMITATER].mSeedState == SEED_PACKET_HIDDEN)
		--aRequiredSeeds;
	return mSeedsInBank == std::min(aRequiredSeeds, mBoard->mSeedBank->mNumPackets);
}

void SeedChooserScreen::ShowRelayReady()
{
	mRelayOpeningStage = RelayOpeningStage::Ready;
	RemoveToolTip();
	mStartButton->SetLabel(mApp->GetString("RELAY_ROOM_READY", "Ready"));
	mStartButton->mDrawStoneButton = true;
	const Rect aButton = RelayOpeningFooterRect(mApp->mWidth);
	mStartButton->Resize(aButton.mX, aButton.mY, aButton.mWidth, aButton.mHeight);
	EnableStartButton(CanChooseRelayOpeningOption());
}

void SeedChooserScreen::ReopenRelayLoadout()
{
	mCoopReadyMask = 0;
	mCoopLoadoutStartRevision = ++mCoopLoadoutRevision;
	mRelayOpeningStage = RelayOpeningStage::Equip;
	mStartButton->SetLabel(mApp->GetString("RELAY_MATCH_PICK_CONFIRM", "Confirm"));
	mStartButton->mDrawStoneButton = false;
	mStartButton->Resize(154, 545, 156, 42);
	mSeedsInBank = 0;
	for (int i = 0; i < NUM_SEEDS_IN_CHOOSER; ++i)
	{
		auto& aChosen = mChosenSeeds[i];
		aChosen.mSeedState = aChosen.mSeedType == SEED_IMITATER ? SEED_PACKET_HIDDEN : SEED_IN_CHOOSER;
		aChosen.mImitaterType = SEED_NONE;
		GetSeedPositionInChooser(aChosen.mSeedType, aChosen.mX, aChosen.mY);
	}
	auto& aBank = *mBoard->mSeedBank;
	for (int i = 0; i < aBank.mNumPackets; ++i)
	{
		auto& aPacket = aBank.mSeedPackets[i];
		if (HasSeedForChooser(aPacket.mPacketType) && aPacket.mPacketType != mRelayLockedSeed &&
			(aPacket.mPacketType != SEED_IMITATER || (ExtensionPlants::CanBeImitated(aPacket.mImitaterType) &&
				HasSeedForChooser(aPacket.mImitaterType) && !SeedNotAllowedToPick(aPacket.mImitaterType))))
		{
			auto& aChosen = mChosenSeeds[aPacket.mPacketType];
			aChosen.mSeedState = SEED_IN_BANK;
			aChosen.mImitaterType = aPacket.mImitaterType;
			aChosen.mSeedIndexInBank = i;
			++mSeedsInBank;
			GetSeedPositionInBank(aChosen.mSeedIndexInBank, aChosen.mX, aChosen.mY);
		}
		aPacket.SetPacketType(SEED_NONE);
	}
	PlaceRelayLockedSeed();
	UpdateImitaterButton();
}

bool SeedChooserScreen::CanCancelRelayReady() const
{
	if (mRelayOpeningStage != RelayOpeningStage::Ready || !mMouseVisible || mRelayCancelReadyPending ||
		!mApp->IsRelayReady() || mApp->IsLeavingRelayRoom() || !mApp->mRelay->IsRoomConnected() ||
		mRelayWatchedMember || mRelayAugmentPage >= 0 || mApp->GetDialogCount() > 0)
		return false;
	const auto& aRoom = mApp->mRelay->GetRoom();
	const auto aSelf = std::ranges::find(aRoom.members, aRoom.self, &RelayClient::RoomMember::seat);
	return aRoom.phase == 'C' && aSelf != aRoom.members.end() && aSelf->loadoutReady;
}

bool SeedChooserScreen::HasRelayAugmentButton() const
{
	if (!mApp->IsRelayRoomMatch() || !mMouseVisible || mApp->IsLeavingRelayRoom())
		return false;
	if (mRelayWatchedMember)
	{
		const auto* target = RelayWatchedMember();
		return target && target->loadoutSlots > 0;
	}
	return !IsRelayDraft() && mRelayOpeningStage != RelayOpeningStage::EnemyVote;
}

bool SeedChooserScreen::IsRelayDraft() const
{
	return mApp->IsRelayRoomMatch() && mRelayOpeningStage != RelayOpeningStage::Equip && mRelayOpeningStage != RelayOpeningStage::Ready;
}

bool SeedChooserScreen::HasExtensionPage() const
{
	for (const auto& unit : ExtensionPlants::Units)
		if (HasSeedForChooser(unit.seed)) return true;
	return false;
}

bool SeedChooserScreen::HasSeedForChooser(SeedType theSeedType) const
{
	if (!IsChooserSeed(theSeedType) || (theSeedType >= SEED_EXT_FIRST && !ExtensionPlants::Available(theSeedType))) return false;
	if (mApp->IsRelayRoomMatch())
		return (mRelayLockedSeed != SEED_NONE && theSeedType == mRelayLockedSeed) ||
			std::ranges::find(mRelayOwnedSeeds, theSeedType) != mRelayOwnedSeeds.end();
	return (mRelayLockedSeed != SEED_NONE && theSeedType == mRelayLockedSeed) || mApp->HasSeedType(theSeedType);
}

std::string SeedChooserScreen::GetRelayOpeningStatus() const
{
	if (mApp->IsLeavingRelayRoom())
		return mApp->GetString("RELAY_MATCH_ENDING", "Leaving the room...");
	if (!mApp->mRelay->IsRoomConnected())
		return mApp->GetString("RELAY_MATCH_PICK_RECONNECT", "Reconnecting to the room...");
	if (mRelayCancelReadyPending)
		return mApp->GetString("RELAY_MATCH_PICK_SYNC_READY", "Syncing readiness...");
	if (mApp->IsRelayReady())
		return mApp->GetString("RELAY_MATCH_PICK_WAIT", "Waiting for teammates to ready up...");
	if (mRelayOpeningStage == RelayOpeningStage::Perk && mRelayPerkQuality == RelayPerkQuality::None)
		return mApp->GetString("RELAY_AUGMENT_QUALITY_WAIT", "Waiting for augment quality...");
	if (mRelayOpeningStage == RelayOpeningStage::Ready && !mRelayDraftPending.empty())
		return mApp->GetString("RELAY_AUGMENT_SYNC", "Syncing your augment choice...");
	return {};
}

bool SeedChooserScreen::CanChooseRelayOpeningOption() const
{
	return mMouseVisible && !mApp->IsRelayReady() && !mApp->IsLeavingRelayRoom() &&
		!mRelayCancelReadyPending && mRelayAugmentPage < 0 &&
		mApp->mRelay->IsRoomConnected() && mApp->GetDialogCount() == 0 &&
		(mTransmutationRewards.empty() || mTransmutationTicks >= TransmutationDuration) &&
		(mRelayOpeningStage != RelayOpeningStage::Perk || mRelayPerkQuality != RelayPerkQuality::None);
}

int SeedChooserScreen::RelayOpeningOptionCount() const
{
	if (!mTransmutationRewards.empty())
		return 0;
	if (mRelayOpeningStage == RelayOpeningStage::Perk)
		return static_cast<int>(std::ranges::count_if(mRelayPerkOptions, [](const auto* aPerk) { return aPerk != nullptr; }));
	if (mRelayOpeningStage == RelayOpeningStage::Plant)
		return static_cast<int>(std::min(mRelayPlantPool.size(), mRelayPlantOptions.size()));
	return 0;
}

void SeedChooserScreen::SyncScoreModeStageSun()
{
	if (!mBoard || !mApp || !mApp->mRelay)
		return;
	const auto& aRoom = mApp->mRelay->GetRoom();
	if (aRoom.gameMode != RelayClient::GameMode::Score || !aRoom.hasStageSun)
		return;
	const int syncedSun = std::clamp(aRoom.stageSunBalance, 0, 200000);
	if (mLastSyncedStageSun != syncedSun)
	{
		mLastSyncedStageSun = syncedSun;
		mBoard->mSunMoney = syncedSun;
		if (mBoard->IsCoopHost())
			mBoard->mCoopSun[0] = mBoard->mCoopSun[1] = syncedSun;
	}
}

int SeedChooserScreen::RelayOpeningHitTest(int x, int y) const
{
	if (!mTransmutationRewards.empty())
	{
		const auto contBox = RelayDraftUi::ComputeTransmutationContinueRect(mWidth);
		return contBox.Contains(x, y) ? RelayOpeningFooter : -1;
	}

	const int aCount = RelayOpeningOptionCount();
	if (mRelayOpeningStage == RelayOpeningStage::Plant)
	{
		const auto layout = RelayDraftUi::ComputePlantDraftLayout(mWidth, aCount);
		const auto hit = RelayDraftUi::HitTestPlantDraft(layout, HasRelayOpeningRefresh(), x, y);
		if (hit.kind == RelayDraftUi::HitKind::Card)
			return hit.index;
		if (hit.kind == RelayDraftUi::HitKind::Refresh)
			return RelayOpeningRefreshFirst + hit.index;
		return -1;
	}
	if (mRelayOpeningStage == RelayOpeningStage::Perk)
	{
		const bool showSkip = GetRelayOpeningStatus().empty() && !mCoopVoteDeadline && !mBoard->IsCoopHost();
		const auto layout = RelayDraftUi::ComputeHexDraftLayout(mWidth, aCount);
		const auto hit = RelayDraftUi::HitTestHexDraft(layout, HasRelayOpeningRefresh(), showSkip, x, y);
		if (hit.kind == RelayDraftUi::HitKind::Card)
			return hit.index;
		if (hit.kind == RelayDraftUi::HitKind::Refresh)
			return RelayOpeningRefreshFirst + hit.index;
		if (hit.kind == RelayDraftUi::HitKind::Skip)
			return RelayOpeningFooter;
		return -1;
	}
	return -1;
}

bool SeedChooserScreen::HasRelayOpeningRefresh() const
{
	return mTransmutationRewards.empty() && (mRelayOpeningStage == RelayOpeningStage::Perk || mRelayOpeningStage == RelayOpeningStage::Plant);
}

bool SeedChooserScreen::HasRelayOpeningReplacement(int theIndex) const
{
	if (mRelayOpeningStage == RelayOpeningStage::Perk)
		return theIndex >= 0 ? mRelayPerkReplacements[theIndex] != nullptr :
			std::ranges::any_of(mRelayPerkReplacements, [](const auto* aPerk) { return aPerk != nullptr; });
	return mRelayOpeningStage == RelayOpeningStage::Plant && mRelayPlantPool.size() > mRelayPlantOptions.size();
}

int SeedChooserScreen::GetRelayOpeningRefreshSunCost(int theIndex) const
{
	if (!mApp->mRelay || mApp->mRelay->GetRoom().gameMode != RelayClient::GameMode::Score || theIndex < 0 || theIndex >= 3)
		return 0;
	const auto& aRoom = mApp->mRelay->GetRoom();
	const unsigned aTier = mRelayOpeningStage == RelayOpeningStage::Perk
		? static_cast<unsigned>(std::max(0, mRelayPerkSlots[static_cast<size_t>(theIndex)].rerollTier))
		: aRoom.plantRerollTiers[static_cast<size_t>(theIndex)];
	static constexpr std::array<int, 6> kDefaults{5, 25, 50, 100, 200, 400};
	const size_t aClamped = std::min<size_t>(aTier, kDefaults.size() - 1);
	return ActiveGameConfig::Int(std::format("hex_corruption.scoreModeRefreshSunCosts.{}", aClamped),
		kDefaults[aClamped], 0, 9990);
}

int SeedChooserScreen::GetRelayOpeningRefreshCost(int theIndex) const
{
	if (mRelayOpeningStage == RelayOpeningStage::Perk)
		return RelayAugmentRefreshCosts[mRelayPerkRefreshCounts[theIndex]];
	return RelayRefreshCosts[mRelayPlantRefreshCounts[theIndex]];
}

void SeedChooserScreen::RefreshRelayOpeningOption(int theIndex)
{
	if (!CanChooseRelayOpeningOption() || mRelayPerkRerollPending || theIndex < 0 || theIndex >= RelayOpeningOptionCount() || !HasRelayOpeningReplacement(theIndex))
		return;
	const bool aUseFreeReroll = mApp->IsRelayScoreMode() && mApp->mRelay &&
		mApp->mRelay->GetRoom().freeRerollCharges > 0;
	if (!aUseFreeReroll)
	{
		const int aCost = GetRelayOpeningRefreshCost(theIndex);
		if (mApp->GetCoinBalance() < aCost)
			return;
		const int aSunCost = GetRelayOpeningRefreshSunCost(theIndex);
		if (aSunCost > 0 && (!mApp->mRelay || mApp->mRelay->GetRoom().stageSunBalance < aSunCost))
			return;
		if (!mApp->TrySpendRelayCoins(aCost))
		{
			mRelayRefreshSaveFailed = true;
			MarkDirty();
			return;
		}
		if (aSunCost > 0 && mBoard && mApp->IsRelayScoreMode())
		{
			const int nextSun = std::max(0, mBoard->mSunMoney - aSunCost);
			mBoard->mSunMoney = nextSun;
			if (mBoard->IsCoopHost())
				mBoard->mCoopSun[0] = mBoard->mCoopSun[1] = nextSun;
		}
	}
	ReplaceRelayOpeningOption(theIndex, aUseFreeReroll);
}

void SeedChooserScreen::ReplaceRelayOpeningOption(int theIndex, bool theFreeReroll)
{
	if (mRelayOpeningStage == RelayOpeningStage::Perk)
	{
		++mRelayPerkRefreshes;
		if (!theFreeReroll)
		{
			auto& aCount = mRelayPerkRefreshCounts[theIndex];
			aCount = std::min(aCount + 1, static_cast<unsigned>(std::size(RelayAugmentRefreshCosts) - 1));
		}
		mRelayPerkRerollPending = true;
		mRelayPerkRerollRevision = ++mRelayDraftRevision;
		mRelayPerkRerollSlot = theIndex;
		for (size_t t = 0; t < 3; ++t)
		{
			const auto* aCand = mRelayPerkTierReplacements[static_cast<size_t>(theIndex)][t];
			mRelayPerkRerollCandidates[t] = aCand ? std::string(aCand->id) : std::string("-");
		}
		if (mRelayDraftPending.empty())
		{
			mApp->mRelay->SendAugmentReroll(mRelayAugmentRound, mRelayPerkRerollRevision, mRelayPerkRerollSlot,
				mRelayPerkRerollCandidates[0], mRelayPerkRerollCandidates[1], mRelayPerkRerollCandidates[2]);
			mRelayPerkRerollSendAt = SDL_GetTicks() + 250;
		}
		else
		{
			mRelayPerkRerollSendAt = 0;
		}
	}
	else
	{
		mRelayPlantOptions[theIndex] = RollRelayReplacement(mRelayPlantPool, mRelayPlantOptions);
		if (!theFreeReroll)
		{
			auto& aCount = mRelayPlantRefreshCounts[theIndex];
			aCount = std::min(aCount + 1, static_cast<unsigned>(std::size(RelayRefreshCosts) - 1));
		}
		if (mApp->mRelay && mApp->mRelay->GetRoom().gameMode == RelayClient::GameMode::Score)
		{
			const int aRound = std::max(1, mRelayPlantPicksTotal - mRelayPlantPicksRemaining + 1);
			mApp->mRelay->SendPlantReroll(aRound, theIndex);
		}
		if (mCoopVoteDeadline)
		{
			++mCoopVoteRevision;
			mCoopVotes.fill(-1);
		}
	}
	mRelayRefreshSaveFailed = false;
	mApp->PlaySample(Sexy::SOUND_TAP);
	MarkDirty();
}

void SeedChooserScreen::ChooseRelayOpeningOption(int theOption)
{
	if (theOption >= RelayOpeningRefreshFirst)
	{
		RefreshRelayOpeningOption(theOption - RelayOpeningRefreshFirst);
		return;
	}
	if (!CanChooseRelayOpeningOption() || theOption < 0 ||
		(theOption >= RelayOpeningOptionCount() && theOption != RelayOpeningFooter))
		return;

	mRelayPressedOption = -1;
	mApp->PlaySample(Sexy::SOUND_TAP);
	const bool aFooter = theOption == RelayOpeningFooter;
	if (!mTransmutationRewards.empty())
	{
		if (aFooter && mTransmutationTicks >= TransmutationDuration)
		{
			mTransmutationRewards.clear();
			AdvanceRelayAugment();
		}
		return;
	}
	switch (mRelayOpeningStage)
	{
	case RelayOpeningStage::Perk:
		if (mRelayPerkQuality == RelayPerkQuality::None || mRelayPerkRerollPending)
			return;
		if (mBoard->IsCoopHost())
		{
			if (!aFooter && mCoopVoteDeadline && SDL_GetTicks() < mCoopVoteDeadline)
			{
				mCoopVotes[0] = theOption;
				ResolveCoopVote(false);
			}
			break;
		}
		mRelaySelectedSlot = aFooter ? -1 : theOption;
		mRelaySelectedPerk = aFooter ? nullptr : mRelayPerkOptions[theOption];
		FinishRelayAugment(aFooter ? RelayClient::AugmentStatus::Skipped : RelayClient::AugmentStatus::Selected);
		break;
	case RelayOpeningStage::Plant:
		if (aFooter)
			break;
		if (mBoard->IsCoopHost())
		{
			if (mCoopVoteDeadline && SDL_GetTicks() < mCoopVoteDeadline)
			{
				mCoopVotes[0] = theOption;
				ResolveCoopVote(false);
			}
			break;
		}
		AddRelayOpeningPlant(mRelayPlantOptions[theOption]);
		break;
	case RelayOpeningStage::EnemyVote:
	case RelayOpeningStage::Equip:
	case RelayOpeningStage::Ready:
		break;
	}
	MarkDirty();
}

void SeedChooserScreen::DrawTransmutationCards(Graphics* g, LawnApp& app, int width,
	const RelayPerkDefinition& selected, RelayPerkQuality quality,
	std::span<const RelayPerkState::HeldPerk> rewards, int ticks)
{
	const bool aCollapsing = ticks < TransmutationCollapseTicks;
	const int aCount = aCollapsing ? 1 : static_cast<int>(rewards.size());
	const auto aTitle = aCollapsing
		? RelayPerkTitle(&app, selected, quality)
		: app.GetString("RELAY_TRANSMUTATION_RESULT", "Transmutation rewards");
	const auto layout = RelayDraftUi::ComputeHexDraftLayout(width, std::max(1, aCount));
	RelayDraftUi::DrawDraftModalShell(g, layout.panel, layout.titleBox, aTitle, &app);
	const double timeSec = static_cast<double>(SDL_GetTicks()) / 1000.0;
	const bool aRevealed = !aCollapsing && ticks >= TransmutationDuration;
	for (int i = 0; i < aCount; ++i)
	{
		const auto& slotBoxes = layout.slots[static_cast<std::size_t>(i)];
		const auto& box = slotBoxes.card;
		const int aWidth = aCollapsing
			? box.w * (TransmutationCollapseTicks - ticks) / TransmutationCollapseTicks
			: box.w * (ticks - TransmutationCollapseTicks) / TransmutationRevealTicks;
		const int aCenter = box.x + box.w / 2;
		if (aWidth > 0)
		{
			const auto& aPerk = aCollapsing ? selected : *rewards[i].definition;
			const auto aQuality = aCollapsing ? quality : rewards[i].quality;
			RelayDraftUi::DraftRefreshSlotState noRefresh;
			auto slot = RelayDraftUi::BuildHexSlotState(app, aPerk, aQuality, !aCollapsing, noRefresh);
			if (aRevealed)
			{
				// After reveal finishes, draw card without card-box ClipRect, then run unclipped Layer-4 VFX below.
				RelayDraftUi::DrawHexCard(g, app, slotBoxes, slot, false, false, timeSec, i,
					app.mClientSettings.mReduceHighWaveEffects, false);
			}
			else
			{
				Graphics aCard(*g);
				aCard.ClipRect(aCenter - aWidth / 2, box.y, aWidth, box.h);
				RelayDraftUi::DrawHexCard(&aCard, app, slotBoxes, slot, false, false, timeSec, i,
					app.mClientSettings.mReduceHighWaveEffects, false);
			}
		}
		const int aFlash = std::abs(ticks - TransmutationCollapseTicks);
		if (aFlash < 8)
		{
			g->SetColor(Color(244, 208, 255, (8 - aFlash) * 22));
			g->FillRect(aCenter - 2, box.y, 4, box.h);
		}
	}
	// Top-level unclipped Layer-4 sparkle VFX pass once revealed so prismatic particles float freely past borders.
	if (aRevealed)
	{
		for (int i = 0; i < aCount; ++i)
		{
			const auto& slotBoxes = layout.slots[static_cast<std::size_t>(i)];
			RelayDraftUi::DraftRefreshSlotState noRefresh;
			auto slot = RelayDraftUi::BuildHexSlotState(app, *rewards[i].definition, rewards[i].quality, true, noRefresh);
			RelayDraftUi::DrawHexCardVfx(g, app, slotBoxes, slot, false, false, timeSec, i,
				app.mClientSettings.mReduceHighWaveEffects);
		}
	}
}

void SeedChooserScreen::DrawTransmutation(Graphics* g)
{
	const RelayPerkQuality aEffectiveQuality = (mRelaySelectedSlot >= 0 && mRelaySelectedSlot < 3)
		? static_cast<RelayPerkQuality>(std::clamp(mRelayPerkSlots[static_cast<size_t>(mRelaySelectedSlot)].effectiveTier, 1, 3))
		: mRelayPerkQuality;
	DrawTransmutationCards(g, *mApp, mWidth, *mRelaySelectedPerk, aEffectiveQuality, mTransmutationRewards, mTransmutationTicks);
	if (mTransmutationTicks >= TransmutationDuration)
	{
		const RelaySlateUi::Box footerBox = RelayDraftUi::ComputeTransmutationContinueRect(mWidth);
		const auto aStatus = GetRelayOpeningStatus();
		if (aStatus.empty())
		{
			const bool aHover = CanChooseRelayOpeningOption() && footerBox.Contains(mLastMouseX - mX, mLastMouseY - mY);
			const bool aDown = aHover && mRelayPressedOption == RelayOpeningFooter;
			RelayDraftUi::DrawHandPaintedPrimaryButton(g, *mApp, footerBox,
				mApp->GetString("RELAY_ONLINE_CONTINUE", "Continue"),
				aDown, aHover, true, RelaySlateUi::Colors::TextTitle);
		}
		else
		{
			RelaySlateUi::DrawTextClipped(g, aStatus, RelaySlateUi::BodyFont(), RelaySlateUi::Colors::StatusText,
				footerBox, DS_ALIGN_CENTER, false);
		}
	}
	mMenuButton->Draw(g);
}

void SeedChooserScreen::DrawRelayOpening(Graphics* g)
{
	if (!mTransmutationRewards.empty())
	{
		DrawTransmutation(g);
		return;
	}
	auto drawDraftScrim = [&]() {
		if (mBoard && mBoard->mCutScene &&
			(mBoard->mCutScene->IsBeforePreloading() ||
				(mBoard->mCutScene->mMutatorRevealTicks > 0 && !mBoard->mCutScene->mSeedChoosing)))
			return;
		if (mY >= SEED_CHOOSER_OFFSET_Y || (!mMouseVisible && mY > 0))
			return;
		const float vis = std::clamp(1.0f - static_cast<float>(std::max(0, mY)) / static_cast<float>(SEED_CHOOSER_OFFSET_Y), 0.0f, 1.0f);
		const int alpha = static_cast<int>(std::lround(148.0f * vis));
		if (alpha <= 0)
			return;
		g->SetColor(Color(6, 10, 18, alpha));
		g->FillFullScreenRect(Rect(0, 0, mWidth, mHeight));
	};
	const bool aShowRefresh = HasRelayOpeningRefresh();
	const bool aCanChoose = CanChooseRelayOpeningOption();
	const int aDisplayCoins = mApp->GetCoinBalance() * 10;
	const bool aChatBlockingHover = mApp->IsRelayRoomMatch() && mBoard &&
		(Chat::IsOpen() || Chat::Captured() || Chat::Hit(*mBoard, mLastMouseX, mLastMouseY));
	const int aMouseX = (!aChatBlockingHover && mApp->mWidgetManager->mMouseIn) ? (mLastMouseX - mX) : -9999;
	const int aMouseY = (!aChatBlockingHover && mApp->mWidgetManager->mMouseIn) ? (mLastMouseY - mY) : -9999;
	const double aTimeSec = static_cast<double>(SDL_GetTicks()) / 1000.0;

	RelayDraftUi::HitResult aPressedHit;
	if (mRelayPressedOption == RelayOpeningFooter)
		aPressedHit = {RelayDraftUi::HitKind::Skip, 0};
	else if (mRelayPressedOption >= RelayOpeningRefreshFirst)
		aPressedHit = {RelayDraftUi::HitKind::Refresh, mRelayPressedOption - RelayOpeningRefreshFirst};
	else if (mRelayPressedOption >= 0)
		aPressedHit = {RelayDraftUi::HitKind::Card, mRelayPressedOption};

	const auto& aRoom = mApp->mRelay->GetRoom();
	const int aCount = RelayOpeningOptionCount();
	const auto aStatus = GetRelayOpeningStatus();

#ifndef NDEBUG
	if (mDebugDraftPreviewMode == 1)
	{
		drawDraftScrim();
		auto preview = RelayDraftUi::BuildDebugPreviewPlantModel(RelayDraftUi::DraftGameMode::Score);
		RelayDraftUi::DrawPlantDraft(g, *mApp, preview, mWidth, aMouseX, aMouseY, aPressedHit, aTimeSec, mRelayStageInfoTooltipPinned);
		mMenuButton->Draw(g);
		return;
	}
	if (mDebugDraftPreviewMode == 2 || mDebugDraftPreviewMode == 3)
	{
		drawDraftScrim();
		auto preview = RelayDraftUi::BuildDebugPreviewHexModel(mDebugDraftPreviewMode == 3);
		preview.mLowFxMode = mApp->mClientSettings.mReduceHighWaveEffects;
		RelayDraftUi::DrawHexDraft(g, *mApp, preview, mWidth, aMouseX, aMouseY, aPressedHit, aTimeSec);
		mMenuButton->Draw(g);
		return;
	}
#endif

	const bool aIsScoreMode = aRoom.gameMode == RelayClient::GameMode::Score;
	const auto aDraftMode = aIsScoreMode ? RelayDraftUi::DraftGameMode::Score : RelayDraftUi::DraftGameMode::Race;
	const int aBaseRefreshSun = ActiveGameConfig::Int("hex_corruption.scoreModeRefreshSunCosts.0", 5, 0, 9990);
	const int aFreeRerolls = aIsScoreMode ? std::max(0, aRoom.freeRerollCharges) : 0;
	const int aFreeRerollMax = ScoreModeRules::FrugalRerollChargesPerStage();
	const int aLiveStageSun = (aIsScoreMode && aRoom.hasStageSun && mBoard && mLastSyncedStageSun == aRoom.stageSunBalance)
		? std::clamp(mBoard->mSunMoney, 0, 200000)
		: aRoom.stageSunBalance;
	std::string aStagePillText;
	if (aIsScoreMode && aRoom.hasStage)
	{
		std::string mapName;
		const auto aStageBg = static_cast<BackgroundType>(aRoom.stage.map);
		const MapTheme aRawTheme = MapThemeManager::FromUint8(aRoom.stage.mapTheme);
		const bool aHasEffectiveTheme = aRawTheme != MapTheme::Classic &&
			MapThemeManager::IsCompatibleWithBackground(aRawTheme, aStageBg) &&
			MapThemeManager::IsThemeInstalled(aRawTheme) &&
			!MapThemeManager::IsLoadFailed(aRawTheme);
		if (aHasEffectiveTheme && aRawTheme == MapTheme::AncientEgypt)
			mapName = mApp->GetString("HEX_TEST_MAP_EGYPT", "Ancient Egypt");
		else if (aHasEffectiveTheme && aRawTheme == MapTheme::DarkAges)
			mapName = mApp->GetString("HEX_TEST_MAP_DARK_AGES", "Dark Ages");
		else switch (static_cast<int>(aRoom.stage.map))
		{
		case 0: mapName = mApp->GetString("HEX_TEST_MAP_DAY", "Day Lawn"); break;
		case 1: mapName = mApp->GetString("HEX_TEST_MAP_NIGHT", "Night Lawn"); break;
		case 2: mapName = mApp->GetString("HEX_TEST_MAP_POOL", "Pool"); break;
		case 3: mapName = mApp->GetString("HEX_TEST_MAP_FOG", "Fog Pool"); break;
		case 4: mapName = mApp->GetString("HEX_TEST_MAP_ROOF", "Roof"); break;
		default: break;
		}
		if (!mapName.empty())
			aStagePillText = std::format("P{} · {}", aRoom.stage.index, mapName);
	}

	if (mRelayOpeningStage == RelayOpeningStage::Plant)
	{
		RelayDraftUi::PlantDraftViewModel vm;
		vm.mHeader.mMode = aDraftMode;
		const int aTotal = std::max(mRelayPlantPicksTotal, 1);
		vm.mHeader.mQueueTotal = aTotal;
		vm.mHeader.mQueueCurrent = std::clamp(aTotal - mRelayPlantPicksRemaining + 1, 1, aTotal);
		vm.mHeader.mStageInfoText = aStagePillText;
		vm.mHeader.mCoinBalance = aDisplayCoins;
		vm.mHeader.mShowStageSun = aIsScoreMode && aRoom.hasStageSun;
		vm.mHeader.mStageSunBalance = aLiveStageSun;
		vm.mTitle = mApp->GetString("RELAY_DRAFT_PLANT_TITLE", "Choose a Plant Card");
		vm.mOptionCount = aCount;
		vm.mInteractive = aCanChoose;

		bool aHasReplacement = false;
		bool aHasAffordableReplacement = false;
		bool aSunBlocked = false;
		for (int i = 0; i < aCount; ++i)
		{
			RelayDraftUi::DraftRefreshSlotState r;
			r.mVisible = aShowRefresh;
			if (aShowRefresh)
			{
				r.mCoinCost = GetRelayOpeningRefreshCost(i) * 10;
				r.mExhausted = !HasRelayOpeningReplacement(i);
				r.mUseDualSunCost = aIsScoreMode;
				r.mBaseSunCost = aBaseRefreshSun;
				r.mSunCost = GetRelayOpeningRefreshSunCost(i);
				r.mFreeRerollCharges = aFreeRerolls;
				r.mFreeRerollMax = aFreeRerollMax;
				r.SyncDerivedFlags(aDisplayCoins, aLiveStageSun, true, aCanChoose);
				aHasReplacement |= !r.mExhausted;
				aHasAffordableReplacement |= (!r.mExhausted && !r.mCoinInsufficient && !r.mSunInsufficient);
				aSunBlocked |= (!r.mExhausted && !r.mCoinInsufficient && r.mSunInsufficient);
			}
			vm.mSlots[static_cast<std::size_t>(i)] = RelayDraftUi::BuildPlantSlotState(*mApp, mRelayPlantOptions[i], r);
		}

		if (!aStatus.empty())
		{
			vm.mStatusNotice = aStatus;
		}
		else if (aShowRefresh && aCanChoose)
		{
			if (mRelayRefreshSaveFailed)
			{
				vm.mStatusNotice = mApp->GetString("RELAY_OPENING_REFRESH_SAVE_FAILED", "Could not save the coin balance.");
				vm.mNoticeIsError = true;
			}
			else if (!aHasReplacement)
			{
				vm.mStatusNotice = mApp->GetString("RELAY_OPENING_REFRESH_EXHAUSTED", "All eligible options are shown.");
			}
			else if (!aHasAffordableReplacement)
			{
				vm.mStatusNotice = aSunBlocked
					? mApp->GetString("RELAY_OPENING_REFRESH_NO_SUN", "Not enough stage sun to refresh.")
					: mApp->GetString("RELAY_OPENING_REFRESH_NO_COINS", "Not enough coins to refresh.");
				vm.mNoticeIsError = true;
			}
		}

		if (mCoopVoteDeadline)
		{
			vm.mShowCoopVotes = true;
			vm.mCoopVotes = mCoopVotes;
			if (aStatus.empty())
			{
				const auto now = SDL_GetTicks();
				const uint64_t aRemainMs = mCoopVoteDeadline - std::min<uint64_t>(now, mCoopVoteDeadline);
				vm.mShowCoopCountdown = true;
				vm.mCoopCountdownSeconds = static_cast<int>((aRemainMs + 999) / 1000);
				vm.mCoopCountdownRatio = std::clamp(static_cast<float>(aRemainMs) / 20000.0f, 0.0f, 1.0f);
				vm.mCoopCountdownLabel = std::vformat(mApp->GetString("RELAY_OPENING_TIME_LEFT", "Left {}s"),
					std::make_format_args(vm.mCoopCountdownSeconds));
			}
		}

		if (aCount > 0 || !aStatus.empty())
			drawDraftScrim();
		RelayDraftUi::DrawPlantDraft(g, *mApp, vm, mWidth, aMouseX, aMouseY, aPressedHit, aTimeSec, mRelayStageInfoTooltipPinned);
		mMenuButton->Draw(g);
		return;
	}

	if (mRelayOpeningStage == RelayOpeningStage::Perk)
	{
		RelayDraftUi::HexDraftViewModel vm;
		vm.mHeader.mMode = aDraftMode;
		const int aTotalRounds = std::max(mRelayAugmentRound, aRoom.hasStage ? std::max(1, aRoom.stage.augmentRounds) : 1);
		vm.mHeader.mQueueCurrent = std::clamp(mRelayAugmentRound, 1, aTotalRounds);
		vm.mHeader.mQueueTotal = aTotalRounds;
		vm.mHeader.mStageInfoText = aStagePillText;
		const auto* aActiveDraft = RelayAugmentFor(aRoom.self, mRelayAugmentRound);
		vm.mHeader.mIsYetiBonusHex = (aActiveDraft && aActiveDraft->source == RelayClient::AugmentSource::Yeti);
		vm.mHeader.mCoinBalance = aDisplayCoins;
		vm.mHeader.mShowStageSun = aIsScoreMode && aRoom.hasStageSun;
		vm.mHeader.mStageSunBalance = aLiveStageSun;
		vm.mTitle = mApp->GetString("RELAY_OPENING_PERK_TITLE", "Choose an Augment");
		vm.mOptionCount = aCount;
		vm.mInteractive = aCanChoose && !mRelayPerkRerollPending;
		vm.mLowFxMode = mApp->mClientSettings.mReduceHighWaveEffects;

		bool aHasReplacement = false;
		bool aHasAffordableReplacement = false;
		bool aSunBlocked = false;
		for (int i = 0; i < aCount; ++i)
		{
			const auto& aSlotMeta = mRelayPerkSlots[static_cast<std::size_t>(i)];
			const auto aSlotQuality = static_cast<RelayPerkQuality>(std::clamp(aSlotMeta.effectiveTier, 1, 3));
			RelayDraftUi::DraftRefreshSlotState r;
			r.mVisible = aShowRefresh;
			if (aShowRefresh)
			{
				r.mCoinCost = GetRelayOpeningRefreshCost(i) * 10;
				r.mExhausted = !HasRelayOpeningReplacement(i);
				r.mUseDualSunCost = aIsScoreMode;
				r.mBaseSunCost = aBaseRefreshSun;
				r.mSunCost = GetRelayOpeningRefreshSunCost(i);
				r.mFreeRerollCharges = aFreeRerolls;
				r.mFreeRerollMax = aFreeRerollMax;
				r.SyncDerivedFlags(aDisplayCoins, aLiveStageSun, false, vm.mInteractive);
				aHasReplacement |= !r.mExhausted;
				aHasAffordableReplacement |= (!r.mExhausted && !r.mCoinInsufficient && !r.mSunInsufficient);
				aSunBlocked |= (!r.mExhausted && !r.mCoinInsufficient && r.mSunInsufficient);
			}
			vm.mSlots[static_cast<std::size_t>(i)] = RelayDraftUi::BuildHexSlotState(
				*mApp, *mRelayPerkOptions[i], aSlotQuality, false, r,
				aSlotMeta.frameState, aSlotMeta.promotionSteps, aSlotMeta.pollutionId,
				mRelayPerkPurifiedTimers[static_cast<std::size_t>(i)],
				mRelayPerkPromotedTimers[static_cast<std::size_t>(i)]);
			vm.mSlots[i].mNextRerollGuarantee = aSlotMeta.nextRerollGuarantee;
		}

		if (!aStatus.empty())
		{
			vm.mShowSkipButton = false;
			vm.mFooterCaption = aStatus;
		}
		else if (mCoopVoteDeadline)
		{
			vm.mShowSkipButton = false;
			vm.mShowCoopVotes = true;
			vm.mCoopVotes = mCoopVotes;
			const auto now = SDL_GetTicks();
			const uint64_t aRemainMs = mCoopVoteDeadline - std::min<uint64_t>(now, mCoopVoteDeadline);
			vm.mShowCoopCountdown = true;
			vm.mCoopCountdownSeconds = static_cast<int>((aRemainMs + 999) / 1000);
			vm.mCoopCountdownRatio = std::clamp(static_cast<float>(aRemainMs) / 20000.0f, 0.0f, 1.0f);
			vm.mCoopCountdownLabel = std::vformat(mApp->GetString("RELAY_OPENING_TIME_LEFT", "Left {}s"),
				std::make_format_args(vm.mCoopCountdownSeconds));
		}
		else
		{
			vm.mShowSkipButton = !mBoard->IsCoopHost();
			vm.mSkipLabel = mApp->GetString("RELAY_OPENING_SKIP", "Skip");
			vm.mSkipEnabled = vm.mInteractive;
		}

		if (aShowRefresh && aCanChoose && aStatus.empty())
		{
			if (mRelayRefreshSaveFailed)
			{
				vm.mStatusNotice = mApp->GetString("RELAY_OPENING_REFRESH_SAVE_FAILED", "Could not save the coin balance.");
				vm.mNoticeIsError = true;
			}
			else if (!aHasReplacement)
			{
				vm.mStatusNotice = mApp->GetString("RELAY_OPENING_REFRESH_EXHAUSTED", "All eligible options are shown.");
			}
			else if (!aHasAffordableReplacement)
			{
				vm.mStatusNotice = aSunBlocked
					? mApp->GetString("RELAY_OPENING_REFRESH_NO_SUN", "Not enough stage sun to refresh.")
					: mApp->GetString("RELAY_OPENING_REFRESH_NO_COINS", "Not enough coins to refresh.");
				vm.mNoticeIsError = true;
			}
		}

		if (aCount > 0 || !aStatus.empty())
			drawDraftScrim();
		vm.mShowStatPanels = true;
		vm.mStats = RelayDraftUi::BuildHexDraftStats(*mApp, mBoard, mRelayOpenStatWing);
		RelayDraftUi::DrawHexDraft(g, *mApp, vm, mWidth, aMouseX, aMouseY, aPressedHit, aTimeSec);
		mMenuButton->Draw(g);
		return;
	}
}

int SeedChooserScreen::PickFromWeightedArrayUsingSpecialRandSeed(PvzpWeightedArray* theArray, int theCount, MTRand& theLevelRNG)
{
	int aTotalWeight = 0;
	for (int i = 0; i < theCount; i++)
		aTotalWeight += theArray[i].mWeight;
	DBG_ASSERT(aTotalWeight > 0);

	int aRndResult = theLevelRNG.Next((unsigned long)aTotalWeight);
	int aWeight = 0;
	for (int j = 0; j < theCount; j++)
	{
		aWeight += theArray[j].mWeight;
		if (aWeight > aRndResult) return theArray[j].mItem;
	}
	DBG_ASSERT(false);
	unreachable();
}

void SeedChooserScreen::CrazyDavePickSeeds()
{
	PvzpWeightedArray aSeedArray[NUM_SEED_TYPES];
	for (SeedType aSeedType = SEED_PEASHOOTER; aSeedType < NUM_SEEDS_IN_CHOOSER; aSeedType = (SeedType)(aSeedType + 1))
	{
		aSeedArray[aSeedType].mItem = aSeedType;
		if (!mApp->HasSeedType(aSeedType) || SeedNotRecommendedToPick(aSeedType) || SeedNotAllowedToPick(aSeedType) || Plant::IsUpgrade(aSeedType) ||
			aSeedType == SEED_IMITATER || aSeedType == SEED_UMBRELLA || aSeedType == SEED_BLOVER)
		{
			aSeedArray[aSeedType].mWeight = 0;
		}
		else
		{
			aSeedArray[aSeedType].mWeight = 1;
		}
	}
	if (mBoard->mZombieAllowed[ZOMBIE_BUNGEE] || mBoard->mZombieAllowed[ZOMBIE_CATAPULT])
	{
		aSeedArray[SEED_UMBRELLA].mWeight = 1;
	}
	if (mBoard->mZombieAllowed[ZOMBIE_BALLOON] || mBoard->StageHasFog())
	{
		aSeedArray[SEED_BLOVER].mWeight = 1;
	}
	if (mBoard->StageHasRoof())
	{
		aSeedArray[SEED_TORCHWOOD].mWeight = 0;
	}

	MTRand aLevelRNG = MTRand(mBoard->GetLevelRandSeed());
	for (int i = 0; i < 3; i++)
	{
		SeedType aPickedSeed = (SeedType)PickFromWeightedArrayUsingSpecialRandSeed(aSeedArray, NUM_SEEDS_IN_CHOOSER, aLevelRNG);
		aSeedArray[aPickedSeed].mWeight = 0;
		ChosenSeed& aChosenSeed = mChosenSeeds[aPickedSeed];

		int aPosX = mBoard->GetSeedPacketPositionX(i);
		aChosenSeed.mX = aPosX;
		aChosenSeed.mY = 8;
		aChosenSeed.mStartX = aPosX;
		aChosenSeed.mStartY = 8;
		aChosenSeed.mEndX = aPosX;
		aChosenSeed.mEndY = 8;
		aChosenSeed.mSeedState = SEED_IN_BANK;
		aChosenSeed.mSeedIndexInBank = i;
		aChosenSeed.mCrazyDavePicked = true;
		mSeedsInBank++;
	}
}

bool SeedChooserScreen::Has7Rows()
{
	if (mApp->IsRelayRoomMatch())
		return true;

	// PlayerInfo* aPlayer = mApp->mPlayerInfo; // unused
	if (mApp->HasFinishedAdventure() || mApp->mPlayerInfo->mPurchases[STORE_ITEM_PLANT_GATLINGPEA]) return true;
	for (SeedType aSeedType = SEED_TWINSUNFLOWER; aSeedType <= SEED_COBCANNON; aSeedType = (SeedType)(aSeedType + 1))
		if (mApp->HasSeedType(aSeedType)) return true;
	return false;
}

void SeedChooserScreen::GetSeedPositionInChooser(int theIndex, int& x, int& y)
{
	if (mApp->IsRelayRoomMatch() && theIndex != SEED_IMITATER)
	{
		const auto rect = RelaySeedRect(static_cast<SeedType>(theIndex));
		x = rect.mX + (mBoard->IsCoopHost() ? CoopHudView::GetLayout(*mApp).coopX : 0);
		y = rect.mY;
	}
	else if (theIndex == SEED_IMITATER)
	{
		const auto rect = ImitaterRect();
		x = rect.mX;
		y = rect.mY;
	}
	else
	{
		if (theIndex >= SEED_EXT_FIRST) theIndex = ExtensionPlants::Index(theIndex);
		int aRow = theIndex / 8;
		int aCol = theIndex % 8;

		x = aCol * 53 + 22;
		if (Has7Rows())
		{
			y = aRow * 70 + 123;
		}
		else
		{
			y = aRow * 73 + 128;
		}
	}
}

void SeedChooserScreen::GetSeedPositionInBank(int theIndex, int& x, int& y)
{
	x = mBoard->GetSeedBankHudX() - mX + mBoard->GetSeedPacketPositionX(theIndex);
	y = mBoard->mSeedBank->mY - mY + 8;
}

SeedChooserScreen::~SeedChooserScreen() = default;

unsigned int SeedChooserScreen::SeedNotRecommendedToPick(SeedType theSeedType)
{
	return mBoard->SeedNotRecommendedForLevel(theSeedType);
}

bool SeedChooserScreen::SeedNotAllowedToPick(SeedType theSeedType)
{
	if (mApp->IsRelayScoreMode() && ScoreModeRules::IsBannedSunPlant(theSeedType))
		return true;
	return mApp->mGameMode == GAMEMODE_CHALLENGE_LAST_STAND && (Plant::ProducesSun(theSeedType) || theSeedType == SEED_SEASHROOM || theSeedType == SEED_PUFFSHROOM);
}

bool SeedChooserScreen::SeedNotAllowedDuringTrial(SeedType theSeedType)
{
	return !mApp->IsRelayRoomMatch() && mApp->IsTrialStageLocked() && (theSeedType == SEED_SQUASH || theSeedType == SEED_THREEPEATER);
}

void SeedChooserScreen::SyncRelayLoadoutPreview()
{
	const auto& aRoom = mApp->mRelay->GetRoom();
	if (aRoom.phase != 'C' || !mApp->mRelay->IsRoomConnected() ||
		(mRelayOpeningStage != RelayOpeningStage::Equip && mRelayOpeningStage != RelayOpeningStage::Ready))
		return;
	const uint64_t aNow = SDL_GetTicks();
	if (aNow < mRelayLoadoutSendAt)
		return;
	const auto aSelf = std::ranges::find(aRoom.members, aRoom.self, &RelayClient::RoomMember::seat);
	if (aSelf == aRoom.members.end())
		return;
	const auto& aBank = *mBoard->mSeedBank;
	const auto append = [](std::string& list, int seed) {
		if (!list.empty())
			list += ',';
		list += std::to_string(seed);
	};
	std::string aPool, aPicked;
	for (const auto aSeed : mRelayOwnedSeeds)
		append(aPool, aSeed);
	if (mRelayLockedSeed != SEED_NONE && std::ranges::find(mRelayOwnedSeeds, mRelayLockedSeed) == mRelayOwnedSeeds.end())
		append(aPool, mRelayLockedSeed);
	for (int i = 0; i < aBank.mNumPackets; ++i)
	{
		SeedType aSeed = aBank.mSeedPackets[i].mPacketType;
		SeedType anImitater = aBank.mSeedPackets[i].mImitaterType;
		if (mRelayOpeningStage == RelayOpeningStage::Equip)
		{
			aSeed = FindSeedInBank(i);
			anImitater = aSeed == SEED_IMITATER ? mChosenSeeds[aSeed].mImitaterType : SEED_NONE;
		}
		if (aSeed == SEED_NONE)
			continue;
		append(aPicked, aSeed);
		append(aPicked, anImitater == SEED_NONE ? SEED_LOADOUT_EMPTY : anImitater);
	}
	const auto aPreview = std::format("{} {} {}", aBank.mNumPackets,
		aPool.empty() ? "-" : aPool, aPicked.empty() ? "-" : aPicked);
	if (aPreview != aSelf->loadoutPreview)
	{
		mApp->mRelay->SendRoomCommand(std::format("LOADOUT_PREVIEW {} {}", aRoom.match, aPreview));
		mRelayLoadoutSendAt = aNow + 200;
	}
}

void SeedChooserScreen::DrawRelayWatchedLoadout(Graphics* g, const RelayClient::RoomMember& theMember)
{
	const bool aHasImitater = std::ranges::find(theMember.loadoutPool, SEED_IMITATER) != theMember.loadoutPool.end();
	const uint8_t aTrophyTier = static_cast<uint8_t>(std::clamp<int>(theMember.sunflowerTrophy, 0, 2));
	DrawSeedChooserBackground(g, aHasImitater, aTrophyTier);
	const int aExtraWidth = mBoard->GetSeedBankExtraWidth(theMember.loadoutSlots);
	Image* aBankImg = SeedTrophyFrameStyle::GetTrophyImage(IMAGE_SEEDBANK, aTrophyTier);
	const int aBankWidth = aBankImg->mWidth;
	g->DrawImage(aBankImg, 0, 0);
	g->DrawImage(aBankImg, aBankWidth - 12, 0,
		Rect(aBankWidth - aExtraWidth - 12, 0, aExtraWidth + 12, aBankImg->mHeight));
	if (aTrophyTier > 0)
		SeedTrophyFrameStyle::DrawSeedBankTrophyOverlay(g, 0, 0, aBankWidth + aExtraWidth, aBankImg->mHeight, aTrophyTier);
	const auto& aCards = theMember.loadoutCards;
	const auto anEffectTick = static_cast<unsigned>(SDL_GetTicks() / 10);
	const int aBonusSlot = theMember.loadoutSlots > 0 && mBoard->CanOfferBottomlessPocket() &&
		theMember.heldAugments.HasEffect(RelayPerkEffect::BottomlessPocket, SEED_NONE) ? theMember.loadoutSlots - 1 : -1;
	const int aLockSlot = mBoard->StageLockedSlot(theMember.loadoutSlots, aBonusSlot, theMember.coopPartner.has_value());
	const auto aLockCard = std::ranges::find_if(aCards, [this](const auto& card) {
		return mBoard->IsStageLockedSeed(card.first);
	});
	const int aLockIndex = static_cast<int>(aLockCard - aCards.begin());
	const bool aLockedSeed = aLockCard != aCards.end();
	for (int i = 0; i < theMember.loadoutSlots; ++i)
	{
		const int x = mBoard->GetSeedPacketPositionX(i, theMember.loadoutSlots);
		const bool aMagazine = !(((mBoard->HasFullPool() && !mBoard->HasFrozenPool()) || mBoard->HasWaterwayLockedLilyPad()) && i == aLockSlot) &&
			theMember.heldAugments.MagazineCapacity(i, theMember.loadoutSlots) == 2;
		if (aMagazine)
			DrawMagazineBase(g, x, 8);
		const bool aLockedSlot = aLockedSeed && i == aLockSlot;
		int aCardIndex = i - (aLockedSeed && i > aLockSlot);
		if (aLockedSlot)
			aCardIndex = aLockIndex;
		else if (aLockedSeed && aCardIndex >= aLockIndex)
			++aCardIndex;
		if (static_cast<size_t>(aCardIndex) < aCards.size())
		{
			const auto [aSeed, anImitater] = aCards[aCardIndex];
			DrawSeedPacket(g, x, 8, aSeed, anImitater, 0, 255, true, false, 0, -1, aMagazine, false, true,
				i == aBonusSlot ? static_cast<int>(anEffectTick) : -1);
			if (aMagazine)
				DrawMagazineDetails(g, x, 8, anEffectTick, 0, 0, 0);
		}
		else if (!aMagazine)
		{
			g->DrawImage(IMAGE_SEEDPACKETSILHOUETTE, x, 8);
			if (i == aBonusSlot)
				DrawPocketSlotLight(g, x, 8, static_cast<int>(anEffectTick), true);
		}
		const bool aReservedSlot = (mBoard->HasGiantTossArenaMutator() || mBoard->HasLightningNight() ||
			(mBoard->HasFullPool() && !mBoard->HasFrozenPool()) || mBoard->HasWaterwayLockedLilyPad()) && i == aLockSlot;
		const bool aSlotMachine = !aReservedSlot && theMember.heldAugments.SlotMachineBonus(i).slotCount > 0;
		DrawRelaySeedPacketEffects(g, x, 8, anEffectTick, false, aSlotMachine, false);
	}
	const auto aTitle = std::vformat(mApp->GetString("RELAY_LOADOUT_WATCH", "{}'s plant selection"),
		std::make_format_args(theMember.name));
	Graphics aTitleGraphics(*g);
	const bool pages = ExtensionPlants::InPool(theMember.loadoutPool);
	const bool extra = pages && mWatchExtensionPage;
	if (pages) DrawPageButton(*mApp, g, 0, extra);
	aTitleGraphics.ClipRect(58, 91, pages ? 250 : 342, 27);
	PvzpDrawString(&aTitleGraphics, aTitle, pages ? 180 : 229, 110, FONT_DWARVENTODCRAFT18YELLOW, Color::White, DS_ALIGN_CENTER);

	for (int i = SEED_PEASHOOTER; i < NUM_SEEDS_IN_CHOOSER; ++i)
	{
		const auto aSeed = static_cast<SeedType>(i);
		if (!IsChooserSeed(i) || (i != SEED_IMITATER && ((i >= SEED_EXT_FIRST) != extra || (extra && !ExtensionPlants::Available(i))))) continue;
		int x, y;
		GetSeedPositionInChooser(aSeed, x, y);
		const bool aSelected = std::ranges::find(theMember.loadoutCards, aSeed, &std::pair<SeedType, SeedType>::first) !=
			theMember.loadoutCards.end();
		if (aSeed == SEED_IMITATER)
		{
			if (aHasImitater)
				g->DrawImage(aSelected ? IMAGE_IMITATERSEEDDISABLED : IMAGE_IMITATERSEED, x, y);
		}
		else if (std::ranges::find(theMember.loadoutPool, aSeed) != theMember.loadoutPool.end())
			DrawSeedPacket(g, x, y, aSeed, SEED_NONE, 0, aSelected ? 55 : 255, true, false);
		else
			g->DrawImage(IMAGE_SEEDPACKETSILHOUETTE, x, y);
	}
	PvzpDrawString(g, theMember.loadoutReady ?
		mApp->GetString("RELAY_LOADOUT_WATCH_READY", "Ready") :
		mApp->GetString("RELAY_LOADOUT_WATCH_PICKING", "Choosing plants..."),
		229, 569, FONT_BRIANNETOD16, Color::White, DS_ALIGN_CENTER);
}

const RelayClient::RoomMember* SeedChooserScreen::RelayWatchedMember() const
{
	const auto& aMembers = mApp->mRelay->GetRoom().members;
	const auto aTarget = std::ranges::find(aMembers, mRelayWatchedMember, &RelayClient::RoomMember::id);
	return aTarget == aMembers.end() ? nullptr : &*aTarget;
}

Rect SeedChooserScreen::RelayObserverBackRect() const
{
	Rect aBack = RelayOpeningFooterRect(mWidth);
	if (const auto* aTarget = RelayWatchedMember(); aTarget && aTarget->loadoutSlots)
		aBack.mX = mWidth - aBack.mWidth - 28;
	return aBack;
}

void SeedChooserScreen::DrawRelayAugmentObserver(Graphics* g)
{
	if (const auto* aTarget = RelayWatchedMember())
	{
		const auto& aRoom = mApp->mRelay->GetRoom();
		const auto aObsMode = aRoom.gameMode == RelayClient::GameMode::Score
			? RelayDraftUi::DraftGameMode::Score : RelayDraftUi::DraftGameMode::Race;
		const double aTimeSec = static_cast<double>(SDL_GetTicks()) / 1000.0;
		const RelayDraftUi::HitResult noPress;
		if (aTarget->loadoutSlots)
			DrawRelayWatchedLoadout(g, *aTarget);
		else if (!aTarget->plantDraftCandidates.empty())
		{
			RelayDraftUi::PlantDraftViewModel vm;
			vm.mHeader.mMode = aObsMode;
			vm.mHeader.mQueueCurrent = std::max(1, aTarget->plantDraftRound);
			vm.mHeader.mQueueTotal = std::max(vm.mHeader.mQueueCurrent, aTarget->plantDraftTotal);
			vm.mHeader.mCoinBalance = mApp->GetCoinBalance() * 10;
			vm.mTitle = mApp->GetString("RELAY_DRAFT_PLANT_TITLE", "Choose a Plant Card");
			vm.mInteractive = false;
			vm.mFooterCaption = aTarget->name;
			const int aCount = std::min<int>(static_cast<int>(aTarget->plantDraftCandidates.size()), 3);
			vm.mOptionCount = aCount;
			RelayDraftUi::DraftRefreshSlotState noRefresh;
			for (int i = 0; i < aCount; ++i)
				vm.mSlots[static_cast<std::size_t>(i)] = RelayDraftUi::BuildPlantSlotState(*mApp, aTarget->plantDraftCandidates[i], noRefresh);
			RelayDraftUi::DrawPlantDraft(g, *mApp, vm, mWidth, -9999, -9999, noPress, aTimeSec);
		}
		else
		{
			RelayDraftUi::HexDraftViewModel vm;
			vm.mHeader.mMode = aObsMode;
			vm.mHeader.mCoinBalance = mApp->GetCoinBalance() * 10;
			vm.mTitle = std::vformat(mApp->GetString("RELAY_AUGMENT_WATCH", "{}'s Augments"), std::make_format_args(aTarget->name));
			vm.mInteractive = false;
			vm.mShowSkipButton = false;
			vm.mLowFxMode = mApp->mClientSettings.mReduceHighWaveEffects;
			const auto* aDraft = RelayAugmentFor(aTarget->seat);
			vm.mHeader.mIsYetiBonusHex = (aDraft && aDraft->source == RelayClient::AugmentSource::Yeti);
			std::string aStatus;
			RelayDraftUi::DraftRefreshSlotState noRefresh;
			if (!aDraft || aDraft->revision == 0)
				aStatus = mApp->GetString("RELAY_AUGMENT_WATCH_WAIT", "Waiting for their augment choices...");
			else if (aDraft->status == RelayClient::AugmentStatus::Skipped || aDraft->status == RelayClient::AugmentStatus::Empty)
				aStatus = mApp->GetString("RELAY_AUGMENT_WATCH_SKIPPED", "Augment skipped.");
			else
			{
				const auto aDefinitions = GetRelayPerkDefinitions();
				if (!aDraft->rewards.empty())
				{
					const int aCount = std::min<int>(static_cast<int>(aDraft->rewards.size()), 3);
					int placed = 0;
					for (int i = 0; i < aCount; ++i)
					{
						const auto& [aQuality, anId] = aDraft->rewards[i];
						const auto aReward = std::ranges::find(aDefinitions, anId, &RelayPerkDefinition::id);
						if (aReward != aDefinitions.end())
							vm.mSlots[static_cast<std::size_t>(placed++)] = RelayDraftUi::BuildHexSlotState(*mApp, *aReward, aQuality, true, noRefresh);
					}
					vm.mOptionCount = placed;
					aStatus = mApp->GetString("RELAY_TRANSMUTATION_RESULT", "Transmutation rewards");
				}
				else if (aDraft->status == RelayClient::AugmentStatus::Selected)
				{
					const auto aSelected = std::ranges::find(aDefinitions, aDraft->selected, &RelayPerkDefinition::id);
					if (aSelected != aDefinitions.end())
					{
						const auto aIdx = std::distance(aDraft->candidates.begin(),
							std::ranges::find(aDraft->candidates, aDraft->selected));
						const auto& aSlotMeta = (aIdx >= 0 && aIdx < 3)
							? aDraft->slots[static_cast<size_t>(aIdx)] : RelayClient::HexSlotState{0, static_cast<int>(aDraft->quality), 0, 0, {}};
						const auto aTier = static_cast<RelayPerkQuality>(std::clamp(aSlotMeta.effectiveTier, 1, 3));
						vm.mSlots[0] = RelayDraftUi::BuildHexSlotState(*mApp, *aSelected, aTier, false, noRefresh,
							aSlotMeta.frameState, aSlotMeta.promotionSteps, aSlotMeta.pollutionId);
						vm.mOptionCount = 1;
					}
					aStatus = mApp->GetString("RELAY_AUGMENT_WATCH_SELECTED", "Augment selected.");
				}
				else
				{
					const int aCount = std::min<int>(static_cast<int>(aDraft->candidates.size()), 3);
					int placed = 0;
					for (int i = 0; i < aCount; ++i)
					{
						const auto aPerk = std::ranges::find(aDefinitions, aDraft->candidates[i], &RelayPerkDefinition::id);
						if (aPerk != aDefinitions.end())
						{
							const auto& aSlotMeta = aDraft->slots[static_cast<size_t>(i)];
							const auto aTier = static_cast<RelayPerkQuality>(std::clamp(aSlotMeta.effectiveTier, 1, 3));
							vm.mSlots[static_cast<std::size_t>(placed++)] = RelayDraftUi::BuildHexSlotState(
								*mApp, *aPerk, aTier, false, noRefresh,
								aSlotMeta.frameState, aSlotMeta.promotionSteps, aSlotMeta.pollutionId);
						}
					}
					vm.mOptionCount = placed;
				}
			}
			vm.mFooterCaption = aStatus;
			RelayDraftUi::DrawHexDraft(g, *mApp, vm, mWidth, -9999, -9999, noPress, aTimeSec);
		}
		const Rect aBack = RelayObserverBackRect();
		const RelaySlateUi::Box backBox{aBack.mX, aBack.mY, aBack.mWidth, aBack.mHeight};
		const bool aHover = aBack.Contains(mLastMouseX - mX, mLastMouseY - mY);
		RelaySlateUi::DrawNativeStoneButtonFrame(g, backBox, false, aHover, true);
		RelaySlateUi::DrawTextClipped(g, mApp->GetString("RELAY_AUGMENT_WATCH_BACK", "Return to My Selection"),
			RelaySlateUi::BodyFont(), RelaySlateUi::Colors::TextPrimary,
			{backBox.x + 8, backBox.y, backBox.w - 16, backBox.h}, DS_ALIGN_CENTER, true);
	}
}

void SeedChooserScreen::DrawRelayWatchedLoadoutReadOnly(Graphics* g, LawnApp& app,
	const RelayClient::RoomMember& theMember, bool extensionPage)
{
	if (!g || !app.mRelay)
		return;
	const auto& aRoom = app.mRelay->GetRoom();
	const bool aHasImitater = std::ranges::find(theMember.loadoutPool, SEED_IMITATER) != theMember.loadoutPool.end();
	const uint8_t aTrophyTier = static_cast<uint8_t>(std::clamp<int>(theMember.sunflowerTrophy, 0, 2));
	DrawSeedChooserBackground(g, aHasImitater, aTrophyTier);
	const int aExtraWidth = Board::SoloBankExtraWidth(theMember.loadoutSlots);
	Image* aBankImg = SeedTrophyFrameStyle::GetTrophyImage(IMAGE_SEEDBANK, aTrophyTier);
	const int aBankWidth = aBankImg->mWidth;
	g->DrawImage(aBankImg, 0, 0);
	g->DrawImage(aBankImg, aBankWidth - 12, 0,
		Rect(aBankWidth - aExtraWidth - 12, 0, aExtraWidth + 12, aBankImg->mHeight));
	if (aTrophyTier > 0)
		SeedTrophyFrameStyle::DrawSeedBankTrophyOverlay(g, 0, 0, aBankWidth + aExtraWidth, aBankImg->mHeight, aTrophyTier);
	const auto& aCards = theMember.loadoutCards;
	const auto anEffectTick = static_cast<unsigned>(SDL_GetTicks() / 10);
	const bool aFullPool = aRoom.hasStage && aRoom.stage.activeMutatorId == "full_pool" && !Weather::Snow(Weather::Decode(aRoom.stage.weather));

	const bool aWaterway = aRoom.hasStage && aRoom.stage.activeMutatorId == "waterway";
	const bool aGiantToss = aRoom.hasStage && aRoom.stage.activeMutatorId == "giant_toss_arena";
	const bool aLightning = aRoom.hasStage && aRoom.stage.lightning;
	const bool aBossStage = aRoom.hasStage && aRoom.stage.boss.active;
	const bool aLockPot4 = aBossStage && ActiveGameConfig::Flag("boss_zomboss.lockFlowerPotSlot4", false);
	const int aBonusSlot = theMember.loadoutSlots > 0 &&
		theMember.heldAugments.HasEffect(RelayPerkEffect::BottomlessPocket, SEED_NONE) ? theMember.loadoutSlots - 1 : -1;
	const int aBaseSlots = aBonusSlot >= 0 && aBonusSlot == theMember.loadoutSlots - 1 ? aBonusSlot : theMember.loadoutSlots;
	int aLockSlot = -1;
	if (aWaterway)
		aLockSlot = theMember.loadoutSlots > 3 ? 3 : -1;
	else if (theMember.coopPartner.has_value())
		aLockSlot = RelayCoop::LastP1Slot(aBaseSlots);
	else if (aBaseSlots > 0)
		aLockSlot = (aFullPool || aLockPot4) ? 3 : aBaseSlots - 1;
	const auto isLockedSeed = [&](SeedType seed) {
		return (aWaterway && seed == SEED_LILYPAD) ||
			(aFullPool && seed == SEED_LILYPAD) ||
			(aLightning && seed == SEED_PLANTERN) ||
			(aGiantToss && (seed == SEED_UMBRELLA || seed == SEED_BLOVER)) ||
			(aLockPot4 && seed == SEED_FLOWERPOT);
	};
	const auto aLockCard = std::ranges::find_if(aCards, [&](const auto& card) {
		return isLockedSeed(card.first);
	});
	const int aLockIndex = static_cast<int>(aLockCard - aCards.begin());
	const bool aLockedSeed = aLockCard != aCards.end();
	for (int i = 0; i < theMember.loadoutSlots; ++i)
	{
		const int x = Board::SoloPacketX(i, theMember.loadoutSlots);
		const bool aMagazine = !((aFullPool || aWaterway) && i == aLockSlot) &&
			theMember.heldAugments.MagazineCapacity(i, theMember.loadoutSlots) == 2;
		if (aMagazine)
			DrawMagazineBase(g, x, 8);
		const bool aLockedSlot = aLockedSeed && i == aLockSlot;
		int aCardIndex = i - (aLockedSeed && i > aLockSlot);
		if (aLockedSlot)
			aCardIndex = aLockIndex;
		else if (aLockedSeed && aCardIndex >= aLockIndex)
			++aCardIndex;
		if (static_cast<size_t>(aCardIndex) < aCards.size())
		{
			const auto [aSeed, anImitater] = aCards[aCardIndex];
			DrawSeedPacket(g, x, 8, aSeed, anImitater, 0, 255, true, false, 0, -1, aMagazine, false, true,
				i == aBonusSlot ? static_cast<int>(anEffectTick) : -1);
			if (aMagazine)
				DrawMagazineDetails(g, x, 8, anEffectTick, 0, 0, 0);
		}
		else if (!aMagazine)
		{
			g->DrawImage(IMAGE_SEEDPACKETSILHOUETTE, x, 8);
			if (i == aBonusSlot)
				DrawPocketSlotLight(g, x, 8, static_cast<int>(anEffectTick), true);
		}
		const bool aReservedSlot = (aGiantToss || aLightning || aFullPool || aWaterway) && i == aLockSlot;
		const bool aSlotMachine = !aReservedSlot && theMember.heldAugments.SlotMachineBonus(i).slotCount > 0;
		DrawRelaySeedPacketEffects(g, x, 8, anEffectTick, false, aSlotMachine, false);
	}
	const auto aTitle = std::vformat(app.GetString("RELAY_LOADOUT_WATCH", "{}'s plant selection"),
		std::make_format_args(theMember.name));
	Graphics aTitleGraphics(*g);
	const bool pages = ExtensionPlants::InPool(theMember.loadoutPool);
	const bool extra = pages && extensionPage;
	if (pages) DrawPageButton(app, g, 0, extra);
	aTitleGraphics.ClipRect(58, 91, pages ? 250 : 342, 27);
	PvzpDrawString(&aTitleGraphics, aTitle, pages ? 180 : 229, 110, FONT_DWARVENTODCRAFT18YELLOW, Color::White, DS_ALIGN_CENTER);

	for (int i = SEED_PEASHOOTER; i < NUM_SEEDS_IN_CHOOSER; ++i)
	{
		const auto aSeed = static_cast<SeedType>(i);
		if (!IsChooserSeed(i) || (i != SEED_IMITATER && ((i >= SEED_EXT_FIRST) != extra || (extra && !ExtensionPlants::Available(i))))) continue;
		const Rect rect = RelaySeedRect(aSeed);
		const bool aSelected = std::ranges::find(theMember.loadoutCards, aSeed, &std::pair<SeedType, SeedType>::first) !=
			theMember.loadoutCards.end();
		if (aSeed == SEED_IMITATER)
		{
			if (aHasImitater)
				g->DrawImage(aSelected ? IMAGE_IMITATERSEEDDISABLED : IMAGE_IMITATERSEED, rect.mX, rect.mY);
		}
		else if (std::ranges::find(theMember.loadoutPool, aSeed) != theMember.loadoutPool.end())
			DrawSeedPacket(g, rect.mX, rect.mY, aSeed, SEED_NONE, 0, aSelected ? 55 : 255, true, false);
		else
			g->DrawImage(IMAGE_SEEDPACKETSILHOUETTE, rect.mX, rect.mY);
	}
	PvzpDrawString(g, theMember.loadoutReady ?
		app.GetString("RELAY_LOADOUT_WATCH_READY", "Ready") :
		app.GetString("RELAY_LOADOUT_WATCH_PICKING", "Choosing plants..."),
		229, 569, FONT_BRIANNETOD16, Color::White, DS_ALIGN_CENTER);
}

void SeedChooserScreen::DrawRelayObserverChoosingOverlay(Graphics* g, LawnApp& app,
	const RelayClient::RoomMember& theMember, int width)
{
	if (!g || !app.mRelay)
		return;
	const auto& aRoom = app.mRelay->GetRoom();
	uint64_t aConfirmUntil = 0;
	if (app.mRelay->IsObserverEnemyHexVoteActive(&theMember, SDL_GetTicks(), &aConfirmUntil))
	{
		DrawEnemyHexVotePanel(g, app, aRoom, width, BOARD_HEIGHT, -9999, -9999, -1, aConfirmUntil);
		return;
	}
	const auto aObsMode = aRoom.gameMode == RelayClient::GameMode::Score
		? RelayDraftUi::DraftGameMode::Score : RelayDraftUi::DraftGameMode::Race;
	const double aTimeSec = static_cast<double>(SDL_GetTicks()) / 1000.0;
	const RelayDraftUi::HitResult noPress;
	if (theMember.loadoutSlots > 0)
	{
		const bool autoExt = !theMember.loadoutCards.empty() &&
			theMember.loadoutCards.back().first >= SEED_EXT_FIRST &&
			theMember.loadoutCards.back().first != SEED_IMITATER;
		DrawRelayWatchedLoadoutReadOnly(g, app, theMember, autoExt);
		return;
	}
	if (!theMember.plantDraftCandidates.empty())
	{
		RelayDraftUi::PlantDraftViewModel vm;
		vm.mHeader.mMode = aObsMode;
		vm.mHeader.mQueueCurrent = std::max(1, theMember.plantDraftRound);
		vm.mHeader.mQueueTotal = std::max(vm.mHeader.mQueueCurrent, theMember.plantDraftTotal);
		vm.mHeader.mCoinBalance = app.GetCoinBalance() * 10;
		vm.mTitle = app.GetString("RELAY_DRAFT_PLANT_TITLE", "Choose a Plant Card");
		vm.mInteractive = false;
		vm.mFooterCaption = theMember.name;
		const int aCount = std::min<int>(static_cast<int>(theMember.plantDraftCandidates.size()), 3);
		vm.mOptionCount = aCount;
		RelayDraftUi::DraftRefreshSlotState noRefresh;
		for (int i = 0; i < aCount; ++i)
			vm.mSlots[static_cast<std::size_t>(i)] = RelayDraftUi::BuildPlantSlotState(app, theMember.plantDraftCandidates[i], noRefresh);
		RelayDraftUi::DrawPlantDraft(g, app, vm, width, -9999, -9999, noPress, aTimeSec);
		return;
	}
	const RelayClient::AugmentDraft* aDraft = nullptr;
	for (const auto& candidate : aRoom.augments)
	{
		if (candidate.member == theMember.id && (!aDraft || candidate.round >= aDraft->round))
			aDraft = &candidate;
	}
	if (!aDraft && aRoom.hasStage && aRoom.stage.augmentRounds == 0 && aRoom.stage.plantPicks == 0)
		return;
	RelayDraftUi::HexDraftViewModel vm;
	vm.mHeader.mMode = aObsMode;
	vm.mHeader.mCoinBalance = app.GetCoinBalance() * 10;
	vm.mTitle = std::vformat(app.GetString("RELAY_AUGMENT_WATCH", "{}'s Augments"), std::make_format_args(theMember.name));
	vm.mInteractive = false;
	vm.mShowSkipButton = false;
	vm.mLowFxMode = app.mClientSettings.mReduceHighWaveEffects;
	vm.mHeader.mIsYetiBonusHex = (aDraft && aDraft->source == RelayClient::AugmentSource::Yeti);
	std::string aStatus;
	RelayDraftUi::DraftRefreshSlotState noRefresh;
	if (!aDraft || aDraft->revision == 0)
		aStatus = app.GetString("RELAY_AUGMENT_WATCH_WAIT", "Waiting for their augment choices...");
	else if (aDraft->status == RelayClient::AugmentStatus::Skipped || aDraft->status == RelayClient::AugmentStatus::Empty)
		aStatus = app.GetString("RELAY_AUGMENT_WATCH_SKIPPED", "Augment skipped.");
	else
	{
		const auto aDefinitions = GetRelayPerkDefinitions();
		if (!aDraft->rewards.empty())
		{
			const int aCount = std::min<int>(static_cast<int>(aDraft->rewards.size()), 3);
			int placed = 0;
			for (int i = 0; i < aCount; ++i)
			{
				const auto& [aQuality, anId] = aDraft->rewards[i];
				const auto aReward = std::ranges::find(aDefinitions, anId, &RelayPerkDefinition::id);
				if (aReward != aDefinitions.end())
					vm.mSlots[static_cast<std::size_t>(placed++)] = RelayDraftUi::BuildHexSlotState(app, *aReward, aQuality, true, noRefresh);
			}
			vm.mOptionCount = placed;
			aStatus = app.GetString("RELAY_TRANSMUTATION_RESULT", "Transmutation rewards");
		}
		else if (aDraft->status == RelayClient::AugmentStatus::Selected)
		{
			const auto aSelected = std::ranges::find(aDefinitions, aDraft->selected, &RelayPerkDefinition::id);
			if (aSelected != aDefinitions.end())
			{
				const auto aIdx = std::distance(aDraft->candidates.begin(),
					std::ranges::find(aDraft->candidates, aDraft->selected));
				const auto& aSlotMeta = (aIdx >= 0 && aIdx < 3)
					? aDraft->slots[static_cast<size_t>(aIdx)] : RelayClient::HexSlotState{0, static_cast<int>(aDraft->quality), 0, 0, {}};
				const auto aTier = static_cast<RelayPerkQuality>(std::clamp(aSlotMeta.effectiveTier, 1, 3));
				vm.mSlots[0] = RelayDraftUi::BuildHexSlotState(app, *aSelected, aTier, false, noRefresh,
					aSlotMeta.frameState, aSlotMeta.promotionSteps, aSlotMeta.pollutionId);
				vm.mOptionCount = 1;
			}
			aStatus = app.GetString("RELAY_AUGMENT_WATCH_SELECTED", "Augment selected.");
		}
		else
		{
			const int aCount = std::min<int>(static_cast<int>(aDraft->candidates.size()), 3);
			int placed = 0;
			for (int i = 0; i < aCount; ++i)
			{
				const auto aPerk = std::ranges::find(aDefinitions, aDraft->candidates[i], &RelayPerkDefinition::id);
				if (aPerk != aDefinitions.end())
				{
					const auto& aSlotMeta = aDraft->slots[static_cast<size_t>(i)];
					const auto aTier = static_cast<RelayPerkQuality>(std::clamp(aSlotMeta.effectiveTier, 1, 3));
					vm.mSlots[static_cast<std::size_t>(placed++)] = RelayDraftUi::BuildHexSlotState(
						app, *aPerk, aTier, false, noRefresh,
						aSlotMeta.frameState, aSlotMeta.promotionSteps, aSlotMeta.pollutionId);
				}
			}
			vm.mOptionCount = placed;
		}
	}
	vm.mFooterCaption = aStatus;
	RelayDraftUi::DrawHexDraft(g, app, vm, width, -9999, -9999, noPress, aTimeSec);
}

void SeedChooserScreen::DrawRelaySetupAvatars(Graphics* g)
{
	const auto& aRoom = mApp->mRelay->GetRoom();
	for (const auto& aMember : aRoom.members)
	{
		if (aMember.seat == aRoom.self)
			continue;
		const Rect aFrame = RelayAugmentAvatarRect(mWidth, aMember.seat, aRoom.self);
		g->SetColor(Color(29, 27, 31, 235));
		g->FillRect(aFrame);
		mApp->mReanimatorCache->DrawRelayAvatar(g, Rect(aFrame.mX + 10, aFrame.mY + 3, 40, 36),
			aMember.avatar, aMember.avatarToken, aMember.avatarRev);
		g->SetColor(aMember.id == mRelayWatchedMember ? Color(248, 201, 97) : Color(143, 139, 121));
		g->DrawRect(aFrame.mX, aFrame.mY, aFrame.mWidth - 1, aFrame.mHeight - 1);
	}
}

bool SeedChooserScreen::HandleRelayAugmentObserver(int x, int y)
{
	if (!mApp->IsRelayRoomMatch() || mApp->GetDialogCount() != 0 || mApp->IsLeavingRelayRoom())
		return false;
	if (const auto aMember = RelaySetupMemberAt(x, y))
	{
		mRelayWatchedMember = aMember;
		mRelayAugmentPage = -1;
		RelayHexOverviewUi::CloseCleanup();
		mRelayPressedOption = -1;
		RemoveToolTip();
		MarkDirty();
		return true;
	}
	if (mRelayWatchedMember && RelayObserverBackRect().Contains(x, y))
	{
		mRelayWatchedMember = 0;
		MarkDirty();
		return true;
	}
	return mRelayWatchedMember != 0 && !mMenuButton->IsMouseOver();
}

uint64_t SeedChooserScreen::RelaySetupMemberAt(int x, int y) const
{
	const auto& aRoom = mApp->mRelay->GetRoom();
	for (const auto& aMember : aRoom.members)
		if (aMember.seat != aRoom.self && RelayAugmentAvatarRect(mWidth, aMember.seat, aRoom.self).Contains(x, y))
			return aMember.id;
	return 0;
}

void SeedChooserScreen::CastEnemyHexVote(int theCard)
{
	if (mApp->GetDialogCount() || mApp->IsLeavingRelayRoom())
		return;
	if (const int index = mApp->mRelay->CastEnemyHexVote(theCard); index >= 0)
		mEnemyHexLocalVote = index;
}

void SeedChooserScreen::DrawEnemyHexVote(Graphics* g)
{
	const bool aChatBlockingHover = mApp->IsRelayRoomMatch() && mBoard &&
		(Chat::IsOpen() || Chat::Captured() || Chat::Hit(*mBoard, mLastMouseX, mLastMouseY));
	const int aMouseX = aChatBlockingHover ? -9999 : (mLastMouseX - mX);
	const int aMouseY = aChatBlockingHover ? -9999 : (mLastMouseY - mY);
	DrawEnemyHexVotePanel(g, *mApp, mWidth, mHeight, aMouseX, aMouseY,
		mEnemyHexLocalVote, mEnemyHexConfirmUntil);
	mMenuButton->Draw(g);
}

void SeedChooserScreen::DrawEnemyHexVotePanel(Graphics* g, LawnApp& app, int width, int height, int mouseX, int mouseY,
	int localVote, uint64_t confirmUntil)
{
	DrawEnemyHexVotePanel(g, app, app.mRelay->GetRoom(), width, height, mouseX, mouseY, localVote, confirmUntil);
}

void SeedChooserScreen::DrawEnemyHexVotePanel(Graphics* g, LawnApp& app, const RelayClient::RoomInfo& room,
	int width, int height, int mouseX, int mouseY, int localVote, uint64_t confirmUntil)
{
	using namespace RelayTombUi;
	const auto& vote = room.enemyHexVote;
	const int center = width / 2;
	const Color tierColor = vote.tier == 1 ? Color(184,196,212) :
		vote.tier == 2 ? Color(230,184,76) : Color(186,151,255);
	RelayTombUi::Dialog(g, {center-280,135,560,420});
	const auto title = vote.selected >= 0 ? app.GetString("RELAY_ENEMY_HEX_LOCKED", "Enemy Hex activated") :
		app.GetString("RELAY_ENEMY_HEX_VOTE", "Enemy Hex Vote");
	Text(g, {center-220,148,440,30}, title, 19, Gold);
	if (vote.candidates[0] < 0)
	{
		Well(g, {center-230,270,460,90});
		Text(g, {center-220,280,440,70}, app.GetString("RELAY_ENEMY_HEX_WAIT", "Waiting for teammates to finish their rewards"), 15);
		return;
	}
	const auto now = SDL_GetTicks();
	const int remaining = vote.selected < 0 && vote.endsAt > now ? int(std::min<uint64_t>(15000,vote.endsAt-now)) : 0;
	Well(g, {center-145,180,290,24});
	Text(g, {center-142,180,284,24}, Format(app, "RELAY_RESULT_TOMB_VOTE_TIME", "Team vote · {}s left", (remaining+999)/1000), 13);
	Progress(g, {center-250,507,500,14}, remaining, 15000, Blue);
	const auto self = std::ranges::find(room.members, room.self, &RelayClient::RoomMember::seat);
	const uint64_t playerId = self == room.members.end() ? 0 :
		room.coopRole == RelayCoop::Role::P2 && self->coopPartner ? self->coopPartner->id : self->id;
	const auto ballot = vote.votes.find(playerId);
	const int serverVote = ballot == vote.votes.end() ? -1 : ballot->second;
	for (int i = 0; i < 2; ++i)
	{
		const int index = vote.candidates[i];
		if (index < 0 || index >= static_cast<int>(EnemyHexDefinitions.size()))
			continue;
		const auto& hex = EnemyHexDefinitions[index];
		const Rect card = VoteCard(width,i);
		const int x = card.mX, y = card.mY;
		const bool marked = index == (vote.selected >= 0 ? vote.selected : (localVote >= 0 ? localVote : serverVote));
		const bool hovered = vote.selected < 0 && !room.observerSeat && card.Contains(mouseX,mouseY);
		Well(g,card);
		if (vote.tier < 3)
			Fill(g,{x+3,y+3,238,9},tierColor);
		else
			for (int k=0; k<238; ++k)
				Fill(g,{x+3+k,y+3,1,9},Color(104+88*k/237,230-98*k/237,248));
		Text(g,{x+8,y+16,228,22},RelayQualityLabel(&app,static_cast<RelayPerkQuality>(vote.tier)),13,tierColor);
		Text(g,{x+8,y+39,228,30},app.GetString(hex.nameKey,hex.name),19,marked ? Gold : White);
		const auto desc = app.GetString(hex.descriptionKey,hex.description);
		auto* font = Face(13);
		const bool compact = font && RelaySlateUi::WrapTextForFont(desc,font,216).size() > 5;
		RelaySlateUi::DrawWrappedTextClipped(g,desc,compact ? Face(11) : font,White,
			{x+14,y+72,216,106},DS_ALIGN_CENTER,compact ? -2 : 0,true);
		int badge = 0;
		for (const auto& [id, choice] : vote.votes)
		{
			if (choice != index)
				continue;
			std::string label = std::to_string(id);
			for (const auto& member : room.members)
			{
				const bool partner = member.coopPartner && member.coopPartner->id == id;
				if (!partner && member.id != id)
					continue;
				label = std::vformat(app.GetString("RELAY_ENEMY_HEX_SEAT", "Seat {}"), std::make_format_args(member.seat));
				if (member.coopPartner)
				{
					label += " ";
					label += partner ? app.GetString("RELAY_ROOM_COOP_P2", "2P") : app.GetString("RELAY_ROOM_COOP_P1", "1P");
				}
				break;
			}
			if (badge < 8)
				Text(g,{x+6+(badge%4)*58,y+182+(badge/4)*22,57,21},label,11,id==playerId ? Gold : White);
			++badge;
		}
		Button(g,VoteButton(card),Format(app,"RELAY_RESULT_TOMB_VOTE","Vote ({})",badge),
			marked ? Gold : Color(242,246,252),hovered);
	}
	if (vote.selected >= 0 && confirmUntil > now && confirmUntil - now < 180)
	{
		const int opacity = 210 * (180 - static_cast<int>(confirmUntil - now)) / 180;
		g->SetColor(Color(28, 27, 32, opacity));
		g->FillFullScreenRect(Rect(0, 0, width, height));
	}
}

void SeedChooserScreen::DrawEnemyHexLoadoutFade(Graphics* g)
{
	const uint64_t now = SDL_GetTicks();
	if (mEnemyHexLoadoutFadeUntil <= now)
		return;
	g->SetColor(Color(28, 27, 32, 210 * static_cast<int>(mEnemyHexLoadoutFadeUntil - now) / 180));
	g->FillFullScreenRect(Rect(0, 0, mWidth, mHeight));
}

void SeedChooserScreen::UpdateTopHudLayout()
{
	const auto layout = CoopHudView::GetLayout(*mApp);
	UpdateImitaterButton();
	mMenuButton->mX = layout.RightAnchor(BOARD_WIDTH - 2) - mMenuButton->mWidth;
	mMenuButton->mY = mBoard->GetTopHudMenuY(mMenuButton->mWidth) + mMenuSlideOffset;
	if (mBoard->IsCoopHost())
	{
		if (mRelayOpeningStage == RelayOpeningStage::Equip)
			mStartButton->mX = CoopHudView::ChoosingReadyRect(layout).mX;
	}
}

bool SeedChooserScreen::WantsWideMouse(int x, int y)
{
	if (mApp->IsRelayRoomMatch() && mBoard && Chat::Hit(*mBoard, x + mX, y + mY))
		return true;
	if (HasRelayAugmentButton() && mRelayAugmentPage >= 0 && mApp->GetDialogCount() == 0)
		return true;
	const auto layout = CoopHudView::GetLayout(*mApp);
	if (!layout.IsWide())
		return false;
	UpdateTopHudLayout();
	if (!mMenuButton->mBtnNoDraw &&
		Rect(mMenuButton->mX, mMenuButton->mY, mMenuButton->mWidth, mMenuButton->mHeight).Contains(x + mX, y + mY))
		return true;
	if (HasRelayAugmentButton() && mBoard->RelayAugmentsContains(mRelayAugmentPage, x, y, mRelayWatchedMember))
		return true;
	if (IsRelayDraft() && mRelayOpeningStage == RelayOpeningStage::Perk && mTransmutationRewards.empty())
	{
		const auto hexLayout = RelayDraftUi::ComputeHexDraftLayout(mWidth, RelayOpeningOptionCount());
		const auto stats = RelayDraftUi::BuildHexDraftStats(*mApp, mBoard, mRelayOpenStatWing);
		if (RelayDraftUi::WantsHexStatWingsMouse(hexLayout, stats, x, y))
			return true;
	}
	const int globalX = x + mX;
	if (!mImitaterButton->mBtnNoDraw && ImitaterRect().Contains(x, y))
		return true;
	if (globalX >= 0)
		return false;
	if (mBoard->IsCoopHost())
		return mRelayOpeningStage == RelayOpeningStage::Equip && globalX >= layout.coopX && y >= 0 && y < BOARD_HEIGHT;
	if (!mBoard->mCutScene->mSeedChoosing || mBoard->mSeedBank->mNumPackets == 0)
		return false;
	int firstX, firstY, lastX, lastY;
	GetSeedPositionInBank(0, firstX, firstY);
	GetSeedPositionInBank(mBoard->mSeedBank->mNumPackets - 1, lastX, lastY);
	return Rect(firstX, firstY, lastX - firstX + SEED_PACKET_WIDTH, SEED_PACKET_HEIGHT).Contains(x, y);
}

void SeedChooserScreen::Draw(Graphics* g)
{
	if (mApp->GetDialog(DIALOG_STORE) || mApp->GetDialog(DIALOG_ALMANAC))
		return;
	UpdateTopHudLayout();

	Graphics hudGraphics(*g);
	std::optional<GLInterface::ScopedScreenClip> hudClip;
	if (auto* display = mApp->mGLInterface.get(); display && display->HasPanoramicViewport() &&
		g->mDestImage == display->GetScreenImage())
	{
		hudClip.emplace(*display, nullptr);
		hudGraphics.mClipRect = display->GetLogicalViewport();
		g = &hudGraphics;
	}
	auto drawOverlayChat = [&]() {
		if (mApp->IsRelayRoomMatch() && !Chat::IsOpen() && mRelayAugmentPage < 0 && mRelayOpeningStage != RelayOpeningStage::EnemyVote) Weather::Badge(*mApp, g);
		if (mApp->IsRelayRoomMatch() && mBoard && !mApp->IsLeavingRelayRoom() &&
			mApp->mRelay && mApp->mRelay->GetRoom().finish == RelayClient::FinishKind::None)
		{
			const auto& kvRoom = mApp->mRelay->GetRoom();
			const auto& kvVote = mApp->mRelay->GetKickVote();
			if (RelayKickVoteUi::IsVisible(kvRoom, kvVote))
			{
				const auto placement = (!mRelayWatchedMember && !IsRelayDraft() && mRelayOpeningStage == RelayOpeningStage::Equip)
					? RelayKickVoteUi::Placement::ChooserEquip
					: RelayKickVoteUi::Placement::ChooserTopBar;
				auto kvCtx = RelayKickVoteUi::MakeContextFromApp(*mApp);
				if (mBoard && mBoard->IsCoopHost())
					kvCtx.chooserRight = CoopHudView::GetLayout(*mApp, mBoard->mSeedBank->mNumPackets).coopX + 465;
				if (mMenuButton)
					kvCtx.topMenuLeft = mMenuButton->mX;
				const bool chatBlocking = Chat::IsOpen() || Chat::Captured() || Chat::Hit(*mBoard, mLastMouseX, mLastMouseY);
				Graphics kvHud(*g);
				kvHud.Translate(-mX, -mY);
				RelayKickVoteUi::Draw(&kvHud, *mApp, kvRoom, kvVote, placement,
					chatBlocking ? -9999 : mLastMouseX,
					chatBlocking ? -9999 : mLastMouseY, kvCtx);
			}
			Graphics chatHud(*g);
			chatHud.Translate(-mX, -mY);
			Chat::Draw(*mBoard, &chatHud);
			Board::DrawMaintenance(*mApp, &chatHud);
		}
	};
	if (mApp->IsRelayRoomMatch() && mRelayWatchedMember)
	{
		DrawRelayAugmentObserver(g);
		DrawRelaySetupAvatars(g);
		mMenuButton->Draw(g);
		if (HasRelayAugmentButton())
			mBoard->DrawRelayAugments(g, mRelayAugmentPage, mLastMouseX - mX, mLastMouseY - mY, mRelayWatchedMember);
		drawOverlayChat();
		return;
	}
	if (mApp->IsRelayRoomMatch() && mRelayOpeningStage == RelayOpeningStage::EnemyVote)
	{
		DrawEnemyHexVote(g);
		DrawRelaySetupAvatars(g);
		drawOverlayChat();
		return;
	}
	if (IsRelayDraft())
	{
		DrawRelayOpening(g);
		DrawRelaySetupAvatars(g);
		if (HasRelayAugmentButton())
			mBoard->DrawRelayAugments(g, mRelayAugmentPage, mLastMouseX - mX, mLastMouseY - mY);
		mApp->DrawCloudSaveOverlay(g, true, mLastMouseX - mX, mLastMouseY - mY);
		drawOverlayChat();
		return;
	}
	if (mApp->IsRelayRoomMatch() && mRelayOpeningStage == RelayOpeningStage::Ready)
	{
		const auto aStatus = GetRelayOpeningStatus();
		const bool aCanCancel = CanCancelRelayReady();
		if (aStatus.empty() || aCanCancel)
			mStartButton->Draw(g);
		if (!aStatus.empty())
			PvzpDrawString(g, aStatus, mWidth / 2, mStartButton->mY + (aCanCancel ? -8 : 29),
				FONT_DWARVENTODCRAFT15, Color::White, DS_ALIGN_CENTER);
		DrawRelaySetupAvatars(g);
		mMenuButton->Draw(g);
		DrawEnemyHexLoadoutFade(g);
		if (HasRelayAugmentButton())
			mBoard->DrawRelayAugments(g, mRelayAugmentPage, mLastMouseX - mX, mLastMouseY - mY);
		mApp->DrawCloudSaveOverlay(g, true, mLastMouseX - mX, mLastMouseY - mY);
		drawOverlayChat();
		return;
	}

	if (!mBoard->ChooseSeedsOnCurrentLevel() || (mBoard->mCutScene && mBoard->mCutScene->IsBeforePreloading()))
		return;

	const auto layout = CoopHudView::GetLayout(*mApp, mBoard->mSeedBank->mNumPackets);
	const bool coop = mBoard->IsCoopHost();
	const int panelX = coop ? layout.coopX : 0;
	const uint8_t aTrophyTier = SeedTrophyFrameStyle::ResolveBoardSeedFrameTrophyTier(mBoard);
	Graphics panel(*g);
	panel.Translate(panelX, 0);
	DrawSeedChooserBackground(&panel, HasSeedForChooser(SEED_IMITATER), aTrophyTier);
	const bool pages = HasExtensionPage();
	if (pages) DrawPageButton(*mApp, g, panelX, mExtensionPage);
	// the localization key name is wrong
	if (coop)
		PvzpDrawString(g, mApp->GetString("RELAY_ROOM_COOP_CHOOSE_TITLE", "Co-op Seed Selection"),
			(pages ? 169 : 229) + panelX, 110, Sexy::FONT_DWARVENTODCRAFT18YELLOW, Color::White, DS_ALIGN_CENTER);
	else
		PvzpDrawString(g, "[CHOOSE_YOUR_PLANTS]", (pages ? 169 : 229) + panelX, 110, Sexy::FONT_DWARVENTODCRAFT18YELLOW, Color::White, DS_ALIGN_CENTER);
	const auto scaleBankCard = [&](Graphics& card, int x, int y)
	{
		if (coop && layout.cardPitch < CoopHudLayout::CardWidth)
		{
			card.ClipRect(x, y, layout.cardPitch, CoopHudLayout::CardHeight);
			card.SetScale(static_cast<float>(layout.cardPitch) / CoopHudLayout::CardWidth, 1.0f, x, y);
		}
	};

	int aNumSeeds = mExtensionPage ? int(NUM_SEED_TYPES) : (Has7Rows() ? 48 : 40);
	for (SeedType aSeedShadow = mExtensionPage ? SEED_EXT_FIRST : SEED_PEASHOOTER; aSeedShadow < aNumSeeds; aSeedShadow = (SeedType)(aSeedShadow + 1))
	{
		int x, y;
		if (mExtensionPage && !ExtensionPlants::Available(aSeedShadow)) continue;
		GetSeedPositionInChooser(aSeedShadow, x, y);
		if (aSeedShadow == SEED_IMITATER)
		{
			continue;
		}

		if (HasSeedForChooser(aSeedShadow))
		{
			ChosenSeed& aChosenSeed = mChosenSeeds[aSeedShadow];
			if (aChosenSeed.mSeedState != SEED_IN_CHOOSER)
			{
				DrawSeedPacket(g, x, y, aSeedShadow, SEED_NONE, 0, 55, true, false);
				if (coop && aChosenSeed.mSeedIndexInBank >= 0)
				{
					const auto owner = RelayCoop::SlotOwner(aChosenSeed.mSeedIndexInBank);
					BattleHud::DrawPlayerBadge(g, x + 2, y + 2, owner == RelayCoop::Role::P2 ? 2 : 1, true);
				}
			}
		}
		else
		{
			g->DrawImage(Sexy::IMAGE_SEEDPACKETSILHOUETTE, x, y);
		}
	}

	int aNumSeedsInBank = mBoard->mSeedBank->mNumPackets;
	const int aBonusSlot = mBoard->BonusSlotIndex();
	const int aBonusLightTick = static_cast<int>((SDL_GetTicks() / 10) % PocketSlotLightPeriodTicks);
	const auto isPocketSlot = [&](int theIndex)
	{
		return theIndex == aBonusSlot && theIndex >= 0 &&
			mBoard->mSeedBank->mSeedPackets[theIndex].GetRelaySlotMachineBonus().slotCount == 0;
	};
	for (int anIndex = 0; anIndex < aNumSeedsInBank; anIndex++)
	{
		if (mBoard->mSeedBank->mSeedPackets[anIndex].MagazineCapacity() == 2)
		{
			int x, y;
			GetSeedPositionInBank(anIndex, x, y);
			Graphics card(*g);
			scaleBankCard(card, x, y);
			DrawMagazineBase(&card, x, y);
		}
		else if (FindSeedInBank(anIndex) == SEED_NONE)
		{
			int x, y;
			GetSeedPositionInBank(anIndex, x, y);
			Graphics card(*g);
			scaleBankCard(card, x, y);
			card.DrawImage(Sexy::IMAGE_SEEDPACKETSILHOUETTE, x, y);
			if (isPocketSlot(anIndex))
				DrawPocketSlotLight(&card, x, y, aBonusLightTick, true);
		}
	}

	for (SeedType aSeedType = SEED_PEASHOOTER; aSeedType < NUM_SEEDS_IN_CHOOSER; aSeedType = (SeedType)(aSeedType + 1))
	{
		ChosenSeed& aChosenSeed = mChosenSeeds[aSeedType];
		ChosenSeedState aSeedState = aChosenSeed.mSeedState;
		if (aSeedState == SEED_IN_CHOOSER && (aSeedType >= SEED_EXT_FIRST) != mExtensionPage) continue;
		if (HasSeedForChooser(aSeedType) && aSeedState != SEED_FLYING_TO_BANK && aSeedState != SEED_FLYING_TO_CHOOSER &&
			aSeedState != SEED_PACKET_HIDDEN && (aSeedState == SEED_IN_CHOOSER || mBoard->mCutScene->mSeedChoosing))
		{
			bool aGrayed = false;
			if (((SeedNotRecommendedToPick(aSeedType) || SeedNotAllowedToPick(aSeedType)) && aSeedState == SEED_IN_CHOOSER) ||
				SeedNotAllowedDuringTrial(aSeedType))
				aGrayed = true;

			int aPosX = aChosenSeed.mX;
			int aPosY = aChosenSeed.mY;
			Graphics card(*g);
			if (aSeedState == SEED_IN_BANK)
			{
				GetSeedPositionInBank(aChosenSeed.mSeedIndexInBank, aPosX, aPosY);
				scaleBankCard(card, aPosX, aPosY);
			}
			else
				GetSeedPositionInChooser(aChosenSeed.mSeedType, aPosX, aPosY);
			const bool aMagazine = aSeedState == SEED_IN_BANK &&
				mApp->HasActiveCombatPerks() &&
				mBoard->mSeedBank->mSeedPackets[aChosenSeed.mSeedIndexInBank].MagazineCapacity() == 2;
			DrawSeedPacket(&card, aPosX, aPosY, aChosenSeed.mSeedType, aChosenSeed.mImitaterType,
				0, aGrayed ? 115 : 255, true, false, 0, -1, aMagazine, false, true,
				aSeedState == SEED_IN_BANK && isPocketSlot(aChosenSeed.mSeedIndexInBank) ? aBonusLightTick : -1);
			const bool aLocked = aSeedState == SEED_IN_BANK &&
				aChosenSeed.mSeedIndexInBank == mBoard->StageLockedSlot(aNumSeedsInBank) &&
				mBoard->IsStageLockedSeed(aChosenSeed.mSeedType);
			if (mBoard->IsCoopHost() && aSeedState == SEED_IN_BANK)
			{
				const auto owner = RelayCoop::SlotOwner(aChosenSeed.mSeedIndexInBank);
				BattleHud::DrawPlayerBadge(&card, aPosX + 2, aPosY + 2, owner == RelayCoop::Role::P2 ? 2 : 1, true);
				if (aLocked && IMAGE_LOCK)
					PvzpDrawImageScaledF(&card, IMAGE_LOCK, aPosX + 20, aPosY + 3,
						12.0f / IMAGE_LOCK->GetWidth(), 12.0f / IMAGE_LOCK->GetHeight());
			}
			if (aMagazine)
				DrawMagazineDetails(&card, aPosX, aPosY, 0, 0, 0, 0);
			if (aSeedState == SEED_IN_BANK && !mApp->IsIZombieLevel() && !mBoard->IsCoopHost())
				DrawSeedStarBadge(&card, aPosX, aPosY, mBoard->ActivePlantStarLevel(aChosenSeed.mSeedType), aLocked);
			if (aLocked && !mBoard->IsCoopHost() && IMAGE_LOCK)
				PvzpDrawImageScaledF(&card, IMAGE_LOCK, aPosX + 3, aPosY + 3,
					12.0f / IMAGE_LOCK->GetWidth(), 12.0f / IMAGE_LOCK->GetHeight());
		}
	}

	mImitaterButton->Draw(g);
	for (SeedType aSeedType = SEED_PEASHOOTER; aSeedType < NUM_SEEDS_IN_CHOOSER; aSeedType = (SeedType)(aSeedType + 1))
	{
		ChosenSeed& aChosenSeed = mChosenSeeds[aSeedType];
		ChosenSeedState aSeedState = aChosenSeed.mSeedState;
		if (HasSeedForChooser(aSeedType) && (aSeedState == SEED_FLYING_TO_BANK || aSeedState == SEED_FLYING_TO_CHOOSER))
		{
			DrawSeedPacket(g, aChosenSeed.mX, aChosenSeed.mY, aChosenSeed.mSeedType, aChosenSeed.mImitaterType, 0, 255, true, false);
		}
	}

	if (mApp->HasActiveCombatPerks() && mBoard->mCutScene->mSeedChoosing)
	{
		const auto anEffectTick = static_cast<unsigned>(SDL_GetTicks() / 10);
		const int aLockedSlot = mRelayLockedSeed != SEED_NONE ? mBoard->StageLockedSlot(aNumSeedsInBank) : -1;
		for (int i = 0; i < aNumSeedsInBank; ++i)
		{
			if (i == aLockedSlot || mBoard->mSeedBank->mSeedPackets[i].GetRelaySlotMachineBonus().slotCount == 0)
				continue;
			int x, y;
			GetSeedPositionInBank(i, x, y);
			Graphics card(*g);
			scaleBankCard(card, x, y);
			DrawRelaySeedPacketEffects(&card, x, y, anEffectTick, false, true, false);
		}
	}
	mStartButton->mButtonImage = SeedTrophyFrameStyle::GetTrophyImage(Sexy::IMAGE_SEEDCHOOSER_BUTTON, aTrophyTier);
	mStartButton->mDisabledImage = SeedTrophyFrameStyle::GetTrophyImage(Sexy::IMAGE_SEEDCHOOSER_BUTTON_DISABLED, aTrophyTier);
	mStartButton->Draw(g);
	if (aTrophyTier > 0 && !mStartButton->mBtnNoDraw && !mStartButton->mDrawStoneButton)
		SeedTrophyFrameStyle::DrawStartButtonTrophyOverlay(g,
			Rect(mStartButton->mX, mStartButton->mY, mStartButton->mWidth, mStartButton->mHeight),
			aTrophyTier, !mStartButton->mDisabled);
	mRandomButton->Draw(g);
	mViewLawnButton->Draw(g);
	mAlmanacButton->Draw(g);
	mStoreButton->Draw(g);
	DrawSoloHexDock(g);
	Graphics aBoardFrameG = Graphics(*g);
	aBoardFrameG.mTransX -= mX;
	aBoardFrameG.mTransY -= mY;
	mMenuButton->Draw(&aBoardFrameG);
	mToolTip->Draw(g);
	if (mApp->IsRelayRoomMatch())
	{
		const std::string aStatus = GetRelayOpeningStatus();
		if (!aStatus.empty())
		{
			if (_Font* aFont = RelaySlateUi::HudFont(12))
			{
				const int aTextW = aFont->StringWidth(aStatus);
				const int aCapW = aTextW + 20;
				constexpr int aCapH = 22;
				const int aCapX = std::clamp(229 + panelX - aCapW / 2, 8, std::max(8, mWidth - aCapW - 8));
				constexpr int aCapY = 576;
				BattleHud::DrawBeveledRect(g, aCapX, aCapY, aCapW, aCapH, 2, Color(20, 16, 14, 210));
				BattleHud::DrawBeveledOutline(g, aCapX, aCapY, aCapW, aCapH, 2, BattleHud::COLOR_CARD_BORDER);
				PvzpDrawString(g, aStatus, aCapX + aCapW / 2, RelaySlateUi::BaselineY(aCapY, aCapH, aFont),
					aFont, BattleHud::COLOR_CARD_TEXT, DS_ALIGN_CENTER);
			}
		}
		DrawEnemyHexLoadoutFade(g);
		DrawRelaySetupAvatars(g);
		if (HasRelayAugmentButton())
			mBoard->DrawRelayAugments(g, mRelayAugmentPage, mLastMouseX - mX, mLastMouseY - mY);
		mApp->DrawCloudSaveOverlay(&aBoardFrameG, true, mLastMouseX - mX, mLastMouseY - mY);
		drawOverlayChat();
	}
}

void SeedChooserScreen::UpdateViewLawn()
{
	if (mChooseState != CHOOSE_VIEW_LAWN) return;
	mViewLawnTime++;
	if (mViewLawnTime == 100) mBoard->DisplayAdviceAgain("[CLICK_TO_CONTINUE]", MESSAGE_STYLE_HINT_STAY, ADVICE_CLICK_TO_CONTINUE);
	else if (mViewLawnTime == 251) mViewLawnTime = 250;

	int aBoardX = BOARD_IMAGE_WIDTH_OFFSET - mApp->mWidth;
	int aSeedChooserY = SEED_CHOOSER_OFFSET_Y - Sexy::IMAGE_SEEDCHOOSER_BACKGROUND->mHeight;
	if (mViewLawnTime <= 100)
	{
		mBoard->Move(-PvzpAnimateCurve(0, 100, mViewLawnTime, aBoardX, 0, CURVE_EASE_IN_OUT), 0);
		Move(0, PvzpAnimateCurve(0, 40, mViewLawnTime, aSeedChooserY, SEED_CHOOSER_OFFSET_Y, CURVE_EASE_IN_OUT));
	}
	else if (mViewLawnTime <= 250)
	{
		mBoard->Move(0, 0);
		Move(0, SEED_CHOOSER_OFFSET_Y);
	}
	else if (mViewLawnTime <= 350)
	{
		mBoard->ClearAdvice(ADVICE_CLICK_TO_CONTINUE);
		mBoard->Move(-PvzpAnimateCurve(250, 350, mViewLawnTime, 0, aBoardX, CURVE_EASE_IN_OUT), 0);
		Move(0, PvzpAnimateCurve(310, 350, mViewLawnTime, SEED_CHOOSER_OFFSET_Y, aSeedChooserY, CURVE_EASE_IN_OUT));
	}
	else
	{
		mChooseState = CHOOSE_NORMAL;
		mViewLawnTime = 0;
		mMenuButton->mDisabled = false;
	}
}

void SeedChooserScreen::LandFlyingSeed(ChosenSeed& theChosenSeed)
{
	if (theChosenSeed.mSeedState == SEED_FLYING_TO_BANK)
	{
		theChosenSeed.mX = theChosenSeed.mEndX;
		theChosenSeed.mY = theChosenSeed.mEndY;
		theChosenSeed.mTimeStartMotion = 0;
		theChosenSeed.mTimeEndMotion = 0;
		theChosenSeed.mSeedState = SEED_IN_BANK;
		mSeedsInFlight--;
	}
	else if (theChosenSeed.mSeedState == SEED_FLYING_TO_CHOOSER)
	{
		theChosenSeed.mX = theChosenSeed.mEndX;
		theChosenSeed.mY = theChosenSeed.mEndY;
		theChosenSeed.mTimeStartMotion = 0;
		theChosenSeed.mTimeEndMotion = 0;
		theChosenSeed.mSeedState = SEED_IN_CHOOSER;
		mSeedsInFlight--;
		if (theChosenSeed.mSeedType == SEED_IMITATER)
		{
			theChosenSeed.mSeedState = SEED_PACKET_HIDDEN;
			theChosenSeed.mImitaterType = SEED_NONE;
			UpdateImitaterButton();
		}
	}
}

void SeedChooserScreen::UpdateCursor()
{
	if (mApp->GetDialogCount() || mBoard->mCutScene->IsInShovelTutorial() || mApp->mGameMode == GAMEMODE_UPSELL) return;
	if (mApp->IsRelayRoomMatch() && mBoard && (Chat::Captured() || Chat::Hit(*mBoard, mLastMouseX, mLastMouseY)))
	{
		mApp->SetCursor(CURSOR_POINTER);
		return;
	}
	if (mApp->IsRelayRoomMatch() && mApp->mRelay &&
		RelayKickVoteUi::IsVisible(mApp->mRelay->GetRoom(), mApp->mRelay->GetKickVote()))
	{
		const auto& kvRoom = mApp->mRelay->GetRoom();
		const auto& kvVote = mApp->mRelay->GetKickVote();
		const auto placement = (!mRelayWatchedMember && !IsRelayDraft() && mRelayOpeningStage == RelayOpeningStage::Equip)
			? RelayKickVoteUi::Placement::ChooserEquip
			: RelayKickVoteUi::Placement::ChooserTopBar;
		auto kvCtx = RelayKickVoteUi::MakeContextFromApp(*mApp);
		if (mBoard && mBoard->IsCoopHost())
			kvCtx.chooserRight = CoopHudView::GetLayout(*mApp, mBoard->mSeedBank->mNumPackets).coopX + 465;
		if (mMenuButton)
			kvCtx.topMenuLeft = mMenuButton->mX;
		const auto hit = RelayKickVoteUi::HitTest(kvRoom, kvVote, placement, mLastMouseX - mX, mLastMouseY - mY, kvCtx);
		if (hit != RelayKickVoteUi::Hit::None)
		{
			mApp->SetCursor((hit == RelayKickVoteUi::Hit::Yes || hit == RelayKickVoteUi::Hit::No) ? CURSOR_HAND : CURSOR_POINTER);
			return;
		}
	}
	if (HasRelayAugmentButton())
	{
		if (mRelayAugmentPage >= 0)
		{
			const bool hand = RelayHexOverviewUi::HandleMouseMove(*mApp, mBoard, mLastMouseX - mX, mLastMouseY - mY, mRelayWatchedMember);
			mApp->SetCursor(hand ? CURSOR_HAND : CURSOR_POINTER);
			return;
		}
		if (mBoard->RelayAugmentsContains(mRelayAugmentPage, mLastMouseX - mX, mLastMouseY - mY, mRelayWatchedMember))
		{
			mApp->SetCursor(CURSOR_HAND);
			return;
		}
	}
	if (mApp->IsRelayRoomMatch() && (mRelayWatchedMember || RelaySetupMemberAt(mLastMouseX - mX, mLastMouseY - mY)))
	{
		const bool aClickable = RelaySetupMemberAt(mLastMouseX - mX, mLastMouseY - mY) ||
			(mRelayWatchedMember && RelayObserverBackRect().Contains(mLastMouseX - mX, mLastMouseY - mY)) ||
			mMenuButton->IsMouseOver();
		mApp->SetCursor(aClickable ? CURSOR_HAND : CURSOR_POINTER);
		return;
	}
	if (mApp->IsRelayRoomMatch() && (mRelayOpeningStage == RelayOpeningStage::Ready || !CanChooseRelayOpeningOption()))
	{
		const bool aOverButton = !mApp->IsLeavingRelayRoom() && (mMenuButton->IsMouseOver() ||
			((CanCancelRelayReady() || CanChooseRelayOpeningOption()) && mStartButton->IsMouseOver()));
		mApp->SetCursor(aOverButton ? CURSOR_HAND : CURSOR_POINTER);
		return;
	}
	SeedType aMouseSeedType = SeedHitTest(mLastMouseX - mX, mLastMouseY - mY);
	if (aMouseSeedType != SEED_NONE)
	{
		ChosenSeed& aMouseChosenSeed = mChosenSeeds[aMouseSeedType];
		if (aMouseChosenSeed.mSeedState == SEED_IN_BANK && (aMouseChosenSeed.mCrazyDavePicked || aMouseSeedType == mRelayLockedSeed))
			aMouseSeedType = SEED_NONE;
	}

	if (mMouseVisible && mChooseState != CHOOSE_VIEW_LAWN && ((aMouseSeedType != SEED_NONE && !SeedNotAllowedToPick(aMouseSeedType)) ||
		IsMouseOverSoloHexDock(mLastMouseX - mX, mLastMouseY - mY) ||
		mRandomButton->IsMouseOver() || mViewLawnButton->IsMouseOver() || mAlmanacButton->IsMouseOver() || mImitaterButton->IsMouseOver() ||
		mStoreButton->IsMouseOver() || mMenuButton->IsMouseOver() || mStartButton->IsMouseOver()))
		mApp->SetCursor(CURSOR_HAND);
	else
		mApp->SetCursor(CURSOR_POINTER);
}

void SeedChooserScreen::Update()
{
	Widget::Update();
	UpdateTopHudLayout();

	mLastMouseX = mApp->mWidgetManager->mLastMouseX;
	mLastMouseY = mApp->mWidgetManager->mLastMouseY;
	if (mApp->IsRelayRoomMatch())
	{
		if (mApp->GetDialog(Dialogs::DIALOG_IMITATER) &&
			(mRelayOpeningStage != RelayOpeningStage::Equip ||
			 mChosenSeeds[SEED_IMITATER].mSeedState != SEED_PACKET_HIDDEN ||
			 (mBoard->IsCoopHost() && (mCoopReadyMask & 1) && !mBoard->CoopPartnerTakeover()) ||
			 !mApp->mRelay || !mApp->mRelay->IsRoomConnected()))
		{
			mApp->KillDialog(Dialogs::DIALOG_IMITATER);
		}
		if (mRelayOpeningStage == RelayOpeningStage::Equip)
			RefreshBottomlessPocket();
		if (mCoopVoteDeadline)
			ResolveCoopVote(SDL_GetTicks() >= mCoopVoteDeadline);
		if (mBoard->IsCoopHost())
			ConfirmCoopLoadout();
		for (size_t i = 0; i < 3; ++i)
		{
			if (mRelayPerkPurifiedTimers[i] > 0.0f)
				mRelayPerkPurifiedTimers[i] = std::max(0.0f, mRelayPerkPurifiedTimers[i] - 0.01f);
			if (mRelayPerkPromotedTimers[i] > 0.0f)
				mRelayPerkPromotedTimers[i] = std::max(0.0f, mRelayPerkPromotedTimers[i] - 0.01f);
		}
		if (!mTransmutationRewards.empty() && mTransmutationTicks < TransmutationDuration)
			++mTransmutationTicks;
		if (mRelayOpeningStage == RelayOpeningStage::Perk && mRelayPerkQuality == RelayPerkQuality::None)
			BeginRelayAugment();
		SyncRelayPlantPreview();
		SyncRelayAugment();
		if (mRelayOpeningStage == RelayOpeningStage::EnemyVote)
		{
			const auto& room = mApp->mRelay->GetRoom();
			const auto& vote = room.enemyHexVote;
			const auto now = SDL_GetTicks();
			if (vote.selected >= 0)
			{
				if (!mEnemyHexConfirmUntil)
					mEnemyHexConfirmUntil = now + 1000;
				if (now >= mEnemyHexConfirmUntil)
				{
					if (vote.selected == static_cast<int>(EnemyHex::SteelReinforcement))
						mBoard->InitZombieWaves();
					mEnemyHexLoadoutFadeUntil = now + 180;
					BeginRelayLoadout();
				}
			}
			else if (!vote.ready && mRelayDraftPending.empty() &&
				room.phase == 'C' && now >= mEnemyHexNextReady)
			{
				mApp->mRelay->SendRoomCommand(std::format("ENEMY_HEX_READY {}", room.match));
				mEnemyHexNextReady = now + 500;
			}
		}
		SyncRelayLoadoutPreview();
		SyncScoreModeStageSun();
		const auto& aMembers = mApp->mRelay->GetRoom().members;
		if (mRelayWatchedMember && std::ranges::find(aMembers, mRelayWatchedMember, &RelayClient::RoomMember::id) == aMembers.end())
		{
			mRelayWatchedMember = 0;
			mRelayAugmentPage = -1;
			RelayHexOverviewUi::CloseCleanup();
		}
	}
	if (mRelayAugmentPage >= 0 && !HasRelayAugmentButton())
	{
		mRelayAugmentPage = -1;
		RelayHexOverviewUi::CloseCleanup();
	}
	if (IsRelayDraft())
	{
		mMenuButton->Update();
		if (mApp->GetDialogCount() == 0)
		{
			const int anAction = RelayOpeningHitTest(mLastMouseX - mX, mLastMouseY - mY);
			const int aRefreshIdx = anAction - RelayOpeningRefreshFirst;
			const int aRefreshSun = anAction >= RelayOpeningRefreshFirst ? GetRelayOpeningRefreshSunCost(aRefreshIdx) : 0;
			const bool aSunEnough = aRefreshSun <= 0 || (mApp->mRelay && mApp->mRelay->GetRoom().stageSunBalance >= aRefreshSun);
			const bool aOverOption = CanChooseRelayOpeningOption() && !mRelayPerkRerollPending && anAction >= 0 &&
				(anAction < RelayOpeningRefreshFirst || (HasRelayOpeningReplacement(aRefreshIdx) &&
					mApp->GetCoinBalance() >= GetRelayOpeningRefreshCost(aRefreshIdx) && aSunEnough));
			if (mRelayWatchedMember || RelaySetupMemberAt(mLastMouseX - mX, mLastMouseY - mY) ||
				(HasRelayAugmentButton() && mBoard->RelayAugmentsContains(mRelayAugmentPage, mLastMouseX - mX, mLastMouseY - mY, mRelayWatchedMember)))
				UpdateCursor();
			else
				mApp->SetCursor(!mApp->IsLeavingRelayRoom() && (aOverOption || mMenuButton->IsMouseOver()) ? CURSOR_HAND : CURSOR_POINTER);
		}
		MarkDirty();
		return;
	}
	if (mApp->IsRelayRoomMatch())
	{
		if (mRelayOpeningStage == RelayOpeningStage::Ready)
			mStartButton->SetLabel(mApp->IsRelayReady() || mRelayCancelReadyPending
				? mApp->GetString("RELAY_ROOM_UNREADY", "Cancel Ready") : mApp->GetString("RELAY_ROOM_READY", "Ready"));
		else if (mRelayOpeningStage == RelayOpeningStage::Equip && mBoard->IsCoopHost())
			mStartButton->SetLabel(mCoopReadyMask & 1 ? mApp->GetString("RELAY_ROOM_UNREADY", "Cancel Ready")
				: mApp->GetString("RELAY_MATCH_PICK_CONFIRM", "Confirm"));
		EnableStartButton(CanCancelRelayReady() || (CanChooseRelayOpeningOption() &&
			((mRelayOpeningStage == RelayOpeningStage::Ready && mRelayDraftPending.empty()) || CanConfirmRelayLoadout())));
	}

	mSeedChooserAge++;
	mToolTip->Update();

	for (SeedType aSeedType = SEED_PEASHOOTER; aSeedType < NUM_SEEDS_IN_CHOOSER; aSeedType = (SeedType)(aSeedType + 1))
	{
		if (HasSeedForChooser(aSeedType))
		{
			ChosenSeed& aChosenSeed = mChosenSeeds[aSeedType];
			if (aChosenSeed.mSeedState == SEED_IN_BANK)
				GetSeedPositionInBank(aChosenSeed.mSeedIndexInBank, aChosenSeed.mX, aChosenSeed.mY);
			else if (aChosenSeed.mSeedState == SEED_IN_CHOOSER)
				GetSeedPositionInChooser(aSeedType, aChosenSeed.mX, aChosenSeed.mY);
			else if (aChosenSeed.mSeedState == SEED_FLYING_TO_BANK || aChosenSeed.mSeedState == SEED_FLYING_TO_CHOOSER)
			{
				if (aChosenSeed.mSeedState == SEED_FLYING_TO_BANK)
					GetSeedPositionInBank(aChosenSeed.mSeedIndexInBank, aChosenSeed.mEndX, aChosenSeed.mEndY);
				else
					GetSeedPositionInChooser(aSeedType, aChosenSeed.mEndX, aChosenSeed.mEndY);
				int aTimeStart = aChosenSeed.mTimeStartMotion;
				int aTimeEnd = aChosenSeed.mTimeEndMotion;
				aChosenSeed.mX = PvzpAnimateCurve(aTimeStart, aTimeEnd, mSeedChooserAge, aChosenSeed.mStartX, aChosenSeed.mEndX, CURVE_EASE_IN_OUT);
				aChosenSeed.mY = PvzpAnimateCurve(aTimeStart, aTimeEnd, mSeedChooserAge, aChosenSeed.mStartY, aChosenSeed.mEndY, CURVE_EASE_IN_OUT);
				if (mSeedChooserAge >= aChosenSeed.mTimeEndMotion)
				{
					LandFlyingSeed(aChosenSeed);
				}
			}
		}
	}

	ShowToolTip();
	mStartButton->Update();
	mRandomButton->Update();
	mViewLawnButton->Update();
	mAlmanacButton->Update();
	mImitaterButton->Update();
	mStoreButton->Update();
	mMenuButton->Update();
	UpdateViewLawn();
	UpdateCursor();
	MarkDirty();
}

bool SeedChooserScreen::DisplayRepickWarningDialog(const char* theMessage)
{
	return mApp->LawnMessageBox(
		Dialogs::DIALOG_CHOOSER_WARNING,
		"[DIALOG_WARNING]",
		theMessage,
		"[DIALOG_BUTTON_YES]",
		"[REPICK_BUTTON]",
		Dialog::BUTTONS_YES_NO
	) == Dialog::ID_YES;
}

bool SeedChooserScreen::FlyersAreComming()
{
	for (int aWave = 0; aWave < mBoard->mNumWaves; aWave++)
	{
		for (int anIndex = 0; anIndex < MAX_ZOMBIES_IN_WAVE; anIndex++)
		{
			ZombieType aZombieType = mBoard->mZombiesInWave[aWave][anIndex];
			if (aZombieType == ZOMBIE_INVALID)
				break;

			if (aZombieType == ZOMBIE_BALLOON)
				return true;
		}
	}
	return false;
}

bool SeedChooserScreen::FlyProtectionCurrentlyPlanted()
{
	for (Plant* aPlant : mBoard->mPlants)
	{
		if (aPlant->mDead)
			continue;
		if (aPlant->mSeedType == SEED_CATTAIL || aPlant->mSeedType == SEED_CACTUS)
		{
			return true;
		}
	}
	return false;
}

bool SeedChooserScreen::CheckSeedUpgrade(SeedType theSeedTypeTo, SeedType theSeedTypeFrom)
{
	if (mApp->IsSurvivalMode() || !PickedPlantType(theSeedTypeTo) || PickedPlantType(theSeedTypeFrom))
		return true;

	std::string aWarning(PvzpStringTranslate("[SEED_CHOOSER_UPGRADE_WARNING]"));
	aWarning = PvzpReplaceString(aWarning, "{UPGRADE_TO}", Plant::GetNameString(theSeedTypeTo));
	aWarning = PvzpReplaceString(aWarning, "{UPGRADE_FROM}", Plant::GetNameString(theSeedTypeFrom));
	return DisplayRepickWarningDialog(aWarning.c_str());
}

void SeedChooserScreen::OnStartButton()
{
	if (mApp->IsRelayRoomMatch())
	{
		if (CanCancelRelayReady())
		{
			mApp->CancelRelayReady();
			mRelayCancelReadyPending = true;
			mRelayDraftSendAt = 0;
			SyncRelayAugment();
			return;
		}
		if (!CanChooseRelayOpeningOption())
			return;
		if (mRelayOpeningStage == RelayOpeningStage::Ready)
		{
			if (mRelayDraftPending.empty())
			{
				if (mRelayLockedSeed != SEED_NONE)
				{
					mRelayLoadoutSendAt = 0;
					SyncRelayLoadoutPreview();
				}
				mApp->ConfirmRelayReady();
			}
			return;
		}
		if (!CanConfirmRelayLoadout())
			return;
		if (mBoard->IsCoopHost())
		{
			if (mBoard->CoopPartnerTakeover() && CoopCanReady(0) && CoopCanReady(1))
				mCoopReadyMask = 3;
			else
				mCoopReadyMask ^= 1;
			++mCoopLoadoutRevision;
			ConfirmCoopLoadout();
			return;
		}
		SeedBank& aBank = *mBoard->mSeedBank;
		for (int i = 0; i < aBank.mNumPackets; ++i)
		{
			const auto aSeed = FindSeedInBank(i);
			aBank.mSeedPackets[i].SetPacketType(aSeed, aSeed == SEED_NONE ? SEED_NONE : mChosenSeeds[aSeed].mImitaterType);
		}
		ShowRelayReady();
		return;
	}

	if (mApp->mGameMode == GAMEMODE_CHALLENGE_SEEING_STARS && !PickedPlantType(SEED_STARFRUIT))
	{
		if (!DisplayRepickWarningDialog("[SEED_CHOOSER_SEEING_STARS_WARNING]"))
		{
			return;
		}
	}

	if (mApp->IsFirstTimeAdventureMode() && mBoard->mLevel == 11 && !PickedPlantType(SEED_PUFFSHROOM))
	{
		if (!DisplayRepickWarningDialog("[SEED_CHOOSER_PUFFSHROOM_WARNING]"))
		{
			return;
		}
	}
	if (!mApp->IsRelayScoreMode() && !PickedPlantType(SEED_PRIMAL_SUNFLOWER) && !PickedPlantType(SEED_SUNFLOWER) && !PickedPlantType(SEED_TWINSUNFLOWER) && !PickedPlantType(SEED_SUNSHROOM) &&
		!mBoard->mCutScene->IsSurvivalRepick() && mApp->mGameMode != GAMEMODE_CHALLENGE_LAST_STAND)
	{
		if (mApp->IsFirstTimeAdventureMode() && mBoard->mLevel == 11)
		{
			if (!DisplayRepickWarningDialog("[SEED_CHOOSER_NIGHT_SUN_WARNING]"))
			{
				return;
			}
		}
		else if (!DisplayRepickWarningDialog("[SEED_CHOOSER_SUN_WARNING]"))
		{
			return;
		}
	}
	if (!mBoard->HasFrozenPool() && mBoard->HasWaterTerrain() && !PickedPlantType(SEED_LILYPAD) && !PickedPlantType(SEED_SEASHROOM) && !PickedPlantType(SEED_TANGLEKELP) && !mBoard->mCutScene->IsSurvivalRepick())
	{
		if (mApp->IsFirstTimeAdventureMode() && mBoard->mLevel == 21)
		{
			if (!DisplayRepickWarningDialog("[SEED_CHOOSER_LILY_WARNING]"))
			{
				return;
			}
		}
		else if (!DisplayRepickWarningDialog("[SEED_CHOOSER_POOL_WARNING]"))
		{
			return;
		}
	}
	if (mBoard->StageHasRoof() && !PickedPlantType(SEED_FLOWERPOT) && mApp->HasSeedType(SEED_FLOWERPOT))
	{
		if (!DisplayRepickWarningDialog("[SEED_CHOOSER_ROOF_WARNING]"))
		{
			return;
		}
	}

	if (mApp->mGameMode == GAMEMODE_CHALLENGE_ART_CHALLENGE_WALLNUT && !PickedPlantType(SEED_WALLNUT))
	{
		if (!DisplayRepickWarningDialog("[SEED_CHOOSER_ART_WALLNUT_WARNING]"))
		{
			return;
		}
	}
	if (mApp->mGameMode == GAMEMODE_CHALLENGE_ART_CHALLENGE_SUNFLOWER &&
		(!PickedPlantType(SEED_STARFRUIT) || !PickedPlantType(SEED_UMBRELLA) || !PickedPlantType(SEED_WALLNUT)))
	{
		if (!DisplayRepickWarningDialog("[SEED_CHOOSER_ART_2_WARNING]"))
		{
			return;
		}
	}

	if (FlyersAreComming() && !FlyProtectionCurrentlyPlanted() && !PickedPlantType(SEED_CATTAIL) && !PickedPlantType(SEED_CACTUS) && !PickedPlantType(SEED_BLOVER))
	{
		if (!DisplayRepickWarningDialog("[SEED_CHOOSER_FLYER_WARNING]"))
		{
			return;
		}
	}

	if (!CheckSeedUpgrade(SEED_GOLD_MAGNET, SEED_MAGNETSHROOM))
		return;

	CloseSeedChooser();
}

void SeedChooserScreen::PickRandomSeeds()
{
	std::vector<SeedType> aCandidates;
	for (int i = SEED_PEASHOOTER; i < NUM_SEEDS_IN_CHOOSER; ++i)
	{
		const auto aSeed = static_cast<SeedType>(i);
		if (aSeed == SEED_IMITATER || aSeed == mRelayLockedSeed || !HasSeedForChooser(aSeed) ||
			SeedNotAllowedToPick(aSeed) || mChosenSeeds[aSeed].mSeedState != SEED_IN_CHOOSER)
			continue;
		aCandidates.push_back(aSeed);
	}
	for (int anIndex = 0; anIndex < mBoard->mSeedBank->mNumPackets && !aCandidates.empty(); ++anIndex)
	{
		if (FindSeedInBank(anIndex) != SEED_NONE)
			continue;
		const size_t aPick = static_cast<size_t>(Rand(static_cast<int>(aCandidates.size())));
		const SeedType aSeedType = aCandidates[aPick];
		aCandidates[aPick] = aCandidates.back();
		aCandidates.pop_back();
		ChosenSeed& aChosenSeed = mChosenSeeds[aSeedType];
		aChosenSeed.mTimeStartMotion = 0;
		aChosenSeed.mTimeEndMotion = 0;
		aChosenSeed.mStartX = aChosenSeed.mX;
		aChosenSeed.mStartY = aChosenSeed.mY;
		GetSeedPositionInBank(anIndex, aChosenSeed.mEndX, aChosenSeed.mEndY);
		aChosenSeed.mSeedState = SEED_IN_BANK;
		aChosenSeed.mSeedIndexInBank = anIndex;
		mSeedsInBank++;
	}
	for (SeedType aSeedFlying = SEED_PEASHOOTER; aSeedFlying < NUM_SEEDS_IN_CHOOSER; aSeedFlying = (SeedType)(aSeedFlying + 1))
		LandFlyingSeed(mChosenSeeds[aSeedFlying]);
	CloseSeedChooser();
}

void SeedChooserScreen::ButtonDepress(int theId)
{
	if (mRelayWatchedMember && theId != SeedChooserScreen_Menu)
		return;
	if (mSeedsInFlight > 0 || mChooseState == CHOOSE_VIEW_LAWN || !mMouseVisible)
		return;

	if (theId == SeedChooserScreen::SeedChooserScreen_ViewLawn)
	{
		mChooseState = CHOOSE_VIEW_LAWN;
		mMenuButton->mDisabled = true;
		mViewLawnTime = 0;
	}
	else if (theId == SeedChooserScreen::SeedChooserScreen_Almanac)
	{
		mApp->DoAlmanacDialog()->WaitForResult(true);
		mApp->mMusic->MakeSureMusicIsPlaying(MUSIC_TUNE_CHOOSE_YOUR_SEEDS);
	}
	else if (theId == SeedChooserScreen::SeedChooserScreen_Store)
	{
		StoreScreen* aStore = mApp->ShowStoreScreen();
		aStore->mBackButton->SetLabel("[STORE_BACK_TO_GAME]");
		aStore->WaitForResult();
		if (aStore->mGoToTreeNow)
		{
			mApp->KillBoard();
			mApp->PreNewGame(GAMEMODE_TREE_OF_WISDOM, false);
		}
		else
		{
			SyncSoloHexWarehouseLoadout();
			mApp->mMusic->MakeSureMusicIsPlaying(MUSIC_TUNE_CHOOSE_YOUR_SEEDS);
		}
	}
	else if (theId == SeedChooserScreen::SeedChooserScreen_Menu)
	{
		mMenuButton->mIsOver = false;
		mMenuButton->mIsDown = false;
		UpdateCursor();
		if (mApp->IsRelayRoomMatch())
			mApp->DoConfirmBackToMain();
		else
			mApp->DoNewOptions(false);
	}
	else if (mApp->IsRelayRoomMatch() ||
		mApp->GetSeedsAvailable() + (mRelayLockedSeed != SEED_NONE && !mApp->HasSeedType(mRelayLockedSeed)) >= mBoard->mSeedBank->mNumPackets)
	{
		if (theId == SeedChooserScreen::SeedChooserScreen_Start)
			OnStartButton();
		else if (theId == SeedChooserScreen::SeedChooserScreen_Random)
			PickRandomSeeds();
	}
}

SeedType SeedChooserScreen::SeedHitTest(int x, int y)
{
	if (mMouseVisible)
	{
		for (SeedType aSeedType = SEED_PEASHOOTER; aSeedType < NUM_SEEDS_IN_CHOOSER; aSeedType = (SeedType)(aSeedType + 1))
		{
			ChosenSeed& aChosenSeed = mChosenSeeds[aSeedType];
			if (!HasSeedForChooser(aSeedType) || aChosenSeed.mSeedState == SEED_PACKET_HIDDEN) continue;
			if (aChosenSeed.mSeedState == SEED_IN_CHOOSER && (aSeedType >= SEED_EXT_FIRST) != mExtensionPage) continue;
			int seedX = aChosenSeed.mX, seedY = aChosenSeed.mY;
			int width = SEED_PACKET_WIDTH;
			if (aChosenSeed.mSeedState == SEED_IN_BANK)
			{
				GetSeedPositionInBank(aChosenSeed.mSeedIndexInBank, seedX, seedY);
				if (mBoard->IsCoopHost())
					width = CoopHudView::GetLayout(*mApp, mBoard->mSeedBank->mNumPackets).cardPitch;
			}
			else if (aChosenSeed.mSeedState == SEED_IN_CHOOSER)
				GetSeedPositionInChooser(aSeedType, seedX, seedY);
			if (Rect(seedX, seedY, width, SEED_PACKET_HEIGHT).Contains(x, y))
				return aSeedType;
		}
	}
	return SEED_NONE;
}

SeedType SeedChooserScreen::FindSeedInBank(int theIndexInBank)
{
	for (SeedType aSeedType = SEED_PEASHOOTER; aSeedType < NUM_SEEDS_IN_CHOOSER; aSeedType = (SeedType)(aSeedType + 1))
	{
		if (HasSeedForChooser(aSeedType))
		{
			ChosenSeed& aChosenSeed = mChosenSeeds[aSeedType];
			if (aChosenSeed.mSeedState == SEED_IN_BANK && aChosenSeed.mSeedIndexInBank == theIndexInBank) return aSeedType;
		}
	}
	return SEED_NONE;
}

void SeedChooserScreen::EnableStartButton(bool theEnabled)
{
	mStartButton->SetDisabled(!theEnabled);
	if (theEnabled) mStartButton->SetLabelColor(Color::White);
	else mStartButton->SetLabelColor(Color(64, 64, 64));
}

void SeedChooserScreen::ClickedSeedInBank(ChosenSeed& theChosenSeed)
{
	if (mBoard->IsCoopHost())
	{
		const int owner = theChosenSeed.mSeedIndexInBank % 2;
		if (owner == 0 || mBoard->CoopPartnerTakeover())
			RemoveCoopCard(theChosenSeed.mSeedType, owner);
		return;
	}
	if (theChosenSeed.mSeedType == mRelayLockedSeed)
	{
		mApp->PlaySample(Sexy::SOUND_BUZZER);
		mToolTip->FlashWarning();
		return;
	}
	for (int anIndex = theChosenSeed.mSeedIndexInBank + 1; anIndex < mBoard->mSeedBank->mNumPackets; anIndex++)
	{
		SeedType aSeedType = FindSeedInBank(anIndex);
		if (aSeedType != SEED_NONE && aSeedType != mRelayLockedSeed)
		{
			ChosenSeed& aChosenSeed = mChosenSeeds[aSeedType];
			aChosenSeed.mTimeStartMotion = mSeedChooserAge;
			aChosenSeed.mTimeEndMotion = mSeedChooserAge + 15;
			aChosenSeed.mStartX = aChosenSeed.mX;
			aChosenSeed.mStartY = aChosenSeed.mY;
			int aPreviousSlot = anIndex - 1;
			if (mRelayLockedSeed != SEED_NONE && aPreviousSlot == mBoard->StageLockedSlot(mBoard->mSeedBank->mNumPackets))
				--aPreviousSlot;
			GetSeedPositionInBank(aPreviousSlot, aChosenSeed.mEndX, aChosenSeed.mEndY);
			aChosenSeed.mSeedState = SEED_FLYING_TO_BANK;
			aChosenSeed.mSeedIndexInBank = aPreviousSlot;
			mSeedsInFlight++;
		}
	}
	theChosenSeed.mTimeStartMotion = mSeedChooserAge;
	theChosenSeed.mTimeEndMotion = mSeedChooserAge + 25;
	theChosenSeed.mStartX = theChosenSeed.mX;
	theChosenSeed.mStartY = theChosenSeed.mY;
	GetSeedPositionInChooser(theChosenSeed.mSeedType, theChosenSeed.mEndX, theChosenSeed.mEndY);
	theChosenSeed.mSeedState = SEED_FLYING_TO_CHOOSER;
	theChosenSeed.mSeedIndexInBank = 0;
	mSeedsInBank--;
	mSeedsInFlight++;
	RemoveToolTip();
	EnableStartButton(false);
	mApp->PlaySample(Sexy::SOUND_TAP);
}

bool SeedChooserScreen::ClickedSeedInChooser(ChosenSeed& theChosenSeed)
{
	if (mBoard->IsCoopHost())
	{
		const int owner = mBoard->CoopPartnerTakeover() && ((mCoopReadyMask & 1) || CoopFreeSlot(0) < 0) ? 1 : 0;
		if (ChooseCoopCard(theChosenSeed.mSeedType, theChosenSeed.mImitaterType, owner) != RelayCoop::Result::Applied)
		{
			mApp->PlaySample(Sexy::SOUND_BUZZER);
			return false;
		}
		return true;
	}
	if (mSeedsInBank >= mBoard->mSeedBank->mNumPackets)
		return false;

	theChosenSeed.mTimeStartMotion = mSeedChooserAge;
	theChosenSeed.mTimeEndMotion = mSeedChooserAge + 25;
	theChosenSeed.mStartX = theChosenSeed.mX;
	theChosenSeed.mStartY = theChosenSeed.mY;
	int aSlot = mSeedsInBank - (mRelayLockedSeed != SEED_NONE);
	if (mRelayLockedSeed != SEED_NONE && aSlot >= mBoard->StageLockedSlot(mBoard->mSeedBank->mNumPackets))
		++aSlot;
	GetSeedPositionInBank(aSlot, theChosenSeed.mEndX, theChosenSeed.mEndY);
	theChosenSeed.mSeedState = SEED_FLYING_TO_BANK;
	theChosenSeed.mSeedIndexInBank = aSlot;
	mSeedsInFlight++;
	mSeedsInBank++;

	RemoveToolTip();
	mApp->PlaySample(Sexy::SOUND_TAP);
	if (mSeedsInBank == mBoard->mSeedBank->mNumPackets)
		EnableStartButton(true);
	return true;
}

void SeedChooserScreen::ShowToolTip()
{
	if ((mApp->IsRelayRoomMatch() && mBoard && (Chat::IsOpen() || Chat::Captured() || Chat::Hit(*mBoard, mLastMouseX, mLastMouseY))) ||
		(mApp->IsRelayRoomMatch() && (mRelayOpeningStage == RelayOpeningStage::Ready || !CanChooseRelayOpeningOption())) ||
		!mApp->mWidgetManager->mMouseIn ||
		!mApp->mActive || mApp->GetDialogCount() > 0 || mChooseState == CHOOSE_VIEW_LAWN)
	{
		RemoveToolTip();
	}
	else if (mSeedsInFlight <= 0)
	{
		if (mImitaterButton->IsMouseOver() && mMouseVisible)
		{
			mToolTip->SetLabel(Plant::GetToolTip(SEED_IMITATER));
			mToolTip->SetTitle(Plant::GetNameString(SEED_IMITATER));
			mToolTip->SetWarningText("");
			mToolTip->mX = (SEED_PACKET_WIDTH - mToolTip->mWidth) / 2 + mImitaterButton->mX;
			mToolTip->mY = mImitaterButton->mY - mToolTip->mHeight;
			mToolTip->mVisible = true;
		}
		else
		{
			SeedType aSeedType = SeedHitTest(mLastMouseX - mX, mLastMouseY - mY);
			if (aSeedType == SEED_NONE)
			{
				RemoveToolTip();
			}
			else if (aSeedType != mToolTipSeed)
			{
				RemoveToolTip();
				ChosenSeed& aChosenSeed = mChosenSeeds[aSeedType];
				uint aRecFlags = SeedNotRecommendedToPick(aSeedType);
				if (SeedNotAllowedToPick(aSeedType))
				{
					mToolTip->SetWarningText("[NOT_ALLOWED_ON_THIS_LEVEL]");
				}
				else if (SeedNotAllowedDuringTrial(aSeedType))
				{
					mToolTip->SetWarningText("[FULL_VERSION_ONLY]");
				}
				else if (aSeedType == mRelayLockedSeed)
				{
					mToolTip->SetWarningText(mApp->GetString("RELAY_MUTATOR_GIANT_TOSS_ARENA_LOCKED", "Locked for this stage"));
				}
				else if (aChosenSeed.mSeedState == SEED_IN_BANK && aChosenSeed.mCrazyDavePicked)
				{
					mToolTip->SetWarningText("[CRAZY_DAVE_WANTS]");
				}
				else if (aRecFlags != 0U)
				{
					if (TestBit(aRecFlags, NOT_RECOMMENDED_NOCTURNAL))
					{
						mToolTip->SetWarningText("[NOCTURNAL_WARNING]");
					}
					else
					{
						mToolTip->SetWarningText("[NOT_RECOMMENDED_FOR_LEVEL]");
					}
				}
				else
				{
					mToolTip->SetWarningText("");
				}

				if (aSeedType == SEED_IMITATER)
				{
					mToolTip->SetTitle(Plant::GetNameString(aSeedType, aChosenSeed.mImitaterType));
					mToolTip->SetLabel(Plant::GetToolTip(aChosenSeed.mImitaterType));
				}
				else
				{
					mToolTip->SetTitle(Plant::GetNameString(aSeedType, SEED_NONE));
					mToolTip->SetLabel(Plant::GetToolTip(aSeedType));
				}

				int aSeedX, aSeedY;
				if (aChosenSeed.mSeedState == SEED_IN_BANK)
				{
					GetSeedPositionInBank(aChosenSeed.mSeedIndexInBank, aSeedX, aSeedY);
				}
				else
				{
					GetSeedPositionInChooser(aSeedType, aSeedX, aSeedY);
				}

				mToolTip->mX = std::clamp((SEED_PACKET_WIDTH - mToolTip->mWidth) / 2 + aSeedX, 0, BOARD_WIDTH - mToolTip->mWidth);
				mToolTip->mY = aSeedY + 70;
				mToolTip->mVisible = true;
				mToolTipSeed = aSeedType;
			}
		}
	}
}

void SeedChooserScreen::RemoveToolTip()
{
	mToolTip->mVisible = false;
	mToolTipSeed = SEED_NONE;
}

void SeedChooserScreen::CancelLawnView()
{
	if (mChooseState == CHOOSE_VIEW_LAWN && mViewLawnTime > 100 && mViewLawnTime <= 250) mViewLawnTime = 251;
}

void SeedChooserScreen::MouseMove(int x, int y)
{
	Widget::MouseMove(x, y);
	if (HasRelayAugmentButton() && mRelayAugmentPage >= 0 && mApp->GetDialogCount() == 0)
	{
		const bool hand = RelayHexOverviewUi::HandleMouseMove(*mApp, mBoard, x, y, mRelayWatchedMember);
		mApp->SetCursor(hand ? CURSOR_HAND : CURSOR_POINTER);
		MarkDirty();
	}
}

void SeedChooserScreen::MouseDrag(int x, int y)
{
	Widget::MouseDrag(x, y);
	if (HasRelayAugmentButton() && mRelayAugmentPage >= 0 && mApp->GetDialogCount() == 0)
	{
		RelayHexOverviewUi::HandleMouseDrag(*mApp, mBoard, x, y, mRelayWatchedMember);
		MarkDirty();
	}
}

void SeedChooserScreen::MouseWheel(int theDelta)
{
	if (HasRelayAugmentButton() && mRelayAugmentPage >= 0 && mApp->GetDialogCount() == 0)
	{
		RelayHexOverviewUi::HandleMouseWheel(*mApp, mBoard, mLastMouseX - mX, mLastMouseY - mY, theDelta, mRelayWatchedMember);
		MarkDirty();
		return;
	}
	Widget::MouseWheel(theDelta);
}

void SeedChooserScreen::MouseUp(int x, int y, int theClickCount)
{
	if (mApp->IsRelayRoomMatch() && mBoard && (Chat::Captured() || Chat::Hit(*mBoard, x + mX, y + mY)))
	{
		mRelayPressedOption = -1;
		return;
	}
	if (mApp->IsRelayRoomMatch() && mApp->mRelay &&
		RelayKickVoteUi::IsVisible(mApp->mRelay->GetRoom(), mApp->mRelay->GetKickVote()))
	{
		const auto& kvRoom = mApp->mRelay->GetRoom();
		const auto& kvVote = mApp->mRelay->GetKickVote();
		const auto placement = (!mRelayWatchedMember && !IsRelayDraft() && mRelayOpeningStage == RelayOpeningStage::Equip)
			? RelayKickVoteUi::Placement::ChooserEquip
			: RelayKickVoteUi::Placement::ChooserTopBar;
		auto kvCtx = RelayKickVoteUi::MakeContextFromApp(*mApp);
		if (mBoard && mBoard->IsCoopHost())
			kvCtx.chooserRight = CoopHudView::GetLayout(*mApp, mBoard->mSeedBank->mNumPackets).coopX + 465;
		if (mMenuButton)
			kvCtx.topMenuLeft = mMenuButton->mX;
		if (RelayKickVoteUi::Contains(kvRoom, kvVote, placement, x, y, kvCtx))
		{
			mRelayPressedOption = -1;
			return;
		}
	}
	if (HasRelayAugmentButton() && mRelayAugmentPage >= 0 && mApp->GetDialogCount() == 0)
	{
		RelayHexOverviewUi::HandleMouseUp(*mApp, mBoard, x, y, theClickCount, mRelayWatchedMember);
		mRelayPressedOption = -1;
		MarkDirty();
		return;
	}
	if (mRelayAugmentPage >= 0)
	{
		if (!HasRelayAugmentButton())
		{
			mRelayAugmentPage = -1;
			RelayHexOverviewUi::CloseCleanup();
		}
		else
		{
			return;
		}
	}
	if (theClickCount == 1 && mRelayWatchedMember && PageButton(0).Contains(x, y))
	{
		if (const auto* target = RelayWatchedMember(); target && target->loadoutSlots && ExtensionPlants::InPool(target->loadoutPool))
		{
			mWatchExtensionPage = !mWatchExtensionPage;
			return;
		}
	}
	if (theClickCount == 1 && HandleRelayAugmentObserver(x, y))
		return;
	if (mRelayWatchedMember)
	{
		if (theClickCount == 1 && mMenuButton->IsMouseOver())
			ButtonDepress(SeedChooserScreen_Menu);
		return;
	}
	if (mApp->IsRelayRoomMatch() && mRelayOpeningStage == RelayOpeningStage::EnemyVote)
	{
		if (theClickCount == 1 && mMenuButton->IsMouseOver())
			ButtonDepress(SeedChooserScreen_Menu);
		else if (theClickCount == 1)
			for (int i = 0; i < 2; ++i)
				if (RelayTombUi::VoteCard(mWidth, i).Contains(x, y))
					CastEnemyHexVote(i);
		return;
	}
	if (IsRelayDraft())
	{
		const int aPressed = mRelayPressedOption;
		mRelayPressedOption = -1;
		if (theClickCount == 1 && mMenuButton->IsMouseOver())
			ButtonDepress(SeedChooserScreen::SeedChooserScreen_Menu);
		else if (theClickCount == 1 && aPressed == RelayOpeningHitTest(x, y))
			ChooseRelayOpeningOption(aPressed);
		return;
	}
	if (theClickCount == 1)
	{
		if (mMenuButton->IsMouseOver()) ButtonDepress(SeedChooserScreen::SeedChooserScreen_Menu);
		else if (mStartButton->IsMouseOver()) ButtonDepress(SeedChooserScreen::SeedChooserScreen_Start);
		else if (mAlmanacButton->IsMouseOver()) ButtonDepress(SeedChooserScreen::SeedChooserScreen_Almanac);
		else if (mStoreButton->IsMouseOver()) ButtonDepress(SeedChooserScreen::SeedChooserScreen_Store);
	}
}

void SeedChooserScreen::UpdateImitaterButton()
{
	const auto rect = ImitaterRect();
	mImitaterButton->Resize(rect.mX, rect.mY, rect.mWidth, rect.mHeight);
	if (!HasSeedForChooser(SEED_IMITATER))
	{
		mImitaterButton->mBtnNoDraw = true;
		mImitaterButton->mDisabled = true;
	}
	else
	{
		mImitaterButton->mBtnNoDraw = false;
		const bool full = mBoard->IsCoopHost()
			? (CoopCanReady(0) || (mCoopReadyMask & 1)) &&
				(!mBoard->CoopPartnerTakeover() || CoopCanReady(1) || (mCoopReadyMask & 2))
			: mSeedsInBank >= mBoard->mSeedBank->mNumPackets;
		mImitaterButton->mDisabled = full || mChosenSeeds[SEED_IMITATER].mSeedState != SEED_PACKET_HIDDEN ||
			(mApp->IsRelayRoomMatch() && mRelayOpeningStage != RelayOpeningStage::Equip);
	}
}

void SeedChooserScreen::MouseDown(int x, int y, int theClickCount)
{
	if (mApp->IsRelayRoomMatch() && mBoard && (Chat::Captured() || Chat::Hit(*mBoard, x + mX, y + mY)))
	{
		mRelayPressedOption = -1;
		return;
	}
	if (mApp->IsRelayRoomMatch() && mApp->mRelay &&
		RelayKickVoteUi::IsVisible(mApp->mRelay->GetRoom(), mApp->mRelay->GetKickVote()))
	{
		const auto& kvRoom = mApp->mRelay->GetRoom();
		const auto& kvVote = mApp->mRelay->GetKickVote();
		const auto placement = (!mRelayWatchedMember && !IsRelayDraft() && mRelayOpeningStage == RelayOpeningStage::Equip)
			? RelayKickVoteUi::Placement::ChooserEquip
			: RelayKickVoteUi::Placement::ChooserTopBar;
		auto kvCtx = RelayKickVoteUi::MakeContextFromApp(*mApp);
		if (mBoard && mBoard->IsCoopHost())
			kvCtx.chooserRight = CoopHudView::GetLayout(*mApp, mBoard->mSeedBank->mNumPackets).coopX + 465;
		if (mMenuButton)
			kvCtx.topMenuLeft = mMenuButton->mX;
		if (RelayKickVoteUi::Contains(kvRoom, kvVote, placement, x + mX, y + mY, kvCtx))
		{
			if (theClickCount > 0)
			{
				const auto hit = RelayKickVoteUi::HitTest(kvRoom, kvVote, placement, x + mX, y + mY, kvCtx);
				if ((hit == RelayKickVoteUi::Hit::Yes || hit == RelayKickVoteUi::Hit::No) &&
					mApp->mRelay->CastKickVote(kvVote.seq, hit == RelayKickVoteUi::Hit::Yes))
				{
					mApp->PlaySample(SOUND_GRAVEBUTTON);
				}
			}
			mRelayPressedOption = -1;
			MarkDirty();
			return;
		}
	}
	if (mApp->IsRelayRoomMatch() && !Chat::IsOpen() && mRelayAugmentPage < 0 && mRelayOpeningStage != RelayOpeningStage::EnemyVote && Weather::Click(*mApp, x, y)) return;
	if (mApp->IsRelayRoomMatch() && mApp->TryClickCloudSaveRetry(x, y))
		return;
	if (HasRelayAugmentButton() && mBoard->HandleRelayAugmentClick(mRelayAugmentPage, x, y, theClickCount, mRelayWatchedMember))
	{
		mRelayPressedOption = -1;
		RemoveToolTip();
		MarkDirty();
		return;
	}
	if (mRelayAugmentPage >= 0)
	{
		if (!HasRelayAugmentButton())
		{
			mRelayAugmentPage = -1;
			RelayHexOverviewUi::CloseCleanup();
		}
		else
		{
			return;
		}
	}
	if (mApp->IsRelayRoomMatch() && (mRelayWatchedMember || RelaySetupMemberAt(x, y)))
	{
		mRelayPressedOption = -1;
		return;
	}
	if (!IsRelayDraft() && !mSeedsInFlight && HasExtensionPage() &&
		PageButton(mBoard->IsCoopHost() ? CoopHudView::GetLayout(*mApp, mBoard->mSeedBank->mNumPackets).coopX : 0).Contains(x, y))
	{
		mExtensionPage = !mExtensionPage;
		RemoveToolTip();
		UpdateImitaterButton();
		return;
	}
	Widget::MouseDown(x, y, theClickCount);
	if (IsRelayDraft())
	{
		if (theClickCount == 1 && mRelayOpeningStage == RelayOpeningStage::Plant)
		{
			const auto layout = RelayDraftUi::ComputePlantDraftLayout(mWidth, RelayOpeningOptionCount());
			const auto hit = RelayDraftUi::HitTestPlantDraft(layout, HasRelayOpeningRefresh(), x, y);
			if (hit.kind == RelayDraftUi::HitKind::StageInfoPill)
			{
				mRelayStageInfoTooltipPinned = !mRelayStageInfoTooltipPinned;
				MarkDirty();
				return;
			}
			mRelayStageInfoTooltipPinned = false;
		}
		if (theClickCount == 1 && mRelayOpeningStage == RelayOpeningStage::Perk && mTransmutationRewards.empty())
		{
			const auto hexLayout = RelayDraftUi::ComputeHexDraftLayout(mWidth, RelayOpeningOptionCount());
			const auto stats = RelayDraftUi::BuildHexDraftStats(*mApp, mBoard, mRelayOpenStatWing);
			const auto wings = RelayDraftUi::ComputeHexStatWingsLayout(
				hexLayout, stats.mVisibleLeftX, stats.mVisibleRightX, stats.mTopSafeY, stats.mBottomSafeY, stats.mHasStageSun);
			if (!wings.expanded)
			{
				const bool showSkip = GetRelayOpeningStatus().empty() && !mCoopVoteDeadline && !mBoard->IsCoopHost();
				const auto hit = RelayDraftUi::HitTestHexDraftWithWings(
					hexLayout, wings, mRelayOpenStatWing, HasRelayOpeningRefresh(), showSkip, x, y);
				if (hit.kind == RelayDraftUi::HitKind::StatWingToggleLeft)
				{
					mRelayOpenStatWing = (mRelayOpenStatWing == 1) ? 0 : 1;
					mRelayPressedOption = -1;
					mApp->PlaySample(SOUND_TAP);
					MarkDirty();
					return;
				}
				if (hit.kind == RelayDraftUi::HitKind::StatWingToggleRight)
				{
					mRelayOpenStatWing = (mRelayOpenStatWing == 2) ? 0 : 2;
					mRelayPressedOption = -1;
					mApp->PlaySample(SOUND_TAP);
					MarkDirty();
					return;
				}
				if (hit.kind == RelayDraftUi::HitKind::StatWingBody)
				{
					mRelayPressedOption = -1;
					return;
				}
				if (mRelayOpenStatWing != 0)
				{
					mRelayOpenStatWing = 0;
					mRelayPressedOption = -1;
					MarkDirty();
					return;
				}
			}
		}
		mRelayPressedOption = theClickCount == 1 && CanChooseRelayOpeningOption() ? RelayOpeningHitTest(x, y) : -1;
		return;
	}
	if (mApp->IsRelayRoomMatch() && !mMenuButton->IsMouseOver() &&
		((!CanChooseRelayOpeningOption() && !CanCancelRelayReady()) ||
			(mRelayOpeningStage == RelayOpeningStage::Ready && !mStartButton->IsMouseOver())))
		return;

	if (mSeedsInFlight > 0)
	{
		for (int i = 0; i < NUM_SEEDS_IN_CHOOSER; i++)
		{
			LandFlyingSeed(mChosenSeeds[i]);
		}
	}

	UpdateImitaterButton();
	if (mChooseState != CHOOSE_VIEW_LAWN && !mImitaterButton->mBtnNoDraw && ImitaterRect().Contains(x, y))
	{
		if (!mImitaterButton->mDisabled && !mApp->GetDialogCount())
		{
			mApp->PlaySample(SOUND_TAP);
			auto* dialog = new ImitaterDialog(false, mExtensionPage);
			mApp->AddDialog(dialog->mId, dialog);
			mApp->CenterDialog(dialog, dialog->mWidth, dialog->mHeight);
			mApp->mWidgetManager->SetFocus(dialog);
		}
		return;
	}

	if (mChooseState == CHOOSE_VIEW_LAWN)
	{
		CancelLawnView();
	}
	else if (theClickCount == 1 && HandleSoloHexDockMouseDown(x, y))
	{
		return;
	}
	else if (mRandomButton->IsMouseOver())
	{
		mApp->PlaySample(Sexy::SOUND_TAP);
		ButtonDepress(SeedChooserScreen::SeedChooserScreen_Random);
	}
	else if (mViewLawnButton->IsMouseOver())
	{
		mApp->PlaySample(Sexy::SOUND_TAP);
		ButtonDepress(SeedChooserScreen::SeedChooserScreen_ViewLawn);
	}
	else if (mMenuButton->IsMouseOver())
	{
		mApp->PlaySample(Sexy::SOUND_GRAVEBUTTON);
	}
	else if (mStartButton->IsMouseOver() || mAlmanacButton->IsMouseOver() || mStoreButton->IsMouseOver())
	{
		mApp->PlaySample(Sexy::SOUND_TAP);
	}
	else
	{
		if (!mBoard->mSeedBank->ContainsPoint(x, y) && !mAlmanacButton->IsMouseOver() && !mStoreButton->IsMouseOver() && mApp->CanShowAlmanac())
		{
			Zombie* aZombie = mBoard->ZombieHitTest(x - mBoard->GetCameraDrawX(), y - mBoard->mY);
			if (aZombie && aZombie->mFromWave == Zombie::ZOMBIE_WAVE_CUTSCENE && aZombie->mZombieType != ZOMBIE_REDEYE_GARGANTUAR)
			{
				mApp->PlaySample(Sexy::SOUND_TAP);
				mApp->DoAlmanacDialog(SEED_NONE, aZombie->mZombieType)->WaitForResult(true);
				mApp->mMusic->MakeSureMusicIsPlaying(MUSIC_TUNE_CHOOSE_YOUR_SEEDS);
				return;
			}
		}

		SeedType aSeedType = SeedHitTest(x, y);
		if (aSeedType != SEED_NONE && !SeedNotAllowedToPick(aSeedType))
		{
			if (SeedNotAllowedDuringTrial(aSeedType))
			{
				mApp->PlaySample(Sexy::SOUND_TAP);
				if (mApp->LawnMessageBox(
					DIALOG_MESSAGE,
					"[GET_FULL_VERSION_TITLE]",
					"[GET_FULL_VERSION_BODY]",
					"[GET_FULL_VERSION_YES_BUTTON]",
					"[GET_FULL_VERSION_NO_BUTTON]",
					Dialog::BUTTONS_YES_NO
				) == Dialog::ID_YES)
				{
					mApp->DoBackToMain();
				}
			}
			else
			{
				ChosenSeed& aChosenSeed = mChosenSeeds[aSeedType];
				if (aChosenSeed.mSeedState == SEED_IN_BANK)
				{
					if (aChosenSeed.mCrazyDavePicked)
					{
						mApp->PlaySample(Sexy::SOUND_BUZZER);
						mToolTip->FlashWarning();
					}
					else ClickedSeedInBank(aChosenSeed);
				}
				else if (aChosenSeed.mSeedState == SEED_IN_CHOOSER)
					ClickedSeedInChooser(aChosenSeed);
			}
		}
	}
}

bool SeedChooserScreen::PickedPlantType(SeedType theSeedType)
{
	for (SeedType aSeedType = SEED_PEASHOOTER; aSeedType < NUM_SEEDS_IN_CHOOSER; aSeedType = (SeedType)(aSeedType + 1))
	{
		ChosenSeed& aChosenSeed = mChosenSeeds[aSeedType];
		if (aChosenSeed.mSeedState == SEED_IN_BANK)
		{
			if (aChosenSeed.mSeedType == theSeedType || (aChosenSeed.mSeedType == SEED_IMITATER && aChosenSeed.mImitaterType == theSeedType))
			{
				return true;
			}
		}
	}
	return false;
}

void SeedChooserScreen::CloseSeedChooser()
{
	if (mApp->IsRelayRoomMatch())
	{
		mBoard->mCutScene->EndSeedChooser();
		return;
	}
	DBG_ASSERT(mBoard->mSeedBank->mNumPackets == mBoard->GetNumSeedsInBank());
	for (int anIndex = 0; anIndex < mBoard->mSeedBank->mNumPackets; anIndex++)
	{
		SeedType aSeedType = FindSeedInBank(anIndex);
		if (!IsChooserSeed(aSeedType)) return;
		ChosenSeed& aChosenSeed = mChosenSeeds[aSeedType];
		SeedPacket& aSeedPacket = mBoard->mSeedBank->mSeedPackets[anIndex];
		aSeedPacket.SetPacketType(aSeedType, aChosenSeed.mImitaterType);
		if (aChosenSeed.mRefreshing)
		{
			aSeedPacket.mRefreshCounter = aChosenSeed.mRefreshCounter;
			aSeedPacket.mRefreshTime = Plant::GetRefreshTime(aSeedPacket.mPacketType, aSeedPacket.mImitaterType);
			aSeedPacket.mRefreshing = true;
			aSeedPacket.mActive = false;
		}
	}
	mBoard->mCutScene->EndSeedChooser();
}

void SeedChooserScreen::KeyDown(KeyCode theKey)
{
	if (mApp->IsRelayRoomMatch())
	{
		if (theKey == KEYCODE_ESCAPE && mRelayAugmentPage >= 0)
		{
			if (!RelayHexOverviewUi::HandleEscape())
				mRelayAugmentPage = -1;
			MarkDirty();
		}
		else if (theKey == KEYCODE_ESCAPE && IsRelayDraft() && mRelayOpenStatWing != 0)
		{
			mRelayOpenStatWing = 0;
			MarkDirty();
		}
		else if (theKey == KEYCODE_ESCAPE && mRelayWatchedMember)
		{
			mRelayWatchedMember = 0;
			MarkDirty();
		}
		else if (theKey == KEYCODE_ESCAPE)
			ButtonDepress(SeedChooserScreen::SeedChooserScreen_Menu);
		else if (mRelayWatchedMember || mRelayAugmentPage >= 0)
			return;
		else if (mRelayOpeningStage == RelayOpeningStage::EnemyVote)
		{
			if (theKey == '1' || theKey == KEYCODE_NUMPAD1)
				CastEnemyHexVote(0);
			else if (theKey == '2' || theKey == KEYCODE_NUMPAD2)
				CastEnemyHexVote(1);
		}
		else if (!IsRelayDraft())
		{
			if (theKey == KEYCODE_RETURN)
				ButtonDepress(SeedChooserScreen::SeedChooserScreen_Start);
		}
		else if (theKey == KEYCODE_RETURN)
			ChooseRelayOpeningOption(RelayOpeningFooter);
#ifndef NDEBUG
		else if (theKey == KEYCODE_F9 && IsRelayDraft())
		{
			mDebugDraftPreviewMode = (mDebugDraftPreviewMode + 1) % 4;
			MarkDirty();
		}
#endif
		else if (theKey >= '1' && theKey <= '4')
			ChooseRelayOpeningOption(theKey - '1');
		else if (theKey >= KEYCODE_NUMPAD1 && theKey <= KEYCODE_NUMPAD4)
			ChooseRelayOpeningOption(theKey - KEYCODE_NUMPAD1);
		return;
	}
	mBoard->DoTypingCheck(theKey);

	if (mChooseState == CHOOSE_VIEW_LAWN && (theKey == KeyCode::KEYCODE_SPACE || theKey == KeyCode::KEYCODE_RETURN || theKey == KeyCode::KEYCODE_ESCAPE))
	{
		CancelLawnView();
	}
	else if (theKey == KeyCode::KEYCODE_RETURN && mChooseState == CHOOSE_NORMAL &&
		mApp->GetDialogCount() == 0 && !mStartButton->mDisabled && !mStartButton->mBtnNoDraw)
	{
		ButtonDepress(SeedChooserScreen::SeedChooserScreen_Start);
	}
	else if (theKey == KeyCode::KEYCODE_ESCAPE)
	{
		ButtonDepress(SeedChooserScreen::SeedChooserScreen_Menu);
	}
}

void SeedChooserScreen::KeyChar(char theChar)
{
	if (!mApp->IsRelayRoomMatch())
		mBoard->KeyChar(theChar);
}

void SeedChooserScreen::KeyDown(KeyCode theKey, bool theIsRepeat)
{
	if (theIsRepeat && (mApp->IsRelayRoomMatch() || theKey == KeyCode::KEYCODE_RETURN))
		return;
	KeyDown(theKey);
}

void SeedChooserScreen::UpdateAfterPurchase()
{
	for (SeedType aSeedType = SEED_PEASHOOTER; aSeedType < NUM_SEEDS_IN_CHOOSER; aSeedType = (SeedType)(aSeedType + 1))
	{
		ChosenSeed& aChosenSeed = mChosenSeeds[aSeedType];
		if (aChosenSeed.mSeedState == SEED_IN_BANK)
			GetSeedPositionInBank(aChosenSeed.mSeedIndexInBank, aChosenSeed.mX, aChosenSeed.mY);
		else if (aChosenSeed.mSeedState == SEED_IN_CHOOSER)
			GetSeedPositionInChooser(aSeedType, aChosenSeed.mX, aChosenSeed.mY);
		else continue;
		aChosenSeed.mStartX = aChosenSeed.mX;
		aChosenSeed.mStartY = aChosenSeed.mY;
		aChosenSeed.mEndX = aChosenSeed.mX;
		aChosenSeed.mEndY = aChosenSeed.mY;
	}
	EnableStartButton(mSeedsInBank == mBoard->mSeedBank->mNumPackets);
	UpdateImitaterButton();
}

bool SeedChooserScreen::ShouldShowSoloHexDock() const
{
	return mApp && !mApp->IsRelayRoomMatch() && !mApp->UsesRelayCombatRules() &&
		mChooseState == CHOOSE_NORMAL && mMouseVisible &&
		mApp->IsSoloHexWarehouseEligibleForCurrentLevel();
}

SeedChooserScreen::SoloHexDockLayout SeedChooserScreen::ComputeSoloHexDockLayout() const
{
	SoloHexDockLayout l;
	if (!ShouldShowSoloHexDock())
		return l;

	l.visible = true;
	int leftClearX = 472;
	if (mImitaterButton && !mImitaterButton->mBtnNoDraw)
	{
		const Rect im = ImitaterRect();
		leftClearX = std::max(leftClearX, im.mX + im.mWidth + 8);
	}
	const int rightEdge = std::min(mWidth, BOARD_WIDTH) - 8;
	const int bottomAnchorY =
		((mStoreButton && !mStoreButton->mBtnNoDraw) ? mStoreButton->mY
		: (mAlmanacButton && !mAlmanacButton->mBtnNoDraw) ? mAlmanacButton->mY : 572) - 8;
	const int availW = rightEdge - leftClearX;
	l.canExpand = (availW >= 228);

	if (!l.canExpand || mSoloHexDockUserCollapsed)
	{
		l.collapsed = true;
		const int w = std::clamp(availW, 132, 168);
		const int h = 30;
		l.dock = Rect(rightEdge - w, bottomAnchorY - h, w, h);
		l.collapseBtn = l.dock;
		return l;
	}

	l.collapsed = false;
	const int dockW = std::min(256, availW);
	const int dockH = 88;
	l.dock = Rect(rightEdge - dockW, bottomAnchorY - dockH, dockW, dockH);

	const int hdrY = l.dock.mY + 7;
	const int hdrH = 22;
	l.collapseBtn = Rect(l.dock.mX + l.dock.mWidth - 24, hdrY, 18, hdrH);
	l.editBtn = Rect(l.collapseBtn.mX - 48, hdrY, 44, hdrH);
	l.toggleBtn = Rect(l.editBtn.mX - 42, hdrY, 38, hdrH);

	constexpr int padX = 8;
	constexpr int gap = 4;
	const int slotW = std::max(28, (l.dock.mWidth - padX * 2 - gap * 4) / 5);
	const int slotH = 44;
	const int slotY = l.dock.mY + 35;
	for (int i = 0; i < 5; ++i)
		l.slots[i] = Rect(l.dock.mX + padX + i * (slotW + gap), slotY, slotW, slotH);

	return l;
}

void SeedChooserScreen::DrawSoloHexDock(Graphics* g)
{
	const SoloHexDockLayout l = ComputeSoloHexDockLayout();
	if (!l.visible || !g || !mApp)
		return;

	if (mApp->mPlayerInfo)
		RelayHexWarehouseStore::Global().EnsureLoadedForProfile(mApp->mPlayerInfo->mId);
	const auto& store = RelayHexWarehouseStore::Global();
	const int mx = mLastMouseX - mX;
	const int my = mLastMouseY - mY;
	const double timeSec = static_cast<double>(SDL_GetTicks()) * 0.001;
	auto toBox = [](const Rect& r) { return RelayDraftUi::Box{r.mX, r.mY, r.mWidth, r.mHeight}; };

	RelayHexCardUi::DrawHexDock9Slice(g, *mApp, toBox(l.dock));

	if (l.collapsed)
	{
		char buf[64]{};
		const std::string fmt = mApp->GetString("RELAY_HEX_DOCK_CAPSULE", "Hex (%d/%d) >");
		std::snprintf(buf, sizeof(buf), fmt.c_str(), store.ActiveEquippedCount(), store.UnlockedSlots());
		const bool hov = l.dock.Contains(mx, my);
		const Sexy::Color tc = !store.EnabledForPve() ? Sexy::Color(152, 164, 182)
			: hov ? Sexy::Color(255, 232, 142) : Sexy::Color(245, 215, 110);
		RelaySlateUi::DrawTextClipped(g, buf, RelaySlateUi::HudFont(12), tc, toBox(l.dock), DS_ALIGN_CENTER);
		return;
	}

	// Expanded header: title + ON/OFF toggle + Edit ("换装") + collapse chevron
	const int titleW = std::max(40, l.toggleBtn.mX - (l.dock.mX + 8) - 4);
	RelaySlateUi::DrawTextClipped(g,
		mApp->GetString("RELAY_HEX_DOCK_TITLE", "Hex Loadout"),
		RelaySlateUi::HudFont(12), Sexy::Color(245, 215, 110),
		{l.dock.mX + 8, l.dock.mY + 7, titleW, 22}, DS_ALIGN_LEFT);

	const bool on = store.EnabledForPve();
	const bool togHov = l.toggleBtn.Contains(mx, my);
	RelayDraftUi::DrawSlateBeveledBox(g, toBox(l.toggleBtn), 2,
		on ? (togHov ? Sexy::Color(40, 82, 60, 245) : Sexy::Color(30, 62, 46, 238))
			: (togHov ? Sexy::Color(60, 68, 86, 245) : Sexy::Color(44, 50, 64, 236)),
		on ? Sexy::Color(108, 212, 142, 235) : Sexy::Color(112, 126, 148, 215), 1, false);
	RelaySlateUi::DrawTextClipped(g,
		on ? mApp->GetString("RELAY_HEX_DOCK_ON", "ON") : mApp->GetString("RELAY_HEX_DOCK_OFF", "OFF"),
		RelaySlateUi::HudFont(10),
		on ? Sexy::Color(208, 250, 218) : Sexy::Color(192, 202, 218),
		toBox(l.toggleBtn), DS_ALIGN_CENTER);

	const bool editHov = l.editBtn.Contains(mx, my);
	RelayDraftUi::DrawSlateBeveledBox(g, toBox(l.editBtn), 2,
		editHov ? RelaySlateUi::Colors::GoldBtnHover : RelaySlateUi::Colors::GoldBtnBg,
		RelaySlateUi::Colors::GoldBtnBorder, 1, false);
	RelaySlateUi::DrawTextClipped(g,
		mApp->GetString("RELAY_HEX_DOCK_EDIT", "Edit"),
		RelaySlateUi::HudFont(10), Sexy::Color(245, 215, 110),
		toBox(l.editBtn), DS_ALIGN_CENTER);

	const bool colHov = l.collapseBtn.Contains(mx, my);
	RelayDraftUi::DrawSlateBeveledBox(g, toBox(l.collapseBtn), 2,
		colHov ? Sexy::Color(52, 64, 84, 240) : Sexy::Color(30, 38, 52, 225),
		Sexy::Color(98, 114, 142, 210), 1, false);
	RelaySlateUi::DrawTextClipped(g, "-", RelaySlateUi::HudFont(12), Sexy::Color(214, 224, 238),
		toBox(l.collapseBtn), DS_ALIGN_CENTER);

	// 5 mini slots
	const int unlocked = store.UnlockedSlots();
	for (int i = 0; i < 5; ++i)
	{
		const RelayDraftUi::Box sb = toBox(l.slots[i]);
		const bool hov = l.slots[i].Contains(mx, my);
		if (i < static_cast<int>(store.EquippedIds().size()))
		{
			const std::string& id = store.EquippedIds()[static_cast<std::size_t>(i)];
			const auto resolved = RelayHexWarehouse::ResolveItem(id);
			const int charges = store.RemainingCharges(id);
			const bool dim = (!on || charges <= 0);
			RelayDraftUi::DrawSlateBeveledBox(g, sb, 2,
				dim ? Sexy::Color(24, 28, 36, 220) : (hov ? Sexy::Color(44, 56, 74, 245) : Sexy::Color(32, 42, 58, 238)),
				dim ? Sexy::Color(90, 98, 112, 185) : (hov ? Sexy::Color(245, 215, 110) : Sexy::Color(148, 168, 198, 225)),
				1, false);

			const RelayDraftUi::Box iconBox{sb.x + (sb.w - 30) / 2, sb.y + 3, 30, 30};
			if (resolved.Valid() && !resolved.definition->plants.empty())
				RelayHexCardUi::DrawPlantMiniIcon(g, iconBox, resolved.definition->plants[0]);
			else
				RelayHexCardUi::DrawTierIcon(g, *mApp, iconBox, static_cast<int>(resolved.quality), timeSec);

			char cBuf[16]{};
			std::snprintf(cBuf, sizeof(cBuf), "x%d", charges);
			RelaySlateUi::DrawTextClipped(g, cBuf, RelaySlateUi::HudFont(9),
				charges > 0 ? Sexy::Color(245, 215, 110) : Sexy::Color(224, 128, 128),
				{sb.x, sb.Bottom() - 12, sb.w, 12}, DS_ALIGN_CENTER);
		}
		else if (i < unlocked)
		{
			RelayDraftUi::DrawSlateBeveledBox(g, sb, 2,
				hov ? Sexy::Color(34, 42, 56, 235) : Sexy::Color(22, 28, 38, 222),
				hov ? Sexy::Color(186, 168, 110, 220) : Sexy::Color(76, 92, 116, 200), 1, true);
			RelaySlateUi::DrawTextClipped(g, "+", RelaySlateUi::HudFont(14), Sexy::Color(136, 152, 176), sb, DS_ALIGN_CENTER);
		}
		else
		{
			RelayDraftUi::DrawSlateBeveledBox(g, sb, 2, Sexy::Color(18, 22, 30, 215), Sexy::Color(62, 72, 88, 185), 1, true);
			const int lockSz = std::min(22, sb.w - 8);
			RelayHexCardUi::DrawLockIcon(g, *mApp,
				{sb.x + (sb.w - lockSz) / 2, sb.y + (sb.h - lockSz) / 2, lockSz, lockSz}, 175);
		}
	}
}

bool SeedChooserScreen::IsMouseOverSoloHexDock(int x, int y) const
{
	const SoloHexDockLayout l = ComputeSoloHexDockLayout();
	return l.visible && l.dock.Contains(x, y);
}

bool SeedChooserScreen::HandleSoloHexDockMouseDown(int x, int y)
{
	const SoloHexDockLayout l = ComputeSoloHexDockLayout();
	if (!l.visible || !l.dock.Contains(x, y))
		return false;

	RemoveToolTip();
	if (mApp && mApp->mPlayerInfo)
		RelayHexWarehouseStore::Global().EnsureLoadedForProfile(mApp->mPlayerInfo->mId);

	auto openWarehouse = [&]() {
		if (!mApp)
			return;
		mApp->PlaySample(Sexy::SOUND_TAP);
		auto* dlg = new RelayHexWarehouseDialog(mApp);
		mApp->AddDialog(dlg->mId, dlg);
		dlg->WaitForResult(true);
		SyncSoloHexWarehouseLoadout();
		mApp->mMusic->MakeSureMusicIsPlaying(MUSIC_TUNE_CHOOSE_YOUR_SEEDS);
	};

	if (l.collapsed)
	{
		if (l.canExpand)
		{
			mSoloHexDockUserCollapsed = false;
			if (mApp) mApp->PlaySample(Sexy::SOUND_TAP);
			MarkDirty();
		}
		else
		{
			openWarehouse();
		}
		return true;
	}

	if (l.collapseBtn.Contains(x, y))
	{
		mSoloHexDockUserCollapsed = true;
		if (mApp) mApp->PlaySample(Sexy::SOUND_TAP);
		MarkDirty();
		return true;
	}
	if (l.toggleBtn.Contains(x, y))
	{
		auto& store = RelayHexWarehouseStore::Global();
		store.SetEnabledForPve(!store.EnabledForPve());
		if (mApp) mApp->PlaySample(Sexy::SOUND_TAP);
		SyncSoloHexWarehouseLoadout();
		return true;
	}
	if (l.editBtn.Contains(x, y))
	{
		openWarehouse();
		return true;
	}
	for (int i = 0; i < 5; ++i)
	{
		if (l.slots[i].Contains(x, y))
		{
			openWarehouse();
			return true;
		}
	}
	return true;
}

void SeedChooserScreen::SyncSoloHexWarehouseLoadout()
{
	if (!mApp || !mBoard || mApp->IsRelayRoomMatch() || mApp->UsesRelayCombatRules())
		return;

	mApp->SyncSoloWarehousePreviewPerks();
	const bool wantPocket = mApp->IsSoloHexWarehouseEligibleForCurrentLevel() &&
		mApp->GetRelayPerks().HasEffect(RelayPerkEffect::BottomlessPocket, SEED_NONE) &&
		mBoard->CanOfferBottomlessPocket();

	if (wantPocket && mBoard->mBonusSlotIndex < 0)
	{
		if (mBoard->ActivateBottomlessPocket())
		{
			mBoard->mSeedBank->mNumPackets = mBoard->GetNumSeedsInBank();
			mBoard->mSeedBank->UpdateWidth();
		}
	}
	else if (!wantPocket && mBoard->mBonusSlotIndex >= 0)
	{
		for (int i = 0; i < NUM_SEEDS_IN_CHOOSER; ++i)
			LandFlyingSeed(mChosenSeeds[i]);
		const int baseSlots = mBoard->GetBaseNumSeedsInBank();
		for (SeedType st = SEED_PEASHOOTER; st < NUM_SEEDS_IN_CHOOSER; st = static_cast<SeedType>(st + 1))
		{
			ChosenSeed& cs = mChosenSeeds[st];
			if (cs.mSeedState == SEED_IN_BANK && cs.mSeedIndexInBank >= baseSlots)
			{
				cs.mSeedState = (st == SEED_IMITATER) ? SEED_PACKET_HIDDEN : SEED_IN_CHOOSER;
				if (st == SEED_IMITATER)
					cs.mImitaterType = SEED_NONE;
				cs.mSeedIndexInBank = 0;
				if (mSeedsInBank > 0)
					--mSeedsInBank;
			}
		}
		mBoard->mBonusSlotIndex = -1;
		mBoard->mSeedBank->mNumPackets = mBoard->GetNumSeedsInBank();
		mBoard->mSeedBank->UpdateWidth();
	}

	if (!mApp->IsRelayRoomMatch() && mApp->CanShowStore())
	{
		mStoreButton->mBtnNoDraw = false;
		mStoreButton->mDisabled = false;
	}
	UpdateAfterPurchase();
	MarkDirty();
}
