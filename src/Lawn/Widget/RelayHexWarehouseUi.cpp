#include "RelayHexWarehouseUi.h"

#include "RelayDraftUi.h"
#include "RelayHexCardUi.h"
#include "RelaySlateUi.h"
#include "../System/ActiveGameConfig.h"
#include "../System/PlayerInfo.h"
#include "../../LawnApp.h"
#include "../../Resources.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cstdio>
#include <string>

namespace
{
using Box = RelayDraftUi::Box;

constexpr int kDialogWidth = 684;
constexpr int kDialogHeight = 536;
constexpr int kDragThresholdPx = 11;

Sexy::_Font* HudFont(int size)
{
	return RelaySlateUi::HudFont(size);
}

void DrawSmallActionButton(
	Sexy::Graphics* g,
	const Box& box,
	std::string_view label,
	bool hovered,
	bool enabled,
	const Sexy::Color& fill,
	const Sexy::Color& hoverFill,
	const Sexy::Color& border,
	const Sexy::Color& textCol,
	int fontSize = 12)
{
	const Sexy::Color bg = !enabled ? RelaySlateUi::Colors::DisabledBg : (hovered ? hoverFill : fill);
	const Sexy::Color bd = !enabled ? RelaySlateUi::Colors::DisabledBorder : border;
	const Sexy::Color tc = !enabled ? RelaySlateUi::Colors::DisabledText : textCol;
	RelayDraftUi::DrawSlateBeveledBox(g, box, 3, bg, bd, 1, false);
	RelaySlateUi::DrawTextClipped(g, label, HudFont(fontSize), tc, {box.x + 3, box.y, box.w - 6, box.h}, DS_ALIGN_CENTER);
}
} // namespace

RelayHexWarehouseDialog::RelayHexWarehouseDialog(LawnApp* theApp)
	: LawnDialog(theApp, DIALOG_HEX_WAREHOUSE, true, "", "", "", Dialog::BUTTONS_NONE)
{
	mDrawStandardBack = false;
	EnableAutoViewportScale(true);
	Resize(0, 0, kDialogWidth, kDialogHeight);
	CenterInSafeViewport();
	if (mApp && mApp->mPlayerInfo)
		RelayHexWarehouseStore::Global().EnsureLoadedForProfile(mApp->mPlayerInfo->mId);
	RebuildInventory();
}

RelayHexWarehouseDialog::~RelayHexWarehouseDialog() = default;

RelayHexWarehouseDialog::Layout RelayHexWarehouseDialog::ComputeLayout() const
{
	Layout l;
	l.panel = {0, 0, mWidth, mHeight};
	l.titleBox = {(mWidth - 220) / 2, 18, 220, 28};

	constexpr int innerX = 24;
	const int innerW = mWidth - innerX * 2;

	// Top bar: tabs on left, coins + toggle + close on right
	const int topY = 58;
	l.tabPlant = {innerX, topY, 128, 28};
	l.tabIZombie = {l.tabPlant.Right() + 8, topY, 168, 28};
	l.closeBtn = {innerX + innerW - 28, topY, 28, 28};
	l.toggleBtn = {l.closeBtn.x - 134, topY, 126, 28};
	l.coinPill = {l.toggleBtn.x - 108, topY, 100, 28};

	// Equipped 5-slot strip
	l.equippedHeader = {innerX, topY + 34, innerW, 18};
	const int slotY = l.equippedHeader.Bottom() + 4;
	constexpr int slotGap = 8;
	const int slotW = (innerW - slotGap * 4) / 5;
	constexpr int slotH = 56;
	for (int i = 0; i < 5; ++i)
	{
		l.slots[i] = {innerX + i * (slotW + slotGap), slotY, slotW, slotH};
		l.slotUnequipBtns[i] = {l.slots[i].Right() - 18, l.slots[i].y + 3, 15, 15};
	}

	// Bottom detail + action buttons
	const int bottomH = 92;
	const int bottomY = mHeight - 24 - bottomH;
	constexpr int actW = 128;
	l.detailBox = {innerX, bottomY, innerW - actW - 10, bottomH};
	l.btnEquip = {l.detailBox.Right() + 10, bottomY + 4, actW, 38};
	l.btnSalvage = {l.detailBox.Right() + 10, bottomY + 48, actW, 38};

	// Middle scrollable 2-col inventory grid
	const int gridTop = slotY + slotH + 10;
	const int gridH = std::max(120, bottomY - gridTop - 10);
	l.gridBox = {innerX, gridTop, innerW, gridH};
	l.gridScrollTrack = {l.gridBox.Right() - 8, l.gridBox.y + 6, 4, std::max(20, l.gridBox.h - 12)};
	l.gridPadX = 8;
	l.gridPadY = 6;
	l.cardGapX = 8;
	l.cardGapY = 6;
	constexpr int scrollReserve = 10;
	l.cardW = (l.gridBox.w - l.gridPadX * 2 - l.cardGapX - scrollReserve) / 2;
	l.cardH = 54;

	// Salvage sub-overlay (380x286 centered)
	constexpr int salW = 380;
	constexpr int salH = 286;
	l.salvageModal = {(mWidth - salW) / 2, (mHeight - salH) / 2, salW, salH};
	const int selRowY = l.salvageModal.y + 124;
	l.salvageMinusBtn = {l.salvageModal.x + 28, selRowY, 36, 30};
	l.salvagePlusBtn = {l.salvageModal.Right() - 64, selRowY, 36, 30};
	const int quickY = selRowY + 38;
	l.salvageHalfBtn = {l.salvageModal.x + 74, quickY, 106, 26};
	l.salvageAllBtn = {l.salvageModal.Right() - 180, quickY, 106, 26};
	const int salBtnY = l.salvageModal.Bottom() - 48;
	l.salvageCancelBtn = {l.salvageModal.x + 32, salBtnY, 146, 34};
	l.salvageConfirmBtn = {l.salvageModal.Right() - 178, salBtnY, 146, 34};

	// Unlock slot confirm sub-overlay (348x188 centered)
	constexpr int unlW = 348;
	constexpr int unlH = 188;
	l.unlockModal = {(mWidth - unlW) / 2, (mHeight - unlH) / 2, unlW, unlH};
	const int unlBtnY = l.unlockModal.Bottom() - 48;
	l.unlockCancelBtn = {l.unlockModal.x + 26, unlBtnY, 138, 34};
	l.unlockConfirmBtn = {l.unlockModal.Right() - 164, unlBtnY, 138, 34};

	return l;
}

