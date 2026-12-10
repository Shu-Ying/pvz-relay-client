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

#include "CoopStageWidget.h"
#include "CoopHudView.h"
#include "GameButton.h"
#include "../Board.h"
#include "../Plant.h"
#include "../SeedPacket.h"
#include "../System/LawnEnvironment.h"
#include "../System/RelayClient.h"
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
const RelayClient::RoomMember* CoopTeamMember(const RelayClient::RoomInfo& room)
{
	const auto member = std::ranges::find(room.members, room.self, &RelayClient::RoomMember::seat);
	return member == room.members.end() ? nullptr : &*member;
}

bool IsSetupPhase(RelayCoop::Phase phase)
{
	return phase == RelayCoop::Phase::Choosing || phase == RelayCoop::Phase::Draft;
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
} // namespace

CoopStageWidget::CoopStageWidget(LawnApp* theApp) : mApp(theApp)
{
	mClip = true;
	Resize(0, 0, BOARD_WIDTH, BOARD_HEIGHT);
}

Rect CoopStageWidget::PauseButtonRect() const
{
	return Rect(BOARD_WIDTH - 202, 8, 76, 28);
}

Rect CoopStageWidget::LeaveButtonRect() const
{
	return Rect(BOARD_WIDTH - 120, 8, 112, 28);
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
	mAimingCannonId = 0;
	mAimingFrameSeq = 0;
}

bool CoopStageWidget::ScreenToGrid(int x, int y, bool hasPool, bool hasRoof, uint8_t& outCol, uint8_t& outRow) const
{
	if (x < LAWN_XMIN || y < LAWN_YMIN)
		return false;
	const int col = (x - LAWN_XMIN) / LAWN_TILE_WIDTH;
	const int rowH = LawnEnvironment::GridRowHeight(hasPool, hasRoof);
	const int maxRows = hasPool && !hasRoof ? MAX_GRID_SIZE_Y : MAX_GRID_SIZE_Y - 1;
	const int row = std::max(0, (y - LawnEnvironment::GridHitTopY(col, hasRoof)) / rowH);
	if (col >= MAX_GRID_SIZE_X || row >= maxRows)
		return false;
	outCol = static_cast<uint8_t>(col);
	outRow = static_cast<uint8_t>(row);
	return true;
}

void CoopStageWidget::Update()
{
	Widget::Update();
	if (!mApp || !mApp->mRelay)
		return;

	auto& relay = *mApp->mRelay;
	const auto& room = relay.GetRoom();
	const int stageMap = static_cast<int>(room.hasStage ? room.stage.map : RelayClient::StageMap::Day);
	if (stageMap != mLoadedStageMap)
	{
		// The guest has no local Board to preload the stage resources.
		static constexpr std::array backgrounds{
			std::pair{"DelayLoad_Background1", &IMAGE_BACKGROUND1},
			std::pair{"DelayLoad_Background2", &IMAGE_BACKGROUND2},
			std::pair{"DelayLoad_Background3", &IMAGE_BACKGROUND3},
			std::pair{"DelayLoad_Background4", &IMAGE_BACKGROUND4},
			std::pair{"DelayLoad_Background5", &IMAGE_BACKGROUND5},
		};
		mLoadedStageMap = stageMap;
		const auto& [resource, image] = backgrounds[stageMap];
		PvzpLoadResources(resource);
		mStageBackground = *image;
	}
	const auto phase = relay.CoopPhase().value_or(RelayCoop::Phase::Loading);
	if (phase != RelayCoop::Phase::Choosing)
		mChooseImitater = false;
	if (!IsSetupPhase(phase))
		mRelayAugmentPage = -1;
	if (phase == RelayCoop::Phase::Draft && !IMAGE_AWARDSCREEN_BACK)
	{
		const auto* member = CoopTeamMember(room);
		if (member && !member->plantDraftCandidates.empty())
			PvzpLoadResources("DelayLoad_AwardScreen");
	}
	const auto now = SDL_GetTicks();
	std::erase_if(mPendingGhosts, [now](const PendingGhost& g) { return now - g.createdAtMs > 1800; });

	while (const auto receipt = relay.TakeCoopInputReceipt())
	{
		std::erase_if(mPendingGhosts, [&receipt](const PendingGhost& g) { return g.cmdSeq == receipt->sequence; });
		if (receipt->result != RelayCoop::Result::Applied)
		{
			mApp->PlaySample(Sexy::SOUND_BUZZER);
			if (receipt->action == RelayCoop::InputAction::Ready && receipt->result == RelayCoop::Result::NotReady)
				ShowNotice(mApp->GetString("RELAY_ROOM_COOP_LOADOUT_INCOMPLETE", "Fill your seed slots before confirming."));
			else
				ShowNotice(CoopRejectMessage(*mApp, receipt->result));
		}
	}

	if (relay.CoopPhase() != RelayCoop::Phase::Playing)
		ClearSelection();

	if (const auto& hud = relay.CoopHud())
	{
		if (mCursor.slotId < hud->slots.size())
		{
			const auto& slot = hud->slots[mCursor.slotId];
			if (slot.owner != RelayCoop::Role::P2 || slot.version != mCursor.slotVersion)
				mCursor.slotId = 255;
		}
		if (mCursor.tool == 2 && hud->butterCooldownTicks > 0)
			mCursor.tool = 0;
	}
	relay.SetCoopCursor(mCursor);
	MarkDirty();
}

