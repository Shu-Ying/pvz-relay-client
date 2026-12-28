#include "BattleLighting.h"
#include "MapThemeManager.h"

#include "SexyAppFramework/SexyAppBase.h"
#include "SexyAppFramework/graphics/Color.h"
#include "SexyAppFramework/graphics/GLImage.h"
#include "SexyAppFramework/graphics/GLInterface.h"
#include "SexyAppFramework/graphics/Graphics.h"
#include "SexyAppFramework/graphics/MemoryImage.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>

namespace
{
struct GlowTextureCache
{
	std::unique_ptr<Sexy::MemoryImage> image;
	Sexy::SexyAppBase* owner = nullptr;
};

GlowTextureCache& SharedGlowCache()
{
	static GlowTextureCache cache;
	return cache;
}

struct PerfHysteresisState
{
	bool downgraded = false;
	int slowStreak = 0;
	int fastStreak = 0;
};

PerfHysteresisState& SharedPerfState()
{
	static PerfHysteresisState state;
	return state;
}

Sexy::MemoryImage* EnsureGlowTexture()
{
	Sexy::SexyAppBase* app = Sexy::gSexyAppBase;
	if (!app || !app->mGLInterface)
		return nullptr;

	auto& cache = SharedGlowCache();
	if (cache.image && cache.owner == app && cache.image->mBits != nullptr)
		return cache.image.get();

	cache.image.reset();
	cache.owner = app;

	constexpr int kSize = BattleLightingFrame::kGlowTextureSize;
	auto img = std::make_unique<Sexy::MemoryImage>(app);
	std::array<uint32_t, kSize * kSize> pixels{};

	constexpr float kCenter = static_cast<float>(kSize) * 0.5f;
	constexpr float kInvRadius = 1.0f / (kCenter - 0.5f);

	for (int y = 0; y < kSize; ++y)
	{
		const float dy = (static_cast<float>(y) + 0.5f - kCenter) * kInvRadius;
		for (int x = 0; x < kSize; ++x)
		{
			const float dx = (static_cast<float>(x) + 0.5f - kCenter) * kInvRadius;
			const float dist = std::sqrt(dx * dx + dy * dy);
			const float linear = std::clamp(1.0f - dist, 0.0f, 1.0f);
			const float falloff = std::pow(linear, 2.2f);
			const uint32_t alpha = static_cast<uint32_t>(std::lround(falloff * 255.0f));
			pixels[static_cast<size_t>(y * kSize + x)] = (alpha << 24) | 0x00FFFFFFu;
		}
	}

	// Keep CPU pixels intact (mPurgeBits = false) so GLInterface::DiscardLostContext
	// can automatically re-upload the RGBA8 texture on the next draw after Android reset.
	img->mPurgeBits = false;
	img->mRenderFlags = Sexy::RenderImageFlag_UseA8R8G8B8;
	img->SetImageMode(true, true);
	img->SetBits(pixels.data(), kSize, kSize, true);

	cache.image = std::move(img);
	return cache.image.get();
}

bool IsBattleBackground(BackgroundType bg)
{
	switch (bg)
	{
	case BackgroundType::BACKGROUND_1_DAY:
	case BackgroundType::BACKGROUND_2_NIGHT:
	case BackgroundType::BACKGROUND_3_POOL:
	case BackgroundType::BACKGROUND_4_FOG:
	case BackgroundType::BACKGROUND_5_ROOF:
	case BackgroundType::BACKGROUND_6_BOSS:
		return true;
	default:
		return false;
	}
}

bool SupportsLightmapScene(BackgroundType bg, bool isLightning)
{
	if (isLightning)
		return false;
	return bg == BackgroundType::BACKGROUND_2_NIGHT ||
		bg == BackgroundType::BACKGROUND_3_POOL ||
		bg == BackgroundType::BACKGROUND_4_FOG ||
		bg == BackgroundType::BACKGROUND_5_ROOF ||
		bg == BackgroundType::BACKGROUND_6_BOSS;
}

bool IsProjectileLightCategory(BattleLightCategory category)
{
	switch (category)
	{
	case BattleLightCategory::FirePea:
	case BattleLightCategory::IceProjectile:
	case BattleLightCategory::BossFireball:
	case BattleLightCategory::BossIceball:
		return true;
	default:
		return false;
	}
}
} // namespace

