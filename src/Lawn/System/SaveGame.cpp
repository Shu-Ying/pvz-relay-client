#include "WeatherOverlaySystem.h"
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

#include "SolarSageSideTable.h"
#include "Music.h"
#include "PuppeteerSideTable.h"
#include "TombRaiserSideTable.h"
#include "SnapdragonSideTable.h"
#include "MeteorShowerSideTable.h"
#include "SaveGame.h"
#include "../Board.h"
#include "../Challenge.h"
#include "../SeedPacket.h"
#include "../../LawnApp.h"
#include "../CursorObject.h"
#include "../../Resources.h"
#include "../../ConstEnums.h"
#include "../MessageWidget.h"
#include "../../PvzpLib/Trail.h"
#include "zlib.h"
#include "../../PvzpLib/Attachment.h"
#include "../../PvzpLib/Reanimator.h"
#include "../../PvzpLib/PvzpParticle.h"
#include "../../PvzpLib/EffectSystem.h"
#include "../../PvzpLib/DataArray.h"
#include "../../PvzpLib/PvzpList.h"
#include "DataSync.h"
#include "PlantStars.h"
#include "BurnState.h"
#include "ZombieElementComponent.h"
#include "misc/Buffer.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <type_traits>
#include <unordered_set>
#include <vector>

static constexpr const char* FILE_COMPILE_TIME_STRING = "Jul  2 201011:47:03"; // save files are tied to this exact timestamp string
static constexpr const uint32_t SAVE_FILE_MAGIC_NUMBER = 0xFEEDDEAD;
static constexpr const uint32_t SAVE_FILE_VERSION = 2U;
static const uint32_t SAVE_FILE_DATE = crc32(0, (Bytef*)FILE_COMPILE_TIME_STRING, strlen(FILE_COMPILE_TIME_STRING));

static constexpr const char SAVE_FILE_MAGIC_V4[12] = "PVZP_SAVE4";
static constexpr const uint32_t SAVE_FILE_V4_FIRST_VERSION = 1U;
static constexpr const uint32_t SAVE_FILE_V4_VERSION = 2U;

struct SaveFileHeaderV4
{
	char		mMagic[12];
	uint32_t	mVersion;
	uint32_t	mPayloadSize;
	uint32_t	mPayloadCrc;
};

struct SaveFileHeader
{
	uint32_t	mMagicNumber;
	uint32_t	mBuildVersion;
	uint32_t	mBuildDate;
};

enum SaveChunkTypeV4
{
	SAVE4_CHUNK_BOARD_BASE = 1,
	SAVE4_CHUNK_ZOMBIES = 2,
	SAVE4_CHUNK_PLANTS = 3,
	SAVE4_CHUNK_PROJECTILES = 4,
	SAVE4_CHUNK_COINS = 5,
	SAVE4_CHUNK_MOWERS = 6,
	SAVE4_CHUNK_GRIDITEMS = 7,
	SAVE4_CHUNK_PARTICLE_EMITTERS = 8,
	SAVE4_CHUNK_PARTICLE_PARTICLES = 9,
	SAVE4_CHUNK_PARTICLE_SYSTEMS = 10,
	SAVE4_CHUNK_REANIMATIONS = 11,
	SAVE4_CHUNK_TRAILS = 12,
	SAVE4_CHUNK_ATTACHMENTS = 13,
	SAVE4_CHUNK_CURSOR = 14,
	SAVE4_CHUNK_CURSOR_PREVIEW = 15,
	SAVE4_CHUNK_ADVICE = 16,
	SAVE4_CHUNK_SEEDBANK = 17,
	SAVE4_CHUNK_SEEDPACKETS = 18,
	SAVE4_CHUNK_CHALLENGE = 19,
	SAVE4_CHUNK_MUSIC = 20
};

static constexpr const uint32_t SAVE4_CHUNK_VERSION = 1U;

static void AppendU32LE(std::vector<uint8_t>& theOut, uint32_t theValue)
{
	uint8_t aBytes[4];
	aBytes[0] = static_cast<uint8_t>(theValue & 0xFF);
	aBytes[1] = static_cast<uint8_t>((theValue >> 8) & 0xFF);
	aBytes[2] = static_cast<uint8_t>((theValue >> 16) & 0xFF);
	aBytes[3] = static_cast<uint8_t>((theValue >> 24) & 0xFF);
	theOut.insert(theOut.end(), aBytes, aBytes + 4);
}

static void AppendBytes(std::vector<uint8_t>& theOut, const void* theData, size_t theLen)
{
	const uint8_t* aBytes = reinterpret_cast<const uint8_t*>(theData);
	theOut.insert(theOut.end(), aBytes, aBytes + theLen);
}

static void AppendChunk(std::vector<uint8_t>& theOut, uint32_t theChunkType, const std::vector<uint8_t>& theChunkData)
{
	AppendU32LE(theOut, theChunkType);
	AppendU32LE(theOut, static_cast<uint32_t>(theChunkData.size()));
	AppendBytes(theOut, theChunkData.data(), theChunkData.size());
}

class TLVReader
{
public:
	const uint8_t* mData;
	size_t mSize;
	size_t mPos;
	bool mOk;

public:
	TLVReader(const uint8_t* theData, size_t theSize)
		: mData(theData), mSize(theSize), mPos(0), mOk(true)
	{
	}

	bool ReadU32(uint32_t& theValue)
	{
		if (mPos + 4 > mSize)
		{
			mOk = false;
			theValue = 0;
			return false;
		}
		theValue = static_cast<uint32_t>(mData[mPos]) |
			(static_cast<uint32_t>(mData[mPos + 1]) << 8) |
			(static_cast<uint32_t>(mData[mPos + 2]) << 16) |
			(static_cast<uint32_t>(mData[mPos + 3]) << 24);
		mPos += 4;
		return true;
	}

	bool ReadBytes(const uint8_t*& thePtr, size_t theLen)
	{
		if (mPos + theLen > mSize)
		{
			mOk = false;
			thePtr = nullptr;
			return false;
		}
		thePtr = mData + mPos;
		mPos += theLen;
		return true;
	}
};

class PortableSaveContext
{
public:
	bool		mReading = false;
	bool		mFailed = false;
	DataReader*	mReader = nullptr;
	DataWriter*	mWriter = nullptr;

public:
	explicit PortableSaveContext(DataReader& theReader)
	{
		mReading = true;
		mReader = &theReader;
	}

	explicit PortableSaveContext(DataWriter& theWriter)
	{
		mReading = false;
		mWriter = &theWriter;
	}

	void SyncBytes(void* theData, uint32_t theDataLen)
	{
		try
		{
			if (mReading)
			{
				mReader->ReadBytes(theData, theDataLen);
			}
			else
			{
				mWriter->WriteBytes(theData, theDataLen);
			}
		}
		catch (DataReaderException&)
		{
			mFailed = true;
			if (mReading)
				memset(theData, 0, theDataLen);
		}
	}

	void SyncBytes(const void* theData, uint32_t theDataLen)
	{
		if (mReading)
		{
			mFailed = true;
			return;
		}
		mWriter->WriteBytes(theData, theDataLen);
	}

	void SyncBool(bool& theBool)
	{
		if (mReading)
		{
			try
			{
				theBool = mReader->ReadBool();
			}
			catch (DataReaderException&)
			{
				mFailed = true;
				theBool = false;
			}
		}
		else
		{
			mWriter->WriteBool(theBool);
		}
	}

	void SyncUInt32(uint32_t& theValue)
	{
		if (mReading)
		{
			try
			{
				theValue = mReader->ReadUInt32();
			}
			catch (DataReaderException&)
			{
				mFailed = true;
				theValue = 0;
			}
		}
		else
		{
			mWriter->WriteUInt32(theValue);
		}
	}

	void SyncInt32(int32_t& theValue)
	{
		if (mReading)
		{
			try
			{
				theValue = static_cast<int32_t>(mReader->ReadUInt32());
			}
			catch (DataReaderException&)
			{
				mFailed = true;
				theValue = 0;
			}
		}
		else
		{
			mWriter->WriteUInt32(static_cast<uint32_t>(theValue));
		}
	}

	void SyncFloat(float& theValue)
	{
		if (mReading)
		{
			try
			{
				theValue = mReader->ReadFloat();
			}
			catch (DataReaderException&)
			{
				mFailed = true;
				theValue = 0.0f;
			}
		}
		else
		{
			mWriter->WriteFloat(theValue);
		}
	}

	void SyncUInt64(uint64_t& theValue)
	{
		uint32_t aLow = static_cast<uint32_t>(theValue & 0xFFFFFFFFULL);
		uint32_t aHigh = static_cast<uint32_t>((theValue >> 32) & 0xFFFFFFFFULL);
		SyncUInt32(aLow);
		SyncUInt32(aHigh);
		if (mReading)
			theValue = (static_cast<uint64_t>(aHigh) << 32) | aLow;
	}

	void SyncInt64(int64_t& theValue)
	{
		uint64_t aValue = static_cast<uint64_t>(theValue);
		SyncUInt64(aValue);
		if (mReading)
			theValue = static_cast<int64_t>(aValue);
	}

	template <typename TEnum>
	void SyncEnum(TEnum& theEnum)
	{
		static_assert(std::is_enum_v<TEnum> && sizeof(TEnum) == sizeof(int32_t));
		int32_t aValue = mReading ? 0 : static_cast<int32_t>(theEnum);
		SyncInt32(aValue);
		if (mReading)
			theEnum = static_cast<TEnum>(aValue);
	}
};

static void SyncColorPortable(PortableSaveContext& theContext, Color& theColor)
{
	theContext.SyncInt32(theColor.mRed);
	theContext.SyncInt32(theColor.mGreen);
	theContext.SyncInt32(theColor.mBlue);
	theContext.SyncInt32(theColor.mAlpha);
}

static void SyncVector2Portable(PortableSaveContext& theContext, SexyVector2& theVector)
{
	theContext.SyncFloat(theVector.x);
	theContext.SyncFloat(theVector.y);
}

static void SyncMatrixPortable(PortableSaveContext& theContext, SexyMatrix3& theMatrix)
{
	theContext.SyncFloat(theMatrix.m00);
	theContext.SyncFloat(theMatrix.m01);
	theContext.SyncFloat(theMatrix.m02);
	theContext.SyncFloat(theMatrix.m10);
	theContext.SyncFloat(theMatrix.m11);
	theContext.SyncFloat(theMatrix.m12);
	theContext.SyncFloat(theMatrix.m20);
	theContext.SyncFloat(theMatrix.m21);
	theContext.SyncFloat(theMatrix.m22);
}

static void SyncRectPortable(PortableSaveContext& theContext, Rect& theRect)
{
	theContext.SyncInt32(theRect.mX);
	theContext.SyncInt32(theRect.mY);
	theContext.SyncInt32(theRect.mWidth);
	theContext.SyncInt32(theRect.mHeight);
}

static void SyncReanimationDefPortable(PortableSaveContext& theContext, ReanimatorDefinition*& theDefinition)
{
	if (theContext.mReading)
	{
		int aReanimType = 0;
		theContext.SyncInt32(aReanimType);
		if (aReanimType == static_cast<int>(ReanimationType::REANIM_NONE))
		{
			theDefinition = nullptr;
		}
		else if (aReanimType >= 0 && aReanimType < static_cast<int>(ReanimationType::NUM_REANIMS))
		{
			ReanimatorEnsureDefinitionLoaded(static_cast<ReanimationType>(aReanimType), true);
			theDefinition = &gReanimatorDefArray[aReanimType];
		}
		else
		{
			theContext.mFailed = true;
		}
	}
	else
	{
		int aReanimType = static_cast<int>(ReanimationType::REANIM_NONE);
		for (int i = 0; i < static_cast<int>(ReanimationType::NUM_REANIMS); i++)
		{
			ReanimatorDefinition* aDef = &gReanimatorDefArray[i];
			if (theDefinition == aDef)
			{
				aReanimType = i;
				break;
			}
		}
		theContext.SyncInt32(aReanimType);
	}
}

static void SyncParticleDefPortable(PortableSaveContext& theContext, PvzpParticleDefinition*& theDefinition)
{
	if (theContext.mReading)
	{
		int aParticleType = 0;
		theContext.SyncInt32(aParticleType);
		if (aParticleType == static_cast<int>(ParticleEffect::PARTICLE_NONE))
		{
			theDefinition = nullptr;
		}
		else if (aParticleType >= 0 && aParticleType < static_cast<int>(ParticleEffect::NUM_PARTICLES))
		{
			theDefinition = &gParticleDefArray[aParticleType];
		}
		else
		{
			theContext.mFailed = true;
		}
	}
	else
	{
		int aParticleType = static_cast<int>(ParticleEffect::PARTICLE_NONE);
		for (int i = 0; i < static_cast<int>(ParticleEffect::NUM_PARTICLES); i++)
		{
			PvzpParticleDefinition* aDef = &gParticleDefArray[i];
			if (theDefinition == aDef)
			{
				aParticleType = i;
				break;
			}
		}
		theContext.SyncInt32(aParticleType);
	}
}

static void SyncTrailDefPortable(PortableSaveContext& theContext, TrailDefinition*& theDefinition)
{
	if (theContext.mReading)
	{
		int aTrailType = 0;
		theContext.SyncInt32(aTrailType);
		if (aTrailType == TrailType::TRAIL_NONE)
		{
			theDefinition = nullptr;
		}
		else if (aTrailType >= 0 && aTrailType < TrailType::NUM_TRAILS)
		{
			theDefinition = &gTrailDefArray[aTrailType];
		}
		else
		{
			theContext.mFailed = true;
		}
	}
	else
	{
		int aTrailType = TrailType::TRAIL_NONE;
		for (int i = 0; i < TrailType::NUM_TRAILS; i++)
		{
			TrailDefinition* aDef = &gTrailDefArray[i];
			if (theDefinition == aDef)
			{
				aTrailType = i;
				break;
			}
		}
		theContext.SyncInt32(aTrailType);
	}
}

static void SyncImagePortable(PortableSaveContext& theContext, Image*& theImage)
{
	if (theContext.mReading)
	{
		ResourceId aResID = Sexy::ResourceId::RESOURCE_ID_MAX;
		theContext.SyncEnum(aResID);
		if (aResID == Sexy::ResourceId::RESOURCE_ID_MAX)
		{
			theImage = nullptr;
		}
		else
		{
			theImage = GetImageById(aResID);
		}
	}
	else
	{
		ResourceId aResID;
		if (theImage != nullptr)
		{
			aResID = GetIdByImage(theImage);
		}
		else
		{
			aResID = Sexy::ResourceId::RESOURCE_ID_MAX;
		}
		theContext.SyncEnum(aResID);
	}
}

static void SyncDataIDListPortable(PvzpList<uint32_t>* theDataIDList, PortableSaveContext& theContext, PvzpAllocator* theAllocator)
{
	try
	{
		if (theContext.mReading)
		{
			if (theDataIDList)
			{
				theDataIDList->mHead = nullptr;
				theDataIDList->mTail = nullptr;
				theDataIDList->mSize = 0;
				theDataIDList->SetAllocator(theAllocator);
			}

			int aCount = 0;
			theContext.SyncInt32(aCount);
			for (int i = 0; i < aCount; i++)
			{
				uint32_t aDataID = 0;
				theContext.SyncUInt32(aDataID);
				theDataIDList->AddTail(aDataID);
			}
		}
		else
		{
			int aCount = theDataIDList->mSize;
			theContext.SyncInt32(aCount);
			for (PvzpListNode<uint32_t>* aNode = theDataIDList->mHead; aNode != nullptr; aNode = aNode->mNext)
			{
				uint32_t aDataID = aNode->mValue;
				theContext.SyncUInt32(aDataID);
			}
		}
	}
	catch (std::exception&)
	{
		return;
	}
}

static void SyncGameObjectPortable(PortableSaveContext& theContext, GameObject& theObject)
{
	theContext.SyncInt32(theObject.mX);
	theContext.SyncInt32(theObject.mY);
	theContext.SyncInt32(theObject.mWidth);
	theContext.SyncInt32(theObject.mHeight);
	theContext.SyncBool(theObject.mVisible);
	theContext.SyncInt32(theObject.mRow);
	theContext.SyncInt32(theObject.mRenderOrder);
}

static constexpr const uint32_t PORTABLE_FIELD_TAIL = 100U;
static constexpr const uint32_t PORTABLE_FIELD_PLANT_STAR_COMBAT = 101U;
static constexpr const uint32_t PORTABLE_FIELD_MUSHROOM_COMBAT = 102U;
static constexpr const uint32_t PORTABLE_FIELD_THREEPEATER_KELP_COMBAT = 103U;
static constexpr const uint32_t PORTABLE_FIELD_SPIKEWEED_COMBAT = 104U;
static constexpr const uint32_t PORTABLE_FIELD_TORCHWOOD_TALLNUT_COMBAT = 105U;
static constexpr const uint32_t PORTABLE_FIELD_SEASHROOM_PLANTERN_COMBAT = 106U;
static constexpr const uint32_t PORTABLE_FIELD_CACTUS_BLOVER_COMBAT = 107U;
static constexpr const uint32_t PORTABLE_FIELD_SPLITPEA_STARFRUIT_COMBAT = 108U;
static constexpr const uint32_t PORTABLE_FIELD_MAGNET_SCRAP = 109U;
static constexpr const uint32_t PORTABLE_FIELD_CABBAGE_FLOWERPOT = 110U;
static constexpr const uint32_t PORTABLE_FIELD_CAFFEINE = 111U;
static constexpr const uint32_t PORTABLE_FIELD_GARLIC_COMBAT = 112U;
static constexpr const uint32_t PORTABLE_FIELD_MELON_COMBAT = 113U;
static constexpr const uint32_t PORTABLE_FIELD_IMITATER_COMBAT = 114U;
static constexpr const uint32_t PORTABLE_FIELD_GATLING_TWIN_COMBAT = 115U;
static constexpr const uint32_t PORTABLE_FIELD_GLOOM_CATTAIL_COMBAT = 116U;
static constexpr const uint32_t PORTABLE_FIELD_SPIKEROCK_COB_COMBAT = 117U;
static constexpr const uint32_t PORTABLE_FIELD_LEGACY_BURN = 118U;
static constexpr const uint32_t PORTABLE_FIELD_ELEMENT = 119U;
static constexpr const uint32_t PORTABLE_FIELD_PROJECTILE_SOURCE_SEAT = 120U;
static constexpr const uint32_t PORTABLE_FIELD_PROJECTILE_SOURCE_STATS = 121U;
static constexpr const uint32_t PORTABLE_FIELD_ZOMBIE_ARMOR = 122U;
static constexpr uint32_t PORTABLE_FIELD_ZOMBIE_ARMOR_XP = 123U;
static constexpr uint32_t PORTABLE_FIELD_VASE_ARMOR = 124U;
static constexpr uint32_t PORTABLE_FIELD_FRIENDLY_ICE = 125U;
static constexpr uint32_t PORTABLE_FIELD_ELEMENT_SLOTS = 126U;
static constexpr uint32_t PORTABLE_FIELD_ELEMENT_REACTIONS = 127U;
static constexpr uint32_t PORTABLE_FIELD_HYPNO_SNAPSHOT = 128U;
static constexpr uint32_t PORTABLE_FIELD_SHOCK_COOLDOWN = 129U;
static constexpr uint32_t PORTABLE_FIELD_PROJECTILE_FAMILY = 130U;
static constexpr uint32_t PORTABLE_FIELD_ZOMBIE_THROW = 131U;
static constexpr uint32_t PORTABLE_FIELD_WALLNUT_THORNS = 132U;
static constexpr uint32_t PORTABLE_FIELD_PLANT_CRITICAL_STATE = 133U;
static constexpr uint32_t PORTABLE_FIELD_PLANT_SUN_CRIT_CHARGE = 134U;
static constexpr uint32_t PORTABLE_FIELD_PROJECTILE_PEA_BARRAGE = 135U;
static constexpr uint32_t PORTABLE_FIELD_ELEMENT_RESISTANCE = 136U;
static constexpr uint32_t PORTABLE_FIELD_PLANT_SUN_COST = 137U;
static constexpr uint32_t PORTABLE_FIELD_REFLECTED_PROJECTILE = 138U;
static constexpr uint32_t PORTABLE_FIELD_REFLECTED_STATUS = 139U;
static constexpr uint32_t PORTABLE_FIELD_ZOMBIE_MOVEMENT_MECHANICS = 140U;
static constexpr uint32_t PORTABLE_FIELD_BASKETBALL_TARGET = 143U;
static constexpr uint32_t PORTABLE_FIELD_NEWSPAPER_BITE = 141U;
static constexpr uint32_t PORTABLE_FIELD_BUNGEE_PAYLOAD = 142U;
static constexpr uint32_t PORTABLE_FIELD_BOSS_FIREBALLS = 144U;
static constexpr uint32_t PORTABLE_FIELD_PROJECTILE_WAVE = 145U;
static constexpr uint32_t PORTABLE_FIELD_BONK = 150U;
static constexpr uint32_t PORTABLE_FIELD_REED = 152U;
static constexpr uint32_t PORTABLE_FIELD_EXPLORER_V1 = 153U;
static constexpr uint32_t PORTABLE_FIELD_GROUND_ARMOR = 154U;
static constexpr uint32_t PORTABLE_FIELD_SNAPDRAGON = 155U;
static constexpr uint32_t PORTABLE_FIELD_ELECTRIC_CHAR = 151U;
static constexpr uint32_t PORTABLE_FIELD_PRIMAL_ROCK = 148U;
static constexpr uint32_t PORTABLE_FIELD_PROJECTILE_PORTAL = 149U;
static constexpr uint32_t PORTABLE_FIELD_ICEBERG_MIST = 147U; // 146 was the retired thaw effect.

template <typename TEnum>
static void SyncEnum32(PortableSaveContext& theContext, TEnum& theValue)
{
	int32_t aValue = static_cast<int32_t>(theValue);
	theContext.SyncInt32(aValue);
	if (theContext.mReading)
		theValue = static_cast<TEnum>(aValue);
}

template <typename TEnum>
static void SyncEnumU32(PortableSaveContext& theContext, TEnum& theValue)
{
	uint32_t aValue = static_cast<uint32_t>(theValue);
	theContext.SyncUInt32(aValue);
	if (theContext.mReading)
		theValue = static_cast<TEnum>(aValue);
}

template <typename TEnum>
static void SyncEnum32Array(PortableSaveContext& theContext, TEnum* theData, size_t theCount)
{
	for (size_t i = 0; i < theCount; i++)
		SyncEnum32(theContext, theData[i]);
}

template <typename TEnum>
static void SyncEnumU32Array(PortableSaveContext& theContext, TEnum* theData, size_t theCount)
{
	for (size_t i = 0; i < theCount; i++)
		SyncEnumU32(theContext, theData[i]);
}

static void SyncInt32Array(PortableSaveContext& theContext, int32_t* theData, size_t theCount)
{
	for (size_t i = 0; i < theCount; i++)
		theContext.SyncInt32(theData[i]);
}

static void SyncBoolArray(PortableSaveContext& theContext, bool* theData, size_t theCount)
{
	for (size_t i = 0; i < theCount; i++)
		theContext.SyncBool(theData[i]);
}

static void SyncPvzpSmoothArray(PortableSaveContext& theContext, PvzpSmoothArray& theArray)
{
	theContext.SyncInt32(theArray.mItem);
	theContext.SyncFloat(theArray.mWeight);
	theContext.SyncFloat(theArray.mLastPicked);
	theContext.SyncFloat(theArray.mSecondLastPicked);
}

static void SyncPvzpSmoothArrayList(PortableSaveContext& theContext, PvzpSmoothArray* theData, size_t theCount)
{
	for (size_t i = 0; i < theCount; i++)
		SyncPvzpSmoothArray(theContext, theData[i]);
}

static void SyncPottedPlantPortable(PortableSaveContext& theContext, PottedPlant& thePlant)
{
	SyncEnum32(theContext, thePlant.mSeedType);
	SyncEnum32(theContext, thePlant.mWhichZenGarden);
	theContext.SyncInt32(thePlant.mX);
	theContext.SyncInt32(thePlant.mY);
	SyncEnum32(theContext, thePlant.mFacing);
	theContext.SyncInt64(thePlant.mLastWateredTime);
	SyncEnum32(theContext, thePlant.mDrawVariation);
	SyncEnum32(theContext, thePlant.mPlantAge);
	theContext.SyncInt32(thePlant.mTimesFed);
	theContext.SyncInt32(thePlant.mFeedingsPerGrow);
	SyncEnum32(theContext, thePlant.mPlantNeed);
	theContext.SyncInt64(thePlant.mLastNeedFulfilledTime);
	theContext.SyncInt64(thePlant.mLastFertilizedTime);
	theContext.SyncInt64(thePlant.mLastChocolateTime);
	theContext.SyncInt64(thePlant.mFutureAttribute[0]);
}

static void SyncMotionTrailFramePortable(PortableSaveContext& theContext, MotionTrailFrame& theFrame)
{
	theContext.SyncFloat(theFrame.mPosX);
	theContext.SyncFloat(theFrame.mPosY);
	theContext.SyncFloat(theFrame.mAnimTime);
}

static void SyncMagnetItemPortable(PortableSaveContext& theContext, MagnetItem& theItem)
{
	theContext.SyncFloat(theItem.mPosX);
	theContext.SyncFloat(theItem.mPosY);
	theContext.SyncFloat(theItem.mDestOffsetX);
	theContext.SyncFloat(theItem.mDestOffsetY);
	SyncEnum32(theContext, theItem.mItemType);
}

static void SyncAttachEffectPortable(PortableSaveContext& theContext, AttachEffect& theEffect)
{
	theContext.SyncUInt32(theEffect.mEffectID);
	SyncEnum32(theContext, theEffect.mEffectType);
	SyncMatrixPortable(theContext, theEffect.mOffset);
	theContext.SyncBool(theEffect.mDontDrawIfParentHidden);
	theContext.SyncBool(theEffect.mDontPropogateColor);
}

static void SyncAttachmentTailPortable(PortableSaveContext& theContext, Attachment& theAttachment)
{
	for (int i = 0; i < MAX_EFFECTS_PER_ATTACHMENT; i++)
		SyncAttachEffectPortable(theContext, theAttachment.mEffectArray[i]);
	theContext.SyncInt32(theAttachment.mNumEffects);
	theContext.SyncBool(theAttachment.mDead);
}

static void SyncCursorObjectTailPortable(PortableSaveContext& theContext, CursorObject& theObject)
{
	theContext.SyncInt32(theObject.mSeedBankIndex);
	SyncEnum32(theContext, theObject.mType);
	SyncEnum32(theContext, theObject.mImitaterType);
	SyncEnum32(theContext, theObject.mCursorType);
	SyncEnumU32(theContext, theObject.mCoinID);
	SyncEnumU32(theContext, theObject.mGlovePlantID);
	SyncEnumU32(theContext, theObject.mDuplicatorPlantID);
	SyncEnumU32(theContext, theObject.mCobCannonPlantID);
	theContext.SyncInt32(theObject.mHammerDownCounter);
	SyncEnumU32(theContext, theObject.mReanimCursorID);
}

static void SyncCursorPreviewTailPortable(PortableSaveContext& theContext, CursorPreview& thePreview)
{
	theContext.SyncInt32(thePreview.mGridX);
	theContext.SyncInt32(thePreview.mGridY);
}

static void SyncMessageWidgetTailPortable(PortableSaveContext& theContext, MessageWidget& theWidget)
{
	theContext.SyncBytes(theWidget.mLabel, sizeof(theWidget.mLabel));
	theContext.SyncInt32(theWidget.mDisplayTime);
	theContext.SyncInt32(theWidget.mDuration);
	SyncEnum32(theContext, theWidget.mMessageStyle);
	SyncEnumU32Array(theContext, &theWidget.mTextReanimID[0], MAX_MESSAGE_LENGTH);
	SyncEnum32(theContext, theWidget.mReanimType);
	theContext.SyncInt32(theWidget.mSlideOffTime);
	theContext.SyncBytes(theWidget.mLabelNext, sizeof(theWidget.mLabelNext));
	SyncEnum32(theContext, theWidget.mMessageStyleNext);
}

static void SyncSeedBankTailPortable(PortableSaveContext& theContext, SeedBank& theSeedBank)
{
	theContext.SyncInt32(theSeedBank.mNumPackets);
	if (theContext.mReading)
		theSeedBank.mNumPackets = std::clamp(theSeedBank.mNumPackets, 0, SEEDBANK_MAX);
	theContext.SyncInt32(theSeedBank.mCutSceneDarken);
	theContext.SyncInt32(theSeedBank.mConveyorBeltCounter);
}

static void SyncSeedPacketTailPortable(PortableSaveContext& theContext, SeedPacket& thePacket)
{
	theContext.SyncInt32(thePacket.mRefreshCounter);
	theContext.SyncInt32(thePacket.mRefreshTime);
	theContext.SyncInt32(thePacket.mIndex);
	theContext.SyncInt32(thePacket.mOffsetX);
	SyncEnum32(theContext, thePacket.mPacketType);
	SyncEnum32(theContext, thePacket.mImitaterType);
	theContext.SyncInt32(thePacket.mSlotMachineCountDown);
	SyncEnum32(theContext, thePacket.mSlotMachiningNextSeed);
	theContext.SyncFloat(thePacket.mSlotMachiningPosition);
	theContext.SyncBool(thePacket.mActive);
	theContext.SyncBool(thePacket.mRefreshing);
	theContext.SyncInt32(thePacket.mTimesUsed);
}

static void SyncChallengeTailPortable(PortableSaveContext& theContext, Challenge& theChallenge)
{
	theContext.SyncInt32(theChallenge.mBeghouledMouseCapture);
	theContext.SyncInt32(theChallenge.mBeghouledMouseDownX);
	theContext.SyncInt32(theChallenge.mBeghouledMouseDownY);
	SyncInt32Array(theContext, &theChallenge.mBeghouledEated[0][0], 9 * 6);
	SyncInt32Array(theContext, &theChallenge.mBeghouledPurcasedUpgrade[0], NUM_BEGHOULED_UPGRADES);
	theContext.SyncInt32(theChallenge.mBeghouledMatchesThisMove);
	SyncEnum32(theContext, theChallenge.mChallengeState);
	theContext.SyncInt32(theChallenge.mChallengeStateCounter);
	theContext.SyncInt32(theChallenge.mConveyorBeltCounter);
	theContext.SyncInt32(theChallenge.mChallengeScore);
	theContext.SyncInt32(theChallenge.mShowBowlingLine);
	SyncEnum32(theContext, theChallenge.mLastConveyorSeedType);
	theContext.SyncInt32(theChallenge.mSurvivalStage);
	theContext.SyncInt32(theChallenge.mSlotMachineRollCount);
	SyncEnumU32(theContext, theChallenge.mReanimChallenge);
	SyncEnumU32Array(theContext, &theChallenge.mReanimClouds[0], 6);
	SyncInt32Array(theContext, &theChallenge.mCloudsCounter[0], 6);
	theContext.SyncInt32(theChallenge.mChallengeGridX);
	theContext.SyncInt32(theChallenge.mChallengeGridY);
	theContext.SyncInt32(theChallenge.mScaryPotterPots);
	theContext.SyncInt32(theChallenge.mRainCounter);
	theContext.SyncInt32(theChallenge.mTreeOfWisdomTalkIndex);
}

