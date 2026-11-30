#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#endif

#include "RelayClient.h"
#include "RelayTransport.h"
#include "RelayP2p.h"
#include "../Board.h"
#include "../Zombie.h"
#include "../../GameConstants.h"
#include "Common.h"
#include "misc/KeyCodes.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <charconv>
#include <deque>
#include <filesystem>
#include <fstream>
#include <format>
#include <functional>
#include <map>
#include <optional>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace
{
constexpr int RelayMowerRowCount = 5;
constexpr uint64_t RelayHeartbeatMs = 2000;
constexpr uint64_t RelaySilenceMs = 6000;
constexpr uint64_t RelayLobbyResumeMs = 15000;
constexpr uint64_t RelayMatchResumeMs = 30000;
constexpr int RelayDiscoveryPort = 27016;
constexpr std::string_view RelayDiscoveryQuery = "PVZ_RELAY_DISCOVER 4";

std::string NewRelayToken()
{
	std::random_device random;
	return std::format("{:08x}{:08x}{:08x}{:08x}", random(), random(), random(), random());
}

bool IsRelayToken(std::string_view value)
{
	return !value.empty() && value.size() <= 128 && value.find_first_not_of(
		"0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-") == std::string_view::npos;
}

std::string EncodeRelayText(std::string_view text)
{
	if (text.empty())
		return "-";
	constexpr std::string_view digits = "0123456789abcdef";
	std::string encoded;
	encoded.reserve(text.size() * 2);
	for (unsigned char byte : text)
	{
		encoded += digits[byte >> 4];
		encoded += digits[byte & 15];
	}
	return encoded;
}

std::optional<std::string> DecodeRelayText(std::string_view encoded, unsigned maxBytes)
{
	if (encoded == "-")
		return std::string{};
	if (encoded.empty() || encoded.size() % 2 != 0 || encoded.size() > maxBytes * 2)
		return std::nullopt;
	constexpr std::string_view digits = "0123456789abcdef";
	std::string text;
	for (size_t i = 0; i < encoded.size(); i += 2)
	{
		const auto high = digits.find(encoded[i]);
		const auto low = digits.find(encoded[i + 1]);
		if (high == digits.npos || low == digits.npos)
			return std::nullopt;
		const auto byte = high * 16 + low;
		if (byte < 32 || byte == 127)
			return std::nullopt;
		text += static_cast<char>(byte);
	}
	return text;
}

std::string EncodeRoomSettings(const RelayClient::RoomSettings& settings)
{
	return std::format("{} {} {} {} {}", settings.capacity, settings.difficulty, settings.port,
		EncodeRelayText(settings.name), EncodeRelayText(settings.password));
}

#ifdef _WIN32
SDL_Process* gRelayHost = nullptr;
std::string gRelayHostSecret;

std::optional<std::string> RelayHostRequest(std::string_view request, uint64_t timeout)
{
	if (!gRelayHost)
		return std::nullopt;
	auto* input = SDL_GetProcessInput(gRelayHost);
	auto* output = SDL_GetProcessOutput(gRelayHost);
	if (!input || !output)
		return std::nullopt;
	const auto deadline = SDL_GetTicks() + timeout;
	size_t written = 0;
	std::string response;
	while (SDL_GetTicks() < deadline)
	{
		if (written < request.size())
			written += SDL_WriteIO(input, request.data() + written, request.size() - written);
		else
		{
			char buffer[128];
			response.append(buffer, SDL_ReadIO(output, buffer, sizeof(buffer)));
			const auto end = response.find('\n');
			if (end != std::string::npos)
			{
				response.resize(end);
				if (!response.empty() && response.back() == '\r')
					response.pop_back();
				return response;
			}
			if (response.size() > 128)
				break;
		}
		if (SDL_WaitProcess(gRelayHost, false, nullptr))
			break;
		SDL_Delay(5);
	}
	return std::nullopt;
}

struct RelayDiscovery
{
	struct Entry
	{
		RelayClient::RoomListing room;
		uint64_t lastSeen;
	};

	SOCKET socket = INVALID_SOCKET;
	bool winsock = false;
	uint64_t nextQuery = 0;
	std::map<std::string, Entry> rooms;

	~RelayDiscovery()
	{
		if (socket != INVALID_SOCKET)
			closesocket(socket);
		if (winsock)
			WSACleanup();
	}

	bool Open()
	{
		if (!winsock)
		{
			WSADATA data{};
			winsock = WSAStartup(MAKEWORD(2, 2), &data) == 0;
		}
		if (!winsock)
			return false;
		socket = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
		if (socket == INVALID_SOCKET)
			return false;
		const int enabled = 1;
		u_long nonBlocking = 1;
		if (setsockopt(socket, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&enabled), sizeof(enabled)) == 0 &&
			ioctlsocket(socket, FIONBIO, &nonBlocking) == 0)
			return true;
		closesocket(socket);
		socket = INVALID_SOCKET;
		return false;
	}

	void Poll(uint64_t now)
	{
		if (socket == INVALID_SOCKET && !Open())
			return;
		if (now >= nextQuery)
		{
			for (const unsigned long ip : {static_cast<unsigned long>(INADDR_LOOPBACK), INADDR_BROADCAST})
			{
				sockaddr_in target{};
				target.sin_family = AF_INET;
				target.sin_addr.s_addr = htonl(ip);
				target.sin_port = htons(RelayDiscoveryPort);
				sendto(socket, RelayDiscoveryQuery.data(), static_cast<int>(RelayDiscoveryQuery.size()), 0,
					reinterpret_cast<const sockaddr*>(&target), sizeof(target));
			}
			nextQuery = now + 1000;
		}
		std::erase_if(rooms, [now](const auto& pair) { return now - pair.second.lastSeen > 3500; });
		for (int reads = 0; reads < 64; ++reads)
		{
			char buffer[1024];
			sockaddr_in source{};
			int sourceSize = sizeof(source);
			const int count = recvfrom(socket, buffer, sizeof(buffer), 0,
				reinterpret_cast<sockaddr*>(&source), &sourceSize);
			if (count <= 0)
				break;
			if (source.sin_family != AF_INET || ntohs(source.sin_port) != RelayDiscoveryPort)
				continue;
			std::istringstream input(std::string(buffer, count));
			RelayClient::RoomListing room;
			std::string command, name, host;
			int version, locked;
			if (!(input >> command >> version >> room.id >> room.port >> room.capacity >> room.occupied >>
				room.difficulty >> locked >> name >> host) || command != "PVZ_RELAY_ROOM" || version != 4 ||
				!IsRelayToken(room.id) || room.port < 1 || room.port > 65535 || room.capacity < 2 || room.capacity > 4 ||
				room.occupied < 1 || room.occupied > room.capacity || room.difficulty < 0 || room.difficulty > 2 ||
				(locked != 0 && locked != 1))
				continue;
			const auto nameText = DecodeRelayText(name, 192);
			const auto hostText = DecodeRelayText(host, 192);
			char address[INET_ADDRSTRLEN];
			if (!nameText || !hostText || !inet_ntop(AF_INET, &source.sin_addr, address, sizeof(address)))
				continue;
			room.name = *nameText;
			room.host = *hostText;
			room.locked = locked != 0;
			room.address = address;
			const auto id = room.id;
			const auto old = rooms.find(id);
			if (old != rooms.end() && old->second.room.address == "127.0.0.1")
				room.address = old->second.room.address;
			if (rooms.size() < 128 || old != rooms.end())
				rooms.insert_or_assign(id, Entry{std::move(room), now});
		}
	}
};
#endif
}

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
	std::optional<uint64_t> clearSent, replayAfter;
	std::string token, incoming;
	std::unique_ptr<RelayTransport> transport;
	std::function<std::unique_ptr<RelayTransport>()> makeTransport;
	int tcpPort = 0;
	uint64_t nextRequest = 1, revision = 0, retryAt = 0, lastContact = 0, nextPoll = 0;
	uint64_t createdAt = 0, disconnectedAt = 0, nextHeartbeat = 0;
	uint64_t nextRegistrationPoll = 0;
	uint64_t foregroundAt = 0;
	int seat = 0;
	unsigned localUsedMowerRows = 0;
	char match = 'R';
	bool joined = false, ready = false, paused = false, manual = false;
	bool waitingForSync = false, testKeys = false;
	bool joinRejected = false;
	bool joinedBefore = false;
	bool roomMode = false, roomClosed = false, hasRoomSnapshot = false;
	bool roomHelloQueued = false;
	bool needsRegistration = false, publicPeer = false, suspended = false;
	int pendingPort = 0;
	std::optional<int> roomAvatar;
	std::string roomHello, expectedRoom, departing;
	std::deque<std::string> roomErrors;
	RoomInfo room;
	std::vector<RoomMember> memberUpdates;

	std::string BattleLine(std::string_view line) const
	{
		return roomMode ? std::format("M {} {}\n", room.match, line) : std::format("{}\n", line);
	}

	bool QueueMowerReport()
	{
		return Queue(BattleLine(std::format("MOWERS {}", localUsedMowerRows)));
	}

	void ClearMatch()
	{
		pending.clear();
		spawnedZombies.clear();
		spawnedSun.clear();
		deliveries.clear();
		teammates.clear();
		localUsedMowerRows = 0;
		clearSent.reset();
		replayAfter.reset();
		nextRequest = 1;
		revision = 0;
		match = 'R';
		ready = paused = manual = false;
	}

	void RoomError(std::string code)
	{
		if (roomErrors.size() < 16)
			roomErrors.push_back(std::move(code));
	}

	bool OpenAddress(std::string_view host, int port)
	{
		transport = MakeRelayTcpTransport(host, port);
		if (!transport)
			return false;
		tcpPort = port;
		makeTransport = [this, host = std::string(host)] { return MakeRelayTcpTransport(host, tcpPort); };
		return true;
	}

	bool HasTransport() const
	{
		return transport && transport->IsActive();
	}

	void Disconnect(uint64_t now)
	{
		if (transport)
		{
			transport->Close();
			transport.reset();
		}
		joined = ready = paused = waitingForSync = false;
		hasRoomSnapshot = false;
		memberUpdates.clear();
		if (roomMode && joinedBefore && !disconnectedAt)
			disconnectedAt = now;
		for (auto& teammate : teammates)
			teammate.online = false;
		incoming.clear();
		deliveries.clear();
		clearSent.reset();
		replayAfter.reset();
		retryAt = now + 500;
	}

	bool Queue(std::string_view bytes, uint64_t now = SDL_GetTicks())
	{
		const auto result = transport ? transport->TrySend(bytes) : RelayTransport::SendResult::Closed;
		if (result == RelayTransport::SendResult::Queued)
			return true;
		if (result == RelayTransport::SendResult::Full)
		{
			SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Relay send queue full. Reconnecting.");
			if (roomMode && room.phase == 'W')
				RoomError("DISCONNECTED");
		}
		Disconnect(now);
		return false;
	}

	void ReplayPending(uint64_t now)
	{
		if (!replayAfter)
			return;
		for (auto request = pending.upper_bound(*replayAfter); request != pending.end(); ++request)
		{
			if (request->second.line.size() > transport->SendCapacity())
				return;
			if (!Queue(request->second.line, now))
				return;
			replayAfter = request->first;
		}
		replayAfter.reset();
	}

	void PollTransport(Board* board, uint64_t now)
	{
		if (roomClosed)
			return;
		if (!HasTransport())
		{
			if (now < retryAt)
				return;
			if (!transport && makeTransport)
				transport = makeTransport();
			if (!transport || !transport->Start())
			{
				Disconnect(now);
				return;
			}
			auto hello = roomMode ? (joinedBefore ? std::format("RESUME 4 {} {}\n", expectedRoom, token) : roomHello) :
				std::format("{} 3 {} {}\n", joinedBefore ? "RESUME" : "JOIN", seat, token);
			if (roomMode && !joinedBefore && !departing.empty())
				hello += departing + '\n';
			if (!Queue(hello, now))
				return;
			roomHelloQueued = roomMode;
			lastContact = now;
		}
		const auto silence = publicPeer && !joined ? 10000 : roomMode ? RelaySilenceMs : 5000;
		if (now - lastContact >= silence)
		{
			Disconnect(now);
			return;
		}
		char buffer[8192];
		const auto count = transport->Poll(buffer);
		if (!HasTransport())
		{
			const auto error = std::string(transport->Error());
			if (!joinedBefore && !error.empty())
			{
				roomClosed = true;
				room.phase = 'X';
				RoomError(error);
			}
			Disconnect(now);
			return;
		}
		if (count && !roomMode)
			lastContact = now;
		incoming.append(buffer, count);
		size_t newline;
		while ((newline = incoming.find('\n')) != std::string::npos)
		{
			if (newline >= (roomMode ? 1024 : 256))
			{
				Disconnect(now);
				return;
			}
			const auto line = incoming.substr(0, newline);
			incoming.erase(0, newline + 1);
			if (line == "JOINED" && !roomMode)
			{
				joined = true;
				joinedBefore = true;
				joinRejected = false;
				nextPoll = 0;
				if (manual && match == 'R' && !Queue("PAUSE 1\n", now))
					return;
				replayAfter = 0;
			}
			else if (roomMode && HandleRoomLine(board, line, now))
			{
				if (!HasTransport())
					return;
				lastContact = now;
			}
			else if (roomMode || !board || !HandleLine(board, line))
			{
				if (!roomMode)
					joinRejected = line == "ERR JOIN";
				Disconnect(now);
				return;
			}
			if (!HasTransport())
				return;
		}
		if (incoming.size() > (roomMode ? 1024 : 256))
		{
			Disconnect(now);
			return;
		}
		ReplayPending(now);
	}

	bool HandleRoomLine(Board* board, const std::string& line, uint64_t now)
	{
		if (line.starts_with("ERR "))
		{
			const auto code = line == "ERR JOIN" && !joined ? "VERSION" : line.substr(4);
			waitingForSync = false;
			memberUpdates.clear();
			if (joined && code == "SESSION")
			{
				Disconnect(now);
				return true;
			}
			if (!joined || code == "KICKED" || code == "CLOSED")
			{
				roomErrors.clear();
				roomClosed = true;
				room.phase = 'X';
				Disconnect(now);
			}
			RoomError(code);
			return true;
		}
		if (line == "LEFT" || line == "CLOSED")
		{
			roomErrors.clear();
			roomClosed = true;
			room.phase = 'X';
			Disconnect(now);
			return true;
		}
		if (line.starts_with("JOINED ") && !joined)
		{
			const auto id = line.substr(7);
			if (!IsRelayToken(id) || (expectedRoom != "-" && expectedRoom != id))
				return false;
			expectedRoom = id;
			if (const auto path = transport->Path(); !path.empty())
				SDL_Log("Relay room joined using ICE path %.*s.", static_cast<int>(path.size()), path.data());
			const bool resuming = joinedBefore;
			roomHello.clear();
			joined = joinedBefore = true;
			nextPoll = 0;
			nextHeartbeat = now + RelayHeartbeatMs;
			if (room.phase == 'P' && localUsedMowerRows != 0 && !QueueMowerReport())
				return true;
			if (!departing.empty())
			{
				if (resuming)
					Queue(departing + '\n', now);
			}
			else
			{
				if (roomAvatar && !Queue(std::format("AVATAR {}\n", *roomAvatar), now))
					return true;
				if (room.phase == 'P')
				{
					if (!Queue(BattleLine(manual ? "PAUSE 1" : "PAUSE 0"), now))
						return true;
					replayAfter = 0;
				}
			}
			return true;
		}
		if (!joined)
			return false;
		if (line == "PONG")
			return true;
		if (line.starts_with("MEMBER "))
		{
			std::istringstream input(line.substr(7));
			RoomMember member;
			int online, prepared;
			std::string name;
			if (memberUpdates.size() >= 4 || !(input >> member.seat >> member.id >> online >> prepared >> member.avatar >> name) ||
				member.seat < 1 || member.seat > 4 || !member.id || (online != 0 && online != 1) ||
				(prepared != 0 && prepared != 1) || member.avatar < 0 || member.avatar > 4 ||
				std::any_of(memberUpdates.begin(), memberUpdates.end(), [&](const auto& old) { return old.seat == member.seat; }))
				return false;
			const auto text = DecodeRelayText(name, 192);
			if (!text)
				return false;
			member.name = *text;
			member.online = online != 0;
			member.ready = prepared != 0;
			memberUpdates.push_back(std::move(member));
			return true;
		}
		if (line.starts_with("ROOM "))
		{
			std::istringstream input(line.substr(5));
			RoomInfo update;
			int locked;
			std::string name, password;
			if (!(input >> update.phase >> update.match >> update.capacity >> update.difficulty >> update.port >> locked >>
				update.self >> update.host >> update.swapFrom >> update.swapTo >> name >> update.id >> password >> update.result) ||
				std::string_view("WLCPFX").find(update.phase) == std::string_view::npos ||
				std::string_view("RVDA").find(update.result) == std::string_view::npos || update.id != expectedRoom ||
				update.capacity < 2 || update.capacity > 4 || update.difficulty < 0 || update.difficulty > 2 ||
				update.port < 1 || update.port > 65535 || (locked != 0 && locked != 1) ||
				update.self < 1 || update.self > update.capacity || update.host < 1 || update.host > update.capacity ||
				update.swapFrom < 0 || update.swapFrom > update.capacity || update.swapTo < 0 || update.swapTo > update.capacity ||
				std::any_of(memberUpdates.begin(), memberUpdates.end(), [&](const auto& member) { return member.seat > update.capacity; }))
				return false;
			input >> std::ws;
			if (!input.eof() && (!(input >> update.usedMowerRows) || update.usedMowerRows >= (1U << RelayMowerRowCount)))
				return false;
			const auto nameText = DecodeRelayText(name, 192);
			const auto passwordText = DecodeRelayText(password, 128);
			if (!nameText || !passwordText)
				return false;
			update.locked = locked != 0;
			update.crossNetwork = room.crossNetwork;
			update.name = *nameText;
			update.password = *passwordText;
			update.members.swap(memberUpdates);
			if (update.match != room.match)
				ClearMatch();
			seat = update.self;
			tcpPort = update.port;
			if (update.port == pendingPort)
				pendingPort = 0;
			room = std::move(update);
			if (publicPeer && !hasRoomSnapshot)
			{
				const auto path = transport->Path();
				const auto started = foregroundAt ? foregroundAt : disconnectedAt;
				const auto elapsed = now - (started ? started : createdAt);
				const auto label = path.empty() ? std::string_view("unknown") : path;
				SDL_Log("Relay %s ready in %llu ms via %.*s.", started ? "resume" : "join",
					static_cast<unsigned long long>(elapsed), static_cast<int>(label.size()), label.data());
				foregroundAt = 0;
			}
			hasRoomSnapshot = true;
			disconnectedAt = 0;
			if (room.phase == 'X')
			{
				roomClosed = true;
				Disconnect(now);
			}
			return true;
		}
		return HandleLine(board, line);
	}
	void ApplyDeliveries(Board& board)
	{
		const auto received = std::exchange(deliveries, {});
		for (const auto& delivery : received)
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
				if (!Queue(BattleLine(std::format("ACKS {} {}", from, id))))
					return;
			}
			else
			{
				if (!spawnedZombies.contains(delivery.id))
				{
					auto* zombie = board.AddZombieInRow(static_cast<ZombieType>(delivery.kind), delivery.row, Zombie::ZOMBIE_WAVE_DEBUG);
					if (!zombie)
						continue;
					board.mIncomingRelayZombies.insert(board.ZombieGetID(zombie));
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
				if (!Queue(BattleLine(std::format("ACKZ {} {}", from, id))))
					return;
			}
		}
	}

	bool HandleLine(Board* board, const std::string& line)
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
				std::string_view(roomMode ? "RVDA" : "RVD").find(result) == std::string_view::npos)
				return false;
			waitingForSync = false;
			if (roomMode && room.phase == 'W' && roster == "-")
				return true;
			if (roster.size() < 2 || roster.size() > (roomMode ? 4 : 3) || seat < 1 ||
				seat > static_cast<int>(roster.size()) || roster[seat - 1] != '1' ||
				roster.find_first_not_of(roomMode ? "01-" : "01") != std::string::npos)
				return false;
			teammates.clear();
			for (int index = 0; index < static_cast<int>(roster.size()); ++index)
				if (index + 1 != seat && roster[index] != '-')
					teammates.push_back({index + 1, roster[index] == '1'});
			ready = connected != 0;
			paused = frozen != 0;
			match = result;
			if (board && ready && !paused && !manual && match == 'R' && (!roomMode || room.phase == 'P'))
				ApplyDeliveries(*board);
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
				if (board && command == "BREACHED" && request->second.zombie)
				{
					auto* zombie = board->ZombieTryToGet(*request->second.zombie);
					if (zombie && !zombie->mDead)
						zombie->DieNoLoot();
				}
				else if (board && command == "GIFTED")
				{
					board->mSunMoney -= request->second.reservedSun;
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

void RelayClient::StartHostService()
{
#ifdef _WIN32
	if (gRelayHost && !SDL_WaitProcess(gRelayHost, false, nullptr))
		return;
	StopHostService();
	const char* base = SDL_GetBasePath();
	if (!base)
		return;
	const auto executable = std::string(base) + "pvz-relay-prototype.exe";
	const auto config = Sexy::GetAppDataPath("relay-p2p.json");
	gRelayHostSecret = NewRelayToken();
	const char* args[] = {executable.c_str(), "--room-service", gRelayHostSecret.c_str(), config.c_str(), nullptr};
	const auto properties = SDL_CreateProperties();
	if (!properties)
		return;
	SDL_SetPointerProperty(properties, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, args);
	SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_APP);
	SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
	SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER, SDL_PROCESS_STDIO_NULL);
	SDL_SetBooleanProperty(properties, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);
	gRelayHost = SDL_CreateProcessWithProperties(properties);
	SDL_DestroyProperties(properties);
