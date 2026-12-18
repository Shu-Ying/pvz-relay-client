#ifdef PVZ_RELAY_ONLINE

#include "RelayCloudSaveDialog.h"
#include "GameButton.h"
#include "RelayDialog.h"
#include "RelayLobbyDialog.h"
#include "RelayServerDialog.h"
#include "../LawnCommon.h"
#include "../System/BattleHud.h"
#include "../System/PlayerInfo.h"
#include "../System/RelayClient.h"
#include "../System/RelayOnlinePermission.h"
#include "../../LawnApp.h"
#include "../../Resources.h"
#include "graphics/Font.h"
#include "graphics/Graphics.h"
#include "widget/WidgetManager.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <ctime>
#include <format>

namespace
{
constexpr int KeyFieldId = 1200;
constexpr int PasteKeyButtonId = 1201;
constexpr int VerifyKeyButtonId = 1202;
constexpr int UnbindKeyButtonId = 1203;
constexpr int SyncProfileButtonId = 1204;
constexpr int CodeFieldId = 1210;

constexpr Color Gold(244, 221, 158);
constexpr Color Parchment(254, 241, 199);
constexpr Color Moss(190, 224, 128);
constexpr Color ErrorColor(255, 175, 146);

std::string ReadClipboardTrimmed()
{
	char* raw = SDL_GetClipboardText();
	if (!raw)
		return {};
	std::string text = RelayCloudSave::TrimText(raw);
	SDL_free(raw);
	return text;
}

std::string FormatUpdatedDate(std::int64_t ts, const std::string& fallback)
{
	if (!fallback.empty())
		return fallback.size() >= 10 ? fallback.substr(0, 10) : fallback;
	if (ts <= 0)
		return {};
	const std::time_t t = static_cast<std::time_t>(ts);
	std::tm tmBuf{};
#ifdef _WIN32
	if (localtime_s(&tmBuf, &t) != 0)
		return {};
#else
	if (!localtime_r(&t, &tmBuf))
		return {};
#endif
	return std::format("{:04d}-{:02d}-{:02d}", tmBuf.tm_year + 1900, tmBuf.tm_mon + 1, tmBuf.tm_mday);
}

std::string FormatUpdatedDateTime(std::int64_t ts)
{
	if (ts <= 0)
		return {};
	const std::time_t t = static_cast<std::time_t>(ts);
	std::tm tmBuf{};
#ifdef _WIN32
	if (localtime_s(&tmBuf, &t) != 0)
		return {};
#else
	if (!localtime_r(&t, &tmBuf))
		return {};
#endif
	return std::format("{:04d}-{:02d}-{:02d} {:02d}:{:02d}",
		tmBuf.tm_year + 1900, tmBuf.tm_mon + 1, tmBuf.tm_mday, tmBuf.tm_hour, tmBuf.tm_min);
}

void DrawCompactPill(Graphics* g, const RelayCloudSaveLayout::Box& box, const std::string& label,
	bool active, bool hovered, bool enabled = true)
{
	if (box.Empty())
		return;
	const Color bg = !enabled ? Color(30, 24, 20, 140)
		: active ? Color(92, 68, 30, 235)
		: hovered ? Color(68, 52, 36, 230) : Color(36, 28, 22, 215);
	const Color border = !enabled ? Color(110, 95, 80, 90)
		: (active || hovered) ? BattleHud::COLOR_BOSS_TICK : Color(165, 140, 115, 120);
	const Color textCol = !enabled ? Color(145, 135, 125)
		: active ? Color::White : Parchment;
	BattleHud::DrawBeveledRect(g, box.x, box.y, box.w, box.h, 1, bg);
	BattleHud::DrawBeveledOutline(g, box.x, box.y, box.w, box.h, 1, border);
	Graphics textG(*g);
	textG.ClipRect(box.x + 3, box.y, std::max(1, box.w - 6), box.h);
	PvzpDrawString(&textG, label, box.x + box.w / 2, box.y + (box.h + FONT_BRIANNETOD12->GetAscent()) / 2 - 2,
		FONT_BRIANNETOD12, textCol, DS_ALIGN_CENTER);
}

void DrawClipped(Graphics* g, std::string_view text, _Font* font, const Color& color, int x, int baseline, int width)
{
	if (width <= 0 || text.empty())
		return;
	Graphics textG(*g);
	textG.ClipRect(x, baseline - font->GetAscent(), width, font->GetHeight());
	textG.SetFont(font);
	textG.SetColor(color);
	textG.DrawString(text, x, baseline);
}
} // namespace

// ======================== RelayCloudKeyDialog ========================

