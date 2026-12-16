#include "Lawn/System/ChatEditor.h"
#include <cassert>

int main() {
  Chat::Editor e;
  e.left();
  e.backspace();
  e.eraseNext();
  assert(e.mCursorPos == 0 && e.mInputText.empty());
  e.commit("A中🌱B");
  assert(e.mCursorPos == 9);
  e.left();
  e.left();
  assert(e.mCursorPos == 4);
  e.commit("文");
  assert(e.mInputText == "A中文🌱B" && e.mCursorPos == 7);
  e.eraseNext();
  assert(e.mInputText == "A中文B" && e.mCursorPos == 7);
  e.backspace();
  assert(e.mInputText == "A中B" && e.mCursorPos == 4);
  e.left();
  assert(e.mCursorPos == 1);
  e.right();
  assert(e.mCursorPos == 4);

  // Prefix widths for A, 中 and B are 8, 24 and 32 pixels.
  auto width = [](std::string_view prefix) {
    return prefix.size() == 1 ? 8 : prefix.size() == 4 ? 24 : 32;
  };
  for (auto [x, pos] : {std::pair{-3, 0},
                        {3, 0},
                        {4, 1},
                        {15, 1},
                        {16, 4},
                        {27, 4},
                        {28, 5},
                        {100, 5}}) {
    e.place(x, width);
    assert(e.mCursorPos == size_t(pos));
  }
  e.reveal(32, 20, 32);
  assert(e.mScrollOffsetX == 12);
  e.place(3, width);
  assert(e.mCursorPos == 1);
  e.mCompositionText = "zhong";
  e.place(99, width);
  assert(e.mCursorPos == 1);
  e.commit("文");
  assert(e.mInputText == "A文中B" && e.mCompositionText.empty());
  e.reveal(0, 20, 48);
  assert(e.mScrollOffsetX == 0);
  e.commit("\xe4\xb8");
  assert(e.mInputText == "A文中B");
  e = {};
  e.commit(std::string(189, 'x'));
  e.commit("中");
  e.commit("a");
  assert(e.mCursorPos == 192 && e.mInputText.ends_with("中"));
}
