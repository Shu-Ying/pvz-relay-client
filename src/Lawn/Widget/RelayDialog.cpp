#include "RelayDialog.h"
#include "../LawnCommon.h"
#include "../System/PlayerInfo.h"
#include "../System/RelayClient.h"
#ifdef PVZ_RELAY_ONLINE
#include "RelayServerDialog.h"
#include "RelayCloudSaveDialog.h"
#include "../System/RelayOnlinePermission.h"
#endif
#include "../../LawnApp.h"
#include "../../Resources.h"
#include "GameButton.h"
#include "RelayLobbyDialog.h"
#include "../System/BattleHud.h"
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
constexpr Color LabelColor(255, 235, 176);

std::string DialogTitle(LawnApp& theApp, RelayDialog::Mode theMode)
{
	switch (theMode)
	{
	case RelayDialog::Mode::CreateLan:
	case RelayDialog::Mode::CreateOnline:
		return theApp.GetString("RELAY_CREATE_ROOM", "Create Room");
	case RelayDialog::Mode::Settings:
		return theApp.GetString("RELAY_ROOM_SETTINGS", "Room Settings");
	case RelayDialog::Mode::Discovered:
	case RelayDialog::Mode::Invitation:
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
	if (theError == "MAINTENANCE_DRAINING")
		return theApp.GetString("RELAY_ONLINE_MAINTENANCE_DRAINING", "Maintenance starts soon. New rooms are disabled.");
	if (theError == "MAINTENANCE")
		return theApp.GetString("RELAY_ONLINE_MAINTENANCE_OFFLINE", "Server maintenance in progress. Please reconnect later.");
	if (theError == "WATCH_FULL")
		return theApp.GetString("RELAY_ROOM_ERR_WATCH_FULL", "Both spectator seats are occupied.");
	if (theError == "WATCH_ROLE")
		return theApp.GetString("RELAY_ROOM_ERR_WATCH_ROLE", "This action is unavailable to spectators.");
#ifdef PVZ_RELAY_ONLINE
	if (theError == "SERVER_PASSWORD" || theError == "SERVER_BUSY" || theError == "SERVER_FULL" ||
		theError == "BUSY" || theError == "TLS" || theError == "UNAVAILABLE" || theError == "INVALID_RESPONSE" ||
		theError == "SERVER_RETIRED" || theError == "CONNECTION_REFUSED" || theError == "CONNECT" || theError == "INVALID_SERVER" || theError == "INSECURE" ||
		theError == "NO_SERVER" || theError == "CREATE_UNCERTAIN" || theError == "VERSION_OUTDATED")
		return RelayServerError(theApp, theError);
#endif
	if (theError == "COOP_INVITE")
		return theApp.GetString("RELAY_ROOM_ERR_COOP_INVITE", "That co-op invitation is no longer available.");
	if (theError == "COOP_PAIR")
		return theApp.GetString("RELAY_ROOM_ERR_COOP_PAIR", "That seat is unavailable for co-op.");
	if (theError == "COOP_ROLE")
		return theApp.GetString("RELAY_ROOM_ERR_COOP_ROLE", "Your partner controls this seat.");
	if (theError == "EXTENSIONS")
		return theApp.GetString("RELAY_ROOM_ERR_EXTENSIONS", "Install the same extra plants as the players and restart the game.");
	if (theError == "EXTENSIONS_MISSING")
		return theApp.GetString("RELAY_CLOUD_ERR_EXTENSIONS_MISSING", "Some players are missing required extra plants for this save.");
	if (theError == "CLOUD_SAVE_DISABLED")
		return theApp.GetString("RELAY_CLOUD_ERR_DISABLED", "Cloud save is not enabled on this server.");
	if (theError == "CLOUD_SAVE_INVALID_KEY")
		return theApp.GetString("RELAY_CLOUD_ERR_INVALID_KEY", "Invalid cloud save key. Please check and rebind.");
	if (theError == "CLOUD_SAVE_FORBIDDEN")
		return theApp.GetString("RELAY_CLOUD_ERR_FORBIDDEN", "This cloud save key has been banned or disabled.");
	if (theError == "CLOUD_SAVE_NOT_FOUND")
		return theApp.GetString("RELAY_CLOUD_ERR_NOT_FOUND", "Cloud save not found or has already expired.");
	if (theError == "CLOUD_SAVE_CONFLICT")
		return theApp.GetString("RELAY_CLOUD_ERR_CONFLICT", "Cloud save slot conflict. Please try again.");
	if (theError == "CLOUD_SAVE_RATE_LIMIT")
		return theApp.GetString("RELAY_CLOUD_ERR_RATE_LIMIT", "Too many cloud save requests. Please wait a moment.");
	if (theError == "CLOUD_SAVE_TIMEOUT")
		return theApp.GetString("RELAY_CLOUD_ERR_TIMEOUT", "Cloud save service timed out. Please try again.");
	if (theError == "CLOUD_SAVE_UNAVAILABLE")
		return theApp.GetString("RELAY_CLOUD_ERR_UNAVAILABLE", "Cloud save service is temporarily unavailable.");
	if (theError == "INVALID_CHECKPOINT")
		return theApp.GetString("RELAY_CLOUD_ERR_INVALID_CHECKPOINT", "Save cannot be loaded because the game version or config has changed.");
	if (theError == "RETRY_UNAVAILABLE")
		return theApp.GetString("RELAY_CLOUD_ERR_RETRY_UNAVAILABLE", "Cloud save retry is currently unavailable.");
	if (theError == "COOP_VERSION")
		return theApp.GetString("RELAY_ROOM_ERR_COOP_VERSION", "Co-op requires compatible client and room service versions.");
	if (theError == "COOP_DISABLED")
		return theApp.GetString("RELAY_ROOM_ERR_COOP_DISABLED", "Co-op is unavailable in this room.");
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
		return theApp.GetString("RELAY_ROOM_ERR_VERSION", "Client and server versions are incompatible. Please update.");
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
		return theApp.GetString("RELAY_ROOM_FAST", "Fast");
	if (theDifficulty == 2)
		return theApp.GetString("RELAY_ROOM_HARD", "Hard");
	if (theDifficulty == 3)
		return theApp.GetString("RELAY_ROOM_EXTREME", "Extreme");
	return theApp.GetString("RELAY_ROOM_NORMAL", "Normal");
}

RelayDialog::RelayDialog(LawnApp* theApp, Mode theMode, const RelayClient::RoomListing* theRoom, bool theWatch)
	: LawnDialog(theApp, DIALOG_RELAY, true, DialogTitle(*theApp, theMode),
		"", "", Dialog::BUTTONS_OK_CANCEL), mMode(theMode), mWatch(theWatch)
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

	const bool isCreating = mMode == Mode::CreateLan || mMode == Mode::CreateOnline;
	const bool isConfiguration = isCreating || mMode == Mode::Settings;
	mCrossNetwork = mCrossNetwork || mMode == Mode::CreateOnline;
	if (mMode == Mode::CreateOnline)
	{
#ifdef PVZ_RELAY_ONLINE
		mAddress = RelayOnline::Selected().address;
#endif
	}
	if (isConfiguration)
	{
		if (mMode == Mode::Settings && mApp->mRelay)
		{
			const auto& aRoom = mApp->mRelay->GetRoom();
			mCapacity = aRoom.capacity;
			mDifficulty = aRoom.difficulty;
			mPort = aRoom.port;
			mRoomName = aRoom.name;
			aPassword = aRoom.password;
#ifdef PVZ_RELAY_ONLINE
			mAddress = aRoom.serverAddress;
			mCrossNetwork = !mAddress.empty();
#endif
		}
		aField(Name, 48, mRoomName);
		mCapacityButton = MakeButton(CapacityButtonId, this, "");
		mDifficultyButton = MakeButton(DifficultyButtonId, this, "");
		if (mMode == Mode::CreateLan)
			aField(Port, 5, std::to_string(mPort));
		SetChoiceLabels();
	}

	if (!theRoom || theRoom->locked)
		aField(Password, 32, aPassword);

	mLawnYesButton->SetLabel(mMode == Mode::Settings ? mApp->GetString("RELAY_ROOM_SAVE_SETTINGS", "Save Settings")
		: isCreating ? mApp->GetString("RELAY_CREATE_ROOM", "Create Room")
		: mWatch ? mApp->GetString("RELAY_ROOM_WATCH_JOIN", "Spectate")
		: mMode == Mode::Discovered || mMode == Mode::Invitation ? mApp->GetString("RELAY_ROOM_JOIN", "Join Room")
		: mApp->GetString("RELAY_CONNECT", "Connect"));
	const int anExtraHeight = mMode == Mode::CreateLan ? 279 : isConfiguration ? 239 : 201;
#ifdef PVZ_RELAY_ONLINE
	if (mCrossNetwork)
	{
		const auto aServer = RelayOnline::Selected();
		mOnlineWebSocketBase = aServer.WebSocketBase();
	}
	if (mMode == Mode::CreateOnline)
	{
		if (auto* aLobby = static_cast<RelayLobbyDialog*>(mApp->GetDialog(DIALOG_RELAY_LOBBY)))
			mOnlineCloudSaveAvailable = aLobby->IsOnlineCloudSaveEnabled();
		if (mOnlineCloudSaveAvailable && RelayOnline::HasCloudSaveKey())
		{
			if (const auto& cached = RelayOnline::CachedCloudAuth(); cached && cached->valid)
				mCloudAuthResult = *cached;
			RefreshCloudSlots();
		}
	}
#endif
	const int aWarningHeight = UsesPlaintextRoomConnection() ? (HasPlaintextServerPassword() ? 42 : 23) : 0;
	const int aCloudHeight =
#ifdef PVZ_RELAY_ONLINE
		ShowCloudSaveControls() ? 104 : 0;
#else
		0;
#endif
	CalcSize(450 - mHeaderFont->StringWidth(mDialogHeader), anExtraHeight + aWarningHeight + aCloudHeight + (mMode == Mode::CreateOnline ? 26 : 0));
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
	LawnDialog::RemovedFromManager(theManager);
}