#endif
}

void RelayClient::StopHostService()
{
#ifdef _WIN32
	if (gRelayHost)
	{
		if (!SDL_WaitProcess(gRelayHost, false, nullptr))
		{
			if (auto* input = SDL_GetProcessInput(gRelayHost))
				SDL_WriteIO(input, "QUIT\n", 5);
			const auto deadline = SDL_GetTicks() + 500;
			while (SDL_GetTicks() < deadline && !SDL_WaitProcess(gRelayHost, false, nullptr))
				SDL_Delay(5);
			if (!SDL_WaitProcess(gRelayHost, false, nullptr))
			{
				if (SDL_KillProcess(gRelayHost, true))
					SDL_WaitProcess(gRelayHost, true, nullptr);
			}
		}
		SDL_DestroyProcess(gRelayHost);
		gRelayHost = nullptr;
	}
	gRelayHostSecret.clear();
#endif
}

bool RelayClient::RoomServiceAvailable()
{
#ifdef _WIN32
	if (gRelayHost && !SDL_WaitProcess(gRelayHost, false, nullptr))
		return true;
	const char* base = SDL_GetBasePath();
	std::error_code error;
	return base && std::filesystem::is_regular_file(Sexy::PathFromU8(std::string(base) + "pvz-relay-prototype.exe"), error);
#else
	return false;
#endif
}

