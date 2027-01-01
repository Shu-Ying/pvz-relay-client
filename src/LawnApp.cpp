#include "Lawn/System/EgyptSandstormSystem.h"
#include "Lawn/System/Chat.h"
#include "Lawn/System/ExtensionPlants.h"
#include "Lawn/System/MapThemeManager.h"
#include "Lawn/System/ActiveGameConfig.h"
#include "Lawn/System/RelaySyncEncoderV2.h"
#include "Lawn/System/RelayHexWarehouseStore.h"
#include "Lawn/System/SeedTrophyFrameStyle.h"
#include "Lawn/System/WeatherVfx.h"
#include "Lawn/System/ZombieCcImmunitySideTable.h"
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
#include <cstdarg>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <format>
#include "LawnApp.h"
#include "FileSystem.h"
#include "Resources.h"
#include "Lawn/LawnCommon.h"
#include "Lawn/Board.h"
#include "Lawn/Widget/CoopHudView.h"
#include "Lawn/Widget/RelayDraftUi.h"
#include "Lawn/Widget/RelayHexCardUi.h"
#include "Lawn/Widget/RelayTombUi.h"
#include "Lawn/Plant.h"
#include "Lawn/Zombie.h"
#include "Lawn/Cutscene.h"
#include "GameConstants.h"
#include "ProjectVersion.h"
#include "Lawn/Challenge.h"
#include "Lawn/ZenGarden.h"
#include "PvzpLib/Trail.h"
#include "Lawn/System/Music.h"
#include "Lawn/System/SaveGame.h"
#include "PvzpLib/PvzpDebug.h"
#include "PvzpLib/PvzpFoley.h"
#include "PvzpLib/Attachment.h"
#include "Lawn/System/PlayerInfo.h"
#include "Lawn/System/PoolEffect.h"
#include "Lawn/System/ProfileMgr.h"
#include "Lawn/Widget/GameButton.h"
#include "PvzpLib/Reanimator.h"
#include "Lawn/Widget/UserDialog.h"
#include "Lawn/System/TypingCheck.h"
#include "PvzpLib/PvzpParticle.h"
#include "Lawn/Widget/AwardScreen.h"
#include "Lawn/Widget/TitleScreen.h"
#include "Lawn/Widget/StoreScreen.h"
#include "Lawn/Widget/CheatDialog.h"
#include "Lawn/Widget/GameSelector.h"
#include "Lawn/Widget/CreditScreen.h"
#include "Lawn/Widget/CoopStageWidget.h"
#include "Lawn/System/LawnWeatherHud.h"
#include "PvzpLib/EffectSystem.h"
#include "PvzpLib/FilterEffect.h"
#include "graphics/Graphics.h"
#include "imagelib/ImageLib.h"
#include "graphics/GLInterface.h"
#include "PvzpLib/PvzpStringFile.h"
#include "Lawn/System/RelayClient.h"
#include "Lawn/System/RelayCloudSaveLayout.h"
#include "Lawn/System/BattleHud.h"
#include "Lawn/System/BattleLighting.h"
#include "Lawn/System/PerfBenchP4.h"
#include "Lawn/System/RelaySpectatorView.h"
#include "sound/SoundInstance.h"
#include "sound/SoundManager.h"
#include "Lawn/SeedPacket.h"
#include "Lawn/Widget/AugmentTestDialog.h"
#include "Lawn/Widget/AugmentTestDraftDialog.h"
#include "Lawn/Widget/AlmanacDialog.h"
#include "Lawn/Widget/NewUserDialog.h"
#include "Lawn/Widget/ContinueDialog.h"
#include "Lawn/Widget/RelayDialog.h"
#include "Lawn/Widget/RelayLobbyDialog.h"
#ifdef PVZ_RELAY_ONLINE
#include "Lawn/Widget/RelayCloudSaveDialog.h"
#endif
#include "Lawn/Widget/RelayServerDialog.h"
#include "Lawn/Widget/RelayUpdateDialog.h"
#include "Lawn/System/RelayOnline.h"
#include "Lawn/System/RelayUpdate.h"
#include "Lawn/System/ReanimationLawn.h"
#include "Lawn/Widget/ChallengeScreen.h"
#include "Lawn/Widget/NewOptionsDialog.h"
#include "Lawn/Widget/ZombatarTOS.h"
#include "Lawn/Widget/SeedChooserScreen.h"
#include "widget/WidgetManager.h"
#include "misc/ResourceManager.h"
#include "Lawn/System/RelayCoinRules.h"
#include <algorithm>

#include "widget/Checkbox.h"
#include "widget/Dialog.h"
#include "SexyAppFramework/resource.h"

bool gIsPartnerBuild = false;
bool gSlowMo = false;
bool gFastMo = false;
LawnApp* gLawnApp = nullptr;
int gSlowMoCounter = 0;

bool LawnApp::UsesPanoramicViewport()
{
	if (GetDialog(DIALOG_STORE) || GetDialog(DIALOG_ALMANAC))
		return false;
	return mCoopStageWidget || (mBoard && mGameMode != GAMEMODE_CHALLENGE_ZEN_GARDEN &&
		mGameMode != GAMEMODE_TREE_OF_WISDOM && mGameMode != GAMEMODE_CHALLENGE_ZOMBIQUARIUM);
}

static bool HasUnshownAchievements(PlayerInfo* thePlayerInfo)
{
	if (thePlayerInfo == nullptr)
	{
		return false;
	}

	for (int i = 0; i < MAX_ACHIEVEMENTS; i++)
	{
		if (thePlayerInfo->mEarnedAchievements[i] && !thePlayerInfo->mShownAchievements[i])
		{
			return true;
		}
	}

	return false;
}

bool LawnGetCloseRequest()
{
	if (gLawnApp == nullptr)
		return false;

	return gLawnApp->mCloseRequest;
}

bool LawnHasUsedCheatKeys()
{
	return gLawnApp && gLawnApp->mPlayerInfo && gLawnApp->mPlayerInfo->mHasUsedCheatKeys;
}

LawnApp::LawnApp()
{
	// Replace the base-class resource manager with the PvZP-capable subclass.
	mResourceManager = std::make_unique<PvzpResourceManager>(this);

	mBoard = nullptr;
	mMustacheMode = false;
	mSuperMowerMode = false;
	mFutureMode = false;
	mPinataMode = false;
	mDanceMode = false;
	mDaisyMode = false;
	mSukhbirMode = false;
	mGameScene = GameScenes::SCENE_LOADING;
	mCloseRequest = false;
	mWidth = BOARD_WIDTH;
	mHeight = BOARD_HEIGHT;
	mFullscreenBits = 32;
	mAppCounter = 0;
	mAppRandSeed = time(0);
	mTrialType = TrialType::TRIALTYPE_NONE;
	mDebugTrialLocked = false;
	mMuteSoundsForCutscene = false;
	mMusicVolume = 0.85;
	mSfxVolume = 0.5525;
	mRegKey = "SteamPopCap\\PlantsVsZombies";
	mAutoStartLoadingThread = false;
	mDebugKeysEnabled = false;
	mProdName = "io.github.wszqkzqk.pvz-portable";
	mProductVersion = PVZP_VERSION;
	mRelayUpdate = std::make_unique<RelayUpdate::Manager>();
	mBuildNum = PVZP_BUILD_NUMBER;
	mCommitDate = PVZP_COMMIT_DATE;
	std::string aTitleName = "PvZ Portable";
	mTitle = aTitleName;
	mCustomCursorsEnabled = false;
	mPlayerInfo = nullptr;
	mLastLevelStats = std::make_unique<LevelStats>();
	mFirstTimeGameSelector = true;
	mGameMode = GameMode::GAMEMODE_ADVENTURE;
	mEasyPlantingCheat = false;
	mAutoEnable3D = true;
	Pvzp_SWTri_AddAllDrawTriFuncs();
	mLoadingZombiesThreadCompleted = true;
	mGamesPlayed = 0;
	mMaxExecutions = 0;
	mMaxPlays = 0;
	mMaxTime = 0;
	mCompletedLoadingThreadTasks = 0;
	mProfileMgr = std::make_unique<ProfileMgr>();
	mRegisterResourcesLoaded = false;
	mCheatKeys = false;
	mCrazyDaveReanimID = ReanimationID::REANIMATIONID_NULL;
	mCrazyDaveState = CrazyDaveState::CRAZY_DAVE_OFF;
	mCrazyDaveBlinkCounter = 0;
	mCrazyDaveBlinkReanimID = ReanimationID::REANIMATIONID_NULL;
	mCrazyDaveMessageIndex = -1;
}

LawnApp::~LawnApp()
{
	Chat::Reset();
	while (!mDialogMap.empty())
	{
		KillDialog(mDialogMap.begin()->first);
	}

	if (mBoard)
	{
		mBoardResult = BoardResult::BOARDRESULT_QUIT_APP;
		WriteCurrentUserConfig();
		KillBoard();
	}
	RestoreRelayPlayerInfo();
	ProcessSafeDeleteList();

	if (mTitleScreen)
	{
		mWidgetManager->RemoveWidget(mTitleScreen.get());
	}

	if (mGameSelector)
	{
		mWidgetManager->RemoveWidget(mGameSelector.get());
	}
	if (mChallengeScreen)
	{
		mWidgetManager->RemoveWidget(mChallengeScreen.get());
	}
	if (mSeedChooserScreen)
	{
		mWidgetManager->RemoveWidget(mSeedChooserScreen.get());
	}
	if (mAwardScreen)
	{
		mWidgetManager->RemoveWidget(mAwardScreen.get());
	}
	if (mCreditScreen)
	{
		mWidgetManager->RemoveWidget(mCreditScreen.get());
	}

	// Must die before the definition tables and allocators are freed below.
	RelaySpectatorView::ResetRendererCache();
	EgyptSandstormSystem::ReleaseRenderCache();
	mGameSelector.reset();
	mEffectSystem.reset();
	mReanimatorCache.reset();
	BattleLightingFrame::ReleaseSharedResources();
	RelayHexCardUi::ReleaseSharedResources();
	WeatherVfx::ReleaseSharedResources();
	ZombieCcImmunitySideTable::ReleaseSharedResources();
	SeedTrophyFrameStyle::ReleaseSharedResources();
	PlantStatusView::ReleaseSharedResources();
	Chat::ReleaseSharedResources();
	MapThemeManager::Reset();

	FilterEffectDisposeForApp();
	PvzpParticleFreeDefinitions();
	ReanimatorFreeDefinitions();
	TrailFreeDefinitions();
	FreeGlobalAllocators();
	UpdateRegisterInfo();

	mResourceManager->DeleteResources("");
}

void LawnApp::Shutdown()
{
	if (!mLoadingThreadCompleted)
	{
		mLoadingFailed = true;
		SexyAppBase::Shutdown();
		return;
	}

	if (!mShutdown)
	{
		SexyAppBase::Shutdown();
	}
}

void LawnApp::ShutdownHook()
{
	KillCoopStage();
	RelaySpectatorView::ResetRendererCache();
	RelayTombUi::Texture() = {};
	RelayDraftUi::ReleaseSharedResources();
	BattleLightingFrame::ReleaseSharedResources();
	RelayHexCardUi::ReleaseSharedResources();
	WeatherVfx::ReleaseSharedResources();
	ZombieCcImmunitySideTable::ReleaseSharedResources();
	SeedTrophyFrameStyle::ReleaseSharedResources();
	PlantStatusView::ReleaseSharedResources();
	Chat::ReleaseSharedResources();
	MapThemeManager::Reset();
	if (mBoard)
		SavePlantStars();
	// Save mid-level game while the music is still alive, before Shutdown() stops it.
	if (mBoard && !mRelay)
	{
		mBoardResult = BoardResult::BOARDRESULT_QUIT_APP;
		mBoard->TryToSaveGame();
	}
	if (mRelay && mRelay->IsRoom() && (!mRelay->GetRoom().serverAddress.empty() ||
		(mRelay->IsRoomConnected() && (mRelay->GetRoom().coopRole == RelayCoop::Role::P1 || mRelay->GetRoom().coopRole == RelayCoop::Role::P2))))
	{
		const auto& room = mRelay->GetRoom();
		const bool localHost = room.serverAddress.empty() && room.self == room.host && room.coopRole != RelayCoop::Role::P2;
		mRelay->ResumeRoom();
		mRelay->SendRoomCommand(localHost ? "CLOSE" : "LEAVE");
		uint64_t aDeadline = SDL_GetTicks() + 2000;
		while (!mRelay->IsRoomClosed() && SDL_GetTicks() < aDeadline)
		{
			mRelay->PollRoom(nullptr);
			// Preserve the normal two-second shutdown unless the server is still
			// responding to a bounded coin drain. Allow the final LEAVE to flush.
			aDeadline = std::max(aDeadline, mRelay->CoinDrainDeadline() + 300);
			if (!mRelay->IsRoomClosed())
				SDL_Delay(10);
		}
	}
	else if (mRelay && mRelay->IsRoomConnected())
	{
		const auto& aRoom = mRelay->GetRoom();
		if (aRoom.self != aRoom.host)
		{
			mRelay->SendRoomCommand("LEAVE");
			mRelay->PollRoom(nullptr);
		}
	}
	RelayClient::StopHostService();
}

void LawnApp::KillBoard()
{
	for (auto& voice : mRelayBattleSamples)
		voice.sample->Release();
	mLocalAudioUntil = {};
	mRelayBattleSamples.clear();
	StopSpectatorBattleSamples();
	mSpectatorAudioSeat = 0;
	FinishModelessDialogs();
	KillDialog(DIALOG_AUGMENT_TEST_DRAFT);
	KillSeedChooserScreen();
	if (mBoard)
	{
		// Last chance for a relay clear bag that was never collected before the board goes away.
		mBoard->CreditRelayVariantMoneyBag();
		SavePlantStars();
		if (!IsRelayRoomMatch() && !UsesRelayCombatRules())
			mRelayProfileSync.RequestSync(*this, RelayProfileSync::Trigger::AutoPostMatch);
		if (mPlayerInfo && !IsRelayRoomMatch() && !mAugmentTestActive && (
			mBoardResult == BoardResult::BOARDRESULT_WON ||
			mBoardResult == BoardResult::BOARDRESULT_LOST ||
			mBoardResult == BoardResult::BOARDRESULT_RESTART ||
			mBoardResult == BoardResult::BOARDRESULT_CHEAT))
		{
			std::string aFileName = GetSavedGameName(mGameMode, mPlayerInfo->mId);
			EraseFile(aFileName);
			RelayHexWarehouse::DeleteSoloBattleSnapshot(aFileName);
			std::string aLegacyFileName = GetLegacySavedGameName(mGameMode, mPlayerInfo->mId);
			EraseFile(aLegacyFileName);
		}

		mBoard->DisposeBoard();
		mWidgetManager->RemoveWidget(mBoard);
		SafeDeleteWidget(mBoard);
		mBoard = nullptr;
		MapThemeManager::ReleaseTextures();
		if (!IsRelayRoomMatch())
		{
			MapThemeManager::Reset();
			if (!mAugmentTestActive)
			{
				mSoloActiveWarehouseHexIds.clear();
				mRelayPerks = {};
			}
		}
		if (mAugmentTestActive)
		{
			mAugmentTestActive = false;
			mRelayPerks = {};
			mScoreKillValueBpAccum = 0;
			mAugmentTestButtonHidden = false;
			mAugmentTestStars = 0;
			mLanAugmentTestNoSeedCooldown = false;
			mAugmentTest.refreshOverride = AugmentTestRefreshOverride::Default;
			mAugmentTest.simSelfTrophy = 0;
			mAugmentTest.simTeammateTrophyPct = 0;
		}
	}

	SetCursor(CURSOR_POINTER);
}

bool LawnApp::CanPauseNow()
{
	if (mBoard == nullptr || mRelay)
		return false;

	if (mSeedChooserScreen && mSeedChooserScreen->mMouseVisible)
		return false;

	if (mBoard->mBoardFadeOutCounter >= 0)
		return false;

	if (mCrazyDaveState != CrazyDaveState::CRAZY_DAVE_OFF)
		return false;

	if (mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN || mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM)
		return false;

	return !HasVisibleDialog();
}

void LawnApp::GotFocus()
{
}

void LawnApp::LostFocus()
{
	LawnWeatherHud::ClearAllInteraction();
	if (mBoard)
		mBoard->ReleaseWaterwayTracks(1);
	if (mCoopStageWidget)
		mCoopStageWidget->CancelTrackDrag();
#if (defined(__ANDROID__) && !defined(__TERMUX__)) || defined(__IPHONEOS__)
	if (!mCheatKeys && CanPauseNow())
	{
		DoPauseDialog();
	}
#endif
}

void LawnApp::ApplicationBackgrounded()
{
	LawnWeatherHud::ClearAllInteraction();
	if (mBoard)
		mBoard->ReleaseWaterwayTracks(1);
	if (mCoopStageWidget)
		mCoopStageWidget->CancelTrackDrag();
#if defined(PVZ_RELAY_ONLINE) && defined(__ANDROID__)
	if (mRelay)
		mRelay->SuspendRoom();
#endif
}

void LawnApp::ApplicationForegrounded()
{
#if defined(PVZ_RELAY_ONLINE) && defined(__ANDROID__)
	if (mRelay)
		mRelay->ResumeRoom();
#endif
}

void LawnApp::WriteToRegistry()
{
	PlayerInfo* aProfile = IsRelayRoomMatch() ? mRelaySoloPlayerInfo : mPlayerInfo;
	if (aProfile)
	{
		RegistryWriteString("CurUser", aProfile->mName);
		aProfile->SaveDetails();
	}

	SexyAppBase::WriteToRegistry();
}

void LawnApp::ReadFromRegistry()
{
	SexyApp::ReadFromRegistry();
}

bool LawnApp::WriteCurrentUserConfig()
{
	PlayerInfo* aProfile = IsRelayRoomMatch() ? mRelaySoloPlayerInfo : mPlayerInfo;
	if (aProfile)
		aProfile->SaveDetails();

	return true;
}

PlayerInfo* LawnApp::CoinProfile() const
{
	if (mAugmentTestActive || IsLanAugmentTest())
		return nullptr;
	return IsRelayRoomMatch() ? mRelaySoloPlayerInfo : mPlayerInfo;
}

void LawnApp::RecordSunflowerSun()
{
	if (auto* aProfile = CoinProfile())
		aProfile->GetPlantStarSave().RecordSunflowerSun();
}

std::optional<int64_t> LawnApp::GetSunflowerSun()
{
	auto* aProfile = CoinProfile();
	return aProfile ? aProfile->GetPlantStarSave().GetSunflowerSun() : std::nullopt;
}

PlantStarSave* LawnApp::GetPlantStarSave()
{
	auto* aProfile = CoinProfile();
	return aProfile ? &aProfile->GetPlantStarSave() : nullptr;
}

void LawnApp::RecordPlantStat(SeedType thePlant, PlantStarStat theStat, int64_t theAmount)
{
	if (IsIZombieLevel())
		return;
	const auto aPlantKey = PlantStarPlantKey(thePlant);
	if (aPlantKey.empty())
		return;
	if (mCoopOperator != 0)
	{
		if (mCoopOperator == 1 && mBoard && mBoard->IsCoopHost())
			mRelay->RecordCoopPartnerPlantStat(thePlant, theStat, theAmount);
		return;
	}
	if (auto* aSave = GetPlantStarSave())
		aSave->RecordStat(aPlantKey, PlantStarStatKey(theStat), theAmount);
}

int64_t LawnApp::GetPlantStat(SeedType thePlant, PlantStarStat theStat)
{
	return GetPlantStatOptional(thePlant, theStat).value_or(0);
}

std::optional<int64_t> LawnApp::GetPlantStatOptional(SeedType thePlant, PlantStarStat theStat)
{
	const auto aPlantKey = PlantStarPlantKey(thePlant);
	auto* aProfile = CoinProfile();
	if (aPlantKey.empty() || !aProfile)
		return std::nullopt;

	const auto& aSave = aProfile->GetPlantStarSave();
	if (!aSave.IsWritable())
		return std::nullopt;
	const int64_t aValue = aSave.GetStat(aPlantKey, PlantStarStatKey(theStat));
	if (aSave.MaxStarsEnabled())
	{
		const auto* aLine = FindPlantStarLine(thePlant);
		if (aLine && aLine->stat == theStat && ProfileHasSeedType(*aProfile, thePlant))
			return std::max(aValue, aLine->tiers.back().threshold);
	}
	return aValue;
}

void LawnApp::SavePlantStars()
{
	if (auto* aProfile = CoinProfile())
		aProfile->GetPlantStarSave().Save();
}

void LawnApp::ToggleMaxUnlockedPlantStars()
{
	if (auto* aSave = GetPlantStarSave(); aSave && aSave->ToggleMaxStars())
	{
		if (mBoard)
		{
			mBoard->RefreshPlanternAuras();
			mBoard->RebuildPumpkinAuras();
			mBoard->RebuildFlowerPotSupport();
		}
		PlaySample(Sexy::SOUND_BUTTONCLICK);
	}
}

int LawnApp::GetCoinBalance() const
{
	const PlayerInfo* aProfile = CoinProfile();
	return aProfile ? aProfile->mCoins : 0;
}

void LawnApp::CreditCoins(int theAmount)
{
	if (PlayerInfo* aProfile = CoinProfile())
	{
		aProfile->AddCoins(theAmount);
		if ((IsRelayRoomMatch() || mCoopStageWidget) && !aProfile->SaveDetails(true))
			PvzpLogLn("Could not save relay coin balance");
	}
}

bool LawnApp::TrySpendRelayCoins(int theAmount)
{
	PlayerInfo* aProfile = mCoopStageWidget ? CoinProfile() : mRelaySoloPlayerInfo;
	if (!aProfile || theAmount <= 0 || aProfile->mCoins < theAmount)
		return false;

	aProfile->AddCoins(-theAmount);
	if (aProfile->SaveDetails(true))
		return true;
	aProfile->AddCoins(theAmount);
	return false;
}

bool LawnApp::ApplyCoopCoinBatch(std::string_view theRoom, std::span<const std::pair<uint64_t, int>> credits)
{
	if (auto* aProfile = CoinProfile())
		return aProfile->ApplyCoopCoinBatch(theRoom, credits);
	return false;
}

void LawnApp::PreNewGame(GameMode theGameMode, bool theLookForSavedGame)
{
	//if (NeedRegister())
	//{
	//	ShowGameSelector();
	//	return;
	//}

	mGameMode = theGameMode;
	if (theLookForSavedGame && TryLoadGame())
		return;

	std::string aFileName = GetSavedGameName(mGameMode, mPlayerInfo->mId);
	EraseFile(aFileName);
	RelayHexWarehouse::DeleteSoloBattleSnapshot(aFileName);
	std::string aLegacyFileName = GetLegacySavedGameName(mGameMode, mPlayerInfo->mId);
	EraseFile(aLegacyFileName);
	NewGame();
}

void LawnApp::MakeNewBoard()
{
	KillBoard();
	mBoard = new Board(this);
	mBoard->Resize(0, 0, mWidth, mHeight);
	mWidgetManager->AddWidget(mBoard);
	mWidgetManager->BringToBack(mBoard);
	mWidgetManager->SetFocus(mBoard);
}

void LawnApp::StartPlaying()
{
	KillSeedChooserScreen();
	if (!UsesRelayCombatRules())
	{
		if (IsSoloHexWarehouseEligibleForCurrentLevel())
		{
			auto& store = RelayHexWarehouseStore::Global();
			store.EnsureLoadedForProfile(mPlayerInfo->mId);
			std::vector<std::string> activatedIds;
			store.ConsumeForSoloBattle(activatedIds);
			ApplySoloWarehouseHexIds(activatedIds);
			const int openSun = mRelayPerks.ReserveOpeningSun();
			if (openSun > 0)
				mBoard->mSunMoney = std::min(9990, mBoard->mSunMoney + openSun);
			if (mBoard->mSunCountDown > 0)
				mBoard->mSunCountDown = mRelayPerks.Interval(mBoard->mSunCountDown, RelayPerkEffect::FallingSunRate);
		}
		else
		{
			mSoloActiveWarehouseHexIds.clear();
			mRelayPerks = {};
		}
	}
	mBoard->StartLevel();
	mGameScene = GameScenes::SCENE_PLAYING;
	if (mBoard->IsRelayScorePrep())
		mBoard->ResetCooldownsForScorePrep();
}

bool LawnApp::SaveFileExists()
{
	std::string aFileName = GetSavedGameName(GameMode::GAMEMODE_ADVENTURE, mPlayerInfo->mId);
	if (this->FileExists(aFileName))
		return true;
	std::string aLegacyFileName = GetLegacySavedGameName(GameMode::GAMEMODE_ADVENTURE, mPlayerInfo->mId);
	return this->FileExists(aLegacyFileName);
}

bool LawnApp::TryLoadGame()
{
	std::string aSaveName = GetSavedGameName(mGameMode, mPlayerInfo->mId);
	std::string aLegacySaveName = GetLegacySavedGameName(mGameMode, mPlayerInfo->mId);
	mMusic->StopAllMusic();

	if (this->FileExists(aSaveName))
	{
		MakeNewBoard();
		if (mBoard->LoadGame(aSaveName))
		{
			mFirstTimeGameSelector = false;
			if (mBoard->mLevelAwardSpawned) // Ensure save cleanup after award collection
				mBoardResult = BoardResult::BOARDRESULT_WON;
			DoContinueDialog();
			return true;
		}

		KillBoard();
	}
	if (this->FileExists(aLegacySaveName))
	{
		MakeNewBoard();
		if (mBoard->LoadGame(aLegacySaveName))
		{
			if (LawnSaveGame(mBoard, aSaveName))
			{
				EraseFile(aLegacySaveName);
			}
			mFirstTimeGameSelector = false;
			if (mBoard->mLevelAwardSpawned) // Ensure save cleanup after award collection
				mBoardResult = BoardResult::BOARDRESULT_WON;
			DoContinueDialog();
			return true;
		}

		KillBoard();
	}

	return false;
}

void LawnApp::NewGame()
{
	mFirstTimeGameSelector = false;

	MakeNewBoard();
	if (!UsesRelayCombatRules())
	{
		mSoloActiveWarehouseHexIds.clear();
		SyncSoloWarehousePreviewPerks();
	}
	mBoard->InitLevel();
	mBoardResult = BoardResult::BOARDRESULT_NONE;
	mGameScene = GameScenes::SCENE_LEVEL_INTRO;

	ShowSeedChooserScreen();
	mBoard->mCutScene->StartLevelIntro();
}

void LawnApp::ShowGameSelector()
{
	KillBoard();
	mRelayUpdate->CheckOnSceneChange();
#ifdef PVZ_RELAY_ONLINE
	RelayOnline::EnsureCloudSettingsLoaded();
	if (RelayOnline::OfficialServers().empty() && !RelayOnline::DirectoryPending())
		RelayOnline::RefreshDirectory();
	if (RelayOnline::Selected().address.empty() && !RelayOnline::OfficialServers().empty())
		RelayOnline::Select(RelayOnline::OfficialServers().front());
	if (RelayOnline::HasCloudSaveKey() && !RelayOnline::Selected().address.empty())
		mRelayProfileSync.RequestSync(*this, RelayProfileSync::Trigger::AutoLobby);
#endif
	if (!mRelay || !mRelay->IsRoom())
		ActiveGameConfig::Reset();
	//UpdateRegisterInfo();
	if (mGameSelector)
	{
		mWidgetManager->RemoveWidget(mGameSelector.get());
		SafeDeleteWidget(mGameSelector.release());
	}

	mGameScene = GameScenes::SCENE_MENU;
	mGameSelector = std::make_unique<GameSelector>(this);
	mGameSelector->Resize(0, 0, mWidth, mHeight);
	mWidgetManager->AddWidget(mGameSelector.get());
	mWidgetManager->BringToBack(mGameSelector.get());
	mWidgetManager->SetFocus(mGameSelector.get());

	//if (NeedRegister())
	//{
	//	DoNeedRegisterDialog();
	//}
}

