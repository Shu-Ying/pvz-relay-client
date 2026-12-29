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

#include "Board.h"
#include "System/ExtensionPlants.h"
#include "System/ZombieCcImmunitySideTable.h"
#include "Plant.h"
#include "Zombie.h"
#include "GridItem.h"
#include "Cutscene.h"
#include "Challenge.h"
#include "LawnMower.h"
#include "SeedPacket.h"
#include "../LawnApp.h"
#include "System/Music.h"
#include "../Resources.h"
#include "MessageWidget.h"
#include "../GameConstants.h"
#include "Widget/LawnDialog.h"
#include "Widget/GameButton.h"
#include "System/PlayerInfo.h"
#include "Widget/StoreScreen.h"
#include "Widget/ChallengeScreen.h"
#include "../PvzpLib/PvzpFoley.h"
#include "Widget/SeedChooserScreen.h"
#include "../PvzpLib/PvzpCommon.h"
#include "../PvzpLib/Attachment.h"
#include "../PvzpLib/Reanimator.h"
#include "../PvzpLib/PvzpParticle.h"
#include "../PvzpLib/EffectSystem.h"
#include "../PvzpLib/PvzpStringFile.h"
#include "misc/PerfTimer.h"
#include "graphics/Image.h"
#include "widget/WidgetManager.h"
#include <algorithm>
#include <cmath>
#include <format>

static const int	TimePanRightStart				= 1500;
static const int	TimePanRightEnd					= 3500;
static const int	TimeEarlyDaveEnterStart			= 2000;
static const int	TimeEarlyDaveEnterEnd			= 2750;
//static const int	TimeEarlyDaveLeaveStart			= 3250;
static const int	TimeEarlyDaveLeaveEnd			= 4000;
static const int	TimeSeedChoserSlideOnStart		= 4000;
static const int	TimeSeedChoserSlideOnEnd		= 4250;
static const int	TimeSeedChoserSlideOffStart		= 4500;
static const int	TimeSeedChoserSlideOffEnd		= 4750;
static const int	TimeSeedBankOnStart				= 4000;
static const int	TimeSeedBankOnEnd				= 4250;
static const int	TimePanLeftStart				= 4500;
static const int	TimePanLeftEnd					= 6000;
static const int	TimeSeedBankRightStart			= 4750;
static const int	TimeSeedBankRightEnd			= 6000;
static const int	TimeRollSodStart				= 6000;
static const int	TimeRollSodEnd					= 8000;
static const int	TimeGraveStoneStart				= 6000;
static const int	TimeGraveStoneEnd				= 7000;
static const int	TimeReadySetPlantStart			= 6000;
static const int	TimeReadySetPlantEnd			= 7830;
static constexpr int MutatorSpinTicks = 125;
static constexpr int MutatorExpandTicks = 25;
static constexpr int MutatorHoldTicks = 350;
static constexpr int MutatorRevealEndTick = MutatorSpinTicks + MutatorExpandTicks + MutatorHoldTicks;

namespace
{
enum MutatorCard { Portal, Sunflower, Rain, Vase, Projectiles, BlindBox, GiantTossArena, LightningNight, FullPool, SnowSkating, Column, WaterwaySwitch, MutatorCardCount };
}

static const int	TimeFogRollIn					= 5950;
//static const int	TimeCrazyDaveEnterStart			= 6500;
//static const int	TimeCrazyDaveEnterEnd			= 7250;
//static const int	TimeCrazyDaveLeaveStart			= 7750;
//static const int	TimeCrazyDaveLeaveEnd			= 8500;
static const int	TimeIntroEnd					= 6000;
static const int	LostTimePanRightStart			= 1500;
static const int	LostTimePanRightEnd				= 3500;
static const int	LostTimeBrainGraphicStart		= 6000;
static const int	LostTimeBrainGraphicShake		= 7000;
static const int	LostTimeBrainGraphicCancelShake	= 8000;
static const int	LostTimeBrainGraphicEnd			= 11000;
static const int	LostTimeEnd						= 11000;
static const int	TimeIntro_PresentsFadeIn		= 1000;
static const int	TimeIntro_LogoStart				= 5500;
static const int	TimeIntro_LogoEnd				= 5900;
static const int	TimeIntro_PanRightStart			= 5890;
static const int	TimeIntro_PanRightEnd			= 11890;
static const int	TimeIntro_FadeOut				= 10890;
static const int	TimeIntro_FadeOutEnd			= 11890;
static const int	TimeIntro_End					= 13890;
static const int	TimeLawnMowerDuration			= 250;
static const int	TimeLawnMowerStart[6]			= { 6300, 6250, 6200, 6150, 6100, 6050 };

CutScene::CutScene()
{
	mApp = (LawnApp*)gSexyAppBase;
	mBoard = mApp->mBoard;
	mCutsceneTime = 0;
	mSodTime = 0;
	mFogTime = 0;
	mBossTime = 0;
	mCrazyDaveTime = 0;
	mGraveStoneTime = 0;
	mReadySetPlantTime = 0;
	mLawnMowerTime = 0;
	mCrazyDaveDialogStart = -1;
	mSeedChoosing = false;
	mZombiesWonReanimID = REANIMATIONID_NULL;
	mPreloaded = false;
	mPlacedZombies = false;
	mPlacedLawnItems = false;
	mCrazyDaveCountDown = 0;
	mCrazyDaveLastTalkIndex = -1;
	mUpsellHideBoard = false;
	mPreUpdatingBoard = false;
}

CutScene::~CutScene()
{
	mApp->mMuteSoundsForCutscene = false;

	mApp->mResourceManager->ReleaseTrackedResources(mLoadedResourceNames);
}

void CutScene::PlaceAZombie(ZombieType theZombieType, int theGridX, int theGridY)
{
	bool aPutOnDuckyTube = false;
	if (theZombieType == ZombieType::ZOMBIE_DUCKY_TUBE && mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_WAR_AND_PEAS_2)
	{
		theZombieType = ZombieType::ZOMBIE_PEA_HEAD;
		aPutOnDuckyTube = true;
	}

	Zombie* aZombie = mBoard->AddZombieInRow(theZombieType, theGridY, -2);
	if (!aZombie)
		return;
	aZombie->mPosX = theGridX * 56 + 830;
	aZombie->mPosY = theGridY * 90 + 70;
	if (theGridX % 2 == 1)
	{
		aZombie->mPosY += 30.0f;
	}

	if (aPutOnDuckyTube)
	{
		//aZombie->ReanimShowTrack("Zombie_duckytube", 0);
		mApp->ReanimationGet(aZombie->mBodyReanimID)->AssignRenderGroupToTrack("Zombie_duckytube", RENDER_GROUP_NORMAL);
	}
	if (mBoard->StageHasRoof())
	{
		aZombie->mPosY -= theGridY * 2 - theGridX * 7 + 30;  //7 * (5 - theGridX) - 2 * (5 - theGridY) + 5;
		aZombie->mPosX -= 5.0f;
	}
	if (theZombieType == ZombieType::ZOMBIE_ZAMBONI)
	{
		aZombie->mPosY -= 10.0f;
		aZombie->mPosX -= 30.0f;
	}
	else if (mApp->IsLittleTroubleLevel())
	{
		aZombie->mPosY += Rand(50) - 25;  //RandRangeInt(-25, 24);
		aZombie->mPosX += Rand(50) - 25;  //RandRangeInt(-25, 24);
	}
	else if (Is2x2Zombie(theZombieType))
	{
		aZombie->mPosX += Rand(15) - 20;  //RandRangeInt(-20, -6);
	}
	else if (theGridY == 4 && (mApp->CanShowAlmanac() || mApp->CanShowStore()))
	{
		aZombie->mPosX += Rand(15);  //RandRangeInt(0, 14);
	}
	else
	{
		aZombie->mPosY += Rand(15);  //RandRangeInt(0, 14);
		aZombie->mPosX += Rand(15);  //RandRangeInt(0, 14);
	}
	aZombie->mRenderOrder = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_LAWN, 0, (theGridX % 2) * 2 + theGridY * 4);

	if (theZombieType == ZombieType::ZOMBIE_BUNGEE)
	{
		aZombie->mRenderOrder = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_GROUND, 0, 0);
		aZombie->mRow = 0;
		aZombie->mPosX = theGridX * 50.0f + 950.0f;
		aZombie->mPosY = 50.0f;
	}
	else if (theZombieType == ZombieType::ZOMBIE_BOBSLED)
	{
		aZombie->mRenderOrder = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_LAWN, 0, 1000);
		aZombie->mRow = 0;
		aZombie->mPosX = 1105.0f;
		aZombie->mPosY = 480.0f;
	}
}

bool CutScene::CanZombieGoInGridSpot(ZombieType theZombieType, int theGridX, int theGridY, bool theZombieGrid[5][5])
{
	if (theZombieGrid[theGridX][theGridY])
	{
		return false;
	}

	if (Is2x2Zombie(theZombieType))
	{
		if (theGridX == 0 || theGridY == 0)
		{
			return false;
		}

		if (theZombieGrid[theGridX - 1][theGridY] || theZombieGrid[theGridX][theGridY - 1] || theZombieGrid[theGridX - 1][theGridY - 1])
		{
			return false;
		}
	}

	if (theGridX == 4)
	{
		if (theGridY == 0)
		{
			return false;
		}
	}
	else
	{
		if (theZombieType == ZombieType::ZOMBIE_ZAMBONI)
		{
			return false;
		}

		if (theGridX == 0 && mBoard->StageHasPool())
		{
			return false;
		}
	}

	if (mBoard->StageHasRoof() && theGridX == 0 && theGridY == 0)
	{
		return false;
	}
	if (theGridX == 4 && mBoard->StageHasFog() && theZombieType == ZombieType::ZOMBIE_BALLOON)
	{
		return false;
	}

	if (Is2x2Zombie(theZombieType) ||
		theZombieType == ZombieType::ZOMBIE_ZAMBONI ||
		theZombieType == ZombieType::ZOMBIE_BOBSLED ||
		theZombieType == ZombieType::ZOMBIE_POLEVAULTER)
	{
		if (theGridX == 0)
		{
			return false;
		}
		if (theGridX == 1 && (mBoard->StageHasPool() || theGridY == 0))
		{
			return false;
		}
	}

	return true;
}

void CutScene::FindPlaceForStreetZombies(ZombieType theZombieType, bool theZombieGrid[5][5], int& thePosX, int& thePosY)
{
	if (theZombieType == ZOMBIE_BUNGEE)
	{
		thePosX = 0;
		thePosY = 0;
		return;
	}

	int aPicksCount = 0;
	PvzpWeightedGridArray aPicks[25];
	for (int aGridX = 0; aGridX < 5; aGridX++)
	{
		for (int aGridY = 0; aGridY < 5; aGridY++)
		{
			if (CanZombieGoInGridSpot(theZombieType, aGridX, aGridY, theZombieGrid))
			{
				aPicks[aPicksCount].mX = aGridX;
				aPicks[aPicksCount].mY = aGridY;
				aPicks[aPicksCount].mWeight = 1;
				aPicksCount++;
			}
		}
	}

	if (aPicksCount == 0)
	{
		PvzpLogLn("No place for street zombie!!");
		thePosX = 2;
		thePosY = 2;
	}
	else
	{
		PvzpWeightedGridArray* aGrid = PvzpPickFromWeightedGridArray(aPicks, aPicksCount);
		thePosX = aGrid->mX;
		thePosY = aGrid->mY;
	}
}

void CutScene::FindAndPlaceZombie(ZombieType theZombieType, bool theZombieGrid[5][5])
{
	int aGridX, aGridY;
	FindPlaceForStreetZombies(theZombieType, theZombieGrid, aGridX, aGridY);

	if (theZombieType != ZombieType::ZOMBIE_BUNGEE)
	{
		theZombieGrid[aGridX][aGridY] = true;
	}
	if (Is2x2Zombie(theZombieType))
	{
		PVZP_ASSERT(aGridX > 0 && aGridY > 0);
		theZombieGrid[aGridX - 1][aGridY] = true;
		theZombieGrid[aGridX][aGridY - 1] = true;
		theZombieGrid[aGridX - 1][aGridY - 1] = true;
	}

	PlaceAZombie(theZombieType, aGridX, aGridY);
	if (theZombieType == ZombieType::ZOMBIE_BUNGEE && mApp->IsBungeeBlitzLevel())
	{
		PlaceAZombie(ZombieType::ZOMBIE_BUNGEE, 1, aGridY);
		PlaceAZombie(ZombieType::ZOMBIE_BUNGEE, 2, aGridY);
	}
}

bool CutScene::Is2x2Zombie(ZombieType theZombieType)
{
	return theZombieType == ZombieType::ZOMBIE_GARGANTUAR || theZombieType == ZombieType::ZOMBIE_REDEYE_GARGANTUAR;
}

