#include "WeatherVfx.h"
#include "LawnEnvironment.h"

#include "GameConstants.h"
#include "SexyAppFramework/SexyAppBase.h"
#include "SexyAppFramework/graphics/Color.h"
#include "SexyAppFramework/graphics/GLImage.h"
#include "SexyAppFramework/graphics/GLInterface.h"
#include "SexyAppFramework/graphics/Graphics.h"
#include "SexyAppFramework/graphics/MemoryImage.h"
#include "SexyAppFramework/graphics/TriVertex.h"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_log.h>
#include <SDL3/SDL_timer.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>

namespace
{
constexpr float kPi = 3.14159265358979323846f;

enum class VfxTexId : size_t
{
	AuroraRibbon = 0,
	LilyPadRipple,
	RainSplashSheet,
	SnowflakesSheet,
	Count
};

constexpr std::array<const char*, static_cast<size_t>(VfxTexId::Count)> kVfxTexRelPaths = {
	"assets/vfx/vfx_aurora_ribbon.png",
	"assets/vfx/vfx_lilypad_ripple_arc.png",
	"assets/vfx/vfx_rain_splash_ripple_sheet.png",
	"assets/vfx/vfx_snowflakes_sheet_3x3.png",
};

struct VfxTexCache
{
	std::array<std::unique_ptr<Sexy::GLImage>, static_cast<size_t>(VfxTexId::Count)> images{};
	std::array<bool, static_cast<size_t>(VfxTexId::Count)> attempted{};
	std::unique_ptr<Sexy::MemoryImage> trailImage;
	std::unique_ptr<Sexy::MemoryImage> starImage;
	Sexy::SexyAppBase* owner = nullptr;

	void Release()
	{
		for (auto& img : images)
			img.reset();
		attempted.fill(false);
		trailImage.reset();
		starImage.reset();
		owner = nullptr;
	}

	Sexy::GLImage* Get(VfxTexId id)
	{
		Sexy::SexyAppBase* app = Sexy::gSexyAppBase;
		if (!app || !app->mGLInterface)
			return nullptr;
		if (owner && owner != app)
			Release();
		owner = app;

		const size_t idx = static_cast<size_t>(id);
		if (!attempted[idx])
		{
			attempted[idx] = true;
			const char* rel = kVfxTexRelPaths[idx];
			images[idx].reset(app->GetImage(rel));
#ifndef __ANDROID__
			if (!images[idx])
			{
				if (const char* base = SDL_GetBasePath())
				{
					std::string baseDir(base);
					std::replace(baseDir.begin(), baseDir.end(), '\\', '/');
					if (!baseDir.empty() && baseDir.back() != '/')
						baseDir.push_back('/');
					constexpr std::array<const char*, 4> kPrefixes{{"", "../", "../../", "../../../"}};
					for (const char* prefix : kPrefixes)
					{
						images[idx].reset(app->GetImage(baseDir + prefix + rel));
						if (images[idx])
							break;
					}
				}
			}
#endif
			if (images[idx])
			{
				images[idx]->mPurgeBits = false;
				images[idx]->mRenderFlags |= Sexy::RenderImageFlag_UseA8R8G8B8;
				if (id == VfxTexId::AuroraRibbon)
					images[idx]->mRenderFlags |= Sexy::RenderImageFlag_Repeat;
			}
			else
			{
				SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
					"WeatherVfx: missing loose texture %s, falling back safely", rel);
			}
		}
		return images[idx].get();
	}

	Sexy::MemoryImage* EnsureStarTexture()
	{
		auto* app = Sexy::gSexyAppBase;
		if (!app || !app->mGLInterface)
			return nullptr;
		if (owner && owner != app)
			Release();
		owner = app;
		if (starImage && starImage->mBits)
			return starImage.get();

		constexpr int size = 32;
		std::array<uint32_t, size * size> pixels{};
		for (int y = 0; y < size; ++y)
			for (int x = 0; x < size; ++x)
			{
				const float u = (x - 15.5f) / 15.5f;
				const float v = (y - 15.5f) / 15.5f;
				const float r2 = u * u + v * v;
				const float rays = std::exp(-74.0f * u * u) + std::exp(-74.0f * v * v);
				const float glow = std::exp(-9.0f * r2) + 0.44f * rays * std::max(0.0f, 1.0f - r2);
				const auto a = static_cast<uint32_t>(std::lround(255 * std::min(1.0f, glow)));
				pixels[y * size + x] = (a << 24) | 0x00FFFFFFu;
			}
		starImage = std::make_unique<Sexy::MemoryImage>(app);
		starImage->mPurgeBits = false;
		starImage->mRenderFlags = Sexy::RenderImageFlag_UseA8R8G8B8;
		starImage->SetImageMode(true, true);
		starImage->SetBits(pixels.data(), size, size, true);
		return starImage.get();
	}

