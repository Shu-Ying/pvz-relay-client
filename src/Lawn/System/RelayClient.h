#ifndef PVZ_RELAY_CLIENT_H
#define PVZ_RELAY_CLIENT_H

#include "../ZombieSpawn.h"
#include "RelayPerks.h"
#include "ScoreModeRules.h"
#include "EnemyHex.h"
#include "RelayCoop.h"
#include "RelayCloudSaveJson.h"
#include "CoopFramePipeline.h"
#include "misc/KeyCodes.h"
#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

class Board;
class LawnApp;
enum class PlantStarStat;
struct IceShroomCast;
class Zombie;
namespace BattleHud { struct ElementReadout; }
namespace WeatherOverlaySystem { enum class Kind : uint8_t; struct HudPhaseInfo; }
namespace RelaySpectatorView { struct Snapshot; }

class RelayClient
{
public:
	enum class Status { Connecting, Rejected, WaitingForPlayer, Playing, Paused, Victory, Defeat };
	enum class SpectatorStatus { Local, Waiting, Watching, Reconnecting, Unavailable, Left, Disabled, VersionMismatch };
	enum class AugmentStatus { Choosing, Selected, Skipped, Empty };
	enum class FinishKind { None, StageClear, DefeatPending, Victory, Defeat };
	enum class StageMap { Day = 0, Night = 1, Pool = 2, Fog = 3, Roof = 4 };
	struct StageInfo
	{
		int index = 1, total = 1;
		StageMap map = StageMap::Day;
		uint8_t mapTheme = 0;
		uint8_t weather = 0;
		int rows = 5;
		bool lightning = false;
		int participants = 1;
		float progress = 0.0f;
		int waveCount = 0;
		int yetiWave = 0, yetiSeat = 0;
		uint32_t lightningSeq = 0;
		int lightningMinIntervalMs = 8000;
		int lightningMaxIntervalMs = 12000;
		int lightningFlashMs = 1500;
		int lightningLocalFlashMs = 500;
		int snowTicks = 0;
		int snowColumns = 0;
		int snowUpstream = -1, snowDownstream = -1; // -1 for legacy rooms, 0 for a cancelled/absent edge.
		int plantPicks = 4;
		int augmentRounds = 1;
		std::optional<std::string> activeMutatorId;
		std::vector<std::vector<ZombieSpawn>> waves;
		struct BossInfo
		{
			bool active = false;
			uint32_t maxHp = 0;
			uint32_t hp = 0;
			int phase = 1;
			int action = 0;
			uint64_t actionSeq = 0;
			int actionRow = 0;
			int actionCol = 0;
			bool actionIsFire = false;
			uint64_t actionRemainingMs = 0;
			std::string hijackMutator;
			uint64_t hijackRemainingMs = 0;
			uint64_t bgWaveSeq = 0;
			uint64_t bgSurgeSeq = 0;
			uint64_t phase1Waves = 0, phase2Waves = 0, phase2Surges = 0;
		};
		BossInfo boss;
	};
	struct Teammate
	{
		int seat;
		bool online;
	};
	enum class GameMode : uint8_t
	{
		Race = 0,
		Score = 1,
	};
	enum class AugmentSource : uint8_t
	{
		StageClear = 0,
		LevelUp = 1,
		Yeti = 2,
		Lightning = 3,
		Sunflower = 4,
	};
	struct HexSlotState
	{
		int frameState = 0; // 0=CleanNormal, 1=PollutedNormal, 2=AmplifiedLocked, 3=PactLocked
		int effectiveTier = 1;
		int promotionSteps = 0;
		int rerollTier = 0;
		std::string pollutionId;
		int nextRerollGuarantee = 0; // 0 none, 1 amplify, 2 pact
		bool operator==(const HexSlotState&) const = default;
	};
	struct AugmentRerollFx
	{
		uint64_t seq = 0;
		int round = 0;
		int slot = -1;
		bool justPurified = false;
		bool justPromoted = false;
	};
	struct RoomSettings
	{
		int capacity = 2, difficulty = 1, port = 27015;
		bool allowSpectate = true;
		GameMode gameMode = GameMode::Race;
		std::string name, password;
	};
	struct RoomListing
	{
		std::string id, address, name, host;
		int port = 0, capacity = 0, occupied = 0, difficulty = 1;
		bool locked = false;
		bool crossNetwork = false;
		bool started = false;
		bool resumed = false;
		bool allowSpectate = true;
		GameMode gameMode = GameMode::Race;
	};
	struct SeatModifiers
	{
		double budgetMult = 1.0, eliteWeightMult = 1.0;
		int bonusSun = 0;
		double seedCooldownReduction = 0.0;
	};
	struct CoopPartner
	{
		uint64_t id = 0;
		bool online = false, takeover = false;
		uint8_t sunflowerTrophy = 0;
		int avatar = 0;
		std::string name;
		std::string avatarToken;
		uint32_t avatarRev = 0;
	};
	struct RoomMember
	{
		int seat = 0;
		uint64_t id = 0;
		bool online = false, ready = false;
		uint8_t sunflowerTrophy = 0;
		int avatar = 0;
		std::string name;
		std::string avatarToken;
		uint32_t avatarRev = 0;
		std::optional<SeatModifiers> seatModifiers;
		bool coopCapable = false;
		std::optional<CoopPartner> coopPartner;
		int loadoutSlots = 0;
		bool loadoutReady = false;
		RelayPerkState heldAugments;
		PersonalCorruption personalCorruption{};
		int openingSunPenalty = 0;
		int supplyShortagePenalty = 0;
		std::vector<PersonalCorruptionEntry> personalCorruptionEntries;
		int plantDraftRound = 0, plantDraftTotal = 0;
		std::vector<SeedType> plantDraftCandidates;
		std::string loadoutPreview;
		std::vector<SeedType> loadoutPool;
		std::vector<std::pair<SeedType, SeedType>> loadoutCards;
	};
	struct AugmentDraft
	{
		uint64_t member = 0, revision = 0, refreshes = 0;
		int round = 1;
		RelayPerkQuality quality = RelayPerkQuality::None;
		AugmentSource source = AugmentSource::StageClear;
		bool picked = false;
		AugmentStatus status = AugmentStatus::Choosing;
		std::string selected;
		std::vector<std::string> candidates;
		std::vector<std::pair<RelayPerkQuality, std::string>> rewards;
		std::array<HexSlotState, 3> slots{};
	};
	struct ResultRow
	{
		int seat = 0;
		std::string name;
		uint64_t damage = 0, sun = 0, cards = 0;
	};
	struct DefeatScene
	{
		int seat = 0;
		ZombieType kind = ZOMBIE_INVALID;
		int row = 0;
	};
	struct EnemyHexVote
	{
		int tier = 0;
		bool ready = false;
		std::array<int, 2> candidates{-1, -1};
		std::map<uint64_t, int> votes;
		bool playerVotes = false;
		uint64_t endsAt = 0;
		int selected = -1;
	};
	struct KickVote
	{
		bool active = false;
		uint64_t seq = 0;
		int targetSeat = 0;
		uint64_t targetId = 0;
		uint64_t endsAt = 0;
		int yesCount = 0;
		int noCount = 0;
		int needed = 0;
		int total = 0;
		int myVote = -2; // -2=read-only, -1=undecided, 0=no, 1=yes
		std::map<int, bool> ballots;
		bool CanVote() const { return active && myVote >= -1; }
	};
	struct SnowStack
	{
		uint32_t event = 0;
		int source = 0, column = 0;
		std::string payload;
	};
	struct RoomInfo
	{
		char phase = 'W', result = 'R';
		uint64_t match = 0;
		unsigned usedMowerRows = 0;
		std::optional<unsigned> cardGiftSeats;
		std::optional<unsigned> cardHexSeats;
		int capacity = 0, difficulty = 1, port = 27015;
		int self = 0, host = 0, swapFrom = 0, swapTo = 0;
		int observerSeat = 0;
		bool observerSeatsAvailable = false;
		std::array<RoomMember, 2> observers;
		int level = 1, experience = 0;
		bool hasProgress = false;
		bool hasStage = false;
		std::optional<int> openingSun;
		std::optional<RelayCoop::OpeningSun> coopOpeningSun;
		RelayCoop::Role coopRole = RelayCoop::Role::Solo;
		uint64_t coopOutgoing = 0, coopIncoming = 0;
		bool coopSupported = false;
		double seedCooldownReduction = 0.0;
		StageInfo stage;
		std::vector<SnowStack> snowStacks;
		std::vector<std::pair<uint32_t, int>> snowSent;
		bool locked = false;
		bool crossNetwork = false;
		bool allowSpectate = true;
		GameMode gameMode = GameMode::Race;
		int stageSunBalance = 0;
		bool hasStageSun = false;
		std::array<unsigned, 3> plantRerollTiers{};
		int freeRerollCharges = 0;
		bool hasTransitionLedger = false;
		ScoreModeRules::TransitionLedger transitionLedger{};
		bool prepSelfReady = false;
		int prepReadyCount = 0;
		int prepTotalCount = 0;
		uint8_t prepReadyMask = 0;
		uint64_t endlessSeed = 0;
		uint64_t endlessRemainingMs = 0;
		struct RushCapsule
		{
			int multBp = 100;
			uint64_t remainingMs = 0;
		};
		int64_t rushTotalMultBp = 100;
		std::vector<RushCapsule> rushCapsules;
		int64_t teamPublicScore = 0;
		int64_t normalizedRankScore = 0;
		int64_t rawTeamTotalScore = 0;
		std::array<int64_t, 4> seatScores{};
		int nextStageMap = -1;
		std::string nextStageMutatorId;
		std::string name, id, password, serverAddress;
		std::vector<RoomMember> members;
		std::vector<AugmentDraft> augments;
		EnemyHexVote enemyHexVote;
		std::vector<EnemyHex> activeEnemyHexes;
		FinishKind finish = FinishKind::None;
		DefeatScene defeatScene;
		std::vector<ResultRow> resultRows;
		RelayCloudSave::RoomState cloudRoomState;
		int cloudSaveSlot = 0;
		std::string cloudSaveCode;
		bool cloudRetryAvailable = false;
		std::string cloudRunId;
		int cloudRunStageIndex = -1;
		RelayCloudSave::StatusInfo cloudSaveStatus;
		std::optional<RelayCloudSave::RestoreBuild> pendingRestoreBuild;