void RelayHexWarehouseDialog::RebuildInventory()
{
	mEntries.clear();
	const auto& store = RelayHexWarehouseStore::Global();

	// Collect inventory items (and any equipped items even if 0 charges)
	std::vector<std::string> ids;
	ids.reserve(store.Inventory().size() + store.EquippedIds().size());
	for (const auto& [id, charges] : store.Inventory())
	{
		if (charges > 0)
			ids.push_back(id);
	}
	for (const auto& eqId : store.EquippedIds())
	{
		if (std::find(ids.begin(), ids.end(), eqId) == ids.end())
			ids.push_back(eqId);
	}

	for (const auto& id : ids)
	{
		const auto resolved = RelayHexWarehouse::ResolveItem(id);
		if (!resolved.Valid())
			continue;
		InventoryEntry e;
		e.itemId = id;
		e.def = resolved.definition;
		e.quality = resolved.quality;
		e.charges = store.RemainingCharges(id);
		e.equipped = store.IsEquipped(id);
		mEntries.push_back(std::move(e));
	}

	std::sort(mEntries.begin(), mEntries.end(), [this](const InventoryEntry& a, const InventoryEntry& b) {
		if (a.equipped != b.equipped)
			return a.equipped > b.equipped;
		if (a.quality != b.quality)
			return static_cast<int>(a.quality) > static_cast<int>(b.quality);
		if (a.charges != b.charges)
			return a.charges > b.charges;
		const std::string ta = RelayPerkTitle(mApp, *a.def, a.quality);
		const std::string tb = RelayPerkTitle(mApp, *b.def, b.quality);
		return ta < tb;
	});

	if (mEntries.empty())
	{
		mSelectedItemId.clear();
	}
	else
	{
		const bool found = std::any_of(mEntries.begin(), mEntries.end(),
			[this](const InventoryEntry& e) { return e.itemId == mSelectedItemId; });
		if (!found)
			mSelectedItemId = mEntries.front().itemId;
	}

	const Layout l = ComputeLayout();
	mScrollY = std::clamp(mScrollY, 0, ComputeGridMaxScroll(l));
}

int RelayHexWarehouseDialog::ComputeGridMaxScroll(const Layout& l) const
{
	if (mEntries.empty())
		return 0;
	const int rows = (static_cast<int>(mEntries.size()) + 1) / 2;
	const int contentH = l.gridPadY * 2 + rows * l.cardH + std::max(0, rows - 1) * l.cardGapY;
	return std::max(0, contentH - l.gridBox.h);
}

Box RelayHexWarehouseDialog::CardRectInGrid(const Layout& l, int idx) const
{
	const int row = idx / 2;
	const int col = idx % 2;
	return {
		l.gridBox.x + l.gridPadX + col * (l.cardW + l.cardGapX),
		l.gridBox.y + l.gridPadY + row * (l.cardH + l.cardGapY) - mScrollY,
		l.cardW,
		l.cardH
	};
}

int RelayHexWarehouseDialog::HitCardInGrid(const Layout& l, int x, int y) const
{
	if (!l.gridBox.Contains(x, y))
		return -1;
	for (int i = 0; i < static_cast<int>(mEntries.size()); ++i)
	{
		if (CardRectInGrid(l, i).Contains(x, y))
			return i;
	}
	return -1;
}

const RelayHexWarehouseDialog::InventoryEntry* RelayHexWarehouseDialog::SelectedEntry() const
{
	for (const auto& e : mEntries)
	{
		if (e.itemId == mSelectedItemId)
			return &e;
	}
	return nullptr;
}

void RelayHexWarehouseDialog::ShowToast(std::string text, bool isError)
{
	mToastText = std::move(text);
	mToastIsError = isError;
	mToastTimer = 2.4;
}

void RelayHexWarehouseDialog::HandleEquipOrUnequipSelected()
{
	const InventoryEntry* sel = SelectedEntry();
	if (!sel || !mApp)
		return;
	auto& store = RelayHexWarehouseStore::Global();
	if (sel->equipped)
	{
		if (store.Unequip(sel->itemId) == RelayHexWarehouse::ActionResult::Ok)
		{
			mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
			RebuildInventory();
		}
		return;
	}

	const auto res = store.Equip(sel->itemId);
	if (res == RelayHexWarehouse::ActionResult::Ok)
	{
		mApp->PlaySample(Sexy::SOUND_CHIME);
		RebuildInventory();
	}
	else if (res == RelayHexWarehouse::ActionResult::SlotsFull)
	{
		mApp->PlaySample(Sexy::SOUND_BUZZER);
		ShowToast(mApp->GetString("RELAY_HEX_WAREHOUSE_ERR_SLOTS_FULL", "Equipped slots are full."), true);
	}
	else if (res == RelayHexWarehouse::ActionResult::FamilyElementConflict)
	{
		mApp->PlaySample(Sexy::SOUND_BUZZER);
		ShowToast(mApp->GetString("RELAY_HEX_WAREHOUSE_ERR_ELEMENT_CONFLICT", "Same plant family cannot equip two element hexes."), true);
	}
	else if (res == RelayHexWarehouse::ActionResult::NotOwned)
	{
		mApp->PlaySample(Sexy::SOUND_BUZZER);
		ShowToast(mApp->GetString("RELAY_HEX_WAREHOUSE_ERR_EXHAUSTED", "No remaining uses left."), true);
	}
	else
	{
		mApp->PlaySample(Sexy::SOUND_BUZZER);
	}
}

void RelayHexWarehouseDialog::OpenSalvageModal()
{
	const InventoryEntry* sel = SelectedEntry();
	if (!sel || sel->charges <= 0)
		return;
	mSalvageOpen = true;
	mSalvageItemId = sel->itemId;
	mSalvageMax = sel->charges;
	mSalvageCount = 1;
	mUnlockPromptSlot = 0;
}