static void SyncMusicTailPortable(PortableSaveContext& theContext, Music& theMusic)
{
	SyncEnum32(theContext, theMusic.mCurMusicTune);
	SyncEnum32(theContext, theMusic.mCurMusicFileMain);
	SyncEnum32(theContext, theMusic.mCurMusicFileDrums);
	SyncEnum32(theContext, theMusic.mCurMusicFileHihats);
	theContext.SyncInt32(theMusic.mBurstOverride);
	theContext.SyncFloat(theMusic.mBaseBPM);
	theContext.SyncFloat(theMusic.mBaseModSpeed);
	SyncEnum32(theContext, theMusic.mMusicBurstState);
	theContext.SyncInt32(theMusic.mBurstStateCounter);
	SyncEnum32(theContext, theMusic.mMusicDrumsState);
	theContext.SyncInt32(theMusic.mQueuedDrumTrackPackedOrder);
	theContext.SyncInt32(theMusic.mDrumsStateCounter);
	theContext.SyncInt32(theMusic.mPauseOffset);
	theContext.SyncInt32(theMusic.mPauseOffsetDrums);
	theContext.SyncBool(theMusic.mPaused);
	// When loading, do not override a runtime music-disable flag that may have been set
	// because this platform don't have audio support; keep it if already true.
	if (theContext.mReading)
	{
		bool aSavedMusicDisabled = false;
		theContext.SyncBool(aSavedMusicDisabled); // Just read and discard
		// Completely ignore the saved value. mMusicDisabled is a runtime capability flag
		// (set when audio assets fail to load). It should never be transferred from a save.
	}
	else
	{
		theContext.SyncBool(theMusic.mMusicDisabled);
	}
	theContext.SyncInt32(theMusic.mFadeOutCounter);
	theContext.SyncInt32(theMusic.mFadeOutDuration);
}

static void SyncZombieTailPortable(PortableSaveContext& theContext, Zombie& theZombie)
{
	SyncEnum32(theContext, theZombie.mZombieType);
	SyncEnum32(theContext, theZombie.mZombiePhase);
	theContext.SyncFloat(theZombie.mPosX);
	theContext.SyncFloat(theZombie.mPosY);
	theContext.SyncFloat(theZombie.mVelX);
	theContext.SyncInt32(theZombie.mAnimCounter);
	theContext.SyncInt32(theZombie.mGroanCounter);
	theContext.SyncInt32(theZombie.mAnimTicksPerFrame);
	theContext.SyncInt32(theZombie.mAnimFrames);
	theContext.SyncInt32(theZombie.mFrame);
	theContext.SyncInt32(theZombie.mPrevFrame);
	theContext.SyncBool(theZombie.mVariant);
	theContext.SyncBool(theZombie.mIsEating);
	theContext.SyncInt32(theZombie.mJustGotShotCounter);
	theContext.SyncInt32(theZombie.mShieldJustGotShotCounter);
	theContext.SyncInt32(theZombie.mShieldRecoilCounter);
	theContext.SyncInt32(theZombie.mZombieAge);
	SyncEnum32(theContext, theZombie.mZombieHeight);
	theContext.SyncInt32(theZombie.mPhaseCounter);
	theContext.SyncInt32(theZombie.mFromWave);
	theContext.SyncBool(theZombie.mDroppedLoot);
	theContext.SyncInt32(theZombie.mZombieFade);
	theContext.SyncBool(theZombie.mFlatTires);
	theContext.SyncInt32(theZombie.mUseLadderCol);
	theContext.SyncInt32(theZombie.mTargetCol);
	theContext.SyncFloat(theZombie.mAltitude);
	theContext.SyncBool(theZombie.mHitUmbrella);
	SyncRectPortable(theContext, theZombie.mZombieRect);
	SyncRectPortable(theContext, theZombie.mZombieAttackRect);
	theContext.SyncInt32(theZombie.mChilledCounter);
	theContext.SyncInt32(theZombie.mButteredCounter);
	theContext.SyncInt32(theZombie.mIceTrapCounter);
	theContext.SyncBool(theZombie.mMindControlled);
	theContext.SyncBool(theZombie.mBlowingAway);
	theContext.SyncBool(theZombie.mHasHead);
	theContext.SyncBool(theZombie.mHasArm);
	theContext.SyncBool(theZombie.mHasObject);
	theContext.SyncBool(theZombie.mInPool);
	theContext.SyncBool(theZombie.mOnHighGround);
	theContext.SyncBool(theZombie.mYuckyFace);
	theContext.SyncInt32(theZombie.mYuckyFaceCounter);
	SyncEnum32(theContext, theZombie.mHelmType);
	theContext.SyncInt32(theZombie.mBodyHealth);
	theContext.SyncInt32(theZombie.mBodyMaxHealth);
	theContext.SyncInt32(theZombie.mHelmHealth);
	theContext.SyncInt32(theZombie.mHelmMaxHealth);
	SyncEnum32(theContext, theZombie.mShieldType);
	theContext.SyncInt32(theZombie.mShieldHealth);
	theContext.SyncInt32(theZombie.mShieldMaxHealth);
	theContext.SyncInt32(theZombie.mFlyingHealth);
	theContext.SyncInt32(theZombie.mFlyingMaxHealth);
	theContext.SyncBool(theZombie.mDead);
	SyncEnumU32(theContext, theZombie.mRelatedZombieID);
	SyncEnumU32Array(theContext, &theZombie.mFollowerZombieID[0], MAX_ZOMBIE_FOLLOWERS);
	theContext.SyncBool(theZombie.mPlayingSong);
	theContext.SyncInt32(theZombie.mParticleOffsetX);
	theContext.SyncInt32(theZombie.mParticleOffsetY);
	SyncEnum32(theContext, theZombie.mAttachmentID);
	theContext.SyncInt32(theZombie.mSummonCounter);
	SyncEnumU32(theContext, theZombie.mBodyReanimID);
	theContext.SyncFloat(theZombie.mScaleZombie);
	theContext.SyncFloat(theZombie.mVelZ);
	theContext.SyncFloat(theZombie.mOriginalAnimRate);
	SyncEnumU32(theContext, theZombie.mTargetPlantID);
	theContext.SyncInt32(theZombie.mBossMode);
	theContext.SyncInt32(theZombie.mTargetRow);
	theContext.SyncInt32(theZombie.mBossBungeeCounter);
	theContext.SyncInt32(theZombie.mBossStompCounter);
	theContext.SyncInt32(theZombie.mBossHeadCounter);
	SyncEnumU32(theContext, theZombie.mBossFireBallReanimID);
	SyncEnumU32(theContext, theZombie.mSpecialHeadReanimID);
	theContext.SyncInt32(theZombie.mFireballRow);
	theContext.SyncBool(theZombie.mIsFireBall);
	SyncEnumU32(theContext, theZombie.mMoweredReanimID);
	theContext.SyncInt32(theZombie.mLastPortalX);
	SyncEnumU32(theContext, theZombie.mZombatarHeadReanimID);
}

static void SyncPlantTailPortable(PortableSaveContext& theContext, Plant& thePlant)
{
	SyncEnum32(theContext, thePlant.mSeedType);
	theContext.SyncInt32(thePlant.mPlantCol);
	theContext.SyncInt32(thePlant.mAnimCounter);
	theContext.SyncInt32(thePlant.mFrame);
	theContext.SyncInt32(thePlant.mFrameLength);
	theContext.SyncInt32(thePlant.mNumFrames);
	SyncEnum32(theContext, thePlant.mState);
	theContext.SyncInt32(thePlant.mPlantHealth);
	theContext.SyncInt32(thePlant.mPlantMaxHealth);
	theContext.SyncInt32(thePlant.mSubclass);
	theContext.SyncInt32(thePlant.mDisappearCountdown);
	theContext.SyncInt32(thePlant.mDoSpecialCountdown);
	theContext.SyncInt32(thePlant.mStateCountdown);
	theContext.SyncInt32(thePlant.mLaunchCounter);
	theContext.SyncInt32(thePlant.mLaunchRate);
	SyncRectPortable(theContext, thePlant.mPlantRect);
	SyncRectPortable(theContext, thePlant.mPlantAttackRect);
	theContext.SyncInt32(thePlant.mTargetX);
	theContext.SyncInt32(thePlant.mTargetY);
	theContext.SyncInt32(thePlant.mStartRow);
	SyncEnumU32(theContext, thePlant.mParticleID);
	theContext.SyncInt32(thePlant.mShootingCounter);
	SyncEnumU32(theContext, thePlant.mBodyReanimID);
	SyncEnumU32(theContext, thePlant.mHeadReanimID);
	SyncEnumU32(theContext, thePlant.mHeadReanimID2);
	SyncEnumU32(theContext, thePlant.mHeadReanimID3);
	SyncEnumU32(theContext, thePlant.mBlinkReanimID);
	SyncEnumU32(theContext, thePlant.mLightReanimID);
	SyncEnumU32(theContext, thePlant.mSleepingReanimID);
	theContext.SyncInt32(thePlant.mBlinkCountdown);
	theContext.SyncInt32(thePlant.mRecentlyEatenCountdown);
	theContext.SyncInt32(thePlant.mEatenFlashCountdown);
	theContext.SyncInt32(thePlant.mBeghouledFlashCountdown);
	theContext.SyncFloat(thePlant.mShakeOffsetX);
	theContext.SyncFloat(thePlant.mShakeOffsetY);
	for (int i = 0; i < MAX_MAGNET_ITEMS; i++)
		SyncMagnetItemPortable(theContext, thePlant.mMagnetItems[i]);
	SyncEnumU32(theContext, thePlant.mTargetZombieID);
	theContext.SyncInt32(thePlant.mWakeUpCounter);
	SyncEnum32(theContext, thePlant.mOnBungeeState);
	SyncEnum32(theContext, thePlant.mImitaterType);
	theContext.SyncInt32(thePlant.mPottedPlantIndex);
	theContext.SyncBool(thePlant.mAnimPing);
	theContext.SyncBool(thePlant.mDead);
	theContext.SyncBool(thePlant.mSquished);
	theContext.SyncBool(thePlant.mIsAsleep);
	theContext.SyncBool(thePlant.mIsOnBoard);
	theContext.SyncBool(thePlant.mHighlighted);
}

static void SyncProjectileTailPortable(PortableSaveContext& theContext, Projectile& theProjectile)
{
	theContext.SyncInt32(theProjectile.mFrame);
	theContext.SyncInt32(theProjectile.mNumFrames);
	theContext.SyncInt32(theProjectile.mAnimCounter);
	theContext.SyncFloat(theProjectile.mPosX);
	theContext.SyncFloat(theProjectile.mPosY);
	theContext.SyncFloat(theProjectile.mPosZ);
	theContext.SyncFloat(theProjectile.mVelX);
	theContext.SyncFloat(theProjectile.mVelY);
	theContext.SyncFloat(theProjectile.mVelZ);
	theContext.SyncFloat(theProjectile.mAccZ);
	theContext.SyncFloat(theProjectile.mShadowY);
	theContext.SyncBool(theProjectile.mDead);
	theContext.SyncInt32(theProjectile.mAnimTicksPerFrame);
	SyncEnum32(theContext, theProjectile.mMotionType);
	SyncEnum32(theContext, theProjectile.mProjectileType);
	theContext.SyncInt32(theProjectile.mProjectileAge);
	theContext.SyncInt32(theProjectile.mClickBackoffCounter);
	theContext.SyncFloat(theProjectile.mRotation);
	theContext.SyncFloat(theProjectile.mRotationSpeed);
	theContext.SyncBool(theProjectile.mOnHighGround);
	theContext.SyncInt32(theProjectile.mDamageRangeFlags);
	theContext.SyncInt32(theProjectile.mHitTorchwoodGridX);
	SyncEnum32(theContext, theProjectile.mAttachmentID);
	theContext.SyncFloat(theProjectile.mCobTargetX);
	theContext.SyncInt32(theProjectile.mCobTargetRow);
	SyncEnumU32(theContext, theProjectile.mTargetZombieID);
	theContext.SyncInt32(theProjectile.mLastPortalX);
}

static void SyncProjectilePortal(PortableSaveContext& theContext, Projectile& theProjectile)
{
	int32_t aTeleports = theProjectile.mPortalTeleports;
	theContext.SyncInt32(aTeleports);
	theContext.SyncInt32(theProjectile.mPortalCooldown);
	theContext.SyncInt32(theProjectile.mPortalExitX);
	theContext.SyncInt32(theProjectile.mOriginRow);
	if (theContext.mReading)
	{
		theProjectile.mPortalTeleports = static_cast<uint8_t>(std::clamp(aTeleports, 0, Projectile::MaxPortalTeleports));
		theProjectile.mPortalCooldown = std::clamp(theProjectile.mPortalCooldown, 0, 600);
		theProjectile.mPortalExitX = std::clamp(theProjectile.mPortalExitX, -1, MAX_GRID_SIZE_X * 80);
		theProjectile.mOriginRow = std::clamp(theProjectile.mOriginRow, -1, MAX_GRID_SIZE_Y - 1);
	}
}

static void SyncCoinTailPortable(PortableSaveContext& theContext, Coin& theCoin)
{
	theContext.SyncFloat(theCoin.mPosX);
	theContext.SyncFloat(theCoin.mPosY);
	theContext.SyncFloat(theCoin.mVelX);
	theContext.SyncFloat(theCoin.mVelY);
	theContext.SyncFloat(theCoin.mScale);
	theContext.SyncBool(theCoin.mDead);
	theContext.SyncInt32(theCoin.mFadeCount);
	theContext.SyncFloat(theCoin.mCollectX);
	theContext.SyncFloat(theCoin.mCollectY);
	theContext.SyncInt32(theCoin.mGroundY);
	theContext.SyncInt32(theCoin.mCoinAge);
	theContext.SyncBool(theCoin.mIsBeingCollected);
	theContext.SyncInt32(theCoin.mDisappearCounter);
	SyncEnum32(theContext, theCoin.mType);
	SyncEnum32(theContext, theCoin.mCoinMotion);
	SyncEnum32(theContext, theCoin.mAttachmentID);
	theContext.SyncFloat(theCoin.mCollectionDistance);
	SyncEnum32(theContext, theCoin.mUsableSeedType);
	SyncPottedPlantPortable(theContext, theCoin.mPottedPlantSpec);
	theContext.SyncBool(theCoin.mNeedsBouncyArrow);
	theContext.SyncBool(theCoin.mHasBouncyArrow);
	theContext.SyncBool(theCoin.mHitGround);
	theContext.SyncInt32(theCoin.mSunValueOrSeedDropCount);
}

static void SyncLawnMowerTailPortable(PortableSaveContext& theContext, LawnMower& theMower)
{
	theContext.SyncFloat(theMower.mPosX);
	theContext.SyncFloat(theMower.mPosY);
	theContext.SyncInt32(theMower.mRenderOrder);
	theContext.SyncInt32(theMower.mRow);
	theContext.SyncInt32(theMower.mAnimTicksPerFrame);
	SyncEnumU32(theContext, theMower.mReanimID);
	theContext.SyncInt32(theMower.mChompCounter);
	theContext.SyncInt32(theMower.mRollingInCounter);
	theContext.SyncInt32(theMower.mSquishedCounter);
	SyncEnum32(theContext, theMower.mMowerState);
	theContext.SyncBool(theMower.mDead);
	theContext.SyncBool(theMower.mVisible);
	SyncEnum32(theContext, theMower.mMowerType);
	theContext.SyncFloat(theMower.mAltitude);
	SyncEnum32(theContext, theMower.mMowerHeight);
	theContext.SyncInt32(theMower.mLastPortalX);
}

static void SyncGridItemTailPortable(PortableSaveContext& theContext, GridItem& theItem)
{
	SyncEnum32(theContext, theItem.mGridItemType);
	SyncEnum32(theContext, theItem.mGridItemState);
	theContext.SyncInt32(theItem.mGridX);
	theContext.SyncInt32(theItem.mGridY);
	theContext.SyncInt32(theItem.mGridItemCounter);
	theContext.SyncInt32(theItem.mRenderOrder);
	theContext.SyncBool(theItem.mDead);
	theContext.SyncFloat(theItem.mPosX);
	theContext.SyncFloat(theItem.mPosY);
	theContext.SyncFloat(theItem.mGoalX);
	theContext.SyncFloat(theItem.mGoalY);
	SyncEnumU32(theContext, theItem.mGridItemReanimID);
	SyncEnumU32(theContext, theItem.mGridItemParticleID);
	SyncEnum32(theContext, theItem.mZombieType);
	SyncEnum32(theContext, theItem.mSeedType);
	SyncEnum32(theContext, theItem.mScaryPotType);
	theContext.SyncBool(theItem.mHighlighted);
	theContext.SyncInt32(theItem.mTransparentCounter);
	theContext.SyncInt32(theItem.mSunCount);
	if (theItem.mGridItemType == GridItemType::GRIDITEM_STINKY)
	{
		for (int i = 0; i < NUM_MOTION_TRAIL_FRAMES; i++)
			SyncMotionTrailFramePortable(theContext, theItem.mMotionTrailFrames[i]);
		theContext.SyncInt32(theItem.mMotionTrailCount);
	}
	else
	{
		for (int i = 0; i < NUM_MOTION_TRAIL_FRAMES; i++)
		{
			MotionTrailFrame aZero{};
			SyncMotionTrailFramePortable(theContext, aZero);
		}
		int32_t aZeroCount = 0;
		theContext.SyncInt32(aZeroCount);
	}
}

static void SyncGroundArmorPortable(PortableSaveContext& theContext, GridItem& theItem)
{
	if (theItem.mGridItemType != GridItemType::GRIDITEM_GROUND_ARMOR)
		return;
	if (theContext.mReading)
		theItem.mGroundArmor = {};
	auto& a = theItem.mGroundArmor;
	for (int i = 0; i < 2; ++i)
	{
		SyncEnum32(theContext, a.mHelmType[i]);
		theContext.SyncInt32(a.mHelmHp[i]);
		theContext.SyncInt32(a.mHelmMaxHp[i]);
	}
	SyncEnum32(theContext, a.mShieldType);
	theContext.SyncInt32(a.mShieldHp);
	theContext.SyncInt32(a.mShieldMaxHp);
	uint32_t aSinking = a.mIsSinking;
	uint32_t aFlash = a.mHitFlashTicks;
	uint32_t aSinkTicks = a.mSinkTicks;
	theContext.SyncUInt32(aSinking);
	theContext.SyncUInt32(aFlash);
	theContext.SyncUInt32(aSinkTicks);
	if (theContext.mReading)
	{
		a.mIsSinking = aSinking ? 1 : 0;
		a.mHitFlashTicks = static_cast<uint8_t>(std::min<uint32_t>(aFlash, 60u));
		a.mSinkTicks = static_cast<uint16_t>(std::min<uint32_t>(aSinkTicks, static_cast<uint32_t>(GridItem::GroundArmorSinkDurationTicks)));
		theItem.NormalizeGroundArmorHelms();
	}
}

template <typename TWriterFn>
static void AppendFieldWithSync(std::vector<uint8_t>& theOut, uint32_t theFieldId, TWriterFn theWriterFn)
{
	DataWriter aWriter;
	aWriter.OpenMemory(0x100);
	PortableSaveContext aContext(aWriter);
	theWriterFn(aContext);
	if (aContext.mFailed)
		return;

	std::vector<uint8_t> aFieldData;
	aFieldData.resize(aWriter.GetDataLen());
	memcpy(aFieldData.data(), aWriter.GetDataPtr(), aWriter.GetDataLen());
	AppendU32LE(theOut, theFieldId);
	AppendU32LE(theOut, static_cast<uint32_t>(aFieldData.size()));
	AppendBytes(theOut, aFieldData.data(), aFieldData.size());
}

template <typename TReaderFn>
static bool ApplyFieldWithSync(const uint8_t* theData, size_t theSize, TReaderFn theReaderFn)
{
	DataReader aReader;
	aReader.OpenMemory(theData, static_cast<uint32_t>(theSize), false);
	PortableSaveContext aContext(aReader);
	theReaderFn(aContext);
	return !aContext.mFailed;
}

static void WriteGameObjectField(std::vector<uint8_t>& theOut, uint32_t theFieldId, GameObject& theObject)
{
	AppendFieldWithSync(theOut, theFieldId, [&](PortableSaveContext& aContext)
	{
		SyncGameObjectPortable(aContext, theObject);
	});
}

static bool ReadGameObjectField(const uint8_t* theData, size_t theSize, GameObject& theObject)
{
	return ApplyFieldWithSync(theData, theSize, [&](PortableSaveContext& aContext)
	{
		SyncGameObjectPortable(aContext, theObject);
	});
}

static void WriteTLVBlob(PortableSaveContext& theContext, const std::vector<uint8_t>& theBlob)
{
	uint32_t aSize = static_cast<uint32_t>(theBlob.size());
	theContext.SyncUInt32(aSize);
	if (aSize > 0)
		theContext.SyncBytes(theBlob.data(), aSize);
}

static bool ReadTLVBlob(PortableSaveContext& theContext, std::vector<uint8_t>& theBlob)
{
	uint32_t aSize = 0;
	theContext.SyncUInt32(aSize);
	if (theContext.mFailed)
		return false;
	theBlob.resize(aSize);
	if (aSize > 0)
		theContext.SyncBytes(theBlob.data(), aSize);
	return !theContext.mFailed;
}

// Syncs a single object as a TLV blob: GameObject field (1U) only when TObject derives from GameObject, plus the tail field.
template <typename TObject, typename TTailSync>
static void SyncSingleObjectTLV(PortableSaveContext& theContext, TObject& theObject, TTailSync theTailSync)
{
	static constexpr bool HAS_GAME_OBJECT_FIELD = std::is_base_of_v<GameObject, TObject>;
	if (theContext.mReading)
	{
		std::vector<uint8_t> aBlob;
		if (!ReadTLVBlob(theContext, aBlob))
			return;
		TLVReader aReader(aBlob.data(), aBlob.size());
		while (aReader.mOk && aReader.mPos < aReader.mSize)
		{
			uint32_t aFieldId = 0;
			uint32_t aFieldSize = 0;
			if (!aReader.ReadU32(aFieldId) || !aReader.ReadU32(aFieldSize))
				break;
			const uint8_t* aFieldData = nullptr;
			if (!aReader.ReadBytes(aFieldData, aFieldSize))
				break;
			switch (aFieldId)
			{
			case 1U:
				if constexpr (HAS_GAME_OBJECT_FIELD)
					ReadGameObjectField(aFieldData, aFieldSize, theObject);
				break;
			case PORTABLE_FIELD_TAIL:
				ApplyFieldWithSync(aFieldData, aFieldSize, [&](PortableSaveContext& c){ theTailSync(c, theObject); });
				break;
			default: break;
			}
		}
	}
	else
	{
		std::vector<uint8_t> aBlob;
		if constexpr (HAS_GAME_OBJECT_FIELD)
			WriteGameObjectField(aBlob, 1U, theObject);
		AppendFieldWithSync(aBlob, PORTABLE_FIELD_TAIL, [&](PortableSaveContext& c){ theTailSync(c, theObject); });
		WriteTLVBlob(theContext, aBlob);
	}
}

static void SyncReanimTransformPortable(PortableSaveContext& theContext, ReanimatorTransform& theTransform)
{
	theContext.SyncFloat(theTransform.mTransX);
	theContext.SyncFloat(theTransform.mTransY);
	theContext.SyncFloat(theTransform.mSkewX);
	theContext.SyncFloat(theTransform.mSkewY);
	theContext.SyncFloat(theTransform.mScaleX);
	theContext.SyncFloat(theTransform.mScaleY);
	theContext.SyncFloat(theTransform.mFrame);
	theContext.SyncFloat(theTransform.mAlpha);
	if (theContext.mReading)
	{
		theTransform.mImage = nullptr;
		theTransform.mFont = nullptr;
		theTransform.mText = "";
	}
}

static void SyncReanimTrackInstancePortable(PortableSaveContext& theContext, ReanimatorTrackInstance& theTrackInstance)
{
	theContext.SyncInt32(theTrackInstance.mBlendCounter);
	theContext.SyncInt32(theTrackInstance.mBlendTime);
	SyncReanimTransformPortable(theContext, theTrackInstance.mBlendTransform);
	theContext.SyncFloat(theTrackInstance.mShakeOverride);
	theContext.SyncFloat(theTrackInstance.mShakeX);
	theContext.SyncFloat(theTrackInstance.mShakeY);
	theContext.SyncEnum(theTrackInstance.mAttachmentID);
	SyncImagePortable(theContext, theTrackInstance.mImageOverride);
	theContext.SyncInt32(theTrackInstance.mRenderGroup);
	SyncColorPortable(theContext, theTrackInstance.mTrackColor);
	theContext.SyncBool(theTrackInstance.mIgnoreClipRect);
	theContext.SyncBool(theTrackInstance.mTruncateDisappearingFrames);
	theContext.SyncBool(theTrackInstance.mIgnoreColorOverride);
	theContext.SyncBool(theTrackInstance.mIgnoreExtraAdditiveColor);
}

static void SyncReanimationPortable(Board* theBoard, Reanimation* theReanimation, PortableSaveContext& theContext)
{
	SyncReanimationDefPortable(theContext, theReanimation->mDefinition);
	if (theContext.mReading)
	{
		theReanimation->mReanimationHolder = theBoard->mApp->mEffectSystem->mReanimationHolder.get();
	}

	ReanimatorDefinition* aDef = theReanimation->mDefinition;
	ReanimatorDefinition* aDefStart = gReanimatorDefArray.get();
	ReanimatorDefinition* aDefEnd = gReanimatorDefArray.get() + static_cast<int>(ReanimationType::NUM_REANIMS);
	if (aDef == nullptr || aDef < aDefStart || aDef >= aDefEnd)
	{
		int aType = static_cast<int>(theReanimation->mReanimationType);
		if (aType >= 0 && aType < static_cast<int>(ReanimationType::NUM_REANIMS))
		{
			ReanimatorEnsureDefinitionLoaded(static_cast<ReanimationType>(aType), true);
			aDef = &gReanimatorDefArray[aType];
			if (theContext.mReading)
				theReanimation->mDefinition = aDef;
		}
		else
		{
			aDef = nullptr;
		}
	}

	theContext.SyncEnum(theReanimation->mReanimationType);
	theContext.SyncFloat(theReanimation->mAnimTime);
	theContext.SyncFloat(theReanimation->mAnimRate);
	theContext.SyncEnum(theReanimation->mLoopType);
	theContext.SyncBool(theReanimation->mDead);
	theContext.SyncInt32(theReanimation->mFrameStart);
	theContext.SyncInt32(theReanimation->mFrameCount);
	theContext.SyncInt32(theReanimation->mFrameBasePose);
	SyncMatrixPortable(theContext, theReanimation->mOverlayMatrix);
	SyncColorPortable(theContext, theReanimation->mColorOverride);
	theContext.SyncInt32(theReanimation->mLoopCount);
	theContext.SyncBool(theReanimation->mIsAttachment);
	theContext.SyncInt32(theReanimation->mRenderOrder);
	SyncColorPortable(theContext, theReanimation->mExtraAdditiveColor);
	theContext.SyncBool(theReanimation->mEnableExtraAdditiveDraw);
	SyncColorPortable(theContext, theReanimation->mExtraOverlayColor);
	theContext.SyncBool(theReanimation->mEnableExtraOverlayDraw);
	theContext.SyncFloat(theReanimation->mLastFrameTime);
	theContext.SyncEnum(theReanimation->mFilterEffect);

	if (aDef && aDef->mTracks.count != 0)
	{
		int aCount = aDef->mTracks.count;
		bool aUseTemp = (theReanimation->mTrackInstances == nullptr);
		if (theContext.mReading)
		{
			theReanimation->mTrackInstances = reinterpret_cast<ReanimatorTrackInstance*>(
				FindGlobalAllocator(aCount * sizeof(ReanimatorTrackInstance))->Calloc(aCount * sizeof(ReanimatorTrackInstance)));
			if (theReanimation->mTrackInstances == nullptr)
			{
				aUseTemp = true;
			}
			else
			{
				aUseTemp = false;
			}
		}
		else
		{
			PvzpAllocator* aAllocator = FindGlobalAllocator(aCount * sizeof(ReanimatorTrackInstance));
			if (aAllocator == nullptr || !aAllocator->IsPointerFromAllocator(theReanimation->mTrackInstances) || aAllocator->IsPointerOnFreeList(theReanimation->mTrackInstances))
			{
				aUseTemp = true;
			}
		}
		if (aUseTemp)
		{
			std::vector<ReanimatorTrackInstance> aTemp(aCount);
			for (int aTrackIndex = 0; aTrackIndex < aCount; aTrackIndex++)
			{
				SyncReanimTrackInstancePortable(theContext, aTemp[aTrackIndex]);
			}
		}
		else
		{
			for (int aTrackIndex = 0; aTrackIndex < aCount; aTrackIndex++)
			{
				SyncReanimTrackInstancePortable(theContext, theReanimation->mTrackInstances[aTrackIndex]);
			}
		}
	}
}

static void SyncParticlePortable(PvzpParticle* theParticle, PortableSaveContext& theContext)
{
	theContext.SyncInt32(theParticle->mParticleDuration);
	theContext.SyncInt32(theParticle->mParticleAge);
	theContext.SyncFloat(theParticle->mParticleTimeValue);
	theContext.SyncFloat(theParticle->mParticleLastTimeValue);
	theContext.SyncFloat(theParticle->mAnimationTimeValue);
	SyncVector2Portable(theContext, theParticle->mVelocity);
	SyncVector2Portable(theContext, theParticle->mPosition);
	theContext.SyncInt32(theParticle->mImageFrame);
	theContext.SyncFloat(theParticle->mSpinPosition);
	theContext.SyncFloat(theParticle->mSpinVelocity);
	theContext.SyncEnum(theParticle->mCrossFadeParticleID);
	theContext.SyncInt32(theParticle->mCrossFadeDuration);
	for (int i = 0; i < ParticleTracks::NUM_PARTICLE_TRACKS; i++)
		theContext.SyncFloat(theParticle->mParticleInterp[i]);
	for (int i = 0; i < MAX_PARTICLE_FIELDS; i++)
	{
		for (int j = 0; j < 2; j++)
			theContext.SyncFloat(theParticle->mParticleFieldInterp[i][j]);
	}
}

