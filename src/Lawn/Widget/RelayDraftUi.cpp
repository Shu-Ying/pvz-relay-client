#include "RelayDraftUi.h"
#include "RelaySlateUi.h"
#include "CoopHudView.h"
#include "../Plant.h"
#include "../Board.h"
#include "../SeedPacket.h"
#include "../System/ActiveGameConfig.h"
#include "../System/AttributeResolution.h"
#include "../System/BattleHud.h"
#include "../System/EnemyHex.h"
#include "../System/RelayClient.h"
#include "../System/RelaySpectatorView.h"
#include "../../LawnApp.h"
#include "../../Resources.h"
#include "graphics/GLImage.h"
#include "graphics/GLInterface.h"
#include "misc/SexyMatrix.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <format>
#include <memory>

namespace RelayDraftUi
{
namespace
{
using namespace RelaySlateUi;
namespace C = RelaySlateUi::Colors;

enum class DraftTexId : std::size_t
{
	PanelFrame = 0,
	PlantCardBg,
	HexSilver,
	HexGold,
	HexPrismatic,
	HexAmplified,
	HexPact,
	HexPollutionTray,
	BtnNormal,
	BtnAmplified,
	BtnPact,
	FxStarSparkle,
	Dock, Capsule, Crest, Panel, Medallion, Tab,
	StatPanelAlly,
	StatPanelZombie,
	Count
};

constexpr std::array<const char*, static_cast<std::size_t>(DraftTexId::Count)> kDraftTexRelPaths = {
	"assets/ui/draft_panel_frame.png",
	"assets/ui/plant_card_bg.png",
	"assets/ui/hex_card_silver.png",
	"assets/ui/hex_card_gold.png",
	"assets/ui/hex_card_prismatic.png",
	"assets/ui/hex_card_amplified.png",
	"assets/ui/hex_card_pact.png",
	"assets/ui/hex_pollution_tray.png",
	"assets/ui/btn_refresh_normal.png",
	"assets/ui/btn_refresh_amplified.png",
	"assets/ui/btn_refresh_pact.png",
	"assets/ui/fx_star_sparkle.png",
	"assets/ui/hud_tomb_dock.png",
	"assets/ui/hud_tomb_capsule.png",
	"assets/ui/hud_tomb_crest.png",
	"assets/ui/hud_tomb_panel.png",
	"assets/ui/hud_rush_medallion.png",
	"assets/ui/hud_tomb_tab.png",
	"assets/ui/draft_stat_panel_ally.png",
	"assets/ui/draft_stat_panel_zombie.png",
};

struct DraftTexCache
{
	std::array<std::unique_ptr<Sexy::GLImage>, static_cast<std::size_t>(DraftTexId::Count)> mImages{};
	std::array<bool, static_cast<std::size_t>(DraftTexId::Count)> mAttempted{};
	LawnApp* mOwnerApp = nullptr;

	Sexy::GLImage* Get(LawnApp* app, DraftTexId id)
	{
		if (!app)
			return nullptr;
		if (mOwnerApp && mOwnerApp != app)
			Release();
		mOwnerApp = app;

		const std::size_t idx = static_cast<std::size_t>(id);
		if (!mAttempted[idx])
		{
			mAttempted[idx] = true;
			const char* rel = kDraftTexRelPaths[idx];
			mImages[idx].reset(app->GetImage(rel));
#ifndef __ANDROID__
			if (!mImages[idx])
			{
				if (const char* base = SDL_GetBasePath())
				{
					const std::string baseDir(base);
					mImages[idx].reset(app->GetImage(baseDir + rel));
					if (!mImages[idx])
						mImages[idx].reset(app->GetImage(baseDir + "../../../" + rel));
				}
			}
#endif
			if (!mImages[idx] && id != DraftTexId::Tab)
			{
				SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
					"RelayDraftUi: missing loose texture %s, silently falling back to pure-code geometry", rel);
			}
		}
		return mImages[idx].get();
	}

	void Release()
	{
		for (auto& img : mImages)
			img.reset();
		mAttempted.fill(false);
		mOwnerApp = nullptr;
	}
};

DraftTexCache& TexCache()
{
	static DraftTexCache sCache;
	return sCache;
}

// Per-slot persistent zero-heap VFX emitters (3 hex cards + 3 Mode A refresh buttons).
struct DraftVfxState
{
	std::array<CardVfxEmitter, 3> mCardEmitters{};
	std::array<CardVfxEmitter, 3> mBtnEmitters{};
	std::array<bool, 3> mPrevBurstActive{};
	std::array<double, 3> mCardLastTimeSec{-1.0, -1.0, -1.0};
	double mLastTimeSec = -1.0;

	void EnsureInit()
	{
		for (std::size_t i = 0; i < 3; ++i)
		{
			if (!mCardEmitters[i].mInitialized)
				mCardEmitters[i].Reset(0x51A7u + static_cast<uint32_t>(i) * 9973u);
			if (!mBtnEmitters[i].mInitialized)
				mBtnEmitters[i].Reset(0xB7E1u + static_cast<uint32_t>(i) * 7919u);
		}
	}

	float StepDelta(double timeSec)
	{
		if (mLastTimeSec < 0.0 || timeSec < mLastTimeSec)
		{
			mLastTimeSec = timeSec;
			return 1.0f / 60.0f;
		}
		const float dt = static_cast<float>(std::clamp(timeSec - mLastTimeSec, 0.0, 0.05));
		mLastTimeSec = timeSec;
		return dt;
	}

