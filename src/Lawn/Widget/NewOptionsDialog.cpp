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
#include "GameButton.h"
#include "../Cutscene.h"
#include "AlmanacDialog.h"
#include "../LawnCommon.h"
#include "../../LawnApp.h"
#include "../System/Music.h"
#include "../System/RelayClient.h"
#include "../../Resources.h"
#include "NewOptionsDialog.h"
#include "ShortcutDialog.h"
#include "MoreSettingsDialog.h"
#include "../../ConstEnums.h"
#include "../../PvzpLib/PvzpFoley.h"
#include "widget/Slider.h"
#include "widget/Checkbox.h"
#include "graphics/GLInterface.h"
#include "widget/WidgetManager.h"
#include "../../PvzpLib/PvzpStringFile.h"

using namespace Sexy;

#ifdef SEXY_DESKTOP_DISPLAY_MODES
namespace
{
std::string DisplayModeLabel(LawnApp& theApp, DisplayMode theMode)
{
	switch (theMode)
	{
	case DisplayMode::BorderlessFullscreen:
		return theApp.GetString("OPTIONS_DISPLAY_MODE_BORDERLESS", "Display: Borderless Fullscreen");
	case DisplayMode::ExclusiveFullscreen:
		return theApp.GetString("OPTIONS_DISPLAY_MODE_EXCLUSIVE", "Display: Exclusive Fullscreen");
	case DisplayMode::Windowed:
		return theApp.GetString("OPTIONS_DISPLAY_MODE_WINDOWED", "Display: Windowed");
	}
	return {};
}
}
#endif

