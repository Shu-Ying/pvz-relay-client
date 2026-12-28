#pragma once

#include <cstdint>

namespace Sexy
{
class Graphics;
}

namespace LawnEnvironment
{
struct Rain;
enum class RainLayer;
struct Snow;
}

namespace WeatherVfx
{
enum class ProjectileTrailKind : uint8_t
{
	Fire = 0,
	BlueFire,
	Frost,
};

// Night pool aurora ribbon + horizontal sine-wave water reflection (or faint sub-ice shimmer when frozen).
// Suppressed cleanly under low_fx_mode (reducedEffects = true).
void DrawNightPoolAurora(Sexy::Graphics* g, bool isNight, bool hasPool, bool frozenPool,
	bool fullPool, uint32_t poolCounter, bool reducedEffects);

// Caller supplies a pool-clipped, colorized normal-blend layer.
void DrawSwimmerWake(Sexy::Graphics& water, float x, float y, uint32_t tick);

// Slowly pulsing crescent water ripple beneath a LilyPad on unfrozen water.
void DrawLilyPadRipple(Sexy::Graphics* g, float centerX, float bottomY, uint32_t tick,
	int col, int row, bool isNight, bool reducedEffects);

// Upgraded acid rain renderer: soft diagonal rain streaks + ground/pot splashes + unfrozen pool ripples.
void DrawAcidRain(Sexy::Graphics* g, const LawnEnvironment::Rain& rain, LawnEnvironment::RainLayer layer);

// Independent lightweight local particle pool for soft-edged 3x3 snowflakes (never touches P0/P1/P2 buckets).
void DrawSnowfall(Sexy::Graphics* g, const LawnEnvironment::Snow& snow);

// Single stretched additive quad trail for flame / blue-flame / frost projectiles (zero particle spawns).
void DrawProjectileTrail(Sexy::Graphics* g, ProjectileTrailKind kind,
	float headX, float headY, float velX, float velY,
	float lengthPx, float halfWidthPx, float alphaScale, bool reducedEffects);

void ReleaseSharedResources();
} // namespace WeatherVfx