	float StepCardDelta(std::size_t idx, double timeSec)
	{
		double& prev = mCardLastTimeSec[idx];
		if (prev < 0.0 || timeSec < prev)
		{
			prev = timeSec;
			return 1.0f / 60.0f;
		}
		const float dt = static_cast<float>(std::clamp(timeSec - prev, 0.0, 0.05));
		prev = timeSec;
		return dt;
	}
};

DraftVfxState& VfxState()
{
	static DraftVfxState sVfx;
	return sVfx;
}

float TriangleWave(double timeSec, double periodSec)
{
	if (periodSec <= 0.0)
		return 0.5f;
	const double phase = std::fmod(std::max(0.0, timeSec), periodSec) / periodSec;
	return static_cast<float>(phase < 0.5 ? (phase * 2.0) : ((1.0 - phase) * 2.0));
}

Sexy::Color LerpColor(const Sexy::Color& a, const Sexy::Color& b, float t, int alphaOverride = -1)
{
	const float k = std::clamp(t, 0.0f, 1.0f);
	const int r = static_cast<int>(std::lround(a.mRed + (b.mRed - a.mRed) * k));
	const int g = static_cast<int>(std::lround(a.mGreen + (b.mGreen - a.mGreen) * k));
	const int bl = static_cast<int>(std::lround(a.mBlue + (b.mBlue - a.mBlue) * k));
	const int al = alphaOverride >= 0
		? std::clamp(alphaOverride, 0, 255)
		: static_cast<int>(std::lround(a.mAlpha + (b.mAlpha - a.mAlpha) * k));
	return Sexy::Color(std::clamp(r, 0, 255), std::clamp(g, 0, 255), std::clamp(bl, 0, 255), al);
}

// Smooth periodic Cyan (#6EE7F5) -> Purple (#C084FC) -> Pink (#F472B6) -> Cyan cycle.
Sexy::Color SamplePrismatic(double timeSec, double phaseOffset = 0.0, int alpha = 255)
{
	constexpr double period = 3.6;
	double u = std::fmod(std::max(0.0, timeSec + phaseOffset), period) / period;
	if (u < 0.0)
		u += 1.0;
	const double seg = u * 3.0;
	if (seg < 1.0)
		return LerpColor(C::PrismaticCyan, C::PrismaticPurple, static_cast<float>(seg), alpha);
	if (seg < 2.0)
		return LerpColor(C::PrismaticPurple, C::PrismaticPink, static_cast<float>(seg - 1.0), alpha);
	return LerpColor(C::PrismaticPink, C::PrismaticCyan, static_cast<float>(seg - 2.0), alpha);
}

Sexy::Color PresetParticleColor(CardVfxPreset preset, uint8_t colorIndex, int alpha)
{
	const int a = std::clamp(alpha, 0, 255);
	if (preset == CardVfxPreset::Prismatic)
	{
		if (colorIndex == 0) return Sexy::Color(C::PrismaticCyan.mRed, C::PrismaticCyan.mGreen, C::PrismaticCyan.mBlue, a);
		if (colorIndex == 1) return Sexy::Color(C::PrismaticPurple.mRed, C::PrismaticPurple.mGreen, C::PrismaticPurple.mBlue, a);
		return Sexy::Color(C::PrismaticPink.mRed, C::PrismaticPink.mGreen, C::PrismaticPink.mBlue, a);
	}
	if (preset == CardVfxPreset::Amplified)
	{
		if (colorIndex % 2 == 0) return Sexy::Color(C::AmplifyCyan.mRed, C::AmplifyCyan.mGreen, C::AmplifyCyan.mBlue, a);
		return Sexy::Color(C::TextTitle.mRed, C::TextTitle.mGreen, C::TextTitle.mBlue, a);
	}
	if (preset == CardVfxPreset::Pact)
	{
		if (colorIndex % 2 == 0) return Sexy::Color(C::PactCrimson.mRed, C::PactCrimson.mGreen, C::PactCrimson.mBlue, a);
		return Sexy::Color(C::PactPurple.mRed, C::PactPurple.mGreen, C::PactPurple.mBlue, a);
	}
	return Sexy::Color(255, 255, 255, a);
}

Sexy::Color TierBorderColor(int tier, double timeSec, double phaseOffset = 0.0)
{
	if (tier >= 3)
		return SamplePrismatic(timeSec, phaseOffset, 255);
	if (tier == 2)
		return C::TierGold;
	return C::TierSilver;
}

std::string TierLabel(LawnApp& app, int tier)
{
	if (tier >= 3)
		return app.GetString("RELAY_DRAFT_HEX_TIER_PRISMATIC", "Prismatic");
	if (tier == 2)
		return app.GetString("RELAY_DRAFT_HEX_TIER_GOLD", "Gold");
	return app.GetString("RELAY_DRAFT_HEX_TIER_SILVER", "Silver");
}

std::string PollutionPillLabel(LawnApp& app, int pollutionTier, bool pactLocked)
{
	const int t = std::clamp(pollutionTier, 1, 3);
	if (pactLocked)
	{
		if (t >= 3)
			return app.GetString("RELAY_DRAFT_HEX_POLLUTION_PACT_PRISMATIC", "Prismatic Pact · Team");
		if (t == 2)
			return app.GetString("RELAY_DRAFT_HEX_POLLUTION_PACT_GOLD", "Gold Pact · Team");
		return app.GetString("RELAY_DRAFT_HEX_POLLUTION_PACT_SILVER", "Silver Pact · Team");
	}
	if (t >= 3)
		return app.GetString("RELAY_DRAFT_HEX_POLLUTION_PRISMATIC", "Prismatic Pollution");
	if (t == 2)
		return app.GetString("RELAY_DRAFT_HEX_POLLUTION_GOLD", "Gold Pollution");
	return app.GetString("RELAY_DRAFT_HEX_POLLUTION_SILVER", "Silver Pollution");
}

Box NormalizedSubBox(const Box& parent, float x0, float y0, float x1, float y1)
{
	const int px0 = parent.x + static_cast<int>(std::lround(parent.w * x0));
	const int py0 = parent.y + static_cast<int>(std::lround(parent.h * y0));
	const int px1 = parent.x + static_cast<int>(std::lround(parent.w * x1));
	const int py1 = parent.y + static_cast<int>(std::lround(parent.h * y1));
	return {px0, py0, std::max(1, px1 - px0), std::max(1, py1 - py0)};
}

// Draws an additive sparkle sprite at logical center (cx, cy) with logical diameter `sizePx` and rotation `rotRad`.
// Silently falls back to a pure-code 4-point additive diamond star when fx_star_sparkle.png is missing.
void DrawSparkleSprite(Sexy::Graphics* g, Sexy::GLImage* sparkleImg,
	float cx, float cy, float sizePx, float rotRad, const Sexy::Color& col)
{
	if (!g || sizePx <= 1.0f || col.mAlpha <= 3)
		return;
	if (sparkleImg && sparkleImg->mWidth > 0 && sparkleImg->mHeight > 0)
	{
		Sexy::Graphics spG(*g);
		spG.SetDrawMode(Sexy::Graphics::DRAWMODE_ADDITIVE);
		spG.SetColorizeImages(true);
		spG.SetLinearBlend(true);
		spG.SetColor(col);
		const float scale = sizePx / static_cast<float>(sparkleImg->mWidth);
		Sexy::SexyTransform2D xf;
		xf.Scale(scale, scale);
		if (std::abs(rotRad) > 0.001f)
			xf.RotateRad(rotRad);
		xf.Translate(cx, cy);
		spG.DrawImageMatrix(sparkleImg, xf, Sexy::Rect(0, 0, sparkleImg->mWidth, sparkleImg->mHeight), 0.0f, 0.0f);
		return;
	}

	// Pure-code fallback: crisp 4-point additive diamond star.
	const int ix = static_cast<int>(std::lround(cx));
	const int iy = static_cast<int>(std::lround(cy));
	const int arm = std::max(2, static_cast<int>(std::lround(sizePx * 0.45f)));
	const int waist = std::max(1, arm / 4);
	Sexy::Graphics fbG(*g);
	fbG.SetDrawMode(Sexy::Graphics::DRAWMODE_ADDITIVE);
	fbG.SetColor(col);
	Sexy::Point vPts[4] = {{ix, iy - arm}, {ix + waist, iy}, {ix, iy + arm}, {ix - waist, iy}};
	Sexy::Point hPts[4] = {{ix - arm, iy}, {ix, iy - waist}, {ix + arm, iy}, {ix, iy + waist}};
	fbG.PolyFill(vPts, 4);
	fbG.PolyFill(hPts, 4);
	fbG.SetColor(Sexy::Color(255, 255, 255, std::min(255, col.mAlpha)));
	fbG.FillRect(ix - 1, iy - 1, 2, 2);
}

void DrawEmitterParticles(Sexy::Graphics* g, Sexy::GLImage* sparkleImg,
	const CardVfxEmitter& emitter, CardVfxPreset preset, float alphaScale = 1.0f)
{
	if (!g || preset == CardVfxPreset::None || alphaScale <= 0.01f)
		return;
	for (const auto& p : emitter.mAmbient)
	{
		if (!p.mActive || p.mLifetime <= 0.0f)
			continue;
		const float u = std::clamp(p.mAge / p.mLifetime, 0.0f, 1.0f);
		const float fade = EvalSparkleAlpha(u);
		const int alpha = static_cast<int>(std::lround(220.0f * fade * alphaScale));
		if (alpha <= 3)
			continue;
		const float drawSize = p.mSize * EvalSparkleScale(u);
		DrawSparkleSprite(g, sparkleImg, p.mX, p.mY, drawSize, p.mRot,
			PresetParticleColor(preset, p.mColorIndex, alpha));
	}
	for (const auto& p : emitter.mBurst)
	{
		if (!p.mActive || p.mLifetime <= 0.0f)
			continue;
		const float u = std::clamp(p.mAge / p.mLifetime, 0.0f, 1.0f);
		const float fade = EvalSparkleAlpha(u);
		const int alpha = static_cast<int>(std::lround(245.0f * fade * alphaScale));
		if (alpha <= 3)
			continue;
		const float drawSize = p.mSize * EvalSparkleScale(u);
		DrawSparkleSprite(g, sparkleImg, p.mX, p.mY, drawSize, p.mRot,
			PresetParticleColor(preset, p.mColorIndex, alpha));
	}
}

// Draws 4 breathing, slowly rotating crystal sparkles anchored to the measured 4 corners of hex_card_prismatic.png.
void DrawPrismaticCornerSparkles(Sexy::Graphics* g, Sexy::GLImage* sparkleImg,
	const Box& card, double timeSec, bool lowFxMode)
{
	if (!g || card.Empty())
		return;
	// Measured crystal gem centroids from hex_card_prismatic.png
	constexpr std::array<std::pair<float, float>, 4> kCrystalAnchors = {{
		{0.1047f, 0.0632f}, // TL
		{0.8832f, 0.0679f}, // TR
		{0.1070f, 0.9165f}, // BL
		{0.8829f, 0.9186f}, // BR
	}};
	constexpr float kTwoPi = 6.2831853f;
	for (int i = 0; i < 4; ++i)
	{
		const float phase = static_cast<float>(timeSec) * (kTwoPi / 2.4f) + static_cast<float>(i) * 1.5707963f;
		const float wave = 0.5f + 0.5f * std::sin(phase);
		const float scale = lowFxMode ? (0.45f + 0.25f * wave) : (0.45f + 0.70f * wave); // 0.45..1.15
		const float sizePx = 28.0f * scale; // ~13..32px logical
		const float alphaF = lowFxMode ? (0.18f + 0.28f * wave) : (0.25f + 0.67f * wave); // 0.25..0.92
		const int alpha = static_cast<int>(std::lround(alphaF * 255.0f));
		const float cx = static_cast<float>(card.x) + static_cast<float>(card.w) * kCrystalAnchors[i].first;
		const float cy = static_cast<float>(card.y) + static_cast<float>(card.h) * kCrystalAnchors[i].second;
		const float rot = static_cast<float>(i) * 0.4f + static_cast<float>(timeSec) * 0.35f;
		const Sexy::Color col = SamplePrismatic(timeSec, static_cast<double>(i) * 0.9, alpha);
		DrawSparkleSprite(g, sparkleImg, cx, cy, sizePx, rot, col);
	}
}

void DrawPrismaticBeveledBorder(Sexy::Graphics* g, const Box& box, int thickness, double timeSec, int alpha = 255)
{
	if (!g || box.w <= 4 || box.h <= 4)
		return;
	const int t = std::clamp(thickness, 1, 2);
	constexpr int r = 2;
	constexpr int segs = 12;
	const int topW = std::max(0, box.w - 2 * r);
	for (int i = 0; i < segs; ++i)
	{
		const int x0 = box.x + r + topW * i / segs;
		const int x1 = box.x + r + topW * (i + 1) / segs;
		const double phase = static_cast<double>(i) * 0.16;
		g->SetColor(SamplePrismatic(timeSec, phase, alpha));
		g->FillRect(x0, box.y, std::max(1, x1 - x0), t);
		g->SetColor(SamplePrismatic(timeSec, phase + 1.4, alpha));
		g->FillRect(x0, box.y + box.h - t, std::max(1, x1 - x0), t);
	}
	const int sideH = std::max(0, box.h - 2 * r);
	for (int i = 0; i < segs; ++i)
	{
		const int y0 = box.y + r + sideH * i / segs;
		const int y1 = box.y + r + sideH * (i + 1) / segs;
		const double phase = static_cast<double>(i) * 0.16;
		g->SetColor(SamplePrismatic(timeSec, phase + 0.5, alpha));
		g->FillRect(box.x, y0, t, std::max(1, y1 - y0));
		g->SetColor(SamplePrismatic(timeSec, phase + 2.0, alpha));
		g->FillRect(box.x + box.w - t, y0, t, std::max(1, y1 - y0));
	}
	g->SetColor(SamplePrismatic(timeSec, 0.0, alpha));
	g->FillRect(box.x + 1, box.y + 1, 1, 1);
	g->FillRect(box.x + box.w - 2, box.y + 1, 1, 1);
	g->SetColor(SamplePrismatic(timeSec, 1.8, alpha));
	g->FillRect(box.x + 1, box.y + box.h - 2, 1, 1);
	g->FillRect(box.x + box.w - 2, box.y + box.h - 2, 1, 1);
}

void DrawCornerTicks(Sexy::Graphics* g, const Box& box, int arm, int thickness, const Sexy::Color& col)
{
	if (!g || box.w <= arm * 2 || box.h <= arm * 2)
		return;
	g->SetColor(col);
	g->FillRect(box.x, box.y, arm, thickness);
	g->FillRect(box.x, box.y + thickness, thickness, arm - thickness);
	g->FillRect(box.Right() - arm, box.y, arm, thickness);
	g->FillRect(box.Right() - thickness, box.y + thickness, thickness, arm - thickness);
	g->FillRect(box.x, box.Bottom() - thickness, arm, thickness);
	g->FillRect(box.x, box.Bottom() - arm, thickness, arm - thickness);
	g->FillRect(box.Right() - arm, box.Bottom() - thickness, arm, thickness);
	g->FillRect(box.Right() - thickness, box.Bottom() - arm, thickness, arm - thickness);
}

// Reuses the 11th-slot foil card PushState + ClipRect + 45-degree AA sweep pattern (SeedPacket.cpp:480).
// Drawn in Layer 2 (STRICTLY UNDER text) with gentle 10%-16% additive alpha so text stays crisp.
void DrawInnerDiagonalSweep(Sexy::Graphics* g, const Box& innerBox, double timeSec,
	double periodSec, double sweepDurationSec, bool prismaticTriColor, const Sexy::Color& fixedCol)
{
	if (!g || innerBox.Empty() || periodSec <= 0.0 || sweepDurationSec <= 0.0)
		return;
	const double phaseSec = std::fmod(std::max(0.0, timeSec), periodSec);
	if (phaseSec >= sweepDurationSec)
		return;

	const float progress = static_cast<float>(phaseSec / sweepDurationSec);
	constexpr int bandHalfW = 16;
	const int distance = innerBox.w + innerBox.h + bandHalfW * 2;
	const int center = -bandHalfW + static_cast<int>(std::lround(distance * progress));
	const float edgeFade = std::min({progress / 0.16f, (1.0f - progress) / 0.16f, 1.0f});

	Sexy::Graphics sweepG(*g);
	sweepG.PushState();
	sweepG.ClipRect(innerBox.x, innerBox.y, innerBox.w, innerBox.h);
	sweepG.SetDrawMode(Sexy::Graphics::DRAWMODE_ADDITIVE);
	for (int offset = -bandHalfW; offset <= bandHalfW; ++offset)
	{
		const float bell = static_cast<float>(bandHalfW + 1 - std::abs(offset)) / static_cast<float>(bandHalfW + 1);
		const int alpha = static_cast<int>(std::lround(fixedCol.mAlpha * bell * edgeFade));
		if (alpha <= 0)
			continue;
		Sexy::Color lineCol = fixedCol;
		if (prismaticTriColor)
		{
			const float u = static_cast<float>(offset + bandHalfW) / static_cast<float>(bandHalfW * 2);
			lineCol = u < 0.5f
				? LerpColor(C::PrismaticCyan, C::PrismaticPurple, u * 2.0f, alpha)
				: LerpColor(C::PrismaticPurple, C::PrismaticPink, (u - 0.5f) * 2.0f, alpha);
		}
		else
		{
			lineCol.mAlpha = std::clamp(alpha, 0, 255);
		}
		const int lineX = innerBox.x + center + offset;
		sweepG.SetColor(lineCol);
		sweepG.DrawLineAA(lineX, innerBox.y, lineX - innerBox.h, innerBox.Bottom());
	}
	sweepG.PopState();
}

// Draws draft_panel_frame.png using a 5-zone top band + 3-zone mid/bottom segmented layout
// so all 4 corner gold caps and the top center gold title plaque retain their exact 1:1 native aspect ratio
// across both Plant (height 452) and Hex (height 534) modals without any stretching.
void DrawHandPaintedPanelFrame(Sexy::Graphics* g, Sexy::GLImage* frameImg, const Box& panel)
{
	if (!g || !frameImg || panel.Empty() || frameImg->mWidth <= 0 || frameImg->mHeight <= 0)
		return;
	const int sw = frameImg->mWidth;  // 1320 (2x)
	const int sh = frameImg->mHeight; // 948 (2x)

	// Uniform scale for the 4 corners and top gold plaque (normalized to 1320px ref -> ~62px top band, ~175px plaque).
	const float refScale = 1320.0f / static_cast<float>(sw);
	const float kCornerScale = std::min(0.32f * refScale, static_cast<float>(panel.w) / static_cast<float>(sw) * 0.64f);

	const int srcCornerW = static_cast<int>(std::lround(sw * 0.145f));
	const int srcPlaqueX0 = static_cast<int>(std::lround(sw * 0.275f));
	const int srcPlaqueX1 = static_cast<int>(std::lround(sw * 0.725f));
	const int srcPlaqueW = srcPlaqueX1 - srcPlaqueX0;
	const int srcTopH = static_cast<int>(std::lround(sh * 0.205f));
	const int srcBotH = static_cast<int>(std::lround(sh * 0.195f));
	const int srcMidH = std::max(1, sh - srcTopH - srcBotH);

	const int dstCornerW = std::min(panel.w / 4, static_cast<int>(std::lround(srcCornerW * kCornerScale)));
	const int dstTopH = std::min(panel.h / 3, static_cast<int>(std::lround(srcTopH * kCornerScale)));
	const int dstBotH = std::min(panel.h / 3, static_cast<int>(std::lround(srcBotH * kCornerScale)));
	const int dstMidH = std::max(0, panel.h - dstTopH - dstBotH);

	const int maxPlaqueW = std::max(0, panel.w - dstCornerW * 2 - 16);
	const int dstPlaqueW = std::min(maxPlaqueW, static_cast<int>(std::lround(srcPlaqueW * kCornerScale)));
	const int dstPlaqueX = panel.x + (panel.w - dstPlaqueW) / 2;
	const int leftRailW = std::max(0, dstPlaqueX - (panel.x + dstCornerW));
	const int rightRailX = dstPlaqueX + dstPlaqueW;
	const int rightRailW = std::max(0, (panel.Right() - dstCornerW) - rightRailX);

	Sexy::Graphics fg(*g);
	fg.SetLinearBlend(true);

	auto blit = [&](int dx, int dy, int dw, int dh, int sx, int sy, int swPart, int shPart)
	{
		if (dw <= 0 || dh <= 0 || swPart <= 0 || shPart <= 0)
			return;
		fg.DrawImage(frameImg, Sexy::Rect(dx, dy, dw, dh), Sexy::Rect(sx, sy, swPart, shPart));
	};

	// Row 0: 5-zone Top Band (Left Gold Cap | Left Rail | Center Gold Plaque | Right Rail | Right Gold Cap)
	blit(panel.x, panel.y, dstCornerW, dstTopH, 0, 0, srcCornerW, srcTopH);
	blit(panel.x + dstCornerW, panel.y, leftRailW, dstTopH,
		srcCornerW, 0, std::max(1, srcPlaqueX0 - srcCornerW), srcTopH);
	blit(dstPlaqueX, panel.y, dstPlaqueW, dstTopH,
		srcPlaqueX0, 0, srcPlaqueW, srcTopH);
	blit(rightRailX, panel.y, rightRailW, dstTopH,
		srcPlaqueX1, 0, std::max(1, (sw - srcCornerW) - srcPlaqueX1), srcTopH);
	blit(panel.Right() - dstCornerW, panel.y, dstCornerW, dstTopH,
		sw - srcCornerW, 0, srcCornerW, srcTopH);

	// Row 1: 3-zone Middle Band (stretches cleanly vertically to fit Plant or Hex modal height)
	const int midY = panel.y + dstTopH;
	const int dstMidW = std::max(0, panel.w - dstCornerW * 2);
	const int srcMidW = std::max(1, sw - srcCornerW * 2);
	if (dstMidH > 0)
	{
		blit(panel.x, midY, dstCornerW, dstMidH, 0, srcTopH, srcCornerW, srcMidH);
		blit(panel.x + dstCornerW, midY, dstMidW, dstMidH, srcCornerW, srcTopH, srcMidW, srcMidH);
		blit(panel.Right() - dstCornerW, midY, dstCornerW, dstMidH, sw - srcCornerW, srcTopH, srcCornerW, srcMidH);
	}

	// Row 2: 3-zone Bottom Band (Bottom Gold Caps fixed aspect + stretched bottom stone rail)
	const int botY = panel.Bottom() - dstBotH;
	const int srcBotY = sh - srcBotH;
	blit(panel.x, botY, dstCornerW, dstBotH, 0, srcBotY, srcCornerW, srcBotH);
	blit(panel.x + dstCornerW, botY, dstMidW, dstBotH, srcCornerW, srcBotY, srcMidW, srcBotH);
	blit(panel.Right() - dstCornerW, botY, dstCornerW, dstBotH, sw - srcCornerW, srcBotY, srcCornerW, srcBotH);
}

// Draws engraved dark antique bronze title text (#231408 + 1px lower #FBE094 70% highlight) on the bright gold plaque.
void DrawEngravedPlaqueTitle(Sexy::Graphics* g, std::string_view title, Sexy::_Font* font, const Box& box)
{
	if (!g || !font || title.empty() || box.Empty())
		return;
	const std::string fitted = TruncateUtf8(title, font, box.w);
	if (fitted.empty())
		return;
	Sexy::Graphics textG(*g);
	textG.ClipRect(box.x, box.y - 2, box.w, box.h + 4);
	const int baseY = BaselineY(box.y, box.h, font);
	const int centerX = box.x + box.w / 2;
	PvzpDrawString(&textG, fitted, centerX, baseY + 1, font, C::PlaqueTitleHighlight, DS_ALIGN_CENTER);
	PvzpDrawString(&textG, fitted, centerX, baseY, font, C::PlaqueTitleDark, DS_ALIGN_CENTER);
}

// Draws a hand-painted button PNG (btn_refresh_normal / amplified / pact) with soft additive hover brighten (~14%),
// 1px pressed sink, and ~50% cool dimmed disabled state (ZERO harsh 1px yellow box!).
// Returns true if the hand-painted texture was drawn; false if caller should use pure-code/native fallback.
bool DrawHandPaintedButtonImage(Sexy::Graphics* g, Sexy::GLImage* img, const Box& destBox,
	bool pressed, bool hovered, bool enabled)
{
	if (!g || !img || destBox.Empty() || img->mWidth <= 0 || img->mHeight <= 0)
		return false;
	const int yOff = (pressed && enabled) ? 1 : 0;
	const Sexy::Rect dst(destBox.x, destBox.y + yOff, destBox.w, destBox.h);
	const Sexy::Rect src(0, 0, img->mWidth, img->mHeight);

	Sexy::Graphics bg(*g);
	bg.SetLinearBlend(true);
	if (!enabled)
	{
		bg.SetColorizeImages(true);
		bg.SetColor(Sexy::Color(126, 132, 146, 215));
	}
	else if (pressed)
	{
		bg.SetColorizeImages(true);
		bg.SetColor(Sexy::Color(225, 228, 236, 255));
	}
	bg.DrawImage(img, dst, src);

	// Soft ~14% additive surface brighten on hover (never draws a 1px rectangular outline box).
	if (enabled && hovered && !pressed)
	{
		Sexy::Graphics hg(*g);
		hg.SetLinearBlend(true);
		hg.SetDrawMode(Sexy::Graphics::DRAWMODE_ADDITIVE);
		hg.SetColorizeImages(true);
		hg.SetColor(Sexy::Color(255, 246, 224, 36));
		hg.DrawImage(img, dst, src);
	}
	return true;
}

// Upright zh-CN-font replacement for BattleHud::DrawCountdownCapsule so Co-op countdowns never touch BrianneTod.
void DrawDraftCountdownCapsule(Sexy::Graphics* g, int centerX, int y, int seconds, float ratio, std::string_view label)
{
	if (!g)
		return;
	const float clamped = std::clamp(ratio, 0.0f, 1.0f);
	const bool urgent = seconds <= 5;
	const std::string text = FormatDraftCountdownText(seconds, label);
	Sexy::_Font* font = SmallBoldFont();
	const int pillW = std::clamp(font->StringWidth(text) + 28, 128, 260);
	constexpr int pillH = 24;
	const Box box{centerX - pillW / 2, y, pillW, pillH};

	DrawClosedBeveledBox(g, box, 2, C::DraftTroughBg, urgent ? C::TextCoral : C::GoldBorder, 1, false);
	const int barW = static_cast<int>(std::lround((box.w - 6) * clamped));
	if (barW > 0)
	{
		g->SetColor(urgent ? Sexy::Color(220, 74, 82, 165) : Sexy::Color(232, 186, 84, 150));
		g->FillRect(box.x + 3, box.Bottom() - 4, barW, 2);
	}
	DrawTextClipped(g, text, font, urgent ? C::TextCoral : C::TextPrimary,
		{box.x + 6, box.y - 1, box.w - 12, box.h - 2}, DS_ALIGN_CENTER, true);
}

struct MeasuredWrapResult
{
	Sexy::_Font* font = nullptr;
	int spacingDelta = 0;
	int lineH = 14;
	int totalH = 0;
	int lineCount = 0;
};

MeasuredWrapResult MeasureAdaptiveWrappedText(std::string_view text, int maxW, int maxH)
{
	MeasuredWrapResult res;
	if (text.empty() || maxW <= 0)
		return res;

	struct Candidate
	{
		Sexy::_Font* font;
		int spacingDelta;
	};
	const Candidate attempts[] = {
		{BodyFont(), 0},
		{BodyFont(), -2},
		{SmallFont(), 0},
		{SmallFont(), -1},
	};

	for (const auto& c : attempts)
	{
		if (!c.font)
			continue;
		const auto lines = WrapTextForFont(text, c.font, maxW);
		const int lineH = std::max(c.font->GetAscent() + 2, c.font->GetLineSpacing() + c.spacingDelta);
		const int neededH = static_cast<int>(lines.size()) * lineH;
		res = {c.font, c.spacingDelta, lineH, neededH, static_cast<int>(lines.size())};
		if (neededH <= maxH)
			return res;
	}
	return res;
}

// Two-tier adaptive anti-overflow text renderer (BodyFont -> BodyFont compact -> SmallFont -> SmallFont compact).
void DrawAdaptiveWrappedText(Sexy::Graphics* g, std::string_view text, const Sexy::Color& color,
	const Box& box, DrawStringJustification align, bool centerVertically)
{
	if (!g || text.empty() || box.Empty())
		return;
	const MeasuredWrapResult m = MeasureAdaptiveWrappedText(text, box.w, box.h);
	if (!m.font)
		return;
	DrawWrappedTextClipped(g, text, m.font, color, box, align, m.spacingDelta, centerVertically, false);
}

// Draws centered icon + text (without box background) for hand-painted plaques & banners.
void DrawIconTextCentered(Sexy::Graphics* g, const Box& box,
	std::string_view text, Sexy::_Font* font, const Sexy::Color& textCol,
	int iconKind, int iconCount, const Sexy::Color& iconCol, bool shadow = true)
{
	if (!g || box.Empty() || text.empty())
		return;
	if (!font)
		font = SmallBoldFont();
	const int iconUnit = iconKind == 0 ? 0 : (iconKind >= 3 ? 11 : 7);
	const int iconsW = iconKind == 0 ? 0 : (iconCount * iconUnit + std::max(0, iconCount - 1) * 2 + 3);
	const int availTextW = std::max(1, box.w - iconsW - 4);
	const std::string fitted = TruncateUtf8(text, font, availTextW);
	const int textW = font->StringWidth(fitted);
	const int totalW = iconsW + textW;
	const int startX = box.x + std::max(2, (box.w - totalW) / 2);
	const int cy = box.y + box.h / 2;

	Sexy::Graphics clipG(*g);
	clipG.ClipRect(box.x, box.y - 1, box.w, box.h + 2);
	if (iconKind != 0)
	{
		for (int i = 0; i < iconCount; ++i)
		{
			const int icx = startX + iconUnit / 2 + i * (iconUnit + 2);
			if (iconKind == 1)
				DrawMiniTriangleUp(&clipG, icx, cy, 3, 3, iconCol);
			else if (iconKind == 2)
				DrawMiniDiamond(&clipG, icx, cy, 3, iconCol);
			else if (iconKind == 3)
				DrawMiniCoinIcon(&clipG, icx, cy, 5);
			else if (iconKind == 4)
				DrawMiniSunIcon(&clipG, icx, cy, 5, iconCol);
		}
	}
	const Box textBox{startX + iconsW, box.y, std::max(1, box.Right() - 2 - (startX + iconsW)), box.h};
	DrawTextClipped(&clipG, fitted, font, textCol, textBox, DS_ALIGN_LEFT, shadow);
}

// Draws a closed beveled pill with optional leading vector icon(s) and centered text.
void DrawIconPill(Sexy::Graphics* g, const Box& box, const Sexy::Color& bg, const Sexy::Color& border,
	std::string_view text, Sexy::_Font* font, const Sexy::Color& textCol,
	int iconKind = 0, int iconCount = 1, const Sexy::Color& iconCol = C::TextPrimary)
{
	if (!g || box.Empty())
		return;
	DrawClosedBeveledBox(g, box, 2, bg, border, 1, false);
	DrawIconTextCentered(g, {box.x + 2, box.y, std::max(1, box.w - 4), box.h},
		text, font, textCol, iconKind, iconCount, iconCol, false);
}

struct HeaderDrawResult
{
	Box centerPillBox;
	bool stageInfoTruncated = false;
};

HeaderDrawResult DrawDraftHeaderBar(Sexy::Graphics* g, LawnApp& app, const Box& bar,
	const DraftHeaderContext& header, bool isPlantPage, bool hideCenterStageInfo = false)
{
	HeaderDrawResult result;
	if (!g || bar.Empty())
		return result;

	DrawClosedBeveledBox(g, bar, 2, C::DraftTroughBg, C::PanelBorder, 1, true);

	Sexy::_Font* font = BodyFont();
	Sexy::_Font* boldFont = SmallBoldFont();
	const int pillH = 22;
	const int pillY = bar.y + (bar.h - pillH) / 2;
	constexpr int pad = 6;
	constexpr int gap = 6;

	// 1. Left progress / yeti pill
	std::string leftText;
	bool yetiHighlight = false;
	if (isPlantPage)
	{
		if (header.mMode == DraftGameMode::Score && header.mPendingHexCount > 0)
		{
			leftText = std::vformat(app.GetString("RELAY_DRAFT_PLANT_QUEUE_HEX", "Plants {}/{} · Hex x{}"),
				std::make_format_args(header.mQueueCurrent, header.mQueueTotal, header.mPendingHexCount));
		}
		else if (header.mMode == DraftGameMode::Score)
		{
			leftText = std::vformat(app.GetString("RELAY_DRAFT_PLANT_QUEUE", "Plants {}/{}"),
				std::make_format_args(header.mQueueCurrent, header.mQueueTotal));
		}
		else
		{
			leftText = std::vformat(app.GetString("RELAY_DRAFT_PLANT_PROGRESS", "Progress {}/{}"),
				std::make_format_args(header.mQueueCurrent, header.mQueueTotal));
		}
	}
	else
	{
		if (header.mIsYetiBonusHex)
		{
			leftText = app.GetString("RELAY_DRAFT_HEX_YETI_BONUS", "Yeti Bonus · Extra +1");
			yetiHighlight = true;
		}
		else
		{
			leftText = std::vformat(app.GetString("RELAY_DRAFT_HEX_PROGRESS", "Hex {}/{}"),
				std::make_format_args(header.mQueueCurrent, header.mQueueTotal));
		}
	}

	const int leftMaxW = hideCenterStageInfo ? kNarrowLeftPillMaxW : 186;
	const int leftW = std::clamp(font->StringWidth(leftText) + 18, 76, leftMaxW);
	const Box leftPill{bar.x + pad, pillY, leftW, pillH};
	if (yetiHighlight)
	{
		DrawClosedBeveledBox(g, leftPill, 2, Sexy::Color(74, 56, 22, 240), C::GoldBtnBorder, 1, false);
		DrawTextClipped(g, leftText, boldFont, C::InheritPillText,
			{leftPill.x + 6, leftPill.y, leftPill.w - 12, leftPill.h}, DS_ALIGN_CENTER, true);
	}
	else
	{
		DrawClosedBeveledBox(g, leftPill, 2, C::StatusPillBg, C::StatusPillBorder, 1, false);
		DrawTextClipped(g, leftText, font, C::StatusText,
			{leftPill.x + 6, leftPill.y, leftPill.w - 12, leftPill.h}, DS_ALIGN_CENTER, false);
	}

	// 2. Right resource pills (right-to-left: Stage Sun [optional], Coin balance)
	int rightEdge = bar.Right() - pad;
	const int rightGap = (hideCenterStageInfo && header.mShowStageSun) ? kNarrowHeaderGap : gap;
	if (header.mShowStageSun)
	{
		const std::string sunText = std::to_string(header.mStageSunBalance);
		const int sunMaxW = hideCenterStageInfo ? kNarrowSunPillMaxW : 110;
		const int sunW = std::clamp(font->StringWidth(sunText) + 28, 62, sunMaxW);
		const Box sunPill{rightEdge - sunW, pillY, sunW, pillH};
		DrawIconPill(g, sunPill, C::StatusPillBg, Sexy::Color(156, 132, 68, 235),
			sunText, font, C::TextSun, 4, 1, C::TextSun);
		rightEdge = sunPill.x - rightGap;
	}

	{
		const std::string coinText = FormatDisplayCoins(header.mCoinBalance);
		const int coinMaxW = (hideCenterStageInfo && header.mShowStageSun) ? kNarrowCoinPillMaxW : kNarrowRaceCoinPillMaxW;
		const int coinW = std::clamp(font->StringWidth(coinText) + 28, 72, coinMaxW);
		const Box coinPill{rightEdge - coinW, pillY, coinW, pillH};
		DrawIconPill(g, coinPill, C::StatusPillBg, C::StatusPillBorder,
			coinText, font, C::TextPrimary, 3, 1, C::TextTitle);
		rightEdge = coinPill.x - rightGap;
	}

	// 3. Center context pill (strictly bounded between leftPill and rightEdge)
	const int availX = leftPill.Right() + gap;
	const int availW = rightEdge - availX;
	if (!hideCenterStageInfo && availW >= 64)
	{
		if (isPlantPage)
		{
			if (!header.mStageInfoText.empty())
			{
				const int fullW = font->StringWidth(header.mStageInfoText) + 18;
				const int centerW = std::min(availW, fullW);
				result.stageInfoTruncated = fullW > availW;
				result.centerPillBox = {availX + (availW - centerW) / 2, pillY, centerW, pillH};
				DrawClosedBeveledBox(g, result.centerPillBox, 2, Sexy::Color(26, 36, 52, 235), C::PanelBorder, 1, false);
				DrawTextClipped(g, header.mStageInfoText, font, C::MutedLightText,
					{result.centerPillBox.x + 8, result.centerPillBox.y, result.centerPillBox.w - 16, result.centerPillBox.h},
					DS_ALIGN_CENTER, false);
			}
		}
		else
		{
			if (!header.mStageInfoText.empty())
			{
				const int centerW = std::min(availW, font->StringWidth(header.mStageInfoText) + 18);
				result.centerPillBox = {availX + (availW - centerW) / 2, pillY, centerW, pillH};
				DrawClosedBeveledBox(g, result.centerPillBox, 2, C::StatusPillBg, C::StatusPillBorder, 1, false);
				DrawTextClipped(g, header.mStageInfoText, font, C::MutedLightText,
					{result.centerPillBox.x + 6, result.centerPillBox.y, result.centerPillBox.w - 12, result.centerPillBox.h},
					DS_ALIGN_CENTER, false);
			}
		}
	}

	return result;
}

// Draws the refresh button's upright zh-CN-font text + optional dual-resource vector sun icon,
// highlighting deficient coin and/or sun cost individually in coral red (#FF6B6B).
void DrawRefreshButtonContent(Sexy::Graphics* g, LawnApp& app, const Box& textZone,
	const DraftRefreshSlotState& refresh, bool pressed)
{
	if (!g || textZone.Empty())
		return;
	Sexy::_Font* labelFont = BodyFont();
	Sexy::_Font* numFont = HeadingFont();
	const int yOff = (pressed && refresh.mEnabled) ? 1 : 0;
	const Box contentBox{textZone.x + 8, textZone.y + yOff, std::max(1, textZone.w - 16), textZone.h};

	if (!refresh.mExhausted && refresh.mFreeRerollCharges > 0)
	{
		const int maxCharges = std::max(refresh.mFreeRerollCharges, std::max(1, refresh.mFreeRerollMax));
		const std::string freeLabel = std::vformat(
			app.GetString("RELAY_DRAFT_REFRESH_FREE", "Free Refresh ({}/{})"),
			std::make_format_args(refresh.mFreeRerollCharges, maxCharges));
		const Sexy::Color freeCol = refresh.mEnabled ? Sexy::Color(156, 246, 176) : C::DisabledText;
		DrawTextClipped(g, freeLabel, numFont, freeCol, contentBox, DS_ALIGN_CENTER, refresh.mEnabled);
		return;
	}

	const std::string verb = app.GetString("RELAY_DRAFT_REFRESH", "Refresh");
	const std::string coinStr = refresh.mExhausted ? "-" : FormatDisplayCoins(refresh.mCoinCost);
	const bool showDual = refresh.mUseDualSunCost && !refresh.mExhausted;
	const std::string sepStr = "·";
	const std::string sunStr = showDual ? std::to_string(refresh.mSunCost) : "";

	const Sexy::Color verbCol = refresh.mEnabled ? C::TextPrimary : C::DisabledText;
	const Sexy::Color coinCol = refresh.mCoinInsufficient ? C::TextCoral
		: refresh.mEnabled ? C::TextTitle : C::DisabledText;
	const Sexy::Color sepCol = refresh.mEnabled ? C::TextSecondary : C::DisabledText;
	const Sexy::Color sunCol = refresh.mSunInsufficient ? C::TextCoral
		: refresh.mEnabled ? C::TextSun : C::DisabledText;

	const int verbW = labelFont->StringWidth(verb);
	const int coinW = numFont->StringWidth(coinStr);
	const int gap1 = 5;
	int totalW = verbW + gap1 + coinW;
	int sepW = 0;
	int sunIconW = 0;
	int sunW = 0;
	if (showDual)
	{
		sepW = labelFont->StringWidth(sepStr);
		sunIconW = 11;
		sunW = numFont->StringWidth(sunStr);
		totalW += 5 + sepW + 5 + sunIconW + 3 + sunW;
	}

	Sexy::Graphics cg(*g);
	cg.ClipRect(contentBox.x, contentBox.y - 2, contentBox.w, contentBox.h + 4);
	int x = contentBox.x + std::max(0, (contentBox.w - totalW) / 2);
	const int cy = contentBox.y + contentBox.h / 2;

	DrawTextClipped(&cg, verb, labelFont, verbCol, {x, contentBox.y, verbW + 2, contentBox.h}, DS_ALIGN_LEFT, refresh.mEnabled);
	x += verbW + gap1;
	DrawTextClipped(&cg, coinStr, numFont, coinCol, {x, contentBox.y, coinW + 2, contentBox.h}, DS_ALIGN_LEFT, true);
	x += coinW;

	if (showDual)
	{
		x += 5;
		DrawTextClipped(&cg, sepStr, labelFont, sepCol, {x, contentBox.y, sepW + 2, contentBox.h}, DS_ALIGN_LEFT, false);
		x += sepW + 5;
		DrawMiniSunIcon(&cg, x + sunIconW / 2, cy, 4, sunCol);
		x += sunIconW + 3;
		DrawTextClipped(&cg, sunStr, numFont, sunCol, {x, contentBox.y, sunW + 2, contentBox.h}, DS_ALIGN_LEFT, true);
	}
}

void DrawModeARefreshButton(Sexy::Graphics* g, LawnApp& app, const HexSlotBoxes& boxes,
	const HexSlotUiState& slot, int slotIndex, bool hovered, bool pressed, bool lowFxMode,
	double timeSec, float dt)
{
	const Box& btn = boxes.refreshBtn;
	const bool enabled = slot.mRefresh.mEnabled;
	Sexy::GLImage* sparkleImg = TexCache().Get(&app, DraftTexId::FxStarSparkle);
	const std::size_t idx = static_cast<std::size_t>(std::clamp(slotIndex, 0, 2));

	const bool second = slot.mNextRerollGuarantee && slot.mFrameState >= HexSlotFrameState::AmplifiedLocked;
	if (slot.mNextRerollGuarantee == 1 || slot.mFrameState == HexSlotFrameState::AmplifiedLocked)
	{
		Sexy::GLImage* ampImg = TexCache().Get(&app, DraftTexId::BtnAmplified);
		const std::string lockLabel = second ? app.GetString("RELAY_DRAFT_HEX_AMPLIFY_PRISM", "▲ Prismatic next")
			: slot.mNextRerollGuarantee ? app.GetString("RELAY_DRAFT_HEX_AMPLIFY_NEXT", "Amp next")
			: app.GetString("RELAY_DRAFT_HEX_AMPLIFY_LOCK", "Amp Lock");
		if (ampImg)
		{
			// Extended rect lifts top 10px into the 18px gap so the main button body aligns with adjacent normal buttons.
			const Box extBox{btn.x, btn.y - 10, btn.w, btn.h + 10};
			DrawHandPaintedButtonImage(g, ampImg, extBox, pressed, hovered, enabled);
			const int yOff = (pressed && enabled) ? 1 : 0;
			const Box plaqueBox = NormalizedSubBox({extBox.x, extBox.y + yOff, extBox.w, extBox.h},
				0.16f, 0.14f, 0.84f, 0.32f);
			const Box bodyBox = NormalizedSubBox({extBox.x, extBox.y + yOff, extBox.w, extBox.h},
				0.06f, 0.36f, 0.94f, 0.90f);
			DrawIconTextCentered(g, plaqueBox, lockLabel, MicroBoldFont(), C::AmplifyText, 1, 1, C::AmplifyCyan, true);
			DrawRefreshButtonContent(g, app, bodyBox, slot.mRefresh, false);
		}
		else
		{
			// Silent fallback to pure-code Mode A button frame
			const Box glowBox{btn.x - 2, btn.y - 2, btn.w + 4, btn.h + 4};
			if (enabled)
			{
				const float wave = TriangleWave(timeSec, 1.8);
				const int cyanAlpha = static_cast<int>(std::lround((0.35f + 0.35f * wave) * 255.0f));
				Sexy::Graphics addG(*g);
				addG.SetDrawMode(Sexy::Graphics::DRAWMODE_ADDITIVE);
				BattleHud::DrawBeveledOutline(&addG, glowBox.x, glowBox.y, glowBox.w, glowBox.h, 2,
					Sexy::Color(C::AmplifyCyan.mRed, C::AmplifyCyan.mGreen, C::AmplifyCyan.mBlue, cyanAlpha));
			}
			else
			{
				BattleHud::DrawBeveledOutline(g, glowBox.x, glowBox.y, glowBox.w, glowBox.h, 2,
					Sexy::Color(C::AmplifyCyan.mRed, C::AmplifyCyan.mGreen, C::AmplifyCyan.mBlue, 76));
			}
			DrawNativeStoneButtonFrame(g, btn, pressed, hovered, enabled);
			DrawRefreshButtonContent(g, app, btn, slot.mRefresh, pressed);
			DrawCornerTicks(g, btn, 8, 2, enabled ? LerpColor(C::AmplifyCyan, C::TextTitle, 0.35f, 235)
				: Sexy::Color(C::AmplifyCyan.mRed, C::AmplifyCyan.mGreen, C::AmplifyCyan.mBlue, 90));
			DrawIconPill(g, boxes.lockPill, C::AmplifyPillBg, C::AmplifyCyan,
				lockLabel, SmallBoldFont(), C::AmplifyText, 1, 1, C::AmplifyCyan);
		}

		// Mode A ambient cyan-gold stardust (5 particles along button perimeter; stopped when disabled or lowFxMode).
		VfxState().mBtnEmitters[idx].Update(dt, btn, enabled ? (second ? 10 : 5) : 0, lowFxMode);
		if (enabled && !lowFxMode)
			DrawEmitterParticles(g, sparkleImg, VfxState().mBtnEmitters[idx], CardVfxPreset::Amplified, 0.85f);
		return;
	}

	if (slot.mNextRerollGuarantee == 2 || slot.mFrameState == HexSlotFrameState::PactLocked)
	{
		Sexy::GLImage* pactImg = TexCache().Get(&app, DraftTexId::BtnPact);
		const std::string lockLabel = second ? app.GetString("RELAY_DRAFT_HEX_PACT_PRISM", "◆ Prismatic next")
			: slot.mNextRerollGuarantee ? app.GetString("RELAY_DRAFT_HEX_PACT_NEXT", "Pact next")
			: app.GetString("RELAY_DRAFT_HEX_PACT_LOCK", "Pact Lock");
		if (enabled)
		{
			// Soft 1.4s heartbeat additive outer rim pulse
			const float pulse = TriangleWave(timeSec, second ? 0.8 : 1.4);
			const Sexy::Color rimCol = LerpColor(C::PactCrimson, C::PactPurple, pulse,
				static_cast<int>(std::lround((0.22f + 0.28f * pulse) * 255.0f)));
			Sexy::Graphics addG(*g);
			addG.SetDrawMode(Sexy::Graphics::DRAWMODE_ADDITIVE);
			BattleHud::DrawBeveledOutline(&addG, btn.x - 2, btn.y - 2, btn.w + 4, btn.h + 4, 2, rimCol);
		}

		if (pactImg)
		{
			const Box extBox{btn.x, btn.y - 10, btn.w, btn.h + 10};
			DrawHandPaintedButtonImage(g, pactImg, extBox, pressed, hovered, enabled);
			const int yOff = (pressed && enabled) ? 1 : 0;
			const Box plaqueBox = NormalizedSubBox({extBox.x, extBox.y + yOff, extBox.w, extBox.h},
				0.16f, 0.08f, 0.84f, 0.28f);
			const Box bodyBox = NormalizedSubBox({extBox.x, extBox.y + yOff, extBox.w, extBox.h},
				0.06f, 0.34f, 0.94f, 0.88f);
			DrawIconTextCentered(g, plaqueBox, lockLabel, MicroBoldFont(), C::PactText, 2, 1, C::PactCrimson, true);
			DrawRefreshButtonContent(g, app, bodyBox, slot.mRefresh, false);
		}
		else
		{
			if (!enabled)
			{
				BattleHud::DrawBeveledOutline(g, btn.x - 2, btn.y - 2, btn.w + 4, btn.h + 4, 2,
					Sexy::Color(C::PactCrimson.mRed, C::PactCrimson.mGreen, C::PactCrimson.mBlue, 76));
			}
			DrawNativeStoneButtonFrame(g, btn, pressed, hovered, enabled);
			DrawRefreshButtonContent(g, app, btn, slot.mRefresh, pressed);
			const Sexy::Color runeCol = enabled ? C::PactCrimson
				: Sexy::Color(C::PactCrimson.mRed, C::PactCrimson.mGreen, C::PactCrimson.mBlue, 100);
			DrawMiniDiamond(g, btn.x - 1, btn.y + btn.h / 2, 3, runeCol);
			DrawMiniDiamond(g, btn.Right(), btn.y + btn.h / 2, 3, runeCol);
			DrawIconPill(g, boxes.lockPill, C::PactPillBg, C::PactCrimson,
				lockLabel, SmallBoldFont(), C::PactText, 2, 1, C::PactCrimson);
		}

		// Mode A crimson-purple stardust (5 particles along button perimeter; stopped when disabled or lowFxMode).
		VfxState().mBtnEmitters[idx].Update(dt, btn, enabled ? (second ? 10 : 5) : 0, lowFxMode);
		if (enabled && !lowFxMode)
			DrawEmitterParticles(g, sparkleImg, VfxState().mBtnEmitters[idx], CardVfxPreset::Pact, 0.88f);
		return;
	}

	// CleanNormal or PollutedNormal: hand-painted normal slate button (or native stone fallback)
	VfxState().mBtnEmitters[idx].Update(dt, btn, 0, true);
	Sexy::GLImage* normalImg = TexCache().Get(&app, DraftTexId::BtnNormal);
	if (!DrawHandPaintedButtonImage(g, normalImg, btn, pressed, hovered, enabled))
		DrawNativeStoneButtonFrame(g, btn, pressed, hovered, enabled);
	DrawRefreshButtonContent(g, app, btn, slot.mRefresh, pressed);

	// PollutedNormal adds a static 6px dark purple-red dot inset 5px from top-right corner
	if (slot.mFrameState == HexSlotFrameState::PollutedNormal)
	{
		DrawFilledDot6(g, btn.Right() - 5 - 6, btn.y + 5 + ((pressed && enabled) ? 1 : 0), C::PollutionDot);
	}
}

void DrawFloatingTooltip(Sexy::Graphics* g, const Box& anchor, std::string_view text, int logicalWidth)
{
	if (!g || text.empty() || anchor.Empty())
		return;
	Sexy::_Font* font = BodyFont();
	const int textW = font->StringWidth(text);
	const int w = std::clamp(textW + 20, 80, std::min(560, logicalWidth - 24));
	const int h = 26;
	const int x = std::clamp(anchor.x + (anchor.w - w) / 2, 12, std::max(12, logicalWidth - w - 12));
	const int y = anchor.Bottom() + 4;
	const Box tipBox{x, y, w, h};
	BattleHud::DrawBeveledRect(g, tipBox.x + 2, tipBox.y + 2, tipBox.w, tipBox.h, 2, Sexy::Color(0, 0, 0, 120));
	DrawClosedBeveledBox(g, tipBox, 2, Sexy::Color(16, 22, 34, 248), C::GoldBorder, 1, false);
	DrawTextClipped(g, text, font, C::TextPrimary, {tipBox.x + 8, tipBox.y, tipBox.w - 16, tipBox.h}, DS_ALIGN_CENTER, false);
}

// 100% upright zh-CN-font.ttf direct face (never routes ASCII/digits through italic/bitmap fonts).
Sexy::_Font* StatPanelFont(int size)
{
	const int slot = size >= 19 ? 3 : size >= 15 ? 1 : size == 14 ? 6 : size == 13 ? 0 : size == 11 ? 4 : 7;
	RelaySlateUi::HudFont(size);
	const auto& font = RelaySlateUi::Detail::SharedFontCache().mFonts[slot];
	if (font && font->mCjkFont)
		return font->mCjkFont.get();
	return RelaySlateUi::HudFont(size);
}

// Draws draft_stat_panel_ally.png or draft_stat_panel_zombie.png via integer-boundary vertical 3-Slice,
// preserving top gold caps + nameplate + gem divider (topSliceY=0.225) and bottom gold caps (bottomSliceY=0.905)
// at 1:1 native aspect while smoothly stretching the uniform dark inner recess.
// Silently falls back to beveled pure-code slate geometry if texture is missing.
void DrawStatPanel3Slice(
	Sexy::Graphics* g,
	Sexy::GLImage* img,
	const Box& box,
	bool isZombie,
	Box& outTitleBox,
	Box& outContentBox)
{
	if (!g || box.Empty())
		return;
	if (img && img->mWidth > 0 && img->mHeight > 0)
	{
		const int sw = img->mWidth;  // 360 (2x)
		const int sh = img->mHeight; // 548 (2x)
		const int srcTopH = static_cast<int>(std::lround(sh * 0.225f));
		const int srcBotH = static_cast<int>(std::lround(sh * 0.095f));
		const int srcMidH = std::max(1, sh - srcTopH - srcBotH);

		const float scale = static_cast<float>(box.w) / static_cast<float>(sw);
		const int dstTopH = std::min(box.h / 2, static_cast<int>(std::lround(srcTopH * scale)));
		const int dstBotH = std::min(box.h / 4, static_cast<int>(std::lround(srcBotH * scale)));
		const int y0 = box.y;
		const int y1 = y0 + dstTopH;
		const int y2 = std::max(y1, box.Bottom() - dstBotH);
		const int y3 = box.Bottom();

		Sexy::Graphics fg(*g);
		fg.SetLinearBlend(true);
		fg.DrawImage(img, Sexy::Rect(box.x, y0, box.w, y1 - y0), Sexy::Rect(0, 0, sw, srcTopH));
		if (y2 > y1)
			fg.DrawImage(img, Sexy::Rect(box.x, y1, box.w, y2 - y1), Sexy::Rect(0, srcTopH, sw, srcMidH));
		if (y3 > y2)
			fg.DrawImage(img, Sexy::Rect(box.x, y2, box.w, y3 - y2), Sexy::Rect(0, sh - srcBotH, sw, srcBotH));

		const int titlePadX = static_cast<int>(std::lround(box.w * 0.13f));
		outTitleBox = {
			box.x + titlePadX,
			y0 + static_cast<int>(std::lround(dstTopH * 0.40f)),
			std::max(1, box.w - titlePadX * 2),
			std::max(16, static_cast<int>(std::lround(dstTopH * 0.30f)))
		};
		const int contentPadX = static_cast<int>(std::lround(box.w * 0.115f));
		outContentBox = {
			box.x + contentPadX,
			y1 + 2,
			std::max(1, box.w - contentPadX * 2),
			std::max(40, y2 - y1 - 4)
		};
		return;
	}

	// Silent pure-code beveled stone fallback
	const Sexy::Color bg = isZombie ? Sexy::Color(46, 22, 32, 244) : Sexy::Color(26, 33, 45, 244);
	const Sexy::Color border = isZombie ? Sexy::Color(168, 78, 102, 235) : Sexy::Color(206, 172, 92, 235);
	const Sexy::Color divider = isZombie ? Sexy::Color(196, 76, 104, 185) : Sexy::Color(82, 186, 152, 185);
	DrawClosedBeveledBox(g, box, 4, bg, border, 2, true);
	DrawCornerTicks(g, {box.x + 2, box.y + 2, box.w - 4, box.h - 4}, 7, 2, border);

	const Box plaque{box.x + 16, box.y + 12, std::max(1, box.w - 32), 24};
	DrawClosedBeveledBox(g, plaque, 2,
		isZombie ? Sexy::Color(62, 28, 42, 235) : Sexy::Color(36, 44, 58, 235),
		Sexy::Color(border.mRed, border.mGreen, border.mBlue, 180), 1, false);
	g->SetColor(divider);
	g->FillRect(box.x + 14, plaque.Bottom() + 6, std::max(1, box.w - 28), 1);
	DrawMiniDiamond(g, box.x + box.w / 2, plaque.Bottom() + 6, 3, border);

	outTitleBox = plaque;
	outContentBox = {box.x + 12, plaque.Bottom() + 14, std::max(1, box.w - 24), std::max(40, box.Bottom() - plaque.Bottom() - 26)};
}

struct DraftStatPreview
{
	bool active = false;
	// Ally 6-stat deltas
	int healthDelta = 0;
	int damageDelta = 0;
	int attackSpeedDelta = 0;
	int critDelta = 0;
	double cooldownFactor = 1.0; // < 1.0 when Haste hovered
	int elementDelta = 0;
	bool allyChanged = false;

