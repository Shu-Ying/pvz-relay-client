#include "ShortcutDialog.h"
#include "GameButton.h"
#include "../../Resources.h"
#include "../../PvzpLib/PvzpStringFile.h"
#include "widget/WidgetManager.h"
#include <format>

namespace
{
constexpr int ActionsPerColumn = 7;
constexpr int RowTop = 128;
constexpr int RowHeight = 44;
constexpr int KeyWidth = 114;
constexpr int PrimaryX = 112;
constexpr int AlternateX = 232;
}

ShortcutDialog::ShortcutDialog(LawnApp* theApp)
	: LawnDialog(theApp, DIALOG_CLIENT_SHORTCUTS, true, theApp->GetString("SHORTCUTS_TITLE", "Keyboard Shortcuts"),
		"", "", Dialog::BUTTONS_NONE), mDraft(theApp->mClientSettings)
{
	for (int i = 0; i < BindingCount; ++i)
		mButtons[i] = MakeButton(i, this, "");
	mButtons[Clear] = MakeButton(Clear, this, mApp->GetString("SHORTCUTS_CLEAR", "Clear Key"));
	mButtons[Defaults] = MakeButton(Defaults, this, mApp->GetString("SHORTCUTS_DEFAULTS", "Reset Defaults"));
	mButtons[Cancel] = MakeButton(Cancel, this, mApp->GetString("BUTTON_CANCEL", "Cancel"));
	mButtons[Save] = MakeButton(Save, this, mApp->GetString("SHORTCUTS_SAVE", "Save"));
	RefreshButtons();
}

ShortcutDialog::~ShortcutDialog() = default;

void ShortcutDialog::AddedToManager(WidgetManager* theManager)
{
	LawnDialog::AddedToManager(theManager);
	for (auto& aButton : mButtons)
		AddWidget(aButton.get());
}

void ShortcutDialog::RemovedFromManager(WidgetManager* theManager)
{
	for (auto& aButton : mButtons)
		RemoveWidget(aButton.get());
	LawnDialog::RemovedFromManager(theManager);
}

void ShortcutDialog::Resize(int theX, int theY, int theWidth, int theHeight)
{
	LawnDialog::Resize(theX, theY, theWidth, theHeight);
	for (int i = 0; i < ClientSettings::NUM_SHORTCUTS; ++i)
	{
		const int anX = 24 + (i / ActionsPerColumn) * ((mWidth - 48) / 2);
		const int aY = RowTop + (i % ActionsPerColumn) * RowHeight;
		for (int col = 0; col < 2; ++col)
			mButtons[i * 2 + col]->Resize(anX + (col == 0 ? PrimaryX : AlternateX), aY, KeyWidth, 43);
	}
	const int aButtonWidth = (mWidth - 92) / 4;
	for (int i = Clear; i < ButtonCount; ++i)
		mButtons[i]->Resize(28 + (i - Clear) * (aButtonWidth + 12), mHeight - 78, aButtonWidth, 46);
}

std::string ShortcutDialog::ActionName(int theIndex) const
{
	if (theIndex < ClientSettings::NUM_SEED_SLOT_SHORTCUTS)
	{
		const int aSlot = theIndex + 1;
		return std::vformat(mApp->GetString("SHORTCUTS_SLOT", "Slot {}"), std::make_format_args(aSlot));
	}
	if (theIndex == ClientSettings::NUM_SEED_SLOT_SHORTCUTS)
		return mApp->GetString("SHORTCUTS_SHOVEL", "Shovel");
	if (theIndex == ClientSettings::NUM_SEED_SLOT_SHORTCUTS + 1)
		return mApp->GetString("SHORTCUTS_HEALTH", "Health Bars");
	if (theIndex == ClientSettings::SHORTCUT_SPECTATOR_RETURN)
		return mApp->GetString("SHORTCUTS_RETURN_LAWN", "Return");
	return mApp->GetString("SHORTCUTS_SUPER_GLOVE", "Super Glove");
}

void ShortcutDialog::Draw(Graphics* g)
{
	LawnDialog::Draw(g);
	const Color aText(255, 239, 199);
	const auto aPrimary = mApp->GetString("SHORTCUTS_PRIMARY", "Primary");
	const auto anAlternate = mApp->GetString("SHORTCUTS_ALTERNATE", "Alternate");
	for (int i = 0; i < ClientSettings::NUM_SHORTCUTS; ++i)
	{
		const int anX = 24 + (i / ActionsPerColumn) * ((mWidth - 48) / 2);
		const int aY = RowTop + (i % ActionsPerColumn) * RowHeight;
		if (i % ActionsPerColumn == 0)
		{
			PvzpDrawString(g, aPrimary, anX + PrimaryX + KeyWidth / 2, RowTop - 8, FONT_BRIANNETOD16, aText, DS_ALIGN_CENTER);
			PvzpDrawString(g, anAlternate, anX + AlternateX + KeyWidth / 2, RowTop - 8, FONT_BRIANNETOD16, aText, DS_ALIGN_CENTER);
		}
		g->SetColor(Color(42, 38, 32, 224));
		g->FillRect(anX, aY + 5, 108, 32);
		PvzpDrawString(g, ActionName(i), anX + 54, aY + 26, FONT_BRIANNETOD16, aText, DS_ALIGN_CENTER);
	}
	const auto aHint = mCapture >= 0 ? mApp->GetString("SHORTCUTS_CAPTURE", "Press a key, or Esc to stop editing this key.") :
		mApp->GetString("SHORTCUTS_HINT", "Choose a key to edit. Changes apply when you save.");
	PvzpDrawString(g, mError.empty() ? aHint : mError, mWidth / 2, mHeight - 101, FONT_BRIANNETOD16,
		mError.empty() ? aText : Color(255, 170, 137), DS_ALIGN_CENTER);
}

