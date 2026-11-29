#include "RelayLobbyDialog.h"
#include "GameButton.h"
#include "GameSelector.h"
#include "../Plant.h"
#include "../Zombie.h"
#include "../System/PlayerInfo.h"
#include "../System/ReanimationLawn.h"
#include "../../LawnApp.h"
#include "../../Resources.h"
#include "graphics/MemoryImage.h"
#include <algorithm>
#include <format>

namespace
{
constexpr int RoomButtonId = 1100;
constexpr int DirectButtonId = 1101;
constexpr int AvatarButtonId = 1102;
constexpr int FirstAvatarChoiceId = 1110;
constexpr int RoomPanelHeight = 120;
constexpr Color Gold(244, 221, 158);
constexpr Color Parchment(254, 241, 199);
constexpr Color Moss(190, 224, 128);

struct AvatarPreset
{
	int id;
	SeedType plant;
	ZombieType zombie;
};

constexpr AvatarPreset AvatarPresets[] = {
	{1, SEED_PEASHOOTER, ZOMBIE_INVALID},
	{2, SEED_SUNFLOWER, ZOMBIE_INVALID},
	{3, SEED_WALLNUT, ZOMBIE_INVALID},
	{4, SEED_NONE, ZOMBIE_NORMAL},
	{5, SEED_NONE, ZOMBIE_PAIL},
};

void DrawRoomPanel(Graphics* g, const Rect& theRect, const Color& theBackground)
{
	g->SetColor(Color(49, 30, 21));
	g->FillRect(theRect);
	g->SetColor(theBackground);
	g->FillRect(theRect.mX + 1, theRect.mY + 1, theRect.mWidth - 2, theRect.mHeight - 2);
}
}

RelayLobbyDialog::RelayLobbyDialog(LawnApp* theApp)
	: LawnDialog(theApp, DIALOG_RELAY_LOBBY, true, theApp->GetString("RELAY_LOBBY", "Multiplayer Lobby"),
		"", "", Dialog::BUTTONS_OK_CANCEL)
{
	static_assert(std::size(AvatarPresets) == AvatarPresetCount);
	mRoomButton = MakeButton(RoomButtonId, this, mApp->GetString("RELAY_CREATE_ROOM", "Create Room"));
#ifdef _WIN32
	mDirectButton = MakeButton(DirectButtonId, this, mApp->GetString("RELAY_DIRECT_CONNECT", "Direct Connect"));
#endif
	mAvatarButton = MakeButton(AvatarButtonId, this, mApp->GetString("RELAY_LOBBY_CHANGE_AVATAR", "Change Avatar"));
	if (mApp->mPlayerInfo)
	{
		mAvatarSetting = std::format("RelayAvatar.{}", mApp->mPlayerInfo->mId);
		int aSavedId = 0;
		if (mApp->RegistryReadInteger(mAvatarSetting, &aSavedId))
		{
			auto aPreset = std::find_if(std::begin(AvatarPresets), std::end(AvatarPresets),
				[aSavedId](const AvatarPreset& thePreset) { return thePreset.id == aSavedId; });
			if (aPreset != std::end(AvatarPresets))
				mSelectedAvatar = static_cast<int>(aPreset - std::begin(AvatarPresets));
		}
	}
	for (int i = 0; i < AvatarPresetCount; ++i)
	{
		const auto& aPreset = AvatarPresets[i];
		auto aName = aPreset.plant != SEED_NONE ? Plant::GetNameString(aPreset.plant)
			: std::format("[{}]", GetZombieDefinition(aPreset.zombie).mZombieName);
		mAvatarChoices[i] = MakeButton(FirstAvatarChoiceId + i, this, aName);
		mAvatarChoices[i]->mBtnNoDraw = true;
		mAvatarChoices[i]->mVisible = false;
		mAvatarChoices[i]->mMouseVisible = false;
	}
	mLawnYesButton->SetLabel(mApp->GetString("RELAY_SOLO_ADVENTURE", "Solo Adventure"));
	mLawnNoButton->SetLabel(mApp->GetString("RELAY_LOBBY_BACK", "Back"));
	CalcSize(405, 220);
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
}

void RelayLobbyDialog::RemovedFromManager(WidgetManager* theManager)
{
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

	constexpr int ChoiceGap = 8;
	const int aChoiceWidth = (GetWidth() - 48 - (AvatarPresetCount - 1) * ChoiceGap) / AvatarPresetCount;
	const int aChoicesX = (mWidth - aChoiceWidth * AvatarPresetCount - (AvatarPresetCount - 1) * ChoiceGap) / 2;
	for (int i = 0; i < AvatarPresetCount; ++i)
		mAvatarChoices[i]->Resize(aChoicesX + i * (aChoiceWidth + ChoiceGap), GetTop() + 34, aChoiceWidth, 76);
}

void RelayLobbyDialog::Draw(Graphics* g)
{
	LawnDialog::Draw(g);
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
}

