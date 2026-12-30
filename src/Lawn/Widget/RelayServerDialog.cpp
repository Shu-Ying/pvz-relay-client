#include "RelayServerDialog.h"

#ifdef PVZ_RELAY_ONLINE
#include "GameButton.h"
#include "RelayLobbyDialog.h"
#include "RelaySlateUi.h"
#include "../System/BattleHud.h"
#include "../LawnCommon.h"
#include "../System/RelayOnlinePermission.h"
#include "../../LawnApp.h"
#include "../../Resources.h"
#include "graphics/Font.h"
#include "widget/WidgetManager.h"
#include <algorithm>
#include <format>

namespace
{
enum ButtonId
{
	Add = 1200, Edit, Remove, Check, Previous, Next, Allow, Remember, SaveInvite, Paste, FirstServer
};
constexpr Color Parchment(254, 241, 199);
constexpr Color Gold(244, 221, 158);
constexpr Color Moss(190, 224, 128);
constexpr Color Warning(255, 175, 146);
constexpr int RowSpacing = 45;

bool Show(Widget& theWidget, bool theVisible)
{
	theWidget.SetVisible(theVisible);
	theWidget.mMouseVisible = theVisible;
	return theVisible;
}

void Label(LawnStoneButton& theButton, const std::string& theText)
{
	if (theButton.mLabel != theText)
		theButton.SetLabel(theText);
}

}

bool RelayUsesPlaintext(std::string_view theAddress)
{
	return theAddress.starts_with("http://") || theAddress.starts_with("ws://");
}

std::string RelayServerError(LawnApp& theApp, std::string_view theError)
{
	if (theError == "OFFICIAL_LIST_UNAVAILABLE")
		return theApp.GetString("RELAY_ONLINE_ERR_OFFICIAL_LIST_UNAVAILABLE",
			"Could not load the official server list. Check your network, retry, or enter a server address.");
	if (theError == "OFFICIAL_NODE_MISSING")
		return theApp.GetString("RELAY_ONLINE_ERR_OFFICIAL_NODE_MISSING", "This official node is unavailable. Refresh the server list.");
	if (theError == "FETCHING_OFFICIAL_LIST")
		return theApp.GetString("RELAY_ONLINE_FETCHING_OFFICIAL_LIST", "Loading the official server list...");
	if (theError == "SERVER_RETIRED")
		return theApp.GetString("RELAY_ONLINE_ERR_SERVER_RETIRED", "This server entry has been retired (HTTP 410). Refresh or choose a server.");
	if (theError == "CONNECTION_REFUSED")
		return theApp.GetString("RELAY_ONLINE_ERR_CONNECTION_REFUSED", "The server refused the connection. Try again later.");
	if (theError.starts_with("HTTP_") && theError.size() == 8 &&
		theError.substr(5).find_first_not_of("0123456789") == std::string_view::npos)
	{
		const auto aStatus = theError.substr(5);
		return std::vformat(theApp.GetString("RELAY_ONLINE_ERR_HTTP_STATUS", "HTTP {}. Try again later."),
			std::make_format_args(aStatus));
	}
	if (theError == "INVALID_SERVER")
		return theApp.GetString("RELAY_ONLINE_ERR_ADDRESS", "Enter a server address with an optional port.");
	if (theError == "INSECURE")
		return theApp.GetString("RELAY_ONLINE_ERR_INSECURE", "Allow unencrypted HTTP/WS to use this address.");
	if (theError == "INVALID_INVITE")
		return theApp.GetString("RELAY_ONLINE_ERR_INVITE", "Enter a valid multiplayer invitation.");
	if (theError == "SERVER_EXISTS")
		return theApp.GetString("RELAY_ONLINE_ERR_DUPLICATE", "This server is already saved.");
	if (theError == "SERVER_LIMIT")
		return theApp.GetString("RELAY_ONLINE_ERR_LIMIT", "Your server list is full.");
	if (theError == "NOT_FOUND")
		return theApp.GetString("RELAY_ONLINE_ERR_ENTRY_MISSING", "This saved server is no longer available.");
	if (theError == "CONFIG")
		return theApp.GetString("RELAY_ONLINE_ERR_CONFIG", "Could not read or save your server list.");
	if (theError == "INVALID_NAME")
		return theApp.GetString("RELAY_ONLINE_ERR_NAME", "Enter a server name of up to 128 bytes.");
	if (theError == "INVALID_PASSWORD")
		return theApp.GetString("RELAY_ONLINE_ERR_PASSWORD_FORMAT", "Enter a valid server password of up to 128 bytes.");
	if (theError == "SERVER_PASSWORD")
		return theApp.GetString("RELAY_ONLINE_ERR_SERVER_PASSWORD", "The server password is missing or incorrect.");
	if (theError == "SERVER_FULL")
		return theApp.GetString("RELAY_ONLINE_ERR_SERVER_FULL", "Server room limit reached. Try again later.");
	if (theError == "SERVER_BUSY" || theError == "BUSY")
		return theApp.GetString("RELAY_ONLINE_ERR_BUSY", "The server is busy. Try again later.");
	if (theError == "VERSION_OUTDATED")
		return theApp.GetString("RELAY_ONLINE_ERR_VERSION_OUTDATED", "Your client version is outdated. Please update to play online.");
	if (theError == "VERSION")
		return theApp.GetString("RELAY_ONLINE_ERR_VERSION", "Client and server versions are incompatible. Please update.");
	if (theError == "TLS")
		return theApp.GetString("RELAY_ONLINE_ERR_TLS", "Could not establish a secure connection to the server.");
	if (theError == "TIMEOUT")
		return theApp.GetString("RELAY_ONLINE_ERR_TIMEOUT", "The server did not reply in time.");
	if (theError == "INVALID_RESPONSE")
		return theApp.GetString("RELAY_ONLINE_ERR_RESPONSE", "The server returned an unexpected response.");
	if (theError == "NO_SERVER")
		return theApp.GetString("RELAY_ONLINE_NO_SERVER", "Choose a server to find or create rooms.");
	if (theError == "LOCAL_PERMISSION")
		return theApp.GetString("RELAY_ONLINE_ERR_LOCAL_PERMISSION", "Allow local network access in Android Settings to connect.");
	if (theError == "LOCAL_PERMISSION_PENDING")
		return theApp.GetString("RELAY_ONLINE_LOCAL_PERMISSION_PENDING", "Waiting for local network permission...");
	if (theError == "CHECKING_SERVER")
		return theApp.GetString("RELAY_ONLINE_CHECKING_SERVER", "Checking server...");
	if (theError == "CREATE_UNCERTAIN")
		return theApp.GetString("RELAY_ONLINE_ERR_CREATE_UNCERTAIN", "Creation may have succeeded. Check the room list before retrying.");
	return theApp.GetString("RELAY_ONLINE_ERR_UNAVAILABLE", "Could not connect to the server.");
}

