#include "../System/WeatherOverlaySystem.h"
#include "../System/LawnWeatherHud.h"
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

#include "Lawn/System/RelayCoopStream.h"
#include "Lawn/System/Chat.h"
#include "Lawn/System/ExtensionPlants.h"
#include "Lawn/System/MapThemeManager.h"
#include "CoopStageWidget.h"
#include "graphics/GLImage.h"
#include "graphics/GLInterface.h"
#include "widget/WidgetManager.h"
#include "CoopHudView.h"
#include "RelayDraftUi.h"
#include "RelayHexOverviewUi.h"
#include "RelaySlateUi.h"
#include "RelayTombUi.h"
#include "ImitaterDialog.h"
#include "SeedChooserScreen.h"
#include "GameButton.h"
#include "../Board.h"
#include "../MessageWidget.h"
#include "../Plant.h"
#include "../SeedPacket.h"
#include "../System/BattleHud.h"
#include "../System/BattleLighting.h"
#include "../System/LawnEnvironment.h"
#include "../System/RelayClient.h"
#include "../System/RelayQuickSunHud.h"
#include "../System/RelayKickVoteUi.h"
#include "../System/SeedTrophyFrameStyle.h"
#include "../System/PlayerInfo.h"
#include "../../LawnApp.h"
#include "../../Resources.h"
#include "../../GameConstants.h"
#include "../../PvzpLib/PvzpCommon.h"
#include "../../PvzpLib/PvzpStringFile.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <format>

using namespace Sexy;

namespace
{
Rect CoopSpectatorGiftButtonRect(LawnApp& app)
{
	const auto* display = app.mGLInterface.get();
	const Rect viewport = display ? display->GetLogicalViewport() : Rect(0, 0, BOARD_WIDTH, BOARD_HEIGHT);
	const Rect safe = display ? display->GetSafeLogicalArea() : viewport;
	const int btnW = GetStoneButtonWidth(112, app.GetString("RELAY_GIFT_TOUCH", "Gift"));
	const int btnH = IMAGE_BUTTON_LEFT ? IMAGE_BUTTON_LEFT->GetHeight() : 46;
	const int bankBottom = IMAGE_SEEDBANK ? IMAGE_SEEDBANK->GetHeight() : 87;
	return CoopStageWidget::ComputeCoopSpectatorGiftButtonRect(viewport, safe, btnW, btnH, bankBottom);
}

Rect SpectateWatchingBarRect(LawnApp& app)
{
	const auto* display = app.mGLInterface.get();
	const Rect viewport = display ? display->GetLogicalViewport() : Rect(0, 0, BOARD_WIDTH, BOARD_HEIGHT);
	const Rect safe = display ? display->GetSafeLogicalArea() : viewport;
	const int bankBottom = IMAGE_SEEDBANK ? IMAGE_SEEDBANK->GetHeight() : 87;
	return CoopStageWidget::ComputeCoopSpectatorWatchingBarRect(
		viewport, safe, CoopSpectatorGiftButtonRect(app), bankBottom);
}

Board::SpectatorGiftBankLayout CoopSpectatorGiftBank(const LawnApp& app, const RelayCoop::DualHudState* hud)
{
	if (!hud || Chat::IsOpen())
		return {};
	const int p2Count = Board::SpectatorGiftBankLayout::OwnedSlotCount(
		static_cast<int>(hud->slots.size()), RelayCoop::Role::P2);
	if (p2Count <= 0)
		return {};
	const auto* display = app.mGLInterface.get();
	const Rect viewport = display ? display->GetLogicalViewport() : Rect(0, 0, BOARD_WIDTH, BOARD_HEIGHT);
	const Rect safe = display ? display->GetSafeLogicalArea() : viewport;
	constexpr int kChatButtonSize = 48;
	constexpr int kChatLeftMargin = 10;
	constexpr int kChatBottomMargin = 10;
	constexpr int kMaxLeftSafeInset = 48;
	const int safeLeft = std::clamp(safe.mX - viewport.mX, 0, kMaxLeftSafeInset);
	const Rect chatEntry(viewport.mX + safeLeft + kChatLeftMargin,
		viewport.mY + viewport.mHeight - kChatButtonSize - kChatBottomMargin,
		kChatButtonSize, kChatButtonSize);
	const int bankHeight = IMAGE_SEEDBANK ? IMAGE_SEEDBANK->GetHeight() : 87;
	return Board::ComputeSpectatorGiftBankLayout(safe, chatEntry, 0, 0, SEED_BANK_OFFSET_X_END, p2Count, bankHeight);
}

RelayCoop::GiftQuote P2GiftQuote(const RelayCoop::DualHudState& hud, const RelayCoop::SlotState& slot)
{
	return {slot.version, slot.seed, slot.imitater,
		CoopStageWidget::CoopP2GiftBaseCost(hud, slot) + RelayClient::PlantGiftFee};
}

bool CanCoopP2GiftSlot(const RelayClient::RoomInfo& room, const RelayCoop::DualHudState& hud, int targetSeat, int slotIdx)
{
	if (room.observerSeat || targetSeat < 1 || targetSeat > room.capacity || targetSeat == room.self)
		return false;
	const auto member = std::ranges::find(room.members, targetSeat, &RelayClient::RoomMember::seat);
	if (member == room.members.end() || !member->online)
		return false;
	if (!room.cardGiftSeats || (*room.cardGiftSeats & (1U << (targetSeat - 1))) == 0)
		return false;
	if (slotIdx < 0 || static_cast<size_t>(slotIdx) >= hud.slots.size() ||
		RelayCoop::SlotOwner(slotIdx) != RelayCoop::Role::P2)
		return false;
	const auto& slot = hud.slots[static_cast<size_t>(slotIdx)];
	if (slot.seed >= NUM_SEEDS_IN_CHOOSER)
		return false;
	if (hud.giftHud)
		return slotIdx < 16 && (hud.giftHud->giftableMask & (1u << slotIdx)) != 0;
	const int giftTotal = P2GiftQuote(hud, slot).total;
	return (slot.flags & 1) != 0 &&
		(slot.maxCharges > 1 ? slot.charges > 0 : slot.cooldownTicks == 0) &&
		slot.slotMachineTicks == 0 &&
		hud.p2Sun >= giftTotal;
}

bool CanCoopP2GiftSun(const RelayClient& relay, const RelayCoop::DualHudState* hud, int targetSeat)
{
	const auto& room = relay.GetRoom();
	if (room.observerSeat || !hud || targetSeat < 1 || targetSeat > room.capacity || targetSeat == room.self)
		return false;
	if (relay.GetSpectatorStatus() != RelayClient::SpectatorStatus::Watching || !relay.IsSpectateViewActive())
		return false;
	if (hud->giftWaitSeconds && *hud->giftWaitSeconds != 0)
		return false;
	if (hud->p2Sun < RelayClient::SunGiftCost)
		return false;
	const auto member = std::ranges::find(room.members, targetSeat, &RelayClient::RoomMember::seat);
	return member != room.members.end() && member->online;
}

CoopStageWidget::ObserverOverlayLayout ComputeObserverOverlay(LawnApp& app)
{
	const auto* display = app.mGLInterface.get();
	const Rect viewport = display ? display->GetLogicalViewport() : Rect(0, 0, BOARD_WIDTH, BOARD_HEIGHT);
	const Rect safe = display ? display->GetSafeLogicalArea() : viewport;
	const int memberCount = app.mRelay ? static_cast<int>(app.mRelay->GetRoom().members.size()) : 0;
	const auto leaveLabel = app.GetString("RELAY_MATCH_ROOM_LEAVE", "Leave Room");
	const int leaveWidth = GetStoneButtonWidth(124, leaveLabel);
	const int bankBottom = IMAGE_SEEDBANK ? IMAGE_SEEDBANK->GetHeight() : 87;
	return CoopStageWidget::ObserverOverlayLayout::Compute(viewport, safe, memberCount, leaveWidth, bankBottom);
}

std::pair<bool, bool> ObserverSceneTerrain(const LawnApp& app)
{
	BackgroundType bg = BACKGROUND_1_DAY;
	if (app.mRelay)
	{
		if (app.mRelay->HasSyncV2SpectatorView())
			bg = app.mRelay->SyncV2SpectatorScene();
		else if (app.mRelay->GetRoom().hasStage)
			bg = static_cast<BackgroundType>(app.mRelay->GetRoom().stage.map);
	}
	return {bg == BACKGROUND_3_POOL || bg == BACKGROUND_4_FOG, bg == BACKGROUND_5_ROOF || bg == BACKGROUND_6_BOSS};
}

const RelayClient::RoomMember* CoopTeamMember(const RelayClient::RoomInfo& room)
{
	const auto member = std::ranges::find(room.members, room.self, &RelayClient::RoomMember::seat);
	return member == room.members.end() ? nullptr : &*member;
}

struct CoopGridTerrain
{
	bool hasPool;
	bool hasRoof;
};

CoopGridTerrain GetCoopGridTerrain(const RelayClient::RoomInfo& room, const std::optional<RelayCoop::DualHudState>& hud,
	std::optional<BackgroundType> activeBackground)
{
	// Match hit testing to the board the guest actually sees.
	auto background = BACKGROUND_1_DAY;
	if (activeBackground)
		background = *activeBackground;
	else if (hud && hud->progress)
		background = static_cast<BackgroundType>(hud->progress->map);
	else if (room.hasStage)
		background = static_cast<BackgroundType>(room.stage.map);
	return {background == BACKGROUND_3_POOL || background == BACKGROUND_4_FOG,
		background == BACKGROUND_5_ROOF || background == BACKGROUND_6_BOSS};
}

bool IsSetupPhase(RelayCoop::Phase phase)
{
	return phase == RelayCoop::Phase::Choosing || phase == RelayCoop::Phase::Draft;
}

int DraftRefreshOption(bool isPlant, int count, int x, int y)
{
	if (isPlant)
	{
		const auto layout = RelayDraftUi::ComputePlantDraftLayout(BOARD_WIDTH, count);
		const auto hit = RelayDraftUi::HitTestPlantDraft(layout, true, x, y);
		return hit.kind == RelayDraftUi::HitKind::Refresh ? hit.index : -1;
	}
	const auto layout = RelayDraftUi::ComputeHexDraftLayout(BOARD_WIDTH, count);
	const auto hit = RelayDraftUi::HitTestHexDraft(layout, true, false, x, y);
	return hit.kind == RelayDraftUi::HitKind::Refresh ? hit.index : -1;
}

std::string CoopRejectMessage(LawnApp& app, RelayCoop::Result result)
{
	using RelayCoop::Result;
	switch (result)
	{
	case Result::StaleBoard:
	case Result::StalePhase:
	case Result::Expired:
		return app.GetString("RELAY_ROOM_COOP_ERR_EXPIRED", "Action expired.");
	case Result::ToolCoolingDown:
		return app.GetString("RELAY_ROOM_COOP_ERR_COOLDOWN", "Butter Rain is cooling down.");
	case Result::NoButterTarget:
		return app.GetString("RELAY_ROOM_COOP_ERR_NO_TARGET", "No zombie in that tile.");
	case Result::InsufficientSun:
		return app.GetString("RELAY_ROOM_COOP_ERR_SUN", "Not enough sun.");
	case Result::CardAlreadyChosen:
		return app.GetString("RELAY_ROOM_COOP_ERR_TAKEN", "Card already chosen.");
	case Result::StaleSlot:
	case Result::CardUnavailable:
		return app.GetString("RELAY_ROOM_COOP_ERR_SLOT", "Card unavailable.");
	case Result::InvalidTarget:
	case Result::WrongOwner:
		return app.GetString("RELAY_ROOM_COOP_ERR_TARGET", "Cannot act here.");
	default:
		return app.GetString("RELAY_ROOM_COOP_ERR_REJECTED", "Action rejected.");
	}
}

std::string CoopIllegalPlantMessage(LawnApp& app, SeedType seed, PlantingReason reason)
{
	switch (reason)
	{
	case PlantingReason::PLANTING_ONLY_ON_GRAVES:
		return std::string(PvzpStringTranslate("[ADVICE_GRAVEBUSTERS_ON_GRAVES]"));
	case PlantingReason::PLANTING_ONLY_IN_POOL:
		if (seed == SEED_LILYPAD) return std::string(PvzpStringTranslate("[ADVICE_LILYPAD_ON_WATER]"));
		if (seed == SEED_TANGLEKELP) return std::string(PvzpStringTranslate("[ADVICE_TANGLEKELP_ON_WATER]"));
		if (seed == SEED_SEASHROOM) return std::string(PvzpStringTranslate("[ADVICE_SEASHROOM_ON_WATER]"));
		break;
	case PlantingReason::PLANTING_ONLY_ON_GROUND:
		return std::string(PvzpStringTranslate("[ADVICE_POTATO_MINE_ON_LILY]"));
	case PlantingReason::PLANTING_NEEDS_POT:
		return std::string(PvzpStringTranslate("[ADVICE_PLANT_NEED_POT2]"));
	case PlantingReason::PLANTING_NOT_ON_GRAVE:
		return std::string(PvzpStringTranslate("[ADVICE_PLANT_NOT_ON_GRAVE]"));
	case PlantingReason::PLANTING_NOT_ON_CRATER:
		return std::string(PvzpStringTranslate("[ADVICE_PLANT_NOT_ON_CRATER]"));
	case PlantingReason::PLANTING_NOT_ON_WATER:
		if (seed == SEED_POTATOMINE) return std::string(PvzpStringTranslate("[ADVICE_POTATO_MINE_ON_LILY]"));
		return std::string(PvzpStringTranslate("[ADVICE_PLANT_NOT_ON_WATER]"));
	case PlantingReason::PLANTING_NEEDS_GROUND:
		return std::string(PvzpStringTranslate("[ADVICE_PLANTING_NEEDS_GROUND]"));
	case PlantingReason::PLANTING_NEEDS_UPGRADE:
		if (seed == SEED_GOLD_MAGNET) return std::string(PvzpStringTranslate("[ADVICE_ONLY_ON_MAGNETSHROOM]"));
		break;
	default:
		break;
	}
	return app.GetString("RELAY_ROOM_COOP_ERR_TARGET", "Cannot act here.");
}
} // namespace

CoopStageWidget::ObserverOverlayLayout CoopStageWidget::ObserverOverlayLayout::Compute(
	const Rect& viewport, const Rect& safe, int memberCount, int leaveWidth, int bankBottom)
{
	constexpr int kChatButtonSize = 48;
	constexpr int kChatLeftMargin = 10;
	constexpr int kChatBottomMargin = 10;
	constexpr int kMaxLeftSafeInset = 48;
	const int safeLeft = std::clamp(safe.mX - viewport.mX, 0, kMaxLeftSafeInset);
	const Rect chatEntry(viewport.mX + safeLeft + kChatLeftMargin,
		viewport.mY + viewport.mHeight - kChatButtonSize - kChatBottomMargin,
		kChatButtonSize, kChatButtonSize);

	ObserverOverlayLayout out{};
	out.viewport = viewport;
	out.safe = safe;
	out.avatars = Board::TeammateAvatarLayout::Compute(viewport, safe, chatEntry, bankBottom, 0, 0, memberCount);

	const int rightEdge = std::min(viewport.mX + viewport.mWidth, safe.mX + safe.mWidth);
	const int rightAnchor = rightEdge - 16;
	const int btnW = std::clamp(leaveWidth, 110, std::max(110, safe.mWidth - 32));
	constexpr int btnH = 38;
	const int btnX = std::max(safe.mX + 16, rightAnchor - btnW);
	const int btnY = std::max(8, safe.mY + 8);
	out.leaveRect = Rect(btnX, btnY, btnW, btnH);

	const int statusTop = std::max(bankBottom + 4, 90);
	constexpr int statusW = 432;
	constexpr int statusH = 30;
	out.statusBarRect = Rect(120, statusTop, statusW, statusH);
	return out;
}

Sexy::Rect CoopStageWidget::ObserverOverlayLayout::ComputeStatusBarRect(
	bool choosingOverlay, int loadoutSlots, int textWidth) const
{
	constexpr int kPadX = 24;
	constexpr int kBarH = 30;
	const int desiredW = std::max(180, textWidth + kPadX);
	const int safeLeft = std::max(viewport.mX + 12, safe.mX + 12);
	const int rightEdge = std::min(viewport.mX + viewport.mWidth, safe.mX + safe.mWidth) - 16;
	const int maxBeforeLeave = leaveRect.mX - 10;
	const int topY = std::max(8, safe.mY + 8);

	if (choosingOverlay)
	{
		if (loadoutSlots > 0)
		{
			// Read-only SeedBank sits at x=[0, 446 + extra], y=[0, 87]; chooser card grid sits at x=[0, 465].
			const int bankRight = 446 + Board::SoloBankExtraWidth(loadoutSlots);
			const int rightGapX = bankRight + 10;
			const int rightGapW = maxBeforeLeave - rightGapX;
			if (rightGapW >= desiredW)
			{
				const int barX = rightGapX + (rightGapW - desiredW) / 2;
				return Rect(barX, topY, desiredW, kBarH);
			}
			// Not enough horizontal room between SeedBank and Leave Room (e.g. 4:3 or 8-11 slots):
			// place cleanly to the right of the card grid and below both SeedBank (87px) and Leave Room (topY+38).
			constexpr int kChooserPanelRight = 472;
			const int availW = std::max(140, rightEdge - kChooserPanelRight);
			const int barW = std::min(desiredW, availW);
			const int barX = kChooserPanelRight + (availW - barW) / 2;
			return Rect(barX, std::max(92, topY + 44), barW, kBarH);
		}
		// Enemy Hex Vote / Plant Draft / Hex Draft: entire top strip clear of avatars (y>=110) and Leave Room.
		const int availW = std::max(160, maxBeforeLeave - safeLeft);
		const int barW = std::min(desiredW, availW);
		const int barX = std::clamp(BOARD_WIDTH / 2 - barW / 2, safeLeft, maxBeforeLeave - barW);
		return Rect(barX, topY, barW, kBarH);
	}

	// Combat / Loading / Ready: sits below SeedBank (statusBarRect.mY >= 90), clear of avatars and Boss HP bar (< 740).
	const int minX = std::max(100, safeLeft);
	const int maxRight = std::min(736, rightEdge);
	const int availW = std::max(statusBarRect.mWidth, maxRight - minX);
	const int barW = std::clamp(desiredW, statusBarRect.mWidth, availW);
	const int barX = std::clamp(statusBarRect.mX, minX, std::max(minX, maxRight - barW));
	return Rect(barX, statusBarRect.mY, barW, statusBarRect.mHeight);
}

std::string CoopStageWidget::FormatObserverStatusMessage(LawnApp& app, RelayClient::SpectatorStatus status)
{
	using Status = RelayClient::SpectatorStatus;
	switch (status)
	{
	case Status::Disabled:
		return app.GetString("RELAY_SPECTATOR_DISABLED", "Spectating is disabled on this server.");
	case Status::VersionMismatch:
		return app.GetString("RELAY_SPECTATOR_VERSION", "Spectating requires compatible client versions.");
	case Status::Reconnecting:
		return app.GetString("RELAY_SPECTATOR_RECONNECT", "Teammate is reconnecting...");
	case Status::Left:
		return app.GetString("RELAY_SPECTATOR_LEFT", "Teammate left. Select another view.");
	case Status::Unavailable:
		return app.GetString("RELAY_SPECTATOR_UNAVAILABLE", "Spectating is unavailable. Select a player to retry.");
	default:
		return app.GetString("RELAY_SPECTATOR_WAIT", "Connecting to teammate view...");
	}
}

bool CoopStageWidget::ShouldAppendObserverLiveStatus(char phase, RelayClient::SpectatorStatus status,
	bool hasSnapshot, bool hasV2View, bool hasIntro)
{
	if (phase != 'P' && phase != 'R')
		return false;
	return !(status == RelayClient::SpectatorStatus::Watching && (hasSnapshot || hasV2View || hasIntro));
}

