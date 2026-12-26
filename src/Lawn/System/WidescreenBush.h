#pragma once

#include "../../ConstEnums.h"
#include "../../GameConstants.h"
#include "graphics/GLImage.h"
#include "graphics/Graphics.h"
#include "misc/SexyMatrix.h"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_log.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

class LawnApp;

namespace WidescreenBush
{
inline constexpr float kBaseScale = 600.0f / 720.0f;
inline constexpr float kColumn9RightX = static_cast<float>(LAWN_XMIN + 9 * LAWN_TILE_WIDTH); // 760.0f
inline constexpr float kBushLeftX = kColumn9RightX + 20.0f;                                   // 780.0f
inline constexpr float kBaseLogicalW = 329.0f * kBaseScale;  // 274.2px
inline constexpr float kBaseLogicalH = 210.0f * kBaseScale;  // 175.0px
inline constexpr float kLeafLogicalW = 24.0f * kBaseScale;   // 20.0px
inline constexpr float kLeafLogicalH = 19.0f * kBaseScale;   // 15.8px
inline constexpr float kRustleDuration = 0.55f;
inline constexpr float kSoundCooldownSec = 0.25f;
inline constexpr float kBushFadeInDuration = 0.35f;
inline constexpr float kCoverStartOffsetX = -72.0f; // Aligns main opaque foliage left edge (~92px) near x=800
inline constexpr float kBushCoverOffsetX = 0.0f;    // Fine-tune X offset for lawn bush_cover / bush_cover_night
inline constexpr float kPoolWallOffsetX = 0.0f;     // Fine-tune X offset for Pool / Fog wall
inline constexpr float kFullPoolWallOffsetX = 0.0f; // Fine-tune X offset for Full Pool wall
inline constexpr float kSnowWallOffsetX = 0.0f;     // Fine-tune X offset for Snow Skating wall
inline constexpr float kBushFrontOffsetX = 72.0f;   // Shifts b3/b4 foreground clusters right of column 9 (x=760)
inline constexpr float kCoverTileStepX = 160.0f;    // Ensures dense foliage overlap across 16:9 and 21:9+
inline constexpr float kHudSuppressX = kBushLeftX + 18.0f;   // 798px
inline constexpr int kMaxRows = 6;

enum class BushMode : uint8_t
{
	Disabled = 0,
	WallOnly, // Cover wall + falling rustle leaves, no b3/b4 foreground clusters
	Full,     // Cover wall + shifted b3/b4 foreground clusters + falling rustle leaves
};

struct BushContext
{
	BackgroundType background = BackgroundType::BACKGROUND_1_DAY;
	GameMode gameMode = GameMode::GAMEMODE_ADVENTURE;
	bool fullPool = false;
	bool snowSkating = false;
	uint8_t mapTheme = 0;
};

struct BushProfile
{
	BushMode mode = BushMode::Disabled;
	bool useNightTexture = false;
	float wallOffsetX = 0.0f;
	Sexy::Color tintColor = Sexy::Color::White;