void BattleLightingFrame::Reset()
{
	mLights.clear();
	mHasBounds = false;
}

void BattleLightingFrame::SetVisibleBounds(float minX, float minY, float maxX, float maxY)
{
	mHasBounds = true;
	mMinX = minX;
	mMinY = minY;
	mMaxX = maxX;
	mMaxY = maxY;
}

void BattleLightingFrame::SetVisibleBoundsFromGraphics(const Sexy::Graphics* g)
{
	if (!g)
	{
		mHasBounds = false;
		return;
	}
	const float minX = static_cast<float>(g->mClipRect.mX) - g->mTransX;
	const float minY = static_cast<float>(g->mClipRect.mY) - g->mTransY;
	const float maxX = minX + static_cast<float>(g->mClipRect.mWidth);
	const float maxY = minY + static_cast<float>(g->mClipRect.mHeight);
	SetVisibleBounds(minX, minY, maxX, maxY);
}

void BattleLightingFrame::Submit(const BattleLight& light)
{
	if (!std::isfinite(light.x) || !std::isfinite(light.y) ||
		!std::isfinite(light.radius) || !std::isfinite(light.intensity))
		return;
	if (light.intensity <= kMinIntensity || light.radius <= kMinRadius)
		return;
	if (mHasBounds)
	{
		if (light.x + light.radius < mMinX || light.x - light.radius > mMaxX ||
			light.y + light.radius < mMinY || light.y - light.radius > mMaxY)
			return;
	}
	BattleLight clamped = light;
	clamped.intensity = std::clamp(clamped.intensity, 0.0f, 1.0f);
	mLights.push_back(clamped);
}

void BattleLightingFrame::Finalize(int maxLights)
{
	if (maxLights <= 0 || mLights.empty())
	{
		mLights.clear();
		return;
	}

	// Sort strongest first before spatial merging so cluster centers stay anchored
	// to the dominant light and never drift or blow out under high attack speed.
	std::stable_sort(mLights.begin(), mLights.end(), [](const BattleLight& a, const BattleLight& b) {
		if (a.priority != b.priority)
			return a.priority > b.priority;
		return a.intensity > b.intensity;
	});

	constexpr float kDedupDistSq = kDedupDistancePx * kDedupDistancePx;
	constexpr float kProjDedupDistSq = kProjectileDedupDistancePx * kProjectileDedupDistancePx;
	std::vector<BattleLight> merged;
	std::vector<float> clusterCap;
	merged.reserve(std::min<size_t>(mLights.size(), static_cast<size_t>(maxLights) * 2));
	clusterCap.reserve(merged.capacity());

	for (const BattleLight& light : mLights)
	{
		const float dedupDistSq = IsProjectileLightCategory(light.category)
			? kProjDedupDistSq
			: kDedupDistSq;
		bool combined = false;
		for (size_t i = 0; i < merged.size(); ++i)
		{
			BattleLight& dst = merged[i];
			if (dst.priority != light.priority || dst.category != light.category)
				continue;
			const float dx = dst.x - light.x;
			const float dy = dst.y - light.y;
			if (dx * dx + dy * dy < dedupDistSq)
			{
				dst.radius = std::max(dst.radius, light.radius);
				const float boosted = std::max(dst.intensity, light.intensity) + light.intensity * 0.12f;
				dst.intensity = std::min(boosted, clusterCap[i]);
				combined = true;
				break;
			}
		}
		if (!combined)
		{
			merged.push_back(light);
			// Warning protection lights keep their exact calibrated brightness; gameplay clusters stay capped.
			const float cap = light.category == BattleLightCategory::WarningProtection
				? 1.0f
				: std::min(0.55f, light.intensity * 1.15f);
			clusterCap.push_back(cap);
		}
	}

	std::stable_sort(merged.begin(), merged.end(), [](const BattleLight& a, const BattleLight& b) {
		if (a.priority != b.priority)
			return a.priority > b.priority;
		return a.intensity > b.intensity;
	});

	if (static_cast<int>(merged.size()) > maxLights)
		merged.resize(static_cast<size_t>(maxLights));

	mLights.swap(merged);
}

