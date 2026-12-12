#ifndef PVZ_RELAY_SERVER_DIALOG_H
#define PVZ_RELAY_SERVER_DIALOG_H

#ifdef PVZ_RELAY_ONLINE
#include "LawnDialog.h"
#include "../System/RelayOnline.h"
#include "widget/EditListener.h"
#include <array>

class LawnEditWidget;
class RelayLobbyDialog;

std::string RelayServerError(LawnApp& theApp, std::string_view theError);
bool RelayUsesPlaintext(std::string_view theAddress);

class RelayServerDialog : public LawnDialog, public EditListener
{
public:
	RelayServerDialog(LawnApp* theApp, RelayLobbyDialog& theLobby, bool theInvitation);
	~RelayServerDialog() override;

	void AddedToManager(WidgetManager* theManager) override;
	void RemovedFromManager(WidgetManager* theManager) override;
	void Resize(int theX, int theY, int theWidth, int theHeight) override;
	void Draw(Graphics* g) override;
	void Update() override;
	void ButtonDepress(int theId) override;
	void KeyDown(KeyCode theKey) override;
	void EditWidgetText(int theId, const std::string& theText) override;

private:
	enum class Page { Servers, Edit, Invitation, Review };
	enum Field { Name, Address, Password, Invitation, FieldCount };
	static constexpr int ServerRowCount = 3;

	void ReloadServers(std::string_view theFocus);
	void FocusServer(int theIndex);
	void CheckServer(bool theRequestPermission);
	void ChangePage(Page thePage);
	void EditServer(bool theExisting);
	void DiscardPreviousPassword();
	void UpdateControls();
	void Submit();
	void SaveServer();
	void ReviewInvitation();
	void JoinInvitation();
	void RemoveServer();
	bool DraftAddress(std::string& theAddress, std::string& theError) const;
	void SetError(std::string_view theError);
	void DrawServers(Graphics* g);
	void DrawForm(Graphics* g);
	void DrawLine(Graphics* g, std::string_view theText, int theX, int theBaseline, int theWidth,
		_Font* theFont, const Color& theColor);
	const RelayOnline::SavedServer* FocusedServer() const;
	std::string PasswordFor(const RelayOnline::SavedServer& theEntry) const;

	RelayLobbyDialog& mLobby;
	Page mPage;
	std::array<std::unique_ptr<LawnEditWidget>, FieldCount> mFields;
	std::array<std::unique_ptr<LawnStoneButton>, ServerRowCount> mServerRows;
	std::unique_ptr<LawnStoneButton> mAddButton;
	std::unique_ptr<LawnStoneButton> mEditButton;
	std::unique_ptr<LawnStoneButton> mRemoveButton;
	std::unique_ptr<LawnStoneButton> mCheckButton;
	std::unique_ptr<LawnStoneButton> mPreviousButton;
	std::unique_ptr<LawnStoneButton> mNextButton;
	std::unique_ptr<LawnStoneButton> mAllowButton;
	std::unique_ptr<LawnStoneButton> mRememberButton;
	std::unique_ptr<LawnStoneButton> mSaveInviteButton;
	std::unique_ptr<LawnStoneButton> mPasteButton;
	std::vector<RelayOnline::SavedServer> mServers;
	RelayOnline::Server mInvitedServer;
	std::unique_ptr<RelayOnline::Probe> mProbe;
	RelayOnline::Health mHealth;
	std::string mOriginalAddress;
	std::string mInviteRoom;
	std::string mPermissionAddress;
	std::string mPasswordAddress;
	std::string mStatus;
	mutable Page mDraftPage = Page::Servers;
	mutable std::string mDraftInput;
	mutable std::string mDraftAddress;
	mutable std::string mDraftError;
	std::uint64_t mDirectoryVersion = 0;
	int mFirstServer = 0;
	int mFocusedServer = -1;
	bool mConfirmRemove = false;
	bool mRememberPassword = false;
	bool mSaveInviteServer = false;
	bool mHealthKnown = false;
	bool mWaitingPermission = false;
};
#endif

#endif