void LawnApp::KillGameSelector()
{
	if (mGameSelector)
	{
		mWidgetManager->RemoveWidget(mGameSelector.get());
		SafeDeleteWidget(mGameSelector.release());
	}
}

void LawnApp::ShowAwardScreen(AwardType theAwardType, bool theShowAchievements)
{
	mGameScene = GameScenes::SCENE_AWARD;
	mAwardScreen = std::make_unique<AwardScreen>(this, theAwardType, theShowAchievements);
	mAwardScreen->Resize(0, 0, mWidth, mHeight);
	mWidgetManager->AddWidget(mAwardScreen.get());
	mWidgetManager->BringToBack(mAwardScreen.get());
	mWidgetManager->SetFocus(mAwardScreen.get());
}

void LawnApp::KillAwardScreen()
{
	if (mAwardScreen)
	{
		mWidgetManager->RemoveWidget(mAwardScreen.get());
		SafeDeleteWidget(mAwardScreen.release());
	}
}

void LawnApp::ShowCreditScreen()
{
	mCreditScreen = std::make_unique<CreditScreen>(this);
	mCreditScreen->Resize(0, 0, mWidth, mHeight);
	mWidgetManager->AddWidget(mCreditScreen.get());
	mWidgetManager->BringToBack(mCreditScreen.get());
	mWidgetManager->SetFocus(mCreditScreen.get());
}

void LawnApp::KillCreditScreen()
{
	if (mCreditScreen)
	{
		mWidgetManager->RemoveWidget(mCreditScreen.get());
		SafeDeleteWidget(mCreditScreen.release());
	}
}

void LawnApp::ShowChallengeScreen(ChallengePage thePage)
{
	mGameScene = GameScenes::SCENE_CHALLENGE;
	mChallengeScreen = std::make_unique<ChallengeScreen>(this, thePage);
	mChallengeScreen->Resize(0, 0, mWidth, mHeight);
	mWidgetManager->AddWidget(mChallengeScreen.get());
	mWidgetManager->BringToBack(mChallengeScreen.get());
	mWidgetManager->SetFocus(mChallengeScreen.get());
}

void LawnApp::KillChallengeScreen()
{
	if (mChallengeScreen)
	{
		mWidgetManager->RemoveWidget(mChallengeScreen.get());
		SafeDeleteWidget(mChallengeScreen.release());
	}
}

StoreScreen* LawnApp::ShowStoreScreen()
{
	//FinishModelessDialogs();
	PVZP_ASSERT(!GetDialog(static_cast<int>(Dialogs::DIALOG_STORE)));

	StoreScreen* aStoreScreen = new StoreScreen(this);
	AddDialog(aStoreScreen);
	mWidgetManager->SetFocus(aStoreScreen);

	return aStoreScreen;
}

void LawnApp::KillStoreScreen()
{
	if (GetDialog(Dialogs::DIALOG_STORE))
	{
		KillDialog(Dialogs::DIALOG_STORE);
		ClearUpdateBacklog(false);
	}
}

void LawnApp::ShowSeedChooserScreen()
{
	PVZP_ASSERT(mSeedChooserScreen == nullptr);

	mSeedChooserScreen = std::make_unique<SeedChooserScreen>();
	mSeedChooserScreen->Resize(0, 0, mWidth, mHeight);
	mWidgetManager->AddWidget(mSeedChooserScreen.get());
	mWidgetManager->BringToBack(mSeedChooserScreen.get());
}

void LawnApp::KillSeedChooserScreen()
{
	if (mSeedChooserScreen)
	{
		KillDialog(Dialogs::DIALOG_IMITATER);
		mWidgetManager->RemoveWidget(mSeedChooserScreen.get());
		SafeDeleteWidget(mSeedChooserScreen.release());
	}
}

void LawnApp::EndLevel()
{
	KillBoard();
	if (IsAdventureMode())
	{
		NewGame();
	}

	mFirstTimeGameSelector = true;

	MakeNewBoard();
	mBoard->InitLevel();
	mBoardResult = BoardResult::BOARDRESULT_NONE;
	mGameScene = GameScenes::SCENE_LEVEL_INTRO;
	ShowSeedChooserScreen();
	mBoard->mCutScene->StartLevelIntro();
}

void LawnApp::DoBackToMain()
{
	if (IsRelayRoomMatch())
	{
		LeaveRelayRoom();
		return;
	}

	mMusic->StopAllMusic();
	mSoundSystem->CancelPausedFoley();
	WriteCurrentUserConfig();
	KillNewOptionsDialog();
	KillBoard();
	mRelay.reset();
	ShowGameSelector();
}

void LawnApp::DoConfirmBackToMain()
{
	std::string aHeader = GetString("LEAVE_GAME_HEADER", "Leave Game?");
	std::string aBody(mRelay || mAugmentTestActive ? GetString("RELAY_LEAVE", "Leave this match and return to the main menu?")
		: GetString("LEAVE_GAME", "Do you want to return\nto the main menu?\n\nYour game will be saved."));
	std::string aConfirm(PvzpStringTranslate("[LEAVE_BUTTON]"));
	const bool aGuestView = mRelay && mRelay->IsRoom() &&
		(mRelay->GetRoom().coopRole == RelayCoop::Role::P2 || mRelay->GetRoom().observerSeat);
	if (IsRelayRoomMatch() || aGuestView)
	{
		if (mRelayLeavingRoom || mRelayCancelStart)
			return;
		const auto& aRoom = mRelay->GetRoom();
		const bool aBeforePlay = !aGuestView && (aRoom.phase == 'L' || aRoom.phase == 'C' || aRoom.phase == 'R');
		if (!aGuestView && aRoom.self == aRoom.host && aRoom.serverAddress.empty())
		{
			aHeader = aBeforePlay ? GetString("RELAY_MATCH_CANCEL", "Cancel Start")
				: GetString("RELAY_DISSOLVE_ROOM", "Close Room");
			aBody = aBeforePlay ? GetString("RELAY_MATCH_CANCEL_ASK", "Cancel the start and return everyone to the room?")
				: GetString("RELAY_MATCH_CLOSE_ASK", "Close the room and end this match for everyone?");
			aConfirm = aHeader;
		}
		else
		{
			aHeader = GetString("RELAY_MATCH_ROOM_LEAVE", "Leave Room");
			aBody = aBeforePlay ? GetString("RELAY_MATCH_LEAVE_BEFORE_PLAY", "Leave the room and cancel this start for the team?")
				: GetString("RELAY_MATCH_LEAVE_PLAY", "Leave this match and return to the lobby?");
			aConfirm = aHeader;
		}
	}

	LawnDialog* aDialog = (LawnDialog*)DoDialog(
		Dialogs::DIALOG_CONFIRM_BACK_TO_MAIN,
		true,
		aHeader,
		aBody,
		"",
		Dialog::BUTTONS_YES_NO
	);

	aDialog->mLawnYesButton->mLabel = aConfirm;
	aDialog->mLawnNoButton->mLabel = PvzpStringTranslate("[DIALOG_BUTTON_CANCEL]");
	//aDialog->CalcSize(0, 0);
}

void LawnApp::DoNewOptions(bool theFromGameSelector)
{
	//FinishModelessDialogs();
	if (mRelay && !theFromGameSelector)
		mRelay->SetManualPause(true);

	NewOptionsDialog* aDialog = new NewOptionsDialog(this, theFromGameSelector);
	const int aWidth = aDialog->GetPreferredWidth();
	CenterDialog(aDialog, aWidth, aDialog->GetPreferredHeight(aWidth));
	AddDialog(Dialogs::DIALOG_NEWOPTIONS, aDialog);
	mWidgetManager->SetFocus(aDialog);
}

void LawnApp::ShowZombatarTOS()
{
	ZombatarTOS* aDialog = new ZombatarTOS(this);
	CenterDialog(aDialog, aDialog->mWidth, aDialog->mHeight);
	AddDialog(Dialogs::DIALOG_ZOMBATAR_TOS, aDialog);
	mWidgetManager->SetFocus(aDialog);
}

AlmanacDialog* LawnApp::DoAlmanacDialog(SeedType theSeedType, ZombieType theZombieType)
{
	PerfTimer mTimer;
	mTimer.Start();

	//FinishModelessDialogs();

	AlmanacDialog* aDialog = new AlmanacDialog(this);
	AddDialog(Dialogs::DIALOG_ALMANAC, aDialog);
	mWidgetManager->SetFocus(aDialog);

	if (theSeedType != SeedType::SEED_NONE)
	{
		aDialog->ShowPlant(theSeedType);
	}
	else if (theZombieType != ZombieType::ZOMBIE_INVALID)
	{
		aDialog->ShowZombie(theZombieType);
	}

	int aDuration = mTimer.GetDuration();
	PvzpLogLn("almanac load time: {} ms", aDuration);

	return aDialog;
}

void LawnApp::DoContinueDialog()
{
	ContinueDialog* aDialog = new ContinueDialog(this);
	CenterDialog(aDialog, aDialog->mWidth, aDialog->mHeight);
	AddDialog(Dialogs::DIALOG_CONTINUE, aDialog);
	mWidgetManager->SetFocus(aDialog);
}

void LawnApp::DoPauseDialog()
{
	mBoard->Pause(true);
	//FinishModelessDialogs();

	LawnDialog* aDialog = (LawnDialog*)DoDialog(
		Dialogs::DIALOG_PAUSED,
		true,
		GetString("GAME_PAUSED", "GAME PAUSED"),
		GetString("CLICK_TO_RESUME", "Click to resume game"),
		GetString("RESUME_GAME", "Resume Game"),
		Dialog::BUTTONS_FOOTER
	);

	aDialog->mReanimation->AddReanimation(72.0f, 42.0f, ReanimationType::REANIM_ZOMBIE_NEWSPAPER);
	aDialog->mSpaceAfterHeader = 155;
	aDialog->CalcSize(0, 10);
	CenterDialog(aDialog, aDialog->mWidth, aDialog->mHeight);
}

int LawnApp::LawnMessageBox(int theDialogId, const char* theHeaderName, const char* theLinesName, const char* theButton1Name, const char* theButton2Name, int theButtonMode)
{
	Widget* aOldFocus = mWidgetManager->mFocusWidget;

	LawnDialog* aDialog = (LawnDialog*)DoDialog(theDialogId, true, theHeaderName, theLinesName, theButton1Name, theButtonMode);
	if (aDialog->mLawnYesButton)
	{
		aDialog->mLawnYesButton->mLabel = PvzpStringTranslate(theButton1Name);
	}
	if (aDialog->mLawnNoButton)
	{
		aDialog->mLawnNoButton->mLabel = PvzpStringTranslate(theButton2Name);
	}
	//aDialog->CalcSize(0, 0);

	mWidgetManager->SetFocus(aDialog);
	int aResult = aDialog->WaitForResult(true);
	mWidgetManager->SetFocus(aOldFocus);

	return aResult;
}

Dialog* LawnApp::DoDialog(int theDialogId, bool isModal, const std::string& theDialogHeader, const std::string& theDialogLines, const std::string& theDialogFooter, int theButtonMode)
{
	std::string aHeader(PvzpStringTranslate(theDialogHeader));
	std::string aLines(PvzpStringTranslate(theDialogLines));
	std::string aFooter(PvzpStringTranslate(theDialogFooter));

	Dialog* aDialog = SexyAppBase::DoDialog(theDialogId, isModal, aHeader, aLines, aFooter, theButtonMode);
	if (mWidgetManager->mFocusWidget == nullptr)
	{
		mWidgetManager->mFocusWidget = aDialog;
	}

	return aDialog;
}

Dialog* LawnApp::DoDialogDelay(int theDialogId, bool isModal, const std::string& theDialogHeader, const std::string& theDialogLines, const std::string& theDialogFooter, int theButtonMode)
{
	LawnDialog* aDialog = (LawnDialog*)SexyAppBase::DoDialog(theDialogId, isModal, theDialogHeader, theDialogLines, theDialogFooter, theButtonMode);
	aDialog->SetButtonDelay(30);
	return aDialog;
}

void LawnApp::DoUserDialog()
{
	KillDialog(Dialogs::DIALOG_USERDIALOG);

	UserDialog* aDialog = new UserDialog(this);
	CenterDialog(aDialog, aDialog->mWidth, aDialog->mHeight);
	AddDialog(Dialogs::DIALOG_USERDIALOG, aDialog);
	mWidgetManager->SetFocus(aDialog);
}

void LawnApp::FinishUserDialog(bool isYes)
{
	UserDialog* aUserDialog = (UserDialog*)GetDialog(Dialogs::DIALOG_USERDIALOG);
	if (aUserDialog)
	{
		if (isYes)
		{
			PlayerInfo* aProfile = mProfileMgr->GetProfile(aUserDialog->GetSelName());
			if (aProfile)
			{
				mPlayerInfo = aProfile;
				mWidgetManager->MarkAllDirty();

				if (mGameSelector)
				{
					mGameSelector->SyncProfile(true);
				}
			}
		}

		KillDialog(Dialogs::DIALOG_USERDIALOG);
	}
}

void LawnApp::DoCreateUserDialog()
{
	KillDialog(Dialogs::DIALOG_CREATEUSER);

	NewUserDialog* aDialog = new NewUserDialog(this, false);
	CenterDialog(aDialog, aDialog->mWidth, aDialog->mHeight);
	AddDialog(Dialogs::DIALOG_CREATEUSER, aDialog);
}

void LawnApp::FinishCreateUserDialog(bool isYes)
{
	NewUserDialog* aNewUserDialog = (NewUserDialog*)GetDialog(Dialogs::DIALOG_CREATEUSER);
	if (aNewUserDialog == nullptr)
		return;

	std::string aName = aNewUserDialog->GetName();

	if (isYes && aName.empty())
	{
		DoDialog(
			Dialogs::DIALOG_CREATEUSERERROR,
			true,
			GetString("ENTER_YOUR_NAME", "Enter Your Name"),
			GetString("USER_ERROR_MESSAGE",
				"Please enter your name to create a new user profile for storing high score data and game progress."),
			"[DIALOG_BUTTON_OK]",
			Dialog::BUTTONS_FOOTER
		);
	}
	else if (mPlayerInfo == nullptr && (!isYes || aName.empty()))
	{
		DoDialog(
			Dialogs::DIALOG_CREATEUSERERROR,
			true,
			GetString("ENTER_YOUR_NAME", "Enter Your Name"),
			GetString("USER_ERROR_MESSAGE",
				"Please enter your name to create a new user profile for storing high score data and game progress."),
			"[DIALOG_BUTTON_OK]",
			Dialog::BUTTONS_FOOTER
		);
	}
	else if (!isYes)
	{
		KillDialog(Dialogs::DIALOG_CREATEUSER);
	}
	else
	{
		PlayerInfo* aProfile = mProfileMgr->AddProfile(aName);
		if (aProfile == nullptr)
		{
			DoDialog(
				Dialogs::DIALOG_CREATEUSERERROR,
				true,
				GetString("NAME_CONFLICT", "Name Conflict"),
				GetString("ENTER_UNIQUE_PLAYER_NAME",
					"The name you entered is already being used.  Please enter a unique player name."),
				"[DIALOG_BUTTON_OK]",
				Dialog::BUTTONS_FOOTER
			);
		}
		else
		{
			mProfileMgr->Save();
			mPlayerInfo = aProfile;

			KillDialog(Dialogs::DIALOG_USERDIALOG);
			KillDialog(Dialogs::DIALOG_CREATEUSER);
			mWidgetManager->MarkAllDirty();

			if (mGameSelector)
			{
				mGameSelector->SyncProfile(true);
			}
		}
	}
}

std::string LawnApp::GetFormattedString(std::string_view theComponentId, std::string_view theDefault, ...)
{
	std::string aFormat = GetString(theComponentId, theDefault);

	va_list args;
	va_start(args, theDefault);

	va_list argsCopy;
	va_copy(argsCopy, args);
#ifdef _WIN32
	int required = _vscprintf(aFormat.c_str(), argsCopy);
#else
	int required = vsnprintf(nullptr, 0, aFormat.c_str(), argsCopy);
#endif
	va_end(argsCopy);

	std::string aResult;
	if (required > 0)
	{
		aResult.resize((size_t)required + 1);
#ifdef _WIN32
		_vsnprintf(aResult.data(), (size_t)required + 1, aFormat.c_str(), args);
#else
		vsnprintf(aResult.data(), (size_t)required + 1, aFormat.c_str(), args);
#endif
		aResult.resize((size_t)required);
	}

	va_end(args);
	return aResult;
}

void LawnApp::DoConfirmDeleteUserDialog(const std::string& theName)
{
	KillDialog(Dialogs::DIALOG_CONFIRMDELETEUSER);
	DoDialog(
		Dialogs::DIALOG_CONFIRMDELETEUSER,
		true,
		GetString("ARE_YOU_SURE", "Are You Sure?"),
		GetFormattedString("DELETE_USER_WARNING", "This will permanently remove '%s' from the player roster!", theName.c_str()),
		"",
		Dialog::BUTTONS_YES_NO
	);
}

void LawnApp::FinishConfirmDeleteUserDialog(bool isYes)
{
	KillDialog(Dialogs::DIALOG_CONFIRMDELETEUSER);
	UserDialog* aUserDialog = (UserDialog*)GetDialog(Dialogs::DIALOG_USERDIALOG);
	if (aUserDialog == nullptr)
		return;

	mWidgetManager->SetFocus(aUserDialog);

	if (!isYes)
		return;

	std::string aCurName = mPlayerInfo ? mPlayerInfo->mName : "";
	std::string aName = aUserDialog->GetSelName();
	if (aName == aCurName)
	{
		mPlayerInfo = nullptr;
	}

	mProfileMgr->DeleteProfile(aName);
	aUserDialog->FinishDeleteUser();
	if (mPlayerInfo == nullptr)
	{
		mPlayerInfo = mProfileMgr->GetProfile(aUserDialog->GetSelName());
		if (mPlayerInfo == nullptr)
		{
			mPlayerInfo = mProfileMgr->GetAnyProfile();
		}
	}

	mProfileMgr->Save();
	if (mPlayerInfo == nullptr)
	{
		DoCreateUserDialog();
	}

	mWidgetManager->MarkAllDirty();
	if (mGameSelector != nullptr)
	{
		mGameSelector->SyncProfile(true);
	}
}

void LawnApp::DoRenameUserDialog(const std::string& theName)
{
	KillDialog(Dialogs::DIALOG_RENAMEUSER);

	NewUserDialog* aDialog = new NewUserDialog(this, true);
	CenterDialog(aDialog, aDialog->mWidth, aDialog->mHeight);
	aDialog->SetName(theName);
	AddDialog(Dialogs::DIALOG_RENAMEUSER, aDialog);
}

void LawnApp::FinishRenameUserDialog(bool isYes)
{
	UserDialog* aUserDialog = (UserDialog*)GetDialog(Dialogs::DIALOG_USERDIALOG);
	if (!isYes)
	{
		KillDialog(Dialogs::DIALOG_RENAMEUSER);
		mWidgetManager->SetFocus(aUserDialog);
		return;
	}

	NewUserDialog* aNewUserDialog = (NewUserDialog*)GetDialog(Dialogs::DIALOG_RENAMEUSER);
	if (aUserDialog == nullptr || aNewUserDialog == nullptr)
		return;

	std::string anOldName = aUserDialog->GetSelName();
	std::string aNewName = aNewUserDialog->GetName();
	if (aNewName.empty())
		return;

	bool isCurrentUser = mProfileMgr->GetProfile(anOldName) == mPlayerInfo;
	if (!mProfileMgr->RenameProfile(anOldName, aNewName))
	{
		DoDialog(
			Dialogs::DIALOG_RENAMEUSERERROR,
			true,
			GetString("NAME_CONFLICT", "Name Conflict"),
			GetString("ENTER_UNIQUE_PLAYER_NAME",
				"The name you entered is already being used.  Please enter a unique player name."),
			"[DIALOG_BUTTON_OK]",
			Dialog::BUTTONS_FOOTER
		);
		return;
	}

	mProfileMgr->Save();
	if (isCurrentUser)
	{
		mPlayerInfo = mProfileMgr->GetProfile(aNewName);
	}

	aUserDialog->FinishRenameUser(aNewName);
	mWidgetManager->MarkAllDirty();
	KillDialog(Dialogs::DIALOG_RENAMEUSER);
	mWidgetManager->SetFocus(aUserDialog);
}

void LawnApp::FinishNameError(int theId)
{
	KillDialog(theId);

	NewUserDialog* aNewUserDialog = (NewUserDialog*)GetDialog(theId == Dialogs::DIALOG_CREATEUSERERROR ? Dialogs::DIALOG_CREATEUSER : Dialogs::DIALOG_RENAMEUSER);
	if (aNewUserDialog)
	{
		mWidgetManager->SetFocus(aNewUserDialog->mNameEditWidget.get());
	}
}

void LawnApp::FinishRestartConfirmDialog()
{
	if (mAugmentTestActive)
	{
		KillDialog(DIALOG_RESTARTCONFIRM);
		StartAugmentTest(mAugmentTestBaseline);
		return;
	}
	mSawYeti = mBoard->mKilledYeti;

	KillDialog(Dialogs::DIALOG_CONTINUE);
	KillDialog(Dialogs::DIALOG_RESTARTCONFIRM);
	KillBoard();

	PreNewGame(mGameMode, false);
}

void LawnApp::DoCheatDialog()
{
	if (IsRelayRoomMatch() && mRelay && mRelay->GetRoom().coopRole == RelayCoop::Role::P1)
		return;

	KillDialog(Dialogs::DIALOG_CHEAT);

	CheatDialog* aDialog = new CheatDialog(this);
	CenterDialog(aDialog, aDialog->mWidth, aDialog->mHeight);
	AddDialog(Dialogs::DIALOG_CHEAT, aDialog);
}

void LawnApp::FinishCheatDialog(bool isYes)
{
	CheatDialog* aCheatDialog = (CheatDialog*)GetDialog(Dialogs::DIALOG_CHEAT);
	if (aCheatDialog == nullptr)
		return;

	if (isYes && !aCheatDialog->ApplyCheat())
		return;

	KillDialog(Dialogs::DIALOG_CHEAT);
	if (isYes)
	{
		mMusic->StopAllMusic();
		mBoardResult = BoardResult::BOARDRESULT_CHEAT;
		PreNewGame(mGameMode, false);
	}
}

void LawnApp::FinishTimesUpDialog()
{
	KillDialog(Dialogs::DIALOG_TIMESUP);
}

void LawnApp::DoConfirmSellDialog(const std::string& theMessage)
{
	DoDialog(Dialogs::DIALOG_ZEN_SELL, true, "[ZEN_SELL_HEADER]", theMessage, "", Dialog::BUTTONS_YES_NO);
}

Dialog* LawnApp::NewDialog(int theDialogId, bool isModal, const std::string& theDialogHeader, const std::string& theDialogLines, const std::string& theDialogFooter, int theButtonMode)
{
	LawnDialog* aDialog = new LawnDialog(
		this,
		theDialogId,
		isModal,
		theDialogHeader,
		theDialogLines,
		theDialogFooter,
		theButtonMode
	);

	CenterDialog(aDialog, aDialog->mWidth, aDialog->mHeight);
	return aDialog;
}

bool LawnApp::KillNewOptionsDialog()
{
	NewOptionsDialog* aNewOptionsDialog = (NewOptionsDialog*)GetDialog(Dialogs::DIALOG_NEWOPTIONS);
	if (aNewOptionsDialog == nullptr)
		return false;

	bool want3D = aNewOptionsDialog->mHardwareAccelerationCheckbox->IsChecked();
#ifdef SEXY_DESKTOP_DISPLAY_MODES
	Set3DAcclerated(want3D);
#else
	bool wantWindowed = !aNewOptionsDialog->mFullscreenCheckbox->IsChecked();
	SwitchScreenMode(wantWindowed, want3D, false);
#endif

	KillDialog(Dialogs::DIALOG_NEWOPTIONS);
	ClearUpdateBacklog();
	return true;
}

void LawnApp::HideRelayOptions()
{
	mRelayKeepPauseOnOptionsClose = true;
	KillNewOptionsDialog();
	mRelayKeepPauseOnOptionsClose = false;
}

bool LawnApp::KillAlmanacDialog()
{
	if (GetDialog(Dialogs::DIALOG_ALMANAC))
	{
		KillDialog(Dialogs::DIALOG_ALMANAC);
		ClearUpdateBacklog(false);
		return true;
	}

	return false;
}

bool LawnApp::NeedPauseGame()
{
	if (mDialogList.size() == 0)
		return false;

	if (mDialogList.size() == 1 && mDialogList.front()->mId != Dialogs::DIALOG_NEW_GAME)
	{
		int anId = mDialogList.front()->mId;
		if (anId == Dialogs::DIALOG_CHOOSER_WARNING || anId == Dialogs::DIALOG_PURCHASE_PACKET_SLOT || anId == Dialogs::DIALOG_IMITATER)
		{
			return false;
		}
	}

	return (mBoard == nullptr || mGameMode != GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN) && (mBoard == nullptr || mGameMode != GameMode::GAMEMODE_TREE_OF_WISDOM);
}

void LawnApp::ModalOpen()
{
	if (mBoard && NeedPauseGame())
	{
		mBoard->Pause(true);
	}
}

void LawnApp::ModalClose()
{
	if (mBoard && !NeedPauseGame())
	{
	mBoard->Pause(false);
	}
}

bool LawnApp::KillDialog(int theDialogId)
{
	if (theDialogId == Dialogs::DIALOG_ALMANAC)
		KillDialog(Dialogs::DIALOG_ALMANAC_STAR_EFFECTS);

	if (SexyAppBase::KillDialog(theDialogId))
	{
		if (mRelay && theDialogId == Dialogs::DIALOG_NEWOPTIONS && !mRelayKeepPauseOnOptionsClose)
		{
			mRelay->ExitSpectate(*this);
			mRelay->SetManualPause(false);
		}
		if (mDialogMap.size() == 0 && mWidgetManager->mFocusWidget == nullptr)
		{
			if (mBoard)
			{
				mWidgetManager->SetFocus(mBoard);
			}
			else if (mGameSelector)
			{
				mWidgetManager->SetFocus(mGameSelector.get());
			}
		}

		if (mBoard && !NeedPauseGame())
		{
			mBoard->Pause(false);
		}

		return true;
	}

	return false;
}

void LawnApp::ShowResourceError(bool doExit)
{
	SexyAppBase::ShowResourceError(doExit);
}

ClientSettings::ClientSettings()
{
	for (int i = 0; i < NUM_SEED_SLOT_SHORTCUTS; ++i)
	{
		int aDigit = (i + 1) % 10;
		mSeedSlotKeys[i] = {static_cast<KeyCode>('0' + aDigit), static_cast<KeyCode>(KEYCODE_NUMPAD0 + aDigit)};
	}
}