bool BattleLightingFrame::ShouldUseLightmap(bool fullModeRequested, bool reducedEffects,
	BackgroundType bg, bool isLightning, bool isFullyDark, bool isTimeStop, float fadeAlpha)
{
	if (!fullModeRequested || reducedEffects || isFullyDark || isTimeStop)
		return false;
	if (!SupportsLightmapScene(bg, isLightning))
		return false;
	if (std::clamp(fadeAlpha, 0.0f, 1.0f) <= 0.001f)
		return false;
	if (IsPerfDowngraded())
		return false;
	Sexy::SexyAppBase* app = Sexy::gSexyAppBase;
	if (!app || !app->mGLInterface || app->mGLInterface->IsBattleLightmapUnavailable())
		return false;
	return true;
}

bool BattleLightingFrame::GetLightmapAmbientColor(BackgroundType bg, float fadeAlpha,
	uint8_t& outR, uint8_t& outG, uint8_t& outB, uint8_t mapTheme)
{
	// Dark Ages (MapTheme::DarkAges) Lightmap ambient color; slightly brighter than vanilla Night (115, 130, 175)
	// for cobblestone legibility and easy in-game tuning.
	constexpr float kDarkAgesLightmapAmbientR = 145.0f;
	constexpr float kDarkAgesLightmapAmbientG = 148.0f;
	constexpr float kDarkAgesLightmapAmbientB = 195.0f;

	float baseR = 255.0f;
	float baseG = 255.0f;
	float baseB = 255.0f;
	switch (bg)
	{
	case BackgroundType::BACKGROUND_2_NIGHT:
		if (mapTheme == MapThemeManager::ToUint8(MapTheme::DarkAges))
		{
			baseR = kDarkAgesLightmapAmbientR;
			baseG = kDarkAgesLightmapAmbientG;
			baseB = kDarkAgesLightmapAmbientB;
		}
		else
		{
			baseR = 115.0f;
			baseG = 130.0f;
			baseB = 175.0f;
		}
		break;
	case BackgroundType::BACKGROUND_6_BOSS:
		baseR = 115.0f;
		baseG = 130.0f;
		baseB = 175.0f;
		break;
	case BackgroundType::BACKGROUND_3_POOL:
		baseR = 224.0f;
		baseG = 236.0f;
		baseB = 246.0f;
		break;
	case BackgroundType::BACKGROUND_4_FOG:
		baseR = 145.0f;
		baseG = 160.0f;
		baseB = 185.0f;
		break;
	case BackgroundType::BACKGROUND_5_ROOF:
		baseR = 242.0f;
		baseG = 232.0f;
		baseB = 214.0f;
		break;
	default:
		outR = outG = outB = 255;
		return false;
	}

	const float t = std::clamp(fadeAlpha, 0.0f, 1.0f);
	outR = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround(std::lerp(255.0f, baseR, t))), 0, 255));
	outG = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround(std::lerp(255.0f, baseG, t))), 0, 255));
	outB = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround(std::lerp(255.0f, baseB, t))), 0, 255));
	return true;
}

float BattleLightingFrame::LightmapRadiusScale(BackgroundType bg)
{
	switch (bg)
	{
	case BackgroundType::BACKGROUND_2_NIGHT:
	case BackgroundType::BACKGROUND_6_BOSS:
		return 1.15f;
	case BackgroundType::BACKGROUND_4_FOG:
		return 1.05f;
	default:
		return 1.00f;
	}
}

float BattleLightingFrame::SceneGlowScale(BackgroundType bg, bool isLightning, bool isFullyDark,
	bool isTimeStop, float fadeAlpha)
{
	if (!IsBattleBackground(bg) || isFullyDark || isTimeStop)
		return 0.0f;

	const float clampedFade = std::clamp(fadeAlpha, 0.0f, 1.0f);
	if (clampedFade <= 0.001f)
		return 0.0f;

	if (isLightning)
		return 0.85f * clampedFade;

	switch (bg)
	{
	case BackgroundType::BACKGROUND_2_NIGHT:
	case BackgroundType::BACKGROUND_6_BOSS:
		return 1.00f * clampedFade;
	case BackgroundType::BACKGROUND_4_FOG:
		return 0.90f * clampedFade;
	case BackgroundType::BACKGROUND_3_POOL:
	case BackgroundType::BACKGROUND_5_ROOF:
		return 0.55f * clampedFade;
	case BackgroundType::BACKGROUND_1_DAY:
		return 0.45f * clampedFade;
	default:
		return 0.0f;
	}
}

