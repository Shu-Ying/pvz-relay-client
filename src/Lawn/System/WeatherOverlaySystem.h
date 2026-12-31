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
enum class Phase : uint8_t { Active = 0, OnsetClear = 1, BloverCleared = 2 };
inline constexpr int kBlowOutTicks = 100; // 1.0s gust sweep-out on Blover
inline constexpr int kFadeInTicks = 280;  // 2.8s smooth fade-in on onset/recovery

struct TransitionVisual
{
	float density = 1.0f;      // 0..1 intensity for rain/snow density, tint, and dry land frost
	float gustProgress = 0.0f; // 0..1 progress of Blover right-upward sweep-out
	bool sweepingOut = false;  // true while gust sweep-out animation is running
};

struct HudPhaseInfo
{
	Kind kind = Kind::Clear;
	Phase phase = Phase::Active;
	float remainingSec = 0.0f;
	float totalSec = 0.0f;
	bool frozenPool = false;
	bool scorePrep = false;
};

constexpr Kind Decode(unsigned value) { return value <= 5 ? static_cast<Kind>(value) : Kind::Clear; }
constexpr bool Wet(Kind k) { return k == Kind::Rain || k == Kind::AcidRain; }
constexpr bool Snow(Kind k) { return k == Kind::LightSnow || k == Kind::HeavySnow; }
constexpr bool Precipitation(Kind k) { return Wet(k) || Snow(k); }
constexpr bool FrozenRow(bool full, int row) { return row >= 0 && row < 6 && (full || row == 2 || row == 3); }
constexpr double Speed(int percent, int ice) { return (100 + percent) * (100 + ice) / 10000.0; }
constexpr int SkySunIntervalMultiplier(bool isNight, bool precipitationActive, int precipMultiplier = 4) noexcept
{
	const int nightMult = isNight ? 2 : 1;
	const int weatherMult = precipitationActive ? (precipMultiplier > 1 ? precipMultiplier : 1) : 1;
	return nightMult > weatherMult ? nightMult : weatherMult;
}
constexpr int RescaleSunCountdown(int currentCountdown, int oldMult, int newMult) noexcept
{
	if (currentCountdown <= 0 || oldMult <= 0 || newMult <= 0 || oldMult == newMult)
		return currentCountdown;
	const int64_t scaled = (static_cast<int64_t>(currentCountdown) * newMult + oldMult / 2) / oldMult;
	return scaled < 1 ? 1 : static_cast<int>(scaled);
}
constexpr uint8_t EncodeSyncPhaseCode(Kind kind, Phase phase, int remainingTicks, int totalTicks) noexcept
{
	if (kind == Kind::Clear || phase == Phase::Active || remainingTicks <= 0 || totalTicks <= 0)
		return 0u;
	const int64_t rem = remainingTicks > totalTicks ? totalTicks : remainingTicks;
	if (phase == Phase::OnsetClear)
	{
		const int bucket = static_cast<int>((rem * 8 + totalTicks - 1) / totalTicks);
		return static_cast<uint8_t>(bucket < 1 ? 1 : (bucket > 8 ? 8 : bucket));
	}
	const int bucket = static_cast<int>((rem * 7 + totalTicks - 1) / totalTicks);
	return static_cast<uint8_t>(8 + (bucket < 1 ? 1 : (bucket > 7 ? 7 : bucket)));
}
struct DecodedSyncPhase
{
	Phase phase = Phase::Active;
	float minRatio = 0.0f;
	float maxRatio = 0.0f;
	float midRatio = 0.0f;
	uint8_t code = 0;
};
constexpr DecodedSyncPhase DecodeSyncPhaseCode(uint8_t code) noexcept
{
	const uint8_t c = code & 0x0Fu;
	if (c == 0u)
		return {Phase::Active, 0.0f, 0.0f, 0.0f, 0u};
	if (c <= 8u)
	{
		const float lo = static_cast<float>(c - 1u) / 8.0f;
		const float hi = static_cast<float>(c) / 8.0f;
		return {Phase::OnsetClear, lo, hi, c == 8u ? 1.0f : 0.5f * (lo + hi), c};
	}
	const uint8_t b = static_cast<uint8_t>(c - 8u);
	const float lo = static_cast<float>(b - 1u) / 7.0f;
	const float hi = static_cast<float>(b) / 7.0f;
	return {Phase::BloverCleared, lo, hi, b == 7u ? 1.0f : 0.5f * (lo + hi), c};
}
constexpr uint16_t PackSnowSlideWeatherBits(uint16_t legacyColumns, Kind kind, uint8_t phaseCode) noexcept
{
	return static_cast<uint16_t>(
		(legacyColumns & 0x01FFu) |
		((static_cast<uint16_t>(kind) & 0x07u) << 9) |
		((static_cast<uint16_t>(phaseCode) & 0x0Fu) << 12));
}
constexpr uint8_t UnpackSyncPhaseCode(uint16_t snowSlideColumns) noexcept
{
	return static_cast<uint8_t>((snowSlideColumns >> 12) & 0x0Fu);
}