	Sexy::MemoryImage* EnsureTrailTexture()
	{
		Sexy::SexyAppBase* app = Sexy::gSexyAppBase;
		if (!app || !app->mGLInterface)
			return nullptr;
		if (owner && owner != app)
			Release();
		owner = app;

		if (trailImage && trailImage->mBits != nullptr)
			return trailImage.get();

		constexpr int kW = 64;
		constexpr int kH = 16;
		auto img = std::make_unique<Sexy::MemoryImage>(app);
		std::array<uint32_t, kW * kH> pixels{};

		for (int y = 0; y < kH; ++y)
		{
			const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(kH);
			const float dy = std::abs(v - 0.5f) * 2.0f; // 0 at center, 1 at top/bottom edge
			for (int x = 0; x < kW; ++x)
			{
				const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(kW); // 0=tail, 1=head
				// Smooth tapered comet envelope: narrow sharp tail, bright rounded head around u=0.84.
				float along = 0.0f;
				if (u < 0.84f)
				{
					const float t = u / 0.84f;
					along = t * t * (1.35f - 0.35f * t);
				}
				else
				{
					const float t = (1.0f - u) / 0.16f;
					along = std::sqrt(std::clamp(t, 0.0f, 1.0f));
				}
				const float halfWidthFactor = 0.28f + 0.72f * std::pow(u, 0.65f);
				const float normDy = dy / std::max(0.05f, halfWidthFactor);
				const float radial = std::clamp(1.0f - normDy, 0.0f, 1.0f);
				const float cross = radial * radial * (3.0f - 2.0f * radial);
				const float alphaF = std::clamp(along * cross, 0.0f, 1.0f);
				const uint32_t alpha = static_cast<uint32_t>(std::lround(alphaF * 255.0f));
				pixels[static_cast<size_t>(y * kW + x)] = (alpha << 24) | 0x00FFFFFFu;
			}
		}

		img->mPurgeBits = false;
		img->mRenderFlags = Sexy::RenderImageFlag_UseA8R8G8B8;
		img->SetImageMode(true, true);
		img->SetBits(pixels.data(), kW, kH, true);
		trailImage = std::move(img);
		return trailImage.get();
	}
};

VfxTexCache& SharedCache()
{
	static VfxTexCache cache;
	return cache;
}

inline uint32_t PackArgb(uint8_t a, uint8_t r, uint8_t g, uint8_t b) noexcept
{
	return (static_cast<uint32_t>(a) << 24) |
		(static_cast<uint32_t>(r) << 16) |
		(static_cast<uint32_t>(g) << 8) |
		static_cast<uint32_t>(b);
}

inline void EmitQuad(Sexy::TriVertex tris[][3], int& triCount,
	const Sexy::TriVertex& tl, const Sexy::TriVertex& bl,
	const Sexy::TriVertex& tr, const Sexy::TriVertex& br) noexcept
{
	// Exact IsQuadTrianglePairs order: (TL, BL, TR) + (TR, BL, BR) -> IndexedQuads fast path.
	tris[triCount][0] = tl;
	tris[triCount][1] = bl;
	tris[triCount][2] = tr;
	++triCount;
	tris[triCount][0] = tr;
	tris[triCount][1] = bl;
	tris[triCount][2] = br;
	++triCount;
}

inline uint32_t HashU32(uint32_t x) noexcept
{
	x ^= x >> 16;
	x *= 0x7FEB352Du;
	x ^= x >> 15;
	x *= 0x846CA68Bu;
	x ^= x >> 16;
	return x;
}