void BattleLightingFrame::DrawEnvironmentTint(Sexy::Graphics* g, BackgroundType bg, bool isLightning,
	bool isFullyDark, bool isTimeStop, float fadeAlpha, uint8_t mapTheme) const
{
	if (!g || !IsBattleBackground(bg) || isLightning || isFullyDark || isTimeStop)
		return;

	const float clampedFade = std::clamp(fadeAlpha, 0.0f, 1.0f);
	if (clampedFade <= 0.001f)
		return;

	Sexy::Color tint(0, 0, 0, 0);
	switch (bg)
	{
	case BackgroundType::BACKGROUND_2_NIGHT:
		if (mapTheme == MapThemeManager::ToUint8(MapTheme::DarkAges))
		{
			// Slightly lighter purple-blue Scheme A fallback tint than vanilla Night (12, 20, 48, 22) for Dark Ages.
			tint = Sexy::Color(18, 20, 52, static_cast<int>(std::lround(14.0f * clampedFade)));
		}
		else
		{
			tint = Sexy::Color(12, 20, 48, static_cast<int>(std::lround(22.0f * clampedFade)));
		}
		break;
	case BackgroundType::BACKGROUND_6_BOSS:
		tint = Sexy::Color(12, 20, 48, static_cast<int>(std::lround(22.0f * clampedFade)));
		break;
	case BackgroundType::BACKGROUND_3_POOL:
		tint = Sexy::Color(16, 42, 62, static_cast<int>(std::lround(10.0f * clampedFade)));
		break;
	case BackgroundType::BACKGROUND_4_FOG:
		tint = Sexy::Color(16, 28, 42, static_cast<int>(std::lround(16.0f * clampedFade)));
		break;
	case BackgroundType::BACKGROUND_5_ROOF:
		tint = Sexy::Color(42, 28, 12, static_cast<int>(std::lround(10.0f * clampedFade)));
		break;
	default:
		return;
	}

	if (tint.mAlpha <= 0)
		return;

	const int prevDrawMode = g->GetDrawMode();
	const Sexy::Color prevColor = g->GetColor();

	g->SetDrawMode(Sexy::Graphics::DRAWMODE_NORMAL);
	g->SetColor(tint);

	const int rx = static_cast<int>(std::floor(static_cast<float>(g->mClipRect.mX) - g->mTransX)) - 1;
	const int ry = static_cast<int>(std::floor(static_cast<float>(g->mClipRect.mY) - g->mTransY)) - 1;
	const int rw = g->mClipRect.mWidth + 2;
	const int rh = g->mClipRect.mHeight + 2;
	g->FillRect(rx, ry, rw, rh);

	g->SetColor(prevColor);
	g->SetDrawMode(prevDrawMode);
}

void BattleLightingFrame::DrawAdditiveGlows(Sexy::Graphics* g, float intensityScale) const
{
	if (!g || mLights.empty() || intensityScale <= 0.001f)
		return;

	Sexy::MemoryImage* glowTexture = EnsureGlowTexture();
	if (!glowTexture)
		return;

	const int prevDrawMode = g->GetDrawMode();
	const bool prevColorize = g->GetColorizeImages();
	const bool prevFastStretch = g->GetFastStretch();
	const Sexy::Color prevColor = g->GetColor();

	g->SetDrawMode(Sexy::Graphics::DRAWMODE_ADDITIVE);
	g->SetColorizeImages(true);
	g->SetFastStretch(false);

	const Sexy::Rect srcRect(0, 0, kGlowTextureSize, kGlowTextureSize);
	for (const BattleLight& light : mLights)
	{
		if (light.category == BattleLightCategory::WarningProtection)
			continue;

		const int alpha = static_cast<int>(std::lround(
			std::clamp(light.intensity * intensityScale, 0.0f, 1.0f) * 255.0f));
		if (alpha <= 0)
			continue;

		const int diameter = static_cast<int>(std::lround(light.radius * 2.0f));
		if (diameter <= 0)
			continue;

		const int left = static_cast<int>(std::lround(light.x - light.radius));
		const int top = static_cast<int>(std::lround(light.y - light.radius));

		g->SetColor(Sexy::Color(light.r, light.g, light.b, alpha));
		g->DrawImage(glowTexture, Sexy::Rect(left, top, diameter, diameter), srcRect);
	}

	g->SetColor(prevColor);
	g->SetFastStretch(prevFastStretch);
	g->SetColorizeImages(prevColorize);
	g->SetDrawMode(prevDrawMode);
}

