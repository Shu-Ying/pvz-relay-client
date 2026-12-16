#pragma once

#include "LawnDialog.h"
#include <memory>
#include <string>
#include <vector>

namespace Sexy
{
class _Font;
class SysFont;
}

class RelayUpdateDialog : public LawnDialog
{
public:
	explicit RelayUpdateDialog(LawnApp* theApp);
	~RelayUpdateDialog() override;

	void Resize(int theX, int theY, int theWidth, int theHeight) override;
	void Update() override;
	void Draw(Graphics* g) override;
	void MouseWheel(int theDelta) override;
	void MouseDown(int x, int y, int theBtnNum, int theClickCount) override;
	void MouseDrag(int x, int y) override;
	void MouseUp(int x, int y, int theBtnNum, int theClickCount) override;
	void ButtonDepress(int theId) override;
	void KeyDown(KeyCode theKey) override;

private:
	struct WrappedLine
	{
		std::string text;
		int xOffset = 0;
		int y = 0;
		int height = 0;
		bool isHeading = false;
	};

	bool mBrowserOpenFailed = false;
	std::unique_ptr<Sexy::SysFont> mLogFont;

	// Cached wrapped changelog layout
	std::string mCachedRawChangelog;
	int mCachedWrapWidth = 0;
	Sexy::_Font* mCachedFont = nullptr;
	std::vector<WrappedLine> mWrappedLines;
	int mTotalContentHeight = 0;
	int mLineStep = 18;
	bool mNeedsScrollbar = false;

	// Scroll & pointer drag state
	float mScrollY = 0.0f;
	bool mDraggingContent = false;
	bool mDraggingThumb = false;
	int mDragStartY = 0;
	float mDragStartScrollY = 0.0f;

	Sexy::_Font* LogFont() const;
	Sexy::Rect LogBoxRect();
	Sexy::Rect LogViewportRect();
	Sexy::Rect ScrollbarTrackRect();
	Sexy::Rect ScrollbarThumbRect();
	float MaxScrollY();
	void ClampScroll();
	void RebuildLogLayoutIfNeeded();
	void RefreshButtons();
	std::string StatusLine() const;
	void Close();
};