RelayCloudKeyDialog::RelayCloudKeyDialog(LawnApp* theApp, std::function<void()> theOnChanged,
	bool theProfileSyncEnabled)
	: LawnDialog(theApp, DIALOG_RELAY_CLOUD_SAVE, true,
		theApp->GetString("RELAY_CLOUD_KEY_TITLE", "Cloud Save Key"),
		"", theApp->GetString("RELAY_CLOUD_CLOSE", "Close"), Dialog::BUTTONS_FOOTER),
	  mProfileSyncEnabled(theProfileSyncEnabled),
	  mOnChanged(std::move(theOnChanged))
{
	mApp->ProfileSync().EnsureMetaLoaded();
	mSeenManualFeedbackSeq = mApp->ProfileSync().ManualFeedbackSeq();
	mKeyField = CreateEditWidget(KeyFieldId, this, this);
	mKeyField->mAutoCapFirstLetter = false;
	mKeyField->mMaxChars = 256;
	mPasteButton = MakeButton(PasteKeyButtonId, this, mApp->GetString("RELAY_CLOUD_PASTE", "Paste"));
	mVerifyButton = MakeButton(VerifyKeyButtonId, this, mApp->GetString("RELAY_CLOUD_VERIFY_BIND", "Verify & Bind"));
	mUnbindButton = MakeButton(UnbindKeyButtonId, this, mApp->GetString("RELAY_CLOUD_UNBIND", "Unbind"));
	if (mProfileSyncEnabled)
		mSyncNowButton = MakeButton(SyncProfileButtonId, this,
			mApp->GetString("RELAY_PROFILE_SYNC_NOW", "Sync Progress Now"));
	RefreshButtonStates();
	CalcSize(470 - mHeaderFont->StringWidth(mDialogHeader), mProfileSyncEnabled ? 282 : 220);
}

RelayCloudKeyDialog::~RelayCloudKeyDialog() = default;

void RelayCloudKeyDialog::AddedToManager(WidgetManager* theManager)
{
	LawnDialog::AddedToManager(theManager);
	AddWidget(mKeyField.get());
	AddWidget(mPasteButton.get());
	AddWidget(mVerifyButton.get());
	AddWidget(mUnbindButton.get());
	if (mSyncNowButton)
		AddWidget(mSyncNowButton.get());
}

void RelayCloudKeyDialog::RemovedFromManager(WidgetManager* theManager)
{
	if (mSyncNowButton)
		RemoveWidget(mSyncNowButton.get());
	RemoveWidget(mKeyField.get());
	RemoveWidget(mPasteButton.get());
	RemoveWidget(mVerifyButton.get());
	RemoveWidget(mUnbindButton.get());
	LawnDialog::RemovedFromManager(theManager);
}

RelayCloudSaveLayout::KeyDialogLayout RelayCloudKeyDialog::ComputeLayout()
{
	return RelayCloudSaveLayout::ComputeKeyDialogLayout(GetLeft(), GetTop(), GetWidth(),
		IMAGE_BUTTON_LEFT->mHeight, mProfileSyncEnabled);
}

void RelayCloudKeyDialog::Resize(int theX, int theY, int theWidth, int theHeight)
{
	LawnDialog::Resize(theX, theY, theWidth, theHeight);
	const auto layout = ComputeLayout();
	mKeyField->Resize(layout.keyField.x, layout.keyField.y, layout.keyField.w, layout.keyField.h);
	mPasteButton->Resize(layout.pasteButton.x, layout.pasteButton.y, layout.pasteButton.w, layout.pasteButton.h);
	mVerifyButton->Resize(layout.verifyButton.x, layout.verifyButton.y, layout.verifyButton.w, layout.verifyButton.h);
	mUnbindButton->Resize(layout.unbindButton.x, layout.unbindButton.y, layout.unbindButton.w, layout.unbindButton.h);
	if (mSyncNowButton)
		mSyncNowButton->Resize(layout.syncButton.x, layout.syncButton.y, layout.syncButton.w, layout.syncButton.h);
}

