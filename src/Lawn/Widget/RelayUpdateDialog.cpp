#include "RelayUpdateDialog.h"
#include "GameButton.h"
#include "../../LawnApp.h"
#include "../../Resources.h"
#include "../../PvzpLib/PvzpCommon.h"
#include "../System/RelayUpdate.h"
#include "Common.h"
#include "graphics/Font.h"
#include "graphics/Graphics.h"
#include "graphics/SysFont.h"
#include "widget/WidgetManager.h"
#include <algorithm>
#include <cmath>
#include <format>
#include <unordered_set>
#ifdef _WIN32
#include <SDL3/SDL_misc.h>
#endif

namespace
{
constexpr Color Gold(244, 221, 158);
constexpr Color HeadingGold(255, 226, 132);
constexpr Color Parchment(254, 241, 199);
constexpr Color ErrorColor(255, 175, 146);

constexpr int kLogBoxPadX = 10;
constexpr int kLogBoxPadY = 8;
constexpr int kScrollbarReserveW = 14;
constexpr int kScrollbarTrackW = 6;
constexpr int kMinThumbHeight = 24;

struct LogParagraph
{
	enum class Kind
	{
		Normal,
		Heading,
		Bullet,
		Blank,
	};
	Kind kind = Kind::Normal;
	std::string text;
};

std::string_view TrimLeft(std::string_view s)
{
	size_t i = 0;
	while (i < s.size() && (s[i] == ' ' || s[i] == '\t'))
		++i;
	return s.substr(i);
}

std::string_view TrimBoth(std::string_view s)
{
	s = TrimLeft(s);
	while (!s.empty() && (s.back() == ' ' || s.back() == '\t'))
		s.remove_suffix(1);
	return s;
}

std::string StripMarkdownLinks(std::string_view s)
{
	std::string out;
	out.reserve(s.size());
	size_t i = 0;
	while (i < s.size())
	{
		if (s[i] == '[')
		{
			const size_t closeBracket = s.find(']', i + 1);
			if (closeBracket != std::string_view::npos && closeBracket + 1 < s.size() && s[closeBracket + 1] == '(')
			{
				const size_t closeParen = s.find(')', closeBracket + 2);
				if (closeParen != std::string_view::npos)
				{
					out.append(s.substr(i + 1, closeBracket - (i + 1)));
					i = closeParen + 1;
					continue;
				}
			}
		}
		out.push_back(s[i++]);
	}
	return out;
}

std::string StripPairedDelimiter(std::string_view s, std::string_view delim)
{
	if (delim.empty() || s.size() < delim.size() * 2)
		return std::string(s);

	std::string out;
	out.reserve(s.size());
	size_t i = 0;
	while (i < s.size())
	{
		if (i + delim.size() <= s.size() && s.substr(i, delim.size()) == delim)
		{
			const size_t closePos = s.find(delim, i + delim.size());
			if (closePos != std::string_view::npos && closePos > i + delim.size())
			{
				out.append(s.substr(i + delim.size(), closePos - (i + delim.size())));
				i = closePos + delim.size();
				continue;
			}
		}
		out.push_back(s[i++]);
	}
	return out;
}

std::string CleanInlineMarkdown(std::string_view s)
{
	std::string out = StripMarkdownLinks(s);
	out = StripPairedDelimiter(out, "`");
	out = StripPairedDelimiter(out, "**");
	out = StripPairedDelimiter(out, "__");
	return out;
}

std::vector<LogParagraph> ParseChangelogMarkdown(std::string_view raw)
{
	std::vector<LogParagraph> paragraphs;
	size_t pos = 0;
	int consecutiveBlanks = 0;

	while (pos <= raw.size())
	{
		size_t nl = raw.find('\n', pos);
		std::string_view line = (nl == std::string_view::npos) ? raw.substr(pos) : raw.substr(pos, nl - pos);
		if (!line.empty() && line.back() == '\r')
			line.remove_suffix(1);

		const std::string_view trimmed = TrimBoth(line);
		if (trimmed.empty())
		{
			if (!paragraphs.empty() && consecutiveBlanks == 0)
			{
				paragraphs.push_back({LogParagraph::Kind::Blank, {}});
				++consecutiveBlanks;
			}
		}
		else
		{
			consecutiveBlanks = 0;
			// Heading: # / ## / ### ... followed by space
			size_t hashCount = 0;
			while (hashCount < trimmed.size() && hashCount < 6 && trimmed[hashCount] == '#')
				++hashCount;
			if (hashCount > 0 && hashCount < trimmed.size() && (trimmed[hashCount] == ' ' || trimmed[hashCount] == '\t'))
			{
				std::string_view content = TrimLeft(trimmed.substr(hashCount + 1));
				paragraphs.push_back({LogParagraph::Kind::Heading, CleanInlineMarkdown(content)});
			}
			else if (trimmed.size() >= 2 && (trimmed[0] == '-' || trimmed[0] == '*' || trimmed[0] == '+') &&
				(trimmed[1] == ' ' || trimmed[1] == '\t'))
			{
				std::string_view content = TrimLeft(trimmed.substr(2));
				paragraphs.push_back({LogParagraph::Kind::Bullet, CleanInlineMarkdown(content)});
			}
			else if (trimmed.size() >= 4 && trimmed.starts_with("\xE2\x80\xA2") &&
				(trimmed[3] == ' ' || trimmed[3] == '\t'))
			{
				std::string_view content = TrimLeft(trimmed.substr(4));
				paragraphs.push_back({LogParagraph::Kind::Bullet, CleanInlineMarkdown(content)});
			}
			else
			{
				paragraphs.push_back({LogParagraph::Kind::Normal, CleanInlineMarkdown(trimmed)});
			}
		}

		if (nl == std::string_view::npos)
			break;
		pos = nl + 1;
	}

	while (!paragraphs.empty() && paragraphs.back().kind == LogParagraph::Kind::Blank)
		paragraphs.pop_back();

	return paragraphs;
}

bool IsCjkOrWideBreakChar(char32_t ch)
{
	return (ch >= 0x2E80 && ch <= 0x9FFF) ||
		(ch >= 0xF900 && ch <= 0xFAFF) ||
		(ch >= 0xFF00 && ch <= 0xFFEF) ||
		(ch >= 0x3000 && ch <= 0x303F);
}

std::string SanitizeMissingGlyphs(std::string_view text, Sexy::_Font* font)
{
	if (!font)
		return std::string(text);

	static std::unordered_set<char32_t> sLoggedMissing;
	std::string out;
	out.reserve(text.size());

	size_t offset = 0;
	while (offset < text.size())
	{
		const size_t charStart = offset;
		char32_t ch = 0;
		if (!Sexy::UTF8DecodeNext(text, offset, ch))
			break;

		if (ch == U' ' || ch == U'\t' || ch == U'\n' || ch == U'\r' || font->CharWidth(ch) > 0)
		{
			out.append(text.substr(charStart, offset - charStart));
		}
		else
		{
			out.push_back('?');
			if (sLoggedMissing.insert(ch).second)
				PvzpLogLn("RelayUpdateDialog: missing glyph U+{:04X} in fallback font, replaced with '?'", static_cast<unsigned>(ch));
		}
	}
	return out;
}

std::unique_ptr<Sexy::SysFont> LoadChangelogSysFont(LawnApp* app)
{
	constexpr const char* kFontPaths[] = {
		"data/chat.ttf",
		"C:/Windows/Fonts/msyh.ttc",
		"C:/Windows/Fonts/simsun.ttc",
		"/system/fonts/NotoSansCJK-Regular.ttc",
		"/system/fonts/NotoSansSC-Regular.otf",
		"C:/Windows/Fonts/arial.ttf",
		"/system/fonts/Roboto-Regular.ttf",
	};
	for (const char* path : kFontPaths)
	{
		if (auto font = Sexy::SysFont::Load(app, path, 13, false, false, false, false))
			return font;
	}
	return nullptr;
}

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
	mLogFont = LoadChangelogSysFont(theApp);
	CalcSize(500 - mHeaderFont->StringWidth(mDialogHeader), 290);
	RefreshButtons();
}

