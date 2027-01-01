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

#ifndef __BOARD_H__
#define __BOARD_H__

#include "System/PlantElements.h"
#include "System/EnemyHex.h"
#include "System/RelayCoopFrameMath.h"
#include "System/RelayClient.h"
#include "System/WaterwayTracks.h"
#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <unordered_map>
#include <unordered_set>

#include "../ConstEnums.h"
#include "../PvzpLib/DataArray.h"
#include "widget/Widget.h"
#include "widget/ButtonListener.h"

#include "Plant.h"
#include "Zombie.h"
#include "Projectile.h"
#include "Coin.h"
#include "LawnMower.h"
#include "GridItem.h"
#include "System/PlantStars.h"
#include "System/PlantStatusView.h"
#include "System/BattleHud.h"
#include "System/BattleLighting.h"
#include "System/WidescreenBush.h"
#include "System/AcidRain.h"

namespace LawnEnvironment { struct Fog; struct Rain; struct Snow; struct LightSource; }

using namespace Sexy;

constexpr const int MAX_GRID_SIZE_X = 9;
constexpr const int MAX_GRID_SIZE_Y = 6;
constexpr const int MAX_ZOMBIES_IN_WAVE = 200;
constexpr const int MAX_ZOMBIE_WAVES = 100;
constexpr const int MAX_GRAVE_STONES = MAX_GRID_SIZE_X * MAX_GRID_SIZE_Y;
constexpr const int MAX_POOL_GRID_SIZE = 10;
constexpr const int PROGRESS_METER_COUNTER = 150;
constexpr int RoomInitialSeedSlots = 6;
constexpr int RoomLegacySeedSlots = 5;
constexpr int RoomSeedPoolSize = NUM_SEEDS_IN_CHOOSER;

class LawnApp;
struct RelayPerkDefinition;
class CursorObject;
class CursorPreview;
class GameButton;
class MessageWidget;
class SeedBank;
class ToolTipWidget;
class CutScene;
class Challenge;
class Reanimation;
class DataSync;
class PvzpParticleSystem;
namespace Sexy
{
	class Graphics;
	class ButtonWidget;
	class WidgetManager;
	class Image;
	class MTRand;
}

class HitResult
{
public:
	void*							mObject;
	GameObjectType					mObjectType;
};

class RenderItem
{
public:
	RenderObjectType				mRenderObjectType;
	int								mZPos;
	union
	{
		GameObject*					mGameObject;
		Plant*						mPlant;
		Zombie*						mZombie;
		Coin*						mCoin;
		Projectile*					mProjectile;
		CursorPreview*				mCursorPreview;
		PvzpParticleSystem*			mParticleSytem;
		Reanimation*				mReanimation;
		GridItem*					mGridItem;
		LawnMower*					mMower;
		BossPart					mBossPart;
		int							mBoardGridY;
	};
};
bool RenderItemSortFunc(const RenderItem& theItem1, const RenderItem& theItem2);

struct ZombiePicker
{
	int								mZombieCount;
	int								mZombiePoints;
	int								mZombieTypeCount[NUM_ZOMBIE_TYPES];
	int								mAllWavesZombieTypeCount[NUM_ZOMBIE_TYPES];
};

void						ZombiePickerInitForWave(ZombiePicker* theZombiePicker);
void						ZombiePickerInit(ZombiePicker* theZombiePicker);

struct PlantsOnLawn
{
	Plant*							mUnderPlant;
	Plant*							mPumpkinPlant;
	Plant*							mFlyingPlant;
	Plant*							mNormalPlant;
};

struct BungeeDropGrid
{
	PvzpWeightedGridArray			mGridArray[MAX_GRID_SIZE_X * MAX_GRID_SIZE_Y];
	int								mGridArrayCount;
};

struct DoomRadiationField
{
	int32_t mCenterRow;
	int32_t mCenterCol;
	int32_t mRemainingTimer;
	int32_t mTickTimer;
	int32_t mOwnerPlayerId;
	int64_t mDamageBonusPercent;
	uint8_t mCoopOperator = 0;
};

struct RockChip
{
	float x{}, y{}, vx{}, lift{};
	uint32_t born{};
	bool Pose(uint32_t tick, float& px, float& py, float& angle, Color& tint) const;
};

struct PeaShockwave
{
	static constexpr uint32_t Duration = 28;
	int x = 0;
	int y = 0;
	int radius = 0;
	uint32_t startTick = 0;
	Color color;

	int DrawRadius(uint32_t theTick) const;
	Color DrawColor(uint32_t theTick) const;
	static void Draw(Graphics* g, int theX, int theY, int theRadius, const Color& theColor);
};

struct PotatoScorchField
{
	static constexpr Color Tint{220, 115, 62};
	int mCol;
	int mRow;
	int mRemainingTicks;
	int mOwnerPlayerId;
	int64_t mDamageBonusPercent;
	uint8_t mCoopOperator = 0;
};

struct ElementMistField
{
	int col;
	int row;
	int ticks;
};

struct IceShroomCast
{
	int mOwnerPlayerId;
	int64_t mDamageBonusPercent;
	int mFlatDamage;
	bool mAftershock;
	bool mAbsoluteZero;
	uint64_t mRelaySequence = 0;
	int mSourcePlantId = -1;
	uint8_t mCoopOperator = 0;
};

