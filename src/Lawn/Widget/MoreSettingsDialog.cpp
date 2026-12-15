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

#include "MoreSettingsDialog.h"
#include "GameButton.h"
#include "../System/BattleHud.h"
#include "../System/Chat.h"
#include "../../LawnApp.h"
#include "../../Resources.h"
#include "../../PvzpLib/PvzpCommon.h"
#include "../../PvzpLib/PvzpStringFile.h"
#include "widget/WidgetManager.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace
{
constexpr int kDialogWidth = 468;
constexpr int kDialogHeight = 420;
constexpr int kRowHeight = 44;
constexpr int kRowPitch = 48;
constexpr int kRowCount = 6;
constexpr int kDragThresholdPx = 10;

struct OptionEntry
{
	const char* key;
	const char* fallback;
	bool ClientSettings::* field;
};

constexpr std::array<OptionEntry, kRowCount> kOptions = {{
	{"MORE_SETTINGS_HEALTH_BARS", "Plant & Zombie HP", &ClientSettings::mShowHealthBars},
	{"MORE_SETTINGS_ELEMENT_TOOLTIP", "Element Gauge & Tooltips", &ClientSettings::mShowElementAndTooltip},
	{"MORE_SETTINGS_SWIPE_COLLECT", "Swipe Collect Sun & Coins", &ClientSettings::mSwipeCollectCoins},
	{"MORE_SETTINGS_REDUCE_EFFECTS", "Reduce High-Wave Effects", &ClientSettings::mReduceHighWaveEffects},
	{"MORE_SETTINGS_COOP_CURSOR", "Show Co-op Partner Cursor", &ClientSettings::mShowCoopPartnerCursor},
	{"MORE_SETTINGS_INGAME_CHAT", "Show In-Game Chat", &ClientSettings::mShowInGameChat},
}};
} // namespace

MoreSettingsDialog::MoreSettingsDialog(LawnApp* theApp)
	: LawnDialog(
		theApp,
		DIALOG_MORE_SETTINGS,
		true,
		theApp->GetString("MORE_SETTINGS_TITLE", "More Settings"),
		"",
		"[DIALOG_BUTTON_OK]",
		Dialog::BUTTONS_FOOTER)
{
	mClip = false;
	if (mLawnYesButton)
		mLawnYesButton->SetLabel("[DIALOG_BUTTON_OK]");
	Resize(0, 0, kDialogWidth, kDialogHeight);
}

void MoreSettingsDialog::Resize(int theX, int theY, int theWidth, int theHeight)
{
	LawnDialog::Resize(theX, theY, theWidth, theHeight);
	if (mLawnYesButton)
		mLawnYesButton->Resize(mWidth / 2 - 84, mHeight - 54, 168, 42);
	mScrollY = std::clamp(mScrollY, 0, MaxScrollY());
}

Sexy::Rect MoreSettingsDialog::ListViewportRect() const
{
	return Rect(22, 62, mWidth - 44, mHeight - 130);
}

int MoreSettingsDialog::MaxScrollY() const
{
	const int aContentH = kRowCount * kRowPitch + 4;
	const int aViewH = ListViewportRect().mHeight;
	return std::max(0, aContentH - aViewH);
}

void MoreSettingsDialog::ScrollBy(int theDeltaY)
{
	const int aMax = MaxScrollY();
	if (aMax <= 0)
		return;
	const int aNext = std::clamp(mScrollY + theDeltaY, 0, aMax);
	if (aNext != mScrollY)
	{
		mScrollY = aNext;
		MarkDirty();
	}
}

void MoreSettingsDialog::ToggleOption(int theIndex)
{
	if (theIndex < 0 || theIndex >= kRowCount)
		return;
	auto& settings = mApp->mClientSettings;
	bool& aValue = settings.*(kOptions[static_cast<size_t>(theIndex)].field);
	aValue = !aValue;
	settings.SaveDisplayOptions();
	if (!settings.mShowInGameChat && mApp->mBoard)
		Chat::Close(*mApp->mBoard);
	else if (!settings.mShowInGameChat)
		Chat::Close(*mApp);
	mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
	MarkDirty();
}

