#ifndef PVZ_RELAY_DIALOG_H
#define PVZ_RELAY_DIALOG_H

#include "LawnDialog.h"
#include "widget/EditListener.h"
#include <array>
#include <cstdint>

class LawnEditWidget;
class RelayClient;

class RelayDialog : public LawnDialog, public EditListener
{
public:
	explicit RelayDialog(LawnApp* theApp);
	~RelayDialog() override;

	void AddedToManager(WidgetManager* theManager) override;
	void RemovedFromManager(WidgetManager* theManager) override;
	void Resize(int theX, int theY, int theWidth, int theHeight) override;
	void Draw(Graphics* g) override;
	void Update() override;
	void ButtonDepress(int theId) override;
	void KeyDown(KeyCode theKey) override;
	void EditWidgetText(int theId, const std::string& theText) override;

private:
	enum Field { Address, Port, Seat, FieldCount };
	void Join();
	void ShowError(std::string theText, Field theField);

	std::array<std::unique_ptr<LawnEditWidget>, FieldCount> mFields;
	std::unique_ptr<RelayClient> mConnection;
	std::string mStatus;
	uint64_t mConnectDeadline = 0;
	bool mHasError = false;
};

#endif