bool LawnApp::IsClientShortcutKey(KeyCode theKey) const
{
	bool aDebugKey = ('0' <= theKey && theKey <= '9') || ('A' <= theKey && theKey <= 'Z');
	return theKey != KEYCODE_UNKNOWN && !(mDebugKeysEnabled && aDebugKey);
}

std::string LawnApp::GetClientShortcutLabel(const ClientSettings::KeyBinding& theBinding) const
{
	for (KeyCode aKey : theBinding)
	{
		if (!IsClientShortcutKey(aKey))
			continue;
		if (aKey >= KEYCODE_NUMPAD0 && aKey <= KEYCODE_NUMPAD9)
			return std::format("Num{}", aKey - KEYCODE_NUMPAD0);
		if (aKey == KEYCODE_DELETE)
			return "Del";
		if (aKey == KEYCODE_INSERT)
			return "Ins";
		if (aKey == KEYCODE_BACK)
			return "Back";
		return GetKeyNameFromCode(aKey);
	}
	return {};
}

static std::string_view TrimSetting(std::string_view theValue)
{
	constexpr std::string_view aWhitespace = " \t\r\n";
	auto aBegin = theValue.find_first_not_of(aWhitespace);
	if (aBegin == std::string_view::npos)
		return {};
	return theValue.substr(aBegin, theValue.find_last_not_of(aWhitespace) - aBegin + 1);
}

static KeyCode ParseShortcutKey(std::string_view theValue, bool theAllowSpace = false)
{
	auto aKey = GetKeyCodeFromName(std::string(TrimSetting(theValue)));
	switch (aKey)
	{
	case KEYCODE_SPACE:
		return theAllowSpace ? aKey : KEYCODE_UNKNOWN;
	case KEYCODE_ESCAPE:
	case KEYCODE_RETURN:
	case KEYCODE_SHIFT:
	case KEYCODE_CONTROL:
	case KEYCODE_MENU:
		return KEYCODE_UNKNOWN;
	default:
		return aKey;
	}
}

static bool ParseShortcut(std::string_view theValue, ClientSettings::KeyBinding& theBinding, bool theAllowSpace = false)
{
	if (theValue == "NONE" || theValue == "none")
	{
		theBinding = {KEYCODE_UNKNOWN, KEYCODE_UNKNOWN};
		return true;
	}
	auto aSeparator = theValue.find('|');
	const auto aPrimary = TrimSetting(theValue.substr(0, aSeparator));
	auto aKey = ParseShortcutKey(aPrimary, theAllowSpace);
	const bool aBackupOnly = aSeparator != std::string_view::npos && (aPrimary == "NONE" || aPrimary == "none");
	if (aKey == KEYCODE_UNKNOWN && !aBackupOnly)
		return false;
	auto aAlternateKey = KEYCODE_UNKNOWN;
	if (aSeparator != std::string_view::npos)
	{
		aAlternateKey = ParseShortcutKey(theValue.substr(aSeparator + 1), theAllowSpace);
		if (aAlternateKey == KEYCODE_UNKNOWN)
			return false;
	}
	theBinding = {aKey, aAlternateKey};
	return true;
}

static std::string ClientShortcutName(int theIndex)
{
	if (theIndex < ClientSettings::NUM_SEED_SLOT_SHORTCUTS)
		return std::format("slot{}", theIndex + 1);
	if (theIndex == ClientSettings::NUM_SEED_SLOT_SHORTCUTS)
		return "shovel";
	if (theIndex == ClientSettings::NUM_SEED_SLOT_SHORTCUTS + 1)
		return "toggleHealthBars";
	return theIndex == ClientSettings::SHORTCUT_SPECTATOR_RETURN ? "spectatorReturn" : "superGlove";
}

ClientSettings::KeyBinding& ClientSettings::ShortcutBinding(int theIndex)
{
	if (theIndex < NUM_SEED_SLOT_SHORTCUTS)
		return mSeedSlotKeys[theIndex];
	if (theIndex == NUM_SEED_SLOT_SHORTCUTS)
		return mShovelKeys;
	if (theIndex == NUM_SEED_SLOT_SHORTCUTS + 1)
		return mToggleHealthKeys;
	return theIndex == SHORTCUT_SPECTATOR_RETURN ? mSpectatorReturnKeys : mSuperGloveKeys;
}

bool ClientSettings::CanBindShortcutKey(KeyCode theKey, bool theAllowSpace)
{
	if (theKey == KEYCODE_UNKNOWN || theKey == 'I' || (theKey >= KEYCODE_F7 && theKey <= KEYCODE_F10))
		return false;
	const auto aName = GetKeyNameFromCode(theKey);
	return aName.find('|') == std::string::npos && ParseShortcutKey(aName, theAllowSpace) == theKey;
}

static void WriteClientShortcuts(std::ostream& theOut, ClientSettings& theSettings)
{
	for (int i = 0; i < ClientSettings::NUM_SHORTCUTS; ++i)
	{
		const auto& aBinding = theSettings.ShortcutBinding(i);
		theOut << ClientShortcutName(i) << '=';
		theOut << (aBinding[0] == KEYCODE_UNKNOWN ? "NONE" : GetKeyNameFromCode(aBinding[0]));
		if (aBinding[1] != KEYCODE_UNKNOWN)
			theOut << '|' << GetKeyNameFromCode(aBinding[1]);
		theOut << '\n';
	}
}

static bool SaveClientSettingsSection(std::string_view theSection, auto theOwnsKey, auto theWriteSettings)
{
	const auto aPath = PathFromU8(GetAppDataPath("client.ini"));
	std::ifstream anInput(aPath, std::ios::binary);
	std::error_code anError;
	if (!anInput && (std::filesystem::exists(aPath, anError) || anError))
		return false;

	auto aTemporary = aPath;
	aTemporary += std::format(".{}.tmp", std::chrono::steady_clock::now().time_since_epoch().count());
	std::ofstream anOutput(aTemporary, std::ios::binary | std::ios::trunc);
	if (!anOutput)
		return false;
	bool aWritten = false;
	bool anInSection = false;
	for (std::string aLine; std::getline(anInput, aLine);)
	{
		auto aSetting = TrimSetting(aLine);
		if (aSetting.starts_with("\xEF\xBB\xBF"))
			aSetting = TrimSetting(aSetting.substr(3));
		if (aSetting.starts_with('[') && aSetting.ends_with(']'))
		{
			anInSection = TrimSetting(aSetting.substr(1, aSetting.size() - 2)) == theSection;
			anOutput << aLine << '\n';
			if (anInSection && !aWritten)
			{
				theWriteSettings(anOutput);
				aWritten = true;
			}
			continue;
		}
		const auto aSeparator = aSetting.find('=');
		if (anInSection && aSeparator != std::string_view::npos && theOwnsKey(TrimSetting(aSetting.substr(0, aSeparator))))
			continue;
		anOutput << aLine << '\n';
	}
	if (!aWritten)
	{
		anOutput << "\n[" << theSection << "]\n";
		theWriteSettings(anOutput);
	}
	anOutput.close();
	const bool aReadFailed = anInput.is_open() && (anInput.bad() || !anInput.eof());
	anInput.close();
	if (!aReadFailed && anOutput)
	{
		std::filesystem::rename(aTemporary, aPath, anError);
		if (!anError)
			return true;
	}
	std::filesystem::remove(aTemporary, anError);
	return false;
}

bool ClientSettings::SaveShortcuts()
{
	std::array<std::string, NUM_SHORTCUTS> aNames;
	for (int i = 0; i < NUM_SHORTCUTS; ++i)
		aNames[i] = ClientShortcutName(i);
	return SaveClientSettingsSection("Shortcuts",
		[&aNames](std::string_view theKey) { return std::ranges::find(aNames, theKey) != aNames.end(); },
		[this](std::ostream& theOut) { WriteClientShortcuts(theOut, *this); });
}

bool ClientSettings::SaveSharpenMode(SharpenMode theMode)
{
	const std::string_view aValue = theMode == SharpenMode::On ? "on" : theMode == SharpenMode::Off ? "off" : "auto";
	if (!SaveClientSettingsSection("Display",
		[](std::string_view theKey) { return theKey == "sharpen_mode" || theKey == "sharpenTextures"; },
		[aValue](std::ostream& theOut) { theOut << "sharpen_mode=" << aValue << '\n'; }))
		return false;

	mSharpenMode = theMode;
	return true;
}

bool ClientSettings::SaveDisplayOptions()
{
	constexpr std::array<std::string_view, 10> aKeys = {
		"showHealthBars",
		"showElementAndTooltip",
		"always_show_plant_info_badge",
		"swipeCollectCoins",
		"reduceHighWaveEffects",
		"showCoopPartnerCursor",
		"showInGameChat",
		"chat_danmaku_enabled",
		"use_qq_avatar",
		"lightingMode"
	};
	const bool aSaved = SaveClientSettingsSection("Display",
		[&aKeys](std::string_view theKey) { return std::ranges::find(aKeys, theKey) != aKeys.end(); },
		[this](std::ostream& theOut)
		{
			const auto b = [](bool v) { return v ? "true" : "false"; };
			theOut << "showHealthBars=" << b(mShowHealthBars) << '\n';
			theOut << "showElementAndTooltip=" << b(mShowElementAndTooltip) << '\n';
			theOut << "always_show_plant_info_badge=" << b(mAlwaysShowPlantInfoBadge) << '\n';
			theOut << "swipeCollectCoins=" << b(mSwipeCollectCoins) << '\n';
			theOut << "reduceHighWaveEffects=" << b(mReduceHighWaveEffects) << '\n';
			theOut << "showCoopPartnerCursor=" << b(mShowCoopPartnerCursor) << '\n';
			theOut << "chat_danmaku_enabled=" << b(mChatDanmakuEnabled) << '\n';
			theOut << "showInGameChat=" << b(mShowInGameChat) << '\n';
			theOut << "use_qq_avatar=" << b(mUseQqAvatar) << '\n';
			theOut << "lightingMode=" << static_cast<int>(mLightingMode) << '\n';
		});
	PvzpParticleHolder::SetReducedEffectMode(mReduceHighWaveEffects);
	return aSaved;
}

void ClientSettings::Load()
{
	auto aPath = PathFromU8(GetAppDataPath("client.ini"));
	std::array<std::pair<std::string, KeyBinding*>, NUM_SHORTCUTS> aBindings;
	for (int i = 0; i < NUM_SHORTCUTS; ++i)
		aBindings[i] = {ClientShortcutName(i), &ShortcutBinding(i)};

	std::ifstream aFile(aPath);
	if (!aFile)
	{
		std::error_code anError;
		if (std::filesystem::exists(aPath, anError) || anError)
			return;
		std::ofstream aDefaultFile(aPath);
		aDefaultFile << "; Use KEY, KEY|ALTERNATE, NONE|ALTERNATE or NONE.\n[Shortcuts]\n";
		WriteClientShortcuts(aDefaultFile, *this);
		aDefaultFile << "\n[Display]\nshowHealthBars=true\nalwaysShowFullHpBars=false\nenableWidescreenBush=true\nshowPlantStatusHints=true\nshowElementAndTooltip=true\nalways_show_plant_info_badge=false\nswipeCollectCoins=true\nreduceHighWaveEffects=false\nshowCoopPartnerCursor=true\nshowInGameChat=true\nchat_danmaku_enabled=true\nuse_qq_avatar=true\nlightingMode=1\nsharpen_mode=auto\nhd_textures=true\n";
		PvzpParticleHolder::SetReducedEffectMode(mReduceHighWaveEffects);
		return;
	}

	bool aHasSharpenMode = false;
	SharpenMode aLegacySharpenMode = SharpenMode::Auto;
	std::string aSection;
	std::string aLine;
	while (std::getline(aFile, aLine))
	{
		std::string_view aSetting = TrimSetting(aLine);
		if (aSetting.starts_with("\xEF\xBB\xBF"))
			aSetting = TrimSetting(aSetting.substr(3));
		if (aSetting.empty() || aSetting.starts_with(';') || aSetting.starts_with('#'))
			continue;
		if (aSetting.starts_with('[') && aSetting.ends_with(']'))
		{
			aSection = TrimSetting(aSetting.substr(1, aSetting.size() - 2));
			continue;
		}
		auto aSeparator = aSetting.find('=');
		if (aSeparator == std::string_view::npos)
			continue;
		auto aName = TrimSetting(aSetting.substr(0, aSeparator));
		auto aValue = TrimSetting(aSetting.substr(aSeparator + 1));
		if (aValue.size() >= 2 && aValue.front() == '"' && aValue.back() == '"')
			aValue = aValue.substr(1, aValue.size() - 2);

		if (aSection == "Shortcuts")
		{
			auto aBinding = std::find_if(aBindings.begin(), aBindings.end(), [aName](const auto& theEntry) { return theEntry.first == aName; });
			if (aBinding != aBindings.end() &&
				!ParseShortcut(aValue, *aBinding->second, aName == "spectatorReturn"))
				PvzpLogLn("Invalid client shortcut for {} in client.ini", aName);
		}
		else if (aSection == "Display")
		{
			if (aName == "sharpen_mode")
			{
				if (aValue == "on" || aValue == "off" || aValue == "auto")
				{
					mSharpenMode = aValue == "on" ? SharpenMode::On : aValue == "off" ? SharpenMode::Off : SharpenMode::Auto;
					aHasSharpenMode = true;
				}
				continue;
			}
			if (aName == "lightingMode")
			{
				if (aValue == "0")
					mLightingMode = LightingMode::Off;
				else if (aValue == "1")
					mLightingMode = LightingMode::Light;
				else if (aValue == "2")
					mLightingMode = LightingMode::Full;
				else
					mLightingMode = LightingMode::Light;
				continue;
			}
			const bool aTrue = aValue == "true" || aValue == "1";
			if (!aTrue && aValue != "false" && aValue != "0")
				continue;
			if (aName == "showHealthBars")
				mShowHealthBars = aTrue;
			else if (aName == "alwaysShowFullHpBars")
				mAlwaysShowFullHpBars = aTrue;
			else if (aName == "enableWidescreenBush")
				mEnableWidescreenBush = aTrue;
			else if (aName == "showPlantStatusHints")
				mShowPlantStatusHints = aTrue;
			else if (aName == "showElementAndTooltip")
				mShowElementAndTooltip = aTrue;
			else if (aName == "always_show_plant_info_badge")
				mAlwaysShowPlantInfoBadge = aTrue;
			else if (aName == "swipeCollectCoins")
				mSwipeCollectCoins = aTrue;
			else if (aName == "reduceHighWaveEffects")
				mReduceHighWaveEffects = aTrue;
			else if (aName == "showCoopPartnerCursor")
				mShowCoopPartnerCursor = aTrue;
			else if (aName == "chat_danmaku_enabled")
				mChatDanmakuEnabled = aTrue;
			else if (aName == "showInGameChat")
				mShowInGameChat = aTrue;
			else if (aName == "use_qq_avatar")
				mUseQqAvatar = aTrue;
			else if (aName == "sharpenTextures")
				// The old INI wrote true even when the player had never chosen a value.
				aLegacySharpenMode = aTrue ? SharpenMode::Auto : SharpenMode::Off;
			else if (aName == "hd_textures")
				mHdTextures = aTrue;
		}
	}
	if (!aHasSharpenMode)
		mSharpenMode = aLegacySharpenMode;
	PvzpParticleHolder::SetReducedEffectMode(mReduceHighWaveEffects);
}

void LawnApp::Init()
{
	DoParseCmdLine();
	if (!mCheatKeys)
	{
		mOnlyAllowOneCopyToRun = true;
	}

	mSessionID = time(0);
	mPlayTimeActiveSession = 0;
	mPlayTimeInactiveSession = 0;
	mBoardResult = BoardResult::BOARDRESULT_NONE;
	mSawYeti = false;

	SexyApp::Init();

	if (mShutdown) // MakeWindow() failed
		return;

	if (mRecordingDemoBuffer || mPlayingDemoBuffer)
		mAppRandSeed = mRandSeed; // demo sessions derive the app-level seed from the recorded one

	Sexy::MkDir(Sexy::GetAppDataPath("userdata"));
	mClientSettings.Load();
	const bool aHasHdPack = ImageLib::InitHdOverrides(mClientSettings.mHdTextures);
	PerfBenchP4::SetHdPackLoaded(aHasHdPack);
	const auto aSharpenMode = mClientSettings.mSharpenMode;
	mGLInterface->mSharpenTextures = aSharpenMode == ClientSettings::SharpenMode::On ||
		(aSharpenMode == ClientSettings::SharpenMode::Auto && !aHasHdPack);
#ifdef PVZ_DEBUG
	Sexy::RegisterLogFileSink(Sexy::GetAppDataPath("userdata/") + "log.txt");
	PvzpLogLn("Started {}", static_cast<uint64_t>(std::time(nullptr)));
#endif
	PvzpLogLn("session id: {}", static_cast<long long>(mSessionID));

	if (!mResourceManager->ParseResourcesFile("properties/resources.xml"))
	{
		ShowResourceError(true);
		return;
	}

	if (!PvzpLoadResources("Init"))
	{
		return;
	}

	PerfTimer mTimer;
	mTimer.Start();

	mProfileMgr->Load();

	std::string aCurUser;
	if (mPlayerInfo == nullptr && RegistryReadString("CurUser", &aCurUser))
	{
		mPlayerInfo = mProfileMgr->GetProfile(aCurUser);
	}
	if (mPlayerInfo == nullptr)
	{
		mPlayerInfo = mProfileMgr->GetAnyProfile();
	}

	mMaxExecutions = GetInteger("MaxExecutions", 0);
	mMaxPlays = GetInteger("MaxPlays", 0);
	mMaxTime = GetInteger("MaxTime", 60);

	mTitleScreen = std::make_unique<TitleScreen>(this);
	mTitleScreen->Resize(0, 0, mWidth, mHeight);
	mWidgetManager->AddWidget(mTitleScreen.get());
	mWidgetManager->SetFocus(mTitleScreen.get());

#ifdef PVZ_DEBUG
	int aDuration = mTimer.GetDuration();
	PvzpLogLn("loading: 'profiles' {} ms", aDuration);
#endif
	mTimer.Start();

	mMusic = std::make_unique<Music>();
	mSoundSystem = std::make_unique<PvzpFoley>();
	mEffectSystem = std::make_unique<EffectSystem>();
	mEffectSystem->EffectSystemInitialize();

	mKonamiCheck = std::make_unique<TypingCheck>();
	mKonamiCheck->AddKeyCode(KeyCode::KEYCODE_UP);
	mKonamiCheck->AddKeyCode(KeyCode::KEYCODE_UP);
	mKonamiCheck->AddKeyCode(KeyCode::KEYCODE_DOWN);
	mKonamiCheck->AddKeyCode(KeyCode::KEYCODE_DOWN);
	mKonamiCheck->AddKeyCode(KeyCode::KEYCODE_LEFT);
	mKonamiCheck->AddKeyCode(KeyCode::KEYCODE_RIGHT);
	mKonamiCheck->AddKeyCode(KeyCode::KEYCODE_LEFT);
	mKonamiCheck->AddKeyCode(KeyCode::KEYCODE_RIGHT);
	mKonamiCheck->AddChar('b');
	mKonamiCheck->AddChar('a');
	mMustacheCheck = std::make_unique<TypingCheck>("mustache");
	mMoustacheCheck = std::make_unique<TypingCheck>("moustache");
	mSuperMowerCheck = std::make_unique<TypingCheck>("trickedout");
	mSuperMowerCheck2 = std::make_unique<TypingCheck>("tricked out");
	mFutureCheck = std::make_unique<TypingCheck>("future");
	mPinataCheck = std::make_unique<TypingCheck>("pinata");
	mDanceCheck = std::make_unique<TypingCheck>("dance");
	mDaisyCheck = std::make_unique<TypingCheck>("daisies");
	mSukhbirCheck = std::make_unique<TypingCheck>("sukhbir");
	mRelayUpdate->StartCheck(mProductVersion);

#ifdef PVZ_DEBUG
	aDuration = mTimer.GetDuration();
	PvzpLogLn("loading: 'system' {} ms", aDuration);
#endif
	mTimer.Start();

	ReanimatorLoadDefinitions(gLawnReanimationArray, ReanimationType::NUM_REANIMS);
	ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_LOADBAR_SPROUT, true);
	ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_LOADBAR_ZOMBIEHEAD, true);

#ifdef PVZ_DEBUG
	aDuration = mTimer.GetDuration();
	PvzpLogLn("loading: 'loaderbar' {} ms", aDuration);
#endif
	mTimer.Start();
}

bool LawnApp::ChangeDirHook(const char* /*theIntendedPath*/)
{
	return false;
}

void LawnApp::Start()
{
	if (mLoadingFailed)
		return;

	SexyAppBase::Start();
}

bool LawnApp::DebugKeyDown(int theKey)
{
	return SexyAppBase::DebugKeyDown(theKey);
}

void LawnApp::HandleCmdLineParam(std::string_view theParamName, std::string_view theParamValue)
{
	if (theParamName == "-relay" || theParamName == "-relay-test")
	{
		mRelay = RelayClient::Create(theParamValue, theParamName == "-relay-test");
		if (!mRelay)
		{
			SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Relay requires Windows and an IPv4:port:seat (1 to 3).");
			mCloseRequest = true;
		}
		else
		{
			mAutoStartLoadingThread = true;
		}
	}
	else if (theParamName == "-cheat")
	{
#ifdef PVZ_DEBUG
		mCheatKeys = true;
		mDebugKeysEnabled = true;
#endif
	}
	else if (theParamName == "-sync-v2-publish")
	{
		RelaySyncV2::SetSyncV2PublishEnabled(true);
	}
	else if (theParamName == "-legacy-sync-v1")
	{
		RelaySyncV2::SetSyncV2PublishEnabled(false);
	}
	else if (PerfBenchP4::HandleCmdLineParam(theParamName, theParamValue))
	{
		if (PerfBenchP4::IsRequested())
			mAutoStartLoadingThread = true;
	}
	else
	{
		SexyApp::HandleCmdLineParam(theParamName, theParamValue);
	}
}

bool LawnApp::UpdatePlayerProfileForFinishingLevel()
{
	bool aUnlockedNewChallenge = false;

	if (IsAdventureMode())
	{
		if (mBoard->mLevel == FINAL_LEVEL)
		{
			mPlayerInfo->SetLevel(1);
			mPlayerInfo->mFinishedAdventure++;
			if (mPlayerInfo->mFinishedAdventure == 1)
			{
				mPlayerInfo->mNeedsMessageOnGameSelector = 1;
			}
			ReportAchievement::GiveAchievement(this, HomeSecurity, false);
		}
		else
		{
			mPlayerInfo->SetLevel(mBoard->mLevel + 1);
		}

		if (!HasFinishedAdventure() && mBoard->mLevel == 34)
		{
			mPlayerInfo->mNeedsMagicTacoReward = 1;
		}
	}
	else if (IsSurvivalMode())
	{
		if (mBoard->IsFinalSurvivalStage())
		{
			aUnlockedNewChallenge = !HasBeatenChallenge(mGameMode);
			mBoard->SurvivalSaveScore();

			if (aUnlockedNewChallenge && HasFinishedAdventure())
			{
				int aNumTrophies = GetNumTrophies(ChallengePage::CHALLENGE_PAGE_SURVIVAL);
				if (aNumTrophies != 8 && aNumTrophies != 9)
				{
					mPlayerInfo->mHasNewSurvival = true;
				}
			}
		}
	}
	else if (IsPuzzleMode())
	{
		aUnlockedNewChallenge = !HasBeatenChallenge(mGameMode);
		mPlayerInfo->mChallengeRecords[GetCurrentChallengeIndex()]++;

		if (!HasFinishedAdventure() && (mGameMode == GameMode::GAMEMODE_SCARY_POTTER_3 || mGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_3))
		{
			aUnlockedNewChallenge = false;
		}

		if (aUnlockedNewChallenge)
		{
			if (IsScaryPotterLevel())
			{
				mPlayerInfo->mHasNewScaryPotter = 1;
			}
			else
			{
				mPlayerInfo->mHasNewIZombie = 1;
			}
		}
	}
	else if (IsCustomMinigame(mGameMode))
	{
		mPlayerInfo->IncrementCustomMinigameRecord(mGameMode);
	}
	else
	{
		aUnlockedNewChallenge = !HasBeatenChallenge(mGameMode);
		mPlayerInfo->mChallengeRecords[GetCurrentChallengeIndex()]++;

		if (aUnlockedNewChallenge && HasFinishedAdventure())
		{
			int aNumTrophies = GetNumTrophies(ChallengePage::CHALLENGE_PAGE_CHALLENGE);
			if (aNumTrophies <= 17)
			{
				mPlayerInfo->mHasNewMiniGame = 1;
			}
		}

		int aNumTrophies = GetNumTrophies(ChallengePage::CHALLENGE_PAGE_CHALLENGE);
		if (aNumTrophies == 20)
			ReportAchievement::GiveAchievement(this, BeyondTheGrave, false);
	}

	if ((IsAdventureMode() || IsSurvivalMode()) && !IsScaryPotterLevel() && !IsWhackAZombieLevel()) {
		if (mBoard->StageIsDayWithPool() && !mBoard->mPeaShooterUsed) {
			ReportAchievement::GiveAchievement(this, DontPea, false);
		} else if (mBoard->StageHasRoof() && !mBoard->HasConveyorBeltSeedBank() && !mBoard->mCatapultPlantsUsed) {
			ReportAchievement::GiveAchievement(this, Grounded, false);
		} else if (mBoard->StageIsDayWithoutPool() && mBoard->mMushroomAndCoffeeBeansOnly) {
			ReportAchievement::GiveAchievement(this, GoodMorning, false);
		}
		if (mBoard->StageIsNight() && !mBoard->mMushroomsUsed) {
			ReportAchievement::GiveAchievement(this, NoFungusAmongUs, false);
		}
	}

	WriteCurrentUserConfig();

	return aUnlockedNewChallenge;
}