void CutScene::PreloadResources()
{
	if (mPreloaded)
	{
		return;
	}
	mPreloaded = true;

	mLoadedResourceNames.clear();
	if (mBoard->HasVaseDropMutator())
		mBoard->PreloadVaseDropResources();

	PerfTimer aTimer;
	aTimer.Start();

	for (int aWave = 0; aWave < mBoard->mNumWaves; aWave++)
	{
		for (int aZombieIndex = 0; aZombieIndex < MAX_ZOMBIES_IN_WAVE; aZombieIndex++)
		{
			ZombieType aZombieType = mBoard->mZombiesInWave[aWave][aZombieIndex];
			if (aZombieType == ZombieType::ZOMBIE_INVALID)
			{
				break;
			}
			Zombie::PreloadZombieResources(aZombieType);
		}
	}

	for (SeedType aSeedType = SeedType::SEED_PEASHOOTER; aSeedType < SeedType::NUM_SEED_TYPES; aSeedType = static_cast<SeedType>(static_cast<int>(aSeedType) + 1))
	{
		if (mApp->HasSeedType(aSeedType))
		{
			Plant::PreloadPlantResources(aSeedType);
		}
	}

	if (mApp->IsFirstTimeAdventureMode() && mBoard->mLevel <= 50)
	{
		Plant::PreloadPlantResources(mApp->GetAwardSeedForLevel(mBoard->mLevel));
	}

	if (mCrazyDaveDialogStart != -1)
	{
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_CRAZY_DAVE, true);
	}
	if (mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_RAKE])
	{
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_RAKE, true);
	}
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
	{
		Plant::PreloadPlantResources(SeedType::SEED_SPROUT);
		Plant::PreloadPlantResources(SeedType::SEED_MARIGOLD);
	}

	if (mBoard->StageHasRoof())
	{
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_ROOF_CLEANER, true);
	}
	else
	{
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_LAWNMOWER, true);
	}
	if (mBoard->HasWaterTerrain())
	{
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_SPLASH, true);
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_POOL_CLEANER, true);
	}

	if (mBoard->CanDropLoot())
	{
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_COIN_SILVER, true);
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_COIN_GOLD, true);
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_DIAMOND, true);
	}

	if (mSodTime > 0)
	{
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_SODROLL, true);
	}
	if (mBoard->IsPortalModifierActive())
	{
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_PORTAL_CIRCLE, true);
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_PORTAL_SQUARE, true);
	}
	if (mApp->IsWhackAZombieLevel() || mApp->IsScaryPotterLevel())
	{
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_HAMMER, true);
	}
	if (mApp->IsStormyNightLevel() || mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_RAINING_SEEDS)
	{
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_RAIN_CIRCLE, true);
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_RAIN_SPLASH, true);
	}

	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
	{
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_ZENGARDEN_WATERINGCAN, true);
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_ZENGARDEN_FERTILIZER, true);
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_ZENGARDEN_BUGSPRAY, true);
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_ZENGARDEN_PHONOGRAPH, true);
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_STINKY, true);
	}
	if (mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM)
	{
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_ZENGARDEN_FERTILIZER, true);
	}
	if (mApp->mGameMode == GameMode::GAMEMODE_UPSELL)
	{
		mLoadedResourceNames.push_back("DelayLoad_Background3");
		mLoadedResourceNames.push_back("DelayLoad_Background4");
		mLoadedResourceNames.push_back("DelayLoad_Background5");
		mLoadedResourceNames.push_back("DelayLoad_ChallengeScreen");
		Zombie::PreloadZombieResources(ZombieType::ZOMBIE_NORMAL);
		Zombie::PreloadZombieResources(ZombieType::ZOMBIE_TRAFFIC_CONE);
		Zombie::PreloadZombieResources(ZombieType::ZOMBIE_PAIL);
		Zombie::PreloadZombieResources(ZombieType::ZOMBIE_ZAMBONI);
		Zombie::PreloadZombieResources(ZombieType::ZOMBIE_POGO);
		Zombie::PreloadZombieResources(ZombieType::ZOMBIE_BALLOON);
		Zombie::PreloadZombieResources(ZombieType::ZOMBIE_CATAPULT);
		Plant::PreloadPlantResources(SeedType::SEED_SQUASH);
		Plant::PreloadPlantResources(SeedType::SEED_THREEPEATER);
		Plant::PreloadPlantResources(SeedType::SEED_MAGNETSHROOM);
		Plant::PreloadPlantResources(SeedType::SEED_LILYPAD);
		Plant::PreloadPlantResources(SeedType::SEED_TORCHWOOD);
		Plant::PreloadPlantResources(SeedType::SEED_SPIKEWEED);
		Plant::PreloadPlantResources(SeedType::SEED_TANGLEKELP);
		Plant::PreloadPlantResources(SeedType::SEED_SUNFLOWER);
		Plant::PreloadPlantResources(SeedType::SEED_PEASHOOTER);
		Plant::PreloadPlantResources(SeedType::SEED_SUNSHROOM);
		Plant::PreloadPlantResources(SeedType::SEED_SUNSHROOM);  // sun-shroom is deliberately preloaded twice
		Plant::PreloadPlantResources(SeedType::SEED_FLOWERPOT);
		Plant::PreloadPlantResources(SeedType::SEED_PLANTERN);
		Plant::PreloadPlantResources(SeedType::SEED_FUMESHROOM);
		Plant::PreloadPlantResources(SeedType::SEED_CACTUS);
		Plant::PreloadPlantResources(SeedType::SEED_PUFFSHROOM);
		Plant::PreloadPlantResources(SeedType::SEED_SEASHROOM);
		Plant::PreloadPlantResources(SeedType::SEED_CABBAGEPULT);
		Plant::PreloadPlantResources(SeedType::SEED_WALLNUT);
		Plant::PreloadPlantResources(SeedType::SEED_CHOMPER);
	}
	if (mApp->mGameMode == GameMode::GAMEMODE_INTRO)
	{
		mLoadedResourceNames.push_back("DelayLoad_Background3");
		mLoadedResourceNames.push_back("DelayLoad_Credits");
		Zombie::PreloadZombieResources(ZombieType::ZOMBIE_NORMAL);
		Zombie::PreloadZombieResources(ZombieType::ZOMBIE_TRAFFIC_CONE);
		Zombie::PreloadZombieResources(ZombieType::ZOMBIE_PAIL);
		Zombie::PreloadZombieResources(ZombieType::ZOMBIE_ZAMBONI);
		Plant::PreloadPlantResources(SeedType::SEED_SUNFLOWER);
		Plant::PreloadPlantResources(SeedType::SEED_PEASHOOTER);
		Plant::PreloadPlantResources(SeedType::SEED_SQUASH);
		Plant::PreloadPlantResources(SeedType::SEED_THREEPEATER);
		Plant::PreloadPlantResources(SeedType::SEED_LILYPAD);
		Plant::PreloadPlantResources(SeedType::SEED_TORCHWOOD);
		Plant::PreloadPlantResources(SeedType::SEED_SPIKEWEED);
		Plant::PreloadPlantResources(SeedType::SEED_TANGLEKELP);
	}

	for (std::string& resource : mLoadedResourceNames)
		PvzpLoadResources(resource.c_str());

	PlaceStreetZombies();

	mBoard->mPreloadTime = std::max(aTimer.GetDuration(), 0.0);
	PvzpLogLn("preloading: {} ms", mBoard->mPreloadTime);
}

void CutScene::PlaceStreetZombies()
{
	if (mPlacedZombies)
		return;

	mPlacedZombies = true;
	if (mApp->IsFinalBossLevel() || mBoard->HasBlindBoxMutator() || mBoard->IsRelayZombossStage())
		return;

	// Count previewable zombies of each type in the wave list
	// int aZombieValueTotal = 0;
	int aTotalZombieCount = 0;
	int aZombieTypeCount[ZombieType::NUM_ZOMBIE_TYPES] = { 0 };
	PVZP_ASSERT(mBoard->mNumWaves <= MAX_ZOMBIE_WAVES);

	for (int aWave = 0; aWave < mBoard->mNumWaves; aWave++)
	{
		for (int aZombieIndex = 0; aZombieIndex < MAX_ZOMBIES_IN_WAVE; aZombieIndex++)
		{
			ZombieType aZombieType = mBoard->mZombiesInWave[aWave][aZombieIndex];
			if (aZombieType == ZombieType::ZOMBIE_INVALID)
			{
				break;
			}

			// aZombieValueTotal += GetZombieDefinition(aZombieType).mZombieValue;
			// (void)aZombieValueTotal; // Unused

			if (aZombieType == ZOMBIE_EXPLORER && !ExtensionPlants::ExplorerAvailable())
				continue;
			if (aZombieType == ZOMBIE_TOMB_RAISER && !ExtensionPlants::TombRaiserAvailable())
				continue;
			if (aZombieType == ZOMBIE_PUPPETEER || aZombieType == ZOMBIE_PUPPET)
				continue;
			if (aZombieType == ZombieType::ZOMBIE_FLAG)
			{
				continue;
			}
			if (aZombieType == ZombieType::ZOMBIE_YETI && !mApp->IsStormyNightLevel())
			{
				continue;
			}
			if (aZombieType == ZombieType::ZOMBIE_BOBSLED && mApp->mGameMode != GameMode::GAMEMODE_CHALLENGE_BOBSLED_BONANZA)
			{
				continue;
			}

			PVZP_ASSERT(aZombieType >= 0 && aZombieType < ZombieType::NUM_ZOMBIE_TYPES);

			++aZombieTypeCount[aZombieType];
			++aTotalZombieCount;
			if (aZombieType == ZombieType::ZOMBIE_BUNGEE || aZombieType == ZombieType::ZOMBIE_BOBSLED)
			{
				aZombieTypeCount[aZombieType] = 1;  // bungee and bobsled zombies get at most 1 preview zombie
			}
		}
	}

	// In Last Stand, count at least 1 of every allowed zombie type except the yeti
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND)
	{
		for (int aZombieType = 0; aZombieType < static_cast<int>(ZombieType::NUM_ZOMBIE_TYPES); aZombieType++)
		{
			if (aZombieType != ZOMBIE_EXPLORER && aZombieType != ZOMBIE_TOMB_RAISER && aZombieType != ZOMBIE_PUPPETEER && aZombieType != ZOMBIE_PUPPET &&
				aZombieType != ZombieType::ZOMBIE_YETI && mBoard->mZombieAllowed[aZombieType])
			{
				aZombieTypeCount[aZombieType] = std::max(aZombieTypeCount[aZombieType], 1);
			}
		}
	}
	if (mBoard->StageHasPool())
	{
		aZombieTypeCount[ZombieType::ZOMBIE_DUCKY_TUBE] = 1;  // pool stages always preview a ducky tube zombie
	}

	bool aZombieGrid[5][5] = {{ false }};
	int aPreviewCapacity = 10;
	if (mApp->IsLittleTroubleLevel())
	{
		aPreviewCapacity = 15;
	}
	else if ((mApp->IsStormyNightLevel() && mApp->IsAdventureMode()) || mApp->IsMiniBossLevel())
	{
		aPreviewCapacity = 18;
	}

	// Preview-only zombies can be present even when the wave list is empty.
	const int aPreviewWeightTotal = std::max(1, aTotalZombieCount);

	// Place larger zombies first, then smaller ones
	for (ZombieType aZombieType = ZombieType::ZOMBIE_NORMAL; aZombieType < ZombieType::NUM_ZOMBIE_TYPES; aZombieType = static_cast<ZombieType>(static_cast<int>(aZombieType) + 1))
	{
		if (aZombieTypeCount[aZombieType] && (Is2x2Zombie(aZombieType) || aZombieType == ZombieType::ZOMBIE_ZAMBONI))
		{
			FindAndPlaceZombie(aZombieType, aZombieGrid);
		}
	}
	for (ZombieType aZombieType = ZombieType::ZOMBIE_NORMAL; aZombieType < ZombieType::NUM_ZOMBIE_TYPES; aZombieType = static_cast<ZombieType>(static_cast<int>(aZombieType) + 1))
	{
		if (aZombieTypeCount[aZombieType] && !Is2x2Zombie(aZombieType) && aZombieType != ZombieType::ZOMBIE_ZAMBONI)
		{
			int aZombieNumInWave = aZombieTypeCount[aZombieType];
			int aZombiePreviewNum = aZombieNumInWave * aPreviewCapacity / aPreviewWeightTotal;
			aZombiePreviewNum = std::clamp(aZombiePreviewNum, 1, aZombieNumInWave);
			for (int i = 0; i < aZombiePreviewNum; i++)
			{
				FindAndPlaceZombie(aZombieType, aZombieGrid);
			}
		}
	}
}

void CutScene::PlaceLawnItems()
{
	if (mPlacedLawnItems)
	{
		return;
	}
	mPlacedLawnItems = true;

	if (!IsSurvivalRepick())
	{
		if (!mApp->IsRelayRoomMatch())
			mBoard->InitLawnMowers();
		AddFlowerPots();
	}

	if (!IsSurvivalRepick())
	{
		mBoard->PlaceRake();
	}
}

bool CutScene::IsSurvivalRepick()
{
	return (mApp->IsSurvivalMode() && mBoard->mChallenge->mSurvivalStage > 0 && mApp->mGameScene == GameScenes::SCENE_LEVEL_INTRO);
}

bool CutScene::IsNonScrollingCutscene()
{
	return
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ICE ||
		mApp->mGameMode == GameMode::GAMEMODE_UPSELL ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN ||
		mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZOMBIQUARIUM ||
		mApp->IsScaryPotterLevel() ||
		mApp->IsIZombieLevel() ||
		mApp->IsWhackAZombieLevel() ||
		mApp->IsShovelLevel() ||
		mApp->IsSquirrelLevel() ||
		mApp->IsWallnutBowlingLevel();
}

bool CutScene::IsScrolledLeftAtStart()
{
	if (mBoard->mChallenge->mSurvivalStage > 0 && mApp->IsSurvivalMode())
		return false;  // later survival rounds start scrolled to the screen center

	return !IsNonScrollingCutscene();
}

bool CutScene::CanGetPacketUpgrade()
{
	int aCost = StoreScreen::GetItemCost(StoreItem::STORE_ITEM_PACKET_UPGRADE);

	return
		mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_PACKET_UPGRADE] == 0 &&
		mApp->mPlayerInfo->mCoins >= aCost &&
		mApp->mPlayerInfo->mDidntPurchasePacketUpgrade < 2;
}

bool CutScene::CanGetSecondPacketUpgrade()
{
	int aCost = StoreScreen::GetItemCost(StoreItem::STORE_ITEM_PACKET_UPGRADE);

	return
		mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_PACKET_UPGRADE] == 1 &&
		mApp->mPlayerInfo->mCoins >= aCost &&
		mApp->mPlayerInfo->mDidntPurchasePacketUpgrade < 2;
}

bool CutScene::CanGetPacketUpgrade(int theUpgradeIndex)
{
	int aCost = StoreScreen::GetItemCost(StoreItem::STORE_ITEM_PACKET_UPGRADE);

	return
		mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_PACKET_UPGRADE] == theUpgradeIndex &&  // theUpgradeIndex is 0-based
		mApp->mPlayerInfo->mCoins >= aCost &&
		mApp->mPlayerInfo->mDidntPurchasePacketUpgrade < 2;
}

