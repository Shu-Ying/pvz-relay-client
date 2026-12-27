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

#ifndef __GRIDITEM_H__
#define __GRIDITEM_H__

#include <cstddef>
#include <cstdint>
#include "ZombieSpawn.h"

constexpr const int NUM_MOTION_TRAIL_FRAMES = 12;

class LawnApp;
class Board;
class Zombie;
enum MagnetItemType : int32_t;
namespace Sexy
{
	class Graphics;
};

class MotionTrailFrame
{
public:
	float					mPosX;
	float					mPosY;
	float					mAnimTime;
};

struct GroundArmorData
{
	HelmType				mHelmType[2];     // [0] inner, [1] outer
	int32_t					mHelmHp[2];
	int32_t					mHelmMaxHp[2];
	ShieldType				mShieldType;
	int32_t					mShieldHp;
	int32_t					mShieldMaxHp;
	uint8_t					mIsSinking;
	uint8_t					mHitFlashTicks;
	uint16_t				mSinkTicks;
};
static_assert(sizeof(GroundArmorData) <= sizeof(MotionTrailFrame) * NUM_MOTION_TRAIL_FRAMES + sizeof(int32_t));

enum GraveStoneVariant : uint8_t
{
	GRAVE_VARIANT_CLASSIC = 0,
	GRAVE_VARIANT_ANCIENT_EGYPT = 1,
	// Reserved for Dark Ages: 2=DarkNormal, 3=DarkSun, 4=DarkPotion
};

enum GraveStoneFlags : uint8_t
{
	GRAVE_FLAG_DESTRUCTIBLE = 1u << 0,
	GRAVE_FLAG_NO_ENDWAVE_SPAWN = 1u << 1,
};

struct GraveStoneData
{
	int32_t					mHp;
	int32_t					mMaxHp;
	uint8_t					mVariant;
	uint8_t					mFlags;
	uint8_t					mHitFlashTicks;
	uint8_t					mStyleIndex;
};
static_assert(sizeof(GraveStoneData) <= sizeof(MotionTrailFrame) * NUM_MOTION_TRAIL_FRAMES + sizeof(int32_t));

class GridItem
{
public:
	LawnApp*				mApp;
	Board*					mBoard;
	GridItemType			mGridItemType;
	GridItemState			mGridItemState;
	int32_t					mGridX;
	int32_t					mGridY;
	int32_t					mGridItemCounter;
	int32_t					mRenderOrder;
	bool					mDead;
	float					mPosX;
	float					mPosY;
	float					mGoalX;
	float					mGoalY;
	ReanimationID			mGridItemReanimID;
	ParticleSystemID		mGridItemParticleID;
	ZombieType				mZombieType;
	SeedType				mSeedType;
	ScaryPotType			mScaryPotType;
	bool					mHighlighted;
	int32_t					mTransparentCounter;
	int32_t					mSunCount;
	union
	{
		struct
		{
			MotionTrailFrame	mMotionTrailFrames[NUM_MOTION_TRAIL_FRAMES];
			int32_t				mMotionTrailCount;
		};
		GroundArmorData			mGroundArmor;
		GraveStoneData			mGraveStone;
	};
	ZombieSpawn				mVaseZombieSpawn;

public:
	GridItem();

	void					DrawLadder(Sexy::Graphics* g);
	void					DrawCrater(Sexy::Graphics* g);
	void					DrawGraveStone(Sexy::Graphics* g);
	void					GridItemDie();
	void					AddGraveStoneParticles();
	void					DrawGridItem(Sexy::Graphics* g);
	void					DrawGridItemOverlay(Sexy::Graphics* g);
	void					OpenPortal();
	void					Update();
	void					ClosePortal();
	static constexpr int VaseCarrierTravelTicks = 65;
	static constexpr int VaseCarrierArms = 2;
	void DrawDroppedVase(Sexy::Graphics* g);
	void					DrawScaryPot(Sexy::Graphics* g);
	void					UpdateScaryPot();
	void					UpdatePortal();
	void					UpdateRake();
	Zombie*					RakeFindZombie();
	void					DrawIZombieBrain(Sexy::Graphics* g);
	void					UpdateBrain();
	void					DrawStinky(Sexy::Graphics* g);
	bool			IsOpenPortal();

	static constexpr int GroundArmorSinkDurationTicks = 60;
	static int				GroundArmorDamageIndex(int theHp, int theMaxHp);
	static void				DrawGroundArmorVisual(Sexy::Graphics* g, float theX, float theY,
		HelmType theInnerHelm, int theInnerDmg, HelmType theOuterHelm, int theOuterDmg,
		ShieldType theShield, int theShieldDmg, bool theIsSinking, int theSinkTicks, bool theHitFlash);
	bool					IsGroundArmorActive() const;
	bool					GroundArmorEmpty() const;
	int						GroundArmorHelmCount() const;
	bool					HasGroundArmorMetal() const;
	bool					AddGroundArmorHelm(HelmType theType, int theMaxHp, int theCurrentHp = -1);
	bool					AddGroundArmorShield(ShieldType theType, int theMaxHp, int theCurrentHp = -1);
	void					NormalizeGroundArmorHelms();
	bool					PopGroundArmorHelm(HelmType& outType, int& outHp, int& outMaxHp);
	bool					PopGroundArmorShield(ShieldType& outType, int& outHp, int& outMaxHp);
	bool					PopGroundArmorMetal(MagnetItemType& outMagnetType);
	void					UpdateGroundArmor();
	void					DrawGroundArmor(Sexy::Graphics* g);

	bool					IsDestructibleGraveStone() const;
	bool					IsDestructibleGraveStoneActive() const;
	bool					IsNoSpawnGraveStone() const;
	bool					IsDestructibleObstacleActive() const;
	int						GetGraveStoneDamageStage() const;
	static void				DrawEgyptGraveStoneVisual(Sexy::Graphics* g, int theCellX, int theCellY,
		int theRiseCounter, int theDamageStage, int theExtraTopClip, bool theHitFlash,
		bool theAllowCustomTexture, int theCelLook, int theCelOffsetX, int theCelOffsetY,
		int theGridY, GridItemState theState);
};

static_assert(sizeof(GridItem) == 256);
static_assert(offsetof(GridItem, mVaseZombieSpawn) == 240);

#endif