inline float HashFloat01(uint32_t seed) noexcept
{
	return static_cast<float>(HashU32(seed) & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
}

// One batch of stationary stars and short rippled echoes, independent of the loose ribbon PNG.
void DrawStarReflections(Sexy::Graphics& g, float left, float top, float width, float height, float time)
{
	auto* texture = SharedCache().EnsureStarTexture();
	if (!texture)
		return;
#ifdef __ANDROID__
	constexpr int columns = 10, rows = 3;
#else
	constexpr int columns = 14, rows = 4;
#endif
	Sexy::TriVertex tris[columns * rows * 4][3]{};
	int count = 0;
	auto sparkle = [&](float x, float y, float rx, float ry, uint32_t color) {
		EmitQuad(tris, count,
			Sexy::TriVertex(x - rx, y - ry, 0, 0, color), Sexy::TriVertex(x - rx, y + ry, 0, 1, color),
			Sexy::TriVertex(x + rx, y - ry, 1, 0, color), Sexy::TriVertex(x + rx, y + ry, 1, 1, color));
	};
	for (int i = 0; i < columns * rows; ++i)
	{
		const uint32_t seed = 97u * i + 29u;
		const float phase = HashFloat01(seed) * 2.0f * kPi;
		const float drift = std::sin(time * 0.46f + phase);
		const float pulse = 0.5f + 0.5f * std::sin(time * (0.85f + HashFloat01(seed + 1)) + phase);
		const float x = left + 16 + (width - 32) * (i % columns + HashFloat01(seed + 2)) / columns + 1.6f * drift;
		const float y = top + 8 + (height - 16) * (i / columns + HashFloat01(seed + 3)) / rows;
		const float radius = 2.4f + 2.6f * HashFloat01(seed + 4);
		const auto alpha = static_cast<uint8_t>(32 + 170 * pulse * pulse);
		const auto rgb = i % 9 == 0 ? 0x00FFE9BAu : (i % 2 ? 0x00E6F5FFu : 0x009FDAFFu);
		sparkle(x, y, radius, radius, (uint32_t(alpha) << 24) | rgb);
		if (i % 2 == 0)
			sparkle(x - drift, y + 3.0f, 7.0f + 5.0f * pulse, 1.25f, (uint32_t(alpha / 2) << 24) | rgb);
	}
	g.DrawTrianglesTex(texture, tris, count);
}

// Standalone local snowflake particle pool (completely isolated from PvzpParticleHolder P0/P1/P2 buckets).
struct SnowFlakeParticle
{
	float x = 0.0f;
	float y = 0.0f;
	float vy = 24.0f;
	float baseVx = -10.0f;
	float sizePx = 12.0f;
	float rotation = 0.0f;
	float rotSpeed = 0.3f;
	float swayPhase = 0.0f;
	float swayFreq = 1.4f;
	float swayAmp = 14.0f;
	float age = 0.0f;
	float lifetime = 8.0f;
	uint8_t cellIndex = 0; // 0..8 into 3x3 snowflake sheet
	uint8_t layer = 0;     // 0=far, 1=mid, 2=near
	uint8_t peakAlpha = 185;
};

struct LocalSnowPool
{
	static constexpr int kMaxParticles = 150;
	std::array<SnowFlakeParticle, kMaxParticles> flakes{};
	bool initialized = false;
	uint32_t rngState = 0x9E3779B9u;
	uint64_t lastStepNs = 0;

	uint32_t NextRand() noexcept
	{
		uint32_t x = rngState;
		x ^= x << 13;
		x ^= x >> 17;
		x ^= x << 5;
		rngState = x ? x : 0xA511E9B3u;
		return rngState;
	}

	float RandRange(float lo, float hi) noexcept
	{
		const float t = static_cast<float>(NextRand() & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
		return lo + (hi - lo) * t;
	}

	void Respawn(SnowFlakeParticle& f, bool randomInitialY) noexcept
	{
		f.layer = static_cast<uint8_t>(NextRand() % 3u);
		f.cellIndex = static_cast<uint8_t>(NextRand() % 9u);
		f.x = RandRange(-20.0f, static_cast<float>(BOARD_WIDTH) + 30.0f);
		f.y = randomInitialY
			? RandRange(-10.0f, static_cast<float>(BOARD_HEIGHT) + 10.0f)
			: RandRange(-32.0f, -6.0f);
		const float lf = static_cast<float>(f.layer);
		f.vy = RandRange(24.0f, 38.0f) + lf * 16.0f;
		f.baseVx = -RandRange(6.0f, 16.0f) - lf * 6.0f;
		f.sizePx = RandRange(8.5f, 11.5f) + lf * 3.2f;
		f.rotation = RandRange(0.0f, 2.0f * kPi);
		f.rotSpeed = RandRange(-0.75f, 0.75f);
		f.swayPhase = RandRange(0.0f, 2.0f * kPi);
		f.swayFreq = RandRange(1.0f, 2.1f);
		f.swayAmp = RandRange(8.0f, 18.0f) + lf * 4.0f;
		f.lifetime = RandRange(6.5f, 12.0f);
		f.age = randomInitialY ? RandRange(0.8f, f.lifetime * 0.7f) : 0.0f;
		f.peakAlpha = static_cast<uint8_t>(135 + f.layer * 38);
	}

	void EnsureInit() noexcept
	{
		if (initialized)
			return;
		initialized = true;
		lastStepNs = SDL_GetTicksNS();
		for (auto& f : flakes)
			Respawn(f, true);
	}

	void Reset() noexcept
	{
		initialized = false;
		lastStepNs = 0;
	}

	void Step(int activeCount, float stormRatio) noexcept
	{
		EnsureInit();
		const uint64_t nowNs = SDL_GetTicksNS();
		double dtSec = (nowNs >= lastStepNs)
			? static_cast<double>(nowNs - lastStepNs) * 1e-9
			: 0.0;
		// Guard against double-stepping when coop dual view draws twice in the same frame (<2ms apart).
		if (dtSec < 0.002)
			return;
		lastStepNs = nowNs;
		const float dt = static_cast<float>(std::clamp(dtSec, 0.0, 0.05));

		const float windMul = 1.0f + 1.8f * stormRatio;
		const float fallMul = 1.0f + 0.85f * stormRatio;

		for (int i = 0; i < activeCount; ++i)
		{
			auto& f = flakes[static_cast<size_t>(i)];
			f.age += dt;
			const float swayVx = std::cos(f.age * f.swayFreq + f.swayPhase) * f.swayAmp;
			f.x += (f.baseVx * windMul + swayVx) * dt;
			f.y += f.vy * fallMul * dt;
			f.rotation += f.rotSpeed * dt;

			if (f.x < -30.0f)
				f.x += static_cast<float>(BOARD_WIDTH) + 60.0f;
			else if (f.x > static_cast<float>(BOARD_WIDTH) + 30.0f)
				f.x -= static_cast<float>(BOARD_WIDTH) + 60.0f;

			if (f.age >= f.lifetime || f.y > static_cast<float>(BOARD_HEIGHT) + 26.0f)
				Respawn(f, false);
		}
	}
};

LocalSnowPool& SharedSnowPool()
{
	static LocalSnowPool pool;
	return pool;
}

void DrawSnowOvalFallback(Sexy::Graphics& g, int x, int y, float rx, float ry, const Sexy::Color& color)
{
	static const std::array<Sexy::Point, 12> kOutline{
		Sexy::Point(100, 0), Sexy::Point(87, 50), Sexy::Point(50, 87), Sexy::Point(0, 100),
		Sexy::Point(-50, 87), Sexy::Point(-87, 50), Sexy::Point(-100, 0), Sexy::Point(-87, -50),
		Sexy::Point(-50, -87), Sexy::Point(0, -100), Sexy::Point(50, -87), Sexy::Point(87, -50)};
	std::array<Sexy::Point, kOutline.size()> vertices{};
	for (size_t i = 0; i < kOutline.size(); ++i)
		vertices[i] = Sexy::Point(x + FloatRoundToInt(kOutline[i].mX * rx / 100.0f),
			y + FloatRoundToInt(kOutline[i].mY * ry / 100.0f));
	g.SetColor(color);
	g.PolyFillAA(vertices.data(), static_cast<int>(vertices.size()), true);
}
} // namespace

void WeatherVfx::DrawNightPoolAurora(Sexy::Graphics* g, bool isNight, bool hasPool, bool frozenPool,
	bool fullPool, uint32_t poolCounter, bool reducedEffects)
{
	if (!g || !isNight || !hasPool || reducedEffects)
		return;

	Sexy::GLImage* tex = SharedCache().Get(VfxTexId::AuroraRibbon);
	if (!tex && frozenPool)
		return;

	const float x0 = fullPool ? 0.0f : 35.0f;
	const float y0 = fullPool ? 0.0f : 279.0f;
	const float w = fullPool ? static_cast<float>(BOARD_WIDTH) : 720.0f;
	const float h = fullPool ? static_cast<float>(BOARD_HEIGHT) : 159.0f;
	const float x1 = x0 + w;
	const float y1 = y0 + h;

	const float timeSec = static_cast<float>(poolCounter % 360000u) * 0.01f;

	const int prevDrawMode = g->GetDrawMode();
	const bool prevLinear = g->GetLinearBlend();
	const bool prevColorize = g->GetColorizeImages();
	const Sexy::Color prevColor = g->GetColor();

	g->SetDrawMode(Sexy::Graphics::DRAWMODE_ADDITIVE);
	g->SetLinearBlend(true);
	g->SetColorizeImages(false);

	if (frozenPool)
	{
		// Frozen night pool: ultra-faint static/slow sub-ice luminescence without active water waves.
		const float u0 = std::fmod(timeSec * 0.004f, 1.0f);
		const float u1 = u0 + (fullPool ? 1.25f : 1.05f);
		const uint32_t colEdge = PackArgb(0, 105, 185, 215);
		const uint32_t colMid = PackArgb(26, 110, 190, 220);
		const float yMid = y0 + h * 0.5f;

		Sexy::TriVertex tris[4][3]{};
		int triCount = 0;
		// Two gentle horizontal bands fading to 0 at top/bottom ice coping.
		EmitQuad(tris, triCount,
			Sexy::TriVertex(x0, y0, u0, 0.05f, colEdge),
			Sexy::TriVertex(x0, yMid, u0, 0.50f, colMid),
			Sexy::TriVertex(x1, y0, u1, 0.05f, colEdge),
			Sexy::TriVertex(x1, yMid, u1, 0.50f, colMid));
		EmitQuad(tris, triCount,
			Sexy::TriVertex(x0, yMid, u0, 0.50f, colMid),
			Sexy::TriVertex(x0, y1, u0, 0.95f, colEdge),
			Sexy::TriVertex(x1, yMid, u1, 0.50f, colMid),
			Sexy::TriVertex(x1, y1, u1, 0.95f, colEdge));
		g->DrawTrianglesTex(tex, tris, triCount);
	}
	else if (tex)
	{
		// Unfrozen night pool: 8 horizontal Quad strips with gentle sine UV ripples + soft counter-reflection.
		constexpr int kStrips = 8;
		Sexy::TriVertex tris[kStrips * 4][3]{};
		int triCount = 0;

		const float uSpan = fullPool ? 1.35f : 1.15f;
		const float uScroll1 = std::fmod(timeSec * 0.022f, 1.0f);
		const float uScroll2 = std::fmod(1.0f - std::fmod(timeSec * 0.013f, 1.0f) + 0.37f, 1.0f);
		const float breath = 0.88f + 0.12f * std::sin(timeSec * 0.55f);

		auto emitRibbonLayer = [&](float uScroll, float waveAmp1, float waveAmp2, float waveFreq1, float phaseStep,
			bool flipV, uint8_t r, uint8_t gCol, uint8_t b, float peakAlpha) {
			for (int s = 0; s < kStrips; ++s)
			{
				const float t0 = static_cast<float>(s) / static_cast<float>(kStrips);
				const float t1 = static_cast<float>(s + 1) / static_cast<float>(kStrips);
				const float sy0 = y0 + t0 * h;
				const float sy1 = y0 + t1 * h;

				const float w0 = std::sin(timeSec * waveFreq1 + static_cast<float>(s) * phaseStep) * waveAmp1
					+ std::sin(timeSec * 0.65f - static_cast<float>(s) * 1.40f) * waveAmp2;
				const float w1 = std::sin(timeSec * waveFreq1 + static_cast<float>(s + 1) * phaseStep) * waveAmp1
					+ std::sin(timeSec * 0.65f - static_cast<float>(s + 1) * 1.40f) * waveAmp2;

				const float u0L = uScroll + w0;
				const float u0R = u0L + uSpan;
				const float u1L = uScroll + w1;
				const float u1R = u1L + uSpan;

				const float v0 = flipV ? (0.96f - t0 * 0.92f) : (0.04f + t0 * 0.92f);
				const float v1 = flipV ? (0.96f - t1 * 0.92f) : (0.04f + t1 * 0.92f);

				const float fade0 = std::pow(std::max(0.0f, std::sin(t0 * kPi)), 0.65f);
				const float fade1 = std::pow(std::max(0.0f, std::sin(t1 * kPi)), 0.65f);
				const uint8_t a0 = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround(peakAlpha * fade0)), 0, 255));
				const uint8_t a1 = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround(peakAlpha * fade1)), 0, 255));

				const uint32_t c0 = PackArgb(a0, r, gCol, b);
				const uint32_t c1 = PackArgb(a1, r, gCol, b);

				EmitQuad(tris, triCount,
					Sexy::TriVertex(x0, sy0, u0L, v0, c0),
					Sexy::TriVertex(x0, sy1, u1L, v1, c1),
					Sexy::TriVertex(x1, sy0, u0R, v0, c0),
					Sexy::TriVertex(x1, sy1, u1R, v1, c1));
			}
		};

		// Primary aurora water reflection (peak before breathing and edge attenuation).
		emitRibbonLayer(uScroll1, 0.014f, 0.008f, 1.35f, 0.95f, false, 200, 255, 236, 96.0f * breath);
		// Secondary soft inverted water shimmer.
		emitRibbonLayer(uScroll2, 0.020f, 0.006f, 1.90f, 1.35f, true, 145, 228, 255, 40.0f * breath);

		g->DrawTrianglesTex(tex, tris, triCount);
	}
	if (!frozenPool)
		DrawStarReflections(*g, x0, y0, w, h, timeSec);

	g->SetColor(prevColor);
	g->SetColorizeImages(prevColorize);
	g->SetLinearBlend(prevLinear);
	g->SetDrawMode(prevDrawMode);
}