void CutScene::StartLevelIntro()
{
	mMutatorRevealTicks = 0;
	mCutsceneTime = 0;
	mBoard->mSeedBank->Move(SEED_BANK_OFFSET_X, -IMAGE_SEEDBANK->GetHeight());
	mBoard->mMenuButton->mBtnNoDraw = true;
	mApp->mSeedChooserScreen->mMouseVisible = false;
	mApp->mSeedChooserScreen->Move(0, SEED_CHOOSER_OFFSET_Y);
	mApp->mSeedChooserScreen->mMenuButton->mBtnNoDraw = true;
	mBoard->mShowShovel = false;
	mBoard->mSeedBank->mCutSceneDarken = 255;
	// Room loading already preloaded resources and created the street preview.
	if (!mApp->IsRelayRoomMatch())
	{
		mPlacedZombies = false;
		mPreloaded = false;
	}
	mPlacedLawnItems = false;
	mApp->mWidgetManager->SetFocus(mBoard);

	int aLevel = mBoard->mLevel;
	if (mApp->IsFirstTimeAdventureMode() && (aLevel == 1 || aLevel == 2 || aLevel == 4))
	{
		mSodTime = TimeRollSodEnd - TimeRollSodStart;
		mBoard->mSodPosition = 0;
	}
	else
	{
		mSodTime = 0;
		mBoard->mSodPosition = 1000;
	}

	mGraveStoneTime = 0;
	mBoard->mEnableGraveStones = false;
	if (mBoard->StageHasGraveStones())
	{
		if (mApp->IsAdventureMode() && mApp->IsWhackAZombieLevel())
		{
			mGraveStoneTime = 0;
		}
		else if (!IsSurvivalRepick())
		{
			mGraveStoneTime = TimeGraveStoneEnd - TimeGraveStoneStart;
		}
	}

	if (mApp->IsFirstTimeAdventureMode() && aLevel <= 2)
	{
		mReadySetPlantTime = 0;
	}
	else if (mApp->IsShovelLevel() ||
		mApp->IsSquirrelLevel() ||
		mApp->IsWallnutBowlingLevel() ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZOMBIQUARIUM ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND ||
		mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM ||
		mApp->IsIZombieLevel() ||
		mApp->IsWhackAZombieLevel() ||
		mApp->IsScaryPotterLevel() ||
		mApp->IsRelayScoreMode())
	{
		mReadySetPlantTime = 0;
	}
	else
	{
		mReadySetPlantTime = TimeReadySetPlantEnd - TimeReadySetPlantStart;
	}

	mLawnMowerTime = 0;
	if (!IsSurvivalRepick())
	{
		mLawnMowerTime = 550;
	}

	bool isRestart = false;
	if (mBoard->mPrevBoardResult == BoardResult::BOARDRESULT_LOST || mBoard->mPrevBoardResult == BoardResult::BOARDRESULT_RESTART)
	{
		isRestart = true;
	}

	if (mApp->IsFirstTimeAdventureMode() && aLevel == 11)
	{
		mCrazyDaveDialogStart = 201;
	}
	else if (mApp->IsFirstTimeAdventureMode() && aLevel == 12)
	{
		mCrazyDaveDialogStart = 1401;
	}
	else if (mApp->IsFirstTimeAdventureMode() && aLevel >= 13 && aLevel <= 24 && aLevel != 15 && aLevel != 20 && aLevel != 21 && CanGetPacketUpgrade())
	{
		mCrazyDaveDialogStart = 1501;
	}
	else if (mApp->IsFirstTimeAdventureMode() && aLevel >= 16 && aLevel <= 24 && aLevel != 20 && aLevel != 21 && CanGetSecondPacketUpgrade())
	{
		mCrazyDaveDialogStart = 1551;
	}
	else if (mApp->IsWallnutBowlingLevel() && mApp->IsAdventureMode())
	{
		if (mApp->IsFirstTimeAdventureMode())
		{
			mCrazyDaveDialogStart = 2400;
		}
		else
		{
			mCrazyDaveDialogStart = 2411;
			mBoard->mChallenge->mShowBowlingLine = true;
		}
		mBoard->mShowShovel = true;
	}
	else if (mApp->IsFirstTimeAdventureMode() && aLevel == 21)
	{
		mCrazyDaveDialogStart = 501;
	}
	else if (mApp->IsWhackAZombieLevel() && mApp->IsAdventureMode())
	{
		mCrazyDaveDialogStart = 401;
	}
	else if (mApp->IsLittleTroubleLevel() && mApp->IsAdventureMode())
	{
		mCrazyDaveDialogStart = 701;
	}
	else if (mApp->IsFirstTimeAdventureMode() && aLevel == 31)
	{
		mCrazyDaveDialogStart = 801;
	}
	else if (mApp->IsScaryPotterLevel() && mApp->IsAdventureMode())
	{
		mCrazyDaveDialogStart = 2500;
	}
	else if (mApp->IsStormyNightLevel() && mApp->IsAdventureMode())
	{
		mCrazyDaveDialogStart = 1101;
	}
	else if (mApp->IsFirstTimeAdventureMode() && aLevel == 41)
	{
		mCrazyDaveDialogStart = 1201;
	}
	else if (mApp->IsBungeeBlitzLevel() && mApp->IsAdventureMode())
	{
		mCrazyDaveDialogStart = mApp->IsFirstTimeAdventureMode() ? 1301 : 1304;
	}
	else if (!mApp->IsFirstTimeAdventureMode() && aLevel == 1)
	{
		mCrazyDaveDialogStart = 1601;
	}
	else if (mApp->mGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_1)
	{
		mCrazyDaveDialogStart = 2200;
	}
	else if (mApp->mGameMode == GameMode::GAMEMODE_UPSELL)
	{
		mCrazyDaveDialogStart = 3300;
		mUpsellHideBoard = true;
		mBoard->mMenuButton->mBtnNoDraw = false;
	}
	else if (mApp->mGameMode == GameMode::GAMEMODE_SCARY_POTTER_1 && !mApp->HasBeatenChallenge(GameMode::GAMEMODE_SCARY_POTTER_1))
	{
		mCrazyDaveDialogStart = 3000;
	}
	else if (mApp->IsFinalBossLevel() && mApp->IsAdventureMode() && !isRestart)
	{
		mCrazyDaveDialogStart = 2300;
	}
	else if (mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM)
	{
		if (mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_TREE_FOOD] < PURCHASE_COUNT_OFFSET)
		{
			mCrazyDaveDialogStart = 3200;
			mBoard->mStoreButton->mBtnNoDraw = true;
		}
	}
	if (mCrazyDaveDialogStart != -1)
	{
		mCrazyDaveTime = TimeEarlyDaveLeaveEnd - TimePanRightStart;
		if (mApp->IsFinalBossLevel() && mApp->IsAdventureMode())
		{
			mCrazyDaveTime += 4000;
		}
	}

	if (mBoard->StageHasFog())
	{
		mFogTime = TimeFogRollIn - mSodTime - mLawnMowerTime - TimeReadySetPlantStart + 2000;
	}
	else
	{
		mFogTime = 0;
	}

	if (mApp->IsFinalBossLevel())
	{
		mBossTime = 4000;
	}
	else
	{
		mBossTime = 0;
	}

	if (IsScrolledLeftAtStart())
	{
		mBoard->Move(220, 0);
	}
	if (IsNonScrollingCutscene() && mCrazyDaveTime == 0)
	{
		CancelIntro();
		return;
	}

	if (mApp->IsFinalBossLevel() || mApp->IsScaryPotterLevel() || mApp->IsWallnutBowlingLevel())
	{
		PreloadResources();
		PlaceLawnItems();
	}

	std::string aHouseMessage;
	if (mCrazyDaveTime <= 0 && mApp->mGameMode != GameMode::GAMEMODE_INTRO && !mApp->IsRelayRoomMatch())
	{
		if (mApp->IsSurvivalMode())
		{
			aHouseMessage = mApp->GetCurrentChallengeDef().mChallengeName;
		}
		else if (mApp->IsAdventureMode())
		{
			if (mBoard->mBackground == BackgroundType::BACKGROUND_1_DAY || mBoard->mBackground == BackgroundType::BACKGROUND_2_NIGHT)
			{
				aHouseMessage = PvzpStringTranslate("[PLAYERS_HOUSE]");
			}
			else if (mBoard->mBackground == BackgroundType::BACKGROUND_3_POOL || mBoard->mBackground == BackgroundType::BACKGROUND_4_FOG)
			{
				aHouseMessage = PvzpStringTranslate("[PLAYERS_BACKYARD]");
			}
			else if (mBoard->mBackground == BackgroundType::BACKGROUND_5_ROOF || mBoard->mBackground == BackgroundType::BACKGROUND_6_BOSS)
			{
				aHouseMessage = PvzpStringTranslate("[PLAYERS_ROOF]");
			}
			else
			{
				PVZP_ASSERT(false);
			}
		}
		else
		{
			aHouseMessage = mApp->GetChallengeDisplayName(mApp->mGameMode);
		}
	}

	aHouseMessage = PvzpReplaceString(aHouseMessage, "{PLAYER}", mApp->mPlayerInfo->mName);
	if (!aHouseMessage.empty())
	{
		mBoard->DisplayAdvice(aHouseMessage, MessageStyle::MESSAGE_STYLE_HOUSE_NAME, AdviceType::ADVICE_NONE);
	}

	if (mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM)
	{
		mApp->mMusic->MakeSureMusicIsPlaying(MusicTune::MUSIC_TUNE_ZEN_GARDEN);
	}
	else if (mApp->mGameMode == GameMode::GAMEMODE_UPSELL)
	{
		mApp->mMusic->StopAllMusic();
	}
	else if (mApp->mGameMode == GameMode::GAMEMODE_INTRO)
	{
		mApp->mMusic->MakeSureMusicIsPlaying(MusicTune::MUSIC_TUNE_POOL_WATERYGRAVES);
	}
	else if (mCrazyDaveTime > 0)
	{
		mApp->mMusic->MakeSureMusicIsPlaying(MusicTune::MUSIC_TUNE_TITLE_CRAZY_DAVE_MAIN_THEME);
	}
	else if (mApp->IsFinalBossLevel())
	{
		mApp->mMusic->StopAllMusic();
	}
	else
	{
		mApp->mMusic->MakeSureMusicIsPlaying(MusicTune::MUSIC_TUNE_CHOOSE_YOUR_SEEDS);
	}
}

bool CutScene::IsBeforePreloading()
{
	return mApp->mGameScene == GameScenes::SCENE_LEVEL_INTRO && !mPreloaded;
}

void CutScene::CancelIntro()
{
	if (mApp->IsRelayRoomMatch())
		return;

	PreloadResources();
	PlaceStreetZombies();
	if (mCutsceneTime < mCrazyDaveTime + TimePanRightEnd)
	{
		mCutsceneTime = TimeSeedChoserSlideOnEnd + mCrazyDaveTime - 20;
		if (!IsNonScrollingCutscene())
		{
			mBoard->Move(mApp->mWidth - BOARD_IMAGE_WIDTH_OFFSET, 0);
		}
		if (mBoard->mAdvice->mMessageStyle == MessageStyle::MESSAGE_STYLE_HOUSE_NAME)
		{
			mBoard->ClearAdvice(AdviceType::ADVICE_NONE);
		}

		if (mCrazyDaveDialogStart != -1)
		{
			if (mApp->mCrazyDaveState == CrazyDaveState::CRAZY_DAVE_OFF)
			{
				mApp->CrazyDaveEnter();
			}
			mApp->mCrazyDaveMessageIndex = mCrazyDaveDialogStart;
		}
		while (mApp->mCrazyDaveMessageIndex != -1)
		{
			AdvanceCrazyDaveDialog(true);
		}

		if (mBoard->mLevel == 5)
		{
			for (Plant* aPlant : mBoard->mPlants)
			{
				if (aPlant->mDead)
					continue;
				aPlant->Die();
			}
			mBoard->mChallenge->mShowBowlingLine = true;
		}
	}
	mApp->CrazyDaveDie();

	if (mCutsceneTime > mCrazyDaveTime + TimePanLeftStart || !mBoard->ChooseSeedsOnCurrentLevel())
	{
		// Fast-forward the cutscene to the end of the level intro
		mCutsceneTime = TimeIntroEnd + mLawnMowerTime + mSodTime + mGraveStoneTime + mCrazyDaveTime + mFogTime + mBossTime + mReadySetPlantTime - 20;

		PlaceLawnItems();
		if (mApp->IsStormyNightLevel())
		{
			mBoard->mChallenge->mChallengeStateCounter = 0;
		}
		if (mApp->IsFinalBossLevel())
		{
			mBoard->mChallenge->PlayBossEnter();
		}
		if (!mApp->IsChallengeWithoutSeedBank())
		{
			mBoard->mSeedBank->Move(SEED_BANK_OFFSET_X_END, 0);
		}

		mBoard->mEnableGraveStones = true;
		ShowShovel();

		if (mApp->IsFinalBossLevel())
		{
			mApp->mMusic->StartGameMusic();
		}

		if (mBoard->mFogBlownCountDown > 0)
		{
			mBoard->mFogBlownCountDown = 0;
			mBoard->mFogOffset = 0;
		}

		if (mBoard->mTutorialState != TutorialState::TUTORIAL_ZEN_GARDEN_PICKUP_WATER)
		{
			mBoard->mMenuButton->mBtnNoDraw = false;
		}
		mApp->mSoundSystem->StopFoley(FoleyType::FOLEY_DIGGER);
	}
}

void CutScene::AddGraveStoneParticles()
{
	for (GridItem* aGridItem : mBoard->mGridItems)
	{
		if (aGridItem->mDead)
			continue;
		if (aGridItem->mGridItemType == GridItemType::GRIDITEM_GRAVESTONE)
		{
			aGridItem->AddGraveStoneParticles();
		}
	}
}

void CutScene::AddFlowerPots()
{
	int aPotColumns = 0;
	if (mBoard->mLevel == 41)
	{
		aPotColumns = 5;
	}
	else if (mBoard->mLevel == 42)
	{
		aPotColumns = 4;
	}
	else if (mBoard->mLevel >= 43 && mBoard->mLevel <= 50)
	{
		aPotColumns = 3;
	}
	else if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_COLUMN)
	{
		aPotColumns = 8;
	}
	else if (mBoard->StageHasRoof())
	{
		aPotColumns = 3;
	}

	for (int x = 0; x < aPotColumns; x++)
	{
		for (int y = 0; y < MAX_GRID_SIZE_Y; y++)
		{
			if (mBoard->CanPlantAt(x, y, SeedType::SEED_FLOWERPOT) == PlantingReason::PLANTING_OK)
			{
				mBoard->NewPlant(x, y, SeedType::SEED_FLOWERPOT, SeedType::SEED_NONE);
			}
		}
	}
}

int CutScene::CalcPosition(int theTimeStart, int theTimeEnd, int thePositionStart, int thePositionEnd)
{
	return PvzpAnimateCurve(theTimeStart, theTimeEnd, mCutsceneTime, thePositionStart, thePositionEnd, PvzpCurves::CURVE_EASE_IN_OUT);
}

