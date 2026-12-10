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

#include "../System/RelayCoop.h"
#include "../../ConstEnums.h"
#include "graphics/Graphics.h"

#include <optional>
#include <span>

class LawnApp;

namespace CoopHudView
{
struct DualHudDrawContext
{
	std::optional<RelayCoop::CursorState> p1Cursor;
	std::optional<RelayCoop::CursorState> p2Cursor;
	uint8_t localSelectedSlot = 255;
	uint8_t localSelectedTool = 0; // 0=none, 1=shovel, 2=butter rain
	bool hasPool = false;
	bool hasRoof = false;
	bool drawP1Bar = true;
	bool drawP2Bar = true;
	bool drawLawnCursors = true;
};

Sexy::Rect P1BankRect();
Sexy::Rect P2BankRect();
Sexy::Rect P2SlotRect(int displayOrder);
Sexy::Rect ButterRainButtonRect();
Sexy::Rect ChoosingReadyRect();
const RelayCoop::SlotState* ChoosingSlotForSeed(const RelayCoop::DualHudState& hud, uint8_t seed);
const RelayCoop::SlotState* HitTestChoosingP2Bank(const RelayCoop::DualHudState& hud, int x, int y);

int HitTestP2Slot(const RelayCoop::DualHudState& hud, int x, int y);
int HitTestChoosingSeed(const RelayCoop::DualHudState& hud, int x, int y);
int HitTestPerkVoteOption(const RelayCoop::DualHudState& hud, int x, int y);

void DrawDualHud(
	LawnApp& app,
	Sexy::Graphics* g,
	const RelayCoop::DualHudState& hud,
	const DualHudDrawContext& ctx);

int HitTestDraftOption(int count, int x, int y);
void DrawPlantDraft(
	LawnApp& app,
	Sexy::Graphics* g,
	const RelayCoop::DualHudState& hud,
	std::span<const SeedType> options,
	int round,
	int total,
	int hoverOption);

void DrawPerkVoteOverlay(
	LawnApp& app,
	Sexy::Graphics* g,
	const RelayCoop::DualHudState& hud,
	bool interactive,
	int hoverOption);

void DrawChoosingOverlay(
	LawnApp& app,
	Sexy::Graphics* g,
	const RelayCoop::DualHudState& hud,
	bool choosingImitater,
	int hoverIndex,
	int mouseX,
	int mouseY);
} // namespace CoopHudView
