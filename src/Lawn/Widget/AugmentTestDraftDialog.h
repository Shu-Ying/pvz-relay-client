#pragma once

#include "LawnDialog.h"
#include "RelayDraftUi.h"
#include "../System/RelayClient.h"
#include "../System/RelayPerks.h"
#include <array>
#include <vector>

class AugmentTestDraftDialog final : public LawnDialog
{
public:
	enum class Mode
	{
		PlantSingle = 0,
		HexSingle = 1,
		ScoreQueue = 2,
		TransmutationClean = 3,
		TransmutationPolluted = 4,
	};

	AugmentTestDraftDialog(LawnApp* theApp, Mode theMode, int thePlantQueueCount = 5, int theHexQueueCount = 3);
	void Update() override;
	void Draw(Graphics* g) override;
	bool WantsWideMouse(int x, int y) override;
	void MouseDown(int x, int y, int theClickCount) override;
	void MouseUp(int x, int y, int theClickCount) override;
	void KeyDown(KeyCode theKey) override;

private:
	Mode mMode = Mode::PlantSingle;
	bool mShowingPlant = false;
	bool mShowingTransmutation = false;
	int mPlantRound = 1;
	int mPlantTotal = 1;
	int mHexRound = 1;
	int mHexTotal = 1;
	std::array<SeedType, 3> mPlantOptions{SEED_PEASHOOTER, SEED_SNOWPEA, SEED_WALLNUT};
	std::array<unsigned, 3> mPlantRefreshCounts{};
	std::array<const RelayPerkDefinition*, 3> mPerkOptions{};
	std::array<RelayClient::HexSlotState, 3> mPerkSlots{};
	std::array<unsigned, 3> mPerkRefreshCounts{};
	std::array<float, 3> mPurifiedTimers{};
	std::array<float, 3> mPromotedTimers{};
	const RelayPerkDefinition* mTransmuteSource = nullptr;
	RelayPerkQuality mTransmuteQuality = RelayPerkQuality::Prismatic;
	std::vector<RelayPerkState::HeldPerk> mTransmuteRewards;
	int mTransmuteTicks = 0;
	RelayDraftUi::HitResult mPressedHit{};
	bool mStageInfoTooltipPinned = false;
	int mOpenStatWing = 0;
	std::string mNotice;
	bool mNoticeIsError = false;
	int mFreeRerollCharges = 0;

	void InitPlantRound();
	void InitHexRound();
	void InitTransmutation(bool thePolluted);
	void RefreshPlantSlot(int theSlot);
	void RefreshHexSlot(int theSlot);
	void PickPlantSlot(int theSlot);
	void PickHexSlot(int theSlot);
	void AdvanceQueueAfterPick();
	int RefreshCoinCost(bool theIsPlant, int theSlot) const;
	int RefreshSunCost(bool theIsPlant, int theSlot) const;
	int LiveStageSun() const;
	void SpendSandboxResources(int theCoinDisplayCost, int theSunCost);
	const RelayPerkDefinition* PickPerkForTier(RelayPerkQuality theQuality, const RelayPerkDefinition* theExclude = nullptr) const;
};
