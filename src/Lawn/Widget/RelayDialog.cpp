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
constexpr int FieldHeight = 34;
constexpr int FieldSpacing = 44;
constexpr int ConfigContentWidth = 536;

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
		return theApp.GetString("RELAY_PASSWORD_DIALOG_TITLE", "Enter Room Password");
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
} // namespace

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
	if (theError == "SPECTATE_DISABLED")
		return theApp.GetString("RELAY_ROOM_ERR_SPECTATE_DISABLED", "Spectating is disabled in this room.");
	if (theError == "SAVE_LOCKED")
		return theApp.GetString("RELAY_ROOM_ERR_SAVE_LOCKED", "Capacity and difficulty are locked for cloud-save rooms.");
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
		return theApp.GetString("RELAY_ROOM_ERR_EXTENSIONS", "Install the matching extension pack and restart the game.");
	if (theError == "EXTENSIONS_MISSING")
		return theApp.GetString("RELAY_CLOUD_ERR_EXTENSIONS_MISSING", "Some players are missing extensions required by this save.");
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
		return theApp.GetString("RELAY_CLOUD_ERR_INVALID_CHECKPOINT", "Save data is damaged or incompatible with this game version or configuration.");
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
	if (theError == "VOTE_KICKED")
		return theApp.GetString("RELAY_ROOM_ERR_VOTE_KICKED", "You were removed from the match by teammate vote after disconnecting.");
	if (theError == "COOP_HOST_KICKED")
		return theApp.GetString("RELAY_ROOM_ERR_COOP_HOST_KICKED", "Your 1P partner was removed after disconnecting, so you left the match.");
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

std::string RelayGameModeName(LawnApp& theApp, RelayClient::GameMode theMode)
{
	return theMode == RelayClient::GameMode::Score
		? theApp.GetString("RELAY_MODE_SCORE", "Score Mode")
		: theApp.GetString("RELAY_MODE_RACE", "Race Mode");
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
		RelaySlateUi::StyleEditWidget(mFields[theField].get());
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
		mRoomHost = theRoom->host;
		mRoomOccupied = theRoom->occupied;
		mRoomCapacity = theRoom->capacity;
		mRoomDifficulty = theRoom->difficulty;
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
			mCapacity = std::clamp(aRoom.capacity, 1, 4);
			mDifficulty = std::clamp(aRoom.difficulty, 0, 3);
			mAllowSpectate = aRoom.allowSpectate;
			mGameMode = aRoom.gameMode;
			mCloudResumeLocked = aRoom.cloudRoomState.isResumedRoom;
			mPort = aRoom.port;
			mRoomName = aRoom.name;
			aPassword = aRoom.password;
#ifdef PVZ_RELAY_ONLINE
			mAddress = aRoom.serverAddress;
			mCrossNetwork = !mAddress.empty();
#endif
		}
		aField(Name, 48, mRoomName);
		if (mMode == Mode::CreateLan)
			aField(Port, 5, std::to_string(mPort));
	}

	if (!theRoom || theRoom->locked)
		aField(Password, 32, aPassword);

	mLawnYesButton->SetLabel(mMode == Mode::Settings ? mApp->GetString("RELAY_ROOM_SAVE_SETTINGS", "Save Settings")
		: isCreating ? mApp->GetString("RELAY_CREATE_ROOM", "Create Room")
		: mMode == Mode::Discovered ? (mWatch ? mApp->GetString("RELAY_PASSWORD_ENTER_WATCH", "Enter Spectate")
			: mApp->GetString("RELAY_PASSWORD_ENTER_ROOM", "Enter Room"))
		: mWatch ? mApp->GetString("RELAY_ROOM_WATCH_JOIN", "Spectate")
		: mMode == Mode::Invitation ? mApp->GetString("RELAY_ROOM_JOIN", "Join Room")
		: mApp->GetString("RELAY_CONNECT", "Connect"));
	mLawnYesButton->mBtnNoDraw = true;
	mLawnNoButton->mBtnNoDraw = true;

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
	EnableAutoViewportScale(true);
	RecalcDialogSize();
}

RelayDialog::~RelayDialog() = default;

bool RelayDialog::IsConfigMode() const
{
	return mMode == Mode::CreateLan || mMode == Mode::CreateOnline || mMode == Mode::Settings;
}

std::string RelayDialog::BuildStatusPillText(Sexy::_Font* theFont, int theMaxTextWidth) const
{
#ifdef PVZ_RELAY_ONLINE
	if (mMode == Mode::CreateOnline)
	{
		const auto server = RelayOnline::Selected();
		const std::string tmpl = mApp->GetString("RELAY_CREATE_SERVER_PILL", "Server: {}");
		const std::string emptyName;
		const int prefixW = theFont ? theFont->StringWidth(std::vformat(tmpl, std::make_format_args(emptyName))) : 0;
		const int maxNameW = std::max(40, theMaxTextWidth - prefixW);
		const std::string srvName = RelaySlateUi::TruncateUtf8(server.Label(), theFont, maxNameW);
		return std::vformat(tmpl, std::make_format_args(srvName));
	}
#endif
	(void)theFont;
	(void)theMaxTextWidth;
	return mApp->GetString("RELAY_CREATE_LAN_PILL", "LAN Multiplayer");
}

RelayDialog::FormLayout RelayDialog::ComputeCurrentFormLayout() const
{
	const int padX = RelaySlateUi::ScalePx(8, mUiScale);
	const int contentLeft = GetLeft() + padX;
	const int contentWidth = GetWidth() - padX * 2;
	const int contentTop = GetTop() - RelaySlateUi::ScalePx(2, mUiScale);
	return ComputeFormLayout(contentLeft, contentTop, contentWidth, mUiScale);
}

