#include "System/SolarSageSideTable.h"
#include "Lawn/System/EgyptSandstormSystem.h"
#include "System/ActiveGameConfig.h"
#include "System/WeatherOverlaySystem.h"
#include "System/RelaySpectatorView.h"
#include "System/RelaySyncEncoderV2.h"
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

#include "Coin.h"
#include "Plant.h"
#include "System/ExtensionPlants.h"
#include "System/LightningReed.h"
#include "System/SnapdragonRules.h"
#include "System/SnapdragonSideTable.h"
#include "System/MeteorShowerSideTable.h"
#include "System/WeatherVfx.h"
#include "../SexyAppFramework/imagelib/ImageLib.h"
#include "Board.h"
#include "Zombie.h"
#include "Cutscene.h"
#include "GridItem.h"
#include "ZenGarden.h"
#include "Challenge.h"
#include "Projectile.h"
#include "SeedPacket.h"
#include "../LawnApp.h"
#include "CursorObject.h"
#include "../GameConstants.h"
#include "System/PlayerInfo.h"
#include "System/AttributeResolution.h"
#include "System/PlantStars.h"
#include "System/RelayClient.h"
#include "System/ReanimationLawn.h"
#include "../PvzpLib/PvzpFoley.h"
#include "../PvzpLib/PvzpDebug.h"
#include "../PvzpLib/Attachment.h"
#include "../PvzpLib/Reanimator.h"
#include "../PvzpLib/PvzpParticle.h"
#include "../PvzpLib/EffectSystem.h"
#include "../PvzpLib/PvzpStringFile.h"
#include "Widget/AchievementsScreen.h"
#include <algorithm>
#include <format>
#include <iterator>

constinit const std::array<PlantDefinition, NUM_SEED_TYPES> gPlantDefs = [] {
	constexpr PlantDefinition definitions[] = {
	{ .mSeedType = SeedType::SEED_PEASHOOTER,        .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_PEASHOOTER,    .mPacketIndex = 0,  .mSeedCost = 100, .mRefreshTime = 750,    .mSubClass = PlantSubClass::SUBCLASS_SHOOTER, .mLaunchRate = 150,  .mPlantName = "PEASHOOTER" },
	{ .mSeedType = SeedType::SEED_SUNFLOWER,         .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_SUNFLOWER,     .mPacketIndex = 1,  .mSeedCost = 50,  .mRefreshTime = 750,    .mSubClass = PlantSubClass::SUBCLASS_NORMAL,  .mLaunchRate = 2500, .mPlantName = "SUNFLOWER" },
	{ .mSeedType = SeedType::SEED_CHERRYBOMB,        .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_CHERRYBOMB,    .mPacketIndex = 3,  .mSeedCost = 150, .mRefreshTime = 5000,   .mSubClass = PlantSubClass::SUBCLASS_NORMAL,  .mLaunchRate = 0,    .mPlantName = "CHERRY_BOMB" },
	{ .mSeedType = SeedType::SEED_WALLNUT,           .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_WALLNUT,       .mPacketIndex = 2,  .mSeedCost = 50,  .mRefreshTime = 3000,   .mSubClass = PlantSubClass::SUBCLASS_NORMAL,  .mLaunchRate = 0,    .mPlantName = "WALL_NUT" },
	{ .mSeedType = SeedType::SEED_POTATOMINE,        .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_POTATOMINE,    .mPacketIndex = 37, .mSeedCost = 25,  .mRefreshTime = 3000,   .mSubClass = PlantSubClass::SUBCLASS_NORMAL,  .mLaunchRate = 0,    .mPlantName = "POTATO_MINE" },
	{ .mSeedType = SeedType::SEED_SNOWPEA,           .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_SNOWPEA,       .mPacketIndex = 4,  .mSeedCost = 175, .mRefreshTime = 750,    .mSubClass = PlantSubClass::SUBCLASS_SHOOTER, .mLaunchRate = 150,  .mPlantName = "SNOW_PEA" },
	{ .mSeedType = SeedType::SEED_CHOMPER,           .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_CHOMPER,       .mPacketIndex = 31, .mSeedCost = 150, .mRefreshTime = 750,    .mSubClass = PlantSubClass::SUBCLASS_NORMAL,  .mLaunchRate = 0,    .mPlantName = "CHOMPER" },
	{ .mSeedType = SeedType::SEED_REPEATER,          .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_REPEATER,      .mPacketIndex = 5,  .mSeedCost = 200, .mRefreshTime = 750,    .mSubClass = PlantSubClass::SUBCLASS_SHOOTER, .mLaunchRate = 150,  .mPlantName = "REPEATER" },
	{ .mSeedType = SeedType::SEED_PUFFSHROOM,        .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_PUFFSHROOM,    .mPacketIndex = 6,  .mSeedCost = 25,  .mRefreshTime = 750,    .mSubClass = PlantSubClass::SUBCLASS_SHOOTER, .mLaunchRate = 150,  .mPlantName = "PUFF_SHROOM" },
	{ .mSeedType = SeedType::SEED_SUNSHROOM,         .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_SUNSHROOM,     .mPacketIndex = 7,  .mSeedCost = 25,  .mRefreshTime = 750,    .mSubClass = PlantSubClass::SUBCLASS_NORMAL,  .mLaunchRate = 2800, .mPlantName = "SUN_SHROOM" },
	{ .mSeedType = SeedType::SEED_FUMESHROOM,        .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_FUMESHROOM,    .mPacketIndex = 9,  .mSeedCost = 100, .mRefreshTime = 750,    .mSubClass = PlantSubClass::SUBCLASS_SHOOTER, .mLaunchRate = 150,  .mPlantName = "FUME_SHROOM" },
	{ .mSeedType = SeedType::SEED_GRAVEBUSTER,       .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_GRAVE_BUSTER,  .mPacketIndex = 40, .mSeedCost = 75,  .mRefreshTime = 750,    .mSubClass = PlantSubClass::SUBCLASS_NORMAL,  .mLaunchRate = 0,    .mPlantName = "GRAVE_BUSTER" },
	{ .mSeedType = SeedType::SEED_HYPNOSHROOM,       .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_HYPNOSHROOM,   .mPacketIndex = 10, .mSeedCost = 75,  .mRefreshTime = 3000,   .mSubClass = PlantSubClass::SUBCLASS_NORMAL,  .mLaunchRate = 0,    .mPlantName = "HYPNO_SHROOM" },
	{ .mSeedType = SeedType::SEED_SCAREDYSHROOM,     .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_SCRAREYSHROOM, .mPacketIndex = 33, .mSeedCost = 50,  .mRefreshTime = 750,    .mSubClass = PlantSubClass::SUBCLASS_SHOOTER, .mLaunchRate = 180,  .mPlantName = "SCAREDY_SHROOM" },
	{ .mSeedType = SeedType::SEED_ICESHROOM,         .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_ICESHROOM,     .mPacketIndex = 36, .mSeedCost = 75,  .mRefreshTime = 6000,   .mSubClass = PlantSubClass::SUBCLASS_NORMAL,  .mLaunchRate = 0,    .mPlantName = "ICE_SHROOM", .mSpecialFuseTime = 100, .mSpecialDamage = 20, .mFreezeBuildupPercent = 100 },
	{ .mSeedType = SeedType::SEED_DOOMSHROOM,        .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_DOOMSHROOM,    .mPacketIndex = 20, .mSeedCost = 125, .mRefreshTime = 6500,   .mSubClass = PlantSubClass::SUBCLASS_NORMAL,  .mLaunchRate = 0,    .mPlantName = "DOOM_SHROOM", .mSpecialFuseTime = 100, .mSpecialDamage = 1800, .mCraterDuration = 18000 },
	{ .mSeedType = SeedType::SEED_LILYPAD,           .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_LILYPAD,       .mPacketIndex = 19, .mSeedCost = 25,  .mRefreshTime = 750,    .mSubClass = PlantSubClass::SUBCLASS_NORMAL,  .mLaunchRate = 0,    .mPlantName = "LILY_PAD" },
	{ .mSeedType = SeedType::SEED_SQUASH,            .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_SQUASH,        .mPacketIndex = 21, .mSeedCost = 50,  .mRefreshTime = 3000,   .mSubClass = PlantSubClass::SUBCLASS_NORMAL,  .mLaunchRate = 0,    .mPlantName = "SQUASH" },
	{ .mSeedType = SeedType::SEED_THREEPEATER,       .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_THREEPEATER,   .mPacketIndex = 12, .mSeedCost = 325, .mRefreshTime = 750,    .mSubClass = PlantSubClass::SUBCLASS_SHOOTER, .mLaunchRate = 150,  .mPlantName = "THREEPEATER" },
	{ .mSeedType = SeedType::SEED_TANGLEKELP,        .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_TANGLEKELP,    .mPacketIndex = 17, .mSeedCost = 25,  .mRefreshTime = 3000,   .mSubClass = PlantSubClass::SUBCLASS_NORMAL,  .mLaunchRate = 0,    .mPlantName = "TANGLE_KELP" },
	{ .mSeedType = SeedType::SEED_JALAPENO,          .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_JALAPENO,      .mPacketIndex = 11, .mSeedCost = 125, .mRefreshTime = 5000,   .mSubClass = PlantSubClass::SUBCLASS_NORMAL,  .mLaunchRate = 0,    .mPlantName = "JALAPENO", .mSpecialFuseTime = 100, .mSpecialDamage = 1800, .mDamageTag = DamageTag::Fire },
	{ .mSeedType = SeedType::SEED_SPIKEWEED,         .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_SPIKEWEED,     .mPacketIndex = 22, .mSeedCost = 100, .mRefreshTime = 750,    .mSubClass = PlantSubClass::SUBCLASS_NORMAL,  .mLaunchRate = 0,    .mPlantName = "SPIKEWEED", .mAttackInterval = 100, .mAttackDamage = 20 },
	{ .mSeedType = SeedType::SEED_TORCHWOOD,         .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_TORCHWOOD,     .mPacketIndex = 29, .mSeedCost = 175, .mRefreshTime = 750,    .mSubClass = PlantSubClass::SUBCLASS_NORMAL,  .mLaunchRate = 0,    .mPlantName = "TORCHWOOD" },
	{ .mSeedType = SeedType::SEED_TALLNUT,           .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_TALLNUT,       .mPacketIndex = 28, .mSeedCost = 125, .mRefreshTime = 3000,   .mSubClass = PlantSubClass::SUBCLASS_NORMAL,  .mLaunchRate = 0,    .mPlantName = "TALL_NUT", .mBaseHealth = 8000 },
	{ .mSeedType = SeedType::SEED_SEASHROOM,         .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_SEASHROOM,     .mPacketIndex = 39, .mSeedCost = 0,   .mRefreshTime = 3000,   .mSubClass = PlantSubClass::SUBCLASS_SHOOTER, .mLaunchRate = 150,  .mPlantName = "SEA_SHROOM", .mAttackRangePx = 230 },
	{ .mSeedType = SeedType::SEED_PLANTERN,          .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_PLANTERN,      .mPacketIndex = 38, .mSeedCost = 25,  .mRefreshTime = 3000,   .mSubClass = PlantSubClass::SUBCLASS_NORMAL,  .mLaunchRate = 2500, .mPlantName = "PLANTERN", .mFogHorizontalRadius = 3, .mFogVerticalRadius = 2 },
	{ .mSeedType = SeedType::SEED_CACTUS,            .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_CACTUS,        .mPacketIndex = 15, .mSeedCost = 125, .mRefreshTime = 750,    .mSubClass = PlantSubClass::SUBCLASS_SHOOTER, .mLaunchRate = 150,  .mPlantName = "CACTUS" },
	{ .mSeedType = SeedType::SEED_BLOVER,            .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_BLOVER,        .mPacketIndex = 18, .mSeedCost = 100, .mRefreshTime = 750,    .mSubClass = PlantSubClass::SUBCLASS_NORMAL,  .mLaunchRate = 0,    .mPlantName = "BLOVER" },
	{ .mSeedType = SeedType::SEED_SPLITPEA,          .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_SPLITPEA,      .mPacketIndex = 32, .mSeedCost = 125, .mRefreshTime = 750,    .mSubClass = PlantSubClass::SUBCLASS_SHOOTER, .mLaunchRate = 150,  .mPlantName = "SPLIT_PEA" },
	{ .mSeedType = SeedType::SEED_STARFRUIT,         .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_STARFRUIT,     .mPacketIndex = 30, .mSeedCost = 125, .mRefreshTime = 750,    .mSubClass = PlantSubClass::SUBCLASS_SHOOTER, .mLaunchRate = 150,  .mPlantName = "STARFRUIT" },
	{ .mSeedType = SeedType::SEED_PUMPKINSHELL,      .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_PUMPKIN,       .mPacketIndex = 25, .mSeedCost = 125, .mRefreshTime = 3000,   .mSubClass = PlantSubClass::SUBCLASS_NORMAL,  .mLaunchRate = 0,    .mPlantName = "PUMPKIN", .mBaseHealth = 4000 },
	{ .mSeedType = SeedType::SEED_MAGNETSHROOM,      .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_MAGNETSHROOM,  .mPacketIndex = 35, .mSeedCost = 100, .mRefreshTime = 750,    .mSubClass = PlantSubClass::SUBCLASS_NORMAL,  .mLaunchRate = 0,    .mPlantName = "MAGNET_SHROOM" },
	{ .mSeedType = SeedType::SEED_CABBAGEPULT,       .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_CABBAGEPULT,   .mPacketIndex = 13, .mSeedCost = 100, .mRefreshTime = 750,    .mSubClass = PlantSubClass::SUBCLASS_SHOOTER, .mLaunchRate = 300,  .mPlantName = "CABBAGE_PULT" },
	{ .mSeedType = SeedType::SEED_FLOWERPOT,         .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_FLOWER_POT,    .mPacketIndex = 33, .mSeedCost = 25,  .mRefreshTime = 750,    .mSubClass = PlantSubClass::SUBCLASS_NORMAL,  .mLaunchRate = 0,    .mPlantName = "FLOWER_POT" },
	{ .mSeedType = SeedType::SEED_KERNELPULT,        .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_KERNELPULT,    .mPacketIndex = 13, .mSeedCost = 100, .mRefreshTime = 750,    .mSubClass = PlantSubClass::SUBCLASS_SHOOTER, .mLaunchRate = 300,  .mPlantName = "KERNEL_PULT" },
	{ .mSeedType = SeedType::SEED_INSTANT_COFFEE,    .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_COFFEEBEAN,    .mPacketIndex = 33, .mSeedCost = 75,  .mRefreshTime = CoffeeBeanStars::BaseCooldown, .mSubClass = PlantSubClass::SUBCLASS_NORMAL, .mLaunchRate = 0, .mPlantName = "COFFEE_BEAN", .mSpecialFuseTime = 100 },
	{ .mSeedType = SeedType::SEED_GARLIC,            .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_GARLIC,        .mPacketIndex = 8,  .mSeedCost = 50,  .mRefreshTime = 750,    .mSubClass = PlantSubClass::SUBCLASS_NORMAL,  .mLaunchRate = 0,    .mPlantName = "GARLIC", .mBaseHealth = 400 },
	{ .mSeedType = SeedType::SEED_UMBRELLA,          .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_UMBRELLALEAF,  .mPacketIndex = 23, .mSeedCost = 100, .mRefreshTime = 750,    .mSubClass = PlantSubClass::SUBCLASS_NORMAL,  .mLaunchRate = 0,    .mPlantName = "UMBRELLA_LEAF" },
	{ .mSeedType = SeedType::SEED_MARIGOLD,          .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_MARIGOLD,      .mPacketIndex = 24, .mSeedCost = 50,  .mRefreshTime = 3000,   .mSubClass = PlantSubClass::SUBCLASS_NORMAL,  .mLaunchRate = 2400, .mPlantName = "MARIGOLD", .mGoldCoinChancePercent = 10 },
	{ .mSeedType = SeedType::SEED_MELONPULT,         .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_MELONPULT,     .mPacketIndex = 14, .mSeedCost = 300, .mRefreshTime = 750,    .mSubClass = PlantSubClass::SUBCLASS_SHOOTER, .mLaunchRate = 300,  .mPlantName = "MELON_PULT" },
	{ .mSeedType = SeedType::SEED_GATLINGPEA,        .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_GATLINGPEA,    .mPacketIndex = 5,  .mSeedCost = 450, .mRefreshTime = 5000,   .mSubClass = PlantSubClass::SUBCLASS_SHOOTER, .mLaunchRate = 150,  .mPlantName = "GATLING_PEA" },
	{ .mSeedType = SeedType::SEED_TWINSUNFLOWER,     .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_TWIN_SUNFLOWER,.mPacketIndex = 1,  .mSeedCost = 150, .mRefreshTime = 5000,   .mSubClass = PlantSubClass::SUBCLASS_NORMAL,  .mLaunchRate = 2400, .mPlantName = "TWIN_SUNFLOWER" },
	{ .mSeedType = SeedType::SEED_GLOOMSHROOM,       .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_GLOOMSHROOM,   .mPacketIndex = 27, .mSeedCost = 300, .mRefreshTime = 5000,   .mSubClass = PlantSubClass::SUBCLASS_SHOOTER, .mLaunchRate = 200,  .mPlantName = "GLOOM_SHROOM", .mAttackDamage = 20 },
	{ .mSeedType = SeedType::SEED_CATTAIL,           .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_CATTAIL,       .mPacketIndex = 27, .mSeedCost = 300, .mRefreshTime = 5000,   .mSubClass = PlantSubClass::SUBCLASS_SHOOTER, .mLaunchRate = 150,  .mPlantName = "CATTAIL" },
	{ .mSeedType = SeedType::SEED_WINTERMELON,       .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_WINTER_MELON,  .mPacketIndex = 27, .mSeedCost = 500, .mRefreshTime = 5000,   .mSubClass = PlantSubClass::SUBCLASS_SHOOTER, .mLaunchRate = 300,  .mPlantName = "WINTER_MELON" },
	{ .mSeedType = SeedType::SEED_GOLD_MAGNET,       .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_GOLD_MAGNET,   .mPacketIndex = 27, .mSeedCost = 50,  .mRefreshTime = 5000,   .mSubClass = PlantSubClass::SUBCLASS_NORMAL,  .mLaunchRate = 0,    .mPlantName = "GOLD_MAGNET" },
	{ .mSeedType = SeedType::SEED_SPIKEROCK,         .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_SPIKEROCK,     .mPacketIndex = 27, .mSeedCost = 250, .mRefreshTime = 5000,   .mSubClass = PlantSubClass::SUBCLASS_NORMAL,  .mLaunchRate = 0,    .mPlantName = "SPIKEROCK",
		.mAttackInterval = 100, .mAttackDamage = 20, .mBaseHealth = SpikeRockTuning::BaseDurability * SpikeRockTuning::HealthPerDurability },
	{ .mSeedType = SeedType::SEED_COBCANNON,         .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_COBCANNON,     .mPacketIndex = 16, .mSeedCost = 700, .mRefreshTime = 5000,   .mSubClass = PlantSubClass::SUBCLASS_NORMAL,  .mLaunchRate = 600,  .mPlantName = "COB_CANNON",
		.mSpecialDamage = 1800, .mAttackInterval = 3475 },
	{ .mSeedType = SeedType::SEED_IMITATER,          .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_IMITATER,      .mPacketIndex = 33, .mSeedCost = 0,   .mRefreshTime = 750,    .mSubClass = PlantSubClass::SUBCLASS_NORMAL,  .mLaunchRate = 0,    .mPlantName = "IMITATER", .mSpecialFuseTime = 320, .mTransformWindup = 200 },
	{ .mSeedType = SeedType::SEED_EXPLODE_O_NUT,     .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_WALLNUT,       .mPacketIndex = 2,  .mSeedCost = 0,   .mRefreshTime = 3000,   .mSubClass = PlantSubClass::SUBCLASS_NORMAL,  .mLaunchRate = 0,    .mPlantName = "EXPLODE_O_NUT" },
	{ .mSeedType = SeedType::SEED_GIANT_WALLNUT,     .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_WALLNUT,       .mPacketIndex = 2,  .mSeedCost = 0,   .mRefreshTime = 3000,   .mSubClass = PlantSubClass::SUBCLASS_NORMAL,  .mLaunchRate = 0,    .mPlantName = "GIANT_WALLNUT" },
	{ .mSeedType = SeedType::SEED_SPROUT,            .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_ZENGARDEN_SPROUT, .mPacketIndex = 33, .mSeedCost = 0,   .mRefreshTime = 3000,   .mSubClass = PlantSubClass::SUBCLASS_NORMAL,  .mLaunchRate = 0,    .mPlantName = "SPROUT" },
	{ .mSeedType = SeedType::SEED_LEFTPEATER,        .mPlantImage = nullptr, .mReanimationType = ReanimationType::REANIM_REPEATER,      .mPacketIndex = 5,  .mSeedCost = 200, .mRefreshTime = 750,    .mSubClass = PlantSubClass::SUBCLASS_SHOOTER, .mLaunchRate = 150,  .mPlantName = "REPEATER" },
	{ .mSeedType = SEED_BLOOMERANG, .mPlantImage = nullptr, .mReanimationType = REANIM_BLOOMERANG,
	  .mPacketIndex = 0, .mSeedCost = 175, .mRefreshTime = 750, .mSubClass = SUBCLASS_SHOOTER,
	  .mLaunchRate = 285, .mPlantName = "BLOOMERANG" },
	{ .mSeedType = SEED_ICEBERG_LETTUCE, .mPlantImage = nullptr, .mReanimationType = REANIM_ICEBERG_LETTUCE,
	  .mPacketIndex = 0, .mSeedCost = 0, .mRefreshTime = 2000, .mSubClass = SUBCLASS_NORMAL,
	  .mLaunchRate = 0, .mPlantName = "ICEBERG_LETTUCE" },
	{ .mSeedType = SEED_PRIMAL_SUNFLOWER, .mPlantImage = nullptr, .mReanimationType = REANIM_PRIMAL_SUNFLOWER,
	  .mPacketIndex = 0, .mSeedCost = 75, .mRefreshTime = 1000, .mSubClass = SUBCLASS_NORMAL,
	  .mLaunchRate = 3200, .mPlantName = "PRIMAL_SUNFLOWER" },
	{ .mSeedType = SEED_PRIMAL_PEASHOOTER, .mPlantImage = nullptr, .mReanimationType = REANIM_PRIMAL_PEASHOOTER,
	  .mPacketIndex = 0, .mSeedCost = 175, .mRefreshTime = 750, .mSubClass = SUBCLASS_SHOOTER,
	  .mLaunchRate = 285, .mPlantName = "PRIMAL_PEASHOOTER" },
	{ .mSeedType = SEED_BONKCHOY, .mPlantImage = nullptr, .mReanimationType = REANIM_BONKCHOY,
	  .mPacketIndex = 0, .mSeedCost = 150, .mRefreshTime = 750, .mSubClass = SUBCLASS_NORMAL,
	  .mLaunchRate = 0, .mPlantName = "BONKCHOY", .mBaseHealth = 350 },
	{ .mSeedType = SEED_LIGHTNING_REED, .mPlantImage = nullptr, .mReanimationType = REANIM_LIGHTNING_REED,
	  .mPacketIndex = 0, .mSeedCost = 125, .mRefreshTime = 750, .mSubClass = SUBCLASS_NORMAL,
	  .mLaunchRate = 0, .mPlantName = "LIGHTNING_REED", .mBaseHealth = 300 },
	{ .mSeedType = SEED_SNAPDRAGON, .mPlantImage = nullptr, .mReanimationType = REANIM_SNAPDRAGON,
	  .mPacketIndex = 0, .mSeedCost = 150, .mRefreshTime = 750, .mSubClass = SUBCLASS_NORMAL,
	  .mLaunchRate = 0, .mPlantName = "SNAPDRAGON", .mBaseHealth = 300 },
    { .mSeedType = SEED_SOLAR_SAGE, .mPlantImage = nullptr, .mReanimationType = REANIM_SOLARSAGE,
      .mPacketIndex = 0, .mSeedCost = 75, .mRefreshTime = 2500, .mSubClass = SUBCLASS_NORMAL,
      .mLaunchRate = 0, .mPlantName = "SOLAR_SAGE", .mBaseHealth = 300 }
	};
	std::array<PlantDefinition, NUM_SEED_TYPES> result{};
	for (const auto& def : definitions) result[def.mSeedType] = def;
	return result;
}();

Plant::Plant()
{
}

PlantStarTier Plant::ActiveStarEffects() const
{
	return mBoard ? mBoard->ActivePlantStarEffects(mSeedType, mStarLevelOverride) : PlantStarTier{};
}

int Plant::ChosenBonus() const
{
	return mGiftChosen >= 0 ? mGiftChosen : mBoard->ChosenPlantBonusPercent(mSeedType);
}

int Plant::ChosenBonusAdjustment() const
{
	return ChosenBonus() - mBoard->ChosenPlantBonusPercent(mSeedType);
}

int Plant::PlantInterval(int theTicks, int theExtraRatePercent, bool theIsAttack) const
{
	return mBoard ? mBoard->RelayPlantInterval(theTicks, mSeedType, theExtraRatePercent + ChosenBonusAdjustment(), theIsAttack, mStarLevelOverride) : theTicks;
}

int Plant::TotalAttackSpeedBonusPercent() const
{
	return mBoard ? mBoard->RelayPlantRateBonusPercent(mSeedType, RateAuraPercent(true) + ChosenBonusAdjustment(), true, mStarLevelOverride) : 0;
}

int Plant::PlantArmTime(int theTicks) const
{
	return mBoard ? mBoard->RelayPlantArmTime(theTicks, mSeedType, mStarLevelOverride) : theTicks;
}

int Plant::PlantHealth(int theHealth, int theExtraPercent) const
{
	return mBoard ? mBoard->RelayPlantHealth(theHealth, mSeedType, theExtraPercent + ChosenBonusAdjustment(), mStarLevelOverride) : theHealth;
}

int Plant::PlantRadius(int theBaseRadius) const
{
	return mBoard ? mBoard->RelayPlantRadius(theBaseRadius, mSeedType, mStarLevelOverride) : theBaseRadius;
}

void Plant::PlantInitialize(int theGridX, int theGridY, SeedType theSeedType, SeedType theImitaterType, bool theImitaterBoosted, int8_t theStarLevelOverride, int8_t theImitaterTargetStarLevel, int theSlotMachinePercent, int theGiftChosen)
{
	mReflectedStatus = {};
	mSlotMachinePercent = theSlotMachinePercent;
	mGiftChosen = theGiftChosen;
	mPlantCol = theGridX;
	mRow = theGridY;
	if (mBoard)
	{
		mX = mBoard->GridToPixelX(theGridX, theGridY);
		mY = mBoard->GridToPixelY(theGridX, theGridY);
	}
	mAnimCounter = 0;
	mAnimPing = true;
	mFrame = 0;
	mShootingCounter = 0;
	mShakeOffsetX = 0.0f;
	mShakeOffsetY = 0.0f;
	mFrameLength = RandRangeInt(12, 18);
	mTargetX = -1;
	mTargetY = -1;
	mStartRow = mRow;
	mNumFrames = 5;
	mState = PlantState::STATE_NOTREADY;
	mDead = false;
	mSquished = false;
	mBurnAshTimer = 0;
	mSeedType = theSeedType;
	mImitaterType = theImitaterType;
	mIsImitaterBoosted = theImitaterBoosted;
	mStarLevelOverride = theStarLevelOverride;
	mImitaterTargetStarLevel = theImitaterTargetStarLevel;
	mPlantedSunCost = 0;
	mImitaterPaidSun = 0;
	mImitaterMorphDuration = 0;
	mRepeaterKillCount = 0;
	mBurstMixedTargets = 0;
	mBurstHasTwoHits = 0;
	mSunProductionRoundCounter = 0;
	mAttackBurstCounter = 0;
	mFrostRailMissCount = 0;
	mSpikeRockDurability = -1;
	mCobChargeTicks = 0;
	mPlantHealth = theSeedType == SEED_SOLAR_SAGE ? ActiveGameConfig::Int("solar_sage.maxHealth", 300, 1, 100000) : theSeedType == SEED_SNAPDRAGON ? ActiveGameConfig::SnapdragonMaxHealth() : GetPlantDefinition(theSeedType).mBaseHealth;
	mArmorHealth = 0;
	mArmorMaxHealth = 0;
	mWallnutArmorRegenTimer = 0;
	mWallnutThornsDamage = 0;
	mWallnutThornsCooldown = 0;
	mSunCritChargePercent = mSunCritMisses = mCriticalRhythmStacks = mCriticalRhythmTicks = 0;
	mSkipStarArmor = false;
	mIsMiniCherry = false;
	mAttackCount = 0;
	mBonkAction = BonkIdle;
	mReedShotCounter = mReedElapsed = mReedDuration = 0;
	mBonkEnergy = mBonkElapsed = mBonkDuration = mBonkSpeedTicks = 0;
	mCurrentBurstId = 0;
	mBurstShotsRemaining = 0;
	mThreepeaterLaneMask = 0;
	mThreepeaterBurstRow = 0;
	mTargetZombieID = ZombieID::ZOMBIEID_NULL;
	mKelpSecondTargetID = ZombieID::ZOMBIEID_NULL;
	crushCharges = 0;
	mSpikeCrushImmunity = 0;
	mSpikeHitCountdown = 0;
	igniteCounter = 0;
	postBreakDRTimer = 0;
	mTallnutDamageRemainder = 0;
	mSeaShotCounter = 0;
	mSeaShotPending = false;
	mPlanternActiveTicks = 0;
	mSpikeRockSecondHitCountdown = 0;
	frontAssistCounter = 0;
	starShotCounter = 0;
	mStarVolleyPending = false;
	throwCounter = 0;
	mCabbageExtraDelay = 0;
	mCabbageAttackInterval = 0;
	mCabbageExtraTarget = ZombieID::ZOMBIEID_NULL;
	mSupportingFlowerPot = PlantID::PLANTID_NULL;
	mFlowerPotOccupants[0] = mFlowerPotOccupants[1] = PlantID::PLANTID_NULL;
	mFlowerPotSunRate = 0;
	mFlowerPotCarryTicks = 0;
	mFlowerPotBodyBonus = 0;
	mBaseBodyHealth = 0;
	caffeineTimer = 0;
	mCaffeineDamagePercent = 0;
	mCoffeeTarget = PlantID::PLANTID_NULL;
	mSplitAttackBaseInterval = 0;
	mSplitAttackProgress = 0.0f;
	mSplitFrontCountdown = mSplitRearCountdown = 0;
	mSplitFrontSubInterval = mSplitRearSubInterval = 0;
	mSplitFrontShots = mSplitRearShots = 0;
	mSplitLateRearChecked = false;
	mBurstSubCountdown = 0;
	mBurstSubInterval = 0;
	mBurstHitCount = 0;
	mGraveBusterDuration = 400;
	mShotCounter = 0;
	mMelonThrowCounter = 0;
	mStandUpSnipeCooldown = 0;
	mNextShotSniper = false;
	mLilyCarryTickAccum = 0;
	mLilyHealTimer = 0;
	mLilyAdjacentCount = 0;
	mLilyAuraRatePercent = (mBoard && theSeedType != SeedType::SEED_LILYPAD)
		? mBoard->GetLilypadAuraRateAt(theGridX, theGridY)
		: 0;
	mLilyCarrierAttackPercent = (mBoard && theSeedType != SEED_LILYPAD && !IsFlying(theSeedType))
		? static_cast<uint8_t>(mBoard->LilypadCarrierAttackPercentAt(theGridX, theGridY))
		: 0;
	mHasDoneSecondSmash = false;
	mSquashLaunchX = mX;
	mSquashLaunchY = mY;
	mDoSpecialCountdown = 0;
	mDisappearCountdown = 200;
	mStateCountdown = 0;
	mParticleID = ParticleSystemID::PARTICLESYSTEMID_NULL;
	mBodyReanimID = ReanimationID::REANIMATIONID_NULL;
	mHeadReanimID = ReanimationID::REANIMATIONID_NULL;
	mHeadReanimID2 = ReanimationID::REANIMATIONID_NULL;
	mHeadReanimID3 = ReanimationID::REANIMATIONID_NULL;
	mBlinkReanimID = ReanimationID::REANIMATIONID_NULL;
	mLightReanimID = ReanimationID::REANIMATIONID_NULL;
	mSleepingReanimID = ReanimationID::REANIMATIONID_NULL;
	mBlinkCountdown = 0;
	mRecentlyEatenCountdown = 0;
	mEatenFlashCountdown = 0;
	mBeghouledFlashCountdown = 0;
	mWidth = 80;
	mHeight = 80;
	memset(mMagnetItems, 0, sizeof(mMagnetItems));
	const PlantDefinition& aPlantDef = GetPlantDefinition(theSeedType);
	if (mBoard && theSeedType == SeedType::SEED_SPIKEWEED)
		crushCharges = static_cast<uint8_t>(ActiveStarEffects().spikeCrushCharges);
	mIsAsleep = false;
	mWakeUpCounter = 0;
	mOnBungeeState = PlantOnBungeeState::NOT_ON_BUNGEE;
	mPottedPlantIndex = -1;
	mLaunchRate = theSeedType == SEED_PRIMAL_PEASHOOTER ? ActiveGameConfig::Int("primal_peashooter.interval_ticks", 285, 12, 60000) :
		theSeedType == SEED_PRIMAL_SUNFLOWER ? ActiveGameConfig::Int("primal_sunflower.interval_ticks", 3200, 12, 60000) :
		theSeedType == SEED_BLOOMERANG ? ActiveGameConfig::Int("bloomerang.interval_ticks", 285, 12, 6000) : aPlantDef.mLaunchRate;
	mSubclass = aPlantDef.mSubClass;
	mRenderOrder = CalcRenderOrder();

	Reanimation* aBodyReanim = nullptr;
	if (aPlantDef.mReanimationType != ReanimationType::REANIM_NONE)
	{
		float aOffsetY = PlantDrawHeightOffset(mBoard, this, mSeedType, mPlantCol, mRow);
		aBodyReanim = mApp->AddReanimation(0.0f, aOffsetY, mRenderOrder + 1, aPlantDef.mReanimationType);
		if (!aBodyReanim)
		{
			mDead = true;
			return;
		}
		aBodyReanim->mLoopType = ReanimLoopType::REANIM_LOOP;
		aBodyReanim->mAnimRate = (mSeedType == SEED_ICEBERG_LETTUCE || mSeedType == SEED_PRIMAL_SUNFLOWER || mSeedType == SEED_PRIMAL_PEASHOOTER || mSeedType == SEED_BONKCHOY || mSeedType == SEED_LIGHTNING_REED || mSeedType == SEED_SNAPDRAGON) ? 30.0f : RandRangeFloat(10.0f, 15.0f);

		if (aBodyReanim->TrackExists("anim_idle"))
			aBodyReanim->SetFramesForLayer("anim_idle");

		if (mApp->IsWallnutBowlingLevel() && aBodyReanim->TrackExists("_ground"))
		{
			aBodyReanim->SetFramesForLayer("_ground");
			if (mSeedType == SeedType::SEED_WALLNUT || mSeedType == SeedType::SEED_EXPLODE_O_NUT)
				aBodyReanim->mAnimRate = RandRangeFloat(12.0f, 18.0f);
			else if (mSeedType == SeedType::SEED_GIANT_WALLNUT)
				aBodyReanim->mAnimRate = RandRangeFloat(6.0f, 10.0f);
		}

		aBodyReanim->mIsAttachment = true;
		mBodyReanimID = mApp->ReanimationGetID(aBodyReanim);
		mBlinkCountdown = 400 + Sexy::Rand(400);
	}

	if (IsNocturnal(mSeedType) && mBoard && !mBoard->StageIsNight() && !mApp->UsesRelayCombatRules() &&
		!mApp->IsSoloAdventurePuffShroom(mSeedType))
		SetSleeping(true);

	if (mLaunchRate > 0)
	{
		if (mSeedType == SEED_MARIGOLD || mSeedType == SEED_TWINSUNFLOWER)
			mLaunchCounter = mLaunchRate;
		else if (mSeedType == SEED_PRIMAL_SUNFLOWER)
		{
			const int first = ActiveGameConfig::Int("primal_sunflower.first_min_ticks", 600, 1, 60000);
			mLaunchCounter = RandRangeInt(first, ActiveGameConfig::Int("primal_sunflower.first_max_ticks", 1200, first, 60000));
			// This saved, unscaled battle timer gates enemy destruction refunds.
			mStateCountdown = ActiveStarEffects().lossRefundTicks;
		}
		else if (MakesSun())
			mLaunchCounter = RandRangeInt(300, mLaunchRate / 2);
		else
			mLaunchCounter = RandRangeInt(0, mLaunchRate);
	}
	else
		mLaunchCounter = 0;
	const SeedType aLayerType = theSeedType == SeedType::SEED_IMITATER ? theImitaterType : theSeedType;
	Plant* aSupportingPot = IsInPlay() && aLayerType != SEED_FLOWERPOT && aLayerType != SEED_LILYPAD &&
		!IsFlying(aLayerType) ? mBoard->GetFlowerPotAt(theGridX, theGridY) : nullptr;
	if (aSupportingPot && aSupportingPot->mPlantHealth > 0)
		mFlowerPotSunRate = aSupportingPot->ActiveStarEffects().potCarriedSunRatePercent;
	mPumpkinAuraRatePercent = IsInPlay() && aLayerType != SeedType::SEED_PUMPKINSHELL &&
		aLayerType != SeedType::SEED_LILYPAD && aLayerType != SeedType::SEED_FLOWERPOT && !IsFlying(aLayerType)
		? mBoard->PumpkinRateAt(theGridX, theGridY) : 0;
	const bool aProducesResources = MakesSun() || mSeedType == SEED_MARIGOLD;
	if (mBoard && mSeedType != SEED_PRIMAL_SUNFLOWER && (aProducesResources || aPlantDef.mSubClass == PlantSubClass::SUBCLASS_SHOOTER))
		mLaunchCounter = aProducesResources
			? PlantInterval(mLaunchCounter, SunAuraPercent(), false)
			: PlantInterval(mLaunchCounter, RateAuraPercent());

	switch (theSeedType)
	{
	case SeedType::SEED_BLOVER:
	{
		mDoSpecialCountdown = 50;

		if (IsInPlay())
		{
			aBodyReanim->SetFramesForLayer("anim_blow");
			aBodyReanim->mLoopType = ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD;
			aBodyReanim->mAnimRate = 20.0f;
		}
		else
		{
			aBodyReanim->SetFramesForLayer("anim_idle");
			aBodyReanim->mAnimRate = 10.0f;
		}

		break;
	}
	case SeedType::SEED_PEASHOOTER:
	case SeedType::SEED_SNOWPEA:
	case SeedType::SEED_REPEATER:
	case SeedType::SEED_LEFTPEATER:
	case SeedType::SEED_GATLINGPEA:
		if (aBodyReanim)
		{
			aBodyReanim->mAnimRate = RandRangeFloat(15.0f, 20.0f);
			Reanimation* aHeadReanim = mApp->AddReanimation(0.0f, 0.0f, mRenderOrder + 2, aPlantDef.mReanimationType);
			if (!aHeadReanim)
			{
				mDead = true;
				return;
			}
			aHeadReanim->mLoopType = ReanimLoopType::REANIM_LOOP;
			aHeadReanim->mAnimRate = aBodyReanim->mAnimRate;
			aHeadReanim->SetFramesForLayer("anim_head_idle");
			mHeadReanimID = mApp->ReanimationGetID(aHeadReanim);

			if (aBodyReanim->TrackExists("anim_stem"))
				aHeadReanim->AttachToAnotherReanimation(aBodyReanim, "anim_stem");
			else if (aBodyReanim->TrackExists("anim_idle"))
				aHeadReanim->AttachToAnotherReanimation(aBodyReanim, "anim_idle");
		}
		break;
	case SeedType::SEED_SPLITPEA:
	{
		PVZP_ASSERT(aBodyReanim);

		aBodyReanim->mAnimRate = RandRangeFloat(15.0f, 20.0f);
		Reanimation* aHeadReanim1 = mApp->AddReanimation(0.0f, 0.0f, mRenderOrder + 2, aPlantDef.mReanimationType);
		if (!aHeadReanim1)
		{
			mDead = true;
			return;
		}
		aHeadReanim1->mLoopType = ReanimLoopType::REANIM_LOOP;
		aHeadReanim1->mAnimRate = aBodyReanim->mAnimRate;
		aHeadReanim1->SetFramesForLayer("anim_head_idle");
		aHeadReanim1->AttachToAnotherReanimation(aBodyReanim, "anim_idle");
		mHeadReanimID = mApp->ReanimationGetID(aHeadReanim1);

		Reanimation* aHeadReanim2 = mApp->AddReanimation(0.0f, 0.0f, mRenderOrder + 2, aPlantDef.mReanimationType);
		if (!aHeadReanim2)
		{
			mDead = true;
			return;
		}
		aHeadReanim2->mLoopType = ReanimLoopType::REANIM_LOOP;
		aHeadReanim2->mAnimRate = aBodyReanim->mAnimRate;
		aHeadReanim2->SetFramesForLayer("anim_splitpea_idle");
		aHeadReanim2->AttachToAnotherReanimation(aBodyReanim, "anim_idle");
		mHeadReanimID2 = mApp->ReanimationGetID(aHeadReanim2);

		break;
	}
	case SeedType::SEED_THREEPEATER:
	{
		PVZP_ASSERT(aBodyReanim);

		aBodyReanim->mAnimRate = RandRangeFloat(15.0f, 20.0f);
		Reanimation* aHeadReanim1 = mApp->AddReanimation(0.0f, 0.0f, mRenderOrder + 2, aPlantDef.mReanimationType);
		if (!aHeadReanim1)
		{
			mDead = true;
			return;
		}
		aHeadReanim1->mLoopType = ReanimLoopType::REANIM_LOOP;
		aHeadReanim1->mAnimRate = aBodyReanim->mAnimRate;
		aHeadReanim1->SetFramesForLayer("anim_head_idle1");
		aHeadReanim1->AttachToAnotherReanimation(aBodyReanim, "anim_head1");
		mHeadReanimID = mApp->ReanimationGetID(aHeadReanim1);

		Reanimation* aHeadReanim2 = mApp->AddReanimation(0.0f, 0.0f, mRenderOrder + 2, aPlantDef.mReanimationType);
		if (!aHeadReanim2)
		{
			mDead = true;
			return;
		}
		aHeadReanim2->mLoopType = ReanimLoopType::REANIM_LOOP;
		aHeadReanim2->mAnimRate = aBodyReanim->mAnimRate;
		aHeadReanim2->SetFramesForLayer("anim_head_idle2");
		aHeadReanim2->AttachToAnotherReanimation(aBodyReanim, "anim_head2");
		mHeadReanimID2 = mApp->ReanimationGetID(aHeadReanim2);

		Reanimation* aHeadReanim3 = mApp->AddReanimation(0.0f, 0.0f, mRenderOrder + 2, aPlantDef.mReanimationType);
		if (!aHeadReanim3)
		{
			mDead = true;
			return;
		}
		aHeadReanim3->mLoopType = ReanimLoopType::REANIM_LOOP;
		aHeadReanim3->mAnimRate = aBodyReanim->mAnimRate;
		aHeadReanim3->SetFramesForLayer("anim_head_idle3");
		aHeadReanim3->AttachToAnotherReanimation(aBodyReanim, "anim_head3");
		mHeadReanimID3 = mApp->ReanimationGetID(aHeadReanim3);

		break;
	}
	case SeedType::SEED_WALLNUT:
		mPlantHealth = 4000;
		mBlinkCountdown = 1000 + Sexy::Rand(1000);
		break;
	case SeedType::SEED_EXPLODE_O_NUT:
		mPlantHealth = 4000;
		mBlinkCountdown = 1000 + Sexy::Rand(1000);
		aBodyReanim->mColorOverride = Color(255, 64, 64);
		break;
	case SeedType::SEED_GIANT_WALLNUT:
		mPlantHealth = 4000;
		mBlinkCountdown = 1000 + Sexy::Rand(1000);
		break;
	case SeedType::SEED_TALLNUT:
		mHeight = 80;
		mBlinkCountdown = 1000 + Sexy::Rand(1000);
		break;
	case SeedType::SEED_GARLIC:
		PVZP_ASSERT(aBodyReanim);
		mGarlicOutOfCombatTimer = GarlicStars::OutOfCombatDuration;
		mGarlicRegenTickTimer = GarlicStars::RegenInterval;
		aBodyReanim->SetTruncateDisappearingFrames();
		break;
	case SeedType::SEED_GOLD_MAGNET:
		PVZP_ASSERT(aBodyReanim);
		aBodyReanim->SetTruncateDisappearingFrames();
		break;
	case SeedType::SEED_IMITATER:
	{
		PVZP_ASSERT(aBodyReanim);
		aBodyReanim->mAnimRate = RandRangeFloat(25.0f, 30.0f);
		const int aDuration = mBoard ? PlantArmTime(aPlantDef.mSpecialFuseTime) : aPlantDef.mSpecialFuseTime;
		mStateCountdown = std::clamp(aDuration * aPlantDef.mTransformWindup / aPlantDef.mSpecialFuseTime, 1, aDuration - 1);
		mImitaterMorphDuration = aDuration - mStateCountdown;
		break;
	}
	case SeedType::SEED_CHERRYBOMB:
	case SeedType::SEED_JALAPENO:
	{
		PVZP_ASSERT(aBodyReanim);

		if (IsInPlay())
		{
			const int aBaseFuse = mSeedType == SeedType::SEED_JALAPENO ? aPlantDef.mSpecialFuseTime : 100;
			mDoSpecialCountdown = mBoard ? PlantArmTime(aBaseFuse) : aBaseFuse;

			aBodyReanim->SetFramesForLayer("anim_explode");
			aBodyReanim->mLoopType = ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD;
			if (mDoSpecialCountdown > 0 && mDoSpecialCountdown != aBaseFuse && aBodyReanim->mAnimRate > 0.0f)
			{
				aBodyReanim->mAnimRate *= aBaseFuse / static_cast<float>(mDoSpecialCountdown);
			}

			mApp->PlayFoley(FoleyType::FOLEY_REVERSE_EXPLOSION);
		}

		break;
	}
	case SeedType::SEED_POTATOMINE:
	{
		PVZP_ASSERT(aBodyReanim);

		aBodyReanim->mAnimRate = 12.0f;

		if (IsInPlay())
		{
			aBodyReanim->AssignRenderGroupToTrack("anim_glow", RENDER_GROUP_HIDDEN);
			mStateCountdown = PlantArmTime(1500);
		}
		else
		{
			aBodyReanim->SetFramesForLayer("anim_armed");
			mState = PlantState::STATE_POTATO_ARMED;
		}

		break;
	}
	case SeedType::SEED_GRAVEBUSTER:
	{
		PVZP_ASSERT(aBodyReanim);

		if (IsInPlay())
		{
			aBodyReanim->SetFramesForLayer("anim_land");
			aBodyReanim->mLoopType = ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD;

			mState = PlantState::STATE_GRAVEBUSTER_LANDING;
			mApp->PlayFoley(FoleyType::FOLEY_GRAVEBUSTERCHOMP);
		}

		break;
	}
	case SeedType::SEED_SUNSHROOM:
	{
		PVZP_ASSERT(aBodyReanim);

		aBodyReanim->mFrameBasePose = 6;

		if (IsInPlay())
		{
			mX += Sexy::Rand(10) - 5;
			mY += Sexy::Rand(10) - 5;
		}
		else if (mIsAsleep)
			aBodyReanim->SetFramesForLayer("anim_bigsleep");
		else
			aBodyReanim->SetFramesForLayer("anim_bigidle");

		mState = PlantState::STATE_SUNSHROOM_SMALL;
		const int aGrowReducePercent = mBoard ? ActiveStarEffects().growTimeReducePercent : 0;
		mStateCountdown = AttributeResolution::ResolveReducedDuration(12000,
			aGrowReducePercent > 0 ? (100.0 - aGrowReducePercent) / 100.0 : 1.0,
			AttributeResolution::MIN_GROW_TIME_RATIO);

		break;
	}
	case SeedType::SEED_PUFFSHROOM:
	case SeedType::SEED_SEASHROOM:
		if (IsInPlay())
		{
			mX += Sexy::Rand(10) - 5;
			mY += Sexy::Rand(6) - 3;
		}
		break;
	case SeedType::SEED_PUMPKINSHELL:
	{
		mWidth = 120;

		PVZP_ASSERT(aBodyReanim);
		aBodyReanim->AssignRenderGroupToTrack("Pumpkin_back", 1);
		break;
	}
	case SeedType::SEED_CHOMPER:
		mState = PlantState::STATE_READY;
		break;
	case SeedType::SEED_PLANTERN:
	{
		mStateCountdown = 50;

		if (!IsOnBoard() || mApp->mGameMode != GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
		{
			AddAttachedParticle(mX + 40, mY + 40, static_cast<int>(RenderLayer::RENDER_LAYER_FOG) + 1, ParticleEffect::PARTICLE_LANTERN_SHINE);
		}
		if (IsInPlay())
		{
			mApp->PlaySample(Sexy::SOUND_PLANTERN);
		}

		break;
	}
	case SeedType::SEED_TORCHWOOD:
		break;
	case SeedType::SEED_MARIGOLD:
		PVZP_ASSERT(aBodyReanim);
		aBodyReanim->mAnimRate = RandRangeFloat(15.0f, 20.0f);
		break;
	case SeedType::SEED_CACTUS:
		mState = PlantState::STATE_CACTUS_LOW;
		break;
	case SeedType::SEED_INSTANT_COFFEE:
		mDoSpecialCountdown = aPlantDef.mSpecialFuseTime;
		if (IsInPlay())
			if (Plant* aTarget = mBoard->CoffeeTargetAt(mPlantCol, mRow))
				mCoffeeTarget = static_cast<PlantID>(mBoard->mPlants.DataArrayGetID(aTarget));
		break;
	case SeedType::SEED_SCAREDYSHROOM:
		mState = PlantState::STATE_READY;
		break;
	case SeedType::SEED_COBCANNON:
		if (IsInPlay())
		{
			mState = PlantState::STATE_COBCANNON_ARMING;
			mStateCountdown = PlantInterval(CobCannonTuning::InitialArmDuration, 				mBoard->PlanternRateAt(mPlantCol, mRow) + mPumpkinAuraRatePercent + ImitaterBoostPercent());

			PVZP_ASSERT(aBodyReanim);
			aBodyReanim->SetFramesForLayer("anim_unarmed_idle");
		}
		break;
	case SeedType::SEED_KERNELPULT:
		PVZP_ASSERT(aBodyReanim);
		aBodyReanim->AssignRenderGroupToPrefix("Cornpult_butter", RENDER_GROUP_HIDDEN);
		break;
	case SeedType::SEED_MAGNETSHROOM:
		PVZP_ASSERT(aBodyReanim);
		aBodyReanim->SetTruncateDisappearingFrames();
		break;
	case SeedType::SEED_SPIKEROCK:
		PVZP_ASSERT(aBodyReanim);
		break;
	case SeedType::SEED_SPROUT:
		break;
	case SeedType::SEED_FLOWERPOT:
		if (IsInPlay())
		{
			mState = PlantState::STATE_FLOWERPOT_INVULNERABLE;
			mStateCountdown = 100;
		}
		break;
	case SeedType::SEED_LILYPAD:
		if (IsInPlay())
		{
			mState = PlantState::STATE_LILYPAD_INVULNERABLE;
			mStateCountdown = 100;
		}
		break;
	case SeedType::SEED_TANGLEKELP:
		PVZP_ASSERT(aBodyReanim);
		aBodyReanim->SetTruncateDisappearingFrames();
	default:
		break;
	}

	if (ActiveGameConfig::HasOverrides() && theSeedType != SEED_SNAPDRAGON && theSeedType != SEED_SOLAR_SAGE)
		mPlantHealth = ActiveGameConfig::Int("plant_health." + std::to_string(static_cast<int>(theSeedType)), mPlantHealth, 1, 100000);
	if ((mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BIG_TIME) &&
		(theSeedType == SeedType::SEED_WALLNUT || theSeedType == SeedType::SEED_SUNFLOWER || theSeedType == SeedType::SEED_MARIGOLD))
	{
		mPlantHealth *= 2;
	}
	if (mBoard)
	{
		mBaseBodyHealth = mPlantHealth;
		if (mSeedType != SEED_IMITATER)
			mPlantHealth = PlantHealth(mPlantHealth, ImitaterBoostPercent());
	}
	mPlantMaxHealth = mPlantHealth;
	if (mSeedType == SEED_SPIKEROCK)
		mSpikeRockDurability = (mPlantHealth + SpikeRockTuning::HealthPerDurability - 1) / SpikeRockTuning::HealthPerDurability;
	if (aSupportingPot && aSupportingPot->mPlantHealth > 0)
		SetFlowerPotSupport(aSupportingPot, false);

	if (mSeedType != SeedType::SEED_FLOWERPOT && IsOnBoard())
	{
		PVZP_ASSERT(mBoard);
		Plant* aFlowerPot = mBoard->GetFlowerPotAt(mPlantCol, mRow);
		if (aFlowerPot)
			mApp->ReanimationGet(aFlowerPot->mBodyReanimID)->mAnimRate = 0.0f;
	}
}

int Plant::CalcRenderOrder()
{
	PLANT_ORDER anOrder = PLANT_ORDER::PLANT_ORDER_NORMAL;
	RenderLayer aLayer = RenderLayer::RENDER_LAYER_PLANT;

	SeedType aSeedType = mSeedType;
	if (mSeedType == SeedType::SEED_IMITATER && mImitaterType != SeedType::SEED_NONE)
		aSeedType = mImitaterType;

	if (mApp->IsWallnutBowlingLevel())
	{
		aLayer = RenderLayer::RENDER_LAYER_PROJECTILE;
	}
	else if (aSeedType == SeedType::SEED_PUMPKINSHELL)
	{
		anOrder = PLANT_ORDER::PLANT_ORDER_PUMPKIN;
	}
	else if (IsFlying(aSeedType))
	{
		anOrder = PLANT_ORDER::PLANT_ORDER_FLYER;
	}
	else if (aSeedType == SeedType::SEED_FLOWERPOT || (aSeedType == SeedType::SEED_LILYPAD && mApp->mGameMode != GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN))
	{
		anOrder = PLANT_ORDER::PLANT_ORDER_LILYPAD;
	}

	return Board::MakeRenderOrder(aLayer, mRow, anOrder * 5 - mX + 800);
}

void Plant::SetSleeping(bool theIsAsleep)
{
	if (mIsAsleep == theIsAsleep || NotOnGround())
		return;

	mIsAsleep = theIsAsleep;
	if (theIsAsleep)
	{
		float aPosX = mX + 50.0f;
		float aPosY = mY + 40.0f;
		if (mSeedType == SeedType::SEED_FUMESHROOM)
			aPosX += 12.0f;
		else if (mSeedType == SeedType::SEED_SCAREDYSHROOM)
			aPosY -= 20.0f;
		else if (mSeedType == SeedType::SEED_GLOOMSHROOM)
			aPosY -= 12.0f;

		if (Reanimation* aSleepReanim = mApp->AddReanimation(aPosX, aPosY, mRenderOrder + 2, ReanimationType::REANIM_SLEEPING))
		{
			aSleepReanim->mLoopType = ReanimLoopType::REANIM_LOOP;
			aSleepReanim->mAnimRate = RandRangeFloat(6.0f, 8.0f);
			aSleepReanim->mAnimTime = RandRangeFloat(0.0f, 0.9f);
			mSleepingReanimID = mApp->ReanimationGetID(aSleepReanim);
		}
	}
	else
	{
		mApp->RemoveReanimation(mSleepingReanimID);
		mSleepingReanimID = ReanimationID::REANIMATIONID_NULL;
	}

	Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
	if (aBodyReanim == nullptr)
		return;

	if (theIsAsleep)
	{
		if (!IsInPlay() && mSeedType == SeedType::SEED_SUNSHROOM)
		{
			aBodyReanim->SetFramesForLayer("anim_bigsleep");
		}
		else if (aBodyReanim->TrackExists("anim_sleep"))
		{
			float aAnimTime = aBodyReanim->mAnimTime;
			aBodyReanim->StartBlend(20);
			aBodyReanim->SetFramesForLayer("anim_sleep");
			aBodyReanim->mAnimTime = aAnimTime;
		}
		else
		{
			aBodyReanim->mAnimRate = 1.0f;
		}

		EndBlink();
	}
	else
	{
		if (!IsInPlay() && mSeedType == SeedType::SEED_SUNSHROOM)
		{
			aBodyReanim->SetFramesForLayer("anim_bigidle");
		}
		else if (aBodyReanim->TrackExists("anim_idle"))
		{
			float aAnimTime = aBodyReanim->mAnimTime;
			aBodyReanim->StartBlend(20);
			aBodyReanim->SetFramesForLayer("anim_idle");
			aBodyReanim->mAnimTime = aAnimTime;
		}

		if (aBodyReanim->mAnimRate < 2.0f && IsInPlay())
			aBodyReanim->mAnimRate = RandRangeFloat(10.0f, 15.0f);
	}
}

int Plant::GetDamageRangeFlags(PlantWeapon thePlantWeapon)
{
	switch (mSeedType)
	{
	case SeedType::SEED_CACTUS:
		return thePlantWeapon == PlantWeapon::WEAPON_SECONDARY ? 1 : 2;
	case SeedType::SEED_CHERRYBOMB:
	case SeedType::SEED_JALAPENO:
	case SeedType::SEED_COBCANNON:
	case SeedType::SEED_DOOMSHROOM:
		return 127;
	case SeedType::SEED_MELONPULT:
	case SeedType::SEED_CABBAGEPULT:
	case SeedType::SEED_KERNELPULT:
	case SeedType::SEED_WINTERMELON:
		return 13;
	case SeedType::SEED_POTATOMINE:
		return 77;
	case SeedType::SEED_SQUASH:
		return 13;
	case SeedType::SEED_PUFFSHROOM:
	case SeedType::SEED_SEASHROOM:
	case SeedType::SEED_FUMESHROOM:
	case SeedType::SEED_GLOOMSHROOM:
	case SeedType::SEED_CHOMPER:
		return 9;
	case SeedType::SEED_CATTAIL:
		return 11;
	case SeedType::SEED_TANGLEKELP:
		return 5;
	case SeedType::SEED_GIANT_WALLNUT:
		return 17;
	default:
		return 1;
	}
}

bool Plant::IsOnHighGround()
{
	return mBoard && mBoard->mGridSquareType[mPlantCol][mRow] == GridSquareType::GRIDSQUARE_HIGH_GROUND;
}

void Plant::SpikeRockTakeDamage(Zombie* theAttacker)
{
	if (mDead || mPlantHealth <= 0)
		return;
	constexpr int aHealthPerHit = SpikeRockTuning::HealthPerDurability;
	if (mSpikeRockDurability < 0)
		mSpikeRockDurability = (mPlantHealth + aHealthPerHit - 1) / aHealthPerHit;
	if (mSpikeRockDurability == 0)
		return;

	Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
	SpikeweedAttack();

	--mSpikeRockDurability;
	mPlantHealth = mSpikeRockDurability == 0 ? 0 : std::max(0, mPlantHealth - aHealthPerHit);
	if (mSpikeRockDurability <= 6)
	{
		aBodyReanim->AssignRenderGroupToTrack("bigspike3", RENDER_GROUP_HIDDEN);
	}
	if (mSpikeRockDurability <= 3)
	{
		aBodyReanim->AssignRenderGroupToTrack("bigspike2", RENDER_GROUP_HIDDEN);
	}
	const int aRebound = ActiveStarEffects().spikeRockReboundDamage;
	if (aRebound > 0 && theAttacker && !theAttacker->IsDeadOrDying() && !theAttacker->mMindControlled)
	{
		constexpr unsigned int aFlags = (1U << DamageFlags::DAMAGE_BYPASSES_SHIELD) | (1U << DamageFlags::DAMAGE_BYPASSES_HELM);
		theAttacker->TakeDamage(ResolveDamage(aRebound, 1.0, theAttacker, aFlags), aFlags, mSeedType);
	}
	if (mPlantHealth <= 0)
	{
		mApp->PlayFoley(FoleyType::FOLEY_SQUISH);
		Die();
	}
}

bool Plant::IsSpiky()
{
	return mSeedType == SeedType::SEED_SPIKEWEED || mSeedType == SeedType::SEED_SPIKEROCK;
}

void Plant::SpikeRockPopVehicle(Zombie* theAttacker)
{
	if (mDead || theAttacker->IsDeadOrDying())
		return;
	constexpr unsigned int aFlags = (1U << DamageFlags::DAMAGE_SPIKE) | (1U << DamageFlags::DAMAGE_BYPASSES_SHIELD);
	SpikeweedHit(theAttacker, 0, aFlags, false);
	if (theAttacker->IsDeadOrDying() && !AbsorbSpikeVehicleHitWithPumpkin(theAttacker))
		SpikeRockTakeDamage(theAttacker);
}

void Plant::DoRowAreaDamage(int theDamage, unsigned int theDamageFlags)
{
	int aDamageRangeFlags = GetDamageRangeFlags(PlantWeapon::WEAPON_PRIMARY);
	Rect aAttackRect = GetPlantAttackRect(PlantWeapon::WEAPON_PRIMARY);
	const PlantStarTier aStar = ActiveStarEffects();

	auto aIsTarget = [&](Zombie* theZombie)
	{
		if (theZombie->mDead || theZombie->mZombiePhase == ZombiePhase::PHASE_JACK_IN_THE_BOX_POPPING)
			return false;
		int aDiffY = (theZombie->mZombieType == ZombieType::ZOMBIE_BOSS) ? 0 : (theZombie->mRow - mRow);
		if (mSeedType == SeedType::SEED_GLOOMSHROOM)
		{
			if (aDiffY < -1 || aDiffY > 1)
				return false;
		}
		else if (aDiffY)
			return false;
		return theZombie->mOnHighGround == IsOnHighGround() &&
			(theZombie->EffectedByDamage(aDamageRangeFlags) || theZombie->CanHitVaseDrop(aDamageRangeFlags)) &&
			GetRectOverlap(aAttackRect, theZombie->GetZombieRect()) > 0;
	};

	// Crowd pressure: count valid targets before resolving any damage so the
	// first hit of a multi-target spray does not miss the bonus.
	int aHitCount = 0;
	if (aStar.crowdDamagePercent > 0)
	{
		for (Zombie* aZombie : mBoard->mZombies)
		{
			if (aIsTarget(aZombie))
				aHitCount++;
		}
	}
	const int aCrowdPercent = aHitCount >= 2 ? aStar.crowdDamagePercent : 0;
	const int aSourceId = static_cast<int>(mBoard->mPlants.DataArrayGetID(this));
	const auto& aPerks = mApp->GetRelayPerks();
	const auto aFamilyElement = aPerks.FamilyElement(mSeedType);
	const bool aMushroomAttack = GetPlantFamily(mSeedType) == PlantFamily::Mushroom;
	PlantDamageCritSnapshot aCrit;
	if (aMushroomAttack && mApp->mPlayerInfo)
		aCrit = mApp->mPlayerInfo->mPlantCriticalHits.SnapshotDamageCrit(mSeedType,
			(ChosenBonus() + aPerks.CriticalRatePercent(mSeedType)) / 100.0);
	const unsigned int aHitFlags = aFamilyElement.DamageFlags(theDamageFlags | (1U << DAMAGE_PLANT_ATTACK) |
		(1U << DAMAGE_CAN_PLANT_CRIT));

	if (mSeedType == SeedType::SEED_FUMESHROOM || mSeedType == SeedType::SEED_GLOOMSHROOM)
	{
		const unsigned int aArmorHitFlags = (1U << DamageFlags::DAMAGE_BYPASSES_SHIELD) |
			(1U << DamageFlags::DAMAGE_AREA_OR_PIERCING) | (1U << DamageFlags::DAMAGE_PLANT_ATTACK);
		const int aDamage = ResolveDamage(theDamage, 1.0, nullptr, aArmorHitFlags);
		for (GridItem* aGridItem : mBoard->mGridItems)
		{
			if (!aGridItem || !aGridItem->IsDestructibleObstacleActive())
				continue;
			const int aRowDiff = std::abs(aGridItem->mGridY - mRow);
			if (mSeedType == SeedType::SEED_FUMESHROOM ? aRowDiff != 0 : aRowDiff > 1)
				continue;
			if (GetRectOverlap(aAttackRect, mBoard->GetDestructibleGridItemRect(aGridItem)) >= 0)
				mBoard->DamageDestructibleGridItem(aGridItem, aDamage, aArmorHitFlags, DamageTag::Normal, true, true);
		}
	}

	for (const ZombieID anId : mBoard->SnapshotZombieIds())
	{
		Zombie* aZombie = mBoard->ZombieTryToGet(anId);
		if (!aZombie || !aIsTarget(aZombie))
			continue;

		if (mSeedType == SeedType::SEED_SPIKEWEED)
		{
			if (aZombie->mZombieType == ZombieType::ZOMBIE_ZAMBONI || aZombie->mZombieType == ZombieType::ZOMBIE_CATAPULT)
				SpikeweedPopVehicle(aZombie);
			else
				SpikeweedHit(aZombie, theDamage, 1U << DamageFlags::DAMAGE_BYPASSES_SHIELD, true);
			mApp->PlayFoley(FoleyType::FOLEY_SPLAT);
			continue;
		}
		int anExtraPercent = aCrowdPercent;
		if (mSeedType == SEED_SPIKEROCK)
		{
			if (aZombie->IsDeadOrDying())
				continue;
			const auto aType = aZombie->mZombieType;
			if (aType == ZombieType::ZOMBIE_ZAMBONI || aType == ZombieType::ZOMBIE_CATAPULT)
			{
				SpikeRockPopVehicle(aZombie);
				if (mDead)
					return;
				continue;
			}
			if (aZombie->mHelmHealth > 0 || aType == ZombieType::ZOMBIE_GARGANTUAR ||
				aType == ZombieType::ZOMBIE_REDEYE_GARGANTUAR || aType == ZombieType::ZOMBIE_BOSS)
				anExtraPercent += aStar.spikeRockHeavyDamagePercent;
		}

		// Corrosion bonus is read inside RelayPlantDamage before damage lands;
		// refresh the timer only afterwards so the first spray cannot self-trigger.
		using ElementRules = ZombieElementComponent;
		// Each pulse visits a target once. Reserve part of the round budget for the extra star pulse.
		constexpr int aGloomPoison = ElementRules::GloomRoundCapPercent / (GloomShroomBurst.shots + 1);
		const int aPoison = mSeedType == SEED_FUMESHROOM ? ElementRules::FumeSprayPercent :
			mSeedType == SEED_GLOOMSHROOM ? aGloomPoison : 0;
		aZombie->TakeDamage(ResolveDamage(theDamage, 1.0, aZombie, aHitFlags, anExtraPercent),
			aHitFlags, mSeedType, aFamilyElement.type == ElementType::None ?
				(aPoison ? DamageTag::Poison : DamageTag::Normal) : aFamilyElement.Tag(),
			-1, 0, aFamilyElement.type == ElementType::Ice ? aFamilyElement.buildupPercent : 0, -1,
			aFamilyElement.type == ElementType::None ? aPoison : aFamilyElement.buildupPercent, false, aSourceId,
			0, false, aMushroomAttack ? &aCrit : nullptr, nullptr, ZOMBIEID_NULL, aMushroomAttack ? theDamage : 0);
		if (aStar.corrodeBonusPercent > 0)
		{
			aZombie->mCorrodedTimer = 300;
			aZombie->mCorrodeBonusPercent = static_cast<int16_t>(aStar.corrodeBonusPercent);
			aZombie->mCorrodeArmorExtraPercent = static_cast<int16_t>(aStar.corrodeArmorExtraPercent);
		}
		mApp->PlayFoley(FoleyType::FOLEY_SPLAT);
	}
}

GridItem* Plant::FindTargetGroundArmor(int theRow, PlantWeapon thePlantWeapon)
{
	if (!mBoard || mBoard->IsRelayScorePrep())
		return nullptr;
	bool aIsLobber = false;
	switch (mSeedType)
	{
	case SeedType::SEED_PEASHOOTER:
	case SeedType::SEED_REPEATER:
	case SeedType::SEED_SNOWPEA:
	case SeedType::SEED_GATLINGPEA:
	case SeedType::SEED_THREEPEATER:
	case SeedType::SEED_SPLITPEA:
	case SeedType::SEED_LEFTPEATER:
	case SeedType::SEED_PRIMAL_PEASHOOTER:
	case SeedType::SEED_PUFFSHROOM:
	case SeedType::SEED_SEASHROOM:
	case SeedType::SEED_SCAREDYSHROOM:
	case SeedType::SEED_FUMESHROOM:
	case SeedType::SEED_GLOOMSHROOM:
	case SeedType::SEED_BLOOMERANG:
	case SeedType::SEED_CATTAIL:
		break;
	case SeedType::SEED_CABBAGEPULT:
	case SeedType::SEED_KERNELPULT:
	case SeedType::SEED_MELONPULT:
	case SeedType::SEED_WINTERMELON:
		aIsLobber = true;
		break;
	case SeedType::SEED_CACTUS:
		if (thePlantWeapon != PlantWeapon::WEAPON_SECONDARY)
			return nullptr;
		if (FindTargetZombie(theRow, PlantWeapon::WEAPON_PRIMARY) != nullptr)
			return nullptr;
		break;
	default:
		return nullptr;
	}

	if (FindTargetZombie(theRow, thePlantWeapon) != nullptr)
		return nullptr;

	const Rect aAttackRect = GetPlantAttackRect(thePlantWeapon);
	const bool aSkipRoofFlat = mBoard->StageHasRoof() && mPlantCol <= 4 && !aIsLobber &&
		mSeedType != SeedType::SEED_FUMESHROOM && mSeedType != SeedType::SEED_GLOOMSHROOM &&
		mSeedType != SeedType::SEED_CATTAIL;

	GridItem* aBest = nullptr;
	if (mSeedType == SeedType::SEED_CATTAIL)
	{
		float aBestDistSq = FLT_MAX;
		const float aOriginX = mX + 40.0f;
		const float aOriginY = mY + 40.0f;
		for (GridItem* aItem : mBoard->mGridItems)
		{
			if (!aItem || !aItem->IsDestructibleObstacleActive())
				continue;
			const Rect aArmorRect = mBoard->GetDestructibleGridItemRect(aItem);
			const float aDx = (aArmorRect.mX + aArmorRect.mWidth * 0.5f) - aOriginX;
			const float aDy = (aArmorRect.mY + aArmorRect.mHeight * 0.5f) - aOriginY;
			const float aDistSq = aDx * aDx + aDy * aDy;
			if (aDistSq < aBestDistSq)
			{
				aBestDistSq = aDistSq;
				aBest = aItem;
			}
		}
		return aBest;
	}

	int aBestDist = INT_MAX;
	int aBestRowDiff = INT_MAX;
	for (GridItem* aItem : mBoard->mGridItems)
	{
		if (!aItem || !aItem->IsDestructibleObstacleActive())
			continue;
		const int aRowDiff = std::abs(aItem->mGridY - (mSeedType == SeedType::SEED_GLOOMSHROOM ? mRow : theRow));
		if (mSeedType == SeedType::SEED_GLOOMSHROOM ? aRowDiff > 1 : aRowDiff != 0)
			continue;
		if (aSkipRoofFlat && aItem->mGridX > 4)
			continue;
		const Rect aArmorRect = mBoard->GetDestructibleGridItemRect(aItem);
		if (GetRectOverlap(aAttackRect, aArmorRect) < 0)
			continue;
		const int aDist = std::abs(aItem->mGridX - mPlantCol);
		if (aDist < aBestDist ||
			(aDist == aBestDist && aRowDiff < aBestRowDiff) ||
			(aDist == aBestDist && aRowDiff == aBestRowDiff && (!aBest || aItem->mGridX < aBest->mGridX)))
		{
			aBestDist = aDist;
			aBestRowDiff = aRowDiff;
			aBest = aItem;
		}
	}
	return aBest;
}

PvzpParticleSystem* Plant::AddAttachedParticle(int thePosX, int thePosY, int theRenderPosition, ParticleEffect theEffect)
{
	PvzpParticleSystem* aParticle = mApp->ParticleTryToGet(mParticleID);
	if (aParticle)
		aParticle->ParticleSystemDie();

	PvzpParticleSystem* aNewParticle = mApp->AddPvzpParticle(thePosX, thePosY, theRenderPosition, theEffect);
	if (aNewParticle)
		mParticleID = mApp->ParticleGetID(aNewParticle);

	return aNewParticle;
}

bool Plant::FindTargetAndFire(int theRow, PlantWeapon thePlantWeapon)
{
	Zombie* aZombie = FindTargetZombie(theRow, thePlantWeapon);
	GridItem* aArmor = aZombie ? nullptr : FindTargetGroundArmor(theRow, thePlantWeapon);
	if (aZombie == nullptr && aArmor == nullptr)
		return false;

	EndBlink();
	Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
	Reanimation* aHeadReanim = mApp->ReanimationTryToGet(mHeadReanimID);
	Reanimation* aWindupReanim = nullptr;

	if (mSeedType == SeedType::SEED_SPLITPEA && thePlantWeapon == PlantWeapon::WEAPON_SECONDARY)
	{
		Reanimation* aHeadReanim2 = mApp->ReanimationGet(mHeadReanimID2);
		aHeadReanim2->StartBlend(20);
		aHeadReanim2->mLoopType = ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD;
		aHeadReanim2->mAnimRate = 35.0f;
		aHeadReanim2->SetFramesForLayer("anim_splitpea_shooting");
		if (mBoard && RelaySyncV2::IsSyncV2CaptureActive())
			RelaySyncV2::TapPlantAnimRestart(*mBoard, static_cast<uint32_t>(mBoard->mPlants.DataArrayGetID(this)));
		mShootingCounter = 26;
		aWindupReanim = aHeadReanim2;
	}
	else if (aHeadReanim && aHeadReanim->TrackExists("anim_shooting"))
	{
		aHeadReanim->StartBlend(20);
		aHeadReanim->mLoopType = ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD;
		aHeadReanim->mAnimRate = 35.0f;
		aHeadReanim->SetFramesForLayer("anim_shooting");
		if (mBoard && RelaySyncV2::IsSyncV2CaptureActive())
			RelaySyncV2::TapPlantAnimRestart(*mBoard, static_cast<uint32_t>(mBoard->mPlants.DataArrayGetID(this)));

		mShootingCounter = 35;
		if (mSeedType == SeedType::SEED_REPEATER || mSeedType == SeedType::SEED_SPLITPEA || mSeedType == SeedType::SEED_LEFTPEATER ||
			(mSeedType == SeedType::SEED_PEASHOOTER && mBoard->RelayPeaDoubleShot(mSeedType)))
		{
			aHeadReanim->mAnimRate = 45.0f;
			mShootingCounter = 26;
		}
		else if (mSeedType == SeedType::SEED_GATLINGPEA)
		{
			aHeadReanim->mAnimRate = 38.0f;
			mShootingCounter = 100;
		}
		if (mSeedType != SeedType::SEED_GATLINGPEA)
			aWindupReanim = aHeadReanim;
	}
	else if (mState == PlantState::STATE_CACTUS_HIGH)
	{
		PlayBodyReanim("anim_shootinghigh", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 35.0f);
		mShootingCounter = 23;
		aWindupReanim = aBodyReanim;
	}
	else if (mSeedType == SeedType::SEED_GLOOMSHROOM)
	{
		PlayBodyReanim("anim_shooting", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 14.0f);
		mShootingCounter = 200;
	}
	else if (mSeedType == SeedType::SEED_CATTAIL)
	{
		PlayBodyReanim("anim_shooting", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 30.0f);
		mShootingCounter = 50;
	}
	else if (aBodyReanim && aBodyReanim->TrackExists("anim_shooting"))
	{
		if (mSeedType != SEED_PRIMAL_PEASHOOTER)
			PlayBodyReanim("anim_shooting", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 35.0f);

		switch (mSeedType)
		{
		case SEED_PRIMAL_PEASHOOTER:
			// Fit the entire 31-frame action into short, buffed attack intervals.
			mShootingCounter = std::clamp(mLaunchCounter * 16 / 31, 2, 54) + 1;
			PlayBodyReanim("anim_shooting", REANIM_PLAY_ONCE_FULL_LAST_FRAME_AND_HOLD, 0,
				1600.0f / (mShootingCounter - 1));
			break;
		case SEED_BLOOMERANG:
			// Frame 18 of the attack is the first release smear.
			mShootingCounter = std::clamp(mLaunchCounter, 2, 53);
			aBodyReanim->mAnimRate = 1800.0f / std::max(1, mShootingCounter - 1);
			break;
		case SeedType::SEED_FUMESHROOM:     mShootingCounter = 50;  break;
		case SeedType::SEED_PUFFSHROOM:     mShootingCounter = 29;  break;
		case SeedType::SEED_SCAREDYSHROOM:  mShootingCounter = 25;  break;
		case SeedType::SEED_CABBAGEPULT:    mShootingCounter = 32;  break;
		case SeedType::SEED_MELONPULT:
		case SeedType::SEED_WINTERMELON:    mShootingCounter = 36;  break;
		case SeedType::SEED_KERNELPULT:
		{
			const int aPercent = KernelPultStars::ButterChancePercent +
				ActiveStarEffects().kernelButterChancePercent;
			const double aChance = AttributeResolution::ResolveChance(aPercent / 100.0);
			if (Sexy::Rand(10000) < static_cast<int>(std::lround(aChance * 10000.0)))
			{
				aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
				aBodyReanim->AssignRenderGroupToPrefix("Cornpult_butter", RENDER_GROUP_NORMAL);
				aBodyReanim->AssignRenderGroupToPrefix("Cornpult_kernal", RENDER_GROUP_HIDDEN);
				mState = PlantState::STATE_KERNELPULT_BUTTER;
			}

			mShootingCounter = 30;
			break;
		}
		case SeedType::SEED_CACTUS:         mShootingCounter = 35;  break;
		default:                            mShootingCounter = 29;  break;
		}

		if (mSeedType != SEED_PRIMAL_PEASHOOTER && mSeedType != SEED_BLOOMERANG)
			aWindupReanim = aBodyReanim;
	}
	else if (mSeedType != SEED_GATLINGPEA && mSeedType != SEED_GLOOMSHROOM && mSeedType != SEED_CATTAIL)
		Fire(aZombie, theRow, thePlantWeapon);

	if (aWindupReanim && mShootingCounter > 1 && mApp && mApp->UsesRelayCombatRules())
	{
		const int aOrigWindup = mShootingCounter;
		int aBurstCap = 0;
		const bool aStaggeredVolley = mSeedType == SeedType::SEED_REPEATER &&
			mApp->GetRelayPerks().HasEffect(RelayPerkEffect::RepeaterStaggeredVolley, mSeedType);
		if (mSeedType == SeedType::SEED_REPEATER && !aStaggeredVolley &&
			mBurstShotsRemaining > 0 && mBurstSubInterval > 0)
		{
			if (mBurstSubCountdown > 0)
				aBurstCap = mBurstSubCountdown + 1;
			else
			{
				// Mid-burst follow-up runs before mLaunchCounter-- in UpdateShooter().
				aBurstCap = mLaunchCounter;
				if (mBurstShotsRemaining > 1)
					aBurstCap = std::min(aBurstCap, mBurstSubInterval + 1);
			}
		}
		else
		{
			const bool aLegacyMarker25 = mSeedType == SeedType::SEED_SPLITPEA ||
				mSeedType == SeedType::SEED_LEFTPEATER ||
				(mSeedType == SeedType::SEED_PEASHOOTER && mBoard && mBoard->RelayPeaDoubleShot(mSeedType)) ||
				(mSeedType == SeedType::SEED_REPEATER && mCurrentBurstId == 0 &&
				 ActiveStarEffects().burstFocusDamagePercent <= 0 && !aStaggeredVolley);
			if (aLegacyMarker25 && mLaunchCounter > 25)
				aBurstCap = mLaunchCounter - 25 + 1;
		}
		const int aClampedWindup = AttributeResolution::ClampShootWindup(aOrigWindup, mLaunchCounter, aBurstCap);
		if (aClampedWindup < aOrigWindup)
		{
			mShootingCounter = aClampedWindup;
			aWindupReanim->mAnimRate = AttributeResolution::ScaleShootWindupAnimRate(
				aWindupReanim->mAnimRate, aOrigWindup, aClampedWindup);
		}
		if (mSeedType == SeedType::SEED_FUMESHROOM && aOrigWindup > 15 && mShootingCounter <= 15)
		{
			const int aRenderPosition = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_PARTICLE, mRow, 0);
			AddAttachedParticle(mX + 85, mY + 31, aRenderPosition, ParticleEffect::PARTICLE_FUMECLOUD);
		}
	}

	return true;
}

void Plant::LaunchThreepeater()
{
	int rowAbove = mRow - 1;
	int rowBelow = mRow + 1;

	const bool aFocus = ActiveStarEffects().threepeaterFocus;
	Zombie* aCenter = FindTargetZombie(mRow, PlantWeapon::WEAPON_PRIMARY, aFocus);
	Zombie* anAbove = (aFocus || !aCenter) && mBoard->RowCanHaveZombies(rowAbove)
		? FindTargetZombie(rowAbove, PlantWeapon::WEAPON_PRIMARY, aFocus) : nullptr;
	Zombie* aBelow = (aFocus || (!aCenter && !anAbove)) && mBoard->RowCanHaveZombies(rowBelow)
		? FindTargetZombie(rowBelow, PlantWeapon::WEAPON_PRIMARY, aFocus) : nullptr;
	GridItem* aArmorCenter = aCenter ? nullptr : FindTargetGroundArmor(mRow, PlantWeapon::WEAPON_PRIMARY);
	GridItem* aArmorAbove = (!anAbove && mBoard->RowCanHaveZombies(rowAbove) && (aFocus || (!aCenter && !aArmorCenter)))
		? FindTargetGroundArmor(rowAbove, PlantWeapon::WEAPON_PRIMARY) : nullptr;
	GridItem* aArmorBelow = (!aBelow && mBoard->RowCanHaveZombies(rowBelow) && (aFocus || (!aCenter && !aArmorCenter && !anAbove && !aArmorAbove)))
		? FindTargetGroundArmor(rowBelow, PlantWeapon::WEAPON_PRIMARY) : nullptr;
	const bool aHasCenter = aCenter != nullptr || aArmorCenter != nullptr;
	const bool aHasAbove = anAbove != nullptr || aArmorAbove != nullptr;
	const bool aHasBelow = aBelow != nullptr || aArmorBelow != nullptr;
	if (aHasCenter || aHasAbove || aHasBelow)
	{
		Reanimation* aHeadReanim1 = mApp->ReanimationGet(mHeadReanimID);
		Reanimation* aHeadReanim2 = mApp->ReanimationGet(mHeadReanimID2);
		Reanimation* aHeadReanim3 = mApp->ReanimationGet(mHeadReanimID3);

		if (aFocus ? aHasBelow : mBoard->RowCanHaveZombies(rowBelow))
		{
			aHeadReanim1->StartBlend(10);
			aHeadReanim1->mLoopType = ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD;
			aHeadReanim1->mAnimRate = 20.0f;
			aHeadReanim1->SetFramesForLayer("anim_shooting1");
		}

		if (!aFocus || aHasCenter)
		{
			aHeadReanim2->StartBlend(10);
			aHeadReanim2->mLoopType = ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD;
			aHeadReanim2->mAnimRate = 20.0f;
			aHeadReanim2->SetFramesForLayer("anim_shooting2");
		}

		if (aFocus ? aHasAbove : mBoard->RowCanHaveZombies(rowAbove))
		{
			aHeadReanim3->StartBlend(10);
			aHeadReanim3->mLoopType = ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD;
			aHeadReanim3->mAnimRate = 20.0f;
			aHeadReanim3->SetFramesForLayer("anim_shooting3");
		}
		if (mBoard && RelaySyncV2::IsSyncV2CaptureActive())
			RelaySyncV2::TapPlantAnimRestart(*mBoard, static_cast<uint32_t>(mBoard->mPlants.DataArrayGetID(this)));

		constexpr int aWindup = 34;
		if (!aFocus)
		{
			mShootingCounter = std::min(aWindup, mLaunchCounter) + 1;
			return;
		}

		mThreepeaterLaneMask = (aHasAbove ? 1 : 0) | (aHasCenter ? 2 : 0) | (aHasBelow ? 4 : 0);
		const int aLaneCount = (aHasAbove ? 1 : 0) + (aHasCenter ? 1 : 0) + (aHasBelow ? 1 : 0);
		mBurstShotsRemaining = 3 - aLaneCount;
		const int anAboveX = anAbove ? anAbove->GetZombieRect().mX
			: (aArmorAbove ? mBoard->GridToPixelX(aArmorAbove->mGridX, rowAbove) : INT_MAX);
		const int aBelowX = aBelow ? aBelow->GetZombieRect().mX
			: (aArmorBelow ? mBoard->GridToPixelX(aArmorBelow->mGridX, rowBelow) : INT_MAX);
		if (aHasCenter)
			mThreepeaterBurstRow = mRow;
		else if (aHasAbove && (!aHasBelow || anAboveX <= aBelowX))
			mThreepeaterBurstRow = rowAbove;
		else
			mThreepeaterBurstRow = rowBelow;

		const int aLaneBurst = 1 + mBurstShotsRemaining;
		mBurstSubInterval = std::clamp(mLaunchCounter / (aLaneBurst + 1),
			AttributeResolution::MIN_SUB_INTERVAL, ThreepeaterStars::MaxSubInterval);
		const int aBurstTail = mBurstSubInterval * mBurstShotsRemaining;
		// A new round cannot share a tick with the previous round's last pea.
		mLaunchCounter = std::max(mLaunchCounter, aBurstTail + 1);
		const int aFirstDelay = std::min(aWindup, mLaunchCounter - aBurstTail - 1);
		mShootingCounter = aFirstDelay + 1;
		if (aFirstDelay == 0)
			FireThreepeaterLanes();
	}
}

void Plant::FireThreepeaterLanes()
{
	for (int i = 2; i >= 0; --i)
	{
		if (mThreepeaterLaneMask & (1 << i))
			Fire(nullptr, mRow + i - 1, PlantWeapon::WEAPON_PRIMARY);
	}
	mThreepeaterLaneMask = 0;
	mShootingCounter = 0;
	mBurstSubCountdown = mBurstSubInterval;
}

void Plant::UpdateThreepeaterHeads()
{
	Reanimation* aBody = mApp->ReanimationGet(mBodyReanimID);
	const ReanimationID aHeads[] = {mHeadReanimID, mHeadReanimID2, mHeadReanimID3};
	const char* const aIdleLayers[] = {"anim_head_idle1", "anim_head_idle2", "anim_head_idle3"};
	for (int i = 0; i < 3; ++i)
	{
		Reanimation* aHead = mApp->ReanimationGet(aHeads[i]);
		if (aHead->mLoopType != ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD || aHead->mLoopCount == 0)
			continue;
		aHead->StartBlend(20);
		aHead->mLoopType = ReanimLoopType::REANIM_LOOP;
		aHead->SetFramesForLayer(aIdleLayers[i]);
		aHead->mAnimRate = aBody->mAnimRate;
		aHead->mAnimTime = aBody->mAnimTime;
	}
}

bool Plant::FindStarFruitTarget(bool* outHasZombieTarget)
{
	if (outHasZombieTarget)
		*outHasZombieTarget = false;
	if (mRecentlyEatenCountdown > 0)
	{
		if (outHasZombieTarget)
			*outHasZombieTarget = true;
		return true;
	}

	int aDamageRangeFlags = GetDamageRangeFlags(PlantWeapon::WEAPON_PRIMARY);
	int aCenterStarX = mX + 40;
	int aCenterStarY = mY + 40;

	for (Zombie* aZombie : mBoard->mZombies)
	{
		if (aZombie->mDead || aZombie->mZombiePhase == ZombiePhase::PHASE_JACK_IN_THE_BOX_POPPING)
			continue;
		Rect aZombieRect = aZombie->GetZombieRect();
		if (aZombie->EffectedByDamage(aDamageRangeFlags) || aZombie->CanHitVaseDrop(aDamageRangeFlags))
		{
			auto foundZombie = [&]() {
				if (outHasZombieTarget)
					*outHasZombieTarget = true;
				return true;
			};
			if (aZombie->mZombieType == ZombieType::ZOMBIE_BOSS && mPlantCol >= 5)
				return foundZombie();

			if (aZombie->mRow == mRow)
			{
				if (aZombieRect.mX + aZombieRect.mWidth < aCenterStarX)
					return foundZombie();
			}
			else
			{
				if (aZombie->mZombieType == ZombieType::ZOMBIE_DIGGER)
					aZombieRect.mWidth += 10;

				float aProjectileTime = Distance2D(aCenterStarX, aCenterStarY, aZombieRect.mX + aZombieRect.mWidth / 2, aZombieRect.mY + aZombieRect.mHeight / 2) / 3.33f;
				int aZombieHitX = aZombie->ZombieTargetLeadX(aProjectileTime) - aZombieRect.mWidth / 2;
				if ((aZombieHitX + aZombieRect.mWidth > aCenterStarX) && (aZombieHitX < aCenterStarX))
					return foundZombie();

				int aCenterZombieX = aZombieHitX + aZombieRect.mWidth / 2;
				int aCenterZombieY = aZombieRect.mY + aZombieRect.mHeight / 2;
				float angle = RAD_TO_DEG(atan2(aCenterZombieY - aCenterStarY, aCenterZombieX - aCenterStarX));
				if (abs(aZombie->mRow - mRow) < 2)
				{
					if ((angle > 20.0f && angle < 40.0f) || (angle < -25.0f && angle > -45.0f))
						return foundZombie();
				}
				else
				{
					if ((angle > 25.0f && angle < 35.0f) || (angle < -28.0f && angle > -38.0f))
						return foundZombie();
				}
			}
		}
	}

	// No zombie on any of Starfruit's 5 fire rays -> check reachable ground armor on the same 5 rays.
	const float aOriginX = static_cast<float>(mX + 25);
	const float aOriginY = static_cast<float>(mY + 25);
	const float aCos30 = cos(DEG_TO_RAD(30.0f));
	const float aSin30 = sin(DEG_TO_RAD(30.0f));
	const float aDirs[5][2] = {
		{-1.0f, 0.0f}, {0.0f, 1.0f}, {0.0f, -1.0f},
		{aCos30, aSin30}, {aCos30, -aSin30}
	};
	if (mBoard->IsRelayScorePrep())
		return false;
	for (GridItem* aItem : mBoard->mGridItems)
	{
		if (!aItem || !aItem->IsDestructibleObstacleActive())
			continue;
		if (mBoard->StageHasRoof() && mPlantCol <= 4 && aItem->mGridX > 4)
			continue;
		const Rect aArmorRect = mBoard->GetDestructibleGridItemRect(aItem);
		const float aMinX = static_cast<float>(aArmorRect.mX - 40);
		const float aMaxX = static_cast<float>(aArmorRect.mX + aArmorRect.mWidth);
		const float aMinY = static_cast<float>(aArmorRect.mY - 40);
		const float aMaxY = static_cast<float>(aArmorRect.mY + aArmorRect.mHeight);
		for (int i = 0; i < 5; ++i)
		{
			const float dx = aDirs[i][0];
			const float dy = aDirs[i][1];
			float tMin = 0.0f;
			float tMax = 2000.0f;
			if (dx == 0.0f)
			{
				if (aOriginX < aMinX || aOriginX > aMaxX)
					continue;
			}
			else
			{
				float tx1 = (aMinX - aOriginX) / dx;
				float tx2 = (aMaxX - aOriginX) / dx;
				if (tx1 > tx2) std::swap(tx1, tx2);
				tMin = std::max(tMin, tx1);
				tMax = std::min(tMax, tx2);
			}
			if (dy == 0.0f)
			{
				if (aOriginY < aMinY || aOriginY > aMaxY)
					continue;
			}
			else
			{
				float ty1 = (aMinY - aOriginY) / dy;
				float ty2 = (aMaxY - aOriginY) / dy;
				if (ty1 > ty2) std::swap(ty1, ty2);
				tMin = std::max(tMin, ty1);
				tMax = std::min(tMax, ty2);
			}
			if (tMax >= tMin && tMax > 0.0f)
			{
				const float hitY = aOriginY + dy * tMin;
				if (hitY >= 40.0f && hitY <= 600.0f)
					return true;
			}
		}
	}

	return false;
}

void Plant::LaunchStarFruit()
{
	bool aHasZombie = false;
	if (FindStarFruitTarget(&aHasZombie))
	{
		PlayBodyReanim("anim_shoot", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 28.0f);
		mShootingCounter = std::min(40, mLaunchCounter + 1);
		mStarVolleyPending = ActiveStarEffects().starGoldVolley && aHasZombie;
	}
}

namespace
{
ProjectileType RollRandomMutatorProjectile()
{
	constexpr std::pair<ProjectileType, int> kPool[] = {
		{ProjectileType::PROJECTILE_PEA, 180},
		{ProjectileType::PROJECTILE_PUFF, 150},
		{ProjectileType::PROJECTILE_CABBAGE, 140},
		{ProjectileType::PROJECTILE_KERNEL, 130},
		{ProjectileType::PROJECTILE_SNOWPEA, 75},
		{ProjectileType::PROJECTILE_FIREBALL, 65},
		{ProjectileType::PROJECTILE_STAR, 70},
		{ProjectileType::PROJECTILE_SPIKE, 70},
		{ProjectileType::PROJECTILE_BUTTER, 45},
		{ProjectileType::PROJECTILE_MELON, 40},
		{ProjectileType::PROJECTILE_WINTERMELON, 25},
		{ProjectileType::PROJECTILE_COBBIG, 10},
	};
	int aRoll = Sexy::Rand(1000);
	for (const auto& [aType, aWeight] : kPool)
	{
		if (aRoll < aWeight)
			return aType;
		aRoll -= aWeight;
	}
	return ProjectileType::PROJECTILE_PEA;
}
}

void Plant::StarFruitFire(bool theGoldShot)
{
	mApp->PlayFoley(FoleyType::FOLEY_THROW);

	const auto aStar = ActiveStarEffects();
	const bool aRandomProjectiles = mBoard->HasRandomProjectilesMutator();
	const float aSpeed = FORWARD_PROJECTILE_SPEED * (1.0f + aStar.starFlightSpeedPercent / 100.0f);
	const float aShootAngleX = cos(DEG_TO_RAD(30.0f)) * aSpeed;
	const float aShootAngleY = sin(DEG_TO_RAD(30.0f)) * aSpeed;
	const float aDirections[][2] = {
		{-aSpeed, 0.0f}, {0.0f, aSpeed}, {0.0f, -aSpeed},
		{aShootAngleX, aShootAngleY}, {aShootAngleX, -aShootAngleY}, {aSpeed, 0.0f},
	};
	const int aShotCount = static_cast<int>(std::size(aDirections)) - (theGoldShot ? 0 : 1);
	for (int i = 0; i < aShotCount; ++i)
	{
		const ProjectileType aProjectileType = aRandomProjectiles ? RollRandomMutatorProjectile() : ProjectileType::PROJECTILE_STAR;
		Projectile* aProjectile = mBoard->AddProjectile(mX + 25, mY + 25, mRenderOrder - 1, mRow, aProjectileType, mSeedType);
		if (!aProjectile)
			break;
		aProjectile->mSupportingFlowerPot = mSupportingFlowerPot;
		aProjectile->mSourcePlantId = static_cast<int>(mBoard->mPlants.DataArrayGetID(this));
		aProjectile->mSlotMachinePercent = mSlotMachinePercent;
		aProjectile->mStarLevelOverride = mStarLevelOverride;
		aProjectile->mFromBoostedImitater = mIsImitaterBoosted;
		aProjectile->CaptureSourceStats();
		aProjectile->mDamageRangeFlags = GetDamageRangeFlags(PlantWeapon::WEAPON_PRIMARY);
		if (aProjectileType == ProjectileType::PROJECTILE_SPIKE)
			aProjectile->mDamageRangeFlags |= 2;
		aProjectile->SetRadialMotion(aDirections[i][0], aDirections[i][1]);
		aProjectile->mOriginX = mX + 40.0f;
		aProjectile->mOriginY = mY + 40.0f;
		aProjectile->mStarNearDamagePercent = aStar.starNearDamagePercent;
		aProjectile->mStarNearRangePx = aStar.starNearRangePx;
		aProjectile->mIsGoldStar = i == std::size(aDirections) - 1;
		if (aProjectile->mIsGoldStar)
			aProjectile->remainingPierces = StarfruitStars::GoldPierces;
		if (aProjectileType == ProjectileType::PROJECTILE_COBBIG)
			aProjectile->mRotation = -atan2(aProjectile->mVelY, aProjectile->mVelX);
		if (aProjectileType == ProjectileType::PROJECTILE_FIREBALL && aProjectile->mVelX < 0.0f)
		{
			aProjectile->AttachFirePeaAnimation();
		}
	}
}

bool Plant::UpdateStarredSplitPea()
{
	const auto aStar = ActiveStarEffects();
	if (!aStar.splitFrontAssist && mSplitFrontShots == 0 && mSplitRearShots == 0)
	{
		mSplitAttackBaseInterval = 0;
		return false;
	}
	// A legacy shot already winding up can finish when a rank is gained mid-round.
	if (mSplitAttackBaseInterval == 0 && mShootingCounter != 0)
		return false;

	UpdateSplitPeaHeads();
	const auto aFireQueued = [this](PlantWeapon theWeapon, uint8_t& theShots, int& theCountdown, int theSubInterval)
	{
		if (theShots > 0 && --theCountdown <= 0)
		{
			Fire(nullptr, mRow, theWeapon);
			--theShots;
			theCountdown = theShots > 0 ? theSubInterval : 0;
		}
	};
	aFireQueued(PlantWeapon::WEAPON_PRIMARY, mSplitFrontShots, mSplitFrontCountdown, mSplitFrontSubInterval);
	aFireQueued(PlantWeapon::WEAPON_SECONDARY, mSplitRearShots, mSplitRearCountdown, mSplitRearSubInterval);
	const auto aAnimate = [this](ReanimationID theHead, const char* theTrack, float theRate)
	{
		Reanimation* aHead = mApp->ReanimationGet(theHead);
		aHead->StartBlend(20);
		aHead->mLoopType = ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD;
		aHead->mLoopCount = 0;
		aHead->mAnimRate = theRate;
		aHead->SetFramesForLayer(theTrack);
	};

	const int anAura = RateAuraPercent();
	if (mSplitAttackBaseInterval == 0)
	{
		mSplitAttackBaseInterval = mLaunchRate;
		const int aNormalInterval = PlantInterval(mLaunchRate, anAura);
		mSplitAttackProgress = 1.0f - std::clamp(mLaunchCounter, 0, aNormalInterval) / static_cast<float>(aNormalInterval);
		mSplitLateRearChecked = mLaunchCounter < SplitPeaStars::Windup;
	}
	bool aRearTarget = aStar.splitRearRatePercent > 0 && FindTargetZombie(mRow, PlantWeapon::WEAPON_SECONDARY);
	const int aRate = anAura + (aRearTarget ? aStar.splitRearRatePercent : 0);
	const int anInterval = PlantInterval(mSplitAttackBaseInterval, aRate);
	// Advance the shared attack cycle at the current speed without resetting its phase when rear targets change.
	mSplitAttackProgress = std::min(1.0f, mSplitAttackProgress + 1.0f / anInterval);
	constexpr float aRoundingTolerance = 0.00001f;
	const bool aReady = mSplitAttackProgress >= 1.0f - aRoundingTolerance;
	mLaunchCounter = aReady ? 0 : static_cast<int>(std::ceil((1.0f - mSplitAttackProgress) * anInterval));
	if (aStar.splitFrontAssist && !mSplitLateRearChecked && mLaunchCounter > 0 && mLaunchCounter <= SplitPeaStars::Windup)
	{
		mSplitLateRearChecked = true;
		// Keep the original late rear shot when the lane had no rear target at round start.
		if (aRearTarget || (aStar.splitRearRatePercent == 0 && FindTargetZombie(mRow, PlantWeapon::WEAPON_SECONDARY)))
		{
			mSplitRearShots = 1;
			mSplitRearCountdown = mLaunchCounter;
			EndBlink();
			aAnimate(mHeadReanimID2, "anim_splitpea_shooting", 35.0f);
		}
	}
	if (!aReady || !aStar.splitFrontAssist || mSplitFrontShots > 0 || mSplitRearShots > 0)
		return true;

	mSplitAttackBaseInterval = mLaunchRate - Sexy::Rand(15);
	mSplitAttackProgress = 0.0f;
	mLaunchCounter = PlantInterval(mSplitAttackBaseInterval, aRate);
	if (aStar.splitRearRatePercent == 0)
		aRearTarget = FindTargetZombie(mRow, PlantWeapon::WEAPON_SECONDARY) != nullptr;
	const bool aRearFire = aRearTarget || FindTargetGroundArmor(mRow, PlantWeapon::WEAPON_SECONDARY) != nullptr;
	mSplitLateRearChecked = aRearFire || mLaunchCounter < SplitPeaStars::Windup;
	const bool aFrontZombie = FindTargetZombie(mRow, PlantWeapon::WEAPON_PRIMARY) != nullptr;
	const bool aFrontTarget = aFrontZombie ||
		FindTargetGroundArmor(mRow, PlantWeapon::WEAPON_PRIMARY) != nullptr;
	bool anExtraFront = false;
	if (aFrontZombie && !aRearFire)
	{
		anExtraFront = frontAssistCounter == SplitPeaStars::FrontAssistEvery - 1;
		frontAssistCounter = anExtraFront ? 0 : static_cast<uint8_t>(frontAssistCounter + 1);
	}

	const int aMinSub = AttributeResolution::MIN_SUB_INTERVAL;
	mSplitFrontSubInterval = std::clamp(mLaunchCounter / (SplitPeaStars::AssistedFrontBurstSize + 1), aMinSub, SplitPeaStars::MaxSubInterval);
	const int aReservedTail = anExtraFront ? mSplitFrontSubInterval : aRearFire ? aMinSub : 0;
	const int aWindup = std::min(SplitPeaStars::Windup, mLaunchCounter - aReservedTail - 1);
	mSplitRearSubInterval = mLaunchCounter - aWindup;
	mSplitFrontShots = aFrontTarget ? (anExtraFront ? SplitPeaStars::AssistedFrontBurstSize : 1) : 0;
	mSplitRearShots = aRearFire ? SplitPeaStars::RearBurstSize : 0;
	mSplitFrontCountdown = aFrontTarget ? aWindup : 0;
	mSplitRearCountdown = aRearFire ? aWindup : 0;
	if (aFrontTarget || aRearFire)
		EndBlink();
	if (aFrontTarget)
		aAnimate(mHeadReanimID, "anim_shooting", 45.0f);
	if (aRearFire)
		aAnimate(mHeadReanimID2, "anim_splitpea_shooting", 35.0f);
	if ((aFrontTarget || aRearFire) && mBoard && RelaySyncV2::IsSyncV2CaptureActive())
		RelaySyncV2::TapPlantAnimRestart(*mBoard, static_cast<uint32_t>(mBoard->mPlants.DataArrayGetID(this)));
	return true;
}

void Plant::UpdateSplitPeaHeads()
{
	Reanimation* aBody = mApp->ReanimationGet(mBodyReanimID);
	const ReanimationID aHeads[] = {mHeadReanimID, mHeadReanimID2};
	const char* const aIdleLayers[] = {"anim_head_idle", "anim_splitpea_idle"};
	for (size_t i = 0; i < std::size(aHeads); ++i)
	{
		Reanimation* aHead = mApp->ReanimationGet(aHeads[i]);
		if (aHead->mLoopType != ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD || aHead->mLoopCount == 0)
			continue;
		aHead->StartBlend(20);
		aHead->mLoopType = ReanimLoopType::REANIM_LOOP;
		aHead->SetFramesForLayer(aIdleLayers[i]);
		aHead->mAnimRate = aBody->mAnimRate;
		aHead->mAnimTime = aBody->mAnimTime;
	}
}

static int RepeaterKillSpeedPercent()
{
	return RelayPerkNumber("repeater-gatling-rehearsal", "speedPercentPerKill", 3, 0, 100);
}
static int RepeaterMaxSpeedKills()
{
	return RelayPerkNumber("repeater-gatling-rehearsal", "maxSpeedKills", 15, 1, 200);
}

int Plant::RateAuraPercent(bool theIsAttack) const
{
	return ImitaterBoostPercent() + mLilyAuraRatePercent + mPumpkinAuraRatePercent + mBoard->PlanternRateAt(mPlantCol, mRow) +
		(caffeineTimer > 0 ? CoffeeBeanStars::RatePercent : 0) +
		(theIsAttack && mLilyCarrierAttackPercent > 0 && mApp->UsesRelayCombatRules() ? mLilyCarrierAttackPercent : 0) +
		(theIsAttack ? mBoard->TapDanceAttackPercent(*this) : 0) +
		RepeaterKillRatePercent() + CriticalRhythmSpeedPercent() +
		(theIsAttack && mBonkSpeedTicks > 0 ? ActiveStarEffects().bonkSpeedPercent : 0);
}

int Plant::RepeaterKillRatePercent() const
{
	return (mSeedType == SEED_REPEATER || mSeedType == SEED_GATLINGPEA) && mRepeaterKillCount > 0 &&
		mApp->GetRelayPerks().HasEffect(RelayPerkEffect::RepeaterGatlingRehearsal, SEED_REPEATER)
		? std::min<int>(mRepeaterKillCount, RepeaterMaxSpeedKills()) * RepeaterKillSpeedPercent() : 0;
}

void Plant::RecordRepeaterKill()
{
	if (mRepeaterKillCount > RepeaterMaxSpeedKills())
		return;
	const int anOldBonus = mRepeaterKillCount * RepeaterKillSpeedPercent();
	if (++mRepeaterKillCount <= RepeaterMaxSpeedKills())
		RescaleRateTimers(anOldBonus, mRepeaterKillCount * RepeaterKillSpeedPercent(), true);
}

void Plant::EvolveRepeater()
{
	PreloadPlantResources(SEED_GATLINGPEA);
	if (!mBoard->mPlants.HasCapacity() || !mApp->CanAddReanimations(4))
		return;
	Die();
	Plant* aGatling = mBoard->AddPlant(mPlantCol, mRow, SEED_GATLINGPEA, SEED_NONE,
		false, false, -1, -1, mSlotMachinePercent, mGiftChosen);
	if (!aGatling)
		return;
	aGatling->mRepeaterKillCount = RepeaterMaxSpeedKills();
	aGatling->RescaleRateTimers(0, RepeaterMaxSpeedKills() * RepeaterKillSpeedPercent(), true);
}

int Plant::CriticalRhythmSpeedPercent() const
{
	return mCriticalRhythmStacks > 0 ?
		mCriticalRhythmStacks * RelayPerkNumber("critical-rhythm", "speedPercentPerStack", 5, 0, 100) : 0;
}

void Plant::RecordCriticalRhythm()
{
	if (!IsInPlay() || mPlantHealth <= 0 ||
		!mApp->GetRelayPerks().HasEffect(RelayPerkEffect::CriticalRhythm, mSeedType))
		return;
	const int anOldRate = CriticalRhythmSpeedPercent();
	mCriticalRhythmStacks = std::min(mCriticalRhythmStacks + 1,
		RelayPerkNumber("critical-rhythm", "maxStacks", 5, 1, 100));
	mCriticalRhythmTicks = RelayPerkNumber("critical-rhythm", "durationTicks", 500, 1, 10000);
	if (const int aNewRate = CriticalRhythmSpeedPercent(); aNewRate != anOldRate)
		RescaleRateTimers(anOldRate, aNewRate);
}

int Plant::SunAuraPercent() const
{
	return RateAuraPercent(false) + mFlowerPotSunRate;
}

void Plant::SetFlowerPotSupport(Plant* thePot, bool theAdjustTimer)
{
	if (!IsInPlay())
		return;
	const PlantStarTier aStar = thePot ? thePot->ActiveStarEffects() : PlantStarTier{};
	mSupportingFlowerPot = thePot ? static_cast<PlantID>(mBoard->mPlants.DataArrayGetID(thePot)) : PlantID::PLANTID_NULL;
	const int aPotHealthPercent = mSeedType == SEED_IMITATER ? 0 : aStar.potCarriedHealthPercent;
	if (mBaseBodyHealth == 0 && aPotHealthPercent > 0)
	{
		// Older saves only store resolved body health. Recover its base before applying the new additive bonus.
		const int aHealthScale = PlantHealth(10000, ImitaterBoostPercent());
		mBaseBodyHealth = static_cast<int>(std::lround(10000.0 * mPlantMaxHealth / aHealthScale));
	}
	const int aNewBonus = aPotHealthPercent > 0 && mBaseBodyHealth > 0
		? PlantHealth(mBaseBodyHealth, ImitaterBoostPercent() + aPotHealthPercent) -
			PlantHealth(mBaseBodyHealth, ImitaterBoostPercent())
		: 0;
	const int aDelta = aNewBonus - mFlowerPotBodyBonus;
	if (aDelta != 0)
	{
		mPlantMaxHealth += aDelta;
		mPlantHealth = std::min(mPlantMaxHealth, mPlantHealth + std::max(0, aDelta));
		mFlowerPotBodyBonus = aNewBonus;
	}
	if (theAdjustTimer && (MakesSun() || mSeedType == SEED_MARIGOLD) && mLaunchCounter > 0 && mLaunchRate > 0 &&
		mFlowerPotSunRate != aStar.potCarriedSunRatePercent)
	{
		const int anAura = RateAuraPercent(false);
		const int anOld = PlantInterval(mLaunchRate, anAura + mFlowerPotSunRate, false);
		const int aNew = PlantInterval(mLaunchRate, anAura + aStar.potCarriedSunRatePercent, false);
		mLaunchCounter = std::max(1, static_cast<int>(std::lround(mLaunchCounter * static_cast<double>(aNew) / anOld)));
	}
	mFlowerPotSunRate = aStar.potCarriedSunRatePercent;
}

int Plant::FlowerPotDamagePercent() const
{
	return mBoard->FlowerPotDamagePercent(mSupportingFlowerPot);
}

int Plant::ImitaterBoostPercent() const
{
	return mIsImitaterBoosted ? ImitaterStars::BoostPercent : 0;
}

int Plant::LocalDamageBonusPercent() const
{
	return ImitaterBoostPercent() + FlowerPotDamagePercent() + CaffeineDamagePercent() + mSlotMachinePercent;
}

int Plant::ResolveDamage(int theBase, double theMultiplier, const Zombie* theTarget, unsigned int theFlags, int theExtraPercent) const
{
	return mBoard->RelayPlantDamage(theBase, mSeedType, theMultiplier, theTarget, theFlags, theExtraPercent + LocalDamageBonusPercent() + ChosenBonusAdjustment(), mStarLevelOverride);
}

void Plant::SetPumpkinAuraRate(int thePercent)
{
	if (mPumpkinAuraRatePercent == thePercent)
		return;
	const int anOldRate = mPumpkinAuraRatePercent;
	mPumpkinAuraRatePercent = thePercent;
	RescaleRateTimers(anOldRate, thePercent);
}

void Plant::SetLilypadCarrierAttackPercent(int thePercent)
{
	if (mLilyCarrierAttackPercent == thePercent)
		return;
	const int anOldRate = mLilyCarrierAttackPercent;
	mLilyCarrierAttackPercent = static_cast<uint8_t>(thePercent);
	if (mApp->UsesRelayCombatRules())
		RescaleRateTimers(anOldRate, thePercent, true);
}

void Plant::RescaleRateTimers(int theOldBonus, int theNewBonus, bool theAttackOnly)
{
	const auto aRescale = [this, theOldBonus, theNewBonus](int& theCountdown, int theBaseInterval, int theOtherRate, bool theIsAttack = true)
	{
		if (theCountdown <= 0 || theBaseInterval <= 0)
			return;
		const int anOldInterval = PlantInterval(theBaseInterval, theOtherRate + theOldBonus, theIsAttack);
		const int aNewInterval = PlantInterval(theBaseInterval, theOtherRate + theNewBonus, theIsAttack);
		theCountdown = std::max(1, static_cast<int>(std::lround(theCountdown * static_cast<double>(aNewInterval) / anOldInterval)));
	};
	// The new bonus is already active, through either RateAuraPercent or RelayPlantInterval.
	const bool aProducesResources = MakesSun() || mSeedType == SEED_MARIGOLD;
	const int anOtherRate = RateAuraPercent(!aProducesResources) - theNewBonus;
	if (mSplitAttackBaseInterval == 0 && (mSubclass == PlantSubClass::SUBCLASS_SHOOTER || mSeedType == SEED_LIGHTNING_REED || mSeedType == SEED_SNAPDRAGON || aProducesResources) &&
		(!theAttackOnly || !aProducesResources))
	{
		const int aPrevious = mLaunchCounter;
		aRescale(mLaunchCounter, mLaunchRate, anOtherRate + (aProducesResources ? mFlowerPotSunRate : 0), !aProducesResources);
		// Preserve fixed legacy follow-up markers when changing the remaining part of a cycle.
		const int aMarker = (mSeedType == SeedType::SEED_SPLITPEA || mSeedType == SeedType::SEED_LEFTPEATER ||
			(mSeedType == SeedType::SEED_PEASHOOTER && mBoard->RelayPeaDoubleShot(mSeedType)) ||
			(mSeedType == SeedType::SEED_REPEATER && mCurrentBurstId == 0 && ActiveStarEffects().burstFocusDamagePercent <= 0 &&
			 !mApp->GetRelayPerks().HasEffect(RelayPerkEffect::RepeaterStaggeredVolley, mSeedType))) ? 25 : 0;
		if (aMarker > 0 && aPrevious > aMarker && mLaunchCounter <= aMarker)
			mLaunchCounter = aMarker + 1;
		else if (aMarker > 0 && aPrevious <= aMarker && mLaunchCounter > aMarker)
			mLaunchCounter = aMarker;

		// Leave time for queued burst shots before the next round can replace them.
		if (mThreepeaterLaneMask != 0)
			mLaunchCounter = std::max(mLaunchCounter, mShootingCounter + mBurstShotsRemaining * mBurstSubInterval);
		else if (mBurstShotsRemaining > 0)
			mLaunchCounter = std::max(mLaunchCounter, mBurstSubCountdown + (mBurstShotsRemaining - 1) * mBurstSubInterval + 1);
		else if (mApp && mApp->UsesRelayCombatRules() && !aProducesResources &&
			mSubclass == PlantSubClass::SUBCLASS_SHOOTER && mShootingCounter > 1 &&
			mSeedType != SeedType::SEED_GATLINGPEA && mSeedType != SeedType::SEED_GLOOMSHROOM &&
			mSeedType != SeedType::SEED_CATTAIL && mSeedType != SEED_PRIMAL_PEASHOOTER)
		{
			int aMaxWindup = std::max(2, mLaunchCounter + 1);
			if (aMarker > 0 && mLaunchCounter > aMarker)
				aMaxWindup = std::min(aMaxWindup, std::max(2, mLaunchCounter - aMarker + 1));
			if (mShootingCounter > aMaxWindup)
			{
				const int aOldWindup = mShootingCounter;
				mShootingCounter = aMaxWindup;
				const auto aScaleTrack = [aOldWindup, aMaxWindup](Reanimation* theReanim) {
					if (theReanim && theReanim->mLoopType == ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD)
						theReanim->mAnimRate = AttributeResolution::ScaleShootWindupAnimRate(
							theReanim->mAnimRate, aOldWindup, aMaxWindup);
				};
				if (mSeedType == SeedType::SEED_SPLITPEA)
				{
					aScaleTrack(mApp->ReanimationTryToGet(mHeadReanimID));
					aScaleTrack(mApp->ReanimationTryToGet(mHeadReanimID2));
				}
				else if (Reanimation* aHead = mApp->ReanimationTryToGet(mHeadReanimID);
					aHead && aHead->TrackExists("anim_shooting"))
				{
					aScaleTrack(aHead);
				}
				else if (mSeedType == SeedType::SEED_THREEPEATER)
				{
					aScaleTrack(mApp->ReanimationTryToGet(mHeadReanimID));
					aScaleTrack(mApp->ReanimationTryToGet(mHeadReanimID2));
					aScaleTrack(mApp->ReanimationTryToGet(mHeadReanimID3));
				}
				else
				{
					aScaleTrack(mApp->ReanimationTryToGet(mBodyReanimID));
				}
				if (mSeedType == SeedType::SEED_FUMESHROOM && aOldWindup > 15 && mShootingCounter <= 15)
				{
					const int aRenderPosition = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_PARTICLE, mRow, 0);
					AddAttachedParticle(mX + 85, mY + 31, aRenderPosition, ParticleEffect::PARTICLE_FUMECLOUD);
				}
			}
		}
	}
	if (mState == PlantState::STATE_CHOMPER_BITING || mState == PlantState::STATE_CHOMPER_DIGESTING)
		aRescale(mStateCountdown, mState == PlantState::STATE_CHOMPER_BITING ? 70 : 4000, anOtherRate);
	else if (mState == PlantState::STATE_COBCANNON_ARMING && mCobChargeTicks == 0)
		aRescale(mStateCountdown, CobCannonTuning::InitialArmDuration, anOtherRate - mLilyAuraRatePercent);
	else if (mState == PlantState::STATE_SPIKEWEED_ATTACKING)
	{
		const bool aSpikeweed = mSeedType == SeedType::SEED_SPIKEWEED;
		const int aBase = GetPlantDefinition(mSeedType).mAttackInterval;
		const int anOther = aSpikeweed ? anOtherRate : anOtherRate - mLilyAuraRatePercent;
		const int aPrevious = mStateCountdown;
		const int aPreviousHaste = ImitaterBoostPercent() + (theAttackOnly ? theOldBonus - theNewBonus : 0);
		if (mSpikeHitCountdown <= 0)
			mSpikeHitCountdown = PlantInterval(aSpikeweed ? 75 : SpikeRockTuning::FirstHit, aPreviousHaste);
		if (!aSpikeweed && mSpikeRockSecondHitCountdown <= 0)
			mSpikeRockSecondHitCountdown = PlantInterval(SpikeRockTuning::SecondHit, aPreviousHaste);
		const bool aBothHitsPending = !aSpikeweed && mSpikeRockSecondHitCountdown < mSpikeHitCountdown && mSpikeHitCountdown < aPrevious;
		aRescale(mStateCountdown, aBase, anOther);
		for (int* aHit : {&mSpikeHitCountdown, &mSpikeRockSecondHitCountdown})
		{
			const bool aPending = *aHit > 0 && *aHit < aPrevious;
			aRescale(*aHit, aBase, anOther);
			if (aPending && *aHit >= mStateCountdown)
				mStateCountdown = *aHit + 1;
		}
		if (aBothHitsPending && mSpikeRockSecondHitCountdown >= mSpikeHitCountdown)
		{
			mSpikeHitCountdown = mSpikeRockSecondHitCountdown + 1;
			mStateCountdown = std::max(mStateCountdown, mSpikeHitCountdown + 1);
		}
	}
}

void Plant::CompleteSeaShot()
{
	if (!mSeaShotPending)
		return;
	mSeaShotCounter = static_cast<uint8_t>((mSeaShotCounter + 1) % SeaShroomStars::ShotsPerTidalSpore);
	mSeaShotPending = false;
}

void Plant::UpdateShooter()
{
	if (mSeedType == SeedType::SEED_SPLITPEA && UpdateStarredSplitPea())
		return;
	const bool aGloom = mSeedType == SEED_GLOOMSHROOM;
	const bool aCattail = mSeedType == SEED_CATTAIL;
	const bool aStaggeredVolley = mSeedType == SEED_REPEATER &&
		mApp->GetRelayPerks().HasEffect(RelayPerkEffect::RepeaterStaggeredVolley, mSeedType);
	// Pending intra-burst shots fire before the round counter so a new round
	// never swallows the tail of the previous burst at extreme attack speed.
	if (mSeedType == SeedType::SEED_REPEATER && mBurstShotsRemaining > 0 &&
		(!aStaggeredVolley || mShootingCounter == 0) && --mBurstSubCountdown <= 0)
	{
		if (aStaggeredVolley)
		{
			Fire(nullptr, mRow, PlantWeapon::WEAPON_PRIMARY, false, false,
				mBurstShotsRemaining == 1 ? mAttackBurstCounter : 0);
			++mAttackBurstCounter;
		}
		else
			FindTargetAndFire(mRow, PlantWeapon::WEAPON_PRIMARY);
		mBurstShotsRemaining--;
		mBurstSubCountdown = mBurstSubInterval;
	}
	if (mSeedType == SEED_GATLINGPEA && mBurstShotsRemaining > 0 && --mBurstSubCountdown <= 0)
	{
		Fire(nullptr, mRow, PlantWeapon::WEAPON_PRIMARY, false, mBurstShotsRemaining == 1);
		--mBurstShotsRemaining;
		mBurstSubCountdown = mBurstSubInterval;
	}

	if ((aGloom || aCattail) && mBurstShotsRemaining > 0 && --mBurstSubCountdown <= 0)
	{
		if (aGloom)
		{
			if (FindTargetZombie(mRow, PlantWeapon::WEAPON_PRIMARY) != nullptr)
				mStarVolleyPending = true;
			AddAttachedParticle(mX + 40, mY + 40, Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_PARTICLE, mRow, 0),
				ParticleEffect::PARTICLE_GLOOMCLOUD);
		}
		Zombie* aTarget = aCattail ? FindTargetZombie(mRow, PlantWeapon::WEAPON_PRIMARY) : nullptr;
		if (!aCattail || aTarget || FindTargetGroundArmor(mRow, PlantWeapon::WEAPON_PRIMARY))
			Fire(aTarget, mRow, PlantWeapon::WEAPON_PRIMARY);
		--mBurstShotsRemaining;
		mBurstSubCountdown = mBurstSubInterval;
		if (mBurstShotsRemaining == 0)
		{
			const int anExtraBurstEvery = ActiveStarEffects().extraBurstEvery;
			const bool aHasRealZombie = aCattail ? (aTarget != nullptr) : mStarVolleyPending;
			if (aGloom)
				mStarVolleyPending = false;
			if (anExtraBurstEvery > 0 && aHasRealZombie && ++mAttackBurstCounter >= anExtraBurstEvery)
				mAttackBurstCounter = 0;
		}
	}

	mLaunchCounter--;
	if (mLaunchCounter <= 0)
	{
		if (aStaggeredVolley && mBurstShotsRemaining > 0)
			return;
		if ((aGloom || aCattail) &&
			(mBurstShotsRemaining > 0 || (mBurstSubInterval == 0 && mShootingCounter > (aGloom ? 42 : 19))))
			return;
		if (mSeedType == SEED_GATLINGPEA &&
			(mBurstShotsRemaining > 0 || (mBurstSubInterval == 0 && mShootingCounter > 18)))
			return;

		// Scaredy-shroom keeps the original jitter ratio (15/150) scaled to its
		// new rate, centered so the mean interval lands on the configured rate.
		const int aJitter = mSeedType == SeedType::SEED_SCAREDYSHROOM ? mLaunchRate / 10 : 15;
		int aBaseInterval = mLaunchRate;
		if (mSeedType != SEED_BLOOMERANG && mSeedType != SEED_PRIMAL_PEASHOOTER && mSeedType != SEED_GATLINGPEA && !aGloom && !aCattail)
			aBaseInterval += (mSeedType == SEED_SCAREDYSHROOM ? aJitter / 2 : 0) - Sexy::Rand(aJitter);
		mLaunchCounter = PlantInterval(aBaseInterval, RateAuraPercent());
		if (mSeedType == SEED_CABBAGEPULT)
			mCabbageAttackInterval = mLaunchCounter;

		if (mSeedType == SeedType::SEED_REPEATER)
		{
			const PlantStarTier aStar = ActiveStarEffects();
			if (aStar.burstFocusDamagePercent > 0 || aStar.pulseTripleShot || aStaggeredVolley)
			{
				// Burst size is decided only here, at round start, never inside
				// Fire(), so extra-shot hexes cannot recurse into it.
				mAttackCount++;
				const int aBurstCount = (aStar.pulseTripleShot && mAttackCount % 2 == 0) ? 3 : 2;
				BeginBurst(mBoard->NextBurstId(), aBurstCount, mLaunchCounter);
				if (!aStaggeredVolley && mBurstShotsRemaining > 0)
					mLaunchCounter = std::max(mLaunchCounter, mBurstSubCountdown + (mBurstShotsRemaining - 1) * mBurstSubInterval + 2);
				if (aStaggeredVolley)
					mAttackBurstCounter = 1;
			}
			else
			{
				mCurrentBurstId = 0;
				mBurstShotsRemaining = 0;
			}
		}

		if (mSeedType == SEED_GATLINGPEA)
		{
			if (FindTargetAndFire(mRow, PlantWeapon::WEAPON_PRIMARY))
			{
				using namespace GatlingPeaStars;
				mBurstSubInterval = std::clamp(mLaunchCounter / SubIntervalDivisor, MinSubInterval, MaxSubInterval);
				mBurstShotsRemaining = BurstSize;
				const int aTail = (BurstSize - 1) * mBurstSubInterval;
				mLaunchCounter = std::max(mLaunchCounter, aTail + 2);
				mBurstSubCountdown = std::min(Windup, mLaunchCounter - aTail - 1);
			}
		}
		else if (aGloom || aCattail)
		{
			const bool aStartHadZombie = aGloom && FindTargetZombie(mRow, PlantWeapon::WEAPON_PRIMARY) != nullptr;
			if (FindTargetAndFire(mRow, PlantWeapon::WEAPON_PRIMARY))
			{
				if (aGloom)
					mStarVolleyPending = aStartHadZombie;
				const PlantBurstTiming& aTiming = aGloom ? GloomShroomBurst : CattailBurst;
				const int anExtraBurstEvery = ActiveStarEffects().extraBurstEvery;
				const bool anExtraShot = anExtraBurstEvery > 0 && mAttackBurstCounter == anExtraBurstEvery - 1;
				mBurstSubInterval = std::clamp(mLaunchCounter / aTiming.subIntervalDivisor,
					AttributeResolution::MIN_SUB_INTERVAL, aTiming.maxSubInterval);
				mBurstShotsRemaining = aTiming.shots + static_cast<int>(anExtraShot);
				const int aTail = (mBurstShotsRemaining - 1) * mBurstSubInterval;
				mLaunchCounter = std::max(mLaunchCounter, aTail + 2);
				mBurstSubCountdown = std::min(aTiming.windup, mLaunchCounter - aTail - 1);
			}
		}
		else if (mSeedType == SeedType::SEED_THREEPEATER)
		{
			LaunchThreepeater();
		}
		else if (mSeedType == SeedType::SEED_STARFRUIT)
		{
			LaunchStarFruit();
		}
		else if (mSeedType == SeedType::SEED_SPLITPEA)
		{
			mStarVolleyPending = FindTargetAndFire(mRow, PlantWeapon::WEAPON_PRIMARY);
			FindTargetAndFire(mRow, PlantWeapon::WEAPON_SECONDARY);
		}
		else if (mSeedType == SeedType::SEED_CACTUS)
		{
			if (mState == PlantState::STATE_CACTUS_HIGH || mState == PlantState::STATE_CACTUS_LOW)
			{
				const auto aWeapon = mState == PlantState::STATE_CACTUS_HIGH ? PlantWeapon::WEAPON_PRIMARY : PlantWeapon::WEAPON_SECONDARY;
				if (FindTargetAndFire(mRow, aWeapon))
					mShootingCounter = std::min(mShootingCounter, mLaunchCounter + 1);
			}
		}
		else if (mSeedType == SeedType::SEED_SCAREDYSHROOM)
		{
			// Sniper decision happens here at attack initiation, never inside
			// Fire(), so extra-shot hexes cannot recurse into the counter.
			const PlantStarTier aStar = ActiveStarEffects();
			const bool aHasZombie = FindTargetZombie(mRow, PlantWeapon::WEAPON_PRIMARY) != nullptr;
			mNextShotSniper = aStar.sniperShot && aHasZombie && mShotCounter >= 4;
			if (FindTargetAndFire(mRow, PlantWeapon::WEAPON_PRIMARY) && aStar.sniperShot && aHasZombie)
				mShotCounter = mNextShotSniper ? 0 : static_cast<uint8_t>(mShotCounter + 1);
		}
		else if (mSeedType == SeedType::SEED_SEASHROOM)
		{
			const bool aHasZombie = FindTargetZombie(mRow, PlantWeapon::WEAPON_PRIMARY) != nullptr;
			mSeaShotPending = ActiveStarEffects().tidalSpore && aHasZombie;
			if (!FindTargetAndFire(mRow, PlantWeapon::WEAPON_PRIMARY))
				mSeaShotPending = false;
			else if (mShootingCounter <= 0)
				CompleteSeaShot();
			else
				mShootingCounter = std::min(mShootingCounter, mLaunchCounter + 1);
		}
		else
		{
			if (!FindTargetAndFire(mRow, PlantWeapon::WEAPON_PRIMARY) && aStaggeredVolley)
				mBurstShotsRemaining = 0;
		}
	}

	if (mLaunchCounter == 25)
	{
		// Starred Repeaters route their extra shots through the burst scheduler
		// above; the legacy fixed-offset shot only applies without star bursts.
		bool aRepeaterNative = mSeedType == SeedType::SEED_REPEATER;
		if (aRepeaterNative)
		{
			const PlantStarTier aStar = ActiveStarEffects();
			aRepeaterNative = aStar.burstFocusDamagePercent <= 0 && !aStar.pulseTripleShot && !aStaggeredVolley;
		}
		if (aRepeaterNative || mSeedType == SeedType::SEED_LEFTPEATER ||
			(mSeedType == SeedType::SEED_PEASHOOTER && mBoard->RelayPeaDoubleShot(mSeedType)))
		{
			FindTargetAndFire(mRow, PlantWeapon::WEAPON_PRIMARY);
		}
		else if (mSeedType == SeedType::SEED_SPLITPEA)
		{
			FindTargetAndFire(mRow, PlantWeapon::WEAPON_SECONDARY);
		}
	}
}

void Plant::BeginBurst(int theBurstId, int theBurstCount, int theFinalInterval)
{
	// baseSubInterval 25 matches the legacy Repeater shot offset; shrink with
	// attack speed but never below MIN_SUB_INTERVAL.
	constexpr int aBaseSubInterval = 25;
	mCurrentBurstId = theBurstId;
	mBurstSubInterval = std::max(AttributeResolution::MIN_SUB_INTERVAL,
		std::min(aBaseSubInterval, theFinalInterval / (theBurstCount + 1)));
	mBurstShotsRemaining = theBurstCount - 1;
	mBurstSubCountdown = mBurstSubInterval;

	if (mBurstHitCount < static_cast<int>(std::size(mBurstHits)))
	{
		mBurstHits[mBurstHitCount++] = {theBurstId, -1};
	}
	else
	{
		for (int i = 1; i < mBurstHitCount; ++i)
			mBurstHits[i - 1] = mBurstHits[i];
		mBurstHits[mBurstHitCount - 1] = {theBurstId, -1};
		mBurstMixedTargets >>= 1;
		mBurstHasTwoHits >>= 1;
	}
}

bool Plant::HasBurstHit(int theBurstId, int theZombieId) const
{
	for (int i = 0; i < mBurstHitCount; ++i)
	{
		if (mBurstHits[i].mBurstId == theBurstId)
			return mBurstHits[i].mZombieId == theZombieId;
	}
	return false;
}

bool Plant::HasMatchingBurstHits(int theBurstId, int theZombieId, int thePriorShots) const
{
	for (int i = 0; i < mBurstHitCount; ++i)
	{
		if (mBurstHits[i].mBurstId == theBurstId)
		{
			const int aBit = 1 << i;
			return mBurstHits[i].mZombieId == theZombieId && !(mBurstMixedTargets & aBit) &&
				(thePriorShots == 1 || (mBurstHasTwoHits & aBit));
		}
	}
	return false;
}

void Plant::RecordBurstHit(int theBurstId, int theZombieId)
{
	for (int i = 0; i < mBurstHitCount; ++i)
	{
		if (mBurstHits[i].mBurstId == theBurstId)
		{
			if (mBurstHits[i].mZombieId != -1)
			{
				mBurstHasTwoHits |= 1 << i;
				if (mBurstHits[i].mZombieId != theZombieId)
					mBurstMixedTargets |= 1 << i;
			}
			mBurstHits[i].mZombieId = theZombieId;
			return;
		}
	}
}

bool Plant::ProducesSun(SeedType theSeed)
{
	return theSeed == SEED_PRIMAL_SUNFLOWER || theSeed == SEED_SUNFLOWER || theSeed == SEED_TWINSUNFLOWER || theSeed == SEED_SUNSHROOM;
}

bool Plant::MakesSun()
{
	return ProducesSun(mSeedType);
}

static constexpr int PRODUCTION_FLASH_TICKS = 100;

void Plant::UpdateProductionPlant()
{
	if (!IsInPlay() || mApp->IsIZombieLevel() || mApp->mGameMode == GameMode::GAMEMODE_UPSELL || mApp->mGameMode == GameMode::GAMEMODE_INTRO)
		return;

	if (mBoard->HasLevelAwardDropped())
		return;

	if (mSeedType == SeedType::SEED_MARIGOLD && mBoard->mCurrentWave == mBoard->mNumWaves)
	{
		if (mState != PlantState::STATE_MARIGOLD_ENDING)
		{
			mState = PlantState::STATE_MARIGOLD_ENDING;
			mStateCountdown = 6000;
		}
		else if (mStateCountdown <= 0)
			return;
	}

	if ((mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND && mBoard->mChallenge->mChallengeState != ChallengeState::STATECHALLENGE_LAST_STAND_ONSLAUGHT) ||
		mBoard->IsRelayScorePrep())
		return;

	if (mSeedType == SEED_PRIMAL_SUNFLOWER)
	{
		// Only production ticks reach this point. Keep the peak at frame 22
		// even when an aura rescales the remaining interval during windup.
		constexpr int windup = 74; // 22 frames at 30 fps
		auto* body = mApp->ReanimationTryToGet(mBodyReanimID);
		if (body && body->mLoopType == REANIM_PLAY_ONCE_FULL_LAST_FRAME_AND_HOLD &&
			body->mLoopCount > 0 && body->TrackExists("anim_idle"))
			PlayBodyReanim("anim_idle", REANIM_LOOP, 0, 30.0f);
		if (mLaunchCounter <= windup && body && body->TrackExists("anim_shooting"))
		{
			if (body->mLoopType != REANIM_PLAY_ONCE_FULL_LAST_FRAME_AND_HOLD)
				PlayBodyReanim("anim_shooting", REANIM_PLAY_ONCE_FULL_LAST_FRAME_AND_HOLD, 0, 30.0f);
			body->mAnimTime = (windup - std::max(0, mLaunchCounter)) * 0.3f / 51.0f;
		}
		if (--mLaunchCounter <= 0)
		{
			if (mBoard->mCoins.HasCapacity())
				TriggerProductionEvent(true);
			else
				mLaunchCounter = 1;
		}
		return;
	}

	mLaunchCounter--;
	if (mLaunchCounter <= PRODUCTION_FLASH_TICKS)
	{
		int aFlashCountdown = PvzpAnimateCurve(PRODUCTION_FLASH_TICKS, 0, mLaunchCounter, 0, PRODUCTION_FLASH_TICKS, PvzpCurves::CURVE_LINEAR);
		mEatenFlashCountdown = std::max(mEatenFlashCountdown, aFlashCountdown);
	}
	if (mLaunchCounter <= 0)
	{
		TriggerProductionEvent(true);
	}
}

void Plant::TriggerProductionEvent(bool theAllowSunCrit)
{
	LawnApp::CoopOperatorScope coopScope(*mApp, mCoopOperator);
	const bool aFixedCycle = mSeedType == SEED_PRIMAL_SUNFLOWER || mSeedType == SEED_MARIGOLD || mSeedType == SEED_TWINSUNFLOWER;
	mLaunchCounter = aFixedCycle ? mLaunchRate : RandRangeInt(mLaunchRate - 150, mLaunchRate);
	if (MakesSun() || mSeedType == SEED_MARIGOLD)
		mLaunchCounter = PlantInterval(mLaunchCounter, SunAuraPercent(), false);
	mApp->PlayFoley(FoleyType::FOLEY_SPAWN_SUN);

	int64_t aSunflowerProduced = 0;
	int64_t aSunshroomProduced = 0;
	int64_t aPrimalSunflowerProduced = 0;
	const auto* aCrits = theAllowSunCrit && MakesSun() && mApp->mPlayerInfo ? &mApp->mPlayerInfo->mPlantCriticalHits : nullptr;
	int aBonusSun = 0;
	bool aRolled = false;
	const auto aDropPlantSun = [&](CoinType theType, int theAmount, bool theCustomValue = false)
	{
		int aDropAmount = theAmount;
		if (aCrits && !aRolled)
		{
			aRolled = true;
			const int aBonus = ChosenBonus() + mApp->GetRelayPerks().CriticalRatePercent(mSeedType);
			mSunCritChargePercent = std::clamp(mSunCritChargePercent, 0, 99)
				+ ActiveGameConfig::Int("sun_crit.baseChargePercent", 10, 0, 100);
			if (aCrits->TrySunCrit(mSeedType, aBonus / 100.0,
				ActiveGameConfig::Int("sun_crit.missBonusBasisPoints", 200, 0, 10000), mSunCritMisses))
			{
				RecordCriticalRhythm();
				mSunCritChargePercent += ActiveGameConfig::Int("sun_crit.chargePercent", 40, 0, 100);
			}
			if (PlantCriticalHits::SpendSunCharge(mSunCritChargePercent))
			{
				const bool aPrimal = mSeedType == SEED_PRIMAL_SUNFLOWER;
				const int aMinUnits = ActiveGameConfig::Int(aPrimal ? "sun_crit.primalRewardMinUnits" : "sun_crit.rewardMinUnits", 1, 1, 40);
				const int aMaxUnits = std::max(aMinUnits, ActiveGameConfig::Int(
					aPrimal ? "sun_crit.primalRewardMaxUnits" : "sun_crit.rewardMaxUnits", aPrimal ? 1 : 2, aMinUnits, 40));
				aBonusSun = (aPrimal ? theAmount : 25) * RandRangeInt(aMinUnits, aMaxUnits);
				aDropAmount += aBonusSun;
			}
		}
		mBoard->AddCoin(mX, mY, theType, CoinMotion::COIN_MOTION_FROM_PLANT,
			theCustomValue || aDropAmount != theAmount ? aDropAmount : 0);
		return aDropAmount;
	};
	if (mApp->IsRelayScoreMode() && (mSeedType == SeedType::SEED_SUNSHROOM ||
		mSeedType == SEED_PRIMAL_SUNFLOWER || mSeedType == SeedType::SEED_SUNFLOWER ||
		mSeedType == SeedType::SEED_TWINSUNFLOWER))
	{
		return;
	}
	if (mSeedType == SeedType::SEED_SUNSHROOM)
	{
		const bool aMature = mState == PlantState::STATE_SUNSHROOM_BIG;
		const auto& aPerks = mApp->GetRelayPerks();
		const bool aColonyResonance = aMature && aPerks.HasEffect(RelayPerkEffect::SunShroomColonyResonance, mSeedType);
		const bool anInRelayRoom = mApp->IsRelayRoomMatch() && mApp->mRelay;
		const int ColonyProductionInterval = RelayPerkNumber("sun-shroom-colony-resonance", "dropsPerGift", 6, 1, 200);
		const bool aLocalColonyDrop = aColonyResonance && !anInRelayRoom && mSunProductionRoundCounter >= ColonyProductionInterval - 1;
		if (!mBoard->mCoins.HasCapacity(aLocalColonyDrop ? 2U : 1U))
		{
			mLaunchCounter = 1;
			return;
		}
		if (mState == PlantState::STATE_SUNSHROOM_SMALL)
		{
			aSunshroomProduced += aDropPlantSun(CoinType::COIN_SMALLSUN, 15);
		}
		else
		{
			// Mature bloom: a single sun coin carrying the configured value,
			// never split into multiple coins or production events.
			const int aMatureValue = ActiveStarEffects().matureSunValue;
			const int aBaseSunValue = aMatureValue > 0 ? aMatureValue : 25;
			const int aSunValue = aMature ? aPerks.MatureSunShroomYield(aBaseSunValue) : aBaseSunValue;
			aSunshroomProduced += aDropPlantSun(CoinType::COIN_SUN, aSunValue, true);
		}
		if (aColonyResonance && ++mSunProductionRoundCounter >= ColonyProductionInterval)
		{
			if (anInRelayRoom)
				mApp->mRelay->ShareColonySun();
			else
				mBoard->AddSunDrop(mX, mY, RelayClient::ColonySunAmount, COIN_SMALLSUN, COIN_MOTION_FROM_PLANT);
			mSunProductionRoundCounter = 0;
		}
	}
	else if (mSeedType == SEED_PRIMAL_SUNFLOWER)
	{
		const double chance = AttributeResolution::ResolveChance(0.0, ActiveStarEffects().giantSunChancePercent / 100.0);
		const int amount = chance > 0.0 && Sexy::Rand(10000) < chance * 10000.0
			? ActiveGameConfig::Int("primal_sunflower.giant_value", 75, 1, 9999)
			: ActiveGameConfig::Int("primal_sunflower.sun_value", 50, 1, 9999);
		aPrimalSunflowerProduced += aDropPlantSun(COIN_LARGESUN, amount, true);
	}
	else if (mSeedType == SeedType::SEED_SUNFLOWER)
	{
		const unsigned int aSunCount = mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BIG_TIME ? 2 : 1;
		if (!mBoard->mCoins.HasCapacity(aSunCount))
		{
			mLaunchCounter = 1;
			return;
		}
		mEatenFlashCountdown = std::max(mEatenFlashCountdown, PRODUCTION_FLASH_TICKS);
		aSunflowerProduced += aDropPlantSun(CoinType::COIN_SUN, 25);
	}
	else if (mSeedType == SeedType::SEED_TWINSUNFLOWER)
	{
		if (!mBoard->mCoins.HasCapacity(2))
		{
			mLaunchCounter = 1;
			return;
		}
		const int aLargeSunEvery = ActiveStarEffects().twinLargeSunEvery;
		const bool aLargeSun = aLargeSunEvery > 0 && ++mSunProductionRoundCounter >= aLargeSunEvery;
		if (aLargeSun)
			mSunProductionRoundCounter = 0;
		aDropPlantSun(CoinType::COIN_SUN, 25);
		aDropPlantSun(aLargeSun ? CoinType::COIN_LARGESUN : CoinType::COIN_SUN, aLargeSun ? 50 : 25);
		mApp->RecordPlantStat(mSeedType, PlantStarStat::SunProductionRounds, 1);
	}
	else if (mSeedType == SeedType::SEED_MARIGOLD)
	{
		if (!mBoard->mCoins.HasCapacity())
			return;
		const auto aStar = ActiveStarEffects();
		// Hex test boards skip every marigold coin; the optional star sun still drops.
		if (!mApp->IsAugmentTestLootBlocked())
		{
			const double aGoldChance = AttributeResolution::ResolveChance(
				GetPlantDefinition(mSeedType).mGoldCoinChancePercent / 100.0,
				aStar.marigoldGoldChanceBonusPercent / 100.0);
			const CoinType aCoin = Sexy::Rand(100) < aGoldChance * 100.0 ? CoinType::COIN_GOLD : CoinType::COIN_SILVER;
			mBoard->AddCoin(mX, mY, aCoin, CoinMotion::COIN_MOTION_COIN);
			mApp->RecordPlantStat(mSeedType, PlantStarStat::CoinsProduced, 1);
		}
		const double aSunChance = mApp->IsRelayScoreMode() ? 0.0 : AttributeResolution::ResolveChance(0.0, aStar.marigoldSunChancePercent / 100.0);
		if (aSunChance > 0.0 && Sexy::Rand(100) < aSunChance * 100.0)
			mBoard->AddSunDrop(mX, mY, MarigoldStars::BonusSunValue, CoinType::COIN_SUN, CoinMotion::COIN_MOTION_FROM_PLANT);
	}
	else if (mSeedType == SeedType::SEED_GRAVEBUSTER)
	{
		// Grave sun: a single coin carrying the configured value, one event.
		const int aGraveSunValue = mApp->IsRelayScoreMode() ? 0 : ActiveStarEffects().graveSunValue;
		if (aGraveSunValue > 0)
			mBoard->AddCoin(mX, mY, CoinType::COIN_SUN, CoinMotion::COIN_MOTION_FROM_PLANT, aGraveSunValue);
	}

	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BIG_TIME)
	{
		if (mSeedType == SeedType::SEED_SUNFLOWER)
		{
			aSunflowerProduced += aDropPlantSun(CoinType::COIN_SUN, 25);
		}
		else if (mSeedType == SeedType::SEED_MARIGOLD && mBoard->mCoins.HasCapacity() && !mApp->IsAugmentTestLootBlocked())
		{
			mBoard->AddCoin(mX, mY, CoinType::COIN_SILVER, CoinMotion::COIN_MOTION_COIN);
		}
	}

	if (aBonusSun > 0)
	{
		if (auto* aSpark = mApp->AddPvzpParticle(mX + mWidth * 0.5f, mY + mHeight * 0.5f,
			mRenderOrder + 1, ParticleEffect::PARTICLE_STARBURST))
		{
			aSpark->OverrideScale(nullptr, 0.3f);
		}
	}

	if (aSunflowerProduced > 0)
	{
		mApp->RecordPlantStat(SeedType::SEED_SUNFLOWER, PlantStarStat::SunProduced, aSunflowerProduced);
	}
	if (aPrimalSunflowerProduced > 0)
	{
		mApp->RecordPlantStat(SeedType::SEED_PRIMAL_SUNFLOWER, PlantStarStat::SunProduced, aPrimalSunflowerProduced);
	}
	if (aSunshroomProduced > 0)
	{
		mApp->RecordPlantStat(SeedType::SEED_SUNSHROOM, PlantStarStat::SunProduced, aSunshroomProduced);
	}
	if (aBonusSun > 0 && aCrits->OnSunCrit)
		aCrits->OnSunCrit(*this, aBonusSun);
}

void Plant::UpdateSunShroom()
{
	Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
	if (mState == PlantState::STATE_SUNSHROOM_SMALL)
	{
		if (mStateCountdown == 0)
		{
			PlayBodyReanim("anim_grow", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 10, 12.0f);
			mState = PlantState::STATE_SUNSHROOM_GROWING;
			mApp->PlayFoley(FoleyType::FOLEY_PLANTGROW);
		}

		UpdateProductionPlant();
	}
	else if (mState == PlantState::STATE_SUNSHROOM_GROWING)
	{
		if (aBodyReanim->mLoopCount > 0)
		{
			PlayBodyReanim("anim_bigidle", ReanimLoopType::REANIM_LOOP, 10, RandRangeFloat(12.0f, 15.0f));
			mState = PlantState::STATE_SUNSHROOM_BIG;
			mSunProductionRoundCounter = 0;
			// Mature bloom: one full standard production event at the big-form
			// value on growth completion, then reset the natural countdown to
			// the full final interval so the regular cycle cannot double-burst.
			if (ActiveStarEffects().matureSunValue > 0)
			{
				TriggerProductionEvent(false);
				mLaunchCounter = PlantInterval(mLaunchRate, SunAuraPercent(), false);
			}
		}
	}
	else
	{
		UpdateProductionPlant();
	}
}

void Plant::UpdateGraveBuster()
{
	GridItem* aLiveGrave = mBoard ? mBoard->GetGraveStoneAt(mPlantCol, mRow) : nullptr;
	if (!aLiveGrave || aLiveGrave->mDead)
	{
		if (mApp && gParticleDefArray)
			mApp->AddPvzpParticle(mX + 40, mY + 80, mRenderOrder + 4, ParticleEffect::PARTICLE_GRAVE_BUSTER_DIE);
		Die();
		return;
	}

	if (mState == PlantState::STATE_GRAVEBUSTER_LANDING)
	{
		if (mApp->ReanimationGet(mBodyReanimID)->mLoopCount > 0)
		{
			PlayBodyReanim("anim_idle", ReanimLoopType::REANIM_LOOP, 10, 12.0f);
			// Eating speed shares the chew/attack-speed additive pool (same as
			// chomper); keep the resolved duration for the sink animation map.
			mStateCountdown = PlantInterval(400, ImitaterBoostPercent(), false);
			mGraveBusterDuration = mStateCountdown;
			mState = PlantState::STATE_GRAVEBUSTER_EATING;
			AddAttachedParticle(mX + 40, mY + 40, mRenderOrder + 4, ParticleEffect::PARTICLE_GRAVE_BUSTER);
		}
	}
	else if (mState == PlantState::STATE_GRAVEBUSTER_EATING && mStateCountdown == 0)
	{
		GridItem* aGraveStone = mBoard->GetGraveStoneAt(mPlantCol, mRow);
		const bool aWasDestructibleGrave = aGraveStone && aGraveStone->IsDestructibleGraveStone();
		if (aGraveStone)
		{
			aGraveStone->GridItemDie();
			mBoard->mGravesCleared++;
			// Only natural completion counts; being eaten, removed or shovelled
			// mid-eat never reaches this branch.
			if (!mApp->IsIZombieLevel())
				mApp->RecordPlantStat(mSeedType, PlantStarStat::GravesEaten, 1);
			// Grave sun: one full standard production event before self-removal (blocked in Score Mode).
			if (ActiveStarEffects().graveSunValue > 0 && !mBoard->IsRelayScoreMode())
				TriggerProductionEvent(false);
		}

		if (mApp && gParticleDefArray)
			mApp->AddPvzpParticle(mX + 40, mY + 80, mRenderOrder + 4, ParticleEffect::PARTICLE_GRAVE_BUSTER_DIE);
		// Die() directly: never route through BreakArmor, so natural completion
		// cannot fire OnArmorBroken hexes.
		Die();
		if (aGraveStone && !aWasDestructibleGrave)
			mBoard->DropLootPiece(mX + 40, mY, 12);
		if (aGraveStone && mApp->GetRelayPerks().HasEffect(RelayPerkEffect::GraveBusterBoneConversion, mSeedType))
		{
			std::vector<SeedType> aCandidates;
			for (int aSeed = SEED_PEASHOOTER; aSeed < SEED_IMITATER; ++aSeed)
			{
				const auto aType = static_cast<SeedType>(aSeed);
				if (mBoard->CanPlantAt(mPlantCol, mRow, aType) == PLANTING_OK)
					aCandidates.push_back(aType);
			}
			if (!aCandidates.empty() && mBoard->mPlants.HasCapacity())
			{
				const SeedType aReward = aCandidates[Sexy::Rand(static_cast<int>(aCandidates.size()))];
				PreloadPlantResources(aReward);
				mBoard->AddPlant(mPlantCol, mRow, aReward, SEED_NONE);
			}
		}
	}
}

void Plant::PlayBodyReanim(const char* theTrackName, ReanimLoopType theLoopType, int theBlendTime, float theAnimRate)
{
	Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);

	if (theBlendTime > 0)
		aBodyReanim->StartBlend(theBlendTime);
	if (theAnimRate > 0.0f)
		aBodyReanim->mAnimRate = theAnimRate;

	aBodyReanim->mLoopType = theLoopType;
	aBodyReanim->mLoopCount = 0;
	aBodyReanim->SetFramesForLayer(theTrackName);
	if (mBoard && RelaySyncV2::IsSyncV2CaptureActive())
		RelaySyncV2::TapPlantAnimRestart(*mBoard, static_cast<uint32_t>(mBoard->mPlants.DataArrayGetID(this)));
}

namespace
{
bool IcebergTarget(Zombie* z, bool areaEffect = false)
{
	// Moving blind-box shells are ground enemies. Dropped vases are stationary props.
	return z && !z->mDead && !z->IsDeadOrDying() && !z->mMindControlled && !z->IsVaseDropTarget() &&
		z->mZombiePhase != ZombiePhase::PHASE_JACK_IN_THE_BOX_POPPING &&
		z->mHasHead && !z->IsFlying() && (areaEffect || !z->IsSandstormFlying()) &&
		z->EffectedByDamage(1U << DAMAGES_GROUND);
}
}

// 1 = same tile, 2 = adjacent tile. Use logical hit boxes, including on slopes.
int Plant::IcebergZone(Zombie& target) const
{
	const auto r = target.GetZombieRect();
	if (target.mZombieType == ZOMBIE_BOSS)
	{
		// Test tiles against the lowered head, never the boss's anchor row.
		auto overlaps = [&](int col, int row) {
			const int x = mBoard->GridToPixelX(col, row), y = mBoard->GridToPixelY(col, row);
			return r.mX < x + mWidth && r.mX + r.mWidth > x && r.mY < y + mHeight && r.mY + r.mHeight > y;
		};
		if (overlaps(mPlantCol, mRow)) return 1;
		const int lastRow = mBoard->StageHas6Rows() ? 5 : 4;
		for (int row = std::max(0, mRow - 1); row <= std::min(lastRow, mRow + 1); ++row)
			for (int col = std::max(0, mPlantCol - 1); col <= std::min(MAX_GRID_SIZE_X - 1, mPlantCol + 1); ++col)
				if (overlaps(col, row)) return 2;
		return 0;
	}
	if (target.mRow == mRow && r.mX < mX + mWidth && r.mX + r.mWidth > mX) return 1;
	if (std::abs(target.mRow - mRow) > 1) return 0;
	const int radius = ActiveGameConfig::Int("iceberg_lettuce.radius_px", 90, 1, 800);
	const int center = mX + mWidth / 2;
	const int x = r.mX + r.mWidth / 2;
	return std::abs(x - center) <= radius ? 2 : 0;
}

bool Plant::TriggerIceberg(Zombie* target)
{
	if (mSeedType != SEED_ICEBERG_LETTUCE || mDead || mSquished || !IsInPlay()) return false;
	if (mState == STATE_ICEBERG_WINDUP || mState == STATE_ICEBERG_RELEASE) return true;
	if (!IcebergTarget(target)) return false;
	const int zone = IcebergZone(*target);
	if (zone != 1 && !(zone == 2 && target->mZombieType == ZOMBIE_BOSS && ActiveStarEffects().icebergOuterPercent > 0))
		return false;

	mState = STATE_ICEBERG_WINDUP;
	mIcebergHit = false;
	const int fps = ActiveGameConfig::Int("iceberg_lettuce.windup_fps", 48, 1, 100);
	const int burst = ActiveGameConfig::Int("iceberg_lettuce.burst_frame", 17, 1, 43);
	mStateCountdown = (100 * burst + fps - 1) / fps;
	if (auto* body = mApp->ReanimationTryToGet(mBodyReanimID); body && body->TrackExists("anim_shooting"))
		PlayBodyReanim("anim_shooting", REANIM_PLAY_ONCE_FULL_LAST_FRAME_AND_HOLD, 0,
			100.0f * burst / mStateCountdown);
	return true;
}

void Plant::BonkHit(Zombie& target, bool upper, bool area)
{
	const auto id = static_cast<PlantID>(mBoard->mPlants.DataArrayGetID(this));
	const bool vase = target.IsVaseDropTarget() || target.mIsBlindBox;
	if (area)
		// A delayed kill from this flurry must not cash in an earlier punch.
		std::erase_if(target.mBonkAssists, [id](const auto& mark) { return mark.plant == id; });
	else if (!vase)
	{
		auto& marks = target.mBonkAssists;
		auto it = std::ranges::find(marks, id, &Zombie::BonkAssist::plant);
		const int ticks = ActiveGameConfig::Int("bonkchoy.assist_ticks", 300, 1, 60000);
		if (it == marks.end()) marks.push_back({id, ticks});
		else it->ticks = ticks;
	}

	const auto element = mApp->GetRelayPerks().FamilyElement(mSeedType);
	unsigned flags = (1U << DAMAGE_PLANT_ATTACK) | (1U << DAMAGE_CAN_PLANT_CRIT);
	if (area) flags |= (1U << DAMAGE_BYPASSES_SHIELD) | (1U << DAMAGE_AREA_OR_PIERCING);
	flags = element.DamageFlags(flags);
	const int base = area ? ActiveGameConfig::Int("bonkchoy.ult_damage", 65, 1, 100000)
		: ActiveGameConfig::Int("bonkchoy.damage", 15, 1, 100000);
	const bool finisher = upper && target.BonkUppercutReady();
	const bool heavy = finisher && (!target.CanLoseBodyParts() || target.ResistsInstantKill());
	const double multiplier = heavy ? ActiveGameConfig::Int("bonkchoy.heavy_percent", 250, 100, 1000) / 100.0 : 1.0;
	int damage = ResolveDamage(base, multiplier, &target, flags);
	// Let normal body damage trigger the native head loss, execute and damage caps.
	if (finisher && !heavy)
		damage = std::max(damage, target.mBodyHealth - std::max(1, target.mBodyMaxHealth / 3 - 1));
	const int owner = mApp->mPlantCombatOwner > 0 ? mApp->mPlantCombatOwner : mBoard->LocalPlantOwnerId();
	const double ratio = area ? ActiveGameConfig::Number("bonkchoy.ult_element_ratio", 0.25, 0, 1) : 1.0;
	const bool hadHead = target.mHasHead;
	target.TakeDamage(damage, flags, mSeedType, element.Tag(), owner, 0,
		element.type == ElementType::Ice ? element.buildupPercent : 0, mStarLevelOverride, element.buildupPercent,
		false, static_cast<int>(id), 0, false, nullptr, nullptr, ZOMBIEID_NULL, 0, ratio);
	if (!vase && hadHead && !target.mHasHead && !target.IsDeadOrDying() && target.mBodyHealth > 0)
	{
		target.mBonkOwner = owner;
		target.mBonkOperator = mCoopOperator;
		if (finisher && !heavy)
			target.mBonkBleed = ActiveGameConfig::Int("bonkchoy.bleed_ticks", 50, 1, 6000);
	}
}

namespace
{
struct BonkReach
{
	int back, front;

	// Distances from the plant center to the edges of the horizontal hit box.
	bool overlaps(int center, const Rect& target) const
	{
		return target.mWidth > 0 && target.mX < center + front && target.mX + target.mWidth > center - back;
	}

	static BonkReach punch()
	{
		// Plain zombie left edges at first bite are +106 and +126 for the two nuts.
		return {ActiveGameConfig::Int("bonkchoy.back_range_px", 100, 1, 800),
			ActiveGameConfig::Int("bonkchoy.range_px", 116, 1, 800)};
	}

	static BonkReach trigger()
	{
		return {ActiveGameConfig::Int("bonkchoy.ult_range_px", 56, 1, 800),
			ActiveGameConfig::Int("bonkchoy.ult_front_range_px", 116, 1, 800)};
	}

	static BonkReach flurry()
	{
		return {ActiveGameConfig::Int("bonkchoy.ult_area_back_px", 120, 1, 800),
			ActiveGameConfig::Int("bonkchoy.ult_area_front_px", 150, 1, 800)};
	}
};
}

bool Plant::IsSnapdragonBurstReady() const
{
	auto* self = const_cast<Plant*>(this);
	if (mSeedType != SEED_SNAPDRAGON || !self->IsOnBoard() || !self->IsInPlay() || mDead || mPlantHealth <= 0)
		return false;
	const auto star = ActiveStarEffects();
	if (star.snapdragonHitsPerBurst <= 0)
		return false;
	const auto plantId = static_cast<PlantID>(mBoard->mPlants.DataArrayGetID(const_cast<Plant*>(this)));
	const auto* state = SnapdragonSideTable::TryGet(mBoard, plantId);
	return state && SnapdragonRules::IsBurstReady(true, state->burstHitCounter, star.snapdragonHitsPerBurst);
}

void Plant::UpdateSnapdragon()
{
	if (!IsOnBoard() || !IsInPlay() || mPlantHealth <= 0 || mOnBungeeState != NOT_ON_BUNGEE)
		return;
	if (mLaunchCounter > 0)
		--mLaunchCounter;

	const auto plantId = static_cast<PlantID>(mBoard->mPlants.DataArrayGetID(this));
	auto& st = SnapdragonSideTable::GetOrCreate(mBoard, plantId);
	auto* body = mApp->ReanimationTryToGet(mBodyReanimID);
	const auto playAnim = [this, body](bool attack, int duration = 0) {
		const char* track = attack ? "anim_shooting" : "anim_idle";
		if (body && body->TrackExists(track))
			PlayBodyReanim(track, attack ? REANIM_PLAY_ONCE_FULL_LAST_FRAME_AND_HOLD : REANIM_LOOP,
				0, attack ? (100.0f * SnapdragonRules::AttackFrames / std::max(1, duration)) : 30.0f);
	};

	const auto star = ActiveStarEffects();
	const bool hasStar3 = star.snapdragonHitsPerBurst > 0;
	const int baseCols = ActiveGameConfig::SnapdragonRangeColsForward();
	const int burstCols = star.snapdragonBurstRangeCols > 0
		? star.snapdragonBurstRangeCols
		: ActiveGameConfig::SnapdragonStar3BurstRangeColsForward();
	const int rowsHalf = ActiveGameConfig::SnapdragonRangeRowsHalf();
	const int maxRow = mBoard->StageHas6Rows() ? 5 : 4;
	const int topRow = std::max(0, mRow - rowsHalf);
	const int botRow = std::min(maxRow, mRow + rowsHalf);
	const int bandTopY = mBoard->GridToPixelY(mPlantCol, topRow);
	const int bandBottomY = mBoard->GridToPixelY(mPlantCol, botRow) + (mBoard->StageHas6Rows() ? 85 : 100);

	const auto eligibleZombie = [&](Zombie& z) {
		if (z.IsDeadOrDying() || z.mBodyHealth <= 0 || z.mMindControlled || z.mBlowingAway ||
			z.mZombieFade >= 0 || !z.IsOnBoard() ||
			(mApp->mRelay && mApp->mRelay->IsTransferring(mBoard->ZombieGetID(&z))))
			return false;
		if (z.IsVaseDropTarget())
			return true;
		if (!z.mVisible || !z.mHasHead || z.IsFlying() ||
			z.mZombiePhase == PHASE_BALLOON_POPPING ||
			z.mZombiePhase == PHASE_JACK_IN_THE_BOX_POPPING ||
			(z.mZombieType == ZOMBIE_BUNGEE && z.mZombiePhase != PHASE_BUNGEE_AT_BOTTOM))
			return false;
		return z.EffectedByDamage(1u << DAMAGES_GROUND) && !z.IsTangleKelpTarget();
	};

	const auto inRange = [&](int cols, int targetRow, const Rect& r, bool isBoss) {
		return SnapdragonRules::RectOverlapsForwardRange(
			mX, mRow, cols, rowsHalf, targetRow, r.mX, r.mWidth,
			isBoss, r.mY, r.mHeight, bandTopY, bandBottomY);
	};

	if (st.attackDuration > 0)
	{
		const float prevPhase = static_cast<float>(st.attackElapsed) / static_cast<float>(st.attackDuration);
		const float curPhase = static_cast<float>(st.attackElapsed + 1) / static_cast<float>(st.attackDuration);
		const bool fireNow = !st.attackFired && SnapdragonRules::IsHitKeyframeCrossed(prevPhase, curPhase);
		++st.attackElapsed;

		if (fireNow)
		{
			st.attackFired = true;
			// Targets and the firing plant can move during windup. Resolve the shot before FX or damage.
			if (st.attackIsBurst)
			{
				st.attackIsBurst = false;
				for (Zombie* z : mBoard->mZombies)
				{
					if (z && eligibleZombie(*z) && !z->IsVaseDropTarget() &&
						inRange(burstCols, z->mRow, z->GetZombieRect(), z->mZombieType == ZOMBIE_BOSS))
					{
						st.attackIsBurst = true;
						break;
					}
				}
			}
			const bool firedBurst = st.attackIsBurst;
			const int cols = firedBurst ? burstCols : baseCols;

			mApp->PlayExtensionAudio(firedBurst ? ExtensionAudio::Slot::SnapdragonBurst : ExtensionAudio::Slot::SnapdragonFire);

			const auto visualPlan = SnapdragonRules::ComputeBreathVisualPlan(
				mPlantCol, mRow, maxRow + 1, cols, rowsHalf);
			bool centerRowOnly = false;
			if (mApp->mClientSettings.mReduceHighWaveEffects && !firedBurst &&
				mApp->mEffectSystem && mApp->mEffectSystem->mReanimationHolder)
			{
				int activeFlames = 0;
				for (const Reanimation* anim : mApp->mEffectSystem->mReanimationHolder->mReanimations)
				{
					if (anim && !anim->mDead &&
						(anim->mReanimationType == REANIM_SNAPDRAGON_FIRE ||
						 anim->mReanimationType == REANIM_SNAPDRAGON_BURST))
					{
						if (++activeFlames >= 24)
						{
							centerRowOnly = true;
							break;
						}
					}
				}
			}

			const ReanimationType fxType = firedBurst ? REANIM_SNAPDRAGON_BURST : REANIM_SNAPDRAGON_FIRE;
			const float tileCenterY = mBoard->StageHas6Rows() ? 42.0f : 48.0f;
			const float fxX = static_cast<float>(mX) + 40.0f;
			for (int ri = 0; ri < visualPlan.rowCount; ++ri)
			{
				const auto& rowSpawn = visualPlan.rows[ri];
				if (centerRowOnly && rowSpawn.targetRow != mRow)
					continue;
				const float fxY = static_cast<float>(mBoard->GridToPixelY(visualPlan.minCol, rowSpawn.targetRow)) + tileCenterY;
				if (Reanimation* vfx = mApp->AddReanimation(fxX, fxY,
					Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_PARTICLE, rowSpawn.targetRow, 10), fxType))
				{
					vfx->mLoopType = ReanimLoopType::REANIM_PLAY_ONCE_FULL_LAST_FRAME;
					vfx->mAnimRate = 24.0f;
					vfx->mAnimTime = rowSpawn.initialPhase;
					vfx->OverrideScale(visualPlan.scaleX, visualPlan.scaleY);
					vfx->mColorOverride = Color::White;
					vfx->mEnableExtraAdditiveDraw = false;
				}
			}

			const int baseDmg = ActiveGameConfig::SnapdragonBaseDamage();
			const double burstDmgMult = firedBurst
				? (star.snapdragonBurstDamagePercent > 0
					? star.snapdragonBurstDamagePercent / 100.0
					: ActiveGameConfig::SnapdragonStar3BurstDamageMultiplier())
				: 1.0;

			// Ground Armor Rule 2: settle existing ground armor strictly BEFORE zombies
			// to prevent same-frame evaporation of armor newly dropped by zombies killed on this tick.
			std::vector<GridItem*> armorTargets;
			for (GridItem* aItem : mBoard->mGridItems)
			{
				if (!aItem || !aItem->IsDestructibleObstacleActive())
					continue;
				const Rect r = mBoard->GetDestructibleGridItemRect(aItem);
				if (inRange(cols, aItem->mGridY, r, false))
					armorTargets.push_back(aItem);
			}
			if (!armorTargets.empty())
			{
				const unsigned int armorFlags = SnapdragonRules::GroundArmorHitFlags();
				const int armorDmg = ResolveDamage(baseDmg, burstDmgMult, nullptr, armorFlags, 0);
				for (GridItem* aItem : armorTargets)
				{
					if (aItem && aItem->IsDestructibleObstacleActive())
						mBoard->DamageDestructibleGridItem(aItem, armorDmg, armorFlags, DamageTag::Fire, true, true);
				}
			}

			std::vector<Zombie*> zombieTargets;
			for (Zombie* z : mBoard->mZombies)
			{
				if (!z || !eligibleZombie(*z))
					continue;
				const Rect r = z->GetZombieRect();
				if (inRange(cols, z->mRow, r, z->mZombieType == ZOMBIE_BOSS))
					zombieTargets.push_back(z);
			}

			const int owner = mApp->mPlantCombatOwner > 0 ? mApp->mPlantCombatOwner : mBoard->LocalPlantOwnerId();
			const double burstBurnMult = star.snapdragonBurstBurnPercent > 0
				? star.snapdragonBurstBurnPercent / 100.0
				: ActiveGameConfig::SnapdragonStar3BurstBurnBuildupMultiplier();
			const auto burn = SnapdragonRules::ComputeBurnBuildup(
				ActiveGameConfig::SnapdragonBurnBuildupPercent(),
				star.snapdragonBurnBuildupBonus, firedBurst, burstBurnMult);
			const unsigned int zombieFlags = SnapdragonRules::ZombieHitFlags();
			bool hitValidLivingZombie = false;

			for (Zombie* z : zombieTargets)
			{
				if (mDead)
					return;
				if (!z || !eligibleZombie(*z))
					continue;
				const bool isVase = z->IsVaseDropTarget();
				const bool elemActive = SnapdragonRules::HasActiveElementalState(
					isVase,
					z->mElement.IsActive(ElementType::Fire),
					z->mElement.IsActive(ElementType::Poison),
					z->mElementReactions.mShockedVulnTimer,
					z->mElementReactions.mShockParalyzeTimer);
				const int extraAdditivePercent = elemActive ? star.snapdragonElemTargetDamagePercent : 0;
				const int dmg = ResolveDamage(baseDmg, burstDmgMult, z, zombieFlags, extraAdditivePercent);
				z->TakeDamage(dmg, zombieFlags, mSeedType, isVase ? DamageTag::Normal : DamageTag::Fire,
					owner, 0, 0, mStarLevelOverride, isVase ? 0 : burn.basePercent, false,
					static_cast<int>(plantId), 0, false, nullptr, nullptr, ZombieID::ZOMBIEID_NULL, 0,
					isVase ? 1.0 : burn.ratio);
				if (mDead)
					return;
				if (!isVase)
					hitValidLivingZombie = true;
			}

			auto* stAfter = SnapdragonSideTable::TryGet(mBoard, plantId);
			if (!stAfter)
				return;
			SnapdragonRules::UpdateBurstCounterAfterHit(
				stAfter->burstHitCounter, hasStar3, star.snapdragonHitsPerBurst, firedBurst, hitValidLivingZombie);
		}

		auto* stAfter = SnapdragonSideTable::TryGet(mBoard, plantId);
		if (!stAfter)
			return;
		if (stAfter->attackElapsed >= stAfter->attackDuration)
		{
			stAfter->attackDuration = 0;
			stAfter->attackElapsed = 0;
			stAfter->attackFired = false;
			stAfter->attackIsBurst = false;
			playAnim(false);
		}
		return;
	}

	if (mLaunchCounter > 0)
		return;

	const bool burstReady = SnapdragonRules::IsBurstReady(hasStar3, st.burstHitCounter, star.snapdragonHitsPerBurst);
	bool hasLivingZombieInBurstRange = false;
	bool hasAnyTargetInNormalRange = false;
	for (Zombie* z : mBoard->mZombies)
	{
		if (!z || !eligibleZombie(*z))
			continue;
		const Rect r = z->GetZombieRect();
		const bool isBoss = z->mZombieType == ZOMBIE_BOSS;
		if (!z->IsVaseDropTarget() && burstReady && inRange(burstCols, z->mRow, r, isBoss))
			hasLivingZombieInBurstRange = true;
		if (inRange(baseCols, z->mRow, r, isBoss))
			hasAnyTargetInNormalRange = true;
	}

	bool hasGroundArmorInNormalRange = false;
	if (!hasLivingZombieInBurstRange && !hasAnyTargetInNormalRange && !mBoard->IsRelayScorePrep())
	{
		for (GridItem* aItem : mBoard->mGridItems)
		{
			if (!aItem || !aItem->IsDestructibleObstacleActive())
				continue;
			const Rect r = mBoard->GetDestructibleGridItemRect(aItem);
			if (inRange(baseCols, aItem->mGridY, r, false))
			{
				hasGroundArmorInNormalRange = true;
				break;
			}
		}
	}

	const bool wantBurst = SnapdragonRules::ResolveShotType(burstReady, hasLivingZombieInBurstRange);
	if (!wantBurst && !hasAnyTargetInNormalRange && !hasGroundArmorInNormalRange)
		return;

	mLaunchRate = ActiveGameConfig::SnapdragonAttackIntervalTicks();
	mLaunchCounter = PlantInterval(mLaunchRate, RateAuraPercent());
	st.attackDuration = std::clamp(std::min(137, mLaunchCounter), 35, 137);
	st.attackElapsed = 0;
	st.attackFired = false;
	st.attackIsBurst = wantBurst;
	playAnim(true, st.attackDuration);
}

void Plant::UpdateLightningReed()
{
	if (!IsOnBoard() || !IsInPlay() || mPlantHealth <= 0 || mOnBungeeState != NOT_ON_BUNGEE) return;
	if (mLaunchCounter > 0) --mLaunchCounter;
	auto* body = mApp->ReanimationTryToGet(mBodyReanimID);
	const auto play = [&](bool fire) {
		const char* track = fire ? "anim_shooting" : "anim_idle";
		if (body && body->TrackExists(track))
			PlayBodyReanim(track, fire ? REANIM_PLAY_ONCE_FULL_LAST_FRAME_AND_HOLD : REANIM_LOOP,
				0, fire ? 3000.0f / mReedDuration : 30.0f);
	};

	// UpdateReanim advances once after abilities. Both clocks pause on a moving cart.
	bool release = false;
	if (mReedDuration)
	{
		release = body && body->TrackExists("anim_shooting") && body->mFrameCount == 30
			? Reed::Release(body->mLastFrameTime, body->mAnimTime)
			: Reed::Release(float(mReedElapsed) / mReedDuration, float(mReedElapsed + 1) / mReedDuration);
		if (++mReedElapsed >= mReedDuration)
		{
			mReedDuration = mReedElapsed = 0;
			play(false);
		}
		else if (!release) return;
	}
	if (!release && mLaunchCounter > 0) return;

	const int x = mX + 40, y = mY + 40;
	const int back = ActiveGameConfig::Int("lightning_reed.back_range_px", 60, 0, 800);
	const int front = ActiveGameConfig::Int("lightning_reed.range_px", 360, 0, 800);
	struct Target { Zombie* z; unsigned id; float x, y; };
	const auto eligible = [&](Zombie& z, bool primary) {
		if (z.IsDeadOrDying() || z.mBodyHealth <= 0 || z.mMindControlled || z.mBlowingAway ||
			z.mZombieFade >= 0 || !Reed::VisibleTarget(z.IsVaseDropTarget(), z.mVisible, z.mHasHead) || !z.IsOnBoard() ||
			(mApp->mRelay && mApp->mRelay->IsTransferring(mBoard->ZombieGetID(&z)))) return false;
		if (z.IsVaseDropTarget()) return true;
		if (z.mZombiePhase == PHASE_BALLOON_POPPING || z.mZombiePhase == PHASE_JACK_IN_THE_BOX_POPPING ||
			(z.mZombieType == ZOMBIE_BUNGEE && z.mZombiePhase != PHASE_BUNGEE_AT_BOTTOM) ||
			!Reed::CanHitAir(primary, z.IsFlying())) return false;
		return z.EffectedByDamage((1u << DAMAGES_GROUND) | (1u << DAMAGES_FLYING)) && !z.IsTangleKelpTarget();
	};

	// Vase proxies share the zombie DataArray, including the generation bits in their IDs.
	std::vector<unsigned> hit;
	const auto nearest = [&](float fromX, float fromY, int radius) {
		const bool primary = hit.empty();
		Target best{};
		decltype(Reed::Rank(false, false, 0, 0, 0)) rank{};
		for (Zombie* z : mBoard->mZombies)
		{
			if (primary && (z->mRow < mRow - 1 || z->mRow > mRow + 1)) continue;
			const auto id = static_cast<unsigned>(mBoard->ZombieGetID(z));
			if (std::ranges::find(hit, id) != hit.end() || !eligible(*z, primary)) continue;
			const Rect r = z->GetZombieRect();
			const float cx = r.mX + r.mWidth * .5f, cy = r.mY + r.mHeight * .5f;
			const float dx = cx - fromX, dy = cy - fromY, d = dx * dx + dy * dy;
			if (primary ? !Reed::InWindow(mRow, x, z->mRow, r.mX, r.mWidth, back, front) : !Reed::InRadius(d, radius)) continue;
			const auto key = Reed::Rank(primary, !z->IsVaseDropTarget() && (z->mInPool || z->CountAliveMetalArmor()), d, r.mX, id);
			if (!best.z || key < rank)
			{
				rank = key;
				best = {z, id, cx, cy};
			}
		}
		return best;
	};

	Target target = nearest(float(x), float(y), 0);
	if (!target.z)
	{
		if (mBoard->IsRelayScorePrep())
			return;
		struct ArmorTarget { GridItem* item; unsigned id; float x, y; };
		std::vector<unsigned> hitArmors;
		const auto nearestArmor = [&](float fromX, float fromY, int radius) {
			const bool primary = hitArmors.empty();
			ArmorTarget best{};
			decltype(Reed::Rank(false, false, 0, 0, 0)) rank{};
			for (GridItem* aItem : mBoard->mGridItems)
			{
				if (!aItem || !aItem->IsDestructibleObstacleActive()) continue;
				const auto id = static_cast<unsigned>(mBoard->mGridItems.DataArrayGetID(aItem));
				if (std::ranges::find(hitArmors, id) != hitArmors.end()) continue;
				const Rect r = mBoard->GetDestructibleGridItemRect(aItem);
				const float cx = r.mX + r.mWidth * .5f, cy = r.mY + r.mHeight * .5f;
				const float dx = cx - fromX, dy = cy - fromY, d = dx * dx + dy * dy;
				if (primary ? !Reed::InWindow(mRow, x, aItem->mGridY, r.mX, r.mWidth, back, front) : !Reed::InRadius(d, radius)) continue;
				const bool isMetal = aItem->IsGroundArmorActive() && aItem->HasGroundArmorMetal();
				const auto key = Reed::Rank(primary, isMetal, d, r.mX, id);
				if (!best.item || key < rank)
				{
					rank = key;
					best = {aItem, id, cx, cy};
				}
			}
			return best;
		};
		ArmorTarget armorTarget = nearestArmor(float(x), float(y), 0);
		if (!armorTarget.item) return;
		if (!release)
		{
			mLaunchRate = ActiveGameConfig::Int("lightning_reed.interval_ticks", 140, 12, 60000);
			mLaunchCounter = PlantInterval(mLaunchRate, RateAuraPercent());
			mReedDuration = std::min(100, mLaunchCounter);
			mReedElapsed = 0;
			play(true);
			return;
		}
		const auto star = ActiveStarEffects();
		mApp->PlayExtensionAudio(ExtensionAudio::Slot::ReedShot);
		const int limit = Reed::HitLimit(ActiveGameConfig::Int("lightning_reed.bounces", 3, 0, 20), star.reedBounces);
		const int radius = ActiveGameConfig::Int("lightning_reed.radius_px", 140, 1, 1000);
		const int direct = ActiveGameConfig::Int("lightning_reed.damage", 12, 1, 100000);
		const int chain = ActiveGameConfig::Int("lightning_reed.chain_damage", 10, 1, 100000);
		constexpr unsigned aArmorFlags = (1u << DAMAGE_PLANT_ATTACK) | (1u << DAMAGE_BYPASSES_SHIELD) | (1u << DAMAGE_ELECTRIC_ARC);
		const int chainId = mBoard->BeginReedChain();
		float fromX = float(x), fromY = float(mY + 12);
		for (int hop = 0; armorTarget.item && hop < limit; ++hop)
		{
			hitArmors.push_back(armorTarget.id);
			mBoard->AddLightningArcVfx(fromX, fromY, armorTarget.x, armorTarget.y,
				Color(hop ? 50 : 48, 245, 165), 20, chainId);
			fromX = armorTarget.x;
			fromY = armorTarget.y;
			const int aDamage = ResolveDamage(hop ? chain : direct, 1.0, nullptr, aArmorFlags, 0);
			mBoard->DamageDestructibleGridItem(armorTarget.item, aDamage, aArmorFlags, DamageTag::Normal, true, false);
			if (hop + 1 < limit) armorTarget = nearestArmor(fromX, fromY, radius);
		}
		return;
	}
	if (!release)
	{
		mLaunchRate = ActiveGameConfig::Int("lightning_reed.interval_ticks", 140, 12, 60000);
		mLaunchCounter = PlantInterval(mLaunchRate, RateAuraPercent());
		mReedDuration = std::min(100, mLaunchCounter);
		mReedElapsed = 0;
		play(true);
		return;
	}

	const auto star = ActiveStarEffects();
	const bool thunder = Reed::Advance(mReedShotCounter, star.reedEvery);
	const bool burst = Reed::Burst(thunder, target.z->IsVaseDropTarget(), target.z->mElementReactions.mShockedVulnTimer);
	const int owner = mApp->mPlantCombatOwner > 0 ? mApp->mPlantCombatOwner : mBoard->LocalPlantOwnerId();
	const int plantId = static_cast<int>(mBoard->mPlants.DataArrayGetID(this));
	const auto strike = [&](Zombie& z, int base, int shock, bool blast) {
		const bool vase = z.IsVaseDropTarget();
		const int bonus = vase ? 0 : Reed::Bonus(z.mElementReactions.mShockedVulnTimer > 0,
			z.CountAliveMetalArmor() > 0, star.reedBonusPercent);
		const unsigned flags = Reed::Flags(blast);
		const int damage = ResolveDamage(base, 1.0, &z, flags, bonus);
		z.TakeDamage(damage, flags, mSeedType, blast || vase ? DamageTag::Normal : DamageTag::Shock,
			owner, 0, 0, mStarLevelOverride, Reed::Buildup(vase, blast, shock), false, plantId);
	};
	mApp->PlayExtensionAudio(thunder ? ExtensionAudio::Slot::ReedThunder : ExtensionAudio::Slot::ReedShot);
	const int limit = Reed::HitLimit(ActiveGameConfig::Int("lightning_reed.bounces", 3, 0, 20), star.reedBounces);
	const int radius = thunder ? star.reedRadiusPx : ActiveGameConfig::Int("lightning_reed.radius_px", 140, 1, 1000);
	const int direct = ActiveGameConfig::Int("lightning_reed.damage", 12, 1, 100000);
	const int chain = ActiveGameConfig::Int("lightning_reed.chain_damage", 10, 1, 100000);
	const int shock = ActiveGameConfig::Int("lightning_reed.shock_percent", 12, 0, 100);
	const int chainShock = ActiveGameConfig::Int("lightning_reed.chain_shock_percent", 8, 0, 100);
	const auto scaled = [thunder](int base, int percent) { return Reed::Scale(base, thunder, percent); };
	const int chainId = mBoard->BeginReedChain();
	float fromX = float(x), fromY = float(mY + 12);
	for (int hop = 0; target.z && hop < limit; ++hop)
	{
		hit.push_back(target.id);
		if (thunder && !hop)
			mBoard->AddLightningArcVfx(target.x, -20.0f, target.x, target.y, Color(130, 250, 255), 24, chainId);
		else
			// The existing RGB field distinguishes primary (48), thunder jump (49) and normal jump (50).
			mBoard->AddLightningArcVfx(fromX, fromY, target.x, target.y,
				Color(thunder ? 49 : hop ? 50 : 48, 245, 165), 20, chainId);
		fromX = target.x;
		fromY = target.y;
		strike(*target.z, hop ? scaled(chain, star.reedChainPercent) : scaled(direct, star.reedDirectPercent),
			hop ? chainShock : scaled(shock, star.reedShockPercent), false);
		if (!hop && burst)
		{
			const int r = star.reedBlastRadiusPx;
			mBoard->AddLightningArcVfx(fromX, fromY, fromX + r, fromY, Color(130, 250, 255), 18, chainId);
			for (Zombie* z : mBoard->mZombies)
			{
				if (!eligible(*z, false)) continue;
				const auto box = z->GetZombieRect();
				const float dx = box.mX + box.mWidth * .5f - fromX, dy = box.mY + box.mHeight * .5f - fromY;
				if (Reed::InRadius(dx * dx + dy * dy, r)) strike(*z, star.reedBlastDamage, 0, true);
			}
		}
		if (hop + 1 < limit) target = nearest(fromX, fromY, radius);
	}
}

void Plant::UpdateBonk(bool advance)
{
	if (mBonkSpeedTicks > 0) --mBonkSpeedTicks;
	if (!BonkActive() && !advance) return;
	const auto play = [&](BonkAction action, int duration) {
		static constexpr const char* tracks[] = {"anim_idle", "anim_shooting", "anim_shooting_back",
			"anim_shooting_both", "anim_uppercut", "anim_uppercut_back", "anim_ult_on", "anim_ult_loop", "anim_ult_off"};
		static constexpr int frames[] = {30, 10, 10, 20, 15, 15, 30, 30, 10};
		mBonkAction = action;
		mBonkElapsed = 0;
		mBonkDuration = duration;
		auto* body = mApp->ReanimationTryToGet(mBodyReanimID);
		if (!body || !body->TrackExists(tracks[action])) return;
		const bool loop = action == BonkIdle || action == Flurry;
		PlayBodyReanim(tracks[action], loop ? REANIM_LOOP : REANIM_PLAY_ONCE_FULL_LAST_FRAME_AND_HOLD,
			0, loop ? 30.0f : 100.0f * frames[action] / duration);
	};
	const auto valid = [&](Zombie* z) {
		return z && !z->IsDeadOrDying() && !z->mMindControlled && !z->mBlowingAway && !z->IsFlying() &&
			z->mZombiePhase != ZombiePhase::PHASE_JACK_IN_THE_BOX_POPPING &&
			!(mApp->mRelay && mApp->mRelay->IsTransferring(mBoard->ZombieGetID(z))) &&
			!z->IsTangleKelpTarget() && (z->CanHitVaseDrop(1U << DAMAGES_GROUND) ||
			(z->mHasHead && z->EffectedByDamage(1U << DAMAGES_GROUND)));
	};
	const int center = mX + mWidth / 2;
	if (!BonkActive())
	{
		const bool swinging = mBonkAction != BonkIdle && ++mBonkElapsed < mBonkDuration;
		const bool both = mBonkAction == PunchBoth;
		const bool second = both && mBonkElapsed == (mBonkDuration * 12 + 19) / 20;
		const bool strike = second || mBonkElapsed == (both ? (mBonkDuration + 9) / 10 : (mBonkDuration + 3) / 4);
		if (swinging && !strike && mBonkEnergy < 10000) return;
		const auto punch = BonkReach::punch();
		const auto trigger = BonkReach::trigger();
		bool triggerUlt = false;
		Zombie* right = nullptr;
		Zombie* left = nullptr;
		int front = 0, back = 0;
		for (Zombie* z : mBoard->mZombies)
		{
			if ((z->mRow != mRow && z->mZombieType != ZOMBIE_BOSS) || !valid(z)) continue;
			const auto r = z->GetZombieRect();
			if (z->mZombieType == ZOMBIE_BOSS && (r.mY >= mY + mHeight || r.mY + r.mHeight <= mY)) continue;
			if (mBonkEnergy >= 10000 && trigger.overlaps(center, r) && !z->IsVaseDropTarget() && !z->mIsBlindBox)
			{
				triggerUlt = true;
				break;
			}
			if (!punch.overlaps(center, r)) continue;
			// A straddling target belongs to just one fist. Rank by the nearest edge.
			if (z->mZombieType == ZOMBIE_BOSS || r.mX + r.mWidth / 2 >= center)
			{
				if (!right || r.mX < front) { right = z; front = r.mX; }
			}
			else if (!left || r.mX + r.mWidth > back) { left = z; back = r.mX + r.mWidth; }
		}
		if (triggerUlt)
		{
			mBonkEnergy = 0;
			play(FlurryStart, ActiveGameConfig::Int("bonkchoy.ult_start_ticks", 35, 1, 6000));
			return;
		}
		GridItem* rightArmor = nullptr;
		GridItem* leftArmor = nullptr;
		if (!right && !left && !mBoard->IsRelayScorePrep())
		{
			int frontA = 0, backA = 0;
			for (GridItem* aItem : mBoard->mGridItems)
			{
				if (!aItem || !aItem->IsDestructibleObstacleActive() || aItem->mGridY != mRow) continue;
				const Rect r = mBoard->GetDestructibleGridItemRect(aItem);
				if (!punch.overlaps(center, r)) continue;
				if (r.mX + r.mWidth / 2 >= center)
				{
					if (!rightArmor || r.mX < frontA) { rightArmor = aItem; frontA = r.mX; }
				}
				else if (!leftArmor || r.mX + r.mWidth > backA) { leftArmor = aItem; backA = r.mX + r.mWidth; }
			}
		}
		if (swinging)
		{
			if (!strike) return;
			const bool rear = second || mBonkAction == PunchLeft || mBonkAction == UpperLeft;
			Zombie* z = rear ? left : right;
			if (z)
			{
				const bool upper = (mBonkAction == UpperLeft || mBonkAction == UpperRight) && z->BonkUppercutReady();
				mApp->PlayExtensionAudio(upper ? ExtensionAudio::Slot::BonkUppercut : ExtensionAudio::Slot::BonkPunch);
				const bool master = mApp->GetRelayPerks().HasEffect(RelayPerkEffect::BonkMaster, mSeedType);
				if (master && upper)
				{
				    constexpr unsigned aArmorFlags = (1U << DAMAGE_PLANT_ATTACK) | (1U << DAMAGE_AREA_OR_PIERCING);
				    const int aArmorDamage = ResolveDamage(ActiveGameConfig::Int("bonkchoy.damage", 15, 1, 100000), 1.0, nullptr, aArmorFlags);
				    for (GridItem* aItem : mBoard->mGridItems)
				    {
				        if (!aItem || !aItem->IsDestructibleObstacleActive() || aItem->mGridY != mRow) continue;
				        const Rect aRect = mBoard->GetDestructibleGridItemRect(aItem);
				        if (!punch.overlaps(center, aRect) || (aRect.mX + aRect.mWidth / 2 < center) != rear) continue;
				        mBoard->DamageDestructibleGridItem(aItem, aArmorDamage, aArmorFlags, DamageTag::Normal, false, true);
				    }
				    const auto primary = mBoard->ZombieGetID(z);
				    const auto targets = mBoard->SnapshotZombieIds();
				    BonkHit(*z, true, false);
				    if (auto* hit = mBoard->ZombieTryToGet(primary))
				        hit->TryClampedKnockback(40.0f);
				    for (auto id : targets)
				    {
				        if (id == primary) continue;
				        auto* other = mBoard->ZombieTryToGet(id);
				        if (!valid(other) || other->mRow != mRow) continue;
				        const auto bounds = other->GetZombieRect();
				        if (!punch.overlaps(center, bounds) ||
				            (bounds.mX + bounds.mWidth / 2 < center) != rear)
				            continue;
				        BonkHit(*other, true, false);
				        if (auto* hit = mBoard->ZombieTryToGet(id))
				            hit->TryClampedKnockback(40.0f);
				    }
				}
				else
				    BonkHit(*z, upper, false);
				if (master)
				    mBonkEnergy = std::min(10000, mBonkEnergy + 500);

			}
			else if (!right && !left)
			{
				if (GridItem* aArmor = rear ? leftArmor : rightArmor)
				{
					mApp->PlayExtensionAudio(ExtensionAudio::Slot::BonkPunch);
					constexpr unsigned aArmorFlags = (1U << DAMAGE_PLANT_ATTACK) | (1U << DAMAGE_AREA_OR_PIERCING);
					const int aBase = ActiveGameConfig::Int("bonkchoy.damage", 15, 1, 100000);
					mBoard->DamageDestructibleGridItem(aArmor, ResolveDamage(aBase, 1.0, nullptr, aArmorFlags),
						aArmorFlags, DamageTag::Normal, false, true);
				}
			}
			return;
		}
		if (!right && !left)
		{
			if (rightArmor || leftArmor)
			{
				const int interval = PlantInterval(ActiveGameConfig::Int("bonkchoy.interval_ticks", 28, 12, 60000), RateAuraPercent());
				play(rightArmor && leftArmor ? PunchBoth : rightArmor ? PunchRight : PunchLeft, interval);
				return;
			}
			if (mBonkAction != BonkIdle) play(BonkIdle, 0);
			return;
		}
		const int interval = PlantInterval(ActiveGameConfig::Int("bonkchoy.interval_ticks", 28, 12, 60000), RateAuraPercent());
		if (right && right->BonkUppercutReady()) play(UpperRight, interval);
		else if (left && left->BonkUppercutReady()) play(UpperLeft, interval);
		else play(right && left ? PunchBoth : right ? PunchRight : PunchLeft, interval);
		return;
	}

	if (++mBonkElapsed >= mBonkDuration)
	{
		if (mBonkAction == FlurryStart)
			play(Flurry, ActiveGameConfig::Int("bonkchoy.ult_ticks", 150, 1, 6000));
		else if (mBonkAction == Flurry)
			play(FlurryEnd, ActiveGameConfig::Int("bonkchoy.ult_end_ticks", 33, 1, 6000));
		else
		{
			const auto star = ActiveStarEffects();
			if (mPlantHealth > 0)
				mPlantHealth = std::min(mPlantMaxHealth, mPlantHealth + mPlantMaxHealth * star.bonkHealPercent / 100);
			mBonkSpeedTicks = star.bonkSpeedTicks;
			play(BonkIdle, 0);
		}
	}
	if (mBonkAction != Flurry || mBonkElapsed % ActiveGameConfig::Int("bonkchoy.ult_step_ticks", 15, 1, 6000)) return;
	mApp->PlayExtensionAudio(ExtensionAudio::Slot::BonkFlurry);
	const auto area = BonkReach::flurry();
	{
		constexpr unsigned aArmorFlags = (1U << DAMAGE_PLANT_ATTACK) | (1U << DAMAGE_BYPASSES_SHIELD) | (1U << DAMAGE_AREA_OR_PIERCING);
		const int aUltBase = ActiveGameConfig::Int("bonkchoy.ult_damage", 65, 1, 100000);
		const int aArmorDamage = ResolveDamage(aUltBase, 1.0, nullptr, aArmorFlags);
		for (GridItem* aItem : mBoard->mGridItems)
		{
			if (!aItem || !aItem->IsDestructibleObstacleActive() || std::abs(aItem->mGridY - mRow) > 1) continue;
			if (!area.overlaps(center, mBoard->GetDestructibleGridItemRect(aItem))) continue;
			mBoard->DamageDestructibleGridItem(aItem, aArmorDamage, aArmorFlags, DamageTag::Normal, true, true);
		}
	}
	for (auto id : mBoard->SnapshotZombieIds())
	{
		auto* z = mBoard->ZombieTryToGet(id);
		if (!valid(z) || z->IsVaseDropTarget() || z->mIsBlindBox) continue;
		const auto r = z->GetZombieRect();
		if (!area.overlaps(center, r)) continue;
		if (z->mZombieType == ZOMBIE_BOSS)
		{
			// The lowered head spans several lanes independently of the boss anchor.
			const int top = mBoard->GridToPixelY(mPlantCol, std::max(0, mRow - 1));
			const int bottom = mBoard->GridToPixelY(mPlantCol, std::min(mBoard->StageHas6Rows() ? 5 : 4, mRow + 1)) + mHeight;
			if (r.mY >= bottom || r.mY + r.mHeight <= top) continue;
		}
		else if (std::abs(z->mRow - mRow) > 1) continue;
		BonkHit(*z, false, true);
	}
}

namespace SolarSageSideTable
{
static bool Eligible(Zombie& z)
{
    return z.IsOnBoard() && !z.IsDeadOrDying() && z.mBodyHealth > 0 && z.mHasHead && !z.mMindControlled &&
        !z.mIsBlindBox && !z.IsVaseDropTarget() && !z.mBlowingAway && z.mZombieFade < 0 &&
        z.mVisible && !z.IsTangleKelpTarget() && z.EffectedByDamage(1U << DAMAGES_GROUND);
}

static void Spawn(Board& board, Zombie& z, int sun)
{
    auto& app = *board.mApp;
    const auto rect = z.GetZombieRect();
    const int x = rect.mX + rect.mWidth / 2 - 40;
    const int y = z.mY + z.mHeight - 76;
    auto* anim = app.CanAddReanimations(1) ? app.AddReanimation(float(x), float(y), z.mRenderOrder, REANIM_SOLARSAGE_ENLIGHTENED) : nullptr;
    if (anim && anim->TrackExists("anim_intro"))
        anim->PlayReanim("anim_intro", REANIM_PLAY_ONCE_FULL_LAST_FRAME_AND_HOLD, 0, 30);
    boards[&board].spirits.push_back({anim ? app.ReanimationGetID(anim) : REANIMATIONID_NULL, x, y, z.mRow, sun});
    app.PlayExtensionAudio(ExtensionAudio::Slot::SageEnlighten);
}

void Tick(Board& board)
{
    auto* state = Find(&board);
    if (!state) return;
    std::erase_if(state->slows, [](auto& entry) { return entry.second.ticks <= 0; });
    for (auto& [id, slow] : state->slows) --slow.ticks;
    std::erase_if(state->spirits, [&](Spirit& s) {
        auto* anim = board.mApp->ReanimationTryToGet(s.anim);
        ++s.age;
        // 30 fps on a 100 Hz board. The eat clip starts after all 31 intro frames.
        if (s.age == 104 && anim && anim->TrackExists("anim_eat"))
            anim->PlayReanim("anim_eat", REANIM_PLAY_ONCE_FULL_LAST_FRAME_AND_HOLD, 0, 30);
        if (s.age == 134 && s.sun > 0 && !board.IsRelayScoreMode())
            board.AddCoin(s.x, s.y, COIN_LARGESUN, COIN_MOTION_FROM_PLANT, s.sun);
        if (s.age >= 194)
        {
            if (anim) anim->ReanimationDie();
            return true;
        }
        if (anim && s.age >= 174) anim->mColorOverride.mAlpha = (194 - s.age) * 255 / 20;
        return false;
    });
}
}

// The board scan and melee resolution share one clock and one atomic target selection.
bool Plant::TriggerSolarSage(Zombie* attacker)
{
    using namespace SolarSageSideTable;
    if (mSeedType != SEED_SOLAR_SAGE || !IsOnBoard() || mSquished || mDead ||
        mPlantHealth <= 0 || mOnBungeeState != NOT_ON_BUNGEE) return false;
    if (Locked(mSeedType, mState)) return true;
    if (attacker && (attacker->mRow != mRow || !Eligible(*attacker))) return false;
    auto& state = boards[mBoard];
    auto& cast = state.casts[static_cast<PlantID>(mBoard->mPlants.DataArrayGetID(this))];
    if (cast.age < std::lround(ActiveGameConfig::Number("solar_sage.armDelaySec", 0.25, 0, 60) * 100)) return false;
    if (attacker && Reserved(state, mBoard->ZombieGetID(attacker))) return true;
    cast.rank = mBoard->ActivePlantStarLevel(mSeedType, mStarLevelOverride);
    const bool beam = cast.rank >= 3;
    const int limit = Limit(cast.rank, ActiveGameConfig::Int("solar_sage.maxTargetsBase", 1, 1, 2),
        ActiveGameConfig::Int("solar_sage.stars.star2ExtraTargets", 1, 0, 1),
        ActiveGameConfig::Int("solar_sage.stars.star3PlantfoodMaxTargets", 3, 1, 3));
    const auto tile = GetPlantRect();
    bool contact = false;
    cast.count = 0;
    const int cols = beam ? ActiveGameConfig::Int("solar_sage.stars.star3PlantfoodRangeColsHalf", 1, 0, 8) : 0;
    const int rows = beam ? ActiveGameConfig::Int("solar_sage.stars.star3PlantfoodRangeRowsHalf", 1, 0, 5) : 0;
    const bool precision = !beam || ActiveGameConfig::Flag("solar_sage.stars.star3PlantfoodPrecisionPick", true);
    Pick fallback{};
    for (Zombie* z : mBoard->mZombies)
    {
        if (!Eligible(*z) || Reserved(state, mBoard->ZombieGetID(z))) continue;
        auto r = z->GetZombieRect();
        const int dx = r.mX + r.mWidth / 2 - (mX + LAWN_TILE_WIDTH / 2);
        const int dy = z->mRow - mRow;
        const bool local = z == attacker || (z->mZombieType == ZOMBIE_BOSS ? IcebergZone(*z) == 1 :
            dy == 0 && (GetRectOverlap(tile, r) > 0 || GetRectOverlap(tile, z->GetZombieAttackRect()) > 0));
        contact |= local;
        if (!local && (!beam || !InRange(dx, dy, LAWN_TILE_WIDTH / 2, cols, rows))) continue;
        const int hp = z->mBodyHealth + std::max(0, z->mHelmHealth) + std::max(0, z->mExtraHelmHealth)
            + std::max(0, z->mShieldHealth) + std::max(0, z->mEnemyHexBarrierHealth);
        Pick pick{mBoard->ZombieGetID(z), hp, Derived(z->mZombieType)};
        if (Immune(z->mZombieType))
        {
            if (local && hp > fallback.health) fallback = pick;
        }
        else
        {
            if (!precision) pick.health = 1;
            cast.Consider(pick, limit, limit > 1);
        }
    }
    if (!contact)
    {
        cast.count = 0;
        return false;
    }
    if (!cast.count)
    {
        if (!fallback.health) return false;
        cast.smite = true;
        cast.Consider(fallback, 1, false);
    }
    LawnApp::PlantOwnerScope owner(*mApp, mBoard->SnowPlantOwner(this));
    LawnApp::CoopOperatorScope op(*mApp, mCoopOperator);
    cast.elapsed = 0;
    mState = STATE_DOINGSPECIAL;
    mDisappearCountdown = beam ? 197 : 230;
    const char* clip = beam ? "anim_plantfood" : "anim_shooting";
    auto* body = mApp->ReanimationTryToGet(mBodyReanimID);
    if (body && body->TrackExists(clip))
        PlayBodyReanim(clip, REANIM_PLAY_ONCE_FULL_LAST_FRAME_AND_HOLD, 0, 30);
    mApp->PlayExtensionAudio(beam ? ExtensionAudio::Slot::SagePlantFood : ExtensionAudio::Slot::SageAttack);
    return true;
}

void Plant::UpdateSolarSage()
{
    using namespace SolarSageSideTable;
    if (!IsOnBoard() || mSquished || mDead || mPlantHealth <= 0 || mOnBungeeState != NOT_ON_BUNGEE) return;
    auto& state = boards[mBoard];
    const auto id = static_cast<PlantID>(mBoard->mPlants.DataArrayGetID(this));
    auto& cast = state.casts[id];
    auto* body = mApp->ReanimationTryToGet(mBodyReanimID);
    if (cast.elapsed < 0)
    {
        // A legacy save can restore the spent plant without its transient cast.
        if (mState == STATE_DOINGSPECIAL) { Die(); return; }
        if (++cast.age == 1 && body && body->TrackExists("anim_intro"))
        {
            PlayBodyReanim("anim_intro", REANIM_PLAY_ONCE_FULL_LAST_FRAME_AND_HOLD, 0, 45);
            mApp->PlayExtensionAudio(ExtensionAudio::Slot::SageIntro);
        }
        if (cast.age == 177 && body && body->TrackExists("anim_idle"))
            PlayBodyReanim("anim_idle", REANIM_LOOP, 0, 30);
        TriggerSolarSage(nullptr);
        return;
    }

    if (cast.fired || ++cast.elapsed * 30 < (cast.rank >= 3 ? 2200 : 2000)) return;
    cast.fired = true;
    const Cast castCopy = cast;
    const bool score = mBoard->IsRelayScoreMode();
    const int globalCap = ActiveGameConfig::Int("solar_sage.maxLifetimeSunCap", 175, 0, 175);
    const int cap = LifetimeCap(castCopy.rank, globalCap);
    const int owner = mApp->mPlantCombatOwner > 0 ? mApp->mPlantCombatOwner : mBoard->LocalPlantOwnerId();
    int spent = 0, purified = 0;
    for (int i = 0; i < castCopy.count; ++i)
    {
        if (mDead) return;
        Zombie* z = mBoard->ZombieTryToGet(castCopy.targets[i].id);
        if (!z || !Eligible(*z) || Immune(z->mZombieType) != castCopy.smite) continue;
        if (castCopy.smite)
        {
            const int base = castCopy.rank >= 2 ? ActiveGameConfig::Int("solar_sage.stars.star2SmiteDamage", 700, 1, 100000)
                : ActiveGameConfig::Int("solar_sage.smiteDamageBase", 400, 1, 100000);
            constexpr unsigned flags = (1U << DAMAGE_BYPASSES_SHIELD) | (1U << DAMAGE_PLANT_DIRECT) | (1U << DAMAGE_CAN_PLANT_CRIT);
            z->TakeDamage(ResolveDamage(base, 1.0, z, flags), flags, mSeedType, DamageTag::Normal,
                owner, 0, 0, mStarLevelOverride, 0, false, static_cast<int>(id));
            if (mDead) return;
            if (castCopy.rank >= 2 && !z->IsDeadOrDying() && z->mZombieType != ZOMBIE_BOSS &&
                z->mZombieType != ZOMBIE_PUPPETEER && z->mZombieType != ZOMBIE_PUPPET)
            {
                int ticks = int(std::lround(100 * ActiveGameConfig::Number("solar_sage.stars.star2SmiteSlowSec", 2, 0, 60)));
                if (ticks > 0) boards[mBoard].slows[castCopy.targets[i].id] = {z->EnemyHexControlDuration(ticks),
                    1.0f - ActiveGameConfig::Int("solar_sage.stars.star2SmiteSlowPercent", 40, 0, 100) / 100.0f};
            }
            int refund = Reward(score, false, ActiveGameConfig::Int("solar_sage.smiteSunRefundRace", 50, 0, 150), 0, cap);
            if (!score && refund) mBoard->AddCoin(mX, mY, COIN_LARGESUN, COIN_MOTION_FROM_PLANT, refund);
            return;
        }
        const bool derived = Derived(z->mZombieType);
        const int amount = purified ? ActiveGameConfig::Int("solar_sage.sunPerExtraPurify", 25, 0, 150)
            : ActiveGameConfig::Int("solar_sage.sunPerPrimaryPurify", 125, 0, 150);
        const int sun = Reward(score, derived, amount, spent, cap);
        spent += sun;
        Spawn(*mBoard, *z, sun);
        if (!derived)
        {
            ++purified;
            mBoard->ReportRelayKill(z);
            if (CountsActiveBattleTime() && mBoard->IsLocalPlantOwner(owner) && !mApp->IsAugmentTestLootBlocked())
                mApp->RecordPlantStat(mSeedType, PlantStarStat::PurifiedZombies, 1);
        }
        if (z->mZombieType == ZOMBIE_BUNGEE)
        {
            if (z->IsPayloadBungee())
                z->ReleaseBungeePayload(true);
            else
                z->BungeeDropPlant();
        }
        z->mSecondhandArmorMask |= 7U;
        z->mDeathBoxPending = false;
        if (ActiveGameConfig::Flag("solar_sage.purifySuppressesCorrosiveDeathrattle", true))
        {
            z->mEnemyHexDeathBurst = true;
            if (z->mZombieType == ZOMBIE_BOBSLED)
            {
                for (ZombieID followerId : z->mFollowerZombieID)
                {
                    if (Zombie* follower = mBoard->ZombieTryToGet(followerId); follower && !follower->mDead)
                        follower->mEnemyHexDeathBurst = true;
                }
            }
        }
        z->mElement = {};
        const bool dropYetiLoot = z->mZombieType == ZOMBIE_YETI && !z->mDroppedLoot;
        z->DieNoLoot();
        if (dropYetiLoot)
            z->DropLoot();
        if (mDead) return;
    }
}

void Plant::UpdateIceberg()
{
	if (mState != STATE_ICEBERG_WINDUP && mState != STATE_ICEBERG_RELEASE)
	{
		for (Zombie* z : mBoard->mZombies)
			if ((z->mRow == mRow || z->mZombieType == ZOMBIE_BOSS) && TriggerIceberg(z)) break;
		return;
	}
	// UpdateAbilities decrements this saved countdown once per simulation tick.
	if (mState == STATE_ICEBERG_WINDUP && mStateCountdown > 0) return;
	const int duration = ActiveGameConfig::Int("iceberg_lettuce.mist_ticks", 150, 1, 6000);
	const int owner = mApp->mPlantCombatOwner > 0 ? mApp->mPlantCombatOwner : mBoard->LocalPlantOwnerId();
	if (mState == STATE_ICEBERG_WINDUP)
	{
		mState = STATE_ICEBERG_RELEASE;
		mStateCountdown = duration;
		mApp->PlayExtensionAudio(ExtensionAudio::Slot::IcebergFreeze);
	}
	if (mStateCountdown <= 0)
	{
		if (mIcebergHit && CountsActiveBattleTime() && mBoard->IsLocalPlantOwner(owner))
			mApp->RecordPlantStat(mSeedType, PlantStarStat::EffectiveCasts, 1);
		Die();
		return;
	}

	const int elapsed = std::max(0, duration - mStateCountdown);
	if (auto* body = mApp->ReanimationTryToGet(mBodyReanimID); body && body->mFrameCount == 45)
	{
		// Ease out of the windup over five ticks. Normalize the curve so the
		// final frame is held through the last tick even at non-default speeds.
		const int burst = ActiveGameConfig::Int("iceberg_lettuce.burst_frame", 17, 1, 43);
		const float ramp = static_cast<float>(std::min(5, duration));
		const float speed = ActiveGameConfig::Int("iceberg_lettuce.windup_fps", 48, 1, 100) / 100.0f;
		const float tail = std::max(0.0f, (45 - burst - speed * ramp / 2) / (duration - ramp / 2));
		const auto frame = [&](float tick) {
			const float t = std::min(tick, ramp);
			return std::min(45.0f, burst + tail * tick + (speed - tail) * t * (1 - t / (2 * ramp)));
		};
		body->mAnimTime = frame(static_cast<float>(elapsed)) / 45;
		body->mAnimRate = 100 * (frame(elapsed + 1.0f) - frame(static_cast<float>(elapsed)));
	}

	const int interval = ActiveGameConfig::Int("iceberg_lettuce.pulse_ticks", 15, 1, 6000);
	if (elapsed % interval != 0) return;
	const int chill = ActiveGameConfig::Int("iceberg_lettuce.chill_ticks", 400, 0, 6000);
	const int inner = ActiveGameConfig::Int("iceberg_lettuce.buildup_percent", 10, 1, 100);
	const auto star = ActiveStarEffects();
	const auto field = static_cast<PlantID>(mBoard->mPlants.DataArrayGetID(this));
	for (const auto id : mBoard->SnapshotZombieIds())
	{
		auto* z = mBoard->ZombieTryToGet(id);
		if (!IcebergTarget(z, true)) continue;
		const int zone = IcebergZone(*z);
		const int base = zone == 1 ? inner : zone == 2 ? star.icebergOuterPercent : 0;
		if (!base) continue;
		if (z->IsSandstormFlying())
		{
			z->ApplyIcebergPulse(0, 0, owner);
			continue;
		}
		mIcebergHit = true;
		if (star.icebergBlastDamage && std::ranges::find(z->mIcebergFields, field) == z->mIcebergFields.end())
			z->mIcebergFields.push_back(field);
		const int buildup = AttributeResolution::ResolveAdditiveValue(base, 0, star.icebergBuildupBonusPercent / 100.0);
		z->ApplyIcebergPulse(buildup, chill, owner);
	}
}

void Plant::IcebergBlast(Zombie& target)
{
	if (mDead || mState != STATE_ICEBERG_RELEASE || mStateCountdown <= 0 || !IsInPlay()) return;
	const int transferredOwner = mBoard->SnowPlantOwner(this);
	const int owner = transferredOwner > 0 ? transferredOwner : mBoard->LocalPlantOwnerId();
	LawnApp::PlantOwnerScope ownerScope(*mApp, owner);
	LawnApp::CoopOperatorScope coopScope(*mApp, mCoopOperator);
	const auto star = ActiveStarEffects();
	const int zone = IcebergZone(target);
	if (!star.icebergBlastDamage || !zone || (zone == 2 && !star.icebergOuterPercent)) return;
	const auto r = target.GetZombieRect();
	const int x = r.mX + r.mWidth / 2, y = r.mY + r.mHeight / 2;
	const int radius = ActiveGameConfig::Int("iceberg_lettuce.blast_radius_px", 75, 1, 800);
	mBoard->AddIceBlast(x, y, target.mRow);
	constexpr unsigned flags = (1U << DAMAGE_FREEZE) | (1U << DAMAGE_BYPASSES_SHIELD) |
		(1U << DAMAGE_AREA_OR_PIERCING) | (1U << DAMAGE_PLANT_DIRECT) | (1U << DAMAGE_NO_CHILL) |
		(1U << DAMAGE_CAN_PLANT_CRIT);
	const int source = static_cast<int>(mBoard->mPlants.DataArrayGetID(this));
	for (const auto id : mBoard->SnapshotZombieIds())
	{
		auto* z = mBoard->ZombieTryToGet(id);
		if (!IcebergTarget(z, true)) continue;
		const auto hit = z->GetZombieRect();
		const int dx = hit.mX + hit.mWidth / 2 - x, dy = hit.mY + hit.mHeight / 2 - y;
		if (dx * dx + dy * dy > radius * radius) continue;
		z->TakeDamage(ResolveDamage(star.icebergBlastDamage, 1.0, z, flags), flags,
			mSeedType, DamageTag::Normal, owner, 0, 0, mStarLevelOverride, 0, false, source);
	}
}

void Plant::UpdatePotato()
{
	Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);

	if (mState == PlantState::STATE_NOTREADY)
	{
		if (mStateCountdown == 0)
		{
			mApp->AddPvzpParticle(mX + mWidth / 2, mY + mHeight / 2, mRenderOrder, ParticleEffect::PARTICLE_POTATO_MINE_RISE);
			PlayBodyReanim("anim_rise", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 18.0f);
			mState = PlantState::STATE_POTATO_RISING;
			mApp->PlayFoley(FoleyType::FOLEY_DIRT_RISE);
		}
	}
	else if (mState == PlantState::STATE_POTATO_RISING)
	{
		if (aBodyReanim->mLoopCount > 0)
		{
			float aRate = RandRangeFloat(12.0f, 15.0f);
			PlayBodyReanim("anim_armed", ReanimLoopType::REANIM_LOOP, 0, aRate);

			if (Reanimation* aLightReanim = mApp->AddReanimation(0.0f, 0.0f, mRenderOrder + 2, GetPlantDefinition(mSeedType).mReanimationType))
			{
				aLightReanim->mLoopType = ReanimLoopType::REANIM_LOOP;
				aLightReanim->mAnimRate = aRate - 2.0f;
				aLightReanim->SetFramesForLayer("anim_glow");
				aLightReanim->mFrameCount = 10;
				aLightReanim->ShowOnlyTrack("anim_glow");
				aLightReanim->SetTruncateDisappearingFrames("anim_glow", false);
				mLightReanimID = mApp->ReanimationGetID(aLightReanim);
				aLightReanim->AttachToAnotherReanimation(aBodyReanim, "anim_light");
			}

			mState = PlantState::STATE_POTATO_ARMED;
			mBlinkCountdown = 400 + Sexy::Rand(4000);
		}
	}
	else if (mState == PlantState::STATE_POTATO_ARMED)
	{
		if (FindTargetZombie(mRow, PlantWeapon::WEAPON_PRIMARY))
		{
			DoSpecial();
		}
		else
		{
			Reanimation* aLightReanim = mApp->ReanimationTryToGet(mLightReanimID);
			if (aLightReanim)
			{
				aLightReanim->mFrameCount = PvzpAnimateCurve(200, 50, DistanceToClosestZombie(), 10, 3, PvzpCurves::CURVE_LINEAR);
			}
		}
	}
}

bool Plant::CanTargetWithTangleKelp(Zombie* theZombie)
{
	return !theZombie->mDead && theZombie->mRow == mRow && theZombie->mInPool && theZombie->mHasHead &&
		!theZombie->IsTangleKelpTarget() &&
		!(mApp->mRelay && mApp->mRelay->IsTransferring(mBoard->ZombieGetID(theZombie))) &&
		theZombie->EffectedByDamage(GetDamageRangeFlags(PlantWeapon::WEAPON_PRIMARY));
}

void Plant::GrabTangleKelpTarget(Zombie* theZombie)
{
	theZombie->PoolSplash(false);
	if (theZombie->ResistsInstantKill())
		return;
	float aVinesPosX = -13.0f;
	float aVinesPosY = 15.0f;
	if (theZombie->mZombieType == ZombieType::ZOMBIE_SNORKEL)
	{
		aVinesPosX = -43.0f;
		aVinesPosY = 55.0f;
	}
	if (theZombie->mZombiePhase == ZombiePhase::PHASE_DOLPHIN_RIDING)
	{
		aVinesPosX = -20.0f;
		aVinesPosY = 37.0f;
	}
	if (Reanimation* aGrabReanim = theZombie->AddAttachedReanim(aVinesPosX, aVinesPosY, ReanimationType::REANIM_TANGLEKELP))
	{
		aGrabReanim->SetFramesForLayer("anim_grab");
		aGrabReanim->mAnimRate = mBoard->HasFullPool() ? 2400.0f / PlantInterval(100, RateAuraPercent()) : 24.0f;
		aGrabReanim->mLoopType = ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD;
	}
}

void Plant::UpdateTanglekelp()
{
	if (mState != PlantState::STATE_TANGLEKELP_GRABBING)
	{
		Zombie* aPrimary = FindTargetZombie(mRow, PlantWeapon::WEAPON_PRIMARY);
		if (!aPrimary)
			return;

		mApp->PlayFoley(FoleyType::FOLEY_FLOOP);
		mState = PlantState::STATE_TANGLEKELP_GRABBING;
		mStateCountdown = mBoard->HasFullPool() ? PlantInterval(100, RateAuraPercent()) : 100;
		mTargetZombieID = mBoard->ZombieGetID(aPrimary);
		GrabTangleKelpTarget(aPrimary);

		const PlantStarTier aStar = ActiveStarEffects();
		if (aStar.kelpDoubleDrag)
		{
			const Rect aPrimaryRect = aPrimary->GetZombieRect();
			const int aPrimaryX = aPrimaryRect.mX + aPrimaryRect.mWidth / 2;
			Zombie* aSecond = nullptr;
			int aBestDistance = TangleKelpStars::SecondTargetRangePx + 1;
			for (Zombie* aZombie : mBoard->mZombies)
			{
				if (!CanTargetWithTangleKelp(aZombie))
					continue;
				const Rect aRect = aZombie->GetZombieRect();
				const int aDistance = std::abs(aRect.mX + aRect.mWidth / 2 - aPrimaryX);
				if (aDistance < aBestDistance)
				{
					aSecond = aZombie;
					aBestDistance = aDistance;
				}
			}
			if (aSecond)
			{
				mKelpSecondTargetID = mBoard->ZombieGetID(aSecond);
				GrabTangleKelpTarget(aSecond);
			}
		}

		if (aStar.kelpVortexDamage > 0)
		{
			constexpr unsigned int aFlags = (1U << DamageFlags::DAMAGE_BYPASSES_SHIELD) |
				(1U << DamageFlags::DAMAGE_CAN_PLANT_CRIT);
			const int aSourceId = static_cast<int>(mBoard->mPlants.DataArrayGetID(this));
			const int aKelpX = mX + mWidth / 2;
			for (const ZombieID anId : mBoard->SnapshotZombieIds())
			{
				Zombie* aZombie = mBoard->ZombieTryToGet(anId);
				if (!aZombie || !CanTargetWithTangleKelp(aZombie))
					continue;
				const Rect aRect = aZombie->GetZombieRect();
				if (std::abs(aRect.mX + aRect.mWidth / 2 - aKelpX) > TangleKelpStars::VortexRangePx)
					continue;
				aZombie->TakeDamage(ResolveDamage(aStar.kelpVortexDamage, 1.0, aZombie, aFlags),
					aFlags, mSeedType, DamageTag::Normal, -1, 0, 0, -1, 0, false, aSourceId);
				if (!aZombie->IsDeadOrDying())
					aZombie->kelpSlowTimer = aZombie->EnemyHexControlDuration(TangleKelpStars::SlowDuration);
			}
		}
	}
	else
	{
		const int aSplashTick = mBoard->HasFullPool() ? PlantInterval(50, RateAuraPercent()) : 50;
		if (mStateCountdown == aSplashTick)
		{
			for (ZombieID anId : {mTargetZombieID, mKelpSecondTargetID})
			{
				Zombie* aZombie = mBoard->ZombieTryToGet(anId);
				if (aZombie && !aZombie->IsDeadOrDying() && !aZombie->ResistsInstantKill())
				{
					aZombie->DragUnder();
					aZombie->PoolSplash(false);
				}
			}
		}

		if (mStateCountdown == 20)
		{
			int aRenderPosition = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_PARTICLE, mRow, 0);
			if (Reanimation* aSplashReanim = mApp->AddReanimation(mX - 23, mY + 7, aRenderPosition, ReanimationType::REANIM_SPLASH))
				aSplashReanim->OverrideScale(1.3f, 1.3f);

			mApp->AddPvzpParticle(mX + 31, mY + 64, aRenderPosition, ParticleEffect::PARTICLE_PLANTING_POOL);
			mApp->PlayFoley(FoleyType::FOLEY_ZOMBIE_ENTERING_WATER);
		}

		if (mStateCountdown == 0)
			Die();
	}
}

void Plant::SpikeweedHit(Zombie* theZombie, int theDamage, unsigned int theDamageFlags, bool theApplySlow)
{
	if (theZombie && theZombie->IsSandstormFlying()) return;
	if (mApp->mRelay && mApp->mRelay->IsTransferring(mBoard->ZombieGetID(theZombie)))
		return;
	const auto aTotalHealth = [theZombie]()
	{
		return static_cast<int64_t>(std::max(0, theZombie->mBodyHealth)) + std::max(0, theZombie->mHelmHealth) +
			std::max(0, theZombie->mShieldHealth) + std::max(0, theZombie->mFlyingHealth);
	};
	const int64_t aHealthBefore = aTotalHealth();
	const bool aPoppingVehicle = TestBit(theDamageFlags, DamageFlags::DAMAGE_SPIKE);
	const int aDamage = aPoppingVehicle ? static_cast<int>(std::min<int64_t>(aHealthBefore, INT_MAX))
		: ResolveDamage(theDamage, 1.0, theZombie, theDamageFlags);
	const unsigned int aHitFlags = theDamageFlags | (1U << DamageFlags::DAMAGE_PLANT_ATTACK) |
		(aPoppingVehicle ? 0U : 1U << DamageFlags::DAMAGE_CAN_PLANT_CRIT);
	theZombie->TakeDamage(aDamage, aHitFlags, mSeedType, DamageTag::Normal, -1, 0, 0, -1, 0, false,
		static_cast<int>(mBoard->mPlants.DataArrayGetID(this)));
	const int64_t aDamageDealt = aPoppingVehicle && theZombie->IsDeadOrDying() ? aHealthBefore : aHealthBefore - aTotalHealth();
	if (aDamageDealt > 0 && !mApp->IsIZombieLevel())
		mApp->RecordPlantStat(mSeedType, PlantStarStat::DamageDealt, aDamageDealt);
	if (theApplySlow && aDamageDealt > 0 && !theZombie->IsDeadOrDying())
	{
		const int aSlowDuration = ActiveStarEffects().spikeSlowDuration;
		theZombie->spikeSlowTimer = std::max(theZombie->spikeSlowTimer, theZombie->EnemyHexControlDuration(aSlowDuration));
	}
}

void Plant::SpikeweedPopVehicle(Zombie* theZombie)
{
	if (theZombie->IsDeadOrDying())
		return;
	constexpr unsigned int aFlags = (1U << DamageFlags::DAMAGE_SPIKE) | (1U << DamageFlags::DAMAGE_BYPASSES_SHIELD);
	SpikeweedHit(theZombie, 0, aFlags, false);
	if (theZombie->IsDeadOrDying() && !mDead && !AbsorbSpikeVehicleHitWithPumpkin(theZombie) && !SpikeweedResistCrush())
		Die();
}

bool Plant::AbsorbSpikeVehicleHitWithPumpkin(Zombie* theAttacker)
{
	Plant* aPumpkin = mBoard->LivePumpkinAt(mPlantCol, mRow);
	if (!aPumpkin)
		return false;
	if (aPumpkin->HasArmor())
		aPumpkin->BreakArmor(theAttacker);
	else
	{
		mBoard->mPlantsEaten++;
		aPumpkin->Squish();
	}
	return true;
}

bool Plant::SpikeweedResistCrush()
{
	if (mSpikeCrushImmunity > 0)
		return true;
	if (ActiveStarEffects().spikeCrushCharges == 0)
		return false;

	const bool aSurvives = crushCharges > 0;
	if (aSurvives)
	{
		--crushCharges;
		mSpikeCrushImmunity = SpikeweedStars::CrushImmunityDuration;
	}

	const int aCenterX = mX + mWidth / 2;
	const auto aRangeFlags = static_cast<unsigned int>(GetDamageRangeFlags(PlantWeapon::WEAPON_PRIMARY));
	constexpr unsigned int aFlags = 1U << DamageFlags::DAMAGE_BYPASSES_SHIELD;
	for (const ZombieID anId : mBoard->SnapshotZombieIds())
	{
		Zombie* aZombie = mBoard->ZombieTryToGet(anId);
		if (!aZombie || aZombie->mRow != mRow || aZombie->IsDeadOrDying() || !aZombie->EffectedByDamage(aRangeFlags))
			continue;
		const Rect aRect = aZombie->GetZombieRect();
		if (std::abs(aRect.mX + aRect.mWidth / 2 - aCenterX) <= SpikeweedStars::ShardRangePx)
			SpikeweedHit(aZombie, SpikeweedStars::ShardDamage, aFlags, false);
	}
	return aSurvives;
}

void Plant::SpikeweedAttack()
{
	PVZP_ASSERT(IsSpiky());

	if (mState != PlantState::STATE_SPIKEWEED_ATTACKING)
	{
		PlayBodyReanim("anim_attack", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 18.0f);
		mApp->PlaySample(SOUND_THROW);

		mState = PlantState::STATE_SPIKEWEED_ATTACKING;
		if (mSeedType == SeedType::SEED_SPIKEWEED)
		{
			const int aBaseInterval = GetPlantDefinition(mSeedType).mAttackInterval;
			mStateCountdown = PlantInterval(aBaseInterval, RateAuraPercent());
			mSpikeHitCountdown = mStateCountdown - std::max(1, mStateCountdown / 4);
		}
		else
		{
			const int aAura = RateAuraPercent() - mLilyAuraRatePercent;
			mStateCountdown = PlantInterval(GetPlantDefinition(mSeedType).mAttackInterval, aAura);
			mSpikeHitCountdown = std::clamp(PlantInterval(SpikeRockTuning::FirstHit, aAura), 2, mStateCountdown - 1);
			mSpikeRockSecondHitCountdown = std::clamp(PlantInterval(SpikeRockTuning::SecondHit, aAura), 1, mSpikeHitCountdown - 1);
		}
	}
}

void Plant::UpdateSpikeweed()
{
	if (mSpikeCrushImmunity > 0)
		--mSpikeCrushImmunity;
	const bool aWasAttacking = mState == PlantState::STATE_SPIKEWEED_ATTACKING;
	Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
	if (mState == PlantState::STATE_SPIKEWEED_ATTACKING)
	{
		if (mStateCountdown == 0)
		{
			mState = PlantState::STATE_NOTREADY;
		}
		else if (mSeedType == SeedType::SEED_SPIKEROCK)
		{
			const int aFirstHit = mSpikeHitCountdown > 0 ? mSpikeHitCountdown : PlantInterval(SpikeRockTuning::FirstHit, ImitaterBoostPercent());
			const int aSecondHit = mSpikeRockSecondHitCountdown > 0 ? mSpikeRockSecondHitCountdown : PlantInterval(SpikeRockTuning::SecondHit, ImitaterBoostPercent());
			if (mStateCountdown == aFirstHit || mStateCountdown == aSecondHit)
			{
				constexpr unsigned int aFlags = (1U << DamageFlags::DAMAGE_SPIKE) | (1U << DamageFlags::DAMAGE_BYPASSES_SHIELD);
				DoRowAreaDamage(GetPlantDefinition(mSeedType).mAttackDamage, aFlags);
				if (mDead)
					return;
			}
		}
		else if (mStateCountdown == (mSpikeHitCountdown > 0 ? mSpikeHitCountdown : PlantInterval(75, ImitaterBoostPercent())))
		{
			DoRowAreaDamage(GetPlantDefinition(mSeedType).mAttackDamage, 33U);
			if (mDead)
				return;
		}

		if (aBodyReanim->mLoopCount > 0)
		{
			PlayIdleAnim(RandRangeFloat(12.0f, 15.0f));
		}
	}
	if (!mDead && mState != PlantState::STATE_SPIKEWEED_ATTACKING &&
		(!aWasAttacking || mSeedType == SeedType::SEED_SPIKEWEED) && FindTargetZombie(mRow, PlantWeapon::WEAPON_PRIMARY))
	{
		SpikeweedAttack();
	}
}

void Plant::UpdateScaredyShroom()
{
	if (mStandUpSnipeCooldown > 0)
		mStandUpSnipeCooldown--;

	if (mShootingCounter > 0)
		return;

	const PlantStarTier aStar = ActiveStarEffects();
	bool aHasZombieNearby = false;

	for (Zombie* aZombie : mBoard->mZombies)
	{
		if (aZombie->mDead)
			continue;
		Rect aZombieRect = aZombie->GetZombieRect();
		int aDiffY = (aZombie->mZombieType == ZombieType::ZOMBIE_BOSS) ? 0 : (aZombie->mRow - mRow);
		// Calm mind: only same-row zombies within 120px scare the shroom.
		const bool aRowOk = aStar.calmMind ? (aDiffY == 0) : (aDiffY <= 1 && aDiffY >= -1);
		if (!aZombie->mMindControlled && !aZombie->IsDeadOrDying() && aRowOk && GetCircleRectOverlap(mX, mY + 20.0f, 120, aZombieRect))
		{
			aHasZombieNearby = true;
			break;
		}
	}

	Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
	if (mState == PlantState::STATE_READY)
	{
		if (aHasZombieNearby)
		{
			mState = PlantState::STATE_SCAREDYSHROOM_LOWERING;
			PlayBodyReanim("anim_scared", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 10, 10.0f);
		}
	}
	else if (mState == PlantState::STATE_SCAREDYSHROOM_LOWERING)
	{
		if (aBodyReanim->mLoopCount > 0)
		{
			mState = PlantState::STATE_SCAREDYSHROOM_SCARED;
			PlayBodyReanim("anim_scaredidle", ReanimLoopType::REANIM_LOOP, 10, 0.0f);
		}
	}
	else if (mState == PlantState::STATE_SCAREDYSHROOM_SCARED)
	{
		if (!aHasZombieNearby)
		{
			mState = PlantState::STATE_SCAREDYSHROOM_RAISING;

			float aAnimRate = RandRangeFloat(7.0f, 12.0f);
			PlayBodyReanim("anim_grow", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 10, aAnimRate);
		}
	}
	else if (mState == PlantState::STATE_SCAREDYSHROOM_RAISING)
	{
		if (aBodyReanim->mLoopCount > 0)
		{
			mState = PlantState::STATE_READY;
			// Standing up readies a sniper if the internal cooldown is ready;
			// never waste an already-ready 5th shot, and the cooldown prevents
			// boundary-hopping from farming infinite snipers.
			if (aStar.sniperShot && mStandUpSnipeCooldown <= 0 && mShotCounter < 4)
			{
				mShotCounter = 4;
				mStandUpSnipeCooldown = 500;
			}

			float aAnimRate = RandRangeFloat(10.0f, 15.0f);
			PlayIdleAnim(aAnimRate);
		}
	}

	if (mState != PlantState::STATE_READY)
	{
		mLaunchCounter = PlantInterval(mLaunchRate, RateAuraPercent());
	}
}

void Plant::UpdateTorchwood()
{
	const Rect aAttackRect = GetPlantAttackRect(PlantWeapon::WEAPON_PRIMARY);
	const PlantStarTier aStar = ActiveStarEffects();

	for (Projectile* aProjectile : mBoard->mProjectiles)
	{
		if (aProjectile->mDead || aProjectile->mRow != mRow || !aProjectile->CanPassTorchwood())
			continue;
		if (GetRectOverlap(aAttackRect, aProjectile->GetProjectileRect()) < 10)
			continue;

		const bool aBlueFire = aStar.torchwoodBlueFireEvery > 0 && igniteCounter + 1 >= aStar.torchwoodBlueFireEvery;
		const int aDirectPercent = aStar.torchwoodDirectPercent + (aBlueFire ? TorchwoodStars::BlueFireDirectPercent : 0);
		if (!aProjectile->ConvertToFireball(mPlantCol, aDirectPercent, aBlueFire))
			continue;
		if (aStar.torchwoodBlueFireEvery > 0)
			igniteCounter = aBlueFire ? 0 : static_cast<uint8_t>(igniteCounter + 1);
		if (!mApp->IsIZombieLevel())
			mApp->RecordPlantStat(mSeedType, PlantStarStat::PeasIgnited, 1);
	}
}

void Plant::DoSquashDamage()
{
	int aDamageRangeFlags = GetDamageRangeFlags(PlantWeapon::WEAPON_PRIMARY);
	constexpr unsigned int aHitFlags = 18U | (1U << DamageFlags::DAMAGE_PLANT_ATTACK) |
		(1U << DamageFlags::DAMAGE_CAN_PLANT_CRIT) | (1U << DamageFlags::DAMAGE_HITS_POPPING_JACK) |
		(1U << DamageFlags::DAMAGE_BYPASSES_GLOBAL_DR);
	const int aSourceId = static_cast<int>(mBoard->mPlants.DataArrayGetID(this));
	Rect aAttackRect = GetPlantAttackRect(PlantWeapon::WEAPON_PRIMARY);
	const int aRadiusPercent = mBoard ? ActiveStarEffects().radiusPercent : 0;
	if (aRadiusPercent > 0)
	{
		const int aExtraWidth = static_cast<int>(std::lround(static_cast<double>(aAttackRect.mWidth) * aRadiusPercent / 100.0));
		aAttackRect.mX -= aExtraWidth / 2;
		aAttackRect.mWidth += aExtraWidth;
	}

	const double aSmashMultiplier = mHasDoneSecondSmash ? 0.5 : 1.0;
	for (const ZombieID anId : mBoard->SnapshotZombieIds())
	{
		Zombie* aZombie = mBoard->ZombieTryToGet(anId);
		if (!aZombie || aZombie->mDead)
			continue;
		if (!aZombie->IsSandstormFlying() && (aZombie->mRow == mRow || aZombie->mZombieType == ZombieType::ZOMBIE_BOSS) && aZombie->EffectedByDamage(aDamageRangeFlags))
		{
			Rect aZombieRect = aZombie->GetZombieRect();
			if (GetRectOverlap(aAttackRect, aZombieRect) > (aZombie->mZombieType == ZombieType::ZOMBIE_FOOTBALL ? -20 : 0))
			{
				aZombie->TakeDamage(ResolveDamage(1800, aSmashMultiplier, aZombie, aHitFlags),
					aHitFlags, mSeedType, DamageTag::Normal, -1, 0, 0, -1, 0, false, aSourceId);
			}
		}
	}
}

Zombie* Plant::FindSquashTarget()
{
	int aDamageRangeFlags = GetDamageRangeFlags(PlantWeapon::WEAPON_PRIMARY);
	Rect aAttackRect = GetPlantAttackRect(PlantWeapon::WEAPON_PRIMARY);

	int aClosestRange = 0;
	Zombie* aClosestZombie = nullptr;

	for (Zombie* aZombie : mBoard->mZombies)
	{
		if (aZombie->mDead)
			continue;
		if ((aZombie->mRow == mRow || aZombie->mZombieType == ZombieType::ZOMBIE_BOSS) &&
			!aZombie->IsSandstormFlying() && aZombie->mHasHead && !aZombie->IsTangleKelpTarget() && aZombie->EffectedByDamage(aDamageRangeFlags))
		{
			Rect aZombieRect = aZombie->GetZombieRect();

			if ((
					aZombie->mZombiePhase == ZombiePhase::PHASE_POLEVAULTER_PRE_VAULT && aZombieRect.mX < mX + 20
				) || (
					aZombie->mZombiePhase != ZombiePhase::PHASE_POLEVAULTER_PRE_VAULT &&
					aZombie->mZombiePhase != ZombiePhase::PHASE_POLEVAULTER_IN_VAULT &&
					aZombie->mZombiePhase != ZombiePhase::PHASE_SNORKEL_INTO_POOL &&
					aZombie->mZombiePhase != ZombiePhase::PHASE_DOLPHIN_INTO_POOL &&
					aZombie->mZombiePhase != ZombiePhase::PHASE_DOLPHIN_RIDING &&
					aZombie->mZombiePhase != ZombiePhase::PHASE_DOLPHIN_IN_JUMP &&
					!aZombie->IsBobsledTeamWithSled()
				))
			{
				int aRange = -GetRectOverlap(aAttackRect, aZombieRect);
				if (aRange <= (aZombie->mIsEating ? 110 : 70))
				{
					int aPlantX = aAttackRect.mX;
					if (aZombie->mZombiePhase == ZombiePhase::PHASE_POLEVAULTER_POST_VAULT || aZombie->mZombiePhase == ZombiePhase::PHASE_POLEVAULTER_PRE_VAULT ||
						aZombie->mZombiePhase == ZombiePhase::PHASE_DOLPHIN_WALKING_IN_POOL || aZombie->mZombieType == ZombieType::ZOMBIE_IMP ||
						aZombie->mZombieType == ZombieType::ZOMBIE_FOOTBALL || mApp->IsScaryPotterLevel())
					{
						aPlantX = aAttackRect.mX - 60;
					}

					if (aZombie->IsWalkingBackwards() || aZombieRect.mX + aZombieRect.mWidth >= aPlantX)
					{
						if (mBoard->ZombieGetID(aZombie) == mTargetZombieID)
							return aZombie;

						if (aClosestZombie == nullptr || aRange < aClosestRange)
						{
							aClosestZombie = aZombie;
							aClosestRange = aRange;
						}
					}
				}
			}
		}
	}

	return aClosestZombie;
}

Zombie* Plant::FindSquashSecondTarget()
{
	constexpr int kSecondSmashRangePx = 96; // ±1.2 tiles (1.2 * 80px)
	const int aDamageRangeFlags = GetDamageRangeFlags(PlantWeapon::WEAPON_PRIMARY);
	const int aOriginCenterX = mX + mWidth / 2;

	int aClosestDist = kSecondSmashRangePx + 1;
	Zombie* aClosestZombie = nullptr;

	for (Zombie* aZombie : mBoard->mZombies)
	{
		if (aZombie->mDead || aZombie->IsDeadOrDying())
			continue;
		if ((aZombie->mRow == mRow || aZombie->mZombieType == ZombieType::ZOMBIE_BOSS) &&
			aZombie->mHasHead && !aZombie->IsTangleKelpTarget() && aZombie->EffectedByDamage(aDamageRangeFlags))
		{
			const Rect aZombieRect = aZombie->GetZombieRect();
			const bool aLegalPhase =
				(aZombie->mZombiePhase == ZombiePhase::PHASE_POLEVAULTER_PRE_VAULT && aZombieRect.mX < mX + 20) ||
				(aZombie->mZombiePhase != ZombiePhase::PHASE_POLEVAULTER_PRE_VAULT &&
				 aZombie->mZombiePhase != ZombiePhase::PHASE_POLEVAULTER_IN_VAULT &&
				 aZombie->mZombiePhase != ZombiePhase::PHASE_SNORKEL_INTO_POOL &&
				 aZombie->mZombiePhase != ZombiePhase::PHASE_DOLPHIN_INTO_POOL &&
				 aZombie->mZombiePhase != ZombiePhase::PHASE_DOLPHIN_RIDING &&
				 aZombie->mZombiePhase != ZombiePhase::PHASE_DOLPHIN_IN_JUMP &&
				 !aZombie->IsBobsledTeamWithSled());
			if (!aLegalPhase)
				continue;

			const int aZombieCenterX = aZombieRect.mX + aZombieRect.mWidth / 2;
			const int aDist = std::abs(aZombieCenterX - aOriginCenterX);
			if (aDist <= kSecondSmashRangePx && (aClosestZombie == nullptr || aDist < aClosestDist))
			{
				aClosestZombie = aZombie;
				aClosestDist = aDist;
			}
		}
	}

	return aClosestZombie;
}

void Plant::UpdateSquash()
{
	[[maybe_unused]] Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);  // unused in Release mode
	PVZP_ASSERT(aBodyReanim);

	if (mState == PlantState::STATE_NOTREADY)
	{
		Zombie* aZombie = FindSquashTarget();
		if (aZombie)
		{
			mTargetZombieID = mBoard->ZombieGetID(aZombie);
			mTargetX = aZombie->ZombieTargetLeadX(0.0f) - mWidth / 2;
			mState = PlantState::STATE_SQUASH_LOOK;
			mStateCountdown = 80;
			PlayBodyReanim(mTargetX < mX ? "anim_lookleft" : "anim_lookright", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 10, 24.0f);
			mApp->PlayFoley(FoleyType::FOLEY_SQUASH_HMM);
		}
	}
	else if (mState == PlantState::STATE_SQUASH_LOOK)
	{
		if (mStateCountdown <= 0)
		{
			PlayBodyReanim("anim_jumpup", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 24.0f);
			mState = PlantState::STATE_SQUASH_PRE_LAUNCH;
			mStateCountdown = 45;
		}
	}
	else if (mState == PlantState::STATE_SQUASH_PRE_LAUNCH)
	{
		if (mStateCountdown <= 0)
		{
			Zombie* aZombie = FindSquashTarget();
			if (aZombie)
			{
				mTargetX = aZombie->ZombieTargetLeadX(30.0f) - mWidth / 2;
			}

			mSquashLaunchX = mBoard->GridToPixelX(mPlantCol, mStartRow);
			mSquashLaunchY = mBoard->GridToPixelY(mPlantCol, mStartRow);
			mState = PlantState::STATE_SQUASH_RISING;
			mStateCountdown = 50;
			mRenderOrder = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_PARTICLE, mRow, 0);
		}
	}
	else
	{
		int aTargetCol = mBoard->PixelToGridXKeepOnBoard(mTargetX, mY);
		int aDestY = mBoard->GridToPixelY(aTargetCol, mRow) + 8;

		if (mState == PlantState::STATE_SQUASH_RISING)
		{
			mX = PvzpAnimateCurve(50, 20, mStateCountdown, mSquashLaunchX, mTargetX, PvzpCurves::CURVE_EASE_IN_OUT);
			mY = PvzpAnimateCurve(50, 20, mStateCountdown, mSquashLaunchY, aDestY - 120, PvzpCurves::CURVE_EASE_IN_OUT);

			if (mStateCountdown == 0)
			{
				PlayBodyReanim("anim_jumpdown", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 0, 60.0f);
				mState = PlantState::STATE_SQUASH_FALLING;
				mStateCountdown = 10;
			}
		}
		else if (mState == PlantState::STATE_SQUASH_FALLING)
		{
			mY = PvzpAnimateCurve(10, 0, mStateCountdown, aDestY - 120, aDestY, PvzpCurves::CURVE_LINEAR);

			if (mStateCountdown == 5)
			{
				DoSquashDamage();
			}

			if (mStateCountdown == 0)
			{
				const bool aCanSecondSmash = !mHasDoneSecondSmash && ActiveStarEffects().squashSecondSmash;
				if (mBoard->IsPoolSquare(aTargetCol, mRow))
				{
					mApp->AddReanimation(mX - 11, mY + 20, mRenderOrder + 1, ReanimationType::REANIM_SPLASH);
					mApp->PlayFoley(FoleyType::FOLEY_SPLAT);
					mApp->PlaySample(SOUND_ZOMBIESPLASH);

					if (aCanSecondSmash)
					{
						mState = PlantState::STATE_SQUASH_DONE_FALLING;
						mStateCountdown = 40;
					}
					else
					{
						Die();
					}
				}
				else
				{
					mState = PlantState::STATE_SQUASH_DONE_FALLING;
					mStateCountdown = aCanSecondSmash ? 40 : 100;

					mBoard->ShakeBoard(1, 4);
					mApp->PlayFoley(FoleyType::FOLEY_THUMP);
					float aOffsetY = mBoard->StageHasRoof() ? 69.0f : 80.0f;
					mApp->AddPvzpParticle(mX + 40, mY + aOffsetY, mRenderOrder + 4, ParticleEffect::PARTICLE_DUST_SQUASH);
				}
			}
		}
		else if (mState == PlantState::STATE_SQUASH_DONE_FALLING)
		{
			if (mStateCountdown == 0)
			{
				if (!mHasDoneSecondSmash && ActiveStarEffects().squashSecondSmash)
				{
					if (Zombie* aNextZombie = FindSquashSecondTarget())
					{
						mHasDoneSecondSmash = true;
						mTargetZombieID = mBoard->ZombieGetID(aNextZombie);
						mSquashLaunchX = mX;
						mSquashLaunchY = mY;
						mTargetX = static_cast<int>(aNextZombie->ZombieTargetLeadX(30.0f)) - mWidth / 2;
						PlayBodyReanim("anim_jumpup", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 10, 24.0f);
						mState = PlantState::STATE_SQUASH_RISING;
						mStateCountdown = 50;
						mRenderOrder = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_PARTICLE, mRow, 0);
						return;
					}
				}
				Die();
			}
		}
	}
}

void Plant::UpdateDoomShroom()
{
	if (mIsAsleep || mState == PlantState::STATE_DOINGSPECIAL)
		return;

	mState = PlantState::STATE_DOINGSPECIAL;
	mDoSpecialCountdown = GetPlantDefinition(mSeedType).mSpecialFuseTime;

	Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
	PVZP_ASSERT(aBodyReanim);

	aBodyReanim->SetFramesForLayer("anim_explode");
	aBodyReanim->mAnimRate = 23.0f;
	aBodyReanim->mLoopType = ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD;
	aBodyReanim->SetShakeOverride("DoomShroom_head1", 1.0f);
	aBodyReanim->SetShakeOverride("DoomShroom_head2", 2.0f);
	aBodyReanim->SetShakeOverride("DoomShroom_head3", 2.0f);
	mApp->PlayFoley(FoleyType::FOLEY_REVERSE_EXPLOSION);
}

void Plant::UpdateIceShroom()
{
	if (!mIsAsleep && mState != PlantState::STATE_DOINGSPECIAL)
	{
		mState = PlantState::STATE_DOINGSPECIAL;
		mDoSpecialCountdown = PlantArmTime(GetPlantDefinition(mSeedType).mSpecialFuseTime);
	}
}

void Plant::UpdateBlover()
{
	if (mState == STATE_DOINGSPECIAL)
	{
		for (Zombie* aZombie : mBoard->mZombies)
		{
			if (aZombie->mZombieType == ZOMBIE_IMP && aZombie->mZombiePhase == PHASE_IMP_GETTING_THROWN &&
				aZombie->mPosX + aZombie->mWidth >= 0.0f && aZombie->mPosX <= WIDE_BOARD_WIDTH)
				aZombie->TryBounceThrownZombie(ZombieBounceSource::Blover);
		}
	}
	Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
	if (aBodyReanim->mLoopCount > 0 && aBodyReanim->mLoopType != ReanimLoopType::REANIM_LOOP)
	{
		aBodyReanim->SetFramesForLayer("anim_loop");
		aBodyReanim->mLoopType = ReanimLoopType::REANIM_LOOP;
	}
}

void Plant::UpdateFlowerPot()
{
	if (mState == PlantState::STATE_FLOWERPOT_INVULNERABLE && mStateCountdown == 0)
		mState = PlantState::STATE_NOTREADY;
	if (!CountsActiveBattleTime())
		return;
	for (PlantID anId : mFlowerPotOccupants)
	{
		Plant* aPlant = mBoard->mPlants.DataArrayTryToGet(anId);
		if (!aPlant || aPlant->NotOnGround() || aPlant->mPlantHealth <= 0)
			continue;
		if (++mFlowerPotCarryTicks == FlowerPotStars::TicksPerSecond)
		{
			mFlowerPotCarryTicks = 0;
			const PlantStarLine& aLine = *FindPlantStarLine(mSeedType);
			const int64_t aBefore = mApp->GetPlantStat(mSeedType, aLine.stat);
			mApp->RecordPlantStat(mSeedType, aLine.stat, 1);
			if (PlantStarLevel(aLine, mApp->GetPlantStat(mSeedType, aLine.stat)) > PlantStarLevel(aLine, aBefore))
				mBoard->RebuildFlowerPotSupport();
		}
		break;
	}
}

bool Plant::CountsActiveBattleTime()
{
	return !(!IsInPlay() || mPlantHealth <= 0 || mApp->IsIZombieLevel() || mApp->mGameScene != GameScenes::SCENE_PLAYING || mBoard->mPaused ||
		mApp->mGameMode == GameMode::GAMEMODE_UPSELL || mApp->mGameMode == GameMode::GAMEMODE_INTRO ||
		mBoard->mLevelComplete || mBoard->HasLevelAwardDropped() || mBoard->mCutScene->IsSurvivalRepick() ||
		(mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND &&
			mBoard->mChallenge->mChallengeState != ChallengeState::STATECHALLENGE_LAST_STAND_ONSLAUGHT));
}

void Plant::UpdatePlantern()
{
	if (!CountsActiveBattleTime())
		return;
	if (++mPlanternActiveTicks == PlanternStars::TicksPerSecond)
	{
		mPlanternActiveTicks = 0;
		mBoard->RecordPlanternSecond();
	}
}

void Plant::UpdateLilypad()
{
	if (mState == PlantState::STATE_LILYPAD_INVULNERABLE && mStateCountdown == 0)
		mState = PlantState::STATE_NOTREADY;

	if (!mBoard || !mApp || mDead || mSquished || !IsInPlay() || mApp->IsIZombieLevel())
		return;
	if (mApp->mGameScene != GameScenes::SCENE_PLAYING || mBoard->mPaused || mBoard->mLevelComplete || mBoard->HasLevelAwardDropped())
		return;
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND &&
		mBoard->mChallenge->mChallengeState != ChallengeState::STATECHALLENGE_LAST_STAND_ONSLAUGHT)
		return;

	PlantsOnLawn aOnLawn;
	mBoard->GetPlantsOnLawn(mPlantCol, mRow, &aOnLawn);
	const bool aHasCarriedPlant =
		(aOnLawn.mNormalPlant && !aOnLawn.mNormalPlant->mDead && !aOnLawn.mNormalPlant->mSquished) ||
		(aOnLawn.mPumpkinPlant && !aOnLawn.mPumpkinPlant->mDead && !aOnLawn.mPumpkinPlant->mSquished);
	if (aHasCarriedPlant)
	{
		if (++mLilyCarryTickAccum >= 100)
		{
			mLilyCarryTickAccum -= 100;
			mApp->RecordPlantStat(SeedType::SEED_LILYPAD, PlantStarStat::CarrierSeconds, 1);
		}
	}

	const PlantStarTier aStar = ActiveStarEffects();
	if (aStar.lilyHealIntervalTicks > 0 && aStar.lilyHealPercent > 0)
	{
		if (++mLilyHealTimer >= aStar.lilyHealIntervalTicks)
		{
			mLilyHealTimer = 0;
			auto aHealBodyOnly = [&](Plant* thePlant)
			{
				if (!thePlant || thePlant->mDead || thePlant->mSquished || thePlant->mPlantMaxHealth <= 0)
					return;
				if (thePlant->mPlantHealth >= thePlant->mPlantMaxHealth)
					return;
				const int aHeal = std::max(
					aStar.lilyHealMinAmount,
					static_cast<int>(std::lround(static_cast<double>(thePlant->mPlantMaxHealth) * aStar.lilyHealPercent / 100.0)));
				thePlant->mPlantHealth = std::min(thePlant->mPlantMaxHealth, thePlant->mPlantHealth + aHeal);
			};
			aHealBodyOnly(this);
			aHealBodyOnly(aOnLawn.mNormalPlant);
			aHealBodyOnly(aOnLawn.mPumpkinPlant);
		}
	}
}

bool Plant::CanReceiveCaffeine()
{
	if (!IsInPlay() || NotOnGround() || mPlantHealth <= 0 || mOnBungeeState != PlantOnBungeeState::NOT_ON_BUNGEE)
		return false;
	switch (mSeedType)
	{
	case SEED_LILYPAD: case SEED_FLOWERPOT: case SEED_INSTANT_COFFEE: case SEED_IMITATER:
	case SEED_CHERRYBOMB: case SEED_JALAPENO: case SEED_SQUASH: case SEED_POTATOMINE:
	case SEED_ICESHROOM: case SEED_DOOMSHROOM: case SEED_BLOVER: case SEED_TANGLEKELP:
	case SEED_GRAVEBUSTER: case SEED_HYPNOSHROOM: case SEED_EXPLODE_O_NUT:
	case SEED_GIANT_WALLNUT:
		return false;
	default:
		return true;
	}
}

void Plant::ApplyCaffeine(int theDuration, int theDamagePercent)
{
	const bool aWasActive = caffeineTimer > 0;
	caffeineTimer = std::max(caffeineTimer, theDuration);
	mCaffeineDamagePercent = std::max(mCaffeineDamagePercent, theDamagePercent);
	if (!aWasActive)
		RescaleRateTimers(0, CoffeeBeanStars::RatePercent);
}

int Plant::CaffeineDamagePercent() const
{
	return caffeineTimer > 0 && !mDead && !mSquished && mPlantHealth > 0 &&
		mOnBungeeState == PlantOnBungeeState::NOT_ON_BUNGEE ? mCaffeineDamagePercent : 0;
}

void Plant::UpdateCoffeeBean()
{
	if (mState == PlantState::STATE_DOINGSPECIAL)
	{
		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		if (aBodyReanim->mLoopCount > 0)
		{
			Die();
		}
	}
}

namespace
{
constexpr float UmbrellaBlockRate = 22.0f;
// The canopy reaches its fully open pose three frames into anim_block.
constexpr int UmbrellaOpenFrame = 3;
}

void Plant::UpdateUmbrella()
{
	if (mState == PlantState::STATE_UMBRELLA_TRIGGERED)
	{
		if (mStateCountdown == 0)
		{
			mRenderOrder = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_PROJECTILE, mRow + 1, 0);
			mState = PlantState::STATE_UMBRELLA_REFLECTING;
		}
	}
	else if (mState == PlantState::STATE_UMBRELLA_REFLECTING)
	{
		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		const int aFrameSpan = std::max(1, aBodyReanim->mFrameCount - 1);
		const float anOpenTime = static_cast<float>(std::min(UmbrellaOpenFrame, aFrameSpan)) / aFrameSpan;
		if (aBodyReanim->mAnimRate == 0.0f && aBodyReanim->mAnimTime == anOpenTime)
			aBodyReanim->mAnimRate = UmbrellaBlockRate;
		if (aBodyReanim->mLoopCount > 0)
		{
			PlayIdleAnim(0.0f);
			mState = PlantState::STATE_NOTREADY;
			mRenderOrder = CalcRenderOrder();
		}
	}
}

void Plant::UpdateCobCannon()
{
	if (mState == PlantState::STATE_COBCANNON_ARMING)
	{
		if (mStateCountdown == 0)
		{
			mState = PlantState::STATE_COBCANNON_LOADING;
			PlayBodyReanim("anim_charge", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 12.0f);
			if (mCobChargeTicks > 0)
			{
				Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
				aBodyReanim->mAnimRate = aBodyReanim->mFrameCount * 100.0f / mCobChargeTicks;
				mStateCountdown = mCobChargeTicks;
			}
		}
	}
	else if (mState == PlantState::STATE_COBCANNON_LOADING)
	{
		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		if (aBodyReanim->ShouldTriggerTimedEvent(0.5f))
		{
			mApp->PlayFoley(FoleyType::FOLEY_SHOOP);
		}
		if (mCobChargeTicks > 0 ? mStateCountdown == 0 : aBodyReanim->mLoopCount > 0)
		{
			mState = PlantState::STATE_COBCANNON_READY;
			mCobChargeTicks = 0;
			PlayIdleAnim(12.0f);
		}
	}
	else if (mState == PlantState::STATE_COBCANNON_READY)
	{
		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		ReanimatorTrackInstance* aCobTrack = aBodyReanim->GetTrackInstanceByName("CobCannon_cob");
		aCobTrack->mTrackColor = GetFlashingColor(mBoard->mMainCounter, 75);
	}
	else if (mState == PlantState::STATE_COBCANNON_FIRING)
	{
		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		if (aBodyReanim->ShouldTriggerTimedEvent(0.48f))
		{
			mApp->PlayFoley(FoleyType::FOLEY_COB_LAUNCH);
		}
	}
}

void Plant::UpdateCactus()
{
	if (mShootingCounter > 0)
		return;

	Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
	const auto aPlayTransition = [this, aBodyReanim](const char* theTrack)
	{
		const float aBaseRate = aBodyReanim->mDefinition->mFPS;
		PlayBodyReanim(theTrack, ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, aBaseRate);
		if (aBaseRate <= 0.0f || aBodyReanim->mFrameCount <= 0)
			return;
		const int aBaseTicks = std::max(1, static_cast<int>(std::lround(aBodyReanim->mFrameCount * 100.0f / aBaseRate)));
		const int aFinalTicks = PlantArmTime(aBaseTicks);
		aBodyReanim->mAnimRate = aBaseRate * aBaseTicks / aFinalTicks;
	};
	if (mState == PlantState::STATE_CACTUS_RISING)
	{
		if (aBodyReanim->mLoopCount > 0)
		{
			mState = PlantState::STATE_CACTUS_HIGH;
			PlayBodyReanim("anim_idlehigh", ReanimLoopType::REANIM_LOOP, 20, 0.0f);
			if (mApp->IsIZombieLevel())
			{
				aBodyReanim->mAnimRate = 0;
			}

			mLaunchCounter = 1;
		}
	}
	else if (mState == PlantState::STATE_CACTUS_HIGH)
	{
		if (FindTargetZombie(mRow, PlantWeapon::WEAPON_PRIMARY) == nullptr)
		{
			mState = PlantState::STATE_CACTUS_LOWERING;
			aPlayTransition("anim_lower");
		}
	}
	else if (mState == PlantState::STATE_CACTUS_LOWERING)
	{
		if (aBodyReanim->mLoopCount > 0)
		{
			mState = PlantState::STATE_CACTUS_LOW;
			PlayIdleAnim(0.0f);
		}
	}
	else if (FindTargetZombie(mRow, PlantWeapon::WEAPON_PRIMARY))
	{
		mState = PlantState::STATE_CACTUS_RISING;
		aPlayTransition("anim_rise");
		mApp->PlayFoley(FoleyType::FOLEY_PLANTGROW);
	}
}

void Plant::UpdateChomper()
{
	Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
	if (mState == PlantState::STATE_READY)
	{
		if (FindTargetZombie(mRow, PlantWeapon::WEAPON_PRIMARY))
		{
			PlayBodyReanim("anim_bite", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 24.0f);
			mState = PlantState::STATE_CHOMPER_BITING;
			mStateCountdown = PlantInterval(70, RateAuraPercent());
		}
	}
	else if (mState == PlantState::STATE_CHOMPER_BITING)
	{
		if (mStateCountdown == 0)
		{
			mApp->PlayFoley(FoleyType::FOLEY_BIGCHOMP);

			Zombie* aZombie = FindTargetZombie(mRow, PlantWeapon::WEAPON_PRIMARY);
			bool doBite = false;
			if (aZombie)
			{
				if (aZombie->mZombieType == ZombieType::ZOMBIE_GARGANTUAR || aZombie->mZombieType == ZombieType::ZOMBIE_REDEYE_GARGANTUAR ||
					aZombie->mZombieType == ZombieType::ZOMBIE_BOSS ||
					aZombie->mZombieType == ZombieType::ZOMBIE_PUPPETEER ||
					aZombie->mZombieType == ZombieType::ZOMBIE_PUPPET)
				{
					doBite = true;
				}
			}
			bool doMiss = false;
			if (aZombie == nullptr)
			{
				doMiss = true;
			}
			else if (!aZombie->IsImmobilizied())
			{
				if (aZombie->IsBouncingPogo() ||
					aZombie->mZombiePhase == ZombiePhase::PHASE_POLEVAULTER_IN_VAULT || aZombie->mZombiePhase == ZombiePhase::PHASE_POLEVAULTER_PRE_VAULT)
				{
					doMiss = true;
				}
			}

			if (doBite)
			{
				mApp->PlayFoley(FoleyType::FOLEY_SPLAT);
				constexpr unsigned int aFlags = (1U << DamageFlags::DAMAGE_PLANT_DIRECT) |
					(1U << DamageFlags::DAMAGE_CAN_PLANT_CRIT);
				aZombie->TakeDamage(ResolveDamage(40, 1.0, aZombie, aFlags), aFlags, mSeedType, DamageTag::Normal,
					-1, 0, 0, -1, 0, false, static_cast<int>(mBoard->mPlants.DataArrayGetID(this)));
				mState = PlantState::STATE_CHOMPER_BITING_MISSED;
			}
			else if (doMiss)
			{
				mState = PlantState::STATE_CHOMPER_BITING_MISSED;
			}
		else
		{
			aZombie->RecordStarKill(mSeedType);
			if (aZombie->mZombieType == ZOMBIE_BUNGEE)
				aZombie->ReleaseBungeePayload(true);
			aZombie->mSecondhandArmorMask |= 0x07u;
			aZombie->DieWithLoot();
			mState = PlantState::STATE_CHOMPER_BITING_GOT_ONE;
		}
		}
	}
	else if (mState == PlantState::STATE_CHOMPER_BITING_GOT_ONE)
	{
		if (aBodyReanim->mLoopCount > 0)
		{
			PlayBodyReanim("anim_chew", ReanimLoopType::REANIM_LOOP, 0, 15.0f);
			if (mApp->IsIZombieLevel())
			{
				aBodyReanim->mAnimRate = 0;
			}

			mState = PlantState::STATE_CHOMPER_DIGESTING;
			mStateCountdown = PlantInterval(4000, RateAuraPercent());
		}
	}
	else if (mState == PlantState::STATE_CHOMPER_DIGESTING)
	{
		if (mStateCountdown == 0)
		{
			PlayBodyReanim("anim_swallow", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 12.0f);
			mState = PlantState::STATE_CHOMPER_SWALLOWING;
		}
	}
	else if ((mState == PlantState::STATE_CHOMPER_SWALLOWING || mState == PlantState::STATE_CHOMPER_BITING_MISSED) && aBodyReanim->mLoopCount > 0)
	{
		PlayIdleAnim(aBodyReanim->mDefinition->mFPS);
		mState = PlantState::STATE_READY;
	}
}

MagnetItem* Plant::GetFreeMagnetItem()
{
	if (mSeedType == SeedType::SEED_GOLD_MAGNET)
	{
		for (int i = 0; i < MAX_MAGNET_ITEMS; i++)
		{
			if (mMagnetItems[i].mItemType == MagnetItemType::MAGNET_ITEM_NONE)
			{
				return &mMagnetItems[i];
			}
		}

		return nullptr;
	}

	return &mMagnetItems[0];
}

void Plant::MagnetShroomAttactItem(Zombie* theZombie)
{
	MagnetItem* aMagnetItem = GetFreeMagnetItem();
	if (!aMagnetItem)
		return;
	if (theZombie->HasEnemyHex(EnemyHex::AntiMagnetRivets))
	{
		const auto metal = [](HelmType type) { return type == HELMTYPE_PAIL || type == HELMTYPE_FOOTBALL; };
		const auto riveted = [](int hp, int maximum) { return hp * 2 > maximum; };
		const auto damage = [theZombie](int maximum) {
			return theZombie->ApplyEnemyHexDamage((maximum * 45 + 50) / 100, false, false, false);
		};
		bool resisted = false;
		if (theZombie->mShieldType == SHIELDTYPE_DOOR || theZombie->mShieldType == SHIELDTYPE_LADDER)
		{
			resisted = riveted(theZombie->mShieldHealth, theZombie->mShieldMaxHealth);
			if (resisted)
				theZombie->TakeShieldDamage(damage(theZombie->mShieldMaxHealth), 0U);
		}
		else if (metal(theZombie->mExtraHelmType))
		{
			resisted = riveted(theZombie->mExtraHelmHealth, theZombie->ExtraHelmMaxHealth());
			if (resisted)
				theZombie->TakeExtraHelmDamage(damage(theZombie->ExtraHelmMaxHealth()), 0U);
		}
		else if (metal(theZombie->mHelmType))
		{
			resisted = riveted(theZombie->mHelmHealth, theZombie->mHelmMaxHealth);
			if (resisted)
				theZombie->TakeHelmDamage(damage(theZombie->mHelmMaxHealth), 0U);
		}
		if (resisted)
		{
			BeginMagnetDigestion(false);
			return;
		}
	}
	if (theZombie->mShieldType == ShieldType::SHIELDTYPE_DOOR)
	{
		int aDamageIndex = theZombie->GetShieldDamageIndex();

		theZombie->GetTrackPosition("anim_screendoor", aMagnetItem->mPosX, aMagnetItem->mPosY);
		theZombie->DetachShield();
		theZombie->mZombiePhase = ZombiePhase::PHASE_ZOMBIE_NORMAL;
		if (!theZombie->mIsEating)
		{
			PVZP_ASSERT(theZombie->mZombieHeight == ZombieHeight::HEIGHT_ZOMBIE_NORMAL);
			theZombie->StartWalkAnim(0);
		}

		aMagnetItem->mPosX -= IMAGE_REANIM_ZOMBIE_SCREENDOOR1->GetWidth() / 2;
		aMagnetItem->mPosY -= IMAGE_REANIM_ZOMBIE_SCREENDOOR1->GetHeight() / 2;
		aMagnetItem->mDestOffsetX = RandRangeFloat(-10.0f, 10.0f) + 30.0f;
		aMagnetItem->mDestOffsetY = RandRangeFloat(-10.0f, 10.0f);
		aMagnetItem->mItemType = static_cast<MagnetItemType>(static_cast<int>(MagnetItemType::MAGNET_ITEM_DOOR_1) + aDamageIndex);
	}
	else if (theZombie->mShieldType == ShieldType::SHIELDTYPE_LADDER)
	{
		int aDamageIndex = theZombie->GetShieldDamageIndex();

		theZombie->UseCarriedLadder();

		aMagnetItem->mPosX = theZombie->mPosX + 31.0f;
		aMagnetItem->mPosY = theZombie->mPosY + 20.0f;
		aMagnetItem->mPosX -= IMAGE_REANIM_ZOMBIE_LADDER_5->GetWidth() / 2;
		aMagnetItem->mPosY -= IMAGE_REANIM_ZOMBIE_LADDER_5->GetHeight() / 2;
		aMagnetItem->mDestOffsetX = RandRangeFloat(-10.0f, 10.0f) + 30.0f;
		aMagnetItem->mDestOffsetY = RandRangeFloat(-10.0f, 10.0f);
		aMagnetItem->mItemType = static_cast<MagnetItemType>(static_cast<int>(MagnetItemType::MAGNET_ITEM_LADDER_1) + aDamageIndex);
	}
	else if (const bool anExtra = theZombie->mExtraHelmType == HELMTYPE_PAIL ||
		theZombie->mExtraHelmType == HELMTYPE_FOOTBALL;
		anExtra || theZombie->mHelmType == HELMTYPE_PAIL || theZombie->mHelmType == HELMTYPE_FOOTBALL)
	{
		const auto aType = anExtra ? theZombie->mExtraHelmType : theZombie->mHelmType;
		const int aDamageIndex = anExtra ? theZombie->GetExtraHelmDamageIndex() : theZombie->GetHelmDamageIndex();
		const bool aPail = aType == HELMTYPE_PAIL;
		const bool aLayered = theZombie->UsesPlainLayeredTracks();
		const bool aImp = theZombie->mZombieType == ZOMBIE_IMP;
		const char* aTrack = aImp ? "Zombie_imp_head" : aLayered ? "anim_head1" : aPail ? "anim_bucket" : "zombie_football_helmet";
		theZombie->GetTrackPosition(aTrack, aMagnetItem->mPosX, aMagnetItem->mPosY);
		if (aLayered || aImp)
			aMagnetItem->mPosY -= anExtra ? 24.0f : 8.0f;
		else if (aPail)
		{
			aMagnetItem->mPosX -= IMAGE_REANIM_ZOMBIE_BUCKET1->GetWidth() / 2;
			aMagnetItem->mPosY -= IMAGE_REANIM_ZOMBIE_BUCKET1->GetHeight() / 2;
		}
		else
		{
			aMagnetItem->mPosX += 37.0f;
			aMagnetItem->mPosY -= 60.0f;
		}

		constexpr unsigned aFlags = (1U << DAMAGE_DOESNT_LEAVE_BODY) | (1U << DAMAGE_DOESNT_CAUSE_FLASH) |
			(1U << DAMAGE_EXACT_ARMOR_LOSS);
		if (anExtra)
			theZombie->TakeExtraHelmDamage(theZombie->mExtraHelmHealth, aFlags);
		else
			theZombie->TakeHelmDamage(theZombie->mHelmHealth, aFlags);
		aMagnetItem->mDestOffsetX = RandRangeFloat(-10.0f, 10.0f) + (aPail ? 25.0f : 20.0f);
		aMagnetItem->mDestOffsetY = RandRangeFloat(-10.0f, 10.0f) + 20.0f;
		const auto anItemType = aPail ? MagnetItemType::MAGNET_ITEM_PAIL_1 : MagnetItemType::MAGNET_ITEM_FOOTBALL_HELMET_1;
		aMagnetItem->mItemType = static_cast<MagnetItemType>(static_cast<int>(anItemType) + aDamageIndex);
	}
	else if (theZombie->mZombieType == ZombieType::ZOMBIE_POGO)
	{
		theZombie->PogoBreak(16U);
		// ZombieDrawPosition aDrawPos;
		// theZombie->GetDrawPos(aDrawPos);
		theZombie->GetTrackPosition("Zombie_pogo_stick", aMagnetItem->mPosX, aMagnetItem->mPosY);

		aMagnetItem->mPosX += 40.0f - IMAGE_REANIM_ZOMBIE_LADDER_5->GetWidth() / 2;
		aMagnetItem->mPosY += 84.0f - IMAGE_REANIM_ZOMBIE_LADDER_5->GetHeight() / 2;
		aMagnetItem->mDestOffsetX = RandRangeFloat(-10.0f, 10.0f) + 30.0f;
		aMagnetItem->mDestOffsetY = RandRangeFloat(-10.0f, 10.0f);
		aMagnetItem->mItemType = theZombie->mHasArm ? MagnetItemType::MAGNET_ITEM_POGO_1 : MagnetItemType::MAGNET_ITEM_POGO_3;
	}
	else if (theZombie->mZombiePhase == ZombiePhase::PHASE_JACK_IN_THE_BOX_RUNNING)
	{
		theZombie->StopZombieSound();
		theZombie->mJackRushing = false;
		theZombie->mZombiePhase = ZombiePhase::PHASE_ZOMBIE_NORMAL;
		theZombie->PickRandomSpeed();
		theZombie->ReanimShowPrefix("Zombie_jackbox_box", RENDER_GROUP_HIDDEN);
		theZombie->ReanimShowPrefix("Zombie_jackbox_handle", RENDER_GROUP_HIDDEN);
		theZombie->GetTrackPosition("Zombie_jackbox_box", aMagnetItem->mPosX, aMagnetItem->mPosY);

		aMagnetItem->mPosX -= IMAGE_REANIM_ZOMBIE_JACKBOX_BOX->GetWidth() / 2;
		aMagnetItem->mPosY -= IMAGE_REANIM_ZOMBIE_JACKBOX_BOX->GetHeight() / 2;
		aMagnetItem->mDestOffsetX = RandRangeFloat(-10.0f, 10.0f) + 20.0f;
		aMagnetItem->mDestOffsetY = RandRangeFloat(-10.0f, 10.0f) + 15.0f;
		aMagnetItem->mItemType = MagnetItemType::MAGNET_ITEM_JACK_IN_THE_BOX;
	}
	else if (theZombie->mZombieType == ZombieType::ZOMBIE_DIGGER)
	{
		theZombie->DiggerLoseAxe();
		theZombie->GetTrackPosition("Zombie_digger_pickaxe", aMagnetItem->mPosX, aMagnetItem->mPosY);

		aMagnetItem->mPosX -= IMAGE_REANIM_ZOMBIE_DIGGER_PICKAXE->GetWidth() / 2;
		aMagnetItem->mPosY -= IMAGE_REANIM_ZOMBIE_DIGGER_PICKAXE->GetHeight() / 2;
		aMagnetItem->mDestOffsetX = RandRangeFloat(-10.0f, 10.0f) + 45.0f;
		aMagnetItem->mDestOffsetY = RandRangeFloat(-10.0f, 10.0f) + 15.0f;
		aMagnetItem->mItemType = MagnetItemType::MAGNET_ITEM_PICK_AXE;
	}

	if (aMagnetItem->mItemType == MagnetItemType::MAGNET_ITEM_NONE)
		return;
	const int aBaseDamage = ActiveStarEffects().magnetPullDamage;
	BeginMagnetDigestion();
	if (aBaseDamage > 0)
	{
		constexpr unsigned int aFlags = (1U << DamageFlags::DAMAGE_BYPASSES_SHIELD) |
			(1U << DamageFlags::DAMAGE_BYPASSES_HELM) | (1U << DamageFlags::DAMAGE_CAN_PLANT_CRIT);
		theZombie->TakeDamage(ResolveDamage(aBaseDamage, 1.0, theZombie, aFlags), aFlags, mSeedType, DamageTag::Normal,
			-1, 0, 0, -1, 0, false, static_cast<int>(mBoard->mPlants.DataArrayGetID(this)));
	}
}

void Plant::BeginMagnetDigestion(bool theStoleItem)
{
	mState = PlantState::STATE_MAGNETSHROOM_SUCKING;
	mStateCountdown = PlantInterval(MagnetShroomStars::DigestDuration, ImitaterBoostPercent(), false);
	PlayBodyReanim("anim_shooting", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 12.0f);
	mApp->PlayFoley(FoleyType::FOLEY_MAGNETSHROOM);
	if (theStoleItem && !mApp->IsIZombieLevel())
		mApp->RecordPlantStat(mSeedType, PlantStarStat::MetalItemsStolen, 1);
}

void Plant::FinishMagnetDigestion()
{
	mState = PlantState::STATE_READY;
	PlayBodyReanim("anim_idle", ReanimLoopType::REANIM_LOOP, 30, RandRangeFloat(10.0f, 15.0f));
	if (mApp->IsIZombieLevel())
		mApp->ReanimationGet(mBodyReanimID)->mAnimRate = 0.0f;
	if (mMagnetItems[0].mItemType == MagnetItemType::MAGNET_ITEM_NONE)
		return;
	mMagnetItems[0].mItemType = MagnetItemType::MAGNET_ITEM_NONE;

	const int aDamage = ActiveStarEffects().magnetScrapDamage;
	Zombie* aTarget = aDamage > 0 ? FindTargetZombie(mRow, PlantWeapon::WEAPON_PRIMARY) : nullptr;
	if (!aTarget)
		return;
	Projectile* aScrap = mBoard->AddProjectile(mX + 50, mY + 20, mRenderOrder - 1, mRow, ProjectileType::PROJECTILE_MAGNET_SCRAP, mSeedType);
	if (!aScrap)
		return;
	aScrap->mSupportingFlowerPot = mSupportingFlowerPot;
	aScrap->mSourcePlantId = static_cast<int>(mBoard->mPlants.DataArrayGetID(this));
	aScrap->mSlotMachinePercent = mSlotMachinePercent;
	aScrap->mStarLevelOverride = mStarLevelOverride;
	aScrap->mFromBoostedImitater = mIsImitaterBoosted;
	aScrap->CaptureSourceStats();
	aScrap->mDamageRangeFlags = GetDamageRangeFlags(PlantWeapon::WEAPON_PRIMARY);
	aScrap->mMagnetScrapDamage = aDamage;
	aScrap->mTargetZombieID = mBoard->ZombieGetID(aTarget);
	aScrap->mVelX = MagnetShroomStars::ScrapSpeed;
	mApp->PlayFoley(FoleyType::FOLEY_THROW);
}

bool Plant::DrawMagnetItemsOnTop()
{
	if (mSeedType == SeedType::SEED_GOLD_MAGNET)
	{
		for (int i = 0; i < MAX_MAGNET_ITEMS; i++)
		{
			if (mMagnetItems[i].mItemType != MagnetItemType::MAGNET_ITEM_NONE)
			{
				return true;
			}
		}

		return false;
	}

	if (mSeedType == SeedType::SEED_MAGNETSHROOM)
	{
		for (int i = 0; i < MAX_MAGNET_ITEMS; i++)
		{
			MagnetItem* aMagnetItem = &mMagnetItems[i];
			if (aMagnetItem->mItemType != MagnetItemType::MAGNET_ITEM_NONE)
			{
				SexyVector2 aVectorToPlant(mX + aMagnetItem->mDestOffsetX - aMagnetItem->mPosX, mY + aMagnetItem->mDestOffsetY - aMagnetItem->mPosY);
				if (aVectorToPlant.Magnitude() > 20.0f)
				{
					return true;
				}
			}
		}

		return false;
	}

	return false;
}

void Plant::UpdateMagnetShroom()
{
	if (mPlantHealth <= 0)
		return;
	for (int i = 0; i < MAX_MAGNET_ITEMS; i++)
	{
		MagnetItem* aMagnetItem = &mMagnetItems[i];
		if (aMagnetItem->mItemType != MagnetItemType::MAGNET_ITEM_NONE)
		{
			SexyVector2 aVectorToPlant(mX + aMagnetItem->mDestOffsetX - aMagnetItem->mPosX, mY + aMagnetItem->mDestOffsetY - aMagnetItem->mPosY);
			if (aVectorToPlant.Magnitude() > 20.0f)
			{
				aMagnetItem->mPosX += aVectorToPlant.x * 0.05f;
				aMagnetItem->mPosY += aVectorToPlant.y * 0.05f;
			}
		}
	}

	if ((mState == PlantState::STATE_MAGNETSHROOM_CHARGING || mState == PlantState::STATE_MAGNETSHROOM_SUCKING) && mStateCountdown == 0)
	{
		FinishMagnetDigestion();
		return;
	}
	if (mState == PlantState::STATE_MAGNETSHROOM_CHARGING)
		return;
	if (mState == PlantState::STATE_MAGNETSHROOM_SUCKING)
	{
		Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
		if (aBodyReanim->mLoopCount > 0)
		{
			PlayBodyReanim("anim_nonactive_idle2", ReanimLoopType::REANIM_LOOP, 20, 2.0f);
			if (mApp->IsIZombieLevel())
			{
				aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
				aBodyReanim->mAnimRate = 0.0f;
			}

			mState = PlantState::STATE_MAGNETSHROOM_CHARGING;
		}
	}
	else
	{
		const int aRangeBonus = ActiveStarEffects().rangeBonusPx;
		const int aBonusTiles = aRangeBonus / LAWN_TILE_WIDTH;
		float aClosestDistance = 0.0f;
		Zombie* aClosestZombie = nullptr;

		for (Zombie* aZombie : mBoard->mZombies)
		{
			if (aZombie->mDead || aZombie->mBlowingAway ||
				(mApp->mRelay && mApp->mRelay->IsTransferring(mBoard->ZombieGetID(aZombie))))
				continue;
			int aDiffY = aZombie->mRow - mRow;
			Rect aZombieRect = aZombie->GetZombieRect();

			if (aZombie->mMindControlled)
				continue;

			if (!aZombie->mHasHead)
				continue;

			if (aZombie->mZombieHeight != ZombieHeight::HEIGHT_ZOMBIE_NORMAL || aZombie->mZombiePhase == ZombiePhase::PHASE_RISING_FROM_GRAVE)
				continue;

			if (aZombie->IsDeadOrDying())
				continue;

			if (aZombieRect.mX > BOARD_WIDTH || std::abs(aDiffY) > MagnetShroomStars::BaseRowRadius + aBonusTiles)
				continue;

			if (aZombie->mZombiePhase == ZombiePhase::PHASE_DIGGER_TUNNELING ||
				aZombie->mZombiePhase == ZombiePhase::PHASE_DIGGER_STUNNED ||
				aZombie->mZombiePhase == ZombiePhase::PHASE_DIGGER_WALKING ||
				aZombie->mZombieType == ZombieType::ZOMBIE_POGO)
			{
				if (!aZombie->mHasObject)
					continue;
			}
			else if (!(aZombie->mExtraHelmType == HELMTYPE_PAIL || aZombie->mExtraHelmType == HELMTYPE_FOOTBALL ||
				aZombie->mHelmType == HelmType::HELMTYPE_PAIL ||
				aZombie->mHelmType == HelmType::HELMTYPE_FOOTBALL ||
				aZombie->mShieldType == ShieldType::SHIELDTYPE_DOOR ||
				aZombie->mShieldType == ShieldType::SHIELDTYPE_LADDER ||
				aZombie->mZombiePhase == ZombiePhase::PHASE_JACK_IN_THE_BOX_RUNNING))
				continue;

			const int aRadius = (aZombie->mIsEating ? MagnetShroomStars::EatingTargetRadiusPx : MagnetShroomStars::BaseRadiusPx) + aRangeBonus;
			if (GetCircleRectOverlap(mX, mY + 20, aRadius, aZombieRect))
			{
				float aDistance = Distance2D(mX, mY, aZombieRect.mX, aZombieRect.mY);
				aDistance += abs(aDiffY) * 80.0f;

				if (aClosestZombie == nullptr || aDistance < aClosestDistance)
				{
					aClosestZombie = aZombie;
					aClosestDistance = aDistance;
				}
			}
		}

		if (aClosestZombie)
		{
			MagnetShroomAttactItem(aClosestZombie);
			return;
		}

		float aClosestGridDist = 0.0f;
		unsigned int aClosestGridItemID = 0U;

		for (GridItem* aGridItem : mBoard->mGridItems)
		{
			if (aGridItem->mDead)
				continue;
			const bool aIsLadder = aGridItem->mGridItemType == GridItemType::GRIDITEM_LADDER;
			const bool aIsGroundMetal = aGridItem->IsGroundArmorActive() && aGridItem->HasGroundArmorMetal();
			if (aIsLadder || aIsGroundMetal)
			{
				int aDiffX = abs(aGridItem->mGridX - mPlantCol);
				int aDiffY = abs(aGridItem->mGridY - mRow);
				int aSquareDistance = std::max(aDiffX, aDiffY);
				if (aSquareDistance <= MagnetShroomStars::BaseLadderRadius + aBonusTiles)
				{
					float aDistance = aSquareDistance + aDiffY * 0.05f;
					if (aClosestGridItemID == 0U || aDistance < aClosestGridDist)
					{
						aClosestGridItemID = mBoard->mGridItems.DataArrayGetID(aGridItem);
						aClosestGridDist = aDistance;
					}
				}
			}
		}

		if (GridItem* aClosestGridItem = aClosestGridItemID != 0U
			? mBoard->mGridItems.DataArrayTryToGet(aClosestGridItemID)
			: nullptr)
		{
			if (!aClosestGridItem->mDead)
			{
				MagnetItem* aMagnetItem = GetFreeMagnetItem();
				if (!aMagnetItem)
					return;
				aMagnetItem->mPosX = mBoard->GridToPixelX(aClosestGridItem->mGridX, aClosestGridItem->mGridY) + 40;
				aMagnetItem->mPosY = mBoard->GridToPixelY(aClosestGridItem->mGridX, aClosestGridItem->mGridY);
				aMagnetItem->mDestOffsetX = RandRangeFloat(-10.0f, 10.0f) + 10.0f;
				aMagnetItem->mDestOffsetY = RandRangeFloat(-10.0f, 10.0f);
				if (aClosestGridItem->mGridItemType == GridItemType::GRIDITEM_LADDER)
				{
					aMagnetItem->mItemType = MagnetItemType::MAGNET_ITEM_LADDER_PLACED;
					aClosestGridItem->GridItemDie();
				}
				else if (aClosestGridItem->IsGroundArmorActive())
				{
					MagnetItemType aPulledType = MagnetItemType::MAGNET_ITEM_NONE;
					if (!aClosestGridItem->PopGroundArmorMetal(aPulledType))
						return;
					aMagnetItem->mItemType = aPulledType;
					if (aClosestGridItem->GroundArmorEmpty())
						aClosestGridItem->GridItemDie();
				}
				else
				{
					return;
				}
				BeginMagnetDigestion();
			}
		}
	}
}

Coin* Plant::FindGoldMagnetTarget()
{
	Coin* aClosestCoin = nullptr;
	float aClosestDistance = 0.0f;

	for (Coin* aCoin : mBoard->mCoins)
	{
		if (aCoin->mDead)
			continue;
		if (aCoin->IsMoney() && aCoin->mCoinMotion != CoinMotion::COIN_MOTION_FROM_PRESENT && !aCoin->mIsBeingCollected && aCoin->mCoinAge >= 50)
		{
			float aDistance = Distance2D(mX + mWidth / 2, mY + mHeight / 2, aCoin->mPosX + aCoin->mWidth / 2, aCoin->mPosY + aCoin->mHeight / 2);
			if (aClosestCoin == nullptr || aDistance < aClosestDistance)
			{
				aClosestCoin = aCoin;
				aClosestDistance = aDistance;
			}
		}
	}

	return aClosestCoin;
}

void Plant::GoldMagnetFindTargets()
{
	if (GetFreeMagnetItem() == nullptr)
	{
		PVZP_ASSERT(false);
		return;
	}

	for (;;)
	{
		MagnetItem* aMagnetItem = GetFreeMagnetItem();
		if (aMagnetItem == nullptr)
			break;

		Coin* aCoin = FindGoldMagnetTarget();
		if (aCoin == nullptr)
			break;

		aMagnetItem->mPosX = aCoin->mPosX + 15.0f;
		aMagnetItem->mPosY = aCoin->mPosY + 15.0f;
		aMagnetItem->mDestOffsetX = RandRangeFloat(20.0f, 40.0f);
		aMagnetItem->mDestOffsetY = RandRangeFloat(-20.0f, 0.0f) + 20.0f;

		switch (aCoin->mType)
		{
		case CoinType::COIN_SILVER:     aMagnetItem->mItemType = MagnetItemType::MAGNET_ITEM_SILVER_COIN;   break;
		case CoinType::COIN_GOLD:       aMagnetItem->mItemType = MagnetItemType::MAGNET_ITEM_GOLD_COIN;     break;
		case CoinType::COIN_DIAMOND:    aMagnetItem->mItemType = MagnetItemType::MAGNET_ITEM_DIAMOND;       break;
		default:                        PVZP_ASSERT(false);                                                       return;
		}

		aCoin->Die();
	}
}

bool Plant::IsAGoldMagnetAboutToSuck()
{
	for (Plant* aPlant : mBoard->mPlants)
	{
		if (aPlant->mDead)
			continue;
		if (!aPlant->NotOnGround() && aPlant->mSeedType == SeedType::SEED_GOLD_MAGNET && aPlant->mState == PlantState::STATE_MAGNETSHROOM_SUCKING)
		{
			Reanimation* aBodyReanim = mApp->ReanimationGet(aPlant->mBodyReanimID);
			if (aBodyReanim->mAnimTime < 0.5f)
			{
				return true;
			}
		}
	}

	return false;
}

void Plant::UpdateGoldMagnetShroom()
{
	Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);

	bool aIsSuckingCoin = false;
	for (int i = 0; i < MAX_MAGNET_ITEMS; i++)
	{
		MagnetItem* aMagnetItem = &mMagnetItems[i];
		if (aMagnetItem->mItemType != MagnetItemType::MAGNET_ITEM_NONE)
		{
			SexyVector2 aVectorToPlant(mX + aMagnetItem->mDestOffsetX - aMagnetItem->mPosX, mY + aMagnetItem->mDestOffsetY - aMagnetItem->mPosY);
			float aDistance = aVectorToPlant.Magnitude();
			if (aDistance < 20.0f)
			{
				CoinType aCoinType;
				switch (aMagnetItem->mItemType)
				{
				case MagnetItemType::MAGNET_ITEM_SILVER_COIN:   aCoinType = CoinType::COIN_SILVER;      break;
				case MagnetItemType::MAGNET_ITEM_GOLD_COIN:     aCoinType = CoinType::COIN_GOLD;        break;
				case MagnetItemType::MAGNET_ITEM_DIAMOND:       aCoinType = CoinType::COIN_DIAMOND;     break;
				default:                                        PVZP_ASSERT(false);                           return;
				}

				int aValue = Coin::GetCoinValue(aCoinType);
				mBoard->CreditMoneyPickup(aValue);
				mBoard->mCoinsCollected += aValue;
				mApp->PlayFoley(FoleyType::FOLEY_COIN);

				aMagnetItem->mItemType = MagnetItemType::MAGNET_ITEM_NONE;
			}
			else
			{
				float aSpeed = PvzpAnimateCurveFloatTime(30.0f, 0.0f, aDistance, 0.02f, 0.05f, PvzpCurves::CURVE_LINEAR);
				aMagnetItem->mPosX += aVectorToPlant.x * aSpeed;
				aMagnetItem->mPosY += aVectorToPlant.y * aSpeed;

				aIsSuckingCoin = true;
			}
		}
	}

	if (mState == PlantState::STATE_MAGNETSHROOM_CHARGING)
	{
		if (mStateCountdown == 0)
		{
			mState = PlantState::STATE_READY;
		}
	}
	else if (mState == PlantState::STATE_MAGNETSHROOM_SUCKING)
	{
		if (aBodyReanim->ShouldTriggerTimedEvent(0.4f))
		{
			mApp->PlayFoley(FoleyType::FOLEY_MAGNETSHROOM);
			GoldMagnetFindTargets();
		}

		if (aBodyReanim->mLoopCount > 0 && !aIsSuckingCoin)
		{
			PlayIdleAnim(14.0f);
			mState = PlantState::STATE_MAGNETSHROOM_CHARGING;
			mStateCountdown = RandRangeInt(200, 300);
		}
	}
	else if (!IsAGoldMagnetAboutToSuck() && Sexy::Rand(50) == 0 && FindGoldMagnetTarget())
	{
		mBoard->ShowCoinBank();
		mState = PlantState::STATE_MAGNETSHROOM_SUCKING;
		PlayBodyReanim("anim_attract", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 12.0f);
	}
}

void Plant::RemoveEffects()
{
	mApp->RemoveParticle(mParticleID);
	mApp->RemoveReanimation(mBodyReanimID);
	mApp->RemoveReanimation(mHeadReanimID);
	mApp->RemoveReanimation(mHeadReanimID2);
	mApp->RemoveReanimation(mHeadReanimID3);
	mApp->RemoveReanimation(mLightReanimID);
	mApp->RemoveReanimation(mBlinkReanimID);
	mApp->RemoveReanimation(mSleepingReanimID);
}

void Plant::RecordDamageTakenStat(int theAmount)
{
	if (theAmount <= 0 || !mApp || !mBoard || mApp->IsIZombieLevel())
		return;
	LawnApp::CoopOperatorScope coopScope(*mApp, mCoopOperator);
	const int anOldRate = mSeedType == SEED_PUMPKINSHELL ? mBoard->ActivePlantStarEffects(SEED_PUMPKINSHELL).pumpkinAuraPercent : 0;
	mApp->RecordPlantStat(mSeedType, PlantStarStat::DamageTaken, theAmount);
	if (mSeedType == SEED_PUMPKINSHELL && mBoard->ActivePlantStarEffects(SEED_PUMPKINSHELL).pumpkinAuraPercent != anOldRate)
		mBoard->RebuildPumpkinAuras();
}

bool Plant::IsSquashInvulnerable() const
{
	return mSeedType == SeedType::SEED_SQUASH &&
		(mState == PlantState::STATE_SQUASH_LOOK ||
		 mState == PlantState::STATE_SQUASH_PRE_LAUNCH ||
		 mState == PlantState::STATE_SQUASH_RISING ||
		 mState == PlantState::STATE_SQUASH_FALLING ||
		 mState == PlantState::STATE_SQUASH_DONE_FALLING);
}

static constexpr int WallnutSelfRepairDelay = 400;
static constexpr int WallnutSelfRepairInterval = 100;
static constexpr int WallnutSelfRepairAmount = 10;

void Plant::TryWallnutThorns(int theDamageTaken)
{
	if (mSeedType != SEED_WALLNUT || theDamageTaken <= 0 || !IsInPlay() || NotOnGround() ||
		!mApp->GetRelayPerks().HasEffect(RelayPerkEffect::WallnutThorns, mSeedType))
		return;

	const auto aRules = GetWallnutThornsRules();
	mWallnutThornsDamage = static_cast<int>(std::min<int64_t>(
		static_cast<int64_t>(mWallnutThornsDamage) + theDamageTaken, aRules.damageThreshold));
	if (mWallnutThornsCooldown > 0 || mWallnutThornsDamage < aRules.damageThreshold)
		return;

	mWallnutThornsDamage = 0;
	mWallnutThornsCooldown = aRules.cooldownTicks;
	const int aFrontX = mBoard->GridToPixelX(mPlantCol, mRow) + LAWN_TILE_WIDTH / 2;
	const Rect aRange(aFrontX, mY, LAWN_TILE_WIDTH * aRules.rangeTiles, mHeight);
	const int aSourceId = static_cast<int>(mBoard->mPlants.DataArrayGetID(this));
	constexpr unsigned int aTargets = 1U << DAMAGES_GROUND;
	constexpr unsigned int aFlags = 1U << DAMAGE_AREA_OR_PIERCING;
	for (const ZombieID anId : mBoard->SnapshotZombieIds())
	{
		Zombie* aZombie = mBoard->ZombieTryToGet(anId);
		if (!aZombie || aZombie->mRow != mRow || !aZombie->EffectedByDamage(aTargets, true) ||
			GetRectOverlap(aRange, aZombie->GetZombieRect()) <= 0)
			continue;
		aZombie->TakeDamage(aRules.damage, aFlags, mSeedType, DamageTag::Normal, -1, 0, 0, -1, 0, false, aSourceId);
	}
}

int Plant::TakeDamage(int theDamage, Zombie* theAttacker, bool theIsBite, bool theOnTarget)
{
	if (theIsBite && theAttacker && mSeedType == SEED_SOLAR_SAGE && TriggerSolarSage(theAttacker)) return 0;
	if (theIsBite && BonkActive()) return 0;
	if (theIsBite && mSeedType == SEED_ICEBERG_LETTUCE && TriggerIceberg(theAttacker)) return 0;
	LawnApp::PlantOwnerScope aScope(*mApp, IsOnBoard() ? mBoard->SnowPlantOwner(this) : 0);
	LawnApp::CoopOperatorScope coopScope(*mApp, mCoopOperator);
	if (theDamage <= 0 || mDead || mSquished || IsSquashInvulnerable() || (mBoard && mBoard->IsGoldenFlowerPot(this)))
		return 0;
	if (!theOnTarget && mSeedType != SeedType::SEED_PUMPKINSHELL && IsInPlay())
	{
		if (Plant* aPumpkin = mBoard->LivePumpkinAt(mPlantCol, mRow))
			return aPumpkin->TakeDamage(theDamage, theAttacker, theIsBite);
	}
	if (mSeedType == SEED_GARLIC)
	{
		mGarlicOutOfCombatTimer = GarlicStars::OutOfCombatDuration;
		mGarlicRegenTickTimer = GarlicStars::RegenInterval;
	}

	// Calm mind: regular damage taken while fully hidden is reduced through the
	// multiplicative reduction zone. Special instant-kill mechanics (gargantuar
	// smash, vehicle crush) bypass TakeDamage via Squish() and are unaffected.
	if (mSeedType == SeedType::SEED_SCAREDYSHROOM && mState == PlantState::STATE_SCAREDYSHROOM_SCARED)
	{
		const int aReducePercent = ActiveStarEffects().hideDamageReducePercent;
		if (aReducePercent > 0)
		{
			const double aRemaining = AttributeResolution::ResolveDamageReduction((100.0 - aReducePercent) / 100.0);
			theDamage = std::max(1, static_cast<int>(std::lround(theDamage * aRemaining)));
		}
	}
	if (mSeedType == SeedType::SEED_TALLNUT && (theIsBite || postBreakDRTimer > 0))
	{
		const PlantStarTier aStar = ActiveStarEffects();
		const double aBiteRatio = theIsBite ? 1.0 - aStar.tallnutBiteReductionPercent / 100.0 : 1.0;
		const double aBreakRatio = postBreakDRTimer > 0 ? 1.0 - aStar.tallnutBreakReductionPercent / 100.0 : 1.0;
		const double aRemaining = AttributeResolution::ResolveDamageReduction(aBiteRatio * aBreakRatio);
		// Carry fractions between hits so repeated 4-point bites keep the configured reduction.
		constexpr int aScale = TallnutStars::DamageRemainderScale;
		const int64_t aScaledDamage = std::llround(theDamage * aRemaining * aScale) + mTallnutDamageRemainder;
		theDamage = static_cast<int>(aScaledDamage / aScale);
		mTallnutDamageRemainder = static_cast<int>(aScaledDamage % aScale);
		if (theDamage == 0)
			return 0;
	}

	return ApplyDamageToLayer(theDamage, theAttacker);
}

// Already resolved damage on this plant only, with the usual break and death callbacks.
int Plant::ApplyDamageToLayer(int theDamage, Zombie* theAttacker)
{
	if (mArmorHealth > 0)
	{
		const int aAbsorbed = std::min(mArmorHealth, theDamage);
		RecordDamageTakenStat(aAbsorbed);
		mArmorHealth -= aAbsorbed;
		mRecentlyEatenCountdown = 50;
		mEatenFlashCountdown = std::max(mEatenFlashCountdown, 25);
		if (mArmorHealth <= 0)
		{
			mArmorHealth = 0;
			OnArmorBroken(theAttacker);
		}
		else if (mSeedType == SEED_WALLNUT && IsInPlay() &&
			mApp->GetRelayPerks().HasEffect(RelayPerkEffect::WallnutSelfRepair, mSeedType))
		{
			mWallnutArmorRegenTimer = RelayPerkNumber("wallnut-self-repair", "delayTicks", WallnutSelfRepairDelay, 1, 10000);
		}
		TryWallnutThorns(aAbsorbed);
		return aAbsorbed;
	}

	const int aAbsorbed = std::min(std::max(mPlantHealth, 0), theDamage);
	RecordDamageTakenStat(aAbsorbed);
	mPlantHealth -= theDamage;
	if (mPlantHealth <= 0 && aAbsorbed > 0)
		RefundDestroyedPlantSun(theAttacker);
	if (mSeedType == SeedType::SEED_PUMPKINSHELL && mPlantHealth <= 0 && IsInPlay())
		mBoard->RefreshPumpkinAuraAt(mPlantCol, mRow);
	if (mSeedType == SeedType::SEED_FLOWERPOT && mPlantHealth <= 0 && IsInPlay())
		mBoard->RemoveFlowerPotSupport(this);
	TryWallnutThorns(aAbsorbed);
	return aAbsorbed;
}

void Plant::BreakArmor(Zombie* theAttacker)
{
	if (mArmorHealth <= 0 || mDead)
		return;
	const int anArmorLost = mArmorHealth;
	RecordDamageTakenStat(anArmorLost);
	mArmorHealth = 0;
	mEatenFlashCountdown = std::max(mEatenFlashCountdown, 25);
	OnArmorBroken(theAttacker);
	TryWallnutThorns(anArmorLost);
}

void Plant::OnArmorBroken(Zombie* theAttacker)
{
	mWallnutArmorRegenTimer = 0;
	if (!mBoard || !mApp)
		return;

	mApp->PlayFoley(FoleyType::FOLEY_SHIELD_HIT);

	const PlantStarTier aStar = ActiveStarEffects();
	if (aStar.pumpkinBreakStunTicks > 0)
	{
		const int aCenter = mBoard->GridToPixelX(mPlantCol, mRow) + LAWN_TILE_WIDTH / 2;
		for (Zombie* aZombie : mBoard->mZombies)
		{
			if (aZombie->mRow != mRow || aZombie->IsDeadOrDying() || !aZombie->EffectedByDamage(127U, true))
				continue;
			const Rect aBounds = aZombie->GetZombieRect();
			if (std::abs(aBounds.mX + aBounds.mWidth / 2 - aCenter) <= PumpkinStars::StunRangePx)
				aZombie->ApplyPlantStun(aStar.pumpkinBreakStunTicks);
		}
	}
	if (aStar.tallnutBreakHealPercent > 0)
	{
		const int aHeal = static_cast<int>(static_cast<int64_t>(mPlantMaxHealth) * aStar.tallnutBreakHealPercent / 100);
		mPlantHealth += std::min(aHeal, std::max(0, mPlantMaxHealth - mPlantHealth));
		mTallnutDamageRemainder = 0;
		postBreakDRTimer = TallnutStars::PostBreakDuration;
	}
	if (aStar.armorBreakShockwave)
	{
		const int aTileLeft = mBoard->GridToPixelX(mPlantCol, mRow);
		const Rect aShockRect(aTileLeft, mY, 160, mHeight);

		for (const ZombieID anId : mBoard->SnapshotZombieIds())
		{
			Zombie* aZombie = mBoard->ZombieTryToGet(anId);
			if (!aZombie || aZombie->mDead || aZombie->IsDeadOrDying() || aZombie->mRow != mRow)
				continue;
			if (!aZombie->EffectedByDamage(127))
				continue;
			if (GetRectOverlap(aShockRect, aZombie->GetZombieRect()) < 0)
				continue;

			aZombie->TakeDamage(ResolveDamage(500, 1.0, aZombie, 0U), 0U, mSeedType);

			const bool aIsVehicle = aZombie->mZombieType == ZombieType::ZOMBIE_ZAMBONI ||
				aZombie->mZombieType == ZombieType::ZOMBIE_CATAPULT;
			const bool aCanKnockback = !aIsVehicle &&
				aZombie->mZombieType != ZombieType::ZOMBIE_BOSS &&
				aZombie->mZombieType != ZombieType::ZOMBIE_PUPPETEER &&
				aZombie->mZombieType != ZombieType::ZOMBIE_BUNGEE &&
				!aZombie->IsDeadOrDying();
			if (aCanKnockback)
			{
				aZombie->ApplyKnockback(std::min(aZombie->mPosX + 120.0f, 820.0f));
			}
		}

		mBoard->ShakeBoard(2, -2);
	}
}

void Plant::Squish(const Zombie* theAttacker)
{
	if (NotOnGround() || mBoard->IsGoldenFlowerPot(this))
		return;

	if (!mIsAsleep)
	{
		if (mSeedType == SeedType::SEED_CHERRYBOMB || mSeedType == SeedType::SEED_JALAPENO ||
			mSeedType == SeedType::SEED_DOOMSHROOM || mSeedType == SeedType::SEED_ICESHROOM)
		{
			DoSpecial();
			return;
		}
		else if (mSeedType == SeedType::SEED_POTATOMINE && mState != PlantState::STATE_NOTREADY)
		{
			DoSpecial();
			return;
		}
	}

	if (mSeedType == SeedType::SEED_SQUASH && mState != PlantState::STATE_NOTREADY)
		return;

	mRenderOrder = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_GRAVE_STONE, mRow, 8);
	if (theAttacker)
		RefundDestroyedPlantSun(theAttacker);
	mSquished = true;
	if (mBoard)
	{
		const auto plantId = static_cast<PlantID>(mBoard->mPlants.DataArrayTryGetID(this));
		if (plantId != PlantID::PLANTID_NULL)
		{
			if (mSeedType == SEED_SOLAR_SAGE)
			{
				if (auto* st = SolarSageSideTable::Find(mBoard))
					st->casts.erase(plantId);
			}
			MeteorShowerSideTable::ClearPendingBarrage(mBoard, plantId);
		}
	}
	mDisappearCountdown = 500;
	mApp->PlayFoley(FoleyType::FOLEY_SQUISH);
	RemoveEffects();
	if (IsOnBoard() && mSeedType == SeedType::SEED_LILYPAD)
		mBoard->RefreshLilypadAurasAround(mPlantCol, mRow);
	if (IsOnBoard() && mSeedType == SeedType::SEED_PLANTERN)
		mBoard->RefreshPlanternAuras(mPlantCol, mRow);
	if (IsOnBoard() && mSeedType == SeedType::SEED_PUMPKINSHELL)
		mBoard->RefreshPumpkinAuraAt(mPlantCol, mRow);
	if (IsInPlay() && mSeedType == SEED_FLOWERPOT)
		mBoard->RemoveFlowerPotSupport(this);

	GridItem* aLadder = mBoard->GetLadderAt(mPlantCol, mRow);
	if (aLadder)
	{
		aLadder->GridItemDie();
	}

	if (mApp->IsIZombieLevel())
	{
		mBoard->mChallenge->IZombiePlantDropRemainingSun(this);
	}
}

void Plant::UpdateBowling()
{
	Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
	if (aBodyReanim && aBodyReanim->TrackExists("_ground"))
	{
		float aSpeed = aBodyReanim->GetTrackVelocity("_ground");
		if (mSeedType == SeedType::SEED_GIANT_WALLNUT)
		{
			aSpeed *= 2;
		}

		mX -= aSpeed;
		if (mX > 800)
			Die();
	}

	if (mState == PlantState::STATE_BOWLING_UP)
	{
		mY -= 2;
	}
	else if (mState == PlantState::STATE_BOWLING_DOWN)
	{
		mY += 2;
	}
	int aDistToGrid = mBoard->GridToPixelY(0, mRow) - mY;
	if (aDistToGrid < -2 || aDistToGrid > 2)
		return;

	PlantState aNewState = mState;
	if (mState == PlantState::STATE_BOWLING_UP && mRow <= 0)
	{
		aNewState = PlantState::STATE_BOWLING_DOWN;
	}
	else if (mState == PlantState::STATE_BOWLING_DOWN && mRow >= 4)
	{
		aNewState = PlantState::STATE_BOWLING_UP;
	}

	Zombie* aZombie = FindTargetZombie(mRow, PlantWeapon::WEAPON_PRIMARY);
	if (aZombie)
	{
		int aPosX = mX + mWidth / 2;
		int aPosY = mY + mHeight / 2;

		if (mSeedType == SeedType::SEED_EXPLODE_O_NUT)
		{
			mApp->PlayFoley(FoleyType::FOLEY_CHERRYBOMB);
			mApp->PlaySample(SOUND_BOWLINGIMPACT2);

			int aDamageRangeFlags = GetDamageRangeFlags(PlantWeapon::WEAPON_PRIMARY) | 32U;
			mBoard->KillAllZombiesInRadius(mRow, aPosX, aPosY, 90, 1, true, aDamageRangeFlags, 1800, mSeedType,
				1.0, FlowerPotDamagePercent() + ImitaterBoostPercent() + mSlotMachinePercent, mStarLevelOverride, DamageTag::Explosive, 0,
				static_cast<int>(mBoard->mPlants.DataArrayGetID(this)));
			mApp->AddPvzpParticle(aPosX, aPosY, static_cast<int>(RenderLayer::RENDER_LAYER_TOP), ParticleEffect::PARTICLE_POWIE);
			mBoard->ShakeBoard(3, -4);

			Die();

			return;
		}

		mApp->PlayFoley(FoleyType::FOLEY_BOWLINGIMPACT);
		mBoard->ShakeBoard(1, -2);

		constexpr unsigned int aHitFlags = 1U << DamageFlags::DAMAGE_CAN_PLANT_CRIT;
		const int aSourceId = static_cast<int>(mBoard->mPlants.DataArrayGetID(this));
		const bool aFullHit = mSeedType == SeedType::SEED_GIANT_WALLNUT ||
			(aZombie->mShieldType == ShieldType::SHIELDTYPE_DOOR && mState != PlantState::STATE_NOTREADY);
		const bool aShieldOnly = !aFullHit && aZombie->mShieldType != ShieldType::SHIELDTYPE_NONE;
		const bool aHelmOnly = !aFullHit && !aShieldOnly && (aZombie->mHelmHealth > 0 || aZombie->mExtraHelmHealth > 0);
		if (aZombie->UsesLayeredArmor() || (!aShieldOnly && !aHelmOnly))
		{
			aZombie->TakeDamage(ResolveDamage(aShieldOnly ? 400 : aHelmOnly ? 900 : 1800, 1.0, aZombie, aHitFlags), aHitFlags, mSeedType, DamageTag::Normal,
				-1, 0, 0, -1, 0, false, aSourceId);
		}
		else
		{
			int aDamage = ResolveDamage(aShieldOnly ? 400 : 900, 1.0, aZombie, aHitFlags);
			const bool aCritical = aZombie->TryPlantDamageCrit(aDamage, aHitFlags, mSeedType, DamageTag::Normal, -1, nullptr, aSourceId);
			if (aShieldOnly)
				aZombie->TakeShieldDamage(aDamage, aHitFlags, mSeedType);
			else
			{
				if (aZombie->mHelmType == HelmType::HELMTYPE_PAIL)
					mApp->PlayFoley(FoleyType::FOLEY_SHIELD_HIT);
				else if (aZombie->mHelmType == HelmType::HELMTYPE_TRAFFIC_CONE)
					mApp->PlayFoley(FoleyType::FOLEY_PLASTIC_HIT);
				aZombie->TakeHelmDamage(aDamage, aHitFlags, mSeedType);
			}
			if (aCritical)
				aZombie->NotifyPlantDamageCrit(mSeedType, aSourceId, aDamage);
		}

		if ((!mApp->IsFirstTimeAdventureMode() || mApp->mPlayerInfo->GetLevel() > 10) && mSeedType == SeedType::SEED_WALLNUT &&
			!mApp->IsAugmentTestLootBlocked())
		{
			mLaunchCounter++;
			if (mLaunchCounter == 2)
			{
				mApp->PlayFoley(FoleyType::FOLEY_SPAWN_SUN);
				mBoard->AddCoin(aPosX, aPosY, CoinType::COIN_SILVER, CoinMotion::COIN_MOTION_COIN);
			}
			else if (mLaunchCounter == 3)
			{
				mApp->PlayFoley(FoleyType::FOLEY_SPAWN_SUN);
				mBoard->AddCoin(aPosX - 5.0f, aPosY, CoinType::COIN_SILVER, CoinMotion::COIN_MOTION_COIN);
				mBoard->AddCoin(aPosX + 5.0f, aPosY, CoinType::COIN_SILVER, CoinMotion::COIN_MOTION_COIN);
			}
			else if (mLaunchCounter == 4)
			{
				mApp->PlayFoley(FoleyType::FOLEY_SPAWN_SUN);
				mBoard->AddCoin(aPosX - 10.0f, aPosY, CoinType::COIN_SILVER, CoinMotion::COIN_MOTION_COIN);
				mBoard->AddCoin(aPosX, aPosY, CoinType::COIN_SILVER, CoinMotion::COIN_MOTION_COIN);
				mBoard->AddCoin(aPosX + 10.0f, aPosY, CoinType::COIN_SILVER, CoinMotion::COIN_MOTION_COIN);
			}
			else if (mLaunchCounter >= 5)
			{
				mApp->PlayFoley(FoleyType::FOLEY_SPAWN_SUN);
				mBoard->AddCoin(aPosX, aPosY, CoinType::COIN_GOLD, CoinMotion::COIN_MOTION_COIN);
				ReportAchievement::GiveAchievement(mApp, RollSomeHeads, true);
			}
		}

		if (mSeedType != SeedType::SEED_GIANT_WALLNUT)
		{
			if (mRow == 4 || mState == PlantState::STATE_BOWLING_DOWN)
			{
				aNewState = PlantState::STATE_BOWLING_UP;
			}
			else if (mRow == 0 || mState == PlantState::STATE_BOWLING_UP)
			{
				aNewState = PlantState::STATE_BOWLING_DOWN;
			}
			else
			{
				aNewState = Sexy::Rand(2) ? PlantState::STATE_BOWLING_UP : PlantState::STATE_BOWLING_DOWN;
			}
		}
	}

	if (aNewState == PlantState::STATE_BOWLING_UP)
	{
		mRow--;
		mState = PlantState::STATE_BOWLING_UP;
		mRenderOrder = CalcRenderOrder();
	}
	else if (aNewState == PlantState::STATE_BOWLING_DOWN)
	{
		mState = PlantState::STATE_BOWLING_DOWN;
		mRenderOrder = CalcRenderOrder();
		mRow++;
	}
}

void Plant::UpdateGarlicRegen()
{
	if (mGarlicOutOfCombatTimer > 0)
	{
		--mGarlicOutOfCombatTimer;
		return;
	}
	if (mPlantHealth <= 0 || mPlantHealth >= mPlantMaxHealth ||
		!ActiveStarEffects().garlicRegen)
		return;

	if (mGarlicRegenTickTimer > 0 && --mGarlicRegenTickTimer > 0)
		return;
	mPlantHealth += std::min(GarlicStars::RegenHealth, mPlantMaxHealth - mPlantHealth);
	mGarlicRegenTickTimer = GarlicStars::RegenInterval;
}

void Plant::UpdateWallnutArmorRegen()
{
	if (mWallnutArmorRegenTimer <= 0 || --mWallnutArmorRegenTimer > 0)
		return;
	if (mPlantHealth <= 0 || !mApp->GetRelayPerks().HasEffect(RelayPerkEffect::WallnutSelfRepair, mSeedType))
		return;

	mArmorHealth = AttributeResolution::RestoreExistingArmor(mArmorHealth, mArmorMaxHealth, RelayPerkNumber("wallnut-self-repair", "amount", WallnutSelfRepairAmount, 0, 100000));
	if (mArmorHealth > 0 && mArmorHealth < mArmorMaxHealth)
		mWallnutArmorRegenTimer = RelayPerkNumber("wallnut-self-repair", "intervalTicks", WallnutSelfRepairInterval, 1, 10000);
}

void Plant::UpdateAbilities(bool theRateTick, bool theParalyzed)
{
	if (!IsInPlay())
		return;

	if (mState == PlantState::STATE_DOINGSPECIAL || mSquished)
	{
		mDisappearCountdown--;
		if (mDisappearCountdown < 0)
		{
			Die();
			return;
		}
	}

	if (mCriticalRhythmTicks > 0 && --mCriticalRhythmTicks == 0)
	{
		const int anOldRate = CriticalRhythmSpeedPercent();
		mCriticalRhythmStacks = 0;
		RescaleRateTimers(anOldRate, 0);
	}
	if (caffeineTimer > 0 && --caffeineTimer == 0)
	{
		mCaffeineDamagePercent = 0;
		RescaleRateTimers(CoffeeBeanStars::RatePercent, 0);
	}
	if (mWakeUpCounter > 0)
	{
		mWakeUpCounter--;
		if (mWakeUpCounter == 60)
		{
			mApp->PlayFoley(FoleyType::FOLEY_WAKEUP);
		}
		if (mWakeUpCounter == 0)
		{
			SetSleeping(false);
		}
	}

	if (mIsAsleep || mSquished || mOnBungeeState != PlantOnBungeeState::NOT_ON_BUNGEE)
		return;

	if (mSeedType == SEED_GARLIC)
		UpdateGarlicRegen();
	else if (mSeedType == SEED_WALLNUT)
	{
		UpdateWallnutArmorRegen();
		if (mWallnutThornsCooldown > 0)
			--mWallnutThornsCooldown;
	}

	if (postBreakDRTimer > 0)
		--postBreakDRTimer;
	const bool aShooter = mSubclass == PlantSubClass::SUBCLASS_SHOOTER || mSeedType == SEED_COBCANNON ||
		mSeedType == SEED_CACTUS || mSeedType == SEED_SCAREDYSHROOM;
	const bool aShooterTick = !aShooter || (theRateTick && !theParalyzed);
	if (aShooterTick)
		UpdateShooting();

	const bool aScorePrepFrozen = mBoard && mBoard->IsRelayScorePrep();
	if (mStateCountdown > 0 && aShooterTick &&
		!(aScorePrepFrozen && (mSeedType == SeedType::SEED_POTATOMINE ||
			mSeedType == SeedType::SEED_CHOMPER || mSeedType == SeedType::SEED_COBCANNON ||
			mSeedType == SeedType::SEED_IMITATER || mSeedType == SeedType::SEED_MARIGOLD)))
		mStateCountdown--;

	if (mApp->IsWallnutBowlingLevel())
	{
		UpdateBowling();
		return;
	}

	if (mSeedType == SeedType::SEED_SQUASH)                                                     UpdateSquash();
	else if (mSeedType == SeedType::SEED_DOOMSHROOM)                                            UpdateDoomShroom();
	else if (mSeedType == SeedType::SEED_ICESHROOM)                                             UpdateIceShroom();
	else if (mSeedType == SeedType::SEED_CHOMPER)                                               { if (!aScorePrepFrozen) UpdateChomper(); }
	else if (mSeedType == SeedType::SEED_BLOVER)                                                UpdateBlover();
	else if (mSeedType == SeedType::SEED_FLOWERPOT)                                             UpdateFlowerPot();
	else if (mSeedType == SeedType::SEED_LILYPAD)                                               UpdateLilypad();
	else if (mSeedType == SeedType::SEED_IMITATER)                                              { if (!aScorePrepFrozen) UpdateImitater(); }
	else if (mSeedType == SeedType::SEED_INSTANT_COFFEE)                                        UpdateCoffeeBean();
	else if (mSeedType == SeedType::SEED_UMBRELLA)                                              UpdateUmbrella();
	else if (mSeedType == SeedType::SEED_COBCANNON && aShooterTick)                             { if (!aScorePrepFrozen) UpdateCobCannon(); }
	else if (mSeedType == SeedType::SEED_CACTUS && aShooterTick)                                UpdateCactus();
	else if (mSeedType == SeedType::SEED_MAGNETSHROOM)                                          UpdateMagnetShroom();
	else if (mSeedType == SeedType::SEED_GOLD_MAGNET)                                           UpdateGoldMagnetShroom();
	else if (mSeedType == SeedType::SEED_SUNSHROOM)
	{
		if (theRateTick)
			UpdateSunShroom();
	}
	else if (MakesSun() || mSeedType == SeedType::SEED_MARIGOLD)
	{
		if (theRateTick)
			UpdateProductionPlant();
	}
	else if (mSeedType == SeedType::SEED_GRAVEBUSTER)                                           UpdateGraveBuster();
	else if (mSeedType == SeedType::SEED_TORCHWOOD)                                             UpdateTorchwood();
	else if (mSeedType == SeedType::SEED_PLANTERN)                                              UpdatePlantern();
	else if (mSeedType == SEED_LIGHTNING_REED && !mSquished && theRateTick && !theParalyzed) UpdateLightningReed();
	else if (mSeedType == SEED_SNAPDRAGON && !mSquished && theRateTick && !theParalyzed) UpdateSnapdragon();
	else if (mSeedType == SEED_BONKCHOY && !mSquished) UpdateBonk(theRateTick && !theParalyzed);
	else if (mSeedType == SEED_SOLAR_SAGE) UpdateSolarSage();
	else if (mSeedType == SEED_ICEBERG_LETTUCE) UpdateIceberg();
	else if (mSeedType == SeedType::SEED_POTATOMINE)                                            { if (!aScorePrepFrozen) UpdatePotato(); }
	else if ((mSeedType == SeedType::SEED_SPIKEWEED || mSeedType == SeedType::SEED_SPIKEROCK) && theRateTick && !theParalyzed)    UpdateSpikeweed();
	else if (mSeedType == SeedType::SEED_TANGLEKELP)                                            UpdateTanglekelp();
	else if (mSeedType == SeedType::SEED_SCAREDYSHROOM && aShooterTick)                                         UpdateScaredyShroom();

	if (mSubclass == PlantSubClass::SUBCLASS_SHOOTER && aShooterTick)
	{
		UpdateShooter();
	}
	if (mDoSpecialCountdown > 0)
	{
		mDoSpecialCountdown--;
		if (mDoSpecialCountdown == 0)
		{
			DoSpecial();
		}
	}
}

bool Plant::IsUpgradableTo(SeedType theUpgradedType)
{
	if (mBoard && mBoard->IsGoldenSunflower(this))
		return false;
	if (theUpgradedType == SeedType::SEED_GOLD_MAGNET && mSeedType == SeedType::SEED_MAGNETSHROOM)
	{
		return true;
	}
	return false;
}

void Plant::UpdateReanimColor()
{
	if (!IsOnBoard())
		return;

	Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
	if (aBodyReanim == nullptr)
		return;

	SeedType aSeedType = mBoard->GetSeedTypeInCursor();
	Color aColorOverride;

	bool isOnGlove = false;
	if (mBoard->mCursorObject->mCursorType == CursorType::CURSOR_TYPE_PLANT_FROM_GLOVE)
	{
		Plant* aPlant = mBoard->mPlants.DataArrayTryToGet(static_cast<unsigned int>(mBoard->mCursorObject->mGlovePlantID));
		if (aPlant && aPlant->mPlantCol == mPlantCol && aPlant->mRow == mRow)
		{
			isOnGlove = true;
		}
	}

	if (isOnGlove)
	{
		aColorOverride = Color(128, 128, 128);
	}
	else if (IsUpgradableTo(aSeedType) && mBoard->CanPlantAt(mPlantCol, mRow, aSeedType) == PLANTING_OK)
	{
		aColorOverride = GetFlashingColor(mBoard->mMainCounter, 90);
	}
	else if (mSeedType == SeedType::SEED_EXPLODE_O_NUT)
	{
		aColorOverride = Color(255, 64, 64);
	}
	else
	{
		aColorOverride = Color(255, 255, 255);
	}

	if (caffeineTimer > 0 && aColorOverride == Color::White)
		aColorOverride = Color(255, 248, 205);
	if (mBoard->IsGoldenSunflower(this) || mBoard->IsGoldenFlowerPot(this))
		aColorOverride = Color(255, 216, 91);
	if (IsOnBoard() && mBoard->IsPlantBurning(this))
		aColorOverride = Color(255, 120 + mBoard->mMainCounter % 40, 65);
	else if (mReflectedStatus.paralysisTicks > 0)
		aColorOverride = GetFlashingColor(mBoard->mMainCounter, 20);
	else if (mReflectedStatus.slowTicks > 0)
		aColorOverride = Color(152, 201, 255);
	else if (mReflectedStatus.burn.ticks > 0)
		aColorOverride = Color(255, 170, 112);
	else if (mReflectedStatus.IsActive())
		aColorOverride = Color(204, 156, 240);
	aBodyReanim->mColorOverride = aColorOverride;

	if (mHighlighted)
	{
		aBodyReanim->mExtraAdditiveColor = Color(255, 255, 255, 196);
		aBodyReanim->mEnableExtraAdditiveDraw = true;
		if (mImitaterType == SeedType::SEED_IMITATER)
		{
			aBodyReanim->mExtraAdditiveColor = Color(255, 255, 255, 92);
		}
	}
	else if (mBeghouledFlashCountdown > 0)
	{
		int anAlpha = PvzpAnimateCurve(50, 0, mBeghouledFlashCountdown % 50, 1, 128, PvzpCurves::CURVE_BOUNCE);
		aBodyReanim->mExtraAdditiveColor = Color(255, 255, 255, anAlpha);
		aBodyReanim->mEnableExtraAdditiveDraw = true;
	}
	else if (mEatenFlashCountdown > 0)
	{
		int aGrayness = std::clamp(mEatenFlashCountdown * 3, 0, mImitaterType == SeedType::SEED_IMITATER ? 128 : 255);
		aBodyReanim->mExtraAdditiveColor = Color(aGrayness, aGrayness, aGrayness);
		aBodyReanim->mEnableExtraAdditiveDraw = true;
	}
	else if (mSeedType == SEED_SNAPDRAGON && IsSnapdragonBurstReady())
	{
		const int aAlpha = PvzpAnimateCurve(60, 0, mBoard->mMainCounter % 60, 28, 96, PvzpCurves::CURVE_BOUNCE);
		aBodyReanim->mExtraAdditiveColor = Color(255, 140, 40, aAlpha);
		aBodyReanim->mEnableExtraAdditiveDraw = true;
	}
	else
	{
		aBodyReanim->mEnableExtraAdditiveDraw = false;
	}

	if (mBeghouledFlashCountdown > 0)
	{
		int anAlpha = PvzpAnimateCurve(50, 0, mBeghouledFlashCountdown % 50, 1, 128, PvzpCurves::CURVE_BOUNCE);
		aBodyReanim->mExtraOverlayColor = Color(255, 255, 255, anAlpha);
		aBodyReanim->mEnableExtraOverlayDraw = true;
	}
	else
	{
		aBodyReanim->mEnableExtraOverlayDraw = false;
	}

	aBodyReanim->PropogateColorToAttachments();
}

bool Plant::IsOnBoard()
{
	if (!mIsOnBoard)
		return false;

	PVZP_ASSERT(mBoard);
	return true;
}

bool Plant::IsInPlay()
{
	return IsOnBoard() && mApp->mGameMode != GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN && mApp->mGameMode != GameMode::GAMEMODE_TREE_OF_WISDOM;
}

Plant::VisualTransform Plant::ComputeVisualTransform(SeedType seed, PlantState state,
	bool isCompressedCob, bool isMiniCherry, bool isBigTime,
	float graveBusterSinkPx, float wakeUpCounter)
{
	VisualTransform vt{};
	if (seed == SEED_COBCANNON && isCompressedCob)
	{
		vt.scaleX = CobCannonTuning::CompressedScaleX;
		vt.offsetX += CobCannonTuning::CompressedOffsetX;
	}
	if (isMiniCherry)
	{
		vt.scaleX = vt.scaleY = 0.65f;
		// Center the left cherry on the tile and keep its base near the ground.
		vt.offsetX += 25.0f;
		vt.offsetY += 22.0f;
	}
	if (isBigTime &&
		(seed == SeedType::SEED_WALLNUT || seed == SeedType::SEED_SUNFLOWER || seed == SeedType::SEED_MARIGOLD))
	{
		vt.scaleX = 1.5f;
		vt.scaleY = 1.5f;
		vt.offsetX -= 20.0f;
		vt.offsetY -= 40.0f;
	}
	if (seed == SeedType::SEED_GIANT_WALLNUT)
	{
		vt.scaleX = 2.0f;
		vt.scaleY = 2.0f;
		vt.offsetX -= 76.0f;
		vt.offsetY -= 64.0f;
	}
	if (seed == SeedType::SEED_INSTANT_COFFEE)
	{
		vt.scaleX = 0.8f;
		vt.scaleY = 0.8f;
		vt.offsetX += 12.0f;
		vt.offsetY += 10.0f;
	}
	if (seed == SeedType::SEED_POTATOMINE)
	{
		vt.scaleX = 0.8f;
		vt.scaleY = 0.8f;
		vt.offsetX += 12.0f;
		vt.offsetY += 12.0f;
	}
	if (state == PlantState::STATE_GRAVEBUSTER_EATING)
	{
		vt.offsetY += graveBusterSinkPx;
	}
	if (wakeUpCounter > 0.0f)
	{
		const float aScaleFactor = PvzpAnimateCurveFloat(70, 0, static_cast<int>(std::lround(wakeUpCounter)),
			1.0f, 0.8f, PvzpCurves::CURVE_EASE_SIN_WAVE);
		vt.scaleY *= aScaleFactor;
		vt.offsetY += 80.0f - 80.0f * aScaleFactor;
	}
	if (seed == SeedType::SEED_LEFTPEATER)
	{
		vt.offsetX += 80.0f * vt.scaleX;
		vt.scaleX *= -1.0f;
	}
	return vt;
}

void Plant::UpdateReanim(bool theAdvanceAnimation)
{
	Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
	if (aBodyReanim == nullptr)
		return;

	UpdateReanimColor();

	if (mIsMiniCherry)
	{
		aBodyReanim->AssignRenderGroupToPrefix("CherryBomb_right", RENDER_GROUP_HIDDEN);
		aBodyReanim->AssignRenderGroupToTrack("CherryBomb_leaf3", RENDER_GROUP_HIDDEN);
	}
	const float aGraveSink = mState == PlantState::STATE_GRAVEBUSTER_EATING
		? PvzpAnimateCurveFloat(mGraveBusterDuration, 0, mStateCountdown, 0.0f, 30.0f, PvzpCurves::CURVE_LINEAR)
		: 0.0f;
	const VisualTransform aTransform = ComputeVisualTransform(
		mSeedType,
		mState,
		mSeedType == SEED_COBCANNON && IsInPlay() && mBoard && mBoard->IsCobCannonCompressed(),
		mIsMiniCherry,
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BIG_TIME,
		aGraveSink,
		static_cast<float>(mWakeUpCounter));
	float aOffsetX = mShakeOffsetX + aTransform.offsetX;
	float aOffsetY = PlantDrawHeightOffset(mBoard, this, mSeedType, mPlantCol, mRow) + aTransform.offsetY;
	float aScaleX = aTransform.scaleX;
	float aScaleY = aTransform.scaleY;

	if (theAdvanceAnimation)
		aBodyReanim->Update();

	if (mPottedPlantIndex != -1)
	{
		PottedPlant* aPottedPlant = &mApp->mPlayerInfo->mPottedPlant[mPottedPlantIndex];

		if (aPottedPlant->mFacing == PottedPlant::FacingDirection::FACING_LEFT)
		{
			aOffsetX += 80.0f * aScaleX;
			aScaleX *= -1.0f;
		}

		float aOffsetXStart, aOffsetXEnd;
		float aOffsetYStart, aOffsetYEnd;
		float aScaleStart, aScaleEnd;
		if (aPottedPlant->mPlantAge == PottedPlantAge::PLANTAGE_SMALL)
		{
			aOffsetXStart = 20.0f;
			aOffsetXEnd = 20.0f;
			aOffsetYStart = 40.0f;
			aOffsetYEnd = 40.0f;
			aScaleStart = 0.5f;
			aScaleEnd = 0.5f;
		}
		else if (aPottedPlant->mPlantAge == PottedPlantAge::PLANTAGE_MEDIUM)
		{
			aOffsetXStart = 20.0f;
			aOffsetXEnd = 10.0f;
			aOffsetYStart = 40.0f;
			aOffsetYEnd = 20.0f;
			aScaleStart = 0.5f;
			aScaleEnd = 0.75f;
		}
		else
		{
			aOffsetXStart = 10.0f;
			aOffsetXEnd = 0.0f;
			aOffsetYStart = 20.0f;
			aOffsetYEnd = 0.0f;
			aScaleStart = 0.75f;
			aScaleEnd = 1.0f;
		}

		float aAnimatedOffsetX = PvzpAnimateCurveFloat(100, 0, mStateCountdown, aOffsetXStart, aOffsetXEnd, PvzpCurves::CURVE_LINEAR);
		float aAnimatedOffsetY = PvzpAnimateCurveFloat(100, 0, mStateCountdown, aOffsetYStart, aOffsetYEnd, PvzpCurves::CURVE_LINEAR);
		float aAnimatedScale = PvzpAnimateCurveFloat(100, 0, mStateCountdown, aScaleStart, aScaleEnd, PvzpCurves::CURVE_LINEAR);

		aOffsetX += aAnimatedOffsetX * aScaleX;
		aOffsetY += aAnimatedOffsetY * aScaleY;
		aScaleX *= aAnimatedScale;
		aScaleY *= aAnimatedScale;
		aOffsetX += mApp->mZenGarden->ZenPlantOffsetX(aPottedPlant);
		aOffsetY += mApp->mZenGarden->PlantPottedDrawHeightOffset(mSeedType, aScaleY);
	}

	aBodyReanim->SetPosition(aOffsetX, aOffsetY);
	aBodyReanim->OverrideScale(aScaleX, aScaleY);
}

void Plant::Update()
{
	LawnApp::PlantOwnerScope aScope(*mApp, IsOnBoard() ? mBoard->SnowPlantOwner(this) : 0);
	LawnApp::CoopOperatorScope coopScope(*mApp, mCoopOperator);
	bool doUpdate = false;
	if (IsOnBoard() && mApp->mGameScene == GameScenes::SCENE_LEVEL_INTRO && mApp->IsWallnutBowlingLevel())
		doUpdate = true;
	else if (IsOnBoard() && mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
		doUpdate = true;
	else if (IsOnBoard() && mBoard->mCutScene->ShouldRunUpsellBoard())
		doUpdate = true;
	else if (!IsOnBoard() || mApp->mGameScene == GameScenes::SCENE_PLAYING)
		doUpdate = true;

	if (doUpdate)
	{
		if (!(IsOnBoard() && mBoard->IsRelayStageClear()))
		{
			if (const int aDamage = mReflectedStatus.AdvanceDamage(); aDamage > 0)
			{
				if (TakeDamage(aDamage, nullptr, false, true) > 0 && mPlantHealth <= 0)
				{
					Die();
					return;
				}
			}
		}
		const bool aParalyzed = mReflectedStatus.paralysisTicks > 0;
		if (aParalyzed)
			--mReflectedStatus.paralysisTicks;
		bool aRateTick = true;
		if (mReflectedStatus.slowTicks > 0)
		{
			const int anInterval = 100 + ActiveGameConfig::Int(
				"zombie_mechanics.iron_door.slow_interval_percent", 35, 0, 300);
			mReflectedStatus.slowProgress += 100;
			aRateTick = mReflectedStatus.slowProgress >= anInterval;
			if (aRateTick)
				mReflectedStatus.slowProgress %= anInterval;
			if (--mReflectedStatus.slowTicks == 0)
				mReflectedStatus.slowProgress = 0;
		}
		if (IsOnBoard() && mBoard->IsSnowPlantFrozen(this) && mPlantHealth > 0)
			return;
		if (IsOnBoard() && mBoard->IsWaterwayPlantMoving(this) && mPlantHealth > 0)
			return;
		if (mSeedType == SEED_REPEATER && mRepeaterKillCount > RepeaterMaxSpeedKills() &&
			mPlantHealth > 0 && !mSquished && mOnBungeeState == PlantOnBungeeState::NOT_ON_BUNGEE &&
			mApp->GetRelayPerks().HasEffect(RelayPerkEffect::RepeaterGatlingRehearsal, mSeedType))
		{
			EvolveRepeater();
			return;
		}
		UpdateAbilities(aRateTick, aParalyzed);
		Animate();

		if (mPlantHealth < 0 || (mPlantHealth == 0 &&
			(mSeedType == SeedType::SEED_PUMPKINSHELL || mSeedType == SeedType::SEED_MAGNETSHROOM || mSeedType == SEED_FLOWERPOT || mSeedType == SEED_IMITATER)))
			Die();

		UpdateReanim(BonkActive() || mSeedType == SEED_SOLAR_SAGE || mSeedType == SEED_ICEBERG_LETTUCE || (aRateTick && (!aParalyzed || MakesSun() || mSeedType == SEED_MARIGOLD)));
	}
}

bool Plant::NotOnGround()
{
	if (IsSquashInvulnerable())
		return true;

	return mSquished || mOnBungeeState == PlantOnBungeeState::RISING_WITH_BUNGEE || mDead;
}

Reanimation* Plant::AttachBlinkAnim(Reanimation* theReanimBody)
{
	const PlantDefinition& aPlantDef = GetPlantDefinition(mSeedType);
	LawnApp* aApp = (LawnApp*)gSexyAppBase;
	Reanimation* aAnimToAttach = theReanimBody;
	const char* aTrackToPlay = "anim_blink";
	const char* aTrackToAttach = nullptr;

	if (mSeedType == SeedType::SEED_WALLNUT || mSeedType == SeedType::SEED_TALLNUT ||
		mSeedType == SeedType::SEED_EXPLODE_O_NUT || mSeedType == SeedType::SEED_GIANT_WALLNUT)
	{
		int aHit = Rand(10);
		if (aHit < 1 && theReanimBody->TrackExists("anim_blink_twitch"))
		{
			aTrackToPlay = "anim_blink_twitch";
		}
		else
		{
			aTrackToPlay = aHit < 7 ? "anim_blink_twice" : "anim_blink_thrice";
		}
	}
	else if (mSeedType == SeedType::SEED_THREEPEATER)
	{
		int aHit = Rand(3);
		if (aHit == 0)
		{
			aTrackToPlay = "anim_blink1";
			aTrackToAttach = "anim_face1";
			ReanimatorTrackInstance* aTrackInstance = theReanimBody->GetTrackInstanceByName("anim_head1");
			aAnimToAttach = FindReanimAttachment(aTrackInstance->mAttachmentID);
		}
		else if (aHit == 1)
		{
			aTrackToPlay = "anim_blink2";
			aTrackToAttach = "anim_face2";
			ReanimatorTrackInstance* aTrackInstance = theReanimBody->GetTrackInstanceByName("anim_head2");
			aAnimToAttach = FindReanimAttachment(aTrackInstance->mAttachmentID);
		}
		else
		{
			aTrackToPlay = "anim_blink3";
			aTrackToAttach = "anim_face3";
			ReanimatorTrackInstance* aTrackInstance = theReanimBody->GetTrackInstanceByName("anim_head3");
			aAnimToAttach = FindReanimAttachment(aTrackInstance->mAttachmentID);
		}
	}
	else if (mSeedType == SeedType::SEED_SPLITPEA)
	{
		if (Rand(2) == 0)
		{
			aTrackToPlay = "anim_blink";
			aTrackToAttach = "anim_face";
			aAnimToAttach = mApp->ReanimationTryToGet(mHeadReanimID);
		}
		else
		{
			aTrackToPlay = "anim_blink2";
			aTrackToAttach = "anim_face2";
			aAnimToAttach = mApp->ReanimationTryToGet(mHeadReanimID2);
		}
	}
	else if (mSeedType == SeedType::SEED_TWINSUNFLOWER)
	{
		if (Rand(2) == 0)
		{
			aTrackToPlay = "anim_blink";
			aTrackToAttach = "anim_face";
		}
		else
		{
			aTrackToPlay = "anim_blink2";
			aTrackToAttach = "anim_face2";
		}
	}
	else if (mSeedType == SeedType::SEED_PEASHOOTER || mSeedType == SeedType::SEED_SNOWPEA || mSeedType == SeedType::SEED_REPEATER || mSeedType == SeedType::SEED_LEFTPEATER || mSeedType == SeedType::SEED_GATLINGPEA)
	{
		if (theReanimBody->TrackExists("anim_stem"))
		{
			ReanimatorTrackInstance* aTrackInstance = theReanimBody->GetTrackInstanceByName("anim_stem");
			aAnimToAttach = FindReanimAttachment(aTrackInstance->mAttachmentID);
		}
		else if (theReanimBody->TrackExists("anim_idle"))
		{
			ReanimatorTrackInstance* aTrackInstance = theReanimBody->GetTrackInstanceByName("anim_idle");
			aAnimToAttach = FindReanimAttachment(aTrackInstance->mAttachmentID);
		}
	}

	if (aAnimToAttach == nullptr)
	{
		PvzpLogLn("Missing head anim");
		return nullptr;
	}

	if (!theReanimBody->TrackExists(aTrackToPlay))
		return nullptr;

	Reanimation* aBlinkReanim = aApp->mEffectSystem->mReanimationHolder->AllocReanimation(0.0f, 0.0f, 0, aPlantDef.mReanimationType);
	if (!aBlinkReanim)
		return nullptr;
	aBlinkReanim->SetFramesForLayer(aTrackToPlay);
	aBlinkReanim->mLoopType = ReanimLoopType::REANIM_PLAY_ONCE_FULL_LAST_FRAME_AND_HOLD;
	aBlinkReanim->mAnimRate = 15.0f;
	aBlinkReanim->mColorOverride = theReanimBody->mColorOverride;

	if (aTrackToAttach && aAnimToAttach->TrackExists(aTrackToAttach))
	{
		aBlinkReanim->AttachToAnotherReanimation(aAnimToAttach, aTrackToAttach);
	}
	else if (aAnimToAttach->TrackExists("anim_face"))
	{
		aBlinkReanim->AttachToAnotherReanimation(aAnimToAttach, "anim_face");
	}
	else if (aAnimToAttach->TrackExists("anim_idle"))
	{
		aBlinkReanim->AttachToAnotherReanimation(aAnimToAttach, "anim_idle");
	}
	else
	{
		PvzpLogLn("Missing anim_idle for blink");
	}

	aBlinkReanim->mFilterEffect = theReanimBody->mFilterEffect;
	return aBlinkReanim;
}

void Plant::DoBlink()
{
	mBlinkCountdown = 400 + Rand(400);

	if (NotOnGround() || mShootingCounter != 0)
		return;

	if (mSeedType == SeedType::SEED_POTATOMINE && mState != PlantState::STATE_POTATO_ARMED)
		return;

	if (mState == PlantState::STATE_CACTUS_RISING || mState == PlantState::STATE_CACTUS_HIGH || mState == PlantState::STATE_CACTUS_LOWERING ||
		mState == PlantState::STATE_MAGNETSHROOM_SUCKING || mState == PlantState::STATE_MAGNETSHROOM_CHARGING)
		return;

	EndBlink();
	Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
	if (aBodyReanim == nullptr)
		return;

	if ((mSeedType == SeedType::SEED_TALLNUT && aBodyReanim->GetImageOverride("anim_idle") == IMAGE_REANIM_TALLNUT_CRACKED2) ||
		(mSeedType == SeedType::SEED_GARLIC && aBodyReanim->GetImageOverride("anim_face") == IMAGE_REANIM_GARLIC_BODY3))
		return;

	if (mSeedType == SeedType::SEED_WALLNUT || mSeedType == SeedType::SEED_TALLNUT ||
		mSeedType == SeedType::SEED_EXPLODE_O_NUT || mSeedType == SeedType::SEED_GIANT_WALLNUT)
	{
		mBlinkCountdown = 1000 + Rand(1000);
	}

	Reanimation* aBlinkReanim = AttachBlinkAnim(aBodyReanim);
	if (aBlinkReanim)
	{
		mBlinkReanimID = mApp->ReanimationGetID(aBlinkReanim);
	}
	aBodyReanim->AssignRenderGroupToPrefix("anim_eye", RENDER_GROUP_HIDDEN);
}

void Plant::EndBlink()
{
	if (mBlinkReanimID != ReanimationID::REANIMATIONID_NULL)
	{
		mApp->RemoveReanimation(mBlinkReanimID);
		mBlinkReanimID = ReanimationID::REANIMATIONID_NULL;

		Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
		if (aBodyReanim)
		{
			aBodyReanim->AssignRenderGroupToPrefix("anim_eye", RENDER_GROUP_NORMAL);
		}
	}
}

void Plant::UpdateBlink()
{
	if (mBlinkReanimID != ReanimationID::REANIMATIONID_NULL)
	{
		Reanimation* aBlinkReanim = mApp->ReanimationTryToGet(mBlinkReanimID);
		if (aBlinkReanim == nullptr || aBlinkReanim->mLoopCount > 0)
		{
			EndBlink();
		}
	}

	if (mIsAsleep)
		return;

	if (mBlinkCountdown > 0)
	{
		mBlinkCountdown--;
		if (mBlinkCountdown == 0)
		{
			DoBlink();
		}
	}
}

void Plant::AnimateNuts()
{
	Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
	if (aBodyReanim == nullptr)
		return;

	Image* aCracked1;
	Image* aCracked2;
	const char* aTrackToOverride;
	if (mSeedType == SeedType::SEED_WALLNUT)
	{
		aCracked1 = IMAGE_REANIM_WALLNUT_CRACKED1;
		aCracked2 = IMAGE_REANIM_WALLNUT_CRACKED2;
		aTrackToOverride = "anim_face";
	}
	else if (mSeedType == SeedType::SEED_TALLNUT)
	{
		aCracked1 = IMAGE_REANIM_TALLNUT_CRACKED1;
		aCracked2 = IMAGE_REANIM_TALLNUT_CRACKED2;
		aTrackToOverride = "anim_idle";
	}
	else return;

	int aPosX = mX + 40;
	int aPosY = mY + 10;
	if (mSeedType == SeedType::SEED_TALLNUT)
	{
		aPosY -= 32;
	}

	Image* aImageOverride = aBodyReanim->GetImageOverride(aTrackToOverride);
	if (mPlantHealth < mPlantMaxHealth / 3)
	{
		if (aImageOverride != aCracked2)
		{
			aBodyReanim->SetImageOverride(aTrackToOverride, aCracked2);
			mApp->AddPvzpParticle(aPosX, aPosY, mRenderOrder + 4, ParticleEffect::PARTICLE_WALLNUT_EAT_LARGE);
		}
	}
	else if (mPlantHealth < mPlantMaxHealth * 2 / 3)
	{
		if (aImageOverride != aCracked1)
		{
			aBodyReanim->SetImageOverride(aTrackToOverride, aCracked1);
			mApp->AddPvzpParticle(aPosX, aPosY, mRenderOrder + 4, ParticleEffect::PARTICLE_WALLNUT_EAT_LARGE);
		}
	}
	else
	{
		aBodyReanim->SetImageOverride(aTrackToOverride, nullptr);
	}

	if (IsInPlay() && !mApp->IsIZombieLevel())
	{
		if (mRecentlyEatenCountdown > 0)
		{
			aBodyReanim->mAnimRate = 0.1f;
			return;
		}

		if (aBodyReanim->mAnimRate < 1.0f && mOnBungeeState != PlantOnBungeeState::RISING_WITH_BUNGEE)
		{
			aBodyReanim->mAnimRate = RandRangeFloat(10.0f, 15.0f);
		}
	}
}

void Plant::AnimateGarlic()
{
	Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
	Image* aImageOverride = aBodyReanim->GetImageOverride("anim_face");

	if (mPlantHealth < mPlantMaxHealth / 3)
	{
		if (aImageOverride != IMAGE_REANIM_GARLIC_BODY3)
		{
			aBodyReanim->SetImageOverride("anim_face", IMAGE_REANIM_GARLIC_BODY3);
			aBodyReanim->AssignRenderGroupToPrefix("Garlic_stem", RENDER_GROUP_HIDDEN);
		}
	}
	else if (mPlantHealth < mPlantMaxHealth * 2 / 3)
	{
		if (aImageOverride != IMAGE_REANIM_GARLIC_BODY2)
		{
			aBodyReanim->SetImageOverride("anim_face", IMAGE_REANIM_GARLIC_BODY2);
		}
	}
	else
	{
		aBodyReanim->SetImageOverride("anim_face", nullptr);
	}
}

void Plant::AnimatePumpkin()
{
	Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
	Image* aImageOverride = aBodyReanim->GetImageOverride("Pumpkin_front");

	if (mPlantHealth < mPlantMaxHealth / 3)
	{
		if (aImageOverride != IMAGE_REANIM_PUMPKIN_DAMAGE3)
			aBodyReanim->SetImageOverride("Pumpkin_front", IMAGE_REANIM_PUMPKIN_DAMAGE3);
	}
	else if (mPlantHealth < mPlantMaxHealth * 2 / 3)
	{
		if (aImageOverride != IMAGE_REANIM_PUMPKIN_DAMAGE1)
			aBodyReanim->SetImageOverride("Pumpkin_front", IMAGE_REANIM_PUMPKIN_DAMAGE1);
	}
	else
	{
		aBodyReanim->SetImageOverride("Pumpkin_front", nullptr);
	}
}

void Plant::UpdateShooting()
{
	if (NotOnGround())
		return;

	if (mSeedType == SEED_CABBAGEPULT && mCabbageExtraDelay > 0 && --mCabbageExtraDelay == 0)
	{
		ZombieID anId = mCabbageExtraTarget;
		mCabbageExtraTarget = ZombieID::ZOMBIEID_NULL;
		Zombie* aTarget = mBoard->ZombieTryToGet(anId);
		const int owner = mBoard->SnowPlantOwner(this);
		if (anId == ZombieID::ZOMBIEID_NULL && owner > 0 && !mBoard->IsLocalPlantOwner(owner))
		{
			aTarget = FindTargetZombie(mRow);
			if (aTarget)
				anId = mBoard->ZombieGetID(aTarget);
		}
		if (mPlantHealth > 0 && aTarget && !aTarget->mDead && (aTarget->mRow == mRow || aTarget->mZombieType == ZombieType::ZOMBIE_BOSS) &&
			!aTarget->mBlowingAway && !aTarget->IsTangleKelpTarget() && aTarget->EffectedByDamage(GetDamageRangeFlags(PlantWeapon::WEAPON_PRIMARY)) &&
			(!mApp->mRelay || !mApp->mRelay->IsTransferring(anId)))
			Fire(aTarget, mRow, PlantWeapon::WEAPON_PRIMARY, true);
	}

	if (mBoard && MeteorShowerSideTable::IsEligibleLobber(mSeedType))
		MeteorShowerSideTable::TickPlantBarrage(*mBoard, *this);

	if (mSeedType == SeedType::SEED_THREEPEATER)
	{
		if (mShootingCounter == 0)
			UpdateThreepeaterHeads();
		if (mThreepeaterLaneMask != 0)
		{
			if (--mShootingCounter <= 1)
				FireThreepeaterLanes();
			return;
		}
		if (mBurstShotsRemaining > 0 && --mBurstSubCountdown <= 0)
		{
			Fire(nullptr, mThreepeaterBurstRow, PlantWeapon::WEAPON_PRIMARY);
			--mBurstShotsRemaining;
			mBurstSubCountdown = mBurstSubInterval;
		}
	}

	if (mShootingCounter == 0)
		return;

	// A slowed shooter can skip logic ticks while its body continues to animate.
	if (mSeedType == SEED_PRIMAL_PEASHOOTER && mShootingCounter > 1)
	{
		auto* body = mApp->ReanimationTryToGet(mBodyReanimID);
		if (body && body->mLoopType == REANIM_PLAY_ONCE_FULL_LAST_FRAME_AND_HOLD)
		{
			if (!body->mLoopCount && body->mAnimTime < 16.0f / 31.0f) return;
			mShootingCounter = 2;
		}
	}
	mShootingCounter--;

	if (mSeedType == SEED_BLOOMERANG && mShootingCounter == 1)
	{
		auto* p = mBoard->AddProjectile(mX + 40, mY + 32, mRenderOrder + 1, mRow, PROJECTILE_BLOOMERANG, mSeedType);
		if (!p)
			return;
		p->mDamageRangeFlags = GetDamageRangeFlags(WEAPON_PRIMARY);
		p->mSourcePlantId = static_cast<int>(mBoard->mPlants.DataArrayGetID(this));
		p->mSlotMachinePercent = mSlotMachinePercent;
		p->mStarLevelOverride = mStarLevelOverride;
		p->mSupportingFlowerPot = mSupportingFlowerPot;
		p->CaptureSourceStats();
		const auto star = ActiveStarEffects();
		p->mPassLimit = std::min(8, ActiveGameConfig::Int("bloomerang.pass_hits", 3, 1, 8) + star.extraPassHits);
		p->mReturnBonus = star.returnDamagePercent;
		mApp->PlayExtensionAudio(ExtensionAudio::Slot::BloomerangThrow);
		return;
	}
	if (mSeedType == SeedType::SEED_FUMESHROOM && mShootingCounter == 15)
	{
		int aRenderPosition = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_PARTICLE, mRow, 0);
		AddAttachedParticle(mX + 85, mY + 31, aRenderPosition, ParticleEffect::PARTICLE_FUMECLOUD);
	}

	if (mSeedType == SeedType::SEED_GLOOMSHROOM)
	{
		if (mBurstSubInterval == 0 && (mShootingCounter == 136 || mShootingCounter == 108 || mShootingCounter == 80 || mShootingCounter == 52))
		{
			int aRenderPosition = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_PARTICLE, mRow, 0);
			AddAttachedParticle(mX + 40, mY + 40, aRenderPosition, ParticleEffect::PARTICLE_GLOOMCLOUD);
		}
		if (mBurstSubInterval == 0 && (mShootingCounter == 126 || mShootingCounter == 98 || mShootingCounter == 70 || mShootingCounter == 42))
		{
			Fire(nullptr, mRow, PlantWeapon::WEAPON_PRIMARY);
		}
	}
	else if (mSeedType == SeedType::SEED_GATLINGPEA)
	{
		// Finish an animation-only burst loaded from an older save.
		if (mBurstSubInterval == 0 && (mShootingCounter == 18 || mShootingCounter == 35 || mShootingCounter == 51 || mShootingCounter == 68))
		{
			Fire(nullptr, mRow, PlantWeapon::WEAPON_PRIMARY);
		}
	}
	else if (mSeedType == SeedType::SEED_CATTAIL)
	{
		if (mBurstSubInterval == 0 && mShootingCounter == 19)
		{
			Zombie* aZombie = FindTargetZombie(mRow, PlantWeapon::WEAPON_PRIMARY);
			if (aZombie || FindTargetGroundArmor(mRow, PlantWeapon::WEAPON_PRIMARY))
			{
				Fire(aZombie, mRow, PlantWeapon::WEAPON_PRIMARY);
			}
		}
	}
	else if (mShootingCounter == 1)
	{
		if (mSeedType == SeedType::SEED_THREEPEATER)
		{
			int rowAbove = mRow - 1;
			int rowBelow = mRow + 1;
			Reanimation* aHeadReanim2 = mApp->ReanimationGet(mHeadReanimID2);
			Reanimation* aHeadReanim3 = mApp->ReanimationGet(mHeadReanimID3);
			Reanimation* aHeadReanim1 = mApp->ReanimationGet(mHeadReanimID);

			if (aHeadReanim1->mLoopType == ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD)
			{
				Fire(nullptr, rowBelow, PlantWeapon::WEAPON_PRIMARY);
			}
			if (aHeadReanim2->mLoopType == ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD)
			{
				Fire(nullptr, mRow, PlantWeapon::WEAPON_PRIMARY);
			}
			if (aHeadReanim3->mLoopType == ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD)
			{
				Fire(nullptr, rowAbove, PlantWeapon::WEAPON_PRIMARY);
			}
		}
		else if (mSeedType == SeedType::SEED_SPLITPEA)
		{
			Reanimation* aHeadBackReanim = mApp->ReanimationTryToGet(mHeadReanimID2);
			Reanimation* aHeadFrontReanim = mApp->ReanimationTryToGet(mHeadReanimID);
			if (aHeadFrontReanim && aHeadFrontReanim->mLoopType == ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD &&
				(mStarVolleyPending || mLaunchCounter > 25))
			{
				mStarVolleyPending = false;
				Fire(nullptr, mRow, PlantWeapon::WEAPON_PRIMARY);
			}
			if (aHeadBackReanim && aHeadBackReanim->mLoopType == ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD)
			{
				Fire(nullptr, mRow, PlantWeapon::WEAPON_SECONDARY);
			}
		}
		else if (mSeedType == SeedType::SEED_STARFRUIT)
		{
			const bool aGold = mStarVolleyPending && starShotCounter == StarfruitStars::GoldVolleyEvery - 1;
			StarFruitFire(aGold);
			if (mStarVolleyPending)
				starShotCounter = aGold ? 0 : static_cast<uint8_t>(starShotCounter + 1);
			mStarVolleyPending = false;
		}
		else if (mState == PlantState::STATE_CACTUS_LOW)
		{
			Fire(nullptr, mRow, PlantWeapon::WEAPON_SECONDARY);
		}
		else if (mSeedType == SeedType::SEED_CABBAGEPULT || mSeedType == SeedType::SEED_KERNELPULT || mSeedType == SeedType::SEED_MELONPULT || mSeedType == SeedType::SEED_WINTERMELON)
		{
			PlantWeapon aPlantWeapon = PlantWeapon::WEAPON_PRIMARY;
			if (mState == PlantState::STATE_KERNELPULT_BUTTER)
			{
				Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
				aBodyReanim->AssignRenderGroupToPrefix("Cornpult_butter", RENDER_GROUP_HIDDEN);
				aBodyReanim->AssignRenderGroupToPrefix("Cornpult_kernal", RENDER_GROUP_NORMAL);
				mState = PlantState::STATE_NOTREADY;
				aPlantWeapon = PlantWeapon::WEAPON_SECONDARY;
			}

			Zombie* aZombie = FindTargetZombie(mRow, aPlantWeapon);
			Fire(aZombie, mRow, aPlantWeapon);
			if (mBoard)
				MeteorShowerSideTable::OnRegularLobberAttack(*mBoard, *this, aZombie, aPlantWeapon);
			const int aThrowsPerExtra = mSeedType == SEED_CABBAGEPULT
				? ActiveStarEffects().cabbageExtraEvery : 0;
			if (aThrowsPerExtra > 0 && aZombie && ++throwCounter >= aThrowsPerExtra)
			{
				throwCounter = 0;
				Zombie* aSecond = aZombie ? FindTargetZombie(mRow, aPlantWeapon, false, aZombie) : nullptr;
				if (aSecond)
					Fire(aSecond, mRow, aPlantWeapon, true);
				else if (aZombie)
				{
					const int aFinalInterval = mCabbageAttackInterval > 0
						? mCabbageAttackInterval : PlantInterval(mLaunchRate, RateAuraPercent());
					mCabbageExtraDelay = std::clamp(aFinalInterval / CabbagePultStars::SubIntervalDivisor,
						CabbagePultStars::MinSubInterval, CabbagePultStars::MaxSubInterval);
					mCabbageExtraTarget = mBoard->ZombieGetID(aZombie);
				}
			}
		}
		else
		{
			Fire(nullptr, mRow, PlantWeapon::WEAPON_PRIMARY);
			if (mSeedType == SeedType::SEED_SEASHROOM)
				CompleteSeaShot();
		}

		return;
	}

	if (mShootingCounter != 0)
		return;

	Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
	Reanimation* aHeadReanim = mApp->ReanimationTryToGet(mHeadReanimID);
	if (mSeedType == SeedType::SEED_THREEPEATER)
	{
		UpdateThreepeaterHeads();
		return;
	}
	else if (mSeedType == SeedType::SEED_SPLITPEA)
	{
		UpdateSplitPeaHeads();
		return;
	}
	else if (mState == PlantState::STATE_CACTUS_HIGH)
	{
		if (aBodyReanim->mLoopCount > 0)
		{
			PlayBodyReanim("anim_idlehigh", ReanimLoopType::REANIM_LOOP, 20, 0.0f);

			aBodyReanim->mAnimRate = aBodyReanim->mDefinition->mFPS;
			if (mApp->IsIZombieLevel())
			{
				aBodyReanim->mAnimRate = 0.0f;
			}

			return;
		}
	}
	else if (aHeadReanim)
	{
		if (aHeadReanim->mLoopCount > 0)
		{
			aHeadReanim->StartBlend(20);
			aHeadReanim->mLoopType = ReanimLoopType::REANIM_LOOP;
			aHeadReanim->SetFramesForLayer("anim_head_idle");
			aHeadReanim->mAnimRate = aBodyReanim->mAnimRate;
			aHeadReanim->mAnimTime = aBodyReanim->mAnimTime;
			return;
		}
	}
	else if (mSeedType == SeedType::SEED_COBCANNON)
	{
		if (aBodyReanim->mLoopCount > 0)
		{
			mState = PlantState::STATE_COBCANNON_ARMING;
			const int aBase = GetPlantDefinition(mSeedType).mAttackInterval;
			const int aReload = PlantInterval(aBase, RateAuraPercent() - mLilyAuraRatePercent);
			mCobChargeTicks = std::clamp(static_cast<int>(std::lround(aReload * static_cast<double>(CobCannonTuning::ChargeDuration) / aBase)), 1, aReload - 1);
			mStateCountdown = aReload - mCobChargeTicks;
			PlayBodyReanim("anim_unarmed_idle", ReanimLoopType::REANIM_LOOP, 20, aBodyReanim->mDefinition->mFPS);
			return;
		}
	}
	else if (aBodyReanim && aBodyReanim->mLoopCount > 0)
	{
		PlayIdleAnim(aBodyReanim->mDefinition->mFPS);
		return;
	}

	mShootingCounter = 1;
}

void Plant::Animate()
{
	if ((mSeedType == SeedType::SEED_CHERRYBOMB || mSeedType == SeedType::SEED_JALAPENO) && mApp->mGameMode != GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
	{
		mShakeOffsetX = RandRangeFloat(-1.0f, 1.0f);
		mShakeOffsetY = RandRangeFloat(-1.0f, 1.0f);
	}

	if (mRecentlyEatenCountdown > 0)
	{
		mRecentlyEatenCountdown--;
	}
	if (mEatenFlashCountdown > 0)
	{
		mEatenFlashCountdown--;
	}
	if (mBeghouledFlashCountdown > 0)
	{
		mBeghouledFlashCountdown--;
	}

	if (mSquished)
	{
		mFrame = 0;
		return;
	}

	if (mSeedType == SeedType::SEED_WALLNUT || mSeedType == SeedType::SEED_TALLNUT)
	{
		AnimateNuts();
	}
	else if (mSeedType == SeedType::SEED_GARLIC)
	{
		AnimateGarlic();
	}
	else if (mSeedType == SeedType::SEED_PUMPKINSHELL)
	{
		AnimatePumpkin();
	}

	UpdateBlink();

	if (mAnimPing)
	{
		if (mAnimCounter < mFrameLength * mNumFrames - 1)
		{
			mAnimCounter++;
		}
		else
		{
			mAnimPing = false;
			mAnimCounter -= mFrameLength;
		}
	}
	else if (mAnimCounter > 0)
	{
		mAnimCounter--;
	}
	else
	{
		mAnimPing = true;
		mAnimCounter += mFrameLength;
	}
	mFrame = mAnimCounter / mFrameLength;
}

float PlantFlowerPotHeightOffset(SeedType theSeedType, float theFlowerPotScale)
{
	float aHeightOffset = -5.0f * theFlowerPotScale;
	float aScaleOffsetFix = 0.0f;

	switch (theSeedType)
	{
	case SeedType::SEED_CHOMPER:
	case SeedType::SEED_PLANTERN:
		aHeightOffset -= 5.0f;
		break;
	case SeedType::SEED_SCAREDYSHROOM:
		aHeightOffset += 5.0f;
		aScaleOffsetFix -= 8.0f;
		break;
	case SeedType::SEED_SUNSHROOM:
	case SeedType::SEED_PUFFSHROOM:
		aScaleOffsetFix -= 4.0f;
		break;
	case SeedType::SEED_HYPNOSHROOM:
	case SeedType::SEED_MAGNETSHROOM:
	case SeedType::SEED_PEASHOOTER:
	case SeedType::SEED_REPEATER:
	case SeedType::SEED_LEFTPEATER:
	case SeedType::SEED_SNOWPEA:
	case SeedType::SEED_THREEPEATER:
	case SeedType::SEED_SUNFLOWER:
	case SeedType::SEED_MARIGOLD:
	case SeedType::SEED_CABBAGEPULT:
	case SeedType::SEED_MELONPULT:
	case SeedType::SEED_TANGLEKELP:
	case SeedType::SEED_BLOVER:
	case SeedType::SEED_SPIKEWEED:
		aScaleOffsetFix -= 8.0f;
		break;
	case SeedType::SEED_SEASHROOM:
	case SeedType::SEED_POTATOMINE:
		aScaleOffsetFix -= 4.0f;
		break;
	case SeedType::SEED_LILYPAD:
		aScaleOffsetFix -= 16.0f;
		break;
	case SeedType::SEED_INSTANT_COFFEE:
		aScaleOffsetFix -= 20.0f;
		break;
	default:
		break;
	}

	return aHeightOffset + (theFlowerPotScale * aScaleOffsetFix - aScaleOffsetFix);
}

float PlantDrawHeightOffset(SeedType theSeedType, int theCol, int theRow,
	bool theHasFlowerPot, bool theIsPoolSquare, bool theHasRoof, bool theHas6Rows, uint32_t theCounter, bool theSquished)
{
	float aHeightOffset = 0.0f;

	if (theIsPoolSquare && !Plant::IsFlying(theSeedType))
	{
		float aPos = theRow * PI + theCol * 0.25f * PI;
		float aTime = static_cast<float>(theCounter % 200) * (2.0f * PI / 200.0f);
		float aFloatingHeight = sin(aPos + aTime) * 2.0f;
		aHeightOffset += aFloatingHeight;
	}

	if (theHasFlowerPot && !theSquished && theSeedType != SeedType::SEED_FLOWERPOT)
	{
		aHeightOffset += PlantFlowerPotHeightOffset(theSeedType, 1.0f);
	}

	if (theSeedType == SeedType::SEED_FLOWERPOT)
	{
		aHeightOffset += 26.0f;
	}
	else if (theSeedType == SeedType::SEED_LILYPAD)
	{
		aHeightOffset += 25.0f;
	}
	else if (theSeedType == SeedType::SEED_STARFRUIT)
	{
		aHeightOffset += 10.0f;
	}
	else if (theSeedType == SeedType::SEED_TANGLEKELP)
	{
		aHeightOffset += 24.0f;
	}
	else if (theSeedType == SeedType::SEED_SEASHROOM)
	{
		aHeightOffset += 28.0f;
	}
	else if (theSeedType == SeedType::SEED_INSTANT_COFFEE)
	{
		aHeightOffset -= 20.0f;
	}
	else if (theSeedType == SeedType::SEED_CACTUS)
	{
		return aHeightOffset;
	}
	else if (theSeedType == SeedType::SEED_PUMPKINSHELL)
	{
		aHeightOffset += 15.0f;
	}
	else if (theSeedType == SeedType::SEED_PUFFSHROOM)
	{
		aHeightOffset += 5.0f;
	}
	else if (theSeedType == SeedType::SEED_SCAREDYSHROOM)
	{
		aHeightOffset -= 14.0f;
	}
	else if (theSeedType == SeedType::SEED_GRAVEBUSTER)
	{
		aHeightOffset -= 40.0f;
	}
	else if (theSeedType == SeedType::SEED_SPIKEWEED || theSeedType == SeedType::SEED_SPIKEROCK)
	{
		int aBottomRow = theHas6Rows ? 5 : 4;

		if (theSeedType == SeedType::SEED_SPIKEROCK)
		{
			aHeightOffset += 6.0f;
		}

		if (theHasFlowerPot && gLawnApp && gLawnApp->mGameMode != GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
		{
			aHeightOffset += 5.0f;
		}
		else if (theHasRoof)
		{
			aHeightOffset += 15.0f;
		}
		else if (theIsPoolSquare)
		{
			aHeightOffset += 0.0f;
		}
		else if (theRow == aBottomRow && theCol >= 7 && theHas6Rows)
		{
			aHeightOffset += 1.0f;
		}
		else if (theRow == aBottomRow && theCol < 7)
		{
			aHeightOffset += 12.0f;
		}
		else
		{
			aHeightOffset += 15.0f;
		}
	}

	return aHeightOffset;
}

float PlantDrawHeightOffset(Board* theBoard, Plant* thePlant, SeedType theSeedType, int theCol, int theRow)
{
	Plant* aFlowerPot = theBoard ? theBoard->GetFlowerPotAt(theCol, theRow) : nullptr;
	const bool aHasFlowerPot = theBoard && aFlowerPot && !aFlowerPot->mSquished;
	const bool aSquished = thePlant && thePlant->mSquished;
	bool aIsPool = false;
	if (!Plant::IsFlying(theSeedType))
	{
		if (theBoard == nullptr)
			aIsPool = Plant::IsAquatic(theSeedType);
		else if (theBoard->IsPoolSquare(theCol, theRow) || (thePlant != nullptr && theBoard->mBackground == BackgroundType::BACKGROUND_ZOMBIQUARIUM))
			aIsPool = true;
	}
	const uint32_t aCounter = theBoard ? theBoard->mMainCounter : (gLawnApp ? gLawnApp->mAppCounter : 0u);
	return PlantDrawHeightOffset(theSeedType, theCol, theRow, aHasFlowerPot, aIsPool,
		theBoard && theBoard->StageHasRoof(), theBoard && theBoard->StageHas6Rows(), aCounter, aSquished);
}

void Plant::GetPeaHeadOffset(int& theOffsetX, int& theOffsetY)
{
	Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);

	int aTrackIndex = 0;
	if (aBodyReanim->TrackExists("anim_stem"))
	{
		aTrackIndex = aBodyReanim->FindTrackIndex("anim_stem");
	}
	else if(aBodyReanim->TrackExists("anim_idle"))
	{
		aTrackIndex = aBodyReanim->FindTrackIndex("anim_idle");
	}

	ReanimatorTransform aTransform;
	aBodyReanim->GetCurrentTransform(aTrackIndex, &aTransform);
	theOffsetX = aTransform.mTransX;
	theOffsetY = aTransform.mTransY;
}

void Plant::DrawMagnetItem(Graphics* g, MagnetItemType theItemType, float theX, float theY)
{
	if (theItemType == MagnetItemType::MAGNET_ITEM_NONE)
		return;
	int aCelRow = 0, aCelCol = 0;
	Image* aImage = nullptr;
	float aScale = 0.8f;

	if (theItemType == MagnetItemType::MAGNET_ITEM_PAIL_1)
		aImage = IMAGE_REANIM_ZOMBIE_BUCKET1;
	else if (theItemType == MagnetItemType::MAGNET_ITEM_PAIL_2)
		aImage = IMAGE_REANIM_ZOMBIE_BUCKET2;
	else if (theItemType == MagnetItemType::MAGNET_ITEM_PAIL_3)
		aImage = IMAGE_REANIM_ZOMBIE_BUCKET3;
	else if (theItemType == MagnetItemType::MAGNET_ITEM_FOOTBALL_HELMET_1)
		aImage = IMAGE_REANIM_ZOMBIE_FOOTBALL_HELMET;
	else if (theItemType == MagnetItemType::MAGNET_ITEM_FOOTBALL_HELMET_2)
		aImage = IMAGE_REANIM_ZOMBIE_FOOTBALL_HELMET2;
	else if (theItemType == MagnetItemType::MAGNET_ITEM_FOOTBALL_HELMET_3)
		aImage = IMAGE_REANIM_ZOMBIE_FOOTBALL_HELMET3;
	else if (theItemType == MagnetItemType::MAGNET_ITEM_DOOR_1)
		aImage = IMAGE_REANIM_ZOMBIE_SCREENDOOR1;
	else if (theItemType == MagnetItemType::MAGNET_ITEM_DOOR_2)
		aImage = IMAGE_REANIM_ZOMBIE_SCREENDOOR2;
	else if (theItemType == MagnetItemType::MAGNET_ITEM_DOOR_3)
		aImage = IMAGE_REANIM_ZOMBIE_SCREENDOOR3;
	else if (theItemType >= MagnetItemType::MAGNET_ITEM_POGO_1 && theItemType <= MagnetItemType::MAGNET_ITEM_POGO_3)
	{
		aCelCol = static_cast<int>(theItemType) - static_cast<int>(MagnetItemType::MAGNET_ITEM_POGO_1);
		aImage = IMAGE_ZOMBIEPOGO;
	}
	else if (theItemType == MagnetItemType::MAGNET_ITEM_LADDER_1)
		aImage = IMAGE_REANIM_ZOMBIE_LADDER_1;
	else if (theItemType == MagnetItemType::MAGNET_ITEM_LADDER_2)
		aImage = IMAGE_REANIM_ZOMBIE_LADDER_1_DAMAGE1;
	else if (theItemType == MagnetItemType::MAGNET_ITEM_LADDER_3)
		aImage = IMAGE_REANIM_ZOMBIE_LADDER_1_DAMAGE2;
	else if (theItemType == MagnetItemType::MAGNET_ITEM_LADDER_PLACED)
		aImage = IMAGE_REANIM_ZOMBIE_LADDER_5;
	else if (theItemType == MagnetItemType::MAGNET_ITEM_JACK_IN_THE_BOX)
		aImage = IMAGE_REANIM_ZOMBIE_JACKBOX_BOX;
	else if (theItemType == MagnetItemType::MAGNET_ITEM_PICK_AXE)
		aImage = IMAGE_REANIM_ZOMBIE_DIGGER_PICKAXE;
	else if (theItemType == MagnetItemType::MAGNET_ITEM_SILVER_COIN)
	{
		aScale = 1.0f;
		aImage = IMAGE_REANIM_COIN_SILVER_DOLLAR;
	}
	else if (theItemType == MagnetItemType::MAGNET_ITEM_GOLD_COIN)
	{
		aScale = 1.0f;
		aImage = IMAGE_REANIM_COIN_GOLD_DOLLAR;
	}
	else if (theItemType == MagnetItemType::MAGNET_ITEM_DIAMOND)
	{
		aScale = 1.0f;
		aImage = IMAGE_REANIM_DIAMOND;
	}
	else
	{
		return;
	}

	if (!aImage)
		return;
	if (aScale == 1.0f)
		g->DrawImageCel(aImage, theX, theY, aCelCol, aCelRow);
	else
		PvzpDrawImageCelScaledF(g, aImage, theX, theY, aCelCol, aCelRow, aScale, aScale);
}

void Plant::DrawMagnetItems(Graphics* g)
{
	float aOffsetX = 0.0f;
	float aOffsetY = PlantDrawHeightOffset(mBoard, this, mSeedType, mPlantCol, mRow);

	for (int i = 0; i < MAX_MAGNET_ITEMS; i++)
	{
		MagnetItem* aMagnetItem = &mMagnetItems[i];
		if (aMagnetItem->mItemType != MagnetItemType::MAGNET_ITEM_NONE)
		{
			DrawMagnetItem(g, aMagnetItem->mItemType,
				aMagnetItem->mPosX - mX + aOffsetX,
				aMagnetItem->mPosY - mY + aOffsetY);
		}
	}
}

Image* Plant::GetImage(SeedType theSeedType)
{
	Image** aImages = GetPlantDefinition(theSeedType).mPlantImage;
	return aImages ? aImages[0] : nullptr;
}

void Plant::DrawShadow(Sexy::Graphics* g, float theOffsetX, float theOffsetY)
{
	if (mOnBungeeState == PlantOnBungeeState::RISING_WITH_BUNGEE ||
		(IsOnBoard() && mApp->mGameMode == GAMEMODE_CHALLENGE_ZEN_GARDEN && mApp->mZenGarden->mGardenType == GARDEN_MAIN))
		return;
	DrawShadow(g, theOffsetX, theOffsetY, mSeedType, mState, mBoard && mBoard->StageIsNight(), 0, this);
}

void Plant::DrawShadow(Graphics* g, float theOffsetX, float theOffsetY, SeedType mSeedType, PlantState mState,
	bool night, float phase, Plant* local, std::optional<float> groundY)
{
	if (mSeedType == SeedType::SEED_LILYPAD || mSeedType == SeedType::SEED_STARFRUIT || mSeedType == SeedType::SEED_TANGLEKELP ||
		mSeedType == SeedType::SEED_SEASHROOM || mSeedType == SeedType::SEED_COBCANNON || mSeedType == SeedType::SEED_SPIKEWEED ||
		mSeedType == SeedType::SEED_SPIKEROCK || mSeedType == SeedType::SEED_GRAVEBUSTER || mSeedType == SeedType::SEED_CATTAIL)
		return;

	Board* board = local ? local->mBoard : nullptr;
	float aShadowOffsetX = -3.0f;
	float aShadowOffsetY = 51.0f;
	float aScale = 1.0f;

	if (mSeedType == SeedType::SEED_SQUASH)
	{
		if (board)
		{
			aShadowOffsetY += board->GridToPixelY(local->mPlantCol, local->mRow) - local->mY;
		}
		else if (groundY.has_value())
		{
			aShadowOffsetY += *groundY - theOffsetY;
		}
		aShadowOffsetY += 5.0f;
	}
	else if (mSeedType == SeedType::SEED_PUFFSHROOM)
	{
		aScale = 0.5f;
		aShadowOffsetY = 42.0f;
	}
	else if (mSeedType == SeedType::SEED_SUNSHROOM)
	{
		aShadowOffsetY = 42.0f;
		if (mState == PlantState::STATE_SUNSHROOM_SMALL)
		{
			aScale = 0.5f;
		}
		else if (mState == PlantState::STATE_SUNSHROOM_GROWING)
		{
			if (local) phase = local->mApp->ReanimationGet(local->mBodyReanimID)->mAnimTime;
			aScale = 0.5f + 0.5f * phase;
		}
	}
	else if (mSeedType == SeedType::SEED_UMBRELLA)
	{
		aScale = 0.5f;
		aShadowOffsetX = -7.0f;
		aShadowOffsetY = 52.0f;
	}
	else if (mSeedType == SeedType::SEED_FUMESHROOM || mSeedType == SeedType::SEED_GLOOMSHROOM)
	{
		aScale = 1.3f;
		aShadowOffsetY = 47.0f;
	}
	else if (mSeedType == SeedType::SEED_CABBAGEPULT || mSeedType == SeedType::SEED_MELONPULT || mSeedType == SeedType::SEED_WINTERMELON)
	{
		aShadowOffsetY = 47.0f;
	}
	else if (mSeedType == SeedType::SEED_KERNELPULT)
	{
		aShadowOffsetX = 0.0f;
		aShadowOffsetY = 47.0f;
	}
	else if (mSeedType == SeedType::SEED_SCAREDYSHROOM)
	{
		aShadowOffsetX = -9.0f;
		aShadowOffsetY = 55.0f;
	}
	else if (mSeedType == SeedType::SEED_CHOMPER)
	{
		aShadowOffsetX = -21.0f;
		aShadowOffsetY = 57.0f;
	}
	else if (mSeedType == SeedType::SEED_FLOWERPOT)
	{
		aShadowOffsetX = -4.0f;
		aShadowOffsetY = 46.0f;
	}
	else if (mSeedType == SeedType::SEED_TALLNUT)
	{
		aShadowOffsetY = 54.0f;
		aScale = 1.3f;
	}
	else if (mSeedType == SeedType::SEED_PUMPKINSHELL)
	{
		aShadowOffsetY = 46.0f;
		aScale = 1.4f;
	}
	else if (mSeedType == SeedType::SEED_CACTUS)
	{
		aShadowOffsetX = -8.0f;
		aShadowOffsetY = 50.0f;
	}
	else if (mSeedType == SeedType::SEED_PLANTERN)
	{
		aShadowOffsetY = 57.0f;
	}
	else if (mSeedType == SeedType::SEED_INSTANT_COFFEE)
	{
		aShadowOffsetY = 71.0f;
	}
	else if (mSeedType == SeedType::SEED_GIANT_WALLNUT)
	{
		aShadowOffsetX = -33.0f;
		aShadowOffsetY = 56.0f;
		aScale = 1.7f;
	}

	if (Plant::IsFlying(mSeedType))
	{
		aShadowOffsetY += 10.0f;
		if (board && (board->GetTopPlantAt(local->mPlantCol, local->mRow, TOPPLANT_ONLY_NORMAL_POSITION) || board->GetTopPlantAt(local->mPlantCol, local->mRow, TOPPLANT_ONLY_PUMPKIN)))
			return;
	}

	if (!night)
	{
		PvzpDrawImageCelCenterScaledF(g, IMAGE_PLANTSHADOW, theOffsetX + aShadowOffsetX, theOffsetY + aShadowOffsetY, 0, aScale, aScale);
	}
	else
	{
		PvzpDrawImageCelCenterScaledF(g, IMAGE_PLANTSHADOW2, theOffsetX + aShadowOffsetX, theOffsetY + aShadowOffsetY, 0, aScale, aScale);
	}
}

void Plant::Draw(Graphics* g)
{
	float aOffsetX = 0.0f;
	float aOffsetY = PlantDrawHeightOffset(mBoard, this, mSeedType, mPlantCol, mRow);
	if (Plant::IsFlying(mSeedType) && mSquished)
	{
		aOffsetY += 30.0f;
	}

	int aImageIndex = mFrame;
	Image* aPlantImage = Plant::GetImage(mSeedType);

	if (mSquished)
	{
		if (mSeedType == SeedType::SEED_FLOWERPOT)
		{
			aOffsetY -= 15.0f;
		}
		if (mSeedType == SeedType::SEED_INSTANT_COFFEE)
		{
			aOffsetY -= 20.0f;
		}

		const bool aCompressedCob = mSeedType == SEED_COBCANNON && IsInPlay() && mBoard->IsCobCannonCompressed();
		if (aCompressedCob)
			aOffsetX += CobCannonTuning::CompressedOffsetX;
		g->SetScale(aCompressedCob ? CobCannonTuning::CompressedScaleX : 1.0f, 0.25f, 0.0f, 0.0f);
		DrawSeedType(g, mSeedType, mImitaterType, DrawVariation::VARIATION_NORMAL, aOffsetX, 60.0f + aOffsetY);
		g->SetScale(1.0f, 1.0f, 0.0f, 0.0f);
	}
	else
	{
		bool aDrawPumpkinBack = false;
		Plant* aPumpkin = nullptr;

		if (IsOnBoard())
		{
			aPumpkin = mBoard->GetPumpkinAt(mPlantCol, mRow);
			if (aPumpkin)
			{
				Plant* aPlantInPumpkin = mBoard->GetTopPlantAt(mPlantCol, mRow, PlantPriority::TOPPLANT_ONLY_NORMAL_POSITION);
				if (aPlantInPumpkin)
				{
					if (aPlantInPumpkin->mRenderOrder > aPumpkin->mRenderOrder || aPlantInPumpkin->mOnBungeeState == GETTING_GRABBED_BY_BUNGEE)
					{
						aPlantInPumpkin = nullptr;
					}
				}

				if (aPlantInPumpkin == this)
				{
					aDrawPumpkinBack = true;
				}
				if (aPlantInPumpkin == nullptr && mSeedType == SeedType::SEED_PUMPKINSHELL)
				{
					aDrawPumpkinBack = true;
				}
			}
			else if (mSeedType == SeedType::SEED_PUMPKINSHELL)
			{
				aDrawPumpkinBack = true;
				aPumpkin = this;
			}
		}
		else if (mSeedType == SeedType::SEED_PUMPKINSHELL)
		{
			aDrawPumpkinBack = true;
			aPumpkin = this;
		}

		DrawShadow(g, aOffsetX, aOffsetY);

		if (Plant::IsFlying(mSeedType))
		{
			uint32_t aCounter = IsOnBoard() ? mBoard->mMainCounter : mApp->mAppCounter;

			float aTime = static_cast<float>(fmod((mRow * 97.0 + mPlantCol * 61.0 + static_cast<double>(aCounter)) * 0.03, 2.0 * PI));
			float aWave = sin(aTime) * 2.0f;
			aOffsetY += aWave;
		}

		if (aDrawPumpkinBack)
		{
			Reanimation* aPumpkinReanim = mApp->ReanimationGet(aPumpkin->mBodyReanimID);
			Graphics aPumpkinGraphics(*g);
			aPumpkinGraphics.mTransX += aPumpkin->mX - mX;
			aPumpkinGraphics.mTransY += aPumpkin->mY - mY;
			aPumpkinReanim->DrawRenderGroup(&aPumpkinGraphics, 1);
		}

		aOffsetX += mShakeOffsetX;
		aOffsetY += mShakeOffsetY;
		if (IsInPlay() && mApp->IsIZombieLevel())
		{
			mBoard->mChallenge->IZombieDrawPlant(g, this);
		}
		else if (mBodyReanimID != ReanimationID::REANIMATIONID_NULL)
		{
			Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
			if (aBodyReanim)
			{
				if (!mApp->Is3DAccelerated() && mSeedType == SeedType::SEED_FLOWERPOT && IsOnBoard() &&
					aBodyReanim->mAnimRate == 0.0f && aBodyReanim->IsAnimPlaying("anim_idle"))
				{
					mApp->mReanimatorCache->DrawCachedPlant(g, aOffsetX, aOffsetY, mSeedType, DrawVariation::VARIATION_NORMAL);
				}
				else
				{
					aBodyReanim->Draw(g);
				}
			}
		}
		else
		{
			SeedType aSeedType = SeedType::SEED_NONE;
			if (mBoard)
			{
				aSeedType = mBoard->GetSeedTypeInCursor();
			}

			if (IsUpgradableTo(aSeedType) && mBoard->CanPlantAt(mPlantCol, mRow, aSeedType) == PlantingReason::PLANTING_OK)
			{
				g->SetColorizeImages(true);
				g->SetColor(GetFlashingColor(mBoard->mMainCounter, 90));
			}
			else if (mBoard && mBoard->mTutorialState == TutorialState::TUTORIAL_SHOVEL_DIG)
			{
				g->SetColorizeImages(true);
				g->SetColor(GetFlashingColor(mBoard->mMainCounter, 90));
			}

			PvzpDrawImageCelF(g, aPlantImage, aOffsetX, aOffsetY, aImageIndex, 0);
			g->SetColorizeImages(false);
			if (mHighlighted)
			{
				g->SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
				g->SetColorizeImages(true);
				g->SetColor(Color(255, 255, 255, 196));
				PvzpDrawImageCelF(g, aPlantImage, aOffsetX, aOffsetY, aImageIndex, 0);
				g->SetDrawMode(Graphics::DRAWMODE_NORMAL);
				g->SetColorizeImages(false);
			}
			else if (mEatenFlashCountdown > 0)
			{
				g->SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
				g->SetColorizeImages(true);
				g->SetColor(Color(255, 255, 255, std::clamp(mEatenFlashCountdown * 3, 0, 255)));
				PvzpDrawImageCelF(g, aPlantImage, aOffsetX, aOffsetY, aImageIndex, 0);
				g->SetDrawMode(Graphics::DRAWMODE_NORMAL);
				g->SetColorizeImages(false);
			}
		}

		if (mSeedType == SeedType::SEED_MAGNETSHROOM && !DrawMagnetItemsOnTop())
		{
			DrawMagnetItems(g);
		}
		if (mSeedType == SEED_SNAPDRAGON && IsSnapdragonBurstReady())
		{
			static const std::string kGlowPath = "ext_plants/snapdragon/IMAGE_PLANT_SNAPDRAGON_SNAPDRAGON_89X88.png";
			if (ImageLib::HasExtension(kGlowPath))
			{
				if (MemoryImage* glow = ImageLib::ExtensionImage(kGlowPath))
				{
					const int alpha = PvzpAnimateCurve(48, 0, mBoard->mMainCounter % 48, 70, 175, PvzpCurves::CURVE_BOUNCE);
					g->SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
					g->SetColorizeImages(true);
					g->SetColor(Color(255, 165, 55, alpha));
					PvzpDrawImageScaledF(g, glow, aOffsetX + 26.0f, aOffsetY + 6.0f, 0.72f, 0.72f);
					g->SetDrawMode(Graphics::DRAWMODE_NORMAL);
					g->SetColorizeImages(false);
				}
			}
		}
	}
}

void Plant::DrawSeedType(Graphics* g, SeedType theSeedType, SeedType theImitaterType, DrawVariation theDrawVariation, float thePosX, float thePosY)
{
	Graphics aSeedG(*g);
	int aCelRow = 0;
	int aCelCol = 2;
	float aOffsetX = 0.0f;
	float aOffsetY = 0.0f;
	SeedType aSeedType = theSeedType;
	DrawVariation aDrawVariation = theDrawVariation;

	if (theSeedType == SeedType::SEED_IMITATER && theImitaterType != SeedType::SEED_NONE)
	{
		aSeedType = theImitaterType;
		aDrawVariation = DrawVariation::VARIATION_IMITATER;
		if (theImitaterType == SeedType::SEED_HYPNOSHROOM || theImitaterType == SeedType::SEED_SQUASH || theImitaterType == SeedType::SEED_POTATOMINE ||
			theImitaterType == SeedType::SEED_GARLIC || theImitaterType == SeedType::SEED_LILYPAD)
			aDrawVariation = DrawVariation::VARIATION_IMITATER_LESS;
	}
	else if (theDrawVariation == DrawVariation::VARIATION_NORMAL && theSeedType == SeedType::SEED_TANGLEKELP)
	{
		aDrawVariation = DrawVariation::VARIATION_AQUARIUM;
	}

	if (((LawnApp*)gSexyAppBase)->mGameMode == GameMode::GAMEMODE_CHALLENGE_BIG_TIME &&
		(aSeedType == SeedType::SEED_WALLNUT || aSeedType == SeedType::SEED_SUNFLOWER || aSeedType == SeedType::SEED_MARIGOLD))
	{
		aSeedG.mScaleX *= 1.5f;
		aSeedG.mScaleY *= 1.5f;
		aOffsetX = -20.0f;
		aOffsetY = -40.0f;
	}
	if (aSeedType == SeedType::SEED_LEFTPEATER)
	{
		aOffsetX += aSeedG.mScaleX * 80.0f;
		aSeedG.mScaleX *= -1.0f;
	}

	if (Challenge::IsZombieSeedType(aSeedType))
	{
		ZombieType aZombieType = Challenge::IZombieSeedTypeToZombieType(aSeedType);
		if (aZombieType == ZombieType::ZOMBIE_DANCER)
		{
			aSeedG.mScaleX *= 0.8f;
			aSeedG.mScaleY *= 0.8f;
			aOffsetX = 20.0f;
			aOffsetY = 42.0f;
		}
		gLawnApp->mReanimatorCache->DrawCachedZombie(&aSeedG, thePosX + aOffsetX, thePosY + aOffsetY, aZombieType);
	}
	else
	{
		const PlantDefinition& aPlantDef = GetPlantDefinition(aSeedType);

		if (aSeedType == SeedType::SEED_GIANT_WALLNUT)
		{
			aSeedG.mScaleX *= 1.4f;
			aSeedG.mScaleY *= 1.4f;
			PvzpDrawImageScaledF(&aSeedG, IMAGE_REANIM_WALLNUT_BODY, thePosX - 53.0f, thePosY - 56.0f, aSeedG.mScaleX, aSeedG.mScaleY);
		}
		else if (aPlantDef.mReanimationType != ReanimationType::REANIM_NONE)
		{
			gLawnApp->mReanimatorCache->DrawCachedPlant(&aSeedG, thePosX + aOffsetX, thePosY + aOffsetY, aSeedType, aDrawVariation);
		}
		else
		{
			if (aSeedType == SeedType::SEED_KERNELPULT)
			{
				aCelRow = 2;
			}
			else if (aSeedType == SeedType::SEED_TWINSUNFLOWER)
			{
				aCelRow = 1;
			}

			Image* aPlantImage = Plant::GetImage(aSeedType);
			if (aPlantImage->mNumCols <= 2)
			{
				aCelCol = aPlantImage->mNumCols - 1;
			}

			PvzpDrawImageCelScaledF(&aSeedG, aPlantImage, thePosX + aOffsetX, thePosY + aOffsetY, aCelCol, aCelRow, aSeedG.mScaleX, aSeedG.mScaleY);
		}
	}
}

bool Plant::CanAimCobCannon()
{
	return mSeedType == SEED_COBCANNON && mState == STATE_COBCANNON_READY && mPlantHealth > 0 &&
		!NotOnGround() && mReflectedStatus.paralysisTicks <= 0;
}

void Plant::MouseDown(int x, int y, int theClickCount)
{
	if (theClickCount >= 0 && CanAimCobCannon())
	{
		mBoard->ClearCursor();
		mBoard->mCursorObject->mType = SeedType::SEED_NONE;
		mBoard->mCursorObject->mCursorType = CursorType::CURSOR_TYPE_COBCANNON_TARGET;
		mBoard->mCursorObject->mSeedBankIndex = -1;
		mBoard->mCursorObject->mCoinID = CoinID::COINID_NULL;
		mBoard->mCursorObject->mCobCannonPlantID = (PlantID)mBoard->mPlants.DataArrayGetID(this);
		mBoard->mCobCannonCursorDelayCounter = 30;
		mBoard->mCobCannonMouseX = x;
		mBoard->mCobCannonMouseY = y;
	}
}

void Plant::IceZombies()
{
	const auto aStar = ActiveStarEffects();
	const auto aDamageBonus = mBoard->PlantDamageBonusPercent(mSeedType, mStarLevelOverride) + ChosenBonusAdjustment() + FlowerPotDamagePercent() +
		ImitaterBoostPercent() + mSlotMachinePercent;
	const auto& aPerks = mApp->GetRelayPerks();
	const IceShroomCast aCast{mBoard->LocalPlantOwnerId(), aDamageBonus, aStar.damageFlat, aStar.iceShroomAftershock,
		aPerks.HasEffect(RelayPerkEffect::IceShroomAbsoluteZero, mSeedType), 0,
		static_cast<int>(mBoard->mPlants.DataArrayGetID(this)), mCoopOperator};
	mBoard->StartIceShroomCast(aCast);
	if (mApp->IsRelayRoomMatch() && mApp->mRelay && aPerks.HasEffect(RelayPerkEffect::IceShroomGlacialEpoch, mSeedType))
		mApp->mRelay->ShareIceShroomCast(aCast);
}

void Plant::BurnRow(int theRow, bool theCrossFire)
{
	int aDamageRangeFlags = GetDamageRangeFlags(PlantWeapon::WEAPON_PRIMARY);
	const PlantDefinition& aDef = GetPlantDefinition(mSeedType);
	std::vector<std::pair<ZombieID, double>> aHits;

	for (Zombie* aZombie : mBoard->mZombies)
	{
		if (aZombie->mDead || !(aZombie->EffectedByDamage(aDamageRangeFlags, true) || aZombie->CanHitVaseDrop(aDamageRangeFlags)))
			continue;
		const bool aOnRow = aZombie->mZombieType == ZombieType::ZOMBIE_BOSS || aZombie->mRow == theRow;
		if (!aOnRow)
		{
			if (!theCrossFire)
				continue;
			const Rect aBounds = aZombie->GetZombieRect();
			const int aTargetX = aBounds.mX + aBounds.mWidth / 2;
			if (aTargetX < mX || aTargetX >= mX + LAWN_TILE_WIDTH)
				continue;
		}
		const double aMultiplier = aOnRow ? 1.0 : JalapenoStars::CrossFireMultiplier;
		aHits.emplace_back(mBoard->ZombieGetID(aZombie), aMultiplier);
	}
	for (GridItem* aGridItem : mBoard->mGridItems)
	{
		if (aGridItem->mDead)
			continue;
		if (aGridItem->mGridY == theRow && aGridItem->mGridItemType == GridItemType::GRIDITEM_LADDER)
		{
			aGridItem->GridItemDie();
		}
		else if (aGridItem->IsDestructibleObstacleActive() &&
			(aGridItem->mGridY == theRow || (theCrossFire && aGridItem->mGridX == mPlantCol)))
		{
			constexpr unsigned int aFlags = (1U << DamageFlags::DAMAGE_HITS_SHIELD_AND_BODY) |
				(1U << DamageFlags::DAMAGE_DOESNT_LEAVE_BODY) | (1U << DamageFlags::DAMAGE_PLANT_ATTACK) |
				(1U << DamageFlags::DAMAGE_CAN_PLANT_CRIT) | (1U << DamageFlags::DAMAGE_EXPLOSION);
			const double aMult = aGridItem->mGridY == theRow ? 1.0 : JalapenoStars::CrossFireMultiplier;
			mBoard->DamageDestructibleGridItem(aGridItem, ResolveDamage(aDef.mSpecialDamage, aMult, nullptr, aFlags),
				aFlags, aDef.mDamageTag, false, true);
		}
	}

	for (const auto& [anId, aMultiplier] : aHits)
	{
		Zombie* aZombie = mBoard->ZombieTryToGet(anId);
		if (!aZombie || aZombie->mDead)
			continue;
		constexpr unsigned int aFlags = (1U << DamageFlags::DAMAGE_HITS_SHIELD_AND_BODY) |
			(1U << DamageFlags::DAMAGE_DOESNT_LEAVE_BODY) | (1U << DamageFlags::DAMAGE_PLANT_ATTACK) |
			(1U << DamageFlags::DAMAGE_CAN_PLANT_CRIT);
		aZombie->ApplyBurn(ResolveDamage(aDef.mSpecialDamage, aMultiplier, aZombie, aFlags),
			mSeedType, aDef.mDamageTag, aFlags, ZombieElementComponent::LargeFireHitPercent, -1,
			static_cast<int>(mBoard->mPlants.DataArrayGetID(this)));
	}

	Zombie* aBossZombie = mBoard->GetBossZombie();
	if (aBossZombie)
	{
		aBossZombie->BossDestroyIceballInRow(theRow);
	}
}

void Plant::BlowAwayFliers()
{
	const PlantStarTier aStar = ActiveStarEffects();
	const auto landed = EgyptSandstormSystem::HandleBloverCounter(*mBoard);
	bool anEffectiveCast = !landed.empty() || mBoard->HasVisibleFog();
	for (const ZombieID anId : mBoard->SnapshotZombieIds())
	{
		if (std::find(landed.begin(), landed.end(), anId) != landed.end()) continue;
		Zombie* aZombie = mBoard->ZombieTryToGet(anId);
		if (!aZombie || aZombie->IsDeadOrDying() || aZombie->mMindControlled || !aZombie->IsOnBoard() || aZombie->mBlowingAway ||
			(mApp->mRelay && mApp->mRelay->IsTransferring(mBoard->ZombieGetID(aZombie))))
			continue;
		const Rect aBounds = aZombie->GetZombieRect();
		const bool aOnLawn = aBounds.mX <= WIDE_BOARD_WIDTH && aBounds.mX + aBounds.mWidth >= 0;
		anEffectiveCast |= aOnLawn;
		if (aOnLawn && aZombie->TryBounceThrownZombie(ZombieBounceSource::Blover))
			continue;
		if (aZombie->mZombiePhase == ZombiePhase::PHASE_BALLOON_FLYING)
		{
			aZombie->StopEating();
			aZombie->mBlowingAway = true;
		}
		else if (aOnLawn && aStar.bloverGustDamage > 0 && aZombie->IsBloverGustTarget())
		{
			constexpr unsigned int aFlags = (1U << DamageFlags::DAMAGE_BYPASSES_SHIELD) |
				(1U << DamageFlags::DAMAGE_PLANT_DIRECT) | (1U << DamageFlags::DAMAGE_CAN_PLANT_CRIT);
			aZombie->TakeDamage(ResolveDamage(aStar.bloverGustDamage, 1.0, aZombie, aFlags), aFlags, mSeedType,
				DamageTag::Normal, -1, 0, 0, -1, 0, false, static_cast<int>(mBoard->mPlants.DataArrayGetID(this)));
			if (aZombie->bloverKnockbackCooldown == 0 && aZombie->TryClampedKnockback(BloverStars::KnockbackPx))
				aZombie->bloverKnockbackCooldown = BloverStars::KnockbackCooldown;
		}
	}

	mApp->PlaySample(SOUND_BLOVER);
	if (Weather::Enabled(*mBoard))
	{
		if (Weather::TryBloverClear(*mBoard))
			anEffectiveCast = true;
	}
	else
	{
		const int aFogBonusTicks = AttributeResolution::ApplyIndependentMultiplier(BloverStars::FogClearTicks,
			1.0 + aStar.bloverFogDurationPercent / 100.0) - BloverStars::FogClearTicks;
		mBoard->mFogBlownCountDown = BloverStars::FogAnimationTicks + aFogBonusTicks;
	}
	if (aStar.bloverHaste)
		mBoard->SetBloverHasteTimer(BloverStars::HasteDuration);
	if (anEffectiveCast && !mApp->IsIZombieLevel())
		mApp->RecordPlantStat(mSeedType, PlantStarStat::EffectiveCasts, 1);
}

void Plant::KillAllPlantsNearDoom()
{
	for (Plant* aPlant : mBoard->mPlants)
	{
		if (aPlant->mDead)
			continue;
		if (aPlant->mRow == mRow && aPlant->mPlantCol == mPlantCol)
		{
			aPlant->Die();
		}
	}
}

void Plant::DoSpecial()
{
	LawnApp::PlantOwnerScope aScope(*mApp, IsOnBoard() ? mBoard->SnowPlantOwner(this) : 0);
	LawnApp::CoopOperatorScope coopScope(*mApp, mCoopOperator);
	int aPosX = mX + mWidth / 2;
	int aPosY = mY + mHeight / 2;
	int aDamageRangeFlags = GetDamageRangeFlags(PlantWeapon::WEAPON_PRIMARY);

	switch (mSeedType)
	{
	case SeedType::SEED_BLOVER:
	{
		if (mState != PlantState::STATE_DOINGSPECIAL)
		{
			mState = PlantState::STATE_DOINGSPECIAL;
			BlowAwayFliers();
		}
		break;
	}
	case SeedType::SEED_CHERRYBOMB:
	{
		mBoard->TriggerLocalLightningFlash();
		mApp->PlayFoley(FoleyType::FOLEY_CHERRYBOMB);
		mApp->PlayFoley(FoleyType::FOLEY_JUICY);

		const int aRadius = PlantRadius(115);
		if (mBoard->KillAllZombiesInRadius(mRow, aPosX, aPosY, aRadius, 1, true, aDamageRangeFlags, 1800, mSeedType,
			mIsMiniCherry ? 0.5 : 1.0, FlowerPotDamagePercent() + ImitaterBoostPercent() + mSlotMachinePercent, mStarLevelOverride,
			DamageTag::Explosive, 0, static_cast<int>(mBoard->mPlants.DataArrayGetID(this))) >= 10)
			ReportAchievement::GiveAchievement(mApp, Explodonator, true);

		mApp->AddPvzpParticle(aPosX, aPosY, static_cast<int>(RenderLayer::RENDER_LAYER_TOP), ParticleEffect::PARTICLE_POWIE);
		mBoard->ShakeBoard(3, -4);

		const int aCol = mPlantCol;
		const int aRow = mRow;
		const int8_t aStarOverride = mStarLevelOverride;
		const bool aCanSpawnMini = !mIsMiniCherry;
		const int aMiniChancePercent = aCanSpawnMini ? ActiveStarEffects().miniCherryChancePercent : 0;
		Die();

		if (aMiniChancePercent > 0)
		{
			const double aChance = AttributeResolution::ResolveChance(static_cast<double>(aMiniChancePercent) / 100.0);
			if (Sexy::Rand(10000) < static_cast<int>(std::lround(aChance * 10000.0)))
			{
				Plant* aMini = mBoard->NewPlant(aCol, aRow, SeedType::SEED_CHERRYBOMB, SeedType::SEED_NONE, mIsImitaterBoosted, aStarOverride, -1, mSlotMachinePercent, mGiftChosen);
				if (!aMini)
					break;
				aMini->mIsMiniCherry = true;
				const int aInitialFuse = aMini->mDoSpecialCountdown > 0 ? aMini->mDoSpecialCountdown : 100;
				aMini->mDoSpecialCountdown = 150;
				if (Reanimation* aMiniReanim = mApp->ReanimationTryToGet(aMini->mBodyReanimID); aMiniReanim && aMiniReanim->mAnimRate > 0.0f)
				{
					aMiniReanim->mAnimRate *= static_cast<float>(aInitialFuse) / 150.0f;
				}
				aMini->UpdateReanim(false);
			}
		}
		break;
	}
	case SeedType::SEED_DOOMSHROOM:
	{
		mBoard->TriggerLocalLightningFlash();
		mApp->PlaySample(SOUND_DOOMSHROOM);

		const auto& aDefinition = GetPlantDefinition(mSeedType);
		const auto aStar = ActiveStarEffects();
		mBoard->KillAllZombiesInRadius(mRow, aPosX, aPosY, 250, 3, true, aDamageRangeFlags, aDefinition.mSpecialDamage, mSeedType,
			1.0, FlowerPotDamagePercent() + ImitaterBoostPercent() + mSlotMachinePercent, mStarLevelOverride, DamageTag::Explosive, 0,
			static_cast<int>(mBoard->mPlants.DataArrayGetID(this)));
		KillAllPlantsNearDoom();

		mApp->AddPvzpParticle(aPosX, aPosY, static_cast<int>(RenderLayer::RENDER_LAYER_TOP), ParticleEffect::PARTICLE_DOOM);
		if (auto* crater = mBoard->AddACrater(mPlantCol, mRow))
			crater->mGridItemCounter = AttributeResolution::ResolveReducedDuration(
				aDefinition.mCraterDuration, (100.0 - aStar.craterDurationReducePercent) / 100.0,
			AttributeResolution::MIN_CRATER_DURATION_RATIO);
		if (aStar.doomShroomRadiation)
		{
			mBoard->AddDoomRadiation(mPlantCol, mRow, mBoard->LocalPlantOwnerId(),
				mApp->GetRelayPerks().DamageBonusPercent(mSeedType) + ImitaterBoostPercent() + ChosenBonus() + mSlotMachinePercent);
		}
		mBoard->ShakeBoard(3, -4);

		Die();
		break;
	}
	case SeedType::SEED_JALAPENO:
	{
		mBoard->TriggerLocalLightningFlash();
		mApp->PlayFoley(FoleyType::FOLEY_JALAPENO_IGNITE);
		mApp->PlayFoley(FoleyType::FOLEY_JUICY);

		mBoard->DoFwoosh(mRow);
		mBoard->ShakeBoard(3, -4);

		const bool aCrossFire = ActiveStarEffects().jalapenoCrossFire;
		BurnRow(mRow, aCrossFire);
		mBoard->MeltIceRow(mRow);
		if (aCrossFire)
			mBoard->BurnJalapenoColumn(mPlantCol, mRow);

		Die();
		break;
	}
	case SeedType::SEED_UMBRELLA:
	{
		if (mState != PlantState::STATE_UMBRELLA_TRIGGERED && mState != PlantState::STATE_UMBRELLA_REFLECTING)
		{
			mState = PlantState::STATE_UMBRELLA_TRIGGERED;
			mStateCountdown = 5;

			PlayBodyReanim("anim_block", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 0, UmbrellaBlockRate);
		}

		break;
	}
	case SeedType::SEED_ICESHROOM:
	{
		mApp->PlayFoley(FoleyType::FOLEY_FROZEN);
		IceZombies();
		mApp->AddPvzpParticle(aPosX, aPosY, static_cast<int>(RenderLayer::RENDER_LAYER_TOP), ParticleEffect::PARTICLE_ICE_TRAP);

		Die();
		break;
	}
	case SeedType::SEED_POTATOMINE:
	{
		aPosX = mX + mWidth / 2 - 20;
		aPosY = mY + mHeight / 2;

		mApp->PlaySample(SOUND_POTATO_MINE);
		const int aRadius = PlantRadius(60);
		const int anExtraDamagePercent = FlowerPotDamagePercent() + ImitaterBoostPercent() + mSlotMachinePercent;
		const bool aBlazingMine = mApp->GetRelayPerks().HasEffect(RelayPerkEffect::PotatoBlazingMine, mSeedType);
		if (aBlazingMine)
			mBoard->AddPotatoScorch(mPlantCol, mRow, anExtraDamagePercent + ChosenBonusAdjustment(), mStarLevelOverride);
		if (mBoard->KillAllZombiesInRadius(mRow, aPosX, aPosY, aRadius, 0, false, aDamageRangeFlags, 1800, mSeedType,
			1.0, anExtraDamagePercent, mStarLevelOverride, aBlazingMine ? DamageTag::Fire : DamageTag::Explosive,
			ZombieElementComponent::LargeFireHitPercent, static_cast<int>(mBoard->mPlants.DataArrayGetID(this))) >= 1)
			ReportAchievement::GiveAchievement(mApp, Spudow, true);

		int aRenderPosition = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_PARTICLE, mRow, 0);
		mApp->AddPvzpParticle(aPosX + 20.0f, aPosY, aRenderPosition, ParticleEffect::PARTICLE_POTATO_MINE);
		mBoard->ShakeBoard(3, -4);

		const int aRearmChancePercent = ActiveStarEffects().potatoRearmChancePercent;
		if (aRearmChancePercent > 0)
		{
			const double aChance = AttributeResolution::ResolveChance(static_cast<double>(aRearmChancePercent) / 100.0);
			if (Sexy::Rand(10000) < static_cast<int>(std::lround(aChance * 10000.0)))
			{
				if (mLightReanimID != ReanimationID::REANIMATIONID_NULL)
				{
					mApp->RemoveReanimation(mLightReanimID);
					mLightReanimID = ReanimationID::REANIMATIONID_NULL;
				}
				mState = PlantState::STATE_NOTREADY;
				mStateCountdown = PlantArmTime(1500);
				if (Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID))
				{
					PlayBodyReanim("anim_idle", ReanimLoopType::REANIM_LOOP, 0, 12.0f);
					aBodyReanim->AssignRenderGroupToTrack("anim_glow", RENDER_GROUP_HIDDEN);
				}
				break;
			}
		}

		Die();
		break;
	}
	case SeedType::SEED_INSTANT_COFFEE:
	{
		Plant* aTarget = mBoard->mPlants.DataArrayTryToGet(mCoffeeTarget);
		if (mPlantHealth > 0 && aTarget && aTarget->CanReceiveCaffeine() && aTarget->mRow == mRow &&
			aTarget->OccupiesColumn(mPlantCol))
		{
			const auto aStar = ActiveStarEffects();
			aTarget->ApplyCaffeine(aStar.coffeeDuration > 0 ? aStar.coffeeDuration : CoffeeBeanStars::BaseDuration, aStar.coffeeDamagePercent);
			const int aHeal = static_cast<int>(static_cast<int64_t>(aTarget->mPlantMaxHealth) * aStar.coffeeHealPercent / 100);
			aTarget->mPlantHealth += std::min(aHeal, std::max(0, aTarget->mPlantMaxHealth - aTarget->mPlantHealth));
			if (aStar.coffeeSpreadDuration > 0)
			{
				for (Plant* aNeighbor : mBoard->mPlants)
				{
					if (aNeighbor != aTarget && std::abs(aNeighbor->mRow - aTarget->mRow) <= CoffeeBeanStars::SpreadRadius &&
						std::abs(aNeighbor->mPlantCol - aTarget->mPlantCol) <= CoffeeBeanStars::SpreadRadius && aNeighbor->CanReceiveCaffeine())
						aNeighbor->ApplyCaffeine(aStar.coffeeSpreadDuration, aStar.coffeeDamagePercent);
				}
			}
			if (CountsActiveBattleTime())
				mApp->RecordPlantStat(mSeedType, PlantStarStat::EffectiveCasts, 1);
		}

		mState = PlantState::STATE_DOINGSPECIAL;
		PlayBodyReanim("anim_crumble", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 22.0f);
		mApp->PlayFoley(FoleyType::FOLEY_COFFEE);

		break;
	}
	default:
		break;
	}
}

bool Plant::IsImitaterBattle()
{
	return IsInPlay() && mApp->mGameScene == GameScenes::SCENE_PLAYING &&
		!mApp->IsIZombieLevel() && !mBoard->HasLevelAwardDropped() &&
		mApp->mGameMode != GameMode::GAMEMODE_UPSELL && mApp->mGameMode != GameMode::GAMEMODE_INTRO &&
		(mApp->mGameMode != GameMode::GAMEMODE_CHALLENGE_LAST_STAND ||
			mBoard->mChallenge->mChallengeState == ChallengeState::STATECHALLENGE_LAST_STAND_ONSLAUGHT);
}

void Plant::RefundDestroyedPlantSun(const Zombie* theAttacker)
{
	if (mSeedType == SEED_PRIMAL_SUNFLOWER)
	{
		if (!theAttacker || theAttacker->mMindControlled || mDead || mSquished || !IsInPlay() ||
			mStateCountdown <= 0 || mPlantedSunCost <= 0 || mApp->mGameScene != SCENE_PLAYING ||
			mBoard->mLevelComplete || mBoard->HasLevelAwardDropped()) return;
		LawnApp::PlantOwnerScope owner(*mApp, mBoard->SnowPlantOwner(this));
		LawnApp::CoopOperatorScope op(*mApp, mCoopOperator);
		const int amount = std::min(mPlantedSunCost, ActiveStarEffects().lossRefundCap);
		if (amount <= 0) return;
		mPlantedSunCost = 0;
		if (mBoard->mCoins.HasCapacity())
			mBoard->AddCoin(mX, mY, amount >= 50 ? COIN_LARGESUN : COIN_SUN, COIN_MOTION_FROM_PLANT, amount);
		else
			mBoard->AddSharedSunPickup(amount);
		return;
	}
	if (mSeedType != SEED_IMITATER || mImitaterPaidSun <= 0 || mDead || mSquished ||
		(theAttacker && theAttacker->mMindControlled) || !IsImitaterBattle())
		return;
	const int aPercent = ActiveStarEffects().imitaterRefundPercent;
	const int aRefund = static_cast<int>(static_cast<int64_t>(mImitaterPaidSun) * aPercent / (100 * ImitaterStars::RefundStep)) *
		ImitaterStars::RefundStep;
	mImitaterPaidSun = 0;
	if (aRefund > 0)
	{
		if (mCoopOperator == 1)
			mBoard->ChangeSunBalance(aRefund, 1);
		else
			mBoard->AddSunMoney(aRefund);
	}
}

void Plant::ImitaterMorph()
{
	LawnApp::CoopOperatorScope coopScope(*mApp, mCoopOperator);
	const bool aBoosted = ActiveStarEffects().imitaterBoost;
	const int8_t aTargetStarLevel = mImitaterTargetStarLevel;
	const bool aCountTransform = IsImitaterBattle();
	if (!mBoard->mPlants.HasCapacity() || !mApp->CanAddReanimations(4))
		return;
	Die();
	Plant* aPlant = mBoard->AddPlant(mPlantCol, mRow, mImitaterType, SEED_IMITATER, mSkipStarArmor, aBoosted, aTargetStarLevel, -1, mSlotMachinePercent, mGiftChosen);
	if (!aPlant) return;
	aPlant->mPlantedSunCost = mPlantedSunCost;
	if (aCountTransform)
		mApp->RecordPlantStat(SEED_IMITATER, PlantStarStat::ImitaterTransforms, 1);

	FilterEffect aFilter = FilterEffect::FILTER_EFFECT_WASHED_OUT;
	if (mImitaterType == SeedType::SEED_HYPNOSHROOM || mImitaterType == SeedType::SEED_SQUASH || mImitaterType == SeedType::SEED_POTATOMINE ||
		mImitaterType == SeedType::SEED_GARLIC || mImitaterType == SeedType::SEED_LILYPAD)
		aFilter = FilterEffect::FILTER_EFFECT_LESS_WASHED_OUT;

	Reanimation* aBodyReanim = mApp->ReanimationTryToGet(aPlant->mBodyReanimID);
	if (aBodyReanim)
	{
		aBodyReanim->mFilterEffect = aFilter;
	}
	Reanimation* aHeadReanim = mApp->ReanimationTryToGet(aPlant->mHeadReanimID);
	if (aHeadReanim)
	{
		aHeadReanim->mFilterEffect = aFilter;
	}Reanimation* aHeadReanim2 = mApp->ReanimationTryToGet(aPlant->mHeadReanimID2);
	if (aHeadReanim2)
	{
		aHeadReanim2->mFilterEffect = aFilter;
	}Reanimation* aHeadReanim3 = mApp->ReanimationTryToGet(aPlant->mHeadReanimID3);
	if (aHeadReanim3)
	{
		aHeadReanim3->mFilterEffect = aFilter;
	}
}

void Plant::UpdateImitater()
{
	if (mPlantHealth <= 0 || !IsImitaterTarget(mImitaterType))
		return;
	if (mState != PlantState::STATE_IMITATER_MORPHING)
	{
		if (mStateCountdown == 0)
		{
			mState = PlantState::STATE_IMITATER_MORPHING;
			float anAnimRate = 26.0f;
			if (mImitaterMorphDuration > 0)
			{
				const auto& aDefinition = GetPlantDefinition(mSeedType);
				mStateCountdown = mImitaterMorphDuration;
				anAnimRate *= static_cast<float>(aDefinition.mSpecialFuseTime - aDefinition.mTransformWindup) / mImitaterMorphDuration;
			}
			PlayBodyReanim("anim_explode", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 0, anAnimRate);
		}
	}
	else
	{
		Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
		if (aBodyReanim->ShouldTriggerTimedEvent(0.8f))
		{
			mApp->AddPvzpParticle(mX + 40, mY + 40, static_cast<int>(RenderLayer::RENDER_LAYER_TOP), ParticleEffect::PARTICLE_IMITATER_MORPH);
		}
		if (mImitaterMorphDuration > 0 ? mStateCountdown == 0 : aBodyReanim->mLoopCount > 0)
		{
			ImitaterMorph();
		}
	}
}

void Plant::CobCannonFire(int theTargetX, int theTargetY)
{
	PVZP_ASSERT(mState == PlantState::STATE_COBCANNON_READY);
	if (mReflectedStatus.paralysisTicks > 0)
		return;

	mState = PlantState::STATE_COBCANNON_FIRING;
	mShootingCounter = 206;
	PlayBodyReanim("anim_shooting", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 12.0f);

	mTargetX = theTargetX - 47.0f;
	mTargetY = theTargetY;

	Reanimation* aBodyReanim = mApp->ReanimationGet(mBodyReanimID);
	ReanimatorTrackInstance* aTrackInstance = aBodyReanim->GetTrackInstanceByName("CobCannon_Cob");
	aTrackInstance->mTrackColor = Color::White;
}

Projectile* Plant::FireMeteorBarrageLob(Zombie* theTargetZombie, int theRow, PlantWeapon thePlantWeapon,
	double theDamageScale, double theControlAndElementScale, bool theIsMergedHighLoad)
{
	if (!mBoard || !MeteorShowerSideTable::IsEligibleLobber(mSeedType))
		return nullptr;

	ProjectileType aProjectileType = ProjectileType::PROJECTILE_CABBAGE;
	switch (mSeedType)
	{
	case SeedType::SEED_CABBAGEPULT:
		aProjectileType = ProjectileType::PROJECTILE_CABBAGE;
		break;
	case SeedType::SEED_KERNELPULT:
		aProjectileType = thePlantWeapon == PlantWeapon::WEAPON_SECONDARY
			? ProjectileType::PROJECTILE_BUTTER : ProjectileType::PROJECTILE_KERNEL;
		break;
	case SeedType::SEED_MELONPULT:
		aProjectileType = ProjectileType::PROJECTILE_MELON;
		break;
	case SeedType::SEED_WINTERMELON:
		aProjectileType = ProjectileType::PROJECTILE_WINTERMELON;
		break;
	default:
		return nullptr;
	}

	mApp->PlayFoley(FoleyType::FOLEY_THROW);
	if (mSeedType == SeedType::SEED_WINTERMELON)
		mApp->PlayFoley(FoleyType::FOLEY_SNOW_PEA_SPARKLES);

	int aOriginX = mX + 10;
	int aOriginY = mY + 5;
	if (mSeedType == SeedType::SEED_CABBAGEPULT)
	{
		aOriginX = mX + 5;
		aOriginY = mY - 12;
	}
	else if (mSeedType == SeedType::SEED_MELONPULT || mSeedType == SeedType::SEED_WINTERMELON)
	{
		aOriginX = mX + 25;
		aOriginY = mY - 46;
	}
	else if (mSeedType == SeedType::SEED_KERNELPULT && thePlantWeapon == PlantWeapon::WEAPON_PRIMARY)
	{
		aOriginX = mX + 19;
		aOriginY = mY - 37;
	}
	else if (mSeedType == SeedType::SEED_KERNELPULT && thePlantWeapon == PlantWeapon::WEAPON_SECONDARY)
	{
		aOriginX = mX + 12;
		aOriginY = mY - 56;
	}
	if (mBoard->GetFlowerPotAt(mPlantCol, mRow))
		aOriginY -= 5;

	Projectile* aProjectile = mBoard->AddProjectile(aOriginX, aOriginY, mRenderOrder - 1, theRow, aProjectileType, mSeedType);
	if (!aProjectile)
		return nullptr;

	aProjectile->mDamageRangeFlags = GetDamageRangeFlags(thePlantWeapon);
	aProjectile->mSourcePlantId = static_cast<int>(mBoard->mPlants.DataArrayGetID(this));
	aProjectile->mSlotMachinePercent = mSlotMachinePercent;
	aProjectile->mStarLevelOverride = mStarLevelOverride;
	aProjectile->mFromBoostedImitater = mIsImitaterBoosted;
	aProjectile->mSupportingFlowerPot = mSupportingFlowerPot;
	aProjectile->CaptureSourceStats();
	aProjectile->SetFamilyElement(mApp->GetRelayPerks().FamilyElement(mSeedType));
	aProjectile->mBurstId = mCurrentBurstId;

	const PlantStarTier aStar = ActiveStarEffects();
	const int aFlightPercent = aStar.cabbageFlightPercent + aStar.melonFlightPercent;
	const float aSpeedScale = 1.0f + aFlightPercent / 100.0f;
	const float aFlightDuration = 120.0f / aSpeedScale;
	float aRangeX, aRangeY;
	if (theTargetZombie)
	{
		Rect aZombieRect = theTargetZombie->GetZombieRect();
		aRangeX = theTargetZombie->ZombieTargetLeadX(50.0f / aSpeedScale) - aOriginX - 30.0f;
		aRangeY = aZombieRect.mY - aOriginY;
		if (theTargetZombie->IsVaseDropTarget())
			aRangeX = aZombieRect.mX + aZombieRect.mWidth * 0.5f - aOriginX - 15.0f;
		if (theTargetZombie->mZombiePhase == ZombiePhase::PHASE_DOLPHIN_RIDING)
			aRangeX -= 60.0f;
		if (theTargetZombie->mZombieType == ZombieType::ZOMBIE_POGO && theTargetZombie->mHasObject)
			aRangeX -= 60.0f;
		if (theTargetZombie->mZombiePhase == ZombiePhase::PHASE_SNORKEL_WALKING_IN_POOL)
			aRangeX -= 40.0f;
		if (theTargetZombie->mZombieType == ZombieType::ZOMBIE_BOSS)
			aRangeY = mBoard->GridToPixelY(8, mRow) - aOriginY;
	}
	else
	{
		aRangeX = 700.0f - aOriginX;
		aRangeY = 0.0f;
	}
	if (aRangeX < 40.0f)
		aRangeX = 40.0f;

	aProjectile->mMotionType = ProjectileMotion::MOTION_LOBBED;
	aProjectile->mVelX = aRangeX / aFlightDuration;
	aProjectile->mVelY = 0.0f;
	constexpr float aBaseGravity = 0.115f;
	const float aGravityPerTick = mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_HIGH_GRAVITY ? aBaseGravity * 2.0f : aBaseGravity;
	aProjectile->mVelZ = aRangeY / aFlightDuration - 7.0f * aSpeedScale +
		aGravityPerTick * (aSpeedScale - aSpeedScale * aSpeedScale) / 2.0f;
	aProjectile->mAccZ = aBaseGravity * aSpeedScale * aSpeedScale;
	aProjectile->mLobFlightPercent = aFlightPercent;
	aProjectile->mCabbageHealthyDamagePercent = aStar.cabbageHealthyDamagePercent;

	const auto aProjId = static_cast<uint32_t>(mBoard->mProjectiles.DataArrayGetID(aProjectile));
	MeteorShowerSideTable::SetProjectile(mBoard, aProjId, {
		MeteorShowerSideTable::ProjectileKind::BarrageExtra,
		theDamageScale,
		theControlAndElementScale,
		theIsMergedHighLoad
	});
	return aProjectile;
}

void Plant::Fire(Zombie* theTargetZombie, int theRow, PlantWeapon thePlantWeapon, bool theExtraCabbage, bool theGatlingTail, uint8_t theVolleyPriorShots)
{
	if (mSeedType == SeedType::SEED_FUMESHROOM)
	{
		DoRowAreaDamage(20, 2U);
		mApp->PlayFoley(FoleyType::FOLEY_FUME);
		return;
	}
	if (mSeedType == SeedType::SEED_GLOOMSHROOM)
	{
		DoRowAreaDamage(GetPlantDefinition(mSeedType).mAttackDamage, (1U << DAMAGE_BYPASSES_SHIELD) | (1U << DAMAGE_AREA_OR_PIERCING));
		return;
	}
	if (mSeedType == SeedType::SEED_STARFRUIT)
	{
		StarFruitFire();
		return;
	}

	ProjectileType aProjectileType = ProjectileType::PROJECTILE_PEA;
	switch (mSeedType)
	{
	case SEED_PRIMAL_PEASHOOTER:
		aProjectileType = PROJECTILE_PRIMAL_PEA;
		break;
	case SeedType::SEED_PEASHOOTER:
	case SeedType::SEED_REPEATER:
	case SeedType::SEED_THREEPEATER:
	case SeedType::SEED_SPLITPEA:
	case SeedType::SEED_GATLINGPEA:
	case SeedType::SEED_LEFTPEATER:
		aProjectileType = ProjectileType::PROJECTILE_PEA;
		break;
	case SeedType::SEED_SNOWPEA:
		aProjectileType = ProjectileType::PROJECTILE_SNOWPEA;
		break;
	case SeedType::SEED_PUFFSHROOM:
	case SeedType::SEED_SCAREDYSHROOM:
	case SeedType::SEED_SEASHROOM:
		aProjectileType = ProjectileType::PROJECTILE_PUFF;
		break;
	case SeedType::SEED_CACTUS:
	case SeedType::SEED_CATTAIL:
		aProjectileType = ProjectileType::PROJECTILE_SPIKE;
		break;
	case SeedType::SEED_CABBAGEPULT:
		aProjectileType = ProjectileType::PROJECTILE_CABBAGE;
		break;
	case SeedType::SEED_KERNELPULT:
		aProjectileType = ProjectileType::PROJECTILE_KERNEL;
		break;
	case SeedType::SEED_MELONPULT:
		aProjectileType = ProjectileType::PROJECTILE_MELON;
		break;
	case SeedType::SEED_WINTERMELON:
		aProjectileType = ProjectileType::PROJECTILE_WINTERMELON;
		break;
	case SeedType::SEED_COBCANNON:
		aProjectileType = ProjectileType::PROJECTILE_COBBIG;
		break;
	default:
		PVZP_ASSERT(false);
		return;
	}
	if (mSeedType == SeedType::SEED_KERNELPULT && thePlantWeapon == PlantWeapon::WEAPON_SECONDARY)
	{
		aProjectileType = ProjectileType::PROJECTILE_BUTTER;
	}

	const bool aCactusAntiAir = mSeedType == SeedType::SEED_CACTUS &&
		(mState == PlantState::STATE_CACTUS_HIGH || thePlantWeapon == PlantWeapon::WEAPON_PRIMARY);
	const bool aCattailAntiAir = mSeedType == SeedType::SEED_CATTAIL &&
		theTargetZombie && theTargetZombie->IsFlying();
	const bool aMagicCat = mSeedType == SEED_CATTAIL &&
        mApp->GetRelayPerks().HasEffect(RelayPerkEffect::CattailMagic, mSeedType);
	const bool aUseRandomProjectile = (mBoard->HasRandomProjectilesMutator() || aMagicCat) &&
		mSeedType != SeedType::SEED_COBCANNON &&
		!aCactusAntiAir && !aCattailAntiAir &&
		!(mSeedType == SeedType::SEED_CATTAIL && !theTargetZombie);
	const bool aChaosShot = mSeedType == SEED_PEASHOOTER && mBoard->RelayPeaChaos(mSeedType) &&
		Sexy::Rand(100) < RelayPerkNumber("pea-chaos-power", "chancePercent", 50, 0, 100);
	bool anIceLance = false;
	if (mSeedType == SEED_SNOWPEA && thePlantWeapon == PlantWeapon::WEAPON_PRIMARY &&
		mApp->GetRelayPerks().HasEffect(RelayPerkEffect::SnowPeaFrostRail, mSeedType))
	{
		const int aGuarantee = RelayPerkNumber("snow-pea-frost-rail", "guaranteeAfterMisses", 9, 0, 200);
		anIceLance = mFrostRailMissCount >= aGuarantee ||
			Sexy::Rand(100) < RelayPerkNumber("snow-pea-frost-rail", "chancePercent", 20, 0, 100);
		mFrostRailMissCount = anIceLance ? 0 : mFrostRailMissCount + 1;
	}
	// The per-plant attack counter is already persisted and carried by snow transfers.
	const int rockEvery = mSeedType == SEED_PRIMAL_PEASHOOTER ? ActiveStarEffects().rockEvery : 0;
	auto& primalShotCounter = mAttackCount;
	const bool spiked = rockEvery > 0 && primalShotCounter >= rockEvery - 1;
	if (spiked)
		aProjectileType = PROJECTILE_PRIMAL_PEA;
	else if (anIceLance)
		aProjectileType = PROJECTILE_SNOWPEA;
	else if (aChaosShot)
		aProjectileType = Sexy::Rand(2) == 0 ? PROJECTILE_FIREBALL : PROJECTILE_SNOWPEA;
	else if (aUseRandomProjectile)
		aProjectileType = RollRandomMutatorProjectile();

	if (aProjectileType != PROJECTILE_PRIMAL_PEA)
		mApp->PlayFoley(FoleyType::FOLEY_THROW);
	if (aChaosShot && aProjectileType == PROJECTILE_FIREBALL)
		mApp->PlayFoley(FOLEY_FIREPEA);
	if (aProjectileType == ProjectileType::PROJECTILE_SNOWPEA || mSeedType == SeedType::SEED_WINTERMELON)
	{
		mApp->PlayFoley(FoleyType::FOLEY_SNOW_PEA_SPARKLES);
	}
	else if (mSeedType == SeedType::SEED_PUFFSHROOM || mSeedType == SeedType::SEED_SCAREDYSHROOM || mSeedType == SeedType::SEED_SEASHROOM)
	{
		mApp->PlayFoley(FoleyType::FOLEY_PUFF);
	}

	int aOriginX, aOriginY;
	if (mSeedType == SeedType::SEED_PUFFSHROOM)
	{
		aOriginX = mX + 40;
		aOriginY = mY + 40;
	}
	else if (mSeedType == SeedType::SEED_SEASHROOM)
	{
		aOriginX = mX + 45;
		aOriginY = mY + 63;
	}
	else if (mSeedType == SeedType::SEED_CABBAGEPULT)
	{
		aOriginX = mX + 5;
		aOriginY = mY - 12;
	}
	else if (mSeedType == SeedType::SEED_MELONPULT || mSeedType == SeedType::SEED_WINTERMELON)
	{
		aOriginX = mX + 25;
		aOriginY = mY - 46;
	}
	else if (mSeedType == SeedType::SEED_CATTAIL)
	{
		aOriginX = mX + 20;
		aOriginY = mY - 3;
	}
	else if (mSeedType == SeedType::SEED_KERNELPULT && thePlantWeapon == PlantWeapon::WEAPON_PRIMARY)
	{
		aOriginX = mX + 19;
		aOriginY = mY - 37;
	}
	else if (mSeedType == SeedType::SEED_KERNELPULT && thePlantWeapon == PlantWeapon::WEAPON_SECONDARY)
	{
		aOriginX = mX + 12;
		aOriginY = mY - 56;
	}
	else if (mSeedType == SEED_PRIMAL_PEASHOOTER)
	{
		aOriginX = mX + 55;
		aOriginY = mY + 8;
	}
	else if (mSeedType == SeedType::SEED_PEASHOOTER || mSeedType == SeedType::SEED_SNOWPEA || mSeedType == SeedType::SEED_REPEATER)
	{
		int aOffsetX, aOffsetY;
		GetPeaHeadOffset(aOffsetX, aOffsetY);
		aOriginX = mX + aOffsetX + 24;
		aOriginY = mY + aOffsetY - 33;
	}
	else if (mSeedType == SeedType::SEED_LEFTPEATER)
	{
		int aOffsetX, aOffsetY;
		GetPeaHeadOffset(aOffsetX, aOffsetY);
		aOriginX = mX - aOffsetX + 27;
		aOriginY = mY + aOffsetY - 33;
	}
	else if (mSeedType == SeedType::SEED_GATLINGPEA)
	{
		int aOffsetX, aOffsetY;
		GetPeaHeadOffset(aOffsetX, aOffsetY);
		aOriginX = mX + aOffsetX + 34;
		aOriginY = mY + aOffsetY - 33;
	}
	else if (mSeedType == SeedType::SEED_SPLITPEA)
	{
		int aOffsetX, aOffsetY;
		GetPeaHeadOffset(aOffsetX, aOffsetY);
		aOriginY = mY + aOffsetY - 33;

		if (thePlantWeapon == PlantWeapon::WEAPON_SECONDARY)
		{
			aOriginX = mX + aOffsetX - 64;
		}
		else
		{
			aOriginX = mX + aOffsetX + 24;
		}
	}
	else if (mSeedType == SeedType::SEED_THREEPEATER)
	{
		aOriginX = mX + 45;
		aOriginY = mY + 10;
	}
	else if (mSeedType == SeedType::SEED_SCAREDYSHROOM)
	{
		aOriginX = mX + 29;
		aOriginY = mY + 21;
	}
	else if (mSeedType == SeedType::SEED_CACTUS)
	{
		if (thePlantWeapon == PlantWeapon::WEAPON_PRIMARY)
		{
			aOriginX = mX + 93;
			aOriginY = mY - 50;
		}
		else
		{
			aOriginX = mX + 70;
			aOriginY = mY + 23;
		}
	}
	else if (mSeedType == SeedType::SEED_COBCANNON)
	{
		aOriginX = mX - 44;
		aOriginY = mY - 184;
	}
	else
	{
		aOriginX = mX + 10;
		aOriginY = mY + 5;
	}
	if (mBoard->GetFlowerPotAt(mPlantCol, mRow))
	{
		aOriginY -= 5;
	}

	if (aProjectileType == ProjectileType::PROJECTILE_SNOWPEA)
	{
		int aRenderPosition = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_LAWN_MOWER, mRow, 1);
		mApp->AddPvzpParticle(aOriginX + 8, aOriginY + 13, aRenderPosition, ParticleEffect::PARTICLE_SNOWPEA_PUFF);
	}
	else if (mSeedType == SeedType::SEED_PUFFSHROOM)
	{
		int aRenderPosition = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_LAWN_MOWER, mRow, 1);
		mApp->AddPvzpParticle(aOriginX + 18, aOriginY + 13, aRenderPosition, ParticleEffect::PARTICLE_PUFFSHROOM_MUZZLE);
	}
	else if (mSeedType == SeedType::SEED_SCAREDYSHROOM)
	{
		int aRenderPosition = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_LAWN_MOWER, mRow, 1);
		mApp->AddPvzpParticle(aOriginX + 27, aOriginY + 13, aRenderPosition, ParticleEffect::PARTICLE_PUFFSHROOM_MUZZLE);
	}

	Projectile* aProjectile = mBoard->AddProjectile(aOriginX, aOriginY, mRenderOrder - 1, theRow, aProjectileType, mSeedType,
		mSeedType == SeedType::SEED_SCAREDYSHROOM && mNextShotSniper);
	if (!aProjectile)
		return;
	aProjectile->mDamageRangeFlags = GetDamageRangeFlags(thePlantWeapon);
	if (aProjectileType == ProjectileType::PROJECTILE_SPIKE)
		aProjectile->mDamageRangeFlags |= 2;
	aProjectile->mSourcePlantId = static_cast<int>(mBoard->mPlants.DataArrayGetID(this));
	aProjectile->mSlotMachinePercent = mSlotMachinePercent;
	aProjectile->mStarLevelOverride = mStarLevelOverride;
	aProjectile->mFromBoostedImitater = mIsImitaterBoosted;
	aProjectile->mSupportingFlowerPot = mSupportingFlowerPot;
	aProjectile->CaptureSourceStats();
	if (rockEvery > 0)
		primalShotCounter = spiked ? 0 : primalShotCounter + 1;
	if (aProjectileType == PROJECTILE_PRIMAL_PEA)
	{
		aProjectile->mSpikedRock = spiked;
		mApp->PlayExtensionAudio(ExtensionAudio::Slot::RockShoot);
	}
	if (!anIceLance && !aChaosShot && (!aUseRandomProjectile || spiked))
		aProjectile->SetFamilyElement(mApp->GetRelayPerks().FamilyElement(mSeedType));
	aProjectile->mBurstId = mCurrentBurstId;
	if (anIceLance)
	{
		aProjectile->mHexTraitFlags |= Projectile::PROJ_TRAIT_ICE_LANCE;
		mBoard->StartFriendlyIce(aProjectile, static_cast<float>(mX));
	}
	if (theVolleyPriorShots > 0)
		aProjectile->remainingPierces = theVolleyPriorShots;
	if (mSeedType == SEED_GATLINGPEA)
	{
		const auto aStar = ActiveStarEffects();
		aProjectile->mGatlingSpeedPercent = aStar.gatlingProjectileSpeedPercent;
		if (theGatlingTail)
		{
			aProjectile->mGatlingTailDamagePercent = aStar.gatlingTailDamagePercent;
			aProjectile->mGatlingTailArmorPercent = aStar.gatlingTailArmorPercent;
		}
	}
	if (mSeedType == SeedType::SEED_CACTUS && thePlantWeapon == PlantWeapon::WEAPON_SECONDARY)
		aProjectile->remainingPierces = static_cast<uint8_t>(ActiveStarEffects().cactusPierces);
	if (aProjectileType == ProjectileType::PROJECTILE_PUFF)
	{
		aProjectile->mIsTidalSpore = mSeedType == SeedType::SEED_SEASHROOM && mSeaShotPending &&
			mSeaShotCounter == SeaShroomStars::ShotsPerTidalSpore - 1;
	}
	if (aProjectileType == ProjectileType::PROJECTILE_PUFF ||
		mSeedType == SeedType::SEED_PUFFSHROOM || mSeedType == SeedType::SEED_SEASHROOM)
	{
		// Keep spore lifetime in sync with the extended targeting range.
		const int aRangeBonus = ActiveStarEffects().rangeBonusPx +
			(mSeedType == SEED_PUFFSHROOM ? mApp->GetRelayPerks().PuffShroomRangeBonusPx() : 0);
		if (aRangeBonus > 0)
			aProjectile->mPuffMaxAge += static_cast<int>(std::ceil(aRangeBonus / FORWARD_PROJECTILE_SPEED));
	}
	const int aBigPeaChancePercent = ActiveStarEffects().bigPeaChancePercent;
	if (aBigPeaChancePercent > 0)
	{
		const double aChance = AttributeResolution::ResolveChance(static_cast<double>(aBigPeaChancePercent) / 100.0);
		if (Sexy::Rand(10000) < static_cast<int>(std::lround(aChance * 10000.0)))
		{
			aProjectile->mIsBigPea = true;
		}
	}
	const bool aIsLobPlant = mSeedType == SeedType::SEED_CABBAGEPULT ||
		mSeedType == SeedType::SEED_KERNELPULT ||
		mSeedType == SeedType::SEED_MELONPULT ||
		mSeedType == SeedType::SEED_WINTERMELON;
	if (aIsLobPlant)
	{
		const PlantStarTier aStar = ActiveStarEffects();
		const int aFlightPercent = aStar.cabbageFlightPercent + aStar.melonFlightPercent;
		if (mSeedType == SEED_MELONPULT && theTargetZombie)
		{
			if (aStar.melonGiantEvery > 0 && ++mMelonThrowCounter >= aStar.melonGiantEvery)
			{
				mMelonThrowCounter = 0;
				aProjectile->mIsGiantMelon = true;
			}
		}
		const float aSpeedScale = 1.0f + aFlightPercent / 100.0f;
		const float aFlightDuration = 120.0f / aSpeedScale;
		float aRangeX, aRangeY;
		if (theTargetZombie)
		{
			Rect aZombieRect = theTargetZombie->GetZombieRect();
			aRangeX = theTargetZombie->ZombieTargetLeadX(50.0f / aSpeedScale) - aOriginX - 30.0f;
			aRangeY = aZombieRect.mY - aOriginY;
			if (theTargetZombie->IsVaseDropTarget())
				aRangeX = aZombieRect.mX + aZombieRect.mWidth * 0.5f - aOriginX - 15.0f;

			if (theTargetZombie->mZombiePhase == ZombiePhase::PHASE_DOLPHIN_RIDING)
			{
				aRangeX -= 60.0f;
			}
			if (theTargetZombie->mZombieType == ZombieType::ZOMBIE_POGO && theTargetZombie->mHasObject)
			{
				aRangeX -= 60.0f;
			}
			if (theTargetZombie->mZombiePhase == ZombiePhase::PHASE_SNORKEL_WALKING_IN_POOL)
			{
				aRangeX -= 40.0f;
			}
			if (theTargetZombie->mZombieType == ZombieType::ZOMBIE_BOSS)
			{
				aRangeY = mBoard->GridToPixelY(8, mRow) - aOriginY;
			}
		}
		else if (GridItem* aTargetArmor = FindTargetGroundArmor(theRow, thePlantWeapon))
		{
			const Rect aArmorRect = mBoard->GetDestructibleGridItemRect(aTargetArmor);
			const float aProjCenterOffsetX = (aProjectileType == ProjectileType::PROJECTILE_MELON ||
				aProjectileType == ProjectileType::PROJECTILE_WINTERMELON) ? 50.0f : 20.0f;
			aRangeX = aArmorRect.mX + aArmorRect.mWidth * 0.5f - aOriginX - aProjCenterOffsetX;
			aRangeY = mBoard->GridToPixelY(aTargetArmor->mGridX, aTargetArmor->mGridY) - aOriginY;
		}
		else
		{
			aRangeX = 700.0f - aOriginX;
			aRangeY = 0.0f;
		}
		if (aRangeX < 40.0f)
		{
			aRangeX = 40.0f;
		}

		aProjectile->mMotionType = ProjectileMotion::MOTION_LOBBED;
		aProjectile->mVelX = aRangeX / aFlightDuration;
		aProjectile->mVelY = 0.0f;
		constexpr float aBaseGravity = 0.115f;
		const float aGravityPerTick = mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_HIGH_GRAVITY ? aBaseGravity * 2.0f : aBaseGravity;
		// Preserve the same parabola under time scaling with velocity updated before position.
		aProjectile->mVelZ = aRangeY / aFlightDuration - 7.0f * aSpeedScale +
			aGravityPerTick * (aSpeedScale - aSpeedScale * aSpeedScale) / 2.0f;
		aProjectile->mAccZ = aBaseGravity * aSpeedScale * aSpeedScale;
		aProjectile->mLobFlightPercent = aFlightPercent;
		aProjectile->mCabbageHealthyDamagePercent = aStar.cabbageHealthyDamagePercent;
		aProjectile->mExtraCabbage = theExtraCabbage;
		if (theExtraCabbage)
			aProjectile->mTargetZombieID = mBoard->ZombieGetID(theTargetZombie);
	}
	else if (mSeedType == SeedType::SEED_THREEPEATER)
	{
		if (theRow < mRow)
		{
			aProjectile->mMotionType = ProjectileMotion::MOTION_THREEPEATER;
			aProjectile->mVelY = -3.0f;
			aProjectile->mShadowY += 80.0f;
		}
		else if (theRow > mRow)
		{
			aProjectile->mMotionType = ProjectileMotion::MOTION_THREEPEATER;
			aProjectile->mVelY = 3.0f;
			aProjectile->mShadowY -= 80.0f;
		}
	}
	else if (mSeedType == SeedType::SEED_PUFFSHROOM || mSeedType == SeedType::SEED_SEASHROOM)
	{
		aProjectile->mMotionType = ProjectileMotion::MOTION_PUFF;
	}
	else if (mSeedType == SeedType::SEED_SPLITPEA && thePlantWeapon == PlantWeapon::WEAPON_SECONDARY)
	{
		aProjectile->mMotionType = ProjectileMotion::MOTION_BACKWARDS;
		aProjectile->mSplitRearDamagePercent = ActiveStarEffects().splitRearDamagePercent;
	}
	else if (mSeedType == SeedType::SEED_LEFTPEATER)
	{
		aProjectile->mMotionType = ProjectileMotion::MOTION_BACKWARDS;
	}
	else if (mSeedType == SeedType::SEED_CATTAIL)
	{
		aProjectile->mVelX = CattailSpikeBaseSpeed;
		aProjectile->mMotionType = ProjectileMotion::MOTION_HOMING;
		aProjectile->mTargetZombieID = theTargetZombie ? mBoard->ZombieGetID(theTargetZombie) : ZombieID::ZOMBIEID_NULL;
		if (!theTargetZombie)
		{
			if (GridItem* aTargetArmor = FindTargetGroundArmor(mRow, PlantWeapon::WEAPON_PRIMARY))
			{
				aProjectile->mCobTargetX = static_cast<float>(aTargetArmor->mGridX);
				aProjectile->mCobTargetRow = aTargetArmor->mGridY;
			}
			else
			{
				aProjectile->mCobTargetX = -1.0f;
				aProjectile->mCobTargetRow = -1;
			}
		}
		aProjectile->mCattailSpikeSpeedPercent = ActiveStarEffects().cattailSpikeSpeedPercent;
	}
	else if (mSeedType == SeedType::SEED_COBCANNON)
	{
		aProjectile->mDamageRangeFlags = GetDamageRangeFlags(PlantWeapon::WEAPON_PRIMARY);
		aProjectile->mMotionType = ProjectileMotion::MOTION_LOBBED;
		aProjectile->mCobTargetX = mTargetX - 40;
		aProjectile->mCobTargetRow = mBoard->PixelToGridYKeepOnBoard(mTargetX, mTargetY);
		aProjectile->mCobFlightReducePercent = ActiveStarEffects().cobFlightReducePercent;
	}

	if (aProjectileType == ProjectileType::PROJECTILE_COBBIG && mSeedType != SeedType::SEED_COBCANNON)
	{
		if (aProjectile->mMotionType == ProjectileMotion::MOTION_BACKWARDS)
			aProjectile->mRotation = PI;
		else if (aProjectile->mMotionType == ProjectileMotion::MOTION_LOBBED)
			aProjectile->mRotation = -atan2(aProjectile->mVelZ, aProjectile->mVelX);
		else if (aProjectile->mMotionType == ProjectileMotion::MOTION_THREEPEATER)
			aProjectile->mRotation = -atan2(aProjectile->mVelY, FORWARD_PROJECTILE_SPEED);
		else
			aProjectile->mRotation = 0.0f;
	}
	if (aProjectileType == ProjectileType::PROJECTILE_FIREBALL &&
		(aProjectile->mMotionType == ProjectileMotion::MOTION_BACKWARDS || aProjectile->mIsBigPea))
	{
		aProjectile->AttachFirePeaAnimation();
	}
	aProjectile->ConfigurePeaBarrage();
}

Zombie* Plant::FindTargetZombie(int theRow, PlantWeapon thePlantWeapon, bool theFocusThreepeater, const Zombie* theExcludedZombie)
{
	int aDamageRangeFlags = GetDamageRangeFlags(thePlantWeapon);
	Rect aAttackRect = GetPlantAttackRect(thePlantWeapon);
	int aHighestWeight = 0;
	Zombie* aBestZombie = nullptr;

	const bool aPortalShooter = mSeedType == SEED_PEASHOOTER || mSeedType == SEED_REPEATER ||
		mSeedType == SEED_GATLINGPEA || mSeedType == SEED_SNOWPEA ||
		mSeedType == SEED_THREEPEATER || (mSeedType == SEED_SPLITPEA && thePlantWeapon == WEAPON_PRIMARY) ||
		mSeedType == SEED_BLOOMERANG || mSeedType == SEED_PRIMAL_PEASHOOTER;
	const bool needPortalCheck = aPortalShooter && mBoard->IsPortalModifierActive() &&
		mBoard->mChallenge->GetPortalToRight(mPlantCol - 1, theRow);

	for (Zombie* aZombie : mBoard->mZombies)
	{
		if (aZombie->IsSandstormFlying() && (mSeedType == SEED_CHOMPER || mSeedType == SEED_POTATOMINE ||
			mSeedType == SEED_SQUASH || mSeedType == SEED_SPIKEWEED || mSeedType == SEED_SPIKEROCK)) continue;
		if (aZombie->mDead || aZombie == theExcludedZombie)
			continue;
		if (aZombie->mZombiePhase == ZombiePhase::PHASE_JACK_IN_THE_BOX_POPPING &&
			mSeedType != SeedType::SEED_POTATOMINE && mSeedType != SeedType::SEED_CHOMPER &&
			mSeedType != SeedType::SEED_EXPLODE_O_NUT)
			continue;
		if (aZombie->IsVaseDropTarget() && (mSeedType == SEED_CHOMPER || mSeedType == SEED_TANGLEKELP ||
			mSeedType == SEED_MAGNETSHROOM || mSeedType == SEED_POTATOMINE))
			continue;
		if (mSeedType == SEED_CABBAGEPULT && (aZombie->mBlowingAway || aZombie->IsTangleKelpTarget() ||
			(theExcludedZombie && aZombie->mRow != theRow) ||
			(mApp->mRelay && mApp->mRelay->IsTransferring(mBoard->ZombieGetID(aZombie)))))
			continue;
		if (mSeedType == SeedType::SEED_TANGLEKELP && !CanTargetWithTangleKelp(aZombie))
			continue;
		if (theFocusThreepeater && (aZombie->IsTangleKelpTarget() ||
			(mApp->mRelay && mApp->mRelay->IsTransferring(mBoard->ZombieGetID(aZombie)))))
			continue;
		int aRowDeviation = aZombie->mRow - theRow;
		if (mSeedType == SeedType::SEED_MAGNETSHROOM && (aRowDeviation != 0 || aZombie->mBlowingAway ||
			aZombie->IsTangleKelpTarget() || (mApp->mRelay && mApp->mRelay->IsTransferring(mBoard->ZombieGetID(aZombie)))))
			continue;
		if (mSeedType == SeedType::SEED_SPLITPEA)
		{
			const bool aRearShot = thePlantWeapon == PlantWeapon::WEAPON_SECONDARY;
			if ((aRearShot && aRowDeviation != 0) || ((aRearShot || mSplitAttackBaseInterval > 0) &&
				(aZombie->mBlowingAway || aZombie->IsTangleKelpTarget() ||
					(mApp->mRelay && mApp->mRelay->IsTransferring(mBoard->ZombieGetID(aZombie))))))
				continue;
		}
		if (mSeedType == SeedType::SEED_CACTUS && (aRowDeviation != 0 || aZombie->mBlowingAway ||
			(mApp->mRelay && mApp->mRelay->IsTransferring(mBoard->ZombieGetID(aZombie)))))
			continue;
		if (!theFocusThreepeater && aZombie->mZombieType == ZombieType::ZOMBIE_BOSS)
		{
			aRowDeviation = 0;
		}

		if (!aZombie->mHasHead || aZombie->IsTangleKelpTarget())
		{
			if (mSeedType == SeedType::SEED_POTATOMINE || mSeedType == SeedType::SEED_CHOMPER)
			{
				continue;
			}
		}


		if (mSeedType != SeedType::SEED_CATTAIL)
		{
			if (mSeedType == SeedType::SEED_GLOOMSHROOM)
			{
				if (aRowDeviation < -1 || aRowDeviation > 1)
				{
					continue;
				}
			}
			else if (needPortalCheck)
			{
				if (!mBoard->mChallenge->CanTargetZombieWithPortals(mPlantCol, theRow, aZombie))
				{
					continue;
				}
			}
			else if (aRowDeviation)
			{
				continue;
			}
		}

		if (mSeedType == SeedType::SEED_TANGLEKELP || aZombie->EffectedByDamage(aDamageRangeFlags) ||
			aZombie->CanHitVaseDrop(aDamageRangeFlags))
		{
			int aExtraRange = 0;

			if (mSeedType == SeedType::SEED_CHOMPER)
			{
				if (aZombie->mZombiePhase == ZombiePhase::PHASE_DIGGER_WALKING)
				{
					aAttackRect.mX += 20;
					aAttackRect.mWidth -= 20;
				}

				if (aZombie->mZombiePhase == ZombiePhase::PHASE_POGO_BOUNCING || (aZombie->mZombieType == ZombieType::ZOMBIE_BUNGEE && aZombie->mTargetCol == mPlantCol))
				{
					continue;
				}

				if (aZombie->mIsEating || mState == PlantState::STATE_CHOMPER_BITING)
				{
					aExtraRange = 60;
				}
			}

			if (mSeedType == SeedType::SEED_POTATOMINE)
			{
				if ((aZombie->mZombieType == ZombieType::ZOMBIE_POGO && aZombie->mHasObject) ||
					aZombie->mZombiePhase == ZombiePhase::PHASE_POLEVAULTER_IN_VAULT || aZombie->mZombiePhase == ZombiePhase::PHASE_POLEVAULTER_PRE_VAULT)
				{
					continue;
				}

				if (aZombie->mZombieType == ZombieType::ZOMBIE_POLEVAULTER)
				{
					aAttackRect.mX += 40;
					aAttackRect.mWidth -= 40;  // classic potato mine quirk; lets pole-vaulters set off the mine ("four pole-vaulters" trick)
				}

				if (aZombie->mZombieType == ZombieType::ZOMBIE_BUNGEE && aZombie->mTargetCol != mPlantCol)
				{
					continue;
				}

				if (aZombie->mIsEating)
				{
					aExtraRange = 30;
				}
			}

			if (mSeedType == SeedType::SEED_EXPLODE_O_NUT && aZombie->mZombiePhase == ZombiePhase::PHASE_POLEVAULTER_IN_VAULT)
			{
				continue;
			}

			Rect aZombieRect = aZombie->GetZombieRect();
			if (!needPortalCheck && GetRectOverlap(aAttackRect, aZombieRect) < -aExtraRange)
			{
				continue;
			}

			int aWeight = -aZombieRect.mX;
			if (mSeedType == SeedType::SEED_CATTAIL)
			{
				aWeight = -Distance2D(mX + 40.0f, mY + 40.0f, aZombieRect.mX + aZombieRect.mWidth / 2, aZombieRect.mY + aZombieRect.mHeight / 2);
				if (aZombie->IsFlying())
				{
					aWeight += 10000;
				}
			}

			if (aBestZombie == nullptr || aWeight > aHighestWeight)
			{
				aHighestWeight = aWeight;
				aBestZombie = aZombie;
			}
		}
	}

	return aBestZombie;
}

int Plant::DistanceToClosestZombie()
{
	int aDamageRangeFlags = GetDamageRangeFlags(PlantWeapon::WEAPON_PRIMARY);
	Rect aAttackRect = GetPlantAttackRect(PlantWeapon::WEAPON_PRIMARY);
	int aClosestDistance = 1000;

	for (Zombie* aZombie : mBoard->mZombies)
	{
		if (aZombie->mDead)
			continue;
		if (aZombie->mRow == mRow && aZombie->EffectedByDamage(aDamageRangeFlags))
		{
			Rect aZombieRect = aZombie->GetZombieRect();
			int aDistance = -GetRectOverlap(aAttackRect, aZombieRect);
			if (aDistance < aClosestDistance)
			{
				aClosestDistance = std::max(aDistance, 0);
			}
		}
	}

	return aClosestDistance;
}

void Plant::StartBurnToAsh()
{
	if (mDead || IsBurningToAsh() || mPlantHealth > 0)
		return;
	// The lethal layer hit already credited damage and any sun refund. Freeze
	// the pose before Die releases the reanimations and invalidates this slot.
	mBurnAshTimer = BurnAshDuration;
	RelaySpectatorView::FreezeBurnAsh(*this);
	mApp->PlayExtensionAudio(ExtensionAudio::Slot::ExplorerBurn);
	if (RelaySyncV2::IsSyncV2CaptureActive() && mBoard)
		RelaySyncV2::TapPlantRemoved(*mBoard, static_cast<uint32_t>(mBoard->mPlants.DataArrayGetID(this)), 5);
	Die();
}

void Plant::Die()
{
	if (mDead && IsBurningToAsh())
		return;
	if (RelaySyncV2::IsSyncV2CaptureActive() && mBoard && !IsBurningToAsh())
		RelaySyncV2::TapPlantRemoved(*mBoard, static_cast<uint32_t>(mBoard->mPlants.DataArrayGetID(this)), mSquished ? 2 : 0);
	LawnApp::PlantOwnerScope aScope(*mApp, IsOnBoard() ? mBoard->SnowPlantOwner(this) : 0);
	LawnApp::CoopOperatorScope coopScope(*mApp, mCoopOperator);
	if (mBoard && mBoard->IsGoldenFlowerPot(this))
		return;
	if (IsOnBoard() && mSeedType == SEED_ICEBERG_LETTUCE && mState == STATE_ICEBERG_RELEASE)
	{
		const auto field = static_cast<PlantID>(mBoard->mPlants.DataArrayGetID(this));
		for (auto* z : mBoard->mZombies)
			std::erase(z->mIcebergFields, field);
	}
	if (IsOnBoard() && mSeedType == SeedType::SEED_TANGLEKELP && mState == PlantState::STATE_TANGLEKELP_GRABBING)
	{
		const ZombieID aTargets[] = {mTargetZombieID, mKelpSecondTargetID};
		mTargetZombieID = mKelpSecondTargetID = ZombieID::ZOMBIEID_NULL;
		for (ZombieID anId : aTargets)
		{
			Zombie* aZombie = mBoard->ZombieTryToGet(anId);
			if (!aZombie || aZombie->IsDeadOrDying())
				continue;
			if (aZombie->ResistsInstantKill())
			{
				constexpr unsigned int aFlags = (1U << DamageFlags::DAMAGE_BYPASSES_SHIELD) |
					(1U << DamageFlags::DAMAGE_PLANT_DIRECT) | (1U << DamageFlags::DAMAGE_CAN_PLANT_CRIT);
				aZombie->TakeDamage(ResolveDamage(TangleKelpStars::ResistantTargetDamage, 1.0, aZombie, aFlags),
					aFlags, mSeedType, DamageTag::Normal, -1, 0, 0, -1, 0, false,
					static_cast<int>(mBoard->mPlants.DataArrayGetID(this)));
			}
			else
			{
				aZombie->RecordStarKill(mSeedType);
				aZombie->mSecondhandArmorMask |= 0x07u;
				aZombie->DieWithLoot();
			}
		}
	}

	if (IsOnBoard() && !mBoard->mPlantElements.empty())
		mBoard->mPlantElements.erase(static_cast<PlantID>(mBoard->mPlants.DataArrayGetID(this)));
	if (IsOnBoard() && mSeedType == SEED_SOLAR_SAGE)
        if (auto* state = SolarSageSideTable::Find(mBoard))
            state->casts.erase(static_cast<PlantID>(mBoard->mPlants.DataArrayGetID(this)));
    if (IsOnBoard() && mSeedType == SEED_SNAPDRAGON)
		SnapdragonSideTable::Erase(mBoard, static_cast<PlantID>(mBoard->mPlants.DataArrayGetID(this)));
	if (IsOnBoard() && MeteorShowerSideTable::IsEligibleLobber(mSeedType))
		MeteorShowerSideTable::ErasePlant(mBoard, static_cast<PlantID>(mBoard->mPlants.DataArrayGetID(this)));
	mDead = true;
	RemoveEffects();
	if (IsOnBoard() && mSeedType == SeedType::SEED_LILYPAD)
		mBoard->RefreshLilypadAurasAround(mPlantCol, mRow);
	if (IsOnBoard() && mSeedType == SeedType::SEED_PLANTERN)
		mBoard->RefreshPlanternAuras(mPlantCol, mRow);
	if (IsOnBoard() && mSeedType == SeedType::SEED_PUMPKINSHELL)
		mBoard->RefreshPumpkinAuraAt(mPlantCol, mRow);
	if (IsInPlay() && mSeedType == SEED_FLOWERPOT)
		mBoard->RemoveFlowerPotSupport(this);

	if (!Plant::IsFlying(mSeedType) && IsOnBoard())
	{
		GridItem* aLadder = mBoard->GetLadderAt(mPlantCol, mRow);
		if (aLadder)
		{
			aLadder->GridItemDie();
		}
	}

	if (IsOnBoard())
	{
		Plant* aTopPlant = mBoard->GetTopPlantAt(mPlantCol, mRow, PlantPriority::TOPPLANT_BUNGEE_ORDER);
		Plant* aFlowerPot = mBoard->GetFlowerPotAt(mPlantCol, mRow);
		if (aFlowerPot && aTopPlant == aFlowerPot)
		{
			Reanimation* aPotReanim = mApp->ReanimationGet(aFlowerPot->mBodyReanimID);
			aPotReanim->mAnimRate = RandRangeFloat(10.0f, 15.0f);
		}
	}
}

const PlantDefinition& GetPlantDefinition(SeedType theSeedType)
{
	PVZP_ASSERT(IsPlantSeed(theSeedType));
	PVZP_ASSERT(gPlantDefs[theSeedType].mSeedType == theSeedType);

	return gPlantDefs[theSeedType];
}

int Plant::GetBaseCost(SeedType theSeedType, SeedType theImitaterType)
{
	if (gLawnApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED || gLawnApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED_TWIST)
	{
		if (theSeedType == SeedType::SEED_REPEATER)
		{
			return 1000;
		}
		else if (theSeedType == SeedType::SEED_FUMESHROOM)
		{
			return 500;
		}
		else if (theSeedType == SeedType::SEED_TALLNUT)
		{
			return 250;
		}
		else if (theSeedType == SeedType::SEED_BEGHOULED_BUTTON_SHUFFLE)
		{
			return 100;
		}
		else if (theSeedType == SeedType::SEED_BEGHOULED_BUTTON_CRATER)
		{
			return 200;
		}
	}

	switch (theSeedType)
	{
	case SeedType::SEED_SLOT_MACHINE_SUN:           return 0;
	case SeedType::SEED_SLOT_MACHINE_DIAMOND:       return 0;
	case SeedType::SEED_ZOMBIQUARIUM_SNORKLE:       return 100;
	case SeedType::SEED_ZOMBIQUARIUM_TROPHY:        return 1000;
	case SeedType::SEED_ZOMBIE_NORMAL:              return 50;
	case SeedType::SEED_ZOMBIE_TRAFFIC_CONE:        return 75;
	case SeedType::SEED_ZOMBIE_POLEVAULTER:         return 75;
	case SeedType::SEED_ZOMBIE_PAIL:                return 125;
	case SeedType::SEED_ZOMBIE_LADDER:              return 150;
	case SeedType::SEED_ZOMBIE_DIGGER:              return 125;
	case SeedType::SEED_ZOMBIE_BUNGEE:              return 125;
	case SeedType::SEED_ZOMBIE_FOOTBALL:            return 175;
	case SeedType::SEED_ZOMBIE_BALLOON:             return 150;
	case SeedType::SEED_ZOMBIE_SCREEN_DOOR:         return 100;
	case SeedType::SEED_ZOMBONI:                    return 175;
	case SeedType::SEED_ZOMBIE_POGO:                return 200;
	case SeedType::SEED_ZOMBIE_DANCER:              return 350;
	case SeedType::SEED_ZOMBIE_GARGANTUAR:          return 300;
	case SeedType::SEED_ZOMBIE_IMP:                 return 50;
	default:
	{
		const SeedType aPlant = theSeedType == SEED_IMITATER && theImitaterType != SEED_NONE ? theImitaterType : theSeedType;
		if (gLawnApp->mBoard && gLawnApp->IsSoloAdventurePuffShroom(aPlant))
			return 0;
		return aPlant == SEED_SOLAR_SAGE ? ActiveGameConfig::Int("solar_sage.sunCost", 75, 0, 9999) : aPlant == SEED_SNAPDRAGON ?
			ActiveGameConfig::SnapdragonSunCost() : aPlant == SEED_LIGHTNING_REED ?
			ActiveGameConfig::Int("lightning_reed.cost", 125, 0, 9999) : aPlant == SEED_BONKCHOY ?
			ActiveGameConfig::Int("bonkchoy.cost", 150, 0, 9999) : aPlant == SEED_PRIMAL_PEASHOOTER ?
			ActiveGameConfig::Int("primal_peashooter.cost", 175, 0, 9999) : aPlant == SEED_PRIMAL_SUNFLOWER ?
			ActiveGameConfig::Int("primal_sunflower.cost", 75, 0, 9999) : aPlant == SEED_ICEBERG_LETTUCE ?
			ActiveGameConfig::Int("iceberg_lettuce.cost", 0, 0, 9999) : aPlant == SEED_BLOOMERANG ?
			ActiveGameConfig::Int("bloomerang.cost", 175, 0, 9999) : GetPlantDefinition(aPlant).mSeedCost;
	}
	}
}

int Plant::GetCost(SeedType theSeedType, SeedType theImitaterType)
{
	const int aBaseCost = GetBaseCost(theSeedType, theImitaterType);
	if (gLawnApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED || gLawnApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED_TWIST)
	{
		if (theSeedType == SeedType::SEED_REPEATER || theSeedType == SeedType::SEED_FUMESHROOM ||
			theSeedType == SeedType::SEED_TALLNUT || theSeedType == SeedType::SEED_BEGHOULED_BUTTON_SHUFFLE ||
			theSeedType == SeedType::SEED_BEGHOULED_BUTTON_CRATER)
			return aBaseCost;
	}

	switch (theSeedType)
	{
	case SeedType::SEED_SLOT_MACHINE_SUN:
	case SeedType::SEED_SLOT_MACHINE_DIAMOND:
	case SeedType::SEED_ZOMBIQUARIUM_SNORKLE:
	case SeedType::SEED_ZOMBIQUARIUM_TROPHY:
	case SeedType::SEED_ZOMBIE_NORMAL:
	case SeedType::SEED_ZOMBIE_TRAFFIC_CONE:
	case SeedType::SEED_ZOMBIE_POLEVAULTER:
	case SeedType::SEED_ZOMBIE_PAIL:
	case SeedType::SEED_ZOMBIE_LADDER:
	case SeedType::SEED_ZOMBIE_DIGGER:
	case SeedType::SEED_ZOMBIE_BUNGEE:
	case SeedType::SEED_ZOMBIE_FOOTBALL:
	case SeedType::SEED_ZOMBIE_BALLOON:
	case SeedType::SEED_ZOMBIE_SCREEN_DOOR:
	case SeedType::SEED_ZOMBONI:
	case SeedType::SEED_ZOMBIE_POGO:
	case SeedType::SEED_ZOMBIE_DANCER:
	case SeedType::SEED_ZOMBIE_GARGANTUAR:
	case SeedType::SEED_ZOMBIE_IMP:
		return aBaseCost;
	default:
	{
		const SeedType aPlant = theSeedType == SEED_IMITATER && theImitaterType != SEED_NONE ? theImitaterType : theSeedType;
		if (gLawnApp->mBoard && gLawnApp->IsSoloAdventurePuffShroom(aPlant))
			return 0;
		return gLawnApp->GetRelayPerks().SeedCost(aBaseCost, aPlant);
	}
	}
}

std::string Plant::GetNameString(SeedType theSeedType, SeedType theImitaterType)
{
	if (theSeedType == SEED_SOLAR_SAGE) return gLawnApp->GetString("SOLAR_SAGE", "Solar Sage");
	if (theSeedType == SEED_SNAPDRAGON) return gLawnApp->GetString("SNAPDRAGON", "Snapdragon");
	if (theSeedType == SEED_LIGHTNING_REED) return gLawnApp->GetString("LIGHTNING_REED", "Lightning Reed");
	if (theSeedType == SEED_BONKCHOY) return gLawnApp->GetString("BONKCHOY", "Bonk Choy");
	if (theSeedType == SEED_PRIMAL_PEASHOOTER) return gLawnApp->GetString("PRIMAL_PEASHOOTER", "Primal Peashooter");
	if (theSeedType == SEED_PRIMAL_SUNFLOWER) return gLawnApp->GetString("PRIMAL_SUNFLOWER", "Primal Sunflower");
	if (theSeedType == SEED_ICEBERG_LETTUCE) return gLawnApp->GetString("ICEBERG_LETTUCE", "Iceberg Lettuce");
	if (theSeedType == SEED_BLOOMERANG) return gLawnApp->GetString("BLOOMERANG", "Bloomerang");
	const PlantDefinition& aPlantDef = GetPlantDefinition(theSeedType);
	std::string aName = std::format("[{}]", aPlantDef.mPlantName);
	std::string aTranslatedName(PvzpStringTranslate(aName));

	if (theSeedType == SeedType::SEED_IMITATER && theImitaterType != SeedType::SEED_NONE)
	{
		if (IsImitaterTarget(theImitaterType))
			return std::format("{} {}", aTranslatedName, GetNameString(theImitaterType, SEED_NONE));
	}

	return aTranslatedName;
}

std::string Plant::GetToolTip(SeedType theSeedType)
{
	if (theSeedType == SEED_SOLAR_SAGE) return gLawnApp->GetString("SOLAR_SAGE_TOOLTIP", "Purifies a zombie on contact or smites an immune foe. No direct sun in Score.");
	if (theSeedType == SEED_SNAPDRAGON)
		return gLawnApp->GetString("SNAPDRAGON_TOOLTIP", "Breathes scorching dragon fire across a 3x2 area in front, bypassing front shields and building Burn.");
	if (theSeedType == SEED_LIGHTNING_REED)
		return gLawnApp->GetString("LIGHTNING_REED_TOOLTIP", "Chains shield-piercing lightning across three lanes. The first bolt can pop balloons.");
	if (theSeedType == SEED_BONKCHOY)
		return gLawnApp->GetString("BONKCHOY_TOOLTIP", "Punches both ways and finishes weakened foes. Kills and assists charge a flurry triggered by nearby enemies.");
	if (theSeedType == SEED_PRIMAL_PEASHOOTER)
		return gLawnApp->GetString("PRIMAL_PEASHOOTER_TOOLTIP", "Rock peas have a 50% chance to push enemies back and stun for 0.5s. Each target has a 2s cooldown. Vehicles and Zomboss are immune.");
	if (theSeedType == SEED_PRIMAL_SUNFLOWER)
		return gLawnApp->GetString("PRIMAL_SUNFLOWER_TOOLTIP", "Produces 50 sun day or night, first after 6 to 12 seconds, then every 32 seconds. Base cycles charge 10%, crit cycles charge 50% total. Full charge adds 1 extra sun of this cycle's value.");
	if (theSeedType == SEED_ICEBERG_LETTUCE)
		return gLawnApp->GetString("ICEBERG_LETTUCE_TOOLTIP", "On contact, releases mist for 1.5s. Every 0.15s it bypasses shields, adds 10% ice buildup and chills zombies on its tile for 4s.");
	if (theSeedType == SEED_BLOOMERANG)
		return gLawnApp->GetString("BLOOMERANG_TOOLTIP", "Hits up to three targets each way and bypasses front shields.");
	if (theSeedType == SEED_INSTANT_COFFEE)
		return gLawnApp->GetString("COFFEE_BEAN_CAFFEINE_TOOLTIP", "Gives a compatible plant a temporary boost to attack and sun production speed.");
	if (theSeedType == SEED_GATLINGPEA)
		return gLawnApp->GetString("GATLING_PEA_TOOLTIP", "Fires four peas per burst. Plant directly on any valid tile.");
	if (theSeedType == SEED_TWINSUNFLOWER)
		return gLawnApp->GetString("TWIN_SUNFLOWER_TOOLTIP", "Produces two sun each round. Plant directly on any valid tile.");
	if (theSeedType == SEED_GLOOMSHROOM)
		return gLawnApp->GetString("GLOOM_SHROOM_TOOLTIP", "Sprays four times in a 3x3 area, bypassing front shields. Plant directly. Active day and night.");
	if (theSeedType == SEED_CATTAIL)
		return gLawnApp->GetString("CATTAIL_TOOLTIP", "Fires two homing spikes and prioritizes Balloon Zombies. Plant directly on land or water.");
	if (theSeedType == SEED_WINTERMELON)
		return gLawnApp->GetString("WINTER_MELON_TOOLTIP",
			"Plant directly on any valid tile. Ice melons slow zombies in a 3x3 area and add 5% freeze buildup per eligible hit.");
	if (theSeedType == SEED_SPIKEROCK)
		return gLawnApp->GetString("SPIKEROCK_TOOLTIP",
			"Plant directly on valid ground. Strikes twice and withstands nine crushing hits.");
	if (theSeedType == SEED_COBCANNON)
	{
		if (gLawnApp->mBoard && gLawnApp->mBoard->IsCobCannonCompressed())
			return gLawnApp->GetString("COB_CANNON_COMPRESSED_TOOLTIP",
				"Plant directly on one valid tile. Select the loaded cannon and aim at the target tile.");
		return gLawnApp->GetString("COB_CANNON_TOOLTIP",
			"Plant directly across two adjacent tiles in one lane. Select the loaded cannon and aim at the target tile.");
	}

	const PlantDefinition& aPlantDef = GetPlantDefinition(theSeedType);
	std::string aToolTip = std::format("[{}_TOOLTIP]", aPlantDef.mPlantName);
	return std::string(PvzpStringTranslate(aToolTip));
}

int Plant::GetRefreshTime(SeedType theSeedType, SeedType theImitaterType)
{
	if (Challenge::IsZombieSeedType(theSeedType))
	{
		return 0;
	}

	if (theSeedType == SeedType::SEED_IMITATER && theImitaterType != SeedType::SEED_NONE)
	{
		return IsImitaterTarget(theImitaterType) ? GetRefreshTime(theImitaterType, SEED_NONE) : 0;
	}
	else
	{
		if (theSeedType == SEED_SOLAR_SAGE) return int(std::lround(100 * ActiveGameConfig::Number("solar_sage.cooldownSec", 25, 0.01, 600)));
		if (theSeedType == SEED_SNAPDRAGON) return ActiveGameConfig::SnapdragonCooldownTicks();
		if (theSeedType == SEED_LIGHTNING_REED) return ActiveGameConfig::Int("lightning_reed.cooldown_ticks", 750, 1, 60000);
		if (theSeedType == SEED_BONKCHOY) return ActiveGameConfig::Int("bonkchoy.cooldown_ticks", 750, 1, 60000);
		if (theSeedType == SEED_PRIMAL_PEASHOOTER) return ActiveGameConfig::Int("primal_peashooter.cooldown_ticks", 750, 1, 60000);
		if (theSeedType == SEED_PRIMAL_SUNFLOWER) return ActiveGameConfig::Int("primal_sunflower.cooldown_ticks", 1000, 1, 60000);
		if (theSeedType == SEED_ICEBERG_LETTUCE) return ActiveGameConfig::Int("iceberg_lettuce.cooldown_ticks", 2000, 1, 60000);
		if (theSeedType == SEED_BLOOMERANG) return ActiveGameConfig::Int("bloomerang.cooldown_ticks", 750, 1, 60000);
		const PlantDefinition& aPlantDef = GetPlantDefinition(theSeedType);
		return aPlantDef.mRefreshTime;
	}
}

bool Plant::IsNocturnal(SeedType theSeedtype)
{
	return theSeedtype == SeedType::SEED_PUFFSHROOM;
}

bool Plant::IsFungus(SeedType theSeedtype)
{
	return
		theSeedtype == SeedType::SEED_PUFFSHROOM ||
		theSeedtype == SeedType::SEED_SUNSHROOM ||
		theSeedtype == SeedType::SEED_FUMESHROOM ||
		theSeedtype == SeedType::SEED_HYPNOSHROOM ||
		theSeedtype == SeedType::SEED_SCAREDYSHROOM ||
		theSeedtype == SeedType::SEED_ICESHROOM ||
		theSeedtype == SeedType::SEED_DOOMSHROOM ||
		theSeedtype == SeedType::SEED_SEASHROOM ||
		theSeedtype == SeedType::SEED_MAGNETSHROOM ||
		theSeedtype == SeedType::SEED_GLOOMSHROOM;
}

bool Plant::IsAquatic(SeedType theSeedType)
{
	return
		theSeedType == SeedType::SEED_LILYPAD ||
		theSeedType == SeedType::SEED_TANGLEKELP ||
		theSeedType == SeedType::SEED_SEASHROOM ||
		theSeedType == SeedType::SEED_CATTAIL;
}

bool Plant::IsFlying(SeedType theSeedtype)
{
	return theSeedtype == SeedType::SEED_INSTANT_COFFEE;
}

bool Plant::IsUpgrade(SeedType theSeedtype)
{
	return
		theSeedtype == SeedType::SEED_GOLD_MAGNET;
}

bool Plant::IsShopPurpleCard(SeedType theSeedType)
{
	switch (theSeedType)
	{
	case SeedType::SEED_GATLINGPEA:
	case SeedType::SEED_TWINSUNFLOWER:
	case SeedType::SEED_GLOOMSHROOM:
	case SeedType::SEED_CATTAIL:
	case SeedType::SEED_WINTERMELON:
	case SeedType::SEED_GOLD_MAGNET:
	case SeedType::SEED_SPIKEROCK:
	case SeedType::SEED_COBCANNON:
		return true;
	default:
		return false;
	}
}

bool Plant::OccupiesColumn(int theColumn) const
{
	const SeedType aSeed = mSeedType == SEED_IMITATER ? mImitaterType : mSeedType;
	return theColumn == mPlantCol ||
		(aSeed == SEED_COBCANNON && theColumn == mPlantCol + 1 && !mBoard->IsCobCannonCompressed());
}

Rect Plant::GetPlantRect()
{
	Rect aRect;
	if (mSeedType == SeedType::SEED_TALLNUT)
	{
		aRect = Rect(mX + 10, mY, mWidth, mHeight);
	}
	else if (mSeedType == SeedType::SEED_PUMPKINSHELL)
	{
		aRect = Rect(mX, mY, mWidth - 20, mHeight);
	}
	else if (mSeedType == SeedType::SEED_COBCANNON)
	{
		aRect = IsInPlay() && mBoard->IsCobCannonCompressed()
			? Rect(mX + static_cast<int>(CobCannonTuning::CompressedOffsetX), mY, 70, 80) : Rect(mX, mY, 140, 80);
	}
	else
	{
		aRect = Rect(mX + 10, mY, mWidth - 20, mHeight);
	}

	return aRect;
}

Rect Plant::GetPlantAttackRect(PlantWeapon thePlantWeapon)
{
	Rect aRect;
	if (mApp->IsWallnutBowlingLevel())
	{
		aRect = Rect(mX, mY, mWidth - 20, mHeight);
	}
	else if (thePlantWeapon == PlantWeapon::WEAPON_SECONDARY && mSeedType == SeedType::SEED_SPLITPEA)
	{
		aRect = Rect(0, mY, mX + 16, mHeight);
	}
	else switch (mSeedType)
	{
	case SeedType::SEED_LEFTPEATER:     aRect = Rect(0,             mY,             mX,                 mHeight);               break;
	case SeedType::SEED_SQUASH:         aRect = Rect(mX + 20,       mY,             mWidth - 35,        mHeight);               break;
	case SeedType::SEED_CHOMPER:        aRect = Rect(mX + 80,       mY,             40,                 mHeight);               break;
	case SeedType::SEED_SPIKEWEED:
	case SeedType::SEED_SPIKEROCK:      aRect = Rect(mX + 20,       mY,             mWidth - 50,        mHeight);               break;
	case SeedType::SEED_POTATOMINE:     aRect = Rect(mX,            mY,             mWidth - 25,        mHeight);               break;
	case SeedType::SEED_TORCHWOOD:      aRect = Rect(mX + 50,       mY,             30,                 mHeight);               break;
	case SeedType::SEED_PUFFSHROOM:     aRect = Rect(mX + 60,       mY,             230 + ActiveStarEffects().rangeBonusPx +
		mApp->GetRelayPerks().PuffShroomRangeBonusPx(), mHeight); break;
	case SeedType::SEED_SEASHROOM:      aRect = Rect(mX + 60,       mY,             GetPlantDefinition(mSeedType).mAttackRangePx +
		(mBoard ? ActiveStarEffects().rangeBonusPx : 0), mHeight); break;
	case SeedType::SEED_FUMESHROOM:     aRect = Rect(mX + 60,       mY,             340,                mHeight);               break;
	case SeedType::SEED_GLOOMSHROOM:    aRect = Rect(mX - 80,       mY - 80,        240,                240);                   break;
	case SeedType::SEED_SNAPDRAGON:
	{
		const auto span = SnapdragonRules::HorizontalSpan(mX,
			IsSnapdragonBurstReady() ? ActiveGameConfig::SnapdragonStar3BurstRangeColsForward() : ActiveGameConfig::SnapdragonRangeColsForward());
		const int rowsHalf = ActiveGameConfig::SnapdragonRangeRowsHalf();
		aRect = Rect(span.xMin, mY - rowsHalf * 80, span.xMax - span.xMin, (rowsHalf * 2 + 1) * 80);
		break;
	}
	case SeedType::SEED_TANGLEKELP:     aRect = Rect(mX,            mY,             mWidth,             mHeight);               break;
	case SeedType::SEED_CATTAIL:        aRect = Rect(-BOARD_WIDTH,  -BOARD_HEIGHT,  BOARD_WIDTH * 2,    BOARD_HEIGHT * 2);      break;
	default:                            aRect = Rect(mX + 60,       mY,             BOARD_WIDTH,        mHeight);               break;
	}

	return aRect;
}

void Plant::PreloadPlantResources(SeedType theSeedType)
{
	// Extension XML and texture descriptors are created on first use.
	if (theSeedType >= SEED_EXT_FIRST) return;
	const PlantDefinition& aPlantDef = GetPlantDefinition(theSeedType);
	if (aPlantDef.mReanimationType != ReanimationType::REANIM_NONE)
	{
		ReanimatorEnsureDefinitionLoaded(aPlantDef.mReanimationType, true);
	}

	if (theSeedType == SeedType::SEED_CHERRYBOMB)
	{
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_ZOMBIE_CHARRED, true);
	}
	else if (theSeedType == SeedType::SEED_JALAPENO)
	{
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_JALAPENO_FIRE, true);
	}
	else if (theSeedType == SeedType::SEED_TORCHWOOD)
	{
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_FIRE_PEA, true);
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_JALAPENO_FIRE, true);
	}
	else if (Plant::IsNocturnal(theSeedType))
	{
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_SLEEPING, true);
	}
}

void Plant::PlayIdleAnim(float theRate)
{
	Reanimation* aBodyReanim = mApp->ReanimationTryToGet(mBodyReanimID);
	if (aBodyReanim)
	{
		PlayBodyReanim("anim_idle", ReanimLoopType::REANIM_LOOP, 20, theRate);
		if (mApp->IsIZombieLevel())
		{
			aBodyReanim->mAnimRate = 0.0f;
		}
	}
}