void RelayLobbyDialog::DrawAvatar(Graphics* g, const Rect& theFrame, int theIndex)
{
	auto& anImage = mAvatarImages[theIndex];
	auto& aSource = mAvatarSources[theIndex];
	if (!anImage)
	{
		const auto& aPreset = AvatarPresets[theIndex];
		auto& aCache = *mApp->mReanimatorCache;
		anImage = aPreset.plant != SEED_NONE ? aCache.MakeCachedPlantFrame(aPreset.plant, VARIATION_NORMAL)
			: aCache.MakeCachedZombieFrame(aPreset.zombie);
		const int aWidth = anImage->GetWidth();
		const int aHeight = anImage->GetHeight();
		const auto* aPixels = anImage->GetBits();
		int aLeft = aWidth, aRight = 0, aTop = aHeight, aBottom = 0;
		for (int y = 0; y < aHeight; ++y)
		{
			for (int x = 0; x < aWidth; ++x)
			{
				if ((aPixels[y * aWidth + x] >> 24) == 0)
					continue;
				aLeft = std::min(aLeft, x);
				aRight = std::max(aRight, x + 1);
				aTop = std::min(aTop, y);
				aBottom = std::max(aBottom, y + 1);
			}
		}
		if (aRight > aLeft && aBottom > aTop)
		{
			aSource = Rect(aLeft, aTop, aRight - aLeft, aBottom - aTop);
			if (aPreset.zombie != ZOMBIE_INVALID)
				aSource.mHeight = std::min(aSource.mHeight, aSource.mWidth);
		}
	}
	if (aSource.mWidth <= 0 || aSource.mHeight <= 0)
		return;

	const float aScale = std::min(static_cast<float>(theFrame.mWidth) / aSource.mWidth,
		static_cast<float>(theFrame.mHeight) / aSource.mHeight);
	const int aWidth = std::max(1, static_cast<int>(aSource.mWidth * aScale));
	const int aHeight = std::max(1, static_cast<int>(aSource.mHeight * aScale));
	const Rect aDest(theFrame.mX + (theFrame.mWidth - aWidth) / 2,
		theFrame.mY + (theFrame.mHeight - aHeight) / 2, aWidth, aHeight);
	g->DrawImage(anImage.get(), aDest, aSource);
}

void RelayLobbyDialog::DrawAvatarPicker(Graphics* g, const Rect& thePanel)
{
	PvzpDrawString(g, mApp->GetString("RELAY_LOBBY_PICK_AVATAR", "Choose an avatar"),
		thePanel.mX + 14, thePanel.mY + 23, FONT_DWARVENTODCRAFT15, Parchment, DS_ALIGN_LEFT);
	for (int i = 0; i < AvatarPresetCount; ++i)
	{
		const auto& aChoice = *mAvatarChoices[i];
		const Rect aTile(aChoice.mX, aChoice.mY, aChoice.mWidth, aChoice.mHeight);
		const bool isSelected = i == mSelectedAvatar;
		DrawRoomPanel(g, aTile, isSelected ? Color(75, 84, 43) : Color(51, 40, 31));
		if (aChoice.mIsOver || i == mFocusedAvatar)
		{
			g->SetColor(Gold);
			g->DrawRect(aTile.mX, aTile.mY, aTile.mWidth - 1, aTile.mHeight - 1);
		}
		DrawAvatar(g, Rect(aTile.mX + 10, aTile.mY + 6, aTile.mWidth - 20, 47), i);
		PvzpDrawString(g, aChoice.mLabel, aTile.mX + aTile.mWidth / 2, aTile.mY + 67,
			FONT_BRIANNETOD12, isSelected ? Moss : Parchment, DS_ALIGN_CENTER);
	}
}

void RelayLobbyDialog::DrawPlayerCard(Graphics* g, const Rect& theCard, const std::string& theHeading)
{
	DrawRoomPanel(g, theCard, Color(70, 66, 38));
	const Rect aPortrait(theCard.mX + 8, theCard.mY + 7, 49, 49);
	DrawRoomPanel(g, aPortrait, Color(52, 60, 34));
	DrawAvatar(g, Rect(aPortrait.mX + 4, aPortrait.mY + 4, aPortrait.mWidth - 8, aPortrait.mHeight - 8), mSelectedAvatar);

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

void RelayLobbyDialog::ButtonDepress(int theId)
{
	if (mAvatarPickerOpen && theId >= FirstAvatarChoiceId && theId < FirstAvatarChoiceId + AvatarPresetCount)
	{
		SelectAvatar(theId - FirstAvatarChoiceId);
		return;
	}
	switch (theId)
	{
	case RoomButtonId:
		SetRoomOpen(!mRoomOpen);
		break;
	case DirectButtonId:
		if (mDirectButton)
			mApp->ShowRelayDialog();
		break;
	case AvatarButtonId:
		SetAvatarPickerOpen(!mAvatarPickerOpen);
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
	if (theKey == KEYCODE_ESCAPE)
		ButtonDepress(Dialog::ID_NO);
	else if (theKey == KEYCODE_RETURN && !mRoomOpen)
		SetRoomOpen(true);
}

void RelayLobbyDialog::KeyDown(KeyCode theKey, bool theIsRepeat)
{
	if (!theIsRepeat || theKey == KEYCODE_LEFT || theKey == KEYCODE_RIGHT)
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
	mAvatarButton->SetLabel(theOpen ? mApp->GetString("RELAY_LOBBY_CANCEL_AVATAR", "Cancel")
		: mApp->GetString("RELAY_LOBBY_CHANGE_AVATAR", "Change Avatar"));
	for (const auto& aChoice : mAvatarChoices)
	{
		aChoice->mVisible = theOpen;
		aChoice->mMouseVisible = theOpen;
	}
	MarkDirty();
}

void RelayLobbyDialog::SelectAvatar(int theIndex)
{
	mSelectedAvatar = theIndex;
	if (!mAvatarSetting.empty())
		mApp->RegistryWriteInteger(mAvatarSetting, AvatarPresets[theIndex].id);
	SetAvatarPickerOpen(false);
}
