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

#include "widget/Widget.h"
#include "../System/RelayCoop.h"
#include "../System/RelaySpectatorView.h"

#include <cstdint>
#include <deque>
#include <memory>
#include <string>

class LawnApp;

class CoopStageWidget : public Sexy::Widget
{
public:
	struct PendingGhost
	{
		uint64_t cmdSeq = 0;
		uint8_t col = 255;
		uint8_t row = 255;
		uint8_t seed = 255;
		uint8_t imitater = 255;
		uint8_t tool = 0;
		uint64_t createdAtMs = 0;
	};

	explicit CoopStageWidget(LawnApp* theApp);
	~CoopStageWidget() override = default;

	void Update() override;
	void Draw(Sexy::Graphics* g) override;
	void MouseMove(int x, int y) override;
	void MouseDown(int x, int y, int theBtnNum, int theClickCount) override;
	void KeyDown(Sexy::KeyCode theKey) override;

private:
	Sexy::Rect PauseButtonRect() const;
	Sexy::Rect LeaveButtonRect() const;
	bool ScreenToGrid(int x, int y, bool hasPool, bool hasRoof, uint8_t& outCol, uint8_t& outRow) const;
	void ShowNotice(const std::string& text);
	void ClearSelection();

	LawnApp* mApp = nullptr;
	RelayCoop::CursorState mCursor;
	bool mChooseImitater = false;
	uint32_t mAimingCannonId = 0;
	uint32_t mAimingFrameSeq = 0;
	int mRelayAugmentPage = -1;
	int mLoadedStageMap = -1;
	Sexy::Image* mStageBackground = nullptr;
	int mMouseX = -1;
	int mMouseY = -1;
	std::deque<PendingGhost> mPendingGhosts;
	std::shared_ptr<const RelaySpectatorView::CoopFrame> mLastCurrFrame;
	std::string mNotice;
	uint64_t mNoticeUntilMs = 0;
};
