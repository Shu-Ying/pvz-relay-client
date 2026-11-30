#pragma once

#include "RelayTransport.h"
#include <string>

#ifdef PVZ_RELAY_ANDROID_P2P
std::unique_ptr<RelayTransport> MakeRelayP2pTransport(std::string_view roomId, bool resume);
bool PollRelayPublicRooms(std::string& snapshot, bool& unavailable);
#endif