CoopStageWidget::CoopStageWidget(LawnApp* theApp) : mApp(theApp)
{
	mClip = false;
	Resize(0, 0, BOARD_WIDTH, BOARD_HEIGHT);
}

CoopStageWidget::~CoopStageWidget() { LawnWeatherHud::ClearOwner(this); RelayQuickSunHud::ClearOwner(this); PlantStatusView::ClearCoop(this); if(mApp) Chat::Close(*mApp); }

static Rect CoopMenuEntry(const LawnApp& app, int index)
{
	return Rect(CoopHudView::GetLayout(app).RightAnchor(798) - 168, 90 + 44 * index, 168, 40);
}

void CoopStageWidget::ShowNotice(const std::string& text)
{
	mNotice = text;
	mNoticeUntilMs = SDL_GetTicks() + 2200;
}

void CoopStageWidget::ClearSelection()
{
	mCursor.slotId = 255;
	mCursor.slotVersion = 0;
	mCursor.tool = 0;
	mDropCardId = 0;
	mDropCardSeed = SEED_NONE;
	mDropCardImitater = SEED_NONE;
	mAimingCannonId = 0;
	mAimingFrameSeq = 0;
}

void CoopStageWidget::ClearSpectatorGiftState()
{
	mSpectatorGiftSlot = -1;
	mSpectatorGiftQuote = {};
	mSpectatorGiftView = 0;
	mSpectatorGiftX = 0;
	mSpectatorGiftY = 0;
	mSpectatorGiftDragged = false;
}

int CoopStageWidget::CoopP2GiftBaseCost(const RelayCoop::DualHudState& hud, const RelayCoop::SlotState& slot)
{
	const int price = static_cast<int>(slot.price);
	if (!hud.giftHud || hud.giftHud->p2GiftFlowerOffset == 0 ||
		slot.seed >= NUM_SEEDS_IN_CHOOSER || (slot.flags & 4) != 0)
		return price;
	const auto seed = static_cast<SeedType>(slot.seed);
	const auto imitater = slot.imitater < NUM_SEEDS_IN_CHOOSER ? static_cast<SeedType>(slot.imitater) : SEED_NONE;
	const auto target = (seed == SEED_IMITATER && imitater != SEED_NONE) ? imitater : seed;
	const int nativeBase = Plant::GetBaseCost(seed, imitater);
	if (nativeBase <= 0)
		return price;
	if (hud.heldAugments)
	{
		const bool hasCostMod = std::ranges::any_of(*hud.heldAugments, [target](const auto& perk) {
			if (!perk.definition)
				return false;
			const auto e = perk.definition->effect;
			return (target == SEED_CHERRYBOMB && e == RelayPerkEffect::CherryCheapPowder) ||
				(target == SEED_HYPNOSHROOM && e == RelayPerkEffect::HypnoShroomGeneticMutation) ||
				(target == SEED_THREEPEATER && e == RelayPerkEffect::ThreepeaterLightweight) ||
				(target == SEED_TANGLEKELP && e == RelayPerkEffect::TangleKelpCheapWeed);
		});
		if (hasCostMod)
			return price;
	}
	return price > 0 ? price + static_cast<int>(hud.giftHud->p2GiftFlowerOffset) : nativeBase;
}

Sexy::Rect CoopStageWidget::ComputeCoopSpectatorGiftButtonRect(
	const Sexy::Rect& viewport, const Sexy::Rect& safe,
	int buttonWidth, int buttonHeight, int bankBottom)
{
	const int leftBound = std::max(viewport.mX, safe.mX);
	const int rightBound = std::min(viewport.mX + viewport.mWidth, safe.mX + safe.mWidth);
	const int w = std::max(1, buttonWidth);
	const int h = std::max(1, buttonHeight);
	const int x = std::max(leftBound + 16, rightBound - 16 - w);
	return Sexy::Rect(x, bankBottom + 2, w, h);
}

Sexy::Rect CoopStageWidget::ComputeCoopSpectatorWatchingBarRect(
	const Sexy::Rect& viewport, const Sexy::Rect& safe,
	const Sexy::Rect& giftButtonRect, int bankBottom)
{
	constexpr int kPreferredX = 120;
	constexpr int kPreferredW = 432;
	constexpr int kHeight = 30;
	constexpr int kMinGapToGift = 8;
	const int leftBound = std::max(viewport.mX, safe.mX);
	const int x = std::max(kPreferredX, leftBound + 12);
	const int maxRight = giftButtonRect.mWidth > 0
		? (giftButtonRect.mX - kMinGapToGift)
		: (std::min(viewport.mX + viewport.mWidth, safe.mX + safe.mWidth) - 16);
	const int availW = std::max(120, maxRight - x);
	const int w = std::min(kPreferredW, availW);
	return Sexy::Rect(x, bankBottom + 2, w, kHeight);
}

bool CoopStageWidget::HasFreshBattleFrame() const
{
	if (!mApp->mRelay)
		return false;
	const uint64_t now = SDL_GetTicks();
	return mApp->mRelay->ActiveCoopStream(now).freshBattle;
}

void CoopStageWidget::SelectSeedSlot(const RelayCoop::SlotState& slot)
{
	if (slot.owner != RelayCoop::Role::P2 || !(slot.flags & 1))
		return;
	if (mCursor.slotId == slot.slotId)
	{
		ClearSelection();
		return;
	}
	CancelTrackDrag();
	ClearSelection();
	mCursor.slotId = static_cast<uint8_t>(slot.slotId);
	mCursor.slotVersion = slot.version;
	mSelectionFirstSequence = mApp->mRelay->CoopNextCmdSequence();
}

void CoopStageWidget::ToggleButter(const RelayCoop::DualHudState& hud)
{
	if (hud.butterCooldownTicks)
		return;
	const bool selected = mCursor.tool == 2;
	CancelTrackDrag();
	ClearSelection();
	if (!selected)
	{
		mCursor.tool = 2;
		mSelectionFirstSequence = mApp->mRelay->CoopNextCmdSequence();
	}
}

bool CoopStageWidget::DrawButterCursor(RelayCoop::Phase phase) const
{
	return phase == RelayCoop::Phase::Playing && mApp->mRelay->GetRoom().finish == RelayClient::FinishKind::None &&
		HasFreshBattleFrame() && mCursor.tool == 2 && IMAGE_REANIM_CORNPULT_BUTTER &&
		!mApp->mRelay->CoopPause().paused && !mMenuOpen && mRelayAugmentPage < 0 &&
		mWidgetManager->mMouseIn && mWidgetManager->mOverWidget == this && mMouseX >= 0 && mMouseY >= 0;
}

void CoopStageWidget::MouseLeave()
{
	mMouseX = mMouseY = -1;
	LawnWeatherHud::HandleMouseLeave(this);
	PlantStatusView::HandleCoopMouseMove(this, -9999, -9999, false);
	mCursor.col = mCursor.row = 255;
	mCursor.x = mCursor.y = 0xffff;
	if (mApp->mRelay)
		mApp->mRelay->SetCoopCursor(mCursor);
	if (mCursor.tool == 2)
		mApp->SetCursor(CURSOR_POINTER);
}

void CoopStageWidget::LostFocus()
{
	LawnWeatherHud::ClearInteraction(this);
	RelayQuickSunHud::Clear(this);
	Widget::LostFocus();
}

bool CoopStageWidget::ShowTransmutation(uint64_t now, RelayCoop::Phase phase) const
{
	if (!mTransmutationSelected || !mTransmutationRewardCount)
		return false;
	if (ShowEnemyHexVote(phase))
		return false;
	const auto& hud = mApp->mRelay->CoopHud();
	return now - mTransmutationStartedAt < SeedChooserScreen::TransmutationAnimationTicks * 10u ||
		(phase == RelayCoop::Phase::Draft && (!hud || (hud->voteOptions.empty() && hud->plantOptions.empty())));
}

bool CoopStageWidget::ShowEnemyHexVote(RelayCoop::Phase phase) const
{
	const auto& relay = *mApp->mRelay;
	const auto& room = relay.GetRoom();
	const auto& hud = relay.CoopHud();
	return phase == RelayCoop::Phase::Draft && room.phase == 'C' && room.enemyHexVote.tier > 0 &&
		(room.enemyHexVote.ready || (hud && hud->voteOptions.empty() && hud->plantOptions.empty()));
}

void CoopStageWidget::CancelTrackDrag()
{
	if (mTrackDrag < 0)
	{
#ifdef __ANDROID__
		mCursor.col = mCursor.row = 255;
		mCursor.x = mCursor.y = 0xffff;
		if (mApp && mApp->mRelay)
			mApp->mRelay->SetCoopCursor(mCursor);
#endif
		return;
	}
	mTrackDrag = -1;
	mApp->mRelay->SendCoopInput(std::string(1, static_cast<char>(RelayCoop::InputAction::ReleaseCarts)));
}

bool CoopStageWidget::ScreenToGrid(int x, int y, bool hasPool, bool hasRoof, uint8_t& outCol, uint8_t& outRow) const
{
	if (!LawnEnvironment::IsLawnColumn(x) || y < LAWN_YMIN || y >= BOARD_HEIGHT)
		return false;
	const int col = (x - LAWN_XMIN) / LAWN_TILE_WIDTH;
	const auto& hud = mApp->mRelay->CoopHud();
	if (mDropCardId)
		y += Board::PlantingSeedYOffset(mDropCardSeed == SEED_IMITATER ? mDropCardImitater : mDropCardSeed);
	else if (hud && mCursor.slotId < hud->slots.size())
	{
		const auto& slot = hud->slots[mCursor.slotId];
		const auto seed = static_cast<SeedType>(slot.seed == SEED_IMITATER ? slot.imitater : slot.seed);
		y += Board::PlantingSeedYOffset(seed);
	}
	if (y < LAWN_YMIN)
		return false;
	outCol = static_cast<uint8_t>(col);
	outRow = static_cast<uint8_t>(LawnEnvironment::GridRowAt(y, col, hasPool, hasRoof));
	return true;
}

void CoopStageWidget::Update()
{
	Widget::Update();
	if (!mApp || !mApp->mRelay)
		return;

	auto& relay = *mApp->mRelay;
	const auto& room = relay.GetRoom();
	const auto phase = relay.CoopPhase().value_or(RelayCoop::Phase::Loading);
	RelayQuickSunHud::ValidateCoop(this, *mApp, mMenuOpen, mRelayAugmentPage,
		HasFreshBattleFrame(), PlantStatusView::IsCoopDetailPanelOpen(this));
	if (mOutOfMoneyCounter > 0)
		--mOutOfMoneyCounter;
	if (!room.observerSeat && relay.TakeCoopViewUnavailable())
	{
		ClearSpectatorGiftState();
		ShowNotice(mApp->GetString("RELAY_SPECTATOR_COOP_UNAVAILABLE", "View unavailable. Returned to your co-op seat."));
	}
	if (!room.observerSeat && relay.SpectatorTarget())
	{
		mTrackDrag = -1;
		mMatchCache.Clear();
		mHugeWaveWarning.reset();
		mPendingGhosts.clear();
		mSwipeLimiter.Reset();
		ClearSelection();
		if (Chat::IsOpen())
			ClearSpectatorGiftState();
		const auto& hud = relay.CoopHud();
		while (const auto receipt = relay.TakeCoopInputReceipt())
		{
			using RelayCoop::InputAction;
			if (receipt->action != InputAction::GiftSun && receipt->action != InputAction::GiftCard)
				continue;
			if (receipt->result == RelayCoop::Result::Applied)
			{
				if (receipt->action == InputAction::GiftCard)
					mApp->PlaySample(Sexy::SOUND_SEEDLIFT);
			}
			else
			{
				mApp->PlaySample(Sexy::SOUND_BUZZER);
				if (receipt->result == RelayCoop::Result::InsufficientSun)
					mOutOfMoneyCounter = 70;
				if (receipt->action == InputAction::GiftSun && receipt->result == RelayCoop::Result::ToolCoolingDown)
				{
					const int wait = (hud && hud->giftWaitSeconds && *hud->giftWaitSeconds) ? *hud->giftWaitSeconds : 3;
					ShowNotice(RelayClient::SunGiftLabel(*mApp, wait, mApp->GetString("RELAY_GIFT_PENDING", "Sending...")));
				}
				else
					ShowNotice(CoopRejectMessage(*mApp, receipt->result));
			}
		}
		if (mWidgetManager && mWidgetManager->mOverWidget == this)
			MouseMove(mMouseX, mMouseY);
		MarkDirty();
		return;
	}
	ClearSpectatorGiftState();
	const auto currentFrame = relay.ActiveCoopStream(SDL_GetTicks()).curr;
	const bool warning = phase == RelayCoop::Phase::Playing && room.phase == 'P' &&
		room.finish == RelayClient::FinishKind::None &&
		currentFrame &&
		currentFrame->boardEpoch == room.match && currentFrame->hugeWaveWarning;
	if (!warning)
		mHugeWaveWarning.reset();
	else
	{
		if (!mHugeWaveWarning)
		{
			mHugeWaveWarning = std::make_unique<MessageWidget>(mApp);
			mHugeWaveWarning->SetLabel("[ADVICE_HUGE_WAVE]", MESSAGE_STYLE_HUGE_WAVE);
		}
		if (!relay.CoopPause().paused)
			mHugeWaveWarning->Update();
	}
	if (mTrackDrag >= 0 && (!mWidgetManager->mHasFocus || phase != RelayCoop::Phase::Playing ||
		!HasFreshBattleFrame() || relay.CoopPause().paused || SDL_GetTicks() - mTrackStartMs >= WaterwayTracks::LockMs))
		CancelTrackDrag();
	const bool stageClearCollect = phase == RelayCoop::Phase::Settling &&
		room.finish == RelayClient::FinishKind::StageClear;
	const bool canKeepSwipeLimiter = (phase == RelayCoop::Phase::Playing && room.finish == RelayClient::FinishKind::None) ||
		stageClearCollect;
	if (!canKeepSwipeLimiter || !HasFreshBattleFrame())
		mSwipeLimiter.Reset();
	if (phase != RelayCoop::Phase::Playing || room.finish != RelayClient::FinishKind::None || !HasFreshBattleFrame())
	{
		mPlantStatus.selected = 0;
		mPlantStatus.selectedCol = -1;
		mPlantStatus.selectedRow = -1;
		mPlantStatus.entries.clear();
	}
	if (phase != RelayCoop::Phase::Choosing)
	{
		mExtensionPage = false;
		mApp->KillDialog(Dialogs::DIALOG_IMITATER);
	}
	else if (mApp->GetDialog(Dialogs::DIALOG_IMITATER))
	{
		const auto& hud = relay.CoopHud();
		if (!hud || !hud->loadoutRevision || !CoopHudView::CanChooseImitater(*hud))
			mApp->KillDialog(Dialogs::DIALOG_IMITATER);
	}
	const auto nowIntro = SDL_GetTicks();
	const auto activeIntro = relay.ActiveCoopStream(nowIntro);
	const bool introShowing = activeIntro.curr && activeIntro.curr->intro &&
		nowIntro - activeIntro.curr->receivedAtMs < 1000 &&
		!activeIntro.curr->intro->chooserVisible;
	if (phase == RelayCoop::Phase::Loading || phase == RelayCoop::Phase::Draft ||
		ShowEnemyHexVote(phase) || room.finish != RelayClient::FinishKind::None || introShowing)
	{
		if (mRelayAugmentPage >= 0)
		{
			mRelayAugmentPage = -1;
			RelayHexOverviewUi::CloseCleanup();
		}
	}
	if (room.observerSeat)
	{
		mMenuOpen = false;
		if (mRelayAugmentPage >= 0)
		{
			mRelayAugmentPage = -1;
			RelayHexOverviewUi::CloseCleanup();
		}
		ClearSelection();
		CancelTrackDrag();
	}
	if ((phase == RelayCoop::Phase::Draft || (room.observerSeat && room.phase == 'C')) && !IMAGE_AWARDSCREEN_BACK)
	{
		const auto& hud = relay.CoopHud();
		if (room.observerSeat || (hud && !hud->plantOptions.empty()))
			PvzpLoadResources("DelayLoad_AwardScreen");
	}
	const auto now = SDL_GetTicks();
	if (room.match != mTransmutationMatch)
	{
		mSwipeLimiter.Reset();
		mRefreshSequence = 0;
		mTransmutationMatch = room.match;
		mTransmutationRound = 0;
		mTransmutationSelected = nullptr;
		mTransmutationRewardCount = 0;
	}
	if (phase == RelayCoop::Phase::Draft)
	{
		const auto* team = CoopTeamMember(room);
		for (const auto& draft : room.augments)
		{
			if (!team || draft.member != team->id || draft.round <= mTransmutationRound || draft.rewards.empty() ||
				draft.status != RelayClient::AugmentStatus::Selected)
				continue;
			const auto definitions = GetRelayPerkDefinitions();
			const auto selected = std::ranges::find(definitions, std::string_view(draft.selected), &RelayPerkDefinition::id);
			if (selected == definitions.end() || selected->effect != RelayPerkEffect::Transmutation)
				continue;
			mTransmutationRound = draft.round;
			mTransmutationRewardCount = 0;
			for (const auto& [quality, id] : draft.rewards)
			{
				const auto reward = std::ranges::find(definitions, std::string_view(id), &RelayPerkDefinition::id);
				if (reward != definitions.end() && mTransmutationRewardCount < mTransmutationRewards.size())
					mTransmutationRewards[mTransmutationRewardCount++] = {&*reward, quality, 1, true};
			}
			mTransmutationSelected = &*selected;
			mTransmutationQuality = draft.quality;
			mTransmutationStartedAt = now;
		}
	}
	if (mTransmutationSelected && ShowEnemyHexVote(phase) &&
		now - mTransmutationStartedAt >= SeedChooserScreen::TransmutationAnimationTicks * 10u)
	{
		mTransmutationSelected = nullptr;
		mTransmutationRewardCount = 0;
	}
	std::erase_if(mPendingGhosts, [now](const PendingGhost& g) { return now - g.createdAtMs > 1000; });

	if (mRefreshSequence)
	{
		const auto* profile = mApp->CoopPaymentProfile();
		if (!profile || !profile->PendingCoopRefresh(room.id))
			mRefreshSequence = 0;
	}
	while (const auto receipt = relay.TakeCoopInputReceipt())
	{
		if (mRefreshSequence && receipt->sequence == mRefreshSequence && receipt->action == RelayCoop::InputAction::RefreshOpeningOption)
			mRefreshSequence = 0;
		std::erase_if(mPendingGhosts, [&receipt](const PendingGhost& g) { return g.cmdSeq == receipt->sequence; });
		// A late rejection must not cancel a newer selection or an unrelated tool.
		// Keep held plant cards selected on InvalidTarget (matching native Board::MouseDownWithPlant).
		using RelayCoop::InputAction;
		const bool keepHeldPlantOnIllegalTarget =
			(receipt->action == InputAction::Plant || receipt->action == InputAction::PlantDropCard) &&
			receipt->result == RelayCoop::Result::InvalidTarget;
		if (receipt->sequence >= mSelectionFirstSequence && !keepHeldPlantOnIllegalTarget &&
			((receipt->action == InputAction::Plant && mCursor.slotId != 255) ||
			 (receipt->action == InputAction::PlantDropCard && mDropCardId) ||
			 (receipt->action == InputAction::ButterRain && mCursor.tool == 2)))
			ClearSelection();
#ifdef __ANDROID__
		if (keepHeldPlantOnIllegalTarget)
		{
			mCursor.col = mCursor.row = 255;
			mCursor.x = mCursor.y = 0xffff;
			relay.SetCoopCursor(mCursor);
		}
#endif
		if (receipt->result != RelayCoop::Result::Applied)
		{
			if (receipt->action == RelayCoop::InputAction::LockCart)
				CancelTrackDrag();
			if (receipt->result == RelayCoop::Result::InsufficientSun)
				mOutOfMoneyCounter = 70;
			mApp->PlaySample(Sexy::SOUND_BUZZER);
			if (receipt->action == RelayCoop::InputAction::Ready && receipt->result == RelayCoop::Result::NotReady)
				ShowNotice(mApp->GetString("RELAY_ROOM_COOP_LOADOUT_INCOMPLETE", "Fill your seed slots before confirming."));
			else if (receipt->action == RelayCoop::InputAction::GiftSun && receipt->result == RelayCoop::Result::ToolCoolingDown)
			{
				const auto& hudNow = relay.CoopHud();
				const int wait = (hudNow && hudNow->giftWaitSeconds && *hudNow->giftWaitSeconds) ? *hudNow->giftWaitSeconds : 3;
				ShowNotice(RelayClient::SunGiftLabel(*mApp, wait, mApp->GetString("RELAY_GIFT_PENDING", "Sending...")));
			}
			else
				ShowNotice(CoopRejectMessage(*mApp, receipt->result));
		}
	}

	const auto& hud = relay.CoopHud();
	const auto* teamMember = CoopTeamMember(room);
	const bool partnerTakeover = teamMember && teamMember->coopPartner && teamMember->coopPartner->takeover;
	if (relay.CoopPhase() != RelayCoop::Phase::Playing || room.finish != RelayClient::FinishKind::None ||
		!hud || !HasFreshBattleFrame() || Chat::IsOpen() || mApp->HasVisibleDialog() ||
		mMenuOpen || mRelayAugmentPage >= 0 || partnerTakeover)
	{
		ClearSelection();
		if (relay.CoopPhase() != RelayCoop::Phase::Playing || room.finish != RelayClient::FinishKind::None ||
			!hud || !HasFreshBattleFrame())
			mPendingGhosts.clear();
	}
	else if (mDropCardId != 0)
	{
		const auto activeStream = relay.ActiveCoopStream(now);
		if (activeStream.freshBattle &&
			std::ranges::none_of(activeStream.hotspots, [this](const auto& h) {
				return h.action == static_cast<uint8_t>(RelayCoop::InputAction::SelectableDropCard) &&
					static_cast<uint32_t>(h.stableId) == mDropCardId;
			}))
			ClearSelection();
	}
	else if (mCursor.slotId != 255)
	{
		if (mCursor.slotId >= hud->slots.size())
			ClearSelection();
		else
		{
			const auto& slot = hud->slots[mCursor.slotId];
			if (slot.owner != RelayCoop::Role::P2 || !(slot.flags & 1) || slot.version != mCursor.slotVersion)
				ClearSelection();
		}
	}
	else if (mCursor.tool && (mCursor.tool != 2 || hud->butterCooldownTicks))
		ClearSelection();
	if (mWidgetManager->mOverWidget == this)
		mApp->SetCursor(DrawButterCursor(phase) ? CURSOR_NONE
			: LawnWeatherHud::IsBadgeHovered(this, mMouseX, mMouseY) ? CURSOR_HAND : CURSOR_POINTER);
#ifdef __ANDROID__
	if (mWidgetManager && mWidgetManager->mDownButtons)
		MouseMove(mMouseX, mMouseY);
#else
	MouseMove(mMouseX, mMouseY);
#endif
	MarkDirty();
}