void WeatherVfx::DrawSwimmerWake(Sexy::Graphics& water, float x, float y, uint32_t tick)
{
	auto* tex = SharedCache().Get(VfxTexId::LilyPadRipple);
	if (!tex || tex->mWidth <= 0 || tex->mHeight <= 0) return;
	const float wave = std::sin((tick % 360000u) * 0.032f + x * 0.031f + y * 0.07f);
	const int width = static_cast<int>(96 + wave * 7);
	water.SetColor(Sexy::Color(217, 244, 255, static_cast<int>(124 - wave * 23)));
	water.DrawImage(tex, Sexy::Rect(static_cast<int>(x) - width / 2, static_cast<int>(y) - 17, width, 30),
		Sexy::Rect(0, 0, tex->mWidth, tex->mHeight));
}

void WeatherVfx::DrawLilyPadRipple(Sexy::Graphics* g, float centerX, float bottomY, uint32_t tick,
	int col, int row, bool isNight, bool reducedEffects)
{
	if (!g)
		return;
	Sexy::GLImage* tex = SharedCache().Get(VfxTexId::LilyPadRipple);
	if (!tex || tex->mWidth <= 0 || tex->mHeight <= 0)
		return;

	const float seed = static_cast<float>((col * 17 + row * 31) % 29) / 29.0f;
	const float tSec = static_cast<float>(tick % 360000u) * 0.01f;
	const int ringCount = reducedEffects ? 1 : 2;

	const int prevDrawMode = g->GetDrawMode();
	const bool prevColorize = g->GetColorizeImages();
	const bool prevFastStretch = g->GetFastStretch();
	const Sexy::Color prevColor = g->GetColor();

	g->SetDrawMode(Sexy::Graphics::DRAWMODE_NORMAL);
	g->SetColorizeImages(true);
	g->SetFastStretch(false);

	const Sexy::Rect srcRect(0, 0, tex->mWidth, tex->mHeight);
	const bool nightRipple = isNight && !reducedEffects;
	const float baseW = nightRipple ? 88.0f : 78.0f;
	const float baseH = nightRipple ? 42.0f : 38.0f;
	constexpr float kPeriodSec = 2.8f;

	for (int r = 0; r < ringCount; ++r)
	{
		const float phase = std::fmod(tSec / kPeriodSec + seed + static_cast<float>(r) * 0.5f, 1.0f);
		const float scale = 0.84f + 0.30f * phase;
		const float fade = std::sin(phase * kPi);
		const int alpha = static_cast<int>(std::lround(nightRipple ? 184.0f * fade : fade * (isNight ? 130.0f : 152.0f)));
		if (alpha <= 2)
			continue;

		const float dw = baseW * scale;
		const float dh = baseH * scale;
		const int left = static_cast<int>(std::lround(centerX - dw * 0.5f));
		const int top = static_cast<int>(std::lround(bottomY + (nightRipple ? 5.0f : 0.0f) - dh * 0.5f));
		const int iw = std::max(1, static_cast<int>(std::lround(dw)));
		const int ih = std::max(1, static_cast<int>(std::lround(dh)));

		g->SetColor(isNight ? Sexy::Color(155, 224, 245, alpha) : Sexy::Color(215, 248, 255, alpha));
		g->DrawImage(tex, Sexy::Rect(left, top, iw, ih), srcRect);
	}

	g->SetColor(prevColor);
	g->SetFastStretch(prevFastStretch);
	g->SetColorizeImages(prevColorize);
	g->SetDrawMode(prevDrawMode);
}

