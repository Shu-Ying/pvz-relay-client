#pragma once

#include "../System/BattleHud.h"
#include "../System/RelayCloudSaveLayout.h"
#include "../System/RelayDraftUiModel.h"
#include "../../PvzpLib/PvzpCommon.h"
#include "../../Resources.h"
#include "GameButton.h"
#include "FileSystem.h"
#include "SexyAppBase.h"
#include "graphics/Font.h"
#include "graphics/Graphics.h"
#include "graphics/SysFont.h"
#include "widget/EditWidget.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <memory>
#include <string>
#include <string_view>

namespace RelaySlateUi
{
using Box = RelayCloudSaveLayout::Box;

namespace Colors
{
inline constexpr Sexy::Color PanelBg(24, 31, 44, 235);
inline constexpr Sexy::Color PanelBorder(68, 82, 108, 255);
inline constexpr Sexy::Color PanelInnerShadow(12, 16, 24, 180);

inline constexpr Sexy::Color CardBg(30, 38, 54, 245);
inline constexpr Sexy::Color CardBorder(76, 92, 120, 255);
inline constexpr Sexy::Color InputFocusBg(34, 42, 58, 250);
inline constexpr Sexy::Color GoldBorder(232, 186, 84, 255);
inline constexpr Sexy::Color SelectedCardBg(64, 54, 34, 235);

inline constexpr Sexy::Color GoldBtnBg(146, 108, 42, 245);
inline constexpr Sexy::Color GoldBtnHover(172, 128, 52, 255);
inline constexpr Sexy::Color GoldBtnPressed(126, 92, 34, 255);
inline constexpr Sexy::Color GoldBtnBorder(245, 215, 110, 255);
inline constexpr Sexy::Color GoldBtnText(255, 246, 214, 255);

inline constexpr Sexy::Color SlateBtnBg(46, 56, 76, 245);
inline constexpr Sexy::Color SlateBtnHover(62, 76, 102, 255);
inline constexpr Sexy::Color SlateBtnPressed(36, 44, 62, 255);
inline constexpr Sexy::Color SlateBtnBorder(96, 114, 148, 255);
inline constexpr Sexy::Color SlateBtnText(232, 238, 248, 255);

inline constexpr Sexy::Color DangerBtnBg(58, 34, 38, 240);
inline constexpr Sexy::Color DangerBtnHover(78, 42, 48, 255);
inline constexpr Sexy::Color DangerBtnBorder(186, 98, 106, 255);
inline constexpr Sexy::Color DangerBtnText(255, 214, 217, 255);

inline constexpr Sexy::Color DisabledBg(28, 34, 46, 165);
inline constexpr Sexy::Color DisabledBorder(60, 70, 88, 165);
inline constexpr Sexy::Color DisabledText(130, 142, 162, 185);

inline constexpr Sexy::Color TextTitle(245, 215, 110, 255);
inline constexpr Sexy::Color TextPrimary(242, 246, 252, 255);
inline constexpr Sexy::Color TextSecondary(154, 168, 190, 255);
inline constexpr Sexy::Color StatusText(216, 226, 240, 255);
inline constexpr Sexy::Color MutedLightText(200, 211, 228, 255);
inline constexpr Sexy::Color TextGreen(92, 224, 122, 255);
inline constexpr Sexy::Color TextAmber(245, 185, 81, 255);
inline constexpr Sexy::Color TextCoral(255, 107, 107, 255);
inline constexpr Sexy::Color TextShadow(10, 14, 22, 210);

inline constexpr Sexy::Color StatusPillBg(34, 43, 60, 240);
inline constexpr Sexy::Color StatusPillBorder(82, 98, 128, 255);
inline constexpr Sexy::Color GoldPillBg(232, 186, 84, 245);
inline constexpr Sexy::Color GoldPillText(30, 24, 16, 255);

// Draft modal & 4-state hex palette (unified with slate-gold system)
inline constexpr Sexy::Color DraftModalBg(24, 31, 44, 242);
inline constexpr Sexy::Color DraftModalBorder(92, 110, 142, 255);
inline constexpr Sexy::Color DraftGoldAccent(232, 186, 84, 220);
inline constexpr Sexy::Color DraftTroughBg(18, 24, 36, 235);
inline constexpr Sexy::Color DraftCardHoverBg(42, 54, 76, 250);
inline constexpr Sexy::Color TextSun(255, 216, 89, 255);
inline constexpr Sexy::Color PurpleCardGlow(186, 128, 255, 190);
inline constexpr Sexy::Color InheritPillBg(120, 78, 24, 245);
inline constexpr Sexy::Color InheritPillBorder(245, 215, 110, 255);
inline constexpr Sexy::Color InheritPillText(255, 243, 196, 255);
inline constexpr Sexy::Color ResetHintBorder(96, 178, 200, 210);
inline constexpr Sexy::Color ResetHintText(200, 240, 250, 255);

inline constexpr Sexy::Color TierSilver(159, 176, 200, 255);
inline constexpr Sexy::Color TierGold(232, 186, 84, 255);
inline constexpr Sexy::Color PrismaticCyan(110, 231, 245, 255);
inline constexpr Sexy::Color PrismaticPurple(192, 132, 252, 255);
inline constexpr Sexy::Color PrismaticPink(244, 114, 182, 255);

inline constexpr Sexy::Color PollutionBg(42, 20, 32, 240);
inline constexpr Sexy::Color PollutionDivider(168, 72, 112, 220);
inline constexpr Sexy::Color PollutionBorder(168, 72, 112, 230);
inline constexpr Sexy::Color PollutionDot(194, 82, 139, 255);
inline constexpr Sexy::Color PollutionText(255, 212, 226, 255);

inline constexpr Sexy::Color AmplifyCyan(110, 231, 245, 255);
inline constexpr Sexy::Color AmplifyPillBg(22, 74, 88, 245);
inline constexpr Sexy::Color AmplifyText(232, 255, 255, 255);

inline constexpr Sexy::Color PactCrimson(255, 77, 141, 255);
inline constexpr Sexy::Color PactBorder(230, 73, 128, 255);
inline constexpr Sexy::Color PactPurple(168, 85, 247, 255);
inline constexpr Sexy::Color PactPillBg(86, 22, 48, 245);
inline constexpr Sexy::Color PactText(255, 227, 238, 255);
inline constexpr Sexy::Color PactTransmuteHint(245, 183, 200, 255);
inline constexpr Sexy::Color PlaqueTitleDark(35, 20, 8, 255);
inline constexpr Sexy::Color PlaqueTitleHighlight(251, 224, 148, 178);
} // namespace Colors

namespace Detail
{
inline std::unique_ptr<Sexy::SysFont> LoadUprightFont(int pixelSize, bool bold)
{
	if (!Sexy::gSexyAppBase)
		return nullptr;
	// Strictly lock to project font zh-CN-font.ttf (never fall back to Microsoft YaHei or OS system fonts).
	constexpr const char* kRelPaths[] = {
		"data/zh-CN-font.ttf",
		"zh-CN-font.ttf",
		"assets/ui/zh-CN-font.ttf",
		"local/zh-CN/data/zh-CN-font.ttf",
		"local/zh-CN-font.ttf",
		"../zh-CN/data/zh-CN-font.ttf",
		"../zh-CN-font.ttf",
		"../../../local/zh-CN/data/zh-CN-font.ttf",
		"../../../local/zh-CN-font.ttf",
	};
	for (const char* path : kRelPaths)
	{
		if (auto font = Sexy::SysFont::Load(Sexy::gSexyAppBase, path, pixelSize, bold, false, false, false))
			return font;
	}
#ifndef __ANDROID__
	if (const char* base = SDL_GetBasePath())
	{
		const std::string baseDir(base);
		const std::array<std::string, 5> kAbsPaths = {
			baseDir + "data/zh-CN-font.ttf",
			baseDir + "zh-CN-font.ttf",
			baseDir + "assets/ui/zh-CN-font.ttf",
			baseDir + "../../../local/zh-CN/data/zh-CN-font.ttf",
			baseDir + "../../../local/zh-CN-font.ttf",
		};
		for (const auto& path : kAbsPaths)
		{
			if (auto font = Sexy::SysFont::Load(Sexy::gSexyAppBase, path, pixelSize, bold, false, false, false))
				return font;
		}
	}
#endif
	return nullptr;
}

// Pairs project zh-CN-font.ttf (crisp upright FreeType CJK/Unicode) with native upright geometric
// FONT_CONTINUUMBOLD14 for ASCII digits, currency, and operators (0-9, $, %, /, +, -, ., A-Z, a-z).
// Eliminates FZShaoEr's slanted/handwritten Latin digits and BrianneTod italic bitmaps without
// ever falling back to Microsoft YaHei or allocating extra scaled font textures.
class UprightMixedFont final : public Sexy::_Font
{
public:
	std::shared_ptr<Sexy::SysFont> mCjkFont;
	Sexy::_Font* mAsciiFont = nullptr;
	float mAsciiScale = 1.0f;