void CutScene::AnimateBoard()
{
	int aTimePanRightStart = TimePanRightStart + mCrazyDaveTime;
	int aTimePanRightEnd = TimePanRightEnd + mCrazyDaveTime;
	int aTimePanLeftStart = TimePanLeftStart + mCrazyDaveTime;
	int aTimePanLeftEnd = TimePanLeftEnd + mCrazyDaveTime;

	// Crazy Dave animation
	if (mCrazyDaveTime > 0)
	{
		if (mCutsceneTime == TimeEarlyDaveEnterStart)
		{
			mApp->CrazyDaveEnter();
			if (mApp->mGameMode == GameMode::GAMEMODE_UPSELL)
			{
				Reanimation* aDaveReanim = mApp->ReanimationTryToGet(mApp->mCrazyDaveReanimID);
				aDaveReanim->PlayReanim("anim_enterup", REANIM_PLAY_ONCE_AND_HOLD, 0, 12);
				aDaveReanim->SetPosition(150, 70);
			}
		}

		if (mCutsceneTime == TimeEarlyDaveEnterEnd && mCrazyDaveDialogStart != -1 &&
			mApp->mGameMode != GameMode::GAMEMODE_UPSELL)
		{
			mApp->CrazyDaveTalkIndex(mCrazyDaveDialogStart);
			mCrazyDaveDialogStart = -1;
		}

		if (mCutsceneTime == TimeEarlyDaveLeaveEnd && IsNonScrollingCutscene())
		{
			mCutsceneTime = aTimePanLeftEnd;
		}
	}

	// Pan the board right
	int aBoardOffset = IsScrolledLeftAtStart() ? BOARD_OFFSET : 0;
	if (mCutsceneTime <= aTimePanRightStart)
	{
		mBoard->Move(aBoardOffset, 0);
	}
	if (mCutsceneTime > aTimePanRightStart && mCutsceneTime <= aTimePanRightEnd)
	{
		int aPanOffset = CalcPosition(aTimePanRightStart, aTimePanRightEnd, -aBoardOffset, BOARD_IMAGE_WIDTH_OFFSET - mApp->mWidth);
		mBoard->Move(-aPanOffset, 0);
	}

	// Seed chooser animation
	if (mBoard->ChooseSeedsOnCurrentLevel())
	{
		int aTimeSeedChoserSlideOnStart = TimeSeedChoserSlideOnStart + mCrazyDaveTime;
		int aTimeSeedChoserSlideOnEnd = TimeSeedChoserSlideOnEnd + mCrazyDaveTime;
		SeedChooserScreen* aSeedChoser = mApp->mSeedChooserScreen.get();
		// Seed chooser slides on
		if (mCutsceneTime > aTimeSeedChoserSlideOnStart && mCutsceneTime <= aTimeSeedChoserSlideOnEnd)
		{
			aSeedChoser->Move(0, CalcPosition(aTimeSeedChoserSlideOnStart, aTimeSeedChoserSlideOnEnd, SEED_CHOOSER_OFFSET_Y, 0));
			aSeedChoser->mMenuSlideOffset = CalcPosition(aTimeSeedChoserSlideOnStart, aTimeSeedChoserSlideOnEnd, -40, 0);
			aSeedChoser->mMenuButton->mBtnNoDraw = false;
		}
		// Seed chooser slides off
		int aTimeSeedChoserSlideOffStart = TimeSeedChoserSlideOffStart + mCrazyDaveTime;
		int aTimeSeedChoserSlideOffEnd = TimeSeedChoserSlideOffEnd + mCrazyDaveTime;
		if (mCutsceneTime > aTimeSeedChoserSlideOffStart && mCutsceneTime <= aTimeSeedChoserSlideOffEnd)
		{
			aSeedChoser->Move(0, CalcPosition(aTimeSeedChoserSlideOffStart, aTimeSeedChoserSlideOffEnd, 0, SEED_CHOOSER_OFFSET_Y));
			aSeedChoser->mMenuButton->mDisabled = true;
		}
	}

	// Pan the board left
	if (mCutsceneTime > aTimePanLeftStart)
	{
		int aPanOffset = CalcPosition(aTimePanLeftStart, aTimePanLeftEnd, BOARD_IMAGE_WIDTH_OFFSET - mApp->mWidth, 0);
		mBoard->Move(-aPanOffset, 0);
	}

	// Seed bank animation
	int aTimePrepareEnd = 0;
	if (!mBoard->ChooseSeedsOnCurrentLevel())
	{
		aTimePrepareEnd = mBossTime + mFogTime + mGraveStoneTime + mSodTime - TimeSeedChoserSlideOnStart + TimePanLeftEnd;
	}
	int aTimeSeedBankOnStart = TimeSeedBankOnStart + aTimePrepareEnd + mCrazyDaveTime;
	int aTimeSeedBankOnEnd = TimeSeedBankOnEnd + aTimePrepareEnd + mCrazyDaveTime;
	if (!mApp->IsChallengeWithoutSeedBank() && mCutsceneTime > aTimeSeedBankOnStart && mCutsceneTime <= aTimeSeedBankOnEnd)
	{
		int aSeedBankY = CalcPosition(aTimeSeedBankOnStart, aTimeSeedBankOnEnd, -IMAGE_SEEDBANK->GetHeight(), 0);
		mBoard->mSeedBank->Move(SEED_BANK_OFFSET_X, aSeedBankY);
	}
	int aTimeSeedBankRightStart = TimeSeedBankRightStart + mCrazyDaveTime;
	int aTimeSeedBankRightEnd = TimeSeedBankRightEnd + mCrazyDaveTime;
	if (mCutsceneTime > aTimeSeedBankRightStart)
	{
		int aSeedBankX = CalcPosition(aTimeSeedBankRightStart, aTimeSeedBankRightEnd, SEED_BANK_OFFSET_X, SEED_BANK_OFFSET_X_END);
		int aDarken = PvzpAnimateCurve(aTimeSeedBankRightStart, aTimeSeedBankRightEnd, mCutsceneTime, 255, 128, PvzpCurves::CURVE_EASE_OUT);
		mBoard->mSeedBank->mCutSceneDarken = aDarken;
		mBoard->mSeedBank->Move(aSeedBankX, mBoard->mSeedBank->mY);
	}

	// Sod rolling on early adventure levels
	if (mSodTime > 0)
	{
		int aTimeRollSodStart = TimeRollSodStart + mCrazyDaveTime;
		int aTimeRollSodEnd = TimeRollSodEnd + mCrazyDaveTime;
		mBoard->mSodPosition = PvzpAnimateCurve(aTimeRollSodStart, aTimeRollSodEnd, mCutsceneTime, 0, 1000, PvzpCurves::CURVE_LINEAR);

		if (mCutsceneTime == aTimeRollSodStart)
		{
			mApp->PlayFoley(FoleyType::FOLEY_DIGGER);
			if (mBoard->mLevel == 1)
			{
				mApp->AddReanimation(0, 0, Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_TOP, 0, 0), ReanimationType::REANIM_SODROLL);
				mApp->AddPvzpParticle(35, 348, Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_TOP, 0, 1), ParticleEffect::PARTICLE_SOD_ROLL);
			}
			else if (mBoard->mLevel == 2)
			{
				mApp->AddReanimation(0, -102, Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_TOP, 0, 0), ReanimationType::REANIM_SODROLL);
				mApp->AddReanimation(0, 111, Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_TOP, 0, 0), ReanimationType::REANIM_SODROLL);
				mApp->AddPvzpParticle(35, 246, Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_TOP, 0, 1), ParticleEffect::PARTICLE_SOD_ROLL);
				mApp->AddPvzpParticle(35, 459, Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_TOP, 0, 1), ParticleEffect::PARTICLE_SOD_ROLL);
			}
			else if (mBoard->mLevel == 4)
			{
				mApp->AddReanimation(-3, -198, Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_TOP, 0, 0), ReanimationType::REANIM_SODROLL);
				mApp->AddReanimation(-3, 203, Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_TOP, 0, 0), ReanimationType::REANIM_SODROLL);
				mApp->AddPvzpParticle(32, 150, Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_TOP, 0, 1), ParticleEffect::PARTICLE_SOD_ROLL);
				mApp->AddPvzpParticle(32, 511, Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_TOP, 0, 1), ParticleEffect::PARTICLE_SOD_ROLL);
			}
		}

		if (mCutsceneTime == aTimeRollSodEnd)
		{
			mApp->mSoundSystem->StopFoley(FoleyType::FOLEY_DIGGER);
		}
	}

	// Grave stones appearing on night levels
	if (mGraveStoneTime > 0)
	{
		int aTimeGraveStoneStart = mSodTime + TimeGraveStoneStart + mCrazyDaveTime;
		if (mCutsceneTime == aTimeGraveStoneStart)
		{
			mBoard->mEnableGraveStones = true;
			AddGraveStoneParticles();
		}
	}

	// Place lawn items when the board starts panning left
	if (mCutsceneTime == aTimePanLeftStart)
	{
		PlaceLawnItems();
	}

	// Lawn mowers rolling in
	if (!IsSurvivalRepick())
	{
		for (int aGridY = 0; aGridY < MAX_GRID_SIZE_Y; aGridY++)
		{
			int aTimeLawnMowerStart = TimeLawnMowerStart[aGridY] + mSodTime + mGraveStoneTime + mCrazyDaveTime;
			if (mCutsceneTime > aTimeLawnMowerStart)
			{
				LawnMower* aLawnMower = mBoard->FindLawnMowerInRow(aGridY);
				if (aLawnMower)
				{
					aLawnMower->mVisible = true;
					aLawnMower->mPosX = CalcPosition(aTimeLawnMowerStart, aTimeLawnMowerStart + TimeLawnMowerDuration, -80, -21);
				}
			}
		}
	}

	// Fog rolling in
	if (mBoard->mFogBlownCountDown > 0)
	{
		int aTimeFogRollIn = TimeFogRollIn + mSodTime + mGraveStoneTime + mCrazyDaveTime;
		if (mCutsceneTime > aTimeFogRollIn)
		{
			if (mBoard->mFogBlownCountDown > 200)
			{
				mBoard->mFogBlownCountDown = 200;
			}
			mBoard->mFogBlownCountDown--;
		}
	}

	// Storm flash
	if (mApp->IsStormyNightLevel() && (mCutsceneTime == aTimePanRightEnd - 1000 || mCutsceneTime == aTimePanLeftEnd))
	{
		mBoard->mChallenge->mChallengeState = ChallengeState::STATECHALLENGE_STORM_FLASH_2;
		mBoard->mChallenge->mChallengeStateCounter = 310;
	}

	// Dr. Zomboss enters
	if (mBossTime > 0)
	{
		int aTimeBossEnter = TimeReadySetPlantStart + mLawnMowerTime + mCrazyDaveTime;
		if (mCutsceneTime == aTimeBossEnter)
		{
			mBoard->mChallenge->PlayBossEnter();
		}
	}

	// Boss level music
	if (mApp->IsFinalBossLevel() && mCutsceneTime == aTimeSeedBankOnStart)
	{
		mApp->mMusic->StartGameMusic();
	}

	// Ready Set Plant animation
	int aTimeReadySetPlant = TimeReadySetPlantStart + mLawnMowerTime + mSodTime + mGraveStoneTime + mCrazyDaveTime + mFogTime + mBossTime;
	if (mReadySetPlantTime > 0 && mCutsceneTime == aTimeReadySetPlant)
		PlayReadySetPlant();
	if (mReadySetPlantTime == 0 && mCutsceneTime == aTimeReadySetPlant - 2000)
	{
		if (!mApp->IsFinalBossLevel())
		{
			mApp->mMusic->FadeOut(200);
		}
	}

	mApp->mSeedChooserScreen->mParent->BringToFront(mApp->mSeedChooserScreen.get());
}

void CutScene::ShowShovel()
{
	if (mApp->IsWhackAZombieLevel() ||
		mApp->IsWallnutBowlingLevel() ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED_TWIST ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZOMBIQUARIUM ||
		mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM ||
		mApp->IsIZombieLevel())
		return;

	if (!mApp->IsFirstTimeAdventureMode() || mBoard->mLevel > 4)
	{
		mBoard->mShowShovel = true;
	}
}

bool CutScene::IsInShovelTutorial()
{
	return
		mBoard->mTutorialState == TutorialState::TUTORIAL_SHOVEL_PICKUP ||
		mBoard->mTutorialState == TutorialState::TUTORIAL_SHOVEL_DIG ||
		mBoard->mTutorialState == TutorialState::TUTORIAL_SHOVEL_KEEP_DIGGING;
}

void CutScene::StartSeedChooser()
{
	mApp->mSeedChooserScreen->mMouseVisible = true;
	mSeedChoosing = true;
	mApp->mSeedChooserScreen->StartCoopDraftClock();
	mApp->mWidgetManager->SetFocus(mApp->mSeedChooserScreen.get());
}

void CutScene::EndSeedChooser()
{
	mApp->mSeedChooserScreen->mMouseVisible = false;
	mSeedChoosing = false;
	mCutsceneTime = mCrazyDaveTime + TimeSeedChoserSlideOnEnd + 10;
	mApp->mWidgetManager->SetFocus(mBoard);
}

bool CutScene::IsShowingCrazyDave()
{
	return mApp->mGameScene == GameScenes::SCENE_LEVEL_INTRO && (mCrazyDaveTime > 0 && mCutsceneTime < TimePanRightEnd + mCrazyDaveTime);
}

void CutScene::StartAugmentTestIntro()
{
	mCutsceneTime = 0;
	mMutatorRevealTicks = 0;
	mBoard->mMenuButton->mBtnNoDraw = true;
}

bool CutScene::AdvanceMutatorReveal()
{
	if ((!mApp->UsesRelayCombatRules() && !mBoard->HasWaterwayTracks()) || mMutatorRevealTicks >= MutatorRevealEndTick ||
		(!mBoard->HasRelayPortalMutator() && !mBoard->HasProtectSunflowerMutator() &&
			!mBoard->HasRandomProjectilesMutator() &&
			!mBoard->HasVaseDropMutator() && !mBoard->HasBlindBoxMutator() && !mBoard->HasGiantTossArenaMutator() && !mBoard->HasLightningNight() && !mBoard->HasFullPool() && !mBoard->HasColumnMutator() && !mBoard->HasWaterwayTracks()))
		return false;
	++mMutatorRevealTicks;
	if (mMutatorRevealTicks == 1)
	{
		Plant::PreloadPlantResources(SEED_UMBRELLA);
		Plant::PreloadPlantResources(SEED_FLOWERPOT);
	}
	if (mMutatorRevealTicks == MutatorSpinTicks)
		mApp->PlaySample(SOUND_GRAVEBUTTON);
	return true;
}

void CutScene::PlayReadySetPlant(bool theFadeMusic)
{
	mApp->AddReanimation(400, 324, Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_SCREEN_FADE, 0, 0), ReanimationType::REANIM_READYSETPLANT);
	mApp->PlaySample(SOUND_READYSETPLANT);
	if (theFadeMusic && !mApp->IsFinalBossLevel())
		mApp->mMusic->FadeOut(150);
}

void CutScene::Update()
{
	if (mPreUpdatingBoard)
		return;

	if (IsShowingCrazyDave() && (!mBoard->mPaused || mApp->mGameMode != GameMode::GAMEMODE_UPSELL))
	{
		mApp->UpdateCrazyDave();
	}

	if (mBoard->mPaused)
		return;

	if (mApp->mGameScene == GameScenes::SCENE_ZOMBIES_WON)
	{
		mCutsceneTime += 10;
		UpdateZombiesWon();
		return;
	}

	if (mApp->mGameScene != GameScenes::SCENE_LEVEL_INTRO || mBoard->mBoardUpdateCounter <= 1) // the first frame is drawn after the first update tick, so defer one tick deterministically
		return;

	if (mApp->mAugmentTestActive)
	{
		if (AdvanceMutatorReveal())
			return;
		mCutsceneTime += 10;
		if (mCutsceneTime == 10)
			PlayReadySetPlant();
		else if (mCutsceneTime > TimeReadySetPlantEnd - TimeReadySetPlantStart)
		{
			mBoard->mMenuButton->mBtnNoDraw = false;
			mApp->StartPlaying();
		}
		return;
	}

	if (!mPreloaded)
	{
		PreloadResources();
	}
	if (!mPlacedZombies)
	{
		PlaceStreetZombies();
	}
	if (IsNonScrollingCutscene() || !mBoard->ChooseSeedsOnCurrentLevel())
	{
		PlaceLawnItems();
	}

	// Updates before seed choosing
	bool aCutsceneTimeStop = false;
	if (mSeedChoosing || mApp->mCrazyDaveMessageIndex != -1 || IsInShovelTutorial())
	{
		aCutsceneTimeStop = true;
	}
	if (mApp->mGameMode == GameMode::GAMEMODE_UPSELL)
	{
		UpdateUpsell();
		if (mApp->mCrazyDaveState != CrazyDaveState::CRAZY_DAVE_OFF && mApp->mCrazyDaveState != CrazyDaveState::CRAZY_DAVE_ENTERING)
		{
			aCutsceneTimeStop = true;
		}
	}
	if (mApp->mGameMode == GameMode::GAMEMODE_INTRO)
	{
		mCutsceneTime += 10;
		UpdateIntro();
		return;
	}
	if (!aCutsceneTimeStop)
	{
		const int aReadyTime = TimeReadySetPlantStart + mLawnMowerTime + mSodTime + mGraveStoneTime +
			mCrazyDaveTime + mFogTime + mBossTime;
		const bool aRevealBeforeChoosing = mApp->IsRelayRoomMatch() && mBoard->ChooseSeedsOnCurrentLevel();
		const int aRevealTime = aRevealBeforeChoosing ? TimePanRightStart + mCrazyDaveTime : aReadyTime;
		if ((aRevealBeforeChoosing || mReadySetPlantTime > 0) &&
			mCutsceneTime + 10 == aRevealTime && AdvanceMutatorReveal())
			return;
		mCutsceneTime += 10;
		if (mCutsceneTime == TimeSeedChoserSlideOnEnd + mCrazyDaveTime && mBoard->ChooseSeedsOnCurrentLevel())
		{
			StartSeedChooser();
		}
	}

	// Check whether the cutscene is over
	int aTimeStart = TimeIntroEnd + mLawnMowerTime + mSodTime + mGraveStoneTime + mCrazyDaveTime + mFogTime + mBossTime + mReadySetPlantTime;
	if (mCutsceneTime >= aTimeStart)
	{
		mBoard->RemoveCutsceneZombies();
		if (mBoard->mTutorialState != TutorialState::TUTORIAL_ZEN_GARDEN_PICKUP_WATER)
		{
			mBoard->mMenuButton->mBtnNoDraw = false;
		}

		ShowShovel();
		mApp->StartPlaying();
		return;
	}

	AnimateBoard();
}