void LawnApp::CheckForGameEnd()
{
	if (mBoard == nullptr || UsesRelayCombatRules() || !mBoard->mLevelComplete)
		return;

	SavePlantStars();

	bool aUnlockedNewChallenge = UpdatePlayerProfileForFinishingLevel();
	if (!IsRelayRoomMatch() && !UsesRelayCombatRules())
		mRelayProfileSync.RequestSync(*this, RelayProfileSync::Trigger::AutoPostMatch);

	if (IsAdventureMode())
	{
		int aLevel = mBoard->mLevel;
		KillBoard();

		if (IsFirstTimeAdventureMode() && aLevel < 50)
		{
			ShowAwardScreen(AwardType::AWARD_FORLEVEL, true);
		}
		else if (aLevel == FINAL_LEVEL)
		{
			if (mPlayerInfo->mFinishedAdventure == 1)
			{
				ShowAwardScreen(AwardType::AWARD_FORLEVEL, true);
			}
			else
			{
				ShowAwardScreen(AwardType::AWARD_CREDITS_ZOMBIENOTE, true);
			}
		}
		else if (aLevel == 9 || aLevel == 19 || aLevel == 29 || aLevel == 39 || aLevel == 49)
		{
			ShowAwardScreen(AwardType::AWARD_FORLEVEL, true);
		}
		else if (HasUnshownAchievements(mPlayerInfo))
		{
			ShowAwardScreen(AwardType::AWARD_ACHIEVEMENTONLY, true);
		}
		else
		{
			PreNewGame(mGameMode, false);
		}
	}
	else if (IsSurvivalMode())
	{
		if (mBoard->IsFinalSurvivalStage())
		{
			KillBoard();

			if (aUnlockedNewChallenge && HasFinishedAdventure())
			{
				ShowAwardScreen(AwardType::AWARD_FORLEVEL, true);
			}
			else if (HasUnshownAchievements(mPlayerInfo))
			{
				ShowAwardScreen(AwardType::AWARD_ACHIEVEMENTONLY, true);
			}
			else
			{
				ShowChallengeScreen(ChallengePage::CHALLENGE_PAGE_SURVIVAL);
			}
		}
		else
		{
			mBoard->mChallenge->mSurvivalStage++;
			KillGameSelector();
			mBoard->InitSurvivalStage();
		}
	}
	else if (IsPuzzleMode())
	{
		KillBoard();

		if (aUnlockedNewChallenge)
		{
			ShowAwardScreen(AwardType::AWARD_FORLEVEL, true);
		}
		else if (HasUnshownAchievements(mPlayerInfo))
		{
			ShowAwardScreen(AwardType::AWARD_ACHIEVEMENTONLY, true);
		}
		else
		{
			ShowChallengeScreen(ChallengePage::CHALLENGE_PAGE_PUZZLE);
		}
	}
	else
	{
		KillBoard();

		if (aUnlockedNewChallenge && HasFinishedAdventure())
		{
			ShowAwardScreen(AwardType::AWARD_FORLEVEL, true);
		}
		else if (HasUnshownAchievements(mPlayerInfo))
		{
			ShowAwardScreen(AwardType::AWARD_ACHIEVEMENTONLY, true);
		}
		else
		{
			ShowChallengeScreen(ChallengePage::CHALLENGE_PAGE_CHALLENGE);
		}
	}
}

void LawnApp::UpdatePlayTimeStats()
{
	static int aLastTime = -1;

	int aTickCount = SDL_GetTicks();
	int aSession = (aTickCount - aLastTime) / 1000;

	if (mPlayerInfo && !mPlayerInfo->mHasUsedCheatKeys && !mDebugKeysEnabled && mCheatKeys)
	{
		mPlayerInfo->mHasUsedCheatKeys = 1;
	}

	if (aLastTime == -1)
	{
		aLastTime = aTickCount;
		return;
	}

	if (aSession > 0)
	{
		aLastTime = aTickCount;

		if ((mBoard == nullptr || !mBoard->mPaused) && mHasFocus && mLastTimerTime - mLastUserInputTick <= 10000)
		{
			mPlayTimeActiveSession += aSession;

			if (mBoard)
			{
				mBoard->mPlayTimeActiveLevel += aSession;
			}

			if (mPlayerInfo)
			{
				mPlayerInfo->mPlayTimeActivePlayer += aSession;
			}
		}
		else
		{
			mPlayTimeInactiveSession += aSession;

			if (mBoard)
			{
				mBoard->mPlayTimeInactiveLevel += aSession;
			}

			if (mPlayerInfo)
			{
				mPlayerInfo->mPlayTimeInactivePlayer += aSession;
			}
		}
	}
}

void LawnApp::UpdateFrames()
{
	PerfBenchP4::OnAppUpdate(*this);
	// Offline games have no relay update to reclaim completed voices.
	std::erase_if(mRelayBattleSamples, [](const BattleVoice& voice) {
		if (voice.sample->IsPlaying()) return false;
		voice.sample->Release();
		return true;
	});
	if (mRelayUpdate)
	{
		mRelayUpdate->Poll(GetDialog(DIALOG_RELAY_UPDATE) != nullptr);
		if (mRelayUpdate->PendingPopup())
			ShowRelayUpdateDialog();
	}

#ifdef PVZ_RELAY_ONLINE
	if (RelayOnline::RefreshAfterRetired())
		mRelayLobbyNotice = RelayServerError(*this, "SERVER_RETIRED");
	RelayOnline::UpdateDirectory();
	if (RelayOnline::Selected().address.empty() && !RelayOnline::OfficialServers().empty())
		RelayOnline::Select(RelayOnline::OfficialServers().front());
	if (mGameSelector && mGameScene == SCENE_MENU && RelayOnline::HasCloudSaveKey() &&
		!RelayOnline::Selected().address.empty() &&
		mMenuProfileSyncDirVersion != RelayOnline::DirectoryVersion())
	{
		mMenuProfileSyncDirVersion = RelayOnline::DirectoryVersion();
		mRelayProfileSync.RequestSync(*this, RelayProfileSync::Trigger::AutoLobby);
	}
#endif
	mRelayProfileSync.Poll(*this);

	if (mRelay && mRelay->IsRoom())
		UpdateRelayRoom();

	if ((!mActive || mMinimized) && mBoard)
	{
		mBoard->ResetFPSStats();
	}

#ifdef PVZ_DEBUG
	UpdatePlayTimeStats();
#endif

	int aUpdateCount = 1;
	if (gSlowMo)
	{
		++gSlowMoCounter;
		if (gSlowMoCounter < 4)
		{
			aUpdateCount = 0;
		}
		else
		{
			gSlowMoCounter = 0;
		}
	}
	else if (gFastMo)
	{
		aUpdateCount = 20;
	}

	for (int i = 0; i < aUpdateCount; i++)
	{
		mAppCounter++;

		if (mBoard)
		{
			mBoard->ProcessDeleteQueue();
			if (mRelay && !mRelay->IsRoom())
				mRelay->Update(*mBoard);
		}
		if (mLoadingThreadCompleted && mEffectSystem)
		{
			mEffectSystem->ProcessDeleteQueue();
		}

		SexyApp::UpdateFrames();

		mMusic->MusicUpdate();

		CheckForGameEnd();
	}
}

void LawnApp::ToggleSlowMo()
{
	gSlowMoCounter = 0;
	gSlowMo = !gSlowMo;
	gFastMo = false;
}

void LawnApp::ToggleFastMo()
{
	gSlowMo = false;
	gFastMo = !gFastMo;
}

void LawnApp::LoadGroup(const char* theGroupName, int theGroupAveMsToLoad)
{
	PerfTimer aTimer;
	aTimer.Start();

	mResourceManager->StartLoadResources(theGroupName);
	while (!mShutdown && !mCloseRequest && !mLoadingFailed && PvzpLoadNextResource())
	{
		mCompletedLoadingThreadTasks += theGroupAveMsToLoad;
	}

	if (mShutdown || mCloseRequest)
		return;

	if (mResourceManager->HadError() || !ExtractResourcesByName(mResourceManager.get(), theGroupName))
	{
		ShowResourceError();
		mLoadingFailed = true;
	}
}

void LawnApp::LoadingThreadProc()
{
	if (!PvzpLoadResources("LoaderBar"))
		return;

	PvzpStringListLoad("Properties/LawnStrings.txt");
	PvzpStringListReadFile("Properties/ZombatarTOS.txt");

	// Load localized properties AFTER LawnStrings so they can override string values
	LoadProperties("properties/default.xml", false, false);
	LoadProperties("properties/Layout.xml", false, false);
	LoadProperties("properties/pvz-portable.xml", false, false);

	if (mTitleScreen)
	{
		mTitleScreen->mLoaderScreenIsLoaded = true;
	}

	const char* groups[] = { "LoadingFonts", "LoadingImages", "LoadingSounds" };
	int group_ave_ms_to_load[] = { 54, 9, 54 };
	for (int i = 0; i < 3; i++)
	{
		mNumLoadingThreadTasks += mResourceManager->GetNumResources(groups[i]) * group_ave_ms_to_load[i];
	}
	mNumLoadingThreadTasks += 636;
	mNumLoadingThreadTasks += GetNumPreloadingTasks();
	mNumLoadingThreadTasks += Music::MUSIC_LOADING_TASKS;

	PerfTimer aTimer;
	aTimer.Start();

	PvzpHesitationBracket aHesitationResources("Resources");

	LoadGroup("LoadingImages", 9);
	LoadGroup("LoadingFonts", 54);
	if (mLoadingFailed || mShutdown || mCloseRequest)
		return;
	mDefaultFont = FONT_PICO129; // framework widgets fall back to this when no font is set

	aHesitationResources.EndBracket();
	PvzpLogLn("loading '{}' {} ms", "resources", static_cast<int>(aTimer.GetDuration()));

	mMusic->MusicInit();
	// aDuration goes unused
	//int aDuration = max(aTimer.GetDuration(), 0.0);
	aTimer.Start();

	mPoolEffect = std::make_unique<PoolEffect>();
	mPoolEffect->PoolEffectInitialize();
	mZenGarden = std::make_unique<ZenGarden>();
	mReanimatorCache = std::make_unique<ReanimatorCache>();
	mReanimatorCache->ReanimatorCacheInitialize();
	PvzpFoleyInitialize(gLawnFoleyParamArray, LENGTH(gLawnFoleyParamArray));

	PvzpLogLn("loading '{}' {} ms", "stuff", static_cast<int>(aTimer.GetDuration()));
	aTimer.Start();

	TrailLoadDefinitions(gLawnTrailArray, LENGTH(gLawnTrailArray));
	PvzpLogLn("loading '{}' {} ms", "trail", static_cast<int>(aTimer.GetDuration()));
	aTimer.Start();

	PvzpParticleLoadDefinitions(gLawnParticleArray, LENGTH(gLawnParticleArray));
	//aDuration = max(aTimer.GetDuration(), 0.0);
	aTimer.Start();

	PreloadForUser();
	if (mLoadingFailed || mShutdown || mCloseRequest)
		return;

	//aDuration = max(aTimer.GetDuration(), 0.0);
	aTimer.Start();

	GetNumPreloadingTasks();
	LoadGroup("LoadingSounds", 54);
}

void LawnApp::FastLoad(GameMode theGameMode)
{
	if (!mShutdown)
	{
		mWidgetManager->RemoveWidget(mTitleScreen.get());
		SafeDeleteWidget(mTitleScreen.release());

		PreNewGame(theGameMode, false);
	}
}

void LawnApp::LoadingThreadCompleted()
{
}

void LawnApp::ShowRelayDialog()
{
	auto* aDialog = new RelayDialog(this);
	CenterDialog(aDialog, aDialog->mWidth, aDialog->mHeight);
	AddDialog(DIALOG_RELAY, aDialog);
	aDialog->KeyDown(KEYCODE_TAB);
}

void LawnApp::ShowRelayLobby()
{
	mRelayUpdate->CheckOnSceneChange();
	auto* aDialog = new RelayLobbyDialog(this);
	CenterDialog(aDialog, aDialog->mWidth, aDialog->mHeight);
	AddDialog(DIALOG_RELAY_LOBBY, aDialog);
	mWidgetManager->SetFocus(aDialog);
}

void LawnApp::ShowRelayCloudCenter()
{
#ifdef PVZ_RELAY_ONLINE
	if (GetDialog(DIALOG_RELAY))
		return;
	mRelayUpdate->CheckOnSceneChange();
	auto* aDialog = new RelayCloudResumeDialog(this);
	CenterDialog(aDialog, aDialog->mWidth, aDialog->mHeight);
	AddDialog(DIALOG_RELAY, aDialog);
	mWidgetManager->SetFocus(aDialog);
#else
	ShowRelayLobby();
#endif
}

void LawnApp::ShowCoopStage()
{
	auto* aLobby = GetDialog(DIALOG_RELAY_LOBBY);
	auto* aModal = mWidgetManager->mBaseModalWidget;
	const bool aDialogOpen = aModal && aModal != aLobby;
	if (!mCoopStageWidget)
	{
		if (aLobby)
			aLobby->SetVisible(false);
		mCoopStageWidget = std::make_unique<CoopStageWidget>(this);
		mWidgetManager->AddWidget(mCoopStageWidget.get());
		if (aDialogOpen)
			mWidgetManager->PutBehind(mCoopStageWidget.get(), aModal);
	}
	if (!aDialogOpen)
		mWidgetManager->SetFocus(mCoopStageWidget.get());
}

void LawnApp::KillCoopStage()
{
	if (mCoopStageWidget)
	{
		// The local chooser shares this dialog ID and survives non-P2 room updates.
		KillDialog(Dialogs::DIALOG_IMITATER);
		StopSpectatorBattleSamples();
		RelaySpectatorView::SyncCoopLoopingAudio(*this, 0);
		if (mCoopFinishAudioMatch)
		{
			mSoundSystem->StopFoleyImmediately(FOLEY_WINMUSIC);
			mCoopFinishAudioMatch = 0;
		}
		SetCursor(CURSOR_POINTER);
		mWidgetManager->RemoveWidget(mCoopStageWidget.get());
		mCoopStageWidget.reset();
		if (!IsRelayRoomMatch() && !mAugmentTestActive)
			MapThemeManager::Reset();
		if (!mShutdown)
			mRelayUpdate->CheckOnSceneChange();
		if (!mShutdown && mGameSelector)
			mMusic->MakeSureMusicIsPlaying(MUSIC_TUNE_TITLE_CRAZY_DAVE_MAIN_THEME);
	}
	if (auto* aLobby = GetDialog(DIALOG_RELAY_LOBBY))
		aLobby->SetVisible(true);
}

void LawnApp::CheckRelayVersionError(std::string_view error)
{
	if (error == "VERSION" || error == "VERSION_OUTDATED" || error == "PROTOCOL_MISMATCH")
		mRelayUpdate->CheckNow();
}

void LawnApp::ShowRelayUpdateDialog()
{
	if (!HasOptionalUpdate() || mShutdown || !mActive || mMinimized || mBoard || mSeedChooserScreen ||
		mCoopStageWidget || IsRelayRoomMatch() || GetDialog(DIALOG_RELAY_UPDATE) ||
		(mRelay && (mRelay->SpectatorTarget() || (mRelay->IsRoomConnected() && mRelay->GetRoom().phase != 'W'))))
		return;
	auto* lobby = GetDialog(DIALOG_RELAY_LOBBY);
	if (lobby ? (!lobby->mVisible || GetDialogCount() != 1 || mWidgetManager->mBaseModalWidget != lobby) :
		(!mGameSelector || mGameScene != SCENE_MENU || !mGameSelector->CanRevealAugmentTest() || mWidgetManager->mBaseModalWidget))
		return;
	mRelayUpdate->PopupShown();
	auto* aDialog = new RelayUpdateDialog(this);
	CenterDialog(aDialog, aDialog->mWidth, aDialog->mHeight);
	AddDialog(DIALOG_RELAY_UPDATE, aDialog);
	mWidgetManager->SetFocus(aDialog);
}

RelayUpdate::Manager& LawnApp::GetRelayUpdate()
{
	return *mRelayUpdate;
}

const RelayUpdate::Manager& LawnApp::GetRelayUpdate() const
{
	return *mRelayUpdate;
}

bool LawnApp::HasOptionalUpdate() const
{
	return mRelayUpdate && mRelayUpdate->HasUpdate();
}

bool LawnApp::IsRelayRoomMatch() const
{
	return mRelayMatchId != 0;
}

bool LawnApp::IsRelayScoreMode() const
{
	return (mAugmentTestActive && mAugmentTest.runMode == AugmentTestRunMode::Score) ||
		((IsRelayRoomMatch() || mCoopStageWidget != nullptr) && mRelay && mRelay->IsScoreMode());
}

int LawnApp::GetVisibleDialogCount() const
{
	int aCount = 0;
	for (const auto& [aId, aDialog] : mDialogMap)
	{
		(void)aId;
		if (!aDialog || !aDialog->mVisible)
			continue;
		++aCount;
	}
	return aCount;
}

const RelayPerkState& LawnApp::GetRelayPerks() const
{
	if (mPlantCombatOwner > 0 && IsRelayRoomMatch() && mRelay)
	{
		const auto& room = mRelay->GetRoom();
		if (mPlantCombatOwner != room.self)
		{
			const auto member = std::ranges::find(room.members, mPlantCombatOwner, &RelayClient::RoomMember::seat);
			if (member != room.members.end())
				return member->heldAugments;
			static const RelayPerkState empty;
			return empty;
		}
	}
	return mRelayPerks;
}

bool LawnApp::IsLanAugmentTest() const
{
	return IsRelayRoomMatch() && mRelay && mRelay->IsRoom() &&
		mRelay->GetRoom().serverAddress.empty() && mRelay->GetRoom().name == "Hex Test";
}

bool LawnApp::IsAugmentTestLootBlocked() const
{
	return RelayCoinRules::AugmentTestLootBlocked(mAugmentTestActive, IsLanAugmentTest());
}

void LawnApp::ShowAugmentTest()
{
	if ((!mAugmentTestEnabled && !IsLanAugmentTest()) || GetDialog(DIALOG_AUGMENT_TEST) ||
		(mRelay && (!IsLanAugmentTest() || mGameScene != SCENE_PLAYING || mRelay->SpectatorTarget())))
		return;

	auto* aDialog = new AugmentTestDialog(this);
	CenterDialog(aDialog, 712, 520);
	AddDialog(DIALOG_AUGMENT_TEST, aDialog);
	mWidgetManager->SetFocus(aDialog);
}

void LawnApp::ShowAugmentTestDraft(int theMode, int thePlantQueue, int theHexQueue)
{
	if (!mAugmentTestEnabled || GetDialog(DIALOG_AUGMENT_TEST_DRAFT))
		return;
	KillDialog(DIALOG_AUGMENT_TEST);
	auto* aDialog = new AugmentTestDraftDialog(
		this, static_cast<AugmentTestDraftDialog::Mode>(theMode), thePlantQueue, theHexQueue);
	AddDialog(DIALOG_AUGMENT_TEST_DRAFT, aDialog);
	mWidgetManager->SetFocus(aDialog);
}

void LawnApp::ApplyAugmentTestPerks()
{
	mRelayPerks = {};
	for (const auto& aPerk : mAugmentTest.perks)
		for (int i = 0; i < aPerk.level; ++i)
		{
			if (aPerk.definition->effect == RelayPerkEffect::Transmutation)
				ResolveTransmutation(*aPerk.definition, aPerk.quality, mAugmentTest.seeds);
			else
				AddRelayPerk(*aPerk.definition, aPerk.quality);
		}
}

int LawnApp::LanAugmentTestFlags() const
{
	const auto& aPerks = GetRelayPerks();
	return (aPerks.HasEffect(RelayPerkEffect::SunShroomColonyResonance, SEED_SUNSHROOM) ? 1 : 0) |
		(aPerks.HasEffect(RelayPerkEffect::IceShroomAbsoluteZero, SEED_ICESHROOM) ? 2 : 0) |
		(aPerks.HasEffect(RelayPerkEffect::IceShroomGlacialEpoch, SEED_ICESHROOM) ? 4 : 0);
}

bool LawnApp::ApplyLanAugmentTestSetup()
{
	if (!IsLanAugmentTest() || !mBoard || mGameScene != SCENE_PLAYING || mRelay->SpectatorTarget() ||
		mRelay->BlocksBattle() || mRelay->ReservedSun() != 0 || mAugmentTest.seeds.empty())
		return false;

	auto anOldPerks = mRelayPerks;
	ApplyAugmentTestPerks();
	if (!mRelay->QueueLanAugmentTestFlags(LanAugmentTestFlags()))
	{
		mRelayPerks = std::move(anOldPerks);
		return false;
	}

	mAugmentTestStars = mAugmentTest.stars;
	mRelayOwnedSeeds = mAugmentTest.seeds;
	mLanAugmentTestNoSeedCooldown = mAugmentTest.noSeedCooldown;
	mBoard->RefreshSeedPacketFromCursor();
	mBoard->mSunMoney = mAugmentTest.sun;
	auto& aBank = *mBoard->mSeedBank;
	aBank.mSlotMachinePlantings = 0;
	for (int i = 0; i < aBank.mNumPackets; ++i)
	{
		auto aSeed = static_cast<size_t>(i) < mRelayOwnedSeeds.size() ? mRelayOwnedSeeds[i] : SEED_NONE;
		if (mBoard->HasLightningNight() || (mBoard->HasFullPool() && !mBoard->HasFrozenPool()) || mBoard->HasWaterwayLockedLilyPad())
		{
			const auto aCounter = ((mBoard->HasFullPool() && !mBoard->HasFrozenPool()) || mBoard->HasWaterwayLockedLilyPad()) ? SEED_LILYPAD : SEED_PLANTERN;
			if (i == mBoard->StageLockedSlot(aBank.mNumPackets))
				aSeed = aCounter;
			else if (aSeed == aCounter)
				aSeed = SEED_NONE;
		}
		const auto anImitater = aSeed == SEED_IMITATER ? mAugmentTest.imitater : SEED_NONE;
		auto& aPacket = aBank.mSeedPackets[i];
		aPacket.ResetRelaySlotMachine();
		if (aPacket.mPacketType == aSeed && aPacket.mImitaterType == anImitater)
			continue;
		if (aSeed == SEED_NONE)
		{
			aPacket.mPacketType = SEED_NONE;
			aPacket.mImitaterType = SEED_NONE;
			aPacket.Deactivate();
			continue;
		}
		Plant::PreloadPlantResources(aSeed == SEED_IMITATER ? anImitater : aSeed);
		aPacket.SetPacketType(aSeed, anImitater);
		aPacket.Activate();
	}
	mBoard->mChosenSeedSlot = -1;
	mBoard->mChosenPlant = SEED_NONE;
	mBoard->SelectChosenPlant();
	mBoard->MarkDirty();
	return true;
}

void LawnApp::StartAugmentTest(bool theBaseline)
{
	const int aSavedSimSelfTrophy = theBaseline ? 0 : mAugmentTest.simSelfTrophy;
	const int aSavedSimTeammateTrophyPct = theBaseline ? 0 : mAugmentTest.simTeammateTrophyPct;
	KillDialog(DIALOG_AUGMENT_TEST);
	KillGameSelector();
	KillBoard();
	mAugmentTest.simSelfTrophy = aSavedSimSelfTrophy;
	mAugmentTest.simTeammateTrophyPct = aSavedSimTeammateTrophyPct;
	SRand(9467);
	mGameMode = GAMEMODE_ADVENTURE;
	mBoardResult = BOARDRESULT_NONE;
	mGameScene = SCENE_LEVEL_INTRO;
	MakeNewBoard();
	mAugmentTestActive = true;
	mAugmentTestPaused = false;
	mAugmentTestStep = false;
	mAugmentTestBaseline = theBaseline;
	mAugmentTestStars = mAugmentTest.stars;
	if (!theBaseline)
		ApplyAugmentTestPerks();
	mBoard->mBoardRandSeed = 9467;
	mBoard->InitTestRunMode();
	mBoard->InitLevel();
	auto aTestSeeds = mAugmentTest.seeds;
	SeedType aLockedSeed = ((mBoard->HasFullPool() && !mBoard->HasFrozenPool()) || mBoard->HasWaterwayLockedLilyPad()) ? SEED_LILYPAD :
		mBoard->HasLightningNight() ? SEED_PLANTERN : SEED_NONE;
	if (mBoard->HasGiantTossArenaMutator())
	{
		const bool aHasBlover = std::ranges::find(aTestSeeds, SEED_BLOVER) != aTestSeeds.end();
		const bool aHasUmbrella = std::ranges::find(aTestSeeds, SEED_UMBRELLA) != aTestSeeds.end();
		const auto aCounter = (aHasBlover == aHasUmbrella ? Rand(2) == 0 : aHasBlover) ? SEED_BLOVER : SEED_UMBRELLA;
		std::erase(aTestSeeds, aCounter);
		if (mBoard->BonusSlotIndex() >= 0)
			aLockedSeed = aCounter;
		else
		{
			const auto aSlotCount = static_cast<size_t>(mBoard->mSeedBank->mNumPackets);
			if (aTestSeeds.size() >= aSlotCount)
				aTestSeeds.resize(aSlotCount - 1);
			aTestSeeds.push_back(aCounter);
		}
	}
	const int aLockedSlot = aLockedSeed == SEED_NONE ? -1 : mBoard->StageLockedSlot(mBoard->mSeedBank->mNumPackets);
	if (aLockedSlot >= 0)
		std::erase(aTestSeeds, aLockedSeed);
	if (!mBoard->HasConveyorBeltSeedBank())
	{
		for (int i = 0; i < static_cast<int>(aTestSeeds.size()); ++i)
		{
			const int aSlot = i + (aLockedSlot >= 0 && i >= aLockedSlot);
			if (aSlot >= mBoard->mSeedBank->mNumPackets)
				break;
			const auto aSeed = aTestSeeds[i];
			Plant::PreloadPlantResources(aSeed);
			const auto anImitater = aSeed == SEED_IMITATER ? mAugmentTest.imitater : SEED_NONE;
			if (anImitater != SEED_NONE)
				Plant::PreloadPlantResources(anImitater);
			mBoard->mSeedBank->mSeedPackets[aSlot].SetPacketType(aSeed, anImitater);
			mBoard->mSeedBank->mSeedPackets[aSlot].Activate();
		}
	}
	if (aLockedSlot >= 0)
	{
		Plant::PreloadPlantResources(aLockedSeed);
		auto& aPacket = mBoard->mSeedBank->mSeedPackets[aLockedSlot];
		aPacket.SetPacketType(aLockedSeed, SEED_NONE);
		aPacket.Activate();
	}
	mBoard->ApplyRelayOpeningResources();
	mBoard->InitTestRunMode();
	mBoard->mSodPosition = 1000;
	mBoard->mShowShovel = true;
	mBoard->mSeedBank->Move(SEED_BANK_OFFSET_X_END, 0);
	mBoard->mCutScene->PreloadResources();
	mBoard->RemoveCutsceneZombies();
	if (mAugmentTest.deployMowers)
		mBoard->InitLawnMowers();
	if (mAugmentTest.stage == AugmentTestStage::Standard)
		StartPlaying();
	else
		mBoard->mCutScene->StartAugmentTestIntro();
}

bool LawnApp::IsLeavingRelayRoom() const
{
	return mRelayLeavingRoom;
}

void LawnApp::LeaveRelayRoom()
{
	if (!mRelay || !mRelay->IsRoom() || mRelayLeavingRoom || mRelayCancelStart)
		return;

	const auto& aRoom = mRelay->GetRoom();
	const bool aHost = aRoom.coopRole != RelayCoop::Role::P2 && aRoom.self != 0 && aRoom.self == aRoom.host;
	const bool aLocalHost = aHost && aRoom.serverAddress.empty();
	if (aLocalHost && (aRoom.phase == 'L' || aRoom.phase == 'C'))
	{
		mRelayCancelStart = true;
		if (mRelay->IsRoomConnected())
			mRelay->SendRoomCommand(std::format("CANCEL {}", aRoom.match));
		return;
	}

	mRelayLeavingRoom = true;
	mRelayPendingReturnToLobby = false;
	mRelayDismissedFinishActive = false;
	mRelayDismissedFinishMatchId = 0;
	mRelayAvatarCache.ClearGpuCache();
	if (!mAugmentTestActive)
		MapThemeManager::Reset();
	mRelay->SendRoomCommand(aLocalHost ? "CLOSE" : "LEAVE");
}

void LawnApp::RequestReturnToRelayWaitingRoomFromFinish()
{
	if (!mRelay || !mRelay->IsRoom() || mRelayLeavingRoom)
		return;
	const auto& aRoom = mRelay->GetRoom();
	if (aRoom.phase != 'F' ||
		(aRoom.finish != RelayClient::FinishKind::Victory &&
		 aRoom.finish != RelayClient::FinishKind::Defeat))
		return;
	mResultClock.acknowledged = true;
	mRelayDismissedFinishActive = true;
	mRelayDismissedFinishMatchId = aRoom.match;
	mRelayPendingReturnToLobby = true;
}

