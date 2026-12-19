#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

namespace RelayUpdate
{
struct Manifest
{
	std::string latestVersion;
	std::string changelog;
	std::string windowsUrl;
	std::string windowsSha256;
	std::string androidUrl;
	std::string androidSha256;

	const std::string& PlatformUrl() const;
	const std::string& PlatformSha256() const;
};

enum class Status
{
	Idle,
	Checking,
	UpToDate,
	OptionalAvailable,
	CheckFailed
};

enum class InstallState
{
	Idle,
	Verifying,
	Downloading,
	Failed
};

int CompareVersions(std::string_view left, std::string_view right);

class Manager
{
public:
	Manager();
	~Manager();

	void StartCheck(std::string_view localVersion);
	void CheckOnSceneChange();
	void CheckNow();
	void Poll(bool dialogOpen);
	bool HasUpdate() const { return mHasCachedManifest && CompareVersions(mLocalVersion, mCachedManifest.latestVersion) < 0; }
	bool PendingPopup() const { return mPendingAutoPopup; }
	void PopupShown() { mPendingAutoPopup = false; }
	void Dismiss() { mDismissedVersion = mCachedManifest.latestVersion; mPendingAutoPopup = false; }

	bool StartInstall(std::string& error);
	void CancelInstall();

	Status GetStatus() const { return mStatus; }
	InstallState GetInstallState() const { return mInstallState; }
	const Manifest& GetManifest() const { return mCachedManifest; }
	const std::string& GetInstallError() const { return mInstallError; }
	std::uint64_t DownloadedBytes() const { return mDownloadedBytes; }
	std::uint64_t TotalBytes() const { return mTotalBytes; }

private:
	struct State;
	std::unique_ptr<State> mState;

	std::string mLocalVersion;
	Status mStatus = Status::Idle;
	InstallState mInstallState = InstallState::Idle;
	void BeginCheck(bool retry = false);
	void CheckFailed();
	Manifest mCachedManifest;
	std::string mCachedEtag, mDismissedVersion;
	bool mHasCachedManifest = false, mPendingAutoPopup = false, mUnconditionalRetry = false;
	std::uint64_t mLastCheckTime = 0, mNextPollTime = 0;
	unsigned mConsecutiveFailures = 0;
	std::string mInstallError;
	std::uint64_t mDownloadedBytes = 0;
	std::uint64_t mTotalBytes = 0;
};
}