void WeatherVfx::DrawAcidRain(Sexy::Graphics* g, const LawnEnvironment::Rain& rain, LawnEnvironment::RainLayer layer)
{
	if (!g || rain.shade == 0)
		return;

	Sexy::Graphics aRain(*g);
	const bool surface = layer == LawnEnvironment::RainLayer::Surface;
	if (surface)
	{
		// Cover the whole viewport, including panoramic margins and camera translation.
		const auto& clip = g->mClipRect;
		aRain.SetColor(Sexy::Color(18, 63, 24, rain.shade));
		aRain.FillRect(static_cast<int>(std::floor(clip.mX - g->mTransX)) - 1,
			static_cast<int>(std::floor(clip.mY - g->mTransY)) - 1, clip.mWidth + 2, clip.mHeight + 2);
	}
	if (rain.ticksLeft == 0)
		return;

	const int anElapsed = std::max(0, AcidRain::RainTicks - rain.ticksLeft);
	Sexy::GLImage* sheet = SharedCache().Get(VfxTexId::RainSplashSheet);
	if (!sheet || sheet->mWidth < 512 || sheet->mHeight < 512)
	{
		if (surface) return;
		// Safe fallback when loose texture is absent (e.g. headless test runs).
		aRain.SetColor(Sexy::Color(173, 234, 104, 106));
		for (int i = 0; i < 62; ++i)
		{
			const int x = 18 + (i * 193 + anElapsed * 2) % (BOARD_WIDTH - 34);
			const int y = 105 + (i * 251 + anElapsed * 7) % 434;
			aRain.DrawLine(x, y, x - 4, y + 14);
		}
		return;
	}

	aRain.ClipRect(0, 92, BOARD_WIDTH, 465);
	aRain.SetDrawMode(Sexy::Graphics::DRAWMODE_NORMAL);
	aRain.SetColorizeImages(true);
	aRain.SetFastStretch(false);

	const float tSec = static_cast<float>(anElapsed) * 0.01f;

	// 1. Diagonal soft-edged rain streaks (Row 0: 4 x 128x256).
#ifdef __ANDROID__
	const int streakCount = rain.reducedEffects ? 22 : 48;
	const int splashCount = rain.reducedEffects ? 4 : 14;
	const int rippleCount = rain.reducedEffects ? 3 : 9;
#else
	const int streakCount = rain.reducedEffects ? 28 : 68;
	const int splashCount = rain.reducedEffects ? 6 : 22;
	const int rippleCount = rain.reducedEffects ? 4 : 14;
#endif

	constexpr float kWrapW = static_cast<float>(BOARD_WIDTH) + 40.0f;
	constexpr float kWrapH = 475.0f;
	for (int i = 0; !surface && i < streakCount; ++i)
	{
		const uint32_t h1 = HashU32(static_cast<uint32_t>(i) * 2654435761u + 17u);
		const int variant = static_cast<int>(h1 & 3u);
		const int depth = static_cast<int>((h1 >> 2) % 3u); // 0=far, 1=mid, 2=near
		const float speedMul = 0.82f + static_cast<float>(depth) * 0.22f;
		const float vx = -125.0f * speedMul;
		const float vy = 437.5f * speedMul; // exact -4:+14 slope matching rain streak art

		const float startX = HashFloat01(h1 ^ 0x13579BDFu) * kWrapW;
		const float startY = HashFloat01(h1 ^ 0x2468ACE1u) * kWrapH;
		float x = std::fmod(startX + vx * tSec, kWrapW);
		if (x < 0.0f) x += kWrapW;
		x -= 20.0f;
		const float y = 84.0f + std::fmod(startY + vy * tSec, kWrapH);

		const float topFade = std::clamp((y - 84.0f) / 28.0f, 0.0f, 1.0f);
		const float botFade = std::clamp((558.0f - y) / 36.0f, 0.0f, 1.0f);
		const int alpha = static_cast<int>(std::lround(((rain.reducedEffects ? 105.0f : 126.0f) + depth * 28.0f) * topFade * botFade));
		if (alpha <= 2)
			continue;

		const float dw = (rain.reducedEffects ? 18.0f : 20.0f) + depth * 4.5f;
		const float dh = dw * 2.0f;
		const Sexy::Rect srcRect(variant * 128, 0, 128, 256);
		const Sexy::Rect dstRect(
			static_cast<int>(std::lround(x - dw * 0.5f)),
			static_cast<int>(std::lround(y - dh * 0.5f)),
			static_cast<int>(std::lround(dw)),
			static_cast<int>(std::lround(dh)));
		aRain.SetColor(Sexy::Color(173, 234, 104, alpha));
		aRain.DrawImage(sheet, dstRect, srcRect);
	}

	if (!surface) return;

	// 2. Ground / Flower-pot splashes (Row 1: 4 x 128x128 progressive frames).
	const int maxRows = (rain.hasPool && !rain.hasRoof) ? 6 : 5;
	for (int i = 0; i < splashCount; ++i)
	{
		const uint32_t baseSeed = static_cast<uint32_t>(i) * 747796405u + 2891336453u;
		const float period = 0.68f + HashFloat01(baseSeed) * 0.42f;
		const float offset = HashFloat01(baseSeed ^ 0x55AA55AAu) * period;
		const float totalT = tSec + offset;
		const uint32_t cycleIdx = static_cast<uint32_t>(totalT / period);
		const float life = std::fmod(totalT, period) / period;
		if (life >= 0.48f)
			continue;

		const uint32_t posSeed = HashU32(baseSeed ^ (cycleIdx * 2246822519u));
		const int col = static_cast<int>(posSeed % static_cast<uint32_t>(MAX_GRID_SIZE_X));
		const int row = static_cast<int>((posSeed >> 5) % static_cast<uint32_t>(maxRows));
		const bool isWaterTile = !rain.frozenPool &&
			(rain.fullPool || (rain.hasPool && (row == 2 || row == 3)));
		if (isWaterTile)
			continue;

		const float subX = 12.0f + HashFloat01(posSeed ^ 0x11111111u) * static_cast<float>(LAWN_TILE_WIDTH - 24);
		const float subY = 26.0f + HashFloat01(posSeed ^ 0x22222222u) * 44.0f;
		const float sx = static_cast<float>(LAWN_XMIN + col * LAWN_TILE_WIDTH) + subX;
		const float sy = static_cast<float>(LawnEnvironment::GridDrawY(col, row, rain.hasPool, rain.hasRoof)) + subY;

		const float normLife = life / 0.48f;
		const int frame = std::clamp(static_cast<int>(normLife * 4.0f), 0, 3);
		const int alpha = static_cast<int>(std::lround((1.0f - normLife * 0.72f) * 165.0f));
		if (alpha <= 2)
			continue;

		const float sz = 22.0f + HashFloat01(posSeed ^ 0x33333333u) * 9.0f;
		const Sexy::Rect srcRect(frame * 128, 256, 128, 128);
		const Sexy::Rect dstRect(
			static_cast<int>(std::lround(sx - sz * 0.5f)),
			static_cast<int>(std::lround(sy - sz * 0.82f)),
			static_cast<int>(std::lround(sz)),
			static_cast<int>(std::lround(sz)));
		aRain.SetColor(Sexy::Color(182, 242, 118, alpha));
		aRain.DrawImage(sheet, dstRect, srcRect);
	}

	// 3. Unfrozen pool elliptical ripple rings (Row 2: 3 x 160x128).
	if (!rain.frozenPool && (rain.hasPool || rain.fullPool))
	{
		const float wx0 = 48.0f;
		const float wy0 = rain.fullPool ? 105.0f : 290.0f;
		const float ww = 694.0f;
		const float wh = rain.fullPool ? 430.0f : 136.0f;

		for (int i = 0; i < rippleCount; ++i)
		{
			const uint32_t baseSeed = static_cast<uint32_t>(i) * 3266489917u + 668265263u;
			const float period = 0.88f + HashFloat01(baseSeed) * 0.40f;
			const float offset = HashFloat01(baseSeed ^ 0x99669966u) * period;
			const float totalT = tSec + offset;
			const uint32_t cycleIdx = static_cast<uint32_t>(totalT / period);
			const float life = std::fmod(totalT, period) / period;

			const uint32_t posSeed = HashU32(baseSeed ^ (cycleIdx * 374761393u));
			const float rx = wx0 + HashFloat01(posSeed ^ 0x44444444u) * ww;
			const float ry = wy0 + HashFloat01(posSeed ^ 0x88888888u) * wh;

			const int frame = std::clamp(static_cast<int>(life * 3.0f), 0, 2);
			const float scale = 0.62f + 0.58f * life;
			const float fade = std::sin(life * kPi);
			const int alpha = static_cast<int>(std::lround(fade * 170.0f));
			if (alpha <= 2)
				continue;

			const float dw = 44.0f * scale;
			const float dh = 24.0f * scale;
			const Sexy::Rect srcRect(frame * 160, 384, 160, 128);
			const Sexy::Rect dstRect(
				static_cast<int>(std::lround(rx - dw * 0.5f)),
				static_cast<int>(std::lround(ry - dh * 0.5f)),
				static_cast<int>(std::lround(dw)),
				static_cast<int>(std::lround(dh)));
			aRain.SetColor(Sexy::Color(168, 244, 152, alpha));
			aRain.DrawImage(sheet, dstRect, srcRect);
		}
	}
}