	// Zombie pollution / pact preview
	bool zombieChanged = false;
	bool isPact = false;
	int zombieStatIdx = -1; // 0..4
	int zombieStatDelta = 0;
	int openingSunDelta = 0;
	int supplyShortageDelta = 0;
	int globalDrDeltaBp = 0;
	int explosiveResistDeltaBp = 0;
	bool hasMechPreview = false;
	bool mechAlreadyOwned = false;
	std::string mechName;
};

DraftStatPreview BuildDraftStatPreview(LawnApp& app, const HexDraftStatsState& stats, const HexSlotUiState& slot)
{
	DraftStatPreview p;
	p.active = true;
	const auto quality = static_cast<RelayPerkQuality>(std::clamp(slot.mTier, 1, 3));

	// 1. Ally global stat preview (never fabricate for Transmutation or single-plant/family perks)
	if (!slot.mIsTransmutation && !slot.mPerkId.empty())
	{
		for (const auto& perk : GetRelayPerkDefinitions())
		{
			if (perk.id != slot.mPerkId)
				continue;
			if (!perk.plants.empty() || perk.family != PlantFamily::None)
				break;
			switch (perk.effect)
			{
			case RelayPerkEffect::Stats:
				p.healthDelta += perk.Percent(quality);
				p.damageDelta += perk.Percent(quality);
				break;
			case RelayPerkEffect::PlantHealth:
				p.healthDelta += perk.Percent(quality);
				break;
			case RelayPerkEffect::Damage:
				p.damageDelta += perk.Percent(quality);
				break;
			case RelayPerkEffect::PlantRate:
				p.attackSpeedDelta += perk.Percent(quality);
				break;
			case RelayPerkEffect::Haste:
				p.attackSpeedDelta += perk.Percent(quality);
				p.cooldownFactor *= (100.0 - RelayPerkSecondaryPercent(perk, quality)) / 100.0;
				break;
			case RelayPerkEffect::Intensity:
				p.critDelta += perk.Percent(quality);
				p.elementDelta += RelayPerkSecondaryPercent(perk, quality);
				break;
			case RelayPerkEffect::CriticalRhythm:
				if (!stats.mHasCriticalRhythm)
					p.critDelta += RelayPerkNumber("critical-rhythm", "critRatePercent", 15, 0, 100);
				break;
			default:
				break;
			}
			break;
		}
	}
	p.allyChanged = (p.healthDelta != 0 || p.damageDelta != 0 || p.attackSpeedDelta != 0 ||
		p.critDelta != 0 || p.cooldownFactor < 0.9999 || p.elementDelta != 0);

	// 2. Zombie pollution / pact preview (works for normal polluted, PactLocked, and polluted Transmutation)
	if (slot.mHasPollution && !slot.mPollutionId.empty())
	{
		p.isPact = (slot.mFrameState == HexSlotFrameState::PactLocked);
		const int polTier = slot.mPollutionTier > 0 ? slot.mPollutionTier : slot.mTier;
		bool matchedAffix = false;
		for (std::size_t i = 0; i < PersonalCorruptionAffixDefinitions.size(); ++i)
		{
			const auto& def = PersonalCorruptionAffixDefinitions[i];
			if (def.id == slot.mPollutionId)
			{
				if (i < 5)
				{
					const int val = def.Value(polTier);
					p.zombieStatIdx = static_cast<int>(i);
					p.zombieStatDelta = val;
					p.zombieChanged = val > 0;
				}
				else if (i == 5)
				{
					const int val = def.Value(polTier);
					p.openingSunDelta = val;
					p.zombieChanged = val > 0;
				}
				else if (i == 6)
				{
					const int val = def.Value(polTier);
					p.supplyShortageDelta = val;
					p.zombieChanged = val > 0;
				}
				else if (i == 7)
				{
					const int bp = def.ValueBp(polTier);
					p.globalDrDeltaBp = bp;
					p.zombieChanged = bp > 0;
				}
				else if (i == 8)
				{
					const int bp = def.ValueBp(polTier);
					p.explosiveResistDeltaBp = bp;
					p.zombieChanged = bp > 0;
				}
				matchedAffix = true;
				break;
			}
		}
		if (!matchedAffix)
		{
			const int enemyIdx = FindEnemyHex(slot.mPollutionId);
			if (enemyIdx >= 5 && enemyIdx < static_cast<int>(EnemyHexDefinitions.size()))
			{
				const auto& def = EnemyHexDefinitions[static_cast<std::size_t>(enemyIdx)];
				p.hasMechPreview = true;
				p.mechName = app.GetString(def.nameKey, def.name);
				p.mechAlreadyOwned = std::ranges::any_of(stats.mActiveMechs, [&](const auto& m) {
					return m.mId == def.id;
				});
				p.zombieChanged = true;
			}
		}
	}
	return p;
}

int EffectiveCooldownReducePct(double remainingRatio)
{
	const double clamped = std::max(AttributeResolution::MIN_CD_RATIO, remainingRatio);
	return std::clamp(static_cast<int>(std::lround((1.0 - clamped) * 100.0)), 0, 99);
}

struct CapsuleBarStyle
{
	Sexy::Color troughBg;
	Sexy::Color innerShadow;
	Sexy::Color frameBorder;
	Sexy::Color capGlowBorder;
	Sexy::Color fillTop;
	Sexy::Color fillBottom;
	Sexy::Color topHighlight;
	Sexy::Color previewFill;
	Sexy::Color cutoffTick;
};

// Pure-code recessed capsule progress bar using standard batched quads (GL 2.1 & GLES 2.0 safe).
void DrawCapsuleStatBar(
	Sexy::Graphics* g,
	const Box& barBox,
	float curRatio,
	float nextRatio,
	bool hasPreview,
	bool atHardCap,
	bool softOverflowGoldRim,
	bool hitsHardCapOnPreview,
	const CapsuleBarStyle& style,
	const std::string& label,
	const std::string& value,
	Sexy::_Font* labelFont,
	Sexy::_Font* valFont,
	const Sexy::Color& labelCol,
	const Sexy::Color& valCol,
	float pulse)
{
	if (!g || barBox.Empty())
		return;
	const float clampedCur = std::clamp(curRatio, 0.0f, 1.0f);
	const float clampedNext = std::clamp(nextRatio, clampedCur, 1.0f);

	// 1. Dark recessed trough
	BattleHud::DrawBeveledRect(g, barBox.x, barBox.y, barBox.w, barBox.h, 2, style.troughBg);

	// Inner fill region (1px inset for frame)
	const int ix = barBox.x + 1;
	const int iy = barBox.y + 1;
	const int iw = std::max(1, barBox.w - 2);
	const int ih = std::max(1, barBox.h - 2);

	// Subtle 1px inner top/left shadow inside empty trough
	g->SetColor(style.innerShadow);
	g->FillRect(ix, iy, iw, 1);
	g->FillRect(ix, iy, 1, ih);

	// 2. Current progress fill (dual-band gradient + 1px soft top highlight)
	const int curW = clampedCur > 0.0001f ? std::clamp(static_cast<int>(std::lround(clampedCur * iw)), 2, iw) : 0;
	if (curW > 0)
	{
		const int topH = std::max(1, ih / 2);
		const int botH = std::max(0, ih - topH);
		g->SetColor(style.fillTop);
		g->FillRect(ix, iy, curW, topH);
		if (botH > 0)
		{
			g->SetColor(style.fillBottom);
			g->FillRect(ix, iy + topH, curW, botH);
		}
		g->SetColor(style.topHighlight);
		g->FillRect(ix, iy, curW, 1);
	}

	// 3. Draft hover preview increment segment
	if (hasPreview && clampedNext > clampedCur + 0.0001f)
	{
		const int nextW = std::clamp(static_cast<int>(std::lround(clampedNext * iw)), curW, iw);
		const int segW = std::max(3, nextW - curW);
		const int segX = std::min(ix + iw - segW, ix + curW);
		const int alpha = static_cast<int>(std::lround((0.68f + 0.28f * pulse) * style.previewFill.mAlpha));
		g->SetColor(Sexy::Color(style.previewFill.mRed, style.previewFill.mGreen, style.previewFill.mBlue, std::clamp(alpha, 80, 255)));
		g->FillRect(segX, iy, std::min(segW, ix + iw - segX), ih);
		g->SetColor(Sexy::Color(255, 255, 255, 110));
		g->FillRect(segX, iy, std::min(segW, ix + iw - segX), 1);
	}

	// 4. Outer frame border (glowing gold/crimson at hard cap or soft >100% overflow)
	const Sexy::Color borderCol = (atHardCap || hitsHardCapOnPreview) ? style.capGlowBorder
		: softOverflowGoldRim ? Sexy::Color(245, 215, 110, 185)
		: style.frameBorder;
	BattleHud::DrawBeveledOutline(g, barBox.x, barBox.y, barBox.w, barBox.h, 2, borderCol);

	// 5. Crisp hard-cap cutoff tick mark on right edge when preview collides with cap
	if (hasPreview && hitsHardCapOnPreview)
	{
		g->SetColor(style.cutoffTick);
		g->FillRect(barBox.Right() - 3, barBox.y - 1, 2, barBox.h + 2);
	}

	// 6. High-contrast overlaid text directly on top of the bar (left label, right value)
	const int labelW = labelFont->StringWidth(label);
	const Box labelBox{barBox.x + 5, barBox.y, std::min(labelW + 4, std::max(1, barBox.w - 36)), barBox.h};
	const int valX = labelBox.Right() + 2;
	const Box valBox{valX, barBox.y, std::max(1, barBox.Right() - 5 - valX), barBox.h};
	DrawTextClipped(g, label, labelFont, labelCol, labelBox, DS_ALIGN_LEFT, true);
	DrawTextClipped(g, value, valFont, valCol, valBox, DS_ALIGN_RIGHT, true);
}

void DrawAllyStatWing(
	Sexy::Graphics* g,
	LawnApp& app,
	const Box& wingBox,
	const HexDraftStatsState& stats,
	const DraftStatPreview& preview,
	double timeSec)
{
	if (!g || wingBox.Empty())
		return;
	Sexy::GLImage* bgImg = TexCache().Get(&app, DraftTexId::StatPanelAlly);
	Box titleBox, contentBox;
	DrawStatPanel3Slice(g, bgImg, wingBox, false, titleBox, contentBox);

	// Title in top nameplate recess (#F5D76E warm gold, upright zh-CN-font)
	Sexy::_Font* titleFont = StatPanelFont(14);
	const std::string title = app.GetString("RELAY_DRAFT_STAT_ALLY_TITLE", "Ally Stats");
	DrawTextClipped(g, title, titleFont, Sexy::Color(245, 215, 110), titleBox, DS_ALIGN_CENTER, true);

	if (stats.mStatsPartialUnavailable)
	{
		const std::string unavail = app.GetString("RELAY_HEX_OVERVIEW_SPECTATE_UNAVAIL", "Teammate stats unavailable.");
		DrawTextClipped(g, unavail, StatPanelFont(11), Sexy::Color(156, 170, 190), contentBox, DS_ALIGN_CENTER, false);
		return;
	}

	// 6 fixed global regular stats + 1 independent Sunflower Trophy final-damage row
	const int curCdPct = EffectiveCooldownReducePct(stats.mCooldownRemainingRatio);
	const int nextCdPct = EffectiveCooldownReducePct(stats.mCooldownRemainingRatio * preview.cooldownFactor);
	const int curCrit = std::clamp(stats.mCritChancePct, 0, 100);
	const int nextCrit = std::clamp(stats.mCritChancePct + preview.critDelta, 0, 100);

	struct RowInfo
	{
		std::string label;
		int cur;
		int next;
		int rawNext;
		int cap;
		bool hardCap;
		bool isCooldown;
		bool hasDelta;
	};
	const std::array<RowInfo, 6> rows = {{
		{app.GetString("RELAY_DRAFT_STAT_HEALTH", "Health"), stats.mHealthBonusPct, stats.mHealthBonusPct + preview.healthDelta, stats.mHealthBonusPct + preview.healthDelta, 100, false, false, preview.healthDelta != 0},
		{app.GetString("RELAY_DRAFT_STAT_DAMAGE", "Damage"), stats.mDamageBonusPct, stats.mDamageBonusPct + preview.damageDelta, stats.mDamageBonusPct + preview.damageDelta, 100, false, false, preview.damageDelta != 0},
		{app.GetString("RELAY_DRAFT_STAT_ATTACK_SPEED", "Atk Spd"), stats.mAttackSpeedPct, stats.mAttackSpeedPct + preview.attackSpeedDelta, stats.mAttackSpeedPct + preview.attackSpeedDelta, 100, false, false, preview.attackSpeedDelta != 0},
		{app.GetString("RELAY_DRAFT_STAT_CRIT_CHANCE", "Crit"), curCrit, nextCrit, stats.mCritChancePct + preview.critDelta, 100, true, false, preview.critDelta != 0},
		{app.GetString("RELAY_DRAFT_STAT_COOLDOWN", "CD Red"), curCdPct, nextCdPct, nextCdPct, 75, true, true, preview.cooldownFactor < 0.9999},
		{app.GetString("RELAY_DRAFT_STAT_ELEMENT", "Element"), stats.mElementStrengthPct, stats.mElementStrengthPct + preview.elementDelta, stats.mElementStrengthPct + preview.elementDelta, 100, false, false, preview.elementDelta != 0},
	}};

	const int rowCount = static_cast<int>(rows.size());
	const int totalRows = rowCount + 1;
	constexpr int kDividerGap = 7;
	const int rowPitch = std::max(22, (contentBox.h - kDividerGap) / totalRows);
	const int barH = std::clamp(rowPitch - 4, 18, 24);
	const int totalH = rowPitch * totalRows + kDividerGap;
	const int startY = contentBox.y + std::max(0, (contentBox.h - totalH) / 2);
	Sexy::_Font* labelFont = StatPanelFont(11);
	Sexy::_Font* valFont = StatPanelFont(11);
	Sexy::_Font* compactFont = StatPanelFont(10);

	const float pulse = TriangleWave(timeSec, 1.4);
	const Sexy::Color dimLabel(156, 170, 190);
	const Sexy::Color dimVal(130, 146, 168);
	const Sexy::Color activeLabel(234, 242, 250);
	const Sexy::Color activeVal(226, 248, 255);
	const Sexy::Color capGold(245, 215, 110);
	const Sexy::Color previewCyan(146, 244, 255);

	const CapsuleBarStyle allyBlueStyle{
		Sexy::Color(18, 26, 38, 232),
		Sexy::Color(8, 12, 20, 180),
		Sexy::Color(64, 88, 116, 180),
		Sexy::Color(245, 215, 110, 235),
		Sexy::Color(44, 134, 172, 226),
		Sexy::Color(28, 92, 126, 232),
		Sexy::Color(126, 218, 246, 115),
		Sexy::Color(92, 225, 255, 220),
		Sexy::Color(245, 215, 110, 255),
	};
	const CapsuleBarStyle sunflowerGoldStyle{
		Sexy::Color(28, 24, 16, 232),
		Sexy::Color(12, 10, 6, 180),
		Sexy::Color(126, 102, 54, 190),
		Sexy::Color(245, 215, 110, 245),
		Sexy::Color(196, 148, 48, 232),
		Sexy::Color(138, 98, 24, 238),
		Sexy::Color(255, 232, 148, 135),
		Sexy::Color(245, 215, 110, 220),
		Sexy::Color(245, 215, 110, 255),
	};

	auto fmtVal = [](int v, bool isCd) -> std::string {
		if (v <= 0) return "0%";
		return isCd ? std::format("-{}%", v) : std::format("+{}%", v);
	};

	Sexy::Graphics cg(*g);
	cg.PushState();
	cg.ClipRect(contentBox.x - 2, contentBox.y, contentBox.w + 4, contentBox.h);

	for (int i = 0; i < rowCount; ++i)
	{
		const auto& r = rows[static_cast<std::size_t>(i)];
		const int ry = startY + i * rowPitch + (rowPitch - barH) / 2;
		const Box barBox{contentBox.x, ry, contentBox.w, barH};
		const bool changed = preview.active && r.hasDelta;
		const bool atCap = r.hardCap && r.cur >= r.cap;
		const bool softOverflow = !r.hardCap && r.cur > r.cap;
		const bool hitsCapOnPreview = changed && r.hardCap &&
			(r.rawNext >= r.cap || (r.isCooldown && (r.next >= r.cap ||
				stats.mCooldownRemainingRatio * preview.cooldownFactor <= AttributeResolution::MIN_CD_RATIO + 1e-6)));

		const int labelW = labelFont->StringWidth(r.label);
		const int maxValW = std::max(34, barBox.w - labelW - 14);
		std::string vText;
		Sexy::_Font* usedValFont = valFont;
		Sexy::Color vCol = r.cur > 0 ? (atCap ? capGold : activeVal) : dimVal;

		if (changed)
		{
			const std::string full = fmtVal(r.cur, r.isCooldown) + "\xE2\x86\x92" + fmtVal(r.next, r.isCooldown);
			if (valFont->StringWidth(full) <= maxValW)
				vText = full;
			else if (compactFont->StringWidth(full) <= maxValW)
			{
				vText = full;
				usedValFont = compactFont;
			}
			else
			{
				vText = std::string("\xE2\x86\x92") + fmtVal(r.next, r.isCooldown);
				usedValFont = compactFont;
			}
			vCol = hitsCapOnPreview ? capGold : previewCyan;
		}
		else
		{
			vText = fmtVal(r.cur, r.isCooldown);
		}

		const float curRatio = static_cast<float>(std::max(0, r.cur)) / static_cast<float>(std::max(1, r.cap));
		const float nextRatio = static_cast<float>(std::max(0, r.next)) / static_cast<float>(std::max(1, r.cap));
		DrawCapsuleStatBar(&cg, barBox, curRatio, nextRatio, changed, atCap, softOverflow, hitsCapOnPreview,
			allyBlueStyle, r.label, vText, labelFont, usedValFont,
			(changed || r.cur > 0) ? activeLabel : dimLabel, vCol, pulse);
	}

	// Thin warm-gold divider + Row 7: Independent Sunflower Trophy final-damage multiplier (4-gold cap 11%)
	const int divY = startY + rowCount * rowPitch + kDividerGap / 2;
	cg.SetColor(Sexy::Color(245, 215, 110, 145));
	cg.FillRect(contentBox.x + 2, divY, std::max(1, contentBox.w - 4), 1);

	const int sfY = startY + rowCount * rowPitch + kDividerGap + (rowPitch - barH) / 2;
	const Box sfBox{contentBox.x, sfY, contentBox.w, barH};
	const int sfPct = std::max(0, stats.mSunflowerFinalDmgPct);
	const int kSunflowerFullCap = std::max(1,
		ActiveGameConfig::SunflowerTrophySelfPercent(2) +
		3 * ActiveGameConfig::SunflowerTrophyTeammatePercent(2));
	const std::string sfLabel = app.GetString("RELAY_DRAFT_STAT_SUNFLOWER_DMG", "Sunflower DMG");
	const std::string sfVal = sfPct > 0 ? std::format("+{}%", sfPct) : std::string("0%");
	DrawCapsuleStatBar(&cg, sfBox,
		static_cast<float>(sfPct) / static_cast<float>(kSunflowerFullCap),
		static_cast<float>(sfPct) / static_cast<float>(kSunflowerFullCap),
		false, sfPct >= kSunflowerFullCap, false, false,
		sunflowerGoldStyle, sfLabel, sfVal, labelFont, valFont,
		sfPct > 0 ? activeLabel : dimLabel, sfPct > 0 ? capGold : dimVal, pulse);

	cg.PopState();
}

struct ZombieMechTooltipState
{
	bool hovered = false;
	Box anchor;
};

ZombieMechTooltipState DrawZombieStatWing(
	Sexy::Graphics* g,
	LawnApp& app,
	const Box& wingBox,
	const HexDraftStatsState& stats,
	const DraftStatPreview& preview,
	int mouseX,
	int mouseY,
	double timeSec)
{
	ZombieMechTooltipState tipState;
	if (!g || wingBox.Empty())
		return tipState;

	Sexy::GLImage* bgImg = TexCache().Get(&app, DraftTexId::StatPanelZombie);
	Box titleBox, contentBox;
	DrawStatPanel3Slice(g, bgImg, wingBox, true, titleBox, contentBox);

	// Title in top nameplate recess (#F3C4CE pale rose gold, upright zh-CN-font)
	Sexy::_Font* titleFont = StatPanelFont(14);
	std::string title = app.GetString("RELAY_DRAFT_STAT_ZOMBIE_TITLE", "Zombie Stats");
	if (preview.zombieChanged && preview.isPact)
	{
		const std::string teamTag = app.GetString("RELAY_DRAFT_STAT_TEAM", "Team");
		title += " · " + teamTag;
	}
	DrawTextClipped(g, title, titleFont,
		(preview.zombieChanged && preview.isPact) ? Sexy::Color(255, 134, 156) : Sexy::Color(243, 196, 206),
		titleBox, DS_ALIGN_CENTER, true);

	if (stats.mStatsPartialUnavailable)
	{
		const std::string unavail = app.GetString("RELAY_HEX_OVERVIEW_SPECTATE_UNAVAIL", "Teammate stats unavailable.");
		DrawTextClipped(g, unavail, StatPanelFont(11), Sexy::Color(168, 146, 156), contentBox, DS_ALIGN_CENTER, false);
		return tipState;
	}

	const std::array<std::string, 5> statLabels = {
		app.GetString("RELAY_DRAFT_STAT_ZOMBIE_HP", "Body HP"),
		app.GetString("RELAY_DRAFT_STAT_ZOMBIE_ARMOR", "Armor"),
		app.GetString("RELAY_DRAFT_STAT_ZOMBIE_SPEED", "Move Spd"),
		app.GetString("RELAY_DRAFT_STAT_ZOMBIE_BITE", "Bite Dmg"),
		app.GetString("RELAY_DRAFT_STAT_ZOMBIE_ELEM_RESIST", "Elem Damp"),
	};

	Sexy::_Font* labelFont = StatPanelFont(11);
	Sexy::_Font* valFont = StatPanelFont(11);
	Sexy::_Font* microFont = StatPanelFont(10);

	const float pulse = TriangleWave(timeSec, 1.2);
	const Sexy::Color dimLabel(162, 142, 152);
	const Sexy::Color dimVal(132, 114, 124);
	const Sexy::Color activeLabel(246, 228, 234);
	const Sexy::Color activeVal(255, 224, 232);
	const Sexy::Color capGlowText(255, 212, 116);
	const Sexy::Color previewAmberText(255, 216, 128);

	const CapsuleBarStyle zombieCrimsonStyle{
		Sexy::Color(30, 16, 24, 235),
		Sexy::Color(14, 6, 12, 190),
		Sexy::Color(108, 52, 74, 185),
		Sexy::Color(255, 126, 112, 245),
		Sexy::Color(166, 40, 74, 230),
		Sexy::Color(116, 22, 52, 238),
		Sexy::Color(240, 120, 152, 115),
		Sexy::Color(255, 184, 77, 230),
		Sexy::Color(245, 215, 110, 255),
	};

	struct ZombieBarRow
	{
		std::string label;
		float curRatio = 0.0f;
		float nextRatio = 0.0f;
		std::string valText;
		Sexy::_Font* usedFont = nullptr;
		bool active = false;
		bool isPreview = false;
		bool atCap = false;
		bool hitsCap = false;
	};
	std::vector<ZombieBarRow> barRows;
	barRows.reserve(7);

	auto fitValueFont = [&](const std::string& label, const std::string& full, const std::string& compact, std::string& outVal) -> Sexy::_Font* {
		const int maxW = std::max(36, contentBox.w - labelFont->StringWidth(label) - 14);
		if (valFont->StringWidth(full) <= maxW) { outVal = full; return valFont; }
		if (microFont->StringWidth(full) <= maxW) { outVal = full; return microFont; }
		if (!compact.empty() && valFont->StringWidth(compact) <= maxW) { outVal = compact; return valFont; }
		outVal = compact.empty() ? full : compact;
		return microFont;
	};

	// 1. Caliber-A 5 shared hard-cap stats
	for (int i = 0; i < 5; ++i)
	{
		const int cur = stats.mZombieStats[static_cast<std::size_t>(i)];
		const int cap = std::max(1, stats.mZombieCaps[static_cast<std::size_t>(i)]);
		const bool isNeg = (i == 4);
		const bool isPrev = (preview.zombieChanged && preview.zombieStatIdx == i && preview.zombieStatDelta > 0);
		const int rawNext = isPrev ? (cur + preview.zombieStatDelta) : cur;
		const int next = std::min(rawNext, cap);
		auto fmtSigned = [isNeg](int v) -> std::string {
			if (v <= 0) return "0%";
			return isNeg ? std::format("-{}%", v) : std::format("+{}%", v);
		};
		ZombieBarRow row;
		row.label = statLabels[static_cast<std::size_t>(i)];
		row.curRatio = static_cast<float>(cur) / static_cast<float>(cap);
		row.nextRatio = static_cast<float>(next) / static_cast<float>(cap);
		row.active = (cur > 0 || isPrev);
		row.isPreview = isPrev;
		row.atCap = (cur >= cap);
		row.hitsCap = isPrev && (rawNext >= cap);
		if (isPrev)
		{
			const std::string full = fmtSigned(cur) + "\xE2\x86\x92" + fmtSigned(next) + std::format("/{}%", cap);
			const std::string compact = std::string("\xE2\x86\x92") + fmtSigned(next) + std::format("/{}%", cap);
			row.usedFont = fitValueFont(row.label, full, compact, row.valText);
		}
		else
		{
			const std::string full = fmtSigned(cur) + std::format("/{}%", cap);
			row.usedFont = fitValueFont(row.label, full, {}, row.valText);
		}
		barRows.push_back(std::move(row));
	}

	// 2. Multiplicative DR pair (Resilient Body /25%, Blast Plating /55%)
	// Always shown on normal heights (>= 200px); on ultra-short viewports shown dynamically when > 0 or previewing.
	auto appendDrRow = [&](const char* key, const char* fallback, int curBp, int capBp, int addBp) {
		const bool isPrev = (preview.zombieChanged && addBp > 0);
		if (!ShouldShowZombieDrRow(contentBox.h, curBp, isPrev))
			return;
		const int safeCap = std::max(100, capBp);
		const int nextBp = isPrev ? CombineMultiplicativeBp(curBp, addBp, safeCap) : curBp;
		ZombieBarRow row;
		row.label = app.GetString(key, fallback);
		row.curRatio = static_cast<float>(curBp) / static_cast<float>(safeCap);
		row.nextRatio = static_cast<float>(nextBp) / static_cast<float>(safeCap);
		row.active = (curBp > 0 || isPrev);
		row.isPreview = isPrev;
		row.atCap = (curBp >= safeCap);
		row.hitsCap = isPrev && (nextBp >= safeCap);
		const std::string capStr = FormatBpPercent(safeCap);
		if (isPrev)
		{
			const std::string full = FormatBpPercent(curBp) + "\xE2\x86\x92" + FormatBpPercent(nextBp) + "/" + capStr;
			const std::string compact = std::string("\xE2\x86\x92") + FormatBpPercent(nextBp) + "/" + capStr;
			row.usedFont = fitValueFont(row.label, full, compact, row.valText);
		}
		else
		{
			const std::string full = FormatBpPercent(curBp) + "/" + capStr;
			row.usedFont = fitValueFont(row.label, full, {}, row.valText);
		}
		barRows.push_back(std::move(row));
	};
	appendDrRow("RELAY_DRAFT_STAT_ZOMBIE_GLOBAL_DR", "Resilient", stats.mGlobalDrBp, stats.mGlobalDrCapBp, preview.globalDrDeltaBp);
	appendDrRow("RELAY_DRAFT_STAT_ZOMBIE_EXPLOSIVE_RESIST", "Blast Res", stats.mExplosiveResistBp, stats.mExplosiveResistCapBp, preview.explosiveResistDeltaBp);

	const int numRows = static_cast<int>(barRows.size());
	constexpr int kMinMechH = 44;
	const int maxStatsAreaH = std::max(110, contentBox.h - kMinMechH - 5);
	const int rowPitch = std::clamp(maxStatsAreaH / std::max(1, numRows), 18, 25);
	const int barH = std::clamp(rowPitch - 3, 16, 21);
	const int statsAreaH = numRows * rowPitch;

	Sexy::Graphics cg(*g);
	cg.PushState();
	cg.ClipRect(contentBox.x - 2, contentBox.y, contentBox.w + 4, contentBox.h);

	for (int i = 0; i < numRows; ++i)
	{
		const auto& r = barRows[static_cast<std::size_t>(i)];
		const int ry = contentBox.y + i * rowPitch + (rowPitch - barH) / 2;
		const Box barBox{contentBox.x, ry, contentBox.w, barH};
		const Sexy::Color vCol = r.isPreview ? (r.hitsCap ? capGlowText : previewAmberText)
			: r.atCap ? capGlowText
			: r.active ? activeVal : dimVal;
		DrawCapsuleStatBar(&cg, barBox, r.curRatio, r.nextRatio, r.isPreview, r.atCap, false, r.hitsCap,
			zombieCrimsonStyle, r.label, r.valText, labelFont, r.usedFont ? r.usedFont : valFont,
			r.active ? activeLabel : dimLabel, vCol, pulse);
	}

	// Lower recessed mechanisms & extra affixes zone
	const int mechTopY = contentBox.y + statsAreaH + 4;
	const Box mechBox{contentBox.x, mechTopY, contentBox.w, std::max(34, contentBox.Bottom() - mechTopY)};
	DrawClosedBeveledBox(&cg, mechBox, 2, Sexy::Color(28, 14, 22, 215), Sexy::Color(102, 52, 72, 190), 1, true);
	tipState.anchor = mechBox;
	tipState.hovered = !stats.mActiveMechs.empty() && mechBox.Contains(mouseX, mouseY);

	struct CapsuleItem
	{
		std::string text;
		Sexy::Color bg;
		Sexy::Color border;
		Sexy::Color textCol;
		bool pulsing = false;
	};
	std::vector<CapsuleItem> pills;

	// 1. Race opening_sun_penalty capsule (only when non-zero or previewed)
	if (stats.mOpeningSunPenalty > 0 || preview.openingSunDelta > 0)
	{
		const int curSun = stats.mOpeningSunPenalty;
		const int capSun = std::max(1, stats.mOpeningSunCap);
		const int nextSun = std::min(curSun + preview.openingSunDelta, capSun);
		const std::string sunPrefix = app.GetString("RELAY_DRAFT_STAT_OPENING_SUN", "Start Sun");
		std::string sunText;
		if (preview.openingSunDelta > 0)
			sunText = std::format("{} -{}\xE2\x86\x92-{}/{}", sunPrefix, curSun, nextSun, capSun);
		else
			sunText = std::format("{} -{}/{}", sunPrefix, curSun, capSun);
		pills.push_back({
			sunText,
			Sexy::Color(68, 36, 26, 235),
			preview.openingSunDelta > 0 ? Sexy::Color(255, 168, 96) : Sexy::Color(196, 134, 72),
			Sexy::Color(255, 224, 168),
			preview.openingSunDelta > 0
		});
	}

	// 1b. Score supply_shortage_penalty capsule (only when non-zero or previewed)
	if (stats.mSupplyShortagePenalty > 0 || preview.supplyShortageDelta > 0)
	{
		const int curSup = stats.mSupplyShortagePenalty;
		const int capSup = std::max(1, stats.mSupplyShortageCap);
		const int nextSup = std::min(curSup + preview.supplyShortageDelta, capSup);
		const std::string supPrefix = app.GetString("RELAY_DRAFT_STAT_SUPPLY_SHORTAGE", "Supply Sun");
		std::string supText;
		if (preview.supplyShortageDelta > 0)
			supText = std::format("{} -{}\xE2\x86\x92-{}/{}", supPrefix, curSup, nextSup, capSup);
		else
			supText = std::format("{} -{}/{}", supPrefix, curSup, capSup);
		pills.push_back({
			supText,
			Sexy::Color(68, 36, 26, 235),
			preview.supplyShortageDelta > 0 ? Sexy::Color(255, 168, 96) : Sexy::Color(196, 134, 72),
			Sexy::Color(255, 224, 168),
			preview.supplyShortageDelta > 0
		});
	}

	// 2. Hovered mechanism preview capsule
	if (preview.hasMechPreview)
	{
		if (preview.mechAlreadyOwned)
		{
			const std::string owned = app.GetString("RELAY_DRAFT_STAT_OWNED", "Owned");
			pills.push_back({
				std::format("{} ({})", preview.mechName, owned),
				Sexy::Color(44, 34, 42, 220),
				Sexy::Color(110, 94, 106),
				dimLabel,
				false
			});
		}
		else
		{
			const std::string prevLbl = app.GetString("RELAY_DRAFT_STAT_PREVIEW", "Preview");
			pills.push_back({
				std::format("+ {} ({})", preview.mechName, prevLbl),
				preview.isPact ? Sexy::Color(92, 22, 48, 240) : Sexy::Color(66, 26, 56, 240),
				preview.isPact ? Sexy::Color(255, 107, 107) : Sexy::Color(242, 109, 154),
				Sexy::Color(255, 228, 238),
				true
			});
		}
	}

	// 3. Active mechanism hexes
	for (const auto& m : stats.mActiveMechs)
	{
		const Sexy::Color border = m.mTier >= 3 ? Sexy::Color(206, 156, 255)
			: m.mTier == 2 ? Sexy::Color(232, 186, 84) : Sexy::Color(168, 184, 206);
		pills.push_back({
			m.mName,
			Sexy::Color(48, 24, 40, 232),
			border,
			Sexy::Color(242, 222, 232),
			false
		});
	}

	const Box innerMech{mechBox.x + 4, mechBox.y + 4, std::max(1, mechBox.w - 8), std::max(1, mechBox.h - 8)};
	if (pills.empty())
	{
		const std::string emptyText = app.GetString("RELAY_DRAFT_STAT_MECH_NONE", "Traits: None");
		DrawTextClipped(&cg, emptyText, microFont, dimVal, innerMech, DS_ALIGN_CENTER, false);
	}
	else
	{
		constexpr int pillH = 18;
		constexpr int pillGapX = 4;
		constexpr int pillGapY = 4;
		const int maxRows = std::max(1, (innerMech.h + pillGapY) / (pillH + pillGapY));
		int cx = innerMech.x;
		int cy = innerMech.y;
		int curRow = 0;

		for (std::size_t idx = 0; idx < pills.size(); ++idx)
		{
			const auto& item = pills[idx];
			const int rawW = microFont->StringWidth(item.text) + 10;
			const int w = std::min(rawW, innerMech.w);

			// Check if we need to wrap to next row
			if (cx > innerMech.x && cx + w > innerMech.Right())
			{
				++curRow;
				cx = innerMech.x;
				cy += pillH + pillGapY;
			}

			// If on last visible row and remaining items won't fit, collapse into "+N" overflow capsule
			const int remainingCount = static_cast<int>(pills.size() - idx);
			if (curRow >= maxRows)
				break;
			if (curRow == maxRows - 1 && remainingCount > 1)
			{
				const std::string moreText = std::vformat(
					app.GetString("RELAY_DRAFT_STAT_MORE", "+{}"),
					std::make_format_args(remainingCount));
				const int moreW = std::min(innerMech.w, microFont->StringWidth(moreText) + 12);
				// Check if current pill + next pill can fit; if not, render "+N" right here
				const int nextW = std::min(microFont->StringWidth(pills[idx + 1].text) + 10, innerMech.w);
				if (cx + w + pillGapX + nextW > innerMech.Right())
				{
					const Box moreBox{cx, cy, std::min(moreW, innerMech.Right() - cx), pillH};
					DrawClosedBeveledBox(&cg, moreBox, 2, Sexy::Color(64, 30, 50, 240), Sexy::Color(232, 186, 84), 1, false);
					DrawTextClipped(&cg, moreText, microFont, Sexy::Color(245, 215, 110),
						{moreBox.x + 2, moreBox.y, std::max(1, moreBox.w - 4), moreBox.h}, DS_ALIGN_CENTER, false);
					break;
				}
			}

			const Box pBox{cx, cy, std::min(w, innerMech.Right() - cx), pillH};
			Sexy::Color bCol = item.border;
			if (item.pulsing)
				bCol.mAlpha = static_cast<int>(std::lround((0.55f + 0.45f * pulse) * 255.0f));
			DrawClosedBeveledBox(&cg, pBox, 2, item.bg, bCol, 1, false);
			DrawTextClipped(&cg, item.text, microFont, item.textCol,
				{pBox.x + 3, pBox.y, std::max(1, pBox.w - 6), pBox.h}, DS_ALIGN_CENTER, false);
			cx += pBox.w + pillGapX;
		}
	}

	cg.PopState();
	return tipState;
}

void DrawZombieMechTooltip(
	Sexy::Graphics* g,
	LawnApp& app,
	const Box& anchor,
	const HexDraftStatsState& stats)
{
	if (!g || stats.mActiveMechs.empty())
		return;
	Sexy::_Font* headFont = StatPanelFont(12);
	Sexy::_Font* bodyFont = StatPanelFont(11);
	constexpr int tipW = 264;
	constexpr int pad = 10;
	const int textW = tipW - pad * 2;
	const int nameLineH = std::max(16, headFont->GetLineSpacing());
	const int descLineH = std::max(14, bodyFont->GetLineSpacing() - 1);

	int totalH = pad * 2 + nameLineH + 6;
	std::vector<std::vector<std::string>> wrappedDescs;
	wrappedDescs.reserve(stats.mActiveMechs.size());
	for (const auto& m : stats.mActiveMechs)
	{
		auto lines = WrapTextForFont(m.mDesc, bodyFont, textW);
		totalH += nameLineH + static_cast<int>(lines.size()) * descLineH + 6;
		wrappedDescs.push_back(std::move(lines));
	}
	totalH = std::min(totalH, 540);

	int tx = anchor.x - tipW - 8;
	if (tx < stats.mVisibleLeftX + 8)
		tx = std::min(stats.mVisibleRightX - tipW - 8, anchor.Right() + 8);
	tx = std::clamp(tx, stats.mVisibleLeftX + 8, std::max(stats.mVisibleLeftX + 8, stats.mVisibleRightX - tipW - 8));
	const int ty = std::clamp(anchor.Bottom() - totalH, 8, std::max(8, kLogicalHeight - totalH - 8));
	const Box tipBox{tx, ty, tipW, totalH};

	BattleHud::DrawBeveledRect(g, tipBox.x + 3, tipBox.y + 3, tipBox.w, tipBox.h, 3, Sexy::Color(0, 0, 0, 140));
	DrawClosedBeveledBox(g, tipBox, 3, Sexy::Color(22, 16, 26, 250), Sexy::Color(196, 98, 128, 240), 1, false);

	Sexy::Graphics tg(*g);
	tg.PushState();
	tg.ClipRect(tipBox.x + 2, tipBox.y + 2, tipBox.w - 4, tipBox.h - 4);
	int cy = tipBox.y + pad;
	const std::string header = app.GetString("RELAY_DRAFT_STAT_MECH_TOOLTIP_TITLE", "Active Zombie Traits");
	DrawTextClipped(&tg, header, headFont, Sexy::Color(245, 215, 110), {tipBox.x + pad, cy, textW, nameLineH}, DS_ALIGN_LEFT, true);
	cy += nameLineH + 4;
	tg.SetColor(Sexy::Color(168, 78, 102, 140));
	tg.FillRect(tipBox.x + pad, cy, textW, 1);
	cy += 5;

	for (std::size_t i = 0; i < stats.mActiveMechs.size(); ++i)
	{
		const auto& m = stats.mActiveMechs[i];
		const Sexy::Color nameCol = m.mTier >= 3 ? Sexy::Color(224, 186, 255)
			: m.mTier == 2 ? Sexy::Color(248, 206, 112) : Sexy::Color(218, 230, 244);
		DrawTextClipped(&tg, m.mName, headFont, nameCol, {tipBox.x + pad, cy, textW, nameLineH}, DS_ALIGN_LEFT, true);
		cy += nameLineH;
		for (const auto& line : wrappedDescs[i])
		{
			DrawTextClipped(&tg, line, bodyFont, Sexy::Color(218, 208, 216), {tipBox.x + pad, cy, textW, descLineH}, DS_ALIGN_LEFT, false);
			cy += descLineH;
		}
		cy += 5;
	}
	tg.PopState();
}

void DrawCollapsedStatToggle(
	Sexy::Graphics* g,
	const Box& box,
	std::string_view label,
	bool isZombie,
	bool activeOpen,
	bool hovered,
	bool hasPreviewGlow,
	double timeSec)
{
	if (!g || box.Empty())
		return;
	const Sexy::Color baseBg = isZombie ? Sexy::Color(54, 24, 36, 238) : Sexy::Color(30, 38, 54, 238);
	const Sexy::Color openBg = isZombie ? Sexy::Color(86, 34, 54, 248) : Sexy::Color(48, 62, 86, 248);
	const Sexy::Color border = isZombie
		? (activeOpen ? Sexy::Color(255, 130, 156) : Sexy::Color(186, 88, 114))
		: (activeOpen ? Sexy::Color(245, 215, 110) : Sexy::Color(186, 156, 84));
	DrawClosedBeveledBox(g, box, 3, (activeOpen || hovered) ? openBg : baseBg, border, activeOpen ? 2 : 1, false);
	if (hasPreviewGlow && !activeOpen)
	{
		const float pulse = TriangleWave(timeSec, 1.3);
		const int alpha = static_cast<int>(std::lround((0.18f + 0.16f * pulse) * 255.0f));
		Sexy::Graphics ag(*g);
		ag.SetDrawMode(Sexy::Graphics::DRAWMODE_ADDITIVE);
		BattleHud::DrawBeveledRect(&ag, box.x + 1, box.y + 1, box.w - 2, box.h - 2, 2,
			isZombie ? Sexy::Color(242, 109, 154, alpha) : Sexy::Color(124, 232, 154, alpha));
	}
	const Sexy::Color textCol = isZombie ? Sexy::Color(243, 196, 206) : Sexy::Color(245, 215, 110);
	DrawTextClipped(g, label, StatPanelFont(12), textCol,
		{box.x + 6, box.y, std::max(1, box.w - 12), box.h}, DS_ALIGN_CENTER, true);
}

std::string DisabledRefreshReason(LawnApp& app, const DraftRefreshSlotState& r)
{
	if (r.mExhausted)
		return app.GetString("RELAY_OPENING_REFRESH_EXHAUSTED", "All eligible options are shown.");
	if (r.mCoinInsufficient && r.mSunInsufficient)
		return app.GetString("RELAY_DRAFT_REFRESH_NO_BOTH", "Not enough coins & sun");
	if (r.mSunInsufficient)
		return app.GetString("RELAY_DRAFT_REFRESH_NO_SUN", "Not enough stage sun");
	if (r.mCoinInsufficient)
		return app.GetString("RELAY_DRAFT_REFRESH_NO_COINS", "Not enough coins");
	return {};
}
} // namespace

