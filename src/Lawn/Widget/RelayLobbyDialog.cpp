#include "RelayLobbyDialog.h"
#include "GameButton.h"
#include "GameSelector.h"
#include "RelayDialog.h"
#ifdef PVZ_RELAY_ONLINE
#include "RelayServerDialog.h"
#include "RelayCloudSaveDialog.h"
#include "../System/RelayCloudSaveLayout.h"
#include "../System/RelayOnlinePermission.h"
#endif
#include "../Plant.h"
#include "../Zombie.h"
#include "../System/ExtensionPlants.h"
#include "../System/PlayerInfo.h"
#include "../System/ReanimationLawn.h"
#include "../System/BattleHud.h"
#include "../../LawnApp.h"
#include "../../Resources.h"
#include "../../PvzpLib/PvzpStringFile.h"
#include "graphics/Font.h"
#include "graphics/Graphics.h"
#include "widget/WidgetManager.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <format>

namespace
{
constexpr int RoomButtonId = 1100;
constexpr int DirectButtonId = 1101;
constexpr int AvatarButtonId = 1102;
constexpr int FirstAvatarChoiceId = 1110;
constexpr int AvatarChoiceTop = 34;
constexpr int RoomPanelHeight = 120;
constexpr Color Gold(244, 221, 158);
constexpr Color Parchment(254, 241, 199);
constexpr Color Moss(190, 224, 128);
#if defined(_WIN32) || defined(PVZ_RELAY_ONLINE)
constexpr int JoinButtonId = 1122;
constexpr int PreviousButtonId = 1123;
constexpr int NextButtonId = 1124;
constexpr int SeatActionButtonId = 1125;
constexpr int OtherSeatActionButtonId = 1126;
constexpr int ProfileButtonId = 1127;
constexpr int WatchButtonId = 1128;
constexpr int FirstRoomRowId = 1130;
constexpr int FirstSeatButtonId = 1140;
constexpr int FirstCoopAvatarButtonId = 1160;
constexpr int FirstObserverButtonId = 1170;
constexpr int LanPanelHeight = 277;
constexpr int ObserverRowsHeight = 38;
constexpr Color ErrorColor(255, 175, 146);

#endif
#ifdef PVZ_RELAY_ONLINE
constexpr int ServerButtonId = 1150;
constexpr int InviteButtonId = 1151;
constexpr int CopyInviteButtonId = 1152;
constexpr int BrowseModeButtonId = 1153;
constexpr int CloudResumeButtonId = 1154;
#endif

void DrawRoomPanel(Graphics* g, const Rect& theRect, const Color& theBackground)
{
	BattleHud::DrawBeveledRect(g, theRect.mX, theRect.mY, theRect.mWidth, theRect.mHeight, 2, theBackground);
	BattleHud::DrawBeveledOutline(g, theRect.mX, theRect.mY, theRect.mWidth, theRect.mHeight, 2, Color(165, 140, 115, 95));
}

void DrawMiniPillButton(Graphics* g, const Rect& r, const std::string& label, bool active, bool hovered, bool enabled = true)
{
	const Color bg = !enabled ? Color(30, 24, 20, 140)
		: active ? Color(92, 68, 30, 235)
		: hovered ? Color(68, 52, 36, 230) : Color(36, 28, 22, 215);
	const Color border = !enabled ? Color(110, 95, 80, 90)
		: (active || hovered) ? BattleHud::COLOR_BOSS_TICK : Color(165, 140, 115, 120);
	const Color textCol = !enabled ? Color(145, 135, 125)
		: active ? Color::White : Parchment;
	BattleHud::DrawBeveledRect(g, r.mX, r.mY, r.mWidth, r.mHeight, 1, bg);
	BattleHud::DrawBeveledOutline(g, r.mX, r.mY, r.mWidth, r.mHeight, 1, border);
	Graphics textG(*g);
	textG.ClipRect(r.mX + 3, r.mY, std::max(1, r.mWidth - 6), r.mHeight);
	PvzpDrawString(&textG, label, r.mX + r.mWidth / 2, r.mY + (r.mHeight + FONT_BRIANNETOD12->GetAscent()) / 2 - 2,
		FONT_BRIANNETOD12, textCol, DS_ALIGN_CENTER);
}

#if defined(_WIN32) || defined(PVZ_RELAY_ONLINE)
bool CanInviteCoop(const RelayClient::RoomInfo& room, const RelayClient::RoomMember* member)
{
	return room.coopSupported && room.coopRole == RelayCoop::Role::Solo && !room.coopIncoming && !room.coopOutgoing &&
		member && member->seat != room.self && member->online && member->coopCapable && !member->coopPartner;
}

std::string CoopPhaseLabel(LawnApp& app, const RelayClient& client)
{
	using RelayCoop::Phase;
	const auto phase = client.CoopPhase();
	if (!phase)
		return app.GetString("RELAY_ROOM_COOP_CONNECTING", "Connecting to your partner...");
	if (client.CoopPause().paused)
		return app.GetString("RELAY_ROOM_COOP_PAUSED", "Co-op paused");
	switch (*phase)
	{
	case Phase::Loading: return app.GetString("RELAY_ROOM_COOP_LOADING", "Loading co-op...");
	case Phase::Choosing: return app.GetString("RELAY_ROOM_COOP_CHOOSING", "Choosing cards...");
	case Phase::Draft: return app.GetString("RELAY_ROOM_COOP_DRAFT", "Choosing rewards...");
	case Phase::Intro: return app.GetString("RELAY_ROOM_COOP_INTRO", "Getting ready...");
	case Phase::Playing: return app.GetString("RELAY_ROOM_COOP_PLAYING", "Partner is playing");
	case Phase::Settling: return app.GetString("RELAY_ROOM_COOP_SETTLING", "Finishing the stage...");
	case Phase::Transition: return app.GetString("RELAY_ROOM_COOP_TRANSITION", "Preparing the next stage...");
	}
	return {};
}

const RelayClient::RoomMember* SeatMember(const RelayClient::RoomInfo& theRoom, int theSeat)
{
	const auto aMember = std::find_if(theRoom.members.begin(), theRoom.members.end(),
		[theSeat](const auto& theMember) { return theMember.seat == theSeat; });
	return aMember == theRoom.members.end() ? nullptr : &*aMember;
}

std::string PlayerName(LawnApp& theApp, const RelayClient::RoomMember& theMember)
{
	return theMember.name.empty() ? theApp.GetString("RELAY_ROOM_DEFAULT_PLAYER", "Player") : theMember.name;
}

void ShowButton(LawnStoneButton& theButton, bool theVisible, bool theEnabled = true)
{
	if (theButton.mVisible != theVisible)
		theButton.SetVisible(theVisible);
	theButton.mMouseVisible = theVisible;
	theButton.SetDisabled(!theVisible || !theEnabled);
}

void LabelButton(LawnStoneButton& theButton, const std::string& theLabel)
{
	if (theButton.mLabel != theLabel)
		theButton.SetLabel(theLabel);
}

void DrawClippedLine(Graphics* g, std::string_view theText, _Font* theFont, const Color& theColor,
	int theX, int theBaseline, int theWidth)
{
	Graphics aText(*g);
	aText.ClipRect(theX, theBaseline - theFont->GetAscent(), theWidth, theFont->GetHeight());
	aText.SetFont(theFont);
	aText.SetColor(theColor);
	aText.DrawString(theText, theX, theBaseline);
}

const RelayCloudSave::SeatSummary* FindSeatPreview(const RelayCloudSave::RoomState& state, int seatId)
{
	for (const auto& s : state.seatPreviews)
		if (s.seatId == seatId)
			return &s;
	return nullptr;
}

bool IsValidResumedSeat(const RelayClient::RoomInfo& room, int seatId)
{
	if (!room.cloudRoomState.isResumedRoom)
		return true;
	return FindSeatPreview(room.cloudRoomState, seatId) != nullptr;
}

std::string FormatSeatCoreHexes(LawnApp& app, const std::vector<std::pair<int, std::string>>& hexes)
{
	if (hexes.empty())
		return {};
	const auto defs = GetRelayPerkDefinitions();
	std::string out;
	int shown = 0;
	for (const auto& [quality, id] : hexes)
	{
		(void)quality;
		if (shown >= 2)
			break;
		const auto it = std::ranges::find(defs, id, &RelayPerkDefinition::id);
		const std::string name = it != defs.end() ? app.GetString(it->nameKey, it->name) : id;
		if (!out.empty())
			out += "/";
		out += name;
		++shown;
	}
	return out;
}

std::string ExtensionSlotDisplayName(LawnApp& app, int slot)
{
	if (slot >= 0 && static_cast<size_t>(slot) < std::size(ExtensionPlants::WireSeeds))
	{
		const SeedType seed = ExtensionPlants::WireSeeds[slot];
		const std::string translated(PvzpStringTranslate(Plant::GetNameString(seed)));
		if (!translated.empty())
			return translated;
	}
	return std::vformat(app.GetString("RELAY_CLOUD_UNKNOWN_EXT_SLOT", "Slot #{}"), std::make_format_args(slot));
}
#endif
}

int RelayPlayerAvatarIndex(LawnApp& theApp)
{
	if (!theApp.mPlayerInfo)
		return 0;
	const int aSavedId = theApp.mPlayerInfo->LoadRelayAvatarId();
	const auto aPreset = std::find_if(RelayAvatarPresets.begin(), RelayAvatarPresets.end(),
		[aSavedId](const RelayAvatarPreset& thePreset) { return thePreset.savedId == aSavedId; });
	return aPreset == RelayAvatarPresets.end() ? 0 : static_cast<int>(aPreset - RelayAvatarPresets.begin());
}

RelayLobbyDialog::RelayLobbyDialog(LawnApp* theApp)
	: LawnDialog(theApp, DIALOG_RELAY_LOBBY, true, theApp->GetString("RELAY_LOBBY", "Multiplayer Lobby"),
		"", "", Dialog::BUTTONS_OK_CANCEL)
{
	static_assert(RelayAvatarPresets.size() == AvatarPresetCount);
	mRoomButton = MakeButton(RoomButtonId, this, mApp->GetString("RELAY_CREATE_ROOM", "Create Room"));
#if defined(_WIN32) || defined(PVZ_RELAY_ONLINE)
	mDirectButton = MakeButton(DirectButtonId, this, mApp->GetString("RELAY_DIRECT_CONNECT", "Direct Connect"));
	mJoinButton = MakeButton(JoinButtonId, this, mApp->GetString("RELAY_ROOM_JOIN", "Join Room"));
	mWatchButton = MakeButton(WatchButtonId, this, mApp->GetString("RELAY_ROOM_WATCH_JOIN", "Spectate"));
	mPreviousButton = MakeButton(PreviousButtonId, this, mApp->GetString("RELAY_ROOMS_PREVIOUS", "Previous"));
	mNextButton = MakeButton(NextButtonId, this, mApp->GetString("RELAY_ROOMS_NEXT", "Next"));
	mProfileButton = MakeButton(ProfileButtonId, this, mApp->GetString("RELAY_ROOM_VIEW_PROFILE", "View Profile"));
	mSeatActionButton = MakeButton(SeatActionButtonId, this, "");
	mOtherSeatActionButton = MakeButton(OtherSeatActionButtonId, this, "");
#ifdef PVZ_RELAY_ONLINE
	mServerButton = MakeButton(ServerButtonId, this, mApp->GetString("RELAY_ONLINE_SERVERS", "Servers"));
	mInviteButton = MakeButton(InviteButtonId, this, mApp->GetString("RELAY_ONLINE_JOIN_INVITE", "Join by Invitation"));
	mCopyInviteButton = MakeButton(CopyInviteButtonId, this, mApp->GetString("RELAY_ONLINE_COPY_INVITE", "Copy Invitation"));
	mCloudResumeButton = MakeButton(CloudResumeButtonId, this, mApp->GetString("RELAY_CLOUD_FROM_SAVE_BTN", "Cloud Save"));
#ifdef _WIN32
	mBrowseModeButton = MakeButton(BrowseModeButtonId, this, mApp->GetString("RELAY_ONLINE_SWITCH_LAN", "LAN Rooms"));
#endif
	RelayOnline::EnsureCloudSettingsLoaded();
	mOnlineServer = RelayOnline::Selected();
	mPreferredOfficial = mOnlineServer.id;
	RelayOnline::RefreshDirectory();
#endif
	for (int i = 0; i < RoomRowCount; ++i)
	{
		mRoomRows[i] = MakeButton(FirstRoomRowId + i, this, "");
		mRoomRows[i]->mBtnNoDraw = true;
	}
	for (int i = 0; i < MaxSeats; ++i)
	{
		mSeatButtons[i] = MakeButton(FirstSeatButtonId + i, this, "");
		mSeatButtons[i]->mBtnNoDraw = true;
		mCoopAvatarButtons[i] = MakeButton(FirstCoopAvatarButtonId + i, this, "");
		mCoopAvatarButtons[i]->mBtnNoDraw = true;
	}
	for (int i = 0; i < static_cast<int>(mObserverButtons.size()); ++i)
	{
		mObserverButtons[i] = MakeButton(FirstObserverButtonId + i, this, "");
		mObserverButtons[i]->mBtnNoDraw = true;
	}
#endif
	mAvatarButton = MakeButton(AvatarButtonId, this, mApp->GetString("RELAY_LOBBY_CHANGE_AVATAR", "Change Avatar"));
	mSelectedAvatar = RelayPlayerAvatarIndex(*mApp);
	for (int i = 0; i < AvatarPresetCount; ++i)
	{
		const auto& aPreset = RelayAvatarPresets[i];
		auto aName = aPreset.plant != SEED_NONE ? Plant::GetNameString(aPreset.plant)
			: std::format("[{}]", GetZombieDefinition(aPreset.zombie).mZombieName);
		mAvatarChoices[i] = MakeButton(FirstAvatarChoiceId + i, this, aName);
		mAvatarChoices[i]->mBtnNoDraw = true;
		mAvatarChoices[i]->mVisible = false;
		mAvatarChoices[i]->mMouseVisible = false;
	}
	mLawnYesButton->SetLabel(mApp->GetString("RELAY_SOLO_ADVENTURE", "Solo Adventure"));
	mLawnNoButton->SetLabel(mApp->GetString("RELAY_LOBBY_BACK", "Back"));
#if defined(_WIN32) || defined(PVZ_RELAY_ONLINE)
	CalcSize(560 - mHeaderFont->StringWidth(mDialogHeader), 326 + ObserverRowsHeight);
	UpdateRoomControls();
#else
	CalcSize(405, 220);
#endif
}

RelayLobbyDialog::~RelayLobbyDialog() = default;

void RelayLobbyDialog::AddedToManager(WidgetManager* theManager)
{
	LawnDialog::AddedToManager(theManager);
	AddWidget(mRoomButton.get());
	if (mDirectButton)
		AddWidget(mDirectButton.get());
	AddWidget(mAvatarButton.get());
	for (const auto& aChoice : mAvatarChoices)
		AddWidget(aChoice.get());
#if defined(_WIN32) || defined(PVZ_RELAY_ONLINE)
	for (const auto& aRow : mRoomRows)
		AddWidget(aRow.get());
	for (const auto& aSeat : mSeatButtons)
		AddWidget(aSeat.get());
	for (const auto& avatar : mCoopAvatarButtons)
		AddWidget(avatar.get());
	for (const auto& observer : mObserverButtons)
		AddWidget(observer.get());
	for (auto* aButton : {mJoinButton.get(), mWatchButton.get(), mPreviousButton.get(), mNextButton.get(), mProfileButton.get(), mSeatActionButton.get(), mOtherSeatActionButton.get()})
		AddWidget(aButton);
#endif
#ifdef PVZ_RELAY_ONLINE
	for (auto* aButton : {mServerButton.get(), mInviteButton.get(), mCopyInviteButton.get(), mBrowseModeButton.get(), mCloudResumeButton.get()})
		if (aButton)
			AddWidget(aButton);
#endif
}

void RelayLobbyDialog::RemovedFromManager(WidgetManager* theManager)
{
#ifdef PVZ_RELAY_ONLINE
	for (auto* aButton : {mServerButton.get(), mInviteButton.get(), mCopyInviteButton.get(), mBrowseModeButton.get(), mCloudResumeButton.get()})
		if (aButton)
			RemoveWidget(aButton);
#endif
#if defined(_WIN32) || defined(PVZ_RELAY_ONLINE)
	for (auto* aButton : {mJoinButton.get(), mWatchButton.get(), mPreviousButton.get(), mNextButton.get(), mProfileButton.get(), mSeatActionButton.get(), mOtherSeatActionButton.get()})
		RemoveWidget(aButton);
	for (const auto& avatar : mCoopAvatarButtons)
		RemoveWidget(avatar.get());
	for (const auto& observer : mObserverButtons)
		RemoveWidget(observer.get());
	for (const auto& aSeat : mSeatButtons)
		RemoveWidget(aSeat.get());
	for (const auto& aRow : mRoomRows)
		RemoveWidget(aRow.get());
#endif
	for (const auto& aChoice : mAvatarChoices)
		RemoveWidget(aChoice.get());
	RemoveWidget(mAvatarButton.get());
	if (mDirectButton)
		RemoveWidget(mDirectButton.get());
	RemoveWidget(mRoomButton.get());
	LawnDialog::RemovedFromManager(theManager);
}

