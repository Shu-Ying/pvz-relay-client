#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#endif

#include "RelayClient.h"
#include "RelayOnline.h"
#include "RelayTransport.h"
#include "RelaySpectatorView.h"
#include "../Board.h"
#include "../Zombie.h"
#include "../../GameConstants.h"
#include "Common.h"
#include "FileSystem.h"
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
constexpr size_t SpectatorPacketLimit = 1200;
constexpr size_t SpectatorFragmentBytes = 1177;
constexpr size_t SpectatorFragmentLimit = 28;
constexpr uint64_t SpectatorSecondNs = 1'000'000'000;
constexpr size_t SpectatorUploadHeader = 23;
constexpr size_t SpectatorLanRate = 400 * 1024;
constexpr uint64_t SpectatorStatsMs = 5000;
constexpr size_t OnlineSpectatorHeader = 18;
constexpr size_t OnlineSpectatorPayloadLimit = 32956;

void AppendSpectatorNumber(std::string& packet, uint32_t value)
{
	for (unsigned shift = 0; shift < 32; shift += 8)
		packet.push_back(static_cast<char>((value >> shift) & 0xff));
}

uint32_t SpectatorNumber(const char* bytes)
{
	uint32_t value = 0;
	for (unsigned i = 0; i < 4; ++i)
		value |= static_cast<uint32_t>(static_cast<unsigned char>(bytes[i])) << (8 * i);
	return value;
}
constexpr uint64_t RelayHeartbeatMs = 2000;
constexpr uint64_t RelaySilenceMs = 6000;
constexpr uint64_t RelayOnlineAdmissionMs = 17000;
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

