// Included after the shared portrait geometry in Board.cpp.
#ifdef PVZ_RELAY_ONLINE
extern "C" size_t pvz_chat_catalog(const char *, char *, size_t, bool);
#endif
#include "ChatEditor.h"
#include "ChatDisplay.h"
namespace Chat {
View::View(Board &b) : mApp(b.mApp), board(&b) {}
struct Message {
  uint64_t sender = 0;
  std::string label, body;
  bool emoji = false;
};
struct Pack {
  std::string id, path, label, cacheKey;
  int frames, fps;
};
struct Ribbon {
  std::string text, emoji, fallback, signature;
  Color color;
  int width = 0, emojiSize = 0, lane = 0; // lane: 0/1 for text; -1 for cross-dual-track big emoji
  bool isBigEmoji = false;
  uint64_t start = 0, duration = 7500;
};
struct State {
  LawnApp *owner = nullptr;
  bool open = false, focus = false, grid = false,
       snapshot = false;
  Board *board = nullptr;
  unsigned captures = 0;
  SDL_FingerID finger = 0;
  int dragY = 0, cell = -1;
  // Visual feedback only. HUD events never reach the widget hover tracker.
  int pointerX = -1, pointerY = -1, pressX = -1, pressY = -1;
  bool draggingGrid = false, draggingLog = false, moved = false;
  std::string pressedId;
  uint64_t self = 0, until[2]{}, nextCatalog = 0, noticeUntil = 0;
  bool escapeDown = false;
  int unread = 0, stage = 0;
  uint64_t match = 0;
  Rect viewport{};
  std::deque<Message> waiting;
  std::vector<Ribbon> flying;
  std::deque<Message> history, local;
  std::deque<bool> pending;
  Editor editor;
  uint64_t blinkStart = 0;
  Rect imeRect{};
  std::string notice, catalog;
  int page = 0, scroll = 0;
  std::vector<Pack> packs;
  std::list<std::pair<std::string, std::unique_ptr<GLImage>>> images;
  std::unique_ptr<SysFont> font;
};
static State s;
static void clearRibbons() {
  s.waiting.clear();
  s.flying.clear();
}
static void catalog(bool force) {
#ifdef PVZ_RELAY_ONLINE
#ifdef _WIN32
  const std::string dir =
      std::string(SDL_GetBasePath() ? SDL_GetBasePath() : "") +
      "cache/chat_emojis";
#elif defined(__ANDROID__)
  auto pref = SDL_GetPrefPath("io.github.wszqkzqk", "PvZPortable");
  if (!pref)
    return;
  const std::string dir = std::string(pref) + "chat_emojis";
  SDL_free(pref);
#else
  const auto dir = GetAppDataPath("chat_emojis");
#endif
  std::string list(262144, 0);
  list.resize(pvz_chat_catalog(dir.c_str(), list.data(), list.size(), force));
  if (!force && list == s.catalog && (!s.packs.empty() || list.empty()))
    return;
  s.catalog = list;
  if (force)
    s.images.clear();
  s.packs.clear();
  std::istringstream input(list);
  std::string line;
  std::getline(input, line);
  while (std::getline(input, line)) {
    Pack p;
    std::string hash;
    std::istringstream row(line);
    if (row >> p.id >> hash >> p.frames >> p.fps && p.frames > 0 && p.fps >= 0 &&
        row.get() == '\t' && std::getline(row, p.label, '\t')) {
      std::getline(row, p.path);
      p.cacheKey = p.id + " " + hash + " " + p.path;
      s.packs.push_back(std::move(p));
    }
  }
  s.page = std::min(s.page, std::max(0, int(s.packs.size()) - 1) / 12);
#endif
}
void Start() { catalog(false); }
static std::deque<std::string> pactNotices;
static uint64_t pactUntil = 0;
void Reset() {
  pactNotices.clear();
  pactUntil = 0;
  if (s.owner) Close(*s.owner);
  s = State{};
}
static bool online(View b) {
  return b.mApp->mRelay && b.mApp->mRelay->IsRoom();
}
static void blur() {
  if (s.focus && s.owner)
    s.owner->StopTextInput();
  s.focus = false;
  s.editor.mCompositionText.clear();
  s.editor.compositionCaret = 0;
  s.imeRect = {};
}
void Close(View b) {
  if (s.owner != b.mApp)
    return;
  blur();
  s.escapeDown = false;
  s.owner = nullptr;
  s.board = nullptr;
  s.captures = 0;
  s.open = s.grid = false;
  s.unread = 0;
  clearRibbons();
  s.local.clear();
  s.until[0] = s.until[1] = 0;
  s.noticeUntil = 0;
  s.images.clear();
  s.font.reset();
  s.editor = {};
  s.scroll = 0;
}
static void append(std::deque<Message> &q, Message m) {
  if (q.size() >= 50)
    q.pop_front();
  if (!s.snapshot && s.owner && s.owner->mClientSettings.mShowInGameChat) {
    if (!s.open)
      s.unread = std::min(99, s.unread + 1);
    if (s.owner->mClientSettings.mChatDanmakuEnabled) {
      if (s.waiting.size() >= 16)
        s.waiting.pop_front();
      s.waiting.push_back(m);
    }
  }
  q.push_back(std::move(m));
}
void Pact(LawnApp& app, uint64_t sender, std::string_view player, std::string_view id, int tier, bool local) {
  std::string effect = RelayDraftUi::FormatPersonalCorruptionText(app,id,tier);
  const int idx = FindEnemyHex(id);
  if (idx >= 0) {
    const auto& def = EnemyHexDefinitions[idx];
    const auto name = app.GetString(def.nameKey,def.name);
    effect = std::vformat(app.GetString("RELAY_CORRUPT_PACT_TRAIT","zombies gain {}"),std::make_format_args(name));
  } else if (auto pos=effect.find(": ");pos!=std::string::npos) effect.erase(0,pos+2);
  auto text = local || sender == s.self
    ? std::vformat(app.GetString("RELAY_CORRUPT_PACT_SELF","You made a pact. Team effect: {}"),std::make_format_args(effect))
    : std::vformat(app.GetString("RELAY_CORRUPT_PACT_OTHER","{} chose a pact. Team effect: {}"),std::make_format_args(player,effect));
  append(local ? s.local : s.history, Message{0,app.GetString("RELAY_CORRUPT_PACT_SYSTEM","System"),text,false});
  if (local || !s.snapshot) pactNotices.push_back(text);
}
static std::string decodeHexName(std::string_view hex) {
  if (hex.empty() || hex == "-" || (hex.size() & 1) != 0) return {};
  std::string out;
  out.reserve(hex.size() / 2);
  auto nib = [](char c) -> int {
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
  };
  for (size_t i = 1; i < hex.size(); i += 2) {
    int a = nib(hex[i - 1]), b = nib(hex[i]);
    if (a < 0 || b < 0) return {};
    out.push_back(char(16 * a + b));
  }
  return out;
}
void SystemNotice(LawnApp& app, std::string_view payload) {
  std::string text;
  if (payload == "cloud_detached") {
    text = app.GetString("RELAY_KICK_VOTE_NOTICE_CLOUD_DETACHED",
      "Roster changed. Cloud save has been detached for this match; your original save is unaffected.");
  } else {
    const auto c1 = payload.find(':');
    const auto c2 = c1 == std::string_view::npos ? std::string_view::npos : payload.find(':', c1 + 1);
    if (c1 == std::string_view::npos || c2 == std::string_view::npos) return;
    const auto event = payload.substr(0, c1);
    const auto seatStr = payload.substr(c1 + 1, c2 - c1 - 1);
    int seat = 0;
    for (char ch : seatStr) {
      if (ch < '0' || ch > '9') return;
      seat = seat * 10 + (ch - '0');
    }
    std::string name = decodeHexName(payload.substr(c2 + 1));
    if (name.empty()) name = app.GetString("RELAY_ROOM_DEFAULT_PLAYER", "Player");
    if (event == "kick_vote_pass") {
      text = std::vformat(app.GetString("RELAY_KICK_VOTE_NOTICE_PASS",
        "Seat {} ({}) was voted out of the match. Gameplay continues."),
        std::make_format_args(seat, name));
    } else if (event == "kick_vote_fail") {
      text = std::vformat(app.GetString("RELAY_KICK_VOTE_NOTICE_FAIL",
        "Vote to remove Seat {} ({}) did not pass. Continuing to wait."),
        std::make_format_args(seat, name));
    } else if (event == "kick_vote_cancel") {
      text = std::vformat(app.GetString("RELAY_KICK_VOTE_NOTICE_CANCEL",
        "Seat {} ({}) reconnected. Kick vote cancelled."),
        std::make_format_args(seat, name));
    } else if (event == "coop_migrated_watch") {
      text = std::vformat(app.GetString("RELAY_KICK_VOTE_NOTICE_COOP_WATCH",
        "1P left the match. {} has been moved to a spectator seat."),
        std::make_format_args(name));
    } else {
      return;
    }
  }
  append(s.history, Message{0, app.GetString("RELAY_CORRUPT_PACT_SYSTEM", "System"), text, false});
  if (!s.snapshot) pactNotices.push_back(text);
}
void DrawPacts(Graphics* g) {
  if (pactNotices.empty() || !gLawnApp) return;
  const auto now=SDL_GetTicks();
  if (pactUntil && now>=pactUntil) {
    pactNotices.pop_front();
    pactUntil=0;
    if (pactNotices.empty()) return;
  }
  if (!pactUntil) pactUntil=now+4200;
  const int width=gLawnApp->mWidth;
  g->SetColor(Color(42,19,28,240));
  g->FillRect(0,0,width,52);
  PvzpDrawStringWrapped(g,pactNotices.front(),Rect(10,4,width-20,46),RelaySlateUi::BodyFont(),Color(255,226,161),DS_ALIGN_CENTER);
}
bool Receive(std::string_view line) {
  if (!line.starts_with("CHAT_"))
    return false;
  std::istringstream in{std::string(line)};
  std::string op, kind, data;
  in >> op;
  if (op == "CHAT_SELF") {
    in >> s.self;
    clearRibbons();
    s.history.clear();
    s.pending.clear();
    s.snapshot = true;
    s.unread = 0;
    s.scroll = 0;
    s.until[0] = s.until[1] = 0;
  } else if (op == "CHAT_END")
    s.snapshot = false;
  else if (op == "CHAT_MSG") {
    Message m;
    uint64_t id, time;
    if (!(in >> id >> m.sender >> m.label >> kind >> data >> time) ||
        data.size() > 1152)
      return true;
    m.emoji = kind == "emoji";
    if (m.emoji)
      m.body = data;
    else {
      for (size_t i = 1; i < data.size(); i += 2) {
        auto nib = [](char c) {
          return c >= '0' && c <= '9'   ? c - '0'
                 : c >= 'a' && c <= 'f' ? c - 'a' + 10
                                        : -1;
        };
        int a = nib(data[i - 1]), b = nib(data[i]);
        if (a < 0 || b < 0)
          return true;
        m.body += char(16 * a + b);
      }
    }
    append(s.history, std::move(m));
  } else if (!s.pending.empty()) {
    bool e = s.pending.front();
    s.pending.pop_front();
    uint64_t ms;
    if (op == "CHAT_REJECTED" && in >> kind >> ms) {
      s.until[e] = SDL_GetTicks() + ms;
      if (kind == "MUTED" || kind == "WINDOW")
        s.until[!e] = s.until[e];
      s.notice = kind;
      s.noticeUntil = SDL_GetTicks() + 2500;
    }
  }
  return true;
}
static void send(View b, const std::string *id = nullptr) {
  bool e = id != nullptr;
  auto now = SDL_GetTicks();
  if (now < s.until[e] ||
      (!e && s.editor.mInputText.find_first_not_of(" \t") == std::string::npos))
    return;
  std::string body = e ? *id : s.editor.mInputText;
  if (online(b)) {
    if (!b.mApp->mRelay->IsRoomConnected())
      return;
    std::string cmd = e ? "CHAT emoji " + body : "CHAT text ";
    if (!e)
      for (unsigned char c : body)
        cmd += std::format("{:02x}", c);
    b.mApp->mRelay->SendRoomCommand(cmd);
    s.pending.push_back(e);
  } else {
    if (!e) {
      for (auto word : {"代开发票", "加群刷单"})
        if (body.find(word) != std::string::npos) {
          s.notice = "BLOCKED";
          s.noticeUntil = now + 2500;
          return;
        }
      for (std::string word : {"傻逼", "fuck"}) {
        for (;;) {
          auto lower = body;
          for (char &c : lower)
            if (c >= 'A' && c <= 'Z')
              c += 32;
          auto i = lower.find(word);
          if (i == std::string::npos)
            break;
          body.replace(i, word.size(), "***");
        }
      }
    }
    std::string name = b.mApp->mPlayerInfo ? b.mApp->mPlayerInfo->mName : "";
    if (name.find_first_not_of(" \t\r\n") == name.npos)
      name = b.mApp->GetString("RELAY_ROOM_DEFAULT_PLAYER", "Player");
    append(s.local, {0, name, body, e});
  }
  s.until[e] = now + (e ? 5000 : 3000);
  if (!e)
    s.editor = {};
  s.scroll = 0;
}
static void resetBlink() { s.blinkStart = SDL_GetTicks(); }
static bool keyboard(const SDL_Event &ev) {
  if (!s.focus || !s.owner)
    return false;
  if (!s.owner->mClientSettings.mShowInGameChat) {
    s.open = false;
    blur();
    return false;
  }
  if (s.owner->HasVisibleDialog() || ev.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
    blur();
    return false;
  }
  auto &e = s.editor;
  switch (ev.type) {
  case SDL_EVENT_TEXT_EDITING:
    e.mCompositionText = ev.edit.text ? ev.edit.text : "";
    e.compositionCaret =
        ev.edit.start < 0 ? e.mCompositionText.size()
                          : Sexy::UTF8ByteOffsetForCodePoint(e.mCompositionText,
                                                             ev.edit.start);
    resetBlink();
    return true;
  case SDL_EVENT_TEXT_INPUT:
    if (ev.text.text)
      e.commit(ev.text.text);
    resetBlink();
    return true;
  case SDL_EVENT_KEY_UP:
    return true;
  case SDL_EVENT_KEY_DOWN:
    // SDL has already offered these keys to the native IME.
    if (!e.mCompositionText.empty())
      return true;
    switch (ev.key.key) {
    case SDLK_ESCAPE:
      s.escapeDown = true;
      s.open = s.grid = false;
      blur();
      break;
    case SDLK_LEFT:
      e.left();
      break;
    case SDLK_RIGHT:
      e.right();
      break;
    case SDLK_HOME:
      e.mCursorPos = 0;
      break;
    case SDLK_END:
      e.mCursorPos = e.mInputText.size();
      break;
    case SDLK_BACKSPACE:
      e.backspace();
      break;
    case SDLK_DELETE:
      e.eraseNext();
      break;
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
      send(*s.owner);
      break;
    default:
      break;
    }
    resetBlink();
    return true;
  default:
    return false;
  }
}
struct Layout {
  Rect entry, panel, input, send, toggle, refresh, close, grid, log, danmaku;
  Rect pageButton(int direction) const {
    return {grid.mX + (direction < 0 ? 12 : 202), grid.mY + 174, 54, 21};
  }
  Rect icon(int i) const {
    return {grid.mX + 24 + i % 4 * 56, grid.mY + 10 + i / 4 * 56, 52, 52};
  }
};
static Layout layout(View b) {
  auto bounds = GetBattleChatBounds(*b.mApp, b.board);
  int top = std::max(bounds.safe.mY, bounds.bankBottom) + 9;
  int bottom = bounds.entry.mY + bounds.entry.mHeight;
  int x = bounds.entry.mX, y = bottom - 44;
  return {bounds.entry,
          {x, top, 268, bottom - top},
          {x + 50, y, 146, 36},
          {x + 202, y, 58, 36},
          {x + 8, y, 36, 36},
          {x + 194, top, 36, 32},
          {x + 230, top, 36, 32},
          {x, y - 202, 268, 196},
          {x + 8, top + 36, 252, y - top - 40},
          {x + 101, top + 2, 91, 31}};
}
static bool isChatActive(LawnApp *app, Board *board) {
  if (!app || !app->mClientSettings.mShowInGameChat || app->HasVisibleDialog() ||
      app->IsLeavingRelayRoom())
    return false;
  if (board) {
    if (app->mBoard != board || PlantStatusView::IsBoardDetailPanelOpen(*board))
      return false;
    if (app->IsRelayRoomMatch()) {
      return app->mRelay &&
             app->mRelay->GetRoom().finish == RelayClient::FinishKind::None &&
             (app->mGameScene == SCENE_PLAYING || app->mGameScene == SCENE_LEVEL_INTRO);
    }
    return app->mGameScene == SCENE_PLAYING;
  }
  return app->mCoopStageWidget && !app->mCoopStageWidget->ChatMenuOpen() &&
         !PlantStatusView::IsCoopDetailPanelOpen(app->mCoopStageWidget.get()) &&
         app->mRelay && app->mRelay->GetRoom().phase != 'W' &&
         app->mRelay->GetRoom().phase != 'X' &&
         app->mRelay->GetRoom().finish == RelayClient::FinishKind::None;
}
bool Hit(View b, int x, int y) {
  if (!b.mApp || s.owner != b.mApp || s.board != b.board ||
      !isChatActive(b.mApp, b.board))
    return false;
  auto l = layout(b);
  return (s.open ? l.panel : l.entry).Contains(x, y);
}
bool IsOpen() { return s.open; }
bool Captured() { return s.captures != 0; }
static void scroll(View b, bool grid, int delta) {
  if (grid)
    s.page = std::clamp(s.page + delta, 0,
                        std::max(0, int(s.packs.size()) - 1) / 12);
  else
    s.scroll = std::clamp(
        s.scroll + delta, 0,
        std::max(0, int((online(b) ? s.history : s.local).size()) - 1));
}
static Rect inputArea(Rect r) {
  return {r.mX + 6, r.mY + 3, r.mWidth - 12, r.mHeight - 6};
}
static Sexy::_Font *inputFont() {
  if (auto *f = RelaySlateUi::HeadingFont())
    return f;
  return s.font ? static_cast<Sexy::_Font *>(s.font.get())
                : Sexy::FONT_CONTINUUMBOLD14;
}
static void down(View b, const Layout &l, int x, int y) {
  s.draggingGrid = s.draggingLog = s.moved = false;
  s.cell = -1;
  s.dragY = y;
  if (!s.open) {
    s.grid = false;
    s.open = true;
    s.unread = 0;
    return;
  }
  if (l.input.Contains(x, y)) {
    s.grid = false;
    auto &e = s.editor;
    e.place(x - inputArea(l.input).mX, [](std::string_view part) {
      return inputFont()->StringWidth(part);
    });
    if (!s.focus) {
      s.focus = true;
      if (b.mApp->StartTextInput(e.mInputText))
        e.mCursorPos = e.mInputText.size();
    }
    resetBlink();
    return;
  }
  blur();
  if (!l.panel.Contains(x, y) || l.close.Contains(x, y))
    s.open = s.grid = false;
  else if (l.danmaku.Contains(x, y)) {
    auto &settings = b.mApp->mClientSettings;
    settings.mChatDanmakuEnabled = !settings.mChatDanmakuEnabled;
    clearRibbons();
    settings.SaveDisplayOptions();
  } else if (l.refresh.Contains(x, y))
    catalog(true);
  else if (l.toggle.Contains(x, y)) {
    s.grid = !s.grid;
    if (s.grid && s.packs.empty())
      catalog(true);
  }
  else if (l.send.Contains(x, y))
    send(b);
  else if (s.grid && l.grid.Contains(x, y)) {
    if (s.packs.empty()) {
      catalog(true);
      return;
    }
    for (int direction : {-1, 1}) {
      if (l.pageButton(direction).Contains(x, y)) {
        scroll(b, true, direction);
        return;
      }
    }
    s.draggingGrid = true;
    for (int i = 0; i < 12; ++i) {
      int n = s.page * 12 + i;
      if (n < int(s.packs.size()) && l.icon(i).Contains(x, y)) {
        s.cell = i;
        s.pressedId = s.packs[n].id;
        break;
      }
    }
  } else if (s.grid)
    s.grid = false;
  else
    s.draggingLog = l.log.Contains(x, y);
}
// SDL may deliver both the native finger and its synthesized mouse stream,
// in either order. Capture both, but perform the gesture only once.
bool Event(const SDL_Event &ev) {
  if (ev.type == SDL_EVENT_WINDOW_FOCUS_LOST)
    s.escapeDown = false;
  if (s.escapeDown && (ev.type == SDL_EVENT_KEY_UP || ev.type == SDL_EVENT_KEY_DOWN) &&
      ev.key.key == SDLK_ESCAPE) {
    s.escapeDown = ev.type == SDL_EVENT_KEY_DOWN;
    return true;
  }
  if (ev.type == SDL_EVENT_WINDOW_RESIZED ||
      ev.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED ||
      ev.type == SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED)
    s.imeRect = {};
  if (ev.type == SDL_EVENT_WINDOW_FOCUS_LOST)
    s.captures = 0;
  auto app = s.owner;
  if (!app || !app->mWidgetManager)
    return keyboard(ev);
  View b(*app);
  b.board = s.board;
  bool active = isChatActive(app, b.board);
  if (!active) {
    blur();
    s.open = s.grid = false;
    if (!Captured())
      return false;
  }
  if (active && s.open && !s.focus && ev.type == SDL_EVENT_KEY_DOWN &&
      ev.key.key == SDLK_ESCAPE) {
    s.escapeDown = true;
    s.open = s.grid = false;
    return true;
  }
  bool press = false, release = false, wheel = false;
  unsigned source = 1;
  float wx, wy;
  switch (ev.type) {
  case SDL_EVENT_FINGER_DOWN:
  case SDL_EVENT_FINGER_UP:
  case SDL_EVENT_FINGER_MOTION:
  case SDL_EVENT_FINGER_CANCELED: {
    if (ev.tfinger.touchID == SDL_MOUSE_TOUCHID)
      return false;
    source = 4;
    if ((s.captures & source) && ev.tfinger.fingerID != s.finger)
      return true;
    press = ev.type == SDL_EVENT_FINGER_DOWN;
    release =
        ev.type == SDL_EVENT_FINGER_UP || ev.type == SDL_EVENT_FINGER_CANCELED;
    int w, h;
#ifndef __SWITCH__
    if (!SDL_GetWindowSize(app->mWindow.get(), &w, &h))
#else
    if (!SDL_GetWindowSize(SDL_GetWindowFromID(ev.tfinger.windowID), &w, &h))
#endif
      return false;
    wx = ev.tfinger.x * w;
    wy = ev.tfinger.y * h;
    break;
  }
  case SDL_EVENT_MOUSE_BUTTON_DOWN:
  case SDL_EVENT_MOUSE_BUTTON_UP:
    if (ev.button.which == SDL_TOUCH_MOUSEID)
      source = 2;
    press = ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
    release = !press;
    wx = ev.button.x;
    wy = ev.button.y;
    break;
  case SDL_EVENT_MOUSE_MOTION:
    if (ev.motion.which == SDL_TOUCH_MOUSEID)
      source = 2;
    wx = ev.motion.x;
    wy = ev.motion.y;
    break;
  case SDL_EVENT_MOUSE_WHEEL:
    wheel = true;
    wx = ev.wheel.mouse_x;
    wy = ev.wheel.mouse_y;
    break;
  default:
    return keyboard(ev);
  }
  auto [x, y] = app->mWidgetManager->MapWindowPoint(wx, wy);
  s.pointerX = x;
  s.pointerY = release && source != 1 ? -1 : y;
  if (press && !Captured()) {
    s.pressX = x;
    s.pressY = y;
  }
  if (!active) {
    if (release)
      s.captures &= ~source;
    return true;
  }
  auto l = layout(b);
  bool hit = (s.open ? l.panel : l.entry).Contains(x, y);
  if (wheel) {
    if (!hit)
      return false;
    int dy = ev.wheel.integer_y;
    if (ev.wheel.direction == SDL_MOUSEWHEEL_FLIPPED)
      dy = -dy;
    if (s.open && dy)
      scroll(b, s.grid, s.grid ? (dy > 0 ? -1 : 1) : dy);
    return true;
  }
  if (press) {
    if (!Captured() && !hit && !b.board && app->mCoopStageWidget->ObserverControlAt(x, y)) {
      blur();
      return false;
    }
    if (!Captured() && (!hit && (!s.open || app->mWidgetManager->mDownButtons)))
      return false;
    if (source == 4)
      s.finger = ev.tfinger.fingerID;
    if (!Captured())
      down(b, l, x, y);
    s.captures |= source;
    return true;
  }
  if (!(s.captures & source))
    return !release &&
           (Captured() || (hit && !app->mWidgetManager->mDownButtons));
  int dy = y - s.dragY;
  if (ev.type == SDL_EVENT_FINGER_CANCELED) {
    s.captures &= ~(2u | 4u);
    s.moved = true;
    return true;
  }
  if (s.draggingGrid && !s.moved && std::abs(dy) >= 18) {
    scroll(b, true, dy < 0 ? 1 : -1);
    s.moved = true;
  } else if (s.draggingLog && std::abs(dy) >= 22) {
    scroll(b, false, dy / 22);
    s.dragY = y;
  }
  if (release) {
    s.captures &= ~source;
    if (!Captured() && s.open && s.grid && !s.moved && s.cell >= 0 &&
        l.icon(s.cell).Contains(x, y) && SDL_GetTicks() >= s.until[1]) {
      send(b, &s.pressedId);
      s.grid = false;
    }
  }
  return true;
}
void Draw(View b, Graphics *g) {
  auto app = b.mApp;
  if (!app || !app->mClientSettings.mShowInGameChat) {
    Close(b);
    return;
  }
  const auto bounds = GetBattleChatBounds(*app, b.board);
  const auto match = online(b) ? app->mRelay->GetRoom().match : 0;
  const int stage = online(b) ? app->mRelay->GetRoom().stage.index : 0;
  if (s.board != b.board || s.match != match || s.stage != stage ||
      s.viewport.mWidth != bounds.viewport.mWidth || !app->mClientSettings.mChatDanmakuEnabled)
    clearRibbons();
  s.match = match;
  s.stage = stage;
  s.viewport = bounds.viewport;
  Graphics hud(*g);
  hud.SetDrawMode(Graphics::DRAWMODE_NORMAL);
  hud.SetColorizeImages(false);
  hud.SetColor(Color::White);
  g = &hud;
  auto now = SDL_GetTicks();
  s.owner = b.mApp;
  s.board = b.board;
  if (now >= s.nextCatalog) {
    Start();
    s.nextCatalog = now + 750;
  }
  if (!s.font && (s.open || !(online(b) ? s.history : s.local).empty())) {
    for (auto path :
         {"data/zh-CN-font.ttf", "zh-CN-font.ttf", "local/zh-CN-font.ttf",
          "../../../local/zh-CN-font.ttf", "data/chat.ttf"}) {
      s.font = SysFont::Load(app, path, 15, true, false, false, false);
      if (s.font)
        break;
    }
  }
  auto l = layout(b);
  auto &q = online(b) ? s.history : s.local;
  auto fill = [&](Rect r, Color c, int radius = 5) {
    BattleHud::DrawBeveledRect(g, r.mX, r.mY, r.mWidth, r.mHeight, radius, c);
  };
  auto inset = [](Rect r, int n) {
    return Rect(r.mX + n, r.mY + n, r.mWidth - 2 * n, r.mHeight - 2 * n);
  };
  const Color ink(38, 23, 12), wood(140, 90, 50), shade(74, 43, 19),
      hollow(43, 28, 18);
  const Color gold(255, 215, 94), ivory(255, 246, 210), mint(158, 242, 91);
  auto hovered = [&](Rect r) { return r.Contains(s.pointerX, s.pointerY); };
  auto pressed = [&](Rect r) {
    return Captured() && r.Contains(s.pressX, s.pressY) && hovered(r);
  };
  // Leave all relief inside the HUD bounds. The dialog's normal content
  // insets are wider than the available eight pixels.
  auto relief = [&](Rect r, int edge, int lip, Color border, Color light,
                    Color dark, Color face) {
    fill(r, border);
    auto rail = inset(r, edge);
    fill(rail, dark);
    rail.mWidth -= lip;
    rail.mHeight -= lip;
    fill(rail, light);
    fill(inset(r, edge + lip), face);
  };
  auto frame = [&](Rect r) {
    relief(r, 3, 5, ink, wood, shade, hollow);
    auto inner = inset(r, 8);
    fill(inner, Color(21, 12, 6));
    fill({inner.mX + 2, inner.mY + 2, inner.mWidth - 2, inner.mHeight - 2},
         hollow);
    // Split highlights on the wooden rails.
    for (int dy : {12, r.mHeight / 2 + 7}) {
      fill({r.mX + 4, r.mY + dy, 2, 18}, Color(183, 123, 67), 1);
      fill({r.mX + r.mWidth - 6, r.mY + dy + 8, 2, 12}, ink, 1);
    }
  };
  // DrawStoneButton tiles at native size. Fit its three slices exactly
  // to the smaller chat controls, including their pressed variants.
  auto stone = [&](Rect r, bool down) {
    auto left = down ? Sexy::IMAGE_BUTTON_DOWN_LEFT : Sexy::IMAGE_BUTTON_LEFT;
    auto middle =
        down ? Sexy::IMAGE_BUTTON_DOWN_MIDDLE : Sexy::IMAGE_BUTTON_MIDDLE;
    auto right =
        down ? Sexy::IMAGE_BUTTON_DOWN_RIGHT : Sexy::IMAGE_BUTTON_RIGHT;
    if (down) {
      ++r.mY;
      --r.mHeight;
    }
    int cap = r.mWidth / 3;
    g->DrawImage(left, r.mX, r.mY, cap, r.mHeight);
    g->DrawImage(middle, r.mX + cap, r.mY, r.mWidth - 2 * cap, r.mHeight);
    g->DrawImage(right, r.mX + r.mWidth - cap, r.mY, cap, r.mHeight);
  };
  auto ui = [&](Rect r, const std::string &str, Sexy::_Font *font, Color color,
                bool center = false, int pad = 4) {
    Graphics d(*g);
    d.mClipRect = r.Intersection(g->mClipRect);
    d.SetFont(font);
    int w = font->StringWidth(str), ascent = font->GetAscent();
    int x = center ? r.mX + r.mWidth / 2 : r.mX + pad;
    int baseline = r.mY + (r.mHeight - ascent / 6 - 1 + ascent) / 2 - 4;
    float scale = std::min(1.f, float(r.mWidth - 2 * pad) / std::max(1, w));
    if (scale < 1)
      d.SetScale(scale, scale, float(x), float(baseline - ascent / 2));
    if (center)
      x -= w / 2;
    if (font != FONT_DWARVENTODCRAFT18GREENINSET &&
        font != FONT_DWARVENTODCRAFT18BRIGHTGREENINSET) {
      d.SetColor(Color::Black);
      d.DrawString(str, x + 1, baseline + 1);
    }
    d.SetColor(color);
    d.DrawString(str, x, baseline);
  };
  auto text = [&](Rect r, const std::string &str, Color col,
                  bool center = false) {
    auto font = inputFont();
    int x = r.mX + (center ? (r.mWidth - font->StringWidth(str)) / 2 : 4);
    int y = r.mY + r.mHeight / 2 + 6;
    Graphics clipped(*g);
    clipped.mClipRect = r.Intersection(g->mClipRect);
    auto clip = clipped.mClipRect;
    font->DrawString(&clipped, x + 1, y + 1, str, Color(0, 0, 0, col.mAlpha),
                     clip);
    font->DrawString(&clipped, x, y, str, col, clip);
  };
  auto disk = [&](int x, int y, int radius, Color c) {
    for (int i = -radius; i <= radius; ++i) {
      int dx = int(std::sqrt(radius * radius - i * i));
      fill({x - dx, y + i, 2 * dx + 1, 1}, c, 0);
    }
  };
  auto stroke = [&](int x, int y, int u, int v, Color c) {
    Graphics d(*g);
    d.SetColor(c);
    for (int i = -1; i <= 1; ++i) {
      if (std::abs(u - x) >= std::abs(v - y))
        d.DrawLineAA(x, y + i, u, v + i);
      else
        d.DrawLineAA(x + i, y, u + i, v);
    }
  };
  auto arc = [&](int x, int y, int radius, int start, int end, Color c) {
    for (int i = start; i < end; ++i) {
      auto px = [&](int j) {
        return x + int(std::round(radius * cos(j * 0.26179939)));
      };
      auto py = [&](int j) {
        return y + int(std::round(radius * sin(j * 0.26179939)));
      };
      stroke(px(i), py(i), px(i + 1), py(i + 1), c);
    }
  };
  auto ensureEmojiLoaded = [&](const std::string &id, std::string *outLabel = nullptr) -> bool {
    for (auto &p : s.packs) {
      if (p.id != id)
        continue;
      if (outLabel && !p.label.empty())
        *outLabel = p.label;
      if (p.path.empty())
        return false;
      auto it =
          std::find_if(s.images.begin(), s.images.end(),
                       [&](auto &item) { return item.first == p.cacheKey; });
      if (it == s.images.end()) {
        if (s.images.size() >= 24)
          s.images.pop_back();
        s.images.emplace_front(
            p.cacheKey, std::unique_ptr<GLImage>(app->GetImage(p.path)));
      } else
        s.images.splice(s.images.begin(), s.images, it);
      auto img = s.images.front().second.get();
      return img && img->GetWidth() == 128 * p.frames && img->GetHeight() == 128;
    }
    return false;
  };
  auto icon = [&](Rect r, const std::string &id, int alpha = 255, const Ribbon *ribbon = nullptr) {
    std::string label = id;
    for (auto &p : s.packs)
      if (p.id == id) {
        if (!p.label.empty())
          label = p.label;
        if (p.path.empty())
          break;
        auto it =
            std::find_if(s.images.begin(), s.images.end(),
                         [&](auto &item) { return item.first == p.cacheKey; });
        if (it == s.images.end()) {
          if (s.images.size() >= 24)
            s.images.pop_back();
          s.images.emplace_front(
              p.cacheKey, std::unique_ptr<GLImage>(app->GetImage(p.path)));
        } else
          s.images.splice(s.images.begin(), s.images, it);
        auto img = s.images.front().second.get();
        if (img && img->GetWidth() == 128 * p.frames &&
            img->GetHeight() == 128) {
          Graphics draw(*g);
          draw.SetLinearBlend(true);
          draw.SetColorizeImages(true);
          draw.SetColor(Color(255, 255, 255, alpha));
          const int frameIndex = p.frames <= 1 || p.fps <= 0 ? 0 :
              int((ribbon ? now - ribbon->start : now) * p.fps / 1000 % p.frames);
          draw.DrawImage(img, r, Rect(frameIndex * 128, 0, 128, 128));
          return true;
        }
        break;
      }
    if (ribbon)
      return false;
    label = "[" + label + "]";
    Rect area = r;
    std::vector<std::string> lines;
    std::string part;
    for (size_t i = 0; i < label.size();) {
      size_t j = i + 1;
      while (j < label.size() && (label[j] & 0xc0) == 0x80)
        ++j;
      auto ch = label.substr(i, j - i);
      if (inputFont()->StringWidth(part + ch) > area.mWidth) {
        lines.push_back(part);
        part.clear();
      }
      part += ch;
      i = j;
    }
    lines.push_back(part);
    int count = std::min(area.mHeight / 16, int(lines.size()));
    for (int i = 0; i < count; ++i)
      text({area.mX, area.mY + area.mHeight / 2 - count * 8 + 16 * i, area.mWidth, 16},
           lines[i], Color(255, 235, 183, alpha), true);
    return false;
  };
  auto cd = [&](int i) {
    return now < s.until[i]
               ? std::to_string((s.until[i] - now + 999) / 1000) + "s"
               : std::string{};
  };
  if (!s.open) {
    auto r = l.entry;
    stone(r, false);
    int x = r.mX + 24, y = r.mY + 22;
    fill({x - 14, y - 10, 28, 21}, Color(20, 13, 7));
    fill({x - 11, y - 7, 22, 15}, hovered(r) ? gold : ivory);
    for (int i = 0; i < 6; ++i) {
      fill({x - 8, y + 10 + i, 9 - i, 1}, Color(20, 13, 7), 0);
      fill({x - 5, y + 7 + i, 6 - i, 1}, hovered(r) ? gold : ivory, 0);
    }
    for (int dx : {-6, 0, 6})
      disk(x + dx, y, 2, ink);
    if (s.unread) {
      int bx = r.mX + 39, by = r.mY + 8;
      disk(bx + 1, by + 2, 12, ink);
      disk(bx, by, 12, Color::White);
      disk(bx, by, 10, Color(226, 32, 19));
      ui({bx - 10, by - 10, 20, 22}, std::to_string(s.unread),
         RelaySlateUi::SmallBoldFont(), Color::White, true, 1);
    }
  } else {
    frame(l.panel);
    int x = l.panel.mX, y = l.panel.mY;
    relief({x + 6, y + 3, 256, 31}, 2, 3, ink, Color(163, 100, 49), shade,
           Color(91, 53, 26));
    ui({x + 10, y + 2, 89, 30},
       now < s.noticeUntil
           ? (s.notice == "MUTED"
                  ? app->GetString("RELAY_CHAT_MUTED", "Muted")
                  : app->GetString("RELAY_CHAT_BLOCKED", "Not sent"))
           : (online(b) ? app->GetString("RELAY_CHAT_TEAM", "Team chat")
                        : app->GetString("RELAY_CHAT_LOCAL", "In-game chat")),
       RelaySlateUi::HeadingFont(), ivory);
    auto tool = [&](Rect r, bool close) {
      bool down = pressed(r);
      Rect body(r.mX + 1, r.mY + 4, 31, 28);
      stone(body, down);
      for (int shadow : {1, 0}) {
        int cx = body.mX + 15 + shadow, cy = body.mY + 13 + shadow + int(down);
        Color paint = shadow ? Color(0, 0, 0) : hovered(r) ? gold : ivory;
        if (close) {
          stroke(cx - 5, cy - 5, cx + 5, cy + 5, paint);
          stroke(cx - 5, cy + 5, cx + 5, cy - 5, paint);
        } else {
          arc(cx, cy, 6, 1, 21, paint);
          stroke(cx + 5, cy - 4, cx + 5, cy - 9, paint);
          stroke(cx + 5, cy - 4, cx, cy - 4, paint);
        }
      }
    };
    stone(l.danmaku, pressed(l.danmaku));
    ui(l.danmaku, app->mClientSettings.mChatDanmakuEnabled
                       ? app->GetString("RELAY_CHAT_DANMAKU_ON", "Danmaku:On")
                       : app->GetString("RELAY_CHAT_DANMAKU_OFF", "Danmaku:Off"),
       RelaySlateUi::BodyFont(),
       app->mClientSettings.mChatDanmakuEnabled ? gold : RelaySlateUi::Colors::MutedLightText,
       true, 5);
    tool(l.refresh, false);
    tool(l.close, true);
    bool smiling = s.grid || pressed(l.toggle);
    stone(l.toggle, smiling);
    int cx = l.toggle.mX + 18, cy = l.toggle.mY + 17 + int(smiling);
    disk(cx + 1, cy + 1, 12, Color(0, 0, 0));
    disk(cx, cy, 12, ink);
    disk(cx, cy, 10, Color(233, 146, 25));
    disk(cx, cy - 1, 9,
         hovered(l.toggle) || smiling ? Color(255, 240, 111) : gold);
    for (int dx : {-4, 4})
      fill({cx + dx - 1, cy - 5, 3, 5}, ink, 1);
    arc(cx, cy, 6, 2, 10, ink);
    fill(l.input, Color(177, 115, 65));
    fill({l.input.mX, l.input.mY, l.input.mWidth, l.input.mHeight - 1},
         Color(22, 12, 6));
    fill(inset(l.input, 2), Color(57, 35, 20));
    auto &e = s.editor;
    auto area = inputArea(l.input);
    auto font = inputFont();
    std::string input = e.mInputText;
    input.insert(e.mCursorPos, e.mCompositionText);
    auto prefix = [&](size_t pos) {
      return font->StringWidth(std::string_view(input).substr(0, pos));
    };
    int caret = prefix(e.mCursorPos + e.compositionCaret);
    e.reveal(caret, area.mWidth - 2, font->StringWidth(input));
    int origin = area.mX - e.mScrollOffsetX;
    int baseline = area.mY + area.mHeight / 2 + 6;
    Graphics field(*g);
    field.mClipRect = area.Intersection(g->mClipRect);
    if (input.empty() && !s.focus)
      ui(l.input, app->GetString("RELAY_CHAT_HINT", "Tap to type..."),
         RelaySlateUi::BodyFont(), Color(226, 201, 161), false, 6);
    else {
      font->DrawString(&field, origin + 1, baseline + 1, input, Color::Black,
                       field.mClipRect);
      font->DrawString(&field, origin, baseline, input, ivory, field.mClipRect);
    }
    if (!e.mCompositionText.empty()) {
      int start = prefix(e.mCursorPos);
      field.SetColor(gold);
      field.FillRect(origin + start, baseline + 3,
                     prefix(e.mCursorPos + e.mCompositionText.size()) - start,
                     2);
    }
    if (s.focus) {
      Rect cursor(origin + caret, l.input.mY + 8, 2, 20);
      if (cursor != s.imeRect) {
        app->SetTextInputRect(cursor);
        s.imeRect = cursor;
      }
      if ((now - s.blinkStart) / 500 % 2 == 0) {
        field.SetColor(mint);
        field.FillRect(cursor);
      }
    }
    bool sending = pressed(l.send);
    stone(l.send, sending);
    auto label = l.send;
    label.mY += int(sending) - 1;
    ui(label, cd(0).empty() ? app->GetString("RELAY_CHAT_SEND", "Send") : cd(0),
       RelaySlateUi::HeadingFont(),
       hovered(l.send) ? Color(255, 240, 165) : gold,
       true, 8);
  }
  auto measure = [](std::string_view str) { return inputFont()->StringWidth(str); };
  auto identity = [&](const Message &m, int a) {
    bool mine = !online(b) || m.sender == s.self;
    auto suffix = online(b) ? identitySuffix(m.label) : std::string_view{};
    bool observer = suffix.starts_with("(观战");
    Color tag = mine ? Color(92, 224, 122, a)
                : observer ? Color(196, 167, 255, a)
                : suffix.ends_with("·2P)") || m.label.ends_with("-2P") ? Color(132, 209, 255, a)
                : Color(245, 213, 145, a);
    std::string name;
    auto raw = std::string_view(m.label).substr(0, m.label.size() - suffix.size());
    size_t offset = 0;
    char32_t ch;
    while (offset < raw.size()) {
      auto start = offset;
      if (!Sexy::UTF8DecodeNext(raw, offset, ch))
        break;
      if (ch == 0xa0)
        name += ' ';
      else if (s.font && !s.font->HasGlyph(ch))
        name += std::format("U+{:04X}", uint32_t(ch));
      else
        name += raw.substr(start, offset - start);
    }
    std::string tail;
    if (!suffix.empty()) {
      if (raw.empty())
        name = app->GetString("RELAY_ROOM_DEFAULT_PLAYER", "Player");
      auto localized = observer ? app->GetString("RELAY_CHAT_VIEWER", "Viewer ")
                                : app->GetString("RELAY_CHAT_SEAT", "Seat ");
      tail = "(" + localized + std::string(suffix.substr(std::string_view("(座位").size()));
    }
    return std::tuple{name, tail, tag};
  };
  // Danmaku always plays in the top seed-bank band Y in [4, bounds.bankBottom]
  // regardless of whether the bottom-left chat drawer is open or closed.
  if (app->mClientSettings.mChatDanmakuEnabled) {
    constexpr uint64_t kTextDurationMs = 7500;
    constexpr uint64_t kEmojiDurationMs = 6200;
    constexpr int kTextAlpha = 215;
    constexpr int kEmojiAlpha = 198;
    constexpr size_t kMaxTotalFlying = 6;
    constexpr size_t kMaxBigEmojis = 3;
    constexpr double kMinTextGap = 16.0;
    constexpr double kMinMixedGap = 24.0;
    constexpr double kMinBigEmojiGap = 128.0;

    const int span = bounds.viewport.mWidth + 32;
    const int right = bounds.viewport.mX + bounds.viewport.mWidth + 16;
    const int bandTop = 4;
    const int bandBottom = bounds.bankBottom;
    const int bandH = std::max(0, bandBottom - bandTop);
    const int laneHeight = bandH / 2;
    const int bigEmojiSize = std::min(std::max(1, bandH - 4), std::clamp(bandH - 15, 64, 70));
    auto *sigFont = RelaySlateUi::SmallBoldFont();
    auto measureSmall = [&](std::string_view str) {
      return sigFont ? sigFont->StringWidth(str) : measure(str);
    };

    if (laneHeight > 0) {
      std::erase_if(s.flying, [&](const Ribbon &r) { return now - r.start >= r.duration; });
      size_t activeBigEmojis = 0;
      for (const auto &r : s.flying)
        if (r.isBigEmoji)
          ++activeBigEmojis;

      for (auto it = s.waiting.begin(); it != s.waiting.end() && s.flying.size() < kMaxTotalFlying; ) {
        const auto &m = *it;
        std::string packLabel;
        const bool hasEmojiTexture = m.emoji && ensureEmojiLoaded(m.body, &packLabel);
        auto [name, tail, tag] = identity(m, hasEmojiTexture ? kEmojiAlpha : kTextAlpha);

        if (hasEmojiTexture) {
          if (activeBigEmojis >= kMaxBigEmojis) {
            ++it;
            continue;
          }
          Ribbon next;
          next.isBigEmoji = true;
          next.lane = -1;
          next.start = now;
          next.duration = kEmojiDurationMs;
          next.emoji = m.body;
          next.emojiSize = bigEmojiSize;
          next.signature = fitText(name, bigEmojiSize + 24, measureSmall);
          next.width = std::max(bigEmojiSize, measureSmall(next.signature));
          next.color = Color(tag.mRed, tag.mGreen, tag.mBlue, 220);

          bool clear = true;
          for (const auto &r : s.flying) {
            const double req = r.isBigEmoji ? kMinBigEmojiGap : kMinMixedGap;
            const double gap = ribbonGap(span, r.width, double(r.duration),
                                         next.width, double(next.duration), double(now - r.start));
            if (gap < req) {
              clear = false;
              break;
            }
          }
          if (!clear) {
            ++it;
            continue;
          }
          s.flying.push_back(std::move(next));
          ++activeBigEmojis;
          it = s.waiting.erase(it);
        } else {
          Ribbon next;
          next.isBigEmoji = false;
          next.lane = -1;
          next.start = now;
          next.duration = kTextDurationMs;
          next.color = Color(tag.mRed, tag.mGreen, tag.mBlue, kTextAlpha);
          if (m.emoji) {
            const std::string fallback = !packLabel.empty()
                ? ("[" + packLabel + "]")
                : app->GetString("RELAY_CHAT_EMOJI", "[Emoji]");
            next.text = name + tail + ": " + fallback;
          } else {
            next.text = name + tail + ": " + m.body;
            std::replace_if(next.text.begin(), next.text.end(),
                            [](char c) { return c == '\r' || c == '\n'; }, ' ');
          }
          next.width = measure(next.text);

          double bestGap = -1.0;
          for (int lane = 0; lane < 2; ++lane) {
            double laneMinGap = double(span);
            bool fits = true;
            for (const auto &r : s.flying) {
              if (!r.isBigEmoji && r.lane != lane)
                continue;
              const double req = r.isBigEmoji ? kMinMixedGap : kMinTextGap;
              const double gap = ribbonGap(span, r.width, double(r.duration),
                                           next.width, double(next.duration), double(now - r.start));
              if (gap < req) {
                fits = false;
                break;
              }
              laneMinGap = std::min(laneMinGap, gap);
            }
            if (fits && laneMinGap > bestGap) {
              bestGap = laneMinGap;
              next.lane = lane;
            }
          }
          if (next.lane < 0) {
            ++it;
            continue;
          }
          s.flying.push_back(std::move(next));
          it = s.waiting.erase(it);
        }
      }

      for (const auto &r : s.flying) {
        const int x = right - int((now - r.start) * (span + r.width) / r.duration);
        if (r.isBigEmoji) {
          Graphics band(*g);
          band.mClipRect = g->mClipRect.Intersection(Rect(bounds.viewport.mX, bandTop, bounds.viewport.mWidth, bandH));
          const int emojiX = x + (r.width - r.emojiSize) / 2;
          const int emojiY = bandTop + (bandH - r.emojiSize) / 2;
          icon({emojiX, emojiY, r.emojiSize, r.emojiSize}, r.emoji, kEmojiAlpha, &r);
          if (!r.signature.empty() && sigFont) {
            const int sigW = sigFont->StringWidth(r.signature);
            const int sigX = x + (r.width - sigW) / 2;
            const int sigBaseY = std::min(bandBottom - 3, emojiY + r.emojiSize - 1);
            for (int dx : {-1, 0, 1})
              for (int dy : {-1, 0, 1})
                if (dx || dy)
                  sigFont->DrawString(&band, sigX + dx, sigBaseY + dy, r.signature,
                                      Color(0, 0, 0, 220), band.mClipRect);
            sigFont->DrawString(&band, sigX, sigBaseY, r.signature, r.color, band.mClipRect);
          }
        } else {
          const int top = bandTop + r.lane * laneHeight;
          const int baseline = RelaySlateUi::BaselineY(top, laneHeight, inputFont());
          Graphics lane(*g);
          lane.mClipRect = g->mClipRect.Intersection(Rect(bounds.viewport.mX, top, bounds.viewport.mWidth, laneHeight));
          for (int dx : {-2, 0, 2})
            for (int dy : {-2, 0, 2})
              if (dx || dy)
                inputFont()->DrawString(&lane, x + dx, baseline + dy, r.text,
                                        Color(0, 0, 0, kTextAlpha), lane.mClipRect);
          inputFont()->DrawString(&lane, x, baseline, r.text, r.color, lane.mClipRect);
        }
      }
    }
  }
  if (!s.open)
    return;
  int y = l.input.mY - 4;
  for (int i = s.scroll; i < int(q.size()); ++i) {
    auto &m = q[q.size() - 1 - i];
    auto [name, tail, tag] = identity(m, 255);
    auto fitLabel = [&](int width) { return fitText(name, width, measure, tail); };
    std::vector<std::string> lines;
    std::string row;
    if (!m.emoji) {
      for (size_t pos = 0; pos < m.body.size();) {
        size_t end = pos + 1;
        while (end < m.body.size() && (m.body[end] & 0xc0) == 0x80)
          ++end;
        auto ch = m.body.substr(pos, end - pos);
        if (inputFont()->StringWidth(row + ch) > 235) {
          lines.push_back(row);
          row.clear();
        }
        row += ch;
        pos = end;
      }
      lines.push_back(row);
    }
    int h = m.emoji ? 56 : 24 + 19 * int(lines.size());
    y -= h + 4;
    if (y < l.log.mY)
      break;
    Rect r(l.log.mX, y, 246, h);
    fill(r, Color(72, 45, 26));
    text({r.mX, y, m.emoji ? 170 : 246, m.emoji ? h : 22}, fitLabel(m.emoji ? 162 : 238), tag);
    if (m.emoji)
      icon({r.mX + 180, y + 8, 40, 40}, m.body);
    int ty = y + 21;
    for (auto &str : lines) {
      text({r.mX, ty, 246, 19}, str, Color(245, 241, 222));
      ty += 19;
    }
  }
  if (q.size() > 1) {
    auto r = l.log;
    int h = std::max(18, r.mHeight / int(q.size()));
    fill({r.mX + 249, r.mY, 3, r.mHeight}, ink, 1);
    fill({r.mX + 249,
          r.mY + r.mHeight - h - (r.mHeight - h) * s.scroll / int(q.size() - 1),
          3, h},
         gold, 1);
  }
  if (s.grid) {
    frame(l.grid);
    for (int i = 0; i < 12; ++i) {
      auto r = l.icon(i);
      int n = s.page * 12 + i;
      bool hot = n < int(s.packs.size()) && hovered(r);
      relief(r, 3, 3, hot ? gold : ink,
             hot ? Color(255, 236, 146) : Color(171, 112, 58),
             hot ? Color(183, 108, 24) : shade,
             hot ? Color(117, 72, 31) : Color(65, 40, 22));
      if (n < int(s.packs.size()))
        icon(inset(r, 6), s.packs[n].id);
    }
    if (s.packs.empty()) {
      fill({l.grid.mX + 10, l.grid.mY + 82, 248, 32}, hollow);
      ui(l.grid, app->GetString("RELAY_CHAT_EMPTY", "No emoji. Tap refresh"),
         RelaySlateUi::BodyFont(), gold, true);
    }
    for (int direction : {-1, 1}) {
      if (s.page + direction < 0 || (s.page + direction) * 12 >= int(s.packs.size()))
        continue;
      const auto button = l.pageButton(direction);
      fill(button, hovered(button) ? wood : ink);
      RelaySlateUi::DrawTextClipped(g, direction < 0 ? "<" : ">", RelaySlateUi::CardTitleFont(),
          gold, {button.mX, button.mY, button.mWidth, button.mHeight}, DS_ALIGN_CENTER);
    }
    fill({l.grid.mX + 92, l.grid.mY + 175, 84, 18}, ink);
    ui({l.grid.mX + 10, l.grid.mY + 174, 248, 19},
       cd(1).empty() ? std::format("{}/{}", s.page + 1,
                                   std::max(1, (int(s.packs.size()) + 11) / 12))
                     : cd(1),
       RelaySlateUi::BodyFont(), gold, true);
  }

}
} // namespace Chat