void RelayLobbyDialog::Resize(int theX, int theY, int theWidth, int theHeight)
{
	LawnDialog::Resize(theX, theY, theWidth, theHeight);
#if defined(_WIN32) || defined(PVZ_RELAY_ONLINE)
	const int aLeft = GetLeft() + 18;
	const int aTop = GetTop();
	const int aWidth = GetWidth() - 36;
	const int aButtonHeight = IMAGE_BUTTON_LEFT->mHeight;

	// Bottom core action bar: snap width to exact stone-tile width so left/center/right align flush with room list.
	const int aLobbyActionY = aTop + 236;
	const int aCapW = IMAGE_BUTTON_LEFT->mWidth + IMAGE_BUTTON_RIGHT->mWidth;
	const int aMidW = std::max(1, IMAGE_BUTTON_MIDDLE->mWidth);
	const int aMaxTripleW = (aWidth - 2 * 10) / 3;
	const int aTripleW = aCapW + std::max(0, (aMaxTripleW - aCapW) / aMidW) * aMidW;
	const int aCenterBtnX = aLeft + (aWidth - aTripleW) / 2;
	const int aRightBtnX = aLeft + aWidth - aTripleW;
	mRoomButton->Resize(aLeft, aLobbyActionY, aTripleW, aButtonHeight);
	mDirectButton->Resize(aCenterBtnX, aLobbyActionY, aTripleW, aButtonHeight);
#ifdef PVZ_RELAY_ONLINE
	mInviteButton->Resize(aCenterBtnX, aLobbyActionY, aTripleW, aButtonHeight);
	mServerButton->Resize(aRightBtnX, aLobbyActionY, aTripleW, aButtonHeight);
	if (mBrowseModeButton)
		mBrowseModeButton->Resize(0, 0, 0, 0); // Replaced by inline segmented toggle [Public | LAN]
#endif

	// Room header action buttons (8px top & right safe margin inside inner panel).
	const int aRoomHeaderBtnY = aTop + 8;
	const int anAvatarBtnW = 118;
	mAvatarButton->Resize(aLeft + aWidth - anAvatarBtnW, aRoomHeaderBtnY, anAvatarBtnW, aButtonHeight);
#ifdef PVZ_RELAY_ONLINE
	const int aCopyBtnW = 128;
	mCopyInviteButton->Resize(mAvatarButton->mX - aCopyBtnW - 8, aRoomHeaderBtnY, aCopyBtnW, aButtonHeight);
#endif

	// Waiting-room seat action buttons (aligned below seats).
	const int anActionWidth = (aWidth - 3 * 8) / 4;
	const int anActionY = aTop + 193;
	mJoinButton->Resize(aLeft + anActionWidth + 8, anActionY, anActionWidth, aButtonHeight);
	mWatchButton->Resize(aLeft, aTop + 276, anActionWidth, aButtonHeight);
	mProfileButton->Resize(aLeft + anActionWidth + 8, anActionY, anActionWidth, aButtonHeight);
	mSeatActionButton->Resize(aLeft + 2 * (anActionWidth + 8), anActionY, anActionWidth, aButtonHeight);
	mOtherSeatActionButton->Resize(aLeft + 3 * (anActionWidth + 8), anActionY, anActionWidth, aButtonHeight);
	mPreviousButton->Resize(aLeft + aWidth / 2 - 78, aTop + 195, 52, 20);
	mNextButton->Resize(aLeft + aWidth / 2 + 26, aTop + 195, 52, 20);

	// Room list rows inside the recessed middle container (4 rows).
	for (int i = 0; i < RoomRowCount; ++i)
		mRoomRows[i]->Resize(aLeft + 6, aTop + 76 + 29 * i, aWidth - 12, 26);

	const int aSeatWidth = (aWidth - 8) / 2;
	for (int i = 0; i < MaxSeats; ++i)
	{
		const int x = aLeft + i % 2 * (aSeatWidth + 8);
		const int y = aTop + 56 + i / 2 * 70;
		mSeatButtons[i]->Resize(x, y, aSeatWidth, 66);
		mCoopAvatarButtons[i]->Resize(x + 6, y + 4, 38, 38);
	}
	for (int i = 0; i < static_cast<int>(mObserverButtons.size()); ++i)
		mObserverButtons[i]->Resize(mSeatButtons[i]->mX, aTop + 198, aSeatWidth, 34);
#else
	constexpr int ButtonGap = 12;
	const int aButtonCount = mDirectButton ? 3 : 2;
	const int aButtonWidth = std::min(170, (GetWidth() - 20 - (aButtonCount - 1) * ButtonGap) / aButtonCount);
	const int anActionsWidth = aButtonWidth * aButtonCount + ButtonGap * (aButtonCount - 1);
	const int anActionsY = GetTop() + RoomPanelHeight + 15;
	const int aRoomX = (mWidth - anActionsWidth) / 2;
	mRoomButton->Resize(aRoomX, anActionsY, aButtonWidth, IMAGE_BUTTON_LEFT->mHeight);
	mAvatarButton->Resize(aRoomX + aButtonWidth + ButtonGap, anActionsY, aButtonWidth, IMAGE_BUTTON_LEFT->mHeight);
	if (mDirectButton)
		mDirectButton->Resize(aRoomX + 2 * (aButtonWidth + ButtonGap), anActionsY, aButtonWidth, IMAGE_BUTTON_LEFT->mHeight);
#endif

	// Expandable 5-column x 2-row Avatar Grid inside recessed container.
	constexpr int GridPadX = 24;
	constexpr int ChoiceGap = 8;
	const int aGridLeft = GetLeft() + GridPadX;
	const int aGridW = GetWidth() - GridPadX * 2;
	const int aChoiceWidth = (aGridW - (AvatarGridCols - 1) * ChoiceGap) / AvatarGridCols;
	const int aChoiceTop = GetTop() + 34;
	for (int i = 0; i < AvatarPresetCount; ++i)
	{
		const int slot = i % AvatarsPerPage;
		const int col = slot % AvatarGridCols;
		const int row = slot / AvatarGridCols;
		mAvatarChoices[i]->Resize(aGridLeft + col * (aChoiceWidth + ChoiceGap), aChoiceTop + row * 82, aChoiceWidth, 76);
	}
}

Rect RelayLobbyDialog::LobbyPlayerCardRect()
{
	const int aLeft = GetLeft() + 18;
	const int aWidth = GetWidth() - 36;
	return Rect(aLeft, GetTop() + 6, aWidth * 52 / 100, 44);
}

Rect RelayLobbyDialog::LobbyPublicTabRect()
{
	const Rect card = LobbyPlayerCardRect();
	const int rightX = card.mX + card.mWidth + 8;
	const int rightW = GetLeft() + GetWidth() - 18 - rightX;
	return Rect(rightX, GetTop() + 6, (rightW - 4) / 2, 20);
}

Rect RelayLobbyDialog::LobbyLanTabRect()
{
	const Rect pub = LobbyPublicTabRect();
	const int rightEdge = GetLeft() + GetWidth() - 18;
	return Rect(pub.mX + pub.mWidth + 4, pub.mY, rightEdge - (pub.mX + pub.mWidth + 4), pub.mHeight);
}

Rect RelayLobbyDialog::LobbyServerPillRect()
{
	const Rect pub = LobbyPublicTabRect();
	const int rightEdge = GetLeft() + GetWidth() - 18;
#ifdef PVZ_RELAY_ONLINE
	const auto pills = RelayCloudSaveLayout::ComputeLobbyTopPills(pub.mX, pub.mY + 24, rightEdge,
		mBrowseOnline && mOnlineCloudSaveEnabled);
	return Rect(pills.serverPill.x, pills.serverPill.y, pills.serverPill.w, pills.serverPill.h);
#else
	return Rect(pub.mX, pub.mY + 24, rightEdge - pub.mX, 20);
#endif
}

Rect RelayLobbyDialog::LobbyCloudSavePillRect()
{
#ifdef PVZ_RELAY_ONLINE
	const Rect pub = LobbyPublicTabRect();
	const int rightEdge = GetLeft() + GetWidth() - 18;
	const auto pills = RelayCloudSaveLayout::ComputeLobbyTopPills(pub.mX, pub.mY + 24, rightEdge,
		mBrowseOnline && mOnlineCloudSaveEnabled);
	return Rect(pills.cloudPill.x, pills.cloudPill.y, pills.cloudPill.w, pills.cloudPill.h);
#else
	return Rect(0, 0, 0, 0);
#endif
}

Rect RelayLobbyDialog::LobbyRefreshPillRect()
{
	const int rightEdge = GetLeft() + GetWidth() - 24;
	return Rect(rightEdge - 56, GetTop() + 195, 56, 18);
}

Rect RelayLobbyDialog::RoomRowJoinRect(int theRow)
{
	const auto& btn = *mRoomRows[theRow];
	return Rect(btn.mX + btn.mWidth - 114, btn.mY + 3, 56, btn.mHeight - 6);
}

Rect RelayLobbyDialog::RoomRowWatchRect(int theRow)
{
	const auto& btn = *mRoomRows[theRow];
	return Rect(btn.mX + btn.mWidth - 54, btn.mY + 3, 50, btn.mHeight - 6);
}

Rect RelayLobbyDialog::AvatarConfirmRect()
{
	const int aRight = GetLeft() + GetWidth() - 24;
	const int aY = GetTop() + 240;
	return Rect(aRight - 178, aY, 92, 30);
}

Rect RelayLobbyDialog::AvatarCancelRect()
{
	const int aRight = GetLeft() + GetWidth() - 24;
	const int aY = GetTop() + 240;
	return Rect(aRight - 80, aY, 80, 30);
}

void RelayLobbyDialog::Draw(Graphics* g)
{
#ifdef PVZ_RELAY_ONLINE
	const auto& status = mApp->mRelay ? mApp->mRelay->GetServerStatus() : mServerStatus;
	if (status.online >= 0 && (mBrowseOnline || mApp->mRelay))
	{
		LawnDialog::Draw(g);
		const auto stats = std::vformat(mApp->GetString("RELAY_ONLINE_STATS", "{} online · {} rooms"),
			std::make_format_args(status.online, status.rooms));
		const auto notice = status.Notice(*mApp, SDL_GetTicks());
		const int capY = GetTop() - (notice.empty() ? 24 : 36);
		const int textW = FONT_BRIANNETOD12->StringWidth(stats);
		const int capW = textW + 24;
		const int capX = (mWidth - capW) / 2;
		BattleHud::DrawBeveledRect(g, capX, capY, capW, 18, 2, Color(20, 16, 14, 210));
		BattleHud::DrawBeveledOutline(g, capX, capY, capW, 18, 2, Color(165, 140, 115, 110));
		{
			Graphics dotG(*g);
			dotG.SetColor(BattleHud::COLOR_PLANT_HP_HIGH);
			dotG.FillRect(capX + 8, capY + 6, 6, 6);
		}
		PvzpDrawString(g, stats, capX + 19, capY + 13, FONT_BRIANNETOD12, Parchment, DS_ALIGN_LEFT);
		if (!notice.empty())
		{
			BattleHud::DrawBeveledRect(g, GetLeft() + 10, capY + 20, GetWidth() - 20, 18, 1, Color(108, 39, 22, 235));
			PvzpDrawString(g, notice, mWidth / 2, capY + 33, FONT_BRIANNETOD12, Gold, DS_ALIGN_CENTER);
		}
	}
	else
#endif
		LawnDialog::Draw(g);
#if defined(_WIN32) || defined(PVZ_RELAY_ONLINE)
	const auto* room = WaitingRoom();
	const Rect aPanel(GetLeft() + 10, GetTop(), GetWidth() - 20,
		LanPanelHeight + (!room || room->observerSeatsAvailable ? ObserverRowsHeight : 0));
	DrawRoomPanel(g, aPanel, Color(62, 42, 28, 235));
	if (mAvatarPickerOpen)
	{
		DrawAvatarPicker(g, aPanel);
	}
	else if (const auto* aRoom = WaitingRoom())
		DrawWaitingRoom(g, aPanel, *aRoom);
	else
	{
		DrawRooms(g, aPanel);
	}
	{
		Graphics toastG(*g);
		toastG.Translate(-mX, -mY);
		mApp->ProfileSync().DrawToast(*mApp, &toastG);
	}
#else
	const Rect aRoom(GetLeft() + 10, GetTop(), GetWidth() - 20, RoomPanelHeight);
	DrawRoomPanel(g, aRoom, Color(73, 48, 32));

	PvzpDrawString(g, mApp->GetString("RELAY_LOBBY_LOCAL_PREVIEW", "Local preview"), aRoom.mX + aRoom.mWidth - 14,
		aRoom.mY + 22, FONT_BRIANNETOD12, Gold, DS_ALIGN_RIGHT);
	if (mAvatarPickerOpen)
	{
		DrawAvatarPicker(g, aRoom);
		return;
	}

	constexpr int SeatGap = 12;
	const int aSeatWidth = (aRoom.mWidth - 2 * 14 - SeatGap) / 2;
	const Rect aHost(aRoom.mX + 14, aRoom.mY + 40, aSeatWidth, 63);
	const Rect aGuest(aHost.mX + aSeatWidth + SeatGap, aHost.mY, aSeatWidth, aHost.mHeight);
	if (!mRoomOpen)
	{
		DrawPlayerCard(g, aHost, mApp->GetString("RELAY_LOBBY_LOCAL_PLAYER", "Local player"));
		const int aGuestCenter = aGuest.mX + aGuest.mWidth / 2;
		PvzpDrawString(g, mApp->GetString("RELAY_LOBBY_NO_ROOM", "No room yet"), aGuestCenter, aGuest.mY + 23,
			FONT_DWARVENTODCRAFT18, Parchment, DS_ALIGN_CENTER);
		PvzpDrawString(g, mApp->GetString("RELAY_LOBBY_ROOM_HINT", "Create a room to preview the two seats."),
			aGuestCenter, aGuest.mY + 47, FONT_BRIANNETOD12, Gold, DS_ALIGN_CENTER);
		return;
	}

	PvzpDrawString(g, mApp->GetString("RELAY_LOBBY_ROOM_TITLE", "Two-player relay"), aRoom.mX + 14, aRoom.mY + 26,
		FONT_DWARVENTODCRAFT18, Parchment, DS_ALIGN_LEFT);
	DrawPlayerCard(g, aHost, std::format("{}  {}", mApp->GetString("RELAY_LOBBY_SEAT_ONE", "Seat 1"),
		mApp->GetString("RELAY_LOBBY_HOST", "Host (you)")));
	DrawRoomPanel(g, aGuest, Color(60, 43, 31));
	PvzpDrawString(g, mApp->GetString("RELAY_LOBBY_SEAT_TWO", "Seat 2"), aGuest.mX + 12, aGuest.mY + 23,
		FONT_DWARVENTODCRAFT15, Gold, DS_ALIGN_LEFT);
	PvzpDrawString(g, mApp->GetString("RELAY_LOBBY_EMPTY_SEAT", "Empty"), aGuest.mX + 12, aGuest.mY + 46,
		FONT_DWARVENTODCRAFT15, Parchment, DS_ALIGN_LEFT);
#endif
}