namespace
{
struct MutatorCardText
{
	const char* nameKey;
	const char* name;
	const char* ruleKey;
	const char* rule;
};

constexpr MutatorCardText MutatorText[] = {
	{"RELAY_MUTATOR_PORTAL", "Portal Combat", "RELAY_MUTATOR_PORTAL_RULE", "Matching gates redirect zombies, shots, and lawn mowers."},
	{"RELAY_MUTATOR_PROTECT_SUNFLOWER", "Protect the Sunflower", "RELAY_MUTATOR_PROTECT_SUNFLOWER_RULE", "Keep every golden sunflower alive for a Prismatic Hex."},
	{"RELAY_MUTATOR_ACID_RAIN", "Acid Rain", "RELAY_MUTATOR_ACID_RAIN_RULE", "Shelter under Umbrella Leaves to avoid corrosive rain."},
	{"RELAY_MUTATOR_VASE_DROP", "Mystery Vase Drop", "RELAY_MUTATOR_VASE_DROP_RULE", "Break vases for plants, sun, or surprise zombies."},
	{"RELAY_MUTATOR_RANDOM_PROJECTILES", "Random Projectiles", "RELAY_MUTATOR_RANDOM_PROJECTILES_RULE", "Shots turn random; zombies move and bite 50% faster."},
	{"RELAY_MUTATOR_BLIND_BOX", "Zombie Blind Box", "RELAY_MUTATOR_BLIND_BOX_RULE", "Zombies arrive inside mystery vases; break them to reveal what is inside."},
	{"RELAY_MUTATOR_GIANT_TOSS_ARENA", "Gargantuar Legion", "RELAY_MUTATOR_GIANT_TOSS_ARENA_RULE", "Gargantuars spawn with escorts. Imps move and bite faster. The last slot holds Blover or Umbrella Leaf."},
	{"RELAY_MUTATOR_LIGHTNING_NIGHT", "Lightning Night", "RELAY_MUTATOR_LIGHTNING_NIGHT_RULE", "Lightning briefly lights the lawn. The last slot is locked to Plantern."},
	{"RELAY_MUTATOR_FULL_POOL", "Full Pool", "RELAY_MUTATOR_FULL_POOL_RULE", "All lanes are water. Slot 4 holds Lily Pad. Smash driftwood for a free plant."},
	{"RELAY_MUTATOR_SNOW_SKATING", "Snow Skating", "RELAY_MUTATOR_SNOW_SKATING_RULE", "Torchwoods shelter nearby plants from snow. Use Flower Pots on frozen water."},
	{"RELAY_MUTATOR_COLUMN_LIKE_YOU_SEE_EM", "Column Like You See 'Em", "RELAY_MUTATOR_COLUMN_LIKE_YOU_SEE_EM_RULE", "Plant entire columns at once. Choose your seeds and face massive waves on the roof."},
	{"RELAY_MUTATOR_WATERWAY_TRACKS", "Waterway Switch", "RELAY_MUTATOR_WATERWAY_TRACKS_RULE", "Move the platform along the track in column 5; slot 4 locks Lily Pad. Plants on a moving platform pause their attacks and production."},
};
static_assert(std::size(MutatorText) == MutatorCardCount);

void DrawMutatorStone(Graphics& g, const Rect& bounds)
{
	Image* pieces[3][3] = {
		{IMAGE_DIALOG_TOPLEFT, IMAGE_DIALOG_TOPMIDDLE, IMAGE_DIALOG_TOPRIGHT},
		{IMAGE_DIALOG_CENTERLEFT, IMAGE_DIALOG_CENTERMIDDLE, IMAGE_DIALOG_CENTERRIGHT},
		{IMAGE_DIALOG_BOTTOMLEFT, IMAGE_DIALOG_BOTTOMMIDDLE, IMAGE_DIALOG_BOTTOMRIGHT},
	};
	constexpr int edge = 19;
	const int xs[] = {bounds.mX, bounds.mX + edge, bounds.mX + bounds.mWidth - edge, bounds.mX + bounds.mWidth};
	const int ys[] = {bounds.mY, bounds.mY + edge, bounds.mY + bounds.mHeight - edge, bounds.mY + bounds.mHeight};
	for (int row = 0; row < 3; ++row)
	{
		for (int col = 0; col < 3; ++col)
		{
			g.DrawImage(pieces[row][col], xs[col], ys[row], xs[col + 1] - xs[col], ys[row + 1] - ys[row]);
		}
	}
}

void DrawMutatorEmblem(Graphics& g, int kind, int x, int y)
{
	const auto drawCentered = [&](Image* image, const Rect& source, int centerX, int centerY, int size) {
		const int extent = std::max(source.mWidth, source.mHeight);
		const int width = source.mWidth * size / extent;
		const int height = source.mHeight * size / extent;
		g.DrawImage(image, Rect(centerX - width / 2, centerY - height / 2, width, height), source);
	};
	switch (kind)
	{
	case Portal:
		for (int gate = 0; gate < 2; ++gate)
		{
			const int center = x + (gate ? 13 : -13);
			g.SetColor(gate ? Color(255, 174, 105) : Color(154, 222, 255));
			for (int segment = 0; segment < 20; ++segment)
			{
				const float first = segment * 0.31415927f;
				const float next = (segment + 1) * 0.31415927f;
				for (int inset = 0; inset < 3; ++inset)
					g.DrawLine(center + (10 - inset) * std::cos(first), y + (18 - inset) * std::sin(first),
						center + (10 - inset) * std::cos(next), y + (18 - inset) * std::sin(next));
			}
		}
		break;
	case Sunflower:
		drawCentered(IMAGE_SUNFLOWER_TROPHY, Rect(0, 0, IMAGE_SUNFLOWER_TROPHY->mWidth, IMAGE_SUNFLOWER_TROPHY->mHeight), x, y, 48);
		break;
	case Rain:
		SeedPacketDrawSeed(&g, x - 25.0f, y - 25.0f, SEED_UMBRELLA, SEED_NONE, 0.0f, 0.0f, 0.65f);
		g.SetColor(Color(171, 220, 128));
		for (int i = -1; i <= 1; ++i)
			g.DrawLine(x + i * 13 + 6, y - 24, x + i * 13 + 2, y - 16);
		break;
	case Vase:
		drawCentered(IMAGE_SCARY_POT, Rect(0, IMAGE_SCARY_POT->GetCelHeight(),
			IMAGE_SCARY_POT->GetCelWidth(), IMAGE_SCARY_POT->GetCelHeight()), x, y, 46);
		break;
	case BlindBox:
		drawCentered(IMAGE_SCARY_POT, Rect(IMAGE_SCARY_POT->GetCelWidth() * 2, IMAGE_SCARY_POT->GetCelHeight(),
			IMAGE_SCARY_POT->GetCelWidth(), IMAGE_SCARY_POT->GetCelHeight()), x, y, 46);
		break;
	case WaterwaySwitch:
		g.SetColor(Color(83, 198, 235));
		g.DrawLine(x - 21, y - 15, x + 5, y);
		g.DrawLine(x - 21, y + 15, x + 5, y);
		g.DrawLine(x + 5, y, x + 22, y);
		g.SetColor(Color(196, 154, 91));
		g.FillRect(x - 5, y - 23, 4, 46);
		g.FillRect(x + 8, y - 23, 4, 46);
		break;
	case Column:
		for (int row = -1; row <= 1; ++row)
			SeedPacketDrawSeed(&g, x - 15.0f, y - 16.0f + row * 15.0f, SEED_FLOWERPOT, SEED_NONE, 0.0f, 0.0f, 0.4f);
		break;
	case SnowSkating:
		SeedPacketDrawSeed(&g, x - 25.0f, y - 25.0f, SEED_SNOWPEA, SEED_NONE, 0.0f, 0.0f, 0.65f);
		break;
	case FullPool:
		SeedPacketDrawSeed(&g, x - 25.0f, y - 25.0f, SEED_LILYPAD, SEED_NONE, 0.0f, 0.0f, 0.65f);
		break;
	case LightningNight:
		SeedPacketDrawSeed(&g, x - 25.0f, y - 25.0f, SEED_PLANTERN, SEED_NONE, 0.0f, 0.0f, 0.65f);
		break;
	case GiantTossArena:
		drawCentered(IMAGE_REANIM_ZOMBIE_GARGANTUAR_HEAD2, Rect(0, 0, IMAGE_REANIM_ZOMBIE_GARGANTUAR_HEAD2->mWidth,
			IMAGE_REANIM_ZOMBIE_GARGANTUAR_HEAD2->mHeight), x, y, 48);
		break;
	case Projectiles:
		drawCentered(IMAGE_PROJECTILEPEA, Rect(0, 0, IMAGE_PROJECTILEPEA->mWidth, IMAGE_PROJECTILEPEA->mHeight), x - 11, y + 6, 23);
		drawCentered(IMAGE_PROJECTILESNOWPEA, Rect(0, 0, IMAGE_PROJECTILESNOWPEA->mWidth, IMAGE_PROJECTILESNOWPEA->mHeight), x + 12, y - 7, 24);
		break;
	}
}
}

int CutScene::MutatorRevealCard() const
{
	return mBoard->HasWaterwayTracks() ? WaterwaySwitch :
		mBoard->HasProtectSunflowerMutator() ? Sunflower :
		mBoard->HasVaseDropMutator() ? Vase :
		mBoard->HasBlindBoxMutator() ? BlindBox :
		mBoard->HasGiantTossArenaMutator() ? GiantTossArena :
		mBoard->HasLightningNight() ? LightningNight :
		mBoard->HasFullPool() ? FullPool :
		mBoard->HasColumnMutator() ? Column :
		mBoard->HasRandomProjectilesMutator() ? Projectiles : Portal;
}

void CutScene::DrawMutatorReveal(Graphics* g)
{
	if (mApp->mGameScene != SCENE_LEVEL_INTRO)
		return;
	Graphics viewport(*g);
	viewport.Translate(-mBoard->mX, -mBoard->mY);
	DrawMutatorReveal(&viewport, *mApp, mMutatorRevealTicks, MutatorRevealCard());
}

void CutScene::DrawMutatorReveal(Graphics* g, LawnApp& app, int ticks, int winner)
{
	if (ticks <= 0 || winner < 0 || winner >= MutatorCardCount || ticks >= MutatorRevealEndTick)
		return;
	Plant::PreloadPlantResources(SEED_UMBRELLA);

	constexpr int centerX = BOARD_WIDTH / 2;
	constexpr int top = 214, cardWidth = 124, cardHeight = 126, pitch = 136;
	const Color gold(255, 221, 135);
	Graphics draw(*g);
	draw.SetColor(Color(16, 20, 11, 116 * std::min(ticks, 12) / 12));
	draw.FillFullScreenRect();

	if (ticks < MutatorSpinTicks)
	{
		const float remaining = 1.0f - ticks / static_cast<float>(MutatorSpinTicks);
		const int travel = static_cast<int>(9 * pitch * remaining * remaining);
		Graphics cards(draw);
		cards.ClipRect(centerX - 324, top - 12, 648, cardHeight + 24);
		for (int i = -3; i <= 3; ++i)
		{
			const int x = centerX + i * pitch + travel % pitch;
			const int kind = (winner + i - travel / pitch + 3 * MutatorCardCount) % MutatorCardCount;
			const bool selected = std::abs(x - centerX) <= pitch / 2;
			const int y = top + (selected ? -6 : 4);
			const Rect card(x - cardWidth / 2, y, cardWidth, cardHeight);
			DrawMutatorStone(cards, card);
			DrawMutatorEmblem(cards, kind, x, y + 43);
			const auto& text = MutatorText[kind];
			PvzpDrawStringWrapped(&cards, app.GetString(text.nameKey, text.name), Rect(card.mX + 10, y + 69, cardWidth - 20, 40),
				FONT_BRIANNETOD16, selected ? gold : Color(235, 229, 207), DS_ALIGN_CENTER_VERTICAL_MIDDLE);
		}
		draw.SetColor(gold);
		for (int row = 0; row < 7; ++row)
			draw.FillRect(centerX - 6 + row, top - 20 + row, 13 - 2 * row, 1);
		return;
	}

	const float expand = std::min(1.0f, (ticks - MutatorSpinTicks) / static_cast<float>(MutatorExpandTicks));
	const float eased = expand * (2.0f - expand);
	const int width = cardWidth + static_cast<int>((492 - cardWidth) * eased);
	const Rect result(centerX - width / 2, top - 6, width, cardHeight);
	DrawMutatorStone(draw, result);
	const auto& text = MutatorText[winner];
	const auto name = app.GetString(text.nameKey, text.name);
	if (expand < 1.0f)
	{
		DrawMutatorEmblem(draw, winner, centerX - static_cast<int>(170 * eased), result.mY + 43 + static_cast<int>(19 * eased));
		PvzpDrawStringWrapped(&draw, name, Rect(centerX - 52, result.mY + 69, 104, 40), FONT_BRIANNETOD16,
			Color(255, 221, 135, static_cast<int>(255 * (1.0f - expand))), DS_ALIGN_CENTER_VERTICAL_MIDDLE);
		return;
	}
	DrawMutatorEmblem(draw, winner, result.mX + 76, result.mY + 62);
	const int textX = result.mX + 122;
	const int textWidth = result.mWidth - 144;
	PvzpDrawStringWrapped(&draw, name, Rect(textX, result.mY + 14, textWidth, 40),
		FONT_DWARVENTODCRAFT18YELLOW, gold, DS_ALIGN_CENTER_VERTICAL_MIDDLE);
	PvzpDrawStringWrapped(&draw, app.GetString(text.ruleKey, text.rule), Rect(textX, result.mY + 54, textWidth, 54),
		FONT_BRIANNETOD16, Color(240, 232, 206), DS_ALIGN_CENTER_VERTICAL_MIDDLE);
}

void CutScene::StartZombiesWon(bool thePlaySound)
{
	mCutsceneTime = 0;
	mBoard->mMenuButton->mBtnNoDraw = true;
	mBoard->mShowShovel = false;
	mApp->mMusic->StopAllMusic();
	mBoard->StopAllZombieSounds();
	if (thePlaySound)
		mApp->PlaySample(SOUND_LOSEMUSIC);
}

void CutScene::UpdateZombiesWon(bool thePlaySound)
{
	if (mCutsceneTime > LostTimePanRightStart && mCutsceneTime <= LostTimePanRightEnd)
	{
		mBoard->Move(CalcPosition(LostTimePanRightStart, LostTimePanRightEnd, 0, BOARD_OFFSET), 0);
	}

	if (thePlaySound && (mCutsceneTime == LostTimeBrainGraphicStart - 400 || mCutsceneTime == LostTimeBrainGraphicStart - 900))
	{
		mApp->PlayFoley(FoleyType::FOLEY_CHOMP);
	}

	// Brain-eating animation and scream
	if (mCutsceneTime == LostTimeBrainGraphicStart)
	{
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_ZOMBIES_WON, true);
		int aRenderPosition = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_SCREEN_FADE, 0, 0);
		if (Reanimation* aReanimation = mApp->AddReanimation(-BOARD_OFFSET, 0, aRenderPosition, ReanimationType::REANIM_ZOMBIES_WON))
		{
			aReanimation->mAnimRate = 12.0f;
			aReanimation->mLoopType = ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD;
			aReanimation->GetTrackInstanceByName("fullscreen")->mTrackColor = Color::Black;
			mZombiesWonReanimID = mApp->ReanimationGetID(aReanimation);
			aReanimation->SetFramesForLayer("ZombiesWon");
		}
		if (thePlaySound)
			mApp->PlayFoley(FoleyType::FOLEY_SCREAM);
	}

	if (mCutsceneTime == LostTimeBrainGraphicShake)
	{
		if (auto* reanim = mApp->ReanimationTryToGet(mZombiesWonReanimID))
			reanim->SetShakeOverride("ZombiesWon", 1.0f);
	}
	if (mCutsceneTime == LostTimeBrainGraphicCancelShake)
	{
		if (auto* reanim = mApp->ReanimationTryToGet(mZombiesWonReanimID))
			reanim->SetShakeOverride("ZombiesWon", 0.0f);
	}
	if (mCutsceneTime == LostTimeBrainGraphicEnd)
	{
		if (auto* reanim = mApp->ReanimationTryToGet(mZombiesWonReanimID))
			reanim->SetFramesForLayer("anim_screen");
	}

	if (mCutsceneTime == LostTimeEnd && !mApp->IsRelayRoomMatch())
	{
		if (mApp->IsSurvivalMode())
		{
			int aFlagsCompleted = mBoard->GetSurvivalFlagsCompleted();
			std::string aFlagsStr = mApp->Pluralize(aFlagsCompleted, "[ONE_FLAG]", "[COUNT_FLAGS]");
			std::string aStr = PvzpReplaceString("[SURVIVAL_DEATH_MESSAGE]", "{FLAGS}", aFlagsStr);
			GameOverDialog* aDialog = new GameOverDialog(aStr, true);
			mApp->AddDialog(Dialogs::DIALOG_GAME_OVER, aDialog);
			mApp->mWidgetManager->SetFocus(aDialog);
		}
		else
		{
			GameOverDialog* aDialog = new GameOverDialog("", false);
			mApp->AddDialog(Dialogs::DIALOG_GAME_OVER, aDialog);
			mApp->mWidgetManager->SetFocus(aDialog);
		}
	}
}