RelayDialog::FormLayout RelayDialog::ComputeFormLayout(int contentLeft, int contentTop, int contentWidth, float scale) const
{
	const auto s = [scale](int px) { return RelaySlateUi::ScalePx(px, scale); };
	Sexy::_Font* bodyFont = RelaySlateUi::BodyFont(scale);

	FormLayout out;
	int y = contentTop;

	// Status pill centered below title (auto-fitted to text width, max 320px scaled, clamped to contentWidth)
	if (mMode == Mode::CreateOnline || mMode == Mode::CreateLan)
	{
		const int maxPillW = std::min(contentWidth, s(320));
		constexpr int padW = 28; // 8px left + 6px dot + 4px gap + 8px right + 2px rounding slack
		const std::string pillText = BuildStatusPillText(bodyFont, std::max(40, maxPillW - padW));
		const int textW = bodyFont ? bodyFont->StringWidth(pillText) : 0;
		const int pillW = std::min(maxPillW, std::max(s(120), textW + padW));
		const int pillH = std::max(20, s(24));
		out.statusPill = {contentLeft + (contentWidth - pillW) / 2, y, pillW, pillH};
		y = out.statusPill.Bottom() + std::max(6, s(10));
	}
	else
	{
		y += s(4);
	}

	const int fieldH = std::max(26, s(FieldHeight));
	const int labelW = s(76);
	const int labelGap = std::max(4, s(6));
	const int rowGap = std::max(5, s(8));
	const int ctrlX = contentLeft + labelW;
	const int ctrlW = std::max(120, contentWidth - labelW);

	// Row 1: Room Name
	out.nameLabel = {contentLeft, y, labelW - labelGap, fieldH};
	out.nameInput = {ctrlX, y, ctrlW, fieldH};
	y += fieldH + rowGap;

	// Row 2: Room Password
	out.passwordLabel = {contentLeft, y, labelW - labelGap, fieldH};
	out.passwordInput = {ctrlX, y, ctrlW, fieldH};
	y += fieldH + rowGap;

	// Optional LAN Port row
	if (HasVisiblePort())
	{
		out.portLabel = {contentLeft, y, labelW - labelGap, fieldH};
		out.portInput = {ctrlX, y, std::min(s(160), ctrlW), fieldH};
		y += fieldH + rowGap;
	}

	// Mode Switcher row (Race Mode / Score Mode)
	out.modeLabel = {contentLeft, y, labelW - labelGap, fieldH};
	out.modeSwitcher = RelaySlateUi::ComputeArrowSwitcher({ctrlX, y, ctrlW, fieldH});
	y += fieldH + rowGap;

	// Row 3: Capacity + Difficulty side-by-side
	const int colGap = std::max(10, s(16));
	const int diffLabelW = s(44);
	const int pairTotalW = contentWidth - labelW - colGap - diffLabelW;
	const int capCtrlW = pairTotalW / 2;
	const int diffCtrlW = pairTotalW - capCtrlW;
	out.capacityLabel = {contentLeft, y, labelW - labelGap, fieldH};
	out.capacitySwitcher = RelaySlateUi::ComputeArrowSwitcher({ctrlX, y, capCtrlW, fieldH});
	const int diffLabelX = out.capacitySwitcher.frame.Right() + colGap;
	out.difficultyLabel = {diffLabelX, y, diffLabelW - std::max(3, s(4)), fieldH};
	out.difficultySwitcher = RelaySlateUi::ComputeArrowSwitcher({diffLabelX + diffLabelW, y, diffCtrlW, fieldH});
	y += fieldH;

	if (mMode == Mode::Settings && mCloudResumeLocked)
	{
		const int lockGap = std::max(4, s(6));
		const int lockH = std::max(15, s(18));
		y += lockGap;
		out.lockNotice = {ctrlX, y, ctrlW, lockH};
		y += lockH;
	}
	y += rowGap;

	// Row 4: Spectate permission (tight spacing after measured "Allow Spectate" text)
	const int spectateRowH = std::max(24, s(30));
	const int checkSize = std::max(16, s(20));
	const int checkGap = std::max(6, s(8));
	out.spectateLabel = {contentLeft, y, labelW - labelGap, spectateRowH};
	out.spectateCheckVisual = {ctrlX, y + (spectateRowH - checkSize) / 2, checkSize, checkSize};
	const int allowTextW = bodyFont ? bodyFont->StringWidth(
		mApp->GetString("RELAY_SPECTATE_ALLOW", "Allow Spectate")) : 0;
	out.spectateCheckHit = {ctrlX, y, checkSize + checkGap + allowTextW, spectateRowH};
	out.spectateHint = {out.spectateCheckHit.Right() + checkGap, y,
		std::max(0, contentLeft + contentWidth - (out.spectateCheckHit.Right() + checkGap)), spectateRowH};
	y += spectateRowH;

#ifdef PVZ_RELAY_ONLINE
	if (HasCloudSaveSection())
	{
		y += std::max(6, s(10));
		if (HasCloudSaveBound())
		{
			// State A: Secondary panel with toggle row + 3 horizontal cards
			const int pad = std::max(6, s(10));
			const int headerH = std::max(20, s(24));
			const int headerGap = std::max(5, s(8));
			const int cardH = std::max(66, s(82));
			const int cardGap = std::max(6, s(10));
			const int panelH = pad + headerH + headerGap + cardH + pad;
			out.cloudPanel = {contentLeft, y, contentWidth, panelH};
			const int innerX = out.cloudPanel.x + pad;
			const int innerW = out.cloudPanel.w - pad * 2;
			const int headerY = out.cloudPanel.y + pad;
			const int cloudLabelW = bodyFont ? bodyFont->StringWidth(
				mApp->GetString("RELAY_CLOUD_ENABLE_MATCH", "Enable Cloud Save")) : s(110);
			const int toggleW = std::min(innerW / 2, checkSize + checkGap + cloudLabelW);
			const int hitPadY = std::max(2, s(3));
			out.cloudCheckVisual = {innerX, headerY + (headerH - checkSize) / 2, checkSize, checkSize};
			out.cloudCheckHit = {innerX, headerY - hitPadY, toggleW, headerH + hitPadY * 2};
			const int hintGap = std::max(12, s(12)); // strictly >= 12px clearance from toggle label
			const int hintX = out.cloudCheckHit.Right() + hintGap;
			out.cloudHint = {hintX, headerY,
				std::max(0, innerX + innerW - hintX), headerH};
			const int cardsY = headerY + headerH + headerGap;
			const int cardW = (innerW - cardGap * 2) / 3;
			for (int i = 0; i < 3; ++i)
			{
				const int cx = innerX + i * (cardW + cardGap);
				const int cw = (i == 2) ? (innerX + innerW - cx) : cardW;
				out.cloudSlotCards[i] = {cx, cardsY, cw, cardH};
			}
			y = out.cloudPanel.Bottom();
		}
		else
		{
			// State B: Compact unbound banner
			const int bannerH = std::max(38, s(46));
			out.cloudPanel = {contentLeft, y, contentWidth, bannerH};
			const int bindW = std::max(64, s(76));
			const int bindH = std::max(24, s(30));
			const int bindPad = std::max(8, s(12));
			out.cloudBindButton = {out.cloudPanel.Right() - bindPad - bindW,
				out.cloudPanel.y + (out.cloudPanel.h - bindH) / 2, bindW, bindH};
			y = out.cloudPanel.Bottom();
		}
	}
#endif

	out.statusY = y + std::max(4, s(6));
	const int statusLineH = std::max(15, s(18));
	const int warningH = UsesPlaintextRoomConnection()
		? (HasPlaintextServerPassword() ? (statusLineH * 2 + 2) : (statusLineH + 2)) : 0;
	// Permanently reserve a single status/error row in config mode so status updates never resize the dialog.
	const int errH = std::max(18, s(20));
	out.totalHeight = (out.statusY - contentTop) + warningH + errH + std::max(4, s(6));
	return out;
}

