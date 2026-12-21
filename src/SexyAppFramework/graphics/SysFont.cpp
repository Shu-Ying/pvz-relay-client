// SPDX-License-Identifier: LGPL-3.0-or-later

#include "SysFont.h"
#include "Graphics.h"
#include "GLInterface.h"
#include "MemoryImage.h"
#include "SexyAppBase.h"
#include "misc/SexyMatrix.h"
#include "paklib/PakInterface.h"
#include <algorithm>
#include <cmath>
#include <mutex>
#include <unordered_map>
#include <vector>
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_SYNTHESIS_H

using namespace Sexy;

namespace
{
int RoundPixels(FT_Pos theValue)
{
	return static_cast<int>(std::lround(theValue / 64.0));
}

struct Glyph
{
	MemoryImage* mImage = nullptr;
	Rect mRect;
	int mLeft = 0;
	int mTop = 0;
};

struct GlyphPage
{
	uint64_t mLastUse = 0;
	std::unique_ptr<MemoryImage> mImage;
	int mX = 1;
	int mY = 1;
	int mRowHeight = 0;
	bool mDirty = false;

	bool Fits(int theWidth, int theHeight)
	{
		if (mX + theWidth >= mImage->GetWidth())
		{
			mX = 1;
			mY += mRowHeight + 2;
			mRowHeight = 0;
		}
		return mX + theWidth < mImage->GetWidth() && mY + theHeight < mImage->GetHeight();
	}
};

struct GlyphCache
{
	int mScaleSteps = 4;
	uint64_t mClock = 0;
	std::unordered_map<FT_UInt, Glyph> mGlyphs;
	std::vector<GlyphPage> mPages;

	Glyph Add(SexyAppBase* theApp, FT_GlyphSlot theSlot)
	{
		const FT_Bitmap& aBitmap = theSlot->bitmap;
		const int aWidth = aBitmap.width, aHeight = aBitmap.rows;
		if (aWidth == 0 || aHeight == 0 || !aBitmap.buffer || aBitmap.pixel_mode != FT_PIXEL_MODE_GRAY)
			return {};
		if (mPages.empty() || !mPages.back().Fits(aWidth, aHeight))
		{
			auto& aPage = mPages.emplace_back();
			aPage.mImage = std::make_unique<MemoryImage>(theApp);
			aPage.mImage->Create(std::max(512, aWidth + 2), std::max(512, aHeight + 2));
		}
		auto& aPage = mPages.back();
		const Rect aRect(aPage.mX, aPage.mY, aWidth, aHeight);
		const int aPitch = aPage.mImage->GetWidth();
		const int aSourcePitch = std::abs(aBitmap.pitch);
		auto* aPixels = aPage.mImage->GetBits();
		for (int y = 0; y < aHeight; ++y)
		{
			const int aRow = aBitmap.pitch < 0 ? aHeight - y - 1 : y;
			const auto* aSource = aBitmap.buffer + aRow * aSourcePitch;
			auto* anOutput = aPixels + (aRect.mY + y) * aPitch + aRect.mX;
			for (int x = 0; x < aWidth; ++x)
				anOutput[x] = 0x00FFFFFFu | (static_cast<uint32_t>(aSource[x]) << 24);
		}
		aPage.mX += aWidth + 2;
		aPage.mRowHeight = std::max(aPage.mRowHeight, aHeight);
		aPage.mDirty = true;
		return Glyph{aPage.mImage.get(), aRect, theSlot->bitmap_left, theSlot->bitmap_top};
	}

	void Commit()
	{
		for (auto& aPage : mPages)
		{
			if (aPage.mDirty)
			{
				aPage.mImage->BitsChanged();
				aPage.mDirty = false;
			}
		}
	}
};
}

