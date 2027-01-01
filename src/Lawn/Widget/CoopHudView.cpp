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

#include "Lawn/System/ExtensionPlants.h"
#include "CoopHudView.h"
#include "AwardScreen.h"
#include "GameButton.h"
#include "RelayDraftUi.h"
#include "SeedChooserScreen.h"
#include "../Board.h"
#include "../LawnCommon.h"
#include "../SeedPacket.h"
#include "../System/LawnEnvironment.h"
#include "../System/RelayClient.h"
#include "../System/RelayPerks.h"
#include "../System/BattleHud.h"
#include "../System/SeedTrophyFrameStyle.h"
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
	const unsigned effectTick = static_cast<unsigned>(SDL_GetTicks() / 10);
	if (magazine)
		DrawMagazineCardBack(&card, r.mX, r.mY, seed, imitater, slot.charges, 0, 0);
	DrawSeedPacket(&card, r.mX, r.mY, seed, imitater, shade, usable ? 255 : 128,
		true, false, 0, slot.price, magazine, false, false, thePocketTick, shade > 0.0f || !(slot.flags & 1));
	DrawRelaySeedPacketEffects(&card, r.mX, r.mY, effectTick,
		slot.flags & 64, slot.flags & 4, slot.flags & 128);
	if (magazine)
		DrawMagazineDetails(&card, r.mX, r.mY, effectTick, slot.charges,
			static_cast<int>((1.0f - recharge) * 100), 0);
	if (slot.cooldownTicks && (!magazine || !slot.charges))
		DrawSeedCooldown(&card, r.mX, r.mY, (slot.cooldownTicks + 9) / 10);

	DrawSeedStarBadge(&card, r.mX, r.mY, (slot.flags >> 4) & 3, (slot.flags & 8) != 0);
	if ((slot.flags & 8) && IMAGE_LOCK)
		PvzpDrawImageScaledF(&card, IMAGE_LOCK, r.mX + 3, r.mY + 3,
			12.0f / IMAGE_LOCK->GetWidth(), 12.0f / IMAGE_LOCK->GetHeight());
	if (selected && r.mWidth > 4 && r.mHeight > 4)
	{
		const Color warmGold(0xF5, 0xD7, 0x6E);
		BattleHud::DrawBeveledOutline(g, r.mX, r.mY, r.mWidth, r.mHeight, 2, warmGold);
		BattleHud::DrawBeveledOutline(g, r.mX + 1, r.mY + 1, r.mWidth - 2, r.mHeight - 2, 2, warmGold);
	}
}

void DrawWoodenBank(Graphics* g, int x, int cards, int pitch, int sun, int owner, uint8_t trophyTier)
{
	using namespace CoopHudLayout;
	Image* bankImg = SeedTrophyFrameStyle::GetTrophyImage(IMAGE_SEEDBANK, trophyTier);
	const int height = bankImg->GetHeight();
	const int width = bankImg->GetWidth();
	const int middle = cards * pitch;
	const int totalW = SunWidth + middle + EndCapWidth;
	g->DrawImage(bankImg, Rect(x, 0, SunWidth, height), Rect(0, 0, 74, height));
	if (middle > 0)
		g->DrawImage(bankImg, Rect(x + SunWidth, 0, middle, height),
			Rect(85, 0, std::min(cards * CardWidth, width - 85 - EndCapWidth), height));
	g->DrawImage(bankImg, x + SunWidth + middle, 0, Rect(width - EndCapWidth, 0, EndCapWidth, height));
	if (trophyTier > 0)
		SeedTrophyFrameStyle::DrawSeedBankTrophyOverlay(g, x, 0, totalW, height, trophyTier, SunWidth);
	const int playerNum = owner ? 2 : 1;
	g->SetColor(BattleHud::PlayerIdentityColor(playerNum));
	g->FillRect(x + 2, 0, std::max(0, totalW - 4), 2);
	BattleHud::DrawPlayerBadge(g, x + 13, 3, playerNum, false);
	PvzpDrawString(g, std::to_string(sun), x + 25, 78, FONT_CONTINUUMBOLD14, Color::Black, DS_ALIGN_CENTER);
}

