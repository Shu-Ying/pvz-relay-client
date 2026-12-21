#include "AugmentTestDraftDialog.h"
#include "RelaySlateUi.h"

#include "../../LawnApp.h"
#include "../Board.h"
#include "../SeedPacket.h"
#include "../System/ActiveGameConfig.h"
#include "../System/ExtensionPlants.h"
#include "../System/ScoreModeRules.h"
#include "SeedChooserScreen.h"
#include "widget/WidgetManager.h"
#include <algorithm>
#include <format>

namespace
{
constexpr std::array<int, 4> kTestRefreshCoins{50, 100, 200, 400};
constexpr std::array<int, 6> kDefaultSunCosts{5, 25, 50, 100, 200, 400};
constexpr std::array<const char*, 5> kTestPollutions{
	"corrupt_hp", "corrupt_armor", "corrupt_speed", "corrupt_bite", "corrupt_elem_resist"
};

int ConfigSunCostForTier(unsigned theTier)
{
	const size_t idx = std::min<size_t>(theTier, kDefaultSunCosts.size() - 1);
	return ActiveGameConfig::Int(
		std::format("hex_corruption.scoreModeRefreshSunCosts.{}", idx),
		kDefaultSunCosts[idx], 0, 9990);
}
}

AugmentTestDraftDialog::AugmentTestDraftDialog(LawnApp* theApp, Mode theMode, int thePlantQueueCount, int theHexQueueCount)
	: LawnDialog(theApp, DIALOG_AUGMENT_TEST_DRAFT, true, "", "", "", BUTTONS_NONE)
	, mMode(theMode)
{
	Resize(0, 0, BOARD_WIDTH, BOARD_HEIGHT);
	if (mMode == Mode::PlantSingle)
	{
		mPlantRound = 1;
		mPlantTotal = 1;
		mHexRound = 0;
		mHexTotal = 0;
		InitPlantRound();
	}
	else if (mMode == Mode::HexSingle)
	{
		mPlantRound = 0;
		mPlantTotal = 0;
		mHexRound = 1;
		mHexTotal = 1;
		InitHexRound();
	}
	else if (mMode == Mode::ScoreQueue)
	{
		mPlantRound = 1;
		mPlantTotal = std::max(1, thePlantQueueCount);
		mHexRound = 0;
		mHexTotal = std::max(1, theHexQueueCount);
		InitPlantRound();
	}
	else
	{
		InitTransmutation(mMode == Mode::TransmutationPolluted);
	}
}

void AugmentTestDraftDialog::InitPlantRound()
{
	mShowingPlant = true;
	mShowingTransmutation = false;
	mNotice.clear();
	mNoticeIsError = false;
	mPlantRefreshCounts.fill(0);
	std::vector<SeedType> pool;
	for (int s = 0; s < SEED_IMITATER; ++s)
	{
		const auto seed = static_cast<SeedType>(s);
		if (!mApp->mAugmentTest.draftScoreMode || !ScoreModeRules::IsBannedSunPlant(seed))
			pool.push_back(seed);
	}
	for (int i = 0; i < ExtensionPlants::AvailableCount(); ++i)
	{
		const auto seed = ExtensionPlants::At(i);
		if (!mApp->mAugmentTest.draftScoreMode || !ScoreModeRules::IsBannedSunPlant(seed))
			pool.push_back(seed);
	}
	for (int i = 0; i < 3; ++i)
	{
		if (pool.empty())
		{
			mPlantOptions[i] = SEED_PEASHOOTER;
			continue;
		}
		const size_t idx = static_cast<size_t>(Rand(static_cast<int>(pool.size())));
		mPlantOptions[i] = pool[idx];
		pool.erase(pool.begin() + static_cast<std::ptrdiff_t>(idx));
	}
}

const RelayPerkDefinition* AugmentTestDraftDialog::PickPerkForTier(RelayPerkQuality theQuality, const RelayPerkDefinition* theExclude) const
{
	std::vector<const RelayPerkDefinition*> cands;
	for (const auto& perk : GetRelayPerkDefinitions())
	{
		if (&perk == theExclude || !perk.Enabled())
			continue;
		if (mApp->mAugmentTest.draftScoreMode && ScoreModeRules::IsBannedHex(perk.id))
			continue;
		if (perk.IsCommon() || perk.OfferQuality() == theQuality)
			cands.push_back(&perk);
	}
	if (cands.empty())
		return &GetRelayPerkDefinitions().front();
	return cands[static_cast<size_t>(Rand(static_cast<int>(cands.size())))];
}

