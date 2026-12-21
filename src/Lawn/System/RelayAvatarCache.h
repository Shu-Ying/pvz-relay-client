#pragma once

#include <cstdint>
#include <list>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

class LawnApp;
namespace Sexy
{
	class GLImage;
	class Image;
}

class RelayAvatarCache
{
public:
	static constexpr std::size_t MaxGpuTextures = 32;
	static constexpr std::size_t MaxConcurrentFetches = 4;
	static constexpr std::size_t MaxDiskFiles = 128;
	static constexpr std::uint64_t MaxDiskBytes = 8ULL * 1024ULL * 1024ULL;
	static constexpr std::uint64_t NegativeCacheMs = 300ULL * 1000ULL;

	RelayAvatarCache() = default;
	~RelayAvatarCache();

	static bool ValidToken(std::string_view token);

	void SetServer(std::string_view endpoint, bool allowInsecure);
	void ClearServer();
	void SetEnabled(bool enabled) { mEnabled = enabled; }

	// Non-blocking: returns ready image or nullptr (and kicks off async fetch if needed).
	Sexy::Image* GetOrRequest(LawnApp& app, std::string_view token, std::uint32_t rev);

	// Polled from LawnApp::UpdateApp() on the main thread.
	void Poll(LawnApp& app);

	// Immediately removes memory + disk cache for a specific token (e.g. server evict / key unbind).
	void EvictToken(std::string_view token);

	// Releases all GPU textures (e.g. leaving room / closing lobby) to prevent Android OOM.
	void ClearGpuCache();

private:
	struct CacheKey
	{
		std::string token;
		std::uint32_t rev = 0;
		bool operator==(const CacheKey&) const = default;
	};
	struct GpuEntry
	{
		std::string token;
		std::uint32_t rev = 0;
		std::unique_ptr<Sexy::GLImage> image;
	};
	struct InFlight
	{
		std::uint64_t handle = 0;
		std::string token;
		std::uint32_t rev = 0;
	};

	static std::string CacheDir();
	static std::string DiskPathFor(std::string_view dir, std::string_view token, std::uint32_t rev);
	void EnforceDiskBudget(const std::string& dir);
	void InvalidateOlderRevs(std::string_view token, std::uint32_t newRev);
	void PutNegative(std::string_view token, std::uint32_t rev, std::uint64_t nowMs);
	bool IsNegativeCached(std::string_view token, std::uint32_t rev, std::uint64_t nowMs);
	Sexy::Image* LoadFromDiskToGpu(LawnApp& app, std::string_view token, std::uint32_t rev, const std::string& path);

	std::string mEndpoint;
	bool mAllowInsecure = false;
	bool mEnabled = false;
	std::list<GpuEntry> mGpuLru;
	std::vector<InFlight> mInFlight;
	std::unordered_map<std::string, std::uint64_t> mNegativeUntil;
};