bool RelayClient::CreateHosted(const RoomSettings& settings, std::string_view hostName,
	std::string& roomId, std::string& error)
{
	roomId.clear();
	error = "MISSING";
#ifdef _WIN32
	StartHostService();
	if (!gRelayHost)
		return false;
	const auto command = settings.crossNetwork
		? std::format("CREATEWAN 4 {} {}\n", EncodeRelayText(hostName), EncodeRoomSettings(settings))
		: std::format("CREATE 4 {}\n", EncodeRoomSettings(settings));
	if (auto response = RelayHostRequest(command, 1200))
	{
		if (response->starts_with("CREATED ") && IsRelayToken(std::string_view(*response).substr(8)))
		{
			roomId = response->substr(8);
			error.clear();
			return true;
		}
		if (response->starts_with("ERR "))
		{
			error = response->substr(4);
			return false;
		}
	}
	StopHostService();
#else
	(void)settings;
	(void)hostName;
#endif
	return false;
}

std::string RelayClient::LocalIdentity()
{
#if defined(_WIN32) || defined(PVZ_RELAY_ANDROID_P2P)
	if (Sexy::GetAppDataFolder().empty())
		return {};
	const auto path = Sexy::PathFromU8(Sexy::GetAppDataPath("relay-identity.txt"));
	const auto readIdentity = [&path]() -> std::string {
		std::ifstream file(path);
		std::string identity;
		if (file >> identity && identity.size() == 32 && IsRelayToken(identity))
			return identity;
		return {};
	};
	if (auto identity = readIdentity(); !identity.empty())
		return identity;
	std::error_code error;
	std::filesystem::create_directories(path.parent_path(), error);
	if (error)
		return {};
	const auto identity = NewRelayToken();
	auto temporary = path;
	temporary += "." + identity + ".tmp";
	{
		std::ofstream file(temporary, std::ios::trunc);
		file << identity << '\n';
		file.close();
		if (!file)
		{
			std::filesystem::remove(temporary, error);
			return {};
		}
	}
	std::filesystem::rename(temporary, path, error);
	if (!error)
		return identity;
	std::filesystem::remove(temporary, error);
	return readIdentity();
#else
	return {};
#endif
}

