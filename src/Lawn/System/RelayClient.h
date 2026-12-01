#ifndef PVZ_RELAY_CLIENT_H
#define PVZ_RELAY_CLIENT_H

#include "../../ConstEnums.h"
#include "RelayPerks.h"
#include "misc/KeyCodes.h"
#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

class Board;
class Zombie;
namespace RelaySpectatorView { struct Snapshot; }

class RelayClient
{
public:
	enum class Status { Connecting, Rejected, WaitingForPlayer, Playing, Paused, Victory, Defeat };
	enum class SpectatorStatus { Local, Waiting, Watching, Reconnecting, Unavailable, Left, Disabled };
	enum class AugmentStatus { Choosing, Selected, Skipped, Empty };
	struct Teammate
	{
		int seat;
		bool online;
	};
	struct RoomSettings
	{
		int capacity = 2, difficulty = 1, port = 27015;
		std::string name, password;
	};
	struct RoomListing
	{
		std::string id, address, name, host;
		int port = 0, capacity = 0, occupied = 0, difficulty = 1;
		bool locked = false;
		bool crossNetwork = false;
	};
	struct RoomMember
	{
		int seat = 0;
		uint64_t id = 0;
		bool online = false, ready = false;
		int avatar = 0;
		std::string name;
	};
	struct AugmentDraft
	{
		uint64_t member = 0, revision = 0, refreshes = 0;
		RelayPerkQuality quality = RelayPerkQuality::None;
		bool picked = false;
		AugmentStatus status = AugmentStatus::Choosing;
		std::string selected;
		std::vector<std::string> candidates;
	};
	struct RoomInfo
	{
		char phase = 'W', result = 'R';
		uint64_t match = 0;
		unsigned usedMowerRows = 0;
		int capacity = 0, difficulty = 1, port = 27015;
		int self = 0, host = 0, swapFrom = 0, swapTo = 0;
		int level = 1, experience = 0;
		bool hasProgress = false;
		bool locked = false;
		bool crossNetwork = false;
		std::string name, id, password, serverAddress;
		std::vector<RoomMember> members;
		std::vector<AugmentDraft> augments;
	};
	static constexpr int SunGiftCost = 100;
	static constexpr int SunGiftAmount = 80;
	static constexpr std::array GiftShortcutKeys{Sexy::KEYCODE_F8, Sexy::KEYCODE_F9, Sexy::KEYCODE_F10};

	static std::unique_ptr<RelayClient> Create(std::string_view theEndpoint, bool theTestKeys);
	static void StartHostService();
	static void StopHostService();
	static bool RoomServiceAvailable();
	static bool CreateLan(const RoomSettings& theSettings,
		std::string& theRoomId, std::string& theError);
	static std::unique_ptr<RelayClient> CreateOnline(const RoomSettings& theSettings, std::string_view theIdentity,
		int theAvatar, std::string_view theName);
	static std::unique_ptr<RelayClient> ConnectRoom(std::string_view theAddress, int thePort,
		std::string_view theRoomId, std::string_view theIdentity, int theAvatar, std::string_view theName,
		std::string_view thePassword, bool theHost = false, bool theCrossNetwork = false);
	static std::string LocalIdentity();
	static std::vector<RoomListing> DiscoverRooms(bool& thePublicUnavailable, std::string* thePublicError = nullptr,
		bool theIncludeOnline = true);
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
	const RoomInfo& GetRoom() const;
	std::string TakeRoomError();
	void SendRoomCommand(std::string_view theCommand);
	void ChangeRoomAvatar(int theAvatar);
	void ChangeRoomSettings(const RoomSettings& theSettings);
	void ResetRoomMatch();
	bool BlocksBattle() const;
	bool ReportBreach(Board& theBoard, Zombie& theZombie);
	void ReportKill(ZombieType theType);
	void RecordMowerTriggered(int theRow);
	bool IsTransferring(ZombieID theZombie) const;
	void SetManualPause(bool theHeld);
	bool HoldsManualPause() const;
	void WatchTeammate(int theSeat);
	int SpectatorTarget() const;
	int MatchPlayerCount() const;
	SpectatorStatus GetSpectatorStatus() const;
	const RelaySpectatorView::Snapshot* SpectatorSnapshot() const;
	std::string_view SpectatorDisplayName() const;
	std::span<const Teammate> Teammates() const;
	bool CanGiftSun(const Board& theBoard, int theSeat) const;
	bool GiftSun(Board& theBoard, int theSeat);
	int ReservedSun() const;
	bool HandleShortcut(Board& theBoard, int theKey);
	int Seat() const;

private:
	struct State;
	explicit RelayClient(std::unique_ptr<State> theState);
	std::unique_ptr<State> mState;
};

#endif
