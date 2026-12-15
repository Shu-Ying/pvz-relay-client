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

#pragma once

#include "LawnDialog.h"

class MoreSettingsDialog : public LawnDialog
{
public:
	explicit MoreSettingsDialog(LawnApp* theApp);
	~MoreSettingsDialog() override = default;

	void Resize(int theX, int theY, int theWidth, int theHeight) override;
	void Draw(Graphics* g) override;
	void MouseWheel(int theDelta) override;
	void MouseDown(int x, int y, int theBtnNum, int theClickCount) override;
	void MouseDrag(int x, int y) override;
	void MouseUp(int x, int y, int theBtnNum, int theClickCount) override;
	void KeyDown(KeyCode theKey) override;
	void ButtonDepress(int theId) override;

private:
	Sexy::Rect ListViewportRect() const;
	int MaxScrollY() const;
	void ScrollBy(int theDeltaY);
	void ToggleOption(int theIndex);
	void Close();

	int mScrollY = 0;
	bool mDragPending = false;
	bool mDragging = false;
	int mDragStartY = 0;
	int mDragStartScrollY = 0;
};