void RelayLobbyDialog::Update()
{
	LawnDialog::Update();
#if defined(_WIN32) || defined(PVZ_RELAY_ONLINE)
	if (mApp->mRelay && mApp->mRelay->IsRoom())
	{
		auto& aRelay = *mApp->mRelay;
		const auto anError = aRelay.TakeRoomError();
		if (aRelay.IsRoomClosed() || aRelay.GetStatus() == RelayClient::Status::Rejected)
		{
			if (!mLeavingRoom)
			{
#ifdef PVZ_RELAY_ONLINE
				if (!aRelay.GetRoom().serverAddress.empty() && (anError == "VERSION" || anError == "VERSION_OUTDATED" || anError == "TIMEOUT"))
					mApp->mRelayLobbyNotice = RelayServerError(*mApp, anError);
				else
#endif
					mApp->mRelayLobbyNotice = RelayRoomError(*mApp, anError.empty() ? "DISCONNECTED" : anError);
			}
			if (mJoiningHost)
				RelayClient::StopHostService();
			mJoiningHost = false;
			mApp->mRelay.reset();
			auto* aForm = dynamic_cast<RelayDialog*>(mApp->GetDialog(DIALOG_RELAY));
#ifdef PVZ_RELAY_ONLINE
			auto* aResumeForm = dynamic_cast<RelayCloudResumeDialog*>(mApp->GetDialog(DIALOG_RELAY));
			if (aResumeForm && aResumeForm->IsRegisteringRoom())
				aResumeForm->RegistrationFailed(mApp->mRelayLobbyNotice);
			else
#endif
			if (aForm && aForm->IsRegisteringRoom())
				aForm->RegistrationFailed(mApp->mRelayLobbyNotice);
			else
				mApp->KillDialog(DIALOG_RELAY);
			ClearSeatSelection();
			mRoomStatus.clear();
			mLastDiscovery = 0;
		}
		else
		{
			if (!anError.empty())
				mRoomStatus = RelayRoomError(*mApp, anError);
			if (const auto* aRoom = WaitingRoom())
			{
				if (auto* aForm = dynamic_cast<RelayDialog*>(mApp->GetDialog(DIALOG_RELAY)); aForm && aForm->IsRegisteringRoom())
					mApp->KillDialog(DIALOG_RELAY);
#ifdef PVZ_RELAY_ONLINE
				if (auto* aResumeForm = dynamic_cast<RelayCloudResumeDialog*>(mApp->GetDialog(DIALOG_RELAY)); aResumeForm && aResumeForm->IsRegisteringRoom())
					mApp->KillDialog(DIALOG_RELAY);
#endif
				mJoiningHost = false;
				const auto* aMember = SeatMember(*aRoom, mInspectedSeat);
				if (!aMember || aMember->id != mInspectedMember)
					ClearSeatSelection();
				mSeatCursor = std::clamp(mSeatCursor, 1, std::min(aRoom->capacity, MaxSeats));
			}
		}
	}
	else
	{
		mLeavingRoom = false;
		ClearSeatSelection();
	}

	const auto aTime = SDL_GetTicks();
#ifdef PVZ_RELAY_ONLINE
	if (mCloudAuthQuery)
	{
		RelayCloudSave::AuthResult auth;
		if (mCloudAuthQuery->Poll(auth))
		{
			mCloudAuthQuery.reset();
			if (auth.valid)
			{
				mCloudAuthError.clear();
				RelayOnline::SetCachedCloudAuth(auth);
			}
			else
			{
				RelayOnline::ClearCachedCloudAuth();
				mCloudAuthError = auth.error.empty() ? "CLOUD_SAVE_INVALID_KEY" : auth.error;
				if (mCloudAuthError == "CLOUD_SAVE_INVALID_KEY" || mCloudAuthError == "CLOUD_SAVE_FORBIDDEN")
					mApp->mRelayLobbyNotice = RelayRoomError(*mApp, mCloudAuthError);
			}
			MarkDirty();
		}
	}
	if (mBrowseOnline && !mApp->mRelay)
	{
		UpdateOnlineDiscovery(aTime);
		if (!mStatusStream && mOnlineProtocol > 0 && !IsOnlineProtocolIncompatible() && aTime >= mStatusRetry)
			mStatusStream = std::make_unique<RelayOnline::Query>(mOnlineServer, RelayOnline::Query::Operation::Status);
		std::string line;
		if (mStatusStream && mStatusStream->Poll(line))
		{
			if (mServerStatus.Read(line, aTime))
			{
				if (!mServerStatus.target.empty() || mApp->mRelayLobbyNotice != RelayRoomError(*mApp, "MAINTENANCE"))
					mMaintenanceRecovered = 0;
				else if (!mMaintenanceRecovered)
					mMaintenanceRecovered = aTime;
				else if (aTime - mMaintenanceRecovered >= 5000)
					mApp->mRelayLobbyNotice.clear();
			}
			else
			{
				if (!mServerStatus.target.empty())
					mApp->mRelayLobbyNotice = RelayRoomError(*mApp, "MAINTENANCE");
				mStatusStream.reset();
				mServerStatus = {};
				mMaintenanceRecovered = 0;
				mStatusRetry = aTime + 5000;
			}
		}
	}
	else
		mStatusStream.reset();
#endif
	if (!mApp->mRelay && !mAvatarPickerOpen && (!mLastDiscovery || aTime - mLastDiscovery >= 300))
	{
		mLastDiscovery = aTime;
#ifdef PVZ_RELAY_ONLINE
		if (mBrowseOnline && (mOnlineServer.address.empty() || IsOnlineHealthBlocked()))
		{
			mRooms.clear();
			mPublicUnavailable = true;
			mPublicError = !mOnlineHealthError.empty() ? mOnlineHealthError
				: RelayOnline::DirectoryPending() ? "FETCHING_OFFICIAL_LIST"
				: mOnlineServer.address.empty() ? "OFFICIAL_LIST_UNAVAILABLE" : "CHECKING_SERVER";
		}
		else if (IsOnlineProtocolIncompatible())
		{
			mRooms.clear();
			mPublicUnavailable = true;
			mPublicError = "VERSION";
		}
		else
		{
			const auto aPermission = mBrowseOnline ? RelayOnline::EnsureLocalPermission(mOnlineServer, false)
				: RelayOnline::LocalPermission::Granted;
			if (aPermission != RelayOnline::LocalPermission::Granted)
			{
				mRooms.clear();
				mPublicUnavailable = true;
				mPublicError = RelayOnline::LocalPermissionStatus(aPermission);
			}
			else
			{
				bool completed = false;
				mRooms = RelayClient::DiscoverRooms(mPublicUnavailable, &mPublicError, mBrowseOnline, &completed);
				if (completed && mOnlineServer.IsOfficial())
				{
					// Count completed WebSocket requests, not polls of the cached result.
					const bool transportFailure = mPublicError == "UNAVAILABLE" || mPublicError == "TIMEOUT" ||
						mPublicError == "TLS" || mPublicError == "SERVER_RETIRED";
					mRoomListFailures = transportFailure ? mRoomListFailures + 1 : 0;
					if (mRoomListFailures >= 2 || mPublicError == "SERVER_RETIRED")
					{
						mOfficialHealthy = false;
						mOnlineHealthProbe.reset();
						mOnlineHealthError = mPublicError;
						mNextOnlineHealthCheck = aTime + 15000;
					}
				}
				std::erase_if(mRooms, [this](const auto& theRoom) { return theRoom.crossNetwork != mBrowseOnline; });
			}
		}
#else
		mRooms = RelayClient::DiscoverRooms(mPublicUnavailable);
#endif
		std::sort(mRooms.begin(), mRooms.end(), [](const auto& left, const auto& right) {
			if (left.started != right.started)
				return !left.started;
			const bool leftFull = left.occupied >= left.capacity;
			const bool rightFull = right.occupied >= right.capacity;
			if (leftFull != rightFull)
				return !leftFull;
			if (left.id != right.id)
				return left.id < right.id;
			return left.address < right.address;
		});
		const int aLastPage = std::max(0, (static_cast<int>(mRooms.size()) - 1) / RoomRowCount);
		if (const auto* aRoom = SelectedRoom())
			mRoomPage = static_cast<int>(aRoom - mRooms.data()) / RoomRowCount;
		else
		{
			mSelectedRoomId.clear();
			mSelectedRoomAddress.clear();
			mRoomPage = std::min(mRoomPage, aLastPage);
		}
	}
	UpdateRoomControls();
#endif
}

void RelayLobbyDialog::BeginRoomConnection(bool theHost)
{
#if defined(_WIN32) || defined(PVZ_RELAY_ONLINE)
	mJoiningHost = theHost;
	mLeavingRoom = false;
	mRoomStatus.clear();
	ClearSeatSelection();
	SetAvatarPickerOpen(false);
	UpdateRoomControls();
#else
	(void)theHost;
#endif
}

void RelayLobbyDialog::CancelRoomConnection()
{
#if defined(_WIN32) || defined(PVZ_RELAY_ONLINE)
	mLeavingRoom = true;
	mApp->LeaveRelayRoom();
	UpdateRoomControls();
#endif
}

#ifdef PVZ_RELAY_ONLINE
std::string_view RelayLobbyDialog::OnlineConnectionError(std::string_view theAddress) const
{
	if (theAddress != mOnlineServer.address)
		return "OFFICIAL_NODE_MISSING";
	if (IsOnlineHealthBlocked())
		return mOnlineHealthError.empty() ? std::string_view{"CHECKING_SERVER"} : mOnlineHealthError;
	if (IsOnlineProtocolIncompatible())
		return "VERSION";
	return {};
}

void RelayLobbyDialog::RefreshOnlineServers()
{
	mApp->mRelayLobbyNotice.clear();
	RelayOnline::RefreshDirectory();
	if (!mOnlineServer.IsOfficial() && !mOnlineServer.address.empty())
		mNextOnlineHealthCheck = 0;
	mLastDiscovery = 0;
}

void RelayLobbyDialog::PrepareOfficialCandidates()
{
	mOfficialCandidates = RelayOnline::OfficialServers();
	const auto preferred = std::ranges::find(mOfficialCandidates, mPreferredOfficial, &RelayOnline::Server::id);
	if (preferred != mOfficialCandidates.end())
		std::rotate(mOfficialCandidates.begin(), preferred, preferred + 1);
	mNextOfficialCandidate = 0;
	mStatusStream.reset();
	mServerStatus = {};
	mOnlineHealthProbe.reset();
	mOnlineProtocol = 0;
	mOfficialHealthy = false;
	mOnlineHealthError.clear();
	mNextOnlineHealthCheck = 0;
	mLastDiscovery = 0;
	if (!NextOfficialCandidate())
	{
		mOnlineServer = {};
		RelayOnline::Select(mOnlineServer);
	}
}

bool RelayLobbyDialog::NextOfficialCandidate()
{
	if (mNextOfficialCandidate >= mOfficialCandidates.size())
		return false;
	auto candidate = mOfficialCandidates[mNextOfficialCandidate++];
	if (candidate.id == mOnlineServer.id && candidate.address == mOnlineServer.address &&
		candidate.wsAddress == mOnlineServer.wsAddress)
		candidate.password = mOnlineServer.password;
	mRoomListFailures = 0;
	mStatusStream.reset();
	mServerStatus = {};
	mOnlineServer = std::move(candidate);
	RelayOnline::Select(mOnlineServer);
	RelayOnline::EnsureLocalPermission(mOnlineServer, true);
	return true;
}

bool RelayLobbyDialog::IsOnlineHealthBlocked() const
{
	return mBrowseOnline && mOnlineServer.IsOfficial() && !mOfficialHealthy;
}

void RelayLobbyDialog::UpdateOnlineDiscovery(std::uint64_t theTime)
{
	const bool dialogOpen = mApp->GetDialog(DIALOG_RELAY) != nullptr;
	if (!dialogOpen && mDirectoryVersion != RelayOnline::DirectoryVersion())
	{
		mDirectoryVersion = RelayOnline::DirectoryVersion();
		if (mOnlineServer.IsOfficial() || mOnlineServer.address.empty())
			PrepareOfficialCandidates();
	}
	if (mOnlineServer.address.empty())
		return;

	RelayOnline::Health health;
	if (mOnlineHealthProbe && mOnlineHealthProbe->Poll(health))
	{
		mOnlineHealthProbe.reset();
		mNextOnlineHealthCheck = theTime + 5000;
		mLastDiscovery = 0;
		mOnlineProtocol = health.error.empty() ? health.protocolVersion : 0;
		const bool wasCloudEnabled = mOnlineCloudSaveEnabled;
		const bool wasProfileSyncEnabled = mOnlineProfileSyncEnabled;
		mOnlineCloudSaveEnabled = health.error.empty() && health.cloudSaveEnabled;
		mOnlineProfileSyncEnabled = health.error.empty() && health.profileSyncEnabled;
		if (mOnlineCloudSaveEnabled && !wasCloudEnabled && RelayOnline::HasCloudSaveKey())
			RefreshCloudSaveStatus();
		if (mOnlineProfileSyncEnabled && !wasProfileSyncEnabled && RelayOnline::HasCloudSaveKey())
			mApp->ProfileSync().RequestSync(*mApp, RelayProfileSync::Trigger::AutoLobby, &mOnlineServer);
		if (!mOnlineCloudSaveEnabled)
		{
			mCloudAuthQuery.reset();
			mCloudAuthError.clear();
		}
		if (health.error.empty() && mApp->mRelayLobbyNotice == RelayServerError(*mApp, "SERVER_RETIRED"))
			mApp->mRelayLobbyNotice.clear();
		if (mOnlineServer.IsOfficial())
		{
			if (health.error.empty() && IsOnlineProtocolIncompatible())
				health.error = "VERSION";
			mOfficialHealthy = health.error.empty();
			mOnlineHealthError = std::move(health.error);
			if (!mOfficialHealthy)
			{
				if (!dialogOpen && NextOfficialCandidate())
				{
					mOnlineHealthError.clear();
					mOnlineProtocol = 0;
					mNextOnlineHealthCheck = 0;
				}
				else
					mNextOnlineHealthCheck = theTime + 15000;
			}
		}
	}
	if (!dialogOpen && mOnlineServer.IsOfficial() && !mOfficialHealthy && !mOnlineHealthError.empty())
	{
		if (NextOfficialCandidate())
		{
			mOnlineHealthError.clear();
			mOnlineProtocol = 0;
			mNextOnlineHealthCheck = 0;
			mLastDiscovery = 0;
		}
		else if (theTime >= mNextOnlineHealthCheck && !mOfficialCandidates.empty())
		{
			mNextOfficialCandidate = 0;
			if (NextOfficialCandidate())
			{
				mOnlineHealthError.clear();
				mOnlineProtocol = 0;
				mNextOnlineHealthCheck = 0;
				mLastDiscovery = 0;
			}
		}
	}
	if (mOnlineHealthProbe || theTime < mNextOnlineHealthCheck ||
		(mOnlineServer.IsOfficial() && !mOnlineHealthError.empty()))
		return;
	const auto permission = RelayOnline::EnsureLocalPermission(mOnlineServer, false);
	if (permission == RelayOnline::LocalPermission::Granted)
		mOnlineHealthProbe = std::make_unique<RelayOnline::Probe>(mOnlineServer);
	else if (permission == RelayOnline::LocalPermission::Denied && mOnlineServer.IsOfficial())
	{
		mOfficialHealthy = false;
		if (!dialogOpen && NextOfficialCandidate())
			mOnlineHealthError.clear();
		else
		{
			mOnlineHealthError = "LOCAL_PERMISSION";
			mNextOnlineHealthCheck = theTime + 15000;
		}
		mLastDiscovery = 0;
	}
}

void RelayLobbyDialog::SelectOnlineServer(const RelayOnline::Server& theServer)
{
	mOnlineServer = theServer;
	mPreferredOfficial = theServer.id;
	RelayOnline::Select(mOnlineServer);
	SetOnlineBrowsing(true);
	if (mOnlineServer.IsOfficial() || mOnlineServer.address.empty())
		PrepareOfficialCandidates();
}

void RelayLobbyDialog::JoinInvitation(const RelayOnline::Server& theServer, const std::string& theRoom)
{
	if (mApp->mRelay)
		return;
	RoomListing aListing;
	aListing.address = theServer.address;
	aListing.id = theRoom;
	aListing.crossNetwork = true;
	aListing.locked = true;
	if (theServer.IsOfficial() && mBrowseOnline && mOfficialHealthy && theServer.id == mOnlineServer.id &&
		theServer.address == mOnlineServer.address && theServer.wsAddress == mOnlineServer.wsAddress)
	{
		mOnlineServer.password = theServer.password;
		RelayOnline::Select(mOnlineServer);
	}
	else
		SelectOnlineServer(theServer);
	mApp->KillDialog(DIALOG_RELAY);
	auto* aDialog = new RelayDialog(mApp, RelayDialog::Mode::Invitation, &aListing);
	mApp->CenterDialog(aDialog, aDialog->mWidth, aDialog->mHeight);
	mApp->AddDialog(DIALOG_RELAY, aDialog);
	mWidgetManager->SetFocus(aDialog);
}

void RelayLobbyDialog::SetOnlineBrowsing(bool theOnline)
{
	mRoomListFailures = 0;
	mStatusStream.reset();
	mServerStatus = {};
	mBrowseOnline = theOnline;
	mOnlineHealthProbe.reset();
	mOnlineProtocol = 0;
	mOnlineHealthError.clear();
	mOfficialHealthy = false;
	mNextOnlineHealthCheck = 0;
	if (mBrowseOnline && !mOnlineServer.address.empty())
		RelayOnline::EnsureLocalPermission(mOnlineServer, true);
	mLastDiscovery = 0;
	mRoomPage = 0;
	mRooms.clear();
	mSelectedRoomId.clear();
	mSelectedRoomAddress.clear();
	mPublicError.clear();
	mPublicUnavailable = false;
	mApp->mRelayLobbyNotice.clear();
	if (mBrowseModeButton)
		LabelButton(*mBrowseModeButton, theOnline ? mApp->GetString("RELAY_ONLINE_SWITCH_LAN", "LAN Rooms")
			: mApp->GetString("RELAY_ONLINE_SWITCH_PUBLIC", "Online Rooms"));
	if (theOnline && mOnlineCloudSaveEnabled && RelayOnline::HasCloudSaveKey())
		RefreshCloudSaveStatus();
	if (theOnline && mOnlineProfileSyncEnabled && RelayOnline::HasCloudSaveKey())
		mApp->ProfileSync().RequestSync(*mApp, RelayProfileSync::Trigger::AutoLobby, &mOnlineServer);
	UpdateRoomControls();
}

void RelayLobbyDialog::RefreshCloudSaveStatus()
{
	if (!mBrowseOnline || !mOnlineCloudSaveEnabled || mOnlineServer.address.empty() || !RelayOnline::HasCloudSaveKey())
	{
		mCloudAuthQuery.reset();
		return;
	}
	mCloudAuthQuery = std::make_unique<RelayOnline::CloudAuthQuery>(mOnlineServer, RelayOnline::CloudSaveKey());
}

void RelayLobbyDialog::OpenCloudKeyDialog()
{
	const bool profileSyncOn = mBrowseOnline && mOnlineProfileSyncEnabled;
	auto* aDialog = new RelayCloudKeyDialog(mApp, [this]() {
		mCloudAuthError.clear();
		if (RelayOnline::HasCloudSaveKey())
		{
			if (!RelayOnline::CachedCloudAuth())
				RefreshCloudSaveStatus();
			if (mBrowseOnline && mOnlineProfileSyncEnabled)
				mApp->ProfileSync().RequestSync(*mApp, RelayProfileSync::Trigger::AfterBind, &mOnlineServer);
		}
		MarkDirty();
	}, profileSyncOn);
	mApp->CenterDialog(aDialog, aDialog->mWidth, aDialog->mHeight);
	mApp->AddDialog(DIALOG_RELAY_CLOUD_SAVE, aDialog);
	mWidgetManager->SetFocus(aDialog);
}