std::vector<RelayClient::RoomListing> RelayClient::DiscoverRooms(bool& publicUnavailable)
{
	std::vector<RoomListing> result;
#ifdef _WIN32
	static RelayDiscovery discovery;
	discovery.Poll(SDL_GetTicks());
	for (const auto& [_, entry] : discovery.rooms)
		result.push_back(entry.room);
#endif
#ifdef PVZ_RELAY_ANDROID_P2P
	static std::vector<RoomListing> publicRooms;
	std::string snapshot;
	if (PollRelayPublicRooms(snapshot, publicUnavailable))
	{
		publicRooms.clear();
		std::istringstream lines(snapshot);
		std::string line;
		while (std::getline(lines, line))
		{
			std::istringstream fields(line);
			RoomListing room;
			std::string name, host, extra;
			int locked = 0;
			if (!(fields >> room.id >> room.capacity >> room.occupied >> locked >> name >> host) ||
				(fields >> extra) || !IsRelayToken(room.id) || room.capacity < 2 || room.capacity > 4 ||
				room.occupied < 0 || room.occupied > room.capacity || locked < 0 || locked > 1)
				continue;
			const auto decodedName = DecodeRelayText(name, 192);
			const auto decodedHost = DecodeRelayText(host, 192);
			if (!decodedName || !decodedHost)
				continue;
			room.name = *decodedName;
			room.host = *decodedHost;
			room.locked = locked != 0;
			room.crossNetwork = true;
			publicRooms.push_back(std::move(room));
		}
	}
	if (publicUnavailable)
		publicRooms.clear();
	result = publicRooms;
#else
	publicUnavailable = false;
#endif
	return result;
}