bool CoopStageWidget::WantsWideMouse(int x, int y)
{
	if (RelayQuickSunHud::IsArmed(this))
		return true;
	if (PlantStatusView::IsCoopDetailPanelOpen(this) || PlantStatusView::IsPointInCoopFloatingCard(this, x, y))
		return true;
	if (LawnWeatherHud::ContainsPoint(this, x, y))
		return true;
	if (!mApp || !mApp->mRelay)
		return false;
	const auto& relay = *mApp->mRelay;
	const auto& room = relay.GetRoom();
	const auto& hud = relay.CoopHud();
	const auto layout = CoopHudView::GetLayout(*mApp, hud ? static_cast<int>(hud->slots.size()) : 0, hud && hud->superGloveOwned);
	if (Chat::Hit(*mApp, x, y)) return true;
	if (room.observerSeat)
	{
		const auto overlay = ComputeObserverOverlay(*mApp);
		if (overlay.leaveRect.Contains(x, y))
			return true;
		const auto [pool, roof] = ObserverSceneTerrain(*mApp);
		if (Board::HitObserverAvatar(*mApp, x, y, pool, roof) != 0)
			return true;
		return false;
	}
	if (x < 0 && relay.CoopPhase() == RelayCoop::Phase::Playing &&
		(room.phase == 'P' || relay.IsInScorePrep()))
	{
		const auto [pool, roof] = GetCoopGridTerrain(room, hud, relay.ActiveCoopStream(SDL_GetTicks()).background);
		if (Board::HitCoopTeammateAvatar(*mApp, x, y, pool, roof) != 0) return true;
	}
	if (!room.observerSeat && hud && !relay.SpectatorTarget() &&
		RelayQuickSunHud::CoopOwnTopSunRect(*mApp, *hud).Contains(x, y))
		return true;
	if (!layout.IsWide()) return false;
	if (relay.SpectatorTarget())
	{
		if (Board::SpectatorReturnRect().Contains(x, y) || CoopSpectatorGiftButtonRect(*mApp).Contains(x, y))
			return true;
		const auto bank = CoopSpectatorGiftBank(*mApp, hud ? &*hud : nullptr);
		return bank.frame.Contains(x, y) || bank.hint.Contains(x, y);
	}
	if (CoopHudView::MenuRect(*mApp).Contains(x, y) ||
		(mMenuOpen && (CoopMenuEntry(*mApp, 0).Contains(x, y) || CoopMenuEntry(*mApp, 1).Contains(x, y))))
		return true;
	if (mRelayAugmentPage >= 0 && !room.observerSeat)
		return true;
	if (const auto* team = CoopTeamMember(room); team &&
		relay.CoopPhase() != RelayCoop::Phase::Draft && !ShowEnemyHexVote(relay.CoopPhase().value_or(RelayCoop::Phase::Loading)) &&
		Board::RelayAugmentsContains(*mApp, mRelayAugmentPage, x, y, relay.SpectatorTarget() ? 0 : team->id))
		return true;
	if (!hud || x >= 0 || x < layout.coopX)
		return false;
	return relay.CoopPhase() == RelayCoop::Phase::Choosing || y < CoopHudLayout::CardHeight + 8;
}

bool CoopStageWidget::ObserverControlAt(int x, int y) const
{
	if (!mApp || !mApp->mRelay)
		return false;
	const auto& room = mApp->mRelay->GetRoom();
	if (!room.observerSeat)
		return false;
	if (LawnWeatherHud::ContainsPoint(this, x, y))
		return true;
	const auto overlay = ComputeObserverOverlay(*mApp);
	if (overlay.leaveRect.Contains(x, y) || overlay.statusBarRect.Contains(x, y))
		return true;
	const auto [pool, roof] = ObserverSceneTerrain(*mApp);
	return Board::HitObserverAvatar(*mApp, x, y, pool, roof) != 0;
}

static const RelayCoopFrame::HotspotEntry* BestLawnHotspot(
	std::span<const RelayCoopFrame::HotspotEntry> clickHotspots, int x, int y, bool holdingAction)
{
	const RelayCoopFrame::HotspotEntry* best = nullptr;
	int64_t bestDistSq = INT64_MAX;
	for (const auto& h : clickHotspots)
	{
		const bool pickup = h.action == static_cast<uint8_t>(RelayCoop::InputAction::PickUp);
		if (!pickup && holdingAction)
			continue;
		const int64_t limit = static_cast<int64_t>(h.radius) + 10;
		const int64_t dx = static_cast<int64_t>(x) - h.x;
		const int64_t dy = static_cast<int64_t>(y) - h.y;
		const int64_t d2 = dx * dx + dy * dy;
		const bool bestIsPickup = best && best->action == static_cast<uint8_t>(RelayCoop::InputAction::PickUp);
		if (d2 <= limit * limit && ((pickup && !bestIsPickup) || (pickup == bestIsPickup && d2 < bestDistSq)))
		{
			bestDistSq = d2;
			best = &h;
		}
	}
	return best;
}

static bool CoopKickVoteContains(const LawnApp& app, const RelayClient& relay, int x, int y)
{
	const auto& room = relay.GetRoom();
	const auto& vote = relay.GetKickVote();
	if (!RelayKickVoteUi::IsVisible(room, vote))
		return false;
	auto kvCtx = RelayKickVoteUi::MakeContextFromApp(app);
	if (room.observerSeat)
	{
		kvCtx.hasSpectateBanner = true;
		const auto placement = room.phase == 'P'
			? RelayKickVoteUi::Placement::PlayingModal
			: RelayKickVoteUi::Placement::ObserverReadOnly;
		return RelayKickVoteUi::Contains(room, vote, placement, x, y, kvCtx);
	}
	const auto phase = relay.CoopPhase().value_or(RelayCoop::Phase::Loading);
	kvCtx.coopChoosing = (phase == RelayCoop::Phase::Choosing);
	kvCtx.topMenuLeft = CoopHudView::MenuRect(app).mX;
	if (const auto& hud = relay.CoopHud())
		kvCtx.chooserRight = CoopHudView::GetLayout(app, static_cast<int>(hud->slots.size()), hud->superGloveOwned).coopX + 465;
	const auto placement = room.phase == 'P'
		? RelayKickVoteUi::Placement::PlayingModal
		: RelayKickVoteUi::Placement::CoopReadOnly;
	return RelayKickVoteUi::Contains(room, vote, placement, x, y, kvCtx);
}

static bool InspectPhase(const RelayClient::RoomInfo& room)
{
	return room.phase == 'P' || (room.observerSeat && room.phase == 'R');
}

bool CoopStageWidget::CanInspectReplica(int x, int y) const
{
	if (!mApp || !mApp->mRelay || !mApp->mActive || !mWidgetManager || !mWidgetManager->mHasFocus ||
		mApp->HasVisibleDialog() || mMenuOpen ||
		mRelayAugmentPage >= 0 || Chat::IsOpen() || Chat::Captured() || Chat::Hit(*mApp, x, y)) return false;
	auto& relay = *mApp->mRelay;
	if (CoopKickVoteContains(*mApp, relay, x, y)) return false;
	if (LawnWeatherHud::ContainsPoint(this, x, y)) return false;
	const auto& room = relay.GetRoom();
	if (!InspectPhase(room) || room.finish != RelayClient::FinishKind::None ||
		(!mNotice.empty() && SDL_GetTicks() < mNoticeUntilMs &&
			Rect(BOARD_WIDTH / 2 - 160, relay.SpectatorTarget() && !room.observerSeat ? 124 : 84, 320, 28).Contains(x, y)) ||
		ObserverControlAt(x, y) || y < 85 ||
		CoopHudView::MenuRect(*mApp).Contains(x, y)) return false;
	if (!room.observerSeat && relay.SpectatorTarget())
	{
		if (SpectateWatchingBarRect(*mApp).Contains(x, y) || Board::SpectatorReturnRect().Contains(x, y) ||
			CoopSpectatorGiftButtonRect(*mApp).Contains(x, y))
			return false;
		const auto& hud = relay.CoopHud();
		const auto bank = CoopSpectatorGiftBank(*mApp, hud ? &*hud : nullptr);
		if (bank.frame.Contains(x, y) || bank.hint.Contains(x, y))
			return false;
	}
	if (const auto* team = CoopTeamMember(room); team &&
		Board::RelayAugmentsContains(*mApp, mRelayAugmentPage, x, y, team->id)) return false;
	const auto& hud = relay.CoopHud();
	const auto active = relay.ActiveCoopStream(SDL_GetTicks());
	const auto [pool, roof] = GetCoopGridTerrain(room, hud, active.background);
	if (Board::CoopTeammateAt(*mApp, nullptr, x, y, pool, roof)) return false;
	if (room.observerSeat || relay.SpectatorTarget()) return relay.HasSyncV2SpectatorView();
	if (IMAGE_COINBANK && Rect(57, BOARD_HEIGHT - 1 - IMAGE_COINBANK->GetHeight(),
		IMAGE_COINBANK->GetWidth(), IMAGE_COINBANK->GetHeight()).Contains(x, y)) return false;
	if (!hud || !active.v2 || !active.freshBattle || relay.CoopPause().paused ||
		mTrackDrag >= 0 || mCursor.slotId != 255 || mCursor.tool || mDropCardId || mAimingCannonId) return false;
	const auto layout = CoopHudView::GetLayout(*mApp, static_cast<int>(hud->slots.size()), hud->superGloveOwned);
	return !CoopHudView::ToolRect(layout, 0).Contains(x, y) && !CoopHudView::ToolRect(layout, 1).Contains(x, y) &&
		!(layout.glove && CoopHudView::GloveRect(layout).Contains(x, y)) && CoopHudView::HitTestP2Slot(layout, *hud, x, y) < 0;
}

static std::vector<PlantStatusView::PlantEntry> FilterCoopVisiblePlantEntries(
	RelayClient& relay, bool spectating, bool accelerated,
	std::span<const PlantStatusView::PlantEntry> raw)
{
	std::vector<PlantStatusView::PlantEntry> out;
	out.reserve(raw.size());
	for (const auto& e : raw)
	{
		const bool occ = spectating
			? relay.IsSyncV2SpectatorCellOccluded(e.column, e.row, accelerated)
			: relay.IsSyncV2CoopCellOccluded(e.column, e.row, accelerated);
		if (!occ)
			out.push_back(e);
	}
	return out;
}

void CoopStageWidget::ReplicaInspect(Graphics* g, InspectPass pass)
{
	if (!mApp || !mApp->mRelay)
		return;
	auto& relay = *mApp->mRelay;
	const auto& room = relay.GetRoom();
	const bool focusLost = !mApp->mActive || !mWidgetManager || !mWidgetManager->mHasFocus;
	const bool holding = mCursor.slotId != 255 || mCursor.tool != 0 || mDropCardId != 0 || mAimingCannonId != 0;
	const bool blockedState = focusLost || mApp->HasVisibleDialog() || mMenuOpen || mRelayAugmentPage >= 0 ||
		Chat::IsOpen() || Chat::Captured() || !InspectPhase(room) || room.finish != RelayClient::FinishKind::None ||
		(!room.observerSeat && !relay.SpectatorTarget() && (holding || relay.CoopPause().paused));
	if (blockedState)
	{
		PlantStatusView::ClearCoop(this);
		return;
	}
	const bool spectating = relay.HasSyncV2SpectatorView();
	const auto scene = spectating ? relay.SyncV2SpectatorScene() : relay.ActiveCoopStream(SDL_GetTicks()).background;
	const bool pool = scene == BACKGROUND_3_POOL || scene == BACKGROUND_4_FOG;
	const bool roof = scene == BACKGROUND_5_ROOF || scene == BACKGROUND_6_BOSS;
	const auto& rawEntries = spectating ? relay.SyncV2SpectatorPlantStatuses() : relay.SyncV2CoopPlantStatuses();
	const auto entries = FilterCoopVisiblePlantEntries(relay, spectating, mApp->Is3DAccelerated(), rawEntries);
	const uint64_t source = spectating ? relay.SpectatorDisplayMember() : room.match;
	const bool pointerIn = mWidgetManager && mWidgetManager->mMouseIn && mApp->mActive && !mWidgetManager->mDownButtons;
	if (pass == InspectPass::Update)
	{
		PlantStatusView::UpdateCoopInspect(this, *mApp, entries, mMouseX, mMouseY, pointerIn,
			CanInspectReplica(mMouseX, mMouseY), pool, roof, source, spectating);
	}
	else if (pass == InspectPass::Badges)
	{
		PlantStatusView::DrawCoopBadges(this, *mApp, g, entries, pool, roof);
	}
	else
	{
		PlantStatusView::DrawCoopFloatingCard(this, *mApp, g, entries, pool, roof);
	}
}