void RelayHexWarehouseDialog::ConfirmSalvage()
{
	if (!mApp || !mApp->mPlayerInfo || !mSalvageOpen)
		return;
	auto& store = RelayHexWarehouseStore::Global();
	int refundUnits = 0;
	const auto res = store.Salvage(*mApp->mPlayerInfo, mSalvageItemId, mSalvageCount, refundUnits);
	if (res == RelayHexWarehouse::ActionResult::Ok)
	{
		mApp->PlaySample(Sexy::SOUND_COIN);
		char buf[128]{};
		const std::string fmt = mApp->GetString("RELAY_HEX_WAREHOUSE_SALVAGE_OK", "Salvaged %d use(s) for %s.");
		std::snprintf(buf, sizeof(buf), fmt.c_str(), mSalvageCount, LawnApp::GetMoneyString(refundUnits).c_str());
		ShowToast(buf, false);
		mSalvageOpen = false;
		RebuildInventory();
	}
	else
	{
		mApp->PlaySample(Sexy::SOUND_BUZZER);
		ShowToast(mApp->GetString("RELAY_HEX_WAREHOUSE_IO_ERR", "Failed to save Hex Warehouse."), true);
	}
}

void RelayHexWarehouseDialog::ConfirmUnlockSlot()
{
	if (!mApp || !mApp->mPlayerInfo || mUnlockPromptSlot < 3 || mUnlockPromptSlot > 5)
		return;
	auto& store = RelayHexWarehouseStore::Global();
	const auto res = store.UnlockNextSlotWithCoins(*mApp->mPlayerInfo, mUnlockPromptSlot);
	if (res == RelayHexWarehouse::ActionResult::Ok)
	{
		mApp->PlaySample(Sexy::SOUND_PRIZE);
		char buf[96]{};
		const std::string fmt = mApp->GetString("RELAY_HEX_WAREHOUSE_UNLOCK_OK", "Unlocked Slot %d!");
		std::snprintf(buf, sizeof(buf), fmt.c_str(), mUnlockPromptSlot);
		ShowToast(buf, false);
		mUnlockPromptSlot = 0;
	}
	else if (res == RelayHexWarehouse::ActionResult::InsufficientCoins)
	{
		mApp->PlaySample(Sexy::SOUND_BUZZER);
		ShowToast(mApp->GetString("RELAY_HEX_GACHA_NO_COINS", "Not enough coins."), true);
		mUnlockPromptSlot = 0;
	}
	else
	{
		mApp->PlaySample(Sexy::SOUND_BUZZER);
		mUnlockPromptSlot = 0;
	}
}

void RelayHexWarehouseDialog::Update()
{
	LawnDialog::Update();
	if (mToastTimer > 0.0)
	{
		mToastTimer = std::max(0.0, mToastTimer - 0.01);
		if (mToastTimer <= 0.0)
			mToastText.clear();
	}
	MarkDirty();
}

