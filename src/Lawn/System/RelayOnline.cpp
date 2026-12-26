#include "RelayOnline.h"
#include "RelayTransport.h"
#include "../../PvzpLib/PvzpDebug.h"
#include <functional>

#include "Common.h"
#include "FileSystem.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <utility>

#ifdef PVZ_RELAY_ONLINE
#include "RelayCloudSave.h"
#include <SDL3/SDL.h>

extern "C"
{
	struct PvzCoopPeer;
	struct PvzRelayEndpoint
	{
		const char *address, *ws, *id, *name;
		std::uint8_t source;
	};
	std::uint32_t pvz_online_protocol_version();
	std::uint8_t pvz_online_capabilities(const PvzRelayEndpoint*, bool);
	PvzOnlineQuery* pvz_online_directory_open(const char* cachePath);
	bool pvz_online_take_retired();
	void pvz_online_set_cutover_logger(void (*logger)(const char*));
	void pvz_online_log_selection(const PvzRelayEndpoint*, bool);
	PvzCoopPeer* pvz_coop_open(const PvzRelayEndpoint*, bool, const char*, const char*, bool);
	void pvz_coop_close(PvzCoopPeer*);
	bool pvz_coop_status(const PvzCoopPeer*, std::uint64_t*);
	std::uint16_t pvz_coop_upload_spacing_ms(const PvzCoopPeer*, std::uint16_t*);
	bool pvz_coop_send(const PvzCoopPeer*, const unsigned char*, std::size_t);
	std::ptrdiff_t pvz_coop_poll(const PvzCoopPeer*, unsigned char*, std::size_t);
	PvzOnlinePeer* pvz_online_peer_open(const PvzRelayEndpoint* endpoint, const char* password, bool allowInsecure, const char* cachePath);
	void pvz_online_peer_free(PvzOnlinePeer* peer);
	bool pvz_online_peer_cancel_and_check_create(const PvzOnlinePeer* peer);
	std::ptrdiff_t pvz_online_peer_poll(PvzOnlinePeer* peer, unsigned char* buffer, std::size_t length);
	std::uint8_t pvz_online_peer_drain_state(const PvzOnlinePeer* peer);
#ifdef _WIN32
	PvzOnlinePeer* pvz_online_peer_coin_replay(std::size_t split, unsigned char scenario);
#endif
	bool pvz_online_peer_send(PvzOnlinePeer* peer, const unsigned char* bytes, std::size_t length);
	std::size_t pvz_online_peer_capacity(PvzOnlinePeer* peer);
	void pvz_online_spectate_update(PvzOnlinePeer* peer, std::uint64_t match, std::uint8_t seat,
		std::uint32_t generation, std::uint64_t epoch, std::uint64_t peerId);
	bool pvz_online_spectate_limits(PvzOnlinePeer* peer, std::uint64_t* bytesPerSecond,
		std::uint32_t* framesPerSecond, std::size_t* frameBytes, std::uint16_t* hint, std::uint16_t* spacing);
	bool pvz_online_spectate_send(PvzOnlinePeer* peer, const unsigned char* bytes, std::size_t length);
	std::ptrdiff_t pvz_online_spectate_poll(PvzOnlinePeer* peer, unsigned char* buffer, std::size_t length,
		std::uint64_t* epoch, std::uint64_t* peerId);
	bool pvz_online_sync_v2_send(PvzOnlinePeer* peer, const unsigned char* bytes, std::size_t length);
	std::ptrdiff_t pvz_online_sync_v2_poll(PvzOnlinePeer* peer, unsigned char* buffer, std::size_t length);
	bool pvz_online_sync_v2_take_req_iframe(PvzOnlinePeer* peer, std::uint8_t* seatOut, std::uint16_t* epochOut);
	bool pvz_online_sync_v2_subscribe(PvzOnlinePeer* peer, std::uint8_t targetSeat, std::uint8_t switchGen,
		std::uint16_t haveEpoch, std::uint32_t haveSeq, std::uint16_t flags);
	bool pvz_online_sync_v2_send_nack(PvzOnlinePeer* peer, std::uint8_t seatIndex, std::uint16_t epochId,
		std::uint32_t lastGoodSeq);
	std::ptrdiff_t pvz_online_servers_load(const char* path, unsigned char* buffer, std::size_t length);
	std::ptrdiff_t pvz_online_servers_save(const char* path, const char* previousAddress, const char* name,
		const char* address, const char* password, bool allowInsecure, bool rememberPassword,
		unsigned char* buffer, std::size_t length);
	std::ptrdiff_t pvz_online_servers_remove(const char* path, const char* address,
		unsigned char* buffer, std::size_t length);
	std::ptrdiff_t pvz_online_normalize(const char* input, bool allowInsecure, unsigned char* buffer, std::size_t length);
	std::ptrdiff_t pvz_online_parse_invite(const char* invite, bool allowInsecure, unsigned char* buffer, std::size_t length);
	std::ptrdiff_t pvz_online_make_invite(const char* address, const char* room, unsigned char* buffer, std::size_t length);
}
#endif