void WeatherVfx::DrawSnowfall(Sexy::Graphics* g, const LawnEnvironment::Snow& snow)
{
	if (!g)
		return;

	const float stormRatio = std::clamp(static_cast<float>(snow.fade) / 30.0f, 0.0f, 1.0f);
	Sexy::GLImage* sheet = SharedCache().Get(VfxTexId::SnowflakesSheet);

	if (sheet && sheet->mWidth >= 384 && sheet->mHeight >= 384)
	{
#ifdef __ANDROID__
		const int minFlakes = snow.reducedEffects ? 32 : 48;
		const int maxFlakes = snow.reducedEffects ? 48 : 80;
#else
		const int minFlakes = snow.reducedEffects ? 48 : 80;
		const int maxFlakes = snow.reducedEffects ? 80 : 148;
#endif
		const int activeCount = std::clamp(
			minFlakes + static_cast<int>(std::lround(static_cast<float>(maxFlakes - minFlakes) * stormRatio)),
			1, LocalSnowPool::kMaxParticles);

		auto& pool = SharedSnowPool();
		pool.Step(activeCount, stormRatio);

		// Compute local clip bounds because GLImage::BltTrianglesTex ignores Graphics::mClipRect.
		const float clipMinX = static_cast<float>(g->mClipRect.mX) - g->mTransX;
		const float clipMinY = static_cast<float>(g->mClipRect.mY) - g->mTransY;
		const float clipMaxX = clipMinX + static_cast<float>(g->mClipRect.mWidth);
		const float clipMaxY = clipMinY + static_cast<float>(g->mClipRect.mHeight);

		Sexy::TriVertex tris[LocalSnowPool::kMaxParticles * 2][3]{};
		int triCount = 0;

		constexpr float kCellUv = 1.0f / 3.0f;
		constexpr float kUvPad = 1.5f / 384.0f;

		for (int i = 0; i < activeCount; ++i)
		{
			const auto& f = pool.flakes[static_cast<size_t>(i)];
			const float half = f.sizePx * 0.5f;
			if (f.x + half < clipMinX || f.x - half > clipMaxX ||
				f.y + half < clipMinY || f.y - half > clipMaxY)
				continue;

			const float fadeIn = std::clamp(f.age / 0.6f, 0.0f, 1.0f);
			const float fadeOut = std::clamp((f.lifetime - f.age) / 0.8f, 0.0f, 1.0f);
			const float topEdge = std::clamp((f.y + 8.0f) / 36.0f, 0.0f, 1.0f);
			const float botEdge = std::clamp((static_cast<float>(BOARD_HEIGHT) - f.y) / 40.0f, 0.0f, 1.0f);
			const float env = fadeIn * fadeOut * topEdge * botEdge;
			const int alpha = static_cast<int>(std::lround(static_cast<float>(f.peakAlpha) * env));
			if (alpha <= 2)
				continue;

			const int cellCol = static_cast<int>(f.cellIndex % 3u);
			const int cellRow = static_cast<int>(f.cellIndex / 3u);
			const float u0 = static_cast<float>(cellCol) * kCellUv + kUvPad;
			const float v0 = static_cast<float>(cellRow) * kCellUv + kUvPad;
			const float u1 = static_cast<float>(cellCol + 1) * kCellUv - kUvPad;
			const float v1 = static_cast<float>(cellRow + 1) * kCellUv - kUvPad;

			const float c = std::cos(f.rotation) * half;
			const float s = std::sin(f.rotation) * half;
			// Rotated corners: (-half,-half), (-half,+half), (+half,-half), (+half,+half)
			const float tlx = f.x - c + s, tly = f.y - s - c;
			const float blx = f.x - c - s, bly = f.y - s + c;
			const float trx = f.x + c + s, try_ = f.y + s - c;
			const float brx = f.x + c - s, bry = f.y + s + c;

			const uint32_t col = PackArgb(static_cast<uint8_t>(alpha), 240, 249, 255);
			EmitQuad(tris, triCount,
				Sexy::TriVertex(tlx, tly, u0, v0, col),
				Sexy::TriVertex(blx, bly, u0, v1, col),
				Sexy::TriVertex(trx, try_, u1, v0, col),
				Sexy::TriVertex(brx, bry, u1, v1, col));
		}

		if (triCount > 0)
		{
			const int prevDrawMode = g->GetDrawMode();
			const bool prevLinear = g->GetLinearBlend();
			const bool prevColorize = g->GetColorizeImages();
			g->SetDrawMode(Sexy::Graphics::DRAWMODE_NORMAL);
			g->SetLinearBlend(true);
			g->SetColorizeImages(false);
			g->DrawTrianglesTex(sheet, tris, triCount);
			g->SetColorizeImages(prevColorize);
			g->SetLinearBlend(prevLinear);
			g->SetDrawMode(prevDrawMode);
		}
	}
	else
	{
		// Safe procedural fallback if loose snowflake sheet is absent.
		constexpr int calmCount = 54;
		constexpr int stormCount = 204;
		const int count = calmCount + (stormCount - calmCount) * snow.fade / 30;
		for (int i = 0; i < count; ++i)
		{
			const int layer = i % 3;
			const bool calm = i < calmCount;
			const int speed = calm ? 2 + layer : 4 + layer * 5;
			const int wind = calm ? 1 : 2 + layer * 4;
			const int drift = static_cast<int>(std::sin((snow.phase + i * 13) * 0.023f) * (4 + 4 * layer));
			const int x = (BOARD_WIDTH + (i * 431 - snow.phase * wind / 12 + drift) % BOARD_WIDTH) % BOARD_WIDTH;
			const int y = (i * 197 + snow.phase * speed / 12) % BOARD_HEIGHT;
			const int alpha = calm ? 102 + layer * 15 : (100 + 30 * layer) * snow.fade / 30;
			const float radius = calm ? 1.5f + layer : 1.25f + layer * 1.4f;
			DrawSnowOvalFallback(*g, x, y, radius + 1.5f, radius + 1.5f, Sexy::Color(200, 229, 255, alpha / 5));
			DrawSnowOvalFallback(*g, x, y, radius, radius, Sexy::Color(242, 250, 255, alpha));
		}
	}

	for (int edge = 0; edge < 28 && snow.fade > 0; ++edge)
	{
		const int falloff = 28 - edge;
		g->SetColor(Sexy::Color(176, 221, 251, falloff * falloff * snow.fade / 620));
		g->DrawRect(edge, edge, BOARD_WIDTH - 1 - 2 * edge, BOARD_HEIGHT - 1 - 2 * edge);
	}
}

