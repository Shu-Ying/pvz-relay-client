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

#ifndef __LAWNAPP_H__
#define __LAWNAPP_H__

#include "ConstEnums.h"
#include "Lawn/System/ExtensionAudio.h"
#include "Lawn/System/PlantStars.h"
#include "Lawn/System/RelayPerks.h"
#include "Lawn/System/RelayProfileSync.h"
#include "Lawn/System/RelayAvatarCache.h"
#include "Lawn/System/AugmentTest.h"
#include "SexyAppFramework/SexyApp.h"
#include "SexyAppFramework/misc/KeyCodes.h"
#include "PvzpLib/PvzpFoley.h"
#include <array>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

class Board;
class GameSelector;
class ChallengeDefinition;
class SeedChooserScreen;
class AwardScreen;
class CreditScreen;
class PvzpFoley;
class PlantStarSave;
namespace RelayCloudSave { struct RestoreBuild; }
class PoolEffect;
class ZenGarden;
class PottedPlant;
class EffectSystem;
class PvzpParticleSystem;
class Reanimation;
class ReanimatorCache;
class ProfileMgr;
class PlayerInfo;
class Music;
class TitleScreen;
class ChallengeScreen;
class CoopStageWidget;
class StoreScreen;
class AlmanacDialog;
class TypingCheck;
class RelayClient;
namespace RelayUpdate { class Manager; }

namespace Sexy
{
	class Dialog;
	class Graphics;
	class ButtonWidget;
	class SoundInstance;
};

using namespace Sexy;

struct ClientSettings
{
	enum class SharpenMode { Auto, On, Off };
	enum class LightingMode : int
	{
		Off = 0,
		Light = 1,
		Full = 2
	};
	using KeyBinding = std::array<KeyCode, 2>;
	static constexpr int NUM_SEED_SLOT_SHORTCUTS = 10;
	static constexpr int SHORTCUT_SPECTATOR_RETURN = NUM_SEED_SLOT_SHORTCUTS + 2;
	static constexpr int SHORTCUT_SUPER_GLOVE = NUM_SEED_SLOT_SHORTCUTS + 3;
	static constexpr int NUM_SHORTCUTS = SHORTCUT_SUPER_GLOVE + 1;

	std::array<KeyBinding, NUM_SEED_SLOT_SHORTCUTS> mSeedSlotKeys;
	KeyBinding mShovelKeys{static_cast<KeyCode>('Q'), KEYCODE_UNKNOWN};
	KeyBinding mToggleHealthKeys{KEYCODE_F6, KEYCODE_UNKNOWN};
	KeyBinding mSpectatorReturnKeys{KEYCODE_SPACE, KEYCODE_UNKNOWN};
	KeyBinding mSuperGloveKeys{KEYCODE_UNKNOWN, KEYCODE_UNKNOWN};
	bool mShowHealthBars = true;
	bool mAlwaysShowFullHpBars = false;
	bool mEnableWidescreenBush = true;
	bool mShowPlantStatusHints = true;
	bool mShowElementAndTooltip = true;
	bool mAlwaysShowPlantInfoBadge = false;
	bool mSwipeCollectCoins = true;
	bool mReduceHighWaveEffects = false;
	bool mShowCoopPartnerCursor = true;
	bool mShowInGameChat = true;
	bool mChatDanmakuEnabled = true;
	bool mUseQqAvatar = true;
	LightingMode mLightingMode = LightingMode::Light;
	SharpenMode mSharpenMode = SharpenMode::Auto;
	bool mHdTextures = true;

	LightingMode EffectiveLightingMode() const
	{
		if (mLightingMode == LightingMode::Off)
			return LightingMode::Off;
		if (mLightingMode == LightingMode::Full && !mReduceHighWaveEffects)
			return LightingMode::Full;
		return LightingMode::Light;
	}
	bool IsLightingEnabled() const
	{
		return mLightingMode != LightingMode::Off;
	}

	ClientSettings();
	void Load();
	KeyBinding& ShortcutBinding(int theIndex);
	static bool CanBindShortcutKey(KeyCode theKey, bool theAllowSpace = false);
	bool SaveShortcuts();
	bool SaveSharpenMode(SharpenMode theMode);
	bool SaveDisplayOptions();
};

class LevelStats
{
public:
	int								mUnusedLawnMowers;

public:
	LevelStats() { Reset(); }
	inline void						Reset() { mUnusedLawnMowers = 0; }
};