std::unique_ptr<RelayClient> RelayClient::ConnectRoom(std::string_view address, int port,
	std::string_view roomId, std::string_view identity, int avatar, std::string_view name, std::string_view password,
	bool host, bool crossNetwork)
{
#if defined(_WIN32) || defined(PVZ_RELAY_ANDROID_P2P)
#ifdef _WIN32
	if (!host && crossNetwork)
		return nullptr;
	const auto& hostSecret = gRelayHostSecret;
#else
	if (host || !crossNetwork)
		return nullptr;
	const std::string hostSecret;
#endif
	if (!IsRelayToken(identity) || (!roomId.empty() && !IsRelayToken(roomId)) || avatar < 0 || avatar > 4 ||
		name.empty() || name.size() > 192 || password.size() > 128 ||
		(host && hostSecret.empty()) || ((host || crossNetwork) && roomId.empty()))
		return nullptr;
	auto state = std::make_unique<State>();
	state->expectedRoom = roomId.empty() ? "-" : std::string(roomId);
	state->needsRegistration = host && crossNetwork;
	state->publicPeer = !host && crossNetwork;
	state->room.crossNetwork = crossNetwork;
#ifdef PVZ_RELAY_ANDROID_P2P
	(void)address;
	(void)port;
	state->makeTransport = [connection = state.get()] {
		return MakeRelayP2pTransport(connection->expectedRoom, connection->joinedBefore);
	};
#else
	if (!state->OpenAddress(address, port))
		return nullptr;
#endif
	state->roomMode = true;
	state->createdAt = SDL_GetTicks();
	state->lastContact = state->createdAt;
	state->token = NewRelayToken();
	state->roomHello = host ? std::format("HOST 4 {} {} {} {} {} {}\n", state->expectedRoom, hostSecret,
		state->token, identity, avatar, EncodeRelayText(name)) :
		std::format("JOIN 4 {} {} {} {} {} {}\n", state->expectedRoom, state->token, identity, avatar,
			EncodeRelayText(name), EncodeRelayText(password));
	return std::unique_ptr<RelayClient>(new RelayClient(std::move(state)));
#else
	(void)address; (void)port; (void)roomId; (void)identity; (void)avatar; (void)name; (void)password; (void)host;
	(void)crossNetwork;
	return nullptr;
#endif
}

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
	if (!state->OpenAddress(host, port))
		return nullptr;
	state->seat = seatText[0] - '0';
	state->testKeys = testKeys;
	state->token = NewRelayToken();
	return std::unique_ptr<RelayClient>(new RelayClient(std::move(state)));