bool ShortcutDialog::ValidateKey(int theCell, KeyCode theKey)
{
	if (theKey == KEYCODE_UNKNOWN)
		return true;
	const auto aName = ActionName(theCell / 2);
	if (!ClientSettings::CanBindShortcutKey(theKey, theCell / 2 == ClientSettings::SHORTCUT_SPECTATOR_RETURN))
	{
		mError = std::vformat(mApp->GetString("SHORTCUTS_RESERVED", "{} uses a reserved or unsupported key."),
			std::make_format_args(aName));
		return false;
	}
	for (int i = 0; i < BindingCount; ++i)
	{
		if (i == theCell || mDraft.ShortcutBinding(i / 2)[i % 2] != theKey)
			continue;
		const auto anOther = ActionName(i / 2);
		mError = std::vformat(mApp->GetString("SHORTCUTS_DUPLICATE", "{} and {} cannot share a key."),
			std::make_format_args(aName, anOther));
		return false;
	}
	return true;
}

void ShortcutDialog::RefreshButtons()
{
	for (int i = 0; i < BindingCount; ++i)
	{
		const auto aKey = mDraft.ShortcutBinding(i / 2)[i % 2];
		mButtons[i]->mInverted = i == mCapture;
		if (i == mCapture)
			mButtons[i]->SetLabel(mApp->GetString("SHORTCUTS_LISTENING", "Press Key"));
		else if (aKey == KEYCODE_UNKNOWN)
			mButtons[i]->SetLabel(mApp->GetString("SHORTCUTS_UNBOUND", "Unbound"));
		else
		{
			const auto aLabel = mApp->GetClientShortcutLabel({aKey, KEYCODE_UNKNOWN});
			mButtons[i]->SetLabel(aLabel.empty() ? GetKeyNameFromCode(aKey) : aLabel);
		}
	}
	mButtons[Clear]->SetDisabled(mCapture < 0);
	MarkDirty();
}

void ShortcutDialog::Close()
{
	LawnApp* anApp = mApp;
	anApp->KillDialog(DIALOG_CLIENT_SHORTCUTS);
	if (auto* aParent = anApp->GetDialog(DIALOG_NEWOPTIONS))
		anApp->mWidgetManager->SetFocus(aParent);
}

void ShortcutDialog::KeyDown(KeyCode theKey, bool theIsRepeat)
{
	if (theIsRepeat)
		return;
	if (theKey == KEYCODE_ESCAPE)
	{
		if (mCapture < 0)
		{
			Close();
			return;
		}
		mCapture = -1;
		mError.clear();
		RefreshButtons();
	}
	else if (mCapture >= 0)
	{
		const auto& aPressed = mWidgetManager->mKeyDown;
		if (aPressed[KEYCODE_SHIFT] || aPressed[KEYCODE_CONTROL] || aPressed[KEYCODE_MENU])
			mError = mApp->GetString("SHORTCUTS_SINGLE_KEY", "Press one key without Ctrl, Alt, or Shift.");
		else if (theKey != KEYCODE_UNKNOWN && ValidateKey(mCapture, theKey))
		{
			mDraft.ShortcutBinding(mCapture / 2)[mCapture % 2] = theKey;
			mCapture = -1;
			mError.clear();
		}
		RefreshButtons();
	}
}

void ShortcutDialog::ButtonDepress(int theId)
{
	mError.clear();
	if (theId < BindingCount)
	{
		mCapture = theId;
		mWidgetManager->SetFocus(this);
	}
	else if (theId == Clear && mCapture >= 0)
	{
		mDraft.ShortcutBinding(mCapture / 2)[mCapture % 2] = KEYCODE_UNKNOWN;
		mCapture = -1;
	}
	else if (theId == Defaults)
	{
		mDraft = ClientSettings{};
		mCapture = -1;
	}
	else if (theId == Cancel)
	{
		Close();
		return;
	}
	else if (theId == Save)
	{
		for (int i = 0; i < BindingCount; ++i)
		{
			if (!ValidateKey(i, mDraft.ShortcutBinding(i / 2)[i % 2]))
			{
				mCapture = i;
				RefreshButtons();
				return;
			}
		}
		if (mDraft.SaveShortcuts())
		{
			for (int i = 0; i < ClientSettings::NUM_SHORTCUTS; ++i)
				mApp->mClientSettings.ShortcutBinding(i) = mDraft.ShortcutBinding(i);
			Close();
			return;
		}
		mError = mApp->GetString("SHORTCUTS_SAVE_ERROR", "Could not save shortcuts. Check write access to the save folder.");
	}
	RefreshButtons();
}
