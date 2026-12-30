#ifdef PVZ_RELAY_ONLINE

#include "RelayCloudSaveDialog.h"
#include "RelaySlateUi.h"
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
	if (mApp)
	{
		if (auto* parentDlg = mApp->GetDialog(DIALOG_RELAY))
		{
			parentDlg->SetVisible(true);
			if (mApp->mWidgetManager)
				mApp->mWidgetManager->SetFocus(parentDlg);
		}
	}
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
					mApp->OnUseQqAvatarSettingChanged();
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
	mApp->EvictSelfQqAvatarCache();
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

// ======================== RelayCloudResumeDialog (Cloud Save Center) ========================

RelayCloudResumeDialog::RelayCloudResumeDialog(LawnApp* theApp)
	: LawnDialog(theApp, DIALOG_RELAY, true,
		theApp->GetString("RELAY_CLOUD_CENTER_TITLE", "Cloud Save Center"),
		"", theApp->GetString("RELAY_LOBBY_BACK", "Back"), Dialog::BUTTONS_FOOTER)
{
	RelayOnline::EnsureCloudSettingsLoaded();
	mApp->ProfileSync().EnsureMetaLoaded();
	mSeenManualFeedbackSeq = mApp->ProfileSync().ManualFeedbackSeq();

	if (RelayOnline::Selected().address.empty())
	{
		if (!RelayOnline::OfficialServers().empty())
			RelayOnline::Select(RelayOnline::OfficialServers().front());
		else if (!RelayOnline::DirectoryPending())
			RelayOnline::RefreshDirectory();
	}
	mSeenDirectoryVersion = RelayOnline::DirectoryVersion();

	mCodeField = CreateEditWidget(CodeFieldId, this, this);
	mCodeField->mAutoCapFirstLetter = false;
	mCodeField->mMaxChars = 12;
	RelaySlateUi::StyleEditWidget(mCodeField.get());
	mLawnYesButton->mBtnNoDraw = true;

	if (RelayOnline::HasCloudSaveKey() && RelayOnline::IsCloudSaveKeyInvalid())
	{
		mAuthResult.reset();
		mAuthError = RelayRoomError(*mApp, RelayOnline::CloudSaveKeyInvalidError());
	}
	else if (const auto& cached = RelayOnline::CachedCloudAuth(); cached && cached->valid)
	{
		mAuthResult = *cached;
	}
	StartAuthRefresh();
	EnableAutoViewportScale(true);
	RecalcDialogSize();
}

RelayCloudResumeDialog::~RelayCloudResumeDialog() = default;

bool RelayCloudResumeDialog::IsKeyInvalid() const
{
	return RelayOnline::HasCloudSaveKey() && RelayOnline::IsCloudSaveKeyInvalid();
}

bool RelayCloudResumeDialog::ShowSlotCards() const
{
	return RelayOnline::HasCloudSaveKey() && !IsKeyInvalid();
}

void RelayCloudResumeDialog::AddedToManager(WidgetManager* theManager)
{
	LawnDialog::AddedToManager(theManager);
	AddWidget(mCodeField.get());
}

void RelayCloudResumeDialog::RemovedFromManager(WidgetManager* theManager)
{
	RemoveWidget(mCodeField.get());
	LawnDialog::RemovedFromManager(theManager);
	if (mApp)
	{
		if (auto* lobby = mApp->GetDialog(DIALOG_RELAY_LOBBY))
		{
			lobby->SetVisible(true);
			if (mApp->mWidgetManager)
				mApp->mWidgetManager->SetFocus(lobby);
		}
	}
}

void RelayCloudResumeDialog::RecalcDialogSize()
{
	constexpr int contentW = 564;
	// Permanently reserve the status row so status text changes never resize or jump the dialog.
	const auto layout = RelayCloudSaveLayout::ComputeResumeDialogLayout(
		0, 0, contentW, ShowSlotCards(), true, 1.0f);
	const int extraW = std::max(0, contentW - mHeaderFont->StringWidth(mDialogHeader));
	CalcSize(extraW, layout.totalHeight);
	CenterInSafeViewport();
}

