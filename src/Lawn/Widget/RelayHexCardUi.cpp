#include "RelayHexCardUi.h"

#include "RelayDraftUi.h"
#include "RelaySlateUi.h"
#include "../SeedPacket.h"
#include "../../LawnApp.h"
#include "graphics/GLImage.h"
#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <memory>

namespace RelayHexCardUi
{
namespace
{
constexpr std::array<const char*, static_cast<std::size_t>(TexId::Count)> kRelPaths = {
	"assets/ui/shop_hex_slot.png",
	"assets/ui/shop_hex_pack_1.png",
	"assets/ui/shop_hex_pack_10.png",
	"assets/ui/shop_hex_warehouse.png",
	"assets/ui/ui_hex_dock_9slice.png",
	"assets/ui/ui_hex_slot_lock.png",
	"assets/ui/ui_hex_tier_silver.png",
	"assets/ui/ui_hex_tier_gold.png",
	"assets/ui/ui_hex_tier_prismatic.png",
};

struct HexTexCache
{
	std::array<std::unique_ptr<Sexy::GLImage>, static_cast<std::size_t>(TexId::Count)> mImages{};
	std::array<bool, static_cast<std::size_t>(TexId::Count)> mAttempted{};
	LawnApp* mOwnerApp = nullptr;

	Sexy::GLImage* Get(LawnApp* app, TexId id)
	{
		if (!app || !app->mGLInterface)
			return nullptr;
		if (mOwnerApp && mOwnerApp != app)
			Release();
		mOwnerApp = app;

		const std::size_t idx = static_cast<std::size_t>(id);
		if (!mAttempted[idx])
		{
			mAttempted[idx] = true;
			const char* rel = kRelPaths[idx];
			mImages[idx].reset(app->GetImage(rel));
#ifndef __ANDROID__
			if (!mImages[idx])
			{
				if (const char* base = SDL_GetBasePath())
				{
					// Never call SDL_free() on SDL_GetBasePath() in SDL3!
					const std::string baseDir(base);
					mImages[idx].reset(app->GetImage(baseDir + rel));
					if (!mImages[idx])
						mImages[idx].reset(app->GetImage(baseDir + "../../../" + rel));
				}
			}
#endif
			if (mImages[idx])
			{
				mImages[idx]->mPurgeBits = false;
			}
		}
		return mImages[idx].get();
	}

