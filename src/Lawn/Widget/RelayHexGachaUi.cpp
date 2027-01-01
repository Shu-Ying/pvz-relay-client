#include "RelayHexGachaUi.h"

#include "RelayDraftUi.h"
#include "RelayHexCardUi.h"
#include "RelaySlateUi.h"
#include "../System/ActiveGameConfig.h"
#include "../System/PlayerInfo.h"
#include "../../LawnApp.h"
#include "../../Resources.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace
{
using Box = RelayDraftUi::Box;

constexpr int kDialogWidth = 664;
constexpr int kDialogHeight = 514;

Sexy::_Font* HudFont(int size)
{
	return RelaySlateUi::HudFont(size);
}

RelayDraftUi::HexSlotBoxes MakeSingleCardBoxes(const Box& card)
{
	RelayDraftUi::HexSlotBoxes b;
	b.card = card;
	b.innerBody = {card.x + 12, card.y + 16, card.w - 24, card.h - 32};
	b.singleTierPill = {card.x + (card.w - 86) / 2, card.y + 20, 86, 22};
	b.singleTitleBox = {card.x + 14, b.singleTierPill.Bottom() + 8, card.w - 28, 42};
	b.singleDescBox = {card.x + 14, b.singleTitleBox.Bottom() + 6, card.w - 28,
		std::max(40, card.Bottom() - b.singleTitleBox.Bottom() - 22)};
	return b;
}

Sexy::Color QualityAccentColor(RelayPerkQuality quality)
{
	switch (quality)
	{
	case RelayPerkQuality::Prismatic:
		return Sexy::Color(208, 168, 255);
	case RelayPerkQuality::Gold:
		return Sexy::Color(245, 215, 110);
	case RelayPerkQuality::Silver:
	default:
		return Sexy::Color(178, 196, 216);
	}
}
} // namespace

RelayHexGachaDialog::RelayHexGachaDialog(
	LawnApp* theApp,
	int drawCount,
	std::vector<RelayHexWarehouse::DrawOutcome> outcomes)
	: LawnDialog(theApp, DIALOG_HEX_GACHA, true, "", "", "", Dialog::BUTTONS_NONE)
	, mDrawCount(drawCount >= 10 ? 10 : 1)
	, mOutcomes(std::move(outcomes))
{
	mDrawStandardBack = false;
	EnableAutoViewportScale(true);
	Resize(0, 0, kDialogWidth, kDialogHeight);
	CenterInSafeViewport();
}

RelayHexGachaDialog::~RelayHexGachaDialog() = default;

RelayHexGachaDialog::Layout RelayHexGachaDialog::ComputeLayout() const
{
	Layout l;
	l.panel = {0, 0, mWidth, mHeight};
	l.titleBox = {(mWidth - 220) / 2, 18, 220, 28};

	constexpr int btnH = 38;
	constexpr int btnGap = 14;
	constexpr int btnW = 172;
	const int btnRowW = btnW * 3 + btnGap * 2;
	const int btnX0 = (mWidth - btnRowW) / 2;
	const int btnY = mHeight - 60;
	l.btnWarehouse = {btnX0, btnY, btnW, btnH};
	l.btnDrawAgain = {btnX0 + btnW + btnGap, btnY, btnW, btnH};
	l.btnConfirm = {btnX0 + (btnW + btnGap) * 2, btnY, btnW, btnH};

	l.pityStrip = {28, btnY - 30, mWidth - 56, 22};
	l.detailStrip = {28, l.pityStrip.y - 40, mWidth - 56, 34};

	// Single draw centered card
	constexpr int singleW = 196;
	constexpr int singleH = 270;
	l.singleCard = {(mWidth - singleW) / 2, 78, singleW, singleH};

	// Ten draw 2x5 grid
	constexpr int cardW = 114;
	constexpr int cardH = 146;
	constexpr int gapX = 10;
	constexpr int gapY = 10;
	const int gridW = cardW * 5 + gapX * 4;
	const int gridX0 = (mWidth - gridW) / 2;
	const int gridY0 = 70;
	for (int i = 0; i < 10; ++i)
	{
		const int row = i / 5;
		const int col = i % 5;
		l.gridCards[i] = {
			gridX0 + col * (cardW + gapX),
			gridY0 + row * (cardH + gapY),
			cardW,
			cardH
		};
	}

	return l;
}

