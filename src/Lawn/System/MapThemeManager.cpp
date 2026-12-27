#include "MapThemeManager.h"

#include "GameConstants.h"
#include "SexyAppFramework/graphics/Graphics.h"
#include "SexyAppFramework/graphics/MemoryImage.h"
#include "SexyAppFramework/imagelib/ImageLib.h"

#include <algorithm>
#include <array>
#include <memory>
#include <string>

namespace
{
MapTheme gActiveTheme = MapTheme::Classic;
MapTheme gLoadedTheme = MapTheme::Classic;
MapTheme gLoadFailedTheme = MapTheme::Classic;
bool gLoadFailed = false;
std::array<std::unique_ptr<Sexy::MemoryImage>, MapThemeManager::kSliceCount> gSlices{};
std::array<std::unique_ptr<Sexy::MemoryImage>, MapThemeManager::kGraveStoneStageCount> gGraveStones{};
bool gGraveStoneLoaded = false;
bool gGraveStoneFailed = false;
} // namespace

MapTheme MapThemeManager::ActiveTheme()
{
	return gActiveTheme;
}

void MapThemeManager::SetActiveTheme(MapTheme theme)
{
	const MapTheme sanitized = FromUint8(ToUint8(theme));
	if (gActiveTheme == sanitized)
		return;
	if ((gLoadedTheme != MapTheme::Classic && gLoadedTheme != sanitized) ||
		((gGraveStoneLoaded || gGraveStoneFailed) && sanitized != MapTheme::AncientEgypt))
	{
		ReleaseTextures();
	}
	else if (gLoadFailed && gLoadFailedTheme != sanitized)
	{
		gLoadFailed = false;
		gLoadFailedTheme = MapTheme::Classic;
	}
	gActiveTheme = sanitized;
}

void MapThemeManager::ReleaseTextures()
{
	for (auto& slice : gSlices)
		slice.reset();
	for (auto& stone : gGraveStones)
		stone.reset();
	gLoadedTheme = MapTheme::Classic;
	gLoadFailed = false;
	gLoadFailedTheme = MapTheme::Classic;
	gGraveStoneLoaded = false;
	gGraveStoneFailed = false;
}

void MapThemeManager::Reset()
{
	gActiveTheme = MapTheme::Classic;
	ReleaseTextures();
}

bool MapThemeManager::IsThemeInstalled(MapTheme theme)
{
	if (theme == MapTheme::Classic)
		return true;
	const auto* spec = GetSpec(theme);
	if (!spec)
		return false;
	return ImageLib::HasExtMapAsset(spec->assetPrefix);
}

bool MapThemeManager::IsLoadFailed(MapTheme theme)
{
	const MapTheme sanitized = FromUint8(ToUint8(theme));
	return sanitized != MapTheme::Classic && gLoadFailed && gLoadFailedTheme == sanitized;
}

bool MapThemeManager::IsGraveStoneLoadFailed(MapTheme theme)
{
	return FromUint8(ToUint8(theme)) == MapTheme::AncientEgypt && gGraveStoneFailed;
}

uint64_t MapThemeManager::ThemeFingerprint(MapTheme theme)
{
	if (theme == MapTheme::Classic || !IsThemeInstalled(theme))
		return 0;
	const auto* spec = GetSpec(theme);
	if (!spec)
		return 0;
	return ImageLib::ExtMapFingerprint(spec->assetPrefix);
}

MapTheme MapThemeManager::EffectiveTheme(BackgroundType bg, bool allowCustomTheme)
{
	if (!allowCustomTheme)
		return MapTheme::Classic;
	const MapTheme active = gActiveTheme;
	if (active == MapTheme::Classic)
		return MapTheme::Classic;
	if (!IsCompatibleWithBackground(active, bg))
		return MapTheme::Classic;
	if (!IsThemeInstalled(active))
		return MapTheme::Classic;
	if (gLoadFailed && gLoadFailedTheme == active)
		return MapTheme::Classic;
	return active;
}

bool MapThemeManager::DrawBackdrop(Sexy::Graphics* g, BackgroundType bg, MapTheme theme)
{
	if (!g || theme == MapTheme::Classic || !IsCompatibleWithBackground(theme, bg) || !IsThemeInstalled(theme))
		return false;
	if (gLoadFailed && gLoadFailedTheme == theme)
		return false;

	const auto* spec = GetSpec(theme);
	if (!spec)
		return false;

	bool needsLoad = (gLoadedTheme != theme);
	if (!needsLoad)
	{
		for (const auto& slice : gSlices)
		{
			if (!slice)
			{
				needsLoad = true;
				break;
			}
		}
	}

	if (needsLoad)
	{
		ReleaseTextures();
		std::array<std::unique_ptr<Sexy::MemoryImage>, kSliceCount> loaded{};
		for (int i = 0; i < kSliceCount; ++i)
		{
			const std::string slicePath = std::string(spec->assetPrefix) + kSliceFiles[i];
			auto slice = ImageLib::LoadExtMapSlice(slicePath);
			if (!slice || slice->mWidth != kSliceLogicalWidths[i] || slice->mHeight != kSliceLogicalHeight)
			{
				ReleaseTextures();
				gLoadFailed = true;
				gLoadFailedTheme = theme;
				return false;
			}
			loaded[i] = std::move(slice);
		}
		gSlices = std::move(loaded);
		gLoadedTheme = theme;
		gLoadFailed = false;
	}

	const bool prevLinear = g->GetLinearBlend();
	const bool prevColorize = g->GetColorizeImages();
	g->SetLinearBlend(true);
	g->SetColorizeImages(false);
	for (int i = 0; i < kSliceCount; ++i)
	{
		g->DrawImage(gSlices[i].get(), -BOARD_OFFSET + kSliceOffsetsX[i], 0);
	}
	g->SetColorizeImages(prevColorize);
	g->SetLinearBlend(prevLinear);
	return true;
}

Sexy::MemoryImage* MapThemeManager::GetGraveStoneImage(MapTheme theme, int damageStage)
{
	if (FromUint8(ToUint8(theme)) != MapTheme::AncientEgypt)
		return nullptr;
	if (gGraveStoneFailed || !IsThemeInstalled(MapTheme::AncientEgypt))
		return nullptr;

	const int stage = std::clamp(damageStage, 0, kGraveStoneStageCount - 1);
	if (!gGraveStoneLoaded)
	{
		const auto* spec = GetSpec(MapTheme::AncientEgypt);
		if (!spec)
		{
			gGraveStoneFailed = true;
			return nullptr;
		}
		static constexpr const char* kGraveFiles[kGraveStoneStageCount] = {
			"gravestone_0.png",
			"gravestone_1.png",
			"gravestone_2.png",
		};
		std::array<std::unique_ptr<Sexy::MemoryImage>, kGraveStoneStageCount> loaded{};
		for (int i = 0; i < kGraveStoneStageCount; ++i)
		{
			const std::string path = std::string(spec->assetPrefix) + kGraveFiles[i];
			if (!ImageLib::HasExtMapAsset(path))
			{
				gGraveStoneFailed = true;
				return nullptr;
			}
			auto sprite = ImageLib::LoadExtMapSprite(path);
			if (!sprite || sprite->mWidth <= 0 || sprite->mHeight <= 0)
			{
				gGraveStoneFailed = true;
				return nullptr;
			}
			loaded[i] = std::move(sprite);
		}
		gGraveStones = std::move(loaded);
		gGraveStoneLoaded = true;
	}
	return gGraveStones[stage].get();
}