RelayUpdateDialog::~RelayUpdateDialog() = default;

Sexy::_Font* RelayUpdateDialog::LogFont() const
{
	return mLogFont ? static_cast<Sexy::_Font*>(mLogFont.get()) : FONT_BRIANNETOD12;
}

Sexy::Rect RelayUpdateDialog::LogBoxRect()
{
	const int left = GetLeft() + 14;
	const int top = GetTop();
	const int width = GetWidth() - 28;
	return Rect(left, top + 28, width, 162);
}

Sexy::Rect RelayUpdateDialog::LogViewportRect()
{
	const Rect box = LogBoxRect();
	return Rect(box.mX + kLogBoxPadX, box.mY + kLogBoxPadY,
		std::max(1, box.mWidth - 2 * kLogBoxPadX),
		std::max(1, box.mHeight - 2 * kLogBoxPadY));
}

Sexy::Rect RelayUpdateDialog::ScrollbarTrackRect()
{
	const Rect box = LogBoxRect();
	return Rect(box.mX + box.mWidth - kScrollbarTrackW - 5, box.mY + kLogBoxPadY,
		kScrollbarTrackW, std::max(1, box.mHeight - 2 * kLogBoxPadY));
}

Sexy::Rect RelayUpdateDialog::ScrollbarThumbRect()
{
	const Rect track = ScrollbarTrackRect();
	const float maxScroll = MaxScrollY();
	if (maxScroll <= 0.0f)
		return track;
	const int viewH = LogViewportRect().mHeight;
	const int totalH = std::max(viewH + 1, mTotalContentHeight);
	const int thumbH = std::clamp(track.mHeight * viewH / totalH, kMinThumbHeight, track.mHeight);
	const int travel = std::max(0, track.mHeight - thumbH);
	const int thumbY = track.mY + static_cast<int>(std::lround(static_cast<float>(travel) * (mScrollY / maxScroll)));
	return Rect(track.mX, thumbY, track.mWidth, thumbH);
}

