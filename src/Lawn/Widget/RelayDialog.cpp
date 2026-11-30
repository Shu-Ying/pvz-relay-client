#include "RelayDialog.h"
#include "../LawnCommon.h"
#include "../System/PlayerInfo.h"
#include "../System/RelayClient.h"
#include "../../LawnApp.h"
#include "../../Resources.h"
#include "GameButton.h"
#include "RelayLobbyDialog.h"
#include "graphics/Font.h"
#include "graphics/Graphics.h"
#include "widget/WidgetManager.h"
#include <algorithm>
#include <charconv>
#include <format>
#include <utility>

namespace
{
constexpr int FieldHeight = 29;
constexpr int FieldSpacing = 41;
constexpr int CapacityButtonId = 1120;
constexpr int DifficultyButtonId = 1121;
constexpr int NetworkButtonId = 1122;
constexpr Color LabelColor(255, 235, 176);

std::string DialogTitle(LawnApp& theApp, RelayDialog::Mode theMode)
{
	switch (theMode)
	{
	case RelayDialog::Mode::Create:
		return theApp.GetString("RELAY_CREATE_ROOM", "Create Room");
	case RelayDialog::Mode::Settings:
		return theApp.GetString("RELAY_ROOM_SETTINGS", "Room Settings");
	case RelayDialog::Mode::Discovered:
		return theApp.GetString("RELAY_ROOM_JOIN", "Join Room");
	default:
		return theApp.GetString("RELAY_DIRECT_CONNECT", "Direct Connect");
	}
}

bool ParsePort(std::string_view theText, int& thePort)
{
	uint16_t aPort = 0;
	const auto aResult = std::from_chars(theText.data(), theText.data() + theText.size(), aPort);
	if (aResult.ec != std::errc{} || aResult.ptr != theText.data() + theText.size() || aPort == 0)
		return false;
	thePort = aPort;
	return true;
}
}

std::string RelayRoomError(LawnApp& theApp, std::string_view theError)
{
	if (theError == "FULL")
		return theApp.GetString("RELAY_ROOM_ERR_FULL", "The room is full.");
	if (theError == "STARTED")
		return theApp.GetString("RELAY_ROOM_ERR_STARTED", "The match has already started.");
	if (theError == "PASSWORD")
		return theApp.GetString("RELAY_ROOM_ERR_PASSWORD", "Incorrect room password.");
	if (theError == "KICKED")
		return theApp.GetString("RELAY_ROOM_ERR_KICKED", "The host removed you from the room.");
	if (theError == "CLOSED")
		return theApp.GetString("RELAY_ROOM_ERR_CLOSED", "The host closed the room.");
	if (theError == "VERSION")
		return theApp.GetString("RELAY_ROOM_ERR_VERSION", "The room uses an incompatible game version.");
	if (theError == "PORT")
		return theApp.GetString("RELAY_ROOM_ERR_PORT", "The port is in use or unavailable.");
	if (theError == "HOST_BUSY")
		return theApp.GetString("RELAY_ROOM_ERR_HOST_BUSY", "This computer already has a hosted room.");
	if (theError == "READY")
		return theApp.GetString("RELAY_ROOM_ERR_READY", "A player's ready status prevents this action.");
	if (theError == "SEAT")
		return theApp.GetString("RELAY_ROOM_ERR_SEAT", "That seat is no longer available.");
	if (theError == "CAPACITY")
		return theApp.GetString("RELAY_ROOM_ERR_CAPACITY", "Capacity must include every reserved seat.");
	if (theError == "NOT_HOST")
		return theApp.GetString("RELAY_ROOM_ERR_NOT_HOST", "Only the host can perform this action.");
	if (theError == "SWAP")
		return theApp.GetString("RELAY_ROOM_ERR_SWAP", "The seat swap is no longer available.");
	if (theError == "MATCH")
		return theApp.GetString("RELAY_ROOM_ERR_MATCH", "This match is no longer available.");
	if (theError == "SESSION")
		return theApp.GetString("RELAY_ROOM_ERR_SESSION", "This room session has expired.");
	if (theError == "NOT_FOUND")
		return theApp.GetString("RELAY_ROOM_ERR_NOT_FOUND", "That room is no longer available.");
	if (theError == "INVALID")
		return theApp.GetString("RELAY_ROOM_ERR_INVALID", "Those room settings are invalid.");
	if (theError == "LOAD_TIMEOUT")
		return theApp.GetString("RELAY_ROOM_ERR_LOAD_TIMEOUT", "Loading timed out. Everyone must ready up again.");
	if (theError == "MISSING")
		return theApp.GetString("RELAY_ROOM_ERR_MISSING", "The local room service could not start.");
	if (theError == "SIGNAL")
		return theApp.GetString("RELAY_SIGNAL_FAILED", "Signaling unavailable. Retry or choose a LAN room.");
	if (theError == "SIGNAL_BUSY")
		return theApp.GetString("RELAY_SIGNAL_BUSY", "The signaling service is busy. Try again shortly.");
	if (theError == "TURN_CONFIG")
		return theApp.GetString("RELAY_TURN_CONFIG", "Relay-only mode requires valid TURN settings.");
	if (theError == "WAN_TIMEOUT")
		return theApp.GetString("RELAY_WAN_TIMEOUT", "Could not connect to the online room. Try again.");
	if (theError == "TIMEOUT")
		return theApp.GetString("RELAY_TIMEOUT", "No reply. Check the server address and port.");
	if (theError == "DISCONNECTED")
		return theApp.GetString("RELAY_ROOM_ERR_DISCONNECTED", "The connection to the room was lost.");
	if (theError == "LEFT")
		return {};
	return theApp.GetString("RELAY_ROOM_ERR_COMMAND", "The room could not complete that action.");
}