void ReleaseSharedResources()
{
	TexCache().Release();
	RelaySlateUi::ReleaseSharedResources();
}

bool IsPurpleUpgradeSeed(SeedType seed)
{
	return Plant::IsUpgrade(seed) ||
		seed == SEED_GATLINGPEA ||
		seed == SEED_TWINSUNFLOWER ||
		seed == SEED_GLOOMSHROOM ||
		seed == SEED_CATTAIL ||
		seed == SEED_WINTERMELON ||
		seed == SEED_SPIKEROCK ||
		seed == SEED_COBCANNON;
}

std::string FormatDraftCountdownText(int seconds, std::string_view label)
{
	return label.empty()
		? std::format("{}s", std::max(0, seconds))
		: std::string(label);
}

std::string PlantCooldownBadgeText(LawnApp& app, SeedType seed)
{
	if (seed == SEED_IMITATER)
		return app.GetString("RELAY_DRAFT_PLANT_CD_FAST", "Fast CD");
	const int ticks = Plant::GetRefreshTime(seed, SEED_NONE);
	if (ticks <= 750)
		return app.GetString("RELAY_DRAFT_PLANT_CD_FAST", "Fast CD");
	if (ticks <= 1500)
		return app.GetString("RELAY_DRAFT_PLANT_CD_MEDIUM", "Med CD");
	if (ticks <= 3000)
		return app.GetString("RELAY_DRAFT_PLANT_CD_SLOW", "Slow CD");
	return app.GetString("RELAY_DRAFT_PLANT_CD_VERY_SLOW", "V.Slow CD");
}