void RelayDialog::RecalcDialogSize()
{
	if (IsConfigMode())
	{
		const auto layout = ComputeFormLayout(0, 0, ConfigContentWidth, 1.0f);
		const int extraW = std::max(0, ConfigContentWidth + 16 - mHeaderFont->StringWidth(mDialogHeader));
		CalcSize(extraW, layout.totalHeight + 28);
		CenterInSafeViewport();
		return;
	}
	if (mMode == Mode::Discovered)
	{
		const int contentW = 420;
		const int warningH = UsesPlaintextRoomConnection() ? (HasPlaintextServerPassword() ? 38 : 20) : 0;
		const int errH = mStatus.empty() ? 0 : 22;
		CalcSize(std::max(0, contentW - mHeaderFont->StringWidth(mDialogHeader)), 126 + warningH + errH);
		CenterInSafeViewport();
		return;
	}
	const int aWarningHeight = UsesPlaintextRoomConnection() ? (HasPlaintextServerPassword() ? 42 : 23) : 0;
	CalcSize(std::max(0, 460 - mHeaderFont->StringWidth(mDialogHeader)), 205 + aWarningHeight);
	CenterInSafeViewport();
}

void RelayDialog::AddedToManager(WidgetManager* theManager)
{
	LawnDialog::AddedToManager(theManager);
	for (const auto& aField : mFields)
		if (aField)
			AddWidget(aField.get());
}

void RelayDialog::RemovedFromManager(WidgetManager* theManager)
{
	for (const auto& aField : mFields)
		if (aField)
			RemoveWidget(aField.get());
	LawnDialog::RemovedFromManager(theManager);
	if (mApp)
	{
		if (auto* lobby = mApp->GetDialog(DIALOG_RELAY_LOBBY))
			lobby->SetVisible(true);
	}
}

