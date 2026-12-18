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

struct ResumeDialogLayout
{
	Box topSection;
	std::array<Box, 3> slotCards;
	std::array<Box, 3> slotResumeButtons;
	Box bindKeyButton;
	Box bottomSection;
	Box codeField;
	Box pasteCodeButton;
	Box saveProgressToggle;
	std::array<Box, 3> targetSlotPills;
	Box loadCreateButton;
	Box statusArea;
};

inline ResumeDialogLayout ComputeResumeDialogLayout(int contentLeft, int contentTop, int contentWidth, bool showTargetSlots)
{
	ResumeDialogLayout out;
	const int left = contentLeft + 10;
	const int w = contentWidth - 20;
	out.topSection = {left, contentTop + 4, w, 152};
	out.bindKeyButton = {left + w - 122, out.topSection.y + 42, 112, 26};
	for (int i = 0; i < 3; ++i)
	{
		const int cardY = out.topSection.y + 24 + i * 41;
		out.slotCards[i] = {left + 8, cardY, w - 16, 37};
		out.slotResumeButtons[i] = {out.slotCards[i].Right() - 68, cardY + 6, 60, 25};
	}

	out.bottomSection = {left, out.topSection.Bottom() + 8, w, 134};
	const int codeY = out.bottomSection.y + 26;
	const int pasteW = 76;
	const int loadW = 120;
	out.loadCreateButton = {left + w - 8 - loadW, codeY, loadW, 28};
	out.pasteCodeButton = {out.loadCreateButton.x - 6 - pasteW, codeY, pasteW, 28};
	out.codeField = {left + 8, codeY, std::max(80, out.pasteCodeButton.x - (left + 8) - 6), 28};

	out.saveProgressToggle = {left + 8, codeY + 36, w - 16, 22};
	if (showTargetSlots)
	{
		const int pillY = out.saveProgressToggle.Bottom() + 6;
		const int pillGap = 6;
		const int pillW = (w - 16 - 2 * pillGap) / 3;
		for (int i = 0; i < 3; ++i)
			out.targetSlotPills[i] = {left + 8 + i * (pillW + pillGap), pillY, pillW, 24};
	}
	out.statusArea = {left, out.bottomSection.Bottom() + 6, w, 24};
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