	UprightMixedFont(std::shared_ptr<Sexy::SysFont> cjkFont, Sexy::_Font* asciiFont, int pixelSize)
		: mCjkFont(std::move(cjkFont)),
		  mAsciiFont(asciiFont),
		  mAsciiScale(std::clamp(static_cast<float>(pixelSize) * 0.80f / 15.0f, 0.50f, 1.50f))
	{
		if (mCjkFont)
		{
			mAscent = mCjkFont->mAscent;
			mAscentPadding = mCjkFont->mAscentPadding;
			mHeight = mCjkFont->mHeight;
			mLineSpacingOffset = mCjkFont->mLineSpacingOffset;
		}
	}

	static constexpr bool UseAsciiFont(char32_t ch) noexcept
	{
		return ch >= 0x21 && ch <= 0x7E;
	}

	void SyncAsciiFont(Sexy::_Font* asciiFont) noexcept
	{
		if (!mAsciiFont && asciiFont)
			mAsciiFont = asciiFont;
	}

	int CharWidth(char32_t theChar) override
	{
		if (mAsciiFont && UseAsciiFont(theChar))
			return std::max(1, static_cast<int>(std::lround(mAsciiFont->CharWidth(theChar) * mAsciiScale)));
		return mCjkFont ? mCjkFont->CharWidth(theChar) : 0;
	}

	int CharWidthKern(char32_t theChar, char32_t thePrevChar) override
	{
		const bool curAscii = (mAsciiFont != nullptr) && UseAsciiFont(theChar);
		const bool prevAscii = (mAsciiFont != nullptr) && thePrevChar != 0 && UseAsciiFont(thePrevChar);
		if (curAscii && prevAscii)
			return std::max(1, static_cast<int>(std::lround(mAsciiFont->CharWidthKern(theChar, thePrevChar) * mAsciiScale)));
		if (!curAscii && !prevAscii)
			return mCjkFont ? mCjkFont->CharWidthKern(theChar, thePrevChar) : 0;
		return CharWidth(theChar);
	}

	int StringWidth(std::string_view theString) override
	{
		if (theString.empty())
			return 0;
		if (!mAsciiFont)
			return mCjkFont ? mCjkFont->StringWidth(theString) : 0;

		int total = 0;
		std::size_t pos = 0;
		while (pos < theString.size())
		{
			const std::size_t runStart = pos;
			char32_t firstCh = 0;
			if (!Sexy::UTF8DecodeNext(theString, pos, firstCh))
				break;
			const bool isAsciiRun = UseAsciiFont(firstCh);
			while (pos < theString.size())
			{
				std::size_t nextPos = pos;
				char32_t nextCh = 0;
				if (!Sexy::UTF8DecodeNext(theString, nextPos, nextCh))
					break;
				if (UseAsciiFont(nextCh) != isAsciiRun)
					break;
				pos = nextPos;
			}
			const std::string_view run = theString.substr(runStart, pos - runStart);
			if (isAsciiRun)
				total += static_cast<int>(std::lround(mAsciiFont->StringWidth(run) * mAsciiScale));
			else if (mCjkFont)
				total += mCjkFont->StringWidth(run);
		}
		return total;
	}

	void DrawString(Sexy::Graphics* g, int theX, int theY, std::string_view theString,
		const Sexy::Color& theColor, const Sexy::Rect& theClipRect) override
	{
		if (!g || theString.empty())
			return;
		if (!mAsciiFont)
		{
			if (mCjkFont)
				mCjkFont->DrawString(g, theX, theY, theString, theColor, theClipRect);
			return;
		}

		int penX = theX;
		std::size_t pos = 0;
		while (pos < theString.size())
		{
			const std::size_t runStart = pos;
			char32_t firstCh = 0;
			if (!Sexy::UTF8DecodeNext(theString, pos, firstCh))
				break;
			const bool isAsciiRun = UseAsciiFont(firstCh);
			while (pos < theString.size())
			{
				std::size_t nextPos = pos;
				char32_t nextCh = 0;
				if (!Sexy::UTF8DecodeNext(theString, nextPos, nextCh))
					break;
				if (UseAsciiFont(nextCh) != isAsciiRun)
					break;
				pos = nextPos;
			}
			const std::string_view run = theString.substr(runStart, pos - runStart);
			if (isAsciiRun)
			{
				Sexy::Graphics runG(*g);
				runG.mClipRect = runG.mClipRect.Intersection(theClipRect);
				runG.SetLinearBlend(true);
				runG.SetScale(mAsciiScale, mAsciiScale, static_cast<float>(penX), static_cast<float>(theY));
				mAsciiFont->DrawString(&runG, penX, theY, run, theColor, runG.mClipRect);
				penX += static_cast<int>(std::lround(mAsciiFont->StringWidth(run) * mAsciiScale));
			}
			else if (mCjkFont)
			{
				mCjkFont->DrawString(g, penX, theY, run, theColor, theClipRect);
				penX += mCjkFont->StringWidth(run);
			}
		}
	}

	Sexy::_Font* Duplicate() override
	{
		return new UprightMixedFont(*this);
	}
};

struct FontSlotCache
{
	struct ScaledFontEntry
	{
		int mPixelSize = 0;
		bool mBold = false;
		bool mAttempted = false;
		std::string mAttemptedResDir;
		std::unique_ptr<UprightMixedFont> mFont;
	};