std::string PlantSunCostBadgeText(LawnApp& app, SeedType seed)
{
	if (seed == SEED_IMITATER)
		return app.GetString("RELAY_DRAFT_PLANT_IMITATER_COST", "Copy Cost");
	const int cost = Plant::GetCost(seed, SEED_NONE);
	return std::vformat(app.GetString("RELAY_DRAFT_PLANT_SUN_COST", "{} Sun"), std::make_format_args(cost));
}

PlantSlotUiState BuildPlantSlotState(LawnApp& app, SeedType seed, const DraftRefreshSlotState& refresh)
{
	PlantSlotUiState slot;
	slot.mSeedType = static_cast<int>(seed);
	slot.mIsPurpleUpgrade = IsPurpleUpgradeSeed(seed);
	slot.mDisplayName = Plant::GetNameString(seed, SEED_NONE);
	slot.mSunCost = seed == SEED_IMITATER ? 0 : Plant::GetCost(seed, SEED_NONE);
	slot.mSunCostLabel = PlantSunCostBadgeText(app, seed);
	slot.mCooldownLabel = PlantCooldownBadgeText(app, seed);
	slot.mSummaryDesc = Plant::GetToolTip(seed);
	slot.mRefresh = refresh;
	return slot;
}

std::string FormatPersonalCorruptionText(LawnApp& app, std::string_view pollutionId, int pollutionTier)
{
	if (pollutionId.empty())
		return {};
	if (const auto* affix = FindPersonalCorruptionAffix(pollutionId))
	{
		const int value = affix->Value(pollutionTier);
		const std::string name = app.GetString(affix->nameKey, affix->name);
		const std::string tmpl = app.GetString(affix->descKey, affix->desc);
		char buf[256]{};
		std::snprintf(buf, sizeof(buf), tmpl.c_str(), value);
		return name + ": " + buf;
	}
	const int enemyIdx = FindEnemyHex(pollutionId);
	if (enemyIdx >= 0)
	{
		const auto& def = EnemyHexDefinitions[static_cast<size_t>(enemyIdx)];
		const std::string name = app.GetString(def.nameKey, def.name);
		const std::string desc = app.GetString(def.descriptionKey, def.description);
		return name + ": " + desc;
	}
	return std::string(pollutionId);
}

void ApplyHexSlotCorruptionMeta(
	LawnApp& app,
	HexSlotUiState& slot,
	int frameState,
	int effectiveTier,
	int promotionSteps,
	std::string_view pollutionId,
	float justPurifiedTimer,
	float justPromotedTimer)
{
	slot.mFrameState = static_cast<HexSlotFrameState>(std::clamp(frameState, 0, 3));
	slot.mTier = std::clamp(effectiveTier, 1, 3);
	slot.mPromotionSteps = std::clamp(promotionSteps, 0, 2);
	slot.mHasPollution = !pollutionId.empty();
	slot.mPollutionTier = slot.mHasPollution ? slot.mTier : 0;
	slot.mPollutionId = std::string(pollutionId);
	slot.mPollutionText = slot.mHasPollution ? FormatPersonalCorruptionText(app, pollutionId, slot.mPollutionTier) : std::string{};
	slot.mJustPurifiedTimer = std::max(0.0f, justPurifiedTimer);
	slot.mJustPromotedTimer = std::max(0.0f, justPromotedTimer);
}

HexSlotUiState BuildHexSlotState(
	LawnApp& app,
	const RelayPerkDefinition& perk,
	RelayPerkQuality quality,
	bool fromTransmutation,
	const DraftRefreshSlotState& refresh,
	int frameState,
	int promotionSteps,
	std::string_view pollutionId,
	float justPurifiedTimer,
	float justPromotedTimer)
{
	HexSlotUiState slot;
	slot.mIsTransmutation = (perk.effect == RelayPerkEffect::Transmutation);
	slot.mFromTransmutation = fromTransmutation;
	slot.mPerkId = std::string(perk.id);
	slot.mDisplayTitle = RelayPerkTitle(&app, perk, quality, fromTransmutation);
	slot.mPositiveDesc = quality == RelayPerkQuality::None ? std::string{} : RelayPerkDescription(&app, perk, quality);
	slot.mRefresh = refresh;
	ApplyHexSlotCorruptionMeta(app, slot, frameState, static_cast<int>(quality), promotionSteps,
		pollutionId, justPurifiedTimer, justPromotedTimer);
	return slot;
}

HitResult HitTestPlantDraft(const PlantDraftLayout& layout, bool showRefresh, int x, int y)
{
	for (int i = 0; i < layout.optionCount; ++i)
	{
		const auto& s = layout.slots[static_cast<std::size_t>(i)];
		if (s.card.Contains(x, y))
			return {HitKind::Card, i};
		if (showRefresh && s.refreshBtn.Contains(x, y))
			return {HitKind::Refresh, i};
	}
	if (layout.infoBar.Contains(x, y))
		return {HitKind::StageInfoPill, 0};
	return {};
}

HitResult HitTestHexDraft(const HexDraftLayout& layout, bool showRefresh, bool showSkip, int x, int y)
{
	for (int i = 0; i < layout.optionCount; ++i)
	{
		const auto& s = layout.slots[static_cast<std::size_t>(i)];
		if (s.card.Contains(x, y))
			return {HitKind::Card, i};
		if (showRefresh && s.refreshBtn.Contains(x, y))
			return {HitKind::Refresh, i};
	}
	if (showSkip && layout.skipBtn.Contains(x, y))
		return {HitKind::Skip, 0};
	return {};
}