std::string EncodeOnlineRoomSettings(const RelayClient::RoomSettings& settings)
{
	return std::format("{} {} {} {}", settings.capacity, settings.difficulty,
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
	struct Kill
	{
		uint64_t sequence;
		ZombieType kind;
	};

	using DeliveryId = std::pair<int, uint64_t>;
	struct Delivery
	{
		DeliveryId id;
		int kind = 0, row = 0, body = 0, helmet = 0, chill = 0, freezeMeterBp = 0, freezeImmune = 0;
		int sun = 0;
	};

	std::map<uint64_t, Request> pending;
	std::deque<Kill> pendingKills;
	uint64_t nextKillSequence = 1;
	// Prefix of pendingKills sent on the current connection and awaiting acknowledgment.
	size_t sentKills = 0;
	std::set<uint64_t> acceptedGifts;
	std::set<uint64_t> pendingGiftRefunds;
	std::map<uint64_t, bool> debitedGifts;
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
	bool onlineHelloQueued = false, onlineCreateStarted = false;
	bool suspended = false;
	int pendingPort = 0;
	std::optional<int> roomAvatar;
	std::string roomHello, expectedRoom, departing;
	std::deque<std::string> roomErrors;
	RoomInfo room;
	int initialMatchPlayers = 0;
	std::vector<RoomMember> memberUpdates;
	struct OnlineSpectatorRequest
	{
		uint64_t match = 0;
		uint8_t seat = 0;
		uint32_t generation = 0;
		bool operator==(const OnlineSpectatorRequest&) const = default;
	} onlineSpectatorRequest;
	bool onlineSpectatorDisabled = false;
	struct Spectator
	{
		std::string token, upload, latest, displayName;
		std::optional<RelaySpectatorView::Snapshot> display;
		std::array<std::string, SpectatorFragmentLimit> fragments;
		uint64_t requestedAt = 0, lastFrameAt = 0, member = 0;
		uint64_t nextQuery = 0, nextHeartbeat = 0, nextCaptureNs = 0, refillNs = 0, statsSince = 0;
		uint64_t onlineLastCaptureNs = 0;
		uint32_t generation = 1, uploadFrame = 0, incomingFrame = 0;
		size_t uploadOffset = 0, received = 0, fragmentCount = 0;
		int target = 0;
		bool demand = false;
		double sendCredit = 0, encodedMean = 0, backoff = 1;
		size_t sampled = 0, sent = 0, completed = 0, replaced = 0, congestionDrops = 0;
		size_t encodedBytes = 0, encodedPeak = 0, receivedBytes = 0, receivedPeak = 0, uploadBytes = 0;
	} spectator;

	void ClearSpectator()
	{
		StopOnlineSpectator();
		const auto generation = spectator.generation;
		const auto uploadFrame = spectator.uploadFrame;
		spectator = {};
		spectator.generation = generation + 1;
		spectator.uploadFrame = uploadFrame;
	}

	void ResetSpectatorFragments()
	{
		spectator.incomingFrame = 0;
		spectator.fragmentCount = spectator.received = 0;
		spectator.fragments = {};
	}

	void RequestSpectatorTarget(int target, uint64_t member, uint64_t now)
	{
		spectator.target = target;
		spectator.member = member;
		++spectator.generation;
		spectator.requestedAt = now;
		spectator.lastFrameAt = 0;
		spectator.nextQuery = 0;
		ResetSpectatorFragments();
		if (!target)
		{
			spectator.display.reset();
			spectator.displayName.clear();
		}
	}

	auto SpectatorMember() const
	{
		return std::find_if(room.members.begin(), room.members.end(), [this](const RoomMember& member) {
			return member.seat == spectator.target && member.id == spectator.member;
		});
	}

	void UpdateSpectatorSubscription(uint64_t now)
	{
		if (IsOnlineRoom() || !joined || !hasRoomSnapshot || room.phase != 'P' || !transport || now < spectator.nextQuery)
			return;
		const auto target = SpectatorMember();
		const int seatToWatch = target != room.members.end() ? target->seat : 0;
		const auto query = std::format("SPECTATE 4 {} {} {}\n", room.match, seatToWatch, spectator.generation);
		if (transport->SendCapacity() >= query.size() + 4096 &&
			transport->TrySend(query) == RelayTransport::SendResult::Queued)
			spectator.nextQuery = now + 350;
	}

	void ReadSpectatorDatagram(std::span<const char> packet, uint64_t now)
	{
		constexpr size_t header = 12;
		if (packet.size() <= header || packet.size() > header + SpectatorFragmentBytes || packet[0] != 3 ||
			packet[1] != spectator.target || SpectatorNumber(packet.data() + 2) != spectator.generation)
			return;
		const uint32_t frame = SpectatorNumber(packet.data() + 6);
		const auto index = static_cast<unsigned char>(packet[10]);
		const auto count = static_cast<unsigned char>(packet[11]);
		if (!frame || frame < spectator.incomingFrame || count < 1 || count > SpectatorFragmentLimit ||
			index >= count || (index + 1 < count && packet.size() != header + SpectatorFragmentBytes))
			return;
		if (frame > spectator.incomingFrame)
		{
			ResetSpectatorFragments();
			spectator.incomingFrame = frame;
			spectator.fragmentCount = count;
		}
		if (spectator.fragmentCount != count || !spectator.fragments[index].empty())
			return;
		spectator.fragments[index].assign(packet.data() + header, packet.size() - header);
		if (++spectator.received != count)
			return;
		std::string data;
		for (size_t i = 0; i < count; ++i)
			data.append(spectator.fragments[i]);
		AcceptSpectatorFrame(data, now);
		spectator.fragments = {};
		spectator.fragmentCount = spectator.received = 0;
	}

	void AcceptSpectatorFrame(std::string_view data, uint64_t now)
	{
		RelaySpectatorView::Snapshot frameView;
		if (RelaySpectatorView::Decode(data, frameView))
		{
			++spectator.completed;
			spectator.receivedBytes += data.size();
			spectator.receivedPeak = std::max(spectator.receivedPeak, data.size());
			if (!spectator.lastFrameAt)
				SDL_Log("Relay spectator first frame: seat=%d bytes=%zu elapsed=%llu ms.",
					spectator.target, data.size(), static_cast<unsigned long long>(now - spectator.requestedAt));
			spectator.display = std::move(frameView);
			const auto member = SpectatorMember();
			spectator.displayName = member != room.members.end() ? member->name : "";
			spectator.lastFrameAt = now;
		}
	}

	void ReportSpectatorStats(uint64_t now, bool active)
	{
		auto& view = spectator;
		if (active && !view.statsSince)
			view.statsSince = now;
		if (active && now - view.statsSince < SpectatorStatsMs)
			return;
		if (active)
		{
			const auto seconds = (now - view.statsSince) / 1000.0;
			SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
				"Relay spectator link=%s sampled_fps=%.1f published_fps=%.1f received_fps=%.1f "
				"encoded_mean=%zu encoded_peak=%zu receive_mean=%zu receive_peak=%zu "
				"sent_bytes=%zu replaced=%zu congestion_drops=%zu",
				IsOnlineRoom() ? "websocket" : "lan", view.sampled / seconds, view.sent / seconds,
				view.completed / seconds, view.sampled ? view.encodedBytes / view.sampled : 0,
				view.encodedPeak, view.completed ? view.receivedBytes / view.completed : 0,
				view.receivedPeak, view.uploadBytes, view.replaced, view.congestionDrops);
		}
		view.statsSince = active ? now : 0;
		view.sampled = view.sent = view.completed = view.replaced = view.congestionDrops = 0;
		view.encodedBytes = view.encodedPeak = view.receivedBytes = view.receivedPeak = view.uploadBytes = 0;
	}

	void PublishSpectator(Board& board)
	{
		auto& view = spectator;
		const auto now = SDL_GetTicksNS();
		constexpr size_t burst = 8 * SpectatorPacketLimit;
		if (view.refillNs)
			view.sendCredit = std::min<double>(burst,
				view.sendCredit + (now - view.refillNs) * (static_cast<double>(SpectatorLanRate) / SpectatorSecondNs));
		view.refillNs = now;

		if (now >= view.nextCaptureNs)
		{
			auto frame = RelaySpectatorView::Capture(board);
			if (!frame.empty() && frame.size() <= SpectatorFragmentLimit * SpectatorFragmentBytes)
			{
				const auto cost = frame.size() + SpectatorUploadHeader *
					((frame.size() + SpectatorFragmentBytes - 1) / SpectatorFragmentBytes);
				view.encodedMean = view.encodedMean ? view.encodedMean * 0.8 + cost * 0.2 : cost;
				++view.sampled;
				view.encodedBytes += frame.size();
				view.encodedPeak = std::max(view.encodedPeak, frame.size());
				view.replaced += !view.latest.empty();
				view.latest = std::move(frame);
			}
			const auto goal = std::min(60.0,
				SpectatorLanRate / std::max(1.0, view.encodedMean)) * view.backoff;
			const auto interval = static_cast<uint64_t>(SpectatorSecondNs / goal) + 1;
			// Preserve fractional polling cadence, without trying to catch up after a stall.
			view.nextCaptureNs = std::max(view.nextCaptureNs + interval, now + (interval + 1) / 2);
		}

		for (size_t part = 0; part < 8; ++part)
		{
			if (view.upload.empty())
			{
				if (view.latest.empty() || view.sendCredit < std::min(view.latest.size(), SpectatorFragmentBytes) + SpectatorUploadHeader)
					break;
				view.upload.swap(view.latest);
				view.uploadOffset = 0;
				++view.uploadFrame;
			}
			const auto length = std::min(SpectatorFragmentBytes, view.upload.size() - view.uploadOffset);
			if (view.sendCredit < length + SpectatorUploadHeader)
				break;
			std::string packet(1, '\2');
			packet += view.token;
			AppendSpectatorNumber(packet, view.uploadFrame);
			packet.push_back(static_cast<char>(view.uploadOffset / SpectatorFragmentBytes));
			packet.push_back(static_cast<char>((view.upload.size() + SpectatorFragmentBytes - 1) / SpectatorFragmentBytes));
			packet.append(view.upload, view.uploadOffset, length);
			view.sendCredit -= packet.size();
			if (!transport->SendSpectator(packet))
			{
				++view.congestionDrops;
				view.backoff = std::max(0.25, view.backoff * 0.75);
				view.upload.clear();
				break;
			}
			view.uploadBytes += packet.size();
			view.uploadOffset += length;
			if (view.uploadOffset == view.upload.size())
			{
				++view.sent;
				view.backoff = std::min(1.0, view.backoff + 0.02);
				view.upload.clear();
				break;
			}
		}
	}

	void PollSpectator(Board& board, uint64_t now)
	{
		if (room.phase != 'P' || match != 'R' || !departing.empty() || roomClosed)
			return;
		if (!joined || !hasRoomSnapshot)
			return;
		const auto target = SpectatorMember();
		UpdateSpectatorSubscription(now);
		if (spectator.token.empty())
			return;
		if (now >= spectator.nextHeartbeat)
		{
			transport->SendSpectator(std::string(1, '\1') + spectator.token);
			spectator.nextHeartbeat = now + 500;
		}
		std::array<char, SpectatorPacketLimit + 1> buffer;
		for (size_t i = 0; i < 32; ++i)
		{
			const auto length = transport->PollSpectator(buffer);
			if (!length)
				break;
			if (target != room.members.end() && target->online)
				ReadSpectatorDatagram(std::span<const char>(buffer.data(), length), now);
		}
		if (spectator.demand)
			PublishSpectator(board);
		else
		{
			spectator.upload.clear();
			spectator.latest.clear();
			spectator.nextCaptureNs = spectator.refillNs = 0;
			spectator.sendCredit = spectator.encodedMean = 0;
			spectator.backoff = 1;
		}
		ReportSpectatorStats(now, spectator.demand || (target != room.members.end() && target->online));
	}

	void StopOnlineSpectator()
	{
		if (!onlineSpectatorRequest.match)
			return;
		if (transport)
			transport->UpdateOnlineSpectator(0, 0, 0);
		onlineSpectatorRequest = {};
		spectator.sendCredit = 0;
		spectator.refillNs = 0;
		ReportSpectatorStats(0, false);
	}

	void PublishOnlineSpectator(Board& board, const RelayTransport::SpectatorLimits& limits)
	{
		auto& view = spectator;
		const auto frameLimit = std::min(OnlineSpectatorPayloadLimit, limits.frameBytes);
		if (!limits.bytesPerSecond || !limits.framesPerSecond || !frameLimit)
		{
			view.sendCredit = 0;
			view.refillNs = 0;
			return;
		}
		const auto now = SDL_GetTicksNS();
		if (view.refillNs)
			view.sendCredit = std::min<double>(frameLimit,
				view.sendCredit + (now - view.refillNs) * (static_cast<double>(limits.bytesPerSecond) / SpectatorSecondNs));
		view.refillNs = now;
		const auto interval = (SpectatorSecondNs + limits.framesPerSecond - 1) / limits.framesPerSecond;
		// Reserve room for a maximum-size payload before encoding, then charge the actual bytes.
		if (view.sendCredit < frameLimit || (view.onlineLastCaptureNs && now - view.onlineLastCaptureNs < interval))
			return;
		view.onlineLastCaptureNs = now;
		++view.sampled;
		const auto frame = RelaySpectatorView::Capture(board);
		view.encodedBytes += frame.size();
		view.encodedPeak = std::max(view.encodedPeak, frame.size());
		if (frame.empty() || frame.size() > frameLimit || !transport->SendSpectator(frame))
		{
			++view.congestionDrops;
			return;
		}
		view.sendCredit -= frame.size();
		view.uploadBytes += frame.size();
		++view.sent;
	}

	void PollOnlineSpectator(Board* board, uint64_t now)
	{
		if (!board || !joined || !hasRoomSnapshot || !transport || roomClosed || !departing.empty() ||
			room.phase != 'P' || room.result != 'R' || match != 'R')
		{
			StopOnlineSpectator();
			return;
		}
		if (onlineSpectatorDisabled)
			return;
		const auto target = SpectatorMember();
		const auto watchedSeat = target != room.members.end() && target->online ? target->seat : 0;
		const OnlineSpectatorRequest request{room.match, static_cast<uint8_t>(watchedSeat), spectator.generation};
		if (request != onlineSpectatorRequest)
		{
			transport->UpdateOnlineSpectator(request.match, request.seat, request.generation);
			onlineSpectatorRequest = request;
		}
		std::array<char, OnlineSpectatorHeader + OnlineSpectatorPayloadLimit> buffer;
		const auto read = transport->PollOnlineSpectator(buffer);
		if (read.disabled)
		{
			onlineSpectatorDisabled = true;
			StopOnlineSpectator();
			return;
		}
		if (watchedSeat && read.size > OnlineSpectatorHeader && read.size <= buffer.size() && buffer[0] == 1 &&
			buffer[9] == watchedSeat && SpectatorNumber(buffer.data() + 10) == request.generation &&
			SpectatorNumber(buffer.data() + 14) != 0)
		{
			const auto frameMatch = SpectatorNumber(buffer.data() + 1) |
				(static_cast<uint64_t>(SpectatorNumber(buffer.data() + 5)) << 32);
			if (frameMatch == request.match)
				AcceptSpectatorFrame(std::string_view(buffer.data() + OnlineSpectatorHeader, read.size - OnlineSpectatorHeader), now);
		}
		const auto limits = transport->GetOnlineSpectatorLimits();
		PublishOnlineSpectator(*board, limits);
		ReportSpectatorStats(now, limits.bytesPerSecond || watchedSeat);
	}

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
		ClearSpectator();
		initialMatchPlayers = 0;
		pending.clear();
		pendingKills.clear();
		nextKillSequence = 1;
		sentKills = 0;
		acceptedGifts.clear();
		pendingGiftRefunds.clear();
		debitedGifts.clear();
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

	bool IsOnlineRoom() const { return !room.serverAddress.empty(); }

	static std::unique_ptr<State> OpenOnline(RelayOnline::Server server, std::string_view roomId)
	{
		auto state = std::make_unique<State>();
		state->expectedRoom = roomId;
		state->roomMode = true;
		state->room.crossNetwork = true;
		state->room.port = 0;
		state->room.serverAddress = server.address;
		state->createdAt = state->lastContact = SDL_GetTicks();
		state->makeTransport = [server = std::move(server)] { return RelayOnline::MakeTransport(server); };
		return state;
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
			onlineCreateStarted |= transport->CreateMayHaveReachedServer();
			transport.reset();
		}
		joined = ready = paused = waitingForSync = false;
		onlineHelloQueued = false;
		onlineSpectatorRequest = {};
		onlineSpectatorDisabled = false;
		spectator.token.clear();
		spectator.upload.clear();
		spectator.latest.clear();
		spectator.demand = false;
		spectator.sendCredit = 0;
		spectator.refillNs = spectator.nextCaptureNs = 0;
		ReportSpectatorStats(now, false);
		spectator.nextQuery = spectator.nextHeartbeat = 0;
		spectator.lastFrameAt = 0;
		++spectator.generation;
		ResetSpectatorFragments();
		hasRoomSnapshot = false;
		memberUpdates.clear();
		sentKills = 0;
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

	void FlushKills(uint64_t now)
	{
		if (pendingKills.empty() || !hasRoomSnapshot || !room.hasProgress || replayAfter ||
			room.phase != 'P' || room.result != 'R' || !departing.empty())
			return;
		while (sentKills < pendingKills.size())
		{
			const auto& kill = pendingKills[sentKills];
			const auto line = BattleLine(std::format("KILL {} {}", kill.sequence, static_cast<int>(kill.kind)));
			if (line.size() > transport->SendCapacity() || !Queue(line, now))
				return;
			++sentKills;
		}
	}

	void PollTransport(Board* board, uint64_t now)
	{
		if (roomClosed)
			return;
		if (board)
		{
			ApplyGiftDebits(*board);
			ApplyGiftRefunds(*board);
		}
		if (!HasTransport())
		{
			if (onlineCreateStarted && !joinedBefore)
			{
				roomClosed = true;
				room.phase = 'X';
				if (departing.empty())
					RoomError("CREATE_UNCERTAIN");
				return;
			}
			if (now < retryAt)
				return;
			if (!transport && makeTransport)
				transport = makeTransport();
			if (!transport || !transport->Start())
			{
				Disconnect(now);
				return;
			}
			if (!IsOnlineRoom())
			{
				auto hello = roomMode ? (joinedBefore ? std::format("RESUME 5 {} {}\n", expectedRoom, token) : roomHello) :
					std::format("{} 3 {} {}\n", joinedBefore ? "RESUME" : "JOIN", seat, token);
				if (roomMode && !joinedBefore && !departing.empty())
					hello += departing + '\n';
				if (!Queue(hello, now))
					return;
				roomHelloQueued = roomMode;
			}
			lastContact = now;
		}
		if (IsOnlineRoom() && !onlineHelloQueued)
		{
			// A cancelled JOIN may already have allocated a seat even if its reply was lost.
			const bool resumeToLeave = !departing.empty() && roomHelloQueued && !token.empty();
			const auto hello = joinedBefore || resumeToLeave
				? std::format("RESUME 5 {} {}\n", expectedRoom, token) : roomHello;
			// The worker may already have rejected the connection and buffered the error.
			if (transport->TrySend(hello) == RelayTransport::SendResult::Queued)
				onlineHelloQueued = roomHelloQueued = true;
		}
		const auto silence = roomMode ? RelaySilenceMs : 5000;
		if (!IsOnlineRoom() && now - lastContact >= silence)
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
		if (IsOnlineRoom() && joined && now - lastContact >= silence)
		{
			Disconnect(now);
			return;
		}
		ReplayPending(now);
		if (HasTransport())
			FlushKills(now);
	}

	bool HandleRoomLine(Board* board, const std::string& line, uint64_t now)
	{
		if (line.starts_with("ERR "))
		{
			const auto code = line == "ERR JOIN" && !joined ? "VERSION" : line.substr(4);
			waitingForSync = false;
			memberUpdates.clear();
			if (IsOnlineRoom() && (joinedBefore || !token.empty()) &&
				(code == "UNAVAILABLE" || code == "BUSY" || code == "TIMEOUT"))
			{
				Disconnect(now);
				return true;
			}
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
			std::string id = line.substr(7);
			std::string resumeToken;
			if (IsOnlineRoom())
			{
				std::istringstream fields(std::move(id));
				std::string extra;
				if (!(fields >> id >> resumeToken) || (fields >> extra) || !IsRelayToken(resumeToken))
					return false;
			}
			if (!IsRelayToken(id) || (expectedRoom != "-" && expectedRoom != id))
				return false;
			expectedRoom = std::move(id);
			if (IsOnlineRoom())
				token = std::move(resumeToken);
			const bool resuming = joinedBefore;
			if (resuming && !foregroundAt)
				foregroundAt = disconnectedAt;
			disconnectedAt = 0;
			roomHello.clear();
			joined = joinedBefore = true;
			nextPoll = 0;
			nextHeartbeat = now + RelayHeartbeatMs;
			if (room.phase == 'P' && localUsedMowerRows != 0 && !QueueMowerReport())
				return true;
			if (!departing.empty())
			{
				if (resuming || IsOnlineRoom())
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
		if (line.starts_with("SPECTATE "))
		{
			if (room.phase != 'P')
				return true;
			if (line == "SPECTATE - 0 0")
			{
				spectator.token.clear();
				spectator.upload.clear();
				spectator.latest.clear();
				spectator.demand = false;
				ReportSpectatorStats(now, false);
				transport->SetSpectatorPort(0);
				return true;
			}
			std::istringstream input(line.substr(9));
			std::string tokenText, linkLabel, extra;
			int demand = 0;
			unsigned short udpPort = 0;
			if (!(input >> tokenText >> demand >> udpPort) || tokenText.size() != 32 ||
				(demand != 0 && demand != 1) || !udpPort)
				return true;
			if ((input >> linkLabel) && (linkLabel != "lan" || (input >> extra)))
				return true;
			std::string tokenBytes;
			for (size_t i = 0; i < tokenText.size(); i += 2)
			{
				unsigned value = 0;
				const auto end = tokenText.data() + i + 2;
				const auto converted = std::from_chars(end - 2, end, value, 16);
				if (converted.ec != std::errc{} || converted.ptr != end)
					return true;
				tokenBytes.push_back(static_cast<char>(value));
			}
			if (spectator.token != tokenBytes)
			{
				spectator.nextHeartbeat = 0;
				spectator.upload.clear();
				spectator.latest.clear();
				spectator.sendCredit = spectator.encodedMean = 0;
				spectator.backoff = 1;
				spectator.refillNs = spectator.nextCaptureNs = 0;
				ReportSpectatorStats(now, false);
			}
			spectator.token = std::move(tokenBytes);
			spectator.demand = demand != 0;
			transport->SetSpectatorPort(udpPort);
			return true;
		}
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
				(IsOnlineRoom() ? update.port != 0 : update.port < 1 || update.port > 65535) ||
				(locked != 0 && locked != 1) ||
				update.self < 1 || update.self > update.capacity || update.host < 1 || update.host > update.capacity ||
				update.swapFrom < 0 || update.swapFrom > update.capacity || update.swapTo < 0 || update.swapTo > update.capacity ||
				std::any_of(memberUpdates.begin(), memberUpdates.end(), [&](const auto& member) { return member.seat > update.capacity; }))
				return false;
			input >> std::ws;
			if (!input.eof())
			{
				if (!(input >> update.usedMowerRows) || update.usedMowerRows >= (1U << RelayMowerRowCount))
					return false;
				input >> std::ws;
				if (!input.eof())
				{
					if (!(input >> update.level >> update.experience) || update.level < 1 || update.level > 5 ||
						update.experience < 0 || (update.level == 5 ? update.experience != 0 :
							update.experience >= 100 + (update.level - 1) * 50))
						return false;
					update.hasProgress = true;
				}
			}
			const auto nameText = DecodeRelayText(name, 192);
			const auto passwordText = DecodeRelayText(password, 128);
			if (!nameText || !passwordText)
				return false;
			update.locked = locked != 0;
			update.crossNetwork = room.crossNetwork;
			update.serverAddress = room.serverAddress;
			update.name = *nameText;
			update.password = *passwordText;
			update.members.swap(memberUpdates);
			if (update.match != room.match)
				ClearMatch();
			const auto previousTarget = SpectatorMember();
			const bool targetWasOnline = previousTarget != room.members.end() && previousTarget->online;
			seat = update.self;
			tcpPort = update.port;
			if (update.port == pendingPort)
				pendingPort = 0;
			room = std::move(update);
			if ((room.phase != 'P' || room.result != 'R') && (!spectator.token.empty() || spectator.target))
				ClearSpectator();
			if (room.phase == 'P')
			{
				if (!initialMatchPlayers)
					initialMatchPlayers = static_cast<int>(room.members.size());
				const auto newTarget = SpectatorMember();
				if (!targetWasOnline && newTarget != room.members.end() && newTarget->online)
					RequestSpectatorTarget(spectator.target, spectator.member, now);
			}
			if (IsOnlineRoom() && !hasRoomSnapshot)
			{
				const auto started = foregroundAt ? foregroundAt : disconnectedAt;
				const auto elapsed = now - (started ? started : createdAt);
				SDL_Log("Relay %s ready in %llu ms via WebSocket.", started ? "resume" : "join",
					static_cast<unsigned long long>(elapsed));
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
		if (line.starts_with("AUGMENT "))
		{
			std::istringstream input(line.substr(8));
			AugmentDraft draft;
			uint64_t match;
			int round, quality, picked, status;
			if (!(input >> match >> draft.member >> round >> quality >> picked >> draft.revision >> draft.refreshes >> status >> draft.selected) ||
				match != room.match || room.phase != 'C' || round != 1 || quality < 1 || quality > 3 || (picked != 0 && picked != 1) ||
				status < 0 || status > static_cast<int>(AugmentStatus::Empty) || room.augments.size() >= 4 ||
				std::none_of(room.members.begin(), room.members.end(), [&](const auto& member) { return member.id == draft.member; }) ||
				std::any_of(room.augments.begin(), room.augments.end(), [&](const auto& old) { return old.member == draft.member; }))
				return false;
			std::string candidate;
			while (input >> candidate)
			{
				if (draft.candidates.size() >= 3 || candidate.size() > 64 || candidate == "-" ||
					std::find(draft.candidates.begin(), draft.candidates.end(), candidate) != draft.candidates.end())
					return false;
				draft.candidates.push_back(candidate);
			}
			draft.status = static_cast<AugmentStatus>(status);
			if ((draft.status == AugmentStatus::Selected && std::find(draft.candidates.begin(), draft.candidates.end(), draft.selected) == draft.candidates.end()) ||
				(draft.status != AugmentStatus::Selected && draft.selected != "-"))
				return false;
			draft.picked = picked != 0;
			draft.quality = static_cast<RelayPerkQuality>(quality);
			room.augments.push_back(std::move(draft));
			return true;
		}
		return HandleLine(board, line);
	}
	void ApplyGiftDebits(Board& board)
	{
		for (const auto id : acceptedGifts)
		{
			const auto request = pending.find(id);
			board.mSunMoney -= request->second.reservedSun;
			debitedGifts.emplace(id, false);
			pending.erase(request);
		}
		acceptedGifts.clear();
	}

	void ApplyGiftRefunds(Board& board)
	{
		if (!joined || match != 'R' || (roomMode && room.phase != 'P'))
			return;
		for (auto it = pendingGiftRefunds.begin(); it != pendingGiftRefunds.end();)
		{
			const auto debit = debitedGifts.find(*it);
			if (debit == debitedGifts.end())
			{
				++it;
				continue;
			}
			if (!debit->second)
			{
				board.AddSunMoney(SunGiftCost);
				debit->second = true;
			}
			if (!Queue(BattleLine(std::format("ACKR {}", *it))))
				return;
			it = pendingGiftRefunds.erase(it);
		}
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
					zombie->mFreezeMeter = static_cast<float>(delivery.freezeMeterBp) / 10000.0f;
					zombie->mFreezeImmuneCounter = delivery.freezeImmune;
					zombie->mFreezeDecayDelayCounter = delivery.freezeMeterBp > 0 ? 300 : 0;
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
			if (match != 'R')
			{
				std::erase_if(pending, [](const auto& item) { return item.second.reservedSun != 0; });
				acceptedGifts.clear();
				pendingGiftRefunds.clear();
				debitedGifts.clear();
				spawnedSun.clear();
			}
			if (board && ready && !paused && !manual && match == 'R' && (!roomMode || room.phase == 'P'))
				ApplyDeliveries(*board);
			else
				deliveries.clear();
			return true;
		}
		if (roomMode && command == "KILLED")
		{
			uint64_t sequence;
			std::string extra;
			if (!(input >> sequence) || !sequence || (input >> extra))
				return false;
			if (sentKills && pendingKills.front().sequence == sequence)
			{
				pendingKills.pop_front();
				--sentKills;
			}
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
				if (command == "GIFTED" && request->second.reservedSun != 0)
				{
					acceptedGifts.insert(id);
					if (board)
					{
						ApplyGiftDebits(*board);
						ApplyGiftRefunds(*board);
					}
					return true;
				}
				if (board && command == "BREACHED" && request->second.zombie)
				{
					auto* zombie = board->ZombieTryToGet(*request->second.zombie);
					if (zombie && !zombie->mDead)
						zombie->DieNoLoot();
				}
				else if (command == "REJECT" && request->second.zombie)
				{
					SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Relay request %llu rejected.",
						static_cast<unsigned long long>(id));
				}
				if (!acceptedGifts.contains(id))
					pending.erase(request);
			}
			return true;
		}
		if (command == "REFUND")
		{
			uint64_t id;
			int amount;
			if (!(input >> id >> amount) || amount != SunGiftCost)
				return false;
			const auto request = pending.find(id);
			if (!debitedGifts.contains(id) && (request == pending.end() || !request->second.reservedSun))
				return true;
			pendingGiftRefunds.insert(id);
			if (board)
				ApplyGiftRefunds(*board);
			return true;
		}
		Delivery delivery{};
		if (command == "ZOMBIE" &&
			(input >> delivery.id.first >> delivery.id.second >> delivery.kind >> delivery.row >> delivery.body >> delivery.helmet >> delivery.chill) &&
			(delivery.kind == ZOMBIE_NORMAL || delivery.kind == ZOMBIE_TRAFFIC_CONE || delivery.kind == ZOMBIE_PAIL) &&
			delivery.row >= 0 && delivery.row < 5 && delivery.body > 0 && delivery.helmet >= 0 && delivery.chill >= 0)
		{
			if (input >> delivery.freezeMeterBp)
			{
				if (!(input >> delivery.freezeImmune) ||
					delivery.freezeMeterBp < 0 || delivery.freezeMeterBp > 10000 || delivery.freezeImmune < 0)
				{
					SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Relay rejected a request: %s", line.c_str());
					return false;
				}
			}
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
	const auto log = Sexy::GetAppDataPath("relay-network.log");
	gRelayHostSecret = NewRelayToken();
	const char* args[] = {executable.c_str(), "--room-service", gRelayHostSecret.c_str(), log.c_str(), nullptr};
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

bool RelayClient::CreateLan(const RoomSettings& settings,
	std::string& roomId, std::string& error)
{
	roomId.clear();
	error = "MISSING";
#ifdef _WIN32
	StartHostService();
	if (!gRelayHost)
		return false;
	const auto command = std::format("CREATE 4 {}\n", EncodeRoomSettings(settings));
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
#endif
	return false;
}

std::string RelayClient::LocalIdentity()
{
#if defined(_WIN32) || defined(PVZ_RELAY_ONLINE)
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

std::vector<RelayClient::RoomListing> RelayClient::DiscoverRooms(bool& publicUnavailable, std::string* publicError,
	bool includeOnline)
{
	std::vector<RoomListing> result;
#ifdef _WIN32
	static RelayDiscovery discovery;
	discovery.Poll(SDL_GetTicks());
	for (const auto& [_, entry] : discovery.rooms)
		result.push_back(entry.room);
#endif
	if (!includeOnline)
	{
		publicUnavailable = false;
		if (publicError)
			publicError->clear();
		return result;
	}
#ifdef PVZ_RELAY_ONLINE
	static std::optional<RelayOnline::Query> query;
	static std::vector<RoomListing> publicRooms;
	static std::string error;
	static uint64_t nextQuery = 0;
	static std::uint64_t selectionVersion = 0;
	const auto server = RelayOnline::Selected();
	if (selectionVersion != RelayOnline::SelectionVersion())
	{
		selectionVersion = RelayOnline::SelectionVersion();
		query.reset();
		publicRooms.clear();
		error.clear();
		nextQuery = 0;
	}
	const auto now = SDL_GetTicks();
	if (server.address.empty())
		error = "NO_SERVER";
	else if (!query && now >= nextQuery)
		query.emplace(server, RelayOnline::Query::Operation::Rooms);
	std::string snapshot;
	if (query && query->Poll(snapshot))
	{
		query.reset();
		nextQuery = now + 1000;
		publicRooms.clear();
		if (snapshot.starts_with("OK\n"))
		{
			error.clear();
			std::istringstream lines(snapshot.substr(3));
			for (std::string line; std::getline(lines, line);)
			{
				std::istringstream fields(std::move(line));
				RoomListing room;
				std::string name, host, extra;
				int locked = 0;
				if (!(fields >> room.id >> room.capacity >> room.occupied >> room.difficulty >> locked >> name >> host) ||
					(fields >> extra) || !IsRelayToken(room.id) || room.capacity < 2 || room.capacity > 4 ||
					room.occupied < 0 || room.occupied > room.capacity || room.difficulty < 0 || room.difficulty > 2 ||
					(locked != 0 && locked != 1))
					continue;
				auto decodedName = DecodeRelayText(name, 192);
				auto decodedHost = DecodeRelayText(host, 192);
				if (!decodedName || !decodedHost)
					continue;
				room.name = std::move(*decodedName);
				room.host = std::move(*decodedHost);
				room.address = server.address;
				room.locked = locked != 0;
				room.crossNetwork = true;
				publicRooms.push_back(std::move(room));
			}
		}
		else if (snapshot.starts_with("ERR ") && snapshot.ends_with('\n'))
			error = snapshot.substr(4, snapshot.size() - 5);
		else
			error = "INVALID_RESPONSE";
	}
	publicUnavailable = !error.empty();
	if (publicError)
		*publicError = error;
	result.insert(result.end(), publicRooms.begin(), publicRooms.end());
#else
	publicUnavailable = false;
	if (publicError)
		publicError->clear();
#endif
	return result;
}

std::unique_ptr<RelayClient> RelayClient::CreateOnline(const RoomSettings& settings, std::string_view identity,
	int avatar, std::string_view playerName)
{
#ifdef PVZ_RELAY_ONLINE
	auto server = RelayOnline::Selected();
	if (server.address.empty() || !IsRelayToken(identity) || avatar < 0 || avatar > 4 ||
		playerName.empty() || playerName.size() > 192 || settings.name.size() > 192 || settings.password.size() > 128 ||
		settings.capacity < 2 || settings.capacity > 4 || settings.difficulty < 0 || settings.difficulty > 2)
		return nullptr;
	auto state = State::OpenOnline(std::move(server), "-");
	state->roomHello = std::format("CREATE {} {} {} {}\n", EncodeOnlineRoomSettings(settings), identity, avatar,
		EncodeRelayText(playerName));
	return std::unique_ptr<RelayClient>(new RelayClient(std::move(state)));
#else
	(void)settings; (void)identity; (void)avatar; (void)playerName;
	return nullptr;
#endif
}

std::unique_ptr<RelayClient> RelayClient::ConnectRoom(std::string_view address, int port,
	std::string_view roomId, std::string_view identity, int avatar, std::string_view name, std::string_view password,
	bool host, bool crossNetwork)
{
#ifdef PVZ_RELAY_ONLINE
	if (!host && crossNetwork)
	{
		auto server = RelayOnline::Selected();
		if (server.address.empty() || server.address != address || !IsRelayToken(roomId) || !IsRelayToken(identity) ||
			avatar < 0 || avatar > 4 || name.empty() || name.size() > 192 || password.size() > 128)
			return nullptr;
		auto state = State::OpenOnline(std::move(server), roomId);
		state->token = NewRelayToken();
		state->roomHello = std::format("JOIN 5 {} {} {} {} {} {}\n", state->expectedRoom, state->token, identity, avatar,
			EncodeRelayText(name), EncodeRelayText(password));
		return std::unique_ptr<RelayClient>(new RelayClient(std::move(state)));
	}
#endif
#ifdef _WIN32
	const auto& hostSecret = gRelayHostSecret;
	if (crossNetwork || !IsRelayToken(identity) || (!roomId.empty() && !IsRelayToken(roomId)) ||
		avatar < 0 || avatar > 4 || name.empty() || name.size() > 192 || password.size() > 128 ||
		(host && (hostSecret.empty() || roomId.empty())))
		return nullptr;
	auto state = std::make_unique<State>();
	state->expectedRoom = roomId.empty() ? "-" : std::string(roomId);
	if (!state->OpenAddress(address, port))
		return nullptr;
	state->roomMode = true;
	state->createdAt = SDL_GetTicks();
	state->lastContact = state->createdAt;
	state->token = NewRelayToken();
	state->roomHello = host ? std::format("HOST 5 {} {} {} {} {} {}\n", state->expectedRoom, hostSecret,
		state->token, identity, avatar, EncodeRelayText(name)) :
		std::format("JOIN 5 {} {} {} {} {} {}\n", state->expectedRoom, state->token, identity, avatar,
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
		state.pending.empty() && state.pendingKills.empty() && state.clearSent != state.revision)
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
	if (state.IsOnlineRoom())
		state.PollOnlineSpectator(board, now);
	else if (board)
		state.PollSpectator(*board, now);
	if (state.roomClosed)
		return;
	const auto joinTimeout = state.IsOnlineRoom() ? RelayOnlineAdmissionMs : 10000;
	if (!state.hasRoomSnapshot && ((!state.joinedBefore && now - state.createdAt >= joinTimeout) ||
		(state.disconnectedAt && now - state.disconnectedAt >= (state.room.phase == 'W' ? RelayLobbyResumeMs : RelayMatchResumeMs))))
	{
		state.Disconnect(now);
		state.roomClosed = true;
		state.room.phase = 'X';
		state.roomErrors.clear();
		if (state.departing.empty())
		{
			if (state.joinedBefore)
				state.RoomError("DISCONNECTED");
			else if (state.onlineCreateStarted)
				state.RoomError("CREATE_UNCERTAIN");
			else
				state.RoomError("TIMEOUT");
		}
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
		state.pending.empty() && state.pendingKills.empty() && state.clearSent != state.revision)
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
	if (state.IsOnlineRoom() && !state.roomClosed && !state.suspended)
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
	if (state.IsOnlineRoom() && command == "CLOSE")
		command = "LEAVE";
	const bool departing = command == "LEAVE" || command == "CLOSE";
	if (departing)
	{
		if (!state.departing.empty())
			return;
		state.departing = command;
		state.StopOnlineSpectator();
		if (!state.roomHelloQueued)
		{
			state.roomClosed = true;
			state.room.phase = 'X';
			return;
		}
		if (state.IsOnlineRoom() && !state.joinedBefore)
			state.createdAt = SDL_GetTicks();
	}
	// The room service reads JOIN before the next command on the same stream.
	if (!state.joined && !(departing && !state.IsOnlineRoom() && !state.joinedBefore && state.HasTransport()))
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
	if (mState->IsOnlineRoom())
	{
		SendRoomCommand(std::format("CONFIG {}", EncodeOnlineRoomSettings(settings)));
		return;
	}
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
	const int freezeMeterBp = std::clamp(static_cast<int>(std::lround(zombie.mFreezeMeter * 10000.0f)), 0, 10000);
	const int freezeImmune = std::max(zombie.mFreezeImmuneCounter, 0);
	auto line = mState->BattleLine(std::format("BREACH {} {} {} {} {} {} {} {}", id, static_cast<int>(zombie.mZombieType),
		zombie.mRow, std::max(zombie.mBodyHealth, 1), std::max(zombie.mHelmHealth, 0), std::max(zombie.mChilledCounter, 0),
		freezeMeterBp, freezeImmune));
	const auto request = mState->pending.emplace(id, State::Request{std::move(line), zombieId, 0}).first;
	if (mState->joined && !mState->replayAfter)
		mState->Queue(request->second.line);
	return true;
}

void RelayClient::ReportKill(ZombieType type)
{
	auto& state = *mState;
	if (!state.room.hasProgress || state.room.phase != 'P' || state.room.result != 'R' ||
		state.match != 'R' || state.roomClosed || !state.departing.empty() ||
		type < ZOMBIE_NORMAL || type >= NUM_ZOMBIE_TYPES)
		return;
	state.pendingKills.push_back({state.nextKillSequence++, type});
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

bool RelayClient::HoldsManualPause() const
{
	return mState->manual;
}

void RelayClient::WatchTeammate(int seat)
{
	auto& state = *mState;
	if (state.room.phase != 'P' || state.match != 'R' || !state.departing.empty() ||
		seat == state.room.self)
		return;
	const auto member = std::find_if(state.room.members.begin(), state.room.members.end(),
		[seat](const RoomMember& member) { return member.seat == seat; });
	if (seat && member == state.room.members.end())
		return;
	const auto now = SDL_GetTicks();
	state.RequestSpectatorTarget(seat, seat ? member->id : 0, now);
	state.UpdateSpectatorSubscription(now);
}

int RelayClient::SpectatorTarget() const
{
	return mState->spectator.target;
}

int RelayClient::MatchPlayerCount() const
{
	return mState->initialMatchPlayers;
}

RelayClient::SpectatorStatus RelayClient::GetSpectatorStatus() const
{
	const auto& state = *mState;
	const auto& view = state.spectator;
	if (!view.target || state.room.phase != 'P' || state.match != 'R' || !state.departing.empty())
		return SpectatorStatus::Local;
	if (!state.hasRoomSnapshot)
		return SpectatorStatus::Reconnecting;
	if (state.onlineSpectatorDisabled)
		return SpectatorStatus::Disabled;
	const auto member = state.SpectatorMember();
	if (member == state.room.members.end())
		return SpectatorStatus::Left;
	if (!member->online)
		return SpectatorStatus::Reconnecting;
	const auto now = SDL_GetTicks();
	if (view.lastFrameAt && now - view.lastFrameAt < 3500)
		return SpectatorStatus::Watching;
	if (now - (view.lastFrameAt ? view.lastFrameAt : view.requestedAt) >= 5000)
		return SpectatorStatus::Unavailable;
	return SpectatorStatus::Waiting;
}

const RelaySpectatorView::Snapshot* RelayClient::SpectatorSnapshot() const
{
	const auto& view = mState->spectator;
	return GetSpectatorStatus() != SpectatorStatus::Local && view.display ? &*view.display : nullptr;
}

std::string_view RelayClient::SpectatorDisplayName() const
{
	return mState->spectator.displayName;
}

std::span<const RelayClient::Teammate> RelayClient::Teammates() const
{
	return mState->teammates;
}

bool RelayClient::CanGiftSun(const Board& board, int seat) const
{
	return !BlocksBattle() &&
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
