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
#include "../LawnCommon.h"
#include "GameButton.h"
#include "graphics/Graphics.h"
#include "StoreScreen.h"
#include "ZombatarWidget.h"
#include "../ZenGarden.h"
#include "GameSelector.h"
#include "RelaySlateUi.h"
#include "../System/BattleHud.h"
#ifdef PVZ_RELAY_ONLINE
#include "../System/RelayOnline.h"
#endif
#include <SDL3/SDL.h>
#include <SDL3/SDL_filesystem.h>
#include "graphics/GLImage.h"
#include "misc/SexyMatrix.h"
#include "../../LawnApp.h"
#include "AlmanacDialog.h"
#include "../../Resources.h"
#include "../System/Music.h"
#include "../ToolTipWidget.h"
#include "../System/SaveGame.h"
#include "../System/RelayHexWarehouseStore.h"
#include "../../GameConstants.h"
#include "../System/PlayerInfo.h"
#include "../System/ProfileMgr.h"
#include "../System/TypingCheck.h"
#include "../../PvzpLib/PvzpFoley.h"
#include "../../PvzpLib/PvzpDebug.h"
#include "graphics/Font.h"
#include "../../PvzpLib/Reanimator.h"
#include "../../PvzpLib/PvzpParticle.h"
#include "widget/Dialog.h"
#include "widget/WidgetManager.h"
#include <algorithm>
#include <cmath>
#include <format>
#include <utility>

static float gFlowerCenter[3][2] = { { 765.0f, 483.0f }, { 663.0f, 455.0f }, { 701.0f, 439.0f } };
static const Rect AugmentTestEntry(170, 536, 222, 43);

static int VersionLabelX(const std::string& theVersion)
{
	return BOARD_WIDTH - 12 - Sexy::FONT_BRIANNETOD16->StringWidth(theVersion);
}

static Rect UpdateEntryRect(const std::string& theLabel, const std::string& theVersion)
{
	const int aWidth = GetStoneButtonWidth(148, theLabel);
	const int aHeight = Sexy::IMAGE_BUTTON_LEFT->mHeight;
	return Rect(VersionLabelX(theVersion) - 12 - aWidth, BOARD_HEIGHT - aHeight, aWidth, aHeight);
}

void GameSelectorOverlay::Draw(Graphics* g)
{
	mParent->DrawOverlay(g);
}

GameSelectorOverlay::GameSelectorOverlay(GameSelector* theGameSelector)
{
	mParent = theGameSelector;
	mMouseVisible = false;
	mHasAlpha = true;
}