class Board : public Widget, public ButtonListener
{
	// Keep this outside the raw legacy save region that starts at mPaused.
	// Board-wide monotonic burst ids so plant slot reuse cannot alias bursts.
	int                             mNextBurstId = 0;
	int                             mSunflowerProductionSpeedPercent = 0;
	void                            UpdateSunflowerProductionSpeed();
	struct TapDanceState
	{
		uint64_t mHits = 0;
		uint32_t mLastHitTick = 0;
	};
	std::unordered_map<unsigned int, TapDanceState> mTapDance;
	void                            UpdateTapDance();

public:
	// Live cooperation state sits outside the legacy game-save byte range.
	int                             mCoopSun[2]{};
	std::optional<std::array<uint8_t, NUM_SEEDS_IN_CHOOSER>> mCoopPartnerStars;
	int                             mCoopButterCooldown = 0;
	uint64_t                        mNextDriftwoodNetId = 1;
	uint32_t                        mCoopGrabbedSlotVersion = 0;
	int                             mHoardingCoinRemainder = 0;
	LawnApp*						mApp;
	DataArray<Zombie>				mZombies;
	DataArray<Plant>				mPlants;
	DataArray<Projectile>			mProjectiles;
	DataArray<Coin>					mCoins;
	DataArray<LawnMower>			mLawnMowers;
	DataArray<GridItem>				mGridItems;
	std::unique_ptr<CursorObject>		mCursorObject;
	std::unique_ptr<CursorPreview>		mCursorPreview;
	std::unique_ptr<MessageWidget>		mAdvice;
	std::unique_ptr<SeedBank>			mSeedBank;
	std::unique_ptr<GameButton>			mMenuButton;
	std::unique_ptr<GameButton>			mStoreButton;
	bool							mIgnoreMouseUp;
	int								mSpectatorGiftSlot = -1;
	int								mSpectatorGiftView = 0;
	int								mSpectatorGiftX = 0, mSpectatorGiftY = 0;
	bool							mSpectatorGiftDragged = false;
	int								mRelayAugmentPage = -1;
	uint64_t						mRelaySupportMember = 0;
	std::unique_ptr<ToolTipWidget>		mToolTip;
	std::unique_ptr<CutScene>			mCutScene;
	// Keep new state before the raw legacy save region starting at mPaused.
	std::unordered_map<int, uint32_t> mStagePlantedCounts;
	uint64_t                        mStagePlantSequence = 0;
	bool mFlowerDiscountReady[2] = {false, false};
	std::vector<RenderItem>         mRenderItems;
	BattleLightingFrame             mBattleLighting;
	std::optional<uint32_t>         mLastProjectileLimitLog;
	int32_t							mNextWaveCooldown = 0;
	std::unordered_set<ZombieID>	mIncomingRelayZombies;
	std::unordered_set<ZombieID>	mRelayCreditedKills;
	int								mScoreHoardingCoinRemainder = 0;
	// Race clear money bag (runtime only, never saved).
	bool							mRelayVariantBagSpawned = false;
	bool							mRelayVariantBagCredited = false;
	int								mRelayVariantBagUnits = 0;
	uint64_t						mRelayVariantBagSpawnTicks = 0;
	int								mRelayLastKillX = -1;
	int								mRelayLastKillY = -1;
	// Local HUD only. Keep above mPaused, outside the legacy save block.
	uint64_t                        mScoreDockAutoHideAt = 0;
	uint64_t                        mScoreDockSlideStart = 0;
	float                           mScoreDockSlideFrom = 0.0f;
	float                           mScoreDockSlideT = 0.0f;
	bool                            mScoreDockExpanded = true;
	bool                            mScoreDockAutoHidePending = false;
	// Inspection is tied to a live pointer and the current view, never saved.
	bool mInfoPointerValid = false;
	bool mInfoTouch = false;
	bool mInfoChatOpen = false;
	int mInfoX = 0, mInfoY = 0, mInfoDownX = 0, mInfoDownY = 0;
	int mInfoCell = -1, mInfoSeat = 0;
	char mInfoPhase = 0;
	uint64_t mInfoSince = 0;
	Sexy::Rect mInfoBounds{}, mInfoPanel{};
	void ClearPlantInfoHover();
	void MouseLeave() override;
	void LostFocus() override;
	void MouseWheel(int theDelta) override;
	bool IsPointBlockedByTopHud(int x, int y);
	bool GiftBankHit(int x, int y, HitResult* hit);
	void UpdatePlantInfoHover(bool pool, bool roof);
	void DrawPlantInfoHint(Graphics* g);
	uint32_t                        mStageSunDropCount = 0;
	bool                            mScoreDockPrepStarted = false;
	std::unique_ptr<RelayClient::RoomInfo> mBeforeTestResult;
	bool                            mScoreWeatherPending = false;
	static constexpr int            ScoreFogEntryTicks = 200;
	int                             mScoreFogEntryLeft = 0;
	int								mScoreWaveElapsedMs = 0;
	int								mScoreRushWindowMs = 0;
	bool							mScoreRushUnlocked = false;
	int								mScoreWaveTracked = -1;
	uint32_t						mScoreEndlessBatchSeq = 0;
	int								mScoreEndlessBatchCooldownMs = 0;
	int								mScoreEndlessPeriodicMs = 0;
	bool							mScoreEndlessSweepDone = false;
	int								mScoreTransitionRecycleSun = 0;
	ScoreModeRules::TransitionLedger mScoreTransitionLedger{};
	bool							mScoreStageRecycleSent = false;
	int								mScoreStageRecycleStageIdx = 0;
	std::unordered_map<unsigned int, int> mPortalMowerRows;
	static constexpr int FriendlyIceLifetime = 450;
	static constexpr int IceBlastLifetime = 25;
	static constexpr int FriendlyIceSegmentsPerRow = 4;
	static constexpr int MaxIceBlasts = 8;
	struct FriendlyIceSegment
	{
		float startX = 0.0f;
		float endX = 0.0f;
		int timer = 0;
		bool growing = false;
		unsigned int ownerProjectileId = 0;
		uint64_t order = 0;
	};
	struct IceBlastEffect
	{
		float x = 0.0f;
		float y = 0.0f;
		int timer = 0;
	};
	std::array<std::array<FriendlyIceSegment, FriendlyIceSegmentsPerRow>, MAX_GRID_SIZE_Y> mFriendlyIce{};
	std::array<IceBlastEffect, MaxIceBlasts> mIceBlasts{};
	uint64_t mFriendlyIceOrder = 0;
	int mVaseDropCountdown = 0;
	std::unordered_map<ZombieID, uint32_t> mVaseDropHasteUntil;
	int mAcidRainUntilStart = 0;
	int mAcidRainTicksLeft = 0;
	std::unordered_map<PlantID, AcidRain::PlantExposure> mAcidRainPlants;
	std::unordered_map<ZombieID, AcidRain::Corrosion> mAcidRainZombies;
	PlantID mGoldenSunflowerId = PlantID::PLANTID_NULL;
	PlantID mGoldenFlowerPotId = PlantID::PLANTID_NULL;
	ZombieID mRelayDefeatZombie = ZombieID::ZOMBIEID_NULL;
	uint8_t							mPlanternAura[MAX_GRID_SIZE_X][MAX_GRID_SIZE_Y]{};
	bool							mHasPlanternExposure = false;
	int								bloverHasteTimer = 0;
	std::vector<DoomRadiationField>  mDoomRadiationFields;
	std::vector<PotatoScorchField>   mPotatoScorchFields;
	std::array<RockChip, 64>        mRockChips{};
	std::size_t                     mNextRockChip = 0;
	void                            AddRockChips(float x, float y);
	std::array<PeaShockwave, 32>     mPeaShockwaves{};
	std::size_t                     mNextPeaShockwave = 0;
	void                            AddPeaShockwave(int theX, int theY, int theRadius, const Color& theColor);
	std::vector<ElementMistField>    mElementMistFields;
	struct AbsoluteZeroField
	{
		IceShroomCast mCast;
		int mRemainingTicks;
	};
	std::vector<AbsoluteZeroField>  mAbsoluteZeroFields;
	struct PlantingStars
	{
		int mX;
		int mY;
		int mCount;
		uint32_t mStartTick;
	};
	std::vector<PlantingStars>       mPlantingStars;
	// Detached render layers only. Never enter the gameplay DataArray or saved board region.
	std::vector<std::shared_ptr<Plant>> mBurnAshLayers;
	struct SoulBlastVisual { float x, y; uint32_t tick; };
	std::vector<SoulBlastVisual>     mSoulBlastVisuals;
	static constexpr uint32_t SoulBlastVisualTicks = 40;
	struct ThrowLandingVisual { float x, y; uint32_t tick; };
	std::vector<ThrowLandingVisual> mThrowLandingVisuals;
	static constexpr uint32_t ThrowLandingVisualTicks = 24;
	struct CharmArrivalPulse
	{
		int mRow;
		bool mFromLeft;
		uint32_t mStartTick;
	};
	std::vector<CharmArrivalPulse>   mCharmArrivalPulses;
	struct LightningArcVfx
	{
		float x1 = 0.0f;
		float y1 = 0.0f;
		float x2 = 0.0f;
		float y2 = 0.0f;
		Color color;
		int timer = 0;
		int maxTimer = 18;
		int reedChain = 0; // local lifetime group, never serialized
	};
	static constexpr int MaxReedChains = 24;
	int BeginReedChain();
	std::vector<LightningArcVfx>     mLightningArcs;
	struct ReactionVfx
	{
		enum class Kind : uint8_t { Superconduct, Overload, FrostPoison, PyroPoison };
		Kind kind = Kind::Superconduct;
		float x = 0.0f;
		float y = 0.0f;
		float radius = 0.0f;
		int timer = 0;
		int maxTimer = 20;
	};
	std::vector<ReactionVfx>         mReactionVfxs;
	int32_t							mMeltedIceColumns[MAX_GRID_SIZE_Y]{};
	std::unique_ptr<Challenge>			mChallenge;
	int                             mRelaySupplySun = 0;
	// Fixed for the battle once the seed loadout is chosen.
	int                             mBonusSlotIndex = -1;
	uint32_t                        mRelaySupplyTick = 0;
	bool							mPaused;
	enum class TileTerrain : uint8_t { LAND, POOL };
	enum class WaterFlowDir : uint8_t { END = 1, LEFT, UP, DOWN };
	struct WaterwayMap
	{
		TileTerrain terrain[5][9]{};
		WaterFlowDir flow[5][9]{};
		bool rowHasPool[5]{};
	};
	WaterwayMap						mWaterways;
	std::array<WaterwayTracks::Track, WaterwayTracks::WireTrackCount> mWaterwayTracks{};
	int								mWaterwayDragTrack = -1;
	int								mWaterwayDragStartY = 0;
	int								mWaterwayPreviewRow = -1;
	bool							mHasWaterwayMap = false;
	GridSquareType					mGridSquareType[MAX_GRID_SIZE_X][MAX_GRID_SIZE_Y];
	int32_t							mGridCelLook[MAX_GRID_SIZE_X][MAX_GRID_SIZE_Y];
	int32_t							mGridCelOffset[MAX_GRID_SIZE_X][MAX_GRID_SIZE_Y][2];
	int32_t							mGridCelFog[MAX_GRID_SIZE_X][MAX_GRID_SIZE_Y + 1];
	bool							mEnableGraveStones;
	int32_t							mSpecialGraveStoneX;
	int32_t							mSpecialGraveStoneY;
	float							mFogOffset;
	int32_t							mFogBlownCountDown;
	PlantRowType					mPlantRow[MAX_GRID_SIZE_Y];
	int32_t							mWaveRowGotLawnMowered[MAX_GRID_SIZE_Y];
	int32_t							mBonusLawnMowersRemaining;
	uint32_t						mRelayLightningSeq = 0;
	int32_t							mRelayLightningFlashTicks = 0;
	int mLocalLightningFlashTicks = 0;
	int mLocalLightningFlashDuration = 0;
	int mTestLightningCountdown = 0;
	SeedType                        mChosenPlant = SEED_NONE;
	int                             mChosenSeedSlot = -1;
	int                             mRelayStageSeedSlots = 0;
	int32_t							mIceMinX[MAX_GRID_SIZE_Y];
	int32_t							mIceTimer[MAX_GRID_SIZE_Y];
	ParticleSystemID				mIceParticleID[MAX_GRID_SIZE_Y];
	PvzpSmoothArray					mRowPickingArray[MAX_GRID_SIZE_Y];
	ZombieType						mZombiesInWave[MAX_ZOMBIE_WAVES][MAX_ZOMBIES_IN_WAVE];
	bool							mZombieAllowed[100];
	int32_t							mSunCountDown;
	int32_t							mNumSunsFallen;
	int32_t							mShakeCounter;
	int32_t							mShakeAmountX;
	int32_t							mShakeAmountY;
	BackgroundType					mBackground;
	int32_t							mLevel;
	int32_t							mSodPosition;
	int32_t							mPrevMouseX;
	int32_t							mPrevMouseY;
	int32_t							mSunMoney;
	int32_t							mNumWaves;
	uint32_t						mMainCounter;
	uint32_t						mEffectCounter;
	uint32_t						mBoardUpdateCounter; // ticks since level start; unlike mMainCounter it also advances outside SCENE_PLAYING
	uint32_t						mDrawCount;
	int32_t							mRiseFromGraveCounter;
	int32_t							mOutOfMoneyCounter;
	int32_t							mCurrentWave;
	int32_t							mTotalSpawnedWaves;
	TutorialState					mTutorialState;
	ParticleSystemID				mTutorialParticleID;
	int32_t							mTutorialTimer;
	int32_t							mLastBungeeWave;
	int32_t							mZombieHealthToNextWave;
	int32_t							mZombieHealthWaveStart;
	int32_t							mZombieCountDown;
	int32_t							mZombieCountDownStart;
	int32_t							mHugeWaveCountDown;
	bool							mHelpDisplayed[NUM_ADVICE_TYPES];
	AdviceType						mHelpIndex;
	bool							mFinalBossKilled;
	bool							mShowShovel;
	int32_t							mCoinBankFadeCount;
	DebugTextMode					mDebugTextMode;
	bool							mLevelComplete;
	int32_t							mBoardFadeOutCounter;
	int32_t							mNextSurvivalStageCounter;
	int32_t							mScoreNextMowerCounter;
	bool							mLevelAwardSpawned;
	int32_t							mProgressMeterWidth;
	int32_t							mFlagRaiseCounter;
	int32_t							mIceTrapCounter;
	int32_t							mBoardRandSeed;
	ParticleSystemID				mPoolSparklyParticleID;
	ReanimationID					mFwooshID[MAX_GRID_SIZE_Y][12];
	int32_t							mFwooshCountDown;
	int32_t							mTimeStopCounter;
	bool							mDroppedFirstCoin;
	int32_t							mFinalWaveSoundCounter;
	int32_t							mCobCannonCursorDelayCounter;
	int32_t							mCobCannonMouseX;
	int32_t							mCobCannonMouseY;
	bool							mKilledYeti;
	bool							mMustacheMode;
	bool							mSuperMowerMode;
	bool							mFutureMode;
	bool							mPinataMode;
	bool							mDanceMode;
	bool							mDaisyMode;
	bool							mSukhbirMode;
	BoardResult						mPrevBoardResult;
	int32_t							mTriggeredLawnMowers;
	uint32_t						mPlayTimeActiveLevel;
	uint32_t						mPlayTimeInactiveLevel;
	int32_t							mMaxSunPlants;
	int64_t							mStartDrawTime;
	int64_t							mIntervalDrawTime;
	uint32_t						mIntervalDrawCountStart;
	float							mMinFPS;
	int32_t							mPreloadTime;
	intptr_t						mGameID;
	uint32_t						mGravesCleared;
	uint32_t						mPlantsEaten;
	uint32_t						mPlantsShoveled;
	bool							mPeaShooterUsed;										//+0x5784
	bool							mCatapultPlantsUsed;									//+0x5785
	bool							mMushroomAndCoffeeBeansOnly;							//+0x5790
	bool							mMushroomsUsed;											//+0x5791
	uint32_t						mLevelCoinsCollected;									//+0x5788
	uint32_t						mGargantuarsKillsByCornCob;								//+0x578C
	uint32_t						mCoinsCollected;										//+0x57C8
	uint32_t						mDiamondsCollected;										//+0x57CC
	uint32_t						mPottedPlantsCollected;
	uint32_t						mChocolateCollected;

public:
	Board(LawnApp* theApp);
	~Board() override;