	std::array<std::unique_ptr<UprightMixedFont>, 8> mFonts{};
	std::array<bool, 8> mAttempted{};
	std::array<std::string, 8> mAttemptedResDir{};
	std::vector<ScaledFontEntry> mScaledFonts;
	bool mLoggedMiss = false;

	void Release()
	{
		for (auto& f : mFonts)
			f.reset();
		mAttempted.fill(false);
		for (auto& dir : mAttemptedResDir)
			dir.clear();
		mScaledFonts.clear();
		mLoggedMiss = false;
	}
};

inline FontSlotCache& SharedFontCache()
{
	static FontSlotCache sCache;
	return sCache;
}

inline Sexy::_Font* CachedUprightFont(int slot, int pixelSize, bool bold, Sexy::_Font* fallback)
{
	Sexy::_Font* uprightFallback = Sexy::FONT_CONTINUUMBOLD14 ? Sexy::FONT_CONTINUUMBOLD14 : fallback;
	if (slot < 0 || slot >= 8)
		return uprightFallback;
	auto& cache = SharedFontCache();
	const std::size_t idx = static_cast<std::size_t>(slot);
	const std::string& curResDir = Sexy::GetResourceFolder();
	if (!cache.mFonts[idx] && (!cache.mAttempted[idx] || cache.mAttemptedResDir[idx] != curResDir))
	{
		cache.mAttempted[idx] = true;
		cache.mAttemptedResDir[idx] = curResDir;
		if (auto sysFont = LoadUprightFont(pixelSize, bold))
		{
			cache.mFonts[idx] = std::make_unique<UprightMixedFont>(
				std::shared_ptr<Sexy::SysFont>(std::move(sysFont)),
				Sexy::FONT_CONTINUUMBOLD14,
				pixelSize);
		}
		else if (!cache.mLoggedMiss)
		{
			cache.mLoggedMiss = true;
			SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
				"RelaySlateUi: failed to load zh-CN-font.ttf (resDir='%s'); using upright ContinuumBold fallback",
				curResDir.c_str());
		}
	}
	if (cache.mFonts[idx])
	{
		cache.mFonts[idx]->SyncAsciiFont(Sexy::FONT_CONTINUUMBOLD14);
		return static_cast<Sexy::_Font*>(cache.mFonts[idx].get());
	}
	return uprightFallback;
}

inline Sexy::_Font* CachedScaledUprightFont(int pixelSize, bool bold, Sexy::_Font* fallback)
{
	const int clampedSize = std::clamp(pixelSize, 9, 28);
	// Reuse fixed slots whenever (pixelSize, bold) matches a standard slot.
	if (!bold)
	{
		if (clampedSize == 13) return CachedUprightFont(0, 13, false, fallback);
		if (clampedSize == 11) return CachedUprightFont(4, 11, false, fallback);
	}
	else
	{
		if (clampedSize == 15) return CachedUprightFont(1, 15, true, fallback);
		if (clampedSize == 16) return CachedUprightFont(2, 16, true, fallback);
		if (clampedSize == 19) return CachedUprightFont(3, 19, true, fallback);
		if (clampedSize == 11) return CachedUprightFont(5, 11, true, fallback);
		if (clampedSize == 14) return CachedUprightFont(6, 14, true, fallback);
		if (clampedSize == 10) return CachedUprightFont(7, 10, true, fallback);
	}

	Sexy::_Font* uprightFallback = Sexy::FONT_CONTINUUMBOLD14 ? Sexy::FONT_CONTINUUMBOLD14 : fallback;
	auto& cache = SharedFontCache();
	const std::string& curResDir = Sexy::GetResourceFolder();
	FontSlotCache::ScaledFontEntry* entry = nullptr;
	for (auto& e : cache.mScaledFonts)
	{
		if (e.mPixelSize == clampedSize && e.mBold == bold)
		{
			entry = &e;
			break;
		}
	}
	if (!entry)
	{
		cache.mScaledFonts.push_back({clampedSize, bold, false, {}, nullptr});
		entry = &cache.mScaledFonts.back();
	}
	if (!entry->mFont && (!entry->mAttempted || entry->mAttemptedResDir != curResDir))
	{
		entry->mAttempted = true;
		entry->mAttemptedResDir = curResDir;
		if (auto sysFont = LoadUprightFont(clampedSize, bold))
		{
			entry->mFont = std::make_unique<UprightMixedFont>(
				std::shared_ptr<Sexy::SysFont>(std::move(sysFont)),
				Sexy::FONT_CONTINUUMBOLD14,
				clampedSize);
		}
	}
	if (entry->mFont)
	{
		entry->mFont->SyncAsciiFont(Sexy::FONT_CONTINUUMBOLD14);
		return static_cast<Sexy::_Font*>(entry->mFont.get());
	}
	return uprightFallback;
}
} // namespace Detail

inline int ScalePx(int px, float scale)
{
	if (scale >= 0.999f)
		return px;
	return static_cast<int>(std::lround(static_cast<float>(px) * scale));
}

inline void ReleaseSharedResources()
{
	Detail::SharedFontCache().Release();
}

// Keep the whole HUD run (including digits) in the project TTF.
inline Sexy::_Font* HudFont(int size)
{
	const int slot = size >= 19 ? 3 : size >= 15 ? 1 : size == 14 ? 6 : size == 13 ? 0 : size == 11 ? 4 : 7;
	constexpr int sizes[] = {13, 15, 16, 19, 11, 11, 14, 10};
	auto* fallback = Detail::CachedUprightFont(slot, sizes[slot], slot != 0 && slot != 4, nullptr);
	const auto& mixed = Detail::SharedFontCache().mFonts[slot];
	return mixed ? static_cast<Sexy::_Font*>(mixed->mCjkFont.get()) : fallback;
}

inline Sexy::_Font* BodyFont()
{
	return Detail::CachedUprightFont(0, 13, false, HudFont(13));
}

inline Sexy::_Font* BodyFont(float scale)
{
	if (scale >= 0.999f)
		return BodyFont();
	return Detail::CachedScaledUprightFont(ScalePx(13, scale), false, HudFont(13));
}

inline Sexy::_Font* HeadingFont()
{
	return Detail::CachedUprightFont(1, 15, true, HudFont(15));
}

inline Sexy::_Font* HeadingFont(float scale)
{
	if (scale >= 0.999f)
		return HeadingFont();
	return Detail::CachedScaledUprightFont(ScalePx(15, scale), true, HudFont(15));
}

inline Sexy::_Font* ButtonFont()
{
	return Detail::CachedUprightFont(2, 16, true, HudFont(15));
}

inline Sexy::_Font* ButtonFont(float scale)
{
	if (scale >= 0.999f)
		return ButtonFont();
	return Detail::CachedScaledUprightFont(ScalePx(16, scale), true, HudFont(15));
}

inline Sexy::_Font* TitleFont()
{
	return Detail::CachedUprightFont(3, 19, true, HudFont(15));
}

inline Sexy::_Font* SmallFont()
{
	return Detail::CachedUprightFont(4, 11, false, HudFont(13));
}

