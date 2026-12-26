#pragma once

#include "RelayCloudSaveLayout.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace RelayDraftUi
{
using Box = RelayCloudSaveLayout::Box;

enum class DraftGameMode
{
	Race = 0,
	Score = 1,
};

enum class HexSlotFrameState
{
	CleanNormal = 0,
	PollutedNormal = 1,
	AmplifiedLocked = 2,
	PactLocked = 3,
};

struct DraftHeaderContext
{
	DraftGameMode mMode = DraftGameMode::Race;
	int mQueueCurrent = 1;
	int mQueueTotal = 1;
	int mPendingHexCount = 0;
	bool mIsYetiBonusHex = false;
	std::string mStageInfoText;
	int mCoinBalance = 0; // Display coin value (e.g., 5130 for $5,130)
	bool mShowStageSun = false;
	int mStageSunBalance = 0;
};

struct DraftRefreshSlotState
{
	bool mVisible = false;
	bool mEnabled = false;
	int mCoinCost = 0; // Display coin cost (e.g., 200 for $200)
	bool mUseDualSunCost = false;
	int mSunCost = 5;
	int mBaseSunCost = 5;
	bool mCoinInsufficient = false;
	bool mSunInsufficient = false;
	bool mShowInheritedPriceTag = false;
	bool mExhausted = false;
	int mFreeRerollCharges = 0;
	int mFreeRerollMax = 2;

	void SyncDerivedFlags(int coinBalance, int stageSunBalance, bool isPlantPage, bool canInteract = true)
	{
		if (!mVisible)
		{
			mEnabled = false;
			mCoinInsufficient = false;
			mSunInsufficient = false;
			mShowInheritedPriceTag = false;
			return;
		}
		if (!mExhausted && mFreeRerollCharges > 0)
		{
			mCoinInsufficient = false;
			mSunInsufficient = false;
			mShowInheritedPriceTag = false;
			mEnabled = canInteract;
			return;
		}
		mCoinInsufficient = !mExhausted && coinBalance < mCoinCost;
		mSunInsufficient = !mExhausted && mUseDualSunCost && stageSunBalance < mSunCost;
		mShowInheritedPriceTag = isPlantPage && mUseDualSunCost && mSunCost > mBaseSunCost;
		mEnabled = canInteract && !mExhausted && !mCoinInsufficient && !mSunInsufficient;
	}
};

struct PlantSlotUiState
{
	int mSeedType = -1;
	bool mIsPurpleUpgrade = false;
	std::string mDisplayName;
	int mSunCost = 0;
	std::string mSunCostLabel;
	std::string mCooldownLabel;
	std::string mSummaryDesc; // 0-star core mechanic & mod summary only (never 1-3 star preview)
	DraftRefreshSlotState mRefresh;
};

struct HexSlotUiState
{
	HexSlotFrameState mFrameState = HexSlotFrameState::CleanNormal;
	int mTier = 1;           // 1=Silver, 2=Gold, 3=Prismatic
	int mNextRerollGuarantee = 0;
	int mPromotionSteps = 0; // 0=none, 1=single promotion, 2=double promotion to prismatic
	bool mIsTransmutation = false;
	bool mFromTransmutation = false;
	std::string mPerkId;
	std::string mDisplayTitle;
	std::string mPositiveDesc;
	bool mHasPollution = false;
	int mPollutionTier = 0; // 1/2/3; locked 1:1 with card tier on polluted transmutation
	std::string mPollutionId;
	std::string mPollutionText;
	float mJustPurifiedTimer = 0.0f; // 0.45s purification flash countdown
	float mJustPromotedTimer = 0.0f; // 0.50s promotion burst countdown
	DraftRefreshSlotState mRefresh;

	constexpr bool UsesSplitCompartment() const
	{
		return mFrameState == HexSlotFrameState::PollutedNormal ||
			mFrameState == HexSlotFrameState::PactLocked;
	}

	constexpr bool IsLockedBase() const
	{
		return mFrameState == HexSlotFrameState::AmplifiedLocked ||
			mFrameState == HexSlotFrameState::PactLocked;
	}

	constexpr bool ShowsTransmutationPollutionLockHint() const
	{
		return UsesSplitCompartment() && mIsTransmutation && mHasPollution;
	}
};

struct PlantDraftViewModel
{
	DraftHeaderContext mHeader;
	std::string mTitle;
	int mOptionCount = 0;
	std::array<PlantSlotUiState, 3> mSlots{};
	std::string mStatusNotice;
	bool mNoticeIsError = false;
	bool mInteractive = true;
	bool mShowCoopCountdown = false;
	int mCoopCountdownSeconds = 0;
	float mCoopCountdownRatio = 0.0f;
	std::string mCoopCountdownLabel;
	bool mShowCoopVotes = false;
	std::array<int, 2> mCoopVotes{-1, -1};
	std::string mFooterCaption;
};

struct HexDraftStatMechItem
{
	std::string mId;
	std::string mName;
	std::string mDesc;
	int mTier = 3;
};

struct HexDraftStatsState
{
	// Ally 6 global regular stats (excluding single-plant Almanac stars)
	int mHealthBonusPct = 0;
	int mDamageBonusPct = 0;
	int mAttackSpeedPct = 0;
	int mCritChancePct = 0;
	double mCooldownRemainingRatio = 1.0; // Product of (1 - seatReduction) * prod(1 - hasteCd)
	int mElementStrengthPct = 0;
	bool mHasCriticalRhythm = false;
	// Independent Sunflower Trophy final-damage multiplier (outer multiplier, separate from global additive pool)
	int mSunflowerFinalDmgPct = 0;
	int mSunflowerSelfTier = 0;

	// Zombie Caliber-A unified 5 numeric stats: [0]=hp, [1]=armor, [2]=speed, [3]=bite, [4]=elemResist
	std::array<int, 5> mZombieStats{};
	std::array<int, 5> mZombieCaps{100, 100, 36, 120, 60};
	// Multiplicative damage-reduction corruption affixes (in basis points, 100 bp = 1%)
	int mGlobalDrBp = 0;
	int mGlobalDrCapBp = 2500;
	int mExplosiveResistBp = 0;
	int mExplosiveResistCapBp = 5500;
	int mOpeningSunPenalty = 0;
	int mOpeningSunCap = 125;
	int mSupplyShortagePenalty = 0;
	int mSupplyShortageCap = 300;
	std::vector<HexDraftStatMechItem> mActiveMechs;
	bool mStatsPartialUnavailable = false;
	bool mHasStageSun = false;

	// Viewport & HUD avoidance bounds (logical coordinates)
	int mVisibleLeftX = 0;
	int mVisibleRightX = 800;
	int mTopSafeY = 132;
	int mBottomSafeY = 532;

	// Narrow-screen collapsed drawer state: 0 = none, 1 = ally, 2 = zombie
	int mOpenCollapsedWing = 0;
};

struct DraftStatWingsLayout
{
	bool expanded = false;
	Box leftWing;
	Box rightWing;
	Box leftToggleBtn;
	Box rightToggleBtn;
	Box leftToggleHitBtn;
	Box rightToggleHitBtn;
};

struct HexDraftViewModel
{
	DraftHeaderContext mHeader;
	std::string mTitle;
	int mOptionCount = 0;
	std::array<HexSlotUiState, 3> mSlots{};
	bool mShowSkipButton = true;
	std::string mSkipLabel;
	bool mSkipEnabled = true;
	std::string mStatusNotice;
	bool mNoticeIsError = false;
	bool mInteractive = true;
	bool mShowCoopCountdown = false;
	int mCoopCountdownSeconds = 0;
	float mCoopCountdownRatio = 0.0f;
	std::string mCoopCountdownLabel;
	bool mShowCoopVotes = false;
	std::array<int, 2> mCoopVotes{-1, -1};
	bool mLowFxMode = false;
	std::string mFooterCaption;
	bool mShowStatPanels = false;
	HexDraftStatsState mStats;
};

struct PlantSlotBoxes
{
	Box card;
	Box artSlot;
	Box nameBox;
	Box pillsRow;
	Box descBox;
	Box refreshBtn;
	Box inheritedTag;
};

struct PlantDraftLayout
{
	Box panel;
	Box titleBox;
	Box infoBar;
	Box noticeBox;
	int optionCount = 0;
	std::array<PlantSlotBoxes, 3> slots{};
	int coopCountdownY = 0;
};

struct HexSlotBoxes
{
	Box card;
	Box promoBanner;
	Box innerBody;
	// Clean single-compartment geometry
	Box singleTierPill;
	Box singleTitleBox;
	Box singleDescBox;
	// 62% / 38% hard-isolated dual-compartment geometry
	Box splitPositiveZone;
	Box splitTierPill;
	Box splitTitleBox;
	Box splitPositiveDesc;
	Box splitDivider;
	Box splitPollutionZone;
	Box splitPollutionPill;
	Box splitPollutionDesc;
	Box splitTransmuteHint;
	// Independent refresh button & Mode A lock pill
	Box refreshBtn;
	Box lockPill;
};

struct HexDraftLayout
{
	Box panel;
	Box titleBox;
	Box infoBar;
	Box skipBtn;
	Box noticeBox;
	int optionCount = 0;
	std::array<HexSlotBoxes, 3> slots{};
	int coopCountdownY = 0;
};

inline constexpr int kLogicalWidth = 800;
inline constexpr int kLogicalHeight = 600;
inline constexpr int kMinTouchButtonHeight = 34;

inline constexpr int kNarrowHeaderPadX = 6;
inline constexpr int kNarrowHeaderGap = 4;
inline constexpr int kNarrowLeftPillMaxW = 152;
inline constexpr int kNarrowSunPillMaxW = 104;
inline constexpr int kNarrowCoinPillMaxW = 118;
inline constexpr int kNarrowRaceCoinPillMaxW = 126;
inline constexpr int kNarrowToggleClearance = 6;
inline constexpr int kNarrowLeftReservedW = kNarrowHeaderPadX + kNarrowLeftPillMaxW + kNarrowToggleClearance; // 164
inline constexpr int kNarrowRightReservedScoreW = kNarrowHeaderPadX + kNarrowSunPillMaxW + kNarrowHeaderGap + kNarrowCoinPillMaxW + kNarrowToggleClearance; // 238
inline constexpr int kNarrowRightReservedRaceW = kNarrowHeaderPadX + kNarrowRaceCoinPillMaxW + kNarrowToggleClearance; // 138

inline constexpr bool ShouldShowZombieDrRow(int contentH, int curBp, bool isPreview) noexcept
{
	return contentH >= 200 || curBp > 0 || isPreview;
}

inline PlantDraftLayout ComputePlantDraftLayout(int logicalWidth, int optionCount)
{
	PlantDraftLayout out;
	constexpr int panelW = 656;
	constexpr int panelH = 452;
	constexpr int padX = 26;
	constexpr int cardW = 194;
	constexpr int cardH = 262;
	constexpr int cardGap = 11;
	constexpr int btnH = 40;
	constexpr int cardToBtnGap = 14;

	const int count = std::clamp(optionCount, 0, 3);
	out.optionCount = count;
	const int panelX = (logicalWidth - panelW) / 2;
	constexpr int panelY = 74;
	out.panel = {panelX, panelY, panelW, panelH};
	// Aligned directly with the measured top gold plaque face of draft_panel_frame.png.
	out.titleBox = {panelX + (panelW - 220) / 2, panelY + 18, 220, 28};
	out.infoBar = {panelX + padX, panelY + 62, panelW - padX * 2, 30};

	const int cardY = out.infoBar.Bottom() + 8;
	const int rowW = count > 0 ? (count * cardW + (count - 1) * cardGap) : 0;
	const int startX = panelX + (panelW - rowW) / 2;
	const int btnY = cardY + cardH + cardToBtnGap;

	for (int i = 0; i < count; ++i)
	{
		PlantSlotBoxes& s = out.slots[static_cast<std::size_t>(i)];
		const int cx = startX + i * (cardW + cardGap);
		s.card = {cx, cardY, cardW, cardH};
		// Aligned to measured plant_card_bg.png normalized zones:
		// upper square recess x=[0.22..0.78], y=[0.125..0.495]
		s.artSlot = {cx + 42, cardY + 33, 110, 97};
		// middle horizontal raised stone name bar x=[0.18..0.82], y=[0.576..0.644] (center 0.610)
		s.nameBox = {cx + 30, cardY + 150, cardW - 60, 20};
		// lower dark slate recess x=[0.11..0.89], y=[0.675..0.915]
		s.pillsRow = {cx + 22, cardY + 179, cardW - 44, 19};
		s.descBox = {cx + 21, cardY + 200, cardW - 42, 41};
		s.refreshBtn = {cx, btnY, cardW, btnH};
		s.inheritedTag = {cx + (cardW - 68) / 2, btnY - 12, 68, 16};
	}

	out.noticeBox = {panelX + padX, btnY + btnH + 2, panelW - padX * 2, std::max(14, out.panel.Bottom() - (btnY + btnH + 4))};
	out.coopCountdownY = out.panel.Bottom() + 8;
	return out;
}

inline HexDraftLayout ComputeHexDraftLayout(int logicalWidth, int optionCount)
{
	HexDraftLayout out;
	constexpr int panelW = 664;
	constexpr int panelH = 514;
	constexpr int padX = 24;
	constexpr int cardW = 198;
	constexpr int cardH = 294;
	constexpr int cardGap = 11;
	constexpr int promoH = 20;
	constexpr int btnH = 38;
	constexpr int cardToBtnGap = 18;
	constexpr int skipW = 136;
	constexpr int skipH = 34;

	const int count = std::clamp(optionCount, 0, 3);
	out.optionCount = count;
	const int panelX = (logicalWidth - panelW) / 2;
	constexpr int panelY = 44;
	out.panel = {panelX, panelY, panelW, panelH};
	// Aligned directly with the measured top gold plaque face of draft_panel_frame.png;
	// panel [44..558] stays clear of top HUD and bottom setup avatars at y=560.
	out.titleBox = {panelX + (panelW - 220) / 2, panelY + 18, 220, 28};
	out.infoBar = {panelX + padX, panelY + 60, panelW - padX * 2, 30};

	const int cardY = out.infoBar.Bottom() + 4;
	const int rowW = count > 0 ? (count * cardW + (count - 1) * cardGap) : 0;
	const int startX = panelX + (panelW - rowW) / 2;
	const int btnY = cardY + cardH + cardToBtnGap;

	for (int i = 0; i < count; ++i)
	{
		HexSlotBoxes& s = out.slots[static_cast<std::size_t>(i)];
		const int cx = startX + i * (cardW + cardGap);
		s.card = {cx, cardY, cardW, cardH};
		s.promoBanner = {cx + 12, cardY + 12, cardW - 24, promoH};
		// Safe inner reading region inside hand-painted borders (fallback + base geometry)
		s.innerBody = {cx + 20, cardY + 34, cardW - 40, cardH - 58};

		// Mode 1: Clean / Amplified single compartment (full inner height; content visually centered at 46%)
		s.singleTierPill = {s.innerBody.x + 8, s.innerBody.y + 8, s.innerBody.w - 16, 20};
		s.singleTitleBox = {s.innerBody.x + 4, s.innerBody.y + 34, s.innerBody.w - 8, 38};
		s.singleDescBox = {s.innerBody.x + 6, s.innerBody.y + 76, s.innerBody.w - 12, std::max(60, s.innerBody.h - 82)};

		// Mode 2: 58% / 40% hard-isolated dual compartment (upper positive + lower pollution tray)
		const int posH = s.innerBody.h * 58 / 100;
		const int polH = s.innerBody.h - posH - 4;
		s.splitPositiveZone = {s.innerBody.x, s.innerBody.y, s.innerBody.w, posH};
		s.splitTierPill = {s.splitPositiveZone.x + 8, s.splitPositiveZone.y + 2, s.splitPositiveZone.w - 16, 18};
		s.splitTitleBox = {s.splitPositiveZone.x + 2, s.splitPositiveZone.y + 22, s.splitPositiveZone.w - 4, 24};
		s.splitPositiveDesc = {s.splitPositiveZone.x + 4, s.splitPositiveZone.y + 48, s.splitPositiveZone.w - 8, std::max(40, posH - 50)};

		s.splitDivider = {s.innerBody.x + 2, s.splitPositiveZone.Bottom() + 1, s.innerBody.w - 4, 2};

		s.splitPollutionZone = {s.innerBody.x, s.splitDivider.Bottom() + 1, s.innerBody.w, polH};
		s.splitPollutionPill = {s.splitPollutionZone.x + 6, s.splitPollutionZone.y + 4, s.splitPollutionZone.w - 12, 16};
		s.splitPollutionDesc = {s.splitPollutionZone.x + 8, s.splitPollutionZone.y + 24, s.splitPollutionZone.w - 16, std::max(36, polH - 32)};
		s.splitTransmuteHint = {s.splitPollutionZone.x + 6, s.splitPollutionZone.Bottom() - 16, s.splitPollutionZone.w - 12, 14};

		s.refreshBtn = {cx, btnY, cardW, btnH};
		s.lockPill = {cx + (cardW - 84) / 2, btnY - 12, 84, 16};
	}

	const int skipY = btnY + btnH + 8;
	out.skipBtn = {panelX + (panelW - skipW) / 2, skipY, skipW, skipH};
	out.noticeBox = {panelX + padX, skipY, std::max(40, out.skipBtn.x - (panelX + padX) - 10), skipH};
	out.coopCountdownY = skipY + (skipH - 24) / 2;
	return out;
}

// Single coordinate source of truth for symmetric Ally (left) & Zombie (right) stat wings
// attached to any centered draft_panel_frame.png modal (Hex Draft or In-Game Hex Overview).
// Widescreen: strictly symmetric around modalPanel, avoiding top/right buttons and bottom-left chat.
// Narrow/4:3: collapses into two compact beveled toggle capsules centered INSIDE subtitleBar
// (never riding the top stone rim of draft_panel_frame.png), with mutually exclusive overlay drawers.
inline DraftStatWingsLayout ComputeStatWingsForModal(
	const Box& modalPanel,
	const Box& subtitleBar,
	int visibleLeftX,
	int visibleRightX,
	int topSafeY,
	int bottomSafeY,
	int subtitleLeftReservedW = 0,
	int subtitleRightReservedW = 0)
{
	DraftStatWingsLayout out;
	constexpr int kOuterSafeMargin = 8;
	constexpr int kWingGap = 10;
	constexpr int kMinWingWidth = 166;
	constexpr int kMaxWingWidth = 192;
	constexpr int kMinWingHeight = 280;
	constexpr int kMaxWingHeight = 340;

	const int availLeft = modalPanel.x - visibleLeftX - kOuterSafeMargin;
	const int availRight = visibleRightX - modalPanel.Right() - kOuterSafeMargin;
	const int minAvail = std::min(availLeft, availRight);

	const int clampedTop = std::max(modalPanel.y + 84, topSafeY);
	const int clampedBottom = std::min(modalPanel.Bottom(), bottomSafeY);
	const int availH = std::max(0, clampedBottom - clampedTop);

	if (minAvail >= kMinWingWidth + kWingGap && availH >= kMinWingHeight)
	{
		out.expanded = true;
		const int wingW = std::clamp(minAvail - kWingGap, kMinWingWidth, kMaxWingWidth);
		const int wingH = std::clamp(availH, kMinWingHeight, kMaxWingHeight);
		const int wingY = clampedTop + (availH - wingH) / 2;
		out.leftWing = {modalPanel.x - kWingGap - wingW, wingY, wingW, wingH};
		out.rightWing = {modalPanel.Right() + kWingGap, wingY, wingW, wingH};
		return out;
	}

	// Narrow screen / 4:3 collapsed drawer fallback: toggles sit cleanly inside subtitleBar
	out.expanded = false;
	const int freeLeft = subtitleBar.x + std::max(4, subtitleLeftReservedW);
	const int freeRight = subtitleBar.Right() - std::max(4, subtitleRightReservedW);
	const int freeW = std::max(140, freeRight - freeLeft);
	constexpr int toggleGap = 8;
	const int toggleW = std::clamp((freeW - toggleGap) / 2, 78, 98);
	const int toggleH = std::clamp(subtitleBar.h - 2, 26, 28);
	const int totalW = toggleW * 2 + toggleGap;
	const int startX = freeLeft + (freeW - totalW) / 2;
	const int toggleY = subtitleBar.y + (subtitleBar.h - toggleH) / 2;
	out.leftToggleBtn = {startX, toggleY, toggleW, toggleH};
	out.rightToggleBtn = {startX + toggleW + toggleGap, toggleY, toggleW, toggleH};
	const int hitTop = std::max(modalPanel.y + 48, toggleY - 3);
	const int hitBottom = std::min(subtitleBar.Bottom() + 3, toggleY + toggleH + 3);
	const int hitH = std::max(toggleH, hitBottom - hitTop);
	out.leftToggleHitBtn = {out.leftToggleBtn.x, hitTop, out.leftToggleBtn.w, hitH};
	out.rightToggleHitBtn = {out.rightToggleBtn.x, hitTop, out.rightToggleBtn.w, hitH};

	constexpr int drawerW = 192;
	const int drawerTop = std::max(subtitleBar.Bottom() + 6, modalPanel.y + 96);
	const int drawerBottom = std::min(modalPanel.Bottom() - 12, bottomSafeY);
	const int drawerH = std::clamp(drawerBottom - drawerTop, kMinWingHeight, kMaxWingHeight);
	const int drawerY = drawerTop + std::max(0, (drawerBottom - drawerTop - drawerH) / 2);
	out.leftWing = {modalPanel.x + 14, drawerY, drawerW, drawerH};
	out.rightWing = {modalPanel.Right() - 14 - drawerW, drawerY, drawerW, drawerH};
	return out;
}

inline DraftStatWingsLayout ComputeHexStatWingsLayout(
	const HexDraftLayout& hexLayout,
	int visibleLeftX,
	int visibleRightX,
	int topSafeY,
	int bottomSafeY,
	bool hasStageSun = false)
{
	return ComputeStatWingsForModal(
		hexLayout.panel,
		hexLayout.infoBar,
		visibleLeftX,
		visibleRightX,
		topSafeY,
		bottomSafeY,
		kNarrowLeftReservedW,
		hasStageSun ? kNarrowRightReservedScoreW : kNarrowRightReservedRaceW);
}

// Single coordinate source of truth for the Transmutation Result "Continue" button.
// Matches btn_refresh_normal.png's natural ~4.9:1 aspect (196x40) centered in the Hex modal footer band.
inline Box ComputeTransmutationContinueRect(int logicalWidth)
{
	const HexDraftLayout layout = ComputeHexDraftLayout(logicalWidth, 1);
	constexpr int btnW = 196;
	constexpr int btnH = 40;
	const int x = layout.panel.x + (layout.panel.w - btnW) / 2;
	const int y = std::min(layout.panel.Bottom() - btnH - 20, layout.skipBtn.y - 3);
	return {x, y, btnW, btnH};
}

// Smoothstep fade-in [0..0.2], peak [0.2..0.4], quadratic ease-out fade [0.4..1.0].
inline float EvalSparkleAlpha(float u)
{
	const float clamped = std::clamp(u, 0.0f, 1.0f);
	if (clamped < 0.2f)
	{
		const float t = clamped / 0.2f;
		return t * t * (3.0f - 2.0f * t);
	}
	if (clamped <= 0.4f)
		return 1.0f;
	const float t = (clamped - 0.4f) / 0.6f;
	const float inv = 1.0f - t;
	return inv * inv;
}

// Holds 1.0x size during [0..0.4], then converges smoothly to 0.25x over [0.4..1.0].
inline float EvalSparkleScale(float u)
{
	const float clamped = std::clamp(u, 0.0f, 1.0f);
	if (clamped <= 0.4f)
		return 1.0f;
	const float t = (clamped - 0.4f) / 0.6f;
	return 1.0f - 0.75f * t;
}

// Visually centers clean/amplified single-compartment hex content at the golden 46% mark
// of the inner reading box, clamped with safe padding so neither short nor long cards touch edges.
inline int ComputeCleanHexContentStartY(int innerY, int innerH, int blockHeight, int minPad = 6)
{
	if (innerH <= 0)
		return innerY;
	const int clampedPad = std::max(0, minPad);
	if (blockHeight >= innerH - clampedPad * 2)
		return innerY + clampedPad;
	const int goldenCenter = innerY + (innerH * 46) / 100;
	const int rawStart = goldenCenter - blockHeight / 2;
	const int minStart = innerY + clampedPad;
	const int maxStart = innerY + innerH - clampedPad - blockHeight;
	return std::clamp(rawStart, minStart, std::max(minStart, maxStart));
}

// Zero-heap fixed-pool sparkle particle engine shared by prismatic / amplified / pact cards & Mode A buttons.
enum class CardVfxPreset
{
	None = 0,
	Prismatic = 1,
	Amplified = 2,
	Pact = 3,
};

struct CardVfxParticle
{
	bool mActive = false;
	float mX = 0.0f;
	float mY = 0.0f;
	float mBaseX = 0.0f;
	float mVx = 0.0f;
	float mVy = 0.0f;
	float mAge = 0.0f;
	float mLifetime = 1.5f;
	float mSize = 10.0f;
	float mPhase = 0.0f;
	float mFreq = 2.5f;
	float mRot = 0.0f;
	float mRotSpeed = 0.5f;
	uint8_t mColorIndex = 0; // 0, 1, 2 into active preset palette
};

struct CardVfxEmitter
{
	static constexpr std::size_t kMaxAmbient = 16;
	static constexpr std::size_t kMaxBurst = 24;

	std::array<CardVfxParticle, kMaxAmbient> mAmbient{};
	std::array<CardVfxParticle, kMaxBurst> mBurst{};
	uint32_t mRngState = 0x9E3779B9u;
	bool mInitialized = false;

	uint32_t NextRand()
	{
		uint32_t x = mRngState ? mRngState : 0x9E3779B9u;
		x ^= x << 13;
		x ^= x >> 17;
		x ^= x << 5;
		mRngState = x;
		return x;
	}

	float RandRange(float lo, float hi)
	{
		const float u = static_cast<float>(NextRand() & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
		return lo + (hi - lo) * u;
	}

	void Reset(uint32_t seed)
	{
		mRngState = seed ? seed : 0xA511E9B3u;
		for (auto& p : mAmbient) p.mActive = false;
		for (auto& p : mBurst) p.mActive = false;
		mInitialized = true;
	}

	// Spawns a particle strictly within the ±10px perimeter band around the box border (never over reading text).
	void SpawnPerimeterParticle(CardVfxParticle& p, const Box& bounds, bool prewarmAge)
	{
		const float w = static_cast<float>(std::max(1, bounds.w));
		const float h = static_cast<float>(std::max(1, bounds.h));
		const float perim = 2.0f * (w + h);
		const float edgePick = RandRange(0.0f, perim);
		const float bandOffset = RandRange(-8.0f, 8.0f);
		float px = static_cast<float>(bounds.x);
		float py = static_cast<float>(bounds.y);
		if (edgePick < w)
		{
			// Top edge
			px += edgePick;
			py += bandOffset;
		}
		else if (edgePick < w + h)
		{
			// Right edge
			px += w + bandOffset;
			py += (edgePick - w);
		}
		else if (edgePick < 2.0f * w + h)
		{
			// Bottom edge
			px += (edgePick - w - h);
			py += h + bandOffset;
		}
		else
		{
			// Left edge
			px += bandOffset;
			py += (edgePick - 2.0f * w - h);
		}
		p.mActive = true;
		p.mX = px;
		p.mBaseX = px;
		p.mY = py;
		p.mVx = 0.0f;
		p.mVy = RandRange(-18.0f, -8.0f);
		p.mLifetime = RandRange(1.4f, 2.4f);
		p.mAge = prewarmAge ? RandRange(0.0f, p.mLifetime) : 0.0f;
		p.mSize = RandRange(6.0f, 14.0f);
		p.mPhase = RandRange(0.0f, 6.2831853f);
		p.mFreq = RandRange(1.8f, 3.6f);
		p.mRot = RandRange(0.0f, 6.2831853f);
		p.mRotSpeed = RandRange(-0.8f, 0.8f);
		p.mColorIndex = static_cast<uint8_t>(NextRand() % 3u);
	}

	void TriggerBurst(const Box& bounds, int count = 20)
	{
		if (bounds.Empty())
			return;
		if (!mInitialized)
			Reset(0xC13FA9A9u);
		const int n = std::clamp(count, 1, static_cast<int>(kMaxBurst));
		const float cx = static_cast<float>(bounds.x) + static_cast<float>(bounds.w) * 0.5f;
		const float cy = static_cast<float>(bounds.y) + static_cast<float>(bounds.h) * 0.5f;
		for (int i = 0; i < n; ++i)
		{
			CardVfxParticle& p = mBurst[static_cast<std::size_t>(i)];
			SpawnPerimeterParticle(p, bounds, false);
			const float dx = p.mX - cx;
			const float dy = p.mY - cy;
			const float len = std::max(1.0f, std::sqrt(dx * dx + dy * dy));
			const float speed = RandRange(55.0f, 125.0f);
			p.mVx = (dx / len) * speed;
			p.mVy = (dy / len) * speed;
			p.mLifetime = RandRange(0.38f, 0.52f);
			p.mAge = 0.0f;
			p.mSize = RandRange(10.0f, 20.0f);
		}
	}

	void Update(float dt, const Box& bounds, int targetAmbientCount, bool lowFxMode)
	{
		const float step = std::clamp(dt, 0.0f, 0.05f);
		const int desired = (lowFxMode || bounds.Empty())
			? 0 : std::clamp(targetAmbientCount, 0, static_cast<int>(kMaxAmbient));

		if (!mInitialized)
			Reset(0x9E3779B9u);

		// Update B-class perimeter ambient stardust (automatically cleared when lowFxMode is enabled).
		for (std::size_t i = 0; i < kMaxAmbient; ++i)
		{
			CardVfxParticle& p = mAmbient[i];
			if (static_cast<int>(i) >= desired)
			{
				p.mActive = false;
				continue;
			}
			if (!p.mActive)
			{
				SpawnPerimeterParticle(p, bounds, true);
				continue;
			}
			p.mAge += step;
			if (p.mAge >= p.mLifetime)
			{
				SpawnPerimeterParticle(p, bounds, false);
				continue;
			}
			p.mY += p.mVy * step;
			p.mX = p.mBaseX + std::sin(p.mAge * p.mFreq + p.mPhase) * 7.0f;
			p.mRot += p.mRotSpeed * step;
		}

		// Update C-class one-shot promotion/purification burst with exponential drag exp(-4.5 * dt).
		const float drag = std::exp(-4.5f * step);
		for (auto& p : mBurst)
		{
			if (!p.mActive)
				continue;
			p.mAge += step;
			if (p.mAge >= p.mLifetime)
			{
				p.mActive = false;
				continue;
			}
			p.mX += p.mVx * step;
			p.mY += p.mVy * step;
			p.mVx *= drag;
			p.mVy *= drag;
			p.mRot += p.mRotSpeed * 2.0f * step;
		}
	}

	std::size_t ActiveAmbientCount() const
	{
		std::size_t n = 0;
		for (const auto& p : mAmbient)
			if (p.mActive) ++n;
		return n;
	}

	std::size_t ActiveBurstCount() const
	{
		std::size_t n = 0;
		for (const auto& p : mBurst)
			if (p.mActive) ++n;
		return n;
	}
};

// Single-slot refresh deduplication helper: excludes both other on-screen items and the replaced item,
// falling back only when the remaining candidate pool has zero distinct candidates.
template <typename T>
inline std::vector<T> FilterRefreshCandidates(
	const std::vector<T>& pool,
	const std::vector<T>& onScreenItems,
	const T& replacedItem)
{
	std::vector<T> strict;
	strict.reserve(pool.size());
	for (const auto& item : pool)
	{
		if (item == replacedItem)
			continue;
		if (std::find(onScreenItems.begin(), onScreenItems.end(), item) != onScreenItems.end())
			continue;
		strict.push_back(item);
	}
	if (!strict.empty())
		return strict;

	// Fallback if pool is exhausted: at least avoid duplicating other on-screen slots if possible.
	std::vector<T> relaxed;
	for (const auto& item : pool)
	{
		bool inOther = false;
		for (const auto& shown : onScreenItems)
		{
			if (shown == item && !(shown == replacedItem))
			{
				inOther = true;
				break;
			}
		}
		if (!inOther && !(item == replacedItem))
			relaxed.push_back(item);
	}
	return relaxed;
}

// ---------- UTF-8 Kinsoku-Aware Line Wrapping (Zero Orphan % / 。 / ）) ----------

inline bool DecodeUtf8Char(std::string_view text, std::size_t& offset, char32_t& outChar)
{
	if (offset >= text.size())
		return false;
	const unsigned char b0 = static_cast<unsigned char>(text[offset]);
	if (b0 < 0x80)
	{
		outChar = b0;
		offset += 1;
		return true;
	}
	if ((b0 & 0xE0) == 0xC0 && offset + 1 < text.size())
	{
		outChar = ((b0 & 0x1Fu) << 6) | (static_cast<unsigned char>(text[offset + 1]) & 0x3Fu);
		offset += 2;
		return true;
	}
	if ((b0 & 0xF0) == 0xE0 && offset + 2 < text.size())
	{
		outChar = ((b0 & 0x0Fu) << 12) |
			((static_cast<unsigned char>(text[offset + 1]) & 0x3Fu) << 6) |
			(static_cast<unsigned char>(text[offset + 2]) & 0x3Fu);
		offset += 3;
		return true;
	}
	if ((b0 & 0xF8) == 0xF0 && offset + 3 < text.size())
	{
		outChar = ((b0 & 0x07u) << 18) |
			((static_cast<unsigned char>(text[offset + 1]) & 0x3Fu) << 12) |
			((static_cast<unsigned char>(text[offset + 2]) & 0x3Fu) << 6) |
			(static_cast<unsigned char>(text[offset + 3]) & 0x3Fu);
		offset += 4;
		return true;
	}
	outChar = b0;
	offset += 1;
	return true;
}

inline constexpr bool IsNoLineStartChar(char32_t ch)
{
	switch (ch)
	{
	case U'%': case U'％':
	case U'。': case U'，': case U'、': case U'：': case U'；':
	case U'！': case U'？': case U'．': case U'·':
	case U'）': case U'】': case U'》': case U'〉': case U'」': case U'』':
	case U'〕': case U'〗': case U'］': case U'｝':
	case U'\u2019': case U'\u201D': // ’ ”
	case U')': case U']': case U'}':
	case U',': case U'.': case U'!': case U'?': case U':': case U';':
		return true;
	default:
		return false;
	}
}

inline constexpr bool IsNoLineEndChar(char32_t ch)
{
	switch (ch)
	{
	case U'（': case U'【': case U'《': case U'〈': case U'「': case U'『':
	case U'〔': case U'〖': case U'［': case U'｛':
	case U'\u2018': case U'\u201C': // ‘ “
	case U'(': case U'[': case U'{': case U'$':
		return true;
	default:
		return false;
	}
}

inline constexpr bool IsCjkBreakableChar(char32_t ch)
{
	if (ch < 0x80)
		return false;
	return (ch >= 0x2018 && ch <= 0x201D) ||
		(ch >= 0x2600 && ch <= 0x27BF) ||
		(ch >= 0x3000 && ch <= 0x303F) ||
		(ch >= 0x3040 && ch <= 0x30FF) ||
		(ch >= 0x3400 && ch <= 0x4DBF) ||
		(ch >= 0x4E00 && ch <= 0x9FFF) ||
		(ch >= 0xAC00 && ch <= 0xD7AF) ||
		(ch >= 0xF900 && ch <= 0xFAFF) ||
		(ch >= 0xFE30 && ch <= 0xFE4F) ||
		(ch >= 0xFF01 && ch <= 0xFF60);
}

inline constexpr bool IsAsciiWordChar(char32_t ch)
{
	return (ch >= U'0' && ch <= U'9') ||
		(ch >= U'A' && ch <= U'Z') ||
		(ch >= U'a' && ch <= U'z') ||
		ch == U'+' || ch == U'-' || ch == U'_' || ch == U'/' || ch == U'$';
}

// Wraps UTF-8 text into lines fitting within maxWidth according to measureWidth(string_view).
// Enforces kinsoku rules so %, 。, ）, 】, etc. NEVER start a new line, and keeps
// "number + optional space + %" glued together (e.g. "10 %." never splits into "10" / "%.").
template <typename MeasureFn>
inline std::vector<std::string> WrapUtf8Lines(std::string_view text, int maxWidth, MeasureFn&& measureWidth)
{
	std::vector<std::string> lines;
	if (text.empty())
		return lines;
	if (maxWidth <= 0)
	{
		lines.emplace_back(text);
		return lines;
	}

	struct CpSpan
	{
		std::size_t start;
		std::size_t len;
		char32_t cp;
	};

	auto wrapParagraph = [&](std::string_view para)
	{
		if (para.empty())
		{
			lines.emplace_back();
			return;
		}
		std::vector<CpSpan> cps;
		cps.reserve(para.size());
		std::size_t off = 0;
		while (off < para.size())
		{
			const std::size_t s = off;
			char32_t cp = 0;
			if (!DecodeUtf8Char(para, off, cp))
				break;
			if (cp == U'\r')
				continue;
			cps.push_back({s, off - s, cp});
		}
		if (cps.empty())
		{
			lines.emplace_back();
			return;
		}

		// Build atomic non-breaking tokens:
		// 1. Leading opening punctuation attaches to the following token.
		// 2. Runs of ASCII word/number chars stay together (including internal '.' like 0.15s).
		// 3. Trailing closing/kinsoku punctuation (and an optional single space before '%' / closing punct)
		//    attaches to the preceding token so it can NEVER start a new line.
		struct Token
		{
			std::string text;
			bool isSpace = false;
		};
		std::vector<Token> tokens;
		std::size_t idx = 0;
		while (idx < cps.size())
		{
			if (cps[idx].cp == U' ' || cps[idx].cp == U'\t')
			{
				const std::size_t spaceStart = idx;
				while (idx < cps.size() && (cps[idx].cp == U' ' || cps[idx].cp == U'\t'))
					++idx;
				// If a space directly precedes '%' or closing punctuation (e.g. "10 %。"),
				// glue the space and following kinsoku punctuation onto the previous token!
				if (!tokens.empty() && !tokens.back().isSpace && idx < cps.size() && IsNoLineStartChar(cps[idx].cp))
				{
					tokens.back().text.push_back(' ');
					while (idx < cps.size() && IsNoLineStartChar(cps[idx].cp))
					{
						tokens.back().text.append(para.substr(cps[idx].start, cps[idx].len));
						++idx;
					}
					continue;
				}
				tokens.push_back({" ", true});
				(void)spaceStart;
				continue;
			}

			std::string tok;
			// Consume any opening punctuation that must stay with the following character.
			while (idx < cps.size() && IsNoLineEndChar(cps[idx].cp))
			{
				tok.append(para.substr(cps[idx].start, cps[idx].len));
				++idx;
			}

			if (idx < cps.size() && cps[idx].cp != U' ' && cps[idx].cp != U'\t')
			{
				if (IsAsciiWordChar(cps[idx].cp))
				{
					while (idx < cps.size())
					{
						const char32_t c = cps[idx].cp;
						if (IsAsciiWordChar(c))
						{
							tok.append(para.substr(cps[idx].start, cps[idx].len));
							++idx;
						}
						else if ((c == U'.' || c == U':' || c == U',') && idx + 1 < cps.size() &&
							(cps[idx + 1].cp >= U'0' && cps[idx + 1].cp <= U'9'))
						{
							// Keep decimals / ratios / thousands separators inside numeric tokens (e.g. 1.5s, $5,130).
							tok.append(para.substr(cps[idx].start, cps[idx].len));
							++idx;
						}
						else
							break;
					}
				}
				else
				{
					tok.append(para.substr(cps[idx].start, cps[idx].len));
					++idx;
				}
			}

			// Attach any immediately following closing/kinsoku punctuation (%, 。, ）, etc.).
			while (idx < cps.size() && IsNoLineStartChar(cps[idx].cp))
			{
				tok.append(para.substr(cps[idx].start, cps[idx].len));
				++idx;
			}

			// If this token itself begins with a no-line-start char (e.g. stray punctuation),
			// glue it to the previous non-space token if one exists.
			if (!tok.empty())
			{
				std::size_t probe = 0;
				char32_t firstCp = 0;
				DecodeUtf8Char(tok, probe, firstCp);
				if (IsNoLineStartChar(firstCp) && !tokens.empty() && !tokens.back().isSpace)
					tokens.back().text.append(tok);
				else
					tokens.push_back({std::move(tok), false});
			}
		}

		std::string current;
		for (std::size_t t = 0; t < tokens.size(); ++t)
		{
			const auto& tk = tokens[t];
			if (tk.isSpace)
			{
				if (current.empty())
					continue;
				// Look ahead: only append space if next non-space token fits on this line
				if (t + 1 < tokens.size() && !tokens[t + 1].isSpace)
				{
					std::string probe = current + " " + tokens[t + 1].text;
					if (measureWidth(probe) <= maxWidth)
						current.push_back(' ');
					else
					{
						lines.push_back(std::move(current));
						current.clear();
					}
				}
				continue;
			}

			std::string candidate = current + tk.text;
			if (current.empty() || measureWidth(candidate) <= maxWidth)
			{
				if (measureWidth(candidate) <= maxWidth)
				{
					current = std::move(candidate);
				}
				else
				{
					// Single token exceeds maxWidth: force-split by codepoint
					std::size_t toff = 0;
					while (toff < tk.text.size())
					{
						const std::size_t cs = toff;
						char32_t cp = 0;
						DecodeUtf8Char(tk.text, toff, cp);
						const std::string_view piece(tk.text.data() + cs, toff - cs);
						if (!current.empty() && measureWidth(current + std::string(piece)) > maxWidth && !IsNoLineStartChar(cp))
						{
							lines.push_back(std::move(current));
							current.clear();
						}
						current.append(piece);
					}
				}
			}
			else
			{
				// Trim trailing space before pushing line
				while (!current.empty() && current.back() == ' ')
					current.pop_back();
				lines.push_back(std::move(current));
				current = tk.text;
				if (measureWidth(current) > maxWidth)
				{
					std::string oversized = std::move(current);
					current.clear();
					std::size_t toff = 0;
					while (toff < oversized.size())
					{
						const std::size_t cs = toff;
						char32_t cp = 0;
						DecodeUtf8Char(oversized, toff, cp);
						const std::string_view piece(oversized.data() + cs, toff - cs);
						if (!current.empty() && measureWidth(current + std::string(piece)) > maxWidth && !IsNoLineStartChar(cp))
						{
							lines.push_back(std::move(current));
							current.clear();
						}
						current.append(piece);
					}
				}
			}
		}

		while (!current.empty() && current.back() == ' ')
			current.pop_back();
		if (!current.empty())
			lines.push_back(std::move(current));
	};

	std::size_t start = 0;
	while (start <= text.size())
	{
		const std::size_t nl = text.find('\n', start);
		if (nl == std::string_view::npos)
		{
			wrapParagraph(text.substr(start));
			break;
		}
		wrapParagraph(text.substr(start, nl - start));
		start = nl + 1;
	}
	return lines;
}

inline std::string FormatDisplayCoins(int displayAmount)
{
	const bool neg = displayAmount < 0;
	const long long val = neg ? -static_cast<long long>(displayAmount) : static_cast<long long>(displayAmount);
	return std::string(neg ? "-$" : "$") + std::to_string(val);
}

// Debug / test fixture builders covering all 4 HexSlotFrameState values, dual-resource refresh,
// inherited price tag, and long descriptions (Slot Machine / Ground-Skimming Impact + Prismatic pollution).
inline PlantDraftViewModel BuildDebugPreviewPlantModel(DraftGameMode mode)
{
	PlantDraftViewModel vm;
	vm.mHeader.mMode = mode;
	vm.mHeader.mQueueCurrent = 2;
	vm.mHeader.mQueueTotal = mode == DraftGameMode::Score ? 5 : 4;
	vm.mHeader.mPendingHexCount = mode == DraftGameMode::Score ? 3 : 0;
	vm.mHeader.mStageInfoText = mode == DraftGameMode::Score
		? "阶段 1 · 前院白天 · 常规波次" : "";
	vm.mHeader.mCoinBalance = 350;
	vm.mHeader.mShowStageSun = (mode == DraftGameMode::Score);
	vm.mHeader.mStageSunBalance = 40;
	vm.mTitle = "选择一张植物卡";
	vm.mOptionCount = 3;

	// Slot 0: Vanilla plant, base sun cost 5 (no inherited tag)
	vm.mSlots[0].mSeedType = 18; // Repeater
	vm.mSlots[0].mIsPurpleUpgrade = false;
	vm.mSlots[0].mDisplayName = "双发射手";
	vm.mSlots[0].mSunCost = 200;
	vm.mSlots[0].mSunCostLabel = "200 阳光";
	vm.mSlots[0].mCooldownLabel = "快冷却";
	vm.mSlots[0].mSummaryDesc = "一次发射两颗豌豆，稳定压制中前排僵尸。";
	vm.mSlots[0].mRefresh.mVisible = true;
	vm.mSlots[0].mRefresh.mCoinCost = 200;
	vm.mSlots[0].mRefresh.mUseDualSunCost = (mode == DraftGameMode::Score);
	vm.mSlots[0].mRefresh.mSunCost = 5;
	vm.mSlots[0].mRefresh.SyncDerivedFlags(vm.mHeader.mCoinBalance, vm.mHeader.mStageSunBalance, true);

	// Slot 1: Purple free-placement upgrade, inherited sun cost 50 (>5 -> shows 本槽继承, sun insufficient red!)
	vm.mSlots[1].mSeedType = 44; // Winter Melon
	vm.mSlots[1].mIsPurpleUpgrade = true;
	vm.mSlots[1].mDisplayName = "冰西瓜";
	vm.mSlots[1].mSunCost = 500;
	vm.mSlots[1].mSunCostLabel = "500 阳光";
	vm.mSlots[1].mCooldownLabel = "慢冷却";
	vm.mSlots[1].mSummaryDesc = "可直接种植。冰瓜使命中范围 3x3 格的僵尸减速并累加 5% 冰冻槽。";
	vm.mSlots[1].mRefresh.mVisible = true;
	vm.mSlots[1].mRefresh.mCoinCost = 200;
	vm.mSlots[1].mRefresh.mUseDualSunCost = (mode == DraftGameMode::Score);
	vm.mSlots[1].mRefresh.mSunCost = 50;
	vm.mSlots[1].mRefresh.SyncDerivedFlags(vm.mHeader.mCoinBalance, vm.mHeader.mStageSunBalance, true);

	// Slot 2: Coin insufficient ($500 > $350) + inherited sun cost 25
	vm.mSlots[2].mSeedType = 51; // Primal Sunflower
	vm.mSlots[2].mIsPurpleUpgrade = false;
	vm.mSlots[2].mDisplayName = "原始向日葵";
	vm.mSlots[2].mSunCost = 75;
	vm.mSlots[2].mSunCostLabel = "75 阳光";
	vm.mSlots[2].mCooldownLabel = "中冷却";
	vm.mSlots[2].mSummaryDesc = "昼夜产阳，每轮产出 50 点阳光并充能，满槽额外产出 1 至 2 倍阳光。";
	vm.mSlots[2].mRefresh.mVisible = true;
	vm.mSlots[2].mRefresh.mCoinCost = 500;
	vm.mSlots[2].mRefresh.mUseDualSunCost = (mode == DraftGameMode::Score);
	vm.mSlots[2].mRefresh.mSunCost = 25;
	vm.mSlots[2].mRefresh.SyncDerivedFlags(vm.mHeader.mCoinBalance, vm.mHeader.mStageSunBalance, true);

	return vm;
}

inline HexDraftViewModel BuildDebugPreviewHexModel(bool includeCleanNormal = false)
{
	HexDraftViewModel vm;
	vm.mHeader.mMode = DraftGameMode::Score;
	vm.mHeader.mQueueCurrent = 1;
	vm.mHeader.mQueueTotal = 3;
	vm.mHeader.mIsYetiBonusHex = true;
	vm.mHeader.mCoinBalance = 400;
	vm.mHeader.mShowStageSun = true;
	vm.mHeader.mStageSunBalance = 40;
	vm.mTitle = "选择海克斯";
	vm.mOptionCount = 3;
	vm.mShowSkipButton = true;
	vm.mSkipLabel = "跳过";

	// Slot 0: AmplifiedLocked (Tier 3, 2-step promotion, clean single compartment, Mode A cyan-gold glow)
	vm.mSlots[0].mFrameState = includeCleanNormal ? HexSlotFrameState::CleanNormal : HexSlotFrameState::AmplifiedLocked;
	vm.mSlots[0].mTier = 3;
	vm.mSlots[0].mPromotionSteps = includeCleanNormal ? 0 : 2;
	vm.mSlots[0].mDisplayTitle = "豌豆家族·掠地冲击";
	vm.mSlots[0].mPositiveDesc = "豌豆暴击率 +35%。暴击子弹现在可以穿透目标和在房顶飞行，且最多命中 4 个目标。气浪波及 115 像素内其他僵尸，同一弹对同一目标首、次、后续气浪分别造成暴击伤害的 40%、24%、16%。";
	vm.mSlots[0].mRefresh.mVisible = true;
	vm.mSlots[0].mRefresh.mCoinCost = 200;
	vm.mSlots[0].mRefresh.mUseDualSunCost = true;
	vm.mSlots[0].mRefresh.mSunCost = 5;
	vm.mSlots[0].mRefresh.SyncDerivedFlags(vm.mHeader.mCoinBalance, vm.mHeader.mStageSunBalance, false);

	// Slot 1: PollutedNormal (Gold Transmutation with WYSIWYG locked pollution hint)
	vm.mSlots[1].mFrameState = HexSlotFrameState::PollutedNormal;
	vm.mSlots[1].mTier = 2;
	vm.mSlots[1].mIsTransmutation = true;
	vm.mSlots[1].mDisplayTitle = "质变·金";
	vm.mSlots[1].mPositiveDesc = "随机变为一个彩色海克斯。";
	vm.mSlots[1].mHasPollution = true;
	vm.mSlots[1].mPollutionTier = 2;
	vm.mSlots[1].mPollutionText = "所有僵尸移速 +12%，开局阳光 -25。";
	vm.mSlots[1].mRefresh.mVisible = true;
	vm.mSlots[1].mRefresh.mCoinCost = 200;
	vm.mSlots[1].mRefresh.mUseDualSunCost = true;
	vm.mSlots[1].mRefresh.mSunCost = 25;
	vm.mSlots[1].mRefresh.SyncDerivedFlags(vm.mHeader.mCoinBalance, vm.mHeader.mStageSunBalance, false);

	// Slot 2: PactLocked (Prismatic Slot Machine longest desc + long prismatic pollution, disabled by sun/coin to test Mode A degraded lock retention!)
	vm.mSlots[2].mFrameState = HexSlotFrameState::PactLocked;
	vm.mSlots[2].mTier = 3;
	vm.mSlots[2].mPromotionSteps = 2;
	vm.mSlots[2].mDisplayTitle = "老虎机·彩";
	vm.mSlots[2].mPositiveDesc = "左起 3 个卡槽在种植后或就绪闲置 25 秒时随机换卡。植物伤害 +20%，冷却缩短 50%，阳光价格降低 50%。从全图鉴随机抽取，紫卡可直接种植。每次换卡独立判定，有 5% 概率触发 777 大奖（本次 0 阳光）。";
	vm.mSlots[2].mHasPollution = true;
	vm.mSlots[2].mPollutionTier = 3;
	vm.mSlots[2].mPollutionText = "旗帜波来袭时额外刷出精英防具僵尸，且所有植物冷却时间延长 10 %。";
	vm.mSlots[2].mRefresh.mVisible = true;
	vm.mSlots[2].mRefresh.mCoinCost = 500;
	vm.mSlots[2].mRefresh.mUseDualSunCost = true;
	vm.mSlots[2].mRefresh.mSunCost = 50;
	vm.mSlots[2].mRefresh.SyncDerivedFlags(vm.mHeader.mCoinBalance, vm.mHeader.mStageSunBalance, false);

	return vm;
}

// Pure-logic spectator target -> RoomMember index resolver shared by Hex Overview & Stat Wings.
struct MemberLookupEntry
{
	int seat = 0;
	uint64_t id = 0;
	uint64_t coopPartnerId = 0;
};

inline int ResolveOverviewTargetMemberIndex(
	std::span<const MemberLookupEntry> entries,
	int selfSeat,
	uint64_t explicitMemberId,
	int spectatorSeat,
	uint64_t spectatorPeerId,
	bool& outIsSpectating)
{
	auto findById = [&](uint64_t targetId) -> int {
		if (targetId == 0)
			return -1;
		for (std::size_t i = 0; i < entries.size(); ++i)
		{
			if (entries[i].id == targetId || (entries[i].coopPartnerId != 0 && entries[i].coopPartnerId == targetId))
				return static_cast<int>(i);
		}
		return -1;
	};
	auto findBySeat = [&](int targetSeat) -> int {
		if (targetSeat <= 0)
			return -1;
		for (std::size_t i = 0; i < entries.size(); ++i)
		{
			if (entries[i].seat == targetSeat)
				return static_cast<int>(i);
		}
		return -1;
	};

	if (explicitMemberId != 0)
	{
		const int idx = findById(explicitMemberId);
		if (idx >= 0)
		{
			outIsSpectating = (entries[static_cast<std::size_t>(idx)].seat != selfSeat);
			return idx;
		}
		outIsSpectating = true;
		return -1;
	}
	if (spectatorSeat != 0)
	{
		outIsSpectating = true;
		const int bySeat = findBySeat(spectatorSeat);
		if (bySeat >= 0)
			return bySeat;
		return findById(spectatorPeerId);
	}
	outIsSpectating = false;
	return findBySeat(selfSeat);
}

// Computes the inner safe text width of draft_panel_frame.png's top gold title plaque,
// leaving symmetric clearance inside the left/right ornate gold scrollwork end-caps.
inline int ComputePlaqueSafeTitleWidth(int panelW, int fallbackTitleBoxW)
{
	const float cornerScale = std::min(0.32f, static_cast<float>(panelW) / 1320.0f * 0.64f);
	const int dstPlaqueW = static_cast<int>(std::lround(594.0f * cornerScale));
	const int innerSafe = std::max(96, dstPlaqueW - 34);
	return std::min(std::max(96, fallbackTitleBoxW - 12), innerSafe);
}

// Fits a plaque title into safeWidth. When nickname + suffix is provided (e.g. "124124" + "的海克斯"),
// truncates ONLY the nickname on UTF-8 codepoint boundaries and preserves "…" + suffix.
template <typename MeasureWidthFn>
inline std::string FitPlaqueTitleWithSuffix(
	std::string_view fullTitle,
	std::string_view nickname,
	std::string_view suffix,
	int safeWidth,
	MeasureWidthFn&& measureWidth)
{
	if (fullTitle.empty() || safeWidth <= 0)
		return std::string(fullTitle);
	if (measureWidth(fullTitle) <= safeWidth)
		return std::string(fullTitle);

	constexpr std::string_view kEllipsis = "\xE2\x80\xA6"; // "…" (U+2026)
	if (!nickname.empty() && !suffix.empty())
	{
		const std::string tail = std::string(kEllipsis) + std::string(suffix);
		if (measureWidth(tail) <= safeWidth)
		{
			std::string best = tail;
			std::string prefix;
			std::size_t off = 0;
			while (off < nickname.size())
			{
				const std::size_t prev = off;
				char32_t cp = 0;
				if (!DecodeUtf8Char(nickname, off, cp))
					break;
				std::string nextPrefix = prefix;
				nextPrefix.append(nickname.data() + prev, off - prev);
				std::string candidate = nextPrefix + tail;
				if (measureWidth(candidate) > safeWidth)
					break;
				prefix = std::move(nextPrefix);
				best = std::move(candidate);
			}
			return best;
		}
	}

	std::string out;
	std::size_t off = 0;
	while (off < fullTitle.size())
	{
		const std::size_t prev = off;
		char32_t cp = 0;
		if (!DecodeUtf8Char(fullTitle, off, cp))
			break;
		std::string next = out;
		next.append(fullTitle.data() + prev, off - prev);
		std::string candidate = next + std::string(kEllipsis);
		if (measureWidth(candidate) > safeWidth)
			break;
		out = std::move(next);
	}
	return out.empty() ? std::string(kEllipsis) : (out + std::string(kEllipsis));
}
} // namespace RelayDraftUi