struct SysFont::Face
{
	SexyAppBase* mApp;
	int mLogicalSize;
	bool mBold, mItalic, mShadow, mUnderline;
	FT_Library mLibrary = nullptr;
	FT_Face mFont = nullptr;
	std::vector<FT_Byte> mFontBytes;
	int mPixelSize = 0;
	std::unordered_map<FT_UInt, int> mAdvances;
	GlyphCache mScreenCache;
	GlyphCache mSoftwareCache;
	std::unique_ptr<MemoryImage> mSolid;
	std::mutex mMutex;

	Face(SexyAppBase* theApp, int theSize, bool theBold, bool theItalic, bool theShadow, bool theUnderline)
		: mApp(theApp), mLogicalSize(theSize), mBold(theBold), mItalic(theItalic),
		  mShadow(theShadow), mUnderline(theUnderline)
	{
	}

	~Face()
	{
		if (mFont) FT_Done_Face(mFont);
		if (mLibrary) FT_Done_FreeType(mLibrary);
	}

	bool SetPixelSize(int theSize)
	{
		if (theSize == mPixelSize)
			return true;
		if (FT_Set_Pixel_Sizes(mFont, 0, theSize) != 0)
			return false;
		mPixelSize = theSize;
		return true;
	}

	bool LoadGlyph(FT_UInt theGlyph)
	{
		if (FT_Load_Glyph(mFont, theGlyph, FT_LOAD_NO_BITMAP) != 0)
			return false;
		if (mBold && !(mFont->style_flags & FT_STYLE_FLAG_BOLD))
			FT_GlyphSlot_Embolden(mFont->glyph);
		if (mItalic && !(mFont->style_flags & FT_STYLE_FLAG_ITALIC))
			FT_GlyphSlot_Oblique(mFont->glyph);
		return true;
	}

	int Advance(FT_UInt theGlyph)
	{
		auto [anEntry, anInserted] = mAdvances.try_emplace(theGlyph, 0);
		if (anInserted && LoadGlyph(theGlyph))
			anEntry->second = RoundPixels(mFont->glyph->advance.x);
		return anEntry->second;
	}

	int Kern(FT_UInt thePrevGlyph, FT_UInt theGlyph)
	{
		FT_Vector anOffset{};
		if (thePrevGlyph != 0 && theGlyph != 0 && FT_HAS_KERNING(mFont))
			FT_Get_Kerning(mFont, thePrevGlyph, theGlyph, FT_KERNING_DEFAULT, &anOffset);
		return RoundPixels(anOffset.x);
	}
};

SysFont::SysFont(std::shared_ptr<Face> theFace) : mFace(std::move(theFace))
{
	const auto& aMetrics = mFace->mFont->size->metrics;
	mAscent = RoundPixels(aMetrics.ascender);
	mHeight = std::max(RoundPixels(aMetrics.height), mAscent - RoundPixels(aMetrics.descender));
	mAscentPadding = 0;
	mLineSpacingOffset = 0;
}

std::unique_ptr<SysFont> SysFont::Load(SexyAppBase* theApp, const std::string& thePath,
	int theSize, bool theBold, bool theItalic, bool theShadow, bool theUnderline)
{
	std::unique_ptr<PFILE, decltype(&p_fclose)> aFile(p_fopen(thePath.c_str(), "rb"), &p_fclose);
	if (!aFile || theSize <= 0 || p_fseek(aFile.get(), 0, SEEK_END) != 0)
		return nullptr;
	const int aSize = p_ftell(aFile.get());
	if (aSize <= 0 || p_fseek(aFile.get(), 0, SEEK_SET) != 0)
		return nullptr;

	auto aFace = std::make_shared<Face>(theApp, theSize, theBold, theItalic, theShadow, theUnderline);
	aFace->mFontBytes.resize(aSize);
	if (p_fread(aFace->mFontBytes.data(), 1, aSize, aFile.get()) != static_cast<size_t>(aSize) ||
		FT_Init_FreeType(&aFace->mLibrary) != 0 ||
		FT_New_Memory_Face(aFace->mLibrary, aFace->mFontBytes.data(), aSize, 0, &aFace->mFont) != 0 ||
		!FT_IS_SCALABLE(aFace->mFont))
		return nullptr;
	(void)FT_Select_Charmap(aFace->mFont, FT_ENCODING_UNICODE);
	if (!aFace->SetPixelSize(theSize))
		return nullptr;
	return std::unique_ptr<SysFont>(new SysFont(std::move(aFace)));
}