inline Sexy::_Font* SmallBoldFont()
{
	return Detail::CachedUprightFont(5, 11, true, HudFont(13));
}

inline Sexy::_Font* CompactFont()
{
	return Detail::CachedScaledUprightFont(12, false, HudFont(13));
}

inline Sexy::_Font* CardTitleFont()
{
	return Detail::CachedUprightFont(6, 14, true, HudFont(15));
}

inline Sexy::_Font* MicroBoldFont()
{
	return Detail::CachedUprightFont(7, 10, true, HudFont(13));
}

inline int BaselineY(int y, int h, Sexy::_Font* font)
{
	if (!font)
		return y + h / 2;
	const int ascent = font->GetAscent();
	const int descent = std::max(0, font->GetDescent());
	return y + (h + ascent - descent) / 2;
}

inline std::string TruncateUtf8(std::string_view text, Sexy::_Font* font, int maxWidth)
{
	if (!font || maxWidth <= 0 || text.empty())
		return {};
	std::string full(text);
	if (font->StringWidth(full) <= maxWidth)
		return full;
	const std::string ellipsis = "...";
	const int ellW = font->StringWidth(ellipsis);
	if (ellW >= maxWidth)
		return ellipsis;
	std::size_t best = 0;
	std::size_t i = 0;
	while (i < text.size())
	{
		unsigned char c = static_cast<unsigned char>(text[i]);
		std::size_t step = 1;
		if ((c & 0xE0) == 0xC0) step = 2;
		else if ((c & 0xF0) == 0xE0) step = 3;
		else if ((c & 0xF8) == 0xF0) step = 4;
		if (i + step > text.size())
			step = text.size() - i;
		std::string candidate(text.substr(0, i + step));
		if (font->StringWidth(candidate) + ellW > maxWidth)
			break;
		best = i + step;
		i += step;
	}
	return std::string(text.substr(0, best)) + ellipsis;
}

inline std::string TruncateUtf8Bytes(std::string_view text, std::size_t maxBytes)
{
	if (text.size() <= maxBytes)
		return std::string(text);
	std::size_t i = 0;
	std::size_t best = 0;
	while (i < text.size())
	{
		unsigned char c = static_cast<unsigned char>(text[i]);
		std::size_t step = 1;
		if ((c & 0xE0) == 0xC0) step = 2;
		else if ((c & 0xF0) == 0xE0) step = 3;
		else if ((c & 0xF8) == 0xF0) step = 4;
		if (i + step > maxBytes)
			break;
		i += step;
		best = i;
	}
	return std::string(text.substr(0, best));
}

inline std::vector<std::string> WrapUtf8Lines(std::string_view text, Sexy::_Font* font, int maxWidth, int maxLines)
{
	std::vector<std::string> lines;
	if (!font || maxWidth <= 0 || maxLines <= 0 || text.empty())
		return lines;
	auto isAsciiTokenChar = [](unsigned char c) noexcept -> bool {
		return c >= 0x21u && c <= 0x7Eu;
	};
	auto utf8Step = [](std::string_view s, std::size_t pos) noexcept -> std::size_t {
		const unsigned char c = static_cast<unsigned char>(s[pos]);
		std::size_t step = 1;
		if ((c & 0xE0u) == 0xC0u) step = 2;
		else if ((c & 0xF0u) == 0xE0u) step = 3;
		else if ((c & 0xF8u) == 0xF0u) step = 4;
		return std::min(step, s.size() - pos);
	};

	std::size_t paraStart = 0;
	while (paraStart <= text.size() && static_cast<int>(lines.size()) < maxLines)
	{
		const std::size_t nl = text.find('\n', paraStart);
		std::string_view remaining = (nl == std::string_view::npos)
			? text.substr(paraStart)
			: text.substr(paraStart, nl - paraStart);
		if (!remaining.empty() && remaining.back() == '\r')
			remaining.remove_suffix(1);
		paraStart = (nl == std::string_view::npos) ? (text.size() + 1) : (nl + 1);
		if (remaining.empty())
			continue;

		while (!remaining.empty() && static_cast<int>(lines.size()) < maxLines)
		{
			if (static_cast<int>(lines.size()) == maxLines - 1)
			{
				lines.push_back(TruncateUtf8(remaining, font, maxWidth));
				break;
			}
			if (font->StringWidth(remaining) <= maxWidth)
			{
				lines.emplace_back(remaining);
				break;
			}
			std::size_t best = 0;
			std::size_t pos = 0;
			while (pos < remaining.size())
			{
				const unsigned char c = static_cast<unsigned char>(remaining[pos]);
				std::size_t next = pos;
				if (isAsciiTokenChar(c))
				{
					// Keep contiguous ASCII numeric/operator/word tokens (e.g. "1/4", "+25%", "-5%") intact.
					while (next < remaining.size() && isAsciiTokenChar(static_cast<unsigned char>(remaining[next])))
						++next;
					if (font->StringWidth(remaining.substr(0, next)) <= maxWidth)
					{
						best = next;
						pos = next;
						continue;
					}
					if (best == 0)
					{
						// Single ASCII token wider than maxWidth: fit as many chars as possible.
						std::size_t sub = pos;
						while (sub < next && font->StringWidth(remaining.substr(0, sub + 1)) <= maxWidth)
							++sub;
						best = std::max<std::size_t>(1, sub);
					}
					break;
				}
				next = pos + utf8Step(remaining, pos);
				if (font->StringWidth(remaining.substr(0, next)) > maxWidth)
					break;
				best = next;
				pos = next;
			}
			if (best == 0)
				best = utf8Step(remaining, 0);
			std::string_view slice = remaining.substr(0, best);
			while (!slice.empty() && slice.back() == ' ')
				slice.remove_suffix(1);
			lines.emplace_back(slice.empty() ? remaining.substr(0, best) : slice);
			remaining.remove_prefix(best);
			while (!remaining.empty() && remaining.front() == ' ')
				remaining.remove_prefix(1);
		}
	}
	return lines;
}

