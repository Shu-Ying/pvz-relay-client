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

#ifndef __SEEDCHOOSERSCREEN_H__
#define __SEEDCHOOSERSCREEN_H__

#include "../../ConstEnums.h"
#include "../../PvzpLib/PvzpCommon.h"
#include "../System/RelayClient.h"
#include "widget/Widget.h"
#include <array>
#include <deque>
#include <tuple>
#include <memory>
#include <string>
#include <utility>
#include <vector>
using namespace Sexy;

class Board;
class LawnApp;
class GameButton;
class ToolTipWidget;
namespace Sexy
{
	class MTRand;
}

class ChosenSeed
{
public:
	int                     mX;
	int                     mY;
	int                     mTimeStartMotion;
	int                     mTimeEndMotion;
	int                     mStartX;
	int                     mStartY;
	int                     mEndX;
	int                     mEndY;
	SeedType                mSeedType;
	ChosenSeedState         mSeedState;
	int                     mSeedIndexInBank;
	bool                    mRefreshing;
	int                     mRefreshCounter;
	SeedType                mImitaterType;
	bool                    mCrazyDavePicked;
};

class SeedChooserScreen : public Widget
{
private:
	enum
	{
		SeedChooserScreen_Start = 100,
		SeedChooserScreen_Random = 101,
		SeedChooserScreen_ViewLawn = 102,
		SeedChooserScreen_Almanac = 103,
		SeedChooserScreen_Menu = 104,
		SeedChooserScreen_Store = 105,
		SeedChooserScreen_Imitater = 106
	};
	enum class RelayOpeningStage { Perk, Plant, EnemyVote, Equip, Ready };
	RelayOpeningStage mRelayOpeningStage = RelayOpeningStage::Plant;
	std::array<const RelayPerkDefinition*, 3> mRelayPerkOptions{};
	std::array<const RelayPerkDefinition*, 3> mRelayPerkReplacements{};
	std::array<std::array<const RelayPerkDefinition*, 3>, 3> mRelayPerkTierReplacements{};
	std::array<RelayClient::HexSlotState, 3> mRelayPerkSlots{};
	std::array<float, 3> mRelayPerkPurifiedTimers{};
	std::array<float, 3> mRelayPerkPromotedTimers{};
	int mRelaySelectedSlot = -1;
	bool mRelayPerkRerollPending = false;
	uint64_t mRelayPerkRerollRevision = 0;
	int mRelayPerkRerollSlot = -1;
	std::array<std::string, 3> mRelayPerkRerollCandidates{};
	uint64_t mRelayPerkRerollSendAt = 0;
	std::array<SeedType, 3> mRelayPlantOptions{};
	uint64_t mRelayPlantPreviewSendAt = 0;
	void SyncRelayPlantPreview();
	std::vector<const RelayPerkDefinition*> mRelayPerkPool;
	const RelayPerkDefinition* mRelaySelectedPerk = nullptr;
	RelayPerkQuality mRelayPerkQuality = RelayPerkQuality::None;
	int mRelayAugmentPage = -1;
	bool mRelayCancelReadyPending = false;
	uint64_t mRelayDraftRevision = 0, mRelayPerkRefreshes = 0, mRelayDraftSendAt = 0;
	int mRelayAugmentRound = 1;
	int mRelayPlantPicksTotal = 0;
	int mRelayPlantPicksRemaining = 0;
	uint64_t mRelayWatchedMember = 0;
	uint64_t mRelayLoadoutSendAt = 0;
	std::deque<std::tuple<int, uint64_t, std::string>> mRelayDraftPending;
	std::vector<RelayPerkState::HeldPerk> mTransmutationRewards;
	int mTransmutationTicks = 0;
	std::vector<SeedType> mRelayPlantPool;
	std::vector<SeedType> mRelayOwnedSeeds;
	SeedType mRelayLockedSeed = SEED_NONE;
	void PlaceRelayLockedSeed();
	void RefreshBottomlessPocket();
	int mRelayPressedOption = -1;
	std::array<unsigned, 3> mRelayPlantRefreshCounts{}, mRelayPerkRefreshCounts{};
	bool mRelayRefreshSaveFailed = false;
	bool mRelayStageInfoTooltipPinned = false;
	int mRelayOpenStatWing = 0;
#ifndef NDEBUG
	int mDebugDraftPreviewMode = 0; // 0=live, 1=plant score preview, 2=hex 4-state (amp/polluted/pact), 3=hex (clean/polluted/pact)
#endif

