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
#include "../../GameConstants.h"
#include "../System/PlayerInfo.h"
#include "../System/RelayClient.h"
#include "../System/ReanimationLawn.h"
#include <SDL3/SDL_timer.h>
#include "misc/Debug.h"
#include "widget/Dialog.h"
#include "misc/MTRand.h"
#include "../../PvzpLib/PvzpStringFile.h"
#include "widget/WidgetManager.h"
#include <algorithm>
#include <format>
#include <vector>

namespace
{
constexpr int RelayOpeningFooter = 4;
constexpr int RelayOpeningRefreshFirst = 5;
constexpr SeedType RelayStarterSeeds[] = {SEED_SUNFLOWER, SEED_PEASHOOTER, SEED_WALLNUT};
constexpr size_t RelayOpeningPlantPicks = 5;
static_assert(RoomSeedPoolSize - std::size(RelayStarterSeeds) >= RelayOpeningPlantPicks);
// One stored coin unit is worth ten in the balance display.
constexpr int RelayRefreshCosts[] = {20, 100, 300, 1000};
constexpr int RelayAugmentRefreshCosts[] = {20, 100, 500};

std::string RelayPlantStarPreview(LawnApp* theApp, SeedType theSeed)
{
	const auto* aLine = FindPlantStarLine(theSeed);
	if (!aLine)
		return {};

	const auto aValue = theApp->GetPlantStatOptional(theSeed, aLine->stat);
	if (!aValue)
		return {};

	const auto aStars = PlantStarLevel(*aLine, *aValue);
	if (aStars <= 0)
		return {};

	switch (theSeed)
	{
	case SEED_SUNFLOWER:
		if (aStars == 3)
			return theApp->GetString("RELAY_OPENING_SUNFLOWER_STAR_THREE", "3-star: +12% sun rate, -15% CD\nInstant sun on planting");
		if (aStars == 2)
			return theApp->GetString("RELAY_OPENING_SUNFLOWER_STAR_TWO", "2-star: +12% sun rate, -15% recharge");
		return theApp->GetString("RELAY_OPENING_SUNFLOWER_STAR_ONE", "1-star: +12% sun rate");
	case SEED_PEASHOOTER:
		if (aStars == 3)
			return theApp->GetString("RELAY_OPENING_PEASHOOTER_STAR_THREE", "3-star: +12% speed, +15% dmg\n30% big pea (2x direct)");
		if (aStars == 2)
			return theApp->GetString("RELAY_OPENING_PEASHOOTER_STAR_TWO", "2-star: +12% speed, +15% direct dmg");
		return theApp->GetString("RELAY_OPENING_PEASHOOTER_STAR_ONE", "1-star: +12% attack speed");
	case SEED_REPEATER:
		if (aStars == 3)
			return theApp->GetString("RELAY_OPENING_REPEATER_STAR_THREE", "3-star: +12% speed, +30% combo dmg\n2-3-2-3 pulse bursts");
		if (aStars == 2)
			return theApp->GetString("RELAY_OPENING_REPEATER_STAR_TWO", "2-star: +12% speed, +30% combo dmg");
		return theApp->GetString("RELAY_OPENING_REPEATER_STAR_ONE", "1-star: +12% attack speed");
	case SEED_CHERRYBOMB:
		if (aStars == 3)
			return theApp->GetString("RELAY_OPENING_CHERRYBOMB_STAR_THREE", "3-star: -10% CD, -25% fuse, +12% radius\n30% mini cherry");
		if (aStars == 2)
			return theApp->GetString("RELAY_OPENING_CHERRYBOMB_STAR_TWO", "2-star: -10% CD, -25% fuse, +12% radius");
		return theApp->GetString("RELAY_OPENING_CHERRYBOMB_STAR_ONE", "1-star: -10% recharge time");
	case SEED_WALLNUT:
		if (aStars == 3)
			return theApp->GetString("RELAY_OPENING_WALLNUT_STAR_THREE", "3-star: +15% HP, -15% CD\n1000 armor & break shockwave");
		if (aStars == 2)
			return theApp->GetString("RELAY_OPENING_WALLNUT_STAR_TWO", "2-star: +15% HP, -15% recharge");
		return theApp->GetString("RELAY_OPENING_WALLNUT_STAR_ONE", "1-star: +15% max health");
	case SEED_POTATOMINE:
		if (aStars == 3)
			return theApp->GetString("RELAY_OPENING_POTATOMINE_STAR_THREE", "3-star: -20% arm time, +25% radius\n30% re-arm after blast");
		if (aStars == 2)
			return theApp->GetString("RELAY_OPENING_POTATOMINE_STAR_TWO", "2-star: -20% arm time, +25% radius");
		return theApp->GetString("RELAY_OPENING_POTATOMINE_STAR_ONE", "1-star: -20% arming time");
	case SEED_SNOWPEA:
		if (aStars == 3)
			return theApp->GetString("RELAY_OPENING_SNOWPEA_STAR_THREE", "3-star: +12% speed, +15% chilled dmg\n+15% freeze meter on chilled");
		if (aStars == 2)
			return theApp->GetString("RELAY_OPENING_SNOWPEA_STAR_TWO", "2-star: +12% speed, +15% chilled dmg");
		return theApp->GetString("RELAY_OPENING_SNOWPEA_STAR_ONE", "1-star: +12% attack speed");
	case SEED_PUFFSHROOM:
		if (aStars == 3)
			return theApp->GetString("RELAY_OPENING_PUFFSHROOM_STAR_THREE", "3-star: -10% CD, +0.5 tile range\nSpore burst at 6 stacks (150% AoE)");
		if (aStars == 2)
			return theApp->GetString("RELAY_OPENING_PUFFSHROOM_STAR_TWO", "2-star: -10% CD, +0.5 tile range");
		return theApp->GetString("RELAY_OPENING_PUFFSHROOM_STAR_ONE", "1-star: -10% recharge");
	case SEED_SUNSHROOM:
		if (aStars == 3)
			return theApp->GetString("RELAY_OPENING_SUNSHROOM_STAR_THREE", "3-star: +10% sun rate, -20% growth\n30 sun & instant sun on growth");
		if (aStars == 2)
			return theApp->GetString("RELAY_OPENING_SUNSHROOM_STAR_TWO", "2-star: +10% sun rate, -20% growth");
		return theApp->GetString("RELAY_OPENING_SUNSHROOM_STAR_ONE", "1-star: +10% sun rate");
	case SEED_FUMESHROOM:
		if (aStars == 3)
			return theApp->GetString("RELAY_OPENING_FUMESHROOM_STAR_THREE", "3-star: +10% speed, +15% crowd dmg\nAcid 3s: +15% dmg taken, +25% vs armor");
		if (aStars == 2)
			return theApp->GetString("RELAY_OPENING_FUMESHROOM_STAR_TWO", "2-star: +10% speed, +15% crowd dmg");
		return theApp->GetString("RELAY_OPENING_FUMESHROOM_STAR_ONE", "1-star: +10% attack speed");
	case SEED_GRAVEBUSTER:
		if (aStars == 3)
			return theApp->GetString("RELAY_OPENING_GRAVEBUSTER_STAR_THREE", "3-star: +25% eat speed, 400 armor\n50 sun on grave completion");
		if (aStars == 2)
			return theApp->GetString("RELAY_OPENING_GRAVEBUSTER_STAR_TWO", "2-star: +25% eat speed, 400 armor");
		return theApp->GetString("RELAY_OPENING_GRAVEBUSTER_STAR_ONE", "1-star: +25% grave eating speed");
	case SEED_HYPNOSHROOM:
		if (aStars == 3)
			return theApp->GetString("RELAY_OPENING_HYPNOSHROOM_STAR_THREE", "3-star: -15% CD, hypno buffs\nDeath contagion to 1 enemy");
		if (aStars == 2)
			return theApp->GetString("RELAY_OPENING_HYPNOSHROOM_STAR_TWO", "2-star: -15% CD, hypno heal +50% HP +25% bite");
		return theApp->GetString("RELAY_OPENING_HYPNOSHROOM_STAR_ONE", "1-star: -15% recharge");
	case SEED_SCAREDYSHROOM:
		if (aStars == 3)
			return theApp->GetString("RELAY_OPENING_SCAREDYSHROOM_STAR_THREE", "3-star: +15% long-range, calm mind\nEvery 5th shot: 2x sniper spore");
		if (aStars == 2)
			return theApp->GetString("RELAY_OPENING_SCAREDYSHROOM_STAR_TWO", "2-star: +15% long-range, same-row scare, -40% hidden dmg");
		return theApp->GetString("RELAY_OPENING_SCAREDYSHROOM_STAR_ONE", "1-star: +15% long-range damage");
	case SEED_ICESHROOM:
		if (aStars == 3)
			return theApp->GetString("RELAY_OPENING_ICESHROOM_STAR_THREE", "3-star: shorter recharge and fuse\nOn thaw: frost pulse and freeze meter");
		if (aStars == 2)
			return theApp->GetString("RELAY_OPENING_ICESHROOM_STAR_TWO", "2-star: -12% recharge, -40% fuse\n+40 base freeze blast damage");
		return theApp->GetString("RELAY_OPENING_ICESHROOM_STAR_ONE", "1-star: -12% recharge");
	case SEED_DOOMSHROOM:
		if (aStars == 3)
			return theApp->GetString("RELAY_OPENING_DOOMSHROOM_STAR_THREE", "3-star: stronger blast, shorter crater\n3x3 radiation for 12s");
		if (aStars == 2)
			return theApp->GetString("RELAY_OPENING_DOOMSHROOM_STAR_TWO", "2-star: +20% blast, -40% crater time");
		return theApp->GetString("RELAY_OPENING_DOOMSHROOM_STAR_ONE", "1-star: +20% blast damage");
	case SEED_LILYPAD:
		if (aStars == 3)
			return theApp->GetString("RELAY_OPENING_LILYPAD_STAR_THREE", "3-star: -20% CD, 3s regen\n+6% speed per adjacent Lily Pad (max +18%)");
		if (aStars == 2)
			return theApp->GetString("RELAY_OPENING_LILYPAD_STAR_TWO", "2-star: -20% CD, 3s heal 3% HP (min 15)");
		return theApp->GetString("RELAY_OPENING_LILYPAD_STAR_ONE", "1-star: -20% recharge");
	case SEED_SQUASH:
		if (aStars == 3)
			return theApp->GetString("RELAY_OPENING_SQUASH_STAR_THREE", "3-star: -15% CD, +25% smash area\n0.4s later: 50% dmg second smash");
		if (aStars == 2)
			return theApp->GetString("RELAY_OPENING_SQUASH_STAR_TWO", "2-star: -15% CD, +25% smash area");
		return theApp->GetString("RELAY_OPENING_SQUASH_STAR_ONE", "1-star: -15% recharge");
	default:
		return {};
	}
}

Rect RelayDraftCardRect(int theWidth, int theCount, int theIndex)
{
	return Rect((theWidth - (222 * theCount - 18)) / 2 + 222 * theIndex, 180, 204, 244);
}

Rect RelayRefreshButtonRect(int theWidth, int theCount, int theIndex)
{
	const Rect aCard = RelayDraftCardRect(theWidth, theCount, theIndex);
	const int aCapWidth = IMAGE_BUTTON_LEFT->mWidth + IMAGE_BUTTON_RIGHT->mWidth;
	const int aTileWidth = IMAGE_BUTTON_MIDDLE->mWidth;
	// DrawStoneButton renders only whole middle tiles.
	const int aButtonWidth = aCapWidth + std::max(0, (aCard.mWidth - aCapWidth) / aTileWidth) * aTileWidth;
	return Rect(aCard.mX + (aCard.mWidth - aButtonWidth) / 2, 434, aButtonWidth, 44);
}

Rect RelayOpeningFooterRect(int theWidth)
{
	return Rect(theWidth / 2 - 120, 514, 240, 46);
}

template <typename Option, size_t Size>
void RollRelayOptions(std::vector<Option> thePool, std::array<Option, Size>& theOptions)
{
	for (size_t i = 0; i < std::min(Size, thePool.size()); ++i)
	{
		std::swap(thePool[i], thePool[i + Rand(static_cast<int>(thePool.size() - i))]);
		theOptions[i] = thePool[i];
	}
}

template <typename Option, size_t Size>
Option RollRelayReplacement(std::vector<Option> thePool, const std::array<Option, Size>& theOptions)
{
	std::erase_if(thePool, [&theOptions](Option theOption) {
		return std::find(theOptions.begin(), theOptions.end(), theOption) != theOptions.end();
	});
	return thePool[Rand(static_cast<int>(thePool.size()))];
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

std::string RelayQualityLabel(LawnApp* theApp, RelayPerkQuality theQuality)
{
	switch (theQuality)
	{
	case RelayPerkQuality::Silver: return theApp->GetString("RELAY_AUGMENT_SILVER", "Silver");
	case RelayPerkQuality::Gold: return theApp->GetString("RELAY_AUGMENT_GOLD", "Gold");
	case RelayPerkQuality::Prismatic: return theApp->GetString("RELAY_AUGMENT_PRISMATIC", "Prismatic");
	default: return {};
	}
}

std::string RelayPerkDescription(LawnApp* theApp, const RelayPerkDefinition& thePerk, RelayPerkQuality theQuality)
{
	const auto aText = theApp->GetString(thePerk.descriptionKey, thePerk.description);
	if (!thePerk.IsCommon())
		return aText;
	const int aPercent = thePerk.Percent(theQuality);
	return std::vformat(aText.find("{}") == std::string::npos ? thePerk.description : std::string_view(aText),
		std::make_format_args(aPercent));
}

void DrawRelayAugmentCard(Graphics* g, LawnApp* theApp, const Rect& theRect,
	const RelayPerkDefinition& thePerk, RelayPerkQuality theQuality, bool theHovered, bool theMarked)
{
	DrawRelaySlab(g, theRect, theHovered, theMarked);
	const Color aText(255, 246, 207);
	const Color aQuality = theQuality == RelayPerkQuality::Silver ? Color(211, 225, 237) :
		theQuality == RelayPerkQuality::Gold ? Color(248, 201, 97) : Color(215, 181, 255);
	const int x = theRect.mX, y = theRect.mY, w = theRect.mWidth, h = theRect.mHeight;
	g->SetColor(aQuality);
	g->DrawRect(x + 2, y + 2, w - 5, h - 5);
	if (theQuality == RelayPerkQuality::Prismatic)
	{
		const Color aRainbow[] = {Color(255, 150, 165), Color(255, 219, 136), Color(154, 235, 191),
			Color(146, 207, 255), Color(214, 166, 251)};
		for (int i = 0; i < static_cast<int>(std::size(aRainbow)); ++i)
		{
			const int aStart = x + 3 + (w - 6) * i / static_cast<int>(std::size(aRainbow));
			const int anEnd = x + 3 + (w - 6) * (i + 1) / static_cast<int>(std::size(aRainbow));
			g->SetColor(aRainbow[i]);
			g->FillRect(aStart, y + 3, anEnd - aStart, 3);
			g->FillRect(aStart, y + h - 6, anEnd - aStart, 3);
		}
	}
	PvzpDrawString(g, RelayQualityLabel(theApp, theQuality), x + w / 2, y + 29,
		FONT_BRIANNETOD16, aQuality, DS_ALIGN_CENTER);
	PvzpDrawStringWrapped(g, theApp->GetString(thePerk.nameKey, thePerk.name),
		Rect(x + 16, y + 33, w - 32, 32), FONT_DWARVENTODCRAFT18YELLOW, aText, DS_ALIGN_CENTER_VERTICAL_MIDDLE);
	PvzpDrawStringWrapped(g, RelayPerkDescription(theApp, thePerk, theQuality),
		Rect(x + 17, y + 86, w - 34, 102), FONT_BRIANNETOD16, aText, DS_ALIGN_CENTER);
}

Rect RelayAugmentAvatarRect(int theWidth, int theSeat)
{
	return Rect(theWidth / 2 - 132 + 68 * (theSeat - 1), 449, 60, 43);
}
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
	mImitaterButton->Resize(464, 515, Sexy::IMAGE_IMITATERSEED->mWidth, Sexy::IMAGE_IMITATERSEED->mHeight);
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
		const int aMenuWidth = GetStoneButtonWidth(158, aMenuLabel);
		mMenuButton->SetLabel(aMenuLabel);
		mMenuButton->Resize(mApp->mWidth - 2 - aMenuWidth, -10, aMenuWidth, 46);
		InitRelayOpening();
	}
	else if (mApp->IsAdventureMode() && !mApp->IsFirstTimeAdventureMode())
		CrazyDavePickSeeds();
	UpdateImitaterButton();
}

