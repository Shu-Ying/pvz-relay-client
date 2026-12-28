#include "BattleLighting.h"
#include "GameConstants.h"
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
	std::unique_ptr<Sexy::MemoryImage> ribbon;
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
	cache.ribbon.reset();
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

constexpr int kBandWidth = 64, kBandHeight = 8;

Sexy::MemoryImage* EnsureReflectionTexture()
{
	auto* app = Sexy::gSexyAppBase;
	if (!app || !app->mGLInterface)
		return nullptr;
	auto& cache = SharedGlowCache();
	if (cache.owner != app)
	{
		cache.image.reset();
		cache.ribbon.reset();
		cache.owner = app;
	}
	if (cache.ribbon && cache.ribbon->mBits)
		return cache.ribbon.get();

	std::array<uint32_t, kBandWidth * kBandHeight> pixels{};
	for (int y = 0; y < kBandHeight; ++y)
		for (int x = 0; x < kBandWidth; ++x)
		{
			const float u = std::abs(x - 31.5f) / 31.5f;
			const float v = std::abs(y - 3.5f) / 3.5f;
			const float feather = 1.0f - u * u * (3.0f - 2.0f * u);
			const auto alpha = static_cast<uint32_t>(std::lround(255 * feather * (1.0f - v * v)));
			pixels[y * kBandWidth + x] = (alpha << 24) | 0x00FFFFFFu;
		}
	cache.ribbon = std::make_unique<Sexy::MemoryImage>(app);
	cache.ribbon->mPurgeBits = false;
	cache.ribbon->mRenderFlags = Sexy::RenderImageFlag_UseA8R8G8B8;
	cache.ribbon->SetImageMode(true, true);
	cache.ribbon->SetBits(pixels.data(), kBandWidth, kBandHeight, true);
	return cache.ribbon.get();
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

void BattleLightingFrame::SubmitPlant(SeedType seed, float x, float y, float scale, uint8_t minPriority,
	bool asleep, bool smallSunshroom, bool burst)
{
	switch (seed)
	{
	case SEED_TORCHWOOD:
		Submit({x + 38, y + 34, 115, 255, 145, 45, 0.38f * scale, 5, BattleLightCategory::Torchwood});
		break;
	case SEED_PLANTERN:
		Submit(PlanternLight(x, y, scale));
		break;
	case SEED_LIGHTNING_REED:
		if (minPriority <= 1)
			Submit({x + 40, y + 34, 70, 100, 215, 255, 0.20f * scale, 1, BattleLightCategory::LightningReed});
		break;
	case SEED_SNAPDRAGON:
		if (minPriority <= (burst ? 2 : 1))
			Submit({x + 42, y + 34, burst ? 110.f : 68.f, 255, uint8_t(burst ? 150 : 135), 45,
				(burst ? 0.32f : 0.18f) * scale, uint8_t(burst ? 2 : 1), BattleLightCategory::Snapdragon});
		break;
	case SEED_SUNFLOWER: case SEED_TWINSUNFLOWER: case SEED_PRIMAL_SUNFLOWER: case SEED_SUNSHROOM:
		if (!asleep && minPriority <= 1)
			Submit({x + 38, y + 42, seed == SEED_SUNSHROOM && smallSunshroom ? 45.f : 65.f,
				255, 215, 95, 0.18f * scale, 1, BattleLightCategory::SunPlant});
		break;
	default: break;
	}
}

void BattleLightingFrame::SubmitSun(CoinType kind, float x, float y, float scale, float brightness)
{
	if (kind != COIN_SUN && kind != COIN_SMALLSUN && kind != COIN_LARGESUN) return;
	if (!(scale > 0) || !std::isfinite(scale)) return;
	const bool small = kind == COIN_SMALLSUN, large = kind == COIN_LARGESUN;
	const float radius = small ? 76.f : large ? 112.f : 94.f;
	const float intensity = small ? 0.16f : large ? 0.24f : 0.21f;
	Submit({x, y, radius, 255, 228, 118, intensity * brightness, 3, BattleLightCategory::Sun,
		false, y + 24, 0, std::clamp(scale, 0.35f, 1.6f)});
}

void BattleLightingFrame::SubmitFire(float x, float y, float shadowY, float vx, bool big, bool blue, float brightness)
{
	Submit({x, y, big ? 82.f : 68.f, uint8_t(blue ? 90 : 255), uint8_t(blue ? 175 : 130),
		uint8_t(blue ? 255 : 40), 0.30f * brightness, 2, BattleLightCategory::FirePea,
		false, shadowY, vx, big ? 1.4f : 1.f});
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
	switch (clamped.category)
	{
	case BattleLightCategory::Torchwood: case BattleLightCategory::Plantern: clamped.priority = 5; break;
	case BattleLightCategory::ExplorerTorch: clamped.priority = 4; break;
	case BattleLightCategory::Sun: clamped.priority = 3; break;
	case BattleLightCategory::FirePea: clamped.priority = 2; break;
	case BattleLightCategory::IceProjectile: clamped.priority = 1; break;
	default: break;
	}
	mLights.push_back(clamped);
}

void BattleLightingFrame::Finalize(int maxLights, bool enhanceNightLights, uint32_t tick)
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

	// Apply after ranking and merging so the night palette never changes the light budget.
	if (enhanceNightLights)
	{
		const float time = static_cast<float>(tick % 360000u) * 0.01f;
		for (auto& light : merged)
		{
			float gain, spread;
			switch (light.category)
			{
			case BattleLightCategory::Snapdragon:
			case BattleLightCategory::Torchwood:
			case BattleLightCategory::ExplorerTorch:
				gain = 1.35f;
				spread = 1.20f;
				break;
			case BattleLightCategory::Plantern:
				gain = 1.45f;
				spread = 1.18f;
				break;
			case BattleLightCategory::FirePea:
			case BattleLightCategory::BossFireball:
				gain = 1.25f;
				spread = 1.15f;
				break;
			case BattleLightCategory::IceProjectile:
			case BattleLightCategory::BossIceball:
				gain = 1.20f;
				spread = 1.12f;
				break;
			default:
				continue;
			}
			// Some replica sources already exceed the local highlight ceiling.
			if (light.intensity < 0.55f)
			{
				light.radius *= std::lerp(1.0f, spread, std::min(1.0f, (0.55f - light.intensity) / 0.10f));
				light.intensity = std::min(0.55f, light.intensity * gain);
			}
			// Keep blue fire blue. Slow spatial phase also keeps moving projectiles coherent.
			light.warmCore = light.category == BattleLightCategory::Torchwood || light.category == BattleLightCategory::Snapdragon ||
				light.category == BattleLightCategory::ExplorerTorch ||
				light.category == BattleLightCategory::BossFireball ||
				(light.category == BattleLightCategory::FirePea && light.r > light.b);
			if (light.warmCore)
			{
				const float phase = light.x * 0.013f + light.y * 0.021f;
				const float flicker = 0.65f * std::sin(time * 3.1f + phase) + 0.35f * std::sin(time * 5.3f - phase);
				light.radius *= 1.0f + 0.065f * flicker;
				light.intensity = std::min(1.0f, light.intensity * (1.0f + 0.08f * flicker));
			}
		}
	}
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
	// Dark Ages (MapTheme::DarkAges) Lightmap ambient color; slightly brighter than vanilla Night (68, 84, 132)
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
			baseR = 68.0f;
			baseG = 84.0f;
			baseB = 132.0f;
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
		baseR = 80.0f;
		baseG = 100.0f;
		baseB = 140.0f;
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
			// Slightly lighter purple-blue Scheme A fallback tint than vanilla Night (5, 11, 32, 72) for Dark Ages.
			tint = Sexy::Color(18, 20, 52, static_cast<int>(std::lround(14.0f * clampedFade)));
		}
		else
		{
			tint = Sexy::Color(5, 11, 32, static_cast<int>(std::lround(72.0f * clampedFade)));
		}
		break;
	case BackgroundType::BACKGROUND_6_BOSS:
		tint = Sexy::Color(12, 20, 48, static_cast<int>(std::lround(22.0f * clampedFade)));
		break;
	case BackgroundType::BACKGROUND_3_POOL:
		tint = Sexy::Color(16, 42, 62, static_cast<int>(std::lround(10.0f * clampedFade)));
		break;
	case BackgroundType::BACKGROUND_4_FOG:
		tint = Sexy::Color(5, 14, 34, static_cast<int>(std::lround(78.0f * clampedFade)));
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