void RelayCloudKeyDialog::Draw(Graphics* g)
{
	{
		Graphics scrim(*g);
		scrim.SetColor(Color(0, 0, 0, 155));
		scrim.FillFullScreenRect();
	}
	LawnDialog::Draw(g);
	const auto layout = ComputeLayout();
	const int left = GetLeft() + 14;
	PvzpDrawString(g, mApp->GetString("RELAY_CLOUD_KEY_LABEL", "Exclusive Cloud Save Key"),
		left, GetTop() + 18, FONT_DWARVENTODCRAFT15, Gold, DS_ALIGN_LEFT);

	DrawEditBox(g, mKeyField.get());
	if (mWidgetManager && mWidgetManager->mFocusWidget == mKeyField.get())
		BattleHud::DrawBeveledOutline(g, mKeyField->mX - 2, mKeyField->mY - 2, mKeyField->mWidth + 4, mKeyField->mHeight + 4, 1, BattleHud::COLOR_BOSS_TICK);
	if (mKeyField->mString.empty())
	{
		Graphics phG(*g);
		phG.ClipRect(mKeyField->mX + 6, mKeyField->mY, mKeyField->mWidth - 12, mKeyField->mHeight);
		const std::string placeholder = RelayOnline::HasCloudSaveKey()
			? mApp->GetString("RELAY_CLOUD_KEY_BOUND_MASK", "************ (Bound - enter new key to replace)")
			: mApp->GetString("RELAY_CLOUD_KEY_PLACEHOLDER", "Paste or enter your cloud save key");
		PvzpDrawString(&phG, placeholder, mKeyField->mX + 8, mKeyField->mY + 20,
			FONT_BRIANNETOD12, Color(175, 165, 150, 200), DS_ALIGN_LEFT);
	}

	if (mProfileSyncEnabled && !layout.syncSection.Empty())
	{
		BattleHud::DrawBeveledRect(g, layout.syncSection.x, layout.syncSection.y, layout.syncSection.w, layout.syncSection.h, 2, Color(24, 18, 14, 190));
		BattleHud::DrawBeveledOutline(g, layout.syncSection.x, layout.syncSection.y, layout.syncSection.w, layout.syncSection.h, 2, Color(165, 140, 115, 95));
		const auto& sync = mApp->ProfileSync();
		std::string syncInfo;
		if (sync.LastSyncAt() > 0)
		{
			const std::string dt = FormatUpdatedDateTime(sync.LastSyncAt());
			if (sync.DeviceCount() > 0)
			{
				const int devs = sync.DeviceCount();
				const int maxDevs = sync.MaxDevices();
				syncInfo = std::vformat(
					mApp->GetString("RELAY_PROFILE_SYNC_LAST_WITH_DEVICES", "Last sync: {} · Devices {}/{}"),
					std::make_format_args(dt, devs, maxDevs));
			}
			else
			{
				syncInfo = std::vformat(
					mApp->GetString("RELAY_PROFILE_SYNC_LAST", "Last sync: {}"),
					std::make_format_args(dt));
			}
		}
		else
		{
			syncInfo = mApp->GetString("RELAY_PROFILE_SYNC_NEVER", "Not synced yet (Plant stars & custom minigames)");
		}
		Graphics infoG(*g);
		infoG.SetFont(FONT_BRIANNETOD12);
		infoG.SetColor(Parchment);
		infoG.DrawStringWordWrapped(syncInfo, layout.syncStatusRow.x, layout.syncStatusRow.y + 12,
			layout.syncStatusRow.w, 16, 0);
	}

	if (!mStatus.empty())
	{
		Graphics stG(*g);
		stG.SetFont(FONT_BRIANNETOD12);
		stG.SetColor(mStatusIsError ? ErrorColor : Moss);
		stG.DrawStringWordWrapped(mStatus, layout.statusRow.x, layout.statusRow.y + 12, layout.statusRow.w, 15, 0);
	}

	Graphics hintG(*g);
	hintG.SetFont(FONT_BRIANNETOD12);
	hintG.SetColor(Gold);
	hintG.DrawStringWordWrapped(
		mApp->GetString("RELAY_CLOUD_KEY_HINT", "Message the QQ group bot '/pvz 开通存档' to obtain your personal key."),
		layout.hintRow.x, layout.hintRow.y + 12, layout.hintRow.w, 15, 0);
}

void RelayCloudKeyDialog::Update()
{
	LawnDialog::Update();
	if (mProfileSyncEnabled)
	{
		const auto& sync = mApp->ProfileSync();
		if (sync.ManualFeedbackSeq() != mSeenManualFeedbackSeq)
		{
			mSeenManualFeedbackSeq = sync.ManualFeedbackSeq();
			mStatus = sync.LastManualMessage();
			mStatusIsError = sync.LastManualIsError();
			MarkDirty();
		}
		RefreshButtonStates();
	}
	if (mAuthQuery)
	{
		RelayCloudSave::AuthResult result;
		if (mAuthQuery->Poll(result))
		{
			mAuthQuery.reset();
			if (result.valid)
			{
				if (RelayOnline::SetCloudSaveKey(mPendingKey))
				{
					RelayOnline::SetCachedCloudAuth(result);
					mPendingKey.clear();
					mKeyField->SetText("", true);
					if (mOnChanged)
						mOnChanged();
					mApp->KillDialog(DIALOG_RELAY_CLOUD_SAVE);
					return;
				}
				mStatus = mApp->GetString("RELAY_CLOUD_SAVE_KEY_ERR", "Failed to save cloud key locally.");
				mStatusIsError = true;
			}
			else
			{
				const std::string code = result.error.empty() ? "CLOUD_SAVE_INVALID_KEY" : result.error;
				mStatus = RelayRoomError(*mApp, code);
				mStatusIsError = true;
			}
			mPendingKey.clear();
			RefreshButtonStates();
			MarkDirty();
		}
	}
}

void RelayCloudKeyDialog::ButtonDepress(int theId)
{
	switch (theId)
	{
	case Dialog::ID_FOOTER:
	case Dialog::ID_NO:
		mAuthQuery.reset();
		mApp->KillDialog(DIALOG_RELAY_CLOUD_SAVE);
		break;
	case PasteKeyButtonId:
		PasteFromClipboard();
		break;
	case VerifyKeyButtonId:
		StartVerifyAndBind();
		break;
	case UnbindKeyButtonId:
		UnbindKey();
		break;
	case SyncProfileButtonId:
		TriggerManualSync();
		break;
	}
}

void RelayCloudKeyDialog::KeyDown(KeyCode theKey)
{
	if (theKey == KEYCODE_ESCAPE)
		ButtonDepress(Dialog::ID_FOOTER);
	else if (theKey == KEYCODE_RETURN)
		StartVerifyAndBind();
}