void RelayHexWarehouseDialog::Draw(Sexy::Graphics* g)
{
	if (!g || !mApp)
		return;

	const Layout l = ComputeLayout();
	const double timeSec = static_cast<double>(SDL_GetTicks()) * 0.001;
	const auto& store = RelayHexWarehouseStore::Global();

	const std::string title = mApp->GetString("RELAY_HEX_WAREHOUSE_TITLE", "Hex Warehouse");
	RelayDraftUi::DrawDraftModalShell(g, l.panel, l.titleBox, title, mApp);

	// Top tabs
	RelayHexCardUi::DrawSlateTab(
		g, *mApp, l.tabPlant,
		mApp->GetString("RELAY_HEX_WAREHOUSE_TAB_PLANT", "Plant Hexes"),
		true, l.tabPlant.Contains(mMouseX, mMouseY), true, false, false);
	RelayHexCardUi::DrawSlateTab(
		g, *mApp, l.tabIZombie,
		mApp->GetString("RELAY_HEX_WAREHOUSE_TAB_IZOMBIE", "I, Zombie (Soon)"),
		false, l.tabIZombie.Contains(mMouseX, mMouseY), false, false, true);

	// Coin balance pill
	const int coins = mApp->mPlayerInfo ? mApp->mPlayerInfo->mCoins : 0;
	RelayDraftUi::DrawSlateBeveledBox(g, l.coinPill, 3, Sexy::Color(20, 28, 40, 236), Sexy::Color(168, 146, 86, 210), 1, true);
	RelaySlateUi::DrawTextClipped(g, LawnApp::GetMoneyString(coins), HudFont(12), Sexy::Color(245, 215, 110), l.coinPill, DS_ALIGN_CENTER);

	// Solo PvE toggle button
	const bool pveOn = store.EnabledForPve();
	const std::string toggleLabel = pveOn
		? mApp->GetString("RELAY_HEX_WAREHOUSE_TOGGLE_ON", "Solo: ON")
		: mApp->GetString("RELAY_HEX_WAREHOUSE_TOGGLE_OFF", "Solo: OFF");
	DrawSmallActionButton(
		g, l.toggleBtn, toggleLabel,
		l.toggleBtn.Contains(mMouseX, mMouseY), true,
		pveOn ? Sexy::Color(30, 62, 46, 240) : Sexy::Color(46, 52, 66, 238),
		pveOn ? Sexy::Color(40, 82, 60, 248) : Sexy::Color(60, 68, 86, 246),
		pveOn ? Sexy::Color(108, 212, 142, 235) : Sexy::Color(112, 126, 148, 215),
		pveOn ? Sexy::Color(208, 250, 218) : Sexy::Color(196, 206, 222),
		12);

	// Close button
	DrawSmallActionButton(
		g, l.closeBtn, "×",
		l.closeBtn.Contains(mMouseX, mMouseY), true,
		Sexy::Color(50, 34, 40, 238), Sexy::Color(76, 44, 52, 248),
		Sexy::Color(168, 98, 108, 220), Sexy::Color(245, 220, 224), 15);

	// Equipped header
	char hdrBuf[96]{};
	const std::string hdrFmt = mApp->GetString("RELAY_HEX_WAREHOUSE_EQUIPPED_HDR", "Equipped Slots (%d/%d)");
	std::snprintf(hdrBuf, sizeof(hdrBuf), hdrFmt.c_str(),
		static_cast<int>(store.EquippedIds().size()), store.UnlockedSlots());
	RelaySlateUi::DrawTextClipped(g, hdrBuf, HudFont(12), Sexy::Color(206, 218, 236), l.equippedHeader, DS_ALIGN_LEFT);

	// Toast message right-aligned in equipped header row
	if (!mToastText.empty())
	{
		const Sexy::Color toastCol = mToastIsError ? Sexy::Color(255, 134, 134) : Sexy::Color(126, 234, 154);
		RelaySlateUi::DrawTextClipped(g, mToastText, HudFont(12), toastCol, l.equippedHeader, DS_ALIGN_RIGHT);
	}

	// 5 horizontal slots
	for (int i = 0; i < 5; ++i)
	{
		const Box& sb = l.slots[i];
		const bool hovered = (mHoveredSlot == i);
		const int unlocked = store.UnlockedSlots();

		if (i < static_cast<int>(store.EquippedIds().size()))
		{
			const std::string& eqId = store.EquippedIds()[static_cast<std::size_t>(i)];
			const auto resolved = RelayHexWarehouse::ResolveItem(eqId);
			const int charges = store.RemainingCharges(eqId);
			const bool exhausted = charges <= 0;
			const bool isSelected = (eqId == mSelectedItemId);

			const Sexy::Color bg = exhausted ? Sexy::Color(30, 34, 42, 210)
				: (isSelected ? Sexy::Color(46, 56, 74, 245)
					: hovered ? Sexy::Color(40, 50, 68, 242) : Sexy::Color(32, 42, 58, 238));
			const Sexy::Color bd = exhausted ? Sexy::Color(110, 118, 132, 180)
				: (isSelected ? Sexy::Color(245, 215, 110) : Sexy::Color(128, 150, 182, 225));
			RelayDraftUi::DrawSlateBeveledBox(g, sb, 3, bg, bd, isSelected ? 2 : 1, false);

			const Box iconBox{sb.x + 6, sb.y + 8, 36, 36};
			if (resolved.Valid() && !resolved.definition->plants.empty())
				RelayHexCardUi::DrawPlantMiniIcon(g, iconBox, resolved.definition->plants[0]);
			else
				RelayHexCardUi::DrawTierIcon(g, *mApp, iconBox, static_cast<int>(resolved.quality), timeSec);

			const int tx = iconBox.Right() + 5;
			const int tw = std::max(24, sb.Right() - tx - 18);
			const std::string name = resolved.Valid()
				? RelayPerkTitle(mApp, *resolved.definition, resolved.quality)
				: eqId;
			const std::string shortName = RelayHexCardUi::TruncateSingleLine(name, HudFont(11), tw);
			RelaySlateUi::DrawTextClipped(g, shortName, HudFont(11),
				exhausted ? Sexy::Color(152, 162, 176) : Sexy::Color(242, 246, 252),
				{tx, sb.y + 7, tw, 18}, DS_ALIGN_LEFT);

			char chBuf[48]{};
			if (exhausted)
			{
				const std::string ex = mApp->GetString("RELAY_HEX_WAREHOUSE_EXHAUSTED_SHORT", "0 Uses");
				RelaySlateUi::DrawTextClipped(g, ex, HudFont(10), Sexy::Color(224, 128, 128),
					{tx, sb.y + 28, tw + 12, 16}, DS_ALIGN_LEFT);
			}
			else
			{
				const std::string remFmt = mApp->GetString("RELAY_HEX_WAREHOUSE_REMAIN_SHORT", "%d left");
				std::snprintf(chBuf, sizeof(chBuf), remFmt.c_str(), charges);
				RelaySlateUi::DrawTextClipped(g, chBuf, HudFont(10), Sexy::Color(245, 215, 110),
					{tx, sb.y + 28, tw + 12, 16}, DS_ALIGN_LEFT);
			}

			// Corner unequip "×"
			const Box& ub = l.slotUnequipBtns[i];
			const bool uHov = ub.Contains(mMouseX, mMouseY);
			RelayDraftUi::DrawSlateBeveledBox(g, ub, 2,
				uHov ? Sexy::Color(112, 46, 54, 245) : Sexy::Color(44, 34, 42, 225),
				uHov ? Sexy::Color(232, 128, 138) : Sexy::Color(136, 92, 102, 200), 1, false);
			RelaySlateUi::DrawTextClipped(g, "×", HudFont(10), Sexy::Color(242, 224, 228), ub, DS_ALIGN_CENTER);
		}
		else if (i < unlocked)
		{
			RelayDraftUi::DrawSlateBeveledBox(g, sb, 3, Sexy::Color(22, 28, 38, 220), Sexy::Color(76, 92, 116, 205), 1, true);
			RelaySlateUi::DrawTextClipped(g,
				mApp->GetString("RELAY_HEX_WAREHOUSE_SLOT_EMPTY", "+ Equip"),
				HudFont(12), Sexy::Color(136, 152, 176), sb, DS_ALIGN_CENTER);
		}
		else
		{
			const int slotNum = i + 1; // 3, 4, 5
			const int priceUnits = ActiveGameConfig::SoloHexSlotUnlockCostUnits(slotNum);
			const bool isNext = (slotNum == unlocked + 1);
			RelayDraftUi::DrawSlateBeveledBox(g, sb, 3,
				hovered && isNext ? Sexy::Color(36, 42, 54, 232) : Sexy::Color(20, 25, 34, 224),
				hovered && isNext ? Sexy::Color(245, 215, 110, 220) : Sexy::Color(68, 78, 96, 195), 1, true);
			const Box lockBox{sb.x + 8, sb.y + 12, 30, 30};
			RelayHexCardUi::DrawLockIcon(g, *mApp, lockBox, isNext ? 235 : 145);
			const int tx = lockBox.Right() + 4;
			const int tw = std::max(20, sb.Right() - tx - 4);
			RelaySlateUi::DrawTextClipped(g, LawnApp::GetMoneyString(priceUnits), HudFont(12),
				isNext ? Sexy::Color(245, 215, 110) : Sexy::Color(132, 144, 164),
				{tx, sb.y + 10, tw, 18}, DS_ALIGN_LEFT);
			char sBuf[32]{};
			const std::string sFmt = mApp->GetString("RELAY_HEX_SHOP_SLOT_LABEL", "Slot %d");
			std::snprintf(sBuf, sizeof(sBuf), sFmt.c_str(), slotNum);
			RelaySlateUi::DrawTextClipped(g, sBuf, HudFont(10), Sexy::Color(146, 160, 182),
				{tx, sb.y + 30, tw, 16}, DS_ALIGN_LEFT);
		}
	}

	// Middle inventory container
	RelayDraftUi::DrawSlateBeveledBox(g, l.gridBox, 3, Sexy::Color(18, 24, 34, 236), Sexy::Color(66, 80, 104, 220), 1, true);

	if (mEntries.empty())
	{
		RelaySlateUi::DrawTextClipped(
			g,
			mApp->GetString("RELAY_HEX_WAREHOUSE_EMPTY", "No Hexes in warehouse yet. Draw Hex packs in Crazy Dave's Shop!"),
			HudFont(13), Sexy::Color(152, 166, 188), l.gridBox, DS_ALIGN_CENTER);
	}
	else
	{
		g->PushState();
		g->ClipRect(l.gridBox.x + 2, l.gridBox.y + 2, l.gridBox.w - 4, l.gridBox.h - 4);
		for (int i = 0; i < static_cast<int>(mEntries.size()); ++i)
		{
			const Box card = CardRectInGrid(l, i);
			if (card.Bottom() < l.gridBox.y || card.y > l.gridBox.Bottom())
				continue;
			const auto& e = mEntries[static_cast<std::size_t>(i)];
			RelayHexCardUi::HorizontalCardSpec spec;
			spec.title = RelayPerkTitle(mApp, *e.def, e.quality);
			spec.shortSummary = RelayPerkDescription(mApp, *e.def, e.quality);
			spec.quality = static_cast<int>(e.quality);
			spec.badgeCount = e.charges;
			spec.plantIconSeed = !e.def->plants.empty() ? e.def->plants[0] : SEED_NONE;
			spec.isEquipped = e.equipped;
			spec.isExhausted = (e.charges <= 0);
			RelayHexCardUi::DrawHexHorizontalCard(
				g, *mApp, card, spec,
				e.itemId == mSelectedItemId,
				mHoveredCard == i && !mSalvageOpen && mUnlockPromptSlot == 0,
				timeSec);
		}
		g->PopState();

		// Scrollbar
		const int maxScroll = ComputeGridMaxScroll(l);
		if (maxScroll > 0)
		{
			g->SetColor(Sexy::Color(34, 44, 60, 210));
			g->FillRect(l.gridScrollTrack.x, l.gridScrollTrack.y, l.gridScrollTrack.w, l.gridScrollTrack.h);
			const int thumbH = std::max(24, l.gridScrollTrack.h * l.gridBox.h / (l.gridBox.h + maxScroll));
			const int thumbY = l.gridScrollTrack.y + (l.gridScrollTrack.h - thumbH) * mScrollY / maxScroll;
			g->SetColor(Sexy::Color(245, 215, 110, 220));
			g->FillRect(l.gridScrollTrack.x, thumbY, l.gridScrollTrack.w, thumbH);
		}
	}

	// Bottom detail trough
	RelayHexCardUi::DrawRecessedDetailTrough(g, l.detailBox);
	const InventoryEntry* sel = SelectedEntry();
	if (sel && sel->def)
	{
		const std::string name = RelayPerkTitle(mApp, *sel->def, sel->quality);
		const std::string qLabel = RelayQualityLabel(mApp, sel->quality);
		char headBuf[160]{};
		const std::string headFmt = mApp->GetString("RELAY_HEX_WAREHOUSE_DETAIL_HDR", "%s  [%s · %d Uses]");
		std::snprintf(headBuf, sizeof(headBuf), headFmt.c_str(), name.c_str(), qLabel.c_str(), sel->charges);
		RelaySlateUi::DrawTextClipped(g, headBuf, HudFont(13), Sexy::Color(245, 215, 110),
			{l.detailBox.x + 10, l.detailBox.y + 6, l.detailBox.w - 20, 20}, DS_ALIGN_LEFT);

		const std::string desc = RelayPerkDescription(mApp, *sel->def, sel->quality);
		const auto lines = RelaySlateUi::WrapTextForFont(desc, HudFont(12), l.detailBox.w - 20);
		const int lineH = std::max(15, HudFont(12)->GetLineSpacing() - 1);
		for (int li = 0; li < std::min<int>(4, static_cast<int>(lines.size())); ++li)
		{
			RelaySlateUi::DrawTextClipped(g, lines[static_cast<std::size_t>(li)], HudFont(12),
				Sexy::Color(216, 226, 240),
				{l.detailBox.x + 10, l.detailBox.y + 28 + li * lineH, l.detailBox.w - 20, lineH}, DS_ALIGN_LEFT);
		}
	}
	else
	{
		RelaySlateUi::DrawTextClipped(g,
			mApp->GetString("RELAY_HEX_WAREHOUSE_DETAIL_EMPTY", "Select a Hex card to inspect, equip, or salvage."),
			HudFont(12), Sexy::Color(148, 162, 182), l.detailBox, DS_ALIGN_CENTER);
	}

	// Bottom right action buttons: Equip/Unequip (Warm Gold) + Salvage (Brick Red)
	const bool canEquipToggle = sel != nullptr && (sel->equipped || sel->charges > 0);
	const std::string equipLabel = (sel && sel->equipped)
		? mApp->GetString("RELAY_HEX_WAREHOUSE_BTN_UNEQUIP", "Unequip")
		: mApp->GetString("RELAY_HEX_WAREHOUSE_BTN_EQUIP", "Equip");
	RelayDraftUi::DrawHandPaintedPrimaryButton(
		g, *mApp, l.btnEquip, equipLabel, false,
		!mSalvageOpen && mUnlockPromptSlot == 0 && l.btnEquip.Contains(mMouseX, mMouseY),
		canEquipToggle,
		(sel && sel->equipped) ? Sexy::Color(230, 236, 245) : Sexy::Color(245, 215, 110));

	const bool canSalvage = sel != nullptr && sel->charges > 0;
	DrawSmallActionButton(
		g, l.btnSalvage,
		mApp->GetString("RELAY_HEX_WAREHOUSE_BTN_SALVAGE", "Salvage"),
		!mSalvageOpen && mUnlockPromptSlot == 0 && l.btnSalvage.Contains(mMouseX, mMouseY),
		canSalvage,
		RelaySlateUi::Colors::DangerBtnBg,
		RelaySlateUi::Colors::DangerBtnHover,
		RelaySlateUi::Colors::DangerBtnBorder,
		RelaySlateUi::Colors::DangerBtnText, 13);

	// Sub-overlay: Salvage per-charge modal
	if (mSalvageOpen)
	{
		g->SetColor(Sexy::Color(8, 12, 18, 176));
		g->FillRect(14, 14, mWidth - 28, mHeight - 28);
		RelayHexCardUi::DrawHexDock9Slice(g, *mApp, l.salvageModal);

		const auto resolved = RelayHexWarehouse::ResolveItem(mSalvageItemId);
		const int unitPrice = resolved.Valid()
			? ActiveGameConfig::SoloHexSalvageUnitsPerCharge(static_cast<int>(resolved.quality))
			: 0;
		const int totalRefund = unitPrice * mSalvageCount;

		RelaySlateUi::DrawTextClipped(g,
			mApp->GetString("RELAY_HEX_WAREHOUSE_SALVAGE_TITLE", "Salvage Hex Uses"),
			HudFont(15), Sexy::Color(245, 215, 110),
			{l.salvageModal.x + 16, l.salvageModal.y + 14, l.salvageModal.w - 32, 24}, DS_ALIGN_CENTER);

		// Card preview row
		const Box prevBox{l.salvageModal.x + 24, l.salvageModal.y + 48, l.salvageModal.w - 48, 62};
		RelayDraftUi::DrawSlateBeveledBox(g, prevBox, 3, Sexy::Color(20, 28, 40, 235), Sexy::Color(82, 98, 126, 215), 1, true);
		const Box iconBox{prevBox.x + 10, prevBox.y + 11, 40, 40};
		if (resolved.Valid() && !resolved.definition->plants.empty())
			RelayHexCardUi::DrawPlantMiniIcon(g, iconBox, resolved.definition->plants[0]);
		else
			RelayHexCardUi::DrawTierIcon(g, *mApp, iconBox, static_cast<int>(resolved.quality), timeSec);

		const std::string cName = resolved.Valid()
			? RelayPerkTitle(mApp, *resolved.definition, resolved.quality)
			: mSalvageItemId;
		RelaySlateUi::DrawTextClipped(g, cName, HudFont(13), Sexy::Color(242, 246, 252),
			{iconBox.Right() + 10, prevBox.y + 10, prevBox.Right() - iconBox.Right() - 18, 20}, DS_ALIGN_LEFT);
		char infoBuf[128]{};
		const std::string infoFmt = mApp->GetString("RELAY_HEX_WAREHOUSE_SALVAGE_INFO", "Owned: %d  ·  %s / use");
		std::snprintf(infoBuf, sizeof(infoBuf), infoFmt.c_str(), mSalvageMax, LawnApp::GetMoneyString(unitPrice).c_str());
		RelaySlateUi::DrawTextClipped(g, infoBuf, HudFont(11), Sexy::Color(184, 198, 218),
			{iconBox.Right() + 10, prevBox.y + 34, prevBox.Right() - iconBox.Right() - 18, 18}, DS_ALIGN_LEFT);

		// Quantity selector
		DrawSmallActionButton(g, l.salvageMinusBtn, "-", l.salvageMinusBtn.Contains(mMouseX, mMouseY),
			mSalvageCount > 1, RelaySlateUi::Colors::SlateBtnBg, RelaySlateUi::Colors::SlateBtnHover,
			RelaySlateUi::Colors::SlateBtnBorder, RelaySlateUi::Colors::SlateBtnText, 16);
		DrawSmallActionButton(g, l.salvagePlusBtn, "+", l.salvagePlusBtn.Contains(mMouseX, mMouseY),
			mSalvageCount < mSalvageMax, RelaySlateUi::Colors::SlateBtnBg, RelaySlateUi::Colors::SlateBtnHover,
			RelaySlateUi::Colors::SlateBtnBorder, RelaySlateUi::Colors::SlateBtnText, 16);
		char qtyBuf[64]{};
		const std::string qtyFmt = mApp->GetString("RELAY_HEX_WAREHOUSE_SALVAGE_QTY", "Salvage: %d / %d");
		std::snprintf(qtyBuf, sizeof(qtyBuf), qtyFmt.c_str(), mSalvageCount, mSalvageMax);
		RelaySlateUi::DrawTextClipped(g, qtyBuf, HudFont(14), Sexy::Color(242, 246, 252),
			{l.salvageMinusBtn.Right() + 6, l.salvageMinusBtn.y, l.salvagePlusBtn.x - l.salvageMinusBtn.Right() - 12, 30}, DS_ALIGN_CENTER);

		DrawSmallActionButton(g, l.salvageHalfBtn, mApp->GetString("RELAY_HEX_WAREHOUSE_SALVAGE_HALF", "Half"),
			l.salvageHalfBtn.Contains(mMouseX, mMouseY), mSalvageMax > 1,
			RelaySlateUi::Colors::SlateBtnBg, RelaySlateUi::Colors::SlateBtnHover,
			RelaySlateUi::Colors::SlateBtnBorder, RelaySlateUi::Colors::SlateBtnText, 12);
		DrawSmallActionButton(g, l.salvageAllBtn, mApp->GetString("RELAY_HEX_WAREHOUSE_SALVAGE_ALL", "All"),
			l.salvageAllBtn.Contains(mMouseX, mMouseY), mSalvageCount < mSalvageMax,
			RelaySlateUi::Colors::SlateBtnBg, RelaySlateUi::Colors::SlateBtnHover,
			RelaySlateUi::Colors::SlateBtnBorder, RelaySlateUi::Colors::SlateBtnText, 12);

		// Estimated coin refund highlight strip
		const Box refundBox{l.salvageModal.x + 28, l.salvageHalfBtn.Bottom() + 12, l.salvageModal.w - 56, 30};
		RelayDraftUi::DrawSlateBeveledBox(g, refundBox, 3, Sexy::Color(36, 32, 20, 238), Sexy::Color(245, 215, 110, 220), 1, false);
		char refBuf[96]{};
		const std::string refFmt = mApp->GetString("RELAY_HEX_WAREHOUSE_SALVAGE_REFUND", "Refund: %s");
		std::snprintf(refBuf, sizeof(refBuf), refFmt.c_str(), LawnApp::GetMoneyString(totalRefund).c_str());
		RelaySlateUi::DrawTextClipped(g, refBuf, HudFont(14), Sexy::Color(245, 215, 110), refundBox, DS_ALIGN_CENTER);

		// Cancel & Confirm Salvage
		DrawSmallActionButton(g, l.salvageCancelBtn, mApp->GetString("RELAY_HEX_WAREHOUSE_CANCEL", "Cancel"),
			l.salvageCancelBtn.Contains(mMouseX, mMouseY), true,
			RelaySlateUi::Colors::SlateBtnBg, RelaySlateUi::Colors::SlateBtnHover,
			RelaySlateUi::Colors::SlateBtnBorder, RelaySlateUi::Colors::SlateBtnText, 13);
		DrawSmallActionButton(g, l.salvageConfirmBtn, mApp->GetString("RELAY_HEX_WAREHOUSE_SALVAGE_CONFIRM", "Confirm Salvage"),
			l.salvageConfirmBtn.Contains(mMouseX, mMouseY), true,
			RelaySlateUi::Colors::DangerBtnBg, RelaySlateUi::Colors::DangerBtnHover,
			RelaySlateUi::Colors::DangerBtnBorder, RelaySlateUi::Colors::DangerBtnText, 13);
	}
	else if (mUnlockPromptSlot >= 3 && mUnlockPromptSlot <= 5)
	{
		g->SetColor(Sexy::Color(8, 12, 18, 176));
		g->FillRect(14, 14, mWidth - 28, mHeight - 28);
		RelayHexCardUi::DrawHexDock9Slice(g, *mApp, l.unlockModal);

		const int priceUnits = ActiveGameConfig::SoloHexSlotUnlockCostUnits(mUnlockPromptSlot);
		RelaySlateUi::DrawTextClipped(g,
			mApp->GetString("RELAY_HEX_WAREHOUSE_UNLOCK_TITLE", "Unlock Hex Slot"),
			HudFont(15), Sexy::Color(245, 215, 110),
			{l.unlockModal.x + 16, l.unlockModal.y + 18, l.unlockModal.w - 32, 24}, DS_ALIGN_CENTER);

		char msgBuf[128]{};
		const std::string msgFmt = mApp->GetString("RELAY_HEX_WAREHOUSE_UNLOCK_BODY", "Spend %s to permanently unlock Slot %d?");
		std::snprintf(msgBuf, sizeof(msgBuf), msgFmt.c_str(), LawnApp::GetMoneyString(priceUnits).c_str(), mUnlockPromptSlot);
		RelaySlateUi::DrawTextClipped(g, msgBuf, HudFont(13), Sexy::Color(226, 234, 246),
			{l.unlockModal.x + 20, l.unlockModal.y + 62, l.unlockModal.w - 40, 46}, DS_ALIGN_CENTER);

		DrawSmallActionButton(g, l.unlockCancelBtn, mApp->GetString("RELAY_HEX_WAREHOUSE_CANCEL", "Cancel"),
			l.unlockCancelBtn.Contains(mMouseX, mMouseY), true,
			RelaySlateUi::Colors::SlateBtnBg, RelaySlateUi::Colors::SlateBtnHover,
			RelaySlateUi::Colors::SlateBtnBorder, RelaySlateUi::Colors::SlateBtnText, 13);
		RelayDraftUi::DrawHandPaintedPrimaryButton(
			g, *mApp, l.unlockConfirmBtn,
			mApp->GetString("RELAY_HEX_WAREHOUSE_UNLOCK_CONFIRM", "Unlock"),
			false, l.unlockConfirmBtn.Contains(mMouseX, mMouseY),
			coins >= priceUnits, Sexy::Color(245, 215, 110));
	}
}