NewOptionsDialog::NewOptionsDialog(LawnApp* theApp, bool theFromGameSelector) :
	Dialog(nullptr, nullptr, Dialogs::DIALOG_NEWOPTIONS, true, "Options", "", "", Dialog::BUTTONS_NONE)
{
	mApp = theApp;
	mFromGameSelector = theFromGameSelector;
	SetButtonTextColor(Color(255, 255, 100));
	mAlmanacButton = MakeButton(NewOptionsDialog::NewOptionsDialog_Almanac, this, "[VIEW_ALMANAC_BUTTON]");
	mRestartButton = MakeButton(NewOptionsDialog::NewOptionsDialog_Restart, this, "[RESTART_LEVEL]");
	if (mApp->mRelay)
		mRestartButton->SetDisabled(true);
	mBackToMainButton = MakeButton(NewOptionsDialog::NewOptionsDialog_MainMenu, this, "[MAIN_MENU_BUTTON]");
	if (mApp->IsRelayRoomMatch() && !mFromGameSelector)
	{
		const auto& aRoom = mApp->mRelay->GetRoom();
		mRestartButton->SetVisible(false);
		mAlmanacButton->SetVisible(false);
		if (aRoom.phase == 'P')
			mHideForSpectatingButton = MakeButton(NewOptionsDialog_HideForSpectating, this,
				mApp->GetString("RELAY_SPECTATOR_HIDE_MENU", "Hide Menu"));
		mBackToMainButton->SetLabel(aRoom.self == aRoom.host ? mApp->GetString("RELAY_DISSOLVE_ROOM", "Close Room")
			: mApp->GetString("RELAY_MATCH_ROOM_LEAVE", "Leave Room"));
	}

	mBackToGameButton = MakeNewButton(
		Dialog::ID_OK,
		this,
		"[BACK_TO_GAME]",
		nullptr,
		IMAGE_OPTIONS_BACKTOGAMEBUTTON0,
		IMAGE_OPTIONS_BACKTOGAMEBUTTON0,
		IMAGE_OPTIONS_BACKTOGAMEBUTTON2
	);
	mBackToGameButton->mTranslateX = 0;
	mBackToGameButton->mTranslateY = 0;
	mBackToGameButton->mTextOffsetX = -2;
	mBackToGameButton->mTextOffsetY = -5;
	mBackToGameButton->mTextDownOffsetX = 0;
	mBackToGameButton->mTextDownOffsetY = 1;
	mBackToGameButton->SetFont(FONT_DWARVENTODCRAFT36GREENINSET);
	mBackToGameButton->SetLabelColor(Color::White);
	mBackToGameButton->SetLabelHiliteColor(Color::White);
	mBackToGameButton->mHiliteFont = FONT_DWARVENTODCRAFT36BRIGHTGREENINSET;

	mMusicVolumeSlider = std::make_unique<Slider>(IMAGE_OPTIONS_SLIDERSLOT, IMAGE_OPTIONS_SLIDERKNOB2, NewOptionsDialog::NewOptionsDialog_MusicVolume, this);
	double aMusicVolume = theApp->GetMusicVolume();
	aMusicVolume = std::max(0.0, std::min(1.0, aMusicVolume));
	mMusicVolumeSlider->SetValue(aMusicVolume);

	mSfxVolumeSlider = std::make_unique<Slider>(IMAGE_OPTIONS_SLIDERSLOT, IMAGE_OPTIONS_SLIDERKNOB2, NewOptionsDialog::NewOptionsDialog_SoundVolume, this);
	mSfxVolumeSlider->SetValue(theApp->GetSfxVolume() / 0.65);

#ifdef SEXY_DESKTOP_DISPLAY_MODES
	mDisplayModeButton = MakeButton(NewOptionsDialog_DisplayMode, this, DisplayModeLabel(*mApp, mApp->GetDisplayMode()));
#else
	mFullscreenCheckbox = MakeNewCheckbox(NewOptionsDialog::NewOptionsDialog_Fullscreen, this, !theApp->mIsWindowed);
#endif
	mHardwareAccelerationCheckbox = MakeNewCheckbox(NewOptionsDialog::NewOptionsDialog_HardwareAcceleration, this, theApp->Is3DAccelerated());
	mSharpenCheckbox = MakeNewCheckbox(NewOptionsDialog_Sharpen, this, theApp->mGLInterface->mSharpenTextures);

	if (mFromGameSelector)
	{
		mRestartButton->SetVisible(false);
		mMoreSettingsButton = MakeButton(NewOptionsDialog_MoreSettings, this, mApp->GetString("MORE_SETTINGS_TITLE", "More Settings"));
		mShortcutsButton = MakeButton(NewOptionsDialog_Shortcuts, this, mApp->GetString("SHORTCUTS_BUTTON", "Shortcuts"));
		mBackToGameButton->SetLabel("[DIALOG_BUTTON_OK]");
		if (mApp->HasFinishedAdventure() && !mApp->IsTrialStageLocked())
		{
			mBackToMainButton->SetLabel("[CREDITS]");
		}
		else
		{
			mBackToMainButton->SetVisible(false);
		}
	}

	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ICE ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN ||
		mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM)
	{
		mRestartButton->SetVisible(false);
	}
	if (mApp->mGameScene == GameScenes::SCENE_LEVEL_INTRO && !mApp->mBoard->mCutScene->IsSurvivalRepick())
	{
		mRestartButton->SetVisible(false);
	}
	if (!mApp->CanShowAlmanac() ||
		mApp->mGameScene == GameScenes::SCENE_LEVEL_INTRO ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN ||
		mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM ||
		mFromGameSelector)
	{
		mAlmanacButton->SetVisible(false);
	}
}

NewOptionsDialog::~NewOptionsDialog() = default;

#ifdef SEXY_DESKTOP_DISPLAY_MODES
void NewOptionsDialog::RefreshDisplayModeLabel()
{
	mExclusiveUnavailable = false;
	mDisplayModeButton->SetLabel(DisplayModeLabel(*mApp, mApp->GetDisplayMode()));
	mDisplayModeButton->MarkDirty();
}
#endif

int NewOptionsDialog::GetPreferredHeight([[maybe_unused]] int theWidth)
{
	return IMAGE_OPTIONS_MENUBACK->mHeight;
}