RelayServerDialog::RelayServerDialog(LawnApp* theApp, RelayLobbyDialog& theLobby, bool theInvitation)
	: LawnDialog(theApp, DIALOG_RELAY, true, "", "", "", Dialog::BUTTONS_OK_CANCEL),
	mLobby(theLobby), mPage(theInvitation ? Page::Invitation : Page::Servers)
{
	constexpr std::array aLimits{128, 512, 128, 2048};
	_Font* aFieldFont = RelaySlateUi::BodyFont();
	for (int i = 0; i < FieldCount; ++i)
	{
		mFields[i] = CreateEditWidget(i, this, this);
		if (aFieldFont)
			mFields[i]->SetFont(aFieldFont);
		mFields[i]->mAutoCapFirstLetter = false;
		mFields[i]->mMaxChars = aLimits[i];
	}
	for (int i = 0; i < ServerRowCount; ++i)
	{
		mServerRows[i] = MakeButton(FirstServer + i, this, "");
		mServerRows[i]->mBtnNoDraw = true;
	}
	mAddButton = MakeButton(Add, this, mApp->GetString("RELAY_ONLINE_ADD_SERVER", "Add Server"));
	mEditButton = MakeButton(Edit, this, mApp->GetString("RELAY_ONLINE_EDIT_SERVER", "Edit"));
	mRemoveButton = MakeButton(Remove, this, mApp->GetString("RELAY_ONLINE_REMOVE_SERVER", "Remove"));
	mCheckButton = MakeButton(Check, this, mApp->GetString("RELAY_ONLINE_REFRESH_LIST", "Refresh List"));
	mPreviousButton = MakeButton(Previous, this, mApp->GetString("RELAY_ROOMS_PREVIOUS", "Previous"));
	mNextButton = MakeButton(Next, this, mApp->GetString("RELAY_ROOMS_NEXT", "Next"));
	mAllowButton = MakeButton(Allow, this, "");
	mRememberButton = MakeButton(Remember, this, "");
	mSaveInviteButton = MakeButton(SaveInvite, this, "");
	mPasteButton = MakeButton(Paste, this, mApp->GetString("RELAY_ONLINE_PASTE", "Paste from Clipboard"));
	ChangePage(mPage);
	ReloadServers(RelayOnline::Selected().address);
	CalcSize(525 - mHeaderFont->StringWidth(mDialogHeader), 321);
}

RelayServerDialog::~RelayServerDialog() = default;

void RelayServerDialog::AddedToManager(WidgetManager* theManager)
{
	LawnDialog::AddedToManager(theManager);
	for (const auto& aField : mFields)
		AddWidget(aField.get());
	for (const auto& aRow : mServerRows)
		AddWidget(aRow.get());
	for (auto* aButton : {mAddButton.get(), mEditButton.get(), mRemoveButton.get(), mCheckButton.get(),
		mPreviousButton.get(), mNextButton.get(), mAllowButton.get(), mRememberButton.get(), mSaveInviteButton.get(), mPasteButton.get()})
		AddWidget(aButton);
}

void RelayServerDialog::RemovedFromManager(WidgetManager* theManager)
{
	for (auto* aButton : {mAddButton.get(), mEditButton.get(), mRemoveButton.get(), mCheckButton.get(),
		mPreviousButton.get(), mNextButton.get(), mAllowButton.get(), mRememberButton.get(), mSaveInviteButton.get(), mPasteButton.get()})
		RemoveWidget(aButton);
	for (const auto& aRow : mServerRows)
		RemoveWidget(aRow.get());
	for (const auto& aField : mFields)
		RemoveWidget(aField.get());
	LawnDialog::RemovedFromManager(theManager);
}