class LawnApp : public SexyApp
{
public:
	Board*							mBoard;
	std::unique_ptr<RelayClient>	mRelay;
	std::string						mRelayLobbyNotice;
	void							ShowRelayDialog();
	void							ShowRelayLobby();
	void							ShowRelayCloudCenter();
	void							ShowCoopStage();
	void							KillCoopStage();
	void							ShowRelayUpdateDialog();
	void                            CheckRelayVersionError(std::string_view error);
	RelayUpdate::Manager&			GetRelayUpdate();
	const RelayUpdate::Manager&		GetRelayUpdate() const;
	bool							HasOptionalUpdate() const;
	void							StartRelayGame(std::unique_ptr<RelayClient> theConnection);
	bool							IsRelayRoomMatch() const;
	bool							IsRelayScoreMode() const;
	bool							UsesRelayCombatRules() const { return IsRelayRoomMatch() || mAugmentTestActive; }
	bool							IsLanAugmentTest() const;
	// Single-player hex test and the LAN "Hex Test" room never spawn or bank loot.
	bool							IsAugmentTestLootBlocked() const;
	bool							HasAugmentTestNoSeedCooldown() const
	{
		return (mAugmentTestActive && mAugmentTest.noSeedCooldown) ||
			(mLanAugmentTestNoSeedCooldown && IsLanAugmentTest());
	}
	void							ShowAugmentTest();
	void							ShowAugmentTestDraft(int theMode, int thePlantQueue = 5, int theHexQueue = 3);
	void							StartAugmentTest(bool theBaseline);
	void							ApplyAugmentTestPerks();
	bool							ApplyLanAugmentTestSetup();
	int								LanAugmentTestFlags() const;
	AugmentTestSetup				mAugmentTest;
	bool							mAugmentTestEnabled = false;
	bool							mAugmentTestButtonHidden = false;
	bool							mAugmentTestActive = false;
	bool							mAugmentTestPaused = false;
	bool							mAugmentTestStep = false;
	bool							mAugmentTestBaseline = false;
	int								mAugmentTestStars = 0;
	bool							mLanAugmentTestNoSeedCooldown = false;
	bool							IsLeavingRelayRoom() const;
	bool							IsRelayReady() const { return mRelayPickedSeeds; }
	void							ConfirmRelayReady();
	void							CancelRelayReady() { mRelayPickedSeeds = false; }
	void							SendRelayReady();
	const RelayPerkState&           GetRelayPerks() const;
	int                             mPlantCombatOwner = 0;
	class PlantOwnerScope
	{
		LawnApp& app;
		int previous;
	public:
		PlantOwnerScope(LawnApp& theApp, int owner) : app(theApp), previous(app.mPlantCombatOwner)
		{
			if (owner > 0)
				app.mPlantCombatOwner = owner;
		}
		~PlantOwnerScope() { app.mPlantCombatOwner = previous; }
		PlantOwnerScope(const PlantOwnerScope&) = delete;
		PlantOwnerScope& operator=(const PlantOwnerScope&) = delete;
	};
	int mCoopOperator = 0;
	class CoopOperatorScope
	{
		LawnApp& mApp;
		int mPrevious;
	public:
		CoopOperatorScope(LawnApp& app, int coopOperator) : mApp(app), mPrevious(app.mCoopOperator)
		{
			mApp.mCoopOperator = coopOperator;
		}
		~CoopOperatorScope() { mApp.mCoopOperator = mPrevious; }
		CoopOperatorScope(const CoopOperatorScope&) = delete;
		CoopOperatorScope& operator=(const CoopOperatorScope&) = delete;
	};
	void                            AddRelayPerk(const RelayPerkDefinition& thePerk, RelayPerkQuality theQuality,
		std::string_view thePollutionId = {}, int thePollutionTier = 0)
	{ mRelayPerks.AddLevel(thePerk, theQuality, false, thePollutionId, thePollutionTier); }
	std::vector<RelayPerkState::HeldPerk> ResolveTransmutation(const RelayPerkDefinition& thePerk, RelayPerkQuality theQuality, std::span<const SeedType> theOwnedSeeds)
	{ return mRelayPerks.ResolveTransmutation(thePerk, theQuality, theOwnedSeeds, this); }
	std::vector<SeedType>&          RelayOwnedSeeds() { return mRelayOwnedSeeds; }
	const std::vector<SeedType>&    RelayOwnedSeeds() const { return mRelayOwnedSeeds; }
	int                             mScoreKillValueBpAccum = 0;
	void                            ApplyRelayRestoreBuild(const RelayCloudSave::RestoreBuild& theBuild);
	bool                            ConsumeRelaySkipStageRewards();
	bool                            ShouldReportCloudLoadout(std::string_view theRunId, int theStageIndex) const;
	void                            MarkCloudLoadoutReported(std::string_view theRunId, int theStageIndex);
	void                            PollCloudSaveStatusFeedback();
	void                            DrawCloudSaveOverlay(Graphics* g, bool theAllowRetryButton, int theMouseX, int theMouseY);
	bool                            TryClickCloudSaveRetry(int theMouseX, int theMouseY);
	int                             GetCoinBalance() const;
	void                            CreditCoins(int theAmount);
	bool                            ApplyCoopCoinBatch(std::string_view theRoom, std::span<const std::pair<uint64_t, int>> credits);
	PlayerInfo*                     CoopPaymentProfile() const { return CoinProfile(); }
	PlayerInfo*                     RealPlayerProfile() const { return CoinProfile(); }
	const PlayerInfo*               LocalMainProfile() const { return mRelaySoloPlayerInfo ? mRelaySoloPlayerInfo : mPlayerInfo; }
	RelayProfileSync&               ProfileSync() { return mRelayProfileSync; }
	const RelayProfileSync&         ProfileSync() const { return mRelayProfileSync; }
	RelayAvatarCache&               AvatarCache() { return mRelayAvatarCache; }
	const RelayAvatarCache&         AvatarCache() const { return mRelayAvatarCache; }
	bool                            ShouldSendQqAvatarForOnline() const;
	void                            OnUseQqAvatarSettingChanged();
	void                            RecordSelfQqAvatar(std::string_view theToken, std::uint32_t theRev);
	const std::string&              SelfQqAvatarToken() const { return mSelfQqAvatarToken; }
	std::uint32_t                   SelfQqAvatarRev() const { return mSelfQqAvatarRev; }
	void                            EvictSelfQqAvatarCache();
	void                            RecordSunflowerSun();
	std::optional<int64_t>          GetSunflowerSun();
	PlantStarSave*                  GetPlantStarSave();
	void                            RecordPlantStat(SeedType thePlant, PlantStarStat theStat, int64_t theAmount);
	int64_t                         GetPlantStat(SeedType thePlant, PlantStarStat theStat);
	std::optional<int64_t>          GetPlantStatOptional(SeedType thePlant, PlantStarStat theStat);
	void                            SavePlantStars();
	void                            ToggleMaxUnlockedPlantStars();
	bool                            TrySpendRelayCoins(int theAmount);
	void							LeaveRelayRoom();
	void							RequestReturnToRelayWaitingRoomFromFinish();