void AugmentTestDraftDialog::InitHexRound()
{
	mShowingPlant = false;
	mShowingTransmutation = false;
	mNotice.clear();
	mNoticeIsError = false;
	mPerkRefreshCounts.fill(0);
	mPurifiedTimers.fill(0.0f);
	mPromotedTimers.fill(0.0f);
	const auto preset = mApp->mAugmentTest.hexPreset;
	for (size_t i = 0; i < 3; ++i)
	{
		auto& slot = mPerkSlots[i];
		slot = {};
		if (preset == AugmentTestDraftPreset::CleanThreeTiers)
		{
			slot.frameState = 0;
			slot.effectiveTier = static_cast<int>(i + 1);
		}
		else if (preset == AugmentTestDraftPreset::PollutedThreeTiers)
		{
			slot.frameState = 1;
			slot.effectiveTier = static_cast<int>(i + 1);
			slot.pollutionId = kTestPollutions[i];
		}
		else if (preset == AugmentTestDraftPreset::FourStateMixed)
		{
			if (i == 0)
			{
				slot.frameState = 1;
				slot.effectiveTier = 2;
				slot.pollutionId = "corrupt_bite";
			}
			else if (i == 1)
			{
				slot.frameState = 2;
				slot.effectiveTier = 2;
				slot.promotionSteps = 1;
			}
			else
			{
				slot.frameState = 3;
				slot.effectiveTier = 2;
				slot.promotionSteps = 1;
				slot.pollutionId = "corrupt_elem_resist";
			}
		}
		else if (preset == AugmentTestDraftPreset::DoublePromoteReady)
		{
			slot.effectiveTier = 2;
			if (i == 0)
			{
				slot.frameState = 2;
				slot.promotionSteps = 1;
			}
			else if (i == 1)
			{
				slot.frameState = 3;
				slot.promotionSteps = 1;
				slot.pollutionId = "corrupt_hp";
			}
			else
			{
				slot.frameState = 1;
				slot.pollutionId = "corrupt_armor";
			}
		}
		else
		{
			slot.effectiveTier = 1 + Rand(3);
			slot.frameState = Rand(100) < 40 ? 1 : 0;
			if (slot.frameState == 1)
				slot.pollutionId = kTestPollutions[static_cast<size_t>(Rand(static_cast<int>(kTestPollutions.size())))];
		}
		mPerkOptions[i] = PickPerkForTier(static_cast<RelayPerkQuality>(slot.effectiveTier));
	}
}

void AugmentTestDraftDialog::InitTransmutation(bool thePolluted)
{
	mShowingPlant = false;
	mShowingTransmutation = true;
	mTransmuteTicks = 0;
	mTransmuteRewards.clear();
	for (const auto& perk : GetRelayPerkDefinitions())
	{
		if (perk.effect == RelayPerkEffect::Transmutation)
		{
			mTransmuteSource = &perk;
			break;
		}
	}
	if (!mTransmuteSource)
		mTransmuteSource = &GetRelayPerkDefinitions().front();
	mTransmuteQuality = RelayPerkQuality::Prismatic;
	for (int i = 0; i < 2; ++i)
	{
		const auto* p = PickPerkForTier(RelayPerkQuality::Gold, i > 0 ? mTransmuteRewards[0].definition : nullptr);
		mTransmuteRewards.push_back({p, RelayPerkQuality::Gold, 1});
	}
	if (thePolluted)
	{
		// Apply slot's pollution to sandbox personal corruption state (only this slot's corruption applies)
		mApp->mAugmentTest.personalCorruptionTiers[0] = std::max(
			mApp->mAugmentTest.personalCorruptionTiers[0],
			static_cast<int>(mTransmuteQuality));
		mNotice = mApp->GetString("RELAY_TRANSMUTATION_POLLUTION_LOCK",
			"Polluted Transmutation: only this slot's corruption applies.");
	}
}

int AugmentTestDraftDialog::RefreshCoinCost(bool theIsPlant, int theSlot) const
{
	const unsigned count = theIsPlant ? mPlantRefreshCounts[static_cast<size_t>(theSlot)] : mPerkRefreshCounts[static_cast<size_t>(theSlot)];
	return kTestRefreshCoins[std::min<size_t>(count, kTestRefreshCoins.size() - 1)];
}