void RelayCloudKeyDialog::EditWidgetText(int, const std::string&)
{
	StartVerifyAndBind();
}

void RelayCloudKeyDialog::PasteFromClipboard()
{
	const std::string clip = ReadClipboardTrimmed();
	if (clip.empty())
	{
		mStatus = mApp->GetString("RELAY_CLOUD_CLIPBOARD_EMPTY", "Clipboard is empty.");
		mStatusIsError = true;
		MarkDirty();
		return;
	}
	mKeyField->SetText(clip, true);
	mStatus.clear();
	MarkDirty();
}

void RelayCloudKeyDialog::StartVerifyAndBind()
{
	if (mAuthQuery)
		return;
	const std::string key = RelayCloudSave::TrimText(mKeyField->mString);
	if (key.empty())
	{
		mStatus = mApp->GetString("RELAY_CLOUD_KEY_REQUIRED", "Please enter or paste your cloud save key.");
		mStatusIsError = true;
		MarkDirty();
		return;
	}
	const auto server = RelayOnline::Selected();
	if (server.address.empty())
	{
		mStatus = RelayServerError(*mApp, "NO_SERVER");
		mStatusIsError = true;
		MarkDirty();
		return;
	}
	mPendingKey = key;
	mAuthQuery = std::make_unique<RelayOnline::CloudAuthQuery>(server, mPendingKey);
	mStatus = mApp->GetString("RELAY_CLOUD_VERIFYING", "Verifying...");
	mStatusIsError = false;
	RefreshButtonStates();
	MarkDirty();
}

void RelayCloudKeyDialog::UnbindKey()
{
	if (mAuthQuery)
		return;
	RelayOnline::SetCloudSaveKey("");
	RelayOnline::ClearCachedCloudAuth();
	mApp->ProfileSync().ResetOnUnbind();
	mKeyField->SetText("", true);
	mStatus = mApp->GetString("RELAY_CLOUD_UNBOUND_DONE", "Cloud save key has been unbound.");
	mStatusIsError = false;
	RefreshButtonStates();
	if (mOnChanged)
		mOnChanged();
	MarkDirty();
}

void RelayCloudKeyDialog::TriggerManualSync()
{
	if (!mProfileSyncEnabled || mAuthQuery)
		return;
	auto& sync = mApp->ProfileSync();
	if (sync.RequestSync(*mApp, RelayProfileSync::Trigger::Manual))
	{
		mStatus = mApp->GetString("RELAY_PROFILE_SYNC_IN_PROGRESS", "Syncing progress...");
		mStatusIsError = false;
		RefreshButtonStates();
		MarkDirty();
	}
}

void RelayCloudKeyDialog::RefreshButtonStates()
{
	const bool busy = mAuthQuery != nullptr;
	mPasteButton->SetDisabled(busy);
	mVerifyButton->SetDisabled(busy);
	mUnbindButton->SetDisabled(busy || !RelayOnline::HasCloudSaveKey());
	if (mSyncNowButton)
	{
		const auto& sync = mApp->ProfileSync();
		const bool syncing = sync.IsSyncing();
		const bool coolingDown = sync.ManualCooldownRemainingMs() > 0;
		const std::string label = syncing
			? mApp->GetString("RELAY_PROFILE_SYNC_SYNCING", "Syncing...")
			: mApp->GetString("RELAY_PROFILE_SYNC_NOW", "Sync Progress Now");
		if (mSyncNowButton->mLabel != label)
			mSyncNowButton->SetLabel(label);
		mSyncNowButton->SetDisabled(busy || !RelayOnline::HasCloudSaveKey() || syncing || coolingDown);
	}
}

// ======================== RelayCloudResumeDialog ========================

RelayCloudResumeDialog::RelayCloudResumeDialog(LawnApp* theApp)
	: LawnDialog(theApp, DIALOG_RELAY, true,
		theApp->GetString("RELAY_CLOUD_RESUME_TITLE", "Create from Cloud Save"),
		"", theApp->GetString("RELAY_LOBBY_BACK", "Back"), Dialog::BUTTONS_FOOTER)
{
	mCodeField = CreateEditWidget(CodeFieldId, this, this);
	mCodeField->mAutoCapFirstLetter = false;
	mCodeField->mMaxChars = 12;
	if (const auto& cached = RelayOnline::CachedCloudAuth(); cached && cached->valid)
	{
		mAuthResult = *cached;
		SelectDefaultTargetSlot();
	}
	StartAuthRefresh();
	CalcSize(560 - mHeaderFont->StringWidth(mDialogHeader), 336);
}

RelayCloudResumeDialog::~RelayCloudResumeDialog() = default;

void RelayCloudResumeDialog::AddedToManager(WidgetManager* theManager)
{
	LawnDialog::AddedToManager(theManager);
	AddWidget(mCodeField.get());
}

void RelayCloudResumeDialog::RemovedFromManager(WidgetManager* theManager)
{
	RemoveWidget(mCodeField.get());
	LawnDialog::RemovedFromManager(theManager);
}