GameSelector::GameSelector(LawnApp* theApp)
{
	mLoadedResourceNames.push_back("DelayLoad_Zombatar");
	mLoadedResourceNames.push_back("DelayLoad_Almanac");

	for (std::string& resource : mLoadedResourceNames)
		PvzpLoadResources(resource.c_str());

	mApp = theApp;
	mLevel = 1;
	mLoading = false;
	mHasTrophy = false;
	mToolTip = std::make_unique<ToolTipWidget>();

	mAdventureButton = MakeNewButton(
		GameSelector::GameSelector_Adventure,
		this,
		"",
		nullptr,
		Sexy::IMAGE_REANIM_SELECTORSCREEN_ADVENTURE_BUTTON,
		Sexy::IMAGE_REANIM_SELECTORSCREEN_ADVENTURE_HIGHLIGHT,
		Sexy::IMAGE_REANIM_SELECTORSCREEN_ADVENTURE_HIGHLIGHT
	).release();

	mAdventureButton->Resize(0, 0, Sexy::IMAGE_REANIM_SELECTORSCREEN_ADVENTURE_BUTTON->mWidth, 125);
	mAdventureButton->mClip = false;
	mAdventureButton->mBtnNoDraw = true;
	mAdventureButton->mMouseVisible = false;
	mAdventureButton->mPolygonShape[0] = SexyVector2(7.0f, 1.0f);
	mAdventureButton->mPolygonShape[1] = SexyVector2(328.0f, 30.0f);
	mAdventureButton->mPolygonShape[2] = SexyVector2(314.0f, 125.0f);
	mAdventureButton->mPolygonShape[3] = SexyVector2(1.0f, 78.0f);
	mAdventureButton->mUsePolygonShape = true;

	mMinigameButton = MakeNewButton(
		GameSelector::GameSelector_Minigame,
		this,
		"",
		nullptr,
		Sexy::IMAGE_REANIM_SELECTORSCREEN_SURVIVAL_BUTTON,
		Sexy::IMAGE_REANIM_SELECTORSCREEN_SURVIVAL_HIGHLIGHT,
		Sexy::IMAGE_REANIM_SELECTORSCREEN_SURVIVAL_HIGHLIGHT
	).release();
	mMinigameButton->Resize(0, 0, Sexy::IMAGE_REANIM_SELECTORSCREEN_SURVIVAL_BUTTON->mWidth, 130);
	mMinigameButton->mClip = false;
	mMinigameButton->mBtnNoDraw = true;
	mMinigameButton->mMouseVisible = false;
	mMinigameButton->mPolygonShape[0] = SexyVector2(4.0f, 2.0f);
	mMinigameButton->mPolygonShape[1] = SexyVector2(312.0f, 51.0f);
	mMinigameButton->mPolygonShape[2] = SexyVector2(296.0f, 130.0f);
	mMinigameButton->mPolygonShape[3] = SexyVector2(7.0f, 77.0f);
	mMinigameButton->mUsePolygonShape = true;

	mPuzzleButton = MakeNewButton(
		GameSelector::GameSelector_Puzzle,
		this,
		"",
		nullptr,
		Sexy::IMAGE_REANIM_SELECTORSCREEN_CHALLENGES_BUTTON,
		Sexy::IMAGE_REANIM_SELECTORSCREEN_CHALLENGES_HIGHLIGHT,
		Sexy::IMAGE_REANIM_SELECTORSCREEN_CHALLENGES_HIGHLIGHT
	).release();
	mPuzzleButton->Resize(0, 0, Sexy::IMAGE_REANIM_SELECTORSCREEN_CHALLENGES_BUTTON->mWidth, 121);
	mPuzzleButton->mClip = false;
	mPuzzleButton->mBtnNoDraw = true;
	mPuzzleButton->mMouseVisible = false;
	mPuzzleButton->mPolygonShape[0] = SexyVector2(2.0f, 0.0f);
	mPuzzleButton->mPolygonShape[1] = SexyVector2(281.0f, 55.0f);
	mPuzzleButton->mPolygonShape[2] = SexyVector2(268.0f, 121.0f);
	mPuzzleButton->mPolygonShape[3] = SexyVector2(3.0f, 60.0f);
	mPuzzleButton->mUsePolygonShape = true;

	mSurvivalButton = MakeNewButton(
		GameSelector::GameSelector_Survival,
		this,
		"",
		nullptr,
		Sexy::IMAGE_REANIM_SELECTORSCREEN_VASEBREAKER_BUTTON,
		Sexy::IMAGE_REANIM_SELECTORSCREEN_VASEBREAKER_HIGHLIGHT,
		Sexy::IMAGE_REANIM_SELECTORSCREEN_VASEBREAKER_HIGHLIGHT
	).release();
	mSurvivalButton->Resize(0, 0, Sexy::IMAGE_REANIM_SELECTORSCREEN_VASEBREAKER_BUTTON->mWidth, 124);
	mSurvivalButton->mClip = false;
	mSurvivalButton->mBtnNoDraw = true;
	mSurvivalButton->mMouseVisible = false;
	mSurvivalButton->mPolygonShape[0] = SexyVector2(7.0f, 1.0f);
	mSurvivalButton->mPolygonShape[1] = SexyVector2(267.0f, 62.0f);
	mSurvivalButton->mPolygonShape[2] = SexyVector2(257.0f, 124.0f);
	mSurvivalButton->mPolygonShape[3] = SexyVector2(7.0f, 57.0f);
	mSurvivalButton->mUsePolygonShape = true;

	mZombatarButton = MakeNewButton(
		GameSelector::GameSelector_Zombatar,
		this,
		"",
		nullptr,
		Sexy::IMAGE_BLANK,
		Sexy::IMAGE_BLANK,
		Sexy::IMAGE_BLANK
	).release();
	mZombatarButton->Resize(0, 0, Sexy::IMAGE_REANIM_SELECTORSCREEN_WOODSIGN3_PRESS->mWidth, Sexy::IMAGE_REANIM_SELECTORSCREEN_WOODSIGN3_PRESS->mHeight);
	mZombatarButton->mClip = false;
	mZombatarButton->mBtnNoDraw = true;
	mZombatarButton->mMouseVisible = false;

	mAchievementsButton = MakeNewButton(
		GameSelector::GameSelector_Achievements,
		this,
		"",
		nullptr,
		Sexy::IMAGE_SELECTORSCREEN_ACHIEVEMENTS_PEDESTAL,
		Sexy::IMAGE_SELECTORSCREEN_ACHIEVEMENTS_PEDESTAL_PRESS,
		Sexy::IMAGE_SELECTORSCREEN_ACHIEVEMENTS_PEDESTAL_PRESS
	).release();
	mAchievementsButton->Resize(20, mApp->mHeight - Sexy::IMAGE_SELECTORSCREEN_ACHIEVEMENTS_PEDESTAL->mHeight - 35, Sexy::IMAGE_SELECTORSCREEN_ACHIEVEMENTS_PEDESTAL->mWidth, Sexy::IMAGE_SELECTORSCREEN_ACHIEVEMENTS_PEDESTAL->mHeight);
	mAchievementsButton->mClip = false;
	mAchievementsButton->mBtnNoDraw = mHasTrophy;
	mAchievementsButton->mMouseVisible = false;

	mZenGardenButton = MakeNewButton(
		GameSelector::GameSelector_ZenGarden,
		this,
		"",
		nullptr,
		Sexy::IMAGE_SELECTORSCREEN_ZENGARDEN,
		Sexy::IMAGE_SELECTORSCREEN_ZENGARDENHIGHLIGHT,
		Sexy::IMAGE_SELECTORSCREEN_ZENGARDENHIGHLIGHT
	).release();
	mZenGardenButton->Resize(0, 0, 130, 130);
	mZenGardenButton->mMouseVisible = false;
	mZenGardenButton->mClip = false;

	mRelayLobbyButton = MakeNewButton(
		GameSelector::GameSelector_RelayLobby,
		this,
		"",
		nullptr,
		Sexy::IMAGE_BLANK,
		Sexy::IMAGE_BLANK,
		Sexy::IMAGE_BLANK
	).release();
	mRelayLobbyButton->Resize(0, 0, 1, 1);
	mRelayLobbyButton->mClip = false;
	mRelayLobbyButton->mBtnNoDraw = true;
	mRelayLobbyButton->mMouseVisible = false;

	mRelayCloudButton = MakeNewButton(
		GameSelector::GameSelector_RelayCloud,
		this,
		"",
		nullptr,
		Sexy::IMAGE_BLANK,
		Sexy::IMAGE_BLANK,
		Sexy::IMAGE_BLANK
	).release();
	mRelayCloudButton->Resize(0, 0, 1, 1);
	mRelayCloudButton->mClip = false;
	mRelayCloudButton->mBtnNoDraw = true;
	mRelayCloudButton->mMouseVisible = false;

	mOptionsButton = MakeNewButton(
		GameSelector::GameSelector_Options,
		this,
		"",
		nullptr,
		Sexy::IMAGE_SELECTORSCREEN_OPTIONS1,
		Sexy::IMAGE_SELECTORSCREEN_OPTIONS2,
		Sexy::IMAGE_SELECTORSCREEN_OPTIONS2
	).release();
	mOptionsButton->Resize(0, 0, Sexy::IMAGE_SELECTORSCREEN_OPTIONS1->mWidth, Sexy::IMAGE_SELECTORSCREEN_OPTIONS1->mHeight + 23);
	mOptionsButton->mClip = false; // fixes drawing issues
	mOptionsButton->mBtnNoDraw = true;
	mOptionsButton->mMouseVisible = false;
	mOptionsButton->mButtonOffsetY = 15;

	mHelpButton = MakeNewButton(
		GameSelector::GameSelector_Help,
		this,
		"",
		nullptr,
		Sexy::IMAGE_SELECTORSCREEN_HELP1,
		Sexy::IMAGE_SELECTORSCREEN_HELP2,
		Sexy::IMAGE_SELECTORSCREEN_HELP2
	).release();
	mHelpButton->Resize(0, 0, Sexy::IMAGE_SELECTORSCREEN_HELP1->mWidth, Sexy::IMAGE_SELECTORSCREEN_HELP1->mHeight + 33);
	mHelpButton->mClip = false; // fixes drawing issues
	mHelpButton->mBtnNoDraw = true;
	mHelpButton->mMouseVisible = false;
	mHelpButton->mButtonOffsetY = 30;

	mQuitButton = MakeNewButton(
		GameSelector::GameSelector_Quit,
		this,
		"",
		nullptr,
		Sexy::IMAGE_SELECTORSCREEN_QUIT1,
		Sexy::IMAGE_SELECTORSCREEN_QUIT2,
		Sexy::IMAGE_SELECTORSCREEN_QUIT2
	).release();
	mQuitButton->Resize(0, 0, Sexy::IMAGE_SELECTORSCREEN_QUIT1->mWidth + 10, Sexy::IMAGE_SELECTORSCREEN_QUIT1->mHeight + 10);
	mQuitButton->mClip = false; // fixes drawing issues
	mQuitButton->mBtnNoDraw = true;
	mQuitButton->mMouseVisible = false;
	mQuitButton->mButtonOffsetX = 5;
	mQuitButton->mButtonOffsetY = 5;

	mChangeUserButton = MakeNewButton(
		GameSelector::GameSelector_ChangeUser,
		this,
		"",
		nullptr,
		Sexy::IMAGE_BLANK,
		Sexy::IMAGE_BLANK,
		Sexy::IMAGE_BLANK
	).release();
	mChangeUserButton->Resize(0, 0, 250, 30);
	mChangeUserButton->mBtnNoDraw = true;
	mChangeUserButton->mMouseVisible = false;

	mOverlayWidget = new GameSelectorOverlay(this);
	mOverlayWidget->Resize(0, 0, BOARD_WIDTH, BOARD_HEIGHT);

	mStoreButton = MakeNewButton(
		GameSelector::GameSelector_Store,
		this,
		"",
		nullptr,
		Sexy::IMAGE_SELECTORSCREEN_STORE,
		Sexy::IMAGE_SELECTORSCREEN_STOREHIGHLIGHT,
		Sexy::IMAGE_SELECTORSCREEN_STOREHIGHLIGHT
	).release();
	mStoreButton->Resize(415, 484, Sexy::IMAGE_SELECTORSCREEN_STORE->mWidth, Sexy::IMAGE_SELECTORSCREEN_STORE->mHeight);
	mStoreButton->mClip = false; // fixes drawing issues
	mStoreButton->mMouseVisible = false;

	mAlmanacButton = MakeNewButton(
		GameSelector::GameSelector_Almanac,
		this,
		"",
		nullptr,
		Sexy::IMAGE_SELECTORSCREEN_ALMANAC,
		Sexy::IMAGE_SELECTORSCREEN_ALMANACHIGHLIGHT,
		Sexy::IMAGE_SELECTORSCREEN_ALMANACHIGHLIGHT
	).release();
	mAlmanacButton->Resize(351, 428, Sexy::IMAGE_SELECTORSCREEN_ALMANAC->mWidth, Sexy::IMAGE_SELECTORSCREEN_ALMANAC->mHeight);
	mAlmanacButton->mClip = false; // fixes drawing issues
	mAlmanacButton->mMouseVisible = false;

	mApp->mMusic->MakeSureMusicIsPlaying(MusicTune::MUSIC_TUNE_TITLE_CRAZY_DAVE_MAIN_THEME);

	mStartingGame = false;
	mStartingGameCounter = 0;
	mMinigamesLocked = false;
	mPuzzleLocked = false;
	mSurvivalLocked = false;
	mUnlockSelectorCheat = false;
	mTrophyParticleID = ParticleSystemID::PARTICLESYSTEMID_NULL;
	mShowStartButton = false;

	if (Reanimation* aSelectorReanim = mApp->AddReanimation(0.5f, 0.5f, 0, ReanimationType::REANIM_SELECTOR_SCREEN))
	{
		aSelectorReanim->PlayReanim("anim_open", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 0, 30.0f);
		aSelectorReanim->AssignRenderGroupToPrefix("flower", RENDER_GROUP_HIDDEN);
		aSelectorReanim->AssignRenderGroupToPrefix("leaf", RENDER_GROUP_HIDDEN);
		aSelectorReanim->AssignRenderGroupToTrack("SelectorScreen_BG", 1);
		mSelectorReanimID = mApp->ReanimationGetID(aSelectorReanim);
		mSelectorState = SelectorAnimState::SELECTOR_OPEN;
		int aFrameStart, aFrameCount;
		aSelectorReanim->GetFramesForLayer("anim_sign", aFrameStart, aFrameCount);
		aSelectorReanim->mFrameBasePose = aFrameStart + aFrameCount - 1;

		for (int i = 0; i < 6; i++)
		{
			Reanimation* aCloudReanim = mApp->AddReanimation(0.5f, 0.5f, 0, ReanimationType::REANIM_SELECTOR_SCREEN);
			if (!aCloudReanim)
				continue;
			std::string aAnimName = std::format("anim_cloud{}", (i > 1 ? i + 2 : i + 1));
			aCloudReanim->PlayReanim(aAnimName.c_str(), ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 0, 0.0f);
			mCloudReanimID[i] = mApp->ReanimationGetID(aCloudReanim);
			mCloudCounter[i] = RandRangeInt(-6000, 2000);
			if (mCloudCounter[i] < 0)
			{
				aCloudReanim->mAnimTime = -mCloudCounter[i] / 6000.0f;
				aCloudReanim->mAnimRate = 0.5f;
				mCloudCounter[i] = 0;
			}
			else
				aCloudReanim->mAnimRate = 0.0f;
		}

		for (int i = 0; i < 3; i++)
		{
			Reanimation* aFlowerReanim = mApp->AddReanimation(0.5f, 0.5f, 0, ReanimationType::REANIM_SELECTOR_SCREEN);
			if (!aFlowerReanim)
				continue;
			std::string aAnimName = std::format("anim_flower{}", i + 1);
			aFlowerReanim->PlayReanim(aAnimName.c_str(), ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 0, 0.0f);
			aFlowerReanim->mAnimRate = 0.0f;
			aFlowerReanim->AttachToAnotherReanimation(aSelectorReanim, "SelectorScreen_BG_Right");
			aFlowerReanim->mIsAttachment = false;
			mFlowerReanimID[i] = mApp->ReanimationGetID(aFlowerReanim);
		}

	}
	if (Reanimation* aLeafReanim = mApp->AddReanimation(0.5f, 0.5f, 0, ReanimationType::REANIM_SELECTOR_SCREEN))
	{
		aLeafReanim->PlayReanim("anim_grass", ReanimLoopType::REANIM_LOOP, 0, 6.0f);
		aLeafReanim->mAnimRate = 0.0f;
		mLeafReanimID = mApp->ReanimationGetID(aLeafReanim);
	}
	mLeafCounter = 50;

	SyncProfile(false);
	mApp->PlaySample(Sexy::SOUND_ROLL_IN);

	mSlideCounter = 0;
	mStartX = 0;
	mStartY = 0;
	mDestX = 0;
	mDestY = 0;
	mZombatarWidget = std::make_unique<ZombatarWidget>(this);
	mAchievementsWidget = std::make_unique<AchievementsWidget>(this->mApp);
	mAchievementsWidget->Move(0, mApp->mHeight);

	// Add as children in z-order (bottom to top).
	AddWidget(mAchievementsButton);
	AddWidget(mZombatarButton);
	AddWidget(mChangeUserButton);
	AddWidget(mSurvivalButton);
	AddWidget(mZenGardenButton);
	AddWidget(mRelayLobbyButton);
	AddWidget(mRelayCloudButton);
	AddWidget(mPuzzleButton);
	AddWidget(mMinigameButton);
	AddWidget(mAdventureButton);
	AddWidget(mOptionsButton);
	AddWidget(mQuitButton);
	AddWidget(mHelpButton);
	AddWidget(mStoreButton);
	AddWidget(mAlmanacButton);
	AddWidget(mOverlayWidget);
}

GameSelector::~GameSelector()
{
	RemoveAllWidgets(true);
}

