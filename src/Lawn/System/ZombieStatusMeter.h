#pragma once

#include "Lawn/Zombie.h"
#include "graphics/Graphics.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>

namespace ZombieStatusMeter
{
constexpr int Width = 36;
enum class Kind : uint8_t { Armor, Ice, Fire, Poison, Shock, None, Health, SunCharge, PlantHealth };

inline void DrawDeathMark(Sexy::Graphics& graphics, int x, int y, int marks)
{
	Sexy::Graphics draw(graphics);
	draw.SetColor(Sexy::Color(45, 15, 56));
	draw.FillRect(x - 5, y - 5, 11, 11);
	draw.SetColor(Sexy::Color(215, 119, 250));
	draw.DrawLine(x - 3, y - 3, x + 3, y + 3);
	draw.DrawLine(x + 3, y - 3, x - 3, y + 3);
	draw.FillRect(x - 5, y + 7, std::min(11, marks), 2);
}

struct Meter
{
	Kind kind = Kind::None;
	int filled = 0;
};

inline Kind ElementKindToMeter(ElementType theType)
{
	switch (theType)
	{
	case ElementType::Ice: return Kind::Ice;
	case ElementType::Fire: return Kind::Fire;
	case ElementType::Poison: return Kind::Poison;
	case ElementType::Shock: return Kind::Shock;
	default: return Kind::None;
	}
}

inline Sexy::Color MeterColor(Kind theKind)
{
	switch (theKind)
	{
	case Kind::PlantHealth: return Sexy::Color(126, 227, 106);
	case Kind::SunCharge: return Sexy::Color(255, 220, 70);
	case Kind::Health: return Sexy::Color(255, 115, 114);
	case Kind::Armor: return Sexy::Color(255, 203, 106);
	case Kind::Ice: return Sexy::Color(96, 200, 255);
	case Kind::Fire: return Sexy::Color(239, 73, 38);
	case Kind::Poison: return Sexy::Color(194, 117, 245);
	case Kind::Shock: return Sexy::Color(255, 224, 64);
	default: return Sexy::Color::White;
	}
}

inline Meter Read(const ZombieElementComponent& anElement)
{
	using Element = ZombieElementComponent;
	if (anElement.state == ElementState::Fatigue || anElement.type == ElementType::None)
		return {};

	const Kind aKind = ElementKindToMeter(anElement.type);
	int aDuration = 1;
	switch (anElement.type)
	{
	case ElementType::Ice:
		aDuration = anElement.frostbite ? Element::FrostbiteDuration : Element::IceDuration;
		break;
	case ElementType::Fire:
		aDuration = Element::FireDuration;
		break;
	case ElementType::Poison:
		aDuration = Element::PoisonDuration + anElement.poisonExtendedTicks;
		break;
	default:
		return {};
	}

	if (anElement.state == ElementState::Active)
		return {aKind, std::clamp((anElement.ticks * Width + aDuration - 1) / aDuration, 1, Width)};
	if (anElement.gaugeBp > 0)
		return {aKind, std::clamp((anElement.gaugeBp * Width + Element::FullGauge / 2) / Element::FullGauge, 1, Width)};
	return {};
}

inline Meter Read(const Zombie& theZombie)
{
	const Meter anActive = Read(theZombie.mElement);
	if (anActive.kind != Kind::None)
		return anActive;
	for (const auto& aSlot : theZombie.mElementSlots)
	{
		if (aSlot.mType != ElementType::None && aSlot.mGauge > 0.0f)
		{
			const Kind aKind = ElementKindToMeter(aSlot.mType);
			if (aKind != Kind::None)
				return {aKind, std::clamp(static_cast<int>(std::lround(aSlot.mGauge * Width / 100.0f)), 1, Width)};
		}
	}
	return {};
}

inline int ReadDual(const Zombie& theZombie, std::array<Meter, 2>& theOut)
{
	int aCount = 0;
	const Meter anActive = Read(theZombie.mElement);
	if (anActive.kind != Kind::None)
		theOut[aCount++] = anActive;
	for (const auto& aSlot : theZombie.mElementSlots)
	{
		if (aCount >= 2)
			break;
		if (aSlot.mType == ElementType::None || aSlot.mGauge <= 0.0f)
			continue;
		const Kind aKind = ElementKindToMeter(aSlot.mType);
		if (aKind == Kind::None)
			continue;
		if (aCount == 1 && theOut[0].kind == aKind)
			continue;
		theOut[aCount++] = {aKind, std::clamp(static_cast<int>(std::lround(aSlot.mGauge * Width / 100.0f)), 1, Width)};
	}
	return aCount;
}

inline void Draw(Sexy::Graphics& theGraphics, int theCenterX, int theY, Meter theMeter)
{
	if (theMeter.kind == Kind::None)
		return;
	const int x = theCenterX - Width / 2;
	const int height = theMeter.kind == Kind::Armor ? 3 : 2;
	theGraphics.SetColor(Sexy::Color(26, 25, 30));
	theGraphics.FillRect(x - 1, theY - 1, Width + 2, height + 2);
	theGraphics.SetColor(MeterColor(theMeter.kind));
	theGraphics.FillRect(x, theY, theMeter.filled, height);
}

inline void DrawDual(Sexy::Graphics& theGraphics, int theCenterX, int theY, std::span<const Meter> theMeters)
{
	if (theMeters.empty())
		return;
	if (theMeters.size() == 1)
	{
		Draw(theGraphics, theCenterX, theY, theMeters[0]);
		return;
	}
	const int x = theCenterX - Width / 2;
	constexpr int BarHeight = 3;
	constexpr int BarGap = 1;
	theGraphics.SetColor(Sexy::Color(26, 25, 30));
	theGraphics.FillRect(x - 1, theY - 1, Width + 2, BarHeight * 2 + BarGap + 2);
	for (size_t i = 0; i < 2; ++i)
	{
		if (theMeters[i].kind == Kind::None)
			continue;
		theGraphics.SetColor(MeterColor(theMeters[i].kind));
		theGraphics.FillRect(x, theY + static_cast<int>(i) * (BarHeight + BarGap), theMeters[i].filled, BarHeight);
	}
}

inline void DrawShockIcon(Sexy::Graphics& theGraphics, int theX, int theY)
{
	theGraphics.SetColor(Sexy::Color(255, 224, 64));
	theGraphics.DrawLine(theX + 3, theY, theX, theY + 5);
	theGraphics.DrawLine(theX, theY + 5, theX + 4, theY + 5);
	theGraphics.DrawLine(theX + 4, theY + 5, theX + 1, theY + 10);
	theGraphics.DrawLine(theX + 4, theY, theX + 1, theY + 5);
	theGraphics.DrawLine(theX + 1, theY + 5, theX + 5, theY + 5);
	theGraphics.DrawLine(theX + 5, theY + 5, theX + 2, theY + 10);
}
}