int AugmentTestDraftDialog::RefreshSunCost(bool theIsPlant, int theSlot) const
{
	if (!mApp->mAugmentTest.draftScoreMode)
		return 0;
	const unsigned tier = theIsPlant
		? mApp->mAugmentTest.plantInheritTiers[static_cast<size_t>(theSlot)]
		: static_cast<unsigned>(std::max(0, mPerkSlots[static_cast<size_t>(theSlot)].rerollTier));
	return ConfigSunCostForTier(tier);
}

int AugmentTestDraftDialog::LiveStageSun() const
{
	return mApp->mBoard ? std::clamp(mApp->mBoard->mSunMoney, 0, 9990) : std::clamp(mApp->mAugmentTest.sun, 0, 9990);
}

void AugmentTestDraftDialog::SpendSandboxResources(int theCoinDisplayCost, int theSunCost)
{
	mApp->mAugmentTest.coins = std::max(0, mApp->mAugmentTest.coins - theCoinDisplayCost);
	if (theSunCost > 0)
	{
		if (mApp->mBoard)
		{
			mApp->mBoard->mSunMoney = std::max(0, mApp->mBoard->mSunMoney - theSunCost);
			mApp->mAugmentTest.sun = mApp->mBoard->mSunMoney;
		}
		else
		{
			mApp->mAugmentTest.sun = std::max(0, mApp->mAugmentTest.sun - theSunCost);
		}
	}
}

void AugmentTestDraftDialog::RefreshPlantSlot(int theSlot)
{
	if (theSlot < 0 || theSlot >= 3)
		return;
	const int coinCost = RefreshCoinCost(true, theSlot);
	const int sunCost = RefreshSunCost(true, theSlot);
	if (mApp->mAugmentTest.coins < coinCost)
	{
		mNotice = mApp->GetString("RELAY_OPENING_REFRESH_NO_COINS", "Not enough coins to refresh.");
		mNoticeIsError = true;
		return;
	}
	if (sunCost > 0 && LiveStageSun() < sunCost)
	{
		mNotice = mApp->GetString("RELAY_OPENING_REFRESH_NO_SUN", "Not enough stage sun to refresh.");
		mNoticeIsError = true;
		return;
	}
	SpendSandboxResources(coinCost, sunCost);
	auto& cnt = mPlantRefreshCounts[static_cast<size_t>(theSlot)];
	cnt = std::min<unsigned>(cnt + 1, static_cast<unsigned>(kTestRefreshCoins.size() - 1));
	if (mApp->mAugmentTest.draftScoreMode)
	{
		auto& tier = mApp->mAugmentTest.plantInheritTiers[static_cast<size_t>(theSlot)];
		tier = std::min<unsigned>(tier + 1, 5);
	}
	SeedType next = mPlantOptions[static_cast<size_t>(theSlot)];
	for (int tries = 0; tries < 20; ++tries)
	{
		const SeedType cand = static_cast<SeedType>(Rand(SEED_IMITATER));
		if (cand != mPlantOptions[0] && cand != mPlantOptions[1] && cand != mPlantOptions[2] &&
			(!mApp->mAugmentTest.draftScoreMode || !ScoreModeRules::IsBannedSunPlant(cand)))
		{
			next = cand;
			break;
		}
	}
	mPlantOptions[static_cast<size_t>(theSlot)] = next;
	mNotice.clear();
	mNoticeIsError = false;
	mApp->PlaySample(Sexy::SOUND_TAP);
}

