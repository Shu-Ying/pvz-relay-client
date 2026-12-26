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

#ifndef __LAWNDIALOG_H__
#define __LAWNDIALOG_H__

#include "../../PvzpLib/PvzpCommon.h"
#include "widget/Dialog.h"
#include <memory>

class LawnApp;
class LawnDialog;
class Reanimation;
class LawnStoneButton;
class ReanimationWidget;
namespace Sexy
{
	class Checkbox;
	class DialogButton;
	class CheckboxListener;
}

//using namespace std;
using namespace Sexy;

class ReanimationWidget : public Widget
{
public:
	LawnApp*				mApp;
	Reanimation*			mReanim;
	LawnDialog*				mLawnDialog;
	float					mPosX;
	float					mPosY;

public:
	ReanimationWidget();
	~ReanimationWidget() override;

	void			Dispose();
	void					Draw(Graphics*) override;
	void					Update() override;
	void					AddReanimation(float x, float y, ReanimationType theReanimationType);
};

class LawnDialog : public Dialog
{
public:
	LawnApp*				mApp;
	int						mButtonDelay;
	std::unique_ptr<ReanimationWidget>	mReanimation;
	bool					mDrawStandardBack;
	std::unique_ptr<LawnStoneButton>	mLawnYesButton;
	std::unique_ptr<LawnStoneButton>	mLawnNoButton;
	bool					mTallBottom;
	bool					mVerticalCenterText;
	float					mUiScale = 1.0f;
	int						mNaturalWidth = 0;
	int						mNaturalHeight = 0;
	bool					mAutoScaleToViewport = false;

	static constexpr int	kSafeViewportTop = 6;
	static constexpr int	kSafeViewportBottom = 594;
	static constexpr int	kSafeViewportHeight = kSafeViewportBottom - kSafeViewportTop;
	static constexpr float	kMinUiScale = 0.80f;

public:
	LawnDialog(LawnApp* theApp, int theId, bool isModal, const std::string& theDialogHeader, const std::string& theDialogLines, const std::string& theDialogFooter, int theButtonMode);
	~LawnDialog() override;

	int						GetLeft() const;
	int						GetWidth() const;
	int						GetTop() const;
	int						GetHeaderBottomY() const;
	float					GetUiScale() const { return mUiScale; }
	int						ScaleMetric(int theValue) const;
	// IMAGE_DIALOG_HEADER (187x64) is drawn at local y=0 inside [0, mHeight] with tombstone top at DIALOG_HEADER_OFFSET=45,
	// so the skull arch overhang above mY is 0 while its 45px protrusion above the tombstone body is included in mHeight.
	int						GetNaturalHeaderOverhang() const { return 0; }
	int						GetScaledHeaderOverhang() const { return 0; }
	void					EnableAutoViewportScale(bool theEnable = true) { mAutoScaleToViewport = theEnable; }
	void					CenterInSafeViewport();
	virtual void			SetButtonDelay(int theDelay);
	void					Update() override;
	void					ButtonPress(int theId) override;
	void					ButtonDepress(int theId) override;
	virtual void			CheckboxChecked();
	void					KeyDown(KeyCode theKey) override;
	void					AddedToManager(WidgetManager* theWidgetManager) override;
	void					RemovedFromManager(WidgetManager* theWidgetManager) override;
	void					Resize(int theX, int theY, int theWidth, int theHeight) override;
	void					Draw(Graphics* g) override;
	void					CalcSize(int theExtraX, int theExtraY);
};

class GameOverDialog : public LawnDialog
{
public:
	std::unique_ptr<DialogButton>	mMenuButton;

public:
	GameOverDialog(const std::string& theMessage, bool theShowChallengeName);
	~GameOverDialog() override;

	void					KeyDown(KeyCode theKey) override;
	void					ButtonDepress(int theId) override;
	void					AddedToManager(WidgetManager* theWidgetManager) override;
	void					RemovedFromManager(WidgetManager* theWidgetManager) override;
	void					MouseDrag(int x, int y) override;
};

#endif