#else
	(void)endpoint;
	(void)testKeys;
	return nullptr;
#endif
}

RelayClient::Status RelayClient::PollJoin()
{
	mState->PollTransport(nullptr, SDL_GetTicks());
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
	if (mState->roomMode && mState->room.phase == 'P' && mState->paused)
		return Status::Paused;
	if (!mState->ready)
		return Status::WaitingForPlayer;
	return mState->paused || mState->manual ? Status::Paused : Status::Playing;
}

void RelayClient::Update(Board& board)
{
	auto& state = *mState;
	const auto now = SDL_GetTicks();
	state.PollTransport(&board, now);
	if (!state.joined || state.replayAfter)
		return;
	if (now >= state.nextPoll && !BlocksBattle() && board.mCurrentWave >= board.mNumWaves && !board.AreEnemyZombiesOnScreen() &&
		state.pending.empty() && state.clearSent != state.revision)
	{
		if (!state.Queue(state.BattleLine(std::format("CLEAR {}", state.revision)), now))
			return;
		state.clearSent = state.revision;
	}
	if (!state.waitingForSync && now >= state.nextPoll && state.Queue("SYNC\n", now))
	{
		state.waitingForSync = true;
		state.nextPoll = now + 50;
	}
}

void RelayClient::PollRoom(Board* board)
{
	auto& state = *mState;
	if (!state.roomMode || state.roomClosed || state.suspended)
		return;
	const auto now = SDL_GetTicks();
#ifdef _WIN32
	if (state.needsRegistration)
	{
		if (now < state.nextRegistrationPoll)
			return;
		state.nextRegistrationPoll = now + 200;
		const auto status = RelayHostRequest(std::format("WANSTATUS 4 {}\n", state.expectedRoom), 50);
		if (status && *status == "REGISTERED")
		{
			state.needsRegistration = false;
			state.createdAt = now;
		}
		else if (status && (*status == "PENDING" || *status == "UNAVAILABLE"))
		{
			state.lastContact = now;
			return;
		}
		else if (now - state.lastContact >= RelaySilenceMs || (status && status->starts_with("ERR ")))
		{
			state.roomClosed = true;
			state.room.phase = 'X';
			state.RoomError("SIGNAL");
			return;
		}
		else
			return;
	}
	if (state.pendingPort && !state.HasTransport() && now >= state.retryAt)
	{
		if (auto response = RelayHostRequest(std::format("PORT 4 {}\n", state.expectedRoom), 100);
			response && response->starts_with("PORT "))
		{
			unsigned short port = 0;
			const auto end = response->data() + response->size();
			const auto parsed = std::from_chars(response->data() + 5, end, port);
			if (parsed.ec == std::errc{} && parsed.ptr == end && port)
			{
				state.tcpPort = port;
				state.pendingPort = 0;
			}
		}
	}
#endif
	state.PollTransport(board, now);
	if (state.roomClosed)
		return;
	if (!state.hasRoomSnapshot && ((!state.joinedBefore && now - state.createdAt >= (state.publicPeer ? 12000 : 10000)) ||
		(state.disconnectedAt && now - state.disconnectedAt >= (state.room.phase == 'W' ? RelayLobbyResumeMs : RelayMatchResumeMs))))
	{
		state.Disconnect(now);
		state.roomClosed = true;
		state.room.phase = 'X';
		state.roomErrors.clear();
		if (state.departing.empty())
			state.RoomError(state.joinedBefore ? "DISCONNECTED" : state.publicPeer ? "WAN_TIMEOUT" : "TIMEOUT");
		return;
	}
	if (!state.joined || state.replayAfter || !state.departing.empty())
		return;
	if (now >= state.nextHeartbeat && now - state.lastContact >= RelayHeartbeatMs)
	{
		if (!state.Queue("PING\n", now))
			return;
		state.nextHeartbeat = now + RelayHeartbeatMs;
	}
	if (state.waitingForSync || now < state.nextPoll)
		return;
	if (board && !BlocksBattle() && board->mCurrentWave >= board->mNumWaves && !board->AreEnemyZombiesOnScreen() &&
		state.pending.empty() && state.clearSent != state.revision)
	{
		if (!state.Queue(state.BattleLine(std::format("CLEAR {}", state.revision)), now))
			return;
		state.clearSent = state.revision;
	}
	if (!state.Queue("SYNC\n", now))
		return;
	state.waitingForSync = true;
	state.nextPoll = now + (state.room.phase == 'P' ? 50 : 150);
}