// Draws a completely closed beveled box where inner fill NEVER overwrites the border pixels,
// ensuring top, bottom, left, and right edges have identical brightness at all DPI/scales.
inline void DrawClosedBeveledBox(Sexy::Graphics* g, const Box& box, int radius,
	const Sexy::Color& fillCol, const Sexy::Color& borderCol, int borderThickness = 1, bool topInnerShadow = false)
{
	if (!g || box.w <= 2 || box.h <= 2)
		return;
	const int r = std::clamp(radius, 0, 2);
	const int t = std::clamp(borderThickness, 1, 2);
	Sexy::Graphics draw(*g);

	// 1. Inner fill strictly inset by 1px so it never overlaps outer border pixels
	const Box inner{box.x + 1, box.y + 1, std::max(0, box.w - 2), std::max(0, box.h - 2)};
	if (!inner.Empty())
	{
		BattleHud::DrawBeveledRect(&draw, inner.x, inner.y, inner.w, inner.h, std::max(0, r - 1), fillCol);
		if (topInnerShadow && inner.w > 2 && inner.h > 2)
		{
			draw.SetColor(Colors::PanelInnerShadow);
			draw.FillRect(inner.x + 1, inner.y, std::max(0, inner.w - 2), 1);
			draw.FillRect(inner.x, inner.y + 1, 1, std::max(0, inner.h - 2));
		}
	}

	// 2. Crisp closed outer border (all 4 sides + beveled corners)
	draw.SetColor(borderCol);
	// Top & bottom edges
	draw.FillRect(box.x + r, box.y, std::max(0, box.w - 2 * r), t);
	draw.FillRect(box.x + r, box.y + box.h - t, std::max(0, box.w - 2 * r), t);
	// Left & right edges
	draw.FillRect(box.x, box.y + r, t, std::max(0, box.h - 2 * r));
	draw.FillRect(box.x + box.w - t, box.y + r, t, std::max(0, box.h - 2 * r));
	if (r >= 1)
	{
		// Connect corner pixels cleanly for r=1 or r=2
		draw.FillRect(box.x + 1, box.y + 1, 1, 1);
		draw.FillRect(box.x + box.w - 2, box.y + 1, 1, 1);
		draw.FillRect(box.x + 1, box.y + box.h - 2, 1, 1);
		draw.FillRect(box.x + box.w - 2, box.y + box.h - 2, 1, 1);
	}
}

inline void DrawFilledDot6(Sexy::Graphics* g, int x, int y, const Sexy::Color& color)
{
	if (!g)
		return;
	g->SetColor(color);
	g->FillRect(x + 1, y, 4, 1);
	g->FillRect(x, y + 1, 6, 4);
	g->FillRect(x + 1, y + 5, 4, 1);
}

inline void DrawStringLiteral(Sexy::Graphics* g, std::string_view text, int x, int y,
	Sexy::_Font* font, const Sexy::Color& color, DrawStringJustification align = DS_ALIGN_LEFT)
{
	if (!g || !font || text.empty())
		return;
	int drawX = x;
	if (align == DS_ALIGN_RIGHT || align == DS_ALIGN_RIGHT_VERTICAL_MIDDLE)
		drawX -= font->StringWidth(text);
	else if (align == DS_ALIGN_CENTER || align == DS_ALIGN_CENTER_VERTICAL_MIDDLE)
		drawX -= font->StringWidth(text) / 2;
	font->DrawString(g, drawX, y, text, color, g->mClipRect);
}

inline void DrawTextClipped(Sexy::Graphics* g, std::string_view text, Sexy::_Font* font,
	const Sexy::Color& color, const Box& box, DrawStringJustification align = DS_ALIGN_LEFT, bool shadow = false)
{
	if (!g || !font || text.empty() || box.Empty())
		return;
	const std::string fitted = TruncateUtf8(text, font, box.w);
	if (fitted.empty())
		return;
	Sexy::Graphics textG(*g);
	textG.ClipRect(box.x, box.y - 2, box.w, box.h + 4);
	const int baseY = BaselineY(box.y, box.h, font);
	int drawX = box.x;
	if (align == DS_ALIGN_CENTER)
		drawX = box.x + box.w / 2;
	else if (align == DS_ALIGN_RIGHT)
		drawX = box.Right();
	if (shadow)
		DrawStringLiteral(&textG, fitted, drawX + 1, baseY + 1, font, Colors::TextShadow, align);
	DrawStringLiteral(&textG, fitted, drawX, baseY, font, color, align);
}

inline void DrawSecondaryPanel(Sexy::Graphics* g, const Box& box, bool goldBorder = false)
{
	if (!g || box.Empty())
		return;
	DrawClosedBeveledBox(g, box, 2, Colors::PanelBg,
		goldBorder ? Colors::GoldBorder : Colors::PanelBorder, goldBorder ? 2 : 1, true);
}

inline void DrawCard(Sexy::Graphics* g, const Box& box, bool selected, bool hovered, bool enabled)
{
	if (!g || box.Empty())
		return;
	const Sexy::Color bg = !enabled ? Colors::DisabledBg
		: selected ? Colors::SelectedCardBg
		: hovered ? Sexy::Color(38, 48, 68, 248) : Colors::CardBg;
	const Sexy::Color border = !enabled ? Colors::DisabledBorder
		: selected ? Colors::GoldBorder
		: hovered ? Sexy::Color(112, 134, 170, 255) : Colors::CardBorder;
	DrawClosedBeveledBox(g, box, 2, bg, border, (enabled && selected) ? 2 : 1, false);
}

inline void DrawSlateButton(Sexy::Graphics* g, const Box& box, std::string_view label,
	bool primaryGold, bool hovered, bool enabled, Sexy::_Font* font = nullptr, bool pressed = false)
{
	if (!g || box.Empty())
		return;
	if (!font)
		font = BodyFont();
	const Sexy::Color bg = !enabled ? Colors::DisabledBg
		: primaryGold ? (pressed ? Colors::GoldBtnPressed : hovered ? Colors::GoldBtnHover : Colors::GoldBtnBg)
		: (pressed ? Colors::SlateBtnPressed : hovered ? Colors::SlateBtnHover : Colors::SlateBtnBg);
	const Sexy::Color border = !enabled ? Colors::DisabledBorder
		: primaryGold ? Colors::GoldBtnBorder : Colors::SlateBtnBorder;
	const Sexy::Color textCol = !enabled ? Colors::DisabledText
		: primaryGold ? Colors::GoldBtnText : Colors::SlateBtnText;
	DrawClosedBeveledBox(g, box, 2, bg, border, 1, false);
	if (enabled && !pressed && box.w > 4)
	{
		g->SetColor(primaryGold ? Sexy::Color(255, 232, 156, 55) : Sexy::Color(160, 182, 218, 35));
		g->FillRect(box.x + 2, box.y + 1, box.w - 4, 1);
	}
	DrawTextClipped(g, label, font, textCol, {box.x + 4, box.y + (pressed ? 1 : 0), std::max(1, box.w - 8), box.h},
		DS_ALIGN_CENTER, enabled);
}

inline void DrawDangerButton(Sexy::Graphics* g, const Box& box, std::string_view label, bool hovered, bool enabled)
{
	if (!g || box.Empty())
		return;
	const Sexy::Color bg = !enabled ? Colors::DisabledBg : hovered ? Colors::DangerBtnHover : Colors::DangerBtnBg;
	const Sexy::Color border = !enabled ? Colors::DisabledBorder : Colors::DangerBtnBorder;
	const Sexy::Color textCol = !enabled ? Colors::DisabledText : Colors::DangerBtnText;
	DrawClosedBeveledBox(g, box, 2, bg, border, 1, false);
	DrawTextClipped(g, label, BodyFont(), textCol, {box.x + 4, box.y, std::max(1, box.w - 8), box.h},
		DS_ALIGN_CENTER, enabled);
}

