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

// Minimum separation over a shared flight, measured at entry and exit.
constexpr double laneGap(int span, int previous, int next, double age) {
  const double entry = age * (span + previous) - previous;
  const double exit = span - (1 - age) * (span + next);
  return entry < exit ? entry : exit;
}

// Minimum horizontal separation between a flying predecessor (width prevW, duration prevDur)
// launched elapsedMs ago and a new ribbon (width nextW, duration nextDur) launched now,
// over their shared on-screen interval [0, min(prevDur - elapsedMs, nextDur)].
constexpr double ribbonGap(int span, int prevW, double prevDur, int nextW, double nextDur, double elapsedMs) {
  if (prevDur <= 0.0 || nextDur <= 0.0)
    return static_cast<double>(span);
  const double prevRemain = prevDur - elapsedMs;
  if (prevRemain <= 0.0)
    return static_cast<double>(span);
  const double entry = elapsedMs * (span + prevW) / prevDur - prevW;
  const double overlap = prevRemain < nextDur ? prevRemain : nextDur;
  const double exit = (elapsedMs + overlap) * (span + prevW) / prevDur - prevW
                    - overlap * (span + nextW) / nextDur;
  return entry < exit ? entry : exit;
}
} // namespace Chat