std::string RelayDifficultyName(LawnApp& theApp, int theDifficulty)
{
	if (theDifficulty == 0)
		return theApp.GetString("RELAY_ROOM_EASY", "Easy");
	if (theDifficulty == 2)
		return theApp.GetString("RELAY_ROOM_HARD", "Hard");
	return theApp.GetString("RELAY_ROOM_NORMAL", "Normal");
}

RelayDialog::RelayDialog(LawnApp* theApp, Mode theMode, const RelayClient::RoomListing* theRoom)
	: LawnDialog(theApp, DIALOG_RELAY, true, DialogTitle(*theApp, theMode),
		"", "", Dialog::BUTTONS_OK_CANCEL), mMode(theMode)
{
	const auto aField = [this](Field theField, int theMaxChars, const std::string& theDefault)
	{
		mFields[theField] = CreateEditWidget(theField, this, this);
		mFields[theField]->mAutoCapFirstLetter = false;
		mFields[theField]->mMaxChars = theMaxChars;
		mFields[theField]->SetText(theDefault, true);
	};

	std::string aPassword;
	if (mMode == Mode::Direct)
	{
		aField(Address, 15, "127.0.0.1");
		aField(Port, 5, std::to_string(mPort));
	}
	else if (theRoom)
	{
		mRoomId = theRoom->id;
		mRoomName = theRoom->name;
		mAddress = theRoom->address;
		mPort = theRoom->port;
		mCrossNetwork = theRoom->crossNetwork;
	}

	const bool isConfiguration = mMode == Mode::Create || mMode == Mode::Settings;
	if (isConfiguration)
	{
		bool canEditPort = true;
		if (mMode == Mode::Settings && mApp->mRelay)
		{
			const auto& aRoom = mApp->mRelay->GetRoom();
			mCapacity = aRoom.capacity;
			mDifficulty = aRoom.difficulty;
			mPort = aRoom.port;
			mRoomName = aRoom.name;
			aPassword = aRoom.password;
			canEditPort = aRoom.members.size() == 1;
		}
		aField(Name, 48, mRoomName);
		if (canEditPort)
			aField(Port, 5, std::to_string(mPort));
		mCapacityButton = MakeButton(CapacityButtonId, this, "");
		mDifficultyButton = MakeButton(DifficultyButtonId, this, "");
		if (mMode == Mode::Create)
		{
			mCrossNetwork = true;
			mNetworkButton = MakeButton(NetworkButtonId, this, "");
		}
		SetChoiceLabels();
	}

	if (!theRoom || theRoom->locked)
		aField(Password, 32, aPassword);

	mLawnYesButton->SetLabel(mMode == Mode::Settings ? mApp->GetString("RELAY_ROOM_SAVE_SETTINGS", "Save Settings")
		: mMode == Mode::Create ? mApp->GetString("RELAY_CREATE_ROOM", "Create Room")
		: mMode == Mode::Discovered ? mApp->GetString("RELAY_ROOM_JOIN", "Join Room")
		: mApp->GetString("RELAY_CONNECT", "Connect"));
	CalcSize(450 - mHeaderFont->StringWidth(mDialogHeader), mNetworkButton ? 321 : isConfiguration ? 280 : 201);
}