	void							DisposeBoard();
	int								CountSunBeingCollected();
	void							DrawGameObjects(Graphics* g, Graphics* theHud, bool thePanoramic);
	int GetCameraDrawX() const;
	void                            DrawPlantingStars(Graphics* g) const;
	void							ClearCursor();
	bool					AreEnemyZombiesOnScreen();
	bool					RelayWavesCleared();
	bool                    HasRelayPortalMutator() const;
	bool                    HasProtectSunflowerMutator() const;
	bool                    HasVaseDropMutator() const;
	void                    PreloadVaseDropResources();
	void                    UpdateVaseDrop();
	void                    LandDroppedVase(GridItem* theVase);
	void                    BreakDroppedVase(Zombie* theTarget);
	static constexpr int VaseDropHasteDuration = 200;
	void                    SetVaseDropHaste(Zombie* theZombie, int theTicks);
	int                     VaseDropHasteTicks(Zombie* theZombie);
	float                   VaseDropMoveMultiplier(Zombie* theZombie);
	enum StageModifierFlags : uint32_t
	{
		STAGE_MOD_NONE = 0,
		STAGE_MOD_COLUMN = 1U << 0,
		STAGE_MOD_SNOW_SKATING = 1U << 1,
		STAGE_MOD_FULL_POOL = 1U << 2,
		STAGE_MOD_RANDOM_PROJECTILES = 1U << 3,
		STAGE_MOD_GIANT_TOSS_ARENA = 1U << 4,
		STAGE_MOD_MULTI_ARMOR = 1U << 5
	};
	uint32_t mStageModifiers = STAGE_MOD_NONE;
	std::vector<std::vector<ZombieSpawn>> mCustomWaveSpawns;
	void                    InitStageModifiers();
	bool                    HasMultiArmorModifier() const { return (mStageModifiers & STAGE_MOD_MULTI_ARMOR) != 0; }
	bool                    HasAcidRainMutator() const;
	bool                    HasRandomProjectilesMutator() const;
	bool                    HasBlindBoxMutator() const;
	bool                    HasGiantTossArenaMutator() const;
	bool                    HasColumnMutator() const;
	bool                    AllowFoleyThisTick(int theFoleyType);
	std::array<uint8_t, 128> mFoleyTickCounts{};
	bool                    IsBossTestStage() const;
	bool                    IsRelayZombossStage() const;
	const RelayClient::StageInfo::BossInfo& ActiveBossInfo() const;
	void                    InitTestZomboss();
	void                    UpdateTestZomboss();
	void                    EndTestBossBend(bool phaseChange = false);
	void                    ReportBossDamageLocal(uint32_t theAmount, uint64_t theBend, int theRepeater, SeedType theSource);
	void                    ReportBossInterruptLocal(uint64_t theActionSeq, int rawMilli);
	void                    TriggerBossElementReactionFlash(ElementType theType);
	void                    SpawnBossBackgroundWave(int thePhase, bool theIsSurge = false);
	RelayClient::StageInfo::BossInfo mTestBoss{};
	uint64_t                mTestBossElapsedMs = 0;
	uint64_t                mTestBossRisenAt = 0;
	uint64_t                mTestBossNextRv = 0;
	uint64_t                mTestBossNextBungee = 0;
	int                     mTestBossLastAction = 0;
	int                     mTestBossInterruptCount = 0;
	int                     mTestBossThreshold = 0;
	uint64_t                mTestBossBallEnd = 0;
	uint64_t                mTestBossLastBall = 0;
	bool                    mTestBossLastFire = false;
	bool                    mTestBossCountered = false;
	uint64_t                mTestBossCooldownMs = 0;
	uint64_t                mTestBossBgCooldownMs = 0;
	uint64_t                mTestBossSurgeCooldownMs = 0;
	uint64_t                mTestBossBend = 0;
	uint32_t                mTestBossHeadDownDamage = 0;
	ZombieID                mBossZombieId = ZombieID::ZOMBIEID_NULL;
	uint32_t                mBossLastHp = 0;
	bool                    mBossDeathComplete = false;
	int                     mBossWaveDelay = 0;
	int                     mBossLastPhase = 1;
	int                     mBossHitstopTicks = 0;
	int                     mBossRedFlashTicks = 0;
	int                     mBossBarFlashTicks = 0;
	int                     mBossBarShakeTicks = 0;
	int                     mBossBarFlashFromBp = 0;
	int                     mBossBarFlashToBp = 0;
	int                     mBossReactionFlashTicks = 0;
	Color                   mBossReactionFlashColor = Color::White;
	uint64_t                mBossLastBgWaveSeq = 0;
	uint64_t                mBossLastBgSurgeSeq = 0;
	std::string             mBossHijackLastMutator;
	void                    UpdateRelayZomboss();
	void                    DrawRelayZombossWarnings(Graphics* g);
	void                    DrawRelayZombossUI(Graphics* g);
	static void             DrawRelayZombossWarnings(Graphics* g, const RelayClient::StageInfo::BossInfo& boss,
		uint32_t ticks, Board* board = nullptr);
	static void             DrawRelayZombossUI(Graphics* g, const RelayClient::StageInfo::BossInfo& boss,
		Board* board = nullptr, const Point* remoteMouse = nullptr,
		const RelaySpectatorView::Snapshot* snapshot = nullptr,
		std::span<const BattleHud::ElementReadout> replicaBossElements = {});
	bool                    IsAcidRainFalling() const { return mAcidRainTicksLeft > 0; }
	void                    ScheduleAcidRain();
	void                    UpdateAcidRain();
	void                    ApplyAcidRainPulse();
	void                    DrawAcidRain(Graphics* g);
	LawnEnvironment::Rain   AcidRainVisual() const;
	struct DriftwoodVisual { float x, y, angle; int kind, value; };
	struct DriftwoodArt
	{
		std::unique_ptr<Sexy::GLImage> log;
		std::unique_ptr<Sexy::GLImage> splinters;
		bool loaded = false;
	};
	struct Driftwood { float x; int row, age, hit; uint64_t netId; };
	struct DriftSplinter { float x, y, vx, vy, waterY, angle, spin; int cel, splashTicks; };
	std::vector<Driftwood> mDriftwood;
	std::vector<DriftSplinter> mDriftSplinters;
	DriftwoodArt mDriftwoodArt;
	int mDriftwoodCountdown = 0;
	LawnEnvironment::Snow   SnowVisual();
	bool                    HasSnowSkating() const;
	bool                    HasFrozenPool() const;
	bool                    IsSnowPlantFrozen(Plant* thePlant);
	bool                    IsPlantBurning(Plant* plant);
	void                    AdvancePlantElements();
	void                    ResolvePlantFireHit(Plant* plant, int damage, int fireGaugeBp, bool forceIgniteBypassCooldown = false);
	Point                   PlantHealthBarPosition(Plant* thePlant);
	float                   SnowSlideOffset(Plant* thePlant);
	float                   SnowSlideOffset(Zombie* theZombie);
	void                    UpdateSnowSkating();
	void                    ApplySnowPulse(bool aPulse, bool aDamagePulse);
	static bool             IsRenderItemBeforeLightningOverlay(RenderObjectType theType, bool theIsUncollectedSun);
	bool                    IsPointInFog(float theX, float theY);
	bool                    IsPointInLightningDarkness(float theX, float theY, int theDarkAlpha,
		std::span<const LawnEnvironment::LightSource> theLights) const;
	bool                    IsCellOccluded(int theCol, int theRow, int theDarkAlpha,
		std::span<const LawnEnvironment::LightSource> theLights);
	bool                    IsZombieHudOccluded(Zombie* theZombie, int theDarkAlpha,
		std::span<const LawnEnvironment::LightSource> theLights);
	void                    SlideSnowColumns(int theMask);
	void                    SyncSnowPlantTransfers();
	std::string             TakeSnowPlantStack(int column, int row);
	bool                    IsGridCellSlideAnchored(int column, int row);
	bool                    IsSnowSlideCellOccupied(int column, int row);
	void                    ReceiveSnowPlantStack(int column, int source, const std::string& payload);
	int                     SnowPlantOwner(Plant* plant);
	struct SnowOutgoing { uint32_t event; int column; std::string payload; };
	std::vector<SnowOutgoing> mSnowOutgoing;
	std::unordered_map<PlantID, int> mSnowPlantOwners;
	std::array<uint32_t, MAX_GRID_SIZE_X> mSnowDelivered{};
	int mSnowAwaitingColumns = 0;
	int mSnowReservationTicks = 0;
	int mNextSnowDiagnostic = 0;
	int mSnowUpstreamSeat = 0;
	std::vector<Sexy::Point> SnowWarmCells();
	int mSnowAge = 0;
	int mSnowTicksLeft = 0;
	int mSnowFadeTicks = 0;
	int mSnowSlideTicks = 0;
	int mSnowSlideColumns = 0;
	int mSnowCountdown = 7000;
	uint32_t mSnowSequence = 0;
	bool mSnowCycleEnded = true;
	std::unordered_map<PlantID, PlantElements> mPlantElements;
	std::unordered_map<PlantID, int> mSnowSlidingPlants;
	std::unordered_map<ZombieID, float> mSnowSlidingZombies;
	bool                    HasFullPool() const;
	static bool             FullPoolBoostsPlant(SeedType theSeed);
	bool                    IsRelayStageClear() const;
	bool                    IsRelayScoreMode() const;
	bool                    IsRelayScorePrep() const;
	bool                    IsRelayScoreEndless() const;
	void                    ResetCooldownsForScorePrep();
	void                    OnScorePrepEnded();
	const RelayClient::RoomInfo* ActiveRelayRoom() const;
	void                    InitTestRunMode();
	void                    ClearAllTestZombies();
	void                    EnterTestScorePrep();
	void                    ExitTestScorePrep();
	void                    UnlockTestScoreRush();
	void                    AddTestScoreRushLayer(int theMultBp);
	void                    TriggerTestScoreStageClear();
	void                    FastForwardTestScoreP4(uint64_t theMs = 10000);
	void                    TriggerTestEnemyHexVote();
	void                    TriggerTestRaceStageClear();
	void                    CloseTestResult();
	void                    TriggerTestFinish(bool theScoreMode, bool theVictory);
	void                    AdvanceTestBossPhase();
	void                    TriggerTestBossAction(int theAction, bool theIsFire = false);
	void                    TriggerTestBossVictory();
	RelayClient::RoomInfo   mTestRoom{};
	uint64_t                mTestFinishRemainingMs = 0;
	bool                    mTestScorePrep = false;
	bool                    mTestScorePrepReady = false;
	bool                    mTestEnemyHexVoteOpen = false;
	int                     mTestEnemyHexLocalVote = -1;
	uint64_t                mTestEnemyHexConfirmUntil = 0;
	int                     CountScoreEndlessLiveEnemies() const;
	int                     ComputeScoreModeRecycleSun();
	void                    AutoCollectAllScoreModeDrops();
	void                    CreditScoreModeZombieKill(Zombie* theZombie, bool theFromCharm);
	void                    UpdateScoreModeCombat();
	void                    SetScoreDockExpanded(bool expanded, uint64_t now);
	void                    UpdateScoreDock();
	void                    DrawScoreModeHud(Graphics* g);
	bool                    HandleScoreModeHudClick(int x, int y);
	void                    UpdateDriftwood();
	Rect                    DriftwoodHitRect(const Driftwood& theLog);
	bool                    IsDriftwoodUnderPointer(int theX, int theY);
	bool                    SmashDriftwood(int theX, int theY);
	bool                    SmashDriftwoodById(uint64_t theId);
	bool                    BreakDriftwood(Driftwood& theLog);
	std::vector<DriftwoodVisual> DriftwoodVisuals();
	void                    DrawDriftwood(Graphics* g, std::span<const DriftwoodVisual> theVisuals, bool theLocal);
	static void             DrawDriftwoodVisuals(LawnApp& theApp, Graphics* g, std::span<const DriftwoodVisual> theVisuals,
		DriftwoodArt& theArt, const Point* theMouse = nullptr);
	int                     StageLockedSlot(int theSlots) const;
	int                     StageLockedSlot(int theSlots, int theBonusSlotIndex, bool theCoop) const;
	bool                    HasLightningNight() const;
	bool                    IsStageLockedSeed(SeedType theSeed) const;
	void                    TriggerLocalLightningFlash();
	int                     RelayLightningDarkAlpha() const;
	std::vector<LawnEnvironment::LightSource> LightningLightCenters();
	bool                    CanAcidRainHitPlant(Plant* thePlant);
	bool                    CanAcidRainHitZombie(Zombie* theZombie);
	bool                    IsGoldenSunflower(Plant* thePlant);
	bool                    IsGoldenFlowerPot(Plant* thePlant);
	bool                    IsGoldenSunflowerAlive();
	void                    PlaceGoldenSunflower();
	bool                    IsPortalModifierActive() const;
	size_t                  RelayPortalPairCount() const;
	void                    PlaceRelayPortals();
	void                    RelocateRelayPortals();
	void                    RememberPortalMowerRow(LawnMower* theMower);
	int                     PortalMowerOriginRow(LawnMower* theMower);
	LawnMower*						FindLawnMowerInRow(int theRow);
	bool							CanHoverCollectCoinAt(int x, int y);
	void							TrySwipeCollectCoin(int x, int y);
//  inline bool						SyncState(DataSync& theDataSync) { /* not found */return true; }
	void					SaveGame(const std::string& theFileName);
	bool							LoadGame(const std::string& theFileName);
	void							InitLevel();
	void							DisplayAdvice(std::string_view theAdvice, MessageStyle theMessageStyle, AdviceType theHelpIndex);
	void							StartLevel();
	void                            ApplyRelayOpeningResources();
	bool                            IsCoopHost() const;
	int                             CoopStarLevel(SeedType theSeed, int theOperator) const;
	int                             SunBalance(int theOperator = 0) const;
	void                            ChangeSunBalance(int theAmount, int theOperator = 0);
	void                            AddSharedSunPickup(int theAmount);
	static constexpr int CoopButterCooldown = 4500;
	RelayCoop::Result               ApplyCoopBattleInput(std::string_view thePayload);
	RelayCoop::DualHudState         CoopHud();
	void                            DrawCoopSoloHud(Graphics* g);
	void                            DrawCoopBattleHud(Graphics* g);
	void                            DrawCoopLawnCursors(Graphics* g);
	RelayCoop::CursorState          CoopLocalCursor();
	struct CoopHotspot
	{
		RelayCoop::InputAction action;
		uint64_t netId;
		int x, y, radius;
	};
	std::vector<CoopHotspot>        CoopHotspots();
	void                            RecordCoopHotspotSnapshot(uint32_t theFrameSeq, uint64_t theCapturedAtMs, std::vector<RelayCoopFrame::HotspotEntry> theHotspots);
	RelayCoopFrame::HotspotHistory  mCoopHotspotHistory;
	bool                            CoopPartnerTakeover() const;
    void                            CreditMoneyPickup(int amount);
	bool                            IsAugmentTestLootBlocked() const;
	bool                            ShouldSpawnRelayVariantMoneyBag() const;
	int                             RelayVariantActiveCombatPlayers() const;
	void                            SpawnRelayVariantMoneyBag();
	void                            UpdateRelayVariantMoneyBag();
	void                            CreditRelayVariantMoneyBag();
	int                             RelayVariantBagFanOutCount() const;
	void                            AddScoreModeKillSun(Zombie* theZombie, int theGainBp);
	bool                            CanSpawnScoreModeCoin(int theSoftCap);
	void                            DropScoreModeBonusLoot(int thePosX, int thePosY, int theCost);
	bool                            TryFireCobCannon(Plant* thePlant, int theX, int theY, int theOperator);
	bool                            TryShovelPlant(Plant* thePlant, int theOperator);
	bool                            CommitPlanting(CursorObject& theCursor, int theOperator, int theCol, int theRow,
		SeedType theSeed, int theX, int theY);
	int                             RelaySupplyTicks() const;
	int                             ChosenSlotBonusPercent(int theSlot) const;
	int                             ChosenPlantBonusPercent(SeedType thePlant) const;
	void                            SelectChosenPlant();
	int                             RelayPlantRateBonusPercent(SeedType thePlant, int theExtraRatePercent = 0, bool theIsAttack = true, int theStarLevelOverride = -1) const;
	int                             RelayPlantInterval(int theTicks, SeedType thePlant, int theExtraRatePercent = 0, bool theIsAttack = true, int theStarLevelOverride = -1) const;
	void                            SetBloverHasteTimer(int theTicks);
	int                             GetLilypadAuraRateAt(int theCol, int theRow) const;
	Plant*                          FindLivingLilypadAt(int theCol, int theRow) const;
	int                             LilypadCarrierAttackPercentAt(int theCol, int theRow) const;
	void                            RefreshLilypadAurasAround(int theCol, int theRow);
	int                             RelayPlantArmTime(int theTicks, SeedType thePlant, int theStarLevelOverride = -1) const;
	int64_t                         PlantDamageBonusPercent(SeedType thePlant, int theStarLevelOverride = -1) const;
	int                             LocalPlantOwnerId() const;
	bool                            IsLocalPlantOwner(int theOwnerPlayerId) const;
	void                            ApplyIceShroomAftershock(Zombie& theZombie, int theOwnerPlayerId, int64_t theDamageBonusPercent, uint64_t theRelayIceSequence);
	void                            ApplyDeferredIceShroomHit(Zombie& target, const IceShroomCast& cast);
	void                            StartIceShroomCast(const IceShroomCast& theCast);
	void                            ApplyAbsoluteZeroPulse(const IceShroomCast& theCast, int theFreezePercent, bool theRefreshChill);
	void                            AddElementMist(int theCol, int theRow);
	void                            UpdateElementMist();
	void                            DrawElementMist(Graphics* g);
	static void                     DrawElementMist(Graphics* g, std::span<const ElementMistField> theFields, bool theHasPool, bool theHasRoof);
	void                            UpdateAbsoluteZero();
	void                            AddDoomRadiation(int theCol, int theRow, int theOwnerPlayerId, int64_t theDamageBonusPercent);
	void                            UpdateDoomRadiation();
	void                            AddPotatoScorch(int theCol, int theRow, int theExtraDamagePercent, int theStarLevelOverride);
	void                            UpdatePotatoScorch();
	Point                           PotatoScorchDrawPosition(const PotatoScorchField& theField);
	static void                     DrawPotatoScorchFields(Graphics* g, std::span<const PotatoScorchField> theFields, bool theHasPool, bool theHasRoof);
	int                             RelayPlantDamage(int theDamage, SeedType thePlant, double theIndependentMultiplier = 1.0, const Zombie* theTarget = nullptr, unsigned int theDamageFlags = 0U, int theExtraPercent = 0, int theStarLevelOverride = -1) const;
	int                             RelayProjectileDamage(int theDamage, const Projectile* theProjectile, bool theDirectHit = true, const Zombie* theTarget = nullptr, bool theBlockedBySecondaryArmor = false, unsigned int theDamageFlags = 0U, int theExposureAndWeaknessOverride = -1, bool theIncludeFlowerPot = true);
	static void                     ResolveRoomSunflowerTrophyBonus(const RelayClient::RoomInfo& theRoom, int& outSelfPct, int& outTeammatePct, int& outSelfTier);
	static int                      ResolveSeatSunflowerTrophyTier(const RelayClient::RoomInfo& theRoom);
	bool                            HasGoldSunflowerSunRescue() const;
	void                            SpawnGoldSunRescueSparkle(float theCenterX, float theCenterY);
	void                            GetSunflowerTrophyBonusBreakdown(int& outSelfPct, int& outTeammatePct, int& outSelfTier) const;
	double                          SunflowerTrophyDamageMultiplier() const;
	SeedType                        RelayProjectileSource(const Projectile* theProjectile) const;
	int                             CorrosionBonusPercent(const Zombie* theTarget, unsigned int theDamageFlags) const;
	int                             PlantTargetDamageBonusPercent(const Zombie* theTarget, unsigned int theDamageFlags, int theExposureAndWeaknessOverride = -1) const;
	int                             PlanternExposureAt(const Zombie* theTarget) const;
	int                             PlanternRateAt(int theCol, int theRow) const;
	int                             SunflowerProductionSpeedPercent() const { return mSunflowerProductionSpeedPercent; }
	Plant*                          LivePumpkinAt(int theCol, int theRow);
	int                             PumpkinRateAt(int theCol, int theRow);
	void                            RefreshPumpkinAuraAt(int theCol, int theRow, bool theAdjustTimer = true);
	void                            RebuildPumpkinAuras(bool theAdjustTimer = true);
	void                            RefreshFlowerPotAt(int theCol, int theRow);
	void                            RemoveFlowerPotSupport(Plant* thePot);
	void                            RebuildFlowerPotSupport();
	Plant*                          CoffeeTargetAt(int theCol, int theRow);
	int                             ProjectileCaffeineDamage(const Projectile* theProjectile);
	int                             ProjectileLocalDamageBonus(const Projectile* theProjectile, bool theIncludeFlowerPot = true);
	int                             FlowerPotDamagePercent(PlantID thePot);
	void                            RefreshPlanternAuras(int theCol = -1, int theRow = -1);
	void                            RecordPlanternSecond();
	int                             NextBurstId() { return ++mNextBurstId; }
	int                             LastBurstId() const { return mNextBurstId; }
	void                            RestoreLastBurstId(int theId) { mNextBurstId = theId; }
	int                             BurstFocusPercent(const Projectile* theProjectile, const Zombie* theTarget);
	void                            RecordProjectileBurstHit(const Projectile* theProjectile, Zombie* theTarget);
	void                            RecordRepeaterProjectileKill(int thePlantId);
	void                            RecordTapDanceHit(int thePlantId);
	int                             TapDanceAttackPercent(const Plant& thePlant, int* theRemainingTicks = nullptr);
	int                             ActivePlantStarLevel(SeedType thePlant, int theStarLevelOverride = -1) const;
	PlantStarTier                   ActivePlantStarEffects(SeedType thePlant, int theStarLevelOverride = -1) const;
	int                             StarRatePercent(SeedType thePlant, int theStarLevelOverride = -1) const;
	int                             StarDamagePercent(SeedType thePlant, int theStarLevelOverride = -1) const;
	int                             RelayPlantHealth(int theHealth, SeedType thePlant, int theExtraPercent = 0, int theStarLevelOverride = -1) const;
	int                             RelaySeedCooldown(int theTicks, SeedType thePlant, bool theImitater = false, int theSlotReducePercent = 0, int theSlot = -1) const;
	int                             RelayPlantRadius(int theBaseRadius, SeedType thePlant, int theStarLevelOverride = -1) const;
	bool                            RelayPeaDoubleShot(SeedType thePlant) const;
	bool                            RelayPeaChaos(SeedType thePlant) const;
	bool                            IsCobCannonCompressed() const;
	Plant*							AddPlant(int theGridX, int theGridY, SeedType theSeedType, SeedType theImitaterType = SeedType::SEED_NONE, bool theSkipStarArmor = false, bool theImitaterBoosted = false, int8_t theStarLevelOverride = -1, int8_t theImitaterTargetStarLevel = -1, int theSlotMachinePercent = 0, int theGiftChosen = -1);
	Projectile*						AddProjectile(int theX, int theY, int theRenderOrder, int theRow, ProjectileType theProjectileType, SeedType theSourcePlant = SEED_NONE, bool theIsSniper = false);
	void                            FreeAllProjectiles();
	Coin*							AddCoin(int theX, int theY, CoinType theCoinType, CoinMotion theCoinMotion, int theSunValue = 0);
	Coin*							AddSunDrop(int theX, int theY, int theAmount, CoinType theStyle = COIN_SUN, CoinMotion theMotion = COIN_MOTION_COIN);
	void							RefreshSeedPacketFromCursor();
	ZombieSpawn					PickGraveRisingZombieType();
	ZombieType						PickZombieType(int theZombiePoints, int theWaveIndex, ZombiePicker* theZombiePicker);
	int								PickRowForNewZombie(ZombieType theZombieType, bool theLandOnly = false);
	Zombie*				AddZombie(ZombieType theZombieType, int theFromWave);
	void							SpawnZombieWave();
	void							RemoveAllZombies();
	void							RemoveCutsceneZombies();
	void							SpawnZombiesFromGraves();
	PlantingReason					CanPlantAt(int theGridX, int theGridY, SeedType theSeedType, bool theCheckCobFootprint = true,
		const PlantsOnLawn* theMoveOccupants = nullptr);
	int mSuperGloveCooldown = 0;
	bool							HasSuperGlove() const;
	bool                            PickUpSuperGlove();
	Point							SuperGloveTarget(int theX, int theY);
	bool							MoveSuperGloveStack(Plant* theAnchor, int theCol, int theRow, bool thePreview = false, bool thePrototypePull = false);
	void							MouseMove(int x, int y) override;
	void							MouseDrag(int x, int y) override;
	void							MouseDown(int x, int y, int theClickCount) override;
	void							MouseUp(int x, int y, int theClickCount) override;
	void							KeyChar(char theChar) override;
	void							KeyDown(KeyCode theKey) override { KeyDown(theKey, false); }
	void							KeyDown(KeyCode theKey, bool theIsRepeat) override;
	void							HandleBattleShortcut(KeyCode theKey);
	bool							CanUseBattleShortcuts();
	bool							PickUpShovelWithShortcut();
	void							SelectSeedPacketByIndex(int theIndex);
	void							Update() override;
	void							UpdateLayers();
	void							Draw(Graphics* g) override;
	enum class DaveInputOwner { None, CutScene, ZenGarden, ScaryPotter };
	DaveInputOwner ResolveDaveInputOwner();
	void AdvanceDaveDialogue(DaveInputOwner owner);
	Rect GetInteractiveHitRect() override;
	bool							WantsWideMouse(int x, int y) override;
	void							UpdateTopHudMenu();
	int								GetTopHudMenuY(int theWidth) const;
	int								GetSeedBankHudX() const;
	void							DrawBackdrop(Graphics* g);
	void							ButtonPress  	(int) override{}
	void							ButtonDepress	(int) override{}
	void							ButtonDownTick	(int) override{}
	void							ButtonMouseEnter(int) override{}
	void							ButtonMouseLeave(int) override{}
	void							ButtonMouseMove(int, int, int) override{}
	void					AddSunMoney(int theAmount);
	bool							TakeSunMoney(int theAmount, int theOperator = 0);
	bool					CanTakeSunMoney(int theAmount, int theOperator = 0);
	void					Pause(bool thePause);
	inline bool						MakeEasyZombieType() { /* not found */return false; }
	void							TryToSaveGame();
	bool					NeedSaveGame();
	bool					RowCanHaveZombies(int theRow);
	void							ProcessDeleteQueue();
	bool							ChooseSeedsOnCurrentLevel();
	bool                            CanOfferBottomlessPocket();
	bool                            ActivateBottomlessPocket();
	int                             BonusSlotIndex() const { return mBonusSlotIndex; }
	int                             GetBaseNumSeedsInBank();
	int								GetNumSeedsInBank();
	bool					StageIsNight();
	bool					StageHasPool();
	bool					HasWaterTerrain();
	bool					HasWaterwayTracks() const;
	bool					HasWaterwayLockedLilyPad() const;
	int						WaterwayTrackIndexAt(int theCol) const;
	bool					IsWaterwayPlantMoving(const Plant* thePlant) const;
	RelayCoop::Result		LockWaterwayTrack(int theTrack, int theSeat);
	RelayCoop::Result		QueueWaterwayMove(WaterwayTracks::CartMoveCmd theCmd);
	void					ReleaseWaterwayTracks(int theSeat);
	void					UpdateWaterwayTracks();
	void					DrawWaterwayTracks(Graphics* g);
	static void				DrawWaterwayTrackLayout(Graphics* g, const WaterwayTracks::Visuals& theTracks);
	static void				DrawWaterwayTrackPreview(Graphics* g, int theTrack, int theRow, int theSeat);
	int					WaterwayColumn(float theX) const;
	bool					StageHas6Rows();
	bool					StageHasFog();
	bool					StageIsDayWithoutPool();
	bool					StageIsDayWithPool();
	bool							StageHasGraveStones();
	int								PixelToGridX(int theX, int theY);
	int								PixelToGridY(int theX, int theY);
	int					GridToPixelX(int theGridX, int theGridY);
	int								GridToPixelY(int theGridX, int theGridY);
	int					PixelToGridXKeepOnBoard(int theX, int theY);
	int					PixelToGridYKeepOnBoard(int theX, int theY);
	void							UpdateGameObjects();
	bool							MouseHitTest(int x, int y, HitResult* theHitResult);
	void							MouseDownWithPlant(int x, int y, int theClickCount);
	void							MouseDownWithTool(int x, int y, int theClickCount, CursorType theCursorType);
//	inline void						MouseDownNormal(int x, int y, int theClickCount) { /* not found */; }
	bool							CanInteractWithBoardButtons(bool theCheckLocalCursor = true);
	bool                            HasAugmentTestControls() const;
	bool							HasNextWaveButton();
	bool							CanCallNextWave();
	void							CallNextWave();
	void							DrawNextWaveButton(Graphics* g);
	void							DrawProgressMeter(Graphics* g);
	static void DrawProgressMeter(Graphics* g, LawnApp& app, int wave, int waves, int width, int wavesPerFlag,
		int flagRaise, Board* local = nullptr);
	static int SoloPacketX(int index, int count);
	static int SoloBankExtraWidth(int count);
	static Rect SoloShovelRect(LawnApp& app, int count);
	static Rect SoloGloveRect(const Rect& shovel);
	static void DrawShovel(Graphics* g, LawnApp& app, const Rect& shovel, const Rect& glove,
		bool shovelHeld, bool gloveHeld, int cooldown, Board* local = nullptr, int trophyTierOverride = -1);
	struct SpectatorGiftBankLayout
	{
		static constexpr int SunSlotWidth = 79;
		static constexpr int SunTextOffsetX = 34;
		static constexpr int SunTextOffsetY = 78;
		static constexpr int CardTopOffsetY = 8;
		static constexpr int CardHeight = 70;
		static constexpr int EndCapWidth = 7;
		static constexpr int ProgressMeterLeftX = 600;
		static constexpr int ReturnButtonLeftX = 631;