struct PhaseMachine
{
	Phase phase = Phase::Active;
	int phaseTicks = 0;
	int phaseTotalTicks = 0;
	int fadeInTicks = kFadeInTicks;
	int blowOutTicks = 0;
	bool initialized = false;

	void Reset() noexcept
	{
		phase = Phase::Active;
		phaseTicks = 0;
		phaseTotalTicks = 0;
		fadeInTicks = kFadeInTicks;
		blowOutTicks = 0;
		initialized = false;
	}

	void StartBattle(Kind kind, int onsetDelaySec, bool fromScorePrepPreview) noexcept
	{
		initialized = true;
		blowOutTicks = 0;
		if (kind == Kind::Clear || onsetDelaySec <= 0)
		{
			phase = Phase::Active;
			phaseTicks = 0;
			phaseTotalTicks = 0;
			fadeInTicks = (kind == Kind::Clear || fromScorePrepPreview) ? kFadeInTicks : 0;
		}
		else
		{
			phase = Phase::OnsetClear;
			phaseTotalTicks = onsetDelaySec * 100;
			phaseTicks = phaseTotalTicks;
			fadeInTicks = 0;
		}
	}

	// Returns true exactly on the tick transitioning from OnsetClear/BloverCleared -> Active.
	bool Step(Kind kind) noexcept
	{
		if (blowOutTicks > 0)
			--blowOutTicks;
		if (kind == Kind::Clear)
		{
			phase = Phase::Active;
			phaseTicks = 0;
			phaseTotalTicks = 0;
			fadeInTicks = kFadeInTicks;
			return false;
		}
		if (phase == Phase::OnsetClear || phase == Phase::BloverCleared)
		{
			if (phaseTicks > 0 && --phaseTicks == 0)
			{
				phase = Phase::Active;
				phaseTotalTicks = 0;
				fadeInTicks = 0;
				blowOutTicks = 0;
				return true;
			}
			return false;
		}
		if (fadeInTicks < kFadeInTicks)
			++fadeInTicks;
		return false;
	}

	// Strict 3-state mutual exclusion: ONLY Active -> BloverCleared succeeds;
	// OnsetClear and BloverCleared must never trigger or refresh remaining duration.
	bool TryBloverClear(Kind kind, int bloverDurationSec) noexcept
	{
		if (kind == Kind::Clear || phase != Phase::Active || bloverDurationSec <= 0)
			return false;
		phase = Phase::BloverCleared;
		phaseTotalTicks = bloverDurationSec * 100;
		phaseTicks = phaseTotalTicks;
		fadeInTicks = 0;
		blowOutTicks = kBlowOutTicks;
		return true;
	}