void GameSelector::SyncButtons()
{
	bool aAlmanacAvailable = mApp->CanShowAlmanac() || mUnlockSelectorCheat;
	bool aStoreOpen = mApp->CanShowStore() || mUnlockSelectorCheat;
	bool aZenGardenOpen = mApp->CanShowZenGarden() || mUnlockSelectorCheat;

	mAlmanacButton->mDisabled = !aAlmanacAvailable;
	mAlmanacButton->mVisible = aAlmanacAvailable;
	mStoreButton->mDisabled = !aStoreOpen;
	mStoreButton->mVisible = aStoreOpen;
	mZombatarButton->mDisabled = false;
	mZombatarButton->mVisible = true;

	Reanimation* aSelectorReanim = mApp->ReanimationTryToGet(mSelectorReanimID);
	if (!aSelectorReanim)
		return;
	// Almanac and Store shadows are drawn anchored to their shifted button coordinates in Draw()
	// so no static ghost shadow remains on the dirt when those items shift horizontally.
	aSelectorReanim->AssignRenderGroupToPrefix("almanac_key_shadow", RENDER_GROUP_HIDDEN);

	mZenGardenButton->mDisabled = !aZenGardenOpen;
	mZenGardenButton->mVisible = aZenGardenOpen;
	mRelayLobbyButton->mVisible = true;
	mRelayCloudButton->mVisible = true;
	mRelayLobbyButton->mDisabled = mStartingGame;
	mRelayCloudButton->mDisabled = mStartingGame;

	// already assigned in the constructor; reassigning them here breaks the hover highlight
	if (mMinigamesLocked)
	{
		//mMinigameButton->mOverImage = Sexy::IMAGE_REANIM_SELECTORSCREEN_SURVIVAL_HIGHLIGHT;
		//mMinigameButton->mDownImage = Sexy::IMAGE_REANIM_SELECTORSCREEN_SURVIVAL_HIGHLIGHT;
		mMinigameButton->SetBkgColor(Color(128, 128, 128));
	}
	else
	{
		//mMinigameButton->mOverImage = Sexy::IMAGE_REANIM_SELECTORSCREEN_SURVIVAL_HIGHLIGHT;
		//mMinigameButton->mDownImage = Sexy::IMAGE_REANIM_SELECTORSCREEN_SURVIVAL_HIGHLIGHT;
		mMinigameButton->SetBkgColor(Color::White);
	}
	if (mPuzzleLocked)
	{
		//mPuzzleButton->mOverImage = Sexy::IMAGE_REANIM_SELECTORSCREEN_CHALLENGES_HIGHLIGHT;
		//mPuzzleButton->mDownImage = Sexy::IMAGE_REANIM_SELECTORSCREEN_CHALLENGES_HIGHLIGHT;
		mPuzzleButton->SetBkgColor(Color(128, 128, 128));
	}
	else
	{
		//mPuzzleButton->mOverImage = Sexy::IMAGE_REANIM_SELECTORSCREEN_CHALLENGES_HIGHLIGHT;
		//mPuzzleButton->mDownImage = Sexy::IMAGE_REANIM_SELECTORSCREEN_CHALLENGES_HIGHLIGHT;
		mPuzzleButton->SetBkgColor(Color::White);
	}
	if (mSurvivalLocked)
	{
		//mSurvivalButton->mOverImage = Sexy::IMAGE_REANIM_SELECTORSCREEN_VASEBREAKER_HIGHLIGHT;
		//mSurvivalButton->mDownImage = Sexy::IMAGE_REANIM_SELECTORSCREEN_VASEBREAKER_HIGHLIGHT;
		mSurvivalButton->SetBkgColor(Color(128, 128, 128));
	}
	else
	{
		//mSurvivalButton->mOverImage = Sexy::IMAGE_REANIM_SELECTORSCREEN_VASEBREAKER_HIGHLIGHT;
		//mSurvivalButton->mDownImage = Sexy::IMAGE_REANIM_SELECTORSCREEN_VASEBREAKER_HIGHLIGHT;
		mSurvivalButton->SetBkgColor(Color::White);
	}

	ReanimatorTrackInstance* aMinigameTrack = aSelectorReanim->GetTrackInstanceByName("SelectorScreen_Survival_button");
	ReanimatorTrackInstance* aPuzzleTrack = aSelectorReanim->GetTrackInstanceByName("SelectorScreen_Challenges_button");
	ReanimatorTrackInstance* aSurvivalTrack = aSelectorReanim->GetTrackInstanceByName("SelectorScreen_ZenGarden_button");
	aMinigameTrack->mTrackColor = mMinigameButton->mColors.mBkg;
	aPuzzleTrack->mTrackColor = mPuzzleButton->mColors.mBkg;
	aSurvivalTrack->mTrackColor = mSurvivalButton->mColors.mBkg;

	if (mShowStartButton)
	{
		aSelectorReanim->AssignRenderGroupToPrefix("SelectorScreen_Adventure_", RENDER_GROUP_HIDDEN);

		mAdventureButton->mButtonImage = Sexy::IMAGE_REANIM_SELECTORSCREEN_STARTADVENTURE_BUTTON;
		mAdventureButton->mOverImage = Sexy::IMAGE_REANIM_SELECTORSCREEN_STARTADVENTURE_HIGHLIGHT;
		mAdventureButton->mDownImage = Sexy::IMAGE_REANIM_SELECTORSCREEN_STARTADVENTURE_HIGHLIGHT;
	}
	else
	{
		aSelectorReanim->AssignRenderGroupToPrefix("SelectorScreen_StartAdventure_", RENDER_GROUP_HIDDEN);

		mAdventureButton->mButtonImage = Sexy::IMAGE_REANIM_SELECTORSCREEN_ADVENTURE_BUTTON;
		mAdventureButton->mOverImage = Sexy::IMAGE_REANIM_SELECTORSCREEN_ADVENTURE_HIGHLIGHT;
		mAdventureButton->mDownImage = Sexy::IMAGE_REANIM_SELECTORSCREEN_ADVENTURE_HIGHLIGHT;
	}
}

void GameSelector::AddTrophySparkle()
{
	PVZP_ASSERT(mTrophyParticleID == PARTICLESYSTEMID_NULL);
	PvzpParticleSystem* aTrophyParticle = mApp->AddPvzpParticle(85.0f, 330.0f, RenderLayer::RENDER_LAYER_TOP, ParticleEffect::PARTICLE_TROPHY_SPARKLE);
	mTrophyParticleID = mApp->ParticleGetID(aTrophyParticle);
}

void GameSelector::SyncProfile(bool theShowLoading)
{
	if (theShowLoading)
	{
		mLoading = true;

		mApp->DoDialog(Dialogs::DIALOG_MESSAGE, true, "Loading...", "", "", Dialog::BUTTONS_NONE);
		mApp->DrawDirtyStuff();
		mApp->PreloadForUser();
		mApp->KillDialog(Dialogs::DIALOG_MESSAGE);

		mLoading = false;
	}

	PvzpParticleSystem* aTrophyParticle = mApp->ParticleTryToGet(mTrophyParticleID);
	if (aTrophyParticle)
	{
		aTrophyParticle->ParticleSystemDie();
		mTrophyParticleID = ParticleSystemID::PARTICLESYSTEMID_NULL;
	}

	mLevel = 1;
	if (mApp->mPlayerInfo)
		mLevel = mApp->mPlayerInfo->GetLevel();
	mShowStartButton = true;
	mMinigamesLocked = true;
	mPuzzleLocked = true;
	mSurvivalLocked = true;
	if (mApp->mPlayerInfo && !mApp->IsIceDemo())
	{
		if (mLevel >= 2)
			mShowStartButton = false;

		if (mApp->HasFinishedAdventure())
		{
			mMinigamesLocked = false;
			mSurvivalLocked = false;
			mPuzzleLocked = false;
			mShowStartButton = false;
		}

		if (mApp->mPlayerInfo->mHasUnlockedMinigames)
			mMinigamesLocked = false;
		if (mApp->mPlayerInfo->mHasUnlockedPuzzleMode)
			mPuzzleLocked = false;
		if (mApp->mPlayerInfo->mHasUnlockedSurvivalMode)
			mSurvivalLocked = false;

		if (mApp->IsTrialStageLocked())
		{
			mPuzzleLocked = true;
			mSurvivalLocked = true;
		}
	}

	if (mApp->HasFinishedAdventure() && !mApp->IsTrialStageLocked())
		mHasTrophy = true;
	else
		mHasTrophy = false;
	if (mHasTrophy && mSelectorState != SelectorAnimState::SELECTOR_OPEN)
		AddTrophySparkle();

	SyncButtons();
	AlmanacInitForPlayer();
	BoardInitForPlayer();
	ReportAchievement::AchievementInitForPlayer(mApp);
}

void GameSelector::EnsureRelayGraveImageLoaded()
{
	if (mRelayGraveImageLoaded)
		return;
	mRelayGraveImageLoaded = true;

	constexpr const char* kRelPath = "assets/ui/main_menu_relay_grave.png";
	mRelayGraveImage.reset(mApp->GetImage(kRelPath));
#ifndef __ANDROID__
	if (!mRelayGraveImage)
	{
		if (const char* base = SDL_GetBasePath())
		{
			mRelayGraveImage.reset(mApp->GetImage(std::string(base) + kRelPath));
			if (!mRelayGraveImage)
				mRelayGraveImage.reset(mApp->GetImage(std::string(base) + "../../../" + kRelPath));
		}
	}
#endif
	if (!mRelayGraveImage)
		SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "GameSelector: missing loose texture %s, using fallback stone grave", kRelPath);
}

RelayCloudSaveLayout::MainMenuRelayGraveLayout GameSelector::ComputeRelayGraveLayout() const
{
	float aTransX = 71.0f;
	float aTransY = 41.0f;
	if (Reanimation* aSelectorReanim = mApp->ReanimationTryToGet(mSelectorReanimID))
	{
		const int aTrackIndex = aSelectorReanim->FindTrackIndex("SelectorScreen_BG_Right");
		if (aTrackIndex >= 0)
		{
			ReanimatorTransform aTransform;
			aSelectorReanim->GetCurrentTransform(aTrackIndex, &aTransform);
			aTransX = aTransform.mTransX;
			aTransY = aTransform.mTransY;
		}
	}
	const int aGraveX = static_cast<int>(aTransX + RelayCloudSaveLayout::MainMenuRelayGraveLayout::TrackOffsetX);
	const int aGraveY = static_cast<int>(aTransY + RelayCloudSaveLayout::MainMenuRelayGraveLayout::TrackOffsetY);
	return RelayCloudSaveLayout::ComputeMainMenuRelayGraveLayout(aGraveX, aGraveY);
}

