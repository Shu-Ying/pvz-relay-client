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
#include "graphics/GLImage.h"
#include "graphics/GLInterface.h"
#include "widget/WidgetManager.h"
#include "CoopHudView.h"
#include "SeedChooserScreen.h"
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
	mClip = false;
	Resize(0, 0, BOARD_WIDTH, BOARD_HEIGHT);
}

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
	mAimingCannonId = 0;
	mAimingFrameSeq = 0;
}

bool CoopStageWidget::ShowTransmutation(uint64_t now, RelayCoop::Phase phase) const
{
	if (!mTransmutationSelected || !mTransmutationRewardCount)
		return false;
	const auto& hud = mApp->mRelay->CoopHud();
	return now - mTransmutationStartedAt < SeedChooserScreen::TransmutationAnimationTicks * 10u ||
		(phase == RelayCoop::Phase::Draft && (!hud || (hud->voteOptions.empty() && hud->plantOptions.empty())));
}

void CoopStageWidget::CancelTrackDrag()
{
	if (mTrackDrag < 0)
		return;
	mTrackDrag = -1;
	mApp->mRelay->SendCoopInput(std::string(1, static_cast<char>(RelayCoop::InputAction::ReleaseCarts)));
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
	if (mTrackDrag >= 0 && (!mWidgetManager->mHasFocus || phase != RelayCoop::Phase::Playing ||
		relay.CoopPause().paused || SDL_GetTicks() - mTrackStartMs >= WaterwayTracks::LockMs))
		CancelTrackDrag();
	if (phase != RelayCoop::Phase::Choosing)
		mChooseImitater = false;
	if (phase == RelayCoop::Phase::Loading)
		mRelayAugmentPage = -1;
	if (phase == RelayCoop::Phase::Draft && !IMAGE_AWARDSCREEN_BACK)
	{
		const auto& hud = relay.CoopHud();
		if (hud && !hud->plantOptions.empty())
			PvzpLoadResources("DelayLoad_AwardScreen");
	}
	const auto now = SDL_GetTicks();
	if (room.match != mTransmutationMatch)
	{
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
					mTransmutationRewards[mTransmutationRewardCount++] = {&*reward, quality, 1};
			}
			mTransmutationSelected = &*selected;
			mTransmutationQuality = draft.quality;
			mTransmutationStartedAt = now;
		}
	}
	std::erase_if(mPendingGhosts, [now](const PendingGhost& g) { return now - g.createdAtMs > 1800; });

	while (const auto receipt = relay.TakeCoopInputReceipt())
	{
		std::erase_if(mPendingGhosts, [&receipt](const PendingGhost& g) { return g.cmdSeq == receipt->sequence; });
		if (receipt->result == RelayCoop::Result::Applied && receipt->action == RelayCoop::InputAction::Plant &&
			mCursor.slotId != 255 && receipt->sequence >= mSelectionFirstSequence)
		{
			ClearSelection();
			mApp->SetCursor(CURSOR_POINTER);
		}
		if (receipt->result != RelayCoop::Result::Applied)
		{
			if (receipt->action == RelayCoop::InputAction::LockCart)
				CancelTrackDrag();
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

bool CoopStageWidget::WantsWideMouse(int x, int y)
{
	if (!mApp || !mApp->mRelay)
		return false;
	const auto& relay = *mApp->mRelay;
	const auto& hud = relay.CoopHud();
	const auto layout = CoopHudView::GetLayout(*mApp, hud ? static_cast<int>(hud->slots.size()) : 0);
	if (!layout.IsWide())
		return false;
	if (CoopHudView::MenuRect(*mApp).Contains(x, y) ||
		(mMenuOpen && (CoopMenuEntry(*mApp, 0).Contains(x, y) || CoopMenuEntry(*mApp, 1).Contains(x, y))))
		return true;
	if (const auto* team = CoopTeamMember(relay.GetRoom()); team &&
		Board::RelayAugmentsContains(*mApp, mRelayAugmentPage, x, y, team->id))
		return true;
	if (!hud || x >= 0 || x < layout.coopX)
		return false;
	return relay.CoopPhase() == RelayCoop::Phase::Choosing || y < CoopHudLayout::CardHeight + 8;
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
	auto& relay = *mApp->mRelay;
	const auto phase = relay.CoopPhase().value_or(RelayCoop::Phase::Loading);
	const auto& room = relay.GetRoom();
	const auto& hud = relay.CoopHud();
	const auto* team = CoopTeamMember(room);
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
	const bool readySetPlant = livePreview && currFrame->readySetPlant;
	const auto pauseState = relay.CoopPause();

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
			const int x = preview ? BOARD_WIDTH - BOARD_IMAGE_WIDTH_OFFSET : 0;
			auto* display = mApp->mGLInterface.get();
			if (display && display->HasPanoramicViewport() && g->mDestImage == display->GetScreenImage())
			{
				GLInterface::ScopedScreenClip clip(*display, nullptr);
				Graphics world(*g);
				world.mClipRect = display->GetLogicalViewport();
				world.DrawImage(mStageBackground, display->GetPanoramicCameraX(x) - BOARD_OFFSET, 0);
			}
			else
				g->DrawImage(mStageBackground, x - BOARD_OFFSET, 0);
		}
	}

	if (readySetPlant && !pauseState.paused && phase != RelayCoop::Phase::Playing &&
		mReadySetPlantAudioEpoch != currFrame->boardEpoch)
	{
		mReadySetPlantAudioEpoch = currFrame->boardEpoch;
		mApp->PlaySpectatorBattleSample(SOUND_READYSETPLANT);
	}

	if (!readySetPlant && ShowTransmutation(now, phase))
	{
		const int ticks = static_cast<int>(std::min<uint64_t>((now - mTransmutationStartedAt) / 10,
			SeedChooserScreen::TransmutationAnimationTicks));
		SeedChooserScreen::DrawTransmutationCards(g, *mApp, BOARD_WIDTH, *mTransmutationSelected, mTransmutationQuality,
			std::span(mTransmutationRewards).first(mTransmutationRewardCount), ticks);
	}
	else if (!readySetPlant && phase == RelayCoop::Phase::Choosing && hud && hud->loadoutRevision)
	{
		const int hoverSeed = CoopHudView::HitTestChoosingSeed(CoopHudView::GetLayout(*mApp, static_cast<int>(hud->slots.size())),
			*hud, hoverX, hoverY);
		CoopHudView::DrawChoosingOverlay(*mApp, g, *hud, mChooseImitater, hoverSeed, hoverX, hoverY);
	}
	else if (!readySetPlant && phase == RelayCoop::Phase::Draft && hud && !hud->voteOptions.empty())
	{
		const int hoverOption = CoopHudView::HitTestPerkVoteOption(*hud, hoverX, hoverY);
		CoopHudView::DrawPerkVoteOverlay(*mApp, g, *hud, true, hoverOption);
	}
	else if (!readySetPlant && phase == RelayCoop::Phase::Draft && hud && IMAGE_AWARDSCREEN_BACK && !hud->plantOptions.empty())
	{
		std::array<SeedType, 3> options{};
		std::ranges::transform(hud->plantOptions, options.begin(), [](uint8_t seed) { return static_cast<SeedType>(seed); });
		const auto cards = std::span(options).first(hud->plantOptions.size());
		const int hoverOption = CoopHudView::HitTestDraftOption(static_cast<int>(cards.size()), hoverX, hoverY);
		CoopHudView::DrawPlantDraft(*mApp, g, *hud, cards, hud->plantRound, hud->plantRounds, hoverOption);
	}
	else if (hud && (phase == RelayCoop::Phase::Playing || phase == RelayCoop::Phase::Intro ||
		phase == RelayCoop::Phase::Settling || phase == RelayCoop::Phase::Transition))
	{
		CoopHudView::DualHudDrawContext ctx;
		ctx.p1Cursor = relay.CoopPeerCursor();
		ctx.p2Cursor = mCursor;
		ctx.p2Cursor->slotId = 255; // The local held plant is drawn over the controls.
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

	if (mTrackDrag >= 0 && std::abs(mMouseY - mTrackStartY) > WaterwayTracks::DragThreshold)
		Board::DrawWaterwayTrackPreview(g, mTrackDrag,
			std::clamp((mMouseY - LAWN_YMIN) / LawnEnvironment::GridRowHeight(false, false), 0, 4), 2);
	if (pauseState.paused)
	{
		g->SetColor(Color(0, 0, 0, 120));
		g->FillFullScreenRect();
		PvzpDrawString(g, mApp->GetString("RELAY_PAUSED", "Game Paused"),
			BOARD_WIDTH / 2, BOARD_HEIGHT / 2 - 20, FONT_HOUSEOFTERROR28, Color(255, 240, 180), DS_ALIGN_CENTER);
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
	else if (team && !introShowing)
		Board::DrawRelayAugments(*mApp, g, mRelayAugmentPage, mMouseX, mMouseY, team->id);

	if (!mNotice.empty() && SDL_GetTicks() < mNoticeUntilMs)
	{
		g->SetColor(Color(28, 16, 14, 210));
		g->FillRect(BOARD_WIDTH / 2 - 160, 84, 320, 28);
		g->SetColor(Color(255, 164, 128));
		g->DrawRect(BOARD_WIDTH / 2 - 160, 84, 320, 28);
		PvzpDrawString(g, mNotice, BOARD_WIDTH / 2, 103, FONT_BRIANNETOD12, Color(255, 224, 210), DS_ALIGN_CENTER);
	}
	if (phase == RelayCoop::Phase::Playing && !pauseState.paused && !mMenuOpen && mRelayAugmentPage < 0 &&
		hud && mCursor.slotId < hud->slots.size() && mMouseX >= 0 && mMouseY >= 0)
	{
		const auto& slot = hud->slots[mCursor.slotId];
		if (slot.seed < NUM_SEEDS_IN_CHOOSER && slot.version == mCursor.slotVersion)
		{
			Graphics preview(*g);
			preview.SetColorizeImages(true);
			preview.SetColor(Color(155, 234, 255, 180));
			const auto imitater = slot.imitater < NUM_SEEDS_IN_CHOOSER ? static_cast<SeedType>(slot.imitater) : SEED_NONE;
			SeedPacketDrawSeed(&preview, static_cast<float>(std::clamp(mMouseX - 25, 0, BOARD_WIDTH - 50)),
				static_cast<float>(std::clamp(mMouseY - 30, 0, BOARD_HEIGHT - 60)),
				static_cast<SeedType>(slot.seed), imitater, 0, 0, 1.0f);
		}
	}
}

void CoopStageWidget::MouseMove(int x, int y)
{
	mMouseX = x;
	mMouseY = y;
	if (!mApp || !mApp->mRelay || mTrackDrag >= 0)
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

void CoopStageWidget::MouseDrag(int x, int y)
{
	MouseMove(x, y);
}

void CoopStageWidget::MouseDown(int x, int y, int theBtnNum, int theClickCount)
{
	Widget::MouseDown(x, y, theBtnNum, theClickCount);
	if (!mApp || !mApp->mRelay)
		return;
	auto& relay = *mApp->mRelay;
	MouseMove(x, y);
	const auto phase = relay.CoopPhase().value_or(RelayCoop::Phase::Loading);

	if (theBtnNum == 1 || theBtnNum < 0)
	{
		CancelTrackDrag();
		ClearSelection();
		mChooseImitater = false;
		return;
	}
	if (CoopHudView::MenuRect(*mApp).Contains(x, y))
	{
		mMenuOpen = !mMenuOpen;
		mRelayAugmentPage = -1;
		return;
	}
	if (mMenuOpen)
	{
		mMenuOpen = false;
		if (CoopMenuEntry(*mApp, 1).Contains(x, y))
			mApp->DoConfirmBackToMain();
		else if (phase == RelayCoop::Phase::Playing && CoopMenuEntry(*mApp, 0).Contains(x, y))
			relay.RequestCoopPause(!relay.CoopPause().paused);
		return;
	}
	const auto* team = CoopTeamMember(relay.GetRoom());
	if (team && (Board::HandleRelayAugmentClick(*mApp, mRelayAugmentPage, x, y, theClickCount, team->id) ||
		mRelayAugmentPage >= 0))
		return;

	const auto& hud = relay.CoopHud();
	const auto now = SDL_GetTicks();
	const bool introCoversSetup = IsSetupPhase(phase) && mLastCurrFrame && mLastCurrFrame->readySetPlant &&
		now - mLastCurrFrame->receivedAtMs < 1000;
	if (!hud || introCoversSetup || ShowTransmutation(now, phase))
		return;

	const auto layout = CoopHudView::GetLayout(*mApp, static_cast<int>(hud->slots.size()));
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
		else if (!hud->plantOptions.empty() && hud->voteRemainingMs > 0)
		{
			const int opt = CoopHudView::HitTestDraftOption(static_cast<int>(hud->plantOptions.size()), x, y);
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
			if (mChooseImitater)
				mChooseImitater = false;
			else
				send(InputAction::Ready, (hud->readyMask & 2) ? 0 : 1);
			return;
		}
		if (!mChooseImitater)
		{
			if (const auto* slot = CoopHudView::HitTestChoosingP2Bank(layout, *hud, x, y))
			{
				send(InputAction::RemoveCard, slot->seed);
				return;
			}
		}
		const int idx = CoopHudView::HitTestChoosingSeed(layout, *hud, x, y);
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

	const int hitSlot = CoopHudView::HitTestP2Slot(layout, *hud, x, y);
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
				mSelectionFirstSequence = relay.CoopNextCmdSequence();
			}
		}
		return;
	}

	if (!hud->butterCooldownTicks && CoopHudView::ToolRect(layout, 1).Contains(x, y))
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

	if (mLastCurrFrame && !mLastCurrFrame->hotspots.empty())
	{
		const RelayCoopFrame::HotspotEntry* best = nullptr;
		int64_t bestDistSq = INT64_MAX;
		for (const auto& h : mLastCurrFrame->hotspots)
		{
			const bool pickup = h.action == static_cast<uint8_t>(RelayCoop::InputAction::PickUp);
			if (!pickup && (mCursor.slotId != 255 || mCursor.tool != 0))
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
	if (mCursor.slotId == 255 && mCursor.tool == 0 && mLastCurrFrame && mLastCurrFrame->waterwayTracks &&
		ScreenToGrid(x, y, hasPool, hasRoof, col, row) &&
		col >= WaterwayTracks::FirstCol && col < WaterwayTracks::FirstCol + 2)
	{
		using RelayCoop::InputAction;
		const int index = col - WaterwayTracks::FirstCol;
		const auto& track = (*mLastCurrFrame->waterwayTracks)[index];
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

void CoopStageWidget::MouseUp(int x, int y, int theBtnNum, int theClickCount)
{
	Widget::MouseUp(x, y, theBtnNum, theClickCount);
	if (mTrackDrag < 0)
		return;
	if (std::abs(y - mTrackStartY) <= WaterwayTracks::DragThreshold ||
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

void CoopStageWidget::KeyDown(KeyCode theKey)
{
	if (theKey == KEYCODE_ESCAPE)
	{
		if (mMenuOpen)
			mMenuOpen = false;
		else if (mRelayAugmentPage >= 0)
			mRelayAugmentPage = -1;
		else if (mChooseImitater)
			mChooseImitater = false;
		else if (mAimingCannonId != 0 || mCursor.slotId != 255 || mCursor.tool != 0)
			ClearSelection();
		else if (mApp)
			mApp->DoConfirmBackToMain();
	}
}
