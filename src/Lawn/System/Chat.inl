// Included after the shared portrait geometry in Board.cpp.
#ifdef PVZ_RELAY_ONLINE
extern "C" size_t pvz_chat_catalog(const char *, char *, size_t);
#endif
namespace Chat {
View::View(Board &b) : mApp(b.mApp), board(&b) {}
struct Message {
  uint64_t sender = 0;
  std::string label, body;
  bool emoji = false;
  uint64_t at = 0;
};
struct Pack {
  std::string id, path;
  int frames, fps;
};
struct State {
  LawnApp *owner = nullptr;
  bool open = false, focus = false, captured = false, unread = false,
       snapshot = false;
  uint64_t self = 0, opened = 0, until[2]{}, nextCatalog = 0, noticeUntil = 0;
  std::deque<Message> history, local;
  std::deque<bool> pending;
  std::string draft, editing, notice, catalog;
  int page = 0, scroll = 0;
  std::vector<Pack> packs;
  std::list<std::pair<std::string, std::unique_ptr<GLImage>>> images;
  std::unique_ptr<SysFont> font;
};
static State s;
void Start() {
#ifdef PVZ_RELAY_ONLINE
  if (GetAppDataFolder().empty())
    return;
  std::string list(131072, 0);
  list.resize(pvz_chat_catalog(GetAppDataPath("chat_emojis").c_str(),
                               list.data(), list.size()));
  if (list == s.catalog)
    return;
  s.catalog = list;
  s.images.clear();
  s.packs.clear();
  s.page = 0;
  std::istringstream input(list);
  Pack p;
  uint64_t version;
  std::string hash;
  input >> version;
  while (input >> p.id >> hash >> p.frames >> p.fps &&
         std::getline(input >> std::ws, p.path))
    s.packs.push_back(p);
#endif
}
void Reset() { s = State{}; }
static bool online(View b) {
  return b.mApp->mRelay && b.mApp->mRelay->IsRoom();
}
static void blur() {
  if (s.focus && s.owner)
    s.owner->StopTextInput();
  s.focus = false;
  s.editing.clear();
}
void Close(View b) {
  if (s.owner != b.mApp)
    return;
  blur();
  s.owner = nullptr;
  s.open = s.captured = s.unread = false;
  s.local.clear();
  s.until[0] = s.until[1] = 0;
  s.noticeUntil = 0;
  s.images.clear();
  s.font.reset();
  s.draft.clear();
  s.scroll = 0;
}
static void append(std::deque<Message> &q, Message m) {
  if (q.size() >= 50)
    q.pop_front();
  if (!s.snapshot) {
    m.at = SDL_GetTicks();
    if (!s.open)
      s.unread = true;
  }
  q.push_back(std::move(m));
}
bool Receive(std::string_view line) {
  if (!line.starts_with("CHAT_"))
    return false;
  std::istringstream in{std::string(line)};
  std::string op, kind, data;
  in >> op;
  if (op == "CHAT_SELF") {
    in >> s.self;
    s.history.clear();
    s.pending.clear();
    s.snapshot = true;
    s.unread = false;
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
      (!e && s.draft.find_first_not_of(" \t") == std::string::npos))
    return;
  std::string body = e ? *id : s.draft;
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
    append(s.local, {0, b.mApp->GetString("RELAY_CHAT_ME", "Me"), body, e});
  }
  s.until[e] = now + (e ? 5000 : 3000);
  if (!e)
    s.draft.clear();
  s.scroll = 0;
}
static void pop(std::string &str) {
  if (str.empty())
    return;
  size_t i = str.size() - 1;
  while (i && ((str[i] & 0xc0) == 0x80))
    --i;
  str.resize(i);
}
bool Event(const SDL_Event &ev) {
  if (!s.focus || !s.owner)
    return false;
  if (!s.owner->mClientSettings.mShowInGameChat) {
    s.open = false;
    blur();
    return false;
  }
  if (s.owner->GetDialogCount() || ev.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
    blur();
    return false;
  }
  switch (ev.type) {
  case SDL_EVENT_TEXT_EDITING:
    s.editing = ev.edit.text;
    return true;
  case SDL_EVENT_TEXT_INPUT:
    if (s.draft.size() + strlen(ev.text.text) <= 192)
      s.draft += ev.text.text;
    s.editing.clear();
    return true;
  case SDL_EVENT_KEY_UP:
    return true;
  case SDL_EVENT_KEY_DOWN:
    if (ev.key.key == SDLK_ESCAPE)
      blur();
    else if (s.editing.empty()) {
      if (ev.key.key == SDLK_BACKSPACE)
        pop(s.draft);
      if (ev.key.key == SDLK_RETURN || ev.key.key == SDLK_KP_ENTER)
        send(*s.owner);
    }
    return true;
  default:
    return false;
  }
}
struct Layout {
  Rect entry, panel, input, send, prev, next, older, newer;
  int slots;
  Rect icon(int i) const {
    return Rect(panel.mX + 32 + 50 * i, input.mY - 56, 48, 48);
  }
};
static Layout layout(View b) {
  auto *display = b.mApp->mGLInterface.get();
  Rect r(0, 0, BOARD_WIDTH, BOARD_HEIGHT);
  if (display)
    r = (display->HasPanoramicViewport() ? display->GetLogicalViewport() : r)
            .Intersection(display->GetSafeLogicalArea());
  int right = r.mX + r.mWidth - 8, bottom = r.mY + r.mHeight - 8,
      w = r.mWidth * 34 / 100;
  int x = right - w +
          int(w * (1 - std::min(1.0, (SDL_GetTicks() - s.opened) / 180.0)));
  int y = bottom - 48;
  return {{right - 80, bottom - 38, 80, 38},
          {x, r.mY + 62, w, bottom - r.mY - 62},
          {x + 8, y, w - 90, 38},
          {right - 74 + (x + w - right), y, 66, 38},
          {x + 2, y - 56, 28, 48},
          {x + w - 30, y - 56, 28, 48},
          {x + 8, r.mY + 68, 40, 30},
          {x + 54, r.mY + 68, 40, 30},
          std::max(1, (w - 64) / 50)};
}
bool Hit(View b, int x, int y) {
  if (!b.mApp || !b.mApp->mClientSettings.mShowInGameChat)
    return false;
  if ((b.board && b.mApp->mGameScene != SCENE_PLAYING))
    return false;
  auto l = layout(b);
  return (s.open ? l.panel : l.entry).Contains(x, y);
}
bool IsOpen() { return s.open; }
bool Captured(bool release) {
  bool result = s.captured;
  if (release)
    s.captured = false;
  return result;
}
bool Down(View b, int x, int y) {
  if (!b.mApp || !b.mApp->mClientSettings.mShowInGameChat) {
    s.open = false;
    blur();
    return false;
  }
  if ((b.board && b.mApp->mGameScene != SCENE_PLAYING) ||
      b.mApp->GetDialogCount())
    return false;
  if (!s.open && !Hit(b, x, y))
    return false;
  s.owner = b.mApp;
  s.captured = true;
  if (!s.open) {
    s.open = true;
    s.opened = SDL_GetTicks();
    s.unread = false;
    return true;
  }
  auto l = layout(b);
  if (l.input.Contains(x, y)) {
    s.focus = true;
    b.mApp->StartTextInput(s.draft);
    b.mApp->SetTextInputRect(l.input);
    return true;
  }
  blur();
  if (!l.panel.Contains(x, y))
    s.open = false;
  else if (l.send.Contains(x, y))
    send(b);
  else if (l.prev.Contains(x, y))
    s.page = std::max(0, s.page - 1);
  else if (l.next.Contains(x, y) &&
           size_t((s.page + 1) * l.slots) < s.packs.size())
    ++s.page;
  else if (l.older.Contains(x, y))
    s.scroll = std::min(
        s.scroll + 1,
        std::max(0, int((online(b) ? s.history : s.local).size()) - 1));
  else if (l.newer.Contains(x, y))
    s.scroll = std::max(0, s.scroll - 1);
  else
    for (int i = 0; i < l.slots; ++i) {
      size_t n = s.page * l.slots + i;
      if (n < s.packs.size() && l.icon(i).Contains(x, y))
        send(b, &s.packs[n].id);
    }
  return true;
}
void Draw(View b, Graphics *g) {
  auto app = b.mApp;
  if (!app || !app->mClientSettings.mShowInGameChat) {
    s.open = false;
    blur();
    return;
  }
  auto now = SDL_GetTicks();
  s.owner = b.mApp;
  if (now >= s.nextCatalog) {
    Start();
    s.nextCatalog = now + 2000;
  }
  if (!s.font && (s.open || !(online(b) ? s.history : s.local).empty())) {
    for (auto path :
         {"data/chat.ttf", "C:/Windows/Fonts/msyh.ttc",
          "C:/Windows/Fonts/simsun.ttc",
          "/system/fonts/NotoSansCJK-Regular.ttc",
          "/system/fonts/NotoSansSC-Regular.otf", "C:/Windows/Fonts/arial.ttf",
          "/system/fonts/Roboto-Regular.ttf"}) {
      s.font = SysFont::Load(app, path, 15, false, false, false, false);
      if (s.font)
        break;
    }
  }
  auto l = layout(b);
  auto &q = online(b) ? s.history : s.local;
  auto box = [&](Rect r, int a) {
    BattleHud::DrawBeveledRect(g, r.mX, r.mY, r.mWidth, r.mHeight, 5,
                               Color(18, 34, 37, a));
  };
  auto text = [&](Rect r, std::string str, int alpha = 255) {
    if (!s.font)
      return;
    s.font->DrawString(g, r.mX + 4, r.mY + r.mHeight / 2 + 6, str,
                       Color(249, 245, 209, alpha),
                       r.Intersection(g->mClipRect));
  };
  auto icon = [&](Rect r, const std::string &id, int alpha = 255) {
    for (auto &p : s.packs)
      if (p.id == id) {
        auto it = std::find_if(s.images.begin(), s.images.end(),
                               [&](auto &item) { return item.first == id; });
        if (it == s.images.end()) {
          if (s.images.size() >= 8)
            s.images.pop_back();
          s.images.emplace_front(
              id, std::unique_ptr<GLImage>(app->GetImage(p.path)));
        } else
          s.images.splice(s.images.begin(), s.images, it);
        auto img = s.images.front().second.get();
        if (img && img->GetWidth() == 128 * p.frames &&
            img->GetHeight() == 128) {
          Graphics draw(*g);
          draw.SetColorizeImages(true);
          draw.SetColor(Color(255, 255, 255, alpha));
          draw.DrawImage(
              img, r,
              Rect(int(now * p.fps / 1000 % p.frames) * 128, 0, 128, 128));
          return;
        }
        break;
      }
    text(Rect(r.mX, r.mY, 76, r.mHeight),
         app->GetString("RELAY_CHAT_EMOJI", "[Emoji]"), alpha);
  };
  auto cd = [&](int e) {
    return s.until[e] > now
               ? std::to_string((s.until[e] - now + 999) / 1000) + "s"
               : std::string{};
  };
  if (!s.open) {
    auto r = l.entry;
    DrawStoneButton(g, r.mX, r.mY, r.mWidth, r.mHeight, false, false,
                    app->GetString("RELAY_CHAT", "Chat"));
    if (s.unread)
      BattleHud::DrawBeveledRect(g, r.mX + 68, r.mY, 12, 12, 4,
                                 Color(255, 55, 47));
  } else {
    box(l.panel, 224);
    box(l.input, 230);
    for (auto [r, label] : {std::pair{l.prev, "<"}, std::pair{l.next, ">"},
                            std::pair{l.older, "^"}, std::pair{l.newer, "v"}}) {
      box(r, 200);
      text(r, label);
    }
    text(Rect(l.panel.mX + 100, l.older.mY, l.panel.mWidth - 104, 30),
         now < s.noticeUntil
             ? (s.notice == "MUTED"
                    ? app->GetString("RELAY_CHAT_MUTED", "Muted")
                    : app->GetString("RELAY_CHAT_BLOCKED", "Not sent"))
             : app->GetString("RELAY_CHAT", "Chat"));
    auto input = s.draft + s.editing + (s.focus ? "|" : "");
    while (s.font && !input.empty() &&
           s.font->StringWidth(input) > l.input.mWidth - 6) {
      input.erase(0, 1);
      while (!input.empty() && (input[0] & 0xc0) == 0x80)
        input.erase(0, 1);
    }
    text(l.input, input);
    DrawStoneButton(g, l.send.mX, l.send.mY, 66, 38, false, false,
                    cd(0).empty() ? app->GetString("RELAY_CHAT_SEND", "Send")
                                  : cd(0));
    for (int i = 0; i < l.slots; ++i) {
      size_t n = s.page * l.slots + i;
      if (n < s.packs.size()) {
        icon(l.icon(i), s.packs[n].id);
        if (!cd(1).empty()) {
          box(l.icon(i), 170);
          text(l.icon(i), cd(1));
        }
      }
    }
    if (s.packs.empty())
      text(Rect(l.icon(0).mX, l.icon(0).mY, 90, 48),
           app->GetString("RELAY_CHAT_EMOJI", "[Emoji]"));
  }
  int y = s.open ? l.input.mY - 64 : l.entry.mY - 4;
  for (int i = s.open ? s.scroll : 0; i < int(q.size()) && (s.open || i < 2);
       ++i) {
    auto &m = q[q.size() - 1 - i];
    auto age = now - m.at;
    if (!s.open && (!m.at || age >= 4000))
      continue;
    int a = s.open ? 255 : std::min(235, int(4000 - age) * 235 / 700);
    std::vector<std::string> lines;
    if (s.open && !m.emoji && s.font) {
      std::string line = m.label + "  ";
      for (size_t pos = 0; pos < m.body.size();) {
        size_t end = pos + 1;
        while (end < m.body.size() && (m.body[end] & 0xc0) == 0x80)
          ++end;
        auto ch = m.body.substr(pos, end - pos);
        if (s.font->StringWidth(line + ch) > l.panel.mWidth - 26) {
          lines.push_back(line);
          line.clear();
        }
        line += ch;
        pos = end;
      }
      lines.push_back(line);
    }
    int h = s.open && m.emoji ? 52 : 25 * std::max(1, int(lines.size()));
    y -= h + 3;
    if (s.open && y < l.older.mY + 32)
      break;
    Rect r(s.open ? l.panel.mX + 8 : l.entry.mX - 190, y,
           s.open ? l.panel.mWidth - 16 : 270, h);
    box(r, a / 2);
    if (!lines.empty()) {
      for (auto &line : lines) {
        text(Rect(r.mX, r.mY, r.mWidth, 25), line);
        r.mY += 25;
      }
    } else if (s.open && m.emoji) {
      text(r, m.label);
      icon(Rect(r.mX + 65, y, 48, 48), m.body);
    } else
      text(r,
           m.label + "  " +
               (m.emoji ? app->GetString("RELAY_CHAT_EMOJI", "[Emoji]")
                        : m.body),
           a);
  }
  std::vector<int> anchors;
  for (auto it = q.rbegin(); it != q.rend(); ++it) {
    auto &m = *it;
    auto age = now - m.at;
    if (!m.at || age >= 4000)
      break;
    if (!m.emoji)
      continue;
    int x = l.entry.mX - 60, by = l.entry.mY - 14;
    if (online(b) && m.sender != s.self) {
      auto team = app->mRelay->Teammates();

      int idx = 0;
      for (int j = 0; j < int(team.size()); ++j)
        if (m.label.starts_with(std::to_string(team[j].seat) + "-"))
          idx = j;
      auto p = b.board ? GetRelayPortraitLayout(*b.board,
                                                std::max(1, int(team.size())))
                             .Portrait(*b.board, idx)
                       : Rect(app->mGLInterface->GetSafeLogicalArea().mX + 6,
                              110 + idx * 52, 40, 40);
      x = p.mX + p.mWidth + 6;
      by = p.mY;
    } else if (s.open)
      x = l.panel.mX - 60;
    if (std::find(anchors.begin(), anchors.end(), by) != anchors.end())
      continue;
    anchors.push_back(by);
    int size =
        age >= 200
            ? 48
            : int(48 * (0.6 + 0.4 * age / 200.0 + 0.24 * sin(age * 0.015708)));
    int a = std::min(255, int(4000 - age) * 255 / 700);
    box(Rect(x - 3, by - 3, 54, 54), a * 3 / 4);
    icon(Rect(x + 24 - size / 2, by + 24 - size / 2, size, size), m.body, a);
  }
}
} // namespace Chat