void GameSelector::DrawRelayGrave(Graphics* g)
{
	EnsureRelayGraveImageLoaded();
	const auto aLayout = ComputeRelayGraveLayout();
	const auto& aGrave = aLayout.graveRect;
	constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;

	// Draw soft multi-layer slanted dark-brown contact shadow aligned with the left-low / right-high stone base.
	{
		constexpr int kSegs = 24;
		constexpr float kTwoPi = 6.2831853f;
		const float shCx = aGrave.x + aGrave.w * 0.56f;
		const float shCy = aGrave.y + aGrave.h * 0.92f;
		const float shRad = RelayCloudSaveLayout::MainMenuRelayGraveLayout::ShadowAngleDeg * kDegToRad;
		const float ca = std::cos(shRad);
		const float sa = std::sin(shRad);
		struct ShadowLayer { float rxScale; float ry; int alpha; };
		constexpr ShadowLayer kLayers[] = {
			{0.48f, 10.0f, 34},
			{0.41f, 7.4f, 48},
			{0.33f, 5.0f, 62},
			{0.24f, 3.0f, 72},
		};
		Point pts[kSegs];
		for (const auto& layer : kLayers)
		{
			const float rx = aGrave.w * layer.rxScale;
			for (int i = 0; i < kSegs; ++i)
			{
				const float t = kTwoPi * static_cast<float>(i) / static_cast<float>(kSegs);
				const float lx = std::cos(t) * rx;
				const float ly = std::sin(t) * layer.ry;
				pts[i].mX = static_cast<int>(std::lround(shCx + lx * ca - ly * sa));
				pts[i].mY = static_cast<int>(std::lround(shCy + lx * sa + ly * ca));
			}
			g->SetColor(Color(24, 15, 9, layer.alpha));
			g->PolyFill(pts, kSegs);
		}
	}

	if (mRelayGraveImage && mRelayGraveImage->GetWidth() > 0 && mRelayGraveImage->GetHeight() > 0)
	{
		g->SetLinearBlend(true);
		const int srcW = mRelayGraveImage->GetWidth();
		const int srcH = mRelayGraveImage->GetHeight();
		const Rect srcRect(0, 0, srcW, srcH);
		SexyTransform2D mat;
		mat.Scale(static_cast<float>(aGrave.w) / static_cast<float>(srcW),
			static_cast<float>(aGrave.h) / static_cast<float>(srcH));
		g->DrawImageMatrix(mRelayGraveImage.get(), mat, srcRect,
			aGrave.x + aGrave.w * 0.5f, aGrave.y + aGrave.h * 0.5f);
	}
	else
	{
		// Safe procedural tilted stone fallback when external PNG is missing.
		const RelaySlateUi::Box aBody{aGrave.x + 4, aGrave.y + 12, aGrave.w - 8, aGrave.h - 22};
		RelaySlateUi::DrawClosedBeveledBox(g, aBody, 2, Color(82, 87, 102, 248), Color(24, 28, 36, 255), 2, true);
		const auto drawFallbackSlab = [&](const RelayCloudSaveLayout::Quad& q) {
			Point pts[4];
			for (int i = 0; i < 4; ++i)
				pts[i] = Point(static_cast<int>(std::lround(q.corners[i].x)), static_cast<int>(std::lround(q.corners[i].y)));
			g->SetColor(Color(114, 119, 134, 245));
			g->PolyFill(pts, 4);
			g->SetColor(Color(28, 32, 42, 255));
			for (int i = 0; i < 4; ++i)
				g->DrawLineAA(pts[i].mX, pts[i].mY, pts[(i + 1) & 3].mX, pts[(i + 1) & 3].mY);
		};
		drawFallbackSlab(aLayout.onlineQuad);
		drawFallbackSlab(aLayout.cloudQuad);
	}

	const bool canInteract = mSelectorState == SELECTOR_IDLE && !mStartingGame && mSlideCounter == 0 && !mApp->GetDialogCount();
	// PvzpDrawStringMatrix requires a concrete ImageFont or SysFont.
	Sexy::_Font* aFont = Sexy::FONT_BRIANNETOD16;
	const auto drawSlab = [&](const RelayCloudSaveLayout::Quad& quad, float angleDeg,
		NewLawnButton* btn, const std::string& label, bool showInvalidDot) {
		const bool hovered = canInteract && btn && !btn->mDisabled && btn->mIsOver;
		const bool pressed = hovered && btn->IsButtonDown();
		const float rad = angleDeg * kDegToRad;
		// Clockwise screen rotation: rightward axis = (cos, sin), downward normal = (-sin, cos).
		const float tx = std::cos(rad);
		const float ty = std::sin(rad);
		const float nx = -ty;
		const float ny = tx;
		const float pressDx = pressed ? nx : 0.0f;
		const float pressDy = pressed ? ny : 0.0f;
		const auto center = quad.Center();
		const float cx = center.x + pressDx;
		const float cy = center.y + pressDy;

		if (hovered)
		{
			Point hiPts[4];
			constexpr float kInset = 0.08f;
			for (int i = 0; i < 4; ++i)
			{
				const float px = quad.corners[i].x + (center.x - quad.corners[i].x) * kInset + pressDx;
				const float py = quad.corners[i].y + (center.y - quad.corners[i].y) * kInset + pressDy;
				hiPts[i] = Point(static_cast<int>(std::lround(px)), static_cast<int>(std::lround(py)));
			}
			g->SetColor(Color(255, 242, 188, pressed ? 26 : 42));
			g->PolyFill(hiPts, 4);
		}
		if (aFont && !label.empty())
		{
			const float strW = static_cast<float>(aFont->StringWidth(label));
			const float ascent = static_cast<float>(aFont->GetAscent());
			const float descent = static_cast<float>(std::max(0, aFont->GetDescent()));
			const auto makeTextMatrix = [&](float localDx, float localDy) {
				SexyTransform2D mat;
				mat.Translate(-strW * 0.5f + localDx, (ascent - descent) * 0.5f + localDy);
				// SexyTransform2D::RotateDeg positive is CCW in screen coordinates; negate for clockwise tilt.
				mat.RotateDeg(-angleDeg);
				mat.Translate(cx, cy);
				return mat;
			};
			if (hovered)
			{
				PvzpDrawStringMatrix(g, aFont, makeTextMatrix(1.0f, 1.0f), label, Color(14, 18, 26, 225));
				PvzpDrawStringMatrix(g, aFont, makeTextMatrix(0.0f, 0.0f), label, RelaySlateUi::Colors::TextTitle);
			}
			else
			{
				PvzpDrawStringMatrix(g, aFont, makeTextMatrix(1.0f, 1.0f), label, Color(196, 202, 216, 145));
				PvzpDrawStringMatrix(g, aFont, makeTextMatrix(0.0f, 0.0f), label, Color(22, 26, 34, 255));
			}
		}
		if (showInvalidDot)
		{
			const float dotCx = cx + tx * (aGrave.w * 0.21f);
			const float dotCy = cy + ty * (aGrave.w * 0.21f);
			RelaySlateUi::DrawFilledDot6(g,
				static_cast<int>(std::lround(dotCx)) - 3,
				static_cast<int>(std::lround(dotCy)) - 3,
				RelaySlateUi::Colors::TextCoral);
		}
	};

	const bool cloudKeyInvalid =
#ifdef PVZ_RELAY_ONLINE
		RelayOnline::HasCloudSaveKey() && RelayOnline::IsCloudSaveKeyInvalid();
#else
		false;
#endif
	drawSlab(aLayout.onlineQuad, aLayout.onlineAngleDeg, mRelayLobbyButton,
		mApp->GetString("RELAY_MENU_ONLINE", "Online"), false);
	drawSlab(aLayout.cloudQuad, aLayout.cloudAngleDeg, mRelayCloudButton,
		mApp->GetString("RELAY_MENU_CLOUD", "Cloud"), cloudKeyInvalid);
}

void GameSelector::Draw(Graphics* g)
{
	if (mApp->GetDialog(Dialogs::DIALOG_STORE) || mApp->GetDialog(Dialogs::DIALOG_ALMANAC))
		return;

	g->SetLinearBlend(true);
	Reanimation* aSelectorReanim = mApp->ReanimationTryToGet(mSelectorReanimID);
	if (!aSelectorReanim)
		return;
	aSelectorReanim->DrawRenderGroup(g, 1);  // "SelectorScreen_BG"
	for (int i = 0; i < 6; i++)
		if (auto* reanim = mApp->ReanimationTryToGet(mCloudReanimID[i]))
			reanim->Draw(g);
	aSelectorReanim->DrawRenderGroup(g, RENDER_GROUP_NORMAL);
	if (mAlmanacButton->mVisible && Sexy::IMAGE_REANIM_SELECTORSCREEN_ALMANAC_SHADOW)
		g->DrawImage(Sexy::IMAGE_REANIM_SELECTORSCREEN_ALMANAC_SHADOW, mAlmanacButton->mX + 65, mAlmanacButton->mY + 32);
	if (mStoreButton->mVisible && Sexy::IMAGE_REANIM_SELECTORSCREEN_KEY_SHADOW)
		g->DrawImage(Sexy::IMAGE_REANIM_SELECTORSCREEN_KEY_SHADOW, mStoreButton->mX - 13, mStoreButton->mY - 22);
	DrawRelayGrave(g);

	if (mSelectorState == SelectorAnimState::SELECTOR_OPEN)
	{
		int aBGIdx = aSelectorReanim->FindTrackIndex("SelectorScreen_BG_Right");
		ReanimatorTransform aTransform;
		aSelectorReanim->GetCurrentTransform(aBGIdx, &aTransform);
		float aFractionalOffsetX = fmod(aTransform.mTransX, 1.0f);
		float aFractionalOffsetY = fmod(aTransform.mTransY, 1.0f);
		g->DrawImageF(
			mOptionsButton->mButtonImage,
			mOptionsButton->mX + mOptionsButton->mButtonOffsetX + aFractionalOffsetX,
			mOptionsButton->mY + mOptionsButton->mButtonOffsetY + aFractionalOffsetY
		);
		g->DrawImageF(
			mQuitButton->mButtonImage,
			mQuitButton->mX + mQuitButton->mButtonOffsetX + aFractionalOffsetX,
			mQuitButton->mY + mQuitButton->mButtonOffsetY + aFractionalOffsetY
		);
		g->DrawImageF(
			mHelpButton->mButtonImage,
			mHelpButton->mX + mHelpButton->mButtonOffsetX + aFractionalOffsetX,
			mHelpButton->mY + mHelpButton->mButtonOffsetY + aFractionalOffsetY
		);
	}

	if (mApp->mPlayerInfo && mApp->mPlayerInfo->mName.size() &&
		mSelectorState != SelectorAnimState::SELECTOR_OPEN && mSelectorState != SelectorAnimState::SELECTOR_NEW_USER)
	{
		std::string aWelcomeStr = mApp->mPlayerInfo->mName + '!';

		int aSignIdx = aSelectorReanim->FindTrackIndex("woodsign1");
		SexyTransform2D aOverlayMatrix;
		aSelectorReanim->GetAttachmentOverlayMatrix(aSignIdx, aOverlayMatrix);
		float aStringWidth = Sexy::FONT_BRIANNETOD16->StringWidth(aWelcomeStr);
		SexyTransform2D aOffsetMatrix;
		// add the widget position so the text moves when sliding
		aOffsetMatrix.Translate(170.5f - static_cast<int>(aStringWidth * 0.5f) + mX, 102.5f + mY);
		PvzpDrawStringMatrix(g, Sexy::FONT_BRIANNETOD16, aOverlayMatrix * aOffsetMatrix, aWelcomeStr, Color(255, 245, 200));

	}
	if (mApp->mAugmentTestEnabled && mSelectorState == SELECTOR_IDLE && !mStartingGame && mSlideCounter == 0)
	{
		const auto& aEntry = AugmentTestEntry;
		const Point aMouse(mWidgetManager->mLastMouseX - mX, mWidgetManager->mLastMouseY - mY);
		DrawStoneButton(g, aEntry.mX, aEntry.mY, aEntry.mWidth, aEntry.mHeight, false, aEntry.Contains(aMouse),
			mApp->GetString("HEX_TEST_TITLE", "Augment Test"));
	}
	if (mApp->HasOptionalUpdate() &&
		mSelectorState == SELECTOR_IDLE && !mStartingGame && mSlideCounter == 0)
	{
		const auto aLabel = mApp->GetString("RELAY_UPDATE_AVAILABLE_BTN", "Update Available");
		const Rect aEntry = UpdateEntryRect(aLabel, mApp->mProductVersion);
		const Point aMouse(mWidgetManager->mLastMouseX - mX, mWidgetManager->mLastMouseY - mY);
		DrawStoneButton(g, aEntry.mX, aEntry.mY, aEntry.mWidth, aEntry.mHeight, false, aEntry.Contains(aMouse), aLabel);
	}

	const auto& aVersion = mApp->mProductVersion;
	const int aVersionX = VersionLabelX(aVersion);
	const int aVersionY = BOARD_HEIGHT - 16;
	g->SetFont(Sexy::FONT_BRIANNETOD16);
	g->SetColor(Color::Black);
	g->DrawString(aVersion, aVersionX + 1, aVersionY + 1);
	g->SetColor(Color(255, 245, 200));
	g->DrawString(aVersion, aVersionX, aVersionY);
}

