#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#endif

#include "RelayClient.h"
#include "../Board.h"
#include "../Zombie.h"
#include "../../GameConstants.h"
#include "misc/KeyCodes.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <charconv>
#include <format>
#include <map>
#include <optional>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

struct RelayClient::State
{
	struct Request
	{
		std::string line;
		std::optional<ZombieID> zombie;
		int reservedSun = 0;
	};

	using DeliveryId = std::pair<int, uint64_t>;
	struct Delivery
	{
		DeliveryId id;
		int kind = 0, row = 0, body = 0, helmet = 0, chill = 0;
		int sun = 0;
	};

	std::map<uint64_t, Request> pending;
	std::set<DeliveryId> spawnedZombies, spawnedSun;
	std::vector<Delivery> deliveries;
	std::vector<Teammate> teammates;
	int selectedTeammate = 0;
	std::optional<uint64_t> clearSent;
	std::string token, outgoing, incoming;
	uint64_t nextRequest = 1, revision = 0, retryAt = 0, lastContact = 0, nextPoll = 0;
	int seat = 0;
	char match = 'R';
	bool joined = false, ready = false, paused = false, manual = false;
	bool waitingForSync = false, testKeys = false;
	bool joinRejected = false;
	bool joinedBefore = false;

#ifdef _WIN32
	sockaddr_in address{};
	SOCKET socket = INVALID_SOCKET;
	bool winsock = false, connecting = false;

	~State()
	{
		if (socket != INVALID_SOCKET)
			closesocket(socket);
		if (winsock)
			WSACleanup();
	}

	void Disconnect(uint64_t now)
	{
		if (socket != INVALID_SOCKET)
			closesocket(socket);
		socket = INVALID_SOCKET;
		connecting = joined = ready = paused = waitingForSync = false;
		for (auto& teammate : teammates)
			teammate.online = false;
		outgoing.clear();
		incoming.clear();
		deliveries.clear();
		clearSent.reset();
		retryAt = now + 500;
	}

	void PollSocket(Board* board, uint64_t now)
	{
		if (socket == INVALID_SOCKET)
		{
			if (now < retryAt)
				return;
			socket = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
			if (socket == INVALID_SOCKET)
			{
				retryAt = now + 500;
				return;
			}
			u_long nonBlocking = 1;
			const int noDelay = 1;
			if (ioctlsocket(socket, FIONBIO, &nonBlocking) != 0 ||
				setsockopt(socket, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&noDelay), sizeof(noDelay)) != 0)
			{
				Disconnect(now);
				return;
			}
			const auto result = connect(socket, reinterpret_cast<const sockaddr*>(&address), sizeof(address));
			if (result == SOCKET_ERROR && WSAGetLastError() != WSAEWOULDBLOCK)
			{
				Disconnect(now);
				return;
			}
			connecting = result == SOCKET_ERROR;
			outgoing = std::format("{} 3 {} {}\n", joinedBefore ? "RESUME" : "JOIN", seat, token);
			lastContact = now;
		}
		if (now - lastContact > 5000)
		{
			Disconnect(now);
			return;
		}
		if (connecting)
		{
			fd_set writable, errors;
			FD_ZERO(&writable);
			FD_ZERO(&errors);
			FD_SET(socket, &writable);
			FD_SET(socket, &errors);
			timeval instant{};
			const int result = select(0, nullptr, &writable, &errors, &instant);
			if (result == SOCKET_ERROR || FD_ISSET(socket, &errors))
			{
				Disconnect(now);
				return;
			}
			if (!FD_ISSET(socket, &writable))
				return;
			connecting = false;
		}
		if (!outgoing.empty())
		{
			const int count = send(socket, outgoing.data(), static_cast<int>(outgoing.size()), 0);
			if (count > 0)
				outgoing.erase(0, count);
			else if (count == 0 || WSAGetLastError() != WSAEWOULDBLOCK)
			{
				Disconnect(now);
				return;
			}
		}
		char buffer[8192];
		const int count = recv(socket, buffer, sizeof(buffer), 0);
		if (count == 0 || (count == SOCKET_ERROR && WSAGetLastError() != WSAEWOULDBLOCK))
		{
			Disconnect(now);
			return;
		}
		if (count <= 0)
			return;
		lastContact = now;
		incoming.append(buffer, count);
		size_t newline;
		while ((newline = incoming.find('\n')) != std::string::npos)
		{
			const auto line = incoming.substr(0, newline);
			incoming.erase(0, newline + 1);
			if (line == "JOINED")
			{
				joined = true;
				joinedBefore = true;
				joinRejected = false;
				nextPoll = 0;
				if (manual && match == 'R')
					outgoing += "PAUSE 1\n";
				for (const auto& [_, request] : pending)
					outgoing += request.line;
			}
			else if (!board || !HandleLine(*board, line))
			{
				joinRejected = line == "ERR JOIN";
				Disconnect(now);
				return;
			}
		}
		if (incoming.size() > 256)
			Disconnect(now);
	}
