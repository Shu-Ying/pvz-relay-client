#ifndef PVZ_RELAY_CLIENT_H
#define PVZ_RELAY_CLIENT_H

#include "../../ConstEnums.h"
#include <cstdint>
#include <memory>
#include <span>
#include <string_view>

class Board;
class Zombie;

class RelayClient
{
public:
	enum class Status { Connecting, Rejected, WaitingForPlayer, Playing, Paused, Victory, Defeat };
	struct Teammate
	{
		int seat;
		bool online;
	};
	static constexpr int SunGiftCost = 100;
	static constexpr int SunGiftAmount = 80;

	static std::unique_ptr<RelayClient> Create(std::string_view theEndpoint, bool theTestKeys);
	~RelayClient();

	Status PollJoin();
	Status GetStatus() const;
	void Update(Board& theBoard);
	bool BlocksBattle() const;
	bool ReportBreach(Board& theBoard, Zombie& theZombie);
	bool IsTransferring(ZombieID theZombie) const;
	void SetManualPause(bool theHeld);
	std::span<const Teammate> Teammates() const;
	int SelectedTeammate() const;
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