float RelayUpdateDialog::MaxScrollY()
{
	return std::max(0.0f, static_cast<float>(mTotalContentHeight - LogViewportRect().mHeight));
}

void RelayUpdateDialog::ClampScroll()
{
	mScrollY = std::clamp(mScrollY, 0.0f, MaxScrollY());
}

void RelayUpdateDialog::RebuildLogLayoutIfNeeded()
{
	const auto& manifest = mApp->GetRelayUpdate().GetManifest();
	const std::string rawChangelog = manifest.changelog.empty()
		? mApp->GetString("RELAY_UPDATE_NO_CHANGELOG", "No release notes provided.")
		: manifest.changelog;

	Sexy::_Font* font = LogFont();
	const Rect viewport = LogViewportRect();
	if (rawChangelog == mCachedRawChangelog && viewport.mWidth == mCachedWrapWidth && font == mCachedFont)
		return;

	mCachedRawChangelog = rawChangelog;
	mCachedWrapWidth = viewport.mWidth;
	mCachedFont = font;

	const int lineHeight = std::max(14, font->GetLineSpacing() + 3);
	mLineStep = lineHeight;

	const bool canUseMiddleDot = font->CharWidth(U'\u00B7') > 0;
	const std::string bulletPrefix = canUseMiddleDot ? "\xC2\xB7 " : "- ";
	const int bulletIndent = font->StringWidth(bulletPrefix);

	const auto paragraphs = ParseChangelogMarkdown(rawChangelog);
	const bool checkMissingGlyphs = (mLogFont == nullptr);

	auto buildLines = [&](int maxWidth, std::vector<WrappedLine>& outLines) -> int
	{
		outLines.clear();
		int curY = 0;

		for (size_t pIdx = 0; pIdx < paragraphs.size(); ++pIdx)
		{
			const auto& para = paragraphs[pIdx];
			if (para.kind == LogParagraph::Kind::Blank)
			{
				const int blankH = std::max(6, lineHeight / 2);
				curY += blankH;
				continue;
			}

			if (para.kind == LogParagraph::Kind::Heading && !outLines.empty())
				curY += 6;

			std::string text = checkMissingGlyphs ? SanitizeMissingGlyphs(para.text, font) : para.text;
			const bool isBullet = (para.kind == LogParagraph::Kind::Bullet);
			const bool isHeading = (para.kind == LogParagraph::Kind::Heading);

			size_t lineStart = 0;
			bool firstLineOfPara = true;
			while (lineStart < text.size())
			{
				const std::string prefix = (isBullet && firstLineOfPara) ? bulletPrefix : std::string();
				const int xOffset = (isBullet && !firstLineOfPara) ? bulletIndent : 0;
				const int availW = std::max(24, maxWidth - xOffset - (prefix.empty() ? 0 : font->StringWidth(prefix)));

				size_t offset = lineStart;
				size_t lastBreakEnd = 0;
				size_t lastBreakNext = 0;
				int curW = 0;
				char32_t prevCh = 0;

				while (offset < text.size())
				{
					const size_t charStart = offset;
					char32_t ch = 0;
					if (!Sexy::UTF8DecodeNext(text, offset, ch))
						break;

					const int adv = prevCh ? font->CharWidthKern(ch, prevCh) : font->CharWidth(ch);
					if (curW + adv > availW && charStart > lineStart)
					{
						if (lastBreakEnd > lineStart)
						{
							offset = lastBreakEnd;
						}
						else
						{
							offset = charStart;
						}
						break;
					}

					curW += adv;
					prevCh = ch;

					if (ch == U' ' || ch == U'\t')
					{
						lastBreakEnd = charStart;
						lastBreakNext = offset;
					}
					else if (IsCjkOrWideBreakChar(ch) || ch == U'/' || ch == U'-')
					{
						lastBreakEnd = offset;
						lastBreakNext = offset;
					}
				}

				size_t nextStart = offset;
				if (lastBreakEnd > lineStart && offset == lastBreakEnd && lastBreakNext > lastBreakEnd)
					nextStart = lastBreakNext;
				while (nextStart < text.size() && (text[nextStart] == ' ' || text[nextStart] == '\t'))
					++nextStart;

				std::string lineText = prefix;
				lineText.append(text.substr(lineStart, offset - lineStart));
				outLines.push_back({std::move(lineText), xOffset, curY, lineHeight, isHeading});
				curY += lineHeight;

				lineStart = nextStart;
				firstLineOfPara = false;
			}
		}
		return curY;
	};

	std::vector<WrappedLine> lines;
	int totalH = buildLines(viewport.mWidth, lines);
	mNeedsScrollbar = totalH > viewport.mHeight;
	if (mNeedsScrollbar)
		totalH = buildLines(std::max(32, viewport.mWidth - kScrollbarReserveW), lines);

	mWrappedLines = std::move(lines);
	mTotalContentHeight = totalH;
	ClampScroll();
}