namespace RelayOnline
{
int ProtocolVersion() noexcept
{
#ifdef PVZ_RELAY_ONLINE
	return static_cast<int>(pvz_online_protocol_version());
#else
	return 0;
#endif
}

namespace
{
std::optional<Server> gSelected;
std::uint64_t gSelectionVersion = 0;
std::vector<Server> gOfficialServers;
std::unique_ptr<Query> gDirectoryQuery;
std::uint64_t gDirectoryVersion = 0;
bool gRetiredRefreshAttempted = false;
bool gCloudSettingsLoaded = false;
RelayCloudSave::Settings gCloudSettings;
std::optional<RelayCloudSave::AuthResult> gCachedCloudAuth;
std::string gCloudKeyInvalidError;
std::size_t gCloudKeyInvalidHash = 0;

bool ReadResponse(std::string_view response, std::string_view& value, std::string& error)
{
	if (response.starts_with("ERR ") && response.ends_with('\n'))
		error = response.substr(4, response.size() - 5);
	else if (response == "OK\n" || response.starts_with("OK ") || response.starts_with("OK\n"))
	{
		if (response.ends_with('\n'))
		{
			value = response == "OK\n" ? std::string_view{} : response.substr(3, response.size() - 4);
			error.clear();
			return true;
		}
		error = "INVALID_RESPONSE";
	}
	else
		error = "INVALID_RESPONSE";
	return false;
}

#ifdef PVZ_RELAY_ONLINE
extern "C" void RelayCutoverLog(const char* message)
{
	SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "%s", message);
}

void RegisterCutoverLogger()
{
	pvz_online_set_cutover_logger(RelayCutoverLog);
}

PvzRelayEndpoint EndpointInput(const Server& server)
{
	return {server.address.c_str(), server.wsAddress.c_str(), server.id.c_str(), server.name.c_str(),
		static_cast<std::uint8_t>(server.source)};
}

std::string ServersPath()
{
	return Sexy::GetAppDataFolder().empty() ? std::string{} : Sexy::GetAppDataPath("relay-servers.json");
}

template<class Command>
bool Invoke(Command command, std::string& output, std::string& error)
{
	std::string buffer(131072, '\0');
	const auto count = command(reinterpret_cast<unsigned char*>(buffer.data()), buffer.size());
	if (count <= 0 || static_cast<std::size_t>(count) > buffer.size())
	{
		error = "INVALID_RESPONSE";
		return false;
	}
	std::string_view value;
	if (!ReadResponse(std::string_view(buffer.data(), static_cast<std::size_t>(count)), value, error))
		return false;
	output = value;
	return true;
}

bool DecodeHex(std::string_view input, std::string& output)
{
	if (input == "-")
	{
		output.clear();
		return true;
	}
	if (input.empty() || input.size() % 2 != 0)
		return false;
	constexpr std::string_view digits = "0123456789abcdef";
	output.reserve(input.size() / 2);
	for (std::size_t i = 0; i < input.size(); i += 2)
	{
		const auto high = digits.find(input[i]);
		const auto low = digits.find(input[i + 1]);
		if (high == digits.npos || low == digits.npos || (high == 0 && low == 0))
			return false;
		output += static_cast<char>(high * 16 + low);
	}
	return true;
}

class OnlineCoopChannel final : public RelayCoop::Channel
{
public:
	explicit OnlineCoopChannel(PvzCoopPeer* peer) : mPeer(peer, pvz_coop_close) {}
	bool Active() const override
	{
		uint64_t generation = 0;
		return !mReceiveError && pvz_coop_status(mPeer.get(), &generation);
	}
	uint64_t Generation() const override
	{
		uint64_t generation = 0;
		return pvz_coop_status(mPeer.get(), &generation) ? generation : 0;
	}
	uint16_t UploadSpacingMs(uint16_t& serverMs) const override
	{
		return pvz_coop_upload_spacing_ms(mPeer.get(), &serverMs);
	}
	bool Send(std::string_view bytes) override
	{
		return pvz_coop_send(mPeer.get(), reinterpret_cast<const unsigned char*>(bytes.data()), bytes.size());
	}
	size_t Poll(std::span<char> bytes) override
	{
		const auto size = pvz_coop_poll(mPeer.get(), reinterpret_cast<unsigned char*>(bytes.data()), bytes.size());
		if (size < 0)
		{
			SDL_Log("Co-op receive error %td (capacity %zu), rebinding", size, bytes.size());
			mReceiveError = true;
			return 0;
		}
		return static_cast<size_t>(size);
	}

private:
	bool mReceiveError = false;
	std::unique_ptr<PvzCoopPeer, decltype(&pvz_coop_close)> mPeer;
};

class OnlineTransport final : public RelayTransport
{
public:
#ifdef _WIN32
	OnlineTransport(std::size_t split, unsigned char scenario) { mPeer.reset(pvz_online_peer_coin_replay(split, scenario)); }
#endif
	OnlineTransport(const Server& server, RelayCloudSave::CreateOptions cloud)
		: mServer(server), mCloud(std::move(cloud)) {}

	bool Start() override
	{
		mCreateStarted = false;
		const auto endpoint = EndpointInput(mServer);
		const std::string cachePath = Sexy::GetAppDataFolder().empty()
			? std::string{} : Sexy::GetAppDataPath("relay-config-cache");
		EnsureCloudSettingsLoaded();
		const std::string& uid = mCloud.clientUid.empty() ? gCloudSettings.clientUid : mCloud.clientUid;
		const char* uidPtr = uid.empty() ? nullptr : uid.c_str();
		const bool sendCreateCloud = !mStartedOnce;
		mStartedOnce = true;
		const char* keyPtr = sendCreateCloud && !mCloud.cloudSaveKey.empty() ? mCloud.cloudSaveKey.c_str() : nullptr;
		const std::uint8_t slot = sendCreateCloud ? mCloud.cloudSaveSlot : 0;
		const char* codePtr = sendCreateCloud && !mCloud.resumeCode.empty() ? mCloud.resumeCode.c_str() : nullptr;
		const auto caps = CapabilitiesFor(mServer);
		if ((keyPtr || codePtr || slot) && !caps.cloud)
			return false;
		const int useQq = mServer.IsOfficial() && caps.avatar && mCloud.useQqAvatar && !mCloud.avatarSaveKey.empty();
		const char* avatarKeyPtr = (useQq || caps.leaderboard) && !mCloud.avatarSaveKey.empty() ? mCloud.avatarSaveKey.c_str() : nullptr;
		mPeer.reset(pvz_online_create_room_ex(&endpoint, mServer.password.c_str(), mServer.allowInsecure,
			cachePath.empty() ? nullptr : cachePath.c_str(), uidPtr, keyPtr, slot, codePtr, mCloud.allowSpectate,
			useQq, avatarKeyPtr));
		return IsActive();
	}

