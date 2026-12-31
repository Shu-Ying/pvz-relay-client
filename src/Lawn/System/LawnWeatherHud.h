#pragma once

#include "WeatherOverlaySystem.h"
#include "../../GameConstants.h"
#include "misc/Rect.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

class Board;
class CoopStageWidget;
class LawnApp;

namespace Sexy
{
class Graphics;
}

namespace LawnWeatherHud
{
inline constexpr int kMaxObstacles = 28;
inline constexpr int kDefaultBadgeHeight = 28;
inline constexpr int kMinPillWidth = 76;
inline constexpr int kMaxPillWidth = 118;
inline constexpr int kMinNarrowPillWidth = 60;
inline constexpr int kLawnCols = 9;
inline constexpr int kBarTexWidth = 64;
inline constexpr int kBarTexHeight = 16;
inline constexpr int kRingTexSize = 16;

constexpr bool ShouldShowProgressBar(WeatherOverlaySystem::Kind kind,
	WeatherOverlaySystem::Phase phase, bool scorePrep) noexcept
{
	return !scorePrep && kind != WeatherOverlaySystem::Kind::Clear &&
		phase != WeatherOverlaySystem::Phase::Active;
}

// Style B (Koujing 2): BloverCleared switches icon to Clear while preserving target weather name;
// OnsetClear keeps target weather icon + target weather name.
constexpr WeatherOverlaySystem::Kind DisplayIconKind(WeatherOverlaySystem::Kind targetKind,
	WeatherOverlaySystem::Phase phase) noexcept
{
	if (targetKind != WeatherOverlaySystem::Kind::Clear &&
		phase == WeatherOverlaySystem::Phase::BloverCleared)
		return WeatherOverlaySystem::Kind::Clear;
	return targetKind;
}

constexpr uint32_t ProgressBarArgb(WeatherOverlaySystem::Phase phase) noexcept
{
	return phase == WeatherOverlaySystem::Phase::BloverCleared ? 0xFF4EE0B8u : 0xFFF5D76Eu;
}

inline void FillPillBarPixels(uint32_t* pixels, int w, int h) noexcept
{
	if (!pixels || w <= 0 || h <= 0)
		return;
	const float radius = static_cast<float>(h) * 0.5f - 1.0f;
	const float halfW = static_cast<float>(w) * 0.5f;
	const float halfH = static_cast<float>(h) * 0.5f;
	const float innerHalfX = std::max(0.0f, halfW - radius - 1.0f);
	for (int y = 0; y < h; ++y)
	{
		const float py = (static_cast<float>(y) + 0.5f) - halfH;
		for (int x = 0; x < w; ++x)
		{
			const float px = std::abs((static_cast<float>(x) + 0.5f) - halfW);
			const float dx = std::max(0.0f, px - innerHalfX);
			const float dist = std::hypot(dx, py) - radius;
			const float t = std::clamp(0.5f - dist, 0.0f, 1.0f);
			const float alphaF = t * t * (3.0f - 2.0f * t);
			const uint32_t a = static_cast<uint32_t>(std::lround(alphaF * 255.0f));
			pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)] =
				(a << 24) | 0x00FFFFFFu;
		}
	}
}

inline void FillRingBandPixels(uint32_t* pixels, int size) noexcept
{
	if (!pixels || size <= 0)
		return;
	for (int y = 0; y < size; ++y)
	{
		const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(size);
		const float dist = std::abs(v - 0.5f) * 2.0f;
		const float t = std::clamp((dist - 0.35f) / 0.65f, 0.0f, 1.0f);
		const float alphaF = 1.0f - t * t * (3.0f - 2.0f * t);
		const uint32_t px = (static_cast<uint32_t>(std::lround(alphaF * 255.0f)) << 24) | 0x00FFFFFFu;
		for (int x = 0; x < size; ++x)
			pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(size) + static_cast<std::size_t>(x)] = px;
	}
}

