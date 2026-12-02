#pragma once

#include "Lawn/Zombie.h"
#include "graphics/Graphics.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace ZombieStatusMeter
{
constexpr int Width = 36;
enum class Kind : uint8_t { Armor, FreezeCharge, Frozen, Burn, None };

struct Meter
{
	Kind kind = Kind::None;
	int filled = 0;
};

inline Meter Read(const Zombie& theZombie)
{
	const auto& aBurn = theZombie.mBurnState;
	if (aBurn.mTicksLeft > 0)
		return {Kind::Burn, std::clamp((aBurn.mTicksLeft * Width + BurnState::Duration - 1) / BurnState::Duration, 1, Width)};
	if (theZombie.mIceTrapCounter > 0)
		return {Kind::Frozen, Width};
	if (aBurn.mMeterBp > 0)
		return {Kind::Burn, std::clamp((aBurn.mMeterBp * Width + BurnState::FullMeter / 2) / BurnState::FullMeter, 1, Width)};
	if (theZombie.mFreezeMeter > 0.0f)
	{
		const auto aFraction = std::clamp(theZombie.mFreezeMeter, 0.0f, 1.0f);
		return {Kind::FreezeCharge, std::max(1, static_cast<int>(std::lround(aFraction * Width)))};
	}
	return {};
}

inline void Draw(Sexy::Graphics& theGraphics, int theCenterX, int theY, Meter theMeter)
{
	const int x = theCenterX - Width / 2;
	const int height = theMeter.kind == Kind::Armor ? 3 : 2;
	theGraphics.SetColor(Sexy::Color(26, 25, 30));
	theGraphics.FillRect(x - 1, theY - 1, Width + 2, height + 2);
	if (theMeter.kind == Kind::Burn)
	{
		theGraphics.SetColor(Sexy::Color(255, 211, 73));
		theGraphics.FillRect(x, theY, theMeter.filled, 1);
		theGraphics.SetColor(Sexy::Color(239, 73, 38));
		theGraphics.FillRect(x, theY + 1, theMeter.filled, 1);
		return;
	}

	theGraphics.SetColor(theMeter.kind == Kind::Armor ? Sexy::Color(255, 203, 106) :
		theMeter.kind == Kind::Frozen ? Sexy::Color(160, 232, 255) : Sexy::Color(96, 200, 255));
	theGraphics.FillRect(x, theY, theMeter.filled, height);
}
}
