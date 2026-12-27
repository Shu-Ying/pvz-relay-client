#pragma once

#include "ConstEnums.h"
#include <cstdint>

namespace Sexy
{
class Graphics;
class MemoryImage;
}

enum class MapTheme : uint8_t
{
	Classic = 0,
	AncientEgypt = 1,
	DarkAges = 2,
};

namespace MapThemeManager
{
struct ThemeSpec
{
	MapTheme theme;
	BackgroundType baseBackground;
	const char* assetPrefix;
	uint8_t extSlot;
};

inline constexpr int kSliceCount = 3;
inline constexpr int kGraveStoneStageCount = 3;
inline constexpr int kSliceLogicalWidths[kSliceCount] = { 480, 480, 440 };
inline constexpr int kSliceLogicalHeight = 600;
inline constexpr int kSliceOffsetsX[kSliceCount] = { 0, 480, 960 };
inline constexpr const char* kSliceFiles[kSliceCount] = {
	"bg_slice_0.png",
	"bg_slice_1.png",
	"bg_slice_2.png",
};

inline constexpr ThemeSpec kThemes[] = {
	{ MapTheme::AncientEgypt, BackgroundType::BACKGROUND_1_DAY, "ext_maps/ancient_egypt/", 32 },
	{ MapTheme::DarkAges, BackgroundType::BACKGROUND_2_NIGHT, "ext_maps/dark_ages/", 33 },
};

constexpr const ThemeSpec* GetSpec(MapTheme theme)
{
	for (const auto& spec : kThemes)
	{
		if (spec.theme == theme)
			return &spec;
	}
	return nullptr;
}

constexpr MapTheme FromUint8(uint8_t value)
{
	switch (value)
	{
	case 1: return MapTheme::AncientEgypt;
	case 2: return MapTheme::DarkAges;
	default: return MapTheme::Classic;
	}
}

constexpr uint8_t ToUint8(MapTheme theme)
{
	return static_cast<uint8_t>(theme);
}

constexpr bool IsCompatibleWithBackground(MapTheme theme, BackgroundType bg)
{
	if (theme == MapTheme::Classic)
		return true;
	const auto* spec = GetSpec(theme);
	return spec != nullptr && spec->baseBackground == bg;
}

MapTheme ActiveTheme();
void SetActiveTheme(MapTheme theme);
void Reset();
void ReleaseTextures();

bool IsThemeInstalled(MapTheme theme);
bool IsLoadFailed(MapTheme theme);
bool IsGraveStoneLoadFailed(MapTheme theme);
uint64_t ThemeFingerprint(MapTheme theme);
MapTheme EffectiveTheme(BackgroundType bg, bool allowCustomTheme);
bool DrawBackdrop(Sexy::Graphics* g, BackgroundType bg, MapTheme theme);
Sexy::MemoryImage* GetGraveStoneImage(MapTheme theme, int damageStage);
} // namespace MapThemeManager
