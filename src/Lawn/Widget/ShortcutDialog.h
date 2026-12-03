#pragma once

#include "LawnDialog.h"
#include "../../LawnApp.h"

class ShortcutDialog : public LawnDialog
{
public:
	explicit ShortcutDialog(LawnApp* theApp);
	~ShortcutDialog() override;
	void AddedToManager(WidgetManager* theManager) override;
	void RemovedFromManager(WidgetManager* theManager) override;
	void Resize(int theX, int theY, int theWidth, int theHeight) override;
	void Draw(Graphics* g) override;
	void KeyDown(KeyCode theKey, bool theIsRepeat) override;
	void ButtonDepress(int theId) override;

private:
	static constexpr int BindingCount = ClientSettings::NUM_SHORTCUTS * 2;
	enum { Clear = BindingCount, Defaults, Cancel, Save, ButtonCount };
	std::array<std::unique_ptr<LawnStoneButton>, ButtonCount> mButtons;
	ClientSettings mDraft;
	int mCapture = -1;
	std::string mError;

	std::string ActionName(int theIndex) const;
	bool ValidateKey(int theCell, KeyCode theKey);
	void RefreshButtons();
	void Close();
};
