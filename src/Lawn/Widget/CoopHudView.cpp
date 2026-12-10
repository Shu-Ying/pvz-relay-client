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
#include "AwardScreen.h"
#include "GameButton.h"
#include "SeedChooserScreen.h"
#include "../Board.h"
#include "../SeedPacket.h"
#include "../System/LawnEnvironment.h"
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

Rect ChoosingBankSlotRect(const RelayCoop::SlotState& slot)
{
	const int bankX = slot.owner == RelayCoop::Role::P2 ? Board::CoopPartnerBankX : 0;
	return Rect(bankX + Board::CoopFirstCardX + slot.displayOrder * SEED_PACKET_WIDTH, 8,
		SEED_PACKET_WIDTH, SEED_PACKET_HEIGHT);
}

void DrawChoosingBanks(Graphics* g, const RelayCoop::DualHudState& hud)
{
	for (const int x : {0, Board::CoopPartnerBankX})
	{
		Graphics bank(*g);
		bank.ClipRect(x, 0, Board::CoopBankPanelWidth, IMAGE_SEEDBANK->mHeight);
		bank.DrawImage(IMAGE_SEEDBANK, x, 0);
		bank.SetColor(Color(63, 46, 33));
		bank.FillRect(x + 5, 28, Board::CoopFirstCardX - 7, 54);
		const bool p2 = x != 0;
		PvzpDrawString(&bank, p2 ? "2P" : "1P", x + 22, 52, FONT_CONTINUUMBOLD14,
			Color(245, 232, 188), DS_ALIGN_CENTER);
		PvzpDrawString(&bank, std::to_string(p2 ? hud.p2Sun : hud.p1Sun), x + 22, 78,
			FONT_CONTINUUMBOLD14, Color(255, 232, 139), DS_ALIGN_CENTER);
	}

	for (const auto& slot : hud.slots)
	{
		const Rect r = ChoosingBankSlotRect(slot);
		if (slot.seed >= NUM_SEEDS_IN_CHOOSER)
			g->DrawImage(IMAGE_SEEDPACKETSILHOUETTE, r.mX, r.mY);
		else
			DrawSeedPacket(g, r.mX, r.mY, static_cast<SeedType>(slot.seed),
				slot.imitater < NUM_SEEDS_IN_CHOOSER ? static_cast<SeedType>(slot.imitater) : SEED_NONE,
				0, 255, true, false);
	}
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
	return Rect(154, 545, 156, 42);
}

const RelayCoop::SlotState* ChoosingSlotForSeed(const RelayCoop::DualHudState& hud, uint8_t seed)
{
	const auto slot = std::ranges::find_if(hud.slots, [seed](const RelayCoop::SlotState& slot) {
		return slot.seed == seed || (slot.seed == SEED_IMITATER && slot.imitater == seed);
	});
	return slot != hud.slots.end() ? &*slot : nullptr;
}

const RelayCoop::SlotState* HitTestChoosingP2Bank(const RelayCoop::DualHudState& hud, int x, int y)
{
	const auto slot = std::ranges::find_if(hud.slots, [x, y](const RelayCoop::SlotState& slot) {
		return slot.owner == RelayCoop::Role::P2 && slot.seed < NUM_SEEDS_IN_CHOOSER &&
			!(slot.flags & 8) && ChoosingBankSlotRect(slot).Contains(x, y);
	});
	return slot != hud.slots.end() ? &*slot : nullptr;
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
		const auto seed = hud.seedPool[static_cast<size_t>(i)];
		if (seed < NUM_SEEDS_IN_CHOOSER && SeedChooserScreen::RelaySeedRect(static_cast<SeedType>(seed)).Contains(x, y))
			return i;
	}
	return -1;
}

int HitTestPerkVoteOption(const RelayCoop::DualHudState& hud, int x, int y)
{
	return HitTestDraftOption(static_cast<int>(hud.voteOptions.size()), x, y);
}

