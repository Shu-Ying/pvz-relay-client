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
#include "CoopHudLayout.h"
#include "../../ConstEnums.h"
#include "graphics/Graphics.h"

#include <optional>
#include <span>

class LawnApp;
class Board;

namespace CoopHudView
{
struct DualHudDrawContext
{
	Board* hostBoard = nullptr;
	RelayCoop::Role localRole = RelayCoop::Role::Solo;
	std::optional<RelayCoop::CursorState> p1Cursor;
	std::optional<RelayCoop::CursorState> p2Cursor;
	uint8_t localSelectedSlot = 255;
	uint8_t localSelectedTool = 0; // 0=none, 1=shovel, 2=butter rain
	bool hasPool = false;
	bool hasRoof = false;
	bool giftBank = false;
	bool drawBanks = true;
	bool drawTools = true;
	bool drawCards = true;
	bool shovelVisible = true;
	bool drawLawnCursors = true;
	bool drawProgress = true;
};

CoopHudLayout::TopHudLayout GetLayout(const LawnApp& app, int slots = 0, bool remoteGlove = false);
Sexy::Rect GloveRect(const CoopHudLayout::TopHudLayout& layout);
void DrawGlove(LawnApp& app, Sexy::Graphics* g, const Sexy::Rect& rect, bool coop, bool held, int ticks, bool local, int trophyTier = 0);
Sexy::Rect SlotRect(const CoopHudLayout::TopHudLayout& layout, int owner, int displayOrder);
Sexy::Rect ToolRect(const CoopHudLayout::TopHudLayout& layout, int owner);
Sexy::Rect MenuRect(const LawnApp& app);
void DrawProgress(LawnApp& app, Sexy::Graphics* g, const RelayCoop::DualHudState::Progress& progress);
Sexy::Rect ChoosingReadyRect(const CoopHudLayout::TopHudLayout& layout);
bool CanChooseImitater(const RelayCoop::DualHudState& hud);
const RelayCoop::SlotState* ChoosingSlotForSeed(const RelayCoop::DualHudState& hud, uint8_t seed);
const RelayCoop::SlotState* HitTestChoosingP2Bank(const CoopHudLayout::TopHudLayout& layout, const RelayCoop::DualHudState& hud, int x, int y);

int HitTestP2Slot(const CoopHudLayout::TopHudLayout& layout, const RelayCoop::DualHudState& hud, int x, int y);
int HitTestChoosingSeed(const CoopHudLayout::TopHudLayout& layout, const RelayCoop::DualHudState& hud, int x, int y, bool extension);
int HitTestPerkVoteOption(const RelayCoop::DualHudState& hud, int x, int y);

void DrawDualHud(
	LawnApp& app,
	Sexy::Graphics* g,
	const RelayCoop::DualHudState& hud,
	const DualHudDrawContext& ctx);

int HitTestDraftOption(int count, int x, int y);
int HitTestPlantDraftOption(int count, int x, int y);
void DrawPlantDraft(
	LawnApp& app,
	Sexy::Graphics* g,
	const RelayCoop::DualHudState& hud,
	std::span<const SeedType> options,
	int round,
	int total,
	int mouseX,
	int mouseY,
	bool refreshAllowed = true,
	bool refreshPending = false);

void DrawDraftVotes(LawnApp& app, Sexy::Graphics* g, const Sexy::Rect& card, int index, int p1, int p2);
void DrawPerkVoteOverlay(
	LawnApp& app,
	Sexy::Graphics* g,
	const RelayCoop::DualHudState& hud,
	bool interactive,
	int mouseX,
	int mouseY,
	bool refreshAllowed = true,
	bool refreshPending = false);

void DrawChoosingOverlay(
	LawnApp& app,
	Sexy::Graphics* g,
	const RelayCoop::DualHudState& hud,
	bool extension,
	int hoverIndex,
	int mouseX,
	int mouseY);
} // namespace CoopHudView