void LawnApp::ConfirmRelayReady()
{
	if (mRelayPickedSeeds || mRelayLeavingRoom || mRelayCancelStart || !mRelay->IsRoomConnected() || mRelay->GetRoom().phase != 'C')
		return;

	mRelayPickedSeeds = true;
	SendRelayReady();
}

void LawnApp::SendRelayReady()
{
	if (IsLanAugmentTest())
		mRelay->SendRoomCommand(std::format("TESTHEX {} {}", mRelayMatchId, LanAugmentTestFlags()));
	mRelay->SendRoomCommand(std::format("PICK {}", mRelayMatchId));
}

void LawnApp::LoadRelayRoomMatch()
{
	mRelayCoopOpeningWaitUntil = 0;
	KillDialog(DIALOG_RELAY);
	KillDialog(DIALOG_RELAY_LOBBY);
	KillGameSelector();

	const auto& aRoom = mRelay->GetRoom();
	const bool aFirstStage = !mRelayPlayerInfo || !aRoom.hasStage || aRoom.stage.index <= 1;
	if (aFirstStage)
	{
		if (!mRelaySoloPlayerInfo)
			mRelaySoloPlayerInfo = mPlayerInfo;
		mRelayPerks = {};
		mRelayOwnedSeeds.clear();
		mScoreKillValueBpAccum = 0;
		mRelayPlayerInfo = std::make_unique<PlayerInfo>();
		mRelayPlayerInfo->mId = 0;
		mRelayPlayerInfo->mUseSeq = 0;
		mRelayPlayerInfo->mPurchases[StoreItem::STORE_ITEM_POOL_CLEANER] = 1;
		mRelayPlayerInfo->mPurchases[StoreItem::STORE_ITEM_ROOF_CLEANER] = 1;
		mPlayerInfo = mRelayPlayerInfo.get();
	}
	else
	{
		KillBoard();
		mRelayPickedSeeds = false;
		mRelayCancelStart = false;
	}

	const int aSlotUpgrades = std::clamp((aRoom.hasProgress ? aRoom.level : 1) - 1, 0, 4);
	mRelayPlayerInfo->mPurchases[StoreItem::STORE_ITEM_PACKET_UPGRADE] = aSlotUpgrades;
	if (auto aRestore = mRelay->TakePendingRestoreBuild())
		ApplyRelayRestoreBuild(*aRestore);
	if (IsLanAugmentTest())
	{
		mAugmentTestStars = mAugmentTest.stars;
		mLanAugmentTestNoSeedCooldown = mAugmentTest.noSeedCooldown;
		mRelayOwnedSeeds = mAugmentTest.seeds;
	}

	mGameMode = GAMEMODE_ADVENTURE;
	mBoardResult = BOARDRESULT_NONE;
	mGameScene = SCENE_LEVEL_INTRO;
	MakeNewBoard();
	mRelay->NotifyBoardRebuilt();
	if (IsLanAugmentTest())
		ApplyAugmentTestPerks();
	mBoard->InitLevel();
	mBoard->mSodPosition = 1000;
	mBoard->mSunMoney = 0;
	mBoard->mSeedBank->Move(SEED_BANK_OFFSET_X_END, 0);
	const auto aMenuLabel = aRoom.self == aRoom.host && aRoom.serverAddress.empty()
		? GetString("RELAY_MATCH_CANCEL", "Cancel Start")
		: GetString("RELAY_MATCH_ROOM_LEAVE", "Leave Room");
	if (mBoard->IsCoopHost())
	{
		const auto menu = CoopHudView::MenuRect(*this);
		mBoard->mMenuButton->SetLabel("[MENU_BUTTON]");
		mBoard->mMenuButton->Resize(menu.mX, menu.mY, menu.mWidth, menu.mHeight);
	}
	else
	{
		const int aMenuWidth = GetStoneButtonWidth(158, aMenuLabel);
		mBoard->mMenuButton->SetLabel(aMenuLabel);
		mBoard->mMenuButton->Resize(mWidth - 2 - aMenuWidth, -10, aMenuWidth, 46);
	}
	mBoard->mCutScene->PreloadResources();
	mRelayMowersGranted = false;
}

void LawnApp::ApplyRelayRestoreBuild(const RelayCloudSave::RestoreBuild& theBuild)
{
	mRelayOwnedSeeds.clear();
	for (const int aSeedInt : theBuild.ownedSeeds)
	{
		const auto aSeed = static_cast<SeedType>(aSeedInt);
		if (IsChooserSeed(aSeed) && std::ranges::find(mRelayOwnedSeeds, aSeed) == mRelayOwnedSeeds.end())
			mRelayOwnedSeeds.push_back(aSeed);
	}
	mRelayPerks = {};
	const auto aDefinitions = GetRelayPerkDefinitions();
	for (const auto& [aQualityInt, aPerkId, transformed] : theBuild.heldAugments)
	{
		if (aQualityInt < 1 || aQualityInt > 3)
			continue;
		const auto aPerk = std::ranges::find(aDefinitions, aPerkId, &RelayPerkDefinition::id);
		if (aPerk != aDefinitions.end())
			mRelayPerks.AddLevel(*aPerk, static_cast<RelayPerkQuality>(aQualityInt), transformed);
	}
	mRelayPerks.SetTransmutationUsed(theBuild.transmutationUsed);
	if (mRelayPlayerInfo)
	{
		const int aSlotUpgrades = std::clamp(theBuild.baseSeedSlots - 6, 0, 4);
		mRelayPlayerInfo->mPurchases[StoreItem::STORE_ITEM_PACKET_UPGRADE] = aSlotUpgrades;
	}
	if (mBoard)
	{
		if (theBuild.baseSeedSlots >= 6 && theBuild.baseSeedSlots <= SEEDBANK_BASE_MAX)
			mBoard->mRelayStageSeedSlots = theBuild.baseSeedSlots;
		if (theBuild.bonusSlotIndex >= 0 && mBoard->ActivateBottomlessPocket() && mBoard->mSeedBank)
			mBoard->mSeedBank->UpdateWidth();
	}
	mRelaySkipStageRewards = theBuild.skipStageRewards;
}

bool LawnApp::ConsumeRelaySkipStageRewards()
{
	return std::exchange(mRelaySkipStageRewards, false);
}

bool LawnApp::ShouldReportCloudLoadout(std::string_view theRunId, int theStageIndex) const
{
	if (theRunId.empty() || theStageIndex < 0)
		return false;
	return mCloudLoadoutReportedRunId != theRunId || mCloudLoadoutReportedStage != theStageIndex;
}

void LawnApp::MarkCloudLoadoutReported(std::string_view theRunId, int theStageIndex)
{
	mCloudLoadoutReportedRunId = std::string(theRunId);
	mCloudLoadoutReportedStage = theStageIndex;
}

void LawnApp::PollCloudSaveStatusFeedback()
{
	if (!mRelay || !mRelay->IsRoom())
		return;
	const auto now = SDL_GetTicks();
	if (mCloudSaveRetryPending && now >= mCloudSaveRetryPendingUntil)
		mCloudSaveRetryPending = false;
	if (auto status = mRelay->PollCloudSaveToast())
	{
		if (status->kind == RelayCloudSave::StatusKind::Saved)
		{
			mCloudSaveRetryPending = false;
			mCloudSaveToastText = std::vformat(
				GetString("RELAY_CLOUD_TOAST_SAVED", "Cloud save auto-saved (Code: {})"),
				std::make_format_args(status->saveCode));
			mCloudSaveToastUntil = now + 5000;
		}
		else if (status->kind == RelayCloudSave::StatusKind::Failed)
		{
			mCloudSaveRetryPending = false;
		}
	}
}

void LawnApp::DrawCloudSaveOverlay(Graphics* g, bool theAllowRetryButton, int theMouseX, int theMouseY)
{
	mRelayProfileSync.DrawToast(*this, g);
	if (!mRelay || !mRelay->IsRoom())
		return;
	PollCloudSaveStatusFeedback();
	const auto& aRoom = mRelay->GetRoom();
	if (aRoom.serverAddress.empty())
		return;
	const auto now = SDL_GetTicks();
	const bool hasToast = !mCloudSaveToastText.empty() && now < mCloudSaveToastUntil;
	const bool showRetry = theAllowRetryButton &&
		aRoom.phase == 'C' &&
		aRoom.self == aRoom.host &&
		aRoom.coopRole != RelayCoop::Role::P2 &&
		!aRoom.observerSeat &&
		aRoom.cloudSaveStatus.kind == RelayCloudSave::StatusKind::Failed &&
		aRoom.cloudRetryAvailable;
	if (!hasToast && !showRetry)
		return;

	const auto hud = RelayCloudSaveLayout::ComputeInGameCloudHud(BOARD_WIDTH, BOARD_HEIGHT, hasToast, showRetry);
	if (hasToast && !hud.toast.Empty())
	{
		BattleHud::DrawBeveledRect(g, hud.toast.x, hud.toast.y, hud.toast.w, hud.toast.h, 2, Color(26, 46, 24, 225));
		BattleHud::DrawBeveledOutline(g, hud.toast.x, hud.toast.y, hud.toast.w, hud.toast.h, 2, Color(142, 214, 118, 220));
		Graphics tG(*g);
		tG.ClipRect(hud.toast.x + 6, hud.toast.y, std::max(1, hud.toast.w - 12), hud.toast.h);
		PvzpDrawString(&tG, mCloudSaveToastText, hud.toast.x + hud.toast.w / 2, hud.toast.y + 18,
			FONT_BRIANNETOD12, Color(230, 255, 220), DS_ALIGN_CENTER);
	}
	if (showRetry && !hud.button.Empty())
	{
		const bool hovered = !mCloudSaveRetryPending && hud.button.Contains(theMouseX, theMouseY);
		const Color bg = mCloudSaveRetryPending ? Color(64, 48, 36, 220)
			: hovered ? Color(142, 46, 38, 240) : Color(108, 32, 28, 232);
		const Color border = hovered ? Color(255, 210, 140, 240) : Color(235, 115, 95, 225);
		BattleHud::DrawBeveledRect(g, hud.button.x, hud.button.y, hud.button.w, hud.button.h, 2, bg);
		BattleHud::DrawBeveledOutline(g, hud.button.x, hud.button.y, hud.button.w, hud.button.h, 2, border);
		const std::string label = mCloudSaveRetryPending
			? GetString("RELAY_CLOUD_RETRYING", "Retrying...")
			: GetString("RELAY_CLOUD_RETRY_BTN", "Cloud save failed, click to retry");
		Graphics bG(*g);
		bG.ClipRect(hud.button.x + 4, hud.button.y, std::max(1, hud.button.w - 8), hud.button.h);
		PvzpDrawString(&bG, label, hud.button.x + hud.button.w / 2, hud.button.y + 16,
			FONT_BRIANNETOD12, Color(255, 235, 225), DS_ALIGN_CENTER);
	}
}

bool LawnApp::TryClickCloudSaveRetry(int theMouseX, int theMouseY)
{
	if (!mRelay || !mRelay->IsRoom())
		return false;
	const auto& aRoom = mRelay->GetRoom();
	if (aRoom.serverAddress.empty() || aRoom.phase != 'C' ||
		aRoom.self != aRoom.host || aRoom.coopRole == RelayCoop::Role::P2 || aRoom.observerSeat ||
		aRoom.cloudSaveStatus.kind != RelayCloudSave::StatusKind::Failed || !aRoom.cloudRetryAvailable)
		return false;
	const auto hud = RelayCloudSaveLayout::ComputeInGameCloudHud(BOARD_WIDTH, BOARD_HEIGHT, false, true);
	if (!hud.button.Contains(theMouseX, theMouseY))
		return false;
	if (!mCloudSaveRetryPending && mRelay->SendCloudSaveRetry())
	{
		mCloudSaveRetryPending = true;
		mCloudSaveRetryPendingUntil = SDL_GetTicks() + 5000;
	}
	return true;
}

void LawnApp::RestoreRelayPlayerInfo()
{
	mRelayPerks = {};
	mRelayOwnedSeeds.clear();
	mScoreKillValueBpAccum = 0;
	mAugmentTestButtonHidden = false;
	mAugmentTestStars = 0;
	mLanAugmentTestNoSeedCooldown = false;
	mRelaySkipStageRewards = false;
	mCloudLoadoutReportedRunId.clear();
	mCloudLoadoutReportedStage = -1;
	mCloudSaveToastText.clear();
	mCloudSaveToastUntil = 0;
	mCloudSaveRetryPending = false;
	mCloudSaveRetryPendingUntil = 0;
	if (mRelayPlayerInfo)
	{
		mPlayerInfo = mRelaySoloPlayerInfo;
		mRelaySoloPlayerInfo = nullptr;
		mRelayPlayerInfo.reset();
	}
}

void LawnApp::EndRelayRoomMatch(bool theRoomClosed, bool theKeepFinishDeadline)
{
	const std::string anError = mRelay->TakeRoomError();
	CheckRelayVersionError(anError);
	mRelayUpdate->CheckOnSceneChange();
	if (theRoomClosed && !mRelayLeavingRoom)
		mRelayLobbyNotice = RelayRoomError(*this, anError.empty() ? "CLOSED" : anError);
	else if (!anError.empty() && !mRelayLeavingRoom)
		mRelayLobbyNotice = RelayRoomError(*this, anError);

	mMusic->StopAllMusic();
	mSoundSystem->CancelPausedFoley();
	if (mRelayVictoryFoleyPlayed)
	{
		mSoundSystem->StopFoley(FoleyType::FOLEY_WINMUSIC);
		mRelayVictoryFoleyPlayed = false;
	}
	if (mBoard)
	{
		for (Coin* aCoin : mBoard->mCoins)
			if (!aCoin->mDead && aCoin->mIsBeingCollected && aCoin->IsMoney())
				aCoin->ScoreCoin();
	}
	KillBoard();
	KillCoopStage();
	MapThemeManager::Reset();
	RelaySpectatorView::ResetRendererCache();
	RestoreRelayPlayerInfo();
	mRelayProfileSync.RequestSync(*this, RelayProfileSync::Trigger::AutoPostMatch);
	mBoardResult = BOARDRESULT_NONE;
	mRelayMatchId = 0;
	mRelayMatchPhase = 'W';
	mRelayCancelStart = false;
	mRelayPickedSeeds = false;
	if (theRoomClosed)
	{
		mRelayLeavingRoom = false;
		mRelayRoomWasConnected = false;
		mRelayDismissedFinishActive = false;
		mRelayDismissedFinishMatchId = 0;
		mRelayPendingReturnToLobby = false;
		mRelay.reset();
	}
	else
	{
		mRelay->ResetRoomMatch(theKeepFinishDeadline);
	}
	if (!mGameSelector)
		ShowGameSelector();
	if (!GetDialog(DIALOG_RELAY_LOBBY))
		ShowRelayLobby();
}

void LawnApp::UpdateRelayRoom()
{
	// The app loop dispatches pending keyboard and mouse input before UpdateFrames.
	mRelay->PollRoom(mBoard);
	if (mRelay->IsRoomClosed() || mRelay->GetRoom().phase != 'F' ||
		(mRelayDismissedFinishActive && mRelay->GetRoom().match != mRelayDismissedFinishMatchId))
	{
		mRelayDismissedFinishActive = false;
		mRelayDismissedFinishMatchId = 0;
		mRelayPendingReturnToLobby = false;
	}
	if (mRelayPendingReturnToLobby)
	{
		mRelayPendingReturnToLobby = false;
		if (!mRelay->IsRoomClosed() && mRelay->GetRoom().phase == 'F' && !mRelayLeavingRoom)
		{
			if (IsRelayRoomMatch())
			{
				EndRelayRoomMatch(false, true);
			}
			else
			{
				mMusic->StopAllMusic();
				mSoundSystem->CancelPausedFoley();
				KillCoopStage();
				RelaySpectatorView::ResetRendererCache();
				mRelayProfileSync.RequestSync(*this, RelayProfileSync::Trigger::AutoPostMatch);
				mRelay->ResetRoomMatch(true);
				if (!mGameSelector)
					ShowGameSelector();
				if (!GetDialog(DIALOG_RELAY_LOBBY))
					ShowRelayLobby();
			}
			return;
		}
	}
	if (mCoopStageWidget && (mRelayLeavingRoom || mRelay->IsRoomClosed() ||
		mRelay->GetRoom().finish != RelayClient::FinishKind::None ||
		mRelay->GetRoom().phase == 'W' || mRelay->GetRoom().phase == 'X'))
		Chat::Close(*this);
	mRelay->UpdateSpectatorAudio(*this);
	const bool aConnected = mRelay->IsRoomConnected();
	const bool aReconnected = aConnected && !mRelayRoomWasConnected;
	mRelayRoomWasConnected = aConnected;
	const auto& aRoom = mRelay->GetRoom();
	if (!mAugmentTestActive)
	{
		const bool aActiveMatchPhase = aRoom.phase == 'L' || aRoom.phase == 'C' ||
			aRoom.phase == 'R' || aRoom.phase == 'P' || aRoom.phase == 'F';
		if (aActiveMatchPhase)
		{
			if (aRoom.hasStage)
				MapThemeManager::SetActiveTheme(MapThemeManager::FromUint8(aRoom.stage.mapTheme));
		}
		else if (aRoom.phase == 'W' || aRoom.phase == 'X')
		{
			MapThemeManager::Reset();
		}
	}
	auto& clock = mResultClock;
	const uint64_t nowMs = SDL_GetTicks();
	if (aRoom.phase == 'W' || aRoom.phase == 'X')
		clock = {};
	else if (aRoom.match && aRoom.gameMode == RelayClient::GameMode::Race)
	{
		if (clock.match != aRoom.match)
		{
			if (!clock.match || (aRoom.hasStage && aRoom.stage.index == 1))
				clock = {};
			clock.match = aRoom.match;
			clock.stageMs = 0;
			clock.running = false;
			clock.acknowledged = false;
			if (!clock.start)
				clock.start = nowMs;
		}
		if (clock.running)
		{
			clock.stageMs += nowMs - clock.last;
			clock.combatMs += nowMs - clock.last;
		}
		clock.running = aConnected && aRoom.phase == 'P' && aRoom.finish == RelayClient::FinishKind::None &&
			mRelay->GetStatus() == RelayClient::Status::Playing;
		if (aRoom.phase != 'F' || !clock.last)
			clock.elapsedMs = nowMs - clock.start;
		clock.last = nowMs;
	}
	if (aRoom.finish == RelayClient::FinishKind::None)
		clock.acknowledged = false;
	using CoopPhase = RelayCoop::Phase;
	CoopPhase aCoopPhase = CoopPhase::Loading;
	if (aRoom.phase == 'C')
		aCoopPhase = mSeedChooserScreen && mSeedChooserScreen->IsRelayDraftOpen() ? CoopPhase::Draft : CoopPhase::Choosing;
	else if (aRoom.phase == 'P')
		aCoopPhase = mRelayMatchId == aRoom.match && mGameScene == SCENE_PLAYING ? CoopPhase::Playing : CoopPhase::Intro;
	else if (aRoom.phase == 'F')
		aCoopPhase = aRoom.finish == RelayClient::FinishKind::StageClear && mRelay->GetFinishRemainingMs() < 250
			? CoopPhase::Transition : CoopPhase::Settling;
	mRelay->UpdateCoop(aCoopPhase, mRelayMatchId == aRoom.match ? mBoard : nullptr, *this);
	if (mRelay->IsRoomClosed() || aRoom.phase == 'X')
	{
		if (IsRelayRoomMatch() || mRelayLeavingRoom || mCoopStageWidget)
			EndRelayRoomMatch(true);
		else
			KillCoopStage();
		return;
	}
	if (aRoom.observerSeat)
	{
		if (!mRelayLeavingRoom && aRoom.phase != 'W' && aRoom.phase != 'X' &&
			!(mRelayDismissedFinishActive && mRelayDismissedFinishMatchId == aRoom.match && aRoom.phase == 'F'))
		{
			ShowCoopStage();
			mRelay->AutoWatchTeammate(*this);
			if (mMusic->mCurMusicTune != MUSIC_TUNE_NONE)
				mMusic->StopAllMusic();
		}
		else
			KillCoopStage();
		return;
	}
	if ((aConnected || mCoopStageWidget) && !mRelayLeavingRoom && aRoom.coopRole == RelayCoop::Role::P2 &&
		aRoom.phase != 'W' && !(mRelayDismissedFinishActive && mRelayDismissedFinishMatchId == aRoom.match && aRoom.phase == 'F'))
	{
		ShowCoopStage();
		if (mCoopFinishAudioMatch && mCoopFinishAudioMatch != aRoom.match)
		{
			mSoundSystem->StopFoleyImmediately(FOLEY_WINMUSIC);
			mCoopFinishAudioMatch = 0;
		}
		if (aRoom.phase == 'F' && !mCoopFinishAudioMatch)
		{
			using Finish = RelayClient::FinishKind;
			if (aRoom.finish == Finish::Victory || (aRoom.finish == Finish::StageClear && mRelay->GetFinishRemainingMs() > 250))
			{
				PlayFoley(FOLEY_WINMUSIC);
				mCoopFinishAudioMatch = aRoom.match;
			}
			else if (aRoom.finish == Finish::DefeatPending || aRoom.finish == Finish::Defeat)
			{
				PlaySpectatorBattleSample(SOUND_LOSEMUSIC);
				mCoopFinishAudioMatch = aRoom.match;
			}
		}
		const auto aGuestPhase = mRelay->CoopPhase();
		if (aRoom.phase == 'P' && aGuestPhase == CoopPhase::Playing)
		{
			if (aRoom.hasStage && aRoom.stage.boss.active)
				mMusic->MakeSureMusicIsPlaying(MUSIC_TUNE_FINAL_BOSS_BRAINIAC_MANIAC);
			else
			{
				using StageMap = RelayClient::StageMap;
				const auto aMap = aRoom.hasStage ? aRoom.stage.map : StageMap::Day;
				mMusic->StartLawnMusic(aMap == StageMap::Night || aMap == StageMap::Fog,
					aMap == StageMap::Pool || aMap == StageMap::Fog, aMap == StageMap::Roof);
			}
			mMusic->GameMusicPause(mRelay->CoopPause().paused);
		}
		else if ((aRoom.phase == 'C' || aRoom.phase == 'P') &&
			(aGuestPhase == CoopPhase::Choosing || aGuestPhase == CoopPhase::Draft || aGuestPhase == CoopPhase::Intro))
		{
			mMusic->MakeSureMusicIsPlaying(MUSIC_TUNE_CHOOSE_YOUR_SEEDS);
			mMusic->GameMusicPause(false);
		}
		else if (mMusic->mCurMusicTune != MUSIC_TUNE_NONE)
		{
			mMusic->StopAllMusic();
		}
	}
	else
		KillCoopStage();
	if (!aConnected || mRelayLeavingRoom || aRoom.coopRole == RelayCoop::Role::P2)
		return;
	if (aRoom.phase != 'F' && mRelayVictoryFoleyPlayed)
	{
		mSoundSystem->StopFoley(FoleyType::FOLEY_WINMUSIC);
		mRelayVictoryFoleyPlayed = false;
	}
	if (aRoom.phase == 'W')
	{
		if (IsRelayRoomMatch())
			EndRelayRoomMatch(false);
		return;
	}

	const bool aNewMatch = aRoom.phase == 'L' && aRoom.match != 0 && aRoom.match != mRelayMatchId;
	if (aNewMatch)
	{
		mRelayMatchId = aRoom.match;
		LoadRelayRoomMatch();
	}
	if (!IsRelayRoomMatch() || aRoom.match != mRelayMatchId)
		return;

	if (aReconnected && aRoom.phase == 'P' && IsLanAugmentTest())
		mRelay->QueueLanAugmentTestFlags(LanAugmentTestFlags());

	if (!mRelayMowersGranted && aRoom.phase != 'F' &&
		std::none_of(aRoom.members.begin(), aRoom.members.end(), [&aRoom](const RelayClient::RoomMember& member) {
			return member.seat > aRoom.self;
		}))
	{
		// Reserved seats remain in the room until their players leave the match.
		mBoard->InitLawnMowers(aRoom.usedMowerRows);
		mRelayMowersGranted = true;
	}
	if (mBoard && mRelay->SpectatorTarget() &&
		mRelay->GetSpectatorStatus() == RelayClient::SpectatorStatus::Left)
	{
		mRelay->ExitSpectate(*this);
		mBoard->mSpectatorGiftSlot = -1;
		mBoard->mRelaySupportMember = 0;
		mBoard->ClearPlantInfoHover();
	}

	if (aRoom.phase == 'L' && (aNewMatch || aReconnected))
		mRelay->SendRoomCommand(std::format("LOAD {}", mRelayMatchId));
	else if (aRoom.phase == 'C')
	{
		if (mRelayMatchPhase != 'C')
		{
			if (mBoard->IsCoopHost() && !mBoard->CoopPartnerTakeover() && !mRelay->CoopOpeningStreamReady())
			{
				const auto now = SDL_GetTicks();
				if (!mRelayCoopOpeningWaitUntil)
					mRelayCoopOpeningWaitUntil = now + 5000;
				if (now < mRelayCoopOpeningWaitUntil)
					return;
			}
			KillDialog(DIALOG_CONFIRM_BACK_TO_MAIN);
			ShowSeedChooserScreen();
			mWidgetManager->BringToFront(mSeedChooserScreen.get());
			mBoard->mCutScene->StartLevelIntro();
		}
		// A queued LOADOUT_READY may have died with the previous socket.
		// Replay it before PICK so the server is still in Choosing.
		if (aReconnected && mSeedChooserScreen && !aRoom.cloudRunId.empty() &&
			!ShouldReportCloudLoadout(aRoom.cloudRunId, aRoom.cloudRunStageIndex))
		{
			mCloudLoadoutReportedRunId.clear();
			mSeedChooserScreen->ReportCloudLoadout();
		}
		if (aReconnected && mRelayPickedSeeds)
			SendRelayReady();
	}
	else if (aRoom.phase == 'R' && mRelayMatchPhase != 'R')
	{
		// Late phase snapshot after StartPlaying (including reconnect).
		if (mBoard->IsRelayScorePrep())
			mBoard->ResetCooldownsForScorePrep();
		KillDialog(DIALOG_CONFIRM_BACK_TO_MAIN);
		mRelayCancelStart = false;
		if (mSeedChooserScreen)
			mSeedChooserScreen->CloseSeedChooser();
		mBoard->mMenuButton->SetLabel("[MENU_BUTTON]");
		mBoard->mMenuButton->Resize(681, -10, 117, 46);
	}
	else if (aRoom.phase == 'P' && mRelayMatchPhase != 'P')
	{
		KillDialog(DIALOG_CONFIRM_BACK_TO_MAIN);
		mRelayCancelStart = false;
		if (mSeedChooserScreen)
			mSeedChooserScreen->CloseSeedChooser();
		mBoard->mMenuButton->SetLabel("[MENU_BUTTON]");
		mBoard->mMenuButton->Resize(681, -10, 117, 46);
		if (mRelayMatchPhase == 'R' && mBoard)
		{
			if (mBoard->mCutScene)
				mBoard->mCutScene->PlayReadySetPlant(false);
			mBoard->OnScorePrepEnded();
		}
	}
	else if (aRoom.phase == 'F' && mRelayMatchPhase != 'F')
	{
		FinishModelessDialogs();
		mMusic->StopAllMusic();
		mBoard->mMenuButton->mBtnNoDraw = true;
	}
	if (aRoom.phase == 'F' && !mRelayVictoryFoleyPlayed &&
		(aRoom.finish == RelayClient::FinishKind::Victory ||
			(aRoom.finish == RelayClient::FinishKind::StageClear && mRelay->GetFinishRemainingMs() > 250)))
	{
		PlayFoley(FoleyType::FOLEY_WINMUSIC);
		mRelayVictoryFoleyPlayed = true;
	}

	if (aReconnected && mRelayCancelStart && (aRoom.phase == 'L' || aRoom.phase == 'C'))
		mRelay->SendRoomCommand(std::format("CANCEL {}", mRelayMatchId));
	mRelayMatchPhase = aRoom.phase;
}

