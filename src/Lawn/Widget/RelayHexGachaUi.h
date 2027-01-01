#pragma once

#include "LawnDialog.h"
#include "../System/RelayDraftUiModel.h"
#include "../System/RelayHexWarehouseStore.h"

#include <vector>

class RelayHexGachaDialog : public LawnDialog
{
public:
	static constexpr int kResultOpenWarehouse = 1001;

	RelayHexGachaDialog(
		LawnApp* theApp,
		int drawCount,
		std::vector<RelayHexWarehouse::DrawOutcome> outcomes);
	~RelayHexGachaDialog() override;

	void Update() override;
	void Draw(Sexy::Graphics* g) override;
	void MouseMove(int x, int y) override;
	void MouseDown(int x, int y, int theClickCount) override;
	void MouseUp(int x, int y, int theClickCount) override;
	void KeyDown(Sexy::KeyCode theKey) override;

private:
	enum class ButtonKind
	{
		None = 0,
		Warehouse,
		DrawAgain,
		Confirm
	};

	struct Layout
	{
		RelayDraftUi::Box panel;
		RelayDraftUi::Box titleBox;
		RelayDraftUi::Box singleCard;
		RelayDraftUi::Box gridCards[10];
		RelayDraftUi::Box detailStrip;
		RelayDraftUi::Box pityStrip;
		RelayDraftUi::Box btnWarehouse;
		RelayDraftUi::Box btnDrawAgain;
		RelayDraftUi::Box btnConfirm;
	};

	Layout ComputeLayout() const;
	ButtonKind HitButton(const Layout& l, int x, int y) const;
	int HitCard(const Layout& l, int x, int y) const;
	bool CanDrawAgain() const;
	void PerformDrawAgain();

	int mDrawCount = 1;
	std::vector<RelayHexWarehouse::DrawOutcome> mOutcomes;
	int mHoveredCard = -1;
	int mSelectedCard = 0;
	ButtonKind mHoveredBtn = ButtonKind::None;
	ButtonKind mPressedBtn = ButtonKind::None;
	double mRevealSec = 0.0;
	std::string mToastText;
	double mToastTimer = 0.0;
};