RelayDialog::~RelayDialog() = default;

void RelayDialog::AddedToManager(WidgetManager* theManager)
{
	LawnDialog::AddedToManager(theManager);
	for (const auto& aField : mFields)
		if (aField)
			AddWidget(aField.get());
	if (mCapacityButton)
		AddWidget(mCapacityButton.get());
	if (mDifficultyButton)
		AddWidget(mDifficultyButton.get());
	if (mNetworkButton)
		AddWidget(mNetworkButton.get());
}

void RelayDialog::RemovedFromManager(WidgetManager* theManager)
{
	for (const auto& aField : mFields)
		if (aField)
			RemoveWidget(aField.get());
	if (mCapacityButton)
		RemoveWidget(mCapacityButton.get());
	if (mDifficultyButton)
		RemoveWidget(mDifficultyButton.get());
	if (mNetworkButton)
		RemoveWidget(mNetworkButton.get());
	LawnDialog::RemovedFromManager(theManager);
}

void RelayDialog::Resize(int theX, int theY, int theWidth, int theHeight)
{
	LawnDialog::Resize(theX, theY, theWidth, theHeight);
	const int aLeft = GetLeft() + 167;
	const int aWidth = GetWidth() - 189;
	const auto aPlace = [&](Field theField, int theRow)
	{
		if (mFields[theField])
			mFields[theField]->Resize(aLeft, GetTop() + theRow * FieldSpacing, aWidth, FieldHeight);
	};
	if (mCapacityButton)
	{
		aPlace(Name, 0);
		aPlace(Password, 1);
		const int aPortRow = mNetworkButton ? 3 : 2;
		aPlace(Port, aPortRow);
		if (mNetworkButton)
			mNetworkButton->Resize(aLeft, GetTop() + 2 * FieldSpacing, aWidth, IMAGE_BUTTON_LEFT->mHeight);
		mCapacityButton->Resize(aLeft, GetTop() + (aPortRow + 1) * FieldSpacing, aWidth, IMAGE_BUTTON_LEFT->mHeight);
		mDifficultyButton->Resize(aLeft, GetTop() + (aPortRow + 2) * FieldSpacing, aWidth, IMAGE_BUTTON_LEFT->mHeight);
	}
	else if (mMode == Mode::Direct)
	{
		aPlace(Address, 0);
		aPlace(Port, 1);
		aPlace(Password, 2);
	}
	else
		aPlace(Password, 2);
}