void RelayCloudResumeDialog::Resize(int theX, int theY, int theWidth, int theHeight)
{
	LawnDialog::Resize(theX, theY, theWidth, theHeight);
	if (std::abs(mUiScale - mAppliedEditScale) > 0.001f)
	{
		mAppliedEditScale = mUiScale;
		RelaySlateUi::StyleEditWidget(mCodeField.get(), mUiScale);
	}
	const auto layout = ComputeLayout();
	RelaySlateUi::PositionEditWidget(mCodeField.get(), layout.codeField, mUiScale);
	if (mLawnYesButton)
	{
		const int aCapW = IMAGE_BUTTON_LEFT->mWidth + IMAGE_BUTTON_RIGHT->mWidth;
		const int aMidW = std::max(1, IMAGE_BUTTON_MIDDLE->mWidth);
		const int aTargetW = std::min(RelaySlateUi::ScalePx(210, mUiScale), std::max(RelaySlateUi::ScalePx(160, mUiScale), GetWidth() - RelaySlateUi::ScalePx(40, mUiScale)));
		const int btnW = (mUiScale < 0.999f)
			? std::clamp(aTargetW, RelaySlateUi::ScalePx(180, mUiScale), RelaySlateUi::ScalePx(220, mUiScale))
			: std::clamp(aCapW + std::max(0, (aTargetW - aCapW) / aMidW) * aMidW, 180, 220);
		mLawnYesButton->Resize(GetLeft() + (GetWidth() - btnW) / 2, mLawnYesButton->mY, btnW, mLawnYesButton->mHeight);
	}
}