void RelayLobbyDialog::OpenCloudResumeDialog()
{
	if (mApp->mRelay || !mBrowseOnline || !mOnlineCloudSaveEnabled ||
		mOnlineServer.address.empty() || IsOnlineProtocolIncompatible() || IsOnlineHealthBlocked())
		return;
	mRoomStatus.clear();
	mApp->mRelayLobbyNotice.clear();
	auto* aDialog = new RelayCloudResumeDialog(mApp);
	mApp->CenterDialog(aDialog, aDialog->mWidth, aDialog->mHeight);
	mApp->AddDialog(DIALOG_RELAY, aDialog);
	mWidgetManager->SetFocus(aDialog);
}

bool RelayLobbyDialog::IsOnlineProtocolIncompatible() const
{
	return mBrowseOnline && mOnlineProtocol != 0 && mOnlineProtocol != RelayOnline::ProtocolVersion();
}

void RelayLobbyDialog::OpenOnlineDialog(bool theInvitation)
{
	auto* aDialog = new RelayServerDialog(mApp, *this, theInvitation);
	mApp->CenterDialog(aDialog, aDialog->mWidth, aDialog->mHeight);
	mApp->AddDialog(DIALOG_RELAY, aDialog);
	mWidgetManager->SetFocus(aDialog);
}
#endif

#if defined(_WIN32) || defined(PVZ_RELAY_ONLINE)
void RelayLobbyDialog::DrawRooms(Graphics* g, const Rect& thePanel)
{
	const int aLeft = GetLeft() + 18;
	const int aWidth = GetWidth() - 36;
	const int aCenter = aLeft + aWidth / 2;
	const int aMouseX = mWidgetManager ? mWidgetManager->mLastMouseX - mX : -1;
	const int aMouseY = mWidgetManager ? mWidgetManager->mLastMouseY - mY : -1;

	// 1. Top dual-zone compact function bar: Left = local player card; Right = [Public | LAN] + Server pill.
	const Rect aPlayerCard = LobbyPlayerCardRect();
	const bool aPlayerHovered = aPlayerCard.Contains(aMouseX, aMouseY);
	BattleHud::DrawBeveledRect(g, aPlayerCard.mX, aPlayerCard.mY, aPlayerCard.mWidth, aPlayerCard.mHeight, 2,
		aPlayerHovered ? Color(48, 38, 26, 225) : Color(32, 24, 18, 210));
	BattleHud::DrawBeveledOutline(g, aPlayerCard.mX, aPlayerCard.mY, aPlayerCard.mWidth, aPlayerCard.mHeight, 2,
		aPlayerHovered ? BattleHud::COLOR_BOSS_TICK : Color(165, 140, 115, 95));
	const Rect aThumb(aPlayerCard.mX + 5, aPlayerCard.mY + 5, 34, 34);
	BattleHud::DrawBeveledRect(g, aThumb.mX, aThumb.mY, aThumb.mWidth, aThumb.mHeight, 1, Color(46, 54, 30, 220));
	mApp->mReanimatorCache->DrawRelayAvatar(g, Rect(aThumb.mX + 2, aThumb.mY + 2, aThumb.mWidth - 4, aThumb.mHeight - 4), mSelectedAvatar);
	const Rect aChangePill(aPlayerCard.mX + aPlayerCard.mWidth - 68, aPlayerCard.mY + 11, 62, 22);
	DrawMiniPillButton(g, aChangePill, mApp->GetString("RELAY_LOBBY_CHANGE_AVATAR", "Change Avatar"),
		false, aChangePill.Contains(aMouseX, aMouseY), !mApp->mRelay);
	const int aNameX = aThumb.mX + aThumb.mWidth + 8;
	const int aNameW = std::max(24, aChangePill.mX - aNameX - 6);
	DrawClippedLine(g, mApp->GetString("RELAY_LOBBY_LOCAL_PLAYER", "Local player"), FONT_BRIANNETOD12, Gold, aNameX, aPlayerCard.mY + 17, aNameW);
	if (mApp->mPlayerInfo)
		DrawClippedLine(g, mApp->mPlayerInfo->mName, FONT_DWARVENTODCRAFT15, Moss, aNameX, aPlayerCard.mY + 36, aNameW);

#ifdef PVZ_RELAY_ONLINE
	const Rect aPubTab = LobbyPublicTabRect();
	const Rect aLanTab = LobbyLanTabRect();
	DrawMiniPillButton(g, aPubTab, mApp->GetString("RELAY_ONLINE_SWITCH_PUBLIC", "Online Rooms"),
		mBrowseOnline, aPubTab.Contains(aMouseX, aMouseY), !mApp->mRelay);
#ifdef _WIN32
	DrawMiniPillButton(g, aLanTab, mApp->GetString("RELAY_ONLINE_SWITCH_LAN", "LAN Rooms"),
		!mBrowseOnline, aLanTab.Contains(aMouseX, aMouseY), !mApp->mRelay);
#endif
	const Rect aServerPill = LobbyServerPillRect();
	const auto aServerName = mOnlineServer.Label();
	const std::string aServerLabel = aServerName.empty()
		? mApp->GetString("RELAY_ONLINE_SERVERS", "Servers")
		: std::vformat(mApp->GetString("RELAY_ONLINE_ACTIVE_SERVER", "Server {}"), std::make_format_args(aServerName));
	DrawMiniPillButton(g, aServerPill, aServerLabel, false, aServerPill.Contains(aMouseX, aMouseY), !mApp->mRelay);
	const Rect aCloudPill = LobbyCloudSavePillRect();
	if (aCloudPill.mWidth > 0)
	{
		std::string aCloudLabel;
		bool aCloudActive = false;
		if (!RelayOnline::HasCloudSaveKey())
		{
			aCloudLabel = mApp->GetString("RELAY_CLOUD_STATUS_UNBOUND", "Cloud Save: Off");
		}
		else if (!mCloudAuthError.empty())
		{
			aCloudLabel = mApp->GetString("RELAY_CLOUD_STATUS_INVALID", "Cloud Save: Invalid Key");
		}
		else
		{
			const auto& cached = RelayOnline::CachedCloudAuth();
			const int used = cached && cached->valid ? static_cast<int>(cached->slots.size()) : 0;
			const int maxSlots = cached && cached->valid && cached->maxSlots > 0 ? cached->maxSlots : 3;
			aCloudLabel = std::vformat(mApp->GetString("RELAY_CLOUD_STATUS_BOUND", "Cloud Save: On ({}/{})"),
				std::make_format_args(used, maxSlots));
			aCloudActive = true;
		}
		DrawMiniPillButton(g, aCloudPill, aCloudLabel, aCloudActive, aCloudPill.Contains(aMouseX, aMouseY), !mApp->mRelay);
	}
#endif

	// 2. Middle recessed dark room list container.
	const Rect aListBox(aLeft, GetTop() + 54, aWidth, 162);
	BattleHud::DrawBeveledRect(g, aListBox.mX, aListBox.mY, aListBox.mWidth, aListBox.mHeight, 2, Color(24, 18, 14, 190));
	BattleHud::DrawBeveledOutline(g, aListBox.mX, aListBox.mY, aListBox.mWidth, aListBox.mHeight, 2, Color(165, 140, 115, 95));

	// Fixed table header row.
	const int aHeaderY = aListBox.mY + 15;
	const int aRowLeft = aLeft + 6;
	const int aRowW = aWidth - 12;
	const int aColNameW = aRowW * 30 / 100;
	const int aColHostW = aRowW * 20 / 100;
	const int aColInfoX = aRowLeft + aColNameW + aColHostW;
	DrawClippedLine(g, mApp->GetString("RELAY_LOBBY_COL_ROOM", "Room"), FONT_BRIANNETOD12, Gold, aRowLeft + 6, aHeaderY, aColNameW - 8);
	DrawClippedLine(g, mApp->GetString("RELAY_LOBBY_COL_HOST", "Host"), FONT_BRIANNETOD12, Gold, aRowLeft + aColNameW, aHeaderY, aColHostW - 6);
	DrawClippedLine(g, mApp->GetString("RELAY_LOBBY_COL_INFO", "Players / Mode"), FONT_BRIANNETOD12, Gold, aColInfoX, aHeaderY, 110);
	PvzpDrawString(g, mApp->GetString("RELAY_LOBBY_COL_ACTIONS", "Actions"), aRowLeft + aRowW - 58, aHeaderY, FONT_BRIANNETOD12, Gold, DS_ALIGN_CENTER);
	{
		Graphics divG(*g);
		divG.SetColor(Color(165, 140, 115, 65));
		divG.FillRect(aListBox.mX + 6, aListBox.mY + 19, aListBox.mWidth - 12, 1);
	}

	auto aHint = mApp->GetString("RELAY_ROOMS_FALLBACK", "Create a room or enter the host's address.");
#ifdef PVZ_RELAY_ONLINE
	if (mBrowseOnline)
		aHint = mOnlineServer.address.empty()
			? std::string{} : mApp->GetString("RELAY_ONLINE_ROOM_HINT", "Create a room or join from an invitation.");
#endif

	if (mRooms.empty())
	{
		PvzpDrawString(g, mApp->GetString("RELAY_ROOMS_NONE", "No rooms found"), aCenter, aListBox.mY + 76,
			FONT_DWARVENTODCRAFT18, Parchment, DS_ALIGN_CENTER);
		PvzpDrawString(g, aHint, aCenter, aListBox.mY + 100, FONT_BRIANNETOD12, Gold, DS_ALIGN_CENTER);
	}
	else
	{
		const int aStart = mRoomPage * RoomRowCount;
		const int aEnd = std::min(aStart + RoomRowCount, static_cast<int>(mRooms.size()));
		for (int i = aStart; i < aEnd; ++i)
		{
			const int rowIdx = i - aStart;
			const auto& aRoom = mRooms[i];
			const auto& aButton = *mRoomRows[rowIdx];
			const Rect aRow(aButton.mX, aButton.mY, aButton.mWidth, aButton.mHeight);
			const bool isSelected = aRoom.id == mSelectedRoomId && aRoom.address == mSelectedRoomAddress;
			BattleHud::DrawBeveledRect(g, aRow.mX, aRow.mY, aRow.mWidth, aRow.mHeight, 1,
				isSelected || aButton.mIsOver ? Color(68, 62, 36, 225) : Color(40, 30, 22, 200));
			if (isSelected)
				BattleHud::DrawBeveledOutline(g, aRow.mX, aRow.mY, aRow.mWidth, aRow.mHeight, 1, BattleHud::COLOR_BOSS_TICK);

			const int aTextY = aRow.mY + 18;
			const auto aDefaultName = aRoom.crossNetwork ? mApp->GetString("RELAY_ROOM_WAN", "Online Room")
				: mApp->GetString("RELAY_ROOM_DEFAULT_NAME", "LAN Room");
			const auto aName = aRoom.name.empty() ? aDefaultName : aRoom.name;
			const auto aHost = aRoom.host.empty() ? mApp->GetString("RELAY_ROOM_DEFAULT_PLAYER", "Player") : aRoom.host;
			DrawClippedLine(g, aName, FONT_DWARVENTODCRAFT15, Parchment, aRow.mX + 6, aTextY, aColNameW - 10);
			DrawClippedLine(g, aHost, FONT_BRIANNETOD12, Gold, aRow.mX + aColNameW, aTextY, aColHostW - 6);

			const auto aLock = aRoom.locked ? mApp->GetString("RELAY_ROOM_LOCKED", "Locked")
				: mApp->GetString("RELAY_ROOM_OPEN", "Open");
			const std::string aModeStr = aRoom.crossNetwork ? aDefaultName : RelayDifficultyName(*mApp, aRoom.difficulty);
			const std::string aDetails = std::format("{}/{} {} {}", aRoom.occupied, aRoom.capacity, aModeStr, aLock);
			const Rect aJoinRect = RoomRowJoinRect(rowIdx);
			const Rect aWatchRect = RoomRowWatchRect(rowIdx);
			DrawClippedLine(g, aDetails, FONT_BRIANNETOD12, Gold, aColInfoX, aTextY, std::max(20, aJoinRect.mX - aColInfoX - 6));

			const bool canJoin = !aRoom.started && aRoom.occupied < aRoom.capacity;
			const std::string aJoinLabel = aRoom.locked
				? mApp->GetString("RELAY_LOBBY_ENTER_PASSWORD", "Password")
				: mApp->GetString("RELAY_LOBBY_QUICK_JOIN", "Join");
			DrawMiniPillButton(g, aJoinRect, aJoinLabel, canJoin && aJoinRect.Contains(aMouseX, aMouseY),
				aJoinRect.Contains(aMouseX, aMouseY), canJoin && !mApp->mRelay);
			DrawMiniPillButton(g, aWatchRect, mApp->GetString("RELAY_ROOM_WATCH_JOIN", "Spectate"),
				false, aWatchRect.Contains(aMouseX, aMouseY), !mApp->mRelay);
		}
	}

	// List footer bar: hint on left, page indicator in center, compact Refresh button on right.
	const int aFooterY = aListBox.mY + aListBox.mHeight - 7;
	const Rect aRefreshRect = LobbyRefreshPillRect();
	DrawClippedLine(g, mApp->GetString("RELAY_LOBBY_ROW_HINT", "Click Join or Spectate directly on a room"),
		FONT_BRIANNETOD12, Color(185, 165, 145), aListBox.mX + 8, aFooterY, aRefreshRect.mX - aListBox.mX - 16);
	if (static_cast<int>(mRooms.size()) > RoomRowCount)
	{
		const int aPage = mRoomPage + 1;
		const int aPages = (static_cast<int>(mRooms.size()) + RoomRowCount - 1) / RoomRowCount;
		PvzpDrawString(g, std::format("{}/{}", aPage, aPages), aCenter, aFooterY, FONT_BRIANNETOD12, Gold, DS_ALIGN_CENTER);
	}
	DrawMiniPillButton(g, aRefreshRect, mApp->GetString("RELAY_LOBBY_REFRESH", "Refresh"),
		false, aRefreshRect.Contains(aMouseX, aMouseY), !mApp->mRelay);

	std::string aNotice = mApp->mRelayLobbyNotice;
	bool isError = !aNotice.empty();
	if (mLeavingRoom)
	{
		aNotice = mApp->GetString("RELAY_MATCH_ENDING", "Leaving the room...");
		isError = false;
	}
	else if (mApp->mRelay)
	{
		aNotice = mApp->GetString("RELAY_CONNECTING", "Connecting to server...");
		isError = false;
	}
	else if (!isError)
	{
		const auto* aSelected = SelectedRoom();
		if (aSelected && aSelected->occupied >= aSelected->capacity)
			aNotice = RelayRoomError(*mApp, "FULL");
#ifdef PVZ_RELAY_ONLINE
		else if (mBrowseOnline && mPublicUnavailable && mPublicError != "NO_SERVER" && !mPublicError.empty())
		{
			aNotice = RelayServerError(*mApp, mPublicError);
			isError = mPublicError != "LOCAL_PERMISSION_PENDING" && mPublicError != "CHECKING_SERVER" &&
				mPublicError != "FETCHING_OFFICIAL_LIST";
			const auto aName = mOnlineServer.Label();
			if (isError && !aName.empty())
				aNotice = std::vformat(mApp->GetString("RELAY_ONLINE_NODE_FAILURE", "{}: {}"),
					std::make_format_args(aName, aNotice));
		}
#endif
	}
	if (!aNotice.empty())
		DrawClippedLine(g, aNotice, FONT_BRIANNETOD12, isError ? ErrorColor : Gold, aLeft, GetTop() + 230, aWidth);
}