void AugmentTestDraftDialog::RefreshHexSlot(int theSlot)
{
	if (theSlot < 0 || theSlot >= 3)
		return;
	// Test level hex refresh has no resource consumption (coins/sun are not deducted).
	auto& cnt = mPerkRefreshCounts[static_cast<size_t>(theSlot)];
	cnt = std::min<unsigned>(cnt + 1, static_cast<unsigned>(kTestRefreshCoins.size() - 1));
	auto& slot = mPerkSlots[static_cast<size_t>(theSlot)];
	if (mApp->mAugmentTest.draftScoreMode)
		slot.rerollTier = std::min(slot.rerollTier + 1, 5);

	const auto ov = mApp->mAugmentTest.refreshOverride;
	const bool wasPolluted = slot.frameState == 1;
	if (ov == AugmentTestRefreshOverride::ForcePollute)
	{
		if (slot.frameState == 0)
		{
			slot.frameState = 1;
			slot.pollutionId = kTestPollutions[static_cast<size_t>(Rand(static_cast<int>(kTestPollutions.size())))];
		}
	}
	else if (ov == AugmentTestRefreshOverride::ForceAmplify)
	{
		if (slot.frameState == 0 || slot.frameState == 1)
		{
			if (wasPolluted)
			{
				slot.pollutionId.clear();
				mPurifiedTimers[static_cast<size_t>(theSlot)] = 0.45f;
			}
			slot.frameState = 2;
			slot.effectiveTier = std::min(3, slot.effectiveTier + 1);
			slot.promotionSteps = std::min(2, slot.promotionSteps + 1);
			mPromotedTimers[static_cast<size_t>(theSlot)] = 0.50f;
		}
		else if (slot.frameState == 2 && slot.effectiveTier < 3)
		{
			slot.effectiveTier = 3;
			slot.promotionSteps = 2;
			mPromotedTimers[static_cast<size_t>(theSlot)] = 0.50f;
		}
	}
	else if (ov == AugmentTestRefreshOverride::ForcePact)
	{
		if (slot.frameState == 0 || slot.frameState == 1)
		{
			slot.frameState = 3;
			slot.effectiveTier = std::min(3, slot.effectiveTier + 1);
			slot.promotionSteps = std::min(2, slot.promotionSteps + 1);
			if (slot.pollutionId.empty())
				slot.pollutionId = kTestPollutions[static_cast<size_t>(Rand(static_cast<int>(kTestPollutions.size())))];
			mPromotedTimers[static_cast<size_t>(theSlot)] = 0.50f;
		}
		else if (slot.frameState == 3 && slot.effectiveTier < 3)
		{
			slot.effectiveTier = 3;
			slot.promotionSteps = 2;
			mPromotedTimers[static_cast<size_t>(theSlot)] = 0.50f;
		}
	}
	else if (ov == AugmentTestRefreshOverride::ForceDoublePrismatic)
	{
		if (slot.frameState == 0 || slot.frameState == 1)
		{
			if (wasPolluted)
			{
				slot.pollutionId.clear();
				mPurifiedTimers[static_cast<size_t>(theSlot)] = 0.45f;
			}
			slot.frameState = 2;
		}
		slot.effectiveTier = 3;
		slot.promotionSteps = 2;
		mPromotedTimers[static_cast<size_t>(theSlot)] = 0.50f;
	}
	else
	{
		// Default live probabilities simulation
		if (slot.frameState == 0 && Rand(100) < 8)
		{
			slot.frameState = 1;
			slot.pollutionId = kTestPollutions[static_cast<size_t>(Rand(static_cast<int>(kTestPollutions.size())))];
		}
		else if ((slot.frameState == 0 || slot.frameState == 1) && Rand(100) < 9)
		{
			if (Rand(100) < 45)
			{
				if (wasPolluted)
				{
					slot.pollutionId.clear();
					mPurifiedTimers[static_cast<size_t>(theSlot)] = 0.45f;
				}
				slot.frameState = 2;
			}
			else
			{
				slot.frameState = 3;
				if (slot.pollutionId.empty())
					slot.pollutionId = kTestPollutions[static_cast<size_t>(Rand(static_cast<int>(kTestPollutions.size())))];
			}
			slot.effectiveTier = std::min(3, slot.effectiveTier + 1);
			slot.promotionSteps = std::min(2, slot.promotionSteps + 1);
			mPromotedTimers[static_cast<size_t>(theSlot)] = 0.50f;
		}
	}

	mPerkOptions[static_cast<size_t>(theSlot)] = PickPerkForTier(
		static_cast<RelayPerkQuality>(std::clamp(slot.effectiveTier, 1, 3)),
		mPerkOptions[static_cast<size_t>(theSlot)]);
	mNotice.clear();
	mNoticeIsError = false;
	mApp->PlaySample(Sexy::SOUND_TAP);
}