bool CutScene::IsCutSceneOver()
{
	PVZP_ASSERT(mApp->mGameScene == GameScenes::SCENE_ZOMBIES_WON);
	return mCutsceneTime >= LostTimeEnd;
}

void CutScene::ZombieWonClick()
{
	if (IsCutSceneOver() || mApp->mCheatKeys)
	{
		mApp->EndLevel();
	}
}

bool CutScene::HasInteractiveDaveDialogue()
{
	return IsShowingCrazyDave() && !mSeedChoosing && !IsInShovelTutorial();
}

void CutScene::AdvanceCrazyDaveDialog(bool theJustSkipping)
{
	if (mApp->mGameMode == GameMode::GAMEMODE_UPSELL || mApp->mCrazyDaveMessageIndex == -1)
		return;

	// "Pick up the shovel and start digging"
	if (mApp->mCrazyDaveMessageIndex == 2406 && !theJustSkipping)
	{
		mBoard->SetTutorialState(TutorialState::TUTORIAL_SHOVEL_PICKUP);
		mApp->CrazyDaveLeave();
		return;
	}
	// "This is your Tree of Wisdom; I'll give you some fertilizer to get started"
	if (mApp->mCrazyDaveMessageIndex == 3200)
	{
		mApp->mPlayerInfo->mPurchases[STORE_ITEM_TREE_FOOD] = PURCHASE_COUNT_OFFSET + 5;
		mBoard->mMenuButton->mBtnNoDraw = false;
		mBoard->mStoreButton->mBtnNoDraw = false;
	}

	// Advance Dave's dialog; if there is no next line, Dave leaves
	if (!mApp->AdvanceCrazyDaveText())
	{
		mApp->CrazyDaveLeave();
		if (mApp->IsFinalBossLevel() && mApp->IsAdventureMode())
		{
			Reanimation* aCrazyDaveReanim = mApp->ReanimationTryToGet(mApp->mCrazyDaveReanimID);
			aCrazyDaveReanim->PlayReanim("anim_grab", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 0, 18.0f);

			mApp->mMusic->FadeOut(50);
			if (!theJustSkipping)
			{
				mApp->PlaySample(SOUND_BUNGEE_SCREAM);
			}
		}
		else if (mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM)
		{
			mApp->mMusic->MakeSureMusicIsPlaying(MusicTune::MUSIC_TUNE_ZEN_GARDEN);
		}
		else
		{
			if (mBoard->ChooseSeedsOnCurrentLevel())
			{
				mApp->mMusic->MakeSureMusicIsPlaying(MusicTune::MUSIC_TUNE_CHOOSE_YOUR_SEEDS);
			}
			else if (IsNonScrollingCutscene())
			{
				mApp->mMusic->FadeOut(50);
			}
		}
		return;
	}

	int aMessageIndex = mApp->mCrazyDaveMessageIndex;
	// Now_Unused
	if (aMessageIndex == 107 || aMessageIndex == 2407)
	{
		mBoard->mChallenge->ShovelAddWallnuts();
	}
	// "And it's not a shovel, it's a mallet" || "Let's go bowling!"
	if (aMessageIndex == 405 || aMessageIndex == 2411)
	{
		mBoard->mChallenge->mShowBowlingLine = true;
	}
	// (seed slot pitch) "How does that sound?"
	if ((aMessageIndex == 1503 || aMessageIndex == 1553) && !theJustSkipping)
	{
		int aCost = StoreScreen::GetItemCost(StoreItem::STORE_ITEM_PACKET_UPGRADE);
		int aNumPackets = mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_PACKET_UPGRADE];
		std::string aBodyString = PvzpReplaceNumberString("[UPGRADE_DIALOG_BODY]", "{SLOTS}", aNumPackets + 7);
		std::string aAmountString = mApp->GetMoneyString(aCost);
		// Ask whether to buy a seed slot upgrade
		Dialog* aDialog = mApp->DoDialog(Dialogs::DIALOG_PURCHASE_PACKET_SLOT, true, aAmountString, aBodyString, "", Dialog::BUTTONS_YES_NO);
		aDialog->mX += 120;
		aDialog->mY += 130;
		mBoard->ShowCoinBank(100);
		int aResult = aDialog->WaitForResult();
		if (aResult == Dialog::ID_YES)
		{
			mApp->mPlayerInfo->AddCoins(-aCost);
			mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_PACKET_UPGRADE]++;
			mApp->WriteCurrentUserConfig();
			mBoard->mSeedBank->UpdateWidth();

			if (aMessageIndex == 1503)
			{
				mApp->CrazyDaveTalkIndex(1510);
			}
			else if (aMessageIndex == 1553)
			{
				mApp->CrazyDaveTalkIndex(1560);
			}
		}
		else
		{
			mApp->mPlayerInfo->mDidntPurchasePacketUpgrade++;
			if (aMessageIndex == 1503)
			{
				mApp->CrazyDaveTalkIndex(1520);
			}
			else if (aMessageIndex == 1553)
			{
				mApp->CrazyDaveTalkIndex(1570);
			}
		}
	}
	// "Of course it wasn't me, it was you!"
	if (aMessageIndex == 406)
	{
		mBoard->mEnableGraveStones = true;
		AddGraveStoneParticles();
	}
}

void CutScene::MouseDown([[maybe_unused]] int theX, [[maybe_unused]] int theY)
{
	if (mApp->mCheatKeys && mApp->mGameMode == GameMode::GAMEMODE_UPSELL)
	{
		mCrazyDaveCountDown = std::min(mCrazyDaveCountDown, 1);
	}
	else if (mApp->mCheatKeys && !IsShowingCrazyDave())
	{
		CancelIntro();
	}
}

void CutScene::KeyDown(KeyCode theKey)
{
	if (mApp->mGameMode == GameMode::GAMEMODE_UPSELL)
	{
		if (mApp->mCheatKeys && theKey == KeyCode::KEYCODE_ESCAPE)
		{
			mCrazyDaveLastTalkIndex = 3316; // "Enough to blow your mind to Mars and back!"
			mCrazyDaveCountDown = 1;
		}
		else if (theKey == KeyCode::KEYCODE_SPACE || theKey == KeyCode::KEYCODE_RETURN || theKey == KeyCode::KEYCODE_ESCAPE)
		{
			mApp->CrazyDaveStopSound();
			mApp->PlaySample(SOUND_PAUSE);
			mApp->mMusic->GameMusicPause(true);

			int aResult = mApp->LawnMessageBox(
				Dialogs::DIALOG_MESSAGE,
				"[UPSELL_PAUSE_HEADER]",
				"[UPSELL_PAUSE_BODY]",
				"[UPSELL_RESUME_BUTTON]",
				"[MAIN_MENU_BUTTON]",
				Dialog::BUTTONS_YES_NO
			);
			if (aResult == Dialog::ID_NO)
			{
				mApp->KillCreditScreen();
				mApp->DoBackToMain();
			}

			mApp->mMusic->GameMusicPause(false);
		}
	}
	else
	{
		// Board handles interactive dialogue. Preserve Escape and non-dialogue cheat skips.
		if ((theKey == KeyCode::KEYCODE_SPACE || theKey == KeyCode::KEYCODE_RETURN) && IsShowingCrazyDave())
			return;
		if (mApp->mCheatKeys && (theKey == KeyCode::KEYCODE_SPACE || theKey == KeyCode::KEYCODE_RETURN || theKey == KeyCode::KEYCODE_ESCAPE))
		{
			CancelIntro();
		}
	}
}

int CutScene::ParseDelayTimeFromMessage()
{
	std::string aCrazyDaveText = mApp->GetCrazyDaveText(mCrazyDaveLastTalkIndex);
	size_t anIndex = aCrazyDaveText.find("{DELAY_");
	if (anIndex != std::string::npos)
	{
		std::string aDelayTimeStr = aCrazyDaveText.substr(anIndex + 7, aCrazyDaveText.find("}") - anIndex - 7);
		mCrazyDaveCountDown = atoi(aDelayTimeStr.c_str());
		return mCrazyDaveCountDown;
	}
	return 100;
}

int CutScene::ParseTalkTimeFromMessage()
{
	std::string aCrazyDaveText = mApp->GetCrazyDaveText(mCrazyDaveLastTalkIndex);
	int anIndex = aCrazyDaveText.find("{TIME_");
	if (anIndex != -1)
	{
		std::string aTalkTimeStr = aCrazyDaveText.substr(anIndex + 6, aCrazyDaveText.find("}") - anIndex - 6);
		mCrazyDaveCountDown = atoi(aTalkTimeStr.c_str());
		return mCrazyDaveCountDown;
	}
	return 100;
}

void CutScene::ClearUpsellBoard()
{
	for (int i = 0; i < MAX_GRID_SIZE_Y; i++)
	{
		mBoard->mIceTimer[i] = 0;
		mBoard->mIceMinX[i] = BOARD_WIDTH;
	}

	ZombieCcImmunitySideTable::ClearBoard(mBoard);
	mBoard->mZombies.DataArrayFreeAll();
	mBoard->mPlants.DataArrayFreeAll();
	mBoard->RefreshPlanternAuras();
	mBoard->mCoins.DataArrayFreeAll();
	mBoard->FreeAllProjectiles();
	mBoard->mGridItems.DataArrayFreeAll();
	mBoard->mLawnMowers.DataArrayFreeAll();

	for (PvzpParticleSystem* aParticle : mBoard->mApp->mEffectSystem->mParticleHolder->mParticleSystems)
	{
		if (aParticle->mDead)
			continue;
		aParticle->ParticleSystemDie();
	}
	ReanimationID aDaveReanimID = mApp->mCrazyDaveReanimID;
	ReanimationID aBlinkReanimID = mApp->mCrazyDaveBlinkReanimID;
	for (Reanimation* aReanim : mBoard->mApp->mEffectSystem->mReanimationHolder->mReanimations)
	{
		if (aReanim->mDead)
			continue;
		ReanimationID aReanimID = mApp->ReanimationGetID(aReanim);
		if (aReanimID != aDaveReanimID && aReanimID != aBlinkReanimID)
		{
			aReanim->ReanimationDie();
		}
	}
	mBoard->mPoolSparklyParticleID = ParticleSystemID::PARTICLESYSTEMID_NULL;

	mUpsellChallengeScreen.reset();
}

void CutScene::AddUpsellZombie(ZombieType theZombieType, int thePixelX, int theGridY)
{
	Zombie* aZombie = mBoard->AddZombieInRow(theZombieType, theGridY, 0);
	if (!aZombie)
		return;
	aZombie->mPosX = thePixelX;
	aZombie->mPosY = aZombie->GetPosYBasedOnRow(theGridY);
	aZombie->SetRow(theGridY);
	aZombie->mX = static_cast<int>(aZombie->mPosX);
	aZombie->mY = static_cast<int>(aZombie->mPosY);
}

void CutScene::LoadIntroBoard()
{
	ClearUpsellBoard();
	mApp->mMuteSoundsForCutscene = true;

	mBoard->NewPlant(0, 1, SeedType::SEED_THREEPEATER, SeedType::SEED_NONE);
	mBoard->NewPlant(0, 2, SeedType::SEED_LILYPAD, SeedType::SEED_NONE);
	mBoard->NewPlant(0, 2, SeedType::SEED_PEASHOOTER, SeedType::SEED_NONE);
	mBoard->NewPlant(0, 3, SeedType::SEED_LILYPAD, SeedType::SEED_NONE);
	mBoard->NewPlant(0, 3, SeedType::SEED_PEASHOOTER, SeedType::SEED_NONE);
	mBoard->NewPlant(0, 4, SeedType::SEED_SUNFLOWER, SeedType::SEED_NONE);
	mBoard->NewPlant(1, 0, SeedType::SEED_THREEPEATER, SeedType::SEED_NONE);
	mBoard->NewPlant(1, 1, SeedType::SEED_SUNFLOWER, SeedType::SEED_NONE);
	mBoard->NewPlant(1, 2, SeedType::SEED_LILYPAD, SeedType::SEED_NONE);
	mBoard->NewPlant(1, 2, SeedType::SEED_SUNFLOWER, SeedType::SEED_NONE);
	mBoard->NewPlant(1, 4, SeedType::SEED_THREEPEATER, SeedType::SEED_NONE);
	mBoard->NewPlant(1, 5, SeedType::SEED_THREEPEATER, SeedType::SEED_NONE);
	mBoard->NewPlant(2, 0, SeedType::SEED_SUNFLOWER, SeedType::SEED_NONE);
	mBoard->NewPlant(2, 1, SeedType::SEED_PEASHOOTER, SeedType::SEED_NONE);
	mBoard->NewPlant(2, 3, SeedType::SEED_LILYPAD, SeedType::SEED_NONE);
	mBoard->NewPlant(2, 3, SeedType::SEED_PEASHOOTER, SeedType::SEED_NONE);
	mBoard->NewPlant(2, 4, SeedType::SEED_SUNFLOWER, SeedType::SEED_NONE);
	mBoard->NewPlant(2, 5, SeedType::SEED_SUNFLOWER, SeedType::SEED_NONE);
	mBoard->NewPlant(3, 0, SeedType::SEED_TORCHWOOD, SeedType::SEED_NONE);
	mBoard->NewPlant(3, 4, SeedType::SEED_THREEPEATER, SeedType::SEED_NONE);
	mBoard->NewPlant(4, 2, SeedType::SEED_LILYPAD, SeedType::SEED_NONE);
	mBoard->NewPlant(4, 2, SeedType::SEED_TORCHWOOD, SeedType::SEED_NONE);
	mBoard->NewPlant(5, 1, SeedType::SEED_TORCHWOOD, SeedType::SEED_NONE);
	mBoard->NewPlant(5, 4, SeedType::SEED_TORCHWOOD, SeedType::SEED_NONE);
	mBoard->NewPlant(5, 5, SeedType::SEED_TORCHWOOD, SeedType::SEED_NONE);
	mBoard->NewPlant(6, 0, SeedType::SEED_SPIKEWEED, SeedType::SEED_NONE);
	mBoard->NewPlant(6, 4, SeedType::SEED_SPIKEWEED, SeedType::SEED_NONE);
	mBoard->NewPlant(7, 1, SeedType::SEED_SPIKEWEED, SeedType::SEED_NONE);
	AddUpsellZombie(ZombieType::ZOMBIE_NORMAL, 460, 0);
	AddUpsellZombie(ZombieType::ZOMBIE_FOOTBALL, 680, 0);
	AddUpsellZombie(ZombieType::ZOMBIE_TRAFFIC_CONE, 730, 0);
	AddUpsellZombie(ZombieType::ZOMBIE_NORMAL, 810, 0);
	AddUpsellZombie(ZombieType::ZOMBIE_TRAFFIC_CONE, 670, 1);
	AddUpsellZombie(ZombieType::ZOMBIE_NORMAL, 740, 1);
	AddUpsellZombie(ZombieType::ZOMBIE_NORMAL, 880, 1);
	AddUpsellZombie(ZombieType::ZOMBIE_NORMAL, 500, 2);
	AddUpsellZombie(ZombieType::ZOMBIE_TRAFFIC_CONE, 680, 2);
	AddUpsellZombie(ZombieType::ZOMBIE_PAIL, 604, 3);
	AddUpsellZombie(ZombieType::ZOMBIE_SNORKEL, 880, 3);
	AddUpsellZombie(ZombieType::ZOMBIE_NORMAL, 600, 4);
	AddUpsellZombie(ZombieType::ZOMBIE_PAIL, 690, 4);
	AddUpsellZombie(ZombieType::ZOMBIE_NORMAL, 780, 4);
	AddUpsellZombie(ZombieType::ZOMBIE_CATAPULT, 730, 5);
	AddUpsellZombie(ZombieType::ZOMBIE_NORMAL, 590, 5);

	mPreUpdatingBoard = true;
	for (int i = 0; i < 100; i++)
	{
		mBoard->Update();
	}
	mPreUpdatingBoard = false;
}

