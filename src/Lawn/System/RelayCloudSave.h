#pragma once
#include <cstddef>
#include <cstdint>

extern "C"
{
    struct PvzOnlinePeer;
    struct PvzOnlineQuery;
    struct PvzRelayEndpoint;

    // Pass the application data directory. Output is UTF-8 JSON without NUL.
    std::ptrdiff_t pvz_online_cloud_load(const char* dir, unsigned char* out, std::size_t len);
    bool pvz_online_cloud_set_key(const char* dir, const char* key); // nullptr clears the key
    bool pvz_online_cloud_get_profile_meta(const char* dir, std::int64_t* outSyncAt, std::uint64_t* outRevision);
    bool pvz_online_cloud_set_profile_meta(const char* dir, std::int64_t syncAt, std::uint64_t revision);
    // Operation 4 appends "<cloud_0_or_1> <profile_0_or_1> <qq_avatar_0_or_1>" to the legacy health result.
    PvzOnlineQuery* pvz_online_query_open(const PvzRelayEndpoint*, const char*, bool, std::uint8_t);
    PvzOnlineQuery* pvz_online_announce_fetch_open(const char* url);
    PvzOnlineQuery* pvz_online_cloud_auth_open(const PvzRelayEndpoint*, const char* password,
        bool allowInsecure, const char* key);
    // Posts profile JSON to /profile/sync (auto-injecting client_uid and schema_version=1).
    // Poll with pvz_online_query_poll:
    //   0  = pending
    //   >0 = bytes written: "OK <json>\n" or "ERR <code> [retry_after_sec]\n"
    //   -2 = buffer too small (result is retained; resize buffer and poll again)
    //   -1 = closed/invalid
    PvzOnlineQuery* pvz_online_profile_sync_open(const PvzRelayEndpoint* endpoint, const char* password,
        bool allowInsecure, const char* saveKey, const char* profileJson);
    std::ptrdiff_t pvz_online_query_poll(PvzOnlineQuery*, unsigned char*, std::size_t);
    void pvz_online_query_free(PvzOnlineQuery*);

    // Opens a peer. Send the normal CREATE / JOIN / RESUME line afterwards.
    PvzOnlinePeer* pvz_online_create_room_ex(const PvzRelayEndpoint*, const char* password,
        bool allowInsecure, const char* cachePath, const char* uid, const char* key,
        std::uint8_t slot, const char* resumeCode, bool allowSpectate,
        int useQqAvatar, const char* avatarSaveKey);
    bool pvz_online_peer_send_avatar(PvzOnlinePeer*, std::uint8_t avatar, int useQqAvatar, const char* avatarSaveKey);
    bool pvz_online_loadout_ready(PvzOnlinePeer*, const char* runId, std::size_t stageIndex,
        const std::int32_t* seeds, std::size_t count, bool transmutationUsed,
        std::uint8_t baseSlots, std::int32_t bonusSlotIndex);
    bool pvz_online_cloud_save_retry(PvzOnlinePeer*);

    std::uint64_t pvz_online_avatar_fetch_open(const char* endpoint, const char* password, int allowInsecure,
        const char* avatarToken, std::uint32_t avatarRev, const char* ifNoneMatch);
    int pvz_online_avatar_fetch_poll(std::uint64_t handle, int* outHttpStatus, char* etagBuf, std::size_t etagCap,
        std::uint8_t* pngBuf, std::size_t pngCap, std::size_t* outPngLen);
    void pvz_online_avatar_fetch_free(std::uint64_t handle);
}
