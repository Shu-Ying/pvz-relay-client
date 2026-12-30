#ifndef PVZ_RELAY_DIALOG_H
#define PVZ_RELAY_DIALOG_H

#include "LawnDialog.h"
#include "RelaySlateUi.h"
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
std::string RelayGameModeName(LawnApp& theApp, RelayClient::GameMode theMode);

class RelayDialog : public LawnDialog, public EditListener
{
	friend struct RelayDialogRegressionAccess;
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
	struct FormLayout
	{
		RelaySlateUi::Box statusPill;
		RelaySlateUi::Box nameLabel, nameInput;
		RelaySlateUi::Box passwordLabel, passwordInput;
		RelaySlateUi::Box portLabel, portInput;
		RelaySlateUi::Box modeLabel;
		RelaySlateUi::ArrowSwitcherLayout modeSwitcher;
		RelaySlateUi::Box capacityLabel;
		RelaySlateUi::ArrowSwitcherLayout capacitySwitcher;
		RelaySlateUi::Box difficultyLabel;
		RelaySlateUi::ArrowSwitcherLayout difficultySwitcher;
		RelaySlateUi::Box lockNotice;
		RelaySlateUi::Box spectateLabel;
		RelaySlateUi::Box spectateCheckVisual;
		RelaySlateUi::Box spectateCheckHit;
		RelaySlateUi::Box spectateHint;
		RelaySlateUi::Box cloudPanel;
		RelaySlateUi::Box cloudCheckVisual;
		RelaySlateUi::Box cloudCheckHit;
		RelaySlateUi::Box cloudHint;
		std::array<RelaySlateUi::Box, 3> cloudSlotCards;
		RelaySlateUi::Box cloudBindButton;
		int statusY = 0;
		int totalHeight = 0;
	};
	bool IsConfigMode() const;
	std::string BuildStatusPillText(Sexy::_Font* theFont, int theMaxTextWidth) const;
	FormLayout ComputeFormLayout(int contentLeft, int contentTop, int contentWidth, float scale = 1.0f) const;
	FormLayout ComputeCurrentFormLayout() const;
	void RecalcDialogSize();
	void Submit();
	bool HasVisiblePort() const;
	bool UsesPlaintextRoomConnection() const;
	bool HasPlaintextRoomPassword() const;
	bool HasPlaintextServerPassword() const;
	void ShowError(std::string theText, Field theField = FieldCount);

	Mode mMode;
	bool mWatch;
	std::array<std::unique_ptr<LawnEditWidget>, FieldCount> mFields;
	std::string mRoomId;
	std::string mRoomName;
	std::string mRoomHost;
	std::string mAddress;
	int mRoomOccupied = 0;
	int mRoomCapacity = 0;
	int mRoomDifficulty = 1;
#ifdef PVZ_RELAY_ONLINE
	bool HasCloudSaveSection() const;
	bool ShowCloudSaveControls() const;
	bool HasCloudSaveBound() const;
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
	bool mAllowSpectate = true;
	RelayClient::GameMode mGameMode = RelayClient::GameMode::Race;
	bool mCloudResumeLocked = false;
	bool mCrossNetwork = false;
	bool mRegisteringRoom = false;
	bool mWaitingPermission = false;
	float mAppliedEditScale = 1.0f;
};

#endif