void RelayDialog::Resize(int theX, int theY, int theWidth, int theHeight)
{
	LawnDialog::Resize(theX, theY, theWidth, theHeight);
	if (std::abs(mUiScale - mAppliedEditScale) > 0.001f)
	{
		mAppliedEditScale = mUiScale;
		for (const auto& aField : mFields)
			if (aField)
				RelaySlateUi::StyleEditWidget(aField.get(), mUiScale);
	}
	if (IsConfigMode())
	{
		const int padX = RelaySlateUi::ScalePx(8, mUiScale);
		const int contentLeft = GetLeft() + padX;
		const int contentWidth = GetWidth() - padX * 2;
		const auto layout = ComputeCurrentFormLayout();
		if (mFields[Name])
			RelaySlateUi::PositionEditWidget(mFields[Name].get(), layout.nameInput, mUiScale);
		if (mFields[Password])
			RelaySlateUi::PositionEditWidget(mFields[Password].get(), layout.passwordInput, mUiScale);
		if (mFields[Port])
			RelaySlateUi::PositionEditWidget(mFields[Port].get(), layout.portInput, mUiScale);
		if (mLawnYesButton && mLawnNoButton)
		{
			const int btnGap = std::max(10, RelaySlateUi::ScalePx(16, mUiScale));
			const int btnW = (contentWidth - btnGap) / 2;
			const int btnY = mLawnYesButton->mY;
			const int btnH = mLawnYesButton->mHeight;
			mLawnYesButton->Resize(contentLeft, btnY, btnW, btnH);
			mLawnNoButton->Resize(contentLeft + btnW + btnGap, btnY, contentWidth - btnW - btnGap, btnH);
		}
		return;
	}

	if (mMode == Mode::Discovered)
	{
		const int contentLeft = GetLeft() + 10;
		const int contentWidth = GetWidth() - 20;
		const RelaySlateUi::Box passBox{contentLeft, GetTop() + 62, contentWidth, FieldHeight};
		if (mFields[Password])
			RelaySlateUi::PositionEditWidget(mFields[Password].get(), passBox);
		if (mLawnYesButton && mLawnNoButton)
		{
			constexpr int btnGap = 14;
			const int btnW = (contentWidth - btnGap) / 2;
			mLawnYesButton->Resize(contentLeft, mLawnYesButton->mY, btnW, mLawnYesButton->mHeight);
			mLawnNoButton->Resize(contentLeft + btnW + btnGap, mLawnNoButton->mY, contentWidth - btnW - btnGap, mLawnNoButton->mHeight);
		}
		return;
	}

	const int aLabelWidth = 148;
	const int aLeft = GetLeft() + aLabelWidth;
	const int aWidth = GetWidth() - aLabelWidth - 16;
	const int aFieldsTop = GetTop();
	const auto aPlace = [&](Field theField, int theRow)
	{
		if (mFields[theField])
			RelaySlateUi::PositionEditWidget(mFields[theField].get(),
				{aLeft, aFieldsTop + theRow * FieldSpacing, aWidth, FieldHeight});
	};
	if (mMode == Mode::Direct)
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

	const int mx = mWidgetManager ? mWidgetManager->mLastMouseX - mX : -1;
	const int my = mWidgetManager ? mWidgetManager->mLastMouseY - mY : -1;
	auto isFocused = [&](Field f) {
		return mWidgetManager && mFields[f] && mWidgetManager->mFocusWidget == mFields[f].get();
	};

	if (IsConfigMode())
	{
		const auto s = [this](int px) { return RelaySlateUi::ScalePx(px, mUiScale); };
		Sexy::_Font* bodyFont = RelaySlateUi::BodyFont(mUiScale);
		Sexy::_Font* headingFont = RelaySlateUi::HeadingFont(mUiScale);
		Sexy::_Font* buttonFont = RelaySlateUi::ButtonFont(mUiScale);
		const int padX = s(8);
		const int contentLeft = GetLeft() + padX;
		const int contentWidth = GetWidth() - padX * 2;
		const auto layout = ComputeCurrentFormLayout();

		// Status pill (server name only for online; LAN label for LAN; no redundant mode prefix)
		if (!layout.statusPill.Empty())
		{
			const std::string pillText = BuildStatusPillText(bodyFont, std::max(40, layout.statusPill.w - 28));
			RelaySlateUi::DrawStatusPill(g, layout.statusPill, pillText, true, bodyFont);
		}

		// Row 1: Room Name
		RelaySlateUi::DrawTextClipped(g, mApp->GetString("RELAY_ROOM_NAME_SHORT", "Room Name"),
			bodyFont, RelaySlateUi::Colors::TextPrimary, layout.nameLabel, DS_ALIGN_LEFT);
		RelaySlateUi::DrawInputBox(g, layout.nameInput, mFields[Name].get(),
			mApp->GetString("RELAY_ROOM_NAME_PLACEHOLDER", "Leave blank for default name"), isFocused(Name),
			bodyFont, mUiScale);

		// Row 2: Room Password
		RelaySlateUi::DrawTextClipped(g, mApp->GetString("RELAY_ROOM_PASSWORD", "Password"),
			bodyFont, RelaySlateUi::Colors::TextPrimary, layout.passwordLabel, DS_ALIGN_LEFT);
		RelaySlateUi::DrawInputBox(g, layout.passwordInput, mFields[Password].get(),
			mApp->GetString("RELAY_ROOM_PASSWORD_PLACEHOLDER", "Optional, blank for public room"), isFocused(Password),
			bodyFont, mUiScale);

		// Optional LAN Port
		if (HasVisiblePort())
		{
			RelaySlateUi::DrawTextClipped(g, mApp->GetString("RELAY_PORT", "Port"),
				bodyFont, RelaySlateUi::Colors::TextPrimary, layout.portLabel, DS_ALIGN_LEFT);
			RelaySlateUi::DrawInputBox(g, layout.portInput, mFields[Port].get(), "27015", isFocused(Port),
				bodyFont, mUiScale);
		}

		// Mode Switcher (Race Mode / Score Mode)
		const bool modeEditable = (mMode == Mode::CreateLan || mMode == Mode::CreateOnline);
		RelaySlateUi::DrawTextClipped(g, mApp->GetString("RELAY_MODE_LABEL", "Mode"),
			bodyFont,
			modeEditable ? RelaySlateUi::Colors::TextPrimary : RelaySlateUi::Colors::DisabledText,
			layout.modeLabel, DS_ALIGN_LEFT);
		RelaySlateUi::DrawArrowSwitcher(g, layout.modeSwitcher, RelayGameModeName(*mApp, mGameMode),
			modeEditable, modeEditable,
			layout.modeSwitcher.leftBtn.Contains(mx, my),
			layout.modeSwitcher.rightBtn.Contains(mx, my),
			modeEditable, {}, {}, headingFont);

		// Row 3: Capacity & Difficulty switchers
		const bool capDiffEnabled = !(mMode == Mode::Settings && mCloudResumeLocked);
		const bool diffEnabled = capDiffEnabled && mGameMode != RelayClient::GameMode::Score;
		RelaySlateUi::DrawTextClipped(g, mApp->GetString("RELAY_ROOM_CAPACITY", "Max Players"),
			bodyFont,
			capDiffEnabled ? RelaySlateUi::Colors::TextPrimary : RelaySlateUi::Colors::DisabledText,
			layout.capacityLabel, DS_ALIGN_LEFT);
		const std::string capNum = std::to_string(mCapacity);
		const std::string capUnit = mApp->GetString("RELAY_ROOM_CAPACITY_UNIT_SHORT", "P");
		RelaySlateUi::DrawArrowSwitcher(g, layout.capacitySwitcher, capNum + " " + capUnit,
			mCapacity > 1, mCapacity < 4,
			layout.capacitySwitcher.leftBtn.Contains(mx, my),
			layout.capacitySwitcher.rightBtn.Contains(mx, my),
			capDiffEnabled, capNum, capUnit, headingFont);

		RelaySlateUi::DrawTextClipped(g, mApp->GetString("RELAY_ROOM_DIFFICULTY", "Difficulty"),
			bodyFont,
			diffEnabled ? RelaySlateUi::Colors::TextPrimary : RelaySlateUi::Colors::DisabledText,
			layout.difficultyLabel, DS_ALIGN_LEFT);
		const std::string diffText = mGameMode == RelayClient::GameMode::Score
			? mApp->GetString("RELAY_MODE_SCORE_DIFF_LOCKED", "Score Fixed")
			: RelayDifficultyName(*mApp, mDifficulty);
		RelaySlateUi::DrawArrowSwitcher(g, layout.difficultySwitcher, diffText,
			mDifficulty > 0, mDifficulty < 3,
			layout.difficultySwitcher.leftBtn.Contains(mx, my),
			layout.difficultySwitcher.rightBtn.Contains(mx, my),
			diffEnabled, {}, {}, headingFont);

		if (!layout.lockNotice.Empty())
		{
			RelaySlateUi::DrawTextClipped(g,
				mApp->GetString("RELAY_SETTINGS_CLOUD_LOCKED",
					"Cloud-save room locks players & difficulty; only name, password & spectate can change."),
				bodyFont, RelaySlateUi::Colors::TextSecondary, layout.lockNotice, DS_ALIGN_LEFT);
		}

		// Row 4: Spectate permission
		const int checkGap = std::max(6, s(8));
		RelaySlateUi::DrawTextClipped(g, mApp->GetString("RELAY_SPECTATE_LABEL", "Spectating"),
			bodyFont, RelaySlateUi::Colors::TextPrimary, layout.spectateLabel, DS_ALIGN_LEFT);
		const bool specHover = layout.spectateCheckHit.Contains(mx, my);
		RelaySlateUi::DrawVectorCheckbox(g, layout.spectateCheckVisual, mAllowSpectate, specHover, true);
		RelaySlateUi::DrawTextClipped(g, mApp->GetString("RELAY_SPECTATE_ALLOW", "Allow Spectate"),
			bodyFont,
			mAllowSpectate ? RelaySlateUi::Colors::TextPrimary : RelaySlateUi::Colors::TextSecondary,
			{layout.spectateCheckVisual.Right() + checkGap, layout.spectateCheckHit.y,
				std::max(1, layout.spectateCheckHit.Right() - (layout.spectateCheckVisual.Right() + checkGap)),
				layout.spectateCheckHit.h},
			DS_ALIGN_LEFT);
		if (!layout.spectateHint.Empty())
		{
			RelaySlateUi::DrawTextClipped(g,
				mApp->GetString("RELAY_SPECTATE_HINT", "(Hides observer seats & disables lobby spectate when off)"),
				bodyFont, RelaySlateUi::Colors::TextSecondary, layout.spectateHint, DS_ALIGN_LEFT);
		}

		// Cloud Save section (Race active states or Score in-place disabled state)
#ifdef PVZ_RELAY_ONLINE
		if (HasCloudSaveSection() && !layout.cloudPanel.Empty())
		{
			if (!ShowCloudSaveControls())
			{
				RelaySlateUi::DrawClosedBeveledBox(g, layout.cloudPanel, 2,
					RelaySlateUi::Colors::DisabledBg, RelaySlateUi::Colors::DisabledBorder, 1, true);
				const int disabledPad = std::max(8, s(12));
				RelaySlateUi::DrawTextClipped(g,
					mApp->GetString("RELAY_MODE_SCORE_CLOUD_DISABLED", "Cloud save is unavailable in Score Mode."),
					bodyFont, RelaySlateUi::Colors::DisabledText,
					{layout.cloudPanel.x + disabledPad, layout.cloudPanel.y,
						std::max(1, layout.cloudPanel.w - disabledPad * 2), layout.cloudPanel.h},
					DS_ALIGN_CENTER);
			}
			else
			{
			RelaySlateUi::DrawSecondaryPanel(g, layout.cloudPanel, false);
			if (HasCloudSaveBound())
			{
				const bool togHover = layout.cloudCheckHit.Contains(mx, my);
				RelaySlateUi::DrawVectorCheckbox(g, layout.cloudCheckVisual, mEnableCloudSave, togHover, true);
				RelaySlateUi::DrawTextClipped(g, mApp->GetString("RELAY_CLOUD_ENABLE_MATCH", "Enable Cloud Save"),
					bodyFont, RelaySlateUi::Colors::TextTitle,
					{layout.cloudCheckVisual.Right() + checkGap, layout.cloudCheckHit.y,
						std::max(1, layout.cloudCheckHit.Right() - (layout.cloudCheckVisual.Right() + checkGap)),
						layout.cloudCheckHit.h},
					DS_ALIGN_LEFT);
				if (!layout.cloudHint.Empty())
				{
					const bool warnOverwrite = mEnableCloudSave && (FindCloudSlot(mSelectedCloudSlot) != nullptr);
					const std::string hintText = warnOverwrite
						? mApp->GetString("RELAY_CLOUD_CREATE_OVERWRITE_HINT",
							"New run: overwrites slot after Stage 1 (resume in Saves)")
						: mApp->GetString("RELAY_CLOUD_CREATE_HINT",
							"Saves after Stage 1; leaving Stage 1 keeps old save");
					const Color hintColor = warnOverwrite
						? RelaySlateUi::Colors::TextAmber
						: RelaySlateUi::Colors::TextSecondary;
					RelaySlateUi::DrawTextClipped(g, hintText, bodyFont, hintColor, layout.cloudHint, DS_ALIGN_RIGHT);
				}

				const int cardPadX = std::max(6, s(8));
				const int cardTitleY = std::max(4, s(6));
				const int cardTitleH = std::max(15, s(18));
				const int badgeW = std::max(32, s(38));
				const int badgeH = std::max(14, s(17));
				const int badgeRightPad = std::max(5, s(6));
				const int midY = std::max(24, s(30));
				const int midH = std::max(16, s(20));
				const int botY = std::max(44, s(54));
				const int botH = std::max(15, s(18));

				for (int i = 0; i < 3; ++i)
				{
					const int slotNum = i + 1;
					const auto& card = layout.cloudSlotCards[i];
					const bool selected = mEnableCloudSave && mSelectedCloudSlot == slotNum;
					const bool hovered = mEnableCloudSave && card.Contains(mx, my);
					RelaySlateUi::DrawCard(g, card, selected, hovered, mEnableCloudSave);

					const std::string slotTitle = std::vformat(
						mApp->GetString("RELAY_CLOUD_SLOT_TITLE", "Slot {}"), std::make_format_args(slotNum));
					const int titleW = card.w - (selected ? (cardPadX + badgeW + badgeRightPad + 4) : (cardPadX * 2));
					RelaySlateUi::DrawTextClipped(g, slotTitle, bodyFont,
						mEnableCloudSave ? RelaySlateUi::Colors::TextPrimary : RelaySlateUi::Colors::DisabledText,
						{card.x + cardPadX, card.y + cardTitleY, std::max(1, titleW), cardTitleH}, DS_ALIGN_LEFT);
					if (selected)
					{
						RelaySlateUi::DrawGoldBadge(g,
							{card.Right() - badgeRightPad - badgeW, card.y + cardTitleY, badgeW, badgeH},
							mApp->GetString("RELAY_CLOUD_SELECTED_BADGE", "Used"), bodyFont);
					}

					const auto* existing = FindCloudSlot(slotNum);
					if (!existing)
					{
						RelaySlateUi::DrawTextClipped(g, mApp->GetString("RELAY_CLOUD_EMPTY_SLOT", "Empty Slot"),
							bodyFont,
							mEnableCloudSave ? RelaySlateUi::Colors::TextSecondary : RelaySlateUi::Colors::DisabledText,
							{card.x + cardPadX, card.y + midY, card.w - cardPadX * 2, midH}, DS_ALIGN_CENTER);
						RelaySlateUi::DrawTextClipped(g, mApp->GetString("RELAY_CLOUD_NEW_SAVE", "New Cloud Save"),
							bodyFont,
							mEnableCloudSave ? RelaySlateUi::Colors::TextSecondary : RelaySlateUi::Colors::DisabledText,
							{card.x + cardPadX, card.y + botY, card.w - cardPadX * 2, botH}, DS_ALIGN_CENTER);
					}
					else
					{
						const std::string diff = RelayDifficultyName(*mApp, existing->summary.difficulty);
						const std::string mid = std::vformat(
							mApp->GetString("RELAY_CLOUD_STAGE_DIFF", "Stage {}/{} · {}"),
							std::make_format_args(existing->summary.stageIndex, existing->summary.totalStages, diff));
						RelaySlateUi::DrawTextClipped(g, mid, bodyFont,
							mEnableCloudSave ? RelaySlateUi::Colors::TextGreen : RelaySlateUi::Colors::DisabledText,
							{card.x + cardPadX, card.y + midY, card.w - cardPadX * 2, midH}, DS_ALIGN_CENTER);
						RelaySlateUi::DrawTextClipped(g, existing->saveCode, bodyFont,
							mEnableCloudSave ? RelaySlateUi::Colors::TextPrimary : RelaySlateUi::Colors::DisabledText,
							{card.x + cardPadX, card.y + botY, card.w - cardPadX * 2, botH}, DS_ALIGN_CENTER);
					}
				}
			}
			else
			{
				// State B: Unbound compact banner
				const int bannerPad = std::max(8, s(12));
				RelaySlateUi::DrawTextClipped(g,
					mApp->GetString("RELAY_CLOUD_UNBOUND_BANNER", "No cloud save key bound. Bind one to enable cloud save."),
					bodyFont, Color(200, 211, 228),
					{layout.cloudPanel.x + bannerPad, layout.cloudPanel.y,
						std::max(40, layout.cloudBindButton.x - layout.cloudPanel.x - bannerPad - 8), layout.cloudPanel.h},
					DS_ALIGN_LEFT);
				RelaySlateUi::DrawSlateButton(g, layout.cloudBindButton,
					mApp->GetString("RELAY_CLOUD_BIND_BTN", "Bind"),
					true, layout.cloudBindButton.Contains(mx, my), true, bodyFont);
			}
			}
		}
#endif

		int statusY = layout.statusY;
		const int statusLineH = std::max(15, s(18));
		if (HasPlaintextServerPassword())
		{
			RelaySlateUi::DrawTextClipped(g,
				mApp->GetString("RELAY_ONLINE_PLAINTEXT_SERVER_PASSWORD", "Your server password will be sent unencrypted."),
				bodyFont, RelaySlateUi::Colors::TextCoral,
				{contentLeft, statusY, contentWidth, statusLineH}, DS_ALIGN_CENTER);
			statusY += statusLineH;
		}
		if (HasPlaintextRoomPassword())
		{
			RelaySlateUi::DrawTextClipped(g,
				mApp->GetString("RELAY_ONLINE_PLAINTEXT_ROOM_PASSWORD", "Your room password will be sent unencrypted."),
				bodyFont, RelaySlateUi::Colors::TextCoral,
				{contentLeft, statusY, contentWidth, statusLineH}, DS_ALIGN_CENTER);
			statusY += statusLineH;
		}
		if (!mStatus.empty())
		{
			RelaySlateUi::DrawTextClipped(g, mStatus, bodyFont,
				RelaySlateUi::Colors::TextCoral, {contentLeft, statusY, contentWidth, std::max(17, s(20))}, DS_ALIGN_CENTER);
		}
		RelaySlateUi::DrawCustomStoneButton(g, mLawnYesButton, true, buttonFont);
		RelaySlateUi::DrawCustomStoneButton(g, mLawnNoButton, false, buttonFont);
		return;
	}

	// Compact dark-slate "Enter Room Password" dialog (Option A)
	if (mMode == Mode::Discovered)
	{
		const int contentLeft = GetLeft() + 10;
		const int contentWidth = GetWidth() - 20;
		const RelaySlateUi::Box summaryCard{contentLeft, GetTop() + 2, contentWidth, 50};
		RelaySlateUi::DrawSecondaryPanel(g, summaryCard, false);

		const std::string hostDisplay = mRoomHost.empty()
			? mApp->GetString("RELAY_ROOM_DEFAULT_PLAYER", "Player") : mRoomHost;
		const std::string displayRoomName = !mRoomName.empty() ? mRoomName
			: std::vformat(mApp->GetString("RELAY_ROOM_DEFAULT_NAMED", "{}'s Room"), std::make_format_args(hostDisplay));
		RelaySlateUi::DrawTextClipped(g, displayRoomName, RelaySlateUi::HeadingFont(), RelaySlateUi::Colors::TextPrimary,
			{summaryCard.x + 12, summaryCard.y + 6, summaryCard.w - 24, 20}, DS_ALIGN_LEFT, true);

		std::string locText = mCrossNetwork
			? mApp->GetString("RELAY_ROOM_WAN", "Online Room")
			: mApp->GetString("RELAY_CREATE_LAN_PILL", "LAN");
#ifdef PVZ_RELAY_ONLINE
		const auto aServer = RelayOnline::Selected();
		if (mCrossNetwork && aServer.address == mAddress && !aServer.Label().empty())
			locText = std::string(aServer.Label());
#endif
		const std::string diffStr = RelayDifficultyName(*mApp, mRoomDifficulty);
		const std::string subLine = std::vformat(
			mApp->GetString("RELAY_PASSWORD_ROOM_SUMMARY", "Host: {} · {}/{} · {} · {}"),
			std::make_format_args(hostDisplay, mRoomOccupied, mRoomCapacity, diffStr, locText));
		RelaySlateUi::DrawTextClipped(g, subLine, RelaySlateUi::BodyFont(), RelaySlateUi::Colors::TextSecondary,
			{summaryCard.x + 12, summaryCard.y + 28, summaryCard.w - 24, 18}, DS_ALIGN_LEFT);

		const RelaySlateUi::Box passBox{contentLeft, GetTop() + 62, contentWidth, FieldHeight};
		RelaySlateUi::DrawInputBox(g, passBox, mFields[Password].get(),
			mApp->GetString("RELAY_PASSWORD_INPUT_HINT", "Enter room password"), isFocused(Password));

		int aStatusY = passBox.Bottom() + 8;
		if (HasPlaintextServerPassword())
		{
			RelaySlateUi::DrawTextClipped(g,
				mApp->GetString("RELAY_ONLINE_PLAINTEXT_SERVER_PASSWORD", "Your server password will be sent unencrypted."),
				RelaySlateUi::BodyFont(), RelaySlateUi::Colors::TextCoral,
				{contentLeft, aStatusY, contentWidth, 18}, DS_ALIGN_CENTER);
			aStatusY += 18;
		}
		if (HasPlaintextRoomPassword())
		{
			RelaySlateUi::DrawTextClipped(g,
				mApp->GetString("RELAY_ONLINE_PLAINTEXT_ROOM_PASSWORD", "Your room password will be sent unencrypted."),
				RelaySlateUi::BodyFont(), RelaySlateUi::Colors::TextCoral,
				{contentLeft, aStatusY, contentWidth, 18}, DS_ALIGN_CENTER);
			aStatusY += 18;
		}
		if (!mStatus.empty())
		{
			RelaySlateUi::DrawTextClipped(g, mStatus, RelaySlateUi::BodyFont(), RelaySlateUi::Colors::TextCoral,
				{contentLeft, aStatusY, contentWidth, 20}, DS_ALIGN_CENTER);
		}
		RelaySlateUi::DrawCustomStoneButton(g, mLawnYesButton, true);
		RelaySlateUi::DrawCustomStoneButton(g, mLawnNoButton, false);
		return;
	}

	// Non-config modes: Direct / Discovered / Invitation (aligned to dark slate inputs)
	if (mMode == Mode::Discovered)
	{
		const int contentLeft = GetLeft() + 10;
		const int contentWidth = GetWidth() - 20;
		const RelaySlateUi::Box passBox{contentLeft, GetTop() + 62, contentWidth, FieldHeight};
		if (mFields[Password])
			RelaySlateUi::PositionEditWidget(mFields[Password].get(), passBox);
		if (mLawnYesButton && mLawnNoButton)
		{
			constexpr int btnGap = 14;
			const int btnW = (contentWidth - btnGap) / 2;
			mLawnYesButton->Resize(contentLeft, mLawnYesButton->mY, btnW, mLawnYesButton->mHeight);
			mLawnNoButton->Resize(contentLeft + btnW + btnGap, mLawnNoButton->mY, contentWidth - btnW - btnGap, mLawnNoButton->mHeight);
		}
		return;
	}

	const int aLabelWidth = 148;
	const int aLeft = GetLeft() + aLabelWidth;
	const int aWidth = GetWidth() - aLabelWidth - 16;
	const std::array aLabels{
		mApp->GetString("RELAY_ADDRESS", "Server IPv4"),
		mApp->GetString("RELAY_PORT", "Port"),
		mApp->GetString("RELAY_ROOM_NAME_SHORT", "Room Name"),
		mMode == Mode::Discovered ? mApp->GetString("RELAY_ROOM_PASSWORD", "Password")
			: mCrossNetwork ? mApp->GetString("RELAY_ONLINE_ROOM_PASSWORD_OPTIONAL", "Password (optional)")
			: mApp->GetString("RELAY_ROOM_PASSWORD_OPTIONAL", "Password (optional)"),
	};
	for (int i = 0; i < FieldCount; ++i)
	{
		const auto& aField = mFields[i];
		if (!aField || !aField->mVisible)
			continue;
		const RelaySlateUi::Box inputBox{aLeft, aField->mY - 4, aWidth, FieldHeight};
		RelaySlateUi::DrawTextClipped(g, aLabels[i], RelaySlateUi::BodyFont(), RelaySlateUi::Colors::TextPrimary,
			{GetLeft() + 8, inputBox.y, aLabelWidth - 16, FieldHeight}, DS_ALIGN_RIGHT);
		RelaySlateUi::DrawInputBox(g, inputBox, aField.get(), "", isFocused(static_cast<Field>(i)));
	}

	if (mMode == Mode::Discovered || mMode == Mode::Invitation)
	{
		const auto aDefaultName = mCrossNetwork ? mApp->GetString("RELAY_ROOM_WAN", "Online Room")
			: mApp->GetString("RELAY_ROOM_DEFAULT_NAME", "LAN Room");
		const auto aTitle = mMode == Mode::Invitation
			? std::vformat(mApp->GetString("RELAY_ONLINE_INVITE_ROOM", "Room {}"), std::make_format_args(mRoomId))
			: (mRoomName.empty() ? aDefaultName : mRoomName);
		RelaySlateUi::DrawTextClipped(g, aTitle, RelaySlateUi::HeadingFont(), RelaySlateUi::Colors::TextTitle,
			{GetLeft() + 10, GetTop() + 4, GetWidth() - 20, 26}, DS_ALIGN_LEFT, true);
		auto aDestination = mCrossNetwork ? aDefaultName : std::format("{}:{}", mAddress, mPort);
#ifdef PVZ_RELAY_ONLINE
		const auto aServer = RelayOnline::Selected();
		if (mCrossNetwork && aServer.address == mAddress && !aServer.Label().empty())
			aDestination = aServer.Label();
#endif
		RelaySlateUi::DrawTextClipped(g, aDestination, RelaySlateUi::BodyFont(), RelaySlateUi::Colors::TextSecondary,
			{GetLeft() + 10, GetTop() + 34, GetWidth() - 20, 22}, DS_ALIGN_LEFT);
	}

	int aStatusY = GetTop() + 3 * FieldSpacing + 6;
	if (HasPlaintextServerPassword())
	{
		RelaySlateUi::DrawTextClipped(g,
			mApp->GetString("RELAY_ONLINE_PLAINTEXT_SERVER_PASSWORD", "Your server password will be sent unencrypted."),
			RelaySlateUi::BodyFont(), RelaySlateUi::Colors::TextCoral,
			{GetLeft() + 10, aStatusY, GetWidth() - 20, 18}, DS_ALIGN_CENTER);
		aStatusY += 18;
	}
	if (HasPlaintextRoomPassword())
	{
		RelaySlateUi::DrawTextClipped(g,
			mApp->GetString("RELAY_ONLINE_PLAINTEXT_ROOM_PASSWORD", "Your room password will be sent unencrypted."),
			RelaySlateUi::BodyFont(), RelaySlateUi::Colors::TextCoral,
			{GetLeft() + 10, aStatusY, GetWidth() - 20, 18}, DS_ALIGN_CENTER);
		aStatusY += 18;
	}
	if (!mStatus.empty())
	{
		RelaySlateUi::DrawTextClipped(g, mStatus, RelaySlateUi::BodyFont(), RelaySlateUi::Colors::TextCoral,
			{GetLeft() + 10, aStatusY, GetWidth() - 20, 22}, DS_ALIGN_CENTER);
	}
	RelaySlateUi::DrawCustomStoneButton(g, mLawnYesButton, true);
	RelaySlateUi::DrawCustomStoneButton(g, mLawnNoButton, false);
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
	}
}