void CoopStageWidget::Draw(Graphics* g)
{
	Graphics hudGraphics(*g);
	std::optional<GLInterface::ScopedScreenClip> hudClip;
	if (auto* display = mApp->mGLInterface.get(); display && display->HasPanoramicViewport() &&
		g->mDestImage == display->GetScreenImage())
	{
		hudClip.emplace(*display, nullptr);
		hudGraphics.mClipRect = display->GetLogicalViewport();
		g = &hudGraphics;
	}
	if (!mApp || !mApp->mRelay)
		return;

	struct CoopDrawFrameTimer
	{
		bool active;
		std::chrono::steady_clock::time_point start;
		~CoopDrawFrameTimer()
		{
			if (!active)
				return;
			const auto elapsedUs = std::chrono::duration_cast<std::chrono::microseconds>(
				std::chrono::steady_clock::now() - start).count();
			BattleLightingFrame::RecordFrameDrawTimeMs(static_cast<float>(elapsedUs) / 1000.0f);
		}
	} aLightingFrameTimer{
		mApp->mClientSettings.mLightingMode == ClientSettings::LightingMode::Full &&
			!mApp->mClientSettings.mReduceHighWaveEffects,
		std::chrono::steady_clock::now()
	};
	auto& relay = *mApp->mRelay;
	const auto phase = relay.CoopPhase().value_or(RelayCoop::Phase::Loading);
	const auto& room = relay.GetRoom();
	if (mInspectPhase != room.phase)
	{
		Weather::CloseBadge();
		LawnWeatherHud::ClearInteraction(this);
		PlantStatusView::ClearCoop(this);
		mInspectPhase = room.phase;
	}
	mWeatherBadgeVisible = false;
	if (room.observerSeat || (relay.SpectatorTarget() && phase == RelayCoop::Phase::Playing &&
		(room.phase == 'P' || relay.IsInScorePrep()) && room.finish == RelayClient::FinishKind::None))
	{
		DrawObserver(g);
		if (room.phase == 'C' && !Chat::IsOpen())
		{
			const auto preview = relay.SpectatorIntroFrames();
			mWeatherBadgeVisible = preview.curr && preview.curr->intro && preview.curr->intro->chooserVisible;
		}
		if (mWeatherBadgeVisible) Weather::Badge(*mApp, g);
		const bool isObserver = room.observerSeat != 0;
		const auto obsOverlay = isObserver ? ComputeObserverOverlay(*mApp) : ObserverOverlayLayout{};
		const bool obsChoosing = isObserver && room.phase == 'C' && room.finish == RelayClient::FinishKind::None;
		const Rect coopGiftR = !isObserver ? CoopSpectatorGiftButtonRect(*mApp) : Rect();
		const Rect coopWatchR = !isObserver ? SpectateWatchingBarRect(*mApp) : Rect();
		LawnWeatherHud::UpdateAndDrawCoopBadge(*this, *mApp, g,
			isObserver, !isObserver, obsChoosing || mWeatherBadgeVisible,
			!isObserver && mMenuOpen, !isObserver ? mRelayAugmentPage : -1, false, false, false, false, mSpectatorGiftSlot >= 0,
			obsOverlay.leaveRect, obsOverlay.statusBarRect, coopGiftR, coopWatchR);
		if (!isObserver)
		{
			const auto& specHud = relay.CoopHud();
			const Rect bankSun = CoopSpectatorGiftBank(*mApp, specHud ? &*specHud : nullptr).sun;
#ifdef __ANDROID__
			constexpr bool kTouchFloatingQuickSun = true;
#else
			constexpr bool kTouchFloatingQuickSun = false;
#endif
			RelayQuickSunHud::DrawOverlay(this, *mApp, g, bankSun, mMouseX, mMouseY,
				kTouchFloatingQuickSun, SDL_GetTicks());
		}
		ReplicaInspect(g, InspectPass::Card);
		LawnWeatherHud::DrawCoopTooltip(*this, *mApp, g);
		if (RelayKickVoteUi::IsVisible(room, relay.GetKickVote()))
		{
			auto kvCtx = RelayKickVoteUi::MakeContextFromApp(*mApp);
			kvCtx.hasSpectateBanner = true;
			RelayKickVoteUi::Draw(g, *mApp, room, relay.GetKickVote(),
				room.phase == 'P' ? RelayKickVoteUi::Placement::PlayingModal : RelayKickVoteUi::Placement::ObserverReadOnly,
				-9999, -9999, kvCtx);
		}
		const bool chatAllowed = room.finish == RelayClient::FinishKind::None &&
			room.phase != 'W' && room.phase != 'X' && !mApp->IsLeavingRelayRoom();
		if (chatAllowed)
			Chat::Draw(*mApp, g);
		else
			Chat::Close(*mApp);
		if (relay.HasSyncV2SpectatorView())
			PlantStatusView::DrawCoopDetailPanel(this, *mApp, g, relay.SyncV2SpectatorPlantStatuses());
		Board::DrawMaintenance(*mApp, g);
		return;
	}
	const auto& hud = relay.CoopHud();
	const auto* team = CoopTeamMember(room);
	const bool chatBlockingHover = Chat::IsOpen() || Chat::Captured() || Chat::Hit(*mApp, mMouseX, mMouseY);
	const int hoverX = (mRelayAugmentPage < 0 && !chatBlockingHover) ? mMouseX : -9999;
	const int hoverY = (mRelayAugmentPage < 0 && !chatBlockingHover) ? mMouseY : -9999;
	const auto now = SDL_GetTicks();
	const auto active = relay.ActiveCoopStream(now, true);
	const auto& prevFrame = active.prev;
	const auto& currFrame = active.curr;
	const auto adaptiveDelayMs = active.delayMs;
	const bool isSetup = IsSetupPhase(phase);
	const bool hasSyncV2Battle = active.v2;
	const bool hasFrames = currFrame != nullptr;
	const bool livePreview = hasFrames && currFrame && currFrame->intro && now - currFrame->receivedAtMs < 1000;
	const bool drawFrame = hasSyncV2Battle || (hasFrames && currFrame && (!isSetup || livePreview));
	if (!drawFrame || !prevFrame)
		mMatchCache.Clear();
	if (mDropCardId && active.freshBattle &&
		std::ranges::none_of(active.hotspots, [this](const auto& h) {
			return h.action == static_cast<uint8_t>(RelayCoop::InputAction::SelectableDropCard) &&
				static_cast<uint32_t>(h.stableId) == mDropCardId;
		}))
		ClearSelection();
	// The host may fire the same cannon while this player is choosing a target.
	if (mAimingCannonId && active.freshBattle && active.frameSeq != mAimingFrameSeq &&
		std::ranges::none_of(active.hotspots, [this](const auto& h) {
			return h.action == static_cast<uint8_t>(RelayCoop::InputAction::FireCannon) && h.stableId == mAimingCannonId;
		}))
	{
		mAimingCannonId = 0;
		mAimingFrameSeq = 0;
	}
	const auto [hasPool, hasRoof] = GetCoopGridTerrain(room, hud, active.background);
	const bool introShowing = livePreview && !currFrame->intro->chooserVisible;
	const bool readySetPlant = livePreview && currFrame->readySetPlant;
	const auto pauseState = relay.CoopPause();
	const bool waitingForBattleFrame = phase == RelayCoop::Phase::Playing && !active.freshBattle;
	const bool defeatPending = room.finish == RelayClient::FinishKind::DefeatPending;
	const bool defeat = room.finish == RelayClient::FinishKind::Defeat;

	if (drawFrame)
	{
		const auto t0 = std::chrono::steady_clock::now();
		Graphics aSpectator(*g);
		aSpectator.mAllowWideScreenEffects = false;
		if (hasSyncV2Battle)
		{
			ReplicaInspect(g, InspectPass::Update);
			relay.DrawSyncV2Coop(*mApp, &aSpectator, now);
			ReplicaInspect(g, InspectPass::Badges);
		}
		else
			RelaySpectatorView::DrawCoop(*mApp, &aSpectator, prevFrame.get(), *currFrame, now, adaptiveDelayMs, mMatchCache);
		const auto t1 = std::chrono::steady_clock::now();
		const uint64_t drawUs = static_cast<uint64_t>(
			std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count());
		relay.RecordCoopDrawTimeUs(drawUs);
	}
	else
	{
		g->SetColor(Color(20, 27, 17));
		g->FillFullScreenRect();
		if (room.hasStage)
		{
			const auto bgType = static_cast<BackgroundType>(room.stage.map);
			const auto theme = MapThemeManager::FromUint8(room.stage.mapTheme);
			const bool preview = IsSetupPhase(phase);
			const int x = preview ? BOARD_WIDTH - BOARD_IMAGE_WIDTH_OFFSET : 0;
			auto* display = mApp->mGLInterface.get();
			auto drawStageBackdrop = [&](Graphics& target, int offsetX) {
				Graphics shifted(target);
				shifted.Translate(offsetX, 0);
				if (!MapThemeManager::DrawBackdrop(&shifted, bgType, theme))
				{
					if (auto* background = RelaySpectatorView::LoadSceneBackground(bgType))
						target.DrawImage(background, offsetX - BOARD_OFFSET, 0);
				}
			};
			if (display && display->HasPanoramicViewport() && g->mDestImage == display->GetScreenImage())
			{
				GLInterface::ScopedScreenClip clip(*display, nullptr);
				Graphics world(*g);
				world.mClipRect = display->GetLogicalViewport();
				drawStageBackdrop(world, display->GetPanoramicCameraX(x));
			}
			else
				drawStageBackdrop(*g, x);
		}
	}

	if (readySetPlant && !pauseState.paused && phase != RelayCoop::Phase::Playing &&
		mReadySetPlantAudioEpoch != currFrame->boardEpoch)
	{
		mReadySetPlantAudioEpoch = currFrame->boardEpoch;
		mApp->PlaySpectatorBattleSample(SOUND_READYSETPLANT);
	}

	const bool transmutationShowing = !readySetPlant && ShowTransmutation(now, phase);
	if (transmutationShowing)
	{
		const int ticks = static_cast<int>(std::min<uint64_t>((now - mTransmutationStartedAt) / 10,
			SeedChooserScreen::TransmutationAnimationTicks));
		SeedChooserScreen::DrawTransmutationCards(g, *mApp, BOARD_WIDTH, *mTransmutationSelected, mTransmutationQuality,
			std::span(mTransmutationRewards).first(mTransmutationRewardCount), ticks);
	}
	else if (!introShowing && !readySetPlant && ShowEnemyHexVote(phase))
	{
		SeedChooserScreen::DrawEnemyHexVotePanel(g, *mApp, BOARD_WIDTH, BOARD_HEIGHT, hoverX, hoverY);
	}
	else if (!introShowing && !readySetPlant && phase == RelayCoop::Phase::Choosing && hud && hud->loadoutRevision)
	{
		const int hoverSeed = CoopHudView::HitTestChoosingSeed(CoopHudView::GetLayout(*mApp, static_cast<int>(hud->slots.size()), hud->superGloveOwned),
			*hud, hoverX, hoverY, mExtensionPage);
		CoopHudView::DrawChoosingOverlay(*mApp, g, *hud, mExtensionPage, hoverSeed, hoverX, hoverY);
		mWeatherBadgeVisible = !mMenuOpen && !Chat::IsOpen();
		if (mWeatherBadgeVisible) Weather::Badge(*mApp, g);
	}
	else if (!introShowing && !readySetPlant && phase == RelayCoop::Phase::Draft && hud && !hud->voteOptions.empty())
	{
		const auto* profile = mApp->CoopPaymentProfile();
		const bool pendingPayment = profile && profile->PendingCoopRefresh(room.id);
		CoopHudView::DrawPerkVoteOverlay(*mApp, g, *hud, true, hoverX, hoverY, profile != nullptr, pendingPayment);
		mWeatherBadgeVisible = !mMenuOpen && !Chat::IsOpen();
		if (mWeatherBadgeVisible) Weather::Badge(*mApp, g);
	}
	else if (!introShowing && !readySetPlant && phase == RelayCoop::Phase::Draft && hud && !hud->plantOptions.empty())
	{
		std::array<SeedType, 3> options{};
		std::ranges::transform(hud->plantOptions, options.begin(), [](uint8_t seed) { return static_cast<SeedType>(seed); });
		const auto cards = std::span(options).first(hud->plantOptions.size());
		const auto* profile = mApp->CoopPaymentProfile();
		const bool pendingPayment = profile && profile->PendingCoopRefresh(room.id);
		CoopHudView::DrawPlantDraft(*mApp, g, *hud, cards, hud->plantRound, hud->plantRounds, hoverX, hoverY,
			profile != nullptr, pendingPayment);
		mWeatherBadgeVisible = !mMenuOpen && !Chat::IsOpen();
		if (mWeatherBadgeVisible) Weather::Badge(*mApp, g);
	}
	else if (hud && !defeatPending && !defeat && (phase == RelayCoop::Phase::Playing || phase == RelayCoop::Phase::Intro ||
		phase == RelayCoop::Phase::Settling || phase == RelayCoop::Phase::Transition))
	{
		CoopHudView::DualHudDrawContext ctx;
		if (phase == RelayCoop::Phase::Playing)
			ctx.localRole = RelayCoop::Role::P2;
		ctx.p1Cursor = mApp->mClientSettings.mShowCoopPartnerCursor ? relay.CoopPeerCursor() : std::nullopt;
		ctx.p2Cursor = mCursor;
		ctx.p2Cursor->slotId = 255; // The local held plant is drawn over the controls.
		ctx.localSelectedSlot = mCursor.slotId;
		ctx.localSelectedTool = mCursor.tool;
		ctx.hasPool = hasPool;
		ctx.hasRoof = hasRoof;
		ctx.drawLawnCursors = phase == RelayCoop::Phase::Playing && !waitingForBattleFrame;
		CoopHudView::DrawDualHud(*mApp, g, *hud, ctx);
		if (IMAGE_SEEDBANK && phase != RelayCoop::Phase::Intro)
		{
			const auto layout = CoopHudView::GetLayout(*mApp, static_cast<int>(hud->slots.size()), hud->superGloveOwned);
			const Rect track(layout.BankX(1), IMAGE_SEEDBANK->GetHeight(), layout.BankWidth(1), 7);
			const bool hovered = !mMenuOpen && mApp->mActive && !mApp->HasVisibleDialog() && track.Contains(hoverX, hoverY);
			Board::DrawRelayProgress(*mApp, g, track, hovered);
		}

		if (phase == RelayCoop::Phase::Playing)
		{
			if (room.finish == RelayClient::FinishKind::None)
				Board::CoopTeammateAt(*mApp, g, hoverX, hoverY, hasPool, hasRoof, RelayQuickSunHud::IsArmed(this));
			if (room.finish == RelayClient::FinishKind::None && !waitingForBattleFrame && currFrame && !hasSyncV2Battle)
			{
				const bool mouseIn = !mMenuOpen && mRelayAugmentPage < 0 && mWidgetManager->mMouseIn;
				const auto* entries = &currFrame->plantStatuses;
				PlantStatusView::DrawRemote(*mApp, g, mPlantStatus, entries, hoverX, hoverY, mouseIn);
			}
			const int tileH = LawnEnvironment::GridRowHeight(hasPool, hasRoof);
			for (const auto& ghost : mPendingGhosts)
			{
				if (ghost.col >= MAX_GRID_SIZE_X || ghost.row >= MAX_GRID_SIZE_Y)
					continue;
				const int gx = LAWN_XMIN + ghost.col * LAWN_TILE_WIDTH;
				const int gy = LawnEnvironment::GridDrawY(ghost.col, ghost.row, hasPool, hasRoof);
				g->SetColor(Color(120, 236, 255, 110));
				g->FillRect(gx + 4, gy + 4, LAWN_TILE_WIDTH - 8, tileH - 8);
				if (ghost.seed < NUM_SEEDS_IN_CHOOSER)
				{
					Graphics pg(*g);
					pg.SetColorizeImages(true);
					pg.SetColor(Color(160, 240, 255, 165));
					SeedPacketDrawSeed(&pg, static_cast<float>(gx + 6), static_cast<float>(gy + 5),
						static_cast<SeedType>(ghost.seed),
						ghost.imitater < NUM_SEEDS_IN_CHOOSER ? static_cast<SeedType>(ghost.imitater) : SEED_NONE,
						0.0f, 0.0f, 1.0f);
				}
			}

			if (mAimingCannonId != 0 && mMouseX >= 0 && mMouseY >= 0)
			{
				g->SetColor(Color(255, 120, 80, 220));
				g->DrawRect(mMouseX - 18, mMouseY - 18, 36, 36);
				g->FillRect(mMouseX - 2, mMouseY - 22, 4, 44);
				g->FillRect(mMouseX - 22, mMouseY - 2, 44, 4);
			}
		}
	}
	else if (!introShowing && (phase == RelayCoop::Phase::Loading || IsSetupPhase(phase)))
	{
		g->SetColor(Color(16, 20, 14, 180));
		g->FillFullScreenRect();
		PvzpDrawString(g, mApp->GetString("RELAY_ROOM_COOP_LOADING", "Synchronizing Co-op stage..."),
			BOARD_WIDTH / 2, BOARD_HEIGHT / 2, FONT_HOUSEOFTERROR28, Color(255, 232, 164), DS_ALIGN_CENTER);
	}

	if (mTrackDrag >= 0 && mTrackDrag < WaterwayTracks::TrackCount && std::abs(mMouseY - mTrackStartY) > WaterwayTracks::DragThreshold)
		Board::DrawWaterwayTrackPreview(g, mTrackDrag,
			std::clamp((mMouseY - LAWN_YMIN) / LawnEnvironment::GridRowHeight(false, false), 0, 4), 2);
	if (pauseState.paused && !defeatPending && !defeat)
	{
		g->SetColor(Color(0, 0, 0, 120));
		g->FillFullScreenRect();
		if (!RelayKickVoteUi::IsVisible(room, relay.GetKickVote()) || room.phase != 'P')
			PvzpDrawString(g, mApp->GetString("RELAY_PAUSED", "Game Paused"),
				BOARD_WIDTH / 2, BOARD_HEIGHT / 2 - 20, FONT_HOUSEOFTERROR28, Color(255, 240, 180), DS_ALIGN_CENTER);
	}
	else if (waitingForBattleFrame)
	{
		g->SetColor(Color(0, 0, 0, 120));
		g->FillFullScreenRect();
		PvzpDrawString(g, mApp->GetString("RELAY_ROOM_COOP_LOADING", "Synchronizing Co-op stage..."),
			BOARD_WIDTH / 2, BOARD_HEIGHT / 2, FONT_HOUSEOFTERROR28, Color(255, 232, 164), DS_ALIGN_CENTER);
	}
	if (room.finish != RelayClient::FinishKind::None)
		Board::DrawRelayFinish(*mApp, g);
	else if (phase == RelayCoop::Phase::Playing && !waitingForBattleFrame && room.hasStage && room.stage.boss.active)
	{
		if (!hasSyncV2Battle)
			Board::DrawRelayZombossWarnings(g, room.stage.boss, currFrame ? currFrame->hostTick : 0);
		const bool canHoverBoss = !mMenuOpen && mRelayAugmentPage < 0 && mApp->mWidgetManager->mMouseIn && !mApp->HasVisibleDialog();
		const Point bossMouse(hoverX, hoverY);
		std::array<BattleHud::ElementReadout, 2> bossElems{};
		const int bossElemCount = hasSyncV2Battle ? relay.SyncV2CoopBossElements(bossElems) : 0;
		Board::DrawRelayZombossUI(g, room.stage.boss, nullptr, canHoverBoss ? &bossMouse : nullptr, nullptr,
			std::span<const BattleHud::ElementReadout>(bossElems.data(), static_cast<size_t>(bossElemCount)));
	}

	const auto menu = CoopHudView::MenuRect(*mApp);
	DrawStoneButton(g, menu.mX, menu.mY, menu.mWidth, menu.mHeight, mMenuOpen,
		menu.Contains(mMouseX, mMouseY), std::string(PvzpStringTranslate("[MENU_BUTTON]")));
	if (mMenuOpen)
	{
		const auto draw = [&](int index, const std::string& label) {
			const auto rect = CoopMenuEntry(*mApp, index);
			DrawStoneButton(g, rect.mX, rect.mY, rect.mWidth, rect.mHeight, false, rect.Contains(mMouseX, mMouseY), label);
		};
		if (phase == RelayCoop::Phase::Playing)
			draw(0, pauseState.paused ? mApp->GetString("RESUME_GAME", "Resume") : mApp->GetString("PAUSE_GAME", "Pause"));
		draw(1, mApp->GetString("RELAY_MATCH_ROOM_LEAVE", "Leave Room"));
	}
	else if (team && !introShowing && room.finish == RelayClient::FinishKind::None &&
		phase != RelayCoop::Phase::Draft && !ShowEnemyHexVote(phase))
		Board::DrawRelayAugments(*mApp, g, -1, mMouseX, mMouseY, relay.SpectatorTarget() ? 0 : team->id);

	const bool holdingCoopAction = mCursor.slotId != 255 || mCursor.tool != 0 || mDropCardId != 0 ||
		mAimingCannonId != 0 || mTrackDrag >= 0 || mSpectatorGiftSlot >= 0;
	const bool coopSpecHere = relay.SpectatorTarget() != 0;
	LawnWeatherHud::UpdateAndDrawCoopBadge(*this, *mApp, g,
		false, coopSpecHere, mWeatherBadgeVisible || phase == RelayCoop::Phase::Choosing || phase == RelayCoop::Phase::Draft,
		mMenuOpen, mRelayAugmentPage, introShowing, waitingForBattleFrame,
		transmutationShowing, ShowEnemyHexVote(phase), holdingCoopAction,
		Rect(), Rect(),
		coopSpecHere ? CoopSpectatorGiftButtonRect(*mApp) : Rect(),
		coopSpecHere ? SpectateWatchingBarRect(*mApp) : Rect());

	if (!mNotice.empty() && SDL_GetTicks() < mNoticeUntilMs)
	{
		const Rect noticeRect(BOARD_WIDTH / 2 - 160, 84, 320, 28);
		g->SetColor(Color(28, 16, 14, 210));
		g->FillRect(noticeRect);
		g->SetColor(Color(255, 164, 128));
		g->DrawRect(noticeRect.mX, noticeRect.mY, noticeRect.mWidth - 1, noticeRect.mHeight - 1);
		if (_Font* noticeFont = RelaySlateUi::HudFont(12))
			RelaySlateUi::DrawTextClipped(g, mNotice, noticeFont, Color(255, 224, 210),
				{noticeRect.mX + 6, noticeRect.mY, noticeRect.mWidth - 12, noticeRect.mHeight}, DS_ALIGN_CENTER, true);
	}
	const bool battleActive = phase == RelayCoop::Phase::Playing && room.finish == RelayClient::FinishKind::None;
	if (IMAGE_COINBANK && battleActive)
	{
		const int bankY = BOARD_HEIGHT - 1 - IMAGE_COINBANK->GetHeight();
		g->DrawImage(IMAGE_COINBANK, 57, bankY);
		PvzpDrawString(g, mApp->GetMoneyString(mApp->GetCoinBalance()), 173, bankY + 24,
			FONT_CONTINUUMBOLD14, Color(180, 255, 90), DS_ALIGN_RIGHT);
	}
	if (battleActive && drawFrame && currFrame && currFrame->hugeWaveWarning && mHugeWaveWarning)
		mHugeWaveWarning->Draw(g);

	if (DrawButterCursor(phase))
	{
		auto* butter = IMAGE_REANIM_CORNPULT_BUTTER;
		g->DrawImage(butter, mMouseX - butter->GetWidth() / 2, mMouseY - butter->GetHeight() / 2);
	}
	const bool allowPointerPreview =
#ifdef __ANDROID__
		(mWidgetManager && mWidgetManager->mDownButtons != 0);
#else
		true;
#endif
	if (battleActive && allowPointerPreview && !waitingForBattleFrame && !pauseState.paused && !mMenuOpen && mRelayAugmentPage < 0 &&
		mMouseX >= 0 && mMouseY >= 0)
	{
		SeedType seed = mDropCardSeed;
		SeedType imitater = mDropCardImitater;
		if (!mDropCardId && hud && mCursor.slotId < hud->slots.size())
		{
			const auto& slot = hud->slots[mCursor.slotId];
			if (slot.seed < NUM_SEEDS_IN_CHOOSER && slot.version == mCursor.slotVersion)
			{
				seed = static_cast<SeedType>(slot.seed);
				imitater = slot.imitater < NUM_SEEDS_IN_CHOOSER ? static_cast<SeedType>(slot.imitater) : SEED_NONE;
			}
		}
		if (seed != SEED_NONE)
		{
			Graphics preview(*g);
			preview.SetColorizeImages(true);
			preview.SetColor(Color(155, 234, 255, 180));
			SeedPacketDrawSeed(&preview, static_cast<float>(std::clamp(mMouseX - 25, 0, BOARD_WIDTH - 50)),
				static_cast<float>(std::clamp(mMouseY - 30, 0, BOARD_HEIGHT - 60)),
				seed, imitater, 0, 0, 1.0f);
		}
	}
	if (battleActive && hud)
	{
#ifdef __ANDROID__
		constexpr bool kTouchFloatingQuickSun = true;
#else
		constexpr bool kTouchFloatingQuickSun = false;
#endif
		RelayQuickSunHud::DrawOverlay(this, *mApp, g, RelayQuickSunHud::CoopOwnTopSunRect(*mApp, *hud),
			mMouseX, mMouseY, kTouchFloatingQuickSun, now);
	}
	if (battleActive && hasSyncV2Battle) ReplicaInspect(g, InspectPass::Card);
	else mReplicaHover = {};
	LawnWeatherHud::DrawCoopTooltip(*this, *mApp, g);
	if (RelayKickVoteUi::IsVisible(room, relay.GetKickVote()))
	{
		auto kvCtx = RelayKickVoteUi::MakeContextFromApp(*mApp);
		kvCtx.coopChoosing = (phase == RelayCoop::Phase::Choosing);
		kvCtx.topMenuLeft = CoopHudView::MenuRect(*mApp).mX;
		if (hud)
			kvCtx.chooserRight = CoopHudView::GetLayout(*mApp, static_cast<int>(hud->slots.size()), hud->superGloveOwned).coopX + 465;
		RelayKickVoteUi::Draw(g, *mApp, room, relay.GetKickVote(),
			room.phase == 'P' ? RelayKickVoteUi::Placement::PlayingModal : RelayKickVoteUi::Placement::CoopReadOnly,
			-9999, -9999, kvCtx);
	}
	if (!mMenuOpen && team && !introShowing && room.finish == RelayClient::FinishKind::None &&
		phase != RelayCoop::Phase::Draft && !ShowEnemyHexVote(phase) && mRelayAugmentPage >= 0)
	{
		const bool canHover = mApp->mActive && mWidgetManager->mMouseIn && !mApp->HasVisibleDialog();
		RelayHexOverviewUi::Draw(*mApp, nullptr, g,
			canHover ? mMouseX : -9999, canHover ? mMouseY : -9999,
			relay.SpectatorTarget() ? 0 : team->id);
	}
	const bool chatAllowed = room.finish == RelayClient::FinishKind::None &&
		room.phase != 'W' && room.phase != 'X' && !mApp->IsLeavingRelayRoom();
	if (chatAllowed && !mMenuOpen) Chat::Draw(*mApp, g);
	else if (!chatAllowed) Chat::Close(*mApp);
	if (battleActive && hasSyncV2Battle)
		PlantStatusView::DrawCoopDetailPanel(this, *mApp, g, relay.SyncV2CoopPlantStatuses());
	Board::DrawMaintenance(*mApp, g);
}