	bool IsActive() const override { return mPeer != nullptr; }

	std::size_t Poll(std::span<char> buffer) override
	{
		if (!mPeer)
			return 0;
		const auto count = pvz_online_peer_poll(mPeer.get(), reinterpret_cast<unsigned char*>(buffer.data()), buffer.size());
		if (count < 0)
			Close();
		return count > 0 ? static_cast<std::size_t>(count) : 0;
	}

	bool IsDraining() const override { return mPeer && pvz_online_peer_drain_state(mPeer.get()) != 0; }
	bool HasBufferedReplies() const override { return mPeer && pvz_online_peer_drain_state(mPeer.get()) == 2; }

	std::size_t SendCapacity() const override { return mPeer ? pvz_online_peer_capacity(mPeer.get()) : 0; }

	std::unique_ptr<RelayCoop::Channel> OpenCoop(bool frame, std::string_view room, std::string_view ticket, unsigned short) override
	{
		const auto endpoint = EndpointInput(mServer);
		auto* peer = pvz_coop_open(&endpoint, mServer.allowInsecure,
			std::string(room).c_str(), std::string(ticket).c_str(), frame);
		return peer ? std::make_unique<OnlineCoopChannel>(peer) : nullptr;
	}

	SendResult TrySend(std::string_view bytes) override
	{
		if (!mPeer)
			return SendResult::Closed;
		return pvz_online_peer_send(mPeer.get(), reinterpret_cast<const unsigned char*>(bytes.data()), bytes.size())
			? SendResult::Queued : SendResult::Full;
	}

	void UpdateOnlineSpectator(std::uint64_t match, std::uint8_t seat, std::uint32_t generation,
		std::uint64_t epoch, std::uint64_t peerId) override
	{
		if (mPeer)
			pvz_online_spectate_update(mPeer.get(), match, seat, generation, epoch, peerId);
	}

	SpectatorLimits GetOnlineSpectatorLimits() const override
	{
		SpectatorLimits limits;
		if (mPeer && pvz_online_spectate_limits(mPeer.get(), &limits.bytesPerSecond,
			&limits.framesPerSecond, &limits.frameBytes, &limits.recommendedIntervalMs, &limits.effectiveSpacingMs))
			return limits;
		return {};
	}

	OnlineSpectatorRead PollOnlineSpectator(std::span<char> buffer) override
	{
		if (!mPeer)
			return {};
		OnlineSpectatorRead read;
		const auto count = pvz_online_spectate_poll(mPeer.get(), reinterpret_cast<unsigned char*>(buffer.data()),
			buffer.size(), &read.epoch, &read.peerId);
		read.disabled = count == -2;
		read.resetView = count == -3;
		read.size = count > 0 && static_cast<std::size_t>(count) <= buffer.size() ? static_cast<std::size_t>(count) : 0;
		return read;
	}

	bool SendSpectator(std::string_view frame) override
	{
		return mPeer && pvz_online_spectate_send(mPeer.get(), reinterpret_cast<const unsigned char*>(frame.data()),
			frame.size());
	}

	bool SendSyncV2(std::span<const std::uint8_t> packet) override
	{
		return mPeer && !packet.empty() && pvz_online_sync_v2_send(mPeer.get(), packet.data(), packet.size());
	}

	std::ptrdiff_t PollSyncV2(std::span<std::uint8_t> buffer) override
	{
		return mPeer ? pvz_online_sync_v2_poll(mPeer.get(), buffer.data(), buffer.size()) : 0;
	}

	bool TakeSyncV2ReqIframe(std::uint8_t& seatOut, std::uint16_t& epochOut) override
	{
		return mPeer && pvz_online_sync_v2_take_req_iframe(mPeer.get(), &seatOut, &epochOut);
	}

	bool SendSyncV2CursorSub(std::uint8_t targetSeat, std::uint8_t switchGen, std::uint16_t haveEpoch,
		std::uint32_t haveSeq, std::uint16_t flags) override
	{
		return mPeer && pvz_online_sync_v2_subscribe(mPeer.get(), targetSeat, switchGen, haveEpoch, haveSeq, flags);
	}

	bool SendSyncV2Nack(std::uint8_t seatIndex, std::uint16_t epochId, std::uint32_t lastGoodSeq) override
	{
		return mPeer && pvz_online_sync_v2_send_nack(mPeer.get(), seatIndex, epochId, lastGoodSeq);
	}

	bool SendLoadoutReady(std::string_view runId, std::size_t stageIndex, std::span<const std::int32_t> seeds,
		bool transmutationUsed, std::uint8_t baseSlots, std::int32_t bonusSlotIndex) override
	{
		if (!mPeer || runId.empty() || seeds.empty())
			return false;
		const std::string runStr(runId);
		return pvz_online_loadout_ready(mPeer.get(), runStr.c_str(), stageIndex, seeds.data(), seeds.size(),
			transmutationUsed, baseSlots, bonusSlotIndex);
	}

	bool SendCloudSaveRetry() override
	{
		return mPeer && pvz_online_cloud_save_retry(mPeer.get());
	}

	bool SendOnlineAvatar(int avatar, bool useQqAvatar, std::string_view avatarSaveKey) override
	{
		if (!mPeer || avatar < 0 || avatar > 4)
			return false;
		const auto caps = CapabilitiesFor(mServer);
		const int useQq = mServer.IsOfficial() && caps.avatar && useQqAvatar && !avatarSaveKey.empty();
		const std::string keyStr((useQq || caps.leaderboard) ? avatarSaveKey : std::string_view{});
		return pvz_online_peer_send_avatar(mPeer.get(), static_cast<std::uint8_t>(avatar),
			useQq, keyStr.empty() ? nullptr : keyStr.c_str());
	}

	void Close() override
	{
		if (mPeer)
		{
			mCreateStarted = pvz_online_peer_cancel_and_check_create(mPeer.get());
			mPeer.reset();
		}
	}

