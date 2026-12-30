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
#include "../Board.h"
#include "../System/RelayClient.h"
#include "../System/RelayCoop.h"
#include "../System/PlantStatusView.h"
#include "../System/RelayPerks.h"
#include "../System/RelaySpectatorView.h"

#include <cstdint>
#include <deque>
#include <memory>
#include <string>
#include <array>

class LawnApp;
class MessageWidget;

class CoopStageWidget : public Sexy::Widget
{
public:
	struct ObserverOverlayLayout
	{
		Board::TeammateAvatarLayout avatars;
		Sexy::Rect viewport;
		Sexy::Rect safe;
		Sexy::Rect leaveRect;
		Sexy::Rect statusBarRect;

		static ObserverOverlayLayout Compute(const Sexy::Rect& viewport, const Sexy::Rect& safe,
			int memberCount, int leaveWidth, int bankBottom);
		Sexy::Rect ComputeStatusBarRect(bool choosingOverlay, int loadoutSlots, int textWidth) const;
	};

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
	~CoopStageWidget() override;
	bool ObserverControlAt(int x, int y) const;
	bool CanHoverCollectCoinAt(int x, int y) const;
	bool ChatMenuOpen() const { return mMenuOpen; }

	void Update() override;
	void Draw(Sexy::Graphics* g) override;
	bool WantsWideMouse(int x, int y) override;
	void MouseMove(int x, int y) override;
	void MouseDrag(int x, int y) override;
	void MouseDown(int x, int y, int theBtnNum, int theClickCount) override;
	void MouseUp(int x, int y, int theBtnNum, int theClickCount) override;
	void MouseWheel(int theDelta) override;
	void KeyDown(Sexy::KeyCode theKey, bool theIsRepeat) override;
	void CancelTrackDrag();
	void MouseLeave() override;
	void LostFocus() override;
	bool SendCoopImitaterChoice(SeedType theImitaterType);
	static int CoopP2GiftBaseCost(const RelayCoop::DualHudState& hud, const RelayCoop::SlotState& slot);
	static Sexy::Rect ComputeCoopSpectatorGiftButtonRect(const Sexy::Rect& viewport, const Sexy::Rect& safe,
		int buttonWidth, int buttonHeight, int bankBottom);
	static Sexy::Rect ComputeCoopSpectatorWatchingBarRect(const Sexy::Rect& viewport, const Sexy::Rect& safe,
		const Sexy::Rect& giftButtonRect, int bankBottom);
	static std::string FormatObserverStatusMessage(LawnApp& app, RelayClient::SpectatorStatus status);
	static bool ShouldAppendObserverLiveStatus(char phase, RelayClient::SpectatorStatus status,
		bool hasSnapshot, bool hasV2View, bool hasIntro);

private:
	void DrawObserver(Sexy::Graphics* g);
	bool CanInspectReplica(int x, int y) const;
	enum class InspectPass { Update, Badges, Card };
	void ReplicaInspect(Sexy::Graphics* g, InspectPass pass);
	PlantStatusView::RemoteHover mReplicaHover;
	bool mMenuOpen = false;
	bool ScreenToGrid(int x, int y, bool hasPool, bool hasRoof, uint8_t& outCol, uint8_t& outRow) const;
	void ShowNotice(const std::string& text);
	void ClearSelection();
	void ClearSpectatorGiftState();
	bool HasFreshBattleFrame() const;
	void SelectSeedSlot(const RelayCoop::SlotState& slot);
	void ToggleButter(const RelayCoop::DualHudState& hud);
	bool DrawButterCursor(RelayCoop::Phase phase) const;
	bool ShowTransmutation(uint64_t now, RelayCoop::Phase phase) const;
	bool ShowEnemyHexVote(RelayCoop::Phase phase) const;
	void TrySwipeCollectCoin(int x, int y);

	LawnApp* mApp = nullptr;
	RelayCoopFrame::SwipeCollectLimiter mSwipeLimiter;
	RelayCoop::CursorState mCursor;
	uint32_t mDropCardId = 0;
	SeedType mDropCardSeed = SEED_NONE;
	SeedType mDropCardImitater = SEED_NONE;
	uint64_t mSelectionFirstSequence = 0;
	uint64_t mRefreshSequence = 0;
	uint64_t mReadySetPlantAudioEpoch = 0;
	uint64_t mTransmutationMatch = 0;
	uint64_t mTransmutationStartedAt = 0;
	int mTransmutationRound = 0;
	const RelayPerkDefinition* mTransmutationSelected = nullptr;
	RelayPerkQuality mTransmutationQuality = RelayPerkQuality::None;
	std::array<RelayPerkState::HeldPerk, 2> mTransmutationRewards{};
	size_t mTransmutationRewardCount = 0;
	bool mExtensionPage = false;
	uint32_t mAimingCannonId = 0;
	uint32_t mAimingFrameSeq = 0;
	int mRelayAugmentPage = -1;
	char mInspectPhase = 0;
	bool mWeatherBadgeVisible = false;
	int mMouseX = -1;
	int mMouseY = -1;
	int mTrackDrag = -1;
	int mTrackStartY = 0;
	uint64_t mTrackStartMs = 0;
	RelayCoop::GiftQuote mSpectatorGiftQuote{};
	int mSpectatorGiftSlot = -1;
	int mSpectatorGiftView = 0;
	int mSpectatorGiftX = 0, mSpectatorGiftY = 0;
	bool mSpectatorGiftDragged = false;
	int mOutOfMoneyCounter = 0;
	std::deque<PendingGhost> mPendingGhosts;
	RelayCoopFrame::FrameMatchCache mMatchCache;
	std::unique_ptr<MessageWidget> mHugeWaveWarning;
	PlantStatusView::RemoteState mPlantStatus;
	std::string mNotice;
	uint64_t mNoticeUntilMs = 0;
};