	bool IsEnabled() const { return mode != BushMode::Disabled; }
	bool DrawsFrontClusters() const { return mode == BushMode::Full; }
};

inline BushProfile GetWidescreenBushProfile(const BushContext& ctx)
{
	if (ctx.mapTheme != 0)
	{
		return {};
	}

	if (ctx.gameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN ||
		ctx.gameMode == GameMode::GAMEMODE_TREE_OF_WISDOM ||
		ctx.gameMode == GameMode::GAMEMODE_CHALLENGE_ZOMBIQUARIUM)
	{
		return {};
	}

	switch (ctx.background)
	{
	case BackgroundType::BACKGROUND_5_ROOF:
	case BackgroundType::BACKGROUND_6_BOSS:
	case BackgroundType::BACKGROUND_MUSHROOM_GARDEN:
	case BackgroundType::BACKGROUND_GREENHOUSE:
	case BackgroundType::BACKGROUND_ZOMBIQUARIUM:
	case BackgroundType::BACKGROUND_TREEOFWISDOM:
		return {};
	default:
		break;
	}

	const bool night =
		ctx.background == BackgroundType::BACKGROUND_2_NIGHT ||
		ctx.background == BackgroundType::BACKGROUND_4_FOG;

	if (ctx.fullPool)
	{
		return { BushMode::WallOnly, night, kFullPoolWallOffsetX, Sexy::Color::White };
	}

	if (ctx.snowSkating)
	{
		const Sexy::Color snowTint = night
			? Sexy::Color(190, 215, 250, 255)
			: Sexy::Color(220, 236, 255, 255);
		return { BushMode::WallOnly, night, kSnowWallOffsetX, snowTint };
	}

	if (ctx.background == BackgroundType::BACKGROUND_3_POOL ||
		ctx.background == BackgroundType::BACKGROUND_4_FOG)
	{
		return { BushMode::WallOnly, night, kPoolWallOffsetX, Sexy::Color::White };
	}

	if (ctx.background == BackgroundType::BACKGROUND_1_DAY ||
		ctx.background == BackgroundType::BACKGROUND_2_NIGHT)
	{
		return { BushMode::Full, night, kBushCoverOffsetX, Sexy::Color::White };
	}

	return {};
}

struct LogicalSize
{
	float w = 0.0f;
	float h = 0.0f;
};

// 720p base sizes mapped to 600p logical units (decoupled from actual PNG pixel dimensions for seamless 2x upscale).
inline constexpr std::array<LogicalSize, 10> kDayClusterSizes{{
	{86.0f * kBaseScale, 66.0f * kBaseScale},   // b3_1
	{137.0f * kBaseScale, 75.0f * kBaseScale},  // b3_2
	{110.0f * kBaseScale, 85.0f * kBaseScale},  // b3_3
	{198.0f * kBaseScale, 125.0f * kBaseScale}, // b3_4
	{74.0f * kBaseScale, 78.0f * kBaseScale},   // b3_5
	{118.0f * kBaseScale, 77.0f * kBaseScale},  // b3_6
	{84.0f * kBaseScale, 75.0f * kBaseScale},   // b3_7
	{203.0f * kBaseScale, 129.0f * kBaseScale}, // b4_1
	{228.0f * kBaseScale, 182.0f * kBaseScale}, // b4_2
	{194.0f * kBaseScale, 123.0f * kBaseScale}, // b4_3
}};

inline constexpr std::array<LogicalSize, 10> kNightClusterSizes{{
	{86.0f * kBaseScale, 66.0f * kBaseScale},   // nb3_1
	{137.0f * kBaseScale, 75.0f * kBaseScale},  // nb3_2
	{110.0f * kBaseScale, 85.0f * kBaseScale},  // nb3_3
	{198.0f * kBaseScale, 125.0f * kBaseScale}, // nb3_4
	{74.0f * kBaseScale, 78.0f * kBaseScale},   // nb3_5
	{118.0f * kBaseScale, 77.0f * kBaseScale},  // nb3_6
	{84.0f * kBaseScale, 75.0f * kBaseScale},   // nb3_7
	{203.0f * kBaseScale, 129.0f * kBaseScale}, // nb4_1
	{228.0f * kBaseScale, 182.0f * kBaseScale}, // nb4_2
	{194.0f * kBaseScale, 123.0f * kBaseScale}, // nb4_3
}};

struct BushAssets
{
	bool loaded = false;
	std::unique_ptr<Sexy::GLImage> dayCover;
	std::unique_ptr<Sexy::GLImage> nightCover;
	std::unique_ptr<Sexy::GLImage> dayBase;
	std::unique_ptr<Sexy::GLImage> nightBase;
	std::unique_ptr<Sexy::GLImage> dayLeaf;
	std::unique_ptr<Sexy::GLImage> nightLeaf;
	std::array<std::unique_ptr<Sexy::GLImage>, 10> dayClusters;
	std::array<std::unique_ptr<Sexy::GLImage>, 10> nightClusters;

	template <typename AppT>
	void EnsureLoaded(AppT& app)
	{
		if (loaded)
			return;
		loaded = true;

		auto loadPng = [&app](const char* relPath) -> std::unique_ptr<Sexy::GLImage> {
			std::unique_ptr<Sexy::GLImage> img(app.GetImage(relPath));
#ifndef __ANDROID__
			if (!img)
			{
				if (const char* base = SDL_GetBasePath())
				{
					std::string baseDir(base);
					std::replace(baseDir.begin(), baseDir.end(), '\\', '/');
					if (!baseDir.empty() && baseDir.back() != '/')
						baseDir.push_back('/');
					constexpr std::array<const char*, 4> prefixes{{"", "../", "../../", "../../../"}};
					for (const char* prefix : prefixes)
					{
						img.reset(app.GetImage(baseDir + prefix + relPath));
						if (img)
							break;
					}
				}
			}
#endif
			if (!img)
				SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "WidescreenBush: missing loose texture %s", relPath);
			return img;
		};