static void SyncParticleEmitterPortable(PvzpParticleSystem* theParticleSystem, PvzpParticleEmitter* theParticleEmitter, PortableSaveContext& theContext)
{
	int aEmitterDefIndex = 0;
	if (theContext.mReading)
	{
		theContext.SyncInt32(aEmitterDefIndex);
		theParticleEmitter->mParticleSystem = theParticleSystem;
		theParticleEmitter->mEmitterDef = &theParticleSystem->mParticleDef->mEmitterDefs[aEmitterDefIndex];
	}
	else
	{
		aEmitterDefIndex = (reinterpret_cast<intptr_t>(theParticleEmitter->mEmitterDef) -
			reinterpret_cast<intptr_t>(theParticleSystem->mParticleDef->mEmitterDefs)) / sizeof(PvzpEmitterDefinition);
		theContext.SyncInt32(aEmitterDefIndex);
	}

	SyncDataIDListPortable((PvzpList<uint32_t>*)&theParticleEmitter->mParticleList, theContext, &theParticleSystem->mParticleHolder->mParticleListNodeAllocator);
	SyncVector2Portable(theContext, theParticleEmitter->mSystemCenter);
	SyncColorPortable(theContext, theParticleEmitter->mColorOverride);
	SyncImagePortable(theContext, theParticleEmitter->mImageOverride);
	theContext.SyncFloat(theParticleEmitter->mSpawnAccum);
	theContext.SyncInt32(theParticleEmitter->mParticlesSpawned);
	theContext.SyncInt32(theParticleEmitter->mSystemAge);
	theContext.SyncInt32(theParticleEmitter->mSystemDuration);
	theContext.SyncFloat(theParticleEmitter->mSystemTimeValue);
	theContext.SyncFloat(theParticleEmitter->mSystemLastTimeValue);
	theContext.SyncBool(theParticleEmitter->mDead);
	theContext.SyncBool(theParticleEmitter->mExtraAdditiveDrawOverride);
	theContext.SyncFloat(theParticleEmitter->mScaleOverride);
	theContext.SyncEnum(theParticleEmitter->mCrossFadeEmitterID);
	theContext.SyncInt32(theParticleEmitter->mEmitterCrossFadeCountDown);
	theContext.SyncInt32(theParticleEmitter->mFrameOverride);
	for (int i = 0; i < ParticleSystemTracks::NUM_SYSTEM_TRACKS; i++)
		theContext.SyncFloat(theParticleEmitter->mTrackInterp[i]);
	for (int i = 0; i < MAX_PARTICLE_FIELDS; i++)
	{
		for (int j = 0; j < 2; j++)
			theContext.SyncFloat(theParticleEmitter->mSystemFieldInterp[i][j]);
	}

	for (PvzpListNode<ParticleID>* aNode = theParticleEmitter->mParticleList.mHead; aNode != nullptr; aNode = aNode->mNext)
	{
		PvzpParticle* aParticle = theParticleSystem->mParticleHolder->mParticles.DataArrayGet(static_cast<uint32_t>(aNode->mValue));
		if (theContext.mReading)
		{
			aParticle->mParticleEmitter = theParticleEmitter;
		}
		SyncParticlePortable(aParticle, theContext);
	}
}

static void SyncParticleSystemPortable(Board* theBoard, PvzpParticleSystem* theParticleSystem, PortableSaveContext& theContext)
{
	SyncParticleDefPortable(theContext, theParticleSystem->mParticleDef);
	if (theContext.mReading)
	{
		theParticleSystem->mParticleHolder = theBoard->mApp->mEffectSystem->mParticleHolder.get();
	}

	SyncDataIDListPortable((PvzpList<uint32_t>*)&theParticleSystem->mEmitterList, theContext, &theParticleSystem->mParticleHolder->mEmitterListNodeAllocator);
	for (PvzpListNode<ParticleEmitterID>* aNode = theParticleSystem->mEmitterList.mHead; aNode != nullptr; aNode = aNode->mNext)
	{
		PvzpParticleEmitter* aEmitter = theParticleSystem->mParticleHolder->mEmitters.DataArrayGet(static_cast<uint32_t>(aNode->mValue));
		SyncParticleEmitterPortable(theParticleSystem, aEmitter, theContext);
	}

	theContext.SyncEnum(theParticleSystem->mEffectType);
	theContext.SyncBool(theParticleSystem->mDead);
	theContext.SyncBool(theParticleSystem->mIsAttachment);
	theContext.SyncInt32(theParticleSystem->mRenderOrder);
	theContext.SyncBool(theParticleSystem->mDontUpdate);
}

static void SyncTrailPortable(Board* theBoard, Trail* theTrail, PortableSaveContext& theContext)
{
	SyncTrailDefPortable(theContext, theTrail->mDefinition);
	if (theContext.mReading)
	{
		theTrail->mTrailHolder = theBoard->mApp->mEffectSystem->mTrailHolder.get();
	}

	for (int i = 0; i < 20; i++)
		SyncVector2Portable(theContext, theTrail->mTrailPoints[i].aPos);
	theContext.SyncInt32(theTrail->mNumTrailPoints);
	theContext.SyncBool(theTrail->mDead);
	theContext.SyncInt32(theTrail->mRenderOrder);
	theContext.SyncInt32(theTrail->mTrailAge);
	theContext.SyncInt32(theTrail->mTrailDuration);
	for (int i = 0; i < 4; i++)
		theContext.SyncFloat(theTrail->mTrailInterp[i]);
	SyncVector2Portable(theContext, theTrail->mTrailCenter);
	theContext.SyncBool(theTrail->mIsAttachment);
	SyncColorPortable(theContext, theTrail->mColorOverride);
}

template <typename T, typename TSyncFn>
static void SyncDataArrayPortable(PortableSaveContext& theContext, DataArray<T>& theDataArray, TSyncFn theSyncFn)
{
	theContext.SyncUInt32(theDataArray.mFreeListHead);
	theContext.SyncUInt32(theDataArray.mMaxUsedCount);
	theContext.SyncUInt32(theDataArray.mSize);
	theContext.SyncUInt32(theDataArray.mNextKey);
	uint32_t aMaxSize = theDataArray.mMaxSize;
	theContext.SyncUInt32(aMaxSize);
	if (theContext.mReading && aMaxSize != theDataArray.mMaxSize)
	{
		theContext.mFailed = true;
	}

	for (uint32_t i = 0; i < theDataArray.mMaxUsedCount; i++)
	{
		theContext.SyncUInt32(theDataArray.DataArrayGetIDAt(i));
		theSyncFn(theDataArray.DataArrayGetItemAt(i));
	}
}

template <typename T>
static void SyncDataArrayIdsOnlyPortable(PortableSaveContext& theContext, DataArray<T>& theDataArray)
{
	theContext.SyncUInt32(theDataArray.mFreeListHead);
	theContext.SyncUInt32(theDataArray.mMaxUsedCount);
	theContext.SyncUInt32(theDataArray.mSize);
	theContext.SyncUInt32(theDataArray.mNextKey);
	uint32_t aMaxSize = theDataArray.mMaxSize;
	theContext.SyncUInt32(aMaxSize);
	if (theContext.mReading && aMaxSize != theDataArray.mMaxSize)
	{
		theContext.mFailed = true;
	}

	for (uint32_t i = 0; i < theDataArray.mMaxUsedCount; i++)
	{
		theContext.SyncUInt32(theDataArray.DataArrayGetIDAt(i));
	}
}

template <typename T, typename TWriteFn, typename TReadFn, typename TFinishReadFn = std::nullptr_t>
static void SyncDataArrayPortableTLV(PortableSaveContext& theContext, DataArray<T>& theDataArray,
	TWriteFn theWriteFn, TReadFn theReadFn, TFinishReadFn theFinishReadFn = nullptr)
{
	theContext.SyncUInt32(theDataArray.mFreeListHead);
	theContext.SyncUInt32(theDataArray.mMaxUsedCount);
	theContext.SyncUInt32(theDataArray.mSize);
	theContext.SyncUInt32(theDataArray.mNextKey);
	uint32_t aMaxSize = theDataArray.mMaxSize;
	theContext.SyncUInt32(aMaxSize);
	// Older projectile, animation and attachment saves use the same slot IDs and a smaller pool.
	const bool legacyPool = (std::is_same_v<T, Projectile> || std::is_same_v<T, Reanimation> ||
		std::is_same_v<T, Attachment>) &&
		aMaxSize == 1024U &&
		theDataArray.mMaxSize >= aMaxSize;
	if (theContext.mReading && (theContext.mFailed ||
		(aMaxSize != theDataArray.mMaxSize && !legacyPool) ||
		theDataArray.mMaxUsedCount > aMaxSize || theDataArray.mSize > theDataArray.mMaxUsedCount ||
		theDataArray.mFreeListHead > theDataArray.mMaxUsedCount))
	{
		theContext.mFailed = true;
		theDataArray.mFreeListHead = theDataArray.mMaxUsedCount = theDataArray.mSize = 0;
		return;
	}

	for (uint32_t i = 0; i < theDataArray.mMaxUsedCount; i++)
	{
		theContext.SyncUInt32(theDataArray.DataArrayGetIDAt(i));
		if (theContext.mReading)
		{
			uint32_t aItemSize = 0;
			theContext.SyncUInt32(aItemSize);
			T& anItem = theDataArray.DataArrayResetItemAt(i);
			std::vector<uint8_t> aItemData;
			aItemData.resize(aItemSize);
			if (aItemSize > 0)
				theContext.SyncBytes(aItemData.data(), aItemSize);
			TLVReader aReader(aItemData.data(), aItemSize);
			while (aReader.mOk && aReader.mPos < aReader.mSize)
			{
				uint32_t aFieldId = 0;
				uint32_t aFieldSize = 0;
				if (!aReader.ReadU32(aFieldId) || !aReader.ReadU32(aFieldSize))
					break;
				const uint8_t* aFieldData = nullptr;
				if (!aReader.ReadBytes(aFieldData, aFieldSize))
					break;
				theReadFn(aFieldId, aFieldData, aFieldSize, anItem);
			}
			if constexpr (!std::is_same_v<TFinishReadFn, std::nullptr_t>)
				theFinishReadFn(anItem);
		}
		else
		{
			bool aActive = (theDataArray.DataArrayGetIDAt(i) & DATA_ARRAY_KEY_MASK) != 0;
			uint32_t aItemSize = 0;
			std::vector<uint8_t> aItemData;
			if (aActive)
			{
				theWriteFn(aItemData, theDataArray.DataArrayGetItemAt(i));
				aItemSize = static_cast<uint32_t>(aItemData.size());
			}
			theContext.SyncUInt32(aItemSize);
			if (aItemSize > 0)
				theContext.SyncBytes(aItemData.data(), aItemSize);
		}
	}
}

static void SyncReed(PortableSaveContext& c, Plant& p)
{
	c.SyncInt32(p.mReedShotCounter);
	c.SyncInt32(p.mReedElapsed);
	c.SyncInt32(p.mReedDuration);
	if (p.mReedShotCounter < 0 || p.mReedShotCounter > 1000 || p.mReedDuration < 0 ||
		p.mReedDuration > 100 || p.mReedElapsed < 0 || p.mReedElapsed > p.mReedDuration)
		c.mFailed = true;
}

static void SyncSnapdragon(PortableSaveContext& c, Board* board, PlantID id)
{
	int32_t counter = 0, elapsed = 0, duration = 0, flags = 0;
	if (!c.mReading)
	{
		if (const auto* st = SnapdragonSideTable::TryGet(board, id))
		{
			counter = st->burstHitCounter;
			elapsed = st->attackElapsed;
			duration = st->attackDuration;
			flags = (st->attackFired ? 1 : 0) | (st->attackIsBurst ? 2 : 0);
		}
	}
	c.SyncInt32(counter);
	c.SyncInt32(elapsed);
	c.SyncInt32(duration);
	c.SyncInt32(flags);
	if (counter < 0 || counter > 100 || duration < 0 || duration > 600 ||
		elapsed < 0 || elapsed > duration || (flags & ~3) != 0)
	{
		c.mFailed = true;
		return;
	}
	if (c.mReading && board && id != PLANTID_NULL)
	{
		auto& st = SnapdragonSideTable::GetOrCreate(board, id);
		st.burstHitCounter = static_cast<uint8_t>(counter);
		st.attackElapsed = elapsed;
		st.attackDuration = duration;
		st.attackFired = (flags & 1) != 0;
		st.attackIsBurst = (flags & 2) != 0;
	}
}

static void SyncBonk(PortableSaveContext& c, Plant& p)
{
	c.SyncInt32(p.mBonkEnergy);
	c.SyncInt32(p.mBonkSpeedTicks);
	c.SyncInt32(p.mBonkAction);
	c.SyncInt32(p.mBonkElapsed);
	c.SyncInt32(p.mBonkDuration);
	if (p.mBonkEnergy < 0 || p.mBonkEnergy > 10000 || p.mBonkSpeedTicks < 0 || p.mBonkSpeedTicks > 60000 ||
		p.mBonkAction < 0 || p.mBonkAction > Plant::FlurryEnd || p.mBonkElapsed < 0 ||
		p.mBonkElapsed > p.mBonkDuration || p.mBonkDuration > 60000) c.mFailed = true;
}

static void SyncBonk(PortableSaveContext& c, Zombie& z)
{
	c.SyncInt32(z.mBonkBleed);
	c.SyncInt32(z.mBonkOwner);
	c.SyncInt32(z.mBonkOperator);
	int count = static_cast<int>(z.mBonkAssists.size());
	c.SyncInt32(count);
	if (count < 0 || count > 1024 || z.mBonkBleed < 0 || z.mBonkBleed > 6000 ||
		z.mBonkOperator < 0 || z.mBonkOperator > 2 || z.mBonkOwner < -1 || z.mBonkOwner > 4)
	{
		c.mFailed = true;
		return;
	}
	if (c.mReading) z.mBonkAssists.resize(count);
	for (auto& mark : z.mBonkAssists)
	{
		SyncEnumU32(c, mark.plant);
		c.SyncInt32(mark.ticks);
		if (mark.ticks < 1 || mark.ticks > 60000) c.mFailed = true;
	}
}

static void SyncIcebergFields(PortableSaveContext& c, Zombie& z)
{
	int32_t count = static_cast<int32_t>(z.mIcebergFields.size());
	c.SyncInt32(count);
	if (count < 0 || count > 1024)
	{
		c.mFailed = true;
		return;
	}
	if (c.mReading) z.mIcebergFields.resize(count);
	for (auto& id : z.mIcebergFields) SyncEnumU32(c, id);
}

static void SyncZombieMushroomCombat(PortableSaveContext& theContext, Zombie& theZombie)
{
	theContext.SyncBool(theZombie.mHasIceShroomAftershock);
	theContext.SyncInt32(theZombie.mIceShroomOwnerPlayerId);
	theContext.SyncInt64(theZombie.mIceShroomDamageBonusPercent);
	theContext.SyncInt32(theZombie.mFrostPulseCooldown);
	theContext.SyncInt32(theZombie.mRadiationTickCooldown);
	if (theContext.mReading)
	{
		theZombie.mFrostPulseCooldown = std::clamp(theZombie.mFrostPulseCooldown, 0, IceShroomAftershock::TargetCooldown);
		theZombie.mRadiationTickCooldown = std::clamp(theZombie.mRadiationTickCooldown, 0, DoomShroomRadiation::TickInterval);
	}
}

static void ReadLegacyZombieBurn(PortableSaveContext& theContext, BurnState& aBurn)
{
	theContext.SyncInt32(aBurn.mMeterBp);
	theContext.SyncInt32(aBurn.mDecayDelay);
	theContext.SyncInt32(aBurn.mTicksLeft);
	theContext.SyncInt32(aBurn.mDamageTotal);
	theContext.SyncInt32(aBurn.mDamageLeft);
	theContext.SyncInt32(aBurn.mImmuneTicks);
	SyncEnum32(theContext, aBurn.mSource);
	theContext.SyncInt32(aBurn.mOwnerPlayerId);
	if (theContext.mReading && !aBurn.IsValid())
		theContext.mFailed = true;
}

static ZombieElementComponent MigrateLegacyElement(int theIceTrapTicks, float theFreezeMeter,
	int theFreezeImmune, int theFreezeDecay, const BurnState& theBurn = {})
{
	using Element = ZombieElementComponent;
	const int aGauge = std::isfinite(theFreezeMeter)
		? static_cast<int>(std::lround(std::clamp(theFreezeMeter, 0.0f, 1.0f) * Element::FullGauge))
		: 0;
	if (theBurn.IsBurning())
	{
		const int64_t aRemaining = int64_t{theBurn.mDamageLeft} * Element::DamageScale;
		return {.type = ElementType::Fire, .state = ElementState::Active, .gaugeBp = Element::FullGauge,
			.ticks = theBurn.mTicksLeft, .dotRemainingScaled = aRemaining,
			.triggerPlant = theBurn.mSource, .owner = theBurn.mOwnerPlayerId,
			.dotRateScaled = aRemaining / theBurn.mTicksLeft};
	}
	if (aGauge == Element::FullGauge && theIceTrapTicks > 0)
		return {.type = ElementType::Ice, .state = ElementState::Active, .gaugeBp = Element::FullGauge,
			.ticks = std::min(theIceTrapTicks, Element::IceDuration)};
	// Old saves could keep separate partial charges. Keep the larger charge.
	if (theBurn.mMeterBp > 0 && theBurn.mMeterBp >= aGauge)
		return {.type = ElementType::Fire, .gaugeBp = theBurn.mMeterBp, .decayTicks = theBurn.mDecayDelay};
	if (aGauge > 0)
		return {.type = ElementType::Ice, .gaugeBp = std::min(aGauge, Element::FullGauge - 1),
			.decayTicks = std::clamp(theFreezeDecay, 0, Element::DecayDelay)};
	const int aFatigue = std::clamp(std::max(theFreezeImmune, theBurn.mImmuneTicks), 0, Element::FatigueDuration);
	if (aFatigue > 0)
		return {.state = ElementState::Fatigue, .ticks = aFatigue};
	return {};
}

static void SyncVaseArmor(PortableSaveContext& theContext, GridItem& theItem)
{
	SyncEnum32(theContext, theItem.mVaseZombieSpawn.helm);
	SyncEnum32(theContext, theItem.mVaseZombieSpawn.extraHelm);
	SyncEnum32(theContext, theItem.mVaseZombieSpawn.shield);
}

static void SyncNewspaperBite(PortableSaveContext& theContext, Zombie& theZombie)
{
	theContext.SyncInt32(theZombie.mNewspaperBiteStacks);
	theContext.SyncFloat(theZombie.mNewspaperBiteProgress);
	theContext.SyncEnum(theZombie.mNewspaperPlantTarget);
	theContext.SyncEnum(theZombie.mNewspaperZombieTarget);
}

static void SyncZombieArmor(PortableSaveContext& theContext, Zombie& theZombie)
{
	SyncEnum32(theContext, theZombie.mExtraHelmType);
	theContext.SyncInt32(theZombie.mExtraHelmHealth);
	theContext.SyncBool(theZombie.mIsEnraged);
}

static void SyncZombieElement(PortableSaveContext& theContext, Zombie& theZombie)
{
	auto& anElement = theZombie.mElement;
	uint8_t aType = static_cast<uint8_t>(anElement.type);
	uint8_t aState = static_cast<uint8_t>(anElement.state);
	theContext.SyncBytes(&aType, sizeof(aType));
	theContext.SyncBytes(&aState, sizeof(aState));
	theContext.SyncInt32(anElement.gaugeBp);
	theContext.SyncInt32(anElement.ticks);
	theContext.SyncInt32(anElement.decayTicks);
	theContext.SyncInt32(anElement.poisonExtendedTicks);
	theContext.SyncInt64(anElement.dotRemainingScaled);
	SyncEnum32(theContext, anElement.triggerPlant);
	theContext.SyncInt32(anElement.owner);
	theContext.SyncInt64(anElement.dotRateScaled);
	theContext.SyncInt32(anElement.dotCarryScaled);
	theContext.SyncBool(anElement.frostbite);
	theContext.SyncInt32(anElement.corrosionTicks);
	theContext.SyncInt32(anElement.mistSlowTicks);
	theContext.SyncBytes(&theZombie.mSporeStacks, sizeof(theZombie.mSporeStacks));
	if (theContext.mReading)
	{
		anElement.type = static_cast<ElementType>(aType);
		anElement.state = static_cast<ElementState>(aState);
		if (!anElement.IsValid() || theZombie.mSporeStacks > 5)
			theContext.mFailed = true;
	}
}

static void SyncZombieReactions(PortableSaveContext& theContext, ZombieElementReactions& theReactions)
{
	std::apply([&](auto&... aField) { (theContext.SyncInt32(aField), ...); },
		ZombieElementReactions::Fields(theReactions));
	if (theContext.mReading && !theReactions.IsValid())
		theContext.mFailed = true;
}

static void SyncBossFireballs(PortableSaveContext& context, Zombie& boss)
{
	uint32_t count = static_cast<uint32_t>(boss.mBossFireballs.size());
	context.SyncUInt32(count);
	context.SyncBool(boss.mBossSpitContacted);
	if (context.mFailed || count > 1024)
	{
		context.mFailed = true;
		return;
	}
	if (context.mReading)
		boss.mBossFireballs.resize(count);
	for (auto& ball : boss.mBossFireballs)
	{
		SyncEnumU32(context, ball.reanimId);
		context.SyncInt32(ball.row);
		context.SyncBool(ball.isFire);
		if (ball.row < 0 || ball.row >= MAX_GRID_SIZE_Y || ball.reanimId == ReanimationID::REANIMATIONID_NULL)
		{
			context.mFailed = true;
			return;
		}
	}
}

static void SyncZombieMovementMechanics(PortableSaveContext& theContext, Zombie& theZombie)
{
	theContext.SyncInt32(theZombie.mPoleRunTicks);
	theContext.SyncInt32(theZombie.mCarriedLadders);
	theContext.SyncInt32(theZombie.mJackRiskTicks);
	theContext.SyncFloat(theZombie.mJackDistance);
	theContext.SyncFloat(theZombie.mDolphinJumpTraveled);
	theContext.SyncInt32(theZombie.mDolphinJumpStartCol);
	if (theContext.mReading && (theZombie.mPoleRunTicks < 0 || theZombie.mPoleRunTicks > 6000 ||
		theZombie.mCarriedLadders < 0 || theZombie.mCarriedLadders > 2 || theZombie.mJackRiskTicks < 0 ||
		!std::isfinite(theZombie.mJackDistance) || theZombie.mJackDistance < 0.0f ||
		!std::isfinite(theZombie.mDolphinJumpTraveled) || theZombie.mDolphinJumpTraveled < 0.0f ||
		theZombie.mDolphinJumpStartCol < -1 || theZombie.mDolphinJumpStartCol >= MAX_GRID_SIZE_X))
	{
		theContext.mFailed = true;
	}
}

static void SyncExplorer(PortableSaveContext& c, Zombie& zombie)
{
	auto& state = zombie.mExplorer;
	c.SyncBool(state.lit);
	c.SyncInt32(state.throwsUsed);
	c.SyncInt32(state.burnCooldown);
	c.SyncInt32(state.throwCooldown);
	c.SyncInt32(state.stopTicks);
	c.SyncFloat(state.distance);
	if (c.mReading && (state.throwsUsed < 0 || state.throwsUsed > 3 ||
		state.burnCooldown < 0 || state.burnCooldown > 6000 || state.throwCooldown < 0 ||
		state.throwCooldown > 60000 || state.stopTicks < 0 || state.stopTicks > 6000 ||
		!std::isfinite(state.distance) || state.distance < 0))
		c.mFailed = true;
}

static void SyncZombieThrow(PortableSaveContext& theContext, Zombie& theZombie)
{
	int32_t aMotion = static_cast<int32_t>(theZombie.mThrowMotion);
	int32_t aSource = static_cast<int32_t>(theZombie.mBounceSource);
	SyncEnum32(theContext, theZombie.mPhaseBeforeThrow);
	SyncEnumU32(theContext, theZombie.mGargantuarThrowTarget);
	SyncEnumU32(theContext, theZombie.mThrowGrabber);
	theContext.SyncInt32(aMotion);
	theContext.SyncInt32(aSource);
	theContext.SyncInt32(theZombie.mThrowMotionTicks);
	theContext.SyncFloat(theZombie.mThrowStartX);
	theContext.SyncFloat(theZombie.mThrowLandX);
	theContext.SyncInt32(theZombie.mAllyThrowCount);
	theContext.SyncInt32(theZombie.mAllyThrowCooldown);
	theContext.SyncBool(theZombie.mHasBeenBounced);
	theContext.SyncBool(theZombie.mDeathBoxPending);
	if (theContext.mReading)
	{
		if (aMotion < 0 || aMotion > static_cast<int32_t>(ZombieThrowMotion::Grabbed) ||
			aSource < 0 || aSource > static_cast<int32_t>(ZombieBounceSource::Blover) ||
			theZombie.mPhaseBeforeThrow < PHASE_ZOMBIE_NORMAL || theZombie.mPhaseBeforeThrow > PHASE_DOLPHIN_TURNING ||
			theZombie.mThrowMotionTicks < 0 || theZombie.mAllyThrowCount < 0 || theZombie.mAllyThrowCount > 2 ||
			theZombie.mAllyThrowCooldown < 0 || theZombie.mAllyThrowCooldown > 6000 ||
			!std::isfinite(theZombie.mThrowStartX) || !std::isfinite(theZombie.mThrowLandX))
		{
			theContext.mFailed = true;
			return;
		}
		theZombie.mThrowMotion = static_cast<ZombieThrowMotion>(aMotion);
		theZombie.mBounceSource = static_cast<ZombieBounceSource>(aSource);
	}
}

static void SyncZombieHypnoSnapshot(PortableSaveContext& theContext, Zombie& theZombie)
{
	theContext.SyncInt32(theZombie.mHypnoHealthPercent);
	theContext.SyncInt32(theZombie.mHypnoDamagePercent);
	theContext.SyncInt32(theZombie.mHypnoOwnerPlayerId);
	theContext.SyncBool(theZombie.mCanSpreadHypnoOnDeath);
	if (theContext.mReading &&
		(theZombie.mHypnoHealthPercent < 0 || theZombie.mHypnoHealthPercent > 100 ||
			theZombie.mHypnoDamagePercent < 0 || theZombie.mHypnoDamagePercent > 100 ||
			(theZombie.mHypnoOwnerPlayerId != -1 &&
				(theZombie.mHypnoOwnerPlayerId < 1 || theZombie.mHypnoOwnerPlayerId > 4))))
		theContext.mFailed = true;
}

static void SyncZombieElementSlots(PortableSaveContext& theContext, Zombie& theZombie)
{
	for (auto& aSlot : theZombie.mElementSlots)
	{
		uint8_t aType = static_cast<uint8_t>(aSlot.mType);
		theContext.SyncBytes(&aType, sizeof(aType));
		theContext.SyncFloat(aSlot.mGauge);
		theContext.SyncInt32(aSlot.mLastHitTick);
		if (theContext.mReading)
		{
			aSlot.mType = static_cast<ElementType>(aType);
			if (aSlot.mType > ElementType::Shock || !std::isfinite(aSlot.mGauge) ||
				aSlot.mGauge < 0.0f || aSlot.mGauge >= 100.0f ||
				((aSlot.mType == ElementType::None) != (aSlot.mGauge == 0.0f)))
				theContext.mFailed = true;
		}
	}
	if (theContext.mReading && theZombie.mElementSlots[0].mType != ElementType::None &&
		theZombie.mElementSlots[0].mType == theZombie.mElementSlots[1].mType)
		theContext.mFailed = true;
}

static void SyncReflectedProjectile(PortableSaveContext& theContext, Projectile& theProjectile)
{
	SyncEnum32(theContext, theProjectile.mReflectedKind);
	theContext.SyncBool(theProjectile.mReflectedFromAlly);
	if (!theContext.mReading)
		return;

	const int aKind = static_cast<int>(theProjectile.mReflectedKind);
	// Test-period saves may still contain in-flight shots from the retired kinds.
	if (aKind >= 6 && aKind <= 8)
	{
		theProjectile.mReflectedKind = ReflectedProjectileKind::None;
		theProjectile.mDead = true;
		return;
	}

	if (!theProjectile.IsReflected() || theProjectile.mReflectedKind > ReflectedProjectileKind::Shock ||
		theProjectile.mReflectedKind < ReflectedProjectileKind::None ||
		!std::isfinite(theProjectile.mVelX) || !std::isfinite(theProjectile.mVelY) ||
		(theProjectile.mReflectedFromAlly ? theProjectile.mVelX <= 0.0f : theProjectile.mVelX >= 0.0f))
		theContext.mFailed = true;
}

static void SyncReflectedStatus(PortableSaveContext& theContext, ReflectedProjectileStatus& theStatus)
{
	theContext.SyncInt32(theStatus.slowTicks);
	theContext.SyncInt32(theStatus.paralysisTicks);
	theContext.SyncInt32(theStatus.slowProgress);
	const auto aSyncDot = [&](ReflectedProjectileStatus::DamageOverTime& theDot)
	{
		theContext.SyncInt32(theDot.ticks);
		theContext.SyncInt32(theDot.remainder);
		if (theContext.mReading && (theDot.ticks < 0 || theDot.ticks > 10000 || theDot.remainder < 0 || theDot.remainder >= 100))
			theContext.mFailed = true;
	};
	aSyncDot(theStatus.burn);
	for (auto& aStack : theStatus.poison)
		aSyncDot(aStack);
	if (theContext.mReading &&
		(theStatus.slowTicks < 0 || theStatus.slowTicks > 10000 || theStatus.paralysisTicks < 0 ||
			theStatus.paralysisTicks > 10000 || theStatus.slowProgress < 0 || theStatus.slowProgress >= 400))
		theContext.mFailed = true;
}