		Rect frame, sun, cards, hint;
		int sunTextX = 0;
		int sunTextY = 0;
		int pitch = 0;
		int count = 0;

		Rect SlotRect(int index) const
		{
			if (pitch <= 0 || index < 0 || index >= count) return {};
			return Rect(cards.mX + index * pitch, cards.mY, pitch, cards.mHeight);
		}

		int HitSlot(int x, int y) const
		{
			if (pitch <= 0 || count <= 0 || !cards.Contains(x, y)) return -1;
			const int idx = (x - cards.mX) / pitch;
			return (idx >= 0 && idx < count) ? idx : -1;
		}

		static constexpr int OwnedSlotCount(int totalSlots, RelayCoop::Role role)
		{
			if (totalSlots <= 0) return 0;
			if (role == RelayCoop::Role::P1) return (totalSlots + 1) / 2;
			if (role == RelayCoop::Role::P2) return totalSlots / 2;
			return totalSlots;
		}

		static constexpr int OwnedSlotAt(int displayIndex, int totalSlots, RelayCoop::Role role)
		{
			if (displayIndex < 0) return -1;
			const int slot = (role == RelayCoop::Role::P1) ? (displayIndex * 2)
				: (role == RelayCoop::Role::P2) ? (displayIndex * 2 + 1)
				: displayIndex;
			return (slot >= 0 && slot < totalSlots) ? slot : -1;
		}

