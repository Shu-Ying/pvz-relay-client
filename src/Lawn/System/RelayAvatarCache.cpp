#include "RelayAvatarCache.h"

#include "../../LawnApp.h"
#include "RelayCloudSave.h"
#include "FileSystem.h"
#include "graphics/GLImage.h"
#include "graphics/GLInterface.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <filesystem>
#include <format>
#include <fstream>

namespace
{
std::string NegKey(std::string_view token, std::uint32_t rev)
{
	return std::format("{}:{}", token, rev);
}
}

RelayAvatarCache::~RelayAvatarCache()
{
#ifdef PVZ_RELAY_ONLINE
	for (const auto& item : mInFlight)
	{
		if (item.handle)
			pvz_online_avatar_fetch_free(item.handle);
	}
#endif
	mInFlight.clear();
	mGpuLru.clear();
}

bool RelayAvatarCache::ValidToken(std::string_view token)
{
	if (token.size() < 16 || token.size() > 40)
		return false;
	for (unsigned char c : token)
	{
		const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
			(c >= '0' && c <= '9') || c == '_' || c == '-';
		if (!ok)
			return false;
	}
	return true;
}

void RelayAvatarCache::SetServer(std::string_view endpoint, bool allowInsecure)
{
	if (mEndpoint == endpoint && mAllowInsecure == allowInsecure)
		return;
	mEndpoint = std::string(endpoint);
	mAllowInsecure = allowInsecure;
}

void RelayAvatarCache::ClearServer()
{
	mEnabled = false;
	mEndpoint.clear();
	mAllowInsecure = false;
#ifdef PVZ_RELAY_ONLINE
	for (const auto& item : mInFlight)
	{
		if (item.handle)
			pvz_online_avatar_fetch_free(item.handle);
	}
#endif
	mInFlight.clear();
}

std::string RelayAvatarCache::CacheDir()
{
#ifdef _WIN32
	const char* base = SDL_GetBasePath();
	return std::string(base ? base : "") + "cache/qq_avatars";
#elif defined(__ANDROID__)
	char* pref = SDL_GetPrefPath("io.github.wszqkzqk", "PvZPortable");
	if (!pref)
		return {};
	std::string dir = std::string(pref) + "cache/qq_avatars";
	SDL_free(pref);
	return dir;
#else
	return Sexy::GetAppDataPath("cache/qq_avatars");
#endif
}

std::string RelayAvatarCache::DiskPathFor(std::string_view dir, std::string_view token, std::uint32_t rev)
{
	if (dir.empty() || !ValidToken(token) || rev == 0)
		return {};
	return std::format("{}/{}_r{}.png", dir, token, rev);
}

void RelayAvatarCache::InvalidateOlderRevs(std::string_view token, std::uint32_t newRev)
{
	for (auto it = mGpuLru.begin(); it != mGpuLru.end();)
	{
		if (it->token == token && it->rev < newRev)
			it = mGpuLru.erase(it);
		else
			++it;
	}
	const std::string dir = CacheDir();
	if (dir.empty())
		return;
	std::error_code ec;
	const std::string prefix = std::format("{}_r", token);
	for (const auto& entry : std::filesystem::directory_iterator(Sexy::PathFromU8(dir), ec))
	{
		if (ec || !entry.is_regular_file(ec))
			continue;
		const std::string name = entry.path().filename().string();
		if (!name.starts_with(prefix) || !name.ends_with(".png"))
			continue;
		const std::string revStr = name.substr(prefix.size(), name.size() - prefix.size() - 4);
		try
		{
			const unsigned long revVal = std::stoul(revStr);
			if (revVal < newRev)
				std::filesystem::remove(entry.path(), ec);
		}
		catch (...) {}
	}
}

void RelayAvatarCache::PutNegative(std::string_view token, std::uint32_t rev, std::uint64_t nowMs)
{
	if (mNegativeUntil.size() >= 256)
	{
		for (auto it = mNegativeUntil.begin(); it != mNegativeUntil.end();)
		{
			if (it->second <= nowMs)
				it = mNegativeUntil.erase(it);
			else
				++it;
		}
	}
	mNegativeUntil[NegKey(token, rev)] = nowMs + NegativeCacheMs;
}

bool RelayAvatarCache::IsNegativeCached(std::string_view token, std::uint32_t rev, std::uint64_t nowMs)
{
	auto it = mNegativeUntil.find(NegKey(token, rev));
	if (it == mNegativeUntil.end())
		return false;
	if (it->second <= nowMs)
	{
		mNegativeUntil.erase(it);
		return false;
	}
	return true;
}

