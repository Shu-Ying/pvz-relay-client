#pragma once

#include <cstdint>
#include "../../ConstEnums.h"

struct BurnState
{
	static constexpr int FullMeter = 10000;
	static constexpr int Duration = 300;
	static constexpr int ImmunityDuration = 500;
	static constexpr int DecayDelay = 200;
	static constexpr int DecayPerTick = 10;
	static constexpr int FirePeaPercent = 5;
	static constexpr int LargeFireHitPercent = 80;
	static constexpr int ScorchPercent = 2;
	static constexpr double BurningFireMultiplier = 1.05;

	static constexpr int DamageOnIgnition(int theCurrentBodyHealth, bool theEliteOrGiant)
	{
		const int aPercent = theEliteOrGiant ? 15 : 25;
		return static_cast<int>(static_cast<int64_t>(theCurrentBodyHealth) * aPercent / 100);
	}

	int32_t mMeterBp = 0;
	int32_t mDecayDelay = 0;
	int32_t mTicksLeft = 0;
	int32_t mDamageLeft = 0;
	int32_t mDamageTotal = 0;
	int32_t mImmuneTicks = 0;
	SeedType mSource = SEED_NONE;
	int32_t mOwnerPlayerId = -1;

	constexpr bool IsBurning() const { return mTicksLeft > 0; }

	constexpr int DamageThroughTick(int theElapsedTicks) const
	{
		return static_cast<int>(static_cast<int64_t>(mDamageTotal) * theElapsedTicks / Duration);
	}

	constexpr bool IsValid() const
	{
		if (mMeterBp < 0 || mMeterBp >= FullMeter || mDecayDelay < 0 || mDecayDelay > DecayDelay ||
			mTicksLeft < 0 || mTicksLeft > Duration || mDamageTotal < 0 || mDamageLeft < 0 ||
			mImmuneTicks < 0 || mImmuneTicks > ImmunityDuration || mSource < SEED_NONE || mSource >= NUM_SEEDS_IN_CHOOSER ||
			(mOwnerPlayerId != -1 && (mOwnerPlayerId < 1 || mOwnerPlayerId > 4)))
			return false;
		if (IsBurning())
			return mMeterBp == 0 && mDecayDelay == 0 && mImmuneTicks == 0 &&
				mDamageLeft == mDamageTotal - DamageThroughTick(Duration - mTicksLeft);
		return mDamageTotal == 0 && mDamageLeft == 0 && mSource == SEED_NONE && mOwnerPlayerId == -1 &&
			(mMeterBp == 0 ? mDecayDelay == 0 : mImmuneTicks == 0);
	}
};

static_assert(BurnState{}.IsValid());
static_assert(BurnState::DamageOnIgnition(199, false) == 49);
static_assert(BurnState::DamageOnIgnition(199, true) == 29);
static_assert(BurnState{.mDamageTotal = 25}.DamageThroughTick(150) == 12);
static_assert(BurnState{.mDamageTotal = 25}.DamageThroughTick(BurnState::Duration) == 25);
static_assert(BurnState{.mTicksLeft = 180, .mDamageLeft = 120, .mDamageTotal = 200}.IsValid());
static_assert(!BurnState{.mTicksLeft = 180, .mDamageLeft = 119, .mDamageTotal = 200}.IsValid());
