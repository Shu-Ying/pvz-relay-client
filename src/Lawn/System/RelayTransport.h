#pragma once

#include <cstddef>
#include <memory>
#include <span>
#include <string_view>

class RelayTransport
{
public:
	enum class SendResult { Queued, Full, Closed };

	virtual ~RelayTransport() = default;
	virtual bool Start() = 0;
	// Active includes a connection attempt that has yet to finish.
	virtual bool IsActive() const = 0;
	virtual std::size_t Poll(std::span<char> buffer) = 0;
	virtual std::size_t SendCapacity() const = 0;
	// Either copy all bytes into the ordered send queue or accept none.
	virtual SendResult TrySend(std::string_view bytes) = 0;
	virtual void Close() = 0;
	virtual void SetSpectatorPort(unsigned short) {}
	virtual std::size_t PollSpectator(std::span<char>) { return 0; }
	virtual bool SendSpectator(std::string_view) { return false; }
	virtual std::string_view Path() const { return {}; }
	virtual std::string_view Error() const { return {}; }
};

std::unique_ptr<RelayTransport> MakeRelayTcpTransport(std::string_view host, int port);