RelayHexGachaDialog::ButtonKind RelayHexGachaDialog::HitButton(const Layout& l, int x, int y) const
{
	if (l.btnWarehouse.Contains(x, y))
		return ButtonKind::Warehouse;
	if (l.btnDrawAgain.Contains(x, y))
		return ButtonKind::DrawAgain;
	if (l.btnConfirm.Contains(x, y))
		return ButtonKind::Confirm;
	return ButtonKind::None;
}

int RelayHexGachaDialog::HitCard(const Layout& l, int x, int y) const
{
	if (mOutcomes.size() <= 1)
	{
		if (!mOutcomes.empty() && l.singleCard.Contains(x, y))
			return 0;
		return -1;
	}
	const int count = std::min<int>(static_cast<int>(mOutcomes.size()), 10);
	for (int i = 0; i < count; ++i)
	{
		if (l.gridCards[i].Contains(x, y))
			return i;
	}
	return -1;
}

bool RelayHexGachaDialog::CanDrawAgain() const
{
	if (!mApp || !mApp->mPlayerInfo)
		return false;
	const int cost = mDrawCount >= 10
		? ActiveGameConfig::SoloHexTenDrawCostUnits()
		: ActiveGameConfig::SoloHexSingleDrawCostUnits();
	return mApp->mPlayerInfo->mCoins >= cost;
}

void RelayHexGachaDialog::PerformDrawAgain()
{
	if (!mApp || !mApp->mPlayerInfo)
		return;
	auto& store = RelayHexWarehouseStore::Global();
	store.EnsureLoadedForProfile(mApp->mPlayerInfo->mId);

	std::vector<RelayHexWarehouse::DrawOutcome> nextOutcomes;
	const auto res = store.DrawWithCoins(*mApp->mPlayerInfo, mDrawCount, nextOutcomes);
	if (res != RelayHexWarehouse::ActionResult::Ok)
	{
		mToastText = (res == RelayHexWarehouse::ActionResult::InsufficientCoins)
			? mApp->GetString("RELAY_HEX_GACHA_NO_COINS", "Not enough coins.")
			: mApp->GetString("RELAY_HEX_WAREHOUSE_IO_ERR", "Failed to save Hex Warehouse.");
		mToastTimer = 2.0;
		mApp->PlaySample(Sexy::SOUND_BUZZER);
		return;
	}

	mOutcomes = std::move(nextOutcomes);
	mSelectedCard = 0;
	mHoveredCard = -1;
	mRevealSec = 0.0;
	mToastText.clear();
	mToastTimer = 0.0;

	bool hasPrismatic = false;
	for (const auto& o : mOutcomes)
	{
		if (o.quality == RelayPerkQuality::Prismatic)
			hasPrismatic = true;
	}
	mApp->PlaySample(hasPrismatic ? Sexy::SOUND_PRIZE : Sexy::SOUND_CHIME);
}

void RelayHexGachaDialog::Update()
{
	LawnDialog::Update();
	mRevealSec += 0.01;
	if (mToastTimer > 0.0)
	{
		mToastTimer = std::max(0.0, mToastTimer - 0.01);
		if (mToastTimer <= 0.0)
			mToastText.clear();
	}
	MarkDirty();
}

