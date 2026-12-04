#include "RelayUpdate.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <filesystem>
#include <format>
#include <fstream>
#include <sstream>
#include <thread>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#if defined(__ANDROID__) && defined(PVZ_RELAY_ONLINE)
#include <SDL3/SDL.h>
#include <jni.h>
#endif

#ifdef PVZ_RELAY_ONLINE
extern "C"
{
	struct PvzOnlineUpdateCheck;
	struct PvzOnlineUpdateDownload;
	std::uint32_t pvz_online_protocol_version();
	PvzOnlineUpdateCheck* pvz_online_update_check_open(const char* address, bool allowInsecure);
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

std::array<int, 4> ParseVersionParts(std::string_view version)
{
	std::array<int, 4> parts{};
	if (!version.empty() && (version.front() == 'v' || version.front() == 'V'))
		version.remove_prefix(1);
	for (std::size_t i = 0; i < parts.size() && !version.empty(); ++i)
	{
		int value = 0;
		const auto [ptr, ec] = std::from_chars(version.data(), version.data() + version.size(), value);
		if (ec != std::errc{})
			break;
		parts[i] = value;
		version.remove_prefix(static_cast<std::size_t>(ptr - version.data()));
		if (version.empty() || version.front() != '.')
			break;
		version.remove_prefix(1);
	}
	return parts;
}

#ifdef _WIN32
std::wstring Utf8ToWide(std::string_view text)
{
	if (text.empty())
		return {};
	const int needed = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
	if (needed <= 0)
		return {};
	std::wstring wide(static_cast<std::size_t>(needed), L'\0');
	MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), needed);
	return wide;
}

std::string WideToUtf8(std::wstring_view text)
{
	if (text.empty())
		return {};
	const int needed = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
	if (needed <= 0)
		return {};
	std::string utf8(static_cast<std::size_t>(needed), '\0');
	WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), utf8.data(), needed, nullptr, nullptr);
	return utf8;
}

std::filesystem::path ExecutablePath()
{
	std::wstring buffer(MAX_PATH, L'\0');
	for (;;)
	{
		const DWORD count = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
		if (count == 0)
			return {};
		if (count < buffer.size())
		{
			buffer.resize(count);
			return std::filesystem::path(buffer);
		}
		buffer.resize(buffer.size() * 2);
	}
}

std::string EscapePowerShellSingleQuoted(std::string_view input)
{
	std::string out;
	out.reserve(input.size() + 8);
	for (char ch : input)
	{
		if (ch == '\'')
			out += "''";
		else
			out += ch;
	}
	return out;
}