#else
	void PollSocket(Board*, uint64_t) {}
#endif

	void ApplyDeliveries(Board& board)
	{
		for (const auto& delivery : deliveries)
		{
			const auto [from, id] = delivery.id;
			if (delivery.sun != 0)
			{
				if (!spawnedSun.contains(delivery.id))
				{
					if (!board.AddSunDrop(360, 60, delivery.sun, COIN_LARGESUN, COIN_MOTION_FROM_SKY))
						continue;
					spawnedSun.insert(delivery.id);
				}
				outgoing += std::format("ACKS {} {}\n", from, id);
			}
			else
			{
				if (!spawnedZombies.contains(delivery.id))
				{
					auto* zombie = board.AddZombieInRow(static_cast<ZombieType>(delivery.kind), delivery.row, Zombie::ZOMBIE_WAVE_DEBUG);
					if (!zombie)
						continue;
					zombie->mBodyHealth = delivery.body;
					if (zombie->mHelmHealth > delivery.helmet)
					{
						constexpr unsigned flags = (1U << DamageFlags::DAMAGE_DOESNT_LEAVE_BODY) |
							(1U << DamageFlags::DAMAGE_DOESNT_CAUSE_FLASH);
						zombie->TakeHelmDamage(zombie->mHelmHealth - delivery.helmet, flags);
					}
					zombie->mChilledCounter = delivery.chill;
					zombie->UpdateAnimSpeed();
					spawnedZombies.insert(delivery.id);
				}
				outgoing += std::format("ACKZ {} {}\n", from, id);
			}
		}
		deliveries.clear();
	}

	bool HandleLine(Board& board, const std::string& line)
	{
		if (line == "OK")
			return true;
		if (line == "RETRY")
		{
			clearSent.reset();
			return true;
		}
		std::istringstream input(line);
		std::string command;
		input >> command;
		if (command == "STATE")
		{
			int connected, frozen;
			char result;
			std::string roster;
			if (!(input >> connected >> frozen >> result >> revision >> roster) ||
				(result != 'R' && result != 'V' && result != 'D') ||
				roster.size() < 2 || roster.size() > 3 || seat > static_cast<int>(roster.size()) ||
				roster[seat - 1] != '1' || roster.find_first_not_of("01") != std::string::npos)
				return false;
			teammates.clear();
			for (int index = 0; index < static_cast<int>(roster.size()); ++index)
				if (index + 1 != seat)
					teammates.push_back({index + 1, roster[index] == '1'});
			if (selectedTeammate == 0 && teammates.size() == 1)
				selectedTeammate = teammates.front().seat;
			ready = connected != 0;
			paused = frozen != 0;
			if (result != match)
			{
				match = result;
				SDL_Log("Relay match ended: %s", result == 'V' ? "victory" : "defeat");
			}
			waitingForSync = false;
			if (ready && !paused && !manual && match == 'R')
				ApplyDeliveries(board);
			else
				deliveries.clear();
			return true;
		}
		if (command == "BREACHED" || command == "GIFTED" || command == "REJECT")
		{
			uint64_t id;
			if (!(input >> id))
				return false;
			auto request = pending.find(id);
			if (request != pending.end())
			{
				if (command == "BREACHED" && request->second.zombie)
				{
					auto* zombie = board.ZombieTryToGet(*request->second.zombie);
					if (zombie && !zombie->mDead)
						zombie->DieNoLoot();
				}
				else if (command == "GIFTED")
				{
					board.mSunMoney -= request->second.reservedSun;
				}
				else if (command == "REJECT")
				{
					SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Relay request %llu rejected.",
						static_cast<unsigned long long>(id));
				}
				pending.erase(request);
			}
			return true;
		}
		Delivery delivery{};
		if (command == "ZOMBIE" &&
			(input >> delivery.id.first >> delivery.id.second >> delivery.kind >> delivery.row >> delivery.body >> delivery.helmet >> delivery.chill) &&
			(delivery.kind == ZOMBIE_NORMAL || delivery.kind == ZOMBIE_TRAFFIC_CONE || delivery.kind == ZOMBIE_PAIL) &&
			delivery.row >= 0 && delivery.row < 5 && delivery.body > 0 && delivery.helmet >= 0 && delivery.chill >= 0)
		{
			deliveries.push_back(delivery);
			return true;
		}
		if (command == "SUN" && (input >> delivery.id.first >> delivery.id.second >> delivery.sun) &&
			delivery.sun == SunGiftAmount)
		{
			deliveries.push_back(delivery);
			return true;
		}
		SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Relay rejected a request: %s", line.c_str());
		return false;
	}
};