void RelayAvatarCache::EnforceDiskBudget(const std::string& dir)
{
	if (dir.empty())
		return;
	struct FileItem
	{
		std::filesystem::path path;
		std::uint64_t size = 0;
		std::filesystem::file_time_type mtime{};
	};
	std::vector<FileItem> files;
	std::uint64_t totalBytes = 0;
	std::error_code ec;
	for (const auto& entry : std::filesystem::directory_iterator(Sexy::PathFromU8(dir), ec))
	{
		if (ec || !entry.is_regular_file(ec))
			continue;
		const auto sz = entry.file_size(ec);
		if (ec)
			continue;
		const auto mt = entry.last_write_time(ec);
		files.push_back({entry.path(), sz, mt});
		totalBytes += sz;
	}
	if (files.size() <= MaxDiskFiles && totalBytes <= MaxDiskBytes)
		return;
	std::sort(files.begin(), files.end(), [](const FileItem& a, const FileItem& b) {
		return a.mtime < b.mtime;
	});
	std::size_t remaining = files.size();
	for (const auto& f : files)
	{
		if (remaining <= MaxDiskFiles && totalBytes <= MaxDiskBytes)
			break;
		std::filesystem::remove(f.path, ec);
		totalBytes = totalBytes >= f.size ? totalBytes - f.size : 0;
		--remaining;
	}
}

Sexy::Image* RelayAvatarCache::LoadFromDiskToGpu(
	LawnApp& app, std::string_view token, std::uint32_t rev, const std::string& path)
{
	std::unique_ptr<Sexy::GLImage> img(app.GetImage(path));
	if (!img || img->GetWidth() <= 0 || img->GetHeight() <= 0 ||
		img->GetWidth() > 256 || img->GetHeight() > 256)
	{
		std::error_code ec;
		std::filesystem::remove(Sexy::PathFromU8(path), ec);
		PutNegative(token, rev, SDL_GetTicks());
		return nullptr;
	}
	// Upload NPOT texture with GL_LINEAR + GL_CLAMP_TO_EDGE and no mipmap (GLInterface::CreateImageTexture).
	if (app.mGLInterface && !app.mGLInterface->CreateImageTexture(img.get()))
	{
		PutNegative(token, rev, SDL_GetTicks());
		return nullptr;
	}
	while (mGpuLru.size() >= MaxGpuTextures)
		mGpuLru.pop_back();
	mGpuLru.push_front(GpuEntry{std::string(token), rev, std::move(img)});
	return mGpuLru.front().image.get();
}

Sexy::Image* RelayAvatarCache::GetOrRequest(LawnApp& app, std::string_view token, std::uint32_t rev)
{
	if (!mEnabled || !app.mClientSettings.mUseQqAvatar)
		return nullptr;
	if (token.empty() || rev == 0 || !ValidToken(token))
		return nullptr;

	for (auto it = mGpuLru.begin(); it != mGpuLru.end(); ++it)
	{
		if (it->token == token && it->rev == rev)
		{
			if (it != mGpuLru.begin())
				mGpuLru.splice(mGpuLru.begin(), mGpuLru, it);
			return it->image.get();
		}
	}

	const std::uint64_t nowMs = SDL_GetTicks();
	if (IsNegativeCached(token, rev, nowMs))
		return nullptr;

	InvalidateOlderRevs(token, rev);

	const std::string dir = CacheDir();
	const std::string diskPath = DiskPathFor(dir, token, rev);
	if (!diskPath.empty())
	{
		std::error_code ec;
		if (std::filesystem::exists(Sexy::PathFromU8(diskPath), ec) && !ec)
			return LoadFromDiskToGpu(app, token, rev, diskPath);
	}

#ifdef PVZ_RELAY_ONLINE
	if (mEndpoint.empty() || mInFlight.size() >= MaxConcurrentFetches)
		return nullptr;
	for (const auto& item : mInFlight)
	{
		if (item.token == token && item.rev == rev)
			return nullptr;
	}
	const std::string tokStr(token);
	const std::uint64_t handle = pvz_online_avatar_fetch_open(
		mEndpoint.c_str(), nullptr, mAllowInsecure ? 1 : 0, tokStr.c_str(), rev, nullptr);
	if (handle == 0)
	{
		PutNegative(token, rev, nowMs);
		return nullptr;
	}
	mInFlight.push_back(InFlight{handle, tokStr, rev});
#endif
	return nullptr;
}

