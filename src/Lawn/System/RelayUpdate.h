#pragma once

#include "RelayOnline.h"
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

namespace RelayUpdate
{
struct Manifest
{
	std::string latestVersion;
	int minProtocol = 0;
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
	ForceRequired,
	CheckFailed
};

enum class InstallState
{
	Idle,
	Downloading,
	Extracting,
	ReadyToRestart,
	Failed
};

int CompareVersions(std::string_view left, std::string_view right);

class Manager
{
public:
	Manager();
	~Manager();

	void StartCheck(std::string_view localVersion, int localProtocol, const RelayOnline::Server& server);
	void Poll();

	bool StartInstall(std::string& error);
	void CancelInstall();

	Status GetStatus() const { return mStatus; }
	InstallState GetInstallState() const { return mInstallState; }
	const Manifest& GetManifest() const { return mManifest; }
	const std::string& GetInstallError() const { return mInstallError; }
	std::uint64_t DownloadedBytes() const { return mDownloadedBytes; }
	std::uint64_t TotalBytes() const { return mTotalBytes; }
	bool ShouldExitApp() const { return mShouldExitApp; }

private:
	struct State;
	std::unique_ptr<State> mState;

	std::string mLocalVersion;
	int mLocalProtocol = 0;
	Status mStatus = Status::Idle;
	InstallState mInstallState = InstallState::Idle;
	Manifest mManifest;
	std::string mInstallError;
	std::uint64_t mDownloadedBytes = 0;
	std::uint64_t mTotalBytes = 0;
	bool mShouldExitApp = false;
};
}