void RelayLobbyDialog::DrawWaitingRoom(Graphics* g, const Rect& thePanel, const RoomInfo& theRoom)
{
	if (const auto* aMember = SeatMember(theRoom, mInspectedSeat);
		mShowingProfile && aMember && aMember->id == mInspectedMember)
	{
		DrawMemberProfile(g, thePanel, *aMember);
		return;
	}

	const auto aLeft = thePanel.mX + 13;
	const auto aCenter = thePanel.mX + thePanel.mWidth / 2;
	int aHeaderWidth = mAvatarButton->mX - aLeft - 8;
#ifdef PVZ_RELAY_ONLINE
	const bool isOnline = !theRoom.serverAddress.empty();
	if (isOnline)
		aHeaderWidth = mCopyInviteButton->mX - aLeft - 8;
#endif
	const auto aDefaultName = theRoom.crossNetwork ? mApp->GetString("RELAY_ROOM_WAN", "Online Room")
		: mApp->GetString("RELAY_ROOM_DEFAULT_NAME", "LAN Room");
	const auto aName = theRoom.name.empty() ? aDefaultName : theRoom.name;
	DrawClippedLine(g, aName, FONT_DWARVENTODCRAFT18, Parchment, aLeft, thePanel.mY + 24, aHeaderWidth);
	const auto aDifficulty = RelayDifficultyName(*mApp, theRoom.difficulty);
	const auto aLocked = theRoom.locked ? mApp->GetString("RELAY_ROOM_LOCKED", "Locked")
		: mApp->GetString("RELAY_ROOM_OPEN", "Open");
	const auto aPort = mApp->GetString("RELAY_PORT", "Port");
	std::vector<std::string> aPills{
		std::format("{}/{}", theRoom.members.size(), theRoom.capacity),
		aDifficulty,
		aLocked
	};
#ifdef PVZ_RELAY_ONLINE
	if (isOnline && !mOnlineServer.Label().empty())
		aPills.push_back(std::string(mOnlineServer.Label()));
	else
#endif
		aPills.push_back(std::format("{} {}", aPort, theRoom.port));
	int aPillX = aLeft;
	const int aPillMaxX = aLeft + aHeaderWidth;
#ifdef PVZ_RELAY_ONLINE
	if (theRoom.cloudRoomState.isResumedRoom)
	{
		const RelayCloudSaveLayout::Box panelBox{thePanel.mX, thePanel.mY, thePanel.mWidth, thePanel.mHeight};
		const auto bar = RelayCloudSaveLayout::ComputeWaitingRoomCloudBar(panelBox, !theRoom.cloudRoomState.missingExtensions.empty());
		const int mx = mWidgetManager ? mWidgetManager->mLastMouseX - mX : -1;
		const int my = mWidgetManager ? mWidgetManager->mLastMouseY - mY : -1;
		BattleHud::DrawBeveledRect(g, bar.banner.x, bar.banner.y, bar.banner.w, bar.banner.h, 1, Color(34, 48, 28, 225));
		BattleHud::DrawBeveledOutline(g, bar.banner.x, bar.banner.y, bar.banner.w, bar.banner.h, 1, BattleHud::COLOR_BOSS_TICK);
		const std::string aCode = !theRoom.cloudRoomState.resumeSaveCode.empty()
			? theRoom.cloudRoomState.resumeSaveCode : theRoom.cloudSaveCode;
		const std::string aBannerText = std::vformat(
			mApp->GetString("RELAY_CLOUD_RESUMED_BANNER", "Cloud Resume · {} · Stage {}/{} · Mowers {}/{} · Code: {}"),
			std::make_format_args(aDifficulty, theRoom.cloudRoomState.resumeStageIndex,
				theRoom.cloudRoomState.resumeTotalStages, theRoom.cloudRoomState.resumeMowersRemaining,
				theRoom.cloudRoomState.resumeMowersTotal, aCode));
		DrawClippedLine(g, aBannerText, FONT_BRIANNETOD12, Parchment, bar.banner.x + 6, bar.banner.y + 14,
			std::max(40, bar.copyCodePill.x - bar.banner.x - 10));
		const bool copied = SDL_GetTicks() < mCopySaveCodeFeedbackUntil;
		const std::string copyLabel = copied
			? mApp->GetString("RELAY_CLOUD_COPIED", "Copied")
			: mApp->GetString("RELAY_CLOUD_COPY_CODE", "Copy Code");
		DrawMiniPillButton(g, Rect(bar.copyCodePill.x, bar.copyCodePill.y, bar.copyCodePill.w, bar.copyCodePill.h),
			copyLabel, copied, bar.copyCodePill.Contains(mx, my), !aCode.empty());
	}
	else
#endif
	for (const auto& aPill : aPills)
	{
		const int aPillW = FONT_BRIANNETOD12->StringWidth(aPill) + 12;
		if (aPillX + aPillW > aPillMaxX)
			break;
		BattleHud::DrawBeveledRect(g, aPillX, thePanel.mY + 31, aPillW, 17, 1, Color(24, 18, 14, 200));
		BattleHud::DrawBeveledOutline(g, aPillX, thePanel.mY + 31, aPillW, 17, 1, Color(165, 140, 115, 95));
		PvzpDrawString(g, aPill, aPillX + aPillW / 2, thePanel.mY + 43, FONT_BRIANNETOD12, Gold, DS_ALIGN_CENTER);
		aPillX += aPillW + 5;
	}
	for (int i = 0; i < theRoom.capacity && i < MaxSeats; ++i)
		DrawRoomSeat(g, theRoom, *mSeatButtons[i], i + 1);
	const int observerOffset = theRoom.observerSeatsAvailable ? ObserverRowsHeight : 0;
	if (theRoom.observerSeatsAvailable)
	{
		for (int i = 0; i < static_cast<int>(theRoom.observers.size()); ++i)
		{
			auto& button = *mObserverButtons[i];
			const auto& observer = theRoom.observers[i];
			const Rect tile(button.mX, button.mY, button.mWidth, button.mHeight);
			const int number = i + 1;
			const auto title = std::vformat(mApp->GetString("RELAY_ROOM_WATCH_SEAT", "Spectator {}"), std::make_format_args(number));
			if (!button.mDisabled)
			{
				DrawStoneButton(g, tile.mX, tile.mY, tile.mWidth, tile.mHeight, button.IsButtonDown(), button.mIsOver, title);
				continue;
			}
			DrawRoomPanel(g, tile, theRoom.observerSeat == i + 1 ? Color(75, 84, 43) : Color(60, 43, 31));
			const auto label = observer.id ? PlayerName(*mApp, observer) : mApp->GetString("RELAY_LOBBY_EMPTY_SEAT", "Empty");
			DrawClippedLine(g, title + "  " + label, FONT_BRIANNETOD16, observer.online ? Parchment : Gold,
				tile.mX + 9, tile.mY + 23, tile.mWidth - 18);
		}
	}

	std::string aPrompt;
	if (mLeavingRoom)
		aPrompt = mApp->GetString("RELAY_MATCH_ENDING", "Leaving the room...");
	else if (!mApp->mRelay->IsRoomConnected())
		aPrompt = mApp->GetString("RELAY_MATCH_PICK_RECONNECT", "Reconnecting to the room...");
	else if (theRoom.coopRole == RelayCoop::Role::P2 && theRoom.phase != 'W')
		aPrompt = CoopPhaseLabel(*mApp, *mApp->mRelay);
	else if (theRoom.coopIncoming)
	{
		const auto inviter = std::ranges::find(theRoom.members, theRoom.coopIncoming, &RelayClient::RoomMember::id);
		if (inviter != theRoom.members.end())
		{
			const auto name = PlayerName(*mApp, *inviter);
			aPrompt = std::vformat(mApp->GetString("RELAY_ROOM_COOP_RECEIVED", "{} invites you to share a seat."),
				std::make_format_args(name));
		}
		else if (const auto observer = std::ranges::find(theRoom.observers, theRoom.coopIncoming, &RelayClient::RoomMember::id);
			observer != theRoom.observers.end())
		{
			const auto name = PlayerName(*mApp, *observer);
			aPrompt = std::vformat(mApp->GetString("RELAY_ROOM_WATCH_REQUESTED", "{} asks to join your seat as 2P."),
				std::make_format_args(name));
		}
	}
	else if (theRoom.coopOutgoing)
		aPrompt = mApp->GetString("RELAY_ROOM_COOP_SENT", "Waiting for your co-op partner...");
	else if (theRoom.coopRole == RelayCoop::Role::P2)
		aPrompt = mApp->GetString("RELAY_ROOM_COOP_GUEST_WAIT", "Your 1P partner controls this seat.");
	else if (theRoom.observerSeat)
		aPrompt = mApp->GetString("RELAY_ROOM_WATCH_WAIT", "Spectating. The lawn opens when the match starts.");
	else if (mConfirmKick)
		aPrompt = mApp->GetString("RELAY_ROOM_KICK_CONFIRM", "Remove this player from the room?");
	else if (theRoom.swapFrom == theRoom.self && theRoom.swapTo)
		aPrompt = mApp->GetString("RELAY_ROOM_SWAP_SENT", "Waiting for a reply to your swap request.");
	else if (theRoom.swapTo == theRoom.self && theRoom.swapFrom)
	{
		const auto* aRequester = SeatMember(theRoom, theRoom.swapFrom);
		if (aRequester)
		{
			const auto aRequesterName = PlayerName(*mApp, *aRequester);
			aPrompt = std::vformat(mApp->GetString("RELAY_ROOM_SWAP_RECEIVED", "{} wants to swap seats with you."),
				std::make_format_args(aRequesterName));
		}
	}
	else if (const auto* aMember = SeatMember(theRoom, mInspectedSeat))
		aPrompt = PlayerName(*mApp, *aMember);
	else if (theRoom.self == theRoom.host)
		aPrompt = mApp->GetString("RELAY_ROOM_START_RULE", "Start when all teammates are online and ready.");
	else if (const auto* aSelf = SeatMember(theRoom, theRoom.self); aSelf && aSelf->ready)
		aPrompt = mApp->GetString("RELAY_ROOM_WAIT_HOST", "Waiting for the host to start the match...");
	else
		aPrompt = mApp->GetString("RELAY_ROOM_READY_HINT", "Ready up when you are ready to play.");

	if (!theRoom.cloudRoomState.missingExtensions.empty())
	{
		const int boxY = thePanel.mY + 234 + observerOffset;
		const int boxW = thePanel.mWidth - 26;
		BattleHud::DrawBeveledRect(g, aLeft, boxY, boxW, 38, 1, Color(78, 22, 22, 230));
		BattleHud::DrawBeveledOutline(g, aLeft, boxY, boxW, 38, 1, Color(235, 95, 85, 220));
		std::string details;
		for (const auto& miss : theRoom.cloudRoomState.missingExtensions)
		{
			if (!details.empty())
				details += "  |  ";
			std::string plants;
			for (int slot : miss.missingSlots)
			{
				if (!plants.empty())
					plants += ", ";
				plants += ExtensionSlotDisplayName(*mApp, slot);
			}
			const std::string pName = miss.isCoopPartner ? (miss.playerName + "(2P)") : miss.playerName;
			details += std::format("{}: {}", pName, plants);
		}
		DrawClippedLine(g, mApp->GetString("RELAY_CLOUD_MISSING_EXT_HEADER", "Missing extra plants (Start blocked):"),
			FONT_BRIANNETOD12, Color(255, 190, 180), aLeft + 6, boxY + 14, boxW - 12);
		DrawClippedLine(g, details, FONT_BRIANNETOD12, Color(255, 225, 215), aLeft + 6, boxY + 31, boxW - 12);
		return;
	}
	if (!aPrompt.empty())
	{
		const int aPromptWidth = FONT_BRIANNETOD16->StringWidth(aPrompt);
		const int aTextLeft = std::max(aLeft, aCenter - aPromptWidth / 2);
		DrawClippedLine(g, aPrompt, FONT_BRIANNETOD16, Gold, aTextLeft, thePanel.mY + 243 + observerOffset, aCenter + thePanel.mWidth / 2 - 13 - aTextLeft);
	}
	const auto& aNotice = mRoomStatus.empty() ? mApp->mRelayLobbyNotice : mRoomStatus;
	if (aNotice.empty() && theRoom.phase == 'W' && !mLeavingRoom && mApp->mRelay->IsRoomConnected() &&
		std::ranges::any_of(theRoom.members, [&](const auto& member) { return CanInviteCoop(theRoom, &member); }))
	{
		PvzpDrawString(g, theRoom.observerSeat ? mApp->GetString("RELAY_ROOM_WATCH_HINT", "Select a player to request co-op.")
			: mApp->GetString("RELAY_ROOM_COOP_HINT", "Select a portrait to invite a co-op partner."),
			aCenter, thePanel.mY + 264 + observerOffset, FONT_BRIANNETOD12, Gold, DS_ALIGN_CENTER);
	}
	else if (aNotice.empty() && !theRoom.observerSeat && theRoom.phase == 'W' && !mLeavingRoom && !mConfirmKick && !mInspectedSeat &&
		!theRoom.swapFrom && theRoom.coopRole != RelayCoop::Role::P2 && mApp->mRelay->IsRoomConnected() &&
		std::ranges::any_of(theRoom.members, [&](const auto& member) { return member.seat != theRoom.self && member.online; }))
	{
		PvzpDrawString(g, mApp->GetString("RELAY_ROOM_SWAP_HINT", "Select a teammate's seat to request a swap."),
			aCenter, thePanel.mY + 264 + observerOffset, FONT_BRIANNETOD12, Gold, DS_ALIGN_CENTER);
	}
	else
		PvzpDrawString(g, aNotice, aCenter, thePanel.mY + 264 + observerOffset, FONT_BRIANNETOD12, ErrorColor, DS_ALIGN_CENTER);
}

void RelayLobbyDialog::DrawMemberProfile(Graphics* g, const Rect& thePanel, const RelayClient::RoomMember& theMember)
{
	const int aCenter = thePanel.mX + thePanel.mWidth / 2;
	PvzpDrawString(g, mApp->GetString("RELAY_ROOM_PLAYER_PROFILE", "Player Profile"), aCenter, thePanel.mY + 35,
		FONT_DWARVENTODCRAFT18, Gold, DS_ALIGN_CENTER);
	const Rect aPortrait(aCenter - 61, thePanel.mY + 53, 122, 122);
	DrawRoomPanel(g, aPortrait, Color(52, 60, 34));
	mApp->mReanimatorCache->DrawRelayAvatar(g, Rect(aPortrait.mX + 10, aPortrait.mY + 10, 102, 102), theMember.avatar);

	const auto aName = PlayerName(*mApp, theMember);
	const int aLeft = thePanel.mX + 16;
	const int aTextLeft = std::max(aLeft, aCenter - FONT_DWARVENTODCRAFT18->StringWidth(aName) / 2);
	DrawClippedLine(g, aName, FONT_DWARVENTODCRAFT18, Parchment, aTextLeft, thePanel.mY + 209,
		thePanel.mX + thePanel.mWidth - 16 - aTextLeft);
}