void RelayUpdateDialog::Resize(int theX, int theY, int theWidth, int theHeight)
{
	LawnDialog::Resize(theX, theY, theWidth, theHeight);
	RebuildLogLayoutIfNeeded();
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
	RebuildLogLayoutIfNeeded();

	const auto& updater = mApp->GetRelayUpdate();
	const auto& manifest = updater.GetManifest();

	const int left = GetLeft() + 14;
	const int top = GetTop();
	const int width = GetWidth() - 28;

	const auto versionLine = std::vformat(
		mApp->GetString("RELAY_UPDATE_VERSION_LINE", "Current: {}   ->   Latest: {}"),
		std::make_format_args(mApp->mProductVersion, manifest.latestVersion));
	PvzpDrawString(g, versionLine, left + width / 2, top + 18, FONT_DWARVENTODCRAFT15, Parchment, DS_ALIGN_CENTER);

	const Rect logBox = LogBoxRect();
	g->SetColor(Color(49, 30, 21));
	g->FillRect(logBox);
	g->SetColor(Color(73, 48, 32));
	g->FillRect(logBox.mX + 1, logBox.mY + 1, logBox.mWidth - 2, logBox.mHeight - 2);

	const Rect viewport = LogViewportRect();
	Sexy::_Font* font = LogFont();
	const int ascent = font->GetAscent();
	const int scrollPx = static_cast<int>(std::lround(mScrollY));

	g->PushState();
	g->ClipRect(viewport);
	g->SetFont(font);
	for (const auto& line : mWrappedLines)
	{
		const int drawTop = viewport.mY + line.y - scrollPx;
		if (drawTop + line.height < viewport.mY)
			continue;
		if (drawTop > viewport.mY + viewport.mHeight)
			break;

		g->SetColor(line.isHeading ? HeadingGold : Gold);
		g->DrawString(line.text, viewport.mX + line.xOffset, drawTop + ascent);
	}

	// Subtle bottom fade hint when more content exists below
	const float maxScroll = MaxScrollY();
	if (maxScroll > 0.0f && mScrollY < maxScroll - 0.5f)
	{
		constexpr int kFadeHeight = 14;
		const int fadeWidth = mNeedsScrollbar ? std::max(1, viewport.mWidth - kScrollbarReserveW + 2) : viewport.mWidth;
		for (int row = 0; row < kFadeHeight; ++row)
		{
			const int alpha = 15 + row * 15;
			g->SetColor(Color(73, 48, 32, std::min(220, alpha)));
			g->FillRect(viewport.mX, viewport.mY + viewport.mHeight - kFadeHeight + row, fadeWidth, 1);
		}
	}
	g->PopState();

	if (mNeedsScrollbar && maxScroll > 0.0f)
	{
		const Rect track = ScrollbarTrackRect();
		const Rect thumb = ScrollbarThumbRect();
		const int mouseX = mWidgetManager ? (mWidgetManager->mLastMouseX - mX) : -1;
		const int mouseY = mWidgetManager ? (mWidgetManager->mLastMouseY - mY) : -1;
		const bool thumbHot = mDraggingThumb || Rect(thumb.mX - 4, thumb.mY - 2, thumb.mWidth + 8, thumb.mHeight + 4).Contains(mouseX, mouseY);

		g->SetColor(Color(46, 29, 19, 210));
		g->FillRect(track);
		g->SetColor(thumbHot ? Color(214, 174, 118, 245) : Color(168, 130, 84, 225));
		g->FillRect(thumb);
		g->SetColor(Color(240, 206, 152, thumbHot ? 180 : 120));
		g->FillRect(thumb.mX, thumb.mY, thumb.mWidth, 1);
	}

	const bool isError = mBrowserOpenFailed || updater.GetInstallState() == RelayUpdate::InstallState::Failed;
	const auto status = StatusLine();
	Graphics statusG(*g);
	statusG.SetFont(FONT_BRIANNETOD12);
	statusG.SetColor(isError ? ErrorColor : Parchment);
	statusG.WriteWordWrapped(Rect(left, top + 200, width, 44), status, FONT_BRIANNETOD12->GetLineSpacing() + 2, 0);
}