void AugmentTestDraftDialog::PickPlantSlot(int theSlot)
{
	if (theSlot < 0 || theSlot >= 3)
		return;
	const SeedType picked = mPlantOptions[static_cast<size_t>(theSlot)];
	auto& seeds = mApp->mAugmentTest.seeds;
	if (std::ranges::find(seeds, picked) == seeds.end() && seeds.size() < SEEDBANK_MAX)
	{
		seeds.push_back(picked);
		if (mApp->mBoard && mApp->mBoard->mSeedBank)
		{
			for (int i = 0; i < mApp->mBoard->mSeedBank->mNumPackets; ++i)
			{
				auto& pkt = mApp->mBoard->mSeedBank->mSeedPackets[i];
				if (pkt.mPacketType == SEED_NONE)
				{
					Plant::PreloadPlantResources(picked);
					pkt.SetPacketType(picked, SEED_NONE);
					pkt.Activate();
					break;
				}
			}
		}
	}
	AdvanceQueueAfterPick();
}

void AugmentTestDraftDialog::PickHexSlot(int theSlot)
{
	if (theSlot < 0 || theSlot >= 3)
		return;
	const auto* perk = mPerkOptions[static_cast<size_t>(theSlot)];
	const auto& slot = mPerkSlots[static_cast<size_t>(theSlot)];
	const auto quality = static_cast<RelayPerkQuality>(std::clamp(slot.effectiveTier, 1, 3));
	if (perk)
	{
		if (!slot.pollutionId.empty())
		{
			for (size_t i = 0; i < PersonalCorruptionAffixDefinitions.size(); ++i)
			{
				if (PersonalCorruptionAffixDefinitions[i].id == slot.pollutionId)
				{
					mApp->mAugmentTest.personalCorruptionTiers[i] = std::max(
						mApp->mAugmentTest.personalCorruptionTiers[i],
						std::clamp(slot.effectiveTier, 1, 3));
					break;
				}
			}
		}
		if (perk->effect == RelayPerkEffect::Transmutation)
		{
			InitTransmutation(slot.frameState == 1 || slot.frameState == 3);
			return;
		}
		auto& perks = mApp->mAugmentTest.perks;
		const auto it = std::ranges::find_if(perks, [&](const auto& h) {
			return h.definition == perk && h.quality == quality;
		});
		if (it == perks.end())
			perks.push_back({perk, quality, 1});
		else if (perk->maxLevel <= 0 || it->level < perk->maxLevel)
			++it->level;
		mApp->ApplyAugmentTestPerks();
	}
	AdvanceQueueAfterPick();
}

void AugmentTestDraftDialog::AdvanceQueueAfterPick()
{
	mApp->PlaySample(Sexy::SOUND_TAP);
	if (mMode == Mode::ScoreQueue)
	{
		if (mShowingPlant && mPlantRound < mPlantTotal)
		{
			++mPlantRound;
			InitPlantRound();
			return;
		}
		if (mShowingPlant && mHexTotal > 0)
		{
			mHexRound = 1;
			InitHexRound();
			return;
		}
		if (!mShowingPlant && mHexRound < mHexTotal)
		{
			++mHexRound;
			InitHexRound();
			return;
		}
	}
	mApp->KillDialog(DIALOG_AUGMENT_TEST_DRAFT);
}

void AugmentTestDraftDialog::Update()
{
	LawnDialog::Update();
	if (mShowingTransmutation)
	{
		if (mTransmuteTicks < SeedChooserScreen::TransmutationAnimationTicks)
			++mTransmuteTicks;
	}
	else if (!mShowingPlant)
	{
		for (size_t i = 0; i < 3; ++i)
		{
			if (mPurifiedTimers[i] > 0.0f)
				mPurifiedTimers[i] = std::max(0.0f, mPurifiedTimers[i] - 0.01f);
			if (mPromotedTimers[i] > 0.0f)
				mPromotedTimers[i] = std::max(0.0f, mPromotedTimers[i] - 0.01f);
		}
	}
	MarkDirty();
}