		static SpectatorGiftBankLayout Compute(const Rect& safe, const Rect& chatEntry,
			int boardX, int boardY, int preferredBankX, int count, int bankHeight)
		{
			if (count <= 0) return {};
			const int chatClearX = chatEntry.mX + chatEntry.mWidth + 8 - boardX;
			const int rightObstacle = std::min(ProgressMeterLeftX, ReturnButtonLeftX) - 8;
			const int rightOuter = std::min(rightObstacle, safe.mX + safe.mWidth - boardX);
			// Keep the native 0..79px sun slot inside core x >= 0 whenever [0, rightOuter] fits all cards,
			// preventing negative-X clipping and left-rail portrait / Android cutout overlap on 16:9 and 20:9.
			const int coreLeft = std::max(chatClearX, 0);
			const int coreCardsAvailable = rightOuter - coreLeft - SunSlotWidth - EndCapWidth;
			const int leftOuter = coreCardsAvailable >= count ? coreLeft : chatClearX;
			const int cardsAvailable = rightOuter - leftOuter - SunSlotWidth - EndCapWidth;
			if (cardsAvailable < count) return {};
			const int pitch = std::min(51, cardsAvailable / count);
			if (pitch < 1) return {};
			const int cardsWidth = pitch * count;
			const int frameWidth = SunSlotWidth + cardsWidth + EndCapWidth;
			const int frameH = std::max(bankHeight, CardTopOffsetY + CardHeight + 8);
			const int anchorX = (leftOuter >= 0 && preferredBankX < 0) ? SEED_BANK_OFFSET_X_END : preferredBankX;
			const int frameX = std::clamp(anchorX, leftOuter, rightOuter - frameWidth);
			const int frameY = safe.mY + safe.mHeight - boardY - frameH;
			return {
				Rect(frameX, frameY, frameWidth, frameH),
				Rect(frameX, frameY, SunSlotWidth, frameH),
				Rect(frameX + SunSlotWidth, frameY + CardTopOffsetY, cardsWidth, CardHeight),
				Rect(frameX, frameY - 20, frameWidth, 18),
				frameX + SunTextOffsetX,
				frameY + SunTextOffsetY,
				pitch,
				count,
			};
		}
	};
	static SpectatorGiftBankLayout ComputeSpectatorGiftBankLayout(const Rect& safe, const Rect& chatEntry,
		int boardX, int boardY, int preferredBankX, int count, int bankHeight);
	static Rect SpectatorReturnRect();
	void							UpdateToolTip(const HitResult* theHitResult = nullptr);
	Plant*							GetTopPlantAt(int theGridX, int theGridY, PlantPriority thePriority);
	void							GetPlantsOnLawn(int theGridX, int theGridY, PlantsOnLawn* thePlantOnLawn,
		std::span<Plant* const> theIgnored = {});
	int					CountSunFlowers();
	int								GetSeedPacketPositionX(int theIndex, int thePacketCount = 0);
	void							AddGraveStones(int theGridX, int theCount, MTRand& theLevelRNG);
	int								GetGraveStoneCount();
	void							ZombiesWon(Zombie* theZombie = nullptr);
	void							DrawLevel(Graphics* g);
	void							DrawShovel(Graphics* g);
	void							UpdateZombieSpawning();
	void							UpdateSunSpawning();
	void							UpdateAutoCollect();
	void					ClearAdvice(AdviceType theHelpIndex);
	bool							RowCanHaveZombieType(int theRow, ZombieType theZombieType);
	int					NumberZombiesInWave(int theWaveIndex);
	int								TotalZombiesHealthInWave(int theWaveIndex);
	void							DrawDebugText(Graphics* g);
	void							DrawUICoinBank(Graphics* g, bool theChoosingSeeds = false);
	void					ShowCoinBank(int theDuration = 1000);
	void							FadeOutLevel();
	void							DrawFadeOut(Graphics* g);
	void							DrawIce(Graphics* g, int theGridY);
	void                            ClearFriendlyIce();
	void                            StartFriendlyIce(Projectile* theProjectile, float theStartX);
	void                            ExtendFriendlyIce(Projectile* theProjectile);
	void                            UpdateFriendlyIce();
	bool                            HasFriendlyIceAt(int theRow, float theX) const;
	void                            DrawFriendlyIce(Graphics* g, int theRow);
	static void                     DrawFriendlyIce(Graphics* g, std::span<const FriendlyIceSegment> theSegments, float theGroundY, bool theRoof);
	void                            AddIceBlast(float theX, float theY, int theRow);
	void                            DrawIceBlasts(Graphics* g);
	static void                     DrawIceBlasts(Graphics* g, std::span<const IceBlastEffect> theEffects);
	static void                     DrawPlantingStars(Graphics* g, std::span<const PlantingStars> stars, uint32_t tick);
	static void                     DrawLightningArcs(Graphics* g, std::span<const LightningArcVfx> arcs, uint32_t tick);
	static void                     DrawReactionVfxs(Graphics* g, std::span<const ReactionVfx> reactions);
	static void                     DrawCharmPulse(Graphics* g, int top, int height, bool fromLeft, uint32_t elapsed);
	void							DrawIceStrip(Graphics* g, int theGridY);
	void							MeltIceRow(int theRow);
	bool							IsIceAt(int theGridX, int theGridY);
	ZombieID				ZombieGetID(Zombie* theZombie);
	std::vector<ZombieID>   SnapshotZombieIds();
	Zombie*				ZombieGet(ZombieID theZombieID);
	Zombie*				ZombieTryToGet(ZombieID theZombieID);
	void							DrawDebugObjectRects(Graphics* g);
	void							UpdateIce();
	int					GetIceZPos(int theRow);
	bool					CanAddBobSled();
	void					ShakeBoard(int theShakeAmountX, int theShakeAmountY);
	int								CountUntriggerLawnMowers();
	bool IsPuppeteerLanding(int col, int row);
	Zombie* SpawnPuppeteerBoss(int row, int col = 7, unsigned long long generation = 0, int bossHp = -1, int puppetHp = -1);
	Zombie*				AddZombieInRow(ZombieType theZombieType, int theRow, int theFromWave, bool theWalkingBobsled = false);
	Zombie* AddUnboxedZombieInRow(ZombieType theZombieType, int theRow, int theFromWave, bool theWalkingBobsled = false);
	Zombie* AddZombieInRow(const ZombieSpawn& theSpawn, int theRow, int theFromWave);
	Zombie* AddBlindBoxZombieInRow(const ZombieSpawn& theSpawn, int theRow, int theFromWave);
	bool					IsPoolSquare(int theGridX, int theGridY);
	void							PickZombieWaves();
	void							StopAllZombieSounds();
	bool					HasLevelAwardDropped();
	void							UpdateProgressMeter();
	void							DrawUIBottom(Graphics* g);
	void							DrawUITop(Graphics* g);
	void							DrawRelayFinish(Graphics* g);
	static void                     DrawMaintenance(LawnApp& app, Graphics* g);
	static void                     DrawRelayFinish(LawnApp& app, Graphics* g, Board* board = nullptr);
	static void                     DrawRelayFinish(LawnApp& app, Graphics* g, const RelayClient::RoomInfo& room,
		uint64_t remainingMs, bool hasTeammates, Board* board = nullptr);
	void							UpdateRelayDefeatScene();
	struct TeammateAvatarLayout
	{
		static constexpr int CompactSize = 36;
		static constexpr int CompactMargin = 6;
		Rect safeArea;
		int visibleLeft = 0;
		int x = 0;
		int top = 0;
		int bottom = 0;
		int size = 0;
		int gap = 0;
		int count = 0;
		float stack = 0.0f;