	// Client observation only. No server timing data is inferred from the score.
	struct ResultClock
	{
		uint64_t match = 0, start = 0, last = 0, stageMs = 0, combatMs = 0, elapsedMs = 0;
		bool running = false, acknowledged = false;
	} mResultClock;

private:
	friend class RelayClient;
	uint64_t						mRelayMatchId = 0;
	uint64_t						mRelayCoopOpeningWaitUntil = 0;
	uint64_t						mRelayDismissedFinishMatchId = 0;
	bool							mRelayDismissedFinishActive = false;
	bool							mRelayPendingReturnToLobby = false;
	char							mRelayMatchPhase = 'W';
	bool							mRelayVictoryFoleyPlayed = false;
	bool							mRelayRoomWasConnected = false;
	bool							mRelayLeavingRoom = false;
	bool							mRelayCancelStart = false;
	bool							mRelayPickedSeeds = false;
	bool							mRelayKeepPauseOnOptionsClose = false;
	RelayPerkState                  mRelayPerks;
	std::vector<std::string>        mSoloActiveWarehouseHexIds;
	std::vector<SeedType>           mRelayOwnedSeeds;
	bool							mRelaySkipStageRewards = false;
	std::string						mCloudLoadoutReportedRunId;
	int								mCloudLoadoutReportedStage = -1;
	std::string						mCloudSaveToastText;
	uint64_t						mCloudSaveToastUntil = 0;
	bool							mCloudSaveRetryPending = false;
	uint64_t						mCloudSaveRetryPendingUntil = 0;
	bool							mRelayMowersGranted = false;
	int								mSpectatorAudioSeat = 0;
	uint64_t                        mCoopFinishAudioMatch = 0;
	struct BattleVoice
	{
		Sexy::SoundInstance* sample = nullptr;
		ExtensionAudio::Slot slot = ExtensionAudio::Slot::Count;
	};
	std::vector<BattleVoice> mRelayBattleSamples;
	std::array<BattleVoice, 32> mSpectatorBattleSamples{};
	ExtensionAudio::Cooldowns mLocalAudioUntil{}, mRemoteAudioUntil{};
	size_t mNextSpectatorBattleSample = 0;
	std::unique_ptr<PlayerInfo>	mRelayPlayerInfo;
	PlayerInfo*						mRelaySoloPlayerInfo = nullptr;
	std::unique_ptr<RelayUpdate::Manager> mRelayUpdate;
	RelayProfileSync                mRelayProfileSync;
	std::uint64_t                   mMenuProfileSyncDirVersion = 0;
	RelayAvatarCache                mRelayAvatarCache;
	std::string                     mSelfQqAvatarToken;
	std::uint32_t                   mSelfQqAvatarRev = 0;
	PlayerInfo*                     CoinProfile() const;
	static int                      GetProfileSeedsAvailable(const PlayerInfo& theProfile);
	bool                            ProfileHasSeedType(const PlayerInfo& theProfile, SeedType theSeedType);