static void SyncFriendlyIceProjectile(PortableSaveContext& theContext, Projectile& theProjectile)
{
	bool anIceLance = theProjectile.IsIceLance();
	theContext.SyncBool(anIceLance);
	theContext.SyncBool(theProjectile.mIceLaneBoosted);
	theContext.SyncBytes(&theProjectile.mPuffBoostedSteps, sizeof(theProjectile.mPuffBoostedSteps));
	if (theContext.mReading)
	{
		if (anIceLance)
			theProjectile.mHexTraitFlags |= Projectile::PROJ_TRAIT_ICE_LANCE;
		if ((anIceLance && (theProjectile.mProjectileType != PROJECTILE_SNOWPEA ||
			theProjectile.mMotionType != MOTION_STRAIGHT || theProjectile.mIceLaneBoosted)) ||
			(theProjectile.mPuffBoostedSteps != 0 &&
				(!theProjectile.mIceLaneBoosted || theProjectile.mMotionType != MOTION_PUFF ||
				theProjectile.mPuffBoostedSteps > theProjectile.mProjectileAge)))
			theContext.mFailed = true;
	}
}

static void SyncProjectileFamily(PortableSaveContext& theContext, Projectile& theProjectile)
{
	int32_t aType = static_cast<int32_t>(theProjectile.mFamilyElement.type);
	theContext.SyncInt32(aType);
	theContext.SyncInt32(theProjectile.mFamilyElement.buildupPercent);
	theContext.SyncInt32(theProjectile.mFamilyElement.splashPercent);
	theContext.SyncInt32(theProjectile.mFamilyDamagePercent);
	theContext.SyncInt32(theProjectile.mSporeWaveBaseDamage);
	if (theContext.mReading)
	{
		theProjectile.mFamilyElement.type = static_cast<ElementType>(aType);
		const auto anIsPercent = [](int theValue) { return theValue >= 0 && theValue <= 100; };
		if (aType < 0 || aType > static_cast<int32_t>(ElementType::Shock) ||
			!anIsPercent(theProjectile.mFamilyElement.buildupPercent) ||
			!anIsPercent(theProjectile.mFamilyElement.splashPercent) ||
			!anIsPercent(theProjectile.mFamilyDamagePercent) || theProjectile.mSporeWaveBaseDamage < 0 ||
			(theProjectile.IsSporeWave() && (theProjectile.mFamilyDamagePercent == 0 ||
				theProjectile.mProjectileType != PROJECTILE_PUFF || GetPlantFamily(theProjectile.mSourcePlant) != PlantFamily::Mushroom)))
			theContext.mFailed = true;
	}
}

static void SyncElementResistance(PortableSaveContext& theContext, ZombieElementResistance& theResistance)
{
	for (auto& aTimer : theResistance.ticks)
		theContext.SyncInt32(aTimer);
	if (theContext.mReading && !theResistance.IsValid())
		theContext.mFailed = true;
}

static void SyncProjectileWave(PortableSaveContext& c, Projectile& shot)
{
	c.SyncInt32(shot.mSporeRadius);
	c.SyncInt32(shot.mSporeDuration);
	c.SyncInt32(shot.mSporeConvergence);
	uint32_t size = shot.mWaveHits ? static_cast<uint32_t>(shot.mWaveHits->size()) : 0;
	c.SyncUInt32(size);
	if (c.mReading)
	{
		if (shot.mSporeRadius < 1 || shot.mSporeRadius > 1000 || shot.mSporeDuration < 1 ||
			shot.mSporeDuration > 600 || shot.mSporeConvergence < 1 || shot.mSporeConvergence > 100)
		{
			c.mFailed = true;
			return;
		}
		auto& hits = shot.mWaveHits.emplace();
		for (uint32_t i = 0; i < size && !c.mFailed; ++i)
		{
			uint32_t id = 0;
			int32_t count = 0;
			c.SyncUInt32(id);
			c.SyncInt32(count);
			if (id == ZOMBIEID_NULL || count < 1 || count > PeaBarrageRules::MaxPierces + 1 ||
				!hits.emplace(static_cast<ZombieID>(id), count).second)
				c.mFailed = true;
		}
	}
	else if (shot.mWaveHits)
	{
		for (auto [id, count] : *shot.mWaveHits)
		{
			uint32_t value = id;
			c.SyncUInt32(value);
			c.SyncInt32(count);
		}
	}
}

static void SyncPeaBarrageProjectile(PortableSaveContext& theContext, Projectile& theProjectile, bool theHasCritRoll = true)
{
	// The original field also carried a separate tint element. The family field now supplies it.
	int32_t anElement = static_cast<int32_t>(theProjectile.mFamilyElement.type);
	theContext.SyncInt32(anElement);
	theContext.SyncInt32(theProjectile.mBarrageHitsLeft);
	int aHitCount = 0;
	for (auto& anId : theProjectile.mBarrageHitIds)
	{
		uint32_t aValue = anId;
		theContext.SyncUInt32(aValue);
		anId = static_cast<ZombieID>(aValue);
		aHitCount += anId != ZOMBIEID_NULL;
	}
	if (theHasCritRoll)
		theContext.SyncUInt32(theProjectile.mDamageCrit.fixedRoll);
	if (theContext.mReading)
	{
		theProjectile.mGroundPea = true;
		if (anElement < 0 || anElement > static_cast<int32_t>(ElementType::Shock) ||
			(theProjectile.mDamageCrit.fixedRoll != PlantDamageCritSnapshot::UnsetRoll &&
				theProjectile.mDamageCrit.fixedRoll > Sexy::SEXY_RAND_MAX) ||
			theProjectile.mBarrageHitsLeft < 0 ||
			theProjectile.mBarrageHitsLeft > PeaBarrageRules::MaxPierces + 1 - aHitCount ||
			(theProjectile.mBarrageHitsLeft == 0 && aHitCount != 0) ||
			GetPlantFamily(theProjectile.mSourcePlant) != PlantFamily::Pea ||
			(theProjectile.mProjectileType != PROJECTILE_PRIMAL_PEA && theProjectile.mProjectileType != PROJECTILE_PEA && theProjectile.mProjectileType != PROJECTILE_SNOWPEA &&
				theProjectile.mProjectileType != PROJECTILE_FIREBALL))
			theContext.mFailed = true;
	}
}

static void SyncProjectileSourceStats(PortableSaveContext& theContext, Projectile& theProjectile)
{
	int32_t aStarLevel = theProjectile.mStarLevelOverride;
	uint64_t aChance = std::bit_cast<uint64_t>(theProjectile.mDamageCrit.chance);
	uint64_t aMultiplier = std::bit_cast<uint64_t>(theProjectile.mDamageCrit.multiplier);
	theContext.SyncBool(theProjectile.mSourceStatsCaptured);
	theContext.SyncInt32(aStarLevel);
	theContext.SyncInt64(theProjectile.mSourceDamageBonusPercent);
	theContext.SyncInt32(theProjectile.mSourceLocalDamageBonusPercent);
	theContext.SyncInt64(theProjectile.mSnowPeaChilledDamageBonusPercent);
	// Keep the original field layout for saved projectiles.
	bool aShieldBreakFreeze = (theProjectile.mHexTraitFlags & Projectile::PROJ_TRAIT_SHIELD_BREAK_FREEZE) != 0;
	theContext.SyncBool(aShieldBreakFreeze);
	if (theContext.mReading && aShieldBreakFreeze)
		theProjectile.mHexTraitFlags |= Projectile::PROJ_TRAIT_SHIELD_BREAK_FREEZE;
	theContext.SyncBool(theProjectile.mFinalExecutionDamagePenalty);
	theContext.SyncUInt64(aChance);
	theContext.SyncUInt64(aMultiplier);
	if (theContext.mReading)
	{
		const double aCritChance = std::bit_cast<double>(aChance);
		const double aCritMultiplier = std::bit_cast<double>(aMultiplier);
		if (aStarLevel < -1 || aStarLevel > 3 ||
			theProjectile.mSourceDamageBonusPercent < INT32_MIN || theProjectile.mSourceDamageBonusPercent > INT32_MAX ||
			theProjectile.mSnowPeaChilledDamageBonusPercent < INT32_MIN || theProjectile.mSnowPeaChilledDamageBonusPercent > INT32_MAX ||
			!std::isfinite(aCritChance) || aCritChance < 0.0 || aCritChance > 1.0 ||
			!std::isfinite(aCritMultiplier) || aCritMultiplier < 1.0 || aCritMultiplier > INT32_MAX)
		{
			theContext.mFailed = true;
			return;
		}
		theProjectile.mStarLevelOverride = static_cast<int8_t>(aStarLevel);
		theProjectile.mDamageCrit.chance = aCritChance;
		theProjectile.mDamageCrit.multiplier = aCritMultiplier;
	}
}

static void SyncThreepeaterKelpCombat(PortableSaveContext& theContext, Zombie& theZombie)
{
	theContext.SyncInt32(theZombie.kelpSlowTimer);
	theContext.SyncBool(theZombie.mInstantKillImmune);
	if (theContext.mReading)
		theZombie.kelpSlowTimer = std::clamp(theZombie.kelpSlowTimer, 0, TangleKelpStars::SlowDuration);
}

static void SyncThreepeaterKelpCombat(PortableSaveContext& theContext, Plant& thePlant)
{
	SyncEnumU32(theContext, thePlant.mKelpSecondTargetID);
	theContext.SyncInt32(thePlant.mThreepeaterLaneMask);
	theContext.SyncInt32(thePlant.mThreepeaterBurstRow);
	if (theContext.mReading)
	{
		thePlant.mThreepeaterLaneMask &= 7;
		thePlant.mThreepeaterBurstRow = std::clamp(thePlant.mThreepeaterBurstRow, 0, MAX_GRID_SIZE_Y - 1);
	}
}

static void SyncThreepeaterKelpCombat(PortableSaveContext& theContext, Projectile& theProjectile)
{
	theContext.SyncBool(theProjectile.mIsRicochet);
	theContext.SyncInt32(theProjectile.mRicochetDamage);
}

static void SyncSpikeweedCombat(PortableSaveContext& theContext, Zombie& theZombie)
{
	theContext.SyncInt32(theZombie.spikeSlowTimer);
	if (theContext.mReading)
		theZombie.spikeSlowTimer = std::clamp(theZombie.spikeSlowTimer, 0, SpikeweedStars::SlowDuration);
}

static void SyncSpikeweedCombat(PortableSaveContext& theContext, Plant& thePlant)
{
	uint32_t aCharges = thePlant.crushCharges;
	theContext.SyncUInt32(aCharges);
	theContext.SyncInt32(thePlant.mSpikeCrushImmunity);
	theContext.SyncInt32(thePlant.mSpikeHitCountdown);
	if (theContext.mReading)
	{
		thePlant.crushCharges = static_cast<uint8_t>(std::min(aCharges, 1U));
		thePlant.mSpikeCrushImmunity = std::clamp(thePlant.mSpikeCrushImmunity, 0, SpikeweedStars::CrushImmunityDuration);
	}
}

static void SyncTorchwoodTallnutCombat(PortableSaveContext& theContext, Plant& thePlant)
{
	uint32_t anIgniteCounter = thePlant.igniteCounter;
	theContext.SyncUInt32(anIgniteCounter);
	theContext.SyncInt32(thePlant.postBreakDRTimer);
	theContext.SyncInt32(thePlant.mTallnutDamageRemainder);
	if (theContext.mReading)
	{
		thePlant.igniteCounter = static_cast<uint8_t>(std::min(anIgniteCounter,
			static_cast<uint32_t>(TorchwoodStars::IgnitionsPerBlueFire - 1)));
		thePlant.postBreakDRTimer = std::clamp(thePlant.postBreakDRTimer, 0, TallnutStars::PostBreakDuration);
		thePlant.mTallnutDamageRemainder = std::clamp(thePlant.mTallnutDamageRemainder, 0, TallnutStars::DamageRemainderScale - 1);
	}
}

static void SyncTorchwoodTallnutCombat(PortableSaveContext& theContext, Zombie& theZombie)
{
	theContext.SyncInt32(theZombie.mPlantStunTimer);
	SyncEnumU32(theContext, theZombie.mTorchwoodBiteTarget);
	theContext.SyncInt32(theZombie.mTorchwoodBiteTicks);
	if (theContext.mReading)
	{
		theZombie.mPlantStunTimer = std::clamp(theZombie.mPlantStunTimer, 0,
			Zombie::MaxTallnutThrowStunTicks);
		theZombie.mTorchwoodBiteTicks = std::clamp(theZombie.mTorchwoodBiteTicks, 0, TorchwoodStars::BiteDamageInterval - 1);
	}
}

static void SyncTorchwoodTallnutCombat(PortableSaveContext& theContext, Projectile& theProjectile)
{
	theContext.SyncInt32(theProjectile.mTorchwoodDirectPercent);
	theContext.SyncBool(theProjectile.mIsBlueFire);
}

static void SyncSeashroomPlanternCombat(PortableSaveContext& theContext, Plant& thePlant)
{
	uint32_t aShotCounter = thePlant.mSeaShotCounter;
	theContext.SyncUInt32(aShotCounter);
	theContext.SyncBool(thePlant.mSeaShotPending);
	theContext.SyncInt32(thePlant.mPlanternActiveTicks);
	theContext.SyncInt32(thePlant.mSpikeRockSecondHitCountdown);
	if (theContext.mReading)
	{
		thePlant.mSeaShotCounter = static_cast<uint8_t>(std::min(aShotCounter, static_cast<uint32_t>(SeaShroomStars::ShotsPerTidalSpore - 1)));
		thePlant.mPlanternActiveTicks = std::clamp(thePlant.mPlanternActiveTicks, 0, PlanternStars::TicksPerSecond - 1);
	}
}

static void SyncSeashroomPlanternCombat(PortableSaveContext& theContext, Zombie& theZombie)
{
	theContext.SyncInt32(theZombie.tidalKnockbackCooldown);
	if (theContext.mReading)
		theZombie.tidalKnockbackCooldown = std::clamp(theZombie.tidalKnockbackCooldown, 0, SeaShroomStars::KnockbackCooldown);
}

static void SyncSeashroomPlanternCombat(PortableSaveContext& theContext, Projectile& theProjectile)
{
	theContext.SyncBool(theProjectile.mIsTidalSpore);
	theContext.SyncInt32(theProjectile.mRicochetExposedDamage);
}

static void SyncCactusBloverCombat(PortableSaveContext& theContext, Zombie& theZombie)
{
	theContext.SyncInt32(theZombie.bloverKnockbackCooldown);
	if (theContext.mReading)
		theZombie.bloverKnockbackCooldown = std::clamp(theZombie.bloverKnockbackCooldown, 0, BloverStars::KnockbackCooldown);
}

static void SyncCactusBloverCombat(PortableSaveContext& theContext, Projectile& theProjectile)
{
	uint32_t aPierces = theProjectile.remainingPierces;
	theContext.SyncUInt32(aPierces);
	int aPriorHits = 0;
	for (ZombieID& anId : theProjectile.mPiercedZombieIds)
	{
		SyncEnumU32(theContext, anId);
		aPriorHits += anId != ZombieID::ZOMBIEID_NULL;
	}
	if (theContext.mReading)
		theProjectile.remainingPierces = static_cast<uint8_t>(std::min(aPierces, static_cast<uint32_t>(CactusStars::MaxPierces - aPriorHits)));
}

static void SyncSplitPeaStarfruitCombat(PortableSaveContext& theContext, Plant& thePlant)
{
	uint32_t aFrontAssist = thePlant.frontAssistCounter;
	uint32_t aStarShots = thePlant.starShotCounter;
	uint32_t aFrontShots = thePlant.mSplitFrontShots;
	uint32_t aRearShots = thePlant.mSplitRearShots;
	theContext.SyncUInt32(aFrontAssist);
	theContext.SyncUInt32(aStarShots);
	theContext.SyncBool(thePlant.mStarVolleyPending);
	theContext.SyncInt32(thePlant.mSplitAttackBaseInterval);
	theContext.SyncFloat(thePlant.mSplitAttackProgress);
	theContext.SyncInt32(thePlant.mSplitFrontCountdown);
	theContext.SyncInt32(thePlant.mSplitRearCountdown);
	theContext.SyncInt32(thePlant.mSplitFrontSubInterval);
	theContext.SyncInt32(thePlant.mSplitRearSubInterval);
	theContext.SyncUInt32(aFrontShots);
	theContext.SyncUInt32(aRearShots);
	theContext.SyncBool(thePlant.mSplitLateRearChecked);
	if (theContext.mReading)
	{
		thePlant.frontAssistCounter = static_cast<uint8_t>(std::min(aFrontAssist, static_cast<uint32_t>(SplitPeaStars::FrontAssistEvery - 1)));
		thePlant.starShotCounter = static_cast<uint8_t>(std::min(aStarShots, static_cast<uint32_t>(StarfruitStars::GoldVolleyEvery - 1)));
		thePlant.mSplitAttackBaseInterval = std::clamp(thePlant.mSplitAttackBaseInterval, 0, GetPlantDefinition(SeedType::SEED_SPLITPEA).mLaunchRate);
		thePlant.mSplitAttackProgress = std::isfinite(thePlant.mSplitAttackProgress) ? std::clamp(thePlant.mSplitAttackProgress, 0.0f, 1.0f) : 0.0f;
		thePlant.mSplitFrontShots = static_cast<uint8_t>(std::min(aFrontShots, static_cast<uint32_t>(SplitPeaStars::AssistedFrontBurstSize)));
		thePlant.mSplitRearShots = static_cast<uint8_t>(std::min(aRearShots, static_cast<uint32_t>(SplitPeaStars::RearBurstSize)));
	}
}

static void SyncSplitPeaStarfruitCombat(PortableSaveContext& theContext, Zombie& theZombie)
{
	theContext.SyncInt32(theZombie.splitRearKnockbackCooldown);
	if (theContext.mReading)
		theZombie.splitRearKnockbackCooldown = std::clamp(theZombie.splitRearKnockbackCooldown, 0, SplitPeaStars::RearKnockbackCooldown);
}

static void SyncSplitPeaStarfruitCombat(PortableSaveContext& theContext, Projectile& theProjectile)
{
	theContext.SyncFloat(theProjectile.mOriginX);
	theContext.SyncFloat(theProjectile.mOriginY);
	theContext.SyncInt32(theProjectile.mSplitRearDamagePercent);
	theContext.SyncInt32(theProjectile.mStarNearDamagePercent);
	theContext.SyncInt32(theProjectile.mStarNearRangePx);
	theContext.SyncBool(theProjectile.mIsGoldStar);
}

static void SyncCabbageFlowerPotCombat(PortableSaveContext& theContext, Plant& thePlant)
{
	uint32_t aThrows = thePlant.throwCounter;
	theContext.SyncUInt32(aThrows);
	theContext.SyncInt32(thePlant.mCabbageExtraDelay);
	theContext.SyncInt32(thePlant.mCabbageAttackInterval);
	SyncEnumU32(theContext, thePlant.mCabbageExtraTarget);
	theContext.SyncInt32(thePlant.mFlowerPotCarryTicks);
	theContext.SyncInt32(thePlant.mBaseBodyHealth);
	theContext.SyncInt32(thePlant.mFlowerPotBodyBonus);
	theContext.SyncInt32(thePlant.mFlowerPotSunRate);
	SyncEnumU32(theContext, thePlant.mSupportingFlowerPot);
	if (theContext.mReading)
	{
		thePlant.throwCounter = static_cast<uint8_t>(std::min(aThrows, 2U));
		thePlant.mCabbageExtraDelay = std::clamp(thePlant.mCabbageExtraDelay, 0, CabbagePultStars::MaxSubInterval);
		thePlant.mFlowerPotCarryTicks = std::clamp(thePlant.mFlowerPotCarryTicks, 0, FlowerPotStars::TicksPerSecond - 1);
	}
}

static void SyncCabbageFlowerPotCombat(PortableSaveContext& theContext, Projectile& theProjectile)
{
	SyncEnumU32(theContext, theProjectile.mSupportingFlowerPot);
	theContext.SyncBool(theProjectile.mExtraCabbage);
	theContext.SyncInt32(theProjectile.mLobFlightPercent);
	theContext.SyncInt32(theProjectile.mCabbageHealthyDamagePercent);
	theContext.SyncInt32(theProjectile.mRicochetDamageWithPot);
	theContext.SyncInt32(theProjectile.mRicochetExposedDamageWithPot);
}

static void SyncCaffeine(PortableSaveContext& theContext, Plant& thePlant)
{
	theContext.SyncInt32(thePlant.caffeineTimer);
	theContext.SyncInt32(thePlant.mCaffeineDamagePercent);
	SyncEnumU32(theContext, thePlant.mCoffeeTarget);
	if (theContext.mReading)
		thePlant.mCoffeeTargetLoaded = true;
}

// Syncs a DataArray of entities: GameObject field (1U) only when T derives from GameObject, plus the tail field.
static void SyncGarlicCombat(PortableSaveContext& theContext, Plant& thePlant)
{
	theContext.SyncInt32(thePlant.mGarlicOutOfCombatTimer);
	theContext.SyncInt32(thePlant.mGarlicRegenTickTimer);
	if (theContext.mReading)
	{
		thePlant.mGarlicOutOfCombatTimer = std::clamp(thePlant.mGarlicOutOfCombatTimer, 0, GarlicStars::OutOfCombatDuration);
		thePlant.mGarlicRegenTickTimer = std::clamp(thePlant.mGarlicRegenTickTimer, 1, GarlicStars::RegenInterval);
	}
}

static void SyncGarlicCombat(PortableSaveContext& theContext, Zombie& theZombie)
{
	theContext.SyncInt32(theZombie.mGarlicWeakTimer);
	if (theContext.mReading)
		theZombie.mGarlicWeakTimer = std::clamp(theZombie.mGarlicWeakTimer, 0, GarlicStars::WeakDuration);
}

static void SyncGarlicCombat(PortableSaveContext& theContext, Projectile& theProjectile)
{
	for (auto& aPotVariant : theProjectile.mRicochetWeakDamage)
		for (int32_t& aDamage : aPotVariant)
			theContext.SyncInt32(aDamage);
}

static void SyncImitaterCombat(PortableSaveContext& theContext, Plant& thePlant)
{
	theContext.SyncInt32(thePlant.mImitaterPaidSun);
	theContext.SyncInt32(thePlant.mImitaterMorphDuration);
	theContext.SyncBool(thePlant.mIsImitaterBoosted);
}

static void SyncImitaterCombat(PortableSaveContext& theContext, Projectile& theProjectile)
{
	theContext.SyncBool(theProjectile.mFromBoostedImitater);
}

static void SyncMelonCombat(PortableSaveContext& theContext, Plant& thePlant)
{
	theContext.SyncInt32(thePlant.mMelonThrowCounter);
}

static void SyncMelonCombat(PortableSaveContext& theContext, Projectile& theProjectile)
{
	theContext.SyncInt32(theProjectile.mMelonSplashPercent);
	theContext.SyncBool(theProjectile.mIsGiantMelon);
}

static void SyncGatlingTwinCombat(PortableSaveContext& theContext, Plant& thePlant)
{
	theContext.SyncInt32(thePlant.mSunProductionRoundCounter);
}

static void SyncGatlingTwinCombat(PortableSaveContext& theContext, Projectile& theProjectile)
{
	theContext.SyncInt32(theProjectile.mGatlingSpeedPercent);
	theContext.SyncInt32(theProjectile.mGatlingTailDamagePercent);
	theContext.SyncInt32(theProjectile.mGatlingTailArmorPercent);
}

static void SyncGloomCattailCombat(PortableSaveContext& theContext, Plant& thePlant)
{
	uint32_t aCounter = thePlant.mAttackBurstCounter;
	theContext.SyncUInt32(aCounter);
	if (theContext.mReading)
		thePlant.mAttackBurstCounter = static_cast<uint8_t>(std::min(aCounter, 2U));
}

static void SyncGloomCattailCombat(PortableSaveContext& theContext, Projectile& theProjectile)
{
	theContext.SyncInt32(theProjectile.mCattailSpikeSpeedPercent);
}

static void SyncSpikeRockCobCombat(PortableSaveContext& theContext, Plant& thePlant)
{
	theContext.SyncInt32(thePlant.mSpikeRockDurability);
	theContext.SyncInt32(thePlant.mCobChargeTicks);
}

static void SyncSpikeRockCobCombat(PortableSaveContext& theContext, Projectile& theProjectile)
{
	theContext.SyncInt32(theProjectile.mCobFlightReducePercent);
}

static void SyncWallnutThorns(PortableSaveContext& theContext, Plant& thePlant)
{
	theContext.SyncInt32(thePlant.mWallnutThornsDamage);
	theContext.SyncInt32(thePlant.mWallnutThornsCooldown);
	if (theContext.mReading)
	{
		thePlant.mWallnutThornsDamage = std::clamp(thePlant.mWallnutThornsDamage, 0, 100000);
		thePlant.mWallnutThornsCooldown = std::clamp(thePlant.mWallnutThornsCooldown, 0, 10000);
	}
}

static void SyncPlantCriticalState(PortableSaveContext& theContext, Plant& thePlant)
{
	theContext.SyncInt32(thePlant.mSunCritMisses);
	theContext.SyncInt32(thePlant.mCriticalRhythmStacks);
	theContext.SyncInt32(thePlant.mCriticalRhythmTicks);
	if (theContext.mReading)
	{
		thePlant.mSunCritMisses = std::clamp(thePlant.mSunCritMisses, 0, 10000);
		thePlant.mCriticalRhythmTicks = std::clamp(thePlant.mCriticalRhythmTicks, 0, 10000);
		thePlant.mCriticalRhythmStacks = thePlant.mCriticalRhythmTicks > 0 ?
			std::clamp(thePlant.mCriticalRhythmStacks, 0, 100) : 0;
	}
}

