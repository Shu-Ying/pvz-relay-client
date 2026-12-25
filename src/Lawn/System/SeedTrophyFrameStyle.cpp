#include "SeedTrophyFrameStyle.h"

#include "RelayClient.h"
#include "../Board.h"
#include "../../LawnApp.h"
#include "../../Resources.h"
#include "SexyAppFramework/SexyAppBase.h"
#include "SexyAppFramework/graphics/Color.h"
#include "SexyAppFramework/graphics/GLInterface.h"
#include "SexyAppFramework/graphics/Graphics.h"
#include "SexyAppFramework/graphics/MemoryImage.h"
#include "SexyAppFramework/imagelib/ImageLib.h"

#include <SDL3/SDL_timer.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

namespace SeedTrophyFrameStyle
{
namespace
{
constexpr float kPi = 3.14159265358979323846f;

enum class ImageKind : uint8_t
{
	None = 0,
	SeedBank,
	ShovelBank,
	WoodPanel,
	ButtonPlate,
};

struct ColorStop
{
	float t;
	uint8_t r;
	uint8_t g;
	uint8_t b;
};

struct LumStop
{
	float y;
	float t;
};

constexpr std::array<LumStop, 9> kWoodLumStops = {{
	{0.040f, 0.000f},
	{0.120f, 0.090f},
	{0.170f, 0.160f},
	{0.255f, 0.270f},
	{0.300f, 0.450f},
	{0.340f, 0.700f},
	{0.410f, 0.890f},
	{0.500f, 0.985f},
	{0.620f, 1.000f},
}};

constexpr std::array<ColorStop, 7> kSilverRamp = {{
	{0.00f, 0x1B, 0x20, 0x28},
	{0.14f, 0x25, 0x2A, 0x33},
	{0.28f, 0x3A, 0x41, 0x4E},
	{0.45f, 0x6B, 0x76, 0x87},
	{0.72f, 0xBF, 0xC9, 0xD7},
	{0.90f, 0xE0, 0xE8, 0xF4},
	{1.00f, 0xF2, 0xF6, 0xFC},
}};

constexpr std::array<ColorStop, 7> kGoldRamp = {{
	{0.00f, 0x1F, 0x14, 0x0B},
	{0.14f, 0x2E, 0x1E, 0x12},
	{0.28f, 0x49, 0x31, 0x1B},
	{0.45f, 0x86, 0x5A, 0x22},
	{0.72f, 0xD2, 0xA0, 0x3E},
	{0.90f, 0xEE, 0xCB, 0x70},
	{1.00f, 0xFF, 0xF0, 0xB8},
}};

inline float Smoothstep(float edge0, float edge1, float x)
{
	const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}

inline float Lerp(float a, float b, float t)
{
	return a + (b - a) * t;
}

inline float MapWoodLuminance(float y)
{
	if (y <= kWoodLumStops.front().y)
		return kWoodLumStops.front().t;
	for (size_t i = 0; i + 1 < kWoodLumStops.size(); ++i)
	{
		const auto& a = kWoodLumStops[i];
		const auto& b = kWoodLumStops[i + 1];
		if (y <= b.y)
			return Lerp(a.t, b.t, (y - a.y) / (b.y - a.y));
	}
	return 1.0f;
}

inline void EvalRamp(const std::array<ColorStop, 7>& ramp, float t, float& outR, float& outG, float& outB)
{
	t = std::clamp(t, 0.0f, 1.0f);
	for (size_t i = 0; i + 1 < ramp.size(); ++i)
	{
		const auto& a = ramp[i];
		const auto& b = ramp[i + 1];
		if (t <= b.t)
		{
			const float u = (t - a.t) / (b.t - a.t);
			outR = Lerp(static_cast<float>(a.r), static_cast<float>(b.r), u);
			outG = Lerp(static_cast<float>(a.g), static_cast<float>(b.g), u);
			outB = Lerp(static_cast<float>(a.b), static_cast<float>(b.b), u);
			return;
		}
	}
	const auto& last = ramp.back();
	outR = static_cast<float>(last.r);
	outG = static_cast<float>(last.g);
	outB = static_cast<float>(last.b);
}

inline float ProtectSeedBank(float r, float g, float b, float yLum, float u, float v)
{
	if (u > 0.175f)
		return 0.0f;

	const float maxR = std::max(r, 1.0f);
	const float gRatio = g / maxR;
	const float bRatio = b / maxR;
	float keep = 0.0f;

	// Sun orb & glass highlight in upper-left circular socket.
	const float dx = (u - 0.0874f) / 0.0455f;
	const float dy = (v - 0.3820f) / 0.2320f;
	const float d = std::hypot(dx, dy);
	if (d < 1.08f)
	{
		const float radial = 1.0f - Smoothstep(0.90f, 1.08f, d);
		const float sunYellow = Smoothstep(0.56f, 0.72f, gRatio) * Smoothstep(0.28f, 0.45f, yLum);
		const float sunBright = Smoothstep(0.46f, 0.60f, yLum);
		const float glassWhite = Smoothstep(0.32f, 0.50f, bRatio) * Smoothstep(0.26f, 0.42f, yLum);
		keep = std::max(keep, radial * std::max({sunYellow, sunBright, glassWhite}));
	}

	// Cream sun-value paper note and two translucent Scotch tape strips.
	if (u >= 0.008f && u <= 0.168f && v >= 0.670f && v <= 0.970f)
	{
		const float paperW = Smoothstep(0.48f, 0.62f, yLum) * Smoothstep(0.56f, 0.72f, gRatio);
		const float tapeW = Smoothstep(0.30f, 0.44f, bRatio) * Smoothstep(0.22f, 0.34f, yLum);
		keep = std::max({keep, paperW, tapeW});
	}

	return std::clamp(keep, 0.0f, 1.0f);
}

inline float ProtectShovelBank(float r, float g, float b, float u, float v)
{
	if (u < 0.34f && v < 0.40f)
	{
		const float greenExcess = (g - std::max(r, b)) / 255.0f;
		float keepGreen = Smoothstep(0.02f, 0.10f, greenExcess);
		if (g > r && r < 45.0f && g < 90.0f && u > 0.11f && u < 0.30f && v > 0.11f && v < 0.36f)
			keepGreen = std::max(keepGreen, 0.85f);
		return std::clamp(keepGreen, 0.0f, 1.0f);
	}
	return 0.0f;
}

template <ImageKind Kind, uint8_t Tier>
uint32_t RemapPixel(uint32_t argb, int x, int y, int width, int height)
{
	const uint32_t a = (argb >> 24) & 0xFFu;
	if (a == 0)
		return 0u;

	const float r = static_cast<float>((argb >> 16) & 0xFFu);
	const float g = static_cast<float>((argb >> 8) & 0xFFu);
	const float b = static_cast<float>(argb & 0xFFu);
	const float yLum = (0.299f * r + 0.587f * g + 0.114f * b) / 255.0f;

	const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(std::max(width, 1));
	const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(std::max(height, 1));

	float keep = 0.0f;
	if constexpr (Kind == ImageKind::SeedBank)
		keep = ProtectSeedBank(r, g, b, yLum, u, v);
	else if constexpr (Kind == ImageKind::ShovelBank)
		keep = ProtectShovelBank(r, g, b, u, v);

	if (keep >= 0.999f)
		return argb;

	float t = MapWoodLuminance(yLum);
	if constexpr (Kind == ImageKind::ButtonPlate)
	{
		const float btnSheen = 0.08f * std::cos((v - 0.25f) * kPi * 1.35f);
		const float mask = Smoothstep(0.18f, 0.55f, t) * (1.0f - Smoothstep(0.92f, 1.00f, t));
		t = std::clamp(t + btnSheen * mask, 0.0f, 1.0f);
	}
	else
	{
		// Strictly vertical (v-only) brushed-metal sheen keeps horizontal bank slicing seamless.
		const float sheen = 0.055f * std::cos((v - 0.16f) * kPi * 1.15f);
		const float frameMask = Smoothstep(0.36f, 0.62f, t) * (1.0f - Smoothstep(0.92f, 1.00f, t));
		t = std::clamp(t + sheen * frameMask, 0.0f, 1.0f);
	}

	float mr = 0.0f, mg = 0.0f, mb = 0.0f;
	if constexpr (Tier == 1)
		EvalRamp(kSilverRamp, t, mr, mg, mb);
	else
		EvalRamp(kGoldRamp, t, mr, mg, mb);

	const uint32_t fr = static_cast<uint32_t>(std::clamp<long>(std::lround(Lerp(mr, r, keep)), 0, 255));
	const uint32_t fg = static_cast<uint32_t>(std::clamp<long>(std::lround(Lerp(mg, g, keep)), 0, 255));
	const uint32_t fb = static_cast<uint32_t>(std::clamp<long>(std::lround(Lerp(mb, b, keep)), 0, 255));
	return (a << 24) | (fr << 16) | (fg << 8) | fb;
}

using RegionFilterFn = uint32_t (*)(uint32_t, int, int, int, int);

ImageKind ClassifySourceImage(const Sexy::Image* source)
{
	if (!source)
		return ImageKind::None;
	if (source == Sexy::IMAGE_SEEDBANK)
		return ImageKind::SeedBank;
	if (source == Sexy::IMAGE_SHOVELBANK)
		return ImageKind::ShovelBank;
	if (source == Sexy::IMAGE_SEEDCHOOSER_BUTTON || source == Sexy::IMAGE_SEEDCHOOSER_BUTTON_DISABLED)
		return ImageKind::ButtonPlate;
	if (source == Sexy::IMAGE_SEEDCHOOSER_BACKGROUND || source == Sexy::IMAGE_SEEDCHOOSER_IMITATERADDON)
		return ImageKind::WoodPanel;
	return ImageKind::None;
}

RegionFilterFn SelectFilterFn(ImageKind kind, uint8_t tier)
{
	if (tier == 1)
	{
		switch (kind)
		{
		case ImageKind::SeedBank:    return &RemapPixel<ImageKind::SeedBank, 1>;
		case ImageKind::ShovelBank:  return &RemapPixel<ImageKind::ShovelBank, 1>;
		case ImageKind::WoodPanel:   return &RemapPixel<ImageKind::WoodPanel, 1>;
		case ImageKind::ButtonPlate: return &RemapPixel<ImageKind::ButtonPlate, 1>;
		case ImageKind::None:        return nullptr;
		}
	}
	else if (tier == 2)
	{
		switch (kind)
		{
		case ImageKind::SeedBank:    return &RemapPixel<ImageKind::SeedBank, 2>;
		case ImageKind::ShovelBank:  return &RemapPixel<ImageKind::ShovelBank, 2>;
		case ImageKind::WoodPanel:   return &RemapPixel<ImageKind::WoodPanel, 2>;
		case ImageKind::ButtonPlate: return &RemapPixel<ImageKind::ButtonPlate, 2>;
		case ImageKind::None:        return nullptr;
		}
	}
	return nullptr;
}

struct CachedFrameImage
{
	Sexy::Image* source = nullptr;
	uint8_t tier = 0;
	int srcWidth = 0;
	int srcHeight = 0;
	int srcBitsChanged = 0;
	std::unique_ptr<Sexy::MemoryImage> image;
};

struct TrophyStyleCache
{
	Sexy::SexyAppBase* owner = nullptr;
	std::vector<CachedFrameImage> remapped;
	std::unique_ptr<Sexy::MemoryImage> bevelLineTex;
	std::unique_ptr<Sexy::MemoryImage> sweepBandTex;
	std::unique_ptr<Sexy::MemoryImage> cornerGlintTex;