void RelayDialog::MouseDown(int x, int y, int theClickCount)
{
	if (!mRegisteringRoom && IsConfigMode())
	{
		const auto layout = ComputeCurrentFormLayout();

		const bool modeEditable = (mMode == Mode::CreateLan || mMode == Mode::CreateOnline);
		if (layout.modeSwitcher.frame.Contains(x, y))
		{
			if (modeEditable && (layout.modeSwitcher.leftBtn.Contains(x, y) || layout.modeSwitcher.rightBtn.Contains(x, y)))
			{
				mGameMode = (mGameMode == RelayClient::GameMode::Score)
					? RelayClient::GameMode::Race
					: RelayClient::GameMode::Score;
#ifdef PVZ_RELAY_ONLINE
				if (mGameMode == RelayClient::GameMode::Score)
					mEnableCloudSave = false;
#endif
				MarkDirty();
			}
			return;
		}

		const bool capDiffEnabled = !(mMode == Mode::Settings && mCloudResumeLocked);
		const bool diffEnabled = capDiffEnabled && mGameMode != RelayClient::GameMode::Score;
		if (layout.capacitySwitcher.frame.Contains(x, y))
		{
			if (capDiffEnabled)
			{
				if (layout.capacitySwitcher.leftBtn.Contains(x, y) && mCapacity > 1)
				{
					--mCapacity;
					MarkDirty();
				}
				else if (layout.capacitySwitcher.rightBtn.Contains(x, y) && mCapacity < 4)
				{
					++mCapacity;
					MarkDirty();
				}
			}
			return;
		}
		if (layout.difficultySwitcher.frame.Contains(x, y))
		{
			if (diffEnabled)
			{
				if (layout.difficultySwitcher.leftBtn.Contains(x, y) && mDifficulty > 0)
				{
					--mDifficulty;
					MarkDirty();
				}
				else if (layout.difficultySwitcher.rightBtn.Contains(x, y) && mDifficulty < 3)
				{
					++mDifficulty;
					MarkDirty();
				}
			}
			return;
		}

		if (layout.spectateCheckHit.Contains(x, y))
		{
			mAllowSpectate = !mAllowSpectate;
			MarkDirty();
			return;
		}

#ifdef PVZ_RELAY_ONLINE
		if (HasCloudSaveSection() && layout.cloudPanel.Contains(x, y))
		{
			if (ShowCloudSaveControls())
			{
				if (HasCloudSaveBound())
				{
					if (layout.cloudCheckHit.Contains(x, y))
					{
						mEnableCloudSave = !mEnableCloudSave;
						if (mEnableCloudSave && !mCloudAuthResult)
							RefreshCloudSlots();
						MarkDirty();
						return;
					}
					if (mEnableCloudSave)
					{
						for (int i = 0; i < 3; ++i)
						{
							if (layout.cloudSlotCards[i].Contains(x, y))
							{
								mSelectedCloudSlot = i + 1;
								MarkDirty();
								return;
							}
						}
					}
				}
				else if (layout.cloudBindButton.Contains(x, y))
				{
					OpenCloudKeyDialog();
					return;
				}
			}
			return;
		}
#endif
	}

	LawnDialog::MouseDown(x, y, theClickCount);
}