void NewOptionsDialog::AddedToManager(Sexy::WidgetManager* theWidgetManager)
{
	Dialog::AddedToManager(theWidgetManager);
	AddWidget(mAlmanacButton.get());
	AddWidget(mRestartButton.get());
	AddWidget(mBackToMainButton.get());
	AddWidget(mMusicVolumeSlider.get());
	AddWidget(mSfxVolumeSlider.get());
	AddWidget(mHardwareAccelerationCheckbox.get());
#ifdef SEXY_DESKTOP_DISPLAY_MODES
	AddWidget(mDisplayModeButton.get());
#else
	AddWidget(mFullscreenCheckbox.get());
#endif
	AddWidget(mSharpenCheckbox.get());
	AddWidget(mBackToGameButton.get());
	if (mHideForSpectatingButton)
		AddWidget(mHideForSpectatingButton.get());
	if (mMoreSettingsButton)
		AddWidget(mMoreSettingsButton.get());
	if (mShortcutsButton)
		AddWidget(mShortcutsButton.get());
}

void NewOptionsDialog::RemovedFromManager(Sexy::WidgetManager* theWidgetManager)
{
	Dialog::RemovedFromManager(theWidgetManager);
	RemoveWidget(mAlmanacButton.get());
	RemoveWidget(mMusicVolumeSlider.get());
	RemoveWidget(mSfxVolumeSlider.get());
#ifdef SEXY_DESKTOP_DISPLAY_MODES
	RemoveWidget(mDisplayModeButton.get());
#else
	RemoveWidget(mFullscreenCheckbox.get());
#endif
	RemoveWidget(mSharpenCheckbox.get());
	RemoveWidget(mHardwareAccelerationCheckbox.get());
	RemoveWidget(mBackToMainButton.get());
	RemoveWidget(mBackToGameButton.get());
	RemoveWidget(mRestartButton.get());
	if (mHideForSpectatingButton)
		RemoveWidget(mHideForSpectatingButton.get());
	if (mMoreSettingsButton)
		RemoveWidget(mMoreSettingsButton.get());
	if (mShortcutsButton)
		RemoveWidget(mShortcutsButton.get());
}