void RelayHexWarehouseDialog::MouseMove(int x, int y)
{
	LawnDialog::MouseMove(x, y);
	mMouseX = x;
	mMouseY = y;
	const Layout l = ComputeLayout();
	if (mSalvageOpen || mUnlockPromptSlot > 0)
	{
		mHoveredCard = -1;
		mHoveredSlot = -1;
		return;
	}
	mHoveredCard = HitCardInGrid(l, x, y);
	mHoveredSlot = -1;
	for (int i = 0; i < 5; ++i)
	{
		if (l.slots[i].Contains(x, y))
		{
			mHoveredSlot = i;
			break;
		}
	}
}

void RelayHexWarehouseDialog::MouseDown(int x, int y, int theClickCount)
{
	LawnDialog::MouseDown(x, y, theClickCount);
	mMouseX = x;
	mMouseY = y;
	const Layout l = ComputeLayout();

	if (mSalvageOpen)
	{
		if (l.salvageMinusBtn.Contains(x, y))
		{
			mSalvageCount = std::max(1, mSalvageCount - 1);
			if (mApp) mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
		}
		else if (l.salvagePlusBtn.Contains(x, y))
		{
			mSalvageCount = std::min(mSalvageMax, mSalvageCount + 1);
			if (mApp) mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
		}
		else if (l.salvageHalfBtn.Contains(x, y))
		{
			mSalvageCount = std::max(1, mSalvageMax / 2);
			if (mApp) mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
		}
		else if (l.salvageAllBtn.Contains(x, y))
		{
			mSalvageCount = mSalvageMax;
			if (mApp) mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
		}
		else if (l.salvageCancelBtn.Contains(x, y) || !l.salvageModal.Contains(x, y))
		{
			mSalvageOpen = false;
			if (mApp) mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
		}
		else if (l.salvageConfirmBtn.Contains(x, y))
		{
			ConfirmSalvage();
		}
		return;
	}

	if (mUnlockPromptSlot > 0)
	{
		if (l.unlockCancelBtn.Contains(x, y) || !l.unlockModal.Contains(x, y))
		{
			mUnlockPromptSlot = 0;
			if (mApp) mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
		}
		else if (l.unlockConfirmBtn.Contains(x, y))
		{
			ConfirmUnlockSlot();
		}
		return;
	}

	if (l.closeBtn.Contains(x, y))
	{
		if (mApp)
		{
			mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
			mResult = Dialog::ID_OK;
			mApp->KillDialog(mId);
		}
		return;
	}

	if (l.tabIZombie.Contains(x, y))
	{
		if (mApp) mApp->PlaySample(Sexy::SOUND_BUZZER);
		ShowToast(mApp->GetString("RELAY_HEX_WAREHOUSE_IZOMBIE_SOON", "I, Zombie Hex Warehouse is coming soon."), false);
		return;
	}

	if (l.toggleBtn.Contains(x, y))
	{
		auto& store = RelayHexWarehouseStore::Global();
		store.SetEnabledForPve(!store.EnabledForPve());
		if (mApp) mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
		return;
	}

	// Equipped 5-slot clicks
	auto& store = RelayHexWarehouseStore::Global();
	for (int i = 0; i < 5; ++i)
	{
		if (!l.slots[i].Contains(x, y))
			continue;
		if (i < static_cast<int>(store.EquippedIds().size()))
		{
			if (l.slotUnequipBtns[i].Contains(x, y))
			{
				store.UnequipSlot(static_cast<std::size_t>(i));
				if (mApp) mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
				RebuildInventory();
			}
			else
			{
				mSelectedItemId = store.EquippedIds()[static_cast<std::size_t>(i)];
				if (mApp) mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
			}
		}
		else if (i >= store.UnlockedSlots())
		{
			const int targetSlot = i + 1;
			if (targetSlot == store.UnlockedSlots() + 1)
			{
				const int price = ActiveGameConfig::SoloHexSlotUnlockCostUnits(targetSlot);
				if (mApp && mApp->mPlayerInfo && mApp->mPlayerInfo->mCoins < price)
				{
					mApp->PlaySample(Sexy::SOUND_BUZZER);
					ShowToast(mApp->GetString("RELAY_HEX_GACHA_NO_COINS", "Not enough coins."), true);
				}
				else
				{
					mUnlockPromptSlot = targetSlot;
					if (mApp) mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
				}
			}
			else
			{
				if (mApp) mApp->PlaySample(Sexy::SOUND_BUZZER);
				ShowToast(mApp->GetString("RELAY_HEX_WAREHOUSE_UNLOCK_ORDER", "Unlock the previous slot first."), true);
			}
		}
		return;
	}

	if (l.btnEquip.Contains(x, y))
	{
		HandleEquipOrUnequipSelected();
		return;
	}

	if (l.btnSalvage.Contains(x, y))
	{
		const InventoryEntry* sel = SelectedEntry();
		if (sel && sel->charges > 0)
		{
			if (mApp) mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
			OpenSalvageModal();
		}
		return;
	}

	if (l.gridBox.Contains(x, y))
	{
		mPointerDownInGrid = true;
		mDraggingGrid = false;
		mPressX = x;
		mPressY = y;
		mDragStartScrollY = mScrollY;
		mPressedCardIdx = HitCardInGrid(l, x, y);
	}
}

