// Standalone C++20 test for RelayDraftUiModel layouts, ViewModel state transitions,
// single-slot refresh deduplication, and UTF-8 kinsoku line-wrapping.
#include "Lawn/System/RelayDraftUiModel.h"
#include <cassert>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

using namespace RelayDraftUi;

namespace
{
int MockMeasureWidth(std::string_view text)
{
	int width = 0;
	std::size_t off = 0;
	char32_t cp = 0;
	while (DecodeUtf8Char(text, off, cp))
	{
		if (cp == U' ')
			width += 4;
		else if (cp < 0x80)
			width += 7;
		else
			width += 13;
	}
	return width;
}

void AssertNoOrphanStart(const std::vector<std::string>& lines)
{
	for (const auto& line : lines)
	{
		if (line.empty())
			continue;
		std::size_t off = 0;
		char32_t first = 0;
		assert(DecodeUtf8Char(line, off, first));
		assert(!IsNoLineStartChar(first));
	}
}

void CheckPlantLayout()
{
	for (int count : {1, 2, 3})
	{
		const auto l = ComputePlantDraftLayout(800, count);
		assert(l.panel.x == 72 && l.panel.y == 74);
		assert(l.panel.w == 656 && l.panel.h == 452);
		assert(l.panel.Right() <= 800 && l.panel.Bottom() <= 600);
		assert(l.titleBox.Inside(l.panel));
		assert(l.infoBar.Inside(l.panel));
		assert(!l.titleBox.Overlaps(l.infoBar));

		for (int i = 0; i < count; ++i)
		{
			const auto& s = l.slots[static_cast<std::size_t>(i)];
			assert(s.card.w == 194 && s.card.h == 262);
			assert(s.card.Inside(l.panel));
			assert(s.artSlot.Inside(s.card));
			assert(s.nameBox.Inside(s.card));
			assert(s.pillsRow.Inside(s.card));
			assert(s.descBox.Inside(s.card));
			assert(!s.artSlot.Overlaps(s.nameBox));
			assert(!s.nameBox.Overlaps(s.pillsRow));
			assert(!s.pillsRow.Overlaps(s.descBox));

			assert(s.refreshBtn.w == 194 && s.refreshBtn.h == 40);
			assert(s.refreshBtn.h >= kMinTouchButtonHeight);
			assert(s.refreshBtn.Inside(l.panel));
			assert(s.refreshBtn.y - s.card.Bottom() == 14);
			// Compact bottom margin (no 70px dead black block)
			assert(l.panel.Bottom() - s.refreshBtn.Bottom() <= 40);
			// Inherited tag pill sits cleanly below card bottom and never overlaps card text
			assert(s.inheritedTag.y >= s.card.Bottom() + 2);
			assert(s.inheritedTag.w == 68 && s.inheritedTag.h == 16);

			if (i > 0)
			{
				const auto& prev = l.slots[static_cast<std::size_t>(i - 1)];
				assert(s.card.x - prev.card.Right() == 11);
				assert(!s.card.Overlaps(prev.card));
				assert(!s.refreshBtn.Overlaps(prev.refreshBtn));
			}
		}
		if (count == 3)
		{
			assert(l.slots[0].card.x == l.infoBar.x);
			assert(l.slots[2].card.Right() == l.infoBar.Right());
		}
	}
}

void CheckHexLayout()
{
	for (int count : {1, 2, 3})
	{
		const auto l = ComputeHexDraftLayout(800, count);
		assert(l.panel.x == 68 && l.panel.w == 664 && l.panel.h == 514);
		assert(l.panel.y >= 40 && l.panel.Bottom() <= 558); // Clear of top menu and bottom avatars at y=560
		assert(l.titleBox.Inside(l.panel));
		assert(l.infoBar.Inside(l.panel));
		assert(l.skipBtn.w == 136 && l.skipBtn.h == 34);
		assert(l.skipBtn.h >= kMinTouchButtonHeight);
		assert(l.skipBtn.Inside(l.panel));

		for (int i = 0; i < count; ++i)
		{
			const auto& s = l.slots[static_cast<std::size_t>(i)];
			assert(s.card.w == 198 && s.card.h == 294);
			assert(s.card.Inside(l.panel));
			assert(s.promoBanner.h == 20 && s.promoBanner.Inside(s.card));
			assert(s.innerBody.Inside(s.card));
			assert(!s.promoBanner.Overlaps(s.innerBody));

			// Dual compartment invariants
			assert(s.splitDivider.h == 2);
			assert(s.splitPositiveZone.Inside(s.innerBody));
			assert(s.splitPollutionZone.Inside(s.innerBody));
			assert(!s.splitPositiveZone.Overlaps(s.splitDivider));
			assert(!s.splitDivider.Overlaps(s.splitPollutionZone));
			assert(!s.splitPositiveZone.Overlaps(s.splitPollutionZone));

			// 18px gap reserved for Mode A button outer glow & protruding top mini plaque
			assert(s.refreshBtn.w == 198 && s.refreshBtn.h == 38);
			assert(s.refreshBtn.h >= kMinTouchButtonHeight);
			assert(s.refreshBtn.y - s.card.Bottom() == 18);
			assert(s.lockPill.y >= s.card.Bottom() + 4);
			assert(!s.refreshBtn.Overlaps(l.skipBtn));
			assert(!s.card.Overlaps(s.refreshBtn));

			if (i > 0)
			{
				const auto& prev = l.slots[static_cast<std::size_t>(i - 1)];
				assert(s.card.x - prev.card.Right() == 11);
				assert(!s.card.Overlaps(prev.card));
			}
		}
		if (count == 3)
		{
			assert(l.slots[0].card.x == l.infoBar.x);
			assert(l.slots[2].card.Right() == l.infoBar.Right());
		}
	}
}

void CheckCleanHexCenteringAndVfx()
{
	// Short clean hex block (e.g. 90px tall inside 240px inner rect) sits centered near 46% mark (~110px),
	// never pinned to y=0 leaving 60% dead void at bottom.
	const int startShort = ComputeCleanHexContentStartY(100, 240, 90, 6);
	assert(startShort > 140 && startShort < 190);
	assert(startShort + 90 <= 334);

	// Oversized block clamps cleanly to innerY + minPad.
	const int startTall = ComputeCleanHexContentStartY(100, 240, 240, 6);
	assert(startTall == 106);

	// Transmutation Continue button geometry (single coordinate source of truth, matches btn_refresh_normal.png)
	const auto hex1 = ComputeHexDraftLayout(800, 1);
	const auto contBox = ComputeTransmutationContinueRect(800);
	assert(contBox.w == 196 && contBox.h == 40);
	assert(contBox.h >= kMinTouchButtonHeight);
	assert(contBox.Inside(hex1.panel));
	assert(!contBox.Overlaps(hex1.slots[0].card));

	// Smoothstep fade-in [0..0.2], peak [0.2..0.4], quadratic ease-out + 1.0x->0.25x scale shrink [0.4..1.0]
	assert(EvalSparkleAlpha(0.0f) == 0.0f);
	assert(EvalSparkleAlpha(0.1f) > 0.45f && EvalSparkleAlpha(0.1f) < 0.55f);
	assert(EvalSparkleAlpha(0.2f) == 1.0f && EvalSparkleAlpha(0.4f) == 1.0f);
	assert(EvalSparkleAlpha(0.7f) > 0.24f && EvalSparkleAlpha(0.7f) < 0.26f);
	assert(EvalSparkleAlpha(1.0f) == 0.0f);
	assert(EvalSparkleScale(0.0f) == 1.0f && EvalSparkleScale(0.4f) == 1.0f);
	assert(EvalSparkleScale(0.7f) > 0.62f && EvalSparkleScale(0.7f) < 0.63f);
	assert(EvalSparkleScale(1.0f) > 0.24f && EvalSparkleScale(1.0f) < 0.26f);

	// Zero-heap CardVfxEmitter checks
	CardVfxEmitter emitter;
	emitter.Reset(12345u);
	const Box card{100, 120, 198, 294};
	emitter.Update(0.016f, card, 14, false);
	assert(emitter.ActiveAmbientCount() == 14);
	// Verify every spawned perimeter particle avoids the inner text core and uses gentle drift parameters
	const Box innerCore{card.x + 22, card.y + 22, card.w - 44, card.h - 44};
	for (const auto& p : emitter.mAmbient)
	{
		if (!p.mActive)
			continue;
		assert(!innerCore.Contains(static_cast<int>(p.mBaseX), static_cast<int>(p.mY)));
		assert(p.mVy <= -8.0f && p.mVy >= -18.0f);
		assert(p.mLifetime >= 1.4f && p.mLifetime <= 2.4f);
	}
	// low_fx_mode suppresses all B-class drifting stardust immediately
	emitter.Update(0.016f, card, 14, true);
	assert(emitter.ActiveAmbientCount() == 0);
	// Promotion/purification burst activates and decays cleanly over ~0.6s
	emitter.TriggerBurst(card, 20);
	assert(emitter.ActiveBurstCount() == 20);
	for (int step = 0; step < 30; ++step)
		emitter.Update(0.025f, card, 0, true);
	assert(emitter.ActiveBurstCount() == 0);
}

void CheckViewModelsAndStateRules()
{
	// Plant Score preview: verifies dual-resource red insufficiency flags & Option A inherited tag rule
	const auto plantScore = BuildDebugPreviewPlantModel(DraftGameMode::Score);
	assert(plantScore.mHeader.mMode == DraftGameMode::Score);
	assert(plantScore.mHeader.mShowStageSun);
	assert(!plantScore.mHeader.mStageInfoText.empty());
	// Slot 0: sunCost 5 == base 5 -> NO inherited tag, both resources sufficient
	assert(!plantScore.mSlots[0].mRefresh.mShowInheritedPriceTag);
	assert(!plantScore.mSlots[0].mRefresh.mCoinInsufficient);
	assert(!plantScore.mSlots[0].mRefresh.mSunInsufficient);
	assert(plantScore.mSlots[0].mRefresh.mEnabled);
	// Slot 1: purple upgrade, sunCost 50 > 5 -> inherited tag ON, sun insufficient RED, coin OK
	assert(plantScore.mSlots[1].mIsPurpleUpgrade);
	assert(plantScore.mSlots[1].mRefresh.mShowInheritedPriceTag);
	assert(!plantScore.mSlots[1].mRefresh.mCoinInsufficient);
	assert(plantScore.mSlots[1].mRefresh.mSunInsufficient);
	assert(!plantScore.mSlots[1].mRefresh.mEnabled);
	// Slot 2: coinCost 500 > 350 -> coin insufficient RED, sun 25 <= 40 OK, inherited tag ON
	assert(plantScore.mSlots[2].mRefresh.mShowInheritedPriceTag);
	assert(plantScore.mSlots[2].mRefresh.mCoinInsufficient);
	assert(!plantScore.mSlots[2].mRefresh.mSunInsufficient);
	assert(!plantScore.mSlots[2].mRefresh.mEnabled);

	// Plant Race preview: no stage sun, no inherited tag
	const auto plantRace = BuildDebugPreviewPlantModel(DraftGameMode::Race);
	assert(!plantRace.mHeader.mShowStageSun);
	assert(plantRace.mHeader.mStageInfoText.empty());
	for (int i = 0; i < 3; ++i)
		assert(!plantRace.mSlots[static_cast<std::size_t>(i)].mRefresh.mShowInheritedPriceTag);

	// Hex 4-state preview
	const auto hexVm = BuildDebugPreviewHexModel(false);
	assert(hexVm.mHeader.mIsYetiBonusHex);
	assert(hexVm.mShowSkipButton);
	// Slot 0: AmplifiedLocked -> clean single compartment, locked base
	assert(hexVm.mSlots[0].mFrameState == HexSlotFrameState::AmplifiedLocked);
	assert(!hexVm.mSlots[0].UsesSplitCompartment());
	assert(hexVm.mSlots[0].IsLockedBase());
	assert(!hexVm.mSlots[0].mRefresh.mShowInheritedPriceTag); // Hex page NEVER shows 本槽继承
	// Slot 1: PollutedNormal + Transmutation -> split compartment + WYSIWYG lock hint
	assert(hexVm.mSlots[1].mFrameState == HexSlotFrameState::PollutedNormal);
	assert(hexVm.mSlots[1].UsesSplitCompartment());
	assert(!hexVm.mSlots[1].IsLockedBase());
	assert(hexVm.mSlots[1].ShowsTransmutationPollutionLockHint());
	// Slot 2: PactLocked disabled by both coin & sun -> retains locked base state while flagging both red
	assert(hexVm.mSlots[2].mFrameState == HexSlotFrameState::PactLocked);
	assert(hexVm.mSlots[2].UsesSplitCompartment());
	assert(hexVm.mSlots[2].IsLockedBase());
	assert(hexVm.mSlots[2].mRefresh.mCoinInsufficient && hexVm.mSlots[2].mRefresh.mSunInsufficient);
	assert(!hexVm.mSlots[2].mRefresh.mEnabled);

	// CleanNormal check
	const auto hexClean = BuildDebugPreviewHexModel(true);
	assert(hexClean.mSlots[0].mFrameState == HexSlotFrameState::CleanNormal);
	assert(!hexClean.mSlots[0].UsesSplitCompartment());
	assert(!hexClean.mSlots[0].IsLockedBase());
}

void CheckRefreshDeduplication()
{
	const std::vector<int> pool = {1, 2, 3, 4, 5};
	const std::vector<int> onScreen = {1, 2, 3};
	const auto candidates = FilterRefreshCandidates(pool, onScreen, 2);
	assert(candidates.size() == 2);
	for (int c : candidates)
		assert(c != 1 && c != 2 && c != 3);

	// Exhausted pool returns empty safely
	const std::vector<int> tinyPool = {1, 2, 3};
	const auto none = FilterRefreshCandidates(tinyPool, onScreen, 2);
	assert(none.empty());
}

void CheckKinsokuWrapping()
{
	const std::vector<std::string> samples = {
		"植物暴击率增加 10 %。原本会增加元素槽的攻击，元素积累效率提高 20 %。",
		"植物伤害降低 10%。命中本体叠1层死印，斩杀线提高 1%。",
		"每次换卡独立判定，有 5% 概率触发 777 大奖（本次 0 阳光）。",
		"左起 3 个卡槽在种植后或就绪闲置 25 秒时随机换卡。植物伤害 +20%，冷却缩短 50%，阳光价格降低 50%。从全图鉴随机抽取，紫卡可直接种植。",
		"旗帜波来袭时额外刷出精英防具僵尸，且所有植物冷却时间延长 10 %。",
	};

	for (const auto& text : samples)
	{
		for (int width : {120, 140, 156, 168, 172, 180})
		{
			const auto lines = WrapUtf8Lines(text, width, MockMeasureWidth);
			assert(!lines.empty());
			AssertNoOrphanStart(lines);
		}
	}
}
void CheckStatWingsLayout()
{
	const auto l = ComputeHexDraftLayout(800, 3);

	// 1. 4:3 Race Mode narrow screen: collapsed toggles sit strictly INSIDE infoBar, never riding titleBox/top stone rim
	const auto narrowRace = ComputeHexStatWingsLayout(l, 0, 800, 132, 532, false);
	assert(!narrowRace.expanded);
	assert(narrowRace.leftToggleBtn.Inside(l.infoBar));
	assert(narrowRace.rightToggleBtn.Inside(l.infoBar));
	assert(!narrowRace.leftToggleBtn.Overlaps(narrowRace.rightToggleBtn));
	assert(!narrowRace.leftToggleHitBtn.Overlaps(narrowRace.rightToggleHitBtn));
	assert(!narrowRace.leftToggleHitBtn.Overlaps(l.titleBox));
	assert(!narrowRace.rightToggleHitBtn.Overlaps(l.titleBox));
	assert(narrowRace.leftToggleHitBtn.h >= 32 && narrowRace.rightToggleHitBtn.h >= 32);

	// 1b. 4:3 Score Mode extreme dual-resource ($999,990 + 10000 sun): strict >=6px clearance on BOTH sides
	const auto narrowScore = ComputeHexStatWingsLayout(l, 0, 800, 132, 532, true);
	assert(!narrowScore.expanded);
	assert(narrowScore.leftToggleBtn.Inside(l.infoBar));
	assert(narrowScore.rightToggleBtn.Inside(l.infoBar));
	assert(!narrowScore.leftToggleBtn.Overlaps(narrowScore.rightToggleBtn));
	assert(!narrowScore.leftToggleHitBtn.Overlaps(narrowScore.rightToggleHitBtn));
	assert(!narrowScore.leftToggleHitBtn.Overlaps(l.titleBox));
	assert(!narrowScore.rightToggleHitBtn.Overlaps(l.titleBox));
	for (int i = 0; i < l.optionCount; ++i)
	{
		assert(!narrowScore.leftToggleHitBtn.Overlaps(l.slots[static_cast<std::size_t>(i)].card));
		assert(!narrowScore.rightToggleHitBtn.Overlaps(l.slots[static_cast<std::size_t>(i)].card));
	}
	assert(narrowScore.leftToggleHitBtn.h >= 32 && narrowScore.rightToggleHitBtn.h >= 32);
	const int maxLeftPillRight = l.infoBar.x + kNarrowHeaderPadX + kNarrowLeftPillMaxW;
	const int minScoreRightResourceLeft = l.infoBar.Right() -
		(kNarrowHeaderPadX + kNarrowSunPillMaxW + kNarrowHeaderGap + kNarrowCoinPillMaxW);
	assert(maxLeftPillRight + kNarrowToggleClearance <= narrowScore.leftToggleBtn.x);
	assert(narrowScore.rightToggleBtn.Right() + kNarrowToggleClearance <= minScoreRightResourceLeft);

	// 2. Ultra-short viewport fallback & multiplicative DR visibility rule (non-zero or preview ALWAYS visible)
	const auto shortView = ComputeStatWingsForModal(
		l.panel, l.infoBar, -133, 933, 178, 440, kNarrowLeftReservedW, kNarrowRightReservedScoreW);
	assert(!shortView.expanded);
	assert(shortView.leftWing.h >= 280 && shortView.rightWing.h >= 280);
	assert(!ShouldShowZombieDrRow(170, 0, false));
	assert(ShouldShowZombieDrRow(170, 500, false));
	assert(ShouldShowZombieDrRow(170, 0, true));
	assert(ShouldShowZombieDrRow(220, 0, false));

	// 3. 16:9 widescreen: symmetric wings around central panel, matching ComputeStatWingsForModal
	const auto wide = ComputeHexStatWingsLayout(l, -133, 933, 132, 532, true);
	assert(wide.expanded);
	assert(wide.leftWing.w == wide.rightWing.w);
	assert(wide.leftWing.y == wide.rightWing.y && wide.leftWing.h == wide.rightWing.h);
	assert(l.panel.x - wide.leftWing.Right() == wide.rightWing.x - l.panel.Right());

	const auto overviewWide = ComputeStatWingsForModal(l.panel, l.infoBar, -133, 933, 132, 532, 16, 16);
	assert(overviewWide.expanded);
	assert(overviewWide.leftWing.x == wide.leftWing.x && overviewWide.leftWing.y == wide.leftWing.y &&
		overviewWide.leftWing.w == wide.leftWing.w && overviewWide.leftWing.h == wide.leftWing.h);
	assert(overviewWide.rightWing.x == wide.rightWing.x && overviewWide.rightWing.y == wide.rightWing.y &&
		overviewWide.rightWing.w == wide.rightWing.w && overviewWide.rightWing.h == wide.rightWing.h);

	// 4. Asymmetric 21:9 panoramic widescreen (-220..1120): wings stay strictly symmetric and inside safe margins
	const auto asym = ComputeHexStatWingsLayout(l, -220, 1120, 132, 532, true);
	assert(asym.expanded);
	assert(asym.leftWing.w == asym.rightWing.w);
	assert(asym.leftWing.y == asym.rightWing.y && asym.leftWing.h == asym.rightWing.h);
	assert(l.panel.x - asym.leftWing.Right() == asym.rightWing.x - l.panel.Right());
	assert(asym.leftWing.x >= -220 + 8 && asym.rightWing.Right() <= 1120 - 8);
	assert(asym.leftWing.y >= 132 && asym.leftWing.Bottom() <= 532);
}

void CheckSpectatorTargetResolution()
{
	const std::array<MemberLookupEntry, 3> members = {{
		{1, 1001, 1002},
		{2, 2001, 0},
		{3, 3001, 3002},
	}};
	bool spectating = false;

	// Local player (no explicit id, no spectator seat)
	assert(ResolveOverviewTargetMemberIndex(members, 1, 0, 0, 0, spectating) == 0);
	assert(!spectating);

	// Spectating seat 2 by seat number
	assert(ResolveOverviewTargetMemberIndex(members, 1, 0, 2, 0, spectating) == 1);
	assert(spectating);

	// Spectating fallback by peerId (including co-op partner id) when seat doesn't match
	assert(ResolveOverviewTargetMemberIndex(members, 1, 0, 4, 3002, spectating) == 2);
	assert(spectating);

	// Explicit memberId matching self's co-op partner id -> NOT spectating
	assert(ResolveOverviewTargetMemberIndex(members, 1, 1002, 0, 0, spectating) == 0);
	assert(!spectating);

	// Explicit memberId matching teammate -> spectating
	assert(ResolveOverviewTargetMemberIndex(members, 1, 2001, 0, 0, spectating) == 1);
	assert(spectating);

	// Missing spectator target -> -1, spectating = true
	assert(ResolveOverviewTargetMemberIndex(members, 1, 0, 4, 9999, spectating) == -1);
	assert(spectating);
}

void CheckPlaqueTitleFitting()
{
	const int safeW = ComputePlaqueSafeTitleWidth(664, 220);
	assert(safeW == 156);

	// Short title fits untouched
	const std::string shortFit = FitPlaqueTitleWithSuffix("海克斯与词条总览", "", "", safeW, MockMeasureWidth);
	assert(shortFit == "海克斯与词条总览");
	assert(MockMeasureWidth(shortFit) <= safeW);

	// Medium ASCII nickname + Chinese suffix fits inside safeW
	const std::string midFit = FitPlaqueTitleWithSuffix("124124的海克斯", "124124", "的海克斯", safeW, MockMeasureWidth);
	assert(MockMeasureWidth(midFit) <= safeW);

	// Very long nickname truncates ONLY nickname and preserves "…的海克斯" cleanly within safeW
	const std::string longNick = "超级无敌巨长昵称测试玩家1234567890";
	const std::string longTitle = longNick + "的海克斯";
	const std::string fitted = FitPlaqueTitleWithSuffix(longTitle, longNick, "的海克斯", safeW, MockMeasureWidth);
	assert(MockMeasureWidth(fitted) <= safeW);
	assert(fitted.ends_with("\xE2\x80\xA6的海克斯"));

	// Validate fitted UTF-8 is strictly well-formed
	std::size_t off = 0;
	char32_t cp = 0;
	while (off < fitted.size())
		assert(DecodeUtf8Char(fitted, off, cp));
}
} // namespace

int main()
{
	CheckPlantLayout();
	CheckHexLayout();
	CheckStatWingsLayout();
	CheckSpectatorTargetResolution();
	CheckPlaqueTitleFitting();
	CheckCleanHexCenteringAndVfx();
	CheckViewModelsAndStateRules();
	CheckRefreshDeduplication();
	CheckKinsokuWrapping();
	std::cout << "DraftUiTests passed.\n";
	return 0;
}