void CoopStageWidget::DrawObserver(Graphics* g)
{
	auto& relay = *mApp->mRelay;
	const auto& room = relay.GetRoom();
	const auto now = SDL_GetTicks();
	Graphics view(*g);
	const bool battlePhase = room.phase == 'P' || room.phase == 'R' || room.phase == 'F';
	const bool hasV2View = battlePhase && relay.HasSyncV2SpectatorView();
	const auto* snapshot = (!hasV2View && battlePhase) ? relay.SpectatorSnapshot() : nullptr;
	const auto intro = (!hasV2View && !snapshot) ? relay.SpectatorIntroFrames() : RelayClient::SpectatorIntroStream{};
	const bool hasIntro = intro.curr != nullptr;
	const bool introReadySetPlant = hasIntro && intro.curr->readySetPlant;
	const bool introCutsceneOnly = hasIntro && intro.curr->intro && !intro.curr->intro->chooserVisible;
	if (hasV2View)
	{
		ReplicaInspect(g, InspectPass::Update);
		relay.DrawSyncV2Spectator(*mApp, &view, nullptr);
		ReplicaInspect(g, InspectPass::Badges);
	}
	else if (snapshot)
	{
		mReplicaHover = {};
		RelaySpectatorView::Draw(*mApp, &view, *snapshot);
	}
	else if (hasIntro)
	{
		mReplicaHover = {};
		Graphics introG(view);
		introG.mAllowWideScreenEffects = false;
		RelaySpectatorView::DrawCoop(*mApp, &introG, intro.prev.get(), *intro.curr, now, 80.0, mMatchCache);
		if (introReadySetPlant && mReadySetPlantAudioEpoch != intro.curr->boardEpoch)
		{
			mReadySetPlantAudioEpoch = intro.curr->boardEpoch;
			mApp->PlaySpectatorBattleSample(SOUND_READYSETPLANT);
		}
	}
	else
	{
		mReplicaHover = {};
		view.SetColor(Color(20, 27, 17));
		view.FillFullScreenRect();
		if (room.hasStage)
		{
			const auto bgType = static_cast<BackgroundType>(room.stage.map);
			const auto theme = MapThemeManager::FromUint8(room.stage.mapTheme);
			const bool preview = room.phase == 'C' || room.phase == 'L';
			const int x = preview ? BOARD_WIDTH - BOARD_IMAGE_WIDTH_OFFSET : 0;
			auto* display = mApp->mGLInterface.get();
			auto drawStageBackdrop = [&](Graphics& target, int offsetX) {
				Graphics shifted(target);
				shifted.Translate(offsetX, 0);
				if (!MapThemeManager::DrawBackdrop(&shifted, bgType, theme))
				{
					if (auto* background = RelaySpectatorView::LoadSceneBackground(bgType))
						target.DrawImage(background, offsetX - BOARD_OFFSET, 0);
				}
			};
			if (display && display->HasPanoramicViewport() && g->mDestImage == display->GetScreenImage())
			{
				GLInterface::ScopedScreenClip clip(*display, nullptr);
				Graphics world(*g);
				world.mClipRect = display->GetLogicalViewport();
				drawStageBackdrop(world, display->GetPanoramicCameraX(x));
			}
			else
				drawStageBackdrop(view, x);
		}
	}
	const int watchedSeat = relay.SpectatorTarget();
	const auto watchedMemberIt = std::ranges::find(room.members, watchedSeat, &RelayClient::RoomMember::seat);
	const bool showObserverChoosing = room.observerSeat && room.phase == 'C' &&
		room.finish == RelayClient::FinishKind::None &&
		!introReadySetPlant && !introCutsceneOnly && watchedMemberIt != room.members.end();
	if (showObserverChoosing)
		SeedChooserScreen::DrawRelayObserverChoosingOverlay(g, *mApp, *watchedMemberIt, BOARD_WIDTH);
	using Status = RelayClient::SpectatorStatus;
	const auto status = relay.GetSpectatorStatus();
	if ((room.phase == 'P' || room.phase == 'R') && ((!snapshot && !hasV2View && !hasIntro) || status != Status::Watching))
	{
		if (snapshot || hasV2View || hasIntro)
		{
			view.SetColor(Color(0, 0, 0, 165));
			view.FillRect(0, BOARD_HEIGHT / 2 - 35, BOARD_WIDTH, 56);
		}
		const std::string message = FormatObserverStatusMessage(*mApp, status);
		PvzpDrawString(g, message, BOARD_WIDTH / 2, BOARD_HEIGHT / 2,
			FONT_DWARVENTODCRAFT18YELLOW, Color(255, 232, 164), DS_ALIGN_CENTER);
	}
	if (room.finish != RelayClient::FinishKind::None)
		Board::DrawRelayFinish(*mApp, g);
	if (!room.observerSeat)
	{
		const auto& hud = relay.CoopHud();
		const int targetSeat = relay.SpectatorTarget();
		const bool hover = mWidgetManager && mWidgetManager->mMouseIn && mApp->mActive && !mApp->HasVisibleDialog();
		const auto [pool, roof] = GetCoopGridTerrain(room, hud, relay.ActiveCoopStream(now).background);
		Board::CoopTeammateAt(*mApp, g, mMouseX, mMouseY, pool, roof, RelayQuickSunHud::IsArmed(this));

		// Bottom 2P independent gift card bank (native IMAGE_SEEDBANK + 2P local trophy tier + P2-only slots).
		const auto bank = (hasV2View || snapshot) ? CoopSpectatorGiftBank(*mApp, hud ? &*hud : nullptr)
			: Board::SpectatorGiftBankLayout{};
		if (hud && bank.pitch > 0 && IMAGE_SEEDBANK)
		{
			Graphics strip(*g);
			if (auto* display = mApp->mGLInterface.get(); display && display->HasPanoramicViewport() &&
				strip.mDestImage == display->GetScreenImage())
				strip.mClipRect = display->GetLogicalViewport();
			using L = Board::SpectatorGiftBankLayout;
			const int sunW = L::SunSlotWidth;
			const int cap = L::EndCapWidth;
			const int h = IMAGE_SEEDBANK->GetHeight();
			const int w = IMAGE_SEEDBANK->GetWidth();
			const uint8_t trophyTier = SeedTrophyFrameStyle::ResolveLocalSeedFrameTrophyTier(mApp);
			Image* bankImg = SeedTrophyFrameStyle::GetTrophyImage(IMAGE_SEEDBANK, trophyTier);
			strip.DrawImage(bankImg, bank.sun.mX, bank.sun.mY, Rect(0, 0, sunW, h));
			strip.DrawImage(bankImg, Rect(bank.cards.mX, bank.frame.mY, bank.cards.mWidth, h),
				Rect(sunW, 0, w - sunW - cap, h));
			strip.DrawImage(bankImg, bank.cards.mX + bank.cards.mWidth, bank.frame.mY,
				Rect(w - cap, 0, cap, h));
			if (trophyTier > 0)
				SeedTrophyFrameStyle::DrawSeedBankTrophyOverlay(&strip, bank.frame.mX, bank.frame.mY, bank.frame.mWidth, h, trophyTier, sunW);
			strip.SetColor(BattleHud::PlayerIdentityColor(2));
			strip.FillRect(bank.frame.mX + 2, bank.frame.mY, std::max(0, bank.frame.mWidth - 4), 2);
			BattleHud::DrawPlayerBadge(&strip, bank.sun.mX + 3, bank.sun.mY + 3, 2, true);
			const Color sunColor = (mOutOfMoneyCounter > 0 && mOutOfMoneyCounter % 20 < 10)
				? Color(255, 0, 0) : Color(0, 0, 0);
			PvzpDrawString(&strip, std::to_string(hud->p2Sun), bank.sunTextX, bank.sunTextY,
				FONT_CONTINUUMBOLD14, sunColor, DS_ALIGN_CENTER);

			const unsigned effectTick = static_cast<unsigned>(now / 10);
			for (int i = 0; i < bank.count; ++i)
			{
				const int slotIdx = L::OwnedSlotAt(i, static_cast<int>(hud->slots.size()), RelayCoop::Role::P2);
				if (slotIdx < 0 || static_cast<size_t>(slotIdx) >= hud->slots.size())
					continue;
				const auto& slot = hud->slots[static_cast<size_t>(slotIdx)];
				if (slot.seed >= NUM_SEEDS_IN_CHOOSER)
					continue;
				const Rect box = bank.SlotRect(i);
				Graphics card(strip);
				card.ClipRect(box);
				if (bank.pitch < CoopHudLayout::CardWidth)
					card.SetScale(static_cast<float>(bank.pitch) / CoopHudLayout::CardWidth, 1.0f, box.mX, box.mY);
				const auto seed = static_cast<SeedType>(slot.seed);
				const auto imitater = slot.imitater < NUM_SEEDS_IN_CHOOSER ? static_cast<SeedType>(slot.imitater) : SEED_NONE;
				const bool magazine = slot.maxCharges > 1;
				const float recharge = slot.cooldownTotalTicks
					? std::clamp(static_cast<float>(slot.cooldownTicks) / slot.cooldownTotalTicks, 0.0f, 1.0f) : 0.0f;
				const float shade = magazine && slot.charges > 0 ? 0.0f : recharge;
				const bool canGift = CanCoopP2GiftSlot(room, *hud, targetSeat, slotIdx);
				const int giftBase = CoopP2GiftBaseCost(*hud, slot);
				const int pocketTick = slotIdx == hud->bonusSlotIndex && !(slot.flags & 4)
					? static_cast<int>(effectTick % PocketSlotLightPeriodTicks) : -1;
				if (magazine)
					DrawMagazineCardBack(&card, box.mX, box.mY, seed, imitater, slot.charges, 0, 0);
				DrawSeedPacket(&card, static_cast<float>(box.mX), static_cast<float>(box.mY), seed, imitater,
					shade, canGift ? 255 : 128, true, false, RelayClient::PlantGiftFee, giftBase,
					magazine, false, false, pocketTick, !canGift);
				DrawRelaySeedPacketEffects(&card, box.mX, box.mY, effectTick,
					(slot.flags & 64) != 0, (slot.flags & 4) != 0, (slot.flags & 128) != 0);
				if (magazine)
					DrawMagazineDetails(&card, box.mX, box.mY, effectTick, slot.charges,
						static_cast<int>((1.0f - recharge) * 100), 0);
				if (slot.cooldownTicks && (!magazine || !slot.charges))
					DrawSeedCooldown(&card, box.mX, box.mY, (slot.cooldownTicks + 9) / 10);
				DrawSeedStarBadge(&card, box.mX, box.mY, (slot.flags >> 4) & 3, (slot.flags & 8) != 0);
				if ((slot.flags & 8) && IMAGE_LOCK)
					PvzpDrawImageScaledF(&card, IMAGE_LOCK, box.mX + 3, box.mY + 3,
						12.0f / IMAGE_LOCK->GetWidth(), 12.0f / IMAGE_LOCK->GetHeight());
			}
			if (_Font* hintFont = RelaySlateUi::HudFont(11))
			{
				RelaySlateUi::DrawTextClipped(&strip,
					mApp->GetString("RELAY_SPECTATOR_GIFT_CARD_HINT", "Tap a card to gift"),
					hintFont, Color(255, 235, 176),
					{bank.hint.mX, bank.hint.mY, bank.hint.mWidth, bank.hint.mHeight}, DS_ALIGN_CENTER, true);
			}
		}

		// Unified watching banner (y = 89..119), matching 1P layout below target SeedBank.
		const auto member = std::ranges::find(room.members, targetSeat, &RelayClient::RoomMember::seat);
		const std::string name = !relay.SpectatorDisplayName().empty()
			? std::string(relay.SpectatorDisplayName())
			: (member != room.members.end() && !member->name.empty()
				? member->name
				: mApp->GetString("RELAY_ROOM_DEFAULT_PLAYER", "Player"));
		const auto title = std::vformat(mApp->GetString("RELAY_SPECTATOR_WATCHING", "Watching {}"),
			std::make_format_args(name));
		const Rect bar = SpectateWatchingBarRect(*mApp);
		Graphics info(*g);
		info.SetColor(Color(44, 31, 22, 220));
		info.FillRect(bar);
		if (_Font* barFont = RelaySlateUi::HudFont(14))
		{
			RelaySlateUi::DrawTextClipped(&info, title, barFont, Color(255, 235, 176),
				{bar.mX + 5, bar.mY, bar.mWidth - 10, bar.mHeight}, DS_ALIGN_CENTER, true);
		}

		const auto drawStone = [&](const Rect& rect, const std::string& label, bool enabled) {
			Graphics btn(*g);
			btn.ClipRect(rect.mX, rect.mY, rect.mWidth, rect.mHeight);
			btn.SetColorizeImages(!enabled);
			btn.SetColor(Color(156, 156, 156));
			DrawStoneButton(&btn, rect.mX, rect.mY, rect.mWidth, rect.mHeight,
				false, enabled && hover && rect.Contains(mMouseX, mMouseY), label);
		};
		if (status == Status::Watching && relay.IsSpectateViewActive())
		{
			const int wait = (hud && hud->giftWaitSeconds) ? *hud->giftWaitSeconds : 0;
			drawStone(CoopSpectatorGiftButtonRect(*mApp),
				RelayClient::SunGiftLabel(*mApp, wait, mApp->GetString("RELAY_GIFT_TOUCH", "Gift")),
				CanCoopP2GiftSun(relay, hud ? &*hud : nullptr, targetSeat));
		}
		drawStone(Board::SpectatorReturnRect(),
			mApp->GetString("RELAY_SPECTATOR_RETURN", "Return"), true);
		if (!mNotice.empty() && now < mNoticeUntilMs)
		{
			const Rect noticeRect(BOARD_WIDTH / 2 - 160, 124, 320, 28);
			g->SetColor(Color(28, 16, 14, 210));
			g->FillRect(noticeRect);
			g->SetColor(Color(255, 164, 128));
			g->DrawRect(noticeRect.mX, noticeRect.mY, noticeRect.mWidth - 1, noticeRect.mHeight - 1);
			if (_Font* noticeFont = RelaySlateUi::HudFont(12))
				RelaySlateUi::DrawTextClipped(g, mNotice, noticeFont, Color(255, 224, 210),
					{noticeRect.mX, noticeRect.mY, noticeRect.mWidth, noticeRect.mHeight}, DS_ALIGN_CENTER, true);
		}
		return;
	}
	const auto overlay = ComputeObserverOverlay(*mApp);
	const bool activeObserverPhase = room.phase != 'W' && room.phase != 'X';
	if (activeObserverPhase)
	{
		const auto [pool, roof] = ObserverSceneTerrain(*mApp);
		Board::DrawObserverAvatars(*mApp, g, mMouseX, mMouseY, pool, roof);

		std::string name;
		if (!relay.SpectatorDisplayName().empty())
			name = std::string(relay.SpectatorDisplayName());
		else if (watchedMemberIt != room.members.end() && !watchedMemberIt->name.empty())
			name = watchedMemberIt->name;
		else if (watchedSeat > 0)
			name = mApp->GetString("RELAY_ROOM_DEFAULT_PLAYER", "Player");

		const bool showEnemyHexVote = relay.IsObserverEnemyHexVoteActive(
			watchedMemberIt != room.members.end() ? &*watchedMemberIt : nullptr, now);
		std::string detail;
		if (!name.empty() && (room.phase == 'P' || room.phase == 'C' || room.phase == 'R' || room.phase == 'L'))
		{
			detail = std::vformat(mApp->GetString("RELAY_SPECTATOR_WATCHING", "Watching {}"),
				std::make_format_args(name));
			if (room.phase == 'C')
			{
				if (showEnemyHexVote)
					detail += " · " + mApp->GetString("RELAY_ENEMY_HEX_VOTE", "Enemy Hex Vote");
				else if (watchedMemberIt != room.members.end() && watchedMemberIt->loadoutSlots > 0)
					detail += " · " + (watchedMemberIt->loadoutReady
						? mApp->GetString("RELAY_LOADOUT_WATCH_READY", "Ready")
						: mApp->GetString("RELAY_LOADOUT_WATCH_PICKING", "Choosing plants..."));
				else if (watchedMemberIt != room.members.end() && !watchedMemberIt->plantDraftCandidates.empty())
					detail += " · " + mApp->GetString("RELAY_DRAFT_PLANT_TITLE", "Choose a Plant Card");
				else if (introReadySetPlant || introCutsceneOnly)
					detail += " · " + mApp->GetString("RELAY_LOADOUT_WATCH_READY", "Ready");
				else if (!room.hasStage || room.stage.augmentRounds > 0 || room.stage.plantPicks > 0)
					detail += " · " + std::vformat(mApp->GetString("RELAY_AUGMENT_WATCH", "{}'s Augments"),
						std::make_format_args(name));
				else
					detail += " · " + mApp->GetString("RELAY_LOADOUT_WATCH_PICKING", "Choosing plants...");
			}
			else if (room.phase == 'L')
			{
				detail += " · " + mApp->GetString("RELAY_SPECTATOR_WAIT", "Connecting to teammate view...");
			}
			else if (ShouldAppendObserverLiveStatus(room.phase, status, snapshot != nullptr, hasV2View, hasIntro))
			{
				detail += " · " + FormatObserverStatusMessage(*mApp, status);
			}
		}
		if (!detail.empty())
		{
			const int activeLoadoutSlots = (showObserverChoosing && !showEnemyHexVote && watchedMemberIt != room.members.end())
				? watchedMemberIt->loadoutSlots : 0;
			_Font* font = RelaySlateUi::HudFont(15);
			const int measuredW = font ? font->StringWidth(detail) : static_cast<int>(detail.size()) * 9;
			const Rect bar = overlay.ComputeStatusBarRect(showObserverChoosing, activeLoadoutSlots, measuredW);
			if (font && font->StringWidth(detail) > bar.mWidth - 16)
			{
				if (_Font* mid = RelaySlateUi::HudFont(13); mid && mid->StringWidth(detail) <= bar.mWidth - 16)
					font = mid;
				else if (_Font* small = RelaySlateUi::HudFont(11); small)
					font = small;
			}
			Graphics info(*g);
			info.SetColor(Color(44, 31, 22, 220));
			info.FillRect(bar);
			if (font)
			{
				RelaySlateUi::DrawTextClipped(&info, detail, font, Color(255, 235, 176),
					{bar.mX + 8, bar.mY, std::max(0, bar.mWidth - 16), bar.mHeight}, DS_ALIGN_CENTER, true);
			}
		}
	}
	const bool canHoverLeave = mApp->mActive && mWidgetManager && mWidgetManager->mMouseIn && !mApp->HasVisibleDialog();
	DrawStoneButton(g, overlay.leaveRect.mX, overlay.leaveRect.mY, overlay.leaveRect.mWidth, overlay.leaveRect.mHeight,
		false, canHoverLeave && overlay.leaveRect.Contains(mMouseX, mMouseY),
		mApp->GetString("RELAY_MATCH_ROOM_LEAVE", "Leave Room"));
}