void GameSelector::DrawOverlay(Graphics* g)
{
	g->SetLinearBlend(true);
	if (mApp->mPlayerInfo == nullptr)
		return;

	if (!mApp->IsIceDemo() && !mShowStartButton)
	{
		int aOffsetX, aOffsetY;
		if (mAdventureButton->mIsDown && mAdventureButton->mIsOver)
		{
			aOffsetX = 1;
			aOffsetY = 1;
		}
		else
		{
			aOffsetX = 0;
			aOffsetY = 0;
		}

		Reanimation* aSelectorReanim = mApp->ReanimationTryToGet(mSelectorReanimID);
		if (!aSelectorReanim)
			return;
		int aRightIdx = aSelectorReanim->FindTrackIndex("SelectorScreen_BG_Right");
		ReanimatorTransform aTransform;
		aSelectorReanim->GetCurrentTransform(aRightIdx, &aTransform);
		float aTransAreaX = aTransform.mTransX + aOffsetX;
		float aTransAreaY = aTransform.mTransY + aOffsetY;
		float aTransSubX = aTransAreaX;
		float aTransSubY = aTransAreaY;

		int aStage = std::clamp((mLevel - 1) / 10 + 1, 1, 6);
		int aSub = mLevel - (aStage - 1) * 10;
		if (mApp->IsTrialStageLocked() && (mLevel >= 25 || mApp->HasFinishedAdventure()))
		{
			aStage = 3;
			aSub = 4;
		}
		else
		{
			if (aStage == 1)
			{
				aTransAreaY += 1.0f;
			}
			else if (aStage == 4)
			{
				aTransAreaX -= 1.0f;
			}
			if (aSub == 3)
			{
				aTransSubX -= 1.0f;
			}
		}

		g->SetColorizeImages(true);
		g->SetColor(mAdventureButton->mColors.mBkg);
		PvzpDrawImageCelF(g, Sexy::IMAGE_SELECTORSCREEN_LEVELNUMBERS, aTransAreaX + 486.0f, aTransAreaY + 47.f, aStage, 0);
		if (aSub < 10)
		{
			PvzpDrawImageCelF(g, Sexy::IMAGE_SELECTORSCREEN_LEVELNUMBERS, aTransSubX + 509.f, aTransSubY + 50.f, aSub, 0);
		}
		else if (aSub == 10)
		{
			PvzpDrawImageCelF(g, Sexy::IMAGE_SELECTORSCREEN_LEVELNUMBERS, aTransSubX + 509.f, aTransSubY + 50.f, 1, 0);
			PvzpDrawImageCelF(g, Sexy::IMAGE_SELECTORSCREEN_LEVELNUMBERS, aTransSubX + 518.f, aTransSubY + 51.f, 0, 0);
		}
		g->SetColorizeImages(false);
	}

	if (mZenGardenButton->mVisible && mApp->mZenGarden->PlantsNeedWater())
	{
		const int aBubbleX = mZenGardenButton->mX + RelayCloudSaveLayout::MainMenuRelayGraveLayout::WaterBubbleOffsetX;
		const int aBubbleY = mZenGardenButton->mY + RelayCloudSaveLayout::MainMenuRelayGraveLayout::WaterBubbleOffsetY;
		g->DrawImage(Sexy::IMAGE_PLANTSPEECHBUBBLE, aBubbleX, aBubbleY);
		g->DrawImage(Sexy::IMAGE_WATERDROP, aBubbleX + 17, aBubbleY + 9);
	}

	Reanimation* aHandReanim = mApp->ReanimationTryToGet(mHandReanimID);
	if (aHandReanim)
	{
		g->SetClipRect(0, 0, BOARD_WIDTH, BOARD_HEIGHT - 40);
		aHandReanim->Draw(g);
		g->ClearClipRect();
	}
	if (auto* reanim = mApp->ReanimationTryToGet(mLeafReanimID))
		reanim->Draw(g);
	for (int i = 0; i < 3; i++)
		if (auto* reanim = mApp->ReanimationTryToGet(mFlowerReanimID[i]))
			reanim->Draw(g);

	// @Minerscale: Trophy needs to draw in the DrawOverlay
	Reanimation* aSelectorReanim = mApp->ReanimationTryToGet(mSelectorReanimID);
	if (!aSelectorReanim)
		return;

	int aLeftIdx = aSelectorReanim->FindTrackIndex("SelectorScreen_BG_Left");
	ReanimatorTransform aTransformLeft;
	aSelectorReanim->GetCurrentTransform(aLeftIdx, &aTransformLeft);
	if (mHasTrophy)
	{
		if (mApp->EarnedGoldTrophy())
			PvzpDrawImageCelF(g, Sexy::IMAGE_SUNFLOWER_TROPHY, aTransformLeft.mTransX + 12.f, aTransformLeft.mTransY + 345.f, 1, 0);
		else
			PvzpDrawImageCelF(g, Sexy::IMAGE_SUNFLOWER_TROPHY, aTransformLeft.mTransX + 12.f, aTransformLeft.mTransY + 345.f, 0, 0);

		PvzpParticleSystem* aTrophyParticle = mApp->ParticleTryToGet(mTrophyParticleID);
		if (aTrophyParticle)
			aTrophyParticle->Draw(g);
	}

	mToolTip->Draw(g);
	mApp->ProfileSync().DrawToast(*mApp, g);
}

void GameSelector::UpdateTooltip()
{
	if (!mApp->HasFinishedAdventure() || mApp->GetDialog(Dialogs::DIALOG_MESSAGE))
		return;

	if (mHasTrophy)
	{
		int aMouseX = mApp->mWidgetManager->mLastMouseX;
		int aMouseY = mApp->mWidgetManager->mLastMouseY;
		if (aMouseX >= 50 && aMouseX < 135 && aMouseY >= 275 && aMouseY < 500)
		{
			if (mApp->EarnedGoldTrophy())
			{
				mToolTip->SetLabel(LawnApp::Pluralize(mApp->mPlayerInfo->mFinishedAdventure, "[GOLD_SUNFLOWER_TOOLTIP]", "[GOLD_SUNFLOWER_TOOLTIP_PLURAL]"));
				mToolTip->mX = 32;
				mToolTip->mY = 510;
				mToolTip->mVisible = true;
			}
			else
			{
				mToolTip->SetLabel("[SILVER_SUNFLOWER_TOOLTIP]");
				mToolTip->mX = 20;
				mToolTip->mY = 495;
				mToolTip->mVisible = true;
			}

			return;
		}
	}

	mToolTip->mVisible = false;
	mToolTip->Update();
}

