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
#include "../System/BattleLighting.h"
#include "../System/Chat.h"
#include "../System/RelayClient.h"
#include "../../Resources.h"
#include "NewOptionsDialog.h"
#include "ShortcutDialog.h"
#include "../../ConstEnums.h"
#include "../../PvzpLib/PvzpFoley.h"
#include "widget/Slider.h"
#include "widget/Checkbox.h"
#include "graphics/GLInterface.h"
#include "widget/WidgetManager.h"
#include "../../PvzpLib/PvzpStringFile.h"
#include <algorithm>
#include <vector>

using namespace Sexy;

namespace
{
constexpr int kWidenedDialogWidth = 640;
constexpr int kSingleRowDialogHeight = 546;
constexpr int kTwoRowDialogHeight = 580;

constexpr int kLeftColCenterX = 192;
constexpr int kRightColCenterX = 446;
constexpr int kRightLabelX = 334;
constexpr int kRightCheckboxX = 510;
constexpr int kRightStartY = 136;

enum class FeatureOptionKind : uint8_t
{
	Bool,
	LightingMode,
};

struct FeatureOptionDef
{
	const char* key;
	const char* fallback;
	FeatureOptionKind kind;
	bool ClientSettings::* boolField;
	bool defaultBoolValue;
};

constexpr std::array<FeatureOptionDef, NewOptionsDialog::kFeatureOptionCount> kFeatureOptions = {{
	{"MORE_SETTINGS_HEALTH_BARS", "Plant & Zombie HP", FeatureOptionKind::Bool, &ClientSettings::mShowHealthBars, true},
	{"MORE_SETTINGS_ELEMENT_TOOLTIP", "Element Gauge & Tooltips", FeatureOptionKind::Bool, &ClientSettings::mShowElementAndTooltip, true},
	{"MORE_SETTINGS_ALWAYS_PLANT_BADGE", "Always Show Plant Info Badge", FeatureOptionKind::Bool, &ClientSettings::mAlwaysShowPlantInfoBadge, false},
	{"MORE_SETTINGS_SWIPE_COLLECT", "Swipe Collect Sun & Coins", FeatureOptionKind::Bool, &ClientSettings::mSwipeCollectCoins, true},
	{"MORE_SETTINGS_REDUCE_EFFECTS", "Reduce High-Wave Effects", FeatureOptionKind::Bool, &ClientSettings::mReduceHighWaveEffects, false},
	{"MORE_SETTINGS_COOP_CURSOR", "Show Co-op Partner Cursor", FeatureOptionKind::Bool, &ClientSettings::mShowCoopPartnerCursor, true},
	{"MORE_SETTINGS_INGAME_CHAT", "Show In-Game Chat", FeatureOptionKind::Bool, &ClientSettings::mShowInGameChat, true},
	{"MORE_SETTINGS_USE_QQ_AVATAR", "Use QQ Avatar", FeatureOptionKind::Bool, &ClientSettings::mUseQqAvatar, true},
	{"MORE_SETTINGS_LIGHTING", "Lighting Effects", FeatureOptionKind::LightingMode, nullptr, true},
}};

constexpr int kRightScrollbarX = 554;
constexpr int kRightScrollbarW = 8;
constexpr int kRightScrollbarGap = 9;
constexpr int kRightButtonTopGap = 8;
constexpr int kRightBottomPadding = 6;
constexpr int kRightMinThumbH = 24;
constexpr int kRightDragThreshold = 8;

int AlignStoneButtonWidthDown(int theMaxWidth)
{
	const int aCapWidth = IMAGE_BUTTON_LEFT->mWidth + IMAGE_BUTTON_RIGHT->mWidth;
	const int aTileWidth = std::max(1, IMAGE_BUTTON_MIDDLE->mWidth);
	if (theMaxWidth <= aCapWidth)
		return aCapWidth;
	const int aTiles = (theMaxWidth - aCapWidth) / aTileWidth;
	return aCapWidth + aTiles * aTileWidth;
}

void LayoutStoneButtonRow(const std::vector<LawnStoneButton*>& theButtons, int theCenterX, int theY, int theHeight, int theMaxRowWidth, int theMinButtonWidth)
{
	if (theButtons.empty())
		return;

	constexpr int aGap = 8;
	const int aCount = static_cast<int>(theButtons.size());
	std::vector<int> aWidths;
	aWidths.reserve(theButtons.size());

	int aTotalWidth = aGap * (aCount - 1);
	for (LawnStoneButton* aBtn : theButtons)
	{
		const int aW = GetStoneButtonWidth(theMinButtonWidth, aBtn->mLabel);
		aWidths.push_back(aW);
		aTotalWidth += aW;
	}

	if (aTotalWidth > theMaxRowWidth)
	{
		const int aPerBtnMax = AlignStoneButtonWidthDown((theMaxRowWidth - aGap * (aCount - 1)) / aCount);
		aTotalWidth = aGap * (aCount - 1);
		for (int& aW : aWidths)
		{
			aW = std::min(aW, aPerBtnMax);
			aTotalWidth += aW;
		}
	}

	int aX = theCenterX - aTotalWidth / 2;
	for (size_t i = 0; i < theButtons.size(); ++i)
	{
		theButtons[i]->Resize(aX, theY, aWidths[i], theHeight);
		aX += aWidths[i] + aGap;
	}
}

void DrawHorizontalThreeSliceBand(Graphics* g, Image* theImage, int theSrcY, int theSrcH, int theDstY, int theDstH, int theDstW, int theSideL, int theSideR)
{
	const int aSrcW = theImage->mWidth;
	const int aMidSrcW = aSrcW - theSideL - theSideR;
	const int aMidDstW = theDstW - theSideL - theSideR;
	if (theSrcH <= 0 || theDstH <= 0)
		return;

	g->DrawImage(theImage, Rect(0, theDstY, theSideL, theDstH), Rect(0, theSrcY, theSideL, theSrcH));
	g->DrawImage(theImage, Rect(theSideL, theDstY, aMidDstW, theDstH), Rect(theSideL, theSrcY, aMidSrcW, theSrcH));
	g->DrawImage(theImage, Rect(theDstW - theSideR, theDstY, theSideR, theDstH), Rect(aSrcW - theSideR, theSrcY, theSideR, theSrcH));
}

void DrawWidenedMenuBack(Graphics* g, Image* theImage, int theDstW, int theDstH)
{
	const int aSrcW = theImage->mWidth;
	const int aSrcH = theImage->mHeight;
	if (theDstW <= aSrcW && theDstH <= aSrcH)
	{
		g->DrawImage(theImage, 0, 0);
		return;
	}

	constexpr int aTopH = 106;
	constexpr int aSideL = 74;
	constexpr int aSideR = 74;
	constexpr int aBridgeSrcW = 8;
	constexpr int aVMidTop = 240;
	constexpr int aVMidBot = 330;

	if (aSrcW <= aSideL + aSideR + aBridgeSrcW || aSrcH <= aVMidBot)
	{
		g->DrawImage(theImage, Rect(0, 0, theDstW, theDstH), Rect(0, 0, aSrcW, aSrcH));
		return;
	}

	// 1. Top band (skull & engraved title): keep center unstretched, bridge left/right stone edges.
	const int aBadgeW = aSrcW - aSideL - aSideR;
	const int aBadgeDstX = (theDstW - aBadgeW) / 2;
	const int aLeftBridgeW = std::max(0, aBadgeDstX - aSideL);
	const int aRightBridgeX = aBadgeDstX + aBadgeW;
	const int aRightBridgeW = std::max(0, (theDstW - aSideR) - aRightBridgeX);

	g->DrawImage(theImage, Rect(0, 0, aSideL, aTopH), Rect(0, 0, aSideL, aTopH));
	if (aLeftBridgeW > 0)
		g->DrawImage(theImage, Rect(aSideL, 0, aLeftBridgeW, aTopH), Rect(aSideL - 6, 0, aBridgeSrcW, aTopH));
	g->DrawImage(theImage, Rect(aBadgeDstX, 0, aBadgeW, aTopH), Rect(aSideL, 0, aBadgeW, aTopH));
	if (aRightBridgeW > 0)
		g->DrawImage(theImage, Rect(aRightBridgeX, 0, aRightBridgeW, aTopH), Rect(aSrcW - aSideR - 2, 0, aBridgeSrcW, aTopH));
	g->DrawImage(theImage, Rect(theDstW - aSideR, 0, aSideR, aTopH), Rect(aSrcW - aSideR, 0, aSideR, aTopH));

	// 2. Body & stone base: horizontal 3-slice, with optional vertical mid-slate extension.
	const int aExtraH = std::max(0, theDstH - aSrcH);
	if (aExtraH == 0)
	{
		DrawHorizontalThreeSliceBand(g, theImage, aTopH, aSrcH - aTopH, aTopH, aSrcH - aTopH, theDstW, aSideL, aSideR);
	}
	else
	{
		DrawHorizontalThreeSliceBand(g, theImage, aTopH, aVMidTop - aTopH, aTopH, aVMidTop - aTopH, theDstW, aSideL, aSideR);
		DrawHorizontalThreeSliceBand(g, theImage, aVMidTop, aVMidBot - aVMidTop, aVMidTop, (aVMidBot - aVMidTop) + aExtraH, theDstW, aSideL, aSideR);
		DrawHorizontalThreeSliceBand(g, theImage, aVMidBot, aSrcH - aVMidBot, aVMidBot + aExtraH, aSrcH - aVMidBot, theDstW, aSideL, aSideR);
	}
}

void DrawFittedString(Graphics* g, const std::string& theText, int theX, int theBaselineY, int theMaxWidth,
	_Font* theFont, const Color& theColor, DrawStringJustification theJustify, float theBaseScale)
{
	if (theText.empty() || !theFont)
		return;
	const int aRawWidth = theFont->StringWidth(theText);
	float aScale = theBaseScale;
	if (aRawWidth > 0 && theMaxWidth > 0 && static_cast<float>(aRawWidth) * aScale > static_cast<float>(theMaxWidth))
		aScale = static_cast<float>(theMaxWidth) / static_cast<float>(aRawWidth);

	Graphics aDraw(*g);
	if (aScale < 0.999f || aScale > 1.001f)
		aDraw.SetScale(aScale, aScale, static_cast<float>(theX + aDraw.mTransX),
			static_cast<float>(theBaselineY + aDraw.mTransY));
	PvzpDrawString(&aDraw, theText, theX, theBaselineY, theFont, theColor, theJustify);
}

#ifdef SEXY_DESKTOP_DISPLAY_MODES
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
#endif

std::string LightingModeLabel(LawnApp& theApp, ClientSettings::LightingMode theMode)
{
	const std::string aTitle = theApp.GetString("MORE_SETTINGS_LIGHTING", "Lighting");
	const std::string aSep = theApp.GetString("MORE_SETTINGS_LIGHTING_SEP", ": ");
	std::string aValue;
	switch (theMode)
	{
	case ClientSettings::LightingMode::Full:
		aValue = theApp.GetString("MORE_SETTINGS_LIGHTING_FULL", "Full");
		break;
	case ClientSettings::LightingMode::Light:
		aValue = theApp.GetString("MORE_SETTINGS_LIGHTING_LIGHT", "Light");
		break;
	case ClientSettings::LightingMode::Off:
	default:
		aValue = theApp.GetString("MORE_SETTINGS_LIGHTING_OFF", "Off");
		break;
	}
	return aTitle + aSep + aValue;
}
} // namespace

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

	mShortcutsButton = MakeButton(NewOptionsDialog_Shortcuts, this, mApp->GetString("SHORTCUTS_BUTTON", "Shortcuts"));
	mResetDefaultsButton = MakeButton(NewOptionsDialog_ResetDefaults, this, mApp->GetString("OPTIONS_RESET_DEFAULTS", "Reset Defaults"));

	if (mFromGameSelector)
	{
		mRestartButton->SetVisible(false);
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

int NewOptionsDialog::GetPreferredWidth() const
{
	return std::max(IMAGE_OPTIONS_MENUBACK->mWidth, kWidenedDialogWidth);
}

bool NewOptionsDialog::HasInGameActionRow() const
{
	return !mFromGameSelector &&
		(mAlmanacButton->mVisible || mRestartButton->mVisible || mHideForSpectatingButton || mBackToMainButton->mVisible);
}

int NewOptionsDialog::GetPreferredHeight([[maybe_unused]] int theWidth)
{
	const int aTargetHeight = HasInGameActionRow() ? kTwoRowDialogHeight : kSingleRowDialogHeight;
	return std::max(IMAGE_OPTIONS_MENUBACK->mHeight, aTargetHeight);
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
	if (mShortcutsButton)
		AddWidget(mShortcutsButton.get());
	if (mResetDefaultsButton)
		AddWidget(mResetDefaultsButton.get());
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
	if (mShortcutsButton)
		RemoveWidget(mShortcutsButton.get());
	if (mResetDefaultsButton)
		RemoveWidget(mResetDefaultsButton.get());
}

void NewOptionsDialog::Resize(int theX, int theY, int theWidth, int theHeight)
{
	Dialog::Resize(theX, theY, theWidth, theHeight);

	const int aCheckboxW = std::max(IMAGE_OPTIONS_CHECKBOX0->GetWidth(), IMAGE_OPTIONS_CHECKBOX1->GetWidth());
	const int aCheckboxH = std::max(IMAGE_OPTIONS_CHECKBOX0->GetHeight(), IMAGE_OPTIONS_CHECKBOX1->GetHeight());

	// Left column: Audio & Video
	mMusicVolumeSlider->Resize(168, 140, 135, 29);
	mSfxVolumeSlider->Resize(168, 174, 135, 29);

	constexpr int aLeftCheckboxX = 261;
	mHardwareAccelerationCheckbox->Resize(aLeftCheckboxX, 210, aCheckboxW, aCheckboxH);
#ifdef SEXY_DESKTOP_DISPLAY_MODES
	mSharpenCheckbox->Resize(aLeftCheckboxX, 210 + aCheckboxH, aCheckboxW, aCheckboxH);
	const int aIdealDisplayModeW = std::max({
		GetStoneButtonWidth(180, DisplayModeLabel(*mApp, DisplayMode::Windowed)),
		GetStoneButtonWidth(180, DisplayModeLabel(*mApp, DisplayMode::BorderlessFullscreen)),
		GetStoneButtonWidth(180, DisplayModeLabel(*mApp, DisplayMode::ExclusiveFullscreen))});
	const int aMaxDisplayModeW = AlignStoneButtonWidthDown(224);
	const int aDisplayModeW = std::min(aIdealDisplayModeW, aMaxDisplayModeW);
	mDisplayModeButton->Resize(kLeftColCenterX - aDisplayModeW / 2,
		210 + 2 * aCheckboxH + 8, aDisplayModeW, IMAGE_BUTTON_LEFT->mHeight);
#else
	mFullscreenCheckbox->Resize(aLeftCheckboxX, 210 + aCheckboxH, aCheckboxW, aCheckboxH);
	mSharpenCheckbox->Resize(aLeftCheckboxX, 210 + 2 * aCheckboxH, aCheckboxW, aCheckboxH);
#endif

	// Right column: Gameplay & Online (scrollable viewport clamped on resize)
	SetRightScrollY(mRightScrollY);

	// Bottom action area
	constexpr int anActionHeight = 46;
	const int aCenterX = mWidth / 2;
	const int aMaxRowWidth = mWidth - 176;
	const int aBackToGameY = mHeight - 104;
	const int aUtilityRowY = aBackToGameY - 56;

	std::vector<LawnStoneButton*> aUtilityRow;
	if (mShortcutsButton)
		aUtilityRow.push_back(mShortcutsButton.get());
	if (mResetDefaultsButton)
		aUtilityRow.push_back(mResetDefaultsButton.get());
	if (mFromGameSelector && mBackToMainButton->mVisible)
		aUtilityRow.push_back(mBackToMainButton.get());
	LayoutStoneButtonRow(aUtilityRow, aCenterX, aUtilityRowY, anActionHeight, aMaxRowWidth, 148);

	if (HasInGameActionRow())
	{
		std::vector<LawnStoneButton*> anInGameRow;
		if (mAlmanacButton->mVisible)
			anInGameRow.push_back(mAlmanacButton.get());
		if (mRestartButton->mVisible)
			anInGameRow.push_back(mRestartButton.get());
		if (mHideForSpectatingButton && mHideForSpectatingButton->mVisible)
			anInGameRow.push_back(mHideForSpectatingButton.get());
		if (mBackToMainButton->mVisible)
			anInGameRow.push_back(mBackToMainButton.get());
		LayoutStoneButtonRow(anInGameRow, aCenterX, aUtilityRowY - anActionHeight - 4, anActionHeight, aMaxRowWidth, 138);
	}

	mBackToGameButton->Resize((mWidth - mBackToGameButton->mWidth) / 2, aBackToGameY,
		mBackToGameButton->mWidth, mBackToGameButton->mHeight);
}

void NewOptionsDialog::Draw(Sexy::Graphics* g)
{
	DrawWidenedMenuBack(g, IMAGE_OPTIONS_MENUBACK, mWidth, mHeight);

	// Vertical engraved stone divider between left & right columns
	const int aSepX = mWidth / 2;
	constexpr int aSepTop = 114;
	constexpr int aSepHeight = 254;
	g->SetColor(Color(32, 34, 46, 185));
	g->FillRect(aSepX - 1, aSepTop, 2, aSepHeight);
	g->SetColor(Color(118, 122, 148, 95));
	g->FillRect(aSepX + 1, aSepTop, 1, aSepHeight);

	const Color aSectionColor(172, 176, 210);
	const Color aTextColor(107, 109, 145);
	const float aFontScale = static_cast<float>(mApp->GetDouble("OPTION_DLG_LABEL_FONT_SCALE", 1.0));

	DrawFittedString(g, mApp->GetString("OPTIONS_SECTION_AUDIO_VIDEO", "Audio & Video"),
		kLeftColCenterX, 128, 210, FONT_DWARVENTODCRAFT18, aSectionColor, DS_ALIGN_CENTER, 0.86f * aFontScale);
	DrawFittedString(g, mApp->GetString("OPTIONS_SECTION_FEATURES_ONLINE", "Gameplay & Online"),
		kRightColCenterX, 128, 210, FONT_DWARVENTODCRAFT18, aSectionColor, DS_ALIGN_CENTER, 0.86f * aFontScale);

	auto drawLeftLabel = [&](std::string_view theKey, std::string_view theDefault, int theRightX, int theMaxWidth, const Widget& theControl)
	{
		const int aBaseline = theControl.mY + theControl.mHeight / 2 + 5;
		DrawFittedString(g, mApp->GetString(theKey, theDefault), theRightX, aBaseline, theMaxWidth,
			FONT_DWARVENTODCRAFT18, aTextColor, DS_ALIGN_RIGHT, aFontScale);
	};

	const int aSliderLabelX = mMusicVolumeSlider->mX - 8;
	const int aLeftCheckboxLabelX = mHardwareAccelerationCheckbox->mX - 8;
	drawLeftLabel("OPTIONS_MUSIC_LABEL", "Music", aSliderLabelX, 96, *mMusicVolumeSlider);
	drawLeftLabel("OPTIONS_SOUNDFX", "Sound FX", aSliderLabelX, 96, *mSfxVolumeSlider);
	drawLeftLabel("OPTIONS_3D_ACCELERATION", "3D Acceleration", aLeftCheckboxLabelX, 174, *mHardwareAccelerationCheckbox);
#ifndef SEXY_DESKTOP_DISPLAY_MODES
	drawLeftLabel("OPTIONS_FULL_SCREEN", "Full Screen", aLeftCheckboxLabelX, 174, *mFullscreenCheckbox);
#endif
	drawLeftLabel("OPTIONS_SHARPEN", "Image Sharpening", aLeftCheckboxLabelX, 174, *mSharpenCheckbox);

	const int aRightMaxLabelW = kRightCheckboxX - kRightLabelX - 8;
	const Rect aViewport = GetRightListViewport();
	g->PushState();
	g->ClipRect(aViewport.mX, aViewport.mY, aViewport.mWidth, aViewport.mHeight);
	for (int i = 0; i < kFeatureOptionCount; ++i)
	{
		const auto& anOpt = kFeatureOptions[static_cast<size_t>(i)];
		const Rect aRowRect = GetFeatureItemHitRect(i);
		if (aRowRect.mY + aRowRect.mHeight <= aViewport.mY || aRowRect.mY >= aViewport.mY + aViewport.mHeight)
			continue;
		if (anOpt.kind == FeatureOptionKind::Bool)
		{
			const Rect aBox = GetFeatureCheckboxRect(i);
			const int aBaseline = aBox.mY + aBox.mHeight / 2 + 5;
			DrawFittedString(g, mApp->GetString(anOpt.key, anOpt.fallback), kRightLabelX, aBaseline, aRightMaxLabelW,
				FONT_DWARVENTODCRAFT18, aTextColor, DS_ALIGN_LEFT, aFontScale);
			const bool aChecked = mApp->mClientSettings.*(anOpt.boolField);
			Image* aCheckboxImg = aChecked ? IMAGE_OPTIONS_CHECKBOX1 : IMAGE_OPTIONS_CHECKBOX0;
			if (aCheckboxImg)
				g->DrawImage(aCheckboxImg, aBox.mX, aBox.mY);
		}
		else if (anOpt.kind == FeatureOptionKind::LightingMode)
		{
			const bool aIsHovered = mRightHoverIndex == i && !mRightDragMoved && !mRightDraggingThumb;
			const bool aIsDown = mRightPressedIndex == i && !mRightDragMoved && aIsHovered;
			const std::string aLabel = LightingModeLabel(*mApp, mApp->mClientSettings.mLightingMode);
			DrawStoneButton(g, aRowRect.mX, aRowRect.mY, aRowRect.mWidth, aRowRect.mHeight,
				aIsDown, aIsHovered, aLabel);
		}
	}
	g->PopState();

	if (GetRightMaxScroll() > 0)
	{
		const Rect aTrack = GetRightScrollbarTrack();
		const Rect aThumb = GetRightScrollbarThumb();
		g->SetColor(Color(24, 26, 36, 175));
		g->FillRect(aTrack);
		g->SetColor(Color(82, 86, 112, 195));
		g->DrawRect(aTrack);
		g->SetColor(mRightDraggingThumb ? Color(148, 154, 188, 240) : Color(110, 115, 146, 225));
		g->FillRect(aThumb.mX + 1, aThumb.mY + 1, std::max(1, aThumb.mWidth - 2), std::max(1, aThumb.mHeight - 2));
		g->SetColor(Color(168, 174, 208, 180));
		g->DrawRect(aThumb);
	}
}

int NewOptionsDialog::GetRightRowHeight() const
{
	return std::max(IMAGE_OPTIONS_CHECKBOX0->GetHeight(), IMAGE_OPTIONS_CHECKBOX1->GetHeight());
}

int NewOptionsDialog::GetRightContentHeight() const
{
	const int aRowH = GetRightRowHeight();
	const int aStoneBtnH = IMAGE_BUTTON_LEFT->mHeight;
	int aTotal = 0;
	for (int i = 0; i < kFeatureOptionCount; ++i)
	{
		if (kFeatureOptions[static_cast<size_t>(i)].kind == FeatureOptionKind::LightingMode)
			aTotal += kRightButtonTopGap + aStoneBtnH;
		else
			aTotal += aRowH;
	}
	return aTotal + kRightBottomPadding;
}

Rect NewOptionsDialog::GetRightListViewport() const
{
	const int aBottomLimit = HasInGameActionRow() ? 364 : 368;
	const int aHeight = std::max(0, aBottomLimit - kRightStartY);
	return Rect(kRightLabelX - 4, kRightStartY, (kRightScrollbarX + kRightScrollbarW) - (kRightLabelX - 4), aHeight);
}

int NewOptionsDialog::GetRightMaxScroll() const
{
	return std::max(0, GetRightContentHeight() - GetRightListViewport().mHeight);
}

Rect NewOptionsDialog::GetRightScrollbarTrack() const
{
	const Rect aViewport = GetRightListViewport();
	return Rect(kRightScrollbarX, aViewport.mY + 2, kRightScrollbarW, std::max(0, aViewport.mHeight - 4));
}

Rect NewOptionsDialog::GetRightScrollbarThumb() const
{
	const Rect aTrack = GetRightScrollbarTrack();
	const int aMaxScroll = GetRightMaxScroll();
	const int aContentH = GetRightContentHeight();
	if (aMaxScroll <= 0 || aContentH <= 0 || aTrack.mHeight <= 0)
		return Rect();
	const int aThumbH = std::clamp(
		static_cast<int>(static_cast<int64_t>(aTrack.mHeight) * aTrack.mHeight / aContentH),
		std::min(kRightMinThumbH, aTrack.mHeight),
		aTrack.mHeight);
	const int aTravel = std::max(0, aTrack.mHeight - aThumbH);
	const int aThumbY = aTrack.mY + (aTravel > 0 ? (mRightScrollY * aTravel) / aMaxScroll : 0);
	return Rect(aTrack.mX, aThumbY, aTrack.mWidth, aThumbH);
}

Rect NewOptionsDialog::GetFeatureCheckboxRect(int theIndex) const
{
	const int aCheckboxW = std::max(IMAGE_OPTIONS_CHECKBOX0->GetWidth(), IMAGE_OPTIONS_CHECKBOX1->GetWidth());
	const int aRowH = GetRightRowHeight();
	const int aStoneBtnH = IMAGE_BUTTON_LEFT->mHeight;
	int aY = kRightStartY - mRightScrollY;
	for (int i = 0; i < theIndex && i < kFeatureOptionCount; ++i)
	{
		if (kFeatureOptions[static_cast<size_t>(i)].kind == FeatureOptionKind::LightingMode)
			aY += kRightButtonTopGap + aStoneBtnH;
		else
			aY += aRowH;
	}
	return Rect(kRightCheckboxX, aY, aCheckboxW, aRowH);
}

Rect NewOptionsDialog::GetFeatureItemHitRect(int theIndex) const
{
	const int aCheckboxW = std::max(IMAGE_OPTIONS_CHECKBOX0->GetWidth(), IMAGE_OPTIONS_CHECKBOX1->GetWidth());
	const int aRowH = GetRightRowHeight();
	const int aStoneBtnH = IMAGE_BUTTON_LEFT->mHeight;
	int aY = kRightStartY - mRightScrollY;
	for (int i = 0; i < theIndex && i < kFeatureOptionCount; ++i)
	{
		if (kFeatureOptions[static_cast<size_t>(i)].kind == FeatureOptionKind::LightingMode)
			aY += kRightButtonTopGap + aStoneBtnH;
		else
			aY += aRowH;
	}
	if (theIndex >= 0 && theIndex < kFeatureOptionCount &&
		kFeatureOptions[static_cast<size_t>(theIndex)].kind == FeatureOptionKind::LightingMode)
	{
		const int aMaxRight = std::min(kRightCheckboxX + aCheckboxW, kRightScrollbarX - kRightScrollbarGap);
		const int aAvailW = std::max(0, aMaxRight - kRightLabelX);
		const int aBtnW = AlignStoneButtonWidthDown(aAvailW);
		const int aBtnX = kRightLabelX + std::max(0, (aAvailW - aBtnW) / 2);
		return Rect(aBtnX, aY + kRightButtonTopGap, aBtnW, aStoneBtnH);
	}
	return Rect(kRightLabelX, aY, (kRightCheckboxX + aCheckboxW) - kRightLabelX, aRowH);
}

int NewOptionsDialog::HitTestFeatureOption(int x, int y) const
{
	const Rect aViewport = GetRightListViewport();
	if (!aViewport.Contains(x, y))
		return -1;
	for (int i = 0; i < kFeatureOptionCount; ++i)
	{
		if (GetFeatureItemHitRect(i).Contains(x, y))
			return i;
	}
	return -1;
}

void NewOptionsDialog::UpdateRightHover(int x, int y)
{
	const int aNewHover = HitTestFeatureOption(x, y);
	if (aNewHover != mRightHoverIndex)
	{
		mRightHoverIndex = aNewHover;
		MarkDirty();
	}
}

void NewOptionsDialog::SetRightScrollY(int theScrollY)
{
	const int aClamped = std::clamp(theScrollY, 0, GetRightMaxScroll());
	if (aClamped != mRightScrollY)
	{
		mRightScrollY = aClamped;
		if (mWidgetManager)
			mRightHoverIndex = HitTestFeatureOption(mWidgetManager->mLastMouseX - mX, mWidgetManager->mLastMouseY - mY);
		MarkDirty();
	}
}

void NewOptionsDialog::ToggleFeatureOption(int theIndex)
{
	if (theIndex < 0 || theIndex >= kFeatureOptionCount)
		return;
	auto& aSettings = mApp->mClientSettings;
	const auto& anOpt = kFeatureOptions[static_cast<size_t>(theIndex)];
	if (anOpt.kind == FeatureOptionKind::Bool)
	{
		const bool aChecked = !(aSettings.*(anOpt.boolField));
		aSettings.*(anOpt.boolField) = aChecked;
	}
	else if (anOpt.kind == FeatureOptionKind::LightingMode)
	{
		switch (aSettings.mLightingMode)
		{
		case ClientSettings::LightingMode::Off:
			aSettings.mLightingMode = ClientSettings::LightingMode::Light;
			break;
		case ClientSettings::LightingMode::Light:
			aSettings.mLightingMode = ClientSettings::LightingMode::Full;
			break;
		case ClientSettings::LightingMode::Full:
		default:
			aSettings.mLightingMode = ClientSettings::LightingMode::Off;
			break;
		}
		BattleLightingFrame::ResetPerfHysteresis();
	}
	aSettings.SaveDisplayOptions();
	if (!aSettings.mShowInGameChat && mApp->mBoard)
		Chat::Close(*mApp->mBoard);
	else if (!aSettings.mShowInGameChat)
		Chat::Close(*mApp);
	if (anOpt.kind == FeatureOptionKind::Bool && anOpt.boolField == &ClientSettings::mUseQqAvatar)
		mApp->OnUseQqAvatarSettingChanged();
	mApp->PlaySample(anOpt.kind == FeatureOptionKind::LightingMode ? SOUND_GRAVEBUTTON : SOUND_BUTTONCLICK);
	MarkDirty();
}

void NewOptionsDialog::MouseWheel(int theDelta)
{
	Dialog::MouseWheel(theDelta);
	if (GetRightMaxScroll() <= 0)
		return;
	const int aStep = std::max(18, GetRightRowHeight() / 2);
	SetRightScrollY(mRightScrollY - theDelta * aStep);
}

void NewOptionsDialog::MouseMove(int x, int y)
{
	Dialog::MouseMove(x, y);
	UpdateRightHover(x, y);
}

void NewOptionsDialog::MouseLeave()
{
	Dialog::MouseLeave();
	if (mRightHoverIndex != -1)
	{
		mRightHoverIndex = -1;
		MarkDirty();
	}
}

void NewOptionsDialog::MouseDown(int x, int y, int theBtnNum, int theClickCount)
{
	Dialog::MouseDown(x, y, theBtnNum, theClickCount);
	mRightDraggingList = false;
	mRightDraggingThumb = false;
	mRightDragMoved = false;
	mRightPressedIndex = -1;
	mRightPressX = x;
	mRightPressY = y;
	mRightDragStartScrollY = mRightScrollY;

	if (theBtnNum != 0)
		return;

	const int aMaxScroll = GetRightMaxScroll();
	if (aMaxScroll > 0)
	{
		const Rect aTrack = GetRightScrollbarTrack();
		const Rect aTrackHit(aTrack.mX - 4, aTrack.mY, aTrack.mWidth + 8, aTrack.mHeight);
		if (aTrackHit.Contains(x, y))
		{
			const Rect aThumb = GetRightScrollbarThumb();
			if (y >= aThumb.mY && y < aThumb.mY + aThumb.mHeight)
			{
				mRightDraggingThumb = true;
			}
			else
			{
				const int aTravel = std::max(1, aTrack.mHeight - aThumb.mHeight);
				const int aTargetThumbTop = std::clamp(y - aThumb.mHeight / 2 - aTrack.mY, 0, aTravel);
				SetRightScrollY((aTargetThumbTop * aMaxScroll) / aTravel);
				mRightDraggingThumb = true;
				mRightPressY = y;
				mRightDragStartScrollY = mRightScrollY;
			}
			MarkDirty();
			return;
		}
	}

	const Rect aViewport = GetRightListViewport();
	if (!aViewport.Contains(x, y))
		return;

	mRightDraggingList = aMaxScroll > 0;
	const int aHit = HitTestFeatureOption(x, y);
	if (aHit >= 0)
	{
		mRightPressedIndex = aHit;
		mRightHoverIndex = aHit;
		MarkDirty();
	}
}

void NewOptionsDialog::MouseDrag(int x, int y)
{
	Dialog::MouseDrag(x, y);
	const int aMaxScroll = GetRightMaxScroll();
	if (mRightDraggingThumb && aMaxScroll > 0)
	{
		const Rect aTrack = GetRightScrollbarTrack();
		const Rect aThumb = GetRightScrollbarThumb();
		const int aTravel = std::max(1, aTrack.mHeight - aThumb.mHeight);
		const int aDeltaY = y - mRightPressY;
		SetRightScrollY(mRightDragStartScrollY + (aDeltaY * aMaxScroll) / aTravel);
		return;
	}
	if (mRightDraggingList && aMaxScroll > 0)
	{
		const int aDeltaY = y - mRightPressY;
		if (!mRightDragMoved && std::abs(aDeltaY) >= kRightDragThreshold)
		{
			mRightDragMoved = true;
			mRightPressedIndex = -1;
			MarkDirty();
		}
		if (mRightDragMoved)
			SetRightScrollY(mRightDragStartScrollY - aDeltaY);
	}
	if (!mRightDragMoved)
		UpdateRightHover(x, y);
}

void NewOptionsDialog::MouseUp(int x, int y, int theBtnNum, int theClickCount)
{
	Dialog::MouseUp(x, y, theBtnNum, theClickCount);
	const int aPressed = mRightPressedIndex;
	const bool aMoved = mRightDragMoved;
	const bool aWasThumb = mRightDraggingThumb;
	mRightDraggingList = false;
	mRightDraggingThumb = false;
	mRightDragMoved = false;
	mRightPressedIndex = -1;
	mRightHoverIndex = HitTestFeatureOption(x, y);
	if (aWasThumb || aPressed >= 0)
		MarkDirty();

	if (theBtnNum == 0 && !aMoved && aPressed >= 0 && HitTestFeatureOption(x, y) == aPressed)
	{
		ToggleFeatureOption(aPressed);
	}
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

void NewOptionsDialog::ResetFeatureOptionsToDefault()
{
	auto& aSettings = mApp->mClientSettings;
	const bool aPrevQqAvatar = aSettings.mUseQqAvatar;
	for (int i = 0; i < kFeatureOptionCount; ++i)
	{
		const auto& anOpt = kFeatureOptions[static_cast<size_t>(i)];
		if (anOpt.kind == FeatureOptionKind::Bool)
			aSettings.*(anOpt.boolField) = anOpt.defaultBoolValue;
		else if (anOpt.kind == FeatureOptionKind::LightingMode)
		{
			aSettings.mLightingMode = ClientSettings::LightingMode::Light;
			BattleLightingFrame::ResetPerfHysteresis();
		}
	}
	aSettings.mChatDanmakuEnabled = true;
	aSettings.SaveDisplayOptions();
	if (!aSettings.mShowInGameChat && mApp->mBoard)
		Chat::Close(*mApp->mBoard);
	else if (!aSettings.mShowInGameChat)
		Chat::Close(*mApp);
	if (aSettings.mUseQqAvatar != aPrevQqAvatar)
		mApp->OnUseQqAvatarSettingChanged();
	MarkDirty();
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
	case NewOptionsDialog_ResetDefaults:
		ResetFeatureOptionsToDefault();
		return;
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