void RelayDialog::Resize(int theX, int theY, int theWidth, int theHeight)
{
	LawnDialog::Resize(theX, theY, theWidth, theHeight);
	const int aLabelWidth = mCrossNetwork && !mAddress.empty() ? 193 : 167;
	const int aLeft = GetLeft() + aLabelWidth;
	const int aWidth = GetWidth() - aLabelWidth - 22;
	const int aFieldsTop = GetTop() + (mMode == Mode::CreateOnline ? 26 : 0);
	const auto aPlace = [&](Field theField, int theRow)
	{
		if (mFields[theField])
			mFields[theField]->Resize(aLeft, aFieldsTop + theRow * FieldSpacing, aWidth, FieldHeight);
	};
	if (mCapacityButton)
	{
		aPlace(Name, 0);
		aPlace(Password, 1);
		const int aChoiceRow = 2 + HasVisiblePort();
		aPlace(Port, 2);
		mCapacityButton->Resize(aLeft, aFieldsTop + aChoiceRow * FieldSpacing, aWidth, IMAGE_BUTTON_LEFT->mHeight);
		mDifficultyButton->Resize(aLeft, aFieldsTop + (aChoiceRow + 1) * FieldSpacing, aWidth, IMAGE_BUTTON_LEFT->mHeight);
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
	{
		Graphics scrim(*g);
		scrim.SetColor(Color(0, 0, 0, 145));
		scrim.FillFullScreenRect();
	}
	LawnDialog::Draw(g);
	const int aLabelWidth = mCrossNetwork && !mAddress.empty() ? 193 : 167;
	const int aLabelRight = GetLeft() + aLabelWidth - 10;
	const std::array aLabels{
		mApp->GetString("RELAY_ADDRESS", "Server IPv4"),
		mApp->GetString("RELAY_PORT", "Port"),
		mApp->GetString("RELAY_ROOM_NAME", "Room name (optional)"),
		mMode == Mode::Discovered ? mApp->GetString("RELAY_ROOM_PASSWORD", "Room password")
			: mCrossNetwork ? mApp->GetString("RELAY_ONLINE_ROOM_PASSWORD_OPTIONAL", "Room password (optional)")
			: mApp->GetString("RELAY_ROOM_PASSWORD_OPTIONAL", "Password (optional)"),
	};
	for (int i = 0; i < FieldCount; ++i)
	{
		const auto& aField = mFields[i];
		if (!aField || !aField->mVisible)
			continue;
		PvzpDrawString(g, aLabels[i], aLabelRight, aField->mY + 20, FONT_DWARVENTODCRAFT15, LabelColor, DS_ALIGN_RIGHT);
		DrawEditBox(g, aField.get());
		if (mWidgetManager && mWidgetManager->mFocusWidget == aField.get())
		{
			BattleHud::DrawBeveledOutline(g, aField->mX - 2, aField->mY - 2, aField->mWidth + 4, aField->mHeight + 4, 1, BattleHud::COLOR_BOSS_TICK);
		}
		if (i == Name && aField->mString.empty())
		{
			Graphics phG(*g);
			phG.ClipRect(aField->mX + 6, aField->mY, aField->mWidth - 12, aField->mHeight);
			PvzpDrawString(&phG, mApp->GetString("RELAY_ROOM_NAME_PLACEHOLDER", "Leave blank for default name"),
				aField->mX + 8, aField->mY + 20, FONT_BRIANNETOD12, Color(155, 145, 130, 180), DS_ALIGN_LEFT);
		}
	}

	if (mCapacityButton)
	{
		const int aLeft = GetLeft() + 9;
		if (mMode == Mode::CreateOnline)
		{
			Graphics aText(*g);
			aText.ClipRect(aLeft, GetTop() - 6, GetWidth() - 18, 23);
			aText.SetFont(FONT_BRIANNETOD16);
			aText.SetColor(LabelColor);
#ifdef PVZ_RELAY_ONLINE
			const auto aServer = RelayOnline::Selected();
			aText.DrawString(std::string(aServer.Label()), aLeft, GetTop() + 12);
#endif
		}
		PvzpDrawString(g, mApp->GetString("RELAY_ROOM_CAPACITY", "Capacity"),
			aLabelRight, mCapacityButton->mY + 24, FONT_DWARVENTODCRAFT15, LabelColor, DS_ALIGN_RIGHT);
		PvzpDrawString(g, mApp->GetString("RELAY_ROOM_DIFFICULTY", "Difficulty"),
			aLabelRight, mDifficultyButton->mY + 24, FONT_DWARVENTODCRAFT15, LabelColor, DS_ALIGN_RIGHT);
	}
	else if (mMode == Mode::Discovered || mMode == Mode::Invitation)
	{
		Graphics aText(*g);
		aText.ClipRect(GetLeft() + 9, GetTop(), GetWidth() - 18, 2 * FieldSpacing);
		aText.SetColor(LabelColor);
		aText.SetFont(FONT_DWARVENTODCRAFT18);
		const auto aDefaultName = mCrossNetwork ? mApp->GetString("RELAY_ROOM_WAN", "Online Room")
			: mApp->GetString("RELAY_ROOM_DEFAULT_NAME", "LAN Room");
		const auto aTitle = mMode == Mode::Invitation ? std::vformat(mApp->GetString("RELAY_ONLINE_INVITE_ROOM", "Room {}"),
			std::make_format_args(mRoomId)) : mRoomName.empty() ? aDefaultName : mRoomName;
		aText.DrawString(aTitle,
			GetLeft() + 9, GetTop() + 24);
		aText.SetFont(FONT_BRIANNETOD16);
		auto aDestination = mCrossNetwork ? aDefaultName : std::format("{}:{}", mAddress, mPort);
#ifdef PVZ_RELAY_ONLINE
		const auto aServer = RelayOnline::Selected();
		if (mCrossNetwork && aServer.address == mAddress && !aServer.Label().empty())
			aDestination = aServer.Label();
#endif
		aText.DrawString(aDestination,
			GetLeft() + 9, GetTop() + 46);
	}

	int aStatusY = (mDifficultyButton
		? mDifficultyButton->mY + FieldSpacing : GetTop() + 3 * FieldSpacing) + 18;
#ifdef PVZ_RELAY_ONLINE
	if (ShowCloudSaveControls())
	{
		const int mx = mWidgetManager ? mWidgetManager->mLastMouseX - mX : -1;
		const int my = mWidgetManager ? mWidgetManager->mLastMouseY - mY : -1;
		const auto tog = CloudToggleRect();
		const Rect boxRect(tog.x, tog.y + 2, 16, 16);
		BattleHud::DrawBeveledRect(g, boxRect.mX, boxRect.mY, boxRect.mWidth, boxRect.mHeight, 1,
			mEnableCloudSave ? Color(78, 112, 42, 235) : Color(36, 28, 22, 215));
		BattleHud::DrawBeveledOutline(g, boxRect.mX, boxRect.mY, boxRect.mWidth, boxRect.mHeight, 1,
			tog.Contains(mx, my) ? BattleHud::COLOR_BOSS_TICK : Color(165, 140, 115, 130));
		if (mEnableCloudSave)
			PvzpDrawString(g, "v", boxRect.mX + 8, boxRect.mY + 13, FONT_BRIANNETOD12, Color::White, DS_ALIGN_CENTER);
		PvzpDrawString(g, mApp->GetString("RELAY_CLOUD_ENABLE_MATCH", "Enable Cloud Save for this match"),
			boxRect.mX + 22, tog.y + 15, FONT_BRIANNETOD12, LabelColor, DS_ALIGN_LEFT);

		if (mEnableCloudSave && RelayOnline::HasCloudSaveKey())
		{
			for (int i = 0; i < 3; ++i)
			{
				const int slotNum = i + 1;
				const auto r = CloudSlotRect(i);
				const bool selected = mSelectedCloudSlot == slotNum;
				const bool hovered = r.Contains(mx, my);
				BattleHud::DrawBeveledRect(g, r.x, r.y, r.w, r.h, 1,
					selected ? Color(88, 66, 30, 235) : hovered ? Color(62, 48, 32, 225) : Color(34, 26, 20, 210));
				BattleHud::DrawBeveledOutline(g, r.x, r.y, r.w, r.h, 1,
					selected || hovered ? BattleHud::COLOR_BOSS_TICK : Color(150, 128, 102, 110));
				const auto* existing = FindCloudSlot(slotNum);
				std::string label;
				if (!existing)
					label = std::vformat(mApp->GetString("RELAY_CLOUD_SLOT_EMPTY", "Slot {}: Empty"),
						std::make_format_args(slotNum));
				else
				{
					const std::string diff = RelayDifficultyName(*mApp, existing->summary.difficulty);
					label = std::vformat(mApp->GetString("RELAY_CLOUD_SLOT_OVERWRITE", "Slot {}: {} Stage {}/{} (overwrites after Stage 1)"),
						std::make_format_args(slotNum, diff, existing->summary.stageIndex, existing->summary.totalStages));
				}
				Graphics slotG(*g);
				slotG.ClipRect(r.x + 6, r.y, std::max(1, r.w - 12), r.h);
				PvzpDrawString(&slotG, label, r.x + 8, r.y + 16, FONT_BRIANNETOD12,
					selected ? Color::White : LabelColor, DS_ALIGN_LEFT);
			}
		}
		aStatusY = CloudSlotRect(2).Bottom() + 14;
	}
#endif
	if (HasPlaintextServerPassword())
	{
		PvzpDrawString(g, mApp->GetString("RELAY_ONLINE_PLAINTEXT_SERVER_PASSWORD", "Your server password will be sent unencrypted."),
			mWidth / 2, aStatusY, FONT_BRIANNETOD12, Color(255, 175, 146), DS_ALIGN_CENTER);
		aStatusY += 19;
	}
	if (HasPlaintextRoomPassword())
	{
		PvzpDrawString(g, mApp->GetString("RELAY_ONLINE_PLAINTEXT_ROOM_PASSWORD", "Your room password will be sent unencrypted."),
			mWidth / 2, aStatusY, FONT_BRIANNETOD12, Color(255, 175, 146), DS_ALIGN_CENTER);
		aStatusY += 19;
	}
	if (!mStatus.empty())
	{
		Graphics aStatus(*g);
		aStatus.SetFont(FONT_BRIANNETOD16);
		aStatus.SetColor(Color(255, 175, 146));
		aStatus.DrawStringWordWrapped(mStatus, GetLeft() + 12, aStatusY, GetWidth() - 24, 18, 0);
	}
}

void RelayDialog::Update()
{
	LawnDialog::Update();
	mLawnYesButton->SetDisabled(mRegisteringRoom || mWaitingPermission);
#ifdef PVZ_RELAY_ONLINE
	if (mCloudAuthQuery)
	{
		RelayCloudSave::AuthResult res;
		if (mCloudAuthQuery->Poll(res))
		{
			mCloudAuthQuery.reset();
			if (res.valid)
			{
				mCloudAuthResult = res;
				RelayOnline::SetCachedCloudAuth(res);
			}
			MarkDirty();
		}
	}
	if (mWaitingPermission)
	{
		const auto aPermission = RelayOnline::EnsureLocalPermission(RelayOnline::Selected(), false);
		if (RelayOnline::IsLocalPermissionPending(aPermission))
			return;
		mWaitingPermission = false;
		if (aPermission == RelayOnline::LocalPermission::Granted)
			Submit();
		else
			ShowError(RelayServerError(*mApp, "LOCAL_PERMISSION"));
	}
#endif
}

void RelayDialog::ButtonDepress(int theId)
{
	switch (theId)
	{
	case Dialog::ID_YES:
		Submit();
		break;
	case Dialog::ID_NO:
		if (mRegisteringRoom && mApp->mRelay)
		{
			if (auto* aLobby = static_cast<RelayLobbyDialog*>(mApp->GetDialog(DIALOG_RELAY_LOBBY)))
				aLobby->CancelRoomConnection();
			else
				mApp->LeaveRelayRoom();
		}
		mApp->KillDialog(DIALOG_RELAY);
		break;
	case CapacityButtonId:
		mCapacity = mCapacity == 4 ? 2 : mCapacity + 1;
		SetChoiceLabels();
		break;
	case DifficultyButtonId:
		mDifficulty = (mDifficulty + 1) % 4;
		SetChoiceLabels();
		break;
	}
}

void RelayDialog::MouseDown(int x, int y, int theClickCount)
{
	LawnDialog::MouseDown(x, y, theClickCount);
#ifdef PVZ_RELAY_ONLINE
	if (mRegisteringRoom || !ShowCloudSaveControls())
		return;
	if (CloudToggleRect().Contains(x, y))
	{
		if (!mEnableCloudSave)
		{
			if (!RelayOnline::HasCloudSaveKey())
			{
				OpenCloudKeyDialog();
				return;
			}
			mEnableCloudSave = true;
			RefreshCloudSlots();
		}
		else
		{
			mEnableCloudSave = false;
		}
		MarkDirty();
		return;
	}
	if (mEnableCloudSave && RelayOnline::HasCloudSaveKey())
	{
		for (int i = 0; i < 3; ++i)
		{
			if (CloudSlotRect(i).Contains(x, y))
			{
				mSelectedCloudSlot = i + 1;
				MarkDirty();
				return;
			}
		}
	}
#else
	(void)x; (void)y; (void)theClickCount;
#endif
}

#ifdef PVZ_RELAY_ONLINE
bool RelayDialog::ShowCloudSaveControls() const
{
	return mMode == Mode::CreateOnline && mOnlineCloudSaveAvailable;
}

RelayCloudSaveLayout::Box RelayDialog::CloudToggleRect()
{
	const int y = (mDifficultyButton ? mDifficultyButton->mY + FieldSpacing : GetTop() + 3 * FieldSpacing) + 4;
	return {GetLeft() + 14, y, GetWidth() - 28, 22};
}

RelayCloudSaveLayout::Box RelayDialog::CloudSlotRect(int theIndex)
{
	const auto tog = CloudToggleRect();
	return {GetLeft() + 14, tog.Bottom() + 4 + theIndex * 24, GetWidth() - 28, 22};
}

void RelayDialog::OpenCloudKeyDialog()
{
	auto* aLobby = static_cast<RelayLobbyDialog*>(mApp->GetDialog(DIALOG_RELAY_LOBBY));
	const bool profileSyncOn = aLobby && aLobby->IsOnlineProfileSyncEnabled();
	auto* dlg = new RelayCloudKeyDialog(mApp, [this, profileSyncOn]() {
		if (RelayOnline::HasCloudSaveKey())
		{
			mEnableCloudSave = true;
			if (const auto& cached = RelayOnline::CachedCloudAuth(); cached && cached->valid)
				mCloudAuthResult = *cached;
			else
				RefreshCloudSlots();
			if (profileSyncOn)
				mApp->ProfileSync().RequestSync(*mApp, RelayProfileSync::Trigger::AfterBind);
		}
		else
		{
			mEnableCloudSave = false;
			mCloudAuthResult.reset();
		}
		MarkDirty();
	}, profileSyncOn);
	mApp->CenterDialog(dlg, dlg->mWidth, dlg->mHeight);
	mApp->AddDialog(DIALOG_RELAY_CLOUD_SAVE, dlg);
	mWidgetManager->SetFocus(dlg);
}

void RelayDialog::RefreshCloudSlots()
{
	if (!RelayOnline::HasCloudSaveKey())
		return;
	const auto server = RelayOnline::Selected();
	if (server.address.empty())
		return;
	mCloudAuthQuery = std::make_unique<RelayOnline::CloudAuthQuery>(server, RelayOnline::CloudSaveKey());
}

const RelayCloudSave::SlotInfo* RelayDialog::FindCloudSlot(int theSlotIndex) const
{
	if (!mCloudAuthResult)
		return nullptr;
	for (const auto& s : mCloudAuthResult->slots)
		if (s.slotIndex == theSlotIndex)
			return &s;
	return nullptr;
}
#endif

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
			if (mFields[aField] && mFields[aField]->mVisible)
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
	MarkDirty();
}

