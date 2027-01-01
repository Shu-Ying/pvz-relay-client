#include "RelayProfileSync.h"
#include "RelayQuickChatStore.h"
#include "BattleHud.h"
#include "PlayerInfo.h"
#include "../Board.h"
#include "../../LawnApp.h"
#include "../../Resources.h"
#include "graphics/Font.h"
#include "graphics/Graphics.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <format>

namespace
{
std::string FormatManualSyncError(LawnApp& app, const RelayCloudSave::ProfileSyncResult& res)
{
	if (res.error == "INVALID_KEY")
		return app.GetString("RELAY_PROFILE_SYNC_ERR_INVALID_KEY", "Cloud save key is invalid. Please rebind.");
	if (res.error == "BANNED")
		return app.GetString("RELAY_PROFILE_SYNC_ERR_BANNED", "Cloud save access has been banned.");
	if (res.error == "DEVICE_LIMIT_EXCEEDED")
		return app.GetString("RELAY_PROFILE_SYNC_ERR_DEVICE_LIMIT",
			"Device limit reached (5 devices). Message the bot '/pvz 重置密钥' to clear old devices.");
	if (res.error == "RATE_LIMITED")
	{
		if (res.retryAfterSec > 0)
			return std::vformat(app.GetString("RELAY_PROFILE_SYNC_ERR_RATE_LIMITED_SEC", "Syncing too frequently. Try again in {}s."),
				std::make_format_args(res.retryAfterSec));
		return app.GetString("RELAY_PROFILE_SYNC_ERR_RATE_LIMITED", "Syncing too frequently. Please try again later.");
	}
	if (res.error == "PROFILE_SYNC_DISABLED")
		return app.GetString("RELAY_PROFILE_SYNC_ERR_DISABLED", "Profile sync is not enabled on this server.");
	if (res.error == "TIMEOUT")
		return app.GetString("RELAY_PROFILE_SYNC_ERR_TIMEOUT", "Profile sync timed out. Please try again.");
	if (res.error == "PAYLOAD_TOO_LARGE")
		return app.GetString("RELAY_PROFILE_SYNC_ERR_TOO_LARGE", "Profile data exceeds the sync size limit.");
	if (res.error == "SERVER_PASSWORD")
		return app.GetString("RELAY_PROFILE_SYNC_ERR_PASSWORD", "Server password is required for profile sync.");
	return app.GetString("RELAY_PROFILE_SYNC_ERR_NETWORK", "Profile sync failed due to a network error.");
}
} // namespace

std::uint64_t RelayProfileSync::LocalChangeSeq(PlayerInfo& theProfile)
{
	RelayQuickChatStore::Global().EnsureLoaded();
	return theProfile.GetPlantStarSave().ChangeSeq()
		+ theProfile.GetCustomMinigameSave().ChangeSeq()
		+ RelayQuickChatStore::Global().ChangeSeq();
}

bool RelayProfileSync::IsSyncing() const
{
#ifdef PVZ_RELAY_ONLINE
	return mActiveQuery != nullptr;
#else
	return false;
#endif
}

bool RelayProfileSync::IsDirty(LawnApp& theApp) const
{
	PlayerInfo* profile = theApp.RealPlayerProfile();
	if (!profile)
		return false;
	return LocalChangeSeq(*profile) > mSyncedChangeSeq;
}

std::uint64_t RelayProfileSync::ManualCooldownRemainingMs() const
{
	if (!mLastManualAttemptMs)
		return 0;
	const auto now = SDL_GetTicks();
	const auto elapsed = now >= mLastManualAttemptMs ? now - mLastManualAttemptMs : 0;
	return elapsed < ManualCooldownMs ? (ManualCooldownMs - elapsed) : 0;
}

void RelayProfileSync::EnsureMetaLoaded()
{
	if (mMetaLoaded)
		return;
	mMetaLoaded = true;
#ifdef PVZ_RELAY_ONLINE
	RelayOnline::GetProfileSyncMeta(mLastSyncAt, mLastRevision);
#endif
}

void RelayProfileSync::ResetOnUnbind()
{
#ifdef PVZ_RELAY_ONLINE
	mActiveQuery.reset();
#endif
	mActiveManual = false;
	mLastSyncAt = 0;
	mLastRevision = 0;
	mDeviceCount = 0;
	mLastManualMessage.clear();
	mLastManualIsError = false;
}

