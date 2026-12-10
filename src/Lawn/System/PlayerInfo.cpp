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

#include <bit>
#include <filesystem>
#include <format>

#include "DataSync.h"
#include <algorithm>
#include "PlayerInfo.h"
#include "../LawnCommon.h"
#include "../Widget/ChallengeScreen.h"
#include "../../PvzpLib/PvzpDebug.h"
#include "../../PvzpLib/PvzpCommon.h"
#include "FileSystem.h"
#include "misc/Buffer.h"
#include "../../SexyAppFramework/SexyAppBase.h"
#include <charconv>

static int gUserVersion = 12;

static std::string RelayAvatarFileName(ulong theProfileId)
{
	return GetAppDataPath(std::format("userdata/relay-avatar-{}.txt", theProfileId));
}

static std::string PlantStarFileName(uint32_t theProfileId)
{
	return GetAppDataPath(std::format("userdata/relay-stars-{}.json", theProfileId));
}

static std::string CustomMinigameFileName(uint32_t theProfileId)
{
	return GetAppDataPath(std::format("userdata/custom-minigames-{}.json", theProfileId));
}

PlantStarSave& PlayerInfo::GetPlantStarSave()
{
	mPlantStarSave.Load(PathFromU8(PlantStarFileName(mId)));
	return mPlantStarSave;
}

uint32_t PlayerInfo::GetCustomMinigameRecord(GameMode theGameMode) const
{
	return mCustomMinigameSave.GetRecord(theGameMode);
}

void PlayerInfo::IncrementCustomMinigameRecord(GameMode theGameMode)
{
	mCustomMinigameSave.Load(PathFromU8(CustomMinigameFileName(mId)));
	mCustomMinigameSave.IncrementRecord(theGameMode);
}

void PlayerInfo::ResetCustomMinigameRecord(GameMode theGameMode)
{
	mCustomMinigameSave.Load(PathFromU8(CustomMinigameFileName(mId)));
	mCustomMinigameSave.ResetRecord(theGameMode);
}

// Convert PottedPlant between little-endian file format and native byte order.
// No-op on little-endian machines (entire function optimized away at compile time).
static inline void PottedPlantFromLE(PottedPlant& p)
{
	if constexpr (std::endian::native == std::endian::little)
		return;

	p.mSeedType = static_cast<SeedType>(FromLE32(static_cast<uint32_t>(p.mSeedType)));
	p.mWhichZenGarden = static_cast<GardenType>(FromLE32(static_cast<uint32_t>(p.mWhichZenGarden)));
	p.mX = static_cast<int32_t>(FromLE32(static_cast<uint32_t>(p.mX)));
	p.mY = static_cast<int32_t>(FromLE32(static_cast<uint32_t>(p.mY)));
	p.mFacing = static_cast<PottedPlant::FacingDirection>(FromLE32(static_cast<uint32_t>(p.mFacing)));
	p.mLastWateredTime = static_cast<int64_t>(FromLE64(static_cast<uint64_t>(p.mLastWateredTime)));
	p.mDrawVariation = static_cast<DrawVariation>(FromLE32(static_cast<uint32_t>(p.mDrawVariation)));
	p.mPlantAge = static_cast<PottedPlantAge>(FromLE32(static_cast<uint32_t>(p.mPlantAge)));
	p.mTimesFed = static_cast<int32_t>(FromLE32(static_cast<uint32_t>(p.mTimesFed)));
	p.mFeedingsPerGrow = static_cast<int32_t>(FromLE32(static_cast<uint32_t>(p.mFeedingsPerGrow)));
	p.mPlantNeed = static_cast<PottedPlantNeed>(FromLE32(static_cast<uint32_t>(p.mPlantNeed)));
	p.mLastNeedFulfilledTime = static_cast<int64_t>(FromLE64(static_cast<uint64_t>(p.mLastNeedFulfilledTime)));
	p.mLastFertilizedTime = static_cast<int64_t>(FromLE64(static_cast<uint64_t>(p.mLastFertilizedTime)));
	p.mLastChocolateTime = static_cast<int64_t>(FromLE64(static_cast<uint64_t>(p.mLastChocolateTime)));
	p.mFutureAttribute[0] = static_cast<int64_t>(FromLE64(static_cast<uint64_t>(p.mFutureAttribute[0])));
}

// ToLE is identical to FromLE for byte swapping (both swap on big-endian, no-op on little-endian)
static inline void PottedPlantToLE(PottedPlant& p) { PottedPlantFromLE(p); }

PlayerInfo::PlayerInfo()
{
	Reset();
}