bool CoopStageWidget::CanHoverCollectCoinAt(int x, int y) const
{
	if (!mApp || !mApp->mRelay || !mApp->mClientSettings.mSwipeCollectCoins || mApp->IsLeavingRelayRoom())
		return false;
	const auto& relay = *mApp->mRelay;
	const auto& room = relay.GetRoom();
	if (room.observerSeat || relay.SpectatorTarget())
		return false;
	const auto phase = relay.CoopPhase();
	const bool activePlay = phase == RelayCoop::Phase::Playing && room.finish == RelayClient::FinishKind::None;
	const bool stageClear = phase == RelayCoop::Phase::Settling && room.finish == RelayClient::FinishKind::StageClear;
	if (!activePlay && !stageClear)
		return false;
	if (relay.CoopPause().paused || mApp->HasVisibleDialog() ||
		mTrackDrag >= 0 || mAimingCannonId != 0 || mSpectatorGiftSlot >= 0)
		return false;

	// Local visible HUD rects always present during active play and StageClear.
	if (CoopHudView::MenuRect(*mApp).Contains(x, y))
		return false;
	if (mMenuOpen && (CoopMenuEntry(*mApp, 0).Contains(x, y) || CoopMenuEntry(*mApp, 1).Contains(x, y)))
		return false;
	const auto& hud = relay.CoopHud();
	if (hud)
	{
		const auto layout = CoopHudView::GetLayout(*mApp, static_cast<int>(hud->slots.size()), hud->superGloveOwned);
		const int bankH = IMAGE_SEEDBANK ? IMAGE_SEEDBANK->GetHeight() : 87;
		if (Rect(layout.BankX(0), 0, layout.BankWidth(0), bankH).Contains(x, y) ||
			Rect(layout.BankX(1), 0, layout.BankWidth(1), bankH).Contains(x, y) ||
			CoopHudView::ToolRect(layout, 0).Contains(x, y) ||
			CoopHudView::ToolRect(layout, 1).Contains(x, y) ||
			(layout.glove && CoopHudView::GloveRect(layout).Contains(x, y)) ||
			CoopHudView::HitTestP2Slot(layout, *hud, x, y) >= 0)
			return false;
	}

	// StageClear tomb is 100% click-through; battle overlays below are not active.
	if (stageClear)
		return true;

	if (PlantStatusView::IsPointInCoopDetailPanel(const_cast<CoopStageWidget*>(this), x, y))
		return false;
	if (PlantStatusView::IsPointInCoopFloatingCard(const_cast<CoopStageWidget*>(this), x, y))
		return false;
	const auto* team = CoopTeamMember(room);
	if (mRelayAugmentPage >= 0 && !mMenuOpen)
	{
		const uint64_t mid = team ? team->id : 0;
		if (RelayHexOverviewUi::ContainsPoint(*mApp, nullptr, x, y, mid))
			return false;
	}
	if (Chat::Captured() || Chat::Hit(*mApp, x, y))
		return false;
	if (CoopKickVoteContains(*mApp, relay, x, y))
		return false;
	if (LawnWeatherHud::ContainsPoint(this, x, y))
		return false;
	if (mRelayAugmentPage < 0 && team && Board::RelayAugmentsContains(*mApp, -1, x, y, team->id))
		return false;
	const auto [pool, roof] = GetCoopGridTerrain(room, hud, relay.ActiveCoopStream(SDL_GetTicks()).background);
	if (Board::CoopTeammateAt(*mApp, nullptr, x, y, pool, roof) != 0)
		return false;
	return true;
}

void CoopStageWidget::TrySwipeCollectCoin(int x, int y)
{
	if (!CanHoverCollectCoinAt(x, y))
		return;
	auto& relay = *mApp->mRelay;
	const uint64_t now = SDL_GetTicks();
	const auto active = relay.ActiveCoopStream(now);
	if (!active.freshBattle)
		return;

	const auto& hotspots = active.hotspots;
	const uint32_t activeSeq = active.frameSeq;
	const RelayCoopFrame::HotspotEntry* best = nullptr;
	int64_t bestDistSq = INT64_MAX;
	for (const auto& h : hotspots)
	{
		if (static_cast<RelayCoop::InputAction>(h.action) != RelayCoop::InputAction::PickUp)
			continue;
		const int64_t limit = static_cast<int64_t>(h.radius) + 10;
		const int64_t dx = static_cast<int64_t>(x) - h.x;
		const int64_t dy = static_cast<int64_t>(y) - h.y;
		const int64_t d2 = dx * dx + dy * dy;
		if (d2 <= limit * limit && d2 < bestDistSq)
		{
			bestDistSq = d2;
			best = &h;
		}
	}
	if (!best)
		return;

	if (!mSwipeLimiter.TryAcquire(best->stableId, now))
		return;

	std::string payload(1, static_cast<char>(RelayCoop::InputAction::PickUp));
	RelayCoop::AppendLE(payload, static_cast<uint32_t>(best->stableId));
	RelayCoop::AppendLE(payload, activeSeq);
	RelayCoop::AppendLE(payload, static_cast<uint16_t>(std::clamp(x, 0, BOARD_WIDTH)));
	RelayCoop::AppendLE(payload, static_cast<uint16_t>(std::clamp(y, 0, BOARD_HEIGHT)));
	relay.SendCoopInput(payload);
}

void CoopStageWidget::MouseMove(int x, int y)
{
	mMouseX = x;
	mMouseY = y;
	if (PlantStatusView::IsCoopDetailPanelOpen(this))
	{
		PlantStatusView::HandleCoopDetailMouseMove(this, x, y);
#ifndef __ANDROID__
		TrySwipeCollectCoin(x, y);
#endif
		return;
	}
	PlantStatusView::HandleCoopMouseMove(this, x, y, mWidgetManager && mWidgetManager->mMouseIn && mApp && mApp->mActive);
	LawnWeatherHud::HandleMouseMove(this, x, y,
		mWidgetManager && mWidgetManager->mMouseIn && mApp && mApp->mActive && !mWidgetManager->mDownButtons);
	if (mSpectatorGiftSlot >= 0 &&
		(std::abs(x - mSpectatorGiftX) >= 6 || std::abs(y - mSpectatorGiftY) >= 6))
		mSpectatorGiftDragged = true;
	if (!mApp || !mApp->mRelay)
		return;
	if (mApp->mRelay->GetRoom().observerSeat)
	{
		if (mWidgetManager && mWidgetManager->mOverWidget == this)
			mApp->SetCursor(LawnWeatherHud::IsBadgeHovered(this, x, y) ? CURSOR_HAND : CURSOR_POINTER);
		return;
	}
	if (RelayQuickSunHud::IsArmed(this))
	{
		if (mWidgetManager && mWidgetManager->mOverWidget == this)
		{
			const auto& relay = *mApp->mRelay;
			const auto& hud = relay.CoopHud();
			const auto [pool, roof] = GetCoopGridTerrain(relay.GetRoom(), hud, relay.ActiveCoopStream(SDL_GetTicks()).background);
			bool online = false;
			const int seat = Board::HitCoopTeammateAvatar(*mApp, x, y, pool, roof, &online);
			const bool validTarget = seat > 0 && online &&
				RelayQuickSunHud::IsValidCoopTarget(relay, hud ? &*hud : nullptr, seat);
			mApp->SetCursor(validTarget ? CURSOR_HAND : CURSOR_POINTER);
		}
		return;
	}
	if (const int targetSeat = mApp->mRelay->SpectatorTarget())
	{
		if (mWidgetManager && mWidgetManager->mOverWidget == this)
		{
			const auto& relay = *mApp->mRelay;
			const auto& hud = relay.CoopHud();
			const auto bank = hud ? CoopSpectatorGiftBank(*mApp, &*hud) : Board::SpectatorGiftBankLayout{};
			const bool canQuickSun = bank.pitch > 0 && bank.sun.Contains(x, y) &&
				RelayQuickSunHud::CanArmCoop(*mApp, relay, hud ? &*hud : nullptr, false) == RelayQuickSunHud::ArmResult::Armed;
			bool hand = mSpectatorGiftSlot >= 0 || canQuickSun || LawnWeatherHud::IsBadgeHovered(this, x, y) ||
				Board::SpectatorReturnRect().Contains(x, y) ||
				(CanCoopP2GiftSun(relay, hud ? &*hud : nullptr, targetSeat) &&
					CoopSpectatorGiftButtonRect(*mApp).Contains(x, y));
			if (!hand && hud)
			{
				const int disp = bank.HitSlot(x, y);
				const int slotIdx = Board::SpectatorGiftBankLayout::OwnedSlotAt(
					disp, static_cast<int>(hud->slots.size()), RelayCoop::Role::P2);
				if (slotIdx >= 0 && CanCoopP2GiftSlot(relay.GetRoom(), *hud, targetSeat, slotIdx))
					hand = true;
			}
			mApp->SetCursor(hand ? CURSOR_HAND : CURSOR_POINTER);
		}
		return;
	}
	if (mRelayAugmentPage >= 0 && !mMenuOpen && mApp && mApp->mRelay &&
		mApp->mRelay->GetRoom().finish == RelayClient::FinishKind::None)
	{
		if (Chat::Captured() || Chat::Hit(*mApp, x, y))
		{
			mApp->SetCursor(CURSOR_POINTER);
			return;
		}
		const auto* team = CoopTeamMember(mApp->mRelay->GetRoom());
		const uint64_t mid = mApp->mRelay->SpectatorTarget() ? 0 : (team ? team->id : 0);
		const bool hand = RelayHexOverviewUi::HandleMouseMove(*mApp, nullptr, x, y, mid);
		mApp->SetCursor(hand ? CURSOR_HAND : CURSOR_POINTER);
#ifndef __ANDROID__
		TrySwipeCollectCoin(x, y);
#endif
		return;
	}
#ifndef __ANDROID__
	TrySwipeCollectCoin(x, y);
#endif
	const auto phase = mApp->mRelay->CoopPhase().value_or(RelayCoop::Phase::Loading);
	const auto& room = mApp->mRelay->GetRoom();
	const auto& ownHud = mApp->mRelay->CoopHud();
	if (mWidgetManager && mWidgetManager->mOverWidget == this && ownHud &&
		!DrawButterCursor(phase) &&
		RelayQuickSunHud::CoopOwnTopSunRect(*mApp, *ownHud).Contains(x, y) &&
		RelayQuickSunHud::CanArmCoop(*mApp, *mApp->mRelay, &*ownHud, HasFreshBattleFrame()) == RelayQuickSunHud::ArmResult::Armed)
		mApp->SetCursor(CURSOR_HAND);
	const auto [hasPool, hasRoof] = GetCoopGridTerrain(room, ownHud, mApp->mRelay->ActiveCoopStream(SDL_GetTicks()).background);
	uint8_t col = 255, row = 255;
	const bool playing = phase == RelayCoop::Phase::Playing && !mApp->mRelay->SpectatorTarget() &&
		HasFreshBattleFrame() && mTrackDrag < 0 && !mMenuOpen && mRelayAugmentPage < 0;
	const bool onBoard = playing &&
		x >= 0 && x < BOARD_WIDTH && y >= 0 && y < BOARD_HEIGHT && mWidgetManager && mWidgetManager->mMouseIn;
	mCursor.x = onBoard ? static_cast<uint16_t>(x) : 0xffff;
	mCursor.y = onBoard ? static_cast<uint16_t>(y) : 0xffff;
	if (playing && ScreenToGrid(x, y, hasPool, hasRoof, col, row))
	{
		mCursor.col = col;
		mCursor.row = row;
	}
	else
	{
		mCursor.col = 255;
		mCursor.row = 255;
	}
	mApp->mRelay->SetCoopCursor(mCursor);
}

void CoopStageWidget::MouseWheel(int theDelta)
{
	if (PlantStatusView::IsCoopDetailPanelOpen(this))
	{
		PlantStatusView::HandleCoopDetailMouseWheel(this, theDelta);
		return;
	}
	if (mRelayAugmentPage >= 0 && !mMenuOpen && mApp && mApp->mRelay &&
		mApp->mRelay->GetRoom().finish == RelayClient::FinishKind::None)
	{
		if (Chat::IsOpen() || Chat::Captured() || Chat::Hit(*mApp, mMouseX, mMouseY))
		{
			Widget::MouseWheel(theDelta);
			return;
		}
		const auto* team = CoopTeamMember(mApp->mRelay->GetRoom());
		const uint64_t mid = mApp->mRelay->SpectatorTarget() ? 0 : (team ? team->id : 0);
		RelayHexOverviewUi::HandleMouseWheel(*mApp, nullptr, mMouseX, mMouseY, theDelta, mid);
		MarkDirty();
		return;
	}
	Widget::MouseWheel(theDelta);
}

void CoopStageWidget::MouseDrag(int x, int y)
{
	if (Chat::Captured()) return;
	if (PlantStatusView::IsCoopDetailPanelOpen(this))
	{
		mMouseX = x;
		mMouseY = y;
		PlantStatusView::HandleCoopDetailMouseDrag(this, x, y);
		if (!PlantStatusView::IsCoopDetailDragging(this))
			TrySwipeCollectCoin(x, y);
		return;
	}
	if (PlantStatusView::IsPointInCoopFloatingCard(this, x, y))
		return;
	if (mRelayAugmentPage >= 0 && !mMenuOpen && mApp && mApp->mRelay &&
		mApp->mRelay->GetRoom().finish == RelayClient::FinishKind::None)
	{
		mMouseX = x;
		mMouseY = y;
		const auto* team = CoopTeamMember(mApp->mRelay->GetRoom());
		const uint64_t mid = mApp->mRelay->SpectatorTarget() ? 0 : (team ? team->id : 0);
		RelayHexOverviewUi::HandleMouseDrag(*mApp, nullptr, x, y, mid);
		if (!RelayHexOverviewUi::IsDragging())
			TrySwipeCollectCoin(x, y);
		return;
	}
	MouseMove(x, y);
	TrySwipeCollectCoin(x, y);
}