void SeedChooserScreen::InitRelayOpening()
{
	mRelayOwnedSeeds.assign(std::begin(RelayStarterSeeds), std::end(RelayStarterSeeds));

	for (int i = SEED_PEASHOOTER; i < RoomSeedPoolSize; ++i)
	{
		const auto aSeed = static_cast<SeedType>(i);
		if (std::find(mRelayOwnedSeeds.begin(), mRelayOwnedSeeds.end(), aSeed) == mRelayOwnedSeeds.end())
			mRelayPlantPool.push_back(aSeed);
	}
	RollRelayOptions(mRelayPlantPool, mRelayPlantOptions);
	if (mRelayPlantPool.empty())
		mRelayOpeningStage = RelayOpeningStage::Perk;
}

const RelayClient::AugmentDraft* SeedChooserScreen::RelayAugmentFor(int theSeat) const
{
	const auto& aRoom = mApp->mRelay->GetRoom();
	const auto aMember = std::ranges::find(aRoom.members, theSeat, &RelayClient::RoomMember::seat);
	if (aMember == aRoom.members.end())
		return nullptr;
	const auto aDraft = std::ranges::find(aRoom.augments, aMember->id, &RelayClient::AugmentDraft::member);
	return aDraft == aRoom.augments.end() ? nullptr : &*aDraft;
}

