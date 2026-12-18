#ifndef PVZ_RELAY_DIALOG_H
#define PVZ_RELAY_DIALOG_H

#include "LawnDialog.h"
#include "../System/RelayClient.h"
#include "../System/RelayCloudSaveLayout.h"
#ifdef PVZ_RELAY_ONLINE
#include "../System/RelayOnline.h"
#endif
#include "widget/EditListener.h"
#include <array>
#include <string_view>

class LawnEditWidget;
std::string RelayRoomError(LawnApp& theApp, std::string_view theError);
std::string RelayDifficultyName(LawnApp& theApp, int theDifficulty);

class RelayDialog : public LawnDialog, public EditListener
{
public:
	enum class Mode { Direct, Discovered, Settings, CreateLan, CreateOnline, Invitation };
	explicit RelayDialog(LawnApp* theApp, Mode theMode = Mode::Direct, const RelayClient::RoomListing* theRoom = nullptr,
		bool theWatch = false);
	~RelayDialog() override;

	void AddedToManager(WidgetManager* theManager) override;
	void RemovedFromManager(WidgetManager* theManager) override;
	void Resize(int theX, int theY, int theWidth, int theHeight) override;
	void Draw(Graphics* g) override;
	void Update() override;
	void ButtonDepress(int theId) override;
	void MouseDown(int x, int y, int theClickCount) override;
	void KeyDown(KeyCode theKey) override;
	void EditWidgetText(int theId, const std::string& theText) override;
	bool IsRegisteringRoom() const { return mRegisteringRoom; }
	void RegistrationFailed(std::string theError);

private:
	enum Field { Address, Port, Name, Password, FieldCount };
	void Submit();
	void SetChoiceLabels();
	bool HasVisiblePort() const;
	bool UsesPlaintextRoomConnection() const;
	bool HasPlaintextRoomPassword() const;
	bool HasPlaintextServerPassword() const;
	void ShowError(std::string theText, Field theField = FieldCount);

	Mode mMode;
	bool mWatch;
	std::array<std::unique_ptr<LawnEditWidget>, FieldCount> mFields;
	std::unique_ptr<LawnStoneButton> mCapacityButton;
	std::unique_ptr<LawnStoneButton> mDifficultyButton;
	std::string mRoomId;
	std::string mRoomName;
	std::string mAddress;
#ifdef PVZ_RELAY_ONLINE
	bool ShowCloudSaveControls() const;
	RelayCloudSaveLayout::Box CloudToggleRect();
	RelayCloudSaveLayout::Box CloudSlotRect(int theIndex);
	void OpenCloudKeyDialog();
	void RefreshCloudSlots();
	const RelayCloudSave::SlotInfo* FindCloudSlot(int theSlotIndex) const;
	std::string mOnlineWebSocketBase;
	bool mOnlineCloudSaveAvailable = false;
	bool mEnableCloudSave = false;
	int mSelectedCloudSlot = 1;
	std::unique_ptr<RelayOnline::CloudAuthQuery> mCloudAuthQuery;
	std::optional<RelayCloudSave::AuthResult> mCloudAuthResult;
#endif
	std::string mStatus;
	int mPort = 27015;
	int mCapacity = 4;
	int mDifficulty = 1;
	bool mCrossNetwork = false;
	bool mRegisteringRoom = false;
	bool mWaitingPermission = false;
};

#endif