void RelayServerDialog::Resize(int theX, int theY, int theWidth, int theHeight)
{
	LawnDialog::Resize(theX, theY, theWidth, theHeight);
	if (!mAddButton)
		return;
	const int aLeft = GetLeft() + 12;
	const int aTop = GetTop();
	const int aWidth = GetWidth() - 24;
	const int aButtonHeight = IMAGE_BUTTON_LEFT->mHeight;
	const int aColumn = (aWidth - 3 * 8) / 4;
	for (int i = 0; i < ServerRowCount; ++i)
		mServerRows[i]->Resize(aLeft, aTop + i * RowSpacing, aWidth, RowSpacing - 5);
	mPreviousButton->Resize(aLeft, aTop + 139, 120, aButtonHeight);
	mNextButton->Resize(aLeft + aWidth - 120, aTop + 139, 120, aButtonHeight);

	const std::array aListActions{mAddButton.get(), mEditButton.get(), mRemoveButton.get(), mCheckButton.get()};
	for (int i = 0; i < static_cast<int>(aListActions.size()); ++i)
		aListActions[i]->Resize(aLeft + i * (aColumn + 8), aTop + 222, aColumn, aButtonHeight);

	const int aWideAction = (aWidth - 8) / 2;
	mAllowButton->Resize(aLeft, aTop + (mPage == Page::Edit ? 182 : 137), aWideAction, aButtonHeight);
	mRememberButton->Resize(aLeft + aWideAction + 8, aTop + (mPage == Page::Edit ? 182 : 192), aWideAction, aButtonHeight);
	mSaveInviteButton->Resize(aLeft, aTop + 192, aWideAction, aButtonHeight);
	mPasteButton->Resize(aLeft, aTop + 91, aWideAction, aButtonHeight);

	const int aFieldX = aLeft + 8;
	const int aFieldWidth = aWidth - 16;
	mFields[Name]->Resize(aFieldX, aTop + 20, aFieldWidth, 32);
	mFields[Address]->Resize(aFieldX, aTop + 74, aFieldWidth, 32);
	mFields[Password]->Resize(aFieldX, aTop + (mPage == Page::Review ? 147 : 128), aFieldWidth, 32);
	mFields[Invitation]->Resize(aFieldX, aTop + 40, aFieldWidth, 34);
}

void RelayServerDialog::DrawLine(Graphics* g, std::string_view theText, int theX, int theBaseline, int theWidth,
	_Font* theFont, const Color& theColor)
{
	Graphics aLine(*g);
	aLine.SetFont(theFont);
	aLine.SetColor(theColor);
	aLine.ClipRect(theX, theBaseline - theFont->GetAscent(), theWidth, theFont->GetHeight());
	aLine.DrawString(theText, theX, theBaseline);
}

void RelayServerDialog::Draw(Graphics* g)
{
	{
		Graphics scrim(*g);
		scrim.SetColor(Color(0, 0, 0, 145));
		scrim.FillFullScreenRect();
	}
	LawnDialog::Draw(g);
	if (mPage == Page::Servers)
		DrawServers(g);
	else
		DrawForm(g);
	DrawLine(g, mStatus, GetLeft() + 12, GetTop() + 280, GetWidth() - 24, FONT_BRIANNETOD16, Warning);
}