		PersonalCorruption SelfPersonalCorruption() const
		{
			for (const auto& m : members)
				if (m.seat == self)
					return m.personalCorruption;
			return {};
		}
		int SelfOpeningSunPenalty() const
		{
			for (const auto& m : members)
				if (m.seat == self)
					return m.openingSunPenalty;
			return 0;
		}
		int SelfSupplyShortagePenalty() const
		{
			for (const auto& m : members)
				if (m.seat == self)
					return m.supplyShortagePenalty;
			return 0;
		}
	};
	static constexpr int SunGiftCost = 100;
	static constexpr int PlantGiftFee = 50;
	static constexpr int SunGiftAmount = 80;
	static constexpr int ColonySunAmount = 15;
	static constexpr std::array GiftShortcutKeys{Sexy::KEYCODE_F8, Sexy::KEYCODE_F9, Sexy::KEYCODE_F10};

	static std::unique_ptr<RelayClient> Create(std::string_view theEndpoint, bool theTestKeys);
	static void StartHostService();
	static void StopHostService();
	static bool RoomServiceAvailable();
	static bool CreateLan(const RoomSettings& theSettings,
		std::string& theRoomId, std::string& theError);
	static std::unique_ptr<RelayClient> CreateOnline(const RoomSettings& theSettings, std::string_view theIdentity,
		int theAvatar, std::string_view theName, const RelayCloudSave::CreateOptions& theCloud = {});
	static std::unique_ptr<RelayClient> ConnectRoom(std::string_view theAddress, int thePort,
		std::string_view theRoomId, std::string_view theIdentity, int theAvatar, std::string_view theName,
		std::string_view thePassword, bool theHost = false, bool theCrossNetwork = false, bool theWatch = false);
	static std::string LocalIdentity();
	static std::vector<RoomListing> DiscoverRooms(bool& thePublicUnavailable, std::string* thePublicError = nullptr,
		bool theIncludeOnline = true, bool* theQueryCompleted = nullptr, bool manualRefresh = false);
	~RelayClient();

