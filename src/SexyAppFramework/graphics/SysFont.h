// SPDX-License-Identifier: LGPL-3.0-or-later
#pragma once

#include "Font.h"
#include <memory>

namespace Sexy
{
class SexyAppBase;
class SexyMatrix3;

class SysFont final : public _Font
{
public:
	static std::unique_ptr<SysFont> Load(SexyAppBase* theApp, const std::string& thePath,
		int theSize, bool theBold, bool theItalic, bool theShadow, bool theUnderline);

	bool HasGlyph(char32_t theChar) const;
	int StringWidth(std::string_view theString) override;
	int CharWidth(char32_t theChar) override;
	int CharWidthKern(char32_t theChar, char32_t thePrevChar) override;
	void DrawString(Graphics* g, int theX, int theY, std::string_view theString,
		const Color& theColor, const Rect& theClipRect) override;
	void DrawTransformed(Graphics* g, const SexyMatrix3& theMatrix, std::string_view theString, const Color& theColor);
	_Font* Duplicate() override;

private:
	struct Face;
	std::shared_ptr<Face> mFace;

	explicit SysFont(std::shared_ptr<Face> theFace);
	void DrawGlyphs(Graphics* g, int theX, int theY, std::string_view theString,
		const Color& theColor, const Rect& theClipRect, const SexyMatrix3* theMatrix);
};
}
