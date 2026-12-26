#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <mstcpip.h>
#endif

#include "RelayTransport.h"
#include "RelaySyncV2.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <deque>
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
		mHost = host;
		mAddress.sin_family = AF_INET;
		mAddress.sin_port = htons(static_cast<unsigned short>(port));
		return inet_pton(AF_INET, std::string(host).c_str(), &mAddress.sin_addr) == 1;
	}

	bool Start() override
	{
		mConnectionRefused = false;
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
		const int keepAlive = 1;
		(void)setsockopt(mSocket, SOL_SOCKET, SO_KEEPALIVE, reinterpret_cast<const char*>(&keepAlive), sizeof(keepAlive));
		tcp_keepalive ka{};
		ka.onoff = 1;
		ka.keepalivetime = 15000;
		ka.keepaliveinterval = 5000;
		DWORD bytesReturned = 0;
		(void)WSAIoctl(mSocket, SIO_KEEPALIVE_VALS, &ka, sizeof(ka), nullptr, 0, &bytesReturned, nullptr, nullptr);
#ifdef TCP_KEEPCNT
		const int keepCnt = 3;
		(void)setsockopt(mSocket, IPPROTO_TCP, TCP_KEEPCNT, reinterpret_cast<const char*>(&keepCnt), sizeof(keepCnt));
#endif
		const int result = connect(mSocket, reinterpret_cast<const sockaddr*>(&mAddress), sizeof(mAddress));
		if (result == SOCKET_ERROR)
		{
			const int err = WSAGetLastError();
			if (err != WSAEWOULDBLOCK)
			{
				if (err == WSAECONNREFUSED)
					mConnectionRefused = true;
				Close();
				return false;
			}
		}
		mConnecting = result == SOCKET_ERROR;
		return true;
	}

	bool IsActive() const override { return mSocket != INVALID_SOCKET; }
	bool WasConnectionRefused() const override { return mConnectionRefused; }
	std::unique_ptr<RelayCoop::Channel> OpenCoop(bool frame, std::string_view room, std::string_view ticket, unsigned short port) override;

	void StartCoopUdp(unsigned short port)
	{
		mUdpOnly = true;
		SetSpectatorPort(port);
	}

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
				if (result != SOCKET_ERROR && FD_ISSET(mSocket, &errors))
				{
					int soErr = 0;
					int soErrLen = sizeof(soErr);
					if (getsockopt(mSocket, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&soErr), &soErrLen) == 0 &&
						soErr == WSAECONNREFUSED)
						mConnectionRefused = true;
				}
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

	void SetSpectatorToken(std::string_view token) override
	{
		mSpectatorToken.assign(token);
		if (!token.empty() && token != mLastNonEmptySpectatorToken)
		{
			mLanUploadSeq = 0;
			mLastNonEmptySpectatorToken.assign(token);
		}
	}

	std::uint32_t NextLanSpectatorUploadSequence() override
	{
		if (++mLanUploadSeq == 0)
			++mLanUploadSeq;
		return mLanUploadSeq;
	}

	bool SendSyncV2(std::span<const std::uint8_t> frame) override
	{
		return SendLanV2Fragmented(frame);
	}

	bool SendSyncV2CursorSub(std::uint8_t targetSeat, std::uint8_t switchGen, std::uint16_t haveEpoch, std::uint32_t haveSeq, std::uint16_t flags) override
	{
		RelaySyncV2::CursorSubV2 sub{};
		sub.target_seat = targetSeat;
		sub.switch_gen = switchGen;
		sub.have_epoch = haveEpoch;
		sub.have_seq = haveSeq;
		sub.flags = flags;
		const auto bytes = RelaySyncV2::EncodeCursorSub(sub);
		return SendLanV2Fragmented(bytes);
	}

	bool SendSyncV2Nack(std::uint8_t seatIndex, std::uint16_t epochId, std::uint32_t lastGoodSeq) override
	{
		RelaySyncV2::SyncNackV2 nack{};
		nack.seat_index = seatIndex;
		nack.epoch_id = epochId;
		nack.last_good_seq = lastGoodSeq;
		const auto bytes = RelaySyncV2::EncodeSyncNack(nack);
		return SendLanV2Fragmented(bytes);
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
		if ((!IsActive() && !mUdpOnly) || !mSpectatorPort)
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
		mSpectatorToken.clear();
		mLastNonEmptySpectatorToken.clear();
		mLanUploadSeq = 0;
	}