	bool CreateMayHaveReachedServer() const override { return mCreateStarted; }

private:
	Server mServer;
	RelayCloudSave::CreateOptions mCloud;
	std::unique_ptr<PvzOnlinePeer, decltype(&pvz_online_peer_free)> mPeer{nullptr, pvz_online_peer_free};
	bool mCreateStarted = false;
	bool mStartedOnce = false;
};
#endif
}

#if defined(_WIN32) && defined(PVZ_RELAY_ONLINE)
std::unique_ptr<RelayTransport> CoinReplayForTest(std::size_t split, unsigned char scenario)
{
	return std::make_unique<OnlineTransport>(split, scenario);
}
#endif

bool Load(std::vector<SavedServer>& entries, std::string& error)
{
#ifdef PVZ_RELAY_ONLINE
	const auto path = ServersPath();
	if (path.empty())
	{
		error = "CONFIG";
		return false;
	}
	std::string snapshot;
	if (!Invoke([&](auto* buffer, auto length) { return pvz_online_servers_load(path.c_str(), buffer, length); },
		snapshot, error))
		return false;
	std::vector<SavedServer> loaded;
	std::istringstream lines(std::move(snapshot));
	for (std::string line; std::getline(lines, line);)
	{
		std::istringstream fields(std::move(line));
		std::string name, address, password, extra;
		int allowInsecure = 0;
		SavedServer entry;
		if (!(fields >> name >> address >> allowInsecure >> password) || (fields >> extra) ||
			(allowInsecure != 0 && allowInsecure != 1) || !DecodeHex(name, entry.name) ||
			!DecodeHex(address, entry.server.address) || !DecodeHex(password, entry.server.password) ||
			entry.name.empty() || entry.server.address.empty())
		{
			error = "INVALID_RESPONSE";
			return false;
		}
		entry.server.allowInsecure = allowInsecure != 0;
		entry.server.name = entry.name;
		loaded.push_back(std::move(entry));
	}
	entries = std::move(loaded);
	return true;
#else
	(void)entries;
	error = "UNAVAILABLE";
	return false;
#endif
}

bool Save(std::string_view previousAddress, const SavedServer& entry, bool rememberPassword, std::string& error)
{
#ifdef PVZ_RELAY_ONLINE
	const auto path = ServersPath();
	if (path.empty())
	{
		error = "CONFIG";
		return false;
	}
	const std::string previous(previousAddress);
	std::string canonical;
	return Invoke([&](auto* buffer, auto length) {
		return pvz_online_servers_save(path.c_str(), previous.c_str(), entry.name.c_str(), entry.server.address.c_str(),
			entry.server.password.c_str(), entry.server.allowInsecure, rememberPassword, buffer, length);
	}, canonical, error);
#else
	(void)previousAddress; (void)entry; (void)rememberPassword;
	error = "UNAVAILABLE";
	return false;
#endif
}

bool Remove(std::string_view address, std::string& error)
{
#ifdef PVZ_RELAY_ONLINE
	const auto path = ServersPath();
	if (path.empty())
	{
		error = "CONFIG";
		return false;
	}
	const std::string input(address);
	std::string ignored;
	return Invoke([&](auto* buffer, auto length) {
		return pvz_online_servers_remove(path.c_str(), input.c_str(), buffer, length);
	}, ignored, error);
#else
	(void)address;
	error = "UNAVAILABLE";
	return false;
#endif
}

bool Normalize(std::string_view input, bool allowInsecure, std::string& output, std::string& error)
{
#ifdef PVZ_RELAY_ONLINE
	const std::string address(input);
	return Invoke([&](auto* buffer, auto length) {
		return pvz_online_normalize(address.c_str(), allowInsecure, buffer, length);
	}, output, error);
#else
	(void)input; (void)allowInsecure; (void)output;
	error = "UNAVAILABLE";
	return false;
#endif
}

bool ParseInvite(std::string_view invite, bool allowInsecure, std::string& address, std::string& room,
	std::string& error)
{
#ifdef PVZ_RELAY_ONLINE
	const std::string input(invite);
	std::string result;
	if (!Invoke([&](auto* buffer, auto length) {
		return pvz_online_parse_invite(input.c_str(), allowInsecure, buffer, length);
	}, result, error))
		return false;
	std::istringstream fields(std::move(result));
	std::string parsedAddress, parsedRoom, extra;
	if (!(fields >> parsedAddress >> parsedRoom) || (fields >> extra))
	{
		error = "INVALID_RESPONSE";
		return false;
	}
	address = std::move(parsedAddress);
	room = std::move(parsedRoom);
	return true;
#else
	(void)invite; (void)allowInsecure; (void)address; (void)room;
	error = "UNAVAILABLE";
	return false;
#endif
}

std::string MakeInvite(const Server& server, std::string_view room)
{
#ifdef PVZ_RELAY_ONLINE
	if (server.IsOfficial())
		return "pvz-relay://join?node=" + server.id + "&room=" + std::string(room);
	const std::string inputRoom(room);
	std::string invite, error;
	Invoke([&](auto* buffer, auto length) {
		return pvz_online_make_invite(server.address.c_str(), inputRoom.c_str(), buffer, length);
	}, invite, error);
	return invite;
#else
	(void)server; (void)room;
	return {};
#endif
}

void Select(const Server& server)
{
	if (!gSelected || *gSelected != server)
	{
		gSelected = server;
		++gSelectionVersion;
#ifdef PVZ_RELAY_ONLINE
		RegisterCutoverLogger();
		const auto endpoint = EndpointInput(server);
		if (!server.address.empty())
			pvz_online_log_selection(&endpoint, server.allowInsecure);
#endif
	}
}

Server Selected()
{
	if (!gSelected)
	{
		std::vector<SavedServer> entries;
		std::string error;
		if (Load(entries, error) && !entries.empty())
			Select(entries.front().server);
		else
			Select({});
	}
	return *gSelected;
}