void RelayServerDialog::DrawServers(Graphics* g)
{
	const int aLeft = GetLeft() + 12;
	const int aTop = GetTop();
	const int aWidth = GetWidth() - 24;
	const auto aSelected = RelayOnline::Selected();
	const auto aUsing = mApp->GetString("RELAY_ONLINE_SERVER_IN_USE", "In use");

	// Recessed dark beveled container for server list.
	const Rect aListBox(aLeft - 4, aTop - 4, aWidth + 8, ServerRowCount * RowSpacing + 4);
	BattleHud::DrawBeveledRect(g, aListBox.mX, aListBox.mY, aListBox.mWidth, aListBox.mHeight, 2, Color(24, 18, 14, 190));
	BattleHud::DrawBeveledOutline(g, aListBox.mX, aListBox.mY, aListBox.mWidth, aListBox.mHeight, 2, Color(165, 140, 115, 95));

	for (int i = 0; i < ServerRowCount && mFirstServer + i < static_cast<int>(mServers.size()); ++i)
	{
		const auto& anEntry = mServers[mFirstServer + i];
		const auto& aRow = *mServerRows[i];
		const bool isFocused = mFirstServer + i == mFocusedServer;
		const bool isSelected = anEntry.server.address == aSelected.address &&
			anEntry.server.IsOfficial() == aSelected.IsOfficial();
		BattleHud::DrawBeveledRect(g, aRow.mX, aRow.mY, aRow.mWidth, aRow.mHeight, 2,
			isFocused || aRow.mIsOver ? Color(68, 62, 38, 225) : Color(40, 30, 22, 200));
		if (isFocused)
			BattleHud::DrawBeveledOutline(g, aRow.mX, aRow.mY, aRow.mWidth, aRow.mHeight, 2, BattleHud::COLOR_BOSS_TICK);

		int aRightUsed = 10;
		if (isSelected)
		{
			const int aBadgeW = FONT_BRIANNETOD12->StringWidth(aUsing) + 12;
			const int aBadgeX = aRow.mX + aRow.mWidth - aBadgeW - 8;
			const int aBadgeY = aRow.mY + 4;
			BattleHud::DrawBeveledRect(g, aBadgeX, aBadgeY, aBadgeW, 16, 1, Color(24, 46, 26, 220));
			BattleHud::DrawBeveledOutline(g, aBadgeX, aBadgeY, aBadgeW, 16, 1, BattleHud::COLOR_PLANT_HP_HIGH);
			PvzpDrawString(g, aUsing, aBadgeX + aBadgeW / 2, aBadgeY + 12, FONT_BRIANNETOD12, BattleHud::COLOR_PLANT_HP_HIGH, DS_ALIGN_CENTER);
			aRightUsed = aBadgeW + 16;
		}
		if (isFocused && mHealthKnown && mHealth.error.empty())
		{
			const std::string aLatStr = std::format("{}ms", mHealth.latencyMs);
			const Color aLatCol = mHealth.latencyMs < 80 ? BattleHud::COLOR_PLANT_HP_HIGH
				: mHealth.latencyMs <= 180 ? BattleHud::COLOR_PLANT_HP_MID : BattleHud::COLOR_PLANT_HP_LOW;
			const int aLatW = FONT_BRIANNETOD12->StringWidth(aLatStr);
			PvzpDrawString(g, aLatStr, aRow.mX + aRow.mWidth - aRightUsed - 4, aRow.mY + 16, FONT_BRIANNETOD12, aLatCol, DS_ALIGN_RIGHT);
			aRightUsed += aLatW + 12;
		}
		_Font* aNameFont = RelaySlateUi::BodyFont();
		if (!aNameFont)
			aNameFont = FONT_DWARVENTODCRAFT15;
		const int aNameWidth = std::max(40, aWidth - aRightUsed - 12);
		const std::string aDisplayName = RelaySlateUi::TruncateUtf8(anEntry.name, aNameFont, aNameWidth);
		DrawLine(g, aDisplayName, aLeft + 9, aRow.mY + 16, aNameWidth, aNameFont, Parchment);
		DrawLine(g, anEntry.server.IsOfficial() ? anEntry.server.id : "", aLeft + 9, aRow.mY + 33, aWidth - 18, FONT_BRIANNETOD12, Gold);
	}
	const auto* aServer = FocusedServer();
	if (!aServer)
	{
		DrawLine(g, RelayServerError(*mApp, RelayOnline::DirectoryPending()
			? "FETCHING_OFFICIAL_LIST" : "OFFICIAL_LIST_UNAVAILABLE"),
			aLeft, aTop + 36, aWidth, FONT_BRIANNETOD12, Parchment);
		return;
	}

	std::string aState;
	Color aColor = Gold;
	if (mProbe)
		aState = mApp->GetString("RELAY_ONLINE_CHECKING_SERVER", "Checking server...");
	else if (mHealthKnown && mHealth.error.empty())
	{
		const auto aVersion = mHealth.protocolVersion;
		const auto aLatency = mHealth.latencyMs;
		const auto aPassword = mHealth.requiresPassword
			? mApp->GetString("RELAY_ONLINE_SERVER_PASSWORD_REQUIRED", "Server password required")
			: mApp->GetString("RELAY_ONLINE_NO_SERVER_PASSWORD", "No server password");
		const bool anIncompatible = aVersion != RelayOnline::ProtocolVersion();
		aState = std::vformat(anIncompatible
			? mApp->GetString("RELAY_ONLINE_HEALTH_INCOMPATIBLE", "Online  |  {} ms  |  v{} incompatible  |  {}")
			: mApp->GetString("RELAY_ONLINE_HEALTH", "Online  |  {} ms  |  v{}  |  {}"),
			std::make_format_args(aLatency, aVersion, aPassword));
		aColor = anIncompatible ? Warning : Moss;
	}
	else if (mHealthKnown)
	{
		if (mHealth.error == "UNAVAILABLE" || mHealth.error == "CONNECT")
			aState = mApp->GetString("RELAY_ONLINE_HEALTH_OFFLINE", "Offline or unreachable");
		else
			aState = RelayServerError(*mApp, mHealth.error);
		aColor = Warning;
	}
	DrawLine(g, aState, aLeft, aTop + 195, aWidth, FONT_BRIANNETOD12, aColor);
	if (RelayUsesPlaintext(aServer->server.WebSocketBase()) && !PasswordFor(*aServer).empty())
		DrawLine(g, mApp->GetString("RELAY_ONLINE_PLAINTEXT_SERVER_PASSWORD", "Your server password will be sent unencrypted."),
			aLeft, aTop + 213, aWidth, FONT_BRIANNETOD12, Warning);
}