void RelayClient::SuspendRoom()
{
	auto& state = *mState;
	if (state.publicPeer && !state.roomClosed && !state.suspended)
	{
		state.suspended = true;
		state.Disconnect(SDL_GetTicks());
	}
}

void RelayClient::ResumeRoom()
{
	auto& state = *mState;
	if (state.suspended)
	{
		state.suspended = false;
		const auto now = SDL_GetTicks();
		if (state.joinedBefore)
			state.foregroundAt = now;
		else
			state.createdAt = now;
		state.retryAt = now;
	}
}

bool RelayClient::IsRoom() const { return mState->roomMode; }
bool RelayClient::IsRoomConnected() const { return mState->roomMode && mState->hasRoomSnapshot; }
bool RelayClient::IsRoomClosed() const { return mState->roomMode && mState->roomClosed; }
const RelayClient::RoomInfo& RelayClient::GetRoom() const { return mState->room; }

std::string RelayClient::TakeRoomError()
{
	auto& errors = mState->roomErrors;
	if (errors.empty())
		return {};
	auto error = std::move(errors.front());
	errors.pop_front();
	return error;
}

void RelayClient::SendRoomCommand(std::string_view command)
{
	auto& state = *mState;
	if (!state.roomMode || state.roomClosed || command.empty() || command.size() >= 1024 ||
		command.find_first_of("\r\n") != std::string_view::npos)
		return;
	const bool departing = command == "LEAVE" || command == "CLOSE";
	if (departing)
	{
		if (!state.departing.empty())
			return;
		state.departing = command;
		if (!state.roomHelloQueued)
		{
			state.roomClosed = true;
			state.room.phase = 'X';
			return;
		}
	}
	// The room service reads JOIN before the next command on the same stream.
	if (!state.joined && !(departing && !state.joinedBefore && state.HasTransport()))
		return;
	if (!state.Queue(std::format("{}\n", command)))
	{
		const auto action = command.substr(0, command.find(' '));
		SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Relay room command %.*s was not queued.",
			static_cast<int>(action.size()), action.data());
		return;
	}
	state.nextPoll = 0;
}

