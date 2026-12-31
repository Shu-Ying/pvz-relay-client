#pragma once
#include "ConstEnums.h"
#include "misc/Rect.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

class Board;
class LawnApp;
namespace Sexy { class Graphics; class Image; }

namespace WeatherOverlaySystem
{
enum class Kind : uint8_t { Clear, Rain, AcidRain, LightSnow, HeavySnow, Fog };
constexpr Kind Decode(unsigned value) { return value <= 5 ? static_cast<Kind>(value) : Kind::Clear; }
constexpr bool Wet(Kind k) { return k == Kind::Rain || k == Kind::AcidRain; }
constexpr bool Snow(Kind k) { return k == Kind::LightSnow || k == Kind::HeavySnow; }
constexpr bool Precipitation(Kind k) { return Wet(k) || Snow(k); }
constexpr bool FrozenRow(bool full, int row) { return row >= 0 && row < 6 && (full || row == 2 || row == 3); }
constexpr double Speed(int percent, int ice) { return (100 + percent) * (100 + ice) / 10000.0; }
constexpr int Damage(int maxHp, int flat, int bp, int& remainder)
{
	const int64_t scaled = int64_t(maxHp) * bp + remainder;
	remainder = static_cast<int>(scaled % 10000);
	return flat + static_cast<int>(scaled / 10000);
}
constexpr SeedType Card(SeedType seed, bool frozen) { return frozen && seed == SEED_LILYPAD ? SEED_FLOWERPOT : seed; }
constexpr bool ForbiddenAquatic(SeedType seed, bool ice, bool pot)
{
	return (ice || pot) && (seed == SEED_LILYPAD || seed == SEED_TANGLEKELP || seed == SEED_SEASHROOM);
}
constexpr bool NeedsPot(SeedType seed, bool ice, bool pot) { return ice && seed != SEED_FLOWERPOT && !pot; }
constexpr bool Running(bool playing, bool prep, bool finished) { return playing && !prep && !finished; }
constexpr int Budget(bool snow, bool mobile, bool reduced, int lighting)
{
	const int cap = mobile ? (snow ? 72 : 80) : (snow ? 140 : 160);
	return reduced ? cap / 3 : lighting == 2 ? cap : lighting == 1 ? cap * 3 / 4 : cap / 2;
}
double MovementSpeed(Kind kind, bool ice);
std::string SpeedChange(double speed, bool signedValue);
void ReleaseArt();
void CloseBadge();
bool Enabled(const Board& board);
Kind Current(const Board& board);
void Reset(Board& board);
void Cycle(Board& board);
std::string Name(LawnApp& app, Kind kind);
struct RainFrame { int x, y, w, h; };
// Tight alpha bounds on the 512x512 sheet, including detached spray pixels.
inline constexpr RainFrame Streaks[] = {{32,20,61,224}, {161,20,61,223}, {289,22,60,220}, {417,19,61,223}};
inline constexpr RainFrame Splashes[] = {{11,288,106,72}, {139,296,107,66}, {266,297,108,64}, {394,272,107,94}};
inline constexpr RainFrame Ripples[] = {{10,421,139,54}, {170,420,140,55}, {329,419,142,57}};
struct SurfaceGrid
{
	bool pool = false, full = false, roof = false, frozen = false;
	uint16_t water[6]{}, pots[6]{};
	bool night = false;
	bool fullLightmap = false;
};
struct FrostTint { uint8_t r, g, b, a; };
constexpr bool IsNightBackground(BackgroundType bg)
{
	return bg == BackgroundType::BACKGROUND_2_NIGHT ||
		bg == BackgroundType::BACKGROUND_4_FOG ||
		bg == BackgroundType::BACKGROUND_6_BOSS;
}
constexpr FrostTint LandFrostTint(Kind kind, int depth, bool night, bool fullLightmap)
{
	const int clamped = depth < 0 ? 0 : (depth > 30 ? 30 : depth);
	const bool heavy = kind == Kind::HeavySnow;
	if (!night)
		return {226, 241, 255, static_cast<uint8_t>(18 + clamped * (heavy ? 2 : 1))};
	if (fullLightmap)
	{
		const int a = heavy ? (12 + clamped) : (10 + (clamped * 3) / 5);
		return {149, 172, 202, static_cast<uint8_t>(a)};
	}
	const int a = heavy ? (10 + (clamped * 2) / 3) : (8 + (clamped * 2) / 5);
	return {118, 140, 172, static_cast<uint8_t>(a)};
}
inline void FeatherLandFrostPixels(uint32_t* pixels, int w, int h)
{
	if (!pixels || w <= 0 || h <= 0) return;
	auto smootherstep = [](float t) {
		t = std::clamp(t, 0.0f, 1.0f);
		return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
	};
	const float marginX = std::min(static_cast<float>(w) * 0.40f, std::max(24.0f, static_cast<float>(w) * 0.16f));
	const float marginY = std::min(static_cast<float>(h) * 0.40f, std::max(24.0f, static_cast<float>(h) * 0.24f));
	for (int y = 0; y < h; ++y)
	{
		const int dy = std::min(y, h - 1 - y);
		const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(h);
		const float waveX = 1.0f + 0.22f * std::sin(v * 12.5663706f + 0.7f) + 0.12f * std::cos(v * 25.1327412f - 1.1f);
		const float effMarginX = std::max(1.0f, marginX * waveX);
		for (int x = 0; x < w; ++x)
		{
			auto& pixel = pixels[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)];
			const int dx = std::min(x, w - 1 - x);
			if (dx <= 1 || dy <= 1)
			{
				pixel &= 0x00FFFFFFu;
				continue;
			}
			const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(w);
			const float waveY = 1.0f + 0.22f * std::sin(u * 18.8495559f + 1.3f) + 0.12f * std::cos(u * 31.4159265f + 0.4f);
			const float tx = static_cast<float>(dx - 1) / effMarginX;
			const float ty = static_cast<float>(dy - 1) / std::max(1.0f, marginY * waveY);
			const float mask = smootherstep(tx) * smootherstep(ty);
			const uint32_t alpha = static_cast<uint32_t>(std::lround(static_cast<float>(pixel >> 24) * mask));
			pixel = (pixel & 0x00FFFFFFu) | (std::min<uint32_t>(alpha, 255u) << 24);
		}
	}
}
constexpr bool LiveWater(const SurfaceGrid& grid, int col, int row)
{
	return !grid.frozen && (grid.water[row] & (1u << col));
}
void Surface(LawnApp& app, Sexy::Graphics* g, Kind kind, int phase, int depth, const SurfaceGrid& grid);
void Air(LawnApp& app, Sexy::Graphics* g, Kind kind, int phase, int depth = 0, float subTick = 0.0f);
void Dome(LawnApp& app, Sexy::Graphics* g, int x, int y, int phase);
Sexy::Rect BadgeRect(LawnApp& app);
void Badge(LawnApp& app, Sexy::Graphics* g);
bool Click(LawnApp& app, int x, int y);
struct RuleLines
{
	std::string title;
	std::string primary;
	std::string extra;
};
RuleLines BuildRuleLines(LawnApp& app, Kind kind, bool frozenPool);
Sexy::Image* TryIcons(LawnApp& app);
}
namespace Weather = WeatherOverlaySystem;
