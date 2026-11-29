#include "RelayDialog.h"
#include "../LawnCommon.h"
#include "../System/RelayClient.h"
#include "../../LawnApp.h"
#include "../../PvzpLib/PvzpCommon.h"
#include "../../Resources.h"
#include "GameButton.h"
#include "widget/WidgetManager.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <charconv>
#include <format>
#include <utility>

namespace
{
constexpr int FieldHeight = 29;
constexpr int FieldSpacing = 47;
constexpr uint64_t ConnectTimeoutMs = 10000;
}

RelayDialog::RelayDialog(LawnApp* theApp)
	: LawnDialog(theApp, DIALOG_RELAY, true, theApp->GetString("RELAY_DIRECT_CONNECT", "Direct Connect"),
		"", "", Dialog::BUTTONS_OK_CANCEL)
{
	mLawnYesButton->SetLabel(mApp->GetString("RELAY_CONNECT", "Connect"));
	const std::array defaults{"127.0.0.1", "27015", "1"};
	for (int i = 0; i < FieldCount; ++i)
	{
		mFields[i] = CreateEditWidget(i, this, this);
		mFields[i]->mAutoCapFirstLetter = false;
		mFields[i]->mMaxChars = 32;
		mFields[i]->SetText(defaults[i], true);
	}
	CalcSize(280, 225);
}

RelayDialog::~RelayDialog() = default;

void RelayDialog::AddedToManager(WidgetManager* theManager)
{
	LawnDialog::AddedToManager(theManager);
	for (const auto& aField : mFields)
		AddWidget(aField.get());
}

void RelayDialog::RemovedFromManager(WidgetManager* theManager)
{
	for (const auto& aField : mFields)
		RemoveWidget(aField.get());
	LawnDialog::RemovedFromManager(theManager);
}

void RelayDialog::Resize(int theX, int theY, int theWidth, int theHeight)
{
	LawnDialog::Resize(theX, theY, theWidth, theHeight);
	const int aInputLeft = GetLeft() + 142;
	const int aInputWidth = GetLeft() + GetWidth() - aInputLeft - 12;
	for (int i = 0; i < FieldCount; ++i)
		mFields[i]->Resize(aInputLeft, GetTop() + i * FieldSpacing, aInputWidth, FieldHeight);
}

void RelayDialog::Draw(Graphics* g)
{
	LawnDialog::Draw(g);
	const std::array labels{
		mApp->GetString("RELAY_ADDRESS", "Server IPv4"),
		mApp->GetString("RELAY_PORT", "Port"),
		mApp->GetString("RELAY_SEAT", "Seat (1 to 3)"),
	};
	const Color aLabelColor(255, 235, 176);
	for (int i = 0; i < FieldCount; ++i)
	{
		const auto& aField = mFields[i];
		PvzpDrawString(g, labels[i], GetLeft() + 9, aField->mY + 20, FONT_DWARVENTODCRAFT15, aLabelColor, DS_ALIGN_LEFT);
		DrawEditBox(g, aField.get());
	}
	PvzpDrawString(g, mStatus, mWidth / 2, GetTop() + 3 * FieldSpacing + 14,
		FONT_DWARVENTODCRAFT15, mHasError ? Color(255, 175, 146) : aLabelColor, DS_ALIGN_CENTER);
}

void RelayDialog::Update()
{
	LawnDialog::Update();
	mLawnYesButton->SetDisabled(mConnection != nullptr);
	if (!mConnection)
		return;

	switch (mConnection->PollJoin())
	{
	case RelayClient::Status::WaitingForPlayer:
	{
		auto aConnection = std::move(mConnection);
		mApp->KillDialog(DIALOG_RELAY);
		mApp->StartRelayGame(std::move(aConnection));
		break;
	}
	case RelayClient::Status::Rejected:
		ShowError(mApp->GetString("RELAY_SEAT_REJECTED", "Seat unavailable. Try the other seat."), Seat);
		break;
	default:
		if (SDL_GetTicks() >= mConnectDeadline)
			ShowError(mApp->GetString("RELAY_TIMEOUT", "No reply. Check the server address and port."), Address);
		break;
	}
}

void RelayDialog::ButtonDepress(int theId)
{
	if (theId == Dialog::ID_YES)
		Join();
	else if (theId == Dialog::ID_NO)
		mApp->KillDialog(DIALOG_RELAY);
}

void RelayDialog::KeyDown(KeyCode theKey)
{
	if (theKey == KEYCODE_ESCAPE)
		ButtonDepress(Dialog::ID_NO);
	else if (theKey == KEYCODE_RETURN)
		Join();
	else if (theKey == KEYCODE_TAB && !mConnection)
	{
		auto aField = std::find_if(mFields.begin(), mFields.end(), [this](const auto& theField) {
			return mWidgetManager->mFocusWidget == theField.get();
		});
		const int aStep = mWidgetManager->mKeyDown[KEYCODE_SHIFT] ? FieldCount - 1 : 1;
		int anIndex = aField == mFields.end() ? 0 : (static_cast<int>(aField - mFields.begin()) + aStep) % FieldCount;
		mWidgetManager->SetFocus(mFields[anIndex].get());
	}
}

void RelayDialog::EditWidgetText(int, const std::string&)
{
	Join();
}

void RelayDialog::ShowError(std::string theText, Field theField)
{
	mConnection.reset();
	mStatus = std::move(theText);
	mHasError = true;
	mLawnYesButton->SetDisabled(false);
	for (const auto& aField : mFields)
		aField->mMouseVisible = true;
	mWidgetManager->SetFocus(mFields[theField].get());
	MarkDirty();
}

void RelayDialog::Join()
{
	if (mConnection)
		return;

	const auto& anAddress = mFields[Address]->mString;
	const auto& aPortText = mFields[Port]->mString;
	const auto& aSeat = mFields[Seat]->mString;
	uint16_t aPort = 0;
	const auto aPortEnd = aPortText.data() + aPortText.size();
	const auto aParsedPort = std::from_chars(aPortText.data(), aPortEnd, aPort);
	if (aParsedPort.ec != std::errc{} || aParsedPort.ptr != aPortEnd || aPort == 0)
	{
		ShowError(mApp->GetString("RELAY_PORT_INVALID", "Enter a port from 1 to 65535."), Port);
		return;
	}
	if (aSeat != "1" && aSeat != "2" && aSeat != "3")
	{
		ShowError(mApp->GetString("RELAY_SEAT_INVALID", "Seat must be between 1 and 3."), Seat);
		return;
	}
	mConnection = RelayClient::Create(std::format("{}:{}:{}", anAddress, aPort, aSeat), false);
	if (!mConnection)
	{
		ShowError(mApp->GetString("RELAY_ADDRESS_INVALID", "Enter a valid IPv4 address."), Address);
		return;
	}
	mStatus = mApp->GetString("RELAY_CONNECTING", "Connecting to server...");
	mHasError = false;
	mConnectDeadline = SDL_GetTicks() + ConnectTimeoutMs;
	mLawnYesButton->SetDisabled(true);
	mWidgetManager->SetFocus(this);
	for (const auto& aField : mFields)
		aField->mMouseVisible = false;
}