	void Clear()
	{
		remapped.clear();
		bevelLineTex.reset();
		sweepBandTex.reset();
		cornerGlintTex.reset();
		owner = nullptr;
	}
};

TrophyStyleCache& SharedCache()
{
	static TrophyStyleCache cache;
	return cache;
}

bool EnsureCacheOwner(Sexy::SexyAppBase* app)
{
	if (!app)
		return false;
	auto& cache = SharedCache();
	if (cache.owner != app)
	{
		cache.Clear();
		cache.owner = app;
	}
	return true;
}

bool ReadSourcePixels1x(Sexy::MemoryImage* srcMem, std::vector<uint32_t>& outPixels)
{
	const int w = srcMem->mWidth;
	const int h = srcMem->mHeight;
	if (w <= 0 || h <= 0)
		return false;
	const size_t count = static_cast<size_t>(w) * static_cast<size_t>(h);
	outPixels.resize(count);

	if (srcMem->mBits != nullptr)
	{
		std::memcpy(outPixels.data(), srcMem->mBits.get(), count * sizeof(uint32_t));
		return true;
	}
	if (srcMem->mColorTable != nullptr && srcMem->mColorIndices != nullptr)
	{
		const uint32_t* pal = srcMem->mColorTable.get();
		const uint8_t* idx = srcMem->mColorIndices.get();
		for (size_t i = 0; i < count; ++i)
			outPixels[i] = pal[idx[i]];
		return true;
	}
	if (!srcMem->mFilePath.empty())
	{
		std::unique_ptr<ImageLib::Image> loaded(
			ImageLib::GetImage(srcMem->mFilePath, true, srcMem->mTextureSource.mAlphaColor));
		if (loaded && loaded->GetWidth() == w && loaded->GetHeight() == h && loaded->GetBits() != nullptr)
		{
			std::memcpy(outPixels.data(), loaded->GetBits(), count * sizeof(uint32_t));
			return true;
		}
	}
	if (const uint32_t* bits = srcMem->GetBits(); bits != nullptr)
	{
		std::memcpy(outPixels.data(), bits, count * sizeof(uint32_t));
		return true;
	}
	return false;
}

std::unique_ptr<Sexy::MemoryImage> CreateProceduralTexture(Sexy::SexyAppBase* app, int w, int h, const uint32_t* pixels)
{
	auto img = std::make_unique<Sexy::MemoryImage>(app);
	// Keep CPU pixels intact so GLInterface::DiscardLostContext can re-upload automatically.
	img->mPurgeBits = false;
	img->mRenderFlags = Sexy::RenderImageFlag_UseA8R8G8B8;
	img->SetImageMode(true, true);
	img->SetBits(const_cast<uint32_t*>(pixels), w, h, true);
	return img;
}

bool EnsureOverlayTextures()
{
	Sexy::SexyAppBase* app = Sexy::gSexyAppBase;
	if (!EnsureCacheOwner(app))
		return false;
	auto& cache = SharedCache();

	if (!cache.bevelLineTex || cache.bevelLineTex->mBits == nullptr)
	{
		constexpr int kSize = 8;
		std::array<uint32_t, kSize * kSize> pixels{};
		pixels.fill(0xFFFFFFFFu);
		cache.bevelLineTex = CreateProceduralTexture(app, kSize, kSize, pixels.data());
	}

	if (!cache.sweepBandTex || cache.sweepBandTex->mBits == nullptr)
	{
		constexpr int kSize = 64;
		std::array<uint32_t, kSize * kSize> pixels{};
		for (int y = 0; y < kSize; ++y)
		{
			const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(kSize);
			const float centerU = 0.65f - 0.30f * v;
			for (int x = 0; x < kSize; ++x)
			{
				const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(kSize);
				const float dist = (u - centerU) / 0.115f;
				const float edgeFade = Smoothstep(0.0f, 0.08f, u) * Smoothstep(0.0f, 0.08f, 1.0f - u);
				const float val = std::clamp(std::exp(-0.5f * dist * dist) * edgeFade, 0.0f, 1.0f);
				const uint32_t alpha = static_cast<uint32_t>(std::lround(val * 255.0f));
				pixels[static_cast<size_t>(y * kSize + x)] = (alpha << 24) | 0x00FFFFFFu;
			}
		}
		cache.sweepBandTex = CreateProceduralTexture(app, kSize, kSize, pixels.data());
	}

	if (!cache.cornerGlintTex || cache.cornerGlintTex->mBits == nullptr)
	{
		constexpr int kSize = 32;
		std::array<uint32_t, kSize * kSize> pixels{};
		for (int y = 0; y < kSize; ++y)
		{
			const float dy = (static_cast<float>(y) + 0.5f) / 16.0f - 1.0f;
			for (int x = 0; x < kSize; ++x)
			{
				const float dx = (static_cast<float>(x) + 0.5f) / 16.0f - 1.0f;
				const float r = std::hypot(dx, dy);
				const float core = std::exp(-r * r * 9.5f);
				const float rayH = std::exp(-dy * dy * 48.0f) * std::exp(-dx * dx * 3.8f);
				const float rayV = std::exp(-dx * dx * 48.0f) * std::exp(-dy * dy * 3.8f);
				const float val = std::clamp(0.60f * core + 0.55f * std::max(rayH, rayV), 0.0f, 1.0f) *
					(1.0f - Smoothstep(0.72f, 0.98f, r));
				const uint32_t alpha = static_cast<uint32_t>(std::lround(val * 255.0f));
				pixels[static_cast<size_t>(y * kSize + x)] = (alpha << 24) | 0x00FFFFFFu;
			}
		}
		cache.cornerGlintTex = CreateProceduralTexture(app, kSize, kSize, pixels.data());
	}

	return cache.bevelLineTex && cache.sweepBandTex && cache.cornerGlintTex;
}

struct OverlayPalette
{
	Sexy::Color keyEdge;
	Sexy::Color bounceEdge;
	Sexy::Color innerHairline;
	uint8_t glintR, glintG, glintB;
	uint8_t glintMinA, glintMaxA;
	uint8_t sweepR, sweepG, sweepB;
	uint8_t sweepPeakA;
};

OverlayPalette GetPalette(uint8_t tier)
{
	if (tier == 1)
	{
		return {
			Sexy::Color(232, 242, 255, 78),
			Sexy::Color(175, 194, 218, 38),
			Sexy::Color(200, 216, 236, 28),
			228, 240, 255, 22, 46,
			222, 236, 255, 64,
		};
	}
	return {
		Sexy::Color(255, 242, 196, 86),
		Sexy::Color(238, 196, 108, 42),
		Sexy::Color(246, 216, 136, 30),
		255, 238, 182, 26, 54,
		255, 234, 168, 74,
	};
}

void DrawBevelBar(Sexy::Graphics& overlay, Sexy::MemoryImage* tex, int x, int y, int w, int h, const Sexy::Color& color)
{
	if (!tex || w <= 0 || h <= 0 || color.mAlpha <= 0)
		return;
	overlay.SetColor(color);
	overlay.DrawImage(tex, Sexy::Rect(x, y, w, h), Sexy::Rect(0, 0, tex->mWidth, tex->mHeight));
}

void DrawCornerGlint(Sexy::Graphics& overlay, Sexy::MemoryImage* tex, int cx, int cy, int size,
	const OverlayPalette& pal, double timeSec, double phaseOffset)
{
	if (!tex || size <= 0)
		return;
	const float breath = 0.55f + 0.45f * static_cast<float>(std::sin(timeSec * 1.75 + phaseOffset));
	const int alpha = static_cast<int>(std::lround(
		Lerp(static_cast<float>(pal.glintMinA), static_cast<float>(pal.glintMaxA), breath)));
	if (alpha <= 0)
		return;
	const int half = size / 2;
	overlay.SetColor(Sexy::Color(pal.glintR, pal.glintG, pal.glintB, alpha));
	overlay.DrawImage(tex, Sexy::Rect(cx - half, cy - half, size, size), Sexy::Rect(0, 0, tex->mWidth, tex->mHeight));
}

bool ComputeSweepProgress(double timeSec, double phaseShiftSec, float& outProgress, float& outAlphaScale)
{
	constexpr double kPeriodSec = 6.0;
	constexpr double kTravelSec = 1.2;
	const double wrapped = std::fmod(timeSec + phaseShiftSec, kPeriodSec);
	const double phase = wrapped < 0.0 ? wrapped + kPeriodSec : wrapped;
	if (phase >= kTravelSec)
		return false;
	const float p = static_cast<float>(phase / kTravelSec);
	const float fade = Smoothstep(0.0f, 0.14f, p) * Smoothstep(0.0f, 0.14f, 1.0f - p);
	if (fade <= 0.005f)
		return false;
	outProgress = p;
	outAlphaScale = fade;
	return true;
}

void DrawClippedSweep(Sexy::Graphics& overlay, Sexy::MemoryImage* sweepTex, const Sexy::Rect& stripRect,
	int frameX, int frameY, int frameW, int frameH, const OverlayPalette& pal, float progress, float alphaScale)
{
	if (!sweepTex || stripRect.mWidth <= 0 || stripRect.mHeight <= 0 || frameW <= 0 || frameH <= 0)
		return;
	const int alpha = static_cast<int>(std::lround(static_cast<float>(pal.sweepPeakA) * alphaScale));
	if (alpha <= 0)
		return;

	const float sweepW = std::clamp(static_cast<float>(frameH) * 1.15f, 72.0f, 160.0f);
	const float sweepX = Lerp(static_cast<float>(frameX) - sweepW, static_cast<float>(frameX + frameW), progress);
	const int drawX = static_cast<int>(std::lround(sweepX));
	const int drawW = static_cast<int>(std::lround(sweepW));

	Sexy::Graphics strip(overlay);
	strip.ClipRect(stripRect);
	if (strip.mClipRect.mWidth <= 0 || strip.mClipRect.mHeight <= 0)
		return;
	strip.SetColor(Sexy::Color(pal.sweepR, pal.sweepG, pal.sweepB, alpha));
	strip.DrawImage(sweepTex, Sexy::Rect(drawX, frameY, drawW, frameH),
		Sexy::Rect(0, 0, sweepTex->mWidth, sweepTex->mHeight));
}

void PrepareAdditiveOverlay(Sexy::Graphics& overlay)
{
	overlay.SetLinearBlend(true);
	overlay.SetFastStretch(false);
	overlay.SetDrawMode(Sexy::Graphics::DRAWMODE_ADDITIVE);
	overlay.SetColorizeImages(true);
}
} // namespace

uint8_t ResolveLocalSeedFrameTrophyTier(const LawnApp* app)
{
	if (!app)
		return 0;
	if (app->mAugmentTestActive)
		return static_cast<uint8_t>(std::clamp(app->mAugmentTest.simSelfTrophy, 0, 2));

	const PlayerInfo* profile = app->RealPlayerProfile();
	if (!profile)
		profile = app->LocalMainProfile();
	return LawnApp::ComputeSunflowerTrophyTier(profile);
}

uint8_t ResolveSeatTrophyTier(const LawnApp& app, int seat1Based)
{
	if (!app.mRelay || seat1Based < 1)
		return 0;
	const auto& members = app.mRelay->GetRoom().members;
	for (const auto& member : members)
	{
		if (member.seat == seat1Based)
			return static_cast<uint8_t>(std::clamp<int>(member.sunflowerTrophy, 0, 2));
	}
	return 0;
}

uint8_t ResolveSpectatorTargetTrophyTier(const LawnApp* app)
{
	if (!app || !app->mRelay)
		return 0;
	const int target = app->mRelay->IsSpectateViewActive() ? app->mRelay->SpectatorTarget() : 0;
	return target > 0 ? ResolveSeatTrophyTier(*app, target) : ResolveLocalSeedFrameTrophyTier(app);
}

uint8_t ResolveBoardSeedFrameTrophyTier(const Board* board)
{
	if (!board || !board->mApp)
		return 0;
	if (board->HasConveyorBeltSeedBank() || board->mApp->IsSlotMachineLevel())
		return 0;
	return ResolveLocalSeedFrameTrophyTier(board->mApp);
}

void ResolveCoopTeamTrophyTiers(const LawnApp& app, int seatOverride, uint8_t& outP1Tier, uint8_t& outP2Tier)
{
	outP1Tier = 0;
	outP2Tier = 0;
	if (!app.mRelay)
	{
		outP1Tier = ResolveLocalSeedFrameTrophyTier(&app);
		return;
	}

	const auto& room = app.mRelay->GetRoom();
	const int spectated = app.mRelay->IsSpectateViewActive() ? app.mRelay->SpectatorTarget() : 0;
	const int targetSeat = seatOverride > 0 ? seatOverride : (spectated > 0 ? spectated : room.self);

	for (const auto& member : room.members)
	{
		if (member.seat != targetSeat)
			continue;
		outP1Tier = static_cast<uint8_t>(std::clamp<int>(member.sunflowerTrophy, 0, 2));
		if (member.coopPartner)
			outP2Tier = static_cast<uint8_t>(std::clamp<int>(member.coopPartner->sunflowerTrophy, 0, 2));
		break;
	}

	const bool viewingOwnTeam = !room.observerSeat && targetSeat == room.self &&
		(spectated <= 0 || spectated == room.self);
	if (viewingOwnTeam)
	{
		if (room.coopRole == RelayCoop::Role::P1)
			outP1Tier = ResolveLocalSeedFrameTrophyTier(&app);
		else if (room.coopRole == RelayCoop::Role::P2)
			outP2Tier = ResolveLocalSeedFrameTrophyTier(&app);
	}
}

Sexy::Image* GetTrophyImage(Sexy::Image* source, uint8_t tier)
{
	if (!source || tier < 1 || tier > 2)
		return source;

	const ImageKind kind = ClassifySourceImage(source);
	const RegionFilterFn filterFn = SelectFilterFn(kind, tier);
	if (!filterFn)
		return source;

	auto* srcMem = dynamic_cast<Sexy::MemoryImage*>(source);
	Sexy::SexyAppBase* app = Sexy::gSexyAppBase;
	if (!srcMem || srcMem->mWidth <= 0 || srcMem->mHeight <= 0 || !EnsureCacheOwner(app))
		return source;

	auto& cache = SharedCache();
	for (auto& entry : cache.remapped)
	{
		if (entry.source == source && entry.tier == tier)
		{
			if (entry.image && entry.image->mBits != nullptr &&
				entry.srcWidth == srcMem->mWidth &&
				entry.srcHeight == srcMem->mHeight &&
				entry.srcBitsChanged == srcMem->mBitsChangedCount)
			{
				return entry.image.get();
			}
			entry.image.reset();
			break;
		}
	}

	std::vector<uint32_t> pixels;
	if (!ReadSourcePixels1x(srcMem, pixels))
		return source;

	const int w = srcMem->mWidth;
	const int h = srcMem->mHeight;
	for (int y = 0; y < h; ++y)
		for (int x = 0; x < w; ++x)
			pixels[static_cast<size_t>(y * w + x)] = filterFn(pixels[static_cast<size_t>(y * w + x)], x, y, w, h);

	auto dst = std::make_unique<Sexy::MemoryImage>(app);
	dst->mNumRows = srcMem->mNumRows;
	dst->mNumCols = srcMem->mNumCols;
	// Keep 1x CPU pixels alive for Android DiscardLostContext recovery and 1x fallback.
	dst->mPurgeBits = false;
	dst->mRenderFlags = (srcMem->mRenderFlags & ~Sexy::RenderImageFlag_UseA4R4G4B4) | Sexy::RenderImageFlag_UseA8R8G8B8;
	dst->SetImageMode(true, true);
	dst->SetBits(pixels.data(), w, h, true);
	dst->mTextureSource = srcMem->mTextureSource;
	dst->mTextureSource.mRegionPixelFilter = filterFn;

	Sexy::Image* result = dst.get();
	for (auto& entry : cache.remapped)
	{
		if (entry.source == source && entry.tier == tier)
		{
			entry.srcWidth = w;
			entry.srcHeight = h;
			entry.srcBitsChanged = srcMem->mBitsChangedCount;
			entry.image = std::move(dst);
			return result;
		}
	}
	cache.remapped.push_back(CachedFrameImage{
		source, tier, w, h, srcMem->mBitsChangedCount, std::move(dst)
	});
	return result;
}

void DrawSeedBankTrophyOverlay(Sexy::Graphics* g, int x, int y, int width, int height, uint8_t tier, int sunSlotWidth)
{
	if (!g || tier < 1 || tier > 2 || width <= 16 || height <= 16 || !EnsureOverlayTextures())
		return;

	const auto& cache = SharedCache();
	auto* bevel = cache.bevelLineTex.get();
	auto* sweep = cache.sweepBandTex.get();
	auto* glint = cache.cornerGlintTex.get();
	const OverlayPalette pal = GetPalette(tier);
	const double timeSec = static_cast<double>(SDL_GetTicks()) / 1000.0;
	const int clampedSunW = std::clamp(sunSlotWidth, 24, std::max(24, width - 16));

	Sexy::Graphics overlay(*g);
	PrepareAdditiveOverlay(overlay);

	// Outer bevel rim (skipping bottom-left cream paper note).
	DrawBevelBar(overlay, bevel, x + 4, y + 2, width - 8, 1, pal.keyEdge);
	DrawBevelBar(overlay, bevel, x + 2, y + 4, 1, std::max(0, height - 30), pal.keyEdge);
	DrawBevelBar(overlay, bevel, x + clampedSunW - 2, y + height - 3, width - clampedSunW - 2, 1, pal.bounceEdge);
	DrawBevelBar(overlay, bevel, x + width - 3, y + 4, 1, height - 8, pal.bounceEdge);

	// Inner card trough rim hairlines (strictly outside y in [8, 78] card area).
	const int troughX = x + clampedSunW;
	const int troughW = width - clampedSunW - 8;
	if (troughW > 4)
	{
		DrawBevelBar(overlay, bevel, troughX, y + 7, troughW, 1, pal.innerHairline);
		DrawBevelBar(overlay, bevel, troughX, y + height - 8, troughW, 1, pal.innerHairline);
	}

	// Border-only diagonal sweep (never touches card trough, sun orb, or paper note).
	float progress = 0.0f, alphaScale = 0.0f;
	if (ComputeSweepProgress(timeSec, 0.0, progress, alphaScale))
	{
		DrawClippedSweep(overlay, sweep, Sexy::Rect(x + 3, y + 1, width - 6, 6), x, y, width, height, pal, progress, alphaScale);
		DrawClippedSweep(overlay, sweep, Sexy::Rect(x + clampedSunW - 2, y + height - 7, width - clampedSunW - 1, 6),
			x, y, width, height, pal, progress, alphaScale);
		DrawClippedSweep(overlay, sweep, Sexy::Rect(x + 1, y + 4, 6, std::max(0, height - 30)),
			x, y, width, height, pal, progress, alphaScale);
		DrawClippedSweep(overlay, sweep, Sexy::Rect(x + width - 7, y + 4, 6, std::max(0, height - 8)),
			x, y, width, height, pal, progress, alphaScale);
		DrawClippedSweep(overlay, sweep, Sexy::Rect(x + clampedSunW - 8, y + 6, 6, std::max(0, height - 13)),
			x, y, width, height, pal, progress, alphaScale);
	}

	// Four corner glints (bottom-left glint placed at sun divider corner to avoid paper note).
	DrawCornerGlint(overlay, glint, x + 6, y + 5, 14, pal, timeSec, 0.0);
	DrawCornerGlint(overlay, glint, x + width - 6, y + 5, 14, pal, timeSec, 1.57);
	DrawCornerGlint(overlay, glint, x + width - 6, y + height - 5, 14, pal, timeSec, 3.14);
	DrawCornerGlint(overlay, glint, x + clampedSunW - 5, y + height - 5, 13, pal, timeSec, 4.71);
}

void DrawSeedChooserTrophyOverlay(Sexy::Graphics* g, int x, int y, int width, int height, uint8_t tier, bool hasImitaterAddon)
{
	if (!g || tier < 1 || tier > 2 || width <= 32 || height <= 48 || !EnsureOverlayTextures())
		return;

	const auto& cache = SharedCache();
	auto* bevel = cache.bevelLineTex.get();
	auto* sweep = cache.sweepBandTex.get();
	auto* glint = cache.cornerGlintTex.get();
	const OverlayPalette pal = GetPalette(tier);
	const double timeSec = static_cast<double>(SDL_GetTicks()) / 1000.0;

	Sexy::Graphics overlay(*g);
	PrepareAdditiveOverlay(overlay);

	// Outer bevel rim.
	DrawBevelBar(overlay, bevel, x + 6, y + 2, width - 12, 1, pal.keyEdge);
	DrawBevelBar(overlay, bevel, x + 2, y + 6, 1, height - 12, pal.keyEdge);
	DrawBevelBar(overlay, bevel, x + 6, y + height - 3, width - 12, 1, pal.bounceEdge);
	DrawBevelBar(overlay, bevel, x + width - 3, y + 6, 1, height - 12, pal.bounceEdge);

	// Inner trough perimeter hairline (outside card grid interior).
	const int innerX = x + 11;
	const int innerY = y + 31;
	const int innerW = width - 22;
	const int innerH = height - 41;
	if (innerW > 4 && innerH > 4)
	{
		DrawBevelBar(overlay, bevel, innerX, innerY, innerW, 1, pal.innerHairline);
		DrawBevelBar(overlay, bevel, innerX, innerY + innerH - 1, innerW, 1, pal.innerHairline);
		DrawBevelBar(overlay, bevel, innerX, innerY + 1, 1, innerH - 2, pal.innerHairline);
		DrawBevelBar(overlay, bevel, innerX + innerW - 1, innerY + 1, 1, innerH - 2, pal.innerHairline);
	}

	// Border-only diagonal sweep across header and outer frame strips (never touches card grid).
	float progress = 0.0f, alphaScale = 0.0f;
	if (ComputeSweepProgress(timeSec, 1.35, progress, alphaScale))
	{
		DrawClippedSweep(overlay, sweep, Sexy::Rect(x + 4, y + 1, width - 8, 28), x, y, width, height, pal, progress, alphaScale);
		DrawClippedSweep(overlay, sweep, Sexy::Rect(x + 1, y + 28, 10, height - 32), x, y, width, height, pal, progress, alphaScale);
		DrawClippedSweep(overlay, sweep, Sexy::Rect(x + width - 11, y + 28, 10, height - 32), x, y, width, height, pal, progress, alphaScale);
		DrawClippedSweep(overlay, sweep, Sexy::Rect(x + 4, y + height - 10, width - 8, 9), x, y, width, height, pal, progress, alphaScale);
	}

	// Four outer corners + two header diamond rivets.
	DrawCornerGlint(overlay, glint, x + 8, y + 7, 16, pal, timeSec, 0.3);
	DrawCornerGlint(overlay, glint, x + width - 8, y + 7, 16, pal, timeSec, 1.9);
	DrawCornerGlint(overlay, glint, x + 8, y + height - 7, 16, pal, timeSec, 3.5);
	DrawCornerGlint(overlay, glint, x + width - 8, y + height - 7, 16, pal, timeSec, 5.1);
	DrawCornerGlint(overlay, glint, x + 50, y + 16, 12, pal, timeSec, 0.9);
	DrawCornerGlint(overlay, glint, x + width - 50, y + 16, 12, pal, timeSec, 2.5);

	// Matching outer bevel rim on Imitater addon tab when present.
	if (hasImitaterAddon)
	{
		const int ax = x + 459;
		const int ay = y + 416;
		constexpr int aw = 66;
		constexpr int ah = 93;
		DrawBevelBar(overlay, bevel, ax + 2, ay + 2, aw - 12, 1, pal.keyEdge);
		DrawBevelBar(overlay, bevel, ax + aw - 3, ay + 10, 1, ah - 20, pal.bounceEdge);
		DrawBevelBar(overlay, bevel, ax + 2, ay + ah - 3, aw - 12, 1, pal.bounceEdge);
		DrawCornerGlint(overlay, glint, ax + aw - 8, ay + 8, 11, pal, timeSec, 2.1);
		DrawCornerGlint(overlay, glint, ax + aw - 8, ay + ah - 8, 11, pal, timeSec, 4.2);
	}
}

void DrawToolSlotTrophyOverlay(Sexy::Graphics* g, const Sexy::Rect& rect, uint8_t tier)
{
	if (!g || tier < 1 || tier > 2 || rect.mWidth <= 16 || rect.mHeight <= 16 || !EnsureOverlayTextures())
		return;

	const auto& cache = SharedCache();
	auto* bevel = cache.bevelLineTex.get();
	auto* sweep = cache.sweepBandTex.get();
	auto* glint = cache.cornerGlintTex.get();
	const OverlayPalette pal = GetPalette(tier);
	const double timeSec = static_cast<double>(SDL_GetTicks()) / 1000.0;
	const int x = rect.mX;
	const int y = rect.mY;
	const int w = rect.mWidth;
	const int h = rect.mHeight;

	Sexy::Graphics overlay(*g);
	PrepareAdditiveOverlay(overlay);

	DrawBevelBar(overlay, bevel, x + 3, y + 2, w - 6, 1, pal.keyEdge);
	DrawBevelBar(overlay, bevel, x + 2, y + 3, 1, h - 6, pal.keyEdge);
	DrawBevelBar(overlay, bevel, x + 3, y + h - 3, w - 6, 1, pal.bounceEdge);
	DrawBevelBar(overlay, bevel, x + w - 3, y + 3, 1, h - 6, pal.bounceEdge);

	float progress = 0.0f, alphaScale = 0.0f;
	if (ComputeSweepProgress(timeSec, 0.55, progress, alphaScale))
	{
		DrawClippedSweep(overlay, sweep, Sexy::Rect(x + 2, y + 1, w - 4, 6), x, y, w, h, pal, progress, alphaScale);
		DrawClippedSweep(overlay, sweep, Sexy::Rect(x + 2, y + h - 7, w - 4, 6), x, y, w, h, pal, progress, alphaScale);
		DrawClippedSweep(overlay, sweep, Sexy::Rect(x + 1, y + 6, 6, h - 12), x, y, w, h, pal, progress, alphaScale);
		DrawClippedSweep(overlay, sweep, Sexy::Rect(x + w - 7, y + 6, 6, h - 12), x, y, w, h, pal, progress, alphaScale);
	}

	DrawCornerGlint(overlay, glint, x + 5, y + 5, 11, pal, timeSec, 0.4);
	DrawCornerGlint(overlay, glint, x + w - 5, y + 5, 11, pal, timeSec, 2.0);
	DrawCornerGlint(overlay, glint, x + 5, y + h - 5, 11, pal, timeSec, 3.6);
	DrawCornerGlint(overlay, glint, x + w - 5, y + h - 5, 11, pal, timeSec, 5.2);
}

void DrawStartButtonTrophyOverlay(Sexy::Graphics* g, const Sexy::Rect& rect, uint8_t tier, bool enabled)
{
	if (!g || !enabled || tier < 1 || tier > 2 || rect.mWidth <= 12 || rect.mHeight <= 10 || !EnsureOverlayTextures())
		return;

	const auto& cache = SharedCache();
	auto* bevel = cache.bevelLineTex.get();
	auto* glint = cache.cornerGlintTex.get();
	const OverlayPalette pal = GetPalette(tier);
	const double timeSec = static_cast<double>(SDL_GetTicks()) / 1000.0;
	const int x = rect.mX;
	const int y = rect.mY;
	const int w = rect.mWidth;
	const int h = rect.mHeight;

	Sexy::Graphics overlay(*g);
	PrepareAdditiveOverlay(overlay);

	DrawBevelBar(overlay, bevel, x + 4, y + 2, w - 8, 1, pal.keyEdge);
	DrawBevelBar(overlay, bevel, x + 2, y + 4, 1, h - 8, pal.keyEdge);
	DrawBevelBar(overlay, bevel, x + 4, y + h - 3, w - 8, 1, pal.bounceEdge);
	DrawBevelBar(overlay, bevel, x + w - 3, y + 4, 1, h - 8, pal.bounceEdge);
	DrawCornerGlint(overlay, glint, x + 6, y + 5, 10, pal, timeSec, 0.8);
	DrawCornerGlint(overlay, glint, x + w - 6, y + 5, 10, pal, timeSec, 2.4);
}

void ReleaseSharedResources()
{
	SharedCache().Clear();
}
}