private:
	bool SendLanV2Fragmented(std::span<const std::uint8_t> payload)
	{
		constexpr std::size_t kFragmentBytes = 1177;
		constexpr std::size_t kFragmentLimit = 28;
		if (mSpectatorToken.size() != 16 || payload.empty() || payload.size() > kFragmentBytes * kFragmentLimit)
			return false;
		const std::uint32_t seq = NextLanSpectatorUploadSequence();
		const std::size_t parts = (payload.size() + kFragmentBytes - 1) / kFragmentBytes;
		for (std::size_t idx = 0; idx < parts; ++idx)
		{
			const std::size_t offset = idx * kFragmentBytes;
			const std::size_t len = std::min(kFragmentBytes, payload.size() - offset);
			std::string packet;
			packet.reserve(23 + len);
			packet.push_back('\2');
			packet.append(mSpectatorToken);
			RelayCoop::AppendLE(packet, seq);
			packet.push_back(static_cast<char>(idx));
			packet.push_back(static_cast<char>(parts));
			packet.append(reinterpret_cast<const char*>(payload.data() + offset), len);
			if (!SendSpectator(packet))
				return false;
		}
		return true;
	}

	std::string mHost;
	bool mUdpOnly = false;
	sockaddr_in mAddress{};
	SOCKET mSocket = INVALID_SOCKET;
	SOCKET mSpectatorSocket = INVALID_SOCKET;
	unsigned short mSpectatorPort = 0;
	std::string mSpectatorToken;
	std::string mLastNonEmptySpectatorToken;
	std::uint32_t mLanUploadSeq = 0;
	bool mWinsock = false;
	bool mConnecting = false;
	bool mConnectionRefused = false;
	std::string mOutgoing;
};

class LanCoopChannel final : public RelayCoop::Channel
{
	using Clock = std::chrono::steady_clock;
	static constexpr size_t TokenBytes = 16;
	static constexpr size_t DatagramBytes = 1200;
	static constexpr size_t FragmentHeader = 23;
	static constexpr size_t FragmentBytes = DatagramBytes - FragmentHeader;
	static constexpr size_t FragmentLimit = (RelaySyncV2::MaxWireFrameBytes + FragmentBytes - 1) / FragmentBytes;

public:
	LanCoopChannel(std::unique_ptr<TcpRelayTransport> transport, bool frame, std::string ticket)
		: mTransport(std::move(transport)), mFrame(frame), mToken(std::move(ticket)),
		mDeadline(Clock::now() + std::chrono::seconds(5)) {}

	bool Active() const override
	{
		return mFrame ? Clock::now() < mDeadline : mTransport->IsActive() && (mGeneration || Clock::now() < mDeadline);
	}
	uint64_t Generation() const override { return mGeneration; }

	bool Send(std::string_view bytes) override
	{
		if (!Active() || !mGeneration || bytes.empty())
			return false;
		if (mFrame)
		{
			const bool data = bytes.starts_with("RS");
			const bool control = bytes.starts_with("RI") || bytes.starts_with("RN") || bytes.starts_with("RC");
			if (control)
			{
				if (!((bytes.starts_with("RI") && bytes.size() == RelaySyncV2::ReqIframeSize) ||
					(bytes.starts_with("RN") && bytes.size() == RelaySyncV2::SyncNackSize) ||
					(bytes.starts_with("RC") && bytes.size() == RelaySyncV2::CursorSubSize)))
					return false;
			}
			else if (data)
			{
				if (bytes.size() < RelaySyncV2::HeaderSize || bytes.size() > RelaySyncV2::MaxWireFrameBytes)
					return false;
			}
			else
			{
				if (bytes.size() < 21 || bytes.size() > RelayCoop::MaxFrameBytes) return false;
				mLatestUpload.assign(bytes);
				return true;
			}
			if (mQueue.size() >= 16)
			{
				mUpload.clear();
				mQueue.clear();
				return false; // Host resets the compression pipeline and starts with an I-frame.
			}
			if (data) mLatestUpload.clear();
			mQueue.emplace_back(bytes);
			return true;
		}
		if (bytes.size() > RelayCoop::MaxControlBytes)
			return false;
		std::string packet;
		RelayCoop::AppendLE(packet, static_cast<uint32_t>(bytes.size()));
		packet.append(bytes);
		if (mTransport->TrySend(packet) == RelayTransport::SendResult::Queued)
			return true;
		mTransport->Close();
		return false;
	}

	size_t Poll(std::span<char> bytes) override
	{
		return mFrame ? PollFrame(bytes) : PollControl(bytes);
	}

private:
	size_t PollControl(std::span<char> bytes)
	{
		std::array<char, RelayCoop::MaxControlBytes + 4> buffer{};
		const auto now = Clock::now();
		if (mGeneration && now >= mHeartbeat)
		{
			mTransport->TrySend(std::string_view("\0\0\0\0", 4));
			mHeartbeat = now + std::chrono::seconds(2);
		}
		if (mRead.size() < buffer.size() + 13)
			mRead.append(buffer.data(), mTransport->Poll(buffer));
		if (!mGeneration)
		{
			if (mRead.size() < 13)
				return 0;
			if (mRead[0] != RelayCoop::Version || !(RelayCoop::ReadLE<uint32_t>(std::string_view(mRead).substr(1)) & RelayCoop::Capabilities))
			{
				mTransport->Close();
				return 0;
			}
			mGeneration = RelayCoop::ReadLE<uint64_t>(std::string_view(mRead).substr(5));
			mRead.erase(0, 13);
			if (!mGeneration)
			{
				mTransport->Close();
				return 0;
			}
		}
		if (mRead.size() < 4)
			return 0;
		const auto length = RelayCoop::ReadLE<uint32_t>(mRead);
		if (length < RelayCoop::HeaderBytes || length > RelayCoop::MaxControlBytes || length > bytes.size())
		{
			mTransport->Close();
			return 0;
		}
		if (mRead.size() < length + 4)
			return 0;
		std::copy_n(mRead.data() + 4, length, bytes.data());
		mRead.erase(0, length + 4);
		return length;
	}