	void Release()
	{
		for (auto& img : mImages)
			img.reset();
		mAttempted.fill(false);
		mOwnerApp = nullptr;
	}
};

HexTexCache& Cache()
{
	static HexTexCache sCache;
	return sCache;
}

void DrawGeometricQualityEmblem(Sexy::Graphics* g, const Box& slot, bool isEnemy, int quality, double timeSec)
{
	const int cx = slot.x + slot.w / 2;
	const int cy = slot.y + slot.h / 2;
	const Sexy::Color bg = isEnemy ? Sexy::Color(46, 18, 30, 235) : Sexy::Color(22, 32, 46, 235);
	const Sexy::Color border = isEnemy
		? (quality >= 3 ? Sexy::Color(208, 152, 255) : Sexy::Color(224, 96, 132))
		: (quality >= 3 ? Sexy::Color(214, 170, 255)
			: quality == 2 ? Sexy::Color(245, 215, 110) : Sexy::Color(176, 194, 214));
	RelayDraftUi::DrawSlateBeveledBox(g, slot, 3, bg, border, 1, true);
	if (!isEnemy && quality >= 3)
		RelayDraftUi::DrawSlatePrismaticBorder(g, slot, 1, timeSec, 220);

	const int r = std::max(4, std::min(slot.w, slot.h) / 3);
	const Sexy::Color inner = isEnemy
		? (quality >= 3 ? Sexy::Color(196, 118, 255, 220) : Sexy::Color(232, 84, 122, 220))
		: (quality >= 3 ? Sexy::Color(168, 224, 255, 230)
			: quality == 2 ? Sexy::Color(245, 215, 110, 230) : Sexy::Color(192, 210, 230, 220));
	for (int dy = -r; dy <= r; ++dy)
	{
		const int half = r - std::abs(dy);
		g->SetColor(dy < 0 ? inner : Sexy::Color(inner.mRed * 3 / 4, inner.mGreen * 3 / 4, inner.mBlue * 3 / 4, inner.mAlpha));
		g->FillRect(cx - half, cy + dy, half * 2 + 1, 1);
	}
	g->SetColor(Sexy::Color(255, 255, 255, 160));
	g->FillRect(cx - 2, cy - r / 2, 4, 2);
}

int DrawPillRight(Sexy::Graphics* g, int rightX, int y, int h, const std::string& text,
	Sexy::_Font* font, const Sexy::Color& bg, const Sexy::Color& border, const Sexy::Color& textCol)
{
	if (!g || !font || text.empty())
		return rightX;
	const int w = std::max(26, font->StringWidth(text) + 10);
	const Box box{rightX - w, y, w, h};
	RelayDraftUi::DrawSlateBeveledBox(g, box, 2, bg, border, 1, false);
	RelaySlateUi::DrawTextClipped(g, text, font, textCol, {box.x + 2, box.y, box.w - 4, box.h}, DS_ALIGN_CENTER);
	return box.x - 4;
}
} // namespace

Sexy::GLImage* GetTexture(LawnApp* app, TexId id)
{
	return Cache().Get(app, id);
}

void ReleaseSharedResources()
{
	Cache().Release();
}

std::string TruncateSingleLine(std::string_view text, Sexy::_Font* font, int maxWidth)
{
	if (text.empty() || !font || maxWidth <= 8)
		return {};
	std::string flat;
	flat.reserve(text.size());
	for (char c : text)
	{
		if (c == '\r' || c == '\n')
		{
			if (!flat.empty() && flat.back() != ' ')
				flat.push_back(' ');
		}
		else
		{
			flat.push_back(c);
		}
	}
	if (font->StringWidth(flat) <= maxWidth)
		return flat;

	const std::string ellipsis = "\xE2\x80\xA6";
	const int ellW = font->StringWidth(ellipsis);
	if (ellW >= maxWidth)
		return ellipsis;

	std::string out;
	std::size_t off = 0;
	while (off < flat.size())
	{
		const std::size_t prev = off;
		char32_t cp = 0;
		if (!RelayDraftUi::DecodeUtf8Char(flat, off, cp))
			break;
		std::string candidate = out;
		candidate.append(flat.data() + prev, off - prev);
		if (font->StringWidth(candidate) + ellW > maxWidth)
			break;
		out = std::move(candidate);
	}
	return out + ellipsis;
}

void DrawHexDock9Slice(
	Sexy::Graphics* g,
	LawnApp& app,
	const Box& box,
	const Sexy::Color& fallbackFill,
	const Sexy::Color& fallbackBorder)
{
	if (!g || box.Empty())
		return;
	if (Sexy::GLImage* img = GetTexture(&app, TexId::HexDock9Slice); img && img->mWidth >= 16 && img->mHeight >= 16)
	{
		const int sw = img->mWidth;
		const int sh = img->mHeight;
		const int srcInset = std::min({44, sw / 3, sh / 3});
		const int dstInset = std::min({18, box.w / 3, box.h / 3});
		const int srcMidW = std::max(1, sw - srcInset * 2);
		const int srcMidH = std::max(1, sh - srcInset * 2);
		const int dstMidW = std::max(0, box.w - dstInset * 2);
		const int dstMidH = std::max(0, box.h - dstInset * 2);

		Sexy::Graphics dg(*g);
		dg.SetLinearBlend(true);
		auto blit = [&](int dx, int dy, int dw, int dh, int sx, int sy, int swp, int shp)
		{
			if (dw <= 0 || dh <= 0 || swp <= 0 || shp <= 0)
				return;
			dg.DrawImage(img, Sexy::Rect(dx, dy, dw, dh), Sexy::Rect(sx, sy, swp, shp));
		};
		// Top row
		blit(box.x, box.y, dstInset, dstInset, 0, 0, srcInset, srcInset);
		blit(box.x + dstInset, box.y, dstMidW, dstInset, srcInset, 0, srcMidW, srcInset);
		blit(box.Right() - dstInset, box.y, dstInset, dstInset, sw - srcInset, 0, srcInset, srcInset);
		// Middle row
		blit(box.x, box.y + dstInset, dstInset, dstMidH, 0, srcInset, srcInset, srcMidH);
		blit(box.x + dstInset, box.y + dstInset, dstMidW, dstMidH, srcInset, srcInset, srcMidW, srcMidH);
		blit(box.Right() - dstInset, box.y + dstInset, dstInset, dstMidH, sw - srcInset, srcInset, srcInset, srcMidH);
		// Bottom row
		blit(box.x, box.Bottom() - dstInset, dstInset, dstInset, 0, sh - srcInset, srcInset, srcInset);
		blit(box.x + dstInset, box.Bottom() - dstInset, dstMidW, dstInset, srcInset, sh - srcInset, srcMidW, srcInset);
		blit(box.Right() - dstInset, box.Bottom() - dstInset, dstInset, dstInset, sw - srcInset, sh - srcInset, srcInset, srcInset);
		return;
	}
	RelayDraftUi::DrawSlateBeveledBox(g, box, 3, fallbackFill, fallbackBorder, 1, false);
}

void DrawTierIcon(Sexy::Graphics* g, LawnApp& app, const Box& slot, int quality, double timeSec)
{
	if (!g || slot.Empty())
		return;
	const TexId tex = quality >= 3 ? TexId::HexTierPrismatic
		: quality == 2 ? TexId::HexTierGold : TexId::HexTierSilver;
	if (Sexy::GLImage* img = GetTexture(&app, tex); img && img->mWidth > 0 && img->mHeight > 0)
	{
		const Sexy::Color border = quality >= 3 ? Sexy::Color(214, 174, 255, 220)
			: quality == 2 ? Sexy::Color(232, 186, 84, 220) : Sexy::Color(159, 176, 200, 210);
		RelayDraftUi::DrawSlateBeveledBox(g, slot, 2, Sexy::Color(20, 28, 40, 238), border, 1, true);
		if (quality >= 3)
			RelayDraftUi::DrawSlatePrismaticBorder(g, slot, 1, timeSec, 215);
		const int pad = 3;
		const int inner = std::max(4, std::min(slot.w, slot.h) - pad * 2);
		const int dx = slot.x + (slot.w - inner) / 2;
		const int dy = slot.y + (slot.h - inner) / 2;
		Sexy::Graphics ig(*g);
		ig.SetLinearBlend(true);
		ig.DrawImage(img, Sexy::Rect(dx, dy, inner, inner), Sexy::Rect(0, 0, img->mWidth, img->mHeight));
		return;
	}
	DrawGeometricQualityEmblem(g, slot, false, quality, timeSec);
}

void DrawLockIcon(Sexy::Graphics* g, LawnApp& app, const Box& box, int alpha)
{
	if (!g || box.Empty() || alpha <= 0)
		return;
	if (Sexy::GLImage* img = GetTexture(&app, TexId::HexSlotLock); img && img->mWidth > 0 && img->mHeight > 0)
	{
		Sexy::Graphics ig(*g);
		ig.SetLinearBlend(true);
		if (alpha < 255)
		{
			ig.SetColorizeImages(true);
			ig.SetColor(Sexy::Color(255, 255, 255, std::clamp(alpha, 0, 255)));
		}
		ig.DrawImage(img, Sexy::Rect(box.x, box.y, box.w, box.h), Sexy::Rect(0, 0, img->mWidth, img->mHeight));
		return;
	}
	// Pure-code minimal padlock fallback
	const int cx = box.x + box.w / 2;
	const int bodyW = std::max(6, box.w * 2 / 3);
	const int bodyH = std::max(6, box.h / 2);
	const int bodyX = cx - bodyW / 2;
	const int bodyY = box.Bottom() - bodyH - 1;
	g->SetColor(Sexy::Color(168, 178, 196, std::clamp(alpha, 0, 255)));
	g->DrawRect(bodyX + 2, box.y + 1, std::max(2, bodyW - 4), std::max(3, bodyY - box.y));
	g->FillRect(bodyX, bodyY, bodyW, bodyH);
}

void DrawPlantMiniIcon(Sexy::Graphics* g, const Box& slot, SeedType seed)
{
	if (!g || slot.Empty())
		return;
	RelayDraftUi::DrawSlateBeveledBox(g, slot, 2, Sexy::Color(20, 30, 44, 238), Sexy::Color(198, 170, 96, 220), 1, true);
	Sexy::Graphics pg(*g);
	pg.PushState();
	pg.ClipRect(slot.x + 2, slot.y + 2, std::max(1, slot.w - 4), std::max(1, slot.h - 4));
	const float sx = static_cast<float>(slot.w - 4) / 50.0f;
	const float sy = static_cast<float>(slot.h - 4) / 70.0f;
	pg.SetScale(sx, sy, static_cast<float>(slot.x + 2), static_cast<float>(slot.y + 2));
	DrawSeedPacket(&pg, static_cast<float>(slot.x + 2), static_cast<float>(slot.y + 2),
		seed, SEED_NONE, 0.0f, 255, false, false, 0, -1, false, false, false);
	pg.PopState();
}

void DrawHexHorizontalCard(
	Sexy::Graphics* g,
	LawnApp& app,
	const Box& cardBox,
	const HorizontalCardSpec& spec,
	bool selected,
	bool hovered,
	double timeSec)
{
	if (!g || cardBox.Empty())
		return;

	// Micro-3D deep blue-gray beveled slate (#222C3A base)
	const Sexy::Color bg = spec.isEnemy
		? (selected ? Sexy::Color(60, 26, 40, 248) : hovered ? Sexy::Color(50, 23, 35, 244) : Sexy::Color(38, 20, 30, 238))
		: spec.isExhausted
			? Sexy::Color(26, 32, 42, 210)
			: (selected ? Sexy::Color(44, 58, 78, 250) : hovered ? Sexy::Color(39, 51, 69, 246) : Sexy::Color(34, 44, 58, 242));

	const Sexy::Color tierBorder = spec.isEnemy
		? (spec.srcPact ? Sexy::Color(242, 92, 134)
			: spec.quality >= 3 ? Sexy::Color(196, 146, 255) : Sexy::Color(186, 86, 114))
		: spec.isExhausted
			? Sexy::Color(88, 98, 114)
			: (spec.quality >= 3 ? Sexy::Color(214, 174, 255)
				: spec.quality == 2 ? Sexy::Color(232, 186, 84) : Sexy::Color(159, 176, 200));

	const Sexy::Color border = selected ? Sexy::Color(245, 215, 110) : tierBorder;
	RelayDraftUi::DrawSlateBeveledBox(g, cardBox, 3, bg, border, selected ? 2 : 1, false);
	if (!selected && !spec.isEnemy && !spec.isExhausted && spec.quality >= 3)
		RelayDraftUi::DrawSlatePrismaticBorder(g, cardBox, hovered ? 2 : 1, timeSec, 232);

	// Micro-3D top inner highlight + bottom subtle inner shadow
	if (cardBox.w > 8 && cardBox.h > 8)
	{
		g->SetColor(Sexy::Color(255, 255, 255, selected ? 32 : 22));
		g->FillRect(cardBox.x + 3, cardBox.y + (selected ? 2 : 1), cardBox.w - 6, 1);
		g->SetColor(Sexy::Color(8, 12, 18, 125));
		g->FillRect(cardBox.x + 3, cardBox.Bottom() - (selected ? 3 : 2), cardBox.w - 6, 1);
	}

	// Left square icon slot
	const int iconSize = std::max(28, std::min(40, cardBox.h - 12));
	const Box iconBox{cardBox.x + 7, cardBox.y + (cardBox.h - iconSize) / 2, iconSize, iconSize};
	if (!spec.isEnemy && spec.plantIconSeed != SEED_NONE)
		DrawPlantMiniIcon(g, iconBox, spec.plantIconSeed);
	else if (!spec.isEnemy)
		DrawTierIcon(g, app, iconBox, spec.quality, timeSec);
	else
		DrawGeometricQualityEmblem(g, iconBox, true, spec.quality, timeSec);

	const int textX = iconBox.Right() + 8;
	const int topY = cardBox.y + 5;
	int rightEdge = cardBox.Right() - 6;
	Sexy::_Font* badgeFont = RelaySlateUi::HudFont(10);

	// Rightmost badge: count/stacks ("×N")
	if (!spec.countBadgeText.empty())
	{
		rightEdge = DrawPillRight(g, rightEdge, topY + 1, 17, spec.countBadgeText, badgeFont,
			Sexy::Color(58, 46, 20, 242), Sexy::Color(245, 215, 110), Sexy::Color(245, 215, 110));
	}
	else if (spec.badgeCount > 0)
	{
		const std::string stackStr = std::vformat(
			app.GetString("RELAY_HEX_OVERVIEW_STACKS", "x{}"),
			std::make_format_args(spec.badgeCount));
		rightEdge = DrawPillRight(g, rightEdge, topY + 1, 17, stackStr, badgeFont,
			Sexy::Color(58, 46, 20, 242), Sexy::Color(245, 215, 110), Sexy::Color(245, 215, 110));
	}

	if (spec.isExhausted)
	{
		rightEdge = DrawPillRight(g, rightEdge, topY + 1, 17,
			app.GetString("RELAY_HEX_WAREHOUSE_EXHAUSTED", "Empty"), badgeFont,
			Sexy::Color(44, 48, 56, 240), Sexy::Color(118, 128, 144), Sexy::Color(172, 182, 198));
	}
	else if (spec.isEquipped)
	{
		rightEdge = DrawPillRight(g, rightEdge, topY + 1, 17,
			app.GetString("RELAY_HEX_WAREHOUSE_EQUIPPED_TAG", "Equipped"), badgeFont,
			Sexy::Color(22, 62, 42, 242), Sexy::Color(92, 224, 122), Sexy::Color(168, 245, 186));
	}

	if (spec.isEnemy)
	{
		if (spec.srcPact)
		{
			rightEdge = DrawPillRight(g, rightEdge, topY + 1, 17,
				app.GetString("RELAY_HEX_OVERVIEW_SRC_PACT", "Pact"), badgeFont,
				Sexy::Color(86, 22, 46, 242), Sexy::Color(255, 118, 152), Sexy::Color(255, 218, 228));
		}
		if (spec.srcPollution)
		{
			rightEdge = DrawPillRight(g, rightEdge, topY + 1, 17,
				app.GetString("RELAY_HEX_OVERVIEW_SRC_POLLUTION", "Corrupt"), badgeFont,
				Sexy::Color(68, 22, 34, 240), Sexy::Color(216, 92, 120), Sexy::Color(246, 192, 206));
		}
		if (spec.srcTeam)
		{
			rightEdge = DrawPillRight(g, rightEdge, topY + 1, 17,
				app.GetString("RELAY_HEX_OVERVIEW_SRC_TEAM", "Team"), badgeFont,
				Sexy::Color(54, 42, 26, 240), Sexy::Color(222, 174, 84), Sexy::Color(245, 215, 110));
		}
	}

	Sexy::_Font* titleFont = RelaySlateUi::HudFont(13);
	const int titleMaxW = std::max(24, rightEdge - textX - 2);
	const std::string titleClip = TruncateSingleLine(spec.title, titleFont, titleMaxW);
	const Sexy::Color titleCol = spec.isExhausted ? Sexy::Color(150, 160, 176)
		: selected ? Sexy::Color(245, 215, 110)
		: spec.isEnemy ? Sexy::Color(248, 218, 226)
		: (spec.quality >= 3 ? Sexy::Color(232, 214, 255)
			: spec.quality == 2 ? Sexy::Color(245, 215, 110) : Sexy::Color(230, 236, 245));
	RelaySlateUi::DrawTextClipped(g, titleClip, titleFont, titleCol, {textX, topY, titleMaxW, 20}, DS_ALIGN_LEFT);

	Sexy::_Font* sumFont = RelaySlateUi::HudFont(11);
	const int sumMaxW = std::max(24, cardBox.Right() - 8 - textX);
	const std::string sumClip = TruncateSingleLine(spec.shortSummary, sumFont, sumMaxW);
	RelaySlateUi::DrawTextClipped(g, sumClip, sumFont,
		spec.isExhausted ? Sexy::Color(126, 136, 152) : Sexy::Color(186, 198, 216),
		{textX, cardBox.y + 29, sumMaxW, 18}, DS_ALIGN_LEFT);
}

void DrawRecessedDetailTrough(Sexy::Graphics* g, const Box& box)
{
	if (!g || box.Empty())
		return;
	// #151B24 deep recessed slate reading trough
	RelayDraftUi::DrawSlateBeveledBox(g, box, 3, Sexy::Color(21, 27, 36, 246), Sexy::Color(92, 108, 134, 220), 1, true);
	if (box.w > 6 && box.h > 6)
	{
		g->SetColor(Sexy::Color(6, 9, 14, 185));
		g->FillRect(box.x + 2, box.y + 1, box.w - 4, 2);
		g->SetColor(Sexy::Color(126, 146, 178, 42));
		g->FillRect(box.x + 2, box.Bottom() - 2, box.w - 4, 1);
	}
}

void DrawSlateTab(
	Sexy::Graphics* g,
	LawnApp& app,
	const Box& box,
	std::string_view label,
	bool active,
	bool hovered,
	bool enabled,
	bool enemyTint,
	bool showLockIcon)
{
	if (!g || box.Empty())
		return;

	Sexy::Color bg;
	Sexy::Color border;
	Sexy::Color textCol;
	if (!enabled)
	{
		bg = Sexy::Color(24, 30, 40, 210);
		border = Sexy::Color(68, 78, 96, 200);
		textCol = Sexy::Color(132, 144, 164);
	}
	else if (enemyTint)
	{
		bg = active ? Sexy::Color(72, 26, 44, 248) : (hovered ? Sexy::Color(52, 24, 38, 242) : Sexy::Color(32, 18, 28, 234));
		border = active ? Sexy::Color(242, 109, 154) : Sexy::Color(126, 70, 92);
		textCol = active ? Sexy::Color(255, 198, 212) : Sexy::Color(204, 178, 188);
	}
	else
	{
		bg = active ? Sexy::Color(46, 58, 80, 248) : (hovered ? Sexy::Color(34, 44, 62, 242) : Sexy::Color(24, 32, 46, 236));
		border = active ? Sexy::Color(245, 215, 110) : Sexy::Color(98, 116, 144);
		textCol = active ? Sexy::Color(245, 215, 110) : Sexy::Color(206, 216, 232);
	}

	RelayDraftUi::DrawSlateBeveledBox(g, box, 3, bg, border, active ? 2 : 1, !active);
	if (active && enabled && box.w > 6)
	{
		g->SetColor(Sexy::Color(255, 255, 255, 32));
		g->FillRect(box.x + 3, box.y + 2, box.w - 6, 1);
	}

	int textLeft = box.x + 6;
	int textW = std::max(8, box.w - 12);
	if (showLockIcon)
	{
		const int iconSz = std::min(16, box.h - 10);
		DrawLockIcon(g, app, {box.x + 7, box.y + (box.h - iconSz) / 2, iconSz, iconSz}, enabled ? 235 : 170);
		textLeft += iconSz + 4;
		textW = std::max(8, box.Right() - 6 - textLeft);
	}
	RelaySlateUi::DrawTextClipped(g, label, RelaySlateUi::HudFont(13), textCol, {textLeft, box.y, textW, box.h},
		showLockIcon ? DS_ALIGN_LEFT : DS_ALIGN_CENTER);
}
} // namespace RelayHexCardUi
