#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

class RelayTransport;

namespace RelayOnline
{
inline constexpr int ProtocolVersion = 25;

enum class Source : std::uint8_t { Manual, Remote, Cached };

struct Server
{
	std::string address, password;
	bool allowInsecure = false;
	std::string wsAddress, id, name;
	Source source = Source::Manual;
	std::string_view WebSocketBase() const { return wsAddress.empty() ? address : wsAddress; }
	bool IsOfficial() const { return source != Source::Manual; }
	std::string_view Label() const { return !name.empty() ? name : id; }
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
std::string MakeInvite(const Server& server, std::string_view room);
bool ParseOfficialInvite(std::string_view invite, Server& server, std::string& room, std::string& error);
void RefreshDirectory();
void UpdateDirectory();
bool DirectoryPending();
std::uint64_t DirectoryVersion();
const std::vector<Server>& OfficialServers();
bool RefreshAfterRetired();

void Select(const Server& server);
Server Selected();
std::uint64_t SelectionVersion();

class Query
{
public:
	enum class Operation : std::uint8_t { Health, Rooms, LocalNetwork, Status };
	Query(const Server& server, Operation operation);
	explicit Query(const std::string& directoryCachePath);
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