template <typename T, typename TTailSync, typename TCombatSync = std::nullptr_t>
static void SyncDataArrayObjectsTLV(PortableSaveContext& theContext, DataArray<T>& theDataArray,
	TTailSync theTailSync, TCombatSync theCombatSync = nullptr, Board* theBoard = nullptr)
{
	float aLegacyFreezeMeter = 0.0f;
	int32_t aLegacyFreezeImmune = 0;
	int32_t aLegacyFreezeDecay = 0;
	BurnState aLegacyBurn;
	bool aHasElement = false;
	SyncDataArrayPortableTLV(theContext, theDataArray,
		[&](std::vector<uint8_t>& aOut, T& anItem)
		{
			if constexpr (std::is_base_of_v<GameObject, T>)
				WriteGameObjectField(aOut, 1U, anItem);
			AppendFieldWithSync(aOut, PORTABLE_FIELD_TAIL, [&](PortableSaveContext& c){ theTailSync(c, anItem); });
			if constexpr (std::is_same_v<T, GridItem>)
			{
				if (anItem.mGridItemType == GridItemType::GRIDITEM_GROUND_ARMOR)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_GROUND_ARMOR,
						[&](PortableSaveContext& c){ SyncGroundArmorPortable(c, anItem); });
			}
			if constexpr (std::is_same_v<T, Plant>)
			{
				if (anItem.mSeedType == SEED_LIGHTNING_REED)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_REED, [&](PortableSaveContext& c){ SyncReed(c, anItem); });
				if (anItem.mSeedType == SEED_SNAPDRAGON)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_SNAPDRAGON, [&](PortableSaveContext& c){
						SyncSnapdragon(c, theBoard, static_cast<PlantID>(theDataArray.DataArrayGetID(&anItem)));
					});
				if (anItem.mSeedType == SEED_BONKCHOY)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_BONK, [&](PortableSaveContext& c){ SyncBonk(c, anItem); });
				if (anItem.mSeedType == SEED_ICEBERG_LETTUCE && anItem.mIcebergHit)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_ICEBERG_MIST,
						[&](PortableSaveContext& c){ c.SyncBool(anItem.mIcebergHit); });
				if (anItem.mReflectedStatus.IsActive())
					AppendFieldWithSync(aOut, PORTABLE_FIELD_REFLECTED_STATUS,
						[&](PortableSaveContext& c){ SyncReflectedStatus(c, anItem.mReflectedStatus); });
			}
			if constexpr (std::is_same_v<T, Zombie>)
			{
				if (anItem.mDoorReflectionHits > 0 || anItem.mReflectedStatus.IsActive())
					AppendFieldWithSync(aOut, PORTABLE_FIELD_REFLECTED_STATUS, [&](PortableSaveContext& c){
						c.SyncInt32(anItem.mDoorReflectionHits);
						SyncReflectedStatus(c, anItem.mReflectedStatus);
					});
			}
			if constexpr (std::is_same_v<T, Projectile>)
			{
				if (anItem.IsReflected())
					AppendFieldWithSync(aOut, PORTABLE_FIELD_REFLECTED_PROJECTILE,
						[&](PortableSaveContext& c){ SyncReflectedProjectile(c, anItem); });
			}
			if constexpr (!std::is_same_v<TCombatSync, std::nullptr_t>)
				AppendFieldWithSync(aOut, PORTABLE_FIELD_PLANT_STAR_COMBAT,
					[&](PortableSaveContext& c){ theCombatSync(c, anItem); });
			if constexpr (std::is_same_v<T, Zombie>)
			{
				if (!anItem.mBonkAssists.empty() || anItem.mBonkOwner >= 0)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_BONK, [&](PortableSaveContext& c){ SyncBonk(c, anItem); });
				if (anItem.primalControlCooldown > 0)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_PRIMAL_ROCK,
						[&](PortableSaveContext& c){ c.SyncInt32(anItem.primalControlCooldown); });
				if (!anItem.mIcebergFields.empty())
					AppendFieldWithSync(aOut, PORTABLE_FIELD_ICEBERG_MIST,
						[&](PortableSaveContext& c){ SyncIcebergFields(c, anItem); });
				AppendFieldWithSync(aOut, PORTABLE_FIELD_MUSHROOM_COMBAT,
					[&](PortableSaveContext& c){ SyncZombieMushroomCombat(c, anItem); });
				AppendFieldWithSync(aOut, PORTABLE_FIELD_ELEMENT,
					[&](PortableSaveContext& c){ SyncZombieElement(c, anItem); });
				if (anItem.mElementSlots[0].mType != ElementType::None || anItem.mElementSlots[1].mType != ElementType::None)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_ELEMENT_SLOTS,
						[&](PortableSaveContext& c){ SyncZombieElementSlots(c, anItem); });
				if (anItem.mElementReactions.HasEffects())
					AppendFieldWithSync(aOut, PORTABLE_FIELD_ELEMENT_REACTIONS,
						[&](PortableSaveContext& c){ SyncZombieReactions(c, anItem.mElementReactions); });
				if (anItem.mElementResistance.HasEffects())
					AppendFieldWithSync(aOut, PORTABLE_FIELD_ELEMENT_RESISTANCE,
						[&](PortableSaveContext& c){ SyncElementResistance(c, anItem.mElementResistance); });
				if (anItem.mElectricCharred)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_ELECTRIC_CHAR,
						[&](PortableSaveContext& c){ c.SyncInt32(anItem.mElectricCharTimer); });
				if (anItem.mElementReactions.mShockCdTimer > 0)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_SHOCK_COOLDOWN,
						[&](PortableSaveContext& c){ c.SyncInt32(anItem.mElementReactions.mShockCdTimer); });
				if (anItem.mZombieType == ZOMBIE_EXPLORER)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_EXPLORER_V1,
						[&](PortableSaveContext& c){ SyncExplorer(c, anItem); });
				if (anItem.mThrowMotion != ZombieThrowMotion::None || anItem.mHasBeenBounced || anItem.mAllyThrowCount > 0 ||
					anItem.mGargantuarThrowTarget != ZOMBIEID_NULL || anItem.mDeathBoxPending)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_ZOMBIE_THROW,
						[&](PortableSaveContext& c){ SyncZombieThrow(c, anItem); });
				if (anItem.mMindControlled)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_HYPNO_SNAPSHOT,
						[&](PortableSaveContext& c){ SyncZombieHypnoSnapshot(c, anItem); });
				if (anItem.mAirdropped || anItem.mBungeePayloadID != ZOMBIEID_NULL)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_BUNGEE_PAYLOAD, [&](PortableSaveContext& c) {
						SyncEnumU32(c, anItem.mBungeePayloadID);
						c.SyncBool(anItem.mAirdropped);
					});
				if (anItem.mExtraHelmHealth > 0 || anItem.mIsEnraged)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_ZOMBIE_ARMOR,
						[&](PortableSaveContext& c){ SyncZombieArmor(c, anItem); });
				if (anItem.mInitialArmorExperience > 0)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_ZOMBIE_ARMOR_XP,
						[&](PortableSaveContext& c){ c.SyncInt32(anItem.mInitialArmorExperience); });
				if (anItem.mPoleRunTicks || anItem.mCarriedLadders || anItem.mJackRiskTicks || anItem.mJackDistance ||
					anItem.mDolphinJumpTraveled || anItem.mDolphinJumpStartCol >= 0)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_ZOMBIE_MOVEMENT_MECHANICS,
						[&](PortableSaveContext& c){ SyncZombieMovementMechanics(c, anItem); });
				if (anItem.mZombieType == ZombieType::ZOMBIE_BOSS)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_BOSS_FIREBALLS,
						[&](PortableSaveContext& c){ SyncBossFireballs(c, anItem); });
				if (anItem.mZombiePhase == PHASE_NEWSPAPER_MAD && anItem.mIsEating)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_NEWSPAPER_BITE,
						[&](PortableSaveContext& c){ SyncNewspaperBite(c, anItem); });
			}
			if constexpr (std::is_same_v<T, GridItem>)
			{
				if (anItem.mVaseZombieSpawn.HasArmor())
					AppendFieldWithSync(aOut, PORTABLE_FIELD_VASE_ARMOR,
						[&](PortableSaveContext& c){ SyncVaseArmor(c, anItem); });
			}
			if constexpr (std::is_same_v<T, Plant>)
				if (anItem.mFrostRailMissCount > 0)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_FRIENDLY_ICE,
						[&](PortableSaveContext& c){ c.SyncBytes(&anItem.mFrostRailMissCount, sizeof(anItem.mFrostRailMissCount)); });
			if constexpr (std::is_same_v<T, Projectile>)
			{
				if (anItem.IsIceLance() || anItem.mIceLaneBoosted)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_FRIENDLY_ICE,
						[&](PortableSaveContext& c){ SyncFriendlyIceProjectile(c, anItem); });
				if (anItem.mSourceSeat != -1)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_PROJECTILE_SOURCE_SEAT,
						[&](PortableSaveContext& c){ c.SyncInt32(anItem.mSourceSeat); });
				if (anItem.mFamilyElement.type != ElementType::None || anItem.mFamilyDamagePercent > 0)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_PROJECTILE_FAMILY,
						[&](PortableSaveContext& c){ SyncProjectileFamily(c, anItem); });
				if (anItem.IsSporeWave() || anItem.mWaveHits)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_PROJECTILE_WAVE,
						[&](PortableSaveContext& c){ SyncProjectileWave(c, anItem); });
				if (anItem.mBasketballPlantTarget != PLANTID_NULL)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_BASKETBALL_TARGET,
						[&](PortableSaveContext& c){ SyncEnumU32(c, anItem.mBasketballPlantTarget); });
				if (anItem.mSpikedRock)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_PRIMAL_ROCK,
						[&](PortableSaveContext& c){ c.SyncBool(anItem.mSpikedRock); });
				if (anItem.mGroundPea)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_PROJECTILE_PEA_BARRAGE,
						[&](PortableSaveContext& c){ SyncPeaBarrageProjectile(c, anItem); });
				if (anItem.mSourceStatsCaptured || anItem.mStarLevelOverride != -1)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_PROJECTILE_SOURCE_STATS,
						[&](PortableSaveContext& c){ SyncProjectileSourceStats(c, anItem); });
				if (anItem.mProjectileType == PROJECTILE_BLOOMERANG || anItem.mPortalTeleports != 0 ||
					anItem.mPortalCooldown > 0 || anItem.mPortalExitX >= 0 || anItem.mOriginRow != anItem.mRow)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_PROJECTILE_PORTAL,
						[&](PortableSaveContext& c){ SyncProjectilePortal(c, anItem); });
			}
			if constexpr (std::is_same_v<T, Zombie> || std::is_same_v<T, Plant> || std::is_same_v<T, Projectile>)
				AppendFieldWithSync(aOut, PORTABLE_FIELD_THREEPEATER_KELP_COMBAT,
					[&](PortableSaveContext& c){ SyncThreepeaterKelpCombat(c, anItem); });
			if constexpr (std::is_same_v<T, Zombie> || std::is_same_v<T, Plant>)
				AppendFieldWithSync(aOut, PORTABLE_FIELD_SPIKEWEED_COMBAT,
					[&](PortableSaveContext& c){ SyncSpikeweedCombat(c, anItem); });
			if constexpr (std::is_same_v<T, Zombie> || std::is_same_v<T, Plant> || std::is_same_v<T, Projectile>)
				AppendFieldWithSync(aOut, PORTABLE_FIELD_TORCHWOOD_TALLNUT_COMBAT,
					[&](PortableSaveContext& c){ SyncTorchwoodTallnutCombat(c, anItem); });
			if constexpr (std::is_same_v<T, Zombie> || std::is_same_v<T, Plant> || std::is_same_v<T, Projectile>)
				AppendFieldWithSync(aOut, PORTABLE_FIELD_SEASHROOM_PLANTERN_COMBAT,
					[&](PortableSaveContext& c){ SyncSeashroomPlanternCombat(c, anItem); });
			if constexpr (std::is_same_v<T, Zombie> || std::is_same_v<T, Projectile>)
				AppendFieldWithSync(aOut, PORTABLE_FIELD_CACTUS_BLOVER_COMBAT,
					[&](PortableSaveContext& c){ SyncCactusBloverCombat(c, anItem); });
			if constexpr (std::is_same_v<T, Zombie> || std::is_same_v<T, Plant> || std::is_same_v<T, Projectile>)
				AppendFieldWithSync(aOut, PORTABLE_FIELD_SPLITPEA_STARFRUIT_COMBAT,
					[&](PortableSaveContext& c){ SyncSplitPeaStarfruitCombat(c, anItem); });
			if constexpr (std::is_same_v<T, Projectile>)
				if (anItem.mProjectileType == ProjectileType::PROJECTILE_MAGNET_SCRAP)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_MAGNET_SCRAP, [&](PortableSaveContext& c){ c.SyncInt32(anItem.mMagnetScrapDamage); });
			if constexpr (std::is_same_v<T, Plant> || std::is_same_v<T, Projectile>)
				AppendFieldWithSync(aOut, PORTABLE_FIELD_CABBAGE_FLOWERPOT,
					[&](PortableSaveContext& c){ SyncCabbageFlowerPotCombat(c, anItem); });
			if constexpr (std::is_same_v<T, Plant>)
				if (anItem.caffeineTimer > 0 || anItem.mSeedType == SEED_INSTANT_COFFEE)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_CAFFEINE, [&](PortableSaveContext& c){ SyncCaffeine(c, anItem); });
			if constexpr (std::is_same_v<T, Plant> || std::is_same_v<T, Zombie> || std::is_same_v<T, Projectile>)
			{
				bool aHasGarlicState;
				if constexpr (std::is_same_v<T, Plant>)
					aHasGarlicState = anItem.mSeedType == SEED_GARLIC;
				else if constexpr (std::is_same_v<T, Zombie>)
					aHasGarlicState = anItem.mGarlicWeakTimer > 0;
				else
					aHasGarlicState = anItem.mIsRicochet;
				if (aHasGarlicState)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_GARLIC_COMBAT, [&](PortableSaveContext& c){ SyncGarlicCombat(c, anItem); });
			}
			if constexpr (std::is_same_v<T, Plant>)
				if (anItem.mSeedType == SEED_MELONPULT)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_MELON_COMBAT, [&](PortableSaveContext& c){ SyncMelonCombat(c, anItem); });
			if constexpr (std::is_same_v<T, Projectile>)
				if (anItem.mProjectileType == ProjectileType::PROJECTILE_MELON)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_MELON_COMBAT, [&](PortableSaveContext& c){ SyncMelonCombat(c, anItem); });
			if constexpr (std::is_same_v<T, Plant>)
			{
				if (anItem.mSeedType == SEED_IMITATER || anItem.mIsImitaterBoosted)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_IMITATER_COMBAT, [&](PortableSaveContext& c){ SyncImitaterCombat(c, anItem); });
				if (anItem.mPlantedSunCost > 0)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_PLANT_SUN_COST, [&](PortableSaveContext& c){ c.SyncInt32(anItem.mPlantedSunCost); });
			}
			if constexpr (std::is_same_v<T, Projectile>)
				if (anItem.mFromBoostedImitater)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_IMITATER_COMBAT, [&](PortableSaveContext& c){ SyncImitaterCombat(c, anItem); });
			if constexpr (std::is_same_v<T, Plant>)
				if (anItem.mSeedType == SEED_TWINSUNFLOWER || (anItem.mSeedType == SEED_SUNSHROOM && anItem.mSunProductionRoundCounter > 0))
					AppendFieldWithSync(aOut, PORTABLE_FIELD_GATLING_TWIN_COMBAT, [&](PortableSaveContext& c){ SyncGatlingTwinCombat(c, anItem); });
			if constexpr (std::is_same_v<T, Projectile>)
				if (anItem.mGatlingSpeedPercent > 0 || anItem.mGatlingTailDamagePercent > 0)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_GATLING_TWIN_COMBAT, [&](PortableSaveContext& c){ SyncGatlingTwinCombat(c, anItem); });
			if constexpr (std::is_same_v<T, Plant>)
				if (anItem.mSeedType == SEED_GLOOMSHROOM || anItem.mSeedType == SEED_CATTAIL)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_GLOOM_CATTAIL_COMBAT, [&](PortableSaveContext& c){ SyncGloomCattailCombat(c, anItem); });
			if constexpr (std::is_same_v<T, Projectile>)
				if (anItem.mCattailSpikeSpeedPercent > 0)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_GLOOM_CATTAIL_COMBAT, [&](PortableSaveContext& c){ SyncGloomCattailCombat(c, anItem); });
			if constexpr (std::is_same_v<T, Plant>)
				if (anItem.mSeedType == SEED_SPIKEROCK || anItem.mSeedType == SEED_COBCANNON)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_SPIKEROCK_COB_COMBAT, [&](PortableSaveContext& c){ SyncSpikeRockCobCombat(c, anItem); });
			if constexpr (std::is_same_v<T, Projectile>)
				if (anItem.mCobFlightReducePercent > 0)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_SPIKEROCK_COB_COMBAT, [&](PortableSaveContext& c){ SyncSpikeRockCobCombat(c, anItem); });
			if constexpr (std::is_same_v<T, Plant>)
				if (anItem.mWallnutThornsDamage > 0 || anItem.mWallnutThornsCooldown > 0)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_WALLNUT_THORNS, [&](PortableSaveContext& c){ SyncWallnutThorns(c, anItem); });
			if constexpr (std::is_same_v<T, Plant>)
			{
				if (anItem.mSunCritMisses > 0 || anItem.mCriticalRhythmTicks > 0)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_PLANT_CRITICAL_STATE, [&](PortableSaveContext& c){ SyncPlantCriticalState(c, anItem); });
				if (anItem.mSunCritChargePercent > 0)
					AppendFieldWithSync(aOut, PORTABLE_FIELD_PLANT_SUN_CRIT_CHARGE,
						[&](PortableSaveContext& c){ c.SyncInt32(anItem.mSunCritChargePercent); });
			}
		},
		[&](uint32_t aFieldId, const uint8_t* aData, size_t aSize, T& anItem)
		{
			switch (aFieldId)
			{
			case 1U:
				if constexpr (std::is_base_of_v<GameObject, T>)
					ReadGameObjectField(aData, aSize, anItem);
				break;
			case PORTABLE_FIELD_TAIL:
				ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ theTailSync(c, anItem); });
				break;
			case PORTABLE_FIELD_PLANT_STAR_COMBAT:
				if constexpr (std::is_same_v<T, Zombie>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c)
					{
						c.SyncFloat(aLegacyFreezeMeter);
						c.SyncInt32(aLegacyFreezeImmune);
						c.SyncInt32(aLegacyFreezeDecay);
						uint32_t aLegacySporeStacks = 0;
						c.SyncUInt32(aLegacySporeStacks);
						if (!aHasElement)
							anItem.mSporeStacks = static_cast<uint8_t>(std::min(aLegacySporeStacks, 5U));
					}))
						theContext.mFailed = true;
				}
				else if constexpr (!std::is_same_v<TCombatSync, std::nullptr_t>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ theCombatSync(c, anItem); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_REED:
				if constexpr (std::is_same_v<T, Plant>)
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ SyncReed(c, anItem); }))
						theContext.mFailed = true;
				break;
			case PORTABLE_FIELD_SNAPDRAGON:
				if constexpr (std::is_same_v<T, Plant>)
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){
						SyncSnapdragon(c, theBoard, static_cast<PlantID>(theDataArray.DataArrayGetID(&anItem)));
					}))
						theContext.mFailed = true;
				break;
			case PORTABLE_FIELD_BONK:
				if constexpr (std::is_same_v<T, Plant> || std::is_same_v<T, Zombie>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ SyncBonk(c, anItem); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_PRIMAL_ROCK:
				if constexpr (std::is_same_v<T, Zombie>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ c.SyncInt32(anItem.primalControlCooldown); }))
						theContext.mFailed = true;
					anItem.primalControlCooldown = std::clamp(anItem.primalControlCooldown, 0, 60000);
				}
				else if constexpr (std::is_same_v<T, Projectile>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ c.SyncBool(anItem.mSpikedRock); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_PROJECTILE_PORTAL:
				if constexpr (std::is_same_v<T, Projectile>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ SyncProjectilePortal(c, anItem); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_ICEBERG_MIST:
				if constexpr (std::is_same_v<T, Zombie>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ SyncIcebergFields(c, anItem); }))
						theContext.mFailed = true;
				}
				else if constexpr (std::is_same_v<T, Plant>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ c.SyncBool(anItem.mIcebergHit); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_MUSHROOM_COMBAT:
				if constexpr (std::is_same_v<T, Zombie>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ SyncZombieMushroomCombat(c, anItem); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_LEGACY_BURN:
				if constexpr (std::is_same_v<T, Zombie>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ ReadLegacyZombieBurn(c, aLegacyBurn); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_ZOMBIE_ARMOR_XP:
				if constexpr (std::is_same_v<T, Zombie>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ c.SyncInt32(anItem.mInitialArmorExperience); }) ||
						anItem.mInitialArmorExperience < 0 || anItem.mInitialArmorExperience > 110 || anItem.mInitialArmorExperience % 10 != 0)
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_NEWSPAPER_BITE:
				if constexpr (std::is_same_v<T, Zombie>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ SyncNewspaperBite(c, anItem); }) ||
						anItem.mNewspaperBiteStacks < 0 || anItem.mNewspaperBiteStacks > 100000 ||
						!std::isfinite(anItem.mNewspaperBiteProgress) ||
						anItem.mNewspaperBiteProgress < 0.0f || anItem.mNewspaperBiteProgress > 1.0f)
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_VASE_ARMOR:
				if constexpr (std::is_same_v<T, GridItem>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ SyncVaseArmor(c, anItem); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_ZOMBIE_ARMOR:
				if constexpr (std::is_same_v<T, Zombie>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ SyncZombieArmor(c, anItem); }) ||
						anItem.mExtraHelmHealth < 0 || anItem.mExtraHelmHealth > Zombie::LayeredHelmHealth(anItem.mExtraHelmType))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_ELEMENT:
				if constexpr (std::is_same_v<T, Zombie>)
				{
					aHasElement = true;
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ SyncZombieElement(c, anItem); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_ELEMENT_SLOTS:
				if constexpr (std::is_same_v<T, Zombie>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ SyncZombieElementSlots(c, anItem); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_ELEMENT_REACTIONS:
				if constexpr (std::is_same_v<T, Zombie>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ SyncZombieReactions(c, anItem.mElementReactions); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_ELEMENT_RESISTANCE:
				if constexpr (std::is_same_v<T, Zombie>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ SyncElementResistance(c, anItem.mElementResistance); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_ELECTRIC_CHAR:
				if constexpr (std::is_same_v<T, Zombie>)
				{
					auto& timer = anItem.mElectricCharTimer;
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ c.SyncInt32(timer); }) ||
						timer <= 0 || timer > Zombie::ElectricCharTicks)
						theContext.mFailed = true;
					else
						anItem.mElectricCharred = true;
				}
				break;
			case PORTABLE_FIELD_SHOCK_COOLDOWN:
				if constexpr (std::is_same_v<T, Zombie>)
				{
					auto& aTimer = anItem.mElementReactions.mShockCdTimer;
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ c.SyncInt32(aTimer); }) ||
						aTimer < 0 || aTimer > ZombieElementReactions::MaxShockCdTicks)
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_PROJECTILE_FAMILY:
				if constexpr (std::is_same_v<T, Projectile>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ SyncProjectileFamily(c, anItem); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_EXPLORER_V1:
				if constexpr (std::is_same_v<T, Zombie>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ SyncExplorer(c, anItem); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_ZOMBIE_THROW:
				if constexpr (std::is_same_v<T, Zombie>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ SyncZombieThrow(c, anItem); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_BOSS_FIREBALLS:
				if constexpr (std::is_same_v<T, Zombie>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ SyncBossFireballs(c, anItem); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_ZOMBIE_MOVEMENT_MECHANICS:
				if constexpr (std::is_same_v<T, Zombie>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ SyncZombieMovementMechanics(c, anItem); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_BASKETBALL_TARGET:
				if constexpr (std::is_same_v<T, Projectile>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ SyncEnumU32(c, anItem.mBasketballPlantTarget); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_HYPNO_SNAPSHOT:
				if constexpr (std::is_same_v<T, Zombie>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ SyncZombieHypnoSnapshot(c, anItem); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_BUNGEE_PAYLOAD:
				if constexpr (std::is_same_v<T, Zombie>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c) {
						SyncEnumU32(c, anItem.mBungeePayloadID);
						c.SyncBool(anItem.mAirdropped);
					}))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_PROJECTILE_SOURCE_SEAT:
				if constexpr (std::is_same_v<T, Projectile>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ c.SyncInt32(anItem.mSourceSeat); }) ||
						(anItem.mSourceSeat != -1 && (anItem.mSourceSeat < 1 || anItem.mSourceSeat > 4)))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_FRIENDLY_ICE:
				if constexpr (std::is_same_v<T, Plant>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){
						c.SyncBytes(&anItem.mFrostRailMissCount, sizeof(anItem.mFrostRailMissCount));
					}) || anItem.mFrostRailMissCount > 9)
						theContext.mFailed = true;
				}
				if constexpr (std::is_same_v<T, Projectile>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ SyncFriendlyIceProjectile(c, anItem); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_REFLECTED_PROJECTILE:
				if constexpr (std::is_same_v<T, Projectile>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ SyncReflectedProjectile(c, anItem); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_REFLECTED_STATUS:
				if constexpr (std::is_same_v<T, Plant> || std::is_same_v<T, Zombie>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){
						if constexpr (std::is_same_v<T, Zombie>)
						{
							c.SyncInt32(anItem.mDoorReflectionHits);
							if (anItem.mDoorReflectionHits < 0 || anItem.mDoorReflectionHits >= 1000 ||
								(anItem.mDoorReflectionHits > 0 && anItem.mShieldType != SHIELDTYPE_DOOR))
								c.mFailed = true;
						}
						SyncReflectedStatus(c, anItem.mReflectedStatus);
					}))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_PROJECTILE_WAVE:
				if constexpr (std::is_same_v<T, Projectile>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ SyncProjectileWave(c, anItem); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_PROJECTILE_PEA_BARRAGE:
				if constexpr (std::is_same_v<T, Projectile>)
				{
					const size_t aLegacySize = (2 + anItem.mBarrageHitIds.size()) * sizeof(uint32_t);
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c)
						{ SyncPeaBarrageProjectile(c, anItem, aSize > aLegacySize); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_PROJECTILE_SOURCE_STATS:
				if constexpr (std::is_same_v<T, Projectile>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ SyncProjectileSourceStats(c, anItem); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_THREEPEATER_KELP_COMBAT:
				if constexpr (std::is_same_v<T, Zombie> || std::is_same_v<T, Plant> || std::is_same_v<T, Projectile>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ SyncThreepeaterKelpCombat(c, anItem); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_SPIKEWEED_COMBAT:
				if constexpr (std::is_same_v<T, Zombie> || std::is_same_v<T, Plant>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ SyncSpikeweedCombat(c, anItem); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_TORCHWOOD_TALLNUT_COMBAT:
				if constexpr (std::is_same_v<T, Zombie> || std::is_same_v<T, Plant> || std::is_same_v<T, Projectile>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ SyncTorchwoodTallnutCombat(c, anItem); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_SEASHROOM_PLANTERN_COMBAT:
				if constexpr (std::is_same_v<T, Zombie> || std::is_same_v<T, Plant> || std::is_same_v<T, Projectile>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ SyncSeashroomPlanternCombat(c, anItem); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_CACTUS_BLOVER_COMBAT:
				if constexpr (std::is_same_v<T, Zombie> || std::is_same_v<T, Projectile>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ SyncCactusBloverCombat(c, anItem); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_SPLITPEA_STARFRUIT_COMBAT:
				if constexpr (std::is_same_v<T, Zombie> || std::is_same_v<T, Plant> || std::is_same_v<T, Projectile>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ SyncSplitPeaStarfruitCombat(c, anItem); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_MAGNET_SCRAP:
				if constexpr (std::is_same_v<T, Projectile>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ c.SyncInt32(anItem.mMagnetScrapDamage); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_CABBAGE_FLOWERPOT:
				if constexpr (std::is_same_v<T, Plant> || std::is_same_v<T, Projectile>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ SyncCabbageFlowerPotCombat(c, anItem); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_CAFFEINE:
				if constexpr (std::is_same_v<T, Plant>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ SyncCaffeine(c, anItem); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_GARLIC_COMBAT:
				if constexpr (std::is_same_v<T, Plant> || std::is_same_v<T, Zombie> || std::is_same_v<T, Projectile>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ SyncGarlicCombat(c, anItem); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_MELON_COMBAT:
				if constexpr (std::is_same_v<T, Plant> || std::is_same_v<T, Projectile>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ SyncMelonCombat(c, anItem); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_IMITATER_COMBAT:
				if constexpr (std::is_same_v<T, Plant> || std::is_same_v<T, Projectile>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ SyncImitaterCombat(c, anItem); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_PLANT_SUN_COST:
				if constexpr (std::is_same_v<T, Plant>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ c.SyncInt32(anItem.mPlantedSunCost); }) ||
						anItem.mPlantedSunCost < 0)
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_GATLING_TWIN_COMBAT:
				if constexpr (std::is_same_v<T, Plant> || std::is_same_v<T, Projectile>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ SyncGatlingTwinCombat(c, anItem); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_GLOOM_CATTAIL_COMBAT:
				if constexpr (std::is_same_v<T, Plant> || std::is_same_v<T, Projectile>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ SyncGloomCattailCombat(c, anItem); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_SPIKEROCK_COB_COMBAT:
				if constexpr (std::is_same_v<T, Plant> || std::is_same_v<T, Projectile>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ SyncSpikeRockCobCombat(c, anItem); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_PLANT_SUN_CRIT_CHARGE:
				if constexpr (std::is_same_v<T, Plant>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ c.SyncInt32(anItem.mSunCritChargePercent); }))
						theContext.mFailed = true;
					anItem.mSunCritChargePercent = std::clamp(anItem.mSunCritChargePercent, 0, 99);
				}
				break;
			case PORTABLE_FIELD_PLANT_CRITICAL_STATE:
				if constexpr (std::is_same_v<T, Plant>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ SyncPlantCriticalState(c, anItem); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_WALLNUT_THORNS:
				if constexpr (std::is_same_v<T, Plant>)
				{
					if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ SyncWallnutThorns(c, anItem); }))
						theContext.mFailed = true;
				}
				break;
			case PORTABLE_FIELD_GROUND_ARMOR:
				if constexpr (std::is_same_v<T, GridItem>)
				{
					if (anItem.mGridItemType == GridItemType::GRIDITEM_GROUND_ARMOR)
					{
						if (!ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& c){ SyncGroundArmorPortable(c, anItem); }))
							theContext.mFailed = true;
					}
				}
				break;
			default: break;
			}
		},
		[&](T& anItem)
		{
			if constexpr (std::is_same_v<T, Projectile>)
			{
				// Keep lances saved by earlier barrage builds on the ice blast path.
				if (anItem.IsIceLance() && anItem.mGroundPea)
				{
					anItem.mGroundPea = false;
					anItem.mBarrageHitsLeft = 0;
					anItem.mBarrageHitIds.fill(ZOMBIEID_NULL);
					anItem.mDamageCrit.fixedRoll = PlantDamageCritSnapshot::UnsetRoll;
				}
			}
			if constexpr (std::is_same_v<T, Zombie>)
			{
				if (anItem.mElectricCharred && (anItem.mZombiePhase != PHASE_ZOMBIE_BURNED ||
					anItem.mHasHead || anItem.mMoweredReanimID == REANIMATIONID_NULL))
					theContext.mFailed = true;
				if (!aHasElement)
					anItem.mElement = MigrateLegacyElement(anItem.mIceTrapCounter, aLegacyFreezeMeter,
						aLegacyFreezeImmune, aLegacyFreezeDecay, aLegacyBurn);
				else if (!theContext.mFailed)
					anItem.LimitRestoredPoisonDamage();
				aLegacyFreezeMeter = 0.0f;
				aLegacyFreezeImmune = 0;
				aLegacyFreezeDecay = 0;
				aLegacyBurn = {};
				aHasElement = false;
			}
		});
}

// Field IDs for Board base: These IDs are part of the on-disk format and must NOT be renumbered.
enum BoardBaseFieldId : uint32_t
{
	BOARD_FIELD_PAUSED = 1,
	BOARD_FIELD_GRID_SQUARE_TYPE,
	BOARD_FIELD_GRID_CEL_LOOK,
	BOARD_FIELD_GRID_CEL_OFFSET,
	BOARD_FIELD_GRID_CEL_FOG,
	BOARD_FIELD_ENABLE_GRAVESTONES,
	BOARD_FIELD_SPECIAL_GRAVESTONE_X,
	BOARD_FIELD_SPECIAL_GRAVESTONE_Y,
	BOARD_FIELD_FOG_OFFSET,
	BOARD_FIELD_FOG_BLOWN_COUNTDOWN,
	BOARD_FIELD_PLANT_ROW,
	BOARD_FIELD_WAVE_ROW_GOT_LAWN_MOWERED,
	BOARD_FIELD_BONUS_LAWN_MOWERS_REMAINING,
	BOARD_FIELD_ICE_MIN_X,
	BOARD_FIELD_ICE_TIMER,
	BOARD_FIELD_ICE_PARTICLE_ID,
	BOARD_FIELD_ROW_PICKING_ARRAY,
	BOARD_FIELD_ZOMBIES_IN_WAVE,
	BOARD_FIELD_ZOMBIE_ALLOWED,
	BOARD_FIELD_SUN_COUNTDOWN,
	BOARD_FIELD_NUM_SUNS_FALLEN,
	BOARD_FIELD_SHAKE_COUNTER,
	BOARD_FIELD_SHAKE_AMOUNT_X,
	BOARD_FIELD_SHAKE_AMOUNT_Y,
	BOARD_FIELD_BACKGROUND,
	BOARD_FIELD_LEVEL,
	BOARD_FIELD_SOD_POSITION,
	BOARD_FIELD_PREV_MOUSE_X,
	BOARD_FIELD_PREV_MOUSE_Y,
	BOARD_FIELD_SUN_MONEY,
	BOARD_FIELD_NUM_WAVES,
	BOARD_FIELD_MAIN_COUNTER,
	BOARD_FIELD_EFFECT_COUNTER,
	BOARD_FIELD_DRAW_COUNT,
	BOARD_FIELD_RISE_FROM_GRAVE_COUNTER,
	BOARD_FIELD_OUT_OF_MONEY_COUNTER,
	BOARD_FIELD_CURRENT_WAVE,
	BOARD_FIELD_TOTAL_SPAWNED_WAVES,
	BOARD_FIELD_TUTORIAL_STATE,
	BOARD_FIELD_TUTORIAL_PARTICLE_ID,
	BOARD_FIELD_TUTORIAL_TIMER,
	BOARD_FIELD_LAST_BUNGEE_WAVE,
	BOARD_FIELD_ZOMBIE_HEALTH_TO_NEXT_WAVE,
	BOARD_FIELD_ZOMBIE_HEALTH_WAVE_START,
	BOARD_FIELD_ZOMBIE_COUNTDOWN,
	BOARD_FIELD_ZOMBIE_COUNTDOWN_START,
	BOARD_FIELD_HUGE_WAVE_COUNTDOWN,
	BOARD_FIELD_HELP_DISPLAYED,
	BOARD_FIELD_HELP_INDEX,
	BOARD_FIELD_FINAL_BOSS_KILLED,
	BOARD_FIELD_SHOW_SHOVEL,
	BOARD_FIELD_COIN_BANK_FADE_COUNT,
	BOARD_FIELD_DEBUG_TEXT_MODE,
	BOARD_FIELD_LEVEL_COMPLETE,
	BOARD_FIELD_BOARD_FADE_OUT_COUNTER,
	BOARD_FIELD_NEXT_SURVIVAL_STAGE_COUNTER,
	BOARD_FIELD_SCORE_NEXT_MOWER_COUNTER,
	BOARD_FIELD_LEVEL_AWARD_SPAWNED,
	BOARD_FIELD_PROGRESS_METER_WIDTH,
	BOARD_FIELD_FLAG_RAISE_COUNTER,
	BOARD_FIELD_ICE_TRAP_COUNTER,
	BOARD_FIELD_BOARD_RAND_SEED,
	BOARD_FIELD_POOL_SPARKLY_PARTICLE_ID,
	BOARD_FIELD_FWOOSH_ID,
	BOARD_FIELD_FWOOSH_COUNTDOWN,
	BOARD_FIELD_TIME_STOP_COUNTER,
	BOARD_FIELD_DROPPED_FIRST_COIN,
	BOARD_FIELD_FINAL_WAVE_SOUND_COUNTER,
	BOARD_FIELD_COB_CANNON_CURSOR_DELAY_COUNTER,
	BOARD_FIELD_COB_CANNON_MOUSE_X,
	BOARD_FIELD_COB_CANNON_MOUSE_Y,
	BOARD_FIELD_KILLED_YETI,
	BOARD_FIELD_MUSTACHE_MODE,
	BOARD_FIELD_SUPER_MOWER_MODE,
	BOARD_FIELD_FUTURE_MODE,
	BOARD_FIELD_PINATA_MODE,
	BOARD_FIELD_DANCE_MODE,
	BOARD_FIELD_DAISY_MODE,
	BOARD_FIELD_SUKHBIR_MODE,
	BOARD_FIELD_PREV_BOARD_RESULT,
	BOARD_FIELD_TRIGGERED_LAWN_MOWERS,
	BOARD_FIELD_PLAY_TIME_ACTIVE_LEVEL,
	BOARD_FIELD_PLAY_TIME_INACTIVE_LEVEL,
	BOARD_FIELD_MAX_SUN_PLANTS,
	BOARD_FIELD_START_DRAW_TIME,
	BOARD_FIELD_INTERVAL_DRAW_TIME,
	BOARD_FIELD_INTERVAL_DRAW_COUNT_START,
	BOARD_FIELD_MIN_FPS,
	BOARD_FIELD_PRELOAD_TIME,
	BOARD_FIELD_GAME_ID,
	BOARD_FIELD_GRAVES_CLEARED,
	BOARD_FIELD_PLANTS_EATEN,
	BOARD_FIELD_PLANTS_SHOVELED,
	BOARD_FIELD_PEA_SHOOTER_USED,
	BOARD_FIELD_CATAPULT_PLANTS_USED,
	BOARD_FIELD_MUSHROOM_AND_COFFEE_BEANS_ONLY,
	BOARD_FIELD_MUSHROOMS_USED,
	BOARD_FIELD_LEVEL_COINS_COLLECTED,
	BOARD_FIELD_GARGANTUARS_KILLS_BY_CORN_COB,
	BOARD_FIELD_COINS_COLLECTED,
	BOARD_FIELD_DIAMONDS_COLLECTED,
	BOARD_FIELD_POTTED_PLANTS_COLLECTED,
	BOARD_FIELD_CHOCOLATE_COLLECTED,
	BOARD_FIELD_NEXT_WAVE_COOLDOWN,
	BOARD_FIELD_NEXT_BURST_ID,
	BOARD_FIELD_DOOM_RADIATION,
	BOARD_FIELD_MELTED_ICE_COLUMNS,
	BOARD_FIELD_BLOVER_HASTE,
	BOARD_FIELD_ELEMENT_MIST,
	BOARD_FIELD_FRIENDLY_ICE,
	BOARD_FIELD_HOARDING_COIN_REMAINDER,
	BOARD_FIELD_SUPER_GLOVE_COOLDOWN,
	BOARD_FIELD_RETIRED_REFLECTED_ICE,
	BOARD_FIELD_CUSTOM_WAVE_SPAWNS,
	BOARD_FIELD_WATERWAY_TRACKS,
	BOARD_FIELD_BONUS_SEED_SLOT,
    BOARD_FIELD_FLOWER_DISCOUNT,
    BOARD_FIELD_COUNT
};

struct BoardBaseFieldEntry
{
	uint32_t	mFieldId;
	void		(*mSync)(PortableSaveContext&, Board*);
};

static void SyncFriendlyIce(PortableSaveContext& theContext, Board* theBoard)
{
	theContext.SyncUInt64(theBoard->mFriendlyIceOrder);
	for (auto& aRow : theBoard->mFriendlyIce)
		for (auto& aSegment : aRow)
		{
			theContext.SyncFloat(aSegment.startX);
			theContext.SyncFloat(aSegment.endX);
			theContext.SyncInt32(aSegment.timer);
			theContext.SyncBool(aSegment.growing);
			theContext.SyncUInt32(aSegment.ownerProjectileId);
			theContext.SyncUInt64(aSegment.order);
			if (theContext.mReading &&
				(!std::isfinite(aSegment.startX) || !std::isfinite(aSegment.endX) ||
					aSegment.startX < 0.0f || aSegment.endX < 0.0f || aSegment.startX > WIDE_BOARD_WIDTH ||
					aSegment.endX > WIDE_BOARD_WIDTH || aSegment.endX < aSegment.startX ||
					aSegment.timer < 0 || aSegment.timer > Board::FriendlyIceLifetime ||
					aSegment.growing != (aSegment.ownerProjectileId != 0) ||
					(aSegment.growing && aSegment.timer != Board::FriendlyIceLifetime) ||
					aSegment.order > theBoard->mFriendlyIceOrder))
				theContext.mFailed = true;
		}
}

static void SyncElementMist(PortableSaveContext& theContext, Board* theBoard)
{
	auto& aFields = theBoard->mElementMistFields;
	uint32_t aCount = static_cast<uint32_t>(aFields.size());
	theContext.SyncUInt32(aCount);
	if (theContext.mReading)
	{
		if (aCount > MAX_GRID_SIZE_X * MAX_GRID_SIZE_Y)
		{
			theContext.mFailed = true;
			return;
		}
		aFields.resize(aCount);
	}
	bool aSeen[MAX_GRID_SIZE_X][MAX_GRID_SIZE_Y]{};
	for (auto& aField : aFields)
	{
		theContext.SyncInt32(aField.col);
		theContext.SyncInt32(aField.row);
		theContext.SyncInt32(aField.ticks);
		if (!theContext.mReading || theContext.mFailed)
			continue;
		if (aField.col < 0 || aField.col >= MAX_GRID_SIZE_X || aField.row < 0 || aField.row >= MAX_GRID_SIZE_Y ||
			aField.ticks <= 0 || aField.ticks > ZombieElementComponent::MistDuration || aSeen[aField.col][aField.row])
		{
			theContext.mFailed = true;
			return;
		}
		aSeen[aField.col][aField.row] = true;
	}
}

static void SyncDoomRadiation(PortableSaveContext& theContext, Board* theBoard)
{
	auto SyncField = [&](DoomRadiationField& theField)
	{
		theContext.SyncInt32(theField.mCenterRow);
		theContext.SyncInt32(theField.mCenterCol);
		theContext.SyncInt32(theField.mRemainingTimer);
		theContext.SyncInt32(theField.mTickTimer);
		theContext.SyncInt32(theField.mOwnerPlayerId);
		theContext.SyncInt64(theField.mDamageBonusPercent);
	};

	uint32_t aCount = static_cast<uint32_t>(theBoard->mDoomRadiationFields.size());
	theContext.SyncUInt32(aCount);
	if (!theContext.mReading)
	{
		for (auto& aField : theBoard->mDoomRadiationFields)
			SyncField(aField);
		return;
	}

	if (aCount > theBoard->mPlants.mMaxSize)
		return;
	std::vector<DoomRadiationField> aFields;
	for (uint32_t i = 0; i < aCount && !theContext.mFailed; ++i)
	{
		DoomRadiationField aField{};
		SyncField(aField);
		if (aField.mCenterRow >= 0 && aField.mCenterRow < MAX_GRID_SIZE_Y &&
			aField.mCenterCol >= 0 && aField.mCenterCol < MAX_GRID_SIZE_X &&
			aField.mRemainingTimer > 0 && aField.mRemainingTimer <= DoomShroomRadiation::Duration &&
			aField.mTickTimer > 0 && aField.mTickTimer <= DoomShroomRadiation::TickInterval)
			aFields.push_back(aField);
	}
	if (!theContext.mFailed)
		theBoard->mDoomRadiationFields = std::move(aFields);
}

// Single source of truth for Board base fields: field order is the write order.
static void SyncCustomWaveSpawns(PortableSaveContext& theContext, Board* theBoard)
{
	auto& waves = theBoard->mCustomWaveSpawns;
	uint32_t waveCount = static_cast<uint32_t>(std::min<size_t>(waves.size(), MAX_ZOMBIE_WAVES));
	theContext.SyncUInt32(waveCount);
	if (theContext.mFailed || waveCount > MAX_ZOMBIE_WAVES)
	{
		theContext.mFailed = true;
		return;
	}
	if (theContext.mReading)
		waves.resize(waveCount);

	for (uint32_t waveIndex = 0; waveIndex < waveCount; ++waveIndex)
	{
		auto& wave = waves[waveIndex];
		uint32_t spawnCount = static_cast<uint32_t>(std::min<size_t>(wave.size(), MAX_ZOMBIES_IN_WAVE - 1));
		theContext.SyncUInt32(spawnCount);
		if (theContext.mFailed || spawnCount >= MAX_ZOMBIES_IN_WAVE)
		{
			theContext.mFailed = true;
			return;
		}
		if (theContext.mReading)
			wave.resize(spawnCount);

		for (uint32_t spawnIndex = 0; spawnIndex < spawnCount; ++spawnIndex)
		{
			auto& spawn = wave[spawnIndex];
			SyncEnum32(theContext, spawn.kind);
			SyncEnum32(theContext, spawn.helm);
			SyncEnum32(theContext, spawn.extraHelm);
			SyncEnum32(theContext, spawn.shield);
			if (theContext.mReading && (theContext.mFailed ||
				spawn.kind < ZOMBIE_NORMAL || spawn.kind >= NUM_ZOMBIE_TYPES ||
				spawn.helm < HELMTYPE_NONE || spawn.helm > HELMTYPE_TALLNUT ||
				spawn.extraHelm < HELMTYPE_NONE || spawn.extraHelm > HELMTYPE_TALLNUT ||
				spawn.shield < SHIELDTYPE_NONE || spawn.shield > SHIELDTYPE_LADDER))
			{
				theContext.mFailed = true;
				return;
			}
		}
	}
}

static constexpr BoardBaseFieldEntry gBoardBaseFields[] = {
	{ BOARD_FIELD_PAUSED, [](PortableSaveContext& c, Board* theBoard){ c.SyncBool(theBoard->mPaused); } },
	{ BOARD_FIELD_GRID_SQUARE_TYPE, [](PortableSaveContext& c, Board* theBoard){ SyncEnum32Array(c, &theBoard->mGridSquareType[0][0], MAX_GRID_SIZE_X * MAX_GRID_SIZE_Y); } },
	{ BOARD_FIELD_GRID_CEL_LOOK, [](PortableSaveContext& c, Board* theBoard){ SyncInt32Array(c, &theBoard->mGridCelLook[0][0], MAX_GRID_SIZE_X * MAX_GRID_SIZE_Y); } },
	{ BOARD_FIELD_GRID_CEL_OFFSET, [](PortableSaveContext& c, Board* theBoard){ SyncInt32Array(c, &theBoard->mGridCelOffset[0][0][0], MAX_GRID_SIZE_X * MAX_GRID_SIZE_Y * 2); } },
	{ BOARD_FIELD_GRID_CEL_FOG, [](PortableSaveContext& c, Board* theBoard){ SyncInt32Array(c, &theBoard->mGridCelFog[0][0], MAX_GRID_SIZE_X * (MAX_GRID_SIZE_Y + 1)); } },
	{ BOARD_FIELD_ENABLE_GRAVESTONES, [](PortableSaveContext& c, Board* theBoard){ c.SyncBool(theBoard->mEnableGraveStones); } },
	{ BOARD_FIELD_SPECIAL_GRAVESTONE_X, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mSpecialGraveStoneX); } },
	{ BOARD_FIELD_SPECIAL_GRAVESTONE_Y, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mSpecialGraveStoneY); } },
	{ BOARD_FIELD_FOG_OFFSET, [](PortableSaveContext& c, Board* theBoard){ c.SyncFloat(theBoard->mFogOffset); } },
	{ BOARD_FIELD_FOG_BLOWN_COUNTDOWN, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mFogBlownCountDown); } },
	{ BOARD_FIELD_PLANT_ROW, [](PortableSaveContext& c, Board* theBoard){ SyncEnum32Array(c, &theBoard->mPlantRow[0], MAX_GRID_SIZE_Y); } },
	{ BOARD_FIELD_WAVE_ROW_GOT_LAWN_MOWERED, [](PortableSaveContext& c, Board* theBoard){ SyncInt32Array(c, &theBoard->mWaveRowGotLawnMowered[0], MAX_GRID_SIZE_Y); } },
	{ BOARD_FIELD_BONUS_LAWN_MOWERS_REMAINING, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mBonusLawnMowersRemaining); } },
	{ BOARD_FIELD_ICE_MIN_X, [](PortableSaveContext& c, Board* theBoard){ SyncInt32Array(c, &theBoard->mIceMinX[0], MAX_GRID_SIZE_Y); } },
	{ BOARD_FIELD_ICE_TIMER, [](PortableSaveContext& c, Board* theBoard){ SyncInt32Array(c, &theBoard->mIceTimer[0], MAX_GRID_SIZE_Y); } },
	{ BOARD_FIELD_ICE_PARTICLE_ID, [](PortableSaveContext& c, Board* theBoard){ SyncEnumU32Array(c, &theBoard->mIceParticleID[0], MAX_GRID_SIZE_Y); } },
	{ BOARD_FIELD_ROW_PICKING_ARRAY, [](PortableSaveContext& c, Board* theBoard){ SyncPvzpSmoothArrayList(c, &theBoard->mRowPickingArray[0], MAX_GRID_SIZE_Y); } },
	{ BOARD_FIELD_ZOMBIES_IN_WAVE, [](PortableSaveContext& c, Board* theBoard){ SyncEnum32Array(c, &theBoard->mZombiesInWave[0][0], MAX_ZOMBIE_WAVES * MAX_ZOMBIES_IN_WAVE); } },
	{ BOARD_FIELD_ZOMBIE_ALLOWED, [](PortableSaveContext& c, Board* theBoard){ SyncBoolArray(c, &theBoard->mZombieAllowed[0], 100); } },
	{ BOARD_FIELD_SUN_COUNTDOWN, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mSunCountDown); } },
	{ BOARD_FIELD_NUM_SUNS_FALLEN, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mNumSunsFallen); } },
	{ BOARD_FIELD_SHAKE_COUNTER, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mShakeCounter); } },
	{ BOARD_FIELD_SHAKE_AMOUNT_X, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mShakeAmountX); } },
	{ BOARD_FIELD_SHAKE_AMOUNT_Y, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mShakeAmountY); } },
	{ BOARD_FIELD_BACKGROUND, [](PortableSaveContext& c, Board* theBoard){ SyncEnum32(c, theBoard->mBackground); } },
	{ BOARD_FIELD_LEVEL, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mLevel); } },
	{ BOARD_FIELD_SOD_POSITION, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mSodPosition); } },
	{ BOARD_FIELD_PREV_MOUSE_X, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mPrevMouseX); } },
	{ BOARD_FIELD_PREV_MOUSE_Y, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mPrevMouseY); } },
	{ BOARD_FIELD_SUN_MONEY, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mSunMoney); } },
	{ BOARD_FIELD_NUM_WAVES, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mNumWaves); } },
	{ BOARD_FIELD_MAIN_COUNTER, [](PortableSaveContext& c, Board* theBoard){ c.SyncUInt32(theBoard->mMainCounter); } },
	{ BOARD_FIELD_EFFECT_COUNTER, [](PortableSaveContext& c, Board* theBoard){ c.SyncUInt32(theBoard->mEffectCounter); } },
	{ BOARD_FIELD_DRAW_COUNT, [](PortableSaveContext& c, Board* theBoard){ c.SyncUInt32(theBoard->mDrawCount); } },
	{ BOARD_FIELD_RISE_FROM_GRAVE_COUNTER, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mRiseFromGraveCounter); } },
	{ BOARD_FIELD_OUT_OF_MONEY_COUNTER, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mOutOfMoneyCounter); } },
	{ BOARD_FIELD_CURRENT_WAVE, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mCurrentWave); } },
	{ BOARD_FIELD_TOTAL_SPAWNED_WAVES, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mTotalSpawnedWaves); } },
	{ BOARD_FIELD_TUTORIAL_STATE, [](PortableSaveContext& c, Board* theBoard){ SyncEnum32(c, theBoard->mTutorialState); } },
	{ BOARD_FIELD_TUTORIAL_PARTICLE_ID, [](PortableSaveContext& c, Board* theBoard){ SyncEnumU32(c, theBoard->mTutorialParticleID); } },
	{ BOARD_FIELD_TUTORIAL_TIMER, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mTutorialTimer); } },
	{ BOARD_FIELD_LAST_BUNGEE_WAVE, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mLastBungeeWave); } },
	{ BOARD_FIELD_ZOMBIE_HEALTH_TO_NEXT_WAVE, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mZombieHealthToNextWave); } },
	{ BOARD_FIELD_ZOMBIE_HEALTH_WAVE_START, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mZombieHealthWaveStart); } },
	{ BOARD_FIELD_ZOMBIE_COUNTDOWN, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mZombieCountDown); } },
	{ BOARD_FIELD_ZOMBIE_COUNTDOWN_START, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mZombieCountDownStart); } },
	{ BOARD_FIELD_HUGE_WAVE_COUNTDOWN, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mHugeWaveCountDown); } },
	{ BOARD_FIELD_HELP_DISPLAYED, [](PortableSaveContext& c, Board* theBoard){ SyncBoolArray(c, &theBoard->mHelpDisplayed[0], NUM_ADVICE_TYPES); } },
	{ BOARD_FIELD_HELP_INDEX, [](PortableSaveContext& c, Board* theBoard){ SyncEnum32(c, theBoard->mHelpIndex); } },
	{ BOARD_FIELD_FINAL_BOSS_KILLED, [](PortableSaveContext& c, Board* theBoard){ c.SyncBool(theBoard->mFinalBossKilled); } },
	{ BOARD_FIELD_SHOW_SHOVEL, [](PortableSaveContext& c, Board* theBoard){ c.SyncBool(theBoard->mShowShovel); } },
	{ BOARD_FIELD_COIN_BANK_FADE_COUNT, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mCoinBankFadeCount); } },
	{ BOARD_FIELD_DEBUG_TEXT_MODE, [](PortableSaveContext& c, Board* theBoard){ SyncEnum32(c, theBoard->mDebugTextMode); } },
	{ BOARD_FIELD_LEVEL_COMPLETE, [](PortableSaveContext& c, Board* theBoard){ c.SyncBool(theBoard->mLevelComplete); } },
	{ BOARD_FIELD_BOARD_FADE_OUT_COUNTER, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mBoardFadeOutCounter); } },
	{ BOARD_FIELD_NEXT_SURVIVAL_STAGE_COUNTER, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mNextSurvivalStageCounter); } },
	{ BOARD_FIELD_SCORE_NEXT_MOWER_COUNTER, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mScoreNextMowerCounter); } },
	{ BOARD_FIELD_LEVEL_AWARD_SPAWNED, [](PortableSaveContext& c, Board* theBoard){ c.SyncBool(theBoard->mLevelAwardSpawned); } },
	{ BOARD_FIELD_PROGRESS_METER_WIDTH, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mProgressMeterWidth); } },
	{ BOARD_FIELD_FLAG_RAISE_COUNTER, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mFlagRaiseCounter); } },
	{ BOARD_FIELD_ICE_TRAP_COUNTER, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mIceTrapCounter); } },
	{ BOARD_FIELD_BOARD_RAND_SEED, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mBoardRandSeed); } },
	{ BOARD_FIELD_POOL_SPARKLY_PARTICLE_ID, [](PortableSaveContext& c, Board* theBoard){ SyncEnumU32(c, theBoard->mPoolSparklyParticleID); } },
	{ BOARD_FIELD_FWOOSH_ID, [](PortableSaveContext& c, Board* theBoard){ SyncEnumU32Array(c, &theBoard->mFwooshID[0][0], MAX_GRID_SIZE_Y * 12); } },
	{ BOARD_FIELD_FWOOSH_COUNTDOWN, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mFwooshCountDown); } },
	{ BOARD_FIELD_TIME_STOP_COUNTER, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mTimeStopCounter); } },
	{ BOARD_FIELD_DROPPED_FIRST_COIN, [](PortableSaveContext& c, Board* theBoard){ c.SyncBool(theBoard->mDroppedFirstCoin); } },
	{ BOARD_FIELD_FINAL_WAVE_SOUND_COUNTER, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mFinalWaveSoundCounter); } },
	{ BOARD_FIELD_COB_CANNON_CURSOR_DELAY_COUNTER, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mCobCannonCursorDelayCounter); } },
	{ BOARD_FIELD_COB_CANNON_MOUSE_X, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mCobCannonMouseX); } },
	{ BOARD_FIELD_COB_CANNON_MOUSE_Y, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mCobCannonMouseY); } },
	{ BOARD_FIELD_KILLED_YETI, [](PortableSaveContext& c, Board* theBoard){ c.SyncBool(theBoard->mKilledYeti); } },
	{ BOARD_FIELD_MUSTACHE_MODE, [](PortableSaveContext& c, Board* theBoard){ c.SyncBool(theBoard->mMustacheMode); } },
	{ BOARD_FIELD_SUPER_MOWER_MODE, [](PortableSaveContext& c, Board* theBoard){ c.SyncBool(theBoard->mSuperMowerMode); } },
	{ BOARD_FIELD_FUTURE_MODE, [](PortableSaveContext& c, Board* theBoard){ c.SyncBool(theBoard->mFutureMode); } },
	{ BOARD_FIELD_PINATA_MODE, [](PortableSaveContext& c, Board* theBoard){ c.SyncBool(theBoard->mPinataMode); } },
	{ BOARD_FIELD_DANCE_MODE, [](PortableSaveContext& c, Board* theBoard){ c.SyncBool(theBoard->mDanceMode); } },
	{ BOARD_FIELD_DAISY_MODE, [](PortableSaveContext& c, Board* theBoard){ c.SyncBool(theBoard->mDaisyMode); } },
	{ BOARD_FIELD_SUKHBIR_MODE, [](PortableSaveContext& c, Board* theBoard){ c.SyncBool(theBoard->mSukhbirMode); } },
	{ BOARD_FIELD_PREV_BOARD_RESULT, [](PortableSaveContext& c, Board* theBoard){ SyncEnum32(c, theBoard->mPrevBoardResult); } },
	{ BOARD_FIELD_TRIGGERED_LAWN_MOWERS, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mTriggeredLawnMowers); } },
	{ BOARD_FIELD_PLAY_TIME_ACTIVE_LEVEL, [](PortableSaveContext& c, Board* theBoard){ c.SyncUInt32(theBoard->mPlayTimeActiveLevel); } },
	{ BOARD_FIELD_PLAY_TIME_INACTIVE_LEVEL, [](PortableSaveContext& c, Board* theBoard){ c.SyncUInt32(theBoard->mPlayTimeInactiveLevel); } },
	{ BOARD_FIELD_MAX_SUN_PLANTS, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mMaxSunPlants); } },
	{ BOARD_FIELD_START_DRAW_TIME, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt64(theBoard->mStartDrawTime); } },
	{ BOARD_FIELD_INTERVAL_DRAW_TIME, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt64(theBoard->mIntervalDrawTime); } },
	{ BOARD_FIELD_INTERVAL_DRAW_COUNT_START, [](PortableSaveContext& c, Board* theBoard){ c.SyncUInt32(theBoard->mIntervalDrawCountStart); } },
	{ BOARD_FIELD_MIN_FPS, [](PortableSaveContext& c, Board* theBoard){ c.SyncFloat(theBoard->mMinFPS); } },
	{ BOARD_FIELD_PRELOAD_TIME, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mPreloadTime); } },
	{ BOARD_FIELD_GAME_ID, [](PortableSaveContext& c, Board* theBoard){ int64_t aGameId = static_cast<int64_t>(theBoard->mGameID); c.SyncInt64(aGameId); if (c.mReading) theBoard->mGameID = static_cast<intptr_t>(aGameId); } },
	{ BOARD_FIELD_GRAVES_CLEARED, [](PortableSaveContext& c, Board* theBoard){ c.SyncUInt32(theBoard->mGravesCleared); } },
	{ BOARD_FIELD_PLANTS_EATEN, [](PortableSaveContext& c, Board* theBoard){ c.SyncUInt32(theBoard->mPlantsEaten); } },
	{ BOARD_FIELD_PLANTS_SHOVELED, [](PortableSaveContext& c, Board* theBoard){ c.SyncUInt32(theBoard->mPlantsShoveled); } },
	{ BOARD_FIELD_PEA_SHOOTER_USED, [](PortableSaveContext& c, Board* theBoard){ c.SyncBool(theBoard->mPeaShooterUsed); } },
	{ BOARD_FIELD_CATAPULT_PLANTS_USED, [](PortableSaveContext& c, Board* theBoard){ c.SyncBool(theBoard->mCatapultPlantsUsed); } },
	{ BOARD_FIELD_MUSHROOM_AND_COFFEE_BEANS_ONLY, [](PortableSaveContext& c, Board* theBoard){ c.SyncBool(theBoard->mMushroomAndCoffeeBeansOnly); } },
	{ BOARD_FIELD_MUSHROOMS_USED, [](PortableSaveContext& c, Board* theBoard){ c.SyncBool(theBoard->mMushroomsUsed); } },
	{ BOARD_FIELD_LEVEL_COINS_COLLECTED, [](PortableSaveContext& c, Board* theBoard){ c.SyncUInt32(theBoard->mLevelCoinsCollected); } },
	{ BOARD_FIELD_GARGANTUARS_KILLS_BY_CORN_COB, [](PortableSaveContext& c, Board* theBoard){ c.SyncUInt32(theBoard->mGargantuarsKillsByCornCob); } },
	{ BOARD_FIELD_COINS_COLLECTED, [](PortableSaveContext& c, Board* theBoard){ c.SyncUInt32(theBoard->mCoinsCollected); } },
	{ BOARD_FIELD_DIAMONDS_COLLECTED, [](PortableSaveContext& c, Board* theBoard){ c.SyncUInt32(theBoard->mDiamondsCollected); } },
	{ BOARD_FIELD_POTTED_PLANTS_COLLECTED, [](PortableSaveContext& c, Board* theBoard){ c.SyncUInt32(theBoard->mPottedPlantsCollected); } },
	{ BOARD_FIELD_CHOCOLATE_COLLECTED, [](PortableSaveContext& c, Board* theBoard){ c.SyncUInt32(theBoard->mChocolateCollected); } },
	{ BOARD_FIELD_NEXT_WAVE_COOLDOWN, [](PortableSaveContext& c, Board* theBoard){ c.SyncInt32(theBoard->mNextWaveCooldown); } },
	{ BOARD_FIELD_NEXT_BURST_ID, [](PortableSaveContext& c, Board* theBoard){
		int aLastBurstId = theBoard->LastBurstId();
		c.SyncInt32(aLastBurstId);
		if (c.mReading)
			theBoard->RestoreLastBurstId(aLastBurstId);
	} },
	{ BOARD_FIELD_DOOM_RADIATION, SyncDoomRadiation },
	{ BOARD_FIELD_MELTED_ICE_COLUMNS, [](PortableSaveContext& c, Board* theBoard){
		SyncInt32Array(c, theBoard->mMeltedIceColumns, MAX_GRID_SIZE_Y);
		if (c.mReading)
			for (auto& aRow : theBoard->mMeltedIceColumns)
				aRow &= (1 << MAX_GRID_SIZE_X) - 1;
	} },
	{ BOARD_FIELD_BLOVER_HASTE, [](PortableSaveContext& c, Board* theBoard){
		c.SyncInt32(theBoard->bloverHasteTimer);
		if (c.mReading)
			theBoard->bloverHasteTimer = std::clamp(theBoard->bloverHasteTimer, 0, BloverStars::HasteDuration);
	} },
	{ BOARD_FIELD_ELEMENT_MIST, SyncElementMist },
	{ BOARD_FIELD_FRIENDLY_ICE, SyncFriendlyIce },
	{ BOARD_FIELD_HOARDING_COIN_REMAINDER, [](PortableSaveContext& c, Board* theBoard){
		c.SyncInt32(theBoard->mHoardingCoinRemainder);
		if (c.mReading)
			theBoard->mHoardingCoinRemainder = std::clamp(theBoard->mHoardingCoinRemainder, 0, 99);
	} },
	{ BOARD_FIELD_SUPER_GLOVE_COOLDOWN, [](PortableSaveContext& c, Board* theBoard){
		c.SyncInt32(theBoard->mSuperGloveCooldown);
		if (c.mReading)
			theBoard->mSuperGloveCooldown = std::clamp(theBoard->mSuperGloveCooldown, 0, 10000);
	} },
	{ BOARD_FIELD_RETIRED_REFLECTED_ICE, nullptr },
	{ BOARD_FIELD_CUSTOM_WAVE_SPAWNS, SyncCustomWaveSpawns },
	{ BOARD_FIELD_WATERWAY_TRACKS, [](PortableSaveContext& c, Board* board)
	{
		for (auto& track : board->mWaterwayTracks)
		{
			c.SyncInt32(track.position);
			c.SyncInt32(track.targetRow);
			c.SyncInt32(track.speed);
			c.SyncInt32(track.cooldown);
			c.SyncInt32(track.moveOwnerSeat);
			if (c.mReading)
			{
				if (track.position < 0 || track.position > 4 * WaterwayTracks::CellUnits || track.targetRow < 0 ||
					track.targetRow >= WaterwayTracks::RowCount || track.speed < 1 || track.speed > 2 ||
					track.cooldown < 0 || track.cooldown > WaterwayTracks::CooldownTicks ||
					track.moveOwnerSeat < 0 || track.moveOwnerSeat > 2)
				{
					c.mFailed = true;
					return;
				}
				track.row = (track.position + WaterwayTracks::CellUnits / 2) / WaterwayTracks::CellUnits;
			}
		}
	} },
	{ BOARD_FIELD_BONUS_SEED_SLOT, [](PortableSaveContext& c, Board* board)
	{
		c.SyncInt32(board->mBonusSlotIndex);
		if (c.mReading && (board->mBonusSlotIndex < 0 || board->mBonusSlotIndex >= SEEDBANK_MAX))
			c.mFailed = true;
	} },
    { BOARD_FIELD_FLOWER_DISCOUNT, [](PortableSaveContext& c, Board* board)
    {
        c.SyncBool(board->mFlowerDiscountReady[0]);
        c.SyncBool(board->mFlowerDiscountReady[1]);
    } },
};