RelayCloudSaveLayout::ResumeDialogLayout RelayCloudResumeDialog::ComputeLayout()
{
	return RelayCloudSaveLayout::ComputeResumeDialogLayout(
		GetLeft(), GetTop() - RelaySlateUi::ScalePx(18, mUiScale), GetWidth(), ShowSlotCards(), true, mUiScale);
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

int RelayCloudResumeDialog::FindFirstEmptySlot() const
{
	if (!ShowSlotCards() || !mAuthResult)
		return 0;
	for (int slot = 1; slot <= 3; ++slot)
		if (!FindSlot(slot))
			return slot;
	return 0;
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
	auto* dlg = new RelayCloudKeyDialog(mApp, [this]() {
		mSyncFeedback.clear();
		mSyncFeedbackIsError = false;
		if (const auto& cached = RelayOnline::CachedCloudAuth(); cached && cached->valid)
		{
			mAuthResult = *cached;
			mAuthError.clear();
			mApp->ProfileSync().RequestSync(*mApp, RelayProfileSync::Trigger::AfterBind);
		}
		else
		{
			mAuthResult.reset();
			mAuthError.clear();
			mSaveFutureProgress = false;
			if (RelayOnline::HasCloudSaveKey())
				StartAuthRefresh();
		}
		RecalcDialogSize();
		MarkDirty();
	}, false);
	mApp->CenterDialog(dlg, dlg->mWidth, dlg->mHeight);
	mApp->AddDialog(DIALOG_RELAY_CLOUD_SAVE, dlg);
	SetVisible(false);
	mWidgetManager->SetFocus(dlg);
}

void RelayCloudResumeDialog::TriggerManualSync()
{
	if (mRegisteringRoom || !ShowSlotCards())
		return;
	if (RelayOnline::Selected().address.empty())
	{
		mSyncFeedback = RelayServerError(*mApp, "NO_SERVER");
		mSyncFeedbackIsError = true;
		MarkDirty();
		return;
	}
	auto& sync = mApp->ProfileSync();
	if (sync.RequestSync(*mApp, RelayProfileSync::Trigger::Manual))
	{
		mSyncFeedback = mApp->GetString("RELAY_PROFILE_SYNC_IN_PROGRESS", "Syncing progress...");
		mSyncFeedbackIsError = false;
		MarkDirty();
	}
}

void RelayCloudResumeDialog::Draw(Graphics* g)
{
	LawnDialog::Draw(g);
	const auto layout = ComputeLayout();
	const int mx = mWidgetManager ? mWidgetManager->mLastMouseX - mX : -1;
	const int my = mWidgetManager ? mWidgetManager->mLastMouseY - mY : -1;
	const bool hasKey = RelayOnline::HasCloudSaveKey();
	const bool keyInvalid = IsKeyInvalid();
	const bool showSlots = ShowSlotCards();

	// ---- 1. Top Bar: Server name + Key status + Manage/Bind button ----
	RelaySlateUi::DrawSecondaryPanel(g, layout.statusBar, false);
	{
		const auto server = RelayOnline::Selected();
		const std::string srvName = !server.Label().empty()
			? RelaySlateUi::TruncateUtf8(server.Label(), RelaySlateUi::BodyFont(), 160)
			: (RelayOnline::DirectoryPending()
				? mApp->GetString("RELAY_ONLINE_FETCHING_OFFICIAL_LIST", "Fetching official servers...")
				: mApp->GetString("RELAY_ONLINE_NO_SERVER_SHORT", "No server"));
		const std::string srvText = std::vformat(
			mApp->GetString("RELAY_CREATE_SERVER_PILL", "Server: {}"), std::make_format_args(srvName));
		const int srvW = std::min(layout.statusPill.w / 2, RelaySlateUi::BodyFont()->StringWidth(srvText) + 4);
		RelaySlateUi::DrawTextClipped(g, srvText, RelaySlateUi::BodyFont(), RelaySlateUi::Colors::StatusText,
			{layout.statusPill.x, layout.statusPill.y, srvW, layout.statusPill.h}, DS_ALIGN_LEFT);

		const int sepX = layout.statusPill.x + srvW + 6;
		const int dotX = sepX + 8;
		const int dotY = layout.statusPill.y + (layout.statusPill.h - 6) / 2;
		Color dotCol;
		std::string keyText;
		if (!hasKey)
		{
			dotCol = RelaySlateUi::Colors::TextSecondary;
			keyText = mApp->GetString("RELAY_CLOUD_KEY_STATUS_UNBOUND", "Key Not Bound");
		}
		else if (keyInvalid)
		{
			dotCol = RelaySlateUi::Colors::TextCoral;
			keyText = mApp->GetString("RELAY_CLOUD_KEY_STATUS_INVALID", "Key Invalid, Please Rebind");
		}
		else
		{
			dotCol = Color(124, 232, 154, 255);
			keyText = mApp->GetString("RELAY_CLOUD_KEY_STATUS_BOUND", "Key Bound");
		}
		RelaySlateUi::DrawTextClipped(g, "·", RelaySlateUi::BodyFont(), RelaySlateUi::Colors::TextSecondary,
			{sepX - 2, layout.statusPill.y, 10, layout.statusPill.h}, DS_ALIGN_CENTER);
		RelaySlateUi::DrawFilledDot6(g, dotX, dotY, dotCol);
		RelaySlateUi::DrawTextClipped(g, keyText, RelaySlateUi::BodyFont(), dotCol,
			{dotX + 10, layout.statusPill.y, std::max(20, layout.statusPill.Right() - (dotX + 10)), layout.statusPill.h},
			DS_ALIGN_LEFT);

		const bool primaryGold = !hasKey || keyInvalid;
		const std::string btnLabel = !hasKey
			? mApp->GetString("RELAY_CLOUD_BIND_BTN", "Bind")
			: keyInvalid ? mApp->GetString("RELAY_CLOUD_REBIND_BTN", "Rebind")
			: mApp->GetString("RELAY_CLOUD_KEY_MANAGE", "Manage Key");
		RelaySlateUi::DrawSlateButton(g, layout.keyActionButton, btnLabel,
			primaryGold, !mRegisteringRoom && layout.keyActionButton.Contains(mx, my), !mRegisteringRoom);
	}

	// ---- 2. Upper Section: Cross-device Progress Sync ----
	RelaySlateUi::DrawSecondaryPanel(g, layout.syncSection, false);
	{
		const auto& sync = mApp->ProfileSync();
		const bool syncing = sync.IsSyncing();
		const bool coolingDown = sync.ManualCooldownRemainingMs() > 0;
		const bool canSync = showSlots && !mRegisteringRoom && !syncing && !coolingDown &&
			!RelayOnline::Selected().address.empty();

		RelaySlateUi::DrawTextClipped(g,
			mApp->GetString("RELAY_PROFILE_SYNC_TITLE", "Cross-Device Progress Sync"),
			RelaySlateUi::HeadingFont(), RelaySlateUi::Colors::TextPrimary,
			{layout.syncTextArea.x, layout.syncTextArea.y, layout.syncTextArea.w, 18}, DS_ALIGN_LEFT);

		std::string subText;
		Color subCol = RelaySlateUi::Colors::TextSecondary;
		if (!mSyncFeedback.empty())
		{
			subText = mSyncFeedback;
			subCol = mSyncFeedbackIsError ? RelaySlateUi::Colors::TextCoral : Color(124, 232, 154, 255);
		}
		else
		{
			const std::string desc = mApp->GetString("RELAY_PROFILE_SYNC_SUBTITLE", "Plant Stars · Custom Minigames");
			if (sync.LastSyncAt() > 0)
			{
				const std::string dt = FormatUpdatedDateTime(sync.LastSyncAt());
				const std::string lastStr = std::vformat(
					mApp->GetString("RELAY_PROFILE_SYNC_LAST", "Last sync: {}"), std::make_format_args(dt));
				subText = desc + " · " + lastStr;
			}
			else
			{
				subText = desc + " · " + mApp->GetString("RELAY_PROFILE_SYNC_NOT_YET", "Not synced yet");
			}
		}
		RelaySlateUi::DrawTextClipped(g, subText, RelaySlateUi::BodyFont(), subCol,
			{layout.syncTextArea.x, layout.syncTextArea.y + 18, layout.syncTextArea.w, 18}, DS_ALIGN_LEFT);

		const std::string syncBtnLabel = syncing
			? mApp->GetString("RELAY_PROFILE_SYNC_SYNCING", "Syncing...")
			: mApp->GetString("RELAY_PROFILE_SYNC_NOW_SHORT", "Sync Now");
		RelaySlateUi::DrawSlateButton(g, layout.syncNowButton, syncBtnLabel,
			false, canSync && layout.syncNowButton.Contains(mx, my), canSync);
	}

	// ---- 3. Middle Section: My Online Cloud Saves ----
	RelaySlateUi::DrawSecondaryPanel(g, layout.topSection, false);
	if (!showSlots)
	{
		const std::string bannerText = keyInvalid
			? mApp->GetString("RELAY_CLOUD_INVALID_BANNER",
				"Your cloud save key is invalid. Please rebind or reset it via the QQ group bot.")
			: mApp->GetString("RELAY_CLOUD_CENTER_UNBOUND_BANNER",
				"Message the QQ group bot '/pvz 开通存档' to get a key and manage your 3 cloud save slots.");
		RelaySlateUi::DrawTextClipped(g, bannerText,
			RelaySlateUi::BodyFont(), keyInvalid ? RelaySlateUi::Colors::TextCoral : Color(200, 211, 228),
			{layout.topSection.x + 10, layout.topSection.y,
				std::max(40, layout.bindKeyButton.x - layout.topSection.x - 18), layout.topSection.h},
			DS_ALIGN_LEFT);
		RelaySlateUi::DrawSlateButton(g, layout.bindKeyButton,
			keyInvalid ? mApp->GetString("RELAY_CLOUD_REBIND_BTN", "Rebind")
				: mApp->GetString("RELAY_CLOUD_BIND_BTN", "Bind"),
			true, !mRegisteringRoom && layout.bindKeyButton.Contains(mx, my), !mRegisteringRoom);
	}
	else
	{
		RelaySlateUi::DrawTextClipped(g, mApp->GetString("RELAY_CLOUD_MY_ONLINE_SAVES", "My Online Cloud Saves"),
			RelaySlateUi::BodyFont(), RelaySlateUi::Colors::TextPrimary,
			{layout.topSection.x + 10, layout.topSection.y + 7, layout.topSection.w - 20, 18}, DS_ALIGN_LEFT);

		if (mAuthQuery && !mAuthResult)
		{
			RelaySlateUi::DrawTextClipped(g, mApp->GetString("RELAY_CLOUD_LOADING", "Loading cloud saves..."),
				RelaySlateUi::HeadingFont(), RelaySlateUi::Colors::TextTitle,
				{layout.topSection.x + 10, layout.topSection.y + 34, layout.topSection.w - 20, 88}, DS_ALIGN_CENTER);
		}
		else if (!mAuthError.empty() && !mAuthResult)
		{
			RelaySlateUi::DrawTextClipped(g, mAuthError, RelaySlateUi::BodyFont(), RelaySlateUi::Colors::TextCoral,
				{layout.topSection.x + 10, layout.topSection.y + 36, layout.topSection.w - 20, 80}, DS_ALIGN_CENTER);
			RelaySlateUi::DrawSlateButton(g, layout.bindKeyButton,
				mApp->GetString("RELAY_LOBBY_REFRESH", "Refresh"),
				false, !mRegisteringRoom && layout.bindKeyButton.Contains(mx, my), !mRegisteringRoom);
		}
		else
		{
			for (int i = 0; i < 3; ++i)
			{
				const int slotNum = i + 1;
				const auto& card = layout.slotCards[i];
				const auto& resumeBtn = layout.slotResumeButtons[i];
				const auto* slot = FindSlot(slotNum);
				if (!slot)
				{
					RelaySlateUi::DrawCard(g, card, false, false, false);
					const std::string slotTitle = std::vformat(
						mApp->GetString("RELAY_CLOUD_SLOT_TITLE", "Slot {}"), std::make_format_args(slotNum));
					RelaySlateUi::DrawTextClipped(g, slotTitle, RelaySlateUi::BodyFont(),
						RelaySlateUi::Colors::DisabledText, {card.x + 8, card.y + 6, card.w - 16, 16}, DS_ALIGN_LEFT);
					RelaySlateUi::DrawTextClipped(g, mApp->GetString("RELAY_CLOUD_EMPTY_SLOT", "Empty Slot"),
						RelaySlateUi::BodyFont(), RelaySlateUi::Colors::DisabledText,
						{card.x + 8, card.y + 36, card.w - 16, 18}, DS_ALIGN_CENTER);
					RelaySlateUi::DrawTextClipped(g, mApp->GetString("RELAY_CLOUD_NO_SAVE_YET", "No Cloud Save"),
						RelaySlateUi::BodyFont(), RelaySlateUi::Colors::DisabledText,
						{card.x + 8, card.y + 60, card.w - 16, 16}, DS_ALIGN_CENTER);
				}
				else
				{
					const bool hovered = !mRegisteringRoom && card.Contains(mx, my);
					RelaySlateUi::DrawCard(g, card, true, hovered, !mRegisteringRoom);
					const std::string slotTitle = std::vformat(
						mApp->GetString("RELAY_CLOUD_SLOT_TITLE", "Slot {}"), std::make_format_args(slotNum));
					const std::string seatBadge = std::vformat(
						mApp->GetString("RELAY_CLOUD_SEAT_BADGE", "{}P"), std::make_format_args(slot->summary.seatCount));
					RelaySlateUi::DrawTextClipped(g, slotTitle, RelaySlateUi::BodyFont(),
						RelaySlateUi::Colors::TextPrimary, {card.x + 8, card.y + 4, card.w - 48, 16}, DS_ALIGN_LEFT);
					RelaySlateUi::DrawGoldBadge(g, {card.Right() - 40, card.y + 4, 34, 15}, seatBadge);

					const std::string diffName = RelayDifficultyName(*mApp, slot->summary.difficulty);
					const std::string line2 = std::vformat(
						mApp->GetString("RELAY_CLOUD_DIFF_STAGE", "{} · Stage {}/{}"),
						std::make_format_args(diffName, slot->summary.stageIndex, slot->summary.totalStages));
					RelaySlateUi::DrawTextClipped(g, line2, RelaySlateUi::BodyFont(),
						RelaySlateUi::Colors::TextGreen, {card.x + 6, card.y + 21, card.w - 12, 15}, DS_ALIGN_CENTER);

					const std::string dateStr = FormatUpdatedDate(slot->updatedAt, slot->updatedAtText);
					const std::string line3 = std::vformat(
						mApp->GetString("RELAY_CLOUD_MOWERS_DATE", "Mowers {}/{} · {}"),
						std::make_format_args(slot->summary.mowersRemaining, slot->summary.mowersTotal, dateStr));
					RelaySlateUi::DrawTextClipped(g, line3, RelaySlateUi::BodyFont(),
						RelaySlateUi::Colors::TextSecondary, {card.x + 6, card.y + 36, card.w - 12, 14}, DS_ALIGN_CENTER);

					RelaySlateUi::DrawTextClipped(g, slot->saveCode, RelaySlateUi::BodyFont(),
						RelaySlateUi::Colors::TextPrimary, {card.x + 6, card.y + 50, card.w - 12, 14}, DS_ALIGN_CENTER);

					RelaySlateUi::DrawSlateButton(g, resumeBtn,
						mApp->GetString("RELAY_CLOUD_RESUME_BTN", "Resume"),
						true, !mRegisteringRoom && resumeBtn.Contains(mx, my), !mRegisteringRoom);
				}
			}
		}
	}

	// ---- 4. Lower Section: Resume by Save Code ----
	RelaySlateUi::DrawSecondaryPanel(g, layout.bottomSection, false);
	{
		const std::string title = mApp->GetString("RELAY_CLOUD_BY_CODE_MAIN", "Resume by Save Code");
		const std::string sub = mApp->GetString("RELAY_CLOUD_BY_CODE_SUB", " (Teammate's Save)");
		const int titleW = RelaySlateUi::BodyFont()->StringWidth(title);
		RelaySlateUi::DrawTextClipped(g, title, RelaySlateUi::BodyFont(), RelaySlateUi::Colors::TextPrimary,
			{layout.bottomSection.x + 10, layout.bottomSection.y + 7, titleW + 6, 17}, DS_ALIGN_LEFT);
		RelaySlateUi::DrawTextClipped(g, sub, RelaySlateUi::BodyFont(), RelaySlateUi::Colors::TextSecondary,
			{layout.bottomSection.x + 10 + titleW, layout.bottomSection.y + 7,
				std::max(10, layout.bottomSection.w - 20 - titleW), 17}, DS_ALIGN_LEFT);
	}

	const bool codeFocused = mWidgetManager && mWidgetManager->mFocusWidget == mCodeField.get();
	RelaySlateUi::DrawInputBox(g, layout.codeField, mCodeField.get(),
		mApp->GetString("RELAY_CLOUD_CODE_INPUT_HINT", "Enter 8-char code (e.g. XXXX-XXXX)"), codeFocused);
	RelaySlateUi::DrawSlateButton(g, layout.pasteCodeButton,
		mApp->GetString("RELAY_CLOUD_PASTE_BTN", "Paste"),
		false, !mRegisteringRoom && layout.pasteCodeButton.Contains(mx, my), !mRegisteringRoom);
	RelaySlateUi::DrawSlateButton(g, layout.loadCreateButton,
		mApp->GetString("RELAY_CLOUD_LOAD_CREATE", "Load & Create"),
		true, !mRegisteringRoom && layout.loadCreateButton.Contains(mx, my), !mRegisteringRoom);

	// Checkbox: Save future progress to my empty slot
	{
		const int emptySlot = FindFirstEmptySlot();
		const bool canSave = showSlots && emptySlot > 0;
		const bool checked = canSave && mSaveFutureProgress;
		const bool hovered = canSave && !mRegisteringRoom && layout.saveProgressToggle.Contains(mx, my);
		RelaySlateUi::DrawVectorCheckbox(g, layout.saveProgressCheckVisual, checked, hovered, canSave);
		RelaySlateUi::DrawTextClipped(g,
			mApp->GetString("RELAY_CLOUD_SAVE_EMPTY_SLOT", "Save progress to my empty slot"),
			RelaySlateUi::BodyFont(),
			canSave ? RelaySlateUi::Colors::TextPrimary : RelaySlateUi::Colors::DisabledText,
			{layout.saveProgressCheckVisual.Right() + 8, layout.saveProgressToggle.y,
				layout.saveProgressToggle.w - 28, layout.saveProgressToggle.h},
			DS_ALIGN_LEFT);
		std::string suffix;
		if (!showSlots)
			suffix = mApp->GetString("RELAY_CLOUD_SAVE_SUFFIX_UNBOUND", "(Bind key first; read-only now)");
		else if (emptySlot <= 0)
			suffix = mApp->GetString("RELAY_CLOUD_SAVE_SUFFIX_FULL", "(All slots full; read-only mode)");
		else
			suffix = mApp->GetString("RELAY_CLOUD_SAVE_SUFFIX_READONLY", "(Read-only if unchecked)");
		RelaySlateUi::DrawTextClipped(g, suffix, RelaySlateUi::BodyFont(), RelaySlateUi::Colors::TextSecondary,
			layout.saveProgressSuffix, DS_ALIGN_LEFT);
	}

	// ---- 5. Spectate permission row ----
	RelaySlateUi::DrawTextClipped(g, mApp->GetString("RELAY_SPECTATE_LABEL", "Spectating"),
		RelaySlateUi::BodyFont(), RelaySlateUi::Colors::TextPrimary, layout.spectateLabel, DS_ALIGN_LEFT);
	RelaySlateUi::DrawVectorCheckbox(g, layout.spectateCheckVisual, mAllowSpectate,
		!mRegisteringRoom && layout.spectateCheckHit.Contains(mx, my), !mRegisteringRoom);
	RelaySlateUi::DrawTextClipped(g, mApp->GetString("RELAY_SPECTATE_ALLOW", "Allow Spectate"),
		RelaySlateUi::BodyFont(),
		mAllowSpectate ? RelaySlateUi::Colors::TextPrimary : RelaySlateUi::Colors::TextSecondary,
		{layout.spectateCheckVisual.Right() + 8, layout.spectateCheckHit.y,
			layout.spectateCheckHit.w - 28, layout.spectateCheckHit.h},
		DS_ALIGN_LEFT);
	if (!layout.spectateHint.Empty())
	{
		RelaySlateUi::DrawTextClipped(g,
			mApp->GetString("RELAY_SPECTATE_HINT", "(Hides observer seats & disables lobby spectate when off)"),
			RelaySlateUi::BodyFont(), RelaySlateUi::Colors::TextSecondary, layout.spectateHint, DS_ALIGN_LEFT);
	}

	if (!mStatus.empty() && !layout.statusArea.Empty())
	{
		RelaySlateUi::DrawTextClipped(g, mStatus, RelaySlateUi::BodyFont(),
			mStatusIsError ? RelaySlateUi::Colors::TextCoral : RelaySlateUi::Colors::TextTitle,
			layout.statusArea, DS_ALIGN_CENTER);
	}
	RelaySlateUi::DrawCustomStoneButton(g, mLawnYesButton, false, RelaySlateUi::ButtonFont(mUiScale));
}

void RelayCloudResumeDialog::Update()
{
	LawnDialog::Update();

	// Pick up newly loaded official server directory when opened directly from main menu.
	if (mSeenDirectoryVersion != RelayOnline::DirectoryVersion())
	{
		mSeenDirectoryVersion = RelayOnline::DirectoryVersion();
		if (RelayOnline::Selected().address.empty() && !RelayOnline::OfficialServers().empty())
		{
			RelayOnline::Select(RelayOnline::OfficialServers().front());
			if (RelayOnline::HasCloudSaveKey() && !mAuthQuery && !mAuthResult && !IsKeyInvalid())
				StartAuthRefresh();
			MarkDirty();
		}
	}

	// Track manual cross-device profile sync feedback.
	{
		const auto& sync = mApp->ProfileSync();
		if (sync.ManualFeedbackSeq() != mSeenManualFeedbackSeq)
		{
			mSeenManualFeedbackSeq = sync.ManualFeedbackSeq();
			mSyncFeedback = sync.LastManualMessage();
			mSyncFeedbackIsError = sync.LastManualIsError();
			if (IsKeyInvalid())
			{
				mAuthResult.reset();
				mSaveFutureProgress = false;
				mAuthError = RelayRoomError(*mApp, RelayOnline::CloudSaveKeyInvalidError());
				RecalcDialogSize();
			}
			MarkDirty();
		}
	}

	// Handle standalone room registration lifecycle when opened directly from main menu (no lobby behind us).
	if (mRegisteringRoom && !mApp->GetDialog(DIALOG_RELAY_LOBBY))
	{
		if (mApp->mRelay && mApp->mRelay->IsRoom())
		{
			auto& aRelay = *mApp->mRelay;
			const auto anError = aRelay.TakeRoomError();
			mApp->CheckRelayVersionError(anError);
			if (aRelay.IsRoomClosed() || aRelay.GetStatus() == RelayClient::Status::Rejected)
			{
				std::string msg;
				if (!aRelay.GetRoom().serverAddress.empty() &&
					(anError == "VERSION" || anError == "VERSION_OUTDATED" || anError == "TIMEOUT"))
					msg = RelayServerError(*mApp, anError);
				else
					msg = RelayRoomError(*mApp, anError.empty() ? "DISCONNECTED" : anError);
				mApp->mRelay.reset();
				RegistrationFailed(std::move(msg));
			}
			else if (aRelay.GetRoom().capacity > 0)
			{
				mRegisteringRoom = false;
				mApp->ShowRelayLobby();
				mApp->KillDialog(DIALOG_RELAY);
				return;
			}
		}
		else if (!mApp->mRelay)
		{
			RegistrationFailed(RelayRoomError(*mApp, "DISCONNECTED"));
		}
	}

	if (mAuthQuery)
	{
		RelayCloudSave::AuthResult res;
		if (mAuthQuery->Poll(res))
		{
			mAuthQuery.reset();
			const bool wasShowingSlots = ShowSlotCards();
			if (res.valid)
			{
				mAuthResult = res;
				mAuthError.clear();
				RelayOnline::SetCachedCloudAuth(res);
				if (FindFirstEmptySlot() <= 0)
					mSaveFutureProgress = false;
			}
			else
			{
				mAuthResult.reset();
				mAuthError = RelayRoomError(*mApp, res.error.empty() ? "CLOUD_SAVE_INVALID_KEY" : res.error);
				if (IsKeyInvalid())
					mSaveFutureProgress = false;
			}
			if (wasShowingSlots != ShowSlotCards())
				RecalcDialogSize();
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
			mApp->mRelay.reset();
		}
		mApp->KillDialog(DIALOG_RELAY);
	}
}

void RelayCloudResumeDialog::MouseDown(int x, int y, int theClickCount)
{
	if (!mRegisteringRoom)
	{
		const auto layout = ComputeLayout();

		if (layout.keyActionButton.Contains(x, y))
		{
			OpenKeyDialog();
			return;
		}

		if (layout.syncNowButton.Contains(x, y))
		{
			TriggerManualSync();
			return;
		}

		if (!ShowSlotCards() && layout.bindKeyButton.Contains(x, y))
		{
			OpenKeyDialog();
			return;
		}

		if (ShowSlotCards() && !mAuthError.empty() && !mAuthResult && layout.bindKeyButton.Contains(x, y))
		{
			StartAuthRefresh();
			MarkDirty();
			return;
		}

		if (ShowSlotCards() && mAuthResult)
		{
			for (int i = 0; i < 3; ++i)
			{
				const auto* slot = FindSlot(i + 1);
				if (slot && layout.slotResumeButtons[i].Contains(x, y))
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
			const int emptySlot = FindFirstEmptySlot();
			if (ShowSlotCards() && emptySlot > 0)
			{
				mSaveFutureProgress = !mSaveFutureProgress;
				MarkDirty();
			}
			return;
		}

		if (layout.spectateCheckHit.Contains(x, y))
		{
			mAllowSpectate = !mAllowSpectate;
			MarkDirty();
			return;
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
			const int emptySlot = FindFirstEmptySlot();
			const bool writeToOwn = mSaveFutureProgress && emptySlot > 0;
			SubmitResume(code, writeToOwn, static_cast<std::uint8_t>(writeToOwn ? emptySlot : 0));
			return;
		}
	}

	LawnDialog::MouseDown(x, y, theClickCount);
}

void RelayCloudResumeDialog::KeyDown(KeyCode theKey)
{
	if (theKey == KEYCODE_ESCAPE)
		ButtonDepress(Dialog::ID_FOOTER);
	else if (theKey == KEYCODE_RETURN)
	{
		const std::string code = RelayCloudSave::NormalizeSaveCode(mCodeField->mString);
		if (!code.empty())
		{
			const int emptySlot = FindFirstEmptySlot();
			const bool writeToOwn = mSaveFutureProgress && emptySlot > 0;
			SubmitResume(code, writeToOwn, static_cast<std::uint8_t>(writeToOwn ? emptySlot : 0));
		}
	}
}

void RelayCloudResumeDialog::EditWidgetText(int, const std::string&)
{
	const std::string code = RelayCloudSave::NormalizeSaveCode(mCodeField->mString);
	if (!code.empty())
	{
		const int emptySlot = FindFirstEmptySlot();
		const bool writeToOwn = mSaveFutureProgress && emptySlot > 0;
		SubmitResume(code, writeToOwn, static_cast<std::uint8_t>(writeToOwn ? emptySlot : 0));
	}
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
	auto server = RelayOnline::Selected();
	if (server.address.empty() && !RelayOnline::OfficialServers().empty())
	{
		server = RelayOnline::OfficialServers().front();
		RelayOnline::Select(server);
	}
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
	aSettings.allowSpectate = mAllowSpectate;
	aSettings.name = "";
	aSettings.password = "";

	RelayCloudSave::CreateOptions aCloud;
	aCloud.clientUid = RelayOnline::CloudClientUid();
	aCloud.resumeCode = RelayCloudSave::NormalizeSaveCode(theSaveCode);
	aCloud.allowSpectate = mAllowSpectate;
	if (theWriteToOwnSlot && ShowSlotCards() && theSlotIndex >= 1 && theSlotIndex <= 3)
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