void RelayAvatarCache::Poll(LawnApp& app)
{
#ifdef PVZ_RELAY_ONLINE
	if (mInFlight.empty())
		return;
	if (!mEnabled || !app.mClientSettings.mUseQqAvatar)
	{
		for (const auto& item : mInFlight)
		{
			if (item.handle)
				pvz_online_avatar_fetch_free(item.handle);
		}
		mInFlight.clear();
		return;
	}
	const std::uint64_t nowMs = SDL_GetTicks();
	const std::string dir = CacheDir();
	for (auto it = mInFlight.begin(); it != mInFlight.end();)
	{
		int httpStatus = 0;
		char etagBuf[128] = {};
		std::vector<std::uint8_t> pngBuf(32 * 1024);
		std::size_t pngLen = 0;
		int rc = pvz_online_avatar_fetch_poll(
			it->handle, &httpStatus, etagBuf, sizeof(etagBuf),
			pngBuf.data(), pngBuf.size(), &pngLen);
		if (rc == 0)
		{
			++it;
			continue;
		}
		if (rc == -2 && pngLen > 0 && pngLen <= 32 * 1024)
		{
			pngBuf.resize(pngLen);
			rc = pvz_online_avatar_fetch_poll(
				it->handle, &httpStatus, etagBuf, sizeof(etagBuf),
				pngBuf.data(), pngBuf.size(), &pngLen);
		}
		pvz_online_avatar_fetch_free(it->handle);
		const std::string token = it->token;
		const std::uint32_t rev = it->rev;
		it = mInFlight.erase(it);

		if (rc != 1 || httpStatus != 200 || pngLen < 8 || pngLen > pngBuf.size())
		{
			PutNegative(token, rev, nowMs);
			continue;
		}
		if (dir.empty())
		{
			PutNegative(token, rev, nowMs);
			continue;
		}
		std::error_code ec;
		std::filesystem::create_directories(Sexy::PathFromU8(dir), ec);
		const std::string finalPath = DiskPathFor(dir, token, rev);
		const std::string tmpPath = finalPath + ".tmp";
		{
			std::ofstream out(Sexy::PathFromU8(tmpPath), std::ios::binary | std::ios::trunc);
			if (!out || !out.write(reinterpret_cast<const char*>(pngBuf.data()), static_cast<std::streamsize>(pngLen)))
			{
				std::filesystem::remove(Sexy::PathFromU8(tmpPath), ec);
				PutNegative(token, rev, nowMs);
				continue;
			}
		}
		std::filesystem::rename(Sexy::PathFromU8(tmpPath), Sexy::PathFromU8(finalPath), ec);
		if (ec)
		{
			std::filesystem::remove(Sexy::PathFromU8(tmpPath), ec);
			PutNegative(token, rev, nowMs);
			continue;
		}
		EnforceDiskBudget(dir);
		LoadFromDiskToGpu(app, token, rev, finalPath);
	}
#else
	(void)app;
#endif
}

void RelayAvatarCache::EvictToken(std::string_view token)
{
	if (token.empty())
		return;
	for (auto it = mGpuLru.begin(); it != mGpuLru.end();)
	{
		if (it->token == token)
			it = mGpuLru.erase(it);
		else
			++it;
	}
#ifdef PVZ_RELAY_ONLINE
	for (auto it = mInFlight.begin(); it != mInFlight.end();)
	{
		if (it->token == token)
		{
			if (it->handle)
				pvz_online_avatar_fetch_free(it->handle);
			it = mInFlight.erase(it);
		}
		else
			++it;
	}
#endif
	const std::string negPrefix = std::format("{}:", token);
	for (auto it = mNegativeUntil.begin(); it != mNegativeUntil.end();)
	{
		if (it->first.starts_with(negPrefix))
			it = mNegativeUntil.erase(it);
		else
			++it;
	}
	const std::string dir = CacheDir();
	if (dir.empty())
		return;
	std::error_code ec;
	const std::string filePrefix = std::format("{}_r", token);
	for (const auto& entry : std::filesystem::directory_iterator(Sexy::PathFromU8(dir), ec))
	{
		if (ec || !entry.is_regular_file(ec))
			continue;
		const std::string name = entry.path().filename().string();
		if (name.starts_with(filePrefix) && name.ends_with(".png"))
			std::filesystem::remove(entry.path(), ec);
	}
}

void RelayAvatarCache::ClearGpuCache()
{
	mGpuLru.clear();
}