void RelayCloudResumeDialog::Resize(int theX, int theY, int theWidth, int theHeight)
{
	LawnDialog::Resize(theX, theY, theWidth, theHeight);
	const auto layout = ComputeLayout();
	mCodeField->Resize(layout.codeField.x, layout.codeField.y, layout.codeField.w, layout.codeField.h);
}

RelayCloudSaveLayout::ResumeDialogLayout RelayCloudResumeDialog::ComputeLayout()
{
	const bool showSlots = mSaveFutureProgress && RelayOnline::HasCloudSaveKey();
	return RelayCloudSaveLayout::ComputeResumeDialogLayout(GetLeft(), GetTop(), GetWidth(), showSlots);
}

const RelayCloudSave::SlotInfo* RelayCloudResumeDialog::FindSlot(int theSlotIndex) const
{
	if (!mAuthResult)
		return nullptr;
	for (const auto& s : mAuthResult->slots)
		if (s.slotIndex == theSlotIndex)
			return &s;
	return nullptr;
}

void RelayCloudResumeDialog::SelectDefaultTargetSlot()
{
	for (int slot = 1; slot <= 3; ++slot)
	{
		if (!FindSlot(slot))
		{
			mSelectedTargetSlot = slot;
			return;
		}
	}
	mSelectedTargetSlot = 1;
}

void RelayCloudResumeDialog::StartAuthRefresh()
{
	mAuthError.clear();
	if (!RelayOnline::HasCloudSaveKey())
	{
		mAuthQuery.reset();
		mAuthResult.reset();
		return;
	}
	const auto server = RelayOnline::Selected();
	if (server.address.empty())
		return;
	mAuthQuery = std::make_unique<RelayOnline::CloudAuthQuery>(server, RelayOnline::CloudSaveKey());
}

void RelayCloudResumeDialog::OpenKeyDialog()
{
	auto* aLobby = static_cast<RelayLobbyDialog*>(mApp->GetDialog(DIALOG_RELAY_LOBBY));
	const bool profileSyncOn = aLobby && aLobby->IsOnlineProfileSyncEnabled();
	auto* dlg = new RelayCloudKeyDialog(mApp, [this, profileSyncOn]() {
		if (const auto& cached = RelayOnline::CachedCloudAuth(); cached && cached->valid)
		{
			mAuthResult = *cached;
			mAuthError.clear();
			SelectDefaultTargetSlot();
			if (profileSyncOn)
				mApp->ProfileSync().RequestSync(*mApp, RelayProfileSync::Trigger::AfterBind);
		}
		else
		{
			mAuthResult.reset();
			mSaveFutureProgress = false;
		}
		MarkDirty();
	}, profileSyncOn);
	mApp->CenterDialog(dlg, dlg->mWidth, dlg->mHeight);
	mApp->AddDialog(DIALOG_RELAY_CLOUD_SAVE, dlg);
	mWidgetManager->SetFocus(dlg);
}