void RelayDialog::Draw(Graphics* g)
{
	LawnDialog::Draw(g);
	const std::array aLabels{
		mApp->GetString("RELAY_ADDRESS", "Server IPv4"),
		mApp->GetString("RELAY_PORT", "Port"),
		mApp->GetString("RELAY_ROOM_NAME", "Room name (optional)"),
		mMode == Mode::Discovered ? mApp->GetString("RELAY_ROOM_PASSWORD", "Room password")
			: mApp->GetString("RELAY_ROOM_PASSWORD_OPTIONAL", "Password (optional)"),
	};
	for (int i = 0; i < FieldCount; ++i)
	{
		const auto& aField = mFields[i];
		if (!aField)
			continue;
		PvzpDrawString(g, aLabels[i], GetLeft() + 9, aField->mY + 20, FONT_DWARVENTODCRAFT15, LabelColor, DS_ALIGN_LEFT);
		DrawEditBox(g, aField.get());
	}

	if (mCapacityButton)
	{
		const int aLeft = GetLeft() + 9;
		if (mNetworkButton)
			PvzpDrawString(g, mApp->GetString("RELAY_ROOM_NETWORK", "Room type"),
				aLeft, mNetworkButton->mY + 24, FONT_DWARVENTODCRAFT15, LabelColor, DS_ALIGN_LEFT);
		PvzpDrawString(g, mApp->GetString("RELAY_ROOM_CAPACITY", "Capacity"),
			aLeft, mCapacityButton->mY + 24, FONT_DWARVENTODCRAFT15, LabelColor, DS_ALIGN_LEFT);
		PvzpDrawString(g, mApp->GetString("RELAY_ROOM_DIFFICULTY", "Difficulty"),
			aLeft, mDifficultyButton->mY + 24, FONT_DWARVENTODCRAFT15, LabelColor, DS_ALIGN_LEFT);
		if (!mFields[Port])
		{
			PvzpDrawString(g, aLabels[Port], aLeft, GetTop() + 2 * FieldSpacing + 20,
				FONT_DWARVENTODCRAFT15, LabelColor, DS_ALIGN_LEFT);
			const auto aPortText = std::vformat(mApp->GetString("RELAY_ROOM_PORT_FIXED", "{} (players in room)"),
				std::make_format_args(mPort));
			PvzpDrawString(g, aPortText, mCapacityButton->mX, GetTop() + 2 * FieldSpacing + 20,
				FONT_DWARVENTODCRAFT15, LabelColor, DS_ALIGN_LEFT);
		}
	}
	else if (mMode == Mode::Discovered)
	{
		Graphics aText(*g);
		aText.ClipRect(GetLeft() + 9, GetTop(), GetWidth() - 18, 2 * FieldSpacing);
		aText.SetColor(LabelColor);
		aText.SetFont(FONT_DWARVENTODCRAFT18);
		const auto aDefaultName = mCrossNetwork ? mApp->GetString("RELAY_ROOM_WAN", "Online Room")
			: mApp->GetString("RELAY_ROOM_DEFAULT_NAME", "LAN Room");
		aText.DrawString(mRoomName.empty() ? aDefaultName : mRoomName,
			GetLeft() + 9, GetTop() + 24);
		aText.SetFont(FONT_BRIANNETOD16);
		aText.DrawString(mCrossNetwork ? aDefaultName : std::format("{}:{}", mAddress, mPort),
			GetLeft() + 9, GetTop() + 46);
	}

	if (!mStatus.empty())
		PvzpDrawString(g, mStatus, mWidth / 2, GetTop() + (mNetworkButton ? 6 : mCapacityButton ? 5 : 3) * FieldSpacing + 18,
			FONT_DWARVENTODCRAFT15, Color(255, 175, 146), DS_ALIGN_CENTER);
}

void RelayDialog::ButtonDepress(int theId)
{
	switch (theId)
	{
	case Dialog::ID_YES:
		Submit();
		break;
	case Dialog::ID_NO:
		if (mRegisteringRoom)
		{
			mApp->mRelay.reset();
			RelayClient::StopHostService();
		}
		mApp->KillDialog(DIALOG_RELAY);
		break;
	case CapacityButtonId:
		mCapacity = mCapacity == 4 ? 2 : mCapacity + 1;
		SetChoiceLabels();
		break;
	case DifficultyButtonId:
		mDifficulty = (mDifficulty + 1) % 3;
		SetChoiceLabels();
		break;
	case NetworkButtonId:
		mCrossNetwork = !mCrossNetwork;
		mStatus.clear();
		SetChoiceLabels();
		break;
	}
}

void RelayDialog::KeyDown(KeyCode theKey)
{
	if (theKey == KEYCODE_ESCAPE)
		ButtonDepress(Dialog::ID_NO);
	else if (theKey == KEYCODE_RETURN)
		Submit();
	else if (theKey == KEYCODE_TAB && mWidgetManager)
	{
		std::array<Widget*, FieldCount> aFocus{};
		size_t aCount = 0;
		for (const auto aField : {Address, Name, Password, Port})
			if (mFields[aField])
				aFocus[aCount++] = mFields[aField].get();
		if (mMode == Mode::Direct)
			std::swap(aFocus[1], aFocus[2]);
		if (aCount == 0)
		{
			mWidgetManager->SetFocus(this);
			return;
		}
		const auto aCurrent = std::find(aFocus.begin(), aFocus.begin() + aCount, mWidgetManager->mFocusWidget);
		const auto aStep = mWidgetManager->mKeyDown[KEYCODE_SHIFT] ? aCount - 1 : 1;
		const auto anIndex = aCurrent == aFocus.begin() + aCount ? 0 : (aCurrent - aFocus.begin() + aStep) % aCount;
		mWidgetManager->SetFocus(aFocus[anIndex]);
	}
}

void RelayDialog::EditWidgetText(int, const std::string&)
{
	Submit();
}