void CoopStageWidget::Draw(Graphics* g)
{
	if (!mApp || !mApp->mRelay)
		return;
	auto& relay = *mApp->mRelay;
	const auto phase = relay.CoopPhase().value_or(RelayCoop::Phase::Loading);
	const auto& room = relay.GetRoom();
	const auto& hud = relay.CoopHud();
	const auto* team = IsSetupPhase(phase) ? CoopTeamMember(room) : nullptr;
	const int hoverX = mRelayAugmentPage < 0 ? mMouseX : -1;
	const int hoverY = mRelayAugmentPage < 0 ? mMouseY : -1;
	const bool hasPool = room.hasStage &&
		(room.stage.map == RelayClient::StageMap::Pool || room.stage.map == RelayClient::StageMap::Fog);
	const bool hasRoof = room.hasStage && room.stage.map == RelayClient::StageMap::Roof;

	std::shared_ptr<const RelaySpectatorView::CoopFrame> prevFrame;
	std::shared_ptr<const RelaySpectatorView::CoopFrame> currFrame;
	double adaptiveDelayMs = 45.0;
	const auto now = SDL_GetTicks();
	const bool hasFrames = relay.CoopDecodedFrames(prevFrame, currFrame, adaptiveDelayMs);
	const bool isSetup = IsSetupPhase(phase);
	const bool livePreview = hasFrames && currFrame && currFrame->intro && now - currFrame->receivedAtMs < 1000;
	const bool drawFrame = hasFrames && currFrame && (!isSetup || livePreview);
	mLastCurrFrame = drawFrame ? currFrame : nullptr;
	const bool introShowing = livePreview && !currFrame->intro->chooserVisible;

	if (drawFrame)
	{
		const auto t0 = std::chrono::steady_clock::now();
		Graphics aSpectator(*g);
		aSpectator.mAllowWideScreenEffects = false;
		RelaySpectatorView::DrawCoop(*mApp, &aSpectator, prevFrame.get(), *currFrame, now, adaptiveDelayMs);
		const auto t1 = std::chrono::steady_clock::now();
		const uint64_t drawUs = static_cast<uint64_t>(
			std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count());
		relay.RecordCoopDrawTimeUs(drawUs);
	}
	else
	{
		g->SetColor(Color(20, 27, 17));
		g->FillFullScreenRect();
		if (mStageBackground)
		{
			const bool preview = IsSetupPhase(phase);
			const int x = (preview ? BOARD_WIDTH - BOARD_IMAGE_WIDTH_OFFSET : 0) - BOARD_OFFSET;
			g->DrawImage(mStageBackground, x, 0);
		}
	}

	if (!introShowing && phase == RelayCoop::Phase::Choosing && hud && hud->loadoutRevision)
	{
		const int hoverSeed = CoopHudView::HitTestChoosingSeed(*hud, hoverX, hoverY);
		CoopHudView::DrawChoosingOverlay(*mApp, g, *hud, mChooseImitater, hoverSeed, hoverX, hoverY);
	}
	else if (!introShowing && phase == RelayCoop::Phase::Draft && hud && !hud->voteOptions.empty())
	{
		const int hoverOption = CoopHudView::HitTestPerkVoteOption(*hud, hoverX, hoverY);
		CoopHudView::DrawPerkVoteOverlay(*mApp, g, *hud, true, hoverOption);
	}
	else if (!introShowing && phase == RelayCoop::Phase::Draft && hud && team && IMAGE_AWARDSCREEN_BACK &&
		!team->plantDraftCandidates.empty())
	{
		const auto& options = team->plantDraftCandidates;
		const int hoverOption = CoopHudView::HitTestDraftOption(static_cast<int>(options.size()), hoverX, hoverY);
		CoopHudView::DrawPlantDraft(*mApp, g, *hud, options, team->plantDraftRound, team->plantDraftTotal, hoverOption);
	}
	else if (hud && (phase == RelayCoop::Phase::Playing || phase == RelayCoop::Phase::Intro ||
		phase == RelayCoop::Phase::Settling || phase == RelayCoop::Phase::Transition))
	{
		CoopHudView::DualHudDrawContext ctx;
		ctx.p1Cursor = relay.CoopPeerCursor();
		ctx.p2Cursor = mCursor;
		ctx.localSelectedSlot = mCursor.slotId;
		ctx.localSelectedTool = mCursor.tool;
		ctx.hasPool = hasPool;
		ctx.hasRoof = hasRoof;
		ctx.drawLawnCursors = (phase == RelayCoop::Phase::Playing);
		CoopHudView::DrawDualHud(*mApp, g, *hud, ctx);

		if (phase == RelayCoop::Phase::Playing)
		{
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

	const auto pauseState = relay.CoopPause();
	if (pauseState.paused)
	{
		g->SetColor(Color(0, 0, 0, 120));
		g->FillFullScreenRect();
		PvzpDrawString(g, mApp->GetString("RELAY_PAUSED", "Game Paused"),
			BOARD_WIDTH / 2, BOARD_HEIGHT / 2 - 20, FONT_HOUSEOFTERROR28, Color(255, 240, 180), DS_ALIGN_CENTER);
	}

	const Rect pauseRect = PauseButtonRect();
	const Rect leaveRect = LeaveButtonRect();
	if (phase == RelayCoop::Phase::Playing)
	{
		DrawStoneButton(g, pauseRect.mX, pauseRect.mY, pauseRect.mWidth, pauseRect.mHeight,
			pauseState.paused, pauseRect.Contains(mMouseX, mMouseY),
			pauseState.paused ? mApp->GetString("RESUME_GAME", "Resume") : mApp->GetString("PAUSE_GAME", "Pause"));
	}
	DrawStoneButton(g, leaveRect.mX, leaveRect.mY, leaveRect.mWidth, leaveRect.mHeight,
		false, leaveRect.Contains(mMouseX, mMouseY), mApp->GetString("RELAY_MATCH_ROOM_LEAVE", "Leave Room"));
	if (team && !introShowing)
		Board::DrawRelayAugments(*mApp, g, mRelayAugmentPage, mMouseX, mMouseY, team->id);

	if (!mNotice.empty() && SDL_GetTicks() < mNoticeUntilMs)
	{
		g->SetColor(Color(28, 16, 14, 210));
		g->FillRect(BOARD_WIDTH / 2 - 160, 84, 320, 28);
		g->SetColor(Color(255, 164, 128));
		g->DrawRect(BOARD_WIDTH / 2 - 160, 84, 320, 28);
		PvzpDrawString(g, mNotice, BOARD_WIDTH / 2, 103, FONT_BRIANNETOD12, Color(255, 224, 210), DS_ALIGN_CENTER);
	}
}

void CoopStageWidget::MouseMove(int x, int y)
{
	mMouseX = x;
	mMouseY = y;
	if (!mApp || !mApp->mRelay)
		return;
	const auto phase = mApp->mRelay->CoopPhase().value_or(RelayCoop::Phase::Loading);
	const auto& room = mApp->mRelay->GetRoom();
	const bool hasPool = room.hasStage &&
		(room.stage.map == RelayClient::StageMap::Pool || room.stage.map == RelayClient::StageMap::Fog);
	const bool hasRoof = room.hasStage && room.stage.map == RelayClient::StageMap::Roof;
	uint8_t col = 255, row = 255;
	if (ScreenToGrid(x, y, hasPool, hasRoof, col, row))
	{
		mCursor.col = col;
		mCursor.row = row;
	}
	else
	{
		mCursor.col = 255;
		mCursor.row = 255;
	}
}

void CoopStageWidget::MouseDown(int x, int y, int theBtnNum, int theClickCount)
{
	Widget::MouseDown(x, y, theBtnNum, theClickCount);
	if (!mApp || !mApp->mRelay)
		return;
	auto& relay = *mApp->mRelay;
	const auto phase = relay.CoopPhase().value_or(RelayCoop::Phase::Loading);

	if (theBtnNum == 1 || theBtnNum < 0)
	{
		ClearSelection();
		mChooseImitater = false;
		return;
	}
	if (LeaveButtonRect().Contains(x, y))
	{
		mApp->DoConfirmBackToMain();
		return;
	}
	if (phase == RelayCoop::Phase::Playing && PauseButtonRect().Contains(x, y))
	{
		relay.RequestCoopPause(!relay.CoopPause().paused);
		return;
	}

	const bool isSetup = IsSetupPhase(phase);
	if (isSetup && mLastCurrFrame && mLastCurrFrame->intro && !mLastCurrFrame->intro->chooserVisible)
		return;

	const auto* team = isSetup ? CoopTeamMember(relay.GetRoom()) : nullptr;
	if (team && (Board::HandleRelayAugmentClick(*mApp, mRelayAugmentPage, x, y, theClickCount, team->id) ||
		mRelayAugmentPage >= 0))
		return;

	const auto& hud = relay.CoopHud();
	if (!hud)
		return;

	const auto sendSetup = [&](std::string_view payload) {
		if (relay.SendCoopInput(payload))
		{
			mApp->PlaySample(SOUND_TAP);
			return true;
		}
		ShowNotice(mApp->GetString("RELAY_ROOM_COOP_CONNECTING", "Connecting to your co-op partner..."));
		return false;
	};
	if (phase == RelayCoop::Phase::Draft)
	{
		using RelayCoop::InputAction;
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
		else if (team && IMAGE_AWARDSCREEN_BACK && theClickCount == 1)
		{
			const auto& options = team->plantDraftCandidates;
			const int opt = CoopHudView::HitTestDraftOption(static_cast<int>(options.size()), x, y);
			if (opt >= 0)
				sendSetup(std::string{static_cast<char>(InputAction::ChooseOpeningPlant),
					static_cast<char>(team->plantDraftRound), static_cast<char>(options[opt])});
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
		if (CoopHudView::ChoosingReadyRect().Contains(x, y))
		{
			if (mChooseImitater)
				mChooseImitater = false;
			else
				send(InputAction::Ready, (hud->readyMask & 2) ? 0 : 1);
			return;
		}
		if (!mChooseImitater)
		{
			if (const auto* slot = CoopHudView::HitTestChoosingP2Bank(*hud, x, y))
			{
				send(InputAction::RemoveCard, slot->seed);
				return;
			}
		}
		const int idx = CoopHudView::HitTestChoosingSeed(*hud, x, y);
		if (idx >= 0)
		{
			const uint8_t seed = hud->seedPool[static_cast<size_t>(idx)];
			const auto* chosen = CoopHudView::ChoosingSlotForSeed(*hud, seed);
			if (mChooseImitater && seed != SEED_IMITATER)
			{
				if (!chosen && send(InputAction::ChooseCard, SEED_IMITATER, seed))
					mChooseImitater = false;
			}
			else if (chosen && chosen->owner == RelayCoop::Role::P2 && !(chosen->flags & 8))
			{
				send(InputAction::RemoveCard, chosen->seed);
			}
			else if (!chosen && seed == SEED_IMITATER)
			{
				mChooseImitater = !mChooseImitater;
			}
			else if (!chosen)
			{
				send(InputAction::ChooseCard, seed);
			}
		}
		return;
	}

	if (phase != RelayCoop::Phase::Playing)
		return;

	if (mAimingCannonId != 0)
	{
		std::string payload(1, static_cast<char>(RelayCoop::InputAction::FireCannon));
		RelayCoop::AppendLE(payload, mAimingCannonId);
		RelayCoop::AppendLE(payload, static_cast<uint16_t>(std::clamp(x, 0, BOARD_WIDTH)));
		RelayCoop::AppendLE(payload, static_cast<uint16_t>(std::clamp(y, 0, BOARD_HEIGHT)));
		RelayCoop::AppendLE(payload, mAimingFrameSeq);
		relay.SendCoopInput(payload);
		mAimingCannonId = 0;
		mAimingFrameSeq = 0;
		return;
	}

	const int hitSlot = CoopHudView::HitTestP2Slot(*hud, x, y);
	if (hitSlot >= 0)
	{
		const auto& slot = hud->slots[static_cast<size_t>(hitSlot)];
		if (slot.flags & 1)
		{
			if (mCursor.slotId == slot.slotId)
				ClearSelection();
			else
			{
				mCursor.slotId = static_cast<uint8_t>(slot.slotId);
				mCursor.slotVersion = slot.version;
				mCursor.tool = 0;
			}
		}
		return;
	}

	if (!hud->butterCooldownTicks && CoopHudView::ButterRainButtonRect().Contains(x, y))
	{
		if (mCursor.tool == 2)
			ClearSelection();
		else
		{
			mCursor.slotId = 255;
			mCursor.tool = 2;
		}
		return;
	}

	// Hotspot-first tolerant clicking when not holding a card/butter rain, or always for PickUp/SmashDriftwood.
	if (mLastCurrFrame && !mLastCurrFrame->hotspots.empty() && mCursor.slotId == 255 && mCursor.tool == 0)
	{
		const RelayCoopFrame::HotspotEntry* best = nullptr;
		int64_t bestDistSq = INT64_MAX;
		for (const auto& h : mLastCurrFrame->hotspots)
		{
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
		if (best)
		{
			using RelayCoop::InputAction;
			const auto action = static_cast<InputAction>(best->action);
			if (action == InputAction::FireCannon)
			{
				mAimingCannonId = static_cast<uint32_t>(best->stableId);
				mAimingFrameSeq = mLastCurrFrame->frameSeq;
				return;
			}
			if (action == InputAction::PickUp)
			{
				std::string payload(1, static_cast<char>(InputAction::PickUp));
				RelayCoop::AppendLE(payload, static_cast<uint32_t>(best->stableId));
				RelayCoop::AppendLE(payload, mLastCurrFrame->frameSeq);
				RelayCoop::AppendLE(payload, static_cast<uint16_t>(std::clamp(x, 0, BOARD_WIDTH)));
				RelayCoop::AppendLE(payload, static_cast<uint16_t>(std::clamp(y, 0, BOARD_HEIGHT)));
				relay.SendCoopInput(payload);
				return;
			}
			if (action == InputAction::SmashDriftwood)
			{
				std::string payload(1, static_cast<char>(InputAction::SmashDriftwood));
				RelayCoop::AppendLE(payload, best->stableId);
				RelayCoop::AppendLE(payload, mLastCurrFrame->frameSeq);
				RelayCoop::AppendLE(payload, static_cast<uint16_t>(std::clamp(x, 0, BOARD_WIDTH)));
				RelayCoop::AppendLE(payload, static_cast<uint16_t>(std::clamp(y, 0, BOARD_HEIGHT)));
				relay.SendCoopInput(payload);
				return;
			}
		}
	}

	const auto& room = relay.GetRoom();
	const bool hasPool = room.hasStage &&
		(room.stage.map == RelayClient::StageMap::Pool || room.stage.map == RelayClient::StageMap::Fog);
	const bool hasRoof = room.hasStage && room.stage.map == RelayClient::StageMap::Roof;
	uint8_t col = 255, row = 255;
	if (ScreenToGrid(x, y, hasPool, hasRoof, col, row) && (mCursor.tool == 2 || mCursor.slotId != 255))
	{
		using RelayCoop::InputAction;
		const bool butter = mCursor.tool == 2;
		std::string payload(1, static_cast<char>(butter ? InputAction::ButterRain : InputAction::Plant));
		PendingGhost ghost;
		ghost.cmdSeq = relay.CoopNextCmdSequence();
		ghost.col = col;
		ghost.row = row;
		ghost.tool = mCursor.tool;
		ghost.createdAtMs = SDL_GetTicks();
		if (!butter)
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
		if (relay.SendCoopInput(payload))
			mPendingGhosts.push_back(ghost);
	}
}

void CoopStageWidget::KeyDown(KeyCode theKey)
{
	if (theKey == KEYCODE_ESCAPE)
	{
		if (mRelayAugmentPage >= 0)
			mRelayAugmentPage = -1;
		else if (mChooseImitater)
			mChooseImitater = false;
		else if (mAimingCannonId != 0 || mCursor.slotId != 255 || mCursor.tool != 0)
			ClearSelection();
		else if (mApp)
			mApp->DoConfirmBackToMain();
	}
}