void MoreSettingsDialog::Close()
{
	mApp->KillDialog(mId);
}

void MoreSettingsDialog::Draw(Graphics* g)
{
	BattleHud::DrawBeveledRect(g, 0, 0, mWidth, mHeight, 2, Color(34, 28, 22, 244));
	BattleHud::DrawBeveledOutline(g, 0, 0, mWidth, mHeight, 2, Color(172, 146, 114, 210));
	BattleHud::DrawBeveledOutline(g, 3, 3, mWidth - 6, mHeight - 6, 2, Color(96, 78, 56, 150));

	const std::string aTitle = mApp->GetString("MORE_SETTINGS_TITLE", "More Settings");
	PvzpDrawString(g, aTitle, mWidth / 2, 40, Sexy::FONT_DWARVENTODCRAFT18, Color(235, 216, 168), DS_ALIGN_CENTER);

	const Rect aView = ListViewportRect();
	BattleHud::DrawBeveledRect(g, aView.mX, aView.mY, aView.mWidth, aView.mHeight, 2, Color(24, 20, 16, 200));
	BattleHud::DrawBeveledOutline(g, aView.mX, aView.mY, aView.mWidth, aView.mHeight, 2, Color(128, 108, 84, 130));

	{
		Graphics aClip(*g);
		aClip.ClipRect(aView.mX + 2, aView.mY + 2, aView.mWidth - 4, aView.mHeight - 4);

		const auto& settings = mApp->mClientSettings;
		const int aMaxScroll = MaxScrollY();
		const int aRowW = aView.mWidth - (aMaxScroll > 0 ? 22 : 12);
		const int aMouseX = mWidgetManager ? mWidgetManager->mLastMouseX - mX : -1;
		const int aMouseY = mWidgetManager ? mWidgetManager->mLastMouseY - mY : -1;
		const std::string aOnLabel = mApp->GetString("MORE_SETTINGS_ON", "ON");
		const std::string aOffLabel = mApp->GetString("MORE_SETTINGS_OFF", "OFF");

		for (int i = 0; i < kRowCount; ++i)
		{
			const int aRowY = aView.mY + 6 + i * kRowPitch - mScrollY;
			if (aRowY + kRowHeight <= aView.mY || aRowY >= aView.mY + aView.mHeight)
				continue;

			const Rect aRowRect(aView.mX + 6, aRowY, aRowW, kRowHeight);
			const bool aHovered = aView.Contains(aMouseX, aMouseY) && aRowRect.Contains(aMouseX, aMouseY);
			BattleHud::DrawBeveledRect(&aClip, aRowRect.mX, aRowRect.mY, aRowRect.mWidth, aRowRect.mHeight, 1,
				aHovered ? Color(58, 48, 38, 225) : Color(44, 36, 28, 210));
			BattleHud::DrawBeveledOutline(&aClip, aRowRect.mX, aRowRect.mY, aRowRect.mWidth, aRowRect.mHeight, 1,
				Color(145, 122, 92, aHovered ? 170 : 105));

			const auto& opt = kOptions[static_cast<size_t>(i)];
			const bool aEnabled = settings.*(opt.field);
			const std::string aName = mApp->GetString(opt.key, opt.fallback);
			PvzpDrawString(&aClip, aName, aRowRect.mX + 14, aRowRect.mY + 27,
				Sexy::FONT_BRIANNETOD16, Color(240, 232, 212), DS_ALIGN_LEFT);

			const Rect aPill(aRowRect.mX + aRowRect.mWidth - 74, aRowRect.mY + 8, 62, 28);
			BattleHud::DrawBeveledRect(&aClip, aPill.mX, aPill.mY, aPill.mWidth, aPill.mHeight, 1,
				aEnabled ? Color(48, 122, 68, 235) : Color(92, 46, 42, 220));
			BattleHud::DrawBeveledOutline(&aClip, aPill.mX, aPill.mY, aPill.mWidth, aPill.mHeight, 1,
				aEnabled ? Color(128, 224, 148, 210) : Color(196, 122, 114, 180));
			PvzpDrawString(&aClip, aEnabled ? aOnLabel : aOffLabel, aPill.mX + aPill.mWidth / 2, aPill.mY + 19,
				Sexy::FONT_BRIANNETOD12, Color::White, DS_ALIGN_CENTER);
		}

		if (aMaxScroll > 0)
		{
			const int aTrackX = aView.mX + aView.mWidth - 10;
			const int aTrackY = aView.mY + 6;
			const int aTrackH = aView.mHeight - 12;
			const int aContentH = aView.mHeight + aMaxScroll;
			const int aThumbH = std::max(28, aTrackH * aView.mHeight / aContentH);
			const int aThumbY = aTrackY + (aTrackH - aThumbH) * mScrollY / aMaxScroll;
			aClip.SetColor(Color(20, 16, 12, 150));
			aClip.FillRect(aTrackX, aTrackY, 6, aTrackH);
			aClip.SetColor(Color(172, 146, 114, 210));
			aClip.FillRect(aTrackX, aThumbY, 6, aThumbH);
		}
	}
}