const RelayPerkDefinition* SeedChooserScreen::RollRelayAugment(int theReplaceIndex) const
{
	bool aCommonShown = false;
	for (int i = 0; i < static_cast<int>(mRelayPerkOptions.size()); ++i)
		if (i != theReplaceIndex && mRelayPerkOptions[i] && mRelayPerkOptions[i]->IsCommon())
			aCommonShown = true;
	std::vector<const RelayPerkDefinition*> aCommon, aNative;
	for (const auto* aPerk : mRelayPerkPool)
	{
		if (std::ranges::find(mRelayPerkOptions, aPerk) != mRelayPerkOptions.end())
			continue;
		(aPerk->IsCommon() ? aCommon : aNative).push_back(aPerk);
	}
	if (!aCommonShown && !aCommon.empty() && Rand(100) < 5)
		return aCommon[Rand(static_cast<int>(aCommon.size()))];
	return aNative.empty() ? nullptr : aNative[Rand(static_cast<int>(aNative.size()))];
}

void SeedChooserScreen::RollRelayAugmentReplacements()
{
	for (int i = 0; i < RelayOpeningOptionCount(); ++i)
		mRelayPerkReplacements[i] = RollRelayAugment(i);
}

void SeedChooserScreen::BeginRelayAugment()
{
	const auto& aRoom = mApp->mRelay->GetRoom();
	const auto* aDraft = RelayAugmentFor(aRoom.self);
	if (!aDraft)
		return;
	mRelayPerkQuality = aDraft->quality;
	for (const auto& aPerk : GetRelayPerkDefinitions())
		if ((aPerk.IsCommon() || aPerk.quality == mRelayPerkQuality) &&
			mApp->GetRelayPerks().CanOffer(aPerk, mRelayOwnedSeeds, mApp))
			mRelayPerkPool.push_back(&aPerk);
	int aCount = 0;
	for (size_t i = 0; i < mRelayPerkOptions.size(); ++i)
		if (const auto* aPerk = RollRelayAugment(-1))
			mRelayPerkOptions[aCount++] = aPerk;
	if (aCount == 0)
	{
		FinishRelayAugment(RelayClient::AugmentStatus::Empty);
		return;
	}
	RollRelayAugmentReplacements();
	QueueRelayAugment(RelayClient::AugmentStatus::Choosing);
}

void SeedChooserScreen::QueueRelayAugment(RelayClient::AugmentStatus theStatus)
{
	const auto& aRoom = mApp->mRelay->GetRoom();
	std::string aCommand = std::format("AUGMENT {} 1 {} {} {} {} {}", aRoom.match,
		static_cast<int>(mRelayPerkQuality), ++mRelayDraftRevision, mRelayPerkRefreshes, static_cast<int>(theStatus),
		mRelaySelectedPerk ? mRelaySelectedPerk->id : "-");
	for (const auto* aPerk : mRelayPerkOptions)
		if (aPerk)
			aCommand += std::format(" {}", aPerk->id);
	mRelayDraftPending.emplace_back(mRelayDraftRevision, std::move(aCommand));
}

void SeedChooserScreen::SyncRelayAugment()
{
	const auto& aRoom = mApp->mRelay->GetRoom();
	const auto* aDraft = RelayAugmentFor(aRoom.self);
	if (aRoom.phase != 'C' || !aDraft || !mApp->mRelay->IsRoomConnected())
		return;
	while (!mRelayDraftPending.empty() && mRelayDraftPending.front().first <= aDraft->revision)
	{
		mRelayDraftPending.pop_front();
		mRelayDraftSendAt = 0;
	}
	const auto aNow = SDL_GetTicks();
	if (aNow < mRelayDraftSendAt)
		return;
	if (!mRelayDraftPending.empty())
		mApp->mRelay->SendRoomCommand(mRelayDraftPending.front().second);
	else if (mApp->IsRelayReady() && !aDraft->picked)
		mApp->mRelay->SendRoomCommand(std::format("PICK {}", aRoom.match));
	else
		return;
	mRelayDraftSendAt = aNow + 250;
}

void SeedChooserScreen::FinishRelayAugment(RelayClient::AugmentStatus theStatus)
{
	QueueRelayAugment(theStatus);
	if (mRelaySelectedPerk)
		mApp->AddRelayPerk(*mRelaySelectedPerk, mRelayPerkQuality);
	mBoard->ApplyRelayOpeningResources();
	mRelayRefreshSaveFailed = false;
	BeginRelayLoadout();
}