void RelayDialog::RegistrationFailed(std::string theError)
{
	mRegisteringRoom = false;
	mLawnYesButton->SetDisabled(false);
	ShowError(std::move(theError));
}

void RelayDialog::ShowError(std::string theText, Field theField)
{
	mStatus = std::move(theText);
	if (theField < FieldCount && mFields[theField] && mFields[theField]->mVisible && mWidgetManager)
		mWidgetManager->SetFocus(mFields[theField].get());
	MarkDirty();
}

bool RelayDialog::HasVisiblePort() const
{
	return mFields[Port] && mFields[Port]->mVisible;
}

bool RelayDialog::UsesPlaintextRoomConnection() const
{
#ifdef PVZ_RELAY_ONLINE
	const auto aServer = RelayOnline::Selected();
	return mCrossNetwork && aServer.address == mAddress && RelayUsesPlaintext(aServer.WebSocketBase());
#else
	return false;
#endif
}

bool RelayDialog::HasPlaintextRoomPassword() const
{
	return UsesPlaintextRoomConnection() && mFields[Password] && !mFields[Password]->mString.empty();
}

bool RelayDialog::HasPlaintextServerPassword() const
{
#ifdef PVZ_RELAY_ONLINE
	if (mMode != Mode::Settings && UsesPlaintextRoomConnection())
	{
		const auto aServer = RelayOnline::Selected();
		return aServer.address == mAddress && !aServer.password.empty();
	}
#endif
	return false;
}

