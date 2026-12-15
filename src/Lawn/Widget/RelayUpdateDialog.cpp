#include "RelayUpdateDialog.h"
#include "GameButton.h"
#include "../../LawnApp.h"
#include "../../Resources.h"
#include "../System/RelayUpdate.h"
#include "graphics/Font.h"
#include "graphics/Graphics.h"
#include "widget/WidgetManager.h"
#include <format>
#ifdef _WIN32
#include <SDL3/SDL_misc.h>
#endif

namespace
{
constexpr Color Gold(244, 221, 158);
constexpr Color Parchment(254, 241, 199);
constexpr Color ErrorColor(255, 175, 146);

std::string FormatMb(std::uint64_t bytes)
{
	return std::format("{:.1f} MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
}

std::string TranslateUpdateError(LawnApp& app, std::string_view code)
{
	if (code == "SHA256_MISMATCH")
		return app.GetString("RELAY_UPDATE_ERR_SHA256", "File verification (SHA-256) failed. Temporary file deleted. Please retry.");
	if (code == "TIMEOUT")
		return app.GetString("RELAY_UPDATE_ERR_TIMEOUT", "Update download timed out. Please retry.");
	if (code == "INSTALL_FAILED")
		return app.GetString("RELAY_UPDATE_ERR_INSTALL", "Could not launch the Android package installer.");
	if (code == "IO")
		return app.GetString("RELAY_UPDATE_ERR_IO", "Could not write the update file. Check storage permissions.");
	return app.GetString("RELAY_UPDATE_ERR_DOWNLOAD", "Download failed. Check your connection and retry.");
}
}

RelayUpdateDialog::RelayUpdateDialog(LawnApp* theApp)
	: LawnDialog(theApp, DIALOG_RELAY_UPDATE, true,
		theApp->GetString("RELAY_UPDATE_TITLE", "Client Update"),
		"", "", Dialog::BUTTONS_OK_CANCEL)
{
	CalcSize(500 - mHeaderFont->StringWidth(mDialogHeader), 290);
	RefreshButtons();
}

RelayUpdateDialog::~RelayUpdateDialog() = default;

void RelayUpdateDialog::Resize(int theX, int theY, int theWidth, int theHeight)
{
	LawnDialog::Resize(theX, theY, theWidth, theHeight);
}

void RelayUpdateDialog::RefreshButtons()
{
	const auto& updater = mApp->GetRelayUpdate();
	const auto installState = updater.GetInstallState();
	const bool busy = installState == RelayUpdate::InstallState::Verifying ||
		installState == RelayUpdate::InstallState::Downloading;

	if (busy)
		mLawnYesButton->SetLabel(mApp->GetString("RELAY_UPDATE_WORKING", "Updating..."));
	else if (installState == RelayUpdate::InstallState::Failed)
		mLawnYesButton->SetLabel(mApp->GetString("RELAY_UPDATE_RETRY", "Retry"));
	else
#ifdef _WIN32
		mLawnYesButton->SetLabel(mApp->GetString("RELAY_UPDATE_DOWNLOAD_WINDOWS", "Download ZIP"));
#else
		mLawnYesButton->SetLabel(mApp->GetString("RELAY_UPDATE_NOW", "Update Now"));
#endif

	mLawnYesButton->SetDisabled(busy);

	if (busy)
		mLawnNoButton->SetLabel(mApp->GetString("BUTTON_CANCEL", "Cancel"));
	else
		mLawnNoButton->SetLabel(mApp->GetString("RELAY_UPDATE_LATER", "Later"));
}

std::string RelayUpdateDialog::StatusLine() const
{
	const auto& updater = mApp->GetRelayUpdate();
	switch (updater.GetInstallState())
	{
	case RelayUpdate::InstallState::Verifying:
		return mApp->GetString("RELAY_UPDATE_WORKING", "Updating...");
	case RelayUpdate::InstallState::Downloading:
	{
		const auto downloaded = updater.DownloadedBytes();
		const auto total = updater.TotalBytes();
		if (total > 0)
		{
			const int percent = static_cast<int>(std::min<std::uint64_t>(100, (downloaded * 100) / total));
			const auto dlStr = FormatMb(downloaded);
			const auto totalStr = FormatMb(total);
			return std::vformat(mApp->GetString("RELAY_UPDATE_PROGRESS", "Downloading... {}% ({} / {})"),
				std::make_format_args(percent, dlStr, totalStr));
		}
		const auto dlStr = FormatMb(downloaded);
		return std::vformat(mApp->GetString("RELAY_UPDATE_PROGRESS_UNKNOWN", "Downloading... {}"),
			std::make_format_args(dlStr));
	}
	case RelayUpdate::InstallState::Failed:
		return TranslateUpdateError(*mApp, updater.GetInstallError());
	case RelayUpdate::InstallState::Idle:
		break;
	}
#ifdef _WIN32
	if (mBrowserOpenFailed)
		return mApp->GetString("RELAY_UPDATE_ERR_OPEN_DOWNLOAD", "Could not open the official download in your browser.");
	return mApp->GetString("RELAY_UPDATE_MANUAL_WINDOWS", "Download the Windows ZIP in your browser and extract it to a new folder.");
#else
	return mApp->GetString("RELAY_UPDATE_OPTIONAL_DESC", "A new version is available.");
#endif
}

void RelayUpdateDialog::Update()
{
	LawnDialog::Update();
	RefreshButtons();
	MarkDirty();
}

void RelayUpdateDialog::Draw(Graphics* g)
{
	LawnDialog::Draw(g);
	const auto& updater = mApp->GetRelayUpdate();
	const auto& manifest = updater.GetManifest();

	const int left = GetLeft() + 14;
	const int top = GetTop();
	const int width = GetWidth() - 28;

	const auto versionLine = std::vformat(
		mApp->GetString("RELAY_UPDATE_VERSION_LINE", "Current: {}   ->   Latest: {}"),
		std::make_format_args(mApp->mProductVersion, manifest.latestVersion));
	PvzpDrawString(g, versionLine, left + width / 2, top + 18, FONT_DWARVENTODCRAFT15, Parchment, DS_ALIGN_CENTER);

	const Rect logBox(left, top + 28, width, 162);
	g->SetColor(Color(49, 30, 21));
	g->FillRect(logBox);
	g->SetColor(Color(73, 48, 32));
	g->FillRect(logBox.mX + 1, logBox.mY + 1, logBox.mWidth - 2, logBox.mHeight - 2);

	const std::string changelog = manifest.changelog.empty()
		? mApp->GetString("RELAY_UPDATE_NO_CHANGELOG", "No release notes provided.")
		: manifest.changelog;
	Graphics textG(*g);
	textG.ClipRect(logBox.mX + 10, logBox.mY + 8, logBox.mWidth - 20, logBox.mHeight - 16);
	textG.SetFont(FONT_BRIANNETOD12);
	textG.SetColor(Gold);
	textG.WriteWordWrapped(Rect(logBox.mX + 10, logBox.mY + 8, logBox.mWidth - 20, logBox.mHeight - 16),
		changelog, FONT_BRIANNETOD12->GetLineSpacing() + 2, -1);

	const bool isError = mBrowserOpenFailed || updater.GetInstallState() == RelayUpdate::InstallState::Failed;
	const auto status = StatusLine();
	Graphics statusG(*g);
	statusG.SetFont(FONT_BRIANNETOD12);
	statusG.SetColor(isError ? ErrorColor : Parchment);
	statusG.WriteWordWrapped(Rect(left, top + 200, width, 44), status, FONT_BRIANNETOD12->GetLineSpacing() + 2, 0);
}

void RelayUpdateDialog::ButtonDepress(int theId)
{
	auto& updater = mApp->GetRelayUpdate();
	if (theId == Dialog::ID_YES)
	{
#ifdef _WIN32
		const auto& manifest = updater.GetManifest();
		const auto& url = manifest.windowsUrl;
		const auto& version = manifest.latestVersion;
		constexpr std::string_view legacy = "https://pvz.diuse.work/releases/";
		constexpr std::string_view file = "/pvz-relay-windows-x64-full.zip";
		const bool officialRelease = !version.empty() && version.front() >= '0' && version.front() <= '9' &&
			version.find_first_not_of("0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz.-") == std::string::npos &&
			url == std::format("https://cnb.cool/pvz-relay/pvz-releases/-/releases/download/v{}{}", version, file);
		const bool legacyRelease = url.starts_with(legacy) && url.ends_with(file) &&
			url.find_first_not_of("0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz./-", legacy.size()) == std::string::npos;
		if ((officialRelease || legacyRelease) &&
			SDL_OpenURL(url.c_str()))
			Close();
		else
			mBrowserOpenFailed = true;
#else
		std::string err;
		updater.StartInstall(err);
		RefreshButtons();
#endif
		return;
	}
	if (theId == Dialog::ID_NO)
	{
		if (updater.GetInstallState() == RelayUpdate::InstallState::Verifying ||
			updater.GetInstallState() == RelayUpdate::InstallState::Downloading)
		{
			updater.CancelInstall();
			RefreshButtons();
			return;
		}
		if (updater.GetInstallState() == RelayUpdate::InstallState::Idle ||
			updater.GetInstallState() == RelayUpdate::InstallState::Failed)
		{
			Close();
		}
	}
}

void RelayUpdateDialog::KeyDown(KeyCode theKey)
{
	if (theKey == KEYCODE_ESCAPE)
	{
		ButtonDepress(Dialog::ID_NO);
		return;
	}
	LawnDialog::KeyDown(theKey);
}

void RelayUpdateDialog::Close()
{
	mApp->KillDialog(DIALOG_RELAY_UPDATE);
}