void SeedChooserScreen::AddRelayOpeningPlant(SeedType theSeed)
{
	mRelayOwnedSeeds.push_back(theSeed);
	std::erase(mRelayPlantPool, theSeed);
	if (mRelayOwnedSeeds.size() - std::size(RelayStarterSeeds) >= RelayOpeningPlantPicks)
	{
		mRelayOpeningStage = RelayOpeningStage::Perk;
		mRelayRefreshSaveFailed = false;
		BeginRelayAugment();
		return;
	}
	RollRelayOptions(mRelayPlantPool, mRelayPlantOptions);
	mRelayRefreshSaveFailed = false;
	mRelayOpeningStage = RelayOpeningStage::Plant;
}

void SeedChooserScreen::BeginRelayLoadout()
{
	SeedBank& aBank = *mBoard->mSeedBank;
	if (!HasSeedForChooser(SEED_IMITATER) && mRelayOwnedSeeds.size() <= static_cast<size_t>(aBank.mNumPackets))
	{
		for (size_t i = 0; i < mRelayOwnedSeeds.size(); ++i)
			aBank.mSeedPackets[i].SetPacketType(mRelayOwnedSeeds[i], SEED_NONE);
		ShowRelayReady();
		return;
	}

	mRelayOpeningStage = RelayOpeningStage::Equip;
	mStartButton->SetLabel(mApp->GetString("RELAY_MATCH_PICK_CONFIRM", "Confirm"));
	UpdateImitaterButton();
}