void RelayHexGachaDialog::Draw(Sexy::Graphics* g)
{
	if (!g || !mApp)
		return;

	const Layout l = ComputeLayout();
	const double timeSec = static_cast<double>(SDL_GetTicks()) * 0.001;
	const bool lowFx = mApp->mClientSettings.mReduceHighWaveEffects;

	const std::string title = mDrawCount >= 10
		? mApp->GetString("RELAY_HEX_GACHA_TITLE_TEN", "10x Hex Draw")
		: mApp->GetString("RELAY_HEX_GACHA_TITLE_SINGLE", "Hex Draw Result");
	RelayDraftUi::DrawDraftModalShell(g, l.panel, l.titleBox, title, mApp);

	if (mOutcomes.size() == 1)
	{
		const auto& o = mOutcomes[0];
		if (o.definition)
		{
			RelayDraftUi::DraftRefreshSlotState refresh{};
			const auto slot = RelayDraftUi::BuildHexSlotState(*mApp, *o.definition, o.quality, false, refresh);
			const auto boxes = MakeSingleCardBoxes(l.singleCard);
			RelayDraftUi::DrawHexCard(g, *mApp, boxes, slot, mHoveredCard == 0, false, timeSec, 0, lowFx, false);
			RelayDraftUi::DrawHexCardVfx(g, *mApp, boxes, slot, mHoveredCard == 0, false, timeSec, 0, lowFx);
		}

		// Durability gain + total stack badge
		char buf[128]{};
		const std::string fmt = mApp->GetString("RELAY_HEX_GACHA_SINGLE_GAIN", "+%d Uses  (Owned: x%d)");
		std::snprintf(buf, sizeof(buf), fmt.c_str(), o.chargesAdded, o.newTotalCharges);
		const Box badge{l.singleCard.x - 24, l.singleCard.Bottom() + 14, l.singleCard.w + 48, 28};
		RelayDraftUi::DrawSlateBeveledBox(g, badge, 3, Sexy::Color(24, 34, 48, 238), QualityAccentColor(o.quality), 1, false);
		RelaySlateUi::DrawTextClipped(g, buf, HudFont(13), Sexy::Color(245, 215, 110), badge, DS_ALIGN_CENTER);
	}
	else if (!mOutcomes.empty())
	{
		const int count = std::min<int>(static_cast<int>(mOutcomes.size()), 10);
		Sexy::_Font* pillFont = HudFont(10);
		Sexy::_Font* titleFont = HudFont(12);
		Sexy::_Font* gainFont = HudFont(11);

		for (int i = 0; i < count; ++i)
		{
			const auto& o = mOutcomes[static_cast<std::size_t>(i)];
			const Box& card = l.gridCards[i];
			const bool hovered = (mHoveredCard == i);
			const bool selected = (mSelectedCard == i);
			const Sexy::Color accent = QualityAccentColor(o.quality);

			if (o.quality == RelayPerkQuality::Prismatic)
			{
				RelayDraftUi::DrawHandPaintedAmplifiedCardFrame(g, *mApp, Sexy::Rect(card.x, card.y, card.w, card.h));
				RelayDraftUi::DrawSlatePrismaticBorder(g, card, selected ? 2 : 1, timeSec + i * 0.35, 230);
			}
			else if (o.quality == RelayPerkQuality::Gold)
			{
				RelayDraftUi::DrawHandPaintedGoldCardFrame(g, *mApp, Sexy::Rect(card.x, card.y, card.w, card.h));
			}
			else
			{
				const Sexy::Color bg = selected ? Sexy::Color(44, 56, 74, 245)
					: hovered ? Sexy::Color(38, 48, 66, 242) : Sexy::Color(28, 36, 50, 238);
				RelayDraftUi::DrawSlateBeveledBox(g, card, 4, bg, selected ? Sexy::Color(245, 215, 110) : accent, selected ? 2 : 1, false);
			}

			if (selected && o.quality != RelayPerkQuality::Silver)
			{
				RelayDraftUi::DrawSlateBeveledBox(g, {card.x - 1, card.y - 1, card.w + 2, card.h + 2}, 4,
					Sexy::Color(0, 0, 0, 0), Sexy::Color(245, 215, 110, 235), 2, false);
			}

			// Quality pill
			const Box qPill{card.x + 14, card.y + 8, card.w - 28, 17};
			RelayDraftUi::DrawSlateBeveledBox(g, qPill, 2, Sexy::Color(18, 26, 38, 230), accent, 1, false);
			RelaySlateUi::DrawTextClipped(g, RelayQualityLabel(mApp, o.quality), pillFont, accent, qPill, DS_ALIGN_CENTER);

			// Center icon (plant mini card or tier emblem)
			const Box iconBox{card.x + (card.w - 40) / 2, qPill.Bottom() + 7, 40, 40};
			if (o.definition && !o.definition->plants.empty())
				RelayHexCardUi::DrawPlantMiniIcon(g, iconBox, o.definition->plants[0]);
			else
				RelayHexCardUi::DrawTierIcon(g, *mApp, iconBox, static_cast<int>(o.quality), timeSec + i * 0.25);

			// Title (up to 2 lines)
			const std::string name = o.definition
				? RelayPerkTitle(mApp, *o.definition, o.quality)
				: o.itemId;
			const auto lines = RelaySlateUi::WrapTextForFont(name, titleFont, card.w - 14);
			const int titleY = iconBox.Bottom() + 6;
			const int lineH = std::max(14, titleFont->GetLineSpacing() - 1);
			for (int li = 0; li < std::min<int>(2, static_cast<int>(lines.size())); ++li)
			{
				const std::string line = (li == 1 && lines.size() > 2)
					? RelayHexCardUi::TruncateSingleLine(lines[li] + "…", titleFont, card.w - 14)
					: lines[li];
				RelaySlateUi::DrawTextClipped(g, line, titleFont, Sexy::Color(242, 246, 252),
					{card.x + 7, titleY + li * lineH, card.w - 14, lineH}, DS_ALIGN_CENTER);
			}

			// Durability gain pill at bottom
			char gainBuf[32]{};
			const std::string gainFmt = mApp->GetString("RELAY_HEX_GACHA_GAIN_SHORT", "+%d Uses");
			std::snprintf(gainBuf, sizeof(gainBuf), gainFmt.c_str(), o.chargesAdded);
			const Box gainPill{card.x + 12, card.Bottom() - 25, card.w - 24, 18};
			RelayDraftUi::DrawSlateBeveledBox(g, gainPill, 2, Sexy::Color(18, 28, 42, 232), Sexy::Color(110, 134, 166, 210), 1, false);
			RelaySlateUi::DrawTextClipped(g, gainBuf, gainFont, Sexy::Color(245, 215, 110), gainPill, DS_ALIGN_CENTER);

			// Subtle prismatic sparkle accent
			if (!lowFx && o.quality == RelayPerkQuality::Prismatic)
			{
				const float pulse = 0.65f + 0.35f * static_cast<float>(std::sin(timeSec * 3.5 + i));
				RelayDraftUi::DrawStarSparkleAt(g, *mApp, static_cast<float>(card.x + 14), static_cast<float>(card.y + 14), 18.0f, static_cast<int>(185.0f * pulse));
				RelayDraftUi::DrawStarSparkleAt(g, *mApp, static_cast<float>(card.Right() - 14), static_cast<float>(card.Bottom() - 16), 16.0f, static_cast<int>(165.0f * pulse));
			}
		}

		// Compact detail strip for hovered/selected card
		const int activeIdx = (mHoveredCard >= 0 && mHoveredCard < count) ? mHoveredCard
			: std::clamp(mSelectedCard, 0, count - 1);
		RelayHexCardUi::DrawRecessedDetailTrough(g, l.detailStrip);
		const auto& sel = mOutcomes[static_cast<std::size_t>(activeIdx)];
		if (sel.definition)
		{
			const std::string titleStr = RelayPerkTitle(mApp, *sel.definition, sel.quality);
			const std::string descStr = RelayPerkDescription(mApp, *sel.definition, sel.quality);
			const std::string line = titleStr + ": " + descStr;
			const std::string clipped = RelayHexCardUi::TruncateSingleLine(line, HudFont(12), l.detailStrip.w - 16);
			RelaySlateUi::DrawTextClipped(g, clipped, HudFont(12), Sexy::Color(220, 230, 244),
				{l.detailStrip.x + 8, l.detailStrip.y, l.detailStrip.w - 16, l.detailStrip.h}, DS_ALIGN_LEFT);
		}
	}

	// Pity remaining & coin balance strip
	const auto& store = RelayHexWarehouseStore::Global();
	const int goldRem = std::max(1, ActiveGameConfig::SoloHexPityGoldEvery() - store.PityGold());
	const int prisRem = std::max(1, ActiveGameConfig::SoloHexPityPrismaticEvery() - store.PityPrismatic());
	const int coins = mApp->mPlayerInfo ? mApp->mPlayerInfo->mCoins : 0;
	const std::string coinStr = LawnApp::GetMoneyString(coins);

	char pityBuf[192]{};
	const std::string pityFmt = mApp->GetString(
		"RELAY_HEX_GACHA_PITY_FOOTER",
		"Gold+ Pity in %d  ·  Prismatic Pity in %d  ·  Coins: %s");
	std::snprintf(pityBuf, sizeof(pityBuf), pityFmt.c_str(), goldRem, prisRem, coinStr.c_str());

	const std::string footerText = mToastText.empty() ? std::string(pityBuf) : mToastText;
	const Sexy::Color footerCol = mToastText.empty() ? Sexy::Color(200, 214, 232) : Sexy::Color(255, 134, 134);
	RelaySlateUi::DrawTextClipped(g, footerText, HudFont(12), footerCol, l.pityStrip, DS_ALIGN_CENTER);

	// 3 aligned footer buttons
	const std::string lblWarehouse = mApp->GetString("RELAY_HEX_GACHA_GOTO_WAREHOUSE", "Open Warehouse");
	const int againCost = mDrawCount >= 10
		? ActiveGameConfig::SoloHexTenDrawCostUnits()
		: ActiveGameConfig::SoloHexSingleDrawCostUnits();
	char againBuf[96]{};
	const std::string againFmt = mDrawCount >= 10
		? mApp->GetString("RELAY_HEX_GACHA_DRAW_AGAIN_10", "10x Again (%s)")
		: mApp->GetString("RELAY_HEX_GACHA_DRAW_AGAIN_1", "Draw Again (%s)");
	std::snprintf(againBuf, sizeof(againBuf), againFmt.c_str(), LawnApp::GetMoneyString(againCost).c_str());
	const std::string lblConfirm = mApp->GetString("RELAY_HEX_GACHA_CONFIRM", "Confirm");

	const bool canAgain = CanDrawAgain();
	RelayDraftUi::DrawHandPaintedPrimaryButton(
		g, *mApp, l.btnWarehouse, lblWarehouse,
		mPressedBtn == ButtonKind::Warehouse,
		mHoveredBtn == ButtonKind::Warehouse,
		true, Sexy::Color(230, 236, 245));
	RelayDraftUi::DrawHandPaintedPrimaryButton(
		g, *mApp, l.btnDrawAgain, againBuf,
		mPressedBtn == ButtonKind::DrawAgain,
		mHoveredBtn == ButtonKind::DrawAgain,
		canAgain, Sexy::Color(245, 215, 110));
	RelayDraftUi::DrawHandPaintedPrimaryButton(
		g, *mApp, l.btnConfirm, lblConfirm,
		mPressedBtn == ButtonKind::Confirm,
		mHoveredBtn == ButtonKind::Confirm,
		true, Sexy::Color(230, 236, 245));
}

