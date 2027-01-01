#pragma once

#include "LawnDialog.h"
#include "../System/RelayDraftUiModel.h"
#include "../System/RelayHexWarehouseStore.h"

#include <string>
#include <vector>

class RelayHexWarehouseDialog : public LawnDialog
{
public:
	explicit RelayHexWarehouseDialog(LawnApp* theApp);
	~RelayHexWarehouseDialog() override;

	void Update() override;
	void Draw(Sexy::Graphics* g) override;
	void MouseMove(int x, int y) override;
	void MouseDown(int x, int y, int theClickCount) override;
	void MouseDrag(int x, int y) override;
	void MouseUp(int x, int y, int theClickCount) override;
	void MouseWheel(int theDelta) override;
	void KeyDown(Sexy::KeyCode theKey) override;

private:
	struct InventoryEntry
	{
		std::string itemId;
		const RelayPerkDefinition* def = nullptr;
		RelayPerkQuality quality = RelayPerkQuality::None;
		int charges = 0;
		bool equipped = false;
	};

	struct Layout
	{
		RelayDraftUi::Box panel;
		RelayDraftUi::Box titleBox;
		RelayDraftUi::Box closeBtn;
		RelayDraftUi::Box tabPlant;
		RelayDraftUi::Box tabIZombie;
		RelayDraftUi::Box coinPill;
		RelayDraftUi::Box toggleBtn;
		RelayDraftUi::Box equippedHeader;
		RelayDraftUi::Box slots[5];
		RelayDraftUi::Box slotUnequipBtns[5];
		RelayDraftUi::Box gridBox;
		RelayDraftUi::Box gridScrollTrack;
		RelayDraftUi::Box detailBox;
		RelayDraftUi::Box btnEquip;
		RelayDraftUi::Box btnSalvage;
		int cardW = 296;
		int cardH = 54;
		int cardGapX = 8;
		int cardGapY = 6;
		int gridPadX = 8;
		int gridPadY = 6;
		// Salvage sub-overlay
		RelayDraftUi::Box salvageModal;
		RelayDraftUi::Box salvageMinusBtn;
		RelayDraftUi::Box salvagePlusBtn;
		RelayDraftUi::Box salvageHalfBtn;
		RelayDraftUi::Box salvageAllBtn;
		RelayDraftUi::Box salvageCancelBtn;
		RelayDraftUi::Box salvageConfirmBtn;
		// Slot unlock confirm sub-overlay
		RelayDraftUi::Box unlockModal;
		RelayDraftUi::Box unlockCancelBtn;
		RelayDraftUi::Box unlockConfirmBtn;
	};

	Layout ComputeLayout() const;
	void RebuildInventory();
	int ComputeGridMaxScroll(const Layout& l) const;
	RelayDraftUi::Box CardRectInGrid(const Layout& l, int idx) const;
	int HitCardInGrid(const Layout& l, int x, int y) const;
	const InventoryEntry* SelectedEntry() const;
	void ShowToast(std::string text, bool isError);
	void HandleEquipOrUnequipSelected();
	void OpenSalvageModal();
	void ConfirmSalvage();
	void ConfirmUnlockSlot();

	std::vector<InventoryEntry> mEntries;
	std::string mSelectedItemId;
	int mHoveredCard = -1;
	int mHoveredSlot = -1;
	int mScrollY = 0;

	// Touch / drag scrolling
	bool mPointerDownInGrid = false;
	bool mDraggingGrid = false;
	int mPressX = 0;
	int mPressY = 0;
	int mDragStartScrollY = 0;
	int mPressedCardIdx = -1;

	// Salvage sub-overlay state
	bool mSalvageOpen = false;
	std::string mSalvageItemId;
	int mSalvageCount = 1;
	int mSalvageMax = 1;

	// Slot unlock sub-overlay state
	int mUnlockPromptSlot = 0; // 0 = closed, 3/4/5 = confirming unlock

	// Feedback toast
	std::string mToastText;
	bool mToastIsError = false;
	double mToastTimer = 0.0;

	int mMouseX = -1;
	int mMouseY = -1;
};
