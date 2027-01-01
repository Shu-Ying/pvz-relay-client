#include "System/WeatherOverlaySystem.h"
#include "System/LawnWeatherHud.h"
#include "System/PoolSurface.h"
#include "System/SolarSageSideTable.h"
#include "Lawn/System/EgyptSandstormSystem.h"
#include "System/UmbrellaWear.h"
#include "System/ActiveGameConfig.h"
#include "System/BossActionRules.h"
#include "System/ExtensionPlants.h"
#include "System/EgyptGravestoneSystem.h"
#include "System/MapThemeManager.h"
#include "System/PuppeteerSideTable.h"
#include "System/SnapdragonSideTable.h"
#include "System/MeteorShowerSideTable.h"
#include "System/ZombieCcImmunitySideTable.h"
#include "System/TombRaiserSideTable.h"
#include "System/PuppeteerVisuals.h"
#include "System/PerfBenchP4.h"
#include "System/RelaySyncEncoderV2.h"
#include "System/RelayHexWarehouseStore.h"
#include "System/ScoreModeRules.h"
#include "System/SeedTrophyFrameStyle.h"
#include "System/WeatherVfx.h"
#include "System/PlantProjection.h"
#include "Widget/RelaySlateUi.h"
#include "Widget/RelayTombUi.h"
#include "Widget/RelayDialog.h"
#include <bit>
#include "Widget/RelayDraftUi.h"
#include "Widget/RelayHexOverviewUi.h"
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

#include <time.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <limits>
#include <SDL3/SDL.h>
#include <format>
#include <charconv>
#include <bit>
#include <ranges>
#include "ZenGarden.h"
#include "BoardInclude.h"
#include "LawnCommon.h"
#include "FileSystem.h"
#include "System/Music.h"
#include "System/SaveGame.h"
#include "Widget/LawnDialog.h"
#include "Widget/CoopHudView.h"
#include "System/PlayerInfo.h"
#include "System/CustomMinigameWaves.h"
#include "System/AttributeResolution.h"
#include "System/PlantStars.h"
#include "System/LawnEnvironment.h"
#include "System/RelayKickVoteUi.h"
#include "System/PoolEffect.h"
#include "System/TypingCheck.h"
#include "Widget/StoreScreen.h"
#include "Widget/AwardScreen.h"
#include "../PvzpLib/Trail.h"
#include "graphics/GLInterface.h"
#include "graphics/TriVertex.h"
#include "graphics/MemoryImage.h"
#include "imagelib/ImageLib.h"
#include "Widget/ChallengeScreen.h"
#include "../PvzpLib/PvzpDebug.h"
#include "../PvzpLib/PvzpFoley.h"
#include "Widget/SeedChooserScreen.h"
#include "../PvzpLib/Attachment.h"
#include "../PvzpLib/Reanimator.h"
#include "widget/Dialog.h"
#include "graphics/GLImage.h"
#include "misc/MTRand.h"
#include "../PvzpLib/PvzpParticle.h"
#include "../PvzpLib/EffectSystem.h"
#include "../PvzpLib/PvzpStringFile.h"
#include "System/RelayClient.h"
#include "System/RelayQuickSunHud.h"
#include "System/RelaySpectatorView.h"
#include "System/ReanimationLawn.h"
#include "System/ZombieStatusMeter.h"
#include "System/BattleHud.h"
#include "System/Chat.h"
#include "Widget/CoopStageWidget.h"
#include "graphics/SysFont.h"
#include "FileSystem.h"
#include <list>
#include <deque>
#include <sstream>
#include "graphics/ImageFont.h"
#include "sound/SoundManager.h"
#include "widget/ButtonWidget.h"
#include "widget/WidgetManager.h"
#include "sound/SoundInstance.h"

//#define SEXY_PERF_ENABLED
#include "misc/PerfTimer.h"
#include "Widget/AchievementsScreen.h"
#include "System/RelayCoinRules.h"

constexpr const int ZOMBIE_COUNTDOWN_FIRST_WAVE = 1800;
constexpr int RELAY_ROOM_FIRST_WAVE_COUNTDOWN = 2000;

static constexpr int RelayFirstWaveTicks(int theBaseTicks, int theSeatIndex, int theOffsetPerSeat)
{
	return theBaseTicks + theSeatIndex * theOffsetPerSeat;
}

static_assert(RelayFirstWaveTicks(2000, 3, 200) == 2600);

constexpr const int ZOMBIE_COUNTDOWN = 2500;
constexpr const int ZOMBIE_COUNTDOWN_RANGE = 600;
constexpr const int ZOMBIE_COUNTDOWN_BEFORE_FLAG = 4500;
constexpr const int ZOMBIE_COUNTDOWN_BEFORE_REPICK = 5499;
constexpr int NEXT_WAVE_TICKS_PER_SECOND = 100;
constexpr uint32_t PLANTING_STAR_DURATION = NEXT_WAVE_TICKS_PER_SECOND / 2;
constexpr int NEXT_WAVE_COOLDOWN_TICKS = 30 * NEXT_WAVE_TICKS_PER_SECOND;
constexpr int SOLO_ADVENTURE_NEXT_WAVE_COOLDOWN_TICKS = 5 * NEXT_WAVE_TICKS_PER_SECOND;
constexpr int PotatoScorchTickInterval = 100;
constexpr int PotatoScorchDuration = 6 * PotatoScorchTickInterval;
constexpr int PotatoScorchDamage = 60;
constexpr int AbsoluteZeroDuration = 500;
constexpr int AbsoluteZeroPulseInterval = 5;
constexpr int AbsoluteZeroDamage = 500;
constexpr uint32_t AutoCollectInterval = 300; // Three seconds at 100 game ticks per second.
constexpr const int SUN_COUNTDOWN = 425;
constexpr const int SUN_COUNTDOWN_RANGE = 275;
constexpr const int SUN_COUNTDOWN_MAX = 950;
constexpr const int FOG_BLOW_RETURN_TIME = 2000;
constexpr const int FLAG_RAISE_TIME = 100;

bool gShownMoreSunTutorial = false;

Board::Board(LawnApp* theApp)
{
	mApp = theApp;
	mApp->mBoard = this;

	mZombies.DataArrayInitialize(1024U, "zombies");
	mPlants.DataArrayInitialize(1024U, "plants");
	mProjectiles.DataArrayInitialize(4096U, "projectiles");
	mCoins.DataArrayInitialize(1024U, "coins");
	mLawnMowers.DataArrayInitialize(32U, "lawnmowers");
	mGridItems.DataArrayInitialize(128U, "griditems");

	mApp->mEffectSystem->EffectSystemFreeAll();
	mBoardRandSeed = mApp->mAppRandSeed;
	if (mApp->IsSurvivalMode())
	{
		mBoardRandSeed = Rand();
	}
	mCoinBankFadeCount = 0;
	mLevel = 0;
	mCursorObject = std::make_unique<CursorObject>();
	mCursorPreview = std::make_unique<CursorPreview>();
	mSeedBank = std::make_unique<SeedBank>();
	mCutScene = std::make_unique<CutScene>();
	mSpecialGraveStoneX = -1;
	mSpecialGraveStoneY = -1;
	for (int i = 0; i < MAX_GRID_SIZE_X; i++)
	{
		for (int j = 0; j < MAX_GRID_SIZE_Y; j++)
		{
			mGridSquareType[i][j] = GridSquareType::GRIDSQUARE_GRASS;
			mGridCelLook[i][j] = Rand(20);
			mGridCelOffset[i][j][0] = Rand(10) - 5;
			mGridCelOffset[i][j][1] = Rand(10) - 5;
		}

		for (int k = 0; k < MAX_GRID_SIZE_Y + 1; k++)
		{
			mGridCelFog[i][k] = 0;
		}
	}
	mFogOffset = 0.0f;
	mSunCountDown = 0;
	mShakeCounter = 0;
	mShakeAmountX = 0;
	mShakeAmountY = 0;
	mPaused = false;
	mLevelAwardSpawned = false;
	mFlagRaiseCounter = 0;
	mIceTrapCounter = 0;
	mLevelComplete = false;
	mBoardFadeOutCounter = -1;
	mNextSurvivalStageCounter = 0;
	mScoreNextMowerCounter = 0;
	mProgressMeterWidth = 0;
	mPoolSparklyParticleID = ParticleSystemID::PARTICLESYSTEMID_NULL;
	mFogBlownCountDown = 0;
	mFwooshCountDown = 0;
	mTimeStopCounter = 0;
	mCobCannonCursorDelayCounter = 0;
	mCobCannonMouseX = 0;
	mCobCannonMouseY = 0;
	mDroppedFirstCoin = false;
	mBonusLawnMowersRemaining = 0;
	mEnableGraveStones = false;
	mHelpIndex = AdviceType::ADVICE_NONE;
	mEffectCounter = 0;
	mDrawCount = 0;
	mRiseFromGraveCounter = 0;
	mFinalWaveSoundCounter = 0;
	mKilledYeti = false;
	mTriggeredLawnMowers = 0;
	mPlayTimeActiveLevel = 0;
	mPlayTimeInactiveLevel = 0;
	mMaxSunPlants = 0;
	mStartDrawTime = 0;
	mIntervalDrawTime = 0;
	mIntervalDrawCountStart = 0;
	mPreloadTime = 0;
	mGameID = mApp->GetNowTime();
	mMinFPS = 1000.0f;
	mGravesCleared = 0;
	mPlantsEaten = 0;
	mPlantsShoveled = 0;
	mPeaShooterUsed = false;
	mCatapultPlantsUsed = false;
	mMushroomAndCoffeeBeansOnly = true;
	mMushroomsUsed = false;
	mLevelCoinsCollected = 0;
	mGargantuarsKillsByCornCob = 0;
	mCoinsCollected = 0;
	mDiamondsCollected = 0;
	mPottedPlantsCollected = 0;
	mChocolateCollected = 0;
	for (int y = 0; y < MAX_GRID_SIZE_Y; y++)
	{
		for (int x = 0; x < 12; x++)
		{
			mFwooshID[y][x] = ReanimationID::REANIMATIONID_NULL;
		}
	}
	mPrevMouseX = -1;
	mPrevMouseY = -1;
	mFinalBossKilled = false;
	mMustacheMode = mApp->mMustacheMode;
	mSuperMowerMode = mApp->mSuperMowerMode;
	mFutureMode = mApp->mFutureMode;
	mPinataMode = mApp->mPinataMode;
	mDanceMode = mApp->mDanceMode;
	mDaisyMode = mApp->mDaisyMode;
	mSukhbirMode = mApp->mSukhbirMode;
	mShowShovel = false;
	mToolTip = std::make_unique<ToolTipWidget>();
	mAdvice = std::make_unique<MessageWidget>(mApp);
	mBackground = BackgroundType::BACKGROUND_1_DAY;
	mMainCounter = 0;
	mBoardUpdateCounter = 0;
	mTutorialState = TutorialState::TUTORIAL_OFF;
	mTutorialTimer = -1;
	mTutorialParticleID = ParticleSystemID::PARTICLESYSTEMID_NULL;
	mChallenge = std::make_unique<Challenge>();
	mClip = false;
	mDebugTextMode = DebugTextMode::DEBUG_TEXT_NONE;
	mMenuButton = std::make_unique<GameButton>(0);
	mMenuButton->mDrawStoneButton = true;
	mStoreButton = nullptr;
	mIgnoreMouseUp = false;

	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN || mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM)
	{
		mMenuButton->SetLabel("[MAIN_MENU_BUTTON]");
		mMenuButton->Resize(628, -10, 163, 46);

		mStoreButton = std::make_unique<GameButton>(1);
		mStoreButton->mButtonImage = IMAGE_ZENSHOPBUTTON;
		mStoreButton->mOverImage = IMAGE_ZENSHOPBUTTON_HIGHLIGHT;
		mStoreButton->mDownImage = IMAGE_ZENSHOPBUTTON_HIGHLIGHT;
		mStoreButton->mParentWidget = this;
		mStoreButton->Resize(678, 33, IMAGE_ZENSHOPBUTTON->mWidth, 40);
	}
	else
	{
		mMenuButton->SetLabel("[MENU_BUTTON]");
		mMenuButton->Resize(681, -10, 117, 46);
	}

	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND)
	{
		mStoreButton = std::make_unique<GameButton>(1);
		mStoreButton->mDrawStoneButton = true;
		mStoreButton->mBtnNoDraw = true;
		mStoreButton->mDisabled = true;
	}

	if (mApp->mGameMode == GameMode::GAMEMODE_UPSELL)
	{
		mMenuButton->SetLabel("[MAIN_MENU_BUTTON]");
		mMenuButton->Resize(628, -10, 163, 46);

		mStoreButton = std::make_unique<GameButton>(1);
		mStoreButton->mDrawStoneButton = true;
		mStoreButton->mBtnNoDraw = true;
		mStoreButton->SetLabel("[GET_FULL_VERSION_BUTTON]");
	}
}

namespace WeatherOverlaySystem
{
struct State
{
	Kind sandbox = Kind::Clear;
	PhaseMachine machine{};
	int age = 0, depth = 0, cardTicks = 0, pulseTicks = 0;
	int fogEntryTicks = 0, fogEntryTotal = 0;
	bool sawScorePrep = false;
	std::unordered_map<PlantID, AcidRain::PlantExposure> plants;
	std::unordered_map<ZombieID, int> zombies;
};
static std::unordered_map<const Board*, State> states;
static State& Get(const Board& board) { return states[&board]; }
static const State* TryGet(const Board& board)
{
	const auto it = states.find(&board);
	return it != states.end() ? &it->second : nullptr;
}
static void RescaleSunOnPrecipToggle(Board& b, bool wasPrecipActive, bool nowPrecipActive)
{
	if (wasPrecipActive == nowPrecipActive || b.IsRelayScoreMode())
		return;
	const int precipMult = ActiveGameConfig::WeatherPrecipitationSunIntervalMultiplier();
	const int oldMult = SkySunIntervalMultiplier(b.StageIsNight(), wasPrecipActive, precipMult);
	const int newMult = SkySunIntervalMultiplier(b.StageIsNight(), nowPrecipActive, precipMult);
	b.mSunCountDown = RescaleSunCountdown(b.mSunCountDown, oldMult, newMult);
}
static void ClearFogOffscreen(Board& b)
{
	b.mFogOffset = 1065.0f - b.LeftFogColumn() * 80.0f;
	b.mFogBlownCountDown = 0;
	b.mScoreFogEntryLeft = 0;
	for (auto& column : b.mGridCelFog)
		std::fill(std::begin(column), std::end(column), 0);
}
static void StartFogDriftIn(Board& b, State& st, int ticks)
{
	b.mFogOffset = 1065.0f - b.LeftFogColumn() * 80.0f;
	b.mFogBlownCountDown = 0;
	b.mScoreFogEntryLeft = 0;
	st.fogEntryTicks = std::max(1, ticks);
	st.fogEntryTotal = st.fogEntryTicks;
	b.UpdateFog();
}
void Reset(Board& board) { states.erase(&board); CloseBadge(); }
bool Enabled(const Board& board)
{
	auto* app = board.mApp;
	return app && (app->mAugmentTestActive || (app->IsRelayRoomMatch() && app->mRelay && app->mRelay->GetRoom().hasStage));
}
Kind Current(const Board& board)
{
	if (!Enabled(board)) return Kind::Clear;
	if (board.mApp->mAugmentTestActive)
	{
		const auto* st = TryGet(board);
		return st ? st->sandbox : Kind::Clear;
	}
	return Decode(board.mApp->mRelay->GetRoom().stage.weather);
}
static int ConfiguredOnsetDelaySec(const Board& board)
{
	return board.IsRelayScoreMode()
		? ActiveGameConfig::WeatherOnsetDelaySecScore()
		: ActiveGameConfig::WeatherOnsetDelaySecRace();
}
Phase CurrentPhase(const Board& board)
{
	if (!Enabled(board)) return Phase::Active;
	const Kind k = Current(board);
	if (k == Kind::Clear) return Phase::Active;
	const auto* st = TryGet(board);
	if (st && st->machine.initialized)
		return st->machine.phase;
	if (board.IsRelayScorePrep())
		return Phase::Active;
	return ConfiguredOnsetDelaySec(board) > 0 ? Phase::OnsetClear : Phase::Active;
}
bool IsActive(const Board& board)
{
	if (!Enabled(board) || board.IsRelayScorePrep())
		return false;
	const Kind k = Current(board);
	if (k == Kind::Clear)
		return false;
	const auto* st = TryGet(board);
	if (st && st->machine.initialized)
		return st->machine.phase == Phase::Active;
	return ConfiguredOnsetDelaySec(board) <= 0;
}
bool IsPrecipitationActive(const Board& board)
{
	return IsActive(board) && Precipitation(Current(board));
}
bool IsWetActive(const Board& board)
{
	return IsActive(board) && Wet(Current(board));
}
bool IsAcidRainActive(const Board& board)
{
	return IsActive(board) && Current(board) == Kind::AcidRain;
}
bool IsSnowActive(const Board& board)
{
	return IsActive(board) && Snow(Current(board));
}
bool IsSnowBloverThawActive(const Board& board)
{
	if (!Enabled(board) || board.IsRelayScorePrep())
		return false;
	if (!Snow(Current(board)))
		return false;
	const auto* st = TryGet(board);
	return st && st->machine.initialized && st->machine.phase == Phase::BloverCleared;
}
bool IsFogSuppressed(const Board& board)
{
	if (!Enabled(board) || Current(board) != Kind::Fog)
		return false;
	if (board.IsRelayScorePrep())
		return true;
	const Phase ph = CurrentPhase(board);
	if (ph == Phase::OnsetClear)
		return true;
	if (ph == Phase::BloverCleared)
	{
		const float maxOffset = 1065.0f - const_cast<Board&>(board).LeftFogColumn() * 80.0f;
		return board.mFogOffset >= maxOffset - 0.5f;
	}
	const auto* st = TryGet(board);
	if (!st || !st->machine.initialized)
		return board.IsRelayScoreMode() || ConfiguredOnsetDelaySec(board) > 0;
	return false;
}
TransitionVisual Visual(const Board& board)
{
	if (!Enabled(board))
		return {0.0f, 0.0f, false};
	const Kind k = Current(board);
	if (k == Kind::Clear)
		return {0.0f, 0.0f, false};
	const auto* st = TryGet(board);
	if (st)
		return st->machine.ComputeVisual(k, board.IsRelayScorePrep());
	if (board.IsRelayScorePrep())
		return {Precipitation(k) ? 1.0f : 0.0f, 0.0f, false};
	return {0.0f, 0.0f, false};
}
HudPhaseInfo ResolveBoardHudInfo(const Board& board)
{
	HudPhaseInfo info{};
	info.kind = Current(board);
	info.frozenPool = board.HasFrozenPool();
	info.scorePrep = board.IsRelayScorePrep();
	if (!Enabled(board) || info.kind == Kind::Clear || info.scorePrep)
		return info;
	const auto* st = TryGet(board);
	if (st && st->machine.initialized)
	{
		info.phase = st->machine.phase;
		info.remainingSec = static_cast<float>(st->machine.phaseTicks) * 0.01f;
		info.totalSec = static_cast<float>(st->machine.phaseTotalTicks) * 0.01f;
	}
	else if (const int delaySec = ConfiguredOnsetDelaySec(board); delaySec > 0)
	{
		info.phase = Phase::OnsetClear;
		info.remainingSec = static_cast<float>(delaySec);
		info.totalSec = static_cast<float>(delaySec);
	}
	return info;
}
uint8_t SyncPhaseCode(const Board& board)
{
	if (!Enabled(board) || board.IsRelayScorePrep())
		return 0u;
	const Kind k = Current(board);
	if (k == Kind::Clear)
		return 0u;
	const auto* st = TryGet(board);
	if (st && st->machine.initialized)
		return st->machine.SyncPhaseCode(k);
	if (const int delaySec = ConfiguredOnsetDelaySec(board); delaySec > 0)
		return EncodeSyncPhaseCode(k, Phase::OnsetClear, delaySec * 100, delaySec * 100);
	return 0u;
}
int CardDropTicks(const Board& board)
{
	const auto* st = TryGet(board);
	return st ? st->cardTicks : 0;
}
void Tick(Board& b, bool playing, bool scorePrep, bool finished)
{
	if (!Enabled(b))
		return;
	auto& st = Get(b);
	const Kind k = Current(b);
	if (scorePrep)
	{
		st.sawScorePrep = true;
		if (k == Kind::Fog)
			ClearFogOffscreen(b);
		return;
	}
	if (!playing)
	{
		if (k == Kind::Fog && (b.IsRelayScoreMode() || ConfiguredOnsetDelaySec(b) > 0))
			ClearFogOffscreen(b);
		return;
	}
	const bool wasPrecipActive = st.machine.initialized && st.machine.phase == Phase::Active && Precipitation(k);
	if (!st.machine.initialized)
	{
		const int delaySec = ConfiguredOnsetDelaySec(b);
		const bool fromPrepPreview = st.sawScorePrep && Precipitation(k);
		st.machine.StartBattle(k, delaySec, fromPrepPreview);
		const bool nowPrecipActive = st.machine.phase == Phase::Active && Precipitation(k);
		RescaleSunOnPrecipToggle(b, false, nowPrecipActive);
		if (k == Kind::Fog)
		{
			if (st.machine.phase == Phase::OnsetClear)
				ClearFogOffscreen(b);
			else
				StartFogDriftIn(b, st, Board::ScoreFogEntryTicks);
		}
	}
	if (finished)
		return;
	const bool becameActive = st.machine.Step(k);
	const bool nowPrecipActive = st.machine.phase == Phase::Active && Precipitation(k);
	RescaleSunOnPrecipToggle(b, wasPrecipActive, nowPrecipActive);
	if (becameActive && k == Kind::Fog)
		StartFogDriftIn(b, st, kFadeInTicks);
	if (k == Kind::Fog)
	{
		const float maxOffset = 1065.0f - b.LeftFogColumn() * 80.0f;
		if (st.machine.phase == Phase::OnsetClear)
		{
			ClearFogOffscreen(b);
		}
		else if (st.machine.phase == Phase::BloverCleared)
		{
			b.mFogBlownCountDown = 0;
			b.mScoreFogEntryLeft = 0;
			st.fogEntryTicks = 0;
			if (b.mFogOffset < maxOffset)
			{
				b.mFogOffset = PvzpAnimateCurveFloat(-5, maxOffset, b.mFogOffset * 1.1f, 0, maxOffset, PvzpCurves::CURVE_LINEAR);
				if (b.mFogOffset >= maxOffset - 0.5f)
					ClearFogOffscreen(b);
			}
		}
		else if (st.fogEntryTicks > 0)
		{
			--st.fogEntryTicks;
			b.mFogOffset = PvzpAnimateCurveFloat(st.fogEntryTotal, 0, st.fogEntryTicks, maxOffset, 0, PvzpCurves::CURVE_EASE_OUT);
		}
	}
}
bool TryBloverClear(Board& b)
{
	if (!Enabled(b) || b.IsRelayScorePrep() || !b.mApp || b.mApp->mGameScene != GameScenes::SCENE_PLAYING)
		return false;
	auto& st = Get(b);
	const Kind k = Current(b);
	if (k == Kind::Clear || !st.machine.initialized)
		return false;
	const bool wasPrecipActive = st.machine.phase == Phase::Active && Precipitation(k);
	if (!st.machine.TryBloverClear(k, ActiveGameConfig::WeatherBloverClearDurationSec()))
		return false;
	RescaleSunOnPrecipToggle(b, wasPrecipActive, false);
	if (k == Kind::Fog)
	{
		b.mFogBlownCountDown = 0;
		b.mScoreFogEntryLeft = 0;
		st.fogEntryTicks = 0;
	}
	return true;
}
bool AdvanceSandboxPhase(Board& b)
{
	if (!b.mApp || !b.mApp->mAugmentTestActive || b.IsRelayScorePrep())
		return false;
	const Kind k = Current(b);
	if (k == Kind::Clear)
		return false;
	auto& st = Get(b);
	const bool wasPrecipActive = st.machine.initialized && st.machine.phase == Phase::Active && Precipitation(k);
	if (!st.machine.initialized)
	{
		const int delaySec = ConfiguredOnsetDelaySec(b);
		st.machine.StartBattle(k, delaySec, false);
	}
	const Phase nextPhase = st.machine.AdvanceSandbox(k, ActiveGameConfig::WeatherBloverClearDurationSec());
	const bool nowPrecipActive = nextPhase == Phase::Active && Precipitation(k);
	RescaleSunOnPrecipToggle(b, wasPrecipActive, nowPrecipActive);
	if (k == Kind::Fog)
	{
		if (nextPhase == Phase::Active)
			StartFogDriftIn(b, st, kFadeInTicks);
		else if (nextPhase == Phase::BloverCleared)
		{
			b.mFogBlownCountDown = 0;
			b.mScoreFogEntryLeft = 0;
			st.fogEntryTicks = 0;
		}
	}
	return true;
}
void Cycle(Board& b)
{
	if (!b.mApp->mAugmentTestActive) return;
	const bool wasPrecipActive = IsPrecipitationActive(b);
	const bool egypt = AugmentTestSetup::EffectiveSandboxMapTheme(b.mApp->mAugmentTest.map, b.mApp->mAugmentTest.stage) == MapTheme::AncientEgypt;
	auto next = Current(b);
	do { next = Decode((static_cast<unsigned>(next) + 1) % 6); }
	while ((egypt && Snow(next)) || (b.HasLightningNight() && next == Kind::Fog));
	Reset(b);
	auto& st = Get(b);
	st.sandbox = next;
	ClearFogOffscreen(b);
	if (b.mApp->mGameScene == GameScenes::SCENE_PLAYING && !b.IsRelayScorePrep())
	{
		const int delaySec = ConfiguredOnsetDelaySec(b);
		st.machine.StartBattle(next, delaySec, false);
		if (next == Kind::Fog && st.machine.phase == Phase::Active)
			StartFogDriftIn(b, st, kFadeInTicks);
	}
	const bool nowPrecipActive = st.machine.initialized && st.machine.phase == Phase::Active && Precipitation(next);
	RescaleSunOnPrecipToggle(b, wasPrecipActive, nowPrecipActive);
	for (auto& entry : b.mPlantElements) entry.second.ClearSnowIce();
	if (!b.StageHasPool()) return;
	for (int y = 0; y < 6; ++y)
		if (FrozenRow(b.HasFullPool(), y))
		{
			b.mPlantRow[y] = Snow(next) ? PLANTROW_NORMAL : PLANTROW_POOL;
			for (auto& column : b.mGridSquareType) column[y] = Snow(next) ? GRIDSQUARE_ICE : GRIDSQUARE_POOL;
		}
	if (!Snow(next)) return;
	for (auto* coin : b.mCoins)
	{
		coin->mUsableSeedType = Card(coin->mUsableSeedType, true);
		coin->mUsableSeedImitater = Card(coin->mUsableSeedImitater, true);
	}
	for (int i = 0; i < b.mSeedBank->mNumPackets; ++i)
	{
		auto& card = b.mSeedBank->mSeedPackets[i];
		if (card.mPacketType == SEED_LILYPAD) card.SetPacketType(SEED_FLOWERPOT, SEED_NONE);
		if (card.mImitaterType == SEED_LILYPAD) card.mImitaterType = SEED_FLOWERPOT;
	}
	for (auto* plant : b.mPlants)
		if (plant->mSeedType == SEED_LILYPAD && !plant->mDead)
		{
			const int x = plant->mPlantCol, y = plant->mRow;
			plant->Die();
			b.AddPlant(x, y, SEED_FLOWERPOT, SEED_NONE);
		}
}
}

namespace WeatherOverlaySystem
{
std::string Name(LawnApp& app, Kind k)
{
	switch (k)
	{
	case Kind::Rain: return app.GetString("RELAY_WEATHER_RAIN", "Rain");
	case Kind::AcidRain: return app.GetString("RELAY_WEATHER_ACID", "Acid rain");
	case Kind::LightSnow: return app.GetString("RELAY_WEATHER_LIGHT", "Light snow");
	case Kind::HeavySnow: return app.GetString("RELAY_WEATHER_HEAVY", "Heavy snow");
	case Kind::Fog: return app.GetString("RELAY_WEATHER_FOG", "Fog");
	default: return app.GetString("RELAY_WEATHER_CLEAR", "Clear");
	}
}
std::string TransitionName(LawnApp& app, Kind k)
{
	if (k == Kind::Rain)
		return app.GetString("RELAY_WEATHER_RAIN_SHORT", "rain");
	return Name(app, k);
}
// Generated once if an optional texture is unavailable. Keep CPU bits for context restore.
static std::unique_ptr<GLImage> Fallback(std::string_view path)
{
	const bool dome = path.find("dome") != std::string_view::npos;
	const bool icons = path.find("icons") != std::string_view::npos;
	const int w = icons ? 384 : 128;
	const int h = icons ? 256 : 128;
	auto image = std::make_unique<GLImage>();
	image->Create(w, h);
	auto* pixels = image->GetBits();
	if (!pixels) return {};
	for (int y = 0; y < h; ++y)
		for (int x = 0; x < w; ++x)
		{
			const int cell = 128;
			const float u = 2.f * (x % cell + .5f) / cell - 1.f;
			const float v = 2.f * (y % cell + .5f) / cell - 1.f;
			float opacity = 0;
			uint32_t color = 0xffffff;
			if (dome)
			{
				color = 0x83ffcc;
				opacity = std::clamp(1.f - std::abs(std::hypot(u, (v - .8f) / 1.7f) - .8f) * 6.f, 0.f, 1.f);
			}
			else if (icons)
			{
				if (icons) color = 0xf5d76e;
				opacity = std::clamp((.8f - std::hypot(u, v)) * (icons ? 6.f : 1.f), 0.f, 1.f);
			}
			else
			{
				uint32_t hVal = static_cast<uint32_t>(x * 374761393u + y * 668265263u) ^ 0x5BF03635u;
				hVal = (hVal ^ (hVal >> 13)) * 1274126177u;
				const float grain = static_cast<float>((hVal ^ (hVal >> 16)) & 0xFFu) / 255.0f;
				opacity = 0.45f + 0.37f * grain;
			}
			pixels[y * w + x] = color | (static_cast<uint32_t>(opacity * 255) << 24);
		}
	image->mPurgeBits = false;
	image->mRenderFlags |= RenderImageFlag_UseA8R8G8B8;
	image->BitsChanged();
	return image;
}
static constexpr char RainSheet[] = "assets/vfx/vfx_rain_splash_ripple_sheet.png";

static bool PrepareRainSheet(GLImage& image)
{
	if (image.GetWidth() != 512 || image.GetHeight() != 512) return false;
	// Retain the processed CPU copy for DiscardLostContext, including LOW_MEMORY builds.
	image.mPurgeBits = false;
	image.mRenderFlags &= ~RenderImageFlag_Repeat;
	auto* bits = image.GetBits();
	if (!bits) return false;
	// One texel covers the GL_LINEAR footprint. Only write RGB into zero-alpha
	// pixels, so a newly extended pixel can never propagate into another frame.
	for (int y = 1; y < 511; ++y)
		for (int x = 1; x < 511; ++x)
		{
			auto* pixel = bits + y * 512 + x;
			if (*pixel >> 24) continue;
			uint32_t best = 0;
			for (int offset : {-513,-512,-511,-1,1,511,512,513})
				if ((pixel[offset] >> 24) > (best >> 24)) best = pixel[offset];
			if (best) *pixel = best & 0xffffff;
		}
	image.BitsChanged();
	return true;
}

static constexpr char LandFrost[] = "assets/vfx/vfx_weather_frost.png";

static void FeatherLandFrost(GLImage& image)
{
	image.mPurgeBits = false;
	image.mRenderFlags = (image.mRenderFlags & ~RenderImageFlag_Repeat) | RenderImageFlag_UseA8R8G8B8;
	image.mTextureSource = {};
	const int w = image.GetWidth(), h = image.GetHeight();
	auto* bits = image.GetBits();
	if (!bits) return;
	FeatherLandFrostPixels(bits, w, h);
	image.BitsChanged();
}

struct RenderState
{
	bool expanded = false;
	std::unordered_map<std::string, std::unique_ptr<GLImage>> art;
	std::unique_ptr<GLImage> rawIcons;
	bool rawIconsAttempted = false;
};
static RenderState render;
void ReleaseArt() { render = {}; }
void CloseBadge() { render.expanded = false; }

Image* TryIcons(LawnApp& app)
{
	if (!render.rawIconsAttempted)
	{
		render.rawIconsAttempted = true;
		constexpr const char* kPath = "assets/ui/ui_weather_hud_icons.png";
		render.rawIcons.reset(app.GetImage(kPath));
#ifndef __ANDROID__
		if (!render.rawIcons)
		{
			if (const char* base = SDL_GetBasePath())
			{
				std::string baseDir(base);
				std::replace(baseDir.begin(), baseDir.end(), '\\', '/');
				if (!baseDir.empty() && baseDir.back() != '/')
					baseDir.push_back('/');
				constexpr std::array<const char*, 4> kPrefixes{{"", "../", "../../", "../../../"}};
				for (const char* prefix : kPrefixes)
				{
					render.rawIcons.reset(app.GetImage(baseDir + prefix + kPath));
					if (render.rawIcons)
						break;
				}
			}
		}
#endif
		if (render.rawIcons)
		{
			render.rawIcons->mPurgeBits = false;
			render.rawIcons->mRenderFlags = (render.rawIcons->mRenderFlags & ~RenderImageFlag_Repeat) | RenderImageFlag_UseA8R8G8B8;
		}
	}
	return render.rawIcons.get();
}

RuleLines BuildRuleLines(LawnApp& app, Kind k, bool frozenPool, bool forSeedChooser, int onsetDelaySec)
{
	(void)frozenPool;
	RuleLines out;
	const std::string weatherWord = app.GetString("RELAY_WEATHER", "Weather");
	const std::string name = Name(app, k);
	out.title = std::format("{} · {}", weatherWord, name);
	const int iceBonus = ActiveGameConfig::Int("weather_system.zombie_speed_modifier.ice_bonus_percent", 12, 0, 100);
	switch (k)
	{
	case Kind::Rain:
	{
		const auto land = SpeedChange(MovementSpeed(k, false), false);
		out.body = std::vformat(app.GetString("RELAY_WEATHER_RAIN_TIP",
			"Sky sun drops to 1/4, periodic plant cards\nZombie speed -{}%, shock +25%, extinguishes torches"),
			std::make_format_args(land));
		break;
	}
	case Kind::AcidRain:
	{
		const auto land = SpeedChange(MovementSpeed(k, false), false);
		out.body = std::vformat(app.GetString("RELAY_WEATHER_ACID_TIP",
			"Sky sun drops to 1/4, frequent plant cards\nCorrodes and poisons targets, Umbrella Leaf shields\nZombie speed -{}%, shock +25%, extinguishes torches"),
			std::make_format_args(land));
		break;
	}
	case Kind::LightSnow:
	{
		const auto land = SpeedChange(MovementSpeed(k, false), false);
		out.body = std::vformat(app.GetString("RELAY_WEATHER_LIGHT_TIP",
			"Sky sun drops to 1/4, frozen pool needs Flower Pots\nPlants freeze slowly (fire/ice immune), Blover speeds thaw\nZombie speed -{}% on land, +{}% on ice"),
			std::make_format_args(land, iceBonus));
		break;
	}
	case Kind::HeavySnow:
	{
		const auto land = SpeedChange(MovementSpeed(k, false), false);
		out.body = std::vformat(app.GetString("RELAY_WEATHER_HEAVY_TIP",
			"Sky sun drops to 1/4, water frozen, unpotted plants take frost\nPlants freeze quickly (fire/ice immune), Blover speeds thaw\nZombie speed -{}% on land, +{}% on ice"),
			std::make_format_args(land, iceBonus));
		break;
	}
	case Kind::Fog:
		out.body = app.GetString("RELAY_WEATHER_FOG_TIP",
			"Thick fog hides the right side, Plantern lights it up");
		break;
	default:
		out.body = app.GetString("RELAY_WEATHER_CLEAR_TIP",
			"Normal sun drops, no special weather effects");
		break;
	}
	if (k != Kind::Clear)
	{
		const int bloverSec = ActiveGameConfig::WeatherBloverClearDurationSec();
		if (forSeedChooser)
		{
			const bool isScore = (app.mBoard && app.mBoard->IsRelayScoreMode()) ||
				(app.mRelay && app.mRelay->GetRoom().gameMode == RelayClient::GameMode::Score);
			const int effectiveOnset = onsetDelaySec >= 0 ? onsetDelaySec
				: (isScore ? ActiveGameConfig::WeatherOnsetDelaySecScore()
					: ActiveGameConfig::WeatherOnsetDelaySecRace());
			if (effectiveOnset > 0)
			{
				out.footer = std::vformat(app.GetString("RELAY_WEATHER_PREVIEW_ONSET_HINT",
					"Arrives {}s into battle; Blover clears for {}s"),
					std::make_format_args(effectiveOnset, bloverSec));
			}
			else
			{
				out.footer = std::vformat(app.GetString("RELAY_WEATHER_BLOVER_HINT",
					"Use Blover while active to clear for {}s"),
					std::make_format_args(bloverSec));
			}
		}
		else
		{
			out.footer = std::vformat(app.GetString("RELAY_WEATHER_BLOVER_HINT",
				"Use Blover while active to clear for {}s"),
				std::make_format_args(bloverSec));
		}
	}
	return out;
}

double MovementSpeed(Kind kind, bool ice)
{
	if (!Precipitation(kind)) return 1.0;
	const int percent = kind == Weather::Kind::Rain ? ActiveGameConfig::Int("weather_system.zombie_speed_modifier.rain_percent", -5, -99, 0)
		: kind == Weather::Kind::AcidRain ? ActiveGameConfig::Int("weather_system.zombie_speed_modifier.acid_rain_percent", -5, -99, 0)
		: kind == Weather::Kind::LightSnow ? ActiveGameConfig::Int("weather_system.zombie_speed_modifier.light_snow_percent", -5, -99, 0)
		: ActiveGameConfig::Int("weather_system.zombie_speed_modifier.heavy_snow_percent", -7, -99, 0);
	return Weather::Speed(percent, ice ? ActiveGameConfig::Int("weather_system.zombie_speed_modifier.ice_bonus_percent", 12, 0, 100) : 0);
}

std::string SpeedChange(double speed, bool signedValue)
{
	const int bp = static_cast<int>(std::lround((speed - 1.0) * 10000));
	auto value = std::format("{}.{:02}", std::abs(bp) / 100, std::abs(bp) % 100);
	while (value.back() == '0') value.pop_back();
	if (value.back() == '.') value.pop_back();
	if (signedValue && bp) value.insert(0, bp > 0 ? "+" : "-");
	return value;
}

static bool HasWeather(LawnApp& app)
{
	return app.mBoard ? Enabled(*app.mBoard) : app.mRelay && app.mRelay->GetRoom().hasStage;
}

static Image* Art(LawnApp& app, const char* path)
{
	auto& cache = render.art;
	auto [it, fresh] = cache.try_emplace(path);
	if (fresh)
	{
		it->second.reset(app.GetImage(path));
#ifndef __ANDROID__
		if (!it->second)
		{
			if (const char* base = SDL_GetBasePath())
			{
				std::string baseDir(base);
				std::replace(baseDir.begin(), baseDir.end(), '\\', '/');
				if (!baseDir.empty() && baseDir.back() != '/')
					baseDir.push_back('/');
				constexpr std::array<const char*, 4> kPrefixes{{"", "../", "../../", "../../../"}};
				for (const char* prefix : kPrefixes)
				{
					it->second.reset(app.GetImage(baseDir + prefix + path));
					if (it->second)
						break;
				}
			}
		}
#endif
		if (std::string_view(path) == RainSheet)
		{
			if (it->second && !PrepareRainSheet(*it->second)) it->second.reset();
		}
		else
		{
			if (!it->second) it->second = Fallback(path);
			if (it->second && std::string_view(path) == LandFrost) FeatherLandFrost(*it->second);
		}
	}
	return it->second.get();
}
Rect BadgeRect(LawnApp& app)
{
	// Draft cards occupy the middle 664 pixels. Keep their hit regions unobstructed.
	const bool p1Draft = app.mSeedChooserScreen && app.mSeedChooserScreen->IsRelayDraftOpen();
	const bool p2Draft = app.mCoopStageWidget && app.mRelay && app.mRelay->CoopPhase() == RelayCoop::Phase::Draft;
	if (p1Draft || p2Draft)
		return Rect(4, 182, 62, 74);
	return Rect(478, 98, 94, 74);
}
bool Click(LawnApp& app, int x, int y)
{
	if (!HasWeather(app)) return false;
	auto& expanded = render.expanded;
	if (BadgeRect(app).Contains(x, y)) { expanded = !expanded; return true; }
	if (expanded) { expanded = false; return true; }
	return false;
}
void Badge(LawnApp& app, Graphics* g)
{
	if (!g || !HasWeather(app)) return;
	const auto k = app.mBoard ? Current(*app.mBoard) : Decode(app.mRelay->GetRoom().stage.weather);
	const auto frozen = [&] {
		if (app.mBoard) return app.mBoard->HasFrozenPool();
		const auto& stage = app.mRelay->GetRoom().stage;
		return Snow(k) && (stage.map == RelayClient::StageMap::Pool || stage.map == RelayClient::StageMap::Fog ||
			stage.activeMutatorId == "full_pool");
	};
	const auto r = BadgeRect(app);
	const int idx = static_cast<int>(k);
	const int cx = r.mX + r.mWidth / 2;
	const Color bg(24, 31, 44, 238);
	if (auto* icons = Art(app, "assets/ui/ui_weather_hud_icons.png"))
	{
		const int cw = std::max(1, icons->mWidth / 3);
		const int ch = std::max(1, icons->mHeight / 2);
		g->DrawImage(icons, Rect(cx - 26, r.mY, 52, 52), Rect(idx % 3 * cw, idx / 3 * ch, cw, ch));
	}
	BattleHud::DrawBeveledRect(g, r.mX, r.mY + 50, r.mWidth, 24, 4, bg);
	_Font* badgeFont = r.mWidth < 80 ? RelaySlateUi::MicroBoldFont() : RelaySlateUi::BodyFont();
	RelaySlateUi::DrawTextClipped(g, Name(app, k), badgeFont, Color(245, 215, 110, 255),
		{r.mX + 2, r.mY + 50, std::max(1, r.mWidth - 4), 24}, DS_ALIGN_CENTER, true);
	if (!render.expanded && (!app.mWidgetManager || !r.Contains(app.mWidgetManager->mLastMouseX, app.mWidgetManager->mLastMouseY))) return;

	const auto rules = BuildRuleLines(app, k, frozen(), true);
	_Font* titleFont = RelaySlateUi::CardTitleFont();
	_Font* bodyFont = RelaySlateUi::BodyFont();
	_Font* footerFont = RelaySlateUi::CompactFont();
	constexpr int kPadX = 14;
	constexpr int kPadY = 10;
	constexpr int kTitleH = 22;
	constexpr int kLineH = 20;
	constexpr int kFooterGap = 5;
	constexpr int kFooterH = 18;
	const int maxCardW = 460;
	const int maxTextW = maxCardW - kPadX * 2;
	const auto bodyLines = RelaySlateUi::WrapUtf8Lines(rules.body, bodyFont, maxTextW, 6);
	const auto footerLines = rules.footer.empty()
		? std::vector<std::string>{}
		: RelaySlateUi::WrapUtf8Lines(rules.footer, footerFont, maxTextW, 2);

	int contentW = titleFont ? titleFont->StringWidth(rules.title) : static_cast<int>(rules.title.size()) * 8;
	for (const auto& line : bodyLines)
		contentW = std::max(contentW, bodyFont ? bodyFont->StringWidth(line) : static_cast<int>(line.size()) * 7);
	for (const auto& line : footerLines)
		contentW = std::max(contentW, footerFont ? footerFont->StringWidth(line) : static_cast<int>(line.size()) * 6);

	const int cardW = std::clamp(contentW + kPadX * 2, 220, maxCardW);
	const int cardH = kPadY + kTitleH + 7 + static_cast<int>(bodyLines.size()) * kLineH +
		(footerLines.empty() ? 0 : (kFooterGap + static_cast<int>(footerLines.size()) * kFooterH)) + kPadY;
	const int cardX = std::clamp(cx - cardW / 2, 10, BOARD_WIDTH - cardW - 10);
	const int cardY = 176;

	RelaySlateUi::DrawClosedBeveledBox(g, {cardX, cardY, cardW, cardH}, 2,
		Color(22, 29, 42, 244), Color(245, 215, 110, 235), 1, true);
	RelaySlateUi::DrawTextClipped(g, rules.title, titleFont, Color(245, 215, 110, 255),
		{cardX + kPadX, cardY + kPadY, cardW - kPadX * 2, kTitleH}, DS_ALIGN_LEFT, true);
	const int divY = cardY + kPadY + kTitleH + 3;
	g->SetColor(Color(82, 98, 128, 190));
	g->FillRect(cardX + kPadX, divY, std::max(1, cardW - kPadX * 2), 1);
	int y = divY + 4;
	for (const auto& line : bodyLines)
	{
		RelaySlateUi::DrawTextClipped(g, line, bodyFont, Color(238, 243, 250, 255),
			{cardX + kPadX, y, cardW - kPadX * 2, kLineH}, DS_ALIGN_LEFT, true);
		y += kLineH;
	}
	if (!footerLines.empty())
	{
		y += kFooterGap;
		for (const auto& line : footerLines)
		{
			RelaySlateUi::DrawTextClipped(g, line, footerFont, Color(166, 194, 214, 255),
				{cardX + kPadX, y, cardW - kPadX * 2, kFooterH}, DS_ALIGN_LEFT, true);
			y += kFooterH;
		}
	}
}
}

namespace WeatherOverlaySystem
{
void Surface(LawnApp& app, Graphics* g, Kind k, int phase, int depth, const SurfaceGrid& grid,
	const TransitionVisual& visual)
{
	const float density = std::clamp(visual.density, 0.0f, 1.0f);
	if (!g || !Precipitation(k) || density <= 0.005f) return;
	Graphics draw(*g);
	draw.SetColorizeImages(true);
	if (Snow(k))
	{
		// The water pass owns the opaque ice and sub-ice aurora. Only frost dry ground here.
		if (grid.full) return;
		auto* frost = Art(app, LandFrost);
		if (!frost) return;
		const Rect src(0, 0, frost->GetWidth(), frost->GetHeight());
		draw.SetDrawMode(Graphics::DRAWMODE_NORMAL);
		draw.SetFastStretch(false);
		draw.SetLinearBlend(true);
		const auto tint = LandFrostTint(k, depth, grid.night, grid.fullLightmap);
		const int alpha = static_cast<int>(std::lround(static_cast<float>(tint.a) * density));
		if (alpha <= 0) return;
		draw.SetColor(Color(tint.r, tint.g, tint.b, alpha));
		if (grid.pool)
		{
			for (bool lower : {false, true})
			{
				const auto bank = PoolSurface::Bank(lower);
				draw.DrawImage(frost, Rect(bank.x, bank.y, bank.width, bank.height), src);
			}
		}
		else
			draw.DrawImage(frost, Rect(0, 72, BOARD_WIDTH, 500), src);
		return;
	}
	if (k == Kind::AcidRain)
	{
		const auto& clip = g->mClipRect;
		const int tintAlpha = static_cast<int>(std::lround(static_cast<float>(LawnEnvironment::AcidRainMaxAlpha) * density));
		if (tintAlpha > 0)
		{
			draw.SetColor(Color(18, 63, 24, tintAlpha));
			draw.FillRect(int(std::floor(clip.mX - g->mTransX)) - 1, int(std::floor(clip.mY - g->mTransY)) - 1,
				clip.mWidth + 2, clip.mHeight + 2);
		}
	}
	if (app.mClientSettings.mReduceHighWaveEffects) return;
	auto* sheet = Art(app, RainSheet);
	if (!sheet) return;
	draw.SetFastStretch(false);
	draw.SetLinearBlend(true);
	const float splashScale = visual.sweepingOut ? (density * density) : density;
	const int splashCount = std::clamp(static_cast<int>(std::lround(24.0f * (visual.sweepingOut ? 1.0f : density))), 0, 24);
	for (int i = 0; i < splashCount; ++i)
	{
		const int clock = phase + i * 17;
		const int age = clock % 43;
		if (age >= 24) continue;
		// Same cycle seed on host and replicas, independent of gameplay RNG.
		uint32_t seed = (i + 1u) * 0x9e3779b9u + (clock / 43) * 0x85ebca6bu;
		seed = (seed ^ (seed >> 16)) * 0x7feb352du;
		seed ^= seed >> 15;
		const int col = seed % 9, row = (seed >> 8) % (grid.pool ? 6 : 5);
		const bool water = LiveWater(grid, col, row);
		const bool pot = (grid.pots[row] & (1u << col)) != 0;
		const int dx = pot ? ((seed & 1) ? 29 : -29) : int((seed >> 16) % 47) - 23;
		const int x = LAWN_XMIN + col * LAWN_TILE_WIDTH + 40 + dx;
		const int slope = grid.roof && col < 5 ? dx / 4 : 0;
		const int y = LawnEnvironment::GridDrawY(col, row, grid.pool, grid.roof)
			+ (pot ? 67 : 26 + int((seed >> 24) % 44)) - slope;
		const auto& frame = water ? Ripples[age / 8] : Splashes[age / 6];
		const int w = water ? 14 + age : 16 + age / 4;
		const int h = (w * frame.h + frame.w / 2) / frame.w;
		const int baseAlpha = std::min({190, (age + 1) * 38, (24 - age) * 24});
		const int alpha = static_cast<int>(std::lround(static_cast<float>(baseAlpha) * splashScale));
		if (alpha <= 2) continue;
		draw.SetColor(k == Kind::AcidRain ? Color(196,255,86,alpha) : Color(202,244,255,alpha));
		draw.DrawImage(sheet, Rect(x - w / 2, y - (water ? h / 2 : h), w, h),
			Rect(frame.x, frame.y, frame.w, frame.h));
	}
}
void Air(LawnApp& app, Graphics* g, Kind k, int phase, int depth, const TransitionVisual& visual, float subTick)
{
	const float density = std::clamp(visual.density, 0.0f, 1.0f);
	if (!g || !Precipitation(k) || density <= 0.005f) return;
	const bool snow = Snow(k);
	const bool low = app.mClientSettings.mReduceHighWaveEffects;
#ifdef __ANDROID__
	constexpr bool mobile = true;
#else
	constexpr bool mobile = false;
#endif
	const int fullCount = Budget(snow, mobile, low, static_cast<int>(app.mClientSettings.mLightingMode)) /
		(k == Kind::LightSnow ? 2 : 1);
	if (snow)
	{
		LawnEnvironment::Snow visualSnow{};
		visualSnow.phase = phase;
		visualSnow.fade = std::clamp(depth, 0, 30);
		visualSnow.reducedEffects = low;
		WeatherVfx::DrawSnowfall(g, visualSnow, fullCount, density, visual.gustProgress, visual.sweepingOut);
		return;
	}
	auto* image = Art(app, RainSheet);
	if (!image) return;
	const int count = visual.sweepingOut
		? fullCount
		: std::clamp(static_cast<int>(std::lround(static_cast<float>(fullCount) * density)), 1, fullCount);
	const float clampedSub = std::clamp(subTick, 0.0f, 1.0f);
	Graphics draw(*g);
	draw.SetColorizeImages(true);
	draw.SetFastStretch(false);
	draw.SetLinearBlend(true);
	const int clipLeft = static_cast<int>(std::floor(g->mClipRect.mX - g->mTransX)) - 20;
	const int clipWidth = std::max(840, g->mClipRect.mWidth + 40);
	const float p = std::clamp(visual.gustProgress, 0.0f, 1.0f);
	const float sweepCurve = p * p;
	for (int i = 0; i < count; ++i)
	{
		const int speed = 7 + i % 4;
		const float elapsedF = static_cast<float>(i * 173 + phase * speed) + clampedSub * static_cast<float>(speed);
		const int elapsed = static_cast<int>(std::floor(elapsedF));
		int y = static_cast<int>(std::floor(std::fmod(elapsedF, 640.0f))) - 30;
		int x = clipLeft + (i * 307 + clipWidth + 40 - y / 5) % clipWidth;
		const int baseAlpha = 95 + i % 76;
		const int alpha = static_cast<int>(std::lround(static_cast<float>(baseAlpha) * density));
		if (alpha <= 2) continue;
		const Color streakCol(k == Kind::AcidRain ? 164 : 219, 248, k == Kind::AcidRain ? 90 : 255, alpha);
		const unsigned cycle = static_cast<unsigned>(std::max(0, elapsed) / 640);
		const auto& frame = Streaks[((i + 161u * cycle) * 2654435769u) >> 30];
		const int length = 24 + (i * 7) % 15;
		const int width = (length * frame.w + frame.h / 2) / frame.h;
		if (visual.sweepingOut)
		{
			const float speedScale = 0.78f + 0.36f * static_cast<float>(i % 4) / 3.0f;
			const float sx = static_cast<float>(x) + 520.0f * sweepCurve * speedScale;
			const float sy = static_cast<float>(y) - 175.0f * sweepCurve * speedScale;
			const float angle = -1.18f * std::min(1.0f, p * 1.45f);
			const float scaleX = static_cast<float>(width) / static_cast<float>(std::max(1, frame.w));
			const float scaleY = static_cast<float>(length) * (1.0f + 0.55f * p) / static_cast<float>(std::max(1, frame.h));
			SexyTransform2D transform;
			PvzpScaleRotateTransformMatrix(transform, sx + static_cast<float>(g->mTransX), sy + static_cast<float>(g->mTransY),
				angle, scaleX, scaleY);
			PvzpBltMatrix(g, image, transform, g->mClipRect, streakCol, Graphics::DRAWMODE_NORMAL,
				Rect(frame.x, frame.y, frame.w, frame.h));
		}
		else
		{
			draw.SetColor(streakCol);
			draw.DrawImage(image, Rect(x, y, width, length),
				Rect(frame.x, frame.y, frame.w, frame.h));
		}
	}
}
void Dome(LawnApp& app, Graphics* g, int x, int y, int phase)
{
	if (!g) return;
	auto* image = Art(app, "assets/vfx/vfx_umbrella_dome_shield.png");
	if (!image) return;
	Graphics draw(*g);
	draw.SetColorizeImages(true);
	draw.SetLinearBlend(true);
	draw.SetColor(Color(255, 255, 255, app.mClientSettings.mReduceHighWaveEffects ? 37 : 51 + static_cast<int>(5 * std::sin(phase * 0.035))));
	draw.DrawImage(image, Rect(x - 120, y - 118, 320, 160), Rect(0, 0, image->GetWidth(), image->GetHeight()));
}
}

namespace
{
std::unordered_map<const Board*, uint64_t> gTestBossEffectiveDamage;

uint64_t ComputeTestRaceBossMaxHp(int theDifficulty, int thePlayerCount)
{
	const int aDiff = std::clamp(theDifficulty, 0, 3);
	const int aIdx = std::clamp(thePlayerCount, 1, 4) - 1;
	static constexpr const char* kDiffKeys[4] = {"fast", "normal", "hard", "extreme"};
	static constexpr double kDefaultDiffMults[4] = {0.75, 1.0, 1.35, 1.8};
	static constexpr double kDefaultPlayerScales[4] = {1.0, 1.5, 2.0, 2.5};
	const int aBaseHp = ActiveGameConfig::Int("zombie_health.25", 180000, 1000, 1000000);
	const double aScale = ActiveGameConfig::Number(
		std::format("boss_zomboss.playerHealthScale.{}", aIdx), kDefaultPlayerScales[aIdx], 0.25, 10.0);
	const double aDiffMult = ActiveGameConfig::Number(
		std::format("boss_zomboss.difficultyHealthMultiplier.{}", kDiffKeys[aDiff]), kDefaultDiffMults[aDiff], 0.1, 20.0);
	return static_cast<uint64_t>(std::max<long long>(1000LL, std::llround(static_cast<double>(aBaseHp) * aScale * aDiffMult)));
}
}

Board::~Board()
{
	gTestBossEffectiveDamage.erase(this);
	Weather::Reset(*this);
	LawnWeatherHud::ClearOwner(this);
	RelayQuickSunHud::ClearOwner(this);
	PlantStatusView::ClearBoard(this);
	PuppeteerSideTable::ClearBoard(this);
	TombRaiserSideTable::ClearBoard(this);
	SnapdragonSideTable::ClearBoard(this);
	SolarSageSideTable::ClearBoard(this);
	MeteorShowerSideTable::ClearBoard(this);
	ZombieCcImmunitySideTable::ClearBoard(this);
	EgyptSandstormSystem::Reset(*this);
	EgyptGravestoneSystem::Reset(*this);
	MapThemeManager::ReleaseTextures();
	Chat::Close(*this);
}

void BoardInitForPlayer()
{
	gShownMoreSunTutorial = false;
}

namespace
{
struct SunRescueSparkle
{
	float x = 0.0f;
	float y = 0.0f;
	int age = 0;
	static constexpr int kMaxAge = 24;
};

std::unordered_map<const Board*, std::vector<SunRescueSparkle>>& GoldSunRescueSparkles()
{
	static std::unordered_map<const Board*, std::vector<SunRescueSparkle>> sMap;
	return sMap;
}

void ClearGoldSunRescueSparkles(const Board* board)
{
	GoldSunRescueSparkles().erase(board);
}

void UpdateGoldSunRescueSparkles(const Board* board)
{
	auto& map = GoldSunRescueSparkles();
	auto it = map.find(board);
	if (it == map.end())
		return;
	auto& list = it->second;
	for (auto& s : list)
		++s.age;
	std::erase_if(list, [](const SunRescueSparkle& s) { return s.age >= SunRescueSparkle::kMaxAge; });
	if (list.empty())
		map.erase(it);
}

void DrawGoldSunRescueSparkles(const Board* board, LawnApp* app, Graphics* g)
{
	if (!board || !app || !g || !app->mGLInterface)
		return;
	const auto& map = GoldSunRescueSparkles();
	auto it = map.find(board);
	if (it == map.end() || it->second.empty())
		return;
	const bool lowFx = app->mClientSettings.mReduceHighWaveEffects;
	constexpr std::array<std::pair<float, float>, 4> kDirs = {{
		{-1.0f, -0.8f}, {1.0f, -0.7f}, {-0.7f, 0.9f}, {0.8f, 0.8f}
	}};
	for (const auto& s : it->second)
	{
		const float u = std::clamp(static_cast<float>(s.age) / static_cast<float>(SunRescueSparkle::kMaxAge), 0.0f, 1.0f);
		const int alpha = static_cast<int>(std::lround((1.0f - u) * 230.0f));
		if (alpha <= 4)
			continue;
		if (lowFx)
		{
			RelayDraftUi::DrawStarSparkleAt(g, *app, s.x, s.y - u * 8.0f, 20.0f * (1.0f - 0.35f * u), alpha);
			continue;
		}
		const float spread = 6.0f + u * 18.0f;
		const float sizePx = 18.0f * (1.0f - 0.3f * u);
		for (const auto& [dx, dy] : kDirs)
			RelayDraftUi::DrawStarSparkleAt(g, *app, s.x + dx * spread, s.y + dy * spread - u * 5.0f, sizePx, alpha);
	}
}
} // namespace

void Board::DisposeBoard()
{
	gTestBossEffectiveDamage.erase(this);
	ClearGoldSunRescueSparkles(this);
	LawnWeatherHud::ClearOwner(this);
	RelayQuickSunHud::ClearOwner(this);
	if (mApp->mRelay)
		for (Zombie* z : mZombies)
			if (z->mZombieType == ZOMBIE_PUPPETEER && !z->mDead)
				mApp->mRelay->CapturePuppeteerProgress(*this, *z);
	PlantStatusView::ClearBoard(this);
	PuppeteerSideTable::ClearBoard(this);
	TombRaiserSideTable::ClearBoard(this);
	SnapdragonSideTable::ClearBoard(this);
	SolarSageSideTable::ClearBoard(this);
	MeteorShowerSideTable::ClearBoard(this);
	ZombieCcImmunitySideTable::ClearBoard(this);
	EgyptSandstormSystem::Reset(*this);
	EgyptGravestoneSystem::Reset(*this);
	MapThemeManager::ReleaseTextures();
	mBattleLighting.Reset();
	ClearFriendlyIce();
	mDoomRadiationFields.clear();
	mPotatoScorchFields.clear();
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
		mApp->mZenGarden->LeaveGarden();
	if (mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM)
		mChallenge->TreeOfWisdomLeave();

	mApp->mSoundSystem->StopFoley(FoleyType::FOLEY_RAIN);
	mApp->mZenGarden->mBoard = nullptr;
	mApp->CrazyDaveDie();
	mApp->mEffectSystem->EffectSystemFreeAll();
}

namespace
{
bool IsBlockingEnemyZombie(Zombie* zombie, bool ignoreNetworkPuppeteer)
{
	if (!zombie || zombie->mDead || zombie->IsDeadOrDying())
		return false;
	if (ignoreNetworkPuppeteer)
	{
		if (const auto* st = PuppeteerSideTable::TryGet(*zombie);
			st && st->network && (st->boss == 1 || st->boss == 11))
			return false;
	}
	return (zombie->mHasHead && !zombie->mMindControlled) ||
		zombie->HasPendingBungeePayload();
}
}

bool Board::RelayWavesCleared()
{
	if (EgyptSandstormSystem::HasPendingWarnings(*this)) return false;
	if (mNumWaves <= 0 || mCurrentWave < mNumWaves)
        return false;
    for (auto* zombie : mZombies)
    {
        if (IsBlockingEnemyZombie(zombie, true))
            return false;
    }
	if (mRiseFromGraveCounter <= 0 || HasGiantTossArenaMutator() ||
		mApp->mGameMode == GAMEMODE_CHALLENGE_WAR_AND_PEAS || mApp->mGameMode == GAMEMODE_CHALLENGE_WAR_AND_PEAS_2)
		return true;
	// The ice trap suppresses sky/pool spawns only if it lasts through the countdown.
	if ((StageHasRoof() || StageHasPool()) && mIceTrapCounter < mRiseFromGraveCounter)
		return false;
	return StageHasPool() || CountSpawnableGraveStones() == 0;
}

bool Board::AreEnemyZombiesOnScreen()
{
	for (Zombie* aZombie : mZombies)
	{
		if (IsBlockingEnemyZombie(aZombie, false))
			return true;
	}
	return false;
}

int Board::CountZombiesOnScreen()
{
	int aCount = 0;
	for (Zombie* aZombie : mZombies)
	{
		if (aZombie->mDead)
			continue;
		if (aZombie->mHasHead && !aZombie->IsDeadOrDying() && !aZombie->mMindControlled && aZombie->IsOnBoard())
		{
			aCount++;
		}
	}
	return aCount;
}

int Board::GetLiveGargantuarCount() {
	int aCount = 0;
	for (Zombie* aZombie : mZombies)
	{
		if (aZombie->mDead)
			continue;
		if (aZombie->mHasHead && !aZombie->IsDeadOrDying() && aZombie->IsOnBoard() && (aZombie->mZombieType == ZombieType::ZOMBIE_GARGANTUAR || aZombie->mZombieType == ZombieType::ZOMBIE_REDEYE_GARGANTUAR))
		{
			aCount++;
		}
	}
	return aCount;
}

int Board::CountUntriggerLawnMowers()
{
	int aCount = 0;
	for (LawnMower* aLawnMower : mLawnMowers)
	{
		if (aLawnMower->mDead)
			continue;
		if (aLawnMower->mMowerState != LawnMowerState::MOWER_TRIGGERED && aLawnMower->mMowerState != LawnMowerState::MOWER_SQUISHED)
		{
			aCount++;
		}
	}
	return aCount;
}

void Board::TryToSaveGame()
{
	std::string aFileName = GetSavedGameName(mApp->mGameMode, mApp->mPlayerInfo->mId);

	if (NeedSaveGame())
	{
		if (mBoardFadeOutCounter > 0)
		{
			CompleteEndLevelSequenceForSaving();
			return;
		}

		MkDir(GetAppDataPath("userdata"));
		mApp->mMusic->GameMusicPause(true);
		LawnSaveGame(this, aFileName);
		if (!mApp->UsesRelayCombatRules())
			RelayHexWarehouse::SaveSoloBattleSnapshot(aFileName, mApp->SoloActiveWarehouseHexIds());
		mApp->ClearUpdateBacklog();
		SurvivalSaveScore();
	}
}

bool Board::NeedSaveGame()
{
	return
		!mApp->mRelay && !mApp->mAugmentTestActive &&
		mApp->mGameMode != GameMode::GAMEMODE_CHALLENGE_ICE &&
		mApp->mGameMode != GameMode::GAMEMODE_UPSELL &&
		mApp->mGameMode != GameMode::GAMEMODE_INTRO &&
		mApp->mGameMode != GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN &&
		mApp->mGameMode != GameMode::GAMEMODE_TREE_OF_WISDOM &&
		mApp->mGameScene == GameScenes::SCENE_PLAYING;
}

void Board::SaveGame(const std::string& theFileName)
{
	LawnSaveGame(this, theFileName);
	if (!mApp->UsesRelayCombatRules())
		RelayHexWarehouse::SaveSoloBattleSnapshot(theFileName, mApp->SoloActiveWarehouseHexIds());
}

void Board::ResetFPSStats()
{
	int64_t aTickCount = SDL_GetTicks();
	mStartDrawTime = aTickCount;
	mIntervalDrawTime = aTickCount;
	mDrawCount = 1;
	mIntervalDrawCountStart = 1;
}

bool Board::LoadGame(const std::string& theFileName)
{
	MeteorShowerSideTable::ClearBoard(this);
	ZombieCcImmunitySideTable::ClearBoard(this);
	TombRaiserSideTable::ClearBoard(this);
	if (!LawnLoadGame(this, theFileName))
		return false;

	if (!mApp->UsesRelayCombatRules())
	{
		std::vector<std::string> restoredHexIds;
		if (mApp->IsSoloHexWarehouseEligibleForCurrentLevel() &&
			RelayHexWarehouse::LoadSoloBattleSnapshot(theFileName, restoredHexIds) &&
			!restoredHexIds.empty())
		{
			mApp->ApplySoloWarehouseHexIds(restoredHexIds);
			if (mApp->GetRelayPerks().HasEffect(RelayPerkEffect::BottomlessPocket, SEED_NONE) &&
				mSeedBank && mSeedBank->mNumPackets == GetBaseNumSeedsInBank() + 1)
			{
				mBonusSlotIndex = GetBaseNumSeedsInBank();
			}
		}
		else
		{
			mApp->ApplySoloWarehouseHexIds({});
		}
	}

	RefreshPlanternAuras();
	RebuildPumpkinAuras(false);
	RebuildFlowerPotSupport();
	for (Plant* aPlant : mPlants)
	{
		if (aPlant->mSeedType != SEED_INSTANT_COFFEE || aPlant->mCoffeeTargetLoaded || aPlant->mDoSpecialCountdown <= 0 ||
			aPlant->NotOnGround())
			continue;
		if (Plant* aTarget = CoffeeTargetAt(aPlant->mPlantCol, aPlant->mRow))
			aPlant->mCoffeeTarget = static_cast<PlantID>(mPlants.DataArrayGetID(aTarget));
	}
	LoadBackgroundImages();
	mApp->ClearUpdateBacklog();
	ResetFPSStats();
	UpdateLayers();
	return true;
}

GridItem* Board::GetGridItemAt(GridItemType theGridItemType, int theGridX, int theGridY)
{
	for (GridItem* aGridItem : mGridItems)
	{
		if (aGridItem->mDead)
			continue;
		if (aGridItem->mGridX == theGridX && aGridItem->mGridY == theGridY && aGridItem->mGridItemType == theGridItemType)
		{
			return aGridItem;
		}
	}
	return nullptr;
}

GridItem* Board::GetRake()
{
	for (GridItem* aGridItem : mGridItems)
	{
		if (aGridItem->mDead)
			continue;
		if (aGridItem->mGridItemType == GridItemType::GRIDITEM_RAKE)
		{
			return aGridItem;
		}
	}
	return nullptr;
}

GridItem* Board::GetCraterAt(int theGridX, int theGridY)
{
	return GetGridItemAt(GridItemType::GRIDITEM_CRATER, theGridX, theGridY);
}

GridItem* Board::GetGraveStoneAt(int theGridX, int theGridY)
{
	return GetGridItemAt(GridItemType::GRIDITEM_GRAVESTONE, theGridX, theGridY);
}

GridItem* Board::GetLadderAt(int theGridX, int theGridY)
{
	return GetGridItemAt(GridItemType::GRIDITEM_LADDER, theGridX, theGridY);
}

GridItem* Board::GetScaryPotAt(int theGridX, int theGridY)
{
	return GetGridItemAt(GridItemType::GRIDITEM_SCARY_POT, theGridX, theGridY);
}

GridItem* Board::GetZenToolAt(int theGridX, int theGridY)
{
	return GetGridItemAt(GridItemType::GRIDITEM_ZEN_TOOL, theGridX, theGridY);
}

bool Board::CanAddGraveStoneAt(int theGridX, int theGridY)
{
	if (mGridSquareType[theGridX][theGridY] != GridSquareType::GRIDSQUARE_GRASS && mGridSquareType[theGridX][theGridY] != GridSquareType::GRIDSQUARE_HIGH_GROUND)
	{
		return false;
	}

	for (GridItem* aGridItem : mGridItems)
	{
		if (aGridItem->mDead)
			continue;
		if (aGridItem->mGridX == theGridX && aGridItem->mGridY == theGridY)
		{
			if (aGridItem->mGridItemType == GridItemType::GRIDITEM_GRAVESTONE ||
				aGridItem->mGridItemType == GridItemType::GRIDITEM_CRATER ||
				aGridItem->mGridItemType == GridItemType::GRIDITEM_LADDER)
				return false;
		}
	}
	return true;
}

int Board::MakeRenderOrder(RenderLayer theRenderLayer, int theRow, int theLayerOffset)
{
	return theRow * static_cast<int>(RenderLayer::RENDER_LAYER_ROW_OFFSET) + theRenderLayer + theLayerOffset;
}

GridItem* Board::AddALadder(int theGridX, int theGridY)
{
	GridItem* aLadder = mGridItems.TryAlloc();
	if (!aLadder)
		return nullptr;
	aLadder->mGridItemType = GridItemType::GRIDITEM_LADDER;
	aLadder->mRenderOrder = MakeRenderOrder(RenderLayer::RENDER_LAYER_PLANT, theGridY, 800);
	aLadder->mGridX = theGridX;
	aLadder->mGridY = theGridY;
	return aLadder;
}

GridItem* Board::AddACrater(int theGridX, int theGridY)
{
	GridItem* aCrater = mGridItems.TryAlloc();
	if (!aCrater)
		return nullptr;
	aCrater->mGridItemType = GridItemType::GRIDITEM_CRATER;
	aCrater->mRenderOrder = MakeRenderOrder(RenderLayer::RENDER_LAYER_GROUND, theGridY, 1);
	aCrater->mGridX = theGridX;
	aCrater->mGridY = theGridY;
	return aCrater;
}

GridItem* Board::AddAGraveStone(int theGridX, int theGridY)
{
	GridItem* aGraveStone = mGridItems.TryAlloc();
	if (!aGraveStone)
		return nullptr;
	aGraveStone->mGridItemType = GridItemType::GRIDITEM_GRAVESTONE;
	aGraveStone->mGridItemCounter = -Rand(50);
	aGraveStone->mRenderOrder = MakeRenderOrder(RenderLayer::RENDER_LAYER_GRAVE_STONE, theGridY, 3);
	aGraveStone->mGridX = theGridX;
	aGraveStone->mGridY = theGridY;
	return aGraveStone;
}

void Board::AddGraveStones(int theGridX, int theCount, MTRand& theLevelRNG)
{
	PVZP_ASSERT(theCount <= MAX_GRID_SIZE_Y);

	// Clamp theCount to the number of squares that can hold a grave stone, otherwise the loop below would never terminate
	//GridItem* aGridItem = nullptr;
	//bool aAllowGraveStone[MAX_GRID_SIZE_Y] = { false };
	int aGridAllowGraveStonesCount = 0;
	for (int y = 0; y < MAX_GRID_SIZE_Y; y++)
	{
		if (CanAddGraveStoneAt(theGridX, y))
		{
			aGridAllowGraveStonesCount++;
		}
	}
	theCount = std::min(theCount, aGridAllowGraveStonesCount);

	int i = 0;
	while (i < theCount)
	{
		int aGridY = theLevelRNG.Next((unsigned long)MAX_GRID_SIZE_Y);
		//if (aAllowGraveStone[aGridY])
		//{
		//	aAllowGraveStone[aGridY] = false;
		//	GridItem* aGraveStone = AddAGraveStone(theGridX, aGridY);
		//	++i;
		//}
		// re-check each time instead of a cached allowance array, which could go stale if AddAGraveStone() changes
		if (CanAddGraveStoneAt(theGridX, aGridY))
		{
			AddAGraveStone(theGridX, aGridY);
			++i;
		}
	}
}

int Board::GetNumWavesPerFlag()
{
	return (mApp->IsFirstTimeAdventureMode() && mNumWaves < 10) ? mNumWaves : 10;
}

bool Board::IsFlagWave(int theWaveNumber)
{
	if (mApp->IsFirstTimeAdventureMode() && mLevel == 1)
		return false;

	if (IsRelayScoreMode() && mNumWaves > 0)
		return theWaveNumber == mNumWaves - 1;

	int aWavesPerFlag = GetNumWavesPerFlag();
	return theWaveNumber % aWavesPerFlag == aWavesPerFlag - 1;
}

void ZombiePickerInitForWave(ZombiePicker* theZombiePicker)
{
	theZombiePicker->mZombieCount = 0;
	theZombiePicker->mZombiePoints = 0;
	memset(theZombiePicker->mZombieTypeCount, 0, sizeof(theZombiePicker->mZombieTypeCount));
}

void ZombiePickerInit(ZombiePicker* theZombiePicker)
{
	ZombiePickerInitForWave(theZombiePicker);
	memset(theZombiePicker->mAllWavesZombieTypeCount, 0, sizeof(theZombiePicker->mAllWavesZombieTypeCount));
}

void Board::PutZombieInWave(ZombieType theZombieType, int theWaveNumber, ZombiePicker* theZombiePicker)
{
	PVZP_ASSERT(theWaveNumber < MAX_ZOMBIE_WAVES && theZombiePicker->mZombieCount < MAX_ZOMBIES_IN_WAVE);
	mZombiesInWave[theWaveNumber][theZombiePicker->mZombieCount++] = theZombieType;
	if (theZombiePicker->mZombieCount < MAX_ZOMBIES_IN_WAVE)
	{
		mZombiesInWave[theWaveNumber][theZombiePicker->mZombieCount] = ZombieType::ZOMBIE_INVALID;
	}
	theZombiePicker->mZombiePoints -= GetZombieDefinition(theZombieType).mZombieValue;
	theZombiePicker->mZombieTypeCount[theZombieType]++;
	theZombiePicker->mAllWavesZombieTypeCount[theZombieType]++;
}

void Board::PutInMissingZombies(int theWaveNumber, ZombiePicker* theZombiePicker)
{
	for (ZombieType aZombieType = ZombieType::ZOMBIE_NORMAL; aZombieType < ZombieType::NUM_ZOMBIE_TYPES; aZombieType = static_cast<ZombieType>(static_cast<int>(aZombieType) + 1))
	{
		if (theZombiePicker->mZombieTypeCount[aZombieType] <= 0 && aZombieType != ZombieType::ZOMBIE_YETI && CanZombieSpawnOnLevel(aZombieType, mLevel))
		{
			PutZombieInWave(aZombieType, theWaveNumber, theZombiePicker);
		}
	}
}

void Board::PickZombieWaves()
{
	// Set the total number of waves
	if (mApp->IsAdventureMode())
	{
		if (mApp->IsWhackAZombieLevel())
		{
			mNumWaves = 8;
		}
		else
		{
			mNumWaves = gZombieWaves[std::clamp(mLevel - 1, 0, NUM_LEVELS - 1)];
			if (!mApp->IsFirstTimeAdventureMode() && !mApp->IsMiniBossLevel())
			{
				mNumWaves = mNumWaves < 10 ? 20 : mNumWaves + 10;
			}
		}
	}
	else
	{
		GameMode aGameMode = mApp->mGameMode;
		if (mApp->IsSurvivalMode() || aGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND)
			mNumWaves = GetNumWavesPerSurvivalStage();
		else if (aGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN || aGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM || mApp->IsSquirrelLevel())
			mNumWaves = 0;
		else if (aGameMode == GameMode::GAMEMODE_CHALLENGE_WHACK_A_ZOMBIE)
			mNumWaves = 12;
		else if (aGameMode == GameMode::GAMEMODE_CHALLENGE_WALLNUT_BOWLING || aGameMode == GameMode::GAMEMODE_CHALLENGE_AIR_RAID ||
				 aGameMode == GameMode::GAMEMODE_CHALLENGE_GRAVE_DANGER || aGameMode == GameMode::GAMEMODE_CHALLENGE_HIGH_GRAVITY ||
				 aGameMode == GameMode::GAMEMODE_CHALLENGE_PORTAL_COMBAT || aGameMode == GameMode::GAMEMODE_CHALLENGE_WAR_AND_PEAS ||
				 aGameMode == GameMode::GAMEMODE_CHALLENGE_INVISIGHOUL)
			mNumWaves = 20;
		else if (mApp->IsStormyNightLevel() || mApp->IsLittleTroubleLevel() || mApp->IsBungeeBlitzLevel() ||
				 aGameMode == GameMode::GAMEMODE_CHALLENGE_COLUMN || mApp->IsShovelLevel() || aGameMode == GameMode::GAMEMODE_CHALLENGE_WAR_AND_PEAS_2 ||
				 aGameMode == GameMode::GAMEMODE_CHALLENGE_WALLNUT_BOWLING_2 || aGameMode == GameMode::GAMEMODE_CHALLENGE_POGO_PARTY)
			mNumWaves = 30;
		else
			mNumWaves = 40;
	}

	ZombiePicker aZombiePicker;
	ZombiePickerInit(&aZombiePicker);
	ZombieType aIntroZombieType = GetIntroducedZombieType();
	PVZP_ASSERT(mNumWaves <= MAX_ZOMBIE_WAVES);

	for (int aWave = 0; aWave < mNumWaves; aWave++)
	{
		ZombiePickerInitForWave(&aZombiePicker);
		mZombiesInWave[aWave][0] = ZombieType::ZOMBIE_INVALID;

		bool aIsFlagWave = IsFlagWave(aWave);
		bool aIsFinalWave = aWave == mNumWaves - 1;

		if (mApp->IsBungeeBlitzLevel() && aIsFlagWave)
		{
			for (int _i = 0; _i < 5; _i++)
				PutZombieInWave(ZombieType::ZOMBIE_BUNGEE, aWave, &aZombiePicker);

			if (!aIsFinalWave)
				continue;
		}

		int& aZombiePoints = aZombiePicker.mZombiePoints;
		if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND)
		{
			aZombiePoints = (mChallenge->mSurvivalStage * GetNumWavesPerSurvivalStage() + aWave + 10) * 2 / 5 + 1;
		}
		else if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_GARGANTUAR_LEGION)
	{
		mZombieCountDown = RandRangeInt(2000, 3000);
	}
	else if (mApp->IsSurvivalMode() && mChallenge->mSurvivalStage > 0)
		{
			aZombiePoints = (mChallenge->mSurvivalStage * GetNumWavesPerSurvivalStage() + aWave) * 2 / 5 + 1;
		}
		else if (mApp->IsAdventureMode() && mApp->HasFinishedAdventure() && mLevel != 5)
		{
			aZombiePoints = aWave * 2 / 5 + 1;
		}
		else
		{
			aZombiePoints = aWave / 3 + 1;
		}

		if (aIsFlagWave)
		{
			int aPlainZombiesNum = std::min(aZombiePoints, 8);
			aZombiePoints *= 2.5f;

			if (mApp->mGameMode != GameMode::GAMEMODE_CHALLENGE_WAR_AND_PEAS && mApp->mGameMode != GameMode::GAMEMODE_CHALLENGE_WAR_AND_PEAS_2)
			{
				for (int _i = 0; _i < aPlainZombiesNum; _i++)
				{
					PutZombieInWave(ZombieType::ZOMBIE_NORMAL, aWave, &aZombiePicker);
				}
				PutZombieInWave(ZombieType::ZOMBIE_FLAG, aWave, &aZombiePicker);
			}
		}

		// Certain levels multiply the zombie points
		if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_COLUMN)
		{
			aZombiePoints *= 6;
		}
		else if (mApp->IsLittleTroubleLevel() || mApp->IsWallnutBowlingLevel())
		{
			aZombiePoints *= 4;
		}
		else if (mApp->IsMiniBossLevel())
		{
			aZombiePoints *= 3;
		}
		else if (mApp->IsStormyNightLevel() && mApp->IsAdventureMode())
		{
			aZombiePoints *= 3;
		}
		else if (mApp->IsShovelLevel() || mApp->IsBungeeBlitzLevel() || mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_PORTAL_COMBAT || mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_INVISIGHOUL)
		{
			aZombiePoints *= 2;
		}

		// Newly introduced zombies have fixed spawns in specific waves
		if (aIntroZombieType != ZombieType::ZOMBIE_INVALID && aIntroZombieType != ZombieType::ZOMBIE_DUCKY_TUBE)
		{
			bool aSpawnIntro = false;
			if ((aIntroZombieType == ZombieType::ZOMBIE_DIGGER || aIntroZombieType == ZombieType::ZOMBIE_BALLOON))
			{
				if (aWave + 1== 7 || aIsFinalWave)
				{
					aSpawnIntro = true;
				}
			}
			else if (aIntroZombieType == ZombieType::ZOMBIE_YETI)
			{
				if (aWave == mNumWaves / 2 && !mApp->mSawYeti)
				{
					aSpawnIntro = true;
				}
			}
			else if (aWave == mNumWaves / 2 || aIsFinalWave)
			{
				aSpawnIntro = true;
			}

			if (aSpawnIntro)
			{
				PutZombieInWave(aIntroZombieType, aWave, &aZombiePicker);
			}
		}

		// Level 5-10 adds a Gargantuar to the final wave
		if (mLevel == 50 && aIsFinalWave)
		{
			PutZombieInWave(ZombieType::ZOMBIE_GARGANTUAR, aWave, &aZombiePicker);
		}
		// The final wave of an adventure level includes every zombie type of the level
		if (mApp->IsAdventureMode() && aIsFinalWave)
		{
			PutInMissingZombies(aWave, &aZombiePicker);
		}
		if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_COLUMN)
		{
			if (aWave % 10 == 5)
			{
				for (int _i = 0; _i < 10; _i++)
				{
					PutZombieInWave(ZombieType::ZOMBIE_LADDER, aWave, &aZombiePicker);
				}
			}

			if (aWave % 10 == 8)
			{
				for (int _i = 0; _i < 10; _i++)
				{
					PutZombieInWave(ZombieType::ZOMBIE_JACK_IN_THE_BOX, aWave, &aZombiePicker);
				}
			}

			if (aWave == 19)
			{
				for (int _i = 0; _i < 3; _i++)
				{
					PutZombieInWave(ZombieType::ZOMBIE_GARGANTUAR, aWave, &aZombiePicker);
				}
			}
			if (aWave == 29)
			{
				for (int _i = 0; _i < 5; _i++)
				{
					PutZombieInWave(ZombieType::ZOMBIE_GARGANTUAR, aWave, &aZombiePicker);
				}
			}
		}

		// Spend the remaining zombie points on random zombies
		while (aZombiePoints > 0 && aZombiePicker.mZombieCount < MAX_ZOMBIES_IN_WAVE)
		{
			ZombieType aZombieType = PickZombieType(aZombiePoints, aWave, &aZombiePicker);
			PutZombieInWave(aZombieType, aWave, &aZombiePicker);
		}
	}
}

int Board::GetLevelRandSeed()
{
	int aRndSeed = mApp->mPlayerInfo->mId + mBoardRandSeed;
	if (mApp->IsAdventureMode())
	{
		aRndSeed += mApp->mPlayerInfo->mFinishedAdventure * 101 + mLevel;
	}
	else
	{
		aRndSeed += mChallenge->mSurvivalStage * 101 + mApp->mGameMode;
	}
	return aRndSeed;
}

void Board::LoadBackgroundImages()
{
	switch (mBackground)
	{
	case BackgroundType::BACKGROUND_1_DAY:
		mLoadedResourceNames.push_back("DelayLoad_Background1");
		if (mHasWaterwayMap)
			mLoadedResourceNames.push_back("DelayLoad_Background3");
		if ((mApp->IsAdventureMode() && mLevel <= 4) || mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_RESODDED)
		{
			mLoadedResourceNames.push_back("DelayLoad_BackgroundUnsodded");
		}
		break;

	case BackgroundType::BACKGROUND_2_NIGHT:
		mLoadedResourceNames.push_back("DelayLoad_Background2");
		break;

	case BackgroundType::BACKGROUND_3_POOL:
		mLoadedResourceNames.push_back("DelayLoad_Background3");
		break;

	case BackgroundType::BACKGROUND_4_FOG:
		mLoadedResourceNames.push_back("DelayLoad_Background4");
		break;

	case BackgroundType::BACKGROUND_5_ROOF:
		mLoadedResourceNames.push_back("DelayLoad_Background5");
		break;

	case BackgroundType::BACKGROUND_6_BOSS:
		mLoadedResourceNames.push_back("DelayLoad_Background6");
		break;

	case BackgroundType::BACKGROUND_GREENHOUSE:
		mLoadedResourceNames.push_back("DelayLoad_GreenHouseGarden");
		mLoadedResourceNames.push_back("DelayLoad_GreenHouseOverlay");
		break;

	case BackgroundType::BACKGROUND_TREEOFWISDOM:
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_TREEOFWISDOM, true);
		break;

	case BackgroundType::BACKGROUND_ZOMBIQUARIUM:
		mLoadedResourceNames.push_back("DelayLoad_Zombiquarium");
		mLoadedResourceNames.push_back("DelayLoad_GreenHouseOverlay");
		break;

	case BackgroundType::BACKGROUND_MUSHROOM_GARDEN:
		mLoadedResourceNames.push_back("DelayLoad_MushroomGarden");
		break;

	default:
		PVZP_ASSERT(false);
		break;
	}

	if (mBackground != BACKGROUND_4_FOG && (StageHasFog() || mApp->mAugmentTestActive))
		mLoadedResourceNames.push_back("DelayLoad_Background4");
	for (std::string& resource : mLoadedResourceNames)
		PvzpLoadResources(resource.c_str());
}

void Board::PickBackground()
{
	switch (mApp->mGameMode)
	{
	case GameMode::GAMEMODE_ADVENTURE:
		if (mLevel <= 1 * LEVELS_PER_AREA)
		{
			mBackground = BackgroundType::BACKGROUND_1_DAY;
		}
		else if (mLevel <= 2 * LEVELS_PER_AREA)
		{
			mBackground = BackgroundType::BACKGROUND_2_NIGHT;
		}
		else if (mLevel <= 3 * LEVELS_PER_AREA)
		{
			mBackground = BackgroundType::BACKGROUND_3_POOL;
		}
		else if (mApp->IsScaryPotterLevel())
		{
			mBackground = BackgroundType::BACKGROUND_2_NIGHT;
		}
		else if (mLevel <= 4 * LEVELS_PER_AREA)
		{
			mBackground = BackgroundType::BACKGROUND_4_FOG;
		}
		else if (mLevel < FINAL_LEVEL)
		{
			mBackground = BackgroundType::BACKGROUND_5_ROOF;
		}
		else if (mLevel == FINAL_LEVEL)
		{
			mBackground = BackgroundType::BACKGROUND_6_BOSS;
		}
		else
		{
			mBackground = BackgroundType::BACKGROUND_1_DAY;
		}
		break;

	case GameMode::GAMEMODE_SURVIVAL_NORMAL_STAGE_1:
	case GameMode::GAMEMODE_SURVIVAL_HARD_STAGE_1:
	case GameMode::GAMEMODE_SURVIVAL_ENDLESS_STAGE_1:
	case GameMode::GAMEMODE_CHALLENGE_WAR_AND_PEAS:
	case GameMode::GAMEMODE_CHALLENGE_WALLNUT_BOWLING:
	case GameMode::GAMEMODE_CHALLENGE_SLOT_MACHINE:
	case GameMode::GAMEMODE_CHALLENGE_SEEING_STARS:
	case GameMode::GAMEMODE_CHALLENGE_WALLNUT_BOWLING_2:
	case GameMode::GAMEMODE_CHALLENGE_ART_CHALLENGE_WALLNUT:
	case GameMode::GAMEMODE_CHALLENGE_SUNNY_DAY:
	case GameMode::GAMEMODE_CHALLENGE_RESODDED:
	case GameMode::GAMEMODE_CHALLENGE_BIG_TIME:
	case GameMode::GAMEMODE_CHALLENGE_ART_CHALLENGE_SUNFLOWER:
	case GameMode::GAMEMODE_CHALLENGE_ICE:
	case GameMode::GAMEMODE_CHALLENGE_SHOVEL:
	case GameMode::GAMEMODE_CHALLENGE_SQUIRREL:
	case GameMode::GAMEMODE_CHALLENGE_RANDOM_PROJECTILES:
	case GameMode::GAMEMODE_CHALLENGE_GARGANTUAR_LEGION:
	case GameMode::GAMEMODE_CHALLENGE_WATERWAY_TRACKS:
		mBackground = BackgroundType::BACKGROUND_1_DAY;
		break;

	case GameMode::GAMEMODE_SURVIVAL_NORMAL_STAGE_2:
	case GameMode::GAMEMODE_SURVIVAL_HARD_STAGE_2:
	case GameMode::GAMEMODE_SURVIVAL_ENDLESS_STAGE_2:
	case GameMode::GAMEMODE_CHALLENGE_BEGHOULED:
	case GameMode::GAMEMODE_CHALLENGE_BEGHOULED_TWIST:
	case GameMode::GAMEMODE_CHALLENGE_PORTAL_COMBAT:
	case GameMode::GAMEMODE_CHALLENGE_WHACK_A_ZOMBIE:
	case GameMode::GAMEMODE_CHALLENGE_GRAVE_DANGER:
	case GameMode::GAMEMODE_SCARY_POTTER_1:
	case GameMode::GAMEMODE_SCARY_POTTER_2:
	case GameMode::GAMEMODE_SCARY_POTTER_3:
	case GameMode::GAMEMODE_SCARY_POTTER_4:
	case GameMode::GAMEMODE_SCARY_POTTER_5:
	case GameMode::GAMEMODE_SCARY_POTTER_6:
	case GameMode::GAMEMODE_SCARY_POTTER_7:
	case GameMode::GAMEMODE_SCARY_POTTER_8:
	case GameMode::GAMEMODE_SCARY_POTTER_9:
	case GameMode::GAMEMODE_SCARY_POTTER_ENDLESS:
	case GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_1:
	case GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_2:
	case GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_3:
	case GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_4:
	case GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_5:
	case GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_6:
	case GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_7:
	case GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_8:
	case GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_9:
	case GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_ENDLESS:
		mBackground = BackgroundType::BACKGROUND_2_NIGHT;
		break;

	case GameMode::GAMEMODE_SURVIVAL_NORMAL_STAGE_3:
	case GameMode::GAMEMODE_SURVIVAL_HARD_STAGE_3:
	case GameMode::GAMEMODE_SURVIVAL_ENDLESS_STAGE_3:
	case GameMode::GAMEMODE_CHALLENGE_LITTLE_TROUBLE:
	case GameMode::GAMEMODE_CHALLENGE_BOBSLED_BONANZA:
	case GameMode::GAMEMODE_CHALLENGE_SPEED:
	case GameMode::GAMEMODE_CHALLENGE_LAST_STAND:
	case GameMode::GAMEMODE_CHALLENGE_WAR_AND_PEAS_2:
	case GameMode::GAMEMODE_UPSELL:
	case GameMode::GAMEMODE_INTRO:
	case GameMode::GAMEMODE_CHALLENGE_SNOW_SKATING:
	case GameMode::GAMEMODE_CHALLENGE_FULL_POOL_DRIFTWOOD:
		mBackground = BackgroundType::BACKGROUND_3_POOL;
		break;

	case GameMode::GAMEMODE_SURVIVAL_NORMAL_STAGE_4:
	case GameMode::GAMEMODE_SURVIVAL_HARD_STAGE_4:
	case GameMode::GAMEMODE_SURVIVAL_ENDLESS_STAGE_4:
	case GameMode::GAMEMODE_CHALLENGE_RAINING_SEEDS:
	case GameMode::GAMEMODE_CHALLENGE_INVISIGHOUL:
	case GameMode::GAMEMODE_CHALLENGE_AIR_RAID:
	case GameMode::GAMEMODE_CHALLENGE_STORMY_NIGHT:
		mBackground = BackgroundType::BACKGROUND_4_FOG;
		break;

	case GameMode::GAMEMODE_SURVIVAL_NORMAL_STAGE_5:
	case GameMode::GAMEMODE_SURVIVAL_HARD_STAGE_5:
	case GameMode::GAMEMODE_SURVIVAL_ENDLESS_STAGE_5:
	case GameMode::GAMEMODE_CHALLENGE_COLUMN:
	case GameMode::GAMEMODE_CHALLENGE_POGO_PARTY:
	case GameMode::GAMEMODE_CHALLENGE_HIGH_GRAVITY:
	case GameMode::GAMEMODE_CHALLENGE_BUNGEE_BLITZ:
	case GameMode::GAMEMODE_CHALLENGE_NEW_COLUMN:
		mBackground = BackgroundType::BACKGROUND_5_ROOF;
		break;

	case GameMode::GAMEMODE_CHALLENGE_FINAL_BOSS:
		mBackground = BackgroundType::BACKGROUND_6_BOSS;
		break;

	case GameMode::GAMEMODE_CHALLENGE_ZOMBIQUARIUM:
		mBackground = BackgroundType::BACKGROUND_ZOMBIQUARIUM;
		break;

	case GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN:
		mBackground = BackgroundType::BACKGROUND_GREENHOUSE;
		break;

	case GameMode::GAMEMODE_TREE_OF_WISDOM:
		mBackground = BackgroundType::BACKGROUND_TREEOFWISDOM;
		break;

	default:
		PVZP_ASSERT(false);
		break;
	}
	std::uint8_t aWaterways[5][9]{};
	mHasWaterwayMap = mBackground == BACKGROUND_1_DAY && mApp->IsRelayRoomMatch() &&
		ActiveGameConfig::DayWaterways(aWaterways);
	if (HasWaterwayTracks())
	{
		mHasWaterwayMap = true;
		std::memcpy(aWaterways, WaterwayTracks::Map, sizeof(aWaterways));
	}
	mWaterwayTracks = {};
	mWaterwayDragTrack = -1;
	mWaterwayPreviewRow = -1;
	mWaterways = {};
	LoadBackgroundImages();

	if (mBackground == BackgroundType::BACKGROUND_1_DAY || mBackground == BackgroundType::BACKGROUND_GREENHOUSE || mBackground == BackgroundType::BACKGROUND_TREEOFWISDOM)
	{
		mPlantRow[0] = PlantRowType::PLANTROW_NORMAL;
		mPlantRow[1] = PlantRowType::PLANTROW_NORMAL;
		mPlantRow[2] = PlantRowType::PLANTROW_NORMAL;
		mPlantRow[3] = PlantRowType::PLANTROW_NORMAL;
		mPlantRow[4] = PlantRowType::PLANTROW_NORMAL;
		mPlantRow[5] = PlantRowType::PLANTROW_DIRT;

		if (mApp->IsAdventureMode() && mApp->IsFirstTimeAdventureMode())
		{
			if (mLevel == 1)
			{
				mPlantRow[0] = PlantRowType::PLANTROW_DIRT;
				mPlantRow[1] = PlantRowType::PLANTROW_DIRT;
				mPlantRow[3] = PlantRowType::PLANTROW_DIRT;
				mPlantRow[4] = PlantRowType::PLANTROW_DIRT;
			}
			else if (mLevel == 2 || mLevel == 3)
			{
				mPlantRow[0] = PlantRowType::PLANTROW_DIRT;
				mPlantRow[4] = PlantRowType::PLANTROW_DIRT;
			}
		}
		else if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_RESODDED)
		{
			mPlantRow[0] = PlantRowType::PLANTROW_DIRT;
			mPlantRow[4] = PlantRowType::PLANTROW_DIRT;
		}
	}
	else if (mBackground == BackgroundType::BACKGROUND_2_NIGHT)
	{
		mPlantRow[0] = PlantRowType::PLANTROW_NORMAL;
		mPlantRow[1] = PlantRowType::PLANTROW_NORMAL;
		mPlantRow[2] = PlantRowType::PLANTROW_NORMAL;
		mPlantRow[3] = PlantRowType::PLANTROW_NORMAL;
		mPlantRow[4] = PlantRowType::PLANTROW_NORMAL;
		mPlantRow[5] = PlantRowType::PLANTROW_DIRT;
	}
	else if (mBackground == BackgroundType::BACKGROUND_3_POOL || mBackground == BackgroundType::BACKGROUND_ZOMBIQUARIUM || mBackground == BackgroundType::BACKGROUND_4_FOG)
	{
		mPlantRow[0] = PlantRowType::PLANTROW_NORMAL;
		mPlantRow[1] = PlantRowType::PLANTROW_NORMAL;
		mPlantRow[2] = PlantRowType::PLANTROW_POOL;
		mPlantRow[3] = PlantRowType::PLANTROW_POOL;
		mPlantRow[4] = PlantRowType::PLANTROW_NORMAL;
		mPlantRow[5] = PlantRowType::PLANTROW_NORMAL;
	}
	else if (mBackground == BackgroundType::BACKGROUND_5_ROOF || mBackground == BackgroundType::BACKGROUND_6_BOSS)
	{
		mPlantRow[0] = PlantRowType::PLANTROW_NORMAL;
		mPlantRow[1] = PlantRowType::PLANTROW_NORMAL;
		mPlantRow[2] = PlantRowType::PLANTROW_NORMAL;
		mPlantRow[3] = PlantRowType::PLANTROW_NORMAL;
		mPlantRow[4] = PlantRowType::PLANTROW_NORMAL;
		mPlantRow[5] = PlantRowType::PLANTROW_DIRT;
	}
	else
	{
		PVZP_ASSERT(false);
	}

	if (HasFullPool())
		std::fill(std::begin(mPlantRow), std::end(mPlantRow), PLANTROW_POOL);
	if (HasFrozenPool())
		for (int y = 0; y < 6; ++y)
			if (Weather::FrozenRow(HasFullPool(), y)) mPlantRow[y] = PLANTROW_NORMAL;

	for (int x = 0; x < MAX_GRID_SIZE_X; x++)
	{
		for (int y = 0; y < MAX_GRID_SIZE_Y; y++)
		{
			if (mPlantRow[y] == PlantRowType::PLANTROW_DIRT)
			{
				mGridSquareType[x][y] = GridSquareType::GRIDSQUARE_DIRT;
			}
			else if (mPlantRow[y] == PlantRowType::PLANTROW_POOL && x >= 0 && x <= 8)
			{
				mGridSquareType[x][y] = GridSquareType::GRIDSQUARE_POOL;
			}
			else if (mPlantRow[y] == PlantRowType::PLANTROW_HIGH_GROUND && x >= 4 && x <= 8)
			{
				mGridSquareType[x][y] = GridSquareType::GRIDSQUARE_HIGH_GROUND;
			}
		}
	}

	if (mHasWaterwayMap)
	{
		for (int y = 0; y < 5; ++y)
			for (int x = 0; x < 9; ++x)
			{
				const auto aTerrain = aWaterways[y][x] == 0 ? TileTerrain::LAND : TileTerrain::POOL;
				mWaterways.terrain[y][x] = aTerrain;
				const bool aPool = aTerrain == TileTerrain::POOL;
				mWaterways.flow[y][x] = aPool ? static_cast<WaterFlowDir>(aWaterways[y][x]) : WaterFlowDir::END;
				mWaterways.rowHasPool[y] |= aPool;
				mGridSquareType[x][y] = aPool ? GRIDSQUARE_POOL : GRIDSQUARE_GRASS;
			}
	}

	MTRand aLevelRNG(GetLevelRandSeed());
	if (HasFrozenPool())
		for (int x = 0; x < MAX_GRID_SIZE_X; ++x)
			for (int y = 0; y < 6; ++y)
				if (Weather::FrozenRow(HasFullPool(), y)) mGridSquareType[x][y] = GRIDSQUARE_ICE;
	if (StageHasGraveStones())
	{
		if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_GRAVE_DANGER)
		{
			AddGraveStones(6, RandRangeInt(1, 2), aLevelRNG);
			AddGraveStones(7, RandRangeInt(1, 3), aLevelRNG);
			AddGraveStones(8, RandRangeInt(2, 3), aLevelRNG);
		}
		else if (mApp->IsWhackAZombieLevel())
		{
			mChallenge->WhackAZombiePlaceGraves(9);
		}
		else if (mBackground == BackgroundType::BACKGROUND_2_NIGHT)
		{
			if (mApp->IsSurvivalNormal(mApp->mGameMode))
			{
				AddGraveStones(5, 1, aLevelRNG);
				AddGraveStones(6, 1, aLevelRNG);
				AddGraveStones(7, 1, aLevelRNG);
				AddGraveStones(8, 2, aLevelRNG);
			}
			else if (!mApp->IsAdventureMode())
			{
				AddGraveStones(4, 1, aLevelRNG);
				AddGraveStones(5, 1, aLevelRNG);
				AddGraveStones(6, 2, aLevelRNG);
				AddGraveStones(7, 2, aLevelRNG);
				AddGraveStones(8, 3, aLevelRNG);
			}
			else if (mLevel == 11 || mLevel == 12 || mLevel == 13)
			{
				AddGraveStones(6, 1, aLevelRNG);
				AddGraveStones(7, 1, aLevelRNG);
				AddGraveStones(8, 2, aLevelRNG);
			}
			else if (mLevel == 14 || mLevel == 16)
			{
				AddGraveStones(5, 1, aLevelRNG);
				AddGraveStones(6, 1, aLevelRNG);
				AddGraveStones(7, 2, aLevelRNG);
				AddGraveStones(8, 3, aLevelRNG);
			}
			else if (mLevel == 17 || mLevel == 18 || mLevel == 19)
			{
				AddGraveStones(4, 1, aLevelRNG);
				AddGraveStones(5, 2, aLevelRNG);
				AddGraveStones(6, 2, aLevelRNG);
				AddGraveStones(7, 3, aLevelRNG);
				AddGraveStones(8, 3, aLevelRNG);
			}
			else if (mLevel >= 20)
			{
				AddGraveStones(3, 1, aLevelRNG);
				AddGraveStones(4, 2, aLevelRNG);
				AddGraveStones(5, 2, aLevelRNG);
				AddGraveStones(6, 2, aLevelRNG);
				AddGraveStones(7, 3, aLevelRNG);
				AddGraveStones(8, 3, aLevelRNG);
			}
			else
			{
				PVZP_ASSERT(false);
			}
		}
	}
	PickSpecialGraveStone();
}

void Board::InitZombieWavesForLevel(int theForLevel)
{
	if (mApp->IsWhackAZombieLevel() || (mApp->IsWallnutBowlingLevel() && !mApp->IsFirstTimeAdventureMode()))
	{
		mChallenge->InitZombieWaves();
		return;
	}

	for (int aZombieType = ZombieType::ZOMBIE_NORMAL; aZombieType < ZombieType::NUM_ZOMBIE_TYPES; aZombieType++)
	{
		mZombieAllowed[aZombieType] = CanZombieSpawnOnLevel(static_cast<ZombieType>(aZombieType), theForLevel);
	}
}

bool Board::IsZombieWaveDistributionOk()
{
	if (!mApp->IsAdventureMode())
		return true;

	int aZombieTypeCount[ZombieType::NUM_ZOMBIE_TYPES] = { 0 };
	for (int aWave = 0; aWave < mNumWaves; aWave++)
	{
		for (int aIndex = 0; aIndex < MAX_ZOMBIES_IN_WAVE; aIndex++)
		{
			ZombieType aZombieType = mZombiesInWave[aWave][aIndex];
			if (aZombieType == ZombieType::ZOMBIE_INVALID)
			{
				break;
			}

			PVZP_ASSERT(aZombieType >= 0 && aZombieType < ZombieType::NUM_ZOMBIE_TYPES);
			aZombieTypeCount[aZombieType]++;
		}
	}

	for (ZombieType aZombieType = ZombieType::ZOMBIE_NORMAL; aZombieType < ZombieType::NUM_ZOMBIE_TYPES; aZombieType = static_cast<ZombieType>(static_cast<int>(aZombieType) + 1))
	{
		if (aZombieType != ZombieType::ZOMBIE_YETI && CanZombieSpawnOnLevel(aZombieType, mLevel) && aZombieTypeCount[aZombieType] == 0)
		{
			PvzpLogLn("Didn't spawn required zombie {}, level {}", GetZombieDefinition(aZombieType).mZombieName, mLevel);
			return false;
		}
	}
	return true;
}

bool Board::HasEnemyHex(EnemyHex theHex) const
{
	if (theHex == EnemyHex::SteelReinforcement)
	{
		if (mApp->mAugmentTestActive && mApp->mAugmentTest.BuildPersonalCorruption().HasPrismatic(theHex)) return true;
		if (mApp->IsRelayRoomMatch() && mApp->mRelay && mApp->mRelay->GetRoom().SelfPersonalCorruption().HasPrismatic(theHex)) return true;
	}
	if (HasConveyorBeltSeedBank())
		return false;
	if (mApp->mAugmentTestActive)
	{
		const auto idx = static_cast<size_t>(theHex);
		return idx < mApp->mAugmentTest.enemyHexes.size() && mApp->mAugmentTest.enemyHexes[idx];
	}
	return mApp->IsRelayRoomMatch() && mApp->mRelay &&
		std::ranges::find(mApp->mRelay->GetRoom().activeEnemyHexes, theHex) != mApp->mRelay->GetRoom().activeEnemyHexes.end();
}

void Board::ApplyLethalRelayFirstWaveTiming()
{
}

static MapTheme ResolveSandboxMapTheme(const Board& board)
{
	if (!board.mApp)
		return MapTheme::Classic;
	const bool aOverrideStageMap = board.HasWaterwayTracks() || board.HasFullPool() ||
		board.IsBossTestStage() || board.HasColumnMutator();
	MapTheme aTheme = aOverrideStageMap
		? MapTheme::Classic
		: AugmentTestSetup::EffectiveSandboxMapTheme(board.mApp->mAugmentTest.map, board.mApp->mAugmentTest.stage);
	if (board.HasLightningNight() && aTheme == MapTheme::AncientEgypt)
		aTheme = MapTheme::Classic;
	return aTheme;
}

void Board::InitZombieWaves()
{
	memset(mZombieAllowed, false, sizeof(mZombieAllowed));
	mCustomWaveSpawns.clear();
	if (mApp->mAugmentTestActive)
	{
		const bool aTestScoreMode = mApp->mAugmentTest.runMode == AugmentTestRunMode::Score;
		const int aTestScoreStage = std::clamp(mApp->mAugmentTest.scoreStageIndex, 1, ScoreModeRules::kStageCount);
		const bool aTestScoreEndless = aTestScoreMode && aTestScoreStage >= ScoreModeRules::kStageCount;
		if (mApp->mAugmentTest.autoWaves && !IsBossTestStage() && !aTestScoreEndless)
		{
			if (aTestScoreMode)
			{
				const int aMap = AugmentTestSetup::BaseTerrainMap(mApp->mAugmentTest.map);
				const uint64_t aSeed = 9467ULL ^ (static_cast<uint64_t>(aTestScoreStage) * 0x9e3779b97f4a7c15ULL);
				mCustomWaveSpawns = ScoreModeRules::GenerateStageWaves(
					aTestScoreStage - 1, aMap, std::string_view{}, ExtensionPlants::ExplorerAvailable(), aSeed,
					MapThemeManager::ToUint8(ResolveSandboxMapTheme(*this)), ExtensionPlants::TombRaiserAvailable());
				mNumWaves = std::min(static_cast<int>(mCustomWaveSpawns.size()), MAX_ZOMBIE_WAVES);
				for (int w = 0; w < mNumWaves; ++w)
				{
					const auto& aWave = mCustomWaveSpawns[static_cast<size_t>(w)];
					int aOut = 0;
					for (const auto& aSpawn : aWave)
					{
						if (aOut >= MAX_ZOMBIES_IN_WAVE - 1)
							break;
						mZombiesInWave[w][aOut++] = aSpawn.kind;
						mZombieAllowed[aSpawn.kind] = true;
						Zombie::PreloadZombieResources(aSpawn.kind);
					}
					mZombiesInWave[w][aOut] = ZOMBIE_INVALID;
				}
			}
			else
			{
				constexpr ZombieType aPool[] = {ZOMBIE_NORMAL, ZOMBIE_TRAFFIC_CONE, ZOMBIE_PAIL, ZOMBIE_DOOR, ZOMBIE_FOOTBALL, ZOMBIE_GARGANTUAR};
				mNumWaves = 10;
				for (int w = 0; w < mNumWaves; ++w)
				{
					const int aCount = std::min(MAX_ZOMBIES_IN_WAVE - 1, 2 + w);
					const int aMaxTier = std::min<int>(5, 1 + w / 2);
					for (int j = 0; j < aCount; ++j)
					{
						const ZombieType aKind = aPool[Rand(aMaxTier + 1)];
						mZombiesInWave[w][j] = aKind;
						mZombieAllowed[aKind] = true;
						Zombie::PreloadZombieResources(aKind);
					}
					mZombiesInWave[w][aCount] = ZOMBIE_INVALID;
				}
			}
		}
		else
		{
			mNumWaves = 1;
			mZombiesInWave[0][0] = ZOMBIE_INVALID;
		}
	}
	else if (mApp->IsRelayRoomMatch())
	{
		const auto& aRoom = mApp->mRelay->GetRoom();
		if (aRoom.hasStage && !aRoom.stage.waves.empty())
		{
			mNumWaves = std::min(static_cast<int>(aRoom.stage.waves.size()), MAX_ZOMBIE_WAVES);
			for (int i = 0; i < mNumWaves; ++i)
			{
				const auto& aWave = aRoom.stage.waves[static_cast<size_t>(i)];
				int aOut = 0;
				const bool aAddYeti = aRoom.stage.yetiWave == i + 1 && aRoom.stage.yetiSeat == aRoom.self;
				for (const auto& aSpawn : aWave)
				{
					if (aOut >= MAX_ZOMBIES_IN_WAVE - 1 - static_cast<int>(aAddYeti))
						break;
					const ZombieType aZombie = aSpawn.kind;
					mZombiesInWave[i][aOut++] = aZombie;
					mZombieAllowed[aZombie] = true;
					Zombie::PreloadZombieResources(aZombie);
				}
				if (aAddYeti)
				{
					mZombiesInWave[i][aOut++] = ZOMBIE_YETI;
					mZombieAllowed[ZOMBIE_YETI] = true;
					Zombie::PreloadZombieResources(ZOMBIE_YETI);
				}
				mZombiesInWave[i][aOut] = ZOMBIE_INVALID;
			}
		}
		else if (HasColumnMutator())
		{
			mNumWaves = ActiveGameConfig::Int("stage_mutators.column_like_you_see_em.waveCount", 20, 10, 30);
			const int aWarmupWaves = ActiveGameConfig::Int("stage_mutators.column_like_you_see_em.warmupWaves", 3, 0, 10);
			const double aFlagMult = ActiveGameConfig::Number("stage_mutators.column_like_you_see_em.flagBudgetMultiplier", 1.85, 0.5, 10.0);
			const bool aDisallowGiga = ActiveGameConfig::Flag("stage_mutators.column_like_you_see_em.disallowGigaGargantuar", true);
			const int aMaxThreats = ActiveGameConfig::Int("stage_mutators.column_like_you_see_em.maxThreatZombiesPerWave", 2, 0, 50);
			for (int w = 1; w <= mNumWaves; ++w)
			{
				const bool aIsFlag = (w % 10 == 0) || (w == mNumWaves);
				int aBaseCount = w <= aWarmupWaves ? RandRangeInt(6, 12)
					: (!aIsFlag && w < 10) ? RandRangeInt(18, 26)
					: (aIsFlag && w < mNumWaves) ? RandRangeInt(40, 50)
					: !aIsFlag ? RandRangeInt(30, 40)
					: RandRangeInt(50, 62);
				int aCount = aIsFlag ? static_cast<int>(aBaseCount * aFlagMult + 0.5) : aBaseCount;
				aCount = std::min(aCount, MAX_ZOMBIES_IN_WAVE - 1);
				int aOut = 0;
				int aThreatCount = 0;
				for (int j = 0; j < aCount; ++j)
				{
					const int aRoll = Rand(100);
					ZombieType aKind = ZOMBIE_NORMAL;
					if (w <= aWarmupWaves)
						aKind = aRoll < 60 ? ZOMBIE_NORMAL : ZOMBIE_TRAFFIC_CONE;
					else if (!aIsFlag && w < 10)
						aKind = aRoll < 40 ? ZOMBIE_NORMAL : aRoll < 75 ? ZOMBIE_TRAFFIC_CONE : aRoll < 90 ? ZOMBIE_PAIL : (Rand(2) == 0 ? ZOMBIE_LADDER : ZOMBIE_POGO);
					else if (aIsFlag && w < mNumWaves)
						aKind = aRoll < 25 ? ZOMBIE_NORMAL : aRoll < 50 ? ZOMBIE_TRAFFIC_CONE : aRoll < 75 ? ZOMBIE_PAIL : aRoll < 85 ? ZOMBIE_FOOTBALL : aRoll < 92 ? ZOMBIE_LADDER : aRoll < 96 ? ZOMBIE_POGO : aRoll < 98 ? ZOMBIE_JACK_IN_THE_BOX : ZOMBIE_GARGANTUAR;
					else if (!aIsFlag)
						aKind = aRoll < 30 ? ZOMBIE_TRAFFIC_CONE : aRoll < 70 ? ZOMBIE_PAIL : aRoll < 82 ? ZOMBIE_FOOTBALL : aRoll < 90 ? ZOMBIE_LADDER : aRoll < 95 ? ZOMBIE_POGO : aRoll < 98 ? ZOMBIE_JACK_IN_THE_BOX : ZOMBIE_GARGANTUAR;
					else
						aKind = aRoll < 32 ? ZOMBIE_TRAFFIC_CONE : aRoll < 72 ? ZOMBIE_PAIL : aRoll < 82 ? ZOMBIE_FOOTBALL : aRoll < 89 ? ZOMBIE_LADDER : aRoll < 94 ? ZOMBIE_POGO : aRoll < 96 ? ZOMBIE_JACK_IN_THE_BOX : (aDisallowGiga || aRoll < 98) ? ZOMBIE_GARGANTUAR : ZOMBIE_REDEYE_GARGANTUAR;
					if (aKind == ZOMBIE_JACK_IN_THE_BOX || aKind == ZOMBIE_EXPLORER)
					{
						if (aThreatCount >= aMaxThreats)
							aKind = ZOMBIE_PAIL;
						else
							++aThreatCount;
					}
					mZombiesInWave[w - 1][aOut++] = aKind;
					mZombieAllowed[aKind] = true;
					Zombie::PreloadZombieResources(aKind);
				}
				mZombiesInWave[w - 1][aOut] = ZOMBIE_INVALID;
			}
		}
		else
		{
			constexpr ZombieType aFirstLevelWaves[][4] = {
				{ ZOMBIE_NORMAL, ZOMBIE_NORMAL, ZOMBIE_NORMAL, ZOMBIE_INVALID },
			};
			mNumWaves = static_cast<int>(std::size(aFirstLevelWaves));
			for (int i = 0; i < mNumWaves; ++i)
			{
				const auto& aWave = aFirstLevelWaves[i];
				for (size_t j = 0; j < std::size(aWave); ++j)
				{
					const ZombieType aZombie = aWave[j];
					mZombiesInWave[i][j] = aZombie;
					if (aZombie == ZOMBIE_INVALID)
						break;
					mZombieAllowed[aZombie] = true;
				}
			}
		}
	}
	else if (mApp->mRelay)
	{
		constexpr ZombieType zombies[] = {ZOMBIE_NORMAL, ZOMBIE_TRAFFIC_CONE, ZOMBIE_PAIL};
		mNumWaves = static_cast<int>(std::size(zombies));
		for (int i = 0; i < mNumWaves; i++)
		{
			mZombieAllowed[zombies[i]] = true;
			mZombiesInWave[i][0] = zombies[i];
			mZombiesInWave[i][1] = ZOMBIE_INVALID;
			Zombie::PreloadZombieResources(zombies[i]);
		}
	}
	else if (mApp->IsCustomMinigame())
	{
		GenerateCustomMinigameWaves(mApp->mGameMode, mCustomWaveSpawns);
		mNumWaves = std::min(static_cast<int>(mCustomWaveSpawns.size()), MAX_ZOMBIE_WAVES);
		for (int i = 0; i < mNumWaves; ++i)
		{
			const auto& aWave = mCustomWaveSpawns[static_cast<size_t>(i)];
			int aOut = 0;
			for (const auto& aSpawn : aWave)
			{
				if (aOut >= MAX_ZOMBIES_IN_WAVE - 1)
					break;
				mZombiesInWave[i][aOut++] = aSpawn.kind;
				mZombieAllowed[aSpawn.kind] = true;
				Zombie::PreloadZombieResources(aSpawn.kind);
			}
			mZombiesInWave[i][aOut] = ZOMBIE_INVALID;
		}
	}
	else
	{
		if (mApp->IsAdventureMode())
			InitZombieWavesForLevel(mLevel);
		else
			mChallenge->InitZombieWaves();
		PickZombieWaves();
		PVZP_ASSERT(IsZombieWaveDistributionOk());
	}

	mCurrentWave = 0;
	mTotalSpawnedWaves = 0;
	mApp->mSawYeti = false;
	if (mApp->IsRelayRoomMatch())
	{
		mZombieCountDown = RelayFirstWaveTicks(
			ActiveGameConfig::Int("waves.timing.firstTicks", RELAY_ROOM_FIRST_WAVE_COUNTDOWN, 10, 100000),
			std::clamp(mApp->mRelay->GetRoom().self - 1, 0, 3),
			ActiveGameConfig::Int("waves.seatBuffer.firstTickOffsetPerSeat", 200, 0, 100000));
		mLethalRelayFirstWaveAdjusted = false;
		ApplyLethalRelayFirstWaveTiming();
	}
	else if (mApp->IsFirstTimeAdventureMode() && mLevel == 2)
	{
		mZombieCountDown = ZOMBIE_COUNTDOWN * 2;
	}
	else if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_GARGANTUAR_LEGION)
	{
		mZombieCountDown = RandRangeInt(2000, 3000);
	}
	else if (mApp->IsSurvivalMode() && mChallenge->mSurvivalStage > 0)
	{
		mZombieCountDown = ZOMBIE_COUNTDOWN_RANGE;
	}
	else
	{
		mZombieCountDown = ZOMBIE_COUNTDOWN_FIRST_WAVE;
	}

	mZombieHealthWaveStart = 0;
	mLastBungeeWave = 0;
	mProgressMeterWidth = 0;
	mHugeWaveCountDown = 0;
	mLevelAwardSpawned = false;
	mZombieCountDownStart = mZombieCountDown;
	mZombieHealthToNextWave = -1;
}

void Board::FreezeEffectsForCutscene(bool theFreeze)
{
	for (PvzpParticleSystem* aParticle : mApp->mEffectSystem->mParticleHolder->mParticleSystems)
	{
		if (aParticle->mDead)
			continue;
		if (aParticle->mEffectType == ParticleEffect::PARTICLE_GRAVE_BUSTER)
		{
			aParticle->mDontUpdate = theFreeze;
		}
		else if (aParticle->mEffectType == ParticleEffect::PARTICLE_POOL_SPARKLY && mIceTrapCounter == 0)
		{
			aParticle->mDontUpdate = theFreeze;
		}
	}

	for (Reanimation* aReanim : mApp->mEffectSystem->mReanimationHolder->mReanimations)
	{
		if (aReanim->mDead)
			continue;
		if (aReanim->mReanimationType == ReanimationType::REANIM_SLEEPING)
		{
			aReanim->mAnimRate = theFreeze ? 0.0f : RandRangeFloat(6, 8);
		}
	}
}

void Board::InitSurvivalStage()
{
	mTapDance.clear();
	mDoomRadiationFields.clear();
	mPotatoScorchFields.clear();
	mRockChips.fill({});
	mNextRockChip = 0;
	mPeaShockwaves.fill({});
	mNextPeaShockwave = 0;
	mAbsoluteZeroFields.clear();
	mElementMistFields.clear();
	mPlantingStars.clear();
	mBurnAshLayers.clear();
	mCharmArrivalPulses.clear();
	mLightningArcs.clear();
	mThrowLandingVisuals.clear();
	mReactionVfxs.clear();
	RefreshSeedPacketFromCursor();
	mApp->mSoundSystem->GamePause(true);
	FreezeEffectsForCutscene(true);
	mLevelComplete = false;
	InitZombieWaves();
	mApp->mGameScene = GameScenes::SCENE_LEVEL_INTRO;
	mApp->ShowSeedChooserScreen();
	mCutScene->StartLevelIntro();
	mSeedBank->UpdateWidth();

	for (int i = 0; i < SEEDBANK_MAX; i++)
	{
		SeedPacket* aPacket = &mSeedBank->mSeedPackets[i];
		aPacket->mX = GetSeedPacketPositionX(i);
		aPacket->mPacketType = SeedType::SEED_NONE;
		aPacket->mImitaterType = SEED_NONE;
	}

	if (StageHasFog())
	{
		if (Weather::Enabled(*this))
		{
			mFogBlownCountDown = 0;
			mFogOffset = 1065 - LeftFogColumn() * 80;
		}
		else
		{
			mFogBlownCountDown = FOG_BLOW_RETURN_TIME;
		}
	}
	for (int j = 0; j < MAX_GRID_SIZE_Y; j++)
	{
		mWaveRowGotLawnMowered[j] = -100;
	}
}

Rect Board::GetShovelButtonRect() const
{
	const auto layout = CoopHudView::GetLayout(*mApp, mSeedBank->mNumPackets);
	if (IsCoopHost())
		return CoopHudView::ToolRect(layout, 0);
	return SoloShovelRect(*mApp, mSeedBank->mNumPackets);
}

Rect Board::SoloShovelRect(LawnApp& app, int count)
{
	const auto layout = CoopHudView::GetLayout(app, count);
	const int x = app.IsSlotMachineLevel() || app.IsSquirrelLevel() ? 600 : SoloBankExtraWidth(count) + 456;
	const int w = IMAGE_SHOVELBANK ? IMAGE_SHOVELBANK->GetWidth() : 70;
	const int h = IMAGE_SHOVELBANK ? IMAGE_SHOVELBANK->GetHeight() : 72;
	return Rect(x + layout.SoloShift(), 0, w, h);
}

Rect Board::GetSuperGloveButtonRect() const
{
	if (!HasSuperGlove())
		return Rect(0, 0, 0, 0);
	if (IsCoopHost())
		return CoopHudView::GloveRect(CoopHudView::GetLayout(*mApp, mSeedBank->mNumPackets));
	return SoloGloveRect(GetShovelButtonRect());
}

Rect Board::SoloGloveRect(const Rect& shovel)
{
	return Rect(shovel.mX + shovel.mWidth, shovel.mY, shovel.mWidth, shovel.mHeight);
}

void Board::GetZenButtonRect(GameObjectType theObjectType, Rect& theRect)
{
	// theRect must be pre-initialized with the shovel button rect; this function only adjusts its X

	theRect.mX = 30;
	if (mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM)
	{
		return;
	}

	bool usable = true;
	for (int anObject = GameObjectType::OBJECT_TYPE_WATERING_CAN; anObject <= GameObjectType::OBJECT_TYPE_WHEELBARROW; anObject++)
	{
		if (!CanUseGameObject((GameObjectType)anObject))
		{
			usable = false;
			break;
		}
	}
	if (usable)
	{
		theRect.mX = 0;
	}

	int aShovelWidth = Sexy::IMAGE_SHOVELBANK->GetWidth();
	for (int anObject = GameObjectType::OBJECT_TYPE_WATERING_CAN; anObject < theObjectType; anObject++)
	{
		if (CanUseGameObject((GameObjectType)anObject))
		{
			theRect.mX += aShovelWidth;
		}
	}
	//return theRect;
}

static std::optional<int> SpecialStageOpeningSun(const Board& board)
{
	if (board.HasGiantTossArenaMutator())
		return ActiveGameConfig::Int("stage_mutators.giant_toss_arena.startingSun", 1000, 0, 1000);
	return std::nullopt;
}

static int ColumnOpeningSunBonus(const Board& board)
{
	return board.HasColumnMutator()
		? ActiveGameConfig::Int("stage_mutators.column_like_you_see_em.startingSunBonus", 800, 0, 5000)
		: 0;
}

void Board::InitLevel()
{
	gTestBossEffectiveDamage.erase(this);
	ClearGoldSunRescueSparkles(this);
	Weather::Reset(*this);
	MeteorShowerSideTable::ClearBoard(this);
	ZombieCcImmunitySideTable::ClearBoard(this);
	TombRaiserSideTable::ClearBoard(this);
	mStagePlantedCounts.clear();
	mStagePlantSequence = 0;
	mFlowerDiscountReady[0] = mFlowerDiscountReady[1] = false;
	mSuperGloveCooldown = 0;
	if (!mApp->UsesRelayCombatRules())
	{
		mTestBoss = {};
		ActiveGameConfig::Reset();
	}
	mScoreWeatherPending = false;
	mScoreFogEntryLeft = 0;
	mSnowAge = mSnowTicksLeft = mSnowFadeTicks = mSnowSlideTicks = mSnowSlideColumns = 0;
	mSnowSequence = 0;
	mSnowCycleEnded = true;
	mSnowCountdown = 7000;
	mPlantElements.clear();
	mSnowPlantOwners.clear();
	mSnowOutgoing.clear();
	mSnowDelivered.fill(0);
	mSnowReservationTicks = 0;
	mNextSnowDiagnostic = 0;
	mSnowAwaitingColumns = 0;
	mSnowUpstreamSeat = 0;
	mSnowSlidingPlants.clear();
	mSnowSlidingZombies.clear();
	mDriftwood.clear();
	mDriftSplinters.clear();
	mDriftwoodCountdown = 0;
	mAcidRainUntilStart = 0;
	mAcidRainTicksLeft = 0;
	mAcidRainPlants.clear();
	mAcidRainZombies.clear();
	mGoldenSunflowerId = PlantID::PLANTID_NULL;
	mGoldenFlowerPotId = PlantID::PLANTID_NULL;
	mPortalMowerRows.clear();
	mChosenPlant = SEED_NONE;
	mChosenSeedSlot = -1;
	mTapDance.clear();
	mDoomRadiationFields.clear();
	mPotatoScorchFields.clear();
	mAbsoluteZeroFields.clear();
	mElementMistFields.clear();
	mPlantingStars.clear();
	mBurnAshLayers.clear();
	mCharmArrivalPulses.clear();
	mLightningArcs.clear();
	mThrowLandingVisuals.clear();
	mReactionVfxs.clear();
	mRockChips.fill({});
	mNextRockChip = 0;
	mPeaShockwaves.fill({});
	mNextPeaShockwave = 0;
	mMainCounter = 0;
	mNextWaveCooldown = 0;
	mBoardUpdateCounter = 0;
	mCoopHotspotHistory.Clear();
	mEnableGraveStones = false;
	mSodPosition = 0;
	mPrevBoardResult = mApp->mBoardResult;

	GameMode aGameMode = mApp->mGameMode;
	EgyptSandstormSystem::Reset(*this);
	EgyptGravestoneSystem::Reset(*this);
	if (aGameMode != GameMode::GAMEMODE_TREE_OF_WISDOM && aGameMode != GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
	{
		mApp->mMusic->StopAllMusic();
	}
	if (mApp->mAugmentTestActive)
	{
		constexpr int aTestLevels[] = {7, 11, 21, 31, 41};
		const int aBaseMap = AugmentTestSetup::BaseTerrainMap(mApp->mAugmentTest.map);
		if (HasWaterwayTracks())
			mLevel = aTestLevels[0];
		else
			mLevel = HasFullPool() ? 21 : (IsBossTestStage() || HasColumnMutator()) ? 41 : aTestLevels[aBaseMap];
		MapThemeManager::SetActiveTheme(ResolveSandboxMapTheme(*this));
	}
	else if (mApp->IsRelayRoomMatch() && mApp->mRelay->GetRoom().hasStage)
	{
		const auto& aStage = mApp->mRelay->GetRoom().stage;
		if (HasColumnMutator())
		{
			mLevel = 41;
		}
		else
		{
			switch (aStage.map)
			{
			case RelayClient::StageMap::Day: mLevel = 7; break;
			case RelayClient::StageMap::Night: mLevel = 11; break;
			case RelayClient::StageMap::Pool: mLevel = 21; break;
			case RelayClient::StageMap::Fog: mLevel = 31; break;
			case RelayClient::StageMap::Roof: mLevel = 41; break;
			default: mLevel = 7; break;
			}
		}
		MapThemeManager::SetActiveTheme(HasColumnMutator()
			? MapTheme::Classic
			: MapThemeManager::FromUint8(aStage.mapTheme));
	}
	else
	{
		MapThemeManager::Reset();
		mLevel = mApp->mRelay ? 7 : (mApp->IsAdventureMode() ? mApp->mPlayerInfo->mLevel : 0);
	}
	InitStageModifiers();
	PickBackground();
	if (IsBossTestStage())
		InitTestZomboss();
	else
		mTestBoss = {};
	if (HasFullPool())
	{
		const auto support = HasFrozenPool() ? SEED_FLOWERPOT : SEED_LILYPAD;
		Plant::PreloadPlantResources(support);
		constexpr std::array<int, 6> aRows{0, 2, 4, 1, 3, 5};
		const int aPads = ActiveGameConfig::Int("stage_mutators.full_pool.startingLilypads", 15, 0, 18);
		for (int i = 0; i < aPads; ++i)
			NewPlant(i / 6, aRows[i % 6], support, SEED_NONE);
	}
	if ((mApp->UsesRelayCombatRules() || HasColumnMutator()) && StageHasRoof())
	{
		for (int aCol = 0; aCol <= 2; ++aCol)
			for (int aRow = 0; aRow < 5; ++aRow)
				if (!GetFlowerPotAt(aCol, aRow))
					NewPlant(aCol, aRow, SeedType::SEED_FLOWERPOT, SeedType::SEED_NONE);
	}
	mRelayLightningSeq = 0;
	mRelayLightningFlashTicks = 0;
	mLocalLightningFlashTicks = 0;
	mLocalLightningFlashDuration = 0;
	mTestLightningCountdown = HasLightningNight() && mApp->mAugmentTestActive ? RandRangeInt(800, 1200) : 0;
	InitZombieWaves();
	if (aGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED || aGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED_TWIST ||
		mApp->IsScaryPotterLevel() || mApp->IsWhackAZombieLevel())
	{
		mSunMoney = 0;
	}
	else if (aGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND)
	{
		mSunMoney = 5000;
	}
	else if (aGameMode == GameMode::GAMEMODE_CHALLENGE_NEW_COLUMN)
	{
		mSunMoney = ActiveGameConfig::Int("openingSun.base", 50, 0, 1000) + ColumnOpeningSunBonus(*this);
	}
	else if (aGameMode == GameMode::GAMEMODE_CHALLENGE_GARGANTUAR_LEGION)
	{
		mSunMoney = SpecialStageOpeningSun(*this).value_or(50);
	}
	else if (mApp->IsIZombieLevel())
	{
		mSunMoney = 150;
	}
	else if (mApp->IsFirstTimeAdventureMode() && mLevel == 1)
	{
		mSunMoney = 150;
	}
	else
	{
		mSunMoney = 50;
	}

	memset(mRowPickingArray, 0, sizeof(mRowPickingArray));
	for (int aRow = 0; aRow < MAX_GRID_SIZE_Y; aRow++)
	{
		mWaveRowGotLawnMowered[aRow] = -100;
		mIceMinX[aRow] = BOARD_ICE_START;
		mIceTimer[aRow] = 0;
		mMeltedIceColumns[aRow] = 0;
		mIceParticleID[aRow] = ParticleSystemID::PARTICLESYSTEMID_NULL;
		mRowPickingArray[aRow].mItem = aRow;
	}
	mNumSunsFallen = 0;
	if (!StageIsNight() || mApp->UsesRelayCombatRules())
	{
		mSunCountDown = RandRangeInt(425, 700) * (StageIsNight() ? 2 : 1);
	}
	memset(mHelpDisplayed, 0, sizeof(mHelpDisplayed));
	mRelayStageSeedSlots = 0;
	if (mApp->IsRelayRoomMatch() && mApp->mRelay && mApp->mRelay->GetRoom().hasProgress)
		mRelayStageSeedSlots = std::min(SEEDBANK_BASE_MAX, RoomInitialSeedSlots + mApp->mRelay->GetRoom().level - 1);
	mBonusSlotIndex = -1;
	ActivateBottomlessPocket();
	mSeedBank->mNumPackets = GetNumSeedsInBank();
	mSeedBank->UpdateWidth();
	for (int i = 0; i < SEEDBANK_MAX; i++)
	{
		SeedPacket* aPacket = &mSeedBank->mSeedPackets[i];
		aPacket->mIndex = i;
		aPacket->mX = GetSeedPacketPositionX(i);
		aPacket->mY = 8;
		aPacket->mPacketType = SeedType::SEED_NONE;
		aPacket->mImitaterType = SEED_NONE;
	}
	if (mApp->mRelay && !mApp->IsRelayRoomMatch())
	{
		constexpr SeedType seeds[] = {SEED_PEASHOOTER, SEED_SUNFLOWER, SEED_WALLNUT, SEED_SNOWPEA};
		mSeedBank->mNumPackets = static_cast<int>(std::size(seeds));
		mSeedBank->UpdateWidth();
		for (int i = 0; i < mSeedBank->mNumPackets; i++)
		{
			mSeedBank->mSeedPackets[i].SetPacketType(seeds[i]);
			Plant::PreloadPlantResources(seeds[i]);
		}
	}
	else if (mApp->IsSlotMachineLevel())
	{
		PVZP_ASSERT(mSeedBank->mNumPackets == 3);
		mSeedBank->mSeedPackets[0].SetPacketType(SeedType::SEED_SUNFLOWER);
		mSeedBank->mSeedPackets[1].SetPacketType(SeedType::SEED_PEASHOOTER);
		mSeedBank->mSeedPackets[2].SetPacketType(SeedType::SEED_SNOWPEA);
	}
	else if (aGameMode == GameMode::GAMEMODE_CHALLENGE_ICE)
	{
		PVZP_ASSERT(mSeedBank->mNumPackets == 6);
		mSeedBank->mSeedPackets[0].SetPacketType(SeedType::SEED_PEASHOOTER);
		mSeedBank->mSeedPackets[1].SetPacketType(SeedType::SEED_CHERRYBOMB);
		mSeedBank->mSeedPackets[2].SetPacketType(SeedType::SEED_WALLNUT);
		mSeedBank->mSeedPackets[3].SetPacketType(SeedType::SEED_REPEATER);
		mSeedBank->mSeedPackets[4].SetPacketType(SeedType::SEED_SNOWPEA);
		mSeedBank->mSeedPackets[5].SetPacketType(SeedType::SEED_CHOMPER);
	}
	else if (aGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_1)
	{
		PVZP_ASSERT(mSeedBank->mNumPackets == 3);
		mSeedBank->mSeedPackets[0].SetPacketType(SeedType::SEED_ZOMBIE_NORMAL);
		mSeedBank->mSeedPackets[1].SetPacketType(SeedType::SEED_ZOMBIE_PAIL);
		mSeedBank->mSeedPackets[2].SetPacketType(SeedType::SEED_ZOMBIE_FOOTBALL);
	}
	else if (aGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_2)
	{
		PVZP_ASSERT(mSeedBank->mNumPackets == 3);
		mSeedBank->mSeedPackets[0].SetPacketType(SeedType::SEED_ZOMBIE_NORMAL);
		mSeedBank->mSeedPackets[1].SetPacketType(SeedType::SEED_ZOMBIE_SCREEN_DOOR);
		mSeedBank->mSeedPackets[2].SetPacketType(SeedType::SEED_ZOMBIE_PAIL);
	}
	else if (aGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_3)
	{
		PVZP_ASSERT(mSeedBank->mNumPackets == 3);
		mSeedBank->mSeedPackets[0].SetPacketType(SeedType::SEED_ZOMBIE_NORMAL);
		mSeedBank->mSeedPackets[1].SetPacketType(SeedType::SEED_ZOMBIE_PAIL);
		mSeedBank->mSeedPackets[2].SetPacketType(SeedType::SEED_ZOMBIE_DIGGER);
	}
	else if (aGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_4)
	{
		PVZP_ASSERT(mSeedBank->mNumPackets == 3);
		mSeedBank->mSeedPackets[0].SetPacketType(SeedType::SEED_ZOMBIE_NORMAL);
		mSeedBank->mSeedPackets[1].SetPacketType(SeedType::SEED_ZOMBIE_PAIL);
		mSeedBank->mSeedPackets[2].SetPacketType(SeedType::SEED_ZOMBIE_LADDER);
	}
	else if (aGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_5)
	{
		PVZP_ASSERT(mSeedBank->mNumPackets == 4);
		mSeedBank->mSeedPackets[0].SetPacketType(SeedType::SEED_ZOMBIE_NORMAL);
		mSeedBank->mSeedPackets[1].SetPacketType(SeedType::SEED_ZOMBIE_PAIL);
		mSeedBank->mSeedPackets[2].SetPacketType(SeedType::SEED_ZOMBIE_BUNGEE);
		mSeedBank->mSeedPackets[3].SetPacketType(SeedType::SEED_ZOMBIE_BALLOON);
	}
	else if (aGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_6)
	{
		PVZP_ASSERT(mSeedBank->mNumPackets == 4);
		mSeedBank->mSeedPackets[0].SetPacketType(SeedType::SEED_ZOMBIE_NORMAL);
		mSeedBank->mSeedPackets[1].SetPacketType(SeedType::SEED_ZOMBIE_POLEVAULTER);
		mSeedBank->mSeedPackets[2].SetPacketType(SeedType::SEED_ZOMBIE_PAIL);
		mSeedBank->mSeedPackets[3].SetPacketType(SeedType::SEED_ZOMBIE_GARGANTUAR);
	}
	else if (aGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_7)
	{
		PVZP_ASSERT(mSeedBank->mNumPackets == 4);
		mSeedBank->mSeedPackets[0].SetPacketType(SeedType::SEED_ZOMBIE_NORMAL);
		mSeedBank->mSeedPackets[1].SetPacketType(SeedType::SEED_ZOMBIE_POLEVAULTER);
		mSeedBank->mSeedPackets[2].SetPacketType(SeedType::SEED_ZOMBIE_PAIL);
		mSeedBank->mSeedPackets[3].SetPacketType(SeedType::SEED_ZOMBIE_DANCER);
	}
	else if (aGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_8)
	{
		PVZP_ASSERT(mSeedBank->mNumPackets == 6);
		mSeedBank->mSeedPackets[0].SetPacketType(SeedType::SEED_ZOMBIE_IMP);
		mSeedBank->mSeedPackets[1].SetPacketType(SeedType::SEED_ZOMBIE_TRAFFIC_CONE);
		mSeedBank->mSeedPackets[2].SetPacketType(SeedType::SEED_ZOMBIE_PAIL);
		mSeedBank->mSeedPackets[3].SetPacketType(SeedType::SEED_ZOMBIE_BUNGEE);
		mSeedBank->mSeedPackets[4].SetPacketType(SeedType::SEED_ZOMBIE_DIGGER);
		mSeedBank->mSeedPackets[5].SetPacketType(SeedType::SEED_ZOMBIE_LADDER);
	}
	else if (aGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_9)
	{
		PVZP_ASSERT(mSeedBank->mNumPackets == 8);
		mSeedBank->mSeedPackets[0].SetPacketType(SeedType::SEED_ZOMBIE_IMP);
		mSeedBank->mSeedPackets[1].SetPacketType(SeedType::SEED_ZOMBIE_TRAFFIC_CONE);
		mSeedBank->mSeedPackets[2].SetPacketType(SeedType::SEED_ZOMBIE_POLEVAULTER);
		mSeedBank->mSeedPackets[3].SetPacketType(SeedType::SEED_ZOMBIE_PAIL);
		mSeedBank->mSeedPackets[4].SetPacketType(SeedType::SEED_ZOMBIE_BUNGEE);
		mSeedBank->mSeedPackets[5].SetPacketType(SeedType::SEED_ZOMBIE_DIGGER);
		mSeedBank->mSeedPackets[6].SetPacketType(SeedType::SEED_ZOMBIE_LADDER);
		mSeedBank->mSeedPackets[7].SetPacketType(SeedType::SEED_ZOMBIE_FOOTBALL);
	}
	else if (aGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_ENDLESS)
	{
		PVZP_ASSERT(mSeedBank->mNumPackets == 9);
		mSeedBank->mSeedPackets[0].SetPacketType(SeedType::SEED_ZOMBIE_IMP);
		mSeedBank->mSeedPackets[1].SetPacketType(SeedType::SEED_ZOMBIE_TRAFFIC_CONE);
		mSeedBank->mSeedPackets[2].SetPacketType(SeedType::SEED_ZOMBIE_POLEVAULTER);
		mSeedBank->mSeedPackets[3].SetPacketType(SeedType::SEED_ZOMBIE_PAIL);
		mSeedBank->mSeedPackets[4].SetPacketType(SeedType::SEED_ZOMBIE_BUNGEE);
		mSeedBank->mSeedPackets[5].SetPacketType(SeedType::SEED_ZOMBIE_DIGGER);
		mSeedBank->mSeedPackets[6].SetPacketType(SeedType::SEED_ZOMBIE_LADDER);
		mSeedBank->mSeedPackets[7].SetPacketType(SeedType::SEED_ZOMBIE_FOOTBALL);
		mSeedBank->mSeedPackets[8].SetPacketType(SeedType::SEED_ZOMBIE_DANCER);
	}
	else if (mApp->IsScaryPotterLevel())
	{
		PVZP_ASSERT(mSeedBank->mNumPackets == 1);
		mSeedBank->mSeedPackets[0].SetPacketType(SeedType::SEED_CHERRYBOMB);
	}
	else if (mApp->IsWhackAZombieLevel())
	{
		PVZP_ASSERT(mSeedBank->mNumPackets == 3);
		mSeedBank->mSeedPackets[0].SetPacketType(SeedType::SEED_POTATOMINE);
		mSeedBank->mSeedPackets[1].SetPacketType(SeedType::SEED_GRAVEBUSTER);
		mSeedBank->mSeedPackets[2].SetPacketType(mApp->IsAdventureMode() ? SeedType::SEED_CHERRYBOMB : SeedType::SEED_ICESHROOM);
	}
	else if (aGameMode == GameMode::GAMEMODE_CHALLENGE_ZOMBIQUARIUM) {
		mSeedBank->mSeedPackets[0].SetPacketType(SeedType::SEED_ZOMBIQUARIUM_SNORKLE);
		mSeedBank->mSeedPackets[1].SetPacketType(SeedType::SEED_ZOMBIQUARIUM_TROPHY);
	}
	else if (!ChooseSeedsOnCurrentLevel() && !HasConveyorBeltSeedBank())
	{
		mSeedBank->mNumPackets = GetNumSeedsInBank();
		// fill the seed bank with all seed types in order
		for (int i = 0; i < mSeedBank->mNumPackets; i++)
		{
			mSeedBank->mSeedPackets[i].SetPacketType((SeedType)i);
		}
	}
	MarkAllDirty();

	mPaused = false;
	mOutOfMoneyCounter = 0;
	if (StageHasFog())
	{
		mFogBlownCountDown = Weather::Enabled(*this) ? 0 : 200;
		mFogOffset = 1065 - LeftFogColumn() * 80;
	}
	mChallenge->InitLevel();
}

Reanimation* Board::CreateRakeReanim(float theRakeX, float theRakeY, int theRenderOrder)
{
	Reanimation* aReanim = mApp->AddReanimation(theRakeX + 20, theRakeY, theRenderOrder, REANIM_RAKE);
	if (!aReanim)
		return nullptr;
	aReanim->mAnimRate = 0;
	aReanim->mLoopType = ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD;
	aReanim->mIsAttachment = true;
	return aReanim;
}

void Board::PlaceRake()
{
	if (!mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_RAKE])
		return;

	int aGridX = 7;
	if (mApp->IsScaryPotterLevel())
	{
		for (GridItem* aGridItem : mGridItems)
		{
			if (aGridItem->mDead)
				continue;
			if (aGridItem->mGridItemType == GridItemType::GRIDITEM_SCARY_POT && aGridItem->mGridX <= aGridX && aGridItem->mGridX > 0)
			{
				aGridX = aGridItem->mGridX - 1;
			}
		}
	}
	else
	{
		if (!StageHasZombieWalkInFromRight() || mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED ||
			mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED_TWIST || mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BOBSLED_BONANZA)
			return;
	}

	int aPickCount = 0;
	PvzpWeightedArray aPickArray[MAX_GRID_SIZE_Y];
	for (int aRow = 0; aRow < MAX_GRID_SIZE_Y; aRow++)
	{
		if (aRow != 5 && mPlantRow[aRow] == PlantRowType::PLANTROW_NORMAL)
		{
			aPickArray[aPickCount].mWeight = 1;
			aPickArray[aPickCount].mItem = aRow;
			aPickCount++;
		}
	}
	if (aPickCount == 0)
		return;

	int aGridY = PvzpPickFromWeightedArray(aPickArray, aPickCount);
	GridItem* aRake = mGridItems.TryAlloc();
	if (!aRake)
		return;
	aRake->mGridItemType = GridItemType::GRIDITEM_RAKE;
	aRake->mGridX = aGridX;
	aRake->mGridY = aGridY;
	aRake->mPosX = GridToPixelX(aGridX, aGridY);
	aRake->mPosY = GridToPixelY(aGridX, aGridY);
	aRake->mRenderOrder = MakeRenderOrder(RenderLayer::RENDER_LAYER_GRAVE_STONE, aGridY, 9);
	auto* reanim = CreateRakeReanim(aRake->mPosX, aRake->mPosY, 0);
	if (!reanim)
	{
		mGridItems.DataArrayFree(aRake);
		return;
	}
	aRake->mGridItemReanimID = mApp->ReanimationGetID(reanim);
	mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_RAKE]--;
	aRake->mGridItemState = GridItemState::GRIDITEM_STATE_RAKE_ATTRACTING;
}

void Board::InitLawnMowers(unsigned theUsedRows)
{
	GameMode aGameMode = mApp->mGameMode;
	// levels that never have lawn mowers
	if (aGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED || aGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED_TWIST ||
		aGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN || aGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM ||
		aGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND || aGameMode == GameMode::GAMEMODE_CHALLENGE_ZOMBIQUARIUM ||
		mApp->IsSquirrelLevel() || mApp->IsIZombieLevel() ||
		(StageHasRoof() && !mApp->UsesRelayCombatRules() && !mApp->IsCustomMinigame() && !mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_ROOF_CLEANER]))
		return;

	for (int aRow = 0; aRow < (mHasWaterwayMap ? 5 : MAX_GRID_SIZE_Y); aRow++)
	{
		if (mApp->IsRelayRoomMatch())
		{
			const int aSlot = RelayClient::RowToMowerSlot(aRow, StageHas6Rows());
			if (aSlot >= 0 && (theUsedRows & (1U << aSlot)))
				continue;
		}
		else if (theUsedRows & (1U << aRow))
			continue;
		if ((aGameMode == GameMode::GAMEMODE_CHALLENGE_RESODDED && aRow <= 4) ||
			(mApp->IsAdventureMode() && mLevel == 35) ||   // no row check here, so adventure 4-5 gets mowers on all 6 rows
			(!mApp->IsScaryPotterLevel() && mPlantRow[aRow] != PlantRowType::PLANTROW_DIRT))  // Scary Potter levels only have dirt rows, so they get no mowers
		{
			LawnMower* aLawnMower = mLawnMowers.DataArrayAlloc();
			aLawnMower->LawnMowerInitialize(aRow);
			// Relay and augment tests skip the mower roll-in cutscene.
			aLawnMower->mVisible = mApp->mRelay || mApp->mAugmentTestActive;
			if (aLawnMower->mVisible)
			{
				aLawnMower->mPosX = -21.0f;
				aLawnMower->mPosY = GetPosYBasedOnRow(aLawnMower->mPosX + 40.0f, aRow) + 23.0f;
			}
		}
	}
}

bool Board::ChooseSeedsOnCurrentLevel()
{
	if (mApp->IsChallengeWithoutSeedBank() || HasConveyorBeltSeedBank())
		return false;

	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ICE ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED_TWIST ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZOMBIQUARIUM)
		return false;

	if (mApp->IsIZombieLevel() || mApp->IsSlotMachineLevel())
		return false;

	return mApp->UsesRelayCombatRules() || !mApp->IsFirstTimeAdventureMode() || mLevel > 7;
}

static constexpr int MAX_SUN_MONEY = 9990;

int Board::RelaySupplyTicks() const
{
	const uint32_t elapsed = mMainCounter - mRelaySupplyTick;
	return mRelaySupplySun > 0 && elapsed < 100 ? 100 - static_cast<int>(elapsed) : 0;
}

void Board::ApplyRelayOpeningResources()
{
	const auto stageSun = SpecialStageOpeningSun(*this);
	const int columnBonus = ColumnOpeningSunBonus(*this);
	const int configuredBase = stageSun.value_or(ActiveGameConfig::Int("openingSun.base", 50, 0, 1000) + columnBonus);
	const int base = (mApp->mAugmentTestActive || mApp->IsLanAugmentTest()) ? mApp->mAugmentTest.sun :
		(mApp->mRelay ? mApp->mRelay->GetRoom().openingSun.value_or(configuredBase) : configuredBase);
	const bool aScoreMode = mApp->mRelay && mApp->mRelay->GetRoom().gameMode == RelayClient::GameMode::Score;
	const int aScoreSun = (aScoreMode && mApp->mRelay->GetRoom().hasStageSun)
		? mApp->mRelay->GetRoom().stageSunBalance : base;
	const int aOpeningSunPenalty = mApp->mRelay ? mApp->mRelay->GetRoom().SelfOpeningSunPenalty()
		: (mApp->mAugmentTestActive ? mApp->mAugmentTest.OpeningSunPenalty() : 0);
	const int aMinOpeningSun = ActiveGameConfig::Int("hex_corruption.affixes.corrupt_opening_sun.minOpeningSun", 50, 50, 1000);
	const int aRawSun = aScoreMode ? aScoreSun : (base + mApp->GetRelayPerks().ReserveOpeningSun());
	const int aEffectiveSun = (!aScoreMode && aOpeningSunPenalty > 0)
		? std::max(aMinOpeningSun, aRawSun - aOpeningSunPenalty)
		: aRawSun;
	mSunMoney = std::min(MAX_SUN_MONEY, aEffectiveSun);
	if (IsCoopHost())
	{
		const int coopBase = stageSun ? *stageSun / 2
			: (columnBonus > 0 ? configuredBase / 2 : configuredBase);
		const auto opening = mApp->mRelay->GetRoom().coopOpeningSun.value_or(RelayCoop::OpeningSun{coopBase, 0});
		const int supply = mApp->GetRelayPerks().ReserveOpeningSun();
		const int sharedSupply = supply > 0 ? RelayCoop::PickupSunPerPlayer(supply) : 0;
		const int aCoopRaw = opening.baseSun + RelayCoop::OpeningBonusPerPlayer(opening.seatBonusSun) + sharedSupply;
		const int aCoopEffective = aOpeningSunPenalty > 0
			? std::max(aMinOpeningSun, aCoopRaw - aOpeningSunPenalty)
			: aCoopRaw;
		mCoopSun[0] = mCoopSun[1] = std::min(MAX_SUN_MONEY, aCoopEffective);
		mSunMoney = mCoopSun[0];
	}
	mRelaySupplySun = 0;
	mRelaySupplyTick = 0;
	mSunCountDown = mApp->GetRelayPerks().Interval(mSunCountDown, RelayPerkEffect::FallingSunRate);
}

bool Board::IsCoopHost() const
{
	return mApp->IsRelayRoomMatch() && mApp->mRelay && mApp->mRelay->GetRoom().coopRole == RelayCoop::Role::P1;
}

void Board::CreditMoneyPickup(int amount)
{
	if (amount <= 0)
		return;
	// Score-mode Hoarding: every money pickup (manual, auto collect, magnet) earns the
	// configured bonus. Hundredths carry over so single silver coins still pay out.
	if (IsRelayScoreMode() && mApp->GetRelayPerks().HasEffect(RelayPerkEffect::Hoarding, SEED_NONE))
	{
		const auto aBonus = RelayCoinRules::ApplyPercentBonus(amount, ScoreModeRules::HoardingCoinBonusPercent(),
			mScoreHoardingCoinRemainder);
		amount = aBonus.amount;
		mScoreHoardingCoinRemainder = aBonus.remainder;
	}
	mApp->CreditCoins(amount);
	if (IsCoopHost() && !CoopPartnerTakeover())
		mApp->mRelay->RecordCoopPartnerCoins(amount);
}

bool Board::IsAugmentTestLootBlocked() const
{
	return mApp->IsAugmentTestLootBlocked();
}

namespace
{
struct ClearCoinBagConfig
{
	bool enabled = true;
	int baseCoins = 1000;
	int hexRewardBaseCoins = 500;
	int perPlayerBonusPercent = 25;
	int autoCollectDelayMs = 1500;
	int visualFanOutGoldCount = 5;
};

ClearCoinBagConfig ReadClearCoinBagConfig()
{
	ClearCoinBagConfig c;
	c.enabled = ActiveGameConfig::Flag("stage_mutators.clearCoinBag.enabled", c.enabled);
	c.baseCoins = ActiveGameConfig::Int("stage_mutators.clearCoinBag.baseCoins", c.baseCoins, 0, 100000);
	c.hexRewardBaseCoins = ActiveGameConfig::Int("stage_mutators.clearCoinBag.hexRewardBaseCoins", c.hexRewardBaseCoins, 0, 100000);
	c.perPlayerBonusPercent = ActiveGameConfig::Int("stage_mutators.clearCoinBag.perPlayerBonusPercent", c.perPlayerBonusPercent, 0, 1000);
	c.autoCollectDelayMs = ActiveGameConfig::Int("stage_mutators.clearCoinBag.autoCollectDelayMs", c.autoCollectDelayMs, 0, 4500);
	c.visualFanOutGoldCount = ActiveGameConfig::Int("stage_mutators.clearCoinBag.visualFanOutGoldCount", c.visualFanOutGoldCount, 0, 10);
	return c;
}
}

bool Board::ShouldSpawnRelayVariantMoneyBag() const
{
	// Race only, keyed on the stage's own mutator: score mode, boss hijacks and test rooms are excluded.
	if (!mApp->IsRelayRoomMatch() || !mApp->mRelay || mApp->mAugmentTestActive || IsAugmentTestLootBlocked() ||
		IsRelayScoreMode() || IsRelayZombossStage())
		return false;
	const auto& room = mApp->mRelay->GetRoom();
	if (!room.hasStage || !room.stage.activeMutatorId || room.stage.activeMutatorId->empty() ||
		room.coopRole == RelayCoop::Role::P2 || room.self <= 0 ||
		std::ranges::find(room.members, room.self, &RelayClient::RoomMember::seat) == room.members.end())
		return false;
	return ReadClearCoinBagConfig().enabled;
}

int Board::RelayVariantActiveCombatPlayers() const
{
	int aCount = 0;
	if (mApp->mRelay)
	{
		// Online seated players plus their online 2P partners; observers live outside members.
		for (const auto& aMember : mApp->mRelay->GetRoom().members)
		{
			if (aMember.online)
				++aCount;
			if (aMember.coopPartner && aMember.coopPartner->online)
				++aCount;
		}
	}
	return std::max(1, aCount);
}

int Board::RelayVariantBagFanOutCount() const
{
	return ReadClearCoinBagConfig().visualFanOutGoldCount;
}

void Board::SpawnRelayVariantMoneyBag()
{
	if (mRelayVariantBagSpawned)
		return;
	mRelayVariantBagSpawned = true;
	const auto aConfig = ReadClearCoinBagConfig();
	const std::string& aMutator = *mApp->mRelay->GetRoom().stage.activeMutatorId;
	const bool aHexReward = aMutator == "protect-sunflower" ||
		(aMutator == "lightning_night" && ActiveGameConfig::Flag("stage_mutators.lightning_night.rewardEnabled", true));
	mRelayVariantBagUnits = std::min(PlayerInfo::MaxCoins, RelayCoinRules::VariantBagCoinUnits(
		aHexReward ? aConfig.hexRewardBaseCoins : aConfig.baseCoins, aConfig.perPlayerBonusPercent,
		RelayVariantActiveCombatPlayers()));
	mRelayVariantBagSpawnTicks = SDL_GetTicks();

	int aX = BOARD_WIDTH / 2 - 30;
	int aY = 400;
	if (mRelayLastKillX >= 0 && mRelayLastKillY >= 0)
	{
		aX = mRelayLastKillX;
		aY = mRelayLastKillY;
	}
	aX = std::clamp(aX, 80, BOARD_WIDTH - 140);
	aY = std::clamp(aY, 395, 410);
	Coin* aBag = mRelayVariantBagUnits > 0 ? AddCoin(aX, aY, CoinType::COIN_AWARD_MONEY_BAG, CoinMotion::COIN_MOTION_COIN) : nullptr;
	if (!aBag)
	{
		CreditRelayVariantMoneyBag();
		return;
	}
	mApp->PlayFoley(FoleyType::FOLEY_SPAWN_SUN);
	aBag->mIsRelayVariantMoneyBag = true;
	// Keep the initial bounce and the pickup arrow below the upper stone.
	aBag->mVelY = std::max(aBag->mVelY, -3.0f);
	aBag->mGroundY = std::min(aBag->mGroundY, 440);
	aBag->mRelayVariantCoinUnits = mRelayVariantBagUnits;
}

void Board::UpdateRelayVariantMoneyBag()
{
	if (!mRelayVariantBagSpawned)
	{
		if (IsRelayStageClear() && ShouldSpawnRelayVariantMoneyBag())
			SpawnRelayVariantMoneyBag();
		return;
	}
	if (mRelayVariantBagCredited)
		return;

	Coin* aBag = nullptr;
	for (Coin* aCoin : mCoins)
	{
		if (!aCoin->mDead && aCoin->mIsRelayVariantMoneyBag)
		{
			aBag = aCoin;
			break;
		}
	}
	const uint64_t anAge = SDL_GetTicks() - mRelayVariantBagSpawnTicks;
	const uint64_t aRemaining = mApp->mRelay ? mApp->mRelay->GetFinishRemainingMs() : 0;
	const bool aClosing = !IsRelayStageClear() || (anAge >= 300 && aRemaining < 300);
	if (aBag && (aClosing || anAge >= static_cast<uint64_t>(ReadClearCoinBagConfig().autoCollectDelayMs)))
	{
		aBag->PlayCollectSound();
		aBag->Collect();
	}
	// The bag vanished or the window is ending without a pickup: pay exactly once anyway.
	if (!aBag || aClosing)
		CreditRelayVariantMoneyBag();
}

void Board::CreditRelayVariantMoneyBag()
{
	if (!mRelayVariantBagSpawned || mRelayVariantBagCredited)
		return;
	mRelayVariantBagCredited = true;
	const int aUnits = std::min(mRelayVariantBagUnits, PlayerInfo::MaxCoins);
	if (aUnits <= 0)
		return;
	// Direct credit: bypasses CreditMoneyPickup so Hoarding never scales the bag.
	mApp->CreditCoins(aUnits);
	if (IsCoopHost() && !CoopPartnerTakeover())
		mApp->mRelay->RecordCoopPartnerCoins(aUnits);
}

bool Board::CoopPartnerTakeover() const
{
	if (!IsCoopHost())
		return false;
	const auto& room = mApp->mRelay->GetRoom();
	const auto primary = std::ranges::find(room.members, room.self, &RelayClient::RoomMember::seat);
	return primary != room.members.end() && primary->coopPartner && primary->coopPartner->takeover;
}

RelayCoop::DualHudState Board::CoopHud()
{
	using namespace RelayCoop;
	DualHudState hud;
	const int reservedP2 = mApp->mRelay ? mApp->mRelay->ReservedSun(1) : 0;
	hud.bonusSlotIndex = BonusSlotIndex();
	hud.p1Sun = static_cast<uint16_t>(std::max(0, mCoopSun[0]));
	hud.p2Sun = static_cast<uint16_t>(std::max(0, mCoopSun[1] - reservedP2));
	hud.butterCooldownTicks = static_cast<uint16_t>(mCoopButterCooldown);
	if (mApp->mSeedChooserScreen)
		mApp->mSeedChooserScreen->FillCoopVoteHud(hud);
	DualHudState::GiftHud giftHud{};
	giftHud.p2GiftFlowerOffset = mFlowerDiscountReady[1]
		? static_cast<uint16_t>(std::clamp(mApp->GetRelayPerks().FlowerDiscountSun(), 0, 1000))
		: 0;
	const int giftFee = (mApp->mRelay && mApp->mRelay->IsInScorePrep()) ? 0 : RelayClient::PlantGiftFee;
	const auto ticks = [](int value) { return static_cast<uint16_t>(std::clamp(value, 0, 65535)); };
	for (int i = 0; i < mSeedBank->mNumPackets; ++i)
	{
		const auto& packet = mSeedBank->mSeedPackets[i];
		const bool hasCard = packet.mPacketType != SEED_NONE;
		const bool available = hasCard && packet.mActive && packet.mSlotMachineFlipTicks == 0 &&
			packet.mCharges > 0 && packet.PlantingRequirementsMet() &&
			CanTakeSunMoney(packet.PlantingCost(), i % 2);
		const uint8_t flags = (available ? 1 : 0) | (packet.mRefreshing ? 2 : 0) |
			(packet.GetRelaySlotMachineBonus().slotCount > 0 ? 4 : 0) |
			(hasCard && i == StageLockedSlot(mSeedBank->mNumPackets) && IsStageLockedSeed(packet.mPacketType) ? 8 : 0) |
			((hasCard ? std::clamp(CoopStarLevel(packet.mPacketType, i % 2), 0, 3) : 0) << 4) |
			(i == mChosenSeedSlot ? 64 : 0) | (packet.mSlotMachineJackpot ? 128 : 0);
		hud.slots.push_back({static_cast<uint16_t>(i), SlotOwner(i), static_cast<uint8_t>(SlotDisplayOrder(i)),
			static_cast<uint8_t>(packet.mPacketType), static_cast<uint8_t>(packet.mImitaterType),
			static_cast<uint8_t>(packet.mCharges), static_cast<uint8_t>(packet.mMaxCharges),
			ticks(hasCard ? packet.PlantingCost() : 0),
			ticks(packet.mRefreshing ? packet.mRefreshTime - packet.mRefreshCounter : 0),
			ticks(packet.mRefreshTime), ticks(packet.mSlotMachineFlipTicks), flags, packet.mCoopSlotVersion});
		if (i < 16 && SlotOwner(i) == Role::P2 && hasCard)
		{
			const auto target = packet.mPacketType == SEED_IMITATER ? packet.mImitaterType : packet.mPacketType;
			const bool validTarget = IsImitaterTarget(target) &&
				(target < SEED_EXT_FIRST || ExtensionPlants::Available(target));
			const bool cardReady = packet.mActive && packet.mSlotMachineCountDown == 0 &&
				packet.mCharges > 0 && packet.mSlotMachineFlipTicks == 0;
			const int giftCost = packet.PlantingCost(false) + giftFee;
			if (!mPaused && validTarget && cardReady && (SunBalance(1) - reservedP2) >= giftCost)
				giftHud.giftableMask |= static_cast<uint16_t>(1u << i);
		}
	}
	hud.giftHud = giftHud;
	if (mApp->mSeedChooserScreen)
		mApp->mSeedChooserScreen->FillCoopLoadoutHud(hud);
	if (mApp->mGameScene == SCENE_PLAYING && HasProgressMeter() && mNumWaves > 0)
	{
		const auto& stage = mApp->mRelay->GetRoom().stage;
		hud.progress = DualHudState::Progress{
			static_cast<uint8_t>(std::clamp(mCurrentWave, 0, mNumWaves)), static_cast<uint8_t>(mNumWaves),
			static_cast<uint8_t>(ProgressMeterHasFlags() ? GetNumWavesPerFlag() : 0),
			static_cast<uint8_t>(std::clamp(mProgressMeterWidth, 0, PROGRESS_METER_COUNTER)),
			static_cast<uint8_t>(std::clamp(mFlagRaiseCounter, 0, 100)), static_cast<uint8_t>(stage.map),
			static_cast<uint8_t>((stage.lightning ? 1 : 0) | (IsRelayZombossStage() ? 2 : 0)),
			static_cast<uint16_t>(stage.index), static_cast<uint16_t>(stage.total)};
	}
	return hud;
}

RelayCoop::CursorState Board::CoopLocalCursor()
{
	RelayCoop::CursorState cursor;
	const auto x = mApp->mWidgetManager->mLastMouseX - mX;
	const auto y = mApp->mWidgetManager->mLastMouseY - mY;
	const bool planting = IsPlantInCursor();
	const auto seed = planting ? GetSeedTypeInCursor() : SEED_NONE;
	const auto col = PixelToGridX(x, y);
	const auto row = planting ? PlantingPixelToGridY(x, y, seed) : PixelToGridY(x, y);
	if (mWaterwayDragTrack < 0 && mApp->mWidgetManager->mMouseIn &&
		mApp->mWidgetManager->IsCorePoint(x + mX, y + mY) && LawnEnvironment::IsLawnColumn(x) &&
		y >= LAWN_YMIN && y < BOARD_HEIGHT && row >= 0 && row < MAX_GRID_SIZE_Y)
	{
		cursor.col = static_cast<uint8_t>(col);
		cursor.row = static_cast<uint8_t>(row);
	}
	if (mCursorObject->mCursorType == CURSOR_TYPE_PLANT_FROM_BANK && mCursorObject->mSeedBankIndex >= 0)
	{
		cursor.slotId = static_cast<uint8_t>(mCursorObject->mSeedBankIndex);
		cursor.slotVersion = mCoopGrabbedSlotVersion;
	}
	else if (mCursorObject->mCursorType == CURSOR_TYPE_SHOVEL)
	{
		cursor.tool = RelayCoop::CursorToolShovel;
	}
	else if (mCursorObject->mCursorType == CURSOR_TYPE_GLOVE)
	{
		cursor.tool = RelayCoop::CursorToolGloveIdle;
	}
	else if (mCursorObject->mCursorType == CURSOR_TYPE_PLANT_FROM_GLOVE)
	{
		cursor.tool = RelayCoop::CursorToolGloveHolding;
		const uint8_t aHeldSeed = mCursorObject->mType >= 0 && mCursorObject->mType < NUM_SEEDS_IN_CHOOSER
			? static_cast<uint8_t>(mCursorObject->mType) : 255;
		const uint8_t aHeldImitater = mCursorObject->mImitaterType >= 0 && mCursorObject->mImitaterType < NUM_SEEDS_IN_CHOOSER
			? static_cast<uint8_t>(mCursorObject->mImitaterType) : 255;
		cursor.slotVersion = RelayCoop::PackGlovePlant(aHeldSeed, aHeldImitater);
	}
	return cursor;
}

std::vector<Board::CoopHotspot> Board::CoopHotspots()
{
	using RelayCoop::InputAction;
	std::vector<CoopHotspot> hotspots;
	const bool aStageClear = IsRelayStageClear();
	if (!IsCoopHost() || mApp->mGameScene != SCENE_PLAYING || mPaused || mLevelComplete)
		return hotspots;
	for (auto* coin : mCoins)
	{
		if (!coin->mVisible || coin->mDead || coin->mIsBeingCollected || coin->mVisualOnlyNoCredit)
			continue;
		if (coin->mType == COIN_USABLE_SEED_PACKET)
		{
			if (aStageClear)
				continue;
			const auto id = mCoins.DataArrayGetID(coin);
			const auto seed = static_cast<uint8_t>(coin->mUsableSeedType);
			const auto imitater = static_cast<uint8_t>(coin->mUsableSeedImitater);
			const uint64_t card = id | (uint64_t{seed} << 32) | (uint64_t{imitater} << 40);
			hotspots.push_back({InputAction::SelectableDropCard, card,
				static_cast<int>(coin->mPosX) + coin->mWidth / 2, static_cast<int>(coin->mPosY) + coin->mHeight / 2,
				std::max(coin->mWidth, coin->mHeight) / 2});
			continue;
		}
		if (!coin->IsSun() && !coin->IsMoney())
			continue;
		const int padding = coin->mType == COIN_SUN ? 15 : 0;
		hotspots.push_back({InputAction::PickUp, mCoins.DataArrayGetID(coin),
			static_cast<int>(coin->mPosX) + coin->mWidth / 2, static_cast<int>(coin->mPosY) + coin->mHeight / 2,
			std::max(coin->mWidth, coin->mHeight) / 2 + padding});
	}
	if (aStageClear)
		return hotspots;
	for (const auto& log : mDriftwood)
	{
		if (log.hit)
			continue;
		const auto rect = DriftwoodHitRect(log);
		hotspots.push_back({InputAction::SmashDriftwood, log.netId, rect.mX + rect.mWidth / 2,
			rect.mY + rect.mHeight / 2, std::max(rect.mWidth, rect.mHeight) / 2});
	}
	for (auto* plant : mPlants)
	{
		if (!plant->CanAimCobCannon())
			continue;
		const Rect bounds = plant->GetPlantRect();
		hotspots.push_back({InputAction::FireCannon, mPlants.DataArrayGetID(plant),
			bounds.mX + bounds.mWidth / 2, bounds.mY + bounds.mHeight / 2, bounds.mWidth / 2});
	}
	return hotspots;
}

void Board::RecordCoopHotspotSnapshot(
	uint32_t theFrameSeq,
	uint64_t theCapturedAtMs,
	std::vector<RelayCoopFrame::HotspotEntry> theHotspots)
{
	mCoopHotspotHistory.Record(theFrameSeq, theCapturedAtMs, std::move(theHotspots));
}

void Board::DrawCoopSoloHud(Graphics* g)
{
	const auto* relay = mApp->mRelay.get();
	if (!relay || !relay->IsSpectatingCoopDualHud())
		return;
	const auto& coopHud = relay->CoopHud();
	if (!coopHud)
		return;

	CoopHudView::DualHudDrawContext ctx;
	ctx.p2Cursor = relay->CoopPeerCursor();
	ctx.hasPool = StageHasPool();
	ctx.hasRoof = StageHasRoof();
	CoopHudView::DrawDualHud(*mApp, g, *coopHud, ctx);
	if (relay->CoopPhase() == RelayCoop::Phase::Draft && !coopHud->voteOptions.empty())
		CoopHudView::DrawPerkVoteOverlay(*mApp, g, *coopHud, false, -9999, -9999);
}

void Board::DrawCoopBattleHud(Graphics* g)
{
	if (!IsCoopHost() || mApp->mGameScene != SCENE_PLAYING)
		return;
	CoopHudView::DualHudDrawContext ctx;
	ctx.hostBoard = this;
	ctx.p1Cursor = CoopLocalCursor();
	ctx.localSelectedSlot = ctx.p1Cursor->slotId;
	ctx.p1Cursor->slotId = 255; // The local held plant is already drawn by the board.
	ctx.p2Cursor = mApp->mClientSettings.mShowCoopPartnerCursor ? mApp->mRelay->CoopPeerCursor() : std::nullopt;
	ctx.hasPool = StageHasPool();
	ctx.hasRoof = StageHasRoof();
	ctx.shovelVisible = mShowShovel && mCursorObject->mCursorType != CURSOR_TYPE_SHOVEL;
	ctx.drawLawnCursors = false; // Drawn above plants/zombies in world coordinates via DrawCoopLawnCursors.
	ctx.drawProgress = false;
	CoopHudView::DrawDualHud(*mApp, g, CoopHud(), ctx);
}

void Board::DrawCoopLawnCursors(Graphics* g)
{
	if (!IsCoopHost() || mApp->mGameScene != SCENE_PLAYING || !mApp->mClientSettings.mShowCoopPartnerCursor)
		return;
	CoopHudView::DualHudDrawContext ctx;
	ctx.hostBoard = this;
	ctx.p1Cursor = CoopLocalCursor();
	ctx.localSelectedSlot = ctx.p1Cursor->slotId;
	ctx.p1Cursor->slotId = 255; // The local held plant is already drawn by the board.
	ctx.p2Cursor = mApp->mClientSettings.mShowCoopPartnerCursor ? mApp->mRelay->CoopPeerCursor() : std::nullopt;
	ctx.hasPool = StageHasPool();
	ctx.hasRoof = StageHasRoof();
	ctx.drawBanks = false;
	ctx.drawCards = false;
	ctx.drawTools = false;
	ctx.drawProgress = false;
	ctx.drawLawnCursors = true;
	CoopHudView::DrawDualHud(*mApp, g, CoopHud(), ctx);
}

void Board::SelectChosenPlant()
{
	if (mChosenSeedSlot >= 0 ||
		!mApp->GetRelayPerks().HasEffect(RelayPerkEffect::ChosenOne, SEED_NONE))
		return;

	std::array<int, SEEDBANK_MAX> aSlots{};
	int aCount = 0;
	const int aLockedSlot = StageLockedSlot(mSeedBank->mNumPackets);
	for (int i = 0; i < mSeedBank->mNumPackets; ++i)
	{
		const auto& aPacket = mSeedBank->mSeedPackets[i];
		if (i == aLockedSlot && IsStageLockedSeed(aPacket.mPacketType))
			continue;
		const auto aPlant = aPacket.mPacketType == SEED_IMITATER ? aPacket.mImitaterType : aPacket.mPacketType;
		if (aPlant >= 0 && aPlant < NUM_SEED_TYPES)
			aSlots[aCount++] = i;
	}
	if (aCount == 0)
		return;

	mChosenSeedSlot = aSlots[Rand(aCount)];
	const auto& aPacket = mSeedBank->mSeedPackets[mChosenSeedSlot];
	mChosenPlant = aPacket.mPacketType == SEED_IMITATER ? aPacket.mImitaterType : aPacket.mPacketType;
}

int Board::ChosenSlotBonusPercent(int theSlot) const
{
	return theSlot >= 0 && theSlot == mChosenSeedSlot
		? RelayPerkNumber("chosen-one", "bonusPercent", ChosenOneRules::BonusPercent, 0, 1000)
		: 0;
}

int Board::ChosenPlantBonusPercent(SeedType) const
{
	return 0;
}

bool Board::FullPoolBoostsPlant(SeedType theSeed)
{
	return theSeed == SEED_SEASHROOM || theSeed == SEED_TANGLEKELP || theSeed == SEED_CATTAIL;
}

int Board::RelayPlantRateBonusPercent(SeedType thePlant, int theExtraRatePercent, bool theIsAttack, int theStarLevelOverride) const
{
	const int aHaste = theIsAttack && bloverHasteTimer > 0 ? BloverStars::HastePercent : 0;
	const int aPoolRate = theIsAttack && HasFullPool() && FullPoolBoostsPlant(thePlant)
		? ActiveGameConfig::Int("stage_mutators.full_pool.aquaticRatePercent", 25, 0, 100) : 0;
	const int aSunflowerSpeed = !theIsAttack && thePlant == SEED_SUNFLOWER ? mSunflowerProductionSpeedPercent : 0;
	const auto aEffect = theIsAttack ? RelayPerkEffect::PlantRate
		: (Plant::ProducesSun(thePlant) ? RelayPerkEffect::SunProductionRate : RelayPerkEffect::ProductionOnly);
	return static_cast<int>(mApp->GetRelayPerks().RateBonusPercent(aEffect, thePlant)) +
		StarRatePercent(thePlant, theStarLevelOverride) + theExtraRatePercent + aHaste + aSunflowerSpeed + aPoolRate +
		ChosenPlantBonusPercent(thePlant);
}

int Board::RelayPlantInterval(int theTicks, SeedType thePlant, int theExtraRatePercent, bool theIsAttack, int theStarLevelOverride) const
{
	const int aTotalPercent = RelayPlantRateBonusPercent(thePlant, theExtraRatePercent, theIsAttack, theStarLevelOverride);
	if (aTotalPercent == 0)
		return theTicks;
	return AttributeResolution::ResolveInterval(theTicks, static_cast<double>(aTotalPercent) / 100.0);
}

void Board::UpdateSunflowerProductionSpeed()
{
	const auto& aPerks = mApp->GetRelayPerks();
	int aSunflowerCount = 0;
	const auto anIsLivingSunflower = [](Plant* thePlant) {
		return thePlant->mSeedType == SEED_SUNFLOWER && !thePlant->mDead && !thePlant->mSquished &&
			thePlant->mPlantHealth > 0 && thePlant->IsInPlay();
	};
	if (aPerks.HasEffect(RelayPerkEffect::SunflowerProductionRate, SEED_SUNFLOWER))
	{
		for (Plant* aPlant : mPlants)
		{
			if (anIsLivingSunflower(aPlant))
				++aSunflowerCount;
		}
	}

	const int aNewSpeed = aPerks.SunflowerProductionSpeedPercent(aSunflowerCount);
	if (aNewSpeed == mSunflowerProductionSpeedPercent)
		return;

	const int aSpeedChange = aNewSpeed - mSunflowerProductionSpeedPercent;
	for (Plant* aPlant : mPlants)
	{
		if (!anIsLivingSunflower(aPlant) || aPlant->mLaunchCounter <= 0 || aPlant->mLaunchRate <= 0)
			continue;
		const int anAura = aPlant->SunAuraPercent();
		const int anOldInterval = aPlant->PlantInterval(aPlant->mLaunchRate, anAura, false);
		const int aNewInterval = aPlant->PlantInterval(aPlant->mLaunchRate, anAura + aSpeedChange, false);
		aPlant->mLaunchCounter = std::max(1, static_cast<int>(std::lround(
			aPlant->mLaunchCounter * static_cast<double>(aNewInterval) / anOldInterval)));
	}
	mSunflowerProductionSpeedPercent = aNewSpeed;
}

void Board::SetBloverHasteTimer(int theTicks)
{
	const bool aWasActive = bloverHasteTimer > 0;
	bloverHasteTimer = theTicks;
	const bool anIsActive = bloverHasteTimer > 0;
	if (aWasActive == anIsActive)
		return;

	const int anOldRate = aWasActive ? BloverStars::HastePercent : 0;
	const int aNewRate = anIsActive ? BloverStars::HastePercent : 0;
	for (Plant* aPlant : mPlants)
		if (!aPlant->NotOnGround() && aPlant->IsInPlay())
			aPlant->RescaleRateTimers(anOldRate, aNewRate, true);
}

Plant* Board::FindLivingLilypadAt(int theCol, int theRow) const
{
	if (theCol < 0 || theCol >= MAX_GRID_SIZE_X || theRow < 0 || theRow >= MAX_GRID_SIZE_Y)
		return nullptr;
	for (Plant* aPlant : mPlants)
	{
		if (!aPlant->mDead && !aPlant->mSquished && aPlant->mSeedType == SEED_LILYPAD &&
			aPlant->mPlantCol == theCol && aPlant->mRow == theRow)
			return aPlant;
	}
	return nullptr;
}

int Board::GetLilypadAuraRateAt(int theCol, int theRow) const
{
	if (mApp->IsIZombieLevel())
		return 0;
	const Plant* aLily = FindLivingLilypadAt(theCol, theRow);
	if (!aLily)
		return 0;
	const auto aStar = aLily->ActiveStarEffects();
	return std::min(aStar.lilyAuraMaxAdj, aLily->mLilyAdjacentCount) * aStar.lilyAuraPerAdjPercent;
}

int Board::LilypadCarrierAttackPercentAt(int theCol, int theRow) const
{
	const int aBonus = mApp->GetRelayPerks().LilyPadCarrierAttackPercent();
	return aBonus > 0 && FindLivingLilypadAt(theCol, theRow) ? aBonus : 0;
}

namespace
{
constexpr uint8_t PlanternWarmCover = 1;
constexpr uint8_t PlanternExposureCover = 2;
}

int Board::PlanternRateAt(int theCol, int theRow) const
{
	if (theCol < 0 || theCol >= MAX_GRID_SIZE_X || theRow < 0 || theRow >= MAX_GRID_SIZE_Y)
		return 0;
	return (mPlanternAura[theCol][theRow] & PlanternWarmCover) ? PlanternStars::RateBonusPercent : 0;
}

Plant* Board::LivePumpkinAt(int theCol, int theRow)
{
	Plant* aPumpkin = GetTopPlantAt(theCol, theRow, PlantPriority::TOPPLANT_ONLY_PUMPKIN);
	return aPumpkin && aPumpkin->mSeedType == SeedType::SEED_PUMPKINSHELL && aPumpkin->mPlantHealth > 0 ? aPumpkin : nullptr;
}

int Board::PumpkinRateAt(int theCol, int theRow)
{
	Plant* aPumpkin = LivePumpkinAt(theCol, theRow);
	return aPumpkin ? aPumpkin->ActiveStarEffects().pumpkinAuraPercent : 0;
}

void Board::RefreshPumpkinAuraAt(int theCol, int theRow, bool theAdjustTimer)
{
	Plant* aPlant = GetTopPlantAt(theCol, theRow, PlantPriority::TOPPLANT_ONLY_NORMAL_POSITION);
	if (!aPlant || aPlant->mPlantCol != theCol)
		return;
	const int aRate = PumpkinRateAt(theCol, theRow);
	if (theAdjustTimer)
		aPlant->SetPumpkinAuraRate(aRate);
	else
		aPlant->mPumpkinAuraRatePercent = aRate;
}

void Board::RebuildPumpkinAuras(bool theAdjustTimer)
{
	for (Plant* aPlant : mPlants)
		if (!aPlant->NotOnGround() && aPlant->mSeedType == SeedType::SEED_PUMPKINSHELL)
			RefreshPumpkinAuraAt(aPlant->mPlantCol, aPlant->mRow, theAdjustTimer);
}

void Board::RefreshFlowerPotAt(int theCol, int theRow)
{
	PlantsOnLawn aTile;
	GetPlantsOnLawn(theCol, theRow, &aTile);
	Plant* aPot = aTile.mUnderPlant;
	if (!aPot || aPot->mSeedType != SEED_FLOWERPOT || aPot->mPlantHealth <= 0)
		aPot = nullptr;
	const auto aRefresh = [&](Plant* thePlant, int theSlot)
	{
		if (aPot)
			aPot->mFlowerPotOccupants[theSlot] = thePlant
				? static_cast<PlantID>(mPlants.DataArrayGetID(thePlant)) : PlantID::PLANTID_NULL;
		if (!thePlant)
			return;
		Plant* aSupport = aPot;
		if (thePlant->mSeedType == SEED_COBCANNON && thePlant->mPlantCol != theCol)
		{
			if (Plant* aLeftPot = GetFlowerPotAt(thePlant->mPlantCol, theRow))
				aSupport = aLeftPot;
		}
		LawnApp::PlantOwnerScope scope(*mApp, SnowPlantOwner(thePlant));
		thePlant->SetFlowerPotSupport(aSupport, true);
	};
	aRefresh(aTile.mNormalPlant, 0);
	aRefresh(aTile.mPumpkinPlant, 1);
}

void Board::RemoveFlowerPotSupport(Plant* thePot)
{
	const auto aPotId = static_cast<PlantID>(mPlants.DataArrayGetID(thePot));
	for (PlantID anId : thePot->mFlowerPotOccupants)
	{
		Plant* aPlant = mPlants.DataArrayTryToGet(anId);
		if (!aPlant || aPlant->mDead || aPlant->mSupportingFlowerPot != aPotId)
			continue;
		Plant* aSupport = nullptr;
		if (aPlant->mSeedType == SEED_COBCANNON && !IsCobCannonCompressed())
		{
			const int aCol = aPlant->mPlantCol + (thePot->mPlantCol == aPlant->mPlantCol ? 1 : 0);
			aSupport = GetFlowerPotAt(aCol, aPlant->mRow);
		}
		aPlant->SetFlowerPotSupport(aSupport, true);
	}
}

void Board::RebuildFlowerPotSupport()
{
	for (Plant* aPlant : mPlants)
		if (!aPlant->NotOnGround() && aPlant->mPlantHealth > 0 && aPlant->mSeedType == SEED_FLOWERPOT)
			RefreshFlowerPotAt(aPlant->mPlantCol, aPlant->mRow);
}

Plant* Board::CoffeeTargetAt(int theCol, int theRow)
{
	PlantsOnLawn aTile;
	GetPlantsOnLawn(theCol, theRow, &aTile);
	if (aTile.mNormalPlant && aTile.mNormalPlant->CanReceiveCaffeine())
		return aTile.mNormalPlant;
	if (aTile.mPumpkinPlant && aTile.mPumpkinPlant->CanReceiveCaffeine())
		return aTile.mPumpkinPlant;
	if (WaterwayTrackIndexAt(theCol) >= 0)
		for (Plant* plant : mPlants)
			if (!plant->mDead && plant->mPlantCol == theCol && plant->mRow == theRow &&
				(plant->mSeedType == SEED_DOOMSHROOM || plant->mSeedType == SEED_ICESHROOM) && plant->CanReceiveCaffeine())
				return plant;
	return nullptr;
}

int Board::ProjectileCaffeineDamage(const Projectile* theProjectile)
{
	if (!theProjectile || theProjectile->mSourcePlantId == -1)
		return 0;
	const Plant* aPlant = mPlants.DataArrayTryToGet(static_cast<unsigned int>(theProjectile->mSourcePlantId));
	return aPlant && aPlant->mSeedType == theProjectile->mSourcePlant ? aPlant->CaffeineDamagePercent() : 0;
}

int Board::FlowerPotDamagePercent(PlantID thePot)
{
	if (thePot == PlantID::PLANTID_NULL)
		return 0;
	Plant* aPot = mPlants.DataArrayTryToGet(thePot);
	return aPot && aPot->mSeedType == SEED_FLOWERPOT && aPot->mPlantHealth > 0 && !aPot->NotOnGround()
		? aPot->ActiveStarEffects().potCarriedDamagePercent : 0;
}

int Board::PlanternExposureAt(const Zombie* theTarget) const
{
	if (!mHasPlanternExposure || !theTarget || theTarget->mMindControlled ||
		theTarget->mRow < 0 || theTarget->mRow >= MAX_GRID_SIZE_Y)
		return 0;
	const Rect aRect = const_cast<Zombie*>(theTarget)->GetZombieRect();
	const int aCenterX = aRect.mX + aRect.mWidth / 2;
	if (aCenterX < LAWN_XMIN || aCenterX >= LAWN_XMIN + MAX_GRID_SIZE_X * LAWN_TILE_WIDTH)
		return 0;
	const int aCol = (aCenterX - LAWN_XMIN) / LAWN_TILE_WIDTH;
	return (mPlanternAura[aCol][theTarget->mRow] & PlanternExposureCover) ? PlanternStars::ExposurePercent : 0;
}

void Board::RefreshPlanternAuras(int theCol, int theRow)
{
	constexpr int aRadius = PlanternStars::AuraRadius;
	const bool aFullRefresh = theCol < 0 || theRow < 0;
	const int aLeft = aFullRefresh ? 0 : std::max(0, theCol - aRadius);
	const int aTop = aFullRefresh ? 0 : std::max(0, theRow - aRadius);
	const int aRight = aFullRefresh ? MAX_GRID_SIZE_X - 1 : std::min(MAX_GRID_SIZE_X - 1, theCol + aRadius);
	const int aBottom = aFullRefresh ? MAX_GRID_SIZE_Y - 1 : std::min(MAX_GRID_SIZE_Y - 1, theRow + aRadius);
	for (int aX = aLeft; aX <= aRight; ++aX)
		for (int aY = aTop; aY <= aBottom; ++aY)
			mPlanternAura[aX][aY] = 0;

	mHasPlanternExposure = false;
	for (Plant* aPlant : mPlants)
	{
		if (aPlant->mSeedType != SeedType::SEED_PLANTERN || aPlant->NotOnGround() || !aPlant->IsInPlay())
			continue;
		const auto aStar = aPlant->ActiveStarEffects();
		const uint8_t aCoverage = (aStar.planternWarmAura ? PlanternWarmCover : 0) |
			(aStar.planternExposure ? PlanternExposureCover : 0);
		if (aCoverage == 0)
			continue;
		mHasPlanternExposure |= aStar.planternExposure;
		for (int aX = std::max(aLeft, aPlant->mPlantCol - aRadius); aX <= std::min(aRight, aPlant->mPlantCol + aRadius); ++aX)
			for (int aY = std::max(aTop, aPlant->mRow - aRadius); aY <= std::min(aBottom, aPlant->mRow + aRadius); ++aY)
				mPlanternAura[aX][aY] |= aCoverage;
	}
}

void Board::RecordPlanternSecond()
{
	const auto* aLine = FindPlantStarLine(SeedType::SEED_PLANTERN);
	const int aRankBefore = PlantStarLevel(*aLine, mApp->GetPlantStat(SeedType::SEED_PLANTERN, aLine->stat));
	mApp->RecordPlantStat(SeedType::SEED_PLANTERN, aLine->stat, 1);
	if (aRankBefore < static_cast<int>(aLine->tiers.size()) &&
		PlantStarLevel(*aLine, mApp->GetPlantStat(SeedType::SEED_PLANTERN, aLine->stat)) > aRankBefore)
		RefreshPlanternAuras();
}

void Board::RefreshLilypadAurasAround(int theCol, int theRow)
{
	const int aCarrierAttackPercent = mApp->GetRelayPerks().LilyPadCarrierAttackPercent();
	constexpr int kOffsets[5][2] = {{0, 0}, {-1, 0}, {1, 0}, {0, -1}, {0, 1}};
	for (const auto& [aDx, aDy] : kOffsets)
	{
		const int aX = theCol + aDx;
		const int aY = theRow + aDy;
		if (aX < 0 || aX >= MAX_GRID_SIZE_X || aY < 0 || aY >= MAX_GRID_SIZE_Y)
			continue;

		Plant* aLily = FindLivingLilypadAt(aX, aY);
		int aRateBonus = 0;
		if (aLily)
		{
			int aAdj = 0;
			if (FindLivingLilypadAt(aX - 1, aY)) ++aAdj;
			if (FindLivingLilypadAt(aX + 1, aY)) ++aAdj;
			if (FindLivingLilypadAt(aX, aY - 1)) ++aAdj;
			if (FindLivingLilypadAt(aX, aY + 1)) ++aAdj;
			aLily->mLilyAdjacentCount = aAdj;
			if (!mApp->IsIZombieLevel())
			{
				const PlantStarTier aStar = aLily->ActiveStarEffects();
				if (aStar.lilyAuraPerAdjPercent > 0 && aStar.lilyAuraMaxAdj > 0)
					aRateBonus = std::min(aStar.lilyAuraMaxAdj, aAdj) * aStar.lilyAuraPerAdjPercent;
			}
		}

		for (Plant* aPlant : mPlants)
		{
			if (aPlant->mDead || aPlant->mPlantCol != aX || aPlant->mRow != aY)
				continue;
			aPlant->mLilyAuraRatePercent = (aLily && aPlant != aLily) ? aRateBonus : 0;
			aPlant->SetLilypadCarrierAttackPercent(aLily && aPlant != aLily && !Plant::IsFlying(aPlant->mSeedType)
				? aCarrierAttackPercent : 0);
		}
	}
}

int Board::RelayPlantArmTime(int theTicks, SeedType thePlant, int theStarLevelOverride) const
{
	return mApp->GetRelayPerks().ArmTime(theTicks, ActivePlantStarEffects(thePlant, theStarLevelOverride).armTimeReducePercent);
}

int64_t Board::PlantDamageBonusPercent(SeedType thePlant, int theStarLevelOverride) const
{
	return mApp->GetRelayPerks().DamageBonusPercent(thePlant) + StarDamagePercent(thePlant, theStarLevelOverride) +
		ChosenPlantBonusPercent(thePlant);
}

int Board::LocalPlantOwnerId() const
{
	return mApp->IsRelayRoomMatch() && mApp->mRelay ? mApp->mRelay->GetRoom().self : -1;
}

bool Board::IsLocalPlantOwner(int theOwnerPlayerId) const
{
	return theOwnerPlayerId < 0 || theOwnerPlayerId == LocalPlantOwnerId();
}

void Board::ApplyIceShroomAftershock(Zombie& theZombie, int theOwnerPlayerId, int64_t theDamageBonusPercent, uint64_t theRelayIceSequence)
{
	constexpr unsigned int aDamageFlags = (1U << DamageFlags::DAMAGE_BYPASSES_SHIELD) | (1U << DamageFlags::DAMAGE_FREEZE);
	const Rect anOrigin = theZombie.GetZombieRect();
	const int aCenterX = anOrigin.mX + anOrigin.mWidth / 2;
	for (const ZombieID anId : SnapshotZombieIds())
	{
		Zombie* aTarget = ZombieTryToGet(anId);
		if (!aTarget || aTarget->mRow != theZombie.mRow || aTarget->mFrostPulseCooldown > 0 || !aTarget->CanReceiveMushroomDamage())
			continue;
		const Rect aBounds = aTarget->GetZombieRect();
		if (aTarget != &theZombie && std::abs(aBounds.mX + aBounds.mWidth / 2 - aCenterX) > IceShroomAftershock::RadiusPx)
			continue;

		aTarget->mFrostPulseCooldown = IceShroomAftershock::TargetCooldown;
		const auto aBonus = theDamageBonusPercent + PlantTargetDamageBonusPercent(aTarget, aDamageFlags);
		const int aDamage = AttributeResolution::ResolveAdditiveValue(IceShroomAftershock::Damage, 0.0, aBonus / 100.0, SunflowerTrophyDamageMultiplier());
		aTarget->TakeDamage(aDamage, aDamageFlags, SEED_ICESHROOM, DamageTag::Normal,
			theOwnerPlayerId, 0, IceShroomAftershock::FreezeBuildupPercent, -1, 0, false, -1, theRelayIceSequence);
	}
}

static bool ApplyIceShroomHit(Zombie& target, const IceShroomCast& cast)
{
	const auto& def = GetPlantDefinition(SEED_ICESHROOM);
	return target.HitIceTrap(def.mSpecialDamage, cast.mFlatDamage, cast.mOwnerPlayerId,
		cast.mDamageBonusPercent, cast.mAftershock, def.mFreezeBuildupPercent,
		cast.mRelaySequence, cast.mSourcePlantId);
}

void Board::ApplyDeferredIceShroomHit(Zombie& target, const IceShroomCast& cast)
{
	LawnApp::CoopOperatorScope coopScope(*mApp, cast.mCoopOperator);
	if (cast.mAbsoluteZero)
	{
		// The existing field handles subsequent pulses. Only restore the missed opening chill.
		target.ExtinguishExplorer();
		target.ApplyChillForTicks(AbsoluteZeroPulseInterval + 1, false);
		return;
	}
	if (ApplyIceShroomHit(target, cast) && IsLocalPlantOwner(cast.mOwnerPlayerId) && !mApp->IsIZombieLevel())
		mApp->RecordPlantStat(SEED_ICESHROOM, PlantStarStat::ZombiesFrozen, 1);
}

void Board::StartIceShroomCast(const IceShroomCast& theCast)
{
	LawnApp::CoopOperatorScope coopScope(*mApp, theCast.mCoopOperator);
	EgyptSandstormSystem::HandleIceShroomCounter(*this, theCast);
	if (theCast.mAbsoluteZero)
	{
		mAbsoluteZeroFields.push_back({theCast, RelayPerkNumber("ice-shroom-absolute-zero", "durationTicks", AbsoluteZeroDuration, 5, 10000)});
		ApplyAbsoluteZeroPulse(theCast, 0, true);
	}
	else
	{
		int aFrozenCount = 0;
		for (const ZombieID anId : SnapshotZombieIds())
		{
			Zombie* aZombie = ZombieTryToGet(anId);
			if (aZombie && ApplyIceShroomHit(*aZombie, theCast))
				++aFrozenCount;
		}
		if (aFrozenCount > 0 && IsLocalPlantOwner(theCast.mOwnerPlayerId) && !mApp->IsIZombieLevel())
			mApp->RecordPlantStat(SEED_ICESHROOM, PlantStarStat::ZombiesFrozen, aFrozenCount);

		mIceTrapCounter = 300;
		if (PvzpParticleSystem* aPool = mApp->ParticleTryToGet(mPoolSparklyParticleID))
			aPool->mDontUpdate = false;
	}
	if (Zombie* aBoss = GetBossZombie())
		aBoss->BossDestroyFireball();
}

void Board::ApplyAbsoluteZeroPulse(const IceShroomCast& theCast, int theFreezePercent, bool theRefreshChill)
{
	int aFrozenCount = 0;
	for (Zombie* aZombie : mZombies)
	{
		if (!aZombie->CanReceiveMushroomDamage(true) || aZombie->mElement.IsActive(ElementType::Fire))
			continue;
		const int aFreezeTicks = theFreezePercent > 0 ? aZombie->IceShroomFreezeDuration() : 0;
		if (theRefreshChill)
			aZombie->ApplyChillForTicks(AbsoluteZeroPulseInterval + 1);
		if (aZombie->mElement.state == ElementState::Idle &&
			aZombie->AddElement(ElementType::Ice, theFreezePercent, SEED_ICESHROOM, theCast.mOwnerPlayerId,
				false, false, ZOMBIEID_NULL, 1.0, true, aFreezeTicks))
		{
			if (aZombie->mIceTrapCounter <= 0)
				continue;
			++aFrozenCount;
			if (theCast.mAftershock)
				aZombie->MarkIceShroomAftershock(theCast.mOwnerPlayerId, theCast.mDamageBonusPercent, theCast.mRelaySequence);
		}
	}
	if (aFrozenCount > 0 && IsLocalPlantOwner(theCast.mOwnerPlayerId) && !mApp->IsIZombieLevel())
		mApp->RecordPlantStat(SEED_ICESHROOM, PlantStarStat::ZombiesFrozen, aFrozenCount);
}

void Board::AddElementMist(int theCol, int theRow)
{
	const auto aField = std::find_if(mElementMistFields.begin(), mElementMistFields.end(),
		[&](const ElementMistField& theField) { return theField.col == theCol && theField.row == theRow; });
	if (aField != mElementMistFields.end())
		aField->ticks = ZombieElementComponent::MistDuration;
	else if (theCol >= 0 && theCol < MAX_GRID_SIZE_X && theRow >= 0 && theRow < MAX_GRID_SIZE_Y)
		mElementMistFields.push_back({theCol, theRow, ZombieElementComponent::MistDuration});
}

void Board::UpdateElementMist()
{
	if (mElementMistFields.empty())
		return;
	for (Zombie* aZombie : mZombies)
	{
		if (aZombie->IsDeadOrDying() || aZombie->mMindControlled)
			continue;
		const int aCol = PixelToGridXKeepOnBoard(aZombie->mX + aZombie->mWidth / 2, aZombie->mY);
		if (std::any_of(mElementMistFields.begin(), mElementMistFields.end(), [&](const ElementMistField& theField) {
			return std::abs(theField.col - aCol) <= 1 && std::abs(theField.row - aZombie->mRow) <= 1;
		}))
			aZombie->mElement.mistSlowTicks = std::max(aZombie->mElement.mistSlowTicks, 2);
	}
	std::erase_if(mElementMistFields, [](ElementMistField& theField) { return --theField.ticks <= 0; });
}

void Board::DrawElementMist(Graphics* g)
{
	DrawElementMist(g, mElementMistFields, StageHasPool(), StageHasRoof());
}

void Board::DrawElementMist(Graphics* g, std::span<const ElementMistField> theFields, bool theHasPool, bool theHasRoof)
{
	if (theFields.empty())
		return;
	const int aMaxRow = (theHasPool ? 6 : 5) - 1;
	for (const auto& aField : theFields)
	{
		g->SetColor(Color(164, 216, 238, std::min(42, aField.ticks)));
		for (int aRow = std::max(0, aField.row - 1); aRow <= std::min(aMaxRow, aField.row + 1); ++aRow)
		{
			for (int aCol = std::max(0, aField.col - 1); aCol <= std::min(MAX_GRID_SIZE_X - 1, aField.col + 1); ++aCol)
			{
				const int aX = aCol * LAWN_TILE_WIDTH + LAWN_XMIN;
				const int aY = LawnEnvironment::GridDrawY(aCol, aRow, theHasPool, theHasRoof);
				g->FillRect(aX, aY + 20, LAWN_TILE_WIDTH, 60);
			}
		}
	}
}

void Board::UpdateAbsoluteZero()
{
	if (mAbsoluteZeroFields.empty())
		return;
	if (mApp->mGameScene != SCENE_PLAYING || mLevelComplete || HasLevelAwardDropped())
	{
		mAbsoluteZeroFields.clear();
		return;
	}
	constexpr unsigned int aDamageFlags = (1U << DamageFlags::DAMAGE_BYPASSES_SHIELD) |
		(1U << DamageFlags::DAMAGE_FREEZE) | (1U << DamageFlags::DAMAGE_NO_CHILL) |
		(1U << DamageFlags::DAMAGE_PLANT_DIRECT) | (1U << DamageFlags::DAMAGE_CAN_PLANT_CRIT);
	for (auto& aField : mAbsoluteZeroFields)
	{
		if (--aField.mRemainingTicks % AbsoluteZeroPulseInterval != 0)
			continue;
		const auto& aCast = aField.mCast;
		LawnApp::CoopOperatorScope coopScope(*mApp, aCast.mCoopOperator);
		ApplyAbsoluteZeroPulse(aCast, RelayPerkNumber("ice-shroom-absolute-zero", "freezePercentPerPulse", 1, 0, 100), aField.mRemainingTicks > 0);
		if (aField.mRemainingTicks > 0)
			continue;
		for (const ZombieID anId : SnapshotZombieIds())
		{
			Zombie* aZombie = ZombieTryToGet(anId);
			if (!aZombie || !aZombie->CanReceiveMushroomDamage())
				continue;
			const auto aBonus = aCast.mDamageBonusPercent + PlantTargetDamageBonusPercent(aZombie, aDamageFlags);
			const int aDamage = AttributeResolution::ResolveAdditiveValue(RelayPerkNumber("ice-shroom-absolute-zero", "damage", AbsoluteZeroDamage, 0, 100000), aCast.mFlatDamage, aBonus / 100.0, SunflowerTrophyDamageMultiplier());
			aZombie->TakeDamage(aDamage, aDamageFlags, SEED_ICESHROOM, DamageTag::Normal, aCast.mOwnerPlayerId,
				0, 0, -1, 0, false, aCast.mSourcePlantId, aCast.mRelaySequence);
		}
	}
	std::erase_if(mAbsoluteZeroFields, [](const AbsoluteZeroField& theField) { return theField.mRemainingTicks == 0; });
}

void Board::AddDoomRadiation(int theCol, int theRow, int theOwnerPlayerId, int64_t theDamageBonusPercent)
{
	mDoomRadiationFields.push_back({theRow, theCol, DoomShroomRadiation::Duration,
		DoomShroomRadiation::TickInterval, theOwnerPlayerId, theDamageBonusPercent, static_cast<uint8_t>(mApp->mCoopOperator)});
}

void Board::UpdateDoomRadiation()
{
	if (mDoomRadiationFields.empty())
		return;
	if (mApp->mGameScene != GameScenes::SCENE_PLAYING || mLevelComplete || HasLevelAwardDropped())
	{
		mDoomRadiationFields.clear();
		return;
	}

	constexpr unsigned int aDamageFlags = 1U << DamageFlags::DAMAGE_BYPASSES_SHIELD;
	for (auto& aField : mDoomRadiationFields)
	{
		--aField.mRemainingTimer;
		if (--aField.mTickTimer > 0)
			continue;
		aField.mTickTimer = DoomShroomRadiation::TickInterval;
		LawnApp::CoopOperatorScope coopScope(*mApp, aField.mCoopOperator);
		const int aLeftCol = std::max(0, aField.mCenterCol - DoomShroomRadiation::GridRadius);
		const int aRightCol = std::min(MAX_GRID_SIZE_X - 1, aField.mCenterCol + DoomShroomRadiation::GridRadius);
		const int aLeftX = GridToPixelX(aLeftCol, aField.mCenterRow);
		const int aRightX = GridToPixelX(aRightCol + 1, aField.mCenterRow);
		for (const ZombieID anId : SnapshotZombieIds())
		{
			Zombie* aTarget = ZombieTryToGet(anId);
			if (!aTarget || std::abs(aTarget->mRow - aField.mCenterRow) > DoomShroomRadiation::GridRadius ||
				aTarget->mRadiationTickCooldown > 0 || !aTarget->CanReceiveMushroomDamage())
				continue;
			const Rect aBounds = aTarget->GetZombieRect();
			const int aCenterX = aBounds.mX + aBounds.mWidth / 2;
			if (aCenterX < aLeftX || aCenterX >= aRightX)
				continue;

			aTarget->mRadiationTickCooldown = DoomShroomRadiation::TickInterval;
			const auto aBonus = aField.mDamageBonusPercent + PlantTargetDamageBonusPercent(aTarget, aDamageFlags);
			const int aDamage = AttributeResolution::ResolveAdditiveValue(DoomShroomRadiation::Damage, 0.0, aBonus / 100.0, SunflowerTrophyDamageMultiplier());
			aTarget->TakeDamage(aDamage, aDamageFlags, SEED_DOOMSHROOM, DamageTag::Normal, aField.mOwnerPlayerId);
		}
	}
	std::erase_if(mDoomRadiationFields, [](const DoomRadiationField& theField) { return theField.mRemainingTimer <= 0; });
}

void Board::AddPotatoScorch(int theCol, int theRow, int theExtraDamagePercent, int theStarLevelOverride)
{
	const auto aDamageBonus = PlantDamageBonusPercent(SEED_POTATOMINE, theStarLevelOverride) + theExtraDamagePercent;
	const PotatoScorchField aField{theCol, theRow,
		RelayPerkNumber("potato-blazing-mine", "durationTicks", PotatoScorchDuration, 1, 10000),
		LocalPlantOwnerId(), aDamageBonus, static_cast<uint8_t>(mApp->mCoopOperator)};
	const auto anExisting = std::ranges::find_if(mPotatoScorchFields, [&](const PotatoScorchField& theField) {
		return theField.mCol == theCol && theField.mRow == theRow;
	});
	if (anExisting == mPotatoScorchFields.end())
		mPotatoScorchFields.push_back(aField);
	else
		*anExisting = aField;
}

void Board::UpdatePotatoScorch()
{
	if (mPotatoScorchFields.empty())
		return;
	if (mApp->mGameScene != GameScenes::SCENE_PLAYING || mLevelComplete || HasLevelAwardDropped())
	{
		mPotatoScorchFields.clear();
		return;
	}

	constexpr unsigned int aGroundTargets = 1U << DamageRangeFlags::DAMAGES_GROUND;
	constexpr unsigned int aDamageFlags = 0;
	for (auto& aField : mPotatoScorchFields)
	{
		if (--aField.mRemainingTicks % PotatoScorchTickInterval != 0)
			continue;

		LawnApp::CoopOperatorScope coopScope(*mApp, aField.mCoopOperator);
		const int aLeftX = GridToPixelX(aField.mCol, aField.mRow);
		for (const ZombieID anId : SnapshotZombieIds())
		{
			Zombie* aTarget = ZombieTryToGet(anId);
			if (!aTarget || aTarget->mDead || aTarget->mRow != aField.mRow || !aTarget->EffectedByDamage(aGroundTargets, true))
				continue;
			const Rect aBounds = aTarget->GetZombieRect();
			const int aCenterX = aBounds.mX + aBounds.mWidth / 2;
			if (aCenterX < aLeftX || aCenterX >= aLeftX + LAWN_TILE_WIDTH)
				continue;

			const auto aBonus = aField.mDamageBonusPercent + PlantTargetDamageBonusPercent(aTarget, aDamageFlags);
			const int aDamage = AttributeResolution::ResolveAdditiveValue(RelayPerkNumber("potato-blazing-mine", "damagePerTick", PotatoScorchDamage, 0, 100000), 0.0, aBonus / 100.0, SunflowerTrophyDamageMultiplier());
			aTarget->TakeDamage(aDamage, aDamageFlags, SEED_POTATOMINE, DamageTag::Fire, aField.mOwnerPlayerId,
				0, 0, -1, ZombieElementComponent::ScorchPercent);
		}
	}
	std::erase_if(mPotatoScorchFields, [](const PotatoScorchField& theField) { return theField.mRemainingTicks <= 0; });
}

Point Board::PotatoScorchDrawPosition(const PotatoScorchField& theField)
{
	const int aX = GridToPixelX(theField.mCol, theField.mRow);
	return Point(aX - 8, GridToPixelY(theField.mCol, theField.mRow) + 40);
}

void Board::DrawPotatoScorchFields(Graphics* g, std::span<const PotatoScorchField> theFields, bool theHasPool, bool theHasRoof)
{
	if (theFields.empty())
		return;
	Graphics aScorchGraphics(*g);
	aScorchGraphics.SetColorizeImages(true);
	aScorchGraphics.SetColor(PotatoScorchField::Tint);
	for (const auto& aField : theFields)
	{
		if (aField.mCol < 0 || aField.mCol >= MAX_GRID_SIZE_X || aField.mRow < 0 || aField.mRow >= MAX_GRID_SIZE_Y)
			continue;
		const int aX = aField.mCol * LAWN_TILE_WIDTH + LAWN_XMIN - 8;
		const int aY = LawnEnvironment::GridDrawY(aField.mCol, aField.mRow, theHasPool, theHasRoof) + 40;
		aScorchGraphics.DrawImageCel(IMAGE_CRATER_FADING, aX, aY, 0);
	}
}

int Board::ResolveSeatSunflowerTrophyTier(const RelayClient::RoomInfo& theRoom)
{
	if (theRoom.self < 1 || theRoom.self > 4)
		return 0;
	for (const auto& member : theRoom.members)
	{
		if (member.seat != theRoom.self)
			continue;
		int tier = std::clamp<int>(member.sunflowerTrophy, 0, 2);
		if (member.coopPartner && member.coopPartner->id != 0)
			tier = std::max(tier, std::clamp<int>(member.coopPartner->sunflowerTrophy, 0, 2));
		return tier;
	}
	return 0;
}

bool Board::HasGoldSunflowerSunRescue() const
{
	if (!mApp || !mApp->UsesRelayCombatRules())
		return false;
	if (mApp->mAugmentTestActive)
		return std::clamp(mApp->mAugmentTest.simSelfTrophy, 0, 2) >= 2;
	if (mApp->IsRelayRoomMatch() && mApp->mRelay)
	{
		const int seatTier = ResolveSeatSunflowerTrophyTier(mApp->mRelay->GetRoom());
		if (seatTier >= 2)
			return true;
		if (mApp->IsLanAugmentTest())
			return mApp->LocalSunflowerTrophyTier() >= 2;
	}
	return false;
}

void Board::SpawnGoldSunRescueSparkle(float theCenterX, float theCenterY)
{
	if (!mApp || !mApp->mGLInterface)
		return;
	auto& list = GoldSunRescueSparkles()[this];
	if (list.size() >= 32)
		list.erase(list.begin());
	list.push_back({theCenterX, theCenterY, 0});
}

void Board::ResolveRoomSunflowerTrophyBonus(const RelayClient::RoomInfo& theRoom, int& outSelfPct, int& outTeammatePct, int& outSelfTier)
{
	outSelfPct = 0;
	outTeammatePct = 0;
	outSelfTier = 0;
	if (!ActiveGameConfig::SunflowerTrophyBonusEnabled() || theRoom.self < 1 || theRoom.self > 4)
		return;
	auto seatEffectiveTier = [](const RelayClient::RoomMember& member) {
		int tier = std::clamp<int>(member.sunflowerTrophy, 0, 2);
		if (member.coopPartner && member.coopPartner->id != 0)
			tier = std::max(tier, std::clamp<int>(member.coopPartner->sunflowerTrophy, 0, 2));
		return tier;
	};
	for (const auto& member : theRoom.members)
	{
		if (member.seat < 1 || member.seat > 4)
			continue;
		const int tier = seatEffectiveTier(member);
		if (member.seat == theRoom.self)
		{
			outSelfTier = tier;
			outSelfPct = ActiveGameConfig::SunflowerTrophySelfPercent(tier);
		}
		else
		{
			outTeammatePct += ActiveGameConfig::SunflowerTrophyTeammatePercent(tier);
		}
	}
}

void Board::GetSunflowerTrophyBonusBreakdown(int& outSelfPct, int& outTeammatePct, int& outSelfTier) const
{
	outSelfPct = 0;
	outTeammatePct = 0;
	outSelfTier = 0;
	if (!mApp || !ActiveGameConfig::SunflowerTrophyBonusEnabled())
		return;
	if (mApp->mAugmentTestActive)
	{
		outSelfTier = std::clamp(mApp->mAugmentTest.simSelfTrophy, 0, 2);
		outSelfPct = ActiveGameConfig::SunflowerTrophySelfPercent(outSelfTier);
		outTeammatePct = std::clamp(mApp->mAugmentTest.simTeammateTrophyPct, 0, 100);
		return;
	}
	if (!mApp->IsRelayRoomMatch() || !mApp->mRelay || mApp->IsLanAugmentTest())
		return;
	ResolveRoomSunflowerTrophyBonus(mApp->mRelay->GetRoom(), outSelfPct, outTeammatePct, outSelfTier);
}

double Board::SunflowerTrophyDamageMultiplier() const
{
	int aSelfPct = 0, aTeammatePct = 0, aSelfTier = 0;
	GetSunflowerTrophyBonusBreakdown(aSelfPct, aTeammatePct, aSelfTier);
	const int aTotalPct = aSelfPct + aTeammatePct;
	return aTotalPct > 0 ? 1.0 + static_cast<double>(aTotalPct) / 100.0 : 1.0;
}

int Board::RelayPlantDamage(int theDamage, SeedType thePlant, double theIndependentMultiplier, const Zombie* theTarget, unsigned int theDamageFlags, int theExtraPercent, int theStarLevelOverride) const
{
	const int aTargetBonus = thePlant != SEED_NONE ? PlantTargetDamageBonusPercent(theTarget, theDamageFlags) : 0;
	return mApp->GetRelayPerks().Damage(theDamage, thePlant, StarDamagePercent(thePlant, theStarLevelOverride) +
		aTargetBonus + theExtraPercent + ChosenPlantBonusPercent(thePlant), theIndependentMultiplier * SunflowerTrophyDamageMultiplier());
}

int Board::ProjectileLocalDamageBonus(const Projectile* theProjectile, bool theIncludeFlowerPot)
{
	if (!theProjectile)
		return 0;
	if (theProjectile->mSourceStatsCaptured)
		return theProjectile->mSourceLocalDamageBonusPercent;
	return ProjectileCaffeineDamage(theProjectile) +
		(theIncludeFlowerPot ? FlowerPotDamagePercent(theProjectile->mSupportingFlowerPot) : 0) +
		(theProjectile->mFromBoostedImitater ? ImitaterStars::BoostPercent : 0) + theProjectile->mSlotMachinePercent;
}

int Board::RelayProjectileDamage(int theDamage, const Projectile* theProjectile, bool theDirectHit, const Zombie* theTarget, bool theBlockedBySecondaryArmor, unsigned int theDamageFlags, int theExposureAndWeaknessOverride, bool theIncludeFlowerPot)
{
	const SeedType aSource = RelayProjectileSource(theProjectile);
	const bool aCaptured = theProjectile && theProjectile->mSourceStatsCaptured;
	const PlantStarTier aStar = ActivePlantStarEffects(aSource, theProjectile ? theProjectile->mStarLevelOverride : -1);
	int64_t aExtraPercent = aSource != SEED_NONE ?
		PlantTargetDamageBonusPercent(theTarget, theDamageFlags, theExposureAndWeaknessOverride) : 0;
	if (theProjectile && theProjectile->mProjectileType == ProjectileType::PROJECTILE_SNOWPEA && aSource == SEED_SNOWPEA && theTarget &&
		(theTarget->mChilledCounter > 0 || theTarget->mIceTrapCounter > 0 || theTarget->kelpSlowTimer > 0 || theTarget->spikeSlowTimer > 0))
	{
		aExtraPercent += aCaptured ? theProjectile->mSnowPeaChilledDamageBonusPercent : mApp->GetRelayPerks().SnowPeaChilledDamageBonusPercent();
	}
	if (theDirectHit)
	{
		aExtraPercent += aStar.damagePercent;
		if (theProjectile && theProjectile->mProjectileType == PROJECTILE_PRIMAL_PEA)
		{
			theDamage = ActiveGameConfig::Int("primal_peashooter.damage", 50, 1, 100000);
			if (theTarget && (theTarget->mHelmHealth > 0 || theTarget->mExtraHelmHealth > 0 ||
				theTarget->mShieldHealth > 0 || theTarget->mZombieType == ZOMBIE_GARGANTUAR ||
				theTarget->mZombieType == ZOMBIE_REDEYE_GARGANTUAR || theTarget->mZombieType == ZOMBIE_ZAMBONI ||
				theTarget->mZombieType == ZOMBIE_CATAPULT || theTarget->mZombieType == ZOMBIE_BOSS ||
				theTarget->mZombieType == ZOMBIE_BOBSLED))
				aExtraPercent += aStar.rockHeavyDamagePercent;
		}
		if (theProjectile)
		{
			aExtraPercent += theProjectile->mSplitRearDamagePercent;
			aExtraPercent += theProjectile->mGatlingTailDamagePercent;
			if (theTarget && (theTarget->mHelmHealth > 0 || theTarget->mExtraHelmHealth > 0 || theTarget->mShieldHealth > 0))
				aExtraPercent += theProjectile->mGatlingTailArmorPercent;
			if (theTarget && theProjectile->mCabbageHealthyDamagePercent > 0)
			{
				const int64_t aCurrent = static_cast<int64_t>(std::max(0, theTarget->mBodyHealth)) +
					std::max(0, theTarget->mHelmHealth) + theTarget->mExtraHelmHealth + std::max(0, theTarget->mShieldHealth);
				const int64_t aMax = static_cast<int64_t>(theTarget->mBodyMaxHealth) +
					theTarget->mHelmMaxHealth + Zombie::LayeredHelmHealth(theTarget->mExtraHelmType) + theTarget->mShieldMaxHealth;
				if (aCurrent * 100 >= aMax * CabbagePultStars::HealthyTargetPercent)
					aExtraPercent += theProjectile->mCabbageHealthyDamagePercent;
			}
			if (theTarget && theProjectile->mStarNearRangePx > 0 && theProjectile->mStarNearDamagePercent > 0)
			{
				const Rect aBounds = const_cast<Zombie*>(theTarget)->GetZombieRect();
				const float aDx = aBounds.mX + aBounds.mWidth * 0.5f - theProjectile->mOriginX;
				const float aDy = aBounds.mY + aBounds.mHeight * 0.5f - theProjectile->mOriginY;
				const float aRange = static_cast<float>(theProjectile->mStarNearRangePx);
				if (aDx * aDx + aDy * aDy <= aRange * aRange)
					aExtraPercent += theProjectile->mStarNearDamagePercent;
			}
		}
		if (theProjectile && theProjectile->mProjectileType == ProjectileType::PROJECTILE_FIREBALL)
			aExtraPercent += theProjectile->mTorchwoodDirectPercent;
		aExtraPercent += BurstFocusPercent(theProjectile, theTarget);
		if (aStar.chilledDamagePercent > 0 && theTarget && !theBlockedBySecondaryArmor)
		{
			const bool aSlowedOrFrozen = theTarget->mChilledCounter > 0 || (aSource == SEED_WINTERMELON &&
				(theTarget->mIceTrapCounter > 0 || theTarget->kelpSlowTimer > 0 || theTarget->spikeSlowTimer > 0));
			if (aSlowedOrFrozen)
				aExtraPercent += aStar.chilledDamagePercent;
		}
		// Long-range aim: distance from the firing origin snapshotted on the
		// projectile, measured against the target at impact (plant may be gone).
		if (aStar.longRangeDamagePercent > 0 && theProjectile && theTarget &&
			std::abs(theTarget->mPosX - theProjectile->mOriginX) >= static_cast<float>(aStar.longRangePx))
		{
			aExtraPercent += aStar.longRangeDamagePercent;
		}
	}
	aExtraPercent += ProjectileLocalDamageBonus(theProjectile, theIncludeFlowerPot);
	const bool aKernelHit = theDirectHit && theProjectile && aSource == SEED_KERNELPULT;
	if (aKernelHit && theProjectile->mProjectileType == ProjectileType::PROJECTILE_BUTTER)
		aExtraPercent += aStar.kernelButterDamagePercent;
	double anIndependentMultiplier = theProjectile && theProjectile->mIsGiantMelon ?
		MelonPultStars::GiantDamageMultiplier : 1.0;
	if (theDirectHit && theProjectile)
	{
		if (theProjectile->mSpikedRock && aStar.rockDirectPercent > 0)
			anIndependentMultiplier = aStar.rockDirectPercent / 100.0;
		else if (theProjectile->mProjectileType == PROJECTILE_BLOOMERANG && theProjectile->mReturning)
			anIndependentMultiplier = 1.0 + theProjectile->mReturnBonus / 100.0;
		else if (theTarget && KernelPultStars::CanBurst(aSource, theProjectile->mProjectileType,
			theProjectile->mFamilyDamagePercent > 0, aStar.kernelBurstDamage, theTarget->mButteredCounter))
			anIndependentMultiplier = KernelPultStars::BurstDirectMultiplier;
		else if (theProjectile->mIsBigPea || theProjectile->mIsSniper)
			anIndependentMultiplier = 2.0;
		else if (theProjectile->mIsTidalSpore)
			anIndependentMultiplier = SeaShroomStars::TidalDamageMultiplier;
		else if (theProjectile->mIsGoldStar)
			anIndependentMultiplier = StarfruitStars::GoldStarDamageMultiplier;
		else if (theProjectile->mExtraCabbage)
			anIndependentMultiplier = CabbagePultStars::ExtraDamageMultiplier;
		else if (aSource == SEED_CACTUS && theProjectile->mPiercedZombieIds[0] != ZombieID::ZOMBIEID_NULL)
			anIndependentMultiplier = CactusStars::PierceDamageMultiplier;
	}
	if (theProjectile && theProjectile->mIsRicochet)
		anIndependentMultiplier *= ThreepeaterStars::RicochetDamageMultiplier;
	if (theProjectile && theProjectile->mFamilyDamagePercent > 0)
		anIndependentMultiplier *= theProjectile->FamilyDamageMultiplier();
	if (theProjectile)
		anIndependentMultiplier *= MeteorShowerSideTable::BarrageDamageScale(this, theProjectile);
	const auto aSourceBonus = aCaptured ? theProjectile->mSourceDamageBonusPercent :
		mApp->GetRelayPerks().DamageBonusPercent(aSource) + ChosenPlantBonusPercent(aSource) +
		(theProjectile && aSource != SEED_NONE && IsLocalPlantOwner(theProjectile->mSourceSeat) ?
			mApp->GetRelayPerks().SlowTempoDamagePercent() : 0);
	return AttributeResolution::ResolveAdditiveValue(theDamage, 0.0,
		static_cast<double>(aSourceBonus + aExtraPercent) / 100.0,
		anIndependentMultiplier * SunflowerTrophyDamageMultiplier());
}

SeedType Board::RelayProjectileSource(const Projectile* theProjectile) const
{
	return theProjectile ? theProjectile->mSourcePlant : SEED_NONE;
}

int Board::PlantTargetDamageBonusPercent(const Zombie* theTarget, unsigned int theDamageFlags, int theExposureAndWeaknessOverride) const
{
	const int aWeakness = theTarget && theTarget->mGarlicWeakTimer > 0 ? GarlicStars::WeakDamagePercent : 0;
	const int aTargetBonus = theExposureAndWeaknessOverride >= 0 ?
		theExposureAndWeaknessOverride : PlanternExposureAt(theTarget) + aWeakness;
	return CorrosionBonusPercent(theTarget, theDamageFlags) + aTargetBonus;
}

int Board::CorrosionBonusPercent(const Zombie* theTarget, unsigned int theDamageFlags) const
{
	if (!theTarget || theTarget->mCorrodedTimer <= 0)
		return 0;
	int aBaseBonus = theTarget->mCorrodeBonusPercent;
	int anArmorExtra = theTarget->mCorrodeArmorExtraPercent;
	if (aBaseBonus <= 0)
	{
		const PlantStarTier aFume = ActivePlantStarEffects(SeedType::SEED_FUMESHROOM);
		aBaseBonus = aFume.corrodeBonusPercent;
		anArmorExtra = aFume.corrodeArmorExtraPercent;
	}
	if (aBaseBonus <= 0)
		return 0;
	// First effective absorbing layer decides the bonus: an intact secondary
	// shield that this attack does not pierce, or any primary helm, counts as
	// armor (+extra); piercing/bypassing attacks reaching the body get the base.
	const bool aShieldAbsorbs = theTarget->mShieldType != ShieldType::SHIELDTYPE_NONE && theTarget->mShieldHealth > 0 &&
		!TestBit(theDamageFlags, static_cast<int>(DamageFlags::DAMAGE_BYPASSES_SHIELD)) &&
		!TestBit(theDamageFlags, static_cast<int>(DamageFlags::DAMAGE_HITS_SHIELD_AND_BODY));
	const bool aHelmAbsorbs = (theTarget->mHelmHealth > 0 || theTarget->mExtraHelmHealth > 0) &&
		!TestBit(theDamageFlags, static_cast<int>(DamageFlags::DAMAGE_BYPASSES_HELM));
	return aBaseBonus + ((aShieldAbsorbs || aHelmAbsorbs) ? anArmorExtra : 0);
}

int Board::BurstFocusPercent(const Projectile* theProjectile, const Zombie* theTarget)
{
	if (!theProjectile || theProjectile->mBurstId <= 0 || !theTarget)
		return 0;
	const Plant* aSource = mPlants.DataArrayTryToGet(static_cast<unsigned int>(theProjectile->mSourcePlantId));
	if (!aSource || aSource->mDead)
		return 0;
	const PlantStarTier aStar = aSource->ActiveStarEffects();
	if (aStar.burstFocusDamagePercent <= 0)
		return 0;
	// Armor hits count as hits on the zombie itself; the check happens before
	// shield/helm absorption so blocked shots still advance the combo.
	const int aZombieId = ZombieGetID(const_cast<Zombie*>(theTarget));
	return aSource->HasBurstHit(theProjectile->mBurstId, aZombieId) ? aStar.burstFocusDamagePercent : 0;
}

void Board::RecordProjectileBurstHit(const Projectile* theProjectile, Zombie* theTarget)
{
	if (!theProjectile || theProjectile->mBurstId <= 0 || !theTarget)
		return;
	Plant* aSource = mPlants.DataArrayTryToGet(static_cast<unsigned int>(theProjectile->mSourcePlantId));
	if (aSource && !aSource->mDead)
		aSource->RecordBurstHit(theProjectile->mBurstId, ZombieGetID(theTarget));
}

void Board::RecordRepeaterProjectileKill(int thePlantId)
{
	Plant* aPlant = mPlants.DataArrayTryToGet(static_cast<unsigned int>(thePlantId));
	if (aPlant && aPlant->mSeedType == SEED_REPEATER && !aPlant->mDead && !aPlant->mSquished && aPlant->mPlantHealth > 0 &&
		mApp->GetRelayPerks().HasEffect(RelayPerkEffect::RepeaterGatlingRehearsal, SEED_REPEATER))
	{
		aPlant->RecordRepeaterKill();
	}
}

static uint32_t TapDanceDuration()
{
	return static_cast<uint32_t>(RelayPerkNumber("tap-dance", "durationTicks", 500, 1, 10000));
}

static int TapDanceIntervalBonus(uint64_t theHits)
{
	// Beyond this integer range every supported attack interval has already reached its floor.
	const auto aPercent = RelayPerkNumber("tap-dance", "speedPercentPerHit", 1, 0, 100);
	return static_cast<int>(std::min<uint64_t>(theHits, std::numeric_limits<int>::max() / 200) * aPercent);
}

void Board::RecordTapDanceHit(int thePlantId)
{
	if (thePlantId == -1 || !mApp->GetRelayPerks().HasEffect(RelayPerkEffect::TapDance, SEED_NONE))
		return;
	const auto anId = static_cast<unsigned int>(thePlantId);
	Plant* aPlant = mPlants.DataArrayTryToGet(anId);
	if (!aPlant || aPlant->mDead || aPlant->mSquished || aPlant->mPlantHealth <= 0 ||
		aPlant->mOnBungeeState == PlantOnBungeeState::RISING_WITH_BUNGEE || !aPlant->IsInPlay())
		return;

	auto& aState = mTapDance[anId];
	const int anOldSpeed = TapDanceIntervalBonus(aState.mHits);
	const int aNewSpeed = TapDanceIntervalBonus(++aState.mHits);
	aState.mLastHitTick = mMainCounter;
	if (aNewSpeed != anOldSpeed)
		aPlant->RescaleRateTimers(anOldSpeed, aNewSpeed, true);
}

int Board::TapDanceAttackPercent(const Plant& thePlant, int* theRemainingTicks)
{
	if (theRemainingTicks)
		*theRemainingTicks = 0;
	if (mTapDance.empty() || !thePlant.mIsOnBoard)
		return 0;
	const auto anId = mPlants.DataArrayGetIDAt(mPlants.DataArrayGetIndex(&thePlant));
	const auto aState = mTapDance.find(anId);
	if (theRemainingTicks && aState != mTapDance.end())
		*theRemainingTicks = static_cast<int>(TapDanceDuration() - std::min<uint32_t>(
			TapDanceDuration(), mMainCounter - aState->second.mLastHitTick));
	return aState == mTapDance.end() ? 0 : TapDanceIntervalBonus(aState->second.mHits);
}

void Board::UpdateTapDance()
{
	for (auto aState = mTapDance.begin(); aState != mTapDance.end();)
	{
		Plant* aPlant = mPlants.DataArrayTryToGet(aState->first);
		if (!aPlant || aPlant->mDead || aPlant->mSquished || aPlant->mPlantHealth <= 0)
			aState = mTapDance.erase(aState);
		else if (mMainCounter - aState->second.mLastHitTick >= TapDanceDuration())
		{
			const int anOldSpeed = TapDanceIntervalBonus(aState->second.mHits);
			aState = mTapDance.erase(aState);
			aPlant->RescaleRateTimers(anOldSpeed, 0, true);
		}
		else
			++aState;
	}
}

int Board::ActivePlantStarLevel(SeedType thePlant, int theStarLevelOverride) const
{
	if (mApp->IsIZombieLevel())
		return 0;
	const auto* aLine = FindPlantStarLine(thePlant);
	if (!aLine)
		return 0;
	if (theStarLevelOverride >= 0)
		return std::clamp(theStarLevelOverride, 0, static_cast<int>(aLine->tiers.size()));
	if (mApp->mAugmentTestActive || mApp->IsLanAugmentTest())
		return std::min(mApp->mAugmentTestStars, static_cast<int>(aLine->tiers.size()));
	return PlantStarLevel(*aLine, mApp->GetPlantStat(thePlant, aLine->stat));
}

int Board::CoopStarLevel(SeedType theSeed, int theOperator) const
{
	if (theOperator != 1)
		return ActivePlantStarLevel(theSeed);
	return mCoopPartnerStars && theSeed >= SEED_PEASHOOTER && theSeed < NUM_SEEDS_IN_CHOOSER
		? (*mCoopPartnerStars)[theSeed] : 0;
}

PlantStarTier Board::ActivePlantStarEffects(SeedType thePlant, int theStarLevelOverride) const
{
	if (mApp->IsIZombieLevel())
		return {};
	const auto* aLine = FindPlantStarLine(thePlant);
	if (!aLine)
		return {};
	if (theStarLevelOverride >= 0)
		return PlantStarEffectsForLevel(*aLine, theStarLevelOverride);
	if (mApp->mAugmentTestActive || mApp->IsLanAugmentTest())
		return PlantStarEffectsForLevel(*aLine, ActivePlantStarLevel(thePlant));
	return PlantStarEffects(*aLine, mApp->GetPlantStat(thePlant, aLine->stat));
}

int Board::StarRatePercent(SeedType thePlant, int theStarLevelOverride) const
{
	return ActivePlantStarEffects(thePlant, theStarLevelOverride).ratePercent;
}

int Board::StarDamagePercent(SeedType thePlant, int theStarLevelOverride) const
{
	return ActivePlantStarEffects(thePlant, theStarLevelOverride).damagePercent;
}

int Board::RelayPlantHealth(int theHealth, SeedType thePlant, int theExtraPercent, int theStarLevelOverride) const
{
	return mApp->GetRelayPerks().PlantHealth(theHealth, thePlant, ActivePlantStarEffects(thePlant, theStarLevelOverride).healthPercent +
		theExtraPercent + ChosenPlantBonusPercent(thePlant));
}

int Board::RelaySeedCooldown(int theTicks, SeedType thePlant, bool theImitater, int theSlotReducePercent, int theSlot) const
{
	const double aSeatReduction = mApp->IsRelayRoomMatch() && mApp->mRelay
		? mApp->mRelay->GetRoom().seedCooldownReduction : 0.0;
	if (HasFullPool() && thePlant == SEED_LILYPAD && !theImitater)
		return AttributeResolution::ResolveSeedCooldown(std::max(1, theTicks), 1.0 - aSeatReduction);
	const int aPoolReduction = HasFullPool() && FullPoolBoostsPlant(thePlant)
		? ActiveGameConfig::Int("stage_mutators.full_pool.aquaticCooldownReducePercent", 30, 0, 99) : 0;
	const bool partner = IsCoopHost() && theSlot >= 0 && RelayCoop::SlotOwner(theSlot) == RelayCoop::Role::P2;
	const auto effects = [&](SeedType seed) { return ActivePlantStarEffects(seed, partner ? CoopStarLevel(seed, 1) : -1); };
	const int anImitaterReduction = theImitater ? effects(SEED_IMITATER).cooldownReducePercent : 0;
	return mApp->GetRelayPerks().SeedCooldown(theTicks, thePlant, effects(thePlant).cooldownReducePercent,
		anImitaterReduction, theSlotReducePercent,
		theSlot >= 0 && theSlot == mChosenSeedSlot ?
			RelayPerkNumber("chosen-one", "cooldownReducePercent", 15, 0, 99) : 0, aPoolReduction, aSeatReduction);
}

int Board::RelayPlantRadius(int theBaseRadius, SeedType thePlant, int theStarLevelOverride) const
{
	const int aPercent = ActivePlantStarEffects(thePlant, theStarLevelOverride).radiusPercent;
	if (aPercent <= 0)
		return theBaseRadius;
	return std::max(1, static_cast<int>(std::lround(static_cast<double>(theBaseRadius) * (1.0 + static_cast<double>(aPercent) / 100.0))));
}

bool Board::RelayPeaDoubleShot(SeedType thePlant) const
{
	return mApp->GetRelayPerks().HasEffect(RelayPerkEffect::PeaDoubleShot, thePlant);
}

bool Board::RelayPeaChaos(SeedType thePlant) const
{
	return mApp->GetRelayPerks().HasEffect(RelayPerkEffect::PeaChaos, thePlant);
}

bool Board::IsCobCannonCompressed() const
{
	return mApp->GetRelayPerks().HasEffect(RelayPerkEffect::CobCannonCompression, SEED_COBCANNON);
}

void Board::StartLevel()
{
	ClearFriendlyIce();
	if (HasVaseDropMutator())
		mVaseDropCountdown = RandRangeInt(1200, 1800);

	if (IsRelayZombossStage())
	{
		Zombie::PreloadZombieResources(ZombieType::ZOMBIE_BOSS);
		mZombieCountDown = 999999;
		mBossZombieId = ZombieID::ZOMBIEID_NULL;
		mBossLastHp = 0;
		mBossLastPhase = 1;
		mBossHitstopTicks = 0;
		mBossRedFlashTicks = 0;
		mBossBarFlashTicks = 0;
		mBossBarShakeTicks = 0;
		mBossHijackLastMutator.clear();
		mBossReactionFlashTicks = 0;
		mBossLastBgWaveSeq = 0;
		mBossLastBgSurgeSeq = 0;
		mBossDeathComplete = false;
		mBossWaveDelay = 0;
	}
	if (HasProtectSunflowerMutator())
		PlaceGoldenSunflower();
	if (HasRelayPortalMutator())
		PlaceRelayPortals();
	EgyptGravestoneSystem::SpawnInitial(*this);
	SelectChosenPlant();
	mCoinBankFadeCount = 0;
	mApp->mLastLevelStats->Reset();
	mChallenge->StartLevel();

	// the unsigned underflow below is intentional
	unsigned int aSurvivalStage = mApp->mGameMode - GAMEMODE_SURVIVAL_ENDLESS_STAGE_1;
	if (aSurvivalStage <= 4) {
		if (GetSurvivalFlagsCompleted() >= 20) {
			ReportAchievement::GiveAchievement(mApp, Immortal, true);
		}
	}

	if (mApp->IsSurvivalMode() && mChallenge->mSurvivalStage > 0)
	{
		FreezeEffectsForCutscene(false);
		mApp->mSoundSystem->GamePause(false);
	}

	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ICE ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN ||
		mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM ||
		mApp->mGameMode == GameMode::GAMEMODE_UPSELL ||
		mApp->mGameMode == GameMode::GAMEMODE_INTRO ||
		mApp->IsFinalBossLevel())
		return;

	mApp->mMusic->StartGameMusic();
}

LawnMower* Board::GetBottomLawnMower()
{
	LawnMower* aBottomMower = nullptr;
	for (LawnMower* aLawnMower : mLawnMowers)
	{
		if (aLawnMower->mDead)
			continue;
		if (aLawnMower->mMowerState == LawnMowerState::MOWER_TRIGGERED || aLawnMower->mMowerState == LawnMowerState::MOWER_SQUISHED)
			continue;

		if (aBottomMower == nullptr || aBottomMower->mRow < aLawnMower->mRow)
		{
			aBottomMower = aLawnMower;
		}
	}
	return aBottomMower;
}

void Board::UpdateLevelEndSequence()
{
	if (mNextSurvivalStageCounter > 0)
	{
		if (!IsScaryPotterDaveTalking())
		{
			mNextSurvivalStageCounter--;
			if (mApp->IsAdventureMode() && mApp->IsScaryPotterLevel() && mNextSurvivalStageCounter == 300)
			{
				mApp->CrazyDaveEnter();
				mApp->CrazyDaveTalkIndex(mChallenge->mSurvivalStage == 0 ? 2700 : 2800);
				mChallenge->PuzzleNextStageClear();
				mNextSurvivalStageCounter = 100;
			}
		}

		if (mNextSurvivalStageCounter == 1 && mApp->IsSurvivalMode())
		{
			TryToSaveGame();
		}

		if (!mNextSurvivalStageCounter)
		{
			if (mApp->IsScaryPotterLevel())
			{
				if (mApp->IsAdventureMode())
					return;

				if (!IsFinalScaryPotterStage())
				{
					mChallenge->PuzzleNextStageClear();
					mChallenge->ScaryPotterPopulate();
				}
			}
			else if (LawnApp::IsEndlessIZombie(mApp->mGameMode))
			{
				mChallenge->PuzzleNextStageClear();
				mChallenge->IZombieInitLevel();
			}
			else if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND)
			{
				ClearAdvice(AdviceType::ADVICE_NONE);
			}
			else
			{
				mLevelComplete = true;
				RemoveZombiesForRepick();
			}
			return;
		}
	}

	if (mBoardFadeOutCounter < 0)
		return;

	mBoardFadeOutCounter--;
	if (mBoardFadeOutCounter == 0)
	{
		mLevelComplete = true;
		return;
	}
	if (mBoardFadeOutCounter == 300)
	{
		if (!IsSurvivalStageWithRepick() && !(mLevel == 9 || mLevel == 19 || mLevel == 29 || mLevel == 39 || mLevel == 49))
		{
			mApp->PlaySample(Sexy::SOUND_LIGHTFILL);
		}
	}

	if (mScoreNextMowerCounter > 0)
	{
		mScoreNextMowerCounter--;
		if (mScoreNextMowerCounter)
		{
			return;
		}
	}

	if (CanDropLoot() && !IsSurvivalStageWithRepick())
	{
		mScoreNextMowerCounter = 40;
		LawnMower* aLawnMower = GetBottomLawnMower();
		if (aLawnMower)
		{
			AddCoin(aLawnMower->mPosX + 40, aLawnMower->mPosY + 40, CoinType::COIN_GOLD, CoinMotion::COIN_MOTION_LAWNMOWER_COIN);
			if (mApp->IsRelayRoomMatch())
				if (const auto code = RelaySpectatorView::SampleCode(Sexy::SOUND_POINTS))
					mApp->mRelay->RecordBattleAudio(*code);
			SoundInstance* aSoundInstance = mApp->mSoundManager->GetSoundInstance(Sexy::SOUND_POINTS);
			if (aSoundInstance)
			{
				aSoundInstance->Play(false, true);
				float aPitch = std::clamp(6 - CountUntriggerLawnMowers(), 0, 6);
				aSoundInstance->AdjustPitch(aPitch);
			}
			aLawnMower->Die();
		}
	}
}

void Board::CompleteEndLevelSequenceForSaving()
{
	if (CanDropLoot() && !IsAugmentTestLootBlocked())
	{
		for (LawnMower* aLawnMower : mLawnMowers)
		{
			if (aLawnMower->mDead)
				continue;
			if (aLawnMower->mMowerState != LawnMowerState::MOWER_TRIGGERED && aLawnMower->mMowerState != LawnMowerState::MOWER_SQUISHED)
			{
				int aCoinValue = Coin::GetCoinValue(CoinType::COIN_GOLD);
				mApp->mPlayerInfo->AddCoins(aCoinValue);
				mCoinsCollected += aCoinValue;
			}
		}
	}

	for (Coin* aCoin : mCoins)
	{
		if (aCoin->mDead)
			continue;
		if (aCoin->mIsBeingCollected)
		{
			aCoin->ScoreCoin();
		}
		else
		{
			aCoin->Die();
		}
	}

	mApp->UpdatePlayerProfileForFinishingLevel();
}

void Board::FadeOutLevel()
{
	ClearFriendlyIce();
	if (mApp->mGameScene != GameScenes::SCENE_PLAYING)
	{
		RefreshSeedPacketFromCursor();
		mApp->mLastLevelStats->Reset();
		mLevelComplete = true;
	}

	bool aNeedSoundEffect = true;
	if (mApp->IsScaryPotterLevel() && !IsFinalScaryPotterStage())
	{
		aNeedSoundEffect = false;
	}
	else if (IsSurvivalStageWithRepick() || IsLastStandStageWithRepick() || mApp->IsEndlessIZombie(mApp->mGameMode))
	{
		aNeedSoundEffect = false;
	}
	if (aNeedSoundEffect)
	{
		mApp->mMusic->StopAllMusic();
		if (mApp->IsAdventureMode() && mLevel == 50)
		{
			mApp->PlayFoley(FoleyType::FOLEY_FINAL_FANFARE);
		}
		else if (!mApp->IsCustomMinigame() && mApp->TrophiesNeedForGoldSunflower() == 1)
		{
			mApp->PlayFoley(FoleyType::FOLEY_FINAL_FANFARE);
		}
		else
		{
			mApp->PlayFoley(FoleyType::FOLEY_WINMUSIC);
		}
	}

	if (mApp->IsScaryPotterLevel() && !IsFinalScaryPotterStage())
	{
		mNextSurvivalStageCounter = 500;
		if (mApp->IsAdventureMode())
		{
			ClearAdvice(AdviceType::ADVICE_NONE);
		}
		else
		{
			mLevelAwardSpawned = true;
			std::string aStreakStr = mApp->IsEndlessScaryPotter(mApp->mGameMode) ? "[ADVICE_MORE_SCARY_POTS]" : "[ADVICE_3_IN_A_ROW]";
			std::string aMessage = PvzpReplaceNumberString(aStreakStr, "{STREAK}", mChallenge->mSurvivalStage + 1);
			PuzzleSaveStreak();
			ClearAdvice(AdviceType::ADVICE_NONE);
			DisplayAdvice(aMessage, MessageStyle::MESSAGE_STYLE_BIG_MIDDLE, AdviceType::ADVICE_NONE);
		}
		return;
	}

	if (mApp->IsEndlessIZombie(mApp->mGameMode))
	{
		mNextSurvivalStageCounter = 500;
		std::string aMessage = PvzpReplaceNumberString("[ADVICE_MORE_IZOMBIE]", "{STREAK}", mChallenge->mSurvivalStage + 1);
		PuzzleSaveStreak();
		ClearAdvice(AdviceType::ADVICE_NONE);
		DisplayAdvice(aMessage, MessageStyle::MESSAGE_STYLE_BIG_MIDDLE, AdviceType::ADVICE_NONE);
		return;
	}

	if (IsLastStandStageWithRepick())
	{
		mNextSurvivalStageCounter = 500;
		mChallenge->LastStandCompletedStage();
		return;
	}

	if (!IsSurvivalStageWithRepick())
	{
		RefreshSeedPacketFromCursor();
		mApp->mLastLevelStats->mUnusedLawnMowers = CountUntriggerLawnMowers();

		mBoardFadeOutCounter = 600;
		if (mLevel == 9 || mLevel == 19 || mLevel == 29 || mLevel == 39 || mLevel == 49)
		{
			mBoardFadeOutCounter = 500;
		}

		if (CanDropLoot())
		{
			mScoreNextMowerCounter = 200;
		}

		for (Coin* aCoin : mCoins)
		{
			if (aCoin->mDead)
				continue;
			aCoin->TryAutoCollectAfterLevelAward();
		}
	}
	else
	{
		PVZP_ASSERT(mApp->IsSurvivalMode());
		mNextSurvivalStageCounter = 500;
		DisplayAdvice("[ADVICE_MORE_ZOMBIES]", MessageStyle::MESSAGE_STYLE_BIG_MIDDLE, AdviceType::ADVICE_NONE);
		mApp->mMusic->FadeOut(500);
		mApp->PlaySample(Sexy::SOUND_HUGE_WAVE);
		for (int aRow = 0; aRow < MAX_GRID_SIZE_Y; aRow++)
		{
			mIceTimer[aRow] = mNextSurvivalStageCounter;
		}
	}

	mApp->SetCursor(CURSOR_POINTER);
}

void Board::DisplayAdvice(std::string_view theAdvice, MessageStyle theMessageStyle, AdviceType theHelpIndex)
{
	if (theHelpIndex != AdviceType::ADVICE_NONE)
	{
		if (mHelpDisplayed[theHelpIndex])
			return;

		mHelpDisplayed[theHelpIndex] = true;
	}

	mAdvice->SetLabel(theAdvice, theMessageStyle);
	mHelpIndex = theHelpIndex;
}

void Board::DisplayAdviceAgain(std::string_view theAdvice, MessageStyle theMessageStyle, AdviceType theHelpIndex)
{
	if (theHelpIndex != AdviceType::ADVICE_NONE)
	{
		mHelpDisplayed[theHelpIndex] = false;
	}
	DisplayAdvice(theAdvice, theMessageStyle, theHelpIndex);
}

void Board::ClearAdviceImmediately()
{
	ClearAdvice(AdviceType::ADVICE_NONE);
	mAdvice->mDuration = 0;
}

void Board::ClearAdvice(AdviceType theHelpIndex)
{
	if (theHelpIndex == AdviceType::ADVICE_NONE || theHelpIndex == mHelpIndex)
	{
		mAdvice->ClearLabel();
		mHelpIndex = AdviceType::ADVICE_NONE;
	}
}



Coin* Board::AddCoin(int theX, int theY, CoinType theCoinType, CoinMotion theCoinMotion, int theSunValue)
{
	Coin* aCoin = mCoins.TryAlloc();
	if (!aCoin)
		return nullptr;
	aCoin->CoinInitialize(theX, theY, theCoinType, theCoinMotion, theSunValue);
	if (mApp->IsFirstTimeAdventureMode() && mLevel == 1)
	{
		DisplayAdvice("[ADVICE_CLICK_ON_SUN]", MessageStyle::MESSAGE_STYLE_TUTORIAL_LEVEL1_STAY, AdviceType::ADVICE_CLICK_ON_SUN);
	}
	return aCoin;
}

Coin* Board::AddSunDrop(int theX, int theY, int theAmount, CoinType theStyle, CoinMotion theMotion)
{
	if (theAmount <= 0 || theAmount > MAX_SUN_MONEY || !Coin::IsSun(theStyle) || !mCoins.HasCapacity())
		return nullptr;

	return AddCoin(theX, theY, theStyle, theMotion, theAmount);
}

bool Board::IsPlantInCursor()
{
	return
		mCursorObject->mCursorType == CursorType::CURSOR_TYPE_PLANT_FROM_BANK ||
		mCursorObject->mCursorType == CursorType::CURSOR_TYPE_PLANT_FROM_USABLE_COIN ||
		mCursorObject->mCursorType == CursorType::CURSOR_TYPE_PLANT_FROM_GLOVE ||
		mCursorObject->mCursorType == CursorType::CURSOR_TYPE_PLANT_FROM_DUPLICATOR ||
		mCursorObject->mCursorType == CursorType::CURSOR_TYPE_PLANT_FROM_WHEEL_BARROW;
}

SeedType Board::GetSeedTypeInCursor()
{
	if (mCursorObject->mCursorType == CursorType::CURSOR_TYPE_WHEEELBARROW)
	{
		PottedPlant* aPottedPlant = mApp->mZenGarden->GetPottedPlantInWheelbarrow();
		if (aPottedPlant)
		{
			return aPottedPlant->mSeedType;
		}
	}

	if (!IsPlantInCursor())
	{
		return SeedType::SEED_NONE;
	}
	return mCursorObject->mType == SeedType::SEED_IMITATER ? mCursorObject->mImitaterType : mCursorObject->mType;
}

void Board::RefreshSeedPacketFromCursor()
{
	if (mCursorObject->mCursorType == CursorType::CURSOR_TYPE_PLANT_FROM_USABLE_COIN)
	{
		mCoins.DataArrayTryToGet(mCursorObject->mCoinID)->DroppedUsableSeed();
	}
	else if (mCursorObject->mCursorType == CursorType::CURSOR_TYPE_PLANT_FROM_BANK)
	{
		PVZP_ASSERT(mCursorObject->mSeedBankIndex >= 0 && mCursorObject->mSeedBankIndex < mSeedBank->mNumPackets);
		mSeedBank->mSeedPackets[mCursorObject->mSeedBankIndex].Activate();
	}
	ClearCursor();
}

bool Board::IsPoolSquare(int theGridX, int theGridY)
{
	return theGridX >= 0 && theGridX < MAX_GRID_SIZE_X && theGridY >= 0 && theGridY < MAX_GRID_SIZE_Y &&
		mGridSquareType[theGridX][theGridY] == GRIDSQUARE_POOL;
}

int Board::WaterwayColumn(float theX) const
{
	if (theX < LAWN_XMIN || theX >= LAWN_XMIN + 9 * LAWN_TILE_WIDTH)
		return -1;
	return static_cast<int>(theX - LAWN_XMIN) / LAWN_TILE_WIDTH;
}

Plant* Board::NewPlant(int theGridX, int theGridY, SeedType theSeedType, SeedType theImitaterType, bool theImitaterBoosted, int8_t theStarLevelOverride, int8_t theImitaterTargetStarLevel, int theSlotMachinePercent, int theGiftChosen)
{
	if (!mApp->CanAddReanimations(4))
		return nullptr;
	Plant* aPlant = mPlants.TryAlloc();
	if (!aPlant)
		return nullptr;
	aPlant->mIsOnBoard = true;
	aPlant->mCoopOperator = static_cast<uint8_t>(mApp->mCoopOperator);
	if (aPlant->mCoopOperator == 1 && theStarLevelOverride < 0)
		theStarLevelOverride = static_cast<int8_t>(CoopStarLevel(theSeedType, 1));
	if (aPlant->mCoopOperator == 1 && theSeedType == SEED_IMITATER && theImitaterTargetStarLevel < 0)
		theImitaterTargetStarLevel = static_cast<int8_t>(CoopStarLevel(theImitaterType, 1));
	aPlant->PlantInitialize(theGridX, theGridY, theSeedType, theImitaterType, theImitaterBoosted, theStarLevelOverride, theImitaterTargetStarLevel, theSlotMachinePercent, theGiftChosen);
	if (aPlant->mDead)
	{
		mPlants.DataArrayFree(aPlant);
		return nullptr;
	}
	if (!mBurnAshLayers.empty())
		RelaySpectatorView::ClearBurnAshSlot(*this, *aPlant);
	if (mApp->mPlantCombatOwner > 0 && mApp->mPlantCombatOwner != LocalPlantOwnerId())
		mSnowPlantOwners.emplace(static_cast<PlantID>(mPlants.DataArrayGetID(aPlant)), mApp->mPlantCombatOwner);
	if (theSeedType == SeedType::SEED_LILYPAD)
		RefreshLilypadAurasAround(theGridX, theGridY);
	if (theSeedType == SeedType::SEED_PLANTERN)
		RefreshPlanternAuras(theGridX, theGridY);
	if (theSeedType == SeedType::SEED_PUMPKINSHELL)
		RefreshPumpkinAuraAt(theGridX, theGridY);
	if (aPlant->IsInPlay() && (theSeedType == SEED_FLOWERPOT || aPlant->mSupportingFlowerPot != PlantID::PLANTID_NULL))
		RefreshFlowerPotAt(theGridX, theGridY);
	if (theSeedType == SEED_COBCANNON)
	{
		if (IsCobCannonCompressed())
			aPlant->UpdateReanim(false);
		else if (GetFlowerPotAt(theGridX + 1, theGridY))
			RefreshFlowerPotAt(theGridX + 1, theGridY);
	}
	return aPlant;
}

void Board::DoPlantingEffects(int theGridX, int theGridY, Plant* thePlant)
{
	int aXPos = GridToPixelX(theGridX, theGridY) + 41;
	int aYPos = GridToPixelY(theGridX, theGridY) + 74;
	if (thePlant)
	{
		if (thePlant->mSeedType == SeedType::SEED_LILYPAD)
		{
			aYPos += 15;
		}
		else if (thePlant->mSeedType == SeedType::SEED_FLOWERPOT)
		{
			aYPos += 30;
		}
	}

	if (mBackground == BackgroundType::BACKGROUND_GREENHOUSE)
	{
		mApp->PlayFoley(FoleyType::FOLEY_CERAMIC);
		return;
	}
	if (mBackground == BackgroundType::BACKGROUND_ZOMBIQUARIUM)
	{
		mApp->PlayFoley(FoleyType::FOLEY_PLANT_WATER);
		return;
	}
	if (Plant::IsFlying(thePlant->mSeedType))
	{
		mApp->PlayFoley(FoleyType::FOLEY_PLANT);
		return;
	}

	if (IsPoolSquare(theGridX, theGridY))
	{
		mApp->PlayFoley(FoleyType::FOLEY_PLANT_WATER);
		mApp->AddPvzpParticle(aXPos, aYPos, RenderLayer::RENDER_LAYER_TOP, ParticleEffect::PARTICLE_PLANTING_POOL);
	}
	else
	{
		mApp->PlayFoley(FoleyType::FOLEY_PLANT);
		mApp->AddPvzpParticle(aXPos, aYPos, RenderLayer::RENDER_LAYER_TOP, ParticleEffect::PARTICLE_PLANTING);
	}
}

Plant* Board::AddPlant(int theGridX, int theGridY, SeedType theSeedType, SeedType theImitaterType, bool theSkipStarArmor, bool theImitaterBoosted, int8_t theStarLevelOverride, int8_t theImitaterTargetStarLevel, int theSlotMachinePercent, int theGiftChosen)
{
	if (HasFrozenPool() && theSeedType == SEED_LILYPAD) theSeedType = SEED_FLOWERPOT;
	Plant* aPlant = NewPlant(theGridX, theGridY, theSeedType, theImitaterType, theImitaterBoosted, theStarLevelOverride, theImitaterTargetStarLevel, theSlotMachinePercent, theGiftChosen);
	if (!aPlant)
		return nullptr;
	MeteorShowerSideTable::ErasePlant(this, static_cast<PlantID>(mPlants.DataArrayGetID(aPlant)));
	aPlant->mSkipStarArmor = theSkipStarArmor;
	DoPlantingEffects(theGridX, theGridY, aPlant);
	if (theSeedType != SEED_IMITATER && mApp->mGameScene == SCENE_PLAYING &&
		aPlant->IsInPlay() && !mApp->IsIZombieLevel())
	{
		const int aStars = ActivePlantStarLevel(theSeedType, aPlant->mStarLevelOverride);
		if (aStars > 0)
		{
			const float aHeightOffset = PlantDrawHeightOffset(this, aPlant, theSeedType, theGridX, theGridY);
			// Leave room for the stars' height and rise inside the 85-pixel pool and roof rows.
			const int aFootY = std::clamp(65 + static_cast<int>(aHeightOffset), 32, 75);
			mPlantingStars.push_back({aPlant->mX + 41, aPlant->mY + aFootY, aStars, mEffectCounter});
		}
	}
	mChallenge->PlantAdded(aPlant);

	if (!mApp->IsIZombieLevel())
	{
		const PlantStarTier aStar = aPlant->ActiveStarEffects();
		if (aStar.instantSun && !IsRelayScoreMode() && aPlant->IsInPlay() && !HasLevelAwardDropped() &&
			mApp->mGameMode != GameMode::GAMEMODE_UPSELL &&
			mApp->mGameMode != GameMode::GAMEMODE_INTRO &&
			!(mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND && mChallenge->mChallengeState != ChallengeState::STATECHALLENGE_LAST_STAND_ONSLAUGHT))
		{
			aPlant->TriggerProductionEvent(aPlant->mSeedType == SEED_SUNFLOWER);
		}
		if (!theSkipStarArmor && aStar.initialArmor > 0)
		{
			aPlant->mArmorHealth = aStar.initialArmor;
			aPlant->mArmorMaxHealth = aStar.initialArmor;
		}
	}

	int aSunPlantsCount = CountPlantByType(SEED_PRIMAL_SUNFLOWER) + CountPlantByType(SeedType::SEED_SUNSHROOM) + CountPlantByType(SeedType::SEED_SUNFLOWER);
	if (aSunPlantsCount > mMaxSunPlants)
	{
		mMaxSunPlants = aSunPlantsCount;  //mMaxSunPlants = max(aSunPlantsCount, mMaxSunPlants);
	}

	if (GetPlantFamily(theSeedType) == PlantFamily::Pea)
	{
		mPeaShooterUsed = true;
	}
	if (theSeedType == SeedType::SEED_CABBAGEPULT ||
		theSeedType == SeedType::SEED_KERNELPULT ||
		theSeedType == SeedType::SEED_MELONPULT ||
		theSeedType == SeedType::SEED_WINTERMELON)
	{
		mCatapultPlantsUsed = true;
	}

	bool aIsFungi = Plant::IsFungus(theSeedType);
	if (!Plant::IsFlying(theSeedType) && !aIsFungi) {
		mMushroomAndCoffeeBeansOnly = false;
	}
	if (aIsFungi) {
		mMushroomsUsed = true;
	}

	return aPlant;
}

Plant* Board::GetPumpkinAt(int theGridX, int theGridY)
{
	for (Plant* aPlant : mPlants)
	{
		if (aPlant->mDead)
			continue;
		if (aPlant->mPlantCol == theGridX && aPlant->mRow == theGridY && !aPlant->NotOnGround() && aPlant->mSeedType == SeedType::SEED_PUMPKINSHELL)
		{
			return aPlant;
		}
	}
	return nullptr;
}

Plant* Board::GetFlowerPotAt(int theGridX, int theGridY)
{
	for (Plant* aPlant : mPlants)
	{
		if (aPlant->mDead || aPlant->mPlantHealth <= 0)
			continue;
		if (aPlant->mPlantCol == theGridX && aPlant->mRow == theGridY && !aPlant->NotOnGround() && aPlant->mSeedType == SeedType::SEED_FLOWERPOT)
		{
			return aPlant;
		}
	}
	return nullptr;
}

static bool IsTrackInstantPlant(SeedType theSeed)
{
	return theSeed == SEED_CHERRYBOMB || theSeed == SEED_JALAPENO || theSeed == SEED_DOOMSHROOM ||
		theSeed == SEED_ICESHROOM || theSeed == SEED_BLOVER;
}

void Board::GetPlantsOnLawn(int theGridX, int theGridY, PlantsOnLawn* thePlantOnLawn, std::span<Plant* const> theIgnored)
{
	thePlantOnLawn->mUnderPlant = nullptr;
	thePlantOnLawn->mPumpkinPlant = nullptr;
	thePlantOnLawn->mFlyingPlant = nullptr;
	thePlantOnLawn->mNormalPlant = nullptr;

	if (theGridX < 0 || theGridX >= MAX_GRID_SIZE_X || theGridY < 0 || theGridY >= MAX_GRID_SIZE_Y)
		return;

	if (mApp->IsWallnutBowlingLevel() && !mCutScene->IsInShovelTutorial())
		return;

	for (Plant* aPlant : mPlants)
	{
		if (aPlant->mDead || aPlant->mRow != theGridY || !aPlant->OccupiesColumn(theGridX) ||
			std::ranges::find(theIgnored, aPlant) != theIgnored.end())
			continue;
		SeedType aSeedType = aPlant->mSeedType;
		if (aSeedType == SeedType::SEED_IMITATER && aPlant->mImitaterType != SeedType::SEED_NONE)
		{
			aSeedType = aPlant->mImitaterType;
		}
		if (WaterwayTrackIndexAt(theGridX) >= 0 &&
			IsTrackInstantPlant(aSeedType))
			continue;

		if (aPlant->NotOnGround())
		{
			continue;
		}

		if (Plant::IsFlying(aSeedType))
		{
			PVZP_ASSERT(!thePlantOnLawn->mFlyingPlant);
			thePlantOnLawn->mFlyingPlant = aPlant;
		}
		else if (aSeedType == SeedType::SEED_FLOWERPOT || (aSeedType == SeedType::SEED_LILYPAD && mApp->mGameMode != GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN))
		{
			PVZP_ASSERT(!thePlantOnLawn->mUnderPlant);
			thePlantOnLawn->mUnderPlant = aPlant;
		}
		else if (aSeedType == SeedType::SEED_PUMPKINSHELL)
		{
			PVZP_ASSERT(!thePlantOnLawn->mPumpkinPlant);
			thePlantOnLawn->mPumpkinPlant = aPlant;
		}
		else
		{
			PVZP_ASSERT(!thePlantOnLawn->mNormalPlant);
			thePlantOnLawn->mNormalPlant = aPlant;
		}
	}
}

Plant* Board::GetTopPlantAt(int theGridX, int theGridY, PlantPriority thePriority)
{
	if (theGridX < 0 || theGridX >= MAX_GRID_SIZE_X || theGridY < 0 || theGridY >= MAX_GRID_SIZE_Y)
		return nullptr;

	if (mApp->IsWallnutBowlingLevel() && !mCutScene->IsInShovelTutorial())
		return nullptr;

	PlantsOnLawn aPlantOnLawn;
	GetPlantsOnLawn(theGridX, theGridY, &aPlantOnLawn);

	switch (thePriority)
	{
	case PlantPriority::TOPPLANT_EATING_ORDER:
		if (aPlantOnLawn.mPumpkinPlant)							return aPlantOnLawn.mPumpkinPlant;
		else if (aPlantOnLawn.mNormalPlant)						return aPlantOnLawn.mNormalPlant;
		else													return aPlantOnLawn.mUnderPlant;
	case PlantPriority::TOPPLANT_DIGGING_ORDER:
		if (aPlantOnLawn.mNormalPlant)							return aPlantOnLawn.mNormalPlant;
		else													return aPlantOnLawn.mUnderPlant;
	case PlantPriority::TOPPLANT_BUNGEE_ORDER:
	case PlantPriority::TOPPLANT_CATAPULT_ORDER:
	case PlantPriority::TOPPLANT_ANY:
		if (aPlantOnLawn.mFlyingPlant)							return aPlantOnLawn.mFlyingPlant;
		else if (aPlantOnLawn.mNormalPlant)						return aPlantOnLawn.mNormalPlant;
		else if (aPlantOnLawn.mPumpkinPlant)					return aPlantOnLawn.mPumpkinPlant;
		else													return aPlantOnLawn.mUnderPlant;
	case PlantPriority::TOPPLANT_ZEN_TOOL_ORDER:
		if (aPlantOnLawn.mFlyingPlant)							return aPlantOnLawn.mFlyingPlant;
		else if (aPlantOnLawn.mPumpkinPlant)					return aPlantOnLawn.mPumpkinPlant;
		else if (aPlantOnLawn.mNormalPlant)						return aPlantOnLawn.mNormalPlant;
		else													return aPlantOnLawn.mUnderPlant;
	case PlantPriority::TOPPLANT_ONLY_NORMAL_POSITION:			return aPlantOnLawn.mNormalPlant;
	case PlantPriority::TOPPLANT_ONLY_FLYING:					return aPlantOnLawn.mFlyingPlant;
	case PlantPriority::TOPPLANT_ONLY_PUMPKIN:					return aPlantOnLawn.mPumpkinPlant;
	case PlantPriority::TOPPLANT_ONLY_UNDER_PLANT:				return aPlantOnLawn.mUnderPlant;
	default:													PVZP_ASSERT(false);
	}
	unreachable();
}

int Board::CountSunFlowers()
{
	int aCount = 0;
	for (Plant* aPlant : mPlants)
	{
		if (aPlant->mDead)
			continue;
		if (aPlant->MakesSun())
		{
			aCount++;
		}
	}
	return aCount;
}

int Board::CountPlantByType(SeedType theSeedType)
{
	int aCount = 0;
	for (Plant* aPlant : mPlants)
	{
		if (aPlant->mDead)
			continue;
		if (aPlant->mSeedType == theSeedType)
		{
			aCount++;
		}
	}
	return aCount;
}

int Board::CountAlivePlantsForPricing(SeedType theSeedType) const
{
	int aCount = 0;
	for (const Plant* aPlant : mPlants)
	{
		if (aPlant->mDead || aPlant->mSquished)
			continue;
		if (aPlant->mSeedType == theSeedType ||
			(aPlant->mSeedType == SeedType::SEED_IMITATER && aPlant->mImitaterType == theSeedType))
		{
			++aCount;
		}
	}
	return aCount;
}

int Board::CountEmptyPotsOrLilies(SeedType theSeedType)
{
	int aCount = 0;
	for (Plant* aPlant : mPlants)
	{
		if (aPlant->mDead)
			continue;
		if (aPlant->mSeedType == theSeedType && !GetTopPlantAt(aPlant->mPlantCol, aPlant->mRow, PlantPriority::TOPPLANT_ONLY_NORMAL_POSITION))
		{
			aCount++;
		}
	}
	return aCount;
}

Projectile* Board::AddProjectile(int theX, int theY, int theRenderOrder, int theRow, ProjectileType theProjectileType, SeedType theSourcePlant, bool theIsSniper)
{
	if (mProjectiles.mSize >= mProjectiles.mMaxSize)
	{
		if (!mLastProjectileLimitLog || mBoardUpdateCounter - *mLastProjectileLimitLog >= 500)
		{
			mLastProjectileLimitLog = mBoardUpdateCounter;
			const int stage = mApp->IsRelayRoomMatch() ? mApp->mRelay->GetRoom().stage.index : mLevel;
			PvzpLogLn("Projectile limit reached: stage={} wave={} projectiles={} zombies={} plants={}",
				stage, mCurrentWave, mProjectiles.mSize, mZombies.mSize, mPlants.mSize);
		}
		return nullptr;
	}
	Projectile* aProjectile = mProjectiles.DataArrayAlloc();
	MeteorShowerSideTable::EraseProjectile(this, static_cast<uint32_t>(mProjectiles.DataArrayGetID(aProjectile)));
	aProjectile->ProjectileInitialize(theX, theY, theRenderOrder, theRow, theProjectileType, theIsSniper);
	aProjectile->mSourcePlant = theSourcePlant;
	aProjectile->mCoopOperator = theSourcePlant == SEED_NONE ? 0 : static_cast<uint8_t>(mApp->mCoopOperator);
	aProjectile->mSourceSeat = theSourcePlant == SEED_NONE ? -1 :
		(mApp->mPlantCombatOwner > 0 ? mApp->mPlantCombatOwner : LocalPlantOwnerId());
	if (RelaySyncV2::IsSyncV2CaptureActive())
		RelaySyncV2::TapProjectileSpawn(*this, *aProjectile, static_cast<uint32_t>(mProjectiles.DataArrayGetID(aProjectile)));
	return aProjectile;
}

void Board::FreeAllProjectiles()
{
	MeteorShowerSideTable::ClearProjectiles(this);
	mProjectiles.DataArrayFreeAll();
}

bool Board::CanZombieSpawnOnLevel(ZombieType theZombieType, int theLevel)
{
	const ZombieDefinition& aZombieDef = GetZombieDefinition(theZombieType);
	if (theZombieType == ZombieType::ZOMBIE_YETI)
	{
		return gLawnApp->CanSpawnYetis();
	}

	if (theLevel < aZombieDef.mStartingLevel || aZombieDef.mPickWeight == 0)
	{
		return false;
	}

	PVZP_ASSERT(gZombieAllowedLevels[theZombieType].mZombieType == theZombieType);
	return gZombieAllowedLevels[theZombieType].mAllowedOnLevel[std::clamp(theLevel - 1, 0, NUM_LEVELS - 1)];
}

ZombieType Board::GetIntroducedZombieType()
{
	if (!mApp->IsAdventureMode() || mLevel == 1)
	{
		return ZombieType::ZOMBIE_INVALID;
	}

	for (ZombieType aZombieType = ZombieType::ZOMBIE_NORMAL; aZombieType < ZombieType::NUM_ZOMBIE_TYPES; aZombieType = static_cast<ZombieType>(static_cast<int>(aZombieType) + 1))
	{
		const ZombieDefinition& aZombieDef = GetZombieDefinition(aZombieType);
		if ((aZombieType != ZombieType::ZOMBIE_YETI || mApp->CanSpawnYetis()) && aZombieDef.mStartingLevel == mLevel)
		{
			return aZombieType;
		}
	}
	return ZombieType::ZOMBIE_INVALID;
}

ZombieSpawn Board::PickGraveRisingZombieType()
{
	if (mApp->IsRelayRoomMatch() && mApp->mRelay->GetRoom().stage.progress >= 0.45f)
	{
		const bool aNight = StageHasGraveStones();
		const ZombieSpawn aSpawns[] = {
			{ZOMBIE_NORMAL}, {ZOMBIE_TRAFFIC_CONE}, {ZOMBIE_PAIL},
			aNight ? ZombieSpawn{ZOMBIE_NORMAL, HELMTYPE_PAIL, HELMTYPE_NONE, SHIELDTYPE_NEWSPAPER} :
			StageHasPool() ? ZombieSpawn{ZOMBIE_DUCKY_TUBE, HELMTYPE_PAIL, HELMTYPE_PAIL} :
			ZombieSpawn{ZOMBIE_NORMAL, HELMTYPE_PAIL, HELMTYPE_NONE, SHIELDTYPE_DOOR},
		};
		PvzpWeightedArray aCandidates[] = {{0, 2000}, {1, 3000}, {2, aNight ? 0 : 2500}, {3, 2500}};
		return aSpawns[PvzpPickFromWeightedArray(aCandidates, static_cast<int>(std::size(aCandidates)))];
	}

	PvzpWeightedArray aZombieWeightArray[ZombieType::NUM_ZOMBIE_TYPES];
	int aCount = 2;
	aZombieWeightArray[0].mItem = ZombieType::ZOMBIE_NORMAL;
	aZombieWeightArray[0].mWeight = GetZombieDefinition(ZombieType::ZOMBIE_NORMAL).mPickWeight;
	aZombieWeightArray[1].mItem = ZombieType::ZOMBIE_TRAFFIC_CONE;
	aZombieWeightArray[1].mWeight = GetZombieDefinition(ZombieType::ZOMBIE_TRAFFIC_CONE).mPickWeight;
	if (!StageHasGraveStones())
	{
		aZombieWeightArray[2].mItem = ZombieType::ZOMBIE_PAIL;
		aZombieWeightArray[2].mWeight = GetZombieDefinition(ZombieType::ZOMBIE_PAIL).mPickWeight;
		aCount++;
	}

	for (int i = 0; i < aCount; i++)
	{
		ZombieType aZombieType = static_cast<ZombieType>(aZombieWeightArray[i].mItem);
		const ZombieDefinition& aZombieDef = GetZombieDefinition(aZombieType);
		if ((mApp->IsFirstTimeAdventureMode() && mLevel < aZombieDef.mStartingLevel) || (!mZombieAllowed[aZombieType] && aZombieType != ZombieType::ZOMBIE_NORMAL))
		{
			aZombieWeightArray[i].mWeight = 0;
		}
	}

	return {static_cast<ZombieType>(PvzpPickFromWeightedArray(aZombieWeightArray, aCount))};
}

ZombieType Board::PickZombieType(int theZombiePoints, int theWaveIndex, ZombiePicker* theZombiePicker)
{
	int aPickCount = 0;
	PvzpWeightedArray aZombieWeightArray[ZombieType::NUM_ZOMBIE_TYPES];
	for (int aZombieType = ZombieType::ZOMBIE_NORMAL; aZombieType < ZombieType::NUM_ZOMBIE_TYPES; aZombieType++)
	{
		if (!mZombieAllowed[aZombieType])
			continue;

		const ZombieDefinition& aZombieDef = GetZombieDefinition((ZombieType)aZombieType);

		// Exclude zombie types that fail the spawn restrictions or exceed the remaining points
		GameMode aGameMode = mApp->mGameMode;
		// In endless mode bungee zombies only appear in flag waves
		if (aZombieType == ZombieType::ZOMBIE_BUNGEE && mApp->IsSurvivalEndless(aGameMode))
		{
			if (!IsFlagWave(theWaveIndex))
			{
				continue;
			}
		}
		else if (aGameMode != GameMode::GAMEMODE_CHALLENGE_POGO_PARTY && aGameMode != GameMode::GAMEMODE_CHALLENGE_BOBSLED_BONANZA && aGameMode != GameMode::GAMEMODE_CHALLENGE_AIR_RAID)
		{
			int aFirstAllowedWave = aZombieDef.mFirstAllowedWave;
			// Endless mode gradually moves the first allowed wave earlier
			if (mApp->IsSurvivalEndless(aGameMode))
			{
				int aFlags = GetSurvivalFlagsCompleted();
				int aAllowedWave = aFirstAllowedWave - PvzpAnimateCurve(18, 50, aFlags, 0, 15, PvzpCurves::CURVE_LINEAR);
				aFirstAllowedWave = std::max(aAllowedWave, 1);
			}
			if (theWaveIndex + 1 < aFirstAllowedWave || theZombiePoints < aZombieDef.mZombieValue)
			{
				continue;
			}
		}

		// Survival mode recomputes pick weights from the completed flag count
		int aPickWeight = aZombieDef.mPickWeight;
		if (mApp->IsSurvivalMode())
		{
			int aFlags = GetSurvivalFlagsCompleted();
			// Per-wave spawn cap for Gargantuar and Zomboni
			if (aZombieType == ZombieType::ZOMBIE_GARGANTUAR || aZombieType == ZombieType::ZOMBIE_ZAMBONI)
			{
				if (theZombiePicker->mZombieTypeCount[aZombieType] >= PvzpAnimateCurve(10, 50, aFlags, 2, 50, PvzpCurves::CURVE_LINEAR))
				{
					continue;
				}
			}
			// Redeye caps: per flag wave, and total across non-flag waves
			else if (aZombieType == ZombieType::ZOMBIE_REDEYE_GARGANTUAR)
			{
				if (IsFlagWave(theWaveIndex))
				{
					if (theZombiePicker->mZombieTypeCount[aZombieType] >= PvzpAnimateCurve(14, 100, aFlags, 1, 50, PvzpCurves::CURVE_LINEAR))
					{
						continue;
					}
				}
				else
				{
					if (theZombiePicker->mAllWavesZombieTypeCount[aZombieType] >= PvzpAnimateCurve(10, 110, aFlags, 1, 50, PvzpCurves::CURVE_LINEAR))
					{
						continue;
					}
					aPickWeight = 1000;
				}
			}
			// Weight decay for normal and conehead zombies
			else if (aZombieType == ZombieType::ZOMBIE_NORMAL)
			{
				aPickWeight = PvzpAnimateCurve(10, 50, aFlags, aPickWeight, aPickWeight / 10, PvzpCurves::CURVE_LINEAR);
			}
			else if (aZombieType == ZombieType::ZOMBIE_TRAFFIC_CONE)
			{
				aPickWeight = PvzpAnimateCurve(10, 50, aFlags, aPickWeight, aPickWeight / 4, PvzpCurves::CURVE_LINEAR);
			}
		}
		aZombieWeightArray[aPickCount].mItem = aZombieType;
		aZombieWeightArray[aPickCount].mWeight = aPickWeight;
		aPickCount++;
	}

	return (ZombieType)PvzpPickFromWeightedArray(aZombieWeightArray, aPickCount);
}

bool Board::IsZombieTypePoolOnly(ZombieType theZombieType)
{
	return theZombieType == ZOMBIE_DUCKY_TUBE || theZombieType == ZOMBIE_SNORKEL || theZombieType == ZOMBIE_DOLPHIN_RIDER;
}

bool Board::RowCanHaveZombieType(int theRow, ZombieType theZombieType)
{
	if (!RowCanHaveZombies(theRow))
	{
		return false;
	}

	if (HasFullPool() && !HasFrozenPool())
		return IsZombieTypePoolOnly(theZombieType) || theZombieType == ZOMBIE_BALLOON;

	if (mHasWaterwayMap)
	{
		if (IsZombieTypePoolOnly(theZombieType))
			return mWaterways.rowHasPool[theRow];
		if (theZombieType == ZOMBIE_DIGGER)
			return !IsPoolSquare(0, theRow);
	}

	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_RESODDED && mPlantRow[theRow] == PlantRowType::PLANTROW_DIRT && mCurrentWave < 5)
	{
		return false;
	}
	if (mPlantRow[theRow] == PlantRowType::PLANTROW_POOL && !Zombie::ZombieTypeCanGoInPool(theZombieType) && theZombieType != ZombieType::ZOMBIE_BALLOON)
	{
		return false;
	}
	if (mPlantRow[theRow] == PlantRowType::PLANTROW_HIGH_GROUND && !Zombie::ZombieTypeCanGoOnHighGround(theZombieType))
	{
		return false;
	}

	int aCurrentWave = mCurrentWave;
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND)
	{
		aCurrentWave += mChallenge->mSurvivalStage * GetNumWavesPerSurvivalStage();
	}
	if (mPlantRow[theRow] == PlantRowType::PLANTROW_POOL)
	{
		if (aCurrentWave < 5 && !IsZombieTypePoolOnly(theZombieType))
		{
			return false;
		}
	}
	else if (IsZombieTypePoolOnly(theZombieType))
	{
		return false;
	}
	if (theZombieType == ZOMBIE_BOBSLED && !HasSnowSkating() && !mIceTimer[theRow])
	{
		return false;
	}
	if (theRow == 0 && !mApp->IsSurvivalMode())
	{
		if (theZombieType == ZombieType::ZOMBIE_GARGANTUAR || theZombieType == ZombieType::ZOMBIE_REDEYE_GARGANTUAR)
		{
			return false;
		}
	}
	if (theZombieType != ZombieType::ZOMBIE_DANCER || StageHasPool())
	{
		return true;
	}
	// Outside pool levels, dancer zombies need rows on both sides to summon backup dancers
	return RowCanHaveZombies(theRow - 1) && RowCanHaveZombies(theRow + 1);
}

int Board::PickRowForNewZombie(ZombieType theZombieType, bool theLandOnly)
{
	auto aCanSpawn = [&](int theRow)
	{
		return RowCanHaveZombieType(theRow, theZombieType) &&
			(!theLandOnly || mPlantRow[theRow] != PLANTROW_POOL);
	};
	// A rake that is attracting a zombie pulls the new zombie into its row
	GridItem* aRake = GetRake();
	if (aRake && aRake->mGridItemState == GridItemState::GRIDITEM_STATE_RAKE_ATTRACTING && aCanSpawn(aRake->mGridY))
	{
		aRake->mGridItemState = GridItemState::GRIDITEM_STATE_RAKE_WAITING;
		PvzpUpdateSmoothArrayPick(mRowPickingArray, MAX_GRID_SIZE_Y, aRake->mGridY);
		return aRake->mGridY;
	}

	const Plant* aGoldenSunflower = IsGoldenSunflowerAlive() ? mPlants.DataArrayTryToGet(mGoldenSunflowerId) : nullptr;
	for (int aRow = 0; aRow < MAX_GRID_SIZE_Y; aRow++)
	{
		if (!aCanSpawn(aRow))
		{
			mRowPickingArray[aRow].mWeight = 0;
		}
		else if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_PORTAL_COMBAT)
		{
			mRowPickingArray[aRow].mWeight = mChallenge->PortalCombatRowSpawnWeight(aRow);
		}
		else if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_INVISIGHOUL && mCurrentWave <= 3 && aRow == 5)
		{
			mRowPickingArray[aRow].mWeight = 0;
		}
		// lawn mower loss protection
		else
		{
			int aWavesMowered = mCurrentWave - mWaveRowGotLawnMowered[aRow];
			if (mApp->IsContinuousChallenge() && mCurrentWave == mNumWaves - 1)
			{
				aWavesMowered = 100;
			}

			if (aWavesMowered <= 1)
			{
				mRowPickingArray[aRow].mWeight = 0.01f;
			}
			else if (aWavesMowered <= 2)
			{
				mRowPickingArray[aRow].mWeight = 0.5f;
			}
			else
			{
				mRowPickingArray[aRow].mWeight = 1.0f;
			}
		}
		if (aGoldenSunflower && aGoldenSunflower->mRow == aRow)
			mRowPickingArray[aRow].mWeight *= 2.5f;
	}
	return PvzpPickFromSmoothArray(mRowPickingArray, MAX_GRID_SIZE_Y);
}

bool Board::CanAddBobSled()
{
	if (HasSnowSkating())
		return true;
	for (int aRow = 0; aRow < MAX_GRID_SIZE_Y; aRow++)
	{
		if (mIceTimer[aRow] > 0 && mIceMinX[aRow] < 700)
		{
			return true;
		}
	}
	return false;
}

bool Board::IsPuppeteerLanding(int col, int row)
{
	if (col < 0 || col >= MAX_GRID_SIZE_X || row < 0 || row >= MAX_GRID_SIZE_Y ||
		HasFullPool() || !RowCanHaveZombies(row) || mPlantRow[row] == PLANTROW_POOL ||
		WaterwayTrackIndexAt(col) >= 0 ||
		(mHasWaterwayMap && (row >= 5 || mWaterways.terrain[row][col] == TileTerrain::POOL)))
		return false;
	const auto tile = mGridSquareType[col][row];
	return tile == GRIDSQUARE_GRASS || tile == GRIDSQUARE_HIGH_GROUND;
}

Zombie* Board::SpawnPuppeteerBoss(int row, int col, unsigned long long generation, int bossHp, int puppetHp)
{
    const int maxBossHp = ActiveGameConfig::PuppeteerBossHp();
    const int maxPuppetHp = ActiveGameConfig::PuppeteerPuppetHp();
    if (bossHp < 0)
        bossHp = maxBossHp;
    if (puppetHp < 0)
        puppetHp = maxPuppetHp;
    if (mApp->mGameScene != SCENE_PLAYING || !IsPuppeteerLanding(col, row) ||
        bossHp <= 0 || bossHp > maxBossHp || puppetHp < 0 || puppetHp > maxPuppetHp ||
        (generation != 0 && !mApp->mRelay))
        return nullptr;
    for (auto* z : mZombies)
        if (!z->mDead)
            if (const auto* st = PuppeteerSideTable::TryGet(*z); st && st->boss == 1)
                return nullptr;
    if (!mZombies.HasCapacity(2) || !mApp->CanAddReanimations(2))
        return nullptr;
    Zombie::PreloadZombieResources(ZOMBIE_PUPPETEER);
    Zombie::PreloadZombieResources(ZOMBIE_PUPPET);
    auto* boss = AddUnboxedZombieInRow(ZOMBIE_PUPPETEER, row, Zombie::ZOMBIE_WAVE_PUPPETEER, false);
    if (!boss)
        return nullptr;
    auto& st = PuppeteerSideTable::GetOrCreate(*boss);
    st.boss = 1;
    st.network = generation != 0;
    st.generation = generation;
    boss->mBodyHealth = bossHp;
    boss->mBodyMaxHealth = maxBossHp;
    st.puppetHP = puppetHp;
    boss->mPosX = static_cast<float>(GridToPixelX(col, row));
    boss->mX = static_cast<int>(boss->mPosX);
    return boss;
}

Zombie* Board::AddZombieInRow(ZombieType theZombieType, int theRow, int theFromWave, bool theWalkingBobsled)
{
	if (HasBlindBoxMutator() && theFromWave >= 0 && theZombieType != ZOMBIE_BUNGEE &&
		theZombieType != ZOMBIE_TOMB_RAISER)
		return AddBlindBoxZombieInRow({theZombieType}, theRow, theFromWave);
	return AddUnboxedZombieInRow(theZombieType, theRow, theFromWave, theWalkingBobsled);
}

Zombie* Board::AddUnboxedZombieInRow(ZombieType theZombieType, int theRow, int theFromWave, bool theWalkingBobsled)
{
    if ((theZombieType == ZOMBIE_PUPPETEER || theZombieType == ZOMBIE_PUPPET) &&
        (!(mApp->mAugmentTestActive && theFromWave == Zombie::ZOMBIE_WAVE_DEBUG) &&
         theFromWave != Zombie::ZOMBIE_WAVE_PUPPETEER))
        return nullptr;
	const bool aFullTeam = theZombieType == ZOMBIE_BOBSLED && !theWalkingBobsled &&
		theFromWave != Zombie::ZOMBIE_WAVE_CUTSCENE && theFromWave != Zombie::ZOMBIE_WAVE_UI;
	// Keep the existing spare slot and reserve all riders before creating the leader.
	if (!mApp->CanAddReanimations(aFullTeam ? 8 : 2))
		return nullptr;
	if (mZombies.mSize + (aFullTeam ? 4U : 1U) >= mZombies.mMaxSize)
	{
		PvzpLogLn("Too many zombies!!");
		return nullptr;
	}

	if (theZombieType == ZombieType::ZOMBIE_YETI) {
		if (mApp->IsAdventureMode() && mLevel == 40 && theFromWave >= 0)
			ReportAchievement::GiveAchievement(mApp, Zombologist, true);
	}

	const bool aInitializeStats = (theFromWave != Zombie::ZOMBIE_WAVE_DEBUG || (mApp && mApp->mAugmentTestActive)) &&
		theFromWave != Zombie::ZOMBIE_WAVE_RELAY &&
		theFromWave != Zombie::ZOMBIE_WAVE_PUPPETEER;
	Zombie* aZombie = mZombies.DataArrayAlloc();
	aZombie->ZombieInitialize(theRow, theZombieType, !Rand(5), nullptr, theFromWave, theWalkingBobsled);
	if (aInitializeStats)
	{
		aZombie->StampLocalPersonalCorruption();
		aZombie->ApplyRelayStageBodyHealth();
		aZombie->InitializeEnemyHexes();
	}
	if (aFullTeam)
	{
		for (int _i = 0; _i < 3; _i++)
		{
			Zombie* aFollower = mZombies.DataArrayAlloc();
			aFollower->ZombieInitialize(theRow, ZombieType::ZOMBIE_BOBSLED, false, aZombie, theFromWave);
			if (aInitializeStats)
			{
				aFollower->StampLocalPersonalCorruption();
				aFollower->ApplyRelayStageBodyHealth();
				aFollower->InitializeEnemyHexes();
			}
		}
	}
	return aZombie;
}

Zombie* Board::AddBlindBoxZombieInRow(const ZombieSpawn& theSpawn, int theRow, int theFromWave)
{
	if (mZombies.mSize >= mZombies.mMaxSize - 1 || !mApp->CanAddReanimations(1))
		return nullptr;
	Zombie* aZombie = mZombies.DataArrayAlloc();
	aZombie->ZombieInitialize(theRow, ZombieType::ZOMBIE_NORMAL, !Rand(5), nullptr, theFromWave, false);
	if ((theFromWave != Zombie::ZOMBIE_WAVE_DEBUG || (mApp && mApp->mAugmentTestActive)) &&
		theFromWave != Zombie::ZOMBIE_WAVE_RELAY)
		aZombie->StampLocalPersonalCorruption();
	const int aSunEggChance = IsRelayScoreMode() ? 0 : ActiveGameConfig::Int("blind_box.sunEggChancePercent", 4, 0, 100);
	aZombie->ConvertToBlindBoxShell(theSpawn.kind, theSpawn.helm, theSpawn.extraHelm, theSpawn.shield, Rand(100) < aSunEggChance);
	return aZombie;
}

Zombie* Board::AddZombieInRow(const ZombieSpawn& theSpawn, int theRow, int theFromWave)
{
	if (HasBlindBoxMutator() && theFromWave >= 0 && theSpawn.kind != ZOMBIE_BUNGEE &&
		theSpawn.kind != ZOMBIE_TOMB_RAISER)
		return AddBlindBoxZombieInRow(theSpawn, theRow, theFromWave);
	auto* aZombie = AddZombieInRow(theSpawn.kind, theRow, theFromWave);
	if (aZombie && theSpawn.HasArmor())
	{
		aZombie->EquipLayeredArmor(theSpawn.helm, theSpawn.extraHelm, theSpawn.shield);
		aZombie->InitializeEnemyHexArmor();
	}
	return aZombie;
}

Zombie* Board::AddZombie(ZombieType theZombieType, int theFromWave)
{
	return AddZombieInRow(theZombieType, PickRowForNewZombie(theZombieType), theFromWave);
}

void Board::RemoveAllZombies()
{
	for (Zombie* aZombie : mZombies)
	{
		if (aZombie->mDead)
			continue;
		if (!aZombie->IsDeadOrDying())
		{
			aZombie->DieNoLoot();
		}
	}
}

void Board::RemoveZombiesForRepick()
{
	for (Zombie* aZombie : mZombies)
	{
		if (aZombie->mDead)
			continue;
		if (!aZombie->IsDeadOrDying() && aZombie->mMindControlled && aZombie->mPosX > 720)
		{
			aZombie->DieNoLoot();
		}
	}
}

void Board::RemoveCutsceneZombies()
{
	for (Zombie* aZombie : mZombies)
	{
		if (aZombie->mDead)
			continue;
		if (aZombie->mFromWave == Zombie::ZOMBIE_WAVE_CUTSCENE)
		{
			aZombie->DieNoLoot();
		}
	}
}

bool Board::IsIceAt(int theGridX, int theGridY)
{
	PVZP_ASSERT(theGridY >= 0 && theGridY < MAX_GRID_SIZE_Y);
	if (mHasWaterwayMap && IsPoolSquare(theGridX, theGridY))
		return false;
	if (theGridX < 0 || mIceTimer[theGridY] == 0 || mIceMinX[theGridY] > 750)
		return false;

	return theGridX >= PixelToGridXKeepOnBoard(mIceMinX[theGridY] + 12, 0) &&
		(theGridX >= MAX_GRID_SIZE_X || (mMeltedIceColumns[theGridY] & (1 << theGridX)) == 0);
}

void Board::MeltIceRow(int theRow)
{
	mIceTimer[theRow] = 0;
	mIceMinX[theRow] = BOARD_ICE_START;
	mMeltedIceColumns[theRow] = 0;
	if (auto* aParticle = mApp->ParticleTryToGet(mIceParticleID[theRow]))
		aParticle->ParticleSystemDie();
	mIceParticleID[theRow] = ParticleSystemID::PARTICLESYSTEMID_NULL;
}

PlantingReason Board::CanPlantAt(int theGridX, int theGridY, SeedType theSeedType, bool theCheckCobFootprint,
	const PlantsOnLawn* theMoveOccupants)
{
	if (theGridX < 0 || theGridX >= MAX_GRID_SIZE_X || theGridY < 0 || theGridY >= MAX_GRID_SIZE_Y)
	{
		return PlantingReason::PLANTING_NOT_HERE;
	}

	if (theGridY == 0 && mSnowReservationTicks > 0 && (mSnowAwaitingColumns & (1 << theGridX)))
		return PLANTING_NOT_HERE;
	if (GetGridItemAt(GRIDITEM_VASE_DROP, theGridX, theGridY))
		return PLANTING_NOT_HERE;
	if (GetActiveGroundArmorAt(theGridX, theGridY))
		return PLANTING_NOT_HERE;
	const int aTrack = WaterwayTrackIndexAt(theGridX);
	const bool onTrack = aTrack >= 0;
	if (onTrack)
	{
		const auto& track = mWaterwayTracks[aTrack];
		if (track.row != theGridY || track.Moving() || Plant::IsAquatic(theSeedType) ||
			theSeedType == SEED_FLOWERPOT || theSeedType == SEED_COBCANNON ||
			theSeedType == SEED_SPIKEWEED || theSeedType == SEED_SPIKEROCK ||
			theSeedType == SEED_POTATOMINE || theSeedType == SEED_GRAVEBUSTER)
			return PLANTING_NOT_HERE;
	}
	if (theSeedType == SEED_COBCANNON && !IsCobCannonCompressed() && WaterwayTrackIndexAt(theGridX + 1) >= 0)
		return PLANTING_NOT_HERE;
	PlantingReason aReason = mChallenge->CanPlantAt(theGridX, theGridY, theSeedType);
	if (aReason != PlantingReason::PLANTING_OK || Challenge::IsZombieSeedType(theSeedType))
	{
		return aReason;
	}

	PlantsOnLawn aPlantOnLawn;
	if (theMoveOccupants)
		aPlantOnLawn = *theMoveOccupants;
	else
		GetPlantsOnLawn(theGridX, theGridY, &aPlantOnLawn);
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
	{
		if (aPlantOnLawn.mUnderPlant || aPlantOnLawn.mPumpkinPlant || aPlantOnLawn.mFlyingPlant || aPlantOnLawn.mNormalPlant)
		{
			return PlantingReason::PLANTING_NOT_HERE;
		}
		if (mApp->mZenGarden->mGardenType == GARDEN_AQUARIUM && !Plant::IsAquatic(theSeedType))
		{
			return PlantingReason::PLANTING_NOT_ON_WATER;
		}
		if (theSeedType == SEED_COBCANNON && theCheckCobFootprint)
			return CanPlantAt(theGridX + 1, theGridY, theSeedType, false);

		return PlantingReason::PLANTING_OK;
	}

	GridItem* aGrave = GetGraveStoneAt(theGridX, theGridY);
	if (theSeedType == SeedType::SEED_GRAVEBUSTER)
	{
		if (aPlantOnLawn.mNormalPlant)
		{
			return PlantingReason::PLANTING_NOT_HERE;
		}
		if (!aGrave)
		{
			return PlantingReason::PLANTING_ONLY_ON_GRAVES;
		}
		if (aGrave->IsDestructibleGraveStone() && aGrave->mGridItemCounter < 100)
		{
			return PlantingReason::PLANTING_NOT_HERE;
		}
		return PlantingReason::PLANTING_OK;
	}
	if (theSeedType == SeedType::SEED_INSTANT_COFFEE)
	{
		if (aPlantOnLawn.mFlyingPlant)
		{
			return PlantingReason::PLANTING_NOT_HERE;
		}

		return CoffeeTargetAt(theGridX, theGridY) ? PLANTING_OK : PLANTING_NEEDS_SLEEPING;
	}
	if (aGrave)
	{
		return Plant::IsFlying(theSeedType) ? PlantingReason::PLANTING_OK : PlantingReason::PLANTING_NOT_ON_GRAVE;
	}

	Plant* aUnderPlant = aPlantOnLawn.mUnderPlant;
	bool aHasLilypad, aHasFlowerPot;
	if (!aUnderPlant || aUnderPlant->mOnBungeeState == PlantOnBungeeState::GETTING_GRABBED_BY_BUNGEE)
	{
		aHasLilypad = false;
		aHasFlowerPot = false;
	}
	else
	{
		aHasLilypad = aUnderPlant->mSeedType == SeedType::SEED_LILYPAD;
		aHasFlowerPot = aUnderPlant->mSeedType == SeedType::SEED_FLOWERPOT;
	}
	if (GetCraterAt(theGridX, theGridY))
	{
		return PlantingReason::PLANTING_NOT_ON_CRATER;
	}
	if (GetScaryPotAt(theGridX, theGridY) || IsIceAt(theGridX, theGridY))
	{
		return PlantingReason::PLANTING_NOT_HERE;
	}
	GridSquareType aGridSquare = mGridSquareType[theGridX][theGridY];
	if (aGridSquare == GridSquareType::GRIDSQUARE_DIRT || aGridSquare == GridSquareType::GRIDSQUARE_NONE)
	{
		return PlantingReason::PLANTING_NOT_HERE;
	}
	Plant* aNormalPlant = aPlantOnLawn.mNormalPlant;
	if (Weather::Enabled(*this) && Weather::ForbiddenAquatic(theSeedType, aGridSquare == GRIDSQUARE_ICE, aHasFlowerPot))
		return PLANTING_NOT_HERE;
	if (Weather::NeedsPot(theSeedType, aGridSquare == GRIDSQUARE_ICE, aHasFlowerPot))
		return PLANTING_NEEDS_POT;
	if (theSeedType == SeedType::SEED_LILYPAD || theSeedType == SeedType::SEED_TANGLEKELP || theSeedType == SeedType::SEED_SEASHROOM)
	{
		if (!IsPoolSquare(theGridX, theGridY) && !(aGridSquare == GRIDSQUARE_ICE && aHasFlowerPot && theSeedType != SEED_LILYPAD))
		{
			return PlantingReason::PLANTING_ONLY_IN_POOL;
		}

		return (aNormalPlant || (aUnderPlant && aGridSquare != GRIDSQUARE_ICE)) ? PlantingReason::PLANTING_NOT_HERE : PlantingReason::PLANTING_OK;
	}
	if (Plant::IsFlying(theSeedType))
	{
		return aPlantOnLawn.mFlyingPlant ? PlantingReason::PLANTING_NOT_HERE : PlantingReason::PLANTING_OK;
	}
	if (theSeedType == SeedType::SEED_SPIKEWEED || theSeedType == SeedType::SEED_SPIKEROCK)
	{
		if (aGridSquare == GridSquareType::GRIDSQUARE_POOL || StageHasRoof() || aUnderPlant)
		{
			return PlantingReason::PLANTING_NEEDS_GROUND;
		}
	}
	// non-aquatic plants need a lily pad on water, but a pumpkin shell may go on a cattail
	Plant* aPumpkinPlant = aPlantOnLawn.mPumpkinPlant;
	if (aGridSquare == GridSquareType::GRIDSQUARE_POOL && !onTrack && !aHasLilypad && theSeedType != SEED_SOLAR_SAGE && theSeedType != SeedType::SEED_CATTAIL)
	{
		if (!aNormalPlant || aNormalPlant->mSeedType != SeedType::SEED_CATTAIL || theSeedType != SeedType::SEED_PUMPKINSHELL)
		{
			return PlantingReason::PLANTING_NOT_ON_WATER;
		}
	}
	if (theSeedType == SeedType::SEED_FLOWERPOT)
	{
		return (aNormalPlant || aUnderPlant || aPumpkinPlant) ? PlantingReason::PLANTING_NOT_HERE : PlantingReason::PLANTING_OK;
	}
	if (StageHasRoof() && !aHasFlowerPot)
	{
		return PlantingReason::PLANTING_NEEDS_POT;
	}
	bool aAidPurchased = mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_FIRSTAID] > 0;
	if (theSeedType == SeedType::SEED_PUMPKINSHELL)
	{
		if (aNormalPlant && aNormalPlant->mSeedType == SeedType::SEED_COBCANNON)
		{
			return PlantingReason::PLANTING_NOT_HERE;
		}
		if (!aPumpkinPlant)
		{
			return PlantingReason::PLANTING_OK;
		}
		// wall-nut first aid on a damaged pumpkin
		if (aAidPurchased && aPumpkinPlant->mPlantHealth < aPumpkinPlant->mPlantMaxHealth * 2 / 3 &&
			aPumpkinPlant->mSeedType == SeedType::SEED_PUMPKINSHELL && aPumpkinPlant->mOnBungeeState != PlantOnBungeeState::GETTING_GRABBED_BY_BUNGEE)
		{
			return PlantingReason::PLANTING_OK;
		}

		return PlantingReason::PLANTING_NOT_HERE;
	}
	if (aHasLilypad && theSeedType == SeedType::SEED_POTATOMINE)
	{
		return PlantingReason::PLANTING_ONLY_ON_GROUND;
	}

	if (aUnderPlant && aUnderPlant->mSeedType == SEED_IMITATER)
		return PlantingReason::PLANTING_NOT_HERE;

	if (theSeedType == SEED_COBCANNON)
	{
		if (aNormalPlant || aPumpkinPlant)
			return PlantingReason::PLANTING_NOT_HERE;
		if (!theCheckCobFootprint || IsCobCannonCompressed())
			return PlantingReason::PLANTING_OK;
		const auto aRightReason = CanPlantAt(theGridX + 1, theGridY, theSeedType, false);
		if (aRightReason != PlantingReason::PLANTING_OK)
			return aRightReason;
		return aHasFlowerPot == (GetFlowerPotAt(theGridX + 1, theGridY) != nullptr)
			? PlantingReason::PLANTING_OK : PlantingReason::PLANTING_NOT_HERE;
	}

	if (aNormalPlant)
	{
		if (aNormalPlant->IsUpgradableTo(theSeedType) && aNormalPlant->mOnBungeeState != PlantOnBungeeState::GETTING_GRABBED_BY_BUNGEE)
		{
			return PlantingReason::PLANTING_OK;
		}
		if (Plant::IsUpgrade(theSeedType))
		{
			return PlantingReason::PLANTING_NEEDS_UPGRADE;
		}

		// wall-nut first aid
		if ((theSeedType == SeedType::SEED_WALLNUT || theSeedType == SeedType::SEED_TALLNUT) && aAidPurchased)
		{
			if (aNormalPlant->mPlantHealth < aNormalPlant->mPlantMaxHealth * 2 / 3 &&
				aNormalPlant->mSeedType == theSeedType && aNormalPlant->mOnBungeeState != PlantOnBungeeState::GETTING_GRABBED_BY_BUNGEE)
			{
				return PlantingReason::PLANTING_OK;
			}
		}

		return PlantingReason::PLANTING_NOT_HERE;
	}

	// the easy planting cheat skips the upgrade requirement
	if (!theMoveOccupants && !mApp->mEasyPlantingCheat && !mApp->UsesRelayCombatRules() && Plant::IsUpgrade(theSeedType))
	{
		return PlantingReason::PLANTING_NEEDS_UPGRADE;
	}
	return PlantingReason::PLANTING_OK;
}

bool Board::HasSuperGlove() const
{
	return mShowShovel &&
		mApp->GetRelayPerks().HasEffect(RelayPerkEffect::SuperGlove, SEED_NONE);
}

Point Board::SuperGloveTarget(int theX, int theY)
{
	if (theX < LAWN_XMIN || theX >= LAWN_XMIN + LAWN_TILE_WIDTH * MAX_GRID_SIZE_X)
		return Point(-1, -1);
	const int aCol = PixelToGridX(theX, theY);
	const bool aPool = StageHasPool();
	const int aRows = aPool ? MAX_GRID_SIZE_Y : MAX_GRID_SIZE_Y - 1;
	const int aTileHeight = aPool || StageHasRoof() ? 85 : 100;
	for (int aRow = aRows - 1; aRow >= 0; --aRow)
	{
		const int aTop = GridToPixelY(aCol, aRow);
		if (theY >= aTop && theY < aTop + aTileHeight)
			return Point(aCol, aRow);
	}
	return Point(-1, -1);
}

bool Board::HasWaterwayTracks() const
{
	if (mApp->mAugmentTestActive)
		return mApp->mAugmentTest.stage == AugmentTestStage::WaterwayTracks;
	return mApp->mGameMode == GAMEMODE_CHALLENGE_WATERWAY_TRACKS ||
		(mApp->IsRelayRoomMatch() && mApp->mRelay->GetRoom().hasStage &&
			mApp->mRelay->GetRoom().stage.activeMutatorId == "waterway_tracks");
}

bool Board::HasWaterwayLockedLilyPad() const
{
	return HasWaterwayTracks() && WaterwayTracks::LockLilyPadSlot4();
}

int Board::WaterwayTrackIndexAt(int theCol) const
{
	if (!HasWaterwayTracks())
		return -1;
	const int index = theCol - WaterwayTracks::TrackCol();
	return index >= 0 && index < WaterwayTracks::TrackCount ? index : -1;
}

bool Board::IsWaterwayPlantMoving(const Plant* thePlant) const
{
	const int index = WaterwayTrackIndexAt(thePlant->mPlantCol);
	if (index < 0)
		return false;
	const auto& track = mWaterwayTracks[index];
	const auto seed = thePlant->mSeedType == SEED_IMITATER ? thePlant->mImitaterType : thePlant->mSeedType;
	return track.Moving() && track.row == thePlant->mRow && !IsTrackInstantPlant(seed);
}

RelayCoop::Result Board::LockWaterwayTrack(int theTrack, int theSeat)
{
	using namespace RelayCoop;
	if (!HasWaterwayTracks() || theTrack < 0 || theTrack >= WaterwayTracks::TrackCount)
		return Result::InvalidTarget;
	if (!CanInteractWithBoardButtons(false) || mApp->mGameScene != SCENE_PLAYING || mLevelComplete ||
		HasLevelAwardDropped() || IsRelayStageClear())
		return Result::StalePhase;
	auto& track = mWaterwayTracks[theTrack];
	if (track.Moving() || track.cooldown > 0)
		return Result::ToolCoolingDown;
	const uint64_t now = SDL_GetTicks();
	if (track.lockOwnerSeat != 0 && now < track.lockExpireTimer)
	{
		if (track.lockOwnerSeat == theSeat)
			return Result::Applied;
		if (track.lockFrame != mMainCounter || track.lockOwnerSeat < theSeat)
			return Result::WrongOwner;
	}
	track.lockOwnerSeat = theSeat;
	track.lockExpireTimer = now + WaterwayTracks::LockMs;
	track.lockFrame = mMainCounter;
	track.pendingRow = -1;
	return Result::Applied;
}

RelayCoop::Result Board::QueueWaterwayMove(WaterwayTracks::CartMoveCmd theCmd)
{
	using namespace RelayCoop;
	if (theCmd.targetRow < 0 || theCmd.targetRow >= WaterwayTracks::RowCount)
		return Result::InvalidTarget;
	const auto result = LockWaterwayTrack(theCmd.trackId, theCmd.seatId);
	if (result == Result::Applied)
		mWaterwayTracks[theCmd.trackId].pendingRow = theCmd.targetRow;
	return result;
}

void Board::ReleaseWaterwayTracks(int theSeat)
{
	for (auto& track : mWaterwayTracks)
	{
		if (track.lockOwnerSeat != theSeat)
			continue;
		track.lockOwnerSeat = 0;
		track.lockExpireTimer = 0;
		track.pendingRow = -1;
	}
	if (theSeat == 1)
	{
		mWaterwayDragTrack = -1;
		mWaterwayPreviewRow = -1;
	}
}

static bool PlantLocksWaterwayTrack(Plant* thePlant)
{
	return thePlant && (SolarSageSideTable::Locked(thePlant->mSeedType, thePlant->mState) || thePlant->mOnBungeeState != PlantOnBungeeState::NOT_ON_BUNGEE ||
		thePlant->IsSquashInvulnerable() || thePlant->mState == STATE_CHOMPER_BITING ||
		thePlant->mState == STATE_CHOMPER_BITING_GOT_ONE || thePlant->mState == STATE_CHOMPER_SWALLOWING);
}

void Board::UpdateWaterwayTracks()
{
	if (!HasWaterwayTracks() || mPaused || mApp->mGameScene != SCENE_PLAYING)
		return;
	for (int index = 0; index < WaterwayTracks::TrackCount; ++index)
	{
		auto& track = mWaterwayTracks[index];
		const int col = WaterwayTracks::TrackCol() + index;
		if (track.lockOwnerSeat != 0 && SDL_GetTicks() >= track.lockExpireTimer)
		{
			track.lockOwnerSeat = 0;
			track.pendingRow = -1;
			if (mWaterwayDragTrack == index)
				mWaterwayDragTrack = mWaterwayPreviewRow = -1;
		}
		if (track.cooldown > 0)
			--track.cooldown;
		PlantsOnLawn occupants;
		GetPlantsOnLawn(col, track.row, &occupants);
		if (track.pendingRow >= 0)
		{
			bool locked = false;
			for (Plant* plant : mPlants)
				if (!plant->mDead && plant->mPlantCol == col && plant->mStartRow == track.row &&
					PlantLocksWaterwayTrack(plant))
				{
					locked = true;
					break;
				}
			if (track.pendingRow != track.row && !locked)
			{
				track.moveOwnerSeat = track.lockOwnerSeat;
				track.targetRow = track.pendingRow;
				track.speed = 2;
				for (Zombie* zombie : mZombies)
					if (!zombie->mDead && zombie->mRow == track.row && zombie->mIsEating &&
						(occupants.mNormalPlant || occupants.mPumpkinPlant))
					{
						auto* prey = zombie->FindPlantTarget(ATTACKTYPE_CHEW);
						if (prey && (prey == occupants.mNormalPlant || prey == occupants.mPumpkinPlant))
						{
							track.speed = 1;
							break;
						}
					}
			}
			track.lockOwnerSeat = 0;
			track.pendingRow = -1;
		}
		if (!track.Moving())
			continue;
		const int oldRow = track.row;
		const int goal = track.targetRow * WaterwayTracks::CellUnits;
		track.position += std::clamp(goal - track.position, -track.speed, track.speed);
		track.row = (track.position + WaterwayTracks::CellUnits / 2) / WaterwayTracks::CellUnits;
		const int y = GridToPixelY(col, 0) +
			track.position * LawnEnvironment::GridRowHeight(false, false) / WaterwayTracks::CellUnits;
		// Occupancy queries use plants' row and column. Change the full stack before any query or effect.
		const std::array stack{occupants.mNormalPlant, occupants.mPumpkinPlant, occupants.mFlyingPlant};
		std::array<int, stack.size()> previousY{};
		for (size_t i = 0; i < stack.size(); ++i)
		{
			Plant* plant = stack[i];
			if (!plant)
				continue;
			previousY[i] = plant->mY;
			plant->mRow = plant->mStartRow = track.row;
			plant->mY = y;
		}
		for (size_t i = 0; i < stack.size(); ++i)
		{
			Plant* plant = stack[i];
			if (!plant)
				continue;
			const int dy = y - previousY[i];
			const int oldOrder = plant->mRenderOrder;
			plant->mRenderOrder = plant->CalcRenderOrder();
			if (auto* sleep = mApp->ReanimationTryToGet(plant->mSleepingReanimID))
			{
				sleep->mOverlayMatrix.m12 += dy;
				sleep->mRenderOrder += plant->mRenderOrder - oldOrder;
			}
			if (plant->mSeedType == SEED_PLANTERN)
				if (auto* light = mApp->ParticleTryToGet(plant->mParticleID))
					light->SystemMove(plant->mX + 40.0f, y + 40.0f);
			if (oldRow != track.row && plant->mSeedType == SEED_THREEPEATER)
			{
				plant->mThreepeaterLaneMask = 0;
				plant->mBurstShotsRemaining = 0;
				plant->mShootingCounter = 0;
			}
			plant->UpdateReanim(false);
		}
		if (oldRow != track.row)
		{
			RefreshPumpkinAuraAt(col, oldRow);
			RefreshPumpkinAuraAt(col, track.row);
			RefreshLilypadAurasAround(col, oldRow);
			RefreshLilypadAurasAround(col, track.row);
			RefreshPlanternAuras();
		}
		if (!track.Moving())
		{
			track.cooldown = WaterwayTracks::CooldownTicks;
			track.moveOwnerSeat = 0;
		}
	}
}

void Board::DrawWaterwayTracks(Graphics* g)
{
	WaterwayTracks::Visuals visuals;
	for (int index = 0; index < WaterwayTracks::TrackCount; ++index)
	{
		const auto& track = mWaterwayTracks[index];
		visuals[index] = {track.position, track.moveOwnerSeat ? track.moveOwnerSeat : track.lockOwnerSeat};
	}
	DrawWaterwayTrackLayout(g, visuals);
	if (mWaterwayDragTrack >= 0 && mWaterwayDragTrack < WaterwayTracks::TrackCount && mWaterwayPreviewRow >= 0)
		DrawWaterwayTrackPreview(g, mWaterwayDragTrack, mWaterwayPreviewRow, 1);
}

void Board::DrawWaterwayTrackPreview(Graphics* g, int theTrack, int theRow, int theSeat)
{
	if (theTrack < 0 || theTrack >= WaterwayTracks::TrackCount)
		return;
	g->SetColor(theSeat == 1 ? Color(79, 183, 255, 115) : Color(250, 149, 60, 115));
	g->FillRect(LAWN_XMIN + (WaterwayTracks::TrackCol() + theTrack) * LAWN_TILE_WIDTH + 6,
		LAWN_YMIN + theRow * LawnEnvironment::GridRowHeight(false, false) + 25, 68, 65);
}

void Board::DrawWaterwayTrackLayout(Graphics* g, const WaterwayTracks::Visuals& theTracks)
{
	const int baseCol = WaterwayTracks::TrackCol();
	for (int index = 0; index < WaterwayTracks::TrackCount; ++index)
	{
		const auto& track = theTracks[index];
		const int col = baseCol + index;
		const int x = LAWN_XMIN + col * LAWN_TILE_WIDTH;
		const int top = LAWN_YMIN;
		const int height = LawnEnvironment::GridRowHeight(false, false);
		for (int row = 0; row < WaterwayTracks::RowCount; ++row)
		{
			const int y = top + row * height;
			const bool water = WaterwayTracks::Map[row][col] != 0;
			g->SetColor(water ? Color(126, 89, 54) : Color(81, 86, 76));
			for (int step = 8; step < height; step += 16)
				g->FillRect(x + 22, y + step, 36, 5);
			g->SetColor(water ? Color(198, 159, 95) : Color(157, 160, 149));
			g->FillRect(x + 27, y, 4, height);
			g->FillRect(x + 49, y, 4, height);
		}
		const int y = top + track.position * height / WaterwayTracks::CellUnits + 25;
		const int owner = track.owner;
		const Color border = owner == 1 ? Color(70, 164, 249) :
			owner == 2 ? Color(250, 149, 60) : Color(192, 162, 100);
		g->SetColor(Color(93, 66, 41));
		g->FillRect(x + 6, y, 68, 65);
		g->SetColor(border);
		g->DrawRect(x + 6, y, 68, 65);
		g->DrawRect(x + 8, y + 2, 64, 61);
		if (owner)
			PvzpDrawString(g, owner == 1 ? "1P" : "2P", x + 66, y + 14, FONT_DWARVENTODCRAFT12, border, DS_ALIGN_RIGHT);
	}
}

bool Board::MoveSuperGloveStack(Plant* theAnchor, int theCol, int theRow, bool thePreview, bool thePrototypePull)
{
	if ((thePrototypePull ? false : (!HasSuperGlove() || mSuperGloveCooldown > 0)) || !theAnchor || theAnchor->NotOnGround() || theAnchor->mPlantHealth <= 0)
		return false;

	const int anOldCol = theAnchor->mPlantCol;
	const int anOldRow = theAnchor->mRow;
	const int aWidth = theAnchor->mSeedType == SEED_COBCANNON && !IsCobCannonCompressed() ? 2 : 1;
	if (HasWaterwayTracks())
	{
		for (int i = 0; i < aWidth; ++i)
			if (WaterwayTrackIndexAt(anOldCol + i) >= 0 || WaterwayTrackIndexAt(theCol + i) >= 0)
				return false;
	}
	if (theCol < 0 || theCol + aWidth > MAX_GRID_SIZE_X || theRow < 0 || theRow >= MAX_GRID_SIZE_Y)
		return false;

	constexpr auto aLayers = std::array{
		&PlantsOnLawn::mUnderPlant, &PlantsOnLawn::mNormalPlant,
		&PlantsOnLawn::mPumpkinPlant, &PlantsOnLawn::mFlyingPlant
	};
	std::array<PlantsOnLawn, 2> aSource{};
	std::array<Plant*, 8> aPlants{};
	size_t aCount = 0;
	for (int i = 0; i < aWidth; ++i)
	{
		GetPlantsOnLawn(anOldCol + i, anOldRow, &aSource[i]);
		if (!thePrototypePull && (aWidth == 2 || aSource[i].mNormalPlant || aSource[i].mPumpkinPlant))
			aSource[i].mUnderPlant = nullptr;
		for (auto aLayer : aLayers)
		{
			Plant* aPlant = aSource[i].*aLayer;
			if (!aPlant || (i > 0 && aPlant == theAnchor))
				continue;
			if (aPlant->mPlantHealth <= 0 || aPlant->mOnBungeeState != PlantOnBungeeState::NOT_ON_BUNGEE ||
				aPlant->mState == STATE_DOINGSPECIAL || aPlant->IsSquashInvulnerable() ||
				aPlant->mState == STATE_TANGLEKELP_GRABBING || aPlant->mState == STATE_GRAVEBUSTER_LANDING ||
				aPlant->mState == STATE_GRAVEBUSTER_EATING || aPlant == aSource[i].mFlyingPlant ||
				IsGoldenSunflower(aPlant) || IsGoldenFlowerPot(aPlant))
				return false;
			aPlants[aCount++] = aPlant;
		}
	}
	const auto aStack = std::span(aPlants).first(aCount);
	if (std::ranges::find(aStack, theAnchor) == aStack.end())
		return false;
	if (anOldCol == theCol && anOldRow == theRow)
		return true;

	std::array<PlantsOnLawn, 2> aDestination{};
	for (int i = 0; i < aWidth; ++i)
	{
		PlantsOnLawn& aTile = aDestination[i];
		GetPlantsOnLawn(theCol + i, theRow, &aTile, aStack);
		if (aTile.mFlyingPlant)
			return false;
		for (auto aLayer : aLayers)
		{
			Plant* aPlant = aSource[i].*aLayer;
			if (!aPlant)
				continue;
			const auto aSeed = aPlant->mSeedType == SEED_IMITATER ? aPlant->mImitaterType : aPlant->mSeedType;
			if (aTile.*aLayer || (Plant::IsAquatic(aSeed) && !IsPoolSquare(theCol + i, theRow)) ||
				CanPlantAt(theCol + i, theRow, aSeed, false, &aTile) != PLANTING_OK)
				return false;
			aTile.*aLayer = aPlant;
		}
	}
	if (aWidth == 2)
	{
		const auto hasPot = [](const PlantsOnLawn& theTile) {
			return theTile.mUnderPlant && theTile.mUnderPlant->mSeedType == SEED_FLOWERPOT;
		};
		if (hasPot(aDestination[0]) != hasPot(aDestination[1]))
			return false;
	}
	if (thePreview)
		return true;

	for (Plant* aPlant : aStack)
	{
		const int anOldX = aPlant->mX;
		const int anOldY = aPlant->mY;
		const int anOldOrder = aPlant->mRenderOrder;
		aPlant->mPlantCol += theCol - anOldCol;
		aPlant->mRow = aPlant->mStartRow = theRow;
		aPlant->mX = GridToPixelX(aPlant->mPlantCol, theRow);
		aPlant->mY = GridToPixelY(aPlant->mPlantCol, theRow);
		aPlant->mRenderOrder = aPlant->CalcRenderOrder();
		if (auto* aSleep = mApp->ReanimationTryToGet(aPlant->mSleepingReanimID))
		{
			aSleep->mOverlayMatrix.m02 += aPlant->mX - anOldX;
			aSleep->mOverlayMatrix.m12 += aPlant->mY - anOldY;
			aSleep->mRenderOrder += aPlant->mRenderOrder - anOldOrder;
		}
		if (aPlant->mSeedType == SEED_PLANTERN)
		{
			if (auto* aLight = mApp->ParticleTryToGet(aPlant->mParticleID))
				aLight->SystemMove(aPlant->mX + 40.0f, aPlant->mY + 40.0f);
		}
		if (aPlant->mSeedType == SEED_THREEPEATER && anOldRow != theRow)
		{
			aPlant->mThreepeaterLaneMask = 0;
			aPlant->mBurstShotsRemaining = 0;
			aPlant->mShootingCounter = 0;
		}
		if (MeteorShowerSideTable::IsEligibleLobber(aPlant->mSeedType) && anOldRow != theRow)
			MeteorShowerSideTable::ClearPendingBarrage(this, static_cast<PlantID>(mPlants.DataArrayGetID(aPlant)));
	}
	for (int i = 0; i < aWidth; ++i)
	{
		RefreshFlowerPotAt(anOldCol + i, anOldRow);
		RefreshFlowerPotAt(theCol + i, theRow);
		RefreshPumpkinAuraAt(anOldCol + i, anOldRow);
		RefreshPumpkinAuraAt(theCol + i, theRow);
	}
	RefreshLilypadAurasAround(anOldCol, anOldRow);
	RefreshLilypadAurasAround(theCol, theRow);
	RefreshPlanternAuras();
	for (Plant* aPlant : aStack)
		aPlant->UpdateReanim(false);
	if (!thePrototypePull)
		mSuperGloveCooldown = IsRelayScorePrep() ? 0 : SuperGloveCooldownTicks();
	return true;
}

namespace
{
int HitRelayPortrait(Board& board, const RelayClient& relay, int x, int y);
Board::SpectatorGiftBankLayout GiftBank(Board& board);
}

void Board::UpdateCursor(const HitResult* theHitResult)
{
	int aMouseX = mApp->mWidgetManager->mLastMouseX - mX;
	int aMouseY = mApp->mWidgetManager->mLastMouseY - mY;
	bool aShowFinger = false;
	bool aShowDrag = false;
	bool aHideCursor = false;

	if (mApp->mSeedChooserScreen && mApp->mSeedChooserScreen->Contains(aMouseX + mX, aMouseY + mY))
		return;

	if (mApp->GetDialogCount() > 0)
		return;

	if (HasBattleAugmentButton())
	{
		if (mRelayAugmentPage >= 0)
		{
			if (Chat::IsOpen() || Chat::Captured() || Chat::Hit(*this, aMouseX + mX, aMouseY + mY))
			{
				mApp->SetCursor(CURSOR_POINTER);
				return;
			}
			const bool hand = RelayHexOverviewUi::HandleMouseMove(*mApp, this, aMouseX, aMouseY);
			mApp->SetCursor(hand ? CURSOR_HAND : CURSOR_POINTER);
			return;
		}
		if (RelayAugmentsContains(mRelayAugmentPage, aMouseX, aMouseY))
		{
			mApp->SetCursor(CURSOR_HAND);
			return;
		}
	}

	if (LawnWeatherHud::IsBadgeHovered(this, aMouseX, aMouseY))
	{
		mApp->SetCursor(CURSOR_HAND);
		return;
	}

	if (RelayQuickSunHud::IsArmed(this))
	{
		const int p = mApp->mRelay ? HitRelayPortrait(*this, *mApp->mRelay, aMouseX, aMouseY) : -1;
		const bool validTarget = p >= 0 && mApp->mRelay &&
			static_cast<size_t>(p) < mApp->mRelay->Teammates().size() &&
			RelayQuickSunHud::IsValidBoardTarget(*this, *mApp->mRelay, mApp->mRelay->Teammates()[p].seat);
		mApp->SetCursor(validTarget ? CURSOR_HAND : Sexy::CURSOR_POINTER);
		return;
	}

	if (mApp->mRelay && mApp->mRelay->SpectatorTarget())
	{
		HitResult aPacketHit;
		const auto aBank = GiftBank(*this);
		const bool aCanQuickSun = aBank.pitch > 0 && aBank.sun.Contains(aMouseX, aMouseY) &&
			RelayQuickSunHud::CanArmBoard(*this, *mApp->mRelay) == RelayQuickSunHud::ArmResult::Armed;
		const bool aCanGift = mSpectatorGiftSlot >= 0 || aCanQuickSun || (GiftBankHit(aMouseX, aMouseY, &aPacketHit) &&
			mApp->mRelay->CanGiftPlant(*this, mApp->mRelay->SpectatorTarget(),
				static_cast<SeedPacket*>(aPacketHit.mObject)->mIndex));
		mApp->SetCursor(aCanGift ? CURSOR_HAND : Sexy::CURSOR_POINTER);
		return;
	}

	if (mPaused || mBoardFadeOutCounter >= 0 || mTimeStopCounter > 0 || mApp->mGameScene == GameScenes::SCENE_ZOMBIES_WON)
	{
		mApp->SetCursor(Sexy::CURSOR_POINTER);
		return;
	}

	HitResult aLocalHitResult;
	if (theHitResult == nullptr)
	{
		MouseHitTest(aMouseX, aMouseY, &aLocalHitResult);
		theHitResult = &aLocalHitResult;
	}
	switch (theHitResult->mObjectType)
	{
	case GameObjectType::OBJECT_TYPE_MENU_BUTTON:
	case GameObjectType::OBJECT_TYPE_STORE_BUTTON:
	case GameObjectType::OBJECT_TYPE_SHOVEL:
	case GameObjectType::OBJECT_TYPE_WATERING_CAN:
	case GameObjectType::OBJECT_TYPE_FERTILIZER:
	case GameObjectType::OBJECT_TYPE_BUG_SPRAY:
	case GameObjectType::OBJECT_TYPE_PHONOGRAPH:
	case GameObjectType::OBJECT_TYPE_CHOCOLATE:
	case GameObjectType::OBJECT_TYPE_GLOVE:
	case GameObjectType::OBJECT_TYPE_MONEY_SIGN:
	case GameObjectType::OBJECT_TYPE_NEXT_GARDEN:
	case GameObjectType::OBJECT_TYPE_WHEELBARROW:
	case GameObjectType::OBJECT_TYPE_SLOT_MACHINE_HANDLE:
	case GameObjectType::OBJECT_TYPE_TREE_FOOD:
	case GameObjectType::OBJECT_TYPE_STINKY:
	case GameObjectType::OBJECT_TYPE_TREE_OF_WISDOM:
	case GameObjectType::OBJECT_TYPE_COIN:
	case GameObjectType::OBJECT_TYPE_PROJECTILE:
		aShowFinger = true;
		break;

	case GameObjectType::OBJECT_TYPE_SEEDPACKET:
		aShowFinger = ((SeedPacket*)theHitResult->mObject)->CanPickUp();
		break;

	case GameObjectType::OBJECT_TYPE_SCARY_POT:
		if (mCursorObject->mCursorType == CursorType::CURSOR_TYPE_NORMAL)
		{
			aShowFinger = true;
		}
		else if (mCursorObject->mCursorType == CursorType::CURSOR_TYPE_HAMMER)
		{
			aHideCursor = true;
		}
		break;

	case GameObjectType::OBJECT_TYPE_PLANT:
		if ((mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED || mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED_TWIST) && !HasLevelAwardDropped())
		{
			aShowFinger = true;
		}
		if (static_cast<Plant*>(theHitResult->mObject)->CanAimCobCannon())
		{
			aShowFinger = true;
		}
		break;

	default:
		if (mCursorObject->mCursorType == CursorType::CURSOR_TYPE_HAMMER)
		{
			aHideCursor = true;
		}
		else if (mApp->mRelay && !mApp->mRelay->SpectatorTarget() &&
			RelayQuickSunHud::BoardOwnTopSunRect(*this).Contains(aMouseX, aMouseY) &&
			RelayQuickSunHud::CanArmBoard(*this, *mApp->mRelay) == RelayQuickSunHud::ArmResult::Armed)
		{
			aShowFinger = true;
		}
		break;
	}

	if (mChallenge->mBeghouledMouseCapture || aShowDrag)
	{
		mApp->SetCursor(Sexy::CURSOR_DRAGGING);
	}
	else if (aShowFinger)
	{
		mApp->SetCursor(Sexy::CURSOR_HAND);
	}
	else if (aHideCursor)
	{
		mApp->SetCursor(Sexy::CURSOR_NONE);
	}
	else
	{
		mApp->SetCursor(Sexy::CURSOR_POINTER);
	}
}

void Board::TrySwipeCollectCoin(int x, int y)
{
	if (!CanHoverCollectCoinAt(x, y))
		return;

	Coin* aTopCoin = nullptr;
	int aBestOrder = std::numeric_limits<int>::min();
	for (Coin* aCoin : mCoins)
	{
		if (aCoin->mDead || !aCoin->mVisible || aCoin->mIsBeingCollected ||
			aCoin->mVisualOnlyNoCredit || (!aCoin->IsSun() && !aCoin->IsMoney()))
			continue;
		HitResult aHit{};
		if (aCoin->MouseHitTest(x, y, &aHit) && aCoin->mRenderOrder >= aBestOrder)
		{
			aBestOrder = aCoin->mRenderOrder;
			aTopCoin = aCoin;
		}
	}
	if (aTopCoin)
	{
		aTopCoin->PlayCollectSound();
		aTopCoin->Collect();
	}
}

void Board::MouseMove(int x, int y)
{
	Widget::MouseMove(x, y);
	if (PlantStatusView::IsBoardDetailPanelOpen(*this))
	{
		PlantStatusView::HandleBoardDetailMouseMove(*this, x, y);
#ifndef __ANDROID__
		TrySwipeCollectCoin(x, y);
#endif
		return;
	}
	if (HasBattleAugmentButton() && mRelayAugmentPage >= 0 && !mApp->HasVisibleDialog())
	{
		ClearPlantInfoHover();
		if (Chat::Captured() || Chat::Hit(*this, x + mX, y + mY))
		{
			mApp->SetCursor(CURSOR_POINTER);
			return;
		}
		const bool hand = RelayHexOverviewUi::HandleMouseMove(*mApp, this, x, y);
		mApp->SetCursor(hand ? CURSOR_HAND : CURSOR_POINTER);
#ifndef __ANDROID__
		TrySwipeCollectCoin(x, y);
#endif
		return;
	}
	PlantStatusView::HandleBoardMouseMove(*this, x, y);
	LawnWeatherHud::HandleMouseMove(this, x, y,
		mWidgetManager && mWidgetManager->mMouseIn && mApp->mActive && !mWidgetManager->mDownButtons);
#ifndef __ANDROID__
	TrySwipeCollectCoin(x, y);
#endif
	if (IsPointBlockedByTopHud(x, y))
		return;
#ifndef __ANDROID__
	mInfoX = x;
	mInfoY = y;
	mInfoPointerValid = mWidgetManager && mWidgetManager->mMouseIn && mApp->mActive && !mWidgetManager->mDownButtons;
#endif
	if (mChallenge && (!mApp->mRelay || !mApp->mRelay->SpectatorTarget()))
		mChallenge->MouseMove(x, y);
}

void Board::MouseWheel(int theDelta)
{
	if (PlantStatusView::IsBoardDetailPanelOpen(*this))
	{
		PlantStatusView::HandleBoardDetailMouseWheel(*this, theDelta);
		return;
	}
	if (HasBattleAugmentButton() && mRelayAugmentPage >= 0 && !mApp->HasVisibleDialog() && mWidgetManager)
	{
		const int mx = mWidgetManager->mLastMouseX - mX;
		const int my = mWidgetManager->mLastMouseY - mY;
		if (Chat::IsOpen() || Chat::Captured() || Chat::Hit(*this, mx + mX, my + mY))
		{
			Widget::MouseWheel(theDelta);
			return;
		}
		RelayHexOverviewUi::HandleMouseWheel(*mApp, this, mx, my, theDelta);
		return;
	}
	Widget::MouseWheel(theDelta);
}

void Board::MouseDrag(int x, int y)
{
	if (Chat::Captured()) return;
	Widget::MouseDrag(x, y);
	if (PlantStatusView::IsBoardDetailPanelOpen(*this))
	{
		PlantStatusView::HandleBoardDetailMouseDrag(*this, x, y);
		if (!PlantStatusView::IsBoardDetailDragging(*this))
			TrySwipeCollectCoin(x, y);
		return;
	}
	if (PlantStatusView::IsPointInBoardFloatingCard(*this, x, y))
		return;
	if (HasBattleAugmentButton() && mRelayAugmentPage >= 0 && !mApp->HasVisibleDialog())
	{
		RelayHexOverviewUi::HandleMouseDrag(*mApp, this, x, y);
		if (!RelayHexOverviewUi::IsDragging())
			TrySwipeCollectCoin(x, y);
		return;
	}
	if (mWaterwayDragTrack >= 0 && std::abs(y - mWaterwayDragStartY) > WaterwayTracks::DragThreshold)
		mWaterwayPreviewRow = std::clamp((y - LAWN_YMIN) / LawnEnvironment::GridRowHeight(false, false), 0, 4);
	if (mSpectatorGiftSlot >= 0 &&
		(std::abs(x - mSpectatorGiftX) >= 6 || std::abs(y - mSpectatorGiftY) >= 6))
		mSpectatorGiftDragged = true;
	if (mWaterwayDragTrack < 0 && mSpectatorGiftSlot < 0)
		TrySwipeCollectCoin(x, y);
	if (!mApp->mRelay || !mApp->mRelay->SpectatorTarget())
		mChallenge->MouseMove(x, y);
}

Zombie* Board::ZombieHitTest(int theMouseX, int theMouseY)
{
	Zombie* aRecord = nullptr;
	for (Zombie* aZombie : mZombies)
	{
		if (aZombie->mDead || aZombie->IsVaseDropTarget() || aZombie->IsDeadOrDying())
			continue;

		// ignore zombotany zombies shown during the level intro
		if (mApp->mGameScene == GameScenes::SCENE_LEVEL_INTRO && Zombie::IsZombotany(aZombie->mZombieType))
			continue;

		if (aZombie->GetZombieRect().Contains(theMouseX, theMouseY))
		{
			if (aRecord == nullptr || aZombie->mY > aRecord->mY)
			{
				aRecord = aZombie;
			}
		}
	}

	return aRecord;
}

bool Board::IsPlantInGoldWateringCanRange(int theMouseX, int theMouseY, Plant* thePlant)
{
	/*
	Rect aRect = Rect(theMouseX - 70, theMouseY - 80, 160, 160);
	if (GetTopPlantAt(thePlant->mPlantCol, thePlant->mRow, PlantPriority::TOPPLANT_ZEN_TOOL_ORDER) == thePlant)
	{
		return aRect.Contains(thePlant->mX + 40, thePlant->mY + 40);
	}
	return false;
	*/

	int aMinX = theMouseX - 70;
	int aMaxX = theMouseX + 90;
	int aMinY = theMouseY - 80;
	int aMaxY = theMouseY + 80;

	if (GetTopPlantAt(thePlant->mPlantCol, thePlant->mRow, PlantPriority::TOPPLANT_ZEN_TOOL_ORDER) == thePlant)
	{
		return thePlant->mX + 40 >= aMinX && thePlant->mX + 40 < aMaxX && thePlant->mY + 40 >= aMinY && thePlant->mY + 40 < aMaxY;
	}
	return false;
}

void Board::HighlightPlantsForMouse(int theMouseX, int theMouseY, const HitResult* theHitResult)
{
	if (mCursorObject->mCursorType == CursorType::CURSOR_TYPE_WATERING_CAN && mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_GOLD_WATERINGCAN])
	{
		for (Plant* aPlant : mPlants)
		{
			if (aPlant->mDead)
				continue;
			if (IsPlantInGoldWateringCanRange(theMouseX, theMouseY, aPlant))
			{
				aPlant->mHighlighted = true;
				Plant* aFlowerPot = GetTopPlantAt(aPlant->mPlantCol, aPlant->mRow, PlantPriority::TOPPLANT_ONLY_UNDER_PLANT);
				if (aFlowerPot)
				{
					aFlowerPot->mHighlighted = true;
				}
			}
		}
	}
	else
	{
		Plant* aPlant = theHitResult->mObjectType == GameObjectType::OBJECT_TYPE_PLANT ? ToolHitTestHelper(theHitResult) : nullptr;
		if (aPlant)
		{
			aPlant->mHighlighted = true;
			if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
			{
				Plant* aFlowerPot = GetTopPlantAt(aPlant->mPlantCol, aPlant->mRow, PlantPriority::TOPPLANT_ONLY_UNDER_PLANT);
				if (aFlowerPot)
				{
					aFlowerPot->mHighlighted = true;
				}
			}
		}
	}
}

void Board::UpdateMousePosition()
{
	SeedType aCursorSeedType = GetSeedTypeInCursor();
	int aMouseX = mApp->mWidgetManager->mLastMouseX - mX;
	int aMouseY = mApp->mWidgetManager->mLastMouseY - mY;
	HitResult aHitResult;
	MouseHitTest(aMouseX, aMouseY, &aHitResult);

	UpdateCursor(&aHitResult);
	UpdateToolTip(&aHitResult);
	for (Plant* aPlant : mPlants)
	{
		if (aPlant->mDead)
			continue;
		aPlant->mHighlighted = false;
	}

	if (mApp->IsScaryPotterLevel())
	{
		for (GridItem* aGridItem : mGridItems)
		{
			if (aGridItem->mDead)
				continue;
			if (aGridItem->mGridItemType == GridItemType::GRIDITEM_SCARY_POT)
			{
				aGridItem->mHighlighted = false;
			}
		}

		if (aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_SCARY_POT)
		{
			GridItem* aScaryPot = (GridItem*)aHitResult.mObject;
			aScaryPot->mHighlighted = true;
			return;
		}
	}

	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
	{
		GridItem* aStinky = mApp->mZenGarden->GetStinky();
		if (aStinky)
		{
			aStinky->mHighlighted = aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_STINKY;
		}
	}

	if (mCursorObject->mCursorType == CursorType::CURSOR_TYPE_SHOVEL ||
		mCursorObject->mCursorType == CursorType::CURSOR_TYPE_WATERING_CAN ||
		mCursorObject->mCursorType == CursorType::CURSOR_TYPE_FERTILIZER ||
		mCursorObject->mCursorType == CursorType::CURSOR_TYPE_BUG_SPRAY ||
		mCursorObject->mCursorType == CursorType::CURSOR_TYPE_PHONOGRAPH ||
		mCursorObject->mCursorType == CursorType::CURSOR_TYPE_CHOCOLATE ||
		mCursorObject->mCursorType == CursorType::CURSOR_TYPE_GLOVE ||
		mCursorObject->mCursorType == CursorType::CURSOR_TYPE_MONEY_SIGN ||
		(mCursorObject->mCursorType == CursorType::CURSOR_TYPE_WHEEELBARROW && !mApp->mZenGarden->GetPottedPlantInWheelbarrow()))
	{
		HighlightPlantsForMouse(aMouseX, aMouseY, &aHitResult);
		return;
	}

	// coffee bean and wall-nut first aid highlighting
	if (aCursorSeedType == SeedType::SEED_INSTANT_COFFEE)
	{
		int aGridX = PlantingPixelToGridX(mApp->mWidgetManager->mLastMouseX, mApp->mWidgetManager->mLastMouseY, aCursorSeedType);
		int aGridY = PlantingPixelToGridY(mApp->mWidgetManager->mLastMouseX, mApp->mWidgetManager->mLastMouseY, aCursorSeedType);

		Plant* aPlant = CoffeeTargetAt(aGridX, aGridY);
		if (aPlant && CanPlantAt(aGridX, aGridY, SEED_INSTANT_COFFEE) == PLANTING_OK)
		{
			aPlant->mHighlighted = true;
		}
	}
	else if (aCursorSeedType == SeedType::SEED_WALLNUT || aCursorSeedType == SeedType::SEED_TALLNUT)
	{
		int aGridX = PlantingPixelToGridX(mApp->mWidgetManager->mLastMouseX, mApp->mWidgetManager->mLastMouseY, aCursorSeedType);
		int aGridY = PlantingPixelToGridY(mApp->mWidgetManager->mLastMouseX, mApp->mWidgetManager->mLastMouseY, aCursorSeedType);

		Plant* aPlant = GetTopPlantAt(aGridX, aGridY, PlantPriority::TOPPLANT_ONLY_PUMPKIN);
		if (aPlant && aPlant->mSeedType == aCursorSeedType && CanPlantAt(aGridX, aGridY, aCursorSeedType) == PlantingReason::PLANTING_OK)
		{
			aPlant->mHighlighted = true;
		}
	}
	else if (aCursorSeedType == SeedType::SEED_PUMPKINSHELL)
	{
		int aGridX = PlantingPixelToGridX(mApp->mWidgetManager->mLastMouseX, mApp->mWidgetManager->mLastMouseY, aCursorSeedType);
		int aGridY = PlantingPixelToGridY(mApp->mWidgetManager->mLastMouseX, mApp->mWidgetManager->mLastMouseY, aCursorSeedType);

		Plant* aPlant = GetTopPlantAt(aGridX, aGridY, PlantPriority::TOPPLANT_ONLY_NORMAL_POSITION);
		if (aPlant && aPlant->mSeedType == SeedType::SEED_PUMPKINSHELL && CanPlantAt(aGridX, aGridY, SeedType::SEED_PUMPKINSHELL) == PlantingReason::PLANTING_OK)
		{
			aPlant->mHighlighted = true;
		}
	}
}

void Board::UpdateToolTip(const HitResult* theHitResult)
{
	if (!mApp->mWidgetManager->mMouseIn || !mApp->mActive || mTimeStopCounter > 0 || mApp->GetDialogCount() > 0 || mApp->mGameScene == GameScenes::SCENE_ZOMBIES_WON)
	{
		mToolTip->mVisible = false;
		return;
	}

	int aMouseX = mApp->mWidgetManager->mLastMouseX - mX;
	int aMouseY = mApp->mWidgetManager->mLastMouseY - mY;

	if (mApp->mGameScene == GameScenes::SCENE_LEVEL_INTRO)
	{
		if (!mCutScene->mSeedChoosing)
		{
			mToolTip->mVisible = false;
			return;
		}

		if (mSeedBank->ContainsPoint(mWidgetManager->mLastMouseX, mWidgetManager->mLastMouseY) ||
			mApp->mSeedChooserScreen->mAlmanacButton->IsMouseOver() ||
			mApp->mSeedChooserScreen->mStoreButton->IsMouseOver() ||
			mApp->mSeedChooserScreen->mImitaterButton->IsMouseOver())
		{
			mToolTip->mVisible = false;
			return;
		}

		Zombie* aZombie = ZombieHitTest(aMouseX, aMouseY);
		if (aZombie == nullptr || aZombie->mFromWave != Zombie::ZOMBIE_WAVE_CUTSCENE)
		{
			mToolTip->mVisible = false;
			return;
		}

		std::string aZombieName = aZombie->mZombieType == ZOMBIE_EXPLORER
			? std::string(mApp->GetString("ZOMBIE_EXPLORER", "Explorer Zombie"))
			: aZombie->mZombieType == ZOMBIE_TOMB_RAISER
				? std::string(mApp->GetString("ZOMBIE_TOMB_RAISER", "Tomb Raiser Zombie"))
				: aZombie->mZombieType == ZOMBIE_PUPPETEER
				? std::string(mApp->GetString("ZOMBIE_PUPPETEER", "Puppeteer"))
				: aZombie->mZombieType == ZOMBIE_PUPPET
					? std::string(mApp->GetString("ZOMBIE_PUPPET", "Puppet"))
					: std::format("[{}]", GetZombieDefinition(aZombie->mZombieType).mZombieName);
		mToolTip->SetTitle(aZombieName);
		if (mApp->CanShowAlmanac() && aZombie->mZombieType != ZombieType::ZOMBIE_REDEYE_GARGANTUAR)
		{
			mToolTip->SetLabel("[CLICK_TO_VIEW]");
		}
		else
		{
			mToolTip->SetLabel("");
		}
		mToolTip->SetWarningText("");

		Rect aRect = aZombie->GetZombieRect();
		mToolTip->mX = aRect.mWidth / 2 + aRect.mX + 5;
		mToolTip->mY = aRect.mHeight + aRect.mY - 10;
		if (aZombie->mZombieType == ZombieType::ZOMBIE_BUNGEE)
		{
			mToolTip->mY = aZombie->mY;
		}

		mToolTip->mVisible = true;
		mToolTip->mCenter = true;

		mToolTip->mMinLeft = IMAGE_SEEDCHOOSER_BACKGROUND->GetWidth();
		if (mApp->mSeedChooserScreen->mAlmanacButton->mBtnNoDraw && mApp->mSeedChooserScreen->mStoreButton->mBtnNoDraw)
		{
			mToolTip->mMaxBottom = 600;
		}
		else
		{
			mToolTip->mMaxBottom = 570;
		}
		if (!mApp->mSeedChooserScreen->mImitaterButton->mBtnNoDraw)
		{
			mToolTip->CalculateSize();
			if (mX + mToolTip->mX - mToolTip->mWidth / 2 < 524)
			{
				mToolTip->mMaxBottom = 503;
			}
		}

		return;
	}

	if (!CanInteractWithBoardButtons())
	{
		mToolTip->mVisible = false;
		return;
	}

	mToolTip->mMinLeft = 0;
	mToolTip->mMaxBottom = BOARD_HEIGHT;
	mToolTip->SetTitle("");
	mToolTip->SetLabel("");
	mToolTip->SetWarningText("");
	mToolTip->mCenter = false;
	if (mChallenge->UpdateToolTip(aMouseX, aMouseY, theHitResult))
	{
		return;
	}

	HitResult aLocalHitResult;
	if (theHitResult == nullptr)
	{
		MouseHitTest(aMouseX, aMouseY, &aLocalHitResult);
		theHitResult = &aLocalHitResult;
	}

	switch (theHitResult->mObjectType)
	{
	case GameObjectType::OBJECT_TYPE_SHOVEL:
	{
		mToolTip->SetLabel("[SHOVEL_TOOLTIP]");
		Rect aShovelButtonRect = GetShovelButtonRect();
		mToolTip->mX = aShovelButtonRect.mX + 35;
		mToolTip->mY = aShovelButtonRect.mY + 72;
		mToolTip->mCenter = true;
		mToolTip->mVisible = true;
		return;
	}

	case GameObjectType::OBJECT_TYPE_NEXT_GARDEN:
	{
		mToolTip->SetLabel("[NEXT_GARDEN_TOOLTIP]");
		Rect aButtonRect = GetShovelButtonRect();
		mToolTip->mX = 599;
		mToolTip->mY = aButtonRect.mY + 52;
		mToolTip->mCenter = true;
		mToolTip->mVisible = true;
		return;
	}

	case GameObjectType::OBJECT_TYPE_WATERING_CAN:
		mToolTip->SetLabel("[WATERING_CAN_TOOLTIP]");
		break;
	case GameObjectType::OBJECT_TYPE_FERTILIZER:
		mToolTip->SetLabel("[FERTILIZER_TOOLTIP]");
		break;
	case GameObjectType::OBJECT_TYPE_BUG_SPRAY:
		mToolTip->SetLabel("[BUG_SPRAY_TOOLTIP]");
		break;
	case GameObjectType::OBJECT_TYPE_PHONOGRAPH:
		mToolTip->SetLabel("[PHONOGRAPH_TOOLTIP]");
		break;
	case GameObjectType::OBJECT_TYPE_CHOCOLATE:
		mToolTip->SetLabel("[CHOCOLATE_TOOLTIP]");
		break;
	case GameObjectType::OBJECT_TYPE_GLOVE:
		if (HasSuperGlove())
		{
			const auto r = GetSuperGloveButtonRect();
			mToolTip->SetLabel(mApp->GetString("RELAY_PERK_SUPER_GLOVE_NAME", "Super Glove"));
			mToolTip->mX = r.mX + r.mWidth / 2;
			mToolTip->mY = r.mY + r.mHeight;
			mToolTip->mCenter = mToolTip->mVisible = true;
			return;
		}
		mToolTip->SetLabel("[GLOVE_TOOLTIP]");
		break;
	case GameObjectType::OBJECT_TYPE_MONEY_SIGN:
		mToolTip->SetLabel("[MONEY_SIGN_TOOLTIP]");
		break;
	case GameObjectType::OBJECT_TYPE_WHEELBARROW:
		mToolTip->SetLabel("[WHEELBARROW_TOOLTIP]");
		break;
	case GameObjectType::OBJECT_TYPE_TREE_FOOD:
		mToolTip->SetLabel("[TREE_FERTILIZER_TOOLTIP]");
		break;
	case GameObjectType::OBJECT_TYPE_SEEDPACKET:
		break;
	default:
		mToolTip->mVisible = false;
		return;
	}

	if (theHitResult->mObjectType != GameObjectType::OBJECT_TYPE_SEEDPACKET)
	{
		Rect aButtonRect = GetShovelButtonRect();
		GetZenButtonRect(theHitResult->mObjectType, aButtonRect);
		this->mToolTip->mX = aButtonRect.mX + 35;
		this->mToolTip->mY = aButtonRect.mY + 72;
		this->mToolTip->mCenter = true;
		this->mToolTip->mVisible = true;
		return;
	}

	SeedPacket* aSeedPacket = (SeedPacket*)theHitResult->mObject;
	SeedType aUseSeedType = aSeedPacket->mPacketType;
	if (aSeedPacket->mPacketType == SeedType::SEED_IMITATER && aSeedPacket->mImitaterType != SeedType::SEED_NONE)
	{
		aUseSeedType = aSeedPacket->mImitaterType;
	}

	if (gLawnApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED || gLawnApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED_TWIST)
	{
		if (aUseSeedType == SeedType::SEED_REPEATER)
		{
			mToolTip->SetLabel("[BEGHOULED_REPEATER_UPGRADE_TOOLTIP]");
		}
		else if (aUseSeedType == SeedType::SEED_FUMESHROOM)
		{
			mToolTip->SetLabel("[BEGHOULED_FUMESHROOM_UPGRADE_TOOLTIP]");
		}
		else if (aUseSeedType == SeedType::SEED_TALLNUT)
		{
			mToolTip->SetLabel("[BEGHOULED_TALLNUT_UPGRADE_TOOLTIP]");
		}
		else if (aUseSeedType == SeedType::SEED_BEGHOULED_BUTTON_SHUFFLE)
		{
			mToolTip->SetLabel("[BEGHOULED_SHUFFLE_TOOLTIP]");
		}
		else if (aUseSeedType == SeedType::SEED_BEGHOULED_BUTTON_CRATER)
		{
			mToolTip->SetLabel("[BEGHOULED_CRATER_TOOLTIP]");
		}
	}
	else if (aUseSeedType == SeedType::SEED_SLOT_MACHINE_SUN)
	{
		mToolTip->SetLabel("[SLOT_MACHINE_SUN_TOOLTIP]");
	}
	else if (aUseSeedType == SeedType::SEED_SLOT_MACHINE_DIAMOND)
	{
		mToolTip->SetLabel("[SLOT_MACHINE_DIAMOND_TOOLTIP]");
	}
	else if (aUseSeedType == SeedType::SEED_ZOMBIQUARIUM_SNORKLE)
	{
		mToolTip->SetLabel("[ZOMBIQUARIUM_SNORKEL_TOOLTIP]");
	}
	else if (aUseSeedType == SeedType::SEED_ZOMBIQUARIUM_TROPHY)
	{
		mToolTip->SetLabel("[ZOMBIQUARIUM_TROPHY_TOOLTIP]");
	}
	else if (aUseSeedType == SeedType::SEED_ZOMBIE_NORMAL)
	{
		mToolTip->SetLabel("[ZOMBIE]");
	}
	else if (aUseSeedType == SeedType::SEED_ZOMBIE_TRAFFIC_CONE)
	{
		mToolTip->SetLabel("[CONEHEAD_ZOMBIE]");
	}
	else if (aUseSeedType == SeedType::SEED_ZOMBIE_POLEVAULTER)
	{
		mToolTip->SetLabel("[POLE_VAULTING_ZOMBIE]");
	}
	else if (aUseSeedType == SeedType::SEED_ZOMBIE_PAIL)
	{
		mToolTip->SetLabel("[BUCKETHEAD_ZOMBIE]");
	}
	else if (aUseSeedType == SeedType::SEED_ZOMBIE_LADDER)
	{
		mToolTip->SetLabel("[LADDER_ZOMBIE]");
	}
	else if (aUseSeedType == SeedType::SEED_ZOMBIE_DIGGER)
	{
		mToolTip->SetLabel("[DIGGER_ZOMBIE]");
	}
	else if (aUseSeedType == SeedType::SEED_ZOMBIE_BUNGEE)
	{
		mToolTip->SetLabel("[BUNGEE_ZOMBIE]");
	}
	else if (aUseSeedType == SeedType::SEED_ZOMBIE_FOOTBALL)
	{
		mToolTip->SetLabel("[FOOTBALL_ZOMBIE]");
	}
	else if (aUseSeedType == SeedType::SEED_ZOMBIE_BALLOON)
	{
		mToolTip->SetLabel("[BALLOON_ZOMBIE]");
	}
	else if (aUseSeedType == SeedType::SEED_ZOMBIE_SCREEN_DOOR)
	{
		mToolTip->SetLabel("[SCREEN_DOOR_ZOMBIE]");
	}
	else if (aUseSeedType == SeedType::SEED_ZOMBONI)
	{
		mToolTip->SetLabel("[ZOMBONI]");
	}
	else if (aUseSeedType == SeedType::SEED_ZOMBIE_POGO)
	{
		mToolTip->SetLabel("[POGO_ZOMBIE]");
	}
	else if (aUseSeedType == SeedType::SEED_ZOMBIE_DANCER)
	{
		mToolTip->SetLabel("[DANCING_ZOMBIE]");
	}
	else if (aUseSeedType == SeedType::SEED_ZOMBIE_GARGANTUAR)
	{
		mToolTip->SetLabel("[GARGANTUAR]");
	}
	else if (aUseSeedType == SeedType::SEED_ZOMBIE_IMP)
	{
		mToolTip->SetLabel("[IMP]");
	}
	else
	{
		mToolTip->SetLabel(Plant::GetNameString(aSeedPacket->mPacketType, aSeedPacket->mImitaterType));
	}

	const int aPlantCost = aSeedPacket->PlantingCost();
	if (mApp->mEasyPlantingCheat)
	{
		mToolTip->SetWarningText("FREE_PLANTING_CHEAT");
	}
	else if (!aSeedPacket->mActive && (gLawnApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED || gLawnApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED_TWIST))
	{
		if (aSeedPacket->mPacketType == SeedType::SEED_BEGHOULED_BUTTON_CRATER)
		{
			mToolTip->SetWarningText("[BEGHOULED_NO_CRATERS]");
		}
		else
		{
			mToolTip->SetWarningText("[BEGHOULED_SEED_ALREADY_PURCHASED]");
		}
	}
	else if (!aSeedPacket->mActive)
	{
		mToolTip->SetWarningText("[WAITING_FOR_SEED]");
	}
	else if (!CanTakeSunMoney(aPlantCost) && !HasConveyorBeltSeedBank() && !mApp->IsSlotMachineLevel())
	{
		mToolTip->SetWarningText("[NOT_ENOUGH_SUN]");
	}
	else if (aUseSeedType == SeedType::SEED_GOLD_MAGNET)
	{
		if (!aSeedPacket->PlantingRequirementsMet())
		{
			mToolTip->SetWarningText("[REQUIRES_MAGNETSHROOM]");
		}
	}

	mToolTip->mX = (SEED_PACKET_WIDTH - mToolTip->mWidth) / 2 + GetSeedBankHudX() + aSeedPacket->mOffsetX + GetSeedPacketPositionX(aSeedPacket->mIndex);
	mToolTip->mY = mSeedBank->mY + aSeedPacket->mY + 70;
	mToolTip->mVisible = true;
}

void Board::MouseDownCobcannonFire(int x, int y, int theClickCount)
{
	if (theClickCount >= 0 && y >= 80)
	{
		if (mCobCannonCursorDelayCounter > 0 && Distance2D(x, y, mCobCannonMouseX, mCobCannonMouseY) < 100.0f)
		{
			return;  // misclick guard: ignore clicks within 100px of the crosshair while the 30cs fire delay is active
		}

		if (mCursorObject->mCursorType != CursorType::CURSOR_TYPE_PLANT_FROM_DUPLICATOR)
		{
			Plant* aCobcannon = mPlants.DataArrayTryToGet(mCursorObject->mCobCannonPlantID);
			TryFireCobCannon(aCobcannon, x, y, 0);
		}
	}
	ClearCursor();
}

bool Board::TryFireCobCannon(Plant* thePlant, int theX, int theY, int theOperator)
{
	if (!thePlant || !thePlant->CanAimCobCannon())
		return false;
	// Both players can aim the same cannon. Its planter retains stats and ownership.
	if (theOperator != 0 && (!IsCoopHost() || theOperator != 1 || CoopPartnerTakeover()))
		return false;
	thePlant->CobCannonFire(theX, theY);
	if (thePlant->mState != STATE_COBCANNON_FIRING)
		return false;
	if (theOperator == 1 && mCursorObject->mCursorType == CURSOR_TYPE_COBCANNON_TARGET &&
		mPlants.DataArrayTryToGet(mCursorObject->mCobCannonPlantID) == thePlant)
		ClearCursor();
	return true;
}

// Only log actual rejected inputs, never hover previews or automatic placement scans.
static PlantingReason CheckPlantingClick(Board& board, int col, int row, SeedType seed)
{
	const auto reason = board.CanPlantAt(col, row, seed);
	if (reason == PLANTING_OK || !board.HasSnowSkating() || board.mSnowAge < board.mNextSnowDiagnostic ||
		col < 0 || col >= MAX_GRID_SIZE_X || row < 0 || row >= MAX_GRID_SIZE_Y)
		return reason;

	board.mNextSnowDiagnostic = board.mSnowAge + 100;
	PlantsOnLawn tile{};
	board.GetPlantsOnLawn(col, row, &tile);
	const auto type = [](Plant* plant) { return plant ? static_cast<int>(plant->mSeedType) : -1; };
	PvzpLogLn("Snow planting blocked: col={} row={} seed={} reason={} grid={} ice={} grave={} crater={} "
		"plants={}/{}/{}/{} event={} awaiting={} reservation={} outgoing={} wave={}/{} rise={}",
		col + 1, row + 1, static_cast<int>(seed), static_cast<int>(reason), static_cast<int>(board.mGridSquareType[col][row]),
		board.IsIceAt(col, row), board.GetGraveStoneAt(col, row) != nullptr, board.GetCraterAt(col, row) != nullptr,
		type(tile.mUnderPlant), type(tile.mNormalPlant), type(tile.mPumpkinPlant), type(tile.mFlyingPlant),
		board.mSnowSequence, board.mSnowAwaitingColumns, board.mSnowReservationTicks, board.mSnowOutgoing.size(),
		board.mCurrentWave, board.mNumWaves, board.mRiseFromGraveCounter);
	if (board.mCurrentWave >= board.mNumWaves)
	{
		int remaining = 5;
		for (Zombie* zombie : board.mZombies)
		{
			if (zombie->IsDeadOrDying() || ((!zombie->mHasHead || zombie->mMindControlled) && !zombie->HasPendingBungeePayload()))
				continue;
			PvzpLogLn("Snow clear blocker: id={} type={} phase={} height={} row={} x={} hp={} freeze={}",
				static_cast<unsigned>(board.ZombieGetID(zombie)), static_cast<int>(zombie->mZombieType),
				static_cast<int>(zombie->mZombiePhase), static_cast<int>(zombie->mZombieHeight),
				zombie->mRow + 1, zombie->mX, zombie->mBodyHealth, zombie->mIceTrapCounter);
			if (--remaining == 0)
				break;
		}
	}
	return reason;
}

RelayCoop::Result Board::ApplyCoopBattleInput(std::string_view thePayload)
{
	using namespace RelayCoop;
	if (thePayload.empty())
		return Result::Unsupported;
	const auto action = static_cast<InputAction>(thePayload[0]);
	if (action == InputAction::ReleaseCarts && thePayload.size() == 1 && IsCoopHost())
	{
		ReleaseWaterwayTracks(2);
		return Result::Applied;
	}
	if (IsRelayStageClear())
	{
		if (action != InputAction::PickUp || !IsCoopHost() || mApp->mGameScene != SCENE_PLAYING || mPaused ||
			mLevelComplete || HasLevelAwardDropped() || mApp->HasVisibleDialog() || mBoardFadeOutCounter >= 0)
			return Result::StalePhase;
	}
	else if (!IsCoopHost() || mApp->mGameScene != SCENE_PLAYING || mPaused ||
		!CanInteractWithBoardButtons(false) || mLevelComplete || HasLevelAwardDropped())
		return Result::StalePhase;

	if (action == InputAction::GiftSun && thePayload.size() == 2)
	{
		if (!CanTakeSunMoney(RelayClient::SunGiftCost, 1))
			return Result::InsufficientSun;
		if (mApp->mRelay->SunGiftWaitSeconds())
			return Result::ToolCoolingDown;
		return mApp->mRelay->GiftSun(*this, static_cast<uint8_t>(thePayload[1]), 1)
			? Result::Applied : Result::InvalidTarget;
	}
	if (action == InputAction::GiftCard && thePayload.size() == 7)
	{
		const int slot = static_cast<uint8_t>(thePayload[2]);
		if (slot >= mSeedBank->mNumPackets || SlotOwner(slot) != Role::P2)
			return Result::WrongOwner;
		const auto& packet = mSeedBank->mSeedPackets[slot];
		if (packet.mCoopSlotVersion != ReadLE<uint32_t>(thePayload.substr(3)))
			return Result::StaleSlot;
		if (packet.mPacketType == SEED_NONE || !packet.mActive ||
			packet.mSlotMachineCountDown > 0 || packet.mCharges <= 0 || packet.mSlotMachineFlipTicks > 0)
			return Result::CardUnavailable;
		const int fee = mApp->mRelay->IsInScorePrep() ? 0 : RelayClient::PlantGiftFee;
		if (!CanTakeSunMoney(packet.PlantingCost(false) + fee, 1))
			return Result::InsufficientSun;
		return mApp->mRelay->GiftPlant(*this, static_cast<uint8_t>(thePayload[1]), slot, 1)
			? Result::Applied : Result::CardUnavailable;
	}
	if (action == InputAction::LockCart && thePayload.size() == 2)
		return LockWaterwayTrack(static_cast<uint8_t>(thePayload[1]), 2);
	if ((action == InputAction::MoveCart || action == InputAction::CommitCartDrag) && thePayload.size() == 3)
	{
		const int index = static_cast<uint8_t>(thePayload[1]);
		if (index >= WaterwayTracks::TrackCount)
			return Result::InvalidTarget;
		const auto& track = mWaterwayTracks[index];
		if (action == InputAction::CommitCartDrag && (track.lockOwnerSeat != 2 || SDL_GetTicks() >= track.lockExpireTimer))
			return Result::Expired;
		return QueueWaterwayMove({index, static_cast<uint8_t>(thePayload[2]), 2});
	}
	// Stamped commands append the originating frame plus one format byte.
	// Retries already applied are answered from the receipt cache before reaching here.
	if (action == InputAction::Plant || action == InputAction::PlantDropCard)
	{
		const size_t base = action == InputAction::Plant ? 8 : 7;
		if (thePayload.size() == base + 5 || thePayload.size() == base + 9)
		{
			const auto seq = ReadLE<uint32_t>(thePayload.substr(thePayload.size() - 5));
			const auto now = SDL_GetTicks();
			if (thePayload.back() != 1 || !seq || !mCoopHotspotHistory.IsRecentFrame(seq, now))
				return Result::Expired;
			// SelectableDropCard packs seed metadata above the generational CoinID.
			if (action == InputAction::PlantDropCard && !mCoopHotspotHistory.Find(seq,
				static_cast<uint8_t>(InputAction::SelectableDropCard), ReadLE<uint32_t>(thePayload.substr(1)), now, 600, UINT32_MAX))
				return Result::Expired;
			thePayload.remove_suffix(5);
		}
	}
	const auto plantingRow = [&](SeedType seed, int col, int row, size_t baseSize)
	{
		if (seed != SEED_INSTANT_COFFEE || thePayload.size() == baseSize)
			return row;
		const int x = ReadLE<uint16_t>(thePayload.substr(baseSize));
		const int y = ReadLE<uint16_t>(thePayload.substr(baseSize + 2));
		if (x >= BOARD_WIDTH || y >= BOARD_HEIGHT || PlantingPixelToGridX(x, y, seed) != col)
			return -1;
		return PlantingPixelToGridY(x, y, seed);
	};
	if (action == InputAction::Plant && (thePayload.size() == 8 || thePayload.size() == 12))
	{
		const int index = static_cast<uint8_t>(thePayload[1]);
		const auto version = ReadLE<uint32_t>(thePayload.substr(2));
		const int col = static_cast<uint8_t>(thePayload[6]);
		int row = static_cast<uint8_t>(thePayload[7]);
		if (index >= mSeedBank->mNumPackets || col >= MAX_GRID_SIZE_X || row >= MAX_GRID_SIZE_Y)
			return Result::InvalidTarget;
		if (SlotOwner(index) != Role::P2)
			return Result::WrongOwner;
		auto& packet = mSeedBank->mSeedPackets[index];
		if (packet.mCoopSlotVersion != version)
			return Result::StaleSlot;
		if (packet.mPacketType == SEED_NONE || !packet.mActive || packet.mCharges <= 0 ||
			packet.mSlotMachineFlipTicks > 0 || packet.mSlotMachineCountDown > 0 || !packet.PlantingRequirementsMet())
			return Result::CardUnavailable;
		const auto seed = packet.mPacketType == SEED_IMITATER ? packet.mImitaterType : packet.mPacketType;
		if (IsRelayScorePrep() && ScoreModeRules::IsPrepLockedInstantCard(seed))
			return Result::CardUnavailable;
		row = plantingRow(seed, col, row, 8);
		if (CheckPlantingClick(*this, col, row, seed) != PLANTING_OK)
			return Result::InvalidTarget;
		if (!mApp->mEasyPlantingCheat && !HasConveyorBeltSeedBank() && !CanTakeSunMoney(packet.PlantingCost(), 1))
			return Result::InsufficientSun;

		CursorObject partner;
		partner.mCursorType = CURSOR_TYPE_PLANT_FROM_BANK;
		partner.mSeedBankIndex = index;
		partner.mType = packet.mPacketType;
		partner.mImitaterType = packet.mImitaterType;
		packet.Deactivate();
		const bool planted = CommitPlanting(partner, 1, col, row, seed, 0, 0);
		if (!planted)
			packet.Activate();
		return planted ? Result::Applied : Result::InsufficientSun;
	}
	if (action == InputAction::PlantDropCard && (thePayload.size() == 7 || thePayload.size() == 11))
	{
		const auto id = ReadLE<uint32_t>(thePayload.substr(1));
		auto* coin = mCoins.DataArrayTryToGet(id);
		if (!coin || !coin->mVisible || coin->mDead || coin->mIsBeingCollected || coin->mType != COIN_USABLE_SEED_PACKET)
			return Result::CardUnavailable;
		const int col = static_cast<uint8_t>(thePayload[5]);
		const auto seed = coin->mUsableSeedType == SEED_IMITATER ? coin->mUsableSeedImitater : coin->mUsableSeedType;
		if (!IsChooserSeed(seed) || seed == SEED_IMITATER)
			return Result::CardUnavailable;
		if (IsRelayScorePrep() && ScoreModeRules::IsPrepLockedInstantCard(seed))
			return Result::CardUnavailable;
		const int row = plantingRow(seed, col, static_cast<uint8_t>(thePayload[6]), 7);
		if (CheckPlantingClick(*this, col, row, seed) != PLANTING_OK)
			return Result::InvalidTarget;
		CursorObject partner;
		coin->SetUsableSeedCursor(partner);
		return CommitPlanting(partner, 1, col, row, seed, 0, 0) ? Result::Applied : Result::InvalidTarget;
	}
	if (action == InputAction::ButterRain && thePayload.size() == 3)
	{
		const int col = static_cast<uint8_t>(thePayload[1]), row = static_cast<uint8_t>(thePayload[2]);
		if (col >= MAX_GRID_SIZE_X || row >= MAX_GRID_SIZE_Y)
			return Result::InvalidTarget;
		if (mCoopButterCooldown > 0)
			return Result::ToolCoolingDown;
		bool hit = false;
		for (Zombie* zombie : mZombies)
		{
			if (zombie->mRow != row || !zombie->IsOnBoard() || zombie->IsVaseDropTarget() ||
				!zombie->EffectedByDamage(1u << DamageRangeFlags::DAMAGES_GROUND))
				continue;
			const auto bounds = zombie->GetZombieRect();
			if (PixelToGridX(bounds.mX + bounds.mWidth / 2, zombie->mY) == col && zombie->ApplyButter())
				hit = true;
		}
		if (!hit)
			return Result::NoButterTarget;
		mCoopButterCooldown = CoopButterCooldown;
		mApp->PlayFoley(FOLEY_BUTTER);
		mApp->AddPvzpParticle(GridToPixelX(col, row) + LAWN_TILE_WIDTH / 2, GridToPixelY(col, row) + 30,
			RENDER_LAYER_TOP, PARTICLE_BUTTER_SPLAT);
		return Result::Applied;
	}
	if (action == InputAction::PickUp && (thePayload.size() == 5 || thePayload.size() == 13))
	{
		const uint32_t coinId = ReadLE<uint32_t>(thePayload.substr(1));
		const uint32_t frameSeq = thePayload.size() == 13 ? ReadLE<uint32_t>(thePayload.substr(5)) : 0;
		const int16_t clickX = thePayload.size() == 13 ? static_cast<int16_t>(ReadLE<uint16_t>(thePayload.substr(9))) : -1;
		const int16_t clickY = thePayload.size() == 13 ? static_cast<int16_t>(ReadLE<uint16_t>(thePayload.substr(11))) : -1;
		const uint64_t nowMs = SDL_GetTicks();
		const auto* hist = mCoopHotspotHistory.Find(frameSeq, static_cast<uint8_t>(InputAction::PickUp), coinId, nowMs);
		if (coinId && thePayload.size() == 13 && (!frameSeq || !hist))
			return Result::Expired;
		const auto lookup = [&](uint32_t id) { return mCoins.DataArrayTryToGet(id); };
		auto* coin = RelayCoopFrame::ResolvePickup(coinId, lookup, [&]() -> Coin* {
			if (thePayload.size() != 13 || clickX < 0 || clickY < 0) return nullptr;
			Coin* nearby = nullptr;
			if (const auto* byCoord = mCoopHotspotHistory.FindByCoords(
				frameSeq, static_cast<uint8_t>(InputAction::PickUp), clickX, clickY, nowMs))
			{
				nearby = mCoins.DataArrayTryToGet(static_cast<uint32_t>(byCoord->stableId));
			}
			if (!nearby || nearby->mDead || nearby->mIsBeingCollected || (!nearby->IsSun() && !nearby->IsMoney()))
			{
				// Only legacy coordinate-only requests may search for a nearby drop.
				float bestD2 = 48.0f * 48.0f;
				for (Coin* c : mCoins)
				{
					if (!c || c->mDead || !c->mVisible || c->mIsBeingCollected || c->mVisualOnlyNoCredit || (!c->IsSun() && !c->IsMoney()))
						continue;
					const float dx = c->mPosX + 24.0f - static_cast<float>(clickX);
					const float dy = c->mPosY + 24.0f - static_cast<float>(clickY);
					const float d2 = dx * dx + dy * dy;
					if (d2 <= bestD2)
					{
						bestD2 = d2;
						nearby = c;
					}
				}
			}
			return nearby;
		});
		if (coin && !coin->mDead && coin->mIsBeingCollected && (coin->IsSun() || coin->IsMoney()))
		{
			if (mApp->mRelay)
				mApp->mRelay->RecordCoopHotspotAttempt(true);
			return Result::Applied;
		}
		if (!coin || coin->mDead || coin->mIsBeingCollected || (!coin->IsSun() && !coin->IsMoney()))
		{
			if (mApp->mRelay)
				mApp->mRelay->RecordCoopHotspotAttempt(false);
			return hist ? Result::Expired : Result::InvalidTarget;
		}
		if (coin->IsMoney() && CoopPartnerTakeover())
			return Result::StalePhase;
		coin->PlayCollectSound();
		coin->Collect();
		if (mApp->mRelay)
			mApp->mRelay->RecordCoopHotspotAttempt(true);
		return Result::Applied;
	}
	if (action == InputAction::SmashDriftwood && (thePayload.size() == 9 || thePayload.size() == 17))
	{
		const uint64_t netId = ReadLE<uint64_t>(thePayload.substr(1));
		const uint32_t frameSeq = thePayload.size() == 17 ? ReadLE<uint32_t>(thePayload.substr(9)) : 0;
		const int16_t clickX = thePayload.size() == 17 ? static_cast<int16_t>(ReadLE<uint16_t>(thePayload.substr(13))) : -1;
		const int16_t clickY = thePayload.size() == 17 ? static_cast<int16_t>(ReadLE<uint16_t>(thePayload.substr(15))) : -1;
		const uint64_t nowMs = SDL_GetTicks();
		const auto* hist = mCoopHotspotHistory.Find(frameSeq, static_cast<uint8_t>(InputAction::SmashDriftwood), netId, nowMs);
		if (netId && thePayload.size() == 17 && (!frameSeq || !hist)) return Result::Expired;
		bool ok = netId && SmashDriftwoodById(netId);
		if (!netId && thePayload.size() == 17 && clickX >= 0 && clickY >= 0)
		{
			if (const auto* byCoord = mCoopHotspotHistory.FindByCoords(
				frameSeq, static_cast<uint8_t>(InputAction::SmashDriftwood), clickX, clickY, nowMs))
			{
				ok = SmashDriftwoodById(byCoord->stableId);
			}
		}
		if (mApp->mRelay)
			mApp->mRelay->RecordCoopHotspotAttempt(ok);
		return ok ? Result::Applied : (hist ? Result::Expired : Result::InvalidTarget);
	}
	if (action == InputAction::FireCannon && (thePayload.size() == 9 || thePayload.size() == 13))
	{
		const auto id = ReadLE<uint32_t>(thePayload.substr(1));
		const int x = ReadLE<uint16_t>(thePayload.substr(5)), y = ReadLE<uint16_t>(thePayload.substr(7));
		const uint32_t frameSeq = thePayload.size() == 13 ? ReadLE<uint32_t>(thePayload.substr(9)) : 0;
		const auto* hist = mCoopHotspotHistory.Find(frameSeq, static_cast<uint8_t>(InputAction::FireCannon), id, SDL_GetTicks());
		if (thePayload.size() == 13 && (!frameSeq || !hist)) return Result::Expired;
		const bool ok = x < BOARD_WIDTH && y >= 80 && y < BOARD_HEIGHT && TryFireCobCannon(mPlants.DataArrayTryToGet(id), x, y, 1);
		if (mApp->mRelay)
			mApp->mRelay->RecordCoopHotspotAttempt(ok);
		return ok ? Result::Applied : (hist ? Result::Expired : Result::InvalidTarget);
	}
	return Result::Unsupported;
}

void Board::MouseDownWithPlant(int x, int y, int theClickCount)
{
	if (theClickCount < 0)
	{
		RefreshSeedPacketFromCursor();
		mApp->PlayFoley(FoleyType::FOLEY_DROP);
		return;
	}

	if (mCursorObject->mCursorType == CURSOR_TYPE_PLANT_FROM_GLOVE &&
		mApp->mGameMode != GAMEMODE_CHALLENGE_ZEN_GARDEN)
	{
		if (mPaused || mApp->mGameScene != SCENE_PLAYING)
			return;
		auto* aPlant = mPlants.DataArrayTryToGet(mCursorObject->mGlovePlantID);
		if (!HasSuperGlove() || !aPlant || aPlant->NotOnGround() || aPlant->mPlantHealth <= 0)
		{
			ClearCursor();
			return;
		}
		const Point aTarget = SuperGloveTarget(x, y);
		if (!MoveSuperGloveStack(aPlant, aTarget.mX, aTarget.mY))
		{
			mApp->PlaySample(SOUND_BUZZER);
			DisplayAdvice(mApp->GetString("RELAY_PERK_SUPER_GLOVE_INVALID", "Choose a valid spot for the whole stack."),
				MESSAGE_STYLE_HINT_FAST, ADVICE_NONE);
			return;
		}
		ClearCursor();
		mApp->PlayFoley(FOLEY_PLANT);
		return;
	}

	if (mApp->IsIZombieLevel())
	{
		mChallenge->IZombieMouseDownWithZombie(x, y, theClickCount);
		return;
	}

	SeedType aPlantingSeedType = GetSeedTypeInCursor();
	int aGridX = PlantingPixelToGridX(x, y, aPlantingSeedType);
	int aGridY = PlantingPixelToGridY(x, y, aPlantingSeedType);

	if (aGridX < 0 || aGridX >= MAX_GRID_SIZE_X || aGridY < 0 || aGridY >= MAX_GRID_SIZE_Y)
	{
		RefreshSeedPacketFromCursor();
		mApp->PlayFoley(FoleyType::FOLEY_DROP);
		return;
	}

	PlantingReason aReason = CheckPlantingClick(*this, aGridX, aGridY, aPlantingSeedType);
	if (aReason != PlantingReason::PLANTING_OK)
	{
		if (aReason == PlantingReason::PLANTING_ONLY_ON_GRAVES)
		{
			DisplayAdvice("[ADVICE_GRAVEBUSTERS_ON_GRAVES]", MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_PLANT_GRAVEBUSTERS_ON_GRAVES);
		}
		else if (aPlantingSeedType == SeedType::SEED_LILYPAD)
		{
			if (aReason == PlantingReason::PLANTING_ONLY_IN_POOL)
			{
				DisplayAdvice("[ADVICE_LILYPAD_ON_WATER]", MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_PLANT_LILYPAD_ON_WATER);
			}
		}
		else if (aPlantingSeedType == SeedType::SEED_TANGLEKELP)
		{
			if (aReason == PlantingReason::PLANTING_ONLY_IN_POOL)
			{
				DisplayAdvice("[ADVICE_TANGLEKELP_ON_WATER]", MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_PLANT_TANGLEKELP_ON_WATER);
			}
		}
		else if (aPlantingSeedType == SeedType::SEED_SEASHROOM)
		{
			if (aReason == PlantingReason::PLANTING_ONLY_IN_POOL)
			{
				DisplayAdvice("[ADVICE_SEASHROOM_ON_WATER]", MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_PLANT_SEASHROOM_ON_WATER);
			}
		}
		else if (aReason == PlantingReason::PLANTING_ONLY_ON_GROUND)
		{
			DisplayAdvice("[ADVICE_POTATO_MINE_ON_LILY]", MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_PLANT_POTATOE_MINE_ON_LILY);
		}
		else if (aReason == PlantingReason::PLANTING_NOT_PASSED_LINE)
		{
			DisplayAdvice("[ADVICE_NOT_PASSED_LINE]", MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_PLANT_NOT_PASSED_LINE);
		}
		else if (aReason == PlantingReason::PLANTING_NEEDS_UPGRADE)
		{
			switch (aPlantingSeedType)
			{
			case SeedType::SEED_GOLD_MAGNET:
				DisplayAdvice("[ADVICE_ONLY_ON_MAGNETSHROOM]", MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_PLANT_ONLY_ON_MAGNETSHROOM);
				break;

			default:
				break;
			}
		}
		else if (aReason == PlantingReason::PLANTING_NOT_ON_ART)
		{
			std::string aSeedName = Plant::GetNameString(mChallenge->GetArtChallengeSeed(aGridX, aGridY), SeedType::SEED_NONE);
			std::string aMessage = PvzpReplaceString("[ADVICE_WRONG_ART_TYPE]", "{SEED}", aSeedName);
			DisplayAdvice(aMessage, MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_PLANT_WRONG_ART_TYPE);
		}
		else if (aReason == PlantingReason::PLANTING_NEEDS_POT)
		{
			if (mApp->IsFirstTimeAdventureMode() && mLevel == 41)
			{
				DisplayAdvice("[ADVICE_PLANT_NEED_POT1]", MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_PLANT_NEED_POT);
			}
			else
			{
				DisplayAdvice("[ADVICE_PLANT_NEED_POT2]", MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_PLANT_NEED_POT);
			}
		}
		else if (aReason == PlantingReason::PLANTING_NOT_ON_GRAVE)
		{
			DisplayAdvice("[ADVICE_PLANT_NOT_ON_GRAVE]", MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_PLANT_NOT_ON_GRAVE);
		}
		else if (aReason == PlantingReason::PLANTING_NOT_ON_CRATER)
		{
			if (IsPoolSquare(aGridX, aGridY))
			{
				DisplayAdvice("[ADVICE_CANT_PLANT_THERE]", MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_CANT_PLANT_THERE);
			}
			else
			{
				DisplayAdvice("[ADVICE_PLANT_NOT_ON_CRATER]", MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_PLANT_NOT_ON_CRATER);
			}
		}
		else if (aReason == PlantingReason::PLANTING_NOT_ON_WATER)
		{
			if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN && mApp->mZenGarden->mGardenType == GardenType::GARDEN_AQUARIUM)
			{
				DisplayAdvice("[ZEN_ONLY_AQUATIC_PLANTS]", MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_NONE);
			}
			else if (aPlantingSeedType == SeedType::SEED_POTATOMINE)
			{
				DisplayAdvice("[ADVICE_POTATO_MINE_ON_LILY]", MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_PLANT_POTATOE_MINE_ON_LILY);
			}
			else
			{
				DisplayAdvice("[ADVICE_PLANT_NOT_ON_WATER]", MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_PLANT_NOT_ON_WATER);
			}
		}
		else if (aReason == PlantingReason::PLANTING_NEEDS_GROUND)
		{
			DisplayAdvice("[ADVICE_PLANTING_NEEDS_GROUND]", MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_PLANTING_NEEDS_GROUND);
		}
		else if (aReason == PlantingReason::PLANTING_NEEDS_SLEEPING)
		{
			DisplayAdvice(mApp->GetString("ADVICE_COFFEE_TARGET", "Plant Coffee Bean on a compatible plant."),
				MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_PLANTING_NEED_SLEEPING);
		}

		if (mCursorObject->mCursorType == CursorType::CURSOR_TYPE_PLANT_FROM_GLOVE || mApp->IsWhackAZombieLevel())
		{
			RefreshSeedPacketFromCursor();
			mApp->PlayFoley(FoleyType::FOLEY_DROP);
		}
		return;
	}

	ClearAdvice(AdviceType::ADVICE_PLANTING_NEED_SLEEPING);
	ClearAdvice(AdviceType::ADVICE_CANT_PLANT_THERE);
	ClearAdvice(AdviceType::ADVICE_PLANTING_NEEDS_GROUND);
	ClearAdvice(AdviceType::ADVICE_PLANT_NOT_ON_WATER);
	ClearAdvice(AdviceType::ADVICE_PLANT_NOT_ON_CRATER);
	ClearAdvice(AdviceType::ADVICE_PLANT_NOT_ON_GRAVE);
	ClearAdvice(AdviceType::ADVICE_PLANT_NEED_POT);
	ClearAdvice(AdviceType::ADVICE_PLANT_WRONG_ART_TYPE);
	ClearAdvice(AdviceType::ADVICE_PLANT_ONLY_ON_LILYPAD);
	ClearAdvice(AdviceType::ADVICE_PLANT_ONLY_ON_MAGNETSHROOM);
	ClearAdvice(AdviceType::ADVICE_PLANT_ONLY_ON_FUMESHROOM);
	ClearAdvice(AdviceType::ADVICE_PLANT_ONLY_ON_KERNELPULT);
	ClearAdvice(AdviceType::ADVICE_PLANT_ONLY_ON_SUNFLOWER);
	ClearAdvice(AdviceType::ADVICE_PLANT_ONLY_ON_SPIKEWEED);
	ClearAdvice(AdviceType::ADVICE_PLANT_ONLY_ON_MELONPULT);
	ClearAdvice(AdviceType::ADVICE_PLANT_ONLY_ON_REPEATERS);
	ClearAdvice(AdviceType::ADVICE_PLANT_NOT_PASSED_LINE);
	ClearAdvice(AdviceType::ADVICE_PLANT_GRAVEBUSTERS_ON_GRAVES);
	ClearAdvice(AdviceType::ADVICE_PLANT_LILYPAD_ON_WATER);
	ClearAdvice(AdviceType::ADVICE_PLANT_TANGLEKELP_ON_WATER);
	ClearAdvice(AdviceType::ADVICE_PLANT_SEASHROOM_ON_WATER);
	ClearAdvice(AdviceType::ADVICE_PLANT_POTATOE_MINE_ON_LILY);
	ClearAdvice(AdviceType::ADVICE_SURVIVE_FLAGS);

	if (IsCoopHost() && mCursorObject->mCursorType == CURSOR_TYPE_PLANT_FROM_BANK)
	{
		const int slot = mCursorObject->mSeedBankIndex;
		if (slot < 0 || slot >= mSeedBank->mNumPackets)
		{
			ClearCursor();
			return;
		}
		if (mCoopGrabbedSlotVersion != mSeedBank->mSeedPackets[slot].mCoopSlotVersion)
		{
			RefreshSeedPacketFromCursor();
			return;
		}
	}
	const int theOperator = IsCoopHost() && mCursorObject->mCursorType == CURSOR_TYPE_PLANT_FROM_BANK &&
		RelayCoop::SlotOwner(mCursorObject->mSeedBankIndex) == RelayCoop::Role::P2 ? 1 : 0;
	if (theOperator == 1 && !CoopPartnerTakeover())
	{
		RefreshSeedPacketFromCursor();
		return;
	}
	if (!CommitPlanting(*mCursorObject, theOperator, aGridX, aGridY, aPlantingSeedType, x, y))
		return;

	if (mTutorialState == TutorialState::TUTORIAL_LEVEL_1_PLANT_PEASHOOTER)
	{
		SetTutorialState(mPlants.mSize >= 2 ? TutorialState::TUTORIAL_LEVEL_1_COMPLETED : TutorialState::TUTORIAL_LEVEL_1_REFRESH_PEASHOOTER);
	}
	else if (mTutorialState == TutorialState::TUTORIAL_LEVEL_2_PLANT_SUNFLOWER)
	{
		int aSunFlowersCount = CountSunFlowers();
		if (aPlantingSeedType == SeedType::SEED_SUNFLOWER && aSunFlowersCount == 2)
		{
			DisplayAdvice("[ADVICE_MORE_SUNFLOWERS]", MessageStyle::MESSAGE_STYLE_TUTORIAL_LEVEL2, AdviceType::ADVICE_NONE);
			if (!mSeedBank->mSeedPackets[1].CanPickUp())
			{
				SetTutorialState(TutorialState::TUTORIAL_LEVEL_2_REFRESH_SUNFLOWER);
			}
			else
			{
				SetTutorialState(TutorialState::TUTORIAL_LEVEL_2_PICK_UP_SUNFLOWER);
			}
		}
		else if (aSunFlowersCount >= 3)
		{
			SetTutorialState(TutorialState::TUTORIAL_LEVEL_2_COMPLETED);
		}
		else if (!mSeedBank->mSeedPackets[1].CanPickUp())
		{
			SetTutorialState(TutorialState::TUTORIAL_LEVEL_2_REFRESH_SUNFLOWER);
		}
		else
		{
			SetTutorialState(TutorialState::TUTORIAL_LEVEL_2_PICK_UP_SUNFLOWER);
		}
	}
	else if (mTutorialState == TutorialState::TUTORIAL_MORESUN_PLANT_SUNFLOWER)
	{
		if (CountSunFlowers() >= 3)
		{
			SetTutorialState(TutorialState::TUTORIAL_MORESUN_COMPLETED);
			DisplayAdvice("[ADVICE_PLANT_SUNFLOWER5]", MessageStyle::MESSAGE_STYLE_TUTORIAL_LATER, AdviceType::ADVICE_PLANT_SUNFLOWER5);
			mTutorialTimer = -1;
		}
		else if (!mSeedBank->mSeedPackets[1].CanPickUp())
		{
			SetTutorialState(TutorialState::TUTORIAL_MORESUN_REFRESH_SUNFLOWER);
		}
		else
		{
			SetTutorialState(TutorialState::TUTORIAL_MORESUN_PICK_UP_SUNFLOWER);
		}
	}

	if (mApp->IsWallnutBowlingLevel())
	{
		mApp->PlaySample(Sexy::SOUND_BOWLING);
	}

	ClearCursor();
}

bool Board::CommitPlanting(CursorObject& theCursor, int theOperator, int aGridX, int aGridY,
	SeedType aPlantingSeedType, int x, int y)
{
	if (aPlantingSeedType >= SEED_EXT_FIRST && mApp->IsRelayRoomMatch() && !mApp->HasSeedType(aPlantingSeedType))
		return false;
	LawnApp::CoopOperatorScope coopScope(*mApp, theOperator);
	if ((theCursor.mCursorType == CURSOR_TYPE_PLANT_FROM_BANK ||
		theCursor.mCursorType == CURSOR_TYPE_PLANT_FROM_USABLE_COIN) &&
		(!mPlants.HasCapacity() || !mApp->CanAddReanimations(4)))
		return false;
	int aPaidSun = 0;
	bool flowerEligible = false;
	if (!mApp->mEasyPlantingCheat && theCursor.mCursorType == CursorType::CURSOR_TYPE_PLANT_FROM_BANK && !HasConveyorBeltSeedBank())
	{
		const auto& packet = mSeedBank->mSeedPackets[theCursor.mSeedBankIndex];
		flowerEligible = packet.IsEligibleForFlowerDiscount();
		aPaidSun = packet.PlantingCost();
		if (!TakeSunMoney(aPaidSun, theOperator))
		{
			return false;
		}
	}

	// upgrades and wall-nut first aid replace the original plant
	PlantsOnLawn aPlantOnLawn;
	GetPlantsOnLawn(aGridX, aGridY, &aPlantOnLawn);
	Plant* aNormalPlant = aPlantOnLawn.mNormalPlant;
	Plant* aPumpkinPlant = aPlantOnLawn.mPumpkinPlant;
	if (aNormalPlant && aNormalPlant->IsUpgradableTo(aPlantingSeedType))
	{
		aNormalPlant->Die();
	}
	bool aWallnutFirstAid = false;
	Plant* aRepairedPlant = nullptr;
	if ((aPlantingSeedType == SeedType::SEED_WALLNUT || aPlantingSeedType == SeedType::SEED_TALLNUT) && aNormalPlant)
	{
		if (aNormalPlant->mSeedType == aPlantingSeedType)
		{
			aWallnutFirstAid = true;
			if (aPlantingSeedType == SeedType::SEED_TALLNUT)
			{
				aRepairedPlant = aNormalPlant;
				aRepairedPlant->mPlantHealth = aRepairedPlant->mPlantMaxHealth;
			}
			else
				aNormalPlant->Die();
		}
	}
	if (aPlantingSeedType == SeedType::SEED_PUMPKINSHELL && aPumpkinPlant)
	{
		if (aPumpkinPlant->mSeedType == SeedType::SEED_PUMPKINSHELL)
		{
			aRepairedPlant = aPumpkinPlant;
			aRepairedPlant->mPlantHealth = aRepairedPlant->mPlantMaxHealth;
		}
	}

	if (theCursor.mCursorType == CursorType::CURSOR_TYPE_PLANT_FROM_GLOVE)
	{
		mApp->mZenGarden->MovePlant(mPlants.DataArrayTryToGet(theCursor.mGlovePlantID), aGridX, aGridY);
	}
	else if (theCursor.mCursorType == CursorType::CURSOR_TYPE_PLANT_FROM_WHEEL_BARROW)
	{
		mApp->mZenGarden->MouseDownWithFullWheelBarrow(x, y);
	}
	else if (theCursor.mCursorType == CursorType::CURSOR_TYPE_PLANT_FROM_USABLE_COIN)
	{
		const int8_t aStarOverride = theCursor.mType == SeedType::SEED_IMITATER
			? theCursor.mGiftImitaterStarLevel : theCursor.mGiftStarLevel;
		const int8_t anImitaterTargetStar = theCursor.mType == SeedType::SEED_IMITATER
			? theCursor.mGiftStarLevel : -1;
		if (!aRepairedPlant && !AddPlant(aGridX, aGridY, theCursor.mType, theCursor.mImitaterType,
			aWallnutFirstAid, false, aStarOverride, anImitaterTargetStar, theCursor.mGiftSlotDamage, theCursor.mGiftChosen))
			return false;
		Coin* aCoin = mCoins.DataArrayTryToGet(theCursor.mCoinID);
		theCursor.mCoinID = CoinID::COINID_NULL;
		if (aCoin)
			aCoin->Die();
	}
	else if (theCursor.mCursorType == CursorType::CURSOR_TYPE_PLANT_FROM_BANK)
	{
		const int aSlot = theCursor.mSeedBankIndex;
		auto& aPacket = mSeedBank->mSeedPackets[aSlot];
		const auto aBonus = aPacket.GetRelaySlotMachineBonus();
		const int aChosenBonus = ChosenSlotBonusPercent(aSlot);
		Plant* aPlant = aRepairedPlant ? aRepairedPlant :
			AddPlant(aGridX, aGridY, theCursor.mType, theCursor.mImitaterType, aWallnutFirstAid, false, -1, -1, aBonus.damagePercent, aChosenBonus);
		if (!aPlant)
			return false;
		if (aRepairedPlant)
		{
			aPlant->mSlotMachinePercent = std::max(aPlant->mSlotMachinePercent, aBonus.damagePercent);
			if (aChosenBonus > aPlant->mGiftChosen)
			{
				aPlant->mGiftChosen = aChosenBonus;
				if (aPlant->mBaseBodyHealth > 0)
				{
					int aPotHealthPercent = 0;
					if (aPlant->mSeedType != SEED_IMITATER)
					{
						if (const Plant* aPot = mPlants.DataArrayTryToGet(static_cast<unsigned int>(aPlant->mSupportingFlowerPot)))
							aPotHealthPercent = aPot->ActiveStarEffects().potCarriedHealthPercent;
					}
					aPlant->mPlantMaxHealth = aPlant->PlantHealth(aPlant->mBaseBodyHealth,
						aPlant->ImitaterBoostPercent() + aPotHealthPercent);
					aPlant->mPlantHealth = aPlant->mPlantMaxHealth;
				}
			}
		}

		if (aPlant)
		{
			if (!aRepairedPlant)
				aPlant->mPlantedSunCost = aPaidSun;
			else
				aPlant->mPlantedSunCost += aPaidSun;
			if (aPlant->mSeedType == SEED_IMITATER)
				aPlant->mImitaterPaidSun = aPaidSun;
		}

		if (mApp->IsRelayRoomMatch() && mApp->mRelay && !mApp->mRelay->GetRoom().serverAddress.empty())
		{
			const auto seed = theCursor.mType == SEED_IMITATER ? theCursor.mImitaterType : theCursor.mType;
			if (seed >= 0 && seed != SEED_IMITATER)
			{
				++mStagePlantedCounts[seed];
				++mStagePlantSequence;
			}
		}
		CommitFlowerDiscountPlanting(theOperator, flowerEligible);
		aPacket.WasPlanted();
	}
	else
	{
		PVZP_ASSERT(false);
	}

	// Column levels plant a whole column at once
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_COLUMN || HasColumnMutator())
	{
		for (int aRow = 0; aRow < MAX_GRID_SIZE_Y; aRow++)
		{
			if (aRow == aGridY || CanPlantAt(aGridX, aRow, aPlantingSeedType) != PlantingReason::PLANTING_OK)
				continue;

			if (!mPlants.HasCapacity() || !mApp->CanAddReanimations(4))
				break;
			bool aRowWallnutFirstAid = false;
			if (aPlantingSeedType == SeedType::SEED_WALLNUT || aPlantingSeedType == SeedType::SEED_TALLNUT)
			{
				aNormalPlant = GetTopPlantAt(aGridX, aRow, PlantPriority::TOPPLANT_ONLY_NORMAL_POSITION);
				if (aNormalPlant && aNormalPlant->mSeedType == aPlantingSeedType)
				{
					if (aPlantingSeedType == SeedType::SEED_TALLNUT)
					{
						aNormalPlant->mPlantHealth = aNormalPlant->mPlantMaxHealth;
						continue;
					}
					aRowWallnutFirstAid = true;
					aNormalPlant->Die();
				}
			}
			if (aPlantingSeedType == SeedType::SEED_PUMPKINSHELL)
			{
				aPumpkinPlant = GetTopPlantAt(aGridX, aRow, PlantPriority::TOPPLANT_ONLY_PUMPKIN);
				if (aPumpkinPlant && aPumpkinPlant->mSeedType == SeedType::SEED_PUMPKINSHELL)
				{
					aPumpkinPlant->mPlantHealth = aPumpkinPlant->mPlantMaxHealth;
					continue;
				}
			}
			AddPlant(aGridX, aRow, theCursor.mType, theCursor.mImitaterType, aRowWallnutFirstAid);
		}
	}
	return true;
}

Plant* Board::ToolHitTestHelper(const HitResult* theHitResult)
{
	Plant* aPlant = (Plant*)theHitResult->mObject;
	return (aPlant->mSeedType != SeedType::SEED_GRAVEBUSTER || mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN) ? aPlant : nullptr;
}

Plant* Board::ToolHitTest(int theX, int theY)
{
	HitResult aHitResult;
	MouseHitTest(theX, theY, &aHitResult);
	if (aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_PLANT)
	{
		return ToolHitTestHelper(&aHitResult);
	}
	return nullptr;
}

void Board::TutorialArrowShow(int theX, int theY)
{
	TutorialArrowRemove();
	PvzpParticleSystem* aParticle = mApp->AddPvzpParticle(theX, theY, MakeRenderOrder(RenderLayer::RENDER_LAYER_TOP, 0, 0), ParticleEffect::PARTICLE_SEED_PACKET_PICK);
	mTutorialParticleID = mApp->ParticleGetID(aParticle);
}

void Board::TutorialArrowRemove()
{
	mApp->RemoveParticle(mTutorialParticleID);
	mTutorialParticleID = ParticleSystemID::PARTICLESYSTEMID_NULL;
}

void Board::MouseDownWithTool(int x, int y, int theClickCount, CursorType theCursorType)
{
	if (theClickCount < 0)
	{
		ClearCursor();
		mApp->PlayFoley(FoleyType::FOLEY_DROP);
		return;
	}

	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
	{
		mApp->mZenGarden->MouseDownWithTool(x, y, theCursorType);
		return;
	}
	if (mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM)
	{
		mChallenge->TreeOfWisdomTool(x, y);
		return;
	}

	Plant* aPlant = ToolHitTest(x, y);
	if (theCursorType == CURSOR_TYPE_GLOVE && HasSuperGlove())
	{
		if (mPaused || mApp->mGameScene != SCENE_PLAYING)
			return;
		if (!aPlant)
		{
			const Point aTarget = SuperGloveTarget(x, y);
			aPlant = GetTopPlantAt(aTarget.mX, aTarget.mY, PlantPriority::TOPPLANT_ANY);
		}
		if (aPlant)
		{
			auto* aMain = GetTopPlantAt(aPlant->mPlantCol, aPlant->mRow, PlantPriority::TOPPLANT_ONLY_NORMAL_POSITION);
			if (aMain)
				aPlant = aMain;
			else if (auto* aPumpkin = GetTopPlantAt(aPlant->mPlantCol, aPlant->mRow, PlantPriority::TOPPLANT_ONLY_PUMPKIN))
				aPlant = aPumpkin;
		}
		if (!aPlant || !MoveSuperGloveStack(aPlant, aPlant->mPlantCol, aPlant->mRow, true))
		{
			mApp->PlaySample(SOUND_BUZZER);
			return;
		}
		mCursorObject->mType = aPlant->mSeedType;
		mCursorObject->mImitaterType = aPlant->mImitaterType;
		mCursorObject->mCursorType = CURSOR_TYPE_PLANT_FROM_GLOVE;
		mCursorObject->mGlovePlantID = static_cast<PlantID>(mPlants.DataArrayGetID(aPlant));
		mApp->PlaySample(SOUND_TAP);
		return;
	}
	if (aPlant == nullptr)
	{
		mApp->PlayFoley(FoleyType::FOLEY_DROP);
	}
	else if (theCursorType == CursorType::CURSOR_TYPE_SHOVEL)
	{
		if (!TryShovelPlant(aPlant, 0))
			mApp->PlayFoley(FoleyType::FOLEY_DROP);
	}

	ClearCursor();
}

bool Board::TryShovelPlant(Plant* plant, int theOperator)
{
	if (theOperator != 0 || !plant || plant->mDead || IsGoldenSunflower(plant) || IsGoldenFlowerPot(plant))
		return false;
	if (IsRelayScorePrep() && ((mApp->mRelay && mApp->mRelay->GetRoom().prepSelfReady) || (mApp->mAugmentTestActive && mTestScorePrepReady)))
		return false;
	const int aPrepRefund = IsRelayScorePrep() ? std::max(0, plant->mPlantedSunCost) : 0;
	mApp->PlayFoley(FoleyType::FOLEY_USE_SHOVEL);
	++mPlantsShoveled;
	plant->Die();
	if (aPrepRefund > 0)
		AddSunMoney(aPrepRefund);
	if (plant->mSeedType == SEED_CATTAIL && IsPoolSquare(plant->mPlantCol, plant->mRow) &&
		!GetTopPlantAt(plant->mPlantCol, plant->mRow, TOPPLANT_ONLY_UNDER_PLANT) &&
		GetTopPlantAt(plant->mPlantCol, plant->mRow, TOPPLANT_ONLY_PUMPKIN))
	{
		LawnApp::CoopOperatorScope coopScope(*mApp, plant->mCoopOperator);
		NewPlant(plant->mPlantCol, plant->mRow, SEED_LILYPAD, SEED_NONE);
	}
	if (mTutorialState == TUTORIAL_SHOVEL_DIG || mTutorialState == TUTORIAL_SHOVEL_KEEP_DIGGING)
		SetTutorialState(CountPlantByType(SEED_PEASHOOTER) == 0 ? TUTORIAL_SHOVEL_COMPLETED : TUTORIAL_SHOVEL_KEEP_DIGGING);
	return true;
}

Plant* Board::SpecialPlantHitTest(int x, int y)
{
	for (Plant* aPlant : mPlants)
	{
		if (aPlant->mDead)
			continue;
		if (aPlant->mSeedType == SeedType::SEED_PUMPKINSHELL)
		{
			float aMinDist = GetTopPlantAt(aPlant->mPlantCol, aPlant->mRow, PlantPriority::TOPPLANT_ONLY_NORMAL_POSITION) ? 25 : 0;
			float aDistance = Distance2D(x, y, aPlant->mX + 40, aPlant->mY + 40);
			if (aDistance >= aMinDist && aDistance <= 50 && y > aPlant->mY + 25)
			{
				return aPlant;
			}
		}
		else if (Plant::IsFlying(aPlant->mSeedType))
		{
			if (Distance2D(x, y, aPlant->mX + 40, aPlant->mY) < 15)
			{
				return aPlant;
			}
		}
	}
	return nullptr;
}

bool Board::MouseHitTestPlant(int x, int y, HitResult* theHitResult)
{
	if (mCursorObject->mCursorType == CursorType::CURSOR_TYPE_COBCANNON_TARGET || mCursorObject->mCursorType == CursorType::CURSOR_TYPE_HAMMER)
		return false;

	// A pumpkin shell must not swallow a normal click on the cannon beneath it.
	// Tools still use their original targeting order.
	if (mCursorObject->mCursorType == CURSOR_TYPE_NORMAL && IsCoopHost())
	{
		for (Plant* cannon : mPlants)
		{
			if (!cannon->CanAimCobCannon() || !cannon->GetPlantRect().Contains(x, y))
				continue;
			theHitResult->mObject = cannon;
			theHitResult->mObjectType = OBJECT_TYPE_PLANT;
			return true;
		}
	}

	Plant* aPlant = SpecialPlantHitTest(x, y);
	if (aPlant)
	{
		theHitResult->mObject = aPlant;
		theHitResult->mObjectType = GameObjectType::OBJECT_TYPE_PLANT;
		return true;
	}

	int aGridX = PixelToGridX(x, y);
	int aGridY = PixelToGridY(x, y);
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
	{
		aPlant = GetTopPlantAt(aGridX, aGridY, PlantPriority::TOPPLANT_ZEN_TOOL_ORDER);
		if (mCursorObject->mCursorType == CursorType::CURSOR_TYPE_WATERING_CAN && (!aPlant || !mApp->mZenGarden->PlantCanBeWatered(aPlant)))
		{
			Plant* aTopPlant = GetTopPlantAt(PixelToGridX(x - 30, y - 20), PixelToGridY(x - 30, y - 20), PlantPriority::TOPPLANT_ZEN_TOOL_ORDER);
			if (aTopPlant && mApp->mZenGarden->PlantCanBeWatered(aTopPlant))
			{
				aPlant = aTopPlant;
			}
		}
	}
	else
	{
		aPlant = GetTopPlantAt(aGridX, aGridY, PlantPriority::TOPPLANT_DIGGING_ORDER);
		if (aPlant && (aPlant->mSeedType == SeedType::SEED_LILYPAD || aPlant->mSeedType == SeedType::SEED_FLOWERPOT))
		{
			if (GetTopPlantAt(aGridX, aGridY, PlantPriority::TOPPLANT_ONLY_PUMPKIN))
			{
				return false;
			}
		}
	}

	if (aPlant == nullptr)
	{
		return false;
	}
	if (mCursorObject->mCursorType == CursorType::CURSOR_TYPE_CHOCOLATE && !mApp->mZenGarden->PlantCanHaveChocolate(aPlant))
	{
		theHitResult->mObject = nullptr;
		theHitResult->mObjectType = GameObjectType::OBJECT_TYPE_NONE;
		return false;
	}

	theHitResult->mObject = aPlant;
	theHitResult->mObjectType = GameObjectType::OBJECT_TYPE_PLANT;
	return true;
}

bool Board::MouseHitTest(int x, int y, HitResult* theHitResult)
{
	if (Chat::Hit(*this, x + mX, y + mY) || mBoardFadeOutCounter >= 0 || IsScaryPotterDaveTalking())
	{
		theHitResult->mObject = nullptr;
		theHitResult->mObjectType = GameObjectType::OBJECT_TYPE_NONE;
		return false;
	}

	if (mMenuButton->IsMouseOver() && CanInteractWithBoardButtons())
	{
		theHitResult->mObjectType = GameObjectType::OBJECT_TYPE_MENU_BUTTON;
		return true;
	}
	else if (mStoreButton && mStoreButton->IsMouseOver() && CanInteractWithBoardButtons())
	{
		theHitResult->mObjectType = GameObjectType::OBJECT_TYPE_STORE_BUTTON;
		return true;
	}

	Rect aShovelButtonRect = GetShovelButtonRect();
	if (mSeedBank->MouseHitTest(x, y, theHitResult))
	{
		if (mCursorObject->mCursorType == CursorType::CURSOR_TYPE_NORMAL ||
			mCursorObject->mCursorType == CursorType::CURSOR_TYPE_COBCANNON_TARGET ||
			mCursorObject->mCursorType == CursorType::CURSOR_TYPE_HAMMER ||
			(HasSuperGlove() && (mCursorObject->mCursorType == CURSOR_TYPE_GLOVE || mCursorObject->mCursorType == CURSOR_TYPE_PLANT_FROM_GLOVE)))
			return true;
	}
	if (mShowShovel && aShovelButtonRect.Contains(x, y) && CanInteractWithBoardButtons())
	{
		theHitResult->mObjectType = GameObjectType::OBJECT_TYPE_SHOVEL;
		return true;
	}
	if (GetSuperGloveButtonRect().Contains(x, y) && CanInteractWithBoardButtons(false))
	{
		theHitResult->mObjectType = OBJECT_TYPE_GLOVE;
		return true;
	}

	if (mCursorObject->mCursorType == CursorType::CURSOR_TYPE_NORMAL || mCursorObject->mCursorType == CursorType::CURSOR_TYPE_HAMMER)
	{
		Coin* aTopCoin = nullptr;
		for (Coin* aCoin : mCoins)
		{
			if (aCoin->mDead)
				continue;
			HitResult aHitResultCoin;
			if (aCoin->MouseHitTest(x, y, &aHitResultCoin))
			{
				aCoin = (Coin*)aHitResultCoin.mObject;
				if (aTopCoin == nullptr || aCoin->mRenderOrder >= aTopCoin->mRenderOrder)
				{
					theHitResult->mObjectType = aHitResultCoin.mObjectType;
					theHitResult->mObject = aCoin;
					aTopCoin = aCoin;
				}
			}
		}
		if (aTopCoin)
		{
			return true;
		}
	}

	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
	{
		bool canClick = false;
		if (mCursorObject->mCursorType == CursorType::CURSOR_TYPE_CHOCOLATE && !mApp->mZenGarden->IsStinkyHighOnChocolate())
		{
			canClick = true;
		}
		else if (mCursorObject->mCursorType == CursorType::CURSOR_TYPE_NORMAL && mApp->mZenGarden->IsStinkySleeping())
		{
			canClick = true;
		}

		GridItem* aStinky = mApp->mZenGarden->GetStinky();
		if (canClick && aStinky)
		{
			Rect aStinkyRect(aStinky->mPosX - 6, aStinky->mPosY - 10, 84, 90);
			if (aStinkyRect.Contains(x, y))
			{
				theHitResult->mObjectType = GameObjectType::OBJECT_TYPE_STINKY;
				return true;
			}
		}
	}
	if (mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM)
	{
		if (mCursorObject->mCursorType == CursorType::CURSOR_TYPE_TREE_FOOD && mChallenge->TreeOfWisdomHitTest(x, y, theHitResult))
		{
			return true;
		}
	}
	if ((mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN || mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM) && CanInteractWithBoardButtons())
	{
		for (int i = static_cast<int>(GameObjectType::OBJECT_TYPE_WATERING_CAN); i <= static_cast<int>(GameObjectType::OBJECT_TYPE_NEXT_GARDEN); i++)
		{
			GameObjectType aTool = static_cast<GameObjectType>(i);
			if (CanUseGameObject(aTool) && (aTool != GameObjectType::OBJECT_TYPE_TREE_FOOD || mChallenge->TreeOfWisdomCanFeed()))
			{
				Rect aButtonRect = GetShovelButtonRect();
				if (aTool == GameObjectType::OBJECT_TYPE_NEXT_GARDEN)
				{
					aButtonRect.mX = 564;
				}
				else
				{
					GetZenButtonRect(aTool, aButtonRect);
				}

				if (aButtonRect.Contains(x, y))
				{
					theHitResult->mObjectType = (GameObjectType)aTool;
					return true;
				}
			}
		}
	}

	if (MouseHitTestPlant(x, y, theHitResult))
		return true;

	if (mApp->IsScaryPotterLevel() &&
		mCursorObject->mCursorType == CursorType::CURSOR_TYPE_NORMAL &&
		mChallenge->mChallengeState != ChallengeState::STATECHALLENGE_SCARY_POTTER_MALLETING &&
		mApp->mGameScene == GameScenes::SCENE_PLAYING &&
		mApp->GetDialog(Dialogs::DIALOG_GAME_OVER) == nullptr &&
		mApp->GetDialog(Dialogs::DIALOG_CONTINUE) == nullptr)
	{
		GridItem* aScaryPot = GetGridItemAt(GridItemType::GRIDITEM_SCARY_POT, PixelToGridX(x, y), PixelToGridY(x, y));
		if (aScaryPot)
		{
			theHitResult->mObject = aScaryPot;
			theHitResult->mObjectType = GameObjectType::OBJECT_TYPE_SCARY_POT;
			return true;
		}
	}

	if (mApp->IsSlotMachineLevel())
	{
		Rect aSlotMachineHandleRect = mChallenge->SlotMachineGetHandleRect();
		if (aSlotMachineHandleRect.Contains(x, y) && mChallenge->mChallengeState == ChallengeState::STATECHALLENGE_NORMAL && !HasLevelAwardDropped())
		{
			theHitResult->mObjectType = GameObjectType::OBJECT_TYPE_SLOT_MACHINE_HANDLE;
			return true;
		}
	}

	theHitResult->mObject = nullptr;
	theHitResult->mObjectType = GameObjectType::OBJECT_TYPE_NONE;
	return false;
}

void Board::PickUpTool(GameObjectType theObjectType)
{
	if (mPaused || (mApp->mGameScene != GameScenes::SCENE_PLAYING && !mCutScene->IsInShovelTutorial()))
		return;

	switch (theObjectType)
	{
	case GameObjectType::OBJECT_TYPE_SHOVEL:
		if (mTutorialState == TutorialState::TUTORIAL_SHOVEL_PICKUP)
		{
			SetTutorialState(TutorialState::TUTORIAL_SHOVEL_DIG);
		}
		mCursorObject->mCursorType = CursorType::CURSOR_TYPE_SHOVEL;
		mApp->PlayFoley(FoleyType::FOLEY_SHOVEL);
		break;

	case GameObjectType::OBJECT_TYPE_WATERING_CAN:
		if (mTutorialState == TutorialState::TUTORIAL_ZEN_GARDEN_PICKUP_WATER)
		{
			mTutorialState = TutorialState::TUTORIAL_ZEN_GARDEN_WATER_PLANT;
			DisplayAdvice("[ADVICE_ZEN_GARDEN_WATER_PLANT]", MessageStyle::MESSAGE_STYLE_ZEN_GARDEN_LONG, AdviceType::ADVICE_NONE);
			TutorialArrowRemove();
		}
		mCursorObject->mCursorType = CursorType::CURSOR_TYPE_WATERING_CAN;
		mApp->PlayFoley(FoleyType::FOLEY_DROP);
		break;

	case GameObjectType::OBJECT_TYPE_FERTILIZER:
		if (mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_FERTILIZER] > PURCHASE_COUNT_OFFSET)
		{
			mCursorObject->mCursorType = CursorType::CURSOR_TYPE_FERTILIZER;
			mApp->PlayFoley(FoleyType::FOLEY_DROP);
		}
		else
		{
			mApp->PlaySample(Sexy::SOUND_BUZZER);
		}
		break;

	case GameObjectType::OBJECT_TYPE_BUG_SPRAY:
		if (mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_BUG_SPRAY] > PURCHASE_COUNT_OFFSET)
		{
			mCursorObject->mCursorType = CursorType::CURSOR_TYPE_BUG_SPRAY;
			mApp->PlayFoley(FoleyType::FOLEY_DROP);
		}
		else
		{
			mApp->PlaySample(Sexy::SOUND_BUZZER);
		}
		break;

	case GameObjectType::OBJECT_TYPE_PHONOGRAPH:
		mCursorObject->mCursorType = CursorType::CURSOR_TYPE_PHONOGRAPH;
		mApp->PlayFoley(FoleyType::FOLEY_DROP);
		break;

	case GameObjectType::OBJECT_TYPE_CHOCOLATE:
		if (mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_CHOCOLATE] > PURCHASE_COUNT_OFFSET)
		{
			mCursorObject->mCursorType = CursorType::CURSOR_TYPE_CHOCOLATE;
			mApp->PlayFoley(FoleyType::FOLEY_DROP);
		}
		else
		{
			mApp->PlaySample(Sexy::SOUND_BUZZER);
		}
		break;

	case GameObjectType::OBJECT_TYPE_GLOVE:
		mCursorObject->mCursorType = CursorType::CURSOR_TYPE_GLOVE;
		mApp->PlayFoley(FoleyType::FOLEY_DROP);
		break;

	case GameObjectType::OBJECT_TYPE_MONEY_SIGN:
		mCursorObject->mCursorType = CursorType::CURSOR_TYPE_MONEY_SIGN;
		mApp->PlayFoley(FoleyType::FOLEY_DROP);
		break;

	case GameObjectType::OBJECT_TYPE_WHEELBARROW:
		mCursorObject->mCursorType = CursorType::CURSOR_TYPE_WHEEELBARROW;
		mApp->PlayFoley(FoleyType::FOLEY_DROP);
		break;

	case GameObjectType::OBJECT_TYPE_TREE_FOOD:
		if (mChallenge->TreeOfWisdomCanFeed())
		{
			if (mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_TREE_FOOD] > PURCHASE_COUNT_OFFSET)
			{
				mCursorObject->mCursorType = CursorType::CURSOR_TYPE_TREE_FOOD;
				mApp->PlayFoley(FoleyType::FOLEY_DROP);
			}
			else
			{
				mApp->PlaySample(Sexy::SOUND_BUZZER);
			}
		}
		break;

	default:
		PVZP_ASSERT(false);
		break;
	}

	mCursorObject->mType = SeedType::SEED_NONE;
}

namespace
{
struct BattleChatBounds
{
	Rect viewport, safe, entry;
	int bankBottom;
};

BattleChatBounds GetBattleChatBounds(const LawnApp& app, const Board* board = nullptr)
{
	const auto* display = app.mGLInterface.get();
	const Rect viewport = display ? display->GetLogicalViewport() : Rect(0, 0, BOARD_WIDTH, BOARD_HEIGHT);
	const Rect safe = display ? display->GetSafeLogicalArea() : viewport;
	const int defaultBank = IMAGE_SEEDBANK ? IMAGE_SEEDBANK->GetHeight() : 87;
	const int rawBank = (board && board->mSeedBank && board->mSeedBank->mY >= 0)
		? (board->mY + board->mSeedBank->mY + board->mSeedBank->mHeight)
		: defaultBank;
	const int bank = std::max(rawBank, defaultBank);
	constexpr int kChatButtonSize = 48;
	constexpr int kChatLeftMargin = 10;
	constexpr int kChatBottomMargin = 10;
	constexpr int kMaxLeftSafeInset = 48;
	const int screenLeft = viewport.mX;
	const int safeLeft = std::clamp(safe.mX - viewport.mX, 0, kMaxLeftSafeInset);
	const int entryX = screenLeft + safeLeft + kChatLeftMargin;
	const int entryY = viewport.mY + viewport.mHeight - kChatButtonSize - kChatBottomMargin;
	return {viewport, safe, Rect(entryX, entryY, kChatButtonSize, kChatButtonSize), bank};
}
} // namespace

Board::TeammateAvatarLayout Board::TeammateAvatarLayout::Compute(const Rect& viewport, const Rect& safeIn,
	const Rect& chatEntry, int bankBottom, int boardX, int boardY, int count)
{
	Rect safe = safeIn;
	const float leftExt = static_cast<float>(std::max(0, -safe.mX));
	const float t = std::clamp(leftExt / 120.0f, 0.0f, 1.0f);
	const int margin = static_cast<int>(std::lround(std::lerp(
		static_cast<float>(CompactMargin), 14.0f, t)));
	const int x = safe.mX + margin;
	safe.Offset(-boardX, -boardY);

	// The progress strip and incoming sun labels share the bank's top HUD band.
	// Keep reserving it while spectating, even when the local gift bank moves to the bottom.
	const int seedBankBottom = bankBottom - boardY;
	const int top = std::max({seedBankBottom + 20, 110 - boardY, safe.mY + 6});
	const int bottom = chatEntry.mY - boardY - 10;
	const int available = std::max(0, bottom - top);
	int size = std::min(static_cast<int>(std::lround(std::lerp(
		static_cast<float>(CompactSize), 64.0f, t))), std::max(0, safe.mWidth - margin * 2));
	// At 4:3 the six-pixel margin leaves 34 pixels before the first plantable column.
	if (x <= CompactMargin)
		size = std::min(size, LAWN_XMIN - x);
	int gap = static_cast<int>(std::lround(std::lerp(8.0f, 14.0f, t)));
	if (available < count * size + (count - 1) * gap)
	{
		gap = std::max(0, available - count * size) / std::max(1, count - 1);
		size = std::min(size, available / std::max(1, count));
	}
	const float stack = std::clamp(static_cast<float>(-x - size) / 40.0f, 0.0f, 1.0f);
	return {safe, viewport.mX - boardX, x - boardX, top, bottom, size, gap, count, stack};
}

Rect Board::TeammateAvatarLayout::GetTeammateAvatarRect(int index, bool pool, bool roof) const
{
	const int step = size + gap;
	const int stackedY = top + index * step;
	const int mowerGaps = pool ? MAX_GRID_SIZE_Y / 2 : MAX_GRID_SIZE_Y - 1;
	if (stack == 1.0f || count > mowerGaps)
		return Rect(x, stackedY, size, size);

	// Keep the narrow layout between the parked mowers while the portraits still cross into the lawn.
	const int row = pool ? index * 2 : index;
	const int rowGap = (LawnEnvironment::GridDrawY(0, row, pool, roof) + LawnEnvironment::GridDrawY(0, row + 1, pool, roof)) / 2;
	const int mowerCenter = roof ? 75 : (pool && row == 2 ? 72 : 80);
	const int compactY = std::clamp(rowGap + mowerCenter - size / 2, stackedY,
		bottom - size - (count - index - 1) * step);
	return Rect(x, static_cast<int>(std::lround(std::lerp(static_cast<float>(compactY),
		static_cast<float>(stackedY), stack))), size, size);
}

Board::TeammateAvatarLayout Board::ComputeTeammateAvatarLayout(const LawnApp& app, int count, const Board* board)
{
	auto [viewport, safe, entry, bankBottom] = GetBattleChatBounds(app, board);
	return TeammateAvatarLayout::Compute(viewport, safe, entry, bankBottom,
		board ? board->mX : 0, board ? board->mY : 0, count);
}

namespace
{
struct RelayPortraitLayout
{
	static constexpr int CompactSize = Board::TeammateAvatarLayout::CompactSize;
	static constexpr int CompactMargin = Board::TeammateAvatarLayout::CompactMargin;
	Board::TeammateAvatarLayout inner;
	Rect safeArea;
	int visibleLeft;
	int x;
	int top;
	int bottom;
	int size;
	int gap;
	int count;
	float stack;

	Rect Portrait(Board& board, int index) const
	{
		return inner.GetTeammateAvatarRect(index, board.StageHasPool(), board.StageHasRoof());
	}
};

RelayPortraitLayout GetRelayPortraitLayout(const Board& board, int count)
{
	const auto inner = Board::ComputeTeammateAvatarLayout(*board.mApp, count, &board);
	return {inner, inner.safeArea, inner.visibleLeft, inner.x, inner.top, inner.bottom, inner.size, inner.gap, inner.count, inner.stack};
}

bool RelayPortraitsInteractive(const Board& board, const RelayClient& relay)
{
	const auto& room = relay.GetRoom();
	return !Chat::IsOpen() && board.mApp->mGameScene == SCENE_PLAYING && (!relay.IsRoom() ||
		((room.phase == 'P' || relay.IsInScorePrep()) && room.finish == RelayClient::FinishKind::None && !board.mApp->IsLeavingRelayRoom()));
}

int HitRelayPortrait(Board& board, const RelayClient& relay, int x, int y)
{
	const int count = static_cast<int>(relay.Teammates().size());
	if (count == 0 || !RelayPortraitsInteractive(board, relay))
		return -1;
	const auto layout = GetRelayPortraitLayout(board, count);
	if (layout.size > 0)
	{
		for (int i = 0; i < count; ++i)
		{
			if (layout.Portrait(board, i).Contains(x, y))
				return i;
		}
	}
	return -1;
}
}


constexpr int WaveProgressMeterY = 575;

namespace
{
const Rect SpectatorReturn(631, 528, 157, 44);

Board::SpectatorGiftBankLayout GiftBank(Board& board)
{
	const auto* relay = board.mApp->mRelay.get();
	if (!relay || !relay->SpectatorTarget() || (!relay->SpectatorSnapshot() && !relay->HasSyncV2SpectatorView()) || relay->GetRoom().observerSeat ||
		Chat::IsOpen() || !board.mSeedBank || !board.mSeedBank->mNumPackets)
		return {};
	const int count = Board::SpectatorGiftBankLayout::OwnedSlotCount(board.mSeedBank->mNumPackets,
		board.IsCoopHost() ? RelayCoop::Role::P1 : RelayCoop::Role::Solo);
	if (count <= 0)
		return {};
	const auto bounds = GetBattleChatBounds(*board.mApp, &board);
	const int bankHeight = IMAGE_SEEDBANK ? IMAGE_SEEDBANK->GetHeight() : 87;
	return Board::ComputeSpectatorGiftBankLayout(bounds.safe, bounds.entry, board.mX, board.mY,
		board.GetSeedBankHudX(), count, bankHeight);
}
#if defined(PVZ_RELAY_ONLINE) && defined(__ANDROID__)
const Rect SpectatorResume(100, 107, 268, 44);
#else
const Rect SpectatorResume(516, 107, 268, 44);
#endif
#if !defined(PVZ_RELAY_ONLINE) || !defined(__ANDROID__)
Rect SpectatorSupportGiftRect(Board& board, const RelayClient& relay, int seat)
{
	const auto teammates = relay.Teammates();
	const auto target = std::ranges::find_if(teammates, [seat](const auto& teammate) { return teammate.seat == seat; });
	if (target == teammates.end())
		return Rect(0, 0, 0, 0);
	const auto layout = GetRelayPortraitLayout(board, static_cast<int>(teammates.size()));
	if (layout.size == 0)
		return Rect();
	const auto portrait = layout.Portrait(board, static_cast<int>(target - teammates.begin()));
	const auto label = board.mApp->GetString("RELAY_SPECTATOR_GIVE_SUN", "Gift Sun");
	const int height = IMAGE_BUTTON_LEFT->GetHeight();
	return Rect(portrait.mX + portrait.mWidth + 6, portrait.mY + (portrait.mHeight - height) / 2,
		GetStoneButtonWidth(112, label), height);
}

const RelayClient::RoomMember* OpenSupportGiftMember(const RelayClient& relay, uint64_t memberId)
{
	if (!memberId || relay.BlocksBattle() || relay.SpectatorTarget())
		return nullptr;
	const auto& members = relay.GetRoom().members;
	const auto member = std::ranges::find_if(members, [memberId](const auto& entry)
	{
		return entry.id == memberId && entry.online;
	});
	return member != members.end() ? &*member : nullptr;
}
#endif

Rect SpectatorResumeRect(const Board& board)
{
	auto rect = SpectatorResume;
	if (board.mApp->mRelay->SpectatorTarget())
		rect.mY = std::max(rect.mY, board.mSeedBank->mY + board.mSeedBank->mHeight + 47);
	return rect;
}

int AugmentRowY(const LawnApp& app)
{
	const int belowTools = (IMAGE_SHOVELBANK ? IMAGE_SHOVELBANK->GetHeight() : 72) + 4;
	const auto* board = app.mBoard;
	const int belowMenu = board && board->mMenuButton
		? board->GetTopHudMenuY(board->mMenuButton->mWidth) + board->mMenuButton->mHeight + 6
		: 42;
	return std::max(belowTools, belowMenu);
}

Rect AugmentButtonRect(const LawnApp& app, const std::string& theLabel)
{
	const int aWidth = GetStoneButtonWidth(104, theLabel);
	return Rect(CoopHudView::GetLayout(app).RightAnchor(BOARD_WIDTH - 2) - aWidth,
		AugmentRowY(app), aWidth, IMAGE_BUTTON_LEFT ? IMAGE_BUTTON_LEFT->GetHeight() : 46);
}

const RelayClient::RoomMember* RelayMemberBySeat(const RelayClient& relay, int seat)
{
	const auto& members = relay.GetRoom().members;
	const auto member = std::find_if(members.begin(), members.end(), [seat](const auto& member) {
		return member.seat == seat;
	});
	return member != members.end() ? &*member : nullptr;
}

Rect SpectatorGiftRect(LawnApp* theApp)
{
	const auto anAugment = AugmentButtonRect(*theApp, theApp->GetString("RELAY_AUGMENT_LIST", "Augments"));
	const int aWidth = GetStoneButtonWidth(112, theApp->GetString("RELAY_GIFT_TOUCH", "Gift"));
	return Rect(anAugment.mX - aWidth - 6, anAugment.mY, aWidth, anAugment.mHeight);
}

int SpectatorSunGiftTarget(const RelayClient& relay)
{
	if (!relay.GetRoom().observerSeat && relay.GetSpectatorStatus() == RelayClient::SpectatorStatus::Watching && relay.IsSpectateViewActive())
		return relay.SpectatorTarget();
	return 0;
}
}

bool Board::HasBattleAugmentButton() const
{
	if (mApp->mAugmentTestActive && mApp->mGameScene == SCENE_PLAYING &&
		mTestRoom.finish == RelayClient::FinishKind::None && !mTestEnemyHexVoteOpen)
		return true;
	if (mApp->HasSoloActiveWarehouseHexes() && mApp->mGameScene == SCENE_PLAYING && !mLevelComplete)
		return true;
	return mApp->IsRelayRoomMatch() && mApp->mGameScene == SCENE_PLAYING &&
		mApp->mRelay->GetRoom().phase == 'P' &&
		mApp->mRelay->GetRoom().finish == RelayClient::FinishKind::None && !mApp->IsLeavingRelayRoom();
}

bool Board::RelayAugmentsContains(int thePage, int x, int y, uint64_t theMemberId) const
{
	return RelayAugmentsContains(*mApp, thePage, x, y, theMemberId);
}

bool Board::RelayAugmentsContains(LawnApp& app, int thePage, int x, int y, uint64_t theMemberId)
{
	(void)theMemberId;
	if (thePage >= 0)
		return true;
	const auto aLabel = app.GetString("RELAY_AUGMENT_LIST", "Augments");
	return AugmentButtonRect(app, aLabel).Contains(x, y);
}

bool Board::HandleRelayAugmentClick(int& thePage, int x, int y, int theClickCount, uint64_t theMemberId)
{
	return !mApp->HasVisibleDialog() && HandleRelayAugmentClick(*mApp, thePage, x, y, theClickCount, theMemberId);
}

bool Board::HandleRelayAugmentClick(LawnApp& app, int& thePage, int x, int y, int theClickCount, uint64_t theMemberId)
{
	if (app.IsLeavingRelayRoom() || !RelayAugmentsContains(app, thePage, x, y, theMemberId))
		return false;
	if (theClickCount <= 0)
		return true;

	const auto aLabel = app.GetString("RELAY_AUGMENT_LIST", "Augments");
	if (AugmentButtonRect(app, aLabel).Contains(x, y))
	{
		if (thePage < 0)
		{
			thePage = 0;
			RelayHexOverviewUi::ResetOnOpen(theMemberId);
		}
		else
		{
			thePage = -1;
			RelayHexOverviewUi::CloseCleanup();
		}
		app.PlaySample(SOUND_GRAVEBUTTON);
		return true;
	}

	if (thePage >= 0)
	{
		bool closeModal = false;
		RelayHexOverviewUi::HandleMouseDown(app, app.mBoard, x, y, theClickCount, theMemberId, closeModal);
		if (closeModal)
			thePage = -1;
		return true;
	}
	return false;
}

bool Board::HandleRelaySpectatorClick(int x, int y, int theClickCount, int thePortrait)
{
	auto& relay = *mApp->mRelay;
	const bool left = theClickCount > 0;
	if (left && relay.SpectatorTarget() && SpectatorReturn.Contains(x, y))
	{
		mRelayAugmentPage = -1;
		mPlantStatusSelected = mPlantStatusPressed = 0;
		relay.ExitSpectate(*mApp);
		return true;
	}
	if (left && relay.HoldsManualPause() && SpectatorResumeRect(*this).Contains(x, y))
	{
		mRelayAugmentPage = -1;
		relay.ExitSpectate(*mApp);
		relay.SetManualPause(false);
		return true;
	}
	if (const int target = SpectatorSunGiftTarget(relay); left && target && SpectatorGiftRect(mApp).Contains(x, y))
	{
		if (relay.GiftSun(*this, target))
			mRelayAugmentPage = -1;
		return true;
	}
#if !defined(PVZ_RELAY_ONLINE) || !defined(__ANDROID__)
	if (mRelaySupportMember && left)
	{
		if (const auto* member = OpenSupportGiftMember(relay, mRelaySupportMember); member &&
			SpectatorSupportGiftRect(*this, relay, member->seat).Contains(x, y))
		{
			if (relay.GiftSun(*this, member->seat))
				mRelaySupportMember = 0;
			return true;
		}
		mRelaySupportMember = 0;
	}
#endif
	if (thePortrait >= 0)
	{
		const int seat = relay.Teammates()[thePortrait].seat;
		if (left)
		{
			if (!relay.SpectatorTarget() && relay.GetRoom().cardGiftSeats &&
				mCursorObject->mCursorType == CursorType::CURSOR_TYPE_PLANT_FROM_BANK)
			{
				if (!relay.GiftPlant(*this, seat))
					mApp->PlaySample(Sexy::SOUND_BUZZER);
				return true;
			}
			const auto action = RelayQuickSunHud::ResolveAvatarClickAction(
				relay.GetRoom().observerSeat != 0, relay.GetRoom().self, relay.SpectatorTarget(), seat);
			mRelaySupportMember = 0;
			mRelayAugmentPage = -1;
			mSpectatorGiftSlot = -1;
			RefreshSeedPacketFromCursor();
			mPlantStatusSelected = mPlantStatusPressed = 0;
			mScoreDockAutoHidePending = false;
			ClearPlantInfoHover();
			if (action == RelayQuickSunHud::AvatarClickAction::ReturnHome)
				relay.ExitSpectate(*mApp);
			else if (action == RelayQuickSunHud::AvatarClickAction::WatchSeat)
				relay.WatchTeammate(seat, *mApp);
		}
#if !defined(PVZ_RELAY_ONLINE) || !defined(__ANDROID__)
		else if (!relay.SpectatorTarget() && !relay.BlocksBattle())
		{
			const auto* member = RelayMemberBySeat(relay, seat);
			mRelaySupportMember = member && member->online && member->id != mRelaySupportMember ? member->id : 0;
		}
#endif
		return true;
	}
	if (const int target = relay.SpectatorTarget())
	{
		if (left)
		{
			const auto bank = GiftBank(*this);
			if (bank.pitch > 0 && bank.sun.Contains(x, y))
			{
				const auto res = RelayQuickSunHud::TryArmBoard(*this, relay, bank.sun, true);
				if (res == RelayQuickSunHud::ArmResult::Armed)
				{
					mSpectatorGiftSlot = -1;
					mRelaySupportMember = 0;
					ClearPlantInfoHover();
				}
				return true;
			}
			HitResult aPacketHit;
			if (GiftBankHit(x, y, &aPacketHit))
			{
				const auto* aPacket = static_cast<const SeedPacket*>(aPacketHit.mObject);
				if (relay.CanGiftPlant(*this, target, aPacket->mIndex))
				{
					relay.BeginSpectatorGift(*aPacket);
					mSpectatorGiftSlot = aPacket->mIndex;
					mSpectatorGiftView = target;
					mSpectatorGiftX = x;
					mSpectatorGiftY = y;
					mSpectatorGiftDragged = false;
				}
				else
				{
					const int aGiftCost = aPacket->PlantingCost(false) + (relay.IsInScorePrep() ? 0 : RelayClient::PlantGiftFee);
					if (SunBalance(0) < aGiftCost)
						mOutOfMoneyCounter = 70;
					mApp->PlaySample(Sexy::SOUND_BUZZER);
				}
			}
			else if (relay.SpectatorSnapshot() || relay.HasSyncV2SpectatorView())
				HandlePlantStatusClick(x, y, true);
		}
		return true;
	}
	return false;
}

static Rect AugmentTestButtonRect(LawnApp& theApp)
{
	const auto layout = CoopHudView::GetLayout(theApp);
	const int aWidth = GetStoneButtonWidth(104, theApp.GetString("HEX_TEST_TOUCH", "Test"));
	const auto aNeighbor = AugmentButtonRect(theApp, theApp.GetString("RELAY_AUGMENT_LIST", "Augments"));
	if (layout.IsWide())
		return Rect(layout.RightAnchor(798) - aWidth, aNeighbor.mY + aNeighbor.mHeight + 6, aWidth, aNeighbor.mHeight);
	return Rect(aNeighbor.mX - aWidth - 6, aNeighbor.mY, aWidth, aNeighbor.mHeight);
}

bool Board::HasAugmentTestControls() const
{
	return mApp->mGameScene == SCENE_PLAYING &&
		((mApp->mAugmentTestEnabled && mApp->mAugmentTestActive) || (mApp->IsLanAugmentTest() && !mApp->mRelay->SpectatorTarget() &&
			!mApp->mRelay->BlocksBattle())) && !mLevelComplete;
}

#include "System/Chat.inl"

struct BattleDockLayout
{
	Rect safe;
	Rect dock;
	Rect tab;
	Rect ready;
	Rect wave;
	bool rightDocked = false;
};

static BattleDockLayout ComputeBattleDockLayout(const Rect& viewport, const Rect& safe, const Rect& leftOccupied,
	int boardX, int boardY, bool scoreMode, bool hasCrest, bool rushing, bool chatOpen, float slideT)
{
	constexpr int kDockHeight = 52;
	constexpr int kDockMaxWidth = 380;
	constexpr int kMinRightDockWidth = 240;
	constexpr int kTabWidth = 52;
	constexpr int kTabHeight = 22;
	constexpr int kWaveSize = 60;
	constexpr int kBottomMargin = 6;
	constexpr int kEdgeMargin = 8;
	constexpr int kProgressMeterRightX = 780;
	constexpr int kRightZoneLeftX = kProgressMeterRightX + kEdgeMargin;
	constexpr int kMaxRightSafeInset = 48;

	const int viewportBottom = viewport.mY + viewport.mHeight - boardY;
	const int bottom = viewportBottom - kBottomMargin;
	const int rawSafeRight = std::max(0, (viewport.mX + viewport.mWidth) - (safe.mX + safe.mWidth));
	const int safeRightInset = std::min(rawSafeRight, kMaxRightSafeInset);
	const int rightBound = viewport.mX + viewport.mWidth - safeRightInset - boardX;
	const int clipLeft = viewport.mX - boardX;
	const Rect clipRect(clipLeft, viewport.mY - boardY, std::max(0, rightBound - clipLeft), viewport.mHeight);

	const int crest = hasCrest ? 6 : 0;
	const int slideOffsetY = int(std::lround((kDockHeight + kBottomMargin + crest) * slideT));

	const int rightZoneRight = rightBound - kEdgeMargin;
	const int rightDockAvail = rightZoneRight - kRightZoneLeftX;
	const bool useRightDock = scoreMode && rightDockAvail >= kMinRightDockWidth;

	if (useRightDock)
	{
		const int width = std::min(kDockMaxWidth, rightDockAvail);
		const int dockX = rightZoneRight - width;
		const Rect dock(dockX, bottom - kDockHeight + slideOffsetY, width, kDockHeight);
		const int center = dock.mX + width / 2;
		// Overlap the upper rim by 2px, then pin the tab as the rim leaves the viewport bottom.
		const Rect tab(center - kTabWidth / 2, std::min(dock.mY - crest - (kTabHeight - 2), viewportBottom - kTabHeight),
			kTabWidth, kTabHeight);
		const int buttonWidth = std::min(132, width / 3);
		const Rect ready(dock.mX + width - buttonWidth - 10, dock.mY + 9, buttonWidth, 34);
		// Place the rush medallion above the expanded tab in the right extension zone, below top-right HUD buttons.
		const int expandedTabTop = bottom - kDockHeight - crest - (kTabHeight - 2);
		const Rect wave(rightZoneRight - kWaveSize, expandedTabTop - kEdgeMargin - kWaveSize, kWaveSize, kWaveSize);
		return {clipRect, dock, tab, ready, wave, true};
	}

	const bool waveInRightExt = rightDockAvail >= kWaveSize;
	const int waveRight = waveInRightExt ? rightZoneRight : std::min(590, rightBound - 6);
	const Rect wave(waveRight - kWaveSize, bottom - kWaveSize, kWaveSize, kWaveSize);
	const int limit = (rushing && !waveInRightExt) ? wave.mX - 6 : std::min(590, rightBound - 6);
	const int left = leftOccupied.mX + leftOccupied.mWidth + kEdgeMargin - boardX;
	const int center = chatOpen ? (left + limit) / 2 :
		std::clamp(safe.mX + safe.mWidth / 2 - boardX, left + 110, std::max(left + 110, limit - 110));
	const int width = std::clamp(2 * std::min(center - left, limit - center), 0, kDockMaxWidth);
	const Rect dock(center - width / 2, bottom - kDockHeight + slideOffsetY, width, kDockHeight);
	const Rect tab(center - kTabWidth / 2, std::min(dock.mY - crest - (kTabHeight - 2), viewportBottom - kTabHeight),
		kTabWidth, kTabHeight);
	const int buttonWidth = std::min(132, width / 3);
	const Rect ready(dock.mX + width - buttonWidth - 10, dock.mY + 9, buttonWidth, 34);
	return {clipRect, dock, tab, ready, wave, false};
}

static BattleDockLayout BattleDock(Board& board)
{
	const auto bounds = GetBattleChatBounds(*board.mApp, &board);
	const bool chatOpen = Chat::IsOpen();
	const Rect leftOccupied = chatOpen ? Chat::layout(board).panel : bounds.entry;
	const bool scoreMode = board.IsRelayScoreMode();
	const bool hasCrest = scoreMode && !board.IsRelayScorePrep() && !board.IsRelayScoreEndless();
	const bool rushing = scoreMode && !board.IsRelayScorePrep() && !board.IsRelayScoreEndless() &&
		board.mScoreRushUnlocked && board.mScoreRushWindowMs > 0 &&
		board.mCurrentWave > 0 && board.mCurrentWave < board.mNumWaves;
	return ComputeBattleDockLayout(bounds.viewport, bounds.safe, leftOccupied,
		board.mX, board.mY, scoreMode, hasCrest, rushing, chatOpen, board.mScoreDockSlideT);
}

static Rect NextWaveButtonRect(Board& board)
{
	if (board.mApp->mRelay || board.mApp->mAugmentTestActive)
		return BattleDock(board).wave;
	const int width = IMAGE_BUTTON_LEFT->GetWidth() + IMAGE_BUTTON_MIDDLE->GetWidth() + IMAGE_BUTTON_RIGHT->GetWidth();
	const int height = IMAGE_BUTTON_LEFT->GetHeight();
	return Rect(590 - width, BOARD_HEIGHT - 4 - height, width, height);
}

static void DockText(Graphics* g, const Rect& rect, std::string_view label, int size, Color color)
{
	auto* font = RelaySlateUi::HudFont(size);
	if (!font || rect.mWidth <= 0 || label.empty())
		return;
	Graphics text(*g);
	const int x = rect.mX + rect.mWidth / 2;
	const int y = RelaySlateUi::BaselineY(rect.mY, rect.mHeight, font);
	const int width = font->StringWidth(label);
	if (width > rect.mWidth)
		text.SetScale(float(rect.mWidth) / width, 1.0f, float(x), float(y));
	PvzpDrawString(&text, label, x, y + 1, font, Color(18, 13, 9), DS_ALIGN_CENTER);
	PvzpDrawString(&text, label, x, y, font, color, DS_ALIGN_CENTER);
}

static void DrawWaveMedallion(Graphics* g, LawnApp& app, const Rect& button, float progress,
	bool hovered, bool enabled, std::string_view label, std::string_view second = {})
{
	RelayDraftUi::DrawHudArt(g, app, RelayDraftUi::HudArt::Medallion, button, false, hovered, enabled);
	const int cx = button.mX + button.mWidth / 2, cy = button.mY + button.mHeight / 2;
	// One batched annulus. Interpolate alpha across a one-pixel fringe on both edges.
	if (IMAGE_WHITEPIXEL)
	{
		constexpr int segments = 64;
		constexpr float tau = 6.2831853f;
		const float radius = button.mWidth * 0.5f - 3;
		const float end = std::clamp(progress, 0.0f, 1.0f);
		TriVertex triangles[(segments + 1) * 6][3];
		int n = 0;
		const auto arc = [&](float from, float to, uint32_t color) {
			const int steps = int(std::ceil((to - from) * segments));
			if (!steps)
				return;
			TriVertex prev[4];
			for (int i = 0; i <= steps; ++i)
			{
				const float angle = tau * (from + (to - from) * i / steps);
				const float dx = std::sin(angle), dy = -std::cos(angle);
				TriVertex edge[4];
				for (int j = 0; j < 4; ++j)
				{
					const float r = radius + j - 1.5f;
					edge[j] = {cx + dx * r, cy + dy * r, 0.5f, 0.5f,
						j == 0 || j == 3 ? color & 0x00FFFFFFu : color};
				}
				if (i)
					for (int j = 0; j < 3; ++j)
					{
						triangles[n][0] = prev[j];
						triangles[n][1] = edge[j];
						triangles[n++][2] = edge[j + 1];
						triangles[n][0] = prev[j];
						triangles[n][1] = edge[j + 1];
						triangles[n++][2] = prev[j + 1];
					}
				std::copy_n(edge, 4, prev);
			}
		};
		arc(0, end, 0xFFFFD357u);
		arc(end, 1, 0xEF231A15u);
		g->DrawTrianglesTex(IMAGE_WHITEPIXEL, triangles, n);
	}
	DockText(g, {cx - 22, cy - (second.empty() ? 9 : 15), 44, 18}, label, 11, Color(255, 234, 161));
	if (!second.empty())
		DockText(g, {cx - 19, cy, 38, 16}, second, 11, Color::White);
}

int Board::GetTopHudMenuY(int theWidth) const
{
	if (IsCoopHost())
		return -10;
	const auto layout = CoopHudView::GetLayout(*mApp);
	const int x = layout.RightAnchor(BOARD_WIDTH - 2) - theWidth;
	int toolRight = 0;
	if (mShowShovel)
	{
		const Rect lastTool = HasSuperGlove() ? GetSuperGloveButtonRect() : GetShovelButtonRect();
		toolRight = lastTool.mX + lastTool.mWidth;
	}
	int bankRight = GetSeedBankHudX() + mSeedBank->mWidth;
	if (mApp->mRelay && mApp->mRelay->SpectatorTarget())
	{
		const auto& hud = mApp->mRelay->CoopHud();
		if (hud && mApp->mRelay->GetRoom().coopRole == RelayCoop::Role::Solo)
			bankRight = std::max(bankRight, CoopHudView::GetLayout(*mApp, static_cast<int>(hud->slots.size())).End() + 12);
	}
	return std::max(toolRight, bankRight) > x ? (IMAGE_SHOVELBANK ? IMAGE_SHOVELBANK->GetHeight() : 72) + 4 : -10;
}

void Board::UpdateTopHudMenu()
{
	if (mApp->mGameMode == GAMEMODE_UPSELL || mApp->mGameMode == GAMEMODE_CHALLENGE_ZEN_GARDEN ||
		mApp->mGameMode == GAMEMODE_TREE_OF_WISDOM)
		return;
	mMenuButton->mX = CoopHudView::GetLayout(*mApp).RightAnchor(BOARD_WIDTH - 2) - mMenuButton->mWidth;
	mMenuButton->mY = GetTopHudMenuY(mMenuButton->mWidth);
}

bool Board::IsPointBlockedByTopHud(int x, int y)
{
	if (mApp->HasVisibleDialog() || mPaused || mApp->mGameScene != SCENE_PLAYING ||
		Chat::Captured() || Chat::Hit(*this, x + mX, y + mY) || mTestEnemyHexVoteOpen ||
		mRelayAugmentPage >= 0) return true;
	if (const auto* room = ActiveRelayRoom(); room && room->finish != RelayClient::FinishKind::None) return true;
	if (mApp->mRelay)
	{
		const auto& room = mApp->mRelay->GetRoom();
		const auto& vote = mApp->mRelay->GetKickVote();
		if (const auto placement = RelayKickVoteUi::ResolveBoardPlacement(
				mApp->IsRelayRoomMatch(), mApp->IsLeavingRelayRoom(), mApp->mSeedChooserScreen != nullptr,
				mApp->mGameScene, room, vote))
		{
			auto kvCtx = RelayKickVoteUi::MakeContextFromApp(*mApp);
			kvCtx.hasSpectateBanner = mApp->mRelay->SpectatorTarget() != 0;
			if (RelayKickVoteUi::Contains(room, vote, *placement, x + mX, y + mY, kvCtx))
				return true;
		}
	}
	if (mMenuButton && !mMenuButton->mBtnNoDraw &&
		Rect(mMenuButton->mX, mMenuButton->mY, mMenuButton->mWidth, mMenuButton->mHeight).Contains(x + mX, y + mY)) return true;
	if (mStoreButton && !mStoreButton->mBtnNoDraw &&
		Rect(mStoreButton->mX, mStoreButton->mY, mStoreButton->mWidth, mStoreButton->mHeight).Contains(x, y)) return true;
	if (HasBattleAugmentButton() && RelayAugmentsContains(mRelayAugmentPage, x, y)) return true;
	if (HasAugmentTestControls() && !mApp->mAugmentTestButtonHidden && AugmentTestButtonRect(*mApp).Contains(x, y)) return true;
	if (LawnWeatherHud::ContainsPoint(this, x, y)) return true;
	if (const auto* relay = mApp->mRelay.get())
	{
		if (HitRelayPortrait(*this, *relay, x, y) >= 0 ||
			(relay->HoldsManualPause() && SpectatorResumeRect(*this).Contains(x, y))) return true;
#if !defined(PVZ_RELAY_ONLINE) || !defined(__ANDROID__)
		if (const auto* member = OpenSupportGiftMember(*relay, mRelaySupportMember))
		{
			auto rect = SpectatorSupportGiftRect(*this, *relay, member->seat);
			if (relay->IsInScorePrep()) rect.mHeight += 18;
			if (rect.Contains(x, y)) return true;
		}
#endif
		if (relay->SpectatorTarget())
		{
			const auto layout = GiftBank(*this);
			auto gift = SpectatorGiftRect(mApp);
			if (relay->IsInScorePrep()) gift.mHeight += 18;
			return (!relay->SpectatorSnapshot() && !relay->HasSyncV2SpectatorView()) || SpectatorReturn.Contains(x, y) ||
				layout.frame.Contains(x, y) || layout.hint.Contains(x, y) ||
				(SpectatorSunGiftTarget(*relay) && gift.Contains(x, y)) ||
				y < mSeedBank->mY + mSeedBank->mHeight ||
				Rect(120, mSeedBank->mY + mSeedBank->mHeight + 2, 432, 30).Contains(x, y) ||
				Rect(600, 572, 200, 28).Contains(x, y);
		}
	}
	if (mSeedBank && mSeedBank->mVisible && mSeedBank->ContainsPoint(x, y)) return true;
	if (mShowShovel && (GetShovelButtonRect().Contains(x, y) || (HasSuperGlove() && GetSuperGloveButtonRect().Contains(x, y)))) return true;
	if (IsRelayScoreMode())
	{
		const auto d = BattleDock(*this);
		if (d.tab.Contains(x, y) || (mScoreDockSlideT < 1.0f && d.dock.Contains(x, y)) ||
			(!IsRelayScorePrep() && !IsRelayScoreEndless() && mScoreRushUnlocked && mScoreRushWindowMs > 0 &&
				mCurrentWave > 0 && mCurrentWave < mNumWaves && d.wave.Contains(x, y))) return true;
	}
	return (HasNextWaveButton() && NextWaveButtonRect(*this).Contains(x, y)) ||
		(!IsRelayScoreMode() && Rect(600, 568, 200, 32).Contains(x, y));
}

bool Board::CanHoverCollectCoinAt(int x, int y)
{
	// 1. Global hard-blocks: disabled setting, non-playing scene, real pause, level award/fade,
	//    visible modal dialog, seed chooser, interactive Crazy Dave dialogue, leaving room,
	//    spectator/observer view, non-StageClear finish, enemy hex vote, or conflicting drag.
	if (!mApp || !mApp->mClientSettings.mSwipeCollectCoins ||
		mApp->mGameScene != GameScenes::SCENE_PLAYING ||
		mPaused || mTimeStopCounter > 0 || mLevelComplete || HasLevelAwardDropped() ||
		mApp->HasVisibleDialog() ||
		mApp->mSeedChooserScreen != nullptr ||
		ResolveDaveInputOwner() != DaveInputOwner::None ||
		mApp->IsLeavingRelayRoom() ||
		mWaterwayDragTrack >= 0 || mSpectatorGiftSlot >= 0)
		return false;
	if (mApp->mRelay && (mApp->mRelay->SpectatorTarget() != 0 || mApp->mRelay->GetRoom().observerSeat != 0))
		return false;
	if (mApp->mAugmentTestActive && mTestEnemyHexVoteOpen)
		return false;

	const bool aStageClear = IsRelayStageClear();
	if (const auto* room = ActiveRelayRoom())
	{
		if (room->finish != RelayClient::FinishKind::None && !aStageClear)
			return false;
		if (mApp->IsRelayRoomMatch() && room->finish == RelayClient::FinishKind::None &&
			room->phase != 'P' && room->phase != 'R')
			return false;
	}
	if (mApp->mRelay && !aStageClear && (mApp->mRelay->HoldsManualPause() || mApp->mRelay->BlocksBattle()))
		return false;

	// 2. Local visible HUD rects always active in SCENE_PLAYING (including StageClear).
	if (mMenuButton && !mMenuButton->mBtnNoDraw &&
		Rect(mMenuButton->mX, mMenuButton->mY, mMenuButton->mWidth, mMenuButton->mHeight).Contains(x + mX, y + mY))
		return false;
	if (mStoreButton && !mStoreButton->mBtnNoDraw &&
		Rect(mStoreButton->mX, mStoreButton->mY, mStoreButton->mWidth, mStoreButton->mHeight).Contains(x, y))
		return false;
	if (mSeedBank && mSeedBank->mVisible && mSeedBank->ContainsPoint(x, y))
		return false;
	if (mShowShovel && (GetShovelButtonRect().Contains(x, y) ||
		(HasSuperGlove() && GetSuperGloveButtonRect().Contains(x, y))))
		return false;

	// 3. StageClear tomb (Race 5s / Score 3.5s) is 100% click-through; battle overlays below are not drawn.
	if (aStageClear)
		return true;

	// 4. Local visible-rect blocking for non-paused overlays, panels, drawers, and interactive HUD buttons.
	if (PlantStatusView::IsPointInBoardDetailPanel(*this, x, y))
		return false;
	if (PlantStatusView::IsPointInBoardFloatingCard(*this, x, y))
		return false;
	if (HasBattleAugmentButton() && mRelayAugmentPage >= 0 &&
		RelayHexOverviewUi::ContainsPoint(*mApp, this, x, y))
		return false;
	if (Chat::Captured() || Chat::Hit(*this, x + mX, y + mY))
		return false;
	if (mApp->mRelay)
	{
		const auto& room = mApp->mRelay->GetRoom();
		const auto& vote = mApp->mRelay->GetKickVote();
		if (const auto placement = RelayKickVoteUi::ResolveBoardPlacement(
				mApp->IsRelayRoomMatch(), mApp->IsLeavingRelayRoom(), mApp->mSeedChooserScreen != nullptr,
				mApp->mGameScene, room, vote))
		{
			auto kvCtx = RelayKickVoteUi::MakeContextFromApp(*mApp);
			kvCtx.hasSpectateBanner = false;
			if (RelayKickVoteUi::Contains(room, vote, *placement, x + mX, y + mY, kvCtx))
				return false;
		}
	}
	if (HasBattleAugmentButton() && mRelayAugmentPage < 0 && RelayAugmentsContains(-1, x, y))
		return false;
	if (HasAugmentTestControls() && !mApp->mAugmentTestButtonHidden && AugmentTestButtonRect(*mApp).Contains(x, y))
		return false;
	if (LawnWeatherHud::ContainsPoint(this, x, y))
		return false;
	if (const auto* relay = mApp->mRelay.get())
	{
		if (HitRelayPortrait(*this, *relay, x, y) >= 0)
			return false;
#if !defined(PVZ_RELAY_ONLINE) || !defined(__ANDROID__)
		if (const auto* member = OpenSupportGiftMember(*relay, mRelaySupportMember))
		{
			auto rect = SpectatorSupportGiftRect(*this, *relay, member->seat);
			if (relay->IsInScorePrep()) rect.mHeight += 18;
			if (rect.Contains(x, y))
				return false;
		}
#endif
	}
	if (IsRelayScoreMode())
	{
		const auto d = BattleDock(*this);
		if (d.tab.Contains(x, y) || (mScoreDockSlideT < 1.0f && d.dock.Contains(x, y)) ||
			(!IsRelayScorePrep() && !IsRelayScoreEndless() && mScoreRushUnlocked && mScoreRushWindowMs > 0 &&
				mCurrentWave > 0 && mCurrentWave < mNumWaves && d.wave.Contains(x, y)))
			return false;
	}
	if (HasNextWaveButton() && NextWaveButtonRect(*this).Contains(x, y))
		return false;

	return true;
}

Board::SpectatorGiftBankLayout Board::ComputeSpectatorGiftBankLayout(const Rect& safe, const Rect& chatEntry,
	int boardX, int boardY, int preferredBankX, int count, int bankHeight)
{
	static_assert(SpectatorGiftBankLayout::EndCapWidth == CoopHudLayout::EndCapWidth);
	return SpectatorGiftBankLayout::Compute(safe, chatEntry, boardX, boardY, preferredBankX, count, bankHeight);
}

Rect Board::SpectatorReturnRect()
{
	return SpectatorReturn;
}

bool Board::GiftBankHit(int x, int y, HitResult* hit)
{
	const auto layout = GiftBank(*this);
	const int displayIdx = layout.HitSlot(x, y);
	if (displayIdx < 0 || !mSeedBank) return false;
	const int slot = SpectatorGiftBankLayout::OwnedSlotAt(displayIdx, mSeedBank->mNumPackets,
		IsCoopHost() ? RelayCoop::Role::P1 : RelayCoop::Role::Solo);
	if (slot < 0 || slot >= mSeedBank->mNumPackets) return false;
	auto& packet = mSeedBank->mSeedPackets[slot];
	return packet.MouseHitTest(packet.mX + packet.mOffsetX, packet.mY, hit);
}

bool Board::WantsWideMouse(int x, int y)
{
	if (RelayQuickSunHud::IsArmed(this))
		return true;
	if (PlantStatusView::IsBoardDetailPanelOpen(*this) || PlantStatusView::IsPointInBoardFloatingCard(*this, x, y))
		return true;
	if (LawnWeatherHud::ContainsPoint(this, x, y))
		return true;
	if (Chat::Hit(*this, x + mX, y + mY)) return true;
	if (HasBattleAugmentButton() && mRelayAugmentPage >= 0 && mApp->GetDialogCount() == 0)
		return true;
	if (!CoopHudView::GetLayout(*mApp).IsWide())
		return false;
	UpdateTopHudMenu();
	if (!mMenuButton->mBtnNoDraw &&
		Rect(mMenuButton->mX, mMenuButton->mY, mMenuButton->mWidth, mMenuButton->mHeight).Contains(x + mX, y + mY))
		return true;
	if (HasBattleAugmentButton() && RelayAugmentsContains(mRelayAugmentPage, x, y))
		return true;
	if (const auto* relay = mApp->mRelay.get())
	{
		if (HitRelayPortrait(*this, *relay, x, y) >= 0 ||
			(SpectatorSunGiftTarget(*relay) && SpectatorGiftRect(mApp).Contains(x, y)))
			return true;
#if !defined(PVZ_RELAY_ONLINE) || !defined(__ANDROID__)
		if (const auto* member = OpenSupportGiftMember(*relay, mRelaySupportMember); member &&
			RelayPortraitsInteractive(*this, *relay) && SpectatorSupportGiftRect(*this, *relay, member->seat).Contains(x, y))
			return true;
#endif
	}
	if (!mApp->mAugmentTestButtonHidden && HasAugmentTestControls() && AugmentTestButtonRect(*mApp).Contains(x, y))
		return true;
	if (IsRelayScoreMode() && (!mApp->mRelay || !mApp->mRelay->SpectatorTarget()))
	{
		const auto d = BattleDock(*this);
		if (d.tab.Contains(x, y) || (mScoreDockSlideT < 1.0f && d.dock.Contains(x, y)) ||
			(!IsRelayScorePrep() && !IsRelayScoreEndless() && mScoreRushUnlocked && mScoreRushWindowMs > 0 &&
				mCurrentWave > 0 && mCurrentWave < mNumWaves && d.wave.Contains(x, y)))
			return true;
	}
	if (HasNextWaveButton() && NextWaveButtonRect(*this).Contains(x, y))
		return true;
	if (mShowShovel && (GetShovelButtonRect().Contains(x, y) || GetSuperGloveButtonRect().Contains(x, y)))
		return true;
	HitResult hit;
	if (mApp->mRelay && mApp->mRelay->SpectatorTarget())
	{
		const auto layout = GiftBank(*this);
		return layout.frame.Contains(x, y) || layout.hint.Contains(x, y);
	}
	if (mApp->mRelay && RelayQuickSunHud::BoardOwnTopSunRect(*this).Contains(x, y))
		return true;
	return mSeedBank->MouseHitTest(x, y, &hit);
}

Board::DaveInputOwner Board::ResolveDaveInputOwner()
{
	// The message is shared with the store and automatic presentations. Only a
	// visible, interactive line owned by this board may take over gameplay input.
	if (mApp->mCrazyDaveMessageIndex == -1 || mApp->mBoard != this || mPaused ||
		mApp->GetDialogCount() || mApp->mGameMode == GAMEMODE_UPSELL ||
		mApp->mCrazyDaveState == CRAZY_DAVE_OFF || mApp->mCrazyDaveState == CRAZY_DAVE_LEAVING ||
		mApp->mCrazyDaveMessageText.empty() || mApp->mCrazyDaveMessageText.find("{NO_CLICK}") != std::string::npos ||
		mApp->IsRelayRoomMatch() || mApp->mAugmentTestActive || mRelayAugmentPage >= 0 ||
		mTestEnemyHexVoteOpen || Chat::Captured() || Chat::IsOpen() || PlantStatusView::IsBoardDetailPanelOpen(*this))
		return DaveInputOwner::None;

	if (mCutScene->HasInteractiveDaveDialogue())
		return DaveInputOwner::CutScene;
	if (mChallenge->HasInteractiveDaveDialogue())
		return DaveInputOwner::ScaryPotter;
	if (mApp->mZenGarden && mApp->mZenGarden->HasInteractiveDaveDialogue())
		return DaveInputOwner::ZenGarden;
	return DaveInputOwner::None;
}

void Board::AdvanceDaveDialogue(DaveInputOwner owner)
{
	switch (owner)
	{
	case DaveInputOwner::CutScene: mCutScene->AdvanceCrazyDaveDialog(false); break;
	case DaveInputOwner::ZenGarden: mApp->mZenGarden->AdvanceCrazyDaveDialog(); break;
	case DaveInputOwner::ScaryPotter: mChallenge->AdvanceCrazyDaveDialog(); break;
	case DaveInputOwner::None: break;
	}
}

Rect Board::GetInteractiveHitRect()
{
	// Dave is drawn in screen space even while the lawn camera is offset.
	if (mApp->mGameScene == SCENE_LEVEL_INTRO && ResolveDaveInputOwner() != DaveInputOwner::None)
		return Rect(0, 0, BOARD_WIDTH, BOARD_HEIGHT);
	return GetInsetRect();
}

void Board::MouseDown(int x, int y, int theClickCount)
{
	if (PlantStatusView::IsBoardDetailPanelOpen(*this))
	{
		RelayQuickSunHud::Clear(this);
		PlantStatusView::HandleBoardDetailMouseDown(*this, x, y, theClickCount);
		mIgnoreMouseUp = true;
		return;
	}

	// Room overlays and test dialogs retain their existing handlers below.
	if (const auto owner = ResolveDaveInputOwner(); owner != DaveInputOwner::None)
	{
		RelayQuickSunHud::Clear(this);
		mIgnoreMouseUp = true;
		ClearPlantInfoHover();
		mWaterwayDragTrack = mWaterwayPreviewRow = mSpectatorGiftSlot = -1;
		if ((theClickCount == 1 || theClickCount == 2) && !Chat::Hit(*this, x + mX, y + mY) &&
			Rect(0, 0, BOARD_WIDTH, BOARD_HEIGHT).Contains(x + mX, y + mY))
			AdvanceDaveDialogue(owner);
		return;
	}

	const bool overHud = IsPointBlockedByTopHud(x, y);
	if (mApp->IsRelayRoomMatch() && mApp->mRelay && theClickCount > 0)
	{
		const auto finish = mApp->mRelay->GetRoom().finish;
		if (!mApp->mResultClock.acknowledged &&
			(finish == RelayClient::FinishKind::Victory || finish == RelayClient::FinishKind::Defeat) &&
			RelayTombUi::ConfirmButton().Contains(x + mX, y + mY))
		{
			RelayQuickSunHud::Clear(this);
			mApp->PlaySample(SOUND_GRAVEBUTTON);
			mApp->RequestReturnToRelayWaitingRoomFromFinish();
			mIgnoreMouseUp = true;
			return;
		}
	}
	if (Chat::Captured() || Chat::Hit(*this, x + mX, y + mY))
	{
		RelayQuickSunHud::Clear(this);
		return;
	}
	if (HasBattleAugmentButton() && mRelayAugmentPage >= 0 && mApp->GetDialogCount() == 0)
	{
		RelayQuickSunHud::Clear(this);
		ClearPlantInfoHover();
		mPlantStatusSelected = mPlantStatusPressed = 0;
		HandleRelayAugmentClick(mRelayAugmentPage, x, y, theClickCount);
		mIgnoreMouseUp = true;
		return;
	}
	if (mApp->mRelay)
	{
		const auto& room = mApp->mRelay->GetRoom();
		const auto& vote = mApp->mRelay->GetKickVote();
		if (const auto placement = RelayKickVoteUi::ResolveBoardPlacement(
				mApp->IsRelayRoomMatch(), mApp->IsLeavingRelayRoom(), mApp->mSeedChooserScreen != nullptr,
				mApp->mGameScene, room, vote))
		{
			auto kvCtx = RelayKickVoteUi::MakeContextFromApp(*mApp);
			kvCtx.hasSpectateBanner = mApp->mRelay->SpectatorTarget() != 0;
			if (RelayKickVoteUi::Contains(room, vote, *placement, x + mX, y + mY, kvCtx))
			{
				RelayQuickSunHud::Clear(this);
				if (theClickCount > 0)
				{
					const auto hit = RelayKickVoteUi::HitTest(room, vote, *placement, x + mX, y + mY, kvCtx);
					if ((hit == RelayKickVoteUi::Hit::Yes || hit == RelayKickVoteUi::Hit::No) &&
						mApp->mRelay->CastKickVote(vote.seq, hit == RelayKickVoteUi::Hit::Yes))
					{
						mApp->PlaySample(SOUND_GRAVEBUTTON);
					}
				}
				mIgnoreMouseUp = true;
				return;
			}
		}
	}
	if (LawnWeatherHud::HandleMouseDown(this, *mApp, x, y, theClickCount) == LawnWeatherHud::ClickResult::Consumed)
	{
		RelayQuickSunHud::Clear(this);
		ClearPlantInfoHover();
		mIgnoreMouseUp = true;
		return;
	}
	if (PlantStatusView::IsBoardFloatingCardOpen(*this))
	{
		bool coinHit = false;
		if (!overHud && (!mApp->mRelay || !mApp->mRelay->SpectatorTarget()))
		{
			HitResult peekHit;
			MouseHitTest(x, y, &peekHit);
			coinHit = (peekHit.mObjectType == GameObjectType::OBJECT_TYPE_COIN);
		}
		if (PlantStatusView::HandleBoardCardClick(*this, x, y, theClickCount, overHud, coinHit))
		{
			RelayQuickSunHud::Clear(this);
			mIgnoreMouseUp = true;
			return;
		}
	}
	UpdateTopHudMenu();
	mSpectatorGiftSlot = -1;
	mPlantStatusPressed = 0;
	const int aPortrait = mApp->mRelay ? HitRelayPortrait(*this, *mApp->mRelay, x, y) : -1;
	const bool aPlantingAtPoolBottom = theClickCount > 0 && mApp->mGameScene == SCENE_PLAYING &&
		IsPlantInCursor() && HasFullPool() && y < BOARD_HEIGHT &&
		y >= LawnEnvironment::GridHitTopY(0, false) + (MAX_GRID_SIZE_Y - 1) * LawnEnvironment::GridRowHeight(true, false) &&
		x >= LAWN_XMIN && x < LAWN_XMIN + MAX_GRID_SIZE_X * LAWN_TILE_WIDTH;
	if (mApp->mAugmentTestActive && ((mTestRoom.finish != RelayClient::FinishKind::None &&
		mTestRoom.finish != RelayClient::FinishKind::StageClear) || mTestEnemyHexVoteOpen))
	{
		if (theClickCount > 0 && mTestEnemyHexVoteOpen)
		{
			for (int i = 0; i < 2; ++i)
			{
				const int idx = mTestRoom.enemyHexVote.candidates[i];
				if (idx >= 0 && RelayTombUi::VoteCard(BOARD_WIDTH, i).Contains(x, y))
				{
					mTestEnemyHexLocalVote = idx;
					mTestRoom.enemyHexVote.selected = idx;
					mTestRoom.enemyHexVote.votes[1] = idx;
					mTestEnemyHexConfirmUntil = SDL_GetTicks() + 180;
					mApp->mAugmentTest.enemyHexes[static_cast<size_t>(idx)] = true;
					mTestEnemyHexVoteOpen = false;
					mIgnoreMouseUp = true;
					MarkDirty();
					return;
				}
			}
		}
		if (theClickCount > 0 && mTestRoom.finish != RelayClient::FinishKind::None &&
			mTestRoom.finish != RelayClient::FinishKind::StageClear && RelayTombUi::ConfirmButton().Contains(x + mX, y + mY))
		{
			CloseTestResult();
			mIgnoreMouseUp = true;
			MarkDirty();
		}
		return;
	}
	if (theClickCount > 0 && !mApp->mAugmentTestButtonHidden && HasAugmentTestControls() &&
		AugmentTestButtonRect(*mApp).Contains(x, y) &&
		mApp->GetDialogCount() == 0)
	{
		RelayQuickSunHud::Clear(this);
		mIgnoreMouseUp = true;
		mApp->ShowAugmentTest();
		return;
	}
	if (HasBattleAugmentButton() && HandleRelayAugmentClick(mRelayAugmentPage, x, y, theClickCount))
	{
		RelayQuickSunHud::Clear(this);
		mIgnoreMouseUp = true;
		if (mRelayAugmentPage >= 0)
		{
			mRelaySupportMember = 0;
			mPlantStatusSelected = mPlantStatusPressed = 0;
			ClearPlantInfoHover();
		}
		return;
	}
	if (auto* relay = mApp->mRelay.get())
	{
		const bool aStageClear = IsRelayStageClear();
		if (mApp->IsRelayRoomMatch() && (mApp->IsLeavingRelayRoom() || (relay->GetRoom().phase == 'F' && !aStageClear)))
			return;
		const Rect menu(mMenuButton->mX, mMenuButton->mY, mMenuButton->mWidth, mMenuButton->mHeight);
		if (theClickCount > 0 && !mMenuButton->mBtnNoDraw && menu.Contains(x + mX, y + mY))
		{
			RelayQuickSunHud::Clear(this);
			mIgnoreMouseUp = true;
			mRelaySupportMember = 0;
			if (mApp->IsRelayRoomMatch() && mApp->mGameScene == SCENE_LEVEL_INTRO)
				mApp->DoConfirmBackToMain();
			else
				mApp->DoNewOptions(false);
			return;
		}
		if (RelayQuickSunHud::IsArmed(this))
		{
			RelayQuickSunHud::Clear(this);
			if (theClickCount > 0 && aPortrait >= 0 && static_cast<size_t>(aPortrait) < relay->Teammates().size())
			{
				const int seat = relay->Teammates()[aPortrait].seat;
				if (RelayQuickSunHud::IsValidBoardTarget(*this, *relay, seat))
				{
					if (relay->GiftSun(*this, seat, 0))
						mApp->PlaySample(Sexy::SOUND_TAP);
					else
						mApp->PlaySample(Sexy::SOUND_BUZZER);
				}
				else
					mApp->PlayFoley(FoleyType::FOLEY_DROP);
			}
			else
				mApp->PlayFoley(FoleyType::FOLEY_DROP);
			mIgnoreMouseUp = true;
			UpdateCursor();
			return;
		}
		if ((aPortrait >= 0 || !aPlantingAtPoolBottom || relay->SpectatorTarget()) &&
			relay->IsRoom() && (relay->GetRoom().phase == 'P' || relay->IsInScorePrep()) && mApp->mGameScene == SCENE_PLAYING &&
			HandleRelaySpectatorClick(x, y, theClickCount, aPortrait))
		{
			mIgnoreMouseUp = true;
			return;
		}
		if (aPortrait >= 0 && !relay->IsRoom())
		{
			mIgnoreMouseUp = true;
#if defined(PVZ_RELAY_ONLINE) && defined(__ANDROID__)
			if (theClickCount > 0)
				relay->GiftSun(*this, relay->Teammates()[aPortrait].seat);
#endif
			return;
		}
		if (relay->BlocksBattle())
		{
			if (IsRelayStageClear())
			{
				HitResult aHitResult;
				MouseHitTest(x, y, &aHitResult);
				if (aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_COIN && theClickCount >= 0)
				{
					Coin* aCoin = (Coin*)aHitResult.mObject;
					if (aCoin->mBoard)
						aCoin->MouseDown(x, y, theClickCount);
					UpdateCursor();
				}
				mIgnoreMouseUp = true;
			}
			return;
		}
		if (theClickCount > 0 && mApp->mGameScene == SCENE_PLAYING && relay->IsRoom() &&
			!relay->GetRoom().observerSeat && !relay->SpectatorTarget())
		{
			const Rect ownSun = RelayQuickSunHud::BoardOwnTopSunRect(*this);
			if (ownSun.Contains(x, y))
			{
				// Prioritize collecting any overlapping sun/coin drop before arming Quick Sun.
				Coin* topCoin = nullptr;
				int bestOrder = std::numeric_limits<int>::min();
				for (Coin* aCoin : mCoins)
				{
					if (!aCoin || aCoin->mDead || !aCoin->mVisible || aCoin->mIsBeingCollected ||
						aCoin->mVisualOnlyNoCredit || (!aCoin->IsSun() && !aCoin->IsMoney()))
						continue;
					HitResult coinHit{};
					if (aCoin->MouseHitTest(x, y, &coinHit) && aCoin->mRenderOrder >= bestOrder)
					{
						bestOrder = aCoin->mRenderOrder;
						topCoin = aCoin;
					}
				}
				if (topCoin)
				{
					if (topCoin->mBoard)
						topCoin->MouseDown(x, y, theClickCount);
					UpdateCursor();
					mIgnoreMouseUp = true;
					return;
				}
				const auto res = RelayQuickSunHud::TryArmBoard(*this, *relay, ownSun, false);
				if (res == RelayQuickSunHud::ArmResult::Armed)
				{
					RefreshSeedPacketFromCursor();
					mRelaySupportMember = 0;
					ClearPlantInfoHover();
					UpdateCursor();
					mIgnoreMouseUp = true;
					return;
				}
				if (res == RelayQuickSunHud::ArmResult::InsufficientSun ||
					res == RelayQuickSunHud::ArmResult::CoolingDown)
				{
					mIgnoreMouseUp = true;
					return;
				}
			}
		}
	}
	const bool canPressDock = !aPlantingAtPoolBottom && mCursorObject->mCursorType == CURSOR_TYPE_NORMAL;
	if (canPressDock && theClickCount > 0 && IsRelayScoreMode() && HandleScoreModeHudClick(x, y))
	{
		mIgnoreMouseUp = true;
		return;
	}
	if (IsRelayScorePrep() && ((mApp->mRelay && mApp->mRelay->GetRoom().prepSelfReady) || (mApp->mAugmentTestActive && mTestScorePrepReady)))
	{
		if (theClickCount > 0 && !overHud) HandlePlantStatusClick(x, y, true);
		mIgnoreMouseUp = true;
		return;
	}
	if (canPressDock && theClickCount > 0 && HasNextWaveButton() && NextWaveButtonRect(*this).Contains(x, y))
	{
		mIgnoreMouseUp = true;
		CallNextWave();
		return;
	}
	UpdateMousePosition();
	Widget::MouseDown(x, y, theClickCount);
	mIgnoreMouseUp = !CanInteractWithBoardButtons();
	if (mTimeStopCounter > 0)
		return;

	HitResult aHitResult;
	MouseHitTest(x, y, &aHitResult);
	if (overHud && canPressDock && (aHitResult.mObjectType == OBJECT_TYPE_NONE ||
		aHitResult.mObjectType == OBJECT_TYPE_PLANT || aHitResult.mObjectType == OBJECT_TYPE_COIN))
	{
		mIgnoreMouseUp = true;
		return;
	}
	// Resolve an aimed shot before the target can consume the click as driftwood.
	if (mCursorObject->mCursorType == CURSOR_TYPE_COBCANNON_TARGET && aHitResult.mObjectType == OBJECT_TYPE_NONE)
	{
		MouseDownCobcannonFire(x, y, theClickCount);
		UpdateCursor();
		return;
	}
	if (theClickCount > 0 &&
		(!aHitResult.mObject || aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_PLANT) &&
		SmashDriftwood(x, y))
	{
		mPlantStatusSelected = 0;
		mIgnoreMouseUp = true;
		return;
	}
	if (mChallenge->MouseDown(x, y, theClickCount, &aHitResult))
	{
		if (theClickCount > 0)
			mPlantStatusSelected = 0;
		return;
	}
	if (theClickCount > 0 && !overHud && mCursorObject->mCursorType == CURSOR_TYPE_NORMAL &&
		!mMenuButton->IsMouseOver() && (!mStoreButton || !mStoreButton->IsMouseOver()) &&
		aHitResult.mObjectType != GameObjectType::OBJECT_TYPE_COIN &&
		aHitResult.mObjectType != GameObjectType::OBJECT_TYPE_SEEDPACKET &&
		aHitResult.mObjectType != GameObjectType::OBJECT_TYPE_SHOVEL &&
		aHitResult.mObjectType != GameObjectType::OBJECT_TYPE_GLOVE)
	{
		// Priority: Coin/Sun > Driftwood > Visible [!] Badge > Cob Cannon > Android tap-reveal.
		if (PlantStatusView::HandleBoardBadgeClick(*this, x, y, overHud))
		{
			mIgnoreMouseUp = true;
			return;
		}
		const bool readyCob = aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_PLANT &&
			aHitResult.mObject && static_cast<Plant*>(aHitResult.mObject)->CanAimCobCannon();
		const bool hitsWaterwayTrack = HasWaterwayTracks() &&
			(aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_NONE ||
			 aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_PLANT) &&
			[&]() {
				const Point tile = SuperGloveTarget(x, y);
				return WaterwayTrackIndexAt(tile.mX) >= 0 && tile.mY >= 0;
			}();
		if (!readyCob && !hitsWaterwayTrack && (aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_NONE ||
			aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_PLANT) &&
			HandlePlantStatusClick(x, y, true))
		{
			mIgnoreMouseUp = true;
			return;
		}
	}
	if (mMenuButton->IsMouseOver() && CanInteractWithBoardButtons() && theClickCount > 0)
	{
		mApp->PlaySample(Sexy::SOUND_GRAVEBUTTON);
	}
	else if (mStoreButton && mStoreButton->IsMouseOver() && CanInteractWithBoardButtons() && theClickCount > 0)
	{
		if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN || mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM)
		{
			mApp->PlaySample(Sexy::SOUND_TAP);
		}
		else if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND || mApp->mGameMode == GameMode::GAMEMODE_UPSELL)
		{
			mApp->PlaySample(Sexy::SOUND_GRAVEBUTTON);
		}
	}

	if (mApp->mGameScene == GameScenes::SCENE_LEVEL_INTRO && mApp->mSeedChooserScreen)
	{
		mApp->mSeedChooserScreen->CancelLawnView();
	}
	if (mApp->mGameScene == GameScenes::SCENE_ZOMBIES_WON)
	{
		mCutScene->ZombieWonClick();
		return;
	}
	if (mApp->mGameScene == GameScenes::SCENE_LEVEL_INTRO)
	{
		mCutScene->MouseDown(x, y);
	}

	if (mApp->mCheatKeys && !mApp->IsScaryPotterLevel() && mNextSurvivalStageCounter > 0)
	{
		mNextSurvivalStageCounter = 2;
		for (int i = 0; i < MAX_GRID_SIZE_Y; i++)
		{
			mIceTimer[i] = std::min(mIceTimer[i], 2);
		}
	}

	CursorType aCursor = mCursorObject->mCursorType;
	if (theClickCount > 0 && HasSuperGlove() && CanInteractWithBoardButtons(false))
	{
		if ((aCursor == CURSOR_TYPE_GLOVE || aCursor == CURSOR_TYPE_PLANT_FROM_GLOVE) &&
			aHitResult.mObjectType == OBJECT_TYPE_SEEDPACKET)
		{
			auto* packet = static_cast<SeedPacket*>(aHitResult.mObject);
			if (packet->CanPickUp() && (!IsCoopHost() || RelayCoop::SlotOwner(packet->mIndex) == RelayCoop::Role::P1 || CoopPartnerTakeover()))
				ClearCursor();
			packet->MouseDown(x, y, theClickCount);
			return;
		}
		if (GetSuperGloveButtonRect().Contains(x, y))
		{
			PickUpSuperGlove();
			return;
		}
		if (GetShovelButtonRect().Contains(x, y))
		{
			if (aCursor == CURSOR_TYPE_SHOVEL)
				ClearCursor();
			else
				PickUpShovelWithShortcut();
			return;
		}
	}
	if (aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_COIN && theClickCount >= 0)
	{
		Coin* aCoin = (Coin*)aHitResult.mObject;
		if (aCoin->mBoard)
		{
			aCoin->MouseDown(x, y, theClickCount);
		}
		UpdateCursor();
		return;
	}

	if (HasWaterwayTracks() && aCursor == CURSOR_TYPE_NORMAL && theClickCount > 0 &&
		(aHitResult.mObjectType == OBJECT_TYPE_NONE || aHitResult.mObjectType == OBJECT_TYPE_PLANT))
	{
		const Point tile = SuperGloveTarget(x, y);
		const int index = WaterwayTrackIndexAt(tile.mX);
		if (index >= 0 && tile.mY >= 0)
		{
			if (mWaterwayTracks[index].row != tile.mY)
				QueueWaterwayMove({index, tile.mY, 1});
			else if (LockWaterwayTrack(index, 1) == RelayCoop::Result::Applied)
			{
				mWaterwayDragTrack = index;
				mWaterwayDragStartY = y;
				mWaterwayPreviewRow = tile.mY;
			}
			return;
		}
	}

	if (aCursor == CursorType::CURSOR_TYPE_SHOVEL ||
		aCursor == CursorType::CURSOR_TYPE_WATERING_CAN ||
		aCursor == CursorType::CURSOR_TYPE_FERTILIZER ||
		aCursor == CursorType::CURSOR_TYPE_BUG_SPRAY ||
		aCursor == CursorType::CURSOR_TYPE_PHONOGRAPH ||
		aCursor == CursorType::CURSOR_TYPE_CHOCOLATE ||
		aCursor == CursorType::CURSOR_TYPE_GLOVE ||
		aCursor == CursorType::CURSOR_TYPE_MONEY_SIGN ||
		aCursor == CursorType::CURSOR_TYPE_WHEEELBARROW ||
		aCursor == CursorType::CURSOR_TYPE_TREE_FOOD)
	{
		MouseDownWithTool(x, y, theClickCount, aCursor);
	}
	else if (IsPlantInCursor())
	{
		MouseDownWithPlant(x, y, theClickCount);
	}
	else
	{
		switch (aHitResult.mObjectType)
		{
		case GameObjectType::OBJECT_TYPE_SEEDPACKET:
			if (!mPaused)
			{
				((SeedPacket*)aHitResult.mObject)->MouseDown(x, y, theClickCount);
			}
			break;
		case GameObjectType::OBJECT_TYPE_NEXT_GARDEN:
			if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
			{
				mApp->mZenGarden->GotoNextGarden();
			}
			else if (mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM)
			{
				mChallenge->TreeOfWisdomNextGarden();
			}
			mApp->PlaySample(Sexy::SOUND_TAP);
			break;
		case GameObjectType::OBJECT_TYPE_SHOVEL:
		case GameObjectType::OBJECT_TYPE_WATERING_CAN:
		case GameObjectType::OBJECT_TYPE_FERTILIZER:
		case GameObjectType::OBJECT_TYPE_BUG_SPRAY:
		case GameObjectType::OBJECT_TYPE_PHONOGRAPH:
		case GameObjectType::OBJECT_TYPE_CHOCOLATE:
		case GameObjectType::OBJECT_TYPE_GLOVE:
		case GameObjectType::OBJECT_TYPE_MONEY_SIGN:
		case GameObjectType::OBJECT_TYPE_WHEELBARROW:
		case GameObjectType::OBJECT_TYPE_TREE_FOOD:
			PickUpTool(aHitResult.mObjectType);
			break;
		case GameObjectType::OBJECT_TYPE_PLANT:
			((Plant*)aHitResult.mObject)->MouseDown(x, y, theClickCount);
			break;
		default:
			break;
		}
	}

	UpdateCursor();
}

void Board::ClearCursor()
{
	if (mAdvice->mDuration > 0)
	{
		if (mHelpIndex == AdviceType::ADVICE_PLANT_GRAVEBUSTERS_ON_GRAVES ||
			mHelpIndex == AdviceType::ADVICE_PLANT_LILYPAD_ON_WATER ||
			mHelpIndex == AdviceType::ADVICE_PLANT_TANGLEKELP_ON_WATER ||
			mHelpIndex == AdviceType::ADVICE_PLANT_SEASHROOM_ON_WATER ||
			mHelpIndex == AdviceType::ADVICE_PLANT_POTATOE_MINE_ON_LILY ||
			mHelpIndex == AdviceType::ADVICE_PLANT_WRONG_ART_TYPE ||
			mHelpIndex == AdviceType::ADVICE_PLANT_NEED_POT ||
			mHelpIndex == AdviceType::ADVICE_PLANT_NOT_PASSED_LINE ||
			mHelpIndex == AdviceType::ADVICE_PLANT_ONLY_ON_REPEATERS ||
			mHelpIndex == AdviceType::ADVICE_PLANT_ONLY_ON_MELONPULT ||
			mHelpIndex == AdviceType::ADVICE_PLANT_ONLY_ON_SUNFLOWER ||
			mHelpIndex == AdviceType::ADVICE_PLANT_ONLY_ON_SPIKEWEED ||
			mHelpIndex == AdviceType::ADVICE_PLANT_ONLY_ON_KERNELPULT)
		{
			ClearAdvice(mHelpIndex);
		}
	}

	mCursorObject->mType = SeedType::SEED_NONE;
	mCursorObject->mImitaterType = SeedType::SEED_NONE;
	mCursorObject->mGiftStarLevel = -1;
	mCursorObject->mGiftSlotDamage = 0;
	mCursorObject->mGiftChosen = -1;
	mCursorObject->mGiftImitaterStarLevel = -1;
	mCursorObject->mCursorType = CursorType::CURSOR_TYPE_NORMAL;
	mCursorObject->mSeedBankIndex = -1;
	mCursorObject->mCoinID = CoinID::COINID_NULL;
	mCursorObject->mDuplicatorPlantID = PlantID::PLANTID_NULL;
	mCursorObject->mCobCannonPlantID = PlantID::PLANTID_NULL;
	mCursorObject->mGlovePlantID = PlantID::PLANTID_NULL;
	mApp->SetCursor(CURSOR_POINTER);
	mChallenge->ClearCursor();

	if (mTutorialState == TutorialState::TUTORIAL_LEVEL_1_PLANT_PEASHOOTER)
	{
		SetTutorialState(TutorialState::TUTORIAL_LEVEL_1_PICK_UP_PEASHOOTER);
	}
	else if (mTutorialState == TutorialState::TUTORIAL_LEVEL_2_PLANT_SUNFLOWER || mTutorialState == TutorialState::TUTORIAL_LEVEL_2_REFRESH_SUNFLOWER)
	{
		if (!mSeedBank->mSeedPackets[1].CanPickUp())
		{
			SetTutorialState(TutorialState::TUTORIAL_LEVEL_2_REFRESH_SUNFLOWER);
		}
		else
		{
			SetTutorialState(TutorialState::TUTORIAL_LEVEL_2_PICK_UP_SUNFLOWER);
		}
	}
	else if (mTutorialState == TutorialState::TUTORIAL_MORESUN_PLANT_SUNFLOWER || mTutorialState == TutorialState::TUTORIAL_MORESUN_REFRESH_SUNFLOWER)
	{
		if (!mSeedBank->mSeedPackets[1].CanPickUp())
		{
			SetTutorialState(TutorialState::TUTORIAL_MORESUN_REFRESH_SUNFLOWER);
		}
		else
		{
			SetTutorialState(TutorialState::TUTORIAL_MORESUN_PICK_UP_SUNFLOWER);
		}
	}
	else if (mTutorialState == TutorialState::TUTORIAL_SHOVEL_DIG)
	{
		SetTutorialState(TutorialState::TUTORIAL_SHOVEL_PICKUP);
	}
}

bool Board::CanInteractWithBoardButtons(bool theCheckLocalCursor)
{
	// during the process of obtaining a reward, should not interaction with the menu.
	if (mBoardFadeOutCounter >= 0)
		return false;

	if (mPaused || mApp->HasVisibleDialog())
		return false;

	if (theCheckLocalCursor && mCursorObject->mCursorType != CursorType::CURSOR_TYPE_NORMAL &&
		mCursorObject->mCursorType != CursorType::CURSOR_TYPE_HAMMER &&
		mCursorObject->mCursorType != CursorType::CURSOR_TYPE_COBCANNON_TARGET)
		return false;

	if (mChallenge->mChallengeState == ChallengeState::STATECHALLENGE_ZEN_FADING)
		return false;

	return mApp->mGameMode == GameMode::GAMEMODE_UPSELL || mApp->mCrazyDaveState == CrazyDaveState::CRAZY_DAVE_OFF;
}

void Board::MouseUp(int x, int y, int theClickCount)
{
	if (HasBattleAugmentButton() && mRelayAugmentPage >= 0 && mApp->GetDialogCount() == 0)
	{
		RelayHexOverviewUi::HandleMouseUp(*mApp, this, x, y, theClickCount);
		mIgnoreMouseUp = false;
		return;
	}
	if (mWaterwayDragTrack >= 0)
	{
		const int index = mWaterwayDragTrack;
		mWaterwayDragTrack = mWaterwayPreviewRow = -1;
		if (index < WaterwayTracks::TrackCount && theClickCount > 0 && std::abs(y - mWaterwayDragStartY) > WaterwayTracks::DragThreshold &&
			mWaterwayTracks[index].lockOwnerSeat == 1 && SDL_GetTicks() < mWaterwayTracks[index].lockExpireTimer)
			QueueWaterwayMove({index,
				std::clamp((y - LAWN_YMIN) / LawnEnvironment::GridRowHeight(false, false), 0, 4), 1});
		else
			ReleaseWaterwayTracks(1);
		return;
	}
	if (mSpectatorGiftSlot >= 0)
	{
		const int aSlot = mSpectatorGiftSlot;
		mSpectatorGiftSlot = -1;
		mIgnoreMouseUp = false;
		auto* aRelay = mApp->mRelay.get();
		if (theClickCount <= 0 || !aRelay || aRelay->SpectatorTarget() != mSpectatorGiftView ||
			!mWidgetManager->mHasFocus || mWidgetManager->IsLeftButtonDown() ||
			mApp->GetDialogCount() || mApp->IsLeavingRelayRoom())
			return;

		int aRecipient = 0;
		HitResult aPacketHit;
		if (!mSpectatorGiftDragged && GiftBankHit(x, y, &aPacketHit) &&
			static_cast<const SeedPacket*>(aPacketHit.mObject)->mIndex == aSlot &&
			aRelay->MatchesSpectatorGift(*static_cast<const SeedPacket*>(aPacketHit.mObject)))
			aRecipient = mSpectatorGiftView;
		if (aRecipient)
			mApp->PlaySample(aRelay->GiftPlant(*this, aRecipient, aSlot) ? SOUND_SEEDLIFT : SOUND_BUZZER);
		return;
	}
	if (PlantStatusView::IsBoardDetailPanelOpen(*this))
	{
		PlantStatusView::HandleBoardDetailMouseUp(*this, x, y, theClickCount);
		mIgnoreMouseUp = false;
		return;
	}
	if (FinishPlantStatusPress(x, y))
	{
		mIgnoreMouseUp = false;
		return;
	}
	if (mIgnoreMouseUp)
	{
		mIgnoreMouseUp = false;
		return;
	}
	if (HasBattleAugmentButton() && RelayAugmentsContains(mRelayAugmentPage, x, y))
		return;
	if (mApp->mRelay && (mApp->mRelay->BlocksBattle() || mApp->mRelay->SpectatorTarget()))
		return;
	Widget::MouseUp(x, y, theClickCount);

	if (theClickCount > 0 && mApp->IsRelayRoomMatch() && mApp->mGameScene == SCENE_PLAYING &&
		mApp->mRelay->GetRoom().cardGiftSeats &&
		mCursorObject->mCursorType == CursorType::CURSOR_TYPE_PLANT_FROM_BANK)
	{
		auto& relay = *mApp->mRelay;
		if (const int aPortrait = HitRelayPortrait(*this, relay, x, y); aPortrait >= 0)
		{
			if (!relay.GiftPlant(*this, relay.Teammates()[aPortrait].seat))
				mApp->PlaySample(Sexy::SOUND_BUZZER);
			return;
		}
	}

	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED && mChallenge->MouseUp(x, y) && theClickCount > 0)
		return;

	if (CanInteractWithBoardButtons() && theClickCount > 0)
	{
		if (!mApp->mRelay && mMenuButton->IsMouseOver() && !mApp->GetDialog(Dialogs::DIALOG_GAME_OVER) && !mApp->GetDialog(Dialogs::DIALOG_LEVEL_COMPLETE))
		{
			mMenuButton->mIsOver = false;
			mMenuButton->mIsDown = false;
			UpdateCursor();
			ClearCursor();
			if (mTutorialState == TutorialState::TUTORIAL_ZEN_GARDEN_COMPLETED)
			{
				mApp->FinishZenGardenToturial();
			}
			else if (mApp->mGameMode != GAMEMODE_CHALLENGE_ZEN_GARDEN && mApp->mGameMode != GAMEMODE_TREE_OF_WISDOM && mApp->mGameMode != GAMEMODE_UPSELL)
			{
				mApp->PlaySample(Sexy::SOUND_PAUSE);
				mApp->DoNewOptions(false);
			}
			else
			{
				mApp->mBoardResult = BoardResult::BOARDRESULT_QUIT;
				mApp->DoBackToMain();
			}
		}
		else if(mStoreButton && mStoreButton->IsMouseOver())
		{
			if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
			{
				ClearAdviceImmediately();
				mApp->mZenGarden->OpenStore();
			}
			else if (mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM)
			{
				mChallenge->TreeOfWisdomOpenStore();
			}
			else if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND)
			{
				mChallenge->mChallengeState = ChallengeState::STATECHALLENGE_LAST_STAND_ONSLAUGHT;
				mStoreButton->mBtnNoDraw = true;
				mStoreButton->mDisabled = true;
				mZombieCountDown = 10;
				mZombieCountDownStart = 10;
			}
			else if (mApp->mGameMode == GameMode::GAMEMODE_UPSELL)
			{
				mApp->DoBackToMain();
			}
		}
	}
}

void Board::ShowCoinBank(int theDuration)
{
	mCoinBankFadeCount = theDuration;
}

void Board::Pause(bool thePause)
{
	if (mPaused == thePause)
		return;

	mPaused = thePause;
	if (thePause)
	{
		ReleaseWaterwayTracks(1);
		ReleaseWaterwayTracks(2);
	}
	if (thePause && mApp->mPlayerInfo->mCoins > 0)
	{
		ShowCoinBank();
	}

	if (!thePause || mApp->mGameScene != GameScenes::SCENE_LEVEL_INTRO)
	{
		mApp->mSoundSystem->GamePause(thePause);
		mApp->mMusic->GameMusicPause(thePause);
	}

	if (thePause && NeedSaveGame())
	{
		TryToSaveGame();
	}
}

int Board::GetGraveStonesCount()
{
	int aCount = 0;

	for (GridItem* aGridItem : mGridItems)
	{
		if (aGridItem->mDead)
			continue;
		if (aGridItem->mGridItemType == GridItemType::GRIDITEM_GRAVESTONE)
		{
			aCount++;
		}
	}

	return aCount;
}

void Board::PickSpecialGraveStone()
{
	GridItem* aPicks[MAX_GRAVE_STONES];
	int aPickCount = 0;
	for (GridItem* aGridItem : mGridItems)
	{
		if (aGridItem->mDead)
			continue;
		if (aGridItem->mGridItemType == GridItemType::GRIDITEM_GRAVESTONE)
		{
			PVZP_ASSERT(aPickCount < MAX_GRAVE_STONES);
			aPicks[aPickCount] = aGridItem;
			aPickCount++;
		}
	}

	if (aPickCount > 0)
	{
		PvzpPickFromArray(aPicks, aPickCount)->mGridItemState = GridItemState::GRIDITEM_STATE_GRAVESTONE_SPECIAL;
	}
}

void Board::SpawnZombiesFromPool()
{
	if (mIceTrapCounter > 0)
		return;

	int aCount, aZombiePoints;
	if (mLevel == 21 || mLevel == 22 || mLevel == 31 || mLevel == 32)
	{
		aCount = 2;
		aZombiePoints = 3;
	}
	else if (mLevel == 23 || mLevel == 24 || mLevel == 25 || mLevel == 33 || mLevel == 34 || mLevel == 35)
	{
		aCount = 3;
		aZombiePoints = 5;
	}
	else
	{
		aCount = 3;
		aZombiePoints = 7;
	}

	int aGridArrayCount = 0;
	PvzpWeightedGridArray aGridArray[MAX_POOL_GRID_SIZE];
	for (int aGridX = 5; aGridX < MAX_GRID_SIZE_X; aGridX++)
	{
		for (int aGridY = 2; aGridY <= 3; aGridY++)
		{
			aGridArray[aGridArrayCount].mX = aGridX;
			aGridArray[aGridArrayCount].mY = aGridY;
			aGridArray[aGridArrayCount].mWeight = 10000;
			aGridArrayCount++;
			PVZP_ASSERT(aGridArrayCount <= MAX_POOL_GRID_SIZE);
		}
	}

	aGridArrayCount = std::max(aGridArrayCount, 0);
	for (int i = 0; i < aCount; i++)
	{
		PvzpWeightedGridArray* aGrid = PvzpPickFromWeightedGridArray(aGridArray, aGridArrayCount);
		aGrid->mWeight = 0;

		const auto aSpawn = PickGraveRisingZombieType();
		Zombie* aZombie = AddZombieInRow(aSpawn, aGrid->mY, mCurrentWave);
		if (aZombie == nullptr)
		{
			return;
		}

		aZombie->RiseFromGrave(aGrid->mX, aGrid->mY);
		aZombiePoints -= GetZombieDefinition(aSpawn.kind).mZombieValue;
		aZombiePoints = std::max(aZombiePoints, 1);
	}
}

void Board::SetupBungeeDrop(BungeeDropGrid* theBungeeDropGrid)
{
	theBungeeDropGrid->mGridArrayCount = 0;
	for (int aGridX = 4; aGridX < MAX_GRID_SIZE_X; aGridX++)
	{
		for (int aGridY = 0; aGridY <= 4; aGridY++)
		{
			int aCount = theBungeeDropGrid->mGridArrayCount;
			theBungeeDropGrid->mGridArray[aCount].mX = aGridX;
			theBungeeDropGrid->mGridArray[aCount].mY = aGridY;
			theBungeeDropGrid->mGridArray[aCount].mWeight = 10000;
			theBungeeDropGrid->mGridArrayCount++;
			PVZP_ASSERT(static_cast<size_t>(theBungeeDropGrid->mGridArrayCount) <= LENGTH(theBungeeDropGrid->mGridArray));
		}
	}
}

void Board::BungeeDropZombie(BungeeDropGrid* theBungeeDropGrid, const ZombieSpawn& theSpawn)
{
	PvzpWeightedGridArray* aGrid = PvzpPickFromWeightedGridArray(theBungeeDropGrid->mGridArray, theBungeeDropGrid->mGridArrayCount);
	aGrid->mWeight = 1;

	Zombie* aBungeeZombie = AddZombie(ZombieType::ZOMBIE_BUNGEE, mCurrentWave);
	if (!aBungeeZombie || aBungeeZombie->mDead)
		return;
	Zombie* aZombie = AddZombie(theSpawn.kind, mCurrentWave);
	if (!aZombie)
	{
		aBungeeZombie->DieNoLoot();
		return;
	}
	if (theSpawn.HasArmor())
		aZombie->EquipLayeredArmor(theSpawn.helm, theSpawn.extraHelm, theSpawn.shield);

	aBungeeZombie->BungeeDropZombie(aZombie, aGrid->mX, aGrid->mY);
}

void Board::SpawnZombiesFromSky()
{
	if (mIceTrapCounter > 0)
		return;

	if (mApp->UsesRelayCombatRules())
	{
		const int aCount = mLevel == 41 || mLevel == 42 ? 2 : 3;
		for (int i = 0; i < aCount; ++i)
			AddZombie(ZOMBIE_BUNGEE, mCurrentWave);
		return;
	}

	int aCount, aZombiePoints;
	if (mLevel == 41 || mLevel == 42)
	{
		aCount = 2;
		aZombiePoints = 3;
	}
	else if (mLevel == 43 || mLevel == 44 || mLevel == 45)
	{
		aCount = 3;
		aZombiePoints = 5;
	}
	else
	{
		aCount = 3;
		aZombiePoints = 7;
	}

	BungeeDropGrid aBungeeDropGrid;
	SetupBungeeDrop(&aBungeeDropGrid);
	aCount = std::min(aCount, aBungeeDropGrid.mGridArrayCount);

	if (aBungeeDropGrid.mGridArrayCount == 0 || aCount <= 0)
		return;

	for (int i = 0; i < aCount; i++)
	{
		const auto aSpawn = PickGraveRisingZombieType();
		BungeeDropZombie(&aBungeeDropGrid, aSpawn);
		aZombiePoints -= GetZombieDefinition(aSpawn.kind).mZombieValue;
		aZombiePoints = std::max(aZombiePoints, 1);
	}
}

void Board::SpawnZombiesFromGraves()
{
	if (HasGiantTossArenaMutator() || IsRelayScoreMode())
		return;

	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_WAR_AND_PEAS || mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_WAR_AND_PEAS_2)
		return;

	if (StageHasRoof())
	{
		SpawnZombiesFromSky();
	}
	else if (StageHasPool())
	{
		SpawnZombiesFromPool();
		return;
	}

//	int aZombiePoints = GetGraveStonesCount();
	for (GridItem* aGridItem : mGridItems)
	{
		if (aGridItem->mDead)
			continue;
		if (aGridItem->mGridItemType != GridItemType::GRIDITEM_GRAVESTONE || aGridItem->mGridItemCounter < 100 ||
			aGridItem->IsNoSpawnGraveStone())
		{
			continue;
		}
		if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_GRAVE_DANGER && Rand(mNumWaves) > mCurrentWave)
		{
			continue;
		}

		const auto aSpawn = PickGraveRisingZombieType();
		Zombie* aZombie = aSpawn.HasArmor() ? AddZombieInRow(aSpawn, aGridItem->mGridY, mCurrentWave) :
			AddZombie(aSpawn.kind, mCurrentWave);
		if (aZombie == nullptr)
		{
			return;
		}

		aZombie->RiseFromGrave(aGridItem->mGridX, aGridItem->mGridY);
		/*
		aZombiePoints -= GetZombieDefinition(aSpawn.kind).mZombieValue;
		if (aZombieType < 1)
		{
			aZombiePoints = 1;
		}
		*/
	}
}

int Board::TotalZombiesHealthInWave(int theWaveIndex)
{
	int aTotalHealth = 0;
	for (Zombie* aZombie : mZombies)
	{
		if (aZombie->mDead)
			continue;
		if (aZombie->mFromWave == theWaveIndex && !aZombie->mMindControlled && !aZombie->IsDeadOrDying() &&
			aZombie->mZombieType != ZOMBIE_BUNGEE && !aZombie->mAirdropped && aZombie->mRelatedZombieID == ZOMBIEID_NULL)
		{
			aTotalHealth += aZombie->mBodyHealth + aZombie->mHelmHealth + aZombie->mExtraHelmHealth + aZombie->mShieldHealth * 0.2f + aZombie->mFlyingHealth;
		}
	}
	return aTotalHealth;
}

void GrantScoreSteel(Board& board, Zombie* z, bool eligible)
{
	if (!eligible || !z || !board.IsRelayScoreMode() || !board.HasEnemyHex(EnemyHex::SteelReinforcement) ||
		z->mIsBlindBox || (z->mZombieType != ZOMBIE_NORMAL && z->mZombieType != ZOMBIE_DUCKY_TUBE) ||
		z->mExtraHelmHealth > 0 || Rand(100) >= 35) return;
	z->mInitialScoreValueBp = z->ScoreModeValueBp();
	const int hp = Zombie::LayeredHelmHealth(HELMTYPE_PAIL) * (100 + z->mPersonalCorruption.armorBonusPct) / 100;
	if (!z->mHelmHealth)
	{
		z->mHelmType = HELMTYPE_PAIL;
		z->mHelmMaxHealth = z->mHelmHealth = hp;
		z->RefreshLayeredArmorTracks();
	}
	else
	{
		z->mExtraHelmType = HELMTYPE_PAIL;
		z->mEnemyHexExtraMaxOverride = z->mExtraHelmHealth = hp;
	}
}

void Board::SpawnZombieWave()
{
	if (IsFlagWave(mCurrentWave) && HasRelayPortalMutator())
		RelocateRelayPortals();
	mChallenge->SpawnZombieWave();
	if (mApp->IsBungeeBlitzLevel())
	{
		if (mApp->UsesRelayCombatRules())
		{
			for (int i = 0; i < MAX_ZOMBIES_IN_WAVE; i++)
			{
				ZombieType aZombieType = mZombiesInWave[mCurrentWave][i];
				if (aZombieType == ZombieType::ZOMBIE_INVALID)
					break;

				AddZombie(aZombieType == ZOMBIE_ZAMBONI ? ZOMBIE_ZAMBONI : ZOMBIE_BUNGEE, mCurrentWave);
			}
		}
		else
		{
			BungeeDropGrid aBungeeDropGrid;
			SetupBungeeDrop(&aBungeeDropGrid);
			for (int i = 0; i < MAX_ZOMBIES_IN_WAVE; i++)
			{
				ZombieType aZombieType = mZombiesInWave[mCurrentWave][i];
				if (aZombieType == ZombieType::ZOMBIE_INVALID)
					break;

				if (aZombieType == ZombieType::ZOMBIE_BUNGEE || aZombieType == ZombieType::ZOMBIE_ZAMBONI)
				{
					AddZombie(aZombieType, mCurrentWave);
				}
				else
				{
					BungeeDropZombie(&aBungeeDropGrid, {aZombieType});
				}
			}
		}
	}
	else
	{
		PVZP_ASSERT(mCurrentWave >= 0 && mCurrentWave < MAX_ZOMBIE_WAVES && mCurrentWave < mNumWaves);
		const int anEscortCount = HasGiantTossArenaMutator()
			? ActiveGameConfig::Int("stage_mutators.giant_toss_arena.escortsPerGiant", 2, 1, 2)
			: 0;
		int aGroupRow = -1;
		int aGiantIndex = -1;
		auto storm = EgyptSandstormSystem::Begin(*this, mCurrentWave + 1, IsFlagWave(mCurrentWave), false);
		for (int i = 0; i < MAX_ZOMBIES_IN_WAVE; i++)
		{
			ZombieType aZombieType = mZombiesInWave[mCurrentWave][i];
			if (aZombieType == ZombieType::ZOMBIE_INVALID)
				break;

			if (aZombieType == ZombieType::ZOMBIE_BOBSLED && !CanAddBobSled())
			{
				if (mApp->IsRelayRoomMatch() || IsRelayScoreMode())
				{
					AddZombie(ZombieType::ZOMBIE_FOOTBALL, mCurrentWave);
				}
				else
				{
					for (int i = 0; i < MAX_ZOMBIE_FOLLOWERS; i++)
					{
						AddZombie(ZombieType::ZOMBIE_NORMAL, mCurrentWave);  // spawn 4 normal zombies instead of the bobsled team
					}
				}
			}
			else
			{
				const ZombieSpawn* aSpawn = nullptr;
				if (mApp->IsRelayRoomMatch())
				{
					const auto& aWaves = mApp->mRelay->GetRoom().stage.waves;
					if (static_cast<size_t>(mCurrentWave) < aWaves.size() &&
						static_cast<size_t>(i) < aWaves[mCurrentWave].size())
						aSpawn = &aWaves[mCurrentWave][i];
				}
				else if (HasMultiArmorModifier() || !mCustomWaveSpawns.empty())
				{
					if (static_cast<size_t>(mCurrentWave) < mCustomWaveSpawns.size() &&
						static_cast<size_t>(i) < mCustomWaveSpawns[static_cast<size_t>(mCurrentWave)].size())
						aSpawn = &mCustomWaveSpawns[static_cast<size_t>(mCurrentWave)][static_cast<size_t>(i)];
				}
				if (anEscortCount != 0 && i > aGiantIndex && i + anEscortCount < MAX_ZOMBIES_IN_WAVE)
				{
					const ZombieType aGiant = mZombiesInWave[mCurrentWave][i + anEscortCount];
					if (aGiant == ZOMBIE_GARGANTUAR || aGiant == ZOMBIE_REDEYE_GARGANTUAR)
					{
						aGroupRow = PickRowForNewZombie(aGiant, true);
						aGiantIndex = i + anEscortCount;
					}
				}
				if (i <= aGiantIndex)
				{
					if (aSpawn && aSpawn->kind == aZombieType && aSpawn->HasArmor())
						AddZombieInRow(*aSpawn, aGroupRow, mCurrentWave);
					else
						AddZombieInRow(aZombieType, aGroupRow, mCurrentWave);
					continue;
				}
				if (EgyptSandstormSystem::Intercept(*this, storm,
					aSpawn && aSpawn->kind == aZombieType ? *aSpawn : ZombieSpawn{aZombieType}))
					continue;
				Zombie* aSpawned = nullptr;
				if (aSpawn && aSpawn->kind == aZombieType && aSpawn->HasArmor())
				{
					const bool aLandOnly = aZombieType == ZOMBIE_NORMAL &&
						(aSpawn->extraHelm != HELMTYPE_NONE || aSpawn->shield != SHIELDTYPE_NONE);
					aSpawned = AddZombieInRow(*aSpawn, PickRowForNewZombie(aZombieType, aLandOnly), mCurrentWave);
				}
				else
					aSpawned = AddZombie(aZombieType, mCurrentWave);
				GrantScoreSteel(*this, aSpawned, (mCurrentWave + 1) % 3 == 0 || IsFlagWave(mCurrentWave));
				if (aSpawned && HasColumnMutator())
					aSpawned->mPosX += RandRangeFloat(0.0f, 110.0f);
			}
		}
	}

	if (!IsRelayZombossStage() && !IsRelayScoreEndless())
	{
		EgyptGravestoneSystem::OnWaveSpawned(*this, mCurrentWave, IsFlagWave(mCurrentWave));
	}

	if (mCurrentWave == mNumWaves - 1 && !mApp->IsContinuousChallenge() && !IsRelayScoreMode() &&
		!EgyptGravestoneSystem::IsActiveOnBoard(*this))
	{
		mRiseFromGraveCounter = 200;
	}
	if (IsFlagWave(mCurrentWave))
	{
		mFlagRaiseCounter = FLAG_RAISE_TIME;
		if (!IsRelayScoreMode())
		{
			const int supply = mApp->GetRelayPerks().ReserveFlagSun();
			if (supply > 0)
			{
				const int previous = mSunMoney;
				AddSharedSunPickup(supply);
				mRelaySupplySun = mSunMoney - previous;
				mRelaySupplyTick = mMainCounter;
				if (mRelaySupplySun > 0)
					mApp->PlayFoley(FoleyType::FOLEY_SUN);
			}
		}
	}
	mCurrentWave++;
	mTotalSpawnedWaves++;
	if (mCurrentWave > 1)
		mApp->SavePlantStars();
}

bool Board::IsPortalModifierActive() const
{
	return mApp->mGameMode == GAMEMODE_CHALLENGE_PORTAL_COMBAT || HasRelayPortalMutator();
}

bool Board::HasRelayPortalMutator() const
{
	if (mApp->mAugmentTestActive)
		return mApp->mAugmentTest.stage == AugmentTestStage::Portal || mApp->mAugmentTest.stage == AugmentTestStage::PortalHard;
	if (!mApp->IsRelayRoomMatch())
		return false;
	const auto& aRoom = mApp->mRelay->GetRoom();
	return aRoom.hasStage && aRoom.stage.activeMutatorId == "portal";
}

bool Board::HasProtectSunflowerMutator() const
{
	if (mApp->mAugmentTestActive)
		return mApp->mAugmentTest.stage == AugmentTestStage::ProtectSunflower;
	if (!mApp->IsRelayRoomMatch())
		return false;
	const auto& aRoom = mApp->mRelay->GetRoom();
	return aRoom.hasStage && aRoom.stage.activeMutatorId == "protect-sunflower";
}

namespace
{
struct VaseZombieEntry
{
	ZombieSpawn spawn;
	int weight;
	int minStage;
	int minDifficulty = 0;
};

constexpr VaseZombieEntry LandVaseZombies[] = {
	{{ZOMBIE_NORMAL}, 150, 2}, {{ZOMBIE_TRAFFIC_CONE}, 180, 2}, {{ZOMBIE_NEWSPAPER}, 100, 2},
	{{ZOMBIE_POLEVAULTER}, 90, 2}, {{ZOMBIE_PAIL}, 120, 2}, {{ZOMBIE_DOOR}, 100, 2},
	{{ZOMBIE_FOOTBALL}, 60, 3}, {{ZOMBIE_DANCER}, 50, 3}, {{ZOMBIE_JACK_IN_THE_BOX}, 45, 4},
	{{ZOMBIE_LADDER}, 45, 4}, {{ZOMBIE_DIGGER}, 40, 4}, {{ZOMBIE_POGO}, 40, 4},
	{{ZOMBIE_CATAPULT}, 25, 5}, {{ZOMBIE_ZAMBONI}, 20, 5},
	{{ZOMBIE_GARGANTUAR}, 12, 6, 1}, {{ZOMBIE_REDEYE_GARGANTUAR}, 5, 9, 2},
	{{ZOMBIE_NORMAL, HELMTYPE_TRAFFIC_CONE, HELMTYPE_NONE, SHIELDTYPE_NEWSPAPER}, 70, 3},
	{{ZOMBIE_NORMAL, HELMTYPE_PAIL, HELMTYPE_NONE, SHIELDTYPE_NEWSPAPER}, 45, 5},
	{{ZOMBIE_NORMAL, HELMTYPE_PAIL, HELMTYPE_NONE, SHIELDTYPE_DOOR}, 40, 5},
	{{ZOMBIE_NORMAL, HELMTYPE_PAIL, HELMTYPE_PAIL, SHIELDTYPE_NEWSPAPER}, 18, 8, 2},
};

constexpr VaseZombieEntry PoolVaseZombies[] = {
	{{ZOMBIE_NORMAL}, 180, 2}, {{ZOMBIE_TRAFFIC_CONE}, 180, 2}, {{ZOMBIE_PAIL}, 200, 2},
	{{ZOMBIE_SNORKEL}, 180, 2}, {{ZOMBIE_DOLPHIN_RIDER}, 120, 3},
	{{ZOMBIE_DUCKY_TUBE, HELMTYPE_PAIL, HELMTYPE_PAIL}, 90, 4},
	{{ZOMBIE_DUCKY_TUBE, HELMTYPE_FOOTBALL, HELMTYPE_FOOTBALL}, 35, 7, 2},
};

constexpr SeedType CommonVaseSeeds[] = {
	SEED_WALLNUT, SEED_POTATOMINE, SEED_SNOWPEA, SEED_FUMESHROOM,
	SEED_CABBAGEPULT, SEED_KERNELPULT, SEED_BLOVER,
};
constexpr SeedType GreenVaseSeeds[] = {
	SEED_CHERRYBOMB, SEED_JALAPENO, SEED_SQUASH, SEED_TALLNUT, SEED_PUMPKINSHELL,
	SEED_ICESHROOM, SEED_WINTERMELON, SEED_GLOOMSHROOM,
};

ZombieSpawn PickVaseZombie(Board& theBoard, bool thePool, int theRow)
{
	const bool aRelay = theBoard.mApp->IsRelayRoomMatch();
	const int aStage = aRelay ? theBoard.mApp->mRelay->GetRoom().stage.index : 2;
	const int aDifficulty = aRelay ? theBoard.mApp->mRelay->GetRoom().difficulty : 1;
	const bool aRoof = theBoard.StageHasRoof();
	const std::span<const VaseZombieEntry> aPool = thePool
		? std::span<const VaseZombieEntry>(PoolVaseZombies) : std::span<const VaseZombieEntry>(LandVaseZombies);
	PvzpWeightedArray aCandidates[std::size(LandVaseZombies)];
	int aCount = 0;
	for (size_t i = 0; i < aPool.size(); ++i)
	{
		const auto& anEntry = aPool[i];
		if (aStage < anEntry.minStage || aDifficulty < anEntry.minDifficulty ||
			(aRoof && anEntry.spawn.kind == ZOMBIE_ZAMBONI) ||
			(theBoard.mHasWaterwayMap && anEntry.spawn.kind == ZOMBIE_DIGGER && theBoard.IsPoolSquare(0, theRow)))
			continue;
		aCandidates[aCount].mItem = static_cast<int>(i);
		aCandidates[aCount++].mWeight = static_cast<float>(anEntry.weight);
	}
	if (aCount == 0)
		return {ZOMBIE_NORMAL};
	return aPool[PvzpPickFromWeightedArray(aCandidates, aCount)].spawn;
}
}

bool Board::HasVaseDropMutator() const
{
	if (mApp->mAugmentTestActive)
		return mApp->mAugmentTest.stage == AugmentTestStage::VaseDrop;
	if (!mApp->IsRelayRoomMatch())
		return false;
	const auto& aRoom = mApp->mRelay->GetRoom();
	return aRoom.hasStage && aRoom.stage.activeMutatorId == "vase_drop";
}

void Board::PreloadVaseDropResources()
{
	Zombie::PreloadZombieResources(ZOMBIE_BUNGEE);
	for (const auto& anEntry : LandVaseZombies)
		Zombie::PreloadZombieResources(anEntry.spawn.kind);
	if (HasWaterTerrain())
	{
		for (const auto& anEntry : PoolVaseZombies)
			Zombie::PreloadZombieResources(anEntry.spawn.kind);
	}
	for (const auto aSeed : CommonVaseSeeds)
		Plant::PreloadPlantResources(aSeed);
	for (const auto aSeed : GreenVaseSeeds)
		Plant::PreloadPlantResources(aSeed);
}

void Board::UpdateVaseDrop()
{
	std::erase_if(mVaseDropHasteUntil, [this](const auto& anEntry) {
		return anEntry.second <= mMainCounter || !ZombieTryToGet(anEntry.first);
	});
	if (--mVaseDropCountdown > 0)
		return;

	mVaseDropCountdown = RandRangeInt(1200, 1800);
	std::array<int, MAX_GRID_SIZE_Y> aRows{};
	int aRowCount = 0;
	for (int aRow = 0; aRow < MAX_GRID_SIZE_Y; ++aRow)
	{
		if (RowCanHaveZombies(aRow))
			aRows[aRowCount++] = aRow;
	}

	const int aDifficulty = mApp->IsRelayRoomMatch() ? mApp->mRelay->GetRoom().difficulty : 1;
	const int aZombiePercent = aDifficulty >= 3 ? 80 : aDifficulty == 2 ? 70 : 60;
	const int aZombieWeight = aZombiePercent * 100;
	const int aSunWeight = (10000 - aZombieWeight) * 5 / 8; // Split non-zombie drops between sun and cards in the original 25:15 ratio.
	const int aDropCount = std::min(RandRangeInt(1, 2), aRowCount);
	for (int i = 0; i < aDropCount && mGridItems.HasCapacity(); ++i)
	{
		const int aRowIndex = Rand(aRowCount);
		const int aRow = aRows[aRowIndex];
		aRows[aRowIndex] = aRows[--aRowCount];
		int aCol = MAX_GRID_SIZE_X - 1;
		while (aCol >= 5 && (GetGridItemAt(GRIDITEM_VASE_DROP, aCol, aRow) ||
			EgyptGravestoneSystem::OccupiesCell(*this, aCol, aRow)))
			--aCol;
		if (aCol < 5)
			continue;

		GridItem* aVase = mGridItems.TryAlloc();
		if (!aVase)
			break;
		aVase->mGridItemType = GRIDITEM_VASE_DROP;
		aVase->mGridX = aCol;
		aVase->mGridY = aRow;
		aVase->mGridItemCounter = -GridItem::VaseCarrierTravelTicks;
		aVase->mRenderOrder = MakeRenderOrder(RENDER_LAYER_TOP, aRow, 0);
		const bool aGreen = Rand(100) < 15;
		aVase->mGridItemState = aGreen ? GRIDITEM_STATE_SCARY_POT_LEAF : GRIDITEM_STATE_SCARY_POT_QUESTION;
		const int aRoll = Rand(10000);
		if (aGreen || aRoll >= aZombieWeight + aSunWeight)
		{
			aVase->mScaryPotType = SCARYPOT_SEED;
			aVase->mSeedType = aGreen ? GreenVaseSeeds[Rand(static_cast<int>(std::size(GreenVaseSeeds)))]
				: CommonVaseSeeds[Rand(static_cast<int>(std::size(CommonVaseSeeds)))];
		}
		else if (aRoll < aZombieWeight)
		{
			aVase->mScaryPotType = SCARYPOT_ZOMBIE;
			aVase->mVaseZombieSpawn = PickVaseZombie(*this, IsPoolSquare(aCol, aRow), aRow);
			aVase->mZombieType = aVase->mVaseZombieSpawn.kind;
		}
		else
		{
			aVase->mScaryPotType = SCARYPOT_SUN;
			aVase->mSunCount = RandRangeInt(2, 4);
		}

		auto* aCarrier = mApp->AddReanimation(GridToPixelX(aCol, aRow) - 19.0f,
			GridToPixelY(aCol, aRow) - 56.0f - GridItem::VaseCarrierTravelTicks * 8.0f, aVase->mRenderOrder, REANIM_BUNGEE);
		if (!aCarrier)
			continue;
		aCarrier->mIsAttachment = true;
		aCarrier->PlayReanim("anim_drop", REANIM_LOOP, 0, 24.0f);
		aCarrier->SetTruncateDisappearingFrames(nullptr, false);
		aCarrier->AssignRenderGroupToPrefix("Zombie_bungi_rightarm_lower2", GridItem::VaseCarrierArms);
		aCarrier->AssignRenderGroupToPrefix("Zombie_bungi_rightarm_hand2", GridItem::VaseCarrierArms);
		aCarrier->AssignRenderGroupToPrefix("Zombie_bungi_leftarm_lower2", GridItem::VaseCarrierArms);
		aCarrier->AssignRenderGroupToPrefix("Zombie_bungi_leftarm_hand2", GridItem::VaseCarrierArms);
		aVase->mGridItemReanimID = mApp->ReanimationGetID(aCarrier);
	}
}

void Board::LandDroppedVase(GridItem* theVase)
{
	if (mZombies.mSize >= mZombies.mMaxSize - 1 || !mApp->CanAddReanimations(1))
	{
		theVase->GridItemDie();
		return;
	}
	// The stationary target shares projectile aiming and collision with zombies.
	Zombie* aTarget = mZombies.DataArrayAlloc();
	aTarget->ZombieInitialize(theVase->mGridY, ZOMBIE_NORMAL, false, nullptr, Zombie::ZOMBIE_WAVE_VASE_DROP);
	mApp->RemoveReanimation(aTarget->mBodyReanimID);
	aTarget->mBodyReanimID = ReanimationID::REANIMATIONID_NULL;
	aTarget->mVisible = false;
	aTarget->mHasHead = false;
	aTarget->mBodyHealth = aTarget->mBodyMaxHealth = 300;
	aTarget->mVelX = 0;
	aTarget->mTargetCol = theVase->mGridX;
	aTarget->mX = GridToPixelX(theVase->mGridX, theVase->mGridY);
	aTarget->mY = GridToPixelY(theVase->mGridX, theVase->mGridY);
	aTarget->mPosX = static_cast<float>(aTarget->mX);
	aTarget->mPosY = static_cast<float>(aTarget->mY);
	aTarget->mZombieRect = Rect(13, 15, 50, 70);
	mApp->PlayFoley(FOLEY_GRASSSTEP);
}

void Board::BreakDroppedVase(Zombie* theTarget)
{
	GridItem* aVase = GetGridItemAt(GRIDITEM_VASE_DROP, theTarget->mTargetCol, theTarget->mRow);
	theTarget->mDead = true;
	if (!aVase)
		return;

	const int aCol = aVase->mGridX;
	const int aRow = aVase->mGridY;
	const int aX = GridToPixelX(aCol, aRow);
	const int aY = GridToPixelY(aCol, aRow);
	aVase->GridItemDie();
	mApp->PlayFoley(FOLEY_VASE_BREAKING);
	mApp->AddPvzpParticle(aX + 20, aY, RENDER_LAYER_GROUND,
		aVase->mGridItemState == GRIDITEM_STATE_SCARY_POT_LEAF ? PARTICLE_VASE_SHATTER_LEAF : PARTICLE_VASE_SHATTER);

	if (aVase->mScaryPotType == SCARYPOT_SEED && mCoins.HasCapacity())
	{
		auto* aCard = AddCoin(aX + 20, aY, COIN_USABLE_SEED_PACKET, COIN_MOTION_FROM_PLANT);
		if (!aCard)
			return;
		aCard->mUsableSeedType = Weather::Card(aVase->mSeedType, HasFrozenPool());
		aCard->mIsVaseDropCard = true;
	}
	else if (aVase->mScaryPotType == SCARYPOT_SUN)
	{
		for (int i = 0; i < aVase->mSunCount; ++i)
			AddSunDrop(aX + 6 + 14 * i, aY, 25, COIN_SUN, COIN_MOTION_FROM_PLANT);
	}
	else if (aVase->mScaryPotType == SCARYPOT_ZOMBIE)
	{
		auto aSpawn = aVase->mVaseZombieSpawn;
		aSpawn.kind = aVase->mZombieType;
		auto* aZombie = AddZombieInRow(aSpawn, aRow, std::max(0, mCurrentWave - 1));
		if (!aZombie)
			return;
		aZombie->mPosX = static_cast<float>(aX - 25);
		aZombie->mPosY = aZombie->GetPosYBasedOnRow(aRow);
		aZombie->SyncSpawnedPoolState(true);
		SetVaseDropHaste(aZombie, VaseDropHasteDuration);
	}
}

void Board::SetVaseDropHaste(Zombie* theZombie, int theTicks)
{
	if (theTicks > 0)
		mVaseDropHasteUntil[ZombieGetID(theZombie)] = mMainCounter + std::min(theTicks, VaseDropHasteDuration);
}

int Board::VaseDropHasteTicks(Zombie* theZombie)
{
	if (mVaseDropHasteUntil.empty())
		return 0;
	const auto anEntry = mVaseDropHasteUntil.find(ZombieGetID(theZombie));
	if (anEntry == mVaseDropHasteUntil.end() || anEntry->second <= mMainCounter)
		return 0;
	return static_cast<int>(anEntry->second - mMainCounter);
}

float Board::VaseDropMoveMultiplier(Zombie* theZombie)
{
	return VaseDropHasteTicks(theZombie) > 0 ? 1.3f : 1.0f;
}

bool Board::HasAcidRainMutator() const
{
	return Weather::Current(*this) == Weather::Kind::AcidRain;
}

void Board::InitStageModifiers()
{
	mStageModifiers = STAGE_MOD_NONE;
	if (!mApp)
		return;
	switch (mApp->mGameMode)
	{
	case GameMode::GAMEMODE_CHALLENGE_NEW_COLUMN:
		mStageModifiers = STAGE_MOD_COLUMN | STAGE_MOD_MULTI_ARMOR;
		break;
	case GameMode::GAMEMODE_CHALLENGE_SNOW_SKATING:
		mStageModifiers = STAGE_MOD_SNOW_SKATING | STAGE_MOD_MULTI_ARMOR;
		break;
	case GameMode::GAMEMODE_CHALLENGE_FULL_POOL_DRIFTWOOD:
		mStageModifiers = STAGE_MOD_FULL_POOL | STAGE_MOD_MULTI_ARMOR;
		break;
	case GameMode::GAMEMODE_CHALLENGE_RANDOM_PROJECTILES:
		mStageModifiers = STAGE_MOD_RANDOM_PROJECTILES | STAGE_MOD_MULTI_ARMOR;
		break;
	case GameMode::GAMEMODE_CHALLENGE_GARGANTUAR_LEGION:
		mStageModifiers = STAGE_MOD_GIANT_TOSS_ARENA | STAGE_MOD_MULTI_ARMOR;
		break;
	default:
		break;
	}
}

bool Board::HasRandomProjectilesMutator() const
{
	if (mStageModifiers & STAGE_MOD_RANDOM_PROJECTILES)
		return true;
	if (mApp->mAugmentTestActive)
		return mApp->mAugmentTest.stage == AugmentTestStage::RandomProjectiles;
	if (!mApp->IsRelayRoomMatch())
		return false;
	const auto& aRoom = mApp->mRelay->GetRoom();
	return aRoom.hasStage && aRoom.stage.activeMutatorId == "random_projectiles";
}

bool Board::HasGiantTossArenaMutator() const
{
	if (mStageModifiers & STAGE_MOD_GIANT_TOSS_ARENA)
		return true;
	if (mApp->mAugmentTestActive)
		return mApp->mAugmentTest.stage == AugmentTestStage::GiantTossArena;
	return mApp->IsRelayRoomMatch() && mApp->mRelay &&
		mApp->mRelay->GetRoom().stage.activeMutatorId == "giant_toss_arena";
}

bool Board::HasColumnMutator() const
{
	if (mStageModifiers & STAGE_MOD_COLUMN)
		return true;
	if (mApp->mAugmentTestActive)
		return mApp->mAugmentTest.stage == AugmentTestStage::Column;
	return mApp->IsRelayRoomMatch() && mApp->mRelay &&
		mApp->mRelay->GetRoom().stage.activeMutatorId == "column_like_you_see_em";
}

bool Board::AllowFoleyThisTick(int theFoleyType)
{
	if (theFoleyType < 0 || static_cast<size_t>(theFoleyType) >= mFoleyTickCounts.size())
		return true;
	switch (static_cast<FoleyType>(theFoleyType))
	{
	case FoleyType::FOLEY_SPLAT:
	case FoleyType::FOLEY_CHOMP:
	case FoleyType::FOLEY_CHERRYBOMB:
	case FoleyType::FOLEY_MELONIMPACT:
	case FoleyType::FOLEY_JUICY:
	case FoleyType::FOLEY_BONK:
	case FoleyType::FOLEY_SHIELD_HIT:
	case FoleyType::FOLEY_PLASTIC_HIT:
	case FoleyType::FOLEY_SQUASH_HMM:
	case FoleyType::FOLEY_THUMP:
	case FoleyType::FOLEY_JALAPENO_IGNITE:
		if (mFoleyTickCounts[static_cast<size_t>(theFoleyType)] >= 2)
			return false;
		++mFoleyTickCounts[static_cast<size_t>(theFoleyType)];
		return true;
	default:
		return true;
	}
}

bool Board::HasBlindBoxMutator() const
{
	if (IsBossTestStage())
		return mTestBoss.active && mTestBoss.hijackRemainingMs > 0 && mTestBoss.hijackMutator == "blind_box";
	if (mApp->mAugmentTestActive)
		return mApp->mAugmentTest.stage == AugmentTestStage::BlindBox;
	if (!mApp->IsRelayRoomMatch())
		return false;
	const auto& aRoom = mApp->mRelay->GetRoom();
	if (!aRoom.hasStage)
		return false;
	return aRoom.stage.activeMutatorId == "blind_box" ||
		(aRoom.stage.boss.active && aRoom.stage.boss.hijackRemainingMs > 0 && aRoom.stage.boss.hijackMutator == "blind_box");
}

bool Board::IsBossTestStage() const
{
	return mApp->mAugmentTestActive && mApp->mAugmentTest.stage == AugmentTestStage::BossZomboss;
}

bool Board::IsRelayZombossStage() const
{
	if (HasConveyorBeltSeedBank())
		return false;
	if (IsBossTestStage())
		return mTestBoss.active;
	if (!mApp->IsRelayRoomMatch())
		return false;
	const auto& aRoom = mApp->mRelay->GetRoom();
	return aRoom.hasStage && aRoom.stage.boss.active;
}

const RelayClient::StageInfo::BossInfo& Board::ActiveBossInfo() const
{
	if (IsBossTestStage())
		return mTestBoss;
	return mApp->mRelay->GetRoom().stage.boss;
}

static uint64_t BossSurgeIntervalMs(int phase)
{
	const double fallback = ActiveGameConfig::Number("boss_zomboss.backgroundSpawner.surge.periodicIntervalSecInP2P3",
		phase >= 3 ? 28.0 : 42.0, 5.0, 120.0);
	const auto key = phase >= 3 ? "boss_zomboss.backgroundSpawner.surge.periodicIntervalSecInP3" :
		"boss_zomboss.backgroundSpawner.surge.periodicIntervalSecInP2";
	return static_cast<uint64_t>(std::lround(ActiveGameConfig::Number(key, fallback, 5.0, 120.0) * 1000.0));
}

static uint64_t BossDelayMs(std::string_view key, double fallback)
{
	const double seconds = ActiveGameConfig::Number(key, fallback,
		std::numeric_limits<double>::lowest(), std::numeric_limits<double>::max());
	const double ms = std::ceil(std::max(0.0, seconds) * 1000.0);
	return ms >= static_cast<double>(UINT64_MAX) ? UINT64_MAX : static_cast<uint64_t>(ms);
}

void Board::EndTestBossBend(bool phaseChange)
{
	if (mTestBoss.actionCol == 0 && mTestBoss.actionRemainingMs > 1500)
		mTestBossBallEnd = mTestBossElapsedMs;
	const uint64_t recovery = phaseChange ? 2500 : 2000;
	mTestBossRisenAt = mTestBossElapsedMs + recovery;
	mTestBoss.action = 0;
	mTestBoss.actionRemainingMs = recovery;
	mTestBossCooldownMs = std::max<uint64_t>(recovery, mTestBoss.phase >= 3 ? 1800 : 2800);
}

static uint32_t TestBossPhaseStartHp(uint32_t maxHp, int phase)
{
	if (phase == 1)
		return maxHp;
	const double ratio = phase == 2 ? ActiveGameConfig::Number("boss_zomboss.phaseThresholds.p2", 0.80, 0.05, 0.99)
		: ActiveGameConfig::Number("boss_zomboss.phaseThresholds.p3", 0.25, 0.01, 0.95);
	return static_cast<uint32_t>(std::ceil(maxHp * ratio));
}

void Board::InitTestZomboss()
{
	gTestBossEffectiveDamage.erase(this);
	mBossDeathComplete = false;
	mBossWaveDelay = 0;
	mTestBoss = {};
	mTestBoss.active = true;
	const int aBaseHp = ActiveGameConfig::Int("zombie_health.25", 180000, 1000, 1000000);
	const double aScale = ActiveGameConfig::Number("boss_zomboss.playerHealthScale.0", 1.0, 0.1, 10.0);
	const double aDiffMult = ActiveGameConfig::Number("boss_zomboss.difficultyHealthMultiplier.normal", 1.0, 0.1, 20.0);
	mTestBoss.maxHp = static_cast<uint32_t>(std::max<long>(1000L, std::lround(aBaseHp * aScale * aDiffMult)));
	mTestBoss.phase = std::clamp(mApp->mAugmentTest.bossStartPhase, 1, 3);
	mTestBoss.hp = TestBossPhaseStartHp(mTestBoss.maxHp, mTestBoss.phase);
	mTestBossCooldownMs = 2500;
	mTestBossElapsedMs = mTestBossRisenAt = mTestBossBallEnd = mTestBossLastBall = 0;
	mTestBossLastFire = mTestBossCountered = false;
	mTestBossNextRv = 0;
	mTestBossNextBungee = BossDelayMs("boss_zomboss.actions.initialBungeeDelaySec", 30);
	mTestBossLastAction = mTestBossInterruptCount = mTestBossThreshold = 0;
	mTestBossBgCooldownMs = BossDelayMs("boss_zomboss.backgroundSpawner.initialDelaySec", 20.0);
	mTestBossSurgeCooldownMs = BossSurgeIntervalMs(mTestBoss.phase);
	mTestBossBend = 0;
	mTestBossHeadDownDamage = 0;
	mBossZombieId = ZombieID::ZOMBIEID_NULL;
	mBossLastHp = 0;
	mBossLastPhase = 1;
	mBossHitstopTicks = 0;
	mBossRedFlashTicks = 0;
	mBossBarFlashTicks = 0;
	mBossBarShakeTicks = 0;
	mBossReactionFlashTicks = 0;
	mBossLastBgWaveSeq = 0;
	mBossLastBgSurgeSeq = 0;
}

void Board::UpdateTestZomboss()
{
	if (!mTestBoss.active || mTestBoss.hp == 0 || mTestBoss.action == 6)
		return;
	constexpr uint64_t kMs = 10;
	mTestBossElapsedMs += kMs;
	if (mTestBoss.hijackRemainingMs > 0)
	{
		mTestBoss.hijackRemainingMs = mTestBoss.hijackRemainingMs > kMs ? mTestBoss.hijackRemainingMs - kMs : 0;
		if (mTestBoss.hijackRemainingMs == 0)
			mTestBoss.hijackMutator.clear();
	}
	if (ActiveGameConfig::Flag("boss_zomboss.backgroundSpawner.enabled", true))
	{
		if (mTestBossBgCooldownMs > kMs)
		{
			mTestBossBgCooldownMs -= kMs;
		}
		else
		{
			++mTestBoss.bgWaveSeq;
			const char* aPhaseKey = mTestBoss.phase >= 3 ? "boss_zomboss.backgroundSpawner.phases.3.intervalSec"
				: mTestBoss.phase == 2 ? "boss_zomboss.backgroundSpawner.phases.2.intervalSec"
				: "boss_zomboss.backgroundSpawner.phases.1.intervalSec";
			const double aDefaultSec = mTestBoss.phase >= 3 ? 6.5 : mTestBoss.phase == 2 ? 9.5 : 15.0;
			mTestBossBgCooldownMs = static_cast<uint64_t>(std::lround(
				ActiveGameConfig::Number(aPhaseKey, aDefaultSec, 1.0, 60.0) * 1000.0));
		}
		if (mTestBoss.phase >= 2 && ActiveGameConfig::Flag("boss_zomboss.backgroundSpawner.surge.enabled", true))
		{
			if (mTestBossSurgeCooldownMs > kMs)
			{
				mTestBossSurgeCooldownMs -= kMs;
			}
			else
			{
				++mTestBoss.bgSurgeSeq;
				mTestBossSurgeCooldownMs = BossSurgeIntervalMs(mTestBoss.phase);
			}
		}
	}
	if (mTestBoss.action != 0)
	{
		mTestBoss.actionRemainingMs = mTestBoss.actionRemainingMs > kMs ? mTestBoss.actionRemainingMs - kMs : 0;
		if (mTestBoss.action == 1)
		{
			// Same 2 s spit track and 42% contact event as the authoritative clock.
			const auto remaining = mTestBoss.actionRemainingMs;
			if (mTestBoss.actionCol == 0 && remaining == 2660)
			{
				mTestBossLastBall = mTestBoss.actionSeq;
				mTestBossLastFire = mTestBoss.actionIsFire;
				mTestBossCountered = false;
			}
			if (mTestBoss.actionCol == 0 && remaining == 1500)
				mTestBossBallEnd = mTestBossElapsedMs;
			// Plain bends (col==1) and cancelled-ball bends (col==2) both run their full
			// configured/remaining window down to 0, matching the relay server.
			if (!remaining)
				EndTestBossBend();
			return;
		}
		if (mTestBoss.actionRemainingMs == 0)
		{
			if (mTestBoss.action == 4 || mTestBoss.action == 5)
			{
				const auto rates = BossActionRules::Load(1); // Test stage is solo Normal.
				const int phase = mTestBoss.phase;
				const auto prefix = BossActionRules::Phase(phase);
				const bool rv = mTestBoss.action == 5;
				const double seconds = rv
					? BossActionRules::Number(prefix + "minRvThrowCooldownSec", phase == 1 ? 0 : phase == 2 ? 60 : 48, 0, 86400)
					: BossActionRules::Number(prefix + "minBungeeCooldownSec", phase == 1 ? 48 : phase == 2 ? 42 : 34, 0, 86400);
				auto& next = rv ? mTestBossNextRv : mTestBossNextBungee;
				next = std::max(next, mTestBossElapsedMs + BossActionRules::CeilProduct(seconds * (rv ? rates.rvCooldown : rates.bungeeCooldown) * 1000));
			}
			mTestBoss.action = 0;
			mTestBossCooldownMs = mTestBoss.phase == 1 ? RandRangeInt(2600, 3800) :
				mTestBoss.phase == 2 ? RandRangeInt(2000, 3200) : RandRangeInt(1200, 2200);
		}
		return;
	}
	mTestBoss.actionRemainingMs = mTestBoss.actionRemainingMs > kMs ? mTestBoss.actionRemainingMs - kMs : 0;
	if (mTestBossCooldownMs > kMs)
	{
		mTestBossCooldownMs -= kMs;
		return;
	}
	mTestBossCooldownMs = 0;
	++mTestBoss.actionSeq;
	const int phase = mTestBoss.phase;
	const auto prefix = BossActionRules::Phase(phase);
	const auto rates = BossActionRules::Load(1);
	const bool rv = BossActionRules::AllowRv(phase) && mTestBossElapsedMs >= mTestBossNextRv &&
		(mTestBossLastAction != 5 || !ActiveGameConfig::Flag("boss_zomboss.actions.preventConsecutiveRvThrow", true));
	const bool bungee = ActiveGameConfig::Flag(prefix + "allowBungee", true) && mTestBossElapsedMs >= mTestBossNextBungee &&
		(mTestBossLastAction != 4 || !ActiveGameConfig::Flag("boss_zomboss.actions.preventConsecutiveBungee", true));
	const double spawnEnd = phase == 1 ? 40 : phase == 2 ? 28 : 24;
	const double bendEnd = phase == 1 ? 75 : phase == 2 ? 56 : 54;
	const double stompEnd = phase == 1 ? 100 : phase == 2 ? 70 : 68;
	const double bungeeEnd = stompEnd + (bungee ? 12 * rates.bungeeWeight : 0);
	const double total = bungeeEnd + (rv ? (phase == 1 ? 10 : phase == 2 ? 18 : 20) * rates.rvWeight : 0);
	const double roll = Rand(1000000) * total / 1000000.0;
	int aNext = roll < spawnEnd ? 2 : roll < bendEnd ? 1 : roll < stompEnd ? 3 : roll < bungeeEnd ? 4 : 5;
	const auto bendMs = BossDelayMs(prefix + "minBendCooldownSec", phase == 1 ? 26 : phase == 2 ? 20 : 15);
	if (aNext == 1 && mTestBossRisenAt && (mTestBossElapsedMs < mTestBossRisenAt || mTestBossElapsedMs - mTestBossRisenAt < bendMs))
		aNext = 2;
	mTestBossLastAction = aNext;
	mTestBoss.action = aNext;
	switch (aNext)
	{
	case 1:
	{
		const auto ballMs = BossDelayMs(prefix + "minIceFireBallCooldownSec", mTestBoss.phase == 1 ? 55 : mTestBoss.phase == 2 ? 38 : 26);
		const bool ball = mTestBossElapsedMs >= BossDelayMs("boss_zomboss.actions.initialIceFireBallDelaySec", 45) &&
			(!mTestBossBallEnd || mTestBossElapsedMs - mTestBossBallEnd >= ballMs);
		mTestBossThreshold = BossActionRules::Threshold(1, rates.interrupt, mTestBossInterruptCount);
		mTestBossBend = mTestBoss.actionSeq;
		mTestBossHeadDownDamage = 0;
		mTestBoss.actionRow = Rand(5);
		mTestBoss.actionCol = ball ? 0 : 1;
		mTestBoss.actionIsFire = ball && (mTestBossLastBall && ActiveGameConfig::Flag(
			"boss_zomboss.actions.preventConsecutiveSameBall", true) ? !mTestBossLastFire : Rand(2) == 0);
		mTestBoss.actionRemainingMs = ball ? 12000 : static_cast<uint64_t>(BossActionRules::BendOnlyDurationMs());
		break;
	}
	case 2:
		mTestBoss.actionRow = Rand(5);
		mTestBoss.actionCol = 0;
		mTestBoss.actionIsFire = false;
		mTestBoss.actionRemainingMs = 2200;
		break;
	case 3:
		mTestBoss.actionRow = Rand(4);
		mTestBoss.actionCol = 5;
		mTestBoss.actionIsFire = false;
		mTestBoss.actionRemainingMs = 2600;
		break;
	case 4:
		mTestBoss.actionRow = BossActionRules::BungeeCount(phase, rates.countDelta);
		mTestBoss.actionCol = BossActionRules::BungeeMinCol(phase);
		mTestBoss.actionCol += Rand(1 + std::clamp(9 - mTestBoss.actionRow - mTestBoss.actionCol, 0, 2));
		mTestBoss.actionIsFire = ActiveGameConfig::Flag(prefix + "bungeeAllowHeavy", phase != 1);
		mTestBoss.actionRemainingMs = 5500;
		break;
	case 5:
		mTestBoss.actionRow = Rand(4);
		mTestBoss.actionCol = RandRangeInt(BossActionRules::RvMinCol(), std::max(2, BossActionRules::RvMinCol()));
		mTestBoss.actionIsFire = false;
		mTestBoss.actionRemainingMs = 3200;
		break;
	default:
		break;
	}
}

void Board::InitTestRunMode()
{
	EgyptSandstormSystem::Reset(*this);
	mTestRoom = {};
	mTestFinishRemainingMs = 0;
	mTestScorePrep = false;
	mTestScorePrepReady = false;
	mTestEnemyHexVoteOpen = false;
	mTestEnemyHexLocalVote = -1;
	mTestEnemyHexConfirmUntil = 0;
	if (!mApp->mAugmentTestActive)
		return;
	const auto& setup = mApp->mAugmentTest;
	mTestRoom.phase = 'P';
	mTestRoom.self = 1;
	mTestRoom.host = 1;
	mTestRoom.capacity = std::clamp(setup.simPlayerCount, 1, 4);
	mTestRoom.difficulty = std::clamp(setup.raceDifficulty, 0, 3);
	mTestRoom.hasStage = true;
	mTestRoom.stage.map = static_cast<RelayClient::StageMap>(AugmentTestSetup::BaseTerrainMap(setup.map));
	mStageSunDropCount = 0;
	const bool aScoreMode = setup.runMode == AugmentTestRunMode::Score;
	mTestRoom.stage.index = aScoreMode
		? std::clamp(setup.scoreStageIndex, 1, ScoreModeRules::kStageCount)
		: std::clamp(setup.raceStageIndex, 1, 7);
	constexpr int kRaceTotals[4] = { 3, 4, 5, 6 };
	mTestRoom.stage.total = aScoreMode
		? ScoreModeRules::kStageCount
		: kRaceTotals[std::clamp(mTestRoom.difficulty, 0, 3)];
	mTestRoom.stage.progress = mTestRoom.stage.total > 1
		? std::clamp(static_cast<float>(mTestRoom.stage.index - 1) / static_cast<float>(mTestRoom.stage.total - 1), 0.0f, 1.0f)
		: 0.0f;
	mTestRoom.stage.mapTheme = MapThemeManager::ToUint8(ResolveSandboxMapTheme(*this));
	mTestRoom.gameMode = aScoreMode
		? RelayClient::GameMode::Score : RelayClient::GameMode::Race;
	mTestRoom.hasStageSun = setup.runMode == AugmentTestRunMode::Score;
	mTestRoom.stageSunBalance = mSunMoney;
	mTestRoom.endlessSeed = 9467ULL + static_cast<uint64_t>(mTestRoom.stage.index);
	mTestRoom.endlessRemainingMs = 150000;
	mTestRoom.rushTotalMultBp = 100;
	mTestRoom.prepTotalCount = mTestRoom.capacity;
	for (int s = 1; s <= mTestRoom.capacity; ++s)
	{
		RelayClient::RoomMember m;
		m.seat = s;
		m.id = static_cast<uint64_t>(s);
		m.online = true;
		m.name = std::string(mApp->GetString("RELAY_ROOM_DEFAULT_PLAYER", "Player")) + " " + std::to_string(s);
		mTestRoom.members.push_back(std::move(m));
	}
	if (setup.runMode == AugmentTestRunMode::Score)
		OnScorePrepEnded();
}

void Board::ClearAllTestZombies()
{
	if (!mApp->mAugmentTestActive)
		return;
	EgyptSandstormSystem::Reset(*this);
	for (Zombie* z : mZombies)
	{
		if (z && !z->mDead && z->mZombieType != ZOMBIE_BOSS)
			z->DieNoLoot();
	}
}

static void ResetAndRespawnTestEgyptGravestones(Board& board)
{
	for (GridItem* aItem : board.mGridItems)
	{
		if (!aItem || aItem->mDead || !aItem->IsDestructibleGraveStone())
			continue;
		Plant* aBuster = board.GetTopPlantAt(aItem->mGridX, aItem->mGridY, PlantPriority::TOPPLANT_ONLY_NORMAL_POSITION);
		if (aBuster && !aBuster->mDead && aBuster->mSeedType == SeedType::SEED_GRAVEBUSTER)
			aBuster->Die();
		aItem->GridItemDie();
	}
	EgyptSandstormSystem::Reset(board);
	EgyptGravestoneSystem::Reset(board);
	EgyptGravestoneSystem::SpawnInitial(board);
}

void Board::EnterTestScorePrep()
{
	if (!mApp->mAugmentTestActive)
		return;
	EgyptSandstormSystem::Reset(*this);
	const int targetStage = std::clamp(mApp->mAugmentTest.scoreStageIndex, 1, ScoreModeRules::kStageCount);
	const bool switchedToScore = mTestRoom.gameMode != RelayClient::GameMode::Score;
	const bool stageChanged = mTestRoom.stage.index != targetStage;
	mApp->mAugmentTest.runMode = AugmentTestRunMode::Score;
	mApp->mAugmentTest.autoWaves = true;
	if (switchedToScore || stageChanged)
	{
		mScoreWeatherPending = false;
		InitTestRunMode();
		ResetAndRespawnTestEgyptGravestones(*this);
	}
	if (!IsRelayScoreEndless() && (switchedToScore || stageChanged ||
		mCustomWaveSpawns.empty() || mNumWaves <= 1 ||
		mZombiesInWave[0][0] == ZOMBIE_INVALID || mCurrentWave >= mNumWaves))
	{
		InitZombieWaves();
		mCurrentWave = 0;
		mHugeWaveCountDown = 0;
		mZombieCountDown = 250;
		mZombieCountDownStart = 250;
	}
	mTestScorePrep = true;
	mTestScorePrepReady = false;
	mTestRoom.phase = 'R';
	mTestRoom.prepSelfReady = false;
	mTestRoom.prepReadyCount = 0;
	mTestRoom.prepTotalCount = std::clamp(mApp->mAugmentTest.simPlayerCount, 1, 4);
	ResetCooldownsForScorePrep();
}

void Board::ExitTestScorePrep()
{
	if (!mApp->mAugmentTestActive)
		return;
	EgyptSandstormSystem::Reset(*this);
	const int targetStage = std::clamp(mApp->mAugmentTest.scoreStageIndex, 1, ScoreModeRules::kStageCount);
	const bool switchedToScore = mTestRoom.gameMode != RelayClient::GameMode::Score;
	const bool stageChanged = mTestRoom.stage.index != targetStage;
	mApp->mAugmentTest.runMode = AugmentTestRunMode::Score;
	mApp->mAugmentTest.autoWaves = true;
	if (switchedToScore || stageChanged)
	{
		InitTestRunMode();
		ResetAndRespawnTestEgyptGravestones(*this);
	}
	if (!IsRelayScoreEndless() && (switchedToScore || stageChanged ||
		mCustomWaveSpawns.empty() || mNumWaves <= 1 ||
		mZombiesInWave[0][0] == ZOMBIE_INVALID || mCurrentWave >= mNumWaves))
	{
		InitZombieWaves();
		mCurrentWave = 0;
		mHugeWaveCountDown = 0;
		mZombieCountDown = 250;
		mZombieCountDownStart = 250;
	}
	mTestScorePrep = false;
	mTestScorePrepReady = false;
	mTestRoom.phase = 'P';
	mTestRoom.prepSelfReady = true;
	mTestRoom.prepReadyCount = mTestRoom.prepTotalCount;
	OnScorePrepEnded();
}

void Board::UnlockTestScoreRush()
{
	if (!mApp->mAugmentTestActive || IsRelayScoreEndless())
		return;
	if (mCurrentWave <= 0)
		mCurrentWave = 1;
	if (mCurrentWave >= mNumWaves)
		mNumWaves = mCurrentWave + 1;
	mScoreRushUnlocked = true;
	mScoreRushWindowMs = ScoreModeRules::RushWindowMs();
}

void Board::AddTestScoreRushLayer(int theMultBp)
{
	if (!mApp->mAugmentTestActive)
		return;
	mTestRoom.rushCapsules.push_back({std::clamp(theMultBp, 125, 250), static_cast<uint64_t>(ScoreModeRules::RushDurationMs())});
	int64_t total = 100;
	for (const auto& cap : mTestRoom.rushCapsules)
		total += (cap.multBp - 100);
	mTestRoom.rushTotalMultBp = total;
}

void Board::TriggerTestScoreStageClear()
{
	if (!mApp->mAugmentTestActive)
		return;
	mApp->mAugmentTest.runMode = AugmentTestRunMode::Score;
	if (mTestRoom.gameMode != RelayClient::GameMode::Score)
		InitTestRunMode();
	ClearAllTestZombies();
	AutoCollectAllScoreModeDrops();
	mTestScorePrep = false;
	mScoreTransitionRecycleSun = ComputeScoreModeRecycleSun();
	const auto& perks = mApp->GetRelayPerks();
	const int reserveSun = perks.ReserveOpeningSun() + perks.ReserveFlagSun();
	mScoreTransitionLedger = ScoreModeRules::ComputeTransitionLedger(
		mSunMoney,
		perks.HasScoreSunCompound(),
		mScoreTransitionRecycleSun,
		mApp->mAugmentTest.SupplyShortagePenalty(),
		reserveSun);
	mTestRoom.transitionLedger = mScoreTransitionLedger;
	mTestRoom.hasTransitionLedger = true;
	const int stageIdx = std::clamp(mApp->mAugmentTest.scoreStageIndex, 1, ScoreModeRules::kStageCount);
	mTestRoom.stage.index = stageIdx;
	mTestRoom.teamPublicScore += ScoreModeRules::StageClearBonus(stageIdx);
	mTestRoom.normalizedRankScore = mTestRoom.teamPublicScore +
		mTestRoom.rawTeamTotalScore / std::max(1, mApp->mAugmentTest.simPlayerCount);
	mTestRoom.finish = RelayClient::FinishKind::StageClear;
	mTestFinishRemainingMs = static_cast<uint64_t>(ScoreModeRules::StageClearTransitionMs());
}

void Board::FastForwardTestScoreP4(uint64_t theMs)
{
	if (!mApp->mAugmentTestActive)
		return;
	mApp->mAugmentTest.runMode = AugmentTestRunMode::Score;
	mApp->mAugmentTest.scoreStageIndex = ScoreModeRules::kStageCount;
	mApp->mAugmentTest.autoWaves = true;
	InitTestRunMode();
	ResetAndRespawnTestEgyptGravestones(*this);
	mTestRoom.endlessRemainingMs = theMs;
}

void Board::TriggerTestRaceStageClear()
{
	if (!mApp->mAugmentTestActive)
		return;
	mBeforeTestResult = std::make_unique<RelayClient::RoomInfo>(mTestRoom);
	mTestRoom.gameMode = RelayClient::GameMode::Race;
	mTestRoom.hasStage = true;
	mTestRoom.stage.index = mApp->mAugmentTest.raceStageIndex;
	mTestRoom.stage.total = 7;
	mTestRoom.finish = RelayClient::FinishKind::StageClear;
	mTestFinishRemainingMs = 5000;
	mApp->mResultClock.stageMs = uint64_t(mMainCounter) * 10;
}

void Board::TriggerTestEnemyHexVote()
{
	if (!mApp->mAugmentTestActive)
		return;
	mTestEnemyHexVoteOpen = true;
	mTestEnemyHexLocalVote = -1;
	mTestEnemyHexConfirmUntil = 0;
	auto& vote = mTestRoom.enemyHexVote;
	vote = {};
	vote.tier = std::clamp(mApp->mAugmentTest.raceDifficulty >= 2 ? 2 : 1, 1, 3);
	vote.ready = true;
	std::vector<int> activeIndices;
	for (size_t i = 0; i < EnemyHexDefinitions.size(); ++i)
		if (!EnemyHexDefinitions[i].retired)
			activeIndices.push_back(static_cast<int>(i));
	const int firstPick = Rand(static_cast<int>(activeIndices.size()));
	int secondPick = Rand(static_cast<int>(activeIndices.size()));
	if (secondPick == firstPick)
		secondPick = (firstPick + 1) % static_cast<int>(activeIndices.size());
	vote.candidates = {activeIndices[static_cast<size_t>(firstPick)], activeIndices[static_cast<size_t>(secondPick)]};
	vote.endsAt = SDL_GetTicks() + 15000;
}

void Board::CloseTestResult()
{
	if (mBeforeTestResult)
	{
		mTestRoom = std::move(*mBeforeTestResult);
		mBeforeTestResult.reset();
	}
	mTestRoom.finish = RelayClient::FinishKind::None;
	mTestFinishRemainingMs = 0;
}

void Board::TriggerTestFinish(bool theScoreMode, bool theVictory)
{
	if (!mApp->mAugmentTestActive)
		return;
	mBeforeTestResult = std::make_unique<RelayClient::RoomInfo>(mTestRoom);
	mTestRoom.hasStage = true;
	const int aDiff = std::clamp(mApp->mAugmentTest.raceDifficulty, 0, 3);
	constexpr int kRaceTotals[4] = { 3, 4, 5, 6 };
	const int aRaceTotal = kRaceTotals[aDiff];
	mTestRoom.stage.index = theScoreMode ? (theVictory ? 4 : mApp->mAugmentTest.scoreStageIndex) :
		std::clamp(mApp->mAugmentTest.raceStageIndex, 1, 7);
	mTestRoom.stage.total = theScoreMode ? ScoreModeRules::kStageCount : aRaceTotal;
	mTestRoom.difficulty = aDiff;
	mApp->mResultClock.stageMs = uint64_t(mMainCounter) * 10;
	const int n = std::clamp(mApp->mAugmentTest.simPlayerCount, 1, 4);
	const int mowers = std::clamp(mApp->mAugmentTest.simMowersLeft, 0, 7);
	mTestRoom.usedMowerRows = (1u << (7-mowers)) - 1;
	mTestRoom.gameMode = theScoreMode ? RelayClient::GameMode::Score : RelayClient::GameMode::Race;
	mTestRoom.finish = theVictory ? RelayClient::FinishKind::Victory : RelayClient::FinishKind::Defeat;
	mTestFinishRemainingMs = 10000;
	mTestRoom.resultRows.clear();

	uint64_t aLocalBossDamage = 0;
	uint64_t aRaceTargetTotal = 0;
	const bool aIsBossTest = IsBossTestStage();
	if (!theScoreMode)
	{
		if (aIsBossTest)
		{
			if (const auto it = gTestBossEffectiveDamage.find(this); it != gTestBossEffectiveDamage.end())
				aLocalBossDamage = it->second;
		}
		else
		{
			const uint64_t aBossTotalHp = ComputeTestRaceBossMaxHp(aDiff, n);
			const bool aInBossStage = mTestRoom.stage.index >= aRaceTotal;
			aRaceTargetTotal = theVictory ? aBossTotalHp : (aInBossStage ? (aBossTotalHp * 60 / 100) : 0);
		}
	}
	static constexpr uint64_t kRaceShareWeights[4] = {4, 3, 2, 1};
	uint64_t aRaceWeightSum = 0;
	for (int i = 0; i < n; ++i)
		aRaceWeightSum += kRaceShareWeights[i];
	uint64_t aRaceAssigned = 0;

	for (int s = 1; s <= n; ++s)
	{
		RelayClient::ResultRow row;
		row.seat = s;
		row.name = std::string(mApp->GetString("RELAY_ROOM_DEFAULT_PLAYER", "Player")) + " " + std::to_string(s);
		if (theScoreMode)
		{
			row.damage = static_cast<uint64_t>(120000 / s + (s == 1 ? mTestRoom.seatScores[0] : 0));
		}
		else if (aIsBossTest)
		{
			row.damage = (s == 1) ? aLocalBossDamage : 0;
		}
		else if (s < n)
		{
			row.damage = (aRaceTargetTotal * kRaceShareWeights[s - 1]) / aRaceWeightSum;
			aRaceAssigned += row.damage;
		}
		else
		{
			row.damage = aRaceTargetTotal - aRaceAssigned;
		}
		row.sun = static_cast<uint64_t>(400 * s);
		row.cards = static_cast<uint64_t>(3 + s);
		mTestRoom.resultRows.push_back(std::move(row));
	}
	if (theScoreMode)
	{
		if (theVictory)
			AutoCollectAllScoreModeDrops();
		int stageSum = 0;
		for (int i = 1; i <= (theVictory ? 4 : mTestRoom.stage.index-1); ++i)
			stageSum += ScoreModeRules::StageClearBonus(i);
		const int mowerBonusPerSlot = ActiveGameConfig::Int("score_mode.mowerBonusPerSlot", 4000, 0, 100000);
		const int mowerPts = theVictory ? mowers * mowerBonusPerSlot : 0;
		mTestRoom.teamPublicScore = stageSum + mowerPts;
		const int64_t endAssetPts = theVictory
			? static_cast<int64_t>(mSunMoney) * ScoreModeRules::RemainingSunScorePerSun()
			: 0;
		for (int i = 1; i < n; ++i)
			mTestRoom.seatScores[i] = 15000;
		mTestRoom.seatScores[0] += endAssetPts;
		const int64_t seats = mTestRoom.seatScores[0] + 15000LL * std::max(0, n - 1);
		mTestRoom.rawTeamTotalScore = mTestRoom.teamPublicScore + seats;
		mTestRoom.normalizedRankScore = mTestRoom.teamPublicScore + seats / n;
	}
	else
	{
		mTestRoom.defeatScene.kind = theVictory ? ZOMBIE_INVALID : ZOMBIE_NORMAL;
	}
}

void Board::AdvanceTestBossPhase()
{
	if (!IsBossTestStage() || !mTestBoss.active || mTestBoss.hp == 0 || mTestBoss.phase >= 3)
		return;
	const int prev = mTestBoss.phase;
	mTestBoss.phase = prev + 1;
	mTestBoss.hp = TestBossPhaseStartHp(mTestBoss.maxHp, mTestBoss.phase);
	mTestBossBend = 0;
	if (mTestBoss.action == 1)
		EndTestBossBend(true);
	if (ActiveGameConfig::Flag("boss_zomboss.backgroundSpawner.surge.triggerOnPhaseChange", true))
		++mTestBoss.bgSurgeSeq;
}

void Board::TriggerTestBossAction(int theAction, bool theIsFire)
{
	if (!IsBossTestStage() || !mTestBoss.active || mTestBoss.hp == 0 || mTestBoss.action == 6)
		return;
	++mTestBoss.actionSeq;
	mTestBoss.action = theAction;
	mTestBossLastAction = theAction;
	mTestBossCooldownMs = 0;
	switch (theAction)
	{
	case 1:
		mTestBossThreshold = BossActionRules::Threshold(1, BossActionRules::Load(1).interrupt, mTestBossInterruptCount);
		mTestBossBend = mTestBoss.actionSeq;
		mTestBossHeadDownDamage = 0;
		mTestBoss.actionRow = Rand(5);
		mTestBoss.actionCol = 0;
		mTestBoss.actionIsFire = theIsFire;
		mTestBoss.actionRemainingMs = 12000;
		break;
	case 4:
		mTestBoss.actionRow = 3;
		mTestBoss.actionCol = 3;
		mTestBoss.actionIsFire = mTestBoss.phase >= 2;
		mTestBoss.actionRemainingMs = 5500;
		break;
	case 5:
		mTestBoss.actionRow = Rand(4);
		mTestBoss.actionCol = 2;
		mTestBoss.actionIsFire = false;
		mTestBoss.actionRemainingMs = 3200;
		break;
	default:
		mTestBoss.actionRow = Rand(5);
		mTestBoss.actionCol = 0;
		mTestBoss.actionIsFire = false;
		mTestBoss.actionRemainingMs = 2200;
		break;
	}
}

void Board::TriggerTestBossVictory()
{
	if (!IsBossTestStage() || !mTestBoss.active)
		return;
	mTestBoss.hp = 0;
	mTestBoss.action = 6;
	++mTestBoss.actionSeq;
	mTestBoss.actionRemainingMs = 0;
	mTestBoss.hijackRemainingMs = 0;
	mTestBoss.hijackMutator.clear();
	mBossDeathComplete = true;
	ClearAllTestZombies();
	TriggerTestFinish(false, true);
}

void Board::ReportBossDamageLocal(uint32_t theAmount, uint64_t theBend, int theRepeater, SeedType theSource)
{
	if (!IsBossTestStage())
	{
		if (mApp->mRelay)
			mApp->mRelay->ReportBossDamage(theAmount, theBend, theRepeater, theSource, mApp->mCoopOperator);
		return;
	}
	if (!mTestBoss.active || mTestBoss.hp == 0 || mTestBoss.action == 6 || theAmount == 0)
		return;
	if (!theBend || theBend != mTestBossBend)
		return;
	const int aCapPct = ActiveGameConfig::Int("boss_zomboss.maxDamagePercentPerBend", 20, 1, 100);
	const uint32_t aCap = static_cast<uint32_t>(std::max<uint64_t>(1, static_cast<uint64_t>(mTestBoss.maxHp) * aCapPct / 100));
	const auto floorHp = mTestBoss.phase >= 3 ? 0u : TestBossPhaseStartHp(mTestBoss.maxHp, mTestBoss.phase + 1);
	const auto effective = std::min({theAmount, aCap - std::min(aCap, mTestBossHeadDownDamage),
		mTestBoss.hp - std::min(mTestBoss.hp, floorHp)});
	mTestBossHeadDownDamage += effective;
	mTestBoss.hp -= effective;
	if (effective > 0)
		gTestBossEffectiveDamage[this] += effective;
	auto triggerHijack = [&]() {
		if (!ActiveGameConfig::Flag("boss_zomboss.mutatorHijack.enabled", true))
			return;
		const auto aPool = ActiveGameConfig::BossMutatorHijackPool();
		mTestBoss.hijackMutator = aPool[Rand(static_cast<int>(aPool.size()))];
		mTestBoss.hijackRemainingMs = static_cast<uint64_t>(std::lround(
			ActiveGameConfig::Number("boss_zomboss.mutatorHijack.durationSec", 20.0, 1.0, 120.0) * 1000.0));
		if (mTestBoss.hijackMutator == "lightning_night")
			mTestLightningCountdown = RandRangeInt(800, 1200);
	};
	const int aPrevPhase = mTestBoss.phase;
	if (mTestBoss.phase == 1 && mTestBoss.hp <= floorHp)
	{
		mTestBoss.phase1Waves = mTestBoss.bgWaveSeq;
		mTestBoss.phase = 2;
		triggerHijack();
	}
	else if (mTestBoss.phase == 2 && mTestBoss.hp <= floorHp)
	{
		mTestBoss.phase2Waves = mTestBoss.bgWaveSeq;
		mTestBoss.phase2Surges = mTestBoss.bgSurgeSeq;
		mTestBoss.phase = 3;
		triggerHijack();
	}
	if (mTestBoss.phase != aPrevPhase && !BossActionRules::AllowRv(aPrevPhase) && BossActionRules::AllowRv(mTestBoss.phase))
	{
		const auto grace = BossDelayMs("boss_zomboss.actions.rvTransitionGraceSec", 18);
		mTestBossNextRv = std::max(mTestBossNextRv, mTestBossElapsedMs + std::min(grace, UINT64_MAX - mTestBossElapsedMs));
	}
	if (mTestBoss.phase != aPrevPhase || mTestBossHeadDownDamage >= aCap)
	{
		mTestBossBend = 0;
		if (mTestBoss.action == 1)
			EndTestBossBend(mTestBoss.phase != aPrevPhase);
	}
	if (mTestBoss.hp == 0)
	{
		if (theSource != SEED_NONE)
			mApp->RecordPlantStat(theSource, PlantStarStat::ZombiesKilled, 1);
		if (theRepeater != -1)
			RecordRepeaterProjectileKill(theRepeater);
		mTestBoss.action = 6;
		++mTestBoss.actionSeq;
		mTestBoss.actionRemainingMs = 0;
		mTestBoss.hijackRemainingMs = 0;
		mTestBoss.hijackMutator.clear();
	}
	else if (mTestBoss.phase > aPrevPhase &&
		ActiveGameConfig::Flag("boss_zomboss.backgroundSpawner.enabled", true) &&
		ActiveGameConfig::Flag("boss_zomboss.backgroundSpawner.surge.enabled", true))
	{
		if (ActiveGameConfig::Flag("boss_zomboss.backgroundSpawner.surge.triggerOnPhaseChange", true))
			++mTestBoss.bgSurgeSeq;
		mTestBossSurgeCooldownMs = BossSurgeIntervalMs(mTestBoss.phase);
	}
}

void Board::ReportBossInterruptLocal(uint64_t theActionSeq, int rawMilli)
{
	if (!IsBossTestStage())
	{
		if (mApp->mRelay)
			mApp->mRelay->ReportBossInterrupt(theActionSeq, rawMilli);
		return;
	}
	if (!rawMilli && theActionSeq == mTestBossLastBall && !mTestBossCountered)
	{
		mTestBossCountered = true;
		mTestBossBallEnd = mTestBossElapsedMs;
		return;
	}
	if ((mTestBoss.phase < 3 || BossActionRules::AllowElementInterruptInPhase3()) &&
		mTestBoss.action == 1 && mTestBoss.actionSeq == theActionSeq && mTestBoss.hp > 0 &&
		mTestBoss.actionCol == 0 && mTestBoss.actionRemainingMs > 3500 &&
		rawMilli > 0 && rawMilli / 1000.0 * BossActionRules::InterruptBuildupMultiplier() >= mTestBossThreshold)
	{
		++mTestBossInterruptCount;
		// Cancel only the ball; keep the head down and extend the remaining window.
		// Switching off column 0 stops the warning box and prevents a spit.
		mTestBossBallEnd = mTestBossElapsedMs;
		mTestBoss.actionCol = BossActionRules::kBendBallCancelledCol;
		const auto aFloor = static_cast<uint64_t>(BossActionRules::MinBendRemainingMs());
		if (mTestBoss.actionRemainingMs < aFloor)
			mTestBoss.actionRemainingMs = aFloor;
	}
}

void Board::TriggerBossElementReactionFlash(ElementType theType)
{
	mBossReactionFlashTicks = 30;
	mBossReactionFlashColor = ZombieStatusMeter::MeterColor(ZombieStatusMeter::ElementKindToMeter(theType));
}

void Board::SpawnBossBackgroundWave(int thePhase, bool theIsSurge)
{
	if (!ActiveGameConfig::Flag("boss_zomboss.backgroundSpawner.enabled", true))
		return;
	const int aPhase = std::clamp(thePhase, 1, 3);
	const char* aDiffKey = "normal";
	double aDefaultDiffMult = 0.95;
	if (mApp->IsRelayRoomMatch() && mApp->mRelay)
	{
		switch (mApp->mRelay->GetRoom().difficulty)
		{
		case 0: aDiffKey = "fast"; aDefaultDiffMult = 0.70; break;
		case 2: aDiffKey = "hard"; aDefaultDiffMult = 1.15; break;
		case 3: aDiffKey = "extreme"; aDefaultDiffMult = 1.50; break;
		default: aDiffKey = "normal"; aDefaultDiffMult = 0.95; break;
		}
	}
	const bool aScaleDiff = ActiveGameConfig::Flag("boss_zomboss.backgroundSpawner.scaleWithDifficultyWaveMultiplier", true);
	const double aDiffMult = aScaleDiff
		? ActiveGameConfig::Number(std::format("waves.difficulty.{}.budgetMultiplier", aDiffKey), aDefaultDiffMult, 0.1, 10.0)
		: 1.0;
	const double aDefaultBase = aPhase == 3 ? 42.0 : aPhase == 2 ? 24.0 : 9.0;
	const double aBaseBudget = ActiveGameConfig::Number(
		std::format("boss_zomboss.backgroundSpawner.phases.{}.baseBudget", aPhase), aDefaultBase, 1.0, 500.0);
	double aBudget = aBaseBudget * aDiffMult;
	if (theIsSurge)
		aBudget *= ActiveGameConfig::Number("boss_zomboss.backgroundSpawner.surge.budgetMultiplier", 1.7, 1.0, 10.0);

	std::array<int, 5> aRowOrder{0, 1, 2, 3, 4};
	int aRowCursor = 5;
	auto nextRow = [&]() {
		if (aRowCursor >= 5)
		{
			for (int i = 4; i > 0; --i)
				std::swap(aRowOrder[i], aRowOrder[Rand(i + 1)]);
			aRowCursor = 0;
		}
		return aRowOrder[aRowCursor++];
	};
	auto spawnUnit = [&](const ZombieSpawn& theSpawn) {
		if (Zombie* aZombie = AddZombieInRow(theSpawn, nextRow(), 0))
			aZombie->mPosX = static_cast<float>(RandRangeInt(760, 815));
	};

	auto zombieCost = [](ZombieType theType) -> double {
		switch (theType)
		{
		case ZOMBIE_REDEYE_GARGANTUAR: return 13.0;
		case ZOMBIE_GARGANTUAR: return 9.0;
		case ZOMBIE_ZAMBONI: return 7.0;
		case ZOMBIE_FOOTBALL:
		case ZOMBIE_JACK_IN_THE_BOX:
		case ZOMBIE_POGO:
		case ZOMBIE_DIGGER:
		case ZOMBIE_LADDER:
		case ZOMBIE_CATAPULT:
		case ZOMBIE_BUNGEE: return 6.0;
		case ZOMBIE_DANCER:
		case ZOMBIE_BALLOON: return 5.0;
		default: return 4.0;
		}
	};

	auto spawnVariantInRange = [&](int theMin, int theMax, double& ioBudget) -> bool {
		struct VariantDef { int kind; int helm; int extra; int shield; double cost; };
		static constexpr VariantDef kDefaults[] = {
			{0, 1, 0, 2, 3.0}, // 1
			{0, 1, 1, 0, 4.0}, // 2
			{0, 1, 0, 1, 4.0}, // 3
			{0, 2, 1, 0, 4.0}, // 4
			{10, 2, 1, 0, 4.0}, // 5
			{0, 2, 0, 2, 5.0}, // 6
			{0, 2, 0, 1, 5.0}, // 7
			{0, 2, 2, 0, 5.0}, // 8
			{10, 2, 2, 0, 5.0}, // 9
			{0, 3, 0, 1, 6.0}, // 10
			{10, 3, 3, 0, 7.0}, // 11
			{0, 2, 2, 2, 7.0}, // 12
			{0, 2, 2, 1, 8.0}, // 13
			{0, 3, 3, 2, 9.0}, // 14
			{0, 3, 3, 1, 10.0}, // 15
		};
		const int aLo = std::clamp(theMin, 1, 15);
		const int aHi = std::clamp(std::max(theMin, theMax), aLo, 15);
		struct Candidate { int kind; int helm; int extra; int shield; double cost; };
		std::vector<Candidate> aAffordable;
		for (int aId = aLo; aId <= aHi; ++aId)
		{
			const auto& aDef = kDefaults[aId - 1];
			const int aKind = ActiveGameConfig::Int(std::format("variants.{}.kind", aId), aDef.kind, 0, 32);
			const int aHelm = ActiveGameConfig::Int(std::format("variants.{}.helm", aId), aDef.helm, 0, 3);
			const int aExtra = ActiveGameConfig::Int(std::format("variants.{}.extraHelm", aId), aDef.extra, 0, 3);
			const int aShield = ActiveGameConfig::Int(std::format("variants.{}.shield", aId), aDef.shield, 0, 2);
			const double aCost = ActiveGameConfig::Number(std::format("variants.{}.cost", aId), aDef.cost, 1.0, 50.0);
			if (aCost <= ioBudget)
				aAffordable.push_back({aKind, aHelm, aExtra, aShield, aCost});
		}
		if (aAffordable.empty())
			return false;
		const auto& aPick = aAffordable[Rand(static_cast<int>(aAffordable.size()))];
		ZombieSpawn aSpawn{};
		aSpawn.kind = (aPick.kind == ZOMBIE_DUCKY_TUBE) ? ZOMBIE_NORMAL : static_cast<ZombieType>(aPick.kind);
		aSpawn.helm = static_cast<HelmType>(aPick.helm);
		aSpawn.extraHelm = static_cast<HelmType>(aPick.extra);
		aSpawn.shield = static_cast<ShieldType>(aPick.shield);
		spawnUnit(aSpawn);
		ioBudget -= aPick.cost;
		return true;
	};

	if (theIsSurge)
	{
		const int aMinGarg = ActiveGameConfig::Int("boss_zomboss.backgroundSpawner.surge.minGargantuars", 1, 0, 20);
		const bool aPreferRedeye = ActiveGameConfig::Flag("boss_zomboss.backgroundSpawner.surge.preferGigaGargantuarInP3", true);
		const ZombieType aGargType = (aPhase >= 3 && aPreferRedeye) ? ZOMBIE_REDEYE_GARGANTUAR : ZOMBIE_GARGANTUAR;
		const double aGargCost = zombieCost(aGargType);
		for (int i = 0; i < aMinGarg; ++i)
		{
			spawnUnit({aGargType});
			aBudget = std::max(0.0, aBudget - aGargCost);
		}
		const int aMinJacks = ActiveGameConfig::Int("boss_zomboss.backgroundSpawner.surge.minJackInTheBox", 2, 0, 20);
		const double aJackCost = zombieCost(ZOMBIE_JACK_IN_THE_BOX);
		for (int i = 0; i < aMinJacks; ++i)
		{
			spawnUnit({ZOMBIE_JACK_IN_THE_BOX});
			aBudget = std::max(0.0, aBudget - aJackCost);
		}
	}

	struct PoolEntry { int type; int varMin; int varMax; int weight; };
	static constexpr std::array<std::array<PoolEntry, 6>, 3> kDefaultPools{{
		{{{0, 0, 0, 30}, {2, 0, 0, 35}, {4, 0, 0, 20}, {21, 0, 0, 5}, {-1, 1, 3, 10}}},
		{{{23, 0, 0, 15}, {15, 0, 0, 15}, {7, 0, 0, 20}, {16, 0, 0, 10}, {22, 0, 0, 15}, {-1, 6, 10, 25}}},
		{{{32, 0, 0, 24}, {23, 0, 0, 20}, {15, 0, 0, 18}, {7, 0, 0, 14}, {-1, 11, 15, 24}}},
	}};
	auto aPool = kDefaultPools[aPhase - 1];
	const auto aPoolKey = std::format("boss_zomboss.backgroundSpawner.phases.{}.pool.", aPhase);
	// Older P2 pools end at index 4 with a variant, not a fixed zombie.
	if (ActiveGameConfig::Int(aPoolKey + "0.weight", -1, 0, 1000) >= 0)
	{
		for (size_t i = 0; i < aPool.size(); ++i)
		{
			const auto aPrefix = aPoolKey + std::to_string(i);
			auto& entry = aPool[i];
			entry.weight = ActiveGameConfig::Int(aPrefix + ".weight", 0, 0, 1000);
			entry.type = ActiveGameConfig::Int(aPrefix + ".type", -1, 0, 32);
			if (entry.weight && entry.type < 0)
			{
				entry.varMin = ActiveGameConfig::Int(aPrefix + ".variantRange.0", 1, 1, 15);
				entry.varMax = ActiveGameConfig::Int(aPrefix + ".variantRange.1", 15, 1, 15);
			}
		}
	}

	for (int aGuard = 0; aGuard < 80 && aBudget >= 4.0; ++aGuard)
	{
		int aTotalWeight = 0;
		for (const auto& anEntry : aPool)
		{
			const double aMinCost = anEntry.type >= 0 ? zombieCost(static_cast<ZombieType>(anEntry.type)) : 4.0;
			if (anEntry.weight > 0 && aMinCost <= aBudget)
				aTotalWeight += anEntry.weight;
		}
		if (aTotalWeight <= 0)
			break;
		int aPick = Rand(aTotalWeight);
		const PoolEntry* aChosen = &aPool[0];
		for (const auto& anEntry : aPool)
		{
			const double aMinCost = anEntry.type >= 0 ? zombieCost(static_cast<ZombieType>(anEntry.type)) : 4.0;
			if (anEntry.weight <= 0 || aMinCost > aBudget)
				continue;
			if (aPick < anEntry.weight)
			{
				aChosen = &anEntry;
				break;
			}
			aPick -= anEntry.weight;
		}
		if (aChosen->type >= 0)
		{
			const ZombieType aType = static_cast<ZombieType>(aChosen->type);
			const double aCost = zombieCost(aType);
			if (aCost > aBudget)
				break;
			spawnUnit({aType});
			aBudget -= aCost;
		}
		else if (!spawnVariantInRange(aChosen->varMin, aChosen->varMax, aBudget))
		{
			continue;
		}
	}
}

void Board::UpdateRelayZomboss()
{
	if (mBossHitstopTicks > 0)
		--mBossHitstopTicks;
	if (mBossRedFlashTicks > 0)
		--mBossRedFlashTicks;
	if (mBossBarFlashTicks > 0)
		--mBossBarFlashTicks;
	if (mBossBarShakeTicks > 0)
		--mBossBarShakeTicks;
	if (mBossReactionFlashTicks > 0)
		--mBossReactionFlashTicks;

	if (IsBossTestStage())
		UpdateTestZomboss();

	const auto& aBoss = ActiveBossInfo();
	if (!aBoss.active)
		return;

	if (mApp->mGameScene == SCENE_PLAYING && !mPaused && aBoss.hp > 0 && aBoss.action != 6 &&
		mApp->mMusic->mCurMusicTune != MusicTune::MUSIC_TUNE_FINAL_BOSS_BRAINIAC_MANIAC)
	{
		mApp->mMusic->MakeSureMusicIsPlaying(MusicTune::MUSIC_TUNE_FINAL_BOSS_BRAINIAC_MANIAC);
	}

	Zombie* aBossZombie = ZombieTryToGet(mBossZombieId);
	if (!aBossZombie || aBossZombie->mDead)
	{
		if (aBoss.hp > 0 && aBoss.action != 6)
		{
			aBossZombie = AddUnboxedZombieInRow(ZombieType::ZOMBIE_BOSS, 0, 0);
			if (aBossZombie)
			{
				mBossZombieId = ZombieGetID(aBossZombie);
				aBossZombie->mBodyMaxHealth = static_cast<int>(aBoss.maxHp);
				aBossZombie->mBodyHealth = std::max(1, static_cast<int>(aBoss.hp));
			}
		}
	}
	else
	{
		aBossZombie->mBodyMaxHealth = static_cast<int>(aBoss.maxHp);
		aBossZombie->mBodyHealth = aBoss.hp == 0 ? 1 : static_cast<int>(aBoss.hp);
	}

	if (!aBoss.hp)
	{
		// Also drain late arrivals that were already in transit when the boss died.
		if (!aBossZombie || aBossZombie->mDead)
			mBossDeathComplete = true;
		if (mBossDeathComplete)
		{
			for (Zombie* zombie : mZombies)
				if (!zombie->IsDeadOrDying() && !zombie->IsVaseDropTarget())
					zombie->DieNoLoot();
			if (IsBossTestStage() && mApp->mAugmentTest.bossVictoryOnKill &&
				mTestRoom.finish == RelayClient::FinishKind::None)
			{
				TriggerTestFinish(false, true);
			}
		}
		mAcidRainUntilStart = mAcidRainTicksLeft = 0;
		return;
	}

	if (mBossLastHp == 0)
		mBossLastHp = aBoss.maxHp;
	if (aBoss.hp < mBossLastHp && aBoss.maxHp > 0)
	{
		const uint32_t aDrop = mBossLastHp - aBoss.hp;
		const uint32_t aBurstThreshold = std::max<uint32_t>(300, aBoss.maxHp / 80);
		if (aDrop >= aBurstThreshold)
		{
			mBossBarFlashFromBp = static_cast<int>(std::lround(10000.0 * mBossLastHp / aBoss.maxHp));
			mBossBarFlashToBp = static_cast<int>(std::lround(10000.0 * aBoss.hp / aBoss.maxHp));
			mBossBarFlashTicks = 20;
			mBossBarShakeTicks = 12;
		}
	}
	mBossLastHp = aBoss.hp;

	if (aBoss.phase > mBossLastPhase)
	{
		mBossLastPhase = aBoss.phase;
		mBossHitstopTicks = 50;
		mBossRedFlashTicks = 50;
		ShakeBoard(4, -5);
		mApp->PlaySample(SOUND_SIREN);
	}

	const std::string aHijack = aBoss.hijackRemainingMs > 0 ? aBoss.hijackMutator : std::string();
	mBossHijackLastMutator = aHijack;
	if (aHijack == "lightning_night" && !IsBossTestStage() && !IsRelayScorePrep())
	{
		const auto& aRoom = mApp->mRelay->GetRoom();
		if (mRelayLightningSeq != aRoom.stage.lightningSeq)
		{
			mRelayLightningSeq = aRoom.stage.lightningSeq;
			mRelayLightningFlashTicks = std::max(1, aRoom.stage.lightningFlashMs / 10) + 150;
		}
	}

	// Spread missed waves over time instead of spawning the entire backlog in one frame.
	if (mBossWaveDelay > 0 && --mBossWaveDelay > 0)
		return;
	if (aBoss.bgWaveSeq > mBossLastBgWaveSeq && aBoss.action != 6)
	{
		mBossWaveDelay = 50;
		const auto seq = ++mBossLastBgWaveSeq;
		const int phase = seq <= aBoss.phase1Waves ? 1 : seq <= aBoss.phase2Waves ? 2 : aBoss.phase;
		SpawnBossBackgroundWave(phase, false);
	}
	else if (aBoss.bgSurgeSeq > mBossLastBgSurgeSeq && aBoss.action != 6)
	{
		mBossWaveDelay = 50;
		const auto seq = ++mBossLastBgSurgeSeq;
		SpawnBossBackgroundWave(seq <= aBoss.phase2Surges ? 2 : aBoss.phase, true);
		mApp->PlaySample(Sexy::SOUND_HUGE_WAVE);
		DisplayAdviceAgain("[ADVICE_HUGE_WAVE]", MessageStyle::MESSAGE_STYLE_HUGE_WAVE, AdviceType::ADVICE_HUGE_WAVE);
	}
}

void Board::DrawRelayZombossWarnings(Graphics* g)
{
	if (!IsRelayZombossStage())
		return;
	DrawRelayZombossWarnings(g, ActiveBossInfo(), mEffectCounter, this);
}

void Board::DrawRelayZombossWarnings(Graphics* g, const RelayClient::StageInfo::BossInfo& aBoss, uint32_t ticks, Board* board)
{
	if ((aBoss.action != 1 || aBoss.actionCol != 0) && aBoss.action != 3 && aBoss.action != 5)
		return;

	Graphics warnG(*g);
	g = &warnG;

	constexpr int aTileH = 85;
	constexpr int aTileInset = 3;
	const float aTimeSec = static_cast<float>(ticks) / 100.0f;
	const float aRemainSec = static_cast<float>(aBoss.actionRemainingMs) / 1000.0f;
	const bool anUrgent = aRemainSec <= 1.0f;
	const float aPulse = 0.5f + 0.5f * std::sin(aTimeSec * (anUrgent ? 14.0f : 6.0f));

	// When drawn underneath plants (board != nullptr), use [22, 48]; over snapshot (Co-op guest), keep [20, 35].
	const int aBaseAlpha = board
		? (22 + static_cast<int>(std::lround(26.0f * aPulse)))
		: (20 + static_cast<int>(std::lround(15.0f * aPulse)));
	const int anEdgeAlpha = 70 + static_cast<int>(std::lround(25.0f * aPulse));
	const int aBracketAlpha = 185 + static_cast<int>(std::lround(70.0f * aPulse));

	auto aTileRect = [&](int c, int r) -> Rect {
		const int x = board ? board->GridToPixelX(c, r) : LAWN_XMIN + c * LAWN_TILE_WIDTH;
		const int y = board ? board->GridToPixelY(c, r) : LawnEnvironment::GridDrawY(c, r, false, true);
		return Rect(x + aTileInset, y + aTileInset, LAWN_TILE_WIDTH - 2 * aTileInset, aTileH - 2 * aTileInset);
	};

	auto aDrawCountdownBar = [&](int centerX, int bottomY, int innerW, float remainRatio, const Color& fillCol) {
		const int frameW = innerW + 2;
		constexpr int innerH = 3;
		constexpr int frameH = innerH + 2;
		const int frameX = centerX - frameW / 2;
		const int frameY = bottomY - 4 - frameH;
		BattleHud::DrawBeveledRect(g, frameX, frameY, frameW, frameH, 1, BattleHud::COLOR_HUD_FRAME);
		BattleHud::DrawHBarFill(g, frameX + 1, frameY + 1, innerW, innerH, remainRatio, fillCol);
	};

	if (aBoss.action == 1)
	{
		// Iceball / Fireball: full-row rolling warning with right-to-left sweeping light band.
		const int r = aBoss.actionRow;
		if (r < 0 || r >= 5)
			return;
		const Color aMainCol = aBoss.actionIsFire ? BattleHud::COLOR_ELEM_FIRE : BattleHud::COLOR_ELEM_ICE;
		const Color aHiCol = aBoss.actionIsFire ? BattleHud::COLOR_WARN_FIRE_HI : BattleHud::COLOR_WARN_ICE_HI;
		const Color aFillCol(aMainCol.mRed, aMainCol.mGreen, aMainCol.mBlue, aBaseAlpha);
		const Color anEdgeCol(aMainCol.mRed, aMainCol.mGreen, aMainCol.mBlue, anEdgeAlpha);
		const Color aBracketCol = BattleHud::BlendToWhite(aHiCol, anUrgent ? 0.30f : 0.0f, aBracketAlpha);
		const Color aSweepCol(aHiCol.mRed, aHiCol.mGreen, aHiCol.mBlue, 65);

		const Rect aFirstTile = aTileRect(0, r);
		const Rect aLastTile = aTileRect(MAX_GRID_SIZE_X - 1, r);
		const int aRowLeft = aFirstTile.mX;
		const int aRowRight = aLastTile.mX + aLastTile.mWidth;
		constexpr int aSweepW = 14;
		const float aPeriodSec = anUrgent ? 0.45f : 0.90f;
		const float aPhase = std::fmod(aTimeSec / aPeriodSec, 1.0f);
		const int aSweepX = static_cast<int>(std::lround(aRowRight - aPhase * (aRowRight - aRowLeft + aSweepW)));

		for (int c = 0; c < MAX_GRID_SIZE_X; ++c)
		{
			const Rect t = aTileRect(c, r);
			BattleHud::DrawBeveledRect(g, t.mX, t.mY, t.mWidth, t.mHeight, 2, aFillCol);
			BattleHud::DrawBeveledOutline(g, t.mX, t.mY, t.mWidth, t.mHeight, 2, anEdgeCol);

			// Clip sweeping light band cleanly to this tile's roof-sloped height.
			const int sLeft = std::max(t.mX + 1, aSweepX);
			const int sRight = std::min(t.mX + t.mWidth - 1, aSweepX + aSweepW);
			if (sLeft < sRight)
			{
				g->SetColor(aSweepCol);
				g->FillRect(sLeft, t.mY + 1, sRight - sLeft, t.mHeight - 2);
			}

			BattleHud::DrawLCornerBrackets(g, t.mX, t.mY, t.mWidth, t.mHeight, 8, aBracketCol, BattleHud::COLOR_WARN_SHADOW);
		}
	}
	else if (aBoss.action == 3)
	{
		// Stomp: local target tiles with inset beveled glow, L-brackets, shrinking inner frame, and 3px countdown bar.
		const float aRemainRatio = std::clamp(static_cast<float>(aBoss.actionRemainingMs) / 2600.0f, 0.0f, 1.0f);
		const float aProgress = 1.0f - aRemainRatio;
		const Color aMainCol = BattleHud::COLOR_PLANT_HP_LOW; // #EB5757
		const Color aHiCol = BattleHud::COLOR_BOSS_TICK;      // #F2D06B
		const Color aFillCol(aMainCol.mRed, aMainCol.mGreen, aMainCol.mBlue, aBaseAlpha);
		const Color anEdgeCol(aMainCol.mRed, aMainCol.mGreen, aMainCol.mBlue, anEdgeAlpha);
		const Color aBracketCol = BattleHud::BlendToWhite(aHiCol, anUrgent ? 0.30f : 0.0f, aBracketAlpha);
		const Color aShrinkCol(aHiCol.mRed, aHiCol.mGreen, aHiCol.mBlue, 140);

		bool aHasBounds = false;
		int aMinX = 0, aMaxX = 0, aMaxY = 0;
		for (int r = aBoss.actionRow; r < aBoss.actionRow + 2; ++r)
		{
			if (r < 0 || r >= 5)
				continue;
			for (int c = 5; c < 9; ++c)
			{
				const Rect t = aTileRect(c, r);
				if (!aHasBounds)
				{
					aMinX = t.mX;
					aMaxX = t.mX + t.mWidth;
					aMaxY = t.mY + t.mHeight;
					aHasBounds = true;
				}
				else
				{
					aMinX = std::min(aMinX, t.mX);
					aMaxX = std::max(aMaxX, t.mX + t.mWidth);
					aMaxY = std::max(aMaxY, t.mY + t.mHeight);
				}

				BattleHud::DrawBeveledRect(g, t.mX, t.mY, t.mWidth, t.mHeight, 2, aFillCol);
				BattleHud::DrawBeveledOutline(g, t.mX, t.mY, t.mWidth, t.mHeight, 2, anEdgeCol);
				const int aShrink = static_cast<int>(std::lround(std::min(t.mWidth, t.mHeight) * 0.25f * aProgress));
				if (t.mWidth - 2 * aShrink > 6 && t.mHeight - 2 * aShrink > 6)
				{
					BattleHud::DrawBeveledOutline(g, t.mX + aShrink, t.mY + aShrink,
						t.mWidth - 2 * aShrink, t.mHeight - 2 * aShrink, 2, aShrinkCol);
				}
				BattleHud::DrawLCornerBrackets(g, t.mX, t.mY, t.mWidth, t.mHeight, 8, aBracketCol, BattleHud::COLOR_WARN_SHADOW);
			}
		}
		if (aHasBounds)
		{
			aDrawCountdownBar((aMinX + aMaxX) / 2, aMaxY, 40, aRemainRatio, aHiCol);
		}
	}
	else if (aBoss.action == 5)
	{
		// RV drop: unified outer bounding box with faint internal grid dividers, large L-brackets, shrinking frame, and 64px countdown bar.
		const float aRemainRatio = std::clamp(static_cast<float>(aBoss.actionRemainingMs) / 3200.0f, 0.0f, 1.0f);
		const float aProgress = 1.0f - aRemainRatio;
		const Color aMainCol = BattleHud::COLOR_BOSS_P3;  // #FF3B5C
		const Color aHiCol = BattleHud::COLOR_BOSS_TICK;  // #F2D06B
		const Color aFillCol(aMainCol.mRed, aMainCol.mGreen, aMainCol.mBlue, aBaseAlpha);
		const Color anEdgeCol(aMainCol.mRed, aMainCol.mGreen, aMainCol.mBlue, anEdgeAlpha);
		const Color aGridCol(aMainCol.mRed, aMainCol.mGreen, aMainCol.mBlue, 35);
		const Color aBracketCol = BattleHud::BlendToWhite(aHiCol, anUrgent ? 0.30f : 0.0f, aBracketAlpha);
		const Color aShrinkCol(aHiCol.mRed, aHiCol.mGreen, aHiCol.mBlue, 140);

		bool aHasBounds = false;
		int aMinX = 0, aMinY = 0, aMaxX = 0, aMaxY = 0;
		const int rvCol = std::clamp(aBoss.actionCol, BossActionRules::RvMinCol(), MAX_GRID_SIZE_X - 3);
		const int aColEnd = rvCol + 3;
		const int aRowEnd = std::min(5, aBoss.actionRow + 2);
		for (int r = std::max(0, aBoss.actionRow); r < aRowEnd; ++r)
		{
			for (int c = rvCol; c < aColEnd; ++c)
			{
				const Rect t = aTileRect(c, r);
				if (!aHasBounds)
				{
					aMinX = t.mX;
					aMinY = t.mY;
					aMaxX = t.mX + t.mWidth;
					aMaxY = t.mY + t.mHeight;
					aHasBounds = true;
				}
				else
				{
					aMinX = std::min(aMinX, t.mX);
					aMinY = std::min(aMinY, t.mY);
					aMaxX = std::max(aMaxX, t.mX + t.mWidth);
					aMaxY = std::max(aMaxY, t.mY + t.mHeight);
				}
			}
		}
		if (!aHasBounds)
			return;

		const int aBoxW = aMaxX - aMinX;
		const int aBoxH = aMaxY - aMinY;
		BattleHud::DrawBeveledRect(g, aMinX, aMinY, aBoxW, aBoxH, 2, aFillCol);
		BattleHud::DrawBeveledOutline(g, aMinX, aMinY, aBoxW, aBoxH, 2, anEdgeCol);

		// Faint internal grid dividers (alpha 35) to keep multi-tile area clean.
		g->SetColor(aGridCol);
		for (int c = rvCol + 1; c < aColEnd; ++c)
		{
			const int aDivX = (board ? board->GridToPixelX(c, std::max(0, aBoss.actionRow)) : LAWN_XMIN + c * LAWN_TILE_WIDTH);
			g->FillRect(aDivX, aMinY + 4, 1, std::max(0, aBoxH - 8));
		}
		for (int r = std::max(0, aBoss.actionRow) + 1; r < aRowEnd; ++r)
		{
			const int aDivY = (board ? board->GridToPixelY(rvCol, r) : LawnEnvironment::GridDrawY(rvCol, r, false, true));
			if (aDivY > aMinY + 4 && aDivY < aMaxY - 4)
				g->FillRect(aMinX + 4, aDivY, std::max(0, aBoxW - 8), 1);
		}

		// Unified inward-shrinking determination frame.
		const int aShrink = static_cast<int>(std::lround(std::min(aBoxW, aBoxH) * 0.25f * aProgress));
		if (aBoxW - 2 * aShrink > 8 && aBoxH - 2 * aShrink > 8)
		{
			BattleHud::DrawBeveledOutline(g, aMinX + aShrink, aMinY + aShrink,
				aBoxW - 2 * aShrink, aBoxH - 2 * aShrink, 2, aShrinkCol);
		}

		// Large 12px L-corner brackets on outer corners + 64px centered countdown bar.
		BattleHud::DrawLCornerBrackets(g, aMinX, aMinY, aBoxW, aBoxH, 12, aBracketCol, BattleHud::COLOR_WARN_SHADOW);
		aDrawCountdownBar(aMinX + aBoxW / 2, aMaxY, 64, aRemainRatio, aHiCol);
	}
}

void Board::DrawRelayZombossUI(Graphics* g)
{
	if (!IsRelayZombossStage())
		return;
	std::array<BattleHud::ElementReadout, 2> aReplicaElems{};
	int aReplicaElemCount = 0;
	if (mApp->mRelay && mApp->mRelay->HasSyncV2SpectatorView())
		aReplicaElemCount = mApp->mRelay->SyncV2SpectatorBossElements(aReplicaElems);
	DrawRelayZombossUI(g, ActiveBossInfo(), this, nullptr, mApp->mRelay ? mApp->mRelay->SpectatorSnapshot() : nullptr,
		std::span<const BattleHud::ElementReadout>(aReplicaElems.data(), static_cast<size_t>(aReplicaElemCount)));
}

void Board::DrawRelayZombossUI(Graphics* g, const RelayClient::StageInfo::BossInfo& aBoss, Board* board, const Point* remoteMouse,
	const RelaySpectatorView::Snapshot* snapshot, std::span<const BattleHud::ElementReadout> replicaBossElements)
{
	Graphics bossG(*g);
	g = &bossG;
	if (board && board->mBossRedFlashTicks > 0)
	{
		const int aAlpha = std::min(160, board->mBossRedFlashTicks * 4);
		const int aViewLeft = g->mClipRect.mWidth > 0 ? static_cast<int>(std::floor(g->mClipRect.mX - g->mTransX)) : 0;
		const int aViewTop = g->mClipRect.mHeight > 0 ? static_cast<int>(std::floor(g->mClipRect.mY - g->mTransY)) : 0;
		const int aViewW = g->mClipRect.mWidth > 0 ? g->mClipRect.mWidth : BOARD_WIDTH;
		const int aViewH = g->mClipRect.mHeight > 0 ? g->mClipRect.mHeight : BOARD_HEIGHT;
		g->SetColor(Color(220, 20, 20, aAlpha));
		g->FillRect(aViewLeft, aViewTop, aViewW, 16);
		g->FillRect(aViewLeft, aViewTop + aViewH - 16, aViewW, 16);
		g->FillRect(aViewLeft, aViewTop + 16, 16, std::max(0, aViewH - 32));
		g->FillRect(aViewLeft + aViewW - 16, aViewTop + 16, 16, std::max(0, aViewH - 32));
	}

	// Right-side 3-phase vertical HP bar (Plan A: 12px inner + 2px dark metallic frame = 16px outer).
	const int aJitterX = board && board->mBossBarShakeTicks > 0 ? ((board->mBossBarShakeTicks % 2 == 0) ? 2 : -2) : 0;
	constexpr int aBarInnerW = 12;
	constexpr int aFrameW = aBarInnerW + 4; // 16px
	constexpr int aBarInnerH = 420;
	constexpr int aFrameH = aBarInnerH + 4; // 424px
	const int aFrameX = BOARD_WIDTH - 24 + aJitterX;
	constexpr int aFrameY = 110;
	const int aBarInnerX = aFrameX + 2;
	constexpr int aBarInnerY = aFrameY + 2;

	BattleHud::DrawBeveledRect(g, aFrameX, aFrameY, aFrameW, aFrameH, 2, BattleHud::COLOR_BOSS_FRAME);
	g->SetColor(BattleHud::COLOR_HUD_TROUGH);
	g->FillRect(aBarInnerX - 1, aBarInnerY - 1, aBarInnerW + 2, aBarInnerH + 2);

	const double aHpRatio = (aBoss.maxHp > 0 && aBoss.hp > 0)
		? std::clamp(static_cast<double>(aBoss.hp) / static_cast<double>(aBoss.maxHp), 0.0, 1.0)
		: 0.0;

	if (aHpRatio > 0.0)
	{
		const int aFillH = std::clamp(std::max(1, static_cast<int>(std::lround(aBarInnerH * aHpRatio))), 1, aBarInnerH);
		const int aFillY = aBarInnerY + aBarInnerH - aFillH;
		g->SetColor(BattleHud::BossPhaseColor(aBoss.phase));
		g->FillRect(aBarInnerX, aFillY, aBarInnerW, aFillH);
		// 3D glass-tube highlight (left 2px) and shadow edge (right 1px).
		g->SetColor(Color(255, 255, 255, 65));
		g->FillRect(aBarInnerX, aFillY, 2, aFillH);
		g->SetColor(Color(0, 0, 0, 60));
		g->FillRect(aBarInnerX + aBarInnerW - 1, aFillY, 1, aFillH);
	}

	if (board && board->mBossBarFlashTicks > 0 && board->mBossBarFlashFromBp > board->mBossBarFlashToBp)
	{
		const int aTopH = static_cast<int>(std::lround(aBarInnerH * board->mBossBarFlashFromBp / 10000.0));
		const int aBotH = static_cast<int>(std::lround(aBarInnerH * board->mBossBarFlashToBp / 10000.0));
		g->SetColor(Color(255, 255, 255, std::min(255, board->mBossBarFlashTicks * 15)));
		g->FillRect(aBarInnerX, aBarInnerY + aBarInnerH - aTopH, aBarInnerW, std::max(2, aTopH - aBotH));
	}

	// 3-phase threshold notches & protruding golden tick ears.
	const double aP2 = ActiveGameConfig::Number("boss_zomboss.phaseThresholds.p2", 0.80, 0.05, 0.99);
	const double aP3 = ActiveGameConfig::Number("boss_zomboss.phaseThresholds.p3", 0.25, 0.01, 0.95);
	for (const double aThreshold : {aP2, aP3})
	{
		const int aTickY = aBarInnerY + aBarInnerH - static_cast<int>(std::lround(aBarInnerH * aThreshold));
		g->SetColor(Color(20, 18, 18, 220));
		g->FillRect(aBarInnerX, aTickY - 1, aBarInnerW, 2);
		const int anEarAlpha = aHpRatio >= aThreshold ? 255 : 110;
		g->SetColor(Color(BattleHud::COLOR_BOSS_TICK.mRed, BattleHud::COLOR_BOSS_TICK.mGreen, BattleHud::COLOR_BOSS_TICK.mBlue, anEarAlpha));
		g->FillRect(aFrameX - 2, aTickY - 1, 4, 2);
		g->FillRect(aFrameX + aFrameW - 2, aTickY - 1, 4, 2);
	}

	if (board && board->mBossReactionFlashTicks > 0)
	{
		Color aFlash = board->mBossReactionFlashColor;
		aFlash.mAlpha = std::min(255, board->mBossReactionFlashTicks * 10);
		BattleHud::DrawBeveledOutline(g, aFrameX - 2, aFrameY - 2, aFrameW + 4, aFrameH + 4, 2, aFlash);
		BattleHud::DrawBeveledOutline(g, aFrameX - 1, aFrameY - 1, aFrameW + 2, aFrameH + 2, 2, aFlash);
	}

	// Bottom compact label (4px below the vertical bar, r=2 beveled card).
	Rect aLabelRect{};
	{
		_Font* aFont = FONT_PICO129;
		const int aPhaseNum = std::clamp(aBoss.phase, 1, 3);
		const std::string aPhaseStr = "P" + std::to_string(aPhaseNum);
		const std::string aHpStr = std::to_string(std::max<int64_t>(0, aBoss.hp));
		constexpr int aPadX = 5;
		constexpr int aPadY = 2;
		constexpr int aDotGap = 4;
		constexpr int aDotSize = 2;
		const int aPhaseW = aFont->StringWidth(aPhaseStr);
		const int aHpW = aFont->StringWidth(aHpStr);
		const int aLabelW = aPadX * 2 + aPhaseW + aDotGap * 2 + aDotSize + aHpW;
		const int aLabelH = aFont->GetHeight() + aPadY * 2;
		const int aLabelX = std::clamp(aFrameX + (aFrameW - aLabelW) / 2, 4, BOARD_WIDTH - aLabelW - 4);
		const int aLabelY = aFrameY + aFrameH + 4;
		aLabelRect = Rect(aLabelX, aLabelY, aLabelW, aLabelH);

		BattleHud::DrawBeveledRect(g, aLabelX, aLabelY, aLabelW, aLabelH, 2, BattleHud::COLOR_CARD_BG);
		BattleHud::DrawBeveledOutline(g, aLabelX, aLabelY, aLabelW, aLabelH, 2, BattleHud::COLOR_CARD_BORDER);

		Graphics aLabelG(*g);
		aLabelG.SetFont(aFont);
		const int aBaseline = aLabelY + aPadY + aFont->GetAscent();
		aLabelG.SetColor(BattleHud::COLOR_BOSS_TICK);
		aLabelG.DrawString(aPhaseStr, aLabelX + aPadX, aBaseline);
		aLabelG.SetColor(Color(185, 165, 145, 200));
		aLabelG.FillRect(aLabelX + aPadX + aPhaseW + aDotGap, aLabelY + (aLabelH - aDotSize) / 2, aDotSize, aDotSize);
		aLabelG.SetColor(BattleHud::COLOR_CARD_TEXT);
		aLabelG.DrawString(aHpStr, aLabelX + aPadX + aPhaseW + aDotGap * 2 + aDotSize, aBaseline);
	}

	// Left compact short vertical element slots (Plan A: zero-value hidden, 38% height, bottom-aligned).
	const bool aSpectating = !board || (board->mApp->mRelay && board->mApp->mRelay->SpectatorTarget());
	Zombie* aBossZombie = aSpectating ? nullptr : board->ZombieTryToGet(board->mBossZombieId);
	std::array<BattleHud::ElementReadout, 2> aElems{};
	int aElemCount = 0;
	if (!replicaBossElements.empty())
	{
		aElemCount = static_cast<int>(std::min<size_t>(replicaBossElements.size(), aElems.size()));
		std::copy_n(replicaBossElements.begin(), aElemCount, aElems.begin());
	}
	else if (snapshot)
		aElemCount = RelaySpectatorView::BossElements(*snapshot, aElems.data());
	else if (aBossZombie)
		aElemCount = BattleHud::ReadZombieElements(*aBossZombie, aElems);
	int aLeftMostX = aFrameX;

	if (aElemCount > 0)
	{
		const int anElemInnerH = static_cast<int>(std::lround(aBarInnerH * 0.38));
		constexpr int anElemInnerW = 5;
		constexpr int anElemFrameW = anElemInnerW + 2; // 7px
		const int anElemFrameH = anElemInnerH + 2;
		const int anElemFrameY = aFrameY + aFrameH - anElemFrameH;

		for (int i = 0; i < aElemCount; ++i)
		{
			const int anElemFrameX = aFrameX - 3 - anElemFrameW - i * (anElemFrameW + 2);
			aLeftMostX = std::min(aLeftMostX, anElemFrameX);
			BattleHud::DrawBeveledRect(g, anElemFrameX, anElemFrameY, anElemFrameW, anElemFrameH, 1, BattleHud::COLOR_HUD_FRAME);
			const int anElemInnerX = anElemFrameX + 1;
			const int anElemInnerY = anElemFrameY + 1;
			g->SetColor(BattleHud::COLOR_HUD_TROUGH);
			g->FillRect(anElemInnerX, anElemInnerY, anElemInnerW, anElemInnerH);

			if (aElems[i].ratio > 0.0f)
			{
				const int aFillH = std::clamp(std::max(1, static_cast<int>(std::lround(anElemInnerH * aElems[i].ratio))), 1, anElemInnerH);
				const int aFillY = anElemInnerY + anElemInnerH - aFillH;
				g->SetColor(BattleHud::ElementColor(aElems[i].type));
				g->FillRect(anElemInnerX, aFillY, anElemInnerW, aFillH);
				g->SetColor(Color(255, 255, 255, 75));
				g->FillRect(anElemInnerX, aFillY, 1, aFillH);
			}

			// 35% reaction trigger threshold tick on secondary slot.
			if (i == 1)
			{
				const int aTickY = std::clamp(
					anElemInnerY + anElemInnerH - static_cast<int>(std::lround(anElemInnerH * 0.35)),
					anElemInnerY, anElemInnerY + anElemInnerH - 1);
				g->SetColor(BattleHud::COLOR_BOSS_REACTION_TICK);
				g->FillRect(anElemInnerX, aTickY, anElemInnerW, 1);
			}
		}
	}

	// Hover detection for Zomboss vertical bar or boss body -> Mode A tooltip on the left of the bar.
	const bool aLocalHover = board && board->mWidgetManager->mMouseIn && board->mApp->GetDialogCount() == 0;
	const bool aRemoteHover = !board && remoteMouse != nullptr;
	if (aLocalHover || aRemoteHover)
	{
		const Point aMouse = aLocalHover
			? Point(board->mWidgetManager->mLastMouseX - board->mX, board->mWidgetManager->mLastMouseY - board->mY)
			: *remoteMouse;
		const Rect aBarHitRect(aLeftMostX - 2, aFrameY - 2, aFrameX + aFrameW - aLeftMostX + 4, aFrameH + 4);
		bool aBossHovered = aBarHitRect.Contains(aMouse.mX, aMouse.mY) || aLabelRect.Contains(aMouse.mX, aMouse.mY);
		if (!aBossHovered && aBossZombie && aBossZombie->mVisible && !aBossZombie->IsDeadOrDying())
		{
			aBossHovered = aBossZombie->GetZombieRect().Contains(aMouse.mX, aMouse.mY);
		}
		if (aBossHovered)
		{
			BattleHud::DrawBeveledOutline(g, aFrameX, aFrameY, aFrameW, aFrameH, 2, BattleHud::COLOR_HOVER_HIGHLIGHT);
			BattleHud::HoverTooltipState aTip;
			aTip.active = true;
			aTip.placeLeftOfAnchor = true;
			aTip.leftAnchorX = aLeftMostX;
			aTip.leftAnchorCenterY = std::clamp(aMouse.mY, aFrameY + 24, aFrameY + aFrameH - 24);
			aTip.rows.push_back({
				BattleHud::BossPhaseColor(aBoss.phase),
				std::to_string(std::max<int64_t>(0, aBoss.hp)) + "/" + std::to_string(std::max<int64_t>(0, aBoss.maxHp))
			});
			for (int i = 0; i < aElemCount; ++i)
			{
				aTip.rows.push_back({
					BattleHud::ElementColor(aElems[i].type),
					std::to_string(aElems[i].percent) + "%"
				});
			}
			if (board)
				board->mPendingHudHover = std::move(aTip);
			else
				BattleHud::DrawHoverTooltip(g, aTip, BOARD_WIDTH, BOARD_HEIGHT);
		}
	}
}

bool Board::CanAcidRainHitPlant(Plant* thePlant)
{
	if (!thePlant || !thePlant->IsInPlay() || thePlant->NotOnGround() || thePlant->mPlantHealth <= 0 ||
		IsGoldenFlowerPot(thePlant) || thePlant->IsSquashInvulnerable())
		return false;
	const auto aSeed = thePlant->mSeedType;
	if (aSeed == SEED_POTATOMINE && (thePlant->mState == STATE_NOTREADY || thePlant->mState == STATE_POTATO_RISING))
		return false;
	if (thePlant->mDoSpecialCountdown == 1 && (aSeed == SEED_CHERRYBOMB || aSeed == SEED_JALAPENO ||
		aSeed == SEED_DOOMSHROOM || aSeed == SEED_ICESHROOM))
		return false;

	const int aCol = thePlant->mPlantCol, aRow = thePlant->mRow;
	if (FindUmbrellaPlant(aCol, aRow))
		return false;
	if (aSeed != SEED_PUMPKINSHELL && LivePumpkinAt(aCol, aRow))
		return false;
	if (aSeed == SEED_FLOWERPOT || aSeed == SEED_LILYPAD)
	{
		PlantsOnLawn aTile{};
		GetPlantsOnLawn(aCol, aRow, &aTile);
		if (aTile.mNormalPlant || aTile.mFlyingPlant)
			return false;
	}
	return true;
}

bool Board::CanAcidRainHitZombie(Zombie* theZombie)
{
	if (!theZombie || !theZombie->IsOnBoard() || theZombie->IsDeadOrDying() ||
		theZombie->mZombieType == ZOMBIE_BOSS ||
		theZombie->IsVaseDropTarget() || theZombie->mIsBlindBox ||
		theZombie->mZombiePhase == PHASE_JACK_IN_THE_BOX_POPPING ||
		(mApp->mRelay && mApp->mRelay->IsTransferring(ZombieGetID(theZombie))))
		return false;
	const auto aPhase = theZombie->mZombiePhase;
	if (aPhase == PHASE_DIGGER_TUNNELING || aPhase == PHASE_DIGGER_TUNNELING_PAUSE_WITHOUT_AXE ||
		aPhase == PHASE_SNORKEL_WALKING_IN_POOL)
		return false;
	const Rect aBounds = theZombie->GetZombieRect();
	const int aCenterX = aBounds.mX + aBounds.mWidth / 2;
	const int aCol = PixelToGridX(aCenterX, theZombie->mY);
	return aCol >= 0 && aCenterX < GridToPixelX(MAX_GRID_SIZE_X - 1, theZombie->mRow) + LAWN_TILE_WIDTH &&
		!FindUmbrellaPlant(aCol, theZombie->mRow);
}

void Board::ApplyAcidRainPulse()
{
	auto& state = Weather::Get(*this);
	const int flat = ActiveGameConfig::Int("weather_system.acid_rain.body_flat_damage", 2, 0, 10000);
	const int bp = ActiveGameConfig::Int("weather_system.acid_rain.body_percent_bp", 30, 0, 10000);
	const int armor = ActiveGameConfig::Int("weather_system.acid_rain.armor_damage", 16, 0, 10000);
	const int poison = ActiveGameConfig::Int("weather_system.acid_rain.poison_buildup_bp", 400, 0, 10000);
	std::erase_if(state.plants, [&](const auto& e) { return !mPlants.DataArrayTryToGet(static_cast<unsigned>(e.first)); });
	std::erase_if(state.zombies, [&](const auto& e) { return !ZombieTryToGet(e.first); });
	for (auto* plant : mPlants)
	{
		if (!CanAcidRainHitPlant(plant) || plant->mSeedType == SEED_UMBRELLA) continue;
		auto& exposure = state.plants[static_cast<PlantID>(mPlants.DataArrayGetID(plant))];
		exposure.element.Add(ElementType::Poison, poison);
		const int loss = std::min(plant->mPlantHealth, Weather::Damage(plant->mPlantMaxHealth, flat, bp, exposure.corrosion.damageRemainder));
		plant->RecordDamageTakenStat(loss);
		plant->mPlantHealth -= loss;
		plant->TryWallnutThorns(loss);
		if (!plant->mPlantHealth) plant->Die();
	}
	constexpr unsigned int aFlags = 1U << DAMAGE_DOESNT_CAUSE_FLASH;
	for (auto* aZombie : mZombies)
	{
		if (!CanAcidRainHitZombie(aZombie)) continue;
		const int loss = Weather::Damage(aZombie->mBodyMaxHealth, flat, bp, state.zombies[ZombieGetID(aZombie)]);
		if (aZombie->mShieldHealth > 0)
			aZombie->TakeShieldDamage(std::min(armor, aZombie->mShieldHealth), aFlags);
		else if (aZombie->mExtraHelmHealth > 0)
			aZombie->TakeExtraHelmDamage(std::min(armor, aZombie->mExtraHelmHealth), aFlags);
		else if (aZombie->mHelmHealth > 0)
			aZombie->TakeHelmDamage(std::min(armor, aZombie->mHelmHealth), aFlags);
		else if (aZombie->mFlyingHealth > 0)
			aZombie->TakeFlyingDamage(std::min(armor, aZombie->mFlyingHealth), aFlags);
		aZombie->ApplyElementDamage(loss, SEED_NONE, -1, ElementType::None);
		aZombie->AddElement(ElementType::Poison, poison, SEED_NONE, -1, false, true,
			ZombieID::ZOMBIEID_NULL, 1.0, true, ZombieElementComponent::IceDuration, true);
	}
	for (auto* plant : mPlants)
		UmbrellaWear::RainPulse(*this, plant);
}

void Board::UpdateAcidRain()
{
	if (IsRelayScorePrep() || !Weather::IsWetActive(*this)) return;
	auto& state = Weather::Get(*this);
	const bool acid = HasAcidRainMutator();
	++state.age;
	if (acid && ++state.pulseTicks >= ActiveGameConfig::Int("weather_system.acid_rain.pulse_interval_ticks", 200, 1, 360000))
	{
		state.pulseTicks = 0;
		ApplyAcidRainPulse();
	}
	const int interval = acid ? ActiveGameConfig::Int("weather_system.card_drop.acid_rain_interval_ticks", 4500, 1, 360000)
		: ActiveGameConfig::Int("weather_system.card_drop.rain_interval_ticks", 6000, 1, 360000);
	if (++state.cardTicks >= interval && mCoins.HasCapacity())
	{
		state.cardTicks = 0;
		SeedType aSeed = SEED_PEASHOOTER;
		do
		{
			aSeed = static_cast<SeedType>(Rand(SEED_GATLINGPEA));
		} while (IsRelayScoreMode() && ScoreModeRules::IsBannedSunPlant(aSeed));
		Plant::PreloadPlantResources(aSeed);
		auto* aCard = AddCoin(RandRangeInt(100, 649), 60, COIN_USABLE_SEED_PACKET, COIN_MOTION_FROM_SKY);
		if (!aCard)
			return;
		aCard->mUsableSeedType = Weather::Card(aSeed, HasFrozenPool());
	}
}

LawnEnvironment::Rain Board::AcidRainVisual() const
{
	const bool activeVisual = HasAcidRainMutator() &&
		(IsRelayScorePrep() || Weather::IsAcidRainActive(*this) || Weather::Visual(*this).density > 0.01f);
	return activeVisual ? LawnEnvironment::Rain{LawnEnvironment::AcidRainMaxAlpha, 1} : LawnEnvironment::Rain{};
}

void LawnEnvironment::DrawAcidRain(Graphics* g, const Rain& rain, RainLayer layer)
{
	// Compatibility adapter for the opening snapshot. Battle frames use Surface/Air directly.
	if (!rain.shade || !gLawnApp || !gLawnApp->mBoard) return;
	const int phase = gLawnApp->mBoard->mMainCounter % 36000;
	if (layer == RainLayer::Air)
	{
		Weather::Air(*gLawnApp, g, Weather::Kind::AcidRain, phase);
		return;
	}
	Weather::SurfaceGrid grid{rain.hasPool, rain.fullPool, rain.hasRoof, rain.frozenPool};
	if (grid.pool)
		for (int row = 0; row < 6; ++row)
			if (Weather::FrozenRow(grid.full, row)) grid.water[row] = 0x1ff;
	Weather::Surface(*gLawnApp, g, Weather::Kind::AcidRain, phase, 0, grid);
}

bool Board::IsGoldenSunflower(Plant* thePlant)
{
	return thePlant && mGoldenSunflowerId != PlantID::PLANTID_NULL &&
		mPlants.DataArrayTryToGet(mGoldenSunflowerId) == thePlant;
}

bool Board::IsGoldenFlowerPot(Plant* thePlant)
{
	return thePlant && mGoldenFlowerPotId != PlantID::PLANTID_NULL &&
		mPlants.DataArrayTryToGet(mGoldenFlowerPotId) == thePlant;
}

bool Board::IsGoldenSunflowerAlive()
{
	const Plant* aPlant = mPlants.DataArrayTryToGet(mGoldenSunflowerId);
	return aPlant && !aPlant->mDead && !aPlant->mSquished && aPlant->mPlantHealth > 0;
}

void Board::PlaceGoldenSunflower()
{
	constexpr int aCol = 4;
	int aRow = -1;
	for (int aCandidate : {2, 1, 3, 0, 4, 5})
	{
		if (mPlantRow[aCandidate] != PLANTROW_NORMAL)
			continue;
		if (aRow < 0)
			aRow = aCandidate;
		if (!GetGraveStoneAt(aCol, aCandidate))
		{
			aRow = aCandidate;
			break;
		}
	}
	if (aRow < 0)
		return;
	if (auto* aGrave = GetGraveStoneAt(aCol, aRow))
		aGrave->GridItemDie();

	Plant::PreloadPlantResources(SEED_SUNFLOWER);
	if (StageHasRoof())
	{
		Plant::PreloadPlantResources(SEED_FLOWERPOT);
		auto* aPot = AddPlant(aCol, aRow, SEED_FLOWERPOT, SEED_NONE, true, false, 0);
		if (!aPot)
			return;
		mGoldenFlowerPotId = static_cast<PlantID>(mPlants.DataArrayGetID(aPot));
	}
	auto* aPlant = AddPlant(aCol, aRow, SEED_SUNFLOWER, SEED_NONE, true, false, 0);
	if (!aPlant)
		return;
	mGoldenSunflowerId = static_cast<PlantID>(mPlants.DataArrayGetID(aPlant));
	aPlant->mPlantMaxHealth = RelayPlantHealth(ActiveGameConfig::Int("plant_health.golden_sunflower", 500, 1, 100000), SEED_SUNFLOWER, 0, 0);
	aPlant->mPlantHealth = aPlant->mPlantMaxHealth;
	aPlant->mArmorMaxHealth = aPlant->mArmorHealth = 300;
}

size_t Board::RelayPortalPairCount() const
{
	if (mApp->mAugmentTestActive)
		return mApp->mAugmentTest.stage == AugmentTestStage::PortalHard ? 2 : 1;
	const int aDifficulty = mApp->mRelay->GetRoom().difficulty;
	return aDifficulty == 2 || aDifficulty == 3 ? 2 : 1;
}

void Board::PlaceRelayPortals()
{
	if (!HasRelayPortalMutator())
		return;

	std::vector<std::pair<int, int>> aUsed;
	const auto aPick = [&](int theExcludedRow)
	{
		std::vector<std::pair<int, int>> aLegal;
		std::vector<std::pair<int, int>> aFree;
		for (int aRow = 0; aRow < (StageHasPool() ? 6 : 5); ++aRow)
		{
			if (aRow == theExcludedRow || (StageHasPool() && (aRow == 2 || aRow == 3)))
				continue;
			// A cycle in either travel direction requires both pairs to link the same two rows.
			if (aUsed.size() == 3 &&
				((aUsed[2].second == aUsed[0].second && aRow == aUsed[1].second) ||
				 (aUsed[2].second == aUsed[1].second && aRow == aUsed[0].second)))
				continue;
			for (int aCol = StageHasRoof() ? 3 : 2; aCol <= 7; ++aCol)
			{
				const std::pair aCell{aCol, aRow};
				if (std::find(aUsed.begin(), aUsed.end(), aCell) != aUsed.end())
					continue;
				aLegal.push_back(aCell);
				if (!GetTopPlantAt(aCol, aRow, PlantPriority::TOPPLANT_ANY) && !GetGraveStoneAt(aCol, aRow) &&
					!GetCraterAt(aCol, aRow) && !mChallenge->GetPortalAt(aCol, aRow))
					aFree.push_back(aCell);
			}
		}
		const auto& aCandidates = aFree.empty() ? aLegal : aFree;
		const auto aCell = aCandidates[Rand(static_cast<int>(aCandidates.size()))];
		aUsed.push_back(aCell);
		return aCell;
	};
	const size_t aPairCount = RelayPortalPairCount();
	for (size_t i = 0; i < aPairCount; ++i)
	{
		const auto aType = i == 0 ? GRIDITEM_PORTAL_CIRCLE : GRIDITEM_PORTAL_SQUARE;
		const auto [aFirstCol, aFirstRow] = aPick(-1);
		const auto [aSecondCol, aSecondRow] = aPick(aFirstRow);
		std::array<GridItem*, 2> aGates{};
		size_t aCount = 0;
		for (GridItem* aGate : mGridItems)
		{
			if (!aGate->mDead && aGate->mGridItemType == aType && aGate->IsOpenPortal())
				aGates[aCount++] = aGate;
			if (aCount == aGates.size())
				break;
		}
		const auto aPlace = [&](GridItem* aGate, int aCol, int aRow)
		{
			if (!aGate)
			{
				mChallenge->CreatePortal(aType, aCol, aRow);
				return;
			}
			aGate->mGridX = aCol;
			aGate->mGridY = aRow;
			aGate->mRenderOrder = MakeRenderOrder(RENDER_LAYER_PARTICLE, aRow, 0);
			aGate->OpenPortal();
		};
		aPlace(aGates[0], aFirstCol, aFirstRow);
		aPlace(aGates[1], aSecondCol, aSecondRow);
	}
}

void Board::RelocateRelayPortals()
{
	// The exit-column markers identify gates from the previous layout.
	for (Zombie* aZombie : mZombies)
	{
		aZombie->mLastPortalX = -1;
		aZombie->mRelayPortalVisits = 0;
	}
	for (Projectile* aProjectile : mProjectiles)
		aProjectile->mLastPortalX = -1;
	for (LawnMower* aMower : mLawnMowers)
		aMower->mLastPortalX = -1;
	PlaceRelayPortals();
}

void Board::RememberPortalMowerRow(LawnMower* theMower)
{
	if (mApp->IsRelayRoomMatch())
		mPortalMowerRows.try_emplace(mLawnMowers.DataArrayGetID(theMower), theMower->mRow);
}

int Board::PortalMowerOriginRow(LawnMower* theMower)
{
	const auto aRow = mPortalMowerRows.find(mLawnMowers.DataArrayGetID(theMower));
	return aRow != mPortalMowerRows.end() ? aRow->second : theMower->mRow;
}

void Board::UpdateGameObjects()
{
	UpdateWaterwayTracks();
	if (!mPaused && mApp->mGameScene == SCENE_PLAYING && mSuperGloveCooldown > 0)
		--mSuperGloveCooldown;
	if (mApp->mGameScene == SCENE_PLAYING && !mPaused && HasLightningNight() && !IsRelayScorePrep())
	{
		mRelayLightningFlashTicks = std::max(0, mRelayLightningFlashTicks - 1);
		mLocalLightningFlashTicks = std::max(0, mLocalLightningFlashTicks - 1);
		if (mApp->IsRelayRoomMatch())
		{
			const auto& aStage = mApp->mRelay->GetRoom().stage;
			if (aStage.lightningSeq != mRelayLightningSeq)
			{
				mRelayLightningSeq = aStage.lightningSeq;
				mRelayLightningFlashTicks = (aStage.lightningFlashMs + 9) / 10 + 150;
				mApp->PlayFoley(FoleyType::FOLEY_THUNDER);
			}
		}
		else if (--mTestLightningCountdown <= 0)
		{
			mTestLightningCountdown = RandRangeInt(800, 1200);
			mRelayLightningFlashTicks = 450;
			mApp->PlayFoley(FoleyType::FOLEY_THUNDER);
		}
	}
	if (bloverHasteTimer > 0)
		SetBloverHasteTimer(bloverHasteTimer - 1);
	// Advance target cooldowns before any source can hit this tick.
	for (Zombie* aZombie : mZombies)
	{
		if (aZombie->mFrostPulseCooldown > 0)
			--aZombie->mFrostPulseCooldown;
		if (aZombie->mRadiationTickCooldown > 0)
			--aZombie->mRadiationTickCooldown;
		if (aZombie->tidalKnockbackCooldown > 0)
			--aZombie->tidalKnockbackCooldown;
		if (aZombie->bloverKnockbackCooldown > 0)
			--aZombie->bloverKnockbackCooldown;
		if (aZombie->mBonkBleed > 0 || !aZombie->mBonkAssists.empty())
			aZombie->UpdateBonkEffects();
		if (aZombie->primalControlCooldown > 0)
			--aZombie->primalControlCooldown;
		if (aZombie->splitRearKnockbackCooldown > 0)
			--aZombie->splitRearKnockbackCooldown;
	}
	UpdateDoomRadiation();
	UpdateAbsoluteZero();
	if (!mPaused && mApp->mGameScene == SCENE_PLAYING)
	{
		SolarSageSideTable::Tick(*this);
		ZombieCcImmunitySideTable::TickBoardPopups(*this);
	}
	UpdateElementMist();
	UpdatePotatoScorch();
	UpdateSunflowerProductionSpeed();
	UpdateTapDance();

	{
		PVZ_PERF_SCOPE(aPerfPlants, curUpdate.plantsNs);
		for (Plant* aPlant : mPlants)
		{
			if (aPlant->mDead)
				continue;
			aPlant->Update();
		}
	}

	{
		PVZ_PERF_SCOPE(aPerfZombies, curUpdate.zombiesNs);
		for (Zombie* aZombie : mZombies)
		{
			if (!aZombie->mDead && !aZombie->IsVaseDropTarget())
				aZombie->Update();
		}
	}

	{
		PVZ_PERF_SCOPE(aPerfProjectiles, curUpdate.projectilesNs);
		for (Projectile* aProjectile : mProjectiles)
		{
			if (aProjectile->mDead)
				continue;
			aProjectile->Update();
		}
	}
	if (mApp->mGameScene == SCENE_PLAYING)
		UpdateFriendlyIce();

	for (Coin* aCoin : mCoins)
	{
		if (aCoin->mDead)
			continue;
		aCoin->Update();
	}

	for (LawnMower* aLawnMower : mLawnMowers)
	{
		if (aLawnMower->mDead)
			continue;
		aLawnMower->Update();
	}

	mCursorPreview->Update();
	mCursorObject->Update();

	for (int i = 0; i < mSeedBank->mNumPackets; i++)
	{
		mSeedBank->mSeedPackets[i].Update();
	}
}

void Board::StopAllZombieSounds()
{
	for (Zombie* aZombie : mZombies)
	{
		if (aZombie->mDead)
			continue;
		aZombie->StopZombieSound();
	}
}

int Board::GetSurvivalFlagsCompleted()
{
	int aWavesPerFlag = GetNumWavesPerFlag();
	int aFlagsCompleted = mChallenge->mSurvivalStage * GetNumWavesPerSurvivalStage() / aWavesPerFlag;
	int aCurrentWave = mCurrentWave;
	if (IsFlagWave(aCurrentWave - 1) && mBoardFadeOutCounter < 0 && !mNextSurvivalStageCounter)
	{
		aCurrentWave -= 1;
	}
	return aCurrentWave / aWavesPerFlag + aFlagsCompleted;
}

void Board::SurvivalSaveScore()
{
	if (!mApp->IsSurvivalMode())
		return;

	uint32_t aFlagsCompleted = GetSurvivalFlagsCompleted();
	uint32_t& aFlagsRecord = mApp->mPlayerInfo->mChallengeRecords[mApp->GetCurrentChallengeIndex()];
	if (aFlagsCompleted > aFlagsRecord)
	{
		aFlagsRecord = aFlagsCompleted;
		mApp->WriteCurrentUserConfig();
	}
}

void Board::PuzzleSaveStreak()
{
	if (!mApp->IsEndlessIZombie(mApp->mGameMode) && !mApp->IsEndlessScaryPotter(mApp->mGameMode))
		return;

	uint32_t aStreak = mChallenge->mSurvivalStage + 1;
	uint32_t& aRecord = mApp->mPlayerInfo->mChallengeRecords[mApp->GetCurrentChallengeIndex()];
	if (aStreak > aRecord)
	{
		aRecord = aStreak;
		mApp->WriteCurrentUserConfig();
	}
}

void Board::ZombiesWon(Zombie* theZombie)
{
	if (mApp->mGameScene == GameScenes::SCENE_ZOMBIES_WON)
		return;

	ClearAdvice(AdviceType::ADVICE_NONE);
	mApp->mBoardResult = BoardResult::BOARDRESULT_LOST;
	mApp->SavePlantStars();

	for (Zombie* aZombie : mZombies)
	{
		if (aZombie->mDead)
			continue;
		if (aZombie == theZombie)
			continue;

		if (aZombie->GetZombieRect().mX < -50 ||
			aZombie->mZombiePhase == ZombiePhase::PHASE_RISING_FROM_GRAVE ||
			aZombie->mZombiePhase == ZombiePhase::PHASE_DANCER_RISING)
		{
			if ((aZombie->mZombieType == ZombieType::ZOMBIE_GARGANTUAR || aZombie->mZombieType == ZombieType::ZOMBIE_REDEYE_GARGANTUAR) &&
				aZombie->IsDeadOrDying() && aZombie->mPosX < 140)
			{
				aZombie->DieNoLoot();
			}
		}
	}
	SurvivalSaveScore();

	std::string aGameOverMsg;
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZOMBIQUARIUM)
	{
		aGameOverMsg = "[ZOMBIQUARIUM_DEATH_MESSAGE]";
	}
	else if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND)
	{
		std::string aFlagStr = mApp->Pluralize(GetSurvivalFlagsCompleted(), "[ONE_FLAG]", "[COUNT_FLAGS]");
		aGameOverMsg = PvzpReplaceString("[LAST_STAND_DEATH_MESSAGE]", "{FLAGS}", aFlagStr);
	}
	else if (mApp->IsEndlessIZombie(mApp->mGameMode) || mApp->IsEndlessScaryPotter(mApp->mGameMode))
	{
		aGameOverMsg = PvzpReplaceNumberString("[ENDLESS_PUZZLE_DEATH_MESSAGE]", "{STREAK}", mChallenge->mSurvivalStage);
	}
	else if (mApp->IsIZombieLevel())
	{
		aGameOverMsg = "[I_ZOMBIE_DEATH_MESSAGE]";
	}
	else
	{
		mApp->mGameScene = GameScenes::SCENE_ZOMBIES_WON;
		if (theZombie)  // theZombie can be null when game over is triggered without a zombie
		{
			theZombie->WalkIntoHouse();
		}

		ClearAdvice(AdviceType::ADVICE_NONE);
		mCutScene->StartZombiesWon();
		FreezeEffectsForCutscene(true);
		TutorialArrowRemove();
		UpdateCursor();
		return;
	}

	GameOverDialog* aGameOverDialog = new GameOverDialog(aGameOverMsg, true);
	mApp->AddDialog(Dialogs::DIALOG_GAME_OVER, aGameOverDialog);
	mApp->mWidgetManager->SetFocus(aGameOverDialog);

	mApp->mMusic->StopAllMusic();
	StopAllZombieSounds();
	mApp->PlaySample(Sexy::SOUND_LOSEMUSIC);

	ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_ZOMBIES_WON, true);
	if (Reanimation* aReanim = mApp->AddReanimation(-BOARD_OFFSET, 0, MakeRenderOrder(RenderLayer::RENDER_LAYER_SCREEN_FADE, 0, 0), ReanimationType::REANIM_ZOMBIES_WON))
	{
		aReanim->mLoopType = ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD;
		aReanim->GetTrackInstanceByName("fullscreen")->mTrackColor = Color::Black;
		aReanim->SetFramesForLayer("anim_screen");
	}
}

bool Board::IsFinalScaryPotterStage()
{
	if (!mApp->IsScaryPotterLevel())
		return false;

	if (mApp->IsAdventureMode())
	{
		return mChallenge->mSurvivalStage == 2;
	}

	return !mApp->IsEndlessScaryPotter(mApp->mGameMode);
}

bool Board::IsFinalSurvivalStage()
{
	if (!mApp->IsSurvivalMode())
		return false;

	int aFlags = GetNumWavesPerSurvivalStage() * (mChallenge->mSurvivalStage + 1) / GetNumWavesPerFlag();
	if (mApp->IsSurvivalNormal(mApp->mGameMode))
	{
		return aFlags >= 5;
	}
	if (mApp->IsSurvivalHard(mApp->mGameMode))
	{
		return aFlags >= 10;
	}

	return false;
}

bool Board::IsLastStandFinalStage()
{
	return mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND && mChallenge->mSurvivalStage == LAST_STAND_FLAGS - 1;
}

bool Board::IsSurvivalStageWithRepick()
{
	return mApp->IsSurvivalMode() && !IsFinalSurvivalStage();
}

bool Board::IsLastStandStageWithRepick()
{
	return mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND && !IsLastStandFinalStage();
}

bool Board::HasLevelAwardDropped()
{
	return mLevelAwardSpawned || mNextSurvivalStageCounter > 0 || mBoardFadeOutCounter >= 0;
}

void Board::UpdateSunSpawning()
{
	if (IsRelayScoreMode())
		return;
	if ((StageIsNight() && !mApp->UsesRelayCombatRules()) ||
		HasLevelAwardDropped() ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_RAINING_SEEDS ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ICE ||
		mApp->mGameMode == GameMode::GAMEMODE_UPSELL ||
		mApp->mGameMode == GameMode::GAMEMODE_INTRO ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZOMBIQUARIUM ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN ||
		mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND ||
		mApp->IsIZombieLevel() ||
		mApp->IsScaryPotterLevel() ||
		mApp->IsSquirrelLevel() ||
		HasConveyorBeltSeedBank() ||
		mTutorialState == TutorialState::TUTORIAL_SLOT_MACHINE_PULL)
		return;

	if (mTutorialState == TutorialState::TUTORIAL_LEVEL_1_PICK_UP_PEASHOOTER || mTutorialState == TutorialState::TUTORIAL_LEVEL_1_PLANT_PEASHOOTER)
	{
		if (mPlants.mSize == 0)
		{
			return;
		}
	}

	mSunCountDown--;
	if (mSunCountDown != 0)
		return;

	mNumSunsFallen++;
	mSunCountDown = std::min(SUN_COUNTDOWN_MAX, SUN_COUNTDOWN + mNumSunsFallen * 10) + Rand(SUN_COUNTDOWN_RANGE);
	const int aSunMult = Weather::SkySunIntervalMultiplier(
		StageIsNight(),
		Weather::IsPrecipitationActive(*this),
		ActiveGameConfig::WeatherPrecipitationSunIntervalMultiplier());
	mSunCountDown *= aSunMult;
	mSunCountDown = mApp->GetRelayPerks().Interval(mSunCountDown, RelayPerkEffect::FallingSunRate);
	CoinType aSunType = mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_SUNNY_DAY ? CoinType::COIN_LARGESUN : CoinType::COIN_SUN;
	AddCoin(RandRangeInt(100, 649), 60, aSunType, CoinMotion::COIN_MOTION_FROM_SKY);
}

void Board::UpdateAutoCollect()
{
	if (mMainCounter % static_cast<uint32_t>(RelayPerkNumber("hoarding", "intervalTicks", AutoCollectInterval, 1, 10000)) != 0 || mApp->mGameScene != SCENE_PLAYING ||
		mLevelComplete || HasLevelAwardDropped())
		return;

	const bool aRelayMatch = mApp->UsesRelayCombatRules();
	const bool aHasHoarding = mApp->GetRelayPerks().HasEffect(RelayPerkEffect::Hoarding, SEED_NONE);
	if (aRelayMatch && !aHasHoarding)
		return;

	for (Coin* aCoin : mCoins)
	{
		if (!aCoin->mDead && !aCoin->mIsBeingCollected && !aCoin->mVisualOnlyNoCredit &&
			(aCoin->IsSun() || (aHasHoarding && aCoin->IsMoney())))
		{
			// Race Hoarding adds its bonus here; score mode applies its own bonus in CreditMoneyPickup.
			if (aHasHoarding && aCoin->IsMoney() && !IsRelayScoreMode())
			{
				const int aBonus = Coin::GetCoinValue(aCoin->mType) * RelayPerkNumber("hoarding", "moneyBonusPercent", 10, 0, 1000);
				mHoardingCoinRemainder += aBonus;
				aCoin->mSunValueOrSeedDropCount = mHoardingCoinRemainder / 100;
				mHoardingCoinRemainder %= 100;
			}
			aCoin->PlayCollectSound();
			aCoin->Collect();
		}
	}
}

void Board::NextWaveComing()
{
	if (mCurrentWave + 1 == mNumWaves)
	{
		if (!IsSurvivalStageWithRepick() && mApp->mGameMode != GameMode::GAMEMODE_CHALLENGE_LAST_STAND && !mApp->IsContinuousChallenge())
		{
			mApp->AddReanimation(0, 30, MakeRenderOrder(RenderLayer::RENDER_LAYER_ABOVE_UI, 0, 0), ReanimationType::REANIM_FINAL_WAVE);
			mFinalWaveSoundCounter = 60;
		}
	}

	if (mCurrentWave == 0)
	{
		mApp->PlaySample(Sexy::SOUND_AWOOGA);
	}
	else if (mApp->IsWhackAZombieLevel() ? (mCurrentWave == mNumWaves - 1) : IsFlagWave(mCurrentWave))
	{
		mApp->PlaySample(Sexy::SOUND_SIREN);
	}
}

void Board::UpdateZombieSpawning()
{
	if (EgyptSandstormSystem::HasPendingWarnings(*this)) return;
	if (IsRelayZombossStage() || IsRelayScoreEndless() || IsRelayScorePrep() ||
		(mApp->mAugmentTestActive && !mApp->mAugmentTest.autoWaves) || mApp->IsLanAugmentTest())
		return;

	if (mApp->mGameMode == GameMode::GAMEMODE_UPSELL || mApp->mGameMode == GameMode::GAMEMODE_INTRO)
		return;

	if (mFinalWaveSoundCounter > 0)
	{
		mFinalWaveSoundCounter--;
		if (mFinalWaveSoundCounter == 0)
		{
			mApp->PlaySample(Sexy::SOUND_FINALWAVE);
		}
	}

	if (mTutorialState == TutorialState::TUTORIAL_LEVEL_1_PICK_UP_PEASHOOTER ||
		mTutorialState == TutorialState::TUTORIAL_LEVEL_1_PLANT_PEASHOOTER ||
		mTutorialState == TutorialState::TUTORIAL_LEVEL_1_REFRESH_PEASHOOTER ||
		mTutorialState == TutorialState::TUTORIAL_SLOT_MACHINE_PULL)
		return;

	if (HasLevelAwardDropped())
		return;

	if (mRiseFromGraveCounter > 0)
	{
		mRiseFromGraveCounter--;
		if (mRiseFromGraveCounter == 0)
		{
			SpawnZombiesFromGraves();
		}
	}

	if (mHugeWaveCountDown > 0)
	{
		mHugeWaveCountDown--;
		if (mHugeWaveCountDown == 0)
		{
			ClearAdvice(AdviceType::ADVICE_HUGE_WAVE);
			NextWaveComing();
			mZombieCountDown = 1;
		}
		else
		{
			if (mHugeWaveCountDown == 725)
			{
				mApp->PlaySample(Sexy::SOUND_HUGE_WAVE);
			}
			else
			{
				if (mApp->mMusic->mCurMusicTune == MusicTune::MUSIC_TUNE_DAY_GRASSWALK ||
					mApp->mMusic->mCurMusicTune == MusicTune::MUSIC_TUNE_POOL_WATERYGRAVES ||
					mApp->mMusic->mCurMusicTune == MusicTune::MUSIC_TUNE_FOG_RIGORMORMIST ||
					mApp->mMusic->mCurMusicTune == MusicTune::MUSIC_TUNE_ROOF_GRAZETHEROOF)
				{
					if (mHugeWaveCountDown == 400)
					{
						mApp->mMusic->StartBurst();
					}
				}
				else if (mApp->mMusic->mCurMusicTune == MusicTune::MUSIC_TUNE_NIGHT_MOONGRAINS)
				{
					if (mHugeWaveCountDown == 700)
					{
						mApp->mMusic->StartBurst();
					}
				}
				return;
			}
		}
	}

	if (mChallenge->UpdateZombieSpawning())
		return;

	if (mCurrentWave == mNumWaves)
	{
		if (IsFinalSurvivalStage())
		{
			return;
		}
		if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND)
		{
			return;
		}
		if (!mApp->IsSurvivalMode() && !mApp->IsContinuousChallenge())
		{
			return;
		}
	}

	mZombieCountDown--;
	if (mCurrentWave == mNumWaves && mApp->IsSurvivalMode())
	{
		if (mZombieCountDown == 0)
		{
			FadeOutLevel();
		}
		return;
	}

	const bool aRelayMatch = mApp->IsRelayRoomMatch();
	const auto aBaseIntervalTicks = [] {
		return ActiveGameConfig::Int("waves.timing.intervalTicks", ZOMBIE_COUNTDOWN, 10, 100000);
	};
	const auto anEarlyWaveCount = [] {
		return ActiveGameConfig::Int("waves.seatBuffer.earlyWaveCount", 4, 0, 60);
	};
	if (!IsRelayScoreMode() && mZombieCountDown > 200 && mZombieCountDownStart - mZombieCountDown > 400 &&
		TotalZombiesHealthInWave(mCurrentWave - 1) <= mZombieHealthToNextWave)
	{
		mZombieCountDown = 200;
	}
	if (mZombieCountDown == 5)
	{
		if (IsFlagWave(mCurrentWave))
		{
			ClearAdviceImmediately();
			DisplayAdviceAgain("[ADVICE_HUGE_WAVE]", MessageStyle::MESSAGE_STYLE_HUGE_WAVE, AdviceType::ADVICE_HUGE_WAVE);
			mHugeWaveCountDown = 750;
			return;
		}
		NextWaveComing();
	}
	if (mZombieCountDown == 0)
	{
		SpawnZombieWave();
		mZombieHealthWaveStart = TotalZombiesHealthInWave(mCurrentWave - 1);

		if (mCurrentWave == mNumWaves && mApp->IsSurvivalMode())
		{
			mZombieHealthToNextWave = 0;
			mZombieCountDown = ZOMBIE_COUNTDOWN_BEFORE_REPICK + 1;
		}
		else if (IsFlagWave(mCurrentWave) && !(mApp->IsWallnutBowlingLevel() || mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND))
		{
			mZombieHealthToNextWave = 0;
			mZombieCountDown = mApp->IsRelayRoomMatch() ? ActiveGameConfig::Int("waves.timing.flagTicks", ZOMBIE_COUNTDOWN_BEFORE_FLAG, 10, 100000) : ZOMBIE_COUNTDOWN_BEFORE_FLAG;
		}
		else
		{
			mZombieHealthToNextWave = RandRangeFloat(0.5f, 0.65f) * mZombieHealthWaveStart;
			if (HasColumnMutator())
			{
				const int aWarmupWaves = ActiveGameConfig::Int("stage_mutators.column_like_you_see_em.warmupWaves", 3, 0, 10);
				mZombieCountDown = mCurrentWave < aWarmupWaves ? 1500 : 750;
			}
			else if (mApp->IsLittleTroubleLevel() || mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_COLUMN || mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND)
			{
				mZombieCountDown = 750;
			}
			else
			{
				int anInterval = aRelayMatch ? aBaseIntervalTicks() : ZOMBIE_COUNTDOWN;
				if (aRelayMatch)
				{
					const int aWaveNumber = mCurrentWave + 1;
					const int anEarlyCount = anEarlyWaveCount();
					if (aWaveNumber > anEarlyCount)
					{
						const double aProgress = std::clamp(static_cast<double>(mApp->mRelay->GetRoom().stage.progress), 0.0, 1.0);
						const double aMinProgress = static_cast<float>(ActiveGameConfig::Number("waves.lateAssault.minProgress", 0.45, 0.0, 1.0));
						if (aProgress >= aMinProgress)
						{
							const double aRamp = aMinProgress == 1.0 ? 1.0 : (aProgress - aMinProgress) / (1.0 - aMinProgress);
							const double aReduction = ActiveGameConfig::Number("waves.lateAssault.intervalReduceMaxPercent", 25, 0, 90);
							anInterval = static_cast<int>(anInterval * (1.0 - aRamp * aReduction / 100.0) + 0.5);
						}
					}
				}
				const int aJitter = aRelayMatch ? ActiveGameConfig::Int("waves.timing.jitterTicks", ZOMBIE_COUNTDOWN_RANGE, 1, 100000) : ZOMBIE_COUNTDOWN_RANGE;
				mZombieCountDown = anInterval + Rand(aJitter);
			}
		}
		mZombieCountDownStart = mZombieCountDown;
	}
}

void Board::UpdateIce()
{
	for (int aRow = 0; aRow < MAX_GRID_SIZE_Y; aRow++)
	{
		if (mIceTimer[aRow])
		{
			mIceTimer[aRow]--;
			PvzpParticleSystem* aParticleIce = mApp->ParticleTryToGet(mIceParticleID[aRow]);
			if (mIceTimer[aRow] == 0)
			{
				mIceMinX[aRow] = BOARD_ICE_START;
				mMeltedIceColumns[aRow] = 0;
				if (aParticleIce)
				{
					aParticleIce->ParticleSystemDie();
				}
			}
			else
			{
				float aPosX = mIceMinX[aRow];
				float aPosY = GridToPixelY(8, aRow);
				if (aParticleIce)
				{
					aParticleIce->SystemMove(aPosX, aPosY);
				}
				else
				{
					int aRenderPosition = MakeRenderOrder(RenderLayer::RENDER_LAYER_GROUND, aRow, 3);
					aParticleIce = mApp->AddPvzpParticle(aPosX, aPosY, aRenderPosition, ParticleEffect::PARTICLE_ICE_SPARKLE);
					mIceParticleID[aRow] = mApp->ParticleGetID(aParticleIce);
				}
			}

			int anAlpha = std::clamp(mIceTimer[aRow] / 10, 0, 255);
			if (aParticleIce)
				aParticleIce->OverrideColor(nullptr, Color(255, 255, 255, anAlpha));
		}
	}
}

void Board::UpdateProgressMeter()
{
	if (mApp->IsFinalBossLevel())
	{
		Zombie* aBoss = GetBossZombie();
		if (aBoss && !aBoss->IsDeadOrDying())
		{
			mProgressMeterWidth = 150 * (aBoss->mBodyMaxHealth - aBoss->mBodyHealth) / aBoss->mBodyMaxHealth;
		}
		else
		{
			mProgressMeterWidth = 150;
		}
	}
	else if (mCurrentWave != 0)
	{
		if (mFlagRaiseCounter > 0)
			mFlagRaiseCounter--;

		int aTotalWidth = 150;  // total meter length distributed across the waves
		int aNumWavesPerFlag = GetNumWavesPerFlag();
		bool aHasFlags = ProgressMeterHasFlags();  // flag waves occupy extra meter length when flags are drawn
		if (aHasFlags)
		{
			aTotalWidth -= 12 * mNumWaves / aNumWavesPerFlag;
		}

		int aWaveIntervals = std::max(1, mNumWaves - 1);
		int aWaveLength = aTotalWidth / aWaveIntervals;
		int aCurrentWaveLength = (mCurrentWave - 1) * aTotalWidth / aWaveIntervals;
		int aNextWaveLength = mCurrentWave * aTotalWidth / aWaveIntervals;
		if (aHasFlags)
		{
			int anExtraLength = mCurrentWave / aNumWavesPerFlag * 12;  // add back the flag length of completed flag waves
			aCurrentWaveLength += anExtraLength;
			aNextWaveLength += anExtraLength;
		}

		float aFraction = (mZombieCountDownStart - mZombieCountDown) / static_cast<float>(mZombieCountDownStart);
		if (mZombieHealthToNextWave != -1)
		{
			int aHealthCurrent = TotalZombiesHealthInWave(mCurrentWave - 1);
			// damage that must be dealt to this wave to trigger the next wave
			int aDamageTarget = mZombieHealthWaveStart - mZombieHealthToNextWave;
			if (aDamageTarget < 1)
			{
				aDamageTarget = 1;
			}
			// health fraction = damage dealt to this wave / damage needed to trigger the next wave
			float aHealthFraction = (aDamageTarget - aHealthCurrent + mZombieHealthToNextWave) / static_cast<float>(aDamageTarget);
			aFraction = std::max(aHealthFraction, aFraction);
		}

		int aLength = std::clamp(aCurrentWaveLength + FloatRoundToInt((aNextWaveLength - aCurrentWaveLength) * aFraction), 1, 150);
		int aDelta = aLength - mProgressMeterWidth;
		// adjust every 20cs, or every 5cs when more than a wave length behind
		if ((aDelta > aWaveLength && (mMainCounter % 5 == 0)) || (aDelta > 0 && (mMainCounter % 20 == 0)))
		{
			mProgressMeterWidth++;
		}
	}
}

void Board::UpdateTutorial()
{
	if (mTutorialTimer > 0)
		mTutorialTimer--;

	if (mTutorialState == TutorialState::TUTORIAL_LEVEL_1_PICK_UP_PEASHOOTER && mTutorialTimer == 0)
	{
		DisplayAdvice("[ADVICE_CLICK_PEASHOOTER]", MessageStyle::MESSAGE_STYLE_TUTORIAL_LEVEL1_STAY, AdviceType::ADVICE_NONE);
		TutorialArrowShow(GetSeedBankHudX() + mSeedBank->mSeedPackets[0].mX, mSeedBank->mY + mSeedBank->mSeedPackets[0].mY);
		mTutorialTimer = -1;
	}
	else if (mTutorialState == TutorialState::TUTORIAL_LEVEL_2_PICK_UP_SUNFLOWER ||
		mTutorialState == TutorialState::TUTORIAL_LEVEL_2_PLANT_SUNFLOWER ||
		mTutorialState == TutorialState::TUTORIAL_LEVEL_2_REFRESH_SUNFLOWER)
	{
		if (mTutorialTimer == 0)
		{
			DisplayAdvice("[ADVICE_PLANT_SUNFLOWER2]", MessageStyle::MESSAGE_STYLE_TUTORIAL_LEVEL2, AdviceType::ADVICE_NONE);
			mTutorialTimer = -1;
		}
		else if (mZombieCountDown == 750 && mCurrentWave == 0)
		{
			DisplayAdvice("[ADVICE_PLANT_SUNFLOWER3]", MessageStyle::MESSAGE_STYLE_TUTORIAL_LEVEL2, AdviceType::ADVICE_NONE);
		}
	}
	else if (mTutorialState == TutorialState::TUTORIAL_MORESUN_PICK_UP_SUNFLOWER ||
		mTutorialState == TutorialState::TUTORIAL_MORESUN_PLANT_SUNFLOWER ||
		mTutorialState == TutorialState::TUTORIAL_MORESUN_REFRESH_SUNFLOWER)
	{
		if (mTutorialTimer == 0)
		{
			DisplayAdvice("[ADVICE_PLANT_SUNFLOWER5]", MessageStyle::MESSAGE_STYLE_TUTORIAL_LATER, AdviceType::ADVICE_PLANT_SUNFLOWER5);
			mTutorialTimer = -1;
		}
	}

	if (mApp->IsFirstTimeAdventureMode() && mLevel >= 3 && mLevel != 5 && mLevel <= 7 && mTutorialState == TutorialState::TUTORIAL_OFF &&
		mCurrentWave >= 5 && !gShownMoreSunTutorial && mSeedBank->mSeedPackets[1].CanPickUp() && CountPlantByType(SeedType::SEED_SUNFLOWER) < 3)
	{
		PVZP_ASSERT(!ChooseSeedsOnCurrentLevel());
		DisplayAdvice("[ADVICE_PLANT_SUNFLOWER4]", MessageStyle::MESSAGE_STYLE_TUTORIAL_LATER_STAY, AdviceType::ADVICE_NONE);
		gShownMoreSunTutorial = true;
		SetTutorialState(TutorialState::TUTORIAL_MORESUN_PICK_UP_SUNFLOWER);
		mTutorialTimer = 500;
	}
}

void Board::SetTutorialState(TutorialState theTutorialState)
{
	switch (theTutorialState)
	{
	case TutorialState::TUTORIAL_LEVEL_1_PICK_UP_PEASHOOTER:
		if (mPlants.mSize == 0)
		{
			float aPosX = GetSeedBankHudX() + mSeedBank->mSeedPackets[0].mX;
			float aPosY = mSeedBank->mY + mSeedBank->mSeedPackets[0].mY;
			TutorialArrowShow(aPosX, aPosY);
			DisplayAdvice("[ADVICE_CLICK_SEED_PACKET]", MessageStyle::MESSAGE_STYLE_TUTORIAL_LEVEL1_STAY, AdviceType::ADVICE_NONE);
		}
		else
		{
			DisplayAdvice("[ADVICE_ENOUGH_SUN]", MessageStyle::MESSAGE_STYLE_TUTORIAL_LEVEL1_STAY, AdviceType::ADVICE_NONE);
			mTutorialTimer = 400;
		}
		break;

	case TutorialState::TUTORIAL_LEVEL_1_PLANT_PEASHOOTER:
		mTutorialTimer = -1;
		TutorialArrowRemove();
		if (mPlants.mSize == 0)
		{
			DisplayAdvice("[ADVICE_CLICK_ON_GRASS]", MessageStyle::MESSAGE_STYLE_TUTORIAL_LEVEL1_STAY, AdviceType::ADVICE_NONE);
		}
		else
		{
			ClearAdvice(AdviceType::ADVICE_NONE);
		}
		break;

	case TutorialState::TUTORIAL_LEVEL_1_REFRESH_PEASHOOTER:
		DisplayAdvice("[ADVICE_PLANTED_PEASHOOTER]", MessageStyle::MESSAGE_STYLE_TUTORIAL_LEVEL1_STAY, AdviceType::ADVICE_NONE);
		mSunCountDown = 400;
		break;

	case TutorialState::TUTORIAL_LEVEL_1_COMPLETED:
		DisplayAdvice("[ADVICE_ZOMBIE_ONSLAUGHT]", MessageStyle::MESSAGE_STYLE_TUTORIAL_LEVEL1, AdviceType::ADVICE_NONE);
		mZombieCountDown = 99;
		mZombieCountDownStart = mZombieCountDown;
		break;

	case TutorialState::TUTORIAL_LEVEL_2_PICK_UP_SUNFLOWER:
	case TutorialState::TUTORIAL_MORESUN_PICK_UP_SUNFLOWER:
		TutorialArrowShow(GetSeedBankHudX() + mSeedBank->mSeedPackets[1].mX, mSeedBank->mY + mSeedBank->mSeedPackets[1].mY);
		break;

	case TutorialState::TUTORIAL_LEVEL_2_PLANT_SUNFLOWER:
	case TutorialState::TUTORIAL_LEVEL_2_REFRESH_SUNFLOWER:
	case TutorialState::TUTORIAL_MORESUN_PLANT_SUNFLOWER:
	case TutorialState::TUTORIAL_MORESUN_REFRESH_SUNFLOWER:
		TutorialArrowRemove();
		break;

	case TutorialState::TUTORIAL_LEVEL_2_COMPLETED:
		if (mCurrentWave == 0)
		{
			mZombieCountDown = 999;
			mZombieCountDownStart = mZombieCountDown;
		}
		break;

	case TutorialState::TUTORIAL_SLOT_MACHINE_PULL:
		DisplayAdvice("[ADVICE_SLOT_MACHINE_PULL]", MessageStyle::MESSAGE_STYLE_SLOT_MACHINE, AdviceType::ADVICE_SLOT_MACHINE_PULL);
		break;

	case TutorialState::TUTORIAL_SLOT_MACHINE_COMPLETED:
		ClearAdvice(AdviceType::ADVICE_SLOT_MACHINE_PULL);
		break;

	case TutorialState::TUTORIAL_SHOVEL_PICKUP:
	{
		DisplayAdvice("[ADVICE_CLICK_SHOVEL]", MessageStyle::MESSAGE_STYLE_HINT_STAY, AdviceType::ADVICE_NONE);
		Rect aShovelButtonRect = GetShovelButtonRect();
		int aPosX = aShovelButtonRect.mX + aShovelButtonRect.mWidth / 2 - 25;
		int aPosY = aShovelButtonRect.mY + aShovelButtonRect.mHeight - 65;
		TutorialArrowShow(aPosX, aPosY);
		break;
	}

	case TutorialState::TUTORIAL_SHOVEL_DIG:
		DisplayAdvice("[ADVICE_CLICK_PLANT]", MessageStyle::MESSAGE_STYLE_HINT_STAY, AdviceType::ADVICE_NONE);
		TutorialArrowRemove();
		break;

	case TutorialState::TUTORIAL_SHOVEL_KEEP_DIGGING:
		DisplayAdvice("[ADVICE_KEEP_DIGGING]", MessageStyle::MESSAGE_STYLE_HINT_STAY, AdviceType::ADVICE_NONE);
		break;

	case TutorialState::TUTORIAL_SHOVEL_COMPLETED:
		ClearAdvice(AdviceType::ADVICE_NONE);
		mCutScene->mCutsceneTime = 1500;
		mCutScene->mCrazyDaveDialogStart = 2410;
		break;

	default:
		break;
	}

	mTutorialState = theTutorialState;
}

void Board::UpdateGame()
{
	if (mApp->mGameScene == SCENE_PLAYING && !mBurnAshLayers.empty())
		RelaySpectatorView::AdvanceBurnAsh(*this);
	UpdateGameObjects();
	const bool aScorePrep = IsRelayScorePrep();
	if (!Weather::Enabled(*this))
	{
		if (!aScorePrep && StageHasFog() && mScoreFogEntryLeft > 0 && mFogBlownCountDown == 0)
		{
			--mScoreFogEntryLeft;
			mFogOffset = PvzpAnimateCurveFloat(ScoreFogEntryTicks, 0, mScoreFogEntryLeft,
				1065.0f - LeftFogColumn() * 80.0f, 0, PvzpCurves::CURVE_EASE_OUT);
		}
		else if (!aScorePrep && StageHasFog() && mFogBlownCountDown > 0)
		{
			mScoreFogEntryLeft = 0; // A Blover takes over the normal return curve.
			float aMaxFogOffset = 1065.0f - LeftFogColumn() * 80.0f;
			if (mApp->mGameScene == GameScenes::SCENE_LEVEL_INTRO)
			{
				mFogOffset = PvzpAnimateCurveFloat(200, 0, mFogBlownCountDown, aMaxFogOffset, 0, PvzpCurves::CURVE_EASE_OUT);
			}
			else if (mFogBlownCountDown < 2000)
			{
				mFogOffset = PvzpAnimateCurveFloat(2000, 0, mFogBlownCountDown, aMaxFogOffset, 0, PvzpCurves::CURVE_EASE_OUT);
			}
			else if (mFogOffset < aMaxFogOffset)
			{
				mFogOffset = PvzpAnimateCurveFloat(-5, aMaxFogOffset, mFogOffset * 1.1f, 0, aMaxFogOffset, PvzpCurves::CURVE_LINEAR);
			}
		}
	}
	else if (mApp->mGameScene != GameScenes::SCENE_PLAYING)
	{
		Weather::Tick(*this, false, aScorePrep, false);
	}

	if (mApp->mGameScene != GameScenes::SCENE_PLAYING && !mCutScene->ShouldRunUpsellBoard())
		return;

	mMainCounter++;
	const bool aStageClear = IsRelayStageClear();
	Weather::Tick(*this, mApp->mGameScene == SCENE_PLAYING, aScorePrep,
		mLevelComplete || HasLevelAwardDropped() || aStageClear);
	if (mCoopButterCooldown > 0 && mApp->mGameScene == SCENE_PLAYING && !aStageClear && !aScorePrep)
		--mCoopButterCooldown;
	if (HasSnowSkating() && !mLevelComplete && !HasLevelAwardDropped() && !aStageClear && !aScorePrep)
		UpdateSnowSkating();
	else if (!mPlantElements.empty() && !aStageClear && !aScorePrep)
		AdvancePlantElements();
	if (HasFullPool() && !HasFrozenPool() && !mLevelComplete && !HasLevelAwardDropped() && !aStageClear && !aScorePrep)
		UpdateDriftwood();
	if (mVaseDropCountdown > 0 && mApp->mGameScene == SCENE_PLAYING && !mLevelComplete && !HasLevelAwardDropped() && !aStageClear && !aScorePrep)
		UpdateVaseDrop();
	if (Weather::IsWetActive(*this) && Weather::Running(mApp->mGameScene == SCENE_PLAYING, aScorePrep, mLevelComplete || HasLevelAwardDropped() || aStageClear))
		UpdateAcidRain();
	UpdateWidescreenBush();
	if (mNextWaveCooldown > 0 && !aScorePrep)
		mNextWaveCooldown--;
	if (!aScorePrep)
	{
		if (!aStageClear && mApp->mGameScene == SCENE_PLAYING) EgyptSandstormSystem::Update(*this);
		UpdateSunSpawning();
		UpdateAutoCollect();
		UpdateZombieSpawning();
	}
	if (IsRelayScoreMode() || (mApp->mAugmentTestActive &&
		(mTestEnemyHexVoteOpen || mTestRoom.finish != RelayClient::FinishKind::None)))
		UpdateScoreModeCombat();
	UpdateIce();
	UpdateGoldSunRescueSparkles(this);
	if (mIceTrapCounter > 0)
	{
		mIceTrapCounter--;
		if (mIceTrapCounter == 0)
		{
			PvzpParticleSystem* aPoolSparklyParticle = mApp->ParticleTryToGet(mPoolSparklyParticleID);
			if (aPoolSparklyParticle)
			{
				aPoolSparklyParticle->mDontUpdate = false;
			}
		}
	}

	if (!aScorePrep && mFogBlownCountDown > 0)
	{
		mFogBlownCountDown--;
	}

	if (mMainCounter == 1 && mApp->IsFirstTimeAdventureMode())
	{
		if (mLevel == 1)
		{
			SetTutorialState(TutorialState::TUTORIAL_LEVEL_1_PICK_UP_PEASHOOTER);
		}
		else if (mLevel == 2)
		{
			SetTutorialState(TutorialState::TUTORIAL_LEVEL_2_PICK_UP_SUNFLOWER);
			DisplayAdvice("[ADVICE_PLANT_SUNFLOWER1]", MessageStyle::MESSAGE_STYLE_TUTORIAL_LEVEL2, AdviceType::ADVICE_NONE);
			mTutorialTimer = 500;
		}
	}

	UpdateProgressMeter();
}

void Board::UpdateRelayDefeatScene()
{
	constexpr int aSceneDuration = 11000;
	const auto& aRelay = *mApp->mRelay;
	const auto& aRoom = aRelay.GetRoom();
	const auto& aScene = aRoom.defeatScene;
	const int anElapsed = aSceneDuration - static_cast<int>(std::min<uint64_t>(aSceneDuration, aRelay.GetFinishRemainingMs()));
	const int aTargetTick = anElapsed / 10 * 10;
	const bool aStarting = mApp->mGameScene != SCENE_ZOMBIES_WON;
	if (aStarting)
	{
		const int aRow = std::clamp(aScene.row, 0, aRoom.stage.rows - 1);
		if (auto* aZombie = AddZombieInRow(aScene.kind, aRow, Zombie::ZOMBIE_WAVE_WINNER))
		{
			aZombie->mPosX = static_cast<float>(aZombie->HouseBreachX());
			aZombie->WalkIntoHouse();
			aZombie->mX = static_cast<int>(aZombie->mPosX);
			aZombie->mY = static_cast<int>(aZombie->mPosY);
			mRelayDefeatZombie = ZombieGetID(aZombie);
		}
		mApp->mGameScene = SCENE_ZOMBIES_WON;
		mCutScene->StartZombiesWon(anElapsed < 1000);
		FreezeEffectsForCutscene(true);
	}
	if (mCutScene->mCutsceneTime >= aTargetTick)
		return;
	while (mCutScene->mCutsceneTime < aTargetTick)
	{
		mCutScene->mCutsceneTime += 10;
		mCutScene->UpdateZombiesWon(!aStarting || aTargetTick - mCutScene->mCutsceneTime < 100);
		if (auto* aZombie = ZombieTryToGet(mRelayDefeatZombie))
			aZombie->Update();
		// Advance the title on skipped ticks without fast-forwarding the board's other effects.
		if (mCutScene->mCutsceneTime < aTargetTick)
		{
			if (auto* aTitle = mApp->ReanimationTryToGet(mCutScene->mZombiesWonReanimID))
				aTitle->Update();
		}
	}
	mApp->mEffectSystem->Update();
}

void Board::Update()
{
	PerfBenchP4::OnBoardUpdateBegin(*mApp, *this);
	{
	PVZ_PERF_SCOPE(aPerfUpdateTotal, curUpdate.totalNs);
	PvzpHesitationBracket aHesitation("Board::Update");

	mFoleyTickCounts.fill(0);
	Widget::Update();
	RelayQuickSunHud::ValidateBoard(*this);
	if (mRelayAugmentPage >= 0 && !HasBattleAugmentButton())
	{
		mRelayAugmentPage = -1;
		RelayHexOverviewUi::CloseCleanup();
	}
	if (HasWaterwayTracks())
	{
		if (!mWidgetManager->mHasFocus || mApp->GetDialogCount() != 0)
			ReleaseWaterwayTracks(1);
		if (IsCoopHost())
		{
			const auto& room = mApp->mRelay->GetRoom();
			const auto host = std::ranges::find(room.members, room.self, &RelayClient::RoomMember::seat);
			if (host == room.members.end() || !host->coopPartner || !host->coopPartner->online || host->coopPartner->takeover)
				ReleaseWaterwayTracks(2);
		}
	}
	MarkDirty();
	if (mApp->mGameScene == SCENE_PLAYING && IsRelayScoreMode())
		UpdateScoreDock();
	if (mApp->mAugmentTestActive && mApp->mAugmentTestPaused)
	{
		UpdateMousePosition();
		if (!mApp->mAugmentTestStep)
		{
			mCursorPreview->Update();
			mCursorObject->Update();
			return;
		}
		mApp->mAugmentTestStep = false;
	}

	// The room still blocks battle during selection, but its level intro must advance.
	const bool aRelayChoosing = mApp->mRelay && mApp->IsRelayRoomMatch() && mApp->mGameScene == SCENE_LEVEL_INTRO &&
		mApp->mSeedChooserScreen && mApp->mRelay->GetRoom().phase == 'C';
	if (mApp->mRelay && mApp->mRelay->BlocksBattle() && !aRelayChoosing && !IsRelayStageClear())
	{
		mRelaySupportMember = 0;
		const auto& aRoom = mApp->mRelay->GetRoom();
		if (mApp->IsRelayRoomMatch() && aRoom.finish == RelayClient::FinishKind::DefeatPending &&
			aRoom.defeatScene.kind != ZOMBIE_INVALID)
			UpdateRelayDefeatScene();
		return;
	}

	mBoardUpdateCounter++;
	UpdateRelayVariantMoneyBag();
	mCutScene->Update();
	UpdateTopHudMenu();
	UpdateMousePosition();
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
	{
		mApp->mZenGarden->ZenGardenUpdate();
	}
	if (IsScaryPotterDaveTalking())
	{
		mApp->UpdateCrazyDave();
	}

	if (mPaused)
	{
		mChallenge->Update();
		mCursorPreview->mVisible = false;
		mCursorObject->mVisible = false;
		return;
	}
	if (!mApp->mRelay && PlantStatusView::IsBoardDetailPanelOpen(*this))
	{
		return;
	}

	bool aDisabled = !CanInteractWithBoardButtons() || mIgnoreMouseUp;
	if (!mMenuButton->mBtnNoDraw)
	{
		mMenuButton->mDisabled = aDisabled;
	}
	mMenuButton->Update();
	if (mStoreButton)
	{
		mStoreButton->mDisabled = aDisabled;
		mStoreButton->Update();
	}

	{
		PVZ_PERF_SCOPE(aPerfEffects, curUpdate.effectsNs);
		mApp->mEffectSystem->Update();
	}
	mAdvice->Update();
	UpdateTutorial();

	if (mCobCannonCursorDelayCounter > 0)
	{
		mCobCannonCursorDelayCounter--;
	}
	if (mOutOfMoneyCounter > 0)
	{
		mOutOfMoneyCounter--;
	}
	if (mShakeCounter > 0)
	{
		mShakeCounter--;
		if (mShakeCounter == 0)
		{
			mX = 0;
			mY = 0;
		}
		else
		{
			if (!Rand(3))
			{
				mShakeAmountX = -mShakeAmountX;
			}
			mX = PvzpAnimateCurve(12, 0, mShakeCounter, 0, mShakeAmountX, PvzpCurves::CURVE_BOUNCE);
			mY = PvzpAnimateCurve(12, 0, mShakeCounter, 0, mShakeAmountY, PvzpCurves::CURVE_BOUNCE);
		}
	}
	if (mCoinBankFadeCount > 0 && mApp->GetDialog(Dialogs::DIALOG_PURCHASE_PACKET_SLOT) == nullptr)
	{
		mCoinBankFadeCount--;
	}
	UpdateLayers();

	if (mTimeStopCounter > 0)
		return;

	mEffectCounter++;
	std::erase_if(mThrowLandingVisuals, [this](const ThrowLandingVisual& theLanding) {
		return mEffectCounter - theLanding.tick >= ThrowLandingVisualTicks;
	});
	std::erase_if(mSoulBlastVisuals, [this](const SoulBlastVisual& theBlast) {
		return mEffectCounter - theBlast.tick >= SoulBlastVisualTicks;
	});
	std::erase_if(mPlantingStars, [this](const PlantingStars& theStars) {
		return mEffectCounter - theStars.mStartTick >= PLANTING_STAR_DURATION;
	});
	constexpr uint32_t CHARM_ARRIVAL_PULSE_DURATION = 80;
	std::erase_if(mCharmArrivalPulses, [this](const CharmArrivalPulse& thePulse) {
		return mEffectCounter - thePulse.mStartTick >= CHARM_ARRIVAL_PULSE_DURATION;
	});
	for (auto& anArc : mLightningArcs)
		--anArc.timer;
	std::erase_if(mLightningArcs, [](const LightningArcVfx& theArc) {
		return theArc.timer <= 0;
	});
	for (auto& aVfx : mReactionVfxs)
		--aVfx.timer;
	std::erase_if(mReactionVfxs, [](const ReactionVfx& theVfx) {
		return theVfx.timer <= 0;
	});
	if (HasWaterTerrain() && !HasFrozenPool() && !mIceTrapCounter && mApp->mGameScene != GameScenes::SCENE_ZOMBIES_WON && !mCutScene->IsSurvivalRepick())
	{
		mApp->mPoolEffect->mPoolCounter++;
	}
	if (!HasFrozenPool() && mBackground == BackgroundType::BACKGROUND_3_POOL && mPoolSparklyParticleID == ParticleSystemID::PARTICLESYSTEMID_NULL)
	{
		int aRenderPosition = MakeRenderOrder(RenderLayer::RENDER_LAYER_GROUND, 2, 0);
		PvzpParticleSystem* aPoolParticle = mApp->AddPvzpParticle(450, 295, aRenderPosition, ParticleEffect::PARTICLE_POOL_SPARKLY);
		mPoolSparklyParticleID = mApp->ParticleGetID(aPoolParticle);
	}

	UpdateGridItems();
	UpdateFwoosh();
	UpdateGame();
	UpdateFog();
	if (mApp->mGameScene == SCENE_PLAYING && HasRelayPortalMutator())
		mChallenge->UpdateOpenPortals();
	if (mApp->mGameScene == SCENE_PLAYING && IsRelayZombossStage())
		UpdateRelayZomboss();
	mChallenge->Update();
	UpdateLevelEndSequence();
	mPrevMouseX = mApp->mWidgetManager->mLastMouseX;
	mPrevMouseY = mApp->mWidgetManager->mLastMouseY;
	}
	PVZ_PERF_UPDATE_END();
	PerfBenchP4::OnBoardUpdateEnd(*mApp, *this);
}

void Board::UpdateLayers()
{
	if (mWidgetManager)
	{
		mWidgetManager->MarkAllDirty();

		for (DialogList::iterator anIter = mApp->mDialogList.begin(); anIter != mApp->mDialogList.end(); ++anIter)
		{
			Dialog* aDialog = *anIter;
			mWidgetManager->BringToFront(aDialog);
			aDialog->MarkDirty();
		}
	}
}

bool Board::RowCanHaveZombies(int theRow)
{
	if (theRow < 0 || theRow >= MAX_GRID_SIZE_Y)
		return false;

	return (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_RESODDED && theRow <= 4) || mPlantRow[theRow] != PlantRowType::PLANTROW_DIRT;
}

int Board::GetIceZPos(int theRow)
{
	return MakeRenderOrder(RenderLayer::RENDER_LAYER_GROUND, theRow, 2);
}

namespace
{
constexpr int FriendlyIceFadeTicks = 50;
}

void Board::ClearFriendlyIce()
{
	mFriendlyIce = {};
	mIceBlasts = {};
	mFriendlyIceOrder = 0;
}

void Board::StartFriendlyIce(Projectile* theProjectile, float theStartX)
{
	auto& aRow = mFriendlyIce[theProjectile->mRow];
	auto* aSlot = &*std::ranges::min_element(aRow, [](const auto& a, const auto& b) {
		if (a.growing != b.growing)
			return !a.growing;
		return a.growing ? a.order < b.order : a.timer < b.timer;
	});
	*aSlot = {theStartX, theStartX, FriendlyIceLifetime, true,
		mProjectiles.DataArrayGetID(theProjectile), ++mFriendlyIceOrder};
}

void Board::ExtendFriendlyIce(Projectile* theProjectile)
{
	const auto anId = mProjectiles.DataArrayGetID(theProjectile);
	auto& aRow = mFriendlyIce[theProjectile->mRow];
	for (auto& aSegment : aRow)
		if (aSegment.growing && aSegment.ownerProjectileId == anId)
		{
			const float anEnd = std::min(theProjectile->mPosX, static_cast<float>(WIDE_BOARD_WIDTH));
			aSegment.endX = std::max(aSegment.endX, anEnd);
		}
}

void Board::UpdateFriendlyIce()
{
	for (auto& aRow : mFriendlyIce)
	{
		for (auto& aSegment : aRow)
		{
			if (aSegment.growing)
			{
				const Projectile* aProjectile = mProjectiles.DataArrayTryToGet(aSegment.ownerProjectileId);
				if (!aProjectile || aProjectile->mDead || !aProjectile->IsIceLance())
				{
					aSegment.growing = false;
					aSegment.ownerProjectileId = 0;
				}
			}
			else if (aSegment.timer > 0)
				--aSegment.timer;
		}
	}
	for (auto& anEffect : mIceBlasts)
		if (anEffect.timer > 0)
			--anEffect.timer;
}

bool Board::HasFriendlyIceAt(int theRow, float theX) const
{
	if (theRow < 0 || theRow >= MAX_GRID_SIZE_Y)
		return false;
	return std::ranges::any_of(mFriendlyIce[theRow], [theX](const auto& aSegment) {
		return aSegment.timer > 0 && aSegment.startX < aSegment.endX &&
			aSegment.startX <= theX && theX <= aSegment.endX;
	});
}

void Board::DrawFriendlyIce(Graphics* g, int theRow)
{
	DrawFriendlyIce(g, mFriendlyIce[theRow], GetPosYBasedOnRow(440.0f, theRow), StageHasRoof());
}

void Board::DrawFriendlyIce(Graphics* g, std::span<const FriendlyIceSegment> theSegments, float theGroundY, bool theRoof)
{
	std::array<int, 2 * FriendlyIceSegmentsPerRow> aBoundaries{};
	int aCount = 0;
	for (const auto& aSegment : theSegments)
	{
		if (aSegment.timer > 0 && aSegment.startX != aSegment.endX)
		{
			const auto [aStart, anEnd] = std::minmax(aSegment.startX, aSegment.endX);
			aBoundaries[aCount++] = static_cast<int>(std::floor(aStart));
			aBoundaries[aCount++] = static_cast<int>(std::ceil(anEnd));
		}
	}
	if (aCount == 0 || !IMAGE_ICE || IMAGE_ICE->GetWidth() <= 0)
		return;
	std::sort(aBoundaries.begin(), aBoundaries.begin() + aCount);

	const auto aRowY = [theGroundY, theRoof](float x) {
		return static_cast<int>(theGroundY + (theRoof && x < 440.0f ? (440.0f - x) * 0.25f : 0.0f));
	};

	// Disjoint slices of the merged union use the strongest covering segment's opacity.
	const int aTileWidth = IMAGE_ICE->GetWidth();
	const int aTileHeight = IMAGE_ICE->GetHeight();
	for (int i = 1; i < aCount; ++i)
	{
		const int aLeft = aBoundaries[i - 1];
		const int aRight = aBoundaries[i];
		if (aLeft == aRight)
			continue;
		int anAlpha = 0;
		for (const auto& aSegment : theSegments)
		{
			if (aSegment.timer > 0 && aSegment.startX != aSegment.endX &&
				std::min(aSegment.startX, aSegment.endX) < aRight &&
				std::max(aSegment.startX, aSegment.endX) > aLeft)
				anAlpha = std::max(anAlpha, 165 * std::min(aSegment.timer, FriendlyIceFadeTicks) / FriendlyIceFadeTicks);
		}
		if (anAlpha == 0)
			continue;
		Graphics aIce(*g);
		aIce.SetColorizeImages(true);
		aIce.SetColor(Color(135, 227, 255, anAlpha));
		for (int x = aLeft; x < aRight;)
		{
			const int aTextureX = (x % aTileWidth + aTileWidth) % aTileWidth;
			int aWidth = std::min(aRight - x, aTileWidth - aTextureX);
			if (theRoof && x < 440)
				aWidth = std::min({aWidth, 4, 440 - x});
			const int y = aRowY(static_cast<float>(x)) + 20;
			aIce.DrawImage(IMAGE_ICE, Rect(x, y, aWidth, aTileHeight), Rect(aTextureX, 0, aWidth, aTileHeight));
			x += aWidth;
		}
	}

	Graphics aFrost(*g);
	aFrost.SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
	aFrost.SetColor(Color(220, 252, 255, 200));
	for (const auto& aSegment : theSegments)
		if (aSegment.growing && aSegment.timer > 0 && aSegment.startX != aSegment.endX)
		{
			const int x = static_cast<int>(aSegment.endX);
			const int y = aRowY(aSegment.endX) + 40;
			aFrost.DrawLineAA(x - 5, y - 5, x, y + 23);
		}
}

void Board::AddIceBlast(float theX, float theY, int theRow)
{
	auto* aSlot = &*std::ranges::min_element(mIceBlasts, {}, &IceBlastEffect::timer);
	*aSlot = {theX, theY, IceBlastLifetime};
	if (RelaySyncV2::IsSyncV2CaptureActive())
		RelaySyncV2::TapBoardIceBlast(*this, theX, theY);
	const int anOrder = MakeRenderOrder(RENDER_LAYER_PARTICLE, theRow, 3);
	mApp->AddPvzpParticle(theX - 12.0f, theY, anOrder, PARTICLE_ICE_TRAP_RELEASE);
	mApp->AddPvzpParticle(theX + 12.0f, theY, anOrder, PARTICLE_ICE_TRAP_RELEASE);
}

void Board::DrawIceBlasts(Graphics* g)
{
	DrawIceBlasts(g, mIceBlasts);
}

void Board::DrawIceBlasts(Graphics* g, std::span<const IceBlastEffect> theEffects)
{
	Graphics aRing(*g);
	aRing.SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
	for (const auto& anEffect : theEffects)
	{
		if (anEffect.timer <= 0)
			continue;
		const float aProgress = 1.0f - static_cast<float>(anEffect.timer) / IceBlastLifetime;
		const float aRadiusX = std::lerp(18.0f, Projectile::IceLanceBlastRadius, aProgress);
		const float aRadiusY = std::lerp(12.0f, 38.0f, aProgress);
		const int anAlpha = static_cast<int>(210.0f * (1.0f - aProgress));
		aRing.SetColor(Color(112, 217, 255, anAlpha));
		Point aPrevious(static_cast<int>(anEffect.x + aRadiusX), static_cast<int>(anEffect.y));
		for (int i = 1; i <= 24; ++i)
		{
			const float anAngle = i * 2.0f * PI / 24;
			const Point aPoint(static_cast<int>(anEffect.x + aRadiusX * std::cos(anAngle)),
				static_cast<int>(anEffect.y + aRadiusY * std::sin(anAngle)));
			aRing.DrawLineAA(aPrevious.mX, aPrevious.mY, aPoint.mX, aPoint.mY);
			aPrevious = aPoint;
		}
		if (anEffect.timer > IceBlastLifetime - 10)
		{
			const int x = static_cast<int>(anEffect.x), y = static_cast<int>(anEffect.y);
			aRing.SetColor(Color(240, 252, 255, anAlpha));
			aRing.FillRect(x - 3, y - 3, 7, 7);
			for (int i = 0; i < 8; ++i)
			{
				const float anAngle = i * PI / 4;
				const float dx = std::cos(anAngle), dy = std::sin(anAngle);
				aRing.DrawLineAA(x + static_cast<int>(dx * 8), y + static_cast<int>(dy * 6),
					x + static_cast<int>(dx * 25), y + static_cast<int>(dy * 17));
			}
		}
	}
}

void Board::DrawIce(Graphics* g, int theGridY)
{
	int aMeltedMask = mMeltedIceColumns[theGridY];
	if (mHasWaterwayMap)
		for (int aCol = 0; aCol < MAX_GRID_SIZE_X; ++aCol)
			if (IsPoolSquare(aCol, theGridY))
				aMeltedMask |= 1 << aCol;
	if (aMeltedMask == 0)
	{
		DrawIceStrip(g, theGridY);
		return;
	}

	int aLeft = 0;
	for (int aCol = 0; aCol < MAX_GRID_SIZE_X; ++aCol)
	{
		if ((aMeltedMask & (1 << aCol)) == 0)
			continue;
		const int aRight = GridToPixelX(aCol, theGridY);
		if (aRight > aLeft)
		{
			Graphics aStrip(*g);
			aStrip.ClipRect(aLeft, 0, aRight - aLeft, BOARD_HEIGHT);
			DrawIceStrip(&aStrip, theGridY);
		}
		aLeft = aRight + LAWN_TILE_WIDTH;
	}
	if (aLeft < BOARD_WIDTH && (aMeltedMask & (1 << (MAX_GRID_SIZE_X - 1))) == 0)
	{
		Graphics aStrip(*g);
		aStrip.ClipRect(aLeft, 0, BOARD_WIDTH - aLeft, BOARD_HEIGHT);
		DrawIceStrip(&aStrip, theGridY);
	}
}

void Board::DrawIceStrip(Graphics* g, int theGridY)
{
	int aPosY = GridToPixelY(8, theGridY) + 20;
	int aHeight = Sexy::IMAGE_ICE->GetHeight();
	int aWidth = Sexy::IMAGE_ICE->GetWidth();
	int anAlpha = 255 * std::min(mIceTimer[theGridY], 10) / 10;
	if (anAlpha < 255)
	{
		g->SetColorizeImages(true);
		g->SetColor(Color(255, 255, 255, anAlpha));
	}

	int aBeginningX = mIceMinX[theGridY] + 13, aDeltaX;
	for (int aPosX = aBeginningX; aPosX < BOARD_WIDTH; aPosX += aDeltaX)
	{
		if (aPosX == aBeginningX)
		{
			aDeltaX = (BOARD_WIDTH - aBeginningX) % aWidth;
			if (!aDeltaX) aDeltaX = aWidth;
		}
		else aDeltaX = aWidth;
		Rect aRepeatSrcRect(aWidth - aDeltaX, 0, aDeltaX, aHeight);
		Rect aRepeatDstRect(aPosX, aPosY, aDeltaX, aHeight);
		g->DrawImage(Sexy::IMAGE_ICE, aRepeatDstRect, aRepeatSrcRect);
	}
	g->DrawImage(Sexy::IMAGE_ICE_CAP, mIceMinX[theGridY], aPosY);
	g->SetColorizeImages(false);
}

static MapTheme EffectiveBoardMapTheme(const Board& board)
{
	const bool allowCustom = board.mApp && (board.mApp->IsRelayRoomMatch() || board.mApp->mAugmentTestActive);
	return MapThemeManager::EffectiveTheme(board.mBackground, allowCustom);
}

void Board::DrawBackdrop(Graphics* g)
{
	Image* aBgImage = nullptr;
	switch (mBackground)
	{
	case BackgroundType::BACKGROUND_1_DAY:				aBgImage = Sexy::IMAGE_BACKGROUND1;						break;
	case BackgroundType::BACKGROUND_2_NIGHT:			aBgImage = Sexy::IMAGE_BACKGROUND2;						break;
	case BackgroundType::BACKGROUND_3_POOL:				aBgImage = Sexy::IMAGE_BACKGROUND3;						break;
	case BackgroundType::BACKGROUND_4_FOG:				aBgImage = Sexy::IMAGE_BACKGROUND4;						break;
	case BackgroundType::BACKGROUND_5_ROOF:				aBgImage = Sexy::IMAGE_BACKGROUND5;						break;
	case BackgroundType::BACKGROUND_6_BOSS:				aBgImage = Sexy::IMAGE_BACKGROUND6BOSS;					break;
	case BackgroundType::BACKGROUND_MUSHROOM_GARDEN:	aBgImage = Sexy::IMAGE_BACKGROUND_MUSHROOMGARDEN;		break;
	case BackgroundType::BACKGROUND_GREENHOUSE:			aBgImage = Sexy::IMAGE_BACKGROUND_GREENHOUSE;			break;
	case BackgroundType::BACKGROUND_ZOMBIQUARIUM:		aBgImage = Sexy::IMAGE_AQUARIUM1;						break;
	case BackgroundType::BACKGROUND_TREEOFWISDOM:		aBgImage = nullptr;										break;
	default:											PVZP_ASSERT(false);											break;
	}

	const MapTheme aMapTheme = EffectiveBoardMapTheme(*this);
	bool aCustomBackdropDrawn = false;
	if (mLevel == 1 && mApp->IsFirstTimeAdventureMode())
	{
		g->DrawImage(Sexy::IMAGE_BACKGROUND1UNSODDED, -BOARD_OFFSET, 0);
		int aWidth = PvzpAnimateCurve(0, 1000, mSodPosition, 0, Sexy::IMAGE_SOD1ROW->GetWidth(), PvzpCurves::CURVE_LINEAR);
		Rect aSrcRect(0, 0, aWidth, Sexy::IMAGE_SOD1ROW->GetHeight());
		g->DrawImage(Sexy::IMAGE_SOD1ROW, 239 - BOARD_OFFSET, 265, aSrcRect);
	}
	else if (((mLevel == 2 || mLevel == 3) && mApp->IsFirstTimeAdventureMode()) || mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_RESODDED)
	{
		g->DrawImage(Sexy::IMAGE_BACKGROUND1UNSODDED, -BOARD_OFFSET, 0);
		g->DrawImage(Sexy::IMAGE_SOD1ROW, 239 - BOARD_OFFSET, 265);
		int aWidth = PvzpAnimateCurve(0, 1000, mSodPosition, 0, Sexy::IMAGE_SOD3ROW->GetWidth(), PvzpCurves::CURVE_LINEAR);
		Rect aSrcRect(0, 0, aWidth, Sexy::IMAGE_SOD3ROW->GetHeight());
		g->DrawImage(Sexy::IMAGE_SOD3ROW, 235 - BOARD_OFFSET, 149, aSrcRect);
	}
	else if (mLevel == 4 && mApp->IsFirstTimeAdventureMode())
	{
		g->DrawImage(Sexy::IMAGE_BACKGROUND1UNSODDED, -BOARD_OFFSET, 0);
		g->DrawImage(Sexy::IMAGE_SOD3ROW, 235 - BOARD_OFFSET, 149);
		int aWidth = PvzpAnimateCurve(0, 1000, mSodPosition, 0, 773, PvzpCurves::CURVE_LINEAR);
		Rect aSrcRect(232, 0, aWidth, Sexy::IMAGE_BACKGROUND1->GetHeight());
		g->DrawImage(Sexy::IMAGE_BACKGROUND1, 232 - BOARD_OFFSET, 0, aSrcRect);
	}
	else if (aBgImage)
	{
		if (aBgImage == Sexy::IMAGE_BACKGROUND_MUSHROOMGARDEN || aBgImage == Sexy::IMAGE_BACKGROUND_GREENHOUSE || aBgImage == Sexy::IMAGE_AQUARIUM1)
		{
			g->DrawImage(aBgImage, 0, 0);
		}
		else if (MapThemeManager::DrawBackdrop(g, mBackground, aMapTheme))
		{
			aCustomBackdropDrawn = true;
		}
		else
		{
			g->DrawImage(aBgImage, -BOARD_OFFSET, 0);
		}
	}

	if (mApp->mGameScene == GameScenes::SCENE_ZOMBIES_WON)
	{
		DrawHouseDoorBottom(g);
	}
	if (StageHasPool())
	{
		if (HasFrozenPool())
			WeatherVfx::DrawFrozenPool(*g, StageIsNight(), HasFullPool());
		else
			mApp->mPoolEffect->PoolEffectDraw(g, StageIsNight(), mApp->mPoolEffect->mPoolCounter, HasFullPool());
	}
	if (mTutorialState == TutorialState::TUTORIAL_LEVEL_1_PLANT_PEASHOOTER)
	{
		Graphics aClipG(*g);
		aClipG.SetColorizeImages(true);
		aClipG.SetColor(GetFlashingColor(mMainCounter, 75));
		aClipG.DrawImage(Sexy::IMAGE_SOD1ROW, 239 - BOARD_OFFSET, 265);
		aClipG.SetColorizeImages(false);
	}
	mChallenge->DrawBackdrop(g);
	if (HasSnowSkating() && !IsRelayScorePrep() && !Weather::Enabled(*this))
	{
		const bool aLegacyFullLightmap = mApp &&
			mApp->mClientSettings.mLightingMode == ClientSettings::LightingMode::Full &&
			!mApp->mClientSettings.mReduceHighWaveEffects && !StageHasFog() && !HasLightningNight();
		LawnEnvironment::DrawSnowGround(g, StageIsNight() || StageHasFog(), StageHasPool(), SnowVisual(),
			HasFullPool(), aLegacyFullLightmap, true);
	}
	if (mHasWaterwayMap)
		mApp->mPoolEffect->DrawWaterway(g, *this);
	if (HasWaterwayTracks())
		DrawWaterwayTracks(g);
	if (!mPotatoScorchFields.empty())
		DrawPotatoScorchFields(g, mPotatoScorchFields, StageHasPool(), StageHasRoof());
	if (!aCustomBackdropDrawn && mApp->mGameScene == GameScenes::SCENE_LEVEL_INTRO && StageHasGraveStones())
	{
		g->DrawImage(Sexy::IMAGE_NIGHT_GRAVE_GRAPHIC, 1092, 40);
	}
}

bool RenderItemSortFunc(const RenderItem& theItem1, const RenderItem& theItem2)
{
	if (theItem1.mZPos == theItem2.mZPos)
	{
		return theItem1.mGameObject < theItem2.mGameObject;
	}

	return theItem1.mZPos < theItem2.mZPos;
}

void Board::AddBossRenderItem(std::vector<RenderItem>& theRenderList, Zombie* theBossZombie)
{
	int aBackLegRow = 1;
	int aFrontLegRow = 3;
	int aBackArmRow = 4;
	if (theBossZombie->IsDeadOrDying())
	{
		aBackArmRow = 1;
	}
	else if (theBossZombie->mZombiePhase == ZombiePhase::PHASE_BOSS_STOMPING)
	{
		Reanimation* aBossReanim = mApp->ReanimationTryToGet(theBossZombie->mBodyReanimID);
		if (aBossReanim->mAnimTime > 0.25f && aBossReanim->mAnimTime < 0.75f)
		{
			if (theBossZombie->mTargetRow == 1)
			{
				aBackLegRow = 2;
			}
			else if (theBossZombie->mTargetRow == 3)
			{
				aFrontLegRow = 4;
			}
		}
	}

	RenderItem* aItem = &theRenderList.emplace_back();
	aItem->mRenderObjectType = RenderObjectType::RENDER_ITEM_BOSS_PART;
	aItem->mZPos = MakeRenderOrder(RenderLayer::RENDER_LAYER_BOSS, aBackLegRow, 2);
	aItem->mBossPart = BossPart::BOSS_PART_BACK_LEG;
	aItem = &theRenderList.emplace_back();
	aItem->mRenderObjectType = RenderObjectType::RENDER_ITEM_BOSS_PART;
	aItem->mZPos = MakeRenderOrder(RenderLayer::RENDER_LAYER_BOSS, aFrontLegRow, 2);
	aItem->mBossPart = BossPart::BOSS_PART_FRONT_LEG;
	aItem = &theRenderList.emplace_back();
	aItem->mRenderObjectType = RenderObjectType::RENDER_ITEM_BOSS_PART;
	aItem->mZPos = MakeRenderOrder(RenderLayer::RENDER_LAYER_BOSS, 4, 2);
	aItem->mBossPart = BossPart::BOSS_PART_MAIN;
	aItem = &theRenderList.emplace_back();
	aItem->mRenderObjectType = RenderObjectType::RENDER_ITEM_BOSS_PART;
	aItem->mZPos = MakeRenderOrder(RenderLayer::RENDER_LAYER_BOSS, aBackArmRow, 3);
	aItem->mBossPart = BossPart::BOSS_PART_BACK_ARM;

	Reanimation* aBallReanim = nullptr;
	for (const auto& aBall : theBossZombie->mBossFireballs)
	{
		if (Reanimation* aCandidate = mApp->ReanimationTryToGet(aBall.reanimId))
		{
			aBallReanim = aCandidate;
			break;
		}
	}
	if (aBallReanim)
	{
		RenderItem* aItem = &theRenderList.emplace_back();
		aItem->mRenderObjectType = RenderObjectType::RENDER_ITEM_BOSS_PART;
		aItem->mZPos = aBallReanim->mRenderOrder;
		aItem->mBossPart = BossPart::BOSS_PART_FIREBALL;
	}
}

/*
[[maybe_unused]]
static inline void AddGameObjectRenderItem(std::vector<RenderItem>& theRenderList, RenderObjectType theRenderObjectType, GameObject* theGameObject)
{
	RenderItem& aRenderItem = theRenderList.emplace_back();
	aRenderItem.mRenderObjectType = theRenderObjectType;
	aRenderItem.mZPos = theGameObject->mRenderOrder;
	aRenderItem.mGameObject = theGameObject;
}
*/

static inline void AddGameObjectRenderItemCursorPreview(std::vector<RenderItem>& theRenderList, RenderObjectType theRenderObjectType, GameObject* theGameObject)
{
	RenderItem& aRenderItem = theRenderList.emplace_back();
	aRenderItem.mRenderObjectType = theRenderObjectType;
	aRenderItem.mZPos = theGameObject->mRenderOrder;
	aRenderItem.mGameObject = theGameObject;
	aRenderItem.mCursorPreview = (CursorPreview*)theGameObject;

}

static inline void AddGameObjectRenderItemPlant(std::vector<RenderItem>& theRenderList, RenderObjectType theRenderObjectType, GameObject* theGameObject)
{
	RenderItem& aRenderItem = theRenderList.emplace_back();
	aRenderItem.mRenderObjectType = theRenderObjectType;
	aRenderItem.mZPos = theGameObject->mRenderOrder;
	aRenderItem.mGameObject = theGameObject;
	aRenderItem.mPlant = (Plant*)theGameObject;

}

static inline void AddGameObjectRenderItemZombie(std::vector<RenderItem>& theRenderList, RenderObjectType theRenderObjectType, GameObject* theGameObject)
{
	RenderItem& aRenderItem = theRenderList.emplace_back();
	aRenderItem.mRenderObjectType = theRenderObjectType;
	aRenderItem.mZPos = theGameObject->mRenderOrder;
	aRenderItem.mGameObject = theGameObject;
	aRenderItem.mZombie = (Zombie*)theGameObject;
}

static inline void AddGameObjectRenderItemProjectile(std::vector<RenderItem>& theRenderList, RenderObjectType theRenderObjectType, GameObject* theGameObject)
{
	RenderItem& aRenderItem = theRenderList.emplace_back();
	aRenderItem.mRenderObjectType = theRenderObjectType;
	aRenderItem.mZPos = theGameObject->mRenderOrder;
	aRenderItem.mGameObject = theGameObject;
	aRenderItem.mProjectile = (Projectile*)theGameObject;
}

static inline void AddGameObjectRenderItemCoin(std::vector<RenderItem>& theRenderList, RenderObjectType theRenderObjectType, GameObject* theGameObject)
{
	RenderItem& aRenderItem = theRenderList.emplace_back();
	aRenderItem.mRenderObjectType = theRenderObjectType;
	aRenderItem.mZPos = theGameObject->mRenderOrder;
	aRenderItem.mGameObject = theGameObject;
	aRenderItem.mCoin = (Coin*)theGameObject;
}

static inline void AddUIRenderItem(std::vector<RenderItem>& theRenderList, RenderObjectType theRenderObjectType, int thePosZ)
{
	RenderItem& aRenderItem = theRenderList.emplace_back();
	aRenderItem.mRenderObjectType = theRenderObjectType;
	aRenderItem.mZPos = thePosZ;
	aRenderItem.mGameObject = nullptr;
}

void Board::DrawPlantingStars(Graphics* g) const
{
	DrawPlantingStars(g, mPlantingStars, mEffectCounter);
}

void Board::DrawPlantingStars(Graphics* g, std::span<const PlantingStars> stars, uint32_t tick)
{
	Graphics aGraphics(*g);
	for (const PlantingStars& aBurst : stars)
	{
		const float aProgress = static_cast<float>(tick - aBurst.mStartTick) / PLANTING_STAR_DURATION;
		const float aRise = aProgress * (2.0f - aProgress);
		const int anAlpha = static_cast<int>(255.0f * std::clamp((1.0f - aProgress) / 0.65f, 0.0f, 1.0f));
		for (int i = 0; i < aBurst.mCount; ++i)
		{
			const float aSide = i - (aBurst.mCount - 1) * 0.5f;
			const int x = aBurst.mX + static_cast<int>(std::lround(aSide * (15.0f + 6.0f * aRise)));
			const int y = aBurst.mY - static_cast<int>(std::lround(24.0f * aRise - 3.0f * std::abs(aSide)));
			const Point aStar[] = {
				{x, y - 7}, {x + 2, y - 2}, {x + 7, y - 2}, {x + 4, y + 1},
				{x + 5, y + 6}, {x, y + 3}, {x - 5, y + 6}, {x - 4, y + 1},
				{x - 7, y - 2}, {x - 2, y - 2}
			};
			aGraphics.SetColor(Color(255, 211, 77, anAlpha));
			aGraphics.PolyFill(aStar, std::size(aStar));
			aGraphics.SetColor(Color(132, 76, 27, anAlpha));
			for (size_t j = 0; j < std::size(aStar); ++j)
			{
				const Point& aStart = aStar[j];
				const Point& anEnd = aStar[(j + 1) % std::size(aStar)];
				aGraphics.DrawLine(aStart.mX, aStart.mY, anEnd.mX, anEnd.mY);
			}
		}
	}
}

int PeaShockwave::DrawRadius(uint32_t theTick) const
{
	const uint32_t anAge = theTick - startTick;
	if (radius == 0 || anAge >= Duration)
		return 0;
	return std::max(1, radius * static_cast<int>(anAge + 1) / static_cast<int>(Duration));
}

Color PeaShockwave::DrawColor(uint32_t theTick) const
{
	const int anAge = static_cast<int>(theTick - startTick);
	return Color(color.mRed, color.mGreen, color.mBlue, 235 - 8 * anAge);
}

void PeaShockwave::Draw(Graphics* g, int theX, int theY, int theRadius, const Color& theColor)
{
	// Fixed points trace the damage radius without per-frame allocations.
	static const Point aRing[] = {{100, 0}, {92, 38}, {71, 71}, {38, 92}, {0, 100}, {-38, 92},
		{-71, 71}, {-92, 38}, {-100, 0}, {-92, -38}, {-71, -71}, {-38, -92},
		{0, -100}, {38, -92}, {71, -71}, {92, -38}};
	Graphics aGlow(*g);
	aGlow.SetColor(theColor);
	Point aPrevious = aRing[std::size(aRing) - 1];
	for (const Point& aPoint : aRing)
	{
		const int x1 = theX + aPrevious.mX * theRadius / 100;
		const int y1 = theY + aPrevious.mY * theRadius / 100;
		const int x2 = theX + aPoint.mX * theRadius / 100;
		const int y2 = theY + aPoint.mY * theRadius / 100;
		aGlow.DrawLineAA(x1, y1, x2, y2);
		aGlow.DrawLineAA(x1, y1 + 1, x2, y2 + 1);
		aPrevious = aPoint;
	}
}

bool RockChip::Pose(uint32_t tick, float& px, float& py, float& angle, Color& tint) const
{
	const auto age = tick - born;
	if (!lift || age >= 32) return false;
	const float t = static_cast<float>(age);
	px = x + vx * t;
	py = y + (t < 21 ? t * (1.5f - lift * (21 - t)) : 31.5f - 0.28f * (t - 21) * (32 - t));
	angle = vx * t * 0.08f;
	tint = Color(255, 255, 255, std::min(255, 16 * (32 - static_cast<int>(age))));
	return true;
}

void Board::AddRockChips(float x, float y)
{
	const int count = RandRangeInt(3, 5);
	for (int i = 0; i < count; ++i)
	{
		const float vx = (i % 2 ? -1 : 1) * RandRangeFloat(0.5f, 1.8f);
		mRockChips[mNextRockChip] = {x, y, vx, RandRangeFloat(0.15f, 0.28f), mMainCounter};
		mNextRockChip = (mNextRockChip + 1) % mRockChips.size();
	}
}

void Board::AddPeaShockwave(int theX, int theY, int theRadius, const Color& theColor)
{
	mPeaShockwaves[mNextPeaShockwave] = {theX, theY, theRadius, mMainCounter, theColor};
	mNextPeaShockwave = (mNextPeaShockwave + 1) % mPeaShockwaves.size();
}

void Board::DrawGameObjects(Graphics* g, Graphics* theHud, bool thePanoramic)
{
#if PVZ_PERF_PROBE
	std::optional<Sexy::PerfProbe::ScopedTimer> aCollectSortTimer(std::in_place, Sexy::PerfProbe::State().curFrame.collectSortNs);
#endif
	mBattleLighting.Reset();
	auto& aRenderList = mRenderItems;
	aRenderList.clear();
	aRenderList.reserve(2048);
	const bool aReduceEffects = mApp->mClientSettings.mReduceHighWaveEffects;
	int aPeaSpritesLeft = aReduceEffects
		? (Projectile::GroundPeaFrameSpriteLimit / 3)
		: Projectile::GroundPeaFrameSpriteLimit;

	const int aDarkAlpha = RelayLightningDarkAlpha();
	const bool aIsLightning = aDarkAlpha >= 0;
	const bool aIsTimeStop = mTimeStopCounter > 0;
	float aFadeAlpha = 1.0f;
	if (mBoardFadeOutCounter >= 0 && !IsSurvivalStageWithRepick())
	{
		const int aFadeOverlay = PvzpAnimateCurve(200, 0, mBoardFadeOutCounter, 0, 255, PvzpCurves::CURVE_LINEAR);
		aFadeAlpha = std::clamp(1.0f - static_cast<float>(aFadeOverlay) / 255.0f, 0.0f, 1.0f);
	}
	const bool aLightingActive =
		mApp->mClientSettings.IsLightingEnabled() &&
		mApp->mGameScene == GameScenes::SCENE_PLAYING &&
		!HasLevelAwardDropped() &&
		mApp->mGameMode != GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN &&
		mApp->mGameMode != GameMode::GAMEMODE_TREE_OF_WISDOM &&
		mApp->mGameMode != GameMode::GAMEMODE_CHALLENGE_ZOMBIQUARIUM &&
		!(mApp->IsRelayRoomMatch() && mApp->mRelay->GetRoom().finish != RelayClient::FinishKind::None);
	const bool aIsFullyDark = aIsLightning && aDarkAlpha == LawnEnvironment::LightningDarkAlpha;
	const bool aFullRequested = mApp->mClientSettings.mLightingMode == ClientSettings::LightingMode::Full;
	const bool aUseFullLightmap = aLightingActive && !StageHasFog() &&
		BattleLightingFrame::ShouldUseLightmap(aFullRequested, aReduceEffects, mBackground, aIsLightning, aIsFullyDark, aIsTimeStop, aFadeAlpha);
	const uint8_t aLightingMapTheme = MapThemeManager::ToUint8(EffectiveBoardMapTheme(*this));
	const float aSceneGlowScale = aLightingActive
		? BattleLightingFrame::SceneGlowScale(mBackground, aIsLightning, aIsFullyDark, aIsTimeStop, aFadeAlpha)
		: 0.0f;
	const bool aCollectGlows = aSceneGlowScale > 0.0f;
	const uint8_t aMinLightPriority = BattleLightingFrame::MinPriorityForEffects(aReduceEffects);
	if (aCollectGlows)
		mBattleLighting.SetVisibleBoundsFromGraphics(g);

	for (const auto& layer : mBurnAshLayers)
		AddGameObjectRenderItemPlant(aRenderList, RENDER_ITEM_PLANT, layer.get());

	{
		for (Plant* aPlant : mPlants)
		{
			if (aPlant->mDead)
				continue;
			if (aPlant->mOnBungeeState == PlantOnBungeeState::NOT_ON_BUNGEE)
			{
				AddGameObjectRenderItemPlant(aRenderList, RenderObjectType::RENDER_ITEM_PLANT, aPlant);

				if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN && aPlant->mPottedPlantIndex != -1)
				{
					RenderItem& aRenderItem = aRenderList.emplace_back();
					aRenderItem.mRenderObjectType = RenderObjectType::RENDER_ITEM_PLANT_OVERLAY;
					aRenderItem.mZPos = MakeRenderOrder(RenderLayer::RENDER_LAYER_PARTICLE, 0, mY);
					aRenderItem.mPlant = aPlant;
				}

				if ((aPlant->mSeedType == SeedType::SEED_MAGNETSHROOM || aPlant->mSeedType == SeedType::SEED_GOLD_MAGNET) && aPlant->DrawMagnetItemsOnTop())
				{
					RenderItem& aRenderItem = aRenderList.emplace_back();
					aRenderItem.mRenderObjectType = RenderObjectType::RENDER_ITEM_PLANT_MAGNET_ITEMS;
					aRenderItem.mZPos = MakeRenderOrder(RenderLayer::RENDER_LAYER_TOP, 0, -1);
					aRenderItem.mPlant = aPlant;
				}
			}
		}
	}
	{
		for (Coin* aCoin : mCoins)
		{
			if (aCoin->mDead)
				continue;
			AddGameObjectRenderItemCoin(aRenderList, RenderObjectType::RENDER_ITEM_COIN, aCoin);
			// Keep all Coin entities (sun, money, dropped cards, presents, chocolate, etc.)
			// strictly above DrawFog (500000) and Storm (500003) / Lightning darkness,
			// and strictly below TOP_UI (700000), held cursor, and modal overlays.
			aRenderList.back().mZPos = MakeRenderOrder(RenderLayer::RENDER_LAYER_COIN_BANK, 0,
				aCoin->mIsBeingCollected ? 2 : 1);
		}
	}
	{
		for (Zombie* aZombie : mZombies)
		{
			if (aZombie->mDead)
				continue;
			if (aZombie->IsVaseDropTarget())
				continue;
			if (aZombie->mZombieType == ZombieType::ZOMBIE_BOSS)
			{
				AddBossRenderItem(aRenderList, aZombie);
			}
			else
			{
				AddGameObjectRenderItemZombie(aRenderList, RenderObjectType::RENDER_ITEM_ZOMBIE, aZombie);

				if (aZombie->HasShadow())
				{
					RenderItem& aRenderItem = aRenderList.emplace_back();
					aRenderItem.mRenderObjectType = RenderObjectType::RENDER_ITEM_ZOMBIE_SHADOW;
					aRenderItem.mZPos = MakeRenderOrder(RenderLayer::RENDER_LAYER_GROUND, aZombie->mRow, 3);
					aRenderItem.mZombie = aZombie;
				}

				if (aZombie->mZombieType == ZombieType::ZOMBIE_BUNGEE)
				{
					RenderItem& aRenderItem = aRenderList.emplace_back();
					aRenderItem.mRenderObjectType = RenderObjectType::RENDER_ITEM_ZOMBIE_BUNGEE_TARGET;
					aRenderItem.mZPos = MakeRenderOrder(RenderLayer::RENDER_LAYER_PROJECTILE, aZombie->mRow, 1);
					aRenderItem.mZombie = aZombie;
				}
			}
		}
	}
	{
		for (Projectile* aProjectile : mProjectiles)
		{
			if (aProjectile->mDead)
				continue;
			AddGameObjectRenderItemProjectile(aRenderList, RenderObjectType::RENDER_ITEM_PROJECTILE, aProjectile);

			if ((StageHasPool() || HasFullPool()) && !HasFrozenPool() &&
				PlantProjectionScene::ShotOverWater(aProjectile->mProjectileType, aProjectile->mPosX, aProjectile->mShadowY, HasFullPool()))
				continue;
			if (MeteorShowerSideTable::ShouldSkipShadowAndLight(this, aProjectile, aReduceEffects))
				continue;
			if (aReduceEffects &&
				aProjectile->mProjectileType != ProjectileType::PROJECTILE_COBBIG &&
				aProjectile->mProjectileType != ProjectileType::PROJECTILE_MELON &&
				aProjectile->mProjectileType != ProjectileType::PROJECTILE_WINTERMELON)
				continue;

			RenderItem& aRenderItem = aRenderList.emplace_back();
			aRenderItem.mRenderObjectType = RenderObjectType::RENDER_ITEM_PROJECTILE_SHADOW;
			aRenderItem.mZPos = MakeRenderOrder(RenderLayer::RENDER_LAYER_GROUND, aProjectile->mRow, 3);
			aRenderItem.mProjectile = aProjectile;
		}
	}
	{
		for (LawnMower* aLawnMower : mLawnMowers)
		{
			if (aLawnMower->mDead)
				continue;
			RenderItem& aRenderItem = aRenderList.emplace_back();
			aRenderItem.mRenderObjectType = RenderObjectType::RENDER_ITEM_MOWER;
			aRenderItem.mZPos = aLawnMower->mRenderOrder;
			aRenderItem.mMower = aLawnMower;
		}
	}
	{
		for (PvzpParticleSystem* aParticle : mApp->mEffectSystem->mParticleHolder->mParticleSystems)
		{
			// The native lantern emits two spinning rings above fog. Use the radial light exclusively.
			if (aCollectGlows && aParticle->mEffectType == PARTICLE_LANTERN_SHINE)
				continue;
			if (aParticle->mDead || (HasFrozenPool() && aParticle->mEffectType == PARTICLE_POOL_SPARKLY))
				continue;
			if (!aParticle->mIsAttachment)
			{
				RenderItem& aRenderItem = aRenderList.emplace_back();
				aRenderItem.mRenderObjectType = RenderObjectType::RENDER_ITEM_PARTICLE;
				aRenderItem.mZPos = aParticle->mRenderOrder;
				aRenderItem.mParticleSytem = aParticle;
			}
		}
	}
	{
		for (Reanimation* aReanimation : mApp->mEffectSystem->mReanimationHolder->mReanimations)
		{
			if (aReanimation->mDead)
				continue;
			if (!aReanimation->mIsAttachment)
			{
				RenderItem& aRenderItem = aRenderList.emplace_back();
				aRenderItem.mRenderObjectType = RenderObjectType::RENDER_ITEM_REANIMATION;
				aRenderItem.mZPos = aReanimation->mRenderOrder;
				aRenderItem.mReanimation = aReanimation;
			}
		}
	}
	{
		for (GridItem* aGridItem : mGridItems)
		{
			if (aGridItem->mDead)
				continue;
			RenderItem& aRenderItem = aRenderList.emplace_back();
			aRenderItem.mRenderObjectType = RenderObjectType::RENDER_ITEM_GRID_ITEM;
			aRenderItem.mZPos = aGridItem->mRenderOrder;
			aRenderItem.mGridItem = aGridItem;

			if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN && aGridItem->mGridItemType == GridItemType::GRIDITEM_STINKY)
			{
				RenderItem& aRenderItem = aRenderList.emplace_back();
				aRenderItem.mRenderObjectType = RenderObjectType::RENDER_ITEM_GRID_ITEM_OVERLAY;
				aRenderItem.mZPos = MakeRenderOrder(RenderLayer::RENDER_LAYER_PARTICLE, 0, aGridItem->mPosY - 30.0f);
				aRenderItem.mGridItem = aGridItem;
			}
		}
	}
	for (int i = 0; i < MAX_GRID_SIZE_Y; i++)
	{
		if (mIceTimer[i] || std::ranges::any_of(mFriendlyIce[i], &FriendlyIceSegment::timer))
		{
			RenderItem& aRenderItem = aRenderList.emplace_back();
			aRenderItem.mRenderObjectType = RenderObjectType::RENDER_ITEM_ICE;
			aRenderItem.mBoardGridY = i;
			aRenderItem.mZPos = GetIceZPos(i);
		}
	}
	{
		int aZPos;
		if (mTimeStopCounter > 0)
		{
			aZPos = MakeRenderOrder(RenderLayer::RENDER_LAYER_ABOVE_UI, 0, 0);
		}
		else if (mApp->mGameScene == GameScenes::SCENE_PLAYING)
		{
			// Keep bottom UI (seed bank, shovel, coop top bar, menu button) above row-0 entities,
			// lighting/glows, widescreen bush, weather air, health bars, and fog/storm,
			// and below coin bank, flying pickups, top UI (held cursor), and modals.
			aZPos = MakeRenderOrder(RenderLayer::RENDER_LAYER_FOG, 0, 4);
		}
		else if (mApp->mGameScene == GameScenes::SCENE_ZOMBIES_WON)
		{
			aZPos = MakeRenderOrder(RenderLayer::RENDER_LAYER_UI_BOTTOM, 0, 1);
		}
		else if (mCutScene->IsAfterSeedChooser() || mCutScene->IsInShovelTutorial() || mHelpIndex == AdviceType::ADVICE_CLICK_TO_CONTINUE)
		{
			aZPos = MakeRenderOrder(RenderLayer::RENDER_LAYER_UI_BOTTOM, 0, 1);
		}
		else
		{
			aZPos = MakeRenderOrder(RenderLayer::RENDER_LAYER_ABOVE_UI, 0, 0);
		}

		AddUIRenderItem(aRenderList, RenderObjectType::RENDER_ITEM_BACKDROP, MakeRenderOrder(RenderLayer::RENDER_LAYER_UI_BOTTOM, 0, 0));
		AddUIRenderItem(aRenderList, RenderObjectType::RENDER_ITEM_BOTTOM_UI, aZPos);
		AddUIRenderItem(aRenderList, RenderObjectType::RENDER_ITEM_COIN_BANK, MakeRenderOrder(RenderLayer::RENDER_LAYER_COIN_BANK, 0, 0));
		AddUIRenderItem(aRenderList, RenderObjectType::RENDER_ITEM_TOP_UI, MakeRenderOrder(RenderLayer::RENDER_LAYER_UI_TOP, 0, 0));
		AddUIRenderItem(aRenderList, RenderObjectType::RENDER_ITEM_SCREEN_FADE, MakeRenderOrder(RenderLayer::RENDER_LAYER_SCREEN_FADE, 0, 0));
	}
	if (mApp->mGameScene == GameScenes::SCENE_ZOMBIES_WON)
	{
		int aZPos;
		if (StageHasRoof())
		{
			aZPos = MakeRenderOrder(RenderLayer::RENDER_LAYER_GRAVE_STONE, 0, 4);
		}
		else
		{
			aZPos = MakeRenderOrder(RenderLayer::RENDER_LAYER_GRAVE_STONE, 3, 2);
		}
		AddUIRenderItem(aRenderList, RenderObjectType::RENDER_ITEM_DOOR_MASK, aZPos);
	}
	if (HasFullPool())
		AddUIRenderItem(aRenderList, RenderObjectType::RENDER_ITEM_DRIFTWOOD, MakeRenderOrder(RenderLayer::RENDER_LAYER_TOP, 0, -4));
	if (EgyptSandstormSystem::HasLooseVisuals(*this))
		AddUIRenderItem(aRenderList, RenderObjectType::RENDER_ITEM_SANDSTORM, MakeRenderOrder(RenderLayer::RENDER_LAYER_TOP, 0, -3));
	const bool aSnow = HasSnowSkating() && mApp->mGameScene == SCENE_PLAYING && !IsRelayScorePrep();
	const bool aLegacySnow = aSnow && !Weather::Enabled(*this);
	if (aCollectGlows)
	{
		AddUIRenderItem(aRenderList, RenderObjectType::RENDER_ITEM_BATTLE_LIGHTING, MakeRenderOrder(RenderLayer::RENDER_LAYER_TOP, 0, -2));
	}
	if (IsWidescreenBushActive())
	{
		AddUIRenderItem(aRenderList, RenderObjectType::RENDER_ITEM_WIDESCREEN_BUSH, MakeRenderOrder(RenderLayer::RENDER_LAYER_TOP, 0, 0));
	}
	if (HasAcidRainMutator() || Weather::Precipitation(Weather::Current(*this)) || aLegacySnow)
	{
		AddUIRenderItem(aRenderList, RenderObjectType::RENDER_ITEM_WEATHER_AIR, MakeRenderOrder(RenderLayer::RENDER_LAYER_TOP, 0, 1));
	}
	mPendingHudHover.Clear();
	if ((mApp->mClientSettings.mShowHealthBars || mApp->mClientSettings.mShowElementAndTooltip || CanShowPlantStatus()) &&
		mApp->mGameScene == GameScenes::SCENE_PLAYING && !HasLevelAwardDropped() &&
		mApp->mGameMode != GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN && mApp->mGameMode != GameMode::GAMEMODE_TREE_OF_WISDOM)
	{
		AddUIRenderItem(aRenderList, RenderObjectType::RENDER_ITEM_HEALTH_BARS, MakeRenderOrder(RenderLayer::RENDER_LAYER_FOG, 0, -1));
	}
	else
	{
		mDockedPlantHud.Clear();
	}
	if (StageHasFog())
	{
		AddUIRenderItem(aRenderList, RenderObjectType::RENDER_ITEM_FOG, MakeRenderOrder(RenderLayer::RENDER_LAYER_FOG, 0, 0));
	}
	if (mApp->IsStormyNightLevel() || mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_RAINING_SEEDS)
	{
		AddUIRenderItem(aRenderList, RenderObjectType::RENDER_ITEM_STORM, MakeRenderOrder(RenderLayer::RENDER_LAYER_FOG, 0, 3));
	}
	if (!mApp->IsRelayRoomMatch() || mApp->mRelay->GetRoom().finish == RelayClient::FinishKind::None)
		AddGameObjectRenderItemCursorPreview(aRenderList, RenderObjectType::RENDER_ITEM_CURSOR_PREVIEW, mCursorPreview.get());

	{
		PVZ_PERF_SCOPE(aPerfSort, curFrame.renderSortNs);
		std::sort(aRenderList.begin(), aRenderList.end(), RenderItemSortFunc);
	}
	auto aLightningOverlay = aRenderList.end();
	if (aDarkAlpha >= 0 || aSnow || StageHasFog() || Weather::Wet(Weather::Current(*this)) ||
		mApp->IsStormyNightLevel() || mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_RAINING_SEEDS)
	{
		PVZ_PERF_SCOPE(aPerfPart, curFrame.renderSortNs);
		aLightningOverlay = std::stable_partition(aRenderList.begin(), aRenderList.end(), [](const RenderItem& item) {
			return IsRenderItemBeforeLightningOverlay(item.mRenderObjectType, false);
		});
	}
#if PVZ_PERF_PROBE
	aCollectSortTimer.reset();
#endif

	// Finish the visible light budget once. No sprite draw may append to this table.
	if (aCollectGlows)
	{
		for (const auto& item : aRenderList)
		{
			switch (item.mRenderObjectType)
			{
			case RENDER_ITEM_PLANT:
			{
				Plant* aPlant = item.mPlant;
				if (aPlant->mVisible && !aPlant->mSquished && aPlant->IsInPlay() && !aPlant->IsBurningToAsh())
				{
					const auto seed = aPlant->mSeedType == SEED_IMITATER ? aPlant->mImitaterType : aPlant->mSeedType;
					mBattleLighting.SubmitPlant(seed, aPlant->mX, aPlant->mY + SnowSlideOffset(aPlant),
						aSceneGlowScale, aMinLightPriority, aPlant->mIsAsleep, aPlant->mState == STATE_SUNSHROOM_SMALL,
						seed == SEED_SNAPDRAGON && aPlant->IsSnapdragonBurstReady());
				}
				break;
			}
			case RENDER_ITEM_ZOMBIE:
			{
				Zombie* aZombie = item.mZombie;
				const float anOpacity = thePanoramic && aZombie->IsOnBoard() ? GLInterface::StreetOpacity(aZombie->mPosX) : 1.f;
				const float offset = SnowSlideOffset(aZombie);
				if (aZombie->mZombieType == ZombieType::ZOMBIE_EXPLORER &&
					aZombie->mExplorer.lit && aZombie->mVisible && !aZombie->IsDeadOrDying() &&
					!aZombie->mIsBlindBox && !aZombie->mBlowingAway)
				{
					const float aSpawnFade = static_cast<float>(aZombie->GetWidescreenSpawnFadeAlpha()) / 255.0f;
					const float aDeathFade = aZombie->mZombieFade >= 0
						? std::clamp(static_cast<float>(aZombie->mZombieFade) / 10.0f, 0.0f, 1.0f)
						: 1.0f;
					const float aTotalOpacity = anOpacity * aSpawnFade * aDeathFade;
					if (aTotalOpacity > 0.01f)
					{
						float aTorchX = aZombie->mPosX + (aZombie->mMindControlled ? 85.0f : 22.0f);
						float aTorchY = aZombie->mPosY + 56.0f + offset;
						if (Reanimation* aBody = mApp->ReanimationTryToGet(aZombie->mBodyReanimID);
							aBody && aBody->mReanimationType == ReanimationType::REANIM_EXPLORER &&
							!aBody->TrackExists("anim_head1"))
						{
							const float aDir = aZombie->mMindControlled ? 36.0f : -36.0f;
							aTorchX = aBody->mOverlayMatrix.m02 + aDir * aZombie->mScaleZombie;
							aTorchY = aBody->mOverlayMatrix.m12 - 62.0f * aZombie->mScaleZombie + offset;
						}
						mBattleLighting.Submit({
							aTorchX, aTorchY, 100.0f, 255, 155, 50,
							0.36f * aSceneGlowScale * aTotalOpacity, 4, BattleLightCategory::ExplorerTorch
						});
					}
				}
				break;
			}
			case RENDER_ITEM_PROJECTILE:
			{
				Projectile* aProjectile = item.mProjectile;
				if (MeteorShowerSideTable::ShouldSkipShadowAndLight(this, aProjectile, aReduceEffects))
					break;
				const float anOpacity = thePanoramic ? GLInterface::ProjectileEdgeOpacity(aProjectile->mPosX) : 1.f;
				if (2 >= aMinLightPriority && aProjectile->mVisible)
				{
					if (aProjectile->mProjectileType == ProjectileType::PROJECTILE_FIREBALL)
					{
						mBattleLighting.SubmitFire(aProjectile->mPosX + 18, aProjectile->mPosY + aProjectile->mPosZ + 14,
							aProjectile->mShadowY, aProjectile->mVelX, aProjectile->mIsBigPea || aProjectile->IsBarragePea(),
							aProjectile->mIsBlueFire, aSceneGlowScale * anOpacity);
					}
					else if (aProjectile->IsIceLance() ||
						aProjectile->mProjectileType == ProjectileType::PROJECTILE_SNOWPEA ||
						aProjectile->mProjectileType == ProjectileType::PROJECTILE_WINTERMELON)
					{
						const float aX = aProjectile->IsIceLance()
							? (static_cast<float>(aProjectile->mX) + 24.0f)
							: (aProjectile->mPosX + (aProjectile->mProjectileType == ProjectileType::PROJECTILE_WINTERMELON ? 22.0f : 14.0f));
						const float aY = aProjectile->IsIceLance()
							? (static_cast<float>(aProjectile->mY) + 18.0f)
							: (aProjectile->mPosY + aProjectile->mPosZ + (aProjectile->mProjectileType == ProjectileType::PROJECTILE_WINTERMELON ? 22.0f : 14.0f));
						mBattleLighting.Submit({
							aX, aY, 62.0f, 100, 210, 255,
							0.24f * aSceneGlowScale * anOpacity, 2, BattleLightCategory::IceProjectile
						});
					}
				}
				break;
			}
			case RENDER_ITEM_COIN:
			{
				Coin* coin = item.mCoin;
				if (coin->mVisible && coin->IsSun() && !coin->mIsBeingCollected)
					mBattleLighting.SubmitSun(coin->mType, coin->mPosX + coin->mWidth * 0.5f,
						coin->mPosY + coin->mHeight * 0.5f, coin->mScale,
						aSceneGlowScale * (coin->mFadeCount > 0 ? std::min(1.f, coin->mFadeCount / 15.f) : 1.f));
				break;
			}
			default: break;
			}
		}
		if (Zombie* aBoss = GetBossZombie(); aBoss && !aBoss->mDead)
		{
			for (const auto& aBall : aBoss->mBossFireballs)
			{
				if (Reanimation* aBallReanim = mApp->ReanimationTryToGet(aBall.reanimId);
					aBallReanim && !aBallReanim->mDead)
				{
					mBattleLighting.Submit({
						aBallReanim->mOverlayMatrix.m02 + 95.0f,
						aBallReanim->mOverlayMatrix.m12 + 135.0f,
						130.0f,
						static_cast<uint8_t>(aBall.isFire ? 255 : 90),
						static_cast<uint8_t>(aBall.isFire ? 110 : 200),
						static_cast<uint8_t>(aBall.isFire ? 35 : 255),
						0.42f * aSceneGlowScale,
						5,
						aBall.isFire ? BattleLightCategory::BossFireball : BattleLightCategory::BossIceball
					});
				}
			}
		}
		for (const LightningArcVfx& anArc : mLightningArcs)
		{
			if (anArc.timer <= 0 || anArc.maxTimer <= 0)
				continue;
			const float aArcFade = std::clamp(static_cast<float>(anArc.timer) / static_cast<float>(anArc.maxTimer), 0.0f, 1.0f);
			const bool aSkyRing = anArc.color.mRed == 130 && anArc.color.mGreen == 250 && anArc.color.mBlue == 255 && anArc.maxTimer == 18;
			if (aSkyRing)
			{
				mBattleLighting.Submit({
					anArc.x1, anArc.y1, 90.0f, 110, 225, 255,
					0.34f * aSceneGlowScale * aArcFade, 4, BattleLightCategory::LightningArc
				});
			}
			else
			{
				const float aMidX = 0.5f * (anArc.x1 + anArc.x2);
				const float aMidY = 0.5f * (anArc.y1 + anArc.y2);
				mBattleLighting.Submit({
					aMidX, aMidY, 90.0f, 110, 225, 255,
					0.34f * aSceneGlowScale * aArcFade, 4, BattleLightCategory::LightningArc
				});
				mBattleLighting.Submit({
					anArc.x1, anArc.y1, 78.0f, 110, 225, 255,
					0.26f * aSceneGlowScale * aArcFade, 4, BattleLightCategory::LightningArc
				});
				mBattleLighting.Submit({
					anArc.x2, anArc.y2, 78.0f, 110, 225, 255,
					0.26f * aSceneGlowScale * aArcFade, 4, BattleLightCategory::LightningArc
				});
			}
		}
		for (const auto& aWave : mPeaShockwaves)
		{
			if (const int aRadius = aWave.DrawRadius(mMainCounter); aRadius > 0)
			{
				const Color aCol = aWave.DrawColor(mMainCounter);
				const float aWaveFade = std::clamp(static_cast<float>(aCol.mAlpha) / 255.0f, 0.0f, 1.0f);
				const bool aHasRgb = (aCol.mRed | aCol.mGreen | aCol.mBlue) != 0;
				mBattleLighting.Submit({
					static_cast<float>(aWave.x),
					static_cast<float>(aWave.y),
					std::max(85.0f, static_cast<float>(aRadius)),
					static_cast<uint8_t>(aHasRgb ? aCol.mRed : 120),
					static_cast<uint8_t>(aHasRgb ? aCol.mGreen : 235),
					static_cast<uint8_t>(aHasRgb ? aCol.mBlue : 255),
					0.30f * aSceneGlowScale * aWaveFade,
					3,
					BattleLightCategory::PeaShockwave
				});
			}
		}
		if (aUseFullLightmap && IsRelayZombossStage())
		{
			const auto& aBoss = ActiveBossInfo();
			const float aWarnIntensity = 0.85f * aFadeAlpha;
			if (aBoss.action == 1 && aBoss.actionCol == 0 && aBoss.actionRow >= 0 && aBoss.actionRow < 5)
			{
				const int r = aBoss.actionRow;
				for (int c = 0; c <= 8; c += 2)
				{
					mBattleLighting.Submit({
						static_cast<float>(GridToPixelX(c, r) + LAWN_TILE_WIDTH / 2),
						static_cast<float>(GridToPixelY(c, r) + 42),
						195.0f, 255, 255, 255, aWarnIntensity, 6, BattleLightCategory::WarningProtection
					});
				}
			}
			else if (aBoss.action == 3)
			{
				const int r0 = std::max(0, aBoss.actionRow);
				const int r1 = std::min(4, aBoss.actionRow + 1);
				if (r0 <= r1)
				{
					const float yLeft = 0.5f * static_cast<float>(GridToPixelY(5, r0) + GridToPixelY(6, r1)) + 42.0f;
					const float yRight = 0.5f * static_cast<float>(GridToPixelY(7, r0) + GridToPixelY(8, r1)) + 42.0f;
					mBattleLighting.Submit({
						0.5f * static_cast<float>(GridToPixelX(5, r0) + GridToPixelX(6, r0)) + LAWN_TILE_WIDTH * 0.5f,
						yLeft, 195.0f, 255, 255, 255, aWarnIntensity, 6, BattleLightCategory::WarningProtection
					});
					mBattleLighting.Submit({
						0.5f * static_cast<float>(GridToPixelX(7, r0) + GridToPixelX(8, r0)) + LAWN_TILE_WIDTH * 0.5f,
						yRight, 195.0f, 255, 255, 255, aWarnIntensity, 6, BattleLightCategory::WarningProtection
					});
				}
			}
			else if (aBoss.action == 5)
			{
				const int rvCol = std::clamp(aBoss.actionCol, BossActionRules::RvMinCol(), MAX_GRID_SIZE_X - 3);
				const int r0 = std::max(0, aBoss.actionRow);
				const int r1 = std::min(4, aBoss.actionRow + 1);
				if (r0 <= r1)
				{
					const float yLeft = 0.5f * static_cast<float>(GridToPixelY(rvCol, r0) + GridToPixelY(rvCol, r1)) + 42.0f;
					const float yRight = 0.5f * static_cast<float>(GridToPixelY(rvCol + 2, r0) + GridToPixelY(rvCol + 2, r1)) + 42.0f;
					mBattleLighting.Submit({
						static_cast<float>(GridToPixelX(rvCol, r0)) + LAWN_TILE_WIDTH * 0.65f,
						yLeft, 190.0f, 255, 255, 255, aWarnIntensity, 6, BattleLightCategory::WarningProtection
					});
					mBattleLighting.Submit({
						static_cast<float>(GridToPixelX(rvCol + 2, r0)) + LAWN_TILE_WIDTH * 0.35f,
						yRight, 190.0f, 255, 255, 255, aWarnIntensity, 6, BattleLightCategory::WarningProtection
					});
				}
			}
		}
		mBattleLighting.Finalize(BattleLightingFrame::MaxLightsForPlatform(aUseFullLightmap, aReduceEffects),
			!aReduceEffects && !aIsLightning && (mBackground == BACKGROUND_2_NIGHT || mBackground == BACKGROUND_4_FOG), mMainCounter);
	}

	PVZ_PERF_SCOPE(aPerfLoop, curFrame.loopTotalNs);
	for (auto it = aRenderList.begin(); it != aRenderList.end(); ++it)
	{
		RenderItem& aRenderItem = *it;
		if (it == aLightningOverlay && aDarkAlpha >= 0)
		{
			DrawIceBlasts(g);
			DrawCharmArrivalPulses(g);
			DrawLightningArcs(g);
			DrawReactionVfxs(g);
			DrawPlantingStars(g);
			if (aDarkAlpha > 0)
				LawnEnvironment::DrawLightning(g, aDarkAlpha, LightningLightCenters());
		}
		std::optional<GLInterface::ScopedScreenClip> aHudClip;
		if (thePanoramic)
		{
			switch (aRenderItem.mRenderObjectType)
			{
			case RenderObjectType::RENDER_ITEM_COIN:
				if (aRenderItem.mCoin->IsSun() && !aRenderItem.mCoin->mIsBeingCollected) break;
				[[fallthrough]];
			case RenderObjectType::RENDER_ITEM_COIN_BANK:
			case RenderObjectType::RENDER_ITEM_BOTTOM_UI:
			case RenderObjectType::RENDER_ITEM_TOP_UI:
			case RenderObjectType::RENDER_ITEM_HEALTH_BARS:
			case RenderObjectType::RENDER_ITEM_CURSOR_PREVIEW:
				aHudClip.emplace(*mApp->mGLInterface, &theHud->mClipRect);
				break;
			default:
				break;
			}
		}
		switch (aRenderItem.mRenderObjectType)
		{
		case RenderObjectType::RENDER_ITEM_PLANT:
		{
			Plant* aPlant = aRenderItem.mPlant;
			if (aPlant->IsBurningToAsh())
			{
				RelaySpectatorView::DrawBurnAsh(g, *aPlant);
				break;
			}
			const float aSlideOffset = SnowSlideOffset(aPlant);
			Graphics aPlantGraphics(*g);
			aPlantGraphics.Translate(0, aSlideOffset);
			if (aPlant->BeginDraw(&aPlantGraphics))
			{
				aPlant->Draw(&aPlantGraphics);
				aPlant->EndDraw(&aPlantGraphics);
			}

			break;
		}

		case RenderObjectType::RENDER_ITEM_PLANT_OVERLAY:
		{
			Plant* aPlant = aRenderItem.mPlant;
			if (aPlant->BeginDraw(g))
			{
				mApp->mZenGarden->DrawPlantOverlay(g, aPlant);
				aPlant->EndDraw(g);
			}
			break;
		}

		case RenderObjectType::RENDER_ITEM_PLANT_MAGNET_ITEMS:
		{
			Plant* aPlant = aRenderItem.mPlant;
			if (aPlant->BeginDraw(g))
			{
				aPlant->DrawMagnetItems(g);
				aPlant->EndDraw(g);
			}
			break;
		}

		case RenderObjectType::RENDER_ITEM_MOWER:
		{
			LawnMower* aLawnMower = aRenderItem.mMower;
			aLawnMower->Draw(g);
			break;
		}

		case RenderObjectType::RENDER_ITEM_ZOMBIE:
		{
			Zombie* aZombie = aRenderItem.mZombie;
			const float anOpacity = thePanoramic && aZombie->IsOnBoard() ? GLInterface::StreetOpacity(aZombie->mPosX) : 1.0f;
			if (anOpacity <= 0.0f)
				break;
			GLInterface::ScopedOpacity aFade(anOpacity);
			const float offset = SnowSlideOffset(aZombie);
			Graphics aDraw(*g);
			if (offset != 0.0f && IMAGE_DUST_PUFFS)
			{
				aDraw.SetColorizeImages(true);
				aDraw.SetColor(Color(240, 249, 255, mSnowSlideTicks * 4));
				PvzpDrawImageCelScaledF(&aDraw, IMAGE_DUST_PUFFS, aZombie->mX + 38.0f,
					aZombie->mY + 95.0f + offset, 0, 0, 0.45f, 0.35f);
				aDraw.SetColorizeImages(false);
			}
			aDraw.Translate(0, offset);
			EgyptSandstormSystem::DrawBound(*aZombie, aDraw, false);
			if (aZombie->BeginDraw(&aDraw))
			{
				aZombie->Draw(&aDraw);
				aZombie->EndDraw(&aDraw);
			}
			EgyptSandstormSystem::DrawBound(*aZombie, aDraw, true);

			break;
		}

		case RenderObjectType::RENDER_ITEM_ZOMBIE_SHADOW:
		{
			Zombie* aZombie = aRenderItem.mZombie;
			const float anOpacity = thePanoramic && aZombie->IsOnBoard() ? GLInterface::StreetOpacity(aZombie->mPosX) : 1.0f;
			if (anOpacity <= 0.0f)
				break;
			GLInterface::ScopedOpacity aFade(anOpacity);
			Graphics aDraw(*g);
			aDraw.Translate(0, SnowSlideOffset(aZombie));
			if (aZombie->BeginDraw(&aDraw))
			{
				aZombie->DrawShadow(&aDraw);
				aZombie->EndDraw(&aDraw);
			}
			break;
		}

		case RenderObjectType::RENDER_ITEM_ZOMBIE_BUNGEE_TARGET:
		{
			Zombie* aZombie = aRenderItem.mZombie;
			aZombie->DrawBungeeTarget(g);
			break;
		}

		case RenderObjectType::RENDER_ITEM_BOSS_PART:
		{
			Zombie* aBossZombie = GetBossZombie();
			if (aBossZombie && aBossZombie->BeginDraw(g))
			{
				aBossZombie->DrawBossPart(g, aRenderItem.mBossPart);
				aBossZombie->EndDraw(g);
			}
			break;
		}

		case RenderObjectType::RENDER_ITEM_COIN:
		{
			Coin* aCoin = aRenderItem.mCoin;
			auto* target = aCoin->IsSun() && !aCoin->mIsBeingCollected ? g : theHud;
			if (aCoin->BeginDraw(target))
			{
				aCoin->Draw(target);
				aCoin->EndDraw(target);
			}
			break;
		}

		case RenderObjectType::RENDER_ITEM_PROJECTILE:
		{
			Projectile* aProjectile = aRenderItem.mProjectile;
			const float anOpacity = thePanoramic ? GLInterface::ProjectileEdgeOpacity(aProjectile->mPosX) : 1.0f;
			if (anOpacity <= 0.0f)
				break;
			GLInterface::ScopedOpacity aFade(anOpacity);
			if (aProjectile->BeginDraw(g))
			{
				aProjectile->Draw(g, aPeaSpritesLeft);
				aProjectile->EndDraw(g);
			}

			break;
		}

		case RenderObjectType::RENDER_ITEM_PROJECTILE_SHADOW:
		{
			Projectile* aProjectile = aRenderItem.mProjectile;
			const float anOpacity = thePanoramic ? GLInterface::ProjectileEdgeOpacity(aProjectile->mPosX) : 1.0f;
			if (anOpacity <= 0.0f)
				break;
			GLInterface::ScopedOpacity aFade(anOpacity);
			if (aProjectile->BeginDraw(g))
			{
				aProjectile->DrawShadow(g);
				aProjectile->EndDraw(g);
			}
			break;
		}

		case RenderObjectType::RENDER_ITEM_CURSOR_PREVIEW:
		{
			CursorPreview* aCursorPreview = aRenderItem.mCursorPreview;
			if (aCursorPreview->BeginDraw(theHud))
			{
				aCursorPreview->Draw(theHud);
				aCursorPreview->EndDraw(theHud);
			}
			break;
		}

		case RenderObjectType::RENDER_ITEM_GRID_ITEM:
		{
			GridItem* aGridItem = aRenderItem.mGridItem;
			aGridItem->DrawGridItem(g);
			break;
		}

		case RenderObjectType::RENDER_ITEM_GRID_ITEM_OVERLAY:
		{
			GridItem* aGridItem = aRenderItem.mGridItem;
			aGridItem->DrawGridItemOverlay(g);
			break;
		}

		case RenderObjectType::RENDER_ITEM_ICE:
			if (mIceTimer[aRenderItem.mBoardGridY])
				DrawIce(g, aRenderItem.mBoardGridY);
			DrawFriendlyIce(g, aRenderItem.mBoardGridY);
			break;

		case RenderObjectType::RENDER_ITEM_PARTICLE:
		{
			PvzpParticleSystem* aParticle = aRenderItem.mParticleSytem;
			aParticle->Draw(g);
			break;
		}

		case RenderObjectType::RENDER_ITEM_REANIMATION:
		{
			Reanimation* aReanimation = aRenderItem.mReanimation;
			aReanimation->Draw(g);
			break;
		}

		case RenderObjectType::RENDER_ITEM_COIN_BANK:
		{
			PVZ_PERF_SCOPE(aPerfHudCoinBank, curFrame.hudInLoopNs);
			DrawUICoinBank(theHud);
			break;
		}

		case RenderObjectType::RENDER_ITEM_BACKDROP:
			DrawBackdrop(g);
			if (aLightingActive && !aUseFullLightmap)
				mBattleLighting.DrawEnvironmentTint(g, mBackground, aIsLightning, aIsFullyDark, aIsTimeStop, aFadeAlpha, aLightingMapTheme);
			{
				PlantProjectionScene scene(mBattleLighting);
				const bool project = aCollectGlows && !aReduceEffects && !aIsLightning;
				const bool pool = StageHasPool(), full = HasFullPool(), frozen = HasFrozenPool();
				for (Plant* p : mPlants)
				{
					if (p->mDead || !p->mVisible || p->mSquished || !p->IsInPlay() || p->IsBurningToAsh() ||
						p->mOnBungeeState != PlantOnBungeeState::NOT_ON_BUNGEE ||
						p->mPlantCol < 0 || p->mPlantCol >= MAX_GRID_SIZE_X || p->mRow < 0 || p->mRow >= MAX_GRID_SIZE_Y)
						continue;
					const auto seed = p->mSeedType == SEED_IMITATER ? p->mImitaterType : p->mSeedType;
					if (seed == SEED_NONE || (!project && seed != SEED_LILYPAD) || Plant::IsFlying(seed)) continue;
					const float slide = SnowSlideOffset(p);
					if (seed == SEED_LILYPAD && !frozen && IsPoolSquare(p->mPlantCol, p->mRow))
						scene.AddLily(p->mX + 40, p->mY + slide + PlantDrawHeightOffset(this, p, seed, p->mPlantCol, p->mRow) + 56,
							p->mPlantCol, p->mRow);
					if (!project || seed == SEED_LILYPAD || p->mBodyReanimID == REANIMATIONID_NULL) continue;
					scene.Add(seed, p->mRow, p->mX, p->mY + slide,
						PlantDrawHeightOffset(this, p, seed, p->mPlantCol, p->mRow), !frozen && IsPoolSquare(p->mPlantCol, p->mRow),
						[p, slide](Graphics& layer, const ReanimProjection& projection) {
							layer.Translate(p->mX, p->mY + slide);
							for (const auto id : {p->mBodyReanimID, p->mHeadReanimID, p->mHeadReanimID2, p->mHeadReanimID3})
								if (id != REANIMATIONID_NULL)
									if (auto* rig = p->mApp->ReanimationTryToGet(id))
										rig->DrawProjectedGroup(&layer, projection);
						});
				}
				if (project && (pool || full) && !frozen)
				{
					for (Projectile* shot : mProjectiles)
					{
						if (scene.ShotsFull()) break;
						if (!shot->mDead && shot->mVisible)
							scene.AddShot(shot->mProjectileType, shot->mPosX, shot->mShadowY, shot->mPosZ, shot->mVelX,
								shot->mIsBigPea || shot->IsBarragePea(), shot->mIsBlueFire, full);
					}
					for (Zombie* z : mZombies)
					{
						if (scene.WakesFull()) break;
						if (!z->mInPool || !z->mVisible || z->mDead || z->IsDeadOrDying() || z->mBlowingAway ||
							z->mIsBlindBox || z->mAltitude >= 5 || (z->mZombieType == ZOMBIE_SNORKEL && !z->mIsEating))
							continue;
						ZombieDrawPosition pos;
						z->GetDrawPos(pos);
						const float x = z->mX + pos.mImageOffsetX + z->GetKnockbackDrawOffset() + 65.0f * z->mScaleZombie;
						// Same waterline as Zombie::DrawReanim. Do not mirror submerged legs.
						const float y = z->mY + pos.mImageOffsetY + pos.mBodyY - pos.mClipHeight + 113.0f;
						scene.AddSwimmer(z->mZombieType, z->mRow, x, y, z->mAltitude, z->mIsEating, full,
							[z](Graphics& layer, const ReanimProjection& projection) {
								if (auto* body = z->mApp->ReanimationTryToGet(z->mBodyReanimID))
								{
									layer.Translate(z->mX + z->GetKnockbackDrawOffset(), z->mY);
									body->DrawProjectedGroup(&layer, projection);
								}
							});
					}
				}
				const bool darkScene = StageIsNight() || mBackground == BACKGROUND_6_BOSS;
				scene.DrawWater(*g, darkScene, pool, full, frozen, mMainCounter, project, aReduceEffects);
				if (Weather::Precipitation(Weather::Current(*this)))
				{
					const auto weatherVis = Weather::Visual(*this);
					if (weatherVis.density > 0.005f)
					{
						Weather::SurfaceGrid grid{StageHasPool(), HasFullPool(), StageHasRoof(), HasFrozenPool()};
						grid.night = darkScene;
						grid.fullLightmap = aUseFullLightmap;
						if (Weather::Wet(Weather::Current(*this)) && !mApp->mClientSettings.mReduceHighWaveEffects)
						{
							for (int row = 0; row < 6; ++row)
								for (int col = 0; col < 9; ++col)
									if (IsPoolSquare(col, row)) grid.water[row] |= 1u << col;
							for (auto* plant : mPlants)
								if (plant->mSeedType == SEED_FLOWERPOT && !plant->mDead && plant->mPlantHealth > 0 &&
									unsigned(plant->mRow) < 6 && unsigned(plant->mPlantCol) < 9 && !plant->NotOnGround())
									grid.pots[plant->mRow] |= 1u << plant->mPlantCol;
						}
						Weather::Surface(*mApp, g, Weather::Current(*this), mMainCounter % 36000, Weather::Get(*this).depth, grid, weatherVis);
					}
				}
				scene.DrawGround(*g, darkScene, pool, full, frozen, project, aReduceEffects);
			}
			if (mApp->mGameScene == SCENE_PLAYING)
				DrawRelayZombossWarnings(g);
			DrawElementMist(g);
			for (const auto& aWave : mPeaShockwaves)
				if (const int aRadius = aWave.DrawRadius(mMainCounter); aRadius > 0)
					PeaShockwave::Draw(g, aWave.x, aWave.y, aRadius, aWave.DrawColor(mMainCounter));
			break;

		case RenderObjectType::RENDER_ITEM_DOOR_MASK:
			DrawHouseDoorTop(g);
			break;

		case RenderObjectType::RENDER_ITEM_BOTTOM_UI:
		{
			PVZ_PERF_SCOPE(aPerfHudBottom, curFrame.hudInLoopNs);
			DrawUIBottom(theHud);
			break;
		}

		case RenderObjectType::RENDER_ITEM_TOP_UI:
		{
			PVZ_PERF_SCOPE(aPerfHudTop, curFrame.hudInLoopNs);
			for (const auto& chip : mRockChips)
			{
				float x, y, angle;
				Color tint;
				if (!chip.Pose(mMainCounter, x, y, angle, tint)) continue;
				Image* image = Projectile::RockImage(3);
				const float scale = 10.0f / image->GetCelWidth();
				SexyTransform2D transform;
				PvzpScaleRotateTransformMatrix(transform, x + mX, y + mY, angle, scale, scale);
				PvzpBltMatrix(g, image, transform, g->mClipRect, tint, g->mDrawMode,
					Rect(0, 0, image->GetCelWidth(), image->GetCelHeight()));
			}
			DrawUITop(theHud);
			break;
		}

		case RenderObjectType::RENDER_ITEM_WIDESCREEN_BUSH:
			DrawWidescreenBush(g);
			break;

		case RenderObjectType::RENDER_ITEM_DRIFTWOOD:
			DrawDriftwood(g, DriftwoodVisuals(), true);
			break;

		case RenderObjectType::RENDER_ITEM_SANDSTORM:
			EgyptSandstormSystem::DrawLoose(*this, *g);
			break;
		case RenderObjectType::RENDER_ITEM_BATTLE_LIGHTING:
		{
			PVZ_PERF_SCOPE(aPerfLightingBlock, curFrame.lightingBlockNs);
			if (aCollectGlows)
			{
				if (aUseFullLightmap)
					mBattleLighting.CompositeLightmapAndGlows(g, mBackground, aIsLightning, aIsFullyDark, aIsTimeStop, aFadeAlpha, aLightingMapTheme);
				else
					mBattleLighting.DrawAdditiveGlows(g, 1.0f);
			}
			break;
		}
		case RenderObjectType::RENDER_ITEM_WEATHER_AIR:
		{
			const auto weatherVis = Weather::Visual(*this);
			if (Weather::IsAcidRainActive(*this) || (HasAcidRainMutator() && IsRelayScorePrep()))
				for (auto* plant : mPlants)
					if (UmbrellaWear::Available(*this, plant))
						Weather::Dome(*mApp, g, plant->mX, plant->mY, mMainCounter % 36000);
			if (Weather::Precipitation(Weather::Current(*this)) && weatherVis.density > 0.005f)
				Weather::Air(*mApp, g, Weather::Current(*this), mMainCounter % 36000, Weather::Get(*this).depth, weatherVis);
			if (aLegacySnow)
				LawnEnvironment::DrawSnowfall(g, SnowVisual());
			break;
		}

		case RenderObjectType::RENDER_ITEM_HEALTH_BARS:
		{
			PVZ_PERF_SCOPE(aPerfHudHealth, curFrame.hudInLoopNs);
			DrawHealthBars(theHud);
			// Attached HUD stays above world lighting and weather.
			if (StageHasFog() && mPendingHudHover.active && !mPendingHudHover.isPlantCell)
			{
				BattleHud::DrawHoverTooltip(theHud, mPendingHudHover, mWidth, mHeight);
				mPendingHudHover.Clear();
			}
			break;
		}

		case RenderObjectType::RENDER_ITEM_FOG:
		{
			const bool aShowingLocalLawn = !mApp->mRelay || (!mApp->mRelay->SpectatorSnapshot() && !mApp->mRelay->HasSyncV2SpectatorView());
			if (aShowingLocalLawn && mApp->mGameScene == SCENE_PLAYING && RelayLightningDarkAlpha() < 0 && !mLightningArcs.empty())
				DrawLightningArcs(g);
			DrawFog(g);
			break;
		}

		case RenderObjectType::RENDER_ITEM_STORM:
			mChallenge->DrawWeather(g);
			break;

		case RenderObjectType::RENDER_ITEM_SCREEN_FADE:
			DrawFadeOut(g);
			break;

		default:
			PVZP_ASSERT(false);
			break;
		}
	}

}

bool Board::HasNextWaveButton()
{
	if ((mApp->mAugmentTestActive && !mApp->mAugmentTest.autoWaves) || mApp->IsLanAugmentTest() || IsRelayScoreMode())
		return false;

	return mApp->mGameScene == SCENE_PLAYING && mNumWaves > 1 && ProgressMeterHasFlags() &&
		!(mApp->mRelay && mApp->mRelay->SpectatorTarget()) &&
		(mApp->IsAdventureMode() || mApp->IsSurvivalMode()) && !mApp->IsScaryPotterLevel();
}

bool Board::CanCallNextWave()
{
	return !EgyptSandstormSystem::HasPendingWarnings(*this) && HasNextWaveButton() && mNextWaveCooldown <= 0 && mCurrentWave < mNumWaves && mZombieCountDown > 0 &&
		!mPaused && mTimeStopCounter <= 0 && mApp->GetDialogCount() == 0 && !HasLevelAwardDropped() &&
		mApp->mCrazyDaveState == CRAZY_DAVE_OFF && !(mApp->mRelay && mApp->mRelay->BlocksBattle()) &&
		!(mApp->IsFirstTimeAdventureMode() && mLevel == 2 && mCurrentWave == 0 && mTutorialState != TUTORIAL_LEVEL_2_COMPLETED);
}

void Board::CallNextWave()
{
	if (!CanCallNextWave())
		return;

	if (mHugeWaveCountDown > 0)
		mHugeWaveCountDown = 1;
	else if (mZombieCountDown > 5)
		NextWaveComing();

	mZombieCountDown = 1;
	mNextWaveCooldown = mApp->IsAdventureMode() && !mApp->mRelay
		? SOLO_ADVENTURE_NEXT_WAVE_COOLDOWN_TICKS : NEXT_WAVE_COOLDOWN_TICKS;
}

bool Board::HasProgressMeter()
{
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED_TWIST ||
		mApp->IsFinalBossLevel() ||
		mApp->IsSlotMachineLevel() ||
		mApp->IsSquirrelLevel() ||
		mApp->IsIZombieLevel())
		return true;

	if (mProgressMeterWidth == 0 && !HasNextWaveButton())
		return false;

	if (mApp->IsContinuousChallenge() ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN ||
		mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM ||
		mApp->IsScaryPotterLevel())
		return false;

	return true;
}

bool Board::ProgressMeterHasFlags()
{
	if (mApp->IsFirstTimeAdventureMode() && mLevel == 1)
		return false;

	if (mApp->IsWhackAZombieLevel() ||
		mApp->IsFinalBossLevel() ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED_TWIST ||
		mApp->IsSlotMachineLevel() ||
		mApp->IsSquirrelLevel() ||
		mApp->IsIZombieLevel())
		return false;

	return true;
}

void Board::DrawProgressMeter(Graphics* g)
{
	if (!HasProgressMeter())
		return;

	DrawProgressMeter(g, *mApp, mCurrentWave, mNumWaves, mProgressMeterWidth,
		ProgressMeterHasFlags() ? GetNumWavesPerFlag() : 0, mFlagRaiseCounter, this);
}

void Board::DrawProgressMeter(Graphics* g, LawnApp& app, int wave, int waves, int width, int wavesPerFlag,
	int flagRaise, Board* local)
{
	g->DrawImageCel(Sexy::IMAGE_FLAGMETER, 600, WaveProgressMeterY, 0);
	int aCelWidth = Sexy::IMAGE_FLAGMETER->GetCelWidth();
	int aCelHeight = Sexy::IMAGE_FLAGMETER->GetCelHeight();
	int aClipWidth = PvzpAnimateCurve(0, PROGRESS_METER_COUNTER, width, 0, 143, PvzpCurves::CURVE_LINEAR);
	Rect aSrcRect(aCelWidth - aClipWidth - 7, aCelHeight, aClipWidth, aCelHeight);
	Rect aDstRect(aCelWidth - aClipWidth + 593, WaveProgressMeterY, aClipWidth, aCelHeight);
	if (aClipWidth > 0)
		g->DrawImage(Sexy::IMAGE_FLAGMETER, aDstRect, aSrcRect);

	// Draw mode-specific text or flags on the meter
	int aPosX = aCelWidth / 2 + 600;
	Color aColor(224, 187, 98);
	if (local && (app.mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED || app.mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED_TWIST))
	{
		std::string aMatchStr = std::format("{}/{} {}", local->mChallenge->mChallengeScore, 75, PvzpStringTranslate("[MATCHES]"));
		PvzpDrawString(g, aMatchStr, aPosX, 589, Sexy::FONT_DWARVENTODCRAFT12, aColor, DrawStringJustification::DS_ALIGN_CENTER);
	}
	else if (local && app.IsSquirrelLevel())
	{
		std::string aMatchStr = std::format("{}/{} {}", local->mChallenge->mChallengeScore, 7, PvzpStringTranslate("[SQUIRRELS]"));
		PvzpDrawString(g, aMatchStr, aPosX, 589, Sexy::FONT_DWARVENTODCRAFT12, aColor, DrawStringJustification::DS_ALIGN_CENTER);
	}
	else if (local && app.mGameMode == GameMode::GAMEMODE_CHALLENGE_SLOT_MACHINE)
	{
		int aSunMoney = std::clamp(local->mSunMoney, 0, 2000);
		std::string aMatchStr = std::format("{}/{} {}", aSunMoney, 2000, PvzpStringTranslate("[SUN]"));
		PvzpDrawString(g, aMatchStr, aPosX, 589, Sexy::FONT_DWARVENTODCRAFT12, aColor, DrawStringJustification::DS_ALIGN_CENTER);
	}
	else if (local && app.mGameMode == GameMode::GAMEMODE_CHALLENGE_ZOMBIQUARIUM)
	{
		int aSunMoney = std::clamp(local->mSunMoney, 0, 1000);
		std::string aMatchStr = std::format("{}/{} {}", aSunMoney, 1000, PvzpStringTranslate("[SUN]"));
		PvzpDrawString(g, aMatchStr, aPosX, 589, Sexy::FONT_DWARVENTODCRAFT12, aColor, DrawStringJustification::DS_ALIGN_CENTER);
	}
	else if (local && app.IsIZombieLevel())
	{
		std::string aMatchStr = std::format("{}/{} {}", local->mChallenge->mChallengeScore, 5, PvzpStringTranslate("[BRAINS]"));
		PvzpDrawString(g, aMatchStr, aPosX, 589, Sexy::FONT_DWARVENTODCRAFT12, aColor, DrawStringJustification::DS_ALIGN_CENTER);
	}
	else if (wavesPerFlag > 0)
	{
		int aNumFlagWaves = waves / wavesPerFlag;
		int aFlagsPosEnd = 590 + aCelWidth;
		for (int aFlagWave = 1; aFlagWave <= aNumFlagWaves; aFlagWave++)
		{
			int aHeight = 0;
			int aTotalWavesAtFlag = aFlagWave * wavesPerFlag;
			if (aTotalWavesAtFlag < wave)
			{
				aHeight = 14;
			}
			else if (aTotalWavesAtFlag == wave)
			{
				aHeight = PvzpAnimateCurve(100, 0, flagRaise, 0, 14, PvzpCurves::CURVE_LINEAR);
			}
			int aPosX = PvzpAnimateCurve(0, waves, aTotalWavesAtFlag, aFlagsPosEnd, 606, PvzpCurves::CURVE_LINEAR);
			g->DrawImageCel(Sexy::IMAGE_FLAGMETERPARTS, aPosX, 571, 1, 0);
			g->DrawImageCel(Sexy::IMAGE_FLAGMETERPARTS, aPosX, 572 - aHeight, 2, 0);
		}
	}

	g->DrawImage(Sexy::IMAGE_FLAGMETERLEVELPROGRESS, 638, 589);
	if (app.IsRelayRoomMatch() && app.mRelay->GetRoom().hasStage)
	{
		const auto& aStage = app.mRelay->GetRoom().stage;
		const std::string aStageStr = std::format("{} {}/{}",
			app.GetString("RELAY_STAGE_PROGRESS", "Stage"), aStage.index, aStage.total);
		BattleHud::DrawOutlinedString(g, aStageStr, aPosX, 553, RelaySlateUi::HudFont(13),
			Color(255, 235, 176), 1);
	}
	if (local && (app.mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED ||
		app.mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED_TWIST ||
		app.mGameMode == GameMode::GAMEMODE_CHALLENGE_ZOMBIQUARIUM ||
		app.IsSquirrelLevel() ||
		app.IsSlotMachineLevel() ||
		app.IsIZombieLevel() ||
		app.IsFinalBossLevel()))
		return;
	int aHeadProgress = PvzpAnimateCurve(0, 150, width, 0, 135, CURVE_LINEAR);
	g->DrawImageCel(Sexy::IMAGE_FLAGMETERPARTS, aCelWidth - aHeadProgress + 580, 572, 0, 0);
}

void Board::DrawHouseDoorBottom(Graphics* g)
{
	switch (mBackground)
	{
	case BackgroundType::BACKGROUND_1_DAY:		g->DrawImage(Sexy::IMAGE_BACKGROUND1_GAMEOVER_INTERIOR_OVERLAY, -126, 225);		break;
	case BackgroundType::BACKGROUND_2_NIGHT:	g->DrawImage(Sexy::IMAGE_BACKGROUND2_GAMEOVER_INTERIOR_OVERLAY, -125, 196);		break;
	case BackgroundType::BACKGROUND_3_POOL:		g->DrawImage(Sexy::IMAGE_BACKGROUND3_GAMEOVER_INTERIOR_OVERLAY, -171, 241);		break;
	case BackgroundType::BACKGROUND_4_FOG:		g->DrawImage(Sexy::IMAGE_BACKGROUND4_GAMEOVER_INTERIOR_OVERLAY, -172, 246);		break;
	default:																													break;
	}
}

void Board::DrawHouseDoorTop(Graphics* g)
{
	switch (mBackground)
	{
	case BackgroundType::BACKGROUND_1_DAY:		g->DrawImage(Sexy::IMAGE_BACKGROUND1_GAMEOVER_MASK, -130, 202);		break;
	case BackgroundType::BACKGROUND_2_NIGHT:	g->DrawImage(Sexy::IMAGE_BACKGROUND2_GAMEOVER_MASK, -128, 207);		break;
	case BackgroundType::BACKGROUND_3_POOL:		g->DrawImage(Sexy::IMAGE_BACKGROUND3_GAMEOVER_MASK, -172, 234);		break;
	case BackgroundType::BACKGROUND_4_FOG:		g->DrawImage(Sexy::IMAGE_BACKGROUND4_GAMEOVER_MASK, -173, 133);		break;
	case BackgroundType::BACKGROUND_5_ROOF:		g->DrawImage(Sexy::IMAGE_BACKGROUND5_GAMEOVER_MASK, -220, 81);		break;
	case BackgroundType::BACKGROUND_6_BOSS:		g->DrawImage(Sexy::IMAGE_BACKGROUND6_GAMEOVER_MASK, -220, 81);		break;
	default:																										break;
	}
}

void Board::DrawLevel(Graphics* g)
{
	std::string aLevelStr;
	if (mApp->IsRelayRoomMatch())
	{
		if (mApp->mRelay->GetRoom().hasStage)
		{
			const auto& aStage = mApp->mRelay->GetRoom().stage;
			if (IsRelayZombossStage())
			{
				aLevelStr = mApp->GetString("RELAY_MATCH_ZOMBOSS", "Dr. Zomboss");
			}
			else if (aStage.lightning)
			{
				aLevelStr = mApp->GetString("RELAY_MUTATOR_LIGHTNING_NIGHT", "Lightning Night");
			}
			else if (EffectiveBoardMapTheme(*this) == MapTheme::AncientEgypt)
			{
				aLevelStr = mApp->GetString("HEX_TEST_MAP_EGYPT", "Ancient Egypt");
			}
			else if (EffectiveBoardMapTheme(*this) == MapTheme::DarkAges)
			{
				aLevelStr = mApp->GetString("HEX_TEST_MAP_DARK_AGES", "Dark Ages");
			}
			else
			{
				switch (aStage.map)
				{
				case RelayClient::StageMap::Day:
					aLevelStr = mApp->GetString("HEX_TEST_MAP_DAY", "Day Lawn");
					break;
				case RelayClient::StageMap::Night:
					aLevelStr = mApp->GetString("HEX_TEST_MAP_NIGHT", "Night Lawn");
					break;
				case RelayClient::StageMap::Pool:
					aLevelStr = mApp->GetString("HEX_TEST_MAP_POOL", "Pool");
					break;
				case RelayClient::StageMap::Fog:
					aLevelStr = mApp->GetString("HEX_TEST_MAP_FOG", "Fog");
					break;
				case RelayClient::StageMap::Roof:
					aLevelStr = mApp->GetString("HEX_TEST_MAP_ROOF", "Roof");
					break;
				default:
					aLevelStr = mApp->GetString("RELAY_MATCH_LAWN", "Day Lawn");
					break;
				}
			}
		}
		else
		{
			aLevelStr = mApp->GetString("RELAY_MATCH_LAWN", "Day Lawn");
		}
	}
	else if (mApp->IsAdventureMode())
	{
		aLevelStr = std::string(PvzpStringTranslate("[LEVEL]")) + " " + mApp->GetStageString(mLevel);
	}
	else
	{
		aLevelStr = mApp->GetChallengeDisplayName(mApp->mGameMode);
		if (mApp->IsSurvivalMode() || mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND)
		{
			int aFlags = GetSurvivalFlagsCompleted();
			if (aFlags > 0)
			{
				std::string aFlagStr = mApp->Pluralize(aFlags, "[ONE_FLAG]", "[COUNT_FLAGS]");
				std::string aCompletedStr = PvzpReplaceString("[FLAGS_COMPLETED]", "{FLAGS}", aFlagStr);
				aLevelStr = std::format("{} - {}", PvzpStringTranslate(aLevelStr), aCompletedStr);
			}
		}
		else if (mApp->IsEndlessIZombie(mApp->mGameMode) || mApp->IsEndlessScaryPotter(mApp->mGameMode))
		{
			int aStreak = mChallenge->mSurvivalStage;
			if (mNextSurvivalStageCounter > 0)
			{
				aStreak++;
			}
			if (aStreak > 0)
			{
				std::string aStreakStr = PvzpReplaceNumberString("[ENDLESS_STREAK]", "{STREAK}", aStreak);
				aLevelStr = std::format("{} - {}", PvzpStringTranslate(aLevelStr), aStreakStr);
			}
		}
	}

	int aPosX = 780;
	int aPosY = 595;
	int anAlign = 2; // right
	if (HasProgressMeter())
	{
		// Place level name cleanly 3px above the progress bar so it never collides with Next Wave button.
		aPosX = 600 + Sexy::IMAGE_FLAGMETER->GetCelWidth() / 2;
		aPosY = WaveProgressMeterY - 3;
		anAlign = 1; // center
	}
	else if (HasNextWaveButton())
	{
		aPosX = NextWaveButtonRect(*this).mX - 12;
	}
	if (mChallenge->mChallengeState == ChallengeState::STATECHALLENGE_ZEN_FADING)
	{
		aPosY += PvzpAnimateCurve(50, 0, mChallenge->mChallengeStateCounter, 0, 50, PvzpCurves::CURVE_EASE_IN_OUT);
	}
	if (mApp->UsesRelayCombatRules())
		DockText(g, {600, aPosY - 14, 180, 16}, aLevelStr, 13, Color(224, 187, 98));
	else if (_Font* aLevelFont = RelaySlateUi::HudFont(14))
		BattleHud::DrawOutlinedString(g, aLevelStr, aPosX, aPosY, aLevelFont, Color(224, 187, 98), anAlign);
}

void Board::DrawNextWaveButton(Graphics* g)
{
	if (!HasNextWaveButton())
		return;

	const Rect aButton = NextWaveButtonRect(*this);
	const bool aReady = CanCallNextWave();
	const bool aHovered = aReady && mWidgetManager->mMouseIn &&
		aButton.Contains(mWidgetManager->mLastMouseX - mX, mWidgetManager->mLastMouseY - mY);
	std::string aLabel;
	if (mNextWaveCooldown > 0)
	{
		const int aSeconds = (mNextWaveCooldown - 1) / NEXT_WAVE_TICKS_PER_SECOND + 1;
		aLabel = std::to_string(aSeconds);
	}
	else if (mApp->IsClientShortcutKey(static_cast<KeyCode>('I')))
		aLabel = mApp->GetString("RELAY_NEXT_WAVE_WITH_KEY", "Next [I]");
	else
		aLabel = mApp->GetString("RELAY_NEXT_WAVE", "Next");

	if (mApp->mRelay || mApp->mAugmentTestActive)
	{
		DrawWaveMedallion(g, *mApp, aButton, 1.0f - float(mNextWaveCooldown) / NEXT_WAVE_COOLDOWN_TICKS,
			aHovered, aReady, aLabel);
		return;
	}
	Graphics stone(*g);
	stone.SetColorizeImages(!aReady);
	stone.SetColor(Color(170, 170, 170));
	DrawStoneButton(&stone, aButton.mX, aButton.mY, aButton.mWidth, aButton.mHeight, false, aHovered, aLabel);
}

void Board::DrawZenWheelBarrowButton(Graphics* g, int theOffsetY)
{
	Rect aButtonRect = GetShovelButtonRect();
	GetZenButtonRect(GameObjectType::OBJECT_TYPE_WHEELBARROW, aButtonRect);
	PottedPlant* aPlant = mApp->mZenGarden->GetPottedPlantInWheelbarrow();
	if (aPlant && mCursorObject->mCursorType != CursorType::CURSOR_TYPE_PLANT_FROM_WHEEL_BARROW)
	{
		if (mChallenge->mChallengeState == ChallengeState::STATECHALLENGE_ZEN_FADING)
		{
			g->DrawImage(Sexy::IMAGE_ZEN_WHEELBARROW, aButtonRect.mX - 7, aButtonRect.mY + theOffsetY - 3);
		}
		else
		{
			g->DrawImage(Sexy::IMAGE_ZEN_WHEELBARROW, aButtonRect.mX - 7, aButtonRect.mY + theOffsetY + 4);
		}

		if (aPlant->mPlantAge == PottedPlantAge::PLANTAGE_SMALL)
		{
			mApp->mZenGarden->DrawPottedPlant(g, aButtonRect.mX + 23, aButtonRect.mY + theOffsetY - 8, aPlant, 0.6f, true);
		}
		else if (aPlant->mPlantAge == PottedPlantAge::PLANTAGE_MEDIUM)
		{
			mApp->mZenGarden->DrawPottedPlant(g, aButtonRect.mX + 28, aButtonRect.mY + theOffsetY + 2, aPlant, 0.5f, true);
		}
		else
		{
			mApp->mZenGarden->DrawPottedPlant(g, aButtonRect.mX + 34, aButtonRect.mY + theOffsetY + 12, aPlant, 0.4f, true);
		}
	}
	else
	{
		g->DrawImage(Sexy::IMAGE_ZEN_WHEELBARROW, aButtonRect.mX - 7, aButtonRect.mY + theOffsetY - 3);
	}
}

void Board::DrawZenButtons(Graphics* g)
{
	int aOffsetY = 0;
	if (mChallenge->mChallengeState == ChallengeState::STATECHALLENGE_ZEN_FADING)
	{
		aOffsetY = PvzpAnimateCurve(50, 0, mChallenge->mChallengeStateCounter, 0, -72, PvzpCurves::CURVE_EASE_IN_OUT);
	}

	for (GameObjectType aTool = GameObjectType::OBJECT_TYPE_WATERING_CAN; aTool <= GameObjectType::OBJECT_TYPE_NEXT_GARDEN; aTool = (GameObjectType)(aTool + 1))
	{
		if (!CanUseGameObject(aTool))
			continue;

		Rect aButtonRect = GetShovelButtonRect();
		if (aTool == GameObjectType::OBJECT_TYPE_NEXT_GARDEN)
		{
			aButtonRect.mX = 564;
			if (!mMenuButton->mBtnNoDraw)
			{
				g->DrawImage(Sexy::IMAGE_ZEN_NEXTGARDEN, aButtonRect.mX + 2, aButtonRect.mY + aOffsetY);
			}
		}
		else
		{
			GetZenButtonRect(aTool, aButtonRect);
			const uint8_t aZenTrophyTier = SeedTrophyFrameStyle::ResolveBoardSeedFrameTrophyTier(this);
			Image* aZenToolImg = SeedTrophyFrameStyle::GetTrophyImage(Sexy::IMAGE_SHOVELBANK, aZenTrophyTier);
			g->DrawImage(aZenToolImg, aButtonRect.mX, aButtonRect.mY + aOffsetY);
			if (aZenTrophyTier > 0)
				SeedTrophyFrameStyle::DrawToolSlotTrophyOverlay(g,
					Rect(aButtonRect.mX, aButtonRect.mY + aOffsetY, aButtonRect.mWidth, aButtonRect.mHeight),
					aZenTrophyTier);
			if (static_cast<int>(mCursorObject->mCursorType) == static_cast<int>(CursorType::CURSOR_TYPE_WATERING_CAN) + static_cast<int>(aTool) - 6)
			{
				continue;  // skip drawing a tool currently held by the cursor
			}

			switch (aTool)
			{
			case GameObjectType::OBJECT_TYPE_WATERING_CAN:
				if (mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_GOLD_WATERINGCAN])
				{
					g->DrawImage(Sexy::IMAGE_WATERINGCANGOLD, aButtonRect.mX - 2, aButtonRect.mY + aOffsetY - 6);
				}
				else
				{
					g->DrawImage(Sexy::IMAGE_WATERINGCAN, aButtonRect.mX - 2, aButtonRect.mY + aOffsetY - 6);
				}
				break;
			case GameObjectType::OBJECT_TYPE_FERTILIZER:
			{
				uint32_t aPurchase = mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_FERTILIZER];
				int aCharges = aPurchase > PURCHASE_COUNT_OFFSET ? aPurchase - PURCHASE_COUNT_OFFSET : 0;
				if (aCharges == 0)
				{
					g->SetColorizeImages(true);
					g->SetColor(Color(96, 96, 96));
				}
				else if (mTutorialState == TutorialState::TUTORIAL_ZEN_GARDEN_FERTILIZE_PLANTS)
				{
					g->SetColorizeImages(true);
					g->SetColor(GetFlashingColor(mMainCounter, 75));
				}
				g->DrawImage(Sexy::IMAGE_FERTILIZER, aButtonRect.mX - 6, aButtonRect.mY + aOffsetY - 7);
				g->SetColorizeImages(false);

				std::string aChargeString = std::format("x{}", aCharges);
				PvzpDrawString(g, aChargeString, aButtonRect.mX + 64, aButtonRect.mY + aOffsetY + 65, Sexy::FONT_HOUSEOFTERROR16, Color::White, DS_ALIGN_RIGHT);
				break;
			}
			case GameObjectType::OBJECT_TYPE_BUG_SPRAY:
			{
				uint32_t aPurchase = mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_BUG_SPRAY];
				int aCharges = aPurchase > PURCHASE_COUNT_OFFSET ? aPurchase - PURCHASE_COUNT_OFFSET : 0;
				if (aCharges == 0)
				{
					g->SetColorizeImages(true);
					g->SetColor(Color(128, 128, 128));
				}
				g->DrawImage(Sexy::IMAGE_BUG_SPRAY, aButtonRect.mX, aButtonRect.mY + aOffsetY - 1);
				g->SetColorizeImages(false);

				std::string aChargeString = std::format("x{}", aCharges);
				PvzpDrawString(g, aChargeString, aButtonRect.mX + 64, aButtonRect.mY + aOffsetY + 65, Sexy::FONT_HOUSEOFTERROR16, Color::White, DS_ALIGN_RIGHT);
				break;
			}
			case GameObjectType::OBJECT_TYPE_PHONOGRAPH:
				g->DrawImage(Sexy::IMAGE_PHONOGRAPH, aButtonRect.mX + 2, aButtonRect.mY + aOffsetY + 2);
				break;
			case GameObjectType::OBJECT_TYPE_CHOCOLATE:
			{
				uint32_t aPurchase = mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_CHOCOLATE];
				int aCharges = aPurchase > PURCHASE_COUNT_OFFSET ? aPurchase - PURCHASE_COUNT_OFFSET : 0;
				if (aCharges == 0)
				{
					g->SetColorizeImages(true);
					g->SetColor(Color(128, 128, 128));
				}
				g->DrawImage(Sexy::IMAGE_CHOCOLATE, aButtonRect.mX + 6, aButtonRect.mY + aOffsetY + 4);
				g->SetColorizeImages(false);

				std::string aChargeString = std::format("x{}", aCharges);
				PvzpDrawString(g, aChargeString, aButtonRect.mX + 64, aButtonRect.mY + aOffsetY + 65, Sexy::FONT_HOUSEOFTERROR16, Color::White, DS_ALIGN_RIGHT);
				break;
			}
			case GameObjectType::OBJECT_TYPE_GLOVE:
				if (mCursorObject->mCursorType != CursorType::CURSOR_TYPE_PLANT_FROM_GLOVE &&
					mCursorObject->mCursorType != CursorType::CURSOR_TYPE_PLANT_FROM_WHEEL_BARROW)
				{
					g->DrawImage(Sexy::IMAGE_ZEN_GARDENGLOVE, aButtonRect.mX - 6, aButtonRect.mY + aOffsetY - 4);
				}
				break;
			case GameObjectType::OBJECT_TYPE_MONEY_SIGN:
				g->DrawImage(Sexy::IMAGE_ZEN_MONEYSIGN, aButtonRect.mX - 5, aButtonRect.mY + aOffsetY - 4);
				break;
			case GameObjectType::OBJECT_TYPE_WHEELBARROW:
				DrawZenWheelBarrowButton(g, aOffsetY);
				break;
			case GameObjectType::OBJECT_TYPE_TREE_FOOD:
			{
				uint32_t aPurchase = mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_TREE_FOOD];
				int aCharges = aPurchase > PURCHASE_COUNT_OFFSET ? aPurchase - PURCHASE_COUNT_OFFSET : 0;
				if (aCharges == 0)
				{
					g->SetColorizeImages(true);
					g->SetColor(Color(128, 128, 128));
				}
				if (!mChallenge->TreeOfWisdomCanFeed())
				{
					g->SetColorizeImages(true);
					g->SetColor(Color(128, 128, 128));
				}
				g->DrawImage(Sexy::IMAGE_TREEFOOD, aButtonRect.mX - 6, aButtonRect.mY + aOffsetY - 7);
				g->SetColorizeImages(false);

				std::string aChargeString = std::format("x{}", aCharges);
				PvzpDrawString(g, aChargeString, aButtonRect.mX + 64, aButtonRect.mY + aOffsetY + 65, Sexy::FONT_HOUSEOFTERROR16, Color::White, DS_ALIGN_RIGHT);
				break;
			}
			default:
				break;
			}
		}
	}
}

void Board::DrawShovel(Graphics* g)
{
	if (mApp->mGameMode != GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN && mApp->mGameMode != GameMode::GAMEMODE_TREE_OF_WISDOM)
	{
		if (mShowShovel)
		{
			Rect aShovelRect = GetShovelButtonRect();
			DrawShovel(g, *mApp, aShovelRect, GetSuperGloveButtonRect(), mCursorObject->mCursorType == CURSOR_TYPE_SHOVEL,
				mCursorObject->mCursorType == CURSOR_TYPE_GLOVE || mCursorObject->mCursorType == CURSOR_TYPE_PLANT_FROM_GLOVE,
				mSuperGloveCooldown, this);
		}
	}

	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN || mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM)
	{
		DrawZenButtons(g);
	}
}

void Board::DrawShovel(Graphics* g, LawnApp& app, const Rect& aShovelRect, const Rect& glove,
	bool shovelHeld, bool gloveHeld, int cooldown, Board* local, int trophyTierOverride)
{
	const uint8_t aTrophyTier = trophyTierOverride >= 0
		? static_cast<uint8_t>(std::clamp(trophyTierOverride, 0, 2))
		: SeedTrophyFrameStyle::ResolveBoardSeedFrameTrophyTier(local);
	g->DrawImage(SeedTrophyFrameStyle::GetTrophyImage(Sexy::IMAGE_SHOVELBANK, aTrophyTier), aShovelRect.mX, aShovelRect.mY);
	if (aTrophyTier > 0)
		SeedTrophyFrameStyle::DrawToolSlotTrophyOverlay(g, aShovelRect, aTrophyTier);

	if (glove.mWidth > 0)
		CoopHudView::DrawGlove(app, g, glove, false,
			gloveHeld,
			cooldown, local != nullptr, aTrophyTier);
	if (!shovelHeld)
	{
		if (local && local->mChallenge->mChallengeState == (ChallengeState)15)
		{
			g->SetColorizeImages(true);
			g->SetColor(GetFlashingColor(local->mMainCounter, 75));
		}
		g->DrawImage(Sexy::IMAGE_SHOVEL, aShovelRect.mX - 7, aShovelRect.mY - 3);
		g->SetColorizeImages(false);
	}

	if (local && (app.mGameScene == GameScenes::SCENE_PLAYING || local->mCutScene->IsInShovelTutorial()))
	{
		const auto& aSettings = app.mClientSettings;
		const std::string aLabel = app.GetClientShortcutLabel(aSettings.mShovelKeys);
		DrawShortcutLabel(g, aLabel, aShovelRect.mX + aShovelRect.mWidth - 3,
			aShovelRect.mY + aShovelRect.mHeight - 4, aShovelRect.mWidth - 6);
	}
}

void Board::DrawDebugText(Graphics* g)
{
	std::string aText;

	switch (mDebugTextMode)
	{
	case DebugTextMode::DEBUG_TEXT_NONE:
		break;

	case DebugTextMode::DEBUG_TEXT_ZOMBIE_SPAWN:
	{
		int aTime = mZombieCountDownStart - mZombieCountDown;
		float aCountDownFraction = static_cast<float>(aTime) / static_cast<float>(mZombieCountDownStart);

		aText += std::format("ZOMBIE SPAWNING DEBUG\n");
		aText += std::format("CurrentWave: {} of {}\n", mCurrentWave, mNumWaves);
		aText += std::format("TimeSinseLastSpawn: {} {}\n", aTime, aTime > 400 ? "" : "(too soon)");
		aText += std::format("ZombieCountDown: {}/{} ({:.0f}%)\n", mZombieCountDown, mZombieCountDownStart, aCountDownFraction);

		if (mZombieHealthToNextWave != -1)
		{
			int aTotalHealth = TotalZombiesHealthInWave(mCurrentWave - 1);
			int aHealthRange = std::max(mZombieHealthWaveStart - mZombieHealthToNextWave, 1);
			float aHealthFraction = static_cast<float>(mZombieHealthToNextWave - aTotalHealth + aHealthRange) / static_cast<float>(aHealthRange);
			aText += std::format("ZombieHealth: CurZombieHealth {} trigger {} ({:.0f}%)\n", aTotalHealth, mZombieHealthToNextWave, aHealthFraction * 100);
		}
		else
		{
			aText += std::format("ZombieHealth: before first wave\n");
		}

		if (mHugeWaveCountDown > 0)
		{
			aText += std::format("HugeWaveCountDown: {}\n", mHugeWaveCountDown);
		}

		Zombie* aBossZombie = GetBossZombie();
		if (aBossZombie)
		{
			aText += std::format("\nSpawn: {}\n", aBossZombie->mSummonCounter);
			aText += std::format("Stomp: {}\n", aBossZombie->mBossStompCounter);
			aText += std::format("Bungee: {}\n", aBossZombie->mBossBungeeCounter);
			aText += std::format("Head: {}\n", aBossZombie->mBossHeadCounter);
			aText += std::format("Health: {} of {}\n", aBossZombie->mBodyHealth, aBossZombie->mBodyMaxHealth);
		}

		break;
	}

	case DebugTextMode::DEBUG_TEXT_MUSIC:
	{
		aText += std::format("MUSIC DEBUG\n");
		aText += std::format("CurrentWave: {} of {}\n", mCurrentWave, mNumWaves);

		if (mApp->mMusic->mCurMusicFileMain == MusicFile::MUSIC_FILE_NONE)
		{
			aText += std::format("No music");
		}
		else
		{
			aText += std::format("Music Burst: ");

			if (mApp->mMusic->mMusicBurstState == MusicBurstState::MUSIC_BURST_OFF)
			{
				aText += std::format("Off");
			}
			else if (mApp->mMusic->mMusicBurstState == MusicBurstState::MUSIC_BURST_STARTING)
			{
				aText += std::format("Starting {}/{}", mApp->mMusic->mBurstStateCounter, 400);
			}
			else if (mApp->mMusic->mMusicBurstState == MusicBurstState::MUSIC_BURST_ON)
			{
				aText += std::format("On at least until {}/{}", mApp->mMusic->mBurstStateCounter, 800);
			}
			else if (mApp->mMusic->mMusicBurstState == MusicBurstState::MUSIC_BURST_FINISHING)
			{
				aText += std::format("Finishing {}/{}", mApp->mMusic->mBurstStateCounter, 400);
			}

			if (mApp->mMusic->mMusicDrumsState == MusicDrumsState::MUSIC_DRUMS_OFF)
			{
				aText += std::format(", Drums off");
			}
			else if (mApp->mMusic->mMusicDrumsState == MusicDrumsState::MUSIC_DRUMS_ON_QUEUED)
			{
				aText += std::format(", Drums queued on");
			}
			else if (mApp->mMusic->mMusicDrumsState == MusicDrumsState::MUSIC_DRUMS_ON)
			{
				aText += std::format(", Drums on");
			}
			else if (mApp->mMusic->mMusicDrumsState == MusicDrumsState::MUSIC_DRUMS_OFF_QUEUED)
			{
				aText += std::format(", Drums queued off");
			}
			else if (mApp->mMusic->mMusicDrumsState == MusicDrumsState::MUSIC_DRUMS_FADING)
			{
				aText += std::format(", Drums fading off {}/{}", mApp->mMusic->mDrumsStateCounter, 50);
			}
			aText += std::format("\n");
		}

		break;
	}

	case DebugTextMode::DEBUG_TEXT_MEMORY:
		aText += std::format("MEMORY DEBUG\n");
		aText += std::format("attachments {}\n", mApp->mEffectSystem->mAttachmentHolder->mAttachments.mSize);
		aText += std::format("emitters {}\n", mApp->mEffectSystem->mParticleHolder->mEmitters.mSize);
		aText += std::format("particles {}\n", mApp->mEffectSystem->mParticleHolder->mParticles.mSize);
		aText += std::format("particle systems {}\n", mApp->mEffectSystem->mParticleHolder->mParticleSystems.mSize);
		aText += std::format("trails {}\n", mApp->mEffectSystem->mTrailHolder->mTrails.mSize);
		aText += std::format("reanimation {}\n", mApp->mEffectSystem->mReanimationHolder->mReanimations.mSize);
		aText += std::format("zombies {}\n", mZombies.mSize);
		aText += std::format("plants {}\n", mPlants.mSize);
		aText += std::format("projectiles {}\n", mProjectiles.mSize);
		aText += std::format("coins {}\n", mCoins.mSize);
		aText += std::format("lawn mowers {}\n", mLawnMowers.mSize);
		aText += std::format("grid items {}\n", mGridItems.mSize);
		break;

	case DebugTextMode::DEBUG_TEXT_COLLISION:
		aText += std::format("COLLISION DEBUG\n");
		break;

	default:
		PVZP_ASSERT(false);
		break;
	}

	g->SetFont(FONT_PICO129);
	if (!aText.empty())
	{
		g->SetColor(Color::Black);
		g->DrawStringWordWrapped(aText, 10, 89);
		g->DrawStringWordWrapped(aText, 11, 91);
		g->DrawStringWordWrapped(aText, 9, 90);
		g->DrawStringWordWrapped(aText, 11, 90);
		g->SetColor(Color(255, 255, 255));
		g->DrawStringWordWrapped(aText, 10, 90);
	}
}

void Board::DrawDebugObjectRects(Graphics* g)
{
	if (mDebugTextMode != DebugTextMode::DEBUG_TEXT_COLLISION)
		return;

	{
		for (Plant* aPlant : mPlants)
		{
			if (aPlant->mDead)
				continue;
			Rect aRect = aPlant->GetPlantRect();
			g->SetColor(Color(0, 255, 0));
			g->DrawRect(aRect);

			Rect aAttackRect = aPlant->GetPlantAttackRect(PlantWeapon::WEAPON_PRIMARY);
			if (aAttackRect.mWidth < BOARD_WIDTH)
			{
				g->SetColor(Color(255, 0, 0));
				g->DrawRect(aAttackRect);
			}

			Rect aSecondaryRect = aPlant->GetPlantAttackRect(PlantWeapon::WEAPON_SECONDARY);
			if (aSecondaryRect.mWidth < BOARD_WIDTH)
			{
				g->SetColor(Color(255, 0, 128));
				g->DrawRect(aSecondaryRect);
			}
		}
	}
	{
		for (Zombie* aZombie : mZombies)
		{
			if (aZombie->mDead)
				continue;
			if (!aZombie->IsDeadOrDying())
			{
				Rect aRect = aZombie->GetZombieRect();
				g->SetColor(Color(0, 255, 0));
				g->DrawRect(aRect);

				Rect aAttackRect = aZombie->GetZombieAttackRect();
				g->SetColor(Color(255, 0, 0));
				g->DrawRect(aAttackRect);
			}
		}
	}
	{
		for (LawnMower* aLawnMower : mLawnMowers)
		{
			if (aLawnMower->mDead)
				continue;
			Rect aAttackRect = aLawnMower->GetLawnMowerAttackRect();
			g->SetColor(Color(255, 0, 0));
			g->DrawRect(aAttackRect);
		}
	}
	{
		for (Projectile* aProjectile : mProjectiles)
		{
			if (aProjectile->mDead)
				continue;
			g->SetColor(Color(255, 0, 0));
			Rect aDamageRect = aProjectile->GetProjectileRect();
			g->DrawRect(aDamageRect);
		}
	}
}

namespace
{
struct CellHudSlot
{
	Plant* carrier = nullptr;
	Plant* pumpkin = nullptr;
	Plant* main = nullptr;
};

struct ZombieArmorSegment
{
	int hp = 0;
	int maxHp = 0;
};
}

std::vector<BattleHud::PlantCell> Board::CollectPlantHud()
{
	std::vector<BattleHud::PlantCell> cells;
	cells.reserve(std::min<size_t>(mPlants.mSize, MAX_GRID_SIZE_X * MAX_GRID_SIZE_Y));
	const Rect aLawnRect(0, 0, mWidth, mHeight);
	std::array<std::array<CellHudSlot, MAX_GRID_SIZE_X>, MAX_GRID_SIZE_Y> aGrid{};

	for (Plant* aPlant : mPlants)
	{
		if (SolarSageSideTable::Locked(aPlant->mSeedType, aPlant->mState) ||
			aPlant->mDead || aPlant->mSquished || !aPlant->mVisible || !aPlant->mIsOnBoard ||
			aPlant->mOnBungeeState != PlantOnBungeeState::NOT_ON_BUNGEE ||
			aPlant->mPlantHealth <= 0 || aPlant->mPlantMaxHealth <= 0)
		{
			continue;
		}
		if (aPlant->mRow < 0 || aPlant->mRow >= MAX_GRID_SIZE_Y ||
			aPlant->mPlantCol < 0 || aPlant->mPlantCol >= MAX_GRID_SIZE_X)
		{
			continue;
		}

		const SeedType aSeed = (aPlant->mSeedType == SeedType::SEED_IMITATER && aPlant->mImitaterType != SeedType::SEED_NONE)
			? aPlant->mImitaterType
			: aPlant->mSeedType;
		if (aSeed == SeedType::SEED_INSTANT_COFFEE)
			continue;

		CellHudSlot& aSlot = aGrid[aPlant->mRow][aPlant->mPlantCol];
		if (aSeed == SeedType::SEED_FLOWERPOT || aSeed == SeedType::SEED_LILYPAD)
		{
			if (!aSlot.carrier)
				aSlot.carrier = aPlant;
		}
		else if (aSeed == SeedType::SEED_PUMPKINSHELL)
		{
			if (!aSlot.pumpkin)
				aSlot.pumpkin = aPlant;
		}
		else
		{
			if (!aSlot.main)
				aSlot.main = aPlant;
		}
	}

	auto aCollectPlantElements = [&](const CellHudSlot& theSlot, std::array<BattleHud::ElementReadout, 2>& theOut) -> int {
		int aCount = 0;
		auto aTryAdd = [&](const ZombieElementComponent& theElem) {
			if (aCount >= 2)
				return;
			BattleHud::ElementReadout aReadout{};
			if (!BattleHud::ReadElementComponent(theElem, aReadout))
				return;
			if (aCount == 1 && theOut[0].type == aReadout.type)
				return;
			theOut[aCount++] = aReadout;
		};
		auto aInspectPlant = [&](Plant* thePlant) {
			if (!thePlant || aCount >= 2)
				return;
			const auto anId = static_cast<PlantID>(mPlants.DataArrayGetID(thePlant));
			if (const auto aSnow = mPlantElements.find(anId); aSnow != mPlantElements.end())
			{
				if (!(IsFireElementPlant(thePlant->mSeedType) && aSnow->second.slot.type == ElementType::Ice))
					aTryAdd(aSnow->second.slot);
			}
			if (HasAcidRainMutator() && !IsRelayScorePrep())
			{
				const auto& exposures = Weather::Get(*this).plants;
				if (const auto rain = exposures.find(anId); rain != exposures.end()) aTryAdd(rain->second.element);
			}
		};
		aInspectPlant(theSlot.pumpkin);
		aInspectPlant(theSlot.main);
		aInspectPlant(theSlot.carrier);
		return aCount;
	};

	constexpr int aInnerW = 42;
	constexpr int aFrameW = aInnerW + 2;

	for (int aRow = 0; aRow < MAX_GRID_SIZE_Y; ++aRow)
	{
		for (int aCol = 0; aCol < MAX_GRID_SIZE_X; ++aCol)
		{
			const CellHudSlot& aSlot = aGrid[aRow][aCol];
			if (!aSlot.carrier && !aSlot.pumpkin && !aSlot.main)
				continue;

			Plant* aBase = aSlot.carrier ? aSlot.carrier : (aSlot.main ? aSlot.main : aSlot.pumpkin);
			const int aBaseSlideY = FloatRoundToInt(SnowSlideOffset(aBase));
			Rect aBaseRect = aBase->GetPlantRect();
			aBaseRect.mY += aBaseSlideY;

			// Compute full tile + plant union hit bounds across all plants in this cell.
			Rect aCellBounds(aBase->mX, aBase->mY + aBaseSlideY, aBase->mWidth, aBase->mHeight);
			auto aExpandBounds = [&](Plant* thePlant) {
				if (!thePlant)
					return;
				Rect r = thePlant->GetPlantRect();
				r.mY += FloatRoundToInt(SnowSlideOffset(thePlant));
				const int x1 = std::min(aCellBounds.mX, r.mX);
				const int y1 = std::min(aCellBounds.mY, r.mY);
				const int x2 = std::max(aCellBounds.mX + aCellBounds.mWidth, r.mX + r.mWidth);
				const int y2 = std::max(aCellBounds.mY + aCellBounds.mHeight, r.mY + r.mHeight);
				aCellBounds = Rect(x1, y1, x2 - x1, y2 - y1);
			};
			aExpandBounds(aSlot.carrier);
			aExpandBounds(aSlot.main);
			aExpandBounds(aSlot.pumpkin);
			if (!aLawnRect.Intersects(aCellBounds))
				continue;

			int aCenterX = aBase->mX + aBase->mWidth / 2;
			if (aSlot.main && aSlot.main->mSeedType == SeedType::SEED_COBCANNON)
			{
				const Rect aCobRect = aSlot.main->GetPlantRect();
				aCenterX = aCobRect.mX + aCobRect.mWidth / 2;
			}
			const int anAnchorY = aBaseRect.mY + aBaseRect.mHeight - 6;

			std::array<BattleHud::ElementReadout, 2> aElems{};
			const int aElemCount = aCollectPlantElements(aSlot, aElems);

			BattleHud::PlantCellTrackConfig aTrackCfg{};
			if (aSlot.carrier) aTrackCfg.carrier = {aSlot.carrier->mPlantHealth, aSlot.carrier->mPlantMaxHealth, aSlot.carrier->mArmorHealth, aSlot.carrier->mArmorMaxHealth, true};
			if (aSlot.pumpkin) aTrackCfg.pumpkin = {aSlot.pumpkin->mPlantHealth, aSlot.pumpkin->mPlantMaxHealth, aSlot.pumpkin->mArmorHealth, aSlot.pumpkin->mArmorMaxHealth, true};
			if (aSlot.main)
			{
				aTrackCfg.main = {aSlot.main->mPlantHealth, aSlot.main->mPlantMaxHealth, aSlot.main->mArmorHealth, aSlot.main->mArmorMaxHealth, true};
				aTrackCfg.mainIsBonkChoy = aSlot.main->mSeedType == SEED_BONKCHOY;
				aTrackCfg.bonkEnergy = aSlot.main->mBonkEnergy;
				aTrackCfg.bonkPulse = aSlot.main->mBonkEnergy >= 10000 && mMainCounter % 60 < 30;
				aTrackCfg.sunCritChargePercent = aSlot.main->MakesSun() ? aSlot.main->mSunCritChargePercent : 0;
			}
			const bool aHasSunCharge = aTrackCfg.sunCritChargePercent > 0;
			const bool aAllFull = aTrackCfg.carrier.IsFull() && aTrackCfg.main.IsFull() && aTrackCfg.pumpkin.IsFull() && !aHasSunCharge;

			// Assemble tracks top-to-bottom via shared BattleHud::BuildPlantCellTracks.
			std::array<BattleHud::PlantTrack, 6> aTracks{};
			const int aTrackCount = BattleHud::BuildPlantCellTracks(aTrackCfg, aTracks);
			if (aTrackCount <= 0)
				continue;

			const Rect aFrame = BattleHud::ComputePlantCellFrameRect(aCenterX, anAnchorY,
				std::span<const BattleHud::PlantTrack>(aTracks.data(), static_cast<size_t>(aTrackCount)), aInnerW);
			cells.push_back({aRow, aCol, aCellBounds, aFrame,
				aAllFull, aSlot.carrier, aSlot.pumpkin, aSlot.main, aTracks, aTrackCount, aElems, aElemCount});
		}
	}
	return cells;
}

bool Board::IsRenderItemBeforeLightningOverlay(RenderObjectType theType, bool theIsUncollectedSun)
{
	switch (theType)
	{
	case RenderObjectType::RENDER_ITEM_COIN:
		return theIsUncollectedSun;
	case RenderObjectType::RENDER_ITEM_CURSOR_PREVIEW:
	case RenderObjectType::RENDER_ITEM_BOTTOM_UI:
	case RenderObjectType::RENDER_ITEM_COIN_BANK:
	case RenderObjectType::RENDER_ITEM_TOP_UI:
	case RenderObjectType::RENDER_ITEM_SCREEN_FADE:
		return false;
	default:
		return true;
	}
}

bool Board::IsPointInFog(float theX, float theY)
{
	const auto fog = FogVisual();
	if (!fog.left)
		return false;
	return LawnEnvironment::IsPointInFog(fog, mGridCelFog, mApp && mApp->Is3DAccelerated(), theX, theY);
}

bool Board::IsPointInLightningDarkness(float theX, float theY, int theDarkAlpha,
	std::span<const LawnEnvironment::LightSource> theLights) const
{
	return LawnEnvironment::IsPointInLightningDarkness(theX, theY, theDarkAlpha, theLights);
}

bool Board::IsCellOccluded(int theCol, int theRow, int theDarkAlpha,
	std::span<const LawnEnvironment::LightSource> theLights)
{
	const float cx = static_cast<float>(GridToPixelX(theCol, theRow) + LAWN_TILE_WIDTH / 2);
	const float cy = static_cast<float>(GridToPixelY(theCol, theRow) + 45);
	return IsPointInFog(cx, cy) || IsPointInLightningDarkness(cx, cy, theDarkAlpha, theLights);
}

bool Board::IsZombieHudOccluded(Zombie* theZombie, int theDarkAlpha,
	std::span<const LawnEnvironment::LightSource> theLights)
{
	if (!theZombie)
		return true;
	const bool prototype = theZombie->IsPrototypePuppeteerUnit();
	const bool bush = IsWidescreenBushActiveForRow(theZombie->mRow) && theZombie->mPosX > WidescreenBush::kHudSuppressX;
	const float altitude = prototype ? -theZombie->GetPrototypeStageLift() : 0.0f;
	const float visualX = theZombie->mPosX + theZombie->GetKnockbackDrawOffset();
	const float visualY = theZombie->mPosY + SnowSlideOffset(theZombie);
	const float cx = visualX + 44.0f;
	const float cy = visualY - altitude + 55.0f;
	return !PuppeteerVisuals::Visible(altitude, IsPointInFog(cx, cy),
		IsPointInLightningDarkness(cx, cy, theDarkAlpha, theLights),
		bush, static_cast<float>(theZombie->GetWidescreenSpawnFadeAlpha()));
}

void Board::DrawPlantGridHUD(Graphics* g, const Point& theMouse, bool theCanShowValue)
{
	const bool aAlwaysShowFull = mApp->mClientSettings.mAlwaysShowFullHpBars;
	const int aDarkAlpha = RelayLightningDarkAlpha();
	const auto aLights = aDarkAlpha >= 180 ? LightningLightCenters() : std::vector<LawnEnvironment::LightSource>{};
	for (const auto& aSlot : CollectPlantHud())
	{
		const auto& [aRow, aCol, aCellBounds, frame, aAllFull, carrier, pumpkin, main,
			aTracks, aTrackCount, aElems, aElemCount] = aSlot;
		if (IsCellOccluded(aCol, aRow, aDarkAlpha, aLights))
			continue;
		const int aFrameX = frame.mX, aFrameY = frame.mY, aFrameW = frame.mWidth;
		const int aInnerW = aFrameW - 2;
		const bool aHovered = (theCanShowValue && aCellBounds.Contains(theMouse.mX, theMouse.mY)) ||
			PlantStatusView::IsBoardCellRevealed(*this, aRow, aCol);
		const bool aShowHp = mApp->mClientSettings.mShowHealthBars;
		const bool aHideHealth = !aAlwaysShowFull && aAllFull && aElemCount == 0 && !aHovered;
		// Charge is the bottom track. Keep it visible without exposing full HP or armor.
		const int aFirstTrack = aHideHealth ? aTrackCount - 1 : 0;
		if (aHideHealth && aTracks[aFirstTrack].color != BattleHud::COLOR_SUN_CRIT)
			continue;

		const bool aShowElemTip = mApp->mClientSettings.mShowElementAndTooltip;

		if (aShowHp)
		{
			BattleHud::DrawPlantCellTracks(g, frame,
				std::span<const BattleHud::PlantTrack>(aTracks.data(), static_cast<size_t>(aTrackCount)), aFirstTrack);
		}

		if (aShowElemTip)
			BattleHud::DrawDualElementBar(g, aFrameX, aFrameY, aInnerW,
				std::span<const BattleHud::ElementReadout>(aElems.data(), static_cast<size_t>(aElemCount)));
	}
}

void Board::DrawZombieHUD(Graphics* g, const Point& theMouse, bool theCanShowValue)
{
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_INVISIGHOUL)
		return;

	const Rect aLawnRect(0, 0, mWidth, mHeight);
	const bool aHasFinalExecution = mApp->GetRelayPerks().HasEffect(RelayPerkEffect::FinalExecution, SEED_NONE);

	const int darkAlpha = RelayLightningDarkAlpha();
	const auto lights = darkAlpha >= 180 ? LightningLightCenters() : std::vector<LawnEnvironment::LightSource>{};
	for (Zombie* aZombie : mZombies)
	{
		if (!aZombie->mVisible || aZombie->IsDeadOrDying() || !aZombie->IsOnBoard() ||
			aZombie->mZombieType == ZombieType::ZOMBIE_BOSS ||
			aZombie->mZombieHeight == ZombieHeight::HEIGHT_GETTING_BUNGEE_DROPPED ||
			aZombie->mBodyHealth <= 0 || aZombie->mBodyMaxHealth <= 0)
		{
			continue;
		}
		if (IsZombieHudOccluded(aZombie, darkAlpha, lights))
			continue;
		const bool prototype = aZombie->IsPrototypePuppeteerUnit();
		const float altitude = prototype ? -aZombie->GetPrototypeStageLift() : 0.0f;
		const float visualX = aZombie->mPosX + aZombie->GetKnockbackDrawOffset();
		const float visualY = aZombie->mPosY + SnowSlideOffset(aZombie);
		const auto* st = prototype ? PuppeteerSideTable::TryGet(*aZombie) : nullptr;
		if (prototype && (!st || st->departureReady || aZombie->IsPrototypeTransit()))
			continue;
		auto* body = prototype ? mApp->ReanimationTryToGet(aZombie->mBodyReanimID) : nullptr;
		const auto layout = prototype ? PuppeteerVisuals::Layout(visualX, visualY, altitude,
			st->boss == 1 && body && body->TrackExists("anchor_shoulder")) : Rect{};

		Rect aBounds = aZombie->GetZombieRect();
		aBounds.mY += FloatRoundToInt(SnowSlideOffset(aZombie));
		aBounds.mX += static_cast<int>(std::lround(aZombie->GetKnockbackDrawOffset()));
		if (!prototype && !aLawnRect.Intersects(aBounds))
			continue;

		const bool aIsLarge = aZombie->mZombieType == ZombieType::ZOMBIE_GARGANTUAR ||
			aZombie->mZombieType == ZombieType::ZOMBIE_REDEYE_GARGANTUAR ||
			aZombie->mZombieType == ZombieType::ZOMBIE_ZAMBONI ||
			aZombie->mZombieType == ZombieType::ZOMBIE_CATAPULT;
		const int aInnerW = prototype ? layout.mWidth - 2 : (aIsLarge ? 48 : 44);
		const int aFrameW = aInnerW + 2;
		const int aCenterX = prototype ? layout.mX + aFrameW / 2 : aBounds.mX + aBounds.mWidth / 2;
		const int aBarY = aZombie->GetHealthBarY(aBounds.mY - 6);

		// Collect Type-1 headgear armor slots (inner-left -> outer-right so damage drains right-to-left).
		std::array<ZombieArmorSegment, 3> aT1Segs{};
		int aT1Count = 0;
		if (aZombie->mHelmHealth > 0 && aZombie->mHelmMaxHealth > 0)
			aT1Segs[aT1Count++] = {aZombie->mHelmHealth, aZombie->mHelmMaxHealth};
		if (aZombie->mExtraHelmHealth > 0)
		{
			const int aExtraMax = std::max(aZombie->mExtraHelmHealth, aZombie->ExtraHelmMaxHealth());
			if (aExtraMax > 0)
				aT1Segs[aT1Count++] = {aZombie->mExtraHelmHealth, aExtraMax};
		}
		if (aZombie->mFlyingHealth > 0 && aZombie->mFlyingMaxHealth > 0)
			aT1Segs[aT1Count++] = {aZombie->mFlyingHealth, aZombie->mFlyingMaxHealth};

		// Type-2 handheld armor (newspaper, screen door, ladder).
		const bool aHasT2 = aZombie->mShieldHealth > 0 && aZombie->mShieldMaxHealth > 0;

		int aTrackCount = 1; // Bottom body HP track is always present.
		int aSumTrackH = 4;
		if (aT1Count > 0)
		{
			++aTrackCount;
			aSumTrackH += 3;
		}
		if (aHasT2)
		{
			++aTrackCount;
			aSumTrackH += 3;
		}

		const int aFrameH = prototype ? layout.mHeight : aSumTrackH + (aTrackCount - 1) + 2;
		const int aFrameX = aCenterX - aFrameW / 2;
		const int aFrameBottomY = prototype ? layout.mY + aFrameH : aBarY + 4;
		const int aFrameY = aFrameBottomY - aFrameH;

		const auto hud = PuppeteerVisuals::Layers(prototype, mApp->mClientSettings.mShowHealthBars,
			mApp->mClientSettings.mShowElementAndTooltip);
		const bool aShowElemTip = hud.elements;
		if (hud.prototypeHealth)
		{
			const bool exposed = st->boss == 1 && aZombie->PrototypeVulnerable();
			PuppeteerVisuals::DrawHealth(*g, layout, float(aZombie->mBodyHealth) / aZombie->mBodyMaxHealth,
				st->boss == 1 && !exposed);
			if (exposed && st->window > 0 && !st->travelTicks)
			{
				BattleHud::DrawBeveledRect(g, aFrameX, aFrameY + 10, aFrameW, 8, 1, BattleHud::COLOR_HUD_FRAME);
				BattleHud::DrawHBarFill(g, aFrameX + 1, aFrameY + 11, aInnerW, 6,
					float(st->window - st->tick) / st->window, Color(190, 115, 245));
			}
		}
		else if (hud.standardHealth)
		{
			BattleHud::DrawBeveledRect(g, aFrameX, aFrameY, aFrameW, aFrameH, 1, BattleHud::COLOR_HUD_FRAME);
			const int aInnerX = aFrameX + 1;
			int aCursorY = aFrameY + 1;

			// Top track: Type-2 handheld armor.
			if (aHasT2)
			{
				const float aT2Ratio = static_cast<float>(aZombie->mShieldHealth) / static_cast<float>(aZombie->mShieldMaxHealth);
				BattleHud::DrawHBarFill(g, aInnerX, aCursorY, aInnerW, 3, aT2Ratio, BattleHud::COLOR_ARMOR_T2);
				aCursorY += 4;
			}

			// Middle track: Type-1 headgear segmented armor.
			if (aT1Count > 0)
			{
				std::array<float, 3> ratios{};
				for (int i = 0; i < aT1Count; ++i)
					ratios[i] = static_cast<float>(aT1Segs[i].hp) / aT1Segs[i].maxHp;
				BattleHud::DrawHelmetSegments(g, aInnerX, aCursorY, aInnerW, std::span(ratios).first(aT1Count));
				aCursorY += 4;
			}

			// Bottom track: Body HP + optional FinalExecution threshold overlay.
			const bool aShowsExecution = aZombie->mDeathMarks > 0 || aHasFinalExecution;
			const int anExecutePercent = aShowsExecution ? aZombie->FinalExecutionThresholdPercent() : 0;
			const float aBodyRatio = static_cast<float>(aZombie->mBodyHealth) / static_cast<float>(aZombie->mBodyMaxHealth);
			BattleHud::DrawHBarFill(g, aInnerX, aCursorY, aInnerW, 4, aBodyRatio, BattleHud::COLOR_ZOMBIE_HP, anExecutePercent);

			// Incoming relay zombie marker on the left of the frame.
			if (mIncomingRelayZombies.contains(ZombieGetID(aZombie)))
			{
				const int aMarkerX = aFrameX - 13;
				const int aMarkerY = aFrameBottomY - 5;
				BattleHud::DrawBeveledRect(g, aMarkerX, aMarkerY - 4, 11, 9, 1, BattleHud::COLOR_HUD_FRAME);
				g->SetColor(BattleHud::COLOR_ARMOR_T2);
				g->DrawLine(aMarkerX + 2, aMarkerY, aMarkerX + 8, aMarkerY);
				g->DrawLine(aMarkerX + 2, aMarkerY, aMarkerX + 5, aMarkerY - 3);
				g->DrawLine(aMarkerX + 2, aMarkerY, aMarkerX + 5, aMarkerY + 3);
			}
		}

		// Floating dual element bar above the main frame.
		std::array<BattleHud::ElementReadout, 2> aElems{};
		const int aElemCount = BattleHud::ReadZombieElements(*aZombie, aElems);
		const int aTopSlotY = aShowElemTip
			? BattleHud::DrawDualElementBar(g, aFrameX, aFrameY, aInnerW,
				std::span<const BattleHud::ElementReadout>(aElems.data(), static_cast<size_t>(aElemCount)))
			: aFrameY;

		// Shock vulnerability icon on the right of the frame.
		if (aShowElemTip && aZombie->mElementReactions.mShockedVulnTimer > 0)
		{
			ZombieStatusMeter::DrawShockIcon(*g, aFrameX + aFrameW + 3, aFrameBottomY - 8);
		}

		const Rect aHudHitRect(aFrameX, aTopSlotY, aFrameW, aFrameBottomY - aTopSlotY);
		const float aHoverY = static_cast<float>(aBounds.mY + aBounds.mHeight / 2);
		if (aShowElemTip && theCanShowValue &&
			!IsPointInFog(static_cast<float>(aCenterX), aHoverY) &&
			!IsPointInLightningDarkness(static_cast<float>(aCenterX), aHoverY, darkAlpha, lights) &&
			(aBounds.Contains(theMouse.mX, theMouse.mY) || aHudHitRect.Contains(theMouse.mX, theMouse.mY)))
		{
			mDockedPlantHud.Clear();
			mPendingHudHover.Clear();
			mPendingHudHover.active = true;
			mPendingHudHover.anchorCenterX = aCenterX;
			mPendingHudHover.topSlotY = aTopSlotY;
			mPendingHudHover.mainFrameBottomY = aFrameBottomY;
			mPendingHudHover.highlightFrame = Rect(aFrameX, aFrameY, aFrameW, aFrameH);
			mPendingHudHover.highlightRadius = 1;

			if (aHasT2)
				mPendingHudHover.rows.push_back({BattleHud::COLOR_ARMOR_T2, std::to_string(aZombie->mShieldHealth)});
			if (aT1Count > 0)
			{
				std::string aT1Text;
				for (int i = 0; i < aT1Count; ++i)
				{
					if (i > 0)
						aT1Text += '+';
					aT1Text += std::to_string(aT1Segs[i].hp);
				}
				mPendingHudHover.rows.push_back({BattleHud::COLOR_ARMOR_T1, std::move(aT1Text)});
			}
			mPendingHudHover.rows.push_back({BattleHud::COLOR_ZOMBIE_HP, std::to_string(aZombie->mBodyHealth)});
			for (int i = 0; i < aElemCount; ++i)
				mPendingHudHover.rows.push_back({BattleHud::ElementColor(aElems[i].type), std::to_string(aElems[i].percent) + "%"});
		}
	}
}

void Board::DrawHealthBars(Graphics* g)
{
	Graphics aGraphics(*g);
	const Point aMouse(mWidgetManager->mLastMouseX - mX, mWidgetManager->mLastMouseY - mY);
	const bool aBlockedByPlantUi = PlantStatusView::IsBoardDetailPanelOpen(*this) ||
		PlantStatusView::IsPointInBoardFloatingCard(*this, aMouse.mX, aMouse.mY);
	const bool aCanShowValue = mWidgetManager->mMouseIn && mApp->mActive &&
		!IsPointBlockedByTopHud(aMouse.mX, aMouse.mY) && !aBlockedByPlantUi;

	mPendingHudHover.Clear();
	if (mApp->mClientSettings.mShowHealthBars || mApp->mClientSettings.mShowElementAndTooltip)
		DrawPlantGridHUD(&aGraphics, aMouse, aCanShowValue);
	if (CanShowPlantStatus())
	{
		UpdatePlantInfoHover(StageHasPool(), StageHasRoof());
		DrawPlantInfoHint(&aGraphics);
	}
	if (mApp->mClientSettings.mShowHealthBars || mApp->mClientSettings.mShowElementAndTooltip)
		DrawZombieHUD(&aGraphics, aMouse, aCanShowValue);

	const bool aShowingLocalLawn = !mApp->mRelay || (!mApp->mRelay->SpectatorSnapshot() && !mApp->mRelay->HasSyncV2SpectatorView());
	if (aShowingLocalLawn && mApp->mGameMode != GameMode::GAMEMODE_CHALLENGE_INVISIGHOUL &&
		ZombieCcImmunitySideTable::IsSystemEnabled(this) &&
		ZombieCcImmunitySideTable::HasBoardVisuals(this))
	{
		const Rect aLawnRect(0, 0, mWidth, mHeight);
		const bool aShowHealthBars = mApp->mClientSettings.mShowHealthBars;
		const bool aShowElements = mApp->mClientSettings.mShowElementAndTooltip;
		const bool aReducedFx = mApp->mClientSettings.mReduceHighWaveEffects;
		const int aCcDarkAlpha = RelayLightningDarkAlpha();
		const auto aCcLights = aCcDarkAlpha >= 180 ? LightningLightCenters() : std::vector<LawnEnvironment::LightSource>{};
		for (Zombie* aZombie : mZombies)
		{
			if (!aZombie->mVisible || aZombie->IsDeadOrDying() || !aZombie->IsOnBoard() ||
				aZombie->mZombieType == ZombieType::ZOMBIE_BOSS ||
				aZombie->mZombieHeight == ZombieHeight::HEIGHT_GETTING_BUNGEE_DROPPED ||
				aZombie->mBodyHealth <= 0 || aZombie->mBodyMaxHealth <= 0)
				continue;
			if (IsZombieHudOccluded(aZombie, aCcDarkAlpha, aCcLights))
				continue;
			if (!ZombieCcImmunitySideTable::TryGet(*aZombie))
				continue;

			Rect aBounds = aZombie->GetZombieRect();
			aBounds.mY += FloatRoundToInt(SnowSlideOffset(aZombie));
			aBounds.mX += static_cast<int>(std::lround(aZombie->GetKnockbackDrawOffset()));
			if (!aLawnRect.Intersects(aBounds))
				continue;

			const bool aIsLarge = aZombie->mZombieType == ZombieType::ZOMBIE_GARGANTUAR ||
				aZombie->mZombieType == ZombieType::ZOMBIE_REDEYE_GARGANTUAR ||
				aZombie->mZombieType == ZombieType::ZOMBIE_ZAMBONI ||
				aZombie->mZombieType == ZombieType::ZOMBIE_CATAPULT;
			const int aFrameW = (aIsLarge ? 48 : 44) + 2;
			const int aCenterX = aBounds.mX + aBounds.mWidth / 2;
			const int aBarY = aZombie->GetHealthBarY(aBounds.mY - 6);
			const int aFrameX = aCenterX - aFrameW / 2;
			const int aFrameBottomY = aBarY + 4;
			int aShieldCx = aCenterX;
			int aShieldCy = aBarY - 6;
			if (aShowHealthBars)
			{
				const bool aHasIncoming = mIncomingRelayZombies.contains(ZombieGetID(aZombie));
				aShieldCx = aFrameX - (aHasIncoming ? 24 : 11);
				aShieldCy = aFrameBottomY - 6;
			}
			else if (aShowElements)
			{
				std::array<BattleHud::ElementReadout, 2> aElems{};
				if (BattleHud::ReadZombieElements(*aZombie, aElems) > 0)
				{
					const bool aHasT1 = (aZombie->mHelmHealth > 0 && aZombie->mHelmMaxHealth > 0) ||
						(aZombie->mExtraHelmHealth > 0 && std::max(aZombie->mExtraHelmHealth, aZombie->ExtraHelmMaxHealth()) > 0) ||
						(aZombie->mFlyingHealth > 0 && aZombie->mFlyingMaxHealth > 0);
					const bool aHasT2 = aZombie->mShieldHealth > 0 && aZombie->mShieldMaxHealth > 0;
					const int aTrackCount = 1 + (aHasT1 ? 1 : 0) + (aHasT2 ? 1 : 0);
					const int aSumTrackH = 4 + (aHasT1 ? 3 : 0) + (aHasT2 ? 3 : 0);
					const int aFrameH = aSumTrackH + (aTrackCount - 1) + 2;
					const int aFrameY = aFrameBottomY - aFrameH;
					aShieldCx = aFrameX - 11;
					aShieldCy = aFrameY - 5;
				}
			}
			const float aBurstCx = static_cast<float>(aBounds.mX) + static_cast<float>(aBounds.mWidth) * 0.5f;
			const float aBurstCy = static_cast<float>(aBounds.mY) + static_cast<float>(aBounds.mHeight) * 0.5f;
			ZombieCcImmunitySideTable::DrawZombieOverlay(&aGraphics, *aZombie,
				aShieldCx, aShieldCy, aBurstCx, aBurstCy, mMainCounter, aReducedFx);
		}
		ZombieCcImmunitySideTable::DrawBoardPopups(&aGraphics, *this, aCcDarkAlpha, aCcLights);
	}

	if (mPendingHudHover.active && !mPendingHudHover.placeLeftOfAnchor)
	{
		BattleHud::DrawBeveledOutline(&aGraphics,
			mPendingHudHover.highlightFrame.mX, mPendingHudHover.highlightFrame.mY,
			mPendingHudHover.highlightFrame.mWidth, mPendingHudHover.highlightFrame.mHeight,
			mPendingHudHover.highlightRadius, BattleHud::COLOR_HOVER_HIGHLIGHT);
	}
}

WidescreenBush::BushContext Board::MakeWidescreenBushContext() const
{
	return {
		mBackground,
		mApp ? mApp->mGameMode : GameMode::GAMEMODE_ADVENTURE,
		HasFullPool(),
		HasSnowSkating(),
		MapThemeManager::ToUint8(EffectiveBoardMapTheme(*this)),
	};
}

bool Board::IsWidescreenBushActive() const
{
	if (!mApp || !mApp->mClientSettings.mEnableWidescreenBush)
		return false;
	auto* display = mApp->mGLInterface.get();
	if (!display || !display->HasPanoramicViewport() || display->mLogicalWidth <= static_cast<float>(BOARD_WIDTH))
		return false;
	return WidescreenBush::GetWidescreenBushProfile(MakeWidescreenBushContext()).IsEnabled();
}

bool Board::IsWidescreenBushActiveForRow(int theRow) const
{
	return IsWidescreenBushActive() && WidescreenBush::BushController::IsLandRow(MakeWidescreenBushContext(), theRow);
}

bool Board::ShouldHideWidescreenBush() const
{
	if (!mApp)
		return true;
	if (mApp->mGameScene == GameScenes::SCENE_LEVEL_INTRO)
		return true;
	if (mCutScene && mCutScene->mSeedChoosing)
		return true;
	if (mApp->mSeedChooserScreen && mApp->mSeedChooserScreen->mMouseVisible)
		return true;
	if (mShakeCounter <= 0 && std::abs(mX) > 2)
		return true;
	return false;
}

bool Board::IsWidescreenNonBushFadeActive() const
{
	if (!mApp || mApp->mGameScene != GameScenes::SCENE_PLAYING)
		return false;
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN ||
		mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZOMBIQUARIUM)
		return false;
	auto* display = mApp->mGLInterface.get();
	if (!display || !display->HasPanoramicViewport() || display->mLogicalWidth <= static_cast<float>(BOARD_WIDTH))
		return false;
	return !WidescreenBush::GetWidescreenBushProfile(MakeWidescreenBushContext()).IsEnabled();
}

void Board::UpdateWidescreenBush()
{
	if (!IsWidescreenBushActive())
		return;
	mWidescreenBush.Configure(MakeWidescreenBushContext());
	const bool aHide = ShouldHideWidescreenBush();
	mWidescreenBush.UpdateVisibility(0.01f, aHide);
	mWidescreenBush.UpdateTimers(0.01f);

	if (mApp->mGameScene != GameScenes::SCENE_PLAYING || aHide)
		return;

	for (Zombie* aZombie : mZombies)
	{
		if (!aZombie->mVisible || aZombie->IsDeadOrDying() || !aZombie->IsOnBoard() ||
			aZombie->mZombieType == ZombieType::ZOMBIE_BOSS ||
			aZombie->mZombieHeight == ZombieHeight::HEIGHT_GETTING_BUNGEE_DROPPED)
			continue;
		if (!mWidescreenBush.IsRowActive(aZombie->mRow))
			continue;
		if (aZombie->mPosX >= 775.0f && aZombie->mPosX <= 825.0f)
		{
			const uint32_t aId = static_cast<uint32_t>(mZombies.DataArrayGetID(aZombie));
			if (mWidescreenBush.mTriggeredZombies.insert(aId).second)
			{
				bool aPlaySound = false;
				mWidescreenBush.TriggerRustle(aZombie->mRow, aPlaySound);
				if (aPlaySound)
				{
					// Placeholder sound using FOLEY_GRASSSTEP; reserved for dedicated SOUND_BUSH_RUSTLE.
					mApp->PlayFoley(FoleyType::FOLEY_GRASSSTEP);
				}
			}
		}
	}
	if (mWidescreenBush.mTriggeredZombies.size() > 128)
	{
		std::erase_if(mWidescreenBush.mTriggeredZombies, [this](uint32_t id) {
			Zombie* z = ZombieTryToGet(static_cast<ZombieID>(id));
			return !z || z->IsDeadOrDying() || z->mPosX < 760.0f;
		});
	}
}

void Board::DrawWidescreenBush(Graphics* g)
{
	if (!IsWidescreenBushActive())
		return;
	mWidescreenBush.Configure(MakeWidescreenBushContext());
	if (ShouldHideWidescreenBush())
	{
		mWidescreenBush.mVisibilityAlpha = 0.0f;
		return;
	}
	const float aViewportRightX = static_cast<float>(g->mClipRect.mX + g->mClipRect.mWidth) - g->mTransX;
	mWidescreenBush.Draw(*mApp, g, aViewportRightX);
}

void Board::DrawFadeOut(Graphics* g)
{
	if (mBoardFadeOutCounter < 0 || IsSurvivalStageWithRepick())
		return;

	int anAlpha = PvzpAnimateCurve(200, 0, mBoardFadeOutCounter, 0, 255, PvzpCurves::CURVE_LINEAR);
	if (mLevel == 9 || mLevel == 19 || mLevel == 29 || mLevel == 39 || mLevel == 49)
	{
		g->SetColor(Color(0, 0, 0, anAlpha));
	}
	else
	{
		g->SetColor(Color(255, 255, 255, anAlpha));
	}
	g->FillFullScreenRect(Rect(0, 0, mWidth, mHeight));
}

void Board::DrawTopRightUI(Graphics* g)
{
	UpdateTopHudMenu();
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
	{
		if (mChallenge->mChallengeState == STATECHALLENGE_ZEN_FADING)
		{
			mMenuButton->mY = PvzpAnimateCurve(50, 0, mChallenge->mChallengeStateCounter, -10, -50, PvzpCurves::CURVE_EASE_IN_OUT);
			mStoreButton->mX = PvzpAnimateCurve(50, 0, mChallenge->mChallengeStateCounter, 678, 800, PvzpCurves::CURVE_EASE_IN_OUT);
		}
		else
		{
			mMenuButton->mY = -10;
			mStoreButton->mX = 678;
		}
	}

	if (mTutorialState == TutorialState::TUTORIAL_ZEN_GARDEN_COMPLETED)
	{
		g->SetColorizeImages(true);
		g->SetColor(GetFlashingColor(mMainCounter, 75));
	}
	Graphics menuGraphics(*g);
	if (CoopHudView::GetLayout(*mApp).IsWide())
		menuGraphics.Translate(-mX, -mY);
	mMenuButton->Draw(&menuGraphics);
	g->SetColorizeImages(false);

	if (mStoreButton && mApp->mGameMode != GameMode::GAMEMODE_CHALLENGE_LAST_STAND)
	{
		if (mTutorialState == TutorialState::TUTORIAL_ZEN_GARDEN_VISIT_STORE)
		{
			g->SetColorizeImages(true);
			g->SetColor(GetFlashingColor(mMainCounter, 75));
		}
		mStoreButton->Draw(g);
		g->SetColorizeImages(false);
	}
}

namespace
{
constexpr int RelayStageClearMs = 5000;
constexpr int RelayFinishHudSlideMs = 180;
}

void Board::DrawUIBottom(Graphics* g)
{
	if (mBackground == BackgroundType::BACKGROUND_ZOMBIQUARIUM)
	{
		int aWaveTime = std::abs(static_cast<int>((mMainCounter / 8) % 22) - 11);
		g->SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
		g->DrawImageCel(Sexy::IMAGE_WAVESIDE, 0, 40, aWaveTime);
		g->DrawImageCel(Sexy::IMAGE_WAVECENTER, 160, 40, aWaveTime);
		g->DrawImageCel(Sexy::IMAGE_WAVECENTER, 320, 40, aWaveTime);
		g->DrawImageCel(Sexy::IMAGE_WAVECENTER, 480, 40, aWaveTime);
		//PvzpDrawImageCelScaled(g, Sexy::IMAGE_WAVESIDE, 800, 40, 0, aWaveTime, -1.0f, 1.0f);
		PvzpDrawImageCelScaled(
			g, Sexy::IMAGE_WAVESIDE, 800, 40, aWaveTime % Sexy::IMAGE_WAVESIDE->mNumCols,
			aWaveTime / Sexy::IMAGE_WAVESIDE->mNumCols, -1.0f, 1.0f
		);
		g->SetDrawMode(Graphics::DRAWMODE_NORMAL);
	}

	if (mBackground == BackgroundType::BACKGROUND_GREENHOUSE || mBackground == BackgroundType::BACKGROUND_ZOMBIQUARIUM)
	{
		g->SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
		g->DrawImage(
			IMAGE_BACKGROUND_GREENHOUSE_OVERLAY,
			Rect(0, 0, BOARD_WIDTH, BOARD_HEIGHT),
			Rect(0, 0, IMAGE_BACKGROUND_GREENHOUSE_OVERLAY->mWidth, IMAGE_BACKGROUND_GREENHOUSE_OVERLAY->mHeight)
		);
		g->SetDrawMode(Graphics::DRAWMODE_NORMAL);
	}

	Graphics aHud(*g);
	if (mApp->IsRelayRoomMatch())
	{
		const auto& aRelay = *mApp->mRelay;
		const auto aFinish = aRelay.GetRoom().finish;
		if (aFinish != RelayClient::FinishKind::None)
		{
			const int aElapsed = RelayStageClearMs - static_cast<int>(std::min<uint64_t>(RelayStageClearMs, aRelay.GetFinishRemainingMs()));
			if (aFinish != RelayClient::FinishKind::StageClear || aElapsed >= RelayFinishHudSlideMs)
				return;
			aHud.Translate(0, -(mSeedBank->mHeight + 12) * aElapsed / RelayFinishHudSlideMs);
			g = &aHud;
		}
	}

	if (mApp->mGameScene != GameScenes::SCENE_ZOMBIES_WON)
	{
		if ((!mApp->mSeedChooserScreen || !mApp->mSeedChooserScreen->IsWatchingRelaySetup()) && mSeedBank->BeginDraw(g))
		{
			mSeedBank->Draw(g);
			mSeedBank->EndDraw(g);
			if (mApp->mRelay && mApp->IsRelayRoomMatch())
			{
				const auto& aRoom = mApp->mRelay->GetRoom();
				if (aRoom.finish == RelayClient::FinishKind::None && (aRoom.phase == 'P' || aRoom.phase == 'F'))
					DrawRelayProgress(g, true, false);
			}
		}

		if (mAdvice->mMessageStyle == MessageStyle::MESSAGE_STYLE_SLOT_MACHINE)
		{
			mAdvice->Draw(g);
		}
	}

	if (!IsCoopHost() || mApp->mGameScene != SCENE_PLAYING)
		DrawShovel(g);
	DrawCoopBattleHud(g);
	if (!StageHasFog() && !IsWidescreenBushActive())
	{
		DrawCoopSoloHud(g);
		DrawTopRightUI(g);
	}
}

void Board::DrawUICoinBank(Graphics* g, bool theChoosingSeeds)
{
	if (!theChoosingSeeds && (mCoinBankFadeCount <= 0 ||
		(mApp->mGameScene != GameScenes::SCENE_PLAYING && mApp->mCrazyDaveState == CrazyDaveState::CRAZY_DAVE_OFF)))
		return;

	int aPosX = 57;
	int aPosY = 599 - Sexy::IMAGE_COINBANK->GetHeight();
	if (!theChoosingSeeds && (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN || mApp->mCrazyDaveState != CrazyDaveState::CRAZY_DAVE_OFF))
	{
		aPosX = 450 - mX;
	}
	g->SetColorizeImages(true);
	const int anAlpha = theChoosingSeeds ? 255 : std::clamp(255 * mCoinBankFadeCount / 15, 0, 255);
	g->SetColor(Color(255, 255, 255, anAlpha));
	g->DrawImage(Sexy::IMAGE_COINBANK, aPosX, aPosY);

	g->SetColor(Color(180, 255, 90, anAlpha));
	g->SetFont(Sexy::FONT_CONTINUUMBOLD14);
	std::string aCoinLabel = mApp->GetMoneyString(mApp->GetCoinBalance());
	g->DrawString(aCoinLabel, aPosX + 116 - Sexy::FONT_CONTINUUMBOLD14->StringWidth(aCoinLabel), aPosY + 24);
	g->SetColorizeImages(false);
}

LawnEnvironment::Fog Board::FogVisual()
{
	if (!StageHasFog() || Weather::IsFogSuppressed(*this))
		return LawnEnvironment::Fog{};
	return LawnEnvironment::Fog{
		LeftFogColumn(), mFogOffset, static_cast<int>(mMainCounter % LawnEnvironment::FogPeriod)};
}

int LawnEnvironment::FogMaxAlpha(int column, int left)
{
	return column == left ? 200 : 255;
}

void LawnEnvironment::ClearFogAroundPlant(FogGrid& grid, const Fog& fog, SeedType seed, int column, int row, int bonus, int amount)
{
	if (seed != SEED_PLANTERN && seed != SEED_TORCHWOOD)
		return;
	const auto& definition = GetPlantDefinition(seed);
	const int horizontalRadius = seed == SEED_PLANTERN ? definition.mFogHorizontalRadius + bonus : 1;
	const int verticalRadius = seed == SEED_PLANTERN ? definition.mFogVerticalRadius + bonus : 1;
	const int aFogOffsetX = (fog.offset + 50) / 100;
	const int aStartX = std::max(column - horizontalRadius - aFogOffsetX, fog.left);
	const int aEndX = std::min(column + horizontalRadius - aFogOffsetX, MAX_GRID_SIZE_X - 1);
	const int aStartY = std::max(row - verticalRadius, 0);
	const int aEndY = std::min(row + verticalRadius, MAX_GRID_SIZE_Y);

	for (int x = aStartX; x <= aEndX; x++)
	{
		for (int y = aStartY; y <= aEndY; y++)
		{
			int aDistX = abs(x + aFogOffsetX - column);
			int aDistY = abs(y - row);
			if (aDistX + aDistY >= horizontalRadius + verticalRadius)
				continue;

			grid[x][y] = std::max(grid[x][y] - amount, 0);
		}
	}
}

void Board::UpdateFog()
{
	const auto aFog = FogVisual();
	if (!aFog.left)
		return;

	int aFogFadeInSpeed = 3;
	int aFogFadeOutSpeed = mScoreFogEntryLeft > 0 ? 255 : 6;
	if (mFogBlownCountDown > 0 && mFogBlownCountDown < 2000)
	{
		aFogFadeInSpeed = 1;
		aFogFadeOutSpeed = 2;
	}
	else if (mFogBlownCountDown > 0)
	{
		aFogFadeInSpeed = 20;
		aFogFadeOutSpeed = 40;
	}

	for (int x = aFog.left; x < MAX_GRID_SIZE_X; x++)
	{
		for (int y = 0; y < MAX_GRID_SIZE_Y + 1; y++)
		{
			int aFogMax = LawnEnvironment::FogMaxAlpha(x, aFog.left);
			mGridCelFog[x][y] = std::min(mGridCelFog[x][y] + aFogFadeInSpeed, aFogMax);
		}
	}

	for (Plant* aPlant : mPlants)
	{
		if (aPlant->mDead)
			continue;
		if (aPlant->NotOnGround())
			continue;

		const int aBonus = aPlant->mSeedType == SEED_PLANTERN ? aPlant->ActiveStarEffects().planternFogBonusTiles : 0;
		LawnEnvironment::ClearFogAroundPlant(mGridCelFog, aFog, aPlant->mSeedType,
			aPlant->mPlantCol, aPlant->mRow, aBonus, aFogFadeOutSpeed);
	}
}

bool Board::HasVisibleFog()
{
	if (IsRelayScorePrep() || !StageHasFog() || Weather::IsFogSuppressed(*this))
		return false;
	const float anOriginOffset = mApp->Is3DAccelerated() ? -15.0f : -5.0f;
	for (int aCol = LeftFogColumn(); aCol < MAX_GRID_SIZE_X; ++aCol)
	{
		if (aCol * LAWN_TILE_WIDTH + mFogOffset + anOriginOffset >= BOARD_WIDTH)
			break;
		for (int aRow = 0; aRow <= MAX_GRID_SIZE_Y; ++aRow)
			if (mGridCelFog[aCol][aRow] > 0)
				return true;
	}
	return false;
}

void Board::DrawFog(Graphics* g)
{
	LawnEnvironment::DrawFog(g, FogVisual(), mGridCelFog, mGridCelLook, mApp->Is3DAccelerated());
}

void LawnEnvironment::DrawFog(Graphics* g, const Fog& fog, const FogGrid& grid, const FogLooks& looks, bool aIs3DAccelerated)
{
	Image* aImageFog = aIs3DAccelerated ? Sexy::IMAGE_FOG : Sexy::IMAGE_FOG_SOFTWARE;
	if (!aImageFog || aImageFog->mNumCols <= 0 || aImageFog->mNumRows <= 0 ||
		fog.left < FogLeftMin || fog.left > FogLeftMax)
		return;

	const int aCelCount = aIs3DAccelerated ? std::min(8, aImageFog->mNumCols) : aImageFog->mNumCols;
	float aTime = static_cast<float>(fog.phase) * PI * 2;
	g->SetColorizeImages(true);
	for (int x = fog.left; x < MAX_GRID_SIZE_X; x++)
	{
		for (int y = 0; y < MAX_GRID_SIZE_Y + 1; y++)
		{
			int aFadeAmount = grid[x][y];
			if (aFadeAmount == 0)
				continue;

			// fog shape of the cell; the extra row 6 reuses row 0's shape
			int aCelLook = looks[x][y % MAX_GRID_SIZE_Y];
			const int aCelCol = aCelLook % aCelCount;
			const float aPosX = FogColumnX(fog, x, aIs3DAccelerated);
			const float aPosY = FogRowY(y, aIs3DAccelerated);
			float aPhaseX = 6 * PI * x / MAX_GRID_SIZE_X;
			float aPhaseY = 6 * PI * y / (MAX_GRID_SIZE_Y + 1);
			float aMotion = 13 + 4 * sin(aTime / 900 + aPhaseY) + 8 * sin(aTime / 500 + aPhaseX);

			int aColorVariant = 255 - aCelLook * 1.5 - aMotion * 1.5;
			int aLightnessVariant = 255 - aCelLook - aMotion;
			if (!aIs3DAccelerated)
			{
				aColorVariant = 255;
				aLightnessVariant = 255;
			}

			g->SetColor(Color(aColorVariant, aColorVariant, aLightnessVariant, aFadeAmount));
			g->DrawImageCel(aImageFog, aPosX, aPosY, aCelCol, 0);

			if (x == MAX_GRID_SIZE_X - 1)
			{
				g->DrawImageCel(aImageFog, aPosX + LAWN_TILE_WIDTH, aPosY, aCelCol, 0);
			}
		}
	}
	g->SetColorizeImages(false);
}

bool Board::IsScaryPotterDaveTalking()
{
	return mApp->IsScaryPotterLevel() && mNextSurvivalStageCounter > 0 && mApp->mCrazyDaveState != CrazyDaveState::CRAZY_DAVE_OFF;
}

enum class RelayTooltipSide { Below, Right };

static void DrawRelayTooltip(Graphics* g, const Rect& theAnchor, std::string_view theText, RelayTooltipSide theSide,
	const Rect& theBounds = Rect(0, 0, BOARD_WIDTH, BOARD_HEIGHT))
{
	Graphics aTip(*g);
	_Font* aFont = FONT_PICO129;
	constexpr int aPadding = 6;
	const int aHeight = aFont->GetHeight() + 6;
	const bool aRight = theSide == RelayTooltipSide::Right;
	const int aLeft = theBounds.mX + (aRight ? aPadding : 8);
	const int aRightEdge = theBounds.mX + theBounds.mWidth - 8;
	const int aPreferredX = aRight ? std::max(aLeft, theAnchor.mX + theAnchor.mWidth + 5) : aLeft;
	const int aWidth = std::min(aFont->StringWidth(theText) + 2 * aPadding, aRightEdge - aPreferredX);
	if (aWidth <= 2 * aPadding || theBounds.mHeight < aHeight)
		return;
	const int anX = aRight ? aPreferredX : std::clamp(theAnchor.mX + (theAnchor.mWidth - aWidth) / 2, aLeft, aRightEdge - aWidth);
	const int aPreferredY = aRight ? theAnchor.mY + (theAnchor.mHeight - aHeight) / 2 : theAnchor.mY + theAnchor.mHeight + 5;
	const int aY = std::clamp(aPreferredY, theBounds.mY, theBounds.mY + theBounds.mHeight - aHeight);
	aTip.SetColor(Color(255, 255, 200));
	aTip.FillRect(anX, aY, aWidth, aHeight);
	aTip.SetColor(Color::Black);
	aTip.DrawRect(anX, aY, aWidth - 1, aHeight - 1);
	aTip.ClipRect(anX + aPadding, aY + 1, aWidth - 2 * aPadding, aHeight - 2);
	aTip.SetFont(aFont);
	aTip.DrawString(theText, anX + aPadding, aY + 3 + aFont->GetAscent());
}

static void DrawRelayPortraitLabel(Graphics* g, const Rect& bounds, std::string_view text, _Font* font,
	const Color& color, float scale)
{
	const int width = font->StringWidth(text);
	const int height = font->GetHeight();
	if (bounds.mWidth <= 0 || bounds.mHeight <= 0 || width <= 0 || height <= 0)
		return;
	scale = std::min({scale, static_cast<float>(bounds.mWidth) / width, static_cast<float>(bounds.mHeight) / height});
	const int x = bounds.mX + bounds.mWidth / 2;
	const int y = bounds.mY + bounds.mHeight / 2 + static_cast<int>(std::lround((font->GetAscent() - height / 2) * scale));
	Graphics label(*g);
	label.ClipRect(bounds);
	label.SetScale(scale, scale, x + label.mTransX, y + label.mTransY);
	PvzpDrawString(&label, text, x, y, font, color, DS_ALIGN_CENTER);
}

void Board::ReportRelayKill(Zombie* theZombie)
{
	if ((theZombie->mZombieType == ZOMBIE_BOSS && IsRelayZombossStage()) ||
		theZombie->mZombieType == ZOMBIE_PUPPETEER ||
		theZombie->mZombieType == ZOMBIE_PUPPET)
		return;
	// Single-player sandbox in score test mode has no relay connection, so it credits the
	// kill-value sun pool locally and never sends anything to a server.
	if (mApp->mAugmentTestActive && !mApp->IsRelayRoomMatch())
	{
		if (IsRelayScoreMode() && mApp->mGameScene == SCENE_PLAYING && !theZombie->mMindControlled &&
			theZombie->mFromWave != Zombie::ZOMBIE_WAVE_CUTSCENE && mRelayCreditedKills.insert(ZombieGetID(theZombie)).second)
			CreditScoreModeZombieKill(theZombie, false);
		return;
	}
	if (!mApp->IsRelayRoomMatch() || !mApp->mRelay || mApp->mGameScene != SCENE_PLAYING ||
		theZombie->mMindControlled || theZombie->mFromWave == Zombie::ZOMBIE_WAVE_CUTSCENE)
		return;

	mRelayLastKillX = static_cast<int>(theZombie->mPosX) + 40;
	mRelayLastKillY = static_cast<int>(theZombie->mPosY) + 40;
	const int owner = mApp->mPlantCombatOwner;
	if (HasSnowSkating() && owner > 0 && !IsLocalPlantOwner(owner))
	{
		ReportRelayCharmKill(theZombie, owner);
		return;
	}
	const auto id = ZombieGetID(theZombie);
	if (!mApp->mRelay->IsTransferring(id) && mRelayCreditedKills.insert(id).second)
	{
		mApp->mRelay->ReportKill(*theZombie);
		if (IsRelayScoreMode())
			CreditScoreModeZombieKill(theZombie, false);
	}
}

void Board::ReportRelayCharmKill(Zombie* theZombie, int theOwnerSeat)
{
	if (!theZombie || PuppeteerSideTable::IsUnit(theZombie->mZombieType) ||
		!mApp->IsRelayRoomMatch() || !mApp->mRelay || mApp->mGameScene != SCENE_PLAYING ||
		theZombie->mMindControlled || theZombie->mFromWave == Zombie::ZOMBIE_WAVE_CUTSCENE ||
		theZombie->IsVaseDropTarget() || theOwnerSeat <= 0)
		return;

	const auto id = ZombieGetID(theZombie);
	if (!mApp->mRelay->IsTransferring(id) && mRelayCreditedKills.insert(id).second)
	{
		int aScoreValueBp = 0;
		if (IsRelayScoreMode() && theZombie->mZombieType != ZOMBIE_BACKUP_DANCER &&
			theZombie->mZombieType != ZOMBIE_IMP && theZombie->mZombieType != ZOMBIE_YETI)
		{
			aScoreValueBp = theZombie->ScoreModeValueBp();
			// Enemy sun bp accumulates on the upper seat's lawn (where the kill occurred), while 1.5x score routes to charm owner!
			if (aScoreValueBp > 0)
			{
				int bpGain = 0;
				if (theZombie->mNoSunDrop)
				{
					if (theZombie->mRelayedNoSunDrop)
						bpGain = aScoreValueBp * ScoreModeRules::RushBreachRescueBpPercent() / 100;
				}
				else if (IsRelayScoreEndless())
				{
					bpGain = aScoreValueBp * ScoreModeRules::P4SustainBpPercent() / 100;
				}
				else
				{
					bpGain = aScoreValueBp;
				}
				if (bpGain > 0)
					AddScoreModeKillSun(theZombie, bpGain);
			}
		}
		mApp->mRelay->ReportCharmKillXp(*theZombie, theOwnerSeat, aScoreValueBp);
	}
}

void Board::NotifyCharmReinforcement(int theRow, bool theFromLeft)
{
	if (theRow < 0 || theRow >= MAX_GRID_SIZE_Y)
		return;
	mCharmArrivalPulses.push_back({theRow, theFromLeft, mEffectCounter});
	std::string aText = mApp->GetString("RELAY_CHARM_ARRIVAL", "Teammate's charmed reinforcement arrived on lane {ROW}");
	const std::string aLane = std::to_string(theRow + 1);
	if (const size_t aPos = aText.find("{ROW}"); aPos != std::string::npos)
		aText.replace(aPos, 5, aLane);
	DisplayAdvice(aText, MessageStyle::MESSAGE_STYLE_HINT_TALL_FAST, AdviceType::ADVICE_NONE);
}

void Board::NotifyCharmKillXp(int theSourceSeat, uint32_t theXpAmount)
{
	if (theXpAmount == 0)
		return;
	std::string aText = mApp->GetString("RELAY_CHARM_KILL_XP", "Charmed ally at seat {SEAT} earned +{XP} XP");
	if (const size_t aPos = aText.find("{SEAT}"); aPos != std::string::npos)
		aText.replace(aPos, 6, std::to_string(theSourceSeat));
	if (const size_t aPos = aText.find("{XP}"); aPos != std::string::npos)
		aText.replace(aPos, 4, std::to_string(theXpAmount));
	DisplayAdvice(aText, MessageStyle::MESSAGE_STYLE_HINT_TALL_FAST, AdviceType::ADVICE_NONE);
}

int Board::BeginReedChain()
{
	// One shot can have six segments plus a ring. Evict whole shots, never a
	// single link in the middle, and leave the ordinary Shock budget untouched.
	std::array<bool, MaxReedChains + 1> used{};
	int oldest = 0;
	for (const auto& arc : mLightningArcs)
	{
		if (!oldest) oldest = arc.reedChain;
		used[arc.reedChain] = true;
	}
	for (int id = 1; id <= MaxReedChains; ++id)
		if (!used[id]) return id;
	std::erase_if(mLightningArcs, [oldest](const auto& arc) { return arc.reedChain == oldest; });
	return oldest;
}

void Board::AddLightningArcVfx(float theX1, float theY1, float theX2, float theY2, Color theColor, int theTicks, int reedChain)
{
	if (!reedChain && std::ranges::count(mLightningArcs, 0, &LightningArcVfx::reedChain) >= 24)
		mLightningArcs.erase(std::ranges::find(mLightningArcs, 0, &LightningArcVfx::reedChain));
	const int maxTicks = std::max(1, theTicks);
	mLightningArcs.push_back({theX1, theY1, theX2, theY2, theColor, theTicks, maxTicks, reedChain});
	if (RelaySyncV2::IsSyncV2CaptureActive())
		RelaySyncV2::TapLightningArc(*this, theX1, theY1, theX2, theY2,
			static_cast<uint8_t>(std::clamp(theColor.mRed, 0, 255)),
			static_cast<uint8_t>(std::clamp(theColor.mGreen, 0, 255)),
			static_cast<uint8_t>(std::clamp(theColor.mBlue, 0, 255)), maxTicks, reedChain);
}

namespace
{
MemoryImage* ReedBoltTexture(int frame)
{
	static const std::string paths[] = {
		"ext_plants/lightningreed/lr_bolt_1.png", "ext_plants/lightningreed/lr_bolt_2.png",
		"ext_plants/lightningreed/lr_bolt_3.png", "ext_plants/lightningreed/lr_bolt_4.png",
		"ext_plants/lightningreed/lr_ult_bolt_1.png", "ext_plants/lightningreed/lr_ult_bolt_2.png",
		"ext_plants/lightningreed/lr_ult_bolt_3.png", "ext_plants/lightningreed/lr_ult_bolt_4.png"
	};
	if (!gLawnApp || !gLawnApp->mGLInterface || !ImageLib::HasExtension(paths[frame])) return nullptr;
	// ImageLib owns the cache. A valid header alone doesn't guarantee a decodable payload.
	auto* image = ImageLib::ExtensionImage(paths[frame]);
	if (!image || !gLawnApp->mGLInterface->CreateImageTexture(image) ||
		!image->mRenderData || image->mRenderData->mTextureScale != 2) return nullptr;
	return image;
}

void DrawLightningBoltSprite(Graphics* g, Image* img, float x1, float y1, float x2, float y2,
	float thicknessMult, bool flipY, int alpha, int mode = Graphics::DRAWMODE_NORMAL)
{
	const float dx = x2 - x1, dy = y2 - y1;
	const float dist = std::hypot(dx, dy);
	if (!img || img->mWidth <= 0 || dist < 4.0f) return;
	// BltMatrix centers the quad. ExtensionImage already divides both dimensions by two.
	// (dx,dy)/dist is the unit vector for atan2(dy,dx), exact even on vertical strikes.
	const float sy = flipY ? -thicknessMult : thicknessMult;
	SexyTransform2D matrix;
	matrix.m00 = dx / img->mWidth;
	matrix.m10 = dy / img->mWidth;
	matrix.m01 = -dy / dist * sy;
	matrix.m11 = dx / dist * sy;
	Graphics bolt(*g);
	bolt.SetLinearBlend(true);
	bolt.SetColorizeImages(true);
	bolt.SetDrawMode(mode);
	bolt.SetColor(Color(255, 255, 255, std::clamp(alpha, 0, 255)));
	bolt.DrawImageMatrix(img, matrix, (x1 + x2) * .5f, (y1 + y2) * .5f);
}

bool DrawReedBolt(Graphics* g, const Board::LightningArcVfx& arc, bool sky, bool reduced)
{
	const float y1 = sky ? -20.0f : arc.y1;
	const float distance = std::hypot(arc.x2 - arc.x1, arc.y2 - y1);
	if (distance < 4) return true;
	const int elapsed = arc.maxTimer - arc.timer;
	const bool branch = sky && elapsed >= 7;
	const int step = (elapsed - (branch ? 7 : 0)) / 3;
	// Quantize exactly like the shared spectator record. No gameplay RNG.
	const auto quant = [](float v) { return static_cast<uint32_t>(std::lround(v * 8)); };
	const uint32_t seed = (quant(arc.x1) * 747796405u ^ quant(arc.y1) * 2891336453u ^
		quant(arc.x2) * 277803737u ^ quant(arc.y2) * 2654435761u) >> 16;
	const int frame = sky ? (branch ? 6 : 4) + step % 2 : int((seed + step) % 4);
	auto* img = ReedBoltTexture(frame);
	if (!img) return false;
	const bool flip = sky ? branch && (step & 1) : (((seed >> (2 + step % 4)) ^ (step / 4)) & 1) != 0;
	const float weight = arc.color.mRed == 49 ? 1.25f : arc.color.mRed == 50 ? .78f : 1.f;
	const float thickness = sky ? (branch ? 1.15f : 1.25f) :
		std::clamp(.75f + distance / 320.f, .85f, 1.15f) * weight;
	const int alpha = std::min(255, (255 * arc.timer + 5) / 10);
	DrawLightningBoltSprite(g, img, arc.x1, y1, arc.x2, arc.y2, thickness, flip, alpha);
	if (reduced) return true;
	if (sky && elapsed < 3)
		DrawLightningBoltSprite(g, img, arc.x1, y1, arc.x2, arc.y2, thickness, flip, 110, Graphics::DRAWMODE_ADDITIVE);
	return true;
}
}

void Board::DrawLightningArcs(Graphics* g)
{
	DrawLightningArcs(g, mLightningArcs, mEffectCounter);
}

void Board::DrawLightningArcs(Graphics* g, std::span<const LightningArcVfx> arcs, uint32_t tick)
{
	if (arcs.empty())
		return;
	Graphics anArcG(*g);
	anArcG.SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
	for (const LightningArcVfx& anArc : arcs)
	{
		const float aFade = static_cast<float>(anArc.timer) / static_cast<float>(anArc.maxTimer);
		const int anOuterAlpha = static_cast<int>(std::lround(200.0f * aFade));
		const int anInnerAlpha = static_cast<int>(std::lround(240.0f * aFade));
		if (anOuterAlpha <= 0)
			continue;

		// Reed effects use the existing RGB + lifetime wire record. Endpoints and
		// the derived bend seed never follow the target after discharge.
		const bool chain = anArc.color.mGreen == 245 && anArc.color.mBlue == 165 &&
			(anArc.color.mRed >= 48 && anArc.color.mRed <= 50);
		const bool sky = anArc.color.mRed == 130 && anArc.color.mGreen == 250 && anArc.color.mBlue == 255;
		const auto* board = gLawnApp ? gLawnApp->mBoard : nullptr;
		const bool reduced = (chain || sky) && gLawnApp && (gLawnApp->mClientSettings.mReduceHighWaveEffects ||
			arcs.size() >= 16 || (board && (board->mZombies.mSize > 50 ||
			board->mZombies.mSize + board->mPlants.mSize + board->mProjectiles.mSize > 160)));
		if (sky && anArc.maxTimer == 18)
		{
			const float radius = (anArc.x2 - anArc.x1) * (1 - aFade * aFade);
			Graphics ring(*g);
			ring.SetDrawMode(Graphics::DRAWMODE_NORMAL);
			const int sides = reduced ? 12 : 32;
			float px = anArc.x1 + radius, py = anArc.y1;
			for (int i = 1; i <= sides; ++i)
			{
				const float angle = 6.2831853f * i / sides;
				const float nx = anArc.x1 + radius * std::cos(angle), ny = anArc.y1 + radius * std::sin(angle);
				const float inner = radius > 1 ? (radius - 1) / radius : 0;
				ring.SetColor(Color(48, 245, 165, anOuterAlpha));
				ring.DrawLine(px, py, nx, ny);
				ring.SetColor(Color(255, 255, 255, anInnerAlpha));
				ring.DrawLine(anArc.x1 + (px - anArc.x1) * inner, anArc.y1 + (py - anArc.y1) * inner,
					anArc.x1 + (nx - anArc.x1) * inner, anArc.y1 + (ny - anArc.y1) * inner);
				px = nx; py = ny;
			}
			continue;
		}
		if ((chain || sky) && DrawReedBolt(g, anArc, sky, reduced)) continue;

		const int aSegments = (sky ? 16 : chain ? 8 : 4) / (reduced ? 2 : 1);
		float aPrevX = anArc.x1;
		float aPrevY = anArc.y1;
		const uint32_t aSeed = static_cast<uint32_t>(std::lround(anArc.x1 + anArc.y2)) ^ ((chain || sky ? 0U : tick) * 2654435761U);
		for (int s = 1; s <= aSegments; ++s)
		{
			const float t = static_cast<float>(s) / static_cast<float>(aSegments);
			float aNextX = std::lerp(anArc.x1, anArc.x2, t);
			float aNextY = std::lerp(anArc.y1, anArc.y2, t);
			if (s < aSegments)
			{
				const uint32_t h = (aSeed + static_cast<uint32_t>(s) * 747796405U) * 277803737U;
				const float aJitterX = static_cast<float>(static_cast<int>(h & 15) - 7) * 1.6f;
				const float aJitterY = static_cast<float>(static_cast<int>((h >> 4) & 15) - 7) * 1.6f;
				aNextX += aJitterX;
				aNextY += aJitterY;
			}
			anArcG.SetColor(Color(chain ? 48 : anArc.color.mRed, anArc.color.mGreen, anArc.color.mBlue, anOuterAlpha));
			const float width = sky ? 4.0f : chain && anArc.color.mRed == 49 ? 1.4f : 1.0f;
			const bool vertical = std::abs(aNextY - aPrevY) > std::abs(aNextX - aPrevX);
			const int layers = sky ? 4 : 1;
			for (int i = -layers; i <= layers; ++i)
			{
				const float delta = width * i / layers;
				const float dx = vertical ? delta : 0, dy = vertical ? 0 : delta;
				anArcG.DrawLine(aPrevX + dx, aPrevY + dy, aNextX + dx, aNextY + dy);
			}
			if ((chain || sky) && !reduced && s % 3 == 0)
				anArcG.DrawLine(aNextX, aNextY, aNextX + (s % 2 ? 4 : -4), aNextY - 5);
			anArcG.SetColor(Color(255, 255, 255, anInnerAlpha));
			anArcG.DrawLine(aPrevX, aPrevY, aNextX, aNextY);
			aPrevX = aNextX;
			aPrevY = aNextY;
		}
	}
}

void Board::AddReactionVfx(ReactionVfx::Kind theKind, float theX, float theY, float theRadius, int theTicks)
{
	if (mReactionVfxs.size() >= 24)
		mReactionVfxs.erase(mReactionVfxs.begin());
	mReactionVfxs.push_back({theKind, theX, theY, theRadius, theTicks, std::max(1, theTicks)});
}

void Board::DrawReactionVfxs(Graphics* g)
{
	DrawReactionVfxs(g, mReactionVfxs);
}

void Board::DrawReactionVfxs(Graphics* g, std::span<const ReactionVfx> reactions)
{
	if (reactions.empty())
		return;
	Graphics aVfxG(*g);
	aVfxG.SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
	for (const ReactionVfx& aVfx : reactions)
	{
		const float aProgress = 1.0f - static_cast<float>(aVfx.timer) / static_cast<float>(aVfx.maxTimer);
		const float aFade = 1.0f - aProgress;
		const int anAlpha = static_cast<int>(std::lround(210.0f * aFade));
		if (anAlpha <= 0)
			continue;

		switch (aVfx.kind)
		{
		case ReactionVfx::Kind::Superconduct:
		{
			const float aSpan = 18.0f + aProgress * 10.0f;
			aVfxG.SetColor(Color(96, 225, 255, anAlpha));
			aVfxG.DrawLine(aVfx.x - aSpan, aVfx.y - aSpan * 0.6f, aVfx.x + aSpan, aVfx.y + aSpan * 0.6f);
			aVfxG.SetColor(Color(255, 224, 64, anAlpha));
			aVfxG.DrawLine(aVfx.x - aSpan, aVfx.y + aSpan * 0.6f, aVfx.x + aSpan, aVfx.y - aSpan * 0.6f);
			break;
		}
		case ReactionVfx::Kind::Overload:
		case ReactionVfx::Kind::PyroPoison:
		{
			const float aCurR = std::max(8.0f, aVfx.radius * (0.25f + 0.75f * aProgress));
			const Color aCol1 = aVfx.kind == ReactionVfx::Kind::Overload
				? Color(255, 165, 45, anAlpha) : Color(255, 120, 45, anAlpha);
			const Color aCol2 = aVfx.kind == ReactionVfx::Kind::Overload
				? Color(255, 235, 90, anAlpha) : Color(194, 90, 245, anAlpha);
			constexpr int aSteps = 20;
			for (int i = 0; i < aSteps; ++i)
			{
				const float a0 = static_cast<float>(i) * (2.0f * 3.1415926f / aSteps);
				const float a1 = static_cast<float>(i + 1) * (2.0f * 3.1415926f / aSteps);
				aVfxG.SetColor(aCol1);
				aVfxG.DrawLine(aVfx.x + std::cos(a0) * aCurR, aVfx.y + std::sin(a0) * aCurR,
					aVfx.x + std::cos(a1) * aCurR, aVfx.y + std::sin(a1) * aCurR);
				const float aInnerR = aCurR * 0.88f;
				aVfxG.SetColor(aCol2);
				aVfxG.DrawLine(aVfx.x + std::cos(a0) * aInnerR, aVfx.y + std::sin(a0) * aInnerR,
					aVfx.x + std::cos(a1) * aInnerR, aVfx.y + std::sin(a1) * aInnerR);
			}
			break;
		}
		case ReactionVfx::Kind::FrostPoison:
		{
			const float aSpan = 14.0f + aProgress * 14.0f;
			aVfxG.SetColor(Color(96, 225, 255, anAlpha));
			aVfxG.DrawLine(aVfx.x, aVfx.y - aSpan, aVfx.x + aSpan * 0.7f, aVfx.y);
			aVfxG.DrawLine(aVfx.x, aVfx.y + aSpan, aVfx.x - aSpan * 0.7f, aVfx.y);
			aVfxG.SetColor(Color(194, 117, 245, anAlpha));
			aVfxG.DrawLine(aVfx.x + aSpan * 0.7f, aVfx.y, aVfx.x, aVfx.y + aSpan);
			aVfxG.DrawLine(aVfx.x - aSpan * 0.7f, aVfx.y, aVfx.x, aVfx.y - aSpan);
			break;
		}
		}
	}
}

void Board::DrawCharmArrivalPulses(Graphics* g)
{
	for (const auto& pulse : mCharmArrivalPulses)
		DrawCharmPulse(g, GridToPixelY(0, pulse.mRow), StageHasPool() ? 85 : 100,
			pulse.mFromLeft, mEffectCounter - pulse.mStartTick);
}

void Board::DrawCharmPulse(Graphics* g, int aTopY, int aRowHeight, bool fromLeft, uint32_t elapsed)
{
	constexpr uint32_t duration = 80;
	if (elapsed >= duration)
		return;
	const float aFade = 1.0f - static_cast<float>(elapsed) / duration;
	constexpr int aLayers = 7;
	for (int i = 0; i < aLayers; ++i)
	{
		const int aAlpha = static_cast<int>(std::lround(170.0f * aFade * (1.0f - static_cast<float>(i) / aLayers)));
		if (aAlpha <= 0)
			continue;
		const int aInsetY = i * 4;
		const int aWidth = 8;
		const int aX = fromLeft ? i * aWidth : BOARD_WIDTH - (i + 1) * aWidth;
		g->SetColor(Color(195, 70, 255, aAlpha));
		g->FillRect(aX, aTopY + aInsetY, aWidth, std::max(10, aRowHeight - aInsetY * 2));
	}
}

void Board::DrawRelayProgress(Graphics* g, bool theDrawBar, bool theDrawTooltip)
{
	const auto& relay = *mApp->mRelay;
	if (mApp->mGameScene != SCENE_PLAYING || relay.SpectatorTarget())
		return;

	Rect track(GetSeedBankHudX(), mSeedBank->mY + mSeedBank->mHeight, mSeedBank->mWidth, 7);
	if (IsCoopHost() && IMAGE_SEEDBANK)
	{
		const auto layout = CoopHudView::GetLayout(*mApp, mSeedBank->mNumPackets);
		track = Rect(layout.BankX(0), IMAGE_SEEDBANK->GetHeight(), layout.BankWidth(0), 7);
	}
	const bool hovered = theDrawTooltip && mWidgetManager->mMouseIn && mApp->mActive && mApp->GetDialogCount() == 0 &&
		track.Contains(mWidgetManager->mLastMouseX - mX, mWidgetManager->mLastMouseY - mY);
	DrawRelayProgress(*mApp, g, track, hovered, theDrawBar, theDrawTooltip);
}

void Board::DrawRelayProgress(LawnApp& app, Graphics* g, const Rect& track, bool hovered, bool theDrawBar, bool theDrawTooltip)
{
	const auto& room = app.mRelay->GetRoom();
	if (!room.hasProgress)
		return;

	const int level = room.level;
	const bool atMax = level >= RelayClient::MaxLevel;
	const int requiredExperience = atMax ? 0 : RelayClient::ExperienceRequiredForLevel(room.difficulty, level);
	if (theDrawBar)
	{
		const Rect bar(track.mX + 1, track.mY + 1, track.mWidth - 2, track.mHeight - 2);
		Graphics display(*g);
		display.SetColor(Color(23, 37, 15));
		display.FillRect(track);
		display.SetColor(Color(63, 79, 37));
		display.FillRect(bar);
		display.SetColor(Color(139, 203, 67));
		const int filled = atMax ? bar.mWidth : bar.mWidth * room.experience / requiredExperience;
		display.FillRect(bar.mX, bar.mY, filled, bar.mHeight);
	}

	if (theDrawTooltip && hovered)
	{
		const auto levelLabel = std::vformat(app.GetString("RELAY_PLAYER_LEVEL", "Level {}"), std::make_format_args(level));
		const auto progressLabel = atMax ? app.GetString("RELAY_PLAYER_MAX_LEVEL", "Max Level") :
			std::vformat(app.GetString("RELAY_PLAYER_EXPERIENCE", "Experience {} / {}"),
				std::make_format_args(room.experience, requiredExperience));
		DrawRelayTooltip(g, track, levelLabel + "  " + progressLabel, RelayTooltipSide::Below);
	}
}

static std::string RelaySeatName(LawnApp& app, const RelayClient::RoomMember& member)
{
	std::string name = member.name.empty() ? app.GetString("RELAY_ROOM_DEFAULT_PLAYER", "Player") : member.name;
	if (member.coopPartner)
	{
		name += " / ";
		name += member.coopPartner->name.empty() ? app.GetString("RELAY_ROOM_DEFAULT_PLAYER", "Player") : member.coopPartner->name;
	}
	return name;
}

namespace
{
template <typename Fn>
void ForEachCoopTeammateAvatar(const LawnApp& app, bool pool, bool roof, Fn&& fn)
{
	if (Chat::IsOpen() || !app.mRelay)
		return;
	const auto bounds = GetBattleChatBounds(app);
	const auto& room = app.mRelay->GetRoom();
	const int count = static_cast<int>(std::count_if(room.members.begin(), room.members.end(),
		[&](const auto& member) { return member.seat != room.self; }));
	const int top = std::max(bounds.bankBottom + 20, bounds.safe.mY + 6);
	const int bottom = bounds.entry.mY - 10;
	const int pitch = std::min(48, (bottom - top) / std::max(1, count));
	if (pitch <= 0)
		return;
	const int size = std::min(34, pitch);
	int index = 0;
	for (const auto& member : room.members)
	{
		if (member.seat == room.self)
			continue;
		const int row = pool ? index * 2 : index;
		++index;
		const int gap = LawnEnvironment::GridDrawY(0, row, pool, roof) + LawnEnvironment::GridRowHeight(pool, roof) / 2;
		const int center = std::min(440, gap + (roof ? 75 : pool && row == 2 ? 72 : 80));
		const int first = top + (index - 1) * pitch;
		const int y = bounds.safe.mX < -48 ? first :
			std::clamp(center - size / 2, first, bottom - size - (count - index) * pitch);
		const Rect rect(bounds.safe.mX + 6, y, size, size);
		fn(member, rect, size);
	}
}
} // namespace

int Board::HitCoopTeammateAvatar(const LawnApp& app, int x, int y, bool pool, bool roof, bool* outOnline)
{
	if (outOnline)
		*outOnline = false;
	int hitSeat = 0;
	ForEachCoopTeammateAvatar(app, pool, roof, [&](const RelayClient::RoomMember& member, const Rect& rect, int) {
		if (!hitSeat && rect.Contains(x, y))
		{
			hitSeat = member.seat;
			if (outOnline)
				*outOnline = member.online;
		}
	});
	return hitSeat;
}

// P2 receives MEMBER snapshots but no combat STATE roster or gift shortcuts.
int Board::CoopTeammateAt(LawnApp& app, Graphics* g, int mouseX, int mouseY, bool pool, bool roof, bool quickSunArmed)
{
	if (Chat::IsOpen() || !app.mRelay) return 0;
	const auto& relay = *app.mRelay;
	const auto& hud = relay.CoopHud();
	const uint32_t ticksMs = static_cast<uint32_t>(SDL_GetTicks());
	int target = 0;
	ForEachCoopTeammateAvatar(app, pool, roof, [&](const RelayClient::RoomMember& member, const Rect& rect, int size) {
		const bool hover = rect.Contains(mouseX, mouseY);
		if (hover && member.online)
			target = member.seat;
		if (!g)
			return;
		const bool watching = relay.SpectatorTarget() == member.seat;
		g->SetColor(watching ? Color(224, 255, 138) : hover ? Color(255, 235, 176) : Color(44, 31, 22, 220));
		g->FillRect(rect);
		Graphics portrait(*g);
		portrait.ClipRect(rect);
		portrait.SetColorizeImages(!member.online);
		portrait.SetColor(Color(255, 255, 255, 128));
		app.mReanimatorCache->DrawRelayAvatar(&portrait, Rect(rect.mX + 2, rect.mY + 2, size - 4, size - 4),
			member.avatar, member.avatarToken, member.avatarRev);
		const Rect badge(rect.mX + 20, rect.mY, 14, 14);
		g->SetColor(Color(44, 31, 22, 220));
		g->FillRect(badge);
		DrawRelayPortraitLabel(g, badge, std::to_string(member.seat), FONT_DWARVENTODCRAFT15,
			member.online ? Color(255, 235, 176) : Color(160, 160, 160), 1.0f);
		if (quickSunArmed)
		{
			const bool eligible = member.online &&
				RelayQuickSunHud::IsValidCoopTarget(relay, hud ? &*hud : nullptr, member.seat);
			RelayQuickSunHud::DrawAvatarQuickSunHighlight(g, rect, eligible, 1.0f, ticksMs);
		}
		if (hover)
			DrawRelayTooltip(g, rect, RelaySeatName(app, member), RelayTooltipSide::Right);
	});
	return target;
}

int Board::HitObserverAvatar(const LawnApp& app, int x, int y, bool pool, bool roof)
{
	if (Chat::IsOpen() || !app.mRelay)
		return 0;
	const auto& room = app.mRelay->GetRoom();
	if (room.phase != 'P' || room.members.empty())
		return 0;
	const auto layout = ComputeTeammateAvatarLayout(app, static_cast<int>(room.members.size()), nullptr);
	if (layout.size <= 0)
		return 0;
	for (size_t i = 0; i < room.members.size(); ++i)
	{
		const auto& member = room.members[i];
		if (!member.online)
			continue;
		if (layout.GetTeammateAvatarRect(static_cast<int>(i), pool, roof).Contains(x, y))
			return member.seat;
	}
	return 0;
}

void Board::DrawObserverAvatars(LawnApp& app, Graphics* g, int mouseX, int mouseY, bool pool, bool roof)
{
	if (Chat::IsOpen() || !app.mRelay || !g)
		return;
	const auto& relay = *app.mRelay;
	const auto& room = relay.GetRoom();
	if (room.phase != 'P' || room.members.empty())
		return;
	const auto layout = ComputeTeammateAvatarLayout(app, static_cast<int>(room.members.size()), nullptr);
	if (layout.size <= 0 || !IMAGE_BUTTON_LEFT || !IMAGE_BUTTON_RIGHT)
		return;

	const bool canHover = app.mActive && app.mWidgetManager && app.mWidgetManager->mMouseIn && !app.HasVisibleDialog();
	const int aStoneWidth = IMAGE_BUTTON_LEFT->GetWidth() + IMAGE_BUTTON_RIGHT->GetWidth();
	const int aStoneHeight = IMAGE_BUTTON_LEFT->GetHeight();
	const float scale = static_cast<float>(layout.size) / TeammateAvatarLayout::CompactSize;
	const auto scaled = [scale](int value) { return std::max(1, static_cast<int>(std::lround(value * scale))); };
	const int padding = scaled(2);
	const int badgeSize = scaled(13);
	const Color aLabelColor(255, 235, 176);
	const Color anInactiveColor(208, 198, 172);

	for (size_t i = 0; i < room.members.size(); ++i)
	{
		const auto& member = room.members[i];
		const Rect rect = layout.GetTeammateAvatarRect(static_cast<int>(i), pool, roof);
		const bool hovered = canHover && rect.Contains(mouseX, mouseY);
		const bool watching = relay.SpectatorTarget() == member.seat;

		Graphics aCard(*g);
		aCard.ClipRect(rect);
		Graphics aStone(aCard);
		aStone.SetScale(static_cast<float>(rect.mWidth) / aStoneWidth, static_cast<float>(rect.mHeight) / aStoneHeight,
			rect.mX + aStone.mTransX, rect.mY + aStone.mTransY);
		aStone.SetColorizeImages(!member.online);
		aStone.SetColor(Color(170, 170, 170));
		DrawStoneButton(&aStone, rect.mX, rect.mY, aStoneWidth, aStoneHeight, false, false, "");

		const Rect aFrame(rect.mX + padding, rect.mY + padding,
			rect.mWidth - 2 * padding, rect.mHeight - 2 * padding);
		if (aFrame.mWidth > 0 && aFrame.mHeight > 0 && app.mReanimatorCache)
		{
			Graphics aPortrait(aCard);
			aPortrait.SetFastStretch(false);
			if (!member.online)
			{
				aPortrait.SetColorizeImages(true);
				aPortrait.SetColor(Color(255, 255, 255, 128));
			}
			app.mReanimatorCache->DrawRelayAvatar(&aPortrait, aFrame,
				member.avatar, member.avatarToken, member.avatarRev);
		}

		const Rect badge(rect.mX + rect.mWidth - padding - badgeSize, rect.mY + padding, badgeSize, badgeSize);
		aCard.SetColor(Color(44, 31, 22, 220));
		aCard.FillRect(badge);
		DrawRelayPortraitLabel(&aCard, badge, std::to_string(member.seat), FONT_DWARVENTODCRAFT15,
			member.online ? aLabelColor : anInactiveColor, scale);

		if (hovered || watching)
		{
			aCard.SetColor(watching ? Color(224, 255, 138) : aLabelColor);
			for (int inset = 0; inset < padding && inset * 2 + 1 < rect.mWidth; ++inset)
				aCard.DrawRect(rect.mX + inset, rect.mY + inset, rect.mWidth - 1 - inset * 2, rect.mHeight - 1 - inset * 2);
		}
		if (hovered)
		{
			DrawRelayTooltip(g, rect, RelaySeatName(app, member), RelayTooltipSide::Right, layout.safeArea);
		}
	}
}

void Board::DrawRelaySupport(Graphics* g)
{
	if (Chat::IsOpen()) return;
	const auto& relay = *mApp->mRelay;
	const auto teammates = relay.Teammates();
	if (mApp->mGameScene != SCENE_PLAYING || teammates.empty())
		return;

	const auto layout = GetRelayPortraitLayout(*this, static_cast<int>(teammates.size()));
	if (layout.size <= 0)
		return;

	const auto& aMembers = relay.GetRoom().members;
	const bool canHover = mWidgetManager->mMouseIn && mApp->mActive && mApp->GetDialogCount() == 0 &&
		RelayPortraitsInteractive(*this, relay);
	Point aMouse(mWidgetManager->mLastMouseX, mWidgetManager->mLastMouseY);
#ifndef __SWITCH__
	// A viewport change can remap the pointer even before SDL sends another motion event.
	if (canHover && !mApp->mPlayingDemoBuffer && !mApp->mRecordingDemoBuffer &&
		mApp->mWindow && SDL_GetMouseFocus() == mApp->mWindow.get())
	{
		float x, y;
		SDL_GetMouseState(&x, &y);
		aMouse = mWidgetManager->MapWindowPoint(x, y);
	}
#endif
	aMouse.mX -= mX;
	aMouse.mY -= mY;
	const int aStoneWidth = IMAGE_BUTTON_LEFT->GetWidth() + IMAGE_BUTTON_RIGHT->GetWidth();
	const int aStoneHeight = IMAGE_BUTTON_LEFT->GetHeight();
	const float scale = static_cast<float>(layout.size) / RelayPortraitLayout::CompactSize;
	const auto scaled = [scale](int value) { return std::max(1, static_cast<int>(std::lround(value * scale))); };
	const int padding = scaled(2);
	const int badgeSize = scaled(13);
	const Color aLabelColor(255, 235, 176);
	const Color anInactiveColor(208, 198, 172);
	for (size_t i = 0; i < teammates.size(); ++i)
	{
		const auto& teammate = teammates[i];
		const Rect rect = layout.Portrait(*this, static_cast<int>(i));
		const bool hovered = canHover && rect.Contains(aMouse);
		const bool watching = relay.SpectatorTarget() == teammate.seat;
		Graphics aCard(*g);
		aCard.ClipRect(rect);
		Graphics aStone(aCard);
		aStone.SetScale(static_cast<float>(rect.mWidth) / aStoneWidth, static_cast<float>(rect.mHeight) / aStoneHeight,
			rect.mX + aStone.mTransX, rect.mY + aStone.mTransY);
		aStone.SetColorizeImages(!teammate.online);
		aStone.SetColor(Color(170, 170, 170));
		DrawStoneButton(&aStone, rect.mX, rect.mY, aStoneWidth, aStoneHeight, false, false, "");

		std::string aGiftLabel;
#if !defined(PVZ_RELAY_ONLINE) || !defined(__ANDROID__)
		if (i < RelayClient::GiftShortcutKeys.size())
			aGiftLabel = GetKeyNameFromCode(RelayClient::GiftShortcutKeys[i]);
#endif
		const int shortcutHeight = aGiftLabel.empty() ? 0 : scaled(11);
		const auto aMember = std::find_if(aMembers.begin(), aMembers.end(),
			[&teammate](const auto& theMember) { return theMember.seat == teammate.seat; });
		const Rect aFrame(rect.mX + padding, rect.mY + padding,
			rect.mWidth - 2 * padding, rect.mHeight - 2 * padding - shortcutHeight);
		if (aFrame.mWidth > 0 && aFrame.mHeight > 0 && aMember != aMembers.end())
		{
			Graphics aPortrait(aCard);
			aPortrait.SetFastStretch(false);
			if (!teammate.online)
			{
				aPortrait.SetColorizeImages(true);
				aPortrait.SetColor(Color(255, 255, 255, 128));
			}
			mApp->mReanimatorCache->DrawRelayAvatar(&aPortrait, aFrame,
				aMember->avatar, aMember->avatarToken, aMember->avatarRev);
		}
		else if (aFrame.mWidth > 0 && aFrame.mHeight > 0)
		{
			const int center = aFrame.mX + aFrame.mWidth / 2;
			aCard.SetColor(teammate.online ? Color(238, 211, 157) : Color(139, 129, 114));
			aCard.FillRect(center - scaled(4), aFrame.mY + scaled(2), scaled(8), scaled(8));
			aCard.FillRect(center - scaled(7), aFrame.mY + scaled(11), scaled(14), scaled(7));
		}

		const Rect badge(rect.mX + rect.mWidth - padding - badgeSize, rect.mY + padding, badgeSize, badgeSize);
		aCard.SetColor(Color(44, 31, 22, 220));
		aCard.FillRect(badge);
		DrawRelayPortraitLabel(&aCard, badge, std::to_string(teammate.seat), FONT_DWARVENTODCRAFT15,
			teammate.online ? aLabelColor : anInactiveColor, scale);
		if (shortcutHeight > 0)
		{
			const Rect aShortcut(rect.mX + padding, rect.mY + rect.mHeight - padding - shortcutHeight,
				rect.mWidth - 2 * padding, shortcutHeight);
			aCard.SetColor(Color(44, 31, 22, 220));
			aCard.FillRect(aShortcut);
			DrawRelayPortraitLabel(&aCard, aShortcut, aGiftLabel, FONT_BRIANNETOD12,
				relay.CanGiftSun(*this, teammate.seat) ? aLabelColor : anInactiveColor, scale);
		}
		if (hovered || watching)
		{
			aCard.SetColor(watching ? Color(224, 255, 138) : aLabelColor);
			for (int inset = 0; inset < padding && inset * 2 + 1 < rect.mWidth; ++inset)
				aCard.DrawRect(rect.mX + inset, rect.mY + inset, rect.mWidth - 1 - inset * 2, rect.mHeight - 1 - inset * 2);
		}
		if (RelayQuickSunHud::IsArmed(this))
		{
			const bool eligible = RelayQuickSunHud::IsValidBoardTarget(*this, relay, teammate.seat);
			RelayQuickSunHud::DrawAvatarQuickSunHighlight(&aCard, rect, eligible, scale, static_cast<uint32_t>(SDL_GetTicks()));
		}
		if (hovered)
		{
			if (!relay.SpectatorTarget() && mCursorObject->mCursorType == CURSOR_TYPE_PLANT_FROM_BANK && relay.GetRoom().cardGiftSeats)
			{
				const int aFee = relay.IsInScorePrep() ? 0 : RelayClient::PlantGiftFee;
				const int aTotal = mSeedBank->mSeedPackets[mCursorObject->mSeedBankIndex].PlantingCost(false) + aFee;
				DrawRelayTooltip(g, rect, std::vformat(mApp->GetString("RELAY_GIFT_CARD_TOTAL", "Gift card: {} sun (includes {} fee)"),
					std::make_format_args(aTotal, aFee)), RelayTooltipSide::Right, layout.safeArea);
				continue;
			}
			const auto aName = aMember != aMembers.end() ? RelaySeatName(*mApp, *aMember)
				: mApp->GetString("RELAY_ROOM_DEFAULT_PLAYER", "Player");
			DrawRelayTooltip(g, rect, aName, RelayTooltipSide::Right, layout.safeArea);
		}
	}
}

void Board::DrawRelayAugments(Graphics* g, int thePage, int theMouseX, int theMouseY, uint64_t theMemberId)
{
	const bool hover = mApp->GetDialogCount() == 0;
	DrawRelayAugments(*mApp, g, thePage, hover ? theMouseX : -1, hover ? theMouseY : -1, theMemberId);
}

void Board::DrawRelayAugments(LawnApp& app, Graphics* g, int thePage, int theMouseX, int theMouseY, uint64_t theMemberId)
{
	Graphics aDraw(*g);
	const bool aCanHover = app.mActive && app.mWidgetManager->mMouseIn;
	const auto aLabel = app.GetString("RELAY_AUGMENT_LIST", "Augments");
	const Rect btnRect = AugmentButtonRect(app, aLabel);
	DrawStoneButton(&aDraw, btnRect.mX, btnRect.mY, btnRect.mWidth, btnRect.mHeight,
		thePage >= 0, aCanHover && btnRect.Contains(theMouseX, theMouseY), aLabel);
	if (thePage < 0)
		return;
	RelayHexOverviewUi::Draw(app, app.mBoard, &aDraw,
		aCanHover ? theMouseX : -9999, aCanHover ? theMouseY : -9999, theMemberId);
}

void Board::DrawRelaySpectatorControls(Graphics* g)
{
	const auto& relay = *mApp->mRelay;
	if (!relay.IsRoom() || (relay.GetRoom().phase != 'P' && !relay.IsInScorePrep()) || mApp->mGameScene != SCENE_PLAYING)
		return;

	const auto mouse = Point(mWidgetManager->mLastMouseX - mX, mWidgetManager->mLastMouseY - mY);
	const bool hover = mWidgetManager->mMouseIn && mApp->mActive && mApp->GetDialogCount() == 0;
	const auto button = [&](const Rect& rect, const std::string& label, bool enabled = true)
	{
		if (relay.IsInScorePrep() && (rect.mX == SpectatorGiftRect(mApp).mX || !relay.SpectatorTarget()))
			DockText(g, {rect.mX, rect.mY + rect.mHeight, rect.mWidth, 18},
				mApp->GetString("RELAY_GIFT_PREP_FREE", "No prep fee"), 11, Color(245, 215, 110));
		Graphics draw(*g);
		draw.ClipRect(rect.mX, rect.mY, rect.mWidth, rect.mHeight);
		draw.SetColorizeImages(!enabled);
		draw.SetColor(Color(156, 156, 156));
		DrawStoneButton(&draw, rect.mX, rect.mY, rect.mWidth, rect.mHeight,
			false, enabled && hover && rect.Contains(mouse.mX, mouse.mY), label);
	};
	const auto status = relay.GetSpectatorStatus();
	using ViewStatus = RelayClient::SpectatorStatus;
	if (status != ViewStatus::Local)
	{
		if (relay.SpectatorTarget())
			button(SpectatorReturn, mApp->GetString("RELAY_SPECTATOR_RETURN", "Return"));
		std::string detail;
		switch (status)
		{
		case ViewStatus::Waiting:
			detail = mApp->GetString("RELAY_SPECTATOR_WAIT", "Waiting for the teammate view...");
			break;
		case ViewStatus::Reconnecting:
			detail = relay.IsRoomConnected() ? mApp->GetString("RELAY_SPECTATOR_RECONNECT", "Teammate reconnecting...")
				: mApp->GetString("RELAY_MATCH_PICK_RECONNECT", "Reconnecting to the room...");
			break;
		case ViewStatus::Unavailable:
			detail = mApp->GetString("RELAY_SPECTATOR_UNAVAILABLE", "View unavailable. Tap the portrait to retry.");
			break;
		case ViewStatus::Disabled:
			detail = mApp->GetString("RELAY_SPECTATOR_DISABLED", "Spectating is disabled on this server.");
			break;
		case ViewStatus::VersionMismatch:
			detail = mApp->GetString("RELAY_SPECTATOR_VERSION", "Spectating requires matching game versions.");
			break;
		case ViewStatus::Left:
			detail = mApp->GetString("RELAY_SPECTATOR_LEFT", "Teammate left. Choose another view.");
			break;
		default:
			break;
		}
		if (detail.empty() && (relay.SpectatorSnapshot() || relay.HasSyncV2SpectatorView()))
		{
			const auto name = relay.SpectatorDisplayName().empty()
				? mApp->GetString("RELAY_ROOM_DEFAULT_PLAYER", "Player") : std::string(relay.SpectatorDisplayName());
			detail = std::vformat(mApp->GetString("RELAY_SPECTATOR_WATCHING", "Watching {}"),
				std::make_format_args(name));
		}
		if (relay.IsInScorePrep() && relay.SpectatorTarget())
		{
			const auto& room = relay.GetRoom();
			detail = std::vformat(mApp->GetString("RELAY_SPECTATOR_PREP_PROGRESS", "{} · Prep · Ready {}/{}"),
				std::make_format_args(detail, room.prepReadyCount, room.prepTotalCount));
		}
		if (!detail.empty())
		{
			Graphics info(*g);
			info.SetColor(Color(44, 31, 22, 220));
			const int aTop = mSeedBank->mY + mSeedBank->mHeight + 2;
			constexpr int aHeight = 30;
			info.FillRect(120, aTop, 432, aHeight);
			info.ClipRect(125, aTop, 422, aHeight);
			DockText(&info, {125, aTop, 422, aHeight}, detail, 14, Color(255, 235, 176));
		}
		const auto bank = GiftBank(*this);
		if (bank.pitch)
		{
			Graphics hint(*g);
			const bool prep = relay.IsInScorePrep();
			const auto label = prep ? mApp->GetString("RELAY_SPECTATOR_GIFT_CARD_PREP", "Gift a card for free during prep")
				: mApp->GetString("RELAY_SPECTATOR_GIFT_CARD_HINT", "Tap a card to gift");
			DockText(&hint, bank.hint, label, 11, prep ? Color(245, 215, 110) : Color(255, 235, 176));
		}
	}

	if (relay.HoldsManualPause() && !mApp->GetDialog(Dialogs::DIALOG_NEWOPTIONS))
		button(SpectatorResumeRect(*this), mApp->GetString("RELAY_SPECTATOR_RESUME", "Resume Game"));

	if (const int target = SpectatorSunGiftTarget(relay))
		button(SpectatorGiftRect(mApp), RelayClient::SunGiftLabel(*mApp, relay.SunGiftWaitSeconds(),
			mApp->GetString("RELAY_GIFT_TOUCH", "Gift")), relay.CanGiftSun(*this, target));
#if !defined(PVZ_RELAY_ONLINE) || !defined(__ANDROID__)
	if (const auto* member = OpenSupportGiftMember(relay, mRelaySupportMember))
	{
		const Rect aGift = SpectatorSupportGiftRect(*this, relay, member->seat);
		if (aGift.mWidth > 0)
			button(aGift, RelayClient::SunGiftLabel(*mApp, relay.SunGiftWaitSeconds(),
				mApp->GetString("RELAY_SPECTATOR_GIVE_SUN", "Gift Sun")),
				relay.CanGiftSun(*this, member->seat));
	}
#endif
}

const RelayClient::RoomInfo* Board::ActiveRelayRoom() const
{
	if (mApp->mRelay)
		return &mApp->mRelay->GetRoom();
	if (mApp->mAugmentTestActive)
		return &mTestRoom;
	return nullptr;
}

bool Board::IsRelayStageClear() const
{
	if (mApp->mGameScene != SCENE_PLAYING)
		return false;
	if (mApp->IsRelayRoomMatch() && mApp->mRelay)
		return mApp->mRelay->GetRoom().finish == RelayClient::FinishKind::StageClear;
	return mApp->mAugmentTestActive && mTestRoom.finish == RelayClient::FinishKind::StageClear;
}

bool Board::IsRelayScoreMode() const
{
	return mApp->IsRelayScoreMode();
}

// 仅计分布防暂停浓雾、酸雨预警/雨幕/持续伤害、飘雪/暴雪/环境冰与滑移、闪电夜暗幕/闪光/雷声。
// Score Prep freezes fog, acid rain (warning, drops, DoT), snow (flurries, storm, ice, slides)
// and lightning night (darkness, local/global flashes, thunder). Keep terrain and seed rules intact.
bool Board::IsRelayScorePrep() const
{
	if (mApp->mGameScene != SCENE_PLAYING || !mApp->IsRelayScoreMode())
		return false;
	if (mApp->mAugmentTestActive)
		return mTestScorePrep;
	return mApp->mRelay && mApp->mRelay->IsInScorePrep();
}

bool Board::IsRelayScoreEndless() const
{
	if (!mApp->IsRelayScoreMode())
		return false;
	const auto* room = ActiveRelayRoom();
	return room && room->hasStage && room->stage.index >= ScoreModeRules::kStageCount;
}

void Board::SetScoreDockExpanded(bool expanded, uint64_t now)
{
	mScoreDockAutoHidePending = false;
	ClearPlantInfoHover();
	mScoreDockExpanded = expanded;
	mScoreDockSlideStart = now;
	mScoreDockSlideFrom = mScoreDockSlideT;
}

void Board::UpdateScoreDock()
{
	if (mApp->mRelay && mApp->mRelay->SpectatorTarget())
	{
		mScoreDockAutoHidePending = false;
		return;
	}
	const float target = mScoreDockExpanded ? 0.0f : 1.0f;
	if (!mScoreDockAutoHidePending && mScoreDockSlideT == target)
		return;

	const uint64_t now = SDL_GetTicks();
	if (mScoreDockAutoHidePending)
	{
		if (mWidgetManager && mWidgetManager->mMouseIn)
		{
			const auto layout = BattleDock(*this);
			const int x = mWidgetManager->mLastMouseX - mX;
			const int y = mWidgetManager->mLastMouseY - mY;
			if (layout.dock.Contains(x, y) || layout.tab.Contains(x, y))
			{
				mScoreDockAutoHidePending = false;
				return;
			}
		}
		if (now < mScoreDockAutoHideAt)
			return;
		SetScoreDockExpanded(false, mScoreDockAutoHideAt);
	}

	// Restart easing from the displayed position on mid-slide reversals.
	const float remaining = 1.0f - std::min(1.0f, float(now - mScoreDockSlideStart) / 350.0f);
	mScoreDockSlideT = std::lerp(mScoreDockExpanded ? 0.0f : 1.0f, mScoreDockSlideFrom,
		remaining * remaining * remaining);
}

namespace
{
void ReadyScorePrepPlants(Board& board)
{
	if (!board.IsRelayScoreMode() || board.IsRelayScorePrep())
		return;

	auto isEligible = [](Plant* p) {
		return p && !p->mDead && !p->mSquished && p->mPlantHealth > 0 &&
			p->IsInPlay() && !p->mIsAsleep && p->mOnBungeeState == PlantOnBungeeState::NOT_ON_BUNGEE;
	};

	// Pass 1: Snapshot & morph all eligible Imitaters first so morphed Potato Mines,
	// Cob Cannons, Solar Sages, etc. are already in mPlants before Pass 2 (and before UpdateFog).
	std::vector<PlantID> aImitaterIds;
	for (Plant* p : board.mPlants)
	{
		if (!isEligible(p) || p->mSeedType != SeedType::SEED_IMITATER)
			continue;
		if (!IsImitaterTarget(p->mImitaterType) || ScoreModeRules::IsPrepLockedInstantCard(p->mImitaterType))
			continue;
		aImitaterIds.push_back(static_cast<PlantID>(board.mPlants.DataArrayGetID(p)));
	}
	for (PlantID id : aImitaterIds)
	{
		Plant* p = board.mPlants.DataArrayTryToGet(id);
		if (!isEligible(p) || p->mSeedType != SeedType::SEED_IMITATER)
			continue;
		if (!IsImitaterTarget(p->mImitaterType) || ScoreModeRules::IsPrepLockedInstantCard(p->mImitaterType))
			continue;
		LawnApp::PlantOwnerScope aOwnerScope(*board.mApp, board.SnowPlantOwner(p));
		p->ImitaterMorph();
	}

	// Pass 2: Arm/ready all waiting plants (both originally planted and freshly morphed from Imitater).
	const int aSolarSageArmTicks = static_cast<int>(std::lround(
		ActiveGameConfig::Number("solar_sage.armDelaySec", 0.25, 0.0, 60.0) * 100.0));
	bool aPlayedPotatoRiseFoley = false;

	for (Plant* p : board.mPlants)
	{
		if (!isEligible(p))
			continue;

		if (p->mSeedType == SeedType::SEED_POTATOMINE)
		{
			if (p->mState != PlantState::STATE_NOTREADY)
				continue;
			p->mStateCountdown = 0;
			p->mState = PlantState::STATE_POTATO_RISING;
			board.mApp->AddPvzpParticle(
				static_cast<float>(p->mX + p->mWidth / 2),
				static_cast<float>(p->mY + p->mHeight / 2),
				p->mRenderOrder,
				ParticleEffect::PARTICLE_POTATO_MINE_RISE);
			if (Reanimation* aBodyReanim = board.mApp->ReanimationTryToGet(p->mBodyReanimID);
				aBodyReanim && aBodyReanim->TrackExists("anim_rise"))
			{
				p->PlayBodyReanim("anim_rise", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 18.0f);
			}
			if (!aPlayedPotatoRiseFoley)
			{
				board.mApp->PlayFoley(FoleyType::FOLEY_DIRT_RISE);
				aPlayedPotatoRiseFoley = true;
			}
		}
		else if (p->mSeedType == SeedType::SEED_COBCANNON)
		{
			if (p->mState != PlantState::STATE_COBCANNON_ARMING &&
				p->mState != PlantState::STATE_COBCANNON_LOADING &&
				p->mState != PlantState::STATE_NOTREADY)
				continue;
			p->mStateCountdown = 0;
			p->mCobChargeTicks = 0;
			p->mState = PlantState::STATE_COBCANNON_READY;
			if (Reanimation* aBodyReanim = board.mApp->ReanimationTryToGet(p->mBodyReanimID))
			{
				if (aBodyReanim->TrackExists("anim_idle"))
					p->PlayBodyReanim("anim_idle", ReanimLoopType::REANIM_LOOP, 0, 12.0f);
				if (aBodyReanim->TrackExists("CobCannon_cob"))
				{
					if (ReanimatorTrackInstance* aCobTrack = aBodyReanim->GetTrackInstanceByName("CobCannon_cob"))
						aCobTrack->mTrackColor = GetFlashingColor(board.mMainCounter, 75);
				}
			}
		}
		else if (p->mSeedType == SeedType::SEED_SOLAR_SAGE)
		{
			if (p->mState == PlantState::STATE_DOINGSPECIAL)
				continue;
			const auto pid = static_cast<PlantID>(board.mPlants.DataArrayGetID(p));
			auto& aCast = SolarSageSideTable::boards[&board].casts[pid];
			if (aCast.elapsed < 0 && aCast.age < aSolarSageArmTicks)
			{
				aCast.age = std::max(aSolarSageArmTicks, 177);
				if (Reanimation* aBodyReanim = board.mApp->ReanimationTryToGet(p->mBodyReanimID);
					aBodyReanim && aBodyReanim->TrackExists("anim_idle"))
				{
					p->PlayBodyReanim("anim_idle", ReanimLoopType::REANIM_LOOP, 0, 30.0f);
				}
			}
		}
	}
}
}

void Board::ResetCooldownsForScorePrep()
{
	if (IsRelayScorePrep())
	{
		mScoreWeatherPending = true;
		mScoreFogEntryLeft = 0;
		if (StageHasFog())
			mFogOffset = 1065.0f - LeftFogColumn() * 80.0f;
	}
	// Both StartPlaying and the room snapshot can observe the same entry.
	if (!mScoreDockPrepStarted || mApp->mAugmentTestActive)
	{
		mScoreDockPrepStarted = true;
		mScoreDockExpanded = true;
		mScoreDockSlideFrom = mScoreDockSlideT = 0.0f;
		mScoreDockAutoHidePending = true;
		mScoreDockAutoHideAt = SDL_GetTicks() + 1200;
	}
	mSuperGloveCooldown = 0;
	for (int i = 0; i < mSeedBank->mNumPackets; ++i)
	{
		auto& packet = mSeedBank->mSeedPackets[i];
		if (packet.mPacketType == SEED_NONE)
			continue;
		packet.mRefreshing = false;
		packet.mRefreshCounter = packet.mRefreshTime = 0;
		packet.mActive = true;
		packet.mMaxCharges = packet.mCharges = packet.MagazineCapacity();
		packet.mMagazineSlideTicks = packet.mMagazineBurstTicks = 0;
	}
}

void Board::OnScorePrepEnded()
{
	// InitTestRunMode also calls this for direct combat starts without Prep.
	if (mScoreWeatherPending && !IsRelayScorePrep())
	{
		mScoreWeatherPending = false;
		if (IsRelayScoreMode())
			ReadyScorePrepPlants(*this);
		if (StageHasFog())
		{
			mFogBlownCountDown = 0;
			mScoreFogEntryLeft = ScoreFogEntryTicks;
			UpdateFog(); // Clear pre-planted lights before the first combat draw.
		}
		if (HasLightningNight())
		{
			mRelayLightningFlashTicks = mLocalLightningFlashTicks = mLocalLightningFlashDuration = 0;
			if (mApp->IsRelayRoomMatch())
				mRelayLightningSeq = mApp->mRelay->GetRoom().stage.lightningSeq;
			else
				mTestLightningCountdown = RandRangeInt(800, 1200);
		}
	}
	mScoreDockPrepStarted = false;
	mScoreDockAutoHidePending = false;
	mScoreWaveElapsedMs = 0;
	mScoreRushWindowMs = 0;
	mScoreRushUnlocked = false;
	mScoreWaveTracked = -1;
	mScoreEndlessBatchSeq = 0;
	mScoreEndlessBatchCooldownMs = 0;
	mScoreEndlessPeriodicMs = 0;
	mScoreEndlessSweepDone = false;
	mScoreStageRecycleSent = false;
	if (!IsRelayScoreEndless() && mCurrentWave < mNumWaves)
	{
		if (mCurrentWave == 0)
		{
			mZombieCountDown = mZombieCountDown <= 0 ? 250 : std::min(mZombieCountDown, 250);
			mZombieCountDownStart = std::max(mZombieCountDownStart, mZombieCountDown);
		}
		else if (mZombieCountDown <= 0 && mHugeWaveCountDown <= 0)
		{
			mZombieCountDown = 250;
			mZombieCountDownStart = std::max(mZombieCountDownStart, mZombieCountDown);
		}
	}
}

int Board::CountScoreEndlessLiveEnemies() const
{
	int count = 0;
	for (const Zombie* z : mZombies)
	{
		if (!z || z->mDead || z->mMindControlled || !z->mHasHead ||
			z->mFromWave == Zombie::ZOMBIE_WAVE_CUTSCENE ||
			z->mZombiePhase == ZombiePhase::PHASE_ZOMBIE_DYING ||
			z->mZombiePhase == ZombiePhase::PHASE_ZOMBIE_BURNED ||
			z->mZombiePhase == ZombiePhase::PHASE_ZOMBIE_MOWERED)
			continue;
		++count;
	}
	return count;
}

void Board::AutoCollectAllScoreModeDrops()
{
	if (!IsRelayScoreMode())
		return;
	for (Coin* c : mCoins)
	{
		if (!c || c->mDead)
			continue;
		if (c->IsSun())
		{
			AddSunMoney(c->GetSunValue());
			c->Die();
		}
		else if (c->IsMoney())
		{
			if (!c->mMoneyCredited)
				c->Collect();
			c->Die();
		}
	}
}

int Board::ComputeScoreModeRecycleSun()
{
	const int recyclePct = mApp->GetRelayPerks().ScoreRootRecyclePercent();
	if (recyclePct <= 0)
		return 0;
	std::unordered_set<PlantID> visited;
	int totalRecycle = 0;
	const int maxY = StageHas6Rows() ? 6 : 5;
	for (int gx = 0; gx < MAX_GRID_SIZE_X; ++gx)
	{
		for (int gy = 0; gy < maxY; ++gy)
		{
			PlantsOnLawn cell{};
			GetPlantsOnLawn(gx, gy, &cell);
			Plant* layers[4] = {cell.mUnderPlant, cell.mNormalPlant, cell.mPumpkinPlant, cell.mFlyingPlant};
			for (Plant* plant : layers)
			{
				if (!plant || plant->mDead || plant->mPlantHealth <= 0 || plant->mPlantedSunCost <= 0 ||
					SolarSageSideTable::Locked(plant->mSeedType, plant->mState) ||
					IsGoldenSunflower(plant) || IsGoldenFlowerPot(plant))
					continue;
				const PlantID pid = static_cast<PlantID>(mPlants.DataArrayGetID(plant));
				if (!visited.insert(pid).second)
					continue;
				const int cardCost = GetCurrentPlantCost(plant->mSeedType, plant->mImitaterType);
				totalRecycle += ScoreModeRules::ComputePlantRefundSun(
					plant->mPlantedSunCost, cardCost, recyclePct);
			}
		}
	}
	return totalRecycle;
}

void Board::AddScoreModeKillSun(Zombie* theZombie, int theGainBp)
{
	if (!theZombie || theGainBp <= 0)
		return;
	const auto* room = ActiveRelayRoom();
	if (!room || room->phase != 'P' || room->finish != RelayClient::FinishKind::None || IsRelayScorePrep() || mApp->mGameScene != SCENE_PLAYING)
		return;
	const int aSun = ScoreModeRules::SunDropAmount();
	const auto result = RelayCoinRules::AccumulateKillSun(mApp->mScoreKillValueBpAccum, theGainBp,
		[&](int offset) { return ScoreModeRules::SunDropThresholdBp(room->stage.index, mStageSunDropCount + offset); });
	mApp->mScoreKillValueBpAccum = result.accumBp;
	mStageSunDropCount += result.sunDrops;
	for (int i = 0; i < result.sunDrops; ++i)
	{
		AddSunDrop(static_cast<int>(theZombie->mPosX) + 30 + (i % 6) * 10,
			static_cast<int>(theZombie->mPosY) + 40,
			aSun, CoinType::COIN_LARGESUN, CoinMotion::COIN_MOTION_COIN);
	}
}

void Board::CreditScoreModeZombieKill(Zombie* theZombie, bool theFromCharm)
{
	const bool aOnline = mApp->IsRelayRoomMatch() && mApp->mRelay;
	if (!theZombie || !IsRelayScoreMode() || (!aOnline && !mApp->mAugmentTestActive))
		return;
	if (theZombie->mZombieType == ZOMBIE_BACKUP_DANCER ||
		theZombie->mZombieType == ZOMBIE_IMP ||
		theZombie->mZombieType == ZOMBIE_YETI)
		return;

	const int valueBp = theZombie->ScoreModeValueBp();
	if (valueBp <= 0)
		return;

	int bpGain = 0;
	if (theZombie->mNoSunDrop)
	{
		if (!theFromCharm && theZombie->mRelayedNoSunDrop)
			bpGain = valueBp * ScoreModeRules::RushBreachRescueBpPercent() / 100;
	}
	else if (IsRelayScoreEndless())
	{
		bpGain = valueBp * ScoreModeRules::P4SustainBpPercent() / 100;
	}
	else
	{
		bpGain = valueBp;
	}

	AddScoreModeKillSun(theZombie, bpGain);

	if (aOnline)
		mApp->mRelay->ReportScoreKill(valueBp);
	else if (mApp->mAugmentTestActive)
	{
		const int64_t pts = ScoreModeRules::KillScoreForBp(valueBp, mTestRoom.rushTotalMultBp);
		mTestRoom.seatScores[0] += pts;
		mTestRoom.rawTeamTotalScore += pts;
		mTestRoom.normalizedRankScore = mTestRoom.teamPublicScore +
			mTestRoom.rawTeamTotalScore / std::max(1, mApp->mAugmentTest.simPlayerCount);
	}
}

void Board::UpdateScoreModeCombat()
{
	if (mApp->mAugmentTestActive)
	{
		if (mTestEnemyHexVoteOpen && mTestRoom.enemyHexVote.endsAt > 0 && SDL_GetTicks() >= mTestRoom.enemyHexVote.endsAt)
		{
			const int chosen = mTestEnemyHexLocalVote >= 0 ? mTestEnemyHexLocalVote : mTestRoom.enemyHexVote.candidates[0];
			if (chosen >= 0 && chosen < static_cast<int>(mApp->mAugmentTest.enemyHexes.size()))
				mApp->mAugmentTest.enemyHexes[static_cast<size_t>(chosen)] = true;
			mTestEnemyHexVoteOpen = false;
		}
		if (mTestRoom.finish != RelayClient::FinishKind::None)
		{
			if (mTestRoom.finish == RelayClient::FinishKind::StageClear)
			{
				if (mTestFinishRemainingMs > 10)
				{
					mTestFinishRemainingMs -= 10;
				}
				else
				{
					if (mBeforeTestResult)
					{
						CloseTestResult();
						return;
					}
					mTestFinishRemainingMs = 0;
					mTestRoom.finish = RelayClient::FinishKind::None;
					mApp->mAugmentTest.scoreStageIndex = std::clamp(mApp->mAugmentTest.scoreStageIndex + 1, 1, ScoreModeRules::kStageCount);
					mApp->mAugmentTest.sun = std::min(MAX_SUN_MONEY, mScoreTransitionLedger.totalNextSun);
					mApp->StartAugmentTest(mApp->mAugmentTestBaseline);
				}
			}
			return;
		}
		if (!IsRelayScoreMode() || mPaused)
			return;
		if (mTestScorePrep)
			return;
		for (auto it = mTestRoom.rushCapsules.begin(); it != mTestRoom.rushCapsules.end();)
		{
			if (it->remainingMs > 10)
			{
				it->remainingMs -= 10;
				++it;
			}
			else
			{
				it = mTestRoom.rushCapsules.erase(it);
			}
		}
		int64_t totalMultBp = 100;
		for (const auto& cap : mTestRoom.rushCapsules)
			totalMultBp += (cap.multBp - 100);
		mTestRoom.rushTotalMultBp = totalMultBp;

		if (IsRelayScoreEndless())
		{
			if (mTestRoom.endlessRemainingMs > 10)
			{
				mTestRoom.endlessRemainingMs -= 10;
			}
			else
			{
				mTestRoom.endlessRemainingMs = 0;
				if (!mScoreEndlessSweepDone)
				{
					mScoreEndlessSweepDone = true;
					mApp->PlayFoley(FoleyType::FOLEY_THUNDER);
					for (Zombie* z : mZombies)
					{
						if (z && !z->mDead && !z->mMindControlled && z->mFromWave != Zombie::ZOMBIE_WAVE_CUTSCENE)
							z->DieNoLoot();
					}
					TriggerTestFinish(true, true);
				}
				return;
			}
			if (mScoreEndlessBatchCooldownMs > 0)
				mScoreEndlessBatchCooldownMs = std::max(0, mScoreEndlessBatchCooldownMs - 10);
			mScoreEndlessPeriodicMs += 10;
			const int highWater = ActiveGameConfig::Int("score_mode.endlessHighWatermark", 70, 20, 200);
			const int lowWater = ActiveGameConfig::Int("score_mode.endlessLowWatermark", 15, 1, 100);
			const int minInterval = ActiveGameConfig::Int("score_mode.endlessMinBatchIntervalMs", 1500, 200, 10000);
			const int live = CountScoreEndlessLiveEnemies();
			if (mScoreEndlessBatchCooldownMs == 0 && live < highWater &&
				!EgyptSandstormSystem::HasPendingWarnings(*this) && (mScoreEndlessBatchSeq == 0 || live < lowWater || mScoreEndlessPeriodicMs >= 6000))
			{
				++mScoreEndlessBatchSeq;
				mScoreEndlessBatchCooldownMs = minInterval;
				mScoreEndlessPeriodicMs = 0;
				EgyptGravestoneSystem::OnScoreEndlessBatch(*this, mScoreEndlessBatchSeq);
				const auto& stage = mTestRoom.stage;
				const std::string_view mutator = stage.activeMutatorId ? std::string_view(*stage.activeMutatorId) : std::string_view{};
				const auto batch = ScoreModeRules::GenerateEndlessBatch(
					mTestRoom.endlessSeed, mScoreEndlessBatchSeq, static_cast<int>(stage.map), HasFrozenPool() ? "frozen_pool" : mutator, ExtensionPlants::ExplorerAvailable(), stage.mapTheme, ExtensionPlants::TombRaiserAvailable());
				auto storm = EgyptSandstormSystem::Begin(*this, mScoreEndlessBatchSeq, mScoreEndlessBatchSeq % 5 == 0, true);
				for (const auto& sp : batch)
				{
					if (EgyptSandstormSystem::Intercept(*this, storm, sp)) continue;
					const bool landOnly = sp.kind == ZOMBIE_NORMAL &&
						(sp.extraHelm != HELMTYPE_NONE || sp.shield != SHIELDTYPE_NONE);
					GrantScoreSteel(*this, sp.HasArmor() ? AddZombieInRow(sp, PickRowForNewZombie(sp.kind, landOnly), 0) : AddZombie(sp.kind, 0), mScoreEndlessBatchSeq % 3 == 0);
				}
			}
			return;
		}
		if (mCurrentWave != mScoreWaveTracked)
		{
			mScoreWaveTracked = mCurrentWave;
			mScoreWaveElapsedMs = 0;
			mScoreRushWindowMs = 0;
			mScoreRushUnlocked = false;
		}
		if (mCurrentWave > 0 && mCurrentWave < mNumWaves)
		{
			mScoreWaveElapsedMs += 10;
			const int unlockMs = ScoreModeRules::RushUnlockMs();
			const int fastUnlockMs = ScoreModeRules::RushFastUnlockMs();
			const int windowMs = ScoreModeRules::RushWindowMs();
			const bool waveCleared = !EgyptSandstormSystem::HasPendingWarnings(*this) && CountScoreEndlessLiveEnemies() == 0;
			if (!mScoreRushUnlocked)
			{
				if (!EgyptSandstormSystem::HasPendingWarnings(*this) &&
				(mScoreWaveElapsedMs >= unlockMs || (mScoreWaveElapsedMs >= fastUnlockMs && waveCleared)))
				{
					mScoreRushUnlocked = true;
					mScoreRushWindowMs = windowMs;
				}
			}
			else if (mScoreRushWindowMs > 0)
			{
				mScoreRushWindowMs = std::max(0, mScoreRushWindowMs - 10);
				if (mScoreRushWindowMs > 0 && mZombieCountDown < 50)
					mZombieCountDown = 50;
				if (mScoreRushWindowMs == 0)
				{
					if (mHugeWaveCountDown > 0)
						mHugeWaveCountDown = 1;
					else
						mZombieCountDown = 1;
				}
			}
		}
		else if (mCurrentWave >= mNumWaves && mNumWaves > 1 && !EgyptSandstormSystem::HasPendingWarnings(*this) && CountScoreEndlessLiveEnemies() == 0)
		{
			TriggerTestScoreStageClear();
		}
		return;
	}
	if (!mApp->mRelay || !IsRelayScoreMode())
		return;
	const auto& room = mApp->mRelay->GetRoom();

	// Stage Clear or P4 Victory recycle reporting (once per stage).
	if (room.hasStage &&
		(room.finish == RelayClient::FinishKind::StageClear || room.finish == RelayClient::FinishKind::Victory))
	{
		if (!mScoreStageRecycleSent || mScoreStageRecycleStageIdx != room.stage.index)
		{
			mScoreStageRecycleSent = true;
			mScoreStageRecycleStageIdx = room.stage.index;
			AutoCollectAllScoreModeDrops();
			mScoreTransitionRecycleSun = ComputeScoreModeRecycleSun();
			const auto& perks = mApp->GetRelayPerks();
			const int reserveSun = perks.ReserveOpeningSun() + perks.ReserveFlagSun();
			mScoreTransitionLedger = ScoreModeRules::ComputeTransitionLedger(
				mSunMoney,
				perks.HasScoreSunCompound(),
				mScoreTransitionRecycleSun,
				room.SelfSupplyShortagePenalty(),
				reserveSun);
			mApp->mRelay->ReportStageRecycle(room.stage.index, mScoreTransitionRecycleSun, mSunMoney);
		}
		if (IsRelayScoreEndless() && !mScoreEndlessSweepDone)
		{
			mScoreEndlessSweepDone = true;
			mApp->PlayFoley(FoleyType::FOLEY_THUNDER);
			for (Zombie* z : mZombies)
			{
				if (z && !z->mDead && !z->mMindControlled && z->mFromWave != Zombie::ZOMBIE_WAVE_CUTSCENE)
					z->DieNoLoot();
			}
		}
		return;
	}

	if (room.phase != 'P' || mPaused || mApp->mRelay->BlocksBattle())
		return;

	// Process authoritative Rush-Wave acknowledgments (+200 sun + temp no_sun_drop zombies).
	for (const auto& ack : mApp->mRelay->TakeRushAcks())
	{
		if (ack.bonusSun > 0)
			AddSunMoney(ack.bonusSun);
		for (const auto& sp : ack.tempSpawns)
		{
			const bool landOnly = sp.kind == ZOMBIE_NORMAL &&
				(sp.extraHelm != HELMTYPE_NONE || sp.shield != SHIELDTYPE_NONE);
			Zombie* z = sp.HasArmor()
				? AddZombieInRow(sp, PickRowForNewZombie(sp.kind, landOnly), std::max(0, mCurrentWave - 1))
				: AddZombie(sp.kind, std::max(0, mCurrentWave - 1));
			if (z)
			{
				z->mNoSunDrop = true;
				z->mRelayedNoSunDrop = false;
			}
		}
	}

	// P4 150s Hybrid Endless Horde driver
	if (IsRelayScoreEndless())
	{
		if (room.endlessRemainingMs == 0)
		{
			if (!mScoreEndlessSweepDone)
			{
				mScoreEndlessSweepDone = true;
				mApp->PlayFoley(FoleyType::FOLEY_THUNDER);
				for (Zombie* z : mZombies)
				{
					if (z && !z->mDead && !z->mMindControlled && z->mFromWave != Zombie::ZOMBIE_WAVE_CUTSCENE)
						z->DieNoLoot();
				}
			}
			return;
		}
		if (mScoreEndlessBatchCooldownMs > 0)
			mScoreEndlessBatchCooldownMs = std::max(0, mScoreEndlessBatchCooldownMs - 10);
		mScoreEndlessPeriodicMs += 10;

		const int highWater = ActiveGameConfig::Int("score_mode.endlessHighWatermark", 70, 20, 200);
		const int lowWater = ActiveGameConfig::Int("score_mode.endlessLowWatermark", 15, 1, 100);
		const int minInterval = ActiveGameConfig::Int("score_mode.endlessMinBatchIntervalMs", 1500, 200, 10000);
		const int live = CountScoreEndlessLiveEnemies();

		if (mScoreEndlessBatchCooldownMs == 0 && live < highWater &&
			!EgyptSandstormSystem::HasPendingWarnings(*this) && (mScoreEndlessBatchSeq == 0 || live < lowWater || mScoreEndlessPeriodicMs >= 6000))
		{
			++mScoreEndlessBatchSeq;
			mScoreEndlessBatchCooldownMs = minInterval;
			mScoreEndlessPeriodicMs = 0;
			EgyptGravestoneSystem::OnScoreEndlessBatch(*this, mScoreEndlessBatchSeq);
			const auto& stage = room.stage;
			const std::string_view mutator = stage.activeMutatorId ? std::string_view(*stage.activeMutatorId) : std::string_view{};
			const bool hasExp = ExtensionPlants::ExplorerAvailable();
			const bool hasTombRaiser = ExtensionPlants::TombRaiserAvailable();
			const auto batch = ScoreModeRules::GenerateEndlessBatch(
				room.endlessSeed, mScoreEndlessBatchSeq, static_cast<int>(stage.map), HasFrozenPool() ? "frozen_pool" : mutator, hasExp, stage.mapTheme, hasTombRaiser);
			auto storm = EgyptSandstormSystem::Begin(*this, mScoreEndlessBatchSeq, mScoreEndlessBatchSeq % 5 == 0, true);
			for (const auto& sp : batch)
			{
				if (EgyptSandstormSystem::Intercept(*this, storm, sp)) continue;
				const bool landOnly = sp.kind == ZOMBIE_NORMAL &&
					(sp.extraHelm != HELMTYPE_NONE || sp.shield != SHIELDTYPE_NONE);
				GrantScoreSteel(*this, sp.HasArmor() ? AddZombieInRow(sp, PickRowForNewZombie(sp.kind, landOnly), 0) : AddZombie(sp.kind, 0), mScoreEndlessBatchSeq % 3 == 0);
			}
			mApp->mRelay->ReportEndlessBatch(mScoreEndlessBatchSeq);
		}
		return;
	}

	// P1-P3 8s unlock (or 2s fast unlock) + 16s circular Rush-Wave timer
	if (mCurrentWave != mScoreWaveTracked)
	{
		mScoreWaveTracked = mCurrentWave;
		mScoreWaveElapsedMs = 0;
		mScoreRushWindowMs = 0;
		mScoreRushUnlocked = false;
	}
	if (mCurrentWave > 0 && mCurrentWave < mNumWaves)
	{
		mScoreWaveElapsedMs += 10;
		const int unlockMs = ScoreModeRules::RushUnlockMs();
		const int fastUnlockMs = ScoreModeRules::RushFastUnlockMs();
		const int windowMs = ScoreModeRules::RushWindowMs();
		const bool waveCleared = !EgyptSandstormSystem::HasPendingWarnings(*this) && CountScoreEndlessLiveEnemies() == 0;
		if (!mScoreRushUnlocked)
		{
			if (!EgyptSandstormSystem::HasPendingWarnings(*this) &&
				(mScoreWaveElapsedMs >= unlockMs || (mScoreWaveElapsedMs >= fastUnlockMs && waveCleared)))
			{
				mScoreRushUnlocked = true;
				mScoreRushWindowMs = windowMs;
			}
		}
		else if (mScoreRushWindowMs > 0)
		{
			mScoreRushWindowMs = std::max(0, mScoreRushWindowMs - 10);
			// Keep vanilla countdown from auto-triggering until our 16s ring expires
			if (mScoreRushWindowMs > 0 && mZombieCountDown < 50)
				mZombieCountDown = 50;
			if (mScoreRushWindowMs == 0)
			{
				// Natural 1.00x wave trigger
				if (mHugeWaveCountDown > 0)
					mHugeWaveCountDown = 1;
				else
					mZombieCountDown = 1;
			}
		}
	}
}

bool Board::HandleScoreModeHudClick(int x, int y)
{
	const auto* state = ActiveRelayRoom();
	if ((mApp->mRelay && mApp->mRelay->SpectatorTarget()) || !state || !IsRelayScoreMode() || mApp->mGameScene != SCENE_PLAYING ||
		state->finish != RelayClient::FinishKind::None || (!IsRelayScorePrep() && state->phase != 'P'))
		return false;
	const auto layout = BattleDock(*this);
	if (!layout.safe.Contains(x, y))
		return false;
	if (layout.tab.Contains(x, y))
	{
		mApp->PlaySample(SOUND_BUTTONCLICK);
		SetScoreDockExpanded(!mScoreDockExpanded, SDL_GetTicks());
		return true;
	}
	if (IsRelayScorePrep())
	{
		if (!mScoreDockExpanded || mScoreDockSlideT >= 1.0f)
			return false;
		if (layout.ready.Contains(x, y))
		{
			mScoreDockAutoHidePending = false;
			mApp->PlaySample(SOUND_BUTTONCLICK);
			if (mApp->mAugmentTestActive)
				ExitTestScorePrep();
			else
				mApp->mRelay->SendPrepReady(!state->prepSelfReady);
			return true;
		}
		return layout.dock.Contains(x, y);
	}
	if (mApp->mAugmentTestActive)
	{
		if (!IsRelayScoreEndless() && mScoreRushUnlocked && mScoreRushWindowMs > 0 &&
			mCurrentWave > 0 && mCurrentWave < mNumWaves && layout.wave.Contains(x, y))
		{
			const int windowMs = std::max(1, ScoreModeRules::RushWindowMs());
			const int progressBp = std::clamp(mScoreRushWindowMs * 10000 / windowMs, 1, 10000);
			const bool hasRushHorn = mApp->GetRelayPerks().HasScoreRushHorn();
			const int multBp = ScoreModeRules::RushMultiplierBp(progressBp, hasRushHorn);
			mApp->PlaySample(SOUND_BUTTONCLICK);
			AddTestScoreRushLayer(multBp);
			AddSunMoney(ScoreModeRules::RushBonusSun(hasRushHorn));
			const int stageIdx0 = std::clamp(mTestRoom.stage.index - 1, 0, 2);
			const auto tempSpawns = ScoreModeRules::GenerateRushTempZombies(
				mTestRoom.endlessSeed, static_cast<uint64_t>(mCurrentWave * 100 + mTestRoom.rushCapsules.size()),
				mCurrentWave, stageIdx0, static_cast<int>(mTestRoom.stage.map), HasFrozenPool() ? "frozen_pool" : std::string_view{},
				ExtensionPlants::ExplorerAvailable(), mTestRoom.stage.mapTheme, ExtensionPlants::TombRaiserAvailable());
			for (const auto& sp : tempSpawns)
			{
				const bool landOnly = sp.kind == ZOMBIE_NORMAL &&
					(sp.extraHelm != HELMTYPE_NONE || sp.shield != SHIELDTYPE_NONE);
				Zombie* z = sp.HasArmor()
					? AddZombieInRow(sp, PickRowForNewZombie(sp.kind, landOnly), std::max(0, mCurrentWave - 1))
					: AddZombie(sp.kind, std::max(0, mCurrentWave - 1));
				if (z)
				{
					z->mNoSunDrop = true;
					z->mRelayedNoSunDrop = false;
				}
			}
			mScoreRushUnlocked = false;
			mScoreRushWindowMs = 0;
			if (mHugeWaveCountDown > 0)
				mHugeWaveCountDown = 1;
			else
				mZombieCountDown = 1;
			return true;
		}
		return mScoreDockSlideT < 1.0f && layout.dock.Contains(x, y);
	}
	if (!mApp->mRelay)
		return mScoreDockSlideT < 1.0f && layout.dock.Contains(x, y);
	if (!IsRelayScoreEndless() && mScoreRushUnlocked && mScoreRushWindowMs > 0 &&
		mCurrentWave > 0 && mCurrentWave < mNumWaves && layout.wave.Contains(x, y))
	{
		const int windowMs = std::max(1, ScoreModeRules::RushWindowMs());
		const int progressBp = std::clamp(mScoreRushWindowMs * 10000 / windowMs, 1, 10000);
		mApp->PlaySample(SOUND_BUTTONCLICK);
		mApp->mRelay->RequestRushWave(mCurrentWave, progressBp);
		mScoreRushUnlocked = false;
		mScoreRushWindowMs = 0;
		if (mHugeWaveCountDown > 0)
			mHugeWaveCountDown = 1;
		else
			mZombieCountDown = 1;
		return true;
	}
	return mScoreDockSlideT < 1.0f && layout.dock.Contains(x, y);
}

static void DrawScorePrepStoneButton(Graphics* g, const Rect& button, bool down, bool hover)
{
	// DrawStoneButton repeats whole center tiles and ignores the requested texture height.
	const auto* left = down ? IMAGE_BUTTON_DOWN_LEFT : IMAGE_BUTTON_LEFT;
	const auto* mid = down ? IMAGE_BUTTON_DOWN_MIDDLE : IMAGE_BUTTON_MIDDLE;
	const auto* right = down ? IMAGE_BUTTON_DOWN_RIGHT : IMAGE_BUTTON_RIGHT;
	const int caps = left->mWidth + right->mWidth;
	const int tiles = std::max(1, (button.mWidth - caps + mid->mWidth / 2) / mid->mWidth);
	const int width = caps + tiles * mid->mWidth;
	Graphics stone(*g);
	stone.ClipRect(button);
	stone.SetLinearBlend(true);
	stone.SetScale(float(button.mWidth) / width, float(button.mHeight) / left->mHeight,
		float(button.mX), float(button.mY));
	DrawStoneButton(&stone, button.mX, button.mY, width, left->mHeight, down, hover, "");
	if (hover && !down)
	{
		stone.SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
		stone.SetColorizeImages(true);
		stone.SetColor(Color(255, 246, 224, 36));
		DrawStoneButton(&stone, button.mX, button.mY, width, left->mHeight, false, true, "");
	}
}

void Board::DrawScoreModeHud(Graphics* g)
{
	const auto* state = ActiveRelayRoom();
	if ((mApp->mRelay && mApp->mRelay->SpectatorTarget()) || !state || !IsRelayScoreMode() || mApp->mGameScene != SCENE_PLAYING)
		return;
	const auto& room = *state;
	const bool prep = IsRelayScorePrep();
	if (!prep && (room.phase != 'P' || room.finish != RelayClient::FinishKind::None))
		return;

	using Art = RelayDraftUi::HudArt;
	const auto layout = BattleDock(*this);
	const Rect& dock = layout.dock;
	const int x = dock.mX, y = dock.mY, w = dock.mWidth;
	const int middle = x + w / 2;
	const Color gold(255, 231, 146), ivory(255, 247, 214);
	const auto hot = [&](const Rect& r) {
		return mWidgetManager && mWidgetManager->mMouseIn && mCursorObject->mCursorType == CURSOR_TYPE_NORMAL &&
			r.Contains(mWidgetManager->mLastMouseX - mX, mWidgetManager->mLastMouseY - mY);
	};
	if (!prep && !IsRelayScoreEndless() && mScoreRushUnlocked && mScoreRushWindowMs > 0 && mCurrentWave > 0 && mCurrentWave < mNumWaves)
	{
		const int progress = std::clamp(mScoreRushWindowMs * 10000 / std::max(1, ScoreModeRules::RushWindowMs()), 1, 10000);
		const auto mult = std::format("{:.2f}", ScoreModeRules::RushMultiplierBp(progress, mApp->GetRelayPerks().HasScoreRushHorn()) / 100.0);
		const int seconds = (mScoreRushWindowMs + 999) / 1000;
		DrawWaveMedallion(g, *mApp, layout.wave, progress / 10000.f, hot(layout.wave), true,
			std::vformat(mApp->GetString("RELAY_SCORE_RUSH_BTN", "Rush ×{}"), std::make_format_args(mult)),
			std::vformat(mApp->GetString("RELAY_ENEMY_HEX_SECONDS", "{}s"), std::make_format_args(seconds)));
	}

	Graphics clipped(*g);
	clipped.ClipRect(layout.safe);
	g = &clipped;
	const bool tabHot = hot(layout.tab);
	RelayDraftUi::DrawHudArt(g, *mApp, Art::Tab, layout.tab, false, tabHot);
	const int arrowY = layout.tab.mY + 7;
	for (int shadow = 1; shadow >= 0; --shadow)
	{
		g->SetColor(shadow ? Color(22, 19, 32) : tabHot ? Color(245, 215, 110) : Color(220, 227, 238));
		for (int row = 0; row < 7; ++row)
		{
			const int half = mScoreDockExpanded ? 6 - row : row;
			g->FillRect(middle - half, arrowY + row + shadow, 2 * half + 1, 1);
		}
	}
	if (mScoreDockSlideT >= 1.0f)
		return;
	RelayDraftUi::DrawHudArt(g, *mApp, Art::Dock, dock);
	if (prep)
	{
		const Rect& button = layout.ready;
		const bool ready = room.prepSelfReady;
		const bool hover = mScoreDockExpanded && hot(button);
		const bool down = hover && mWidgetManager->mDownButtons;
		const int textWidth = button.mX - x - 18;
		DockText(g, {x + 14, y + 8, textWidth, 18},
			mApp->GetString("RELAY_SCORE_PREP_TITLE", "Free Prep (0 CD · 100% Shovel Refund)"), 11, gold);
		const auto count = std::vformat(ready
			? mApp->GetString("RELAY_SCORE_PREP_WAIT", "Ready {}/{} · Cancel to adjust")
			: mApp->GetString("RELAY_SCORE_PREP_COUNT", "Ready {}/{}"),
			std::make_format_args(room.prepReadyCount, room.prepTotalCount));
		DockText(g, {x + 14, y + 25, textWidth, 18}, count, 11, ivory);
		DrawScorePrepStoneButton(g, button, down, hover);
		DockText(g, {button.mX + 9, button.mY + int(down), button.mWidth - 18, button.mHeight},
			ready ? mApp->GetString("RELAY_SCORE_PREP_CANCEL", "Cancel Ready")
			      : mApp->GetString("RELAY_SCORE_PREP_READY", "Ready for Battle"), 13,
			ready ? Color(230, 236, 245) : Color(245, 215, 110));
		return;
	}

	auto digits = std::to_string(room.normalizedRankScore);
	for (int i = int(digits.size()) - 3; i > int(digits.front() == '-'); i -= 3)
		digits.insert(i, 1, ',');
	const auto score = std::vformat(mApp->GetString("RELAY_SCORE_HUD_NORMALIZED", "Rank Score {}"),
		std::make_format_args(digits));
	const int side = w / 2 - 44;
	DockText(g, {x + 12, y + 7, side, 19}, score, 13, gold);
	const int threshold = std::max(1, ScoreModeRules::SunDropThresholdBp(room.stage.index, mStageSunDropCount));
	const int charge = std::clamp(mApp->mScoreKillValueBpAccum, 0, threshold);
	const int unit = std::max(1, ScoreModeRules::BpPerValue());
	const auto ratio = std::format("{:g}/{:g}", double(charge) / unit, double(threshold) / unit);
	DockText(g, {x + 12, y + 26, side, 17},
		std::vformat(mApp->GetString("RELAY_SCORE_SUN_ACCUM_HUD", "Sun {}"), std::make_format_args(ratio)), 11, ivory);
	Graphics chargeBar(*g);
	const int barWidth = std::max(0, side - 18);
	chargeBar.SetColor(Color(50, 35, 20, 180));
	chargeBar.FillRect(x + 21, y + 43, barWidth, 2);
	chargeBar.SetColor(gold);
	chargeBar.FillRect(x + 21, y + 43, barWidth * charge / threshold, 2);
	if (IsRelayScoreEndless())
	{
		const auto seconds = (room.endlessRemainingMs + 999) / 1000;
		const auto clock = std::format("{:02}:{:02}", seconds / 60, seconds % 60);
		const std::string label = seconds ? std::vformat(mApp->GetString("RELAY_SCORE_ENDLESS_TIMER", "Final Horde · {} left"),
			std::make_format_args(clock)) : std::string(mApp->GetString("RELAY_SCORE_ENDLESS_CLEARING", "Sky-Strike Clearing..."));
		const Rect timer(middle, y + 9, w / 2 - 10, 34);
		RelayDraftUi::DrawHudArt(g, *mApp, Art::Pact, timer);
		const int pulse = 176 + int(72 * std::sin(SDL_GetTicks() * 0.008));
		DockText(g, {middle + 10, timer.mY, timer.mWidth - 20, 34}, label, 13,
			seconds && seconds <= 30 ? Color(255, pulse, pulse) : ivory);
		return;
	}

	RelayDraftUi::DrawHudArt(g, *mApp, Art::Crest, {middle - 29, y - 6, 58, 58});
	DockText(g, {middle - 21, y - 6, 42, 58}, std::format("×{:.2f}", room.rushTotalMultBp / 100.0), 13, gold);

	const int count = int(room.rushCapsules.size());
	const int columns = side >= 136 && count > 2 ? 2 : 1;
	const int shown = count > columns * 2 ? columns * 2 - 1 : count;
	const int cell = side / columns;
	for (int i = 0; i < shown + int(count > shown); ++i)
	{
		const Rect slot(middle + 32 + i % columns * cell, y + (count == 1 ? 16 : 6 + i / columns * 20), cell - 1, 20);
		RelayDraftUi::DrawHudArt(g, *mApp, Art::Capsule, slot);
		const Rect content(slot.mX + 6, slot.mY - 1, slot.mWidth - 12, 19);
		if (i == shown)
		{
			const int extra = count - shown;
			DockText(g, content, std::vformat(mApp->GetString("RELAY_SCORE_RUSH_MORE", "+{} more"),
				std::make_format_args(extra)), 10, gold);
			break;
		}
		const auto& cap = room.rushCapsules[i];
		const auto seconds = (cap.remainingMs + 999) / 1000;
		const auto time = std::vformat(mApp->GetString("RELAY_ENEMY_HEX_SECONDS", "{}s"), std::make_format_args(seconds));
		DockText(g, content, std::format("×{:.2f} {}", cap.multBp / 100.0, time), 10, ivory);
		Graphics bar(*g);
		bar.SetColor(Color(243, 185, 66));
		bar.FillRect(content.mX, slot.mY + 15, int(content.mWidth * std::min<uint64_t>(cap.remainingMs, ScoreModeRules::RushDurationMs()) / ScoreModeRules::RushDurationMs()), 2);
	}
}

void Board::DrawRelayFinish(Graphics* g)
{
	Graphics viewport(*g);
	viewport.Translate(-mX, -mY);
	DrawRelayFinish(*mApp, &viewport, this);
}

void Board::DrawRelayFinish(LawnApp& app, Graphics* g, Board* board)
{
	if (app.mAugmentTestActive && board)
	{
		DrawRelayFinish(app, g, board->mTestRoom, board->mTestFinishRemainingMs, false, board);
		return;
	}
	const auto& aRelay = *app.mRelay;
	DrawRelayFinish(app, g, aRelay.GetRoom(), aRelay.GetFinishRemainingMs(), !aRelay.Teammates().empty(), board);
}

void Board::DrawRelayFinish(LawnApp& app, Graphics* g, const RelayClient::RoomInfo& aRoom,
	uint64_t aRemaining, bool hasTeammates, Board* board)
{
	if (aRoom.finish == RelayClient::FinishKind::DefeatPending && aRoom.defeatScene.kind != ZOMBIE_INVALID)
		return;
	using namespace RelayTombUi;
	const auto drawCountdown = [&](Rect slot, int total, Color tint) {
		Progress(g,slot,aRemaining,total,tint);
		Text(g,slot,Format(app,"RELAY_STAGE_NEXT_COUNTDOWN","Next stage in {}s",
			std::max<uint64_t>(1,(aRemaining+999)/1000)),14,Color::White);
	};
	if (aRoom.finish == RelayClient::FinishKind::StageClear)
	{
		if (aRoom.gameMode == RelayClient::GameMode::Score)
		{
			const int aTotalMs = ScoreModeRules::StageClearTransitionMs();
			const int aElapsed = aTotalMs - static_cast<int>(std::min<uint64_t>(aTotalMs, aRemaining));
			const ScoreModeRules::TransitionLedger ledger = aRoom.hasTransitionLedger
				? aRoom.transitionLedger
				: (board ? board->mScoreTransitionLedger : ScoreModeRules::TransitionLedger{});
			const bool hasPlantRefundAnim = ledger.plantRefundSun > 0 && app.GetRelayPerks().ScoreRootRecyclePercent() > 0;
			// Phase 1 (0.0 - 1.1s): ONLY play plant-sparkle flight animation when root recycle actually refunded > 0 sun!
			if (hasPlantRefundAnim && aElapsed < 1100 && board)
			{
				const float t = static_cast<float>(aElapsed) / 1100.0f;
				const int glowAlpha = static_cast<int>(210.0f * (1.0f - t * 0.6f));
				for (const Plant* p : board->mPlants)
				{
					if (!p || p->mDead || p->mPlantHealth <= 0 || p->mPlantedSunCost <= 0)
						continue;
					const float sx = static_cast<float>(p->mX + 36);
					const float sy = static_cast<float>(p->mY + 36);
					const float ox = sx + (46.0f - sx) * t * t;
					const float oy = sy + (38.0f - sy) * t * t;
					RelayDraftUi::DrawStarSparkleAt(g, app, sx, sy, 32.0f * (1.0f - t * 0.5f), glowAlpha);
					RelayDraftUi::DrawStarSparkleAt(g, app, ox, oy, 22.0f, 245);
				}
				const int riseY = 230 - static_cast<int>(t * 44.0f);
				Text(g,{155,riseY-20,490,32},Format(app,"RELAY_SCORE_TRANSITION_RECYCLE","Root Recycle +{} Sun",
					Number(ledger.plantRefundSun)),19,Gold);
				Text(g,{155,riseY+12,490,28},Format(app,"RELAY_SCORE_TRANSITION_STAGE_BONUS","Stage Clear +{}",
					Number(ScoreModeRules::StageClearBonus(aRoom.hasStage ? aRoom.stage.index : 1))),15,Green);
			}
			else
			{
				struct Row { std::string label, value; Color color; };
				std::vector<Row> rows;
				rows.push_back({app.GetString("RELAY_SCORE_LEDGER_WALLET","Unspent Sun"),Number(ledger.walletCarryover),White});
				if (ledger.interestSun > 0)
					rows.push_back({app.GetString("RELAY_SCORE_LEDGER_INTEREST","Sun Compound"),"+"+Number(ledger.interestSun),Green});
				if (ledger.plantRefundSun > 0)
					rows.push_back({app.GetString("RELAY_SCORE_LEDGER_REFUND","Root Recycle"),"+"+Number(ledger.plantRefundSun),Green});
				// Already net of Supply Shortage, including the configured floor.
				rows.push_back({app.GetString("RELAY_SCORE_LEDGER_SUPPLY","Transition Supply"),"+"+Number(ledger.transitionSupplySun),Blue});
				if (ledger.reserveSun > 0)
					rows.push_back({app.GetString("RELAY_SCORE_LEDGER_RESERVE","Reserve Bonus"),"+"+Number(ledger.reserveSun),Color(255,212,59)});

				const int h = 282 + int(rows.size())*28;
				const int y = 328-h/2;
				const auto footer = DrawStageClearTombPanel(g,app,{208,y,384,h});
				Text(g,{277,y+36,246,34},app.GetString("RELAY_STAGE_CLEAR","Stage Clear"),19,Gold);
				Well(g,{267,y+76,266,26});
				const auto bonus = Format(app,"RELAY_SCORE_TRANSITION_STAGE_BONUS","Stage Clear +{}",
					Number(ScoreModeRules::StageClearBonus(aRoom.hasStage ? aRoom.stage.index : 1)));
				const auto rank = Format(app,"RELAY_SCORE_HUD_NORMALIZED","Rank Score {}",Number(aRoom.normalizedRankScore));
				Text(g,{271,y+76,258,26},bonus+" · "+rank,13,Gold);
				Well(g,{324,y+129,152,26},true);
				Text(g,{328,y+129,144,26},app.GetString("RELAY_SCORE_LEDGER_TITLE","Sun Ledger"),14);
				int line = y+163;
				for (const auto& row : rows)
				{
					Text(g,{283,line,142,28},row.label,13,White,DS_ALIGN_LEFT);
					Text(g,{425,line,92,28},row.value,14,row.color,DS_ALIGN_RIGHT);
					line += 28;
				}
				Fill(g,{283,line+4,234,1},Color(126,122,143));
				Text(g,{283,line+10,123,32},app.GetString("RELAY_SCORE_LEDGER_TOTAL","Next Stage Sun"),15,Gold,DS_ALIGN_LEFT);
				Reanimation sun;
				sun.ReanimationInitializeType(420,line+26,REANIM_SUN);
				sun.OverrideScale(0.28f,0.28f);
				sun.Draw(g);
				Text(g,{436,line+10,81,32},Number(ledger.totalNextSun),19,Gold,DS_ALIGN_RIGHT);
				drawCountdown(footer,aTotalMs,Gold);
			}
			return;
		}
		const int aElapsed = RelayStageClearMs - static_cast<int>(std::min<uint64_t>(RelayStageClearMs, aRemaining));
		if (board && hasTeammates && aElapsed < RelayFinishHudSlideMs && app.mRelay)
		{
			const auto& aRelay = *app.mRelay;
			const auto aLayout = GetRelayPortraitLayout(*board, static_cast<int>(aRelay.Teammates().size()));
			const int aSlide = (aLayout.x + aLayout.size - aLayout.visibleLeft) * aElapsed / RelayFinishHudSlideMs;
			Graphics aHud(*g);
			aHud.Translate(board->mX - aSlide, board->mY);
			board->DrawRelaySupport(&aHud);
		}
		const bool reward = board && board->mRelayVariantBagSpawned && board->mRelayVariantBagUnits > 0;
		const Rect r(208,104,384,reward ? 206 : 198);
		const auto footer = DrawStageClearTombPanel(g,app,r);
		const auto title = aRoom.hasStage ? Format(app,"RELAY_RESULT_TOMB_CLEAR","Stage {} / {} Clear",
			aRoom.stage.index,aRoom.stage.total) : app.GetString("RELAY_STAGE_CLEAR","Stage Clear");
		Text(g,{273,r.mY+36,254,34},title,19,Color(232,241,255));
		const int timeY = r.mY + (reward ? 76 : 115);
		if (reward)
			Well(g,{284,timeY,232,26});
		const auto time = Format(app,"RELAY_RESULT_TOMB_BATTLE","Stage combat (local) {}",Clock(app.mResultClock.stageMs));
		Text(g,{287,timeY,226,reward ? 26 : 20},time,14,Blue);
		if (reward)
		{
			const auto dollars = int64_t(board->mRelayVariantBagUnits)*RelayCoinRules::kDisplayDollarsPerUnit;
			Well(g,{290,r.mY+118,220,22});
			Text(g,{295,r.mY+118,210,22},Format(app,"RELAY_RESULT_TOMB_BAG","Variant bag +${}",Number(dollars)),13,Gold);
		}
		drawCountdown(footer,RelayStageClearMs,Blue);
		return;
	}

	const bool sandbox = app.mAugmentTestActive && board;
	const auto countdown = Format(app,"RELAY_RESULT_AUTO_RETURN","Returning to the room in {}s",(aRemaining+999)/1000);
	if (!sandbox && app.mResultClock.acknowledged)
	{
		Well(g,{245,112,310,34});
		Text(g,{251,112,298,34},countdown,15,Gold);
		return;
	}
	g->SetColor(Color(15,14,25,118));
	g->FillFullScreenRect(Rect(0,0,BOARD_WIDTH,BOARD_HEIGHT));
	if (aRoom.finish == RelayClient::FinishKind::DefeatPending)
	{
		RelayTombUi::Dialog(g,{200,248,400,120});
		Text(g,{224,279,352,56},app.GetString("RELAY_RESULT_DEFEAT","Defeat"),19,Loss);
		return;
	}
	const bool score = aRoom.gameMode == RelayClient::GameMode::Score;
	const bool won = aRoom.finish == RelayClient::FinishKind::Victory;
	const Color accent = !won ? Loss : score ? Gold : Color(143,211,255);
	const auto title = score
		? (won ? app.GetString("RELAY_RESULT_TOMB_SCORE_WIN","Score Mode · Victory") :
			app.GetString("RELAY_RESULT_TOMB_SCORE_LOSS","Score Mode · Defeat"))
		: (won ? app.GetString("RELAY_RESULT_TOMB_RACE_WIN","Race Mode · Victory") :
			app.GetString("RELAY_RESULT_TOMB_RACE_LOSS","Race Mode · Defeat"));
	RelayTombUi::Dialog(g,{80,123,640,436});
	Text(g,{135,136,530,30},title,19,accent);
	Well(g,{114,170,572,62});
	const int mowers = 7 - std::popcount(aRoom.usedMowerRows & 127u);
	const auto mowerLabel = Format(app,"RELAY_RESULT_TOMB_MOWERS","Mowers {}/7",mowers);
	const auto member = std::ranges::find(aRoom.members,aRoom.self,&RelayClient::RoomMember::seat);
	const int players = int(aRoom.resultRows.empty() ? aRoom.members.size() : aRoom.resultRows.size());
	const int stage = aRoom.hasStage ? aRoom.stage.index : 1;
	if (score)
	{
		const auto outcome = won ? app.GetString("RELAY_RESULT_VICTORY","Victory") : app.GetString("RELAY_RESULT_DEFEAT","Defeat");
		Text(g,{123,173,554,30},Format(app,"RELAY_RESULT_TOMB_RANK","Rank Score {}",Number(aRoom.normalizedRankScore)),19,Gold);
		Text(g,{123,203,554,24},Format(app,"RELAY_RESULT_TOMB_TEAM","Team {} · {} players · {} P{}",
			Number(aRoom.rawTeamTotalScore),players,outcome,stage),13);
		const auto notSettled = app.GetString("RELAY_RESULT_TOMB_NO_BONUS","Not awarded");
		const int64_t mowerPoints = won ? int64_t(mowers)*ActiveGameConfig::Int("score_mode.mowerBonusPerSlot",4000,0,100000) : 0;
		const auto publicLabel = Format(app,"RELAY_RESULT_TOMB_PUBLIC","Team Public {}",Number(aRoom.teamPublicScore));
		const bool seated = aRoom.self >= 1 && aRoom.self <= 4 && !aRoom.observerSeat;
		const int64_t seat = seated ? aRoom.seatScores[aRoom.self-1] : 0;
		const bool hasSun = seated && won && board;
		const int sun = hasSun ? std::max(0, sandbox || !board->mScoreStageRecycleSent ?
			board->mSunMoney : board->mScoreTransitionLedger.walletCarryover) : 0;
		const int rate = ScoreModeRules::RemainingSunScorePerSun();
		const int64_t converted = int64_t(sun)*rate;
		const int64_t plantPoints = hasSun && !sandbox ?
			int64_t(board->mScoreTransitionRecycleSun)*ScoreModeRules::SurvivingPlantScorePerSun() : 0;
		const auto output = Format(app,"RELAY_RESULT_TOMB_OUTPUT","Seat Output {}",seated ? Number(seat) : "-");
		for (int i=0; i<2; ++i)
		{
			const int x = 114+290*i;
			Well(g,{x,238,282,82});
			Well(g,{x+27,243,228,23},true);
			Text(g,{x+30,243,222,23},i ? output : publicLabel,14,Gold);
		}
		Text(g,{121,268,268,22},Format(app,"RELAY_RESULT_TOMB_STAGES","Stage points {}",
			Number(std::max<int64_t>(0,aRoom.teamPublicScore-mowerPoints))));
		Text(g,{121,291,268,22},mowerLabel+" · "+(won ? "+"+Number(mowerPoints) : notSettled),13,won ? Green : Color(175,174,185));
		// The wire combines kills, rush multipliers and charm support in seatScores.
		Text(g,{411,268,268,22},Format(app,"RELAY_RESULT_TOMB_KILLS","Kills, rush & charm {}",
			seated && (!won || (hasSun && seat >= converted + plantPoints)) ? Number(seat-converted-plantPoints) : "-"));
		Text(g,{411,291,268,22},Format(app,"RELAY_RESULT_TOMB_SUN","Sun {} × {} = {}",
			hasSun ? Number(sun) : "-",rate,hasSun ? Number(converted) : won ? "-" : notSettled),13,won ? Gold : Color(175,174,185));
	}
	else
	{
		const auto& clock = app.mResultClock;
		const auto time = sandbox ? Format(app,"RELAY_RESULT_TOMB_BATTLE","Stage combat (local) {}",Clock(clock.stageMs)) :
			Format(app,"RELAY_RESULT_TOMB_RTA","Local RTA {} · Combat {}",Clock(clock.elapsedMs),Clock(clock.combatMs));
		Text(g,{123,173,554,30},time,19,accent);
		Text(g,{123,203,554,24},RelayDifficultyName(app,aRoom.difficulty)+" · "+mowerLabel,15);
		Well(g,{114,238,572,82});
		std::string detail = won ? app.GetString("RELAY_RESULT_VICTORY","Victory") : app.GetString("RELAY_RESULT_DEFEAT","Defeat");
		if (!won && aRoom.defeatScene.kind != ZOMBIE_INVALID)
		{
			const auto kind = aRoom.defeatScene.kind;
			const auto name = kind == ZOMBIE_EXPLORER ? app.GetString("ZOMBIE_EXPLORER", "Explorer Zombie") :
				kind == ZOMBIE_TOMB_RAISER ? app.GetString("ZOMBIE_TOMB_RAISER", "Tomb Raiser Zombie") :
				kind == ZOMBIE_PUPPETEER ? app.GetString("ZOMBIE_PUPPETEER", "Puppeteer") :
				kind == ZOMBIE_PUPPET ? app.GetString("ZOMBIE_PUPPET", "Puppet") :
				std::string(PvzpStringTranslate(std::format("[{}]",GetZombieDefinition(kind).mZombieName)));
			detail = Format(app,"RELAY_RESULT_BREACH_ZOMBIE","Defeat - {} entered the house",name);
		}
		Text(g,{125,246,550,30},detail,15,accent);
		if (member != aRoom.members.end())
			Text(g,{125,279,550,28},Format(app,"RELAY_RESULT_TOMB_CORRUPTION","Personal corruptions: {}",member->personalCorruptionEntries.size()));
	}
	const int columns[] = {120,291,423,551,680};
	const auto cell = [&](int i,int y,const std::string& label,Color color) {
		Text(g,{columns[i]+2,y,columns[i+1]-columns[i]-4,20},label,13,color);
	};
	Well(g,{114,326,572,109});
	cell(0,330,app.GetString("RELAY_RESULT_PLAYER","Player"),Gold);
	cell(1,330,score ? app.GetString("RELAY_SCORE_RESULT_SEAT_SCORE","Seat Score") : app.GetString("RELAY_RESULT_BOSS_DAMAGE","Boss Damage"),Gold);
	cell(2,330,score ? app.GetString("RELAY_RESULT_DAMAGE","Damage Dealt") : app.GetString("RELAY_RESULT_SUN_SUPPORT","Sun Support"),Gold);
	cell(3,330,score ? app.GetString("RELAY_RESULT_SUN_SUPPORT","Sun Support") : app.GetString("RELAY_RESULT_CARD_SUPPORT","Card Deliveries"),Gold);
	int y = 350;
	for (const auto& row : aRoom.resultRows)
	{
		const int64_t seat = row.seat>=1 && row.seat<=4 ? aRoom.seatScores[row.seat-1] : 0;
		cell(0,y,row.name.empty() ? app.GetString("RELAY_ROOM_DEFAULT_PLAYER","Player") : row.name,White);
		cell(1,y,score ? Number(seat) : Number(row.damage),score ? Gold : White);
		cell(2,y,Number(score ? row.damage : row.sun),White);
		cell(3,y,Number(score ? row.sun : row.cards),White);
		y += 20;
	}
	if (!aRoom.serverAddress.empty())
	{
		if (won && aRoom.cloudSaveStatus.kind == RelayCloudSave::StatusKind::ClearedOnVictory)
			Text(g,{115,437,570,22},app.GetString("RELAY_CLOUD_CLEARED_VICTORY","Run cleared! Cloud save slot has been automatically released."),11,Green);
		else if (!won && aRoom.cloudSaveStatus.kind == RelayCloudSave::StatusKind::WipedOnDefeat)
			Text(g,{115,437,570,22},app.GetString("RELAY_CLOUD_WIPED_DEFEAT","Cloud save was wiped on defeat and the slot has been released."),11,Loss);
	}
	if (!sandbox)
		Text(g,{115,461,570,22},countdown,13,Gold);
	const bool confirmHover = app.mWidgetManager &&
		ConfirmButton().Contains(app.mWidgetManager->mLastMouseX, app.mWidgetManager->mLastMouseY);
	Button(g,ConfirmButton(),app.GetString("RELAY_RESULT_TOMB_CONFIRM","Confirm"),Gold,confirmHover);
}

void Board::UpdateDriftwood()
{
	const int aMin = ActiveGameConfig::Int("stage_mutators.full_pool.driftMinSeconds", 35, 1, 600);
	const int aMax = ActiveGameConfig::Int("stage_mutators.full_pool.driftMaxSeconds", 45, aMin, 600);
	if (mDriftwoodCountdown == 0)
		mDriftwoodCountdown = RandRangeInt(aMin, aMax) * 100;
	else if (--mDriftwoodCountdown == 0 && mDriftwood.size() < 12)
		mDriftwood.push_back({static_cast<float>(BOARD_WIDTH), Rand(MAX_GRID_SIZE_Y), 0, 0, mNextDriftwoodNetId++});

	const float aSpeed = ActiveGameConfig::Number("stage_mutators.full_pool.driftSpeedPixelsPerSecond", 22, 1, 200) / 100.0f;
	for (auto& aLog : mDriftwood)
	{
		++aLog.age;
		if (aLog.hit == 0)
			aLog.x -= aSpeed;
		else if (--aLog.hit == 0)
			aLog.x = -81.0f;
	}
	std::erase_if(mDriftwood, [](const auto& log) { return log.x < -80.0f; });
	for (auto& aPiece : mDriftSplinters)
	{
		if (aPiece.splashTicks > 0)
		{
			--aPiece.splashTicks;
			continue;
		}
		if (aPiece.y >= aPiece.waterY && aPiece.vy >= 0)
			continue;
		aPiece.x += aPiece.vx;
		aPiece.y += aPiece.vy;
		aPiece.vy += 0.15f;
		aPiece.angle += aPiece.spin;
		if (aPiece.y >= aPiece.waterY && aPiece.vy >= 0)
		{
			aPiece.splashTicks = 16;
			mApp->AddPvzpParticle(aPiece.x, aPiece.waterY, RENDER_LAYER_TOP, PARTICLE_POOL_SPLASH);
		}
	}
	std::erase_if(mDriftSplinters, [](const auto& piece) {
		return piece.splashTicks == 0 && piece.y >= piece.waterY && piece.vy >= 0;
	});
}

static Rect DriftwoodBounds(int x, int y)
{
	return Rect(x - 3, y - 3, 86, 66);
}

Rect Board::DriftwoodHitRect(const Driftwood& theLog)
{
	const float aTime = theLog.age / 100.0f;
	const int y = FloatRoundToInt(GridToPixelY(8, theLog.row) + 20.0f + std::sin(aTime * 2.5f) * 3.0f);
	return DriftwoodBounds(FloatRoundToInt(theLog.x), y);
}

bool Board::IsDriftwoodUnderPointer(int theX, int theY)
{
	return HasFullPool() && mCursorObject->mCursorType == CURSOR_TYPE_NORMAL &&
		(!mApp->mRelay || !mApp->mRelay->SpectatorTarget()) &&
		std::ranges::any_of(mDriftwood, [&](const auto& log) {
			return !log.hit && DriftwoodHitRect(log).Contains(theX, theY);
		});
}

bool Board::SmashDriftwood(int theX, int theY)
{
	if (mCursorObject->mCursorType != CURSOR_TYPE_NORMAL)
		return false;
	for (auto it = mDriftwood.rbegin(); it != mDriftwood.rend(); ++it)
	{
		if (!it->hit && DriftwoodHitRect(*it).Contains(theX, theY))
			return BreakDriftwood(*it);
	}
	return false;
}

bool Board::SmashDriftwoodById(uint64_t theId)
{
	const auto log = std::ranges::find(mDriftwood, theId, &Driftwood::netId);
	return log != mDriftwood.end() && BreakDriftwood(*log);
}

bool Board::BreakDriftwood(Driftwood& aLog)
{
	if (aLog.hit || !HasFullPool() || !CanInteractWithBoardButtons(false) || mLevelComplete ||
		HasLevelAwardDropped() || !mCoins.HasCapacity() || mApp->mGameScene != SCENE_PLAYING)
		return false;

	const int aY = GridToPixelY(8, aLog.row) + 20;

	SeedType aSeed;
	do
	{
		aSeed = static_cast<SeedType>(Rand(SEED_IMITATER));
	}
	while (aSeed == SEED_GRAVEBUSTER || aSeed == SEED_PLANTERN || aSeed == SEED_FLOWERPOT ||
		aSeed == SEED_INSTANT_COFFEE || aSeed == SEED_POTATOMINE || aSeed == SEED_SPIKEWEED || aSeed == SEED_SPIKEROCK ||
		(IsRelayScoreMode() && (ScoreModeRules::IsBannedSunPlant(aSeed) || aSeed == SEED_MARIGOLD)));
	Plant::PreloadPlantResources(aSeed);
	auto* aCard = AddCoin(static_cast<int>(aLog.x) + 24, aY, COIN_USABLE_SEED_PACKET, COIN_MOTION_FROM_PLANT);
	if (!aCard)
		return false;
	aCard->mUsableSeedType = Weather::Card(aSeed, HasFrozenPool());
	aCard->mIsVaseDropCard = true;
	aLog.hit = 6;
	mApp->PlayFoley(FOLEY_VASE_BREAKING);
	const int aPieces = RandRangeInt(6, 10);
	for (int i = 0; i < aPieces && mDriftSplinters.size() < 120; ++i)
	{
		mDriftSplinters.push_back({aLog.x + 40.0f, aY + 32.0f, RandRangeFloat(-2.8f, 2.8f),
			RandRangeFloat(-4.8f, -1.9f), aY + 54.0f, RandRangeFloat(-0.5f, 0.5f),
			RandRangeFloat(-0.15f, 0.15f), Rand(4), 0});
	}
	return true;
}

std::vector<Board::DriftwoodVisual> Board::DriftwoodVisuals()
{
	std::vector<DriftwoodVisual> aVisuals;
	aVisuals.reserve(mDriftwood.size() + mDriftSplinters.size());
	for (const auto& aLog : mDriftwood)
	{
		const float aTime = aLog.age / 100.0f;
		const float y = GridToPixelY(8, aLog.row) + 20.0f + std::sin(aTime * 2.5f) * 3.0f;
		aVisuals.push_back({aLog.x, y, std::sin(aTime * 2.0f) * 0.05f, 0, aLog.hit ? 255 : aLog.age % 200});
	}
	for (const auto& aPiece : mDriftSplinters)
	{
		if (aPiece.splashTicks > 0)
			aVisuals.push_back({aPiece.x, aPiece.waterY, 0.0f, 2, aPiece.splashTicks});
		else
			aVisuals.push_back({aPiece.x, aPiece.y, aPiece.angle, 1, aPiece.cel});
	}
	return aVisuals;
}

void Board::DrawDriftwood(Graphics* g, std::span<const DriftwoodVisual> theVisuals, bool theLocal)
{
	const Point aMouse(mWidgetManager->mLastMouseX - mX, mWidgetManager->mLastMouseY - mY);
	DrawDriftwoodVisuals(*mApp, g, theVisuals, mDriftwoodArt, theLocal ? &aMouse : nullptr);
}

void Board::DrawDriftwoodVisuals(LawnApp& theApp, Graphics* g, std::span<const DriftwoodVisual> theVisuals,
	DriftwoodArt& theArt, const Point* theMouse)
{
	if (theVisuals.empty())
		return;
	if (!theArt.loaded)
	{
		theArt.loaded = true;
		const auto aLoad = [&theApp](const char* path, int w, int h) -> std::unique_ptr<GLImage> {
			std::unique_ptr<GLImage> anImage(theApp.GetImage(path));
			const char* aBase = nullptr;
#ifndef __ANDROID__
			if (!anImage)
				if ((aBase = SDL_GetBasePath()))
					anImage.reset(theApp.GetImage(std::string(aBase) + path));
#endif
			if (!anImage)
			{
				SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
					"Could not load %s (file not found or decode failed; resdir='%s', base='%s'). Using driftwood fallback.",
					path, Sexy::GetResourceFolder().c_str(), aBase ? aBase : "");
				return {};
			}
			if (anImage->mWidth != w || anImage->mHeight != h)
			{
				SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
					"Could not load %s (unexpected size %dx%d, expected %dx%d). Using driftwood fallback.",
					path, anImage->mWidth, anImage->mHeight, w, h);
				return {};
			}
			return anImage;
		};
		theArt.log = aLoad("mod_assets/images/driftwood.png", 80, 60);
		theArt.splinters = aLoad("mod_assets/images/driftwood_splinters.png", 64, 64);
		ReanimatorEnsureDefinitionLoaded(REANIM_HAMMER, true);
	}
	Graphics aDraw(*g);
	for (const auto& aVisual : theVisuals)
	{
		const int x = FloatRoundToInt(aVisual.x);
		const int y = FloatRoundToInt(aVisual.y);
		if (aVisual.kind == 0)
		{
			const bool aFlash = aVisual.value == 255;
			const int aGlow = 22 + static_cast<int>(13 * std::sin(aVisual.value * 0.0314159f));
			if (theArt.log)
			{
				aDraw.SetColorizeImages(true);
				aDraw.SetColor(Color(255, 230, 153, aGlow));
				aDraw.SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
				for (const auto& aOffset : {Point(-2, 0), Point(2, 0), Point(0, -2), Point(0, 2)})
					aDraw.DrawImageRotatedF(theArt.log.get(), aVisual.x + aOffset.mX, aVisual.y + aOffset.mY, aVisual.angle);
				aDraw.SetDrawMode(Graphics::DRAWMODE_NORMAL);
				aDraw.SetColorizeImages(false);
				aDraw.DrawImageRotatedF(theArt.log.get(), aVisual.x, aVisual.y, aVisual.angle);
				if (aFlash)
				{
					aDraw.SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
					aDraw.DrawImageRotatedF(theArt.log.get(), aVisual.x, aVisual.y, aVisual.angle);
					aDraw.SetDrawMode(Graphics::DRAWMODE_NORMAL);
				}
			}
			else
			{
				aDraw.SetColor(aFlash ? Color(234, 214, 176) : Color(76, 43, 24));
				aDraw.FillRect(x + 4, y + 18, 72, 36);
				aDraw.SetColor(Color(122, 76, 44));
				aDraw.DrawRect(x + 4, y + 18, 71, 35);
				aDraw.DrawLine(x + 9, y + 37, x + 68, y + 27);
			}
			aDraw.SetColor(Color(34, 143, 182, 93));
			aDraw.FillRect(x + 4, y + 53, 72, 7);
			if (IMAGE_WHITEWATER)
			{
				aDraw.SetColorizeImages(true);
				aDraw.SetColor(Color(232, 251, 255, 116));
				aDraw.DrawImage(IMAGE_WHITEWATER, x + 3, y + 52, 74, 9);
				aDraw.SetColorizeImages(false);
			}
			if (!aFlash && ((theMouse && DriftwoodBounds(x, y).Contains(theMouse->mX, theMouse->mY)) || aVisual.value < 28))
			{
				Reanimation aHammer;
				aHammer.ReanimationInitializeType(x + 18.0f, y - 23.0f, REANIM_HAMMER);
				aHammer.Draw(&aDraw);
			}
		}
		else if (aVisual.kind == 1)
		{
			if (theArt.splinters)
			{
				const int aSplinter = aVisual.value & 3;
				const Rect aCel((aSplinter % 2) * 32, (aSplinter / 2) * 32, 32, 32);
				aDraw.DrawImageRotatedF(theArt.splinters.get(), aVisual.x - 16, aVisual.y - 16, aVisual.angle, &aCel);
			}
			else
			{
				aDraw.SetColor(Color(93, 52, 30));
				aDraw.FillRect(x - 4, y - 2, 8, 4);
			}
		}
		else if (IMAGE_WHITEWATER)
		{
			const int aWidth = 22 - aVisual.value;
			aDraw.SetColorizeImages(true);
			aDraw.SetColor(Color(240, 253, 255, aVisual.value * 10));
			aDraw.DrawImage(IMAGE_WHITEWATER, x - aWidth / 2, y - 2, aWidth, 5);
			aDraw.SetColorizeImages(false);
		}
	}
}

void LawnEnvironment::DrawSnowGround(Graphics* g, bool night, bool pool, const Snow& snow,
	bool fullPool, bool fullLightmap, bool heavySnow)
{
	const int rows = pool ? 6 : 5;
	const int height = pool ? 85 : 100;
	if (gLawnApp && !fullPool)
	{
		Weather::SurfaceGrid grid{pool, fullPool, false, snow.frozenPool};
		grid.night = night;
		grid.fullLightmap = fullLightmap;
		Weather::Surface(*gLawnApp, g, heavySnow ? Weather::Kind::HeavySnow : Weather::Kind::LightSnow,
			snow.phase, snow.fade, grid);
	}
	for (const auto& cell : snow.warmCells)
	{
		for (int y = std::max(0, cell.mY - 1); y <= std::min(rows - 1, cell.mY + 1); ++y)
			for (int x = std::max(0, cell.mX - 1); x <= std::min(MAX_GRID_SIZE_X - 1, cell.mX + 1); ++x)
			{
				const int px = LAWN_XMIN + x * LAWN_TILE_WIDTH, py = LAWN_YMIN + y * height;
				const int alpha = 36 + static_cast<int>(10 * std::sin(snow.phase * 0.04f));
				for (int inset = 0; inset < 3; ++inset)
				{
					g->SetColor(Color(255, 160, 50, alpha / 3));
					g->FillRect(px + inset * 4, py + inset * 4, LAWN_TILE_WIDTH - inset * 8, height - inset * 8);
				}
			}
	}
	for (int x = 0; x < MAX_GRID_SIZE_X; ++x)
		if (snow.columns & (1 << x))
		{
			const int px = LAWN_XMIN + x * LAWN_TILE_WIDTH;
			g->SetColor(Color(240, 249, 255, snow.slideTicks * 3));
			g->FillRect(px + 24, LAWN_YMIN, 32, rows * height);
			for (int y = 0; y < rows; ++y)
				for (int i = 0; i < 6; ++i)
				{
					const int drift = (30 - snow.slideTicks) * (1 + i % 3);
					g->FillRect(px + 20 + i * 7, LAWN_YMIN + y * height + (i * 11 + drift) % height, 3, 3);
				}
		}
}

void LawnEnvironment::DrawSnowfall(Graphics* g, const Snow& snow)
{
	WeatherVfx::DrawSnowfall(g, snow);
}

LawnEnvironment::Snow Board::SnowVisual()
{
	if (Weather::Enabled(*this))
	{
		auto& state = Weather::Get(*this);
		return {HasFrozenPool(), static_cast<int>(mMainCounter % 36000), state.depth, 0, 0, {}};
	}
	return {HasFrozenPool(), mSnowAge % 36000, mSnowFadeTicks,
		mSnowSlideTicks, mSnowSlideTicks ? mSnowSlideColumns : 0,
		SnowWarmCells(), mApp && mApp->mClientSettings.mReduceHighWaveEffects};
}

bool Board::HasSnowSkating() const
{
	return (mStageModifiers & STAGE_MOD_SNOW_SKATING) || Weather::Snow(Weather::Current(*this));
}

bool Board::HasFrozenPool() const
{
	return HasSnowSkating() && (mBackground == BACKGROUND_3_POOL || mBackground == BACKGROUND_4_FOG);
}

bool Board::IsSnowPlantFrozen(Plant* thePlant)
{
	if (!thePlant || IsFireElementPlant(thePlant->mSeedType) || (!HasSnowSkating() && !HasAcidRainMutator()) || IsRelayScorePrep())
		return false;
	const auto anEntry = mPlantElements.find(static_cast<PlantID>(mPlants.DataArrayGetID(thePlant)));
	return anEntry != mPlantElements.end() && anEntry->second.slot.IsActive(ElementType::Ice);
}

bool Board::IsPlantBurning(Plant* plant)
{
	if (mPlantElements.empty())
		return false;
	const auto it = mPlantElements.find(static_cast<PlantID>(mPlants.DataArrayGetID(plant)));
	return it != mPlantElements.end() && it->second.slot.IsActive(ElementType::Fire);
}

void Board::ResolvePlantFireHit(Plant* plant, int damage, int fireGaugeBp, bool forceIgniteBypassCooldown)
{
	if (!plant || plant->mDead || plant->mPlantHealth <= 0 || plant->mSquished ||
		plant->IsSquashInvulnerable() || IsGoldenFlowerPot(plant))
		return;
	const auto id = static_cast<PlantID>(mPlants.DataArrayGetID(plant));
	if (PlantElements::FireHit(mPlantElements, id, *plant, damage, fireGaugeBp, forceIgniteBypassCooldown))
		mApp->AddPvzpParticle(plant->mX + 40, plant->mY + 40, plant->mRenderOrder + 1, PARTICLE_ICE_TRAP_RELEASE);
}

void Board::AdvancePlantElements()
{
	const bool aSnowActive = Weather::Enabled(*this)
		? Weather::IsSnowActive(*this)
		: (HasSnowSkating() && !IsRelayScorePrep());
	const int aIceDecayDelay = ActiveGameConfig::WeatherNonSnowIceDecayDelayTicks();
	const int aIceDecayRate = ActiveGameConfig::WeatherNonSnowIceDecayBpPerTick();
	const int aIceThawSteps = Weather::IsSnowBloverThawActive(*this)
		? ActiveGameConfig::WeatherBloverThawSpeedMultiplier()
		: 1;
	// Damage callbacks can remove this plant or a supported plant from the map.
	std::vector<std::pair<PlantID, int>> hits;
	for (auto& [id, state] : mPlantElements)
	{
		if (auto* plant = mPlants.DataArrayTryToGet(static_cast<unsigned>(id));
			plant && !plant->mDead && IsFireElementPlant(plant->mSeedType))
			state.ClearSnowIce();
		// Active snow intervals exceed the ordinary 200-tick decay delay; pin decay delay only while snow is falling.
		if (aSnowActive && state.slot.type == ElementType::Ice && state.slot.state == ElementState::Idle)
			state.slot.decayTicks = aIceDecayDelay;
		if (const int damage = state.Advance(aIceDecayRate, aIceThawSteps); damage > 0)
			hits.emplace_back(id, damage);
	}
	std::erase_if(mPlantElements, [this](const auto& entry) {
		auto* plant = mPlants.DataArrayTryToGet(static_cast<unsigned>(entry.first));
		return !plant || plant->mDead || entry.second.Empty();
	});
	for (auto [id, damage] : hits)
	{
		auto* plant = mPlants.DataArrayTryToGet(static_cast<unsigned>(id));
		if (!plant || plant->mDead || plant->mPlantHealth <= 0)
			continue;
		LawnApp::PlantOwnerScope owner(*mApp, SnowPlantOwner(plant));
		LawnApp::CoopOperatorScope coop(*mApp, plant->mCoopOperator);
		PlantElements::ApplyBurn(*plant, damage);
	}
}

Point Board::PlantHealthBarPosition(Plant* thePlant)
{
	const Rect bounds = thePlant->GetPlantRect();
	int y = bounds.mY + 2;
	if (thePlant->mSeedType == SEED_PUMPKINSHELL)
		y = bounds.mY + bounds.mHeight - 16;
	else if (thePlant->mSeedType == SEED_LILYPAD || thePlant->mSeedType == SEED_FLOWERPOT)
		y = bounds.mY + bounds.mHeight - 8;
	return Point(bounds.mX + bounds.mWidth / 2, y + FloatRoundToInt(SnowSlideOffset(thePlant)));
}

std::vector<Sexy::Point> Board::SnowWarmCells()
{
	std::vector<Sexy::Point> aCells;
	for (auto* aPlant : mPlants)
		if (aPlant->mSeedType == SEED_TORCHWOOD && aPlant->IsInPlay() && !aPlant->NotOnGround())
			aCells.emplace_back(aPlant->mPlantCol, aPlant->mRow);
	return aCells;
}

float Board::SnowSlideOffset(Plant* thePlant)
{
	if (!mSnowSlideTicks || IsRelayScorePrep())
		return 0.0f;
	const auto anEntry = mSnowSlidingPlants.find(static_cast<PlantID>(mPlants.DataArrayGetID(thePlant)));
	const float aRemaining = mSnowSlideTicks / 30.0f;
	return anEntry == mSnowSlidingPlants.end() ? 0.0f : anEntry->second * aRemaining * aRemaining;
}

// The wire carries combat values and no process-local object handles.
#define SNOW_PLANT_FIELDS(F) \
	F(mPlantHealth) F(mPlantMaxHealth) F(mArmorHealth) F(mArmorMaxHealth) \
	F(mStateCountdown) F(mLaunchCounter) F(mLaunchRate) F(mDoSpecialCountdown) F(mShootingCounter) \
	F(mDisappearCountdown) F(mWakeUpCounter) F(mIsAsleep) F(mImitaterTargetStarLevel) \
	F(mIsImitaterBoosted) F(mState) F(mSlotMachinePercent) F(mBaseBodyHealth) F(mAttackCount) \
	F(mSunCritChargePercent) F(mSunCritMisses) F(mCriticalRhythmStacks) F(mCriticalRhythmTicks) \
	F(mRepeaterKillCount) F(mBurstShotsRemaining) F(mBurstSubCountdown) F(mBurstSubInterval) \
	F(mWallnutThornsDamage) F(mWallnutThornsCooldown) F(caffeineTimer) F(mCaffeineDamagePercent) \
	F(mGarlicOutOfCombatTimer) F(mGarlicRegenTickTimer) F(mCobChargeTicks) F(mSpikeRockDurability) \
	F(mSunProductionRoundCounter) F(mImitaterMorphDuration) F(mPlantedSunCost) F(mImitaterPaidSun) F(mSkipStarArmor) \
	F(mShotCounter) F(mStandUpSnipeCooldown) F(mNextShotSniper) F(mStarVolleyPending) \
	F(mAttackBurstCounter) F(mFrostRailMissCount) F(mWallnutArmorRegenTimer) F(igniteCounter) \
	F(mSeaShotCounter) F(mSeaShotPending) F(frontAssistCounter) F(starShotCounter)

#define SNOW_REED_FIELDS(F) F(mReedShotCounter) F(mReedElapsed) F(mReedDuration)
#define SNOW_BONK_FIELDS(F) F(mBonkEnergy) F(mBonkSpeedTicks) F(mBonkAction) F(mBonkElapsed) F(mBonkDuration)

// Extension fields follow the original record, so the reader can still accept it.
#define SNOW_PLANT_PROGRESS_FIELDS(F) \
	F(mAnimCounter) F(mFrame) F(mAnimPing) F(mBlinkCountdown) F(mRecentlyEatenCountdown) \
	F(mHasDoneSecondSmash) F(mSpikeCrushImmunity) F(mSpikeHitCountdown) F(mSpikeRockSecondHitCountdown) \
	F(crushCharges) F(postBreakDRTimer) F(mTallnutDamageRemainder) F(mPlanternActiveTicks) \
	F(mSplitAttackBaseInterval) F(mSplitFrontCountdown) F(mSplitRearCountdown) \
	F(mSplitFrontSubInterval) F(mSplitRearSubInterval) F(mSplitFrontShots) F(mSplitRearShots) F(mSplitLateRearChecked) \
	F(throwCounter) F(mCabbageExtraDelay) F(mCabbageAttackInterval) F(mMelonThrowCounter) \
	F(mGraveBusterDuration) F(mLilyCarryTickAccum) F(mLilyHealTimer) F(mFlowerPotCarryTicks) F(mThreepeaterLaneMask) F(mIsMiniCherry)

namespace
{
struct SnowPlantRecord
{
	int seed = 0, imitater = -1, owner = 0, star = -1, chosen = -1;
#define SNOW_PLANT_FIELD(member) int member = 0;
	SNOW_PLANT_FIELDS(SNOW_PLANT_FIELD)
	SNOW_PLANT_PROGRESS_FIELDS(SNOW_PLANT_FIELD)
	SNOW_REED_FIELDS(SNOW_PLANT_FIELD)
	SNOW_BONK_FIELDS(SNOW_PLANT_FIELD)
#undef SNOW_PLANT_FIELD
	bool hasProgress = false;
	int splitProgressBits = 0, threepeaterRowOffset = 0;
	int animLoopType = 0, animLoopCount = 0, animLastTime = -10000;
	std::array<std::array<int, 5>, MAX_MAGNET_ITEMS> magnetItems{};
	int snapBurstCounter = 0, snapAttackElapsed = 0, snapAttackDuration = 0, snapAttackFlags = 0;
	int gauge = 0, freezeState = 0, freezeTicks = 0, decay = 0;
	int frameStart = 0, frameCount = 0, animTime = 0, animRate = 0;

	template<class Visitor> void Visit(Visitor&& visit)
	{
		visit(seed); visit(imitater); visit(owner); visit(star); visit(chosen);
#define SNOW_PLANT_FIELD(member) visit(member);
		SNOW_PLANT_FIELDS(SNOW_PLANT_FIELD)
#undef SNOW_PLANT_FIELD
		visit(gauge); visit(freezeState); visit(freezeTicks); visit(decay);
		visit(frameStart); visit(frameCount); visit(animTime); visit(animRate);
	}

	template<class Visitor> void VisitProgress(Visitor&& visit)
	{
#define SNOW_PLANT_FIELD(member) visit(member);
		SNOW_PLANT_PROGRESS_FIELDS(SNOW_PLANT_FIELD)
#undef SNOW_PLANT_FIELD
		visit(splitProgressBits);
		visit(threepeaterRowOffset);
		visit(animLoopType); visit(animLoopCount); visit(animLastTime);
		if (seed == SEED_LIGHTNING_REED)
		{
#define SNOW_REED_VISIT(member) visit(member);
			SNOW_REED_FIELDS(SNOW_REED_VISIT)
#undef SNOW_REED_VISIT
		}
		if (seed == SEED_BONKCHOY)
		{
#define SNOW_BONK_VISIT(member) visit(member);
			SNOW_BONK_FIELDS(SNOW_BONK_VISIT)
#undef SNOW_BONK_VISIT
		}
		if (seed == SEED_SNAPDRAGON)
		{
			visit(snapBurstCounter);
			visit(snapAttackElapsed);
			visit(snapAttackDuration);
			visit(snapAttackFlags);
		}
		if (seed == SEED_MAGNETSHROOM || seed == SEED_GOLD_MAGNET)
			for (auto& item : magnetItems)
				for (auto& value : item)
					visit(value);
	}
};
}

int Board::SnowPlantOwner(Plant* plant)
{
	if (!HasSnowSkating() || mSnowPlantOwners.empty())
		return 0;
	const auto it = mSnowPlantOwners.find(static_cast<PlantID>(mPlants.DataArrayGetID(plant)));
	return it == mSnowPlantOwners.end() ? LocalPlantOwnerId() : it->second;
}

bool Board::IsGridCellSlideAnchored(int column, int row)
{
	for (const auto* plant : mPlants)
	{
		if (plant->mDead || !plant->mIsOnBoard || plant->mRow != row)
			continue;
		const SeedType seed = plant->mSeedType == SEED_IMITATER ? plant->mImitaterType : plant->mSeedType;
		// Keep the mist on its original tile while its pulses are active.
		if ((SolarSageSideTable::Locked(seed, plant->mState) && plant->mPlantCol == column) ||
			(seed == SEED_ICEBERG_LETTUCE && plant->mPlantCol == column &&
				(plant->mState == STATE_ICEBERG_WINDUP || plant->mState == STATE_ICEBERG_RELEASE)) ||
			(seed == SEED_PUMPKINSHELL && plant->mPlantCol == column) ||
			(seed == SEED_COBCANNON && plant->OccupiesColumn(column)))
			return true;
	}
	return false;
}

bool Board::IsSnowSlideCellOccupied(int column, int row)
{
	PlantsOnLawn tile{};
	GetPlantsOnLawn(column, row, &tile);
	return tile.mNormalPlant || tile.mUnderPlant || tile.mPumpkinPlant || tile.mFlyingPlant;
}

std::string Board::TakeSnowPlantStack(int column, int row)
{
	if (IsGridCellSlideAnchored(column, row))
		return "-";
	PlantsOnLawn tile{};
	GetPlantsOnLawn(column, row, &tile);
	std::string payload;
	for (auto* plant : {tile.mUnderPlant, tile.mNormalPlant, tile.mPumpkinPlant, tile.mFlyingPlant})
	{
		if (!plant || plant->mPlantCol != column || !plant->IsInPlay() || plant->NotOnGround())
			continue;
		SnowPlantRecord record;
		record.seed = plant->mSeedType;
		record.imitater = plant->mImitaterType;
		record.owner = SnowPlantOwner(plant);
		if (record.owner <= 0)
			record.owner = LocalPlantOwnerId();
		record.star = ActivePlantStarLevel(plant->mSeedType, plant->mStarLevelOverride);
		record.chosen = plant->ChosenBonus();
#define SNOW_PLANT_FIELD(member) record.member = plant->member;
		SNOW_PLANT_FIELDS(SNOW_PLANT_FIELD)
		SNOW_REED_FIELDS(SNOW_PLANT_FIELD)
		SNOW_BONK_FIELDS(SNOW_PLANT_FIELD)
		SNOW_PLANT_PROGRESS_FIELDS(SNOW_PLANT_FIELD)
#undef SNOW_PLANT_FIELD
		record.splitProgressBits = std::bit_cast<int32_t>(plant->mSplitAttackProgress);
		record.threepeaterRowOffset = plant->mSeedType == SEED_THREEPEATER ?
			std::clamp(plant->mThreepeaterBurstRow - row, -5, 5) : 0;
		if (record.seed == SEED_MAGNETSHROOM || record.seed == SEED_GOLD_MAGNET)
			for (int i = 0; i < MAX_MAGNET_ITEMS; ++i)
			{
				const auto& item = plant->mMagnetItems[i];
				if (item.mItemType != MAGNET_ITEM_NONE)
					record.magnetItems[i] = {item.mItemType, FloatRoundToInt(item.mPosX - plant->mX),
						FloatRoundToInt(item.mPosY - plant->mY), FloatRoundToInt(item.mDestOffsetX), FloatRoundToInt(item.mDestOffsetY)};
			}
		if (record.seed == SEED_SNAPDRAGON)
		{
			if (const auto* st = SnapdragonSideTable::TryGet(this, static_cast<PlantID>(mPlants.DataArrayGetID(plant))))
			{
				record.snapBurstCounter = st->burstHitCounter;
				record.snapAttackElapsed = st->attackElapsed;
				record.snapAttackDuration = st->attackDuration;
				record.snapAttackFlags = (st->attackFired ? 1 : 0) | (st->attackIsBurst ? 2 : 0);
			}
		}
		if (!IsFireElementPlant(plant->mSeedType))
		{
			if (const auto it = mPlantElements.find(static_cast<PlantID>(mPlants.DataArrayGetID(plant))); it != mPlantElements.end())
			{
				const auto element = it->second.SnowState();
				record.gauge = element.gaugeBp;
				record.freezeState = static_cast<int>(element.state);
				record.freezeTicks = element.ticks;
				record.decay = element.decayTicks;
			}
		}
		if (auto* body = mApp->ReanimationTryToGet(plant->mBodyReanimID))
		{
			record.frameStart = body->mFrameStart;
			record.frameCount = body->mFrameCount;
			record.animTime = FloatRoundToInt(body->mAnimTime * 10000.0f);
			record.animRate = FloatRoundToInt(body->mAnimRate * 100.0f);
			record.animLoopType = body->mLoopType;
			record.animLoopCount = body->mLoopCount;
			record.animLastTime = FloatRoundToInt(body->mLastFrameTime * 10000.0f);
		}
		if (!payload.empty())
			payload += ';';
		bool first = true;
		const auto appendField = [&](int field) {
			if (!first)
				payload += ',';
			first = false;
			payload += std::to_string(field);
		};
		record.Visit(appendField);
		record.VisitProgress(appendField);
	}
	return payload.empty() ? "-" : payload;
}

void Board::ReceiveSnowPlantStack(int column, int source, const std::string& payload)
{
	if (payload == "-")
		return;
	std::vector<SnowPlantRecord> records;
	unsigned occupiedLayers = 0;
	for (const auto text : std::string_view(payload) | std::views::split(';'))
	{
		if (records.size() == 3)
			return;
		auto& r = records.emplace_back();
		auto fields = text | std::views::split(',');
		auto field = fields.begin();
		bool valid = true;
		const auto readField = [&](int& value) {
			if (!valid || field == fields.end())
			{
				valid = false;
				return;
			}
			const auto token = *field++;
			if (token.empty()) { valid = false; return; }
			const char* begin = std::ranges::data(token);
			const auto [end, error] = std::from_chars(begin, begin + std::ranges::size(token), value);
			valid = error == std::errc{} && end == begin + std::ranges::size(token);
		};
		r.Visit(readField);
		r.hasProgress = field != fields.end();
		if (r.hasProgress)
			r.VisitProgress(readField);
		const float splitProgress = std::bit_cast<float>(r.splitProgressBits);
		if (!valid || field != fields.end() || !IsPlantSeed(r.seed) ||
			(r.imitater != SEED_NONE && !IsPlantSeed(r.imitater)) || r.owner <= 0 || r.owner > source ||
			r.star < 0 || r.star > 3 || r.chosen < 0 || r.chosen > 1000 ||
			r.mImitaterTargetStarLevel < -1 || r.mImitaterTargetStarLevel > 3 ||
			r.mPlantHealth <= 0 || r.mPlantMaxHealth < r.mPlantHealth ||
			r.mReedShotCounter < 0 || r.mReedShotCounter > 1000 || r.mReedDuration < 0 || r.mReedDuration > 100 ||
			r.mReedElapsed < 0 || r.mReedElapsed > r.mReedDuration ||
			r.mBonkEnergy < 0 || r.mBonkEnergy > 10000 || r.mBonkSpeedTicks < 0 || r.mBonkSpeedTicks > 60000 ||
			r.mBonkAction < 0 || r.mBonkAction > Plant::FlurryEnd || r.mBonkElapsed < 0 ||
			r.mBonkDuration > 60000 || r.mBonkElapsed > r.mBonkDuration ||
			r.snapBurstCounter < 0 || r.snapBurstCounter > 100 ||
			r.snapAttackDuration < 0 || r.snapAttackDuration > 600 ||
			r.snapAttackElapsed < 0 || r.snapAttackElapsed > r.snapAttackDuration ||
			(r.snapAttackFlags & ~3) != 0 ||
			r.mArmorHealth < 0 || r.mArmorMaxHealth < r.mArmorHealth ||
			r.mState < STATE_NOTREADY || r.mState > STATE_LILYPAD_INVULNERABLE ||
			r.freezeState < 0 || r.freezeState > static_cast<int>(ElementState::Fatigue) ||
			r.freezeTicks < 0 || r.freezeTicks > ZombieElementComponent::FatigueDuration ||
			r.gauge < 0 || r.gauge > ZombieElementComponent::FullGauge ||
			r.decay < 0 || r.decay > ZombieElementComponent::DecayDelay ||
			!std::isfinite(splitProgress) || splitProgress < 0.0f || splitProgress > 1.0f ||
			r.threepeaterRowOffset < -5 || r.threepeaterRowOffset > 5 || r.mThreepeaterLaneMask < 0 || r.mThreepeaterLaneMask > 7 ||
			r.animLoopType < REANIM_LOOP || r.animLoopType > REANIM_PLAY_ONCE_FULL_LAST_FRAME_AND_HOLD ||
			r.animLoopCount < 0 || r.animLastTime < -10000 || r.animLastTime > 10000)
			return;
		for (const auto& item : r.magnetItems)
			if (item[0] < MAGNET_ITEM_NONE || item[0] > MAGNET_ITEM_PICK_AXE ||
				std::ranges::any_of(item | std::views::drop(1), [](int value) { return value < -2000 || value > 2000; }))
				return;
		const auto effectiveSeed = static_cast<SeedType>(r.seed == SEED_IMITATER ? r.imitater : r.seed);
		if (effectiveSeed == SEED_NONE || effectiveSeed == SEED_COBCANNON || effectiveSeed == SEED_PUMPKINSHELL)
			return;
		const unsigned layer = Plant::IsFlying(effectiveSeed) ? 4u :
			(effectiveSeed == SEED_FLOWERPOT || effectiveSeed == SEED_LILYPAD) ? 2u : 1u;
		if (occupiedLayers & layer)
			return;
		occupiedLayers |= layer;
	}
	if (!mPlants.HasCapacity(static_cast<unsigned int>(records.size())) ||
		!mApp->CanAddReanimations(static_cast<unsigned int>(records.size()) * 4))
		return;
	const int rows = StageHas6Rows() ? 6 : 5;
	int row = 0;
	for (; row < rows; ++row)
	{
		if (IsGridCellSlideAnchored(column, row))
			continue;
		if (GetGraveStoneAt(column, row))
			return;
		if (!IsSnowSlideCellOccupied(column, row))
			break;
	}
	if (row == rows)
		return;
	for (const auto& r : records)
	{
		const auto seed = static_cast<SeedType>(r.seed);
		const auto imitater = static_cast<SeedType>(r.imitater);
		Plant::PreloadPlantResources(seed);
		if (imitater != SEED_NONE)
			Plant::PreloadPlantResources(imitater);
		LawnApp::PlantOwnerScope scope(*mApp, r.owner);
		auto* plant = NewPlant(column, row, seed, imitater, r.mIsImitaterBoosted,
			static_cast<int8_t>(r.star), static_cast<int8_t>(r.mImitaterTargetStarLevel), r.mSlotMachinePercent, r.chosen);
		if (!plant)
			continue;
		plant->SetSleeping(r.mIsAsleep != 0);
#define SNOW_PLANT_FIELD(member) plant->member = static_cast<decltype(plant->member)>(r.member);
		SNOW_PLANT_FIELDS(SNOW_PLANT_FIELD)
		SNOW_REED_FIELDS(SNOW_PLANT_FIELD)
		SNOW_BONK_FIELDS(SNOW_PLANT_FIELD)
		if (r.hasProgress)
		{
			SNOW_PLANT_PROGRESS_FIELDS(SNOW_PLANT_FIELD)
			plant->mSplitAttackProgress = std::bit_cast<float>(r.splitProgressBits);
			plant->mThreepeaterBurstRow = std::clamp(row + r.threepeaterRowOffset, 0, rows - 1);
			for (int i = 0; i < MAX_MAGNET_ITEMS; ++i)
			{
				const auto& item = r.magnetItems[i];
				if (item[0] != MAGNET_ITEM_NONE)
					plant->mMagnetItems[i] = {static_cast<float>(plant->mX + item[1]), static_cast<float>(plant->mY + item[2]),
						static_cast<float>(item[3]), static_cast<float>(item[4]), static_cast<MagnetItemType>(item[0])};
			}
			if (row == 0)
				plant->mThreepeaterLaneMask &= ~1;
			if (row == rows - 1)
				plant->mThreepeaterLaneMask &= ~4;
		}
#undef SNOW_PLANT_FIELD
		if (plant->mState == STATE_TANGLEKELP_GRABBING)
		{
			// Its grabbed targets stay on the outgoing lawn.
			plant->mState = STATE_READY;
			plant->mStateCountdown = 0;
		}
		const auto id = static_cast<PlantID>(mPlants.DataArrayGetID(plant));
		if (plant->mSeedType == SEED_SNAPDRAGON && r.hasProgress)
		{
			auto& st = SnapdragonSideTable::GetOrCreate(this, id);
			st.burstHitCounter = static_cast<uint8_t>(r.snapBurstCounter);
			st.attackElapsed = r.snapAttackElapsed;
			st.attackDuration = r.snapAttackDuration;
			st.attackFired = (r.snapAttackFlags & 1) != 0;
			st.attackIsBurst = (r.snapAttackFlags & 2) != 0;
		}
		if (!IsFireElementPlant(plant->mSeedType))
		{
			if (r.freezeState == static_cast<int>(ElementState::Fatigue))
				mPlantElements[id].iceFatigue = r.freezeTicks;
			else if (r.gauge > 0)
			{
				auto& element = mPlantElements[id].slot;
				element.type = r.gauge > 0 ? ElementType::Ice : ElementType::None;
				element.gaugeBp = r.gauge;
				element.state = static_cast<ElementState>(r.freezeState);
				element.ticks = r.freezeTicks;
				element.decayTicks = element.state == ElementState::Active ? 0 : r.decay;
				if (!element.IsValid())
					mPlantElements.erase(id);
			}
		}
		if (auto* body = mApp->ReanimationTryToGet(plant->mBodyReanimID);
			body && r.frameStart >= 0 && r.frameCount > 0 && r.frameStart < body->mFrameStart + body->mFrameCount + 1000 &&
			r.frameCount <= 1000 && r.animTime >= 0 && r.animTime <= 10000 && std::abs(static_cast<int64_t>(r.animRate)) <= 15000)
		{
			const auto* definition = body->mDefinition;
			if (definition && definition->mTracks.count > 0 && r.frameStart + r.frameCount <= definition->mTracks.tracks[0].mTransforms.count)
			{
				body->mFrameStart = r.frameStart;
				body->mFrameCount = r.frameCount;
				body->mAnimTime = r.animTime / 10000.0f;
				body->mAnimRate = r.animRate / 100.0f;
				if (r.hasProgress)
				{
					body->mLoopType = static_cast<ReanimLoopType>(r.animLoopType);
					body->mLoopCount = r.animLoopCount;
					body->mLastFrameTime = r.animLastTime / 10000.0f;
				}
			}
		}
		if (!mSnowSlideTicks)
			mSnowSlideTicks = 30;
		mSnowSlidingPlants[id] = GridToPixelY(column, std::max(0, row - 1)) - GridToPixelY(column, std::max(1, row));
		plant->UpdateReanim(false);
	}
	RefreshFlowerPotAt(column, row);
	RefreshPumpkinAuraAt(column, row);
	RefreshLilypadAurasAround(column, row);
	RefreshPlanternAuras();
}

#undef SNOW_REED_FIELDS
#undef SNOW_BONK_FIELDS
#undef SNOW_PLANT_PROGRESS_FIELDS
#undef SNOW_PLANT_FIELDS

void Board::SyncSnowPlantTransfers()
{
	if (!mApp->IsRelayRoomMatch())
		return;
	const auto& room = mApp->mRelay->GetRoom();
	const auto& stage = room.stage;
	const bool aRouted = stage.lightningSeq == mSnowSequence && stage.snowUpstream >= 0;
	if (mSnowUpstreamSeat > 0 && (aRouted ? stage.snowUpstream != mSnowUpstreamSeat :
		std::ranges::find(room.members, mSnowUpstreamSeat, &RelayClient::RoomMember::seat) == room.members.end()))
	{
		mSnowAwaitingColumns = 0;
		mSnowUpstreamSeat = 0;
	}
	if (aRouted ? !stage.snowDownstream : !mApp->mRelay->HasDownstreamSeat())
		mSnowOutgoing.clear();
	std::erase_if(mSnowOutgoing, [&](const auto& packet) {
		return packet.event < mSnowSequence ||
			std::ranges::find(room.snowSent, std::pair{packet.event, packet.column}) != room.snowSent.end();
	});
	if (mSnowAge % 20 == 0)
		for (const auto& packet : mSnowOutgoing)
			mApp->mRelay->SendRoomCommand(std::format("M {} SNOWSTACK {} {} {}", room.match,
				packet.event, packet.column, packet.payload));

	for (const auto& stack : room.snowStacks)
	{
		if (stack.event > mSnowSequence || (stack.event == mSnowSequence && !mSnowCycleEnded))
			continue;
		const bool firstDelivery = mSnowDelivered[stack.column] < stack.event;
		if (firstDelivery)
		{
			if (stack.event != mSnowSequence || stack.source != mSnowUpstreamSeat || !(mSnowAwaitingColumns & (1 << stack.column)))
				continue;
			ReceiveSnowPlantStack(stack.column, stack.source, stack.payload);
			mSnowDelivered[stack.column] = stack.event;
			mSnowAwaitingColumns &= ~(1 << stack.column);
		}
		if (firstDelivery || mSnowAge % 20 == 0)
			mApp->mRelay->SendRoomCommand(std::format("M {} ACKSNOW {} {} {}", room.match,
				stack.event, stack.source, stack.column));
	}
}

float Board::SnowSlideOffset(Zombie* theZombie)
{
	if (!mSnowSlideTicks || IsRelayScorePrep())
		return 0.0f;
	const auto slide = mSnowSlidingZombies.find(ZombieGetID(theZombie));
	const float remaining = mSnowSlideTicks / 30.0f;
	return slide == mSnowSlidingZombies.end() ? 0.0f : slide->second * remaining * remaining;
}

void Board::SlideSnowColumns(int theMask)
{
	mSnowSlideTicks = 30;
	mSnowSlideColumns = theMask;
	mSnowSlidingPlants.clear();
	mSnowSlidingZombies.clear();
	const int aRows = StageHas6Rows() ? 6 : 5;
	const auto canSlide = [&](Zombie* zombie, int row, int destination)
	{
		if (!zombie->IsOnBoard() || zombie->IsDeadOrDying() || zombie->mRow != row ||
			zombie->mZombieHeight != HEIGHT_ZOMBIE_NORMAL || zombie->IsFlying() || zombie->mBlowingAway ||
			zombie->mThrowMotion != ZombieThrowMotion::None || zombie->IsVaseDropTarget() ||
			zombie->mZombieType == ZOMBIE_BUNGEE || zombie->mZombieType == ZOMBIE_BOSS ||
			zombie->mZombieType == ZOMBIE_PUPPETEER || zombie->mZombieType == ZOMBIE_PUPPET ||
			(mApp->mRelay && mApp->mRelay->IsTransferring(ZombieGetID(zombie))))
			return false;

		// These actions still use the terrain, target or animation of the current lane.
		switch (zombie->mZombiePhase)
		{
		case PHASE_POLEVAULTER_IN_VAULT:
		case PHASE_RISING_FROM_GRAVE:
		case PHASE_BOBSLED_CRASHING:
		case PHASE_DIGGER_TUNNELING:
		case PHASE_DIGGER_RISING:
		case PHASE_DIGGER_TUNNELING_PAUSE_WITHOUT_AXE:
		case PHASE_DIGGER_RISE_WITHOUT_AXE:
		case PHASE_DANCER_RISING:
		case PHASE_DOLPHIN_TURNING:
		case PHASE_DOLPHIN_INTO_POOL:
		case PHASE_DOLPHIN_IN_JUMP:
		case PHASE_SNORKEL_INTO_POOL:
		case PHASE_IMP_GETTING_THROWN:
		case PHASE_IMP_LANDING:
		case PHASE_LADDER_PLACING:
			return false;
		default:
			break;
		}

		const int waterColumn = zombie->WaterwayColumn();
		const bool destinationPool = IsPoolSquare(waterColumn, destination);
		const auto type = zombie->mZombieType;
		if (destinationPool && !Zombie::ZombieTypeCanGoInPool(type))
			return false;
		if (IsZombieTypePoolOnly(type) && IsPoolSquare(waterColumn, row) != destinationPool)
			return false;
		const int groundColumn = PixelToGridXKeepOnBoard(zombie->mX + 75, zombie->mY);
		return mGridSquareType[groundColumn][destination] != GRIDSQUARE_HIGH_GROUND ||
			Zombie::ZombieTypeCanGoOnHighGround(type);
	};
	const auto slideZombie = [&](Zombie* zombie, int destination)
	{
		const float fromY = zombie->mPosY;
		zombie->StopEating();
		zombie->mRow = destination;
		zombie->mPosY = zombie->GetPosYBasedOnRow(destination);
		zombie->mY = static_cast<int>(zombie->mPosY);
		zombie->mRenderOrder += static_cast<int>(RenderLayer::RENDER_LAYER_ROW_OFFSET);
		zombie->RefreshWaterwayAfterDisplacement();
		mSnowSlidingZombies.emplace(ZombieGetID(zombie), fromY - zombie->mPosY);
	};
	for (auto* zombie : mZombies)
	{
		const int row = zombie->mRow;
		const int destination = row + 1;
		if (row < 0 || destination >= aRows || !RowCanHaveZombies(destination))
			continue;
		const bool isBobsled = zombie->mZombieType == ZOMBIE_BOBSLED;
		if ((isBobsled && zombie->mRelatedZombieID != ZOMBIEID_NULL) || !canSlide(zombie, row, destination))
			continue;
		const Rect bounds = zombie->GetZombieRect();
		const int x = bounds.mX + bounds.mWidth / 2;
		const int column = PixelToGridX(x, bounds.mY);
		if (column < 0 || x >= LAWN_XMIN + MAX_GRID_SIZE_X * LAWN_TILE_WIDTH || !(theMask & (1 << column)))
			continue;

		if (isBobsled)
		{
			// Check all attached riders before changing any row in the team.
			std::array<Zombie*, NUM_BOBSLED_FOLLOWERS> riders{};
			const auto leaderID = ZombieGetID(zombie);
			for (int i = 0; i < NUM_BOBSLED_FOLLOWERS; ++i)
			{
				auto* rider = ZombieTryToGet(zombie->mFollowerZombieID[i]);
				if (rider && rider->mRelatedZombieID == leaderID && !rider->IsDeadOrDying())
					riders[i] = rider;
			}
			if (std::ranges::any_of(riders, [&](Zombie* rider) { return rider && !canSlide(rider, row, destination); }))
				continue;
			for (auto* rider : riders)
				if (rider)
					slideZombie(rider, destination);
		}
		slideZombie(zombie, destination);
	}
	int outgoingColumns = 0;
	if (mApp->IsRelayRoomMatch())
	{
		const auto& room = mApp->mRelay->GetRoom();
		mSnowUpstreamSeat = room.stage.snowUpstream;
		if (mSnowUpstreamSeat < 0)
		{
			mSnowUpstreamSeat = 0;
			for (const auto& member : room.members)
				if (member.seat < room.self)
					mSnowUpstreamSeat = std::max(mSnowUpstreamSeat, member.seat);
		}
		mSnowAwaitingColumns = mSnowUpstreamSeat > 0 ? theMask : 0;
		// A late stack still searches for an empty cell. Reserve the top row
		// during the slide only, without dropping the pending delivery or ACK.
		mSnowReservationTicks = mSnowSlideTicks;
		if (room.stage.snowDownstream < 0 ? mApp->mRelay->HasDownstreamSeat() : room.stage.snowDownstream > 0)
			for (int column = 0; column < MAX_GRID_SIZE_X; ++column)
			{
				if (!(theMask & (1 << column)))
					continue;
				auto payload = TakeSnowPlantStack(column, aRows - 1);
				if (payload.size() > 900)
				{
					theMask &= ~(1 << column);
					payload = "-";
				}
				mApp->mRelay->SendRoomCommand(std::format("M {} SNOWSTACK {} {} {}", room.match, mSnowSequence, column, payload));
				mSnowOutgoing.push_back({mSnowSequence, column, std::move(payload)});
				outgoingColumns |= 1 << column;
			}
	}
	for (auto* z : mZombies)
	{
		if (z && !z->mDead && z->mZombieType == ZOMBIE_PUPPETEER)
			z->CancelPrototypePulls();
	}
	const bool aDestroyTop = ActiveGameConfig::Flag("stage_mutators.snow_skating.destroyHostTopPlants", false) &&
		(!mApp->IsRelayRoomMatch() || mApp->mRelay->GetRoom().self == 1);
	for (int row = aRows - 1; row >= 0; --row)
	{
		std::array<int, MAX_GRID_SIZE_X> destinations{};
		destinations.fill(-1);
		for (auto* aPlant : mPlants)
		{
			if (!aPlant->IsInPlay() || aPlant->NotOnGround() || aPlant->mRow != row ||
				!(theMask & (1 << aPlant->mPlantCol)))
				continue;
			const int column = aPlant->mPlantCol;
			if (IsGridCellSlideAnchored(column, row))
				continue;
			if (row + 1 == aRows && (outgoingColumns & (1 << column)))
			{
				// The remote board recreates local handles from the serialized stack.
				if (aPlant->mSeedType == SEED_TANGLEKELP && aPlant->mState == STATE_TANGLEKELP_GRABBING)
					for (const auto target : {aPlant->mTargetZombieID, aPlant->mKelpSecondTargetID})
						if (auto* zombie = ZombieTryToGet(target); zombie && zombie->mZombieHeight == HEIGHT_DRAGGED_UNDER)
						{
							zombie->mZombieHeight = HEIGHT_ZOMBIE_NORMAL;
							zombie->mAltitude = 0.0f;
						}
				aPlant->mDead = true;
				aPlant->RemoveEffects();
				continue;
			}
			int& next = destinations[column];
			if (next < 0)
			{
				for (next = row + 1; next < aRows; ++next)
					if (!IsGridCellSlideAnchored(column, next) &&
						(GetGraveStoneAt(column, next) || !IsSnowSlideCellOccupied(column, next)))
						break;
			}
			if (row + 1 == aRows || (row == 0 && aDestroyTop) ||
				(next < aRows && GetGraveStoneAt(column, next)))
			{
				aPlant->Die();
				continue;
			}
			if (next == aRows)
				continue;
			const int oldX = aPlant->mX;
			const int oldY = aPlant->mY;
			const int oldOrder = aPlant->mRenderOrder;
			aPlant->mRow = aPlant->mStartRow = next;
			aPlant->mX = GridToPixelX(column, next);
			aPlant->mY = GridToPixelY(column, next);
			aPlant->mRenderOrder = aPlant->CalcRenderOrder();
			if (auto* aSleep = mApp->ReanimationTryToGet(aPlant->mSleepingReanimID))
			{
				aSleep->mOverlayMatrix.m02 += aPlant->mX - oldX;
				aSleep->mOverlayMatrix.m12 += aPlant->mY - oldY;
				aSleep->mRenderOrder += aPlant->mRenderOrder - oldOrder;
			}
			if (aPlant->mSeedType == SEED_PLANTERN)
			{
				if (auto* aLight = mApp->ParticleTryToGet(aPlant->mParticleID))
					aLight->SystemMove(aPlant->mX + 40.0f, aPlant->mY + 40.0f);
			}
			if (aPlant->mSeedType == SEED_THREEPEATER)
			{
				aPlant->mThreepeaterLaneMask = 0;
				aPlant->mBurstShotsRemaining = 0;
				aPlant->mShootingCounter = 0;
			}
			mSnowSlidingPlants.emplace(static_cast<PlantID>(mPlants.DataArrayGetID(aPlant)), oldY - aPlant->mY);
			aPlant->UpdateReanim(false);
		}
	}
	for (int column = 0; column < MAX_GRID_SIZE_X; ++column)
		if (theMask & (1 << column))
			for (int row = 0; row < aRows; ++row)
			{
				RefreshFlowerPotAt(column, row);
				RefreshPumpkinAuraAt(column, row);
				RefreshLilypadAurasAround(column, row);
			}
	RefreshPlanternAuras();
}

void Board::UpdateSnowSkating()
{
	if (Weather::Enabled(*this))
	{
		if (mApp->mGameScene != SCENE_PLAYING || IsRelayScorePrep()) return;
		AdvancePlantElements();
		if (!Weather::IsSnowActive(*this)) return;
		auto& state = Weather::Get(*this);
		++state.age;
		state.depth = std::min(30, state.age / 10 + 1);
		const int interval = Weather::Current(*this) == Weather::Kind::LightSnow
			? ActiveGameConfig::Int("weather_system.snow.light_freeze_interval_ticks", 1200, 1, 360000)
			: ActiveGameConfig::Int("weather_system.snow.heavy_freeze_interval_ticks", 600, 1, 360000);
		const bool pulse = ++state.pulseTicks >= interval;
		if (pulse) state.pulseTicks = 0;
		if (pulse || state.age % 100 == 0) ApplySnowPulse(pulse, state.age % 100 == 0);
		return;
	}
	// The standalone skating challenge retains its original local cycle.

	++mSnowAge;
	mSnowFadeTicks = std::clamp(mSnowFadeTicks + (mSnowTicksLeft ? 1 : -1), 0, 30);
	mSnowSlideTicks = std::max(0, mSnowSlideTicks - 1);
	mSnowReservationTicks = std::max(0, mSnowReservationTicks - 1);
	{
		if (--mSnowCountdown == 0)
		{
			const int aDurationSec = ActiveGameConfig::Int("stage_mutators.snow_skating.durationSeconds", 5, 1, 60);
			const int aMinSec = ActiveGameConfig::Int("stage_mutators.snow_skating.intervals.normal.minSeconds", 70, 5, 600);
			const int aMaxSec = ActiveGameConfig::Int("stage_mutators.snow_skating.intervals.normal.maxSeconds", 75, aMinSec, 600);
			mSnowTicksLeft = aDurationSec * 100;
			mSnowCycleEnded = false;
			mSnowCountdown = std::max(mSnowTicksLeft + 2, RandRangeInt(aMinSec * 100, aMaxSec * 100));
		}
		if (!mSnowCycleEnded && mSnowTicksLeft == 0)
		{
			mSnowCycleEnded = true;
			const int aSlideCols = ActiveGameConfig::Int("stage_mutators.snow_skating.slideColumns", 3, 1, MAX_GRID_SIZE_X);
			int columns = 0;
			for (int count = 0; count < aSlideCols; ++count)
			{
				int column;
				do { column = 1 << Rand(MAX_GRID_SIZE_X); } while (columns & column);
				columns |= column;
			}
			SlideSnowColumns(columns);
		}
	}

	AdvancePlantElements();
	std::erase_if(mSnowPlantOwners, [this](const auto& entry) {
		return !mPlants.DataArrayTryToGet(static_cast<unsigned>(entry.first));
	});
	const bool aPulse = !mApp->IsRelayRoomMatch() && mSnowTicksLeft > 0 && (--mSnowTicksLeft % 100 == 0);
	const bool aDamagePulse = HasFrozenPool() && mSnowAge % 100 == 0;
	if (aPulse || aDamagePulse)
		ApplySnowPulse(aPulse, aDamagePulse);
}

void Board::ApplySnowPulse(bool aPulse, bool aDamagePulse)
{
	const auto aWarm = aPulse ? SnowWarmCells() : std::vector<Sexy::Point>{};
	if (aPulse)
	{
		const int aBuildup = Weather::Enabled(*this)
			? ActiveGameConfig::Int("weather_system.snow.freeze_buildup_percent", 15, 0, 100)
			: ActiveGameConfig::Int("stage_mutators.snow_skating.zombieIceBuildupPercent", 20, 0, 100);
		if (aBuildup > 0)
		{
			for (auto* aZombie : mZombies)
				if (aZombie->mElement.state == ElementState::Idle && !aZombie->mIsBlindBox &&
					aZombie->EffectedByDamage(127U))
					aZombie->AddElement(ElementType::Ice, aBuildup, SEED_NONE, -1, false, true);
		}
	}
	for (auto* aPlant : mPlants)
	{
		if (!aPlant->IsInPlay() || aPlant->NotOnGround() || aPlant->mPlantHealth <= 0)
			continue;
		const int x = aPlant->mPlantCol, y = aPlant->mRow;
		if (aDamagePulse && mGridSquareType[x][y] == GRIDSQUARE_ICE &&
			aPlant->mSeedType != SEED_FLOWERPOT && !GetFlowerPotAt(x, y))
		{
			const int aPercent = ActiveGameConfig::Int("weather_system.snow.unsupported_ice_damage_percent", 18, 0, 100);
			if (!aPercent) continue;
			const int aDamage = std::min(aPlant->mPlantHealth,
				std::max(1, static_cast<int>(int64_t{aPlant->mPlantMaxHealth} * aPercent / 100)));
			aPlant->RecordDamageTakenStat(aDamage);
			aPlant->mPlantHealth -= aDamage;
			if (aPlant->mPlantHealth == 0)
			{
				aPlant->Die();
				continue;
			}
		}
		if (!aPulse || IsFireElementPlant(aPlant->mSeedType) ||
			(IsIceElementPlant(aPlant->mSeedType) && (aPlant->mSeedType != SEED_ICEBERG_LETTUCE || Weather::Enabled(*this))) ||
			(aPlant->mSeedType != SEED_PUMPKINSHELL && LivePumpkinAt(x, y)) ||
			std::ranges::any_of(aWarm, [=](const auto& cell) {
				return std::abs(cell.mX - x) <= 1 && std::abs(cell.mY - y) <= 1;
			}))
			continue;
		auto& element = mPlantElements[static_cast<PlantID>(mPlants.DataArrayGetID(aPlant))];
		element.Add(ElementType::Ice, Weather::Enabled(*this) ? 100 * ActiveGameConfig::Int("weather_system.snow.freeze_buildup_percent", 15, 0, 100) : 2000);
	}
}

bool Board::HasFullPool() const
{
	if (mStageModifiers & STAGE_MOD_FULL_POOL)
		return true;
	if (mApp->mAugmentTestActive)
		return mApp->mAugmentTest.stage == AugmentTestStage::FullPool;
	if (!mApp->IsRelayRoomMatch())
		return false;
	const auto& aRoom = mApp->mRelay->GetRoom();
	return aRoom.hasStage && aRoom.stage.activeMutatorId == "full_pool";
}

int Board::StageLockedSlot(int theSlots) const
{
	return StageLockedSlot(theSlots, mBonusSlotIndex, IsCoopHost());
}

int Board::StageLockedSlot(int theSlots, int theBonusSlotIndex, bool theCoop) const
{
	if (HasConveyorBeltSeedBank())
		return -1;
	if (HasWaterwayLockedLilyPad())
		return theSlots > 3 ? 3 : -1;
	if (!mApp->UsesRelayCombatRules())
		return -1;
	const int aBaseSlots = theBonusSlotIndex >= 0 && theBonusSlotIndex == theSlots - 1 ? theBonusSlotIndex : theSlots;
	if (theCoop)
		return RelayCoop::LastP1Slot(aBaseSlots);
	return ((HasFullPool() && !HasFrozenPool()) ||
		(IsRelayZombossStage() && ActiveGameConfig::Flag("boss_zomboss.lockFlowerPotSlot4", false)))
		? 3 : aBaseSlots - 1;
}

bool Board::HasLightningNight() const
{
	if (IsBossTestStage())
		return mTestBoss.active && mTestBoss.hijackRemainingMs > 0 &&
			mTestBoss.hijackMutator == "lightning_night" && mBackground != BACKGROUND_4_FOG;
	if (mApp->mAugmentTestActive)
		return mApp->mAugmentTest.stage == AugmentTestStage::LightningNight && mBackground != BACKGROUND_4_FOG;
	if (!mApp->IsRelayRoomMatch())
		return false;
	const auto& aRoom = mApp->mRelay->GetRoom();
	if (!aRoom.hasStage)
		return false;
	return aRoom.stage.lightning ||
		(aRoom.stage.boss.active && aRoom.stage.boss.hijackRemainingMs > 0 &&
			aRoom.stage.boss.hijackMutator == "lightning_night" && mBackground != BACKGROUND_4_FOG);
}

bool Board::IsStageLockedSeed(SeedType theSeed) const
{
	if (HasConveyorBeltSeedBank())
		return false;
	if (HasWaterwayLockedLilyPad() && theSeed == SEED_LILYPAD)
		return true;
	if (!mApp->UsesRelayCombatRules())
		return false;
	return (HasFullPool() && !HasFrozenPool() && theSeed == SEED_LILYPAD) ||
		(HasLightningNight() && theSeed == SEED_PLANTERN) ||
		(HasGiantTossArenaMutator() && IsGiantTossCounterSeed(theSeed)) ||
		(IsRelayZombossStage() && ActiveGameConfig::Flag("boss_zomboss.lockFlowerPotSlot4", false) && theSeed == SEED_FLOWERPOT);
}

void Board::TriggerLocalLightningFlash()
{
	if (IsRelayScorePrep() || !HasLightningNight() || mApp->mGameScene != SCENE_PLAYING)
		return;
	const int aDurationMs = mApp->IsRelayRoomMatch() ? mApp->mRelay->GetRoom().stage.lightningLocalFlashMs : 500;
	mLocalLightningFlashDuration = (aDurationMs + 9) / 10;
	mLocalLightningFlashTicks = mLocalLightningFlashDuration;
}

int Board::RelayLightningDarkAlpha() const
{
	if (IsRelayScorePrep() || !HasLightningNight() || mApp->mGameScene != SCENE_PLAYING)
		return -1;
	constexpr int kGlobalFadeTicks = 150;
	const int aGlobalDark = mRelayLightningFlashTicks > kGlobalFadeTicks ? 0 :
		LawnEnvironment::LightningDarkAlpha * (kGlobalFadeTicks - mRelayLightningFlashTicks) / kGlobalFadeTicks;
	const int aLocalDark = mLocalLightningFlashTicks > 0
		? LawnEnvironment::LightningDarkAlpha * (mLocalLightningFlashDuration - mLocalLightningFlashTicks) /
			mLocalLightningFlashDuration
		: LawnEnvironment::LightningDarkAlpha;
	return std::min(aGlobalDark, aLocalDark);
}

std::vector<LawnEnvironment::LightSource> Board::LightningLightCenters()
{
	std::vector<LawnEnvironment::LightSource> aLights;
	for (Plant* aPlant : mPlants)
	{
		if (!aPlant->mVisible || !aPlant->IsInPlay() || aPlant->NotOnGround())
			continue;
		int aRadiusPx = 0;
		switch (aPlant->mSeedType)
		{
		case SEED_PLANTERN:
			aRadiusPx = 4 * LAWN_TILE_WIDTH;
			break;
		case SEED_TORCHWOOD:
			aRadiusPx = 3 * LAWN_TILE_WIDTH;
			break;
		case SEED_TWINSUNFLOWER:
			aRadiusPx = 2 * LAWN_TILE_WIDTH;
			break;
		case SEED_SUNFLOWER:
		case SEED_PRIMAL_SUNFLOWER:
			aRadiusPx = LAWN_TILE_WIDTH * 3 / 2;
			break;
		case SEED_SUNSHROOM:
			aRadiusPx = aPlant->mState == PlantState::STATE_SUNSHROOM_BIG ? (LAWN_TILE_WIDTH * 3 / 2) : LAWN_TILE_WIDTH;
			break;
		default:
			continue;
		}
		aLights.push_back({
			GridToPixelX(aPlant->mPlantCol, aPlant->mRow) + LAWN_TILE_WIDTH / 2,
			GridToPixelY(aPlant->mPlantCol, aPlant->mRow) + 45,
			aRadiusPx
		});
	}
	return aLights;
}

void LawnEnvironment::DrawLightning(Graphics* g, int darkAlpha, std::span<const LightSource> lights)
{
	if (darkAlpha <= 0)
		return;
	Graphics aMask(*g);
	aMask.SetColor(Color(0, 0, 0, darkAlpha));
	if (lights.empty())
	{
		aMask.FillFullScreenRect(Rect(0, 0, BOARD_WIDTH, BOARD_HEIGHT));
		return;
	}

	// Sweep the edges of concentric circles across the full visible viewport width.
	const int aMinX = aMask.mClipRect.mWidth > 0
		? std::min(0, static_cast<int>(std::floor(aMask.mClipRect.mX - aMask.mTransX)))
		: 0;
	const int aMaxX = aMask.mClipRect.mWidth > 0
		? std::max(BOARD_WIDTH, static_cast<int>(std::ceil(aMask.mClipRect.mX + aMask.mClipRect.mWidth - aMask.mTransX)))
		: BOARD_WIDTH;
	constexpr int aBandCount = 8;
	constexpr int aStripHeight = 3;
	struct Edge { int x; int band; int delta; };
	std::vector<Edge> anEdges;
	anEdges.reserve(lights.size() * aBandCount * 2);
	for (int y = 0; y < BOARD_HEIGHT; y += aStripHeight)
	{
		anEdges.clear();
		for (const auto& aLight : lights)
		{
			const int dy = y + aStripHeight / 2 - aLight.y;
			for (int band = 0; band < aBandCount; ++band)
			{
				const int radius = aLight.radiusPx + band * 4;
				if (std::abs(dy) >= radius)
					continue;
				const int dx = static_cast<int>(std::sqrt(static_cast<double>(radius * radius - dy * dy)));
				const int left = std::clamp(aLight.x - dx, aMinX, aMaxX);
				const int right = std::clamp(aLight.x + dx, aMinX, aMaxX);
				if (left < right)
				{
					anEdges.push_back({left, band, 1});
					anEdges.push_back({right, band, -1});
				}
			}
		}
		std::ranges::sort(anEdges, {}, &Edge::x);
		std::array<int, aBandCount + 1> aCoverage{};
		aCoverage.back() = 1;
		int aLeft = aMinX;
		int band = aBandCount;
		const auto aDrawStrip = [&](int right)
		{
			if (band > 0 && aLeft < right)
			{
				aMask.SetColor(Color(0, 0, 0, darkAlpha * band / aBandCount));
				aMask.FillRect(aLeft, y, right - aLeft, std::min(aStripHeight, BOARD_HEIGHT - y));
			}
			aLeft = right;
		};
		for (const auto& anEdge : anEdges)
		{
			aCoverage[anEdge.band] += anEdge.delta;
			const int nextBand = static_cast<int>(std::ranges::find_if(aCoverage,
				[](int count) { return count > 0; }) - aCoverage.begin());
			if (nextBand != band)
			{
				aDrawStrip(anEdge.x);
				band = nextBand;
			}
		}
		aDrawStrip(aMaxX);
	}
}

void Board::DrawUITop(Graphics* g)
{
	if (mApp->IsRelayRoomMatch() && mApp->mRelay->GetRoom().finish != RelayClient::FinishKind::None)
		return;
	const bool aShowingLocalLawn = !mApp->mRelay || (!mApp->mRelay->SpectatorSnapshot() && !mApp->mRelay->HasSyncV2SpectatorView());
	const bool aDrawLocalEffects = aShowingLocalLawn && mApp->mGameScene == SCENE_PLAYING && RelayLightningDarkAlpha() < 0;
	if (aDrawLocalEffects && !mCharmArrivalPulses.empty())
		DrawCharmArrivalPulses(g);
	if (aDrawLocalEffects && !StageHasFog() && !mLightningArcs.empty())
		DrawLightningArcs(g);
	if (aDrawLocalEffects && !mReactionVfxs.empty())
		DrawReactionVfxs(g);
	if (aDrawLocalEffects && !mPlantingStars.empty())
		DrawPlantingStars(g);
	if (mApp->mRelay)
	{
		const auto& aRelay = *mApp->mRelay;
		const bool aRoomMatch = mApp->IsRelayRoomMatch();
		const char aPhase = aRoomMatch ? aRelay.GetRoom().phase : 'P';
		if (aRoomMatch && (aPhase == 'P' || aPhase == 'F'))
			DrawRelayProgress(g, false, true);
		std::string aStatus;
		std::string aDetail;
		if (aRoomMatch && mApp->IsLeavingRelayRoom())
		{
			aStatus = mApp->GetString("RELAY_MATCH_ENDING", "Leaving the room...");
		}
		else if (aPhase == 'L')
		{
			aStatus = aRelay.IsRoomConnected() ? mApp->GetString("RELAY_MATCH_LOADING", "Waiting for all lawns to load...")
				: mApp->GetString("RELAY_MATCH_PICK_RECONNECT", "Reconnecting to the room...");
		}
		else if (aPhase == 'F')
		{
			switch (aRelay.GetRoom().result)
			{
			case 'V':
				aStatus = mApp->GetString("RELAY_VICTORY", "Team victory");
				break;
			case 'D':
				aStatus = mApp->GetString("RELAY_DEFEAT", "Team defeat");
				break;
			case 'A':
				aStatus = mApp->GetString("RELAY_MATCH_ABORT", "Match aborted");
				aDetail = mApp->GetString("RELAY_MATCH_ABORT_REASON", "A player did not reconnect in time.");
				break;
			}
			if (aDetail.empty())
				aDetail = mApp->GetString("RELAY_MATCH_RETURN_ROOM", "Returning to the room...");
		}
		else if (aRelay.IsInScorePrep())
			DrawRelaySupport(g);
		else if (aPhase == 'P')
		{
			DrawRelaySupport(g);
			const auto aTeammates = aRelay.Teammates();
			switch (aRelay.GetStatus())
			{
			case RelayClient::Status::Connecting:
				aStatus = aRoomMatch ? mApp->GetString("RELAY_MATCH_PICK_RECONNECT", "Reconnecting to the room...")
					: mApp->GetString("RELAY_RECONNECTING", "Connecting to server...");
				break;
			case RelayClient::Status::Rejected:
				aStatus = mApp->GetString("RELAY_SESSION_REJECTED", "The server declined this session.");
				break;
			case RelayClient::Status::WaitingForPlayer:
				aStatus = mApp->GetString("RELAY_WAITING", "Waiting for the other player...");
				break;
			case RelayClient::Status::Paused:
				if (aRoomMatch && RelayKickVoteUi::IsVisible(aRelay.GetRoom(), aRelay.GetKickVote()))
					break;
				if (aRoomMatch && std::any_of(aTeammates.begin(), aTeammates.end(),
					[](const RelayClient::Teammate& aTeammate) { return !aTeammate.online; }))
					aStatus = mApp->GetString("RELAY_MATCH_WAIT_RECONNECT", "Waiting for a teammate to reconnect...");
				else
					aStatus = mApp->GetString("RELAY_PAUSED", "Battle paused");
				break;
			case RelayClient::Status::Victory:
				aStatus = mApp->GetString("RELAY_VICTORY", "Team victory");
				break;
			case RelayClient::Status::Defeat:
				aStatus = mApp->GetString("RELAY_DEFEAT", "Team defeat");
				break;
			case RelayClient::Status::Playing:
				break;
			}
			if (!aStatus.empty() && !aRelay.SpectatorTarget() && !aRelay.HoldsManualPause())
				aDetail = mApp->GetString("RELAY_ESC_BACK", "Esc to leave");
		}
		if (!aStatus.empty())
		{
			const Color aTextColor(255, 235, 176);
			const int aTop = aRelay.SpectatorTarget() ?
				SpectatorResumeRect(*this).mY + (aRelay.HoldsManualPause() ? SpectatorResume.mHeight : 0) + 6 : 100;
			g->SetColor(Color(44, 31, 22, 235));
			g->FillRect(BOARD_WIDTH / 2 - 200, aTop, 400, aDetail.empty() ? 37 : 52);
			if (_Font* aStatusFont = RelaySlateUi::HudFont(15))
				PvzpDrawString(g, aStatus, BOARD_WIDTH / 2, aTop + 24, aStatusFont, aTextColor, DS_ALIGN_CENTER);
			if (!aDetail.empty())
				if (_Font* aDetailFont = RelaySlateUi::HudFont(12))
					PvzpDrawString(g, aDetail, BOARD_WIDTH / 2, aTop + 43, aDetailFont, aTextColor, DS_ALIGN_CENTER);
		}
	}

	if (aShowingLocalLawn && (StageHasFog() || IsWidescreenBushActive()))
	{
		DrawCoopSoloHud(g);
		DrawTopRightUI(g);
	}

	if (aShowingLocalLawn && mTimeStopCounter > 0)
	{
		g->SetColor(Color(200, 200, 200, 210));
		g->FillFullScreenRect(Rect(0, 0, BOARD_WIDTH, BOARD_HEIGHT));
	}

	if (mApp->mGameScene == GameScenes::SCENE_PLAYING || mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM)
	{
		if (!mApp->mRelay || !mApp->mRelay->SpectatorTarget())
		{
			if (IsCoopHost())
			{
				if (const auto progress = CoopHud().progress)
					CoopHudView::DrawProgress(*mApp, g, *progress);
			}
			else
			{
				DrawProgressMeter(g);
				DrawLevel(g);
			}
		}
		DrawNextWaveButton(g);
		if (IsRelayScoreMode())
			DrawScoreModeHud(g);
	}
	if (mStoreButton && mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND)
	{
		mStoreButton->Draw(g);
	}

	if ((mApp->mGameMode == GameMode::GAMEMODE_UPSELL || mApp->mGameMode == GameMode::GAMEMODE_INTRO) && mCutScene->mUpsellHideBoard)
	{
		g->SetColor(Color(0, 0, 0));
		g->FillFullScreenRect(Rect(0, 0, BOARD_WIDTH, BOARD_HEIGHT));
	}

	if (mApp->mGameMode == GameMode::GAMEMODE_UPSELL)
	{
		mCutScene->DrawUpsell(g);
	}
	if (mApp->mGameMode == GameMode::GAMEMODE_INTRO)
	{
		mCutScene->DrawIntro(g);
	}

	if (mApp->mGameScene == GameScenes::SCENE_LEVEL_INTRO ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN ||
		mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM ||
		IsScaryPotterDaveTalking())
	{
		Graphics aScreenSpace(*g);
		aScreenSpace.mTransX -= mX;
		aScreenSpace.mTransY -= mY;
		mApp->DrawCrazyDave(&aScreenSpace);
	}

	if (mAdvice->mMessageStyle != MessageStyle::MESSAGE_STYLE_SLOT_MACHINE)
	{
		mAdvice->Draw(g);
	}

	if (mTimeStopCounter == 0 && mCursorObject->BeginDraw(g))
	{
		mCursorObject->Draw(g);
		mCursorObject->EndDraw(g);
	}

	if (!mApp->mRelay || !mApp->mRelay->SpectatorTarget())
		mToolTip->Draw(g);
	DrawDebugText(g);
	DrawDebugObjectRects(g);
}

int Board::GetCameraDrawX() const
{
	return mApp->mGLInterface ? mApp->mGLInterface->GetPanoramicCameraX(mX) : mX;
}

void Board::Draw(Graphics* g)
{
	PVZ_PERF_SCOPE(aPerfBoardDraw, curFrame.boardDrawNs);
	PVZ_PERF_MARK_BOARD_DRAWN();
	PerfBenchP4::CaptureBoardSnapshot(*this);
	const bool relaySetupActive = mApp->IsRelayRoomMatch() && !mApp->IsLeavingRelayRoom() &&
		mApp->mRelay && mApp->mRelay->GetRoom().finish == RelayClient::FinishKind::None &&
		mApp->mGameScene == SCENE_LEVEL_INTRO;
	if ((mApp->mGameScene != SCENE_PLAYING && !relaySetupActive) ||
		(mApp->IsRelayRoomMatch() && (mApp->IsLeavingRelayRoom() ||
			mApp->mRelay->GetRoom().finish != RelayClient::FinishKind::None)))
		Chat::Close(*this);
	const int infoSeat = mApp->mRelay ? mApp->mRelay->SpectatorTarget() : 0;
	const char phase = ActiveRelayRoom() ? ActiveRelayRoom()->phase : 0;
	const bool kickVoteVisible = mApp->IsRelayRoomMatch() && !mApp->IsLeavingRelayRoom() &&
		mApp->mRelay && RelayKickVoteUi::IsVisible(mApp->mRelay->GetRoom(), mApp->mRelay->GetKickVote());
	const bool blockingOverlay = mRelayAugmentPage >= 0 || mTestEnemyHexVoteOpen ||
		Chat::Captured() || kickVoteVisible ||
		(ActiveRelayRoom() && ActiveRelayRoom()->finish != RelayClient::FinishKind::None);
	PlantStatusView::HandleBoardStateGuards(*this, infoSeat, phase, IsRelayScorePrep(),
		Chat::IsOpen(), mCursorObject->mCursorType == CURSOR_TYPE_NORMAL, blockingOverlay);
	mPendingHudHover.Clear();
	if (mApp->GetDialog(Dialogs::DIALOG_STORE) || mApp->GetDialog(Dialogs::DIALOG_ALMANAC))
	{
		LawnWeatherHud::ClearOwner(this);
		return;
	}

	struct BattleDrawFrameTimer
	{
		bool active;
		std::chrono::steady_clock::time_point start;
		~BattleDrawFrameTimer()
		{
			if (!active)
				return;
			const auto elapsedUs = std::chrono::duration_cast<std::chrono::microseconds>(
				std::chrono::steady_clock::now() - start).count();
			BattleLightingFrame::RecordFrameDrawTimeMs(static_cast<float>(elapsedUs) / 1000.0f);
		}
	} aLightingFrameTimer{
		mApp->mClientSettings.mLightingMode == ClientSettings::LightingMode::Full &&
			!mApp->mClientSettings.mReduceHighWaveEffects &&
			mApp->mGameScene == GameScenes::SCENE_PLAYING,
		std::chrono::steady_clock::now()
	};

	Graphics hudGraphics(*g);
	std::optional<GLInterface::ScopedScreenClip> hudClip;
	if (auto* display = mApp->mGLInterface.get(); display && display->HasPanoramicViewport() &&
		g->mDestImage == display->GetScreenImage())
	{
		hudClip.emplace(*display, nullptr);
		hudGraphics.mClipRect = display->GetLogicalViewport();
		g = &hudGraphics;
	}
	g->SetLinearBlend(true);

	if (mDrawCount && mCutScene->mPreloaded)
	{
		int64_t aTickCount = SDL_GetTicks();
		int64_t aIntervalDraws = mDrawCount - mIntervalDrawCountStart;
		int64_t aInterval = aTickCount - mIntervalDrawTime;
		if (aInterval > 10000)
		{
			float aIntervalFPS = (aIntervalDraws * 1000 + 500) / aInterval;
			if (mMinFPS > aIntervalFPS)
			{
				mMinFPS = aIntervalFPS;
			}
			mIntervalDrawCountStart = mDrawCount;
			mIntervalDrawTime = aTickCount;
		}
	}
	else
	{
		ResetFPSStats();
	}

	mDrawCount++;
	if (PerfBenchP4::DrawReplicaBenchOverlay(*mApp, g))
	{
		return;
	}
	if (mApp->mRelay && (mApp->mRelay->SpectatorSnapshot() || mApp->mRelay->HasSyncV2SpectatorView()))
	{
		Graphics aSpectator(*g);
		aSpectator.mAllowWideScreenEffects = false;
		if (mApp->mRelay->HasSyncV2SpectatorView())
			mApp->mRelay->DrawSyncV2Spectator(*mApp, &aSpectator, this);
		else if (const auto* snapshot = mApp->mRelay->SpectatorSnapshot())
			RelaySpectatorView::Draw(*this, &aSpectator, *snapshot);
		const auto bank = GiftBank(*this);
		if (bank.pitch && IMAGE_SEEDBANK)
		{
			Graphics strip(*g);
			if (auto* display = mApp->mGLInterface.get(); display && display->HasPanoramicViewport() &&
				strip.mDestImage == display->GetScreenImage())
				strip.mClipRect = display->GetLogicalViewport();
			// Reuse the complete native IMAGE_SEEDBANK left sun slot + card trough + right cap.
			using L = SpectatorGiftBankLayout;
			const int sunW = L::SunSlotWidth;
			const int cap = L::EndCapWidth;
			const int h = IMAGE_SEEDBANK->GetHeight();
			const int w = IMAGE_SEEDBANK->GetWidth();
			const uint8_t aGiftTrophyTier = SeedTrophyFrameStyle::ResolveLocalSeedFrameTrophyTier(mApp);
			Image* aGiftBankImage = SeedTrophyFrameStyle::GetTrophyImage(IMAGE_SEEDBANK, aGiftTrophyTier);
			strip.DrawImage(aGiftBankImage, bank.sun.mX, bank.sun.mY, Rect(0, 0, sunW, h));
			strip.DrawImage(aGiftBankImage, Rect(bank.cards.mX, bank.frame.mY, bank.cards.mWidth, h),
				Rect(sunW, 0, w - sunW - cap, h));
			strip.DrawImage(aGiftBankImage, bank.cards.mX + bank.cards.mWidth, bank.frame.mY,
				Rect(w - cap, 0, cap, h));
			if (aGiftTrophyTier > 0)
				SeedTrophyFrameStyle::DrawSeedBankTrophyOverlay(&strip, bank.frame.mX, bank.frame.mY, bank.frame.mWidth, h, aGiftTrophyTier, sunW);
			if (IsCoopHost())
			{
				strip.SetColor(BattleHud::PlayerIdentityColor(1));
				strip.FillRect(bank.frame.mX + 2, bank.frame.mY, std::max(0, bank.frame.mWidth - 4), 2);
				BattleHud::DrawPlayerBadge(&strip, bank.sun.mX + 3, bank.sun.mY + 3, 1, true);
			}
			const std::string sunLabel = std::to_string(std::max(SunBalance(0), 0));
			const Color sunColor = (mOutOfMoneyCounter > 0 && mOutOfMoneyCounter % 20 < 10)
				? Color(255, 0, 0) : Color(0, 0, 0);
			PvzpDrawString(&strip, sunLabel, bank.sunTextX, bank.sunTextY,
				FONT_CONTINUUMBOLD14, sunColor, DrawStringJustification::DS_ALIGN_CENTER);
			const auto giftRole = IsCoopHost() ? RelayCoop::Role::P1 : RelayCoop::Role::Solo;
			for (int i = 0; i < bank.count; ++i)
			{
				const int slotIdx = L::OwnedSlotAt(i, mSeedBank->mNumPackets, giftRole);
				if (slotIdx < 0 || slotIdx >= mSeedBank->mNumPackets) continue;
				auto& packet = mSeedBank->mSeedPackets[slotIdx];
				if (!packet.mVisible || packet.mPacketType == SEED_NONE) continue;
				const Rect box = bank.SlotRect(i);
				Graphics card(strip);
				card.ClipRect(box);
				card.Translate(box.mX - packet.mOffsetX, box.mY);
				if (bank.pitch < 50) card.SetScale(bank.pitch / 50.0f, 1, packet.mOffsetX, 0);
				packet.Draw(&card);
			}
		}
		DrawCoopSoloHud(g);
		DrawTopRightUI(g);
		DrawUITop(g);
	}
	else
	{
		auto* aDisplay = mApp->mGLInterface.get();
		const bool aPanoramic = aDisplay && aDisplay->HasPanoramicViewport() &&
			g->mDestImage == aDisplay->GetScreenImage();
		Graphics aWorld(*g);
		std::optional<GLInterface::ScopedScreenClip> aWorldClip;
		if (aPanoramic)
		{
			aWorldClip.emplace(*aDisplay, nullptr);
			aWorld.mClipRect = aDisplay->GetLogicalViewport();
			aWorld.Translate(GetCameraDrawX() - mX, 0);
		}
		Graphics* aScene = aPanoramic ? &aWorld : g;
		DrawGameObjects(aScene, g, aPanoramic);
		DrawCoopLawnCursors(aScene);
		if (RelayLightningDarkAlpha() < 0)
			DrawIceBlasts(aScene);
		DrawGoldSunRescueSparkles(this, mApp, aScene);
	}
	if ((mApp->IsRelayRoomMatch() && mApp->mRelay->GetRoom().finish != RelayClient::FinishKind::None) ||
		(mApp->mAugmentTestActive && mTestRoom.finish != RelayClient::FinishKind::None))
	{
		LawnWeatherHud::ClearOwner(this);
		DrawRelayFinish(g);
		return;
	}
	PVZ_PERF_SCOPE(aPerfHudOut, curFrame.hudOutLoopNs);
	if (mApp->mAugmentTestActive && mTestEnemyHexVoteOpen)
	{
		LawnWeatherHud::ClearOwner(this);
		const int mx = mWidgetManager ? mWidgetManager->mLastMouseX - mX : -9999;
		const int my = mWidgetManager ? mWidgetManager->mLastMouseY - mY : -9999;
		SeedChooserScreen::DrawEnemyHexVotePanel(g, *mApp, mTestRoom, BOARD_WIDTH, BOARD_HEIGHT, mx, my,
			mTestEnemyHexLocalVote, mTestEnemyHexConfirmUntil);
		return;
	}
	mCutScene->DrawMutatorReveal(g);
	if (!mApp->mAugmentTestButtonHidden && HasAugmentTestControls())
	{
		const Rect aButton = AugmentTestButtonRect(*mApp);
		const bool aHovered = aButton.Contains(mWidgetManager->mLastMouseX - mX, mWidgetManager->mLastMouseY - mY);
		DrawStoneButton(g, aButton.mX, aButton.mY, aButton.mWidth, aButton.mHeight, false, aHovered,
			mApp->GetString("HEX_TEST_TOUCH", "Test"));
	}
	if (mApp->mRelay)
	{
		DrawRelaySpectatorControls(g);
		Graphics cloudHud(*g);
		cloudHud.Translate(-mX, -mY);
		mApp->DrawCloudSaveOverlay(&cloudHud, false, mWidgetManager->mLastMouseX - mX, mWidgetManager->mLastMouseY - mY);
	}
	if (HasBattleAugmentButton())
		DrawRelayAugments(g, -1, mWidgetManager->mLastMouseX - mX, mWidgetManager->mLastMouseY - mY);
	if (mApp->mGameScene == SCENE_PLAYING && mApp->mRelay)
	{
		const Rect quickSunRect = mApp->mRelay->SpectatorTarget()
			? GiftBank(*this).sun
			: RelayQuickSunHud::BoardOwnTopSunRect(*this);
		Point quickMouse(mWidgetManager->mLastMouseX, mWidgetManager->mLastMouseY);
#ifndef __SWITCH__
		if (mWidgetManager->mMouseIn && mApp->mActive && !mApp->mPlayingDemoBuffer && !mApp->mRecordingDemoBuffer &&
			mApp->mWindow && SDL_GetMouseFocus() == mApp->mWindow.get())
		{
			float wx = 0.0f, wy = 0.0f;
			SDL_GetMouseState(&wx, &wy);
			quickMouse = mWidgetManager->MapWindowPoint(wx, wy);
		}
#endif
		quickMouse.mX -= mX;
		quickMouse.mY -= mY;
#ifdef __ANDROID__
		constexpr bool kTouchFloatingQuickSun = true;
#else
		constexpr bool kTouchFloatingQuickSun = false;
#endif
		RelayQuickSunHud::DrawOverlay(this, *mApp, g, quickSunRect, quickMouse.mX, quickMouse.mY,
			kTouchFloatingQuickSun, SDL_GetTicks());
	}
	if (mApp->mGameScene == SCENE_PLAYING)
	{
		LawnWeatherHud::UpdateAndDrawBoardBadge(*this, g);
		DrawRelayZombossUI(g);
		DrawPlantStatus(g);
		LawnWeatherHud::DrawBoardTooltip(*this, g);
		if (mApp->mRelay)
		{
			const auto& kvRoom = mApp->mRelay->GetRoom();
			const auto& kvVote = mApp->mRelay->GetKickVote();
			if (const auto placement = RelayKickVoteUi::ResolveBoardPlacement(
					mApp->IsRelayRoomMatch(), mApp->IsLeavingRelayRoom(), mApp->mSeedChooserScreen != nullptr,
					mApp->mGameScene, kvRoom, kvVote))
			{
				auto kvCtx = RelayKickVoteUi::MakeContextFromApp(*mApp);
				kvCtx.hasSpectateBanner = mApp->mRelay->SpectatorTarget() != 0;
				const bool chatBlocking = Chat::IsOpen() || Chat::Captured() || mRelayAugmentPage >= 0;
				const int kvMx = chatBlocking ? -9999 : mWidgetManager->mLastMouseX;
				const int kvMy = chatBlocking ? -9999 : mWidgetManager->mLastMouseY;
				Graphics kvHud(*g);
				kvHud.Translate(-mX, -mY);
				RelayKickVoteUi::Draw(&kvHud, *mApp, kvRoom, kvVote, *placement, kvMx, kvMy, kvCtx);
			}
		}
		if (!mPlantStatusSelected && mRelayAugmentPage < 0 && mApp->mClientSettings.mShowElementAndTooltip)
			BattleHud::DrawHoverTooltip(g, mPendingHudHover, mWidth, mHeight);
		if (HasBattleAugmentButton() && mRelayAugmentPage >= 0)
		{
			const bool aCanHover = mApp->mActive && mWidgetManager->mMouseIn && !mApp->HasVisibleDialog();
			RelayHexOverviewUi::Draw(*mApp, this, g,
				aCanHover ? (mWidgetManager->mLastMouseX - mX) : -9999,
				aCanHover ? (mWidgetManager->mLastMouseY - mY) : -9999);
		}
		Graphics chatHud(*g);
		chatHud.Translate(-mX, -mY);
		if (!mApp->IsLeavingRelayRoom()) Chat::Draw(*this, &chatHud);
		if (!mPlantStatusSelected && !PlantStatusView::IsBoardOverlayOpen(*this) && mApp->mClientSettings.mShowElementAndTooltip)
			BattleHud::DrawHoverTooltip(g, mPendingHudHover, mWidth, mHeight);
		PlantStatusView::DrawBoardDetailPanel(*this, g);
	}
	else if (relaySetupActive && !mApp->mSeedChooserScreen)
	{
		LawnWeatherHud::ClearOwner(this);
		if (mApp->mRelay)
		{
			const auto& kvRoom = mApp->mRelay->GetRoom();
			const auto& kvVote = mApp->mRelay->GetKickVote();
			if (const auto placement = RelayKickVoteUi::ResolveBoardPlacement(
					mApp->IsRelayRoomMatch(), mApp->IsLeavingRelayRoom(), mApp->mSeedChooserScreen != nullptr,
					mApp->mGameScene, kvRoom, kvVote))
			{
				auto kvCtx = RelayKickVoteUi::MakeContextFromApp(*mApp);
				kvCtx.hasSpectateBanner = mApp->mRelay->SpectatorTarget() != 0;
				const bool chatBlocking = Chat::IsOpen() || Chat::Captured() || mRelayAugmentPage >= 0;
				const int kvMx = chatBlocking ? -9999 : mWidgetManager->mLastMouseX;
				const int kvMy = chatBlocking ? -9999 : mWidgetManager->mLastMouseY;
				Graphics kvHud(*g);
				kvHud.Translate(-mX, -mY);
				RelayKickVoteUi::Draw(&kvHud, *mApp, kvRoom, kvVote, *placement, kvMx, kvMy, kvCtx);
			}
		}
		Graphics chatHud(*g);
		chatHud.Translate(-mX, -mY);
		Chat::Draw(*this, &chatHud);
	}
	DrawMaintenance(*mApp, g);
}

void Board::DrawMaintenance(LawnApp& app, Graphics* g)
{
	if (!app.mRelay)
		return;
	const auto& status = app.mRelay->GetServerStatus();
	const auto now = SDL_GetTicks();
	if (now >= status.noticeUntil)
		return;
	const auto text = status.Notice(app, now);
	if (text.empty())
		return;
	Graphics banner(*g);
	RelaySlateUi::DrawClosedBeveledBox(&banner, {160, 91, 480, 26}, 2,
		Color(88, 30, 22, 232), Color(214, 96, 78, 235), 1, false);
	RelaySlateUi::DrawTextClipped(&banner, text, RelaySlateUi::BodyFont(),
		Color(255, 228, 155), {168, 91, 464, 26}, DS_ALIGN_CENTER, true);
}

void Board::SetMustacheMode(bool theEnableMustache)
{
	mApp->PlayFoley(FoleyType::FOLEY_POLEVAULT);
	mMustacheMode = theEnableMustache;
	mApp->mMustacheMode = theEnableMustache;

	for (Zombie* aZombie : mZombies)
	{
		if (aZombie->mDead)
			continue;
		aZombie->EnableMustache(theEnableMustache);
	}
}

void Board::SetFutureMode(bool theEnableFuture)
{
	mApp->PlaySample(Sexy::SOUND_BOING);
	mFutureMode = theEnableFuture;
	mApp->mFutureMode = theEnableFuture;

	for (Zombie* aZombie : mZombies)
	{
		if (aZombie->mDead)
			continue;
		aZombie->EnableFuture(theEnableFuture);
	}
}

void Board::SetPinataMode(bool theEnablePinata)
{
	mApp->PlayFoley(FoleyType::FOLEY_JUICY);
	mPinataMode = theEnablePinata;
	mApp->mPinataMode = theEnablePinata;
}

void Board::SetDanceMode(bool theEnableDance)
{
	mApp->PlayFoley(FoleyType::FOLEY_DANCER);
	mDanceMode = theEnableDance;
	mApp->mDanceMode = theEnableDance;

	for (Zombie* aZombie : mZombies)
	{
		if (aZombie->mDead)
			continue;
		aZombie->EnableDance();
	}
}

void Board::SetSuperMowerMode(bool theEnableSuperMower)
{
	mApp->PlayFoley(FoleyType::FOLEY_ZAMBONI);
	mSuperMowerMode = theEnableSuperMower;
	mApp->mSuperMowerMode = theEnableSuperMower;

	for (LawnMower* aLawnMower : mLawnMowers)
	{
		if (aLawnMower->mDead)
			continue;
		aLawnMower->EnableSuperMower(theEnableSuperMower);
	}
}

void Board::SetDaisyMode(bool theEnableDaisy)
{
	mApp->PlaySample(SOUND_LOADINGBAR_FLOWER);
	mDaisyMode = theEnableDaisy;
	mApp->mDaisyMode = theEnableDaisy;
}

void Board::SetSukhbirMode(bool theEnableSukhbir)
{
	mApp->PlaySample(Sexy::SOUND_SUKHBIR);
	mSukhbirMode = theEnableSukhbir;
	mApp->mSukhbirMode = theEnableSukhbir;
}

void Board::DoTypingCheck(KeyCode theKey)
{
	if (mApp->mKonamiCheck->Check(theKey))
	{
		mApp->PlayFoley(FoleyType::FOLEY_DROP);
		return;
	}
	if (mApp->mMustacheCheck->Check(theKey) || mApp->mMoustacheCheck->Check(theKey))
	{
		SetMustacheMode(!mMustacheMode);
		ReportAchievement::GiveAchievement(mApp, MustacheMode, true);
		return;
	}
	if (mApp->mSuperMowerCheck->Check(theKey) || mApp->mSuperMowerCheck2->Check(theKey))
	{
		SetSuperMowerMode(!mSuperMowerMode);
		return;
	}
	if (mApp->mFutureCheck->Check(theKey))
	{
		SetFutureMode(!mFutureMode);
		return;
	}
	if (mApp->mPinataCheck->Check(theKey))
	{
		if (mApp->CanDoPinataMode())
		{
			SetPinataMode(!mPinataMode);
			return;
		}
		else
		{
			if (mApp->mGameScene == GameScenes::SCENE_PLAYING)
			{
				DisplayAdvice("[CANT_USE_CODE]", MessageStyle::MESSAGE_STYLE_BIG_MIDDLE_FAST, AdviceType::ADVICE_NONE);
			}
			mApp->PlaySample(Sexy::SOUND_BUZZER);
			return;
		}
	}
	if (mApp->mDanceCheck->Check(theKey))
	{
		if (mApp->CanDoDanceMode())
		{
			SetDanceMode(!mDanceMode);
			return;
		}
		else
		{
			if (mApp->mGameScene == GameScenes::SCENE_PLAYING)
			{
				DisplayAdvice("[CANT_USE_CODE]", MessageStyle::MESSAGE_STYLE_BIG_MIDDLE_FAST, AdviceType::ADVICE_NONE);
			}
			mApp->PlaySample(Sexy::SOUND_BUZZER);
			return;
		}
	}
	if (mApp->mDaisyCheck->Check(theKey))
	{
		if (mApp->CanDoDaisyMode())
		{
			SetDaisyMode(!mDaisyMode);
			return;
		}
		else
		{
			if (mApp->mGameScene == GameScenes::SCENE_PLAYING)
			{
				DisplayAdvice("[CANT_USE_CODE]", MessageStyle::MESSAGE_STYLE_BIG_MIDDLE_FAST, AdviceType::ADVICE_NONE);
			}
			mApp->PlaySample(Sexy::SOUND_BUZZER);
			return;
		}
	}
	if (mApp->mSukhbirCheck->Check(theKey))
	{
		SetSukhbirMode(!mSukhbirMode);
		return;
	}
}

static bool HasBattleShortcutModifier(const WidgetManager& theManager)
{
	return theManager.mKeyDown[KEYCODE_SHIFT] || theManager.mKeyDown[KEYCODE_CONTROL] || theManager.mKeyDown[KEYCODE_MENU];
}

bool Board::CanUseBattleShortcuts()
{
	return !mPaused && mTimeStopCounter <= 0 && mApp->GetDialogCount() == 0 && !HasLevelAwardDropped() &&
		mApp->mCrazyDaveState == CrazyDaveState::CRAZY_DAVE_OFF && !HasBattleShortcutModifier(*mWidgetManager) &&
		(mApp->mGameScene == GameScenes::SCENE_PLAYING || mCutScene->IsInShovelTutorial());
}

bool Board::PickUpSuperGlove()
{
	if (!HasSuperGlove() || !CanInteractWithBoardButtons(false) || mApp->mGameScene != SCENE_PLAYING)
		return false;
	if (mSuperGloveCooldown > 0)
	{
		mApp->PlaySample(SOUND_BUZZER);
		return false;
	}
	const auto cursor = mCursorObject->mCursorType;
	const bool held = cursor == CURSOR_TYPE_GLOVE || cursor == CURSOR_TYPE_PLANT_FROM_GLOVE;
	if (!held && cursor != CURSOR_TYPE_SHOVEL && cursor != CURSOR_TYPE_PLANT_FROM_BANK && !CanInteractWithBoardButtons())
		return false;
	RefreshSeedPacketFromCursor();
	if (held)
		mApp->PlayFoley(FOLEY_DROP);
	else
		PickUpTool(OBJECT_TYPE_GLOVE);
	return true;
}

bool Board::PickUpShovelWithShortcut()
{
	if (!mShowShovel)
		return false;

	CursorType aCursor = mCursorObject->mCursorType;
	if (aCursor != CursorType::CURSOR_TYPE_SHOVEL)
	{
		if (aCursor != CURSOR_TYPE_PLANT_FROM_BANK && !CanInteractWithBoardButtons() &&
			!(HasSuperGlove() && (aCursor == CURSOR_TYPE_GLOVE || aCursor == CURSOR_TYPE_PLANT_FROM_GLOVE)))
			return false;
		if (aCursor != CursorType::CURSOR_TYPE_NORMAL)
			RefreshSeedPacketFromCursor();
		PickUpTool(GameObjectType::OBJECT_TYPE_SHOVEL);
	}
	return mCursorObject->mCursorType == CURSOR_TYPE_SHOVEL;
}

void Board::SelectSeedPacketByIndex(int theIndex)
{
	const bool aCoopHost = IsCoopHost();
	if (theIndex < 0 || theIndex >= mSeedBank->mNumPackets || (!aCoopHost && theIndex >= SEEDBANK_BASE_MAX) ||
		mApp->IsSlotMachineLevel())
		return;

	CursorType aCursor = mCursorObject->mCursorType;
	if (aCursor != CURSOR_TYPE_PLANT_FROM_BANK && aCursor != CURSOR_TYPE_SHOVEL && !CanInteractWithBoardButtons() &&
		!(HasSuperGlove() && (aCursor == CURSOR_TYPE_GLOVE || aCursor == CURSOR_TYPE_PLANT_FROM_GLOVE)))
		return;
	if (aCursor == CursorType::CURSOR_TYPE_PLANT_FROM_BANK && mCursorObject->mSeedBankIndex == theIndex)
		return;

	SeedPacket& aPacket = mSeedBank->mSeedPackets[theIndex];
	int aPacketX = aPacket.mX + aPacket.mOffsetX;
	if ((!aCoopHost && aPacketX > mSeedBank->mWidth - 5) || aPacket.mPacketType == SeedType::SEED_NONE || aPacket.mSlotMachineCountDown > 0)
		return;

	if (aPacket.CanPickUp() && aCursor != CursorType::CURSOR_TYPE_NORMAL && aCursor != CursorType::CURSOR_TYPE_HAMMER)
		RefreshSeedPacketFromCursor();
	aPacket.MouseDown(GetSeedBankHudX() + aPacketX, mSeedBank->mY + aPacket.mY, 1);
	UpdateMousePosition();
}

void Board::HandleBattleShortcut(KeyCode theKey)
{
	if (!mApp->IsClientShortcutKey(theKey))
		return;

	auto aMatches = [theKey](const ClientSettings::KeyBinding& theBinding) {
		return theBinding[0] == theKey || theBinding[1] == theKey;
	};
	ClientSettings& aSettings = mApp->mClientSettings;
	const bool aWatching = mApp->mRelay && mApp->mRelay->SpectatorTarget();
	const bool aToggleHealth = aMatches(aSettings.mToggleHealthKeys);
	if (aWatching ? (!aToggleHealth || mApp->GetDialogCount() != 0 || HasBattleShortcutModifier(*mWidgetManager))
		: !CanUseBattleShortcuts())
		return;
	if (aToggleHealth)
	{
		aSettings.mShowHealthBars = !aSettings.mShowHealthBars;
		MarkDirty();
	}
	else if (aMatches(aSettings.mSuperGloveKeys))
	{
		RelayQuickSunHud::Clear(this);
		if (PickUpSuperGlove())
			UpdateMousePosition();
	}
	else if (aMatches(aSettings.mShovelKeys))
	{
		RelayQuickSunHud::Clear(this);
		if (PickUpShovelWithShortcut())
			UpdateMousePosition();
	}
	else if (mApp->mGameScene == GameScenes::SCENE_PLAYING)
	{
		const auto& aKeys = aSettings.mSeedSlotKeys;
		auto aSlot = std::find_if(aKeys.begin(), aKeys.end(), aMatches);
		if (aSlot != aKeys.end())
		{
			RelayQuickSunHud::Clear(this);
			const int aDisplayOrder = static_cast<int>(aSlot - aKeys.begin());
			SelectSeedPacketByIndex(IsCoopHost() ? RelayCoop::SlotIndex(RelayCoop::Role::P1, aDisplayOrder) : aDisplayOrder);
		}
	}
}

void Board::KeyDown(KeyCode theKey, bool theIsRepeat)
{
	if (!theIsRepeat && theKey == KEYCODE_ESCAPE && PlantStatusView::HandleBoardEscape(*this))
		return;
	if (!theIsRepeat && theKey == KEYCODE_ESCAPE && LawnWeatherHud::HandleEscape(this))
		return;
	if (PlantStatusView::IsBoardDetailPanelOpen(*this))
		return;
	if (mApp->mAugmentTestActive && (mTestRoom.finish != RelayClient::FinishKind::None || mTestEnemyHexVoteOpen))
	{
		if (!theIsRepeat && (theKey == KEYCODE_ESCAPE || theKey == KEYCODE_RETURN || theKey == KEYCODE_SPACE))
		{
			mTestEnemyHexVoteOpen = false;
			if (mTestRoom.finish != RelayClient::FinishKind::StageClear)
			{
				CloseTestResult();
			}
			MarkDirty();
		}
		return;
	}
	if (theKey == KEYCODE_F12 && mWidgetManager->mKeyDown[KEYCODE_CONTROL] &&
		mWidgetManager->mKeyDown[KEYCODE_SHIFT] && !mWidgetManager->mKeyDown[KEYCODE_MENU] &&
		HasAugmentTestControls())
	{
		if (!theIsRepeat)
		{
			mApp->mAugmentTestButtonHidden = !mApp->mAugmentTestButtonHidden;
			MarkDirty();
		}
		return;
	}
	if (theKey == KEYCODE_F9 && mApp->mAugmentTestActive)
	{
		if (!theIsRepeat)
		{
			mApp->mAugmentTestPaused = true;
			mApp->mAugmentTestStep = true;
		}
		return;
	}
	if (theKey == KEYCODE_F8 && (mApp->mAugmentTestActive || mApp->IsLanAugmentTest()))
	{
		if (!theIsRepeat)
			mApp->ShowAugmentTest();
		return;
	}
	if (theKey == KEYCODE_ESCAPE && HasBattleAugmentButton() && mRelayAugmentPage >= 0)
	{
		if (!theIsRepeat && !RelayHexOverviewUi::HandleEscape())
			mRelayAugmentPage = -1;
		return;
	}
	if (mApp->mRelay)
	{
		if (mApp->IsRelayRoomMatch())
		{
			if (mApp->IsLeavingRelayRoom() || mApp->mRelay->GetRoom().phase == 'F')
				return;
			if (mApp->mGameScene == SCENE_LEVEL_INTRO)
			{
				if (!theIsRepeat && theKey == KEYCODE_ESCAPE)
					mApp->DoConfirmBackToMain();
				return;
			}
		}
		if (theKey == KEYCODE_F8 && mApp->mRelay->IsInScorePrep() && !theIsRepeat && !mApp->GetDialogCount())
		{
			RelayQuickSunHud::Clear(this);
			const int current = mApp->mRelay->SpectatorTarget();
			for (const auto& mate : mApp->mRelay->Teammates())
				if (mate.online && mate.seat > current)
				{
					RefreshSeedPacketFromCursor();
					mScoreDockAutoHidePending = false;
					mSpectatorGiftSlot = -1;
					mApp->mRelay->WatchTeammate(mate.seat, *mApp);
					return;
				}
			mApp->mRelay->ExitSpectate(*mApp);
			return;
		}
		const auto& aReturnKeys = mApp->mClientSettings.mSpectatorReturnKeys;
		if (mApp->mRelay->SpectatorTarget() && mApp->IsClientShortcutKey(theKey) &&
			(theKey == aReturnKeys[0] || theKey == aReturnKeys[1]))
		{
			if (!theIsRepeat)
			{
				RelayQuickSunHud::Clear(this);
				mSpectatorGiftSlot = -1;
				mRelaySupportMember = 0;
				mRelayAugmentPage = -1;
				mPlantStatusSelected = mPlantStatusPressed = 0;
				mApp->mRelay->ExitSpectate(*mApp);
			}
			return;
		}
		if (theKey == KEYCODE_F7 || theKey == KEYCODE_SPACE)
		{
			if (!theIsRepeat)
			{
				RelayQuickSunHud::Clear(this);
				mApp->DoNewOptions(false);
			}
			return;
		}
		if (theKey == KEYCODE_ESCAPE)
		{
			if (!theIsRepeat)
			{
				if (RelayQuickSunHud::IsArmed(this))
				{
					RelayQuickSunHud::Clear(this);
					mApp->PlayFoley(FoleyType::FOLEY_DROP);
					UpdateCursor();
					return;
				}
				mSpectatorGiftSlot = -1;
				if (mApp->mRelay->SpectatorTarget())
				{
					mRelaySupportMember = 0;
					mApp->mRelay->ExitSpectate(*mApp);
				}
				else if (mRelaySupportMember)
					mRelaySupportMember = 0;
				else if (mCursorObject->mCursorType == CURSOR_TYPE_NORMAL || mApp->mRelay->BlocksBattle())
					mApp->DoConfirmBackToMain();
				else
					RefreshSeedPacketFromCursor();
			}
			return;
		}
		if (!theIsRepeat && mApp->mRelay->HandleShortcut(*this, theKey))
		{
			RelayQuickSunHud::Clear(this);
			return;
		}
		if (mApp->mRelay->SpectatorTarget())
		{
			if (!theIsRepeat)
				HandleBattleShortcut(theKey);
			return;
		}
		if (mApp->mRelay->BlocksBattle())
			return;
	}
	if (theKey == KEYCODE_SPACE || theKey == KEYCODE_RETURN)
	{
		if (const auto owner = ResolveDaveInputOwner(); owner != DaveInputOwner::None)
		{
			if (!theIsRepeat)
				AdvanceDaveDialogue(owner);
			return;
		}
	}
	DoTypingCheck(theKey);
	if (theKey == static_cast<KeyCode>('I') && HasNextWaveButton() && mApp->IsClientShortcutKey(theKey) &&
		!HasBattleShortcutModifier(*mWidgetManager))
	{
		if (!theIsRepeat)
			CallNextWave();
		return;
	}
	if (!theIsRepeat)
		HandleBattleShortcut(theKey);

	if (mApp->mGameScene == GameScenes::SCENE_LEVEL_INTRO &&
		mApp->mGameMode != GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN &&
		mApp->mGameMode != GameMode::GAMEMODE_TREE_OF_WISDOM)
	{
		mCutScene->KeyDown(theKey);
	}
	else if (theKey == KeyCode::KEYCODE_RETURN || theKey == KeyCode::KEYCODE_SPACE)
	{
		if (IsScaryPotterDaveTalking() || mApp->mGameMode == GAMEMODE_CHALLENGE_ZEN_GARDEN ||
			mApp->mGameMode == GAMEMODE_TREE_OF_WISDOM)
			return;
		if (theKey == KeyCode::KEYCODE_SPACE && mApp->CanPauseNow())
		{
			mApp->PlaySample(Sexy::SOUND_PAUSE);
			mApp->DoPauseDialog();
		}
	}
	else if (theKey == KeyCode::KEYCODE_ESCAPE)
	{
		if (mCursorObject->mCursorType != CursorType::CURSOR_TYPE_NORMAL)
		{
			RefreshSeedPacketFromCursor();
		}
		else if (CanInteractWithBoardButtons() && mApp->mGameScene != GameScenes::SCENE_ZOMBIES_WON)
		{
			mApp->DoNewOptions(false);
		}
	}
}

static void PvzpCrash()
{
	PVZP_ASSERT(false, "Crash{}", "!!!!");
}

void Board::KeyChar(char theChar)
{
	if (!mApp->mDebugKeysEnabled ||
		(mApp->mRelay && (mApp->mRelay->SpectatorTarget() || mApp->mRelay->BlocksBattle())))
		return;

	PvzpLogLn("Board cheat key '{}'", theChar);

	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
	{
		if (theChar == 'm')
		{
			if (!mApp->mZenGarden->IsZenGardenFull(true))
			{
				PottedPlant aPottedPlant;
				aPottedPlant.InitializePottedPlant(SeedType::SEED_MARIGOLD);
				aPottedPlant.mDrawVariation = static_cast<DrawVariation>(RandRangeInt(static_cast<int>(DrawVariation::VARIATION_MARIGOLD_WHITE), static_cast<int>(DrawVariation::VARIATION_MARIGOLD_LIGHT_GREEN)));
				mApp->mZenGarden->AddPottedPlant(&aPottedPlant);
			}
			return;
		}

		if (theChar == '+')
		{
			if (!mApp->mZenGarden->IsZenGardenFull(true))
			{
				PottedPlant aPottedPlant;
				aPottedPlant.InitializePottedPlant(mApp->mZenGarden->PickRandomSeedType());
				mApp->mZenGarden->AddPottedPlant(&aPottedPlant);
			}
			return;
		}

		if (theChar == 'a')
		{
			if (!mApp->mZenGarden->IsZenGardenFull(true))
			{
				PottedPlant aPottedPlant;
				aPottedPlant.InitializePottedPlant(mApp->mZenGarden->PickRandomSeedType());
				aPottedPlant.mPlantAge = PottedPlantAge::PLANTAGE_FULL;
				mApp->mZenGarden->AddPottedPlant(&aPottedPlant);
			}
			return;
		}

		if (theChar == 'f')
		{
			for (Plant* aPlant : mPlants)
			{
				if (aPlant->mDead)
					continue;
				if (GetZenToolAt(aPlant->mPlantCol, aPlant->mRow) == nullptr && aPlant->mPottedPlantIndex >= 0)
				{
					PottedPlant* aPottedPlant = mApp->mZenGarden->PottedPlantFromIndex(aPlant->mPottedPlantIndex);
					PottedPlantNeed aNeed = mApp->mZenGarden->GetPlantsNeed(aPottedPlant);
					if (aNeed == PottedPlantNeed::PLANTNEED_WATER)
					{
						aPlant->mHighlighted = true;
						mApp->mZenGarden->MouseDownWithFeedingTool(aPlant->mX, aPlant->mY, CursorType::CURSOR_TYPE_WATERING_CAN);
						return;
					}
					else if (aNeed == PottedPlantNeed::PLANTNEED_FERTILIZER)
					{
						aPlant->mHighlighted = true;
						if (mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_FERTILIZER] <= PURCHASE_COUNT_OFFSET)
						{
							mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_FERTILIZER] = PURCHASE_COUNT_OFFSET + 1;
						}
						mApp->mZenGarden->MouseDownWithFeedingTool(aPlant->mX, aPlant->mY, CursorType::CURSOR_TYPE_FERTILIZER);
						return;
					}
					else if (aNeed == PottedPlantNeed::PLANTNEED_BUGSPRAY)
					{
						aPlant->mHighlighted = true;
						if (mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_BUG_SPRAY] <= PURCHASE_COUNT_OFFSET)
						{
							mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_BUG_SPRAY] = PURCHASE_COUNT_OFFSET + 1;
						}
						mApp->mZenGarden->MouseDownWithFeedingTool(aPlant->mX, aPlant->mY, CursorType::CURSOR_TYPE_BUG_SPRAY);
						return;
					}
					else if (aNeed == PottedPlantNeed::PLANTNEED_PHONOGRAPH)
					{
						aPlant->mHighlighted = true;
						mApp->mZenGarden->MouseDownWithFeedingTool(aPlant->mX, aPlant->mY, CursorType::CURSOR_TYPE_PHONOGRAPH);
						return;
					}
				}
			}
			return;
		}

		if (theChar == 'r')
		{
			for (Plant* aPlant : mPlants)
			{
				if (aPlant->mDead)
					continue;
				if (aPlant->mPottedPlantIndex >= 0)
				{
					PVZP_ASSERT(aPlant->mPottedPlantIndex < mApp->mPlayerInfo->mNumPottedPlants);
					PottedPlant* aPottedPlant = &mApp->mPlayerInfo->mPottedPlant[aPlant->mPottedPlantIndex];
					mApp->mZenGarden->ResetPlantTimers(aPottedPlant);
				}
			}
			return;
		}

		if (theChar == 's')
		{
			if (mApp->mZenGarden->IsStinkySleeping())
			{
				mApp->mZenGarden->WakeStinky();
			}
			else
			{
				mApp->mZenGarden->ResetStinkyTimers();
			}
			return;
		}

		if (theChar == 'c')
		{
			if (mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_CHOCOLATE] < PURCHASE_COUNT_OFFSET)
			{
				mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_CHOCOLATE] = PURCHASE_COUNT_OFFSET + 1;
			}
			else
			{
				mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_CHOCOLATE]++;
			}
			return;
		}

		if (theChar == ']')
		{
			PottedPlant* aPottedPlant = mApp->mZenGarden->GetPottedPlantInWheelbarrow();
			if (aPottedPlant)
			{
				aPottedPlant->mSeedType = static_cast<SeedType>(static_cast<int>(aPottedPlant->mSeedType) + 1);
				if (aPottedPlant->mSeedType == SeedType::SEED_GATLINGPEA)
				{
					aPottedPlant->mSeedType = SeedType::SEED_PEASHOOTER;
				}
				if (aPottedPlant->mSeedType == SeedType::SEED_FLOWERPOT)
				{
					aPottedPlant->mSeedType = SeedType::SEED_KERNELPULT;
				}
			}
			return;
		}
	}

	if (mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM)
	{
		if (theChar == 'f')
		{
			if (mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_TREE_FOOD] <= PURCHASE_COUNT_OFFSET)
			{
				mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_TREE_FOOD] = PURCHASE_COUNT_OFFSET + 1;
			}
			mChallenge->TreeOfWisdomFertilize();
		}
		else if (theChar == 'g')
		{
			mChallenge->TreeOfWisdomGrow();
		}
		else if (theChar == 'b')
		{
			mChallenge->mChallengeStateCounter = 1;
		}
		else if (theChar == '0')
		{
			mApp->mPlayerInfo->mChallengeRecords[mApp->GetCurrentChallengeIndex()] = 0;
			mChallenge->TreeOfWisdomGrow();
		}
		else if (theChar == '1')
		{
			mApp->mPlayerInfo->mChallengeRecords[mApp->GetCurrentChallengeIndex()] = 9;
			mChallenge->TreeOfWisdomGrow();
		}
		else if (theChar == '2')
		{
			mApp->mPlayerInfo->mChallengeRecords[mApp->GetCurrentChallengeIndex()] = 19;
			mChallenge->TreeOfWisdomGrow();
		}
		else if (theChar == '3')
		{
			mApp->mPlayerInfo->mChallengeRecords[mApp->GetCurrentChallengeIndex()] = 29;
			mChallenge->TreeOfWisdomGrow();
		}
		else if (theChar == '4')
		{
			mApp->mPlayerInfo->mChallengeRecords[mApp->GetCurrentChallengeIndex()] = 39;
			mChallenge->TreeOfWisdomGrow();
		}
		else if (theChar == '5')
		{
			mApp->mPlayerInfo->mChallengeRecords[mApp->GetCurrentChallengeIndex()] = 49;
			mChallenge->TreeOfWisdomGrow();
		}
		else if (theChar == '6')
		{
			mApp->mPlayerInfo->mChallengeRecords[mApp->GetCurrentChallengeIndex()] = 98;
			mChallenge->TreeOfWisdomGrow();
		}
		else if (theChar == '7')
		{
			mApp->mPlayerInfo->mChallengeRecords[mApp->GetCurrentChallengeIndex()] = 498;
			mChallenge->TreeOfWisdomGrow();
		}
		else if (theChar == '8')
		{
			mApp->mPlayerInfo->mChallengeRecords[mApp->GetCurrentChallengeIndex()] = 998;
			mChallenge->TreeOfWisdomGrow();
		}

		return;
	}

	if (theChar == '<')
	{
		mApp->DoNewOptions(false);
	}
	else if (theChar == 'l')
	{
		mApp->DoCheatDialog();
	}
	else if (theChar == '#')
	{
		if (mApp->IsSurvivalMode())
		{
			if (mApp->mGameScene == GameScenes::SCENE_LEVEL_INTRO)
			{
				return;
			}

			mCurrentWave = mNumWaves;
			mChallenge->mSurvivalStage += 5;
			RemoveAllZombies();
			FadeOutLevel();
		}
	}
	else if (theChar == '!')
	{
		mApp->mBoardResult = BoardResult::BOARDRESULT_CHEAT;
		if (IsLastStandStageWithRepick())
		{
			if (mNextSurvivalStageCounter == 0)
			{
				mCurrentWave = mNumWaves;
				RemoveAllZombies();
				FadeOutLevel();
			}
		}
		else if ((mApp->IsScaryPotterLevel() && !IsFinalScaryPotterStage()) || mApp->IsEndlessIZombie(mApp->mGameMode))
		{
			if (mNextSurvivalStageCounter == 0)
			{
				RemoveAllZombies();
				FadeOutLevel();
			}
		}
		else if (mApp->IsSurvivalMode())
		{
			if (mApp->mGameScene == GameScenes::SCENE_LEVEL_INTRO)
			{
				return;
			}

			mCurrentWave = mNumWaves;
			//if (!IsSurvivalStageWithRepick())
			//{
				RemoveAllZombies();
			//}
			FadeOutLevel();
		}
		else
		{
			RemoveAllZombies();
			FadeOutLevel();
			mBoardFadeOutCounter = 200;
		}
	}
	else if (theChar == '+')
	{
		mApp->mBoardResult = BoardResult::BOARDRESULT_CHEAT;
		if (IsLastStandStageWithRepick())
		{
			if (mNextSurvivalStageCounter == 0)
			{
				mCurrentWave = mNumWaves;
				RemoveAllZombies();
				FadeOutLevel();
			}
		}
		else if ((mApp->IsScaryPotterLevel() && !IsFinalScaryPotterStage()) || mApp->IsEndlessIZombie(mApp->mGameMode))
		{
			if (mNextSurvivalStageCounter == 0)
			{
				RemoveAllZombies();
				FadeOutLevel();
			}
		}
		else if (mApp->IsSurvivalEndless(mApp->mGameMode))
		{
			if (mApp->mGameScene == GameScenes::SCENE_LEVEL_INTRO)
			{
				return;
			}

			mCurrentWave = mNumWaves;
			RemoveAllZombies();
			FadeOutLevel();
		}
		else if (mApp->IsSurvivalMode())
		{
			mChallenge->mSurvivalStage = 5;
			RemoveAllZombies();
			FadeOutLevel();
			mBoardFadeOutCounter = 200;
		}
		else
		{
			RemoveAllZombies();
			FadeOutLevel();
			mBoardFadeOutCounter = 200;
		}
	}
	else if (theChar == '8')
	{
		mApp->mEasyPlantingCheat = !mApp->mEasyPlantingCheat;
	}
	else if (theChar == '7')
	{
		mApp->ToggleSlowMo();
	}
	else if (theChar == '6')
	{
		mApp->ToggleFastMo();
	}
	else if (theChar == 'z')
	{
		mDebugTextMode = static_cast<DebugTextMode>(static_cast<int>(mDebugTextMode) + 1);
		if (mDebugTextMode > DebugTextMode::DEBUG_TEXT_COLLISION)
		{
			mDebugTextMode = DebugTextMode::DEBUG_TEXT_NONE;
		}
	}

	if (mApp->mGameScene != GameScenes::SCENE_PLAYING)
	{
		return;
	}

	Zombie* aBossZombie = GetBossZombie();
	if (aBossZombie && !aBossZombie->IsDeadOrDying())
	{
		if (theChar == 'b')
		{
			aBossZombie->mBossBungeeCounter = 0;
			return;
		}
		if (theChar == 'u')
		{
			aBossZombie->mSummonCounter = 0;
			return;
		}
		if (theChar == 's')
		{
			aBossZombie->mBossStompCounter = 0;
			return;
		}
		if (theChar == 'r')
		{
			aBossZombie->BossRVAttack();
			return;
		}
		if (theChar == 'h')
		{
			aBossZombie->mBossHeadCounter = 0;
			return;
		}
		if (theChar == 'd')
		{
			aBossZombie->TakeDamage(10000, 0U);
			return;
		}
	}

	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_WAR_AND_PEAS || mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_WAR_AND_PEAS_2)
	{
		if (theChar == 'w')
		{
			AddZombie(ZombieType::ZOMBIE_WALLNUT_HEAD, Zombie::ZOMBIE_WAVE_DEBUG);
			return;
		}
		if (theChar == 't')
		{
			AddZombie(ZombieType::ZOMBIE_TALLNUT_HEAD, Zombie::ZOMBIE_WAVE_DEBUG);
			return;
		}
		if (theChar == 'j')
		{
			AddZombie(ZombieType::ZOMBIE_JALAPENO_HEAD, Zombie::ZOMBIE_WAVE_DEBUG);
			return;
		}
		if (theChar == 'g')
		{
			AddZombie(ZombieType::ZOMBIE_GATLING_HEAD, Zombie::ZOMBIE_WAVE_DEBUG);
			return;
		}
		if (theChar == 's')
		{
			AddZombie(ZombieType::ZOMBIE_SQUASH_HEAD, Zombie::ZOMBIE_WAVE_DEBUG);
			return;
		}
	}

	if (theChar == 'q')
	{
		if (mApp->IsSurvivalEndless(mApp->mGameMode))
		{
			mApp->mEasyPlantingCheat = true;
			for (int y = 0; y < MAX_GRID_SIZE_X; y++)
			{
				for (int x = 0; x < MAX_GRID_SIZE_Y; x++)
				{
					if (CanPlantAt(x, y, SeedType::SEED_LILYPAD) == PlantingReason::PLANTING_OK)
					{
						AddPlant(x, y, SeedType::SEED_LILYPAD, SeedType::SEED_NONE);
					}
					if (CanPlantAt(x, y, SeedType::SEED_PUMPKINSHELL) == PlantingReason::PLANTING_OK)
					{
						if (x <= 6 || IsPoolSquare(x, y))
						{
							AddPlant(x, y, SeedType::SEED_PUMPKINSHELL, SeedType::SEED_NONE);
						}
					}
					if (CanPlantAt(x, y, SeedType::SEED_GATLINGPEA) == PlantingReason::PLANTING_OK)
					{
						if (x < 5)
						{
							AddPlant(x, y, SeedType::SEED_GATLINGPEA, SeedType::SEED_NONE);
						}
						else if (x == 5)
						{
							AddPlant(x, y, SeedType::SEED_TORCHWOOD, SeedType::SEED_NONE);
						}
						else if (x == 6)
						{
							AddPlant(x, y, SeedType::SEED_SPLITPEA, SeedType::SEED_NONE);
						}
						else if (y == 2 || y == 3)
						{
							AddPlant(x, y, SeedType::SEED_GLOOMSHROOM, SeedType::SEED_NONE);
							if (CanPlantAt(x, y, SeedType::SEED_INSTANT_COFFEE) == PlantingReason::PLANTING_OK)
							{
								AddPlant(x, y, SeedType::SEED_INSTANT_COFFEE, SeedType::SEED_NONE);
							}
						}
					}
				}
			}
		}
		else if (mApp->IsIZombieLevel())
		{
			mApp->mEasyPlantingCheat = true;
			for (int i = 0; i < 5; i++)
			{
				mChallenge->IZombiePlaceZombie(ZombieType::ZOMBIE_FOOTBALL, 6, i);
			}
		}
		else
		{
			mApp->mEasyPlantingCheat = true;
			for (int y = 0; y < MAX_GRID_SIZE_Y; ++y)
			{
				for (int x = 0; x < MAX_GRID_SIZE_X; ++x)
				{
					if (StageHasRoof() && CanPlantAt(x, y, SeedType::SEED_FLOWERPOT) == PlantingReason::PLANTING_OK)
					{
						AddPlant(x, y, SeedType::SEED_FLOWERPOT, SeedType::SEED_NONE);
					}
					if (CanPlantAt(x, y, SeedType::SEED_LILYPAD) == PlantingReason::PLANTING_OK)
					{
						AddPlant(x, y, SeedType::SEED_LILYPAD, SeedType::SEED_NONE);
					}
					if (CanPlantAt(x, y, SeedType::SEED_THREEPEATER) == PlantingReason::PLANTING_OK)
					{
						AddPlant(x, y, SeedType::SEED_THREEPEATER, SeedType::SEED_NONE);
					}
				}
			}

			if (!mChallenge->UpdateZombieSpawning())
			{
				int aWavesRemaining = std::min(mNumWaves - mCurrentWave, 20);
				while (aWavesRemaining)
				{
					SpawnZombieWave();
					aWavesRemaining--;
				}
			}

			if (mApp->IsScaryPotterLevel())
			{
				for (GridItem* aGridItem : mGridItems)
				{
					if (aGridItem->mDead)
						continue;
					if (aGridItem->mGridItemType == GridItemType::GRIDITEM_SCARY_POT)
					{
						mChallenge->ScaryPotterOpenPot(aGridItem);
					}
				}
			}
		}

		return;
	}

	if (theChar == 'O')
	{
		mApp->mEasyPlantingCheat = true;
		for (int y = 0; y < MAX_GRID_SIZE_Y; y++)
		{
			for (int x = 0; x < 3; x++)
			{
				if (CanPlantAt(x, y, SeedType::SEED_FLOWERPOT) == PlantingReason::PLANTING_OK)
				{
					AddPlant(x, y, SeedType::SEED_FLOWERPOT, SeedType::SEED_NONE);
				}
			}
		}
		return;
	}

	if (theChar == '?' || theChar == '/')
	{
		if (mHugeWaveCountDown > 0)
		{
			mHugeWaveCountDown = 1;
		}
		else
		{
			mZombieCountDown = 6;
		}
		return;
	}

	if (theChar == 'b')
	{
		AddZombie(ZombieType::ZOMBIE_BUNGEE, Zombie::ZOMBIE_WAVE_DEBUG);
		return;
	}
	if (theChar == 'o')
	{
		AddZombie(ZombieType::ZOMBIE_FOOTBALL, Zombie::ZOMBIE_WAVE_DEBUG);
		return;
	}
	if (theChar == 's')
	{
		AddZombie(ZombieType::ZOMBIE_DOOR, Zombie::ZOMBIE_WAVE_DEBUG);
		return;
	}
	if (theChar == 'L')
	{
		AddZombie(ZombieType::ZOMBIE_LADDER, Zombie::ZOMBIE_WAVE_DEBUG);
		return;
	}
	if (theChar == 'y')
	{
		AddZombie(ZombieType::ZOMBIE_YETI, Zombie::ZOMBIE_WAVE_DEBUG);
		return;
	}
	if (theChar == 'a')
	{
		AddZombie(ZombieType::ZOMBIE_FLAG, Zombie::ZOMBIE_WAVE_DEBUG);
		return;
	}
	if (theChar == 'w')
	{
		AddZombie(ZombieType::ZOMBIE_NEWSPAPER, Zombie::ZOMBIE_WAVE_DEBUG);
		return;
	}
	if (theChar == 'F')
	{
		AddZombie(ZombieType::ZOMBIE_BALLOON, Zombie::ZOMBIE_WAVE_DEBUG);
		return;
	}
	if (theChar == 'n')
	{
		if (StageHasPool())
		{
			AddZombie(ZombieType::ZOMBIE_SNORKEL, Zombie::ZOMBIE_WAVE_DEBUG);
		}
	}
	if (theChar == 'c')
	{
		AddZombie(ZombieType::ZOMBIE_TRAFFIC_CONE, Zombie::ZOMBIE_WAVE_DEBUG);
		return;
	}
	if (theChar == 'm')
	{
		AddZombie(ZombieType::ZOMBIE_DANCER, Zombie::ZOMBIE_WAVE_DEBUG);
		return;
	}
	if (theChar == 'h')
	{
		AddZombie(ZombieType::ZOMBIE_PAIL, Zombie::ZOMBIE_WAVE_DEBUG);
		return;
	}
	//if (theChar == 'H'
	//{
	//	AddZombie(ZombieType::ZOMBIE_PAIL, Zombie::ZOMBIE_WAVE_DEBUG);
	//	AddZombie(ZombieType::ZOMBIE_PAIL, Zombie::ZOMBIE_WAVE_DEBUG);
	//	AddZombie(ZombieType::ZOMBIE_PAIL, Zombie::ZOMBIE_WAVE_DEBUG);
	//	AddZombie(ZombieType::ZOMBIE_PAIL, Zombie::ZOMBIE_WAVE_DEBUG);
	//	AddZombie(ZombieType::ZOMBIE_PAIL, Zombie::ZOMBIE_WAVE_DEBUG);
	//	return;
	//}
	if (theChar == 'D')
	{
		AddZombie(ZombieType::ZOMBIE_DIGGER, Zombie::ZOMBIE_WAVE_DEBUG);
		return;
	}
	if (theChar == 'p')
	{
		AddZombie(ZombieType::ZOMBIE_POLEVAULTER, Zombie::ZOMBIE_WAVE_DEBUG);
		return;
	}
	if (theChar == 'P')
	{
		AddZombie(ZombieType::ZOMBIE_POGO, Zombie::ZOMBIE_WAVE_DEBUG);
		return;
	}
	if (theChar == 'R')
	{
		if (StageHasPool())
		{
			AddZombie(ZombieType::ZOMBIE_DOLPHIN_RIDER, Zombie::ZOMBIE_WAVE_DEBUG);
		}
		return;
	}
	else if(theChar == 'j')
	{
		AddZombie(ZombieType::ZOMBIE_JACK_IN_THE_BOX, Zombie::ZOMBIE_WAVE_DEBUG);
		return;
	}
	if (theChar == 'g')
	{
		AddZombie(ZombieType::ZOMBIE_GARGANTUAR, Zombie::ZOMBIE_WAVE_DEBUG);
		return;
	}
	if (theChar == 'G')
	{
		AddZombie(ZombieType::ZOMBIE_REDEYE_GARGANTUAR, Zombie::ZOMBIE_WAVE_DEBUG);
		return;
	}
	if (theChar == 'i')
	{
		AddZombie(ZombieType::ZOMBIE_ZAMBONI, Zombie::ZOMBIE_WAVE_DEBUG);
		return;
	}
	if (theChar == 'C')
	{
		AddZombie(ZombieType::ZOMBIE_CATAPULT, Zombie::ZOMBIE_WAVE_DEBUG);
		return;
	}
	if (theChar == '1')
	{
		Plant* aPlant = GetTopPlantAt(0, 0, PlantPriority::TOPPLANT_ANY);
		if (aPlant)
		{
			aPlant->Die();
			mChallenge->ZombieAtePlant(aPlant);
			return;
		}
	}
	if (theChar == 'B')
	{
		mFogBlownCountDown = 2200;
		return;
	}
	if (theChar == 't')
	{
		if (!CanAddBobSled())
		{
			int aRow = Rand(5);
			int aPos = 400;
			if (StageHasPool())
			{
				aRow = Rand(2);
			}
			else if (StageHasRoof())
			{
				aPos = 500;
			}
			mIceTimer[aRow] = 3000;
			mIceMinX[aRow] = aPos;
		}

		AddZombie(ZombieType::ZOMBIE_BOBSLED, Zombie::ZOMBIE_WAVE_DEBUG);
		return;
	}
	if (theChar == 'r')
	{
		SpawnZombiesFromGraves();
		return;
	}
	if (theChar == '0')
	{
		AddSunMoney(100);
		mApp->PlaySample(SOUND_BUTTONCLICK);
		return;
	}
	if (theChar == '9')
	{
		AddSunMoney(999999);
		mApp->PlaySample(SOUND_BUTTONCLICK);
		return;
	}
	if (theChar == '$')
	{
		mApp->mPlayerInfo->AddCoins(100);
		mApp->PlaySample(SOUND_BUTTONCLICK);
		ShowCoinBank();
		return;
	}
	if (theChar == '-')
	{
		ChangeSunBalance(-std::min(SunBalance(), 100));
		return;
	}

	if (theChar == '%')
	{
		mApp->SwitchScreenMode(mApp->mIsWindowed, !mApp->Is3DAccelerated(), false);
	}
	if (theChar == 'M')
	{
		mApp->mMusic->mBurstOverride -= 2 - (mApp->mMusic->mBurstOverride != 1);
		return;
	}

	if (theChar == '\3' && mApp->mCtrlDown && mApp->mCheatKeys)
	{
		PvzpCrash();

		if (mHugeWaveCountDown > 0)
		{
			mHugeWaveCountDown = 1;
		}
		else
		{
			mZombieCountDown = 6;
		}
	}
}

void Board::AddSunMoney(int theAmount)
{
	ChangeSunBalance(theAmount);
	if (mSunMoney >= 8000)
		ReportAchievement::GiveAchievement(mApp, SunnyDays, true);
}

int Board::SunBalance(int theOperator) const
{
	return IsCoopHost() ? mCoopSun[theOperator] : mSunMoney;
}

void Board::ChangeSunBalance(int theAmount, int theOperator)
{
	const int next = static_cast<int>(std::min<int64_t>(
		static_cast<int64_t>(SunBalance(theOperator)) + theAmount, MAX_SUN_MONEY));
	if (IsCoopHost())
		mCoopSun[theOperator] = next;
	if (theOperator == 0)
		mSunMoney = next;
}

void Board::AddSharedSunPickup(int theAmount)
{
	if (!IsCoopHost())
	{
		AddSunMoney(theAmount);
		return;
	}
	if (theAmount <= 0)
		return;
	const int each = RelayCoop::PickupSunPerPlayer(theAmount);
	AddSunMoney(each);
	ChangeSunBalance(each, 1);
}

int Board::CountSunBeingCollected()
{
	if (IsCoopHost())
		return 0; // Cooperative pickups are credited when claimed, before the flight animation.

	int aCount = 0;
	for (Coin* aCoin : mCoins)
	{
		if (aCoin->mDead)
			continue;
		if (aCoin->mIsBeingCollected && aCoin->IsSun())
		{
			aCount += aCoin->GetSunValue();
		}
	}
	return aCount;
}

int Board::CountCoinsBeingCollected()
{
	int aCount = 0;
	for (Coin* aCoin : mCoins)
	{
		if (aCoin->mDead)
			continue;
		if (aCoin->mIsBeingCollected && aCoin->IsMoney() && !aCoin->mMoneyCredited)
		{
			aCount += aCoin->GetCoinValue(aCoin->mType);
		}
	}
	return aCount;
}

bool Board::TakeSunMoney(int theAmount, int theOperator)
{
	if (CanTakeSunMoney(theAmount, theOperator))
	{
		ChangeSunBalance(-theAmount, theOperator);
		return true;
	}

	mApp->PlaySample(Sexy::SOUND_BUZZER);
	mOutOfMoneyCounter = 70;
	return false;
}

bool Board::CanTakeSunMoney(int theAmount, int theOperator)
{
	const int reserved = mApp->mRelay ? mApp->mRelay->ReservedSun(theOperator) : 0;
	return theAmount == 0 || (theAmount > 0 && theAmount <= SunBalance(theOperator) + CountSunBeingCollected() - reserved);
}

void Board::ProcessDeleteQueue()
{
	{
		for (Plant* aPlant : mPlants)
		{
			if (aPlant->mDead)
			{
				if (aPlant->mSeedType == SEED_SOLAR_SAGE)
                    if (auto* state = SolarSageSideTable::Find(this))
                        state->casts.erase(static_cast<PlantID>(mPlants.DataArrayGetID(aPlant)));
                if (aPlant->mSeedType == SEED_SNAPDRAGON)
                    SnapdragonSideTable::Erase(this, static_cast<PlantID>(mPlants.DataArrayGetID(aPlant)));
				if (MeteorShowerSideTable::IsEligibleLobber(aPlant->mSeedType))
					MeteorShowerSideTable::ErasePlant(this, static_cast<PlantID>(mPlants.DataArrayGetID(aPlant)));
				mPlants.DataArrayFree(aPlant);
			}
		}
	}
	{
		for (Zombie* aZombie : mZombies)
		{
			if (aZombie->mDead)
			{
				const auto id = ZombieGetID(aZombie);
				PuppeteerSideTable::Erase(this, id);
				TombRaiserSideTable::Erase(this, id);
				ZombieCcImmunitySideTable::Erase(this, id);
				mIncomingRelayZombies.erase(id);
				mRelayCreditedKills.erase(id);
				EgyptSandstormSystem::Remove(*aZombie);
				mZombies.DataArrayFree(aZombie);
			}
		}
	}
	{
		for (Projectile* aProjectile : mProjectiles)
		{
			if (aProjectile->mDead)
			{
				MeteorShowerSideTable::EraseProjectile(this, static_cast<uint32_t>(mProjectiles.DataArrayGetID(aProjectile)));
				mProjectiles.DataArrayFree(aProjectile);
			}
		}
	}
	{
		for (Coin* aCoin : mCoins)
		{
			if (aCoin->mDead)
			{
				mCoins.DataArrayFree(aCoin);
			}
		}
	}
	{
		for (LawnMower* aLawnMower : mLawnMowers)
		{
			if (aLawnMower->mDead)
			{
				mLawnMowers.DataArrayFree(aLawnMower);
			}
		}
	}
	{
		for (GridItem* aGridItem : mGridItems)
		{
			if (aGridItem->mDead)
			{
				mGridItems.DataArrayFree(aGridItem);
			}
		}
	}
}

bool Board::HasConveyorBeltSeedBank() const
{
	return
		mApp->IsFinalBossLevel() ||
		mApp->IsMiniBossLevel() ||
		mApp->IsShovelLevel() ||
		mApp->IsWallnutBowlingLevel() ||
		mApp->IsLittleTroubleLevel() ||
		mApp->IsStormyNightLevel() ||
		mApp->IsBungeeBlitzLevel() ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_PORTAL_COMBAT ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_COLUMN ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_INVISIGHOUL;
}

bool Board::CanOfferBottomlessPocket()
{
	if ((!mApp->UsesRelayCombatRules() && !mApp->IsSoloHexWarehouseEligibleForCurrentLevel()) ||
		!ChooseSeedsOnCurrentLevel() ||
		mApp->IsScaryPotterLevel() || mApp->IsWhackAZombieLevel())
		return false;
	const int aBaseSlots = GetBaseNumSeedsInBank();
	return aBaseSlots > 0 && aBaseSlots < SEEDBANK_MAX;
}

bool Board::ActivateBottomlessPocket()
{
	if (mBonusSlotIndex >= 0 || !CanOfferBottomlessPocket() ||
		!mApp->GetRelayPerks().HasEffect(RelayPerkEffect::BottomlessPocket, SEED_NONE))
		return false;
	mBonusSlotIndex = GetBaseNumSeedsInBank();
	return true;
}

int Board::GetNumSeedsInBank()
{
	return mBonusSlotIndex >= 0 ? mBonusSlotIndex + 1 : GetBaseNumSeedsInBank();
}

int Board::GetBaseNumSeedsInBank()
{
	if (mApp->mAugmentTestActive || mApp->IsLanAugmentTest())
		return SEEDBANK_BASE_MAX;

	if (mApp->IsRelayRoomMatch())
	{
		if (mApp->IsRelayScoreMode() && mApp->mRelay && mApp->mRelay->GetRoom().hasStage)
			return ScoreModeRules::StageSeedSlots(mApp->mRelay->GetRoom().stage.index);
		if (mRelayStageSeedSlots > 0)
			return mRelayStageSeedSlots;
		if (mApp->mRelay && mApp->mRelay->GetRoom().hasProgress)
			return std::min(SEEDBANK_BASE_MAX, RoomInitialSeedSlots + mApp->mRelay->GetRoom().level - 1);
		return RoomLegacySeedSlots;
	}
	if (mApp->IsScaryPotterLevel())
	{
		return 1;
	}
	if (mApp->IsWhackAZombieLevel())
	{
		return 3;
	}
	if (mApp->IsChallengeWithoutSeedBank())
	{
		return 0;
	}
	if (HasConveyorBeltSeedBank())
	{
		return SEEDBANK_BASE_MAX;
	}
	if (mApp->IsSlotMachineLevel())
	{
		return 3;
	}
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ICE)
	{
		return 6;
	}
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED || mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED_TWIST)
	{
		return 0;
	}
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZOMBIQUARIUM)
	{
		return 2;
	}
	if (mApp->mGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_1 || mApp->mGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_2 ||
		mApp->mGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_3 || mApp->mGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_4)
	{
		return 3;
	}
	if (mApp->mGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_5 || mApp->mGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_6 ||
		mApp->mGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_7)
	{
		return 4;
	}
	if (mApp->mGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_8)
	{
		return 6;
	}
	if (mApp->mGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_9)
	{
		return 8;
	}
	if (mApp->mGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_ENDLESS)
	{
		return 9;
	}

	int aNumSeeds = mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_PACKET_UPGRADE] + 6;
	int aSeedsAvailable = mApp->GetSeedsAvailable();
	return std::min(aNumSeeds, aSeedsAvailable);
}

bool Board::StageIsNight()
{
	return
		mBackground == BackgroundType::BACKGROUND_2_NIGHT ||
		mBackground == BackgroundType::BACKGROUND_4_FOG ||
		mBackground == BackgroundType::BACKGROUND_6_BOSS ||
		mBackground == BackgroundType::BACKGROUND_MUSHROOM_GARDEN ||
		mBackground == BackgroundType::BACKGROUND_ZOMBIQUARIUM;
}

bool Board::StageHasGraveStones()
{
	if (mApp->IsWallnutBowlingLevel() ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_POGO_PARTY ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED_TWIST ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_PORTAL_COMBAT ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND ||
		mApp->IsIZombieLevel() ||
		mApp->IsScaryPotterLevel())
		return false;

	return mBackground == BackgroundType::BACKGROUND_2_NIGHT;
}

bool Board::StageHasRoof()
{
	return (mBackground == BackgroundType::BACKGROUND_5_ROOF || mBackground == BackgroundType::BACKGROUND_6_BOSS);
}

bool Board::StageHasPool()
{
	return (mBackground == BackgroundType::BACKGROUND_3_POOL || mBackground == BackgroundType::BACKGROUND_4_FOG);
}

bool Board::HasWaterTerrain()
{
	return StageHasPool() || (mHasWaterwayMap && std::ranges::any_of(mWaterways.rowHasPool, [](bool aPool) { return aPool; }));
}

bool Board::StageHas6Rows()
{
	return (mBackground == BackgroundType::BACKGROUND_3_POOL || mBackground == BackgroundType::BACKGROUND_4_FOG);
}

bool Board::StageHasZombieWalkInFromRight()
{
	if (mApp->IsWhackAZombieLevel() ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ICE ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN ||
		mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZOMBIQUARIUM ||
		mApp->IsFinalBossLevel() ||
		mApp->IsIZombieLevel() ||
		mApp->IsSquirrelLevel() ||
		mApp->IsScaryPotterLevel())
		return false;

	return true;
}

bool Board::StageHasFog()
{
	if (Weather::Enabled(*this)) return Weather::Current(*this) == Weather::Kind::Fog && !HasLightningNight();
	return !mApp->IsStormyNightLevel() && mApp->mGameMode != GameMode::GAMEMODE_CHALLENGE_INVISIGHOUL && mBackground == BackgroundType::BACKGROUND_4_FOG;
}

bool Board::StageIsDayWithoutPool() {
	return mBackground == BackgroundType::BACKGROUND_1_DAY;
}

bool Board::StageIsDayWithPool() {
	return mBackground == BackgroundType::BACKGROUND_3_POOL;
}

int Board::LeftFogColumn()
{
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_AIR_RAID)		return 6;
	return 4;
}
int Board::GetSeedBankHudX() const
{
	const auto layout = CoopHudView::GetLayout(*mApp, mSeedBank->mNumPackets);
	return IsCoopHost() ? layout.BankX(0) : mSeedBank->mX + layout.SoloShift();
}

int Board::GetSeedPacketPositionX(int theIndex, int thePacketCount)
{
	if (thePacketCount == 0 && IsCoopHost())
	{
		const auto layout = CoopHudView::GetLayout(*mApp, mSeedBank->mNumPackets);
		return layout.CardX(theIndex % 2, RelayCoop::SlotDisplayOrder(theIndex)) - layout.BankX(0);
	}
	if (mApp->IsSlotMachineLevel())			return theIndex * 59 + 247;
	if (HasConveyorBeltSeedBank())			return theIndex * 50 + 91;

	return SoloPacketX(theIndex, thePacketCount > 0 ? thePacketCount : mSeedBank->mNumPackets);
}

int Board::SoloPacketX(int theIndex, int aCount)
{
	if (aCount <= 7)		return theIndex * 59 + 85;
	else if (aCount == 8)	return theIndex * 54 + 81;
	else if (aCount == 9)	return theIndex * 52 + 80;
	else									return theIndex * 51 + 79;
}

int Board::GetSeedBankExtraWidth(int thePacketCount) const
{
	return SoloBankExtraWidth(thePacketCount > 0 ? thePacketCount : mSeedBank->mNumPackets);
}

int Board::SoloBankExtraWidth(int aNumPackets)
{
	if (aNumPackets > SEEDBANK_BASE_MAX)
		return 153 + 51 * (aNumPackets - SEEDBANK_BASE_MAX);
	return aNumPackets <= 6 ? 0 : aNumPackets == 7 ? 60 : aNumPackets == 8 ? 76 : aNumPackets == 9 ? 112 : 153;
}

void Board::OffsetYForPlanting(int& theY, SeedType theSeedType)
{
	theY += PlantingSeedYOffset(theSeedType);
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN && mBackground == BackgroundType::BACKGROUND_GREENHOUSE)
	{
		theY -= 25;
	}
}

int Board::PlantingSeedYOffset(SeedType theSeedType)
{
	if (Plant::IsFlying(theSeedType) || theSeedType == SEED_GRAVEBUSTER)
		return 15;
	if (theSeedType == SEED_SPIKEWEED || theSeedType == SEED_SPIKEROCK)
		return -15;
	return 0;
}

int Board::PlantingPixelToGridX(int theX, int theY, SeedType theSeedType)
{
	OffsetYForPlanting(theY, theSeedType);
	return PixelToGridX(theX, theY);
}

int Board::PlantingPixelToGridY(int theX, int theY, SeedType theSeedType)
{
	OffsetYForPlanting(theY, theSeedType);

	int aGridY = PixelToGridY(theX, theY);
	if (theSeedType == SeedType::SEED_INSTANT_COFFEE)
	{
		int aGridX = PixelToGridX(theX, theY);

		if (CoffeeTargetAt(aGridX, aGridY))
		{
			return aGridY;
		}

		int aGridYDown = PixelToGridY(theX, theY + 30);
		if (aGridYDown != aGridY)
		{
			if (CoffeeTargetAt(aGridX, aGridYDown))
			{
				return aGridYDown;
			}
		}

		int aGridYUp = PixelToGridY(theX, theY - 50);
		if (aGridYUp != aGridY)
		{
			if (CoffeeTargetAt(aGridX, aGridYUp))
			{
				return aGridYUp;
			}
		}
	}
	return aGridY;
}

int Board::PixelToGridX(int theX, int theY)
{
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
	{
		if (mBackground == BackgroundType::BACKGROUND_GREENHOUSE ||
			mBackground == BackgroundType::BACKGROUND_MUSHROOM_GARDEN ||
			mBackground == BackgroundType::BACKGROUND_ZOMBIQUARIUM)
		{
			return mApp->mZenGarden->PixelToGridX(theX, theY);
		}
	}

	if (theX < LAWN_XMIN)
		return -1;

	return std::clamp((theX - LAWN_XMIN) / LAWN_TILE_WIDTH, 0, MAX_GRID_SIZE_X - 1);
}

int Board::PixelToGridXKeepOnBoard(int theX, int theY)
{
	int aGridX = PixelToGridX(theX, theY);
	return std::max(aGridX, 0);
}

int Board::PixelToGridY(int theX, int theY)
{
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
	{
		if (mBackground == BackgroundType::BACKGROUND_GREENHOUSE ||
			mBackground == BackgroundType::BACKGROUND_MUSHROOM_GARDEN ||
			mBackground == BackgroundType::BACKGROUND_ZOMBIQUARIUM)
		{
			return mApp->mZenGarden->PixelToGridY(theX, theY);
		}
	}

	int aGridX = PixelToGridX(theX, theY);
	if (aGridX == -1 || theY < LAWN_YMIN)
		return -1;

	const bool aRoof = StageHasRoof();
	const bool aPool = StageHasPool();
	return LawnEnvironment::GridRowAt(theY, aGridX, aPool, aRoof);
}

int Board::PixelToGridYKeepOnBoard(int theX, int theY)
{
	int aGridY = PixelToGridY(std::max(theX, 80), theY);
	return std::max(aGridY, 0);
}

int Board::GridToPixelX(int theGridX, int theGridY)
{
	PVZP_ASSERT(theGridX >= 0 && theGridX < MAX_GRID_SIZE_X);
	PVZP_ASSERT(theGridY >= 0 && theGridY < MAX_GRID_SIZE_Y);
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
	{
		if (mBackground == BackgroundType::BACKGROUND_GREENHOUSE ||
			mBackground == BackgroundType::BACKGROUND_MUSHROOM_GARDEN ||
			mBackground == BackgroundType::BACKGROUND_ZOMBIQUARIUM)
		{
			return mApp->mZenGarden->GridToPixelX(theGridX, theGridY);
		}
	}

	return theGridX * LAWN_TILE_WIDTH + LAWN_XMIN;
}

float Board::GetPosYBasedOnRow(float thePosX, int theRow)
{
	if (StageHasRoof())
	{
		float aSlopeOffset = 0.0f;
		if (thePosX < 440.0f)
		{
			aSlopeOffset = (440.0f - thePosX) * 0.25f;
		}

		return GridToPixelY(8, theRow) + aSlopeOffset;
	}

	return GridToPixelY(0, theRow);
}

int Board::GridToPixelY(int theGridX, int theGridY)
{
	PVZP_ASSERT(theGridX >= 0 && theGridX < MAX_GRID_SIZE_X);
	PVZP_ASSERT(theGridY >= 0 && theGridY < MAX_GRID_SIZE_Y);
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
	{
		if (mBackground == BackgroundType::BACKGROUND_GREENHOUSE ||
			mBackground == BackgroundType::BACKGROUND_MUSHROOM_GARDEN ||
			mBackground == BackgroundType::BACKGROUND_ZOMBIQUARIUM)
		{
			return mApp->mZenGarden->GridToPixelY(theGridX, theGridY);
		}
	}

	int aY = LawnEnvironment::GridDrawY(theGridX, theGridY, StageHasPool(), StageHasRoof());

	if (theGridX != -1 && mGridSquareType[theGridX][theGridY] == GridSquareType::GRIDSQUARE_HIGH_GROUND)
	{
		aY -= HIGH_GROUND_HEIGHT;
	}

	return aY;
}

ZombieID Board::ZombieGetID(Zombie* theZombie)
{
	return static_cast<ZombieID>(mZombies.DataArrayGetID(theZombie));
}

std::vector<ZombieID> Board::SnapshotZombieIds()
{
	std::vector<ZombieID> aTargetIds;
	aTargetIds.reserve(mZombies.mSize);
	for (Zombie* aZombie : mZombies)
	{
		if (!aZombie->mDead)
			aTargetIds.push_back(ZombieGetID(aZombie));
	}
	return aTargetIds;
}

Zombie* Board::ZombieGet(ZombieID theZombieID)
{
	return mZombies.DataArrayGet(static_cast<unsigned int>(theZombieID));
}

Zombie* Board::ZombieTryToGet(ZombieID theZombieID)
{
	return mZombies.DataArrayTryToGet(static_cast<unsigned int>(theZombieID));
}

int GetRectOverlap(const Rect& rect1, const Rect& rect2)
{
	return std::min(rect1.mX + rect1.mWidth, rect2.mX + rect2.mWidth) -
		std::max(rect1.mX, rect2.mX);
}

bool GetCircleRectOverlap(int theCircleX, int theCircleY, double theRadius, const Rect& theRect)
{
	int aNearX = std::clamp(theCircleX, theRect.mX, theRect.mX + theRect.mWidth);
	int aNearY = std::clamp(theCircleY, theRect.mY, theRect.mY + theRect.mHeight);
	int dx = theCircleX - aNearX;
	int dy = theCircleY - aNearY;
	return dx * dx + dy * dy <= theRadius * theRadius;
}

static std::vector<Plant*> CollectOuterPlantTargets(Board& theBoard, const std::vector<Plant*>& theHits)
{
	std::vector<Plant*> aTargets;
	for (Plant* aPlant : theHits)
	{
		Plant* aPumpkin = theBoard.LivePumpkinAt(aPlant->mPlantCol, aPlant->mRow);
		Plant* aTarget = aPumpkin ? aPumpkin : aPlant;
		if (std::ranges::find(aTargets, aTarget) == aTargets.end())
			aTargets.push_back(aTarget);
	}
	return aTargets;
}

static void ResolvePlantBlast(Board& theBoard, const std::vector<Plant*>& theHits, Zombie* theAttacker)
{
	for (Plant* aPlant : CollectOuterPlantTargets(theBoard, theHits))
	{
		if (aPlant->mDead)
			continue;
		if (aPlant->HasArmor())
			aPlant->BreakArmor(theAttacker);
		else
		{
			theBoard.mPlantsEaten++;
			if (theAttacker)
				aPlant->RefundDestroyedPlantSun(theAttacker);
			aPlant->Die();
		}
	}
}

void Board::KillAllPlantsInRadius(int theX, int theY, int theRadius, Zombie* theAttacker, int theDamage)
{
	std::vector<Plant*> aHits;
	for (Plant* aPlant : mPlants)
		if (!aPlant->mDead && !aPlant->IsSquashInvulnerable() && GetCircleRectOverlap(theX, theY, theRadius, aPlant->GetPlantRect()))
			aHits.push_back(aPlant);
	if (theDamage > 0)
	{
		for (Plant* aPlant : CollectOuterPlantTargets(*this, aHits))
			if (!aPlant->mDead)
				aPlant->TakeDamage(theDamage, theAttacker);
	}
	else
		ResolvePlantBlast(*this, aHits, theAttacker);
}

void Board::KillAllPlantsInRow(int theRow, Zombie* theAttacker)
{
	std::vector<Plant*> aHits;
	for (Plant* aPlant : mPlants)
		if (aPlant->mRow == theRow && !aPlant->NotOnGround())
			aHits.push_back(aPlant);
	ResolvePlantBlast(*this, aHits, theAttacker);
}

void Board::SquishPlantsInTiles(const Rect& theTiles, Zombie* theAttacker)
{
	std::vector<Plant*> aHits;
	for (Plant* aPlant : mPlants)
	{
		if (!aPlant->mDead && aPlant->mPlantCol >= theTiles.mX && aPlant->mPlantCol < theTiles.mX + theTiles.mWidth &&
			aPlant->mRow >= theTiles.mY && aPlant->mRow < theTiles.mY + theTiles.mHeight)
			aHits.push_back(aPlant);
	}
	for (Plant* aPlant : CollectOuterPlantTargets(*this, aHits))
	{
		if (aPlant->mSeedType == SeedType::SEED_PUMPKINSHELL && aPlant->HasArmor())
			aPlant->BreakArmor(theAttacker);
		else
			aPlant->Squish(theAttacker);
	}
}
unsigned int Board::SeedNotRecommendedForLevel(SeedType theSeedType)
{
	unsigned int aNotRec = 0;
	if (Plant::IsNocturnal(theSeedType) && !StageIsNight())
	{
		SetBit(aNotRec, NotRecommend::NOT_RECOMMENDED_NOCTURNAL, true);
	}
	if (theSeedType == SeedType::SEED_GRAVEBUSTER && !StageHasGraveStones() &&
		!EgyptGravestoneSystem::IsActiveOnBoard(*this))
	{
		SetBit(aNotRec, NotRecommend::NOT_RECOMMENDED_NEEDS_GRAVES, true);
	}
	if (theSeedType == SeedType::SEED_PLANTERN && !StageHasFog() && !ActivePlantStarEffects(theSeedType).planternWarmAura)
	{
		SetBit(aNotRec, NotRecommend::NOT_RECOMMENDED_NEEDS_FOG, true);
	}
	if (theSeedType == SeedType::SEED_FLOWERPOT && !StageHasRoof())
	{
		SetBit(aNotRec, NotRecommend::NOT_RECOMMENDED_NEEDS_ROOF, true);
	}
	if (StageHasRoof() && (theSeedType == SeedType::SEED_SPIKEWEED || theSeedType == SeedType::SEED_SPIKEROCK))
	{
		SetBit(aNotRec, NotRecommend::NOT_RECOMMENDED_ON_ROOF, true);
	}
	if (!HasWaterTerrain() && Plant::IsAquatic(theSeedType) && theSeedType != SEED_CATTAIL)
	{
		SetBit(aNotRec, NotRecommend::NOT_RECOMMENDED_NEEDS_POOL, true);
	}
	return aNotRec;
}

int Board::CountCoinByType(CoinType theCoinType)
{
	int aCount = 0;

	for (Coin* aCoin : mCoins)
	{
		if (aCoin->mDead)
			continue;
		if (aCoin->mType == theCoinType)
		{
			aCount++;
		}
	}

	return aCount;
}

int Board::GetGraveStoneCount()
{
	int aCount = 0;

	for (GridItem* aGridItem : mGridItems)
	{
		if (aGridItem->mDead)
			continue;
		if (aGridItem->mGridItemType == GridItemType::GRIDITEM_GRAVESTONE)
		{
			aCount++;
		}
	}

	return aCount;
}

void Board::DropLootPiece(int thePosX, int thePosY, int theDropFactor)
{
	if (IsAugmentTestLootBlocked())
		return;
	if (mApp->IsFirstTimeAdventureMode())
	{
		if (mLevel == 22 && mCurrentWave > 5 && !mApp->mPlayerInfo->mHasUnlockedMinigames && CountCoinByType(CoinType::COIN_PRESENT_MINIGAMES) == 0)
		{
			mApp->PlayFoley(FoleyType::FOLEY_ART_CHALLENGE);
			AddCoin(thePosX, thePosY, CoinType::COIN_PRESENT_MINIGAMES, CoinMotion::COIN_MOTION_COIN);
			return;
		}
		if (mLevel == 36 && mCurrentWave > 5 && !mApp->mPlayerInfo->mHasUnlockedPuzzleMode && CountCoinByType(CoinType::COIN_PRESENT_PUZZLE_MODE) == 0)
		{
			mApp->PlayFoley(FoleyType::FOLEY_ART_CHALLENGE);
			AddCoin(thePosX, thePosY, CoinType::COIN_PRESENT_PUZZLE_MODE, CoinMotion::COIN_MOTION_COIN);
			return;
		}
	}

	int aDropHit = Rand(30000);
	if (mApp->IsFirstTimeAdventureMode() && mLevel == 11 && !mDroppedFirstCoin && mCurrentWave > 5)
	{
		aDropHit = 1000;
	}
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_COLUMN || HasColumnMutator())
	{
		aDropHit *= 5;
	}

	if (mApp->IsWhackAZombieLevel())
	{
		int aSunChanceMin = 2500;
		int aSunChanceMax = mSunMoney > 500 ? 2800 : mSunMoney > 350 ? 3100 : mSunMoney > 200 ? 3700 : 5000;
		if (aDropHit >= aSunChanceMin * theDropFactor && aDropHit <= aSunChanceMax * theDropFactor)
		{
			mApp->PlayFoley(FoleyType::FOLEY_SPAWN_SUN);
			AddCoin(thePosX - 20, thePosY, CoinType::COIN_SUN, CoinMotion::COIN_MOTION_COIN);
			AddCoin(thePosX - 40, thePosY, CoinType::COIN_SUN, CoinMotion::COIN_MOTION_COIN);
			AddCoin(thePosX - 60, thePosY, CoinType::COIN_SUN, CoinMotion::COIN_MOTION_COIN);
			return;
		}
	}

	const bool aScoreMode = IsRelayScoreMode();
	// Score mode keeps dropping coins through the P4 endless rush.
	if (mTotalSpawnedWaves > 70 && !aScoreMode)
		return;

	const auto aScoreCoinCfg = aScoreMode ? ScoreModeRules::CoinDrop() : ScoreModeRules::CoinDropConfig{};
	const bool aScoreCoins = aScoreMode && aScoreCoinCfg.enabled;
	const int aRateHundredths = !aScoreCoins ? 100 :
		IsRelayScoreEndless() ? aScoreCoinCfg.p4RateHundredths : aScoreCoinCfg.p1ToP3RateHundredths;
	const auto aThreshold = [theDropFactor, aRateHundredths](int theBase) {
		return RelayCoinRules::ScaledDropThreshold(theBase, theDropFactor, aRateHundredths);
	};

	int aPottedPlantChance;
	if (mApp->IsRelayRoomMatch() || !mApp->mZenGarden->CanDropPottedPlantLoot())
	{
		aPottedPlantChance = 0;
	}
	else if (mApp->IsAdventureMode() && !mApp->IsFirstTimeAdventureMode())
	{
		aPottedPlantChance = 24;
	}
	else
	{
		aPottedPlantChance = mApp->IsSurvivalEndless(mApp->mGameMode) ? 3 : 12;
	}

	int aChocolateChance = aPottedPlantChance;
	if (!mApp->IsRelayRoomMatch() && mApp->mZenGarden->CanDropChocolate())
	{
		if (mApp->IsAdventureMode() && !mApp->IsFirstTimeAdventureMode())
		{
			aChocolateChance = aPottedPlantChance + 72;
		}
		else
		{
			aChocolateChance = aPottedPlantChance + (mApp->IsSurvivalEndless(mApp->mGameMode) ? 9 : 36);
		}
	}

	int aDiamondChance = aChocolateChance + 14;
	int aGoldChance = aChocolateChance + 250;
	int aSilverChance = aChocolateChance + 2500;

	CoinType aCoinType;
	if (aDropHit < aThreshold(aPottedPlantChance))
	{
		aCoinType = CoinType::COIN_PRESENT_PLANT;
	}
	else if (aDropHit < aThreshold(aChocolateChance))
	{
		aCoinType = CoinType::COIN_CHOCOLATE;
	}
	else if (aDropHit < aThreshold(aDiamondChance))
	{
		// Online rooms ignore the local profile's slot purchases so every seat rolls the same diamond.
		aCoinType = (mApp->IsRelayRoomMatch() || aScoreMode ||
			mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_PACKET_UPGRADE] >= 1) ? CoinType::COIN_DIAMOND : CoinType::COIN_GOLD;
	}
	else if (aDropHit < aThreshold(aGoldChance))
	{
		aCoinType = CoinType::COIN_GOLD;
	}
	else if (aDropHit < aThreshold(aSilverChance))
	{
		aCoinType = CoinType::COIN_SILVER;
	}
	else return;

	if (aScoreCoins && aCoinType == CoinType::COIN_SILVER && Rand(100) < aScoreCoinCfg.silverToGoldUpgradePercent)
		aCoinType = CoinType::COIN_GOLD;
	if (aScoreCoins && Coin::IsMoney(aCoinType) && !CanSpawnScoreModeCoin(aScoreCoinCfg.maxGroundCoinsSoftCap))
		return;

	if (mApp->IsWallnutBowlingLevel() && Coin::IsMoney(aCoinType))
		return;

	if (mApp->IsFirstTimeAdventureMode() && mLevel == 11)
	{
		int aMoney = Coin::GetCoinValue(CoinType::COIN_GOLD) * mLawnMowers.mSize;
		int aCost = StoreScreen::GetItemCost(StoreItem::STORE_ITEM_PACKET_UPGRADE);
		aMoney += mApp->mPlayerInfo->mCoins + CountCoinsBeingCollected();
		if (Coin::GetCoinValue(aCoinType) + aMoney >= aCost)
		{
			return;
		}
	}

	mApp->PlayFoley(FoleyType::FOLEY_SPAWN_SUN);
	AddCoin(thePosX - 40, thePosY, aCoinType, CoinMotion::COIN_MOTION_COIN);
	mDroppedFirstCoin = true;
}

bool Board::CanDropLoot()
{
	return !mApp->IsRelayRoomMatch() && !IsAugmentTestLootBlocked() && !mCutScene->ShouldRunUpsellBoard() &&
		(!mApp->IsFirstTimeAdventureMode() || mLevel >= 11);
}

bool Board::CanSpawnScoreModeCoin(int theSoftCap)
{
	if (!mCoins.HasCapacity())
		return false;
	int aGroundCoins = 0;
	for (Coin* aCoin : mCoins)
	{
		if (!aCoin->mDead && !aCoin->mIsBeingCollected && aCoin->IsMoney())
			++aGroundCoins;
	}
	return RelayCoinRules::CanSpawnGroundCoin(aGroundCoins, theSoftCap);
}

void Board::DropScoreModeBonusLoot(int thePosX, int thePosY, int theCost)
{
	if (!IsRelayScoreMode() || IsAugmentTestLootBlocked())
		return;
	const auto aCfg = ScoreModeRules::CoinDrop();
	if (!aCfg.enabled)
		return;
	const auto aLoot = RelayCoinRules::ScoreModeExtraLoot(theCost, aCfg.eliteMinCost, aCfg.eliteExtraGoldChancePercent,
		aCfg.gargMinCost, aCfg.gargExtraGoldCount, aCfg.gargExtraDiamondChancePercent);
	int aGold = aLoot.extraGold;
	if (aLoot.eliteGoldChancePercent > 0 && Rand(100) < aLoot.eliteGoldChancePercent)
		++aGold;
	const bool aDiamond = aLoot.diamondChancePercent > 0 && Rand(100) < aLoot.diamondChancePercent;
	bool aSpawned = false;
	for (int i = 0; i < aGold; ++i)
	{
		if (!CanSpawnScoreModeCoin(aCfg.maxGroundCoinsSoftCap))
			break;
		aSpawned |= AddCoin(thePosX - 30 + i * 15, thePosY, CoinType::COIN_GOLD, CoinMotion::COIN_MOTION_COIN) != nullptr;
	}
	if (aDiamond && CanSpawnScoreModeCoin(aCfg.maxGroundCoinsSoftCap))
		aSpawned |= AddCoin(thePosX - 10, thePosY - 10, CoinType::COIN_DIAMOND, CoinMotion::COIN_MOTION_COIN) != nullptr;
	if (aSpawned)
		mApp->PlayFoley(FoleyType::FOLEY_SPAWN_SUN);
}

bool Board::BungeeIsTargetingCell(int theGridX, int theGridY)
{
	for (Zombie* aZombie : mZombies)
	{
		if (aZombie->mDead)
			continue;
		const bool aTargeting = aZombie->IsPayloadBungee()
			? aZombie->HasPendingBungeePayload()
			: (!aZombie->IsDeadOrDying() && aZombie->mZombieType == ZombieType::ZOMBIE_BUNGEE);
		if (aTargeting && aZombie->mRow == theGridY && aZombie->mTargetCol == theGridX)
		{
			return true;
		}
	}
	return false;
}

Zombie* Board::GetBossZombie()
{
	for (Zombie* aZombie : mZombies)
	{
		if (aZombie->mDead)
			continue;
		if (aZombie->mZombieType == ZombieType::ZOMBIE_BOSS)
		{
			return aZombie;
		}
	}
	return nullptr;
}

Plant* Board::FindUmbrellaPlant(int theGridX, int theGridY)
{
	for (Plant* plant : mPlants)
		if (UmbrellaWear::Available(*this, plant) &&
			GridInRange(theGridX, theGridY, plant->mPlantCol, plant->mRow, 1, 1))
			return plant;
	return nullptr;
}

bool Board::HandleUmbrellaTorchIntercept(Plant* umbrella)
{
	return UmbrellaWear::InterceptTorch(*this, umbrella);
}

bool Board::HandleUmbrellaTombBoneIntercept(Plant* umbrella)
{
	return UmbrellaWear::InterceptTombBone(*this, umbrella);
}

void Board::DoFwoosh(int theRow)
{
	int aRenderOrder = MakeRenderOrder(RenderLayer::RENDER_LAYER_PARTICLE, theRow, 1);
	for (int i = 0; i < 12; i++)
	{
		Reanimation* aOriReanim = mApp->ReanimationTryToGet(mFwooshID[theRow][i]);
		if (aOriReanim)
		{
			aOriReanim->ReanimationDie();
		}

		float aPosX = 750.0f * i / 11.0f + 10.0f;
		float aPosY = GetPosYBasedOnRow(aPosX + 10.0f, theRow) - 10.0f;
		Reanimation* aFwoosh = mApp->AddReanimation(aPosX, aPosY, aRenderOrder, ReanimationType::REANIM_JALAPENO_FIRE);
		if (!aFwoosh)
			continue;
		aFwoosh->SetFramesForLayer("anim_flame");
		aFwoosh->mLoopType = ReanimLoopType::REANIM_LOOP_FULL_LAST_FRAME;
		aFwoosh->mAnimRate *= RandRangeFloat(0.7f, 1.3f);

		float aScale = RandRangeFloat(0.9f, 1.1f);
		float aFlip = Rand(2) ? 1.0f : -1.0f;
		aFwoosh->OverrideScale(aScale * aFlip, 1);

		mFwooshID[theRow][i] = mApp->ReanimationGetID(aFwoosh);
	}
	mFwooshCountDown = 100;
}

void Board::BurnJalapenoColumn(int theCol, int theSourceRow)
{
	for (int aRow = 0; aRow < MAX_GRID_SIZE_Y; ++aRow)
	{
		if (!RowCanHaveZombies(aRow) || aRow == theSourceRow)
			continue;
		if (IsIceAt(theCol, aRow))
			mMeltedIceColumns[aRow] |= 1 << theCol;
		const int aX = GridToPixelX(theCol, aRow) + 24;
		const int aY = GridToPixelY(theCol, aRow) - 10;
		const int aLayer = MakeRenderOrder(RenderLayer::RENDER_LAYER_PARTICLE, aRow, 1);
		if (Reanimation* aFlame = mApp->AddReanimation(aX, aY, aLayer, ReanimationType::REANIM_JALAPENO_FIRE))
		{
			aFlame->SetFramesForLayer("anim_flame");
			aFlame->mLoopType = ReanimLoopType::REANIM_PLAY_ONCE_FULL_LAST_FRAME;
		}
	}
}

void Board::UpdateFwoosh()
{
	if (mFwooshCountDown == 0)
		return;

	int aFwooshRemaining = PvzpAnimateCurve(50, 0, --mFwooshCountDown, 12, 0, PvzpCurves::CURVE_LINEAR);
	for (int aRow = 0; aRow < MAX_GRID_SIZE_Y; aRow++)
	{
		for (int i = 0; i < 12 - aFwooshRemaining; i++)
		{
			Reanimation* aFwoosh = mApp->ReanimationTryToGet(mFwooshID[aRow][i]);
			if (aFwoosh)
			{
				aFwoosh->SetFramesForLayer("anim_done");
				aFwoosh->mAnimRate = 15;
				aFwoosh->mLoopType = ReanimLoopType::REANIM_PLAY_ONCE_FULL_LAST_FRAME;
			}
			mFwooshID[aRow][i] = ReanimationID::REANIMATIONID_NULL;
		}
	}
}

void Board::UpdateGridItems()
{
	for (GridItem* aGridItem : mGridItems)
	{
		if (aGridItem->mDead)
			continue;
		if (aGridItem->mGridItemType == GridItemType::GRIDITEM_GRAVESTONE && aGridItem->mGridItemCounter < 100 &&
			(mEnableGraveStones || (aGridItem->IsDestructibleGraveStone() && mApp->mGameScene == GameScenes::SCENE_PLAYING)))
		{
			aGridItem->mGridItemCounter++;
			if (aGridItem->IsDestructibleGraveStone() && aGridItem->mGridItemCounter == 1 && mApp && gParticleDefArray)
			{
				aGridItem->AddGraveStoneParticles();
			}
		}

		if (aGridItem->mGridItemType == GridItemType::GRIDITEM_CRATER && mApp->mGameScene == GameScenes::SCENE_PLAYING)
		{
			if (aGridItem->mGridItemCounter > 0)
			{
				aGridItem->mGridItemCounter--;
			}
			if (aGridItem->mGridItemCounter == 0)
			{
				aGridItem->GridItemDie();
			}
		}
		aGridItem->Update();
	}
}

bool Board::PlantingRequirementsMet(SeedType theSeedType)
{
	if (mApp->UsesRelayCombatRules() && Plant::IsUpgrade(theSeedType))
		return true;
	switch (theSeedType)
	{
	case SeedType::SEED_GOLD_MAGNET:		return CountPlantByType(SeedType::SEED_MAGNETSHROOM);
	default:								return true;
	}
}

int Board::KillAllZombiesInRadius(int theRow, int theX, int theY, int theRadius, int theRowRange, bool theBurn, int theDamageRangeFlags, int theBaseDamage, SeedType theSource, double theIndependentMultiplier, int theExtraPercent, int theStarLevelOverride, DamageTag theDamageTag, int theBurnBuildupPercent, int theSourcePlantId, const Projectile* theProjectile, int theOwnerPlayerId)
{
	int aKilledZombies = 0;
	unsigned int aDamageFlags = (theSource == SEED_COBCANNON || (theProjectile && theProjectile->mProjectileType == ProjectileType::PROJECTILE_COBBIG))
		? (1U << DamageFlags::DAMAGE_DOESNT_LEAVE_BODY) | (1U << DamageFlags::DAMAGE_BYPASSES_SHIELD) | (1U << DamageFlags::DAMAGE_BYPASSES_HELM)
		: 18U;
	SetBit(aDamageFlags, DAMAGE_AREA_OR_PIERCING, true);
	SetBit(aDamageFlags, DAMAGE_HITS_POPPING_JACK, true);
	SetBit(aDamageFlags, DAMAGE_EXPLOSION, true);
	if (theSourcePlantId != -1)
		SetBit(aDamageFlags, static_cast<int>(DamageFlags::DAMAGE_PLANT_ATTACK), true);
	if (theSourcePlantId != -1 || theSource == SEED_COBCANNON)
		SetBit(aDamageFlags, static_cast<int>(DamageFlags::DAMAGE_CAN_PLANT_CRIT), true);
	const Plant* aSourcePlant = theSourcePlantId == -1 ? nullptr :
		mPlants.DataArrayTryToGet(static_cast<unsigned>(theSourcePlantId));
	const int64_t aSourceBonus = theProjectile && theProjectile->mSourceStatsCaptured
		? theProjectile->mSourceDamageBonusPercent + StarDamagePercent(theSource, theStarLevelOverride) + theExtraPercent
		: theSource != SEED_NONE ? PlantDamageBonusPercent(theSource, theStarLevelOverride) + theExtraPercent +
			(aSourcePlant ? aSourcePlant->ChosenBonusAdjustment() : 0) : 0;
	const int anOwner = theProjectile ? theProjectile->mSourceSeat : theOwnerPlayerId;
	const auto* aCrit = theProjectile ? theProjectile->GetDamageCritSnapshot() : nullptr;
	// A broken blind box can allocate a new zombie while this attack resolves.
	std::vector<ZombieID> aTargetIds;
	for (Zombie* aZombie : mZombies)
	{
		if (aZombie->mDead || !(aZombie->EffectedByDamage(theDamageRangeFlags) ||
			(theSource != SEED_NONE && aZombie->CanHitVaseDrop(theDamageRangeFlags))))
			continue;
		const int aRowDist = aZombie->mZombieType == ZombieType::ZOMBIE_BOSS ? 0 : aZombie->mRow - theRow;
		if (std::abs(aRowDist) <= theRowRange && GetCircleRectOverlap(theX, theY, theRadius, aZombie->GetZombieRect()))
			aTargetIds.push_back(ZombieGetID(aZombie));
	}
	int aGridX = PixelToGridXKeepOnBoard(theX, theY);
	int aGridY = PixelToGridYKeepOnBoard(theX, theY);
	for (GridItem* aGridItem : mGridItems)
	{
		if (aGridItem->mDead)
			continue;
		if (aGridItem->mGridItemType == GridItemType::GRIDITEM_LADDER)
		{
			if (GridInRange(aGridItem->mGridX, aGridItem->mGridY, aGridX, aGridY, theRowRange, theRowRange))
			{
				aGridItem->GridItemDie();
			}
		}
		else if (theSource != SEED_NONE && aGridItem->IsDestructibleObstacleActive())
		{
			if (std::abs(aGridItem->mGridY - theRow) <= theRowRange &&
				GetCircleRectOverlap(theX, theY, theRadius, GetDestructibleGridItemRect(aGridItem)))
			{
				const int aDamage = AttributeResolution::ResolveAdditiveValue(theBaseDamage, 0.0,
					static_cast<double>(aSourceBonus) / 100.0,
					theIndependentMultiplier * SunflowerTrophyDamageMultiplier());
				DamageDestructibleGridItem(aGridItem, aDamage, aDamageFlags, theDamageTag, false, true);
			}
		}
	}

	for (const ZombieID anId : aTargetIds)
	{
		Zombie* aZombie = ZombieTryToGet(anId);
		if (!aZombie || aZombie->mDead)
			continue;
		// Keep the caster's bonus fixed for the cast, even if a kill raises its rank.
		const int aDamage = theSource != SEED_NONE
			? AttributeResolution::ResolveAdditiveValue(theBaseDamage, 0.0,
				(aSourceBonus + PlantTargetDamageBonusPercent(aZombie, aDamageFlags)) / 100.0,
				theIndependentMultiplier * SunflowerTrophyDamageMultiplier())
			: theBaseDamage;
		if (theBurn)
			aZombie->ApplyBurn(aDamage, theSource, theDamageTag, aDamageFlags, theBurnBuildupPercent, anOwner, theSourcePlantId, aCrit, theProjectile);
		else
			aZombie->TakeDamage(aDamage, aDamageFlags, theSource, theDamageTag, anOwner, 0, 0, -1,
				theBurnBuildupPercent, false, theSourcePlantId, 0, false, aCrit, theProjectile);
		if (!aZombie->IsVaseDropTarget())
			aKilledZombies++;
	}

	return aKilledZombies;
}

bool Board::SupportsArmorRelayAndEggs() const
{
	return mApp && (mApp->IsRelayRoomMatch() || mApp->mAugmentTestActive);
}

int Board::ScaledGroundArmorMaxHealth(int theBaseHp) const
{
	if (theBaseHp <= 0)
		return 0;
	const PersonalCorruption aPc = mApp && mApp->mAugmentTestActive
		? mApp->mAugmentTest.BuildPersonalCorruption()
		: (mApp && mApp->IsRelayRoomMatch() && mApp->mRelay ? mApp->mRelay->GetRoom().SelfPersonalCorruption() : PersonalCorruption{});
	const double aBonus = static_cast<double>(aPc.armorBonusPct) / 100.0;
	int aMaxHp = aBonus > 0.0 ? AttributeResolution::ResolveAdditiveValue(theBaseHp, 0, aBonus) : theBaseHp;
	if (HasColumnMutator())
	{
		const double aMult = ActiveGameConfig::Number("stage_mutators.column_like_you_see_em.armorHealthMultiplier", 0.55, 0.05, 5.0);
		aMaxHp = std::max(1, AttributeResolution::ApplyIndependentMultiplier(aMaxHp, aMult));
	}
	return std::max(1, aMaxHp);
}

GridItem* Board::GetActiveGroundArmorAt(int theCol, int theRow) const
{
	for (GridItem* aItem : mGridItems)
	{
		if (aItem && aItem->IsGroundArmorActive() && aItem->mGridX == theCol && aItem->mGridY == theRow)
			return aItem;
	}
	return nullptr;
}

GridItem* Board::GetActiveDestructibleGridItemAt(int theCol, int theRow) const
{
	for (GridItem* aItem : mGridItems)
	{
		if (aItem && aItem->IsDestructibleObstacleActive() && aItem->mGridX == theCol && aItem->mGridY == theRow)
			return aItem;
	}
	return nullptr;
}

Rect Board::GetGroundArmorRect(int theCol, int theRow)
{
	return Rect(GridToPixelX(theCol, theRow) + 10, GridToPixelY(theCol, theRow) + 20, 60, 70);
}

Rect Board::GetDestructibleGridItemRect(const GridItem* theItem)
{
	if (!theItem)
		return Rect(0, 0, 0, 0);
	if (theItem->mGridItemType == GridItemType::GRIDITEM_GRAVESTONE)
		return Rect(GridToPixelX(theItem->mGridX, theItem->mGridY) + 8, GridToPixelY(theItem->mGridX, theItem->mGridY) + 12, 64, 80);
	return GetGroundArmorRect(theItem->mGridX, theItem->mGridY);
}

int Board::CountSpawnableGraveStones() const
{
	int aCount = 0;
	for (GridItem* aItem : mGridItems)
	{
		if (aItem && !aItem->mDead && aItem->mGridItemType == GridItemType::GRIDITEM_GRAVESTONE &&
			!aItem->IsNoSpawnGraveStone())
		{
			++aCount;
		}
	}
	return aCount;
}

void Board::SpawnGroundArmorSinking(int theCol, int theRow, const GroundArmorData& theVisualData)
{
	GridItem* aItem = mGridItems.TryAlloc();
	if (!aItem)
		return;
	aItem->mGridItemType = GridItemType::GRIDITEM_GROUND_ARMOR;
	aItem->mGridX = theCol;
	aItem->mGridY = theRow;
	aItem->mPosX = static_cast<float>(GridToPixelX(theCol, theRow));
	aItem->mPosY = static_cast<float>(GridToPixelY(theCol, theRow));
	aItem->mRenderOrder = MakeRenderOrder(RenderLayer::RENDER_LAYER_GRAVE_STONE, theRow, 2);
	aItem->mGroundArmor = theVisualData;
	aItem->mGroundArmor.mIsSinking = 1;
	aItem->mGroundArmor.mSinkTicks = 0;
	aItem->mGroundArmor.mHitFlashTicks = 0;

	const float aCenterX = aItem->mPosX + 40.0f;
	const float aCenterY = aItem->mPosY + 54.0f;
	if (mApp && gReanimatorDefArray)
	{
		if (Reanimation* aSplash = mApp->AddReanimation(aCenterX - 30.0f, aCenterY - 25.0f, aItem->mRenderOrder + 1, ReanimationType::REANIM_SPLASH))
		{
			aSplash->OverrideScale(0.65f, 0.65f);
			aSplash->mLoopType = ReanimLoopType::REANIM_PLAY_ONCE;
		}
	}
	if (mApp && gParticleDefArray)
		mApp->AddPvzpParticle(aCenterX, aCenterY, aItem->mRenderOrder + 1, ParticleEffect::PARTICLE_POOL_SPLASH);
	if (mApp)
		mApp->PlayFoley(FoleyType::FOLEY_ZOMBIESPLASH);
}

bool Board::PlaceGroundArmorPiece(int theDeathCol, int theDeathRow, HelmType theHelm, ShieldType theShield, int theMaxHp, int theCurrentHp)
{
	if (theMaxHp <= 0 || (theHelm == HELMTYPE_NONE && theShield == SHIELDTYPE_NONE))
		return false;
	const int aMaxRows = StageHas6Rows() ? 6 : 5;
	constexpr std::array<std::pair<int, int>, 9> kSearchOrder{{
		{0, 0}, {1, 0}, {-1, 0}, {0, -1}, {0, 1}, {1, -1}, {1, 1}, {-1, -1}, {-1, 1}
	}};
	for (const auto& [dx, dy] : kSearchOrder)
	{
		const int aCol = theDeathCol + dx;
		const int aRow = theDeathRow + dy;
		if (aCol < 0 || aCol >= MAX_GRID_SIZE_X || aRow < 0 || aRow >= aMaxRows)
			continue;
		if (IsPoolSquare(aCol, aRow))
			continue;
		const GridSquareType aSquare = mGridSquareType[aCol][aRow];
		if (aSquare == GridSquareType::GRIDSQUARE_DIRT || aSquare == GridSquareType::GRIDSQUARE_NONE)
			continue;
		PlantsOnLawn aPlants{};
		GetPlantsOnLawn(aCol, aRow, &aPlants);
		if (aPlants.mUnderPlant || aPlants.mPumpkinPlant || aPlants.mFlyingPlant || aPlants.mNormalPlant)
			continue;
		if (GetGridItemAt(GridItemType::GRIDITEM_VASE_DROP, aCol, aRow))
			continue;
		if (GetGraveStoneAt(aCol, aRow))
			continue;

		GridItem* aExisting = GetActiveGroundArmorAt(aCol, aRow);
		if (aExisting)
		{
			if (theHelm != HELMTYPE_NONE ? aExisting->AddGroundArmorHelm(theHelm, theMaxHp, theCurrentHp) : aExisting->AddGroundArmorShield(theShield, theMaxHp, theCurrentHp))
				return true;
			continue;
		}
		GridItem* aItem = mGridItems.TryAlloc();
		if (!aItem)
			continue;
		aItem->mGridItemType = GridItemType::GRIDITEM_GROUND_ARMOR;
		aItem->mGridX = aCol;
		aItem->mGridY = aRow;
		aItem->mPosX = static_cast<float>(GridToPixelX(aCol, aRow));
		aItem->mPosY = static_cast<float>(GridToPixelY(aCol, aRow));
		aItem->mRenderOrder = MakeRenderOrder(RenderLayer::RENDER_LAYER_GRAVE_STONE, aRow, 2);
		aItem->mGroundArmor = {};
		const bool aAdded = theHelm != HELMTYPE_NONE
			? aItem->AddGroundArmorHelm(theHelm, theMaxHp, theCurrentHp)
			: aItem->AddGroundArmorShield(theShield, theMaxHp, theCurrentHp);
		if (!aAdded)
		{
			aItem->GridItemDie();
			continue;
		}
		return true;
	}
	return false;
}

bool Board::DamageGroundArmor(GridItem* theItem, int theRawDamage, unsigned int theDamageFlags,
	DamageTag theDamageTag, bool theBypassShield, bool theHitAllPieces)
{
	if (!theItem || !theItem->IsGroundArmorActive() || theRawDamage <= 0)
		return false;

	const PersonalCorruption aPc = mApp && mApp->mAugmentTestActive
		? mApp->mAugmentTest.BuildPersonalCorruption()
		: (mApp && mApp->IsRelayRoomMatch() && mApp->mRelay ? mApp->mRelay->GetRoom().SelfPersonalCorruption() : PersonalCorruption{});
	const bool aPiercingOrSplash = TestBit(theDamageFlags, DAMAGE_AREA_OR_PIERCING) || theDamageTag == DamageTag::Explosive;
	const bool aIsExplosion = TestBit(theDamageFlags, DAMAGE_EXPLOSION);
	double aRedMult = 1.0;
	if (aPiercingOrSplash && HasEnemyHex(EnemyHex::DeflectiveArmor))
		aRedMult *= 0.85;
	if (aIsExplosion && aPc.explosiveResistBp > 0)
		aRedMult *= (1.0 - std::clamp<int>(aPc.explosiveResistBp, 0, 10000) / 10000.0);
	if (aPc.globalDrBp > 0)
		aRedMult *= (1.0 - std::clamp<int>(aPc.globalDrBp, 0, 10000) / 10000.0);
	const int aDamage = aRedMult < 1.0
		? AttributeResolution::ApplyIndependentMultiplier(theRawDamage, AttributeResolution::ResolveDamageReduction(aRedMult))
		: theRawDamage;
	if (aDamage <= 0)
		return false;

	auto& a = theItem->mGroundArmor;
	theItem->NormalizeGroundArmorHelms();
	bool aDealt = false;
	bool aHitMetal = false;

	if (theHitAllPieces)
	{
		if (a.mShieldHp > 0)
		{
			a.mShieldHp = std::max(0, a.mShieldHp - aDamage);
			aDealt = true;
			if (a.mShieldType == SHIELDTYPE_DOOR)
				aHitMetal = true;
		}
		for (int i = 1; i >= 0; --i)
		{
			if (a.mHelmHp[i] <= 0)
				continue;
			a.mHelmHp[i] = std::max(0, a.mHelmHp[i] - aDamage);
			aDealt = true;
			if (a.mHelmType[i] == HELMTYPE_PAIL || a.mHelmType[i] == HELMTYPE_FOOTBALL)
				aHitMetal = true;
		}
	}
	else if (theBypassShield && (a.mHelmHp[1] > 0 || a.mHelmHp[0] > 0))
	{
		const int idx = a.mHelmHp[1] > 0 ? 1 : 0;
		a.mHelmHp[idx] = std::max(0, a.mHelmHp[idx] - aDamage);
		aDealt = true;
		if (a.mHelmType[idx] == HELMTYPE_PAIL || a.mHelmType[idx] == HELMTYPE_FOOTBALL)
			aHitMetal = true;
	}
	else if (a.mShieldHp > 0)
	{
		a.mShieldHp = std::max(0, a.mShieldHp - aDamage);
		aDealt = true;
		if (a.mShieldType == SHIELDTYPE_DOOR)
			aHitMetal = true;
	}
	else if (a.mHelmHp[1] > 0 || a.mHelmHp[0] > 0)
	{
		const int idx = a.mHelmHp[1] > 0 ? 1 : 0;
		a.mHelmHp[idx] = std::max(0, a.mHelmHp[idx] - aDamage);
		aDealt = true;
		if (a.mHelmType[idx] == HELMTYPE_PAIL || a.mHelmType[idx] == HELMTYPE_FOOTBALL)
			aHitMetal = true;
	}

	if (!aDealt)
		return false;
	theItem->NormalizeGroundArmorHelms();
	a.mHitFlashTicks = 15;
	if (mApp)
		mApp->PlayFoley(aHitMetal ? FoleyType::FOLEY_SHIELD_HIT : FoleyType::FOLEY_PLASTIC_HIT);
	if (theItem->GroundArmorEmpty())
		theItem->GridItemDie();
	return true;
}

bool Board::DamageDestructibleGridItem(GridItem* theItem, int theRawDamage, unsigned int theDamageFlags,
	DamageTag theDamageTag, bool theBypassShield, bool theHitAllPieces)
{
	if (!theItem || theRawDamage <= 0)
		return false;
	if (theItem->IsGroundArmorActive())
		return DamageGroundArmor(theItem, theRawDamage, theDamageFlags, theDamageTag, theBypassShield, theHitAllPieces);
	if (!theItem->IsDestructibleGraveStoneActive())
		return false;

	theItem->mGraveStone.mHp = std::max(0, theItem->mGraveStone.mHp - theRawDamage);
	theItem->mGraveStone.mHitFlashTicks = 12;
	if (mApp && mApp->mSoundSystem)
		mApp->PlayFoley(FoleyType::FOLEY_PLASTIC_HIT);
	if (theItem->mGraveStone.mHp <= 0)
	{
		const int aGridX = theItem->mGridX;
		const int aGridY = theItem->mGridY;
		const int aPx = GridToPixelX(aGridX, aGridY) + 40;
		const int aPy = GridToPixelY(aGridX, aGridY) + 75;
		if (mApp && gParticleDefArray)
			mApp->AddPvzpParticle(aPx, aPy, theItem->mRenderOrder + 1, ParticleEffect::PARTICLE_GRAVE_BUSTER_DIE);
		if (mApp && mApp->mSoundSystem)
			mApp->PlayFoley(FoleyType::FOLEY_DIRT_RISE);
		theItem->GridItemDie();
		Plant* aBuster = GetTopPlantAt(aGridX, aGridY, PlantPriority::TOPPLANT_ONLY_NORMAL_POSITION);
		if (aBuster && !aBuster->mDead && aBuster->mSeedType == SeedType::SEED_GRAVEBUSTER)
		{
			if (mApp && gParticleDefArray)
				mApp->AddPvzpParticle(aBuster->mX + 40, aBuster->mY + 80, aBuster->mRenderOrder + 4, ParticleEffect::PARTICLE_GRAVE_BUSTER_DIE);
			aBuster->Die();
		}
	}
	return true;
}

bool Board::HasValidTargetZombieInRow(int theRow) const
{
	for (Zombie* aZombie : mZombies)
	{
		if (!aZombie || aZombie->mDead || aZombie->mRow != theRow || aZombie->mMindControlled ||
			aZombie->IsDeadOrDying() || aZombie->mBlowingAway || !aZombie->IsOnBoard())
			continue;
		if (aZombie->mZombiePhase == ZombiePhase::PHASE_JACK_IN_THE_BOX_POPPING || aZombie->IsTangleKelpTarget())
			continue;
		if (aZombie->mPosX > WIDE_BOARD_WIDTH)
			continue;
		return true;
	}
	return false;
}

int Board::GetNumWavesPerSurvivalStage()
{
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND || mApp->IsSurvivalNormal(mApp->mGameMode))
	{
		return 10;
	}
	else if (mApp->IsSurvivalHard(mApp->mGameMode) || mApp->IsSurvivalEndless(mApp->mGameMode))
	{
		return 20;
	}

	PVZP_ASSERT(false);

	unreachable();
}

void Board::RemoveParticleByType(ParticleEffect theEffectType, int theRenderOrder)
{
	for (PvzpParticleSystem* aParticle : mApp->mEffectSystem->mParticleHolder->mParticleSystems)
	{
		if (aParticle->mDead)
			continue;
		if (aParticle->mEffectType == theEffectType && (theRenderOrder < 0 || aParticle->mRenderOrder == theRenderOrder))
		{
			aParticle->ParticleSystemDie();
		}
	}
}

bool Board::PlantUsesAcceleratedPricing(SeedType theSeedType)
{
	if (mApp->UsesRelayCombatRules())
		return Plant::IsShopPurpleCard(theSeedType);
	return Plant::IsUpgrade(theSeedType) && mApp->IsSurvivalEndless(mApp->mGameMode);
}

int Board::GetNativePlantCost(SeedType theSeedType, SeedType theImitaterType)
{
	int aCost = Plant::GetBaseCost(theSeedType, theImitaterType);
	const auto target = theSeedType == SEED_IMITATER && IsImitaterTarget(theImitaterType) ? theImitaterType : theSeedType;
	if (PlantUsesAcceleratedPricing(target))
	{
		const int aCount = mApp->UsesRelayCombatRules()
			? CountAlivePlantsForPricing(target)
			: CountPlantByType(target);
		aCost += aCount * 50;
	}
	return aCost;
}

int Board::GetCurrentPlantCost(SeedType theSeedType, SeedType theImitaterType)
{
	int aCost = Plant::GetCost(theSeedType, theImitaterType);
	const auto target = theSeedType == SEED_IMITATER && IsImitaterTarget(theImitaterType) ? theImitaterType : theSeedType;
	if (PlantUsesAcceleratedPricing(target))
	{
		const int aCount = mApp->UsesRelayCombatRules()
			? CountAlivePlantsForPricing(target)
			: CountPlantByType(target);
		aCost += aCount * 50;
	}
	return aCost;
}

void Board::CommitFlowerDiscountPlanting(int theOperator, bool theFlowerEligible)
{
	if (theFlowerEligible)
		mFlowerDiscountReady[theOperator == 1 ? 1 : 0] = !mFlowerDiscountReady[theOperator == 1 ? 1 : 0];
}

bool Board::CanUseGameObject(GameObjectType theGameObject)
{
	if (mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM)
	{
		return (theGameObject == GameObjectType::OBJECT_TYPE_TREE_FOOD) || (theGameObject == GameObjectType::OBJECT_TYPE_NEXT_GARDEN);
	}
	if (mApp->mGameMode != GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
	{
		return false;
	}

	switch (theGameObject)
	{
	case GameObjectType::OBJECT_TYPE_WATERING_CAN:
		return true;
	case GameObjectType::OBJECT_TYPE_NEXT_GARDEN:
		return
			mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_MUSHROOM_GARDEN] ||
			mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_AQUARIUM_GARDEN] ||
			mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_TREE_OF_WISDOM];
	case GameObjectType::OBJECT_TYPE_FERTILIZER:
		return mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_FERTILIZER] > 0;
	case GameObjectType::OBJECT_TYPE_BUG_SPRAY:
		return mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_BUG_SPRAY] > 0;
	case GameObjectType::OBJECT_TYPE_PHONOGRAPH:
		return  mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_PHONOGRAPH] > 0;
	case GameObjectType::OBJECT_TYPE_CHOCOLATE:
		return mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_CHOCOLATE] > 0;
	case GameObjectType::OBJECT_TYPE_WHEELBARROW:
		return mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_WHEEL_BARROW] > 0;
	case GameObjectType::OBJECT_TYPE_GLOVE:
		return mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_GARDENING_GLOVE] > 0;
	case GameObjectType::OBJECT_TYPE_MONEY_SIGN:
		return mApp->HasFinishedAdventure();
	case GameObjectType::OBJECT_TYPE_TREE_FOOD:
		return false;
	default:
		PVZP_ASSERT(false);
		unreachable();
	}
}

void Board::ShakeBoard(int theShakeAmountX, int theShakeAmountY)
{
	mShakeCounter = 12;
	mShakeAmountX = theShakeAmountX;
	mShakeAmountY = theShakeAmountY;
	if (RelaySyncV2::IsSyncV2CaptureActive())
		RelaySyncV2::TapBoardShake(*this, theShakeAmountX, theShakeAmountY);
}

LawnMower* Board::FindLawnMowerInRow(int theRow)
{
	for (LawnMower* aLawnMower : mLawnMowers)
	{
		if (aLawnMower->mDead)
			continue;
		if (aLawnMower->mRow == theRow)
		{
			return aLawnMower;
		}
	}
	return nullptr;
}

Zombie* Board::GetWinningZombie()
{
	for (Zombie* aZombie : mZombies)
	{
		if (aZombie->mDead)
			continue;
		if (aZombie->mFromWave == Zombie::ZOMBIE_WAVE_WINNER)
		{
			return aZombie;
		}
	}
	return nullptr;
}

int Board::CountZombieByType(ZombieType theZombieType)
{
	int aCount = 0;

	for (Zombie* aZombie : mZombies)
	{
		if (aZombie->mDead)
			continue;
		if (aZombie->mZombieType == theZombieType)
		{
			aCount++;
		}
	}

	return aCount;
}

int Board::NumberZombiesInWave(int theWaveIndex)
{
	PVZP_ASSERT(theWaveIndex >= 0 && theWaveIndex < MAX_ZOMBIE_WAVES && theWaveIndex < mNumWaves);

	for (int i = 0; i < MAX_ZOMBIES_IN_WAVE; i++)
	{
		if (mZombiesInWave[theWaveIndex][i] == ZombieType::ZOMBIE_INVALID)
		{
			return i;
		}
	}

	PVZP_ASSERT(false);
	return 0;
}

bool Board::IsZombieTypeSpawnedOnly(ZombieType theZombieType)
{
	return (theZombieType == ZombieType::ZOMBIE_BACKUP_DANCER || theZombieType == ZombieType::ZOMBIE_BOBSLED || theZombieType == ZombieType::ZOMBIE_IMP ||
		theZombieType == ZombieType::ZOMBIE_PUPPETEER || theZombieType == ZombieType::ZOMBIE_PUPPET);
}