// The enum is contiguous starting at 1: the table must cover every id, in id order, so readers can index it directly.
static_assert([]{
	if (sizeof(gBoardBaseFields) / sizeof(gBoardBaseFields[0]) != BOARD_FIELD_COUNT - 1)
		return false;
	for (uint32_t i = 0; i < sizeof(gBoardBaseFields) / sizeof(gBoardBaseFields[0]); i++)
		if (gBoardBaseFields[i].mFieldId != i + 1)
			return false;
	return true;
}(), "gBoardBaseFields must cover every BoardBaseFieldId in id order");

static void SyncBoardBasePortable(PortableSaveContext& theContext, Board* theBoard)
{
	if (theContext.mReading)
	{
		std::vector<uint8_t> aBlob;
		if (!ReadTLVBlob(theContext, aBlob))
			return;
		TLVReader aReader(aBlob.data(), aBlob.size());
		while (aReader.mOk && aReader.mPos < aReader.mSize)
		{
			uint32_t aFieldId = 0;
			uint32_t aFieldSize = 0;
			if (!aReader.ReadU32(aFieldId) || !aReader.ReadU32(aFieldSize))
				break;
			const uint8_t* aFieldData = nullptr;
			if (!aReader.ReadBytes(aFieldData, aFieldSize))
				break;
			if (aFieldId >= 1 && aFieldId <= sizeof(gBoardBaseFields) / sizeof(gBoardBaseFields[0]))
			{
				const BoardBaseFieldEntry& aField = gBoardBaseFields[aFieldId - 1];
				if (!aField.mSync)
					continue;
				if (!ApplyFieldWithSync(aFieldData, aFieldSize, [&](PortableSaveContext& c){ aField.mSync(c, theBoard); }) &&
					(aFieldId == BOARD_FIELD_ELEMENT_MIST || aFieldId == BOARD_FIELD_FRIENDLY_ICE ||
						aFieldId == BOARD_FIELD_CUSTOM_WAVE_SPAWNS || aFieldId == BOARD_FIELD_WATERWAY_TRACKS ||
						aFieldId == BOARD_FIELD_BONUS_SEED_SLOT || aFieldId == BOARD_FIELD_FLOWER_DISCOUNT))
					theContext.mFailed = true;
			}
		}
	}
	else
	{
		std::vector<uint8_t> aBlob;
		for (const BoardBaseFieldEntry& aField : gBoardBaseFields)
		{
			if (!aField.mSync || (aField.mFieldId == BOARD_FIELD_CUSTOM_WAVE_SPAWNS && theBoard->mCustomWaveSpawns.empty()) ||
				(aField.mFieldId == BOARD_FIELD_WATERWAY_TRACKS && !theBoard->HasWaterwayTracks()) ||
				(aField.mFieldId == BOARD_FIELD_BONUS_SEED_SLOT && theBoard->mBonusSlotIndex < 0) ||
                (aField.mFieldId == BOARD_FIELD_FLOWER_DISCOUNT && !theBoard->mFlowerDiscountReady[0] && !theBoard->mFlowerDiscountReady[1]))
				continue;
			AppendFieldWithSync(aBlob, aField.mFieldId, [&](PortableSaveContext& c){ aField.mSync(c, theBoard); });
		}
		WriteTLVBlob(theContext, aBlob);
	}
}

