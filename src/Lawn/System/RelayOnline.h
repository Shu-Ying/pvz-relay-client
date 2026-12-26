#pragma once

#include "RelayCloudSaveJson.h"
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

class RelayTransport;

namespace RelayOnline
{
int ProtocolVersion() noexcept;
#if defined(_WIN32) && defined(PVZ_RELAY_ONLINE)
std::unique_ptr<RelayTransport> CoinReplayForTest(std::size_t split, unsigned char scenario);
#endif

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
	enum class Operation : std::uint8_t { Health = 0, Rooms = 1, LocalNetwork = 2, Status = 3, HealthWithCloud = 4 };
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
	bool requiresPassword = false, spectateEnabled = false, cloudSaveEnabled = false, profileSyncEnabled = false, qqAvatarEnabled = false;
	bool speedrunLeaderboardEnabled = false;
};

// Last successful v36 op-4 probe for this exact endpoint. Only the public
// image capability can be true for a manually configured server.
struct Capabilities
{
	bool cloud = false, profile = false, avatar = false, leaderboard = false;
};
Capabilities CapabilitiesFor(const Server& server);

struct Announcement
{
	int schemaVersion = 0;
	std::string id;
	std::string level; // "info" or "warn"
	bool active = false;
	std::string text;
	std::int64_t expiresAt = 0;

	bool IsActiveAt(std::int64_t unixNow) const
	{
		return schemaVersion == 1 && active && !id.empty() && !text.empty() &&
			(expiresAt == 0 || unixNow < expiresAt);
	}
};

class AnnounceQuery
{
public:
	explicit AnnounceQuery(std::string_view url = "https://pvz.diuse.work/announce.json");
	~AnnounceQuery();
	// Returns true when finished (success or error). On error/invalid JSON, out is cleared.
	bool Poll(std::optional<Announcement>& out);

private:
	struct State;
	std::unique_ptr<State> mState;
};

std::string LoadDismissedAnnounceId();
void SaveDismissedAnnounceId(std::string_view id);

class CloudAuthQuery
{
public:
	CloudAuthQuery(const Server& server, std::string_view key);
	~CloudAuthQuery();
	bool Poll(RelayCloudSave::AuthResult& out);

private:
	struct State;
	std::unique_ptr<State> mState;
};

class ProfileSyncQuery
{
public:
	ProfileSyncQuery(const Server& server, std::string_view key, const RelayCloudSave::ProfilePayload& payload);
	~ProfileSyncQuery();
	bool Poll(RelayCloudSave::ProfileSyncResult& out);

private:
	struct State;
	std::unique_ptr<State> mState;
};

void EnsureCloudSettingsLoaded();
const std::string& CloudClientUid();
const std::string& CloudSaveKey();
bool HasCloudSaveKey();
bool SetCloudSaveKey(std::string_view key);
bool GetProfileSyncMeta(std::int64_t& outSyncAt, std::uint64_t& outRevision);
bool SetProfileSyncMeta(std::int64_t syncAt, std::uint64_t revision);
const std::optional<RelayCloudSave::AuthResult>& CachedCloudAuth();
void SetCachedCloudAuth(const RelayCloudSave::AuthResult& result);
void ClearCachedCloudAuth();
bool IsCloudSaveKeyInvalid();
const std::string& CloudSaveKeyInvalidError();
void MarkCloudSaveKeyInvalid(std::string_view error);
void ClearCloudSaveKeyInvalid();

class Probe
{
public:
	explicit Probe(const Server& server);
	bool Poll(Health& out);

private:
	Query mQuery;
};

std::unique_ptr<RelayTransport> MakeTransport(const Server& server,
	const RelayCloudSave::CreateOptions& cloud = {});
}