	Status PollJoin();
	Status GetStatus() const;
	void Update(Board& theBoard);
	void PollRoom(Board* theBoard);
	void SuspendRoom();
	void ResumeRoom();
	bool IsRoom() const;
	bool IsRoomConnected() const;
	bool IsRoomClosed() const;
	uint64_t CoinDrainDeadline() const;
	const RoomInfo& GetRoom() const;
	const KickVote& GetKickVote() const;
	void UpdateCoop(RelayCoop::Phase phase, Board* theBoard, LawnApp& theApp);
	std::optional<RelayCoop::Phase> CoopPhase() const;
	bool CoopOpeningStreamReady() const;
	RelayCoop::PauseState CoopPause() const;
	bool RequestCoopPause(bool paused);
	bool SendCoopInput(std::string_view payload, bool* limited = nullptr);
	static std::string CoopClickKey(std::string_view payload);
	const std::optional<RelayCoop::DualHudState>& CoopHud() const;
	void SetCoopCursor(RelayCoop::CursorState cursor);
	const std::optional<RelayCoop::CursorState>& CoopPeerCursor() const;
	struct CoopInputReceipt
	{
		RelayCoop::InputAction action;
		RelayCoop::Result result;
		uint64_t sequence, stateVersion;
	};
	std::optional<CoopInputReceipt> TakeCoopInputReceipt();
	void RecordCoopPartnerPlantStat(SeedType seed, PlantStarStat stat, int64_t amount);
	bool RecordCoopPartnerCoins(int amount);
	bool SendCoopFrame(std::string_view frame);
	std::string TakeCoopFrame();
	struct CoopStream
	{
		std::shared_ptr<const RelaySpectatorView::CoopFrame> prev, curr;
		double delayMs = 0;
		bool v2 = false, freshBattle = false;
		uint32_t frameSeq = 0;
		std::span<const RelayCoopFrame::HotspotEntry> hotspots;
		std::optional<WaterwayTracks::Visuals> tracks;
		std::optional<BackgroundType> background;
	};
	CoopStream ActiveCoopStream(uint64_t nowMs, bool render = false) const;
	CoopPerfSnapshot CoopPerfStats() const;
	void RecordCoopDrawTimeUs(uint64_t drawUs);
	void RecordCoopHotspotAttempt(bool hit);
	uint64_t CoopNextCmdSequence() const;
	uint64_t GetFinishRemainingMs() const;
	struct ServerStatus
	{
		int online = -1, rooms = 0, step = 0;
		std::string target;
		uint64_t deadline = 0, noticeUntil = 0;
		bool Read(const std::string& line, uint64_t now);
		std::string Notice(LawnApp& app, uint64_t now) const;
	};
	struct TeamPactRecord
	{
		uint64_t chatSeq = 0;
		PersonalCorruptionEntry entry;
	};
	std::span<const TeamPactRecord> TeamPactRecords() const;
	const ServerStatus& GetServerStatus() const;
	std::string TakeRoomError();
	void SendRoomCommand(std::string_view theCommand);
	bool SendAugmentReroll(int theRound, uint64_t theRevision, int theSlotIdx,
		std::string_view theCandT1, std::string_view theCandT2, std::string_view theCandT3);
	bool SendPlantReroll(int theRound, int theSlotIdx);
	std::optional<AugmentRerollFx> TakeAugmentRerollFx();
	int CastEnemyHexVote(int card);
	bool CastKickVote(uint64_t voteSeq, bool approve);
	bool QueueLanAugmentTestFlags(int theFlags);
	void ChangeRoomAvatar(int theAvatar);
	void ChangeRoomSettings(const RoomSettings& theSettings);
	void ResetRoomMatch(bool theKeepFinishDeadline = false);
	void NotifyBoardRebuilt();
	void CapturePuppeteerProgress(Board& board, Zombie& boss);
	bool SendLoadoutReady(std::string_view theRunId, std::size_t theStageIndex,
		std::span<const std::int32_t> theSeeds, bool theTransmutationUsed,
		std::uint8_t theBaseSlots, std::int32_t theBonusSlotIndex);
	bool SendCloudSaveRetry();
	std::optional<RelayCloudSave::RestoreBuild> TakePendingRestoreBuild();
	void ClearConsumedRestoreBuild();
	std::optional<RelayCloudSave::StatusInfo> PollCloudSaveToast();
	bool BlocksBattle() const;
	static constexpr int MaxLevel = 6;
	static int ExperienceRequiredForLevel(int theDifficulty, int theLevel);
	static int RowToMowerSlot(int theRow, bool theIsSixRow);
	bool HasUpstreamSeat() const;
	bool HasDownstreamSeat() const;
	bool ReportBreach(Board& theBoard, Zombie& theZombie, bool theUpstream = false, bool theBounce = false);
	void ReportElementKill(ZombieID theZombie, ZombieType theKind, SeedType theSource, int theOwnerPlayerId,
		bool theAwardExperience, bool theAwardStar, int theArmorExperience);
	void InheritPoisonCredit(ZombieID theChild, ZombieID theParent, SeedType theSource, int theOwnerPlayerId);
	void SetReactionPyroOrigin(ZombieID theTarget, ZombieID theOrigin, SeedType theSource, int theOwner);
	void ReportPyroKill(Board& theBoard, const Zombie& theZombie, ZombieID theId, SeedType theSource, int theOwner, bool theDefeated);
	struct RushAck
	{
		uint64_t seq = 0;
		int bonusSun = 0;
		int multBp = 100;
		uint64_t durationMs = 0;
		std::vector<ZombieSpawn> tempSpawns;
	};
	bool IsScoreMode() const { return GetRoom().gameMode == GameMode::Score; }
	bool IsInScorePrep() const { return IsScoreMode() && GetRoom().phase == 'R'; }
	void SendPrepReady(bool ready);
	void RequestRushWave(int wave, int progressBp);
	std::vector<RushAck> TakeRushAcks();
	void ReportScoreKill(int valueBp);
	void ReportScoreHoard(int hundreds);
	void ReportEndlessBatch(uint32_t batchSeq);
	void ReportStageRecycle(int stageIndex, int plantRefundSun, int remainingSun);
	void ReportPuppeteerDeath(const Zombie& zombie);
	void ReportKill(const Zombie& theZombie);
	void ReportCharmKillXp(const Zombie& theZombie, int theTargetSeat, int theScoreValueBp = 0);
	void ReportBossDamage(uint32_t theAmount, uint64_t theBend, int theRepeater, SeedType source, int coopOperator);
	void ReportBossInterrupt(uint64_t theActionSeq, int rawMilli);
	void RecordZombieDamage(uint32_t theAmount);
	void RecordTransferredElementDamage(ZombieID theZombie, SeedType theSource, int theOwnerPlayerId, uint32_t theAmount, bool thePyroTick);
	void RecordRemoteIceDamage(int theOwnerPlayerId, uint64_t theSequence, uint32_t theAmount);
	void RecordMowerTriggered(int theRow, bool theIsSixRow = false);
	void RecordMowerExited(int theRow, bool theIsSixRow);
	bool IsTransferring(ZombieID theZombie) const;
	void SetManualPause(bool theHeld);
	bool HoldsManualPause() const;
	void WatchTeammate(int theSeat, LawnApp& theApp);
	void ExitSpectate(LawnApp& theApp);
	bool IsSpectateViewActive() const;
	void RecordBattleAudio(uint8_t theCode);
	void UpdateSpectatorAudio(LawnApp& theApp);
	int SpectatorTarget() const;
	bool TakeCoopViewUnavailable();
	void AutoWatchTeammate(LawnApp& app);
	SpectatorStatus GetSpectatorStatus() const;
	const RelaySpectatorView::Snapshot* SpectatorSnapshot() const;
	struct SpectatorIntroStream
	{
		std::shared_ptr<const RelaySpectatorView::CoopFrame> prev, curr;
	};
	SpectatorIntroStream SpectatorIntroFrames() const;
	bool HasSyncV2SpectatorView() const;
	bool IsSpectatingCoopDualHud() const;
	BackgroundType SyncV2SpectatorScene() const;
	std::optional<WeatherOverlaySystem::Kind> SyncV2SpectatorWeather() const;
	bool SyncV2SpectatorFrozenPool() const;
	bool ResolveSpectatorWeather(WeatherOverlaySystem::Kind& outKind, bool& outFrozenPool) const;
	bool ResolveCoopWeather(WeatherOverlaySystem::Kind& outKind, bool& outFrozenPool) const;
	bool ResolveSpectatorWeatherInfo(WeatherOverlaySystem::HudPhaseInfo& outInfo) const;
	bool ResolveCoopWeatherInfo(WeatherOverlaySystem::HudPhaseInfo& outInfo) const;
	struct SpectatorTopHudInfo
	{
		uint8_t slotCount = 0;
		uint8_t tools = 0;
		bool valid = false;
	};
	SpectatorTopHudInfo SyncV2SpectatorTopHudInfo() const;
	void DrawSyncV2Spectator(LawnApp& app, Sexy::Graphics* g, Board* hostBoard = nullptr);
	int SyncV2SpectatorBossElements(std::array<BattleHud::ElementReadout, 2>& out) const;
	struct SpectatorSeedSlot
	{
		SeedType seed = SEED_NONE;
		SeedType imitater = SEED_NONE;
		uint8_t stars = 0;
	};
	const std::vector<PlantStatusView::PlantEntry>& SyncV2SpectatorPlantStatuses() const;
	bool IsSyncV2SpectatorCellOccluded(int col, int row, bool accelerated) const;
	std::vector<SpectatorSeedSlot> SyncV2SpectatorSeedSlots() const;
	void DrawSyncV2Coop(LawnApp& app, Sexy::Graphics* g, uint64_t nowMs);
	int SyncV2CoopBossElements(std::array<BattleHud::ElementReadout, 2>& out) const;
	const std::vector<PlantStatusView::PlantEntry>& SyncV2CoopPlantStatuses() const;
	bool IsSyncV2CoopCellOccluded(int col, int row, bool accelerated) const;
	uint32_t SyncV2CoopBoardTick() const;
	PlantingReason CheckCoopLocalPlanting(int col, int row, SeedType seed,
		const std::optional<std::vector<RelayPerkState::HeldPerk>>& heldAugments = std::nullopt) const;
	uint64_t SpectatorDisplayMember() const;
	std::string_view SpectatorDisplayName() const;
	std::span<const Teammate> Teammates() const;
	uint8_t SunGiftWaitSeconds() const;
	static std::string SunGiftLabel(LawnApp& app, int wait, std::string ready);
	bool CanGiftSun(const Board& theBoard, int theSeat, int sender = 0) const;
	bool GiftSun(Board& theBoard, int theSeat, int sender = 0);
	void ShareColonySun();
	void ShareIceShroomCast(const IceShroomCast& theCast);
	void BeginSpectatorGift(const class SeedPacket& packet);
	bool MatchesSpectatorGift(const class SeedPacket& packet) const;
	bool CanGiftPlant(Board& theBoard, int theSeat, int theSpectatorSlot = -1, int sender = 0) const;
	bool GiftPlant(Board& theBoard, int theSeat, int theSpectatorSlot = -1, int sender = 0);
	int ReservedSun(int sender = -1) const;
	bool HandleShortcut(Board& theBoard, int theKey);
	int Seat() const;
	static size_t RoomLineLimit(std::string_view line);
	bool IsObserverEnemyHexVoteActive(const RoomMember* watchedMember,
		uint64_t now, uint64_t* outConfirmUntil = nullptr) const;
	static bool RunObserverLobbyStartSelfTest(LawnApp& app, Board& board, std::string& outError);
	static bool RunSpectatorLockAndFilterSelfTest(LawnApp& app, Board& board, std::string& outError);
	static bool RunLanIntroToSyncV2UploadSelfTest(LawnApp& app, Board& board, std::string& outError);
	static bool RunObserverEnemyHexVoteExitSelfTest(std::string& outError);
	static bool RunColumnAndCloudResumeSelfTest(Board& board, std::string& outError);
#if defined(_WIN32) && defined(PVZ_RELAY_ONLINE)
	static bool ReplayCoinSettlementForTest(size_t split, bool expectSave, std::string_view reason = "COOP_HOST_KICKED");
	static bool ResumeCoinSettlementForTest(int port, std::string_view reason, bool expectSave);
#endif
	static bool RunKickVoteSelfTest(std::string& outError);
	static bool RunWeakNetReconnectSelfTest(std::string& outError);
	static bool RunPuppeteerSelfTest(Board& board, std::string& outError);
	static bool RunYetiLootCompatSelfTest(LawnApp& app, Board& board, std::string& outError);
	static bool RunCoopSpectateGiftSelfTest(LawnApp& app, Board& board, std::string& outError,
		bool (*exchangeGift)(std::string_view, std::string&, std::string&));
	static bool RunCoopWeatherHudSelfTest(LawnApp& app, std::string& outError);
	static bool RunQuickSunAvatarAndCoopPlantSelfTest(LawnApp& app, Board& board, std::string& outError);
	static bool ParseRelayBlindBoxLineForTest(const std::string& line);

private:
	struct State;
	explicit RelayClient(std::unique_ptr<State> theState);
	std::unique_ptr<State> mState;
};

#endif