		dayCover = loadPng("assets/widescreen_bush/bush_cover.png");
		nightCover = loadPng("assets/widescreen_bush/bush_cover_night.png");
		dayBase = loadPng("assets/widescreen_bush/bush_base.png");
		nightBase = loadPng("assets/widescreen_bush/nbush_base.png");
		dayLeaf = loadPng("assets/widescreen_bush/leaf.png");
		nightLeaf = loadPng("assets/widescreen_bush/nleaf.png");

		constexpr std::array<const char*, 10> dayPaths{{
			"assets/widescreen_bush/b3_1.png", "assets/widescreen_bush/b3_2.png",
			"assets/widescreen_bush/b3_3.png", "assets/widescreen_bush/b3_4.png",
			"assets/widescreen_bush/b3_5.png", "assets/widescreen_bush/b3_6.png",
			"assets/widescreen_bush/b3_7.png", "assets/widescreen_bush/b4_1.png",
			"assets/widescreen_bush/b4_2.png", "assets/widescreen_bush/b4_3.png",
		}};
		for (size_t i = 0; i < dayPaths.size(); ++i)
			dayClusters[i] = loadPng(dayPaths[i]);

		constexpr std::array<const char*, 10> nightPaths{{
			"assets/widescreen_bush/nb3_1.png", "assets/widescreen_bush/nb3_2.png",
			"assets/widescreen_bush/nb3_3.png", "assets/widescreen_bush/nb3_4.png",
			"assets/widescreen_bush/nb3_5.png", "assets/widescreen_bush/nb3_6.png",
			"assets/widescreen_bush/nb3_7.png", "assets/widescreen_bush/nb4_1.png",
			"assets/widescreen_bush/nb4_2.png", "assets/widescreen_bush/nb4_3.png",
		}};
		for (size_t i = 0; i < nightPaths.size(); ++i)
			nightClusters[i] = loadPng(nightPaths[i]);
	}
};

struct BushClusterPiece
{
	int spriteIndex = 0;
	float offsetX = 0.0f;
	float offsetY = 0.0f;
	float phaseOffset = 0.0f;
	float ampWeight = 1.0f;
	float baseScale = 1.0f;
	bool flipX = false;
};

struct BushRowState
{
	bool enabled = false;
	float centerY = 0.0f;
	float shakeTimer = 0.0f;
	float shakeIntensity = 0.0f;
	float soundCooldown = 0.0f;
	std::array<BushClusterPiece, 5> pieces{};
};

struct LeafParticle
{
	float x = 0.0f;
	float y = 0.0f;
	float vx = 0.0f;
	float vy = 0.0f;
	float rotDeg = 0.0f;
	float rotSpeed = 0.0f;
	float age = 0.0f;
	float life = 1.1f;
	float swayPhase = 0.0f;
	float scale = 1.0f;
};

inline void DrawLogicalSprite(Sexy::Graphics* g, Sexy::GLImage* img, float centerX, float centerY,
	float targetW, float targetH, float rotDeg = 0.0f, bool flipX = false, float scaleMul = 1.0f)
{
	if (!img || targetW <= 0.0f || targetH <= 0.0f)
		return;
	const int srcW = img->GetWidth();
	const int srcH = img->GetHeight();
	if (srcW <= 0 || srcH <= 0)
		return;
	const Sexy::Rect srcRect(0, 0, srcW, srcH);
	const float sx = (targetW / static_cast<float>(srcW)) * scaleMul * (flipX ? -1.0f : 1.0f);
	const float sy = (targetH / static_cast<float>(srcH)) * scaleMul;
	Sexy::SexyTransform2D mat;
	mat.Scale(sx, sy);
	if (std::abs(rotDeg) > 0.01f)
		mat.RotateDeg(rotDeg);
	g->DrawImageMatrix(img, mat, srcRect, centerX, centerY);
}