namespace
{
// A lily's crest sits at grid Y + 25 + 61 (+/-2 bob). Start just beyond it.
// Only 13 pixels of exposed water remain below the lower row in the normal pool.
constexpr int kBands = 11;
constexpr int ReflectionBandY(int anchor, int bottom, int index)
{
	return anchor + (std::min(28, bottom - 3 - anchor) * index + 5) / (kBands - 1);
}
static_assert(ReflectionBandY(340, 438, kBands - 1) == 368);
static_assert(ReflectionBandY(425, 438, kBands - 1) == 435);
}

BattleLight BattleLightingFrame::PlanternLight(float x, float y, float sceneScale)
{
	return {x + 40, y + 38, 135, 255, 220, 120, 0.26f * sceneScale, 5, BattleLightCategory::Plantern};
}

std::array<BattleLightingFrame::ShadowSource, 2> BattleLightingFrame::ShadowLights(float x, float y, float range) const
{
	std::array<ShadowSource, 2> result{};
	// Select the dominant emitter first, then search again outside its cone. No per-caster allocation.
	for (int pass = 0; pass < 2; ++pass)
	{
		auto& best = result[pass];
		for (const auto& light : mLights)
		{
			if (light.category != BattleLightCategory::Torchwood && light.category != BattleLightCategory::Plantern &&
				light.category != BattleLightCategory::ExplorerTorch && light.category != BattleLightCategory::Sun)
				continue;
			const float dx = x - light.x, dy = y - light.y;
			const float d2 = dx * dx + dy * dy;
			if (d2 < 16 * 16 || d2 >= range * range) continue;
			const float distance = std::sqrt(d2);
			if (pass)
			{
				const auto& main = result[0];
				const float sx = dx - main.dx, sy = dy - main.dy;
				constexpr float cos35 = 0.819152f;
				if (sx * sx + sy * sy < 32 * 32 ||
					dx * main.dx + dy * main.dy > cos35 * distance * main.distance)
					continue;
			}
			const float weight = light.intensity * (range - distance) / (distance + 48.0f);
			// Stable ties across the local plant list and the replica's unordered map.
			if (weight > best.weight || (weight == best.weight &&
				(dx > best.dx || (dx == best.dx && dy > best.dy))))
				best = {dx, dy, distance, weight};
		}
		if (best.weight <= 0) break;
	}
	return result;
}