HitResult HitTestHexDraftWithWings(
	const HexDraftLayout& layout,
	const DraftStatWingsLayout& wings,
	int openCollapsedWing,
	bool showRefresh,
	bool showSkip,
	int x,
	int y)
{
	if (!wings.expanded)
	{
		if (wings.leftToggleHitBtn.Contains(x, y))
			return {HitKind::StatWingToggleLeft, 0};
		if (wings.rightToggleHitBtn.Contains(x, y))
			return {HitKind::StatWingToggleRight, 0};
		if (openCollapsedWing == 1 && wings.leftWing.Contains(x, y))
			return {HitKind::StatWingBody, 1};
		if (openCollapsedWing == 2 && wings.rightWing.Contains(x, y))
			return {HitKind::StatWingBody, 2};
	}
	return HitTestHexDraft(layout, showRefresh, showSkip, x, y);
}

bool WantsHexStatWingsMouse(const HexDraftLayout& layout, const HexDraftStatsState& stats, int x, int y)
{
	const DraftStatWingsLayout wings = ComputeHexStatWingsLayout(
		layout, stats.mVisibleLeftX, stats.mVisibleRightX, stats.mTopSafeY, stats.mBottomSafeY, stats.mHasStageSun);
	if (wings.expanded)
		return wings.leftWing.Contains(x, y) || wings.rightWing.Contains(x, y);
	if (wings.leftToggleHitBtn.Contains(x, y) || wings.rightToggleHitBtn.Contains(x, y))
		return true;
	if (stats.mOpenCollapsedWing == 1 && wings.leftWing.Contains(x, y))
		return true;
	if (stats.mOpenCollapsedWing == 2 && wings.rightWing.Contains(x, y))
		return true;
	return false;
}

HexDraftStatsState BuildHexDraftStats(LawnApp& app, const Board* board, int openCollapsedWing, uint64_t memberId)
{
	HexDraftStatsState out;
	out.mOpenCollapsedWing = openCollapsedWing;
	out.mHasStageSun = app.IsRelayScoreMode();

	// Viewport & HUD avoidance bounds (including Android safe area insets)
	if (const auto* display = app.mGLInterface.get())
	{
		const Sexy::Rect safe = display->GetSafeLogicalArea();
		out.mVisibleLeftX = safe.mX;
		out.mVisibleRightX = safe.mX + safe.mWidth;
		out.mBottomSafeY = safe.mY + safe.mHeight - 60 - 8; // >= 8px above bottom-left chat entry (y=540..588)
	}
	else
	{
		out.mVisibleLeftX = 0;
		out.mVisibleRightX = kLogicalWidth;
		out.mBottomSafeY = 532;
	}
	// Avoid right-side Menu / Augments (/ Test) buttons; both wings strictly share identical Y & height.
	const bool hasTestBtn = app.mAugmentTestActive || app.IsLanAugmentTest();
	out.mTopSafeY = hasTestBtn ? 178 : 132;

	for (std::size_t i = 0; i < 5; ++i)
		out.mZombieCaps[i] = PersonalCorruptionAffixDefinitions[i].Cap();
	out.mOpeningSunCap = PersonalCorruptionAffixDefinitions[5].Cap();
	out.mSupplyShortageCap = PersonalCorruptionAffixDefinitions[6].Cap();
	out.mGlobalDrCapBp = PersonalCorruptionAffixDefinitions[7].CapBp();
	out.mExplosiveResistCapBp = PersonalCorruptionAffixDefinitions[8].CapBp();

	// Resolve whether we are inspecting a specific teammate / spectated target vs local player
	const RelayClient::RoomMember* targetMember = nullptr;
	bool inspectingRemote = false;
	if (app.mRelay)
	{
		const auto& room = app.mRelay->GetRoom();
		std::vector<MemberLookupEntry> lookup;
		lookup.reserve(room.members.size());
		for (const auto& m : room.members)
			lookup.push_back({m.seat, m.id, m.coopPartner ? m.coopPartner->id : 0});
		const int idx = ResolveOverviewTargetMemberIndex(
			lookup, room.self, memberId, app.mRelay->SpectatorTarget(),
			app.mRelay->SpectatorDisplayMember(), inspectingRemote);
		if (idx >= 0 && static_cast<std::size_t>(idx) < room.members.size())
			targetMember = &room.members[static_cast<std::size_t>(idx)];
	}

	if (inspectingRemote && !targetMember)
	{
		out.mStatsPartialUnavailable = true;
		return out;
	}

	// 1. Ally 6 global regular stats (strictly aligned with RelayPerkState formulas, zero single-plant Almanac stars)
	const RelayPerkState* perksPtr = &app.GetRelayPerks();
	RelayPerkState resolvedPerks;
	if (targetMember && (inspectingRemote || memberId != 0))
	{
		const auto& room = app.mRelay->GetRoom();
		if (room.coopRole == RelayCoop::Role::P2 && targetMember->seat == room.self &&
			app.mRelay->CoopHud() && app.mRelay->CoopHud()->heldAugments)
		{
			for (const auto& h : *app.mRelay->CoopHud()->heldAugments)
			{
				if (h.definition)
				{
					for (int lv = 0; lv < std::max(1, h.level); ++lv)
						resolvedPerks.AddLevel(*h.definition, h.quality, h.fromTransmutation, h.pollutionId, h.pollutionTier);
				}
			}
			perksPtr = &resolvedPerks;
		}
		else if (inspectingRemote && targetMember->heldAugments.HeldPerks().empty() &&
			app.mRelay && !app.mRelay->HasSyncV2SpectatorView() && app.mRelay->SpectatorSnapshot())
		{
			for (const auto& h : RelaySpectatorView::HeldPerks(*app.mRelay->SpectatorSnapshot()))
			{
				if (h.definition)
				{
					for (int lv = 0; lv < std::max(1, h.level); ++lv)
						resolvedPerks.AddLevel(*h.definition, h.quality, h.fromTransmutation, h.pollutionId, h.pollutionTier);
				}
			}
			perksPtr = &resolvedPerks;
		}
		else
		{
			perksPtr = &targetMember->heldAugments;
		}
	}
	const RelayPerkState& perks = *perksPtr;
	double seatReduction = 0.0;
	if (targetMember)
		seatReduction = targetMember->seatModifiers ? targetMember->seatModifiers->seedCooldownReduction : 0.0;
	else if (app.IsRelayRoomMatch() && app.mRelay)
		seatReduction = app.mRelay->GetRoom().seedCooldownReduction;
	out.mHealthBonusPct = static_cast<int>(perks.HealthBonusPercent(SEED_NONE));
	out.mDamageBonusPct = static_cast<int>(perks.DamageBonusPercent(SEED_NONE));
	out.mAttackSpeedPct = static_cast<int>(perks.RateBonusPercent(RelayPerkEffect::PlantRate, SEED_NONE));
	out.mCritChancePct = perks.CriticalRatePercent(SEED_NONE);
	out.mCooldownRemainingRatio = perks.GlobalCooldownRemainingRatio(seatReduction);
	out.mElementStrengthPct = perks.ElementBuildupBonusPercent();
	out.mHasCriticalRhythm = perks.HasEffect(RelayPerkEffect::CriticalRhythm, SEED_NONE);
	{
		int sfSelfPct = 0;
		int sfTeamPct = 0;
		int sfSelfTier = 0;
		if (inspectingRemote && targetMember && app.mRelay && ActiveGameConfig::SunflowerTrophyBonusEnabled())
		{
			const auto& room = app.mRelay->GetRoom();
			auto seatEffectiveTier = [](const RelayClient::RoomMember& member) {
				int tier = std::clamp<int>(member.sunflowerTrophy, 0, 2);
				if (member.coopPartner && member.coopPartner->id != 0)
					tier = std::max(tier, std::clamp<int>(member.coopPartner->sunflowerTrophy, 0, 2));
				return tier;
			};
			for (const auto& m : room.members)
			{
				if (m.seat < 1 || m.seat > 4)
					continue;
				const int tier = seatEffectiveTier(m);
				if (m.seat == targetMember->seat)
				{
					sfSelfTier = tier;
					sfSelfPct = ActiveGameConfig::SunflowerTrophySelfPercent(tier);
				}
				else
				{
					sfTeamPct += ActiveGameConfig::SunflowerTrophyTeammatePercent(tier);
				}
			}
		}
		else if (board)
		{
			board->GetSunflowerTrophyBonusBreakdown(sfSelfPct, sfTeamPct, sfSelfTier);
		}
		else if (app.mAugmentTestActive && ActiveGameConfig::SunflowerTrophyBonusEnabled())
		{
			sfSelfTier = std::clamp(app.mAugmentTest.simSelfTrophy, 0, 2);
			sfSelfPct = ActiveGameConfig::SunflowerTrophySelfPercent(sfSelfTier);
			sfTeamPct = std::clamp(app.mAugmentTest.simTeammateTrophyPct, 0, 100);
		}
		else if (app.IsRelayRoomMatch() && !app.IsLanAugmentTest() && app.mRelay)
		{
			Board::ResolveRoomSunflowerTrophyBonus(app.mRelay->GetRoom(), sfSelfPct, sfTeamPct, sfSelfTier);
		}
		out.mSunflowerFinalDmgPct = std::max(0, sfSelfPct + sfTeamPct);
		out.mSunflowerSelfTier = sfSelfTier;
	}

	// 2. Zombie Caliber-A unified 5 numeric stats + multiplicative DR + sun penalties + active mechanisms
	std::vector<EnemyHex> rawActiveHexes;
	PersonalCorruption pc{};
	if (app.mAugmentTestActive)
	{
		for (std::size_t i = 0; i < 5; ++i)
			out.mZombieStats[i] = app.mAugmentTest.Effective(i);
		out.mOpeningSunPenalty = app.mAugmentTest.OpeningSunPenalty();
		out.mSupplyShortagePenalty = app.mAugmentTest.Effective(6);
		out.mGlobalDrBp = app.mAugmentTest.Effective(7);
		out.mExplosiveResistBp = app.mAugmentTest.Effective(8);
		rawActiveHexes = app.mAugmentTest.ActiveEnemyHexList();
		pc = app.mAugmentTest.BuildPersonalCorruption();
	}
	else if (app.IsRelayRoomMatch() && app.mRelay)
	{
		const auto& room = app.mRelay->GetRoom();
		if (targetMember)
		{
			pc = targetMember->personalCorruption;
			out.mOpeningSunPenalty = targetMember->openingSunPenalty;
			out.mSupplyShortagePenalty = targetMember->supplyShortagePenalty;
		}
		else
		{
			pc = room.SelfPersonalCorruption();
			out.mOpeningSunPenalty = room.SelfOpeningSunPenalty();
			out.mSupplyShortagePenalty = room.SelfSupplyShortagePenalty();
		}
		out.mZombieStats = {
			static_cast<int>(pc.hpBonusPct),
			static_cast<int>(pc.armorBonusPct),
			static_cast<int>(pc.speedBonusPct),
			static_cast<int>(pc.biteBonusPct),
			static_cast<int>(pc.elemResistPct)
		};
		out.mGlobalDrBp = static_cast<int>(pc.globalDrBp);
		out.mExplosiveResistBp = static_cast<int>(pc.explosiveResistBp);
		rawActiveHexes = room.activeEnemyHexes;
	}

	auto appendMech = [&](EnemyHex hex)
	{
		const auto idx = static_cast<std::size_t>(hex);
		// Exclude indices 0..4 (ThickHide..ElementalWard) — already unified into Caliber-A 5 numeric stats.
		if (idx < 5 || idx >= EnemyHexDefinitions.size())
			return;
		const auto& def = EnemyHexDefinitions[idx];
		for (const auto& existing : out.mActiveMechs)
		{
			if (existing.mId == def.id)
				return;
		}
		out.mActiveMechs.push_back({
			std::string(def.id),
			app.GetString(def.nameKey, def.name),
			app.GetString(def.descriptionKey, def.description),
			def.tier
		});
	};

	for (EnemyHex hex : rawActiveHexes)
		appendMech(hex);
	for (EnemyHex hex : ScoreTraits)
	{
		if (pc.HasPrismatic(hex))
			appendMech(hex);
	}
	return out;
}

void DrawDraftModalShell(Sexy::Graphics* g, const Box& panel, const Box& titleBox, std::string_view title, LawnApp* app)
{
	if (!g || panel.Empty())
		return;
	LawnApp* resolvedApp = app ? app : dynamic_cast<LawnApp*>(Sexy::gSexyAppBase);
	Sexy::GLImage* frameImg = TexCache().Get(resolvedApp, DraftTexId::PanelFrame);

	if (frameImg)
	{
		// Draw ONLY the alpha-contoured hand-painted slate/gold frame directly over the lawn (no dark outer rect!).
		DrawHandPaintedPanelFrame(g, frameImg, panel);
		if (!title.empty() && !titleBox.Empty())
		{
			// Clamp title strictly inside the flat inner gold face (avoiding left/right ornate scrollwork),
			// stepping down upright zh-CN-font size (18 -> 15 -> 14 -> 13) before ellipsis fallback.
			const int safeW = ComputePlaqueSafeTitleWidth(panel.w, titleBox.w);
			const Box safeBox{titleBox.x + (titleBox.w - safeW) / 2, titleBox.y, safeW, titleBox.h};
			Sexy::_Font* font = TitleFont();
			if (font->StringWidth(title) > safeW)
				font = ButtonFont();
			if (font->StringWidth(title) > safeW)
				font = StatPanelFont(14);
			if (font->StringWidth(title) > safeW)
				font = StatPanelFont(13);
			DrawEngravedPlaqueTitle(g, title, font, safeBox);
		}
		return;
	}

	// Pure-code slate-gold fallback when draft_panel_frame.png is unavailable.
	BattleHud::DrawBeveledRect(g, panel.x - 4, panel.y - 2, panel.w + 8, panel.h + 8, 2, Sexy::Color(0, 0, 0, 84));
	DrawClosedBeveledBox(g, panel, 2, C::DraftModalBg, C::DraftModalBorder, 2, true);
	DrawCornerTicks(g, {panel.x + 2, panel.y + 2, panel.w - 4, panel.h - 4}, 8, 2, C::DraftGoldAccent);

	if (!title.empty() && !titleBox.Empty())
	{
		Sexy::_Font* font = TitleFont();
		const int titleW = std::min(titleBox.w - 24, font->StringWidth(title));
		const int midY = titleBox.y + titleBox.h / 2;
		const int center = titleBox.x + titleBox.w / 2;
		const int ruleSpan = std::min(96, std::max(0, (titleBox.w - titleW) / 2 - 20));
		if (ruleSpan >= 14)
		{
			g->SetColor(Sexy::Color(C::DraftGoldAccent.mRed, C::DraftGoldAccent.mGreen, C::DraftGoldAccent.mBlue, 150));
			g->FillRect(center - titleW / 2 - 12 - ruleSpan, midY, ruleSpan, 1);
			g->FillRect(center + titleW / 2 + 12, midY, ruleSpan, 1);
			DrawMiniDiamond(g, center - titleW / 2 - 10, midY, 2, C::DraftGoldAccent);
			DrawMiniDiamond(g, center + titleW / 2 + 10, midY, 2, C::DraftGoldAccent);
		}
		DrawTextClipped(g, title, font, C::TextTitle, titleBox, DS_ALIGN_CENTER, true);
	}
}

void DrawPlantDraft(
	Sexy::Graphics* g,
	LawnApp& app,
	const PlantDraftViewModel& vm,
	int logicalWidth,
	int mouseX,
	int mouseY,
	const HitResult& pressed,
	double timeSec,
	bool stageInfoTooltipPinned)
{
	(void)timeSec;
	if (!g)
		return;
	const PlantDraftLayout layout = ComputePlantDraftLayout(logicalWidth, vm.mOptionCount);
	DrawDraftModalShell(g, layout.panel, layout.titleBox, vm.mTitle, &app);

	const HeaderDrawResult headerRes = DrawDraftHeaderBar(g, app, layout.infoBar, vm.mHeader, true);
	Sexy::GLImage* plantCardImg = TexCache().Get(&app, DraftTexId::PlantCardBg);
	Sexy::GLImage* normalBtnImg = TexCache().Get(&app, DraftTexId::BtnNormal);

	std::string hoveredDisabledReason;
	for (int i = 0; i < layout.optionCount; ++i)
	{
		const PlantSlotBoxes& b = layout.slots[static_cast<std::size_t>(i)];
		const PlantSlotUiState& slot = vm.mSlots[static_cast<std::size_t>(i)];
		const bool cardHovered = vm.mInteractive && b.card.Contains(mouseX, mouseY);
		const bool cardPressed = cardHovered && pressed.kind == HitKind::Card && pressed.index == i;
		const int liftY = (cardHovered && !cardPressed) ? -2 : (cardPressed ? 1 : 0);

		const Box cardRect{b.card.x, b.card.y + liftY, b.card.w, b.card.h};
		const Box artRect{b.artSlot.x, b.artSlot.y + liftY, b.artSlot.w, b.artSlot.h};
		const Box nameRect{b.nameBox.x, b.nameBox.y + liftY, b.nameBox.w, b.nameBox.h};
		const Box pillsRect{b.pillsRow.x, b.pillsRow.y + liftY, b.pillsRow.w, b.pillsRow.h};
		const Box descRect{b.descBox.x, b.descBox.y + liftY, b.descBox.w, b.descBox.h};

		// 1. Hand-painted stereo slate plant card (or pure-code fallback)
		if (plantCardImg)
		{
			Sexy::Graphics cg(*g);
			cg.SetLinearBlend(true);
			if (cardPressed)
			{
				cg.SetColorizeImages(true);
				cg.SetColor(Sexy::Color(225, 230, 240, 255));
			}
			cg.DrawImage(plantCardImg, Sexy::Rect(cardRect.x, cardRect.y, cardRect.w, cardRect.h),
				Sexy::Rect(0, 0, plantCardImg->mWidth, plantCardImg->mHeight));

			// Soft additive warm-gold hover highlight (no harsh 1px outline box!)
			if (cardHovered && !cardPressed)
			{
				Sexy::Graphics hg(*g);
				hg.SetLinearBlend(true);
				hg.SetDrawMode(Sexy::Graphics::DRAWMODE_ADDITIVE);
				hg.SetColorizeImages(true);
				hg.SetColor(Sexy::Color(245, 215, 110, 52));
				hg.DrawImage(plantCardImg, Sexy::Rect(cardRect.x, cardRect.y, cardRect.w, cardRect.h),
					Sexy::Rect(0, 0, plantCardImg->mWidth, plantCardImg->mHeight));
			}
		}
		else
		{
			const Sexy::Color cardBg = cardPressed ? Sexy::Color(34, 44, 62, 250)
				: cardHovered ? C::DraftCardHoverBg : C::CardBg;
			const Sexy::Color cardBorder = cardHovered ? C::GoldBorder : C::CardBorder;
			DrawClosedBeveledBox(g, cardRect, 2, cardBg, cardBorder, cardHovered ? 2 : 1, false);
			DrawClosedBeveledBox(g, artRect, 2, C::DraftTroughBg, C::PanelBorder, 1, true);
		}

		// 2. Plant packet art centered inside top recess with 6-8px breathing padding
		// Preserves vanilla / purple / ext_plants.pak 2x independent card rendering in 1x logical rect!
		if (slot.mSeedType >= 0 && slot.mSeedType < NUM_SEED_TYPES)
		{
			const auto seed = static_cast<SeedType>(slot.mSeedType);
			constexpr int pad = 7;
			const float maxW = static_cast<float>(std::max(24, artRect.w - pad * 2));
			const float maxH = static_cast<float>(std::max(30, artRect.h - pad * 2));
			const float packetScale = std::min(maxW / static_cast<float>(SEED_PACKET_WIDTH),
				maxH / static_cast<float>(SEED_PACKET_HEIGHT));
			const float drawW = static_cast<float>(SEED_PACKET_WIDTH) * packetScale;
			const float drawH = static_cast<float>(SEED_PACKET_HEIGHT) * packetScale;
			const float px = static_cast<float>(artRect.x) + (static_cast<float>(artRect.w) - drawW) * 0.5f;
			const float py = static_cast<float>(artRect.y) + (static_cast<float>(artRect.h) - drawH) * 0.5f;
			Sexy::Graphics pktG(*g);
			pktG.SetLinearBlend(true);
			pktG.ClipRect(artRect.x + 2, artRect.y + 2, std::max(1, artRect.w - 4), std::max(1, artRect.h - 4));
			pktG.SetScale(packetScale, packetScale, px, py);
			DrawSeedPacket(&pktG, px, py, seed, SEED_NONE, 0.0f, 255, seed != SEED_IMITATER, false);
		}

		// 3. Plant name centered inside the middle horizontal stone bar (adaptive font size for long names)
		{
			Sexy::_Font* nameFont = CardTitleFont();
			if (nameFont->StringWidth(slot.mDisplayName) > nameRect.w - 4)
				nameFont = BodyFont();
			if (nameFont->StringWidth(slot.mDisplayName) > nameRect.w - 4)
				nameFont = SmallBoldFont();
			DrawTextClipped(g, slot.mDisplayName, nameFont, C::TextPrimary, nameRect, DS_ALIGN_CENTER, true);
		}

		// 4. Lower recess upper row: 2 compact pills [Sun Cost] [Cooldown]
		{
			Sexy::_Font* pillFont = SmallBoldFont();
			constexpr int pillGap = 5;
			const int maxEach = (pillsRect.w - pillGap) / 2;
			const int sunW = std::clamp(pillFont->StringWidth(slot.mSunCostLabel) + 12, 48, maxEach);
			const int cdW = std::clamp(pillFont->StringWidth(slot.mCooldownLabel) + 12, 46, maxEach);
			const int totalW = sunW + pillGap + cdW;
			const int startX = pillsRect.x + (pillsRect.w - totalW) / 2;
			const Box sunPill{startX, pillsRect.y, sunW, pillsRect.h};
			const Box cdPill{startX + sunW + pillGap, pillsRect.y, cdW, pillsRect.h};

			DrawClosedBeveledBox(g, sunPill, 2, Sexy::Color(36, 40, 46, 230), Sexy::Color(156, 132, 68, 220), 1, false);
			DrawTextClipped(g, slot.mSunCostLabel, pillFont, C::TextSun,
				{sunPill.x + 3, sunPill.y, sunPill.w - 6, sunPill.h}, DS_ALIGN_CENTER, false);

			DrawClosedBeveledBox(g, cdPill, 2, C::StatusPillBg, C::StatusPillBorder, 1, false);
			DrawTextClipped(g, slot.mCooldownLabel, pillFont, C::TextSecondary,
				{cdPill.x + 3, cdPill.y, cdPill.w - 6, cdPill.h}, DS_ALIGN_CENTER, false);
		}

		// 5. Lower recess body: 0-star core mechanic summary ONLY (strict ClipRect, zero 1-3 star preview!)
		if (!plantCardImg)
			DrawClosedBeveledBox(g, descRect, 2, Sexy::Color(18, 24, 36, 220), Sexy::Color(60, 74, 98, 200), 1, true);
		const Box innerDesc{descRect.x + 4, descRect.y + 1, std::max(1, descRect.w - 8), std::max(1, descRect.h - 2)};
		DrawAdaptiveWrappedText(g, slot.mSummaryDesc, C::MutedLightText, innerDesc, DS_ALIGN_CENTER, true);

		// Co-op P1/P2 vote badges if active
		if (vm.mShowCoopVotes)
		{
			CoopHudView::DrawDraftVotes(app, g, Sexy::Rect(cardRect.x, cardRect.y, cardRect.w, cardRect.h), i,
				vm.mCoopVotes[0], vm.mCoopVotes[1]);
		}

		// 6. Independent hand-painted refresh button (btn_refresh_normal.png, NO 1px yellow box!)
		if (slot.mRefresh.mVisible)
		{
			const bool btnHovered = b.refreshBtn.Contains(mouseX, mouseY);
			const bool btnEnabled = vm.mInteractive && slot.mRefresh.mEnabled;
			const bool btnPressed = btnEnabled && btnHovered && pressed.kind == HitKind::Refresh && pressed.index == i;
			if (!DrawHandPaintedButtonImage(g, normalBtnImg, b.refreshBtn, btnPressed, btnEnabled && btnHovered, btnEnabled))
				DrawNativeStoneButtonFrame(g, b.refreshBtn, btnPressed, btnEnabled && btnHovered, btnEnabled);
			DrawRefreshButtonContent(g, app, b.refreshBtn, slot.mRefresh, btnPressed);

			if (btnHovered && !btnEnabled)
				hoveredDisabledReason = DisabledRefreshReason(app, slot.mRefresh);

			// Option A inherited price micro-pill when Score mode sunCost > 5
			if (slot.mRefresh.mShowInheritedPriceTag)
			{
				const std::string inheritText = app.GetString("RELAY_DRAFT_REFRESH_INHERITED", "Slot Kept");
				DrawClosedBeveledBox(g, b.inheritedTag, 2, C::InheritPillBg, C::InheritPillBorder, 1, false);
				DrawTextClipped(g, inheritText, MicroBoldFont(), C::InheritPillText,
					{b.inheritedTag.x + 3, b.inheritedTag.y, b.inheritedTag.w - 6, b.inheritedTag.h},
					DS_ALIGN_CENTER, false);
			}
		}
	}

	// Bottom notice / observer footer caption
	const std::string& bottomMsg = !hoveredDisabledReason.empty() ? hoveredDisabledReason
		: !vm.mStatusNotice.empty() ? vm.mStatusNotice : vm.mFooterCaption;
	if (!bottomMsg.empty())
	{
		const Sexy::Color msgCol = (!hoveredDisabledReason.empty() || vm.mNoticeIsError) ? C::TextCoral : C::MutedLightText;
		DrawTextClipped(g, bottomMsg, SmallFont(), msgCol, layout.noticeBox, DS_ALIGN_CENTER, false);
	}

	// Upright zh-CN-font Co-op countdown below modal if active
	if (vm.mShowCoopCountdown)
	{
		DrawDraftCountdownCapsule(g, logicalWidth / 2, layout.coopCountdownY,
			vm.mCoopCountdownSeconds, vm.mCoopCountdownRatio, vm.mCoopCountdownLabel);
	}

	// Full stage info tooltip on hover or touch tap when truncated
	if (headerRes.stageInfoTruncated && !headerRes.centerPillBox.Empty() &&
		(stageInfoTooltipPinned || headerRes.centerPillBox.Contains(mouseX, mouseY)))
	{
		DrawFloatingTooltip(g, headerRes.centerPillBox, vm.mHeader.mStageInfoText, logicalWidth);
	}
}

