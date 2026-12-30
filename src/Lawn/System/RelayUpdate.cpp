#include "RelayUpdate.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cctype>
#include <sstream>

#ifdef PVZ_RELAY_ONLINE
#include <SDL3/SDL.h>
#ifdef __ANDROID__
#include <jni.h>
#endif
#endif

#ifdef PVZ_RELAY_ONLINE
extern "C"
{
	struct PvzOnlineUpdateCheck;
	struct PvzOnlineUpdateDownload;
	PvzOnlineUpdateCheck* pvz_online_update_check_open(const char* ifNoneMatch);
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

constexpr bool IsHexDigit(char value)
{
	return (value >= '0' && value <= '9') ||
		(value >= 'a' && value <= 'f') ||
		(value >= 'A' && value <= 'F');
}

std::string_view TrimAscii(std::string_view value)
{
	while (!value.empty() && std::isspace(static_cast<unsigned char>(value.front())))
		value.remove_prefix(1);
	while (!value.empty() && std::isspace(static_cast<unsigned char>(value.back())))
		value.remove_suffix(1);
	return value;
}

bool IsValidSha256Hex(std::string_view value)
{
	value = TrimAscii(value);
	return value.size() == 64 && std::all_of(value.begin(), value.end(), IsHexDigit);
}

#if defined(__ANDROID__) && defined(PVZ_RELAY_ONLINE)
struct AndroidJniActivity
{
	JNIEnv* env = nullptr;
	jobject activity = nullptr;
	jclass clazz = nullptr;

	AndroidJniActivity()
	{
		env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
		activity = static_cast<jobject>(SDL_GetAndroidActivity());
		if (env && activity)
			clazz = env->GetObjectClass(activity);
	}

	~AndroidJniActivity()
	{
		if (env)
		{
			if (clazz)
				env->DeleteLocalRef(clazz);
			if (activity)
				env->DeleteLocalRef(activity);
		}
	}

	explicit operator bool() const { return env && activity && clazz; }
};

std::string AndroidCallStringMethod(const char* methodName, const char* arg)
{
	AndroidJniActivity jni;
	if (!jni)
		return {};
	jmethodID method = jni.env->GetMethodID(jni.clazz, methodName, "(Ljava/lang/String;)Ljava/lang/String;");
	if (!method)
		return {};
	jstring jArg = jni.env->NewStringUTF(arg);
	auto resultStr = static_cast<jstring>(jni.env->CallObjectMethod(jni.activity, method, jArg));
	jni.env->DeleteLocalRef(jArg);
	std::string result;
	if (resultStr)
	{
		const char* utf = jni.env->GetStringUTFChars(resultStr, nullptr);
		if (utf)
		{
			result = utf;
			jni.env->ReleaseStringUTFChars(resultStr, utf);
		}
		jni.env->DeleteLocalRef(resultStr);
	}
	return result;
}

std::string AndroidGetUpdateTargetApkPath(const std::string& version)
{
	return AndroidCallStringMethod("getUpdateTargetApkPath", version.c_str());
}

bool AndroidStartVerifyCachedApk(const std::string& apkPath, const std::string& expectedSha256)
{
	AndroidJniActivity jni;
	if (!jni)
		return false;
	jmethodID method = jni.env->GetMethodID(jni.clazz, "startVerifyCachedApk", "(Ljava/lang/String;Ljava/lang/String;)Z");
	if (!method)
		return false;
	jstring jPath = jni.env->NewStringUTF(apkPath.c_str());
	jstring jSha = jni.env->NewStringUTF(expectedSha256.c_str());
	const bool started = jni.env->CallBooleanMethod(jni.activity, method, jPath, jSha) == JNI_TRUE;
	jni.env->DeleteLocalRef(jSha);
	jni.env->DeleteLocalRef(jPath);
	return started;
}

int AndroidPollVerifyCachedApkResult()
{
	AndroidJniActivity jni;
	if (!jni)
		return 2;
	jmethodID method = jni.env->GetMethodID(jni.clazz, "pollVerifyCachedApkResult", "()I");
	if (!method)
		return 2;
	return static_cast<int>(jni.env->CallIntMethod(jni.activity, method));
}

void AndroidCancelVerifyCachedApk()
{
	AndroidJniActivity jni;
	if (!jni)
		return;
	jmethodID method = jni.env->GetMethodID(jni.clazz, "cancelVerifyCachedApk", "()V");
	if (method)
		jni.env->CallVoidMethod(jni.activity, method);
}

void AndroidCleanupOldUpdates(const std::string& keepApkPath)
{
	AndroidJniActivity jni;
	if (!jni)
		return;
	jmethodID method = jni.env->GetMethodID(jni.clazz, "cleanupOldUpdates", "(Ljava/lang/String;)V");
	if (!method)
		return;
	jstring jKeep = jni.env->NewStringUTF(keepApkPath.c_str());
	jni.env->CallVoidMethod(jni.activity, method, jKeep);
	jni.env->DeleteLocalRef(jKeep);
}

void AndroidBeginUpdateDownload()
{
	AndroidJniActivity jni;
	if (!jni)
		return;
	jmethodID method = jni.env->GetMethodID(jni.clazz, "beginUpdateDownload", "()V");
	if (method)
		jni.env->CallVoidMethod(jni.activity, method);
}

void AndroidEndUpdateDownload()
{
	AndroidJniActivity jni;
	if (!jni)
		return;
	jmethodID method = jni.env->GetMethodID(jni.clazz, "endUpdateDownload", "()V");
	if (method)
		jni.env->CallVoidMethod(jni.activity, method);
}

struct AndroidDownloadGuard
{
	bool active = false;

	AndroidDownloadGuard() = default;
	AndroidDownloadGuard(const AndroidDownloadGuard&) = delete;
	AndroidDownloadGuard& operator=(const AndroidDownloadGuard&) = delete;

	void Acquire()
	{
		if (!active)
		{
			AndroidBeginUpdateDownload();
			active = true;
		}
	}

	void Release()
	{
		if (active)
		{
			active = false;
			AndroidEndUpdateDownload();
		}
	}

	~AndroidDownloadGuard()
	{
		Release();
	}
};

bool AndroidInstallApk(const std::string& apkPath)
{
	AndroidJniActivity jni;
	if (!jni)
		return false;
	jmethodID method = jni.env->GetMethodID(jni.clazz, "installApk", "(Ljava/lang/String;)Z");
	if (!method)
		return false;
	jstring jPath = jni.env->NewStringUTF(apkPath.c_str());
	const bool ok = jni.env->CallBooleanMethod(jni.activity, method, jPath) == JNI_TRUE;
	jni.env->DeleteLocalRef(jPath);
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
#ifdef __ANDROID__
	AndroidDownloadGuard downloadGuard;
#endif
	std::unique_ptr<PvzOnlineUpdateDownload, decltype(&pvz_online_update_download_free)> download{nullptr, pvz_online_update_download_free};
	std::string checkBuffer;
#endif
	std::string destPath;
	std::string installUrl;
	std::string installSha;

	void ResetDownload()
	{
#ifdef PVZ_RELAY_ONLINE
		download.reset();
#ifdef __ANDROID__
		downloadGuard.Release();
#endif
#endif
	}

#if defined(__ANDROID__) && defined(PVZ_RELAY_ONLINE)
	bool BeginDownload(std::string& error, InstallState& installState, std::string& installError,
		std::uint64_t& downloadedBytes, std::uint64_t& totalBytes)
	{
		if (!IsValidSha256Hex(installSha))
		{
			error = "INVALID_MANIFEST";
			installError = error;
			installState = InstallState::Failed;
			return false;
		}
		installError.clear();
		downloadedBytes = 0;
		totalBytes = 0;
		downloadGuard.Acquire();
		download.reset(pvz_online_update_download_open(installUrl.c_str(), destPath.c_str(), installSha.c_str()));
		if (!download)
		{
			downloadGuard.Release();
			error = "UNAVAILABLE";
			installError = error;
			installState = InstallState::Failed;
			return false;
		}
		installState = InstallState::Downloading;
		return true;
	}
#endif
};

Manager::Manager() : mState(std::make_unique<State>()) {}

Manager::~Manager() = default;

void Manager::StartCheck(std::string_view localVersion)
{
	if (mStatus == Status::Checking)
		return;
	mLocalVersion = std::string(localVersion);
	CheckNow();
}

void Manager::CheckNow()
{
	if (mStatus == Status::Checking)
		return;
	mConsecutiveFailures = 0;
	BeginCheck();
}

void Manager::CheckOnSceneChange()
{
#ifdef PVZ_RELAY_ONLINE
	const auto now = SDL_GetTicks();
	if (mStatus != Status::Idle && mStatus != Status::Checking &&
		(!mHasCachedManifest || now - mLastCheckTime >= 180000) &&
		(!mConsecutiveFailures || now >= mNextPollTime))
		BeginCheck();
#endif
}

void Manager::CheckFailed()
{
	mStatus = Status::CheckFailed;
#ifdef PVZ_RELAY_ONLINE
	constexpr unsigned delays[] = {60000, 180000, 600000};
	mConsecutiveFailures = std::min(3u, mConsecutiveFailures + 1);
	mNextPollTime = SDL_GetTicks() + delays[mConsecutiveFailures - 1];
#endif
}

void Manager::BeginCheck(bool retry)
{
#ifdef PVZ_RELAY_ONLINE
	if (mState->check || mInstallState == InstallState::Verifying || mInstallState == InstallState::Downloading)
		return;
	mUnconditionalRetry = retry;
	mStatus = Status::Checking;
	mState->checkBuffer.resize(140 * 1024);
	const char* validator = mHasCachedManifest && !mCachedEtag.empty() ? mCachedEtag.c_str() : nullptr;
	mState->check.reset(pvz_online_update_check_open(validator));
	if (!mState->check)
		CheckFailed();
#else
	mStatus = Status::CheckFailed;
#endif
}

void Manager::Poll(bool dialogOpen)
{
#ifdef PVZ_RELAY_ONLINE
	// Keep the displayed version and the installer target identical.
	const auto now = SDL_GetTicks();
	if (!dialogOpen && mNextPollTime && now >= mNextPollTime && mStatus != Status::Checking)
		BeginCheck();
	if (!dialogOpen && mStatus == Status::Checking && mState->check)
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

			bool success = false;
			if (response.starts_with("NOT_MODIFIED\n"))
			{
				if (!mHasCachedManifest || mCachedEtag.empty())
				{
					mCachedEtag.clear();
					if (!mUnconditionalRetry)
					{
						BeginCheck(true);
						return;
					}
				}
				else
				{
					std::istringstream fields(response);
					std::string status, token, tag;
					success = (fields >> status >> token) && DecodeHex(token, tag);
					if (success && !tag.empty())
						mCachedEtag = std::move(tag);
				}
			}
			else if (response.starts_with("OK\n"))
			{
				std::istringstream fields(response.substr(3));
				std::string verHex, winUrlHex, apkUrlHex, logHex, tagHex, tag, extra;
				int minProto = 0;
				Manifest parsed;
				if ((fields >> verHex >> minProto >> winUrlHex >> parsed.windowsSha256 >> apkUrlHex >>
					parsed.androidSha256 >> logHex >> tagHex) && !(fields >> extra) &&
					DecodeHex(verHex, parsed.latestVersion) && !parsed.latestVersion.empty() &&
					DecodeHex(winUrlHex, parsed.windowsUrl) && DecodeHex(apkUrlHex, parsed.androidUrl) &&
					DecodeHex(logHex, parsed.changelog) && DecodeHex(tagHex, tag))
				{
					const bool changed = mCachedManifest.latestVersion != parsed.latestVersion;
					mCachedManifest = std::move(parsed);
					mCachedEtag = std::move(tag);
					mHasCachedManifest = success = true;
					if (changed)
						mPendingAutoPopup = HasUpdate() && mCachedManifest.latestVersion != mDismissedVersion;
#ifdef __ANDROID__
					if (changed && mInstallState != InstallState::Verifying && mInstallState != InstallState::Downloading)
						AndroidCleanupOldUpdates(HasUpdate() ? AndroidGetUpdateTargetApkPath(mCachedManifest.latestVersion) : "");
#endif
				}
			}
			if (success)
			{
				mStatus = HasUpdate() ? Status::OptionalAvailable : Status::UpToDate;
				mConsecutiveFailures = 0;
				mLastCheckTime = now;
				mNextPollTime = now + 540000 + SDL_rand(120001);
			}
			else
				CheckFailed();
		}
	}

