#pragma once

#include <algorithm>
#include <array>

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

struct MainMenuRelayGraveLayout
{
	// Normalized slab regions measured from cropped 2x assets/ui/main_menu_relay_grave.png (216x278).
	static constexpr int LogicalWidth = 108;
	static constexpr int LogicalHeight = 139;
	static constexpr float TrackOffsetX = 221.0f; // 71 + 221 = 292 at idle
	static constexpr float TrackOffsetY = 261.0f; // 41 + 261 = 302 at idle
	static constexpr float UpperU0 = 0.130f;
	static constexpr float UpperV0 = 0.264f;
	static constexpr float UpperU1 = 0.880f;
	static constexpr float UpperV1 = 0.506f;
	static constexpr float LowerU0 = 0.142f;
	static constexpr float LowerV0 = 0.522f;
	static constexpr float LowerU1 = 0.866f;
	static constexpr float LowerV1 = 0.766f;
	static constexpr int WaterBubbleOffsetX = 58;
	static constexpr int WaterBubbleOffsetY = -34;

	Box graveRect;
	Box onlineSlab;
	Box cloudSlab;
};

inline MainMenuRelayGraveLayout ComputeMainMenuRelayGraveLayout(int graveX, int graveY)
{
	MainMenuRelayGraveLayout out;
	const int w = MainMenuRelayGraveLayout::LogicalWidth;
	const int h = MainMenuRelayGraveLayout::LogicalHeight;
	out.graveRect = {graveX, graveY, w, h};
	const int u0x = graveX + static_cast<int>(w * MainMenuRelayGraveLayout::UpperU0 + 0.5f);
	const int u0y = graveY + static_cast<int>(h * MainMenuRelayGraveLayout::UpperV0 + 0.5f);
	const int u1x = graveX + static_cast<int>(w * MainMenuRelayGraveLayout::UpperU1 + 0.5f);
	const int u1y = graveY + static_cast<int>(h * MainMenuRelayGraveLayout::UpperV1 + 0.5f);
	out.onlineSlab = {u0x, u0y, u1x - u0x, u1y - u0y};
	const int l0x = graveX + static_cast<int>(w * MainMenuRelayGraveLayout::LowerU0 + 0.5f);
	const int l0y = graveY + static_cast<int>(h * MainMenuRelayGraveLayout::LowerV0 + 0.5f);
	const int l1x = graveX + static_cast<int>(w * MainMenuRelayGraveLayout::LowerU1 + 0.5f);
	const int l1y = graveY + static_cast<int>(h * MainMenuRelayGraveLayout::LowerV1 + 0.5f);
	out.cloudSlab = {l0x, l0y, l1x - l0x, l1y - l0y};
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
	bool showSlotCards, bool hasStatus)
{
	ResumeDialogLayout out;
	const int left = contentLeft + 8;
	const int w = std::max(360, contentWidth - 16);
	int y = contentTop;

	// 1. Top compact Server & Key Status Bar (34px)
	{
		out.statusBar = {left, y, w, 34};
		constexpr int btnW = 86;
		constexpr int btnH = 24;
		out.keyActionButton = {out.statusBar.Right() - 8 - btnW,
			out.statusBar.y + (out.statusBar.h - btnH) / 2, btnW, btnH};
		out.statusPill = {out.statusBar.x + 10, out.statusBar.y,
			std::max(80, out.keyActionButton.x - out.statusBar.x - 18), out.statusBar.h};
		y = out.statusBar.Bottom() + 6;
	}

	// 2. Upper section: Cross-device Progress Sync (44px)
	{
		out.syncSection = {left, y, w, 44};
		constexpr int btnW = 86;
		constexpr int btnH = 28;
		out.syncNowButton = {out.syncSection.Right() - 8 - btnW,
			out.syncSection.y + (out.syncSection.h - btnH) / 2, btnW, btnH};
		out.syncTextArea = {out.syncSection.x + 10, out.syncSection.y + 4,
			std::max(80, out.syncNowButton.x - out.syncSection.x - 18), out.syncSection.h - 8};
		y = out.syncSection.Bottom() + 6;
	}

	// 3. Middle section: My Cloud Saves (3 horizontal cards when bound & valid, compact 44px banner otherwise)
	if (showSlotCards)
	{
		constexpr int pad = 8;
		constexpr int titleH = 16;
		constexpr int gap = 5;
		constexpr int cardH = 96;
		constexpr int cardGap = 8;
		out.topSection = {left, y, w, pad + titleH + gap + cardH + pad};
		const int innerX = left + pad;
		const int innerW = w - pad * 2;
		const int cardsY = out.topSection.y + pad + titleH + gap;
		const int cardW = (innerW - cardGap * 2) / 3;
		for (int i = 0; i < 3; ++i)
		{
			const int cx = innerX + i * (cardW + cardGap);
			const int cw = (i == 2) ? (innerX + innerW - cx) : cardW;
			out.slotCards[i] = {cx, cardsY, cw, cardH};
			constexpr int btnW = 64;
			constexpr int btnH = 23;
			out.slotResumeButtons[i] = {cx + (cw - btnW) / 2, cardsY + cardH - btnH - 6, btnW, btnH};
		}
		out.bindKeyButton = {out.topSection.Right() - 10 - 76, out.topSection.y + 5, 76, 22};
	}
	else
	{
		out.topSection = {left, y, w, 44};
		constexpr int bindW = 86;
		constexpr int bindH = 28;
		out.bindKeyButton = {out.topSection.Right() - 8 - bindW,
			out.topSection.y + (out.topSection.h - bindH) / 2, bindW, bindH};
	}
	y = out.topSection.Bottom() + 6;

	// 4. Lower section: Resume by 8-char Save Code
	{
		constexpr int pad = 8;
		constexpr int titleH = 16;
		constexpr int gap = 5;
		constexpr int inputH = 30;
		constexpr int toggleH = 24;
		out.bottomSection = {left, y, w, pad + titleH + gap + inputH + 6 + toggleH + 6};
		const int innerX = left + pad;
		const int innerW = w - pad * 2;
		const int row1Y = out.bottomSection.y + pad + titleH + gap;
		constexpr int pasteW = 84;
		constexpr int loadW = 108;
		constexpr int hGap = 8;
		out.loadCreateButton = {innerX + innerW - loadW, row1Y, loadW, inputH};
		out.pasteCodeButton = {out.loadCreateButton.x - hGap - pasteW, row1Y, pasteW, inputH};
		out.codeField = {innerX, row1Y, std::max(80, out.pasteCodeButton.x - innerX - hGap), inputH};

		const int row2Y = row1Y + inputH + 6;
		out.saveProgressCheckVisual = {innerX, row2Y + (toggleH - 20) / 2, 20, 20};
		out.saveProgressToggle = {innerX, row2Y, 204, toggleH};
		out.saveProgressSuffix = {out.saveProgressToggle.Right() + 4, row2Y,
			std::max(0, innerX + innerW - (out.saveProgressToggle.Right() + 4)), toggleH};
	}
	y = out.bottomSection.Bottom() + 5;

	// 5. Spectate permission row
	{
		constexpr int labelW = 72;
		constexpr int rowH = 24;
		out.spectateLabel = {left, y, labelW - 6, rowH};
		const int ctrlX = left + labelW;
		out.spectateCheckVisual = {ctrlX, y + (rowH - 20) / 2, 20, 20};
		out.spectateCheckHit = {ctrlX, y, 20 + 8 + 88, rowH};
		out.spectateHint = {out.spectateCheckHit.Right() + 4, y,
			std::max(0, left + w - (out.spectateCheckHit.Right() + 4)), rowH};
		y += rowH;
	}

	if (hasStatus)
	{
		y += 3;
		out.statusArea = {left, y, w, 17};
		y = out.statusArea.Bottom();
	}
	out.totalHeight = (y - contentTop) + 2;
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