void CutScene::LoadUpsellBoardPool()
{
	ClearUpsellBoard();
	mApp->mMuteSoundsForCutscene = true;

	mBoard->NewPlant(0, 1, SeedType::SEED_THREEPEATER, SeedType::SEED_NONE);
	mBoard->NewPlant(0, 2, SeedType::SEED_LILYPAD, SeedType::SEED_NONE);
	mBoard->NewPlant(0, 2, SeedType::SEED_PEASHOOTER, SeedType::SEED_NONE);
	mBoard->NewPlant(0, 3, SeedType::SEED_LILYPAD, SeedType::SEED_NONE);
	mBoard->NewPlant(0, 3, SeedType::SEED_PEASHOOTER, SeedType::SEED_NONE);
	mBoard->NewPlant(0, 4, SeedType::SEED_SUNFLOWER, SeedType::SEED_NONE);
	mBoard->NewPlant(1, 0, SeedType::SEED_THREEPEATER, SeedType::SEED_NONE);
	mBoard->NewPlant(1, 1, SeedType::SEED_SUNFLOWER, SeedType::SEED_NONE);
	mBoard->NewPlant(1, 2, SeedType::SEED_LILYPAD, SeedType::SEED_NONE);
	mBoard->NewPlant(1, 2, SeedType::SEED_SUNFLOWER, SeedType::SEED_NONE);
	mBoard->NewPlant(1, 4, SeedType::SEED_THREEPEATER, SeedType::SEED_NONE);
	mBoard->NewPlant(1, 5, SeedType::SEED_THREEPEATER, SeedType::SEED_NONE);
	mBoard->NewPlant(2, 0, SeedType::SEED_SUNFLOWER, SeedType::SEED_NONE);
	mBoard->NewPlant(2, 1, SeedType::SEED_PEASHOOTER, SeedType::SEED_NONE);
	mBoard->NewPlant(2, 3, SeedType::SEED_LILYPAD, SeedType::SEED_NONE);
	mBoard->NewPlant(2, 3, SeedType::SEED_PEASHOOTER, SeedType::SEED_NONE);
	mBoard->NewPlant(2, 4, SeedType::SEED_SUNFLOWER, SeedType::SEED_NONE);
	mBoard->NewPlant(2, 5, SeedType::SEED_SUNFLOWER, SeedType::SEED_NONE);
	mBoard->NewPlant(3, 4, SeedType::SEED_THREEPEATER, SeedType::SEED_NONE);
	mBoard->NewPlant(4, 0, SeedType::SEED_TORCHWOOD, SeedType::SEED_NONE);
	mBoard->NewPlant(4, 2, SeedType::SEED_LILYPAD, SeedType::SEED_NONE);
	mBoard->NewPlant(4, 2, SeedType::SEED_TORCHWOOD, SeedType::SEED_NONE);
	mBoard->NewPlant(5, 1, SeedType::SEED_TORCHWOOD, SeedType::SEED_NONE);
	mBoard->NewPlant(5, 4, SeedType::SEED_TORCHWOOD, SeedType::SEED_NONE);
	mBoard->NewPlant(5, 5, SeedType::SEED_TORCHWOOD, SeedType::SEED_NONE);
	mBoard->NewPlant(6, 0, SeedType::SEED_SPIKEWEED, SeedType::SEED_NONE);
	mBoard->NewPlant(6, 3, SeedType::SEED_TANGLEKELP, SeedType::SEED_NONE);
	mBoard->NewPlant(6, 4, SeedType::SEED_SPIKEWEED, SeedType::SEED_NONE);
	mBoard->NewPlant(6, 5, SeedType::SEED_SQUASH, SeedType::SEED_NONE);
	mBoard->NewPlant(7, 1, SeedType::SEED_SPIKEWEED, SeedType::SEED_NONE);
	AddUpsellZombie(ZombieType::ZOMBIE_NORMAL, 460, 0);
	AddUpsellZombie(ZombieType::ZOMBIE_ZAMBONI, 680, 0);
	AddUpsellZombie(ZombieType::ZOMBIE_TRAFFIC_CONE, 670, 1);
	AddUpsellZombie(ZombieType::ZOMBIE_NORMAL, 740, 1);
	AddUpsellZombie(ZombieType::ZOMBIE_NORMAL, 500, 2);
	AddUpsellZombie(ZombieType::ZOMBIE_TRAFFIC_CONE, 680, 2);
	AddUpsellZombie(ZombieType::ZOMBIE_NORMAL, 604, 3);
	AddUpsellZombie(ZombieType::ZOMBIE_NORMAL, 690, 4);
	AddUpsellZombie(ZombieType::ZOMBIE_NORMAL, 740, 4);
	AddUpsellZombie(ZombieType::ZOMBIE_PAIL, 730, 5);
	AddUpsellZombie(ZombieType::ZOMBIE_NORMAL, 590, 5);

	mPreUpdatingBoard = true;
	for (int i = 0; i < 100; i++)
	{
		mBoard->Update();
	}
	mPreUpdatingBoard = false;
	mApp->mMuteSoundsForCutscene = false;
}

void CutScene::LoadUpsellBoardFog()
{
	ClearUpsellBoard();
	mApp->mMuteSoundsForCutscene = true;

	mBoard->mBackground = BackgroundType::BACKGROUND_4_FOG;
	mBoard->LoadBackgroundImages();

	mBoard->NewPlant(0, 1, SeedType::SEED_SUNSHROOM, SeedType::SEED_NONE);
	mBoard->NewPlant(0, 4, SeedType::SEED_SUNSHROOM, SeedType::SEED_NONE);
	mBoard->NewPlant(1, 0, SeedType::SEED_SUNSHROOM, SeedType::SEED_NONE);
	mBoard->NewPlant(1, 1, SeedType::SEED_SUNSHROOM, SeedType::SEED_NONE);
	mBoard->NewPlant(1, 2, SeedType::SEED_LILYPAD, SeedType::SEED_NONE);
	mBoard->NewPlant(1, 2, SeedType::SEED_CACTUS, SeedType::SEED_NONE);
	mBoard->NewPlant(1, 4, SeedType::SEED_SUNSHROOM, SeedType::SEED_NONE);
	mBoard->NewPlant(1, 5, SeedType::SEED_SUNSHROOM, SeedType::SEED_NONE);
	mBoard->NewPlant(2, 0, SeedType::SEED_CACTUS, SeedType::SEED_NONE);
	mBoard->NewPlant(2, 4, SeedType::SEED_CACTUS, SeedType::SEED_NONE);
	mBoard->NewPlant(2, 5, SeedType::SEED_FUMESHROOM, SeedType::SEED_NONE);
	mBoard->NewPlant(3, 1, SeedType::SEED_FUMESHROOM, SeedType::SEED_NONE);
	mBoard->NewPlant(3, 2, SeedType::SEED_LILYPAD, SeedType::SEED_NONE);
	mBoard->NewPlant(3, 3, SeedType::SEED_LILYPAD, SeedType::SEED_NONE);
	mBoard->NewPlant(3, 3, SeedType::SEED_CACTUS, SeedType::SEED_NONE);
	mBoard->NewPlant(3, 5, SeedType::SEED_PUFFSHROOM, SeedType::SEED_NONE);
	mBoard->NewPlant(4, 0, SeedType::SEED_PUFFSHROOM, SeedType::SEED_NONE);
	mBoard->NewPlant(4, 1, SeedType::SEED_MAGNETSHROOM, SeedType::SEED_NONE);
	mBoard->NewPlant(4, 2, SeedType::SEED_SEASHROOM, SeedType::SEED_NONE);
	mBoard->NewPlant(4, 5, SeedType::SEED_PUFFSHROOM, SeedType::SEED_NONE);
	mBoard->NewPlant(5, 1, SeedType::SEED_PUFFSHROOM, SeedType::SEED_NONE);
	mBoard->NewPlant(5, 2, SeedType::SEED_LILYPAD, SeedType::SEED_NONE);
	mBoard->NewPlant(5, 2, SeedType::SEED_PLANTERN, SeedType::SEED_NONE);
	mBoard->NewPlant(5, 3, SeedType::SEED_SEASHROOM, SeedType::SEED_NONE);
	mBoard->NewPlant(6, 2, SeedType::SEED_SEASHROOM, SeedType::SEED_NONE);
	mBoard->NewPlant(6, 3, SeedType::SEED_SEASHROOM, SeedType::SEED_NONE);
	AddUpsellZombie(ZombieType::ZOMBIE_NORMAL, 460, 0);
	AddUpsellZombie(ZombieType::ZOMBIE_NORMAL, 680, 0);
	AddUpsellZombie(ZombieType::ZOMBIE_BALLOON, 780, 0);
	AddUpsellZombie(ZombieType::ZOMBIE_TRAFFIC_CONE, 670, 1);
	AddUpsellZombie(ZombieType::ZOMBIE_BALLOON, 640, 1);
	AddUpsellZombie(ZombieType::ZOMBIE_PAIL, 640, 2);
	AddUpsellZombie(ZombieType::ZOMBIE_TRAFFIC_CONE, 780, 3);
	AddUpsellZombie(ZombieType::ZOMBIE_BALLOON, 704, 4);
	AddUpsellZombie(ZombieType::ZOMBIE_NORMAL, 690, 4);
	AddUpsellZombie(ZombieType::ZOMBIE_PAIL, 590, 5);
	AddUpsellZombie(ZombieType::ZOMBIE_NORMAL, 740, 5);

	mPreUpdatingBoard = true;
	for (int i = 0; i < 100; i++)
	{
		mBoard->Update();
	}
	mPreUpdatingBoard = false;
	mApp->mMuteSoundsForCutscene = false;
}

void CutScene::LoadUpsellChallengeScreen()
{
	ClearUpsellBoard();
	mUpsellChallengeScreen = std::make_unique<ChallengeScreen>(mApp, ChallengePage::CHALLENGE_PAGE_CHALLENGE);
}

void CutScene::LoadUpsellBoardRoof()
{
	ClearUpsellBoard();
	mApp->mMuteSoundsForCutscene = true;

	mBoard->mBackground = BackgroundType::BACKGROUND_5_ROOF;
	mBoard->LoadBackgroundImages();
	mBoard->mPlantRow[0] = PlantRowType::PLANTROW_NORMAL;
	mBoard->mPlantRow[1] = PlantRowType::PLANTROW_NORMAL;
	mBoard->mPlantRow[2] = PlantRowType::PLANTROW_NORMAL;
	mBoard->mPlantRow[3] = PlantRowType::PLANTROW_NORMAL;
	mBoard->mPlantRow[4] = PlantRowType::PLANTROW_NORMAL;
	mBoard->mPlantRow[5] = PlantRowType::PLANTROW_DIRT;
	for (int x = 0; x < MAX_GRID_SIZE_X; x++)
	{
		for (int y = 0; y < MAX_GRID_SIZE_Y; y++)
		{
			if (mBoard->mPlantRow[y] == PlantRowType::PLANTROW_DIRT)
			{
				mBoard->mGridSquareType[x][y] = GridSquareType::GRIDSQUARE_DIRT;
			}
			else
			{
				mBoard->mGridSquareType[x][y] = GridSquareType::GRIDSQUARE_GRASS;
			}
		}
	}

	mBoard->NewPlant(0, 0, SeedType::SEED_FLOWERPOT, SeedType::SEED_NONE);
	mBoard->NewPlant(0, 0, SeedType::SEED_CABBAGEPULT, SeedType::SEED_NONE);
	mBoard->NewPlant(0, 1, SeedType::SEED_FLOWERPOT, SeedType::SEED_NONE);
	mBoard->NewPlant(0, 1, SeedType::SEED_CABBAGEPULT, SeedType::SEED_NONE);
	mBoard->NewPlant(0, 2, SeedType::SEED_FLOWERPOT, SeedType::SEED_NONE);
	mBoard->NewPlant(0, 2, SeedType::SEED_SUNFLOWER, SeedType::SEED_NONE);
	mBoard->NewPlant(0, 3, SeedType::SEED_FLOWERPOT, SeedType::SEED_NONE);
	mBoard->NewPlant(0, 3, SeedType::SEED_SUNFLOWER, SeedType::SEED_NONE);
	mBoard->NewPlant(0, 4, SeedType::SEED_FLOWERPOT, SeedType::SEED_NONE);
	mBoard->NewPlant(0, 4, SeedType::SEED_CABBAGEPULT, SeedType::SEED_NONE);
	mBoard->NewPlant(1, 0, SeedType::SEED_FLOWERPOT, SeedType::SEED_NONE);
	mBoard->NewPlant(1, 0, SeedType::SEED_CABBAGEPULT, SeedType::SEED_NONE);
	mBoard->NewPlant(1, 1, SeedType::SEED_FLOWERPOT, SeedType::SEED_NONE);
	mBoard->NewPlant(1, 1, SeedType::SEED_SUNFLOWER, SeedType::SEED_NONE);
	mBoard->NewPlant(1, 2, SeedType::SEED_FLOWERPOT, SeedType::SEED_NONE);
	mBoard->NewPlant(1, 2, SeedType::SEED_CABBAGEPULT, SeedType::SEED_NONE);
	mBoard->NewPlant(1, 3, SeedType::SEED_FLOWERPOT, SeedType::SEED_NONE);
	mBoard->NewPlant(1, 3, SeedType::SEED_CABBAGEPULT, SeedType::SEED_NONE);
	mBoard->NewPlant(1, 4, SeedType::SEED_FLOWERPOT, SeedType::SEED_NONE);
	mBoard->NewPlant(1, 4, SeedType::SEED_SUNFLOWER, SeedType::SEED_NONE);
	mBoard->NewPlant(2, 0, SeedType::SEED_FLOWERPOT, SeedType::SEED_NONE);
	mBoard->NewPlant(2, 0, SeedType::SEED_CABBAGEPULT, SeedType::SEED_NONE);
	mBoard->NewPlant(2, 1, SeedType::SEED_FLOWERPOT, SeedType::SEED_NONE);
	mBoard->NewPlant(2, 1, SeedType::SEED_CABBAGEPULT, SeedType::SEED_NONE);
	mBoard->NewPlant(2, 2, SeedType::SEED_FLOWERPOT, SeedType::SEED_NONE);
	mBoard->NewPlant(2, 2, SeedType::SEED_CABBAGEPULT, SeedType::SEED_NONE);
	mBoard->NewPlant(2, 3, SeedType::SEED_FLOWERPOT, SeedType::SEED_NONE);
	mBoard->NewPlant(2, 3, SeedType::SEED_SUNFLOWER, SeedType::SEED_NONE);
	mBoard->NewPlant(2, 4, SeedType::SEED_FLOWERPOT, SeedType::SEED_NONE);
	mBoard->NewPlant(2, 4, SeedType::SEED_CABBAGEPULT, SeedType::SEED_NONE);
	mBoard->NewPlant(3, 1, SeedType::SEED_FLOWERPOT, SeedType::SEED_NONE);
	mBoard->NewPlant(3, 1, SeedType::SEED_CABBAGEPULT, SeedType::SEED_NONE);
	mBoard->NewPlant(3, 2, SeedType::SEED_FLOWERPOT, SeedType::SEED_NONE);
	mBoard->NewPlant(3, 2, SeedType::SEED_CABBAGEPULT, SeedType::SEED_NONE);
	mBoard->NewPlant(3, 3, SeedType::SEED_FLOWERPOT, SeedType::SEED_NONE);
	mBoard->NewPlant(3, 3, SeedType::SEED_SUNFLOWER, SeedType::SEED_NONE);
	mBoard->NewPlant(3, 4, SeedType::SEED_FLOWERPOT, SeedType::SEED_NONE);
	mBoard->NewPlant(3, 4, SeedType::SEED_CABBAGEPULT, SeedType::SEED_NONE);
	mBoard->NewPlant(4, 0, SeedType::SEED_FLOWERPOT, SeedType::SEED_NONE);
	mBoard->NewPlant(4, 0, SeedType::SEED_CHOMPER, SeedType::SEED_NONE);
	mBoard->NewPlant(4, 1, SeedType::SEED_FLOWERPOT, SeedType::SEED_NONE);
	mBoard->NewPlant(4, 1, SeedType::SEED_CHOMPER, SeedType::SEED_NONE);
	mBoard->NewPlant(4, 2, SeedType::SEED_FLOWERPOT, SeedType::SEED_NONE);
	mBoard->NewPlant(4, 2, SeedType::SEED_REPEATER, SeedType::SEED_NONE);
	mBoard->NewPlant(4, 3, SeedType::SEED_FLOWERPOT, SeedType::SEED_NONE);
	mBoard->NewPlant(5, 2, SeedType::SEED_FLOWERPOT, SeedType::SEED_NONE);
	mBoard->NewPlant(5, 2, SeedType::SEED_WALLNUT, SeedType::SEED_NONE);
	mBoard->NewPlant(5, 3, SeedType::SEED_FLOWERPOT, SeedType::SEED_NONE);
	mBoard->NewPlant(5, 3, SeedType::SEED_THREEPEATER, SeedType::SEED_NONE);
	mBoard->NewPlant(5, 4, SeedType::SEED_FLOWERPOT, SeedType::SEED_NONE);
	mBoard->NewPlant(5, 4, SeedType::SEED_WALLNUT, SeedType::SEED_NONE);
	AddUpsellZombie(ZombieType::ZOMBIE_NORMAL, 460, 0);
	AddUpsellZombie(ZombieType::ZOMBIE_NORMAL, 680, 0);
	AddUpsellZombie(ZombieType::ZOMBIE_CATAPULT, 780, 1);
	AddUpsellZombie(ZombieType::ZOMBIE_TRAFFIC_CONE, 670, 1);
	AddUpsellZombie(ZombieType::ZOMBIE_NORMAL, 580, 0);
	AddUpsellZombie(ZombieType::ZOMBIE_NORMAL, 540, 1);
	AddUpsellZombie(ZombieType::ZOMBIE_PAIL, 500, 1);
	AddUpsellZombie(ZombieType::ZOMBIE_PAIL, 640, 2);
	AddUpsellZombie(ZombieType::ZOMBIE_TRAFFIC_CONE, 780, 3);
	AddUpsellZombie(ZombieType::ZOMBIE_NORMAL, 380, 3);
	AddUpsellZombie(ZombieType::ZOMBIE_CATAPULT, 704, 4);
	AddUpsellZombie(ZombieType::ZOMBIE_NORMAL, 690, 4);
	AddUpsellZombie(ZombieType::ZOMBIE_NORMAL, 590, 4);

	mPreUpdatingBoard = true;
	for (int k = 0; k < 100; k++)
	{
		mBoard->Update();
	}
	mPreUpdatingBoard = false;
	mApp->mMuteSoundsForCutscene = false;
}

