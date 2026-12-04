#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

class RelayTransport;

namespace RelayOnline
{
inline constexpr int ProtocolVersion = 18;

struct Server
{
	std::string address, password;
	bool allowInsecure = false;
	bool operator==(const Server&) const = default;
};

struct SavedServer
{
	std::string name;
	Server server;
};

bool Load(std::vector<SavedServer>& entries, std::string& error);
bool Save(std::string_view previousAddress, const SavedServer& entry, bool rememberPassword, std::string& error);
bool Remove(std::string_view address, std::string& error);
bool Normalize(std::string_view input, bool allowInsecure, std::string& output, std::string& error);
bool ParseInvite(std::string_view invite, bool allowInsecure, std::string& address, std::string& room,
	std::string& error);
std::string MakeInvite(std::string_view address, std::string_view room);

void Select(const Server& server);
Server Selected();
std::uint64_t SelectionVersion();

class Query
{
public:
	enum class Operation : std::uint8_t { Health, Rooms, LocalNetwork };
	Query(const Server& server, Operation operation);
	~Query();
	bool Poll(std::string& response);

private:
	struct State;
	std::unique_ptr<State> mState;
};

struct Health
{
	std::string error;
	int latencyMs = 0, protocolVersion = 0;
	bool requiresPassword = false, spectateEnabled = false;
};

class Probe
{
public:
	explicit Probe(const Server& server);
	bool Poll(Health& out);

private:
	Query mQuery;
};

std::unique_ptr<RelayTransport> MakeTransport(const Server& server);
}
