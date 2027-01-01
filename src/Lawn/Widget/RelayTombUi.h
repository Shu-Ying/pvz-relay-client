#pragma once

#include "RelaySlateUi.h"
#include "../../LawnApp.h"
#include "graphics/GLImage.h"
#include "graphics/GLInterface.h"
#include <format>

namespace RelayTombUi
{
using namespace Sexy;
inline constexpr Color Gold(245, 215, 110), Blue(116, 192, 252), White(238, 243, 250);
inline constexpr Color Green(140, 233, 154), Loss(255, 107, 107);

inline std::string Number(int64_t value)
{
	auto text = std::to_string(value);
	for (int i = static_cast<int>(text.size()) - 3; i > (value < 0 ? 1 : 0); i -= 3)
		text.insert(i, ",");
	return text;
}

inline std::string Clock(uint64_t ms)
{
	return std::format("{:02}:{:02}.{:02}", ms / 60000, ms / 1000 % 60, ms / 10 % 100);
}

template<class... Args>
std::string Format(LawnApp& app, std::string_view id, std::string_view fallback, const Args&... args)
{
	return std::vformat(app.GetString(id, fallback), std::make_format_args(args...));
}

// Use RelaySlateUi upright mixed fonts (zh-CN-font CJK + upright ContinuumBold ASCII) for crisp digits and names.
inline _Font* Face(int size)
{
	if (size >= 19) return RelaySlateUi::TitleFont();
	if (size >= 15) return RelaySlateUi::HeadingFont();
	if (size == 14) return RelaySlateUi::CardTitleFont();
	if (size == 13) return RelaySlateUi::BodyFont();
	if (size == 12) return RelaySlateUi::CompactFont();
	if (size == 11) return RelaySlateUi::SmallFont();
	return RelaySlateUi::MicroBoldFont();
}

inline void Text(Graphics* g, const Rect& r, std::string_view text, int size = 13, Color color = White,
	DrawStringJustification align = DS_ALIGN_CENTER)
{
	auto* font = Face(size);
	for (int smaller : {15, 13, 12, 11, 10})
		if (smaller < size && font && font->StringWidth(std::string(text)) > r.mWidth)
			font = Face(smaller);
	RelaySlateUi::DrawTextClipped(g, text, font, color, {r.mX, r.mY, r.mWidth, r.mHeight}, align, true);
}

inline void Fill(Graphics* g, Rect r, Color c)
{
	g->SetColor(c);
	g->FillRect(r);
}

inline void Well(Graphics* g, Rect r, bool plaque = false)
{
	RelaySlateUi::DrawClosedBeveledBox(g, {r.mX,r.mY,r.mWidth,r.mHeight}, 5,
		plaque ? Color(90,88,107) : Color(46,46,57), Color(125,122,145), 1, true);
}

inline void Dialog(Graphics* g, Rect r, bool skull = true)
{
	Graphics draw(*g);
	draw.SetLinearBlend(true);
	Image* images[3][3] = {
		{IMAGE_DIALOG_TOPLEFT, IMAGE_DIALOG_TOPMIDDLE, IMAGE_DIALOG_TOPRIGHT},
		{IMAGE_DIALOG_CENTERLEFT, IMAGE_DIALOG_CENTERMIDDLE, IMAGE_DIALOG_CENTERRIGHT},
		{IMAGE_DIALOG_BOTTOMLEFT, IMAGE_DIALOG_BOTTOMMIDDLE, IMAGE_DIALOG_BOTTOMRIGHT}
	};
	for (auto& row : images)
		for (auto* image : row)
			if (!image) { Well(g, r, true); return; }
	const int x[] = {r.mX, r.mX + std::min(r.mWidth/3, images[0][0]->mWidth),
		r.mX + r.mWidth - std::min(r.mWidth/3, images[0][2]->mWidth), r.mX + r.mWidth};
	const int y[] = {r.mY, r.mY + std::min(r.mHeight/3, images[0][0]->mHeight),
		r.mY + r.mHeight - std::min(r.mHeight/3, images[2][0]->mHeight), r.mY + r.mHeight};
	for (int j = 0; j < 3; ++j)
		for (int i = 0; i < 3; ++i)
		{
			auto* tile = images[j][i];
			draw.DrawImage(tile, Rect(x[i], y[j], x[i+1]-x[i], y[j+1]-y[j]), Rect(0,0,tile->mWidth,tile->mHeight));
		}
	if (skull && IMAGE_DIALOG_HEADER)
		draw.DrawImage(IMAGE_DIALOG_HEADER, r.mX + (r.mWidth - IMAGE_DIALOG_HEADER->mWidth)/2 - 5, r.mY - 45);
}

inline void Progress(Graphics* g, Rect r, uint64_t left, int total, Color tint)
{
	Well(g, r);
	const int width = int((r.mWidth - 6) * std::min<uint64_t>(left, total) / total);
	if (width <= 0) return;
	for (int i = 0; i < r.mHeight - 6; ++i)
	{
		const int k = 212 - 105 * i / (r.mHeight - 6);
		Fill(g, {r.mX+3, r.mY+3+i, width, 1}, Color(tint.mRed*k/255, tint.mGreen*k/255, tint.mBlue*k/255));
	}
}

inline Rect VoteCard(int width, int i) { return {width/2 - 250 + 256*i, 212, 244, 286}; }
inline Rect VoteButton(Rect card) { return {card.mX + 34, card.mY + 234, 176, 40}; }
inline Rect ConfirmButton() { return {296, 487, 208, 42}; }

inline void Button(Graphics* g, Rect r, std::string_view label, Color color, bool hover)
{
	Graphics stone(*g);
	const int caps = IMAGE_BUTTON_LEFT->mWidth + IMAGE_BUTTON_RIGHT->mWidth;
	const int tile = IMAGE_BUTTON_MIDDLE->mWidth;
	const int w = caps + std::max(1, (r.mWidth - caps + tile/2)/tile)*tile;
	const int h = IMAGE_BUTTON_LEFT->mHeight;
	stone.ClipRect(r);
	stone.SetLinearBlend(true);
	stone.SetScale(float(r.mWidth)/w, float(r.mHeight)/h, float(r.mX), float(r.mY));
	DrawStoneButton(&stone, r.mX, r.mY, w, h, false, hover, "");
	Text(g, {r.mX+12,r.mY,r.mWidth-24,r.mHeight}, label, 15, color);
}

// Measurements on the cropped 768 x 982 texture. Shared destination edges avoid seams.
struct PanelCache
{
	std::unique_ptr<GLImage> mTomb;
	bool mTombAttempted = false;
};
inline PanelCache& Texture()
{
	static PanelCache cache;
	return cache;
}

inline Rect DrawStageClearTombPanel(Graphics* g, LawnApp& app, Rect r)
{
	auto& cache = Texture();
	if (!cache.mTombAttempted)
	{
		cache.mTombAttempted = true;
		const std::string path = "assets/ui/hud_stage_clear_tomb.png";
		cache.mTomb.reset(app.GetImage(path));
#ifndef __ANDROID__
		if (!cache.mTomb)
			if (const char* base = SDL_GetBasePath())
				cache.mTomb.reset(app.GetImage(std::string(base) + path));
#endif
		if (cache.mTomb)
		{
			cache.mTomb->mPurgeBits = false;
			cache.mTomb->mRenderFlags = (cache.mTomb->mRenderFlags & ~RenderImageFlag_Repeat) | RenderImageFlag_UseA8R8G8B8;
		}
	}
	auto* image = cache.mTomb.get();
	const auto scale = [r](int v) { return (v*r.mWidth+384)/768; };
	const int sw = image ? image->mWidth : 0;
	const int sh = image ? image->mHeight : 0;
	const int src[] = {0, sh * 234 / 982, sh * 852 / 982, sh};
	const int dst[] = {r.mY, r.mY+scale(234), r.mY+r.mHeight-scale(130), r.mY+r.mHeight};
	const Rect footer(r.mX+scale(94), dst[3]-scale(76), scale(580), scale(44));
	if (!image || sw < 64 || sh < 64 || dst[2] <= dst[1])
	{
		Dialog(g,r,false);
		Well(g,{r.mX+scale(110),dst[1],r.mWidth-scale(220),std::max(1,dst[2]-dst[1])});
		return footer;
	}
	Graphics draw(*g);
	draw.SetLinearBlend(true);
	for (int i=0; i<3; ++i)
		draw.DrawImage(image, Rect(r.mX,dst[i],r.mWidth,dst[i+1]-dst[i]), Rect(0,src[i],sw,src[i+1]-src[i]));
	return footer;
}
}