void NewOptionsDialog::Resize(int theX, int theY, int theWidth, int theHeight)
{
	Dialog::Resize(theX, theY, theWidth, theHeight);
	mMusicVolumeSlider->Resize(199, 108, 135, 29);
	mSfxVolumeSlider->Resize(199, 137, 135, 29);

	constexpr int aCheckboxX = 283;
	constexpr int aCheckboxWidth = 46;
	const int aCheckboxHeight = std::max(IMAGE_OPTIONS_CHECKBOX0->GetHeight(), IMAGE_OPTIONS_CHECKBOX1->GetHeight());
	mHardwareAccelerationCheckbox->Resize(aCheckboxX, 169, aCheckboxWidth, aCheckboxHeight);
#ifdef SEXY_DESKTOP_DISPLAY_MODES
	mSharpenCheckbox->Resize(aCheckboxX, 169 + aCheckboxHeight, aCheckboxWidth, aCheckboxHeight);
	const int aDisplayModeWidth = std::max({
		GetStoneButtonWidth(250, DisplayModeLabel(*mApp, DisplayMode::Windowed)),
		GetStoneButtonWidth(250, DisplayModeLabel(*mApp, DisplayMode::BorderlessFullscreen)),
		GetStoneButtonWidth(250, DisplayModeLabel(*mApp, DisplayMode::ExclusiveFullscreen))});
	mDisplayModeButton->Resize((IMAGE_OPTIONS_MENUBACK->mWidth - aDisplayModeWidth) / 2,
		169 + 2 * aCheckboxHeight + 4, aDisplayModeWidth, IMAGE_BUTTON_LEFT->mHeight);
#else
	mFullscreenCheckbox->Resize(aCheckboxX, 169 + aCheckboxHeight, aCheckboxWidth, aCheckboxHeight);
	mSharpenCheckbox->Resize(aCheckboxX, 169 + 2 * aCheckboxHeight, aCheckboxWidth, aCheckboxHeight);
#endif

#ifdef SEXY_DESKTOP_DISPLAY_MODES
	constexpr int aFirstActionY = 300;
	constexpr int aSecondActionY = 347;
	constexpr int aBackToGameY = 394;
#else
	constexpr int aFirstActionY = 286;
	constexpr int aSecondActionY = 334;
	constexpr int aBackToGameY = 381;
#endif
	constexpr int aWideButtonX = 107;
	constexpr int aWideButtonWidth = 209;
	constexpr int anActionHeight = 46;
	if (mAlmanacButton->mVisible && mRestartButton->mVisible)
	{
		mAlmanacButton->Resize(71, aFirstActionY, 138, anActionHeight);
		mRestartButton->Resize(214, aFirstActionY, 138, anActionHeight);
	}
	else
	{
		mAlmanacButton->Resize(aWideButtonX, aFirstActionY, aWideButtonWidth, anActionHeight);
		mRestartButton->Resize(aWideButtonX, aFirstActionY, aWideButtonWidth, anActionHeight);
	}

	if (mHideForSpectatingButton)
		mHideForSpectatingButton->Resize(aWideButtonX, aFirstActionY, aWideButtonWidth, anActionHeight);
	if (mMoreSettingsButton && mShortcutsButton)
	{
		constexpr int aGap = 6;
		const int aMaxPairWidth = IMAGE_OPTIONS_MENUBACK->mWidth - 96;
		int aLeftW = GetStoneButtonWidth(138, mMoreSettingsButton->mLabel);
		int aRightW = GetStoneButtonWidth(138, mShortcutsButton->mLabel);
		if (aLeftW + aRightW + aGap > aMaxPairWidth)
		{
			const int aHalf = (aMaxPairWidth - aGap) / 2;
			aLeftW = std::min(aLeftW, aHalf);
			aRightW = std::min(aRightW, aHalf);
		}
		const int aStartX = (IMAGE_OPTIONS_MENUBACK->mWidth - (aLeftW + aRightW + aGap)) / 2;
		mMoreSettingsButton->Resize(aStartX, aFirstActionY, aLeftW, anActionHeight);
		mShortcutsButton->Resize(aStartX + aLeftW + aGap, aFirstActionY, aRightW, anActionHeight);
	}
	else if (mShortcutsButton)
		mShortcutsButton->Resize(aWideButtonX, aFirstActionY, aWideButtonWidth, anActionHeight);
	const bool aHasFirstAction = mAlmanacButton->mVisible || mRestartButton->mVisible ||
		mHideForSpectatingButton || mMoreSettingsButton || mShortcutsButton;
	mBackToMainButton->Resize(aWideButtonX, aHasFirstAction ? aSecondActionY : aFirstActionY,
		aWideButtonWidth, anActionHeight);
	mBackToGameButton->Resize(30, aBackToGameY, mBackToGameButton->mWidth, mBackToGameButton->mHeight);
}