void LawnApp::StartRelayGame(std::unique_ptr<RelayClient> theConnection)
{
	KillDialog(DIALOG_RELAY_LOBBY);
	KillGameSelector();
	mRelay = std::move(theConnection);
	if (!mPlayerInfo)
	{
		mPlayerInfo = mProfileMgr->AddProfile("Relay");
		mProfileMgr->Save();
	}
	mGameMode = GAMEMODE_ADVENTURE;
	mBoardResult = BOARDRESULT_NONE;
	MakeNewBoard();
	mBoard->InitLevel();
	mBoard->mSodPosition = 1000;
	mBoard->mSunMoney = 150;
	mBoard->mShowShovel = true;
	mBoard->mSeedBank->Move(SEED_BANK_OFFSET_X_END, 0);
	mBoard->InitLawnMowers();
	StartPlaying();
}

void LawnApp::LoadingCompleted()
{
	mWidgetManager->RemoveWidget(mTitleScreen.get());
	SafeDeleteWidget(mTitleScreen.release());

	mResourceManager->DeleteImage("IMAGE_TITLESCREEN");

	if (mRelay)
	{
		StartRelayGame(std::move(mRelay));
		return;
	}

	ShowGameSelector();
}

void LawnApp::URLOpenFailed(const std::string& theURL)
{
	SexyAppBase::URLOpenFailed(theURL);
	KillDialog(Dialogs::DIALOG_OPENURL_WAIT);
	CopyToClipboard(theURL);

	std::string aString =
		GetFormattedString("OPEN_URL", "Please open the following URL in your browser\n\n%s\n\nFor your convenience, this URL has already been copied to your clipboard.", theURL.c_str());

	DoDialog(Dialogs::DIALOG_OPENURL_WAIT, true, GetString("OPEN_BROWSER", "Open Browser"), "[DIALOG_BUTTON_OK]", aString, Dialog::BUTTONS_FOOTER);
}

void LawnApp::URLOpenSucceeded(const std::string& theURL)
{
	SexyAppBase::URLOpenSucceeded(theURL);
	KillDialog(Dialogs::DIALOG_OPENURL_WAIT);
}

bool LawnApp::OpenURL(const std::string& theURL, bool shutdownOnOpen)
{
	DoDialog(
		Dialogs::DIALOG_OPENURL_WAIT,
		true,
		GetString("OPENING_BROWSER", "Opening Browser"),
		GetString("OPENING_BROWSER", "Opening Browser"),
		"",
		Dialog::BUTTONS_NONE
	);

	DrawDirtyStuff();

	return SexyAppBase::OpenURL(theURL, shutdownOnOpen);
}

void LawnApp::ConfirmQuit()
{
	std::string aBody(PvzpStringTranslate("[QUIT_MESSAGE]"));
	std::string aHeader(PvzpStringTranslate("[QUIT_HEADER]"));
	LawnDialog* aDialog = (LawnDialog*)DoDialog(Dialogs::DIALOG_QUIT, true, aHeader, aBody, "", Dialog::BUTTONS_OK_CANCEL);
	aDialog->mLawnYesButton->mLabel = PvzpStringTranslate("[QUIT_BUTTON]");
	CenterDialog(aDialog, aDialog->mWidth, aDialog->mHeight);
}

void LawnApp::PreDisplayHook()
{
	SexyApp::PreDisplayHook();
#ifdef _WIN32
	mTitle = "植物大战僵尸联机版";
#endif
}


void LawnApp::ButtonPress(int) {}
void LawnApp::ButtonDownTick(int) {}
void LawnApp::ButtonMouseEnter(int) {}
void LawnApp::ButtonMouseLeave(int) {}
void LawnApp::ButtonMouseMove(int, int, int) {}

void LawnApp::ButtonDepress(int theId)
{
	if (theId % 10000 >= 2000 && theId % 10000 < 3000)  // ids in [2000, 3000): the "Yes" button of dialog (theId - 2000)
	{
		switch (theId - 2000)
		{
		case Dialogs::DIALOG_NEW_GAME:
			KillDialog(Dialogs::DIALOG_NEW_GAME);
			ShowGameSelector();
			return;

		case Dialogs::DIALOG_NEWOPTIONS:
			KillNewOptionsDialog();
			return;

		case Dialogs::DIALOG_PREGAME_NAG:
			DoRegister();
			return;

		case Dialogs::DIALOG_LOAD_GAME:
			return;

		case Dialogs::DIALOG_CONFIRM_UPDATE_CHECK:
			KillDialog(Dialogs::DIALOG_CONFIRM_UPDATE_CHECK);
			CheckForUpdates();
			return;

		case Dialogs::DIALOG_QUIT:
			KillDialog(Dialogs::DIALOG_QUIT);
#if !defined(__IPHONEOS__) // iOS apps must not quit or programmatically return to the Home screen.
			CloseRequestAsync();
#endif
			return;

		case Dialogs::DIALOG_NAG:
			KillDialog(Dialogs::DIALOG_NAG);
			DoRegister();
			return;

		case Dialogs::DIALOG_INFO:
			KillDialog(Dialogs::DIALOG_INFO);
			return;

		case Dialogs::DIALOG_PAUSED:
			KillDialog(Dialogs::DIALOG_PAUSED);
			return;

		case Dialogs::DIALOG_NO_MORE_MONEY:
			KillDialog(Dialogs::DIALOG_NO_MORE_MONEY);
			mBoard->AddSunMoney(100);
			return;

		case Dialogs::DIALOG_BONUS:
			KillDialog(Dialogs::DIALOG_BONUS);
			return;

		case Dialogs::DIALOG_CONFIRM_BACK_TO_MAIN:
			KillDialog(Dialogs::DIALOG_CONFIRM_BACK_TO_MAIN);
			if (IsRelayRoomMatch() ||
				(mRelay && mRelay->IsRoom() &&
					(mRelay->GetRoom().coopRole == RelayCoop::Role::P2 || mRelay->GetRoom().observerSeat)))
			{
				LeaveRelayRoom();
				return;
			}
			mBoardResult = BoardResult::BOARDRESULT_QUIT;
			if (mBoard)
				mBoard->TryToSaveGame();
			DoBackToMain();
			return;

		case Dialogs::DIALOG_USERDIALOG:
			FinishUserDialog(true);
			return;

		case Dialogs::DIALOG_CREATEUSER:
			FinishCreateUserDialog(true);
			return;

		case Dialogs::DIALOG_CONFIRMDELETEUSER:
			FinishConfirmDeleteUserDialog(true);
			return;

		case Dialogs::DIALOG_RENAMEUSER:
			FinishRenameUserDialog(true);
			return;

		case Dialogs::DIALOG_CREATEUSERERROR:
		case Dialogs::DIALOG_RENAMEUSERERROR:
			FinishNameError(theId - 2000);
			return;

		case Dialogs::DIALOG_CHEAT:
			FinishCheatDialog(true);
			return;

		case Dialogs::DIALOG_RESTARTCONFIRM:
			FinishRestartConfirmDialog();
			return;

		case Dialogs::DIALOG_TIMESUP:
			FinishTimesUpDialog();
			return;

		case 20008:
			KillDialog(20008);
			KillDialog(Dialogs::DIALOG_CHECKING_UPDATES);
			return;

		default:
			KillDialog(theId - 2000);
			return;
		}
	}

	if (theId % 10000 >= 3000 && theId < 4000)  // ids in [3000, 4000): the "No" button of dialog (theId - 3000)
	{
		switch (theId - 3000)
		{
		case Dialogs::DIALOG_PREGAME_NAG:
			KillDialog(Dialogs::DIALOG_PREGAME_NAG);
			Shutdown();
			return;

		case Dialogs::DIALOG_LOAD_GAME:
			KillDialog(Dialogs::DIALOG_LOAD_GAME);
			return;

		case Dialogs::DIALOG_USERDIALOG:
			FinishUserDialog(false);
			return;

		case Dialogs::DIALOG_CREATEUSER:
			FinishCreateUserDialog(false);
			return;

		case Dialogs::DIALOG_CONFIRMDELETEUSER:
			FinishConfirmDeleteUserDialog(false);
			return;

		case Dialogs::DIALOG_RENAMEUSER:
			FinishRenameUserDialog(false);
			return;

		case Dialogs::DIALOG_CHEAT:
			FinishCheatDialog(false);
			return;

		case Dialogs::DIALOG_TIMESUP:
			FinishTimesUpDialog();
			return;

		case 10008:
			KillDialog(10008);
			KillDialog(Dialogs::DIALOG_CHECKING_UPDATES);
			return;

		default:
			KillDialog(theId - 3000);
			return;
		}
	}
}

void LawnApp::CenterDialog(Dialog* theDialog, int theWidth, int theHeight)
{
	theDialog->Resize((BOARD_WIDTH - theWidth) / 2, (BOARD_HEIGHT - theHeight) / 2, theWidth, theHeight);
}

void LawnApp::PlayFoley(FoleyType theFoleyType)
{
	if (mBoard && !mBoard->AllowFoleyThisTick(static_cast<int>(theFoleyType)))
		return;
	if (!mMuteSoundsForCutscene && !RouteRelayBattleFoley(theFoleyType))
	{
		mSoundSystem->PlayFoley(theFoleyType);
	}
}

void LawnApp::PlayFoleyPitch(FoleyType theFoleyType, float thePitch)
{
	if (mBoard && !mBoard->AllowFoleyThisTick(static_cast<int>(theFoleyType)))
		return;
	if (!mMuteSoundsForCutscene && !RouteRelayBattleFoley(theFoleyType))
	{
		mSoundSystem->PlayFoleyPitch(theFoleyType, thePitch);
	}
}

bool LawnApp::RouteRelayBattleFoley(FoleyType theType)
{
	const bool aCoopCutscene = (mGameScene == SCENE_LEVEL_INTRO || mGameScene == SCENE_ZOMBIES_WON) &&
		mBoard && mBoard->IsCoopHost();
	if (!IsRelayRoomMatch() || !RelaySpectatorView::IsBattleFoley(theType) ||
		(mGameScene != SCENE_PLAYING && !aCoopCutscene))
		return false;
	mRelay->RecordBattleAudio(static_cast<uint8_t>(theType));
	return mRelay->IsSpectateViewActive();
}

void LawnApp::SyncSpectatorAudio(int theSeat, bool thePlaying)
{
	const bool aEnteredSpectatorView = theSeat && !mSpectatorAudioSeat;
	if (theSeat != mSpectatorAudioSeat || !thePlaying)
		StopSpectatorBattleSamples();
	else
		for (auto& voice : mSpectatorBattleSamples)
			if (voice.sample && !voice.sample->IsPlaying())
			{
				voice.sample->Release();
				voice = {};
			}
	if (aEnteredSpectatorView)
	{
		for (auto& voice : mRelayBattleSamples)
			voice.sample->Release();
		mRelayBattleSamples.clear();
	}
	if (aEnteredSpectatorView && mSoundSystem)
		for (int aIndex = 0; aIndex < NUM_FOLEY; ++aIndex)
		{
			const auto aType = static_cast<FoleyType>(aIndex);
			if (RelaySpectatorView::IsBattleFoley(aType))
				mSoundSystem->StopFoleyImmediately(aType);
		}
	else if (!theSeat && mSpectatorAudioSeat && mBoard && IsRelayRoomMatch() &&
		mGameScene == SCENE_PLAYING && mRelay->GetRoom().phase == 'P')
	{
		for (Zombie* aZombie : mBoard->mZombies)
		{
			if (aZombie->mDead || !aZombie->mPlayingSong)
				continue;
			// Rebuild Foley references for zombies whose loops started before or during spectating.
			aZombie->mPlayingSong = false;
			aZombie->StartZombieSound();
		}
	}
	mSpectatorAudioSeat = theSeat;
}

void LawnApp::PlayExtensionAudio(ExtensionAudio::Slot slot)
{
	const size_t index = static_cast<size_t>(slot);
	if (mMuteSoundsForCutscene || index >= ExtensionAudio::Actions.size()) return;
	const auto& action = ExtensionAudio::Actions[index];
	const auto now = SDL_GetTicks();
	const size_t group = slot == ExtensionAudio::Slot::ReedThunder ? size_t(ExtensionAudio::Slot::ReedShot) : index;
	if (now < mLocalAudioUntil[group] && slot != ExtensionAudio::Slot::ReedThunder) return;
	if (slot != ExtensionAudio::Slot::ReedThunder) mLocalAudioUntil[group] = now + action.cooldownMs;
	const auto code = static_cast<uint8_t>(action.firstCode + SDL_rand(action.variants));
	if (IsRelayRoomMatch() && mGameScene == SCENE_PLAYING)
	{
		mRelay->RecordBattleAudio(code);
		if (mRelay->IsSpectateViewActive()) return;
	}
	if (auto fallback = RelaySpectatorView::AudioSample({code, code}))
		PlayBattleVoice(*fallback, false, code);
}

void LawnApp::PlayReceivedAudio(uint32_t sequence, uint8_t code)
{
	const auto sample = RelaySpectatorView::AudioSample({sequence, code});
	if (!sample) return;
	const auto slot = ExtensionAudio::Lookup(code);
	if (slot != ExtensionAudio::Slot::Count)
	{
		const size_t index = static_cast<size_t>(slot);
		const auto now = SDL_GetTicks();
		if (slot != ExtensionAudio::Slot::ReedThunder)
		{
			if (now < mRemoteAudioUntil[index]) return;
			mRemoteAudioUntil[index] = now + ExtensionAudio::Actions[index].cooldownMs;
		}
	}
	PlayBattleVoice(*sample, true, code);
}

void LawnApp::StopSpectatorBattleSamples()
{
	for (auto& voice : mSpectatorBattleSamples)
		if (voice.sample)
		{
			voice.sample->Release();
			voice = {};
		}
	mRemoteAudioUntil = {};
	mNextSpectatorBattleSample = 0;
}

void LawnApp::PlayBattleVoice(intptr_t sample, bool remote, uint8_t code)
{
	if (mMuteSoundsForCutscene || !mSoundManager || !mSoundManager->Initialized() ||
		(!remote && mRelayBattleSamples.size() >= 32)) return;

	double gain = 1.0;
	const auto slot = ExtensionAudio::Lookup(code);
	if (slot != ExtensionAudio::Slot::Count)
	{
		const auto& action = ExtensionAudio::Actions[static_cast<size_t>(slot)];
		using Slot = ExtensionAudio::Slot;
		if (slot == Slot::Storm || slot == Slot::StormEnd) sample = -1;
		const bool reed = slot == Slot::ReedShot || slot == Slot::ReedThunder;
		const bool storm = slot == Slot::Storm || slot == Slot::StormEnd;
		const auto active = [slot, reed, storm](const BattleVoice& voice) {
			return (voice.slot == slot || (storm && (voice.slot == Slot::Storm || voice.slot == Slot::StormEnd)) || (reed && (voice.slot == Slot::ReedShot || voice.slot == Slot::ReedThunder))) &&
				voice.sample && voice.sample->IsPlaying();
		};
		const auto count = remote ? std::ranges::count_if(mSpectatorBattleSamples, active)
			: std::ranges::count_if(mRelayBattleSamples, active);
		if (slot == Slot::ReedThunder)
		{
			auto& until = (remote ? mRemoteAudioUntil : mLocalAudioUntil)[size_t(Slot::ReedShot)];
			const auto now = SDL_GetTicks();
			if (now < until || count >= action.maxVoices)
			{
				const auto replace = [&](auto& voices) {
					auto it = std::ranges::find_if(voices, [&](const BattleVoice& v) { return v.slot == Slot::ReedShot && active(v); });
					if (it == voices.end()) return false;
					it->sample->Release();
					if constexpr (requires { voices.erase(it); }) voices.erase(it);
					else *it = {};
					return true;
				};
				if (!(remote ? replace(mSpectatorBattleSamples) : replace(mRelayBattleSamples))) return;
			}
			until = now + action.cooldownMs;
		}
		else if (count >= action.maxVoices) return;
		const auto path = std::string(action.prefix) + (action.variants == 1 ? "" : std::to_string(code - action.firstCode + 1));
		if (ImageLib::HasExtension(path + ".wav") || ImageLib::HasExtMapAsset(path + ".wav"))
		{
			const auto id = mSoundManager->LoadSound(path);
			if (id >= 0)
			{
				sample = id;
				gain = action.gain;
				if (slot == Slot::ReedThunder && GetSfxVolume() > 0)
					gain = std::min(gain, 1.0 / GetSfxVolume());
			}
		}
	}
	if (sample < 0) return;
	auto& next = mSpectatorBattleSamples[mNextSpectatorBattleSample];
	if (remote && next.sample)
	{
		next.sample->Release();
		next = {};
	}
	// Non-auto-release keeps all handles valid until explicit pruning or exit.
	if (auto* instance = mSoundManager->GetSoundInstance(sample))
	{
		instance->SetVolume(gain);
		if (slot != ExtensionAudio::Slot::Count)
		{
			const auto& action = ExtensionAudio::Actions[static_cast<size_t>(slot)];
			if (action.pitch != 1.0 || action.jitter > 0)
			{
				const auto jitter = static_cast<float>(action.jitter);
				instance->AdjustPitch(12.0 * std::log2(action.pitch + (jitter > 0 ? RandRangeFloat(-jitter, jitter) : 0.0f)));
			}
		}
		if (!instance->Play(false, false))
			instance->Release();
		else if (remote)
		{
			next = {instance, slot};
			mNextSpectatorBattleSample = (mNextSpectatorBattleSample + 1) % mSpectatorBattleSamples.size();
		}
		else
			mRelayBattleSamples.push_back({instance, slot});
	}
}

std::string LawnApp::GetStageString(int theLevel)
{
	int aArea = std::clamp((theLevel - 1) / LEVELS_PER_AREA + 1, 1, ADVENTURE_AREAS + 1);
	int aSub = theLevel - (aArea - 1) * LEVELS_PER_AREA;
	return std::format("{}-{}", aArea, aSub);
}

bool LawnApp::IsAdventureMode()
{
	return mGameMode == GameMode::GAMEMODE_ADVENTURE;
}

bool LawnApp::IsSurvivalMode()
{
	return mGameMode >= GameMode::GAMEMODE_SURVIVAL_NORMAL_STAGE_1 && mGameMode <= GameMode::GAMEMODE_SURVIVAL_ENDLESS_STAGE_5;
}

bool LawnApp::IsPuzzleMode()
{
	return
		(mGameMode >= GameMode::GAMEMODE_SCARY_POTTER_1 && mGameMode <= GameMode::GAMEMODE_SCARY_POTTER_ENDLESS) ||
		(mGameMode >= GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_1 && mGameMode <= GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_ENDLESS);
}

bool LawnApp::IsChallengeMode()
{
	return !IsAdventureMode() && !IsPuzzleMode() && !IsSurvivalMode();
}

bool LawnApp::IsSurvivalNormal(GameMode theGameMode)
{
	int aLevel = theGameMode - GameMode::GAMEMODE_SURVIVAL_NORMAL_STAGE_1;
	return aLevel >= 0 && aLevel <= 4;
}

bool LawnApp::IsSurvivalHard(GameMode theGameMode)
{
	int aLevel = theGameMode - GameMode::GAMEMODE_SURVIVAL_HARD_STAGE_1;
	return aLevel >= 0 && aLevel <= 4;
}

bool LawnApp::IsSurvivalEndless(GameMode theGameMode)
{
	int aLevel = theGameMode - GameMode::GAMEMODE_SURVIVAL_ENDLESS_STAGE_1;
	return aLevel >= 0 && aLevel <= 4;
}

bool LawnApp::IsEndlessScaryPotter(GameMode theGameMode)
{
	return theGameMode == GameMode::GAMEMODE_SCARY_POTTER_ENDLESS;
}

bool LawnApp::IsEndlessIZombie(GameMode theGameMode)
{
	return theGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_ENDLESS;
}

bool LawnApp::IsContinuousChallenge()
{
	return
		IsArtChallenge() ||
		IsSlotMachineLevel() ||
		IsFinalBossLevel() ||
		mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED ||
		mGameMode == GameMode::GAMEMODE_UPSELL ||
		mGameMode == GameMode::GAMEMODE_INTRO ||
		mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED_TWIST;
}

bool LawnApp::IsArtChallenge()
{
	if (mBoard == nullptr)
		return false;

	return
		mGameMode == GameMode::GAMEMODE_CHALLENGE_ART_CHALLENGE_WALLNUT ||
		mGameMode == GameMode::GAMEMODE_CHALLENGE_ART_CHALLENGE_SUNFLOWER ||
		mGameMode == GameMode::GAMEMODE_CHALLENGE_SEEING_STARS;
}

bool LawnApp::IsSquirrelLevel()
{
	return mBoard && mGameMode == GameMode::GAMEMODE_CHALLENGE_SQUIRREL;
}

bool LawnApp::IsIZombieLevel()
{
	if (mBoard == nullptr)
		return false;

	return
		mGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_1 ||
		mGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_2 ||
		mGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_3 ||
		mGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_4 ||
		mGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_5 ||
		mGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_6 ||
		mGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_7 ||
		mGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_8 ||
		mGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_9 ||
		mGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_ENDLESS;
}

bool LawnApp::IsShovelLevel()
{
	return mBoard && mGameMode == GameMode::GAMEMODE_CHALLENGE_SHOVEL;
}

bool LawnApp::IsWallnutBowlingLevel()
{
	if (mBoard == nullptr)
		return false;

	if (mGameMode == GameMode::GAMEMODE_CHALLENGE_WALLNUT_BOWLING || mGameMode == GameMode::GAMEMODE_CHALLENGE_WALLNUT_BOWLING_2)
		return true;

	return IsAdventureMode() && mBoard->mLevel == 5;
}

bool LawnApp::IsSlotMachineLevel()
{
	return (mBoard && mGameMode == GameMode::GAMEMODE_CHALLENGE_SLOT_MACHINE);
}

bool LawnApp::IsWhackAZombieLevel()
{
	if (mBoard == nullptr)
		return false;

	if (mGameMode == GameMode::GAMEMODE_CHALLENGE_WHACK_A_ZOMBIE)
		return true;

	return IsAdventureMode() && mBoard->mLevel == 15;
}

bool LawnApp::IsLittleTroubleLevel()
{
	return (mBoard && (mGameMode == GameMode::GAMEMODE_CHALLENGE_LITTLE_TROUBLE || (mGameMode == GameMode::GAMEMODE_ADVENTURE && mBoard->mLevel == 25)));
}

bool LawnApp::IsScaryPotterLevel()
{
	if (mGameMode >= GameMode::GAMEMODE_SCARY_POTTER_1 && mGameMode <= GameMode::GAMEMODE_SCARY_POTTER_ENDLESS)
		return true;

	return IsAdventureMode() && mBoard && mBoard->mLevel == 35;
}

bool LawnApp::IsStormyNightLevel()
{
	if (mBoard == nullptr)
		return false;

	if (mGameMode == GameMode::GAMEMODE_CHALLENGE_STORMY_NIGHT)
		return true;

	return IsAdventureMode() && mBoard->mLevel == 40;
}

bool LawnApp::IsBungeeBlitzLevel()
{
	if (mBoard == nullptr)
		return false;

	if (mGameMode == GameMode::GAMEMODE_CHALLENGE_BUNGEE_BLITZ)
		return true;

	return IsAdventureMode() && mBoard->mLevel == 45;
}

bool LawnApp::IsMiniBossLevel()
{
	if (mBoard == nullptr)
		return false;

	return IsAdventureMode() && (mBoard->mLevel == 10 || mBoard->mLevel == 20 || mBoard->mLevel == 30);
}

bool LawnApp::IsFinalBossLevel()
{
	if (mBoard == nullptr)
		return false;

	if (mGameMode == GameMode::GAMEMODE_CHALLENGE_FINAL_BOSS)
		return true;

	return IsAdventureMode() && mBoard->mLevel == 50;
}

bool LawnApp::IsChallengeWithoutSeedBank()
{
	return
		mGameMode == GameMode::GAMEMODE_CHALLENGE_RAINING_SEEDS ||
		mGameMode == GameMode::GAMEMODE_UPSELL ||
		mGameMode == GameMode::GAMEMODE_INTRO ||
		IsWhackAZombieLevel() ||
		IsSquirrelLevel() ||
		IsScaryPotterLevel() ||
		mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN ||
		mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM;
}

bool LawnApp::IsNight()
{
	if (IsIceDemo() || mPlayerInfo == nullptr)
		return false;

	return (mPlayerInfo->mLevel >= 11 && mPlayerInfo->mLevel <= 20) || (mPlayerInfo->mLevel >= 31 && mPlayerInfo->mLevel <= 40) || mPlayerInfo->mLevel == 50;
}

int LawnApp::GetCurrentChallengeIndex()
{
	return static_cast<int>(mGameMode) - static_cast<int>(GameMode::GAMEMODE_SURVIVAL_NORMAL_STAGE_1);
}

const ChallengeDefinition& LawnApp::GetCurrentChallengeDef()
{
	return GetChallengeDefinition(GetCurrentChallengeIndex());
}

PottedPlant* LawnApp::GetPottedPlantByIndex(int thePottedPlantIndex)
{
	PVZP_ASSERT(thePottedPlantIndex >= 0 && thePottedPlantIndex < mPlayerInfo->mNumPottedPlants);
	return &mPlayerInfo->mPottedPlant[thePottedPlantIndex];
}

bool LawnApp::UpdateAppStep(bool* updated)
{
	if (mCloseRequest)
	{
		Shutdown();
		return false;
	}

	mRelayAvatarCache.Poll(*this);
	return SexyAppBase::UpdateAppStep(updated);
}

bool LawnApp::UpdateApp()
{
	if (mCloseRequest)
	{
		Shutdown();
		return false;
	}

	mRelayAvatarCache.Poll(*this);

	//if (mLoadingThreadCompleted)
	//{
	//	LoadingThreadCompleted();
	//}

	bool updated = SexyAppBase::UpdateApp();

	//if (mLoadingThreadCompleted && !mExitToTop)
	//{
	//	CheckForUpdates();
	//}

	return updated;
}

void LawnApp::CloseRequestAsync()
{
	mExitToTop = true;
	mCloseRequest = true;
}

