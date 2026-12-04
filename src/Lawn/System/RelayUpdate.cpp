#include "RelayUpdate.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cctype>
#include <sstream>

#if defined(__ANDROID__) && defined(PVZ_RELAY_ONLINE)
#include <SDL3/SDL.h>
#include <jni.h>
#endif

#ifdef PVZ_RELAY_ONLINE
extern "C"
{
	struct PvzOnlineUpdateCheck;
	struct PvzOnlineUpdateDownload;
	PvzOnlineUpdateCheck* pvz_online_update_check_open();
	void pvz_online_update_check_free(PvzOnlineUpdateCheck* check);
	std::ptrdiff_t pvz_online_update_check_poll(PvzOnlineUpdateCheck* check, unsigned char* buffer, std::size_t length);
	PvzOnlineUpdateDownload* pvz_online_update_download_open(const char* url, const char* destPath, const char* expectedSha256);
	void pvz_online_update_download_free(PvzOnlineUpdateDownload* dl);
	void pvz_online_update_download_progress(const PvzOnlineUpdateDownload* dl, std::uint64_t* downloaded, std::uint64_t* total);
	std::ptrdiff_t pvz_online_update_download_poll(PvzOnlineUpdateDownload* dl, unsigned char* buffer, std::size_t length);
}
#endif

