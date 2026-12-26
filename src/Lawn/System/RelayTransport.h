#pragma once

#include "RelayCoop.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string_view>

class RelayTransport
{
public:
	enum class SendResult { Queued, Full, Closed };
	struct SpectatorLimits
	{
		std::uint64_t bytesPerSecond = 0;
		std::uint32_t framesPerSecond = 0;
		std::size_t frameBytes = 0;
		std::uint16_t recommendedIntervalMs = 17, effectiveSpacingMs = 0;
	};
	struct OnlineSpectatorRead
	{
		std::size_t size = 0;
		bool disabled = false, resetView = false;
		std::uint64_t epoch = 0, peerId = 0;
	};

	virtual ~RelayTransport() = default;
	virtual bool Start() = 0;
	// Active includes a connection attempt that has yet to finish.
	virtual bool IsActive() const = 0;
	virtual bool IsDraining() const { return false; }
	virtual bool HasBufferedReplies() const { return false; }
	virtual std::size_t Poll(std::span<char> buffer) = 0;
	virtual std::size_t SendCapacity() const = 0;
	// Either copy all bytes into the ordered send queue or accept none.
	virtual SendResult TrySend(std::string_view bytes) = 0;
	virtual void Close() = 0;
	virtual bool CreateMayHaveReachedServer() const { return false; }
	virtual void SetSpectatorPort(unsigned short) {}
	virtual void SetSpectatorToken(std::string_view) {}
	virtual std::size_t PollSpectator(std::span<char>) { return 0; }
	virtual bool SendSpectator(std::string_view) { return false; }
	virtual std::uint32_t NextLanSpectatorUploadSequence() { return 0; }
	virtual bool SendSyncV2(std::span<const std::uint8_t>) { return false; }
	virtual std::ptrdiff_t PollSyncV2(std::span<std::uint8_t>) { return 0; }
	virtual bool TakeSyncV2ReqIframe(std::uint8_t&, std::uint16_t&) { return false; }
	virtual bool SendSyncV2CursorSub(std::uint8_t, std::uint8_t, std::uint16_t, std::uint32_t, std::uint16_t) { return false; }
	virtual bool SendSyncV2Nack(std::uint8_t, std::uint16_t, std::uint32_t) { return false; }
	virtual void UpdateOnlineSpectator(std::uint64_t, std::uint8_t, std::uint32_t, std::uint64_t, std::uint64_t) {}
	virtual SpectatorLimits GetOnlineSpectatorLimits() const { return {}; }
	virtual OnlineSpectatorRead PollOnlineSpectator(std::span<char>) { return {}; }
	virtual std::unique_ptr<RelayCoop::Channel> OpenCoop(bool, std::string_view, std::string_view, unsigned short) { return {}; }
	virtual bool SendLoadoutReady(std::string_view, std::size_t, std::span<const std::int32_t>, bool, std::uint8_t, std::int32_t) { return false; }
	virtual bool SendCloudSaveRetry() { return false; }
	virtual bool SendOnlineAvatar(int, bool, std::string_view) { return false; }
	virtual std::string_view Error() const { return {}; }
	virtual bool WasConnectionRefused() const { return false; }
};

std::unique_ptr<RelayTransport> MakeRelayTcpTransport(std::string_view host, int port);
