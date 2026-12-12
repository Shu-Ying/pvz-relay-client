#include "RelayOnlinePermission.h"
#include "RelayOnline.h"

#if defined(__ANDROID__) && defined(PVZ_RELAY_ONLINE)
#include <SDL3/SDL.h>
#include <algorithm>
#include <atomic>
#include <list>
#include <string>

namespace
{
struct AddressCheck
{
	std::string address;
	std::unique_ptr<RelayOnline::Query> query;
	Uint64 expiresAt = 0;
	bool local = false;
	bool requestPermission = false;
};
}
#endif

RelayOnline::LocalPermission RelayOnline::EnsureLocalPermission(std::string_view address, bool request)
{
#if defined(__ANDROID__) && defined(PVZ_RELAY_ONLINE)
	if (SDL_GetAndroidSDKVersion() >= 37 && !address.empty())
	{
		static std::atomic state{LocalPermission::Denied};
		if (state.load() == LocalPermission::Granted)
			return LocalPermission::Granted;

		static std::list<AddressCheck> checks;
		const auto now = SDL_GetTicks();
		auto check = std::ranges::find(checks, address, &AddressCheck::address);
		if (check == checks.end())
		{
			if (checks.size() == 32)
				checks.pop_back();
			check = checks.emplace(checks.begin());
			check->address = address;
		}
		else
			checks.splice(checks.begin(), checks, check);
		if (!check->query && now >= check->expiresAt)
			check->query = std::make_unique<Query>(Server{check->address, {}, true}, Query::Operation::LocalNetwork);
		check->requestPermission |= request;
		if (check->query)
		{
			std::string response;
			if (!check->query->Poll(response))
				return LocalPermission::Resolving;
			check->query.reset();
			check->local = response == "LOCAL\n";
			check->expiresAt = now + (response.starts_with("ERR ") ? 5'000 : 60'000);
		}
		const bool requestPermission = check->requestPermission;
		check->requestPermission = false;
		if (!check->local)
			return LocalPermission::Granted;

		if (requestPermission)
		{
			auto expected = LocalPermission::Denied;
			if (state.compare_exchange_strong(expected, LocalPermission::Pending) &&
				!SDL_RequestAndroidPermission("android.permission.ACCESS_LOCAL_NETWORK",
					[](void* data, const char*, bool granted)
					{
						static_cast<std::atomic<LocalPermission>*>(data)->store(
							granted ? LocalPermission::Granted : LocalPermission::Denied);
					}, &state))
			{
				state.store(LocalPermission::Denied);
			}
		}
		return state.load();
	}
#else
	(void)address;
	(void)request;
#endif
	return LocalPermission::Granted;
}

RelayOnline::LocalPermission RelayOnline::EnsureLocalPermission(const Server& server, bool request)
{
	const auto permission = EnsureLocalPermission(server.address, request);
	if (server.wsAddress.empty())
		return permission;

	const auto authority = [](std::string_view url) {
		const auto sep = url.find("://");
		return sep == std::string_view::npos ? url : url.substr(sep + 3);
	};
	const auto httpAuthority = authority(server.address);
	const auto wsAuthority = authority(server.wsAddress);
	if (httpAuthority == wsAuthority)
		return permission;
	// Record the request for both addresses before either asynchronous lookup completes.
	const auto wsPermission = EnsureLocalPermission(server.wsAddress, request);
	if (IsLocalPermissionPending(permission))
		return permission;
	if (IsLocalPermissionPending(wsPermission))
		return wsPermission;
	return permission == LocalPermission::Granted ? wsPermission : permission;
}