void RelayDialog::SetChoiceLabels()
{
	mCapacityButton->SetLabel(std::vformat(mApp->GetString("RELAY_ROOM_CAPACITY_VALUE", "{} players"),
		std::make_format_args(mCapacity)));
	mDifficultyButton->SetLabel(RelayDifficultyName(*mApp, mDifficulty));
	if (mNetworkButton)
		mNetworkButton->SetLabel(mCrossNetwork ? mApp->GetString("RELAY_ROOM_WAN", "Online Room")
			: mApp->GetString("RELAY_ROOM_DEFAULT_NAME", "LAN Room"));
	MarkDirty();
}

void RelayDialog::RegistrationFailed(std::string theError)
{
	mRegisteringRoom = false;
	mLawnYesButton->SetDisabled(false);
	mNetworkButton->SetDisabled(false);
	ShowError(std::move(theError));
}

void RelayDialog::ShowError(std::string theText, Field theField)
{
	mStatus = std::move(theText);
	if (theField < FieldCount && mFields[theField] && mWidgetManager)
		mWidgetManager->SetFocus(mFields[theField].get());
	MarkDirty();
}

void RelayDialog::Submit()
{
	if (mRegisteringRoom)
		return;
	int aPort = mPort;
	if (mFields[Port] && !ParsePort(mFields[Port]->mString, aPort))
	{
		ShowError(mApp->GetString("RELAY_PORT_INVALID", "Enter a port from 1 to 65535."), Port);
		return;
	}
	const std::string aPassword = mFields[Password] ? mFields[Password]->mString : "";
	RelayClient::RoomSettings aSettings;
	aSettings.port = aPort;
	aSettings.capacity = mCapacity;
	aSettings.difficulty = mDifficulty;
	aSettings.name = mFields[Name] ? mFields[Name]->mString : "";
	aSettings.password = aPassword;
	aSettings.crossNetwork = mCrossNetwork;
	if (mMode == Mode::Settings)
	{
		if (!mApp->mRelay || !mApp->mRelay->IsRoomConnected())
		{
			ShowError(mApp->GetString("RELAY_MATCH_PICK_RECONNECT", "Reconnecting to the room..."));
			return;
		}
		const auto& aRoom = mApp->mRelay->GetRoom();
		if (aSettings.port != aRoom.port && aRoom.members.size() != 1)
		{
			ShowError(mApp->GetString("RELAY_ROOM_PORT_ALONE", "Change the port when you are alone in the room."), Port);
			return;
		}
		mApp->mRelay->ChangeRoomSettings(aSettings);
		mApp->KillDialog(DIALOG_RELAY);
		return;
	}
	if (mApp->mRelay)
		return;

	const bool isHost = mMode == Mode::Create;
	const std::string aNickname = mApp->mPlayerInfo ? mApp->mPlayerInfo->mName : "";
	std::string anAddress = mMode == Mode::Direct ? mFields[Address]->mString : mAddress;
	std::string aRoomId = mRoomId;
	if (isHost)
	{
		std::string anError;
		if (!RelayClient::CreateHosted(aSettings, aNickname, aRoomId, anError))
		{
			ShowError(RelayRoomError(*mApp, anError), anError == "PORT" ? Port : FieldCount);
			return;
		}
		anAddress = "127.0.0.1";
	}
	auto* aLobby = static_cast<RelayLobbyDialog*>(mApp->GetDialog(DIALOG_RELAY_LOBBY));
	const int anAvatar = aLobby ? aLobby->GetSelectedAvatar() : RelayPlayerAvatarIndex(*mApp);
	auto aConnection = RelayClient::ConnectRoom(anAddress, aPort, aRoomId, RelayClient::LocalIdentity(),
		anAvatar, aNickname, aPassword, isHost, mCrossNetwork);
	if (!aConnection)
	{
		if (isHost)
			RelayClient::StopHostService();
		ShowError(mMode == Mode::Direct ? mApp->GetString("RELAY_ADDRESS_INVALID", "Enter a valid IPv4 address.")
			: RelayRoomError(*mApp, "MISSING"), Address);
		return;
	}

	mApp->mRelayLobbyNotice.clear();
	mApp->mRelay = std::move(aConnection);
	if (aLobby)
		aLobby->BeginRoomConnection(isHost);
	if (isHost && mCrossNetwork)
	{
		mRegisteringRoom = true;
		mLawnYesButton->SetDisabled(true);
		mNetworkButton->SetDisabled(true);
		ShowError(mApp->GetString("RELAY_SIGNAL_REGISTERING", "Publishing the online room..."));
	}
	else
		mApp->KillDialog(DIALOG_RELAY);
}