class BushController
{
public:
	BushAssets mAssets;
	std::array<BushRowState, kMaxRows> mRows{};
	std::vector<LeafParticle> mLeaves;
	std::unordered_set<uint32_t> mTriggeredZombies;
	BackgroundType mConfiguredBg = BackgroundType::BACKGROUND_1_DAY;
	GameMode mConfiguredGameMode = GameMode::GAMEMODE_ADVENTURE;
	bool mConfiguredFullPool = false;
	bool mConfiguredSnowSkating = false;
	uint8_t mConfiguredMapTheme = 0;
	BushProfile mProfile{};
	bool mInitialized = false;
	float mElapsedSec = 0.0f;
	float mVisibilityAlpha = 0.0f;
	uint32_t mRngState = 0x5A17C0DEu;

	static bool IsPoolTheme(BackgroundType bg)
	{
		return bg == BackgroundType::BACKGROUND_3_POOL ||
			bg == BackgroundType::BACKGROUND_4_FOG;
	}

	static bool IsLandRow(const BushContext& ctx, int row)
	{
		const BushProfile profile = GetWidescreenBushProfile(ctx);
		if (!profile.IsEnabled())
			return false;
		if (ctx.fullPool)
			return row >= 0 && row < kMaxRows;
		if (IsPoolTheme(ctx.background))
			return row >= 0 && row < kMaxRows && row != 2 && row != 3;
		return row >= 0 && row < 5;
	}

	void Reset()
	{
		mInitialized = false;
		mLeaves.clear();
		mTriggeredZombies.clear();
		mElapsedSec = 0.0f;
		mVisibilityAlpha = 0.0f;
		for (auto& row : mRows)
		{
			row.shakeTimer = 0.0f;
			row.shakeIntensity = 0.0f;
			row.soundCooldown = 0.0f;
		}
	}

	void Configure(const BushContext& ctx)
	{
		if (mInitialized &&
			mConfiguredBg == ctx.background &&
			mConfiguredGameMode == ctx.gameMode &&
			mConfiguredFullPool == ctx.fullPool &&
			mConfiguredSnowSkating == ctx.snowSkating &&
			mConfiguredMapTheme == ctx.mapTheme)
		{
			return;
		}
		mConfiguredBg = ctx.background;
		mConfiguredGameMode = ctx.gameMode;
		mConfiguredFullPool = ctx.fullPool;
		mConfiguredSnowSkating = ctx.snowSkating;
		mConfiguredMapTheme = ctx.mapTheme;
		mProfile = GetWidescreenBushProfile(ctx);
		mInitialized = true;
		mVisibilityAlpha = 0.0f;
		mLeaves.clear();
		mTriggeredZombies.clear();

		const bool night = mProfile.useNightTexture;
		const bool pool = IsPoolTheme(ctx.background) || ctx.fullPool;
		constexpr int spriteCount = 10;
		const float rowH = pool ? 85.0f : 100.0f;

		for (int r = 0; r < kMaxRows; ++r)
		{
			auto& row = mRows[r];
			row = {};
			row.enabled = IsLandRow(ctx, r);
			row.centerY = static_cast<float>(LAWN_YMIN) + (static_cast<float>(r) + 0.5f) * rowH;
			if (!row.enabled || !mProfile.DrawsFrontClusters())
				continue;

			// Deterministic pseudo-random staggered foliage clusters per land row.
			uint32_t seed = static_cast<uint32_t>(r * 2654435761u + (night ? 97u : 31u));
			auto nextU32 = [&seed]() -> uint32_t {
				seed ^= seed << 13;
				seed ^= seed >> 17;
				seed ^= seed << 5;
				return seed;
			};
			auto nextF = [&nextU32](float lo, float hi) -> float {
				return lo + (static_cast<float>(nextU32() & 0xFFFFu) / 65535.0f) * (hi - lo);
			};

			for (size_t i = 0; i < row.pieces.size(); ++i)
			{
				auto& p = row.pieces[i];
				p.spriteIndex = static_cast<int>(nextU32() % static_cast<uint32_t>(spriteCount));
				p.offsetX = kBushLeftX + 18.0f + nextF(-8.0f, 52.0f);
				const float t = (static_cast<float>(i) / static_cast<float>(row.pieces.size() - 1)) - 0.5f;
				p.offsetY = row.centerY + t * (rowH * 0.72f) + nextF(-8.0f, 8.0f);
				p.phaseOffset = nextF(0.0f, 6.283185f);
				p.ampWeight = nextF(0.7f, 1.3f);
				p.baseScale = nextF(0.86f, 1.08f);
				p.flipX = (nextU32() & 1u) != 0;
			}
		}
	}