std::uint64_t SelectionVersion() { return gSelectionVersion; }

struct Query::State
{
#ifdef PVZ_RELAY_ONLINE
	std::unique_ptr<PvzOnlineQuery, decltype(&pvz_online_query_free)> handle{nullptr, pvz_online_query_free};
	std::string buffer;
#endif
	bool finished = false, streaming = false;
};

Query::Query(const Server& server, Operation operation) : mState(std::make_unique<State>())
{
#ifdef PVZ_RELAY_ONLINE
	const auto endpoint = EndpointInput(server);
	mState->streaming = operation == Operation::Status;
	mState->handle.reset(pvz_online_query_open(&endpoint, server.password.c_str(), server.allowInsecure,
		static_cast<std::uint8_t>(operation)));
	if (mState->handle)
		mState->buffer.resize(operation == Operation::Rooms ? 1024 * 1024 : 256);
#else
	(void)server; (void)operation;
#endif
}

Query::Query(const std::string& directoryCachePath) : mState(std::make_unique<State>())
{
#ifdef PVZ_RELAY_ONLINE
	mState->handle.reset(pvz_online_directory_open(directoryCachePath.c_str()));
	mState->buffer.resize(128 * 1024);
#else
	(void)directoryCachePath;
#endif
}

Query::~Query() = default;

bool Query::Poll(std::string& response)
{
	if (mState->finished)
		return false;
#ifdef PVZ_RELAY_ONLINE
	if (mState->handle)
	{
		auto& buffer = mState->buffer;
		const auto count = pvz_online_query_poll(mState->handle.get(),
			reinterpret_cast<unsigned char*>(buffer.data()), buffer.size());
		if (count == 0)
			return false;
		if (count > 0 && static_cast<std::size_t>(count) <= buffer.size())
			response.assign(buffer.data(), static_cast<std::size_t>(count));
		else
			response = count == -1 ? "ERR UNAVAILABLE\n" : "ERR INVALID_RESPONSE\n";
		if (mState->streaming && count > 0)
			return true;
		mState->handle.reset();
	}
	else
#endif
		response = "ERR UNAVAILABLE\n";
	mState->finished = true;
	return true;
}

void RefreshDirectory()
{
	gRetiredRefreshAttempted = false;
#ifdef PVZ_RELAY_ONLINE
	RegisterCutoverLogger();
	if (!gDirectoryQuery)
		gDirectoryQuery = std::make_unique<Query>(Sexy::GetAppDataFolder().empty()
			? std::string{} : Sexy::GetAppDataPath("relay-official-servers-cache.json"));
#endif
}

void UpdateDirectory()
{
#ifdef PVZ_RELAY_ONLINE
	std::string response;
	if (!gDirectoryQuery || !gDirectoryQuery->Poll(response))
		return;
	gDirectoryQuery.reset();
	++gDirectoryVersion;
	gOfficialServers.clear();
	std::string_view value;
	std::string error;
	if (!ReadResponse(response, value, error))
		return;
	std::istringstream lines{std::string(value)};
	std::vector<Server> nodes;
	for (std::string line; std::getline(lines, line);)
	{
		std::istringstream fields(std::move(line));
		std::string name, extra;
		int source = 0;
		Server server;
		if (!(fields >> server.id >> name >> server.address >> server.wsAddress >> source) ||
			(fields >> extra) || (source != 1 && source != 2) || !DecodeHex(name, server.name))
			return;
		server.source = static_cast<Source>(source);
		server.allowInsecure = true;
		nodes.push_back(std::move(server));
	}
	gOfficialServers = std::move(nodes);
#endif
}

bool DirectoryPending() { return gDirectoryQuery != nullptr; }
std::uint64_t DirectoryVersion() { return gDirectoryVersion; }
const std::vector<Server>& OfficialServers() { return gOfficialServers; }

bool RefreshAfterRetired()
{
#ifdef PVZ_RELAY_ONLINE
	if (pvz_online_take_retired() && !gRetiredRefreshAttempted)
	{
		RefreshDirectory();
		gRetiredRefreshAttempted = true;
		return true;
	}
#endif
	return false;
}