void GameSelector::Update()
{
	Widget::Update();
#ifdef __ANDROID__
	UpdateAugmentTestGesture();
#endif
	MarkDirty();
	UpdateTooltip();

	if (mSlideCounter > 0) {
		int aNewX = PvzpAnimateCurve(75, 0, mSlideCounter, mStartX, mDestX, PvzpCurves::CURVE_EASE_IN_OUT);
		int aNewY = PvzpAnimateCurve(75, 0, mSlideCounter, mStartY, mDestY, PvzpCurves::CURVE_EASE_IN_OUT);
		Move(aNewX, aNewY);

		mZombatarWidget->Move(aNewX + BOARD_WIDTH, aNewY);
		mAchievementsWidget->mY = aNewY + mApp->mHeight;

		mSlideCounter--;
	}

	mApp->mZenGarden->UpdatePlantNeeds();

	PvzpParticleSystem* aParticle = mApp->ParticleTryToGet(mTrophyParticleID);
	if (aParticle)
		aParticle->Update();

	if (mStartingGame)
	{
		mStartingGameCounter++;
		if (mStartingGameCounter > 450)
		{
			mApp->KillGameSelector();

			if (mApp->IsIceDemo())
			{
				mApp->PreNewGame(GameMode::GAMEMODE_CHALLENGE_ICE, false);
				return;
			}
			if (mApp->IsFirstTimeAdventureMode() && mLevel == 1 && !mApp->SaveFileExists())
			{
				mApp->PreNewGame(GameMode::GAMEMODE_INTRO, false);
				return;
			}
			if (mApp->mPlayerInfo->mNeedsMagicTacoReward && mLevel == 35)
			{
				StoreScreen* aStore = mApp->ShowStoreScreen();
				aStore->SetupForIntro(601);
				aStore->WaitForResult(true);
				mApp->PreNewGame(GameMode::GAMEMODE_ADVENTURE, false);
				return;
			}
			if (ShouldDoZenTuturialBeforeAdventure())
			{
				mApp->PreNewGame(GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN, false);
				mApp->mZenGarden->SetupForZenTutorial();
				return;
			}
			mApp->PreNewGame(GameMode::GAMEMODE_ADVENTURE, true);
			return;
		}

		mAdventureButton->SetBkgColor(mStartingGameCounter % 20 < 10 ? Color(80, 80, 80) : Color::White);
		if (mStartingGameCounter == 125)
			mApp->PlaySample(Sexy::SOUND_EVILLAUGH);
	}

	Reanimation* aSelectorReanim = mApp->ReanimationTryToGet(mSelectorReanimID);
	if (!aSelectorReanim)
		return;
	switch (mSelectorState)
	{
	case SelectorAnimState::SELECTOR_OPEN:
		if (mWidgetManager)
			mWidgetManager->RehupMouse();
		if (aSelectorReanim->mLoopCount > 0)
		{
			aSelectorReanim->AssignRenderGroupToTrack("SelectorScreen_Adventure_button", RENDER_GROUP_HIDDEN);
			aSelectorReanim->AssignRenderGroupToTrack("SelectorScreen_StartAdventure_button", RENDER_GROUP_HIDDEN);
			aSelectorReanim->AssignRenderGroupToTrack("SelectorScreen_Survival_button", RENDER_GROUP_HIDDEN);
			aSelectorReanim->AssignRenderGroupToTrack("SelectorScreen_Challenges_button", RENDER_GROUP_HIDDEN);
			aSelectorReanim->AssignRenderGroupToTrack("SelectorScreen_ZenGarden_button", RENDER_GROUP_HIDDEN);
			mAdventureButton->mBtnNoDraw = false;
			mMinigameButton->mBtnNoDraw = false;
			mPuzzleButton->mBtnNoDraw = false;
			mSurvivalButton->mBtnNoDraw = false;
			mZenGardenButton->mBtnNoDraw = false;
			mHelpButton->mBtnNoDraw = false;
			mOptionsButton->mBtnNoDraw = false;
			mQuitButton->mBtnNoDraw = false;
			mZombatarButton->mBtnNoDraw = false;
			mAchievementsButton->mBtnNoDraw = false;
			mAdventureButton->mMouseVisible = true;
			mMinigameButton->mMouseVisible = true;
			mPuzzleButton->mMouseVisible = true;
			mSurvivalButton->mMouseVisible = true;
			mZenGardenButton->mMouseVisible = true;
			mHelpButton->mMouseVisible = true;
			mOptionsButton->mMouseVisible = true;
			mQuitButton->mMouseVisible = true;
			mStoreButton->mMouseVisible = true;
			mAlmanacButton->mMouseVisible = true;
			mChangeUserButton->mMouseVisible = true;
			mZombatarButton->mMouseVisible = true;
			mAchievementsButton->mMouseVisible = true;
			mRelayLobbyButton->mMouseVisible = true;
			mRelayCloudButton->mMouseVisible = true;

			if (mApp->mPlayerInfo == nullptr)
			{
				mApp->DoCreateUserDialog();
				if (gIsPartnerBuild)
					AddPreviewProfiles();

				mSelectorState = SelectorAnimState::SELECTOR_NEW_USER;
			}
			else
			{
				aSelectorReanim->PlayReanim("anim_sign", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 0, 30.0f);
				mSelectorState = SelectorAnimState::SELECTOR_IDLE;
			}

			if (mHasTrophy)
				AddTrophySparkle();

			if (mApp->mPlayerInfo && mApp->mPlayerInfo->mNeedsMessageOnGameSelector)
			{
				mApp->mPlayerInfo->mNeedsMessageOnGameSelector = 0;
				mApp->WriteCurrentUserConfig();
				mApp->LawnMessageBox(
					Dialogs::DIALOG_MESSAGE,
					"[ADVENTURE_COMPLETE_HEADER]",
					"[ADVENTURE_COMPLETE_BODY]",
					"[DIALOG_BUTTON_OK]",
					"",
					Dialog::BUTTONS_FOOTER
				);
			}
		}
		break;
	case SelectorAnimState::SELECTOR_NEW_USER:
		if (mApp->GetDialog(Dialogs::DIALOG_CREATEUSER) == nullptr)
		{
			aSelectorReanim->PlayReanim("anim_sign", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 0, 30.0f);
			mSelectorState = SelectorAnimState::SELECTOR_SHOW_SIGN;
		}
		break;
	case SelectorAnimState::SELECTOR_SHOW_SIGN:
		if (aSelectorReanim->mLoopCount > 0)
			mSelectorState = SelectorAnimState::SELECTOR_IDLE;
		break;
	case SelectorAnimState::SELECTOR_IDLE:
		break;
	}

	for (int i = 0; i < 6; i++)
	{
		Reanimation* aCloudReanim = mApp->ReanimationTryToGet(mCloudReanimID[i]);
		if (!aCloudReanim)
			continue;
		if (mCloudCounter[i] > 0)
		{
			if (--mCloudCounter[i] == 0)
			{
				aCloudReanim->mLoopCount = 0;
				aCloudReanim->mAnimTime = 0.0f;
				aCloudReanim->mAnimRate = 0.5f;
			}
		}
		else if (aCloudReanim->mLoopCount > 0)
			mCloudCounter[i] = RandRangeInt(2000, 4000);
	}
	aSelectorReanim->Update();

	if (Reanimation* aLeafReanim = mApp->ReanimationTryToGet(mLeafReanimID))
	{
		aLeafReanim->Update();
		int aLeafTrackIndex = aSelectorReanim->FindTrackIndex("SelectorScreen_BG_Right");
		ReanimatorTransform aLeafTransform;
		aSelectorReanim->GetCurrentTransform(aLeafTrackIndex, &aLeafTransform);
		aLeafReanim->SetPosition(aLeafTransform.mTransX - 71.0f, aLeafTransform.mTransY - 41.0f);
		if (--mLeafCounter == 0)
		{
			float aRate = RandRangeFloat(3.0f, 12.0f);
			aLeafReanim->PlayReanim("anim_grass", ReanimLoopType::REANIM_LOOP, 20, aRate);
			mLeafCounter = RandRangeInt(200, 400);
		}
	}

	for (int i = 0; i < 6; i++)
		if (auto* reanim = mApp->ReanimationTryToGet(mCloudReanimID[i]))
			reanim->Update();
	Reanimation* aHandReanim = mApp->ReanimationTryToGet(mHandReanimID);
	if (aHandReanim)
		aHandReanim->Update();

	TrackButton(mAdventureButton, mShowStartButton ? "SelectorScreen_StartAdventure_button" : "SelectorScreen_Adventure_button", 0.0f, 0.0f);
	TrackButton(mMinigameButton, "SelectorScreen_Survival_button", 0.0f, 0.0f);
	TrackButton(mPuzzleButton, "SelectorScreen_Challenges_button", 0.0f, 0.0f);
	TrackButton(mSurvivalButton, "SelectorScreen_ZenGarden_button", 0.0f, 0.0f);
	TrackButton(mZenGardenButton, "SelectorScreen_BG_Right",
		RelayCloudSaveLayout::MainMenuRelayGraveLayout::ZenGardenTrackOffsetX,
		RelayCloudSaveLayout::MainMenuRelayGraveLayout::ZenGardenTrackOffsetY);
	TrackButton(mOptionsButton, "SelectorScreen_BG_Right", 494.0f, 434.0f);
	TrackButton(mQuitButton, "SelectorScreen_BG_Right", 644.0f, 469.0f);
	TrackButton(mHelpButton, "SelectorScreen_BG_Right", 576.0f, 458.0f);
	TrackButton(mAlmanacButton, "SelectorScreen_BG_Right",
		RelayCloudSaveLayout::MainMenuRelayGraveLayout::AlmanacTrackOffsetX,
		RelayCloudSaveLayout::MainMenuRelayGraveLayout::AlmanacTrackOffsetY);
	TrackButton(mStoreButton, "SelectorScreen_BG_Right",
		RelayCloudSaveLayout::MainMenuRelayGraveLayout::StoreTrackOffsetX,
		RelayCloudSaveLayout::MainMenuRelayGraveLayout::StoreTrackOffsetY);
	TrackButton(mChangeUserButton, "woodsign2", 24.0f, 10.0f);
	TrackButton(mZombatarButton, "woodsign3", 0.f, 0.f);
	TrackButton(mAchievementsButton, "SelectorScreen_BG_Left", 20.f, 480.f);
	{
		const auto aGraveLayout = ComputeRelayGraveLayout();
		const auto syncSlabButton = [](NewLawnButton* btn, const RelayCloudSaveLayout::Quad& quad) {
			const auto bb = quad.BoundingBox();
			btn->Resize(bb.x, bb.y, bb.w, bb.h);
			for (int i = 0; i < 4; ++i)
			{
				btn->mPolygonShape[i] = SexyVector2(
					quad.corners[i].x - static_cast<float>(bb.x),
					quad.corners[i].y - static_cast<float>(bb.y));
			}
			btn->mUsePolygonShape = true;
		};
		syncSlabButton(mRelayLobbyButton, aGraveLayout.onlineQuad);
		syncSlabButton(mRelayCloudButton, aGraveLayout.cloudQuad);
	}
	aSelectorReanim->SetImageOverride("woodsign2", (mChangeUserButton->mIsOver || mChangeUserButton->mIsDown) ? Sexy::IMAGE_REANIM_SELECTORSCREEN_WOODSIGN2_PRESS : nullptr);
	aSelectorReanim->SetImageOverride("woodsign3", (mZombatarButton->mIsOver || mZombatarButton->mIsDown) ? Sexy::IMAGE_REANIM_SELECTORSCREEN_WOODSIGN3_PRESS : nullptr);
}

void GameSelector::TrackButton(DialogButton* theButton, const char* theTrackName, float theOffsetX, float theOffsetY)
{
	Reanimation* aSelectorReanim = mApp->ReanimationTryToGet(mSelectorReanimID);
	if (!aSelectorReanim)
		return;
	int aTrackIndex = aSelectorReanim->FindTrackIndex(theTrackName);
	ReanimatorTransform aTransform;
	aSelectorReanim->GetCurrentTransform(aTrackIndex, &aTransform);

	theButton->mX = static_cast<int>(aTransform.mTransX + theOffsetX);
	theButton->mY = static_cast<int>(aTransform.mTransY + theOffsetY);
}

void GameSelector::AddedToManager(WidgetManager* theWidgetManager)
{
	Widget::AddedToManager(theWidgetManager);

	theWidgetManager->AddWidget(mZombatarWidget.get());
	theWidgetManager->AddWidget(mAchievementsWidget.get());
}

void GameSelector::RemovedFromManager(WidgetManager* theWidgetManager)
{
	Widget::RemovedFromManager(theWidgetManager);

	theWidgetManager->RemoveWidget(mZombatarWidget.get());
	theWidgetManager->RemoveWidget(mAchievementsWidget.get());
}

void GameSelector::OrderInManagerChanged()
{
	mWidgetManager->PutInfront(mAchievementsWidget.get(), this);
	mWidgetManager->BringToFront(mZombatarWidget.get());
}

bool GameSelector::CanRevealAugmentTest() const
{
	return mSelectorState == SELECTOR_IDLE && !mStartingGame && mSlideCounter == 0 &&
		mWidgetManager->mFocusWidget == this && mApp->mActive && !mApp->mMinimized && !mApp->GetDialogCount();
}

#ifdef __ANDROID__
void GameSelector::UpdateAugmentTestGesture()
{
	if (mApp->mAugmentTestEnabled)
		return;

	uint64_t aPair[2]{};
	if (CanRevealAugmentTest() && mAchievementsButton->mMouseVisible && !mAchievementsButton->mBtnNoDraw)
	{
		int aWidth = 0, aHeight = 0;
		SDL_GetWindowSize(mApp->mWindow.get(), &aWidth, &aHeight);
		int aDeviceCount = 0;
		SDL_TouchID* aDevices = SDL_GetTouchDevices(&aDeviceCount);
		const Rect anArea(mAchievementsButton->mX, mAchievementsButton->mY,
			mAchievementsButton->mWidth, mAchievementsButton->mHeight);
		for (int i = 0; i < aDeviceCount && !aPair[0]; ++i)
		{
			if (SDL_GetTouchDeviceType(aDevices[i]) != SDL_TOUCH_DEVICE_DIRECT)
				continue;
			int aCount = 0;
			SDL_Finger** aFingers = SDL_GetTouchFingers(aDevices[i], &aCount);
			if (aCount == 2 && aFingers && aWidth > 0 && aHeight > 0)
			{
				const auto anInside = [&](const SDL_Finger& theFinger) {
					int x = static_cast<int>(theFinger.x * aWidth);
					int y = static_cast<int>(theFinger.y * aHeight);
					mWidgetManager->RemapMouse(x, y);
					return anArea.Contains(x - mX, y - mY);
				};
				if (anInside(*aFingers[0]) && anInside(*aFingers[1]))
				{
					aPair[0] = std::min(aFingers[0]->id, aFingers[1]->id);
					aPair[1] = std::max(aFingers[0]->id, aFingers[1]->id);
				}
			}
			SDL_free(aFingers);
		}
		SDL_free(aDevices);
	}
	if (!aPair[0])
	{
		mAugmentHoldStarted = 0;
		return;
	}
	const auto aNow = SDL_GetTicks();
	if (!mAugmentHoldStarted || mAugmentHoldFingers[0] != aPair[0] || mAugmentHoldFingers[1] != aPair[1])
	{
		mAugmentHoldFingers[0] = aPair[0];
		mAugmentHoldFingers[1] = aPair[1];
		mAugmentHoldStarted = aNow;
	}
	else if (aNow - mAugmentHoldStarted >= 7000)
	{
		mApp->mAugmentTestEnabled = true;
		mSuppressAchievementsClick = true;
	}
}
#endif