	void UpdateVisibility(float dt, bool shouldHide)
	{
		if (shouldHide)
		{
			mVisibilityAlpha = 0.0f;
			return;
		}
		if (mVisibilityAlpha < 1.0f)
		{
			mVisibilityAlpha = std::min(1.0f, mVisibilityAlpha + dt / kBushFadeInDuration);
		}
	}

	bool IsRowActive(int row) const
	{
		return mInitialized && row >= 0 && row < kMaxRows && mRows[row].enabled;
	}

	void TriggerRustle(int row, bool& outShouldPlaySound)
	{
		outShouldPlaySound = false;
		if (!IsRowActive(row))
			return;
		auto& st = mRows[row];
		st.shakeTimer = kRustleDuration;
		st.shakeIntensity = std::min(1.0f, st.shakeIntensity + 0.75f);
		if (st.soundCooldown <= 0.0f)
		{
			st.soundCooldown = kSoundCooldownSec;
			outShouldPlaySound = true;
		}

		// Emit 4~6 falling leaf particles near the bush edge.
		auto nextF = [this](float lo, float hi) -> float {
			mRngState ^= mRngState << 13;
			mRngState ^= mRngState >> 17;
			mRngState ^= mRngState << 5;
			return lo + (static_cast<float>(mRngState & 0xFFFFu) / 65535.0f) * (hi - lo);
		};
		const int count = 4 + static_cast<int>(mRngState % 3u);
		if (mLeaves.size() > 64)
			mLeaves.erase(mLeaves.begin(), mLeaves.begin() + static_cast<ptrdiff_t>(mLeaves.size() - 48));
		for (int i = 0; i < count; ++i)
		{
			LeafParticle leaf;
			leaf.x = kBushLeftX + 8.0f + nextF(-6.0f, 14.0f);
			leaf.y = st.centerY + nextF(-28.0f, 28.0f);
			leaf.vx = nextF(-55.0f, -20.0f);
			leaf.vy = nextF(-45.0f, -10.0f);
			leaf.rotDeg = nextF(0.0f, 360.0f);
			leaf.rotSpeed = nextF(-220.0f, 220.0f);
			leaf.life = nextF(0.9f, 1.4f);
			leaf.swayPhase = nextF(0.0f, 6.283185f);
			leaf.scale = nextF(0.85f, 1.15f);
			mLeaves.push_back(leaf);
		}
	}

	void UpdateTimers(float dt)
	{
		mElapsedSec += dt;
		for (auto& row : mRows)
		{
			if (row.shakeTimer > 0.0f)
			{
				row.shakeTimer = std::max(0.0f, row.shakeTimer - dt);
				if (row.shakeTimer <= 0.0f)
					row.shakeIntensity = 0.0f;
			}
			if (row.soundCooldown > 0.0f)
				row.soundCooldown = std::max(0.0f, row.soundCooldown - dt);
		}
		for (auto& leaf : mLeaves)
		{
			leaf.age += dt;
			leaf.vy += 110.0f * dt; // gravity 110 px/s^2
			leaf.x += (leaf.vx + std::sin(leaf.age * 6.0f + leaf.swayPhase) * 18.0f) * dt;
			leaf.y += leaf.vy * dt;
			leaf.rotDeg += leaf.rotSpeed * dt;
		}
		std::erase_if(mLeaves, [](const LeafParticle& leaf) { return leaf.age >= leaf.life; });
	}

	template <typename AppT>
	void Draw(AppT& app, Sexy::Graphics* g, float viewportRightX)
	{
		DrawWithAssets(app, mAssets, g, viewportRightX);
	}