void RelayDialog::Submit()
{
	if (mRegisteringRoom || mWaitingPermission)
		return;
	int aPort = mPort;
	if (HasVisiblePort() && !ParsePort(mFields[Port]->mString, aPort))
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
	if (mMode == Mode::Settings)
	{
		if (!mApp->mRelay || !mApp->mRelay->IsRoomConnected())
		{
			ShowError(mApp->GetString("RELAY_MATCH_PICK_RECONNECT", "Reconnecting to the room..."));
			return;
		}
		const auto& aRoom = mApp->mRelay->GetRoom();
		aSettings.port = aRoom.port;
		mApp->mRelay->ChangeRoomSettings(aSettings);
		mApp->KillDialog(DIALOG_RELAY);
		return;
	}
	if (mApp->mRelay)
		return;

	const bool isLocalHost = mMode == Mode::CreateLan;
	const bool isOnlineCreate = mMode == Mode::CreateOnline;
	const bool isOnlineJoin = mCrossNetwork && !mAddress.empty();
	auto* aLobby = static_cast<RelayLobbyDialog*>(mApp->GetDialog(DIALOG_RELAY_LOBBY));
#ifdef PVZ_RELAY_ONLINE
	if (isOnlineCreate || isOnlineJoin)
	{
		const auto aServer = RelayOnline::Selected();
		if (aServer.address != mAddress || aServer.WebSocketBase() != mOnlineWebSocketBase)
		{
			ShowError(RelayServerError(*mApp, "OFFICIAL_NODE_MISSING"));
			return;
		}
		if (aLobby)
		{
			const auto anError = aLobby->OnlineConnectionError(mAddress);
			if (!anError.empty() && !(mMode == Mode::Invitation && anError == "CHECKING_SERVER"))
			{
				ShowError(RelayServerError(*mApp, anError));
				return;
			}
		}
		const auto aPermission = RelayOnline::EnsureLocalPermission(aServer, true);
		if (aPermission != RelayOnline::LocalPermission::Granted)
		{
			mWaitingPermission = RelayOnline::IsLocalPermissionPending(aPermission);
			ShowError(RelayServerError(*mApp, RelayOnline::LocalPermissionStatus(aPermission)));
			return;
		}
	}
#endif
	const std::string aNickname = mApp->mPlayerInfo ? mApp->mPlayerInfo->mName : "";
	std::string anAddress = mMode == Mode::Direct ? mFields[Address]->mString : mAddress;
	std::string aRoomId = mRoomId;
	if (isLocalHost)
	{
		std::string anError;
		if (!RelayClient::CreateLan(aSettings, aRoomId, anError))
		{
			ShowError(RelayRoomError(*mApp, anError), anError == "PORT" ? Port : FieldCount);
			return;
		}
		anAddress = "127.0.0.1";
	}
	const int anAvatar = aLobby ? aLobby->GetSelectedAvatar() : RelayPlayerAvatarIndex(*mApp);
	const auto anIdentity = RelayClient::LocalIdentity();
	std::unique_ptr<RelayClient> aConnection;
#ifdef PVZ_RELAY_ONLINE
	if (isOnlineCreate)
	{
		RelayCloudSave::CreateOptions aCloud;
		aCloud.clientUid = RelayOnline::CloudClientUid();
		if (ShowCloudSaveControls() && mEnableCloudSave && RelayOnline::HasCloudSaveKey() &&
			mSelectedCloudSlot >= 1 && mSelectedCloudSlot <= 3)
		{
			aCloud.cloudSaveKey = RelayOnline::CloudSaveKey();
			aCloud.cloudSaveSlot = static_cast<std::uint8_t>(mSelectedCloudSlot);
		}
		aConnection = RelayClient::CreateOnline(aSettings, anIdentity, anAvatar, aNickname, aCloud);
	}
	else
#endif
		aConnection = RelayClient::ConnectRoom(anAddress, aPort, aRoomId, anIdentity,
			anAvatar, aNickname, aPassword, isLocalHost, mCrossNetwork, mWatch);
	if (!aConnection)
	{
		if (isLocalHost)
			RelayClient::StopHostService();
		ShowError(mMode == Mode::Direct ? mApp->GetString("RELAY_ADDRESS_INVALID", "Enter a valid IPv4 address.")
			: RelayRoomError(*mApp, isOnlineCreate || isOnlineJoin ? "CONNECT" : "MISSING"), Address);
		return;
	}

	mApp->mRelayLobbyNotice.clear();
	mApp->mRelay = std::move(aConnection);
	if (aLobby)
		aLobby->BeginRoomConnection(isLocalHost);
	if (isOnlineCreate || isOnlineJoin)
	{
		mRegisteringRoom = true;
		mLawnYesButton->SetDisabled(true);
		ShowError(mApp->GetString("RELAY_CONNECTING", "Connecting to server..."));
	}
	else
		mApp->KillDialog(DIALOG_RELAY);
}