void DrawHudArt(Sexy::Graphics* g, LawnApp& app, HudArt art, const Sexy::Rect& rect,
	bool pressed, bool hovered, bool enabled)
{
	constexpr DraftTexId textures[] = {DraftTexId::Dock, DraftTexId::Capsule, DraftTexId::Crest,
		DraftTexId::Panel, DraftTexId::Medallion, DraftTexId::Tab, DraftTexId::BtnPact};
	const Box box{rect.mX, rect.mY, rect.mWidth, rect.mHeight};
	auto* image = TexCache().Get(&app, textures[static_cast<std::size_t>(art)]);
	if (DrawHandPaintedButtonImage(g, image, box, pressed, hovered, enabled))
		return;
	if (art == HudArt::Tab)
		RelaySlateUi::DrawClosedBeveledBox(g, box, 5, Sexy::Color(68, 66, 84),
			Sexy::Color(131, 131, 154), 2, true);
	else
		RelaySlateUi::DrawSecondaryPanel(g, box, hovered || art == HudArt::Crest);
}

void DrawHandPaintedPrimaryButton(
	Sexy::Graphics* g,
	LawnApp& app,
	const Box& box,
	std::string_view label,
	bool pressed,
	bool hovered,
	bool enabled,
	const Sexy::Color& textColor)
{
	if (!g || box.Empty())
		return;
	Sexy::GLImage* normalBtnImg = TexCache().Get(&app, DraftTexId::BtnNormal);
	if (!DrawHandPaintedButtonImage(g, normalBtnImg, box, pressed, hovered, enabled))
		DrawNativeStoneButtonFrame(g, box, pressed, hovered, enabled);
	const int yOff = (pressed && enabled) ? 1 : 0;
	const Sexy::Color col = enabled ? textColor : C::DisabledText;
	DrawTextClipped(g, label, ButtonFont(), col,
		{box.x + 10, box.y + yOff, std::max(1, box.w - 20), box.h}, DS_ALIGN_CENTER, enabled);
}

void DrawHexCardVfx(
	Sexy::Graphics* g,
	LawnApp& app,
	const HexSlotBoxes& boxes,
	const HexSlotUiState& slot,
	bool hovered,
	bool pressed,
	double timeSec,
	int slotIndex,
	bool lowFxMode)
{
	if (!g || boxes.card.Empty())
		return;
	const int liftY = (hovered && !pressed) ? -2 : (pressed ? 1 : 0);
	const Box card{boxes.card.x, boxes.card.y + liftY, boxes.card.w, boxes.card.h};
	const int tier = std::clamp(slot.mTier, 1, 3);
	const bool isAmp = (slot.mFrameState == HexSlotFrameState::AmplifiedLocked);
	const bool isPact = (slot.mFrameState == HexSlotFrameState::PactLocked);
	const bool isPrismaticSkin = (!isAmp && !isPact && tier >= 3);
	Sexy::GLImage* sparkleImg = TexCache().Get(&app, DraftTexId::FxStarSparkle);

	CardVfxPreset cardPreset = CardVfxPreset::None;
	int targetAmbient = 0;
	if (isAmp)
	{
		cardPreset = CardVfxPreset::Amplified;
		targetAmbient = 14;
	}
	else if (isPact)
	{
		cardPreset = CardVfxPreset::Pact;
		targetAmbient = 14;
	}
	else if (isPrismaticSkin)
	{
		cardPreset = CardVfxPreset::Prismatic;
		targetAmbient = 14;
	}

	const std::size_t idx = static_cast<std::size_t>(std::clamp(slotIndex, 0, 2));
	auto& vfx = VfxState();
	vfx.EnsureInit();
	const bool burstNow = (slot.mJustPromotedTimer > 0.0f || slot.mJustPurifiedTimer > 0.0f);
	if (burstNow && !vfx.mPrevBurstActive[idx])
	{
		vfx.mCardEmitters[idx].TriggerBurst(card, 20);
	}
	vfx.mPrevBurstActive[idx] = burstNow;

	const float cardDt = vfx.StepCardDelta(idx, timeSec);
	vfx.mCardEmitters[idx].Update(cardDt, card, targetAmbient, lowFxMode);

	// A. 4-Corner Crystal Breathing Sparkles on Prismatic Cards (unclipped on outer Graphics)
	if (isPrismaticSkin)
	{
		DrawPrismaticCornerSparkles(g, sparkleImg, card, timeSec, lowFxMode);
	}

	// B & C. Perimeter-Band Drifting Stardust & Promotion/Purification Burst (unclipped!)
	if (cardPreset != CardVfxPreset::None)
	{
		DrawEmitterParticles(g, sparkleImg, vfx.mCardEmitters[idx], cardPreset, 1.0f);
	}
	else if (vfx.mCardEmitters[idx].ActiveBurstCount() > 0)
	{
		DrawEmitterParticles(g, sparkleImg, vfx.mCardEmitters[idx], CardVfxPreset::Amplified, 1.0f);
	}

	// One-shot transition flashes (0.45s purification flash / 0.50s promotion flash)
	if (slot.mJustPurifiedTimer > 0.0f)
	{
		const float k = std::clamp(slot.mJustPurifiedTimer / 0.45f, 0.0f, 1.0f);
		Sexy::Graphics flashG(*g);
		flashG.SetDrawMode(Sexy::Graphics::DRAWMODE_ADDITIVE);
		BattleHud::DrawBeveledRect(&flashG, card.x + 2, card.y + 2, card.w - 4, card.h - 4, 2,
			Sexy::Color(C::AmplifyCyan.mRed, C::AmplifyCyan.mGreen, C::AmplifyCyan.mBlue, static_cast<int>(std::lround(140.0f * k))));
	}
	if (slot.mJustPromotedTimer > 0.0f)
	{
		const float k = std::clamp(slot.mJustPromotedTimer / 0.50f, 0.0f, 1.0f);
		const Sexy::Color burstCol = isPact ? C::PactCrimson : C::TextTitle;
		Sexy::Graphics flashG(*g);
		flashG.SetDrawMode(Sexy::Graphics::DRAWMODE_ADDITIVE);
		BattleHud::DrawBeveledRect(&flashG, card.x + 2, card.y + 2, card.w - 4, card.h - 4, 2,
			Sexy::Color(burstCol.mRed, burstCol.mGreen, burstCol.mBlue, static_cast<int>(std::lround(120.0f * k))));
	}
}

void DrawHexCard(
	Sexy::Graphics* g,
	LawnApp& app,
	const HexSlotBoxes& boxes,
	const HexSlotUiState& slot,
	bool hovered,
	bool pressed,
	double timeSec,
	int slotIndex,
	bool lowFxMode,
	bool drawVfx)
{
	if (!g || boxes.card.Empty())
		return;
	const int liftY = (hovered && !pressed) ? -2 : (pressed ? 1 : 0);
	const Box card{boxes.card.x, boxes.card.y + liftY, boxes.card.w, boxes.card.h};
	const int tier = std::clamp(slot.mTier, 1, 3);
	const Sexy::Color tierCol = TierBorderColor(tier, timeSec);
	const bool isAmp = (slot.mFrameState == HexSlotFrameState::AmplifiedLocked);
	const bool isPact = (slot.mFrameState == HexSlotFrameState::PactLocked);
	const bool isPrismaticSkin = (!isAmp && !isPact && tier >= 3);

	DraftTexId cardTexId = DraftTexId::HexSilver;
	if (isAmp)
		cardTexId = DraftTexId::HexAmplified;
	else if (isPact)
		cardTexId = DraftTexId::HexPact;
	else if (tier >= 3)
		cardTexId = DraftTexId::HexPrismatic;
	else if (tier == 2)
		cardTexId = DraftTexId::HexGold;

	Sexy::GLImage* cardImg = TexCache().Get(&app, cardTexId);
	Sexy::GLImage* trayImg = TexCache().Get(&app, DraftTexId::HexPollutionTray);
	Sexy::GLImage* sparkleImg = TexCache().Get(&app, DraftTexId::FxStarSparkle);

	// Resolve measured inner reading rect & top plaque rect per skin (or fallback boxes).
	Box innerRead = {boxes.innerBody.x, boxes.innerBody.y + liftY, boxes.innerBody.w, boxes.innerBody.h};
	Box plaqueRect = {boxes.promoBanner.x, boxes.promoBanner.y + liftY, boxes.promoBanner.w, boxes.promoBanner.h};
	if (cardImg)
	{
		if (isAmp)
		{
			plaqueRect = NormalizedSubBox(card, 0.25f, 0.062f, 0.75f, 0.118f);
			innerRead = NormalizedSubBox(card, 0.115f, 0.165f, 0.885f, 0.915f);
		}
		else if (isPact)
		{
			plaqueRect = NormalizedSubBox(card, 0.20f, 0.114f, 0.80f, 0.194f);
			innerRead = NormalizedSubBox(card, 0.135f, 0.228f, 0.865f, 0.896f);
		}
		else if (isPrismaticSkin)
		{
			innerRead = NormalizedSubBox(card, 0.145f, 0.105f, 0.855f, 0.895f);
		}
		else
		{
			// Silver & Gold skins
			innerRead = NormalizedSubBox(card, 0.105f, 0.085f, 0.895f, 0.915f);
		}
	}

	// =========================================================================
	// LAYER 1: Hand-Painted Card Frame PNG (or pure-code fallback)
	// =========================================================================
	if (isPact)
	{
		// Soft 1.4s heartbeat additive outer crimson-purple pulse rim
		const float pulse = TriangleWave(timeSec, 1.4);
		const Sexy::Color pulseCol = LerpColor(C::PactCrimson, C::PactPurple, pulse,
			static_cast<int>(std::lround((0.20f + 0.26f * pulse) * 255.0f)));
		Sexy::Graphics addG(*g);
		addG.SetDrawMode(Sexy::Graphics::DRAWMODE_ADDITIVE);
		BattleHud::DrawBeveledOutline(&addG, card.x - 2, card.y - 2, card.w + 4, card.h + 4, 2, pulseCol);
	}
	else if (isAmp && !cardImg)
	{
		const float wave = TriangleWave(timeSec, 1.8);
		const int alpha = static_cast<int>(std::lround((0.35f + 0.35f * wave) * 255.0f));
		Sexy::Graphics addG(*g);
		addG.SetDrawMode(Sexy::Graphics::DRAWMODE_ADDITIVE);
		BattleHud::DrawBeveledOutline(&addG, card.x - 2, card.y - 2, card.w + 4, card.h + 4, 2,
			Sexy::Color(C::AmplifyCyan.mRed, C::AmplifyCyan.mGreen, C::AmplifyCyan.mBlue, alpha));
	}

	if (cardImg)
	{
		Sexy::Graphics cg(*g);
		cg.SetLinearBlend(true);
		if (pressed)
		{
			cg.SetColorizeImages(true);
			cg.SetColor(Sexy::Color(225, 230, 240, 255));
		}
		cg.DrawImage(cardImg, Sexy::Rect(card.x, card.y, card.w, card.h),
			Sexy::Rect(0, 0, cardImg->mWidth, cardImg->mHeight));

		// Soft additive hover edge glow (no harsh 1px box)
		if (hovered && !pressed)
		{
			Sexy::Graphics hg(*g);
			hg.SetLinearBlend(true);
			hg.SetDrawMode(Sexy::Graphics::DRAWMODE_ADDITIVE);
			hg.SetColorizeImages(true);
			const Sexy::Color glowTint = isPact ? Sexy::Color(255, 110, 165, 48)
				: isAmp ? Sexy::Color(135, 240, 255, 48)
				: Sexy::Color(245, 215, 110, 48);
			hg.SetColor(glowTint);
			hg.DrawImage(cardImg, Sexy::Rect(card.x, card.y, card.w, card.h),
				Sexy::Rect(0, 0, cardImg->mWidth, cardImg->mHeight));
		}
	}
	else
	{
		const Sexy::Color cardBg = pressed ? Sexy::Color(34, 44, 62, 250)
			: hovered ? C::DraftCardHoverBg : C::CardBg;
		if (tier >= 3 && (slot.mFrameState == HexSlotFrameState::CleanNormal || slot.mFrameState == HexSlotFrameState::PollutedNormal))
		{
			BattleHud::DrawBeveledRect(g, card.x + 1, card.y + 1, card.w - 2, card.h - 2, 2, cardBg);
			DrawPrismaticBeveledBorder(g, card, hovered ? 2 : 1, timeSec, 255);
		}
		else
		{
			const Sexy::Color borderCol = isAmp ? C::TextTitle
				: isPact ? C::PactBorder
				: hovered ? C::GoldBorder : tierCol;
			DrawClosedBeveledBox(g, card, 2, cardBg, borderCol, (hovered || slot.IsLockedBase()) ? 2 : 1, false);
		}
	}

	// =========================================================================
	// LAYER 2 (STRICTLY UNDER TEXT): Inner ClipRect 45-degree feathered sweep
	// =========================================================================
	if (isPrismaticSkin)
	{
		// Every 3.8s, 0.75s tri-color sweep, additive alpha capped at ~14% (36/255) so body text stays razor-sharp.
		DrawInnerDiagonalSweep(g, innerRead, timeSec, 3.8, 0.75, true, Sexy::Color(255, 255, 255, 36));
	}
	else if (isAmp)
	{
		// Every 4.5s, 0.65s cyan-gold purifying sweep, additive alpha capped at ~12% (32/255).
		DrawInnerDiagonalSweep(g, innerRead, timeSec, 4.5, 0.65, false,
			Sexy::Color(C::AmplifyCyan.mRed, C::AmplifyCyan.mGreen, C::AmplifyCyan.mBlue, 32));
	}

	// =========================================================================
	// LAYER 3: Top Promotion Plaque Text + Body Content + Pollution Tray
	// =========================================================================
	if (isAmp)
	{
		const bool tier2 = (slot.mPromotionSteps >= 2 || tier >= 3);
		const std::string bannerText = tier2
			? app.GetString("RELAY_DRAFT_HEX_AMPLIFY_BANNER_2", "2x Amplified · Prismatic Pure")
			: app.GetString("RELAY_DRAFT_HEX_AMPLIFY_BANNER_1", "Amplified · Locked Pure");
		if (cardImg)
		{
			DrawIconTextCentered(g, plaqueRect, bannerText, MicroBoldFont(), C::AmplifyText,
				1, tier2 ? 2 : 1, C::TextTitle, true);
		}
		else
		{
			DrawIconPill(g, plaqueRect, C::AmplifyPillBg, C::AmplifyCyan,
				bannerText, SmallBoldFont(), C::AmplifyText, 1, tier2 ? 2 : 1, C::TextTitle);
		}
	}
	else if (isPact)
	{
		const bool tier2 = (slot.mPromotionSteps >= 2 || tier >= 3);
		const std::string bannerText = tier2
			? app.GetString("RELAY_DRAFT_HEX_PACT_BANNER_2", "2x Pact · Prismatic Polluted")
			: app.GetString("RELAY_DRAFT_HEX_PACT_BANNER_1", "Pact · Synced Pollution");
		if (cardImg)
		{
			DrawIconTextCentered(g, plaqueRect, bannerText, MicroBoldFont(), C::PactText,
				2, tier2 ? 2 : 1, C::PactCrimson, true);
		}
		else
		{
			DrawIconPill(g, plaqueRect, C::PactPillBg, C::PactCrimson,
				bannerText, SmallBoldFont(), C::PactText, 2, tier2 ? 2 : 1, C::PactCrimson);
		}
	}

	const std::string tierStr = TierLabel(app, tier);

	if (!slot.UsesSplitCompartment())
	{
		// ---------------------------------------------------------------------
		// Clean / Amplified Single Compartment: Golden 46% Visual Centering!
		// Fixes Round 1 Defect 2 (no more content pinned to top with 60% void below).
		// ---------------------------------------------------------------------
		Sexy::Graphics bodyG(*g);
		bodyG.PushState();
		bodyG.ClipRect(innerRead.x, innerRead.y, innerRead.w, innerRead.h);

		constexpr int pillH = 20;
		constexpr int gapAfterPill = 10;
		constexpr int gapAfterTitle = 8;
		constexpr int dividerH = 2;
		constexpr int gapAfterDivider = 12;

		// Measure title height (1 or 2 lines) with 8px horizontal inset
		const int titleMaxW = std::max(1, innerRead.w - 16);
		Sexy::_Font* titleFont = CardTitleFont();
		auto titleLines = WrapTextForFont(slot.mDisplayTitle, titleFont, titleMaxW);
		if (titleLines.size() > 2)
		{
			titleFont = BodyFont();
			titleLines = WrapTextForFont(slot.mDisplayTitle, titleFont, titleMaxW);
		}
		if (titleLines.size() > 2)
		{
			titleFont = SmallBoldFont();
			titleLines = WrapTextForFont(slot.mDisplayTitle, titleFont, titleMaxW);
		}
		const int titleLineH = std::max(titleFont->GetAscent() + 2, titleFont->GetLineSpacing() - 1);
		const int titleH = std::max(20, static_cast<int>(std::min<std::size_t>(titleLines.size(), 2)) * titleLineH);

		// Measure positive description height with adaptive fit inside remaining height
		const int fixedOverhead = pillH + gapAfterPill + titleH + gapAfterTitle + dividerH + gapAfterDivider + 12;
		const int maxDescH = std::max(44, innerRead.h - fixedOverhead);
		const int descW = std::max(1, innerRead.w - 6);
		const MeasuredWrapResult descM = MeasureAdaptiveWrappedText(slot.mPositiveDesc, descW, maxDescH);
		const int descH = std::min(maxDescH, std::max(16, descM.totalH));

		const int totalBlockH = pillH + gapAfterPill + titleH + gapAfterTitle + dividerH + gapAfterDivider + descH;
		int curY = ComputeCleanHexContentStartY(innerRead.y, innerRead.h, totalBlockH, 6);

		// 1. Quality Tier Pill
		const int pillW = std::clamp(SmallBoldFont()->StringWidth(tierStr) + 18, 48, innerRead.w - 16);
		const Box pillBox{innerRead.x + (innerRead.w - pillW) / 2, curY, pillW, pillH};
		DrawClosedBeveledBox(&bodyG, pillBox, 2, C::DraftTroughBg, tierCol, 1, false);
		DrawTextClipped(&bodyG, tierStr, SmallBoldFont(), tierCol,
			{pillBox.x + 4, pillBox.y, pillBox.w - 8, pillBox.h}, DS_ALIGN_CENTER, false);
		curY += pillH + gapAfterPill;

		// 2. Hex Name (8px horizontal inset so brackets never touch gold frame)
		const Box titleBox{innerRead.x + 8, curY, titleMaxW, titleH};
		if (titleLines.size() <= 1)
			DrawTextClipped(&bodyG, slot.mDisplayTitle, titleFont, C::TextPrimary, titleBox, DS_ALIGN_CENTER, true);
		else
			DrawWrappedTextClipped(&bodyG, slot.mDisplayTitle, titleFont, C::TextPrimary, titleBox, DS_ALIGN_CENTER, -1, true, true);
		curY += titleH + gapAfterTitle;

		// 3. Delicate decorative divider with center diamond accent
		{
			const int divW = std::max(24, innerRead.w * 64 / 100);
			const int divX = innerRead.x + (innerRead.w - divW) / 2;
			const int midX = innerRead.x + innerRead.w / 2;
			const Sexy::Color ruleCol(tierCol.mRed, tierCol.mGreen, tierCol.mBlue, 130);
			bodyG.SetColor(ruleCol);
			bodyG.FillRect(divX, curY, std::max(1, (divW - 10) / 2), 1);
			bodyG.FillRect(midX + 5, curY, std::max(1, (divW - 10) / 2), 1);
			DrawMiniDiamond(&bodyG, midX, curY, 2, tierCol);
		}
		curY += dividerH + gapAfterDivider;

		// 4. Positive Description (clipped cleanly, kinsoku wrapping)
		const Box descBox{innerRead.x + 3, curY, descW, std::max(16, innerRead.Bottom() - curY - 4)};
		if (descM.font)
		{
			DrawWrappedTextClipped(&bodyG, slot.mPositiveDesc, descM.font, C::MutedLightText,
				descBox, DS_ALIGN_CENTER, descM.spacingDelta, false, false);
		}

		bodyG.PopState();
	}
	else
	{
		// ---------------------------------------------------------------------
		// PollutedNormal / PactLocked: 58% Positive Upper Zone + 40% Etched Pollution Tray
		// ---------------------------------------------------------------------
		const int posH = innerRead.h * 58 / 100;
		const int polY = innerRead.y + posH + 3;
		const int polH = std::max(64, innerRead.Bottom() - polY);
		const Box posZone{innerRead.x, innerRead.y, innerRead.w, posH};
		const Box polZone{innerRead.x - 4, polY, innerRead.w + 8, polH};

		// Upper Positive Compartment (strict ClipRect, vertically balanced)
		{
			Sexy::Graphics posG(*g);
			posG.PushState();
			posG.ClipRect(posZone.x, posZone.y, posZone.w, posZone.h);

			constexpr int pillH = 18;
			const int pillW = std::clamp(SmallBoldFont()->StringWidth(tierStr) + 16, 46, posZone.w - 12);
			const Box pillBox{posZone.x + (posZone.w - pillW) / 2, posZone.y + 2, pillW, pillH};
			DrawClosedBeveledBox(&posG, pillBox, 2, C::DraftTroughBg, tierCol, 1, false);
			DrawTextClipped(&posG, tierStr, SmallBoldFont(), tierCol,
				{pillBox.x + 4, pillBox.y, pillBox.w - 8, pillBox.h}, DS_ALIGN_CENTER, false);

			const int posTitleMaxW = std::max(1, posZone.w - 16);
			Sexy::_Font* titleFont = CardTitleFont();
			if (titleFont->StringWidth(slot.mDisplayTitle) > posTitleMaxW)
				titleFont = BodyFont();
			if (titleFont->StringWidth(slot.mDisplayTitle) > posTitleMaxW)
				titleFont = SmallBoldFont();
			const Box titleBox{posZone.x + 8, pillBox.Bottom() + 3, posTitleMaxW, 22};
			DrawTextClipped(&posG, slot.mDisplayTitle, titleFont, C::TextPrimary, titleBox, DS_ALIGN_CENTER, true);

			const Box posDescBox{posZone.x + 3, titleBox.Bottom() + 3,
				std::max(1, posZone.w - 6), std::max(28, posZone.Bottom() - (titleBox.Bottom() + 5))};
			DrawAdaptiveWrappedText(&posG, slot.mPositiveDesc, C::MutedLightText, posDescBox, DS_ALIGN_CENTER, true);
			posG.PopState();
		}

		// Lower Etched Pollution Tray (hex_pollution_tray.png or pure-code dark crimson trough fallback)
		const int polTier = slot.mPollutionTier > 0 ? slot.mPollutionTier : tier;
		const std::string polLabel = PollutionPillLabel(app, polTier, isPact);
		if (trayImg)
		{
			Sexy::Graphics tg(*g);
			tg.SetLinearBlend(true);
			tg.DrawImage(trayImg, Sexy::Rect(polZone.x, polZone.y, polZone.w, polZone.h),
				Sexy::Rect(0, 0, trayImg->mWidth, trayImg->mHeight));

			// Subtle crimson rim accent when PactLocked
			if (isPact)
			{
				Sexy::Graphics pg(*g);
				pg.SetDrawMode(Sexy::Graphics::DRAWMODE_ADDITIVE);
				BattleHud::DrawBeveledOutline(&pg, polZone.x + 2, polZone.y + polZone.h * 18 / 100,
					std::max(1, polZone.w - 4), std::max(1, polZone.h * 78 / 100), 2,
					Sexy::Color(C::PactCrimson.mRed, C::PactCrimson.mGreen, C::PactCrimson.mBlue, 95));
			}

			// Top centered protruding tab label (measured x=[0.28..0.72], y=[0.04..0.18])
			const Box tabBox = NormalizedSubBox(polZone, isPact ? 0.04f : 0.24f, 0.03f, isPact ? 0.96f : 0.76f, 0.19f);
			Sexy::_Font* tabFont = MicroBoldFont();
			DrawTextClipped(g, polLabel, tabFont, isPact ? C::PactText : C::TextCoral, tabBox, DS_ALIGN_CENTER, true);

			// Dark crimson etched floor (measured x=[0.09..0.91], y=[0.23..0.86])
			Box floorBox = NormalizedSubBox(polZone, 0.09f, 0.23f, 0.91f, 0.87f);
			Sexy::Graphics polG(*g);
			polG.PushState();
			polG.ClipRect(floorBox.x, floorBox.y, floorBox.w, floorBox.h);
			if (slot.ShowsTransmutationPollutionLockHint())
			{
				const Box hintBox{floorBox.x, floorBox.Bottom() - 13, floorBox.w, 13};
				floorBox.h = std::max(22, floorBox.h - 14);
				const std::string lockHint = app.GetString("RELAY_DRAFT_HEX_POLLUTION_TRANSMUTE_ONLY", "Only this pollution applies");
				DrawTextClipped(&polG, lockHint, MicroBoldFont(), C::PactTransmuteHint, hintBox, DS_ALIGN_CENTER, false);
			}
			DrawAdaptiveWrappedText(&polG, slot.mPollutionText, C::PollutionText, floorBox, DS_ALIGN_CENTER, true);
			polG.PopState();
		}
		else
		{
			// Pure-code fallback for pollution compartment
			g->SetColor(isPact ? C::PactBorder : C::PollutionDivider);
			g->FillRect(innerRead.x + 2, posZone.Bottom() + 1, std::max(1, innerRead.w - 4), 2);
			DrawClosedBeveledBox(g, polZone, 2, C::PollutionBg, isPact ? C::PactCrimson : C::PollutionBorder, isPact ? 2 : 1, true);
			Sexy::Graphics polG(*g);
			polG.PushState();
			polG.ClipRect(polZone.x + 2, polZone.y + 2, std::max(1, polZone.w - 4), std::max(1, polZone.h - 4));
			const int polPillW = std::clamp(SmallBoldFont()->StringWidth(polLabel) + 14, 62, polZone.w - 12);
			const Box polPillBox{polZone.x + (polZone.w - polPillW) / 2, polZone.y + 4, polPillW, 17};
			DrawClosedBeveledBox(&polG, polPillBox, 2, Sexy::Color(60, 22, 38, 245),
				isPact ? C::PactCrimson : TierBorderColor(polTier, timeSec), 1, false);
			DrawTextClipped(&polG, polLabel, SmallBoldFont(), isPact ? C::PactText : C::TextCoral,
				{polPillBox.x + 4, polPillBox.y, polPillBox.w - 8, polPillBox.h}, DS_ALIGN_CENTER, false);
			Box polDescBox{polZone.x + 6, polPillBox.Bottom() + 3, std::max(1, polZone.w - 12),
				std::max(24, polZone.Bottom() - polPillBox.Bottom() - 6)};
			if (slot.ShowsTransmutationPollutionLockHint())
			{
				const Box hintBox{polDescBox.x, polZone.Bottom() - 15, polDescBox.w, 14};
				polDescBox.h = std::max(20, hintBox.y - polDescBox.y - 1);
				const std::string lockHint = app.GetString("RELAY_DRAFT_HEX_POLLUTION_TRANSMUTE_ONLY", "Only this pollution applies");
				DrawTextClipped(&polG, lockHint, SmallFont(), C::PactTransmuteHint, hintBox, DS_ALIGN_CENTER, false);
			}
			DrawAdaptiveWrappedText(&polG, slot.mPollutionText, C::PollutionText, polDescBox, DS_ALIGN_CENTER, true);
			polG.PopState();
		}
	}

	// =========================================================================
	// LAYER 4 (OPTIONAL INLINE): Delegated to DrawHexCardVfx when drawVfx == true.
	// Multi-card and Transmutation callers pass drawVfx == false and invoke
	// DrawHexCardVfx on the outer unclipped Graphics* after exiting any ClipRect.
	// =========================================================================
	if (drawVfx)
	{
		DrawHexCardVfx(g, app, boxes, slot, hovered, pressed, timeSec, slotIndex, lowFxMode);
	}
}