void CutScene::UpdateUpsell()
{
	if (!mBoard->mMenuButton->mIsOver && !mBoard->mStoreButton->mIsOver)
	{
		mApp->SetCursor(CURSOR_POINTER);
	}
	if (mApp->mCrazyDaveState == CrazyDaveState::CRAZY_DAVE_OFF || mApp->mCrazyDaveState == CrazyDaveState::CRAZY_DAVE_ENTERING)
		return;

	if (mCrazyDaveLastTalkIndex == -1)
	{
		mApp->CrazyDaveTalkIndex(mCrazyDaveDialogStart);
		mCrazyDaveLastTalkIndex = mCrazyDaveDialogStart;
		mCrazyDaveDialogStart = -1;
		mCrazyDaveCountDown = ParseTalkTimeFromMessage();
		return;
	}

	if (mCrazyDaveCountDown > 0)
	{
		mCrazyDaveCountDown--;
	}

	// "Uh, what are you waiting for?"
	if (mCrazyDaveLastTalkIndex == 3317)
	{
		if (!mCrazyDaveCountDown)
		{
			mBoard->mStoreButton->Resize(510, 420, 210, 46);
			mBoard->mMenuButton->Resize(510, 480, 210, 46);
			mBoard->mMenuButton->mBtnNoDraw = false;
			mBoard->mStoreButton->mBtnNoDraw = false;
		}
		return;
	}
	// "You want to take action?"
	if (mCrazyDaveLastTalkIndex == 3311 && mCrazyDaveCountDown == 90)
	{
		mApp->mMusic->MakeSureMusicIsPlaying(MusicTune::MUSIC_TUNE_MINIGAME_LOONBOON);
	}

	if (mCrazyDaveCountDown != 0)
		return;

	if (mApp->mCrazyDaveMessageIndex != -1)
	{
		mCrazyDaveCountDown = ParseDelayTimeFromMessage();
		mApp->CrazyDaveStopTalking();
		return;
	}

	mApp->CrazyDaveTalkIndex(mCrazyDaveLastTalkIndex + 1);
	++mCrazyDaveLastTalkIndex;
	mCrazyDaveCountDown = ParseTalkTimeFromMessage();

	Reanimation* aCrazyDaveReanim = mApp->ReanimationTryToGet(mApp->mCrazyDaveReanimID);
	if (!aCrazyDaveReanim)
		return;
	switch (mCrazyDaveLastTalkIndex)
	{
	case 3305:  // "Like this!"
	{
		Reanimation* aReanimSquash = mApp->AddReanimation(0, 0, 0, ReanimationType::REANIM_SQUASH);
		if (!aReanimSquash)
			break;
		aReanimSquash->PlayReanim("anim_idle", ReanimLoopType::REANIM_LOOP, 0, 15.0f);
		AttachEffect* anAttachEffect = AttachReanim(aCrazyDaveReanim->GetTrackInstanceByName("Dave_handinghand")->mAttachmentID, aReanimSquash, 92.0f, 387.0f);
		if (anAttachEffect)
		{
			anAttachEffect->mOffset.m00 = 1.2f;
			anAttachEffect->mOffset.m11 = 1.2f;
		}
		aCrazyDaveReanim->Update();
		break;
	}

	case 3306:  // "And this!"
	{
		Reanimation* aReanimThreepeater = mApp->AddReanimation(0, 0, 0, ReanimationType::REANIM_THREEPEATER);
		if (!aReanimThreepeater)
			break;
		aReanimThreepeater->PlayReanim("anim_idle", ReanimLoopType::REANIM_LOOP, 0, 15.0f);
		for (int i = 1; i < 4; i++)
		{
			Reanimation* aReanimHead = mApp->AddReanimation(0, 0, 0, ReanimationType::REANIM_THREEPEATER);
			if (!aReanimHead)
				continue;
			aReanimHead->mLoopType = ReanimLoopType::REANIM_LOOP;
			aReanimHead->mAnimRate = aReanimThreepeater->mAnimRate;
			aReanimHead->SetFramesForLayer(std::format("anim_head_idle{}", i).c_str());
			aReanimHead->AttachToAnotherReanimation(aReanimThreepeater, std::format("anim_head{}", i).c_str());
		}
		AttachEffect* anAttachEffect = AttachReanim(aCrazyDaveReanim->GetTrackInstanceByName("Dave_body1")->mAttachmentID, aReanimThreepeater, 0.0f, 0.0f);
		if (anAttachEffect)
			PvzpScaleRotateTransformMatrix(anAttachEffect->mOffset, -70.0f, 260.0f, 0.5f, 1.2f, 1.2f);
		aCrazyDaveReanim->Update();
		aReanimThreepeater->Update();
		break;
	}

	case 3307:  // "Later, I'll add this too!"
	{
		Reanimation* aReanimMagnet = mApp->AddReanimation(0, 0, 0, ReanimationType::REANIM_MAGNETSHROOM);
		if (!aReanimMagnet)
			break;
		aReanimMagnet->PlayReanim("anim_idle", ReanimLoopType::REANIM_LOOP, 0, 15.0f);
		PvzpScaleRotateTransformMatrix(aReanimMagnet->mOverlayMatrix, 0, 0, 0.3f, 1, 1);
		AttachEffect* anAttachEffect = AttachReanim(aCrazyDaveReanim->GetTrackInstanceByName("Dave_pot")->mAttachmentID, aReanimMagnet, 25.0f, 49.0f);
		if (anAttachEffect)
		{
			anAttachEffect->mOffset.m00 = 1.2f;
			anAttachEffect->mOffset.m11 = 1.2f;
		}
		aCrazyDaveReanim->Update();
		break;
	}

	case 3309:  // "Because I'm cra-zy!!!!"
		aCrazyDaveReanim->FindSubReanim(ReanimationType::REANIM_THREEPEATER)->ReanimationDie();
		aCrazyDaveReanim->FindSubReanim(ReanimationType::REANIM_MAGNETSHROOM)->ReanimationDie();
		break;

	case 3312:  // "I'll give you more battles!"
		mApp->mMusic->MakeSureMusicIsPlaying(MusicTune::MUSIC_TUNE_MINIGAME_LOONBOON);
		LoadUpsellBoardPool();
		mApp->PlaySample(SOUND_FINALWAVE);
		mUpsellHideBoard = false;
		break;

	case 3313:  // "25 more levels of battles!"
		LoadUpsellBoardFog();
		mApp->PlaySample(SOUND_HUGE_WAVE);
		mUpsellHideBoard = false;
		break;

	case 3314:  // "40 mini-games & puzzles!"
		LoadUpsellChallengeScreen();
		mApp->PlaySample(SOUND_FINALWAVE);
		mUpsellHideBoard = false;
		break;

	case 3315:  // "Terra cotta!!!"
		ClearUpsellBoard();
		mApp->PlaySample(SOUND_FINALWAVE);
		mUpsellHideBoard = true;
		mApp->AddPvzpParticle(592, 240, Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_SCREEN_FADE, 0, 0), ParticleEffect::PARTICLE_PERSENT_PICK_UP_ARROW);
		break;

	case 3316:  // "Enough to blow your mind to Mars and back!"
		LoadUpsellBoardRoof();
		mApp->PlaySample(SOUND_HUGE_WAVE);
		mUpsellHideBoard = false;
		break;

	case 3317:  // "Uh, what are you waiting for?"
		ClearUpsellBoard();
		mBoard->mMenuButton->mBtnNoDraw = true;
		mUpsellHideBoard = true;
		break;
	}
}

void CutScene::DrawUpsell(Graphics* g)
{
	if (mCrazyDaveLastTalkIndex == 3315)  // "Terra cotta!"
	{
		Reanimation aReanim;
		aReanim.ReanimationInitializeType(565, 360, ReanimationType::REANIM_FLOWER_POT);
		aReanim.SetFramesForLayer("anim_zengarden");
		aReanim.OverrideScale(1.3f, 1.3f);
		aReanim.Draw(g);
		mBoard->mMenuButton->Draw(g);
		aReanim.ReanimationDie();
	}

	if (mUpsellChallengeScreen)
	{
		mUpsellChallengeScreen->Draw(g);
		mBoard->mMenuButton->Draw(g);
	}
}

void CutScene::UpdateIntro()
{
	mBoard->Move(-PvzpAnimateCurve(TimeIntro_PanRightStart, TimeIntro_PanRightEnd, mCutsceneTime, -100, 100, PvzpCurves::CURVE_LINEAR), 0);

	if (mCutsceneTime == 10)
	{
		LoadIntroBoard();
	}
	if (mCutsceneTime == TimeIntro_FadeOut)
	{
		mApp->mMusic->FadeOut(250);
	}
	if (mCutsceneTime == TimeIntro_LogoEnd)
	{
		int aRenderPosition = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_TOP, 0, 0);
		mApp->AddPvzpParticle(400, 300, aRenderPosition, ParticleEffect::PARTICLE_SCREEN_FLASH);

		mApp->mMuteSoundsForCutscene = false;
		mApp->PlaySample(SOUND_HUGE_WAVE);
		mApp->mMuteSoundsForCutscene = true;
	}
	if (mCutsceneTime == TimeIntro_FadeOut - 200)
	{
		mApp->mMuteSoundsForCutscene = false;
		mApp->PlaySample(SOUND_SIREN);
		mApp->mMuteSoundsForCutscene = true;
	}
	if (mCutsceneTime == TimeIntro_End)
	{
		mApp->PreNewGame(GameMode::GAMEMODE_ADVENTURE, false);
	}
}

void CutScene::DrawIntro(Graphics* g)
{
	if (mCutsceneTime <= TimeIntro_PanRightStart || mCutsceneTime > TimeIntro_FadeOutEnd)
	{
		g->SetColor(Color::Black);
		g->FillFullScreenRect();
	}

	// Draw the "PopCap Games presents" text
	int aTimePanRightStart = TimeIntro_PanRightStart - TimeIntro_PresentsFadeIn;
	if (mCutsceneTime > TimeIntro_PresentsFadeIn && mCutsceneTime <= aTimePanRightStart)
	{
		int anAlpha = mCutsceneTime < aTimePanRightStart - 600 ?
					  PvzpAnimateCurve(TimeIntro_PresentsFadeIn, TimeIntro_PresentsFadeIn + 300, mCutsceneTime, 0, 255, PvzpCurves::CURVE_LINEAR) :
					  PvzpAnimateCurve(aTimePanRightStart - 600, aTimePanRightStart - 300, mCutsceneTime, 255, 0, PvzpCurves::CURVE_LINEAR);

		PvzpDrawString(
			g,
			"[INTRO_PRESENTS]",
			BOARD_WIDTH / 2 - mBoard->mX,
			310 - mBoard->mY,
			FONT_BRIANNETOD32,
			Color(255, 255, 255, anAlpha),
			DrawStringJustification::DS_ALIGN_CENTER
		);
	}

	// Draw the "Plants Vs Zombies" logo
	if (mCutsceneTime > TimeIntro_LogoStart && mCutsceneTime <= TimeIntro_PanRightEnd)
	{
		float aScale = PvzpAnimateCurveFloat(TimeIntro_LogoStart, TimeIntro_LogoEnd, mCutsceneTime, 5, 1, PvzpCurves::CURVE_EASE_OUT);
		float aCenter = aScale * 0.5;
		int aOffsetX = BOARD_WIDTH / 2 - mBoard->mX, aOffsetY = BOARD_HEIGHT / 2 - mBoard->mY;
		Rect aRect(aOffsetX - BOARD_WIDTH * aCenter, aOffsetY - 75 * aScale, BOARD_WIDTH * aScale, 150 * aScale);
		g->SetColor(Color(0, 0, 0, 128));
		g->FillRect(aRect);
		Image* aImage = IMAGE_PVZ_LOGO;
		PvzpDrawImageScaledF(g, aImage, aOffsetX - aImage->GetWidth() * aCenter, aOffsetY - aImage->GetHeight() * aCenter, aScale, aScale);
	}

	if (mCutsceneTime > TimeIntro_FadeOut && mCutsceneTime <= TimeIntro_FadeOutEnd)
	{
		g->SetColor(Color(0, 0, 0, PvzpAnimateCurve(TimeIntro_FadeOut, TimeIntro_FadeOutEnd, mCutsceneTime, 0, 255, PvzpCurves::CURVE_LINEAR)));
		g->FillFullScreenRect();
	}
}

bool CutScene::ShouldRunUpsellBoard()
{
	return (mApp->mGameMode == GameMode::GAMEMODE_UPSELL || mApp->mGameMode == GameMode::GAMEMODE_INTRO) && !mUpsellHideBoard;
}

bool CutScene::IsAfterSeedChooser()
{
	return mCutsceneTime > TimeSeedChoserSlideOffStart + mCrazyDaveTime;
}

bool CutScene::ShowZombieWalking()
{
	return mCutsceneTime > LostTimePanRightStart;
}