void BattleLightingFrame::DrawSunGlint(Sexy::Graphics* g, float x, float y, bool fullPool, uint32_t tick, float opacity)
{
	const int left = fullPool ? 0 : 35, top = fullPool ? 0 : 279;
	const int width = fullPool ? BOARD_WIDTH : 720, height = fullPool ? BOARD_HEIGHT : 159;
	if (x < left || x >= left + width || y < top - 60 || y >= top + height - 2 || opacity <= 0)
		return;
	auto* band = EnsureReflectionTexture();
	if (!band) return;
	Sexy::Graphics water(*g);
	water.ClipRect(left, top, width, height);
	water.SetDrawMode(Sexy::Graphics::DRAWMODE_ADDITIVE);
	water.SetColorizeImages(true);
	water.SetFastStretch(false);
	const float wave = std::sin((tick % 360000u) * 0.028f + x * 0.05f);
	const float fade = std::clamp((y - top + 60) / 60, 0.0f, 1.0f);
	water.SetColor(Sexy::Color(255, 222, 114, static_cast<int>((76 + 16 * wave) * fade * opacity)));
	const int cy = std::clamp(static_cast<int>(y + 24), top + 3, top + height - 3);
	water.DrawImage(band, Sexy::Rect(static_cast<int>(x + 3 * wave) - 21, cy - 2, 42, 4),
		Sexy::Rect(0, 0, kBandWidth, kBandHeight));
}