	// Sandbox cycle: OnsetClear -> Active -> BloverCleared -> Active.
	Phase AdvanceSandbox(Kind kind, int bloverDurationSec) noexcept
	{
		if (kind == Kind::Clear)
			return Phase::Active;
		if (!initialized)
			initialized = true;
		if (phase == Phase::OnsetClear)
		{
			phase = Phase::Active;
			phaseTicks = 0;
			phaseTotalTicks = 0;
			fadeInTicks = 0;
			blowOutTicks = 0;
		}
		else if (phase == Phase::Active)
		{
			TryBloverClear(kind, bloverDurationSec > 0 ? bloverDurationSec : 25);
		}
		else
		{
			phase = Phase::Active;
			phaseTicks = 0;
			phaseTotalTicks = 0;
			fadeInTicks = 0;
			blowOutTicks = 0;
		}
		return phase;
	}

	TransitionVisual ComputeVisual(Kind kind, bool scorePrep) const noexcept
	{
		if (kind == Kind::Clear)
			return {0.0f, 0.0f, false};
		if (scorePrep)
			return {Precipitation(kind) ? 1.0f : 0.0f, 0.0f, false};
		if (!initialized)
			return {0.0f, 0.0f, false};
		if (phase == Phase::OnsetClear)
			return {0.0f, 0.0f, false};
		if (phase == Phase::BloverCleared)
		{
			if (blowOutTicks > 0)
			{
				const float p = 1.0f - static_cast<float>(blowOutTicks) / static_cast<float>(kBlowOutTicks);
				const float fade = (1.0f - p) * (1.0f - p);
				return {fade, std::clamp(p, 0.0f, 1.0f), true};
			}
			return {0.0f, 1.0f, false};
		}
		const float t = std::clamp(static_cast<float>(fadeInTicks) / static_cast<float>(kFadeInTicks), 0.0f, 1.0f);
		return {t * t * (3.0f - 2.0f * t), 0.0f, false};
	}

	uint8_t SyncPhaseCode(Kind kind) const noexcept
	{
		if (!initialized)
			return 0u;
		return EncodeSyncPhaseCode(kind, phase, phaseTicks, phaseTotalTicks);
	}
};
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
Phase CurrentPhase(const Board& board);
bool IsActive(const Board& board);
bool IsPrecipitationActive(const Board& board);
bool IsWetActive(const Board& board);
bool IsAcidRainActive(const Board& board);
bool IsSnowActive(const Board& board);
bool IsSnowBloverThawActive(const Board& board);
bool IsFogSuppressed(const Board& board);
TransitionVisual Visual(const Board& board);
HudPhaseInfo ResolveBoardHudInfo(const Board& board);
uint8_t SyncPhaseCode(const Board& board);
int CardDropTicks(const Board& board);
void Tick(Board& board, bool playing, bool scorePrep, bool finished);
bool TryBloverClear(Board& board);
bool AdvanceSandboxPhase(Board& board);
void Reset(Board& board);
void Cycle(Board& board);
std::string Name(LawnApp& app, Kind kind);
std::string TransitionName(LawnApp& app, Kind kind);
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
void Surface(LawnApp& app, Sexy::Graphics* g, Kind kind, int phase, int depth, const SurfaceGrid& grid,
	const TransitionVisual& visual = {});
void Air(LawnApp& app, Sexy::Graphics* g, Kind kind, int phase, int depth = 0,
	const TransitionVisual& visual = {}, float subTick = 0.0f);
void Dome(LawnApp& app, Sexy::Graphics* g, int x, int y, int phase);
Sexy::Rect BadgeRect(LawnApp& app);
void Badge(LawnApp& app, Sexy::Graphics* g);
bool Click(LawnApp& app, int x, int y);
struct RuleLines
{
	std::string title;
	std::string body;
	std::string footer;
};
RuleLines BuildRuleLines(LawnApp& app, Kind kind, bool frozenPool, bool forSeedChooser = false, int onsetDelaySec = -1);
Sexy::Image* TryIcons(LawnApp& app);
}
namespace Weather = WeatherOverlaySystem;
