#pragma once
#include <string>
#include <string_view>

namespace Chat {
inline std::string_view identitySuffix(std::string_view label) {
  auto start = label.rfind('(');
  if (start == label.npos || !label.ends_with(')'))
    return {};
  auto tail = label.substr(start);
  return tail.starts_with("(座位") || tail.starts_with("(观战") ? tail : std::string_view{};
}

template<class Measure>
std::string fitText(std::string_view value, int width, Measure measure, std::string_view suffix = {}) {
  std::string result(value);
  if (measure(result + std::string(suffix)) <= width)
    return result + std::string(suffix);
  const auto ending = "..." + std::string(suffix);
  while (!result.empty()) {
    auto pos = result.size() - 1;
    while (pos && (result[pos] & 0xc0) == 0x80)
      --pos;
    result.resize(pos);
    if (measure(result + ending) <= width)
      return result + ending;
  }
  return std::string(suffix);
}

constexpr bool portraitOnly(bool emoji, bool mine, bool hasPortrait) {
  return emoji && !mine && hasPortrait;
}
} // namespace Chat