void RelayServerDialog::DrawForm(Graphics* g)
{
	const int aLeft = GetLeft() + 12;
	const int aTop = GetTop();
	const int aWidth = GetWidth() - 24;
	const auto aText = [&](const std::string& theLine, int theY)
	{
		DrawLine(g, theLine, aLeft, aTop + theY, aWidth, FONT_BRIANNETOD16, Parchment);
	};
	const auto aFieldLabel = [&](Field theField, const std::string& theLabel)
	{
		const auto& aField = mFields[theField];
		DrawLine(g, theLabel, aLeft, aField->mY - 6, aWidth, FONT_DWARVENTODCRAFT15, Gold);
		DrawEditBox(g, aField.get());
	};
	if (mPage == Page::Edit)
	{
		aFieldLabel(Name, mApp->GetString("RELAY_ONLINE_SERVER_NAME", "Server name"));
		aFieldLabel(Address, mApp->GetString("RELAY_ONLINE_SERVER_ADDRESS", "Server address"));
		aFieldLabel(Password, mApp->GetString("RELAY_ONLINE_SERVER_PASSWORD", "Server password (optional)"));
		aText(mApp->GetString("RELAY_ONLINE_HTTPS_DEFAULT", "Addresses without a scheme use HTTPS."), 228);
	}
	else if (mPage == Page::Invitation)
	{
		aFieldLabel(Invitation, mApp->GetString("RELAY_ONLINE_INVITATION_TEXT", "Multiplayer invitation"));
		aText(mApp->GetString("RELAY_ONLINE_INVITE_REVIEW_HINT", "Review the destination server before joining."), 211);
	}
	else
	{
		aText(mApp->GetString("RELAY_ONLINE_SERVER_NAME", "Server name"), 13);
		_Font* aNameFont = RelaySlateUi::BodyFont();
		if (!aNameFont)
			aNameFont = FONT_BRIANNETOD12;
		const auto aWrappedLines = RelaySlateUi::WrapUtf8Lines(mInvitedServer.Label(), aNameFont, aWidth, 4);
		for (int i = 0; i < static_cast<int>(aWrappedLines.size()); ++i)
			DrawLine(g, aWrappedLines[i], aLeft, aTop + 32 + 15 * i, aWidth, aNameFont, Parchment);
		aText(std::vformat(mApp->GetString("RELAY_ONLINE_INVITE_ROOM", "Room {}"), std::make_format_args(mInviteRoom)), 102);
		aText(mApp->GetString("RELAY_ONLINE_INVITE_ROOM_PASSWORD_NEXT", "Enter the room password on the next screen."), 123);
		aFieldLabel(Password, mApp->GetString("RELAY_ONLINE_SERVER_PASSWORD", "Server password (optional)"));
	}

	std::string anAddress, anError;
	const bool aPlaintext = mPage == Page::Review ? RelayUsesPlaintext(mInvitedServer.WebSocketBase())
		: mPage == Page::Edit && DraftAddress(anAddress, anError) && RelayUsesPlaintext(anAddress);
	if (aPlaintext)
	{
		const bool hasPassword = !mFields[Password]->mString.empty();
		DrawLine(g, hasPassword
			? mApp->GetString("RELAY_ONLINE_PLAINTEXT_SERVER_PASSWORD", "Your server password will be sent unencrypted.")
			: mApp->GetString("RELAY_ONLINE_PLAINTEXT_CONNECTION", "This server uses an unencrypted connection."),
			aLeft, aTop + 248, aWidth, FONT_BRIANNETOD12, Warning);
	}
}

const RelayOnline::SavedServer* RelayServerDialog::FocusedServer() const
{
	return mFocusedServer < 0 ? nullptr : &mServers[mFocusedServer];
}

std::string RelayServerDialog::PasswordFor(const RelayOnline::SavedServer& theEntry) const
{
	const auto aSelected = RelayOnline::Selected();
	const auto& aListed = theEntry.server;
	return aSelected.address == aListed.address && aSelected.wsAddress == aListed.wsAddress &&
		aSelected.id == aListed.id ? aSelected.password : aListed.password;
}

void RelayServerDialog::ReloadServers(std::string_view theFocus)
{
	std::string anError;
	mDirectoryVersion = RelayOnline::DirectoryVersion();
	mServers.clear();
	if (!RelayOnline::Load(mServers, anError))
		SetError(anError);
	for (const auto& aNode : RelayOnline::OfficialServers())
		mServers.push_back({aNode.name, aNode});
	const auto anEntry = std::find_if(mServers.begin(), mServers.end(), [&](const auto& theServer)
	{
		return theServer.server.address == theFocus;
	});
	const int anIndex = mServers.empty() ? -1 : anEntry == mServers.end() ? 0 : static_cast<int>(anEntry - mServers.begin());
	FocusServer(anIndex);
}

void RelayServerDialog::FocusServer(int theIndex)
{
	if (theIndex < 0 || theIndex >= static_cast<int>(mServers.size()))
	{
		mFocusedServer = -1;
		mFirstServer = 0;
	}
	else
	{
		mFocusedServer = theIndex;
		mFirstServer = theIndex / ServerRowCount * ServerRowCount;
	}
	mConfirmRemove = false;
	if (mPage == Page::Servers)
		CheckServer(false);
	UpdateControls();
}

void RelayServerDialog::CheckServer(bool theRequestPermission)
{
	mProbe.reset();
	mHealthKnown = false;
	mWaitingPermission = false;
	const auto* aServer = FocusedServer();
	if (!aServer)
		return;
	auto aPermission = RelayOnline::EnsureLocalPermission(aServer->server, theRequestPermission);
	if (aPermission == RelayOnline::LocalPermission::Granted)
		mProbe = std::make_unique<RelayOnline::Probe>(aServer->server);
	else
	{
		mWaitingPermission = RelayOnline::IsLocalPermissionPending(aPermission);
		mHealth = {};
		mHealth.error = RelayOnline::LocalPermissionStatus(aPermission);
		mHealthKnown = true;
	}
}