inline void DrawStatusPill(Sexy::Graphics* g, const Box& box, std::string_view text, bool showGreenDot = false,
	Sexy::_Font* font = nullptr, int borderThickness = 1)
{
	if (!g || box.Empty())
		return;
	if (!font)
		font = BodyFont();
	DrawClosedBeveledBox(g, box, 2, Colors::StatusPillBg, Colors::StatusPillBorder, borderThickness, false);
	if (showGreenDot)
	{
		const int dotX = box.x + 8;
		const int dotY = box.y + (box.h - 6) / 2;
		DrawFilledDot6(g, dotX, dotY, Colors::TextGreen);
		DrawTextClipped(g, text, font, Colors::StatusText,
			{dotX + 10, box.y, std::max(1, box.Right() - (dotX + 10) - 8), box.h}, DS_ALIGN_LEFT, false);
	}
	else
	{
		DrawTextClipped(g, text, font, Colors::StatusText,
			{box.x + 8, box.y, std::max(1, box.w - 16), box.h}, DS_ALIGN_CENTER, false);
	}
}

inline void DrawGoldBadge(Sexy::Graphics* g, const Box& box, std::string_view text, Sexy::_Font* font = nullptr)
{
	if (!g || box.Empty())
		return;
	if (!font)
		font = BodyFont();
	BattleHud::DrawBeveledRect(g, box.x, box.y, box.w, box.h, 2, Colors::GoldPillBg);
	DrawTextClipped(g, text, font, Colors::GoldPillText,
		{box.x + 3, box.y, std::max(1, box.w - 6), box.h}, DS_ALIGN_CENTER, false);
}

inline void StyleEditWidget(Sexy::EditWidget* widget, float scale = 1.0f)
{
	if (!widget)
		return;
	widget->SetFont(HeadingFont(scale));
	widget->mColors.mBkg = Sexy::Color(0, 0, 0, 0);
	widget->mColors.mOutline = Sexy::Color(0, 0, 0, 0);
	widget->mColors.mText = Colors::TextPrimary;
	widget->mColors.mHilite = Sexy::Color(74, 102, 148, 220);
	widget->mColors.mHiliteText = Sexy::Color::White;
}

inline int EditWidgetInsetX(float scale = 1.0f)
{
	return std::max(6, ScalePx(10, scale));
}

inline void PositionEditWidget(Sexy::EditWidget* widget, const Box& box, float scale = 1.0f)
{
	if (!widget)
		return;
	const int insetX = EditWidgetInsetX(scale);
	const int insetY = std::max(3, ScalePx(5, scale));
	widget->Resize(box.x + insetX, box.y + insetY, std::max(24, box.w - insetX * 2), std::max(16, box.h - insetY * 2));
}

inline void DrawInputBox(Sexy::Graphics* g, const Box& box, Sexy::EditWidget* widget,
	std::string_view placeholder, bool focused, Sexy::_Font* font = nullptr, float scale = 1.0f)
{
	if (!g || box.Empty())
		return;
	if (!font)
		font = BodyFont(scale);
	const Sexy::Color bg = focused ? Colors::InputFocusBg : Colors::CardBg;
	const Sexy::Color border = focused ? Colors::GoldBorder : Colors::CardBorder;
	DrawClosedBeveledBox(g, box, 2, bg, border, focused ? 2 : 1, true);
	if (widget && widget->mString.empty() && !placeholder.empty())
	{
		// Caret draws at [box.x + insetX + 4, box.x + insetX + 6]; shift placeholder to insetX + 8 when focused.
		const int insetX = EditWidgetInsetX(scale);
		const int phX = box.x + (focused ? insetX + 8 : insetX);
		DrawTextClipped(g, placeholder, font, Colors::TextSecondary,
			{phX, box.y, std::max(1, box.Right() - phX - insetX), box.h}, DS_ALIGN_LEFT, false);
	}
}

inline void DrawThickSegment(Sexy::Graphics* g, int x0, int y0, int x1, int y1, int thickness, const Sexy::Color& color)
{
	g->SetColor(color);
	const int dx = x1 - x0;
	const int dy = y1 - y0;
	const int steps = std::max(std::abs(dx), std::abs(dy));
	if (steps <= 0)
	{
		g->FillRect(x0 - thickness / 2, y0 - thickness / 2, thickness, thickness);
		return;
	}
	for (int i = 0; i <= steps; ++i)
	{
		const int px = x0 + dx * i / steps;
		const int py = y0 + dy * i / steps;
		g->FillRect(px - thickness / 2, py - thickness / 2, thickness, thickness);
	}
}

inline void DrawVectorCheckbox(Sexy::Graphics* g, const Box& visualBox, bool checked, bool hovered, bool enabled)
{
	if (!g || visualBox.Empty())
		return;
	const Sexy::Color bg = !enabled ? Colors::DisabledBg
		: checked ? Sexy::Color(26, 44, 38, 245)
		: hovered ? Sexy::Color(38, 48, 66, 245) : Colors::CardBg;
	const Sexy::Color border = !enabled ? Colors::DisabledBorder
		: checked ? Colors::TextGreen
		: hovered ? Colors::GoldBorder : Colors::CardBorder;
	DrawClosedBeveledBox(g, visualBox, 2, bg, border, 1, true);
	if (checked)
	{
		const Sexy::Color checkCol = enabled ? Colors::TextGreen : Colors::DisabledText;
		const int x1 = visualBox.x + visualBox.w * 22 / 100;
		const int y1 = visualBox.y + visualBox.h * 52 / 100;
		const int x2 = visualBox.x + visualBox.w * 43 / 100;
		const int y2 = visualBox.y + visualBox.h * 74 / 100;
		const int x3 = visualBox.x + visualBox.w * 80 / 100;
		const int y3 = visualBox.y + visualBox.h * 27 / 100;
		const int stroke = visualBox.w >= 18 ? 3 : 2;
		DrawThickSegment(g, x1, y1, x2, y2, stroke, checkCol);
		DrawThickSegment(g, x2, y2, x3, y3, stroke, checkCol);
	}
}

struct ArrowSwitcherLayout
{
	Box frame;
	Box leftBtn;
	Box rightBtn;
	Box valueBox;
};

inline ArrowSwitcherLayout ComputeArrowSwitcher(const Box& frame)
{
	ArrowSwitcherLayout out;
	out.frame = frame;
	const int btnH = std::max(18, frame.h - 2);
	const int btnW = std::min(32, std::max(22, frame.w / 4));
	out.leftBtn = {frame.x + 1, frame.y + 1, btnW, btnH};
	out.rightBtn = {frame.Right() - 1 - btnW, frame.y + 1, btnW, btnH};
	out.valueBox = {out.leftBtn.Right() + 2, frame.y + 1,
		std::max(1, out.rightBtn.x - out.leftBtn.Right() - 4), btnH};
	return out;
}

inline void DrawFilledTriangle(Sexy::Graphics* g, int x0, int y0, int x1, int y1, int x2, int y2, const Sexy::Color& color)
{
	Sexy::Point pts[3] = {{x0, y0}, {x1, y1}, {x2, y2}};
	g->SetColor(color);
	g->PolyFill(pts, 3);
}