RelayClient::RelayClient(std::unique_ptr<State> theState) : mState(std::move(theState)) {}
RelayClient::~RelayClient() = default;

std::unique_ptr<RelayClient> RelayClient::Create(std::string_view endpoint, bool testKeys)
{
#ifdef _WIN32
	auto state = std::make_unique<State>();
	const auto firstColon = endpoint.find(':');
	const auto secondColon = endpoint.rfind(':');
	if (firstColon == std::string_view::npos || firstColon == secondColon)
		return nullptr;
	const auto host = std::string(endpoint.substr(0, firstColon));
	const auto portText = endpoint.substr(firstColon + 1, secondColon - firstColon - 1);
	const auto seatText = endpoint.substr(secondColon + 1);
	unsigned short port = 0;
	const auto parsed = std::from_chars(portText.data(), portText.data() + portText.size(), port);
	if (parsed.ec != std::errc{} || parsed.ptr != portText.data() + portText.size() || !port ||
		(seatText != "1" && seatText != "2" && seatText != "3"))
		return nullptr;
	WSADATA data{};
	if (WSAStartup(MAKEWORD(2, 2), &data) != 0)
		return nullptr;
	state->winsock = true;
	state->address.sin_family = AF_INET;
	state->address.sin_port = htons(port);
	if (inet_pton(AF_INET, host.c_str(), &state->address.sin_addr) != 1)
		return nullptr;
	state->seat = seatText[0] - '0';
	state->testKeys = testKeys;
	std::random_device random;
	state->token = std::format("{:08x}{:08x}{:08x}{:08x}", random(), random(), random(), random());
	return std::unique_ptr<RelayClient>(new RelayClient(std::move(state)));
#else
	(void)endpoint;
	(void)testKeys;
	return nullptr;
#endif
}

RelayClient::Status RelayClient::PollJoin()
{
	mState->PollSocket(nullptr, SDL_GetTicks());
	return GetStatus();
}

RelayClient::Status RelayClient::GetStatus() const
{
	if (mState->match == 'V')
		return Status::Victory;
	if (mState->match == 'D')
		return Status::Defeat;
	if (mState->joinRejected)
		return Status::Rejected;
	if (!mState->joined)
		return Status::Connecting;
	if (!mState->ready)
		return Status::WaitingForPlayer;
	return mState->paused || mState->manual ? Status::Paused : Status::Playing;
}

