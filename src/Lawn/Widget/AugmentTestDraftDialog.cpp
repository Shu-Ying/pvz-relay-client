#include "AugmentTestDraftDialog.h"
#include "RelaySlateUi.h"
#include "../System/Chat.h"

#include "../../LawnApp.h"
#include "../Board.h"
#include "../SeedPacket.h"
#include "../System/ActiveGameConfig.h"
#include "../System/ExtensionPlants.h"
#include "../System/ScoreModeRules.h"
#include "SeedChooserScreen.h"
#include "graphics/GLInterface.h"
#include "widget/WidgetManager.h"
#include <optional>
#include <algorithm>
#include <format>

namespace
{
constexpr std::array<int, 4> kTestRefreshCoins{50, 100, 200, 400};
constexpr std::array<int, 6> kDefaultSunCosts{5, 25, 50, 100, 200, 400};

void ApplyTestPollution(AugmentTestSetup& setup, const RelayClient::HexSlotState& slot)
{
	for (size_t i=0; i<PersonalCorruptionAffixDefinitions.size(); ++i)
	{
		const auto& def=PersonalCorruptionAffixDefinitions[i];
		if (def.id==slot.pollutionId)
		{
			if (def.IsMultiplicativeBp())
				setup.pickedMultiplicativeBp[i - 7].push_back(def.ValueBp(slot.effectiveTier));
			else
				setup.pickedStats[i]=std::min(def.Cap(),setup.pickedStats[i]+def.Value(slot.effectiveTier));
		}
	}
	for (size_t i=0; i<ScoreTraits.size(); ++i)
		if (!IsEnemyHexRetired(ScoreTraits[i]) && EnemyHexDefinitions[size_t(ScoreTraits[i])].id==slot.pollutionId) setup.pickedTraits|=1U<<i;
}

void RollTestPollution(const AugmentTestSetup& setup, RelayClient::HexSlotState& slot,
	const RelayClient::HexSlotState* previous = nullptr)
{
	if (slot.frameState != 1 && slot.frameState != 3) return;
	std::vector<std::string> pool;
	int best=0, denominator=1;
	std::string fallback;
	if (setup.draftScoreMode && slot.effectiveTier == 3)
	{
		const auto held=setup.BuildPersonalCorruption();
		for (auto hex : ScoreTraits)
			if (!IsEnemyHexRetired(hex) && !held.HasPrismatic(hex) &&
				!setup.enemyHexes[size_t(hex)])
				pool.emplace_back(EnemyHexDefinitions[size_t(hex)].id);
	}
	else for (size_t i=0; i<PersonalCorruptionAffixDefinitions.size(); ++i)
	{
		if (i == (setup.draftScoreMode ? 5 : 6)) continue;
		const auto& def=PersonalCorruptionAffixDefinitions[i];
		int value = 0;
		int remaining = 0;
		if (def.IsMultiplicativeBp())
		{
			value = def.ValueBp(slot.effectiveTier);
			const int curBp = setup.Effective(i);
			const int capBp = def.CapBp();
			if (value <= 0 || curBp >= capBp) continue;
			const int nextBp = CombineMultiplicativeBp(curBp, value, capBp);
			remaining = nextBp - curBp;
		}
		else
		{
			value = def.Value(slot.effectiveTier);
			remaining = def.Cap() - setup.Effective(i);
		}
		if (value<=0 || remaining<=0) continue;
		if (remaining*2>=value) pool.emplace_back(def.id);
		if (static_cast<int64_t>(remaining) * denominator > static_cast<int64_t>(best) * value)
		{
			best=remaining;
			denominator=value;
			fallback=def.id;
		}
	}
	if (pool.empty() && !fallback.empty()) pool.push_back(fallback);
	if (!pool.empty()) slot.pollutionId=pool[Rand(int(pool.size()))];
	else if (slot.frameState==3 && previous) slot=*previous;
	else
	{
		slot.frameState=0;
		slot.pollutionId.clear();
		slot.effectiveTier=std::max(1,slot.effectiveTier-slot.promotionSteps);
		slot.promotionSteps=0;
	}
}

void PreviewRefresh(const AugmentTestSetup& setup, RelayClient::HexSlotState& slot,
	AugmentTestRefreshOverride preset = AugmentTestRefreshOverride::Default)
{
	using Override = AugmentTestRefreshOverride;
	slot.nextRerollGuarantee = 0;
	if (slot.effectiveTier >= 3 || preset == Override::NoPreview) return;
	auto chance = [](const char* key, double fallback) {
		return ActiveGameConfig::Number(std::string("hex_corruption.") + key, fallback, 0, 1);
	};
	const double amp = slot.frameState == 3 ? 0 : slot.frameState == 2 ? chance("secondStepAmpChance", .04)
		: slot.frameState == 1 ? chance("ampChanceFromPolluted", .03) : chance("ampChanceFromClean", .06);
	const double pact = slot.frameState == 2 ? 0 : slot.frameState == 3 ? chance("secondStepPactChance", .05)
		: chance("pactChance", .07);
	const double roll = Rand(10000) / 10000.0;
	int next = roll < amp ? 1 : roll < amp + pact ? 2 : 0;
	if (preset == Override::ForceAmplify) next = 1;
	if (preset == Override::ForcePact) next = 2;
	if (preset == Override::ForceDoublePrismatic) next = slot.frameState == 3 ? 2 : 1;
	if (next == 2 && slot.frameState != 2)
	{
		auto target = slot;
		target.frameState = 3;
		++target.effectiveTier;
		RollTestPollution(setup, target);
		if (!target.pollutionId.empty()) slot.nextRerollGuarantee = 2;
	}
	if (next == 1 && slot.frameState != 3) slot.nextRerollGuarantee = 1;
}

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
	mClip = false;
	Resize(0, 0, BOARD_WIDTH, BOARD_HEIGHT);
	if (mApp->mAugmentTest.draftScoreMode && mApp->GetRelayPerks().HasScoreFrugalReroll())
		mFreeRerollCharges = ScoreModeRules::FrugalRerollChargesPerStage();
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
	const int stageIdx = std::clamp(mApp->mAugmentTest.scoreStageIndex, 1, ScoreModeRules::kStageCount);
	std::vector<const RelayPerkDefinition*> cands;
	for (const auto& perk : GetRelayPerkDefinitions())
	{
		if (&perk == theExclude || !perk.Enabled())
			continue;
		if (mApp->mAugmentTest.draftScoreMode && ScoreModeRules::IsBannedHex(perk.id))
			continue;
		if (ScoreModeRules::IsScoreExclusiveHex(perk.id))
		{
			if (!mApp->mAugmentTest.draftScoreMode || stageIdx > ScoreModeRules::ScoreExclusiveHexMaxStage(perk.id))
				continue;
		}
		if (perk.SupportsQuality(theQuality))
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
		}
		else if (preset == AugmentTestDraftPreset::FourStateMixed)
		{
			if (i == 0)
			{
				slot.frameState = 1;
				slot.effectiveTier = 2;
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
			}
			else
			{
				slot.frameState = 1;
			}
		}
		else
		{
			slot.effectiveTier = 1 + Rand(3);
			slot.frameState = Rand(10000) < 10000 * ActiveGameConfig::Number("hex_corruption.initialSlotPolluteChance", .35, 0, 1) ? 1 : 0;
		}
		const auto& setup = mApp->mAugmentTest;
		using Override = AugmentTestRefreshOverride;
		const auto ov = i == static_cast<size_t>(setup.previewSlot) ? setup.refreshOverride : Override::Default;
		if (ov == Override::ForceDoublePrismatic)
		{
			slot.frameState = slot.frameState == 3 ? 3 : 2;
			slot.effectiveTier = 2;
			slot.promotionSteps = 1;
		}
		RollTestPollution(setup, slot);
		PreviewRefresh(setup, slot, ov);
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
		RelayClient::HexSlotState printed;
		printed.frameState=1;
		printed.effectiveTier=3;
		RollTestPollution(mApp->mAugmentTest,printed);
		if (printed.pollutionId.empty()) return;
		ApplyTestPollution(mApp->mAugmentTest,printed);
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
	const bool useFree = mApp->mAugmentTest.draftScoreMode && mFreeRerollCharges > 0;
	if (useFree)
	{
		--mFreeRerollCharges;
	}
	else
	{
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
	auto& slot = mPerkSlots[static_cast<size_t>(theSlot)];
	const bool useFree = mApp->mAugmentTest.draftScoreMode && mFreeRerollCharges > 0;
	if (useFree)
	{
		--mFreeRerollCharges;
	}
	else
	{
		// Test level hex refresh has no resource consumption (coins/sun are not deducted),
		// but tracks tier advancement so Frugal Reroll tier freeze can be verified.
		auto& cnt = mPerkRefreshCounts[static_cast<size_t>(theSlot)];
		cnt = std::min<unsigned>(cnt + 1, static_cast<unsigned>(kTestRefreshCoins.size() - 1));
		if (mApp->mAugmentTest.draftScoreMode)
			slot.rerollTier = std::min(slot.rerollTier + 1, 5);
	}

	const auto previous = slot;
	const auto idx = static_cast<size_t>(theSlot);
	const int next = slot.nextRerollGuarantee;
	slot.pollutionId.clear();
	if (next && slot.effectiveTier < 3)
	{
		slot.frameState = next == 1 ? 2 : 3;
		++slot.effectiveTier;
		++slot.promotionSteps;
	}
	else if (slot.frameState == 1)
		slot.frameState = 0;
	RollTestPollution(mApp->mAugmentTest, slot, &previous);
	if (slot.frameState == 1)
	{
		slot.frameState = 0;
		slot.pollutionId.clear();
	}
	if (slot.effectiveTier > previous.effectiveTier)
	{
		mPromotedTimers[idx] = 0.50f;
		if (previous.frameState == 1 && slot.frameState == 2)
			mPurifiedTimers[idx] = 0.45f;
	}
	PreviewRefresh(mApp->mAugmentTest, slot);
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
			ApplyTestPollution(mApp->mAugmentTest,slot);
			mApp->mAugmentTest.pickedCorruptionHistory.push_back(
				{PersonalCorruptionEntry{slot.pollutionId, std::clamp(slot.effectiveTier, 1, 3)}, slot.frameState == 3});
			if (slot.frameState==3) Chat::Pact(*mApp,0,{},slot.pollutionId,slot.effectiveTier,true);
		}
		if (perk->effect == RelayPerkEffect::Transmutation)
		{
			InitTransmutation(false);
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
		if (mApp->mAugmentTest.draftScoreMode && perk->effect == RelayPerkEffect::ScoreFrugalReroll)
			mFreeRerollCharges = ScoreModeRules::FrugalRerollChargesPerStage();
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

bool AugmentTestDraftDialog::WantsWideMouse(int x, int y)
{
	if (mShowingPlant || mShowingTransmutation)
		return false;
	const auto layout = RelayDraftUi::ComputeHexDraftLayout(mWidth, 3);
	const auto stats = RelayDraftUi::BuildHexDraftStats(*mApp, mApp->mBoard, mOpenStatWing);
	return RelayDraftUi::WantsHexStatWingsMouse(layout, stats, x, y);
}

void AugmentTestDraftDialog::Draw(Graphics* g)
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
		const int freeMax = ScoreModeRules::FrugalRerollChargesPerStage();
		for (int i = 0; i < 3; ++i)
		{
			RelayDraftUi::DraftRefreshSlotState r;
			r.mVisible = true;
			r.mCoinCost = RefreshCoinCost(true, i);
			r.mUseDualSunCost = scoreMode;
			r.mBaseSunCost = baseSun;
			r.mSunCost = RefreshSunCost(true, i);
			r.mFreeRerollCharges = scoreMode ? mFreeRerollCharges : 0;
			r.mFreeRerollMax = freeMax;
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
	const int freeMax = ScoreModeRules::FrugalRerollChargesPerStage();
	for (int i = 0; i < 3; ++i)
	{
		const auto& sm = mPerkSlots[static_cast<size_t>(i)];
		const auto quality = static_cast<RelayPerkQuality>(std::clamp(sm.effectiveTier, 1, 3));
		RelayDraftUi::DraftRefreshSlotState r;
		r.mVisible = true;
		r.mCoinCost = 0;
		r.mUseDualSunCost = scoreMode;
		r.mBaseSunCost = baseSun;
		r.mSunCost = RefreshSunCost(false, i);
		r.mFreeRerollCharges = scoreMode ? mFreeRerollCharges : 0;
		r.mFreeRerollMax = freeMax;
		r.SyncDerivedFlags(mApp->mAugmentTest.coins, liveSun, false, true);
		vm.mSlots[static_cast<size_t>(i)] = RelayDraftUi::BuildHexSlotState(
			*mApp, *mPerkOptions[static_cast<size_t>(i)], quality, false, r,
			sm.frameState, sm.promotionSteps, sm.pollutionId,
			mPurifiedTimers[static_cast<size_t>(i)], mPromotedTimers[static_cast<size_t>(i)]);
		vm.mSlots[i].mNextRerollGuarantee = sm.nextRerollGuarantee;
	}
	vm.mShowStatPanels = true;
	vm.mStats = RelayDraftUi::BuildHexDraftStats(*mApp, mApp->mBoard, mOpenStatWing);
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
	const auto stats = RelayDraftUi::BuildHexDraftStats(*mApp, mApp->mBoard, mOpenStatWing);
	const auto wings = RelayDraftUi::ComputeHexStatWingsLayout(
		layout, stats.mVisibleLeftX, stats.mVisibleRightX, stats.mTopSafeY, stats.mBottomSafeY, stats.mHasStageSun);
	if (!wings.expanded)
	{
		const auto hit = RelayDraftUi::HitTestHexDraftWithWings(layout, wings, mOpenStatWing, true, true, x, y);
		if (hit.kind == RelayDraftUi::HitKind::StatWingToggleLeft)
		{
			mOpenStatWing = (mOpenStatWing == 1) ? 0 : 1;
			mPressedHit = {};
			mApp->PlaySample(Sexy::SOUND_TAP);
			MarkDirty();
			return;
		}
		if (hit.kind == RelayDraftUi::HitKind::StatWingToggleRight)
		{
			mOpenStatWing = (mOpenStatWing == 2) ? 0 : 2;
			mPressedHit = {};
			mApp->PlaySample(Sexy::SOUND_TAP);
			MarkDirty();
			return;
		}
		if (hit.kind == RelayDraftUi::HitKind::StatWingBody)
		{
			mPressedHit = {};
			return;
		}
		if (mOpenStatWing != 0)
		{
			mOpenStatWing = 0;
			mPressedHit = {};
			MarkDirty();
			return;
		}
	}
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
	{
		if (!mShowingPlant && !mShowingTransmutation && mOpenStatWing != 0)
		{
			mOpenStatWing = 0;
			MarkDirty();
			return;
		}
		mApp->KillDialog(DIALOG_AUGMENT_TEST_DRAFT);
	}
}