	void InitRelayOpening();
	void BeginRelayAugment();
	void FinishRelayAugment(RelayClient::AugmentStatus theStatus);
	void QueueRelayAugment(RelayClient::AugmentStatus theStatus);
	void SyncRelayAugment();
	const RelayClient::AugmentDraft* RelayAugmentFor(int theSeat, int theRound = -1) const;
	const RelayPerkDefinition* RollRelayAugment(int theReplaceIndex) const;
	const RelayPerkDefinition* RollRelayAugmentForTier(RelayPerkQuality theQuality) const;
	void RollRelayAugmentReplacements();
	int GetRelayOpeningRefreshSunCost(int theIndex) const;
	void DrawRelayAugmentObserver(Graphics* g);
	const RelayClient::RoomMember* RelayWatchedMember() const;
	Rect RelayObserverBackRect() const;
	bool HandleRelayAugmentObserver(int x, int y);
	void SyncRelayLoadoutPreview();
	void DrawRelaySetupAvatars(Graphics* g);
	uint64_t RelaySetupMemberAt(int x, int y) const;
	void DrawRelayWatchedLoadout(Graphics* g, const RelayClient::RoomMember& theMember);
	void AddRelayOpeningPlant(SeedType theSeed);
	uint64_t mEnemyHexNextReady = 0;
	uint64_t mEnemyHexConfirmUntil = 0;
	uint64_t mEnemyHexLoadoutFadeUntil = 0;
	int mEnemyHexLocalVote = -1;
	void DrawEnemyHexVote(Sexy::Graphics* g);
	void DrawEnemyHexLoadoutFade(Sexy::Graphics* g);
	void CastEnemyHexVote(int theCard);
	void BeginRelayLoadout();
	bool CanConfirmRelayLoadout() const;
	void ShowRelayReady();
	void ReopenRelayLoadout();
	bool CanCancelRelayReady() const;
	bool HasRelayAugmentButton() const;
	bool IsRelayDraft() const;
	std::string GetRelayOpeningStatus() const;
	void DrawRelayOpening(Graphics* g);
	void DrawTransmutation(Graphics* g);
	void AdvanceRelayAugment();
	int RelayOpeningOptionCount() const;
	int RelayOpeningHitTest(int x, int y) const;
	void ChooseRelayOpeningOption(int theOption);
	bool CanChooseRelayOpeningOption() const;
	bool HasRelayOpeningRefresh() const;
	bool HasRelayOpeningReplacement(int theIndex = -1) const;
	int GetRelayOpeningRefreshCost(int theIndex) const;
	int                     mLastSyncedStageSun = -1;
	void SyncScoreModeStageSun();
	void RefreshRelayOpeningOption(int theIndex);
	void ReplaceRelayOpeningOption(int theIndex, bool theFreeReroll = false);

	struct SoloHexDockLayout
	{
		bool visible = false;
		bool collapsed = false;
		bool canExpand = false;
		Sexy::Rect dock;
		Sexy::Rect toggleBtn;
		Sexy::Rect editBtn;
		Sexy::Rect collapseBtn;
		Sexy::Rect slots[5];
	};
	bool mSoloHexDockUserCollapsed = false;
	bool ShouldShowSoloHexDock() const;
	SoloHexDockLayout ComputeSoloHexDockLayout() const;
	void DrawSoloHexDock(Graphics* g);
	bool HandleSoloHexDockMouseDown(int x, int y);
	bool IsMouseOverSoloHexDock(int x, int y) const;

public:
	void SyncSoloHexWarehouseLoadout();
	void ReportCloudLoadout();
	bool HasSeedForChooser(SeedType theSeedType) const;