void RelayHexGachaDialog::MouseMove(int x, int y)
{
	LawnDialog::MouseMove(x, y);
	const Layout l = ComputeLayout();
	mHoveredBtn = HitButton(l, x, y);
	mHoveredCard = HitCard(l, x, y);
	if (mApp)
	{
		const bool hand = (mHoveredBtn != ButtonKind::None && (mHoveredBtn != ButtonKind::DrawAgain || CanDrawAgain()))
			|| mHoveredCard >= 0;
		mApp->SetCursor(hand ? CURSOR_HAND : CURSOR_POINTER);
	}
}

void RelayHexGachaDialog::MouseDown(int x, int y, int theClickCount)
{
	LawnDialog::MouseDown(x, y, theClickCount);
	const Layout l = ComputeLayout();
	const int cardIdx = HitCard(l, x, y);
	if (cardIdx >= 0)
	{
		mSelectedCard = cardIdx;
		MarkDirty();
		return;
	}
	mPressedBtn = HitButton(l, x, y);
	if (mPressedBtn == ButtonKind::DrawAgain && !CanDrawAgain())
	{
		mPressedBtn = ButtonKind::None;
		mToastText = mApp->GetString("RELAY_HEX_GACHA_NO_COINS", "Not enough coins.");
		mToastTimer = 2.0;
		if (mApp)
			mApp->PlaySample(Sexy::SOUND_BUZZER);
	}
}

void RelayHexGachaDialog::MouseUp(int x, int y, int theClickCount)
{
	LawnDialog::MouseUp(x, y, theClickCount);
	const Layout l = ComputeLayout();
	const ButtonKind released = HitButton(l, x, y);
	const ButtonKind clicked = (released == mPressedBtn) ? released : ButtonKind::None;
	mPressedBtn = ButtonKind::None;

	if (clicked == ButtonKind::Warehouse)
	{
		if (mApp)
		{
			mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
			mResult = kResultOpenWarehouse;
			mApp->KillDialog(mId);
		}
	}
	else if (clicked == ButtonKind::DrawAgain)
	{
		PerformDrawAgain();
	}
	else if (clicked == ButtonKind::Confirm)
	{
		if (mApp)
		{
			mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
			mResult = Dialog::ID_OK;
			mApp->KillDialog(mId);
		}
	}
}

void RelayHexGachaDialog::KeyDown(Sexy::KeyCode theKey)
{
	if (theKey == KEYCODE_ESCAPE || theKey == KEYCODE_RETURN)
	{
		if (mApp)
		{
			mResult = Dialog::ID_OK;
			mApp->KillDialog(mId);
		}
		return;
	}
	LawnDialog::KeyDown(theKey);
}