static void SyncPlantStarCombat(PortableSaveContext& theContext, Plant& thePlant)
{
	theContext.SyncInt32(thePlant.mArmorHealth);
	theContext.SyncInt32(thePlant.mArmorMaxHealth);
	theContext.SyncBool(thePlant.mSkipStarArmor);
	theContext.SyncBool(thePlant.mIsMiniCherry);
	theContext.SyncInt32(thePlant.mAttackCount);
	theContext.SyncInt32(thePlant.mCurrentBurstId);
	theContext.SyncInt32(thePlant.mBurstShotsRemaining);
	theContext.SyncInt32(thePlant.mBurstSubCountdown);
	theContext.SyncInt32(thePlant.mBurstSubInterval);
	theContext.SyncInt32(thePlant.mBurstHitCount);
	for (auto& aHit : thePlant.mBurstHits)
	{
		theContext.SyncInt32(aHit.mBurstId);
		theContext.SyncInt32(aHit.mZombieId);
	}
	if (theContext.mReading)
		thePlant.mBurstHitCount = std::clamp(thePlant.mBurstHitCount, 0, static_cast<int>(std::size(thePlant.mBurstHits)));
}

static void SyncProjectileStarCombat(PortableSaveContext& theContext, Projectile& theProjectile)
{
	theContext.SyncBool(theProjectile.mIsBigPea);
	SyncEnum32(theContext, theProjectile.mSourcePlant);
	theContext.SyncInt32(theProjectile.mSourcePlantId);
	theContext.SyncInt32(theProjectile.mBurstId);
	theContext.SyncInt32(theProjectile.mPuffMaxAge);
	if (theProjectile.mProjectileType == PROJECTILE_BLOOMERANG)
	{
		theContext.SyncFloat(theProjectile.mOriginX);
		theContext.SyncBool(theProjectile.mReturning);
		theContext.SyncInt32(theProjectile.mPassLimit);
		theContext.SyncInt32(theProjectile.mPassDamage);
		theContext.SyncInt32(theProjectile.mReturnBonus);
		theContext.SyncInt32(theProjectile.mTurnX);
		theProjectile.mPassLimit = std::clamp(theProjectile.mPassLimit, 1, 8);
		for (auto& id : theProjectile.mHitSetOut) SyncEnumU32(theContext, id);
		for (auto& id : theProjectile.mHitSetBack) SyncEnumU32(theContext, id);
	}
}

static void SyncZombiesPortable(PortableSaveContext& theContext, Board* theBoard)
{
	SyncDataArrayObjectsTLV(theContext, theBoard->mZombies, SyncZombieTailPortable);
}

static void SyncPlantsPortable(PortableSaveContext& theContext, Board* theBoard)
{
	SyncDataArrayObjectsTLV(theContext, theBoard->mPlants, SyncPlantTailPortable, SyncPlantStarCombat, theBoard);
}

static void SyncProjectilesPortable(PortableSaveContext& theContext, Board* theBoard)
{
	SyncDataArrayObjectsTLV(theContext, theBoard->mProjectiles, SyncProjectileTailPortable, SyncProjectileStarCombat);
	if (theContext.mReading && !theContext.mFailed)
	{
		// Legacy rings dealt no damage before their last tick. Preserve one pending expansion.
		for (Projectile* shot : theBoard->mProjectiles)
		{
			if (shot->IsSporeWave() && !shot->mWaveHits)
				shot->mProjectileAge = std::clamp(shot->mProjectileAge, 0, shot->mSporeDuration - 1);
			if (shot->mOriginRow < 0)
				shot->mOriginRow = shot->mRow;
		}
	}
}

static void SyncCoinsPortable(PortableSaveContext& theContext, Board* theBoard)
{
	SyncDataArrayObjectsTLV(theContext, theBoard->mCoins, SyncCoinTailPortable);
}

static void SyncMowersPortable(PortableSaveContext& theContext, Board* theBoard)
{
	SyncDataArrayObjectsTLV(theContext, theBoard->mLawnMowers, SyncLawnMowerTailPortable);
}

static void SyncGridItemsPortable(PortableSaveContext& theContext, Board* theBoard)
{
	SyncDataArrayObjectsTLV(theContext, theBoard->mGridItems, SyncGridItemTailPortable);
}

static void SyncParticleEmittersPortable(PortableSaveContext& theContext, Board* theBoard)
{
	SyncDataArrayIdsOnlyPortable(theContext, theBoard->mApp->mEffectSystem->mParticleHolder->mEmitters);
}

static void SyncParticlesPortable(PortableSaveContext& theContext, Board* theBoard)
{
	SyncDataArrayIdsOnlyPortable(theContext, theBoard->mApp->mEffectSystem->mParticleHolder->mParticles);
}

static void SyncParticleSystemsPortable(PortableSaveContext& theContext, Board* theBoard)
{
	SyncDataArrayPortableTLV(theContext, theBoard->mApp->mEffectSystem->mParticleHolder->mParticleSystems,
		[theBoard](std::vector<uint8_t>& aOut, PvzpParticleSystem& theSystem)
		{
			AppendFieldWithSync(aOut, 1U, [&](PortableSaveContext& aContext)
			{
				SyncParticleSystemPortable(theBoard, &theSystem, aContext);
			});
		},
		[theBoard](uint32_t aFieldId, const uint8_t* aData, size_t aSize, PvzpParticleSystem& theSystem)
		{
			if (aFieldId == 1U)
			{
				ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& aContext)
				{
					SyncParticleSystemPortable(theBoard, &theSystem, aContext);
				});
			}
		});
}

static void SyncReanimationsPortable(PortableSaveContext& theContext, Board* theBoard)
{
	SyncDataArrayPortableTLV(theContext, theBoard->mApp->mEffectSystem->mReanimationHolder->mReanimations,
		[theBoard](std::vector<uint8_t>& aOut, Reanimation& theReanimation)
		{
			AppendFieldWithSync(aOut, 1U, [&](PortableSaveContext& aContext)
			{
				SyncReanimationPortable(theBoard, &theReanimation, aContext);
			});
		},
		[theBoard](uint32_t aFieldId, const uint8_t* aData, size_t aSize, Reanimation& theReanimation)
		{
			if (aFieldId == 1U)
			{
				ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& aContext)
				{
					SyncReanimationPortable(theBoard, &theReanimation, aContext);
				});
			}
		});
}

static void SyncTrailsPortable(PortableSaveContext& theContext, Board* theBoard)
{
	SyncDataArrayPortableTLV(theContext, theBoard->mApp->mEffectSystem->mTrailHolder->mTrails,
		[theBoard](std::vector<uint8_t>& aOut, Trail& theTrail)
		{
			AppendFieldWithSync(aOut, 1U, [&](PortableSaveContext& aContext)
			{
				SyncTrailPortable(theBoard, &theTrail, aContext);
			});
		},
		[theBoard](uint32_t aFieldId, const uint8_t* aData, size_t aSize, Trail& theTrail)
		{
			if (aFieldId == 1U)
			{
				ApplyFieldWithSync(aData, aSize, [&](PortableSaveContext& aContext)
				{
					SyncTrailPortable(theBoard, &theTrail, aContext);
				});
			}
		});
}

static void SyncAttachmentsPortable(PortableSaveContext& theContext, Board* theBoard)
{
	SyncDataArrayObjectsTLV(theContext, theBoard->mApp->mEffectSystem->mAttachmentHolder->mAttachments, SyncAttachmentTailPortable);
}

static void SyncCursorPortable(PortableSaveContext& theContext, Board* theBoard)
{
	SyncSingleObjectTLV(theContext, *theBoard->mCursorObject, SyncCursorObjectTailPortable);
}

static void SyncCursorPreviewPortable(PortableSaveContext& theContext, Board* theBoard)
{
	SyncSingleObjectTLV(theContext, *theBoard->mCursorPreview, SyncCursorPreviewTailPortable);
}

static void SyncAdvicePortable(PortableSaveContext& theContext, Board* theBoard)
{
	SyncSingleObjectTLV(theContext, *theBoard->mAdvice, SyncMessageWidgetTailPortable);
}

static void SyncSeedBankPortable(PortableSaveContext& theContext, Board* theBoard)
{
	SyncSingleObjectTLV(theContext, *theBoard->mSeedBank, SyncSeedBankTailPortable);
}

static void SyncSeedPacketsPortable(PortableSaveContext& theContext, Board* theBoard)
{
	int aCount = SEEDBANK_MAX;
	theContext.SyncInt32(aCount);
	for (int i = 0; i < aCount && i < SEEDBANK_MAX; i++)
	{
		if (theContext.mReading)
		{
			uint32_t aItemSize = 0;
			theContext.SyncUInt32(aItemSize);
			std::vector<uint8_t> aItemData;
			aItemData.resize(aItemSize);
			if (aItemSize > 0)
				theContext.SyncBytes(aItemData.data(), aItemSize);
			TLVReader aReader(aItemData.data(), aItemSize);
			while (aReader.mOk && aReader.mPos < aReader.mSize)
			{
				uint32_t aFieldId = 0;
				uint32_t aFieldSize = 0;
				if (!aReader.ReadU32(aFieldId) || !aReader.ReadU32(aFieldSize))
					break;
				const uint8_t* aFieldData = nullptr;
				if (!aReader.ReadBytes(aFieldData, aFieldSize))
					break;
				switch (aFieldId)
				{
				case 1U: ReadGameObjectField(aFieldData, aFieldSize, theBoard->mSeedBank->mSeedPackets[i]); break;
				case PORTABLE_FIELD_TAIL: ApplyFieldWithSync(aFieldData, aFieldSize, [&](PortableSaveContext& c){ SyncSeedPacketTailPortable(c, theBoard->mSeedBank->mSeedPackets[i]); }); break;
				default: break;
				}
			}
		}
		else
		{
			std::vector<uint8_t> aItemData;
			WriteGameObjectField(aItemData, 1U, theBoard->mSeedBank->mSeedPackets[i]);
			AppendFieldWithSync(aItemData, PORTABLE_FIELD_TAIL, [&](PortableSaveContext& c){ SyncSeedPacketTailPortable(c, theBoard->mSeedBank->mSeedPackets[i]); });
			uint32_t aItemSize = static_cast<uint32_t>(aItemData.size());
			theContext.SyncUInt32(aItemSize);
			if (aItemSize > 0)
				theContext.SyncBytes(aItemData.data(), aItemSize);
		}
	}
}

static void SyncChallengePortable(PortableSaveContext& theContext, Board* theBoard)
{
	SyncSingleObjectTLV(theContext, *theBoard->mChallenge, SyncChallengeTailPortable);
}

static void SyncMusicPortable(PortableSaveContext& theContext, Board* theBoard)
{
	SyncSingleObjectTLV(theContext, *theBoard->mApp->mMusic, SyncMusicTailPortable);
}

static void SyncBoardPortable(PortableSaveContext& theContext, Board* theBoard)
{
	SyncBoardBasePortable(theContext, theBoard);
	SyncZombiesPortable(theContext, theBoard);
	SyncPlantsPortable(theContext, theBoard);
	SyncProjectilesPortable(theContext, theBoard);
	SyncCoinsPortable(theContext, theBoard);
	SyncMowersPortable(theContext, theBoard);
	SyncGridItemsPortable(theContext, theBoard);
	SyncParticleEmittersPortable(theContext, theBoard);
	SyncParticlesPortable(theContext, theBoard);
	SyncParticleSystemsPortable(theContext, theBoard);
	SyncReanimationsPortable(theContext, theBoard);
	SyncTrailsPortable(theContext, theBoard);
	SyncAttachmentsPortable(theContext, theBoard);
	SyncCursorPortable(theContext, theBoard);
	SyncCursorPreviewPortable(theContext, theBoard);
	SyncAdvicePortable(theContext, theBoard);
	SyncSeedBankPortable(theContext, theBoard);
	SyncSeedPacketsPortable(theContext, theBoard);
	SyncChallengePortable(theContext, theBoard);
	SyncMusicPortable(theContext, theBoard);
}


typedef void (*ChunkSyncFn)(PortableSaveContext&, Board*);

static ChunkSyncFn GetChunkSyncFn(uint32_t theChunkType)
{
	switch (theChunkType)
	{
	case SAVE4_CHUNK_BOARD_BASE:
		return SyncBoardBasePortable;
	case SAVE4_CHUNK_ZOMBIES:
		return SyncZombiesPortable;
	case SAVE4_CHUNK_PLANTS:
		return SyncPlantsPortable;
	case SAVE4_CHUNK_PROJECTILES:
		return SyncProjectilesPortable;
	case SAVE4_CHUNK_COINS:
		return SyncCoinsPortable;
	case SAVE4_CHUNK_MOWERS:
		return SyncMowersPortable;
	case SAVE4_CHUNK_GRIDITEMS:
		return SyncGridItemsPortable;
	case SAVE4_CHUNK_PARTICLE_EMITTERS:
		return SyncParticleEmittersPortable;
	case SAVE4_CHUNK_PARTICLE_PARTICLES:
		return SyncParticlesPortable;
	case SAVE4_CHUNK_PARTICLE_SYSTEMS:
		return SyncParticleSystemsPortable;
	case SAVE4_CHUNK_REANIMATIONS:
		return SyncReanimationsPortable;
	case SAVE4_CHUNK_TRAILS:
		return SyncTrailsPortable;
	case SAVE4_CHUNK_ATTACHMENTS:
		return SyncAttachmentsPortable;
	case SAVE4_CHUNK_CURSOR:
		return SyncCursorPortable;
	case SAVE4_CHUNK_CURSOR_PREVIEW:
		return SyncCursorPreviewPortable;
	case SAVE4_CHUNK_ADVICE:
		return SyncAdvicePortable;
	case SAVE4_CHUNK_SEEDBANK:
		return SyncSeedBankPortable;
	case SAVE4_CHUNK_SEEDPACKETS:
		return SyncSeedPacketsPortable;
	case SAVE4_CHUNK_CHALLENGE:
		return SyncChallengePortable;
	case SAVE4_CHUNK_MUSIC:
		return SyncMusicPortable;
	default:
		return nullptr;
	}
}

static bool WriteChunkV4(std::vector<uint8_t>& thePayload, uint32_t theChunkType, Board* theBoard)
{
	ChunkSyncFn aSyncFn = GetChunkSyncFn(theChunkType);
	if (!aSyncFn)
		return true;

	DataWriter aFieldWriter;
	aFieldWriter.OpenMemory(0x4000);
	PortableSaveContext aFieldContext(aFieldWriter);
	aSyncFn(aFieldContext, theBoard);
	if (aFieldContext.mFailed)
		return false;

	DataWriter aChunkWriter;
	aChunkWriter.OpenMemory(0x200);
	aChunkWriter.WriteUInt32(SAVE4_CHUNK_VERSION);
	aChunkWriter.WriteUInt32(1U);
	aChunkWriter.WriteUInt32(aFieldWriter.GetDataLen());
	aChunkWriter.WriteBytes(aFieldWriter.GetDataPtr(), aFieldWriter.GetDataLen());

	std::vector<uint8_t> aChunk;
	aChunk.resize(aChunkWriter.GetDataLen());
	memcpy(aChunk.data(), aChunkWriter.GetDataPtr(), aChunkWriter.GetDataLen());
	AppendChunk(thePayload, theChunkType, aChunk);
	return true;
}

static bool ReadChunkV4(uint32_t theChunkType, const uint8_t* theData, size_t theSize, Board* theBoard)
{
	ChunkSyncFn aSyncFn = GetChunkSyncFn(theChunkType);
	if (!aSyncFn)
		return true;
	if (theSize < 4)
		return false;

	TLVReader aReader(theData, theSize);
	uint32_t aChunkVersion = 0;
	if (!aReader.ReadU32(aChunkVersion))
		return false;
	if (aChunkVersion != SAVE4_CHUNK_VERSION)
		return false;

	bool aApplied = false;
	while (aReader.mOk && aReader.mPos < aReader.mSize)
	{
		uint32_t aFieldId = 0;
		uint32_t aFieldSize = 0;
		if (!aReader.ReadU32(aFieldId) || !aReader.ReadU32(aFieldSize))
			break;
		const uint8_t* aFieldData = nullptr;
		if (!aReader.ReadBytes(aFieldData, aFieldSize))
			break;

		if (aFieldId == 1U)
		{
			DataReader aFieldReader;
			aFieldReader.OpenMemory(aFieldData, static_cast<uint32_t>(aFieldSize), false);
			PortableSaveContext aContext(aFieldReader);
			aSyncFn(aContext, theBoard);
			if (aContext.mFailed)
				return false;
			aApplied = true;
		}
	}

	return aApplied;
}

static void FixBoardAfterLoad(Board* theBoard)
{
    // Discard transient actors restored by the generic reanimation chunk.
    for (auto* anim : theBoard->mApp->mEffectSystem->mReanimationHolder->mReanimations)
        if (anim->mReanimationType == REANIM_SOLARSAGE_ENLIGHTENED) anim->ReanimationDie();
	// Plant gauges are transient, including when reusing a board for a legacy save.
	Weather::Reset(*theBoard);
	theBoard->mPlantElements.clear();
	theBoard->mBurnAshLayers.clear();
	theBoard->InitStageModifiers();
	const bool aUsesRelayRules = theBoard->mApp && theBoard->mApp->UsesRelayCombatRules();
	{
		for (Plant* aPlant : theBoard->mPlants)
		{
			aPlant->mApp = theBoard->mApp;
			aPlant->mBoard = theBoard;
			aPlant->mBurnAshTimer = 0;
			if (aUsesRelayRules && aPlant->mOnBungeeState != NOT_ON_BUNGEE)
			{
				aPlant->mOnBungeeState = NOT_ON_BUNGEE;
				auto* aBody = theBoard->mApp->ReanimationTryToGet(aPlant->mBodyReanimID);
				if (aBody && aBody->mAnimRate == 0.1f)
					aBody->mAnimRate = 12.0f;
			}
			if (aPlant->mSeedType == SEED_SUNSHROOM || aPlant->mSeedType == SEED_MARIGOLD || aPlant->mSeedType == SEED_TWINSUNFLOWER)
				aPlant->mLaunchRate = GetPlantDefinition(aPlant->mSeedType).mLaunchRate;
			if (aPlant->mIsAsleep && (theBoard->mApp->IsSoloAdventurePuffShroom(aPlant->mSeedType) ||
				aPlant->mSeedType == SEED_SUNSHROOM || aPlant->mSeedType == SEED_SEASHROOM ||
				aPlant->mSeedType == SEED_MAGNETSHROOM || aPlant->mSeedType == SEED_GLOOMSHROOM ||
				aPlant->mSeedType == SEED_ICESHROOM || aPlant->mSeedType == SEED_DOOMSHROOM))
			{
				aPlant->SetSleeping(false);
				aPlant->mWakeUpCounter = 0;
			}
		}
	}
	{
		std::unordered_set<ZombieID> aCarriedZombies;
		for (Zombie* aZombie : theBoard->mZombies)
		{
			aZombie->mApp = theBoard->mApp;
			aZombie->mBoard = theBoard;
			if (aZombie->mZombieType == ZOMBIE_BUNGEE)
			{
				if (aUsesRelayRules)
				{
					aZombie->mTargetPlantID = PLANTID_NULL;
					if (aZombie->mBungeePayloadID == ZOMBIEID_NULL)
					{
						auto* aLegacyPayload = theBoard->ZombieTryToGet(aZombie->mRelatedZombieID);
						if (aLegacyPayload && aLegacyPayload->mZombieHeight == HEIGHT_GETTING_BUNGEE_DROPPED)
						{
							aZombie->mBungeePayloadID = aZombie->mRelatedZombieID;
							aZombie->mRelatedZombieID = ZOMBIEID_NULL;
							aLegacyPayload->mAirdropped = true;
						}
					}
					if (aZombie->GetBungeePayload())
						aCarriedZombies.insert(aZombie->mBungeePayloadID);
				}
				else if (auto* aDropped = theBoard->ZombieTryToGet(aZombie->mRelatedZombieID);
					aDropped && !aDropped->mDead && aDropped->mZombieHeight == HEIGHT_GETTING_BUNGEE_DROPPED)
				{
					aCarriedZombies.insert(aZombie->mRelatedZombieID);
				}
			}
			aZombie->MigrateLegacyElementSlot();
			for (auto& aSlot : aZombie->mElementSlots)
			{
				if (aSlot.mType != ElementType::None)
				{
					const int64_t aTick = aZombie->CurrentElementTick();
					aSlot.mLastHitTick = static_cast<int>(std::clamp<int64_t>(aSlot.mLastHitTick,
						std::max<int64_t>(INT32_MIN, aTick - ZombieElementComponent::MaxSlotAge), aTick));
				}
			}
			if (aZombie->mZombiePhase == PHASE_NEWSPAPER_MAD || aZombie->mZombiePhase == PHASE_NEWSPAPER_MADDENING)
				aZombie->mIsEnraged = true;
			aZombie->RefreshLayeredArmorTracks();
			if (aZombie->mZombieType == ZOMBIE_EXPLORER)
				aZombie->RefreshExplorerVisualTracks();
			else if (aZombie->mZombieType == ZOMBIE_TOMB_RAISER)
			{
				aZombie->RefreshTombRaiserVisualTracks();
				if (!aZombie->IsDeadOrDying() && !aZombie->mIsEating && aZombie->mBodyHealth > 0)
				{
					if (auto* aBodyReanim = theBoard->mApp->ReanimationTryToGet(aZombie->mBodyReanimID);
						aBodyReanim && aBodyReanim->TrackExists("anim_throw") && aBodyReanim->IsAnimPlaying("anim_throw"))
						aZombie->StartWalkAnim(0);
				}
			}

			switch (aZombie->mZombieType)
			{
			case ZombieType::ZOMBIE_GARGANTUAR:
			case ZombieType::ZOMBIE_REDEYE_GARGANTUAR:
			{
				Reanimation* aBodyReanim = theBoard->mApp->ReanimationGet(aZombie->mBodyReanimID);
				if (aBodyReanim)
				{
					int aDamageIndex = aZombie->GetBodyDamageIndex();
					if (aDamageIndex >= 1)
					{
						aBodyReanim->SetImageOverride("Zombie_gargantua_body1", IMAGE_REANIM_ZOMBIE_GARGANTUAR_BODY1_2);
						aBodyReanim->SetImageOverride("Zombie_gargantuar_outerarm_lower", IMAGE_REANIM_ZOMBIE_GARGANTUAR_OUTERARM_LOWER2);
					}
					if (aDamageIndex >= 2)
					{
						aBodyReanim->SetImageOverride("Zombie_gargantua_body1", IMAGE_REANIM_ZOMBIE_GARGANTUAR_BODY1_3);
						aBodyReanim->SetImageOverride("Zombie_gargantuar_outerleg_foot", IMAGE_REANIM_ZOMBIE_GARGANTUAR_FOOT2);
					}

					if (aZombie->mZombieType == ZombieType::ZOMBIE_REDEYE_GARGANTUAR)
					{
						if (aDamageIndex >= 2)
							aBodyReanim->SetImageOverride("anim_head1", IMAGE_REANIM_ZOMBIE_GARGANTUAR_HEAD2_REDEYE);
						else
							aBodyReanim->SetImageOverride("anim_head1", IMAGE_REANIM_ZOMBIE_GARGANTUAR_HEAD_REDEYE);
					}
					else if (aDamageIndex >= 2)
					{
						aBodyReanim->SetImageOverride("anim_head1", IMAGE_REANIM_ZOMBIE_GARGANTUAR_HEAD2);
					}
				}
				break;
			}

			case ZombieType::ZOMBIE_ZAMBONI:
			{
				Reanimation* aBodyReanim = theBoard->mApp->ReanimationGet(aZombie->mBodyReanimID);
				if (aBodyReanim)
				{
					int aDamageIndex = aZombie->GetBodyDamageIndex();
					if (aDamageIndex >= 1)
					{
						aBodyReanim->SetImageOverride("Zombie_zamboni_1", IMAGE_REANIM_ZOMBIE_ZAMBONI_1_DAMAGE1);
						aBodyReanim->SetImageOverride("Zombie_zamboni_2", IMAGE_REANIM_ZOMBIE_ZAMBONI_2_DAMAGE1);
					}
					if (aDamageIndex >= 2)
					{
						aBodyReanim->SetImageOverride("Zombie_zamboni_1", IMAGE_REANIM_ZOMBIE_ZAMBONI_1_DAMAGE2);
						aBodyReanim->SetImageOverride("Zombie_zamboni_2", IMAGE_REANIM_ZOMBIE_ZAMBONI_2_DAMAGE2);
					}
				}
				break;
			}

			case ZombieType::ZOMBIE_CATAPULT:
			{
				Reanimation* aBodyReanim = theBoard->mApp->ReanimationGet(aZombie->mBodyReanimID);
				if (aBodyReanim)
				{
					int aDamageIndex = aZombie->GetBodyDamageIndex();
					if (aDamageIndex >= 1)
					{
						aBodyReanim->SetImageOverride("Zombie_catapult_siding", IMAGE_REANIM_ZOMBIE_CATAPULT_SIDING_DAMAGE);
					}
				}
				break;
			}

			case ZombieType::ZOMBIE_BOSS:
			{
				// Older saves only retained the last animation handle and spit row.
				auto& balls = aZombie->mBossFireballs;
				if (balls.empty() && aZombie->mBossFireBallReanimID != ReanimationID::REANIMATIONID_NULL &&
					aZombie->mFireballRow >= 0 && aZombie->mFireballRow < MAX_GRID_SIZE_Y)
					balls.push_back({aZombie->mBossFireBallReanimID, aZombie->mFireballRow, aZombie->mIsFireBall});
				std::unordered_set<ReanimationID> restored;
				for (auto it = balls.begin(); it != balls.end(); )
				{
					const auto* anim = theBoard->mApp->ReanimationTryToGet(it->reanimId);
					if (!anim || (anim->mReanimationType != ReanimationType::REANIM_BOSS_FIREBALL &&
						anim->mReanimationType != ReanimationType::REANIM_BOSS_ICEBALL) ||
						!restored.insert(it->reanimId).second)
					{
						it = balls.erase(it);
						continue;
					}
					it->isFire = anim->mReanimationType == ReanimationType::REANIM_BOSS_FIREBALL;
					++it;
				}
				aZombie->mBossFireBallReanimID = balls.empty() ? ReanimationID::REANIMATIONID_NULL : balls.back().reanimId;
				Reanimation* aBodyReanim = theBoard->mApp->ReanimationGet(aZombie->mBodyReanimID);
				if (aBodyReanim)
				{
					int aDamageIndex = aZombie->GetBodyDamageIndex();
					if (aDamageIndex >= 1)
					{
						aBodyReanim->SetImageOverride("Boss_head", IMAGE_REANIM_ZOMBIE_BOSS_HEAD_DAMAGE1);
						aBodyReanim->SetImageOverride("Boss_jaw", IMAGE_REANIM_ZOMBIE_BOSS_JAW_DAMAGE1);
						aBodyReanim->SetImageOverride("Boss_outerarm_hand", IMAGE_REANIM_ZOMBIE_BOSS_OUTERARM_HAND_DAMAGE1);
						aBodyReanim->SetImageOverride("Boss_outerarm_thumb2", IMAGE_REANIM_ZOMBIE_BOSS_OUTERARM_THUMB_DAMAGE1);
						aBodyReanim->SetImageOverride("Boss_innerleg_foot", IMAGE_REANIM_ZOMBIE_BOSS_FOOT_DAMAGE1);
					}
					if (aDamageIndex >= 2)
					{
						aBodyReanim->SetImageOverride("Boss_head", IMAGE_REANIM_ZOMBIE_BOSS_HEAD_DAMAGE2);
						aBodyReanim->SetImageOverride("Boss_jaw", IMAGE_REANIM_ZOMBIE_BOSS_JAW_DAMAGE2);
						aBodyReanim->SetImageOverride("Boss_outerarm_hand", IMAGE_REANIM_ZOMBIE_BOSS_OUTERARM_HAND_DAMAGE2);
						aBodyReanim->SetImageOverride("Boss_outerarm_thumb2", IMAGE_REANIM_ZOMBIE_BOSS_OUTERARM_THUMB_DAMAGE2);
						aBodyReanim->SetImageOverride("Boss_outerleg_foot", IMAGE_REANIM_ZOMBIE_BOSS_FOOT_DAMAGE2);
					}
				}
				break;
			}

			default:
				break;
			}
		}
		// Older saves could lose the carrier's link when it was hit by butter.
		for (auto* aZombie : theBoard->mZombies)
		{
			if (aZombie->mDead || aZombie->mZombieHeight != HEIGHT_GETTING_BUNGEE_DROPPED ||
				aCarriedZombies.contains(theBoard->ZombieGetID(aZombie)))
				continue;
			if (aUsesRelayRules)
				aZombie->mAirdropped = true;
			aZombie->mZombieHeight = HEIGHT_ZOMBIE_NORMAL;
			aZombie->StartWalkAnim(0);
			aZombie->UpdateReanim();
		}
	}
	{
		for (Projectile* aProjectile : theBoard->mProjectiles)
		{
			aProjectile->mApp = theBoard->mApp;
			aProjectile->mBoard = theBoard;
		}
	}
	{
		for (Coin* aCoin : theBoard->mCoins)
		{
			aCoin->mApp = theBoard->mApp;
			aCoin->mBoard = theBoard;
		}
	}
	{
		for (LawnMower* aLawnMower : theBoard->mLawnMowers)
		{
			aLawnMower->mApp = theBoard->mApp;
			aLawnMower->mBoard = theBoard;
		}
	}
	{
		for (GridItem* aGridItem : theBoard->mGridItems)
		{
			aGridItem->mApp = theBoard->mApp;
			aGridItem->mBoard = theBoard;
		}
	}

	theBoard->mAdvice->mApp = theBoard->mApp;
	theBoard->mCursorObject->mApp = theBoard->mApp;
	theBoard->mCursorObject->mBoard = theBoard;
	theBoard->mCursorPreview->mApp = theBoard->mApp;
	theBoard->mCursorPreview->mBoard = theBoard;
	theBoard->mSeedBank->mApp = theBoard->mApp;
	theBoard->mSeedBank->mBoard = theBoard;
	for (int i = 0; i < SEEDBANK_MAX; i++)
	{
		theBoard->mSeedBank->mSeedPackets[i].mApp = theBoard->mApp;
		theBoard->mSeedBank->mSeedPackets[i].mBoard = theBoard;
	}
	theBoard->mChallenge->mApp = theBoard->mApp;
	theBoard->mChallenge->mBoard = theBoard;
	theBoard->mApp->mMusic->mApp = theBoard->mApp;
	theBoard->mApp->mMusic->mMusicInterface = theBoard->mApp->mMusicInterface.get();
}