bool ParseOfficialInvite(std::string_view invite, Server& server, std::string& room, std::string& error)
{
	while (!invite.empty() && (invite.front() == ' ' || invite.front() == '\t' || invite.front() == '\r' || invite.front() == '\n'))
		invite.remove_prefix(1);
	while (!invite.empty() && (invite.back() == ' ' || invite.back() == '\t' || invite.back() == '\r' || invite.back() == '\n'))
		invite.remove_suffix(1);
	constexpr std::string_view prefix = "pvz-relay://join?node=";
	if (!invite.starts_with(prefix))
		return false;
	invite.remove_prefix(prefix.size());
	const auto split = invite.find("&room=");
	const auto id = invite.substr(0, split);
	const auto found = std::ranges::find(gOfficialServers, id, &Server::id);
	if (split == invite.npos)
		error = "INVALID_INVITE";
	else if (found == gOfficialServers.end())
		error = DirectoryPending() ? "FETCHING_OFFICIAL_LIST" : "OFFICIAL_NODE_MISSING";
	else
	{
		const auto token = invite.substr(split + 6);
		if (token.empty() || token.size() > 128 || token.find_first_not_of(
			"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != token.npos)
			error = "INVALID_INVITE";
		else
		{
			server = *found;
			room = token;
			error.clear();
		}
	}
	return true;
}

Capabilities CapabilitiesFor(const Server& server)
{
#ifdef PVZ_RELAY_ONLINE
	const auto endpoint = EndpointInput(server);
	const auto bits = pvz_online_capabilities(&endpoint, server.allowInsecure);
	return {bool(bits & 1), bool(bits & 2), bool(bits & 4), bool(bits & 8)};
#else
	(void)server;
	return {};
#endif
}

Probe::Probe(const Server& server) : mQuery(server, Query::Operation::HealthWithCloud) {}

bool Probe::Poll(Health& out)
{
	std::string response;
	if (!mQuery.Poll(response))
		return false;
	out = {};
	std::string_view value;
	if (!ReadResponse(response, value, out.error))
		return true;
	std::istringstream fields{std::string(value)};
	std::string extra;
	int requiresPassword = 0, spectateEnabled = 0, cloudSaveEnabled = 0, profileSyncEnabled = 0, qqAvatarEnabled = 0;
	if (!(fields >> out.latencyMs >> out.protocolVersion >> requiresPassword >> spectateEnabled) ||
		out.latencyMs < 0 || out.protocolVersion < 0 || (requiresPassword != 0 && requiresPassword != 1) ||
		(spectateEnabled != 0 && spectateEnabled != 1))
	{
		out.error = "INVALID_RESPONSE";
		return true;
	}
	if (fields >> cloudSaveEnabled)
	{
		if (cloudSaveEnabled != 0 && cloudSaveEnabled != 1)
		{
			out.error = "INVALID_RESPONSE";
			return true;
		}
		out.cloudSaveEnabled = cloudSaveEnabled != 0;
		if (fields >> profileSyncEnabled)
		{
			if (profileSyncEnabled != 0 && profileSyncEnabled != 1)
			{
				out.error = "INVALID_RESPONSE";
				return true;
			}
			out.profileSyncEnabled = profileSyncEnabled != 0;
			if (fields >> qqAvatarEnabled)
			{
				if ((qqAvatarEnabled != 0 && qqAvatarEnabled != 1) ||
					((fields >> extra) && extra != "0" && extra != "1"))
				{
					out.error = "INVALID_RESPONSE";
					return true;
				}
				out.qqAvatarEnabled = qqAvatarEnabled != 0;
				out.speedrunLeaderboardEnabled = extra == "1";
				if (fields >> extra)
					out.error = "INVALID_RESPONSE";
			}
		}
	}
	out.requiresPassword = requiresPassword != 0;
	out.spectateEnabled = spectateEnabled != 0;
	return true;
}

namespace
{
	bool ParseAnnouncementJson(std::string_view jsonText, Announcement& out)
	{
		out = {};
		out.level = "info";
		bool hasSchema = false, hasId = false, hasActive = false, hasText = false;
		RelayCloudSave::Detail::JsonReader r(jsonText);
		const bool ok = r.Object([&](std::string_view key)
		{
			if (key == "schema_version") { hasSchema = true; return r.Int(out.schemaVersion); }
			if (key == "id") { hasId = true; return r.String(out.id); }
			if (key == "level") { return r.String(out.level); }
			if (key == "active") { hasActive = true; return r.Bool(out.active); }
			if (key == "text") { hasText = true; return r.String(out.text); }
			if (key == "expires_at") { return r.Int64(out.expiresAt); }
			return r.SkipValue();
		});
		return ok && r.Eof() && hasSchema && hasId && hasActive && hasText;
	}
}

struct AnnounceQuery::State
{
#ifdef PVZ_RELAY_ONLINE
	std::unique_ptr<PvzOnlineQuery, decltype(&pvz_online_query_free)> handle{nullptr, pvz_online_query_free};
#endif
};

AnnounceQuery::AnnounceQuery(std::string_view url) : mState(std::make_unique<State>())
{
#ifdef PVZ_RELAY_ONLINE
	const std::string urlStr(url);
	mState->handle.reset(pvz_online_announce_fetch_open(urlStr.c_str()));
#else
	(void)url;
#endif
}

AnnounceQuery::~AnnounceQuery() = default;

bool AnnounceQuery::Poll(std::optional<Announcement>& out)
{
#ifdef PVZ_RELAY_ONLINE
	if (!mState || !mState->handle)
	{
		out.reset();
		return true;
	}
	std::string buf(20480, '\0');
	const auto n = pvz_online_query_poll(mState->handle.get(),
		reinterpret_cast<unsigned char*>(buf.data()), buf.size());
	if (n == 0)
		return false;
	mState->handle.reset();
	out.reset();
	if (n < 0)
		return true;
	buf.resize(static_cast<std::size_t>(n));
	if (!buf.starts_with("OK\n"))
		return true;
	Announcement parsed;
	if (ParseAnnouncementJson(std::string_view(buf).substr(3), parsed))
		out = std::move(parsed);
	return true;
#else
	out.reset();
	return true;
#endif
}

std::string LoadDismissedAnnounceId()
{
	if (Sexy::GetAppDataFolder().empty())
		return {};
	std::ifstream in(Sexy::PathFromU8(Sexy::GetAppDataPath("relay-announce-pref.txt")));
	if (!in)
		return {};
	std::string line;
	while (std::getline(in, line))
	{
		if (!line.empty() && line.back() == '\r')
			line.pop_back();
		if (line.starts_with("dismissed_announce_id="))
			return line.substr(22);
	}
	return {};
}

void SaveDismissedAnnounceId(std::string_view id)
{
	if (Sexy::GetAppDataFolder().empty())
		return;
	const auto path = Sexy::PathFromU8(Sexy::GetAppDataPath("relay-announce-pref.txt"));
	std::error_code ec;
	std::filesystem::create_directories(path.parent_path(), ec);
	std::ofstream out(path, std::ios::binary | std::ios::trunc);
	if (out)
		out << "dismissed_announce_id=" << id << '\n';
}

#ifdef PVZ_RELAY_ONLINE
namespace
{
	// Shared by lobby, creation, resume and key dialogs on the UI thread.
	struct AuthRejection
	{
		std::string endpoint;
		std::size_t keyHash = 0;
		std::uint64_t until = 0;
		std::string error;
	};
	AuthRejection gRejectedAuth;
}
#endif

struct CloudAuthQuery::State
{
#ifdef PVZ_RELAY_ONLINE
	AuthRejection attempt;
	std::unique_ptr<PvzOnlineQuery, decltype(&pvz_online_query_free)> handle{nullptr, pvz_online_query_free};
	std::string buffer;
#endif
	bool finished = false;
};

CloudAuthQuery::CloudAuthQuery(const Server& server, std::string_view key) : mState(std::make_unique<State>())
{
#ifdef PVZ_RELAY_ONLINE
	if (!CapabilitiesFor(server).cloud)
	{
		mState->attempt.error = "CLOUD_SAVE_DISABLED";
		return;
	}
	const auto endpoint = EndpointInput(server);
	auto& attempt = mState->attempt;
	attempt.endpoint = server.WebSocketBase();
	attempt.keyHash = std::hash<std::string_view>{}(key);
	if (SDL_GetTicks() < gRejectedAuth.until && attempt.endpoint == gRejectedAuth.endpoint &&
		attempt.keyHash == gRejectedAuth.keyHash)
	{
		attempt.error = gRejectedAuth.error;
		return;
	}
	PvzpLogLn("[cloud] auth begin");
	const std::string keyStr(key);
	mState->handle.reset(pvz_online_cloud_auth_open(&endpoint, server.password.c_str(), server.allowInsecure,
		keyStr.empty() ? nullptr : keyStr.c_str()));
	if (mState->handle)
		mState->buffer.resize(256 * 1024);
#else
	(void)server; (void)key;
#endif
}

CloudAuthQuery::~CloudAuthQuery() = default;

bool CloudAuthQuery::Poll(RelayCloudSave::AuthResult& out)
{
	if (mState->finished)
		return false;
#ifdef PVZ_RELAY_ONLINE
	if (!mState->attempt.error.empty())
	{
		out = {};
		out.error = mState->attempt.error;
		mState->finished = true;
		return true;
	}
	if (mState->handle)
	{
		auto& buffer = mState->buffer;
		const auto count = pvz_online_query_poll(mState->handle.get(),
			reinterpret_cast<unsigned char*>(buffer.data()), buffer.size());
		if (count == 0)
			return false;
		out = {};
		if (count > 0 && static_cast<std::size_t>(count) <= buffer.size())
		{
			const std::string_view reply(buffer.data(), static_cast<std::size_t>(count));
			if (reply.starts_with("ERR "))
			{
				auto err = reply.substr(4);
				while (!err.empty() && (err.back() == '\r' || err.back() == '\n'))
					err.remove_suffix(1);
				out.valid = false;
				out.error = std::string(err);
			}
			else if (!RelayCloudSave::ParseAuthResult(reply, out))
			{
				out.valid = false;
				out.error = "INVALID_RESPONSE";
			}
		}
		else
		{
			out.valid = false;
			out.error = count == -1 ? "UNAVAILABLE" : "INVALID_RESPONSE";
		}
		if (!out.valid && (out.error == "CLOUD_SAVE_INVALID_KEY" || out.error == "CLOUD_SAVE_FORBIDDEN"))
		{
			gRejectedAuth = mState->attempt;
			gRejectedAuth.error = out.error;
			gRejectedAuth.until = SDL_GetTicks() + 30000;
			if (!gCloudSettings.cloudSaveKey.empty() &&
				mState->attempt.keyHash == std::hash<std::string_view>{}(gCloudSettings.cloudSaveKey))
			{
				gCloudKeyInvalidHash = mState->attempt.keyHash;
				gCloudKeyInvalidError = out.error;
			}
			PvzpLogLn("[cloud] auth rejected, cooldown=30s");
		}
		else if (out.valid)
		{
			if (!gCloudSettings.cloudSaveKey.empty() &&
				mState->attempt.keyHash == std::hash<std::string_view>{}(gCloudSettings.cloudSaveKey))
			{
				gCloudKeyInvalidHash = 0;
				gCloudKeyInvalidError.clear();
			}
			PvzpLogLn("[cloud] auth succeeded");
		}
		mState->handle.reset();
		mState->finished = true;
		return true;
	}
#endif
	out = {};
	out.valid = false;
	out.error = "UNAVAILABLE";
	mState->finished = true;
	return true;
}

struct ProfileSyncQuery::State
{
#ifdef PVZ_RELAY_ONLINE
	std::unique_ptr<PvzOnlineQuery, decltype(&pvz_online_query_free)> handle{nullptr, pvz_online_query_free};
	std::string buffer;
#endif
	bool finished = false;
};

ProfileSyncQuery::ProfileSyncQuery(const Server& server, std::string_view key,
	const RelayCloudSave::ProfilePayload& payload)
	: mState(std::make_unique<State>())
{
#ifdef PVZ_RELAY_ONLINE
	if (!server.IsOfficial())
		return;
	EnsureCloudSettingsLoaded();
	const auto endpoint = EndpointInput(server);
	const std::string keyStr(key);
	const std::string profileJson = RelayCloudSave::SerializeProfilePayload(payload);
	mState->handle.reset(pvz_online_profile_sync_open(&endpoint, server.password.c_str(), server.allowInsecure,
		keyStr.empty() ? nullptr : keyStr.c_str(), profileJson.c_str()));
	if (mState->handle)
		mState->buffer.resize(16 * 1024);
#else
	(void)server; (void)key; (void)payload;
#endif
}

ProfileSyncQuery::~ProfileSyncQuery() = default;

bool ProfileSyncQuery::Poll(RelayCloudSave::ProfileSyncResult& out)
{
	if (mState->finished)
		return false;
#ifdef PVZ_RELAY_ONLINE
	if (mState->handle)
	{
		std::string reply;
		const int status = RelayCloudSave::PollQueryDynamic(
			[&](unsigned char* buf, std::size_t len) {
				return pvz_online_query_poll(mState->handle.get(), buf, len);
			},
			mState->buffer, reply, 128 * 1024);
		if (status == 0)
			return false;
		out = {};
		if (status == 1)
		{
			if (reply.starts_with("OK "))
			{
				auto jsonText = std::string_view(reply).substr(3);
				while (!jsonText.empty() && (jsonText.back() == '\r' || jsonText.back() == '\n'))
					jsonText.remove_suffix(1);
				if (!RelayCloudSave::ParseProfileSyncResponse(jsonText, out))
				{
					out = {};
					out.ok = false;
					out.error = "INVALID_RESPONSE";
				}
			}
			else if (reply.starts_with("ERR "))
			{
				std::istringstream iss(reply.substr(4));
				iss >> out.error;
				int sec = 0;
				if (iss >> sec && sec > 0)
					out.retryAfterSec = sec;
				if (out.error.empty())
					out.error = "NETWORK_ERROR";
				out.ok = false;
			}
			else
			{
				out.ok = false;
				out.error = "INVALID_RESPONSE";
			}
		}
		else
		{
			out.ok = false;
			out.error = status == -2 ? "PAYLOAD_TOO_LARGE" : "NETWORK_ERROR";
		}
		mState->handle.reset();
		mState->finished = true;
		return true;
	}
#endif
	out = {};
	out.ok = false;
	out.error = "NETWORK_ERROR";
	mState->finished = true;
	return true;
}

bool GetProfileSyncMeta(std::int64_t& outSyncAt, std::uint64_t& outRevision)
{
	outSyncAt = 0;
	outRevision = 0;
#ifdef PVZ_RELAY_ONLINE
	const std::string dir = Sexy::GetAppDataFolder();
	if (dir.empty())
		return false;
	return pvz_online_cloud_get_profile_meta(dir.c_str(), &outSyncAt, &outRevision);
#else
	return false;
#endif
}

bool SetProfileSyncMeta(std::int64_t syncAt, std::uint64_t revision)
{
#ifdef PVZ_RELAY_ONLINE
	const std::string dir = Sexy::GetAppDataFolder();
	if (dir.empty())
		return false;
	return pvz_online_cloud_set_profile_meta(dir.c_str(), syncAt, revision);
#else
	(void)syncAt; (void)revision;
	return false;
#endif
}

void EnsureCloudSettingsLoaded()
{
	if (gCloudSettingsLoaded)
		return;
	gCloudSettingsLoaded = true;
#ifdef PVZ_RELAY_ONLINE
	const std::string dir = Sexy::GetAppDataFolder();
	if (dir.empty())
		return;
	std::string buf(4096, '\0');
	const auto count = pvz_online_cloud_load(dir.c_str(), reinterpret_cast<unsigned char*>(buf.data()), buf.size());
	if (count > 0 && static_cast<std::size_t>(count) <= buf.size())
		RelayCloudSave::ParseSettings(std::string_view(buf.data(), static_cast<std::size_t>(count)), gCloudSettings);
#endif
}

const std::string& CloudClientUid()
{
	EnsureCloudSettingsLoaded();
	return gCloudSettings.clientUid;
}

const std::string& CloudSaveKey()
{
	EnsureCloudSettingsLoaded();
	return gCloudSettings.cloudSaveKey;
}

bool HasCloudSaveKey()
{
	EnsureCloudSettingsLoaded();
	return !gCloudSettings.cloudSaveKey.empty();
}

bool SetCloudSaveKey(std::string_view key)
{
	EnsureCloudSettingsLoaded();
#ifdef PVZ_RELAY_ONLINE
	const std::string dir = Sexy::GetAppDataFolder();
	if (dir.empty())
		return false;
	const std::string cleaned = RelayCloudSave::TrimText(key);
	if (!pvz_online_cloud_set_key(dir.c_str(), cleaned.empty() ? nullptr : cleaned.c_str()))
		return false;
	gCloudSettings.cloudSaveKey = cleaned;
	gCloudKeyInvalidHash = 0;
	gCloudKeyInvalidError.clear();
	if (cleaned.empty())
		gCachedCloudAuth.reset();
	return true;
#else
	(void)key;
	return false;
#endif
}

const std::optional<RelayCloudSave::AuthResult>& CachedCloudAuth()
{
	return gCachedCloudAuth;
}

void SetCachedCloudAuth(const RelayCloudSave::AuthResult& result)
{
	gCachedCloudAuth = result;
	if (result.valid)
	{
		gCloudKeyInvalidHash = 0;
		gCloudKeyInvalidError.clear();
	}
}

void ClearCachedCloudAuth()
{
	gCachedCloudAuth.reset();
}

bool IsCloudSaveKeyInvalid()
{
	EnsureCloudSettingsLoaded();
	if (gCloudSettings.cloudSaveKey.empty() || gCloudKeyInvalidError.empty())
		return false;
	return gCloudKeyInvalidHash == std::hash<std::string_view>{}(gCloudSettings.cloudSaveKey);
}

const std::string& CloudSaveKeyInvalidError()
{
	static const std::string kEmpty;
	return IsCloudSaveKeyInvalid() ? gCloudKeyInvalidError : kEmpty;
}

void MarkCloudSaveKeyInvalid(std::string_view error)
{
	EnsureCloudSettingsLoaded();
	if (gCloudSettings.cloudSaveKey.empty())
		return;
	gCloudKeyInvalidHash = std::hash<std::string_view>{}(gCloudSettings.cloudSaveKey);
	gCloudKeyInvalidError = error.empty() ? std::string("CLOUD_SAVE_INVALID_KEY") : std::string(error);
	gCachedCloudAuth.reset();
}

void ClearCloudSaveKeyInvalid()
{
	gCloudKeyInvalidHash = 0;
	gCloudKeyInvalidError.clear();
}

std::unique_ptr<RelayTransport> MakeTransport(const Server& server, const RelayCloudSave::CreateOptions& cloud)
{
#ifdef PVZ_RELAY_ONLINE
	return std::make_unique<OnlineTransport>(server, cloud);
#else
	(void)server; (void)cloud;
	return nullptr;
#endif
}
}