void AugmentTestDraftDialog::Draw(Graphics* g)
{
	g->SetColor(Color(0, 0, 0, 145));
	g->FillFullScreenRect(Rect(0, 0, mWidth, mHeight));

	const int mouseX = mWidgetManager ? mWidgetManager->mLastMouseX - mX : -9999;
	const int mouseY = mWidgetManager ? mWidgetManager->mLastMouseY - mY : -9999;
	const double timeSec = static_cast<double>(SDL_GetTicks()) / 1000.0;

	if (mShowingTransmutation && mTransmuteSource)
	{
		SeedChooserScreen::DrawTransmutationCards(
			g, *mApp, mWidth, *mTransmuteSource, mTransmuteQuality, mTransmuteRewards, mTransmuteTicks);
		if (!mNotice.empty())
		{
			RelaySlateUi::DrawTextClipped(g, mNotice, RelaySlateUi::BodyFont(), Color(255, 198, 128),
				{24, mHeight - 134, mWidth - 48, 28}, DS_ALIGN_CENTER);
		}
		if (mTransmuteTicks >= SeedChooserScreen::TransmutationAnimationTicks)
		{
			const auto box = RelayDraftUi::ComputeTransmutationContinueRect(mWidth);
			const bool hovered = box.Contains(mouseX, mouseY);
			const bool pressed = mPressedHit.kind == RelayDraftUi::HitKind::Skip;
			RelayDraftUi::DrawHandPaintedPrimaryButton(
				g, *mApp, box, mApp->GetString("RELAY_ONLINE_CONTINUE", "Continue"),
				pressed, hovered, true, Color(245, 215, 110));
		}
		return;
	}

	const bool scoreMode = mApp->mAugmentTest.draftScoreMode;
	const auto draftMode = scoreMode ? RelayDraftUi::DraftGameMode::Score : RelayDraftUi::DraftGameMode::Race;
	const int liveSun = LiveStageSun();

	if (mShowingPlant)
	{
		RelayDraftUi::PlantDraftViewModel vm;
		vm.mHeader.mMode = draftMode;
		vm.mHeader.mQueueCurrent = mPlantRound;
		vm.mHeader.mQueueTotal = std::max(1, mPlantTotal);
		vm.mHeader.mCoinBalance = mApp->mAugmentTest.coins;
		vm.mHeader.mShowStageSun = scoreMode;
		vm.mHeader.mStageSunBalance = liveSun;
		vm.mTitle = mApp->GetString("RELAY_DRAFT_PLANT_TITLE", "Choose a Plant Card");
		vm.mOptionCount = 3;
		vm.mInteractive = true;
		vm.mStatusNotice = mNotice;
		vm.mNoticeIsError = mNoticeIsError;
		const int baseSun = ConfigSunCostForTier(0);
		for (int i = 0; i < 3; ++i)
		{
			RelayDraftUi::DraftRefreshSlotState r;
			r.mVisible = true;
			r.mCoinCost = RefreshCoinCost(true, i);
			r.mUseDualSunCost = scoreMode;
			r.mBaseSunCost = baseSun;
			r.mSunCost = RefreshSunCost(true, i);
			r.SyncDerivedFlags(mApp->mAugmentTest.coins, liveSun, true, true);
			vm.mSlots[static_cast<size_t>(i)] = RelayDraftUi::BuildPlantSlotState(*mApp, mPlantOptions[static_cast<size_t>(i)], r);
		}
		RelayDraftUi::DrawPlantDraft(g, *mApp, vm, mWidth, mouseX, mouseY, mPressedHit, timeSec, mStageInfoTooltipPinned);
		return;
	}

	RelayDraftUi::HexDraftViewModel vm;
	vm.mHeader.mMode = draftMode;
	vm.mHeader.mQueueCurrent = std::max(1, mHexRound);
	vm.mHeader.mQueueTotal = std::max(1, mHexTotal);
	vm.mHeader.mCoinBalance = mApp->mAugmentTest.coins;
	vm.mHeader.mShowStageSun = scoreMode;
	vm.mHeader.mStageSunBalance = liveSun;
	vm.mTitle = mApp->GetString("RELAY_OPENING_PERK_TITLE", "Choose an Augment");
	vm.mOptionCount = 3;
	vm.mInteractive = true;
	vm.mLowFxMode = mApp->mClientSettings.mReduceHighWaveEffects;
	vm.mShowSkipButton = true;
	vm.mSkipLabel = mApp->GetString("RELAY_OPENING_SKIP", "Skip");
	vm.mSkipEnabled = true;
	vm.mStatusNotice = mNotice;
	vm.mNoticeIsError = mNoticeIsError;
	const int baseSun = ConfigSunCostForTier(0);
	for (int i = 0; i < 3; ++i)
	{
		const auto& sm = mPerkSlots[static_cast<size_t>(i)];
		const auto quality = static_cast<RelayPerkQuality>(std::clamp(sm.effectiveTier, 1, 3));
		RelayDraftUi::DraftRefreshSlotState r;
		r.mVisible = true;
		r.mCoinCost = 0;
		r.mUseDualSunCost = scoreMode;
		r.mBaseSunCost = 0;
		r.mSunCost = 0;
		r.SyncDerivedFlags(mApp->mAugmentTest.coins, liveSun, false, true);
		vm.mSlots[static_cast<size_t>(i)] = RelayDraftUi::BuildHexSlotState(
			*mApp, *mPerkOptions[static_cast<size_t>(i)], quality, false, r,
			sm.frameState, sm.promotionSteps, sm.pollutionId,
			mPurifiedTimers[static_cast<size_t>(i)], mPromotedTimers[static_cast<size_t>(i)]);
	}
	RelayDraftUi::DrawHexDraft(g, *mApp, vm, mWidth, mouseX, mouseY, mPressedHit, timeSec);
}