#ifdef PVZ_RELAY_ONLINE
bool RelayDialog::HasCloudSaveSection() const
{
	return mMode == Mode::CreateOnline && mOnlineCloudSaveAvailable;
}

bool RelayDialog::ShowCloudSaveControls() const
{
	return HasCloudSaveSection() && mGameMode != RelayClient::GameMode::Score;
}

bool RelayDialog::HasCloudSaveBound() const
{
	return RelayOnline::HasCloudSaveKey();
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
		RecalcDialogSize();
		MarkDirty();
	}, profileSyncOn);
	mApp->CenterDialog(dlg, dlg->mWidth, dlg->mHeight);
	mApp->AddDialog(DIALOG_RELAY_CLOUD_SAVE, dlg);
	SetVisible(false);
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
	aSettings.allowSpectate = mAllowSpectate;
	aSettings.gameMode = mGameMode;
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
		aSettings.gameMode = aRoom.gameMode;
		if (mCloudResumeLocked || aRoom.gameMode == RelayClient::GameMode::Score)
		{
			if (mCloudResumeLocked)
				aSettings.capacity = aRoom.capacity;
			aSettings.difficulty = aRoom.difficulty;
		}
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
	if ((isLocalHost || isOnlineCreate) && aSettings.name.empty() && !aNickname.empty())
	{
		aSettings.name = RelaySlateUi::TruncateUtf8Bytes(
			std::vformat(mApp->GetString("RELAY_ROOM_DEFAULT_NAMED", "{}'s Room"), std::make_format_args(aNickname)), 192);
	}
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
		aCloud.allowSpectate = aSettings.allowSpectate;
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