void RelayLobbyDialog::DrawRoomSeat(Graphics* g, const RoomInfo& theRoom, const LawnStoneButton& theTile, int theSeat)
{
	const auto* aMember = SeatMember(theRoom, theSeat);
	const bool isSelf = theSeat == theRoom.self;
	const bool isHost = theSeat == theRoom.host;
	const bool isSelected = theSeat == mInspectedSeat;
	const Rect aTile(theTile.mX, theTile.mY, theTile.mWidth, theTile.mHeight);
	const Color aBg = !aMember ? Color(24, 18, 14, 170)
		: (isSelected || theTile.mIsOver) ? Color(78, 70, 38, 230)
		: isSelf ? Color(48, 56, 34, 225) : Color(42, 31, 22, 215);
	const Color aBorder = (isSelected || mSeatCursor == theSeat) ? BattleHud::COLOR_BOSS_TICK
		: isSelf ? BattleHud::COLOR_PLANT_HP_HIGH : Color(165, 140, 115, 100);
	BattleHud::DrawBeveledRect(g, aTile.mX, aTile.mY, aTile.mWidth, aTile.mHeight, 2, aBg);
	BattleHud::DrawBeveledOutline(g, aTile.mX, aTile.mY, aTile.mWidth, aTile.mHeight, 2, aBorder);
	if (!aMember)
	{
		PvzpDrawString(g, std::vformat(mApp->GetString("RELAY_ROOM_SEAT", "Seat {}"), std::make_format_args(theSeat)),
			aTile.mX + 10, aTile.mY + 18, FONT_BRIANNETOD12, Gold, DS_ALIGN_LEFT);
		if (theRoom.cloudRoomState.isResumedRoom)
		{
			const auto* preview = FindSeatPreview(theRoom.cloudRoomState, theSeat);
			if (!preview)
			{
				PvzpDrawString(g, mApp->GetString("RELAY_CLOUD_SEAT_UNAVAILABLE", "Unavailable in this save"),
					aTile.mX + aTile.mWidth / 2, aTile.mY + 42, FONT_BRIANNETOD12, Color(145, 130, 120), DS_ALIGN_CENTER);
				return;
			}
			std::string origOwner = preview->lastNickname.empty()
				? mApp->GetString("RELAY_ROOM_DEFAULT_PLAYER", "Player") : preview->lastNickname;
			if (!preview->coopPartnerNickname.empty())
				origOwner += std::vformat(mApp->GetString("RELAY_CLOUD_SEAT_COOP_TAG", " (+2P {})"),
					std::make_format_args(preview->coopPartnerNickname));
			const std::string line1 = std::vformat(mApp->GetString("RELAY_CLOUD_SEAT_ORIGINAL", "Original: {}"),
				std::make_format_args(origOwner));
			const std::string hexSummary = FormatSeatCoreHexes(*mApp, preview->coreHexes);
			std::string line2 = std::vformat(mApp->GetString("RELAY_CLOUD_SEAT_BUILD", "Lv.{} · {} slots"),
				std::make_format_args(preview->level, preview->cardSlotLimit));
			if (!hexSummary.empty())
				line2 += " · " + hexSummary;
			DrawClippedLine(g, line1, FONT_BRIANNETOD12, Color(210, 195, 165, 210), aTile.mX + 10, aTile.mY + 38, aTile.mWidth - 20);
			DrawClippedLine(g, line2, FONT_BRIANNETOD12, Color(180, 170, 145, 200), aTile.mX + 10, aTile.mY + 55, aTile.mWidth - 20);
			return;
		}
		PvzpDrawString(g, mApp->GetString("RELAY_ROOM_CLICK_MOVE", "Click to move here"),
			aTile.mX + aTile.mWidth / 2, aTile.mY + 42, FONT_BRIANNETOD12, Color(185, 165, 145), DS_ALIGN_CENTER);
		return;
	}
	if (theRoom.swapFrom == theRoom.self && theRoom.swapTo == theSeat)
	{
		BattleHud::DrawBeveledRect(g, aTile.mX + 4, aTile.mY + aTile.mHeight - 16, aTile.mWidth - 8, 13, 1, Color(76, 54, 24, 220));
		PvzpDrawString(g, mApp->GetString("RELAY_ROOM_SWAP_SENT", "Swap requested..."),
			aTile.mX + aTile.mWidth / 2, aTile.mY + aTile.mHeight - 6, FONT_BRIANNETOD12, BattleHud::COLOR_BOSS_TICK, DS_ALIGN_CENTER);
	}
	const int anAvatarWidth = 32;
	const bool paired = aMember && aMember->coopPartner;
	const Rect aPortrait(aTile.mX + 7, aTile.mY + 5, anAvatarWidth, paired ? 30 : anAvatarWidth);
	const auto drawAvatar = [&](const Rect& rect, int avatar, std::string_view role, bool online) {
		DrawRoomPanel(g, rect, Color(46, 42, 26));
		if (avatar >= 0)
			mApp->mReanimatorCache->DrawRelayAvatar(g, Rect(rect.mX + 3, rect.mY + 1, rect.mWidth - 6,
				paired ? rect.mHeight - 7 : rect.mHeight - 3), avatar);
		if (!role.empty())
			PvzpDrawString(g, std::string(role), rect.mX + rect.mWidth / 2, rect.mY + rect.mHeight - 1,
				FONT_BRIANNETOD12, online ? Parchment : ErrorColor, DS_ALIGN_CENTER);
	};
	drawAvatar(aPortrait, aMember ? aMember->avatar : -1,
		paired ? mApp->GetString("RELAY_ROOM_COOP_P1", "1P") : "", aMember && aMember->online);
	if (paired)
		drawAvatar(Rect(aPortrait.mX + anAvatarWidth + 2, aPortrait.mY, anAvatarWidth, aPortrait.mHeight),
			aMember->coopPartner->avatar, mApp->GetString("RELAY_ROOM_COOP_P2", "2P"), aMember->coopPartner->online);

	const int aLeft = aPortrait.mX + (paired ? 2 * anAvatarWidth + 2 : anAvatarWidth) + 9;
	const int aRight = aTile.mX + aTile.mWidth - 7;
	const auto aSeatName = std::vformat(mApp->GetString("RELAY_ROOM_SEAT", "Seat {}"),
		std::make_format_args(theSeat));
	const bool isSelfPrimary = isSelf && theRoom.coopRole != RelayCoop::Role::P2;
	const auto aRole = isHost ? (isSelfPrimary ? mApp->GetString("RELAY_LOBBY_HOST", "Host (you)")
		: mApp->GetString("RELAY_ROOM_HOST", "Host")) : isSelfPrimary ? mApp->GetString("RELAY_ROOM_YOU", "You") : "";
	const auto aState = !aMember ? mApp->GetString("RELAY_ROOM_CLICK_MOVE", "Click to move here")
		: !aMember->online ? mApp->GetString("RELAY_ROOM_OFFLINE", "Disconnected")
		: paired && aMember->coopPartner->takeover ? mApp->GetString("RELAY_ROOM_COOP_TAKEOVER", "1P in control")
		: paired && !aMember->coopPartner->online ? mApp->GetString("RELAY_ROOM_COOP_OFFLINE", "2P offline")
		: isHost ? mApp->GetString("RELAY_ROOM_ONLINE", "Online")
		: aMember->ready ? mApp->GetString("RELAY_ROOM_READY", "Ready")
		: mApp->GetString("RELAY_ROOM_NOT_READY", "Not ready");
	const int aStateWidth = FONT_BRIANNETOD12->StringWidth(aState);
	DrawClippedLine(g, aRole.empty() ? aSeatName : std::format("{}  {}", aSeatName, aRole),
		FONT_BRIANNETOD12, Gold, aLeft, aTile.mY + 15, aRight - aLeft - aStateWidth - 8);
	DrawClippedLine(g, aState, FONT_BRIANNETOD12, (aMember && aMember->online && (isHost || aMember->ready)) ? Moss : Gold,
		aRight - aStateWidth, aTile.mY + 15, aStateWidth);
	auto aName = aMember ? PlayerName(*mApp, *aMember) : mApp->GetString("RELAY_LOBBY_EMPTY_SEAT", "Empty");
	if (paired)
		aName += " / " + aMember->coopPartner->name;
	DrawClippedLine(g, aName, FONT_DWARVENTODCRAFT15, Parchment, aLeft, aTile.mY + 33, aRight - aLeft);

	if (theRoom.cloudRoomState.isResumedRoom)
	{
		if (const auto* preview = FindSeatPreview(theRoom.cloudRoomState, theSeat))
		{
			const std::string hexSummary = FormatSeatCoreHexes(*mApp, preview->coreHexes);
			std::string buildLine = std::vformat(mApp->GetString("RELAY_CLOUD_SEAT_BUILD", "Lv.{} · {} slots"),
				std::make_format_args(preview->level, preview->cardSlotLimit));
			if (!hexSummary.empty())
				buildLine += " · " + hexSummary;
			DrawClippedLine(g, buildLine, FONT_BRIANNETOD12, Moss, aTile.mX + 7, aTile.mY + 56, aRight - (aTile.mX + 7));
			return;
		}
	}
	if (!aMember || !aMember->seatModifiers)
		return;
	const auto& aModifiers = *aMember->seatModifiers;
	const bool isStandard = aModifiers.budgetMult == 1.0 && aModifiers.eliteWeightMult == 1.0 &&
		aModifiers.bonusSun == 0 && aModifiers.seedCooldownReduction == 0.0;
	const bool isLast = std::ranges::none_of(theRoom.members, [theSeat](const auto& member) { return member.seat > theSeat; });
	const int aLabelLeft = aTile.mX + 7;
	const int aLabelWidth = aRight - aLabelLeft;
	if (isLast && isStandard)
	{
		DrawClippedLine(g, mApp->GetString("RELAY_ROOM_SEAT_MODIFIERS_ANCHOR", "Anchor / Standard 1.0x"),
			FONT_BRIANNETOD12, Parchment, aLabelLeft, aTile.mY + 55, aLabelWidth);
		return;
	}

	const auto aMultiplier = [](double value) {
		auto aNumber = std::format("{}", value);
		if (aNumber.find_first_of(".e") == std::string::npos)
			aNumber += ".0";
		return aNumber;
	};
	const auto aBudget = aMultiplier(aModifiers.budgetMult);
	const auto anElite = aMultiplier(aModifiers.eliteWeightMult);
	const auto aPressure = std::vformat(mApp->GetString("RELAY_ROOM_SEAT_MODIFIERS_PRESSURE", "Mobs {}x  Elite {}x"),
		std::make_format_args(aBudget, anElite));
	DrawClippedLine(g, aPressure, FONT_BRIANNETOD12, Parchment, aLabelLeft, aTile.mY + 48, aLabelWidth);

	std::string aBonus;
	if (aModifiers.bonusSun > 0)
		aBonus = std::vformat(mApp->GetString("RELAY_ROOM_SEAT_MODIFIERS_SUN", "+{} sun"),
			std::make_format_args(aModifiers.bonusSun));
	if (aModifiers.seedCooldownReduction > 0.0)
	{
		if (!aBonus.empty())
			aBonus += "  ";
		const auto aPercent = std::format("{:.8g}", aModifiers.seedCooldownReduction * 100.0);
		aBonus += std::vformat(mApp->GetString("RELAY_ROOM_SEAT_MODIFIERS_COOLDOWN", "CD-{}%"),
			std::make_format_args(aPercent));
	}
	if (!aBonus.empty())
		DrawClippedLine(g, aBonus, FONT_BRIANNETOD12, Parchment, aLabelLeft, aTile.mY + 62, aLabelWidth);
}

const RelayLobbyDialog::RoomInfo* RelayLobbyDialog::WaitingRoom() const
{
	if (!mApp->mRelay || !mApp->mRelay->IsRoom())
		return nullptr;
	const auto& aRoom = mApp->mRelay->GetRoom();
	return aRoom.capacity > 0 ? &aRoom : nullptr;
}

const RelayLobbyDialog::RoomListing* RelayLobbyDialog::SelectedRoom() const
{
	const auto aRoom = std::find_if(mRooms.begin(), mRooms.end(),
		[this](const RoomListing& theRoom) { return theRoom.id == mSelectedRoomId && theRoom.address == mSelectedRoomAddress; });
	return aRoom == mRooms.end() ? nullptr : &*aRoom;
}

void RelayLobbyDialog::UpdateRoomControls()
{
	const auto* aRoom = WaitingRoom();
	const auto* aListing = SelectedRoom();
	const auto* aMember = aRoom ? SeatMember(*aRoom, mInspectedSeat) : nullptr;
	const bool hasSelection = aMember && aMember->id == mInspectedMember;
	const bool isViewingProfile = hasSelection && mShowingProfile;
	const int aOffset = mRoomPage * RoomRowCount;
	const bool isInRoom = aRoom != nullptr;
	const bool isObserver = isInRoom && aRoom->observerSeat != 0;
	const bool isPartner = isInRoom && aRoom->coopRole == RelayCoop::Role::P2;
	const bool isHost = isInRoom && !isPartner && aRoom->self == aRoom->host;
	const bool isConnected = !mLeavingRoom && isInRoom && mApp->mRelay->IsRoomConnected() && aRoom->phase == 'W';
	const bool isBrowsing = !mApp->mRelay && !mAvatarPickerOpen;
	const bool canJoin = aListing && !aListing->started && aListing->occupied < aListing->capacity;
	const bool isLoading = mApp->mRelay && !isInRoom;
	const bool hasPages = static_cast<int>(mRooms.size()) > RoomRowCount;
	const int aLeft = GetLeft() + 18;
	const int aWidth = GetWidth() - 36;
	const int aButtonHeight = IMAGE_BUTTON_LEFT->mHeight;
	const int aCapW = IMAGE_BUTTON_LEFT->mWidth + IMAGE_BUTTON_RIGHT->mWidth;
	const int aMidW = std::max(1, IMAGE_BUTTON_MIDDLE->mWidth);
	const int aMaxTripleW = (aWidth - 2 * 10) / 3;
	const int aTripleW = aCapW + std::max(0, (aMaxTripleW - aCapW) / aMidW) * aMidW;
	const int aCenterBtnX = aLeft + (aWidth - aTripleW) / 2;
	const int aRightBtnX = aLeft + aWidth - aTripleW;
	const int aLobbyActionY = GetTop() + 236;
	const int aRoomActionY = GetTop() + 202 + (isInRoom && aRoom->observerSeatsAvailable ? ObserverRowsHeight : 0);
	if (isInRoom)
	{
		const int anActionW = (aWidth - 3 * 8) / 4;
		mRoomButton->Resize(aLeft, aRoomActionY, anActionW, aButtonHeight);
		mProfileButton->Resize(aLeft + anActionW + 8, aRoomActionY, anActionW, aButtonHeight);
		mSeatActionButton->Resize(aLeft + 2 * (anActionW + 8), aRoomActionY, anActionW, aButtonHeight);
		mOtherSeatActionButton->Resize(aLeft + 3 * (anActionW + 8), aRoomActionY, anActionW, aButtonHeight);
	}
	else
	{
#ifdef PVZ_RELAY_ONLINE
		if (mBrowseOnline && mOnlineCloudSaveEnabled)
		{
			const int aQuadGap = 6;
			const int aMaxQuadW = (aWidth - 3 * aQuadGap) / 4;
			const int aQuadW = aCapW + std::max(0, (aMaxQuadW - aCapW) / aMidW) * aMidW;
			const int aStep = (aWidth - aQuadW) / 3;
			mRoomButton->Resize(aLeft, aLobbyActionY, aQuadW, aButtonHeight);
			mCloudResumeButton->Resize(aLeft + aStep, aLobbyActionY, aQuadW, aButtonHeight);
			mInviteButton->Resize(aLeft + 2 * aStep, aLobbyActionY, aQuadW, aButtonHeight);
			mServerButton->Resize(aLeft + aWidth - aQuadW, aLobbyActionY, aQuadW, aButtonHeight);
			mDirectButton->Resize(aRightBtnX, aLobbyActionY, aTripleW, aButtonHeight);
		}
		else
		{
			mRoomButton->Resize(aLeft, aLobbyActionY, aTripleW, aButtonHeight);
			mDirectButton->Resize(aRightBtnX, aLobbyActionY, aTripleW, aButtonHeight);
			mInviteButton->Resize(aCenterBtnX, aLobbyActionY, aTripleW, aButtonHeight);
			mServerButton->Resize(aRightBtnX, aLobbyActionY, aTripleW, aButtonHeight);
			mCloudResumeButton->Resize(0, 0, 0, 0);
		}
#else
		mRoomButton->Resize(aLeft, aLobbyActionY, aTripleW, aButtonHeight);
		mDirectButton->Resize(aRightBtnX, aLobbyActionY, aTripleW, aButtonHeight);
#endif
	}
	const int anAvatarY = GetTop() + 8;
	mAvatarButton->Move(mAvatarButton->mX, anAvatarY);
#ifdef PVZ_RELAY_ONLINE
	const bool isOnlineRoom = isInRoom && !aRoom->serverAddress.empty();
	const bool isResumedRoom = isInRoom && aRoom->cloudRoomState.isResumedRoom;
	const bool onlineBlocked = IsOnlineProtocolIncompatible() || IsOnlineHealthBlocked();
	const bool canCreate = !mBrowseOnline || (!mOnlineServer.address.empty() && !onlineBlocked);
	ShowButton(*mRoomButton, (isBrowsing || (isHost && !isResumedRoom)) && !isViewingProfile && !mAvatarPickerOpen,
		(isBrowsing && canCreate) || (isConnected && !isResumedRoom));
	ShowButton(*mCloudResumeButton, mBrowseOnline && mOnlineCloudSaveEnabled && !isInRoom && !mAvatarPickerOpen,
		isBrowsing && canCreate);
	ShowButton(*mDirectButton, !mBrowseOnline && !isInRoom && !mAvatarPickerOpen, isBrowsing);
	ShowButton(*mServerButton, mBrowseOnline && !isInRoom && !mAvatarPickerOpen, isBrowsing);
	ShowButton(*mInviteButton, mBrowseOnline && !isInRoom && !mAvatarPickerOpen, isBrowsing);
	ShowButton(*mCopyInviteButton, isOnlineRoom && !isViewingProfile && !mAvatarPickerOpen, isConnected);
	if (mBrowseModeButton)
		ShowButton(*mBrowseModeButton, false, false);
#else
	constexpr bool isOnlineRoom = false;
	constexpr bool onlineBlocked = false;
	ShowButton(*mRoomButton, (isBrowsing || isHost) && !isViewingProfile && !mAvatarPickerOpen, isBrowsing || isConnected);
	ShowButton(*mDirectButton, !isInRoom && !mAvatarPickerOpen, isBrowsing);
#endif
	ShowButton(*mJoinButton, false, false);
	ShowButton(*mWatchButton, false, false);
	ShowButton(*mAvatarButton, isInRoom && !isViewingProfile && !mAvatarPickerOpen, isConnected);
	ShowButton(*mPreviousButton, isBrowsing && hasPages, mRoomPage > 0);
	ShowButton(*mNextButton, isBrowsing && hasPages, aOffset + RoomRowCount < static_cast<int>(mRooms.size()));
	for (int i = 0; i < RoomRowCount; ++i)
		ShowButton(*mRoomRows[i], !isInRoom && !mAvatarPickerOpen && aOffset + i < static_cast<int>(mRooms.size()), isBrowsing);
	for (int i = 0; i < MaxSeats; ++i)
	{
		const bool seatAllowed = !isInRoom || IsValidResumedSeat(*aRoom, i + 1);
		ShowButton(*mSeatButtons[i], isInRoom && i < aRoom->capacity && !isViewingProfile && !mAvatarPickerOpen &&
			(!isPartner || aRoom->phase == 'W'), isConnected && !isPartner && seatAllowed);
		const bool canInvite = isConnected && !isViewingProfile && !mAvatarPickerOpen && !mConfirmKick &&
			CanInviteCoop(*aRoom, SeatMember(*aRoom, i + 1));
		ShowButton(*mCoopAvatarButtons[i], canInvite, canInvite);
	}
	const auto* aSelf = isInRoom ? SeatMember(*aRoom, aRoom->self) : nullptr;
	for (int i = 0; i < static_cast<int>(mObserverButtons.size()); ++i)
	{
		const bool show = isInRoom && aRoom->observerSeatsAvailable && !isViewingProfile && !mAvatarPickerOpen;
		const bool canMove = show && isConnected && aSelf && !isHost && !isPartner && !aSelf->ready &&
			!aSelf->coopPartner && !aRoom->observers[i].id;
		ShowButton(*mObserverButtons[i], show, canMove);
	}
	ShowButton(*mProfileButton, hasSelection && !isViewingProfile && !mConfirmKick && !mAvatarPickerOpen, isConnected);
	if (isViewingProfile || mAvatarPickerOpen)
	{
		if (isViewingProfile)
			LabelButton(*mLawnNoButton, mApp->GetString("RELAY_LOBBY_BACK", "Back"));
		ShowButton(*mLawnNoButton, isViewingProfile);
		ShowButton(*mLawnYesButton, false);
		ShowButton(*mSeatActionButton, false);
		ShowButton(*mOtherSeatActionButton, false);
		return;
	}

	LabelButton(*mRoomButton, isHost ? mApp->GetString("RELAY_ROOM_SETTINGS", "Room Settings")
		: mApp->GetString("RELAY_CREATE_ROOM", "Create Room"));
	LabelButton(*mLawnNoButton, isInRoom ? (isHost && !isOnlineRoom ? mApp->GetString("RELAY_DISSOLVE_ROOM", "Close Room")
		: mApp->GetString("RELAY_MATCH_ROOM_LEAVE", "Leave Room")) : isLoading ? mApp->GetString("BUTTON_CANCEL", "Cancel")
		: mApp->GetString("RELAY_LOBBY_BACK", "Back"));
	ShowButton(*mLawnNoButton, true, !mLeavingRoom);
	LabelButton(*mLawnYesButton, !isInRoom ? mApp->GetString("RELAY_SOLO_ADVENTURE", "Solo Adventure")
		: isHost ? mApp->GetString("RELAY_ROOM_START", "Start Match")
		: aSelf && aSelf->ready
		? mApp->GetString("RELAY_ROOM_UNREADY", "Cancel Ready") : mApp->GetString("RELAY_ROOM_READY", "Ready"));
	const bool hasMissingExt = isInRoom && !aRoom->cloudRoomState.missingExtensions.empty();
	const bool canStart = isHost && !hasMissingExt
		&& std::all_of(aRoom->members.begin(), aRoom->members.end(), [aRoom](const auto& theMember) {
			return theMember.online && (theMember.seat == aRoom->host || theMember.ready);
		});
	ShowButton(*mLawnYesButton, !isPartner && !isObserver, isBrowsing || (isConnected && (!isHost || canStart)));

	if (isPartner && aRoom->phase != 'W')
	{
		const bool canPause = mApp->mRelay->IsRoomConnected() && mApp->mRelay->CoopPhase() == RelayCoop::Phase::Playing;
		LabelButton(*mSeatActionButton, mApp->mRelay->CoopPause().paused
			? mApp->GetString("RELAY_ROOM_COOP_RESUME", "Resume") : mApp->GetString("RELAY_ROOM_COOP_PAUSE", "Pause"));
		ShowButton(*mSeatActionButton, canPause, canPause);
		ShowButton(*mOtherSeatActionButton, false);
	}
	else if (isInRoom && aRoom->coopIncoming)
	{
		LabelButton(*mSeatActionButton, mApp->GetString("RELAY_ROOM_COOP_ACCEPT", "Accept Co-op"));
		LabelButton(*mOtherSeatActionButton, mApp->GetString("RELAY_ROOM_COOP_DECLINE", "Decline"));
		ShowButton(*mSeatActionButton, true, isConnected);
		ShowButton(*mOtherSeatActionButton, true, isConnected);
	}
	else if (isInRoom && aRoom->coopOutgoing)
	{
		LabelButton(*mSeatActionButton, mApp->GetString("RELAY_ROOM_COOP_CANCEL", "Cancel Invite"));
		ShowButton(*mSeatActionButton, true, isConnected);
		ShowButton(*mOtherSeatActionButton, false);
	}
	else if (isInRoom && aRoom->coopRole != RelayCoop::Role::Solo && (!mInspectedSeat || mInspectedSeat == aRoom->self))
	{
		LabelButton(*mSeatActionButton, mApp->GetString("RELAY_ROOM_COOP_SPLIT", "Leave Co-op"));
		ShowButton(*mSeatActionButton, true, isConnected);
		ShowButton(*mOtherSeatActionButton, false);
	}
	else if (mConfirmKick)
	{
		LabelButton(*mSeatActionButton, mApp->GetString("RELAY_ROOM_KICK", "Kick Player"));
		LabelButton(*mOtherSeatActionButton, mApp->GetString("BUTTON_CANCEL", "Cancel"));
		ShowButton(*mSeatActionButton, true, isConnected);
		ShowButton(*mOtherSeatActionButton, true, isConnected);
	}
	else if (isInRoom && aRoom->swapTo == aRoom->self && aRoom->swapFrom)
	{
		LabelButton(*mSeatActionButton, mApp->GetString("RELAY_ROOM_SWAP_ACCEPT", "Accept Swap"));
		LabelButton(*mOtherSeatActionButton, mApp->GetString("RELAY_ROOM_SWAP_DECLINE", "Decline"));
		ShowButton(*mSeatActionButton, true, isConnected);
		ShowButton(*mOtherSeatActionButton, true, isConnected);
	}
	else if (isInRoom && aRoom->swapFrom == aRoom->self && aRoom->swapTo)
	{
		LabelButton(*mSeatActionButton, mApp->GetString("RELAY_ROOM_SWAP_RETRACT", "Retract Swap"));
		ShowButton(*mSeatActionButton, true, isConnected);
		ShowButton(*mOtherSeatActionButton, false);
	}
	else
	{
		const bool hasOtherPlayer = hasSelection && mInspectedSeat != aRoom->self;
		LabelButton(*mSeatActionButton, mApp->GetString("RELAY_ROOM_SWAP_REQUEST", "Request Swap"));
		LabelButton(*mOtherSeatActionButton, mApp->GetString("RELAY_ROOM_KICK", "Kick Player"));
		ShowButton(*mSeatActionButton, hasOtherPlayer && aMember->online && !aRoom->swapFrom, isConnected && (isHost || (aSelf && !aSelf->ready)));
		ShowButton(*mOtherSeatActionButton, hasOtherPlayer && isHost, isConnected);
	}
}

