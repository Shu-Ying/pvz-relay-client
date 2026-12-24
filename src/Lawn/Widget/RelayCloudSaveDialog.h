#pragma once

#ifdef PVZ_RELAY_ONLINE

#include "LawnDialog.h"
#include "../System/RelayCloudSaveJson.h"
#include "../System/RelayCloudSaveLayout.h"
#include "../System/RelayOnline.h"
#include "widget/EditListener.h"
#include <functional>
#include <memory>
#include <string>

class LawnEditWidget;
class RelayLobbyDialog;

class RelayCloudKeyDialog : public LawnDialog, public EditListener
{
public:
	RelayCloudKeyDialog(LawnApp* theApp, std::function<void()> theOnChanged = {},
		bool theProfileSyncEnabled = false);
	~RelayCloudKeyDialog() override;

	void AddedToManager(WidgetManager* theManager) override;
	void RemovedFromManager(WidgetManager* theManager) override;
	void Resize(int theX, int theY, int theWidth, int theHeight) override;
	void Draw(Graphics* g) override;
	void Update() override;
	void ButtonDepress(int theId) override;
	void KeyDown(KeyCode theKey) override;
	void EditWidgetText(int theId, const std::string& theText) override;

private:
	void PasteFromClipboard();
	void StartVerifyAndBind();
	void UnbindKey();
	void TriggerManualSync();
	void RefreshButtonStates();
	RelayCloudSaveLayout::KeyDialogLayout ComputeLayout();

	std::unique_ptr<LawnEditWidget> mKeyField;
	std::unique_ptr<LawnStoneButton> mPasteButton;
	std::unique_ptr<LawnStoneButton> mVerifyButton;
	std::unique_ptr<LawnStoneButton> mUnbindButton;
	std::unique_ptr<LawnStoneButton> mSyncNowButton;
	std::unique_ptr<RelayOnline::CloudAuthQuery> mAuthQuery;
	std::string mPendingKey;
	std::string mStatus;
	bool mStatusIsError = false;
	bool mProfileSyncEnabled = false;
	std::uint64_t mSeenManualFeedbackSeq = 0;
	std::function<void()> mOnChanged;
};

class RelayCloudResumeDialog : public LawnDialog, public EditListener
{
public:
	explicit RelayCloudResumeDialog(LawnApp* theApp);
	~RelayCloudResumeDialog() override;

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
	bool IsKeyInvalid() const;
	bool ShowSlotCards() const;
	void StartAuthRefresh();
	void OpenKeyDialog();
	void TriggerManualSync();
	void RecalcDialogSize();
	int FindFirstEmptySlot() const;
	void SubmitResume(std::string_view theSaveCode, bool theWriteToOwnSlot, std::uint8_t theSlotIndex);
	const RelayCloudSave::SlotInfo* FindSlot(int theSlotIndex) const;
	RelayCloudSaveLayout::ResumeDialogLayout ComputeLayout();

	std::unique_ptr<LawnEditWidget> mCodeField;
	std::unique_ptr<RelayOnline::CloudAuthQuery> mAuthQuery;
	std::optional<RelayCloudSave::AuthResult> mAuthResult;
	std::string mAuthError;
	std::string mStatus;
	bool mStatusIsError = false;
	std::string mSyncFeedback;
	bool mSyncFeedbackIsError = false;
	std::uint64_t mSeenManualFeedbackSeq = 0;
	std::uint64_t mSeenDirectoryVersion = 0;
	bool mSaveFutureProgress = false;
	bool mAllowSpectate = true;
	bool mRegisteringRoom = false;
	float mAppliedEditScale = 1.0f;
};

#endif