bool SeedChooserScreen::CanConfirmRelayLoadout() const
{
	if (mRelayOpeningStage != RelayOpeningStage::Equip || mSeedsInFlight != 0)
		return false;

	int aRequiredSeeds = static_cast<int>(mRelayOwnedSeeds.size());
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

bool SeedChooserScreen::IsRelayDraft() const
{
	return mApp->IsRelayRoomMatch() && mRelayOpeningStage != RelayOpeningStage::Equip && mRelayOpeningStage != RelayOpeningStage::Ready;
}

bool SeedChooserScreen::HasSeedForChooser(SeedType theSeedType) const
{
	if (mApp->IsRelayRoomMatch())
		return std::find(mRelayOwnedSeeds.begin(), mRelayOwnedSeeds.end(), theSeedType) != mRelayOwnedSeeds.end();
	return mApp->HasSeedType(theSeedType);
}

std::string SeedChooserScreen::GetRelayOpeningStatus() const
{
	if (mApp->IsLeavingRelayRoom())
		return mApp->GetString("RELAY_MATCH_ENDING", "Leaving the room...");
	if (!mApp->mRelay->IsRoomConnected())
		return mApp->GetString("RELAY_MATCH_PICK_RECONNECT", "Reconnecting to the room...");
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
		mApp->mRelay->IsRoomConnected() && mApp->GetDialogCount() == 0 &&
		(mRelayOpeningStage != RelayOpeningStage::Perk || mRelayPerkQuality != RelayPerkQuality::None);
}

int SeedChooserScreen::RelayOpeningOptionCount() const
{
	if (mRelayOpeningStage == RelayOpeningStage::Perk)
		return static_cast<int>(std::ranges::count_if(mRelayPerkOptions, [](const auto* aPerk) { return aPerk != nullptr; }));
	if (mRelayOpeningStage == RelayOpeningStage::Plant)
		return static_cast<int>(std::min(mRelayPlantPool.size(), mRelayPlantOptions.size()));
	return 0;
}

int SeedChooserScreen::RelayOpeningHitTest(int x, int y) const
{
	const int aCount = RelayOpeningOptionCount();
	for (int i = 0; i < aCount; ++i)
	{
		if (RelayDraftCardRect(mWidth, aCount, i).Contains(x, y))
			return i;
		if (HasRelayOpeningRefresh() && RelayRefreshButtonRect(mWidth, aCount, i).Contains(x, y))
			return RelayOpeningRefreshFirst + i;
	}
	return mRelayOpeningStage != RelayOpeningStage::Plant && RelayOpeningFooterRect(mWidth).Contains(x, y)
		? RelayOpeningFooter : -1;
}

bool SeedChooserScreen::HasRelayOpeningRefresh() const
{
	return mRelayOpeningStage == RelayOpeningStage::Perk || mRelayOpeningStage == RelayOpeningStage::Plant;
}

bool SeedChooserScreen::HasRelayOpeningReplacement(int theIndex) const
{
	if (mRelayOpeningStage == RelayOpeningStage::Perk)
		return theIndex >= 0 ? mRelayPerkReplacements[theIndex] != nullptr :
			std::ranges::any_of(mRelayPerkReplacements, [](const auto* aPerk) { return aPerk != nullptr; });
	return mRelayOpeningStage == RelayOpeningStage::Plant && mRelayPlantPool.size() > mRelayPlantOptions.size();
}

int SeedChooserScreen::GetRelayOpeningRefreshCost() const
{
	if (mRelayOpeningStage == RelayOpeningStage::Perk)
		return RelayAugmentRefreshCosts[std::min<uint64_t>(mRelayPerkRefreshes, std::size(RelayAugmentRefreshCosts) - 1)];
	return RelayRefreshCosts[mRelayRefreshCount];
}

void SeedChooserScreen::RefreshRelayOpeningOption(int theIndex)
{
	if (!CanChooseRelayOpeningOption() || theIndex < 0 || theIndex >= RelayOpeningOptionCount() || !HasRelayOpeningReplacement(theIndex))
		return;
	const int aCost = GetRelayOpeningRefreshCost();
	if (mApp->GetCoinBalance() < aCost)
		return;
	const bool aPerk = mRelayOpeningStage == RelayOpeningStage::Perk;
	const SeedType aReplacementSeed = aPerk ? SEED_NONE : RollRelayReplacement(mRelayPlantPool, mRelayPlantOptions);
	if (!mApp->TrySpendRelayCoins(aCost))
	{
		mRelayRefreshSaveFailed = true;
		MarkDirty();
		return;
	}
	if (aPerk)
	{
		mRelayPerkOptions[theIndex] = mRelayPerkReplacements[theIndex];
		++mRelayPerkRefreshes;
		RollRelayAugmentReplacements();
		QueueRelayAugment(RelayClient::AugmentStatus::Choosing);
	}
	else
	{
		mRelayPlantOptions[theIndex] = aReplacementSeed;
		mRelayRefreshCount = std::min(mRelayRefreshCount + 1, static_cast<int>(std::size(RelayRefreshCosts)) - 1);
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
	switch (mRelayOpeningStage)
	{
	case RelayOpeningStage::Perk:
		if (mRelayPerkQuality == RelayPerkQuality::None)
			return;
		mRelaySelectedPerk = aFooter ? nullptr : mRelayPerkOptions[theOption];
		FinishRelayAugment(aFooter ? RelayClient::AugmentStatus::Skipped : RelayClient::AugmentStatus::Selected);
		break;
	case RelayOpeningStage::Plant:
		if (aFooter)
			break;
		AddRelayOpeningPlant(mRelayPlantOptions[theOption]);
		break;
	case RelayOpeningStage::Equip:
	case RelayOpeningStage::Ready:
		break;
	}
	MarkDirty();
}

void SeedChooserScreen::DrawRelayOpening(Graphics* g)
{
	const int aCenter = mWidth / 2;
	const Color aText(255, 246, 207);
	const bool aShowRefresh = HasRelayOpeningRefresh();
	const bool aCanChoose = CanChooseRelayOpeningOption();
	const int aBalance = aShowRefresh ? mApp->GetCoinBalance() : 0;
	const int aRefreshCost = GetRelayOpeningRefreshCost();
	const bool aHasReplacement = HasRelayOpeningReplacement();
	const int aHovered = aCanChoose && mApp->mWidgetManager->mMouseIn
		? RelayOpeningHitTest(mLastMouseX - mX, mLastMouseY - mY) : -1;
	std::string aTitle;
	switch (mRelayOpeningStage)
	{
	case RelayOpeningStage::Perk: aTitle = mApp->GetString("RELAY_OPENING_PERK_TITLE", "Choose an Augment"); break;
	case RelayOpeningStage::Plant:
	{
		const auto aPick = mRelayOwnedSeeds.size() - std::size(RelayStarterSeeds) + 1;
		aTitle = std::vformat(mApp->GetString("RELAY_OPENING_PLANT_TITLE", "Choose a plant to add ({}/{})"),
			std::make_format_args(aPick, RelayOpeningPlantPicks));
		break;
	}
	case RelayOpeningStage::Equip:
	case RelayOpeningStage::Ready:
		return;
	}

	const Rect aPanel(aCenter - 354, 103, 708, 466);
	g->SetColor(Color(28, 27, 32, 241));
	g->FillRect(aPanel);
	g->SetColor(Color(143, 139, 121));
	g->DrawRect(aPanel.mX, aPanel.mY, aPanel.mWidth - 1, aPanel.mHeight - 1);
	PvzpDrawString(g, aTitle, aCenter, 139, FONT_DWARVENTODCRAFT18YELLOW, aText, DS_ALIGN_CENTER);

	std::string aRefreshLabel;
	if (aShowRefresh)
	{
		const auto aPrice = mApp->GetMoneyString(aRefreshCost);
		aRefreshLabel = std::vformat(mApp->GetString("RELAY_OPENING_REFRESH_COST", "Refresh {}"), std::make_format_args(aPrice));
	}

	const int aCount = RelayOpeningOptionCount();
	for (int i = 0; i < aCount; ++i)
	{
		const Rect aCard = RelayDraftCardRect(mWidth, aCount, i);
		if (mRelayOpeningStage == RelayOpeningStage::Perk)
		{
			DrawRelayAugmentCard(g, mApp, aCard, *mRelayPerkOptions[i], mRelayPerkQuality,
				aHovered == i, aHovered == i && mRelayPressedOption == i);
		}
		else
		{
			const SeedType aSeed = mRelayPlantOptions[i];
			AwardScreen::DrawPlantRewardCard(g, aCard, aSeed, RelayPlantStarPreview(mApp, aSeed));
			if (aHovered == i)
			{
				g->SetColor(mRelayPressedOption == i ? Color(255, 249, 208) : Color(230, 194, 120));
				g->DrawRect(aCard.mX, aCard.mY, aCard.mWidth - 1, aCard.mHeight - 1);
			}
		}
		if (aShowRefresh)
		{
			const bool aCanRefresh = aCanChoose && HasRelayOpeningReplacement(i) && aBalance >= aRefreshCost;
			const Rect aButton = RelayRefreshButtonRect(mWidth, aCount, i);
			const int anAction = RelayOpeningRefreshFirst + i;
			DrawStoneButton(g, aButton.mX, aButton.mY, aButton.mWidth, aButton.mHeight,
				aCanRefresh && aHovered == anAction && mRelayPressedOption == anAction, aCanRefresh && aHovered == anAction, aRefreshLabel);
			if (!aCanRefresh)
			{
				g->SetColor(Color(28, 27, 32, 130));
				g->FillRect(aButton);
			}
		}
	}
	if (aShowRefresh && aCanChoose)
	{
		std::string aHint;
		if (mRelayRefreshSaveFailed)
			aHint = mApp->GetString("RELAY_OPENING_REFRESH_SAVE_FAILED", "Could not save the coin balance.");
		else if (!aHasReplacement)
			aHint = mApp->GetString("RELAY_OPENING_REFRESH_EXHAUSTED", "All eligible options are shown.");
		else if (aBalance < aRefreshCost)
			aHint = mApp->GetString("RELAY_OPENING_REFRESH_NO_COINS", "Not enough coins to refresh.");
		if (!aHint.empty())
			PvzpDrawString(g, aHint, aCenter, 497, FONT_BRIANNETOD16, aText, DS_ALIGN_CENTER);
	}

	const auto aStatus = GetRelayOpeningStatus();
	const Rect aFooter = RelayOpeningFooterRect(mWidth);
	if (!aStatus.empty())
		PvzpDrawString(g, aStatus, aCenter, aFooter.mY + 29, FONT_DWARVENTODCRAFT15, aText, DS_ALIGN_CENTER);
	else if (mRelayOpeningStage != RelayOpeningStage::Plant)
	{
		DrawStoneButton(g, aFooter.mX, aFooter.mY, aFooter.mWidth, aFooter.mHeight,
			aHovered == RelayOpeningFooter && mRelayPressedOption == RelayOpeningFooter, aHovered == RelayOpeningFooter,
			mApp->GetString("RELAY_OPENING_SKIP", "Skip"));
	}
	if (aShowRefresh)
	{
		Graphics aCoinBank(*g);
		mBoard->DrawUICoinBank(&aCoinBank, true);
	}
	mMenuButton->Draw(g);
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
	for (SeedType aSeedType = SEED_TWINSUNFLOWER; aSeedType < SEED_COBCANNON; aSeedType = (SeedType)(aSeedType + 1))
		if (aSeedType != SEED_SPIKEROCK && mApp->HasSeedType(aSeedType)) return true;
	return false;
}

void SeedChooserScreen::GetSeedPositionInChooser(int theIndex, int& x, int& y)
{
	if (theIndex == SEED_IMITATER)
	{
		x = mImitaterButton->mX;
		y = mImitaterButton->mY;
	}
	else
	{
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
	x = mBoard->mSeedBank->mX - mX + mBoard->GetSeedPacketPositionX(theIndex);
	y = mBoard->mSeedBank->mY - mY + 8;
}

SeedChooserScreen::~SeedChooserScreen() = default;

unsigned int SeedChooserScreen::SeedNotRecommendedToPick(SeedType theSeedType)
{
	uint aRecFlags = mBoard->SeedNotRecommendedForLevel(theSeedType);
	if (TestBit(aRecFlags, NOT_RECOMMENDED_NOCTURNAL) && PickedPlantType(SEED_INSTANT_COFFEE))
		SetBit(aRecFlags, NOT_RECOMMENDED_NOCTURNAL, false);
	return aRecFlags;
}

bool SeedChooserScreen::SeedNotAllowedToPick(SeedType theSeedType)
{
	return mApp->mGameMode == GAMEMODE_CHALLENGE_LAST_STAND && (theSeedType == SEED_SUNFLOWER || theSeedType == SEED_SUNSHROOM ||
		theSeedType == SEED_TWINSUNFLOWER || theSeedType == SEED_SEASHROOM || theSeedType == SEED_PUFFSHROOM);
}

bool SeedChooserScreen::SeedNotAllowedDuringTrial(SeedType theSeedType)
{
	return !mApp->IsRelayRoomMatch() && mApp->IsTrialStageLocked() && (theSeedType == SEED_SQUASH || theSeedType == SEED_THREEPEATER);
}

void SeedChooserScreen::DrawRelayAugmentObserver(Graphics* g)
{
	const auto& aRoom = mApp->mRelay->GetRoom();
	const auto* aSelf = RelayAugmentFor(aRoom.self);
	if (!aSelf || !aSelf->picked)
		return;
	const auto aTarget = std::ranges::find(aRoom.members, mRelayWatchedMember, &RelayClient::RoomMember::id);
	if (aTarget != aRoom.members.end())
	{
		const Rect aPanel(mWidth / 2 - 354, 103, 708, 339);
		g->SetColor(Color(28, 27, 32, 248));
		g->FillRect(aPanel);
		g->SetColor(Color(143, 139, 121));
		g->DrawRect(aPanel.mX, aPanel.mY, aPanel.mWidth - 1, aPanel.mHeight - 1);
		const auto aTitle = std::vformat(mApp->GetString("RELAY_AUGMENT_WATCH", "{}'s Augments"), std::make_format_args(aTarget->name));
		PvzpDrawString(g, aTitle, mWidth / 2, 139, FONT_DWARVENTODCRAFT18YELLOW, Color::White, DS_ALIGN_CENTER);
		const auto* aDraft = RelayAugmentFor(aTarget->seat);
		std::string aStatus;
		if (!aDraft || aDraft->revision == 0)
			aStatus = mApp->GetString("RELAY_AUGMENT_WATCH_WAIT", "Waiting for their augment choices...");
		else if (aDraft->status == RelayClient::AugmentStatus::Skipped || aDraft->status == RelayClient::AugmentStatus::Empty)
			aStatus = mApp->GetString("RELAY_AUGMENT_WATCH_SKIPPED", "Augment skipped.");
		else
		{
			const auto aDefinitions = GetRelayPerkDefinitions();
			if (aDraft->status == RelayClient::AugmentStatus::Selected)
			{
				const auto aSelected = std::ranges::find(aDefinitions, aDraft->selected, &RelayPerkDefinition::id);
				if (aSelected != aDefinitions.end())
					DrawRelayAugmentCard(g, mApp, RelayDraftCardRect(mWidth, 1, 0), *aSelected, aDraft->quality, true, true);
				aStatus = mApp->GetString("RELAY_AUGMENT_WATCH_SELECTED", "Augment selected.");
			}
			else
			{
				const int aCount = static_cast<int>(aDraft->candidates.size());
				for (int i = 0; i < aCount; ++i)
				{
					const auto aPerk = std::ranges::find(aDefinitions, aDraft->candidates[i], &RelayPerkDefinition::id);
					if (aPerk != aDefinitions.end())
						DrawRelayAugmentCard(g, mApp, RelayDraftCardRect(mWidth, aCount, i), *aPerk, aDraft->quality, false, false);
				}
			}
		}
		if (!aStatus.empty())
			PvzpDrawString(g, aStatus, mWidth / 2, 431, FONT_BRIANNETOD16, Color::White, DS_ALIGN_CENTER);
		const Rect aBack = RelayOpeningFooterRect(mWidth);
		const bool aHover = aBack.Contains(mLastMouseX - mX, mLastMouseY - mY);
		DrawStoneButton(g, aBack.mX, aBack.mY, aBack.mWidth, aBack.mHeight, false, aHover,
			mApp->GetString("RELAY_AUGMENT_WATCH_BACK", "Return to My Setup"));
	}

	for (const auto& aMember : aRoom.members)
	{
		if (aMember.seat == aRoom.self)
			continue;
		const Rect aFrame = RelayAugmentAvatarRect(mWidth, aMember.seat);
		g->SetColor(Color(29, 27, 31, 235));
		g->FillRect(aFrame);
		mApp->mReanimatorCache->DrawRelayAvatar(g, Rect(aFrame.mX + 10, aFrame.mY + 3, 40, 36), aMember.avatar);
		g->SetColor(aMember.id == mRelayWatchedMember ? Color(248, 201, 97) : Color(143, 139, 121));
		g->DrawRect(aFrame.mX, aFrame.mY, aFrame.mWidth - 1, aFrame.mHeight - 1);
	}
}

bool SeedChooserScreen::HandleRelayAugmentObserver(int x, int y)
{
	if (!mApp->IsRelayRoomMatch() || mRelayOpeningStage != RelayOpeningStage::Ready || mApp->GetDialogCount() != 0)
		return false;
	const auto& aRoom = mApp->mRelay->GetRoom();
	const auto* aSelf = RelayAugmentFor(aRoom.self);
	if (!aSelf || !aSelf->picked)
		return false;
	for (const auto& aMember : aRoom.members)
	{
		if (aMember.seat != aRoom.self && RelayAugmentAvatarRect(mWidth, aMember.seat).Contains(x, y))
		{
			mRelayWatchedMember = aMember.id;
			MarkDirty();
			return true;
		}
	}
	if (mRelayWatchedMember && RelayOpeningFooterRect(mWidth).Contains(x, y))
	{
		mRelayWatchedMember = 0;
		MarkDirty();
		return true;
	}
	return mRelayWatchedMember != 0 && !mMenuButton->IsMouseOver();
}

void SeedChooserScreen::Draw(Graphics* g)
{
	if (mApp->GetDialog(DIALOG_STORE) || mApp->GetDialog(DIALOG_ALMANAC))
		return;
	if (IsRelayDraft())
	{
		DrawRelayOpening(g);
		return;
	}
	if (mApp->IsRelayRoomMatch() && mRelayOpeningStage == RelayOpeningStage::Ready)
	{
		if (!mRelayWatchedMember && mRelaySelectedPerk)
		{
			const auto& aPerk = *mRelaySelectedPerk;
			PvzpDrawString(g, RelayPerkDescription(mApp, aPerk, mRelayPerkQuality), mWidth / 2, 501, FONT_BRIANNETOD16, Color::White, DS_ALIGN_CENTER);
		}
		if (!mRelayWatchedMember)
		{
			const auto aStatus = GetRelayOpeningStatus();
			if (aStatus.empty())
				mStartButton->Draw(g);
			else
				PvzpDrawString(g, aStatus, mWidth / 2, mStartButton->mY + 29, FONT_DWARVENTODCRAFT15, Color::White, DS_ALIGN_CENTER);
		}
		DrawRelayAugmentObserver(g);
		mMenuButton->Draw(g);
		return;
	}

	g->SetLinearBlend(true);
	if (!mBoard->ChooseSeedsOnCurrentLevel() || (mBoard->mCutScene && mBoard->mCutScene->IsBeforePreloading()))
		return;

	g->DrawImage(Sexy::IMAGE_SEEDCHOOSER_BACKGROUND, 0, 87);
	if (HasSeedForChooser(SEED_IMITATER))
	{
		g->DrawImage(Sexy::IMAGE_SEEDCHOOSER_IMITATERADDON, 459, 503);
	}
	// the localization key name is wrong
	PvzpDrawString(g, "[CHOOSE_YOUR_PLANTS]", 229, 110, Sexy::FONT_DWARVENTODCRAFT18YELLOW, Color::White, DS_ALIGN_CENTER);

	int aNumSeeds = Has7Rows() ? 48 : 40;
	for (SeedType aSeedShadow = SEED_PEASHOOTER; aSeedShadow < aNumSeeds; aSeedShadow = (SeedType)(aSeedShadow + 1))
	{
		int x, y;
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
			}
		}
		else
		{
			g->DrawImage(Sexy::IMAGE_SEEDPACKETSILHOUETTE, x, y);
		}
	}

	int aNumSeedsInBank = mBoard->mSeedBank->mNumPackets;
	for (int anIndex = 0; anIndex < aNumSeedsInBank; anIndex++)
	{
		if (FindSeedInBank(anIndex) == SEED_NONE)
		{
			int x, y;
			GetSeedPositionInBank(anIndex, x, y);
			g->DrawImage(Sexy::IMAGE_SEEDPACKETSILHOUETTE, x, y);
		}
	}

	for (SeedType aSeedType = SEED_PEASHOOTER; aSeedType < NUM_SEEDS_IN_CHOOSER; aSeedType = (SeedType)(aSeedType + 1))
	{
		ChosenSeed& aChosenSeed = mChosenSeeds[aSeedType];
		ChosenSeedState aSeedState = aChosenSeed.mSeedState;
		if (HasSeedForChooser(aSeedType) && aSeedState != SEED_FLYING_TO_BANK && aSeedState != SEED_FLYING_TO_CHOOSER &&
			aSeedState != SEED_PACKET_HIDDEN && (aSeedState == SEED_IN_CHOOSER || mBoard->mCutScene->mSeedChoosing))
		{
			bool aGrayed = false;
			if (((SeedNotRecommendedToPick(aSeedType) || SeedNotAllowedToPick(aSeedType)) && aSeedState == SEED_IN_CHOOSER) ||
				SeedNotAllowedDuringTrial(aSeedType))
				aGrayed = true;

			int aPosX = aChosenSeed.mX;
			int aPosY = aChosenSeed.mY;
			if (aSeedState == SEED_IN_BANK)
			{
				aPosX -= mX;
				aPosY -= mY;
			}
			DrawSeedPacket(g, aPosX, aPosY, aChosenSeed.mSeedType, aChosenSeed.mImitaterType, 0, aGrayed ? 115 : 255, true, false);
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

	mStartButton->Draw(g);
	mRandomButton->Draw(g);
	mViewLawnButton->Draw(g);
	mAlmanacButton->Draw(g);
	mStoreButton->Draw(g);
	Graphics aBoardFrameG = Graphics(*g);
	aBoardFrameG.mTransX -= mX;
	aBoardFrameG.mTransY -= mY;
	mMenuButton->Draw(&aBoardFrameG);
	mToolTip->Draw(g);
	if (mApp->IsRelayRoomMatch())
		PvzpDrawString(g, GetRelayOpeningStatus(), 400, 570, FONT_DWARVENTODCRAFT15, Color::White, DS_ALIGN_LEFT);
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
	if (mApp->IsRelayRoomMatch() && (mRelayOpeningStage == RelayOpeningStage::Ready || !CanChooseRelayOpeningOption()))
	{
		const bool aOverButton = !mApp->IsLeavingRelayRoom() && (mMenuButton->IsMouseOver() ||
			(CanChooseRelayOpeningOption() && mStartButton->IsMouseOver()));
		mApp->SetCursor(aOverButton ? CURSOR_HAND : CURSOR_POINTER);
		return;
	}
	SeedType aMouseSeedType = SeedHitTest(mLastMouseX, mLastMouseY);
	if (aMouseSeedType != SEED_NONE)
	{
		ChosenSeed& aMouseChosenSeed = mChosenSeeds[aMouseSeedType];
		if (aMouseChosenSeed.mSeedState == SEED_IN_BANK && aMouseChosenSeed.mCrazyDavePicked)
			aMouseSeedType = SEED_NONE;
	}

	if (mMouseVisible && mChooseState != CHOOSE_VIEW_LAWN && ((aMouseSeedType != SEED_NONE && !SeedNotAllowedToPick(aMouseSeedType)) ||
		mRandomButton->IsMouseOver() || mViewLawnButton->IsMouseOver() || mAlmanacButton->IsMouseOver() || mImitaterButton->IsMouseOver() ||
		mStoreButton->IsMouseOver() || mMenuButton->IsMouseOver() || mStartButton->IsMouseOver()))
		mApp->SetCursor(CURSOR_HAND);
	else
		mApp->SetCursor(CURSOR_POINTER);
}

void SeedChooserScreen::Update()
{
	Widget::Update();

	mLastMouseX = mApp->mWidgetManager->mLastMouseX;
	mLastMouseY = mApp->mWidgetManager->mLastMouseY;
	if (mApp->IsRelayRoomMatch())
	{
		if (mRelayOpeningStage == RelayOpeningStage::Perk && mRelayPerkQuality == RelayPerkQuality::None)
			BeginRelayAugment();
		SyncRelayAugment();
		if (mRelayOpeningStage == RelayOpeningStage::Ready)
		{
			const auto& aMembers = mApp->mRelay->GetRoom().members;
			if (mRelayWatchedMember && std::ranges::find(aMembers, mRelayWatchedMember, &RelayClient::RoomMember::id) == aMembers.end())
				mRelayWatchedMember = 0;
			MarkDirty();
		}
	}
	if (IsRelayDraft())
	{
		mMenuButton->Update();
		if (mApp->GetDialogCount() == 0)
		{
			const int anAction = RelayOpeningHitTest(mLastMouseX - mX, mLastMouseY - mY);
			const bool aOverOption = CanChooseRelayOpeningOption() && anAction >= 0 &&
				(anAction < RelayOpeningRefreshFirst || (HasRelayOpeningReplacement(anAction - RelayOpeningRefreshFirst) && mApp->GetCoinBalance() >= GetRelayOpeningRefreshCost()));
			mApp->SetCursor(!mApp->IsLeavingRelayRoom() && (aOverOption || mMenuButton->IsMouseOver()) ? CURSOR_HAND : CURSOR_POINTER);
		}
		MarkDirty();
		return;
	}
	if (mApp->IsRelayRoomMatch())
		EnableStartButton(CanChooseRelayOpeningOption() &&
			((mRelayOpeningStage == RelayOpeningStage::Ready && mRelayDraftPending.empty()) || CanConfirmRelayLoadout()));

	mSeedChooserAge++;
	mToolTip->Update();

	for (SeedType aSeedType = SEED_PEASHOOTER; aSeedType < NUM_SEEDS_IN_CHOOSER; aSeedType = (SeedType)(aSeedType + 1))
	{
		if (HasSeedForChooser(aSeedType))
		{
			ChosenSeed& aChosenSeed = mChosenSeeds[aSeedType];
			if (aChosenSeed.mSeedState == SEED_FLYING_TO_BANK || aChosenSeed.mSeedState == SEED_FLYING_TO_CHOOSER)
			{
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
		if (!CanChooseRelayOpeningOption())
			return;
		if (mRelayOpeningStage == RelayOpeningStage::Ready)
		{
			if (mRelayDraftPending.empty())
				mApp->ConfirmRelayReady();
			return;
		}
		if (!CanConfirmRelayLoadout())
			return;
		SeedBank& aBank = *mBoard->mSeedBank;
		for (int i = 0; i < mSeedsInBank; ++i)
		{
			const ChosenSeed& aSeed = mChosenSeeds[FindSeedInBank(i)];
			aBank.mSeedPackets[i].SetPacketType(aSeed.mSeedType, aSeed.mImitaterType);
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
	if (!PickedPlantType(SEED_SUNFLOWER) && !PickedPlantType(SEED_TWINSUNFLOWER) && !PickedPlantType(SEED_SUNSHROOM) &&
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
	if (mBoard->StageHasPool() && !PickedPlantType(SEED_LILYPAD) && !PickedPlantType(SEED_SEASHROOM) && !PickedPlantType(SEED_TANGLEKELP) && !mBoard->mCutScene->IsSurvivalRepick())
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

	if (!CheckSeedUpgrade(SEED_GATLINGPEA, SEED_REPEATER) ||
		!CheckSeedUpgrade(SEED_WINTERMELON, SEED_MELONPULT) ||
		!CheckSeedUpgrade(SEED_TWINSUNFLOWER, SEED_SUNFLOWER) ||
		!CheckSeedUpgrade(SEED_SPIKEROCK, SEED_SPIKEWEED) ||
		!CheckSeedUpgrade(SEED_COBCANNON, SEED_KERNELPULT) ||
		!CheckSeedUpgrade(SEED_GOLD_MAGNET, SEED_MAGNETSHROOM) ||
		!CheckSeedUpgrade(SEED_GLOOMSHROOM, SEED_FUMESHROOM) ||
		!CheckSeedUpgrade(SEED_CATTAIL, SEED_LILYPAD))
		return;

	CloseSeedChooser();
}

void SeedChooserScreen::PickRandomSeeds()
{
	for (int anIndex = mSeedsInBank; anIndex < mBoard->mSeedBank->mNumPackets; anIndex++)
	{
		SeedType aSeedType;
		do aSeedType = (SeedType)Rand(mApp->GetSeedsAvailable());
		while (!mApp->HasSeedType(aSeedType) || aSeedType == SEED_IMITATER || mChosenSeeds[aSeedType].mSeedState != SEED_IN_CHOOSER);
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
		else mApp->mMusic->MakeSureMusicIsPlaying(MUSIC_TUNE_CHOOSE_YOUR_SEEDS);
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
	else if (mApp->IsRelayRoomMatch() || mApp->GetSeedsAvailable() >= mBoard->mSeedBank->mNumPackets)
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
			if (Rect(aChosenSeed.mX, aChosenSeed.mY, SEED_PACKET_WIDTH, SEED_PACKET_HEIGHT).Contains(x, y)) return aSeedType;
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
	for (int anIndex = theChosenSeed.mSeedIndexInBank + 1; anIndex < mBoard->mSeedBank->mNumPackets; anIndex++)
	{
		SeedType aSeedType = FindSeedInBank(anIndex);
		if (aSeedType != SEED_NONE)
		{
			ChosenSeed& aChosenSeed = mChosenSeeds[aSeedType];
			aChosenSeed.mTimeStartMotion = mSeedChooserAge;
			aChosenSeed.mTimeEndMotion = mSeedChooserAge + 15;
			aChosenSeed.mStartX = aChosenSeed.mX;
			aChosenSeed.mStartY = aChosenSeed.mY;
			GetSeedPositionInBank(anIndex - 1, aChosenSeed.mEndX, aChosenSeed.mEndY);
			aChosenSeed.mSeedState = SEED_FLYING_TO_BANK;
			aChosenSeed.mSeedIndexInBank = anIndex - 1;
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

void SeedChooserScreen::ClickedSeedInChooser(ChosenSeed& theChosenSeed)
{
	if (mSeedsInBank == mBoard->mSeedBank->mNumPackets)
		return;

	theChosenSeed.mTimeStartMotion = mSeedChooserAge;
	theChosenSeed.mTimeEndMotion = mSeedChooserAge + 25;
	theChosenSeed.mStartX = theChosenSeed.mX;
	theChosenSeed.mStartY = theChosenSeed.mY;
	GetSeedPositionInBank(mSeedsInBank, theChosenSeed.mEndX, theChosenSeed.mEndY);
	theChosenSeed.mSeedState = SEED_FLYING_TO_BANK;
	theChosenSeed.mSeedIndexInBank = mSeedsInBank;
	mSeedsInFlight++;
	mSeedsInBank++;

	RemoveToolTip();
	mApp->PlaySample(Sexy::SOUND_TAP);
	if (mSeedsInBank == mBoard->mSeedBank->mNumPackets)
		EnableStartButton(true);
}

void SeedChooserScreen::ShowToolTip()
{
	if ((mApp->IsRelayRoomMatch() && (mRelayOpeningStage == RelayOpeningStage::Ready || !CanChooseRelayOpeningOption())) ||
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
			SeedType aSeedType = SeedHitTest(mLastMouseX, mLastMouseY);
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

void SeedChooserScreen::MouseUp(int x, int y, int theClickCount)
{
	if (theClickCount == 1 && HandleRelayAugmentObserver(x, y))
		return;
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
	if (!HasSeedForChooser(SEED_IMITATER))
	{
		mImitaterButton->mBtnNoDraw = true;
		mImitaterButton->mDisabled = true;
	}
	else
	{
		mImitaterButton->mBtnNoDraw = false;
		mImitaterButton->mDisabled = mChosenSeeds[SEED_IMITATER].mSeedState != SEED_PACKET_HIDDEN;
	}
}

void SeedChooserScreen::MouseDown(int x, int y, int theClickCount)
{
	Widget::MouseDown(x, y, theClickCount);
	if (IsRelayDraft())
	{
		mRelayPressedOption = theClickCount == 1 && CanChooseRelayOpeningOption() ? RelayOpeningHitTest(x, y) : -1;
		return;
	}
	if (mApp->IsRelayRoomMatch() && !mMenuButton->IsMouseOver() &&
		(!CanChooseRelayOpeningOption() || (mRelayOpeningStage == RelayOpeningStage::Ready && !mStartButton->IsMouseOver())))
		return;

	if (mSeedsInFlight > 0)
	{
		for (int i = 0; i < NUM_SEEDS_IN_CHOOSER; i++)
		{
			LandFlyingSeed(mChosenSeeds[i]);
		}
	}

	if (mChooseState == CHOOSE_VIEW_LAWN)
	{
		CancelLawnView();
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
	else if (mImitaterButton->IsMouseOver())
	{
		if (mSeedsInBank != mBoard->mSeedBank->mNumPackets)
		{
			mApp->PlaySample(Sexy::SOUND_TAP);
			ImitaterDialog* aDialog = new ImitaterDialog();
			mApp->AddDialog(aDialog->mId, aDialog);
			aDialog->Resize((mWidth - aDialog->mWidth) / 2, (mHeight - aDialog->mHeight) / 2, aDialog->mWidth, aDialog->mHeight);
			mApp->mWidgetManager->SetFocus(aDialog);
		}
	}
	else
	{
		if (!mBoard->mSeedBank->ContainsPoint(x, y) && !mAlmanacButton->IsMouseOver() && !mStoreButton->IsMouseOver() && mApp->CanShowAlmanac())
		{
			Zombie* aZombie = mBoard->ZombieHitTest(x - mBoard->mX, y - mBoard->mY);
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
		if (theKey == KEYCODE_ESCAPE && mRelayWatchedMember)
		{
			mRelayWatchedMember = 0;
			MarkDirty();
		}
		else if (theKey == KEYCODE_ESCAPE)
			ButtonDepress(SeedChooserScreen::SeedChooserScreen_Menu);
		else if (!IsRelayDraft())
		{
			if (theKey == KEYCODE_RETURN)
				ButtonDepress(SeedChooserScreen::SeedChooserScreen_Start);
		}
		else if (theKey == KEYCODE_RETURN)
			ChooseRelayOpeningOption(RelayOpeningFooter);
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
	if (!theIsRepeat || !mApp->IsRelayRoomMatch())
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