enum class ClickResult : uint8_t
{
	None = 0,
	Dismissed,
	Consumed,
};

struct LayoutInput
{
	Sexy::Rect viewport{0, 0, BOARD_WIDTH, BOARD_HEIGHT};
	Sexy::Rect safe{0, 0, BOARD_WIDTH, BOARD_HEIGHT};
	int rightAnchorX = 798;
	int topBelowY = 42;
	int preferredWidth = 84;
	int preferredHeight = kDefaultBadgeHeight;
	bool hasPool = false;
	std::array<Sexy::Rect, kMaxObstacles> obstacles{};
	int obstacleCount = 0;

	void AddObstacle(const Sexy::Rect& r) noexcept
	{
		if (r.mWidth > 0 && r.mHeight > 0 && obstacleCount < kMaxObstacles)
			obstacles[static_cast<std::size_t>(obstacleCount++)] = r;
	}
};

struct BadgeLayout
{
	Sexy::Rect badgeRect{};
	bool valid = false;
	bool compactIconOnly = false;
};

inline bool RectsOverlap(const Sexy::Rect& a, const Sexy::Rect& b) noexcept
{
	return a.mWidth > 0 && a.mHeight > 0 && b.mWidth > 0 && b.mHeight > 0 &&
		a.mX < b.mX + b.mWidth && b.mX < a.mX + a.mWidth &&
		a.mY < b.mY + b.mHeight && b.mY < a.mY + a.mHeight;
}

inline Sexy::Rect PlantableLawnCoreRect(bool hasPool) noexcept
{
	return Sexy::Rect(LAWN_XMIN, LAWN_YMIN, kLawnCols * LAWN_TILE_WIDTH, hasPool ? 510 : 500);
}

