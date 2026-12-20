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

#ifndef __NEWOPTIONSDIALOG_H__
#define __NEWOPTIONSDIALOG_H__

#include "SexyAppBase.h"
#include "widget/Dialog.h"
#include "widget/SliderListener.h"
#include "widget/CheckboxListener.h"
#include <array>
#include <memory>

class LawnApp;
class LawnStoneButton;
class NewLawnButton;
namespace Sexy
{
	class Slider;
	class Checkbox;
};

class NewOptionsDialog : public Sexy::Dialog, public Sexy::SliderListener, public Sexy::CheckboxListener
{
public:
	static constexpr int kFeatureOptionCount = 8;

protected:
	enum
	{
		NewOptionsDialog_Almanac,
		NewOptionsDialog_MainMenu,
		NewOptionsDialog_Restart,
		NewOptionsDialog_Update,
		NewOptionsDialog_MusicVolume,
		NewOptionsDialog_SoundVolume,
#ifdef SEXY_DESKTOP_DISPLAY_MODES
		NewOptionsDialog_DisplayMode,
#else
		NewOptionsDialog_Fullscreen,
#endif
		NewOptionsDialog_HardwareAcceleration,
		NewOptionsDialog_Sharpen,
		NewOptionsDialog_HideForSpectating,
		NewOptionsDialog_Shortcuts,
		NewOptionsDialog_ResetDefaults,
		NewOptionsDialog_FeatureOptionBase,
	};
#ifdef SEXY_DESKTOP_DISPLAY_MODES
	bool mExclusiveUnavailable = false;
#endif

public:
	LawnApp*							mApp;
	std::unique_ptr<Sexy::Slider>		mMusicVolumeSlider;
	std::unique_ptr<Sexy::Slider>		mSfxVolumeSlider;
#ifdef SEXY_DESKTOP_DISPLAY_MODES
	std::unique_ptr<LawnStoneButton>		mDisplayModeButton;
#else
	std::unique_ptr<Sexy::Checkbox>		mFullscreenCheckbox;
#endif
	std::unique_ptr<Sexy::Checkbox>		mHardwareAccelerationCheckbox;
	std::unique_ptr<Sexy::Checkbox>		mSharpenCheckbox;
	std::unique_ptr<LawnStoneButton>	mAlmanacButton;
	std::unique_ptr<LawnStoneButton>	mBackToMainButton;
	std::unique_ptr<LawnStoneButton>	mRestartButton;
	std::unique_ptr<LawnStoneButton>	mHideForSpectatingButton;
	std::unique_ptr<LawnStoneButton>	mShortcutsButton;
	std::unique_ptr<LawnStoneButton>	mResetDefaultsButton;
	std::unique_ptr<NewLawnButton>		mBackToGameButton;
	bool								mFromGameSelector;

public:
	NewOptionsDialog(LawnApp* theApp, bool theFromGameSelector);
	~NewOptionsDialog() override;
#ifdef SEXY_DESKTOP_DISPLAY_MODES
	void RefreshDisplayModeLabel();
#endif
	int						GetPreferredWidth() const;

	int						GetPreferredHeight(int theWidth) override;
	void					AddedToManager(Sexy::WidgetManager* theWidgetManager) override;
	void					RemovedFromManager(Sexy::WidgetManager* theWidgetManager) override;
	void					Resize(int theX, int theY, int theWidth, int theHeight) override;
	void					Draw(Sexy::Graphics* g) override;
	void					SliderVal(int theId, double theVal) override;
	void					CheckboxChecked(int theId, bool checked) override;
	void					ButtonPress(int theId) override;
	void					ButtonDepress(int theId) override;
	void					KeyDown(Sexy::KeyCode theKey) override;
	void					MouseWheel(int theDelta) override;
	void					MouseMove(int x, int y) override;
	void					MouseLeave() override;
	void					MouseDown(int x, int y, int theBtnNum, int theClickCount) override;
	void					MouseDrag(int x, int y) override;
	void					MouseUp(int x, int y, int theBtnNum, int theClickCount) override;

private:
	int						mRightScrollY = 0;
	bool					mRightDraggingList = false;
	bool					mRightDraggingThumb = false;
	bool					mRightDragMoved = false;
	int						mRightPressX = 0;
	int						mRightPressY = 0;
	int						mRightDragStartScrollY = 0;
	int						mRightPressedIndex = -1;
	int						mRightHoverIndex = -1;

	Sexy::Rect				GetRightListViewport() const;
	Sexy::Rect				GetRightScrollbarTrack() const;
	Sexy::Rect				GetRightScrollbarThumb() const;
	int						GetRightRowHeight() const;
	int						GetRightContentHeight() const;
	int						GetRightMaxScroll() const;
	Sexy::Rect				GetFeatureCheckboxRect(int theIndex) const;
	Sexy::Rect				GetFeatureItemHitRect(int theIndex) const;
	int						HitTestFeatureOption(int x, int y) const;
	void					UpdateRightHover(int x, int y);
	void					SetRightScrollY(int theScrollY);
	void					ToggleFeatureOption(int theIndex);
	bool					HasInGameActionRow() const;
	void					ResetFeatureOptionsToDefault();
};

#endif