	std::unique_ptr<GameButton> mStartButton;
	std::unique_ptr<GameButton> mRandomButton;
	std::unique_ptr<GameButton> mViewLawnButton;
	std::unique_ptr<GameButton> mStoreButton;
	std::unique_ptr<GameButton> mAlmanacButton;
	std::unique_ptr<GameButton> mMenuButton;
	std::unique_ptr<GameButton> mImitaterButton;
	ChosenSeed              mChosenSeeds[NUM_SEED_TYPES];
	LawnApp*                mApp;
	Board*                  mBoard;
	int                     mNumSeedsToChoose;
	int                     mSeedChooserAge;
	bool                    mExtensionPage = false;
	bool                    mWatchExtensionPage = false;
	int                     mSeedsInFlight;
	int                     mSeedsInBank;
	std::unique_ptr<ToolTipWidget> mToolTip;
	int                     mToolTipSeed;
	int                     mLastMouseX;
	int                     mLastMouseY;
	SeedChooserState        mChooseState;
	int                     mViewLawnTime;

public:
	SeedChooserScreen();
	~SeedChooserScreen() override;

	static int   PickFromWeightedArrayUsingSpecialRandSeed(PvzpWeightedArray* theArray, int theCount, MTRand& theLevelRNG);
	void                    CrazyDavePickSeeds();
	bool                    Has7Rows();
	void                    GetSeedPositionInChooser(int theIndex, int& x, int& y);
	void         GetSeedPositionInBank(int theIndex, int& x, int& y);
	unsigned int SeedNotRecommendedToPick(SeedType theSeedType);
	bool         SeedNotAllowedToPick(SeedType theSeedType);
	bool         SeedNotAllowedDuringTrial(SeedType theSeedType);
	void                    Draw(Graphics* g) override;
	bool                    WantsWideMouse(int x, int y) override;
	void                    UpdateTopHudLayout();
	int                     mMenuSlideOffset = 0;
	bool                    IsWatchingRelaySetup() const { return mRelayWatchedMember != 0; }
	bool                    IsRelayAugmentOverviewOpen() const { return mRelayAugmentPage >= 0; }
	RelayCoop::Result       ApplyCoopPerkVote(std::string_view thePayload);
	RelayCoop::Result       ApplyCoopLoadoutInput(std::string_view thePayload);
	Sexy::Rect              ImitaterRect() const;
	static Sexy::Rect       RelaySeedRect(SeedType theSeed);
	static Sexy::Rect       RelayDraftCardRect(int theWidth, int theCount, int theIndex);
	static void             DrawRelayDraftPanel(Graphics* g, int theWidth, const std::string& theTitle);
	static void             DrawEnemyHexVotePanel(Graphics* g, LawnApp& app, int width, int height, int mouseX, int mouseY,
		int localVote = -1, uint64_t confirmUntil = 0);
	static void             DrawEnemyHexVotePanel(Graphics* g, LawnApp& app, const RelayClient::RoomInfo& room,
		int width, int height, int mouseX, int mouseY, int localVote = -1, uint64_t confirmUntil = 0);
	bool                    HasExtensionPage() const;
	static Sexy::Rect       PageButton(int offset) { return Sexy::Rect(offset + 318, 84, 125, 34); }
	static void             DrawPageButton(LawnApp& app, Sexy::Graphics* g, int offset, bool extension);
	static void             DrawSeedChooserBackground(Graphics* g, bool theHasImitater, uint8_t theTrophyTier = 0);
	static void             DrawRelayWatchedLoadoutReadOnly(Graphics* g, LawnApp& app, const RelayClient::RoomMember& theMember, bool extensionPage = false);
	static void             DrawRelayObserverChoosingOverlay(Graphics* g, LawnApp& app, const RelayClient::RoomMember& theMember, int width);
	static void             DrawTransmutationCards(Graphics* g, LawnApp& app, int width,
		const RelayPerkDefinition& selected, RelayPerkQuality quality,
		std::span<const RelayPerkState::HeldPerk> rewards, int ticks);
	static constexpr int TransmutationAnimationTicks = 42;
	static void             DrawRelayAugmentCard(Graphics* g, LawnApp* theApp, const Sexy::Rect& theRect,
		const RelayPerkDefinition& thePerk, RelayPerkQuality theQuality, bool theHovered, bool theMarked, bool transformed = false);
	uint32_t                CoopVoteRevision() const;
	static Sexy::Rect       RelayRefreshButtonRect(int theWidth, int theCount, int theIndex);
	void                    StartCoopDraftClock();
	RelayCoop::Result       ApplyCoopOpeningRefresh(std::string_view thePayload);
	RelayCoop::Result       ApplyCoopOpeningPlant(std::string_view thePayload);
	void                    FillCoopVoteHud(RelayCoop::DualHudState& theHud) const;
	void                    FillCoopLoadoutHud(RelayCoop::DualHudState& theHud);
	bool                    IsRelayDraftOpen() const
	{
		return mMouseVisible && (mRelayOpeningStage == RelayOpeningStage::Perk || mRelayOpeningStage == RelayOpeningStage::Plant ||
			mRelayOpeningStage == RelayOpeningStage::EnemyVote);
	}
	void                    UpdateViewLawn();
	uint32_t                mCoopVoteRevision = 0;
	uint64_t                mCoopVoteDeadline = 0;
	std::array<int, 2>      mCoopVotes{-1, -1};
	void                    ResolveCoopVote(bool theDeadline);
	uint32_t                mCoopLoadoutRevision = 0;
	uint32_t                mCoopLoadoutStartRevision = 0;
	uint8_t                 mCoopReadyMask = 0;
	int                     CoopFreeSlot(int theOperator);
	bool                    CoopCanReady(int theOperator) const;
	RelayCoop::Result       ChooseCoopCard(SeedType theSeed, SeedType theImitater, int theOperator);
	RelayCoop::Result       RemoveCoopCard(SeedType theSeed, int theOperator);
	void                    ConfirmCoopLoadout();
	void                    LandFlyingSeed(ChosenSeed& theChosenSeed);
	void                    UpdateCursor();
	void                    Update() override;
	bool         DisplayRepickWarningDialog(const char* theMessage);
	bool                    FlyersAreComming();
	bool                    FlyProtectionCurrentlyPlanted();
	bool                    CheckSeedUpgrade(SeedType theSeedTypeTo, SeedType theSeedTypeFrom);
	void                    OnStartButton();
	void                    PickRandomSeeds();
	virtual void            ButtonDepress(int theId);
	SeedType                SeedHitTest(int x, int y);
	SeedType                FindSeedInBank(int theIndexInBank);
	void         EnableStartButton(bool theEnabled);
	void                    ClickedSeedInBank(ChosenSeed& theChosenSeed);
	bool                    ClickedSeedInChooser(ChosenSeed& theChosenSeed);
	void                    ShowToolTip();
	void         RemoveToolTip();
	void         CancelLawnView();
	void                    MouseMove(int x, int y) override;
	void                    MouseDrag(int x, int y) override;
	void                    MouseUp(int x, int y, int theClickCount) override;
	void                    UpdateImitaterButton();
	void                    MouseDown(int x, int y, int theClickCount) override;
	void                    MouseWheel(int theDelta) override;
	bool         PickedPlantType(SeedType theSeedType);
	void                    CloseSeedChooser();
	void                    KeyDown(KeyCode theKey) override;
	void                    KeyDown(KeyCode theKey, bool theIsRepeat) override;
	void                    KeyChar(char theChar) override;
	void                    UpdateAfterPurchase();
};

#endif