void RelayCloudResumeDialog::Draw(Graphics* g)
{
	{
		Graphics scrim(*g);
		scrim.SetColor(Color(0, 0, 0, 150));
		scrim.FillFullScreenRect();
	}
	LawnDialog::Draw(g);
	const auto layout = ComputeLayout();
	const int mx = mWidgetManager ? mWidgetManager->mLastMouseX - mX : -1;
	const int my = mWidgetManager ? mWidgetManager->mLastMouseY - mY : -1;

	// ---- Top section: My Cloud Saves ----
	BattleHud::DrawBeveledRect(g, layout.topSection.x, layout.topSection.y, layout.topSection.w, layout.topSection.h, 2, Color(24, 18, 14, 195));
	BattleHud::DrawBeveledOutline(g, layout.topSection.x, layout.topSection.y, layout.topSection.w, layout.topSection.h, 2, Color(165, 140, 115, 95));
	PvzpDrawString(g, mApp->GetString("RELAY_CLOUD_MY_SAVES", "My Cloud Saves"),
		layout.topSection.x + 10, layout.topSection.y + 18, FONT_DWARVENTODCRAFT15, Gold, DS_ALIGN_LEFT);

	if (!RelayOnline::HasCloudSaveKey())
	{
		DrawClipped(g, mApp->GetString("RELAY_CLOUD_UNBOUND_HINT", "Bind your cloud save key to view and resume your saved runs."),
			FONT_BRIANNETOD12, Parchment, layout.topSection.x + 12, layout.topSection.y + 59,
			layout.bindKeyButton.x - layout.topSection.x - 18);
		DrawCompactPill(g, layout.bindKeyButton, mApp->GetString("RELAY_CLOUD_BIND_KEY", "Bind Key"),
			false, layout.bindKeyButton.Contains(mx, my), !mRegisteringRoom);
	}
	else if (mAuthQuery && !mAuthResult)
	{
		PvzpDrawString(g, mApp->GetString("RELAY_CLOUD_LOADING", "Loading cloud saves..."),
			layout.topSection.x + layout.topSection.w / 2, layout.topSection.y + 84,
			FONT_BRIANNETOD16, Gold, DS_ALIGN_CENTER);
	}
	else if (!mAuthError.empty() && !mAuthResult)
	{
		DrawClipped(g, mAuthError, FONT_BRIANNETOD12, ErrorColor,
			layout.topSection.x + 12, layout.topSection.y + 59,
			layout.bindKeyButton.x - layout.topSection.x - 18);
		DrawCompactPill(g, layout.bindKeyButton, mApp->GetString("RELAY_CLOUD_BIND_KEY", "Bind Key"),
			false, layout.bindKeyButton.Contains(mx, my), !mRegisteringRoom);
	}
	else
	{
		for (int i = 0; i < 3; ++i)
		{
			const int slotNum = i + 1;
			const auto& card = layout.slotCards[i];
			const auto& resumeBtn = layout.slotResumeButtons[i];
			const auto* slot = FindSlot(slotNum);
			const bool hovered = slot && card.Contains(mx, my);
			BattleHud::DrawBeveledRect(g, card.x, card.y, card.w, card.h, 1,
				hovered ? Color(64, 54, 34, 225) : Color(38, 29, 22, 205));
			BattleHud::DrawBeveledOutline(g, card.x, card.y, card.w, card.h, 1,
				hovered ? BattleHud::COLOR_BOSS_TICK : Color(145, 120, 95, 95));

			if (!slot)
			{
				const std::string emptyText = std::vformat(
					mApp->GetString("RELAY_CLOUD_SLOT_EMPTY", "Slot {}: Empty"),
					std::make_format_args(slotNum));
				DrawClipped(g, emptyText, FONT_BRIANNETOD12, Color(160, 150, 140),
					card.x + 10, card.y + 23, card.w - 20);
			}
			else
			{
				const std::string diffName = RelayDifficultyName(*mApp, slot->summary.difficulty);
				const std::string dateStr = FormatUpdatedDate(slot->updatedAt, slot->updatedAtText);
				const std::string line1 = std::vformat(
					mApp->GetString("RELAY_CLOUD_SLOT_LINE1", "Slot {}: {}  Stage {}/{}  ({}P)"),
					std::make_format_args(slotNum, diffName, slot->summary.stageIndex, slot->summary.totalStages, slot->summary.seatCount));
				const std::string line2 = std::vformat(
					mApp->GetString("RELAY_CLOUD_SLOT_LINE2", "Mowers {}/{}  |  {}  |  Code: {}"),
					std::make_format_args(slot->summary.mowersRemaining, slot->summary.mowersTotal, dateStr, slot->saveCode));
				const int textW = resumeBtn.x - card.x - 14;
				DrawClipped(g, line1, FONT_BRIANNETOD12, Parchment, card.x + 8, card.y + 15, textW);
				DrawClipped(g, line2, FONT_BRIANNETOD12, Gold, card.x + 8, card.y + 31, textW);
				DrawCompactPill(g, resumeBtn, mApp->GetString("RELAY_CLOUD_RESUME_BTN", "Resume"),
					hovered, resumeBtn.Contains(mx, my), !mRegisteringRoom);
			}
		}
	}

	// ---- Bottom section: Resume by Save Code ----
	BattleHud::DrawBeveledRect(g, layout.bottomSection.x, layout.bottomSection.y, layout.bottomSection.w, layout.bottomSection.h, 2, Color(24, 18, 14, 195));
	BattleHud::DrawBeveledOutline(g, layout.bottomSection.x, layout.bottomSection.y, layout.bottomSection.w, layout.bottomSection.h, 2, Color(165, 140, 115, 95));
	PvzpDrawString(g, mApp->GetString("RELAY_CLOUD_BY_CODE", "Resume by Save Code (Teammate's Save)"),
		layout.bottomSection.x + 10, layout.bottomSection.y + 18, FONT_DWARVENTODCRAFT15, Gold, DS_ALIGN_LEFT);

	DrawEditBox(g, mCodeField.get());
	if (mWidgetManager && mWidgetManager->mFocusWidget == mCodeField.get())
		BattleHud::DrawBeveledOutline(g, mCodeField->mX - 2, mCodeField->mY - 2, mCodeField->mWidth + 4, mCodeField->mHeight + 4, 1, BattleHud::COLOR_BOSS_TICK);
	if (mCodeField->mString.empty())
	{
		Graphics phG(*g);
		phG.ClipRect(mCodeField->mX + 6, mCodeField->mY, mCodeField->mWidth - 12, mCodeField->mHeight);
		PvzpDrawString(&phG, mApp->GetString("RELAY_CLOUD_CODE_PLACEHOLDER", "XXXX-XXXX"),
			mCodeField->mX + 8, mCodeField->mY + 20, FONT_BRIANNETOD12, Color(165, 155, 140, 190), DS_ALIGN_LEFT);
	}

	DrawCompactPill(g, layout.pasteCodeButton, mApp->GetString("RELAY_CLOUD_PASTE", "Paste"),
		false, layout.pasteCodeButton.Contains(mx, my), !mRegisteringRoom);
	DrawCompactPill(g, layout.loadCreateButton, mApp->GetString("RELAY_CLOUD_LOAD_CREATE", "Load & Create"),
		false, layout.loadCreateButton.Contains(mx, my), !mRegisteringRoom);

	// Checkbox: Save future progress to my slot
	{
		const auto& tog = layout.saveProgressToggle;
		const Rect boxRect(tog.x, tog.y + 3, 16, 16);
		BattleHud::DrawBeveledRect(g, boxRect.mX, boxRect.mY, boxRect.mWidth, boxRect.mHeight, 1,
			mSaveFutureProgress ? Color(78, 112, 42, 235) : Color(36, 28, 22, 215));
		BattleHud::DrawBeveledOutline(g, boxRect.mX, boxRect.mY, boxRect.mWidth, boxRect.mHeight, 1,
			tog.Contains(mx, my) ? BattleHud::COLOR_BOSS_TICK : Color(165, 140, 115, 130));
		if (mSaveFutureProgress)
			PvzpDrawString(g, "v", boxRect.mX + 8, boxRect.mY + 13, FONT_BRIANNETOD12, Color::White, DS_ALIGN_CENTER);
		DrawClipped(g, mApp->GetString("RELAY_CLOUD_SAVE_FUTURE", "Save future progress to my cloud slot"),
			FONT_BRIANNETOD12, Parchment, boxRect.mX + 22, tog.y + 16, tog.w - 24);
	}

	if (mSaveFutureProgress && RelayOnline::HasCloudSaveKey())
	{
		for (int i = 0; i < 3; ++i)
		{
			const int slotNum = i + 1;
			const auto& pill = layout.targetSlotPills[i];
			const auto* existing = FindSlot(slotNum);
			std::string label;
			if (!existing)
				label = std::vformat(mApp->GetString("RELAY_CLOUD_SLOT_EMPTY", "Slot {}: Empty"), std::make_format_args(slotNum));
			else
			{
				const std::string diff = RelayDifficultyName(*mApp, existing->summary.difficulty);
				label = std::vformat(mApp->GetString("RELAY_CLOUD_SLOT_SHORT_OCCUPIED", "Slot {}: {} {}/{}"),
					std::make_format_args(slotNum, diff, existing->summary.stageIndex, existing->summary.totalStages));
			}
			DrawCompactPill(g, pill, label, mSelectedTargetSlot == slotNum, pill.Contains(mx, my), !mRegisteringRoom);
		}
	}

	if (!mStatus.empty())
		DrawClipped(g, mStatus, FONT_BRIANNETOD12, mStatusIsError ? ErrorColor : Gold,
			layout.statusArea.x + 4, layout.statusArea.y + 15, layout.statusArea.w - 8);
}