void PlayerInfo::SyncSummary(DataSync& theSync)
{
	theSync.SyncString(mName);
	theSync.SyncUInt32(mUseSeq);
	theSync.SyncUInt32(mId);
}

void PlayerInfo::SyncDetails(DataSync& theSync)
{
	if (theSync.GetReader())
	{
		Reset();
	}

	int aVersion = gUserVersion;
	theSync.SyncUInt32(aVersion);
	theSync.SetVersion(aVersion);
	if (aVersion != gUserVersion)
	{
		return;
	}

	theSync.SyncUInt32(mLevel);
	theSync.SyncUInt32(mCoins);
	theSync.SyncUInt32(mFinishedAdventure);
	for (int i = 0; i < 100; i++)
	{
		theSync.SyncUInt32(mChallengeRecords[i]);
	}
	for (int i = 0; i < 80; i++)
	{
		theSync.SyncUInt32(mPurchases[i]);
	}
	theSync.SyncUInt32(mPlayTimeActivePlayer);
	theSync.SyncUInt32(mPlayTimeInactivePlayer);
	theSync.SyncUInt32(mHasUsedCheatKeys);
	theSync.SyncUInt32(mHasWokenStinky);
	theSync.SyncUInt32(mDidntPurchasePacketUpgrade);
	theSync.SyncUInt32(mLastStinkyChocolateTime);
	theSync.SyncUInt32(mStinkyPosX);
	theSync.SyncUInt32(mStinkyPosY);
	theSync.SyncUInt32(mHasUnlockedMinigames);
	theSync.SyncUInt32(mHasUnlockedPuzzleMode);
	theSync.SyncUInt32(mHasNewMiniGame);
	theSync.SyncUInt32(mHasNewScaryPotter);
	theSync.SyncUInt32(mHasNewIZombie);
	theSync.SyncUInt32(mHasNewSurvival);
	theSync.SyncUInt32(mHasUnlockedSurvivalMode);
	theSync.SyncUInt32(mNeedsMessageOnGameSelector);
	theSync.SyncUInt32(mNeedsMagicTacoReward);
	theSync.SyncUInt32(mHasSeenStinky);
	theSync.SyncUInt32(mHasSeenUpsell);
	theSync.SyncUInt32(mPlaceHolderPlayerStats);
	theSync.SyncUInt32(mNumPottedPlants);

	PVZP_ASSERT(mNumPottedPlants <= MAX_POTTED_PLANTS);
	for (int i = 0; i < mNumPottedPlants; i++)
	{
		if (theSync.GetWriter())
			PottedPlantToLE(mPottedPlant[i]);
		theSync.SyncBytes(&mPottedPlant[i], sizeof(PottedPlant));
		PottedPlantFromLE(mPottedPlant[i]);
	}

	// achievements are stored as 20 x 16-bit values (0/1): https://plantsvszombies.fandom.com/wiki/User_file_format
	for (int i = 0; i < 20; i++)
	{
		uint16_t aAchievementValue = mEarnedAchievements[i] ? 1 : 0;
		theSync.SyncUInt16(aAchievementValue);
		if (theSync.GetReader())
		{
			mEarnedAchievements[i] = (aAchievementValue != 0);
			mShownAchievements[i] = mEarnedAchievements[i];
		}
	}

	if (theSync.GetReader())
	{
		try
		{
			uint8_t aZombatarAccepted = 0;
			theSync.SyncUInt8(aZombatarAccepted);
			mZombatarAccepted = aZombatarAccepted ? 1 : 0;

			uint32_t aZombatarHeadCount = 0;
			theSync.SyncUInt32(aZombatarHeadCount);
			if (aZombatarHeadCount > MAX_ZOMBATAR_HEADS)
			{
				throw DataReaderException();
			}

			mZombatarHeadCount = aZombatarHeadCount;
			mZombatarData.resize(static_cast<size_t>(mZombatarHeadCount) * ZOMBATAR_RECORD_SIZE);
			if (!mZombatarData.empty())
			{
				theSync.SyncBytes(mZombatarData.data(), static_cast<uint32_t>(mZombatarData.size()));
			}
			{
				uint8_t aMiniGameFlags[0x14]; // consumed and discarded: derived from mChallengeRecords on save
				theSync.SyncBytes(aMiniGameFlags, sizeof(aMiniGameFlags));
			}

			uint8_t aZombatarCreatedBefore = 0;
			theSync.SyncUInt8(aZombatarCreatedBefore);
			mZombatarCreatedBefore = aZombatarCreatedBefore ? 1 : 0;
		}
		catch (DataReaderException&)
		{
			mZombatarAccepted = 0;
			mZombatarHeadCount = 0;
			mZombatarData.clear();
			mZombatarCreatedBefore = 0;
		}
		return;
	}

	uint8_t aZombatarAccepted = mZombatarAccepted ? 1 : 0;
	theSync.SyncUInt8(aZombatarAccepted);
	mZombatarAccepted = aZombatarAccepted;

	mZombatarHeadCount = static_cast<uint32_t>(mZombatarData.size() / ZOMBATAR_RECORD_SIZE);
	if (mZombatarHeadCount > MAX_ZOMBATAR_HEADS)
	{
		mZombatarHeadCount = MAX_ZOMBATAR_HEADS;
		mZombatarData.resize(static_cast<size_t>(mZombatarHeadCount) * ZOMBATAR_RECORD_SIZE);
	}
	uint32_t aZombatarDataBytes = mZombatarHeadCount * ZOMBATAR_RECORD_SIZE;
	theSync.SyncUInt32(mZombatarHeadCount);
	if (aZombatarDataBytes > 0)
	{
		theSync.SyncBytes(mZombatarData.data(), aZombatarDataBytes);
	}
	{
		uint8_t aMiniGameFlags[0x14] = {};
		for (int i = 0; i < 20; i++)
		{
			aMiniGameFlags[i] = mChallengeRecords[i + 0x0F] > 0 ? 1 : 0;
		}
		theSync.SyncBytes(aMiniGameFlags, sizeof(aMiniGameFlags));
	}

	uint8_t aZombatarCreatedBefore = mZombatarCreatedBefore ? 1 : 0;
	theSync.SyncUInt8(aZombatarCreatedBefore);
	mZombatarCreatedBefore = aZombatarCreatedBefore;
}