void NewOptionsDialog::Draw(Sexy::Graphics* g)
{
	g->DrawImage(IMAGE_OPTIONS_MENUBACK, 0, 0);

	const Color aTextColor(107, 109, 145);
	const int aSliderLabelsX = mApp->GetInteger("OPTION_DLG_SLIDER_LABELS_OFFSET_X", 186);
	const int aCheckboxLabelsX = mApp->GetInteger("OPTION_DLG_CHECKBOX_LABELS_OFFSET_X", 274);
	const float aFontScale = static_cast<float>(mApp->GetDouble("OPTION_DLG_LABEL_FONT_SCALE", 1.0));

	// Keep the alignment point fixed when a localization uses a smaller font scale.
	auto drawLabel = [&](std::string_view theKey, std::string_view theDefault, int theX, const Widget& theControl)
	{
		const int aBaseline = theControl.mY + theControl.mHeight / 2 + 5;
		Graphics aLabel(*g);
		if (aFontScale != 1.0f)
			aLabel.SetScale(aFontScale, aFontScale, static_cast<float>(theX + aLabel.mTransX),
				static_cast<float>(aBaseline + aLabel.mTransY));
		PvzpDrawString(&aLabel, mApp->GetString(theKey, theDefault), theX, aBaseline,
			FONT_DWARVENTODCRAFT18, aTextColor, DS_ALIGN_RIGHT);
	};
	drawLabel("OPTIONS_MUSIC_LABEL", "Music", aSliderLabelsX, *mMusicVolumeSlider);
	drawLabel("OPTIONS_SOUNDFX", "Sound FX", aSliderLabelsX, *mSfxVolumeSlider);
	drawLabel("OPTIONS_3D_ACCELERATION", "3D Acceleration", aCheckboxLabelsX, *mHardwareAccelerationCheckbox);
#ifndef SEXY_DESKTOP_DISPLAY_MODES
	drawLabel("OPTIONS_FULL_SCREEN", "Full Screen", aCheckboxLabelsX, *mFullscreenCheckbox);
#endif
	drawLabel("OPTIONS_SHARPEN", "Image Sharpening", aCheckboxLabelsX, *mSharpenCheckbox);
}

void NewOptionsDialog::SliderVal(int theId, double theVal)
{
	switch (theId)
	{
	case NewOptionsDialog::NewOptionsDialog_MusicVolume:
		mApp->SetMusicVolume(theVal);
		mApp->mSoundSystem->RehookupSoundWithMusicVolume();
		if (!mMusicVolumeSlider->mDragging && !mApp->mRecordingDemoBuffer && !mApp->mPlayingDemoBuffer)
			mApp->SaveAudioVolumes();
		break;

	case NewOptionsDialog::NewOptionsDialog_SoundVolume:
		mApp->SetSfxVolume(theVal * 0.65);
		mApp->mSoundSystem->RehookupSoundWithMusicVolume();
		if (!mSfxVolumeSlider->mDragging)
		{
			if (!mApp->mRecordingDemoBuffer && !mApp->mPlayingDemoBuffer)
				mApp->SaveAudioVolumes();
			mApp->PlaySample(SOUND_BUTTONCLICK);
		}
		break;
	}
}