int HitTestDraftOption(int count, int x, int y)
{
	for (int i = 0; i < count; ++i)
	{
		if (SeedChooserScreen::RelayDraftCardRect(BOARD_WIDTH, count, i).Contains(x, y))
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
			const int y = LawnEnvironment::GridDrawY(cur->col, cur->row, ctx.hasPool, ctx.hasRoof);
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

void DrawPlantDraft(
	LawnApp& app,
	Graphics* g,
	const RelayCoop::DualHudState& hud,
	std::span<const SeedType> options,
	int round,
	int total,
	int hoverOption)
{
	DrawChoosingBanks(g, hud);
	const auto title = std::vformat(app.GetString("RELAY_OPENING_PLANT_TITLE", "Choose a plant to add ({}/{})"),
		std::make_format_args(round, total));
	SeedChooserScreen::DrawRelayDraftPanel(g, BOARD_WIDTH, title);
	const int count = static_cast<int>(options.size());
	for (int i = 0; i < count; ++i)
	{
		const Rect card = SeedChooserScreen::RelayDraftCardRect(BOARD_WIDTH, count, i);
		AwardScreen::DrawPlantRewardCard(g, card, options[i]);
		if (hoverOption == i)
		{
			g->SetColor(Color(230, 194, 120));
			g->DrawRect(card.mX, card.mY, card.mWidth - 1, card.mHeight - 1);
		}
	}
}

void DrawPerkVoteOverlay(
	LawnApp& app,
	Graphics* g,
	const RelayCoop::DualHudState& hud,
	bool interactive,
	int hoverOption)
{
	g->SetColor(Color(14, 18, 12, 132));
	g->FillFullScreenRect();

	if (interactive)
		DrawChoosingBanks(g, hud);
	SeedChooserScreen::DrawRelayDraftPanel(g, BOARD_WIDTH,
		app.GetString("RELAY_ROOM_COOP_VOTE_TITLE", "Co-op Hex Vote"));
	const Color text(255, 246, 207);

	const auto definitions = GetRelayPerkDefinitions();
	const auto quality = static_cast<RelayPerkQuality>(RelayCoop::VoteRevisionQuality(hud.voteRevision));
	const int count = std::min<int>(static_cast<int>(hud.voteOptions.size()), 3);
	for (int i = 0; i < count; ++i)
	{
		const auto& id = hud.voteOptions[static_cast<size_t>(i)];
		const auto perk = std::ranges::find(definitions, std::string_view(id), &RelayPerkDefinition::id);
		if (perk == definitions.end())
			continue;

		const Rect card = SeedChooserScreen::RelayDraftCardRect(BOARD_WIDTH, count, i);
		SeedChooserScreen::DrawRelayAugmentCard(g, &app, card, *perk, quality,
			interactive && hoverOption == i, hud.p2Vote == i);
		const auto votes = std::string(hud.p1Vote == i ? "1P " : "") + (hud.p2Vote == i ? "2P" : "");
		PvzpDrawString(g, votes, card.mX + card.mWidth / 2, card.mY + card.mHeight - 10,
			FONT_BRIANNETOD16, text, DS_ALIGN_CENTER);
	}

	PvzpDrawString(g, std::to_string((std::min<uint32_t>(hud.voteRemainingMs, 20000) + 999) / 1000),
		BOARD_WIDTH / 2, 492, FONT_DWARVENTODCRAFT18YELLOW, text, DS_ALIGN_CENTER);
}

void DrawChoosingOverlay(
	LawnApp& app,
	Graphics* g,
	const RelayCoop::DualHudState& hud,
	bool choosingImitater,
	int hoverIndex,
	int mouseX,
	int mouseY)
{
	Graphics chooser(*g);
	chooser.SetLinearBlend(true);
	const bool hasImitater = std::ranges::find(hud.seedPool, SEED_IMITATER) != hud.seedPool.end();
	SeedChooserScreen::DrawSeedChooserBackground(&chooser, hasImitater);
	DrawChoosingBanks(&chooser, hud);
	PvzpDrawString(&chooser, app.GetString("RELAY_ROOM_COOP_CHOOSE_TITLE", "Co-op Seed Selection"),
		229, 110, FONT_DWARVENTODCRAFT18YELLOW, Color::White, DS_ALIGN_CENTER);

	const int hoveredSeed = hoverIndex >= 0 && hoverIndex < static_cast<int>(hud.seedPool.size())
		? hud.seedPool[static_cast<size_t>(hoverIndex)] : -1;
	for (int i = 0; i < NUM_SEEDS_IN_CHOOSER; ++i)
	{
		const auto seed = static_cast<SeedType>(i);
		if (seed == SEED_IMITATER && !hasImitater)
			continue;
		const Rect r = SeedChooserScreen::RelaySeedRect(seed);
		const bool available = std::ranges::find(hud.seedPool, seed) != hud.seedPool.end();
		const auto* chosen = available ? ChoosingSlotForSeed(hud, static_cast<uint8_t>(seed)) : nullptr;
		if (seed == SEED_IMITATER)
			chooser.DrawImage(chosen ? IMAGE_IMITATERSEEDDISABLED : IMAGE_IMITATERSEED, r.mX, r.mY);
		else if (available)
			DrawSeedPacket(&chooser, r.mX, r.mY, seed, SEED_NONE, 0, chosen ? 55 : 255, true, false);
		else
			chooser.DrawImage(IMAGE_SEEDPACKETSILHOUETTE, r.mX, r.mY);

		if (chosen)
		{
			const bool p2 = chosen->owner == RelayCoop::Role::P2;
			PvzpDrawString(&chooser, p2 ? "2P" : "1P", r.mX + 4, r.mY + 15, FONT_BRIANNETOD12,
				p2 ? Color(128, 236, 255) : Color(255, 220, 128), DS_ALIGN_LEFT);
		}
		if (i == hoveredSeed || (seed == SEED_IMITATER && choosingImitater))
		{
			chooser.SetColor(Color(255, 223, 124));
			chooser.DrawRect(r.mX, r.mY, r.mWidth - 1, r.mHeight - 1);
		}
	}

	const bool ready = (hud.readyMask & 2) != 0;
	const Rect button = ChoosingReadyRect();
	chooser.DrawImage(IMAGE_SEEDCHOOSER_BUTTON, button.mX, button.mY);
	if (button.Contains(mouseX, mouseY))
		chooser.DrawImage(IMAGE_SEEDCHOOSER_BUTTON_GLOW, button.mX, button.mY);
	const auto label = choosingImitater ? std::string("[DIALOG_BUTTON_CANCEL]") :
		ready ? app.GetString("RELAY_ROOM_UNREADY", "Cancel Ready") : app.GetString("RELAY_ROOM_READY", "Ready");
	PvzpDrawString(&chooser, label, button.mX + button.mWidth / 2, button.mY + 28,
		FONT_DWARVENTODCRAFT18YELLOW, Color::White, DS_ALIGN_CENTER);

	if (choosingImitater)
		PvzpDrawString(&chooser, app.GetString("RELAY_ROOM_COOP_IMITATER_TARGET", "Choose an Imitater target"),
			632, 567, FONT_DWARVENTODCRAFT15, Color::White, DS_ALIGN_CENTER);
	else
	{
		const auto status = [&](uint8_t mask) {
			return (hud.readyMask & mask) ? app.GetString("RELAY_ROOM_READY", "Ready") :
				app.GetString("RELAY_ROOM_COOP_CHOOSING", "Choosing cards...");
		};
		PvzpDrawString(&chooser, std::format("1P {}    2P {}", status(1), status(2)),
			632, 567, FONT_BRIANNETOD16, Color::White, DS_ALIGN_CENTER);
	}
}
} // namespace CoopHudView