inline BadgeLayout ComputeBadgeLayout(const LayoutInput& in) noexcept
{
	const int visLeft = std::max(in.viewport.mX, in.safe.mX) + 2;
	const int visRight = std::min(in.viewport.mX + in.viewport.mWidth, in.safe.mX + in.safe.mWidth) - 2;
	const int visTop = std::max(in.viewport.mY, in.safe.mY) + 2;
	const int visBottom = std::min(in.viewport.mY + in.viewport.mHeight, in.safe.mY + in.safe.mHeight) - 2;
	if (visRight - visLeft < 34 || visBottom - visTop < 28)
		return {};

	const int rightEdge = std::min(in.rightAnchorX, visRight);
	const Sexy::Rect lawnCore = PlantableLawnCoreRect(in.hasPool);
	const int w = std::clamp(in.preferredWidth, kMinPillWidth, kMaxPillWidth);
	const int h = std::clamp(in.preferredHeight, 24, 34);
	const int lawnRight = LAWN_XMIN + kLawnCols * LAWN_TILE_WIDTH; // 760

	auto isClear = [&](const Sexy::Rect& r, int pad) noexcept -> bool {
		if (r.mWidth <= 0 || r.mHeight <= 0)
			return false;
		if (r.mX < visLeft || r.mX + r.mWidth > visRight || r.mY < visTop || r.mY + r.mHeight > visBottom)
			return false;
		if (RectsOverlap(r, lawnCore))
			return false;
		for (int i = 0; i < in.obstacleCount; ++i)
		{
			const auto& o = in.obstacles[static_cast<std::size_t>(i)];
			if (o.mWidth <= 0 || o.mHeight <= 0)
				continue;
			const Sexy::Rect inflated(o.mX - pad, o.mY - pad, o.mWidth + pad * 2, o.mHeight + pad * 2);
			if (RectsOverlap(r, inflated))
				return false;
		}
		return true;
	};

	const int maxTopY = LAWN_YMIN - h;
	const std::array<int, 5> topYs = {in.topBelowY, 42, 46, 50, 8};

	// Tier 1: Preferred full pill in top-right band strictly above lawn row 0 (Y < 80).
	for (int pad : {2, 0})
	{
		for (int rawY : topYs)
		{
			const int y = std::clamp(rawY, visTop, std::max(visTop, maxTopY));
			const Sexy::Rect cand(rightEdge - w, y, w, h);
			if (isClear(cand, pad))
				return {cand, true, false};
		}
	}

	// Tier 2: Narrowed icon + text pill (60..w-1 px) in top-right band strictly above lawn row 0.
	for (int pad : {2, 0})
	{
		for (int rawY : topYs)
		{
			const int y = std::clamp(rawY, visTop, std::max(visTop, maxTopY));
			int freeLeft = visLeft;
			for (int i = 0; i < in.obstacleCount; ++i)
			{
				const auto& o = in.obstacles[static_cast<std::size_t>(i)];
				if (o.mWidth <= 0 || o.mHeight <= 0)
					continue;
				if (o.mY < y + h + pad && o.mY + o.mHeight > y - pad && o.mX + o.mWidth <= rightEdge)
					freeLeft = std::max(freeLeft, o.mX + o.mWidth + pad + 1);
			}
			const int availW = rightEdge - freeLeft;
			if (availW >= kMinNarrowPillWidth)
			{
				const int cw = std::min(w, availW);
				const Sexy::Rect cand(rightEdge - cw, y, cw, h);
				if (isClear(cand, pad))
					return {cand, true, false};
			}
		}
	}

	// Tier 3: Compact icon-only chip (36x28) in top-right band strictly above lawn row 0 (e.g. 4:3 10-slot + Glove).
	for (int pad : {2, 0})
	{
		for (int rawY : {in.topBelowY, 42, 20, 8})
		{
			const int y = std::clamp(rawY, visTop, std::max(visTop, maxTopY));
			const Sexy::Rect cand(rightEdge - 36, y, 36, h);
			if (isClear(cand, pad))
				return {cand, true, true};
		}
	}

	// Tier 4: Widescreen right margin (X >= 764, strictly outside 9-column lawn), full pill.
	if (rightEdge - (lawnRight + 4) >= kMinPillWidth)
	{
		for (int pad : {2, 0})
		{
			for (int y : {42, 78, 128, 180, 232, 284, 336})
			{
				const Sexy::Rect cand(rightEdge - w, y, w, h);
				if (isClear(cand, pad))
					return {cand, true, false};
			}
		}
	}

	// Tier 5: Narrow right margin (X >= 760, strictly outside 9-column lawn), compact 34x30 icon chip.
	if (rightEdge - lawnRight >= 34)
	{
		const int chipX = std::max(lawnRight, std::min(rightEdge - 34, lawnRight + 2));
		for (int pad : {2, 0})
		{
			for (int y = 76; y <= visBottom - 30; y += 4)
			{
				const Sexy::Rect cand(chipX, y, 34, 30);
				if (isClear(cand, pad))
					return {cand, true, true};
			}
		}
	}

	// Tier 6: Left margin (X + 34 <= LAWN_XMIN = 40, strictly outside 9-column lawn), compact 34x30 icon chip.
	if (LAWN_XMIN - visLeft >= 34)
	{
		const int chipX = std::min(std::max(visLeft, 4), LAWN_XMIN - 34);
		for (int pad : {2, 0})
		{
			for (int y = 110; y <= visBottom - 30; y += 4)
			{
				const Sexy::Rect cand(chipX, y, 34, 30);
				if (isClear(cand, pad))
					return {cand, true, true};
			}
		}
	}

	return {};
}