inline void DrawArrowSwitcher(Sexy::Graphics* g, const ArrowSwitcherLayout& layout,
	std::string_view valueText, bool canDecrement, bool canIncrement,
	bool leftHovered, bool rightHovered, bool enabled,
	std::string_view greenPrefix = {}, std::string_view whiteSuffix = {},
	Sexy::_Font* font = nullptr)
{
	if (!g || layout.frame.Empty())
		return;
	DrawClosedBeveledBox(g, layout.frame, 2,
		enabled ? Colors::CardBg : Colors::DisabledBg,
		enabled ? Colors::CardBorder : Colors::DisabledBorder, 1, true);

	auto drawArrowBtn = [&](const Box& btn, bool isLeft, bool active, bool hovered)
	{
		const bool canClick = enabled && active;
		const Sexy::Color btnBg = !canClick ? Colors::DisabledBg
			: hovered ? Colors::SlateBtnHover : Colors::SlateBtnBg;
		const Sexy::Color btnBorder = !canClick ? Colors::DisabledBorder
			: hovered ? Colors::GoldBorder : Colors::SlateBtnBorder;
		const Sexy::Color triCol = !canClick ? Colors::DisabledText
			: hovered ? Colors::TextTitle : Colors::TextPrimary;
		DrawClosedBeveledBox(g, btn, 2, btnBg, btnBorder, 1, false);
		const int cx = btn.x + btn.w / 2;
		const int cy = btn.y + btn.h / 2;
		const int triH = std::clamp(btn.h / 6, 3, 5);
		const int triTip = triH;
		const int triBack = std::max(3, triH - 1);
		if (isLeft)
			DrawFilledTriangle(g, cx - triTip, cy, cx + triBack, cy - triH, cx + triBack, cy + triH, triCol);
		else
			DrawFilledTriangle(g, cx + triTip, cy, cx - triBack, cy - triH, cx - triBack, cy + triH, triCol);
	};

	drawArrowBtn(layout.leftBtn, true, canDecrement, leftHovered);
	drawArrowBtn(layout.rightBtn, false, canIncrement, rightHovered);

	if (!font)
		font = HeadingFont();
	if (!greenPrefix.empty() && enabled)
	{
		const std::string pStr(greenPrefix);
		const std::string sStr(whiteSuffix);
		const int pW = font->StringWidth(pStr);
		const int sW = font->StringWidth(sStr);
		constexpr int numUnitGap = 4;
		const int totalW = pW + (sStr.empty() ? 0 : (numUnitGap + sW));
		const int startX = layout.valueBox.x + (layout.valueBox.w - totalW) / 2;
		const int baseY = BaselineY(layout.valueBox.y, layout.valueBox.h, font);
		Sexy::Graphics textG(*g);
		textG.ClipRect(layout.valueBox.x, layout.valueBox.y - 2, layout.valueBox.w, layout.valueBox.h + 4);
		PvzpDrawString(&textG, pStr, startX, baseY, font, Colors::TextGreen, DS_ALIGN_LEFT);
		if (!sStr.empty())
			PvzpDrawString(&textG, sStr, startX + pW + numUnitGap, baseY, font, Colors::TextPrimary, DS_ALIGN_LEFT);
	}
	else
	{
		DrawTextClipped(g, valueText, font, enabled ? Colors::TextPrimary : Colors::DisabledText,
			layout.valueBox, DS_ALIGN_CENTER, false);
	}
}

// Forward declaration so DrawCustomStoneButton can delegate scaled stone frames cleanly.
inline void DrawNativeStoneButtonFrame(Sexy::Graphics* g, const Box& box, bool pressed, bool hovered, bool enabled);

// Draws a native stone button texture with custom upright text (#F5D76E gold primary or #F2F6FC white secondary).
inline void DrawCustomStoneButton(Sexy::Graphics* g, LawnStoneButton* btn, bool primaryGold, Sexy::_Font* font = nullptr)
{
	if (!g || !btn || !btn->mVisible || btn->mWidth <= 0)
		return;
	if (!font)
		font = ButtonFont();
	const bool isDown = btn->IsButtonDown();
	if (Sexy::IMAGE_BUTTON_LEFT && btn->mHeight != Sexy::IMAGE_BUTTON_LEFT->mHeight)
		DrawNativeStoneButtonFrame(g, {btn->mX, btn->mY, btn->mWidth, btn->mHeight}, isDown, btn->mIsOver, !btn->mDisabled);
	else
		DrawStoneButton(g, btn->mX, btn->mY, btn->mWidth, btn->mHeight, isDown, btn->mIsOver, "");
	const Sexy::Color textCol = btn->mDisabled ? Colors::DisabledText
		: primaryGold ? Colors::TextTitle : Colors::TextPrimary;
	DrawTextClipped(g, btn->mLabel, font, textCol,
		{btn->mX + 8, btn->mY + (isDown ? 1 : 0), std::max(1, btn->mWidth - 16), btn->mHeight},
		DS_ALIGN_CENTER, !btn->mDisabled);
}

inline void DrawCustomStoneButton(Sexy::Graphics* g, const std::unique_ptr<LawnStoneButton>& btn, bool primaryGold,
	Sexy::_Font* font = nullptr)
{
	DrawCustomStoneButton(g, btn.get(), primaryGold, font);
}

inline void StyleStoneButton(LawnStoneButton* btn, bool primaryGold)
{
	if (!btn)
		return;
	const Sexy::Color col = primaryGold ? Colors::TextTitle : Colors::TextPrimary;
	btn->mColors.mLabel = col;
	btn->mColors.mLabelHilite = primaryGold ? Sexy::Color(255, 240, 165) : Sexy::Color::White;
}

inline void StyleStoneButton(const std::unique_ptr<LawnStoneButton>& btn, bool primaryGold)
{
	StyleStoneButton(btn.get(), primaryGold);
}

