#pragma once

#include "Lawn/Zombie.h"
#include "graphics/Graphics.h"

#include <algorithm>
#include <cstdint>

namespace ZombieStatusMeter
{
constexpr int Width = 36;
enum class Kind : uint8_t { Armor, Ice, Fire, Poison, None };

struct Meter
{
	Kind kind = Kind::None;
	int filled = 0;
};

inline Meter Read(const ZombieElementComponent& anElement)
{
	using Element = ZombieElementComponent;
	if (anElement.state == ElementState::Fatigue || anElement.type == ElementType::None)
		return {};

	Kind aKind;
	int aDuration;
	switch (anElement.type)
	{
	case ElementType::Ice:
		aKind = Kind::Ice;
		aDuration = anElement.frostbite ? Element::FrostbiteDuration : Element::IceDuration;
		break;
	case ElementType::Fire:
		aKind = Kind::Fire;
		aDuration = Element::FireDuration;
		break;
	case ElementType::Poison:
		aKind = Kind::Poison;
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
	return Read(theZombie.mElement);
}

inline void Draw(Sexy::Graphics& theGraphics, int theCenterX, int theY, Meter theMeter)
{
	if (theMeter.kind == Kind::None)
		return;
	const int x = theCenterX - Width / 2;
	const int height = theMeter.kind == Kind::Armor ? 3 : 2;
	theGraphics.SetColor(Sexy::Color(26, 25, 30));
	theGraphics.FillRect(x - 1, theY - 1, Width + 2, height + 2);
	switch (theMeter.kind)
	{
	case Kind::Armor: theGraphics.SetColor(Sexy::Color(255, 203, 106)); break;
	case Kind::Ice: theGraphics.SetColor(Sexy::Color(96, 200, 255)); break;
	case Kind::Fire: theGraphics.SetColor(Sexy::Color(239, 73, 38)); break;
	case Kind::Poison: theGraphics.SetColor(Sexy::Color(194, 117, 245)); break;
	case Kind::None: return;
	}
	theGraphics.FillRect(x, theY, theMeter.filled, height);
}
}