void RelayCloudResumeDialog::Update()
{
	LawnDialog::Update();
	if (mAuthQuery)
	{
		RelayCloudSave::AuthResult res;
		if (mAuthQuery->Poll(res))
		{
			mAuthQuery.reset();
			if (res.valid)
			{
				mAuthResult = res;
				mAuthError.clear();
				RelayOnline::SetCachedCloudAuth(res);
				SelectDefaultTargetSlot();
			}
			else
			{
				mAuthResult.reset();
				mAuthError = RelayRoomError(*mApp, res.error.empty() ? "CLOUD_SAVE_INVALID_KEY" : res.error);
			}
			MarkDirty();
		}
	}
}

void RelayCloudResumeDialog::ButtonDepress(int theId)
{
	if (theId == Dialog::ID_FOOTER || theId == Dialog::ID_NO)
	{
		if (mRegisteringRoom && mApp->mRelay)
		{
			if (auto* aLobby = static_cast<RelayLobbyDialog*>(mApp->GetDialog(DIALOG_RELAY_LOBBY)))
				aLobby->CancelRoomConnection();
			else
				mApp->LeaveRelayRoom();
		}
		mApp->KillDialog(DIALOG_RELAY);
	}
}

void RelayCloudResumeDialog::MouseDown(int x, int y, int theClickCount)
{
	LawnDialog::MouseDown(x, y, theClickCount);
	if (mRegisteringRoom)
		return;
	const auto layout = ComputeLayout();

	if ((!RelayOnline::HasCloudSaveKey() || (!mAuthError.empty() && !mAuthResult)) &&
		layout.bindKeyButton.Contains(x, y))
	{
		OpenKeyDialog();
		return;
	}

	if (RelayOnline::HasCloudSaveKey() && mAuthResult)
	{
		for (int i = 0; i < 3; ++i)
		{
			const auto* slot = FindSlot(i + 1);
			if (slot && (layout.slotResumeButtons[i].Contains(x, y) || layout.slotCards[i].Contains(x, y)))
			{
				SubmitResume(slot->saveCode, true, static_cast<std::uint8_t>(slot->slotIndex));
				return;
			}
		}
	}

	if (layout.pasteCodeButton.Contains(x, y))
	{
		const std::string clip = RelayCloudSave::NormalizeSaveCode(ReadClipboardTrimmed());
		if (clip.empty())
		{
			mStatus = mApp->GetString("RELAY_CLOUD_CLIPBOARD_EMPTY", "Clipboard is empty.");
			mStatusIsError = true;
		}
		else
		{
			mCodeField->SetText(clip, true);
			mStatus.clear();
		}
		MarkDirty();
		return;
	}

	if (layout.saveProgressToggle.Contains(x, y))
	{
		if (!mSaveFutureProgress && !RelayOnline::HasCloudSaveKey())
		{
			OpenKeyDialog();
			return;
		}
		mSaveFutureProgress = !mSaveFutureProgress;
		if (mSaveFutureProgress)
			SelectDefaultTargetSlot();
		MarkDirty();
		return;
	}

	if (mSaveFutureProgress && RelayOnline::HasCloudSaveKey())
	{
		for (int i = 0; i < 3; ++i)
		{
			if (layout.targetSlotPills[i].Contains(x, y))
			{
				mSelectedTargetSlot = i + 1;
				MarkDirty();
				return;
			}
		}
	}

	if (layout.loadCreateButton.Contains(x, y))
	{
		const std::string code = RelayCloudSave::NormalizeSaveCode(mCodeField->mString);
		if (code.empty())
		{
			mStatus = mApp->GetString("RELAY_CLOUD_CODE_REQUIRED", "Please enter an 8-character save code.");
			mStatusIsError = true;
			MarkDirty();
			return;
		}
		SubmitResume(code, mSaveFutureProgress && RelayOnline::HasCloudSaveKey(),
			static_cast<std::uint8_t>(mSelectedTargetSlot));
	}
}

