#pragma once

#include <string_view>

namespace RelayOnline
{
struct Server;

enum class LocalPermission { Granted, Resolving, Pending, Denied };

inline bool IsLocalPermissionPending(LocalPermission permission)
{
	return permission == LocalPermission::Resolving || permission == LocalPermission::Pending;
}

inline std::string_view LocalPermissionStatus(LocalPermission permission)
{
	switch (permission)
	{
	case LocalPermission::Resolving: return "CHECKING_SERVER";
	case LocalPermission::Pending: return "LOCAL_PERMISSION_PENDING";
	case LocalPermission::Denied: return "LOCAL_PERMISSION";
	default: return {};
	}
}

LocalPermission EnsureLocalPermission(std::string_view address, bool request);
LocalPermission EnsureLocalPermission(const Server& server, bool request);
}