bool LawnApp::ShouldSendQqAvatarForOnline() const
{
#ifdef PVZ_RELAY_ONLINE
	const auto server = RelayOnline::Selected();
	if (!server.IsOfficial() || !RelayOnline::CapabilitiesFor(server).avatar ||
		(mRelay && mRelay->IsRoom() && mRelay->GetRoom().serverAddress != server.address))
		return false;
	if (!mClientSettings.mUseQqAvatar)
		return false;
	if (!RelayOnline::HasCloudSaveKey())
		return false;
	const auto* profile = RealPlayerProfile();
	return profile && profile->LoadPreferQqAvatar();
#else
	return false;
#endif
}

void LawnApp::OnUseQqAvatarSettingChanged()
{
	if (!mClientSettings.mUseQqAvatar)
		mRelayAvatarCache.ClearGpuCache();
#ifdef PVZ_RELAY_ONLINE
	if (mRelay && mRelay->IsRoom())
	{
		const auto* profile = RealPlayerProfile();
		const int avatar = profile ? std::clamp(profile->LoadRelayAvatarId(), 0, 4) : 0;
		mRelay->ChangeRoomAvatar(avatar);
	}
#endif
}

void LawnApp::RecordSelfQqAvatar(std::string_view theToken, std::uint32_t theRev)
{
	if (!theToken.empty() && theRev > 0)
	{
		mSelfQqAvatarToken = std::string(theToken);
		mSelfQqAvatarRev = theRev;
	}
}

void LawnApp::EvictSelfQqAvatarCache()
{
	if (!mSelfQqAvatarToken.empty())
	{
		mRelayAvatarCache.EvictToken(mSelfQqAvatarToken);
		mSelfQqAvatarToken.clear();
		mSelfQqAvatarRev = 0;
	}
#ifdef PVZ_RELAY_ONLINE
	if (mRelay && mRelay->IsRoom())
	{
		const auto* profile = RealPlayerProfile();
		const int avatar = profile ? std::clamp(profile->LoadRelayAvatarId(), 0, 4) : 0;
		mRelay->ChangeRoomAvatar(avatar);
	}
#endif
}

SeedType LawnApp::GetAwardSeedForLevel(int theLevel)
{
	int aArea = (theLevel - 1) / LEVELS_PER_AREA + 1;
	int aSub = (theLevel - 1) % LEVELS_PER_AREA + 1;
	int aSeedsHasGot = (aArea - 1) * 8 + aSub;  // in general, each area awards 8 plants and each level awards 1
	if (aSub >= 10)
	{
		aSeedsHasGot -= 2;  // 2 levels in this area don't award a new plant
	}
	else if (aSub >= 5)
	{
		aSeedsHasGot -= 1;  // 1 level in this area doesn't award a new plant
	}
	if (aSeedsHasGot > 40)
	{
		aSeedsHasGot = 40;
	}

	return (SeedType)aSeedsHasGot;
}

int LawnApp::GetSeedsAvailable()
{
	if (IsRelayRoomMatch())
		return SEED_IMITATER + 1;
	return GetProfileSeedsAvailable(*mPlayerInfo);
}

int LawnApp::GetProfileSeedsAvailable(const PlayerInfo& theProfile)
{
	int aLevel = theProfile.GetLevel();
	if (theProfile.mFinishedAdventure > 0 || aLevel > 50)
	{
		return 49;
	}

	SeedType aSeedTypeMax = GetAwardSeedForLevel(aLevel);
	return std::min(SEED_LOADOUT_EMPTY, aSeedTypeMax);
}

bool LawnApp::HasSeedType(SeedType theSeedType)
{
	if (IsRelayRoomMatch())
		return IsChooserSeed(theSeedType) && (theSeedType < SEED_EXT_FIRST || ExtensionPlants::Available(theSeedType));
	return ProfileHasSeedType(*mPlayerInfo, theSeedType);
}

bool LawnApp::ProfileHasSeedType(const PlayerInfo& theProfile, SeedType theSeedType)
{
	if (theSeedType >= SEED_EXT_FIRST) return ExtensionPlants::Available(theSeedType);
	if (IsTrialStageLocked() && theSeedType >= SeedType::SEED_JALAPENO)
		return false;

	switch (theSeedType)
	{
	case SeedType::SEED_GATLINGPEA:
		return theProfile.mPurchases[StoreItem::STORE_ITEM_PLANT_GATLINGPEA] > 0;
	case SeedType::SEED_TWINSUNFLOWER:
		return theProfile.mPurchases[StoreItem::STORE_ITEM_PLANT_TWINSUNFLOWER] > 0;
	case SeedType::SEED_GLOOMSHROOM:
		return theProfile.mPurchases[StoreItem::STORE_ITEM_PLANT_GLOOMSHROOM] > 0;
	case SeedType::SEED_CATTAIL:
		return theProfile.mPurchases[StoreItem::STORE_ITEM_PLANT_CATTAIL] > 0;
	case SeedType::SEED_WINTERMELON:
		return theProfile.mPurchases[StoreItem::STORE_ITEM_PLANT_WINTERMELON] > 0;
	case SeedType::SEED_GOLD_MAGNET:
		return theProfile.mPurchases[StoreItem::STORE_ITEM_PLANT_GOLD_MAGNET] > 0;
	case SeedType::SEED_SPIKEROCK:
		return theProfile.mPurchases[StoreItem::STORE_ITEM_PLANT_SPIKEROCK] > 0;
	case SeedType::SEED_COBCANNON:
		return theProfile.mPurchases[StoreItem::STORE_ITEM_PLANT_COBCANNON] > 0;
	case SeedType::SEED_IMITATER:
		return theProfile.mPurchases[StoreItem::STORE_ITEM_PLANT_IMITATER] > 0;
	default:
		return theSeedType < GetProfileSeedsAvailable(theProfile);
	}
}

bool LawnApp::CanAddReanimations(unsigned int count) const
{
	return mEffectSystem->mReanimationHolder->mReanimations.HasCapacity(count);
}

Reanimation* LawnApp::AddReanimation(float theX, float theY, int theRenderOrder, ReanimationType theReanimationType)
{
	return mEffectSystem->mReanimationHolder->AllocReanimation(theX, theY, theRenderOrder, theReanimationType);
}

PvzpParticleSystem* LawnApp::AddPvzpParticle(float theX, float theY, int theRenderOrder, ParticleEffect theEffect)
{
	const int aIdx = static_cast<int>(theEffect);
	if (!mEffectSystem || !mEffectSystem->mParticleHolder || !gParticleDefArray || aIdx < 0 || aIdx >= gParticleDefCount)
		return nullptr;
	PvzpParticleSystem* aSys = mEffectSystem->mParticleHolder->AllocParticleSystem(theX, theY, theRenderOrder, theEffect);
	if (aSys && mBoard && mGameScene == GameScenes::SCENE_PLAYING && !mBoard->mPaused && RelaySyncV2::IsSyncV2CaptureActive())
	{
		const auto aClass = RelaySyncV2::ClassifyParticleEffect(theEffect);
		if (aClass == RelaySyncV2::ParticleSyncClass::Burst_P0 ||
			aClass == RelaySyncV2::ParticleSyncClass::Burst_P1 ||
			aClass == RelaySyncV2::ParticleSyncClass::Burst_P2)
		{
			RelaySyncV2::TapNativeParticleSpawn(*mBoard, static_cast<uint32_t>(ParticleGetID(aSys)),
				theEffect, theX, theY, theRenderOrder);
		}
	}
	return aSys;
}

ParticleSystemID LawnApp::ParticleGetID(PvzpParticleSystem* theParticle)
{
	return (ParticleSystemID)mEffectSystem->mParticleHolder->mParticleSystems.DataArrayGetID(theParticle);
}

ReanimationID LawnApp::ReanimationGetID(Reanimation* theReanimation)
{
	return static_cast<ReanimationID>(mEffectSystem->mReanimationHolder->mReanimations.DataArrayGetID(theReanimation));
}

PvzpParticleSystem* LawnApp::ParticleGet(ParticleSystemID theParticleID)
{
	return mEffectSystem->mParticleHolder->mParticleSystems.DataArrayGet(static_cast<unsigned int>(theParticleID));
}

PvzpParticleSystem* LawnApp::ParticleTryToGet(ParticleSystemID theParticleID)
{
	return mEffectSystem->mParticleHolder->mParticleSystems.DataArrayTryToGet(static_cast<unsigned int>(theParticleID));
}

Reanimation* LawnApp::ReanimationGet(ReanimationID theReanimationID)
{
	return mEffectSystem->mReanimationHolder->mReanimations.DataArrayGet(static_cast<unsigned int>(theReanimationID));
}

Reanimation* LawnApp::ReanimationTryToGet(ReanimationID theReanimationID)
{
	return mEffectSystem->mReanimationHolder->mReanimations.DataArrayTryToGet(static_cast<unsigned int>(theReanimationID));
}

void LawnApp::RemoveReanimation(ReanimationID theReanimationID)
{
	Reanimation* aReanim = ReanimationTryToGet(theReanimationID);
	if (aReanim)
	{
		aReanim->ReanimationDie();
	}
}

void LawnApp::RemoveParticle(ParticleSystemID theParticleID)
{
	PvzpParticleSystem* aParticle = ParticleTryToGet(theParticleID);
	if (aParticle)
	{
		aParticle->ParticleSystemDie();
	}
}

bool LawnApp::AdvanceCrazyDaveText()
{
	std::string aMessageName = std::format("[CRAZY_DAVE_{}]", mCrazyDaveMessageIndex + 1);
	if (!PvzpStringListExists(aMessageName))
	{
		return false;
	}

	CrazyDaveTalkIndex(mCrazyDaveMessageIndex + 1);
	return true;
}

std::string LawnApp::GetCrazyDaveText(int theMessageIndex)
{
	if (theMessageIndex == 2000)
		return GetString("CRAZY_DAVE_2000", "{NO_CLICK}Plant Gatling Peas directly! They fire four peas per burst.");
	if (theMessageIndex == 2001)
		return GetString("CRAZY_DAVE_2001", "{NO_SOUND}{NO_CLICK}Plant Twin Sunflowers directly! They produce two sun each round.");
	if (theMessageIndex == 2002)
		return GetString("CRAZY_DAVE_2002", "{NO_SOUND}{NO_CLICK}Plant Gloom-shrooms directly! They spray nearby zombies day and night.");
	if (theMessageIndex == 2003)
		return GetString("CRAZY_DAVE_2003", "{NO_SOUND}{NO_CLICK}Plant Cattails on land or water! Their spikes home in on zombies.");
	if (theMessageIndex == 2004)
		return GetString("CRAZY_DAVE_2004", "{NO_SOUND}{NO_CLICK}Plant Winter Melons directly! They slow groups of zombies.");
	if (theMessageIndex == 2006)
		return GetString("CRAZY_DAVE_2006", "{NO_SOUND}{NO_CLICK}Plant Spikerocks directly on the ground! They can pop tires again and again.");
	if (theMessageIndex == 2007)
		return GetString("CRAZY_DAVE_2007", "{NO_SOUND}{NO_CLICK}Plant a Cob Cannon across two tiles, then select it and aim to fire!");

	std::string aMessage = std::format("[CRAZY_DAVE_{}]", theMessageIndex);
	aMessage = PvzpReplaceString(aMessage, "{PLAYER_NAME}", mPlayerInfo->mName);
	aMessage = PvzpReplaceString(aMessage, "{MONEY}", GetMoneyString(mPlayerInfo->mCoins));
	int aCost = StoreScreen::GetItemCost(StoreItem::STORE_ITEM_PACKET_UPGRADE);
	aMessage = PvzpReplaceString(aMessage, "{UPGRADE_COST}", GetMoneyString(aCost));
	return aMessage;
}

bool LawnApp::CanShowAlmanac()
{
	return true;
}

bool LawnApp::HasUnlockedVanillaStore() const
{
	if (mPlayerInfo == nullptr)
		return false;
	return mPlayerInfo->mFinishedAdventure > 0 || mPlayerInfo->mHasSeenUpsell || mPlayerInfo->mLevel >= 25;
}

bool LawnApp::CanShowStore()
{
	if (IsIceDemo())
		return false;

	if (mPlayerInfo == nullptr)
		return false;

	return HasUnlockedVanillaStore() || mPlayerInfo->mLevel >= 2 || mPlayerInfo->mCoins > 0;
}

bool LawnApp::IsSoloHexWarehouseEligibleForCurrentLevel() const
{
	return !UsesRelayCombatRules() && mPlayerInfo != nullptr &&
		RelayHexWarehouse::IsModeEligible(mGameMode, false);
}

bool LawnApp::HasSoloActiveWarehouseHexes() const
{
	return !UsesRelayCombatRules() && !mSoloActiveWarehouseHexIds.empty();
}

bool LawnApp::HasActiveCombatPerks() const
{
	return UsesRelayCombatRules() || !GetRelayPerks().HeldPerks().empty();
}

void LawnApp::SyncSoloWarehousePreviewPerks()
{
	if (UsesRelayCombatRules())
		return;
	mRelayPerks = {};
	if (!IsSoloHexWarehouseEligibleForCurrentLevel())
		return;
	auto& store = RelayHexWarehouseStore::Global();
	store.EnsureLoadedForProfile(mPlayerInfo->mId);
	for (const auto& id : store.PreviewActiveIdsForBattle())
	{
		const auto resolved = RelayHexWarehouse::ResolveItem(id);
		if (resolved.Valid())
			mRelayPerks.AddLevel(*resolved.definition, resolved.quality);
	}
}

void LawnApp::ApplySoloWarehouseHexIds(const std::vector<std::string>& theIds)
{
	mSoloActiveWarehouseHexIds.clear();
	mRelayPerks = {};
	for (const auto& id : theIds)
	{
		const auto resolved = RelayHexWarehouse::ResolveItem(id);
		if (resolved.Valid() && RelayHexWarehouse::IsSoloEligible(*resolved.definition, resolved.quality))
		{
			mSoloActiveWarehouseHexIds.push_back(id);
			mRelayPerks.AddLevel(*resolved.definition, resolved.quality);
		}
	}
}

bool LawnApp::CanShowZenGarden()
{
	if (mPlayerInfo == nullptr)
		return false;

	if (IsTrialStageLocked())
		return false;

	return HasFinishedAdventure() || mPlayerInfo->mLevel >= 45;
}

bool LawnApp::CanSpawnYetis()
{
	const ZombieDefinition& aZombieDef = GetZombieDefinition(ZombieType::ZOMBIE_YETI);
	return HasFinishedAdventure() && (mPlayerInfo->mFinishedAdventure >= 2 || mPlayerInfo->mLevel >= aZombieDef.mStartingLevel);
}

bool LawnApp::IsCustomMinigame(GameMode theGameMode)
{
	return theGameMode >= GameMode::GAMEMODE_CHALLENGE_NEW_COLUMN &&
		theGameMode <= GameMode::GAMEMODE_CHALLENGE_WATERWAY_TRACKS;
}

std::string LawnApp::GetChallengeDisplayName(GameMode theGameMode)
{
	switch (theGameMode)
	{
	case GameMode::GAMEMODE_CHALLENGE_NEW_COLUMN:
		return GetString("CUSTOM_MINIGAME_NEW_COLUMN", "Column Like You See 'Em+");
	case GameMode::GAMEMODE_CHALLENGE_SNOW_SKATING:
		return GetString("CUSTOM_MINIGAME_SNOW_SKATING", "Snow Skating");
	case GameMode::GAMEMODE_CHALLENGE_FULL_POOL_DRIFTWOOD:
		return GetString("CUSTOM_MINIGAME_FULL_POOL_DRIFTWOOD", "Full Pool Driftwood");
	case GameMode::GAMEMODE_CHALLENGE_RANDOM_PROJECTILES:
		return GetString("CUSTOM_MINIGAME_RANDOM_PROJECTILES", "Random Projectiles");
	case GameMode::GAMEMODE_CHALLENGE_GARGANTUAR_LEGION:
		return GetString("CUSTOM_MINIGAME_GARGANTUAR_LEGION", "Gargantuar Legion");
	case GameMode::GAMEMODE_CHALLENGE_WATERWAY_TRACKS:
		return GetString("CUSTOM_MINIGAME_WATERWAY_TRACKS", "Waterway Switch");
	default:
		break;
	}
	const int aChallengeIndex = static_cast<int>(theGameMode) - static_cast<int>(GameMode::GAMEMODE_SURVIVAL_NORMAL_STAGE_1);
	if (aChallengeIndex >= 0 && aChallengeIndex < NUM_CHALLENGE_MODES)
		return std::string(PvzpStringTranslate(GetChallengeDefinition(aChallengeIndex).mChallengeName));
	return {};
}

bool LawnApp::HasBeatenChallenge(GameMode theGameMode)
{
	if (mPlayerInfo == nullptr)
		return false;

	if (IsCustomMinigame(theGameMode))
		return mPlayerInfo->GetCustomMinigameRecord(theGameMode) > 0;

	int aChallengeIndex = theGameMode - GameMode::GAMEMODE_SURVIVAL_NORMAL_STAGE_1;
	PVZP_ASSERT(aChallengeIndex >= 0 && aChallengeIndex < NUM_CHALLENGE_MODES);
	if (IsSurvivalNormal(theGameMode))
	{
		return mPlayerInfo->mChallengeRecords[aChallengeIndex] >= SURVIVAL_NORMAL_FLAGS;
	}
	if (IsSurvivalHard(theGameMode))
	{
		return mPlayerInfo->mChallengeRecords[aChallengeIndex] >= SURVIVAL_HARD_FLAGS;
	}
	if (IsSurvivalEndless(theGameMode) || IsEndlessScaryPotter(theGameMode) || IsEndlessIZombie(theGameMode))
	{
		return false;
	}
	return mPlayerInfo->mChallengeRecords[aChallengeIndex] > 0;
}

bool LawnApp::HasFinishedAdventure()
{
	return mPlayerInfo && mPlayerInfo->mFinishedAdventure > 0;
}

bool LawnApp::IsFirstTimeAdventureMode()
{
	return IsAdventureMode() && !IsRelayRoomMatch() && !HasFinishedAdventure();
}

void LawnApp::CrazyDaveEnter()
{
	PVZP_ASSERT(mCrazyDaveState == CRAZY_DAVE_OFF);
	PVZP_ASSERT(!ReanimationTryToGet(mCrazyDaveReanimID));

	Reanimation* aCrazyDaveReanim = AddReanimation(0.0f, 0.0f, 0, ReanimationType::REANIM_CRAZY_DAVE);
	if (!aCrazyDaveReanim)
		return;
	aCrazyDaveReanim->mIsAttachment = true;
	aCrazyDaveReanim->SetBasePoseFromAnim("anim_idle_handing");
	mCrazyDaveReanimID = ReanimationGetID(aCrazyDaveReanim);
	aCrazyDaveReanim->PlayReanim("anim_enter", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 0, 24.0f);

	mCrazyDaveState = CrazyDaveState::CRAZY_DAVE_ENTERING;
	mCrazyDaveMessageIndex = -1;
	mCrazyDaveMessageText.clear();
	mCrazyDaveBlinkCounter = RandRangeInt(400, 800);

	if (mGameScene == GameScenes::SCENE_LEVEL_INTRO && IsStormyNightLevel())
	{
		aCrazyDaveReanim->mColorOverride = Color(64, 64, 64);
	}
}

void LawnApp::CrazyDaveDie()
{
	Reanimation* aCrazyDaveReanim = ReanimationTryToGet(mCrazyDaveReanimID);
	if (aCrazyDaveReanim)
	{
		aCrazyDaveReanim->ReanimationDie();
	}

	mCrazyDaveState = CrazyDaveState::CRAZY_DAVE_OFF;
	mCrazyDaveReanimID = ReanimationID::REANIMATIONID_NULL;
	mCrazyDaveBlinkReanimID = ReanimationID::REANIMATIONID_NULL;
	mCrazyDaveMessageIndex = -1;
	mCrazyDaveMessageText.clear();

	CrazyDaveStopSound();
}

void LawnApp::CrazyDaveLeave()
{
	Reanimation* aCrazyDaveReanim = ReanimationTryToGet(mCrazyDaveReanimID);
	if (aCrazyDaveReanim)
	{
		if (mCrazyDaveState == CrazyDaveState::CRAZY_DAVE_HANDING_TALKING || mCrazyDaveState == CrazyDaveState::CRAZY_DAVE_HANDING_IDLING)
		{
			CrazyDaveDoneHanding();
		}

		aCrazyDaveReanim->PlayReanim("anim_leave", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 24.0f);
		aCrazyDaveReanim->SetImageOverride("Dave_mouths", nullptr);

		mCrazyDaveState = CrazyDaveState::CRAZY_DAVE_LEAVING;
		mCrazyDaveMessageIndex = -1;
		mCrazyDaveMessageText.clear();

		CrazyDaveStopSound();
	}
}

void LawnApp::CrazyDaveTalkIndex(int theMessageIndex)
{
	mCrazyDaveMessageIndex = theMessageIndex;
	std::string aMessageText = GetCrazyDaveText(theMessageIndex);
	CrazyDaveTalkMessage(aMessageText);
}

void LawnApp::CrazyDaveDoneHanding()
{
	Reanimation* aCrazyDaveReanim = ReanimationTryToGet(mCrazyDaveReanimID);
	if (!aCrazyDaveReanim)
		return;
	ReanimatorTrackInstance* aHandTrackInstance = aCrazyDaveReanim->GetTrackInstanceByName("Dave_handinghand");
	AttachmentDie(aHandTrackInstance->mAttachmentID);

	PvzpLogLn("DoneHanding");
}

void LawnApp::CrazyDaveStopSound()
{
	mSoundSystem->StopFoley(FoleyType::FOLEY_CRAZY_DAVE_SHORT);
	mSoundSystem->StopFoley(FoleyType::FOLEY_CRAZY_DAVE_LONG);
	mSoundSystem->StopFoley(FoleyType::FOLEY_CRAZY_DAVE_EXTRA_LONG);
	mSoundSystem->StopFoley(FoleyType::FOLEY_CRAZY_DAVE_CRAZY);
}

void LawnApp::CrazyDaveTalkMessage(const std::string& theMessage)
{
	Reanimation* aCrazyDaveReanim = ReanimationTryToGet(mCrazyDaveReanimID);
	if (!aCrazyDaveReanim)
		return;

	bool doHanding = false;
	if (theMessage.find("{HANDING}") != std::string::npos)
	{
		doHanding = true;
	}
	if ((mCrazyDaveState == CrazyDaveState::CRAZY_DAVE_HANDING_TALKING || mCrazyDaveState == CrazyDaveState::CRAZY_DAVE_HANDING_IDLING) && !doHanding)
	{
		CrazyDaveDoneHanding();
	}

	bool doSound = true;
	if (theMessage.find("{NO_SOUND}") != std::string::npos)
	{
		doSound = false;
	}
	else
	{
		CrazyDaveStopSound();
	}

	int aWordsCount = 0;
	bool isControlWord = false;
	for (size_t i = 0; i < theMessage.size(); i++)  // byte count tracks CJK talk duration better than code points
	{
		if (theMessage[i] == '{')
		{
			isControlWord = true;
		}
		else if (theMessage[i] == '}')
		{
			isControlWord = false;
		}
		else if (!isControlWord)
		{
			aWordsCount++;
		}
	}

	aCrazyDaveReanim->SetImageOverride("Dave_mouths", nullptr);

	if (mCrazyDaveState != CrazyDaveState::CRAZY_DAVE_TALKING || doSound)
	{
		if (doHanding)
		{
			aCrazyDaveReanim->PlayReanim("anim_talk_handing", ReanimLoopType::REANIM_LOOP, 50, 12.0f);

			if (doSound)
			{
				if (theMessage.find("{SHORT_SOUND}") != std::string::npos)
				{
					PlayFoley(FoleyType::FOLEY_CRAZY_DAVE_SHORT);
				}
				else if (theMessage.find("{SCREAM}") != std::string::npos)
				{
					PlayFoley(FoleyType::FOLEY_CRAZY_DAVE_SCREAM);
				}
				else
				{
					PlayFoley(FoleyType::FOLEY_CRAZY_DAVE_LONG);
				}
			}

			mCrazyDaveState = CrazyDaveState::CRAZY_DAVE_HANDING_TALKING;
		}
		else if (theMessage.find("{SHAKE}") != std::string::npos)
		{
			aCrazyDaveReanim->PlayReanim("anim_crazy", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 50, 12.0f);

			if (doSound)
			{
				PlayFoley(FoleyType::FOLEY_CRAZY_DAVE_CRAZY);
			}

			mCrazyDaveState = CrazyDaveState::CRAZY_DAVE_TALKING;
		}
		else if (theMessage.find("{SCREAM}") != std::string::npos)
		{
			aCrazyDaveReanim->PlayReanim("anim_smalltalk", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 50, 12.0f);

			if (doSound)
			{
				PlayFoley(FoleyType::FOLEY_CRAZY_DAVE_SCREAM);
			}

			mCrazyDaveState = CrazyDaveState::CRAZY_DAVE_TALKING;
		}
		else if (theMessage.find("{SCREAM2}") != std::string::npos)
		{
			aCrazyDaveReanim->PlayReanim("anim_mediumtalk", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 50, 12.0f);

			if (doSound)
			{
				PlayFoley(FoleyType::FOLEY_CRAZY_DAVE_SCREAM_2);
			}

			mCrazyDaveState = CrazyDaveState::CRAZY_DAVE_TALKING;
		}
		else if (theMessage.find("{SHOW_WALLNUT}") != std::string::npos)
		{
			aCrazyDaveReanim->PlayReanim("anim_talk_handing", ReanimLoopType::REANIM_LOOP, 50, 12.0f);

			if (Reanimation* aWallnutReanim = AddReanimation(0.0f, 0.0f, 0, ReanimationType::REANIM_WALLNUT))
			{
				aWallnutReanim->PlayReanim("anim_idle", ReanimLoopType::REANIM_LOOP, 0, 12.0f);
				PvzpLogLn("Handed");

				ReanimatorTrackInstance* aHandTrackInstance = aCrazyDaveReanim->GetTrackInstanceByName("Dave_handinghand");
				AttachEffect* aAttachEffect = AttachReanim(aHandTrackInstance->mAttachmentID, aWallnutReanim, 100.0f, 393.0f);
				if (aAttachEffect)
				{
					aAttachEffect->mOffset.m00 = 1.2f;
					aAttachEffect->mOffset.m11 = 1.2f;
				}
			}

			aCrazyDaveReanim->Update();

			if (doSound)
			{
				PlayFoley(FoleyType::FOLEY_CRAZY_DAVE_SCREAM_2);
			}

			mCrazyDaveState = CrazyDaveState::CRAZY_DAVE_HANDING_TALKING;
		}
		else if (theMessage.find("{SHOW_HAMMER}") != std::string::npos)
		{
			aCrazyDaveReanim->PlayReanim("anim_talk_handing", ReanimLoopType::REANIM_LOOP, 50, 12.0f);

			if (Reanimation* aHammerReanim = AddReanimation(0.0f, 0.0f, 0, ReanimationType::REANIM_HAMMER))
			{
				aHammerReanim->PlayReanim("anim_whack_zombie", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 0, 24.0f);
				aHammerReanim->mAnimTime = 1.0f;

				ReanimatorTrackInstance* aHandTrackInstance = aCrazyDaveReanim->GetTrackInstanceByName("Dave_handinghand");
				AttachEffect* aAttachEffect = AttachReanim(aHandTrackInstance->mAttachmentID, aHammerReanim, 62.0f, 445.0f);
				if (aAttachEffect)
				{
					aAttachEffect->mOffset.m00 = 1.5f;
					aAttachEffect->mOffset.m11 = 1.5f;
				}
			}

			aCrazyDaveReanim->Update();

			if (doSound)
			{
				PlayFoley(FoleyType::FOLEY_CRAZY_DAVE_LONG);
			}

			mCrazyDaveState = CrazyDaveState::CRAZY_DAVE_HANDING_TALKING;
		}
		else if (theMessage.find("{SHOW_FERTILIZER}") != std::string::npos)
		{
			aCrazyDaveReanim->PlayReanim("anim_talk_handing", ReanimLoopType::REANIM_LOOP, 50, 12.0f);

			if (Reanimation* aFertilizerReanim = AddReanimation(0.0f, 0.0f, 0, ReanimationType::REANIM_ZENGARDEN_FERTILIZER))
			{
				aFertilizerReanim->PlayReanim("bag", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 0, 24.0f);
				aFertilizerReanim->mAnimRate = 0.0f;

				ReanimatorTrackInstance* aHandTrackInstance = aCrazyDaveReanim->GetTrackInstanceByName("Dave_handinghand");
				AttachReanim(aHandTrackInstance->mAttachmentID, aFertilizerReanim, 102.0f, 412.0f);
			}
			aCrazyDaveReanim->Update();

			if (doSound)
			{
				PlayFoley(FoleyType::FOLEY_CRAZY_DAVE_LONG);
			}

			mCrazyDaveState = CrazyDaveState::CRAZY_DAVE_HANDING_TALKING;
		}
		else if (theMessage.find("{SHOW_TREE_FOOD}") != std::string::npos)
		{
			aCrazyDaveReanim->PlayReanim("anim_talk_handing", ReanimLoopType::REANIM_LOOP, 50, 12.0f);

			if (Reanimation* aTreeFoodReanim = AddReanimation(0.0f, 0.0f, 0, ReanimationType::REANIM_TREEOFWISDOM_TREEFOOD))
			{
				aTreeFoodReanim->PlayReanim("bag", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 0, 24.0f);
				aTreeFoodReanim->mAnimRate = 0.0f;

				ReanimatorTrackInstance* aHandTrackInstance = aCrazyDaveReanim->GetTrackInstanceByName("Dave_handinghand");
				AttachReanim(aHandTrackInstance->mAttachmentID, aTreeFoodReanim, 102.0f, 412.0f);
			}
			aCrazyDaveReanim->Update();

			if (doSound)
			{
				PlayFoley(FoleyType::FOLEY_CRAZY_DAVE_LONG);
			}

			mCrazyDaveState = CrazyDaveState::CRAZY_DAVE_HANDING_TALKING;
		}
		else if (theMessage.find("{SHOW_MONEYBAG}") != std::string::npos)
		{
			aCrazyDaveReanim->PlayReanim("anim_talk_handing", ReanimLoopType::REANIM_LOOP, 50, 12.0f);

			if (Reanimation* aMoneyBagReanim = AddReanimation(0.0f, 0.0f, 0, ReanimationType::REANIM_ZENGARDEN_FERTILIZER))
			{
				aMoneyBagReanim->PlayReanim("bag", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 0, 24.0f);
				aMoneyBagReanim->mAnimRate = 0.0f;
				aMoneyBagReanim->SetImageOverride("bag", IMAGE_MONEYBAG);

				ReanimatorTrackInstance* aHandTrackInstance = aCrazyDaveReanim->GetTrackInstanceByName("Dave_handinghand");
				AttachReanim(aHandTrackInstance->mAttachmentID, aMoneyBagReanim, 90.0f, 405.0f);
			}
			aCrazyDaveReanim->Update();
			if (doSound)
			{
				PlayFoley(FoleyType::FOLEY_CRAZY_DAVE_LONG);
			}

			mCrazyDaveState = CrazyDaveState::CRAZY_DAVE_HANDING_TALKING;
		}
		else
		{
			if (aWordsCount < 23)
			{
				aCrazyDaveReanim->PlayReanim("anim_smalltalk", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 50, 12.0f);

				if (doSound)
				{
					PlayFoley(FoleyType::FOLEY_CRAZY_DAVE_SHORT);
				}

				mCrazyDaveState = CrazyDaveState::CRAZY_DAVE_TALKING;
			}
			else if (aWordsCount < 52)
			{
				aCrazyDaveReanim->PlayReanim("anim_mediumtalk", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 50, 12.0f);

				if (doSound)
				{
					PlayFoley(FoleyType::FOLEY_CRAZY_DAVE_LONG);
				}

				mCrazyDaveState = CrazyDaveState::CRAZY_DAVE_TALKING;
			}
			else
			{
				aCrazyDaveReanim->PlayReanim("anim_blahblah", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 50, 12.0f);

				if (doSound)
				{
					PlayFoley(FoleyType::FOLEY_CRAZY_DAVE_EXTRA_LONG);
				}

				mCrazyDaveState = CrazyDaveState::CRAZY_DAVE_TALKING;
			}
		}
	}

	mCrazyDaveMessageText = theMessage;
}

