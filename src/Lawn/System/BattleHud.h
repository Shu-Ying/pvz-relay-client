#pragma once

#include "Lawn/Zombie.h"
#include "Resources.h"
#include "graphics/Font.h"
#include "graphics/Graphics.h"
#include "misc/Rect.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace BattleHud
{
inline const Sexy::Color COLOR_HUD_FRAME(28, 20, 16, 195);
inline const Sexy::Color COLOR_HUD_TROUGH(16, 12, 10, 165);
inline const Sexy::Color COLOR_BAR_HIGHLIGHT_H(255, 255, 255, 70);
inline const Sexy::Color COLOR_PLANT_HP_HIGH(0x5B, 0xD1, 0x4B);
inline const Sexy::Color COLOR_PLANT_HP_MID(0xF2, 0xC9, 0x4C);
inline const Sexy::Color COLOR_PLANT_HP_LOW(0xEB, 0x57, 0x57);
inline const Sexy::Color COLOR_PUMPKIN_ARMOR(0xF2, 0x99, 0x4A);
inline const Sexy::Color COLOR_CARRIER_WARN(0x9E, 0x7B, 0x56);
inline const Sexy::Color COLOR_ZOMBIE_HP(0xE5, 0x53, 0x53);
inline const Sexy::Color COLOR_ARMOR_T1(0xCF, 0xD8, 0xDC);
inline const Sexy::Color COLOR_ARMOR_T1_ALT(0x90, 0xA4, 0xAE);
inline const Sexy::Color COLOR_ARMOR_T2(0xD9, 0xA7, 0x60);
inline const Sexy::Color COLOR_ELEM_FIRE(0xFF, 0x6B, 0x35);
inline const Sexy::Color COLOR_ELEM_ICE(0x4F, 0xC3, 0xF7);
inline const Sexy::Color COLOR_ELEM_POISON(0xBA, 0x68, 0xC8);
inline const Sexy::Color COLOR_ELEM_SHOCK(0xFF, 0xEE, 0x58);
inline const Sexy::Color COLOR_CARD_BG(20, 16, 14, 215);
inline const Sexy::Color COLOR_CARD_BORDER(185, 165, 145, 130);
inline const Sexy::Color COLOR_HOVER_HIGHLIGHT(255, 245, 210, 235);
inline const Sexy::Color COLOR_BOSS_FRAME(32, 34, 38, 225);
inline const Sexy::Color COLOR_BOSS_TICK(0xF2, 0xD0, 0x6B);
inline const Sexy::Color COLOR_BOSS_P1(0xD6, 0x45, 0x45);
inline const Sexy::Color COLOR_BOSS_P2(0xE8, 0x64, 0x3A);
inline const Sexy::Color COLOR_BOSS_P3(0xFF, 0x3B, 0x5C);
inline const Sexy::Color COLOR_EXECUTE_THRESHOLD(196, 120, 255);
inline const Sexy::Color COLOR_SUN_CRIT(255, 220, 70);
inline const Sexy::Color COLOR_CARD_TEXT(0xF5, 0xF5, 0xF5);
inline const Sexy::Color COLOR_REACTION_TICK(255, 255, 255, 210);
inline const Sexy::Color COLOR_BOSS_REACTION_TICK(255, 255, 255, 220);
inline const Sexy::Color COLOR_BTN_HOVER(52, 40, 30, 235);
inline const Sexy::Color COLOR_BTN_ACTIVE(76, 54, 28, 240);
inline const Sexy::Color COLOR_BTN_ICON_NORMAL(0xF5, 0xE6, 0xC8);
inline const Sexy::Color COLOR_BTN_HIGHLIGHT_TOP(255, 255, 255, 45);
inline const Sexy::Color COLOR_WARN_SHADOW(24, 16, 12, 175);
inline const Sexy::Color COLOR_WARN_ICE_HI(0xE1, 0xF5, 0xFE);
inline const Sexy::Color COLOR_WARN_FIRE_HI(0xFF, 0xD5, 0x4F);
inline const Sexy::Color COLOR_P1(0xFF, 0xB7, 0x4D);
inline const Sexy::Color COLOR_P1_BG(42, 30, 16, 225);
inline const Sexy::Color COLOR_P2(0x4F, 0xC3, 0xF7);
inline const Sexy::Color COLOR_P2_BG(16, 32, 46, 225);

inline Sexy::Color PlayerIdentityColor(int playerNum)
{
	return playerNum == 2 ? COLOR_P2 : COLOR_P1;
}

inline Sexy::Color PlayerBadgeBgColor(int playerNum)
{
	return playerNum == 2 ? COLOR_P2_BG : COLOR_P1_BG;
}

inline Sexy::Color BlendToWhite(const Sexy::Color& col, float factor, int alpha)
{
	const float k = std::clamp(factor, 0.0f, 1.0f);
	return Sexy::Color(
		static_cast<int>(std::lround(col.mRed + (255 - col.mRed) * k)),
		static_cast<int>(std::lround(col.mGreen + (255 - col.mGreen) * k)),
		static_cast<int>(std::lround(col.mBlue + (255 - col.mBlue) * k)),
		std::clamp(alpha, 0, 255));
}

inline Sexy::Color PlantHpColor(float ratio)
{
	if (ratio > 0.60f)
		return COLOR_PLANT_HP_HIGH;
	if (ratio >= 0.30f)
		return COLOR_PLANT_HP_MID;
	return COLOR_PLANT_HP_LOW;
}

inline Sexy::Color ElementColor(ElementType type)
{
	switch (type)
	{
	case ElementType::Fire:   return COLOR_ELEM_FIRE;
	case ElementType::Ice:    return COLOR_ELEM_ICE;
	case ElementType::Poison: return COLOR_ELEM_POISON;
	case ElementType::Shock:  return COLOR_ELEM_SHOCK;
	default:                  return Sexy::Color::White;
	}
}

inline Sexy::Color BossPhaseColor(int phase)
{
	if (phase >= 3)
		return COLOR_BOSS_P3;
	if (phase == 2)
		return COLOR_BOSS_P2;
	return COLOR_BOSS_P1;
}

// Non-overlapping horizontal strips to prevent alpha double-blending at corners/center.
// r = 1 for HP/element bar frames; r = 2 for hover cards and Zomboss vertical bar.
inline void DrawBeveledRect(Sexy::Graphics* g, int x, int y, int w, int h, int r, const Sexy::Color& col)
{
	if (w <= 0 || h <= 0)
		return;
	Sexy::Graphics draw(*g);
	draw.SetColor(col);
	if (r <= 0 || w <= r * 2 || h <= r * 2)
	{
		draw.FillRect(x, y, w, h);
		return;
	}
	if (r == 1)
	{
		draw.FillRect(x + 1, y,         w - 2, 1);
		draw.FillRect(x,     y + 1,     w,     h - 2);
		draw.FillRect(x + 1, y + h - 1, w - 2, 1);
	}
	else // r == 2
	{
		draw.FillRect(x + 2, y,         w - 4, 1);
		draw.FillRect(x + 1, y + 1,     w - 2, 1);
		draw.FillRect(x,     y + 2,     w,     h - 4);
		draw.FillRect(x + 1, y + h - 2, w - 2, 1);
		draw.FillRect(x + 2, y + h - 1, w - 4, 1);
	}
}

// 1px beveled outline for Mode A cards and hover target highlight.
inline void DrawBeveledOutline(Sexy::Graphics* g, int x, int y, int w, int h, int r, const Sexy::Color& col)
{
	if (w <= r * 2 || h <= r * 2)
		return;
	Sexy::Graphics draw(*g);
	draw.SetColor(col);
	draw.FillRect(x + r,     y,         w - 2 * r, 1);         // top
	draw.FillRect(x + r,     y + h - 1, w - 2 * r, 1);         // bottom
	draw.FillRect(x,         y + r,     1,         h - 2 * r); // left
	draw.FillRect(x + w - 1, y + r,     1,         h - 2 * r); // right
	if (r == 2)
	{
		draw.FillRect(x + 1,     y + 1,     1, 1);
		draw.FillRect(x + w - 2, y + 1,     1, 1);
		draw.FillRect(x + 1,     y + h - 2, 1, 1);
		draw.FillRect(x + w - 2, y + h - 2, 1, 1);
	}
}

// 2px L-shaped corner brackets with 1px dark brown shadow backing (non-overlapping strips).
inline void DrawLCornerBrackets(Sexy::Graphics* g, int x, int y, int w, int h, int len,
	const Sexy::Color& brightCol, const Sexy::Color& shadowCol)
{
	if (w <= 4 || h <= 4 || len <= 2)
		return;
	constexpr int t = 2;
	const int aLen = std::min({len, w / 2, h / 2});
	if (aLen <= t)
		return;

	Sexy::Graphics draw(*g);
	// 1. 1px dark brown shadow backing (non-overlapping horizontal + vertical legs).
	draw.SetColor(shadowCol);
	// Top-left
	draw.FillRect(x - 1, y - 1, aLen + 2, t + 2);
	draw.FillRect(x - 1, y + t + 1, t + 2, aLen - t);
	// Top-right
	draw.FillRect(x + w - aLen - 1, y - 1, aLen + 2, t + 2);
	draw.FillRect(x + w - t - 1, y + t + 1, t + 2, aLen - t);
	// Bottom-left
	draw.FillRect(x - 1, y + h - t - 1, aLen + 2, t + 2);
	draw.FillRect(x - 1, y + h - aLen - 1, t + 2, aLen - t);
	// Bottom-right
	draw.FillRect(x + w - aLen - 1, y + h - t - 1, aLen + 2, t + 2);
	draw.FillRect(x + w - t - 1, y + h - aLen - 1, t + 2, aLen - t);

	// 2. Bright L-corner brackets (non-overlapping horizontal + vertical legs).
	draw.SetColor(brightCol);
	// Top-left
	draw.FillRect(x, y, aLen, t);
	draw.FillRect(x, y + t, t, aLen - t);
	// Top-right
	draw.FillRect(x + w - aLen, y, aLen, t);
	draw.FillRect(x + w - t, y + t, t, aLen - t);
	// Bottom-left
	draw.FillRect(x, y + h - t, aLen, t);
	draw.FillRect(x, y + h - aLen, t, aLen - t);
	// Bottom-right
	draw.FillRect(x + w - aLen, y + h - t, aLen, t);
	draw.FillRect(x + w - t, y + h - aLen, t, aLen - t);
}

// 1P / 2P identity badge (standard 24x14, mini 20x12).
inline void DrawPlayerBadge(Sexy::Graphics* g, int x, int y, int playerNum, bool mini = false)
{
	const int w = mini ? 20 : 24;
	const int h = mini ? 12 : 14;
	const Sexy::Color mainCol = PlayerIdentityColor(playerNum);
	const Sexy::Color bgCol = PlayerBadgeBgColor(playerNum);

	DrawBeveledRect(g, x, y, w, h, 1, bgCol);
	DrawBeveledOutline(g, x, y, w, h, 1, mainCol);

	Sexy::Graphics textG(*g);
	Sexy::_Font* font = Sexy::FONT_PICO129;
	const char* label = playerNum == 2 ? "2P" : "1P";
	const int textW = font->StringWidth(label);
	const int textH = font->GetHeight();
	const int textX = x + (w - textW) / 2;
	const int textY = y + (h - textH) / 2 + font->GetAscent();
	textG.SetFont(font);
	textG.SetColor(mainCol);
	textG.DrawString(label, textX, textY);
}

// 1px black-outlined string helper for crisp legibility over bright grass.
inline void DrawOutlinedString(Sexy::Graphics* g, std::string_view text, int x, int y,
	Sexy::_Font* font, const Sexy::Color& fillCol, int align = 0)
{
	if (text.empty() || !font)
		return;
	const int textW = font->StringWidth(text);
	int drawX = x;
	if (align == 1) // center
		drawX = x - textW / 2;
	else if (align == 2) // right
		drawX = x - textW;
	Sexy::Graphics textG(*g);
	textG.SetFont(font);
	textG.SetColor(Sexy::Color::Black);
	textG.DrawString(text, drawX - 1, y);
	textG.DrawString(text, drawX + 1, y);
	textG.DrawString(text, drawX, y - 1);
	textG.DrawString(text, drawX, y + 1);
	textG.SetColor(fillCol);
	textG.DrawString(text, drawX, y);
}

// Horizontal progress bar fill with trough background and 1px top highlight.
inline void DrawHBarFill(Sexy::Graphics* g, int x, int y, int w, int h, float ratio, const Sexy::Color& fillCol, int executePercent = 0)
{
	if (w <= 0 || h <= 0)
		return;
	Sexy::Graphics draw(*g);
	draw.SetColor(COLOR_HUD_TROUGH);
	draw.FillRect(x, y, w, h);
	const float clamped = std::clamp(ratio, 0.0f, 1.0f);
	if (clamped <= 0.0f)
		return;
	const int fillW = std::clamp(std::max(1, static_cast<int>(std::lround(w * clamped))), 0, w);
	if (fillW <= 0)
		return;
	draw.SetColor(fillCol);
	draw.FillRect(x, y, fillW, h);
	if (executePercent > 0)
	{
		const int execW = std::clamp(std::max(1, w * executePercent / 100), 0, fillW);
		if (execW > 0)
		{
			draw.SetColor(COLOR_EXECUTE_THRESHOLD);
			draw.FillRect(x, y, execW, h);
		}
	}
	if (h >= 2)
	{
		draw.SetColor(COLOR_BAR_HIGHLIGHT_H);
		draw.FillRect(x, y, fillW, 1);
	}
}

// Beveled countdown capsule (width 84px, text + 3px progress bar, red <= 5s).
inline void DrawCountdownCapsule(Sexy::Graphics* g, int centerX, int topY, int seconds, float ratio, const std::string& label, Sexy::_Font* font = nullptr)
{
	constexpr int capW = 84;
	constexpr int capH = 24;
	const int x = centerX - capW / 2;
	const bool urgent = seconds <= 5;
	const Sexy::Color accent = urgent ? COLOR_PLANT_HP_LOW : COLOR_BOSS_TICK;

	DrawBeveledRect(g, x, topY, capW, capH, 2, COLOR_CARD_BG);
	DrawBeveledOutline(g, x, topY, capW, capH, 2, urgent ? COLOR_PLANT_HP_LOW : COLOR_CARD_BORDER);

	if (!font)
		font = Sexy::FONT_CONTINUUMBOLD14;
	if (font)
	{
		Sexy::Graphics textG(*g);
		const int textW = font->StringWidth(label);
		textG.SetFont(font);
		textG.SetColor(urgent ? COLOR_PLANT_HP_LOW : COLOR_CARD_TEXT);
		textG.DrawString(label, x + (capW - textW) / 2, topY + 14);
	}

	DrawHBarFill(g, x + 6, topY + capH - 5, capW - 12, 3, ratio, accent);
}

struct ElementReadout
{
	ElementType type = ElementType::None;
	float ratio = 0.0f;
	int percent = 0;
	int activeTicks = 0;

	std::string PlantHoverText() const
	{
		auto text = std::to_string(percent) + "%";
		if (type == ElementType::Fire && activeTicks > 0)
			text += " " + std::to_string(activeTicks / 100) + "." + std::to_string(100 + activeTicks % 100).substr(1) + "s";
		return text;
	}
};

inline bool ReadElementComponent(const ZombieElementComponent& elem, ElementReadout& out)
{
	using Element = ZombieElementComponent;
	if (elem.state == ElementState::Fatigue || elem.type == ElementType::None)
		return false;

	int duration = 1;
	switch (elem.type)
	{
	case ElementType::Ice:
		duration = elem.frostbite ? Element::FrostbiteDuration : Element::IceDuration;
		break;
	case ElementType::Fire:
		duration = Element::FireDuration;
		break;
	case ElementType::Poison:
		duration = Element::PoisonDuration + elem.poisonExtendedTicks;
		break;
	default:
		return false;
	}

	if (elem.state == ElementState::Active && elem.ticks > 0)
	{
		const float r = std::clamp(static_cast<float>(elem.ticks) / std::max(1, duration), 0.0f, 1.0f);
		out = {elem.type, r, std::clamp(static_cast<int>(std::lround(r * 100.0f)), 1, 100), elem.ticks};
		return true;
	}
	if (elem.gaugeBp > 0)
	{
		const float r = std::clamp(static_cast<float>(elem.gaugeBp) / static_cast<float>(Element::FullGauge), 0.0f, 1.0f);
		out = {elem.type, r, std::clamp(static_cast<int>(std::lround(r * 100.0f)), 1, 100)};
		return true;
	}
	return false;
}

struct PlantTrack
{
	int height;
	float ratio;
	Sexy::Color color;
};

struct PlantTrackInput
{
	int hp = 0;
	int maxHp = 0;
	int armor = 0;
	int maxArmor = 0;
	bool present = false;

	bool IsFull() const
	{
		if (!present)
			return true;
		if (hp < maxHp)
			return false;
		if (maxArmor > 0 && armor < maxArmor)
			return false;
		return true;
	}
};

struct PlantCellTrackConfig
{
	PlantTrackInput carrier;
	PlantTrackInput pumpkin;
	PlantTrackInput main;
	bool mainIsBonkChoy = false;
	int bonkEnergy = 0;
	bool bonkPulse = false;
	int sunCritChargePercent = 0;
};

// Single source of truth for multi-layer tile HP/armor/charge track assembly (used by local Board & spectator ReplicaWorld).
inline int BuildPlantCellTracks(const PlantCellTrackConfig& cfg, std::array<PlantTrack, 6>& outTracks)
{
	int count = 0;
	const bool carrierDamaged = cfg.carrier.present && cfg.carrier.maxHp > 0 && cfg.carrier.hp < cfg.carrier.maxHp;

	if (cfg.pumpkin.present && cfg.pumpkin.maxHp > 0)
	{
		if (cfg.mainIsBonkChoy && cfg.pumpkin.armor > 0 && cfg.pumpkin.maxArmor > 0)
			outTracks[count++] = {3, static_cast<float>(cfg.pumpkin.armor) / static_cast<float>(cfg.pumpkin.maxArmor), COLOR_PUMPKIN_ARMOR};
		const float pumpkinRatio = static_cast<float>(cfg.pumpkin.hp) / static_cast<float>(cfg.pumpkin.maxHp);
		if (cfg.main.present && cfg.main.maxHp > 0)
		{
			outTracks[count++] = {3, pumpkinRatio, COLOR_PUMPKIN_ARMOR};
			if (cfg.mainIsBonkChoy && cfg.main.armor > 0 && cfg.main.maxArmor > 0)
				outTracks[count++] = {3, static_cast<float>(cfg.main.armor) / static_cast<float>(cfg.main.maxArmor), COLOR_PUMPKIN_ARMOR};
			const float mainRatio = static_cast<float>(cfg.main.hp) / static_cast<float>(cfg.main.maxHp);
			outTracks[count++] = {4, mainRatio, PlantHpColor(mainRatio)};
		}
		else
		{
			outTracks[count++] = {4, pumpkinRatio, COLOR_PUMPKIN_ARMOR};
		}
		if (carrierDamaged)
		{
			const float carrierRatio = static_cast<float>(cfg.carrier.hp) / static_cast<float>(cfg.carrier.maxHp);
			outTracks[count++] = {2, carrierRatio, COLOR_CARRIER_WARN};
		}
	}
	else if (cfg.main.present && cfg.main.maxHp > 0)
	{
		if (cfg.main.armor > 0 && cfg.main.maxArmor > 0)
		{
			const float armorRatio = static_cast<float>(cfg.main.armor) / static_cast<float>(cfg.main.maxArmor);
			outTracks[count++] = {3, armorRatio, COLOR_PUMPKIN_ARMOR};
		}
		const float mainRatio = static_cast<float>(cfg.main.hp) / static_cast<float>(cfg.main.maxHp);
		outTracks[count++] = {4, mainRatio, PlantHpColor(mainRatio)};
		if (carrierDamaged)
		{
			const float carrierRatio = static_cast<float>(cfg.carrier.hp) / static_cast<float>(cfg.carrier.maxHp);
			outTracks[count++] = {2, carrierRatio, COLOR_CARRIER_WARN};
		}
	}
	else if (cfg.carrier.present && cfg.carrier.maxHp > 0)
	{
		const float carrierRatio = static_cast<float>(cfg.carrier.hp) / static_cast<float>(cfg.carrier.maxHp);
		outTracks[count++] = {4, carrierRatio, PlantHpColor(carrierRatio)};
	}

	if (cfg.mainIsBonkChoy && cfg.bonkEnergy > 0 && count < 6)
	{
		outTracks[count++] = {cfg.bonkPulse ? 3 : 2, static_cast<float>(cfg.bonkEnergy) / 10000.0f, COLOR_SUN_CRIT};
	}
	if (cfg.sunCritChargePercent > 0 && count < 4)
	{
		outTracks[count++] = {2, static_cast<float>(cfg.sunCritChargePercent) / 100.0f, COLOR_SUN_CRIT};
	}
	return count;
}

inline Sexy::Rect ComputePlantCellFrameRect(int centerX, int anchorY, std::span<const PlantTrack> tracks, int innerW = 42)
{
	if (tracks.empty())
		return {};
	int sumTrackH = 0;
	for (const auto& tr : tracks)
		sumTrackH += tr.height;
	const int frameW = innerW + 2;
	const int frameH = sumTrackH + (static_cast<int>(tracks.size()) - 1) + 2;
	return Sexy::Rect(centerX - frameW / 2, anchorY - frameH, frameW, frameH);
}

inline void DrawPlantCellTracks(Sexy::Graphics* g, const Sexy::Rect& frame, std::span<const PlantTrack> tracks, int firstTrack = 0)
{
	if (tracks.empty() || firstTrack < 0 || firstTrack >= static_cast<int>(tracks.size()))
		return;
	const int innerW = frame.mWidth - 2;
	int visibleH = 2;
	for (int i = firstTrack; i < static_cast<int>(tracks.size()); ++i)
		visibleH += tracks[static_cast<size_t>(i)].height + (i > firstTrack ? 1 : 0);
	const int visibleY = frame.mY + frame.mHeight - visibleH;
	DrawBeveledRect(g, frame.mX, visibleY, frame.mWidth, visibleH, 1, COLOR_HUD_FRAME);
	int cursorY = visibleY + 1;
	for (int i = firstTrack; i < static_cast<int>(tracks.size()); ++i)
	{
		const auto& tr = tracks[static_cast<size_t>(i)];
		DrawHBarFill(g, frame.mX + 1, cursorY, innerW, tr.height, tr.ratio,
			tr.height == 3 && tr.color == COLOR_SUN_CRIT ? Sexy::Color(255, 255, 210) : tr.color);
		cursorY += tr.height + 1;
	}
}

struct PlantCell
{
	int row, col;
	Sexy::Rect bounds, frame;
	bool full;
	Plant* carrier;
	Plant* pumpkin;
	Plant* main;
	std::array<PlantTrack, 6> tracks;
	int trackCount;
	std::array<ElementReadout, 2> elements;
	int elementCount;
};

inline void DrawHelmetSegments(Sexy::Graphics* g, int x, int y, int width, std::span<const float> ratios)
{
	const int count = static_cast<int>(ratios.size());
	if (!count)
		return;
	const int available = width - count + 1;
	for (int i = 0; i < count; ++i)
	{
		const int w = available / count + (i == 0 ? available % count : 0);
		DrawHBarFill(g, x, y, w, 3, ratios[i], i % 2 ? COLOR_ARMOR_T1_ALT : COLOR_ARMOR_T1);
		x += w + 1;
	}
}

inline int ReadZombieElements(const Zombie& zombie, std::array<ElementReadout, 2>& out)
{
	int count = 0;
	ElementReadout active{};
	if (ReadElementComponent(zombie.mElement, active))
		out[count++] = active;

	for (const auto& slot : zombie.mElementSlots)
	{
		if (count >= 2)
			break;
		if (slot.mType == ElementType::None || slot.mGauge <= 0.0f)
			continue;
		if (count == 1 && out[0].type == slot.mType)
			continue;
		const float r = std::clamp(slot.mGauge / 100.0f, 0.0f, 1.0f);
		out[count++] = {slot.mType, r, std::clamp(static_cast<int>(std::lround(slot.mGauge)), 1, 100)};
	}
	return count;
}

// Floating dual element bar placed 2px above the main HP/armor frame.
// Returns the top Y of the element bar frame (or mainFrameY if nothing was drawn).
inline int DrawDualElementBar(Sexy::Graphics* g, int mainFrameX, int mainFrameY, int innerW, std::span<const ElementReadout> elems)
{
	if (elems.empty() || innerW <= 0)
		return mainFrameY;

	constexpr int innerH = 3;
	constexpr int frameH = innerH + 2; // 5px total
	const int frameW = innerW + 2;
	const int frameX = mainFrameX;
	const int frameY = mainFrameY - 2 - frameH;

	DrawBeveledRect(g, frameX, frameY, frameW, frameH, 1, COLOR_HUD_FRAME);
	const int innerX = frameX + 1;
	const int innerY = frameY + 1;

	if (elems.size() == 1)
	{
		DrawHBarFill(g, innerX, innerY, innerW, innerH, elems[0].ratio, ElementColor(elems[0].type));
	}
	else
	{
		const int leftW = (innerW - 2) / 2;
		const int rightW = innerW - 2 - leftW;
		DrawHBarFill(g, innerX, innerY, leftW, innerH, elems[0].ratio, ElementColor(elems[0].type));
		const int rightX = innerX + leftW + 2;
		DrawHBarFill(g, rightX, innerY, rightW, innerH, elems[1].ratio, ElementColor(elems[1].type));
		if (rightW > 0)
		{
			const int tickX = std::clamp(rightX + static_cast<int>(std::lround(rightW * 0.35f)), rightX, rightX + rightW - 1);
			Sexy::Graphics tickG(*g);
			tickG.SetColor(COLOR_REACTION_TICK);
			tickG.FillRect(tickX, innerY, 1, innerH);
		}
	}
	return frameY;
}

struct HoverRow
{
	Sexy::Color swatch;
	std::string text;
};

struct HoverTooltipState
{
	bool active = false;
	bool placeLeftOfAnchor = false;
	bool isPlantCell = false;
	int plantRow = -1;
	int plantCol = -1;
	int anchorCenterX = 0;
	int topSlotY = 0;
	int mainFrameBottomY = 0;
	int leftAnchorX = 0;
	int leftAnchorCenterY = 0;
	Sexy::Rect highlightFrame{};
	int highlightRadius = 1;
	std::vector<HoverRow> rows;

	void Clear()
	{
		active = false;
		placeLeftOfAnchor = false;
		isPlantCell = false;
		plantRow = -1;
		plantCol = -1;
		rows.clear();
	}
};

struct DockedPlantButtonState
{
	bool active = false;
	int row = -1;
	int col = -1;
	Sexy::Rect cardRect{};
	Sexy::Rect buttonRect{};
	Sexy::Rect bridgeRect{};

	void Clear()
	{
		active = false;
		row = -1;
		col = -1;
		cardRect = {};
		buttonRect = {};
		bridgeRect = {};
	}
};

constexpr int InfoButtonSize = 16;
constexpr int InfoButtonGap = 2;

inline Sexy::Rect ComputeHoverCardRect(const HoverTooltipState& tip, int screenW, int screenH)
{
	if (!tip.active || tip.rows.empty())
		return {};

	Sexy::_Font* font = Sexy::FONT_PICO129;
	constexpr int padding = 4;
	constexpr int swatchW = 3;
	constexpr int swatchH = 9;
	constexpr int swatchGap = 4;
	constexpr int rowH = 12;
	constexpr int rowGap = 2;

	int maxTextW = 0;
	for (const auto& row : tip.rows)
		maxTextW = std::max(maxTextW, font->StringWidth(row.text));

	const int rowCount = static_cast<int>(tip.rows.size());
	const int cardW = padding * 2 + swatchW + swatchGap + maxTextW;
	const int cardH = padding * 2 + rowCount * rowH + (rowCount - 1) * rowGap;

	int cardX = 0;
	int cardY = 0;
	if (tip.placeLeftOfAnchor)
	{
		cardX = std::clamp(tip.leftAnchorX - 6 - cardW, 4, std::max(4, screenW - cardW - 4));
		cardY = std::clamp(tip.leftAnchorCenterY - cardH / 2, 4, std::max(4, screenH - cardH - 4));
	}
	else
	{
		cardX = std::clamp(tip.anchorCenterX - cardW / 2, 4, std::max(4, screenW - cardW - 4));
		cardY = tip.topSlotY - 4 - cardH;
		if (cardY < 4)
			cardY = std::min(tip.mainFrameBottomY + 4, std::max(4, screenH - cardH - 4));
	}
	return Sexy::Rect(cardX, cardY, cardW, cardH);
}

inline Sexy::Rect ComputeDockedInfoButtonRect(const Sexy::Rect& cardRect, int screenW, int screenH)
{
	int btnX = cardRect.mX + cardRect.mWidth + InfoButtonGap;
	if (btnX + InfoButtonSize > screenW - 4)
		btnX = std::max(4, cardRect.mX - InfoButtonGap - InfoButtonSize);
	const int btnY = std::clamp(cardRect.mY + (cardRect.mHeight - InfoButtonSize) / 2, 4, std::max(4, screenH - InfoButtonSize - 4));
	return Sexy::Rect(btnX, btnY, InfoButtonSize, InfoButtonSize);
}

inline void DrawInfoButton(Sexy::Graphics* g, const Sexy::Rect& rect, bool hovered, bool active)
{
	if (rect.mWidth <= 0 || rect.mHeight <= 0)
		return;
	Sexy::Graphics draw(*g);
	const Sexy::Color& bgCol = active ? COLOR_BTN_ACTIVE : (hovered ? COLOR_BTN_HOVER : COLOR_CARD_BG);
	const Sexy::Color& borderCol = (active || hovered) ? COLOR_HOVER_HIGHLIGHT : COLOR_CARD_BORDER;
	const Sexy::Color& iconCol = (active || hovered) ? Sexy::Color::White : COLOR_BTN_ICON_NORMAL;

	DrawBeveledRect(&draw, rect.mX, rect.mY, rect.mWidth, rect.mHeight, 2, bgCol);
	DrawBeveledOutline(&draw, rect.mX, rect.mY, rect.mWidth, rect.mHeight, 2, borderCol);
	if (rect.mWidth > 4 && rect.mHeight > 2)
	{
		draw.SetColor(COLOR_BTN_HIGHLIGHT_TOP);
		draw.FillRect(rect.mX + 2, rect.mY + 1, rect.mWidth - 4, 1);
	}

	// Pixel-crisp centered "i" icon (16x16 -> cx = x + 7, topY = y + 4).
	const int cx = rect.mX + (rect.mWidth - 2) / 2;
	const int topY = rect.mY + (rect.mHeight - 8) / 2;
	draw.SetColor(iconCol);
	draw.FillRect(cx, topY, 2, 2);           // top dot
	draw.FillRect(cx, topY + 3, 2, 5);       // vertical stem
	draw.FillRect(cx - 1, topY + 7, 4, 1);   // subtle bottom foot
}

inline void DrawHoverTooltip(Sexy::Graphics* g, const HoverTooltipState& tip, int screenW, int screenH)
{
	if (!tip.active || tip.rows.empty())
		return;

	const Sexy::Rect cardRect = ComputeHoverCardRect(tip, screenW, screenH);
	if (cardRect.mWidth <= 0 || cardRect.mHeight <= 0)
		return;

	Sexy::Graphics card(*g);
	Sexy::_Font* font = Sexy::FONT_PICO129;
	constexpr int padding = 4;
	constexpr int swatchW = 3;
	constexpr int swatchH = 9;
	constexpr int swatchGap = 4;
	constexpr int rowH = 12;
	constexpr int rowGap = 2;
	const int rowCount = static_cast<int>(tip.rows.size());

	DrawBeveledRect(&card, cardRect.mX, cardRect.mY, cardRect.mWidth, cardRect.mHeight, 2, COLOR_CARD_BG);
	DrawBeveledOutline(&card, cardRect.mX, cardRect.mY, cardRect.mWidth, cardRect.mHeight, 2, COLOR_CARD_BORDER);

	card.SetFont(font);
	const int fontH = font->GetHeight();
	const int fontAscent = font->GetAscent();
	const int textOffsetY = (rowH - fontH) / 2 + fontAscent;

	for (int i = 0; i < rowCount; ++i)
	{
		const int rowY = cardRect.mY + padding + i * (rowH + rowGap);
		card.SetColor(tip.rows[i].swatch);
		card.FillRect(cardRect.mX + padding, rowY + (rowH - swatchH) / 2, swatchW, swatchH);
		card.SetColor(COLOR_CARD_TEXT);
		card.DrawString(tip.rows[i].text, cardRect.mX + padding + swatchW + swatchGap, rowY + textOffsetY);
	}
}
}
