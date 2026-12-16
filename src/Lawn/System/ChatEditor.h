#pragma once
#include "SexyAppFramework/Common.h"
#include <algorithm>
#include <string>
#include <string_view>

namespace Chat {
struct Editor {
  std::string mInputText, mCompositionText;
  size_t mCursorPos = 0, compositionCaret = 0;
  int mScrollOffsetX = 0;

  void left() { mCursorPos = Sexy::UTF8PrevBoundary(mInputText, mCursorPos); }
  void right() { mCursorPos = Sexy::UTF8NextBoundary(mInputText, mCursorPos); }
  void backspace() {
    size_t end = mCursorPos;
    left();
    mInputText.erase(mCursorPos, end - mCursorPos);
  }
  void eraseNext() {
    mInputText.erase(mCursorPos,
                     Sexy::UTF8NextBoundary(mInputText, mCursorPos) -
                         mCursorPos);
  }
  void commit(std::string_view value) {
    mCompositionText.clear();
    compositionCaret = 0;
    if (mInputText.size() > 192 || value.size() > 192 - mInputText.size())
      return;
    size_t i = 0;
    char32_t ch;
    while (i < value.size()) {
      auto start = i;
      if (!Sexy::UTF8DecodeNext(value, i, ch) || ch > 0x10ffff ||
          (ch >= 0xd800 && ch <= 0xdfff) ||
          i - start != (ch < 128     ? 1u
                        : ch < 2048  ? 2u
                        : ch < 65536 ? 3u
                                     : 4u))
        return;
    }
    mInputText.insert(mCursorPos, value);
    mCursorPos += value.size();
  }
  template <class Measure> void place(int x, Measure measure) {
    if (!mCompositionText.empty())
      return;
    x += mScrollOffsetX;
    size_t pos = 0;
    int prev = 0;
    while (pos < mInputText.size()) {
      size_t next = Sexy::UTF8NextBoundary(mInputText, pos);
      int edge = measure(std::string_view(mInputText).substr(0, next));
      if (2 * x < prev + edge)
        break;
      pos = next;
      prev = edge;
    }
    mCursorPos = pos;
  }
  void reveal(int caret, int width, int total) {
    // Keep the caret visible and reclaim empty space after deletion.
    int lastOffset = std::max(0, std::max(total, caret) - width);
    mScrollOffsetX = std::clamp(mScrollOffsetX, std::max(0, caret - width),
                                std::min(caret, lastOffset));
  }
};
} // namespace Chat