namespace RelayUpdate
{
namespace
{
bool DecodeHex(std::string_view input, std::string& output)
{
	output.clear();
	if (input == "-")
		return true;
	if (input.empty() || input.size() % 2 != 0)
		return false;
	constexpr std::string_view digits = "0123456789abcdef";
	output.reserve(input.size() / 2);
	for (std::size_t i = 0; i < input.size(); i += 2)
	{
		const auto high = digits.find(static_cast<char>(std::tolower(static_cast<unsigned char>(input[i]))));
		const auto low = digits.find(static_cast<char>(std::tolower(static_cast<unsigned char>(input[i + 1]))));
		if (high == digits.npos || low == digits.npos)
			return false;
		output += static_cast<char>(high * 16 + low);
	}
	return true;
}

struct ReleaseVersion
{
	std::array<unsigned, 4> core{};
	std::string_view prerelease;
};

ReleaseVersion ParseVersion(std::string_view version)
{
	ReleaseVersion parsed;
	if (!version.empty() && (version.front() == 'v' || version.front() == 'V'))
		version.remove_prefix(1);
	version = version.substr(0, version.find('+'));
	const auto separator = version.find('-');
	if (separator != version.npos)
		parsed.prerelease = version.substr(separator + 1);
	version = version.substr(0, separator);
	for (auto& part : parsed.core)
	{
		if (version.empty())
			break;
		const auto dot = version.find('.');
		const auto number = version.substr(0, dot);
		const auto [end, error] = std::from_chars(number.data(), number.data() + number.size(), part);
		if (error != std::errc{} || end != number.data() + number.size() || dot == version.npos)
			break;
		version.remove_prefix(dot + 1);
	}
	return parsed;
}

constexpr bool IsDigit(char value)
{
	return value >= '0' && value <= '9';
}

constexpr int ComparePrerelease(std::string_view left, std::string_view right)
{
	if (left.empty() || right.empty())
		return int(left.empty()) - int(right.empty());
	while (!left.empty() && !right.empty())
	{
		const auto take = [](std::string_view& value) {
			const auto dot = value.find('.');
			const auto part = value.substr(0, dot);
			value = dot == value.npos ? std::string_view{} : value.substr(dot + 1);
			return part;
		};
		auto a = take(left);
		auto b = take(right);
		if (a.empty() || b.empty())
			return a.compare(b);
		const bool aNumeric = std::all_of(a.begin(), a.end(), IsDigit);
		const bool bNumeric = std::all_of(b.begin(), b.end(), IsDigit);
		if (aNumeric != bNumeric)
			return aNumeric ? -1 : 1;
		if (aNumeric)
		{
			a.remove_prefix(std::min(a.find_first_not_of('0'), a.size()));
			b.remove_prefix(std::min(b.find_first_not_of('0'), b.size()));
			if (a.size() != b.size())
				return a.size() < b.size() ? -1 : 1;
		}
		if (const int order = a.compare(b))
			return order;
	}
	return int(!left.empty()) - int(!right.empty());
}

static_assert(ComparePrerelease("rc.2", "rc.10") < 0);
static_assert(ComparePrerelease("rc.1", "rc1") < 0);
static_assert(ComparePrerelease("rc10", "rc2") < 0);
static_assert(ComparePrerelease("rc.10", "") < 0);

#if defined(__ANDROID__) && defined(PVZ_RELAY_ONLINE)
std::string AndroidGetUpdateCacheDir()
{
	auto* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
	auto activity = static_cast<jobject>(SDL_GetAndroidActivity());
	if (!env || !activity)
		return {};
	jclass clazz = env->GetObjectClass(activity);
	jmethodID method = env->GetMethodID(clazz, "getUpdateCacheDir", "()Ljava/lang/String;");
	if (!method)
	{
		env->DeleteLocalRef(clazz);
		env->DeleteLocalRef(activity);
		return {};
	}
	auto resultStr = static_cast<jstring>(env->CallObjectMethod(activity, method));
	std::string path;
	if (resultStr)
	{
		const char* utf = env->GetStringUTFChars(resultStr, nullptr);
		if (utf)
		{
			path = utf;
			env->ReleaseStringUTFChars(resultStr, utf);
		}
		env->DeleteLocalRef(resultStr);
	}
	env->DeleteLocalRef(clazz);
	env->DeleteLocalRef(activity);
	return path;
}

bool AndroidInstallApk(const std::string& apkPath)
{
	auto* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
	auto activity = static_cast<jobject>(SDL_GetAndroidActivity());
	if (!env || !activity)
		return false;
	jclass clazz = env->GetObjectClass(activity);
	jmethodID method = env->GetMethodID(clazz, "installApk", "(Ljava/lang/String;)Z");
	bool ok = false;
	if (method)
	{
		jstring jPath = env->NewStringUTF(apkPath.c_str());
		ok = env->CallBooleanMethod(activity, method, jPath) == JNI_TRUE;
		env->DeleteLocalRef(jPath);
	}
	env->DeleteLocalRef(clazz);
	env->DeleteLocalRef(activity);
	return ok;
}
#endif
}

const std::string& Manifest::PlatformUrl() const
{
#ifdef __ANDROID__
	return androidUrl;
#else
	return windowsUrl;
#endif
}

const std::string& Manifest::PlatformSha256() const
{
#ifdef __ANDROID__
	return androidSha256;
#else
	return windowsSha256;
#endif
}

int CompareVersions(std::string_view left, std::string_view right)
{
	const auto a = ParseVersion(left);
	const auto b = ParseVersion(right);
	if (a.core != b.core)
		return a.core < b.core ? -1 : 1;
	return ComparePrerelease(a.prerelease, b.prerelease);
}

struct Manager::State
{
#ifdef PVZ_RELAY_ONLINE
	std::unique_ptr<PvzOnlineUpdateCheck, decltype(&pvz_online_update_check_free)> check{nullptr, pvz_online_update_check_free};
	std::unique_ptr<PvzOnlineUpdateDownload, decltype(&pvz_online_update_download_free)> download{nullptr, pvz_online_update_download_free};
	std::string checkBuffer;
#endif
	std::string destPath;
};

Manager::Manager() : mState(std::make_unique<State>()) {}

Manager::~Manager() = default;

void Manager::StartCheck(std::string_view localVersion)
{
	mLocalVersion = std::string(localVersion);
#ifdef PVZ_RELAY_ONLINE
	mStatus = Status::Checking;
	mState->checkBuffer.assign(131072, '\0');
	mState->check.reset(pvz_online_update_check_open());
	if (!mState->check)
		mStatus = Status::CheckFailed;
#else
	mStatus = Status::CheckFailed;
#endif
}

void Manager::Poll()
{
#ifdef PVZ_RELAY_ONLINE
	if (mStatus == Status::Checking && mState->check)
	{
		auto& buffer = mState->checkBuffer;
		const auto count = pvz_online_update_check_poll(mState->check.get(),
			reinterpret_cast<unsigned char*>(buffer.data()), buffer.size());
		if (count != 0)
		{
			mState->check.reset();
			std::string response;
			if (count > 0 && static_cast<std::size_t>(count) <= buffer.size())
				response.assign(buffer.data(), static_cast<std::size_t>(count));
			else
				response = "ERR UNAVAILABLE\n";

			if (response.starts_with("OK\n"))
			{
				std::istringstream fields(response.substr(3));
				std::string verHex, winUrlHex, winSha, apkUrlHex, apkSha, logHex, extra;
				int minProto = 0;
				Manifest parsed;
				if ((fields >> verHex >> minProto >> winUrlHex >> winSha >> apkUrlHex >> apkSha >> logHex) &&
					!(fields >> extra) &&
					DecodeHex(verHex, parsed.latestVersion) &&
					DecodeHex(winUrlHex, parsed.windowsUrl) &&
					DecodeHex(apkUrlHex, parsed.androidUrl) &&
					DecodeHex(logHex, parsed.changelog))
				{
					parsed.windowsSha256 = std::move(winSha);
					parsed.androidSha256 = std::move(apkSha);
					mManifest = std::move(parsed);
					if (CompareVersions(mLocalVersion, mManifest.latestVersion) < 0)
						mStatus = Status::OptionalAvailable;
					else
						mStatus = Status::UpToDate;
				}
				else
					mStatus = Status::CheckFailed;
			}
			else
			{
				mStatus = Status::CheckFailed;
			}
		}
	}

#endif
#if defined(__ANDROID__) && defined(PVZ_RELAY_ONLINE)
	if (mInstallState == InstallState::Downloading && mState->download)
	{
		pvz_online_update_download_progress(mState->download.get(), &mDownloadedBytes, &mTotalBytes);
		std::array<unsigned char, 256> buf{};
		const auto count = pvz_online_update_download_poll(mState->download.get(), buf.data(), buf.size());
		if (count != 0)
		{
			mState->download.reset();
			std::string response;
			if (count > 0 && static_cast<std::size_t>(count) <= buf.size())
				response.assign(reinterpret_cast<const char*>(buf.data()), static_cast<std::size_t>(count));
			else
				response = "ERR UNAVAILABLE\n";

			if (response == "OK\n")
			{
				if (AndroidInstallApk(mState->destPath))
				{
					mInstallState = InstallState::Idle;
				}
				else
				{
					mInstallError = "INSTALL_FAILED";
					mInstallState = InstallState::Failed;
				}

			}
			else
			{
				if (response.starts_with("ERR ") && response.ends_with('\n'))
					mInstallError = response.substr(4, response.size() - 5);
				else
					mInstallError = "UNAVAILABLE";
				mInstallState = InstallState::Failed;
			}
		}
	}

#endif
}

bool Manager::StartInstall(std::string& error)
{
#if defined(__ANDROID__) && defined(PVZ_RELAY_ONLINE)
	if (mInstallState == InstallState::Downloading)
		return true;

	const auto& url = mManifest.PlatformUrl();
	const auto& sha = mManifest.PlatformSha256();
	if (url.empty() || sha.size() != 64)
	{
		error = "INVALID_MANIFEST";
		mInstallError = error;
		mInstallState = InstallState::Failed;
		return false;
	}

	const auto cacheDir = AndroidGetUpdateCacheDir();
	if (cacheDir.empty())
	{
		error = "IO";
		mInstallError = error;
		mInstallState = InstallState::Failed;
		return false;
	}
	mState->destPath = cacheDir + "/pvz-relay-update.apk";

	mInstallError.clear();
	mDownloadedBytes = 0;
	mTotalBytes = 0;
	mState->download.reset(pvz_online_update_download_open(url.c_str(), mState->destPath.c_str(), sha.c_str()));
	if (!mState->download)
	{
		error = "UNAVAILABLE";
		mInstallError = error;
		mInstallState = InstallState::Failed;
		return false;
	}
	mInstallState = InstallState::Downloading;
	return true;
#else
	error = "UNAVAILABLE";
	mInstallError = error;
	mInstallState = InstallState::Failed;
	return false;
#endif
}

void Manager::CancelInstall()
{
#ifdef PVZ_RELAY_ONLINE
	if (mInstallState == InstallState::Downloading)
	{
		mState->download.reset();
		mInstallState = InstallState::Idle;
		mInstallError.clear();
	}
#endif
}
}
