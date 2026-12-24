#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace RelayCloudSaveLayout
{
struct Box
{
	int x = 0, y = 0, w = 0, h = 0;

	constexpr int Right() const { return x + w; }
	constexpr int Bottom() const { return y + h; }
	constexpr bool Empty() const { return w <= 0 || h <= 0; }
	constexpr bool Contains(int px, int py) const
	{
		return w > 0 && h > 0 && px >= x && px < x + w && py >= y && py < y + h;
	}
	constexpr bool Overlaps(const Box& o) const
	{
		if (Empty() || o.Empty())
			return false;
		return x < o.Right() && o.x < Right() && y < o.Bottom() && o.y < Bottom();
	}
	constexpr bool Inside(const Box& bounds) const
	{
		if (Empty())
			return true;
		return x >= bounds.x && y >= bounds.y && Right() <= bounds.Right() && Bottom() <= bounds.Bottom();
	}
};

struct LobbyTopPills
{
	Box serverPill;
	Box cloudPill;
};

// Shared layout for the top-right row 2 of RelayLobbyDialog.
// When showCloud is false (LAN mode or server cloud_save_enabled == false), cloudPill is empty.
inline LobbyTopPills ComputeLobbyTopPills(int rightX, int row2Y, int rightEdge, bool showCloud)
{
	const int totalW = std::max(0, rightEdge - rightX);
	if (!showCloud)
		return {{rightX, row2Y, totalW, 20}, {}};
	constexpr int gap = 4;
	const int serverW = std::max(60, (totalW - gap) * 44 / 100);
	const int cloudX = rightX + serverW + gap;
	const int cloudW = std::max(0, rightEdge - cloudX);
	return {{rightX, row2Y, serverW, 20}, {cloudX, row2Y, cloudW, 20}};
}

struct WaitingRoomCloudBar
{
	Box banner;
	Box copyCodePill;
	Box missingBox;
};

// Shared layout for resumed waiting room header banner & missing-extensions warning box.
inline WaitingRoomCloudBar ComputeWaitingRoomCloudBar(const Box& panel, bool hasMissingExtensions)
{
	WaitingRoomCloudBar out;
	const int left = panel.x + 13;
	const int width = panel.w - 26;
	out.banner = {left, panel.y + 31, width, 20};
	const int copyW = 86;
	out.copyCodePill = {out.banner.Right() - copyW - 3, out.banner.y + 1, copyW, 18};
	if (hasMissingExtensions)
		out.missingBox = {left, panel.y + 236, width, 34};
	return out;
}

struct RetryButtonLayout
{
	Box button;
	Box toast;
};

// Shared 800x600 logical-coordinate layout for in-game cloud save toast and Choosing-phase retry button.
// Strictly avoids seed bank (x:0..530, y:0..87), shovel/butter, right-side menu/hex buttons (x:640..800, y:0..90),
// and bottom-left chat/chooser area.
inline RetryButtonLayout ComputeInGameCloudHud(int logicalWidth, int logicalHeight, bool hasToast, bool showRetry)
{
	RetryButtonLayout out;
	if (hasToast)
	{
		const int toastW = 310;
		const int toastH = 26;
		out.toast = {(logicalWidth - toastW) / 2, 92, toastW, toastH};
	}
	if (showRetry)
	{
		const int btnW = 196;
		const int btnH = 24;
		// Placed in top-right safe band below the menu/leave button (y=46..54) and above the lawn/chooser controls.
		out.button = {logicalWidth - btnW - 8, 52, btnW, btnH};
	}
	(void)logicalHeight;
	return out;
}

struct Vec2
{
	float x = 0.0f;
	float y = 0.0f;
};

struct Quad
{
	// Clockwise in screen coordinates (+X right, +Y down): TL, TR, BR, BL.
	std::array<Vec2, 4> corners{};

	Vec2 Center() const
	{
		return {
			(corners[0].x + corners[1].x + corners[2].x + corners[3].x) * 0.25f,
			(corners[0].y + corners[1].y + corners[2].y + corners[3].y) * 0.25f
		};
	}

	Box BoundingBox() const
	{
		float minX = corners[0].x, maxX = corners[0].x;
		float minY = corners[0].y, maxY = corners[0].y;
		for (int i = 1; i < 4; ++i)
		{
			minX = std::min(minX, corners[i].x);
			maxX = std::max(maxX, corners[i].x);
			minY = std::min(minY, corners[i].y);
			maxY = std::max(maxY, corners[i].y);
		}
		const int x0 = static_cast<int>(std::floor(minX));
		const int y0 = static_cast<int>(std::floor(minY));
		const int x1 = static_cast<int>(std::ceil(maxX));
		const int y1 = static_cast<int>(std::ceil(maxY));
		return {x0, y0, std::max(1, x1 - x0), std::max(1, y1 - y0)};
	}

	bool Contains(float px, float py) const
	{
		for (int i = 0; i < 4; ++i)
		{
			const auto& a = corners[i];
			const auto& b = corners[(i + 1) & 3];
			// Screen coords (+X right, +Y down): inward normal of clockwise edge (dx, dy) is (-dy, dx).
			const float cross = -(b.y - a.y) * (px - a.x) + (b.x - a.x) * (py - a.y);
			if (cross < 0.0f)
				return false;
		}
		return true;
	}
};

struct MainMenuRelayGraveLayout
{
	// Counter-clockwise tilted 3/4 gravestone layout (800x600 logical coords) measured from 2x main_menu_relay_grave.png (208x254).
	static constexpr int LogicalWidth = 104;
	static constexpr int LogicalHeight = 127;
	static constexpr float TrackOffsetX = 185.0f; // 71 + 185 = 256 at idle
	static constexpr float TrackOffsetY = 357.0f; // 41 + 357 = 398 at idle (slanted base: y=523 left .. y=507 right on dirt)
	static constexpr float UpperAngleDeg = -10.7f; // counter-clockwise tilt (left-low, right-high) matching upper stone slab
	static constexpr float LowerAngleDeg = -13.2f; // counter-clockwise tilt (left-low, right-high) matching lower stone slab
	static constexpr float ShadowAngleDeg = -14.5f; // counter-clockwise tilt matching slanted stone bottom
	static constexpr std::array<Vec2, 4> UpperQuadUV{{
		{0.270f, 0.310f}, // TL
		{0.822f, 0.232f}, // TR
		{0.846f, 0.464f}, // BR
		{0.316f, 0.552f}, // BL
	}};
	static constexpr std::array<Vec2, 4> LowerQuadUV{{
		{0.326f, 0.594f}, // TL
		{0.854f, 0.506f}, // TR
		{0.884f, 0.746f}, // BR
		{0.370f, 0.858f}, // BL
	}};
	static constexpr float ZenGardenTrackOffsetX = 77.0f;  // 148 at idle (right = 278)
	static constexpr float ZenGardenTrackOffsetY = 360.0f; // 401 at idle
	static constexpr float AlmanacTrackOffsetX = 280.0f;   // 351 at idle (clear of lower slab BR x=348)
	static constexpr float AlmanacTrackOffsetY = 387.0f;   // 428 at idle
	static constexpr float StoreTrackOffsetX = 344.0f;     // 415 at idle (right = 545, clear of Options x=565)
	static constexpr float StoreTrackOffsetY = 441.0f;     // 482 at idle
	static constexpr int WaterBubbleOffsetX = 56;
	static constexpr int WaterBubbleOffsetY = -34;

	Box graveRect;
	Quad onlineQuad;
	Quad cloudQuad;
	Box onlineSlab;
	Box cloudSlab;
	float onlineAngleDeg = UpperAngleDeg;
	float cloudAngleDeg = LowerAngleDeg;
};

inline MainMenuRelayGraveLayout ComputeMainMenuRelayGraveLayout(int graveX, int graveY)
{
	MainMenuRelayGraveLayout out;
	const int w = MainMenuRelayGraveLayout::LogicalWidth;
	const int h = MainMenuRelayGraveLayout::LogicalHeight;
	out.graveRect = {graveX, graveY, w, h};
	for (int i = 0; i < 4; ++i)
	{
		out.onlineQuad.corners[i] = {
			static_cast<float>(graveX) + static_cast<float>(w) * MainMenuRelayGraveLayout::UpperQuadUV[i].x,
			static_cast<float>(graveY) + static_cast<float>(h) * MainMenuRelayGraveLayout::UpperQuadUV[i].y
		};
		out.cloudQuad.corners[i] = {
			static_cast<float>(graveX) + static_cast<float>(w) * MainMenuRelayGraveLayout::LowerQuadUV[i].x,
			static_cast<float>(graveY) + static_cast<float>(h) * MainMenuRelayGraveLayout::LowerQuadUV[i].y
		};
	}
	out.onlineSlab = out.onlineQuad.BoundingBox();
	out.cloudSlab = out.cloudQuad.BoundingBox();
	out.onlineAngleDeg = MainMenuRelayGraveLayout::UpperAngleDeg;
	out.cloudAngleDeg = MainMenuRelayGraveLayout::LowerAngleDeg;
	return out;
}

struct ResumeDialogLayout
{
	Box statusBar;
	Box statusPill;
	Box keyActionButton;
	Box syncSection;
	Box syncTextArea;
	Box syncNowButton;
	Box topSection;
	std::array<Box, 3> slotCards;
	std::array<Box, 3> slotResumeButtons;
	Box bindKeyButton;
	Box bottomSection;
	Box codeField;
	Box pasteCodeButton;
	Box loadCreateButton;
	Box saveProgressCheckVisual;
	Box saveProgressToggle;
	Box saveProgressSuffix;
	Box spectateLabel;
	Box spectateCheckVisual;
	Box spectateCheckHit;
	Box spectateHint;
	Box statusArea;
	int totalHeight = 0;
};

inline ResumeDialogLayout ComputeResumeDialogLayout(int contentLeft, int contentTop, int contentWidth,
	bool showSlotCards, bool hasStatus, float scale = 1.0f)
{
	const auto s = [scale](int px) {
		return scale >= 0.999f ? px : static_cast<int>(std::lround(static_cast<float>(px) * scale));
	};
	ResumeDialogLayout out;
	const int padOuter = std::max(6, s(8));
	const int left = contentLeft + padOuter;
	const int w = std::max(s(360), contentWidth - padOuter * 2);
	int y = contentTop;

	// 1. Top compact Server & Key Status Bar (34px scaled)
	{
		const int barH = std::max(26, s(34));
		out.statusBar = {left, y, w, barH};
		const int btnW = std::max(68, s(86));
		const int btnH = std::max(20, s(24));
		const int btnPad = std::max(6, s(8));
		out.keyActionButton = {out.statusBar.Right() - btnPad - btnW,
			out.statusBar.y + (out.statusBar.h - btnH) / 2, btnW, btnH};
		out.statusPill = {out.statusBar.x + std::max(8, s(10)), out.statusBar.y,
			std::max(80, out.keyActionButton.x - out.statusBar.x - std::max(14, s(18))), out.statusBar.h};
		y = out.statusBar.Bottom() + std::max(4, s(6));
	}

	// 2. Upper section: Cross-device Progress Sync (44px scaled)
	{
		const int syncH = std::max(36, s(44));
		out.syncSection = {left, y, w, syncH};
		const int btnW = std::max(68, s(86));
		const int btnH = std::max(22, s(28));
		const int btnPad = std::max(6, s(8));
		out.syncNowButton = {out.syncSection.Right() - btnPad - btnW,
			out.syncSection.y + (out.syncSection.h - btnH) / 2, btnW, btnH};
		const int textPadY = std::max(3, s(4));
		out.syncTextArea = {out.syncSection.x + std::max(8, s(10)), out.syncSection.y + textPadY,
			std::max(80, out.syncNowButton.x - out.syncSection.x - std::max(14, s(18))), out.syncSection.h - textPadY * 2};
		y = out.syncSection.Bottom() + std::max(4, s(6));
	}

	// 3. Middle section: My Cloud Saves (3 horizontal cards when bound & valid, compact 44px banner otherwise)
	if (showSlotCards)
	{
		const int pad = std::max(6, s(8));
		const int titleH = std::max(13, s(16));
		const int gap = std::max(4, s(5));
		const int cardH = std::max(76, s(96));
		const int cardGap = std::max(6, s(8));
		out.topSection = {left, y, w, pad + titleH + gap + cardH + pad};
		const int innerX = left + pad;
		const int innerW = w - pad * 2;
		const int cardsY = out.topSection.y + pad + titleH + gap;
		const int cardW = (innerW - cardGap * 2) / 3;
		const int btnW = std::max(52, s(64));
		const int btnH = std::max(19, s(23));
		const int btnBotPad = std::max(4, s(6));
		for (int i = 0; i < 3; ++i)
		{
			const int cx = innerX + i * (cardW + cardGap);
			const int cw = (i == 2) ? (innerX + innerW - cx) : cardW;
			out.slotCards[i] = {cx, cardsY, cw, cardH};
			out.slotResumeButtons[i] = {cx + (cw - btnW) / 2, cardsY + cardH - btnH - btnBotPad, btnW, btnH};
		}
		out.bindKeyButton = {out.topSection.Right() - std::max(8, s(10)) - std::max(60, s(76)),
			out.topSection.y + std::max(4, s(5)), std::max(60, s(76)), std::max(18, s(22))};
	}
	else
	{
		const int bannerH = std::max(36, s(44));
		out.topSection = {left, y, w, bannerH};
		const int bindW = std::max(68, s(86));
		const int bindH = std::max(22, s(28));
		out.bindKeyButton = {out.topSection.Right() - std::max(6, s(8)) - bindW,
			out.topSection.y + (out.topSection.h - bindH) / 2, bindW, bindH};
	}
	y = out.topSection.Bottom() + std::max(4, s(6));

	// 4. Lower section: Resume by 8-char Save Code
	{
		const int pad = std::max(6, s(8));
		const int titleH = std::max(13, s(16));
		const int gap = std::max(4, s(5));
		const int inputH = std::max(24, s(30));
		const int toggleH = std::max(20, s(24));
		const int midGap = std::max(4, s(6));
		out.bottomSection = {left, y, w, pad + titleH + gap + inputH + midGap + toggleH + midGap};
		const int innerX = left + pad;
		const int innerW = w - pad * 2;
		const int row1Y = out.bottomSection.y + pad + titleH + gap;
		const int pasteW = std::max(68, s(84));
		const int loadW = std::max(86, s(108));
		const int hGap = std::max(6, s(8));
		out.loadCreateButton = {innerX + innerW - loadW, row1Y, loadW, inputH};
		out.pasteCodeButton = {out.loadCreateButton.x - hGap - pasteW, row1Y, pasteW, inputH};
		out.codeField = {innerX, row1Y, std::max(80, out.pasteCodeButton.x - innerX - hGap), inputH};

		const int row2Y = row1Y + inputH + midGap;
		const int checkSize = std::max(16, s(20));
		out.saveProgressCheckVisual = {innerX, row2Y + (toggleH - checkSize) / 2, checkSize, checkSize};
		out.saveProgressToggle = {innerX, row2Y, s(204), toggleH};
		out.saveProgressSuffix = {out.saveProgressToggle.Right() + std::max(3, s(4)), row2Y,
			std::max(0, innerX + innerW - (out.saveProgressToggle.Right() + std::max(3, s(4)))), toggleH};
	}
	y = out.bottomSection.Bottom() + std::max(4, s(5));

	// 5. Spectate permission row
	{
		const int labelW = s(72);
		const int rowH = std::max(20, s(24));
		const int checkSize = std::max(16, s(20));
		out.spectateLabel = {left, y, labelW - std::max(4, s(6)), rowH};
		const int ctrlX = left + labelW;
		out.spectateCheckVisual = {ctrlX, y + (rowH - checkSize) / 2, checkSize, checkSize};
		out.spectateCheckHit = {ctrlX, y, checkSize + std::max(6, s(8)) + s(88), rowH};
		out.spectateHint = {out.spectateCheckHit.Right() + std::max(3, s(4)), y,
			std::max(0, left + w - (out.spectateCheckHit.Right() + std::max(3, s(4)))), rowH};
		y += rowH;
	}

	if (hasStatus)
	{
		y += std::max(2, s(3));
		out.statusArea = {left, y, w, std::max(14, s(17))};
		y = out.statusArea.Bottom();
	}
	out.totalHeight = (y - contentTop) + std::max(2, s(2));
	return out;
}

struct KeyDialogLayout
{
	Box keyField;
	Box pasteButton;
	Box verifyButton;
	Box unbindButton;
	Box syncSection;
	Box syncStatusRow;
	Box syncButton;
	Box statusRow;
	Box hintRow;
};

inline KeyDialogLayout ComputeKeyDialogLayout(int contentLeft, int contentTop, int contentWidth,
	int buttonHeight, bool showProfileSync)
{
	KeyDialogLayout out;
	const int left = contentLeft + 14;
	const int width = contentWidth - 28;
	const int top = contentTop + 26;
	constexpr int pasteW = 90;
	out.keyField = {left, top + 6, std::max(80, width - pasteW - 8), 29};
	out.pasteButton = {left + width - pasteW, top, pasteW, buttonHeight};

	const int actionY = top + 48;
	const int halfW = (width - 10) / 2;
	out.verifyButton = {left, actionY, halfW, buttonHeight};
	out.unbindButton = {left + halfW + 10, actionY, width - halfW - 10, buttonHeight};

	int nextY = actionY + buttonHeight + 10;
	if (showProfileSync)
	{
		out.syncSection = {left, nextY, width, 54};
		constexpr int syncBtnW = 136;
		out.syncButton = {out.syncSection.Right() - syncBtnW - 6, out.syncSection.y + 7, syncBtnW, buttonHeight};
		out.syncStatusRow = {out.syncSection.x + 8, out.syncSection.y + 8,
			std::max(60, out.syncButton.x - out.syncSection.x - 14), 38};
		nextY = out.syncSection.Bottom() + 8;
	}
	out.statusRow = {left, nextY, width, 24};
	out.hintRow = {left, out.statusRow.Bottom() + 4, width, 28};
	return out;
}
} // namespace RelayCloudSaveLayout