void GameSelector::KeyDown(KeyCode theKey)
{
#if defined(_WIN32) || (defined(__linux__) && !defined(__ANDROID__)) || defined(__MACOSX__)
	if (theKey == KEYCODE_F12 && CanRevealAugmentTest() &&
		mWidgetManager->mKeyDown[KEYCODE_CONTROL] && mWidgetManager->mKeyDown[KEYCODE_SHIFT])
	{
		mApp->mAugmentTestEnabled = true;
		MarkDirty();
		return;
	}
#endif
	if (theKey == KEYCODE_F8 && mApp->mAugmentTestEnabled && CanRevealAugmentTest())
	{
		mApp->ShowAugmentTest();
		return;
	}
	if (theKey == KeyCode::KEYCODE_ESCAPE)
	{
		mApp->ConfirmQuit();
		return;
	}

	if (mApp->mKonamiCheck->Check(theKey))
	{
		mApp->PlayFoley(FoleyType::FOLEY_DROP);
		return;
	}
	if (mApp->mMustacheCheck->Check(theKey) || mApp->mMoustacheCheck->Check(theKey))
	{
		mApp->PlayFoley(FoleyType::FOLEY_POLEVAULT);
		mApp->mMustacheMode = !mApp->mMustacheMode;
		ReportAchievement::GiveAchievement(mApp, MustacheMode, false);
		return;
	}
	if (mApp->mSuperMowerCheck->Check(theKey) || mApp->mSuperMowerCheck2->Check(theKey))
	{
		mApp->PlayFoley(FoleyType::FOLEY_ZAMBONI);
		mApp->mSuperMowerMode = !mApp->mSuperMowerMode;
		return;
	}
	if (mApp->mFutureCheck->Check(theKey))
	{
		mApp->PlaySample(Sexy::SOUND_BOING);
		mApp->mFutureMode = !mApp->mFutureMode;
		return;
	}
	if (mApp->mPinataCheck->Check(theKey))
	{
		if (mApp->CanDoPinataMode())
		{
			mApp->PlayFoley(FoleyType::FOLEY_JUICY);
			mApp->mPinataMode = !mApp->mPinataMode;
			return;
		}
		else
		{
			mApp->PlaySample(Sexy::SOUND_BUZZER);
			return;
		}
	}
	if (mApp->mDanceCheck->Check(theKey))
	{
		if (mApp->CanDoDanceMode())
		{
			mApp->PlayFoley(FoleyType::FOLEY_DANCER);
			mApp->mDanceMode = !mApp->mDanceMode;
			return;
		}
		else
		{
			mApp->PlaySample(Sexy::SOUND_BUZZER);
			return;
		}
	}
	if (mApp->mDaisyCheck->Check(theKey))
	{
		if (mApp->CanDoDaisyMode())
		{
			mApp->PlaySample(Sexy::SOUND_LOADINGBAR_FLOWER);
			mApp->mDaisyMode = !mApp->mDaisyMode;
			return;
		}
		else
		{
			mApp->PlaySample(Sexy::SOUND_BUZZER);
			return;
		}
	}
	if (mApp->mSukhbirCheck->Check(theKey))
	{
		mApp->PlaySample(Sexy::SOUND_SUKHBIR);
		mApp->mSukhbirMode = !mApp->mSukhbirMode;
		return;
	}
}

void GameSelector::KeyChar(char theChar)
{
	if (mStartingGame)
		return;

	if ((gIsPartnerBuild || mApp->mDebugKeysEnabled) && theChar == 'u' && mApp->mPlayerInfo)
	{
		PvzpLogLn("Selector cheat key '{}'", theChar);

		mApp->mPlayerInfo->mFinishedAdventure = 2;
		mApp->mPlayerInfo->AddCoins(50000);
		mApp->mPlayerInfo->mHasUsedCheatKeys = true;
		mApp->mPlayerInfo->mHasUnlockedMinigames = true;
		mApp->mPlayerInfo->mHasUnlockedPuzzleMode = true;
		mApp->mPlayerInfo->mHasUnlockedSurvivalMode = true;

		for (int i = 1; i <= 100; i++)
			if (i != static_cast<int>(GameMode::GAMEMODE_TREE_OF_WISDOM) && i != static_cast<int>(GameMode::GAMEMODE_SCARY_POTTER_ENDLESS) &&
				i != static_cast<int>(GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_ENDLESS) && i != static_cast<int>(GameMode::GAMEMODE_SURVIVAL_ENDLESS_STAGE_3))
				mApp->mPlayerInfo->mChallengeRecords[i - 1] = 20;
		SyncProfile(true);

		const std::string aAdvSave = GetSavedGameName(GameMode::GAMEMODE_ADVENTURE, mApp->mPlayerInfo->mId);
		mApp->EraseFile(aAdvSave);
		RelayHexWarehouse::DeleteSoloBattleSnapshot(aAdvSave);
		mApp->EraseFile(GetLegacySavedGameName(GameMode::GAMEMODE_ADVENTURE, mApp->mPlayerInfo->mId));
	}

	if (mApp->mDebugKeysEnabled)
	{
		PvzpLogLn("Selector cheat key '{}'", theChar);
		if (theChar == 'c' || theChar == 'C')
		{
			mMinigamesLocked = false;
			mPuzzleLocked = false;
			mSurvivalLocked = false;
			SyncButtons();
		}
	}
}

void GameSelector::MouseDown(int x, int y, int theClickCount)
{
	if (theClickCount > 0 && mApp->mAugmentTestEnabled && CanRevealAugmentTest() &&
		AugmentTestEntry.Contains(x, y))
	{
		mApp->ShowAugmentTest();
		return;
	}
	if (theClickCount > 0 && mApp->HasOptionalUpdate() &&
		CanRevealAugmentTest() &&
		UpdateEntryRect(mApp->GetString("RELAY_UPDATE_AVAILABLE_BTN", "Update Available"), mApp->mProductVersion).Contains(x, y))
	{
		mApp->ShowRelayUpdateDialog();
		return;
	}
	for (int i = 0; i < 3; i++)
	{
		Reanimation* aFlowerReanim = mApp->ReanimationTryToGet(mFlowerReanimID[i]);
		if (!aFlowerReanim)
			continue;
		if (aFlowerReanim->mAnimRate <= 0.0f && Distance2D(x, y, gFlowerCenter[i][0], gFlowerCenter[i][1]) < 20.0f)
		{
			aFlowerReanim->mAnimRate = 24.0f;
			mApp->PlayFoley(FoleyType::FOLEY_LIMBS_POP);
		}
	}

	if (mApp->mCheatKeys && mStartingGame && mStartingGameCounter < 450)
		mStartingGameCounter = 450;
}

void GameSelector::ButtonMouseEnter(int theId)
{
	if ((theId == GameSelector::GameSelector_Minigame && mMinigamesLocked) ||
		(theId == GameSelector::GameSelector_Puzzle && mPuzzleLocked) ||
		(theId == GameSelector::GameSelector_Survival && mSurvivalLocked))
		return;

	mApp->PlayFoley(FoleyType::FOLEY_BLEEP);
}

void GameSelector::ButtonPress(int theId)
{
#ifdef __ANDROID__
	if (theId == GameSelector_Achievements)
		mSuppressAchievementsClick = false;
#endif
	if (theId == GameSelector::GameSelector_Adventure || theId == GameSelector::GameSelector_Minigame ||
		theId == GameSelector::GameSelector_Puzzle || theId == GameSelector::GameSelector_Survival ||
		theId == GameSelector::GameSelector_Zombatar ||
		theId == GameSelector::GameSelector_RelayLobby || theId == GameSelector::GameSelector_RelayCloud)
		mApp->PlaySample(Sexy::SOUND_GRAVEBUTTON);
	else
		mApp->PlaySample(Sexy::SOUND_TAP);
}

void GameSelector::ClickedAdventure()
{
	if (mApp->IsTrialStageLocked() && (mLevel >= 25 || mApp->HasFinishedAdventure()))
	{
		if (mApp->LawnMessageBox(
			Dialogs::DIALOG_MESSAGE,
			"[REPLAY_LEVEL_HEADER]",
			"[REPLAY_LEVEL_BODY]",
			"[DIALOG_BUTTON_YES]",
			"[DIALOG_BUTTON_NO]",
			Dialog::BUTTONS_YES_NO) == Dialog::ID_NO)
			return;

		mApp->mPlayerInfo->mLevel = 24;
		mApp->mPlayerInfo->mFinishedAdventure = 0;
		const std::string aAdvSave = GetSavedGameName(GameMode::GAMEMODE_ADVENTURE, mApp->mPlayerInfo->mId);
		mApp->EraseFile(aAdvSave);
		RelayHexWarehouse::DeleteSoloBattleSnapshot(aAdvSave);
		mApp->EraseFile(GetLegacySavedGameName(GameMode::GAMEMODE_ADVENTURE, mApp->mPlayerInfo->mId));
	}

	mApp->mMusic->StopAllMusic();
	mApp->PlaySample(Sexy::SOUND_LOSEMUSIC);
	mStartingGame = true;
	mAdventureButton->SetDisabled(true);
	mMinigameButton->SetDisabled(true);
	mPuzzleButton->SetDisabled(true);
	mOptionsButton->SetDisabled(true);
	mQuitButton->SetDisabled(true);
	mHelpButton->SetDisabled(true);
	mChangeUserButton->SetDisabled(true);
	mStoreButton->SetDisabled(true);
	mAlmanacButton->SetDisabled(true);
	mSurvivalButton->SetDisabled(true);
	mZenGardenButton->SetDisabled(true);
	mZombatarButton->SetDisabled(true);
	mAchievementsButton->SetDisabled(true);
	mRelayLobbyButton->SetDisabled(true);
	mRelayCloudButton->SetDisabled(true);

	Reanimation* aHandReanim = mApp->AddReanimation(-70.0f, 10.0f, 0, ReanimationType::REANIM_ZOMBIE_HAND);
	if (!aHandReanim)
		return;
	aHandReanim->mLoopType = ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD;
	mHandReanimID = mApp->ReanimationGetID(aHandReanim);
	mApp->PlayFoley(FoleyType::FOLEY_DIRT_RISE);
	for (int i = 0; i < aHandReanim->mDefinition->mTracks.count; i++)
		if (!strncasecmp(aHandReanim->mDefinition->mTracks.tracks[i].mName, "rock", 4))
			aHandReanim->mTrackInstances[i].mIgnoreClipRect = true;
}

bool GameSelector::ShouldDoZenTuturialBeforeAdventure()
{
	return !mApp->HasFinishedAdventure() && mApp->mPlayerInfo->GetLevel() == 45 && mApp->mPlayerInfo->mNumPottedPlants == 0;
}