void NewOptionsDialog::CheckboxChecked(int theId, bool checked)
{
	switch (theId)
	{
#ifndef SEXY_DESKTOP_DISPLAY_MODES
	case NewOptionsDialog::NewOptionsDialog_Fullscreen:
		if (!checked && mApp->mForceFullscreen)
		{
			mApp->DoDialog(
				Dialogs::DIALOG_COLORDEPTH_EXP,
				true,
				mApp->GetString("NO_WINDOWED_MODE", "No Windowed Mode"),
				mApp->GetString("INVALID_WINDOWS_MODE",
					"Windowed mode is only available if your desktop was running in either\n"
					"16 bit or 32 bit color mode when you started the game.\n\n"
					"If you'd like to run in Windowed mode then you need to quit the game and switch your desktop to 16 or 32 bit color mode."),
				"[DIALOG_BUTTON_OK]",
				Dialog::BUTTONS_FOOTER
			);

			mFullscreenCheckbox->SetChecked(true, false);
		}
		break;
#endif

	case NewOptionsDialog_Sharpen:
		if (mApp->mPlayingDemoBuffer)
		{
			mSharpenCheckbox->SetChecked(mApp->mGLInterface->mSharpenTextures, false);
			break;
		}
		if (mApp->mClientSettings.SaveSharpenMode(checked ? ClientSettings::SharpenMode::On : ClientSettings::SharpenMode::Off))
		{
			mApp->mGLInterface->mSharpenTextures = checked;
			mApp->mWidgetManager->MarkAllDirty();
		}
		else
		{
			mSharpenCheckbox->SetChecked(mApp->mGLInterface->mSharpenTextures, false);
			mApp->DoDialog(Dialogs::DIALOG_INFO, true, mApp->GetString("DIALOG_WARNING", "Warning"),
				mApp->GetString("OPTIONS_SHARPEN_SAVE_ERROR", "Could not save image sharpening. Check write access to the save folder."),
				"[DIALOG_BUTTON_OK]", Dialog::BUTTONS_FOOTER);
		}
		break;

	case NewOptionsDialog::NewOptionsDialog_HardwareAcceleration:
		if (checked)
		{
			if (!mApp->Is3DAccelerationSupported())
			{
				mHardwareAccelerationCheckbox->SetChecked(false, false);
				mApp->DoDialog(
					Dialogs::DIALOG_INFO,
					true,
					mApp->GetString("NOT_SUPPORTED", "Not Supported"),
					mApp->GetString("HARDWARE_ACCELERATION_NOT_SUPPORTED",
						"Hardware Acceleration cannot be enabled on this computer.\n\n"
						"Your video card does not\n"
						"meet the minimum requirements\n"
						"for this game."),
					"[DIALOG_BUTTON_OK]",
					Dialog::BUTTONS_FOOTER
				);
			}
			else if (!mApp->Is3DAccelerationRecommended())
			{
				mApp->DoDialog(
					Dialogs::DIALOG_INFO,
					true,
					mApp->GetString("DIALOG_WARNING", "Warning"),
					mApp->GetString("SLOW_PERFORMANCE",
						"Your video card may not fully support this feature.\n\n"
						"If you experience slower performance, please disable Hardware Acceleration."),
					"[DIALOG_BUTTON_OK]",
					Dialog::BUTTONS_FOOTER
				);
			}
		}
		break;
	}
}

void NewOptionsDialog::KeyDown(Sexy::KeyCode theKey)
{
	if (mApp->mBoard)
	{
		mApp->mBoard->DoTypingCheck(theKey);
	}

	if (theKey == KeyCode::KEYCODE_SPACE || theKey == KeyCode::KEYCODE_RETURN ||
		(mApp->mRelay && theKey == KeyCode::KEYCODE_F7))
	{
		Dialog::ButtonDepress(Dialog::ID_OK);
	}
	else if (theKey == KeyCode::KEYCODE_ESCAPE)
	{
		Dialog::ButtonDepress(Dialog::ID_CANCEL);
	}
}

void NewOptionsDialog::ButtonPress([[maybe_unused]] int theId)
{
	mApp->PlaySample(SOUND_GRAVEBUTTON);
}