void RelayUpdateDialog::MouseWheel(int theDelta)
{
	if (MaxScrollY() <= 0.0f)
		return;
	const float step = static_cast<float>(mLineStep) * 2.5f;
	mScrollY -= static_cast<float>(theDelta) * step;
	ClampScroll();
	MarkDirty();
}

void RelayUpdateDialog::MouseDown(int x, int y, int theBtnNum, int theClickCount)
{
	LawnDialog::MouseDown(x, y, theBtnNum, theClickCount);
	// Disable dialog window dragging on title bar / blank space (mouse & touch)
	mDragging = false;
	if (mWidgetManager && mWidgetManager->mApp)
		mWidgetManager->mApp->SetCursor(CURSOR_POINTER);
	if (theBtnNum == 1 || theBtnNum < 0)
		return;

	const float maxScroll = MaxScrollY();
	if (maxScroll <= 0.0f)
		return;

	const Rect track = ScrollbarTrackRect();
	const Rect trackHit(track.mX - 5, track.mY - 4, track.mWidth + 10, track.mHeight + 8);
	if (mNeedsScrollbar && trackHit.Contains(x, y))
	{
		const Rect thumb = ScrollbarThumbRect();
		const Rect thumbHit(thumb.mX - 5, thumb.mY - 2, thumb.mWidth + 10, thumb.mHeight + 4);
		if (thumbHit.Contains(x, y))
		{
			mDraggingThumb = true;
			mDragStartY = y;
			mDragStartScrollY = mScrollY;
		}
		else
		{
			const float pageStep = std::max(static_cast<float>(mLineStep), static_cast<float>(LogViewportRect().mHeight) * 0.85f);
			mScrollY += (y < thumb.mY) ? -pageStep : pageStep;
			ClampScroll();
			MarkDirty();
		}
		return;
	}

	if (LogBoxRect().Contains(x, y))
	{
		mDraggingContent = true;
		mDragStartY = y;
		mDragStartScrollY = mScrollY;
	}
}

void RelayUpdateDialog::MouseDrag(int x, int y)
{
	// Do not call LawnDialog::MouseDrag so the Update dialog cannot be dragged around.
	mDragging = false;
	const float maxScroll = MaxScrollY();
	if (maxScroll <= 0.0f)
		return;

	if (mDraggingThumb)
	{
		const Rect track = ScrollbarTrackRect();
		const Rect thumb = ScrollbarThumbRect();
		const int travel = std::max(1, track.mHeight - thumb.mHeight);
		const float deltaRatio = static_cast<float>(y - mDragStartY) / static_cast<float>(travel);
		mScrollY = mDragStartScrollY + deltaRatio * maxScroll;
		ClampScroll();
		MarkDirty();
		return;
	}

	if (mDraggingContent)
	{
		mScrollY = mDragStartScrollY - static_cast<float>(y - mDragStartY);
		ClampScroll();
		MarkDirty();
	}
}

void RelayUpdateDialog::MouseUp(int x, int y, int theBtnNum, int theClickCount)
{
	mDraggingContent = false;
	mDraggingThumb = false;
	LawnDialog::MouseUp(x, y, theBtnNum, theClickCount);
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
