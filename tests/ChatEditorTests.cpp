#include "Lawn/System/ChatDisplay.h"
#include "Lawn/System/ChatEditor.h"
#include <cassert>

int main() {
  auto bytes = [](std::string_view v) { return int(v.size()); };
  for (std::string suffix : {"(座位1)", "(座位1·2P)", "(观战2)"}) {
    auto name = "甲🌱乙丙" + suffix;
    auto tail = Chat::identitySuffix(name);
    assert(tail == suffix);
    auto prefix = name.substr(0, name.size() - tail.size());
    assert(Chat::fitText(prefix, 7 + bytes(suffix), bytes, tail) == "甲..." + suffix);
    assert(Chat::fitText(prefix, 100, bytes, tail) == name);
  }
  assert(Chat::fitText("本地玩家", 6, bytes) == "本...");
  static_assert(Chat::laneGap(832, 80, 80, 0.05) < 16);
  static_assert(Chat::laneGap(832, 80, 800, 0.25) < 16);
  static_assert(Chat::laneGap(832, 800, 80, 0.25) < 16);
  static_assert(Chat::laneGap(832, 80, 800, 0.6) >= 16);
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