void DrawWoodenTool(Graphics* g, const Rect& r, int owner, Image* icon, bool selected, int cooldown, int duration = 4500, uint8_t trophyTier = 0)
{
	Graphics tool(*g);
	if (selected)
	{
		tool.SetColorizeImages(true);
		tool.SetColor(Color(255, 239, 169));
	}
	Image* toolImg = SeedTrophyFrameStyle::GetTrophyImage(IMAGE_SHOVELBANK, trophyTier);
	tool.DrawImage(toolImg, r, Rect(0, 0, toolImg->GetWidth(), toolImg->GetHeight()));
	tool.SetColorizeImages(false);
	if (trophyTier > 0)
		SeedTrophyFrameStyle::DrawToolSlotTrophyOverlay(&tool, r, trophyTier);
	const int playerNum = owner ? 2 : 1;
	tool.SetColor(BattleHud::PlayerIdentityColor(playerNum));
	if (owner >= 0)
		tool.FillRect(r.mX + 2, r.mY, std::max(0, r.mWidth - 4), 2);
	if (icon)
	{
		const float scale = std::min({1.0f, (r.mWidth - 8.0f) / icon->GetWidth(), 42.0f / icon->GetHeight()});
		PvzpDrawImageScaledF(&tool, icon, r.mX + (r.mWidth - scale * icon->GetWidth()) / 2,
			r.mY + 18 + (42 - scale * icon->GetHeight()) / 2, scale, scale);
	}
	if (cooldown > 0)
	{
		tool.SetColor(Color(0, 0, 0, 120));
		const int h = (r.mHeight - 17) * std::min(cooldown, duration) / duration;
		tool.FillRect(r.mX + 4, r.mY + r.mHeight - h - 4, r.mWidth - 8, h);
		PvzpDrawString(&tool, std::to_string((cooldown + 99) / 100), r.mX + r.mWidth / 2, r.mY + 51,
			FONT_CONTINUUMBOLD14, Color::White, DS_ALIGN_CENTER);
	}
	if (owner >= 0)
		BattleHud::DrawPlayerBadge(&tool, r.mX + (r.mWidth - 20) / 2, r.mY + 3, playerNum, true);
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

Rect GloveRect(const CoopHudLayout::TopHudLayout& layout)
{
	auto r = ToolRect(layout, 0);
	r.mX += r.mWidth;
	return r;
}

void DrawGlove(LawnApp& app, Graphics* g, const Rect& r, bool coop, bool held, int ticks, bool local, int trophyTier)
{
	DrawWoodenTool(g, r, coop ? 0 : -1, held ? nullptr : IMAGE_ZEN_GARDENGLOVE, held, ticks, SuperGloveCooldownTicks(),
		static_cast<uint8_t>(std::clamp(trophyTier, 0, 2)));
	if (local)
		DrawShortcutLabel(g, app.GetClientShortcutLabel(app.mClientSettings.mSuperGloveKeys),
			r.mX + r.mWidth - 3, r.mY + r.mHeight - 4, r.mWidth - 6);
}

CoopHudLayout::TopHudLayout GetLayout(const LawnApp& app, int slots, bool remoteGlove)
{
	const bool glove = remoteGlove || (slots > 0 && app.mBoard && app.mBoard->IsCoopHost() && app.mBoard->HasSuperGlove());
	const auto* display = app.mGLInterface.get();
	if (display && display->HasPanoramicViewport())
	{
		const auto viewport = display->GetLogicalViewport();
		return CoopHudLayout::ForViewport(slots, viewport.mX, viewport.mX + viewport.mWidth, glove);
	}
	return CoopHudLayout::ForViewport(slots, 0, BOARD_WIDTH, glove);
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
		return slot.seed == seed;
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

bool CanChooseImitater(const RelayCoop::DualHudState& hud)
{
	return !(hud.readyMask & 2) && !ChoosingSlotForSeed(hud, SEED_IMITATER) &&
		std::ranges::find(hud.seedPool, SEED_IMITATER) != hud.seedPool.end() &&
		std::ranges::any_of(hud.slots, [](const auto& slot) {
			return slot.owner == RelayCoop::Role::P2 && slot.seed == 255;
		});
}

int HitTestChoosingSeed(const CoopHudLayout::TopHudLayout& layout, const RelayCoop::DualHudState& hud, int x, int y, bool extension)
{
	for (int i = 0; i < static_cast<int>(hud.seedPool.size()); ++i)
	{
		const auto seed = hud.seedPool[static_cast<size_t>(i)];
		if (IsChooserSeed(seed) && (seed == SEED_IMITATER || ((!extension || ExtensionPlants::Available(seed)) && (seed >= SEED_EXT_FIRST) == extension)) && SeedChooserScreen::RelaySeedRect(static_cast<SeedType>(seed)).Contains(x - layout.coopX, y))
			return i;
	}
	return -1;
}

int HitTestPerkVoteOption(const RelayCoop::DualHudState& hud, int x, int y)
{
	const int count = std::min<int>(static_cast<int>(hud.voteOptions.size()), 3);
	const auto layout = RelayDraftUi::ComputeHexDraftLayout(BOARD_WIDTH, count);
	const auto hit = RelayDraftUi::HitTestHexDraft(layout, false, false, x, y);
	return hit.kind == RelayDraftUi::HitKind::Card ? hit.index : -1;
}

int HitTestPlantDraftOption(int count, int x, int y)
{
	const auto layout = RelayDraftUi::ComputePlantDraftLayout(BOARD_WIDTH, count);
	const auto hit = RelayDraftUi::HitTestPlantDraft(layout, false, x, y);
	return hit.kind == RelayDraftUi::HitKind::Card ? hit.index : -1;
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
	Graphics hudG(*g);
	g = &hudG;
	const auto layout = GetLayout(app, static_cast<int>(hud.slots.size()), hud.superGloveOwned);
	const auto localRole = ctx.hostBoard ? RelayCoop::Role::P1 : ctx.localRole;
	uint8_t p1TrophyTier = 0, p2TrophyTier = 0;
	SeedTrophyFrameStyle::ResolveCoopTeamTrophyTiers(app, 0, p1TrophyTier, p2TrophyTier);
	if (ctx.drawBanks && IMAGE_SEEDBANK)
	{
		DrawWoodenBank(g, layout.BankX(0), layout.p1Count, layout.cardPitch, hud.p1Sun, 0, p1TrophyTier);
		DrawWoodenBank(g, layout.BankX(1), layout.p2Count, layout.cardPitch, hud.p2Sun, 1, p2TrophyTier);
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

			if (ctx.giftBank)
			{
				if (slot.owner != localRole || !(slot.flags & 1) ||
					(partner ? hud.p2Sun : hud.p1Sun) < slot.price + RelayClient::PlantGiftFee)
				{
					g->SetColor(Color(0, 0, 0, 120));
					g->FillRect(rect);
				}
				continue;
			}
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
		const auto shovelRect = ToolRect(layout, 0);
		const auto tool = ctx.p1Cursor ? ctx.p1Cursor->tool : 0;
		const bool legacy = !layout.glove && hud.superGloveReady;
		auto* icon = legacy ? IMAGE_ZEN_GARDENGLOVE : IMAGE_SHOVEL;
		DrawWoodenTool(g, shovelRect, 0, ctx.shovelVisible ? icon : nullptr, tool == RelayCoop::CursorToolShovel, 0, 4500, p1TrophyTier);
		if (layout.glove)
			DrawGlove(app, g, GloveRect(layout), true,
				tool == RelayCoop::CursorToolGloveIdle || tool == RelayCoop::CursorToolGloveHolding,
				ctx.hostBoard ? ctx.hostBoard->mSuperGloveCooldown : hud.superGloveCooldown, ctx.hostBoard != nullptr, p1TrophyTier);
		if (ctx.hostBoard && ctx.hostBoard->mShowShovel)
			DrawShortcutLabel(g, app.GetClientShortcutLabel(app.mClientSettings.mShovelKeys),
				shovelRect.mX + shovelRect.mWidth - 3, shovelRect.mY + shovelRect.mHeight - 4, shovelRect.mWidth - 6);
		const auto butterRect = ToolRect(layout, 1);
		DrawWoodenTool(g, butterRect, 1, IMAGE_REANIM_CORNPULT_BUTTER,
			ctx.localSelectedTool == 2 || (ctx.p2Cursor && ctx.p2Cursor->tool == 2), hud.butterCooldownTicks, 4500, p2TrophyTier);
		if (localRole == RelayCoop::Role::P2)
			DrawShortcutLabel(g, app.GetClientShortcutLabel(app.mClientSettings.mShovelKeys),
				butterRect.mX + butterRect.mWidth - 3, butterRect.mY + butterRect.mHeight - 4, butterRect.mWidth - 6);
	}
	if (ctx.drawProgress && hud.progress)
		DrawProgress(app, g, *hud.progress);

	if (ctx.drawLawnCursors)
	{
		const auto drawCursor = [&](const std::optional<RelayCoop::CursorState>& cur, int playerNum) {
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

			const Color idCol = BattleHud::PlayerIdentityColor(playerNum);
			const int boxX = x + 2;
			const int boxY = top + 2;
			const int boxW = LAWN_TILE_WIDTH - 4;
			const int boxH = bottom - top - 4;
			const bool isPeer = (playerNum == 1 && localRole != RelayCoop::Role::P1) ||
				(playerNum == 2 && localRole != RelayCoop::Role::P2);

			// Shovel warning tint on target tile when peer hovers with shovel.
			if (isPeer && cur->tool == RelayCoop::CursorToolShovel)
			{
				bool hasPlant = true;
				if (ctx.hostBoard)
				{
					PlantsOnLawn lawn{};
					ctx.hostBoard->GetPlantsOnLawn(cur->col, cur->row, &lawn);
					hasPlant = lawn.mNormalPlant || lawn.mPumpkinPlant || lawn.mUnderPlant || lawn.mFlyingPlant;
				}
				if (hasPlant)
					BattleHud::DrawBeveledRect(g, boxX, boxY, boxW, boxH, 2, Color(235, 87, 87, 35));
			}

			// Faint connecting outline + crisp L-corner brackets with dark brown backing.
			BattleHud::DrawBeveledOutline(g, boxX, boxY, boxW, boxH, 2, Color(idCol.mRed, idCol.mGreen, idCol.mBlue, 45));
			BattleHud::DrawLCornerBrackets(g, boxX, boxY, boxW, boxH, 10, idCol, Color(24, 16, 12, 180));

			// Draw peer held tool / plant ghost (Alpha 195 for tool sprite, Alpha 140 for held plant ghost) + mini badge.
			auto drawToolSprite = [&](Image* sprite) {
				if (!sprite)
					return;
				const int sw = sprite->GetWidth();
				const int sh = sprite->GetHeight();
				const float scale = std::min({1.0f, 44.0f / std::max(1, sw), 44.0f / std::max(1, sh)});
				const int drawW = static_cast<int>(std::lround(sw * scale));
				const int drawH = static_cast<int>(std::lround(sh * scale));
				const int drawX = boxX + (boxW - drawW) / 2;
				const int drawY = boxY + (boxH - drawH) / 2;
				Graphics toolG(*g);
				toolG.SetColorizeImages(true);
				toolG.SetColor(Color(255, 255, 255, 195));
				PvzpDrawImageScaledF(&toolG, sprite, static_cast<float>(drawX), static_cast<float>(drawY), scale, scale);
				BattleHud::DrawPlayerBadge(g, std::min(drawX + drawW - 6, boxX + boxW - 20),
					std::min(drawY + drawH - 6, boxY + boxH - 12), playerNum, true);
			};

			if (isPeer && cur->tool != RelayCoop::CursorToolNone)
			{
				if (cur->tool == RelayCoop::CursorToolShovel)
				{
					drawToolSprite(IMAGE_SHOVEL);
				}
				else if (cur->tool == RelayCoop::CursorToolButter)
				{
					if (!IMAGE_REANIM_CORNPULT_BUTTER)
						Plant::PreloadPlantResources(SEED_KERNELPULT);
					BattleHud::DrawBeveledRect(g, boxX, boxY, boxW, boxH, 2, Color(idCol.mRed, idCol.mGreen, idCol.mBlue, 28));
					drawToolSprite(IMAGE_REANIM_CORNPULT_BUTTER);
				}
				else if (cur->tool == RelayCoop::CursorToolGloveIdle)
				{
					drawToolSprite(IMAGE_ZEN_GARDENGLOVE);
				}
				else if (cur->tool == RelayCoop::CursorToolGloveHolding)
				{
					const uint8_t heldSeed = RelayCoop::UnpackGloveSeed(cur->slotVersion);
					const uint8_t heldImitater = RelayCoop::UnpackGloveImitater(cur->slotVersion);
					if (heldSeed < NUM_SEEDS_IN_CHOOSER)
					{
						Graphics ghostG(*g);
						ghostG.SetColorizeImages(true);
						ghostG.SetColor(Color(255, 255, 255, 140));
						const auto seed = static_cast<SeedType>(heldSeed);
						const auto imitater = heldImitater < NUM_SEEDS_IN_CHOOSER ? static_cast<SeedType>(heldImitater) : SEED_NONE;
						SeedPacketDrawSeed(&ghostG, static_cast<float>(x + 6), static_cast<float>(y + 5), seed, imitater, 0.0f, 0.0f, 1.0f);
					}
					drawToolSprite(IMAGE_ZEN_GARDENGLOVE);
				}
			}

			if (cur->slotId < hud.slots.size())
			{
				const auto& slot = hud.slots[cur->slotId];
				if (slot.seed < NUM_SEEDS_IN_CHOOSER && slot.version == cur->slotVersion)
				{
					Graphics preview(*g);
					preview.SetColorizeImages(true);
					preview.SetColor(Color(idCol.mRed, idCol.mGreen, idCol.mBlue, 145));
					const auto seed = static_cast<SeedType>(slot.seed);
					const auto imitater = slot.imitater < NUM_SEEDS_IN_CHOOSER ? static_cast<SeedType>(slot.imitater) : SEED_NONE;
					SeedPacketDrawSeed(&preview, static_cast<float>(x + 6), static_cast<float>(y + 5), seed, imitater, 0.0f, 0.0f, 1.0f);
					if (isPeer)
						BattleHud::DrawPlayerBadge(g, boxX + boxW - 22, boxY + boxH - 14, playerNum, true);
				}
			}
		};
		drawCursor(ctx.p1Cursor, 1);
		drawCursor(ctx.p2Cursor, 2);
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
		BattleHud::DrawOutlinedString(g, stage, x + width / 2, 553, FONT_DWARVENTODCRAFT12, Color(255, 235, 176), 1);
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
	BattleHud::DrawOutlinedString(g, map, x + width / 2, y - 3, FONT_HOUSEOFTERROR16, Color(224, 187, 98), 1);
}

void DrawPlantDraft(
	LawnApp& app,
	Graphics* g,
	const RelayCoop::DualHudState& hud,
	std::span<const SeedType> options,
	int round,
	int total,
	int mouseX,
	int mouseY,
	bool refreshAllowed,
	bool refreshPending)
{
	DrawChoosingBanks(app, g, hud);
	RelayDraftUi::PlantDraftViewModel vm;
	const bool isScore = app.mRelay && app.mRelay->GetRoom().gameMode == RelayClient::GameMode::Score;
	vm.mHeader.mMode = isScore ? RelayDraftUi::DraftGameMode::Score : RelayDraftUi::DraftGameMode::Race;
	vm.mHeader.mQueueTotal = std::max(total, 1);
	vm.mHeader.mQueueCurrent = std::clamp(round, 1, vm.mHeader.mQueueTotal);
	const int displayCoins = app.GetCoinBalance() * 10;
	vm.mHeader.mCoinBalance = displayCoins;
	vm.mHeader.mShowStageSun = false;
	vm.mTitle = app.GetString("RELAY_DRAFT_PLANT_TITLE", "Choose a Plant Card");
	const int count = std::min<int>(static_cast<int>(options.size()), 3);
	vm.mOptionCount = count;
	vm.mInteractive = hud.voteRemainingMs > 0;
	vm.mShowCoopVotes = true;
	vm.mCoopVotes = {hud.p1Vote, hud.p2Vote};

	bool hasReplacement = false;
	bool canAfford = false;
	for (int i = 0; i < count; ++i)
	{
		RelayDraftUi::DraftRefreshSlotState r;
		if (hud.refreshCosts)
		{
			const int cost = (*hud.refreshCosts)[static_cast<std::size_t>(i)];
			r.mVisible = true;
			r.mExhausted = (cost <= 0);
			r.mCoinCost = cost * 10;
			r.SyncDerivedFlags(displayCoins, 0, true, vm.mInteractive && refreshAllowed && !refreshPending);
			hasReplacement |= !r.mExhausted;
			canAfford |= (!r.mExhausted && !r.mCoinInsufficient);
		}
		vm.mSlots[static_cast<std::size_t>(i)] = RelayDraftUi::BuildPlantSlotState(app, options[static_cast<std::size_t>(i)], r);
	}
	if (hud.refreshCosts)
	{
		if (refreshPending)
			vm.mStatusNotice = app.GetString("RELAY_ROOM_COOP_REFRESH_PENDING", "Confirming the refresh payment...");
		else if (!canAfford && count > 0)
		{
			vm.mStatusNotice = hasReplacement
				? app.GetString("RELAY_OPENING_REFRESH_NO_COINS", "Not enough coins to refresh.")
				: app.GetString("RELAY_OPENING_REFRESH_EXHAUSTED", "All eligible options are shown.");
			vm.mNoticeIsError = hasReplacement;
		}
	}

	vm.mShowCoopCountdown = true;
	vm.mCoopCountdownSeconds = static_cast<int>((hud.voteRemainingMs + 999) / 1000);
	vm.mCoopCountdownRatio = std::clamp(static_cast<float>(hud.voteRemainingMs) / 20000.0f, 0.0f, 1.0f);
	vm.mCoopCountdownLabel = std::vformat(app.GetString("RELAY_OPENING_TIME_LEFT", "Left {}s"),
		std::make_format_args(vm.mCoopCountdownSeconds));

	const double timeSec = static_cast<double>(SDL_GetTicks()) / 1000.0;
	RelayDraftUi::DrawPlantDraft(g, app, vm, BOARD_WIDTH, mouseX, mouseY, {}, timeSec);
}

void DrawDraftVotes(LawnApp& app, Graphics* g, const Rect& card, int index, int p1, int p2)
{
	(void)app;
	const bool v1 = p1 == index;
	const bool v2 = p2 == index;
	if (!v1 && !v2)
		return;
	const int badgeY = card.mY + card.mHeight - 19;
	if (v1 && v2)
	{
		const int totalW = 24 + 4 + 24;
		const int startX = card.mX + (card.mWidth - totalW) / 2;
		BattleHud::DrawPlayerBadge(g, startX, badgeY, 1, false);
		BattleHud::DrawPlayerBadge(g, startX + 28, badgeY, 2, false);
	}
	else
	{
		const int startX = card.mX + (card.mWidth - 24) / 2;
		BattleHud::DrawPlayerBadge(g, startX, badgeY, v2 ? 2 : 1, false);
	}
}

void DrawPerkVoteOverlay(
	LawnApp& app,
	Graphics* g,
	const RelayCoop::DualHudState& hud,
	bool interactive,
	int mouseX,
	int mouseY,
	bool refreshAllowed,
	bool refreshPending)
{
	if (interactive)
		DrawChoosingBanks(app, g, hud);

	RelayDraftUi::HexDraftViewModel vm;
	const auto* relayRoom = app.mRelay ? &app.mRelay->GetRoom() : nullptr;
	const bool isScore = relayRoom && relayRoom->gameMode == RelayClient::GameMode::Score;
	vm.mHeader.mMode = isScore ? RelayDraftUi::DraftGameMode::Score : RelayDraftUi::DraftGameMode::Race;
	const RelayClient::AugmentDraft* activeDraft = nullptr;
	if (relayRoom)
	{
		const auto selfIt = std::ranges::find(relayRoom->members, relayRoom->self, &RelayClient::RoomMember::seat);
		if (selfIt != relayRoom->members.end())
		{
			for (const auto& d : relayRoom->augments)
			{
				if (d.member != selfIt->id)
					continue;
				if (d.status == RelayClient::AugmentStatus::Choosing &&
					(!activeDraft || d.round < activeDraft->round))
					activeDraft = &d;
			}
		}
	}
	vm.mHeader.mIsYetiBonusHex = (activeDraft && activeDraft->source == RelayClient::AugmentSource::Yeti);
	vm.mHeader.mQueueCurrent = activeDraft ? std::max(1, activeDraft->round) : 1;
	vm.mHeader.mQueueTotal = (relayRoom && relayRoom->hasStage)
		? std::max(vm.mHeader.mQueueCurrent, std::max(1, relayRoom->stage.augmentRounds))
		: vm.mHeader.mQueueCurrent;
	const int displayCoins = app.GetCoinBalance() * 10;
	vm.mHeader.mCoinBalance = displayCoins;
	vm.mHeader.mShowStageSun = isScore && relayRoom && relayRoom->hasStageSun;
	vm.mHeader.mStageSunBalance = relayRoom ? relayRoom->stageSunBalance : 0;
	vm.mTitle = app.GetString("RELAY_OPENING_PERK_TITLE", "Choose an Augment");
	vm.mInteractive = interactive && hud.voteRemainingMs > 0;
	vm.mShowSkipButton = false;
	vm.mLowFxMode = app.mClientSettings.mReduceHighWaveEffects;
	vm.mShowCoopVotes = true;
	vm.mCoopVotes = {hud.p1Vote, hud.p2Vote};

	const auto definitions = GetRelayPerkDefinitions();
	const auto quality = static_cast<RelayPerkQuality>(RelayCoop::VoteRevisionQuality(hud.voteRevision));
	const int count = std::min<int>(static_cast<int>(hud.voteOptions.size()), 3);
	bool hasReplacement = false;
	bool canAfford = false;
	int placed = 0;
	for (int i = 0; i < count; ++i)
	{
		const auto& id = hud.voteOptions[static_cast<size_t>(i)];
		const auto perk = std::ranges::find(definitions, std::string_view(id), &RelayPerkDefinition::id);
		if (perk == definitions.end())
			continue;
		RelayDraftUi::DraftRefreshSlotState r;
		if (interactive && hud.refreshCosts)
		{
			const int cost = (*hud.refreshCosts)[static_cast<std::size_t>(i)];
			r.mVisible = true;
			r.mExhausted = (cost <= 0);
			r.mCoinCost = cost * 10;
			r.SyncDerivedFlags(displayCoins, 0, false, vm.mInteractive && refreshAllowed && !refreshPending);
			hasReplacement |= !r.mExhausted;
			canAfford |= (!r.mExhausted && !r.mCoinInsufficient);
		}
		int frameState = 0;
		int nextGuarantee = 0;
		int promoSteps = 0;
		std::string_view pollutionId;
		RelayPerkQuality slotQuality = quality;
		if (activeDraft)
		{
			const auto candIt = std::ranges::find(activeDraft->candidates, id);
			const int slotIdx = candIt != activeDraft->candidates.end()
				? static_cast<int>(std::distance(activeDraft->candidates.begin(), candIt))
				: i;
			if (slotIdx >= 0 && slotIdx < 3)
			{
				const auto& sm = activeDraft->slots[static_cast<size_t>(slotIdx)];
				frameState = sm.frameState;
				promoSteps = sm.promotionSteps;
				nextGuarantee = sm.nextRerollGuarantee;
				pollutionId = sm.pollutionId;
				slotQuality = static_cast<RelayPerkQuality>(std::clamp(sm.effectiveTier, 1, 3));
			}
		}
		vm.mSlots[static_cast<std::size_t>(placed++)] = RelayDraftUi::BuildHexSlotState(
			app, *perk, slotQuality, false, r, frameState, promoSteps, pollutionId);
		vm.mSlots[placed - 1].mNextRerollGuarantee = nextGuarantee;
	}
	vm.mOptionCount = placed;
	if (interactive && hud.refreshCosts)
	{
		if (refreshPending)
			vm.mStatusNotice = app.GetString("RELAY_ROOM_COOP_REFRESH_PENDING", "Confirming the refresh payment...");
		else if (!canAfford && placed > 0)
		{
			vm.mStatusNotice = hasReplacement
				? app.GetString("RELAY_OPENING_REFRESH_NO_COINS", "Not enough coins to refresh.")
				: app.GetString("RELAY_OPENING_REFRESH_EXHAUSTED", "All eligible options are shown.");
			vm.mNoticeIsError = hasReplacement;
		}
	}

	const uint32_t remainMs = std::min<uint32_t>(hud.voteRemainingMs, 20000);
	vm.mShowCoopCountdown = true;
	vm.mCoopCountdownSeconds = static_cast<int>((remainMs + 999) / 1000);
	vm.mCoopCountdownRatio = std::clamp(static_cast<float>(remainMs) / 20000.0f, 0.0f, 1.0f);
	vm.mCoopCountdownLabel = std::vformat(app.GetString("RELAY_OPENING_TIME_LEFT", "Left {}s"),
		std::make_format_args(vm.mCoopCountdownSeconds));

	const double timeSec = static_cast<double>(SDL_GetTicks()) / 1000.0;
	RelayDraftUi::DrawHexDraft(g, app, vm, BOARD_WIDTH, interactive ? mouseX : -9999, interactive ? mouseY : -9999, {}, timeSec);
}

void DrawChoosingOverlay(
	LawnApp& app,
	Graphics* g,
	const RelayCoop::DualHudState& hud,
	bool extension,
	int hoverIndex,
	int mouseX,
	int mouseY)
{
	Graphics chooser(*g);
	chooser.SetLinearBlend(true);
	const bool hasImitater = std::ranges::find(hud.seedPool, SEED_IMITATER) != hud.seedPool.end();
	const auto layout = GetLayout(app, static_cast<int>(hud.slots.size()), hud.superGloveOwned);
	uint8_t p1TrophyTier = 0, p2TrophyTier = 0;
	SeedTrophyFrameStyle::ResolveCoopTeamTrophyTiers(app, 0, p1TrophyTier, p2TrophyTier);
	Graphics panel(chooser);
	panel.Translate(layout.coopX, 0);
	SeedChooserScreen::DrawSeedChooserBackground(&panel, hasImitater, p1TrophyTier);
	const bool pages = ExtensionPlants::InPool(hud.seedPool);
	if (pages) SeedChooserScreen::DrawPageButton(app, &chooser, layout.coopX, extension);
	DrawChoosingBanks(app, &chooser, hud);
	PvzpDrawString(&chooser, app.GetString("RELAY_ROOM_COOP_CHOOSE_TITLE", "Co-op Seed Selection"),
		(pages ? 169 : 229) + layout.coopX, 110, FONT_DWARVENTODCRAFT18YELLOW, Color::White, DS_ALIGN_CENTER);

	const int hoveredSeed = hoverIndex >= 0 && hoverIndex < static_cast<int>(hud.seedPool.size())
		? hud.seedPool[static_cast<size_t>(hoverIndex)] : -1;
	for (int i = 0; i < NUM_SEEDS_IN_CHOOSER; ++i)
	{
		const auto seed = static_cast<SeedType>(i);
		if (!IsChooserSeed(i) || (seed == SEED_IMITATER ? !hasImitater : (extension && !ExtensionPlants::Available(i)) || (seed >= SEED_EXT_FIRST) != extension))
			continue;
		Rect r = SeedChooserScreen::RelaySeedRect(seed);
		r.mX += layout.coopX;
		const bool available = std::ranges::find(hud.seedPool, seed) != hud.seedPool.end();
		const auto* chosen = available ? ChoosingSlotForSeed(hud, static_cast<uint8_t>(seed)) : nullptr;
		if (seed == SEED_IMITATER)
			chooser.DrawImage(CanChooseImitater(hud) ? IMAGE_IMITATERSEED : IMAGE_IMITATERSEEDDISABLED, r.mX, r.mY);
		else if (available)
			DrawSeedPacket(&chooser, r.mX, r.mY, seed, SEED_NONE, 0, chosen ? 55 : 255, true, false);
		else
			chooser.DrawImage(IMAGE_SEEDPACKETSILHOUETTE, r.mX, r.mY);

		if (chosen)
		{
			const bool p2 = chosen->owner == RelayCoop::Role::P2;
			BattleHud::DrawPlayerBadge(&chooser, r.mX + 2, r.mY + 2, p2 ? 2 : 1, true);
		}
		if (i == hoveredSeed)
		{
			chooser.SetColor(Color(255, 223, 124));
			chooser.DrawRect(r.mX, r.mY, r.mWidth - 1, r.mHeight - 1);
		}
	}

	const bool ready = (hud.readyMask & 2) != 0;
	const bool p2Full = std::ranges::all_of(hud.slots, [](const RelayCoop::SlotState& slot) {
		return slot.owner != RelayCoop::Role::P2 || slot.seed < NUM_SEEDS_IN_CHOOSER;
	});
	const bool btnClickable = ready || p2Full;
	const Rect button = ChoosingReadyRect(layout);
	Image* btnImg = SeedTrophyFrameStyle::GetTrophyImage(
		btnClickable ? IMAGE_SEEDCHOOSER_BUTTON : IMAGE_SEEDCHOOSER_BUTTON_DISABLED, p2TrophyTier);
	chooser.DrawImage(btnImg, button.mX, button.mY);
	if (p2TrophyTier > 0)
		SeedTrophyFrameStyle::DrawStartButtonTrophyOverlay(&chooser, button, p2TrophyTier, btnClickable);
	if (btnClickable && button.Contains(mouseX, mouseY))
		chooser.DrawImage(IMAGE_SEEDCHOOSER_BUTTON_GLOW, button.mX, button.mY);
	if (btnClickable)
		BattleHud::DrawBeveledOutline(&chooser, button.mX, button.mY, button.mWidth, button.mHeight, 2, BattleHud::COLOR_BOSS_TICK);
	const auto label = ready ? app.GetString("RELAY_ROOM_UNREADY", "Cancel Ready") : app.GetString("RELAY_ROOM_READY", "Ready");
	PvzpDrawString(&chooser, label, button.mX + button.mWidth / 2, button.mY + 28,
		FONT_DWARVENTODCRAFT18YELLOW, btnClickable ? Color::White : Color(160, 155, 145), DS_ALIGN_CENTER);

	// Docked status capsule centered cleanly below the seed chooser panel (no overlap with zombies/edges).
	constexpr int capH = 22;
	constexpr int capY = 576;
	{
		const auto statusStr = [&](uint8_t mask) {
			return (hud.readyMask & mask) ? app.GetString("RELAY_ROOM_READY", "Ready") :
				app.GetString("RELAY_ROOM_COOP_CHOOSING", "Choosing cards...");
		};
		const std::string s1 = statusStr(1);
		const std::string s2 = statusStr(2);
		_Font* font = FONT_BRIANNETOD12;
		const int w1 = font->StringWidth(s1);
		const int w2 = font->StringWidth(s2);
		constexpr int pad = 8;
		constexpr int badgeW = 20;
		constexpr int gap = 4;
		constexpr int sepW = 13;
		const int capW = pad * 2 + badgeW + gap + w1 + sepW + badgeW + gap + w2;
		const int capX = std::clamp(229 + layout.coopX - capW / 2, 8, std::max(8, BOARD_WIDTH - capW - 8));
		BattleHud::DrawBeveledRect(&chooser, capX, capY, capW, capH, 2, Color(20, 16, 14, 210));
		BattleHud::DrawBeveledOutline(&chooser, capX, capY, capW, capH, 2, BattleHud::COLOR_CARD_BORDER);
		int cx = capX + pad;
		BattleHud::DrawPlayerBadge(&chooser, cx, capY + 5, 1, true);
		cx += badgeW + gap;
		PvzpDrawString(&chooser, s1, cx, capY + 15, font, BattleHud::COLOR_P1, DS_ALIGN_LEFT);
		cx += w1 + 6;
		chooser.SetColor(BattleHud::COLOR_CARD_BORDER);
		chooser.FillRect(cx, capY + 5, 1, 12);
		cx += 7;
		BattleHud::DrawPlayerBadge(&chooser, cx, capY + 5, 2, true);
		cx += badgeW + gap;
		PvzpDrawString(&chooser, s2, cx, capY + 15, font, BattleHud::COLOR_P2, DS_ALIGN_LEFT);
	}
}
} // namespace CoopHudView
