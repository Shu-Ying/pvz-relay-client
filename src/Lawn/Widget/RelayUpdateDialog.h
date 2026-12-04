#pragma once

#include "LawnDialog.h"

class RelayUpdateDialog : public LawnDialog
{
public:
	explicit RelayUpdateDialog(LawnApp* theApp);
	~RelayUpdateDialog() override;

	void Resize(int theX, int theY, int theWidth, int theHeight) override;
	void Update() override;
	void Draw(Graphics* g) override;
	void ButtonDepress(int theId) override;
	void KeyDown(KeyCode theKey) override;

private:
	bool mBrowserOpenFailed = false;
	void RefreshButtons();
	std::string StatusLine() const;
	void Close();
};
