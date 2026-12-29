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
#include "../Board.h"
#include "../Plant.h"
#include "../Zombie.h"
#include "../System/ExtensionPlants.h"
#include "../System/PlayerInfo.h"
#include "../System/ReanimationLawn.h"
#include "../System/BattleHud.h"
#include "../../LawnApp.h"
#include "../../Resources.h"
#include "../../PvzpLib/PvzpCommon.h"
#include "../../PvzpLib/PvzpStringFile.h"
#include "graphics/Font.h"
#include "graphics/Graphics.h"
#include "widget/WidgetManager.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <ctime>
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

bool IsLanHexTestRoom(const RelayClient::RoomInfo& theRoom)
{
	return theRoom.serverAddress.empty() && theRoom.name == "Hex Test";
}

uint8_t HighestRoomSunflowerTrophyTier(const RelayClient::RoomInfo& theRoom)
{
	uint8_t best = 0;
	for (const auto& member : theRoom.members)
	{
		if (member.sunflowerTrophy <= 2)
			best = std::max(best, member.sunflowerTrophy);
		if (member.coopPartner.has_value() && member.coopPartner->sunflowerTrophy <= 2)
			best = std::max(best, member.coopPartner->sunflowerTrophy);
	}
	return best;
}

void DrawSunflowerTrophyBadge(Graphics* g, int theCenterX, int theCenterY, int theSize, uint8_t theTier)
{
	if (!g || theTier < 1 || theTier > 2)
		return;
	const int cel = static_cast<int>(theTier) - 1;
	if (Sexy::IMAGE_SUNFLOWER_TROPHY && Sexy::IMAGE_SUNFLOWER_TROPHY->mNumCols >= 2)
	{
		const int celW = Sexy::IMAGE_SUNFLOWER_TROPHY->GetCelWidth();
		const int celH = Sexy::IMAGE_SUNFLOWER_TROPHY->GetCelHeight();
		const float scale = static_cast<float>(theSize) / static_cast<float>(std::max(1, std::max(celW, celH)));
		PvzpDrawImageCelCenterScaledF(g, Sexy::IMAGE_SUNFLOWER_TROPHY,
			static_cast<float>(theCenterX) - celW * 0.5f,
			static_cast<float>(theCenterY) - celH * 0.5f,
			cel, scale, scale);
		return;
	}
	const int half = std::max(3, theSize / 2 - 2);
	const Color fill = (theTier == 2) ? Color(245, 215, 110, 240) : Color(204, 214, 228, 240);
	BattleHud::DrawBeveledRect(g, theCenterX - half, theCenterY - half, half * 2, half * 2, 1, fill);
	BattleHud::DrawBeveledOutline(g, theCenterX - half, theCenterY - half, half * 2, half * 2, 1, Color(24, 30, 42, 235));
}

#endif
#ifdef PVZ_RELAY_ONLINE
constexpr int ServerButtonId = 1150;
constexpr int InviteButtonId = 1151;
constexpr int CopyInviteButtonId = 1152;
constexpr int BrowseModeButtonId = 1153;
#endif

void DrawRoomPanel(Graphics* g, const Rect& theRect, const Color& theBackground)
{
	BattleHud::DrawBeveledRect(g, theRect.mX, theRect.mY, theRect.mWidth, theRect.mHeight, 2, theBackground);
	g->SetColor(RelaySlateUi::Colors::PanelInnerShadow);
	g->FillRect(theRect.mX + 2, theRect.mY + 1, std::max(0, theRect.mWidth - 4), 1);
	BattleHud::DrawBeveledOutline(g, theRect.mX, theRect.mY, theRect.mWidth, theRect.mHeight, 2, RelaySlateUi::Colors::PanelBorder);
}

void DrawMiniPillButton(Graphics* g, const Rect& r, const std::string& label, bool active, bool hovered, bool enabled = true)
{
	RelaySlateUi::DrawSlateButton(g, {r.mX, r.mY, r.mWidth, r.mHeight}, label, active, hovered, enabled);
}