void RelayClient::Update(Board& board)
{
	auto& state = *mState;
	const auto now = SDL_GetTicks();
	state.PollSocket(&board, now);
	if (!state.joined)
		return;
	if (now >= state.nextPoll && !BlocksBattle() && board.mCurrentWave >= board.mNumWaves && !board.AreEnemyZombiesOnScreen() &&
		state.pending.empty() && state.clearSent != state.revision)
	{
		state.outgoing += std::format("CLEAR {}\n", state.revision);
		state.clearSent = state.revision;
	}
	if (!state.waitingForSync && now >= state.nextPoll)
	{
		state.outgoing += "SYNC\n";
		state.waitingForSync = true;
		state.nextPoll = now + 50;
	}
}

bool RelayClient::BlocksBattle() const
{
	return !mState->ready || mState->paused || mState->manual || mState->match != 'R';
}

bool RelayClient::ReportBreach(Board& board, Zombie& zombie)
{
	const auto zombieId = board.ZombieGetID(&zombie);
	if (IsTransferring(zombieId))
		return true;
	if (mState->match != 'R')
		return true;
	const auto id = mState->nextRequest++;
	auto line = std::format("BREACH {} {} {} {} {} {}\n", id, static_cast<int>(zombie.mZombieType),
		zombie.mRow, std::max(zombie.mBodyHealth, 1), std::max(zombie.mHelmHealth, 0), std::max(zombie.mChilledCounter, 0));
	if (mState->joined)
		mState->outgoing += line;
	mState->pending.emplace(id, State::Request{std::move(line), zombieId, 0});
	return true;
}

bool RelayClient::IsTransferring(ZombieID id) const
{
	return std::any_of(mState->pending.begin(), mState->pending.end(),
		[id](const auto& item) { return item.second.zombie == id; });
}

void RelayClient::SetManualPause(bool held)
{
	if (mState->match != 'R' || mState->manual == held)
		return;
	mState->manual = held;
	if (mState->joined)
		mState->outgoing += held ? "PAUSE 1\n" : "PAUSE 0\n";
}

std::span<const RelayClient::Teammate> RelayClient::Teammates() const
{
	return mState->teammates;
}

int RelayClient::SelectedTeammate() const
{
	return mState->selectedTeammate;
}

bool RelayClient::CanGiftSun(const Board& board, int seat) const
{
	return mState->ready && mState->match == 'R' && board.mSunMoney - ReservedSun() >= SunGiftCost &&
		std::any_of(mState->teammates.begin(), mState->teammates.end(),
			[seat](const Teammate& teammate) { return teammate.seat == seat && teammate.online; });
}

bool RelayClient::GiftSun(Board& board, int seat)
{
	if (!CanGiftSun(board, seat))
		return false;
	mState->selectedTeammate = seat;
	const auto id = mState->nextRequest++;
	auto line = std::format("GIFT {} {}\n", id, seat);
	mState->outgoing += line;
	mState->pending.emplace(id, State::Request{std::move(line), std::nullopt, SunGiftCost});
	return true;
}

int RelayClient::ReservedSun() const
{
	int reserved = 0;
	for (const auto& [_, request] : mState->pending)
		reserved += request.reservedSun;
	return reserved;
}

bool RelayClient::HandleShortcut(Board& board, int key)
{
	if (key < KEYCODE_F8 || key > KEYCODE_F11)
		return false;
	if (key == KEYCODE_F8 || key == KEYCODE_F9)
	{
		const auto index = static_cast<size_t>(key - KEYCODE_F8);
		mState->selectedTeammate = index < mState->teammates.size() ? mState->teammates[index].seat : 0;
	}
	else if (key == KEYCODE_F10)
		GiftSun(board, SelectedTeammate());
	else if (!mState->testKeys)
		return false;
	else if (!BlocksBattle())
	{
		if (auto* zombie = board.AddZombieInRow(ZOMBIE_PAIL, 2, Zombie::ZOMBIE_WAVE_DEBUG))
		{
			zombie->mPosX = static_cast<float>(BOARD_EDGE - 20);
			zombie->mX = BOARD_EDGE - 20;
			zombie->mBodyHealth = 120;
			zombie->TakeHelmDamage(zombie->mHelmHealth - 12, 0);
			zombie->CheckForBoardEdge();
		}
	}
	return true;
}

int RelayClient::Seat() const
{
	return mState->seat;
}