void RelayServerDialog::ChangePage(Page thePage)
{
	mPage = thePage;
	mStatus.clear();
	mConfirmRemove = false;
	if (mWidgetManager)
		mWidgetManager->SetFocus(this);
	switch (mPage)
	{
	case Page::Servers:
		mDialogHeader = mApp->GetString("RELAY_ONLINE_SERVERS", "Servers");
		break;
	case Page::Edit:
		mDialogHeader = mOriginalAddress.empty() ? mApp->GetString("RELAY_ONLINE_ADD_SERVER", "Add Server")
			: mApp->GetString("RELAY_ONLINE_EDIT_SERVER_TITLE", "Edit Server");
		break;
	case Page::Invitation:
		mDialogHeader = mApp->GetString("RELAY_ONLINE_JOIN_INVITE", "Join by Invitation");
		break;
	case Page::Review:
		mDialogHeader = mApp->GetString("RELAY_ONLINE_INVITE_REVIEW", "Review Invitation");
		break;
	}
	UpdateControls();
	Resize(mX, mY, mWidth, mHeight);
}

void RelayServerDialog::EditServer(bool theExisting)
{
	const auto* anEntry = theExisting ? FocusedServer() : nullptr;
	if (anEntry && anEntry->server.IsOfficial())
		return;
	mOriginalAddress = anEntry ? anEntry->server.address : "";
	mPasswordAddress = mOriginalAddress;
	mPermissionAddress = anEntry && anEntry->server.allowInsecure ? anEntry->server.address : "";
	mRememberPassword = anEntry && !anEntry->server.password.empty();
	mFields[Name]->SetText(anEntry ? anEntry->name : "", true);
	mFields[Address]->SetText(mOriginalAddress, true);
	mFields[Password]->SetText(anEntry ? PasswordFor(*anEntry) : "", true);
	mProbe.reset();
	mWaitingPermission = false;
	ChangePage(Page::Edit);
}

void RelayServerDialog::DiscardPreviousPassword()
{
	if (mPasswordAddress.empty())
		return;
	std::string anAddress, anError;
	if (DraftAddress(anAddress, anError) && anAddress == mPasswordAddress)
		return;
	mFields[Password]->SetText("", true);
	mRememberPassword = false;
	mPasswordAddress.clear();
}

void RelayServerDialog::UpdateControls()
{
	const bool isList = mPage == Page::Servers;
	const bool isEditing = mPage == Page::Edit;
	const bool isInvite = mPage == Page::Invitation;
	const bool isReview = mPage == Page::Review;
	const auto* aServer = FocusedServer();
	Show(*mAddButton, isList);
	Show(*mEditButton, isList && aServer && !aServer->server.IsOfficial());
	Show(*mRemoveButton, isList && aServer && !aServer->server.IsOfficial());
	Show(*mCheckButton, isList);
	Show(*mPreviousButton, isList && mServers.size() > ServerRowCount);
	Show(*mNextButton, isList && mServers.size() > ServerRowCount);
	mPreviousButton->SetDisabled(mFirstServer == 0);
	mNextButton->SetDisabled(mFirstServer + ServerRowCount >= static_cast<int>(mServers.size()));
	for (int i = 0; i < ServerRowCount; ++i)
		Show(*mServerRows[i], isList && mFirstServer + i < static_cast<int>(mServers.size()));
	for (auto aField : {Name, Address})
		Show(*mFields[aField], isEditing);
	Show(*mFields[Password], isEditing || isReview);
	Show(*mFields[Invitation], isInvite);

	std::string anAddress, anError;
	if (Show(*mAllowButton, isEditing || isInvite))
	{
		const bool aValidAddress = DraftAddress(anAddress, anError);
		const bool isAllowed = aValidAddress && mPermissionAddress == anAddress;
		Label(*mAllowButton, isAllowed
			? mApp->GetString("RELAY_ONLINE_ALLOW_HTTP_ON", "Allow HTTP/WS: On")
			: mApp->GetString("RELAY_ONLINE_ALLOW_HTTP_OFF", "Allow HTTP/WS: Off"));
		mAllowButton->SetDisabled(!aValidAddress || !RelayUsesPlaintext(anAddress));
	}
	if (Show(*mRememberButton, isEditing || (isReview && mSaveInviteServer)))
		Label(*mRememberButton, mRememberPassword
			? mApp->GetString("RELAY_ONLINE_REMEMBER_PASSWORD_ON", "Remember password: On")
			: mApp->GetString("RELAY_ONLINE_REMEMBER_PASSWORD_OFF", "Remember password: Off"));
	if (Show(*mSaveInviteButton, isReview && !mInvitedServer.IsOfficial() && mOriginalAddress.empty()))
		Label(*mSaveInviteButton, mSaveInviteServer
			? mApp->GetString("RELAY_ONLINE_SAVE_INVITE_ON", "Save server: On")
			: mApp->GetString("RELAY_ONLINE_SAVE_INVITE_OFF", "Save server: Off"));
	Show(*mPasteButton, isInvite);

	Label(*mLawnYesButton, isList ? (mConfirmRemove
		? mApp->GetString("RELAY_ONLINE_REMOVE_SERVER", "Remove")
		: mApp->GetString("RELAY_ONLINE_USE_SERVER", "Use Server"))
		: isEditing ? mApp->GetString("RELAY_ONLINE_SAVE_USE", "Save & Use")
		: isInvite ? mApp->GetString("RELAY_ONLINE_REVIEW", "Review")
		: mApp->GetString("RELAY_ONLINE_CONTINUE", "Continue"));
	Show(*mLawnYesButton, !isList || aServer);
	Label(*mLawnNoButton, mConfirmRemove || isEditing || isReview
		? mApp->GetString("BUTTON_CANCEL", "Cancel") : mApp->GetString("RELAY_LOBBY_BACK", "Back"));
}