void RelayClient::ChangeRoomAvatar(int avatar)
{
	auto& state = *mState;
	if (!state.roomMode || state.roomClosed || avatar < 0 || avatar > 4 || !state.departing.empty())
		return;
	state.roomAvatar = avatar;
	SendRoomCommand(std::format("AVATAR {}", avatar));
}

void RelayClient::ChangeRoomSettings(const RoomSettings& settings)
{
	if (mState->hasRoomSnapshot && mState->room.self == mState->room.host && settings.port != mState->room.port)
		mState->pendingPort = settings.port;
	SendRoomCommand(std::format("CONFIG {}", EncodeRoomSettings(settings)));
}

void RelayClient::ResetRoomMatch()
{
	if (mState->roomMode)
		mState->ClearMatch();
}

bool RelayClient::BlocksBattle() const
{
	return (mState->roomMode && (mState->room.phase != 'P' || !mState->hasRoomSnapshot || !mState->departing.empty())) ||
		!mState->ready || mState->replayAfter || mState->paused || mState->manual || mState->match != 'R';
}

bool RelayClient::ReportBreach(Board& board, Zombie& zombie)
{
	const auto zombieId = board.ZombieGetID(&zombie);
	if (IsTransferring(zombieId))
		return true;
	if (mState->match != 'R')
		return true;
	const auto id = mState->nextRequest++;
	auto line = mState->BattleLine(std::format("BREACH {} {} {} {} {} {}", id, static_cast<int>(zombie.mZombieType),
		zombie.mRow, std::max(zombie.mBodyHealth, 1), std::max(zombie.mHelmHealth, 0), std::max(zombie.mChilledCounter, 0)));
	const auto request = mState->pending.emplace(id, State::Request{std::move(line), zombieId, 0}).first;
	if (mState->joined && !mState->replayAfter)
		mState->Queue(request->second.line);
	return true;
}

bool RelayClient::IsTransferring(ZombieID id) const
{
	return std::any_of(mState->pending.begin(), mState->pending.end(),
		[id](const auto& item) { return item.second.zombie == id; });
}

void RelayClient::RecordMowerTriggered(int row)
{
	auto& state = *mState;
	if (!state.roomMode || state.room.phase != 'P' || row < 0 || row >= RelayMowerRowCount)
		return;
	const unsigned rowBit = 1U << row;
	if (state.localUsedMowerRows & rowBit)
		return;
	state.localUsedMowerRows |= rowBit;
	if (state.joined)
		state.QueueMowerReport();
}

void RelayClient::SetManualPause(bool held)
{
	if (mState->match != 'R' || mState->manual == held || (mState->roomMode && mState->room.phase != 'P'))
		return;
	mState->manual = held;
	if (mState->joined)
		mState->Queue(mState->BattleLine(held ? "PAUSE 1" : "PAUSE 0"));
}

std::span<const RelayClient::Teammate> RelayClient::Teammates() const
{
	return mState->teammates;
}

bool RelayClient::CanGiftSun(const Board& board, int seat) const
{
	return mState->ready && !mState->replayAfter && mState->match == 'R' && (!mState->roomMode || (mState->room.phase == 'P' && mState->departing.empty())) &&
		board.mSunMoney - ReservedSun() >= SunGiftCost &&
		std::any_of(mState->teammates.begin(), mState->teammates.end(),
			[seat](const Teammate& teammate) { return teammate.seat == seat && teammate.online; });
}

bool RelayClient::GiftSun(Board& board, int seat)
{
	if (!CanGiftSun(board, seat))
		return false;
	const auto id = mState->nextRequest++;
	auto line = mState->BattleLine(std::format("GIFT {} {}", id, seat));
	const auto request = mState->pending.emplace(id, State::Request{std::move(line), std::nullopt, SunGiftCost}).first;
	mState->Queue(request->second.line);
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
	const auto shortcut = std::find(GiftShortcutKeys.begin(), GiftShortcutKeys.end(), key);
	if (shortcut != GiftShortcutKeys.end())
	{
		const auto index = static_cast<size_t>(shortcut - GiftShortcutKeys.begin());
		if (index < mState->teammates.size())
			GiftSun(board, mState->teammates[index].seat);
		return true;
	}
	if (key != KEYCODE_F11 || !mState->testKeys)
		return false;
	if (!BlocksBattle())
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