void MoreSettingsDialog::MouseWheel(int theDelta)
{
	ScrollBy(-theDelta * 36);
}

void MoreSettingsDialog::MouseDown(int x, int y, int theBtnNum, int theClickCount)
{
	LawnDialog::MouseDown(x, y, theBtnNum, theClickCount);
	if (theBtnNum == 1 || theBtnNum < 0)
		return;
	if (ListViewportRect().Contains(x, y))
	{
		mDragPending = true;
		mDragging = false;
		mDragStartY = y;
		mDragStartScrollY = mScrollY;
	}
}

void MoreSettingsDialog::MouseDrag(int x, int y)
{
	LawnDialog::MouseDrag(x, y);
	if (!mDragPending)
		return;
	const int aDelta = y - mDragStartY;
	if (!mDragging && std::abs(aDelta) >= kDragThresholdPx)
		mDragging = true;
	if (mDragging && MaxScrollY() > 0)
	{
		mScrollY = std::clamp(mDragStartScrollY - aDelta, 0, MaxScrollY());
		MarkDirty();
	}
}

void MoreSettingsDialog::MouseUp(int x, int y, int theBtnNum, int theClickCount)
{
	const bool aWasPending = mDragPending;
	const bool aWasDragging = mDragging;
	mDragPending = false;
	mDragging = false;

	if (aWasPending && !aWasDragging && theBtnNum != 1 && theBtnNum >= 0)
	{
		const Rect aView = ListViewportRect();
		if (aView.Contains(x, y))
		{
			const int aLocalY = y - (aView.mY + 6) + mScrollY;
			if (aLocalY >= 0)
			{
				const int aIdx = aLocalY / kRowPitch;
				const int aInRow = aLocalY % kRowPitch;
				if (aIdx >= 0 && aIdx < kRowCount && aInRow < kRowHeight)
				{
					ToggleOption(aIdx);
					return;
				}
			}
		}
	}
	LawnDialog::MouseUp(x, y, theBtnNum, theClickCount);
}

void MoreSettingsDialog::KeyDown(KeyCode theKey)
{
	if (theKey == KEYCODE_ESCAPE)
	{
		Close();
		return;
	}
	LawnDialog::KeyDown(theKey);
}

void MoreSettingsDialog::ButtonDepress(int theId)
{
	if (theId == Dialog::ID_YES || theId == Dialog::ID_NO)
	{
		Close();
		return;
	}
	LawnDialog::ButtonDepress(theId);
}