void CoopStageWidget::MouseDown(int x, int y, int theBtnNum, int theClickCount)
{
	if (mApp && PlantStatusView::IsCoopDetailPanelOpen(this))
	{
		RelayQuickSunHud::Clear(this);
		mMouseX = x;
		mMouseY = y;
		PlantStatusView::HandleCoopDetailMouseDown(this, *mApp, x, y, theBtnNum == 1 ? -1 : theClickCount);
		return;
	}
	if (mApp && mApp->mRelay && PlantStatusView::IsCoopFloatingCardOpen(this))
	{
		auto& relay = *mApp->mRelay;
		const bool spectating = relay.HasSyncV2SpectatorView();
		const auto scene = spectating ? relay.SyncV2SpectatorScene() : relay.ActiveCoopStream(SDL_GetTicks()).background;
		const bool pool = scene == BACKGROUND_3_POOL || scene == BACKGROUND_4_FOG;
		const bool roof = scene == BACKGROUND_5_ROOF || scene == BACKGROUND_6_BOSS;
		const auto& rawEntries = spectating ? relay.SyncV2SpectatorPlantStatuses() : relay.SyncV2CoopPlantStatuses();
		const auto entries = FilterCoopVisiblePlantEntries(relay, spectating, mApp->Is3DAccelerated(), rawEntries);
		const uint64_t source = spectating ? relay.SpectatorDisplayMember() : relay.GetRoom().match;
		const bool overHud = !CanInspectReplica(x, y);
		const auto activeView = relay.ActiveCoopStream(SDL_GetTicks());
		const auto* hit = !spectating && !overHud && activeView.freshBattle
			? BestLawnHotspot(activeView.hotspots, x, y, false) : nullptr;
		const bool pickup = hit && hit->action == static_cast<uint8_t>(RelayCoop::InputAction::PickUp);
		if (PlantStatusView::HandleCoopCardClick(this, *mApp, entries, x, y, theBtnNum == 1 ? -1 : theClickCount,
			overHud, pickup, pool, roof, source, spectating))
		{
			RelayQuickSunHud::Clear(this);
			return;
		}
	}
	if (Chat::Captured() || (mApp && !mMenuOpen && Chat::Hit(*mApp, x, y)))
	{
		RelayQuickSunHud::Clear(this);
		return;
	}
	Widget::MouseDown(x, y, theBtnNum, theClickCount);
	if (!mApp || !mApp->mRelay)
		return;
	auto& relay = *mApp->mRelay;
	MouseMove(x, y);
	if (CoopKickVoteContains(*mApp, relay, x, y))
	{
		RelayQuickSunHud::Clear(this);
		return;
	}
	if (mWeatherBadgeVisible && theBtnNum == 0 && Weather::Click(*mApp, x, y))
	{
		RelayQuickSunHud::Clear(this);
		return;
	}
	if (LawnWeatherHud::HandleMouseDown(this, *mApp, x, y, (theBtnNum == 0 && theClickCount > 0) ? 1 : -1) ==
		LawnWeatherHud::ClickResult::Consumed)
	{
		RelayQuickSunHud::Clear(this);
		return;
	}
	const auto finish = relay.GetRoom().finish;
	if (!mApp->mResultClock.acknowledged &&
		(finish == RelayClient::FinishKind::Victory || finish == RelayClient::FinishKind::Defeat) &&
		theClickCount > 0 && RelayTombUi::ConfirmButton().Contains(x,y))
	{
		RelayQuickSunHud::Clear(this);
		mApp->PlaySample(SOUND_GRAVEBUTTON);
		mApp->RequestReturnToRelayWaitingRoomFromFinish();
		return;
	}
	if (const auto& room = relay.GetRoom(); room.observerSeat)
	{
		RelayQuickSunHud::Clear(this);
		if (theBtnNum != 1 && theBtnNum >= 0)
		{
			const auto overlay = ComputeObserverOverlay(*mApp);
			if (overlay.leaveRect.Contains(x, y))
			{
				mApp->DoConfirmBackToMain();
			}
			else if (room.phase != 'W' && room.phase != 'X')
			{
				const auto [pool, roof] = ObserverSceneTerrain(*mApp);
				if (const int seat = Board::HitObserverAvatar(*mApp, x, y, pool, roof))
				{
					const auto action = RelayQuickSunHud::ResolveAvatarClickAction(
						true, 0, relay.SpectatorTarget(), seat);
					if (action == RelayQuickSunHud::AvatarClickAction::WatchSeat)
						relay.WatchTeammate(seat, *mApp);
				}
				else if (relay.HasSyncV2SpectatorView())
				{
					const auto entries = FilterCoopVisiblePlantEntries(relay, true, mApp->Is3DAccelerated(), relay.SyncV2SpectatorPlantStatuses());
					const uint64_t source = relay.SpectatorDisplayMember();
					const bool can = CanInspectReplica(x, y);
					if (!PlantStatusView::HandleCoopBadgeClick(this, *mApp, entries, x, y, can, pool, roof, source, true))
						PlantStatusView::HandleCoopLawnTap(this, *mApp, entries, x, y, can, pool, roof, source, true);
				}
			}
		}
		return;
	}
	const auto phase = relay.CoopPhase().value_or(RelayCoop::Phase::Loading);

	if (RelayQuickSunHud::IsArmed(this))
	{
		const auto& hud = relay.CoopHud();
		const auto [pool, roof] = GetCoopGridTerrain(relay.GetRoom(), hud, relay.ActiveCoopStream(SDL_GetTicks()).background);
		RelayQuickSunHud::Clear(this);
		if (theBtnNum == 0 && theClickCount > 0)
		{
			bool targetOnline = false;
			const int seat = Board::HitCoopTeammateAvatar(*mApp, x, y, pool, roof, &targetOnline);
			if (seat > 0 && targetOnline && RelayQuickSunHud::IsValidCoopTarget(relay, hud ? &*hud : nullptr, seat))
			{
				std::string payload{static_cast<char>(RelayCoop::InputAction::GiftSun),
					static_cast<char>(static_cast<uint8_t>(seat))};
				if (relay.SendCoopInput(payload))
					mApp->PlaySample(Sexy::SOUND_TAP);
				else
					mApp->PlaySample(Sexy::SOUND_BUZZER);
				MouseMove(x, y);
				return;
			}
		}
		mApp->PlayFoley(FoleyType::FOLEY_DROP);
		MouseMove(x, y);
		return;
	}

	if (phase == RelayCoop::Phase::Playing && (relay.GetRoom().phase == 'P' || relay.IsInScorePrep()) &&
		relay.GetRoom().finish == RelayClient::FinishKind::None && !mMenuOpen && mRelayAugmentPage < 0)
	{
		const bool back = theBtnNum == 1 || theBtnNum < 0;
		const auto& hud = relay.CoopHud();
		const auto [pool, roof] = GetCoopGridTerrain(relay.GetRoom(), hud, relay.ActiveCoopStream(SDL_GetTicks()).background);
		bool targetOnline = false;
		const int seat = Board::HitCoopTeammateAvatar(*mApp, x, y, pool, roof, &targetOnline);
		if (!back && seat)
		{
			const auto action = RelayQuickSunHud::ResolveAvatarClickAction(
				false, relay.GetRoom().self, relay.SpectatorTarget(), seat);
			if (action == RelayQuickSunHud::AvatarClickAction::ReturnHome)
			{
				CancelTrackDrag();
				ClearSelection();
				ClearSpectatorGiftState();
				relay.ExitSpectate(*mApp);
				mMatchCache.Clear();
				mPendingGhosts.clear();
				MouseMove(x, y);
				return;
			}
			if (action == RelayQuickSunHud::AvatarClickAction::WatchSeat && targetOnline)
			{
				CancelTrackDrag();
				ClearSelection();
				ClearSpectatorGiftState();
				relay.WatchTeammate(seat, *mApp);
				mMatchCache.Clear();
				mPendingGhosts.clear();
				MouseMove(x, y);
				return;
			}
		}
		if (const int targetSeat = relay.SpectatorTarget())
		{
			if (back || Board::SpectatorReturnRect().Contains(x, y))
			{
				ClearSpectatorGiftState();
				relay.ExitSpectate(*mApp);
				return;
			}
			if (theClickCount > 0 && relay.GetSpectatorStatus() == RelayClient::SpectatorStatus::Watching &&
				relay.IsSpectateViewActive() && CoopSpectatorGiftButtonRect(*mApp).Contains(x, y))
			{
				if (CanCoopP2GiftSun(relay, hud ? &*hud : nullptr, targetSeat))
				{
					std::string payload{static_cast<char>(RelayCoop::InputAction::GiftSun),
						static_cast<char>(static_cast<uint8_t>(targetSeat))};
					if (!relay.SendCoopInput(payload))
						mApp->PlaySample(Sexy::SOUND_BUZZER);
				}
				else
				{
					mApp->PlaySample(Sexy::SOUND_BUZZER);
					if (hud && hud->p2Sun < RelayClient::SunGiftCost)
					{
						mOutOfMoneyCounter = 70;
						ShowNotice(mApp->GetString("RELAY_ROOM_COOP_ERR_SUN", "Not enough sun."));
					}
				}
				return;
			}
			if (theClickCount > 0 && hud)
			{
				const auto bank = CoopSpectatorGiftBank(*mApp, &*hud);
				if (bank.pitch > 0 && bank.sun.Contains(x, y))
				{
					std::string notice;
					const auto res = RelayQuickSunHud::TryArmCoop(this, *mApp, relay, &*hud, bank.sun, true,
						false, mOutOfMoneyCounter, &notice);
					if (res == RelayQuickSunHud::ArmResult::Armed)
						ClearSpectatorGiftState();
					else if (!notice.empty())
						ShowNotice(notice);
					MouseMove(x, y);
					return;
				}
				if (bank.frame.Contains(x, y))
				{
					const int disp = bank.HitSlot(x, y);
					const int slotIdx = Board::SpectatorGiftBankLayout::OwnedSlotAt(
						disp, static_cast<int>(hud->slots.size()), RelayCoop::Role::P2);
					if (slotIdx >= 0 && static_cast<size_t>(slotIdx) < hud->slots.size())
					{
						if (CanCoopP2GiftSlot(relay.GetRoom(), *hud, targetSeat, slotIdx))
						{
							mSpectatorGiftSlot = slotIdx;
							mSpectatorGiftQuote = P2GiftQuote(*hud, hud->slots[slotIdx]);
							mSpectatorGiftView = targetSeat;
							mSpectatorGiftX = x;
							mSpectatorGiftY = y;
							mSpectatorGiftDragged = false;
						}
						else
						{
							const auto& slot = hud->slots[static_cast<size_t>(slotIdx)];
							if (hud->p2Sun < CoopP2GiftBaseCost(*hud, slot) + RelayClient::PlantGiftFee)
								mOutOfMoneyCounter = 70;
							mApp->PlaySample(Sexy::SOUND_BUZZER);
						}
					}
					return;
				}
			}
			if (theClickCount > 0 && relay.HasSyncV2SpectatorView())
			{
				const auto scene = relay.SyncV2SpectatorScene();
				const bool sPool = scene == BACKGROUND_3_POOL || scene == BACKGROUND_4_FOG;
				const bool sRoof = scene == BACKGROUND_5_ROOF || scene == BACKGROUND_6_BOSS;
				const auto entries = FilterCoopVisiblePlantEntries(relay, true, mApp->Is3DAccelerated(), relay.SyncV2SpectatorPlantStatuses());
				const uint64_t source = relay.SpectatorDisplayMember();
				const bool can = CanInspectReplica(x, y);
				if (!PlantStatusView::HandleCoopBadgeClick(this, *mApp, entries, x, y, can, sPool, sRoof, source, true))
					PlantStatusView::HandleCoopLawnTap(this, *mApp, entries, x, y, can, sPool, sRoof, source, true);
			}
			return;
		}
	}
	if (relay.SpectatorTarget())
		return;
	const auto* team = CoopTeamMember(relay.GetRoom());
	if (mRelayAugmentPage >= 0)
	{
		if (!mMenuOpen && team && relay.GetRoom().finish == RelayClient::FinishKind::None &&
			phase != RelayCoop::Phase::Draft && !ShowEnemyHexVote(phase))
		{
			if (theBtnNum == 1 || theBtnNum < 0)
				return;
			Board::HandleRelayAugmentClick(*mApp, mRelayAugmentPage, x, y, theClickCount, team->id);
			return;
		}
		mRelayAugmentPage = -1;
		RelayHexOverviewUi::CloseCleanup();
	}
	if (theBtnNum == 1 || theBtnNum < 0)
	{
		CancelTrackDrag();
		ClearSelection();
		mPlantStatus.selected = 0;
		mPlantStatus.selectedCol = -1;
		mPlantStatus.selectedRow = -1;
		return;
	}
	if (CoopHudView::MenuRect(*mApp).Contains(x, y))
	{
		RelayQuickSunHud::Clear(this);
		ClearSelection();
		mMenuOpen = !mMenuOpen;
		if (mRelayAugmentPage >= 0)
		{
			mRelayAugmentPage = -1;
			RelayHexOverviewUi::CloseCleanup();
		}
		return;
	}
	if (mMenuOpen)
	{
		RelayQuickSunHud::Clear(this);
		mMenuOpen = false;
		if (CoopMenuEntry(*mApp, 1).Contains(x, y))
			mApp->DoConfirmBackToMain();
		else if (phase == RelayCoop::Phase::Playing && CoopMenuEntry(*mApp, 0).Contains(x, y))
			relay.RequestCoopPause(!relay.CoopPause().paused);
		return;
	}
	if (team && relay.GetRoom().finish == RelayClient::FinishKind::None &&
		phase != RelayCoop::Phase::Draft && !ShowEnemyHexVote(phase) &&
		Board::HandleRelayAugmentClick(*mApp, mRelayAugmentPage, x, y, theClickCount, team->id))
	{
		RelayQuickSunHud::Clear(this);
		if (mRelayAugmentPage >= 0)
			ClearSelection();
		return;
	}

	const auto& hud = relay.CoopHud();
	const auto now = SDL_GetTicks();
	const auto active = relay.ActiveCoopStream(now);
	const bool introCoversSetup = IsSetupPhase(phase) && active.curr && active.curr->intro &&
		(!active.curr->intro->chooserVisible || active.curr->readySetPlant) &&
		now - active.curr->receivedAtMs < 1000;
	if (introCoversSetup || ShowTransmutation(now, phase))
		return;
	if (ShowEnemyHexVote(phase))
	{
		const int card = RelayTombUi::VoteCard(BOARD_WIDTH, 0).Contains(x,y) ? 0 :
			RelayTombUi::VoteCard(BOARD_WIDTH, 1).Contains(x,y) ? 1 : -1;
		if (card >= 0 && relay.CastEnemyHexVote(card) >= 0)
			mApp->PlaySample(SOUND_TAP);
		return;
	}
	if (!hud)
		return;

	const auto layout = CoopHudView::GetLayout(*mApp, static_cast<int>(hud->slots.size()), hud->superGloveOwned);
	const auto sendClick = [&](std::string_view payload) {
		bool limited = false;
		if (relay.SendCoopInput(payload, &limited))
			return true;
		if (!limited)
			ShowNotice(mApp->GetString("RELAY_ROOM_COOP_CONNECTING", "Connecting to your co-op partner..."));
		return false;
	};
	const auto sendSetup = [&](std::string_view payload) {
		if (!sendClick(payload))
			return false;
		mApp->PlaySample(SOUND_TAP);
		return true;
	};
	if (phase == RelayCoop::Phase::Draft)
	{
		using RelayCoop::InputAction;
		if (mRefreshSequence)
			return;
		if (hud->refreshCosts && hud->voteRemainingMs)
		{
			const bool isPlant = !hud->plantOptions.empty();
			const int count = static_cast<int>(isPlant ? hud->plantOptions.size() : hud->voteOptions.size());
			const int opt = DraftRefreshOption(isPlant, count, x, y);
			if (opt >= 0)
			{
				const uint16_t cost = (*hud->refreshCosts)[opt];
				if (!cost || mApp->GetCoinBalance() < cost)
					return;
				auto* profile = mApp->CoopPaymentProfile();
				const auto& room = relay.GetRoom();
				const auto sequence = relay.CoopNextCmdSequence();
				if (profile && profile->PendingCoopRefresh(room.id))
					return;
				if (!profile || !profile->BeginCoopRefresh(room.id, room.match, sequence, cost))
				{
					ShowNotice(mApp->GetString("RELAY_OPENING_REFRESH_SAVE_FAILED", "Could not save the coin balance."));
					return;
				}
				mRefreshSequence = sequence;
				std::string payload(1, static_cast<char>(InputAction::RefreshOpeningOption));
				RelayCoop::AppendLE(payload, hud->voteRevision);
				payload.push_back(static_cast<char>(opt));
				RelayCoop::AppendLE(payload, cost);
				if (!sendSetup(payload))
				{
					profile->FinishCoopRefresh(room.id, room.match, sequence, false);
					mRefreshSequence = 0;
				}
				return;
			}
		}
		if (!hud->voteOptions.empty())
		{
			const int opt = CoopHudView::HitTestPerkVoteOption(*hud, x, y);
			if (opt >= 0 && hud->voteRemainingMs > 0)
			{
				std::string payload(1, static_cast<char>(InputAction::VotePerk));
				RelayCoop::AppendLE(payload, hud->voteRevision);
				payload.push_back(static_cast<char>(opt));
				sendSetup(payload);
			}
		}
		else if (!hud->plantOptions.empty() && hud->voteRemainingMs > 0)
		{
			const int opt = CoopHudView::HitTestPlantDraftOption(static_cast<int>(hud->plantOptions.size()), x, y);
			if (opt >= 0)
			{
				std::string payload(1, static_cast<char>(InputAction::ChooseOpeningPlant));
				RelayCoop::AppendLE(payload, hud->voteRevision);
				payload.push_back(static_cast<char>(opt));
				sendSetup(payload);
			}
		}
		return;
	}

	if (phase == RelayCoop::Phase::Choosing && hud->loadoutRevision)
	{
		using RelayCoop::InputAction;
		const auto send = [&](InputAction action, uint8_t seed, uint8_t imitater = 255) {
			std::string payload(1, static_cast<char>(action));
			RelayCoop::AppendLE(payload, hud->loadoutRevision);
			payload.push_back(static_cast<char>(seed));
			if (action == InputAction::ChooseCard)
				payload.push_back(static_cast<char>(imitater));
			return sendSetup(payload);
		};
		if (CoopHudView::ChoosingReadyRect(layout).Contains(x, y))
		{
			send(InputAction::Ready, (hud->readyMask & 2) ? 0 : 1);
			return;
		}
		if (const auto* slot = CoopHudView::HitTestChoosingP2Bank(layout, *hud, x, y))
		{
			send(InputAction::RemoveCard, slot->seed);
			return;
		}
		if (SeedChooserScreen::PageButton(layout.coopX).Contains(x, y) &&
			ExtensionPlants::InPool(hud->seedPool))
		{
			mExtensionPage = !mExtensionPage;
			return;
		}
		const int idx = CoopHudView::HitTestChoosingSeed(layout, *hud, x, y, mExtensionPage);
		if (idx >= 0)
		{
			const uint8_t seed = hud->seedPool[static_cast<size_t>(idx)];
			const auto* chosen = CoopHudView::ChoosingSlotForSeed(*hud, seed);
			if (chosen && chosen->owner == RelayCoop::Role::P2 && !(chosen->flags & 8))
			{
				send(InputAction::RemoveCard, chosen->seed);
			}
			else if (seed == SEED_IMITATER)
			{
				if (!chosen && CoopHudView::CanChooseImitater(*hud) && !mApp->GetDialog(Dialogs::DIALOG_IMITATER))
				{
					mApp->PlaySample(Sexy::SOUND_TAP);
					auto* aDialog = new ImitaterDialog(true, mExtensionPage);
					mApp->AddDialog(aDialog->mId, aDialog);
					mApp->CenterDialog(aDialog, aDialog->mWidth, aDialog->mHeight);
					mApp->mWidgetManager->SetFocus(aDialog);
				}
				else if (!mApp->GetDialog(Dialogs::DIALOG_IMITATER))
				{
					const bool p2Ready = (hud->readyMask & 2) != 0;
					const bool alreadyTaken = chosen != nullptr || CoopHudView::ChoosingSlotForSeed(*hud, SEED_IMITATER) != nullptr;
					const bool inPool = std::ranges::find(hud->seedPool, SEED_IMITATER) != hud->seedPool.end();
					const bool hasFreeSlot = std::ranges::any_of(hud->slots, [](const auto& slot) {
						return slot.owner == RelayCoop::Role::P2 && slot.seed == 255;
					});
					SDL_Log("Relay Co-op 2P Imitater click blocked: p2Ready=%d alreadyTaken=%d inPool=%d hasFreeSlot=%d loadoutRev=%u",
						p2Ready ? 1 : 0, alreadyTaken ? 1 : 0, inPool ? 1 : 0, hasFreeSlot ? 1 : 0, hud->loadoutRevision);
					mApp->PlaySample(Sexy::SOUND_BUZZER);
					if (alreadyTaken)
						ShowNotice(mApp->GetString("RELAY_ROOM_COOP_ERR_TAKEN", "Card already chosen."));
					else if (p2Ready)
						ShowNotice(mApp->GetString("RELAY_ROOM_COOP_ERR_REJECTED", "Action rejected."));
					else
						ShowNotice(mApp->GetString("RELAY_ROOM_COOP_ERR_SLOT", "Card unavailable."));
				}
			}
			else if (!chosen)
			{
				send(InputAction::ChooseCard, seed);
			}
		}
		return;
	}

	if (phase == RelayCoop::Phase::Settling && relay.GetRoom().finish == RelayClient::FinishKind::StageClear && active.freshBattle)
	{
		if (theBtnNum == 0 && theClickCount >= 0 && !active.hotspots.empty())
		{
			const auto* best = BestLawnHotspot(active.hotspots, x, y, false);
			if (best && static_cast<RelayCoop::InputAction>(best->action) == RelayCoop::InputAction::PickUp)
			{
				std::string payload(1, static_cast<char>(RelayCoop::InputAction::PickUp));
				RelayCoop::AppendLE(payload, static_cast<uint32_t>(best->stableId));
				RelayCoop::AppendLE(payload, active.frameSeq);
				RelayCoop::AppendLE(payload, static_cast<uint16_t>(std::clamp(x, 0, BOARD_WIDTH)));
				RelayCoop::AppendLE(payload, static_cast<uint16_t>(std::clamp(y, 0, BOARD_HEIGHT)));
				sendClick(payload);
			}
		}
		return;
	}
	if (phase != RelayCoop::Phase::Playing || relay.GetRoom().finish != RelayClient::FinishKind::None ||
		relay.CoopPause().paused || !active.freshBattle)
		return;

	if (theBtnNum == 0 && theClickCount > 0 && !relay.ActiveCoopStream(SDL_GetTicks()).v2 && PlantStatusView::HandleRemoteClick(*mApp, mPlantStatus, x, y))
		return;

	if (mAimingCannonId != 0)
	{
		if (x < 0 || x >= BOARD_WIDTH || y < 80 || y >= BOARD_HEIGHT)
			return;
		std::string payload(1, static_cast<char>(RelayCoop::InputAction::FireCannon));
		RelayCoop::AppendLE(payload, mAimingCannonId);
		RelayCoop::AppendLE(payload, static_cast<uint16_t>(x));
		RelayCoop::AppendLE(payload, static_cast<uint16_t>(y));
		RelayCoop::AppendLE(payload, active.frameSeq);
		if (!sendClick(payload))
			return;
		mAimingCannonId = 0;
		mAimingFrameSeq = 0;
		return;
	}

	const Rect ownP2Sun = RelayQuickSunHud::CoopOwnTopSunRect(*mApp, *hud);
	if (theBtnNum == 0 && theClickCount > 0 && ownP2Sun.Contains(x, y))
	{
		if (!active.hotspots.empty())
		{
			const auto* best = BestLawnHotspot(active.hotspots, x, y, false);
			if (best && static_cast<RelayCoop::InputAction>(best->action) == RelayCoop::InputAction::PickUp)
			{
				std::string payload(1, static_cast<char>(RelayCoop::InputAction::PickUp));
				RelayCoop::AppendLE(payload, static_cast<uint32_t>(best->stableId));
				RelayCoop::AppendLE(payload, active.frameSeq);
				RelayCoop::AppendLE(payload, static_cast<uint16_t>(std::clamp(x, 0, BOARD_WIDTH)));
				RelayCoop::AppendLE(payload, static_cast<uint16_t>(std::clamp(y, 0, BOARD_HEIGHT)));
				sendClick(payload);
				return;
			}
		}
		std::string notice;
		const auto res = RelayQuickSunHud::TryArmCoop(this, *mApp, relay, &*hud, ownP2Sun, false,
			active.freshBattle, mOutOfMoneyCounter, &notice);
		if (res == RelayQuickSunHud::ArmResult::Armed)
		{
			CancelTrackDrag();
			ClearSelection();
			ClearSpectatorGiftState();
			MouseMove(x, y);
		}
		else if (!notice.empty())
			ShowNotice(notice);
		return;
	}

	const int hitSlot = CoopHudView::HitTestP2Slot(layout, *hud, x, y);
	if (hitSlot >= 0)
	{
		SelectSeedSlot(hud->slots[static_cast<size_t>(hitSlot)]);
		return;
	}

	if (CoopHudView::ToolRect(layout, 0).Contains(x, y) || (layout.glove && CoopHudView::GloveRect(layout).Contains(x, y)))
		return;
	if (CoopHudView::ToolRect(layout, 1).Contains(x, y))
	{
		ToggleButter(*hud);
		return;
	}

	const auto& room = relay.GetRoom();
	const auto [hasPool, hasRoof] = GetCoopGridTerrain(room, hud, active.background);
	uint8_t col = 255, row = 255;
	const bool gridHit = ScreenToGrid(x, y, hasPool, hasRoof, col, row);
	const bool holdingAction = mCursor.slotId != 255 || mCursor.tool != 0 || mDropCardId;

	const auto& clickHotspots = active.hotspots;
	const uint32_t clickFrameSeq = active.frameSeq;

	// A delayed pickup hotspot must not turn a grid click into a different action.
	if (!(gridHit && holdingAction) && !clickHotspots.empty())
	{
		const auto* best = BestLawnHotspot(clickHotspots, x, y, holdingAction);
		if (best)
		{
			using RelayCoop::InputAction;
			const auto action = static_cast<InputAction>(best->action);
			if (action == InputAction::FireCannon)
			{
				mAimingCannonId = static_cast<uint32_t>(best->stableId);
				mAimingFrameSeq = clickFrameSeq;
				return;
			}
			if (action == InputAction::SelectableDropCard)
			{
				const auto id = static_cast<uint32_t>(best->stableId);
				const auto seed = static_cast<SeedType>((best->stableId >> 32) & 0xff);
				const auto imitater = static_cast<SeedType>((best->stableId >> 40) & 0xff);
				if (!id || !IsChooserSeed(seed) || (seed == SEED_IMITATER && !IsImitaterTarget(imitater)))
					return;
				CancelTrackDrag();
				ClearSelection();
				mDropCardId = id;
				mDropCardSeed = seed;
				mDropCardImitater = seed == SEED_IMITATER ? imitater : SEED_NONE;
				mSelectionFirstSequence = relay.CoopNextCmdSequence();
				mApp->PlaySample(SOUND_SEEDLIFT);
				return;
			}
			if (action == InputAction::PickUp)
			{
				std::string payload(1, static_cast<char>(InputAction::PickUp));
				RelayCoop::AppendLE(payload, static_cast<uint32_t>(best->stableId));
				RelayCoop::AppendLE(payload, clickFrameSeq);
				RelayCoop::AppendLE(payload, static_cast<uint16_t>(std::clamp(x, 0, BOARD_WIDTH)));
				RelayCoop::AppendLE(payload, static_cast<uint16_t>(std::clamp(y, 0, BOARD_HEIGHT)));
				sendClick(payload);
				return;
			}
			if (action == InputAction::SmashDriftwood)
			{
				std::string payload(1, static_cast<char>(InputAction::SmashDriftwood));
				RelayCoop::AppendLE(payload, best->stableId);
				RelayCoop::AppendLE(payload, clickFrameSeq);
				RelayCoop::AppendLE(payload, static_cast<uint16_t>(std::clamp(x, 0, BOARD_WIDTH)));
				RelayCoop::AppendLE(payload, static_cast<uint16_t>(std::clamp(y, 0, BOARD_HEIGHT)));
				relay.SendCoopInput(payload);
				return;
			}
		}
	}

	const int trackCol = WaterwayTracks::TrackCol();
	if (!holdingAction && theBtnNum == 0 && theClickCount > 0 && active.v2)
	{
		const auto entries = FilterCoopVisiblePlantEntries(relay, false, mApp->Is3DAccelerated(), relay.SyncV2CoopPlantStatuses());
		const uint64_t source = room.match;
		const bool can = CanInspectReplica(x, y);
		if (PlantStatusView::HandleCoopBadgeClick(this, *mApp, entries, x, y, can, hasPool, hasRoof, source, false))
			return;
	}
	if (!holdingAction && active.tracks && gridHit &&
		col >= trackCol && col < trackCol + WaterwayTracks::TrackCount)
	{
		using RelayCoop::InputAction;
		const int index = col - trackCol;
		const auto& track = (*active.tracks)[index];
		const int current = (track.position + WaterwayTracks::CellUnits / 2) / WaterwayTracks::CellUnits;
		std::string payload(1, static_cast<char>(row == current ? InputAction::LockCart : InputAction::MoveCart));
		payload.push_back(static_cast<char>(index));
		if (row != current)
			payload.push_back(static_cast<char>(row));
		if (relay.SendCoopInput(payload) && row == current)
		{
			mTrackDrag = index;
			mTrackStartY = y;
			mTrackStartMs = SDL_GetTicks();
			mCursor.col = mCursor.row = 255;
		}
		return;
	}
	if (gridHit && (mCursor.tool == 2 || mCursor.slotId != 255 || mDropCardId))
	{
		using RelayCoop::InputAction;
		const bool butter = mCursor.tool == 2;
		const auto action = butter ? InputAction::ButterRain : mDropCardId ? InputAction::PlantDropCard : InputAction::Plant;
		if (!butter)
		{
			SeedType plantSeed = SEED_NONE;
			SeedType plantImitater = SEED_NONE;
			if (mDropCardId)
			{
				plantSeed = mDropCardSeed;
				plantImitater = mDropCardImitater;
			}
			else if (mCursor.slotId < hud->slots.size())
			{
				const auto& slot = hud->slots[mCursor.slotId];
				if (slot.seed < NUM_SEEDS_IN_CHOOSER)
					plantSeed = static_cast<SeedType>(slot.seed);
				if (slot.imitater < NUM_SEEDS_IN_CHOOSER)
					plantImitater = static_cast<SeedType>(slot.imitater);
			}
			const SeedType effectiveSeed = (plantSeed == SEED_IMITATER && plantImitater != SEED_NONE)
				? plantImitater : plantSeed;
			if (active.v2 && effectiveSeed != SEED_NONE)
			{
				const PlantingReason reason = relay.CheckCoopLocalPlanting(col, row, effectiveSeed, hud->heldAugments);
				if (reason != PlantingReason::PLANTING_OK)
				{
					mApp->PlaySample(Sexy::SOUND_BUZZER);
					ShowNotice(CoopIllegalPlantMessage(*mApp, effectiveSeed, reason));
#ifdef __ANDROID__
					mCursor.col = mCursor.row = 255;
					mCursor.x = mCursor.y = 0xffff;
					relay.SetCoopCursor(mCursor);
#endif
					return;
				}
			}
		}
		std::string payload(1, static_cast<char>(action));
		PendingGhost ghost;
		ghost.cmdSeq = relay.CoopNextCmdSequence();
		ghost.col = col;
		ghost.row = row;
		ghost.tool = mCursor.tool;
		ghost.createdAtMs = SDL_GetTicks();
		if (mDropCardId)
		{
			RelayCoop::AppendLE(payload, mDropCardId);
			ghost.seed = static_cast<uint8_t>(mDropCardSeed);
			ghost.imitater = static_cast<uint8_t>(mDropCardImitater);
		}
		else if (!butter)
		{
			payload.push_back(static_cast<char>(mCursor.slotId));
			RelayCoop::AppendLE(payload, mCursor.slotVersion);
			if (mCursor.slotId < hud->slots.size())
			{
				ghost.seed = hud->slots[mCursor.slotId].seed;
				ghost.imitater = hud->slots[mCursor.slotId].imitater;
			}
		}
		payload.push_back(static_cast<char>(col));
		payload.push_back(static_cast<char>(row));
		if ((ghost.seed == SEED_IMITATER ? ghost.imitater : ghost.seed) == SEED_INSTANT_COFFEE)
		{
			RelayCoop::AppendLE(payload, static_cast<uint16_t>(x));
			RelayCoop::AppendLE(payload, static_cast<uint16_t>(y));
		}
		if (!butter && hud->giftWaitSeconds && !RelayCoop::StampPlant(payload, active))
			return;
		if (sendClick(payload))
			mPendingGhosts.push_back(ghost);
		return;
	}
	if (!holdingAction && theBtnNum == 0 && theClickCount > 0 && active.v2)
	{
		const auto entries = FilterCoopVisiblePlantEntries(relay, false, mApp->Is3DAccelerated(), relay.SyncV2CoopPlantStatuses());
		PlantStatusView::HandleCoopLawnTap(this, *mApp, entries, x, y, CanInspectReplica(x, y), hasPool, hasRoof, room.match, false);
	}
}

