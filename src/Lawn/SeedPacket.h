/*
 * Copyright (C) 2026 Zhou Qiankang <wszqkzqk@qq.com>
 *
 * SPDX-License-Identifier: LGPL-3.0-or-later
 *
 * This file is part of PvZ-Portable.
 *
 * PvZ-Portable is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * PvZ-Portable is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with PvZ-Portable. If not, see <https://www.gnu.org/licenses/>.
 */

#ifndef __SEEDPACKET_H__
#define __SEEDPACKET_H__

#include <cstdint>
#include "GameObject.h"
#include "../GameConstants.h"

namespace RelaySyncV2 { struct EnvHudSection; struct SeedSlotDelta; }
class HitResult;
struct RelaySlotMachineBonus;
class SeedPacket : public GameObject
{
public:
	int32_t             mRefreshCounter;
	int                 MagazineCapacity() const;
	int                 MagazineProgress() const;
	int                 CooldownTenths() const;
	void                InitMagazine();
	void                StartMagazineRecharge();
	int32_t             mRefreshTime;
	int32_t             mIndex;
	int32_t             mOffsetX;
	SeedType            mSlotMachinePreviousSeed = SEED_NONE;
	SeedType            mSlotMachinePreviousImitater = SEED_NONE;
	int                 mSlotMachineFlipTicks = 0;
	int                 mSlotMachineIdleTicks = 0;
	bool                mSlotMachineJackpot = false;
	bool                mSlotMachineGuaranteedPurple = false;
	RelaySlotMachineBonus GetRelaySlotMachineBonus() const;
	int                 PreFlowerPlantingCost() const;
	bool                IsEligibleForFlowerDiscount() const;
	int                 PlantingCost(bool includeFlower = true) const;
	bool                PlantingRequirementsMet() const;
	void                RerollRelaySlotMachine(const RelaySlotMachineBonus& theBonus, bool theGuaranteedPurple);
	void                ResetRelaySlotMachine();
	int                 RelaySlotMachineFlipOffset() const;
	SeedType            mPacketType;
	SeedType            mImitaterType;
	int32_t             mSlotMachineCountDown;
	SeedType            mSlotMachiningNextSeed;
	float               mSlotMachiningPosition;
	bool                mActive;
	bool                mRefreshing;
	int32_t             mTimesUsed;
	int                 mCharges = 1;
	int                 mMaxCharges = 1;
	int                 mMagazineSlideTicks = 0;
	int                 mMagazineBurstTicks = 0;
	uint32_t            mCoopSlotVersion = 0;

public:
	SeedPacket();

	void                Update();
	void                Draw(Graphics* g, const RelaySyncV2::SeedSlotDelta* remote = nullptr, unsigned tick = 0);
	void                MouseDown(int x, int y, int theClickCount);
	bool                MouseHitTest(int theX, int theY, HitResult* theHitResult);
	void                Deactivate();
	void                Activate();
	void     SetActivate(bool theActivate);
	void                PickNextSlotMachineSeed();
	void                WasPlanted(bool thePlantedOnLawn = true);
	void     SlotMachineStart();
	void                FlashIfReady();
	bool                CanPickUp();
	void                SetPacketType(SeedType theSeedType, SeedType theImitaterType = SeedType::SEED_NONE);
};

class SeedBank : public GameObject
{
public:
	int32_t			    mNumPackets;
	SeedPacket		    mSeedPackets[SEEDBANK_MAX];
	int                 mSlotMachinePlantings = 0;
	int32_t			    mCutSceneDarken;
	int32_t			    mConveyorBeltCounter;

public:
	SeedBank();
	static void LoadReplica(SeedPacket& packet, const RelaySyncV2::SeedSlotDelta& slot, int count);

	void			    Draw(Graphics* g, const RelaySyncV2::EnvHudSection* remote = nullptr, unsigned tick = 0, int remoteTrophyTier = -1);
	bool			    MouseHitTest(int x, int y, HitResult* theHitResult);
	inline void		    Move(int x, int y) { mX = x; mY = y; }
	bool			    ContainsPoint(int theX, int theY);
	void			    AddSeed(SeedType theSeedType, bool thePlaceOnLeft = false);
	void			    RemoveSeed(int theIndex);
	int				    GetNumSeedsOnConveyorBelt();
	int		CountOfTypeOnConveyorBelt(SeedType theSeedType);
	void			    UpdateConveyorBelt();
	void			    UpdateWidth();
	void			    RefreshAllPackets();
};

void				    SeedPacketDrawSeed(Graphics* g, float x, float y, SeedType theSeedType, SeedType theImitaterType, float theOffsetX, float theOffsetY, float theScale);
void				    DrawSeedPacket(Graphics* g, float x, float y, SeedType theSeedType, SeedType theImitaterType, float thePercentDark, int theGrayness, bool theDrawCost, bool theUseCurrentCost, int theExtraCost = 0, int theCostOverride = -1, bool theMagazineTexture = false, bool theFreeSeedDrop = false, bool theUseLocalBoardArt = true, int thePocketTick = -1, bool thePocketDim = false);
void				    DrawExtZombieCardPortrait(Graphics* g, ZombieType theZombieType, float x, float y, float width, float height, bool theSilhouette = false);
void				    DrawExtZombieSeedPacket(Graphics* g, float x, float y, ZombieType theZombieType, int theCost, float thePercentDark = 0.0f, int theGrayness = 255, bool theDrawCost = true, bool theUsePurpleBack = true);
inline constexpr int PocketSlotLightPeriodTicks = 450;
void DrawPocketSlotLight(Graphics* g, int x, int y, int theTick, bool theDim);


void DrawRelaySeedPacketEffects(Graphics* graphics, int x, int y, unsigned tick, bool chosen, bool slotMachine, bool jackpot = false);

#endif

void DrawRelaySunSupply(Graphics* g, int amount, int ticks);
void DrawMagazineBase(Graphics* g, int x, int y);
void DrawMagazineCardBack(Graphics* g, int x, int y, SeedType seed, SeedType imitater, int charges, int slide, int burst);
void DrawSeedStarBadge(Graphics* g, int x, int y, int stars, bool locked = false);
void DrawSeedCooldown(Graphics* g, int x, int y, int tenths);
void DrawMagazineDetails(Graphics* g, int x, int y, unsigned tick, int charges, int progress, int burst);