void RelayLobbyDialog::ChangeRoomPage(int theStep)
{
	const int aPage = std::clamp(mRoomPage + theStep, 0, std::max(0, (static_cast<int>(mRooms.size()) - 1) / RoomRowCount));
	if (mRoomPage != aPage)
	{
		mRoomPage = aPage;
		mSelectedRoomId.clear();
		mSelectedRoomAddress.clear();
		UpdateRoomControls();
	}
}

void RelayLobbyDialog::OpenRoomForm(bool theSettings)
{
	mRoomStatus.clear();
	mApp->mRelayLobbyNotice.clear();
	auto aMode = RelayDialog::Mode::CreateLan;
#ifdef PVZ_RELAY_ONLINE
	if (!theSettings && mBrowseOnline && (mOnlineServer.address.empty() || IsOnlineProtocolIncompatible() || IsOnlineHealthBlocked()))
		return;
	aMode = mBrowseOnline ? RelayDialog::Mode::CreateOnline : RelayDialog::Mode::CreateLan;
#endif
	auto* aDialog = new RelayDialog(mApp, theSettings ? RelayDialog::Mode::Settings : aMode);
	mApp->CenterDialog(aDialog, aDialog->mWidth, aDialog->mHeight);
	mApp->AddDialog(DIALOG_RELAY, aDialog);
#if defined(PVZ_RELAY_ONLINE) && defined(__ANDROID__)
	mWidgetManager->SetFocus(aDialog);
#else
	aDialog->KeyDown(KEYCODE_TAB);
#endif
}

void RelayLobbyDialog::JoinSelectedRoom(bool theWatch)
{
#ifdef PVZ_RELAY_ONLINE
	if (IsOnlineProtocolIncompatible() || IsOnlineHealthBlocked())
		return;
#endif
	const auto* aRoom = SelectedRoom();
	if (mApp->mRelay || !aRoom || (!theWatch && (aRoom->started || aRoom->occupied >= aRoom->capacity)))
		return;
	auto* aDialog = new RelayDialog(mApp, RelayDialog::Mode::Discovered, aRoom, theWatch);
	mApp->CenterDialog(aDialog, aDialog->mWidth, aDialog->mHeight);
	mApp->AddDialog(DIALOG_RELAY, aDialog);
#if defined(PVZ_RELAY_ONLINE) && defined(__ANDROID__)
	mWidgetManager->SetFocus(aDialog);
#else
	aDialog->KeyDown(KEYCODE_TAB);
#endif
}

void RelayLobbyDialog::SelectRoomRow(int theRow)
{
	const int anIndex = mRoomPage * RoomRowCount + theRow;
	if (anIndex < 0 || anIndex >= static_cast<int>(mRooms.size()))
		return;
	mSelectedRoomId = mRooms[anIndex].id;
	mSelectedRoomAddress = mRooms[anIndex].address;
	mApp->mRelayLobbyNotice.clear();
	UpdateRoomControls();
}

void RelayLobbyDialog::ClearSeatSelection()
{
	mInspectedSeat = 0;
	mInspectedMember = 0;
	mShowingProfile = false;
	mConfirmKick = false;
}

void RelayLobbyDialog::SelectSeat(int theSeat)
{
	const auto* aRoom = WaitingRoom();
	if (!aRoom || theSeat > aRoom->capacity || !mApp->mRelay->IsRoomConnected() || mLeavingRoom || aRoom->phase != 'W')
		return;

	mSeatCursor = theSeat;
	mRoomStatus.clear();
	mApp->mRelayLobbyNotice.clear();
	ClearSeatSelection();
	if (aRoom->observerSeat)
	{
		if (const auto* member = SeatMember(*aRoom, theSeat))
		{
			if (CanInviteCoop(*aRoom, member))
				mApp->mRelay->SendRoomCommand(std::format("COOP_INVITE {} {}", theSeat, member->id));
		}
		else
			mApp->mRelay->SendRoomCommand(std::format("WATCH_PLAY {}", theSeat));
		return;
	}
	if (const auto* aMember = SeatMember(*aRoom, theSeat))
	{
		mInspectedSeat = theSeat;
		mInspectedMember = aMember->id;
	}
	else
	{
		if (!IsValidResumedSeat(*aRoom, theSeat))
			return;
		const auto* aSelf = SeatMember(*aRoom, aRoom->self);
		if (aSelf && aSelf->ready && aRoom->self != aRoom->host)
		{
			mRoomStatus = mApp->GetString("RELAY_ROOM_CANCEL_READY_MOVE", "Cancel ready before moving or requesting a swap.");
			return;
		}
		mApp->mRelay->SendRoomCommand(std::format("MOVE {}", theSeat));
	}
	UpdateRoomControls();
}

void RelayLobbyDialog::ActivateRoomChoice(bool theSecond)
{
	const auto* aRoom = WaitingRoom();
	if (!aRoom || !mApp->mRelay->IsRoomConnected() || mLeavingRoom)
		return;
	if (aRoom->phase != 'W')
	{
		if (!theSecond && aRoom->coopRole == RelayCoop::Role::P2 && mApp->mRelay->CoopPhase() == RelayCoop::Phase::Playing)
			mApp->mRelay->RequestCoopPause(!mApp->mRelay->CoopPause().paused);
		return;
	}
	mRoomStatus.clear();
	mApp->mRelayLobbyNotice.clear();
	if (aRoom->coopIncoming)
		mApp->mRelay->SendRoomCommand(std::format("COOP_REPLY {} {}", theSecond ? 0 : 1, aRoom->coopIncoming));
	else if (aRoom->coopOutgoing)
		mApp->mRelay->SendRoomCommand("COOP_CANCEL");
	else if ((!mInspectedSeat || mInspectedSeat == aRoom->self) && aRoom->coopRole != RelayCoop::Role::Solo)
		mApp->mRelay->SendRoomCommand("COOP_LEAVE");
	else if (mConfirmKick)
	{
		const auto* aMember = SeatMember(*aRoom, mInspectedSeat);
		if (!theSecond && aMember && aMember->id == mInspectedMember)
			mApp->mRelay->SendRoomCommand(std::format("KICK {} {}", mInspectedSeat, mInspectedMember));
		ClearSeatSelection();
	}
	else if (aRoom->swapTo == aRoom->self && aRoom->swapFrom)
	{
		if (const auto* requester = SeatMember(*aRoom, aRoom->swapFrom))
			mApp->mRelay->SendRoomCommand(std::format("SWAPREPLY {} {}", theSecond ? 0 : 1, requester->id));
	}
	else if (aRoom->swapFrom == aRoom->self && aRoom->swapTo)
		mApp->mRelay->SendRoomCommand("SWAPCANCEL");
	else if (mInspectedSeat && mInspectedSeat != aRoom->self)
	{
		if (theSecond && aRoom->host == aRoom->self)
			mConfirmKick = true;
		else if (!theSecond && !mSeatActionButton->mDisabled && !aRoom->swapFrom)
			mApp->mRelay->SendRoomCommand(std::format("SWAP {} {}", mInspectedSeat, mInspectedMember));
	}
	UpdateRoomControls();
}
#endif

void RelayLobbyDialog::DrawAvatarPicker(Graphics* g, const Rect& thePanel)
{
	const int aMouseX = mWidgetManager ? mWidgetManager->mLastMouseX - mX : -1;
	const int aMouseY = mWidgetManager ? mWidgetManager->mLastMouseY - mY : -1;
	PvzpDrawString(g, mApp->GetString("RELAY_LOBBY_PICK_AVATAR", "Choose an avatar"),
		thePanel.mX + 14, thePanel.mY + 22, FONT_DWARVENTODCRAFT15, Parchment, DS_ALIGN_LEFT);

	const int aTotalPages = std::max(1, (AvatarPresetCount + AvatarsPerPage - 1) / AvatarsPerPage);
	if (aTotalPages > 1)
	{
		PvzpDrawString(g, std::format("{}/{}", mAvatarPage + 1, aTotalPages),
			thePanel.mX + thePanel.mWidth - 16, thePanel.mY + 22, FONT_BRIANNETOD12, Gold, DS_ALIGN_RIGHT);
	}

	// Recessed dark container for 5-col x 2-row avatar grid.
	const Rect aGridBox(thePanel.mX + 10, thePanel.mY + 28, thePanel.mWidth - 20, 174);
	BattleHud::DrawBeveledRect(g, aGridBox.mX, aGridBox.mY, aGridBox.mWidth, aGridBox.mHeight, 2, Color(24, 18, 14, 190));
	BattleHud::DrawBeveledOutline(g, aGridBox.mX, aGridBox.mY, aGridBox.mWidth, aGridBox.mHeight, 2, Color(165, 140, 115, 95));

	const int aStart = mAvatarPage * AvatarsPerPage;
	const int aEnd = std::min(aStart + AvatarsPerPage, AvatarPresetCount);
	for (int i = aStart; i < aEnd; ++i)
	{
		const auto& aChoice = *mAvatarChoices[i];
		const Rect aTile(aChoice.mX, aChoice.mY, aChoice.mWidth, aChoice.mHeight);
		const bool isPicked = i == mFocusedAvatar;
		const Color aBg = isPicked ? Color(76, 62, 32, 235)
			: aChoice.mIsOver ? Color(54, 42, 30, 225) : Color(34, 26, 20, 210);
		BattleHud::DrawBeveledRect(g, aTile.mX, aTile.mY, aTile.mWidth, aTile.mHeight, 2, aBg);
		BattleHud::DrawBeveledOutline(g, aTile.mX, aTile.mY, aTile.mWidth, aTile.mHeight, 2,
			isPicked ? BattleHud::COLOR_BOSS_TICK : (aChoice.mIsOver ? Color(210, 185, 140, 180) : Color(120, 100, 82, 95)));
		if (isPicked)
		{
			Graphics hiG(*g);
			hiG.SetColor(Color(255, 255, 255, 45));
			hiG.FillRect(aTile.mX + 2, aTile.mY + 1, aTile.mWidth - 4, 1);
		}
		mApp->mReanimatorCache->DrawRelayAvatar(g, Rect(aTile.mX + 10, aTile.mY + 6, aTile.mWidth - 20, 47), i);
		PvzpDrawString(g, aChoice.mLabel, aTile.mX + aTile.mWidth / 2, aTile.mY + 67,
			FONT_BRIANNETOD12, isPicked ? BattleHud::COLOR_BOSS_TICK : Parchment, DS_ALIGN_CENTER);
	}

	// Bottom compact preview strip (left) + Confirm / Cancel buttons (right).
	const Rect aConfirm = AvatarConfirmRect();
	const Rect aCancel = AvatarCancelRect();
	const Rect aPreview(thePanel.mX + 12, aConfirm.mY - 6, aConfirm.mX - (thePanel.mX + 12) - 10, 42);
	BattleHud::DrawBeveledRect(g, aPreview.mX, aPreview.mY, aPreview.mWidth, aPreview.mHeight, 2, Color(32, 24, 18, 215));
	BattleHud::DrawBeveledOutline(g, aPreview.mX, aPreview.mY, aPreview.mWidth, aPreview.mHeight, 2, Color(165, 140, 115, 100));
	const int aPreviewIdx = std::clamp(mFocusedAvatar, 0, AvatarPresetCount - 1);
	mApp->mReanimatorCache->DrawRelayAvatar(g, Rect(aPreview.mX + 5, aPreview.mY + 4, 34, 34), aPreviewIdx);
	const int aTextX = aPreview.mX + 46;
	const int aTextW = std::max(24, aPreview.mX + aPreview.mWidth - aTextX - 6);
	DrawClippedLine(g, mAvatarChoices[aPreviewIdx]->mLabel, FONT_DWARVENTODCRAFT15, Parchment, aTextX, aPreview.mY + 18, aTextW);
	if (mApp->mPlayerInfo)
		DrawClippedLine(g, mApp->mPlayerInfo->mName, FONT_BRIANNETOD12, Moss, aTextX, aPreview.mY + 35, aTextW);

	DrawMiniPillButton(g, aConfirm, mApp->GetString("RELAY_LOBBY_CONFIRM_AVATAR", "Confirm"),
		true, aConfirm.Contains(aMouseX, aMouseY), true);
	DrawMiniPillButton(g, aCancel, mApp->GetString("RELAY_LOBBY_CANCEL_AVATAR", "Cancel"),
		false, aCancel.Contains(aMouseX, aMouseY), true);
}

