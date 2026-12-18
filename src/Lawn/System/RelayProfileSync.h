#pragma once

#include "RelayCloudSaveJson.h"
#ifdef PVZ_RELAY_ONLINE
#include "RelayOnline.h"
#endif
#include <cstdint>
#include <memory>
#include <string>

class LawnApp;
class PlayerInfo;
namespace Sexy { class Graphics; }

class RelayProfileSync
{
public:
	enum class Trigger : std::uint8_t
	{
		AutoLobby,
		AutoPostMatch,
		AfterBind,
		Manual
	};

	static constexpr std::uint64_t AutoCooldownMs = 60000;
	static constexpr std::uint64_t ManualCooldownMs = 15000;
	static constexpr std::uint64_t ToastDurationMs = 4000;

	static std::uint64_t LocalChangeSeq(PlayerInfo& theProfile);

	bool IsSyncing() const;
	bool IsDirty(LawnApp& theApp) const;
	std::uint64_t ManualCooldownRemainingMs() const;
	void EnsureMetaLoaded();
	std::int64_t LastSyncAt() const { return mLastSyncAt; }
	std::uint64_t LastRevision() const { return mLastRevision; }
	int DeviceCount() const { return mDeviceCount; }
	int MaxDevices() const { return mMaxDevices; }
	std::uint64_t ManualFeedbackSeq() const { return mManualFeedbackSeq; }
	const std::string& LastManualMessage() const { return mLastManualMessage; }
	bool LastManualIsError() const { return mLastManualIsError; }

#ifdef PVZ_RELAY_ONLINE
	bool RequestSync(LawnApp& theApp, Trigger theTrigger, const RelayOnline::Server* theExplicitServer = nullptr);
#else
	bool RequestSync(LawnApp&, Trigger, const void* = nullptr) { return false; }
#endif
	void Poll(LawnApp& theApp);
	void DrawToast(LawnApp& theApp, Sexy::Graphics* g) const;
	void ResetOnUnbind();

private:
#ifdef PVZ_RELAY_ONLINE
	std::unique_ptr<RelayOnline::ProfileSyncQuery> mActiveQuery;
#endif
	bool mActiveManual = false;
	std::uint64_t mCapturedChangeSeq = 0;
	std::uint64_t mSyncedChangeSeq = 0;
	std::uint64_t mLastAutoAttemptMs = 0;
	std::uint64_t mLastManualAttemptMs = 0;
	bool mMetaLoaded = false;
	std::int64_t mLastSyncAt = 0;
	std::uint64_t mLastRevision = 0;
	int mDeviceCount = 0;
	int mMaxDevices = 5;
	std::uint64_t mManualFeedbackSeq = 0;
	std::string mLastManualMessage;
	bool mLastManualIsError = false;
	std::string mToastText;
	std::uint64_t mToastUntilMs = 0;
};