void BattleLightingFrame::DrawPoolReflections(Sexy::Graphics* g, uint32_t tick, bool fullPool) const
{
	if (!g || mLights.empty())
		return;
	auto* band = EnsureReflectionTexture();
	if (!band)
		return;

	Sexy::Graphics water(*g);
	const int top = fullPool ? 0 : 279;
	const int bottom = fullPool ? BOARD_HEIGHT : 438;
	water.ClipRect(fullPool ? 0 : 35, top, fullPool ? BOARD_WIDTH : 720, bottom - top);
	water.SetDrawMode(Sexy::Graphics::DRAWMODE_ADDITIVE);
	water.SetColorizeImages(true);
	water.SetFastStretch(false);
	const Sexy::Rect src(0, 0, kBandWidth, kBandHeight);
	const float time = static_cast<float>(tick % 360000u) * 0.01f;
	for (const auto& light : mLights)
	{
		if (light.category == BattleLightCategory::Sun)
		{
			DrawSunGlint(g, light.x, light.y, fullPool, tick, std::min(1.f, light.intensity * 5));
			continue;
		}
		if (light.category == BattleLightCategory::FirePea)
		{
			if (!(light.surfaceY >= top && light.surfaceY < bottom) ||
				light.x < (fullPool ? 0 : 35) || light.x >= (fullPool ? BOARD_WIDTH : 755)) continue;
			const bool big = light.spriteScale > 1, blue = light.b > light.r;
			const int length = big ? 64 : 44, core = big ? 30 : 20;
			const float wave = std::sin(time * 3.2f + light.x * 0.055f + light.surfaceY * 0.09f);
			const int x = int(light.x + 2.2f * wave), y = std::min(int(light.surfaceY + 9), bottom - 5);
			const float fade = std::min(1.f, light.intensity * 3) * (0.92f + 0.08f * wave);
			water.SetColor(blue ? Sexy::Color(80, 170, 255, int(112 * fade)) : Sexy::Color(255, 116, 23, int(112 * fade)));
			water.DrawImage(band, Sexy::Rect(x - length / 2 + (light.velocityX < 0 ? 1 : -1) * length / 3, y - 3, length, 6), src);
			water.SetColor(blue ? Sexy::Color(160, 235, 255, int(132 * fade)) : Sexy::Color(255, 224, 112, int(132 * fade)));
			water.DrawImage(band, Sexy::Rect(x - core / 2, y - 2, core, 4), src);
			continue;
		}
		const bool lamp = light.category == BattleLightCategory::Plantern;
		if (!lamp && light.category != BattleLightCategory::Torchwood && light.category != BattleLightCategory::ExplorerTorch)
			continue;
		// Project nearby bank lights inward. Fade out distant rows instead of pinning them to the rim.
		const float foot = light.y + (light.category == BattleLightCategory::Torchwood ? 56.0f : 50.0f);
		const float distance = std::abs(foot - std::clamp(foot, float(top), float(bottom)));
		const float strength = std::min(1.0f, light.intensity * (lamp ? 1.35f : 2.6f)) * (1.0f - distance / 120.0f);
		if (strength <= 0.0f)
			continue;
		const int anchor = std::clamp(static_cast<int>(std::lround(foot)), top + 4, bottom - 13);
		const bool compact = bottom - anchor < 25;
		const float phase = light.x * 0.07f + light.y * 0.03f;
		for (int i = 0; i < kBands; ++i)
		{
			const float wave = std::sin(time * 2.3f + phase + i * 1.65f);
			const float swell = std::sin(time * 1.6f - phase + i * 2.47f);
			const int width = 63 - 3 * i + static_cast<int>(swell * 14);
			const int center = static_cast<int>(std::lround(light.x + wave * (7 + i) + swell * 4));
			const int y = ReflectionBandY(anchor, bottom, i);
			const int height = compact ? 2 : 3 + i % 3;
			const float fade = strength * (1.0f - 0.072f * i) * (0.91f + 0.09f * wave) * (compact ? 0.60f : 1.0f);
			water.SetColor(Sexy::Color(255, lamp ? 206 : 120, lamp ? 100 : 24, static_cast<int>(165 * fade)));
			water.DrawImage(band, Sexy::Rect(center - width / 2, y - height / 2, width, height), src);
			const int core = width * 2 / 5;
			water.SetColor(Sexy::Color(255, 235, 150, static_cast<int>(145 * fade)));
			water.DrawImage(band, Sexy::Rect(center - core / 2, y - 1, core, 2), src);
		}
	}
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

		g->SetColor(light.warmCore ? Sexy::Color(255, 135, 38, alpha * 4 / 5) : Sexy::Color(light.r, light.g, light.b, alpha));
		g->DrawImage(glowTexture, Sexy::Rect(left, top, diameter, diameter), srcRect);
		if (light.category == BattleLightCategory::Plantern)
		{
			// Both lobes sample the same center-peaked (1-r)^2.2 texture, with no annular particle.
			const int core = std::max(1, static_cast<int>(diameter * 0.48f));
			g->SetColor(Sexy::Color(255, 239, 167, alpha * 2 / 5));
			g->DrawImage(glowTexture, Sexy::Rect(left + (diameter - core) / 2, top + (diameter - core) / 2, core, core), srcRect);
		}
		else if (light.warmCore)
		{
			const int core = std::max(1, static_cast<int>(diameter * 0.36f));
			g->SetColor(Sexy::Color(255, 226, 138, alpha / 2));
			g->DrawImage(glowTexture, Sexy::Rect(left + (diameter - core) / 2, top + (diameter - core) / 2, core, core), srcRect);
		}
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
	cache.ribbon.reset();
	cache.owner = nullptr;
}

BattleLightingFrame& BattleLightingFrame::RemoteInstance()
{
	static BattleLightingFrame instance;
	return instance;
}