void DrawHexDraft(
	Sexy::Graphics* g,
	LawnApp& app,
	const HexDraftViewModel& vm,
	int logicalWidth,
	int mouseX,
	int mouseY,
	const HitResult& pressed,
	double timeSec)
{
	if (!g)
		return;
	auto& vfx = VfxState();
	vfx.EnsureInit();
	const float dt = vfx.StepDelta(timeSec);

	const HexDraftLayout layout = ComputeHexDraftLayout(logicalWidth, vm.mOptionCount);
	const DraftStatWingsLayout wings = vm.mShowStatPanels
		? ComputeHexStatWingsLayout(layout, vm.mStats.mVisibleLeftX, vm.mStats.mVisibleRightX,
			vm.mStats.mTopSafeY, vm.mStats.mBottomSafeY, vm.mHeader.mShowStageSun)
		: DraftStatWingsLayout{};

	DrawDraftModalShell(g, layout.panel, layout.titleBox, vm.mTitle, &app);

	DrawDraftHeaderBar(g, app, layout.infoBar, vm.mHeader, false, vm.mShowStatPanels && !wings.expanded);
	Sexy::GLImage* normalBtnImg = TexCache().Get(&app, DraftTexId::BtnNormal);

	std::string hoveredDisabledReason;
	for (int i = 0; i < layout.optionCount; ++i)
	{
		const HexSlotBoxes& b = layout.slots[static_cast<std::size_t>(i)];
		const HexSlotUiState& slot = vm.mSlots[static_cast<std::size_t>(i)];
		const bool cardHovered = vm.mInteractive && b.card.Contains(mouseX, mouseY);
		const bool cardPressed = cardHovered && pressed.kind == HitKind::Card && pressed.index == i;

		DrawHexCard(g, app, b, slot, cardHovered, cardPressed, timeSec, i, vm.mLowFxMode, false);

		if (vm.mShowCoopVotes)
		{
			CoopHudView::DrawDraftVotes(app, g, Sexy::Rect(b.card.x, b.card.y, b.card.w, b.card.h), i,
				vm.mCoopVotes[0], vm.mCoopVotes[1]);
		}

		if (slot.mRefresh.mVisible)
		{
			const bool btnHovered = b.refreshBtn.Contains(mouseX, mouseY);
			const bool btnEnabled = vm.mInteractive && slot.mRefresh.mEnabled;
			const bool btnPressed = btnEnabled && btnHovered && pressed.kind == HitKind::Refresh && pressed.index == i;
			DrawModeARefreshButton(g, app, b, slot, i, btnEnabled && btnHovered, btnPressed, vm.mLowFxMode, timeSec, dt);
			if (btnHovered && !btnEnabled)
				hoveredDisabledReason = DisabledRefreshReason(app, slot.mRefresh);
		}
	}

	// Top-level unclipped Layer-4 VFX pass so sparkles float freely 24-36px beyond card borders
	// without being clipped by any card ClipRect or occluded by sibling cards.
	for (int i = 0; i < layout.optionCount; ++i)
	{
		const HexSlotBoxes& b = layout.slots[static_cast<std::size_t>(i)];
		const HexSlotUiState& slot = vm.mSlots[static_cast<std::size_t>(i)];
		const bool cardHovered = vm.mInteractive && b.card.Contains(mouseX, mouseY);
		const bool cardPressed = cardHovered && pressed.kind == HitKind::Card && pressed.index == i;
		DrawHexCardVfx(g, app, b, slot, cardHovered, cardPressed, timeSec, i, vm.mLowFxMode);
	}

	// Footer area: Skip button (kept in BOTH Race & Score modes — Option A),
	// OR blocking status / upright Co-op countdown.
	if (vm.mShowCoopCountdown)
	{
		DrawDraftCountdownCapsule(g, logicalWidth / 2, layout.coopCountdownY,
			vm.mCoopCountdownSeconds, vm.mCoopCountdownRatio, vm.mCoopCountdownLabel);
	}
	else if (vm.mShowSkipButton)
	{
		const bool skipEnabled = vm.mInteractive && vm.mSkipEnabled;
		const bool skipHovered = skipEnabled && layout.skipBtn.Contains(mouseX, mouseY);
		const bool skipPressed = skipHovered && pressed.kind == HitKind::Skip;
		if (!DrawHandPaintedButtonImage(g, normalBtnImg, layout.skipBtn, skipPressed, skipHovered, skipEnabled))
			DrawNativeStoneButtonFrame(g, layout.skipBtn, skipPressed, skipHovered, skipEnabled);
		const std::string skipText = vm.mSkipLabel.empty()
			? app.GetString("RELAY_OPENING_SKIP", "Skip") : vm.mSkipLabel;
		const Sexy::Color skipCol = skipEnabled ? C::StatusText : C::DisabledText;
		DrawTextClipped(g, skipText, BodyFont(), skipCol,
			{layout.skipBtn.x + 8, layout.skipBtn.y + (skipPressed ? 1 : 0), layout.skipBtn.w - 16, layout.skipBtn.h},
			DS_ALIGN_CENTER, skipEnabled);

		const std::string& sideNotice = !hoveredDisabledReason.empty() ? hoveredDisabledReason : vm.mStatusNotice;
		if (!sideNotice.empty())
		{
			const Sexy::Color msgCol = (!hoveredDisabledReason.empty() || vm.mNoticeIsError) ? C::TextCoral : C::MutedLightText;
			DrawTextClipped(g, sideNotice, SmallFont(), msgCol, layout.noticeBox, DS_ALIGN_LEFT, false);
		}
	}
	else
	{
		const std::string& centerMsg = !vm.mFooterCaption.empty() ? vm.mFooterCaption
			: !hoveredDisabledReason.empty() ? hoveredDisabledReason : vm.mStatusNotice;
		if (!centerMsg.empty())
		{
			const Box fullFooter{layout.panel.x + 20, layout.skipBtn.y, layout.panel.w - 40, layout.skipBtn.h};
			const Sexy::Color msgCol = (!hoveredDisabledReason.empty() || vm.mNoticeIsError) ? C::TextCoral : C::StatusText;
			DrawTextClipped(g, centerMsg, BodyFont(), msgCol, fullFooter, DS_ALIGN_CENTER, false);
		}
	}

	// Symmetric Ally / Zombie stat wings + hover preview (Hex Draft ONLY)
	if (vm.mShowStatPanels)
	{
		int hoveredCardIdx = -1;
		if (vm.mInteractive)
		{
			for (int i = 0; i < layout.optionCount; ++i)
			{
				if (layout.slots[static_cast<std::size_t>(i)].card.Contains(mouseX, mouseY))
				{
					hoveredCardIdx = i;
					break;
				}
			}
		}

		const HexSlotUiState* hoveredSlot = hoveredCardIdx >= 0
			? &vm.mSlots[static_cast<std::size_t>(hoveredCardIdx)]
			: nullptr;
		const Box cardDimArea{
			layout.panel.x + 14,
			layout.infoBar.Bottom() + 2,
			layout.panel.w - 28,
			std::max(40, layout.panel.Bottom() - layout.infoBar.Bottom() - 14)
		};
		DrawSharedStatWings(g, app, wings, vm.mStats, hoveredSlot, mouseX, mouseY, timeSec, &cardDimArea);
	}
}

void DrawSharedStatWings(
	Sexy::Graphics* g,
	LawnApp& app,
	const DraftStatWingsLayout& wings,
	const HexDraftStatsState& stats,
	const HexSlotUiState* hoveredDraftSlot,
	int mouseX,
	int mouseY,
	double timeSec,
	const Box* collapsedDimArea,
	bool hideZombieWing)
{
	if (!g)
		return;
	DraftStatPreview preview;
	if (hoveredDraftSlot)
		preview = BuildDraftStatPreview(app, stats, *hoveredDraftSlot);

	if (wings.expanded)
	{
		DrawAllyStatWing(g, app, wings.leftWing, stats, preview, timeSec);
		if (!hideZombieWing)
		{
			const auto tipState = DrawZombieStatWing(g, app, wings.rightWing, stats, preview, mouseX, mouseY, timeSec);
			if (tipState.hovered)
				DrawZombieMechTooltip(g, app, tipState.anchor, stats);
		}
		return;
	}

	const std::string allyLabel = app.GetString("RELAY_DRAFT_STAT_ALLY_TITLE", "Ally Stats");
	DrawCollapsedStatToggle(g, wings.leftToggleBtn, allyLabel, false,
		stats.mOpenCollapsedWing == 1,
		wings.leftToggleHitBtn.Contains(mouseX, mouseY),
		preview.allyChanged, timeSec);
	if (!hideZombieWing)
	{
		const std::string zombieLabel = app.GetString("RELAY_DRAFT_STAT_ZOMBIE_TITLE", "Zombie Stats");
		DrawCollapsedStatToggle(g, wings.rightToggleBtn, zombieLabel, true,
			stats.mOpenCollapsedWing == 2,
			wings.rightToggleHitBtn.Contains(mouseX, mouseY),
			preview.zombieChanged, timeSec);
	}

	if (stats.mOpenCollapsedWing == 1 || (!hideZombieWing && stats.mOpenCollapsedWing == 2))
	{
		if (collapsedDimArea && !collapsedDimArea->Empty())
		{
			BattleHud::DrawBeveledRect(g, collapsedDimArea->x, collapsedDimArea->y,
				collapsedDimArea->w, collapsedDimArea->h, 3, Sexy::Color(8, 12, 20, 148));
		}
		if (stats.mOpenCollapsedWing == 1)
		{
			BattleHud::DrawBeveledRect(g, wings.leftWing.x - 4, wings.leftWing.y - 4,
				wings.leftWing.w + 8, wings.leftWing.h + 8, 4, Sexy::Color(0, 0, 0, 125));
			DrawAllyStatWing(g, app, wings.leftWing, stats, preview, timeSec);
		}
		else
		{
			BattleHud::DrawBeveledRect(g, wings.rightWing.x - 4, wings.rightWing.y - 4,
				wings.rightWing.w + 8, wings.rightWing.h + 8, 4, Sexy::Color(0, 0, 0, 125));
			const auto tipState = DrawZombieStatWing(g, app, wings.rightWing, stats, preview, mouseX, mouseY, timeSec);
			if (tipState.hovered)
				DrawZombieMechTooltip(g, app, tipState.anchor, stats);
		}
	}
}

void DrawSlateBeveledBox(
	Sexy::Graphics* g,
	const Box& box,
	int bevel,
	const Sexy::Color& fill,
	const Sexy::Color& border,
	int borderThickness,
	bool recessed)
{
	DrawClosedBeveledBox(g, box, bevel, fill, border, borderThickness, recessed);
}

void DrawSlatePrismaticBorder(
	Sexy::Graphics* g,
	const Box& box,
	int thickness,
	double timeSec,
	int alpha)
{
	DrawPrismaticBeveledBorder(g, box, thickness, timeSec, alpha);
}

void DrawHandPaintedGoldCardFrame(Sexy::Graphics* g, LawnApp& app, const Sexy::Rect& rect)
{
	if (!g)
		return;
	if (Sexy::GLImage* img = TexCache().Get(&app, DraftTexId::HexGold))
	{
		g->DrawImage(img, rect, Sexy::Rect(0, 0, img->mWidth, img->mHeight));
		return;
	}
	g->SetColor(Sexy::Color(30, 42, 60, 246));
	g->FillRect(rect);
	g->SetColor(Sexy::Color(222, 184, 96));
	g->DrawRect(rect.mX, rect.mY, rect.mWidth - 1, rect.mHeight - 1);
}

void DrawHandPaintedAmplifiedCardFrame(Sexy::Graphics* g, LawnApp& app, const Sexy::Rect& rect)
{
	if (!g)
		return;
	if (Sexy::GLImage* img = TexCache().Get(&app, DraftTexId::HexAmplified))
	{
		g->DrawImage(img, rect, Sexy::Rect(0, 0, img->mWidth, img->mHeight));
		return;
	}
	g->SetColor(Sexy::Color(26, 38, 58, 246));
	g->FillRect(rect);
	g->SetColor(Sexy::Color(148, 208, 255));
	g->DrawRect(rect.mX, rect.mY, rect.mWidth - 1, rect.mHeight - 1);
}

void DrawStarSparkleAt(Sexy::Graphics* g, LawnApp& app, float cx, float cy, float sizePx, int alpha)
{
	if (!g || alpha <= 0 || sizePx <= 0.5f)
		return;
	const int half = std::max(2, static_cast<int>(sizePx * 0.5f));
	const Sexy::Rect dst(static_cast<int>(cx) - half, static_cast<int>(cy) - half, half * 2, half * 2);
	if (Sexy::GLImage* img = TexCache().Get(&app, DraftTexId::FxStarSparkle))
	{
		g->PushState();
		g->SetDrawMode(Sexy::Graphics::DRAWMODE_ADDITIVE);
		g->SetColorizeImages(true);
		g->SetColor(Sexy::Color(255, 232, 132, std::clamp(alpha, 0, 255)));
		g->DrawImage(img, dst, Sexy::Rect(0, 0, img->mWidth, img->mHeight));
		g->PopState();
		return;
	}
	g->SetColor(Sexy::Color(255, 240, 148, std::clamp(alpha, 0, 255)));
	g->FillRect(dst);
}
} // namespace RelayDraftUi
