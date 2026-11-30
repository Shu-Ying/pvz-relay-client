#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#endif

#include "RelayTransport.h"
#include <string>

#ifdef _WIN32
namespace
{
constexpr std::size_t SendQueueLimit = 64 * 1024;

class TcpRelayTransport final : public RelayTransport
{
public:
	~TcpRelayTransport() override
	{
		Close();
		if (mWinsock)
			WSACleanup();
	}

	bool SetAddress(std::string_view host, int port)
	{
		if (port < 1 || port > 65535)
			return false;
		WSADATA data{};
		if (WSAStartup(MAKEWORD(2, 2), &data) != 0)
			return false;
		mWinsock = true;
		mAddress.sin_family = AF_INET;
		mAddress.sin_port = htons(static_cast<unsigned short>(port));
		return inet_pton(AF_INET, std::string(host).c_str(), &mAddress.sin_addr) == 1;
	}

	bool Start() override
	{
		mSocket = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
		if (mSocket == INVALID_SOCKET)
			return false;
		u_long nonBlocking = 1;
		const int noDelay = 1;
		if (ioctlsocket(mSocket, FIONBIO, &nonBlocking) != 0 ||
			setsockopt(mSocket, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&noDelay), sizeof(noDelay)) != 0)
		{
			Close();
			return false;
		}
		const int result = connect(mSocket, reinterpret_cast<const sockaddr*>(&mAddress), sizeof(mAddress));
		if (result == SOCKET_ERROR && WSAGetLastError() != WSAEWOULDBLOCK)
		{
			Close();
			return false;
		}
		mConnecting = result == SOCKET_ERROR;
		return true;
	}

	bool IsActive() const override { return mSocket != INVALID_SOCKET; }

	std::size_t Poll(std::span<char> buffer) override
	{
		if (!IsActive())
			return 0;
		if (mConnecting)
		{
			fd_set writable, errors;
			FD_ZERO(&writable);
			FD_ZERO(&errors);
			FD_SET(mSocket, &writable);
			FD_SET(mSocket, &errors);
			timeval instant{};
			const int result = select(0, nullptr, &writable, &errors, &instant);
			if (result == SOCKET_ERROR || FD_ISSET(mSocket, &errors))
			{
				Close();
				return 0;
			}
			if (!FD_ISSET(mSocket, &writable))
				return 0;
			mConnecting = false;
		}
		if (!mOutgoing.empty())
		{
			const int count = send(mSocket, mOutgoing.data(), static_cast<int>(mOutgoing.size()), 0);
			if (count > 0)
				mOutgoing.erase(0, count);
			else if (count == 0 || WSAGetLastError() != WSAEWOULDBLOCK)
			{
				Close();
				return 0;
			}
		}
		const int count = recv(mSocket, buffer.data(), static_cast<int>(buffer.size()), 0);
		if (count == 0 || (count == SOCKET_ERROR && WSAGetLastError() != WSAEWOULDBLOCK))
			Close();
		return count > 0 ? static_cast<std::size_t>(count) : 0;
	}

	std::size_t SendCapacity() const override { return SendQueueLimit - mOutgoing.size(); }

	void SetSpectatorPort(unsigned short port) override
	{
		if (mSpectatorPort == port)
			return;
		if (mSpectatorSocket != INVALID_SOCKET)
			closesocket(mSpectatorSocket);
		mSpectatorSocket = INVALID_SOCKET;
		mSpectatorPort = port;
	}

	std::size_t PollSpectator(std::span<char> buffer) override
	{
		if (mSpectatorSocket == INVALID_SOCKET)
			return 0;
		const int count = recv(mSpectatorSocket, buffer.data(), static_cast<int>(buffer.size()), 0);
		return count > 0 ? static_cast<std::size_t>(count) : 0;
	}

	bool SendSpectator(std::string_view packet) override
	{
		if (!IsActive() || !mSpectatorPort)
			return false;
		if (mSpectatorSocket == INVALID_SOCKET)
		{
			mSpectatorSocket = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
			if (mSpectatorSocket == INVALID_SOCKET)
				return false;
			u_long nonBlocking = 1;
			auto address = mAddress;
			address.sin_port = htons(mSpectatorPort);
			if (ioctlsocket(mSpectatorSocket, FIONBIO, &nonBlocking) != 0 ||
				connect(mSpectatorSocket, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0)
			{
				closesocket(mSpectatorSocket);
				mSpectatorSocket = INVALID_SOCKET;
				return false;
			}
		}
		return send(mSpectatorSocket, packet.data(), static_cast<int>(packet.size()), 0) == static_cast<int>(packet.size());
	}

	SendResult TrySend(std::string_view bytes) override
	{
		if (!IsActive())
			return SendResult::Closed;
		if (bytes.size() > SendCapacity())
			return SendResult::Full;
		mOutgoing.append(bytes);
		return SendResult::Queued;
	}

	void Close() override
	{
		if (mSpectatorSocket != INVALID_SOCKET)
			closesocket(mSpectatorSocket);
		mSpectatorSocket = INVALID_SOCKET;
		if (IsActive())
			closesocket(mSocket);
		mSocket = INVALID_SOCKET;
		mConnecting = false;
		mOutgoing.clear();
	}

private:
	sockaddr_in mAddress{};
	SOCKET mSocket = INVALID_SOCKET;
	SOCKET mSpectatorSocket = INVALID_SOCKET;
	unsigned short mSpectatorPort = 0;
	bool mWinsock = false;
	bool mConnecting = false;
	std::string mOutgoing;
};
}
#endif

std::unique_ptr<RelayTransport> MakeRelayTcpTransport(std::string_view host, int port)
{
#ifdef _WIN32
	auto transport = std::make_unique<TcpRelayTransport>();
	if (transport->SetAddress(host, port))
		return transport;
#else
	(void)host;
	(void)port;
#endif
	return nullptr;
}