	size_t PollFrame(std::span<char> bytes)
	{
		const auto now = Clock::now();
		if (now >= mHeartbeat)
		{
			mTransport->SendSpectator(std::string(1, '\4') + mToken);
			mHeartbeat = now + std::chrono::milliseconds(500);
		}
		std::array<char, DatagramBytes + 1> buffer{};
		std::string latest;
		for (int i = 0; i < 32; ++i)
		{
			const auto count = mTransport->PollSpectator(buffer);
			if (count == 0)
				break;
			const std::string_view packet(buffer.data(), count);
			if (count < TokenBytes + 1 || count > DatagramBytes || packet.substr(1, TokenBytes) != mToken)
				continue;
			if (packet[0] == 6 && count == TokenBytes + 1)
			{
				mDeadline = now + std::chrono::seconds(4);
				mGeneration = 1;
				continue;
			}
			if (packet[0] != 7 || count <= FragmentHeader)
				continue;
			const uint32_t sequence = RelayCoop::ReadLE<uint32_t>(packet.substr(17));
			const size_t index = static_cast<unsigned char>(packet[21]);
			const size_t parts = static_cast<unsigned char>(packet[22]);
			if (!sequence || sequence < mSequence || sequence == mCompleted || index >= parts || parts > FragmentLimit ||
				(index + 1 < parts && count != DatagramBytes))
				continue;
			if (sequence != mSequence)
			{
				mSequence = sequence;
				mParts = parts;
				mReceived = 0;
				mFragments = {};
			}
			if (parts != mParts || !mFragments[index].empty())
				continue;
			mFragments[index] = packet.substr(FragmentHeader);
			if (++mReceived == parts)
			{
				latest.clear();
				for (size_t j = 0; j < parts; ++j)
					latest += mFragments[j];
				mCompleted = sequence;
				break; // Return each completed packet before consuming its successor.
			}
		}
		for (int i = 0; mGeneration && i < 8; ++i)
		{
			if (mUpload.empty())
			{
				if (!mQueue.empty())
				{
					mUpload = std::move(mQueue.front());
					mQueue.pop_front();
				}
				else if (!mLatestUpload.empty())
					mUpload.swap(mLatestUpload);
				else
					break;
				if (++mUploadSequence == 0) ++mUploadSequence;
				mOffset = 0;
			}
			const auto length = std::min(FragmentBytes, mUpload.size() - mOffset);
			auto packet = std::string(1, '\5') + mToken;
			RelayCoop::AppendLE(packet, mUploadSequence);
			packet.push_back(static_cast<char>(mOffset / FragmentBytes));
			packet.push_back(static_cast<char>((mUpload.size() + FragmentBytes - 1) / FragmentBytes));
			packet.append(mUpload, mOffset, length);
			if (!mTransport->SendSpectator(packet)) break;
			mOffset += length;
			if (mOffset == mUpload.size())
				mUpload.clear();
		}
		if (latest.size() > bytes.size())
			return 0;
		std::copy(latest.begin(), latest.end(), bytes.begin());
		return latest.size();
	}

	std::unique_ptr<TcpRelayTransport> mTransport;
	bool mFrame;
	std::string mToken;
	Clock::time_point mDeadline, mHeartbeat{};
	uint64_t mGeneration = 0;
	std::string mRead, mUpload, mLatestUpload;
	std::deque<std::string> mQueue;
	uint32_t mUploadSequence = 0;
	size_t mOffset = 0, mParts = 0, mReceived = 0;
	uint32_t mSequence = 0, mCompleted = 0;
	std::array<std::string, FragmentLimit> mFragments;
};

std::unique_ptr<RelayCoop::Channel> TcpRelayTransport::OpenCoop(
	bool frame, std::string_view, std::string_view ticket, unsigned short port)
{
	auto transport = std::make_unique<TcpRelayTransport>();
	if (!transport->SetAddress(mHost, ntohs(mAddress.sin_port)) || ticket.size() != 32)
		return {};
	std::string token;
	if (frame)
	{
		if (!port)
			return {};
		for (size_t i = 0; i < ticket.size(); i += 2)
		{
			const auto value = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; };
			const int high = value(ticket[i]), low = value(ticket[i + 1]);
			if (high < 0 || low < 0)
				return {};
			token.push_back(static_cast<char>(high * 16 + low));
		}
		transport->StartCoopUdp(port);
	}
	else
	{
		if (!transport->Start() ||
			transport->TrySend("COOP_BIND 1 1 " + std::string(ticket) + "\n") != SendResult::Queued)
			return {};
	}
	return std::make_unique<LanCoopChannel>(std::move(transport), frame, std::move(token));
}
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
