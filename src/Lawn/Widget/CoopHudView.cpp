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
#include "../LawnCommon.h"
#include "../SeedPacket.h"
#include "../System/LawnEnvironment.h"
#include "../System/RelayPerks.h"
#include "../../LawnApp.h"
#include "../../Resources.h"
#include "../../GameConstants.h"
#include "graphics/GLInterface.h"
#include "../../PvzpLib/PvzpCommon.h"
#include "../../PvzpLib/PvzpStringFile.h"

#include <algorithm>
#include <format>
#include <SDL3/SDL_timer.h>

using namespace Sexy;

namespace CoopHudView
{
namespace
{
void DrawSlot(Graphics* g, const Rect& r, const RelayCoop::SlotState& slot, bool selected, int thePocketTick)
{
	Graphics card(*g);
	card.ClipRect(r);
	if (r.mWidth < CoopHudLayout::CardWidth)
		card.SetScale(static_cast<float>(r.mWidth) / CoopHudLayout::CardWidth, 1.0f, r.mX, r.mY);
	if (slot.seed >= NUM_SEEDS_IN_CHOOSER)
	{
		card.DrawImage(IMAGE_SEEDPACKETSILHOUETTE, r.mX, r.mY);
		if (thePocketTick >= 0)
			DrawPocketSlotLight(&card, r.mX, r.mY, thePocketTick, true);
		return;
	}
	const auto seed = static_cast<SeedType>(slot.seed);
	const auto imitater = slot.imitater < NUM_SEEDS_IN_CHOOSER ? static_cast<SeedType>(slot.imitater) : SEED_NONE;
	const bool magazine = slot.maxCharges > 1;
	const float recharge = slot.cooldownTotalTicks
		? std::clamp(static_cast<float>(slot.cooldownTicks) / slot.cooldownTotalTicks, 0.0f, 1.0f) : 0.0f;
	const bool usable = (slot.flags & 1) || selected;
	const float shade = magazine && slot.charges > 0 ? 0.0f : recharge;
	if (magazine)
		DrawMagazineCardBack(&card, r.mX, r.mY, seed, imitater, slot.charges, 0, 0);
	DrawSeedPacket(&card, r.mX, r.mY, seed, imitater, shade, usable ? 255 : 128,
		true, false, 0, slot.price, magazine, false, false, thePocketTick, shade > 0.0f || !(slot.flags & 1));
	DrawRelaySeedPacketEffects(&card, r.mX, r.mY, slot.cooldownTicks,
		slot.flags & 64, slot.flags & 4, slot.flags & 128);
	if (magazine)
		DrawMagazineDetails(&card, r.mX, r.mY, slot.cooldownTicks, slot.charges,
			static_cast<int>((1.0f - recharge) * 100), 0);
	if (slot.cooldownTicks && (!magazine || !slot.charges))
		DrawSeedCooldown(&card, r.mX, r.mY, (slot.cooldownTicks + 9) / 10);

	DrawSeedStarBadge(&card, r.mX, r.mY, (slot.flags >> 4) & 3, (slot.flags & 8) != 0);
	if ((slot.flags & 8) && IMAGE_LOCK)
		PvzpDrawImageScaledF(&card, IMAGE_LOCK, r.mX + 3, r.mY + 3,
			12.0f / IMAGE_LOCK->GetWidth(), 12.0f / IMAGE_LOCK->GetHeight());
}

void DrawWoodenBank(Graphics* g, int x, int cards, int pitch, int sun, int owner)
{
	using namespace CoopHudLayout;
	const int height = IMAGE_SEEDBANK->GetHeight();
	const int width = IMAGE_SEEDBANK->GetWidth();
	const int middle = cards * pitch;
	g->DrawImage(IMAGE_SEEDBANK, Rect(x, 0, SunWidth, height), Rect(0, 0, 74, height));
	if (middle > 0)
		g->DrawImage(IMAGE_SEEDBANK, Rect(x + SunWidth, 0, middle, height),
			Rect(85, 0, std::min(cards * CardWidth, width - 85 - EndCapWidth), height));
	g->DrawImage(IMAGE_SEEDBANK, x + SunWidth + middle, 0, Rect(width - EndCapWidth, 0, EndCapWidth, height));
	PvzpDrawString(g, owner ? "2P" : "1P", x + 25, 13, FONT_BRIANNETOD12, Color(255, 236, 174), DS_ALIGN_CENTER);
	PvzpDrawString(g, std::to_string(sun), x + 25, 78, FONT_CONTINUUMBOLD14, Color::Black, DS_ALIGN_CENTER);
}

void DrawWoodenTool(Graphics* g, const Rect& r, int owner, Image* icon, bool selected, int cooldown)
{
	Graphics tool(*g);
	if (selected)
	{
		tool.SetColorizeImages(true);
		tool.SetColor(Color(255, 239, 169));
	}
	tool.DrawImage(IMAGE_SHOVELBANK, r, Rect(0, 0, IMAGE_SHOVELBANK->GetWidth(), IMAGE_SHOVELBANK->GetHeight()));
	tool.SetColorizeImages(false);
	if (icon)
	{
		const float scale = std::min({1.0f, (r.mWidth - 8.0f) / icon->GetWidth(), 42.0f / icon->GetHeight()});
		PvzpDrawImageScaledF(&tool, icon, r.mX + (r.mWidth - scale * icon->GetWidth()) / 2,
			r.mY + 18 + (42 - scale * icon->GetHeight()) / 2, scale, scale);
	}
	if (cooldown > 0)
	{
		tool.SetColor(Color(0, 0, 0, 120));
		const int h = (r.mHeight - 17) * std::min(cooldown, 4500) / 4500;
		tool.FillRect(r.mX + 4, r.mY + r.mHeight - h - 4, r.mWidth - 8, h);
		PvzpDrawString(&tool, std::to_string((cooldown + 99) / 100), r.mX + r.mWidth / 2, r.mY + 51,
			FONT_CONTINUUMBOLD14, Color::White, DS_ALIGN_CENTER);
	}
	PvzpDrawString(&tool, owner ? "2P" : "1P", r.mX + r.mWidth / 2, r.mY + 13,
		FONT_BRIANNETOD12, Color(255, 235, 169), DS_ALIGN_CENTER);
}

int TileX(int col)
{
	return LAWN_XMIN + col * LAWN_TILE_WIDTH;
}

void DrawChoosingBanks(LawnApp& app, Graphics* g, const RelayCoop::DualHudState& hud)
{
	DualHudDrawContext context;
	context.drawLawnCursors = false;
	DrawDualHud(app, g, hud, context);
}

} // namespace

CoopHudLayout::TopHudLayout GetLayout(const LawnApp& app, int slots)
{
	const auto* display = app.mGLInterface.get();
	if (display && display->HasPanoramicViewport())
	{
		const auto viewport = display->GetLogicalViewport();
		return CoopHudLayout::ForViewport(slots, viewport.mX, viewport.mX + viewport.mWidth);
	}
	return CoopHudLayout::ForViewport(slots, 0, BOARD_WIDTH);
}

Rect SlotRect(const CoopHudLayout::TopHudLayout& layout, int owner, int order)
{
	return Rect(layout.CardX(owner, order), 8, layout.cardPitch, CoopHudLayout::CardHeight);
}

Rect ToolRect(const CoopHudLayout::TopHudLayout& layout, int owner)
{
	return Rect(layout.ToolX(owner), 0, CoopHudLayout::ToolWidth, 78);
}

Rect MenuRect(const LawnApp& app)
{
	return Rect(GetLayout(app).RightAnchor(CoopHudLayout::MenuX + CoopHudLayout::MenuWidth) - CoopHudLayout::MenuWidth,
		-10, CoopHudLayout::MenuWidth, 46);
}

Rect ChoosingReadyRect(const CoopHudLayout::TopHudLayout& layout)
{
	return Rect(154 + layout.coopX, 545, 156, 42);
}

const RelayCoop::SlotState* ChoosingSlotForSeed(const RelayCoop::DualHudState& hud, uint8_t seed)
{
	const auto slot = std::ranges::find_if(hud.slots, [seed](const RelayCoop::SlotState& slot) {
		return slot.seed == seed || (slot.seed == SEED_IMITATER && slot.imitater == seed);
	});
	return slot != hud.slots.end() ? &*slot : nullptr;
}

const RelayCoop::SlotState* HitTestChoosingP2Bank(const CoopHudLayout::TopHudLayout& layout, const RelayCoop::DualHudState& hud, int x, int y)
{
	const auto slot = std::ranges::find_if(hud.slots, [&](const RelayCoop::SlotState& slot) {
		return slot.owner == RelayCoop::Role::P2 && slot.seed < NUM_SEEDS_IN_CHOOSER &&
			!(slot.flags & 8) && SlotRect(layout, 1, slot.displayOrder).Contains(x, y);
	});
	return slot != hud.slots.end() ? &*slot : nullptr;
}

int HitTestP2Slot(const CoopHudLayout::TopHudLayout& layout, const RelayCoop::DualHudState& hud, int x, int y)
{
	for (const auto& slot : hud.slots)
	{
		if (slot.owner == RelayCoop::Role::P2 && SlotRect(layout, 1, slot.displayOrder).Contains(x, y))
			return static_cast<int>(slot.slotId);
	}
	return -1;
}

int HitTestChoosingSeed(const CoopHudLayout::TopHudLayout& layout, const RelayCoop::DualHudState& hud, int x, int y)
{
	for (int i = 0; i < static_cast<int>(hud.seedPool.size()); ++i)
	{
		const auto seed = hud.seedPool[static_cast<size_t>(i)];
		if (seed < NUM_SEEDS_IN_CHOOSER && SeedChooserScreen::RelaySeedRect(static_cast<SeedType>(seed)).Contains(x - layout.coopX, y))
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
	const auto layout = GetLayout(app, static_cast<int>(hud.slots.size()));
	const auto localRole = ctx.hostBoard ? RelayCoop::Role::P1 : ctx.localRole;
	if (IMAGE_SEEDBANK)
	{
		DrawWoodenBank(g, layout.BankX(0), layout.p1Count, layout.cardPitch, hud.p1Sun, 0);
		DrawWoodenBank(g, layout.BankX(1), layout.p2Count, layout.cardPitch, hud.p2Sun, 1);
	}
	if (ctx.drawCards)
	{
		const auto& keys = app.mClientSettings.mSeedSlotKeys;
		for (const auto& slot : hud.slots)
		{
			const bool partner = slot.owner == RelayCoop::Role::P2;
			const auto& cursor = partner ? ctx.p2Cursor : ctx.p1Cursor;
			const bool selected = ctx.localSelectedSlot == slot.slotId || (cursor && cursor->slotId == slot.slotId);
			const int aPocketTick = slot.slotId == hud.bonusSlotIndex && !(slot.flags & 4)
				? static_cast<int>(SDL_GetTicks() / 10 % PocketSlotLightPeriodTicks) : -1;
			const auto rect = SlotRect(layout, partner, slot.displayOrder);
			auto* packet = ctx.hostBoard && slot.slotId < ctx.hostBoard->mSeedBank->mNumPackets
				? &ctx.hostBoard->mSeedBank->mSeedPackets[slot.slotId] : nullptr;
			if (packet && packet->mSlotMachineFlipTicks > 0)
			{
				Graphics reel(*g);
				reel.ClipRect(rect);
				reel.Translate(rect.mX, rect.mY);
				if (rect.mWidth < CoopHudLayout::CardWidth)
					reel.SetScale(static_cast<float>(rect.mWidth) / CoopHudLayout::CardWidth, 1.0f, 0, 0);
				packet->Draw(&reel);
			}
			else
				DrawSlot(g, rect, slot, selected, aPocketTick);

			if (IMAGE_SEEDBANK && slot.owner == localRole && slot.seed < NUM_SEEDS_IN_CHOOSER &&
				slot.displayOrder < keys.size() && (!packet || packet->mSlotMachineCountDown == 0))
			{
				const int bottom = std::min(rect.mY + rect.mHeight + 7, IMAGE_SEEDBANK->GetHeight() - 2);
				DrawShortcutLabel(g, app.GetClientShortcutLabel(keys[slot.displayOrder]),
					rect.mX + rect.mWidth - 2, bottom, rect.mWidth - 4);
			}
		}
	}
	if (ctx.drawTools && IMAGE_SHOVELBANK)
	{
		if (!IMAGE_REANIM_CORNPULT_BUTTER)
			Plant::PreloadPlantResources(SEED_KERNELPULT);
		auto* shovel = ctx.shovelVisible ? (ctx.superGlove ? IMAGE_ZEN_GARDENGLOVE : IMAGE_SHOVEL) : nullptr;
		const auto shovelRect = ToolRect(layout, 0);
		DrawWoodenTool(g, shovelRect, 0, shovel, ctx.p1Cursor && ctx.p1Cursor->tool == 1, 0);
		if (ctx.hostBoard && ctx.hostBoard->mShowShovel)
			DrawShortcutLabel(g, app.GetClientShortcutLabel(app.mClientSettings.mShovelKeys),
				shovelRect.mX + shovelRect.mWidth - 3, shovelRect.mY + shovelRect.mHeight - 4, shovelRect.mWidth - 6);
		const auto butterRect = ToolRect(layout, 1);
		DrawWoodenTool(g, butterRect, 1, IMAGE_REANIM_CORNPULT_BUTTER,
			ctx.localSelectedTool == 2 || (ctx.p2Cursor && ctx.p2Cursor->tool == 2), hud.butterCooldownTicks);
		if (localRole == RelayCoop::Role::P2)
			DrawShortcutLabel(g, app.GetClientShortcutLabel(app.mClientSettings.mShovelKeys),
				butterRect.mX + butterRect.mWidth - 3, butterRect.mY + butterRect.mHeight - 4, butterRect.mWidth - 6);
	}
	if (ctx.drawProgress && hud.progress)
		DrawProgress(app, g, *hud.progress);

	if (ctx.drawLawnCursors)
	{
		const auto drawCursor = [&](const std::optional<RelayCoop::CursorState>& cur, const Color& boxColor, const Color& ghostTint) {
			if (!cur || cur->col >= MAX_GRID_SIZE_X || cur->row >= MAX_GRID_SIZE_Y)
				return;
			const int x = TileX(cur->col);
			const int y = LawnEnvironment::GridDrawY(cur->col, cur->row, ctx.hasPool, ctx.hasRoof);
			const int rowHeight = LawnEnvironment::GridRowHeight(ctx.hasPool, ctx.hasRoof);
			const int top = LawnEnvironment::GridHitTopY(cur->col, ctx.hasRoof) + cur->row * rowHeight;
			const int lastRow = ctx.hasPool && !ctx.hasRoof ? MAX_GRID_SIZE_Y - 1 : MAX_GRID_SIZE_Y - 2;
			const int bottom = cur->row == lastRow ? BOARD_HEIGHT : std::min(top + rowHeight, BOARD_HEIGHT);
			if (cur->row > lastRow || bottom <= top + 8)
				return;
			g->SetColor(boxColor);
			g->DrawRect(x + 2, top + 2, LAWN_TILE_WIDTH - 4, bottom - top - 4);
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

void DrawProgress(LawnApp& app, Graphics* g, const RelayCoop::DualHudState::Progress& p)
{
	if (!p.waves || !IMAGE_FLAGMETER || !IMAGE_FLAGMETERPARTS || !IMAGE_FLAGMETERLEVELPROGRESS)
		return;
	constexpr int x = 600, y = 575;
	const int width = IMAGE_FLAGMETER->GetCelWidth(), height = IMAGE_FLAGMETER->GetCelHeight();
	g->DrawImageCel(IMAGE_FLAGMETER, x, y, 0);
	const int fill = PvzpAnimateCurve(0, PROGRESS_METER_COUNTER, p.width, 0, 143, CURVE_LINEAR);
	if (fill > 0)
	{
		const int left = width - fill - 7;
		g->DrawImage(IMAGE_FLAGMETER, Rect(x + left, y, fill, height), Rect(left, height, fill, height));
	}
	if (p.wavesPerFlag)
	{
		for (int wave = p.wavesPerFlag; wave <= p.waves; wave += p.wavesPerFlag)
		{
			const int raise = wave < p.wave ? 14 : wave == p.wave
				? PvzpAnimateCurve(100, 0, p.flagRaise, 0, 14, CURVE_LINEAR) : 0;
			const int flagX = PvzpAnimateCurve(0, p.waves, wave, 590 + width, 606, CURVE_LINEAR);
			g->DrawImageCel(IMAGE_FLAGMETERPARTS, flagX, 571, 1, 0);
			g->DrawImageCel(IMAGE_FLAGMETERPARTS, flagX, 572 - raise, 2, 0);
		}
	}
	g->DrawImage(IMAGE_FLAGMETERLEVELPROGRESS, 638, 589);
	const int head = PvzpAnimateCurve(0, PROGRESS_METER_COUNTER, p.width, 0, 135, CURVE_LINEAR);
	g->DrawImageCel(IMAGE_FLAGMETERPARTS, width - head + 580, 572, 0, 0);
	if (p.stages)
	{
		const auto stage = std::format("{} {}/{}", app.GetString("RELAY_STAGE_PROGRESS", "Stage"), p.stage, p.stages);
		PvzpDrawString(g, stage, x + width / 2, 554, FONT_DWARVENTODCRAFT12, Color(255, 235, 176), DS_ALIGN_CENTER);
	}
	std::string map;
	if (p.flags & 2)
		map = app.GetString("RELAY_MATCH_ZOMBOSS", "Dr. Zomboss");
	else if (p.flags & 1)
		map = app.GetString("RELAY_MUTATOR_LIGHTNING_NIGHT", "Lightning Night");
	else
	{
		switch (p.map)
		{
		case 1: map = app.GetString("HEX_TEST_MAP_NIGHT", "Night Lawn"); break;
		case 2: map = app.GetString("HEX_TEST_MAP_POOL", "Pool"); break;
		case 3: map = app.GetString("HEX_TEST_MAP_FOG", "Fog"); break;
		case 4: map = app.GetString("HEX_TEST_MAP_ROOF", "Roof"); break;
		default: map = app.GetString("HEX_TEST_MAP_DAY", "Day Lawn"); break;
		}
	}
	PvzpDrawString(g, map, 593, 595, FONT_HOUSEOFTERROR16, Color(224, 187, 98), DS_ALIGN_RIGHT);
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
	DrawChoosingBanks(app, g, hud);
	const auto title = std::vformat(app.GetString("RELAY_OPENING_PLANT_TITLE", "Choose a plant to add ({}/{})"),
		std::make_format_args(round, total));
	SeedChooserScreen::DrawRelayDraftPanel(g, BOARD_WIDTH, title);
	const int count = static_cast<int>(options.size());
	for (int i = 0; i < count; ++i)
	{
		const Rect card = SeedChooserScreen::RelayDraftCardRect(BOARD_WIDTH, count, i);
		AwardScreen::DrawPlantRewardCard(g, card, options[i]);
		const auto votes = std::string(hud.p1Vote == i ? "1P " : "") + (hud.p2Vote == i ? "2P" : "");
		PvzpDrawString(g, votes, card.mX + card.mWidth / 2, card.mY + card.mHeight - 10,
			FONT_BRIANNETOD16, Color(255, 236, 174), DS_ALIGN_CENTER);
		if (hoverOption == i)
		{
			g->SetColor(Color(230, 194, 120));
			g->DrawRect(card.mX, card.mY, card.mWidth - 1, card.mHeight - 1);
		}
	}
	PvzpDrawString(g, std::to_string((hud.voteRemainingMs + 999) / 1000), BOARD_WIDTH / 2, hud.refreshCosts ? 543 : 492,
		FONT_DWARVENTODCRAFT18YELLOW, Color(255, 236, 174), DS_ALIGN_CENTER);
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
		DrawChoosingBanks(app, g, hud);
	SeedChooserScreen::DrawRelayDraftPanel(g, BOARD_WIDTH,
		app.GetString("RELAY_OPENING_PERK_TITLE", "Choose an Augment"));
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
			interactive && hoverOption == i, false);
	}

	PvzpDrawString(g, std::to_string((std::min<uint32_t>(hud.voteRemainingMs, 20000) + 999) / 1000),
		BOARD_WIDTH / 2, interactive && hud.refreshCosts ? 543 : 492, FONT_DWARVENTODCRAFT18YELLOW, text, DS_ALIGN_CENTER);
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
	const auto layout = GetLayout(app, static_cast<int>(hud.slots.size()));
	Graphics panel(chooser);
	panel.Translate(layout.coopX, 0);
	SeedChooserScreen::DrawSeedChooserBackground(&panel, hasImitater);
	DrawChoosingBanks(app, &chooser, hud);
	PvzpDrawString(&chooser, app.GetString("RELAY_ROOM_COOP_CHOOSE_TITLE", "Co-op Seed Selection"),
		229 + layout.coopX, 110, FONT_DWARVENTODCRAFT18YELLOW, Color::White, DS_ALIGN_CENTER);

	const int hoveredSeed = hoverIndex >= 0 && hoverIndex < static_cast<int>(hud.seedPool.size())
		? hud.seedPool[static_cast<size_t>(hoverIndex)] : -1;
	for (int i = 0; i < NUM_SEEDS_IN_CHOOSER; ++i)
	{
		const auto seed = static_cast<SeedType>(i);
		if (seed == SEED_IMITATER && !hasImitater)
			continue;
		Rect r = SeedChooserScreen::RelaySeedRect(seed);
		r.mX += layout.coopX;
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
	const Rect button = ChoosingReadyRect(layout);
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