void CoopStageWidget::MouseUp(int x, int y, int theBtnNum, int theClickCount)
{
	if (mApp && PlantStatusView::IsCoopDetailPanelOpen(this))
	{
		mMouseX = x;
		mMouseY = y;
		PlantStatusView::HandleCoopDetailMouseUp(this, *mApp, x, y, theBtnNum == 1 ? -1 : theClickCount);
		return;
	}
	Widget::MouseUp(x, y, theBtnNum, theClickCount);
	if (mRelayAugmentPage >= 0 && !mMenuOpen && mApp && mApp->mRelay &&
		mApp->mRelay->GetRoom().finish == RelayClient::FinishKind::None)
	{
		const auto* team = CoopTeamMember(mApp->mRelay->GetRoom());
		const uint64_t mid = mApp->mRelay->SpectatorTarget() ? 0 : (team ? team->id : 0);
		RelayHexOverviewUi::HandleMouseUp(*mApp, nullptr, x, y, theClickCount, mid);
		return;
	}
	if (mSpectatorGiftSlot >= 0)
	{
		const int slotIdx = mSpectatorGiftSlot;
		const auto quote = mSpectatorGiftQuote;
		const int viewSeat = mSpectatorGiftView;
		const bool dragged = mSpectatorGiftDragged;
		ClearSpectatorGiftState();
		if (mApp && mApp->mRelay && !mApp->mRelay->GetRoom().observerSeat &&
			theBtnNum == 0 && theClickCount > 0 && !dragged &&
			mApp->mRelay->SpectatorTarget() == viewSeat &&
			mWidgetManager && mWidgetManager->mHasFocus && !mApp->HasVisibleDialog() && !mApp->IsLeavingRelayRoom())
		{
			auto& relay = *mApp->mRelay;
			if (const auto& hud = relay.CoopHud(); hud && static_cast<size_t>(slotIdx) < hud->slots.size())
			{
				const auto bank = CoopSpectatorGiftBank(*mApp, &*hud);
				const int hitSlot = Board::SpectatorGiftBankLayout::OwnedSlotAt(
					bank.HitSlot(x, y), static_cast<int>(hud->slots.size()), RelayCoop::Role::P2);
				if (hitSlot == slotIdx && quote == P2GiftQuote(*hud, hud->slots[slotIdx]) &&
					CanCoopP2GiftSlot(relay.GetRoom(), *hud, viewSeat, slotIdx))
				{
					std::string payload{
						static_cast<char>(RelayCoop::InputAction::GiftCard),
						static_cast<char>(static_cast<uint8_t>(viewSeat)),
						static_cast<char>(static_cast<uint8_t>(slotIdx))
					};
					RelayCoop::AppendLE(payload, hud->slots[static_cast<size_t>(slotIdx)].version);
					if (!relay.SendCoopInput(payload))
						mApp->PlaySample(Sexy::SOUND_BUZZER);
				}
			}
		}
		mTrackDrag = -1;
		return;
	}
	if (mApp && mApp->mRelay && mApp->mRelay->SpectatorTarget())
	{
		mTrackDrag = -1;
		return;
	}
	if (mTrackDrag < 0)
	{
#ifdef __ANDROID__
		mCursor.col = mCursor.row = 255;
		mCursor.x = mCursor.y = 0xffff;
		if (mApp && mApp->mRelay)
			mApp->mRelay->SetCoopCursor(mCursor);
#endif
		return;
	}
	if (!HasFreshBattleFrame() || std::abs(y - mTrackStartY) <= WaterwayTracks::DragThreshold ||
		SDL_GetTicks() - mTrackStartMs >= WaterwayTracks::LockMs)
	{
		CancelTrackDrag();
		return;
	}
	std::string payload(1, static_cast<char>(RelayCoop::InputAction::CommitCartDrag));
	payload.push_back(static_cast<char>(mTrackDrag));
	payload.push_back(static_cast<char>(std::clamp((y - LAWN_YMIN) / LawnEnvironment::GridRowHeight(false, false), 0, 4)));
	mTrackDrag = -1;
	mApp->mRelay->SendCoopInput(payload);
}

void CoopStageWidget::KeyDown(KeyCode theKey, bool theIsRepeat)
{
	if (theIsRepeat)
		return;
	if (theKey == KEYCODE_ESCAPE && PlantStatusView::HandleCoopEscape(this))
		return;
	if (theKey == KEYCODE_ESCAPE && LawnWeatherHud::HandleEscape(this))
		return;
	if (PlantStatusView::IsCoopDetailPanelOpen(this))
		return;
	if (theKey == KEYCODE_ESCAPE && RelayQuickSunHud::IsArmed(this))
	{
		RelayQuickSunHud::Clear(this);
		if (mApp)
			mApp->PlayFoley(FoleyType::FOLEY_DROP);
		MouseMove(mMouseX, mMouseY);
		return;
	}
	if (mApp && mApp->mRelay && mApp->mRelay->GetRoom().observerSeat)
	{
		if (theKey == KEYCODE_ESCAPE)
		{
			mApp->DoConfirmBackToMain();
			return;
		}
		const auto& room = mApp->mRelay->GetRoom();
		if (theKey == KEYCODE_F8 && room.phase != 'W' && room.phase != 'X' && !Chat::IsOpen() && !mApp->HasVisibleDialog())
		{
			std::vector<int> seats;
			for (const auto& member : room.members)
				if (member.online && member.seat >= 1 && member.seat <= 4)
					seats.push_back(member.seat);
			if (!seats.empty())
			{
				const int cur = mApp->mRelay->SpectatorTarget();
				auto it = std::ranges::find(seats, cur);
				const int next = (it == seats.end() || std::next(it) == seats.end()) ? seats.front() : *std::next(it);
				mApp->mRelay->WatchTeammate(next, *mApp);
			}
		}
		return;
	}
	if (mApp && mApp->mRelay && !mApp->mRelay->GetRoom().observerSeat && mApp->mRelay->SpectatorTarget())
	{
		const auto& keys = mApp->mClientSettings.mSpectatorReturnKeys;
		if (theKey == KEYCODE_ESCAPE || theKey == keys[0] || theKey == keys[1])
		{
			ClearSpectatorGiftState();
			mApp->mRelay->ExitSpectate(*mApp);
		}
		return;
	}
	if (theKey == KEYCODE_ESCAPE)
	{
		if (mMenuOpen)
			mMenuOpen = false;
		else if (mRelayAugmentPage >= 0)
		{
			if (!RelayHexOverviewUi::HandleEscape())
				mRelayAugmentPage = -1;
		}
		else if (mAimingCannonId != 0 || mCursor.slotId != 255 || mCursor.tool != 0 || mDropCardId)
			ClearSelection();
		else if (mApp)
			mApp->DoConfirmBackToMain();
		return;
	}
	if (!mApp || !mApp->mRelay || mApp->IsLeavingRelayRoom() ||
		mMenuOpen || mRelayAugmentPage >= 0 || !mApp->IsClientShortcutKey(theKey) ||
		mWidgetManager->mKeyDown[KEYCODE_SHIFT] || mWidgetManager->mKeyDown[KEYCODE_CONTROL] || mWidgetManager->mKeyDown[KEYCODE_MENU])
		return;
	const auto& relay = *mApp->mRelay;
	const auto& hud = relay.CoopHud();
	if (!hud || relay.GetRoom().phase != 'P' || relay.GetRoom().finish != RelayClient::FinishKind::None ||
		relay.CoopPhase() != RelayCoop::Phase::Playing || relay.CoopPause().paused)
		return;

	const auto matches = [theKey](const ClientSettings::KeyBinding& binding) {
		return binding[0] == theKey || binding[1] == theKey;
	};
	const auto& settings = mApp->mClientSettings;
	if (matches(settings.mToggleHealthKeys))
	{
		mApp->mClientSettings.mShowHealthBars = !settings.mShowHealthBars;
		MarkDirty();
		return;
	}
	if (!HasFreshBattleFrame())
		return;
	if (matches(settings.mShovelKeys))
	{
		RelayQuickSunHud::Clear(this);
		ToggleButter(*hud);
		return;
	}
	const auto& keys = settings.mSeedSlotKeys;
	const auto binding = std::ranges::find_if(keys, matches);
	if (binding != keys.end())
	{
		RelayQuickSunHud::Clear(this);
		const int index = RelayCoop::SlotIndex(RelayCoop::Role::P2, static_cast<int>(binding - keys.begin()));
		if (static_cast<size_t>(index) < hud->slots.size())
			SelectSeedSlot(hud->slots[index]);
	}
}

bool CoopStageWidget::SendCoopImitaterChoice(SeedType theImitaterType)
{
	if (!mApp || !mApp->mRelay || mApp->IsLeavingRelayRoom() ||
		!ExtensionPlants::CanBeImitated(theImitaterType) || (theImitaterType >= SEED_EXT_FIRST && !ExtensionPlants::Available(theImitaterType)))
		return false;
	auto& relay = *mApp->mRelay;
	const auto& hud = relay.CoopHud();
	if (relay.CoopPhase() != RelayCoop::Phase::Choosing || !hud || !hud->loadoutRevision ||
		!CoopHudView::CanChooseImitater(*hud) ||
		std::ranges::find(hud->seedPool, static_cast<uint8_t>(theImitaterType)) == hud->seedPool.end())
		return false;

	std::string payload(1, static_cast<char>(RelayCoop::InputAction::ChooseCard));
	RelayCoop::AppendLE(payload, hud->loadoutRevision);
	payload.push_back(static_cast<char>(SEED_IMITATER));
	payload.push_back(static_cast<char>(theImitaterType));
	bool limited = false;
	if (!relay.SendCoopInput(payload, &limited))
	{
		if (!limited)
			ShowNotice(mApp->GetString("RELAY_ROOM_COOP_CONNECTING", "Connecting to your co-op partner..."));
		return false;
	}
	mApp->PlaySample(SOUND_TAP);
	return true;
}