#ifdef PVZ_RELAY_ONLINE
bool RelayProfileSync::RequestSync(LawnApp& theApp, Trigger theTrigger, const RelayOnline::Server* theExplicitServer)
{
	if (mActiveQuery)
		return false;
	EnsureMetaLoaded();
	RelayOnline::EnsureCloudSettingsLoaded();
	if (!RelayOnline::HasCloudSaveKey())
		return false;

	PlayerInfo* profile = theApp.RealPlayerProfile();
	if (!profile)
		return false;

	const auto now = SDL_GetTicks();
	if (theTrigger == Trigger::AutoPostMatch)
	{
		if (!IsDirty(theApp))
			return false;
		if (mLastAutoAttemptMs && now - mLastAutoAttemptMs < AutoCooldownMs)
			return false;
	}
	else if (theTrigger == Trigger::AutoLobby)
	{
		if (mLastAutoAttemptMs && now - mLastAutoAttemptMs < AutoCooldownMs)
			return false;
	}
	else if (theTrigger == Trigger::Manual)
	{
		if (ManualCooldownRemainingMs() > 0)
			return false;
	}

	RelayOnline::Server server;
	if (theExplicitServer && !theExplicitServer->address.empty())
		server = *theExplicitServer;
	else
	{
		server = RelayOnline::Selected();
		if (server.address.empty() && !RelayOnline::OfficialServers().empty())
			server = RelayOnline::OfficialServers().front();
	}
	if (server.address.empty() || !server.IsOfficial())
		return false;

	auto& starSave = profile->GetPlantStarSave();
	auto& minigameSave = profile->GetCustomMinigameSave();
	RelayQuickChatStore::Global().EnsureLoaded();
	RelayCloudSave::ProfilePayload payload;
	payload.plantStars = starSave.ExportCounters();
	payload.customMinigames = minigameSave.ExportRecords();
	payload.quickChat = RelayQuickChatStore::Global().ExportForSync();

	mCapturedChangeSeq = LocalChangeSeq(*profile);
	mActiveManual = (theTrigger == Trigger::Manual);
	if (mActiveManual)
		mLastManualAttemptMs = now;
	else
		mLastAutoAttemptMs = now;
	mActiveQuery = std::make_unique<RelayOnline::ProfileSyncQuery>(server, RelayOnline::CloudSaveKey(), payload);
	return true;
}
#endif

void RelayProfileSync::Poll(LawnApp& theApp)
{
#ifdef PVZ_RELAY_ONLINE
	if (!mActiveQuery)
		return;
	RelayCloudSave::ProfileSyncResult res;
	if (!mActiveQuery->Poll(res))
		return;
	mActiveQuery.reset();

	const bool wasManual = mActiveManual;
	mActiveManual = false;
	if (res.ok)
	{
		RelayOnline::ClearCloudSaveKeyInvalid();
		bool starsMerged = false;
		bool minigamesMerged = false;
		RelayQuickChatStore::Global().EnsureLoaded();
		const bool quickChatMerged = RelayQuickChatStore::Global().MergeFromRemote(res.profile.quickChat);
		if (PlayerInfo* profile = theApp.RealPlayerProfile())
		{
			starsMerged = profile->GetPlantStarSave().MergeCounters(res.profile.plantStars);
			minigamesMerged = profile->GetCustomMinigameSave().MergeRecords(res.profile.customMinigames);
			if (mCapturedChangeSeq == LocalChangeSeq(*profile))
				mSyncedChangeSeq = mCapturedChangeSeq;
		}
		if (starsMerged && theApp.mBoard)
		{
			theApp.mBoard->RefreshPlanternAuras();
			theApp.mBoard->RebuildPumpkinAuras();
			theApp.mBoard->RebuildFlowerPotSupport();
		}
		if (res.updatedAt > 0)
			mLastSyncAt = res.updatedAt;
		mLastRevision = res.revision;
		if (res.deviceCount > 0)
			mDeviceCount = res.deviceCount;
		if (res.maxDevices > 0)
			mMaxDevices = res.maxDevices;
		RelayOnline::SetProfileSyncMeta(mLastSyncAt, mLastRevision);

		const bool anyMerged = starsMerged || minigamesMerged || quickChatMerged;
		if (wasManual)
		{
			mLastManualIsError = false;
			mLastManualMessage = anyMerged
				? theApp.GetString("RELAY_PROFILE_SYNC_MERGED", "Synced! Merged latest plant stars and minigame progress.")
				: theApp.GetString("RELAY_PROFILE_SYNC_UP_TO_DATE", "Already up to date.");
			++mManualFeedbackSeq;
		}
		else if (anyMerged)
		{
			mToastText = theApp.GetString("RELAY_PROFILE_SYNC_TOAST",
				"Synced latest plant stars and minigame progress from cloud");
			mToastUntilMs = SDL_GetTicks() + ToastDurationMs;
		}
	}
	else
	{
		if (res.error == "INVALID_KEY")
			RelayOnline::MarkCloudSaveKeyInvalid("CLOUD_SAVE_INVALID_KEY");
		else if (res.error == "BANNED")
			RelayOnline::MarkCloudSaveKeyInvalid("CLOUD_SAVE_FORBIDDEN");
		if (wasManual)
		{
			mLastManualIsError = true;
			mLastManualMessage = FormatManualSyncError(theApp, res);
			++mManualFeedbackSeq;
		}
	}
#else
	(void)theApp;
#endif
}

void RelayProfileSync::DrawToast(LawnApp& theApp, Sexy::Graphics* g) const
{
	(void)theApp;
	if (mToastText.empty() || SDL_GetTicks() >= mToastUntilMs)
		return;
	constexpr int toastW = 340;
	constexpr int toastH = 26;
	const int x = (BOARD_WIDTH - toastW) / 2;
	constexpr int y = 14;
	BattleHud::DrawBeveledRect(g, x, y, toastW, toastH, 2, Color(26, 46, 24, 232));
	BattleHud::DrawBeveledOutline(g, x, y, toastW, toastH, 2, Color(142, 214, 118, 225));
	Sexy::Graphics tG(*g);
	tG.ClipRect(x + 6, y, toastW - 12, toastH);
	PvzpDrawString(&tG, mToastText, x + toastW / 2, y + 18, Sexy::FONT_BRIANNETOD12,
		Color(230, 255, 220), DS_ALIGN_CENTER);
}