inline Sexy::Rect ComputeTooltipRect(const Sexy::Rect& badge, const Sexy::Rect& viewport,
	const Sexy::Rect& safe, int cardW, int cardH) noexcept
{
	const int left = std::max(viewport.mX, safe.mX) + 6;
	const int right = std::min(viewport.mX + viewport.mWidth, safe.mX + safe.mWidth) - 6;
	const int top = std::max(viewport.mY, safe.mY) + 6;
	const int bottom = std::min(viewport.mY + viewport.mHeight, safe.mY + safe.mHeight) - 6;
	const int availW = std::max(120, right - left);
	const int availH = std::max(48, bottom - top);
	const int w = std::clamp(cardW, 120, availW);
	const int h = std::clamp(cardH, 48, availH);

	const bool badgeOnRight = (badge.mX + badge.mWidth / 2) >= (left + availW / 2);
	const int alignedX = badgeOnRight
		? std::clamp(badge.mX + badge.mWidth - w, left, right - w)
		: std::clamp(badge.mX, left, right - w);

	auto fitsClean = [&](const Sexy::Rect& r) noexcept -> bool {
		return r.mX >= left && r.mX + r.mWidth <= right &&
			r.mY >= top && r.mY + r.mHeight <= bottom &&
			!RectsOverlap(r, badge);
	};

	// 1. Below badge (aligned inward)
	const Sexy::Rect below(alignedX, badge.mY + badge.mHeight + 6, w, h);
	if (fitsClean(below))
		return below;

	// 2. Above badge (aligned inward)
	const Sexy::Rect above(alignedX, badge.mY - 6 - h, w, h);
	if (fitsClean(above))
		return above;

	// 3. Left of badge
	const int clampedY = std::clamp(badge.mY, top, bottom - h);
	const Sexy::Rect toLeft(badge.mX - 6 - w, clampedY, w, h);
	if (fitsClean(toLeft))
		return toLeft;

	// 4. Right of badge
	const Sexy::Rect toRight(badge.mX + badge.mWidth + 6, clampedY, w, h);
	if (fitsClean(toRight))
		return toRight;

	// 5. Clamped fallback inside visible bounds
	return Sexy::Rect(std::clamp(alignedX, left, right - w), std::clamp(clampedY, top, bottom - h), w, h);
}

// Board (Views 1 & 3A: 1P / Solo Online / Sandbox / In-room Spectate)
bool IsBoardEligible(const Board& board);
void UpdateAndDrawBoardBadge(Board& board, Sexy::Graphics* g);
void DrawBoardTooltip(Board& board, Sexy::Graphics* g);

// CoopStageWidget (Views 2, 3B, & 4: 2P Coop / 2P Spectating / Out-of-room Observer)
void UpdateAndDrawCoopBadge(CoopStageWidget& widget, LawnApp& app, Sexy::Graphics* g,
	bool observerMode, bool coopSpectating, bool choosingOverlayVisible,
	bool menuOpen, int augmentPage, bool introShowing, bool waitingBattleFrame,
	bool transmutationShowing, bool enemyHexVoteShowing, bool holdingToolOrCard,
	const Sexy::Rect& observerLeaveRect, const Sexy::Rect& observerStatusRect,
	const Sexy::Rect& coopSpecGiftRect, const Sexy::Rect& coopSpecWatchingRect);
void DrawCoopTooltip(CoopStageWidget& widget, LawnApp& app, Sexy::Graphics* g);

// Shared owner-keyed queries & interaction handlers (Zero members in Board.h)
bool ContainsPoint(const void* owner, int x, int y);
bool IsBadgeHovered(const void* owner, int x, int y);
bool IsTooltipOpen(const void* owner);
Sexy::Rect CurrentBadgeRect(const void* owner);
Sexy::Rect CurrentTooltipRect(const void* owner);
void HandleMouseMove(const void* owner, int x, int y, bool pointerValid);
ClickResult HandleMouseDown(const void* owner, LawnApp& app, int x, int y, int clickCount);
bool HandleEscape(const void* owner);
void HandleMouseLeave(const void* owner);
void ClearInteraction(const void* owner);
void ClearOwner(const void* owner);
void ClearAllInteraction();
void ReleaseSharedResources();

} // namespace LawnWeatherHud