static bool LawnLoadGameV4(Board* theBoard, const std::string& theFilePath)
{
	Buffer aBuffer;
	if (!gSexyAppBase->ReadBufferFromFile(theFilePath, &aBuffer, false))
		return false;
	if (static_cast<uint32_t>(aBuffer.GetDataLen()) < sizeof(SaveFileHeaderV4))
		return false;

	SaveFileHeaderV4 aHeader;
	memcpy(&aHeader, aBuffer.GetDataPtr(), sizeof(aHeader));
	aHeader.mVersion = FromLE32(aHeader.mVersion);
	aHeader.mPayloadSize = FromLE32(aHeader.mPayloadSize);
	aHeader.mPayloadCrc = FromLE32(aHeader.mPayloadCrc);
	if (memcmp(aHeader.mMagic, SAVE_FILE_MAGIC_V4, sizeof(aHeader.mMagic)) != 0)
		return false;
	if (aHeader.mVersion < SAVE_FILE_V4_FIRST_VERSION || aHeader.mVersion > SAVE_FILE_V4_VERSION)
		return false;
	if (aHeader.mPayloadSize > static_cast<uint32_t>(aBuffer.GetDataLen()) - sizeof(SaveFileHeaderV4))
		return false;

	uint8_t* aPayload = (uint8_t*)aBuffer.GetDataPtr() + sizeof(SaveFileHeaderV4);
	uint32_t aCrc = crc32(0, (Bytef*)aPayload, aHeader.mPayloadSize);
	if (aCrc != aHeader.mPayloadCrc)
		return false;

	TLVReader aReader(aPayload, aHeader.mPayloadSize);
	bool aBaseLoaded = false;
	while (aReader.mOk && aReader.mPos < aReader.mSize)
	{
		uint32_t aChunkType = 0;
		uint32_t aChunkSize = 0;
		if (!aReader.ReadU32(aChunkType) || !aReader.ReadU32(aChunkSize))
			break;
		const uint8_t* aChunkData = nullptr;
		if (!aReader.ReadBytes(aChunkData, aChunkSize))
			break;

		if (!ReadChunkV4(aChunkType, aChunkData, aChunkSize, theBoard))
			return false;
		if (aChunkType == SAVE4_CHUNK_BOARD_BASE)
			aBaseLoaded = true;
	}

	if (!aBaseLoaded)
		return false;

	FixBoardAfterLoad(theBoard);
	theBoard->mApp->mGameScene = GameScenes::SCENE_PLAYING;
	return true;
}

// Legacy mid-level save support
class SaveGameContext
{
public:
	Sexy::Buffer	mBuffer;
	bool			mFailed;
	bool			mReading;

public:
	inline int		ByteLeftToRead() { return (mBuffer.mDataBitSize - mBuffer.mReadBitPos + 7) / 8; }
	void			SyncBytes(void* theDest, int theReadSize);
	void			SyncInt32(int32_t& theInt32);
	void			SyncUInt32(uint32_t& theUInt32);
	inline void		SyncInt(int& theInt)
	{
		int32_t aValue = mReading ? 0 : theInt;
		SyncInt32(aValue);
		if (mReading)
			theInt = aValue;
	}
	void			SyncReanimationDef(ReanimatorDefinition*& theDefinition);
	void			SyncParticleDef(PvzpParticleDefinition*& theDefinition);
	void			SyncTrailDef(TrailDefinition*& theDefinition);
	void			SyncImage(Image*& theImage);
};

void SaveGameContext::SyncBytes(void* theDest, int theReadSize)
{
	int aReadSize = theReadSize;
	if (mReading)
	{
		if (ByteLeftToRead() < 4)
		{
			mFailed = true;
		}

		aReadSize = mFailed ? 0 : mBuffer.ReadInt32();
	}
	else
	{
		mBuffer.WriteInt32(theReadSize);
	}

	if (mReading)
	{
		if (aReadSize != theReadSize || ByteLeftToRead() < theReadSize)
		{
			mFailed = true;
		}

		if (mFailed)
		{
			memset(theDest, 0, theReadSize);
		}
		else
		{
			mBuffer.ReadBytes((uint8_t*)theDest, theReadSize);
		}
	}
	else
	{
		mBuffer.WriteBytes((uint8_t*)theDest, theReadSize);
	}
}

void SaveGameContext::SyncInt32(int32_t& theInt32)
{
	if (mReading)
	{
		if (ByteLeftToRead() < 4)
		{
			mFailed = true;
		}

		theInt32 = mFailed ? 0 : mBuffer.ReadInt32();
	}
	else
	{
		mBuffer.WriteInt32(theInt32);
	}
}

void SaveGameContext::SyncUInt32(uint32_t& theUInt32)
{
	if (mReading)
	{
		if (ByteLeftToRead() < 4)
		{
			mFailed = true;
		}

		theUInt32 = mFailed ? 0 : mBuffer.ReadUInt32();
	}
	else
	{
		mBuffer.WriteUInt32(theUInt32);
	}
}

void SaveGameContext::SyncReanimationDef(ReanimatorDefinition*& theDefinition)
{
	if (mReading)
	{
		int aReanimType = 0;
		SyncInt(aReanimType);
		if (aReanimType == static_cast<int>(ReanimationType::REANIM_NONE))
		{
			theDefinition = nullptr;
		}
		else if (aReanimType >= 0 && aReanimType < static_cast<int>(ReanimationType::NUM_REANIMS))
		{
			ReanimatorEnsureDefinitionLoaded(static_cast<ReanimationType>(aReanimType), true);
			theDefinition = &gReanimatorDefArray[aReanimType];
		}
		else
		{
			mFailed = true;
		}
	}
	else
	{
		int aReanimType = static_cast<int>(ReanimationType::REANIM_NONE);
		for (int i = 0; i < static_cast<int>(ReanimationType::NUM_REANIMS); i++)
		{
			ReanimatorDefinition* aDef = &gReanimatorDefArray[i];
			if (theDefinition == aDef)
			{
				aReanimType = i;
				break;
			}
		}
		SyncInt(aReanimType);
	}
}

void SaveGameContext::SyncParticleDef(PvzpParticleDefinition*& theDefinition)
{
	if (mReading)
	{
		int aParticleType = 0;
		SyncInt(aParticleType);
		if (aParticleType == static_cast<int>(ParticleEffect::PARTICLE_NONE))
		{
			theDefinition = nullptr;
		}
		else if (aParticleType >= 0 && aParticleType < static_cast<int>(ParticleEffect::NUM_PARTICLES))
		{
			theDefinition = &gParticleDefArray[aParticleType];
		}
		else
		{
			mFailed = true;
		}
	}
	else
	{
		int aParticleType = static_cast<int>(ParticleEffect::PARTICLE_NONE);
		for (int i = 0; i < static_cast<int>(ParticleEffect::NUM_PARTICLES); i++)
		{
			PvzpParticleDefinition* aDef = &gParticleDefArray[i];
			if (theDefinition == aDef)
			{
				aParticleType = i;
				break;
			}
		}
		SyncInt(aParticleType);
	}
}

void SaveGameContext::SyncTrailDef(TrailDefinition*& theDefinition)
{
	if (mReading)
	{
		int aTrailType = 0;
		SyncInt(aTrailType);
		if (aTrailType == TrailType::TRAIL_NONE)
		{
			theDefinition = nullptr;
		}
		else if (aTrailType >= 0 && aTrailType < TrailType::NUM_TRAILS)
		{
			theDefinition = &gTrailDefArray[aTrailType];
		}
		else
		{
			mFailed = true;
		}
	}
	else
	{
		int aTrailType = TrailType::TRAIL_NONE;
		for (int i = 0; i < TrailType::NUM_TRAILS; i++)
		{
			TrailDefinition* aDef = &gTrailDefArray[i];
			if (theDefinition == aDef)
			{
				aTrailType = i;
				break;
			}
		}
		SyncInt(aTrailType);
	}
}

void SaveGameContext::SyncImage(Image*& theImage)
{
	if (mReading)
	{
		int aResID = 0;
		SyncInt(aResID);
		if (aResID == static_cast<int>(Sexy::ResourceId::RESOURCE_ID_MAX))
		{
			theImage = nullptr;
		}
		else
		{
			theImage = GetImageById(static_cast<ResourceId>(aResID));
		}
	}
	else
	{
		ResourceId aResID;
		if (theImage != nullptr)
		{
			aResID = GetIdByImage(theImage);
		}
		else
		{
			aResID = Sexy::ResourceId::RESOURCE_ID_MAX;
		}
		int aResIDValue = static_cast<int>(aResID);
		SyncInt(aResIDValue);
	}
}

static void SyncDataIDList(PvzpList<uint32_t>* theDataIDList, SaveGameContext& theContext, PvzpAllocator* theAllocator)
{
	try
	{
		if (theContext.mReading)
		{
			if (theDataIDList)
			{
				theDataIDList->mHead = nullptr;
				theDataIDList->mTail = nullptr;
				theDataIDList->mSize = 0;
				theDataIDList->SetAllocator(theAllocator);
			}

			int aCount = 0;
			theContext.SyncInt(aCount);
			for (int i = 0; i < aCount; i++)
			{
				uint32_t aDataID = 0;
				theContext.SyncBytes(&aDataID, sizeof(aDataID));
				theDataIDList->AddTail(aDataID);
			}
		}
		else
		{
			int aCount = theDataIDList->mSize;
			theContext.SyncInt(aCount);
			for (PvzpListNode<uint32_t>* aNode = theDataIDList->mHead; aNode != nullptr; aNode = aNode->mNext)
			{
				uint32_t aDataID = aNode->mValue;
				theContext.SyncBytes(&aDataID, sizeof(aDataID));
			}
		}
	}
	catch (std::exception&)
	{
		return;
	}
}

static void SyncParticleEmitter(PvzpParticleSystem* theParticleSystem, PvzpParticleEmitter* theParticleEmitter, SaveGameContext& theContext)
{
	int aEmitterDefIndex = 0;
	if (theContext.mReading)
	{
		theContext.SyncInt(aEmitterDefIndex);
		theParticleEmitter->mParticleSystem = theParticleSystem;
		theParticleEmitter->mEmitterDef = &theParticleSystem->mParticleDef->mEmitterDefs[aEmitterDefIndex];
	}
	else
	{
		aEmitterDefIndex = (reinterpret_cast<intptr_t>(theParticleEmitter->mEmitterDef) -
			reinterpret_cast<intptr_t>(theParticleSystem->mParticleDef->mEmitterDefs)) / sizeof(PvzpEmitterDefinition);
		theContext.SyncInt(aEmitterDefIndex);
	}

	theContext.SyncImage(theParticleEmitter->mImageOverride);
	SyncDataIDList((PvzpList<uint32_t>*)&theParticleEmitter->mParticleList, theContext, &theParticleSystem->mParticleHolder->mParticleListNodeAllocator);
	for (PvzpListNode<ParticleID>* aNode = theParticleEmitter->mParticleList.mHead; aNode != nullptr; aNode = aNode->mNext)
	{
		PvzpParticle* aParticle = theParticleSystem->mParticleHolder->mParticles.DataArrayGet(static_cast<uint32_t>(aNode->mValue));
		if (theContext.mReading)
		{
			aParticle->mParticleEmitter = theParticleEmitter;
		}
	}
}

static void SyncParticleSystem(Board* theBoard, PvzpParticleSystem* theParticleSystem, SaveGameContext& theContext)
{
	theContext.SyncParticleDef(theParticleSystem->mParticleDef);
	if (theContext.mReading)
	{
		theParticleSystem->mParticleHolder = theBoard->mApp->mEffectSystem->mParticleHolder.get();
	}

	SyncDataIDList((PvzpList<uint32_t>*)&theParticleSystem->mEmitterList, theContext, &theParticleSystem->mParticleHolder->mEmitterListNodeAllocator);
	for (PvzpListNode<ParticleEmitterID>* aNode = theParticleSystem->mEmitterList.mHead; aNode != nullptr; aNode = aNode->mNext)
	{
		PvzpParticleEmitter* aEmitter = theParticleSystem->mParticleHolder->mEmitters.DataArrayGet(static_cast<uint32_t>(aNode->mValue));
		SyncParticleEmitter(theParticleSystem, aEmitter, theContext);
	}
}

static void SyncReanimation(Board* theBoard, Reanimation* theReanimation, SaveGameContext& theContext)
{
	theContext.SyncReanimationDef(theReanimation->mDefinition);
	if (theContext.mReading)
	{
		theReanimation->mReanimationHolder = theBoard->mApp->mEffectSystem->mReanimationHolder.get();
	}

	if (theReanimation->mDefinition->mTracks.count != 0)
	{
		int aSize = theReanimation->mDefinition->mTracks.count * sizeof(ReanimatorTrackInstance);
		if (theContext.mReading)
		{
			theReanimation->mTrackInstances = (ReanimatorTrackInstance*)FindGlobalAllocator(aSize)->Calloc(aSize);
		}
		theContext.SyncBytes(theReanimation->mTrackInstances, aSize);

		for (int aTrackIndex = 0; aTrackIndex < theReanimation->mDefinition->mTracks.count; aTrackIndex++)
		{
			ReanimatorTrackInstance& aTrackInstance = theReanimation->mTrackInstances[aTrackIndex];
			theContext.SyncImage(aTrackInstance.mImageOverride);

			if (theContext.mReading)
			{
				aTrackInstance.mBlendTransform.mText = "";
				PVZP_ASSERT(aTrackInstance.mBlendTransform.mFont == nullptr);
				PVZP_ASSERT(aTrackInstance.mBlendTransform.mImage == nullptr);
			}
			else
			{
				PVZP_ASSERT(aTrackInstance.mBlendTransform.mText[0] == 0);
				PVZP_ASSERT(aTrackInstance.mBlendTransform.mFont == nullptr);
				PVZP_ASSERT(aTrackInstance.mBlendTransform.mImage == nullptr);
			}
		}
	}
}

static void SyncTrail(Board* theBoard, Trail* theTrail, SaveGameContext& theContext)
{
	theContext.SyncTrailDef(theTrail->mDefinition);
	if (theContext.mReading)
	{
		theTrail->mTrailHolder = theBoard->mApp->mEffectSystem->mTrailHolder.get();
	}
}

template <typename T>
constexpr size_t LegacyDataArrayCopySize = sizeof(T);

#if defined(__clang__)
// The legacy raw save format intentionally depends on this compiler's non-standard-layout ABI.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Winvalid-offsetof"
#endif
// Keep the previous raw slot layouts for the legacy reader.
template <>
constexpr size_t LegacyDataArrayCopySize<Zombie> = offsetof(Zombie, mHasIceShroomAftershock);
template <>
constexpr size_t LegacyDataArrayCopySize<Plant> = offsetof(Plant, mKelpSecondTargetID);
template <>
constexpr size_t LegacyDataArrayCopySize<Projectile> = offsetof(Projectile, mRicochetDamage);
template <>
constexpr size_t LegacyDataArrayCopySize<GridItem> = offsetof(GridItem, mVaseZombieSpawn);

#if defined(__clang__)
#pragma clang diagnostic pop
#endif
template <typename T>
struct LegacyDataArrayItem
{
	static constexpr size_t ItemSize = (LegacyDataArrayCopySize<T> + alignof(T) - 1) / alignof(T) * alignof(T);
	alignas(T) uint8_t mItem[ItemSize];
	unsigned int mID;
};

template <typename T> inline static void SyncDataArray(SaveGameContext& theContext, DataArray<T>& theDataArray)
{
	theContext.SyncUInt32(theDataArray.mFreeListHead);
	theContext.SyncUInt32(theDataArray.mMaxUsedCount);
	theContext.SyncUInt32(theDataArray.mSize);
	auto aBlock = std::make_unique<LegacyDataArrayItem<T>[]>(theDataArray.mMaxUsedCount);
	if (!theContext.mReading)
	{
		for (uint32_t i = 0; i < theDataArray.mMaxUsedCount; i++)
		{
			auto& aSlot = aBlock[i];
			std::copy_n(reinterpret_cast<uint8_t*>(&theDataArray.DataArrayGetItemAt(i)), LegacyDataArrayCopySize<T>, aSlot.mItem);
			aSlot.mID = theDataArray.DataArrayGetIDAt(i);
		}
	}
	theContext.SyncBytes(aBlock.get(), theDataArray.mMaxUsedCount * sizeof(aBlock[0]));
	if (!theContext.mReading)
		return;

	for (uint32_t i = 0; i < theDataArray.mMaxUsedCount; i++)
	{
		auto& aSlot = aBlock[i];
		theDataArray.DataArrayGetIDAt(i) = aSlot.mID;
		if (aSlot.mID & DATA_ARRAY_KEY_MASK)
			std::copy_n(aSlot.mItem, LegacyDataArrayCopySize<T>, reinterpret_cast<uint8_t*>(&theDataArray.DataArrayGetItemAt(i)));
	}
}

static void SyncBoard(SaveGameContext& theContext, Board* theBoard)
{
	size_t offset = size_t(&theBoard->mPaused) - size_t(theBoard);
	theContext.SyncBytes(&theBoard->mPaused, sizeof(Board) - offset);

	SyncDataArray(theContext, theBoard->mZombies);
	SyncDataArray(theContext, theBoard->mPlants);
	SyncDataArray(theContext, theBoard->mProjectiles);
	SyncDataArray(theContext, theBoard->mCoins);
	SyncDataArray(theContext, theBoard->mLawnMowers);
	SyncDataArray(theContext, theBoard->mGridItems);
	SyncDataArray(theContext, theBoard->mApp->mEffectSystem->mParticleHolder->mParticleSystems);
	SyncDataArray(theContext, theBoard->mApp->mEffectSystem->mParticleHolder->mEmitters);
	SyncDataArray(theContext, theBoard->mApp->mEffectSystem->mParticleHolder->mParticles);
	SyncDataArray(theContext, theBoard->mApp->mEffectSystem->mReanimationHolder->mReanimations);
	SyncDataArray(theContext, theBoard->mApp->mEffectSystem->mTrailHolder->mTrails);
	SyncDataArray(theContext, theBoard->mApp->mEffectSystem->mAttachmentHolder->mAttachments);

	{
		for (PvzpParticleSystem* aParticle : theBoard->mApp->mEffectSystem->mParticleHolder->mParticleSystems)
		{
			SyncParticleSystem(theBoard, aParticle, theContext);
		}
	}
	{
		for (Reanimation* aReanimation : theBoard->mApp->mEffectSystem->mReanimationHolder->mReanimations)
		{
			SyncReanimation(theBoard, aReanimation, theContext);
		}
	}
	{
		for (Trail* aTrail : theBoard->mApp->mEffectSystem->mTrailHolder->mTrails)
		{
			SyncTrail(theBoard, aTrail, theContext);
		}
	}

	theContext.SyncBytes(theBoard->mCursorObject.get(), sizeof(CursorObject));
	theContext.SyncBytes(theBoard->mCursorPreview.get(), sizeof(CursorPreview));
	theContext.SyncBytes(theBoard->mAdvice.get(), sizeof(MessageWidget));
	// The legacy dump predates magazine charges. Skip its alignment padding per packet.
	auto& aBank = *theBoard->mSeedBank;
#if defined(__clang__)
// The legacy raw save format intentionally depends on this compiler's non-standard-layout ABI.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Winvalid-offsetof"
#endif
	constexpr auto aPacketPrefix = offsetof(SeedPacket, mCharges);
	constexpr auto aLegacyStride = (aPacketPrefix + alignof(SeedPacket) - 1) / alignof(SeedPacket) * alignof(SeedPacket);
	theContext.SyncBytes(&aBank, offsetof(SeedBank, mSeedPackets));
	for (int i = 0; i < SEEDBANK_BASE_MAX; ++i)
	{
		auto& aPacket = aBank.mSeedPackets[i];
		theContext.SyncBytes(&aPacket, aPacketPrefix);
		if constexpr (aLegacyStride > aPacketPrefix)
		{
			uint8_t aPadding[alignof(SeedPacket)]{};
			theContext.SyncBytes(aPadding, aLegacyStride - aPacketPrefix);
		}
	}
	theContext.SyncBytes(&aBank.mSlotMachinePlantings, sizeof(SeedBank) - offsetof(SeedBank, mSlotMachinePlantings));
#if defined(__clang__)
#pragma clang diagnostic pop
#endif
	theContext.SyncBytes(theBoard->mChallenge.get(), sizeof(Challenge));
	theContext.SyncBytes(theBoard->mApp->mMusic.get(), sizeof(Music));

	if (theContext.mReading)
	{
		if (theContext.ByteLeftToRead() < 4)
		{
			theContext.mFailed = true;
		}

		if (theContext.mFailed || theContext.mBuffer.ReadUInt32() != SAVE_FILE_MAGIC_NUMBER)
		{
			theContext.mFailed = true;
		}
	}
	else
	{
		theContext.mBuffer.WriteUInt32(SAVE_FILE_MAGIC_NUMBER);
	}
}

bool LawnLoadGame(Board* theBoard, const std::string& theFilePath)
{
	PuppeteerSideTable::ClearBoard(theBoard);
	TombRaiserSideTable::ClearBoard(theBoard);
	SnapdragonSideTable::ClearBoard(theBoard);
	SolarSageSideTable::ClearBoard(theBoard);
	MeteorShowerSideTable::ClearBoard(theBoard);
	if (LawnLoadGameV4(theBoard, theFilePath))
	{
		PvzpLogLn("Loaded save game (v4)");
		return true;
	}

	SaveGameContext aContext;
	aContext.mFailed = false;
	aContext.mReading = true;
	if (!gSexyAppBase->ReadBufferFromFile(theFilePath, &aContext.mBuffer, false))
	{
		return false;
	}

	SaveFileHeader aHeader;
	aContext.SyncBytes(&aHeader, sizeof(aHeader));
	if (aHeader.mMagicNumber != SAVE_FILE_MAGIC_NUMBER || aHeader.mBuildVersion != SAVE_FILE_VERSION || aHeader.mBuildDate != SAVE_FILE_DATE)
	{
		return false;
	}

	SyncBoard(aContext, theBoard);
	if (aContext.mFailed)
	{
		return false;
	}

	PvzpLogLn("Loaded save game (legacy)");
	for (Zombie* aZombie : theBoard->mZombies)
	{
		aZombie->mElement = MigrateLegacyElement(aZombie->mIceTrapCounter, aZombie->mLegacyFreezeMeter,
			aZombie->mLegacyFreezeImmuneCounter, aZombie->mLegacyFreezeDecayDelayCounter);
	}
	FixBoardAfterLoad(theBoard);
	theBoard->mApp->mGameScene = GameScenes::SCENE_PLAYING;
	return true;
}

bool LawnSaveGame(Board* theBoard, const std::string& theFilePath)
{
	std::vector<uint8_t> aPayload;
	if (!WriteChunkV4(aPayload, SAVE4_CHUNK_BOARD_BASE, theBoard)) return false;
	if (!WriteChunkV4(aPayload, SAVE4_CHUNK_ZOMBIES, theBoard)) return false;
	if (!WriteChunkV4(aPayload, SAVE4_CHUNK_PLANTS, theBoard)) return false;
	if (!WriteChunkV4(aPayload, SAVE4_CHUNK_PROJECTILES, theBoard)) return false;
	if (!WriteChunkV4(aPayload, SAVE4_CHUNK_COINS, theBoard)) return false;
	if (!WriteChunkV4(aPayload, SAVE4_CHUNK_MOWERS, theBoard)) return false;
	if (!WriteChunkV4(aPayload, SAVE4_CHUNK_GRIDITEMS, theBoard)) return false;
	if (!WriteChunkV4(aPayload, SAVE4_CHUNK_PARTICLE_EMITTERS, theBoard)) return false;
	if (!WriteChunkV4(aPayload, SAVE4_CHUNK_PARTICLE_PARTICLES, theBoard)) return false;
	if (!WriteChunkV4(aPayload, SAVE4_CHUNK_PARTICLE_SYSTEMS, theBoard)) return false;
	if (!WriteChunkV4(aPayload, SAVE4_CHUNK_REANIMATIONS, theBoard)) return false;
	if (!WriteChunkV4(aPayload, SAVE4_CHUNK_TRAILS, theBoard)) return false;
	if (!WriteChunkV4(aPayload, SAVE4_CHUNK_ATTACHMENTS, theBoard)) return false;
	if (!WriteChunkV4(aPayload, SAVE4_CHUNK_CURSOR, theBoard)) return false;
	if (!WriteChunkV4(aPayload, SAVE4_CHUNK_CURSOR_PREVIEW, theBoard)) return false;
	if (!WriteChunkV4(aPayload, SAVE4_CHUNK_ADVICE, theBoard)) return false;
	if (!WriteChunkV4(aPayload, SAVE4_CHUNK_SEEDBANK, theBoard)) return false;
	if (!WriteChunkV4(aPayload, SAVE4_CHUNK_SEEDPACKETS, theBoard)) return false;
	if (!WriteChunkV4(aPayload, SAVE4_CHUNK_CHALLENGE, theBoard)) return false;
	if (!WriteChunkV4(aPayload, SAVE4_CHUNK_MUSIC, theBoard)) return false;

	SaveFileHeaderV4 aHeader{};
	memcpy(aHeader.mMagic, SAVE_FILE_MAGIC_V4, sizeof(aHeader.mMagic));
	aHeader.mVersion = ToLE32(SAVE_FILE_V4_VERSION);
	aHeader.mPayloadSize = ToLE32(static_cast<uint32_t>(aPayload.size()));
	aHeader.mPayloadCrc = ToLE32(crc32(0, reinterpret_cast<Bytef*>(aPayload.data()), static_cast<uint32_t>(aPayload.size())));

	std::vector<uint8_t> aOutBuffer;
	aOutBuffer.resize(sizeof(aHeader) + aPayload.size());
	memcpy(aOutBuffer.data(), &aHeader, sizeof(aHeader));
	memcpy(aOutBuffer.data() + sizeof(aHeader), aPayload.data(), aPayload.size());

	return gSexyAppBase->WriteBytesToFile(theFilePath, aOutBuffer.data(), static_cast<int>(aOutBuffer.size()));
}
