#pragma once

#include "ConstEnums.h"
#include <cstdint>
#include <array>
#include <vector>

namespace Sexy
{
class Graphics;
}

enum class BattleLightCategory : uint8_t
{
	Generic = 0,
	Torchwood,
	Plantern,
	BossFireball,
	BossIceball,
	ExplorerTorch,
	LightningArc,
	PeaShockwave,
	FirePea,
	IceProjectile,
	LightningReed,
	SunPlant,
	Sun,
	Snapdragon,
	WarningProtection,
};

struct BattleLight
{
	float x = 0.0f;
	float y = 0.0f;
	float radius = 0.0f;
	uint8_t r = 255;
	uint8_t g = 255;
	uint8_t b = 255;
	float intensity = 0.0f;
	uint8_t priority = 0;
	BattleLightCategory category = BattleLightCategory::Generic;
	bool warmCore = false;
	// Ground anchor and sprite data for retained moving emitters only.
	float surfaceY = 0, velocityX = 0, spriteScale = 1;
};

class BattleLightingFrame
{
public:
	static constexpr int kGlowTextureSize = 64;
	static constexpr float kMinIntensity = 0.01f;
	static constexpr float kMinRadius = 4.0f;
	static constexpr float kDedupDistancePx = 24.0f;
	static constexpr float kProjectileDedupDistancePx = 40.0f;
	static constexpr float kFullModeHighlightScale = 0.50f;
	static constexpr float kPerfSlowThresholdMs = 22.0f;
	static constexpr float kPerfFastThresholdMs = 14.0f;
	static constexpr int kPerfSlowFramesToDowngrade = 30;
	static constexpr int kPerfFastFramesToRecover = 120;

	void Reset();
	void SetVisibleBounds(float minX, float minY, float maxX, float maxY);
	void SetVisibleBoundsFromGraphics(const Sexy::Graphics* g);
	void Submit(const BattleLight& light);
	void Finalize(int maxLights, bool enhanceNightLights = false, uint32_t tick = 0);

	// fadeAlpha: visibility factor in [0.0f, 1.0f] (1.0f = normal, 0.0f = fully faded out).
	void DrawEnvironmentTint(Sexy::Graphics* g, BackgroundType bg, bool isLightning,
		bool isFullyDark, bool isTimeStop, float fadeAlpha, uint8_t mapTheme = 0) const;
	// Finalized once, before any surface, shadow or lightmap pass.
	const auto& Lights() const { return mLights; }
	void SubmitPlant(SeedType seed, float x, float y, float scale, uint8_t minPriority,
		bool asleep, bool smallSunshroom, bool burst);
	void SubmitSun(CoinType kind, float x, float y, float scale, float brightness);
	void SubmitFire(float x, float y, float shadowY, float vx, bool big, bool blue, float brightness);
	struct ShadowSource
	{
		float dx = 0, dy = 0, distance = 0, weight = 0;
	};
	std::array<ShadowSource, 2> ShadowLights(float x, float y, float range) const;
	static BattleLight PlanternLight(float x, float y, float sceneScale);
	void DrawPoolReflections(Sexy::Graphics* g, uint32_t tick, bool fullPool) const;
	void DrawAdditiveGlows(Sexy::Graphics* g, float intensityScale = 1.0f) const;
	// Scheme B: renders FBO lightmap, composites with Multiply, then draws limited additive highlights.
	// Falls back seamlessly to Scheme A additive glows if FBO creation/binding fails.
	bool CompositeLightmapAndGlows(Sexy::Graphics* g, BackgroundType bg, bool isLightning,
		bool isFullyDark, bool isTimeStop, float fadeAlpha, uint8_t mapTheme = 0) const;

	bool Empty() const { return mLights.empty(); }
	size_t LightCount() const { return mLights.size(); }

	static bool ShouldUseLightmap(bool fullModeRequested, bool reducedEffects,
		BackgroundType bg, bool isLightning, bool isFullyDark, bool isTimeStop, float fadeAlpha);
	static bool GetLightmapAmbientColor(BackgroundType bg, float fadeAlpha,
		uint8_t& outR, uint8_t& outG, uint8_t& outB, uint8_t mapTheme = 0);
	static float LightmapRadiusScale(BackgroundType bg);
	static float SceneGlowScale(BackgroundType bg, bool isLightning, bool isFullyDark,
		bool isTimeStop, float fadeAlpha);
	static int MaxLightsForPlatform(bool fullMode, bool reducedEffects);
	static uint8_t MinPriorityForEffects(bool reducedEffects);
	static void RecordFrameDrawTimeMs(float drawMs);
	static bool IsPerfDowngraded();
	static void ResetPerfHysteresis();
	static void ReleaseSharedResources();
	static BattleLightingFrame& RemoteInstance();

private:
	static void DrawSunGlint(Sexy::Graphics* g, float x, float y, bool fullPool, uint32_t tick, float opacity);
	std::vector<BattleLight> mLights;
	bool mHasBounds = false;
	float mMinX = 0.0f;
	float mMinY = 0.0f;
	float mMaxX = 800.0f;
	float mMaxY = 600.0f;
};