void NewOptionsDialog::ButtonDepress(int theId)
{
	Dialog::ButtonDepress(theId);

	switch (theId)
	{
#ifdef SEXY_DESKTOP_DISPLAY_MODES
	case NewOptionsDialog_DisplayMode:
		switch (mApp->GetDisplayMode())
		{
		case DisplayMode::Windowed:
			mApp->SetDisplayMode(DisplayMode::BorderlessFullscreen);
			break;
		case DisplayMode::BorderlessFullscreen:
			if (mExclusiveUnavailable)
			{
				mApp->SetDisplayMode(DisplayMode::Windowed);
			}
			else
			{
				mApp->SetDisplayMode(DisplayMode::ExclusiveFullscreen);
				mExclusiveUnavailable = mApp->GetDisplayMode() == DisplayMode::BorderlessFullscreen;
			}
			break;
		case DisplayMode::ExclusiveFullscreen:
			mApp->SetDisplayMode(DisplayMode::Windowed);
			break;
		}
		return;
#endif
	case NewOptionsDialog_MoreSettings:
	{
		if (mApp->GetDialog(DIALOG_MORE_SETTINGS))
			return;
		auto* aDialog = new MoreSettingsDialog(mApp);
		mApp->CenterDialog(aDialog, aDialog->mWidth, aDialog->mHeight);
		mApp->AddDialog(DIALOG_MORE_SETTINGS, aDialog);
		mApp->mWidgetManager->SetFocus(aDialog);
		return;
	}
	case NewOptionsDialog_Shortcuts:
	{
		if (mApp->GetDialog(DIALOG_CLIENT_SHORTCUTS))
			return;
		auto* aDialog = new ShortcutDialog(mApp);
		mApp->CenterDialog(aDialog, 748, 552);
		mApp->AddDialog(DIALOG_CLIENT_SHORTCUTS, aDialog);
		mApp->mWidgetManager->SetFocus(aDialog);
		return;
	}
	case NewOptionsDialog_HideForSpectating:
		mApp->HideRelayOptions();
		return;
	case NewOptionsDialog::NewOptionsDialog_Almanac:
	{
		AlmanacDialog* aDialog = mApp->DoAlmanacDialog(SeedType::SEED_NONE, ZombieType::ZOMBIE_INVALID);
		aDialog->WaitForResult(true);
		break;
	}

	case NewOptionsDialog::NewOptionsDialog_MainMenu:
	{
		if (mFromGameSelector)
		{
			mApp->KillNewOptionsDialog();
			mApp->KillGameSelector();
			mApp->ShowAwardScreen(AwardType::AWARD_CREDITS_ZOMBIENOTE, false);
		}
		else if (mApp->mRelay || (mApp->mBoard && mApp->mBoard->NeedSaveGame()))
		{
			mApp->DoConfirmBackToMain();
		}
		else if (mApp->mBoard && mApp->mBoard->mCutScene && mApp->mBoard->mCutScene->IsSurvivalRepick())
		{
			mApp->DoConfirmBackToMain();
		}
		else
		{
			mApp->mBoardResult = BoardResult::BOARDRESULT_QUIT;
			mApp->DoBackToMain();
		}
		break;
	}

	case NewOptionsDialog::NewOptionsDialog_Restart:
	{
		if (mApp->mRelay)
			break;
		if (mApp->mBoard)
		{
			std::string aDialogTitle;
			std::string aDialogMessage;
			if (mApp->IsPuzzleMode())
			{
				aDialogTitle = "[RESTART_PUZZLE_HEADER]";
				aDialogMessage = "[RESTART_PUZZLE_BODY]";
			}
			else if (mApp->IsChallengeMode())
			{
				aDialogTitle = "[RESTART_CHALLENGE_HEADER]";
				aDialogMessage = "[RESTART_CHALLENGE_BODY]";
			}
			else if (mApp->IsSurvivalMode())
			{
				aDialogTitle = "[RESTART_SURVIVAL_HEADER]";
				aDialogMessage = "[RESTART_SURVIVAL_BODY]";
			}
			else
			{
				aDialogTitle = "[RESTART_LEVEL_HEADER]";
				aDialogMessage = "[RESTART_LEVEL_BODY]";
			}

			LawnDialog* aDialog = (LawnDialog*)mApp->DoDialog(Dialogs::DIALOG_CONFIRM_RESTART, true, aDialogTitle, aDialogMessage, "", Dialog::BUTTONS_YES_NO);
			aDialog->mLawnYesButton->mLabel = mApp->GetString("RESTART_LABEL", "RESTART");
			aDialog->mLawnNoButton->mLabel = PvzpStringTranslate("[DIALOG_BUTTON_CANCEL]");

			if (aDialog->WaitForResult(true) == Dialog::ID_YES)
			{
				mApp->mMusic->StopAllMusic();
				mApp->mSoundSystem->CancelPausedFoley();
				mApp->KillNewOptionsDialog();
				mApp->mBoardResult = BoardResult::BOARDRESULT_RESTART;
				mApp->mSawYeti = mApp->mBoard->mKilledYeti;
				mApp->PreNewGame(mApp->mGameMode, false);
			}
		}
		break;
	}

	case NewOptionsDialog::NewOptionsDialog_Update:
		mApp->CheckForUpdates();
		break;
	}
}