void RelayCloudResumeDialog::KeyDown(KeyCode theKey)
{
	if (theKey == KEYCODE_ESCAPE)
		ButtonDepress(Dialog::ID_FOOTER);
	else if (theKey == KEYCODE_RETURN)
	{
		const std::string code = RelayCloudSave::NormalizeSaveCode(mCodeField->mString);
		if (!code.empty())
			SubmitResume(code, mSaveFutureProgress && RelayOnline::HasCloudSaveKey(),
				static_cast<std::uint8_t>(mSelectedTargetSlot));
	}
}

void RelayCloudResumeDialog::EditWidgetText(int, const std::string&)
{
	const std::string code = RelayCloudSave::NormalizeSaveCode(mCodeField->mString);
	if (!code.empty())
		SubmitResume(code, mSaveFutureProgress && RelayOnline::HasCloudSaveKey(),
			static_cast<std::uint8_t>(mSelectedTargetSlot));
}

void RelayCloudResumeDialog::RegistrationFailed(std::string theError)
{
	mRegisteringRoom = false;
	mStatus = std::move(theError);
	mStatusIsError = true;
	MarkDirty();
}

void RelayCloudResumeDialog::SubmitResume(std::string_view theSaveCode, bool theWriteToOwnSlot, std::uint8_t theSlotIndex)
{
	if (mRegisteringRoom || mApp->mRelay)
		return;
	const auto server = RelayOnline::Selected();
	if (server.address.empty())
	{
		RegistrationFailed(RelayServerError(*mApp, "NO_SERVER"));
		return;
	}
	auto* aLobby = static_cast<RelayLobbyDialog*>(mApp->GetDialog(DIALOG_RELAY_LOBBY));
	if (aLobby)
	{
		const auto anError = aLobby->OnlineConnectionError(server.address);
		if (!anError.empty())
		{
			RegistrationFailed(RelayServerError(*mApp, anError));
			return;
		}
	}
	const auto aPermission = RelayOnline::EnsureLocalPermission(server, true);
	if (aPermission != RelayOnline::LocalPermission::Granted)
	{
		RegistrationFailed(RelayServerError(*mApp, RelayOnline::LocalPermissionStatus(aPermission)));
		return;
	}

	RelayClient::RoomSettings aSettings;
	aSettings.capacity = 4;
	aSettings.difficulty = 1;
	aSettings.name = "";
	aSettings.password = "";

	RelayCloudSave::CreateOptions aCloud;
	aCloud.clientUid = RelayOnline::CloudClientUid();
	aCloud.resumeCode = RelayCloudSave::NormalizeSaveCode(theSaveCode);
	if (theWriteToOwnSlot && RelayOnline::HasCloudSaveKey() && theSlotIndex >= 1 && theSlotIndex <= 3)
	{
		aCloud.cloudSaveKey = RelayOnline::CloudSaveKey();
		aCloud.cloudSaveSlot = theSlotIndex;
	}

	const std::string aNickname = mApp->mPlayerInfo ? mApp->mPlayerInfo->mName : "";
	const int anAvatar = aLobby ? aLobby->GetSelectedAvatar() : RelayPlayerAvatarIndex(*mApp);
	auto aConnection = RelayClient::CreateOnline(aSettings, RelayClient::LocalIdentity(), anAvatar, aNickname, aCloud);
	if (!aConnection)
	{
		RegistrationFailed(RelayRoomError(*mApp, "CONNECT"));
		return;
	}
	mApp->mRelayLobbyNotice.clear();
	mApp->mRelay = std::move(aConnection);
	if (aLobby)
		aLobby->BeginRoomConnection(false);
	mRegisteringRoom = true;
	mStatus = mApp->GetString("RELAY_CONNECTING", "Connecting to server...");
	mStatusIsError = false;
	MarkDirty();
}

#endif