void RelayLobbyDialog::DrawPlayerCard(Graphics* g, const Rect& theCard, const std::string& theHeading)
{
	DrawRoomPanel(g, theCard, Color(70, 66, 38));
	const Rect aPortrait(theCard.mX + 8, theCard.mY + 7, 49, 49);
	DrawRoomPanel(g, aPortrait, Color(52, 60, 34));
	mApp->mReanimatorCache->DrawRelayAvatar(g,
		Rect(aPortrait.mX + 4, aPortrait.mY + 4, aPortrait.mWidth - 8, aPortrait.mHeight - 8), mSelectedAvatar);

	const int aTextX = aPortrait.mX + aPortrait.mWidth + 12;
	Graphics aText(*g);
	aText.ClipRect(aTextX, theCard.mY, theCard.mX + theCard.mWidth - aTextX - 8, theCard.mHeight);
	PvzpDrawString(&aText, theHeading, aTextX, theCard.mY + 23, FONT_DWARVENTODCRAFT15, Gold, DS_ALIGN_LEFT);
	if (mApp->mPlayerInfo)
	{
		aText.SetColor(Moss);
		aText.SetFont(FONT_BRIANNETOD16);
		aText.DrawString(mApp->mPlayerInfo->mName, aTextX, theCard.mY + 46);
	}
}

void RelayLobbyDialog::MouseDown(int x, int y, int theClickCount)
{
	if (mAvatarPickerOpen)
	{
		if (AvatarConfirmRect().Contains(x, y))
		{
			SelectAvatar(std::clamp(mFocusedAvatar, 0, AvatarPresetCount - 1));
			return;
		}
		if (AvatarCancelRect().Contains(x, y))
		{
			SetAvatarPickerOpen(false);
			return;
		}
	}
#if defined(_WIN32) || defined(PVZ_RELAY_ONLINE)
#ifdef PVZ_RELAY_ONLINE
	else if (const auto* aRoom = WaitingRoom(); aRoom && !mShowingProfile && aRoom->cloudRoomState.isResumedRoom)
	{
		const RelayCloudSaveLayout::Box panelBox{GetLeft() + 10, GetTop(), GetWidth() - 20,
			LanPanelHeight + (aRoom->observerSeatsAvailable ? ObserverRowsHeight : 0)};
		const auto bar = RelayCloudSaveLayout::ComputeWaitingRoomCloudBar(panelBox, !aRoom->cloudRoomState.missingExtensions.empty());
		if (bar.copyCodePill.Contains(x, y))
		{
			const std::string aCode = !aRoom->cloudRoomState.resumeSaveCode.empty()
				? aRoom->cloudRoomState.resumeSaveCode : aRoom->cloudSaveCode;
			if (!aCode.empty() && SDL_SetClipboardText(aCode.c_str()))
			{
				mCopySaveCodeFeedbackUntil = SDL_GetTicks() + 2000;
				MarkDirty();
			}
			return;
		}
	}
#endif
	else if (!WaitingRoom() && !mApp->mRelay)
	{
		if (LobbyPlayerCardRect().Contains(x, y))
		{
			SetAvatarPickerOpen(true);
			return;
		}
#ifdef PVZ_RELAY_ONLINE
		if (LobbyPublicTabRect().Contains(x, y))
		{
			if (!mBrowseOnline)
			{
				SetOnlineBrowsing(true);
				if (mOnlineServer.IsOfficial() || mOnlineServer.address.empty())
					PrepareOfficialCandidates();
			}
			return;
		}
#ifdef _WIN32
		if (LobbyLanTabRect().Contains(x, y))
		{
			if (mBrowseOnline)
				SetOnlineBrowsing(false);
			return;
		}
#endif
		if (LobbyServerPillRect().Contains(x, y))
		{
			OpenOnlineDialog(false);
			return;
		}
		if (LobbyCloudSavePillRect().Contains(x, y))
		{
			OpenCloudKeyDialog();
			return;
		}
#endif
		if (LobbyRefreshPillRect().Contains(x, y))
		{
			mLastDiscovery = 0;
			MarkDirty();
			return;
		}
		const int aStart = mRoomPage * RoomRowCount;
		const int aCount = std::min(RoomRowCount, static_cast<int>(mRooms.size()) - aStart);
		for (int i = 0; i < aCount; ++i)
		{
			if (RoomRowJoinRect(i).Contains(x, y))
			{
				SelectRoomRow(i);
				JoinSelectedRoom(false);
				return;
			}
			if (RoomRowWatchRect(i).Contains(x, y))
			{
				SelectRoomRow(i);
				JoinSelectedRoom(true);
				return;
			}
		}
	}
#endif
	LawnDialog::MouseDown(x, y, theClickCount);
}

void RelayLobbyDialog::MouseWheel(int theDelta)
{
	if (mAvatarPickerOpen)
	{
		const int aTotalPages = std::max(1, (AvatarPresetCount + AvatarsPerPage - 1) / AvatarsPerPage);
		if (aTotalPages > 1)
		{
			const int aNext = std::clamp(mAvatarPage + (theDelta < 0 ? 1 : -1), 0, aTotalPages - 1);
			if (aNext != mAvatarPage)
			{
				mAvatarPage = aNext;
				const int aStart = mAvatarPage * AvatarsPerPage;
				const int aEnd = std::min(aStart + AvatarsPerPage, AvatarPresetCount);
				for (int i = 0; i < AvatarPresetCount; ++i)
				{
					const bool vis = i >= aStart && i < aEnd;
					mAvatarChoices[i]->mVisible = vis;
					mAvatarChoices[i]->mMouseVisible = vis;
				}
				MarkDirty();
			}
		}
		return;
	}
	LawnDialog::MouseWheel(theDelta);
}

void RelayLobbyDialog::ButtonDepress(int theId)
{
	if (mAvatarPickerOpen)
	{
		if (theId >= FirstAvatarChoiceId && theId < FirstAvatarChoiceId + AvatarPresetCount)
		{
			mFocusedAvatar = theId - FirstAvatarChoiceId;
			MarkDirty();
		}
		else if (theId == AvatarButtonId || theId == Dialog::ID_NO)
			SetAvatarPickerOpen(false);
		return;
	}
#if defined(_WIN32) || defined(PVZ_RELAY_ONLINE)
	if (theId >= FirstRoomRowId && theId < FirstRoomRowId + RoomRowCount)
	{
		const int rowIdx = theId - FirstRoomRowId;
		SelectRoomRow(rowIdx);
		if (mWidgetManager)
		{
			const int mx = mWidgetManager->mLastMouseX - mX;
			const int my = mWidgetManager->mLastMouseY - mY;
			if (RoomRowJoinRect(rowIdx).Contains(mx, my))
				JoinSelectedRoom(false);
			else if (RoomRowWatchRect(rowIdx).Contains(mx, my))
				JoinSelectedRoom(true);
		}
		return;
	}
	if (theId >= FirstSeatButtonId && theId < FirstSeatButtonId + MaxSeats)
	{
		SelectSeat(theId - FirstSeatButtonId + 1);
		return;
	}
	const auto* aRoom = WaitingRoom();
	if (const int index = theId - FirstObserverButtonId; index >= 0 && index < static_cast<int>(mObserverButtons.size()))
	{
		if (aRoom && !mObserverButtons[index]->mDisabled)
		{
			ClearSeatSelection();
			mApp->mRelay->SendRoomCommand(std::format("WATCH_MOVE {}", index + 1));
		}
		return;
	}
	if (theId >= FirstCoopAvatarButtonId && theId < FirstCoopAvatarButtonId + MaxSeats)
	{
		const int target = theId - FirstCoopAvatarButtonId + 1;
		const auto* member = aRoom ? SeatMember(*aRoom, target) : nullptr;
		if (aRoom && aRoom->phase == 'W' && CanInviteCoop(*aRoom, member))
		{
			ClearSeatSelection();
			mRoomStatus.clear();
			mApp->mRelay->SendRoomCommand(std::format("COOP_INVITE {} {}", target, member->id));
		}
		return;
	}
	switch (theId)
	{
#ifdef PVZ_RELAY_ONLINE
	case ServerButtonId:
	case InviteButtonId:
		if (!mApp->mRelay)
			OpenOnlineDialog(theId == InviteButtonId);
		return;
	case BrowseModeButtonId:
		if (!mApp->mRelay)
		{
			SetOnlineBrowsing(!mBrowseOnline);
			if (mBrowseOnline && (mOnlineServer.IsOfficial() || mOnlineServer.address.empty()))
				PrepareOfficialCandidates();
		}
		return;
	case CopyInviteButtonId:
		if (aRoom && !aRoom->serverAddress.empty())
		{
			const auto anInvitation = RelayOnline::MakeInvite(mOnlineServer, aRoom->id);
			mRoomStatus = !anInvitation.empty() && SDL_SetClipboardText(anInvitation.c_str())
				? mApp->GetString("RELAY_ONLINE_INVITE_COPIED", "Invitation copied.")
				: mApp->GetString("RELAY_ONLINE_INVITE_COPY_FAILED", "Could not copy the invitation.");
		}
		return;
	case CloudResumeButtonId:
		if (!mApp->mRelay)
			OpenCloudResumeDialog();
		return;
#endif
	case ProfileButtonId:
		if (!mProfileButton->mDisabled)
		{
			mShowingProfile = true;
			UpdateRoomControls();
		}
		return;
	case JoinButtonId:
		JoinSelectedRoom();
		return;
	case WatchButtonId:
		JoinSelectedRoom(true);
		return;
	case PreviousButtonId:
		ChangeRoomPage(-1);
		return;
	case NextButtonId:
		ChangeRoomPage(1);
		return;
	case SeatActionButtonId:
	case OtherSeatActionButtonId:
		ActivateRoomChoice(theId == OtherSeatActionButtonId);
		return;
	case RoomButtonId:
		if (!mRoomButton->mDisabled)
			OpenRoomForm(aRoom != nullptr);
		return;
	case Dialog::ID_YES:
		if (mLawnYesButton->mDisabled)
			return;
		if (aRoom)
		{
			mRoomStatus.clear();
			mApp->mRelayLobbyNotice.clear();
			const auto* aSelf = SeatMember(*aRoom, aRoom->self);
			mApp->mRelay->SendRoomCommand(aRoom->self == aRoom->host ? "START"
				: aSelf && aSelf->ready ? "READY 0" : "READY 1");
			return;
		}
		break;
	case Dialog::ID_NO:
		if (mShowingProfile)
		{
			mShowingProfile = false;
			UpdateRoomControls();
			return;
		}
		if (mLeavingRoom)
			return;
		if (mApp->mRelay)
		{
			mRoomStatus.clear();
			mApp->mRelayLobbyNotice.clear();
			if (!aRoom && mJoiningHost)
			{
				RelayClient::StopHostService();
				mApp->mRelay.reset();
				mJoiningHost = false;
			}
			else
			{
				mLeavingRoom = true;
				mApp->LeaveRelayRoom();
			}
			UpdateRoomControls();
			return;
		}
		break;
	}
#endif
	switch (theId)
	{
#if !defined(_WIN32) && !defined(PVZ_RELAY_ONLINE)
	case RoomButtonId:
		SetRoomOpen(!mRoomOpen);
		break;
#endif
	case DirectButtonId:
		if (mDirectButton)
			mApp->ShowRelayDialog();
		break;
	case AvatarButtonId:
		if (!mAvatarButton->mDisabled)
			SetAvatarPickerOpen(true);
		break;
	case Dialog::ID_YES:
		mApp->KillDialog(DIALOG_RELAY_LOBBY);
		if (mApp->mGameSelector)
			mApp->mGameSelector->ClickedAdventure();
		break;
	case Dialog::ID_NO:
		mApp->KillDialog(DIALOG_RELAY_LOBBY);
		break;
	}
}

void RelayLobbyDialog::KeyDown(KeyCode theKey)
{
	if (mAvatarPickerOpen)
	{
		switch (theKey)
		{
		case KEYCODE_ESCAPE:
			SetAvatarPickerOpen(false);
			break;
		case KEYCODE_LEFT:
			mFocusedAvatar = (mFocusedAvatar + AvatarPresetCount - 1) % AvatarPresetCount;
			MarkDirty();
			break;
		case KEYCODE_RIGHT:
			mFocusedAvatar = (mFocusedAvatar + 1) % AvatarPresetCount;
			MarkDirty();
			break;
		case KEYCODE_RETURN:
			SelectAvatar(mFocusedAvatar);
			break;
		}
		return;
	}
#if defined(_WIN32) || defined(PVZ_RELAY_ONLINE)
	if (const auto* aRoom = WaitingRoom())
	{
		if (mShowingProfile)
		{
			if (theKey == KEYCODE_ESCAPE || theKey == KEYCODE_RETURN)
				ButtonDepress(Dialog::ID_NO);
			return;
		}
		if (theKey == KEYCODE_ESCAPE && mInspectedSeat)
		{
			ClearSeatSelection();
			UpdateRoomControls();
			return;
		}
		if (theKey == KEYCODE_LEFT || theKey == KEYCODE_RIGHT || theKey == KEYCODE_UP || theKey == KEYCODE_DOWN)
		{
			const int aStep = theKey == KEYCODE_LEFT ? -1 : theKey == KEYCODE_RIGHT ? 1 : theKey == KEYCODE_UP ? -2 : 2;
			mSeatCursor = std::clamp(mSeatCursor + aStep, 1, aRoom->capacity);
			MarkDirty();
		}
		else if (theKey == KEYCODE_RETURN)
		{
			if (mInspectedSeat == mSeatCursor && !mProfileButton->mDisabled)
				ButtonDepress(ProfileButtonId);
			else
				SelectSeat(mSeatCursor);
		}
		else if (theKey == KEYCODE_SPACE)
			ButtonDepress(Dialog::ID_YES);
		else if (theKey == KEYCODE_ESCAPE)
			ButtonDepress(Dialog::ID_NO);
		return;
	}
	if (!mApp->mRelay && !mRooms.empty())
	{
		if (theKey == KEYCODE_RETURN)
		{
			if (mSelectedRoomId.empty())
				SelectRoomRow(0);
			else
				JoinSelectedRoom();
			return;
		}
		if (theKey == KEYCODE_UP || theKey == KEYCODE_DOWN)
		{
			const auto* aSelected = SelectedRoom();
			const int anIndex = aSelected ? static_cast<int>(aSelected - mRooms.data()) + (theKey == KEYCODE_UP ? -1 : 1)
				: mRoomPage * RoomRowCount;
			const int aNext = std::clamp(anIndex, 0, static_cast<int>(mRooms.size()) - 1);
			mRoomPage = aNext / RoomRowCount;
			SelectRoomRow(aNext % RoomRowCount);
			return;
		}
	}
	if (theKey == KEYCODE_ESCAPE)
		ButtonDepress(Dialog::ID_NO);
#if defined(_WIN32) || defined(PVZ_RELAY_ONLINE)
	else if (theKey == KEYCODE_RETURN && !mApp->mRelay)
		OpenRoomForm(false);
#endif
#else
	if (theKey == KEYCODE_ESCAPE)
		ButtonDepress(Dialog::ID_NO);
	else if (theKey == KEYCODE_RETURN && !mRoomOpen)
		SetRoomOpen(true);
#endif
}

void RelayLobbyDialog::KeyDown(KeyCode theKey, bool theIsRepeat)
{
	if (!theIsRepeat || theKey == KEYCODE_LEFT || theKey == KEYCODE_RIGHT || theKey == KEYCODE_UP || theKey == KEYCODE_DOWN)
		KeyDown(theKey);
}

void RelayLobbyDialog::SetRoomOpen(bool theOpen)
{
	if (mAvatarPickerOpen)
		SetAvatarPickerOpen(false);
	mRoomOpen = theOpen;
	mRoomButton->SetLabel(theOpen ? mApp->GetString("RELAY_DISSOLVE_ROOM", "Close Room")
		: mApp->GetString("RELAY_CREATE_ROOM", "Create Room"));
	MarkDirty();
}

void RelayLobbyDialog::SetAvatarPickerOpen(bool theOpen)
{
	mAvatarPickerOpen = theOpen;
	mFocusedAvatar = mSelectedAvatar;
	mAvatarPage = mFocusedAvatar / AvatarsPerPage;
	mAvatarButton->SetLabel(theOpen ? mApp->GetString("RELAY_LOBBY_CANCEL_AVATAR", "Cancel")
		: mApp->GetString("RELAY_LOBBY_CHANGE_AVATAR", "Change Avatar"));
	const int aStart = mAvatarPage * AvatarsPerPage;
	const int aEnd = std::min(aStart + AvatarsPerPage, AvatarPresetCount);
	for (int i = 0; i < AvatarPresetCount; ++i)
	{
		const bool vis = theOpen && i >= aStart && i < aEnd;
		mAvatarChoices[i]->mVisible = vis;
		mAvatarChoices[i]->mMouseVisible = vis;
	}
#if defined(_WIN32) || defined(PVZ_RELAY_ONLINE)
	UpdateRoomControls();
#endif
	MarkDirty();
}

void RelayLobbyDialog::SelectAvatar(int theIndex)
{
	mSelectedAvatar = theIndex;
	if (mApp->mPlayerInfo)
		mApp->mPlayerInfo->SaveRelayAvatarId(RelayAvatarPresets[theIndex].savedId);
#if defined(_WIN32) || defined(PVZ_RELAY_ONLINE)
	if (mApp->mRelay && mApp->mRelay->IsRoom())
	{
		mRoomStatus.clear();
		mApp->mRelayLobbyNotice.clear();
		mApp->mRelay->ChangeRoomAvatar(theIndex);
	}
#endif
	SetAvatarPickerOpen(false);
}