bool SysFont::HasGlyph(char32_t theChar) const
{
	std::scoped_lock aLock(mFace->mMutex);
	return FT_Get_Char_Index(mFace->mFont, theChar) != 0;
}

int SysFont::StringWidth(std::string_view theString)
{
	std::scoped_lock aLock(mFace->mMutex);
	if (!mFace->SetPixelSize(mFace->mLogicalSize))
		return 0;
	int aWidth = 0;
	FT_UInt aPrevious = 0;
	size_t anOffset = 0;
	char32_t aChar;
	while (UTF8DecodeNext(theString, anOffset, aChar))
	{
		const auto anIndex = FT_Get_Char_Index(mFace->mFont, aChar);
		aWidth += mFace->Kern(aPrevious, anIndex) + mFace->Advance(anIndex);
		aPrevious = anIndex;
	}
	return aWidth;
}

int SysFont::CharWidth(char32_t theChar)
{
	return CharWidthKern(theChar, 0);
}

int SysFont::CharWidthKern(char32_t theChar, char32_t thePrevChar)
{
	std::scoped_lock aLock(mFace->mMutex);
	if (!mFace->SetPixelSize(mFace->mLogicalSize))
		return 0;
	const auto aGlyph = FT_Get_Char_Index(mFace->mFont, theChar);
	const auto aPrevious = thePrevChar ? FT_Get_Char_Index(mFace->mFont, thePrevChar) : 0;
	return mFace->Kern(aPrevious, aGlyph) + mFace->Advance(aGlyph);
}

_Font* SysFont::Duplicate()
{
	return new SysFont(*this);
}

void SysFont::DrawString(Graphics* g, int theX, int theY, std::string_view theString,
	const Color& theColor, const Rect& theClipRect)
{
	DrawGlyphs(g, theX, theY, theString, theColor, theClipRect, nullptr);
}

void SysFont::DrawTransformed(Graphics* g, const SexyMatrix3& theMatrix, std::string_view theString, const Color& theColor)
{
	DrawGlyphs(g, 0, 0, theString, theColor, g->mClipRect, &theMatrix);
}

