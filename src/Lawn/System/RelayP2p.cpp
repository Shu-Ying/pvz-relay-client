#include "RelayP2p.h"

#ifdef PVZ_RELAY_P2P
#include "FileSystem.h"
#include <SDL3/SDL.h>
#include <array>
#include <cstdint>

extern "C"
{
	struct PvzP2pClient;
	struct PvzP2pPeer;
	PvzP2pClient* pvz_p2p_open(const char* configPath);
	void pvz_p2p_close(PvzP2pClient* client);
	bool pvz_p2p_list(PvzP2pClient* client);
	std::ptrdiff_t pvz_p2p_poll_rooms(PvzP2pClient* client, unsigned char* buffer, std::size_t length);
	PvzP2pPeer* pvz_p2p_connect(PvzP2pClient* client, const char* roomId, bool resume);
	void pvz_p2p_peer_free(PvzP2pPeer* peer);
	std::ptrdiff_t pvz_p2p_peer_poll(PvzP2pPeer* peer, unsigned char* buffer, std::size_t length);
	bool pvz_p2p_peer_send(PvzP2pPeer* peer, const unsigned char* bytes, std::size_t length);
	std::size_t pvz_p2p_peer_capacity(PvzP2pPeer* peer);
	std::uint8_t pvz_p2p_peer_path(PvzP2pPeer* peer);
	std::uint8_t pvz_p2p_peer_error(PvzP2pPeer* peer);
	std::ptrdiff_t pvz_p2p_peer_spectate_poll(PvzP2pPeer* peer, unsigned char* buffer, std::size_t length);
	bool pvz_p2p_peer_spectate_send(PvzP2pPeer* peer, const unsigned char* bytes, std::size_t length);
}

namespace
{
struct ClientDeleter
{
	void operator()(PvzP2pClient* client) const { pvz_p2p_close(client); }
};

struct PeerDeleter
{
	void operator()(PvzP2pPeer* peer) const { pvz_p2p_peer_free(peer); }
};

PvzP2pClient* GetClient()
{
	static std::unique_ptr<PvzP2pClient, ClientDeleter> client;
	if (!client)
		client.reset(pvz_p2p_open(Sexy::GetAppDataPath("relay-p2p.json").c_str()));
	return client.get();
}

class P2pRelayTransport final : public RelayTransport
{
public:
	P2pRelayTransport(std::string_view roomId, bool resume) : mRoomId(roomId), mResume(resume) {}

	bool Start() override
	{
		auto* client = GetClient();
		mPeer.reset(client ? pvz_p2p_connect(client, mRoomId.c_str(), mResume) : nullptr);
		mActive = mPeer != nullptr;
		return mActive;
	}

	bool IsActive() const override { return mActive; }

	std::size_t Poll(std::span<char> buffer) override
	{
		if (!IsActive())
			return 0;
		const auto count = pvz_p2p_peer_poll(mPeer.get(), reinterpret_cast<unsigned char*>(buffer.data()), buffer.size());
		if (count < 0)
			mActive = false;
		return count > 0 ? static_cast<std::size_t>(count) : 0;
	}

	std::size_t SendCapacity() const override
	{
		return IsActive() ? pvz_p2p_peer_capacity(mPeer.get()) : 0;
	}

	std::size_t PollSpectator(std::span<char> buffer) override
	{
		const auto count = IsActive() ?
			pvz_p2p_peer_spectate_poll(mPeer.get(), reinterpret_cast<unsigned char*>(buffer.data()), buffer.size()) : 0;
		return count > 0 ? static_cast<std::size_t>(count) : 0;
	}

	bool SendSpectator(std::string_view packet) override
	{
		return IsActive() && pvz_p2p_peer_spectate_send(mPeer.get(),
			reinterpret_cast<const unsigned char*>(packet.data()), packet.size());
	}

	SendResult TrySend(std::string_view bytes) override
	{
		if (!IsActive())
			return SendResult::Closed;
		if (!pvz_p2p_peer_send(mPeer.get(), reinterpret_cast<const unsigned char*>(bytes.data()), bytes.size()))
			return SendResult::Full;
		return SendResult::Queued;
	}

	void Close() override
	{
		mPeer.reset();
		mActive = false;
	}

	std::string_view Path() const override
	{
		const auto path = mPeer ? pvz_p2p_peer_path(mPeer.get()) : 0;
		return path == 1 ? "direct" : path == 2 ? "relay" : "";
	}

	std::string_view Error() const override
	{
		switch (mPeer ? pvz_p2p_peer_error(mPeer.get()) : 0)
		{
		case 1: return "VERSION";
		case 2: return "NOT_FOUND";
		case 3: return "STARTED";
		case 4: return "SIGNAL_BUSY";
		case 6: return "TURN_CONFIG";
		case 7: return "FULL";
		default: return {};
		}
	}

private:
	std::string mRoomId;
	std::unique_ptr<PvzP2pPeer, PeerDeleter> mPeer;
	bool mResume;
	bool mActive = false;
};
}

std::unique_ptr<RelayTransport> MakeRelayP2pTransport(std::string_view roomId, bool resume)
{
	return std::make_unique<P2pRelayTransport>(roomId, resume);
}

bool PollRelayPublicRooms(std::string& snapshot, bool& unavailable)
{
	static uint64_t nextRequest = 0;
	const auto now = SDL_GetTicks();
	auto* client = GetClient();
	if (!client)
	{
		unavailable = true;
		return false;
	}
	std::array<unsigned char, 131072> buffer;
	const auto count = pvz_p2p_poll_rooms(client, buffer.data(), buffer.size());
	if (now >= nextRequest)
	{
		pvz_p2p_list(client);
		nextRequest = now + 1000;
	}
	if (count < 0)
		unavailable = true;
	if (count <= 0)
		return false;
	unavailable = false;
	snapshot.assign(reinterpret_cast<const char*>(buffer.data()), static_cast<std::size_t>(count));
	return true;
}
#endif