void RelayHexWarehouseDialog::MouseDrag(int x, int y)
{
	LawnDialog::MouseDrag(x, y);
	mMouseX = x;
	mMouseY = y;
	if (!mPointerDownInGrid)
		return;
	const int dy = y - mPressY;
	if (!mDraggingGrid && (std::abs(dy) >= kDragThresholdPx || std::abs(x - mPressX) >= kDragThresholdPx))
		mDraggingGrid = true;
	if (mDraggingGrid)
	{
		const Layout l = ComputeLayout();
		mScrollY = std::clamp(mDragStartScrollY - dy, 0, ComputeGridMaxScroll(l));
	}
}

void RelayHexWarehouseDialog::MouseUp(int x, int y, int theClickCount)
{
	LawnDialog::MouseUp(x, y, theClickCount);
	mMouseX = x;
	mMouseY = y;
	if (mPointerDownInGrid)
	{
		if (!mDraggingGrid)
		{
			const Layout l = ComputeLayout();
			const int hit = HitCardInGrid(l, x, y);
			if (hit >= 0 && hit == mPressedCardIdx && hit < static_cast<int>(mEntries.size()))
			{
				const std::string& clickedId = mEntries[static_cast<std::size_t>(hit)].itemId;
				const bool alreadySelected = (clickedId == mSelectedItemId);
				mSelectedItemId = clickedId;
				if (alreadySelected && theClickCount >= 2)
					HandleEquipOrUnequipSelected();
				else if (mApp)
					mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
			}
		}
		mPointerDownInGrid = false;
		mDraggingGrid = false;
		mPressedCardIdx = -1;
	}
}

void RelayHexWarehouseDialog::MouseWheel(int theDelta)
{
	if (mSalvageOpen || mUnlockPromptSlot > 0)
		return;
	const Layout l = ComputeLayout();
	mScrollY = std::clamp(mScrollY - theDelta * 36, 0, ComputeGridMaxScroll(l));
}

void RelayHexWarehouseDialog::KeyDown(Sexy::KeyCode theKey)
{
	if (theKey == KEYCODE_ESCAPE)
	{
		if (mSalvageOpen)
		{
			mSalvageOpen = false;
			return;
		}
		if (mUnlockPromptSlot > 0)
		{
			mUnlockPromptSlot = 0;
			return;
		}
		if (mApp)
		{
			mResult = Dialog::ID_OK;
			mApp->KillDialog(mId);
		}
		return;
	}
	LawnDialog::KeyDown(theKey);
}