void GameSelector::ButtonDepress(int theId)
{
	if (mSlideCounter > 0)
		return;

	if (theId == GameSelector::GameSelector_Minigame && mMinigamesLocked)
	{
		mApp->LawnMessageBox(Dialogs::DIALOG_MESSAGE, "[MODE_LOCKED]", "[MINIGAME_LOCKED_MESSAGE]", "[DIALOG_BUTTON_OK]", "", Dialog::BUTTONS_FOOTER);
		return;
	}
	if (theId == GameSelector::GameSelector_Puzzle && mPuzzleLocked)
	{
		mApp->LawnMessageBox(Dialogs::DIALOG_MESSAGE, "[MODE_LOCKED]", "[PUZZLE_LOCKED_MESSAGE]", "[DIALOG_BUTTON_OK]", "", Dialog::BUTTONS_FOOTER);
		return;
	}
	if (theId == GameSelector::GameSelector_Survival && mSurvivalLocked)
	{
		mApp->LawnMessageBox(Dialogs::DIALOG_MESSAGE, "[MODE_LOCKED]", "[SURVIVAL_LOCKED_MESSAGE]", "[DIALOG_BUTTON_OK]", "", Dialog::BUTTONS_FOOTER);
		return;
	}

	switch (theId)
	{
	case GameSelector::GameSelector_Adventure:
		ClickedAdventure();
		break;
	case GameSelector::GameSelector_RelayLobby:
		mApp->ShowRelayLobby();
		break;
	case GameSelector::GameSelector_RelayCloud:
		mApp->ShowRelayCloudCenter();
		break;
	case GameSelector::GameSelector_Minigame:
		mApp->KillGameSelector();
		mApp->ShowChallengeScreen(ChallengePage::CHALLENGE_PAGE_CHALLENGE);
		break;
	case GameSelector::GameSelector_Puzzle:
		mApp->KillGameSelector();
		mApp->ShowChallengeScreen(ChallengePage::CHALLENGE_PAGE_PUZZLE);
		break;
	case GameSelector::GameSelector_Survival:
		mApp->KillGameSelector();
		mApp->ShowChallengeScreen(ChallengePage::CHALLENGE_PAGE_SURVIVAL);
		break;
	case GameSelector::GameSelector_Quit:
		mApp->ConfirmQuit();
		break;
	case GameSelector::GameSelector_Help:
		mApp->KillGameSelector();
		mApp->ShowAwardScreen(AwardType::AWARD_HELP_ZOMBIENOTE, false);
		break;
	case GameSelector::GameSelector_Options:
		mApp->DoNewOptions(true);
		break;
	case GameSelector::GameSelector_ChangeUser:
		mApp->DoUserDialog();
		break;
	case GameSelector::GameSelector_Store:
	{
		StoreScreen* aStore = mApp->ShowStoreScreen();
		aStore->WaitForResult(true);
		if (aStore->mGoToTreeNow)
		{
			mApp->KillGameSelector();
			mApp->PreNewGame(GameMode::GAMEMODE_TREE_OF_WISDOM, false);
		}
		else
			mApp->mMusic->MakeSureMusicIsPlaying(MusicTune::MUSIC_TUNE_TITLE_CRAZY_DAVE_MAIN_THEME);

		break;
	}
	case GameSelector::GameSelector_Almanac:
		mApp->DoAlmanacDialog()->WaitForResult(true);
		mApp->mMusic->MakeSureMusicIsPlaying(MusicTune::MUSIC_TUNE_TITLE_CRAZY_DAVE_MAIN_THEME);
		break;
	case GameSelector::GameSelector_ZenGarden:
		mApp->KillGameSelector();
		mApp->PreNewGame(GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN, false);
		if (ShouldDoZenTuturialBeforeAdventure())
			mApp->mZenGarden->SetupForZenTutorial();
		break;
	case GameSelector::GameSelector_Zombatar:
		ShowZombatarScreen();
		break;
	case GameSelector::GameSelector_Achievements:
#ifdef __ANDROID__
		if (std::exchange(mSuppressAchievementsClick, false))
			break;
#endif
		ShowAchievementsScreen();
		break;
	}
}

void GameSelector::AddPreviewProfiles()
{
	PlayerInfo* aProfile;

	aProfile = mApp->mProfileMgr->AddProfile("2 Night");
	if (aProfile)
	{
		aProfile->mLevel = 11;
		aProfile->SaveDetails();
	}

	aProfile = mApp->mProfileMgr->AddProfile("3 Pool");
	if (aProfile)
	{
		aProfile->mLevel = 21;
		aProfile->mHasUnlockedMinigames = 1;
		aProfile->mCoins = 400;
		aProfile->mPurchases[StoreItem::STORE_ITEM_PACKET_UPGRADE] = 1;
		aProfile->SaveDetails();
	}

	aProfile = mApp->mProfileMgr->AddProfile("4 Fog");
	if (aProfile)
	{
		aProfile->mLevel = 31;
		aProfile->mHasUnlockedMinigames = 1;
		aProfile->mHasUnlockedSurvivalMode = 1;
		aProfile->mPurchases[StoreItem::STORE_ITEM_PACKET_UPGRADE] = 2;
		aProfile->mPurchases[StoreItem::STORE_ITEM_POOL_CLEANER] = 1;
		aProfile->mCoins = 400;
		aProfile->SaveDetails();
	}

	aProfile = mApp->mProfileMgr->AddProfile("5 Roof");
	if (aProfile)
	{
		aProfile->mLevel = 41;
		aProfile->mHasUnlockedMinigames = 1;
		aProfile->mHasUnlockedPuzzleMode = 1;
		aProfile->mHasUnlockedSurvivalMode = 1;
		aProfile->mPurchases[StoreItem::STORE_ITEM_PACKET_UPGRADE] = 2;
		aProfile->mPurchases[StoreItem::STORE_ITEM_POOL_CLEANER] = 1;
		aProfile->mCoins = 500;
		aProfile->SaveDetails();
	}

	aProfile = mApp->mProfileMgr->AddProfile("Complete");
	if (aProfile)
	{
		aProfile->mLevel = 1;
		aProfile->mFinishedAdventure = 1;
		aProfile->mHasUnlockedMinigames = 1;
		aProfile->mHasUnlockedPuzzleMode = 1;
		aProfile->mHasUnlockedSurvivalMode = 1;
		aProfile->mPurchases[StoreItem::STORE_ITEM_PACKET_UPGRADE] = 2;
		aProfile->mPurchases[StoreItem::STORE_ITEM_POOL_CLEANER] = 1;
		aProfile->mPurchases[StoreItem::STORE_ITEM_ROOF_CLEANER] = 1;
		aProfile->mCoins = 1000;
		aProfile->SaveDetails();
	}

	aProfile = mApp->mProfileMgr->AddProfile("Full Unlock");
	if (aProfile)
	{
		aProfile->mLevel = 1;
		aProfile->mFinishedAdventure = 2;
		aProfile->AddCoins(50000);
		aProfile->mPurchases[StoreItem::STORE_ITEM_FERTILIZER] = PURCHASE_COUNT_OFFSET + 5;
		aProfile->mPurchases[StoreItem::STORE_ITEM_BUG_SPRAY] = PURCHASE_COUNT_OFFSET + 5;
		aProfile->mPurchases[StoreItem::STORE_ITEM_CHOCOLATE] = PURCHASE_COUNT_OFFSET + 5;
		aProfile->mPurchases[StoreItem::STORE_ITEM_TREE_FOOD] = PURCHASE_COUNT_OFFSET + 5;
		aProfile->mHasUnlockedMinigames = 1;
		aProfile->mHasUnlockedPuzzleMode = 1;
		aProfile->mPurchases[StoreItem::STORE_ITEM_PLANT_GATLINGPEA] = 1;
		aProfile->mPurchases[StoreItem::STORE_ITEM_PLANT_TWINSUNFLOWER] = 1;
		aProfile->mPurchases[StoreItem::STORE_ITEM_PLANT_GLOOMSHROOM] = 1;
		aProfile->mPurchases[StoreItem::STORE_ITEM_PLANT_CATTAIL] = 1;
		aProfile->mPurchases[StoreItem::STORE_ITEM_PLANT_WINTERMELON] = 1;
		aProfile->mPurchases[StoreItem::STORE_ITEM_PLANT_GOLD_MAGNET] = 1;
		aProfile->mPurchases[StoreItem::STORE_ITEM_PLANT_SPIKEROCK] = 1;
		aProfile->mPurchases[StoreItem::STORE_ITEM_PLANT_COBCANNON] = 1;
		aProfile->mPurchases[StoreItem::STORE_ITEM_PLANT_IMITATER] = 1;
		aProfile->mPurchases[StoreItem::STORE_ITEM_PACKET_UPGRADE] = 3;
		aProfile->mPurchases[StoreItem::STORE_ITEM_POOL_CLEANER] = 1;
		aProfile->mPurchases[StoreItem::STORE_ITEM_ROOF_CLEANER] = 1;
		aProfile->mPurchases[StoreItem::STORE_ITEM_PHONOGRAPH] = 1;
		aProfile->mPurchases[StoreItem::STORE_ITEM_GARDENING_GLOVE] = 1;
		aProfile->mPurchases[StoreItem::STORE_ITEM_MUSHROOM_GARDEN] = 1;
		aProfile->mPurchases[StoreItem::STORE_ITEM_WHEEL_BARROW] = 1;
		aProfile->mPurchases[StoreItem::STORE_ITEM_AQUARIUM_GARDEN] = 1;
		aProfile->mPurchases[StoreItem::STORE_ITEM_TREE_OF_WISDOM] = 1;

		aProfile->mChallengeRecords[static_cast<int>(GameMode::GAMEMODE_TREE_OF_WISDOM) - 1] = 1;
		for (int i = 1; i <= 100; i++)
			if (i != static_cast<int>(GameMode::GAMEMODE_TREE_OF_WISDOM) && i != static_cast<int>(GameMode::GAMEMODE_SCARY_POTTER_ENDLESS) &&
				i != static_cast<int>(GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_ENDLESS) && i != static_cast<int>(GameMode::GAMEMODE_SURVIVAL_ENDLESS_STAGE_3))
				aProfile->mChallengeRecords[i - 1] = 20;

		aProfile->SaveDetails();
	}
}

void GameSelector::SlideTo(int theX, int theY)
{
	if (mSlideCounter > 0)
		return;

	mSlideCounter = 75;
	mDestX = theX;
	mDestY = theY;
	mStartX = mX;
	mStartY = mY;
}

void GameSelector::ShowZombatarScreen()
{
	if (!mZombatarWidget)
		return;
	if (mApp->mPlayerInfo && !mApp->mPlayerInfo->mZombatarAccepted)
		mApp->ShowZombatarTOS();
	else
		mZombatarWidget->Open();
}

void GameSelector::ShowAchievementsScreen()
{
	SlideTo(0, -mApp->mHeight);
	mWidgetManager->SetFocus(mAchievementsWidget.get());
}
