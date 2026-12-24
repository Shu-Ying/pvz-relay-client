// Run-RelayScoreSunTests.ps1 supplies the room service's actual P4 snapshots.
#include <winsock2.h>
#include "Lawn/System/RelayClient.h"
#include "FileSystem.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #x); std::exit(1); } } while (false)

namespace
{
using namespace std::chrono_literals;

// Exercise the production TCP line buffer and disconnect path without a game window.
struct RoomPeer
{
	SOCKET socket;
	std::unique_ptr<RelayClient> client;
	std::string requests;

	RoomPeer()
	{
		const SOCKET listener = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
		CHECK(listener != INVALID_SOCKET);
		sockaddr_in addr{};
		addr.sin_family = AF_INET;
		addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
		int len = sizeof(addr);
		CHECK(bind(listener, reinterpret_cast<sockaddr*>(&addr), len) == 0);
		CHECK(getsockname(listener, reinterpret_cast<sockaddr*>(&addr), &len) == 0);
		CHECK(listen(listener, 1) == 0);
		client = RelayClient::ConnectRoom("127.0.0.1", ntohs(addr.sin_port), "room-id", "test-id", 0, "Test", "");
		CHECK(client);
		client->PollRoom(nullptr);
		fd_set pending{};
		FD_SET(listener, &pending);
		timeval timeout{3, 0};
		CHECK(select(0, &pending, nullptr, nullptr, &timeout) == 1);
		socket = accept(listener, nullptr, nullptr);
		closesocket(listener);
		CHECK(socket != INVALID_SOCKET);
		u_long nonblocking = 1;
		CHECK(ioctlsocket(socket, FIONBIO, &nonblocking) == 0);
		WaitFor("JOIN 44 ");
	}

	~RoomPeer() { closesocket(socket); }

	void Send(std::string_view bytes)
	{
		while (!bytes.empty())
		{
			const int n = send(socket, bytes.data(), static_cast<int>(bytes.size()), 0);
			CHECK(n > 0);
			bytes.remove_prefix(n);
		}
	}

	void WaitFor(std::string_view expected)
	{
		const auto deadline = std::chrono::steady_clock::now() + 3s;
		while (std::chrono::steady_clock::now() < deadline)
		{
			client->PollRoom(nullptr);
			char buffer[2048];
			const int n = recv(socket, buffer, sizeof(buffer), 0);
			if (n == 0 || (n < 0 && WSAGetLastError() == WSAECONNRESET))
			{
				CHECK(expected.empty() && !client->IsRoomConnected());
				return;
			}
			if (n > 0)
				requests.append(buffer, n);
			else
				CHECK(WSAGetLastError() == WSAEWOULDBLOCK);
			if (!expected.empty() && requests.find(expected) != std::string::npos)
				return;
			std::this_thread::sleep_for(1ms);
		}
		std::fprintf(stderr, "Timed out waiting for %.*s\n", static_cast<int>(expected.size()), expected.data());
		CHECK(false);
	}
};

std::string Replace(std::string text, std::string_view from, std::string_view to)
{
	const auto pos = text.find(from);
	CHECK(pos != std::string::npos);
	return text.replace(pos, from.size(), to);
}

void Replay(const std::string& wire, int budget, std::string_view failure = {})
{
	RoomPeer peer;
	const auto start = wire.find("EXTENSIONS");
	CHECK(start != std::string::npos);
	peer.Send(wire.substr(0, start));
	peer.WaitFor("SYNC 0\n");
	peer.Send(wire.substr(start));
	if (!failure.empty())
	{
		peer.WaitFor("");
		std::ifstream log("relay-network.log");
		std::string last;
		for (std::string line; std::getline(log, line);)
			last = line;
		CHECK(last == failure);
		return;
	}
	const auto rev = std::stoull(wire.substr(wire.find("SYNC_REV ") + 9));
	CHECK(rev != 0);
	peer.WaitFor(std::format("SYNC RESULTS ANIM {}\n", rev));
	const auto& room = peer.client->GetRoom();
	CHECK(peer.client->IsRoomConnected() && !peer.client->IsRoomClosed());
	CHECK(room.phase == 'L' && room.match == 4 && room.hasStage && room.stage.index == 4);
	CHECK(room.stage.waveCount == 0 && room.stage.waves.empty());
	CHECK(room.openingSun == budget && room.hasStageSun && room.stageSunBalance == budget);
	CHECK(room.endlessRemainingMs == 150000);
	// The game sends this after LoadRelayRoomMatch finishes building the board.
	peer.client->SendRoomCommand(std::format("LOAD {}", room.match));
	peer.WaitFor("LOAD 4\n");
	CHECK(peer.client->IsRoomConnected());
}
}

int main()
{
	WSADATA data{};
	CHECK(WSAStartup(MAKEWORD(2, 2), &data) == 0);
	Sexy::SetAppDataFolder(".");
	std::string baseline;
	for (int budget : {4000, 4001, 4050, 200000})
	{
		std::string line, wire;
		while (std::getline(std::cin, line) && !line.starts_with("P4_WIRE ")) {}
		CHECK(line == std::format("P4_WIRE {}", budget));
		while (std::getline(std::cin, line) && line != "P4_END")
			wire += line + '\n';
		CHECK(line == "P4_END");
		Replay(wire, budget);
		if (budget == 4000)
			baseline = wire;
	}
	auto reject = [&](std::string_view token, std::string_view fields, std::string_view reason, bool race = false) {
		const std::string prefix = token == "STAGE_SUN" ? "STAGE_SUN 4 4000 0 0 0 0" : "OPENING_SUN 4 4000";
		const auto bad = std::format("{} {}", token, fields);
		auto wire = Replace(baseline, prefix, bad);
		if (race)
			wire = Replace(wire, "GAME_MODE 1", "GAME_MODE 0");
		Replay(wire, 0, std::format("token={} length={} phase=L match=4 syncRev=0 reason={}",
			token == "PRIVATE_TOKEN" ? "UNKNOWN" : token, bad.size(), reason));
	};
	reject("OPENING_SUN", "4 -1", "sun_out_of_range");
	reject("OPENING_SUN", "4 200001", "sun_out_of_range");
	reject("OPENING_SUN", "3 4050", "match_mismatch");
	reject("OPENING_SUN", "4 4050 private-password", "invalid_sun_fields");
	reject("OPENING_SUN", "4 4001", "sun_out_of_range", true);
	reject("STAGE_SUN", "4 200001 0 0 0 0", "sun_out_of_range");
	reject("STAGE_SUN", "4 -1 0 0 0 0", "sun_out_of_range");
	reject("STAGE_SUN", "3 4000 0 0 0 0", "match_mismatch");
	reject("STAGE_SUN", "4 4000 0 0 0 0 private-name", "invalid_sun_fields");
	reject("PRIVATE_TOKEN", "private-password", "invalid_room_line");
	WSACleanup();
	std::puts("P4 room snapshots, revision, LOAD, invalid budgets and redacted diagnostics passed.");
}