void RelayServerDialog::Update()
{
	LawnDialog::Update();
	if (mPage == Page::Servers && mDirectoryVersion != RelayOnline::DirectoryVersion())
	{
		const auto aFocus = FocusedServer() ? FocusedServer()->server.address : RelayOnline::Selected().address;
		ReloadServers(aFocus);
	}
	if (mPage == Page::Edit)
		DiscardPreviousPassword();
	if (mWaitingPermission && FocusedServer() && !RelayOnline::IsLocalPermissionPending(
		RelayOnline::EnsureLocalPermission(FocusedServer()->server, false)))
		CheckServer(false);
	if (mProbe && mProbe->Poll(mHealth))
	{
		mProbe.reset();
		mHealthKnown = true;
		mApp->CheckRelayVersionError(mHealth.protocolVersion && mHealth.protocolVersion != RelayOnline::ProtocolVersion()
			? "VERSION" : mHealth.error);
	}
	UpdateControls();
}

void RelayServerDialog::ButtonDepress(int theId)
{
	if (theId >= FirstServer && theId < FirstServer + ServerRowCount)
	{
		mStatus.clear();
		FocusServer(mFirstServer + theId - FirstServer);
		return;
	}
	switch (theId)
	{
	case Dialog::ID_YES:
		Submit();
		return;
	case Dialog::ID_NO:
		if (mConfirmRemove)
		{
			mConfirmRemove = false;
			mStatus.clear();
		}
		else if (mPage == Page::Edit)
		{
			ChangePage(Page::Servers);
			CheckServer(false);
		}
		else if (mPage == Page::Review)
		{
			mFields[Password]->SetText("", true);
			ChangePage(Page::Invitation);
		}
		else
		{
			mApp->KillDialog(DIALOG_RELAY);
			return;
		}
		break;
	case Add:
	case Edit:
		EditServer(theId == Edit);
		break;
	case Remove:
		if (!FocusedServer() || FocusedServer()->server.IsOfficial())
			break;
		mConfirmRemove = true;
		mStatus = mApp->GetString("RELAY_ONLINE_CONFIRM_REMOVE", "Remove this server from your list?");
		break;
	case Check:
		mLobby.RefreshOnlineServers();
		mStatus.clear();
		mConfirmRemove = false;
		CheckServer(true);
		break;
	case Previous:
	case Next:
		mStatus.clear();
		FocusServer(mFirstServer + (theId == Previous ? -ServerRowCount : ServerRowCount));
		break;
	case Allow:
	{
		std::string anAddress, anError;
		if (DraftAddress(anAddress, anError))
		{
			mPermissionAddress = mPermissionAddress == anAddress ? "" : anAddress;
			mStatus.clear();
		}
		else
			SetError(anError);
		break;
	}
	case Remember:
		mRememberPassword = !mRememberPassword;
		break;
	case SaveInvite:
		mSaveInviteServer = !mSaveInviteServer;
		break;
	case Paste:
		{
			const auto anInvitation = mApp->GetClipboard();
			if (anInvitation.size() > 2048)
				SetError("INVALID_INVITE");
			else
			{
				mFields[Invitation]->SetText(anInvitation, true);
				mStatus.clear();
			}
		}
		break;
	}
	UpdateControls();
}

void RelayServerDialog::KeyDown(KeyCode theKey)
{
	if (theKey == KEYCODE_ESCAPE)
		ButtonDepress(Dialog::ID_NO);
	else if (theKey == KEYCODE_RETURN)
		Submit();
	else if (theKey == KEYCODE_TAB && mWidgetManager)
	{
		const bool aReverse = mWidgetManager->mKeyDown[KEYCODE_SHIFT];
		int anIndex = aReverse ? FieldCount : -1;
		for (int i = 0; i < FieldCount; ++i)
			if (mFields[i].get() == mWidgetManager->mFocusWidget)
				anIndex = i;
		for (int i = 0; i < FieldCount; ++i)
		{
			anIndex = (anIndex + FieldCount + (aReverse ? -1 : 1)) % FieldCount;
			if (mFields[anIndex]->mVisible)
			{
				mWidgetManager->SetFocus(mFields[anIndex].get());
				return;
			}
		}
	}
	else if (mPage == Page::Servers && !mServers.empty() && (theKey == KEYCODE_UP || theKey == KEYCODE_DOWN))
	{
		mStatus.clear();
		FocusServer(std::clamp(mFocusedServer + (theKey == KEYCODE_UP ? -1 : 1), 0, static_cast<int>(mServers.size()) - 1));
	}
}

void RelayServerDialog::EditWidgetText(int, const std::string&)
{
	Submit();
}

void RelayServerDialog::Submit()
{
	switch (mPage)
	{
	case Page::Servers:
		if (mConfirmRemove)
			RemoveServer();
		else if (const auto* anEntry = FocusedServer())
		{
			auto aServer = anEntry->server;
			aServer.password = PasswordFor(*anEntry);
			mLobby.SelectOnlineServer(aServer);
			mApp->KillDialog(DIALOG_RELAY);
		}
		break;
	case Page::Edit:
		SaveServer();
		break;
	case Page::Invitation:
		ReviewInvitation();
		break;
	case Page::Review:
		JoinInvitation();
		break;
	}
}