#if defined(_WIN32) || defined(PVZ_RELAY_ONLINE)
bool CanInviteCoop(const RelayClient::RoomInfo& room, const RelayClient::RoomMember* member)
{
	return room.gameMode != RelayClient::GameMode::Score &&
		room.coopSupported && room.coopRole == RelayCoop::Role::Solo && !room.coopIncoming && !room.coopOutgoing &&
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

bool CanJoinListing(const RelayClient::RoomListing& room)
{
	return !room.started && (room.occupied < room.capacity || (room.crossNetwork && room.resumed));
}

std::string ResumeWaitStatus(LawnApp& app, const RelayClient::RoomInfo& room)
{
	const auto& cloud = room.cloudRoomState;
	if (!cloud.isResumedRoom || room.phase != 'W')
		return {};
	std::string absent, unready, missing;
	auto append = [](std::string& list, int seat) {
		if (!list.empty())
			list += ", ";
		list += std::to_string(seat);
	};
	for (const auto& saved : cloud.seatPreviews)
	{
		const auto* member = SeatMember(room, saved.seatId);
		if (!member || !member->online || (member->coopPartner && !member->coopPartner->online))
			append(absent, saved.seatId);
		else if (saved.seatId != room.host && !member->ready)
			append(unready, saved.seatId);
		if (std::ranges::any_of(cloud.missingExtensions, [&](const auto& m) { return m.seatId == saved.seatId; }))
			append(missing, saved.seatId);
	}
	std::string result;
	auto add = [&](std::string label, std::string& seats) {
		if (seats.empty())
			return;
		if (!result.empty())
			result += "  ·  ";
		result += std::vformat(label, std::make_format_args(seats));
	};
	add(app.GetString("RELAY_CLOUD_WAIT_JOIN", "Waiting for seats {} to join"), absent);
	add(app.GetString("RELAY_CLOUD_WAIT_READY", "Not ready: {}"), unready);
	add(app.GetString("RELAY_CLOUD_WAIT_EXT", "Missing extensions: {}"), missing);
	return result;
}

bool IsValidResumedSeat(const RelayClient::RoomInfo& room, int seatId)
{
	if (!room.cloudRoomState.isResumedRoom)
		return true;
	return FindSeatPreview(room.cloudRoomState, seatId) != nullptr;
}

std::string RelayPerkDisplayName(LawnApp& app, const RelayCloudSave::HeldAugment& hex)
{
	const auto defs = GetRelayPerkDefinitions();
	const auto it = std::ranges::find(defs, hex.id, &RelayPerkDefinition::id);
	return it != defs.end() ? RelayPerkTitle(&app, *it, static_cast<RelayPerkQuality>(hex.tier), hex.fromTransmutation) : hex.id;
}

std::string FormatSeatCoreHexes(LawnApp& app, const std::vector<RelayCloudSave::HeldAugment>& hexes)
{
	std::string out;
	for (size_t i = 0; i < hexes.size() && i < 2; ++i)
	{
		if (i) out += "/";
		out += RelayPerkDisplayName(app, hexes[i]);
	}
	return out;
}

std::string ExtensionSlotDisplayName(LawnApp& app, int slot)
{
	if (slot == static_cast<int>(ExtensionPlants::ExplorerSlot))
		return app.GetString("ZOMBIE_EXPLORER", "Explorer Zombie");
	if (slot == static_cast<int>(ExtensionPlants::TombRaiserSlot))
		return app.GetString("ZOMBIE_TOMB_RAISER", "Tomb Raiser Zombie");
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
	mLawnYesButton->SetLabel("");
	mLawnNoButton->SetLabel(mApp->GetString("RELAY_LOBBY_BACK", "Back"));
	EnableAutoViewportScale(true);
#if defined(_WIN32) || defined(PVZ_RELAY_ONLINE)
	CalcSize(560 - mHeaderFont->StringWidth(mDialogHeader), 326 + ObserverRowsHeight);
	CenterInSafeViewport();
	UpdateRoomControls();
#else
	CalcSize(405, 220);
	CenterInSafeViewport();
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
	for (auto* aButton : {mServerButton.get(), mInviteButton.get(), mCopyInviteButton.get(), mBrowseModeButton.get()})
		if (aButton)
			AddWidget(aButton);
	mDismissedAnnounceId = RelayOnline::LoadDismissedAnnounceId();
	if (mBrowseOnline && !mApp->mRelay)
		MaybeFetchAnnouncement(SDL_GetTicks(), true);
#endif
}

void RelayLobbyDialog::RemovedFromManager(WidgetManager* theManager)
{
#ifdef PVZ_RELAY_ONLINE
	for (auto* aButton : {mServerButton.get(), mInviteButton.get(), mCopyInviteButton.get(), mBrowseModeButton.get()})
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
	mApp->AvatarCache().ClearGpuCache();
	LawnDialog::RemovedFromManager(theManager);
}

void RelayLobbyDialog::Resize(int theX, int theY, int theWidth, int theHeight)
{
	LawnDialog::Resize(theX, theY, theWidth, theHeight);
#if defined(_WIN32) || defined(PVZ_RELAY_ONLINE)
	const auto layout = ComputeLobbyLayout();
	const Rect& aPanel = layout.panelRect;
	const int aLeft = aPanel.mX + 8;
	const int aTop = aPanel.mY;
	const int aWidth = std::max(40, aPanel.mWidth - 16);
	const int aButtonHeight = layout.actionBtnH;

	// Bottom core action bar aligned flush with room list inside panelRect.
	mRoomButton->Resize(layout.leftBtnX, layout.actionBtnY, layout.actionBtnW, aButtonHeight);
	mDirectButton->Resize(layout.centerBtnX, layout.actionBtnY, layout.actionBtnW, aButtonHeight);
#ifdef PVZ_RELAY_ONLINE
	mInviteButton->Resize(layout.centerBtnX, layout.actionBtnY, layout.actionBtnW, aButtonHeight);
	mServerButton->Resize(layout.rightBtnX, layout.actionBtnY, layout.actionBtnW, aButtonHeight);
	if (mBrowseModeButton)
		mBrowseModeButton->Resize(0, 0, 0, 0);
#endif

	const int aRoomHeaderBtnY = aTop + 8;
	const int anAvatarBtnW = 118;
	mAvatarButton->Resize(aLeft + aWidth - anAvatarBtnW, aRoomHeaderBtnY, anAvatarBtnW, aButtonHeight);
#ifdef PVZ_RELAY_ONLINE
	const int aCopyBtnW = 128;
	mCopyInviteButton->Resize(mAvatarButton->mX - aCopyBtnW - 8, aRoomHeaderBtnY, aCopyBtnW, aButtonHeight);
#endif

	const int anActionWidth = (aWidth - 3 * 8) / 4;
	const int anActionY = aTop + 193;
	mJoinButton->Resize(aLeft + anActionWidth + 8, anActionY, anActionWidth, aButtonHeight);
	mWatchButton->Resize(aLeft, aTop + 276, anActionWidth, aButtonHeight);
	mProfileButton->Resize(aLeft + anActionWidth + 8, anActionY, anActionWidth, aButtonHeight);
	mSeatActionButton->Resize(aLeft + 2 * (anActionWidth + 8), anActionY, anActionWidth, aButtonHeight);
	mOtherSeatActionButton->Resize(aLeft + 3 * (anActionWidth + 8), anActionY, anActionWidth, aButtonHeight);
	mPreviousButton->Resize(0, 0, 0, 0);
	mNextButton->Resize(0, 0, 0, 0);

	for (int i = 0; i < RoomRowCount; ++i)
		mRoomRows[i]->Resize(0, 0, 0, 0);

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

	// Expandable 5-column x 2-row Avatar Grid inside recessed panelRect.
	constexpr int GridPadX = 14;
	constexpr int ChoiceGap = 8;
	const int aGridLeft = aPanel.mX + GridPadX;
	const int aGridW = std::max(100, aPanel.mWidth - GridPadX * 2);
	const int aChoiceWidth = (aGridW - (AvatarGridCols - 1) * ChoiceGap) / AvatarGridCols;
	const int aChoiceTop = aPanel.mY + 108;
	for (int i = 0; i < AvatarPresetCount; ++i)
	{
		const int slot = i % AvatarsPerPage;
		const int col = slot % AvatarGridCols;
		const int row = slot / AvatarGridCols;
		mAvatarChoices[i]->Resize(aGridLeft + col * (aChoiceWidth + ChoiceGap), aChoiceTop + row * 80, aChoiceWidth, 74);
	}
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

	constexpr int GridPadX = 24;
	constexpr int ChoiceGap = 8;
	const int aGridLeft = GetLeft() + GridPadX;
	const int aGridW = GetWidth() - GridPadX * 2;
	const int aChoiceWidth = (aGridW - (AvatarGridCols - 1) * ChoiceGap) / AvatarGridCols;
	const int aChoiceTop = GetTop() + 110;
	for (int i = 0; i < AvatarPresetCount; ++i)
	{
		const int slot = i % AvatarsPerPage;
		const int col = slot % AvatarGridCols;
		const int row = slot / AvatarGridCols;
		mAvatarChoices[i]->Resize(aGridLeft + col * (aChoiceWidth + ChoiceGap), aChoiceTop + row * 82, aChoiceWidth, 76);
	}
#endif
}

Rect RelayLobbyDialog::AvatarQqCardRect(const Rect& thePanel) const
{
	constexpr int GridPadX = 14;
	return Rect(thePanel.mX + GridPadX, thePanel.mY + 32, std::max(80, thePanel.mWidth - GridPadX * 2), 68);
}

Rect RelayLobbyDialog::LobbyPlayerCardRect()
{
#if defined(_WIN32) || defined(PVZ_RELAY_ONLINE)
	return ComputeLobbyLayout().playerCard;
#else
	const int aLeft = GetLeft() + 18;
	const int aWidth = GetWidth() - 36;
	return Rect(aLeft, GetTop() + 5, aWidth * 51 / 100, 46);
#endif
}

Rect RelayLobbyDialog::LobbyPublicTabRect()
{
#if defined(_WIN32) || defined(PVZ_RELAY_ONLINE)
	return ComputeLobbyLayout().publicTab;
#else
	return {};
#endif
}

Rect RelayLobbyDialog::LobbyLanTabRect()
{
#if defined(_WIN32) || defined(PVZ_RELAY_ONLINE)
	return ComputeLobbyLayout().lanTab;
#else
	return {};
#endif
}

Rect RelayLobbyDialog::LobbyServerPillRect()
{
#if defined(_WIN32) || defined(PVZ_RELAY_ONLINE)
	return ComputeLobbyLayout().serverPill;
#else
	return {};
#endif
}

Rect RelayLobbyDialog::LobbyRefreshPillRect()
{
#if defined(_WIN32) || defined(PVZ_RELAY_ONLINE)
	return ComputeLobbyLayout().refreshBtn;
#else
	return {};
#endif
}

Rect RelayLobbyDialog::RoomRowJoinRect(int theRow)
{
#if defined(_WIN32) || defined(PVZ_RELAY_ONLINE)
	if (theRow < 0 || theRow >= MaxVisibleRoomRows)
		return {};
	return ComputeLobbyLayout().joinRects[static_cast<std::size_t>(theRow)];
#else
	(void)theRow;
	return {};
#endif
}

Rect RelayLobbyDialog::RoomRowWatchRect(int theRow)
{
#if defined(_WIN32) || defined(PVZ_RELAY_ONLINE)
	if (theRow < 0 || theRow >= MaxVisibleRoomRows)
		return {};
	return ComputeLobbyLayout().watchRects[static_cast<std::size_t>(theRow)];
#else
	(void)theRow;
	return {};
#endif
}

Rect RelayLobbyDialog::AvatarConfirmRect(const Rect& thePanel) const
{
	const int aRight = thePanel.mX + thePanel.mWidth - 14;
	const int aY = thePanel.mY + thePanel.mHeight - 40;
	return Rect(aRight - 178, aY, 92, 30);
}

Rect RelayLobbyDialog::AvatarCancelRect(const Rect& thePanel) const
{
	const int aRight = thePanel.mX + thePanel.mWidth - 14;
	const int aY = thePanel.mY + thePanel.mHeight - 40;
	return Rect(aRight - 80, aY, 80, 30);
}

#ifdef PVZ_RELAY_ONLINE
namespace
{
std::string SanitizeAnnounceText(Sexy::_Font* font, std::string_view text)
{
	if (!font)
		return std::string(text);
	std::string out;
	out.reserve(text.size());
	size_t offset = 0;
	while (offset < text.size())
	{
		const size_t charStart = offset;
		char32_t ch = 0;
		if (!Sexy::UTF8DecodeNext(text, offset, ch))
			break;
		if (ch == U'\r' || ch == U'\n')
		{
			out.push_back(' ');
		}
		else if (ch == U' ' || ch == U'\t' || font->CharWidth(ch) > 0)
		{
			out.append(text.substr(charStart, offset - charStart));
		}
		else
		{
			out.push_back('?');
		}
	}
	return out;
}

std::vector<std::string> WrapAnnounceLines(Sexy::_Font* font, std::string_view text, int maxWidth, int maxLines = 2)
{
	std::vector<std::string> lines;
	if (!font || text.empty() || maxWidth <= 16 || maxLines <= 0)
		return lines;
	const std::string clean = SanitizeAnnounceText(font, text);
	std::string current;
	size_t offset = 0;
	while (offset < clean.size())
	{
		const size_t charStart = offset;
		char32_t ch = 0;
		if (!Sexy::UTF8DecodeNext(clean, offset, ch))
			break;
		std::string_view glyph = std::string_view(clean).substr(charStart, offset - charStart);
		std::string candidate = current;
		candidate.append(glyph);
		if (!current.empty() && font->StringWidth(candidate) > maxWidth)
		{
			lines.push_back(std::move(current));
			current.clear();
			if (static_cast<int>(lines.size()) >= maxLines)
				break;
			if (ch != U' ')
				current.append(glyph);
		}
		else
		{
			current = std::move(candidate);
		}
	}
	if (!current.empty() && static_cast<int>(lines.size()) < maxLines)
		lines.push_back(std::move(current));
	return lines;
}
}
#endif

#if defined(_WIN32) || defined(PVZ_RELAY_ONLINE)
RelayLobbyDialog::LobbyLayout RelayLobbyDialog::ComputeLobbyLayout() const
{
	LobbyLayout out;
	Sexy::_Font* bodyFont = RelaySlateUi::BodyFont();
	out.titleBottomY = GetHeaderBottomY();
	int y = out.titleBottomY;

	const auto* activeRoom = WaitingRoom();
#ifdef PVZ_RELAY_ONLINE
	const auto& status = mApp->mRelay ? mApp->mRelay->GetServerStatus() : mServerStatus;
	const bool isOnlineContext = mBrowseOnline || (activeRoom && (activeRoom->crossNetwork || !activeRoom->serverAddress.empty()));
	const bool showOnlinePill = status.online >= 0 && isOnlineContext;
	if (showOnlinePill)
	{
		const auto stats = std::vformat(mApp->GetString("RELAY_ONLINE_STATS", "{} online · {} rooms"),
			std::make_format_args(status.online, status.rooms));
		const std::string srvName = RelaySlateUi::TruncateUtf8(mOnlineServer.Label(), bodyFont, 150);
		out.statusPillText = srvName.empty() ? stats
			: std::vformat(mApp->GetString("RELAY_ONLINE_STATUS_PILL", "Server: {} · {}"),
				std::make_format_args(srvName, stats));
		out.showStatusPill = true;
	}
	else if (activeRoom && !activeRoom->crossNetwork && activeRoom->serverAddress.empty())
	{
		out.statusPillText = std::vformat(mApp->GetString("RELAY_LAN_STATUS_PILL", "LAN Room · Port {}"),
			std::make_format_args(activeRoom->port));
		out.showStatusPill = true;
	}
#elif defined(_WIN32)
	if (activeRoom)
	{
		out.statusPillText = std::vformat(mApp->GetString("RELAY_LAN_STATUS_PILL", "LAN Room · Port {}"),
			std::make_format_args(activeRoom->port));
		out.showStatusPill = true;
	}
#endif

	if (out.showStatusPill)
	{
		y += ScaleMetric(6);
		const int pillH = ScaleMetric(24);
		const int textW = bodyFont ? bodyFont->StringWidth(out.statusPillText) : 160;
		const int pillW = std::min(GetWidth() - ScaleMetric(20), textW + ScaleMetric(36));
		out.statusPill = Rect((mWidth - pillW) / 2, y, pillW, pillH);
		y = out.statusPill.mY + out.statusPill.mHeight;
	}

#ifdef PVZ_RELAY_ONLINE
	if (isOnlineContext)
	{
		const auto maintenance = status.Notice(*mApp, SDL_GetTicks());
		if (!maintenance.empty())
		{
			y += ScaleMetric(6);
			const int barH = ScaleMetric(24);
			out.hasBanner = true;
			out.isMaintenance = true;
			out.dismissible = false;
			out.bannerText = maintenance;
			out.bannerBar = Rect(GetLeft() + ScaleMetric(10), y, GetWidth() - ScaleMetric(20), barH);
			y = out.bannerBar.mY + out.bannerBar.mHeight;
		}
		else if (mBrowseOnline && !mApp->mRelay && mAnnouncement)
		{
			const auto unixNow = static_cast<std::int64_t>(std::time(nullptr));
			if (mAnnouncement->IsActiveAt(unixNow))
			{
				const bool isWarn = mAnnouncement->level == "warn";
				if (isWarn || mAnnouncement->id != mDismissedAnnounceId)
				{
					const int barW = GetWidth() - ScaleMetric(20);
					const int textW = std::max(40, barW - (isWarn ? 16 : 34));
					const auto lines = WrapAnnounceLines(bodyFont, mAnnouncement->text, textW, 2);
					const int barH = ScaleMetric(lines.size() >= 2 ? 36 : 24);
					y += ScaleMetric(6);
					out.hasBanner = true;
					out.isWarn = isWarn;
					out.dismissible = !isWarn;
					out.bannerText = mAnnouncement->text;
					out.bannerBar = Rect(GetLeft() + ScaleMetric(10), y, barW, barH);
					if (out.dismissible)
						out.bannerCloseBtn = Rect(out.bannerBar.mX + out.bannerBar.mWidth - 20,
							out.bannerBar.mY + (out.bannerBar.mHeight - 16) / 2, 16, 16);
					y = out.bannerBar.mY + out.bannerBar.mHeight;
				}
			}
		}
	}
#endif

	const int panelTop = y + ScaleMetric((out.showStatusPill || out.hasBanner) ? 6 : 8);
	const int fallbackBottom = mHeight - ScaleMetric(mContentInsets.mBottom + mBackgroundInsets.mBottom) -
		((mUiScale < 0.999f) ? std::max(28, ScaleMetric(IMAGE_BUTTON_LEFT->mHeight)) : IMAGE_BUTTON_LEFT->mHeight) +
		ScaleMetric(2);
	const int footerTopY = (mLawnNoButton && mLawnNoButton->mY > panelTop) ? mLawnNoButton->mY : fallbackBottom;
	const int panelBottom = std::max(panelTop + ScaleMetric(180), footerTopY - ScaleMetric(10));
	out.panelRect = Rect(GetLeft() + ScaleMetric(10), panelTop,
		std::max(120, GetWidth() - ScaleMetric(20)), std::max(160, panelBottom - panelTop));

	const int innerLeft = out.panelRect.mX + 8;
	const int innerW = std::max(100, out.panelRect.mWidth - 16);
	const int innerRight = innerLeft + innerW;
	const int funcY = out.panelRect.mY + 8;

	out.playerCard = Rect(innerLeft, funcY, innerW * 51 / 100, 46);
	out.changeAvatarPill = Rect(out.playerCard.mX + out.playerCard.mWidth - 68, out.playerCard.mY + 11, 62, 22);
	const int rightX = out.playerCard.mX + out.playerCard.mWidth + 10;
	const int rightW = std::max(40, innerRight - rightX);
#ifdef _WIN32
	out.publicTab = Rect(rightX, funcY, (rightW - 6) / 2, 20);
	out.lanTab = Rect(out.publicTab.mX + out.publicTab.mWidth + 6, funcY,
		std::max(20, innerRight - (out.publicTab.mX + out.publicTab.mWidth + 6)), 20);
#else
	out.publicTab = Rect(rightX, funcY, rightW, 20);
	out.lanTab = Rect(0, 0, 0, 0);
#endif
#ifdef PVZ_RELAY_ONLINE
	const auto pills = RelayCloudSaveLayout::ComputeLobbyTopPills(rightX, funcY + 26, innerRight, false);
	out.serverPill = Rect(pills.serverPill.x, pills.serverPill.y, pills.serverPill.w, pills.serverPill.h);
#else
	out.serverPill = Rect(rightX, funcY + 26, rightW, 20);
#endif

	// Bottom 3 stone action buttons inside panelRect with symmetric 10px bottom margin.
	out.actionBtnH = (mUiScale < 0.999f)
		? std::max(28, ScaleMetric(IMAGE_BUTTON_LEFT->mHeight))
		: IMAGE_BUTTON_LEFT->mHeight;
	out.actionBtnY = out.panelRect.mY + out.panelRect.mHeight - 10 - out.actionBtnH;
	const int aCapW = IMAGE_BUTTON_LEFT->mWidth + IMAGE_BUTTON_RIGHT->mWidth;
	const int aMidW = std::max(1, IMAGE_BUTTON_MIDDLE->mWidth);
	const int aMaxTripleW = (innerW - 2 * 10) / 3;
	out.actionBtnW = (mUiScale < 0.999f)
		? std::max(40, aMaxTripleW)
		: (aCapW + std::max(0, (aMaxTripleW - aCapW) / aMidW) * aMidW);
	out.leftBtnX = innerLeft;
	out.centerBtnX = innerLeft + (innerW - out.actionBtnW) / 2;
	out.rightBtnX = innerRight - out.actionBtnW;

	// Determine notice text for Room List view so listBox height adapts cleanly.
	out.noticeText = mApp->mRelayLobbyNotice;
	out.noticeIsError = !out.noticeText.empty();
	if (IsLeaving())
	{
		out.noticeText = mApp->GetString("RELAY_MATCH_ENDING", "Leaving the room...");
		out.noticeIsError = false;
	}
	else if (mApp->mRelay)
	{
		out.noticeText = mApp->GetString("RELAY_CONNECTING", "Connecting to server...");
		out.noticeIsError = false;
	}
	else if (!out.noticeIsError)
	{
		const auto* aSelected = SelectedRoom();
		if (aSelected && !CanJoinListing(*aSelected) && aSelected->occupied >= aSelected->capacity)
			out.noticeText = RelayRoomError(*mApp, "FULL");
#ifdef PVZ_RELAY_ONLINE
		else if (mBrowseOnline && mPublicUnavailable && mPublicError != "NO_SERVER" && !mPublicError.empty())
		{
			out.noticeText = RelayServerError(*mApp, mPublicError);
			out.noticeIsError = mPublicError != "LOCAL_PERMISSION_PENDING" && mPublicError != "CHECKING_SERVER" &&
				mPublicError != "FETCHING_OFFICIAL_LIST";
			const auto aName = mOnlineServer.Label();
			if (out.noticeIsError && !aName.empty())
				out.noticeText = std::vformat(mApp->GetString("RELAY_ONLINE_NODE_FAILURE", "{}: {}"),
					std::make_format_args(aName, out.noticeText));
		}
#endif
	}

	const int listTop = funcY + 46 + 8;
	int listBottom = out.actionBtnY - 10;
	if (!out.noticeText.empty())
	{
		out.noticeRect = Rect(innerLeft, out.actionBtnY - 20, innerW, 16);
		listBottom = out.noticeRect.mY - 4;
	}
	out.listBox = Rect(innerLeft, listTop, innerW, std::max(96, listBottom - listTop));
	out.listHeaderBar = Rect(out.listBox.mX + 2, out.listBox.mY + 2, std::max(0, out.listBox.mWidth - 4), 20);
	out.footerBar = Rect(out.listBox.mX + 2, out.listBox.mY + out.listBox.mHeight - 28,
		std::max(0, out.listBox.mWidth - 4), 26);

	const int rowLeft = out.listBox.mX + 6;
	const int rowW = std::max(100, out.listBox.mWidth - 12);
	constexpr int watchW = 54;
	constexpr int btnGap = 6;
	constexpr int joinW = 64;
	constexpr int rightPad = 4;
	const int watchX = rowLeft + rowW - rightPad - watchW;
	const int joinX = watchX - btnGap - joinW;
	out.colActionsX = joinX;
	out.colActionsW = (watchX + watchW) - joinX;
	out.colRoomX = rowLeft + 6;
	out.colRoomW = rowW * 28 / 100;
	out.colHostX = rowLeft + out.colRoomW;
	out.colHostW = rowW * 19 / 100;
	out.colInfoX = out.colHostX + out.colHostW;
	out.colInfoW = std::max(40, joinX - out.colInfoX - 6);

	out.rowsStartY = out.listHeaderBar.mY + out.listHeaderBar.mHeight + 4;
	const int availRowsH = std::max(26, out.footerBar.mY - out.rowsStartY - 2);
	out.rowGap = 3;
	out.rowsPerPage = std::clamp((availRowsH + out.rowGap) / (26 + out.rowGap), 3, MaxVisibleRoomRows);
	out.rowHeight = std::clamp((availRowsH - (out.rowsPerPage - 1) * out.rowGap) / out.rowsPerPage, 25, 32);
	const int rowBtnH = std::clamp(out.rowHeight - 6, 19, 22);
	for (int i = 0; i < out.rowsPerPage; ++i)
	{
		const int ry = out.rowsStartY + i * (out.rowHeight + out.rowGap);
		const int by = ry + (out.rowHeight - rowBtnH) / 2;
		out.rowRects[static_cast<std::size_t>(i)] = Rect(rowLeft, ry, rowW, out.rowHeight);
		out.joinRects[static_cast<std::size_t>(i)] = Rect(joinX, by, joinW, rowBtnH);
		out.watchRects[static_cast<std::size_t>(i)] = Rect(watchX, by, watchW, rowBtnH);
	}

	// Footer bar: left hint, right-aligned [Prev] 1/2 [Next]  [Refresh].
	const int fBtnH = 22;
	const int fBtnY = out.footerBar.mY + (out.footerBar.mHeight - fBtnH) / 2;
	const std::string refreshLabel = mApp->GetString("RELAY_LOBBY_REFRESH", "Refresh");
	const int refreshW = std::max(54, (bodyFont ? bodyFont->StringWidth(refreshLabel) : 40) + 16);
	out.refreshBtn = Rect(out.footerBar.mX + out.footerBar.mWidth - 6 - refreshW, fBtnY, refreshW, fBtnH);

	out.totalPages = std::max(1, (static_cast<int>(mRooms.size()) + out.rowsPerPage - 1) / out.rowsPerPage);
	out.hasPages = out.totalPages > 1;
	if (out.hasPages)
	{
		const std::string prevLabel = mApp->GetString("RELAY_ROOMS_PREVIOUS", "Previous");
		const std::string nextLabel = mApp->GetString("RELAY_ROOMS_NEXT", "Next");
		const int curPage = std::clamp(mRoomPage + 1, 1, out.totalPages);
		const std::string pageText = std::format("{}/{}", curPage, out.totalPages);
		const int nextW = std::max(54, (bodyFont ? bodyFont->StringWidth(nextLabel) : 40) + 14);
		const int prevW = std::max(54, (bodyFont ? bodyFont->StringWidth(prevLabel) : 40) + 14);
		const int pageW = std::max(30, (bodyFont ? bodyFont->StringWidth(pageText) : 24) + 8);
		out.nextPageBtn = Rect(out.refreshBtn.mX - 12 - nextW, fBtnY, nextW, fBtnH);
		out.pageIndicator = Rect(out.nextPageBtn.mX - 6 - pageW, fBtnY, pageW, fBtnH);
		out.prevPageBtn = Rect(out.pageIndicator.mX - 6 - prevW, fBtnY, prevW, fBtnH);
	}
	const int toolLeft = out.hasPages ? out.prevPageBtn.mX : out.refreshBtn.mX;
	out.footerHint = Rect(out.footerBar.mX + 6, fBtnY, std::max(20, toolLeft - (out.footerBar.mX + 6) - 12), fBtnH);
	return out;
}
#endif

#ifdef PVZ_RELAY_ONLINE
void RelayLobbyDialog::MaybeFetchAnnouncement(std::uint64_t theTime, bool theEnterDebounce)
{
	if (!mBrowseOnline || mApp->mRelay || mAnnounceQuery)
		return;
	if (theEnterDebounce && mLastAnnounceFetchMs != 0 && theTime - mLastAnnounceFetchMs < 30000)
		return;
	if (!theEnterDebounce && mLastAnnounceFetchMs != 0 && theTime - mLastAnnounceFetchMs < 180000)
		return;
	mLastAnnounceFetchMs = theTime;
	mAnnounceQuery = std::make_unique<RelayOnline::AnnounceQuery>("https://pvz.diuse.work/announce.json");
}

Rect RelayLobbyDialog::UpdateEntryRect()
{
	return Rect(GetLeft() + 4, std::max(8, GetHeaderBottomY() - 36), 144, 32);
}
#endif

void RelayLobbyDialog::Draw(Graphics* g)
{
#if defined(_WIN32) || defined(PVZ_RELAY_ONLINE)
	const auto* activeRoom = WaitingRoom();
	if (activeRoom)
	{
		const bool isOnlineRoom = activeRoom->crossNetwork || !activeRoom->serverAddress.empty();
		mDialogHeader = isOnlineRoom
			? mApp->GetString("RELAY_ROOM_TITLE_ONLINE", "Online Room")
			: mApp->GetString("RELAY_ROOM_TITLE_LAN", "LAN Room");
	}
	else
	{
		mDialogHeader = mApp->GetString("RELAY_LOBBY_TITLE", "Multiplayer Lobby");
	}
#endif
	LawnDialog::Draw(g);
#if defined(_WIN32) || defined(PVZ_RELAY_ONLINE)
	const LobbyLayout layout = ComputeLobbyLayout();
#ifdef PVZ_RELAY_ONLINE
	if (mApp->HasOptionalUpdate() && !mAvatarPickerOpen)
	{
		const Rect r = UpdateEntryRect();
		const bool hover = mWidgetManager && r.Contains(mWidgetManager->mLastMouseX - mX, mWidgetManager->mLastMouseY - mY);
		RelaySlateUi::DrawNativeStoneButtonFrame(g, {r.mX, r.mY, r.mWidth, r.mHeight}, false, hover, true);
		RelaySlateUi::DrawTextClipped(g, mApp->GetString("RELAY_UPDATE_AVAILABLE_BTN", "Update Available"),
			RelaySlateUi::BodyFont(), RelaySlateUi::Colors::TextTitle,
			{r.mX + 8, r.mY, std::max(1, r.mWidth - 16), r.mHeight}, DS_ALIGN_CENTER, true);
	}
#endif
	if (layout.showStatusPill)
	{
		RelaySlateUi::DrawStatusPill(g,
			{layout.statusPill.mX, layout.statusPill.mY, layout.statusPill.mWidth, layout.statusPill.mHeight},
			layout.statusPillText, true, RelaySlateUi::BodyFont(), 2);
	}
#ifdef PVZ_RELAY_ONLINE
	if (layout.hasBanner)
	{
		const RelaySlateUi::Box barBox{layout.bannerBar.mX, layout.bannerBar.mY, layout.bannerBar.mWidth, layout.bannerBar.mHeight};
		if (layout.isMaintenance)
		{
			RelaySlateUi::DrawClosedBeveledBox(g, barBox, 2,
				Color(88, 30, 22, 238), Color(214, 96, 78, 240), 1, false);
			RelaySlateUi::DrawTextClipped(g, layout.bannerText, RelaySlateUi::BodyFont(), RelaySlateUi::Colors::TextTitle,
				{barBox.x + 8, barBox.y, std::max(20, barBox.w - 16), barBox.h}, DS_ALIGN_CENTER, true);
		}
		else
		{
			const Color bg = layout.isWarn ? Color(98, 36, 22, 240) : Color(34, 58, 92, 238);
			const Color border = layout.isWarn ? Color(235, 168, 76, 235) : Color(124, 176, 236, 220);
			RelaySlateUi::DrawClosedBeveledBox(g, barBox, 2, bg, border, 1, false);
			Sexy::_Font* font = RelaySlateUi::BodyFont();
			const int rightPad = layout.dismissible ? 26 : 8;
			const RelaySlateUi::Box textBox{barBox.x + 8, barBox.y + 1, std::max(20, barBox.w - 8 - rightPad), barBox.h - 2};
			const auto lines = WrapAnnounceLines(font, layout.bannerText, textBox.w, 2);
			if (!lines.empty())
			{
				const int lineH = std::max(14, textBox.h / static_cast<int>(lines.size()));
				const int totalH = lineH * static_cast<int>(lines.size());
				int rowY = textBox.y + (textBox.h - totalH) / 2;
				for (const auto& line : lines)
				{
					RelaySlateUi::DrawTextClipped(g, line, font, Color(252, 246, 232),
						{textBox.x, rowY, textBox.w, lineH}, DS_ALIGN_CENTER, true);
					rowY += lineH;
				}
			}
			if (layout.dismissible)
			{
				const int mx = mWidgetManager ? mWidgetManager->mLastMouseX - mX : -1;
				const int my = mWidgetManager ? mWidgetManager->mLastMouseY - mY : -1;
				const bool hovered = layout.bannerCloseBtn.Contains(mx, my);
				g->SetColor(hovered ? Color(255, 255, 255, 255) : Color(210, 224, 240, 220));
				const int x0 = layout.bannerCloseBtn.mX + 4;
				const int y0 = layout.bannerCloseBtn.mY + 4;
				const int x1 = layout.bannerCloseBtn.mX + layout.bannerCloseBtn.mWidth - 5;
				const int y1 = layout.bannerCloseBtn.mY + layout.bannerCloseBtn.mHeight - 5;
				g->DrawLineAA(x0, y0, x1, y1);
				g->DrawLineAA(x0 + 1, y0, x1 + 1, y1);
				g->DrawLineAA(x1, y0, x0, y1);
				g->DrawLineAA(x1 + 1, y0, x0 + 1, y1);
			}
		}
	}
#endif
	const Rect& aPanel = layout.panelRect;
	DrawRoomPanel(g, aPanel, RelaySlateUi::Colors::PanelBg);
	if (mAvatarPickerOpen)
	{
		DrawAvatarPicker(g, aPanel);
	}
	else if (const auto* aRoom = WaitingRoom())
		DrawWaitingRoom(g, aPanel, *aRoom);
	else
	{
		DrawRooms(g, layout);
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
		mApp->CheckRelayVersionError(anError);
		if (aRelay.IsRoomClosed() || aRelay.GetStatus() == RelayClient::Status::Rejected)
		{
			if (!IsLeaving())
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
	if (mAnnounceQuery)
	{
		std::optional<RelayOnline::Announcement> fetched;
		if (mAnnounceQuery->Poll(fetched))
		{
			mAnnounceQuery.reset();
			if (fetched)
			{
				mAnnouncement = std::move(fetched);
				MarkDirty();
			}
		}
	}
	if (mBrowseOnline && !mApp->mRelay)
	{
		MaybeFetchAnnouncement(aTime, false);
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
				mRooms = RelayClient::DiscoverRooms(mPublicUnavailable, &mPublicError, mBrowseOnline, &completed, mManualRoomRefresh);
				mManualRoomRefresh = false;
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
		const bool conflict = mPublicError == "VERSION" || mPublicError == "VERSION_OUTDATED";
		if (conflict && !mVersionConflict)
			mApp->CheckRelayVersionError(mPublicError);
		if (conflict || mPublicError.empty())
			mVersionConflict = conflict;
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
		const int aRowsPerPage = ComputeLobbyLayout().rowsPerPage;
		const int aLastPage = std::max(0, (static_cast<int>(mRooms.size()) - 1) / aRowsPerPage);
		if (const auto* aRoom = SelectedRoom())
			mRoomPage = static_cast<int>(aRoom - mRooms.data()) / aRowsPerPage;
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
		// An incompatible node can be rotated out before the room-list poll.
		if (IsOnlineProtocolIncompatible() || health.error == "VERSION" || health.error == "VERSION_OUTDATED")
		{
			if (!mVersionConflict)
				mApp->CheckRelayVersionError("VERSION");
			mVersionConflict = true;
		}
		const bool wasCloudEnabled = mOnlineCloudSaveEnabled;
		const bool wasProfileSyncEnabled = mOnlineProfileSyncEnabled;
		const auto caps = health.error.empty() ? RelayOnline::CapabilitiesFor(mOnlineServer) : RelayOnline::Capabilities{};
		mOnlineCloudSaveEnabled = caps.cloud;
		mOnlineProfileSyncEnabled = caps.profile;
		mOnlineQqAvatarEnabled = caps.avatar;
		mApp->AvatarCache().SetEnabled(caps.avatar);
		if (mOnlineQqAvatarEnabled)
			mApp->AvatarCache().SetServer(mOnlineServer.address, mOnlineServer.allowInsecure);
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
	mOnlineCloudSaveEnabled = false;
	mOnlineProfileSyncEnabled = false;
	mCloudAuthQuery.reset();
	mOnlineQqAvatarEnabled = false;
	mApp->AvatarCache().ClearServer();
	mNextOnlineHealthCheck = 0;
	if (!theOnline)
	{
		mAnnounceQuery.reset();
	}
	else
	{
		if (mDismissedAnnounceId.empty())
			mDismissedAnnounceId = RelayOnline::LoadDismissedAnnounceId();
		MaybeFetchAnnouncement(SDL_GetTicks(), true);
	}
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
	UpdateRoomControls();
}

void RelayLobbyDialog::RefreshCloudSaveStatus()
{
	if (mCloudAuthQuery)
		return;
	if (!mBrowseOnline || !mOnlineCloudSaveEnabled || mOnlineServer.address.empty() || !RelayOnline::HasCloudSaveKey())
	{
		mCloudAuthQuery.reset();
		return;
	}
	mCloudAuthQuery = std::make_unique<RelayOnline::CloudAuthQuery>(mOnlineServer, RelayOnline::CloudSaveKey());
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
void RelayLobbyDialog::DrawRooms(Graphics* g, const LobbyLayout& theLayout)
{
	const int aMouseX = mWidgetManager ? mWidgetManager->mLastMouseX - mX : -1;
	const int aMouseY = mWidgetManager ? mWidgetManager->mLastMouseY - mY : -1;
	const bool aMouseDown = mWidgetManager && mWidgetManager->IsLeftButtonDown();
	Sexy::_Font* bodyFont = RelaySlateUi::BodyFont();

	// 1. Top dual-zone compact function bar: Left = local player card; Right = [Public | LAN] + Server pill.
	const Rect& aPlayerCard = theLayout.playerCard;
	const RelaySlateUi::Box playerBox{aPlayerCard.mX, aPlayerCard.mY, aPlayerCard.mWidth, aPlayerCard.mHeight};
	RelaySlateUi::DrawSecondaryPanel(g, playerBox, false);

	const Rect aThumb(aPlayerCard.mX + 5, aPlayerCard.mY + 5, 34, 34);
	BattleHud::DrawBeveledRect(g, aThumb.mX, aThumb.mY, aThumb.mWidth, aThumb.mHeight, 1, Color(18, 24, 36, 235));
	BattleHud::DrawBeveledOutline(g, aThumb.mX, aThumb.mY, aThumb.mWidth, aThumb.mHeight, 1, RelaySlateUi::Colors::StatusPillBorder);
	{
		const bool showSelfQq =
#ifdef PVZ_RELAY_ONLINE
			mBrowseOnline && mApp->ShouldSendQqAvatarForOnline() && !mApp->SelfQqAvatarToken().empty();
#else
			false;
#endif
		mApp->mReanimatorCache->DrawRelayAvatar(g, Rect(aThumb.mX + 2, aThumb.mY + 2, aThumb.mWidth - 4, aThumb.mHeight - 4),
			mSelectedAvatar,
			showSelfQq ? std::string_view(mApp->SelfQqAvatarToken()) : std::string_view{},
			showSelfQq ? mApp->SelfQqAvatarRev() : 0);
	}

	const Rect& aChangePill = theLayout.changeAvatarPill;
	RelaySlateUi::DrawSlateButton(g, {aChangePill.mX, aChangePill.mY, aChangePill.mWidth, aChangePill.mHeight},
		mApp->GetString("RELAY_LOBBY_CHANGE_AVATAR", "Change Avatar"),
		false, aChangePill.Contains(aMouseX, aMouseY), !mApp->mRelay, bodyFont,
		aMouseDown && aChangePill.Contains(aMouseX, aMouseY));

	const int aNameX = aThumb.mX + aThumb.mWidth + 8;
	const int aNameW = std::max(24, aChangePill.mX - aNameX - 6);
	RelaySlateUi::DrawTextClipped(g, mApp->GetString("RELAY_LOBBY_LOCAL_PLAYER", "Local player"),
		bodyFont, RelaySlateUi::Colors::TextSecondary,
		{aNameX, aPlayerCard.mY + 4, aNameW, 16}, DS_ALIGN_LEFT);
	if (mApp->mPlayerInfo)
		RelaySlateUi::DrawTextClipped(g, mApp->mPlayerInfo->mName,
			RelaySlateUi::HeadingFont(), RelaySlateUi::Colors::TextPrimary,
			{aNameX, aPlayerCard.mY + 20, aNameW, 20}, DS_ALIGN_LEFT);

#ifdef PVZ_RELAY_ONLINE
	const auto drawModeTab = [&](const Rect& r, const std::string& label, bool active) {
		if (r.mWidth <= 0 || r.mHeight <= 0)
			return;
		const bool enabled = !mApp->mRelay;
		const bool hovered = enabled && r.Contains(aMouseX, aMouseY);
		const Color bg = !enabled ? RelaySlateUi::Colors::DisabledBg
			: active ? RelaySlateUi::Colors::SelectedCardBg
			: hovered ? Color(42, 52, 72, 245) : RelaySlateUi::Colors::CardBg;
		const Color border = !enabled ? RelaySlateUi::Colors::DisabledBorder
			: active ? RelaySlateUi::Colors::GoldBorder : RelaySlateUi::Colors::CardBorder;
		const Color textCol = !enabled ? RelaySlateUi::Colors::DisabledText
			: active ? RelaySlateUi::Colors::TextTitle : RelaySlateUi::Colors::MutedLightText;
		BattleHud::DrawBeveledRect(g, r.mX, r.mY, r.mWidth, r.mHeight, 2, bg);
		BattleHud::DrawBeveledOutline(g, r.mX, r.mY, r.mWidth, r.mHeight, 2, border);
		if (enabled && active)
			BattleHud::DrawBeveledOutline(g, r.mX + 1, r.mY + 1, std::max(0, r.mWidth - 2), std::max(0, r.mHeight - 2), 1,
				Color(232, 186, 84, 185));
		RelaySlateUi::DrawTextClipped(g, label, bodyFont, textCol,
			{r.mX + 4, r.mY, std::max(1, r.mWidth - 8), r.mHeight}, DS_ALIGN_CENTER, enabled && active);
	};
	drawModeTab(theLayout.publicTab, mApp->GetString("RELAY_ONLINE_SWITCH_PUBLIC", "Online Rooms"), mBrowseOnline);
#ifdef _WIN32
	drawModeTab(theLayout.lanTab, mApp->GetString("RELAY_ONLINE_SWITCH_LAN", "LAN Rooms"), !mBrowseOnline);
#endif
	if (mBrowseOnline)
	{
		const Rect& aServerPill = theLayout.serverPill;
		const auto aServerName = mOnlineServer.Label();
		const std::string aServerLabel = aServerName.empty()
			? mApp->GetString("RELAY_ONLINE_SERVERS", "Servers")
			: std::vformat(mApp->GetString("RELAY_CREATE_SERVER_PILL", "Server: {}"), std::make_format_args(aServerName));
		const bool enabled = !mApp->mRelay;
		const bool hovered = enabled && aServerPill.Contains(aMouseX, aMouseY);
		const Color bg = !enabled ? RelaySlateUi::Colors::DisabledBg
			: hovered ? Color(46, 58, 80, 245) : RelaySlateUi::Colors::StatusPillBg;
		const Color border = !enabled ? RelaySlateUi::Colors::DisabledBorder : RelaySlateUi::Colors::StatusPillBorder;
		const Color textCol = !enabled ? RelaySlateUi::Colors::DisabledText : RelaySlateUi::Colors::StatusText;
		RelaySlateUi::DrawClosedBeveledBox(g, {aServerPill.mX, aServerPill.mY, aServerPill.mWidth, aServerPill.mHeight},
			2, bg, border, 1, false);
		RelaySlateUi::DrawTextClipped(g, aServerLabel, bodyFont, textCol,
			{aServerPill.mX + 6, aServerPill.mY, std::max(1, aServerPill.mWidth - 12), aServerPill.mHeight}, DS_ALIGN_CENTER);
	}
#endif

	// 2. Middle recessed dark-slate room list container (elastic height).
	const Rect& aListBox = theLayout.listBox;
	RelaySlateUi::DrawSecondaryPanel(g, {aListBox.mX, aListBox.mY, aListBox.mWidth, aListBox.mHeight}, false);

	// Fixed table header row with symmetric column alignment.
	const Rect& aHdr = theLayout.listHeaderBar;
	{
		g->SetColor(Color(30, 39, 56, 245));
		g->FillRect(aHdr.mX, aHdr.mY, aHdr.mWidth, aHdr.mHeight);
	}
	RelaySlateUi::DrawTextClipped(g, mApp->GetString("RELAY_LOBBY_COL_ROOM", "Room"),
		bodyFont, RelaySlateUi::Colors::MutedLightText, {theLayout.colRoomX, aHdr.mY, theLayout.colRoomW - 8, aHdr.mHeight}, DS_ALIGN_LEFT);
	RelaySlateUi::DrawTextClipped(g, mApp->GetString("RELAY_LOBBY_COL_HOST", "Host"),
		bodyFont, RelaySlateUi::Colors::MutedLightText, {theLayout.colHostX, aHdr.mY, theLayout.colHostW - 6, aHdr.mHeight}, DS_ALIGN_LEFT);
	RelaySlateUi::DrawTextClipped(g, mApp->GetString("RELAY_LOBBY_COL_INFO", "Players / Mode"),
		bodyFont, RelaySlateUi::Colors::MutedLightText, {theLayout.colInfoX, aHdr.mY, theLayout.colInfoW, aHdr.mHeight}, DS_ALIGN_LEFT);
	RelaySlateUi::DrawTextClipped(g, mApp->GetString("RELAY_LOBBY_COL_ACTIONS", "Actions"),
		bodyFont, RelaySlateUi::Colors::MutedLightText, {theLayout.colActionsX, aHdr.mY, theLayout.colActionsW, aHdr.mHeight}, DS_ALIGN_CENTER);
	{
		Graphics divG(*g);
		divG.SetColor(Color(68, 82, 108, 220));
		divG.FillRect(aHdr.mX, aHdr.mY + aHdr.mHeight, aHdr.mWidth, 1);
	}

	auto aHint = mApp->GetString("RELAY_ROOMS_FALLBACK", "Create a room or enter the host's address.");
#ifdef PVZ_RELAY_ONLINE
	if (mBrowseOnline)
		aHint = mOnlineServer.address.empty()
			? std::string{} : mApp->GetString("RELAY_ONLINE_ROOM_HINT", "Create a room or join from an invitation.");
#endif

	if (mRooms.empty())
	{
		const int emptyCenterY = aHdr.mY + aHdr.mHeight + (theLayout.footerBar.mY - (aHdr.mY + aHdr.mHeight)) / 2;
		RelaySlateUi::DrawTextClipped(g, mApp->GetString("RELAY_ROOMS_NONE", "No rooms found"),
			RelaySlateUi::HeadingFont(), RelaySlateUi::Colors::TextPrimary,
			{aListBox.mX + 12, emptyCenterY - 22, aListBox.mWidth - 24, 24}, DS_ALIGN_CENTER);
		RelaySlateUi::DrawTextClipped(g, aHint, bodyFont, RelaySlateUi::Colors::TextSecondary,
			{aListBox.mX + 12, emptyCenterY + 4, aListBox.mWidth - 24, 20}, DS_ALIGN_CENTER);
	}
	else
	{
		const int aStart = mRoomPage * theLayout.rowsPerPage;
		const int aEnd = std::min(aStart + theLayout.rowsPerPage, static_cast<int>(mRooms.size()));
		for (int i = aStart; i < aEnd; ++i)
		{
			const int rowIdx = i - aStart;
			const auto& aRoom = mRooms[i];
			const Rect& aRow = theLayout.rowRects[static_cast<std::size_t>(rowIdx)];
			const Rect& aJoinRect = theLayout.joinRects[static_cast<std::size_t>(rowIdx)];
			const Rect& aWatchRect = theLayout.watchRects[static_cast<std::size_t>(rowIdx)];
			const bool rowHovered = aRow.Contains(aMouseX, aMouseY);
			const Color rowBg = rowHovered ? Color(48, 62, 86, 235)
				: (rowIdx % 2 == 0) ? Color(28, 36, 52, 220) : Color(34, 44, 62, 220);
			BattleHud::DrawBeveledRect(g, aRow.mX, aRow.mY, aRow.mWidth, aRow.mHeight, 1, rowBg);
			g->SetColor(Color(56, 68, 92, 160));
			g->FillRect(aRow.mX, aRow.mY + aRow.mHeight - 1, aRow.mWidth, 1);

			const auto aHost = aRoom.host.empty() ? mApp->GetString("RELAY_ROOM_DEFAULT_PLAYER", "Player") : aRoom.host;
			const auto aName = !aRoom.name.empty() ? aRoom.name
				: std::vformat(mApp->GetString("RELAY_ROOM_DEFAULT_NAMED", "{}'s Room"), std::make_format_args(aHost));
			RelaySlateUi::DrawTextClipped(g, aName, bodyFont, RelaySlateUi::Colors::TextPrimary,
				{theLayout.colRoomX, aRow.mY, theLayout.colRoomW - 10, aRow.mHeight}, DS_ALIGN_LEFT);
			RelaySlateUi::DrawTextClipped(g, aHost, bodyFont, RelaySlateUi::Colors::MutedLightText,
				{theLayout.colHostX, aRow.mY, theLayout.colHostW - 6, aRow.mHeight}, DS_ALIGN_LEFT);

			// Mode micro-capsule + players/difficulty info (never routed through PvzpStringTranslate).
			const bool isScore = aRoom.gameMode == RelayClient::GameMode::Score;
			const std::string modeLabel = isScore
				? mApp->GetString("RELAY_MODE_SHORT_SCORE", "Score")
				: mApp->GetString("RELAY_MODE_SHORT_RACE", "Race");
			constexpr int pillH = 18;
			const int pillW = std::max(34, (bodyFont ? bodyFont->StringWidth(modeLabel) : 26) + 12);
			const int pillY = aRow.mY + (aRow.mHeight - pillH) / 2;
			const RelaySlateUi::Box modePill{theLayout.colInfoX, pillY, pillW, pillH};
			RelaySlateUi::DrawClosedBeveledBox(g, modePill, 2,
				isScore ? Color(232, 186, 84, 240) : Color(42, 58, 86, 235),
				isScore ? Color(245, 215, 110, 255) : Color(96, 128, 172, 255), 1, false);
			RelaySlateUi::DrawTextClipped(g, modeLabel, bodyFont,
				isScore ? Color(30, 24, 16) : Color(220, 232, 250),
				{modePill.x + 2, modePill.y, std::max(1, modePill.w - 4), modePill.h}, DS_ALIGN_CENTER, false);

			const int detailX = modePill.Right() + 6;
			const int detailW = std::max(16, aJoinRect.mX - detailX - 6);
			const std::string aDetails = isScore
				? std::format("{}/{}", aRoom.occupied, aRoom.capacity)
				: std::format("{}/{} · {}", aRoom.occupied, aRoom.capacity, RelayDifficultyName(*mApp, aRoom.difficulty));
			RelaySlateUi::DrawTextClipped(g, aDetails, bodyFont, RelaySlateUi::Colors::MutedLightText,
				{detailX, aRow.mY, detailW, aRow.mHeight}, DS_ALIGN_LEFT);

			const bool canJoin = CanJoinListing(aRoom) && !mApp->mRelay;
			std::string aJoinLabel;
			if (aRoom.started)
				aJoinLabel = mApp->GetString("RELAY_LOBBY_IN_GAME", "In Game");
			else if (!CanJoinListing(aRoom))
				aJoinLabel = mApp->GetString("RELAY_LOBBY_ROOM_FULL", "Full");
			else if (aRoom.locked)
				aJoinLabel = mApp->GetString("RELAY_LOBBY_ENTER_PASSWORD", "Password");
			else
				aJoinLabel = mApp->GetString("RELAY_LOBBY_QUICK_JOIN", "Join");
			const bool joinHover = canJoin && aJoinRect.Contains(aMouseX, aMouseY);
			RelaySlateUi::DrawSlateButton(g, {aJoinRect.mX, aJoinRect.mY, aJoinRect.mWidth, aJoinRect.mHeight},
				aJoinLabel, true, joinHover, canJoin, bodyFont, aMouseDown && joinHover);
			const bool canWatch = aRoom.allowSpectate && !mApp->mRelay;
			const bool watchHover = canWatch && aWatchRect.Contains(aMouseX, aMouseY);
			RelaySlateUi::DrawSlateButton(g, {aWatchRect.mX, aWatchRect.mY, aWatchRect.mWidth, aWatchRect.mHeight},
				mApp->GetString("RELAY_ROOM_WATCH_JOIN", "Spectate"),
				false, watchHover, canWatch, bodyFont, aMouseDown && watchHover);
		}
	}

	// List footer bar: hint left-aligned, right-aligned [Prev] 1/2 [Next]  [Refresh].
	RelaySlateUi::DrawTextClipped(g,
		mApp->GetString("RELAY_LOBBY_ROW_HINT_BUTTONS", "Click Join or Spectate to enter a room"),
		bodyFont, RelaySlateUi::Colors::TextSecondary,
		{theLayout.footerHint.mX, theLayout.footerHint.mY, theLayout.footerHint.mWidth, theLayout.footerHint.mHeight}, DS_ALIGN_LEFT);
	if (theLayout.hasPages)
	{
		const bool prevEnabled = !mApp->mRelay && mRoomPage > 0;
		const bool nextEnabled = !mApp->mRelay && (mRoomPage + 1) < theLayout.totalPages;
		const bool prevHover = prevEnabled && theLayout.prevPageBtn.Contains(aMouseX, aMouseY);
		const bool nextHover = nextEnabled && theLayout.nextPageBtn.Contains(aMouseX, aMouseY);
		RelaySlateUi::DrawSlateButton(g,
			{theLayout.prevPageBtn.mX, theLayout.prevPageBtn.mY, theLayout.prevPageBtn.mWidth, theLayout.prevPageBtn.mHeight},
			mApp->GetString("RELAY_ROOMS_PREVIOUS", "Previous"),
			false, prevHover, prevEnabled, bodyFont, aMouseDown && prevHover);
		RelaySlateUi::DrawTextClipped(g, std::format("{}/{}", std::clamp(mRoomPage + 1, 1, theLayout.totalPages), theLayout.totalPages),
			bodyFont, RelaySlateUi::Colors::MutedLightText,
			{theLayout.pageIndicator.mX, theLayout.pageIndicator.mY, theLayout.pageIndicator.mWidth, theLayout.pageIndicator.mHeight},
			DS_ALIGN_CENTER);
		RelaySlateUi::DrawSlateButton(g,
			{theLayout.nextPageBtn.mX, theLayout.nextPageBtn.mY, theLayout.nextPageBtn.mWidth, theLayout.nextPageBtn.mHeight},
			mApp->GetString("RELAY_ROOMS_NEXT", "Next"),
			false, nextHover, nextEnabled, bodyFont, aMouseDown && nextHover);
	}
	const bool refreshEnabled = !mApp->mRelay;
	const bool refreshHover = refreshEnabled && theLayout.refreshBtn.Contains(aMouseX, aMouseY);
	RelaySlateUi::DrawSlateButton(g,
		{theLayout.refreshBtn.mX, theLayout.refreshBtn.mY, theLayout.refreshBtn.mWidth, theLayout.refreshBtn.mHeight},
		mApp->GetString("RELAY_LOBBY_REFRESH", "Refresh"),
		false, refreshHover, refreshEnabled, bodyFont, aMouseDown && refreshHover);

	// Bottom row inside panelRect: Create Room (native gray stone button + warm-gold #F5D76E text) + sibling stone buttons (#F2F6FC text).
	if (mRoomButton && mRoomButton->mVisible && mRoomButton->mWidth > 0)
	{
		const bool disabled = mRoomButton->mDisabled;
		const bool isDown = !disabled && mRoomButton->IsButtonDown();
		const bool isHover = !disabled && mRoomButton->mIsOver;
		RelaySlateUi::DrawCustomStoneButton(g, mRoomButton, true, RelaySlateUi::HeadingFont(mUiScale));
		(void)isDown;
		(void)isHover;
	}
	const auto drawWhiteStoneButton = [&](const std::unique_ptr<LawnStoneButton>& btn) {
		if (!btn || !btn->mVisible || btn->mWidth <= 0)
			return;
		RelaySlateUi::DrawCustomStoneButton(g, btn, false, RelaySlateUi::HeadingFont(mUiScale));
	};
#ifdef PVZ_RELAY_ONLINE
	drawWhiteStoneButton(mInviteButton);
	drawWhiteStoneButton(mServerButton);
#endif
	drawWhiteStoneButton(mDirectButton);
	RelaySlateUi::DrawCustomStoneButton(g, mLawnNoButton, false, RelaySlateUi::ButtonFont(mUiScale));

	if (!theLayout.noticeText.empty() && theLayout.noticeRect.mWidth > 0)
	{
		RelaySlateUi::DrawTextClipped(g, theLayout.noticeText, bodyFont,
			theLayout.noticeIsError ? RelaySlateUi::Colors::TextCoral : RelaySlateUi::Colors::TextTitle,
			{theLayout.noticeRect.mX, theLayout.noticeRect.mY, theLayout.noticeRect.mWidth, theLayout.noticeRect.mHeight},
			DS_ALIGN_LEFT, true);
	}
}

RelayLobbyDialog::WaitingRoomLayout RelayLobbyDialog::ComputeWaitingRoomLayout(const Rect& thePanel, const RoomInfo& theRoom) const
{
	WaitingRoomLayout out;
	const int left = thePanel.mX + 12;
	const int w = thePanel.mWidth - 24;
	const int right = left + w;
	const bool isResumed = theRoom.cloudRoomState.isResumedRoom;
	const int cap = std::clamp(theRoom.capacity, 1, MaxSeats);
	int auraSelfPct = 0;
	int auraTeamPct = 0;
	int auraSelfTier = 0;
	if (!IsLanHexTestRoom(theRoom))
		Board::ResolveRoomSunflowerTrophyBonus(theRoom, auraSelfPct, auraTeamPct, auraSelfTier);
	const bool hasAuraBar = (auraSelfPct + auraTeamPct) > 0;
	const bool compactResumed = isResumed && hasAuraBar && cap >= 3;
	int y = thePanel.mY + (compactResumed ? 6 : 8);

	// Row 1: Top action bar (room name left, compact dark-slate buttons right, zero overlap)
	constexpr int topH = 30;
	constexpr int btnGap = 6;
	constexpr int avatarW = 84;
	constexpr int inviteW = 84;
	constexpr int settingsW = 84;
	const bool isPartner = theRoom.coopRole == RelayCoop::Role::P2;
	const bool isHost = !isPartner && theRoom.self == theRoom.host;
	const bool isOnline = !theRoom.serverAddress.empty();

	int btnRight = right;
	out.avatarBtn = {btnRight - avatarW, y, avatarW, topH};
	btnRight = out.avatarBtn.x - btnGap;
	if (isOnline)
	{
		out.copyInviteBtn = {btnRight - inviteW, y, inviteW, topH};
		btnRight = out.copyInviteBtn.x - btnGap;
	}
	if (isHost)
	{
		out.settingsBtn = {btnRight - settingsW, y, settingsW, topH};
		btnRight = out.settingsBtn.x - btnGap;
	}
	out.headerName = {left, y, std::max(60, btnRight - left - 4), topH};
	y += topH + (compactResumed ? 5 : 8);

	// Row 2: Dedicated full-width 4-pill room info bar (auto-fitted widths, never truncated)
	out.infoBar = {left, y, w, compactResumed ? 24 : 26};
	y = out.infoBar.Bottom() + (compactResumed ? 4 : 6);

	// Optional Row 2b: Cloud-resume info bar directly below room info bar
	if (isResumed)
	{
		const int cloudH = compactResumed ? 26 : 30;
		out.cloudInfoBar = {left, y, w, cloudH};
		constexpr int copyW = 52;
		const int copyH = compactResumed ? 20 : 22;
		out.copyCodeBtn = {out.cloudInfoBar.Right() - 6 - copyW, out.cloudInfoBar.y + (out.cloudInfoBar.h - copyH) / 2, copyW, copyH};
		y = out.cloudInfoBar.Bottom() + (compactResumed ? 4 : 6);
	}

	// Optional Row 2c: Sunflower Trophy independent final-damage aura summary strip (hidden when 0%)
	if (hasAuraBar)
	{
		const int auraH = compactResumed ? 18 : 20;
		out.sunflowerAuraBar = {left, y, w, auraH};
		y = out.sunflowerAuraBar.Bottom() + 4;
	}

	// Row 3: Dynamic main seat cards (1 / 2 / 3-4)
	constexpr int seatGapX = 10;
	const int seatGapY = compactResumed ? 4 : (hasAuraBar && cap >= 3 ? 5 : 6);
	int seatsBottom = y;
	if (cap == 1)
	{
		const int cardH = isResumed ? (hasAuraBar ? 74 : 92) : (hasAuraBar ? 84 : 96);
		out.seatCards[0] = {left, y, w, cardH};
		seatsBottom = out.seatCards[0].Bottom();
	}
	else if (cap == 2)
	{
		const int cardW = (w - seatGapX) / 2;
		const int cardH = isResumed ? (hasAuraBar ? 74 : 86) : (hasAuraBar ? 82 : 92);
		out.seatCards[0] = {left, y, cardW, cardH};
		out.seatCards[1] = {left + cardW + seatGapX, y, w - cardW - seatGapX, cardH};
		seatsBottom = out.seatCards[0].Bottom();
	}
	else
	{
		const int cardW = (w - seatGapX) / 2;
		const int cardH = compactResumed ? 60 : (isResumed ? 64 : (hasAuraBar ? 62 : 68));
		for (int i = 0; i < cap; ++i)
		{
			const int col = i % 2;
			const int row = i / 2;
			const int cx = col == 0 ? left : (left + cardW + seatGapX);
			const int cw = col == 0 ? cardW : (w - cardW - seatGapX);
			out.seatCards[i] = {cx, y + row * (cardH + seatGapY), cw, cardH};
		}
		seatsBottom = out.seatCards[cap - 1].Bottom();
	}
	for (int i = 0; i < cap; ++i)
	{
		const auto& sc = out.seatCards[i];
		if (sc.Empty())
			continue;
		if (isResumed)
		{
			const int barH = compactResumed ? 16 : 18;
			out.seatBuildBars[i] = {sc.x + 6, sc.Bottom() - barH - 4, sc.w - 12, barH};
		}

		const int seatNum = i + 1;
		// Compact "Leave Co-op" button inside paired seat card bottom-right
		if (theRoom.coopRole != RelayCoop::Role::Solo && seatNum == theRoom.self)
		{
			const std::string splitLabel = mApp->GetString("RELAY_ROOM_COOP_SPLIT", "Leave Co-op");
			const int btnW = std::clamp(RelaySlateUi::BodyFont()->StringWidth(splitLabel) + 16, 66, 96);
			const int btnH = 22;
			const int btnY = isResumed ? std::min(sc.y + 42, sc.Bottom() - btnH - 1) : (sc.Bottom() - btnH - 5);
			out.splitCoopBtn = {sc.Right() - 8 - btnW, btnY, btnW, btnH};
		}
		// Compact "Request 2P" button inside occupied main seat card when current player is an observer
		else if (theRoom.observerSeat != 0 && CanInviteCoop(theRoom, SeatMember(theRoom, seatNum)))
		{
			const std::string applyLabel = mApp->GetString("RELAY_ROOM_APPLY_2P", "Request 2P");
			const int btnW = std::clamp(RelaySlateUi::BodyFont()->StringWidth(applyLabel) + 16, 66, 96);
			const int btnH = 22;
			const int btnY = isResumed ? std::min(sc.y + 42, sc.Bottom() - btnH - 1) : (sc.Bottom() - btnH - 5);
			out.seatApply2pBtns[i] = {sc.Right() - 8 - btnW, btnY, btnW, btnH};
		}
	}
	y = seatsBottom + (compactResumed ? 4 : (hasAuraBar && cap >= 3 ? 6 : 8));

	// Row 4: Observer cards (1x2) ONLY when observerSeatsAvailable && allowSpectate
	if (theRoom.observerSeatsAvailable && theRoom.allowSpectate)
	{
		const int obsW = (w - seatGapX) / 2;
		const int obsH = compactResumed ? 34 : 38;
		out.observerCards[0] = {left, y, obsW, obsH};
		out.observerCards[1] = {left + obsW + seatGapX, y, w - obsW - seatGapX, obsH};
		y = out.observerCards[0].Bottom() + (compactResumed ? 4 : 6);
	}

	// Missing extensions warning or seat action / prompt area
	if (!theRoom.cloudRoomState.missingExtensions.empty())
	{
		out.missingBox = {left, std::min(y, thePanel.mY + thePanel.mHeight - 40), w, 36};
	}
	out.seatActionY = std::min(y, thePanel.mY + thePanel.mHeight - 48);
	out.promptY = thePanel.mY + thePanel.mHeight - 24;
	out.noticeY = thePanel.mY + thePanel.mHeight - 8;
	return out;
}

void RelayLobbyDialog::DrawWaitingRoom(Graphics* g, const Rect& thePanel, const RoomInfo& theRoom)
{
	if (const auto* aMember = SeatMember(theRoom, mInspectedSeat);
		mShowingProfile && aMember && aMember->id == mInspectedMember)
	{
		DrawMemberProfile(g, thePanel, *aMember);
		return;
	}

	const auto layout = ComputeWaitingRoomLayout(thePanel, theRoom);
	const int mx = mWidgetManager ? mWidgetManager->mLastMouseX - mX : -1;
	const int my = mWidgetManager ? mWidgetManager->mLastMouseY - mY : -1;
	const bool isWaiting = !IsLeaving() && mApp->mRelay && mApp->mRelay->IsRoomConnected() && theRoom.phase == 'W';
	const bool canBrowseInLobby = !IsLeaving() && mApp->mRelay && mApp->mRelay->IsRoomConnected() &&
		(theRoom.phase == 'W' || theRoom.phase == 'F');
	const auto* hostMember = SeatMember(theRoom, theRoom.host);
	const std::string hostName = hostMember ? PlayerName(*mApp, *hostMember)
		: mApp->GetString("RELAY_ROOM_DEFAULT_PLAYER", "Player");
	const auto aName = !theRoom.name.empty() ? theRoom.name
		: std::vformat(mApp->GetString("RELAY_ROOM_DEFAULT_NAMED", "{}'s Room"), std::make_format_args(hostName));

	// Row 1: Room name + top action buttons
	RelaySlateUi::DrawTextClipped(g, aName, RelaySlateUi::HeadingFont(), RelaySlateUi::Colors::TextPrimary,
		layout.headerName, DS_ALIGN_LEFT, true);
	if (!layout.settingsBtn.Empty())
	{
		RelaySlateUi::DrawSlateButton(g, layout.settingsBtn,
			mApp->GetString("RELAY_ROOM_SETTINGS", "Room Settings"),
			false, canBrowseInLobby && layout.settingsBtn.Contains(mx, my), canBrowseInLobby);
	}
	if (!layout.copyInviteBtn.Empty())
	{
		RelaySlateUi::DrawSlateButton(g, layout.copyInviteBtn,
			mApp->GetString("RELAY_ONLINE_COPY_INVITE", "Copy Invite"),
			false, canBrowseInLobby && layout.copyInviteBtn.Contains(mx, my), canBrowseInLobby);
	}
	if (!layout.avatarBtn.Empty())
	{
		RelaySlateUi::DrawSlateButton(g, layout.avatarBtn,
			mApp->GetString("RELAY_LOBBY_AVATAR", "Avatar"),
			false, canBrowseInLobby && layout.avatarBtn.Contains(mx, my), canBrowseInLobby);
	}

	// Row 2: Dedicated full-width 4-pill room info bar (auto-fitted widths, never truncated)
	const std::string aModeTag = theRoom.gameMode == RelayClient::GameMode::Score
		? mApp->GetString("RELAY_MODE_TAG_SCORE", "[Score]")
		: mApp->GetString("RELAY_MODE_TAG_RACE", "[Race]");
	const auto aDifficulty = theRoom.gameMode == RelayClient::GameMode::Score
		? aModeTag + " " + mApp->GetString("RELAY_MODE_SCORE", "Score Mode")
		: aModeTag + " " + RelayDifficultyName(*mApp, theRoom.difficulty);
	{
		const std::size_t occ = theRoom.members.size();
		const std::string pPlayers = std::vformat(
			mApp->GetString("RELAY_ROOM_PILL_PLAYERS", "Players: {}/{}"), std::make_format_args(occ, theRoom.capacity));
		const std::string pDiff = std::vformat(
			mApp->GetString("RELAY_ROOM_PILL_DIFFICULTY", "Difficulty: {}"), std::make_format_args(aDifficulty));
		const std::string pPass = theRoom.locked
			? mApp->GetString("RELAY_ROOM_PILL_PASS_LOCKED", "Password: Locked")
			: mApp->GetString("RELAY_ROOM_PILL_PASS_OPEN", "Password: None");
		const std::string pSpec = theRoom.allowSpectate
			? mApp->GetString("RELAY_ROOM_PILL_SPEC_ON", "Spectate: On")
			: mApp->GetString("RELAY_ROOM_PILL_SPEC_OFF", "Spectate: Off");
		const std::array<std::string, 4> pills{pPlayers, pDiff, pPass, pSpec};
		int px = layout.infoBar.x;
		for (const auto& pill : pills)
		{
			const int pw = RelaySlateUi::BodyFont()->StringWidth(pill) + 18;
			if (px + pw > layout.infoBar.Right() + 2)
				break;
			RelaySlateUi::DrawStatusPill(g, {px, layout.infoBar.y + 1, pw, layout.infoBar.h - 2}, pill, false);
			px += pw + 8;
		}
	}

	// Optional Row 2b: Dedicated full-width cloud-resume bar
#ifdef PVZ_RELAY_ONLINE
	if (theRoom.cloudRoomState.isResumedRoom && !layout.cloudInfoBar.Empty())
	{
		RelaySlateUi::DrawSecondaryPanel(g, layout.cloudInfoBar, true);
		const bool readOnly = theRoom.cloudSaveSlot == 0;
		const std::string tagText = readOnly
			? mApp->GetString("RELAY_CLOUD_READONLY_TAG", "Cloud Read-Only")
			: mApp->GetString("RELAY_CLOUD_RESUME_TAG", "Cloud Resume");
		const int tagW = std::min(104, RelaySlateUi::BodyFont()->StringWidth(tagText) + 14);
		const int tagH = std::min(20, layout.cloudInfoBar.h - 6);
		const RelaySlateUi::Box tagBox{layout.cloudInfoBar.x + 6, layout.cloudInfoBar.y + (layout.cloudInfoBar.h - tagH) / 2, tagW, tagH};
		RelaySlateUi::DrawGoldBadge(g, tagBox, tagText);

		const std::string aCode = !theRoom.cloudRoomState.resumeSaveCode.empty()
			? theRoom.cloudRoomState.resumeSaveCode : theRoom.cloudSaveCode;
		const bool copied = SDL_GetTicks() < mCopySaveCodeFeedbackUntil;
		const std::string copyLabel = copied
			? mApp->GetString("RELAY_CLOUD_COPIED", "Copied")
			: mApp->GetString("RELAY_CLOUD_COPY_SHORT", "Copy");
		RelaySlateUi::DrawSlateButton(g, layout.copyCodeBtn, copyLabel,
			true, layout.copyCodeBtn.Contains(mx, my), !aCode.empty());

		const std::string codeLabel = std::vformat(
			mApp->GetString("RELAY_CLOUD_CODE_INLINE", "Code: {}"), std::make_format_args(aCode));
		const int codeW = std::min(140, RelaySlateUi::BodyFont()->StringWidth(codeLabel) + 6);
		const RelaySlateUi::Box codeBox{layout.copyCodeBtn.x - 8 - codeW, layout.cloudInfoBar.y, codeW, layout.cloudInfoBar.h};
		RelaySlateUi::DrawTextClipped(g, codeLabel, RelaySlateUi::BodyFont(), RelaySlateUi::Colors::TextPrimary,
			codeBox, DS_ALIGN_RIGHT);

		const std::string summary = std::vformat(
			mApp->GetString("RELAY_CLOUD_BAR_SUMMARY", "{} · Stage {}/{} · Mowers {}/{}"),
			std::make_format_args(aDifficulty, theRoom.cloudRoomState.resumeStageIndex,
				theRoom.cloudRoomState.resumeTotalStages, theRoom.cloudRoomState.resumeMowersRemaining,
				theRoom.cloudRoomState.resumeMowersTotal));
		const int sumX = tagBox.Right() + 8;
		RelaySlateUi::DrawTextClipped(g, summary, RelaySlateUi::BodyFont(), RelaySlateUi::Colors::TextPrimary,
			{sumX, layout.cloudInfoBar.y, std::max(30, codeBox.x - sumX - 8), layout.cloudInfoBar.h}, DS_ALIGN_LEFT);
	}
#endif

	// Optional Row 2c: Sunflower Trophy independent final-damage aura summary strip
	if (!layout.sunflowerAuraBar.Empty() && !IsLanHexTestRoom(theRoom))
	{
		int auraSelfPct = 0;
		int auraTeamPct = 0;
		int auraSelfTier = 0;
		Board::ResolveRoomSunflowerTrophyBonus(theRoom, auraSelfPct, auraTeamPct, auraSelfTier);
		const int totalPct = auraSelfPct + auraTeamPct;
		if (totalPct > 0)
		{
			const auto& ab = layout.sunflowerAuraBar;
			BattleHud::DrawBeveledRect(g, ab.x, ab.y, ab.w, ab.h, 2, Color(38, 32, 20, 228));
			BattleHud::DrawBeveledOutline(g, ab.x, ab.y, ab.w, ab.h, 2, Color(196, 162, 76, 210));
			const uint8_t badgeTier = auraSelfTier >= 1 ? static_cast<uint8_t>(auraSelfTier)
				: std::max<uint8_t>(1, HighestRoomSunflowerTrophyTier(theRoom));
			DrawSunflowerTrophyBadge(g, ab.x + 12, ab.y + ab.h / 2, 14, badgeTier);
			const std::string auraLine = std::vformat(
				mApp->GetString("RELAY_ROOM_SUNFLOWER_AURA", "Sunflower Aura: Final DMG +{}% (Self +{}% · Team +{}%)"),
				std::make_format_args(totalPct, auraSelfPct, auraTeamPct));
			RelaySlateUi::DrawTextClipped(g, auraLine, RelaySlateUi::BodyFont(), Color(245, 215, 110),
				{ab.x + 24, ab.y, std::max(40, ab.w - 30), ab.h}, DS_ALIGN_LEFT, true);
		}
	}

	// Row 3: Dynamic main seat cards (only 0..capacity-1)
	int hoveredTooltipSeat = 0;
	for (int i = 0; i < theRoom.capacity && i < MaxSeats; ++i)
	{
		DrawRoomSeat(g, theRoom, *mSeatButtons[i], i + 1);
		if (!layout.seatBuildBars[i].Empty() && layout.seatBuildBars[i].Contains(mx, my))
			hoveredTooltipSeat = i + 1;
	}
	// Draw compact "Leave Co-op" button inside paired seat card
	if (!layout.splitCoopBtn.Empty())
	{
		RelaySlateUi::DrawDangerButton(g, layout.splitCoopBtn,
			mApp->GetString("RELAY_ROOM_COOP_SPLIT", "Leave Co-op"),
			isWaiting && layout.splitCoopBtn.Contains(mx, my), isWaiting);
	}
	// Draw compact "Request 2P" buttons inside occupied main seats for observers
	for (int i = 0; i < theRoom.capacity && i < MaxSeats; ++i)
	{
		if (!layout.seatApply2pBtns[i].Empty())
		{
			RelaySlateUi::DrawSlateButton(g, layout.seatApply2pBtns[i],
				mApp->GetString("RELAY_ROOM_APPLY_2P", "Request 2P"),
				true, isWaiting && layout.seatApply2pBtns[i].Contains(mx, my), isWaiting);
		}
	}

	// Row 4: Observer cards (1x2) ONLY when allowed
	if (theRoom.observerSeatsAvailable && theRoom.allowSpectate)
	{
		for (int i = 0; i < static_cast<int>(theRoom.observers.size()); ++i)
		{
			auto& button = *mObserverButtons[i];
			const auto& observer = theRoom.observers[i];
			const RelaySlateUi::Box tile{button.mX, button.mY, button.mWidth, button.mHeight};
			const int number = i + 1;
			const auto title = std::vformat(mApp->GetString("RELAY_ROOM_WATCH_SEAT", "Spectator {}"), std::make_format_args(number));
			const bool isSelfObs = theRoom.observerSeat == i + 1;
			const bool clickable = !button.mDisabled;
			RelaySlateUi::DrawCard(g, tile, isSelfObs, clickable && tile.Contains(mx, my), true);

			// Auto-fitted badge width so "观战席 1" / "观战席 2" is NEVER truncated
			const int badgeW = RelaySlateUi::BodyFont()->StringWidth(title) + 16;
			RelaySlateUi::DrawStatusPill(g, {tile.x + 8, tile.y + (tile.h - 22) / 2, badgeW, 22}, title, false);

			int contentX = tile.x + 8 + badgeW + 8;
			if (observer.id)
			{
				// Small observer avatar thumbnail
				const int avSize = 24;
				const int avY = tile.y + (tile.h - avSize) / 2;
				RelaySlateUi::DrawClosedBeveledBox(g, {contentX, avY, avSize, avSize}, 1,
					Color(18, 24, 36, 235), RelaySlateUi::Colors::StatusPillBorder, 1, false);
				if (observer.avatar >= 0)
					mApp->mReanimatorCache->DrawRelayAvatar(g, Rect(contentX + 2, avY + 2, avSize - 4, avSize - 4),
				observer.avatar, observer.avatarToken, observer.avatarRev);
				contentX += avSize + 6;
				std::string obsLabel = PlayerName(*mApp, observer);
				if (isSelfObs)
					obsLabel += mApp->GetString("RELAY_ROOM_SELF_SUFFIX", " (you)");
				RelaySlateUi::DrawTextClipped(g, obsLabel, RelaySlateUi::BodyFont(),
					observer.online ? RelaySlateUi::Colors::TextPrimary : RelaySlateUi::Colors::TextCoral,
					{contentX, tile.y, std::max(20, tile.Right() - contentX - 8), tile.h}, DS_ALIGN_LEFT);
			}
			else
			{
				// Empty observer seat: only "Empty" (never misleading 2P text here)
				RelaySlateUi::DrawTextClipped(g, mApp->GetString("RELAY_LOBBY_EMPTY_SEAT", "Empty"),
					RelaySlateUi::BodyFont(), RelaySlateUi::Colors::TextSecondary,
					{contentX, tile.y, std::max(20, tile.Right() - contentX - 8), tile.h}, DS_ALIGN_LEFT);
			}
		}
	}

	// Missing-extensions coral warning
	if (!theRoom.cloudRoomState.missingExtensions.empty() && !layout.missingBox.Empty())
	{
		const auto& mb = layout.missingBox;
		BattleHud::DrawBeveledRect(g, mb.x, mb.y, mb.w, mb.h, 2, Color(72, 24, 28, 235));
		BattleHud::DrawBeveledOutline(g, mb.x, mb.y, mb.w, mb.h, 2, RelaySlateUi::Colors::TextCoral);
		std::string details;
		for (const auto& miss : theRoom.cloudRoomState.missingExtensions)
		{
			if (!details.empty())
				details += " | ";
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
		RelaySlateUi::DrawTextClipped(g,
			theRoom.cloudRoomState.isResumedRoom ? ResumeWaitStatus(*mApp, theRoom) :
				mApp->GetString("RELAY_CLOUD_MISSING_EXT_HEADER", "Missing extensions (Start blocked):"),
			RelaySlateUi::BodyFont(), RelaySlateUi::Colors::TextCoral,
			{mb.x + 8, mb.y + 2, mb.w - 16, 16}, DS_ALIGN_LEFT);
		RelaySlateUi::DrawTextClipped(g, details, RelaySlateUi::BodyFont(), RelaySlateUi::Colors::TextPrimary,
			{mb.x + 8, mb.y + 18, mb.w - 16, 16}, DS_ALIGN_LEFT);
	}
	else
	{
		std::string aPrompt;
		if (IsLeaving())
			aPrompt = mApp->GetString("RELAY_MATCH_ENDING", "Leaving the room...");
		else if (!mApp->mRelay->IsRoomConnected())
			aPrompt = mApp->GetString("RELAY_MATCH_PICK_RECONNECT", "Reconnecting to the room...");
		else if (theRoom.observerSeat && (theRoom.phase == 'L' || theRoom.phase == 'C'))
			aPrompt = mApp->GetString("RELAY_ROOM_WATCH_WAIT_BATTLE", "Spectating. Waiting for players to pick cards and start the battle.");
		else if (theRoom.phase == 'L')
			aPrompt = mApp->GetString("RELAY_MATCH_LOADING", "Waiting for all lawns to load...");
		else if (auto wait = ResumeWaitStatus(*mApp, theRoom); theRoom.self == theRoom.host && !wait.empty())
			aPrompt = std::move(wait);
		else if (theRoom.phase == 'F')
		{
			const uint64_t remMs = mApp->mRelay ? mApp->mRelay->GetFinishRemainingMs() : 0;
			const uint64_t remSec = (remMs + 999) / 1000;
			aPrompt = remSec > 0
				? std::vformat(mApp->GetString("RELAY_ROOM_FINISH_SETTLING", "Finalizing match results ({}s)..."),
					std::make_format_args(remSec))
				: mApp->GetString("RELAY_ROOM_FINISH_SETTLING_SOON", "Finalizing match results...");
		}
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

		const auto& aNotice = mRoomStatus.empty() ? mApp->mRelayLobbyNotice : mRoomStatus;
		const std::string lineText = !aNotice.empty() ? aNotice : aPrompt;
		const Color lineCol = !aNotice.empty() ? RelaySlateUi::Colors::TextCoral
			: (theRoom.phase == 'F' ? RelaySlateUi::Colors::TextTitle : RelaySlateUi::Colors::TextSecondary);
		if (!lineText.empty())
		{
			RelaySlateUi::DrawTextClipped(g, lineText, RelaySlateUi::BodyFont(), lineCol,
				{thePanel.mX + 12, layout.promptY - 4, thePanel.mWidth - 24, 20}, DS_ALIGN_CENTER);
		}
	}

	// Floating hex/build tooltip (PC hover or Android tap)
	const int tooltipSeat = hoveredTooltipSeat ? hoveredTooltipSeat : mPinnedHexTooltipSeat;
	if (tooltipSeat >= 1 && tooltipSeat <= theRoom.capacity && theRoom.cloudRoomState.isResumedRoom)
		DrawSeatHexTooltip(g, thePanel, theRoom, tooltipSeat);

	// Bottom stone buttons in Waiting Room (#F5D76E warm gold for Start/Ready, #F2F6FC white for Leave)
	RelaySlateUi::DrawCustomStoneButton(g, mLawnYesButton, true);
	RelaySlateUi::DrawCustomStoneButton(g, mLawnNoButton, false);
}

void RelayLobbyDialog::DrawSeatHexTooltip(Graphics* g, const Rect& thePanel, const RoomInfo& theRoom, int theSeat) const
{
	const auto* preview = FindSeatPreview(theRoom.cloudRoomState, theSeat);
	if (!preview)
		return;
	std::vector<std::string> lines;
	const std::string header = std::vformat(
		mApp->GetString("RELAY_CLOUD_TOOLTIP_HEADER", "Seat {} · Lv.{} · {} slots · {} plants"),
		std::make_format_args(theSeat, preview->level, preview->cardSlotLimit, preview->unlockedPlantCount));
	lines.push_back(header);
	if (preview->coreHexes.empty())
	{
		lines.push_back(mApp->GetString("RELAY_CLOUD_TOOLTIP_NO_HEX", "No hexes yet"));
	}
	else
	{
		std::string cur;
		for (const auto& hexId : preview->coreHexes)
		{
			const std::string name = RelayPerkDisplayName(*mApp, hexId);
			if (cur.empty())
				cur = name;
			else if (RelaySlateUi::BodyFont()->StringWidth(cur + " · " + name) <= 300)
				cur += " · " + name;
			else
			{
				lines.push_back(cur);
				cur = name;
			}
		}
		if (!cur.empty())
			lines.push_back(cur);
	}
	const int tipW = std::min(thePanel.mWidth - 24, 340);
	const int tipH = 14 + static_cast<int>(lines.size()) * 17;
	const int tipX = thePanel.mX + (thePanel.mWidth - tipW) / 2;
	const int tipY = std::max(thePanel.mY + 42, thePanel.mY + thePanel.mHeight - tipH - 12);
	const RelaySlateUi::Box tipBox{tipX, tipY, tipW, tipH};
	BattleHud::DrawBeveledRect(g, tipBox.x, tipBox.y, tipBox.w, tipBox.h, 2, Color(16, 22, 34, 248));
	BattleHud::DrawBeveledOutline(g, tipBox.x, tipBox.y, tipBox.w, tipBox.h, 2, RelaySlateUi::Colors::GoldBorder);
	for (std::size_t i = 0; i < lines.size(); ++i)
	{
		RelaySlateUi::DrawTextClipped(g, lines[i], RelaySlateUi::BodyFont(),
			i == 0 ? RelaySlateUi::Colors::TextTitle : RelaySlateUi::Colors::TextPrimary,
			{tipBox.x + 10, tipBox.y + 7 + static_cast<int>(i) * 17, tipBox.w - 20, 16}, DS_ALIGN_LEFT);
	}
}

void RelayLobbyDialog::DrawMemberProfile(Graphics* g, const Rect& thePanel, const RelayClient::RoomMember& theMember)
{
	const int aCenter = thePanel.mX + thePanel.mWidth / 2;
	RelaySlateUi::DrawTextClipped(g, mApp->GetString("RELAY_ROOM_PLAYER_PROFILE", "Player Profile"),
		RelaySlateUi::TitleFont(), RelaySlateUi::Colors::TextTitle,
		{thePanel.mX + 16, thePanel.mY + 14, thePanel.mWidth - 32, 26}, DS_ALIGN_CENTER, true);
	const Rect aPortrait(aCenter - 61, thePanel.mY + 53, 122, 122);
	DrawRoomPanel(g, aPortrait, Color(52, 60, 34));
	mApp->mReanimatorCache->DrawRelayAvatar(g, Rect(aPortrait.mX + 10, aPortrait.mY + 10, 102, 102),
		theMember.avatar, theMember.avatarToken, theMember.avatarRev);

	const auto aName = PlayerName(*mApp, theMember);
	RelaySlateUi::DrawTextClipped(g, aName, RelaySlateUi::HeadingFont(), RelaySlateUi::Colors::TextPrimary,
		{thePanel.mX + 16, thePanel.mY + 190, thePanel.mWidth - 32, 24}, DS_ALIGN_CENTER, true);
	RelaySlateUi::DrawCustomStoneButton(g, mLawnNoButton, false, RelaySlateUi::ButtonFont(mUiScale));
}

void RelayLobbyDialog::DrawRoomSeat(Graphics* g, const RoomInfo& theRoom, const LawnStoneButton& theTile, int theSeat)
{
	const auto* aMember = SeatMember(theRoom, theSeat);
	const bool isSelf = theSeat == theRoom.self;
	const bool isHost = theSeat == theRoom.host;
	const bool isSelected = theSeat == mInspectedSeat;
	const RelaySlateUi::Box aTile{theTile.mX, theTile.mY, theTile.mWidth, theTile.mHeight};

	// Dark blue-gray slate card
	RelaySlateUi::DrawCard(g, aTile, isSelected, theTile.mIsOver && aMember != nullptr, true);
	if (aMember && (isSelf || isHost))
	{
		g->SetColor(isSelf ? RelaySlateUi::Colors::TextGreen : RelaySlateUi::Colors::TextTitle);
		g->FillRect(aTile.x + 1, aTile.y + 3, 3, std::max(0, aTile.h - 6));
	}

	const auto aSeatName = std::vformat(mApp->GetString("RELAY_ROOM_SEAT", "Seat {}"), std::make_format_args(theSeat));
	const auto drawBuildSubBar = [&](const RelayCloudSave::SeatSummary& preview) {
		const RelaySlateUi::Box bar{aTile.x + 6, aTile.Bottom() - 23, aTile.w - 12, 19};
		BattleHud::DrawBeveledRect(g, bar.x, bar.y, bar.w, bar.h, 1, Color(16, 22, 34, 235));
		BattleHud::DrawBeveledOutline(g, bar.x, bar.y, bar.w, bar.h, 1, Color(52, 66, 90, 210));
		const std::string stats = std::vformat(
			mApp->GetString("RELAY_CLOUD_SEAT_BUILD", "Lv.{} · {} slots"),
			std::make_format_args(preview.level, preview.cardSlotLimit));
		const int statsW = RelaySlateUi::BodyFont()->StringWidth(stats);
		RelaySlateUi::DrawTextClipped(g, stats, RelaySlateUi::BodyFont(), RelaySlateUi::Colors::TextGreen,
			{bar.x + 6, bar.y, std::min(statsW + 4, bar.w - 12), bar.h}, DS_ALIGN_LEFT);

		int chipX = bar.x + 6 + statsW + 8;
		const int maxChipRight = bar.Right() - 4;
		const std::size_t totalHex = preview.coreHexes.size();
		for (std::size_t idx = 0; idx < totalHex; ++idx)
		{
			const std::string hexName = RelayPerkDisplayName(*mApp, preview.coreHexes[idx]);
			const int chipW = RelaySlateUi::BodyFont()->StringWidth(hexName) + 10;
			const int remaining = static_cast<int>(totalHex - idx);
			const std::string moreLabel = std::vformat(
				mApp->GetString("RELAY_CLOUD_HEX_MORE", "+{}"), std::make_format_args(remaining));
			const int moreW = RelaySlateUi::BodyFont()->StringWidth(moreLabel) + 10;
			const bool needReserveMore = idx + 1 < totalHex;
			if (chipX + chipW + (needReserveMore ? (moreW + 4) : 0) > maxChipRight)
			{
				if (chipX + moreW <= maxChipRight)
				{
					BattleHud::DrawBeveledRect(g, chipX, bar.y + 2, moreW, bar.h - 4, 1, Color(64, 54, 34, 235));
					BattleHud::DrawBeveledOutline(g, chipX, bar.y + 2, moreW, bar.h - 4, 1, RelaySlateUi::Colors::GoldBorder);
					RelaySlateUi::DrawTextClipped(g, moreLabel, RelaySlateUi::BodyFont(), RelaySlateUi::Colors::TextTitle,
						{chipX + 2, bar.y + 2, moreW - 4, bar.h - 4}, DS_ALIGN_CENTER);
				}
				break;
			}
			BattleHud::DrawBeveledRect(g, chipX, bar.y + 2, chipW, bar.h - 4, 1, Color(38, 48, 68, 240));
			BattleHud::DrawBeveledOutline(g, chipX, bar.y + 2, chipW, bar.h - 4, 1, Color(84, 102, 134, 220));
			RelaySlateUi::DrawTextClipped(g, hexName, RelaySlateUi::BodyFont(), RelaySlateUi::Colors::TextPrimary,
				{chipX + 3, bar.y + 2, chipW - 6, bar.h - 4}, DS_ALIGN_CENTER);
			chipX += chipW + 4;
		}
	};

	if (!aMember)
	{
		const int badgeW = std::min(68, RelaySlateUi::BodyFont()->StringWidth(aSeatName) + 12);
		RelaySlateUi::DrawGoldBadge(g, {aTile.x + 8, aTile.y + 7, badgeW, 17}, aSeatName);
		RelaySlateUi::DrawTextClipped(g, mApp->GetString("RELAY_LOBBY_EMPTY_SEAT", "Empty"),
			RelaySlateUi::BodyFont(), RelaySlateUi::Colors::TextSecondary,
			{aTile.x + 8 + badgeW + 8, aTile.y + 7, aTile.w - badgeW - 24, 17}, DS_ALIGN_LEFT);
		if (theRoom.cloudRoomState.isResumedRoom)
		{
			if (const auto* preview = FindSeatPreview(theRoom.cloudRoomState, theSeat))
			{
				std::string origOwner = preview->lastNickname.empty()
					? mApp->GetString("RELAY_ROOM_DEFAULT_PLAYER", "Player") : preview->lastNickname;
				if (!preview->coopPartnerNickname.empty())
					origOwner += std::vformat(mApp->GetString("RELAY_CLOUD_SEAT_COOP_TAG", " (+2P {})"),
						std::make_format_args(preview->coopPartnerNickname));
				const std::string origLine = std::vformat(mApp->GetString("RELAY_CLOUD_SEAT_ORIGINAL", "Original: {}"),
					std::make_format_args(origOwner));
				RelaySlateUi::DrawTextClipped(g, origLine, RelaySlateUi::BodyFont(), RelaySlateUi::Colors::TextSecondary,
					{aTile.x + 8, aTile.y + 28, aTile.w - 16, 18}, DS_ALIGN_LEFT);
				drawBuildSubBar(*preview);
			}
			return;
		}
		RelaySlateUi::DrawTextClipped(g, mApp->GetString("RELAY_ROOM_CLICK_MOVE", "Click to move here"),
			RelaySlateUi::BodyFont(), RelaySlateUi::Colors::TextSecondary,
			{aTile.x + 8, aTile.y + 30, aTile.w - 16, 20}, DS_ALIGN_CENTER);
		return;
	}

	const int anAvatarWidth = 34;
	const bool paired = aMember->coopPartner.has_value();
	const Rect aPortrait(aTile.x + 9, aTile.y + 6, anAvatarWidth, anAvatarWidth);
	const auto drawAvatar = [&](const Rect& rect, int avatar, std::string_view qqToken, uint32_t qqRev, std::string_view role, bool online) {
		RelaySlateUi::DrawClosedBeveledBox(g, {rect.mX, rect.mY, rect.mWidth, rect.mHeight}, 1,
			Color(20, 26, 38, 245), RelaySlateUi::Colors::CardBorder, 1, false);
		const int imgH = role.empty() ? (rect.mHeight - 4) : (rect.mHeight - 13);
		if (avatar >= 0)
			mApp->mReanimatorCache->DrawRelayAvatar(g, Rect(rect.mX + 2, rect.mY + 2, rect.mWidth - 4, std::max(12, imgH)), avatar, qqToken, qqRev);
		if (!role.empty())
		{
			g->SetColor(Color(12, 16, 24, 215));
			g->FillRect(rect.mX + 1, rect.mY + rect.mHeight - 12, rect.mWidth - 2, 11);
			RelaySlateUi::DrawTextClipped(g, role, RelaySlateUi::BodyFont(),
				online ? RelaySlateUi::Colors::TextPrimary : RelaySlateUi::Colors::TextCoral,
				{rect.mX + 1, rect.mY + rect.mHeight - 13, rect.mWidth - 2, 12}, DS_ALIGN_CENTER);
		}
	};
	drawAvatar(aPortrait, aMember->avatar, aMember->avatarToken, aMember->avatarRev,
		paired ? mApp->GetString("RELAY_ROOM_COOP_P1", "1P") : "", aMember->online);
	if (aMember->sunflowerTrophy >= 1 && aMember->sunflowerTrophy <= 2)
	{
		const int badgeCy = paired ? (aPortrait.mY + 7) : (aPortrait.mY + aPortrait.mHeight - 6);
		DrawSunflowerTrophyBadge(g, aPortrait.mX + aPortrait.mWidth - 6, badgeCy, 16, aMember->sunflowerTrophy);
	}
	if (paired)
	{
		const Rect aPartnerPortrait(aPortrait.mX + anAvatarWidth + 4, aPortrait.mY, anAvatarWidth, aPortrait.mHeight);
		drawAvatar(aPartnerPortrait,
			aMember->coopPartner->avatar, aMember->coopPartner->avatarToken, aMember->coopPartner->avatarRev,
			mApp->GetString("RELAY_ROOM_COOP_P2", "2P"), aMember->coopPartner->online);
		if (aMember->coopPartner->sunflowerTrophy >= 1 && aMember->coopPartner->sunflowerTrophy <= 2)
		{
			DrawSunflowerTrophyBadge(g, aPartnerPortrait.mX + aPartnerPortrait.mWidth - 6, aPartnerPortrait.mY + 7,
				16, aMember->coopPartner->sunflowerTrophy);
		}
	}

	const int aLeft = aPortrait.mX + (paired ? 2 * anAvatarWidth + 4 : anAvatarWidth) + 8;
	const int aRight = aTile.Right() - 8;
	const bool isSelfPrimary = isSelf && theRoom.coopRole != RelayCoop::Role::P2;
	const auto aRole = isHost ? (isSelfPrimary ? mApp->GetString("RELAY_LOBBY_HOST", "Host (you)")
		: mApp->GetString("RELAY_ROOM_HOST", "Host")) : isSelfPrimary ? mApp->GetString("RELAY_ROOM_YOU", "You") : "";
	const auto aState = !aMember->online ? mApp->GetString("RELAY_ROOM_OFFLINE", "Disconnected")
		: paired && aMember->coopPartner->takeover ? mApp->GetString("RELAY_ROOM_COOP_TAKEOVER", "1P in control")
		: paired && !aMember->coopPartner->online ? mApp->GetString("RELAY_ROOM_COOP_OFFLINE", "2P offline")
		: isHost ? mApp->GetString("RELAY_ROOM_ONLINE", "Online")
		: aMember->ready ? mApp->GetString("RELAY_ROOM_READY", "Ready")
		: mApp->GetString("RELAY_ROOM_NOT_READY", "Not ready");
	const bool statePositive = aMember->online && (isHost || aMember->ready);
	const int aStateTextW = RelaySlateUi::BodyFont()->StringWidth(aState);
	const int aStateTotalW = aStateTextW + (statePositive ? 12 : 2);
	const int aStateLeftX = aRight - aStateTotalW;

	const int badgeW = std::min(62, RelaySlateUi::BodyFont()->StringWidth(aSeatName) + 12);
	RelaySlateUi::DrawGoldBadge(g, {aLeft, aTile.y + 6, badgeW, 17}, aSeatName);
	if (!aRole.empty())
	{
		const int roleX = aLeft + badgeW + 6;
		RelaySlateUi::DrawTextClipped(g, aRole, RelaySlateUi::BodyFont(), RelaySlateUi::Colors::TextTitle,
			{roleX, aTile.y + 6, std::max(10, aStateLeftX - roleX - 8), 17}, DS_ALIGN_LEFT);
	}
	if (statePositive)
	{
		RelaySlateUi::DrawFilledDot6(g, aStateLeftX, aTile.y + 6 + (17 - 6) / 2, RelaySlateUi::Colors::TextGreen);
		RelaySlateUi::DrawTextClipped(g, aState, RelaySlateUi::BodyFont(), RelaySlateUi::Colors::TextGreen,
			{aStateLeftX + 10, aTile.y + 6, aStateTextW + 2, 17}, DS_ALIGN_LEFT);
	}
	else
	{
		RelaySlateUi::DrawTextClipped(g, aState, RelaySlateUi::BodyFont(),
			!aMember->online ? RelaySlateUi::Colors::TextCoral : RelaySlateUi::Colors::TextSecondary,
			{aStateLeftX, aTile.y + 6, aStateTotalW, 17}, DS_ALIGN_RIGHT);
	}

	auto aName = PlayerName(*mApp, *aMember);
	if (paired)
		aName += " / " + aMember->coopPartner->name;
	// Strictly reserve 8px clearance from right-hand status area
	const int nameMaxW = std::max(24, aRight - aLeft);
	RelaySlateUi::DrawTextClipped(g, aName, RelaySlateUi::HeadingFont(), RelaySlateUi::Colors::TextPrimary,
		{aLeft, aTile.y + 24, nameMaxW, 20}, DS_ALIGN_LEFT);

	if (theRoom.swapFrom == theRoom.self && theRoom.swapTo == theSeat)
	{
		BattleHud::DrawBeveledRect(g, aTile.x + 6, aTile.Bottom() - 18, aTile.w - 12, 14, 1, Color(76, 54, 24, 225));
		RelaySlateUi::DrawTextClipped(g, mApp->GetString("RELAY_ROOM_SWAP_SENT", "Swap requested..."),
			RelaySlateUi::BodyFont(), RelaySlateUi::Colors::TextTitle,
			{aTile.x + 8, aTile.Bottom() - 18, aTile.w - 16, 14}, DS_ALIGN_CENTER);
		return;
	}

	if (theRoom.cloudRoomState.isResumedRoom)
	{
		if (const auto* preview = FindSeatPreview(theRoom.cloudRoomState, theSeat))
		{
			drawBuildSubBar(*preview);
			return;
		}
	}

	if (!aMember->seatModifiers)
		return;
	const auto& aModifiers = *aMember->seatModifiers;
	const bool isStandard = aModifiers.budgetMult == 1.0 && aModifiers.eliteWeightMult == 1.0 &&
		aModifiers.bonusSun == 0 && aModifiers.seedCooldownReduction == 0.0;
	const bool isLast = std::ranges::none_of(theRoom.members, [theSeat](const auto& member) { return member.seat > theSeat; });
	const int aLabelLeft = aTile.x + 8;
	const bool hasRightInlineBtn = (theRoom.coopRole != RelayCoop::Role::Solo && theSeat == theRoom.self)
		|| (theRoom.observerSeat != 0 && CanInviteCoop(theRoom, aMember));
	const int aLabelWidth = std::max(30, aRight - aLabelLeft - (hasRightInlineBtn ? 104 : 0));
	const int aBottomY = std::max(aPortrait.mY + aPortrait.mHeight + 5, aTile.Bottom() - 22);
	if (isLast && isStandard)
	{
		RelaySlateUi::DrawTextClipped(g, mApp->GetString("RELAY_ROOM_SEAT_MODIFIERS_ANCHOR", "Anchor / Standard 1.0x"),
			RelaySlateUi::BodyFont(), RelaySlateUi::Colors::TextSecondary,
			{aLabelLeft, aBottomY, aLabelWidth, 18}, DS_ALIGN_LEFT);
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
	std::string modLine = std::vformat(mApp->GetString("RELAY_ROOM_SEAT_MODIFIERS_PRESSURE", "Mobs {}x  Elite {}x"),
		std::make_format_args(aBudget, anElite));
	if (aModifiers.bonusSun > 0)
		modLine += " · " + std::vformat(mApp->GetString("RELAY_ROOM_SEAT_MODIFIERS_SUN", "+{} sun"),
			std::make_format_args(aModifiers.bonusSun));
	if (aModifiers.seedCooldownReduction > 0.0)
	{
		const auto aPercent = std::format("{:.8g}", aModifiers.seedCooldownReduction * 100.0);
		modLine += " · " + std::vformat(mApp->GetString("RELAY_ROOM_SEAT_MODIFIERS_COOLDOWN", "CD-{}%"),
			std::make_format_args(aPercent));
	}
	RelaySlateUi::DrawTextClipped(g, modLine, RelaySlateUi::BodyFont(), RelaySlateUi::Colors::TextSecondary,
		{aLabelLeft, aBottomY, aLabelWidth, 18}, DS_ALIGN_LEFT);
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

bool RelayLobbyDialog::IsLeaving() const
{
	return mLeavingRoom || (mApp && mApp->IsLeavingRelayRoom());
}

void RelayLobbyDialog::UpdateRoomControls()
{
	const auto lobbyLayout = ComputeLobbyLayout();
	const auto* aRoom = WaitingRoom();
	const auto* aMember = aRoom ? SeatMember(*aRoom, mInspectedSeat) : nullptr;
	const bool hasSelection = aMember && aMember->id == mInspectedMember;
	const bool isViewingProfile = hasSelection && mShowingProfile;
	const bool isInRoom = aRoom != nullptr;
	const bool isObserver = isInRoom && aRoom->observerSeat != 0;
	const bool isPartner = isInRoom && aRoom->coopRole == RelayCoop::Role::P2;
	const bool isHost = isInRoom && !isPartner && aRoom->self == aRoom->host;
	const bool isConnected = !IsLeaving() && isInRoom && mApp->mRelay->IsRoomConnected() && aRoom->phase == 'W';
	const bool canBrowseInLobby = !IsLeaving() && isInRoom && mApp->mRelay->IsRoomConnected() &&
		(aRoom->phase == 'W' || aRoom->phase == 'F');
	const bool isBrowsing = !mApp->mRelay && !mAvatarPickerOpen;
	const bool isLoading = mApp->mRelay && !isInRoom;
	const Rect& aPanel = lobbyLayout.panelRect;
	const int aLeft = aPanel.mX + 8;
	const int aWidth = std::max(40, aPanel.mWidth - 16);
	const int aButtonHeight = lobbyLayout.actionBtnH;
	const int aCapW = IMAGE_BUTTON_LEFT->mWidth + IMAGE_BUTTON_RIGHT->mWidth;
	const int aMidW = std::max(1, IMAGE_BUTTON_MIDDLE->mWidth);
	if (isInRoom)
	{
		const bool showObsHeight = aRoom->observerSeatsAvailable && aRoom->allowSpectate;
		const auto layout = ComputeWaitingRoomLayout(aPanel, *aRoom);
		for (int i = 0; i < MaxSeats; ++i)
		{
			const auto& sc = layout.seatCards[i];
			if (i < aRoom->capacity && !sc.Empty())
			{
				mSeatButtons[i]->Resize(sc.x, sc.y, sc.w, sc.h);
				mCoopAvatarButtons[i]->Resize(sc.x + 8, sc.y + 5, 36, 36);
			}
			else
			{
				mSeatButtons[i]->Resize(0, 0, 0, 0);
				mCoopAvatarButtons[i]->Resize(0, 0, 0, 0);
			}
		}
		for (int i = 0; i < static_cast<int>(mObserverButtons.size()); ++i)
		{
			const auto& oc = layout.observerCards[i];
			if (showObsHeight && !oc.Empty())
				mObserverButtons[i]->Resize(oc.x, oc.y, oc.w, oc.h);
			else
				mObserverButtons[i]->Resize(0, 0, 0, 0);
		}
		const int anActionW = (aWidth - 2 * 8) / 3;
		mProfileButton->Resize(aLeft, layout.seatActionY, anActionW, aButtonHeight);
		mSeatActionButton->Resize(aLeft + anActionW + 8, layout.seatActionY, anActionW, aButtonHeight);
		mOtherSeatActionButton->Resize(aLeft + 2 * (anActionW + 8), layout.seatActionY, anActionW, aButtonHeight);
	}
	else
	{
		mRoomButton->Resize(lobbyLayout.leftBtnX, lobbyLayout.actionBtnY, lobbyLayout.actionBtnW, aButtonHeight);
		mDirectButton->Resize(lobbyLayout.rightBtnX, lobbyLayout.actionBtnY, lobbyLayout.actionBtnW, aButtonHeight);
#ifdef PVZ_RELAY_ONLINE
		mInviteButton->Resize(lobbyLayout.centerBtnX, lobbyLayout.actionBtnY, lobbyLayout.actionBtnW, aButtonHeight);
		mServerButton->Resize(lobbyLayout.rightBtnX, lobbyLayout.actionBtnY, lobbyLayout.actionBtnW, aButtonHeight);
#endif
	}
	const int anAvatarY = aPanel.mY + 8;
	mAvatarButton->Move(mAvatarButton->mX, anAvatarY);
	if (mAvatarPickerOpen)
	{
		constexpr int GridPadX = 14;
		constexpr int ChoiceGap = 8;
		const int aGridLeft = aPanel.mX + GridPadX;
		const int aGridW = std::max(100, aPanel.mWidth - GridPadX * 2);
		const int aChoiceWidth = (aGridW - (AvatarGridCols - 1) * ChoiceGap) / AvatarGridCols;
		const int aChoiceTop = aPanel.mY + 108;
		for (int i = 0; i < AvatarPresetCount; ++i)
		{
			const int slot = i % AvatarsPerPage;
			const int col = slot % AvatarGridCols;
			const int row = slot / AvatarGridCols;
			mAvatarChoices[i]->Resize(aGridLeft + col * (aChoiceWidth + ChoiceGap), aChoiceTop + row * 80, aChoiceWidth, 74);
		}
	}
#ifdef PVZ_RELAY_ONLINE
	const bool isOnlineRoom = isInRoom && !aRoom->serverAddress.empty();
	const bool onlineBlocked = IsOnlineProtocolIncompatible() || IsOnlineHealthBlocked();
	const bool canCreate = !mBrowseOnline || (!mOnlineServer.address.empty() && !onlineBlocked);
	// In waiting room, Room Settings / Copy Invite / Avatar are drawn as crisp dark-slate buttons in the top action bar.
	// In lobby, Create Room is rendered in DrawRooms as the unique warm-gold primary button, and the other 2 keep native stone texture with #F2F6FC text.
	ShowButton(*mRoomButton, isBrowsing && !isViewingProfile && !mAvatarPickerOpen, isBrowsing && canCreate);
	mRoomButton->mBtnNoDraw = isBrowsing;
	ShowButton(*mDirectButton, !mBrowseOnline && !isInRoom && !mAvatarPickerOpen, isBrowsing);
	mDirectButton->mBtnNoDraw = !isInRoom;
	ShowButton(*mServerButton, mBrowseOnline && !isInRoom && !mAvatarPickerOpen, isBrowsing);
	mServerButton->mBtnNoDraw = !isInRoom;
	ShowButton(*mInviteButton, mBrowseOnline && !isInRoom && !mAvatarPickerOpen, isBrowsing);
	mInviteButton->mBtnNoDraw = !isInRoom;
	ShowButton(*mCopyInviteButton, false, false);
	if (mBrowseModeButton)
		ShowButton(*mBrowseModeButton, false, false);
#else
	constexpr bool isOnlineRoom = false;
	ShowButton(*mRoomButton, isBrowsing && !isViewingProfile && !mAvatarPickerOpen, isBrowsing);
	mRoomButton->mBtnNoDraw = isBrowsing;
	ShowButton(*mDirectButton, !isInRoom && !mAvatarPickerOpen, isBrowsing);
	mDirectButton->mBtnNoDraw = !isInRoom;
#endif
	ShowButton(*mJoinButton, false, false);
	ShowButton(*mWatchButton, false, false);
	ShowButton(*mAvatarButton, false, false);
	// Legacy crushed stone pagination buttons are permanently replaced by RelaySlateUi footer buttons in DrawRooms/MouseDown.
	ShowButton(*mPreviousButton, false, false);
	ShowButton(*mNextButton, false, false);
	// Disable room-row blank area clicks (anti-Android scroll misclick); Join & Spectate rects handle clicks in MouseDown
	for (int i = 0; i < RoomRowCount; ++i)
		ShowButton(*mRoomRows[i], false, false);
	for (int i = 0; i < MaxSeats; ++i)
	{
		const bool seatAllowed = !isInRoom || IsValidResumedSeat(*aRoom, i + 1);
		const bool seatOccupied = isInRoom && SeatMember(*aRoom, i + 1) != nullptr;
		const bool seatEnabled = isConnected ? (!isPartner && seatAllowed)
			: (canBrowseInLobby && seatOccupied);
		ShowButton(*mSeatButtons[i], isInRoom && i < aRoom->capacity && !isViewingProfile && !mAvatarPickerOpen &&
			(!isPartner || aRoom->phase == 'W' || aRoom->phase == 'F'), seatEnabled);
		const bool canInvite = isConnected && !isViewingProfile && !mAvatarPickerOpen && !mConfirmKick &&
			CanInviteCoop(*aRoom, SeatMember(*aRoom, i + 1));
		ShowButton(*mCoopAvatarButtons[i], canInvite, canInvite);
	}
	const auto* aSelf = isInRoom ? SeatMember(*aRoom, aRoom->self) : nullptr;
	for (int i = 0; i < static_cast<int>(mObserverButtons.size()); ++i)
	{
		const bool show = isInRoom && aRoom->observerSeatsAvailable && aRoom->allowSpectate && !isViewingProfile && !mAvatarPickerOpen;
		const bool canMove = show && isConnected && aSelf && !isHost && !isPartner && !aSelf->ready &&
			!aSelf->coopPartner && !aRoom->observers[i].id;
		ShowButton(*mObserverButtons[i], show, canMove);
	}
	ShowButton(*mProfileButton, hasSelection && !isViewingProfile && !mConfirmKick && !mAvatarPickerOpen, canBrowseInLobby);
	if (isViewingProfile || mAvatarPickerOpen)
	{
		if (isViewingProfile)
		{
			LabelButton(*mLawnNoButton, mApp->GetString("RELAY_LOBBY_BACK", "Back"));
			const int btnW = std::clamp(aCapW + std::max(0, (210 - aCapW) / aMidW) * aMidW, 200, 220);
			mLawnNoButton->Resize(aLeft + (aWidth - btnW) / 2, mLawnNoButton->mY, btnW, mLawnNoButton->mHeight);
			mLawnNoButton->mBtnNoDraw = true;
		}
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
	ShowButton(*mLawnNoButton, true, !IsLeaving());
	LabelButton(*mLawnYesButton, !isInRoom ? ""
		: isHost ? mApp->GetString("RELAY_ROOM_START", "Start Match")
		: aSelf && aSelf->ready
		? mApp->GetString("RELAY_ROOM_UNREADY", "Cancel Ready") : mApp->GetString("RELAY_ROOM_READY", "Ready"));
	const bool hasMissingExt = isInRoom && !aRoom->cloudRoomState.missingExtensions.empty();
	const bool canStart = isHost && !hasMissingExt && ResumeWaitStatus(*mApp, *aRoom).empty()
		&& std::all_of(aRoom->members.begin(), aRoom->members.end(), [aRoom](const auto& theMember) {
			return theMember.online && (theMember.seat == aRoom->host || theMember.ready);
		});
	const bool showYes = isInRoom && !isPartner && !isObserver;
	ShowButton(*mLawnYesButton, showYes, isConnected && (!isHost || canStart));
	mLawnYesButton->mBtnNoDraw = true;
	mLawnNoButton->mBtnNoDraw = true;
	// Position footer stone buttons: centered single stone Back/Leave button when mLawnYesButton is hidden
	if (mLawnYesButton && mLawnNoButton)
	{
		const int btnY = mLawnNoButton->mY;
		const int btnH = mLawnNoButton->mHeight;
		if (!showYes)
		{
			const int targetW = std::min(220, std::max(200, aWidth / 2));
			const int snappedW = aCapW + std::max(0, (targetW - aCapW) / aMidW) * aMidW;
			const int btnW = std::clamp(snappedW, 200, 220);
			mLawnNoButton->Resize(aLeft + (aWidth - btnW) / 2, btnY, btnW, btnH);
		}
		else
		{
			constexpr int btnGap = 16;
			const int btnW = (aWidth - btnGap) / 2;
			mLawnYesButton->Resize(aLeft, btnY, btnW, btnH);
			mLawnNoButton->Resize(aLeft + btnW + btnGap, btnY, aWidth - btnW - btnGap, btnH);
		}
	}

	if (isPartner && aRoom->phase != 'W' && aRoom->phase != 'F')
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
		// Leave Co-op is now rendered as a compact danger button inside the paired seat card bottom-right
		ShowButton(*mSeatActionButton, false, false);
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
	const int aRowsPerPage = ComputeLobbyLayout().rowsPerPage;
	const int aPage = std::clamp(mRoomPage + theStep, 0, std::max(0, (static_cast<int>(mRooms.size()) - 1) / aRowsPerPage));
	if (mRoomPage != aPage)
	{
		mRoomPage = aPage;
		mSelectedRoomId.clear();
		mSelectedRoomAddress.clear();
		UpdateRoomControls();
		MarkDirty();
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
	SetVisible(false);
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
	if (mApp->mRelay || !aRoom || (!theWatch && !CanJoinListing(*aRoom)))
		return;
	if (theWatch && !aRoom->allowSpectate)
		return;

	// Option A: Unlocked rooms connect directly with zero confirmation dialog
	if (!aRoom->locked)
	{
#ifdef PVZ_RELAY_ONLINE
		if (aRoom->crossNetwork && !aRoom->address.empty())
		{
			const auto aServer = RelayOnline::Selected();
			if (aServer.address != aRoom->address)
			{
				mApp->mRelayLobbyNotice = RelayServerError(*mApp, "OFFICIAL_NODE_MISSING");
				MarkDirty();
				return;
			}
			const auto anError = OnlineConnectionError(aRoom->address);
			if (!anError.empty())
			{
				mApp->mRelayLobbyNotice = RelayServerError(*mApp, anError);
				MarkDirty();
				return;
			}
			const auto aPermission = RelayOnline::EnsureLocalPermission(aServer, true);
			if (aPermission != RelayOnline::LocalPermission::Granted)
			{
				mApp->mRelayLobbyNotice = RelayServerError(*mApp, RelayOnline::LocalPermissionStatus(aPermission));
				MarkDirty();
				return;
			}
		}
#endif
		const std::string aNickname = mApp->mPlayerInfo ? mApp->mPlayerInfo->mName : "";
		auto aConnection = RelayClient::ConnectRoom(aRoom->address, aRoom->port, aRoom->id,
			RelayClient::LocalIdentity(), GetSelectedAvatar(), aNickname, "", false, aRoom->crossNetwork, theWatch);
		if (!aConnection)
		{
			mApp->mRelayLobbyNotice = RelayRoomError(*mApp, aRoom->crossNetwork ? "CONNECT" : "MISSING");
			MarkDirty();
			return;
		}
		mApp->mRelayLobbyNotice.clear();
		mApp->mRelay = std::move(aConnection);
		BeginRoomConnection(false);
		return;
	}

	// Locked room: open compact "Enter Room Password" dialog and hide lobby behind it
	auto* aDialog = new RelayDialog(mApp, RelayDialog::Mode::Discovered, aRoom, theWatch);
	mApp->CenterDialog(aDialog, aDialog->mWidth, aDialog->mHeight);
	mApp->AddDialog(DIALOG_RELAY, aDialog);
	SetVisible(false);
#if defined(PVZ_RELAY_ONLINE) && defined(__ANDROID__)
	mWidgetManager->SetFocus(aDialog);
#else
	aDialog->KeyDown(KEYCODE_TAB);
#endif
}

void RelayLobbyDialog::SelectRoomRow(int theRow)
{
	const int anIndex = mRoomPage * ComputeLobbyLayout().rowsPerPage + theRow;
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
	if (!aRoom || theSeat > aRoom->capacity || !mApp->mRelay->IsRoomConnected() || IsLeaving() ||
		(aRoom->phase != 'W' && aRoom->phase != 'F'))
		return;

	mSeatCursor = theSeat;
	mRoomStatus.clear();
	mApp->mRelayLobbyNotice.clear();
	ClearSeatSelection();
	if (aRoom->phase == 'F')
	{
		if (const auto* aMember = SeatMember(*aRoom, theSeat))
		{
			mInspectedSeat = theSeat;
			mInspectedMember = aMember->id;
		}
		UpdateRoomControls();
		return;
	}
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
	if (!aRoom || !mApp->mRelay->IsRoomConnected() || IsLeaving())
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
	RelaySlateUi::DrawTextClipped(g, mApp->GetString("RELAY_LOBBY_PICK_AVATAR", "Choose an avatar"),
		RelaySlateUi::HeadingFont(), RelaySlateUi::Colors::TextPrimary,
		{thePanel.mX + 14, thePanel.mY + 6, std::max(80, thePanel.mWidth - 96), 20}, DS_ALIGN_LEFT, true);

	const int aTotalPages = std::max(1, (AvatarPresetCount + AvatarsPerPage - 1) / AvatarsPerPage);
	if (aTotalPages > 1)
	{
		RelaySlateUi::DrawTextClipped(g, std::format("{}/{}", mAvatarPage + 1, aTotalPages),
			RelaySlateUi::BodyFont(), RelaySlateUi::Colors::TextTitle,
			{thePanel.mX + thePanel.mWidth - 76, thePanel.mY + 6, 60, 20}, DS_ALIGN_RIGHT);
	}

	// Recessed dark container for QQ Avatar card + 5-col preset grid.
	const Rect aConfirm = AvatarConfirmRect(thePanel);
	const Rect aCancel = AvatarCancelRect(thePanel);
	const Rect aGridBox(thePanel.mX + 10, thePanel.mY + 28, thePanel.mWidth - 20,
		std::max(150, aConfirm.mY - 12 - (thePanel.mY + 28)));
	BattleHud::DrawBeveledRect(g, aGridBox.mX, aGridBox.mY, aGridBox.mWidth, aGridBox.mHeight, 2, Color(24, 18, 14, 190));
	BattleHud::DrawBeveledOutline(g, aGridBox.mX, aGridBox.mY, aGridBox.mWidth, aGridBox.mHeight, 2, Color(165, 140, 115, 95));

	// Top QQ Avatar card
	const Rect aQqCard = AvatarQqCardRect(thePanel);
	const bool aSettingOn = mApp->mClientSettings.mUseQqAvatar;
#ifdef PVZ_RELAY_ONLINE
	const bool aHasKey = RelayOnline::HasCloudSaveKey();
	const auto* aWaitingRoom = WaitingRoom();
	const bool aNodeOn = mOnlineServer.IsOfficial() && RelayOnline::CapabilitiesFor(mOnlineServer).avatar &&
		(aWaitingRoom ? !aWaitingRoom->serverAddress.empty() : mBrowseOnline);
#else
	const bool aHasKey = false;
	const bool aNodeOn = false;
#endif
	const bool aQqSelectable = aSettingOn && aHasKey && aNodeOn;
	const bool aQqPicked = aQqSelectable && mFocusedPreferQq;
	const bool aQqHovered = aQqSelectable && aQqCard.Contains(aMouseX, aMouseY);
	const Color aQqBg = !aQqSelectable ? Color(28, 26, 26, 175)
		: aQqPicked ? Color(76, 62, 32, 235)
		: aQqHovered ? Color(54, 42, 30, 225) : Color(34, 26, 20, 210);
	const Color aQqBorder = aQqPicked ? BattleHud::COLOR_BOSS_TICK
		: aQqHovered ? Color(210, 185, 140, 180)
		: aQqSelectable ? Color(120, 100, 82, 115) : Color(88, 84, 82, 95);
	BattleHud::DrawBeveledRect(g, aQqCard.mX, aQqCard.mY, aQqCard.mWidth, aQqCard.mHeight, 2, aQqBg);
	BattleHud::DrawBeveledOutline(g, aQqCard.mX, aQqCard.mY, aQqCard.mWidth, aQqCard.mHeight, 2, aQqBorder);
	const Rect aQqThumb(aQqCard.mX + 8, aQqCard.mY + 10, 48, 48);
	BattleHud::DrawBeveledRect(g, aQqThumb.mX, aQqThumb.mY, aQqThumb.mWidth, aQqThumb.mHeight, 1, Color(18, 22, 30, 230));
	BattleHud::DrawBeveledOutline(g, aQqThumb.mX, aQqThumb.mY, aQqThumb.mWidth, aQqThumb.mHeight, 1, aQqBorder);
	mApp->mReanimatorCache->DrawRelayAvatar(g, Rect(aQqThumb.mX + 2, aQqThumb.mY + 2, aQqThumb.mWidth - 4, aQqThumb.mHeight - 4),
		std::clamp(mFocusedAvatar, 0, AvatarPresetCount - 1),
		aQqSelectable ? std::string_view(mApp->SelfQqAvatarToken()) : std::string_view{},
		aQqSelectable ? mApp->SelfQqAvatarRev() : 0);
	const int aQqTextX = aQqThumb.mX + aQqThumb.mWidth + 10;
	const int aQqTextW = std::max(40, aQqCard.mX + aQqCard.mWidth - aQqTextX - 10);
	const std::string aQqTitle = mApp->GetString("RELAY_AVATAR_QQ_TITLE", "QQ Avatar");
	std::string aQqHint;
	if (!aSettingOn)
		aQqHint = mApp->GetString("RELAY_AVATAR_QQ_DISABLED_SETTING", "QQ Avatar is disabled in Settings");
	else if (!aHasKey)
		aQqHint = mApp->GetString("RELAY_AVATAR_QQ_NEED_KEY", "Bind a cloud save key to enable");
	else if (!aNodeOn)
		aQqHint = mApp->GetString("RELAY_AVATAR_QQ_NODE_UNAVAILABLE", "Available in online rooms when enabled on the node");
	else
		aQqHint = mApp->GetString("RELAY_AVATAR_QQ_HINT", "Shown in online rooms only; switch back or disable in Settings anytime");
	RelaySlateUi::DrawTextClipped(g, aQqTitle, RelaySlateUi::HeadingFont(),
		!aQqSelectable ? Color(148, 146, 142) : (aQqPicked ? RelaySlateUi::Colors::TextTitle : RelaySlateUi::Colors::TextPrimary),
		{aQqTextX, aQqCard.mY + 10, aQqTextW, 20}, DS_ALIGN_LEFT);
	RelaySlateUi::DrawTextClipped(g, aQqHint, RelaySlateUi::BodyFont(),
		!aQqSelectable ? Color(140, 138, 134) : RelaySlateUi::Colors::TextSecondary,
		{aQqTextX, aQqCard.mY + 34, aQqTextW, 20}, DS_ALIGN_LEFT);

	const int aStart = mAvatarPage * AvatarsPerPage;
	const int aEnd = std::min(aStart + AvatarsPerPage, AvatarPresetCount);
	for (int i = aStart; i < aEnd; ++i)
	{
		const auto& aChoice = *mAvatarChoices[i];
		const Rect aTile(aChoice.mX, aChoice.mY, aChoice.mWidth, aChoice.mHeight);
		const bool isPicked = !aQqPicked && (i == mFocusedAvatar);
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
		mApp->mReanimatorCache->DrawRelayAvatar(g, Rect(aTile.mX + 10, aTile.mY + 6, aTile.mWidth - 20, 45), i);
		const std::string aLabelStr(PvzpStringTranslate(aChoice.mLabel));
		RelaySlateUi::DrawTextClipped(g, aLabelStr, RelaySlateUi::BodyFont(),
			isPicked ? RelaySlateUi::Colors::TextTitle : RelaySlateUi::Colors::TextPrimary,
			{aTile.mX + 4, aTile.mY + 53, std::max(1, aTile.mWidth - 8), 18}, DS_ALIGN_CENTER);
	}

	// Bottom compact preview strip (left) + Confirm / Cancel buttons (right).
	const Rect aPreview(thePanel.mX + 12, aConfirm.mY - 6, aConfirm.mX - (thePanel.mX + 12) - 10, 42);
	BattleHud::DrawBeveledRect(g, aPreview.mX, aPreview.mY, aPreview.mWidth, aPreview.mHeight, 2, Color(32, 24, 18, 215));
	BattleHud::DrawBeveledOutline(g, aPreview.mX, aPreview.mY, aPreview.mWidth, aPreview.mHeight, 2, Color(165, 140, 115, 100));
	const int aPreviewIdx = std::clamp(mFocusedAvatar, 0, AvatarPresetCount - 1);
	mApp->mReanimatorCache->DrawRelayAvatar(g, Rect(aPreview.mX + 5, aPreview.mY + 4, 34, 34), aPreviewIdx,
		aQqPicked ? std::string_view(mApp->SelfQqAvatarToken()) : std::string_view{},
		aQqPicked ? mApp->SelfQqAvatarRev() : 0);
	const int aTextX = aPreview.mX + 46;
	const int aTextW = std::max(24, aPreview.mX + aPreview.mWidth - aTextX - 6);
	const std::string aPreviewTitle = aQqPicked ? aQqTitle : std::string(PvzpStringTranslate(mAvatarChoices[aPreviewIdx]->mLabel));
	RelaySlateUi::DrawTextClipped(g, aPreviewTitle, RelaySlateUi::HeadingFont(), RelaySlateUi::Colors::TextPrimary,
		{aTextX, aPreview.mY + 4, aTextW, 18}, DS_ALIGN_LEFT);
	if (mApp->mPlayerInfo)
		RelaySlateUi::DrawTextClipped(g, mApp->mPlayerInfo->mName, RelaySlateUi::BodyFont(), RelaySlateUi::Colors::TextGreen,
			{aTextX, aPreview.mY + 22, aTextW, 16}, DS_ALIGN_LEFT);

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
	const int aTextW = std::max(20, theCard.mX + theCard.mWidth - aTextX - 8);
	RelaySlateUi::DrawTextClipped(g, theHeading, RelaySlateUi::BodyFont(), RelaySlateUi::Colors::TextTitle,
		{aTextX, theCard.mY + 8, aTextW, 18}, DS_ALIGN_LEFT);
	if (mApp->mPlayerInfo)
		RelaySlateUi::DrawTextClipped(g, mApp->mPlayerInfo->mName, RelaySlateUi::HeadingFont(), RelaySlateUi::Colors::TextGreen,
			{aTextX, theCard.mY + 28, aTextW, 22}, DS_ALIGN_LEFT);
}

void RelayLobbyDialog::MouseDown(int x, int y, int theClickCount)
{
#if defined(_WIN32) || defined(PVZ_RELAY_ONLINE)
	const LobbyLayout lobbyLayout = ComputeLobbyLayout();
	const Rect& aPanel = lobbyLayout.panelRect;
#else
	const Rect aPanel(GetLeft() + 10, GetTop(), GetWidth() - 20, RoomPanelHeight);
#endif
#ifdef PVZ_RELAY_ONLINE
	if (theClickCount > 0 && !mAvatarPickerOpen && mApp->HasOptionalUpdate() && UpdateEntryRect().Contains(x, y))
	{
		mApp->ShowRelayUpdateDialog();
		return;
	}
	if (lobbyLayout.hasBanner && lobbyLayout.dismissible && lobbyLayout.bannerCloseBtn.Contains(x, y))
	{
		if (mAnnouncement)
		{
			mDismissedAnnounceId = mAnnouncement->id;
			RelayOnline::SaveDismissedAnnounceId(mDismissedAnnounceId);
			MarkDirty();
		}
		return;
	}
#endif
	if (mAvatarPickerOpen)
	{
		if (AvatarQqCardRect(aPanel).Contains(x, y))
		{
#ifdef PVZ_RELAY_ONLINE
			const auto* aWaitingRoom = WaitingRoom();
			const bool aNodeOn = mOnlineServer.IsOfficial() && RelayOnline::CapabilitiesFor(mOnlineServer).avatar &&
				(aWaitingRoom ? !aWaitingRoom->serverAddress.empty() : mBrowseOnline);
			if (mApp->mClientSettings.mUseQqAvatar && RelayOnline::HasCloudSaveKey() && aNodeOn)
			{
				mFocusedPreferQq = true;
				mApp->PlaySample(SOUND_BUTTONCLICK);
				MarkDirty();
			}
#endif
			return;
		}
		if (AvatarConfirmRect(aPanel).Contains(x, y))
		{
			SelectAvatar(std::clamp(mFocusedAvatar, 0, AvatarPresetCount - 1));
			return;
		}
		if (AvatarCancelRect(aPanel).Contains(x, y))
		{
			SetAvatarPickerOpen(false);
			return;
		}
	}
#if defined(_WIN32) || defined(PVZ_RELAY_ONLINE)
	else if (const auto* aRoom = WaitingRoom(); aRoom && !mShowingProfile)
	{
		const auto layout = ComputeWaitingRoomLayout(aPanel, *aRoom);
		const bool isWaiting = !IsLeaving() && mApp->mRelay && mApp->mRelay->IsRoomConnected() && aRoom->phase == 'W';
		const bool canBrowseInLobby = !IsLeaving() && mApp->mRelay && mApp->mRelay->IsRoomConnected() &&
			(aRoom->phase == 'W' || aRoom->phase == 'F');
		if (canBrowseInLobby && layout.settingsBtn.Contains(x, y))
		{
			OpenRoomForm(true);
			return;
		}
#ifdef PVZ_RELAY_ONLINE
		if (canBrowseInLobby && layout.copyInviteBtn.Contains(x, y))
		{
			ButtonDepress(CopyInviteButtonId);
			return;
		}
#endif
		if (canBrowseInLobby && layout.avatarBtn.Contains(x, y))
		{
			SetAvatarPickerOpen(true);
			return;
		}
		if (isWaiting && !layout.splitCoopBtn.Empty() && layout.splitCoopBtn.Contains(x, y))
		{
			mRoomStatus.clear();
			mApp->mRelayLobbyNotice.clear();
			mApp->mRelay->SendRoomCommand("COOP_LEAVE");
			return;
		}
		if (isWaiting && aRoom->observerSeat != 0)
		{
			for (int i = 0; i < aRoom->capacity && i < MaxSeats; ++i)
			{
				if (!layout.seatApply2pBtns[i].Empty() && layout.seatApply2pBtns[i].Contains(x, y))
				{
					if (const auto* member = SeatMember(*aRoom, i + 1); member && CanInviteCoop(*aRoom, member))
					{
						ClearSeatSelection();
						mRoomStatus.clear();
						mApp->mRelay->SendRoomCommand(std::format("COOP_INVITE {} {}", member->seat, member->id));
						MarkDirty();
					}
					return;
				}
			}
		}
#ifdef PVZ_RELAY_ONLINE
		if (aRoom->cloudRoomState.isResumedRoom && layout.copyCodeBtn.Contains(x, y))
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
#endif
		if (aRoom->cloudRoomState.isResumedRoom)
		{
			for (int i = 0; i < aRoom->capacity && i < MaxSeats; ++i)
			{
				if (layout.seatBuildBars[i].Contains(x, y))
				{
					mPinnedHexTooltipSeat = (mPinnedHexTooltipSeat == i + 1) ? 0 : (i + 1);
					MarkDirty();
					return;
				}
			}
			if (mPinnedHexTooltipSeat != 0)
			{
				mPinnedHexTooltipSeat = 0;
				MarkDirty();
			}
		}
	}
	else if (!WaitingRoom() && !mApp->mRelay)
	{
		if (lobbyLayout.playerCard.Contains(x, y))
		{
			SetAvatarPickerOpen(true);
			return;
		}
#ifdef PVZ_RELAY_ONLINE
		if (lobbyLayout.publicTab.Contains(x, y))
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
		if (lobbyLayout.lanTab.Contains(x, y))
		{
			if (mBrowseOnline)
				SetOnlineBrowsing(false);
			return;
		}
#endif
		if (mBrowseOnline && lobbyLayout.serverPill.Contains(x, y))
		{
			OpenOnlineDialog(false);
			return;
		}
#endif
		if (lobbyLayout.hasPages)
		{
			if (mRoomPage > 0 && lobbyLayout.prevPageBtn.Contains(x, y))
			{
				mApp->PlaySample(SOUND_BUTTONCLICK);
				ChangeRoomPage(-1);
				return;
			}
			if ((mRoomPage + 1) < lobbyLayout.totalPages && lobbyLayout.nextPageBtn.Contains(x, y))
			{
				mApp->PlaySample(SOUND_BUTTONCLICK);
				ChangeRoomPage(1);
				return;
			}
		}
		if (lobbyLayout.refreshBtn.Contains(x, y))
		{
			mApp->PlaySample(SOUND_BUTTONCLICK);
			mManualRoomRefresh = mBrowseOnline;
			mLastDiscovery = 0;
			MarkDirty();
			return;
		}
		const int aStart = mRoomPage * lobbyLayout.rowsPerPage;
		const int aCount = std::min(lobbyLayout.rowsPerPage, static_cast<int>(mRooms.size()) - aStart);
		for (int i = 0; i < aCount; ++i)
		{
			if (lobbyLayout.joinRects[static_cast<std::size_t>(i)].Contains(x, y))
			{
				if (aStart + i < static_cast<int>(mRooms.size()) && !CanJoinListing(mRooms[aStart + i]))
					return;
				SelectRoomRow(i);
				JoinSelectedRoom(false);
				return;
			}
			if (lobbyLayout.watchRects[static_cast<std::size_t>(i)].Contains(x, y))
			{
				if (aStart + i < static_cast<int>(mRooms.size()) && !mRooms[aStart + i].allowSpectate)
					return;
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
#if defined(_WIN32) || defined(PVZ_RELAY_ONLINE)
	if (!WaitingRoom() && !mApp->mRelay)
	{
		const auto layout = ComputeLobbyLayout();
		if (layout.hasPages)
		{
			ChangeRoomPage(theDelta < 0 ? 1 : -1);
			return;
		}
	}
#endif
	LawnDialog::MouseWheel(theDelta);
}

void RelayLobbyDialog::ButtonDepress(int theId)
{
	if (mAvatarPickerOpen)
	{
		if (theId >= FirstAvatarChoiceId && theId < FirstAvatarChoiceId + AvatarPresetCount)
		{
			mFocusedAvatar = theId - FirstAvatarChoiceId;
			mFocusedPreferQq = false;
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
		if (IsLeaving())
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
		default:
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
			const int aRowsPerPage = ComputeLobbyLayout().rowsPerPage;
			const auto* aSelected = SelectedRoom();
			const int anIndex = aSelected ? static_cast<int>(aSelected - mRooms.data()) + (theKey == KEYCODE_UP ? -1 : 1)
				: mRoomPage * aRowsPerPage;
			const int aNext = std::clamp(anIndex, 0, static_cast<int>(mRooms.size()) - 1);
			mRoomPage = aNext / aRowsPerPage;
			SelectRoomRow(aNext % aRowsPerPage);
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
	mFocusedPreferQq = mApp->mPlayerInfo ? mApp->mPlayerInfo->LoadPreferQqAvatar() : true;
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
	{
		mApp->mPlayerInfo->SaveRelayAvatarId(RelayAvatarPresets[theIndex].savedId);
		mApp->mPlayerInfo->SavePreferQqAvatar(mFocusedPreferQq);
	}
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
