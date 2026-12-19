#pragma once

#include <algorithm>

namespace CoopHudLayout
{
inline constexpr int SunWidth = 54;
inline constexpr int EndCapWidth = 7;
inline constexpr int CardWidth = 50;
inline constexpr int CardHeight = 70;
inline constexpr int ToolWidth = 48;
inline constexpr int Gap = 2;
inline constexpr int MenuX = 730;
inline constexpr int MenuWidth = 68;

struct TopHudLayout
{
	int screenLeft;
	int screenRight;
	int p1Count;
	int p2Count;
	int coopX;
	int coopGap;
	int cardPitch;
	bool glove;

	constexpr bool IsWide() const { return screenLeft < 0; }
	constexpr int RightAnchor(int legacy) const { return IsWide() ? screenRight - 16 : legacy; }
	constexpr int SoloShift() const { return -std::clamp(-screenLeft - 12, 0, 100); }
	constexpr int BankWidth(int owner) const { return SunWidth + (owner ? p2Count : p1Count) * cardPitch + EndCapWidth; }
	constexpr int BankX(int owner) const { return owner ? ToolX(0) + ToolWidth + (glove ? ToolWidth : 0) + coopGap : coopX; }
	constexpr int ToolX(int owner) const { return BankX(owner) + BankWidth(owner) + Gap; }
	constexpr int CardX(int owner, int order) const { return BankX(owner) + SunWidth + order * cardPitch; }
	constexpr int End() const { return ToolX(1) + ToolWidth; }
};

constexpr TopHudLayout ForViewport(int count, int left, int right, bool glove = false)
{
	constexpr int defaultGap = 32;
	constexpr int minimumGap = 16;
	const int fixedWidth = (glove ? ToolWidth : 0) + 2 * (SunWidth + EndCapWidth + Gap + ToolWidth);
	const int coopX = left + 12;
	TopHudLayout layout{left, right, (count + 1) / 2, count / 2, coopX, defaultGap, CardWidth, glove};
	const int available = layout.RightAnchor(MenuX + MenuWidth) - MenuWidth - 12 - coopX;
	layout.coopGap = std::clamp(available - fixedWidth - count * CardWidth, minimumGap, defaultGap);
	if (count > 0)
		layout.cardPitch = std::clamp((available - fixedWidth - layout.coopGap) / count, 1, CardWidth);
	return layout;
}
}
