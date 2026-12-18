#pragma once

#include "../System/BattleHud.h"
#include "../System/RelayCloudSaveLayout.h"
#include "../../Resources.h"
#include "GameButton.h"
#include "SexyAppBase.h"
#include "graphics/Font.h"
#include "graphics/Graphics.h"
#include "graphics/SysFont.h"
#include "widget/EditWidget.h"
#include <algorithm>
#include <memory>
#include <string>
#include <string_view>

namespace RelaySlateUi
{
using Box = RelayCloudSaveLayout::Box;

namespace Colors
{
inline constexpr Sexy::Color PanelBg(24, 31, 44, 235);
inline constexpr Sexy::Color PanelBorder(68, 82, 108, 255);
inline constexpr Sexy::Color PanelInnerShadow(12, 16, 24, 180);

inline constexpr Sexy::Color CardBg(30, 38, 54, 245);
inline constexpr Sexy::Color CardBorder(76, 92, 120, 255);
inline constexpr Sexy::Color InputFocusBg(34, 42, 58, 250);
inline constexpr Sexy::Color GoldBorder(232, 186, 84, 255);
inline constexpr Sexy::Color SelectedCardBg(64, 54, 34, 235);

inline constexpr Sexy::Color GoldBtnBg(146, 108, 42, 245);
inline constexpr Sexy::Color GoldBtnHover(172, 128, 52, 255);
inline constexpr Sexy::Color GoldBtnPressed(126, 92, 34, 255);
inline constexpr Sexy::Color GoldBtnBorder(245, 215, 110, 255);
inline constexpr Sexy::Color GoldBtnText(255, 246, 214, 255);

inline constexpr Sexy::Color SlateBtnBg(46, 56, 76, 245);
inline constexpr Sexy::Color SlateBtnHover(62, 76, 102, 255);
inline constexpr Sexy::Color SlateBtnPressed(36, 44, 62, 255);
inline constexpr Sexy::Color SlateBtnBorder(96, 114, 148, 255);
inline constexpr Sexy::Color SlateBtnText(232, 238, 248, 255);

inline constexpr Sexy::Color DangerBtnBg(58, 34, 38, 240);
inline constexpr Sexy::Color DangerBtnHover(78, 42, 48, 255);
inline constexpr Sexy::Color DangerBtnBorder(186, 98, 106, 255);
inline constexpr Sexy::Color DangerBtnText(255, 214, 217, 255);

inline constexpr Sexy::Color DisabledBg(28, 34, 46, 165);
inline constexpr Sexy::Color DisabledBorder(60, 70, 88, 165);
inline constexpr Sexy::Color DisabledText(130, 142, 162, 185);

inline constexpr Sexy::Color TextTitle(245, 215, 110, 255);
inline constexpr Sexy::Color TextPrimary(242, 246, 252, 255);
inline constexpr Sexy::Color TextSecondary(154, 168, 190, 255);
inline constexpr Sexy::Color StatusText(216, 226, 240, 255);
inline constexpr Sexy::Color MutedLightText(200, 211, 228, 255);
inline constexpr Sexy::Color TextGreen(92, 224, 122, 255);
inline constexpr Sexy::Color TextCoral(255, 107, 107, 255);
inline constexpr Sexy::Color TextShadow(10, 14, 22, 210);

inline constexpr Sexy::Color StatusPillBg(34, 43, 60, 240);
inline constexpr Sexy::Color StatusPillBorder(82, 98, 128, 255);
inline constexpr Sexy::Color GoldPillBg(232, 186, 84, 245);
inline constexpr Sexy::Color GoldPillText(30, 24, 16, 255);
} // namespace Colors

namespace Detail
{
inline std::unique_ptr<Sexy::SysFont> LoadUprightFont(int pixelSize, bool bold)
{
	if (!Sexy::gSexyAppBase)
		return nullptr;
	constexpr const char* kFontPaths[] = {
		"data/chat.ttf",
		"C:/Windows/Fonts/msyh.ttc",
		"C:/Windows/Fonts/simsun.ttc",
		"/system/fonts/NotoSansCJK-Regular.ttc",
		"/system/fonts/NotoSansSC-Regular.otf",
		"C:/Windows/Fonts/arial.ttf",
		"/system/fonts/Roboto-Regular.ttf",
	};
	for (const char* path : kFontPaths)
	{
		if (auto font = Sexy::SysFont::Load(Sexy::gSexyAppBase, path, pixelSize, bold, false, false, false))
			return font;
	}
	return nullptr;
}

inline Sexy::_Font* CachedUprightFont(int slot, int pixelSize, bool bold, Sexy::_Font* fallback)
{
	static std::unique_ptr<Sexy::SysFont> sFonts[3];
	static bool sAttempted[3] = {false, false, false};
	if (!sAttempted[slot])
	{
		sAttempted[slot] = true;
		sFonts[slot] = LoadUprightFont(pixelSize, bold);
	}
	return sFonts[slot] ? static_cast<Sexy::_Font*>(sFonts[slot].get()) : fallback;
}
} // namespace Detail

inline Sexy::_Font* BodyFont()
{
	return Detail::CachedUprightFont(0, 13, false, Sexy::FONT_BRIANNETOD12);
}

inline Sexy::_Font* HeadingFont()
{
	return Detail::CachedUprightFont(1, 15, true, Sexy::FONT_BRIANNETOD16);
}

inline Sexy::_Font* ButtonFont()
{
	return Detail::CachedUprightFont(2, 16, true, Sexy::FONT_BRIANNETOD16);
}

inline int BaselineY(int y, int h, Sexy::_Font* font)
{
	if (!font)
		return y + h / 2;
	const int ascent = font->GetAscent();
	const int descent = std::max(0, font->GetDescent());
	return y + (h + ascent - descent) / 2;
}

inline std::string TruncateUtf8(std::string_view text, Sexy::_Font* font, int maxWidth)
{
	if (!font || maxWidth <= 0 || text.empty())
		return {};
	std::string full(text);
	if (font->StringWidth(full) <= maxWidth)
		return full;
	const std::string ellipsis = "...";
	const int ellW = font->StringWidth(ellipsis);
	if (ellW >= maxWidth)
		return ellipsis;
	std::size_t best = 0;
	std::size_t i = 0;
	while (i < text.size())
	{
		unsigned char c = static_cast<unsigned char>(text[i]);
		std::size_t step = 1;
		if ((c & 0xE0) == 0xC0) step = 2;
		else if ((c & 0xF0) == 0xE0) step = 3;
		else if ((c & 0xF8) == 0xF0) step = 4;
		if (i + step > text.size())
			step = text.size() - i;
		std::string candidate(text.substr(0, i + step));
		if (font->StringWidth(candidate) + ellW > maxWidth)
			break;
		best = i + step;
		i += step;
	}
	return std::string(text.substr(0, best)) + ellipsis;
}

inline std::string TruncateUtf8Bytes(std::string_view text, std::size_t maxBytes)
{
	if (text.size() <= maxBytes)
		return std::string(text);
	std::size_t i = 0;
	std::size_t best = 0;
	while (i < text.size())
	{
		unsigned char c = static_cast<unsigned char>(text[i]);
		std::size_t step = 1;
		if ((c & 0xE0) == 0xC0) step = 2;
		else if ((c & 0xF0) == 0xE0) step = 3;
		else if ((c & 0xF8) == 0xF0) step = 4;
		if (i + step > maxBytes)
			break;
		i += step;
		best = i;
	}
	return std::string(text.substr(0, best));
}

// Draws a completely closed beveled box where inner fill NEVER overwrites the border pixels,
// ensuring top, bottom, left, and right edges have identical brightness at all DPI/scales.
inline void DrawClosedBeveledBox(Sexy::Graphics* g, const Box& box, int radius,
	const Sexy::Color& fillCol, const Sexy::Color& borderCol, int borderThickness = 1, bool topInnerShadow = false)
{
	if (!g || box.w <= 2 || box.h <= 2)
		return;
	const int r = std::clamp(radius, 0, 2);
	const int t = std::clamp(borderThickness, 1, 2);
	Sexy::Graphics draw(*g);

	// 1. Inner fill strictly inset by 1px so it never overlaps outer border pixels
	const Box inner{box.x + 1, box.y + 1, std::max(0, box.w - 2), std::max(0, box.h - 2)};
	if (!inner.Empty())
	{
		BattleHud::DrawBeveledRect(&draw, inner.x, inner.y, inner.w, inner.h, std::max(0, r - 1), fillCol);
		if (topInnerShadow && inner.w > 2 && inner.h > 2)
		{
			draw.SetColor(Colors::PanelInnerShadow);
			draw.FillRect(inner.x + 1, inner.y, std::max(0, inner.w - 2), 1);
			draw.FillRect(inner.x, inner.y + 1, 1, std::max(0, inner.h - 2));
		}
	}

	// 2. Crisp closed outer border (all 4 sides + beveled corners)
	draw.SetColor(borderCol);
	// Top & bottom edges
	draw.FillRect(box.x + r, box.y, std::max(0, box.w - 2 * r), t);
	draw.FillRect(box.x + r, box.y + box.h - t, std::max(0, box.w - 2 * r), t);
	// Left & right edges
	draw.FillRect(box.x, box.y + r, t, std::max(0, box.h - 2 * r));
	draw.FillRect(box.x + box.w - t, box.y + r, t, std::max(0, box.h - 2 * r));
	if (r >= 1)
	{
		// Connect corner pixels cleanly for r=1 or r=2
		draw.FillRect(box.x + 1, box.y + 1, 1, 1);
		draw.FillRect(box.x + box.w - 2, box.y + 1, 1, 1);
		draw.FillRect(box.x + 1, box.y + box.h - 2, 1, 1);
		draw.FillRect(box.x + box.w - 2, box.y + box.h - 2, 1, 1);
	}
}

inline void DrawFilledDot6(Sexy::Graphics* g, int x, int y, const Sexy::Color& color)
{
	if (!g)
		return;
	g->SetColor(color);
	g->FillRect(x + 1, y, 4, 1);
	g->FillRect(x, y + 1, 6, 4);
	g->FillRect(x + 1, y + 5, 4, 1);
}

inline void DrawTextClipped(Sexy::Graphics* g, std::string_view text, Sexy::_Font* font,
	const Sexy::Color& color, const Box& box, DrawStringJustification align = DS_ALIGN_LEFT, bool shadow = false)
{
	if (!g || !font || text.empty() || box.Empty())
		return;
	const std::string fitted = TruncateUtf8(text, font, box.w);
	if (fitted.empty())
		return;
	Sexy::Graphics textG(*g);
	textG.ClipRect(box.x, box.y - 2, box.w, box.h + 4);
	const int baseY = BaselineY(box.y, box.h, font);
	int drawX = box.x;
	if (align == DS_ALIGN_CENTER)
		drawX = box.x + box.w / 2;
	else if (align == DS_ALIGN_RIGHT)
		drawX = box.Right();
	if (shadow)
		PvzpDrawString(&textG, fitted, drawX + 1, baseY + 1, font, Colors::TextShadow, align);
	PvzpDrawString(&textG, fitted, drawX, baseY, font, color, align);
}

inline void DrawSecondaryPanel(Sexy::Graphics* g, const Box& box, bool goldBorder = false)
{
	if (!g || box.Empty())
		return;
	DrawClosedBeveledBox(g, box, 2, Colors::PanelBg,
		goldBorder ? Colors::GoldBorder : Colors::PanelBorder, goldBorder ? 2 : 1, true);
}

inline void DrawCard(Sexy::Graphics* g, const Box& box, bool selected, bool hovered, bool enabled)
{
	if (!g || box.Empty())
		return;
	const Sexy::Color bg = !enabled ? Colors::DisabledBg
		: selected ? Colors::SelectedCardBg
		: hovered ? Sexy::Color(38, 48, 68, 248) : Colors::CardBg;
	const Sexy::Color border = !enabled ? Colors::DisabledBorder
		: selected ? Colors::GoldBorder
		: hovered ? Sexy::Color(112, 134, 170, 255) : Colors::CardBorder;
	DrawClosedBeveledBox(g, box, 2, bg, border, (enabled && selected) ? 2 : 1, false);
}

inline void DrawSlateButton(Sexy::Graphics* g, const Box& box, std::string_view label,
	bool primaryGold, bool hovered, bool enabled, Sexy::_Font* font = nullptr, bool pressed = false)
{
	if (!g || box.Empty())
		return;
	if (!font)
		font = BodyFont();
	const Sexy::Color bg = !enabled ? Colors::DisabledBg
		: primaryGold ? (pressed ? Colors::GoldBtnPressed : hovered ? Colors::GoldBtnHover : Colors::GoldBtnBg)
		: (pressed ? Colors::SlateBtnPressed : hovered ? Colors::SlateBtnHover : Colors::SlateBtnBg);
	const Sexy::Color border = !enabled ? Colors::DisabledBorder
		: primaryGold ? Colors::GoldBtnBorder : Colors::SlateBtnBorder;
	const Sexy::Color textCol = !enabled ? Colors::DisabledText
		: primaryGold ? Colors::GoldBtnText : Colors::SlateBtnText;
	DrawClosedBeveledBox(g, box, 2, bg, border, 1, false);
	if (enabled && !pressed && box.w > 4)
	{
		g->SetColor(primaryGold ? Sexy::Color(255, 232, 156, 55) : Sexy::Color(160, 182, 218, 35));
		g->FillRect(box.x + 2, box.y + 1, box.w - 4, 1);
	}
	DrawTextClipped(g, label, font, textCol, {box.x + 4, box.y + (pressed ? 1 : 0), std::max(1, box.w - 8), box.h},
		DS_ALIGN_CENTER, enabled);
}

inline void DrawDangerButton(Sexy::Graphics* g, const Box& box, std::string_view label, bool hovered, bool enabled)
{
	if (!g || box.Empty())
		return;
	const Sexy::Color bg = !enabled ? Colors::DisabledBg : hovered ? Colors::DangerBtnHover : Colors::DangerBtnBg;
	const Sexy::Color border = !enabled ? Colors::DisabledBorder : Colors::DangerBtnBorder;
	const Sexy::Color textCol = !enabled ? Colors::DisabledText : Colors::DangerBtnText;
	DrawClosedBeveledBox(g, box, 2, bg, border, 1, false);
	DrawTextClipped(g, label, BodyFont(), textCol, {box.x + 4, box.y, std::max(1, box.w - 8), box.h},
		DS_ALIGN_CENTER, enabled);
}

inline void DrawStatusPill(Sexy::Graphics* g, const Box& box, std::string_view text, bool showGreenDot = false)
{
	if (!g || box.Empty())
		return;
	DrawClosedBeveledBox(g, box, 2, Colors::StatusPillBg, Colors::StatusPillBorder, 1, false);
	if (showGreenDot)
	{
		const int dotX = box.x + 8;
		const int dotY = box.y + (box.h - 6) / 2;
		DrawFilledDot6(g, dotX, dotY, Colors::TextGreen);
		DrawTextClipped(g, text, BodyFont(), Colors::StatusText,
			{dotX + 10, box.y, std::max(1, box.Right() - (dotX + 10) - 8), box.h}, DS_ALIGN_LEFT, false);
	}
	else
	{
		DrawTextClipped(g, text, BodyFont(), Colors::StatusText,
			{box.x + 8, box.y, std::max(1, box.w - 16), box.h}, DS_ALIGN_CENTER, false);
	}
}

inline void DrawGoldBadge(Sexy::Graphics* g, const Box& box, std::string_view text)
{
	if (!g || box.Empty())
		return;
	BattleHud::DrawBeveledRect(g, box.x, box.y, box.w, box.h, 2, Colors::GoldPillBg);
	DrawTextClipped(g, text, BodyFont(), Colors::GoldPillText,
		{box.x + 3, box.y, std::max(1, box.w - 6), box.h}, DS_ALIGN_CENTER, false);
}

inline void StyleEditWidget(Sexy::EditWidget* widget)
{
	if (!widget)
		return;
	widget->SetFont(HeadingFont());
	widget->mColors.mBkg = Sexy::Color(0, 0, 0, 0);
	widget->mColors.mOutline = Sexy::Color(0, 0, 0, 0);
	widget->mColors.mText = Colors::TextPrimary;
	widget->mColors.mHilite = Sexy::Color(74, 102, 148, 220);
	widget->mColors.mHiliteText = Sexy::Color::White;
}

inline void PositionEditWidget(Sexy::EditWidget* widget, const Box& box)
{
	if (!widget)
		return;
	const int insetX = 10;
	const int insetY = 5;
	widget->Resize(box.x + insetX, box.y + insetY, std::max(24, box.w - insetX * 2), std::max(18, box.h - insetY * 2));
}

inline void DrawInputBox(Sexy::Graphics* g, const Box& box, Sexy::EditWidget* widget,
	std::string_view placeholder, bool focused)
{
	if (!g || box.Empty())
		return;
	const Sexy::Color bg = focused ? Colors::InputFocusBg : Colors::CardBg;
	const Sexy::Color border = focused ? Colors::GoldBorder : Colors::CardBorder;
	DrawClosedBeveledBox(g, box, 2, bg, border, focused ? 2 : 1, true);
	if (widget && widget->mString.empty() && !placeholder.empty())
	{
		// When focused & empty, shift placeholder right to box.x + 16 (>= 4px clear of cursor at box.x + 10)
		const int phX = box.x + (focused ? 16 : 10);
		DrawTextClipped(g, placeholder, BodyFont(), Colors::TextSecondary,
			{phX, box.y, std::max(1, box.Right() - phX - 10), box.h}, DS_ALIGN_LEFT, false);
	}
}

inline void DrawThickSegment(Sexy::Graphics* g, int x0, int y0, int x1, int y1, int thickness, const Sexy::Color& color)
{
	g->SetColor(color);
	const int dx = x1 - x0;
	const int dy = y1 - y0;
	const int steps = std::max(std::abs(dx), std::abs(dy));
	if (steps <= 0)
	{
		g->FillRect(x0 - thickness / 2, y0 - thickness / 2, thickness, thickness);
		return;
	}
	for (int i = 0; i <= steps; ++i)
	{
		const int px = x0 + dx * i / steps;
		const int py = y0 + dy * i / steps;
		g->FillRect(px - thickness / 2, py - thickness / 2, thickness, thickness);
	}
}

inline void DrawVectorCheckbox(Sexy::Graphics* g, const Box& visualBox, bool checked, bool hovered, bool enabled)
{
	if (!g || visualBox.Empty())
		return;
	const Sexy::Color bg = !enabled ? Colors::DisabledBg
		: checked ? Sexy::Color(26, 44, 38, 245)
		: hovered ? Sexy::Color(38, 48, 66, 245) : Colors::CardBg;
	const Sexy::Color border = !enabled ? Colors::DisabledBorder
		: checked ? Colors::TextGreen
		: hovered ? Colors::GoldBorder : Colors::CardBorder;
	DrawClosedBeveledBox(g, visualBox, 2, bg, border, 1, true);
	if (checked)
	{
		const Sexy::Color checkCol = enabled ? Colors::TextGreen : Colors::DisabledText;
		const int x1 = visualBox.x + visualBox.w * 22 / 100;
		const int y1 = visualBox.y + visualBox.h * 52 / 100;
		const int x2 = visualBox.x + visualBox.w * 43 / 100;
		const int y2 = visualBox.y + visualBox.h * 74 / 100;
		const int x3 = visualBox.x + visualBox.w * 80 / 100;
		const int y3 = visualBox.y + visualBox.h * 27 / 100;
		DrawThickSegment(g, x1, y1, x2, y2, 3, checkCol);
		DrawThickSegment(g, x2, y2, x3, y3, 3, checkCol);
	}
}

struct ArrowSwitcherLayout
{
	Box frame;
	Box leftBtn;
	Box rightBtn;
	Box valueBox;
};

inline ArrowSwitcherLayout ComputeArrowSwitcher(const Box& frame)
{
	ArrowSwitcherLayout out;
	out.frame = frame;
	const int btnH = std::max(20, frame.h - 2);
	const int btnW = std::min(32, std::max(24, frame.w / 4));
	out.leftBtn = {frame.x + 1, frame.y + 1, btnW, btnH};
	out.rightBtn = {frame.Right() - 1 - btnW, frame.y + 1, btnW, btnH};
	out.valueBox = {out.leftBtn.Right() + 2, frame.y + 1,
		std::max(1, out.rightBtn.x - out.leftBtn.Right() - 4), btnH};
	return out;
}

inline void DrawFilledTriangle(Sexy::Graphics* g, int x0, int y0, int x1, int y1, int x2, int y2, const Sexy::Color& color)
{
	Sexy::Point pts[3] = {{x0, y0}, {x1, y1}, {x2, y2}};
	g->SetColor(color);
	g->PolyFill(pts, 3);
}

inline void DrawArrowSwitcher(Sexy::Graphics* g, const ArrowSwitcherLayout& layout,
	std::string_view valueText, bool canDecrement, bool canIncrement,
	bool leftHovered, bool rightHovered, bool enabled,
	std::string_view greenPrefix = {}, std::string_view whiteSuffix = {})
{
	if (!g || layout.frame.Empty())
		return;
	DrawClosedBeveledBox(g, layout.frame, 2,
		enabled ? Colors::CardBg : Colors::DisabledBg,
		enabled ? Colors::CardBorder : Colors::DisabledBorder, 1, true);

	auto drawArrowBtn = [&](const Box& btn, bool isLeft, bool active, bool hovered)
	{
		const bool canClick = enabled && active;
		const Sexy::Color btnBg = !canClick ? Colors::DisabledBg
			: hovered ? Colors::SlateBtnHover : Colors::SlateBtnBg;
		const Sexy::Color btnBorder = !canClick ? Colors::DisabledBorder
			: hovered ? Colors::GoldBorder : Colors::SlateBtnBorder;
		const Sexy::Color triCol = !canClick ? Colors::DisabledText
			: hovered ? Colors::TextTitle : Colors::TextPrimary;
		DrawClosedBeveledBox(g, btn, 2, btnBg, btnBorder, 1, false);
		const int cx = btn.x + btn.w / 2;
		const int cy = btn.y + btn.h / 2;
		if (isLeft)
			DrawFilledTriangle(g, cx - 5, cy, cx + 4, cy - 5, cx + 4, cy + 5, triCol);
		else
			DrawFilledTriangle(g, cx + 5, cy, cx - 4, cy - 5, cx - 4, cy + 5, triCol);
	};

	drawArrowBtn(layout.leftBtn, true, canDecrement, leftHovered);
	drawArrowBtn(layout.rightBtn, false, canIncrement, rightHovered);

	Sexy::_Font* font = HeadingFont();
	if (!greenPrefix.empty() && enabled)
	{
		const std::string pStr(greenPrefix);
		const std::string sStr(whiteSuffix);
		const int pW = font->StringWidth(pStr);
		const int sW = font->StringWidth(sStr);
		constexpr int numUnitGap = 4;
		const int totalW = pW + (sStr.empty() ? 0 : (numUnitGap + sW));
		const int startX = layout.valueBox.x + (layout.valueBox.w - totalW) / 2;
		const int baseY = BaselineY(layout.valueBox.y, layout.valueBox.h, font);
		Sexy::Graphics textG(*g);
		textG.ClipRect(layout.valueBox.x, layout.valueBox.y - 2, layout.valueBox.w, layout.valueBox.h + 4);
		PvzpDrawString(&textG, pStr, startX, baseY, font, Colors::TextGreen, DS_ALIGN_LEFT);
		if (!sStr.empty())
			PvzpDrawString(&textG, sStr, startX + pW + numUnitGap, baseY, font, Colors::TextPrimary, DS_ALIGN_LEFT);
	}
	else
	{
		DrawTextClipped(g, valueText, font, enabled ? Colors::TextPrimary : Colors::DisabledText,
			layout.valueBox, DS_ALIGN_CENTER, false);
	}
}

// Draws a native stone button texture with custom upright text (#F5D76E gold primary or #F2F6FC white secondary).
inline void DrawCustomStoneButton(Sexy::Graphics* g, LawnStoneButton* btn, bool primaryGold)
{
	if (!g || !btn || !btn->mVisible || btn->mWidth <= 0)
		return;
	const bool isDown = btn->IsButtonDown();
	DrawStoneButton(g, btn->mX, btn->mY, btn->mWidth, btn->mHeight, isDown, btn->mIsOver, "");
	const Sexy::Color textCol = btn->mDisabled ? Colors::DisabledText
		: primaryGold ? Colors::TextTitle : Colors::TextPrimary;
	DrawTextClipped(g, btn->mLabel, ButtonFont(), textCol,
		{btn->mX + 8, btn->mY + (isDown ? 1 : 0), std::max(1, btn->mWidth - 16), btn->mHeight},
		DS_ALIGN_CENTER, !btn->mDisabled);
}

inline void DrawCustomStoneButton(Sexy::Graphics* g, const std::unique_ptr<LawnStoneButton>& btn, bool primaryGold)
{
	DrawCustomStoneButton(g, btn.get(), primaryGold);
}

inline void StyleStoneButton(LawnStoneButton* btn, bool primaryGold)
{
	if (!btn)
		return;
	const Sexy::Color col = primaryGold ? Colors::TextTitle : Colors::TextPrimary;
	btn->mColors.mLabel = col;
	btn->mColors.mLabelHilite = primaryGold ? Sexy::Color(255, 240, 165) : Sexy::Color::White;
}

inline void StyleStoneButton(const std::unique_ptr<LawnStoneButton>& btn, bool primaryGold)
{
	StyleStoneButton(btn.get(), primaryGold);
}
} // namespace RelaySlateUi