void PlayerInfo::LoadDetails()
{
	try
	{
		Buffer aBuffer;
		std::string aFileName = GetAppDataPath(std::format("userdata/user{}.dat", mId));
		if (!gSexyAppBase->ReadBufferFromFile(aFileName, &aBuffer, false))
		{
			mCustomMinigameSave.Load(PathFromU8(CustomMinigameFileName(mId)));
			return;
		}

		DataReader aReader;
		aReader.OpenMemory(aBuffer.GetDataPtr(), aBuffer.GetDataLen(), false);
		DataSync aSync(aReader);
		SyncDetails(aSync);
		mCustomMinigameSave.Load(PathFromU8(CustomMinigameFileName(mId)));
	}
	catch (DataReaderException&)
	{
		PvzpLogLn("Failed to player data, resetting it");
		Reset();
	}
}

bool PlayerInfo::SaveDetails(bool theAtomic)
{
	mCustomMinigameSave.Save();

	DataWriter aWriter;
	aWriter.OpenMemory();
	DataSync aSync(aWriter);
	SyncDetails(aSync);

	MkDir(GetAppDataPath("userdata"));
	std::string aFileName = GetAppDataPath(std::format("userdata/user{}.dat", mId));
	if (!theAtomic)
		return gSexyAppBase->WriteBytesToFile(aFileName, aWriter.GetDataPtr(), aWriter.GetDataLen());

	const std::string aTemporaryName = aFileName + ".coins.tmp";
	const auto aTemporaryPath = PathFromU8(aTemporaryName);
	std::error_code anError;
	if (gSexyAppBase->WriteBytesToFile(aTemporaryName, aWriter.GetDataPtr(), aWriter.GetDataLen()))
	{
		std::filesystem::rename(aTemporaryPath, PathFromU8(aFileName), anError);
		if (!anError)
			return true;
	}
	std::filesystem::remove(aTemporaryPath, anError);
	return false;
}

int PlayerInfo::LoadRelayAvatarId() const
{
	std::string aValue;
	int anAvatarId;
	if (gSexyAppBase->ReadUTF8StringFromFile(RelayAvatarFileName(mId), &aValue) && !aValue.empty())
	{
		const auto* anEnd = aValue.data() + aValue.size();
		const auto aParsed = std::from_chars(aValue.data(), anEnd, anAvatarId);
		if (aParsed.ec == std::errc{} && aParsed.ptr == anEnd)
			return anAvatarId;
	}
	return gSexyAppBase->RegistryReadInteger(std::format("RelayAvatar.{}", mId), &anAvatarId) ? anAvatarId : 0;
}

void PlayerInfo::SaveRelayAvatarId(int theAvatarId) const
{
	const auto aValue = std::to_string(theAvatarId);
	gSexyAppBase->WriteBytesToFile(RelayAvatarFileName(mId), aValue.data(), aValue.size());
}