// Draws the native 3-slice gray stone button texture cleanly scaled to any exact Box (e.g. 192x38, 196x38, 136x34).
// Never tints the gray stone muddy brown; disabled state uses cool slate desaturation only.
inline void DrawNativeStoneButtonFrame(Sexy::Graphics* g, const Box& box, bool pressed, bool hovered, bool enabled)
{
	if (!g || box.Empty())
		return;
	Sexy::Image* leftImg = (pressed && enabled) ? Sexy::IMAGE_BUTTON_DOWN_LEFT : Sexy::IMAGE_BUTTON_LEFT;
	Sexy::Image* midImg = (pressed && enabled) ? Sexy::IMAGE_BUTTON_DOWN_MIDDLE : Sexy::IMAGE_BUTTON_MIDDLE;
	Sexy::Image* rightImg = (pressed && enabled) ? Sexy::IMAGE_BUTTON_DOWN_RIGHT : Sexy::IMAGE_BUTTON_RIGHT;
	if (!leftImg || !midImg || !rightImg || leftImg->mHeight <= 0)
	{
		DrawClosedBeveledBox(g, box, 2, enabled ? Colors::SlateBtnBg : Colors::DisabledBg,
			enabled ? (hovered ? Colors::GoldBorder : Colors::SlateBtnBorder) : Colors::DisabledBorder, 1, false);
		return;
	}

	Sexy::Graphics btnG(*g);
	btnG.SetLinearBlend(true);
	if (!enabled)
	{
		btnG.SetColorizeImages(true);
		btnG.SetColor(Sexy::Color(138, 146, 162, 178));
	}
	else if (hovered && !pressed)
	{
		btnG.SetColorizeImages(true);
		btnG.SetColor(Sexy::Color(255, 255, 255, 255));
	}

	const float scaleY = static_cast<float>(box.h) / static_cast<float>(leftImg->mHeight);
	int leftW = std::max(8, static_cast<int>(std::lround(leftImg->mWidth * scaleY)));
	int rightW = std::max(8, static_cast<int>(std::lround(rightImg->mWidth * scaleY)));
	if (leftW + rightW > box.w)
	{
		leftW = box.w / 2;
		rightW = box.w - leftW;
	}
	const int midW = std::max(0, box.w - leftW - rightW);
	const int drawX = box.x + ((pressed && enabled) ? 1 : 0);

	btnG.DrawImage(leftImg, Sexy::Rect(drawX, box.y, leftW, box.h),
		Sexy::Rect(0, 0, leftImg->mWidth, leftImg->mHeight));
	if (midW > 0)
	{
		btnG.DrawImage(midImg, Sexy::Rect(drawX + leftW, box.y, midW, box.h),
			Sexy::Rect(0, 0, midImg->mWidth, midImg->mHeight));
	}
	btnG.DrawImage(rightImg, Sexy::Rect(drawX + leftW + midW, box.y, rightW, box.h),
		Sexy::Rect(0, 0, rightImg->mWidth, rightImg->mHeight));

	if (!enabled)
	{
		// Cool neutral slate veil so disabled stone buttons remain legible and never muddy.
		BattleHud::DrawBeveledRect(g, box.x + 2, box.y + 2, std::max(1, box.w - 4), std::max(1, box.h - 4), 2,
			Sexy::Color(22, 28, 40, 108));
	}
	else if (hovered && !pressed)
	{
		// Soft additive surface lift instead of a harsh 1px yellow box.
		Sexy::Graphics glowG(*g);
		glowG.SetDrawMode(Sexy::Graphics::DRAWMODE_ADDITIVE);
		BattleHud::DrawBeveledRect(&glowG, box.x + 2, box.y + 2, std::max(1, box.w - 4), std::max(1, box.h - 4), 2,
			Sexy::Color(255, 244, 210, 28));
	}
}

// Pure-code vector mini icons (immune to font glyph gaps such as U+2600 sun symbol).
inline void DrawMiniCoinIcon(Sexy::Graphics* g, int cx, int cy, int radius = 5,
	const Sexy::Color& rimCol = Sexy::Color(245, 215, 110, 255),
	const Sexy::Color& fillCol = Sexy::Color(214, 158, 46, 255))
{
	if (!g || radius < 3)
		return;
	const int d = radius * 2;
	BattleHud::DrawBeveledRect(g, cx - radius, cy - radius, d, d, 2, rimCol);
	BattleHud::DrawBeveledRect(g, cx - radius + 1, cy - radius + 1, d - 2, d - 2, 1, fillCol);
	g->SetColor(Sexy::Color(255, 246, 200, 235));
	g->FillRect(cx - 1, cy - radius + 2, 2, d - 4);
}

inline void DrawMiniSunIcon(Sexy::Graphics* g, int cx, int cy, int radius = 5,
	const Sexy::Color& sunCol = Colors::TextSun)
{
	if (!g || radius < 3)
		return;
	const int coreR = std::max(2, radius - 2);
	g->SetColor(sunCol);
	// 4 cardinal rays
	g->FillRect(cx, cy - radius, 1, 2);
	g->FillRect(cx, cy + radius - 1, 1, 2);
	g->FillRect(cx - radius, cy, 2, 1);
	g->FillRect(cx + radius - 1, cy, 2, 1);
	// 4 diagonal ray dots
	const int diag = std::max(2, radius - 1);
	g->FillRect(cx - diag, cy - diag, 1, 1);
	g->FillRect(cx + diag, cy - diag, 1, 1);
	g->FillRect(cx - diag, cy + diag, 1, 1);
	g->FillRect(cx + diag, cy + diag, 1, 1);
	// Warm disc core + bright center
	BattleHud::DrawBeveledRect(g, cx - coreR, cy - coreR, coreR * 2 + 1, coreR * 2 + 1, 1, sunCol);
	g->SetColor(Sexy::Color(255, 248, 210, std::min(255, sunCol.mAlpha)));
	g->FillRect(cx - 1, cy - 1, 2, 2);
}

inline void DrawMiniTriangleUp(Sexy::Graphics* g, int cx, int cy, int halfW, int halfH, const Sexy::Color& color)
{
	if (!g || halfW <= 0 || halfH <= 0)
		return;
	DrawFilledTriangle(g, cx, cy - halfH, cx - halfW, cy + halfH, cx + halfW, cy + halfH, color);
}

inline void DrawMiniDiamond(Sexy::Graphics* g, int cx, int cy, int halfSize, const Sexy::Color& color)
{
	if (!g || halfSize <= 0)
		return;
	Sexy::Point pts[4] = {
		{cx, cy - halfSize},
		{cx + halfSize, cy},
		{cx, cy + halfSize},
		{cx - halfSize, cy},
	};
	g->SetColor(color);
	g->PolyFill(pts, 4);
}

inline std::vector<std::string> WrapTextForFont(std::string_view text, Sexy::_Font* font, int maxWidth)
{
	if (!font || text.empty())
		return {};
	return RelayDraftUi::WrapUtf8Lines(text, maxWidth, [font](std::string_view s) {
		return font->StringWidth(s);
	});
}

inline int DrawWrappedTextClipped(Sexy::Graphics* g, std::string_view text, Sexy::_Font* font,
	const Sexy::Color& color, const Box& box, DrawStringJustification align = DS_ALIGN_CENTER,
	int lineSpacingDelta = 0, bool centerVertically = false, bool shadow = false)
{
	if (!g || !font || text.empty() || box.Empty())
		return 0;
	const auto lines = WrapTextForFont(text, font, box.w);
	if (lines.empty())
		return 0;
	const int lineH = std::max(font->GetAscent() + 2, font->GetLineSpacing() + lineSpacingDelta);
	const int totalH = static_cast<int>(lines.size()) * lineH;
	int startY = box.y;
	if (centerVertically && totalH < box.h)
		startY = box.y + (box.h - totalH) / 2;

	Sexy::Graphics textG(*g);
	textG.ClipRect(box.x, box.y, box.w, box.h);
	for (std::size_t i = 0; i < lines.size(); ++i)
	{
		const int rowY = startY + static_cast<int>(i) * lineH;
		if (rowY > box.Bottom())
			break;
		const int baseY = BaselineY(rowY, lineH, font);
		int drawX = box.x;
		if (align == DS_ALIGN_CENTER || align == DS_ALIGN_CENTER_VERTICAL_MIDDLE)
			drawX = box.x + box.w / 2;
		else if (align == DS_ALIGN_RIGHT || align == DS_ALIGN_RIGHT_VERTICAL_MIDDLE)
			drawX = box.Right();
		if (shadow)
			DrawStringLiteral(&textG, lines[i], drawX + 1, baseY + 1, font, Colors::TextShadow, align);
		DrawStringLiteral(&textG, lines[i], drawX, baseY, font, color, align);
	}
	return totalH;
}
} // namespace RelaySlateUi