#endif
#if defined(__ANDROID__) && defined(PVZ_RELAY_ONLINE)
	if (mInstallState == InstallState::Verifying)
	{
		const int verifyResult = AndroidPollVerifyCachedApkResult();
		if (verifyResult == 1)
		{
			AndroidCleanupOldUpdates(mState->destPath);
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
		else if (verifyResult == 2)
		{
			std::string error;
			mState->BeginDownload(error, mInstallState, mInstallError, mDownloadedBytes, mTotalBytes);
		}
	}

	if (mInstallState == InstallState::Downloading && mState->download)
	{
		pvz_online_update_download_progress(mState->download.get(), &mDownloadedBytes, &mTotalBytes);
		std::array<unsigned char, 256> buf{};
		const auto count = pvz_online_update_download_poll(mState->download.get(), buf.data(), buf.size());
		if (count != 0)
		{
			mState->ResetDownload();
			std::string response;
			if (count > 0 && static_cast<std::size_t>(count) <= buf.size())
				response.assign(reinterpret_cast<const char*>(buf.data()), static_cast<std::size_t>(count));
			else
				response = "ERR UNAVAILABLE\n";

			if (response == "OK\n")
			{
				AndroidCleanupOldUpdates(mState->destPath);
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
	if (mInstallState == InstallState::Verifying || mInstallState == InstallState::Downloading)
		return true;

	const auto& url = mCachedManifest.PlatformUrl();
	const auto sha = TrimAscii(mCachedManifest.PlatformSha256());
	if (url.empty())
	{
		error = "INVALID_MANIFEST";
		mInstallError = error;
		mInstallState = InstallState::Failed;
		return false;
	}

	const auto destPath = AndroidGetUpdateTargetApkPath(mCachedManifest.latestVersion);
	if (destPath.empty())
	{
		error = "IO";
		mInstallError = error;
		mInstallState = InstallState::Failed;
		return false;
	}
	mState->destPath = destPath;
	mState->installUrl = url;
	mState->installSha = std::string(sha);

	if (IsValidSha256Hex(sha) && AndroidStartVerifyCachedApk(mState->destPath, mState->installSha))
	{
		mInstallError.clear();
		mDownloadedBytes = 0;
		mTotalBytes = 0;
		mInstallState = InstallState::Verifying;
		return true;
	}

	return mState->BeginDownload(error, mInstallState, mInstallError, mDownloadedBytes, mTotalBytes);
#else
	error = "UNAVAILABLE";
	mInstallError = error;
	mInstallState = InstallState::Failed;
	return false;
#endif
}

void Manager::CancelInstall()
{
#if defined(__ANDROID__) && defined(PVZ_RELAY_ONLINE)
	if (mInstallState == InstallState::Verifying)
	{
		AndroidCancelVerifyCachedApk();
		mInstallState = InstallState::Idle;
		mInstallError.clear();
		return;
	}
#endif
#ifdef PVZ_RELAY_ONLINE
	if (mInstallState == InstallState::Downloading)
	{
		mState->ResetDownload();
		mInstallState = InstallState::Idle;
		mInstallError.clear();
	}
#endif
}
}
