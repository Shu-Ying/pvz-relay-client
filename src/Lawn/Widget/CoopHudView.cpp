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

#include "CoopHudView.h"
#include "GameButton.h"
#include "../Board.h"
#include "../Plant.h"
#include "../SeedPacket.h"
#include "../System/RelayPerks.h"
#include "../../LawnApp.h"
#include "../../Resources.h"
#include "../../GameConstants.h"
#include "../../PvzpLib/PvzpCommon.h"
#include "../../PvzpLib/PvzpStringFile.h"

#include <algorithm>
#include <format>

using namespace Sexy;

namespace CoopHudView
{
namespace
{
constexpr int kSlotW = 48;
constexpr int kSlotH = 66;
constexpr int kSlotPitch = 50;
constexpr int kLeftBarX = 6;
constexpr int kLeftBarY = 4;
constexpr int kRightBarX = 336;
constexpr int kRightBarY = 4;
constexpr int kSunBoxW = 54;

void DrawCompactSlot(Graphics* g, const Rect& r, const RelayCoop::SlotState& slot, bool selected, bool isP1)
{
	const bool ready = (slot.flags & 1) != 0;
	const bool cooling = (slot.flags & 2) != 0;
	const bool slotMachine = (slot.flags & 4) != 0;
	const bool forced = (slot.flags & 8) != 0;

	g->SetColor(selected ? Color(49, 108, 120, 235) : ready ? Color(78, 56, 33, 225) : Color(48, 38, 28, 225));
	g->FillRect(r);
	g->SetColor(selected ? Color(128, 238, 255) : isP1 ? Color(242, 196, 104) : Color(108, 210, 240));
	g->DrawRect(r);

	if (slot.seed < NUM_SEEDS_IN_CHOOSER)
	{
		const auto seed = static_cast<SeedType>(slot.seed);
		const auto imitater = slot.imitater < NUM_SEEDS_IN_CHOOSER ? static_cast<SeedType>(slot.imitater) : SEED_NONE;
		Graphics icon(*g);
		if (!ready)
		{
			icon.SetColorizeImages(true);
			icon.SetColor(Color(150, 150, 150, 220));
		}
		SeedPacketDrawSeed(&icon, static_cast<float>(r.mX + 3), static_cast<float>(r.mY + 6), seed, imitater, 0.0f, 0.0f, 0.85f);
	}

	if (cooling && slot.cooldownTotalTicks > 0 && slot.cooldownTicks > 0)
	{
		const int darkH = std::clamp(r.mHeight * static_cast<int>(slot.cooldownTicks) / static_cast<int>(slot.cooldownTotalTicks), 1, r.mHeight);
		g->SetColor(Color(0, 0, 0, 130));
		g->FillRect(r.mX, r.mY, r.mWidth, darkH);
	}

	if (slot.maxCharges > 1)
	{
		PvzpDrawString(g, std::format("x{}", slot.charges), r.mX + r.mWidth - 3, r.mY + 13,
			FONT_BRIANNETOD12, Color(140, 245, 190), DS_ALIGN_RIGHT);
	}
	if (slotMachine)
	{
		PvzpDrawString(g, "*", r.mX + 4, r.mY + 13, FONT_BRIANNETOD12, Color(255, 220, 96), DS_ALIGN_LEFT);
	}
	if (forced)
	{
		PvzpDrawString(g, "L", r.mX + 4, r.mY + 13, FONT_BRIANNETOD12, Color(255, 160, 120), DS_ALIGN_LEFT);
	}

	PvzpDrawString(g, std::to_string(slot.price), r.mX + r.mWidth / 2, r.mY + r.mHeight - 4,
		FONT_BRIANNETOD12, ready ? Color(255, 245, 196) : Color(176, 176, 176), DS_ALIGN_CENTER);
}

int TileX(int col)
{
	return LAWN_XMIN + col * LAWN_TILE_WIDTH;
}

int TileY(int row, bool hasPool, bool hasRoof)
{
	constexpr int kTileHeightNormal = 100;
	constexpr int kTileHeightPool = 85;
	if (hasPool)
		return LAWN_YMIN + row * kTileHeightPool;
	if (hasRoof)
		return LAWN_YMIN + row * kTileHeightPool;
	return LAWN_YMIN + row * kTileHeightNormal;
}
} // namespace

Rect P1BankRect()
{
	return Rect(kLeftBarX, kLeftBarY, kSunBoxW + 5 * kSlotPitch + 44, kSlotH + 8);
}

Rect P2BankRect()
{
	return Rect(kRightBarX, kRightBarY, kSunBoxW + 5 * kSlotPitch + 86, kSlotH + 8);
}

Rect P2SlotRect(int displayOrder)
{
	return Rect(kRightBarX + kSunBoxW + 6 + displayOrder * kSlotPitch, kRightBarY + 4, kSlotW, kSlotH);
}

Rect ButterRainButtonRect()
{
	return Rect(kRightBarX + kSunBoxW + 6 + 5 * kSlotPitch + 4, kRightBarY + 12, 76, 48);
}

Rect ChoosingReadyRect()
{
	return Rect(BOARD_WIDTH / 2 - 78, BOARD_HEIGHT - 56, 156, 38);
}

Rect ChoosingSeedRect(int poolIndex)
{
	const int col = poolIndex % 8;
	const int row = poolIndex / 8;
	return Rect(42 + col * 90, 96 + row * 66, 84, 60);
}

Rect PerkVoteCardRect(int optionIndex)
{
	return Rect(104 + optionIndex * 204, 156, 184, 246);
}

int HitTestP2Slot(const RelayCoop::DualHudState& hud, int x, int y)
{
	for (const auto& slot : hud.slots)
	{
		if (slot.owner == RelayCoop::Role::P2 && P2SlotRect(slot.displayOrder).Contains(x, y))
			return static_cast<int>(slot.slotId);
	}
	return -1;
}

int HitTestChoosingSeed(const RelayCoop::DualHudState& hud, int x, int y)
{
	for (int i = 0; i < static_cast<int>(hud.seedPool.size()); ++i)
	{
		if (ChoosingSeedRect(i).Contains(x, y))
			return i;
	}
	return -1;
}

int HitTestPerkVoteOption(const RelayCoop::DualHudState& hud, int x, int y)
{
	const int count = std::min<int>(static_cast<int>(hud.voteOptions.size()), 3);
	for (int i = 0; i < count; ++i)
	{
		if (PerkVoteCardRect(i).Contains(x, y))
			return i;
	}
	return -1;
}

void DrawDualHud(
	LawnApp& app,
	Graphics* g,
	const RelayCoop::DualHudState& hud,
	const DualHudDrawContext& ctx)
{
	if (ctx.drawP1Bar)
	{
		const Rect p1Bar = P1BankRect();
		g->SetColor(Color(42, 31, 20, 210));
		g->FillRect(p1Bar);
		g->SetColor(Color(232, 186, 94, 230));
		g->DrawRect(p1Bar);

		if (IMAGE_SUNBANK)
			g->DrawImage(IMAGE_SUNBANK, p1Bar.mX + 4, p1Bar.mY + 4, Rect(0, 0, kSunBoxW - 6, kSlotH));
		PvzpDrawString(g, "1P", p1Bar.mX + 27, p1Bar.mY + 20, FONT_BRIANNETOD12, Color(255, 224, 128), DS_ALIGN_CENTER);
		PvzpDrawString(g, std::to_string(hud.p1Sun), p1Bar.mX + 27, p1Bar.mY + 56, FONT_CONTINUUMBOLD14, Color::Black, DS_ALIGN_CENTER);

		for (const auto& slot : hud.slots)
		{
			if (slot.owner != RelayCoop::Role::P1)
				continue;
			const Rect sr(p1Bar.mX + kSunBoxW + 4 + slot.displayOrder * kSlotPitch, p1Bar.mY + 4, kSlotW, kSlotH);
			const bool sel = ctx.p1Cursor && ctx.p1Cursor->slotId == slot.slotId;
			DrawCompactSlot(g, sr, slot, sel, true);
		}
		if (IMAGE_SHOVEL)
			PvzpDrawImageScaledF(g, IMAGE_SHOVEL, static_cast<float>(p1Bar.mX + kSunBoxW + 4 + 5 * kSlotPitch + 2),
				static_cast<float>(p1Bar.mY + 14), 0.72f, 0.72f);
	}

	if (ctx.drawP2Bar)
	{
		const Rect p2Bar = P2BankRect();
		g->SetColor(Color(24, 38, 48, 215));
		g->FillRect(p2Bar);
		g->SetColor(Color(108, 210, 240, 230));
		g->DrawRect(p2Bar);

		if (IMAGE_SUNBANK)
			g->DrawImage(IMAGE_SUNBANK, p2Bar.mX + 4, p2Bar.mY + 4, Rect(0, 0, kSunBoxW - 6, kSlotH));
		PvzpDrawString(g, "2P", p2Bar.mX + 27, p2Bar.mY + 20, FONT_BRIANNETOD12, Color(148, 235, 255), DS_ALIGN_CENTER);
		PvzpDrawString(g, std::to_string(hud.p2Sun), p2Bar.mX + 27, p2Bar.mY + 56, FONT_CONTINUUMBOLD14, Color::Black, DS_ALIGN_CENTER);

		for (const auto& slot : hud.slots)
		{
			if (slot.owner != RelayCoop::Role::P2)
				continue;
			const Rect sr = P2SlotRect(slot.displayOrder);
			const bool sel = ctx.localSelectedSlot == slot.slotId ||
				(ctx.p2Cursor && ctx.p2Cursor->slotId == slot.slotId);
			DrawCompactSlot(g, sr, slot, sel, false);
		}

		const Rect butter = ButterRainButtonRect();
		const auto butterLabel = app.GetString("RELAY_ROOM_COOP_BUTTER_RAIN", "Butter Rain");
		const std::string text = hud.butterCooldownTicks > 0
			? std::to_string((hud.butterCooldownTicks + 99) / 100)
			: butterLabel;
		DrawStoneButton(g, butter.mX, butter.mY, butter.mWidth, butter.mHeight,
			ctx.localSelectedTool == 2, false, text);
		if (hud.butterCooldownTicks > 0)
		{
			const int darkH = std::clamp(butter.mHeight * static_cast<int>(hud.butterCooldownTicks) / 4500, 1, butter.mHeight);
			g->SetColor(Color(0, 0, 0, 115));
			g->FillRect(butter.mX, butter.mY + butter.mHeight - darkH, butter.mWidth, darkH);
		}
	}

	if (ctx.drawLawnCursors)
	{
		const auto drawCursor = [&](const std::optional<RelayCoop::CursorState>& cur, const Color& boxColor, const Color& ghostTint) {
			if (!cur || cur->col >= MAX_GRID_SIZE_X || cur->row >= MAX_GRID_SIZE_Y)
				return;
			const int x = TileX(cur->col);
			const int y = TileY(cur->row, ctx.hasPool, ctx.hasRoof);
			g->SetColor(boxColor);
			g->DrawRect(x + 3, y + 3, LAWN_TILE_WIDTH - 6, 72);
			g->DrawRect(x + 4, y + 4, LAWN_TILE_WIDTH - 8, 70);
			if (cur->slotId < hud.slots.size())
			{
				const auto& slot = hud.slots[cur->slotId];
				if (slot.seed < NUM_SEEDS_IN_CHOOSER && slot.version == cur->slotVersion)
				{
					Graphics preview(*g);
					preview.SetColorizeImages(true);
					preview.SetColor(ghostTint);
					const auto seed = static_cast<SeedType>(slot.seed);
					const auto imitater = slot.imitater < NUM_SEEDS_IN_CHOOSER ? static_cast<SeedType>(slot.imitater) : SEED_NONE;
					SeedPacketDrawSeed(&preview, static_cast<float>(x + 6), static_cast<float>(y + 5), seed, imitater, 0.0f, 0.0f, 1.0f);
				}
			}
		};
		drawCursor(ctx.p1Cursor, Color(248, 198, 92, 200), Color(255, 224, 160, 128));
		drawCursor(ctx.p2Cursor, Color(108, 220, 248, 200), Color(155, 234, 255, 128));
	}
}

void DrawPerkVoteOverlay(
	LawnApp& app,
	Graphics* g,
	const RelayCoop::DualHudState& hud,
	bool interactive,
	int hoverOption)
{
	g->SetColor(Color(14, 18, 12, 168));
	g->FillRect(0, 0, BOARD_WIDTH, BOARD_HEIGHT);

	PvzpDrawString(g, app.GetString("RELAY_ROOM_COOP_VOTE_TITLE", "Co-op Hex Vote"),
		BOARD_WIDTH / 2, 112, FONT_HOUSEOFTERROR28, Color(255, 232, 164), DS_ALIGN_CENTER);

	const auto definitions = GetRelayPerkDefinitions();
	const int count = std::min<int>(static_cast<int>(hud.voteOptions.size()), 3);
	for (int i = 0; i < count; ++i)
	{
		const Rect card = PerkVoteCardRect(i);
		const bool hovered = interactive && hoverOption == i;
		const bool p2Picked = hud.p2Vote == i;
		g->SetColor(p2Picked ? Color(54, 88, 96, 245) : hovered ? Color(86, 70, 48, 245) : Color(64, 52, 36, 240));
		g->FillRect(card);
		g->SetColor(p2Picked ? Color(120, 236, 255) : Color(216, 184, 120));
		g->DrawRect(card);

		const auto& id = hud.voteOptions[static_cast<size_t>(i)];
		const auto perk = std::ranges::find(definitions, std::string_view(id), &RelayPerkDefinition::id);
		const std::string name = perk == definitions.end() ? id : app.GetString(perk->nameKey, perk->name);
		const std::string desc = perk == definitions.end() ? std::string{} : app.GetString(perk->descriptionKey, perk->description);

		PvzpDrawStringWrapped(g, name, Rect(card.mX + 10, card.mY + 14, card.mWidth - 20, 44),
			FONT_DWARVENTODCRAFT15, Color(255, 232, 152), DS_ALIGN_CENTER);
		if (!desc.empty())
		{
			PvzpDrawStringWrapped(g, desc, Rect(card.mX + 12, card.mY + 66, card.mWidth - 24, 130),
				FONT_BRIANNETOD12, Color(236, 230, 212), DS_ALIGN_CENTER);
		}

		std::string votes;
		if (hud.p1Vote == i)
			votes += "1P ";
		if (hud.p2Vote == i)
			votes += "2P";
		if (!votes.empty())
		{
			PvzpDrawString(g, votes, card.mX + card.mWidth / 2, card.mY + card.mHeight - 14,
				FONT_BRIANNETOD16, Color(132, 240, 255), DS_ALIGN_CENTER);
		}
	}

	const uint32_t clampedMs = std::min<uint32_t>(hud.voteRemainingMs, 20000);
	const Rect bar(180, 424, 440, 16);
	g->SetColor(Color(32, 28, 22, 220));
	g->FillRect(bar);
	const int fillW = static_cast<int>(static_cast<uint64_t>(bar.mWidth) * clampedMs / 20000);
	if (fillW > 0)
	{
		g->SetColor(hud.p1Vote < 3 && hud.p1Vote == hud.p2Vote ? Color(108, 232, 160) : Color(242, 196, 88));
		g->FillRect(bar.mX, bar.mY, fillW, bar.mHeight);
	}
	g->SetColor(Color(220, 196, 140));
	g->DrawRect(bar);
	PvzpDrawString(g, std::format("{}s", (clampedMs + 999) / 1000),
		BOARD_WIDTH / 2, 464, FONT_DWARVENTODCRAFT15, Color(255, 240, 180), DS_ALIGN_CENTER);
}

void DrawChoosingOverlay(
	LawnApp& app,
	Graphics* g,
	const RelayCoop::DualHudState& hud,
	bool interactive,
	bool choosingImitater,
	int hoverIndex)
{
	g->SetColor(Color(16, 22, 14, 188));
	g->FillRect(0, 0, BOARD_WIDTH, BOARD_HEIGHT);

	PvzpDrawString(g, app.GetString("RELAY_ROOM_COOP_CHOOSE_TITLE", "Co-op Seed Selection"),
		BOARD_WIDTH / 2, 46, FONT_HOUSEOFTERROR28, Color(255, 232, 164), DS_ALIGN_CENTER);
	PvzpDrawString(g, std::format("1P {}   2P {}",
		(hud.readyMask & 1) ? app.GetString("RELAY_ROOM_READY", "Ready") : "...",
		(hud.readyMask & 2) ? app.GetString("RELAY_ROOM_READY", "Ready") : "..."),
		BOARD_WIDTH / 2, 74, FONT_BRIANNETOD12, Color(220, 236, 210), DS_ALIGN_CENTER);

	for (int i = 0; i < static_cast<int>(hud.seedPool.size()); ++i)
	{
		const uint8_t seedByte = hud.seedPool[static_cast<size_t>(i)];
		const Rect r = ChoosingSeedRect(i);
		const RelayCoop::SlotState* chosen = nullptr;
		for (const auto& s : hud.slots)
		{
			if (s.seed == seedByte || (s.seed == SEED_IMITATER && s.imitater == seedByte))
			{
				chosen = &s;
				break;
			}
		}

		const bool hovered = interactive && hoverIndex == i;
		g->SetColor(chosen ? Color(52, 56, 54, 230) : hovered ? Color(102, 78, 48, 240) : Color(76, 56, 34, 230));
		g->FillRect(r);
		g->SetColor(chosen ? (chosen->owner == RelayCoop::Role::P1 ? Color(242, 196, 104) : Color(108, 220, 248))
			: Color(196, 166, 112));
		g->DrawRect(r);

		if (seedByte < NUM_SEEDS_IN_CHOOSER)
		{
			Graphics icon(*g);
			if (chosen)
			{
				icon.SetColorizeImages(true);
				icon.SetColor(Color(150, 150, 150, 210));
			}
			SeedPacketDrawSeed(&icon, static_cast<float>(r.mX + 20), static_cast<float>(r.mY + 4),
				static_cast<SeedType>(seedByte), SEED_NONE, 0.0f, 0.0f, 0.72f);
		}

		if (chosen)
		{
			PvzpDrawString(g, chosen->owner == RelayCoop::Role::P1 ? "1P" : "2P",
				r.mX + 8, r.mY + 18, FONT_BRIANNETOD12,
				chosen->owner == RelayCoop::Role::P1 ? Color(255, 220, 128) : Color(128, 236, 255), DS_ALIGN_LEFT);
		}
		if (seedByte < NUM_SEEDS_IN_CHOOSER)
		{
			PvzpDrawString(g, Plant::GetNameString(static_cast<SeedType>(seedByte)),
				r.mX + r.mWidth / 2, r.mY + r.mHeight - 4, FONT_BRIANNETOD12, Color(246, 236, 210), DS_ALIGN_CENTER);
		}
	}

	if (interactive)
	{
		const bool ready = (hud.readyMask & 2) != 0;
		const auto label = choosingImitater
			? app.GetString("RELAY_ROOM_COOP_IMITATER_TARGET", "Choose an Imitater target")
			: ready ? app.GetString("RELAY_ROOM_UNREADY", "Cancel Ready") : app.GetString("RELAY_ROOM_READY", "Ready");
		const Rect r = ChoosingReadyRect();
		DrawStoneButton(g, r.mX, r.mY, r.mWidth, r.mHeight, ready, false, label);
	}
}
} // namespace CoopHudView