void PlayerInfo::DeleteUserFiles()
{
	std::string aFilename = GetAppDataPath(std::format("userdata/user{}.dat", mId));
	gSexyAppBase->EraseFile(aFilename);
	gSexyAppBase->EraseFile(RelayAvatarFileName(mId));
	const auto aPlantStarFile = PlantStarFileName(mId);
	for (const auto* aSuffix : {"", ".bak", ".tmp", ".bak.tmp"})
		gSexyAppBase->EraseFile(aPlantStarFile + aSuffix);
	const auto aCustomMinigameFile = CustomMinigameFileName(mId);
	for (const auto* aSuffix : {"", ".bak", ".tmp", ".bak.tmp"})
		gSexyAppBase->EraseFile(aCustomMinigameFile + aSuffix);
	gSexyAppBase->RegistryEraseValue(std::format("RelayAvatar.{}", mId));

	for (int i = 0; i < static_cast<int>(GameMode::NUM_GAME_MODES); i++)
	{
		std::string aFileName = GetSavedGameName((GameMode)i, mId);
		gSexyAppBase->EraseFile(aFileName);
		std::string aLegacyFileName = GetLegacySavedGameName((GameMode)i, mId);
		gSexyAppBase->EraseFile(aLegacyFileName);
	}
}

void PlayerInfo::Reset()
{
	mPlantCriticalHits = {};
	mLevel = 1;
	mCoins = 0;
	mFinishedAdventure = 0;
	memset(mChallengeRecords, 0, sizeof(mChallengeRecords));
	memset(mPurchases, 0, sizeof(mPurchases));
	mPlayTimeActivePlayer = 0;
	mPlayTimeInactivePlayer = 0;
	mHasUsedCheatKeys = 0;
	mHasWokenStinky = 0;
	mDidntPurchasePacketUpgrade = 0;
	mLastStinkyChocolateTime = 0;
	mStinkyPosX = 0;
	mStinkyPosY = 0;
	mHasUnlockedMinigames = 0;
	mHasUnlockedPuzzleMode = 0;
	mHasNewMiniGame = 0;
	mHasNewScaryPotter = 0;
	mHasNewIZombie = 0;
	mHasNewSurvival = 0;
	mHasUnlockedSurvivalMode = 0;
	mNeedsMessageOnGameSelector = 0;
	mNeedsMagicTacoReward = 0;
	mHasSeenStinky = 0;
	mHasSeenUpsell = 0;
	mPlaceHolderPlayerStats = 0;
	memset(mPottedPlant, 0, sizeof(mPottedPlant));
	mNumPottedPlants = 0;
	memset(mEarnedAchievements, 0, sizeof(mEarnedAchievements));
	memset(mShownAchievements, 0, sizeof(mShownAchievements));
	mZombatarAccepted = 0;
	mZombatarHeadCount = 0;
	mZombatarData.clear();
	mZombatarCreatedBefore = 0;
	mCustomMinigameSave.Reset();
}

void PlayerInfo::AddCoins(int theAmount)
{
	mCoins += theAmount;
	mCoins = std::clamp(mCoins, 0, 99999);
}

void PlayerInfo::ResetChallengeRecord(GameMode theGameMode)
{
	if (CustomMinigameSave::ModeToSlot(theGameMode) >= 0)
	{
		ResetCustomMinigameRecord(theGameMode);
		return;
	}
	int aGameMode = static_cast<int>(theGameMode) - static_cast<int>(GameMode::GAMEMODE_SURVIVAL_NORMAL_STAGE_1);
	PVZP_ASSERT(aGameMode >= 0 && aGameMode <= NUM_CHALLENGE_MODES);
	mChallengeRecords[aGameMode] = 0;
}

void PottedPlant::InitializePottedPlant(SeedType theSeedType)
{
	memset(this, 0, sizeof(PottedPlant));
	mSeedType = theSeedType;
	mDrawVariation = DrawVariation::VARIATION_NORMAL;
	mLastWateredTime = 0;
	mFacing = static_cast<FacingDirection>(RandRangeInt(static_cast<int>(FacingDirection::FACING_RIGHT), static_cast<int>(FacingDirection::FACING_LEFT)));
	mPlantAge = PottedPlantAge::PLANTAGE_SPROUT;
	mTimesFed = 0;
	mWhichZenGarden = GardenType::GARDEN_MAIN;
	mFeedingsPerGrow = RandRangeInt(3, 5);
	mPlantNeed = PottedPlantNeed::PLANTNEED_NONE;
	mLastNeedFulfilledTime = 0;
	mLastFertilizedTime = 0;
	mLastChocolateTime = 0;
}