void SysFont::DrawGlyphs(Graphics* g, int theX, int theY, std::string_view theString,
	const Color& theColor, const Rect& theClipRect, const SexyMatrix3* theMatrix)
{
	std::scoped_lock aLock(mFace->mMutex);
	if (theString.empty() || !mFace->SetPixelSize(mFace->mLogicalSize))
		return;

	// Advances and kerning are always hinted at the original logical size.
	std::vector<std::pair<FT_UInt, int>> aLayout;
	int aPen = theX;
	FT_UInt aPrevious = 0;
	size_t anOffset = 0;
	char32_t aChar;
	while (UTF8DecodeNext(theString, anOffset, aChar))
	{
		const auto anIndex = FT_Get_Char_Index(mFace->mFont, aChar);
		aPen += mFace->Kern(aPrevious, anIndex);
		aLayout.emplace_back(anIndex, aPen);
		aPen += mFace->Advance(anIndex);
		aPrevious = anIndex;
	}

	const auto* aDisplay = g->Is3D() ? mFace->mApp->mGLInterface.get() : nullptr;
	const int aScaleSteps = aDisplay ? static_cast<int>(std::lround(
		4.0 * std::clamp(static_cast<double>(aDisplay->mPixelViewport.mHeight) / aDisplay->mHeight, 1.0, 3.0))) : 4;
	auto& aCache = aDisplay ? mFace->mScreenCache : mFace->mSoftwareCache;
	if (aCache.mScaleSteps != aScaleSteps)
	{
		aCache = {};
		aCache.mScaleSteps = aScaleSteps;
	}
	const double aScale = aScaleSteps / 4.0;
	const int aRasterSize = static_cast<int>(std::lround(mFace->mLogicalSize * aScale));
	if (!mFace->SetPixelSize(aRasterSize))
		return;

	// Evict whole atlas pages between strings, never during layout or drawing.
	while (aCache.mPages.size() > 6)
	{
		auto oldest = std::ranges::min_element(aCache.mPages, {}, &GlyphPage::mLastUse);
		std::erase_if(aCache.mGlyphs, [&](const auto& item) { return item.second.mImage == oldest->mImage.get(); });
		aCache.mPages.erase(oldest);
	}
	// Finish writing each page before sending any drawing commands for this string.
	for (const auto& [anIndex, aX] : aLayout)
	{
		auto [anEntry, anInserted] = aCache.mGlyphs.try_emplace(anIndex);
		if (anInserted && mFace->LoadGlyph(anIndex) &&
			FT_Render_Glyph(mFace->mFont->glyph, FT_RENDER_MODE_NORMAL) == 0)
			anEntry->second = aCache.Add(mFace->mApp, mFace->mFont->glyph);
		for (auto& page : aCache.mPages)
			if (page.mImage.get() == anEntry->second.mImage)
				page.mLastUse = ++aCache.mClock;
	}
	aCache.Commit();

	Graphics aDraw(*g);
	aDraw.mClipRect = aDraw.mClipRect.Intersection(theClipRect);
	aDraw.SetColorizeImages(true);
	aDraw.SetLinearBlend(true);
	const float aInv = static_cast<float>(1.0 / aScale);
	SexyTransform2D aGraphicsTransform;
	aGraphicsTransform.m00 = g->mScaleX;
	aGraphicsTransform.m11 = g->mScaleY;
	aGraphicsTransform.m02 = (g->mScaleOrigX - g->mTransX) * (1.0f - g->mScaleX);
	aGraphicsTransform.m12 = (g->mScaleOrigY - g->mTransY) * (1.0f - g->mScaleY);
	const auto& aTransform = theMatrix ? *theMatrix : aGraphicsTransform;

	auto drawGlyphs = [&](const Color& aColor, float aShadowOffset)
	{
		aDraw.SetColor(aColor);
		for (const auto& [anIndex, aX] : aLayout)
		{
			const auto& aGlyph = aCache.mGlyphs.at(anIndex);
			if (!aGlyph.mImage)
				continue;
			SexyTransform2D aQuad;
			aQuad.Scale(aInv, aInv);
			aQuad.Translate(aX + (aGlyph.mLeft + aGlyph.mRect.mWidth * 0.5f) * aInv + aShadowOffset,
				theY + (-aGlyph.mTop + aGlyph.mRect.mHeight * 0.5f) * aInv + aShadowOffset);
			aDraw.DrawImageMatrix(aGlyph.mImage, aTransform * aQuad, aGlyph.mRect, 0, 0);
		}
	};
	if (mFace->mShadow)
		drawGlyphs(Color(0, 0, 0, theColor.mAlpha), 1.0f);
	drawGlyphs(theColor, 0.0f);

	const int aWidth = aPen - theX;
	if (mFace->mUnderline && aWidth > 0)
	{
		if (!mFace->mSolid)
		{
			mFace->mSolid = std::make_unique<MemoryImage>(mFace->mApp);
			mFace->mSolid->Create(1, 1);
			mFace->mSolid->GetBits()[0] = 0xFFFFFFFFu;
			mFace->mSolid->BitsChanged();
		}
		SexyTransform2D aLine;
		aLine.Scale(static_cast<float>(aWidth), 1.0f);
		aLine.Translate(theX + aWidth * 0.5f, theY + 1.5f);
		aDraw.DrawImageMatrix(mFace->mSolid.get(), aTransform * aLine, 0, 0);
	}
}