void AugmentTestDraftDialog::MouseDown(int x, int y, int theClickCount)
{
	if (theClickCount <= 0)
		return;
	if (mShowingTransmutation)
	{
		if (mTransmuteTicks >= SeedChooserScreen::TransmutationAnimationTicks &&
			RelayDraftUi::ComputeTransmutationContinueRect(mWidth).Contains(x, y))
		{
			mPressedHit = {RelayDraftUi::HitKind::Skip, 0};
		}
		return;
	}
	if (mShowingPlant)
	{
		const auto layout = RelayDraftUi::ComputePlantDraftLayout(mWidth, 3);
		mPressedHit = RelayDraftUi::HitTestPlantDraft(layout, true, x, y);
		if (mPressedHit.kind == RelayDraftUi::HitKind::StageInfoPill)
		{
			mStageInfoTooltipPinned = !mStageInfoTooltipPinned;
			mPressedHit = {};
		}
		return;
	}
	const auto layout = RelayDraftUi::ComputeHexDraftLayout(mWidth, 3);
	mPressedHit = RelayDraftUi::HitTestHexDraft(layout, true, true, x, y);
}

void AugmentTestDraftDialog::MouseUp(int x, int y, int theClickCount)
{
	const auto pressed = mPressedHit;
	mPressedHit = {};
	if (theClickCount <= 0)
		return;
	if (mShowingTransmutation)
	{
		if (pressed.kind == RelayDraftUi::HitKind::Skip &&
			mTransmuteTicks >= SeedChooserScreen::TransmutationAnimationTicks &&
			RelayDraftUi::ComputeTransmutationContinueRect(mWidth).Contains(x, y))
		{
			for (const auto& reward : mTransmuteRewards)
			{
				if (!reward.definition)
					continue;
				auto& perks = mApp->mAugmentTest.perks;
				const auto it = std::ranges::find_if(perks, [&](const auto& h) {
					return h.definition == reward.definition && h.quality == reward.quality;
				});
				if (it == perks.end())
					perks.push_back({reward.definition, reward.quality, 1, true});
				else if (reward.definition->maxLevel <= 0 || it->level < reward.definition->maxLevel)
					++it->level;
			}
			mApp->ApplyAugmentTestPerks();
			mTransmuteRewards.clear();
			AdvanceQueueAfterPick();
		}
		return;
	}
	if (mShowingPlant)
	{
		const auto layout = RelayDraftUi::ComputePlantDraftLayout(mWidth, 3);
		const auto hit = RelayDraftUi::HitTestPlantDraft(layout, true, x, y);
		if (hit.kind != pressed.kind || hit.index != pressed.index)
			return;
		if (hit.kind == RelayDraftUi::HitKind::Card)
			PickPlantSlot(hit.index);
		else if (hit.kind == RelayDraftUi::HitKind::Refresh)
			RefreshPlantSlot(hit.index);
		return;
	}
	const auto layout = RelayDraftUi::ComputeHexDraftLayout(mWidth, 3);
	const auto hit = RelayDraftUi::HitTestHexDraft(layout, true, true, x, y);
	if (hit.kind != pressed.kind || hit.index != pressed.index)
		return;
	if (hit.kind == RelayDraftUi::HitKind::Card)
		PickHexSlot(hit.index);
	else if (hit.kind == RelayDraftUi::HitKind::Refresh)
		RefreshHexSlot(hit.index);
	else if (hit.kind == RelayDraftUi::HitKind::Skip)
		AdvanceQueueAfterPick();
}

void AugmentTestDraftDialog::KeyDown(KeyCode theKey)
{
	if (theKey == KEYCODE_ESCAPE)
		mApp->KillDialog(DIALOG_AUGMENT_TEST_DRAFT);
}