	void							UpdateRelayRoom();
	void							LoadRelayRoomMatch();
	void							EndRelayRoomMatch(bool theRoomClosed, bool theKeepFinishDeadline = false);
	void							RestoreRelayPlayerInfo();

public:
	std::unique_ptr<TitleScreen>	mTitleScreen;
	std::unique_ptr<GameSelector>	mGameSelector;
	std::unique_ptr<SeedChooserScreen>	mSeedChooserScreen;
	std::unique_ptr<AwardScreen>	mAwardScreen;
	std::unique_ptr<CreditScreen>	mCreditScreen;
	std::unique_ptr<ChallengeScreen>	mChallengeScreen;
	std::unique_ptr<CoopStageWidget>	mCoopStageWidget;
	std::unique_ptr<PvzpFoley>		mSoundSystem;
	std::string						mReferId;
	std::string						mRegisterLink;
	std::string						mMod;
	bool							mRegisterResourcesLoaded;
	bool							mCheatKeys;
	GameMode						mGameMode;
	GameScenes						mGameScene;
	bool							mLoadingZombiesThreadCompleted;
	bool							mFirstTimeGameSelector;
	int								mGamesPlayed;
	int								mMaxExecutions;
	int								mMaxPlays;
	int								mMaxTime;
	bool							mEasyPlantingCheat;
	std::unique_ptr<PoolEffect>		mPoolEffect;
	std::unique_ptr<ZenGarden>		mZenGarden;
	std::unique_ptr<EffectSystem>	mEffectSystem;
	std::unique_ptr<ReanimatorCache>	mReanimatorCache;
	std::unique_ptr<ProfileMgr>		mProfileMgr;
	PlayerInfo*						mPlayerInfo;
	std::unique_ptr<LevelStats>		mLastLevelStats;
	std::atomic<bool>					mCloseRequest;
	uint32_t						mAppCounter;
	std::unique_ptr<Music>			mMusic;
	ReanimationID					mCrazyDaveReanimID;
	CrazyDaveState					mCrazyDaveState;
	int								mCrazyDaveBlinkCounter;
	ReanimationID					mCrazyDaveBlinkReanimID;
	int								mCrazyDaveMessageIndex;
	std::string						mCrazyDaveMessageText;
	int								mAppRandSeed;
	intptr_t						mSessionID;
	int								mPlayTimeActiveSession;
	int								mPlayTimeInactiveSession;
	BoardResult						mBoardResult;
	bool							mSawYeti;
	std::unique_ptr<TypingCheck>	mKonamiCheck;
	std::unique_ptr<TypingCheck>	mMustacheCheck;
	std::unique_ptr<TypingCheck>	mMoustacheCheck;
	std::unique_ptr<TypingCheck>	mSuperMowerCheck;
	std::unique_ptr<TypingCheck>	mSuperMowerCheck2;
	std::unique_ptr<TypingCheck>	mFutureCheck;
	std::unique_ptr<TypingCheck>	mPinataCheck;
	std::unique_ptr<TypingCheck>	mDanceCheck;
	std::unique_ptr<TypingCheck>	mDaisyCheck;
	std::unique_ptr<TypingCheck>	mSukhbirCheck;
	bool							mMustacheMode;
	ClientSettings					mClientSettings;
	bool							IsClientShortcutKey(KeyCode theKey) const;
	std::string						GetClientShortcutLabel(const ClientSettings::KeyBinding& theBinding) const;
	bool							mSuperMowerMode;
	bool							mFutureMode;
	bool							mPinataMode;
	bool							mDanceMode;
	bool							mDaisyMode;
	bool							mSukhbirMode;
	TrialType						mTrialType;
	bool							mDebugTrialLocked;
	bool							mMuteSoundsForCutscene;

public:
	LawnApp();
	~LawnApp() override;
	bool UsesPanoramicViewport() override;