bool BattleLightingFrame::CompositeLightmapAndGlows(Sexy::Graphics* g, BackgroundType bg,
	bool isLightning, bool isFullyDark, bool isTimeStop, float fadeAlpha, uint8_t mapTheme) const
{
	if (!g || isFullyDark || isTimeStop)
		return false;

	uint8_t ambR = 255, ambG = 255, ambB = 255;
	if (!SupportsLightmapScene(bg, isLightning) || !GetLightmapAmbientColor(bg, fadeAlpha, ambR, ambG, ambB, mapTheme))
	{
		DrawAdditiveGlows(g, 1.0f);
		return false;
	}

	Sexy::SexyAppBase* app = Sexy::gSexyAppBase;
	auto* display = app ? app->mGLInterface.get() : nullptr;
	Sexy::MemoryImage* glowTexture = EnsureGlowTexture();
	if (!display || !glowTexture || g->mDestImage != display->GetScreenImage())
	{
		DrawAdditiveGlows(g, 1.0f);
		return false;
	}

	const float radiusScale = LightmapRadiusScale(bg);
	std::vector<Sexy::GLInterface::BattleLightmapLight> lmLights;
	lmLights.reserve(mLights.size());
	for (const BattleLight& light : mLights)
	{
		const bool isProtection = light.category == BattleLightCategory::WarningProtection;
		const float effRadius = isProtection ? light.radius : (light.radius * radiusScale);
		const float effIntensity = isProtection
			? std::clamp(light.intensity, 0.0f, 1.0f)
			: std::clamp(light.intensity * 1.95f, 0.0f, 1.0f);
		lmLights.push_back({
			light.x, light.y, effRadius,
			light.r, light.g, light.b,
			effIntensity
		});
	}

	if (!display->RenderAndCompositeBattleLightmap(
		glowTexture, ambR, ambG, ambB,
		g->mTransX, g->mTransY, g->mClipRect, lmLights))
	{
		// Seamless fallback to Scheme A if FBO creation or validation failed.
		DrawAdditiveGlows(g, 1.0f);
		return false;
	}

	// Pass 3: limited additive highlight pass so flames/arcs/fireballs glow brightly.
	DrawAdditiveGlows(g, kFullModeHighlightScale);
	return true;
}

int BattleLightingFrame::MaxLightsForPlatform(bool fullMode, bool reducedEffects)
{
#ifdef __ANDROID__
	if (fullMode && !reducedEffects)
		return 16;
	return reducedEffects ? 6 : 12;
#else
	if (fullMode && !reducedEffects)
		return 32;
	return reducedEffects ? 16 : 32;
#endif
}

uint8_t BattleLightingFrame::MinPriorityForEffects(bool reducedEffects)
{
	return reducedEffects ? 3 : 1;
}

void BattleLightingFrame::RecordFrameDrawTimeMs(float drawMs)
{
	if (!std::isfinite(drawMs) || drawMs < 0.0f)
		return;
	auto& state = SharedPerfState();
	if (!state.downgraded)
	{
		if (drawMs > kPerfSlowThresholdMs)
		{
			if (++state.slowStreak >= kPerfSlowFramesToDowngrade)
			{
				state.downgraded = true;
				state.slowStreak = 0;
				state.fastStreak = 0;
			}
		}
		else
		{
			state.slowStreak = 0;
		}
	}
	else
	{
		if (drawMs < kPerfFastThresholdMs)
		{
			if (++state.fastStreak >= kPerfFastFramesToRecover)
			{
				state.downgraded = false;
				state.slowStreak = 0;
				state.fastStreak = 0;
			}
		}
		else
		{
			state.fastStreak = 0;
		}
	}
}

bool BattleLightingFrame::IsPerfDowngraded()
{
	return SharedPerfState().downgraded;
}

void BattleLightingFrame::ResetPerfHysteresis()
{
	SharedPerfState() = {};
}

void BattleLightingFrame::ReleaseSharedResources()
{
	auto& cache = SharedGlowCache();
	cache.image.reset();
	cache.owner = nullptr;
}

BattleLightingFrame& BattleLightingFrame::RemoteInstance()
{
	static BattleLightingFrame instance;
	return instance;
}
