/*
 * Portions of this file are based on the PopCap Games Framework
 * Copyright (C) 2005-2009 PopCap Games, Inc.
 *
 * Copyright (C) 2026 Zhou Qiankang <wszqkzqk@qq.com>
 *
 * SPDX-License-Identifier: LGPL-3.0-or-later AND LicenseRef-PopCap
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

#ifndef __IMAGELIB_H__
#define __IMAGELIB_H__

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace Sexy { class MemoryImage; }
namespace ImageLib
{

struct TextureSource
{
	std::string mRgbPath;
	std::string mAlphaPath;
	uint32_t mAlphaColor = 0xFFFFFF;
	int mAlphaCols = 1;
	int mAlphaRows = 1;
	bool mExplicitAlpha = false;
	// Optional ARGB transform applied to decoded physical pixels before upload.
	uint32_t (*mPixelFilter)(uint32_t) = nullptr;
	// Optional coordinate-aware ARGB transform (argb, x, y, width, height) applied to decoded physical pixels before upload.
	uint32_t (*mRegionPixelFilter)(uint32_t, int, int, int, int) = nullptr;
};

class Image
{
public:
	int						mWidth;
	int						mHeight;
	std::unique_ptr<uint32_t[]>	mBits;
	TextureSource mTextureSource;

public:
	Image();
	virtual ~Image();

	int						GetWidth();
	int						GetHeight();
	uint32_t*				GetBits();
};

bool WriteJPEGImage(const std::string& theFileName, Image* theImage);
bool WritePNGImage(const std::string& theFileName, Image* theImage);
bool WriteTGAImage(const std::string& theFileName, Image* theImage);
extern bool gAutoLoadAlpha;
extern bool gIgnoreJPEG2000Alpha;  // I've noticed alpha in jpeg2000's that shouldn't have alpha so this defaults to true

Image* GetImage(const std::string& theFileName, bool lookForAlphaImage = true, uint32_t theAlphaComposeColor = 0xFFFFFF);
uint64_t ExtensionFingerprint(const std::string& prefix);
bool HasExtension(const std::string& path);
std::string ReadExtension(const std::string& path, size_t prefix = 0, size_t maxBytes = 16 * 1024 * 1024);
Sexy::MemoryImage* ExtensionImage(const std::string& path);
void ClearExtensionImages(bool mapsOnly = false);
bool HasExtMapAsset(const std::string& path);
uint64_t ExtMapFingerprint(const std::string& prefix);
std::unique_ptr<Sexy::MemoryImage> LoadExtMapSlice(const std::string& path, bool hasAlpha = false);
std::unique_ptr<Sexy::MemoryImage> LoadExtMapSprite(const std::string& path);
bool InitHdOverrides(bool theEnabled);
// Candidate order for ext_*.pak lookup. Android prefers <resourceRoot>/bundled first;
// other platforms keep the legacy root order.
std::vector<std::filesystem::path> ExtensionPakSearchOrder(
	const std::vector<std::filesystem::path>& theRoots,
	const std::string& thePakName,
	bool thePreferBundled);
bool HasHdOverride(const TextureSource& theSource);
std::unique_ptr<Image> LoadHdOverride(const TextureSource& theSource, int theWidth, int theHeight);

}

#endif //__IMAGELIB_H__