void LawnApp::CrazyDaveStopTalking()
{
	bool aDoneHanding = true;
	if (mGameMode == GameMode::GAMEMODE_UPSELL)
	{
		aDoneHanding = false;
	}
	if (aDoneHanding && mCrazyDaveState == CrazyDaveState::CRAZY_DAVE_HANDING_TALKING)
	{
		CrazyDaveDoneHanding();
	}

	Reanimation* aCrazyDaveReanim = ReanimationTryToGet(mCrazyDaveReanimID);
	if (!aCrazyDaveReanim)
		return;
	aCrazyDaveReanim->SetImageOverride("Dave_mouths", nullptr);
	if (mCrazyDaveState == CrazyDaveState::CRAZY_DAVE_HANDING_TALKING && !aDoneHanding)
	{
		aCrazyDaveReanim->PlayReanim("anim_idle_handing", ReanimLoopType::REANIM_LOOP, 20, 12.0f);
		mCrazyDaveState = CrazyDaveState::CRAZY_DAVE_HANDING_IDLING;
	}
	else if (mCrazyDaveState == CrazyDaveState::CRAZY_DAVE_TALKING || mCrazyDaveState == CrazyDaveState::CRAZY_DAVE_HANDING_TALKING)
	{
		aCrazyDaveReanim->PlayReanim("anim_idle", ReanimLoopType::REANIM_LOOP, 20, 12.0f);
		mCrazyDaveState = CrazyDaveState::CRAZY_DAVE_IDLING;
	}

	mCrazyDaveMessageIndex = -1;
	mCrazyDaveMessageText.clear();
	CrazyDaveStopSound();
}

void LawnApp::UpdateCrazyDave()
{
	Reanimation* aCrazyDaveReanim = ReanimationTryToGet(mCrazyDaveReanimID);
	if (aCrazyDaveReanim == nullptr)
		return;

	if (mCrazyDaveState == CrazyDaveState::CRAZY_DAVE_ENTERING || mCrazyDaveState == CrazyDaveState::CRAZY_DAVE_TALKING)
	{
		if (aCrazyDaveReanim->mLoopCount > 0)
		{
			aCrazyDaveReanim->PlayReanim("anim_idle", ReanimLoopType::REANIM_LOOP, 20, 12.0f);
			mCrazyDaveState = CrazyDaveState::CRAZY_DAVE_IDLING;
		}
	}
	else if (mCrazyDaveState == CrazyDaveState::CRAZY_DAVE_HANDING_TALKING)
	{
		if (aCrazyDaveReanim->mLoopCount > 0)
		{
			aCrazyDaveReanim->PlayReanim("anim_idle_handing", ReanimLoopType::REANIM_LOOP, 20, 12.0f);
			mCrazyDaveState = CrazyDaveState::CRAZY_DAVE_HANDING_IDLING;
		}
	}
	else if (mCrazyDaveState == CrazyDaveState::CRAZY_DAVE_LEAVING && aCrazyDaveReanim->mLoopCount > 0)
	{
		CrazyDaveDie();
	}

	if (mCrazyDaveState == CrazyDaveState::CRAZY_DAVE_IDLING || mCrazyDaveState == CrazyDaveState::CRAZY_DAVE_HANDING_IDLING)
	{
		if (mCrazyDaveMessageText.find("{MOUTH_BIG_SMILE}") != std::string::npos)
		{
			aCrazyDaveReanim->SetImageOverride("Dave_mouths", IMAGE_REANIM_CRAZYDAVE_MOUTH1);
		}
		else if (mCrazyDaveMessageText.find("{MOUTH_SMALL_SMILE}") != std::string::npos)
		{
			aCrazyDaveReanim->SetImageOverride("Dave_mouths", IMAGE_REANIM_CRAZYDAVE_MOUTH5);
		}
		else if (mCrazyDaveMessageText.find("{MOUTH_BIG_OH}") != std::string::npos)
		{
			aCrazyDaveReanim->SetImageOverride("Dave_mouths", IMAGE_REANIM_CRAZYDAVE_MOUTH4);
		}
		else if (mCrazyDaveMessageText.find("{MOUTH_SMALL_OH}") != std::string::npos)
		{
			aCrazyDaveReanim->SetImageOverride("Dave_mouths", IMAGE_REANIM_CRAZYDAVE_MOUTH6);
		}
	}

	if (mCrazyDaveState == CrazyDaveState::CRAZY_DAVE_IDLING || mCrazyDaveState == CrazyDaveState::CRAZY_DAVE_TALKING ||
		mCrazyDaveState == CrazyDaveState::CRAZY_DAVE_HANDING_TALKING || mCrazyDaveState == CrazyDaveState::CRAZY_DAVE_HANDING_IDLING)
	{
		mCrazyDaveBlinkCounter--;
		if (mCrazyDaveBlinkCounter <= 0)
		{
			mCrazyDaveBlinkCounter = RandRangeInt(400, 800);
			if (Reanimation* aBlinkReanim = AddReanimation(0.0f, 0.0f, 0, ReanimationType::REANIM_CRAZY_DAVE))
			{
				aBlinkReanim->SetFramesForLayer("anim_blink");
				aBlinkReanim->mLoopType = ReanimLoopType::REANIM_PLAY_ONCE_FULL_LAST_FRAME_AND_HOLD;
				aBlinkReanim->mAnimRate = 15.0f;
				aBlinkReanim->AttachToAnotherReanimation(aCrazyDaveReanim, "Dave_head");
				aBlinkReanim->mColorOverride = aCrazyDaveReanim->mColorOverride;
				aCrazyDaveReanim->AssignRenderGroupToTrack("Dave_eye", RENDER_GROUP_HIDDEN);
				mCrazyDaveBlinkReanimID = ReanimationGetID(aBlinkReanim);
			}
		}
	}

	Reanimation* aBlinkReanim = ReanimationTryToGet(mCrazyDaveBlinkReanimID);
	if (aBlinkReanim && aBlinkReanim->mLoopCount > 0)
	{
		aCrazyDaveReanim->AssignRenderGroupToTrack("Dave_eye", RENDER_GROUP_NORMAL);
		RemoveReanimation(mCrazyDaveBlinkReanimID);
		mCrazyDaveBlinkReanimID = ReanimationID::REANIMATIONID_NULL;
	}

	aCrazyDaveReanim->Update();
}

void LawnApp::DrawCrazyDave(Graphics* g)
{
	Reanimation* aCrazyDaveReanim = ReanimationTryToGet(mCrazyDaveReanimID);
	if (aCrazyDaveReanim == nullptr)
		return;

	if (mCrazyDaveMessageText.size())
	{
		Image* aBubbleImage = IMAGE_STORE_SPEECHBUBBLE2;
		int aPosX = 285;
		int aPosY = 20;
		if (GetDialog(Dialogs::DIALOG_STORE))
		{
			aBubbleImage = IMAGE_STORE_SPEECHBUBBLE;
			aPosX -= 180;
			aPosY -= 78;
		}
		else if (mGameMode == GameMode::GAMEMODE_UPSELL)
		{
			aPosX += 130;
			aPosY += 70;
		}
		g->DrawImage(aBubbleImage, aPosX, aPosY);

		std::string aBubbleText = mCrazyDaveMessageText;
		Rect aRect(aPosX + 25, aPosY + 6, 233, 144);
		if (aBubbleText.find("{SHAKE}") != std::string::npos)
		{
			aBubbleText = PvzpReplaceString(aBubbleText, "{SHAKE}", "");
			aRect.mX += rand() % 2;
			aRect.mY += rand() % 2;
		}

		bool clickToContinue = true;
		if (mGameMode == GameMode::GAMEMODE_UPSELL)
		{
			clickToContinue = false;
		}
		else if (aBubbleText.find("{NO_CLICK}") != std::string::npos)
		{
			aBubbleText = PvzpReplaceString(aBubbleText, "{NO_CLICK}", "");
			clickToContinue = false;
		}

		auto aWrapEnum = static_cast<DrawStringJustification>(GetInteger("CRAZY_DAVE_MESSAGE_TEXT_WRAP_ENUM", DS_ALIGN_CENTER_VERTICAL_MIDDLE));
		PvzpDrawStringWrapped(g, aBubbleText, aRect, FONT_BRIANNETOD16, Color::Black, aWrapEnum);
		if (clickToContinue)
		{
			PvzpDrawString(g, GetString("CLICK_TO_CONTINUE", "click to continue"), aPosX + 139, aPosY + 140, FONT_PICO129, Color::Black, DrawStringJustification::DS_ALIGN_CENTER);
		}
	}

	aCrazyDaveReanim->Draw(g);
}

int LawnApp::GetNumPreloadingTasks()
{
	int aTaskCount = 10;
	if (mPlayerInfo)
	{
		for (SeedType i = SeedType::SEED_PEASHOOTER; i < SeedType::NUM_SEED_TYPES; i = static_cast<SeedType>(static_cast<int>(i) + 1))
		{
			if (HasSeedType(i) || HasFinishedAdventure())
			{
				aTaskCount++;
			}
		}

		for (ZombieType i = ZombieType::ZOMBIE_NORMAL; i < ZombieType::ZOMBIE_EXPLORER; i = static_cast<ZombieType>(static_cast<int>(i) + 1))
		{
			if (HasFinishedAdventure() || mPlayerInfo->mLevel >= GetZombieDefinition(i).mStartingLevel)
			{
				if (i != ZombieType::ZOMBIE_BOSS &&
					i != ZombieType::ZOMBIE_CATAPULT &&
					i != ZombieType::ZOMBIE_GARGANTUAR &&
					i != ZombieType::ZOMBIE_DIGGER &&
					i != ZombieType::ZOMBIE_ZAMBONI)
				{
					aTaskCount++;
				}
			}
		}
	}
	return aTaskCount * 68;
}

void LawnApp::PreloadForUser()
{
	int aNumTasks = mCompletedLoadingThreadTasks + GetNumPreloadingTasks();
	if (mTitleScreen && mTitleScreen->mQuickLoadKey != KeyCode::KEYCODE_UNKNOWN)
	{
		PvzpLogLn("preload canceled");
		mNumLoadingThreadTasks = aNumTasks;
		return;
	}

	ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_PUFF, true);
	ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_LAWN_MOWERED_ZOMBIE, true);
	ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_READYSETPLANT, true);
	mCompletedLoadingThreadTasks += 68;
	ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_FINAL_WAVE, true);
	ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_SUN, true);
	ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_TEXT_FADE_ON, true);
	mCompletedLoadingThreadTasks += 68;
	ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_ZOMBIE, true);
	mCompletedLoadingThreadTasks += 68;
	ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_ZOMBIE_NEWSPAPER, true);
	mCompletedLoadingThreadTasks += 68;
	ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_SELECTOR_SCREEN, true);
	mCompletedLoadingThreadTasks += 340;
	ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_ZOMBIE_HAND, true);
	mCompletedLoadingThreadTasks += 68;

	if (mPlayerInfo)
	{
		for (SeedType i = SeedType::SEED_PEASHOOTER; i < SeedType::NUM_SEED_TYPES; i = static_cast<SeedType>(static_cast<int>(i) + 1))
		{
			if (HasSeedType(i) || HasFinishedAdventure())
			{
				Plant::PreloadPlantResources(i);
				if (mCompletedLoadingThreadTasks < aNumTasks)
				{
					mCompletedLoadingThreadTasks += 68;
				}

				if (mTitleScreen && mTitleScreen->mQuickLoadKey != KeyCode::KEYCODE_UNKNOWN)
				{
					PvzpLogLn("preload canceled");
					mNumLoadingThreadTasks = aNumTasks;
					return;
				}

				if (mShutdown || mCloseRequest)
				{
					return;
				}
			}
		}

		for (ZombieType i = ZombieType::ZOMBIE_NORMAL; i < ZombieType::ZOMBIE_EXPLORER; i = static_cast<ZombieType>(static_cast<int>(i) + 1))
		{
			if (!HasFinishedAdventure() && mPlayerInfo->mLevel < GetZombieDefinition(i).mStartingLevel)
			{
				continue;
			}
			if (i == ZombieType::ZOMBIE_BOSS || i == ZombieType::ZOMBIE_CATAPULT || i == ZombieType::ZOMBIE_GARGANTUAR ||
				i == ZombieType::ZOMBIE_DIGGER || i == ZombieType::ZOMBIE_ZAMBONI)
			{
				continue;
			}

			Zombie::PreloadZombieResources(i);
			if (mCompletedLoadingThreadTasks < aNumTasks)
			{
				mCompletedLoadingThreadTasks += 68;
			}

			if (mTitleScreen && mTitleScreen->mQuickLoadKey != KeyCode::KEYCODE_UNKNOWN)
			{
				PvzpLogLn("preload canceled");
				mNumLoadingThreadTasks = aNumTasks;
				return;
			}

			if (mShutdown || mCloseRequest)
			{
				return;
			}
		}
	}

	if (mCompletedLoadingThreadTasks != aNumTasks)
	{
		PvzpLogLn("num preload tasks wasn't calculated correctly");
		mCompletedLoadingThreadTasks = aNumTasks;
	}
}

std::string LawnApp::Pluralize(int theCount, const char* theSingular, const char* thePlural)
{
	if (theCount == 1)
	{
		return PvzpReplaceNumberString(theSingular, "{COUNT}", theCount);
	}

	return PvzpReplaceNumberString(thePlural, "{COUNT}", theCount);
}

int LawnApp::GetNumTrophies(ChallengePage thePage)
{
	int aNumTrophies = 0;

	for (int i = 0; i < NUM_CHALLENGE_MODES; i++)
	{
		const ChallengeDefinition& aDef = GetChallengeDefinition(i);
		if (IsCustomMinigame(aDef.mChallengeMode))
			continue;
		if (aDef.mPage == thePage && HasBeatenChallenge(aDef.mChallengeMode))
		{
			aNumTrophies++;
		}
	}

	return aNumTrophies;
}

int LawnApp::GetNumCustomMinigameTrophies()
{
	int aNumTrophies = 0;
	for (int i = 0; i < NUM_CHALLENGE_MODES; i++)
	{
		const ChallengeDefinition& aDef = GetChallengeDefinition(i);
		if (IsCustomMinigame(aDef.mChallengeMode) && HasBeatenChallenge(aDef.mChallengeMode))
			aNumTrophies++;
	}
	return aNumTrophies;
}

int LawnApp::TrophiesNeedForGoldSunflower()
{
	return 48 - GetNumTrophies(CHALLENGE_PAGE_SURVIVAL) - GetNumTrophies(CHALLENGE_PAGE_CHALLENGE) - GetNumTrophies(CHALLENGE_PAGE_PUZZLE);
}

bool LawnApp::EarnedGoldTrophy()
{
	return HasFinishedAdventure() && TrophiesNeedForGoldSunflower() <= 0;
}

uint8_t LawnApp::ComputeSunflowerTrophyTier(const PlayerInfo* theProfile)
{
	if (!theProfile || theProfile->mFinishedAdventure == 0)
		return 0;

	int aTotalTrophies = 0;
	for (int i = 0; i < NUM_CHALLENGE_MODES; i++)
	{
		const ChallengeDefinition& aDef = GetChallengeDefinition(i);
		if (IsCustomMinigame(aDef.mChallengeMode))
			continue;
		if (aDef.mPage != CHALLENGE_PAGE_SURVIVAL &&
			aDef.mPage != CHALLENGE_PAGE_CHALLENGE &&
			aDef.mPage != CHALLENGE_PAGE_PUZZLE)
			continue;
		if (IsSurvivalEndless(aDef.mChallengeMode) ||
			IsEndlessScaryPotter(aDef.mChallengeMode) ||
			IsEndlessIZombie(aDef.mChallengeMode))
			continue;

		const int aChallengeIndex = static_cast<int>(aDef.mChallengeMode) -
			static_cast<int>(GameMode::GAMEMODE_SURVIVAL_NORMAL_STAGE_1);
		if (aChallengeIndex < 0 || aChallengeIndex >= 100)
			continue;

		const uint32_t aRecord = theProfile->mChallengeRecords[aChallengeIndex];
		bool aBeaten = false;
		if (IsSurvivalNormal(aDef.mChallengeMode))
			aBeaten = aRecord >= SURVIVAL_NORMAL_FLAGS;
		else if (IsSurvivalHard(aDef.mChallengeMode))
			aBeaten = aRecord >= SURVIVAL_HARD_FLAGS;
		else
			aBeaten = aRecord > 0;
		if (aBeaten)
			aTotalTrophies++;
	}
	return aTotalTrophies >= 48 ? 2 : 1;
}

uint8_t LawnApp::LocalSunflowerTrophyTier() const
{
	return ComputeSunflowerTrophyTier(RealPlayerProfile());
}

void LawnApp::FinishZenGardenToturial()
{
	mBoardResult = BoardResult::BOARDRESULT_WON;
	KillBoard();
	PreNewGame(GameMode::GAMEMODE_ADVENTURE, false);
}

bool LawnApp::IsTrialStageLocked()
{
	if (mDebugTrialLocked)
		return true;

	return mTrialType == TrialType::TRIALTYPE_STAGELOCKED;
}

void LawnApp::InitHook()
{
	Chat::Start();
	mTrialType = TrialType::TRIALTYPE_NONE;
	RelayClient::StartHostService();
}

std::string LawnApp::GetMoneyString(int theAmount)
{
	int aValue = theAmount * 10;
	if (aValue > 999999)
	{
		return std::format("${},{:03d},{:03d}", aValue / 1000000, (aValue - aValue / 1000000 * 1000000) / 1000, aValue - aValue / 1000 * 1000);
	}
	else if (aValue > 9999)
	{
		return std::format("${},{:03d}", aValue / 1000, aValue - aValue / 1000 * 1000);
	}
	else
	{
		return std::format("${}", aValue);
	}
}

std::string LawnGetCurrentLevelName()
{
	if (gLawnApp == nullptr)
	{
		return "Before App";
	}
	if (gLawnApp->mGameScene == GameScenes::SCENE_LOADING)
	{
		return "Game Loading";
	}
	if (gLawnApp->mGameScene == GameScenes::SCENE_MENU)
	{
		return "Game Selector";
	}
	if (gLawnApp->mGameScene == GameScenes::SCENE_AWARD)
	{
		return "Award Screen";
	}
	if (gLawnApp->mGameScene == GameScenes::SCENE_CHALLENGE)
	{
		return "Challenge Screen";
	}
	if (gLawnApp->mGameScene == GameScenes::SCENE_CREDIT)
	{
		return "Credits";
	}
	if (gLawnApp->mBoard == nullptr)
	{
		return "Not Playing";
	}

	if (gLawnApp->IsFirstTimeAdventureMode())
	{
		return gLawnApp->GetStageString(gLawnApp->mBoard->mLevel);
	}
	if (gLawnApp->IsAdventureMode())
	{
		return std::format("F{}", gLawnApp->GetStageString(gLawnApp->mBoard->mLevel));
	}

	return gLawnApp->GetChallengeDisplayName(gLawnApp->mGameMode);
}

bool LawnApp::CanDoPinataMode()
{
	if (mPlayerInfo == nullptr)
		return false;

	return mPlayerInfo->mChallengeRecords[static_cast<int>(GameMode::GAMEMODE_TREE_OF_WISDOM) - static_cast<int>(GameMode::GAMEMODE_SURVIVAL_NORMAL_STAGE_1)] >= 1000;
}

bool LawnApp::CanDoDanceMode()
{
	if (mPlayerInfo == nullptr)
		return false;

	return mPlayerInfo->mChallengeRecords[static_cast<int>(GameMode::GAMEMODE_TREE_OF_WISDOM) - static_cast<int>(GameMode::GAMEMODE_SURVIVAL_NORMAL_STAGE_1)] >= 500;
}

bool LawnApp::CanDoDaisyMode()
{
	if (mPlayerInfo == nullptr)
		return false;

	return mPlayerInfo->mChallengeRecords[static_cast<int>(GameMode::GAMEMODE_TREE_OF_WISDOM) - static_cast<int>(GameMode::GAMEMODE_SURVIVAL_NORMAL_STAGE_1)] >= 100;
}

void LawnApp::PlaySample(intptr_t theSoundNum)
{
	if (mMuteSoundsForCutscene)
		return;
	if (IsRelayRoomMatch() && (mGameScene == SCENE_PLAYING ||
		(mGameScene == SCENE_LEVEL_INTRO && mBoard && mBoard->IsCoopHost())))
	{
		if (const auto aCode = RelaySpectatorView::SampleCode(theSoundNum))
		{
			mRelay->RecordBattleAudio(*aCode);
			if (!mRelay->IsSpectateViewActive())
				PlayRelayBattleSample(theSoundNum);
			return;
		}
	}
	SexyAppBase::PlaySample(theSoundNum);
}

#ifdef SEXY_DESKTOP_DISPLAY_MODES
void LawnApp::DisplayModeChanged()
{
	if (auto* aDialog = static_cast<NewOptionsDialog*>(GetDialog(Dialogs::DIALOG_NEWOPTIONS)))
		aDialog->RefreshDisplayModeLabel();
}

bool LawnApp::UpdateWidgetsWhileMinimized() const
{
	return mRelay || mCoopStageWidget;
}
#else
void LawnApp::SwitchScreenMode(bool wantWindowed, bool is3d, bool force)
{
	SexyAppBase::SwitchScreenMode(wantWindowed, is3d, force);

	NewOptionsDialog* aNewOptionsDialog = (NewOptionsDialog*)GetDialog(Dialogs::DIALOG_NEWOPTIONS);
	if (aNewOptionsDialog)
	{
		aNewOptionsDialog->mFullscreenCheckbox->SetChecked(!mIsWindowed);
	}
}
#endif

void LawnApp::DoHighScoreDialog()
{

}

void LawnApp::DoRegister()
{

}

void LawnApp::DoRegisterError()
{

}

bool LawnApp::CanDoRegisterDialog()
{
	return false;
}

void LawnApp::DoNeedRegisterDialog()
{

}

void LawnApp::FinishModelessDialogs()
{
	// Kill dialogs bound to the board; a killed dialog counts as cancelled and deletion is deferred
	KillDialog(Dialogs::DIALOG_CONFIRM_RESTART);
	KillDialog(Dialogs::DIALOG_CONFIRM_BACK_TO_MAIN);
	KillDialog(Dialogs::DIALOG_PAUSED);
	KillDialog(Dialogs::DIALOG_ALMANAC);  // may be mid-WaitForResult with the options dialog parked under it
	KillNewOptionsDialog();
}

bool LawnApp::NeedRegister()
{
	return false;
}

void LawnApp::UpdateRegisterInfo()
{

}