void RelayServerDialog::SaveServer()
{
	DiscardPreviousPassword();
	RelayOnline::SavedServer anEntry;
	std::string anError;
	if (!DraftAddress(anEntry.server.address, anError))
	{
		SetError(anError);
		return;
	}
	anEntry.server.allowInsecure = anEntry.server.address == mPermissionAddress;
	if (!RelayOnline::Normalize(mFields[Address]->mString, anEntry.server.allowInsecure, anEntry.server.address, anError))
	{
		SetError(anError);
		return;
	}
	anEntry.name = mFields[Name]->mString;
	anEntry.server.name = anEntry.name;
	anEntry.server.password = mFields[Password]->mString;
	if (!RelayOnline::Save(mOriginalAddress, anEntry, mRememberPassword, anError))
	{
		SetError(anError);
		return;
	}
	mLobby.SelectOnlineServer(anEntry.server);
	mApp->KillDialog(DIALOG_RELAY);
}

void RelayServerDialog::ReviewInvitation()
{
	std::string anAddress, aRoom, anError;
	RelayOnline::Server anOfficial;
	if (RelayOnline::ParseOfficialInvite(mFields[Invitation]->mString, anOfficial, aRoom, anError))
	{
		if (!anError.empty())
		{
			SetError(anError);
			return;
		}
		mInvitedServer = std::move(anOfficial);
		mInviteRoom = std::move(aRoom);
		const auto aSelected = RelayOnline::Selected();
		mFields[Password]->SetText(aSelected.id == mInvitedServer.id &&
			aSelected.address == mInvitedServer.address && aSelected.wsAddress == mInvitedServer.wsAddress
			? aSelected.password : "", true);
		mSaveInviteServer = false;
		mRememberPassword = false;
		ChangePage(Page::Review);
		return;
	}
	if (!RelayOnline::ParseInvite(mFields[Invitation]->mString, true, anAddress, aRoom, anError))
	{
		SetError(anError);
		return;
	}
	const auto anEntry = std::find_if(mServers.begin(), mServers.end(), [&](const auto& theServer)
	{
		return !theServer.server.IsOfficial() && theServer.server.address == anAddress;
	});
	const bool isSaved = anEntry != mServers.end();
	const bool aPermit = mPermissionAddress == anAddress || (isSaved && anEntry->server.allowInsecure);
	if (!RelayOnline::ParseInvite(mFields[Invitation]->mString, aPermit, anAddress, aRoom, anError))
	{
		SetError(anError);
		return;
	}
	mInviteRoom = aRoom;
	mOriginalAddress = isSaved ? anAddress : "";
	const auto aPassword = isSaved ? PasswordFor(*anEntry) : std::string{};
	mInvitedServer = isSaved ? anEntry->server : RelayOnline::Server{anAddress, "", aPermit};
	if (mInvitedServer.name.empty())
		mInvitedServer.name = mApp->GetString("RELAY_ONLINE_CUSTOM_SERVER", "Custom server");
	mFields[Password]->SetText(aPassword, true);
	mSaveInviteServer = false;
	mRememberPassword = false;
	ChangePage(Page::Review);
}

void RelayServerDialog::JoinInvitation()
{
	mInvitedServer.password = mFields[Password]->mString;
	if (mSaveInviteServer)
	{
		std::string anError;
		RelayOnline::SavedServer anEntry{mInvitedServer.name, mInvitedServer};
		if (!RelayOnline::Save({}, anEntry, mRememberPassword, anError))
		{
			SetError(anError);
			return;
		}
	}
	mLobby.JoinInvitation(mInvitedServer, mInviteRoom);
}

void RelayServerDialog::RemoveServer()
{
	const auto* anEntry = FocusedServer();
	if (!anEntry || anEntry->server.IsOfficial())
		return;
	const auto anAddress = anEntry->server.address;
	std::string anError;
	if (!RelayOnline::Remove(anAddress, anError))
	{
		SetError(anError);
		return;
	}
	const auto aSelected = RelayOnline::Selected();
	if (aSelected.address == anAddress && !aSelected.IsOfficial())
		mLobby.SelectOnlineServer({});
	mStatus.clear();
	ReloadServers(RelayOnline::Selected().address);
}

bool RelayServerDialog::DraftAddress(std::string& theAddress, std::string& theError) const
{
	const bool isEditing = mPage == Page::Edit;
	const auto& anInput = mFields[isEditing ? Address : Invitation]->mString;
	if (mDraftPage != mPage || mDraftInput != anInput)
	{
		mDraftPage = mPage;
		mDraftInput = anInput;
		mDraftAddress.clear();
		if (isEditing)
			RelayOnline::Normalize(mDraftInput, true, mDraftAddress, mDraftError);
		else
		{
			std::string aRoom;
			RelayOnline::ParseInvite(mDraftInput, true, mDraftAddress, aRoom, mDraftError);
		}
	}
	theAddress = mDraftAddress;
	theError = mDraftError;
	return !mDraftAddress.empty();
}

void RelayServerDialog::SetError(std::string_view theError)
{
	mApp->CheckRelayVersionError(theError);
	mStatus = RelayServerError(*mApp, theError);
}
#endif