bool ExtractZipAndLaunchUpdater(const std::filesystem::path& zipPath,
	const std::filesystem::path& installDir,
	const std::filesystem::path& stagingDir,
	const std::filesystem::path& exeName,
	std::string& error)
{
	std::error_code ec;
	std::filesystem::remove_all(stagingDir, ec);
	std::filesystem::create_directories(stagingDir, ec);
	if (ec)
	{
		error = "IO";
		return false;
	}

	const std::string psCommand = std::format(
		"powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -Command "
		"\"Expand-Archive -LiteralPath '{}' -DestinationPath '{}' -Force\"",
		EscapePowerShellSingleQuoted(WideToUtf8(zipPath.wstring())),
		EscapePowerShellSingleQuoted(WideToUtf8(stagingDir.wstring())));
	std::wstring cmdLine = Utf8ToWide(psCommand);

	STARTUPINFOW si{};
	si.cb = sizeof(si);
	PROCESS_INFORMATION pi{};
	if (!CreateProcessW(nullptr, cmdLine.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
	{
		error = "EXTRACT_FAILED";
		return false;
	}
	WaitForSingleObject(pi.hProcess, INFINITE);
	DWORD exitCode = 1;
	GetExitCodeProcess(pi.hProcess, &exitCode);
	CloseHandle(pi.hThread);
	CloseHandle(pi.hProcess);

	if (exitCode != 0 || std::filesystem::is_empty(stagingDir, ec))
	{
		error = "EXTRACT_FAILED";
		return false;
	}

	const auto updateDir = installDir / "temp" / "update";
	const auto batPath = updateDir / "updater.bat";
	{
		std::ofstream out(batPath, std::ios::binary | std::ios::trunc);
		if (!out)
		{
			error = "IO";
			return false;
		}
		out << "@echo off\r\n"
			<< "setlocal EnableExtensions\r\n"
			<< "set \"PID=%~1\"\r\n"
			<< "set \"INSTALL_DIR=%~2\"\r\n"
			<< "set \"STAGING_DIR=%~3\"\r\n"
			<< "set \"EXE_NAME=%~4\"\r\n"
			<< "if \"%EXE_NAME%\"==\"\" set \"EXE_NAME=pvz-portable.exe\"\r\n"
			<< "set \"UPDATE_DIR=%INSTALL_DIR%\\temp\\update\"\r\n\r\n"
			<< "set /a TRIES=0\r\n"
			<< ":wait_loop\r\n"
			<< "tasklist /FI \"PID eq %PID%\" /NH 2>nul | findstr /R \"\\<%PID%\\>\" >nul\r\n"
			<< "if errorlevel 1 goto copy_files\r\n"
			<< "set /a TRIES+=1\r\n"
			<< "if %TRIES% GEQ 30 exit /b 1\r\n"
			<< "timeout /t 1 /nobreak >nul\r\n"
			<< "goto wait_loop\r\n\r\n"
			<< ":copy_files\r\n"
			<< "robocopy \"%STAGING_DIR%\" \"%INSTALL_DIR%\" /E /IS /IT /R:5 /W:1 /XD userdata saves /XF relay-servers.json pvz-relay-server.json settings.json config.json *.dat >nul\r\n"
			<< "if errorlevel 8 exit /b 1\r\n\r\n"
			<< "rmdir /s /q \"%STAGING_DIR%\" 2>nul\r\n"
			<< "del /f /q \"%UPDATE_DIR%\\update.zip\" 2>nul\r\n"
			<< "start \"\" /D \"%INSTALL_DIR%\" \"%INSTALL_DIR%\\%EXE_NAME%\"\r\n"
			<< "start \"\" /b cmd /c \"timeout /t 1 /nobreak >nul & rmdir /s /q \"%UPDATE_DIR%\" 2>nul\"\r\n"
			<< "exit /b 0\r\n";
	}

	const DWORD pid = GetCurrentProcessId();
	std::wstring batCmd = Utf8ToWide(std::format(
		"cmd.exe /c \"\"{}\" {} \"{}\" \"{}\" \"{}\"\"",
		WideToUtf8(batPath.wstring()),
		pid,
		WideToUtf8(installDir.wstring()),
		WideToUtf8(stagingDir.wstring()),
		WideToUtf8(exeName.wstring())));
	STARTUPINFOW batSi{};
	batSi.cb = sizeof(batSi);
	PROCESS_INFORMATION batPi{};
	if (!CreateProcessW(nullptr, batCmd.data(), nullptr, nullptr, FALSE,
		CREATE_NO_WINDOW | DETACHED_PROCESS, nullptr, nullptr, &batSi, &batPi))
	{
		error = "LAUNCH_UPDATER_FAILED";
		return false;
	}
	CloseHandle(batPi.hThread);
	CloseHandle(batPi.hProcess);
	return true;
}
#endif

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
	const auto a = ParseVersionParts(left);
	const auto b = ParseVersionParts(right);
	for (std::size_t i = 0; i < a.size(); ++i)
	{
		if (a[i] < b[i])
			return -1;
		if (a[i] > b[i])
			return 1;
	}
	return 0;
}

struct Manager::State
{
#ifdef PVZ_RELAY_ONLINE
	std::unique_ptr<PvzOnlineUpdateCheck, decltype(&pvz_online_update_check_free)> check{nullptr, pvz_online_update_check_free};
	std::unique_ptr<PvzOnlineUpdateDownload, decltype(&pvz_online_update_download_free)> download{nullptr, pvz_online_update_download_free};
	std::string checkBuffer;
#endif
	std::string destPath;
	std::jthread extractThread;
	std::atomic<int> extractResult{0}; // 0=running, 1=ok, -1=failed
	std::string extractError;
};

Manager::Manager() : mState(std::make_unique<State>()) {}

Manager::~Manager() = default;

void Manager::StartCheck(std::string_view localVersion, int localProtocol, const RelayOnline::Server& server)
{
	mLocalVersion = std::string(localVersion);
#ifdef PVZ_RELAY_ONLINE
	mLocalProtocol = static_cast<int>(pvz_online_protocol_version());
	(void)localProtocol;
	mStatus = Status::Checking;
	mState->checkBuffer.assign(131072, '\0');
	mState->check.reset(pvz_online_update_check_open(server.address.c_str(), server.allowInsecure));
#else
	mLocalProtocol = localProtocol;
	(void)server;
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
					parsed.minProtocol = minProto;
					parsed.windowsSha256 = std::move(winSha);
					parsed.androidSha256 = std::move(apkSha);
					mManifest = std::move(parsed);
					if (mLocalProtocol < mManifest.minProtocol)
						mStatus = Status::ForceRequired;
					else if (CompareVersions(mLocalVersion, mManifest.latestVersion) < 0)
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
#ifdef _WIN32
				const auto exePath = ExecutablePath();
				const auto installDir = exePath.parent_path();
				const auto exeName = exePath.filename();
				const auto zipPath = std::filesystem::path(Utf8ToWide(mState->destPath));
				const auto stagingDir = installDir / "temp" / "update" / "staging";
				mInstallState = InstallState::Extracting;
				mState->extractResult.store(0, std::memory_order_release);
				mState->extractError.clear();
				mState->extractThread = std::jthread([this, zipPath, installDir, stagingDir, exeName]() {
					std::string err;
					if (ExtractZipAndLaunchUpdater(zipPath, installDir, stagingDir, exeName, err))
					{
						mState->extractResult.store(1, std::memory_order_release);
					}
					else
					{
						mState->extractError = std::move(err);
						mState->extractResult.store(-1, std::memory_order_release);
					}
				});
#elif defined(__ANDROID__)
				if (AndroidInstallApk(mState->destPath))
				{
					mInstallState = InstallState::Idle;
				}
				else
				{
					mInstallError = "INSTALL_FAILED";
					mInstallState = InstallState::Failed;
				}
#else
				mInstallError = "UNSUPPORTED";
				mInstallState = InstallState::Failed;
#endif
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

	if (mInstallState == InstallState::Extracting)
	{
		const int res = mState->extractResult.load(std::memory_order_acquire);
		if (res == 1)
		{
			mInstallState = InstallState::ReadyToRestart;
			mShouldExitApp = true;
		}
		else if (res == -1)
		{
			mInstallError = mState->extractError.empty() ? "EXTRACT_FAILED" : mState->extractError;
			mInstallState = InstallState::Failed;
		}
	}
#endif
}

bool Manager::StartInstall(std::string& error)
{
#ifdef PVZ_RELAY_ONLINE
	if (mInstallState == InstallState::Downloading || mInstallState == InstallState::Extracting)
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

#ifdef _WIN32
	const auto exePath = ExecutablePath();
	if (exePath.empty())
	{
		error = "IO";
		mInstallError = error;
		mInstallState = InstallState::Failed;
		return false;
	}
	const auto zipPath = exePath.parent_path() / "temp" / "update" / "update.zip";
	mState->destPath = WideToUtf8(zipPath.wstring());
#elif defined(__ANDROID__)
	const auto cacheDir = AndroidGetUpdateCacheDir();
	if (cacheDir.empty())
	{
		error = "IO";
		mInstallError = error;
		mInstallState = InstallState::Failed;
		return false;
	}
	mState->destPath = cacheDir + "/pvz-relay-update.apk";
#else
	error = "UNSUPPORTED";
	mInstallError = error;
	mInstallState = InstallState::Failed;
	return false;
#endif

	mInstallError.clear();
	mDownloadedBytes = 0;
	mTotalBytes = 0;
	mState->download.reset(pvz_online_update_download_open(url.c_str(), mState->destPath.c_str(), sha.c_str()));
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