	bool							KillNewOptionsDialog();
	void							HideRelayOptions();
	void							GotFocus() override;
	void							LostFocus() override;
	void							ApplicationBackgrounded() override;
	void							ApplicationForegrounded() override;
	void							InitHook() override;
	void							WriteToRegistry() override;
	void							ReadFromRegistry() override;
	void							LoadingThreadProc() override;
	virtual void					LoadingCompleted();
	void							LoadingThreadCompleted() override;
	void							URLOpenFailed(const std::string& theURL) override;
	void							URLOpenSucceeded(const std::string& theURL) override;
	bool							OpenURL(const std::string& theURL, bool shutdownOnOpen) override;
	bool							DebugKeyDown(int theKey) override;
	void							HandleCmdLineParam(std::string_view theParamName, std::string_view theParamValue) override;
	void							ConfirmQuit();
	void							ConfirmCheckForUpdates() { ; }
	void							CheckForUpdates() { ; }
	void							DoUserDialog();
	void							FinishUserDialog(bool isYes);
	void							DoCreateUserDialog();
	void							DoCheatDialog();
	void							FinishCheatDialog(bool isYes);
	void							FinishCreateUserDialog(bool isYes);
	std::string						GetFormattedString(std::string_view theComponentId, std::string_view theDefault, ...);
	void							DoConfirmDeleteUserDialog(const std::string& theName);
	void							FinishConfirmDeleteUserDialog(bool isYes);
	void							DoRenameUserDialog(const std::string& theName);
	void							FinishRenameUserDialog(bool isYes);
	void							FinishNameError(int theId);
	void							FinishRestartConfirmDialog();
	void							DoConfirmSellDialog(const std::string& theMessage);
	void							FinishTimesUpDialog();
	void							KillBoard();
	void							MakeNewBoard();
	void							StartPlaying();
	bool							TryLoadGame();
	void							NewGame();
	void							PreNewGame(GameMode theGameMode, bool theLookForSavedGame);
	void							ShowGameSelector();
	void							KillGameSelector();
	void							ShowAwardScreen(AwardType theAwardType, bool theShowAchievements);
	void							KillAwardScreen();
	void							ShowSeedChooserScreen();
	void							KillSeedChooserScreen();
	void							DoHighScoreDialog();
	void							DoBackToMain();
	void							DoConfirmBackToMain();
	void							DoNewOptions(bool theFromGameSelector);
	void							ShowZombatarTOS();
	void							DoRegister();
	void							DoRegisterError();
	bool							CanDoRegisterDialog();
	bool					WriteCurrentUserConfig();
	void							DoNeedRegisterDialog();
	void							DoContinueDialog();
	void							DoPauseDialog();
	void							FinishModelessDialogs();
	Dialog*							DoDialog(int theDialogId, bool isModal, const std::string& theDialogHeader, const std::string& theDialogLines, const std::string& theDialogFooter, int theButtonMode) override;
	virtual Dialog*					DoDialogDelay(int theDialogId, bool isModal, const std::string& theDialogHeader, const std::string& theDialogLines, const std::string& theDialogFooter, int theButtonMode);
	void							Shutdown() override;
	void							ShutdownHook() override;
	void							Init() override;
	void							Start() override;
	Dialog*							NewDialog(int theDialogId, bool isModal, const std::string& theDialogHeader, const std::string& theDialogLines, const std::string& theDialogFooter, int theButtonMode) override;
	bool							KillDialog(int theDialogId) override;
	int								GetVisibleDialogCount() const;
	bool							HasVisibleDialog() const { return GetVisibleDialogCount() > 0; }
	void							ModalOpen() override;
	void							ModalClose() override;
	void							PreDisplayHook() override;
	bool							ChangeDirHook(const char* theIntendedPath) override;
	virtual bool					NeedRegister();
	virtual void					UpdateRegisterInfo();
	void							ButtonPress(int theId) override;
	void							ButtonDepress(int theId) override;
	void							ButtonDownTick(int theId) override;
	void							ButtonMouseEnter(int theId) override;
	void							ButtonMouseLeave(int theId) override;
	void							ButtonMouseMove(int theId, int theX, int theY) override;
	void							UpdateFrames() override;
	bool							UpdateAppStep(bool* updated) override;
	bool							UpdateApp() override;
	bool					IsAdventureMode();
	bool					IsSoloAdventure() { return IsAdventureMode() && !UsesRelayCombatRules(); }
	bool					IsSurvivalMode();
	bool							IsContinuousChallenge();
	bool					IsArtChallenge();
	bool							NeedPauseGame();
	virtual void					ShowResourceError(bool doExit = false);
	void							ToggleSlowMo();
	void							ToggleFastMo();
	void							PlayFoley(FoleyType theFoleyType);
	void							PlayFoleyPitch(FoleyType theFoleyType, float thePitch);
	void							PlaySample(intptr_t theSoundNum) override;
	void							SyncSpectatorAudio(int theSeat, bool thePlaying);
	void PlayExtensionAudio(ExtensionAudio::Slot slot);
	void PlayReceivedAudio(uint32_t sequence, uint8_t code);
	void PlayBattleVoice(intptr_t sample, bool remote, uint8_t code = 0);
	void PlayRelayBattleSample(intptr_t sample) { PlayBattleVoice(sample, false); }
	void PlaySpectatorBattleSample(intptr_t sample) { PlayBattleVoice(sample, true); }
	void							StopSpectatorBattleSamples();
	bool							RouteRelayBattleFoley(FoleyType theType);
	void							FastLoad(GameMode theGameMode);
	static std::string				GetStageString(int theLevel);
	void					KillChallengeScreen();
	void							ShowChallengeScreen(ChallengePage thePage);
	const ChallengeDefinition&			GetCurrentChallengeDef();
	void							CheckForGameEnd();
	void							CloseRequestAsync() override;
	bool					IsChallengeWithoutSeedBank();
	AlmanacDialog*					DoAlmanacDialog(SeedType theSeedType = SeedType::SEED_NONE, ZombieType theZombieType = ZombieType::ZOMBIE_INVALID);
	bool							KillAlmanacDialog();
	int								GetSeedsAvailable();
	bool                            CanAddReanimations(unsigned int count) const;
	Reanimation*					AddReanimation(float theX, float theY, int theRenderOrder, ReanimationType theReanimationType);
	PvzpParticleSystem*				AddPvzpParticle(float theX, float theY, int theRenderOrder, ParticleEffect theEffect);
	ParticleSystemID		ParticleGetID(PvzpParticleSystem* theParticle);
	PvzpParticleSystem*	ParticleGet(ParticleSystemID theParticleID);
	PvzpParticleSystem*	ParticleTryToGet(ParticleSystemID theParticleID);
	ReanimationID		ReanimationGetID(Reanimation* theReanimation);
	Reanimation*			ReanimationGet(ReanimationID theReanimationID);
	Reanimation*			ReanimationTryToGet(ReanimationID theReanimationID);
	void							RemoveReanimation(ReanimationID theReanimationID);
	void							RemoveParticle(ParticleSystemID theParticleID);
	StoreScreen*					ShowStoreScreen();
	void							KillStoreScreen();
	bool							HasSeedType(SeedType theSeedType);
	void					EndLevel();
	inline bool						IsIceDemo() { return false; }
	bool					IsShovelLevel();
	bool					IsWallnutBowlingLevel();
	bool					IsMiniBossLevel();
	bool					IsSlotMachineLevel();
	bool					IsLittleTroubleLevel();
	bool					IsStormyNightLevel();
	bool					IsFinalBossLevel();
	bool					IsBungeeBlitzLevel();
	static SeedType		GetAwardSeedForLevel(int theLevel);
	std::string						GetCrazyDaveText(int theMessageIndex);
	bool					CanShowAlmanac();
	bool					IsNight();
	bool					CanShowStore();
	bool					HasUnlockedVanillaStore() const;
	bool					IsSoloHexWarehouseEligibleForCurrentLevel() const;
	bool					HasSoloActiveWarehouseHexes() const;
	bool					HasActiveCombatPerks() const;
	const std::vector<std::string>& SoloActiveWarehouseHexIds() const { return mSoloActiveWarehouseHexIds; }
	void					SyncSoloWarehousePreviewPerks();
	void					ApplySoloWarehouseHexIds(const std::vector<std::string>& theIds);
	bool					HasBeatenChallenge(GameMode theGameMode);
	PottedPlant*					GetPottedPlantByIndex(int thePottedPlantIndex);
	static bool			IsSurvivalNormal(GameMode theGameMode);
	static bool			IsSurvivalHard(GameMode theGameMode);
	static bool			IsSurvivalEndless(GameMode theGameMode);
	bool					HasFinishedAdventure();
	bool					IsFirstTimeAdventureMode();
	bool					CanSpawnYetis();
	void							CrazyDaveEnter();
	void							UpdateCrazyDave();
	void							CrazyDaveTalkIndex(int theMessageIndex);
	void							CrazyDaveTalkMessage(const std::string& theMessage);
	void							CrazyDaveLeave();
	void							DrawCrazyDave(Graphics* g);
	void							CrazyDaveDie();
	void							CrazyDaveStopTalking();
	void							PreloadForUser();
	int								GetNumPreloadingTasks();
	int								LawnMessageBox(int theDialogId, const char* theHeaderName, const char* theLinesName, const char* theButton1Name, const char* theButton2Name, int theButtonMode);
	void							ShowCreditScreen();
	void							KillCreditScreen();
	static std::string				Pluralize(int theCount, const char* theSingular, const char* thePlural);
	int								GetNumTrophies(ChallengePage thePage);
	int								GetNumCustomMinigameTrophies();
	static bool						IsCustomMinigame(GameMode theGameMode);
	bool							IsCustomMinigame() const { return IsCustomMinigame(mGameMode); }
	std::string						GetChallengeDisplayName(GameMode theGameMode);
	bool					EarnedGoldTrophy();
	static uint8_t					ComputeSunflowerTrophyTier(const PlayerInfo* theProfile);
	uint8_t							LocalSunflowerTrophyTier() const;
	inline bool						IsRegistered() { return false; }
	inline bool						IsExpired() { return false; }
	inline bool						IsDRMConnected() { return false; }
	bool					IsScaryPotterLevel();
	static bool			IsEndlessScaryPotter(GameMode theGameMode);
	bool					IsSquirrelLevel();
	bool					IsIZombieLevel();
	bool					CanShowZenGarden();
	static std::string				GetMoneyString(int theAmount);
	bool							AdvanceCrazyDaveText();
	bool					IsWhackAZombieLevel();
	void							UpdatePlayTimeStats();
	void							BetaAddFile(std::list<std::string>& theUploadFileList, std::string theFileName, std::string theShortName);
	bool							CanPauseNow();
	bool					IsPuzzleMode();
	bool					IsChallengeMode();
	static bool			IsEndlessIZombie(GameMode theGameMode);
	void							CrazyDaveDoneHanding();
	inline std::string				GetCurrentLevelName() { return "Unknown"; }
	int					TrophiesNeedForGoldSunflower();
	int					GetCurrentChallengeIndex();
	void							LoadGroup(const char* theGroupName, int theGroupAveMsToLoad);
	void							CrazyDaveStopSound();
	bool					IsTrialStageLocked();
	void					FinishZenGardenToturial();
	bool							UpdatePlayerProfileForFinishingLevel();
	bool							SaveFileExists();
	bool					CanDoPinataMode();
	bool					CanDoDanceMode();
	bool					CanDoDaisyMode();
#ifdef SEXY_DESKTOP_DISPLAY_MODES
	void							DisplayModeChanged() override;
	bool							UpdateWidgetsWhileMinimized() const override;
#else
	void							SwitchScreenMode(bool wantWindowed, bool is3d, bool force = false) override;
#endif
	static void			CenterDialog(Dialog* theDialog, int theWidth, int theHeight);
};

std::string							LawnGetCurrentLevelName();
bool								LawnGetCloseRequest();
bool								LawnHasUsedCheatKeys();
void								BetaSubmitFunc();

extern bool gIsPartnerBuild;
extern bool gFastMo;
extern bool gSlowMo;
extern LawnApp* gLawnApp;
extern int gSlowMoCounter;


#endif	// __LAWNAPP_H__