		static TeammateAvatarLayout Compute(const Rect& viewport, const Rect& safe, const Rect& chatEntry,
			int bankBottom, int boardX, int boardY, int count);
		Rect GetTeammateAvatarRect(int index, bool pool, bool roof) const;
	};
	static TeammateAvatarLayout     ComputeTeammateAvatarLayout(const LawnApp& app, int count, const Board* board = nullptr);
	static int                      HitObserverAvatar(const LawnApp& app, int x, int y, bool pool, bool roof);
	static void                     DrawObserverAvatars(LawnApp& app, Graphics* g, int mouseX, int mouseY, bool pool, bool roof);
	void							DrawRelaySupport(Graphics* g);
	static int                      HitCoopTeammateAvatar(const LawnApp& app, int x, int y, bool pool, bool roof, bool* outOnline = nullptr);
	static int                      CoopTeammateAt(LawnApp& app, Graphics* g, int mouseX, int mouseY, bool pool, bool roof, bool quickSunArmed = false);
	void							DrawRelayAugments(Graphics* g, int thePage, int theMouseX, int theMouseY, uint64_t theMemberId = 0);
	bool							RelayAugmentsContains(int thePage, int x, int y, uint64_t theMemberId = 0) const;
	bool							HandleRelayAugmentClick(int& thePage, int x, int y, int theClickCount, uint64_t theMemberId = 0);
	static void                     DrawRelayAugments(LawnApp& app, Graphics* g, int page, int mouseX, int mouseY, uint64_t memberId);
	static bool                     RelayAugmentsContains(LawnApp& app, int page, int x, int y, uint64_t memberId);
	static bool                     HandleRelayAugmentClick(LawnApp& app, int& page, int x, int y, int clickCount, uint64_t memberId);
	bool							HasBattleAugmentButton() const;
	void							DrawRelayProgress(Graphics* g, bool theDrawBar = true, bool theDrawTooltip = true);
	static void                     DrawRelayProgress(LawnApp& app, Graphics* g, const Rect& track, bool hovered,
		bool theDrawBar = true, bool theDrawTooltip = true);
	void							DrawCharmArrivalPulses(Graphics* g);
	void							AddLightningArcVfx(float theX1, float theY1, float theX2, float theY2, Color theColor, int theTicks = 18, int reedChain = 0);
	void							DrawLightningArcs(Graphics* g);
	void							AddReactionVfx(ReactionVfx::Kind theKind, float theX, float theY, float theRadius, int theTicks);
	void							DrawReactionVfxs(Graphics* g);
	void							NotifyCharmReinforcement(int theRow, bool theFromLeft);
	void							NotifyCharmKillXp(int theSourceSeat, uint32_t theXpAmount);
	void							ReportRelayKill(Zombie* theZombie);
	void							ReportRelayCharmKill(Zombie* theZombie, int theOwnerSeat);
	void							DrawRelaySpectatorControls(Graphics* g);
	bool							HandleRelaySpectatorClick(int x, int y, int theClickCount, int thePortrait);
	void							DrawPlantStatus(Graphics* g);
	bool							HandlePlantStatusClick(int x, int y, bool theAllowInspect);
	bool							FinishPlantStatusPress(int x, int y);
	bool							CanShowPlantStatus();
	std::vector<PlantStatusView::PlantEntry>		mPlantStatusLocal;
	uint32_t						mPlantStatusSelected = 0;
	uint32_t						mPlantStatusPressed = 0;
	uint64_t						mPlantStatusPressedAt = 0;
	uint64_t						mPlantStatusSource = 0;
	int								mPlantStatusPage = 0;
	int								mPlantStatusDetail = -1;
	WidescreenBush::BushController	mWidescreenBush;
	WidescreenBush::BushContext		MakeWidescreenBushContext() const;
	bool							IsWidescreenBushActive() const;
	bool							IsWidescreenBushActiveForRow(int theRow) const;
	bool							ShouldHideWidescreenBush() const;
	bool							IsWidescreenNonBushFadeActive() const;
	void							UpdateWidescreenBush();
	void							DrawWidescreenBush(Graphics* g);
	BattleHud::HoverTooltipState	mPendingHudHover;
	BattleHud::DockedPlantButtonState mDockedPlantHud;
	std::vector<BattleHud::PlantCell> CollectPlantHud();
	void							DrawPlantGridHUD(Graphics* g, const Point& theMouse, bool theCanShowValue);
	void							DrawZombieHUD(Graphics* g, const Point& theMouse, bool theCanShowValue);
	void							DrawHealthBars(Graphics* g);
	Zombie*							ZombieHitTest(int theMouseX, int theMouseY);
	void							KillAllPlantsInRadius(int theX, int theY, int theRadius, Zombie* theAttacker, int theDamage = 0);
	void							KillAllPlantsInRow(int theRow, Zombie* theAttacker);
	void							SquishPlantsInTiles(const Rect& theTiles, Zombie* theAttacker);
	Plant*							GetPumpkinAt(int theGridX, int theGridY);
	Plant*							GetFlowerPotAt(int theGridX, int theGridY);
	static bool						CanZombieSpawnOnLevel(ZombieType theZombieType, int theLevel);
	bool							IsZombieWaveDistributionOk();
	void							PickBackground();
	void							InitZombieWaves();
	bool HasEnemyHex(EnemyHex theHex) const;
	uint64_t mEnemyHexHoldStarted = 0; // Preserved for sizeof(Board) == 93952 ABI lock
	bool mLethalRelayFirstWaveAdjusted = false;
	void ApplyLethalRelayFirstWaveTiming();
	void							InitSurvivalStage();
	static int			MakeRenderOrder(RenderLayer theRenderLayer, int theRow, int theLayerOffset);
	void							UpdateGame();
	void							InitZombieWavesForLevel(int theForLevel);
	unsigned int					SeedNotRecommendedForLevel(SeedType theSeedType);
	void							DrawTopRightUI(Graphics* g);
	void							DrawFog(Graphics* g);
	void							UpdateFog();
	int					LeftFogColumn();
	static bool			IsZombieTypePoolOnly(ZombieType theZombieType);
	void							DropLootPiece(int thePosX, int thePosY, int theDropFactor);
	void							UpdateLevelEndSequence();
	LawnMower*						GetBottomLawnMower();
	bool							CanDropLoot();
	ZombieType						GetIntroducedZombieType();
	void							PickSpecialGraveStone();
	float							GetPosYBasedOnRow(float thePosX, int theRow);
	void							NextWaveComing();
	bool							BungeeIsTargetingCell(int theGridX, int theGridY);
	int					PlantingPixelToGridX(int theX, int theY, SeedType theSeedType);
	int					PlantingPixelToGridY(int theX, int theY, SeedType theSeedType);
	Plant*                  ExplorerTarget(int col, int row);
	bool                    LaunchExplorerTorch(Zombie* zombie, int col);
	bool                    HandleUmbrellaTorchIntercept(Plant* umbrella);
	bool                    LaunchTombRaiserBone(Zombie* zombie, int targetCol, int targetRow);
	bool                    HandleUmbrellaTombBoneIntercept(Plant* umbrella);
	Plant*							FindUmbrellaPlant(int theGridX, int theGridY);
	void							SetTutorialState(TutorialState theTutorialState);
	void							DoFwoosh(int theRow);
	void							BurnJalapenoColumn(int theCol, int theSourceRow);
	void							UpdateFwoosh();
	Plant*							SpecialPlantHitTest(int x, int y);
	void							UpdateMousePosition();
	Plant*				ToolHitTestHelper(const HitResult* theHitResult);
	Plant*				ToolHitTest(int theX, int theY);
	bool							CanAddGraveStoneAt(int theGridX, int theGridY);
	void							UpdateGridItems();
	GridItem*			AddAGraveStone(int theGridX, int theGridY);
	int								GetSurvivalFlagsCompleted();
	bool							HasProgressMeter();
	void							UpdateCursor(const HitResult* theHitResult = nullptr);
	void							UpdateTutorial();
	SeedType						GetSeedTypeInCursor();
	int					CountPlantByType(SeedType theSeedType);
	int					CountAlivePlantsForPricing(SeedType theSeedType) const;
	bool							PlantingRequirementsMet(SeedType theSeedType);
	void							MouseDownCobcannonFire(int x, int y, int theClickCount);
	int								KillAllZombiesInRadius(int theRow, int theX, int theY, int theRadius, int theRowRange, bool theBurn, int theDamageRangeFlags, int theBaseDamage = 1800, SeedType theSource = SEED_NONE, double theIndependentMultiplier = 1.0, int theExtraPercent = 0, int theStarLevelOverride = -1, DamageTag theDamageTag = DamageTag::Explosive, int theBurnBuildupPercent = 0, int theSourcePlantId = -1, const Projectile* theProjectile = nullptr, int theOwnerPlayerId = -1);
	int					GetSeedBankExtraWidth(int thePacketCount = 0) const;
	bool							IsFlagWave(int theWaveNumber);
	void							DrawHouseDoorTop(Graphics* g);
	void							DrawHouseDoorBottom(Graphics* g);
	Zombie*							GetBossZombie();
	bool							HasConveyorBeltSeedBank() const;
	bool					StageHasRoof();
	void							SpawnZombiesFromPool();
	void							SpawnZombiesFromSky();
	void							PickUpTool(GameObjectType theObjectType);
	void							TutorialArrowShow(int theX, int theY);
	void							TutorialArrowRemove();
	int								CountCoinsBeingCollected();
	void							BungeeDropZombie(BungeeDropGrid* theBungeeDropGrid, const ZombieSpawn& theSpawn);
	void							SetupBungeeDrop(BungeeDropGrid* theBungeeDropGrid);
	void					PutZombieInWave(ZombieType theZombieType, int theWaveNumber, ZombiePicker* theZombiePicker);
	void					PutInMissingZombies(int theWaveNumber, ZombiePicker* theZombiePicker);
	Rect							GetShovelButtonRect() const;
	Rect                            GetSuperGloveButtonRect() const;
	void							GetZenButtonRect(GameObjectType theObjectType, Rect& theRect);
	Plant*							NewPlant(int theGridX, int theGridY, SeedType theSeedType, SeedType theImitaterType = SeedType::SEED_NONE, bool theImitaterBoosted = false, int8_t theStarLevelOverride = -1, int8_t theImitaterTargetStarLevel = -1, int theSlotMachinePercent = 0, int theGiftChosen = -1);
	void							DoPlantingEffects(int theGridX, int theGridY, Plant* thePlant);
	bool							IsFinalSurvivalStage();
	void							SurvivalSaveScore();
	int								CountZombiesOnScreen();
	int								GetLiveGargantuarCount();
	int					GetNumWavesPerSurvivalStage();
	int								GetLevelRandSeed();
	void							AddBossRenderItem(std::vector<RenderItem>& theRenderList, Zombie* theBossZombie);
	GridItem*			GetCraterAt(int theGridX, int theGridY);
	GridItem*			GetGraveStoneAt(int theGridX, int theGridY);
	GridItem*			GetLadderAt(int theGridX, int theGridY);
	GridItem*			AddALadder(int theGridX, int theGridY);
	GridItem*			AddACrater(int theGridX, int theGridY);
	void							InitLawnMowers(unsigned theUsedRows = 0);
	bool					IsPlantInCursor();
	void							HighlightPlantsForMouse(int theMouseX, int theMouseY, const HitResult* theHitResult);
	LawnEnvironment::Fog			FogVisual();
	bool							HasVisibleFog();
	void					RemoveParticleByType(ParticleEffect theEffectType, int theRenderOrder = -1);
	GridItem*			GetScaryPotAt(int theGridX, int theGridY);
	void							PuzzleSaveStreak();
	void					ClearAdviceImmediately();
	bool					IsFinalScaryPotterStage();
	void					DisplayAdviceAgain(std::string_view theAdvice, MessageStyle theMessageStyle, AdviceType theHelpIndex);
	GridItem*						GetZenToolAt(int theGridX, int theGridY);
	bool							IsPlantInGoldWateringCanRange(int theMouseX, int theMouseY, Plant* thePlant);
	bool							StageHasZombieWalkInFromRight();
	void							PlaceRake();
	GridItem*						GetRake();
	bool					IsScaryPotterDaveTalking();
	Zombie*				GetWinningZombie();
	void					ResetFPSStats();
	int								CountEmptyPotsOrLilies(SeedType theSeedType);
	GridItem*						GetGridItemAt(GridItemType theGridItemType, int theGridX, int theGridY);
	bool							SupportsArmorRelayAndEggs() const;
	int								ScaledGroundArmorMaxHealth(int theBaseHp) const;
	GridItem*						GetActiveGroundArmorAt(int theCol, int theRow) const;
	GridItem*						GetActiveDestructibleGridItemAt(int theCol, int theRow) const;
	Rect							GetGroundArmorRect(int theCol, int theRow);
	Rect							GetDestructibleGridItemRect(const GridItem* theItem);
	void							SpawnGroundArmorSinking(int theCol, int theRow, const GroundArmorData& theVisualData);
	bool							PlaceGroundArmorPiece(int theDeathCol, int theDeathRow, HelmType theHelm, ShieldType theShield, int theMaxHp, int theCurrentHp = -1);
	bool							DamageGroundArmor(GridItem* theItem, int theRawDamage, unsigned int theDamageFlags,
		DamageTag theDamageTag, bool theBypassShield, bool theHitAllPieces);
	bool							DamageDestructibleGridItem(GridItem* theItem, int theRawDamage, unsigned int theDamageFlags,
		DamageTag theDamageTag, bool theBypassShield, bool theHitAllPieces);
	int								CountSpawnableGraveStones() const;
	bool							HasValidTargetZombieInRow(int theRow) const;
	bool							ProgressMeterHasFlags();
	bool					IsLastStandFinalStage();
	int					GetNumWavesPerFlag();
	int								GetNativePlantCost(SeedType theSeedType, SeedType theImitaterType);
	int								GetCurrentPlantCost(SeedType theSeedType, SeedType theImitaterType);
	bool					PlantUsesAcceleratedPricing(SeedType theSeedType);
	void					CommitFlowerDiscountPlanting(int theOperator, bool theFlowerEligible);
	void							FreezeEffectsForCutscene(bool theFreeze);
	void							LoadBackgroundImages();
	bool							CanUseGameObject(GameObjectType theGameObject);
	void							SetMustacheMode(bool theEnableMustache);
	int								CountCoinByType(CoinType theCoinType);
	void							SetSuperMowerMode(bool theEnableSuperMower);
	void							DrawZenWheelBarrowButton(Graphics* g, int theOffsetY);
	void							DrawZenButtons(Graphics* g);
	void					OffsetYForPlanting(int& theY, SeedType theSeedType);
	static int              PlantingSeedYOffset(SeedType theSeedType);
	void							SetDanceMode(bool theEnableDance);
	void							SetFutureMode(bool theEnableFuture);
	void							SetPinataMode(bool theEnablePinata);
	void							SetDaisyMode(bool theEnableDaisy);
	void							SetSukhbirMode(bool theEnableSukhbir);
	bool							MouseHitTestPlant(int x, int y, HitResult* theHitResult);

	Reanimation*			CreateRakeReanim(float theRakeX, float theRakeY, int theRenderOrder);
	void							CompleteEndLevelSequenceForSaving();
	void							RemoveZombiesForRepick();
	int								GetGraveStonesCount();
	bool					IsSurvivalStageWithRepick();
	bool					IsLastStandStageWithRepick();
	void							DoTypingCheck(KeyCode theKey);
	int								CountZombieByType(ZombieType theZombieType);
	static bool			IsZombieTypeSpawnedOnly(ZombieType theZombieType);
};
extern bool gShownMoreSunTutorial;

int									GetRectOverlap(const Rect& rect1, const Rect& rect2);
bool								GetCircleRectOverlap(int theCircleX, int theCircleY, double theRadius, const Rect& theRect);
void						BoardInitForPlayer();

#endif // __BOARD_H__