void WeatherVfx::DrawProjectileTrail(Sexy::Graphics* g, ProjectileTrailKind kind,
	float headX, float headY, float velX, float velY,
	float lengthPx, float halfWidthPx, float alphaScale, bool reducedEffects)
{
	if (!g || lengthPx <= 2.0f || halfWidthPx <= 1.0f || alphaScale <= 0.01f)
		return;

	Sexy::MemoryImage* tex = SharedCache().EnsureTrailTexture();
	if (!tex)
		return;

	float dx = velX;
	float dy = velY;
	const float speed = std::hypot(dx, dy);
	if (speed > 0.05f)
	{
		dx /= speed;
		dy /= speed;
	}
	else
	{
		dx = 1.0f;
		dy = 0.0f;
	}
	const float px = -dy;
	const float py = dx;

	const float effLen = lengthPx * (reducedEffects ? 0.72f : 1.0f);
	const float effHalfW = halfWidthPx * (reducedEffects ? 0.85f : 1.0f);
	const float effAlpha = std::clamp(alphaScale * (reducedEffects ? 0.65f : 1.0f), 0.0f, 1.0f);

	uint8_t r = 255, gCol = 140, b = 38;
	float baseAlpha = 155.0f;
	switch (kind)
	{
	case ProjectileTrailKind::Fire:
		r = 255; gCol = 140; b = 38; baseAlpha = 155.0f;
		break;
	case ProjectileTrailKind::BlueFire:
		r = 74; gCol = 186; b = 255; baseAlpha = 168.0f;
		break;
	case ProjectileTrailKind::Frost:
		r = 122; gCol = 224; b = 255; baseAlpha = 138.0f;
		break;
	}

	const uint8_t headA = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround(baseAlpha * effAlpha)), 0, 255));
	if (headA <= 2)
		return;

	const uint32_t colHead = PackArgb(headA, r, gCol, b);
	const uint32_t colTail = PackArgb(0, r, gCol, b);

	const float frontX = headX + dx * (effHalfW * 0.55f);
	const float frontY = headY + dy * (effHalfW * 0.55f);
	const float tailX = headX - dx * effLen;
	const float tailY = headY - dy * effLen;

	Sexy::TriVertex tris[2][3]{};
	int triCount = 0;
	EmitQuad(tris, triCount,
		Sexy::TriVertex(tailX - px * effHalfW, tailY - py * effHalfW, 0.0f, 0.0f, colTail),
		Sexy::TriVertex(tailX + px * effHalfW, tailY + py * effHalfW, 0.0f, 1.0f, colTail),
		Sexy::TriVertex(frontX - px * effHalfW, frontY - py * effHalfW, 1.0f, 0.0f, colHead),
		Sexy::TriVertex(frontX + px * effHalfW, frontY + py * effHalfW, 1.0f, 1.0f, colHead));

	const int prevDrawMode = g->GetDrawMode();
	const bool prevLinear = g->GetLinearBlend();
	const bool prevColorize = g->GetColorizeImages();

	g->SetDrawMode(Sexy::Graphics::DRAWMODE_ADDITIVE);
	g->SetLinearBlend(true);
	g->SetColorizeImages(false);
	g->DrawTrianglesTex(tex, tris, triCount);

	g->SetColorizeImages(prevColorize);
	g->SetLinearBlend(prevLinear);
	g->SetDrawMode(prevDrawMode);
}

void WeatherVfx::ReleaseSharedResources()
{
	SharedCache().Release();
	SharedSnowPool().Reset();
}