	template <typename AppT>
	void DrawWithAssets(AppT& app, BushAssets& assets, Sexy::Graphics* g, float viewportRightX)
	{
		if (!mProfile.IsEnabled() || viewportRightX <= static_cast<float>(BOARD_WIDTH))
			return;
		if (mVisibilityAlpha <= 0.001f)
			return;
		assets.EnsureLoaded(app);

		const bool night = mProfile.useNightTexture;
		Sexy::GLImage* cover = night ? assets.nightCover.get() : assets.dayCover.get();
		Sexy::GLImage* leafImg = night ? assets.nightLeaf.get() : assets.dayLeaf.get();
		const int globalAlpha = std::clamp(static_cast<int>(std::lround(mVisibilityAlpha * 255.0f)), 0, 255);
		if (globalAlpha <= 0)
			return;

		const Sexy::Color& tint = mProfile.tintColor;
		const bool needsColorize = (globalAlpha < 255) ||
			(tint.mRed != 255 || tint.mGreen != 255 || tint.mBlue != 255 || tint.mAlpha != 255);
		Sexy::Graphics draw(*g);
		draw.SetLinearBlend(true);
		if (needsColorize)
		{
			draw.SetColorizeImages(true);
			draw.SetColor(Sexy::Color(tint.mRed, tint.mGreen, tint.mBlue, (tint.mAlpha * globalAlpha) / 255));
		}

		// 1. Static background bush cover wall (overlapping horizontally-flipped tiles anchored at y=0).
		// Note: bush_base / nbush_base is intentionally not drawn over bush_cover to prevent a flat green band.
		if (cover)
		{
			const float coverW = static_cast<float>(cover->GetWidth()) * kBaseScale;
			const float coverH = static_cast<float>(cover->GetHeight()) * kBaseScale;
			float leftX = kBushLeftX + kCoverStartOffsetX + mProfile.wallOffsetX;
			int tileIdx = 0;
			const float centerY = coverH * 0.5f;
			while (leftX < viewportRightX + 40.0f)
			{
				const bool flip = (tileIdx % 2) == 1;
				const float centerX = leftX + coverW * 0.5f;
				DrawLogicalSprite(&draw, cover, centerX, centerY, coverW, coverH, 0.0f, flip, 1.0f);
				leftX += kCoverTileStepX;
				++tileIdx;
			}
		}

		// 2. Per-row foreground damped rustling foliage clusters along the left entry edge (Full mode only).
		if (mProfile.DrawsFrontClusters())
		{
			for (int r = 0; r < kMaxRows; ++r)
			{
				const auto& row = mRows[r];
				if (!row.enabled)
					continue;

				const float decay = row.shakeTimer > 0.0f ? (row.shakeTimer / kRustleDuration) * row.shakeIntensity : 0.0f;
				for (const auto& p : row.pieces)
				{
					const size_t idx = static_cast<size_t>(p.spriteIndex % 10);
					Sexy::GLImage* img = night
						? assets.nightClusters[idx].get()
						: assets.dayClusters[idx].get();
					if (!img)
						continue;
					const LogicalSize sz = night
						? kNightClusterSizes[idx]
						: kDayClusterSizes[idx];

					float dx = 0.0f, dy = 0.0f, rotDeg = 0.0f;
					if (decay > 0.001f)
					{
						dx = std::sin(mElapsedSec * 36.0f + p.phaseOffset) * 4.0f * p.ampWeight * decay;
						dy = std::cos(mElapsedSec * 28.0f + p.phaseOffset) * 2.0f * p.ampWeight * decay;
						rotDeg = std::sin(mElapsedSec * 32.0f + p.phaseOffset) * 7.5f * p.ampWeight * decay;
					}
					DrawLogicalSprite(&draw, img, p.offsetX + kBushFrontOffsetX + dx, p.offsetY + dy, sz.w, sz.h, rotDeg, p.flipX, p.baseScale);
				}
			}
		}

		// 3. Falling leaf particles with linear alpha fade in the final 0.35s.
		if (leafImg && !mLeaves.empty())
		{
			Sexy::Graphics leafG(draw);
			leafG.SetColorizeImages(true);
			for (const auto& leaf : mLeaves)
			{
				const float remain = leaf.life - leaf.age;
				const float alphaF = (remain < 0.35f ? std::clamp(remain / 0.35f, 0.0f, 1.0f) : 1.0f) * mVisibilityAlpha;
				const int alpha = (tint.mAlpha * static_cast<int>(std::lround(alphaF * 255.0f))) / 255;
				if (alpha <= 0)
					continue;
				leafG.SetColor(Sexy::Color(tint.mRed, tint.mGreen, tint.mBlue, alpha));
				DrawLogicalSprite(&leafG, leafImg, leaf.x, leaf.y, kLeafLogicalW, kLeafLogicalH, leaf.rotDeg, false, leaf.scale);
			}
		}
	}
};
}
