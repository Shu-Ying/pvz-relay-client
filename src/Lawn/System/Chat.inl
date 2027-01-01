// Included after the shared portrait geometry in Board.cpp.
#ifdef PVZ_RELAY_ONLINE
extern "C" size_t pvz_chat_catalog(const char *, char *, size_t, bool);
#endif
#include "ChatEditor.h"
#include "ChatDisplay.h"
#include "RelayQuickChatStore.h"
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
enum class PopoverMode : uint8_t {
  None = 0,
  Emoji,
  QuickSend,
  QuickManage
};
enum class ChatTexId : std::size_t {
  Frame = 0,
  Icons = 1,
  Pill = 2,
  Count = 3
};
struct ChatUiTexCache {
  static constexpr std::array<const char *, 3> kPaths = {
      "assets/ui/chat_hud_frame_9slice.png",
      "assets/ui/chat_hud_icons.png",
      "assets/ui/chat_pill_9slice.png",
  };
  std::array<std::unique_ptr<GLImage>, 3> mImages{};
  std::array<bool, 3> mAttempted{};
  LawnApp *mOwnerApp = nullptr;

  GLImage *Get(LawnApp *app, ChatTexId id) {
    if (!app || !app->mGLInterface)
      return nullptr;
    if (mOwnerApp && mOwnerApp != app)
      Release();
    mOwnerApp = app;
    const std::size_t idx = static_cast<std::size_t>(id);
    if (!mAttempted[idx]) {
      mAttempted[idx] = true;
      const char *rel = kPaths[idx];
      mImages[idx].reset(app->GetImage(rel));
#ifndef __ANDROID__
      if (!mImages[idx]) {
        if (const char *base = SDL_GetBasePath()) {
          std::string baseDir(base);
          std::replace(baseDir.begin(), baseDir.end(), '\\', '/');
          if (!baseDir.empty() && baseDir.back() != '/')
            baseDir.push_back('/');
          constexpr std::array<const char *, 4> kPrefixes{{"", "../", "../../", "../../../"}};
          for (const char *prefix : kPrefixes) {
            mImages[idx].reset(app->GetImage(baseDir + prefix + rel));
            if (mImages[idx])
              break;
          }
        }
      }
#endif
      if (mImages[idx]) {
        mImages[idx]->mPurgeBits = false;
        mImages[idx]->mRenderFlags =
            (mImages[idx]->mRenderFlags & ~Sexy::RenderImageFlag_Repeat) |
            Sexy::RenderImageFlag_UseA8R8G8B8;
      }
    }
    return mImages[idx].get();
  }

  void Release() {
    for (auto &img : mImages)
      img.reset();
    mAttempted.fill(false);
    mOwnerApp = nullptr;
  }
};
static ChatUiTexCache &UiTexCache() {
  static ChatUiTexCache sCache;
  return sCache;
}
struct State {
  LawnApp *owner = nullptr;
  bool open = false, focus = false, snapshot = false;
  PopoverMode popover = PopoverMode::None;
  bool quickEditActive = false;
  int quickEditIndex = -1; // -1 = adding new phrase; >= 0 = editing existing index
  Editor savedChatEditor;
  int quickSendScrollY = 0;
  int quickManageScrollY = 0;
  int pendingDeleteIndex = -1;
  bool confirmResetPending = false;
  Board *board = nullptr;
  unsigned captures = 0;
  SDL_FingerID finger = 0;
  int dragY = 0, cell = -1, quickPressIdx = -1;
  // Visual feedback only. HUD events never reach the widget hover tracker.
  int pointerX = -1, pointerY = -1, pressX = -1, pressY = -1;
  bool draggingGrid = false, draggingLog = false, draggingQuickSend = false,
       draggingQuickManage = false, moved = false;
  std::string pressedId;
  uint64_t self = 0, until[2]{}, nextCatalog = 0, noticeUntil = 0;
  bool escapeDown = false;
  int unread = 0, stage = 0, spectatorTarget = 0, selfSeat = 0;
  uint64_t match = 0;
  Rect viewport{};
  std::deque<Message> waiting;
  std::vector<Ribbon> flying;
  std::deque<Message> history, local;
  std::deque<bool> pending;
  Editor editor;
  uint64_t blinkStart = 0;
  Rect imeRect{};
  std::string notice, customNotice, catalog;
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
void ReleaseSharedResources() { UiTexCache().Release(); }
static std::deque<std::string> pactNotices;
static uint64_t pactUntil = 0;
static void blur() {
  if (s.focus && s.owner)
    s.owner->StopTextInput();
  s.focus = false;
  s.editor.mCompositionText.clear();
  s.editor.compositionCaret = 0;
  s.imeRect = {};
}
static void exitQuickEdit() {
  if (s.quickEditActive) {
    blur();
    s.editor = std::move(s.savedChatEditor);
    s.savedChatEditor = {};
    s.quickEditActive = false;
    s.quickEditIndex = -1;
  }
}
static void closePopoverAndEdit() {
  exitQuickEdit();
  s.popover = PopoverMode::None;
  s.pendingDeleteIndex = -1;
  s.confirmResetPending = false;
  s.draggingGrid = s.draggingQuickSend = s.draggingQuickManage = false;
  s.cell = -1;
  s.quickPressIdx = -1;
}
void Reset() {
  pactNotices.clear();
  pactUntil = 0;
  if (s.owner)
    Close(*s.owner);
  UiTexCache().Release();
  s = State{};
}
static bool online(View b) {
  return b.mApp->mRelay && b.mApp->mRelay->IsRoom();
}
void Close(View b) {
  if (s.owner != b.mApp)
    return;
  closePopoverAndEdit();
  blur();
  s.escapeDown = false;
  s.owner = nullptr;
  s.board = nullptr;
  s.captures = 0;
  s.open = false;
  s.unread = 0;
  clearRibbons();
  s.local.clear();
  s.until[0] = s.until[1] = 0;
  s.noticeUntil = 0;
  s.customNotice.clear();
  s.images.clear();
  s.font.reset();
  s.editor = {};
  s.savedChatEditor = {};
  s.scroll = 0;
  s.quickSendScrollY = 0;
  s.quickManageScrollY = 0;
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
      s.customNotice.clear();
      s.noticeUntil = SDL_GetTicks() + 2500;
    }
  }
  return true;
}
static bool sendPayload(View b, bool isEmoji, std::string body, bool clearEditor) {
  auto now = SDL_GetTicks();
  if (now < s.until[isEmoji] ||
      (!isEmoji && body.find_first_not_of(" \t") == std::string::npos))
    return false;
  if (online(b)) {
    if (!b.mApp->mRelay->IsRoomConnected())
      return false;
    std::string cmd = isEmoji ? "CHAT emoji " + body : "CHAT text ";
    if (!isEmoji)
      for (unsigned char c : body)
        cmd += std::format("{:02x}", c);
    b.mApp->mRelay->SendRoomCommand(cmd);
    s.pending.push_back(isEmoji);
  } else {
    if (!isEmoji) {
      for (auto word : {"代开发票", "加群刷单"})
        if (body.find(word) != std::string::npos) {
          s.notice = "BLOCKED";
          s.customNotice.clear();
          s.noticeUntil = now + 2500;
          return false;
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
    append(s.local, {0, name, body, isEmoji});
  }
  s.until[isEmoji] = now + (isEmoji ? 5000 : 3000);
  if (!isEmoji && clearEditor)
    s.editor = {};
  s.scroll = 0;
  return true;
}
static void send(View b, const std::string *id = nullptr) {
  if (id)
    sendPayload(b, true, *id, false);
  else
    sendPayload(b, false, s.editor.mInputText, true);
}
static void showNotice(std::string text) {
  s.customNotice = std::move(text);
  s.notice.clear();
  s.noticeUntil = SDL_GetTicks() + 2500;
}
static void resetBlink() { s.blinkStart = SDL_GetTicks(); }
static void beginQuickEdit(View b, int editIndex) {
  auto &store = RelayQuickChatStore::Global();
  store.EnsureLoaded();
  s.pendingDeleteIndex = -1;
  s.confirmResetPending = false;
  if (editIndex < 0 && store.Items().size() >= RelayQuickChatStore::kMaxItems) {
    showNotice(b.mApp->GetString("RELAY_CHAT_QUICK_LIMIT", "Up to 16 quick phrases allowed"));
    return;
  }
  if (editIndex >= 0 && static_cast<std::size_t>(editIndex) >= store.Items().size())
    return;
  if (!s.quickEditActive)
    s.savedChatEditor = s.editor;
  s.quickEditActive = true;
  s.quickEditIndex = editIndex;
  s.popover = PopoverMode::QuickManage;
  s.editor = {};
  if (editIndex >= 0) {
    s.editor.mInputText = store.Items()[static_cast<std::size_t>(editIndex)];
    s.editor.mCursorPos = s.editor.mInputText.size();
  }
  if (s.focus && b.mApp)
    b.mApp->StopTextInput();
  s.focus = true;
  s.imeRect = {};
  if (b.mApp)
    b.mApp->StartTextInput(s.editor.mInputText);
  s.editor.mCursorPos = s.editor.mInputText.size();
  resetBlink();
}
static void commitQuickEdit(View b) {
  if (!s.quickEditActive)
    return;
  auto &store = RelayQuickChatStore::Global();
  store.EnsureLoaded();
  const auto res = s.quickEditIndex < 0
                       ? store.Add(s.editor.mInputText)
                       : store.Edit(static_cast<std::size_t>(s.quickEditIndex), s.editor.mInputText);
  if (res == RelayQuickChatStore::MutateResult::Empty) {
    showNotice(b.mApp->GetString("RELAY_CHAT_QUICK_EMPTY_ERR", "Quick phrase cannot be empty"));
    return;
  }
  if (res == RelayQuickChatStore::MutateResult::LimitReached) {
    showNotice(b.mApp->GetString("RELAY_CHAT_QUICK_LIMIT", "Up to 16 quick phrases allowed"));
    exitQuickEdit();
    return;
  }
  exitQuickEdit();
}
static bool keyboard(const SDL_Event &ev) {
  if (!s.focus || !s.owner)
    return false;
  if (!s.owner->mClientSettings.mShowInGameChat) {
    closePopoverAndEdit();
    s.open = false;
    blur();
    return false;
  }
  if (s.owner->HasVisibleDialog() || ev.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
    if (s.owner->HasVisibleDialog())
      closePopoverAndEdit();
    else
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
      if (s.quickEditActive) {
        exitQuickEdit();
      } else {
        closePopoverAndEdit();
        s.open = false;
        blur();
      }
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
      if (s.quickEditActive)
        commitQuickEdit(*s.owner);
      else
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
  Rect entry, panel, title, danmaku, refresh, close, log;
  Rect emojiBtn, quickBtn, input, send;
  Rect editInput, editSave, editCancel;
  Rect popover, popBody;
  Rect tabEmoji, tabQuick, popManage, popClose;
  Rect manageTitle, manageAdd, manageDone;
  Rect manageViewport, manageFooterAdd, manageFooterReset;
  Rect quickSendViewport;

  static constexpr int kQuickPillH = 32;
  static constexpr int kQuickRowGap = 6;
  static constexpr int kQuickRowPitch = kQuickPillH + kQuickRowGap;
  static constexpr int kManageRowH = 30;
  static constexpr int kManageRowGap = 5;
  static constexpr int kManageRowPitch = kManageRowH + kManageRowGap;

  Rect activeInput(bool quickEdit) const { return quickEdit ? editInput : input; }
  Rect emojiPageButton(int direction) const {
    return {popBody.mX + (direction < 0 ? 4 : popBody.mWidth - 56), popBody.mY + popBody.mHeight - 24, 52, 24};
  }
  Rect emojiPageLabel() const {
    return {popBody.mX + 60, popBody.mY + popBody.mHeight - 24, std::max(1, popBody.mWidth - 120), 24};
  }
  Rect emojiCell(int i) const {
    constexpr int cellW = 58, cellH = 58, gap = 6;
    const int gridW = 4 * cellW + 3 * gap;
    const int startX = popBody.mX + (popBody.mWidth - gridW) / 2;
    return {startX + (i % 4) * (cellW + gap), popBody.mY + (i / 4) * (cellH + gap), cellW, cellH};
  }
  Rect quickSendPill(int i, int scrollY) const {
    const int colW = std::max(40, (quickSendViewport.mWidth - 8) / 2);
    const int col = i % 2;
    const int row = i / 2;
    return {quickSendViewport.mX + col * (colW + 8),
            quickSendViewport.mY + row * kQuickRowPitch - scrollY,
            colW, kQuickPillH};
  }
  int quickSendMaxScroll(int count) const {
    const int rows = (count + 1) / 2;
    const int contentH = rows > 0 ? rows * kQuickRowPitch - kQuickRowGap : 0;
    return std::max(0, contentH - quickSendViewport.mHeight);
  }
  Rect manageRow(int i, int scrollY) const {
    return {manageViewport.mX, manageViewport.mY + i * kManageRowPitch - scrollY,
            manageViewport.mWidth, kManageRowH};
  }
  Rect manageEditBtn(const Rect &row, bool deleteArmed) const {
    const int delW = deleteArmed ? 46 : 28;
    return {row.mX + row.mWidth - delW - 4 - 28 - 4, row.mY + 2, 28, row.mHeight - 4};
  }
  Rect manageDelBtn(const Rect &row, bool deleteArmed) const {
    const int delW = deleteArmed ? 46 : 28;
    return {row.mX + row.mWidth - delW - 4, row.mY + 2, delW, row.mHeight - 4};
  }
  int manageMaxScroll(int count) const {
    const int contentH = count > 0 ? count * kManageRowPitch - kManageRowGap : 0;
    return std::max(0, contentH - manageViewport.mHeight);
  }
};
static Layout layout(View b) {
  auto bounds = GetBattleChatBounds(*b.mApp, b.board);
  const int top = std::max(bounds.safe.mY, bounds.bankBottom) + 9;
  const int bottom = bounds.entry.mY + bounds.entry.mHeight;
  const int x = bounds.entry.mX;
  const int panelW = 268;
  const int panelH = std::max(160, bottom - top);
  const int topY = top + 10;
  const int bottomBarY = bottom - 44;

  Layout l{};
  l.entry = bounds.entry;
  l.panel = {x, top, panelW, panelH};
  l.title = {x + 12, topY, 96, 26};
  l.danmaku = {x + 112, topY, 84, 26};
  l.refresh = {x + 200, topY, 26, 26};
  l.close = {x + 230, topY, 26, 26};
  l.log = {x + 10, top + 44, 248, std::max(24, bottomBarY - (top + 44) - 6)};

  l.emojiBtn = {x + 10, bottomBarY, 30, 34};
  l.quickBtn = {x + 44, bottomBarY, 30, 34};
  l.input = {x + 78, bottomBarY, 124, 34};
  l.send = {x + 206, bottomBarY, 52, 34};

  l.editInput = {x + 10, bottomBarY, 152, 34};
  l.editSave = {x + 166, bottomBarY, 44, 34};
  l.editCancel = {x + 214, bottomBarY, 44, 34};

  const int rightBound = std::min(bounds.viewport.mX + bounds.viewport.mWidth,
                                  bounds.safe.mX + bounds.safe.mWidth);
  const int idealPopX = x + panelW + 6;
  const int availRight = rightBound - idealPopX - 6;
  const int popW = std::min(286, std::max(220, availRight));
  const int popH = std::min(276, panelH);
  const int popX = std::clamp(idealPopX, bounds.safe.mX + 6,
                              std::max(bounds.safe.mX + 6, rightBound - popW - 6));
  const int popY = std::max(top, bottom - popH);
  l.popover = {popX, popY, popW, popH};

  const int px0 = popX + 12;
  const int py0 = popY + 10;
  const int pw = std::max(120, popW - 24);
  l.tabEmoji = {px0, py0, 66, 26};
  l.tabQuick = {px0 + 70, py0, 86, 26};
  l.popClose = {px0 + pw - 26, py0, 26, 26};
  l.popManage = {px0 + pw - 26 - 4 - 62, py0, 62, 26};

  l.manageTitle = {px0, py0, std::max(60, pw - 140), 26};
  l.manageAdd = {px0 + pw - 26 - 4 - 46 - 4 - 56, py0, 56, 26};
  l.manageDone = {px0 + pw - 26 - 4 - 46, py0, 46, 26};

  l.popBody = {px0, popY + 44, pw, std::max(40, popH - 54)};
  l.quickSendViewport = {l.popBody.mX, l.popBody.mY, std::max(80, l.popBody.mWidth - 6), l.popBody.mHeight};
  l.manageViewport = {l.popBody.mX, l.popBody.mY, std::max(80, l.popBody.mWidth - 6), std::max(36, l.popBody.mHeight - 36)};
  const int footerY = l.popBody.mY + l.popBody.mHeight - 30;
  const int resetW = 92;
  l.manageFooterAdd = {l.popBody.mX, footerY, std::max(60, l.popBody.mWidth - resetW - 6), 28};
  l.manageFooterReset = {l.popBody.mX + l.popBody.mWidth - resetW, footerY, resetW, 28};
  return l;
}
static bool hasBlockingOverlayForPopover(LawnApp *app, Board *board) {
  if (!app)
    return true;
  if (app->HasVisibleDialog())
    return true;
  if (board) {
    if (PlantStatusView::IsBoardDetailPanelOpen(*board) ||
        board->mRelayAugmentPage >= 0 || board->mTestEnemyHexVoteOpen)
      return true;
  }
  if (app->mSeedChooserScreen && app->mSeedChooserScreen->IsRelayAugmentOverviewOpen())
    return true;
  if (app->mCoopStageWidget &&
      PlantStatusView::IsCoopDetailPanelOpen(app->mCoopStageWidget.get()))
    return true;
  if (app->mRelay &&
      RelayKickVoteUi::IsVisible(app->mRelay->GetRoom(), app->mRelay->GetKickVote()))
    return true;
  return false;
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
static bool hitsChat(const Layout &l, int x, int y) {
  if (!s.open)
    return l.entry.Contains(x, y);
  return l.panel.Contains(x, y) ||
         (s.popover != PopoverMode::None && l.popover.Contains(x, y));
}
bool Hit(View b, int x, int y) {
  if (!b.mApp || s.owner != b.mApp || s.board != b.board ||
      !isChatActive(b.mApp, b.board))
    return false;
  return hitsChat(layout(b), x, y);
}
bool IsOpen() { return s.open; }
bool Captured() { return s.captures != 0; }
static void scrollLogOrEmoji(View b, bool emojiGrid, int delta) {
  if (emojiGrid)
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
static std::string truncateEllipsis(std::string_view text, Sexy::_Font *font, int maxWidth) {
  if (!font || maxWidth <= 0 || text.empty())
    return {};
  if (font->StringWidth(text) <= maxWidth)
    return std::string(text);
  constexpr std::string_view kEll = "\xE2\x80\xA6"; // "…"
  const int ellW = font->StringWidth(kEll);
  if (ellW >= maxWidth)
    return std::string(kEll);
  std::size_t best = 0;
  std::size_t pos = 0;
  char32_t cp = 0;
  while (pos < text.size()) {
    const std::size_t start = pos;
    if (!Sexy::UTF8DecodeNext(text, pos, cp) || pos == start)
      break;
    if (font->StringWidth(text.substr(0, pos)) + ellW > maxWidth)
      break;
    best = pos;
  }
  return std::string(text.substr(0, best)) + std::string(kEll);
}
static void down(View b, const Layout &l, int x, int y) {
  s.draggingGrid = s.draggingLog = s.draggingQuickSend = s.draggingQuickManage = s.moved = false;
  s.cell = -1;
  s.quickPressIdx = -1;
  s.dragY = y;

  if (!s.open) {
    closePopoverAndEdit();
    s.open = true;
    s.unread = 0;
    return;
  }

  auto &store = RelayQuickChatStore::Global();
  store.EnsureLoaded();
  const Rect curInput = l.activeInput(s.quickEditActive);

  if (curInput.Contains(x, y)) {
    auto &e = s.editor;
    e.place(x - inputArea(curInput).mX, [](std::string_view part) {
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

  // Click outside BOTH panel and active popover
  const bool inPanel = l.panel.Contains(x, y);
  const bool inPopover = s.popover != PopoverMode::None && l.popover.Contains(x, y);
  if (!inPanel && !inPopover) {
    if (s.popover != PopoverMode::None) {
      closePopoverAndEdit();
      blur();
    } else {
      closePopoverAndEdit();
      blur();
      s.open = false;
    }
    return;
  }

  // Panel controls
  if (inPanel) {
    if (s.quickEditActive) {
      if (l.editSave.Contains(x, y)) {
        commitQuickEdit(b);
        return;
      }
      if (l.editCancel.Contains(x, y)) {
        exitQuickEdit();
        return;
      }
    }
    blur();
    if (l.close.Contains(x, y)) {
      closePopoverAndEdit();
      s.open = false;
      return;
    }
    if (l.danmaku.Contains(x, y)) {
      auto &settings = b.mApp->mClientSettings;
      settings.mChatDanmakuEnabled = !settings.mChatDanmakuEnabled;
      clearRibbons();
      settings.SaveDisplayOptions();
      return;
    }
    if (l.refresh.Contains(x, y)) {
      catalog(true);
      return;
    }
    if (!s.quickEditActive) {
      if (l.emojiBtn.Contains(x, y)) {
        if (s.popover == PopoverMode::Emoji) {
          closePopoverAndEdit();
        } else {
          exitQuickEdit();
          s.popover = PopoverMode::Emoji;
          s.pendingDeleteIndex = -1;
          s.confirmResetPending = false;
          if (s.packs.empty())
            catalog(true);
        }
        return;
      }
      if (l.quickBtn.Contains(x, y)) {
        if (s.popover == PopoverMode::QuickSend || s.popover == PopoverMode::QuickManage) {
          closePopoverAndEdit();
        } else {
          exitQuickEdit();
          s.popover = PopoverMode::QuickSend;
          s.pendingDeleteIndex = -1;
          s.confirmResetPending = false;
          s.quickSendScrollY = std::clamp(s.quickSendScrollY, 0,
                                          l.quickSendMaxScroll(int(store.Items().size())));
        }
        return;
      }
      if (l.send.Contains(x, y)) {
        send(b);
        return;
      }
    }
    if (l.log.Contains(x, y)) {
      s.draggingLog = true;
      return;
    }
    return;
  }

  // Inside active right popover
  if (inPopover) {
    if (l.popClose.Contains(x, y)) {
      closePopoverAndEdit();
      return;
    }
    if (s.popover == PopoverMode::Emoji || s.popover == PopoverMode::QuickSend) {
      if (l.tabEmoji.Contains(x, y)) {
        s.popover = PopoverMode::Emoji;
        s.pendingDeleteIndex = -1;
        s.confirmResetPending = false;
        if (s.packs.empty())
          catalog(true);
        return;
      }
      if (l.tabQuick.Contains(x, y)) {
        s.popover = PopoverMode::QuickSend;
        s.pendingDeleteIndex = -1;
        s.confirmResetPending = false;
        s.quickSendScrollY = std::clamp(s.quickSendScrollY, 0,
                                        l.quickSendMaxScroll(int(store.Items().size())));
        return;
      }
      if (s.popover == PopoverMode::QuickSend && l.popManage.Contains(x, y)) {
        s.popover = PopoverMode::QuickManage;
        s.pendingDeleteIndex = -1;
        s.confirmResetPending = false;
        s.quickManageScrollY = std::clamp(s.quickManageScrollY, 0,
                                          l.manageMaxScroll(int(store.Items().size())));
        return;
      }
    } else if (s.popover == PopoverMode::QuickManage) {
      if (l.manageAdd.Contains(x, y)) {
        beginQuickEdit(b, -1);
        return;
      }
      if (l.manageDone.Contains(x, y)) {
        exitQuickEdit();
        s.popover = PopoverMode::QuickSend;
        s.pendingDeleteIndex = -1;
        s.confirmResetPending = false;
        s.quickSendScrollY = std::clamp(s.quickSendScrollY, 0,
                                        l.quickSendMaxScroll(int(store.Items().size())));
        return;
      }
      if (l.manageFooterAdd.Contains(x, y)) {
        beginQuickEdit(b, -1);
        return;
      }
      if (l.manageFooterReset.Contains(x, y)) {
        s.pendingDeleteIndex = -1;
        if (!s.confirmResetPending) {
          s.confirmResetPending = true;
        } else {
          exitQuickEdit();
          store.RestoreDefaults();
          s.confirmResetPending = false;
          s.quickManageScrollY = 0;
          s.quickSendScrollY = 0;
        }
        return;
      }
    }

    // Popover body interactions
    if (s.popover == PopoverMode::Emoji && l.popBody.Contains(x, y)) {
      if (s.packs.empty()) {
        catalog(true);
        return;
      }
      for (int direction : {-1, 1}) {
        if (l.emojiPageButton(direction).Contains(x, y)) {
          scrollLogOrEmoji(b, true, direction);
          return;
        }
      }
      s.draggingGrid = true;
      for (int i = 0; i < 12; ++i) {
        int n = s.page * 12 + i;
        if (n < int(s.packs.size()) && l.emojiCell(i).Contains(x, y)) {
          s.cell = i;
          s.pressedId = s.packs[n].id;
          break;
        }
      }
      return;
    }

    if (s.popover == PopoverMode::QuickSend && l.quickSendViewport.Contains(x, y)) {
      s.draggingQuickSend = true;
      const auto &items = store.Items();
      for (int i = 0; i < int(items.size()); ++i) {
        if (l.quickSendPill(i, s.quickSendScrollY).Contains(x, y)) {
          s.quickPressIdx = i;
          break;
        }
      }
      return;
    }

    if (s.popover == PopoverMode::QuickManage && l.manageViewport.Contains(x, y)) {
      s.confirmResetPending = false;
      s.draggingQuickManage = true;
      const auto &items = store.Items();
      bool hitDeleteBtn = false;
      for (int i = 0; i < int(items.size()); ++i) {
        const Rect row = l.manageRow(i, s.quickManageScrollY);
        if (!row.Contains(x, y))
          continue;
        const bool armed = (s.pendingDeleteIndex == i);
        if (l.manageEditBtn(row, armed).Contains(x, y)) {
          s.pendingDeleteIndex = -1;
          s.draggingQuickManage = false;
          beginQuickEdit(b, i);
          return;
        }
        if (l.manageDelBtn(row, armed).Contains(x, y)) {
          hitDeleteBtn = true;
          s.draggingQuickManage = false;
          if (!armed) {
            s.pendingDeleteIndex = i;
          } else {
            if (s.quickEditActive) {
              if (s.quickEditIndex == i)
                exitQuickEdit();
              else if (s.quickEditIndex > i)
                --s.quickEditIndex;
            }
            store.Remove(static_cast<std::size_t>(i));
            s.pendingDeleteIndex = -1;
            s.quickManageScrollY = std::clamp(s.quickManageScrollY, 0,
                                              l.manageMaxScroll(int(store.Items().size())));
          }
          return;
        }
        break;
      }
      if (!hitDeleteBtn)
        s.pendingDeleteIndex = -1;
      return;
    }
  }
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
    closePopoverAndEdit();
    blur();
    s.open = false;
    if (!Captured())
      return false;
  } else if (hasBlockingOverlayForPopover(app, b.board)) {
    closePopoverAndEdit();
  }
  if (active && s.open && !s.focus && ev.type == SDL_EVENT_KEY_DOWN &&
      ev.key.key == SDLK_ESCAPE) {
    s.escapeDown = true;
    if (s.quickEditActive) {
      exitQuickEdit();
    } else if (s.popover != PopoverMode::None) {
      closePopoverAndEdit();
    } else {
      s.open = false;
    }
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
  const bool hit = hitsChat(l, x, y);
  if (wheel) {
    if (!hit)
      return false;
    int dy = ev.wheel.integer_y;
    if (ev.wheel.direction == SDL_MOUSEWHEEL_FLIPPED)
      dy = -dy;
    if (s.open && dy) {
      if (s.popover != PopoverMode::None && l.popover.Contains(x, y)) {
        auto &store = RelayQuickChatStore::Global();
        store.EnsureLoaded();
        if (s.popover == PopoverMode::Emoji) {
          scrollLogOrEmoji(b, true, dy > 0 ? -1 : 1);
        } else if (s.popover == PopoverMode::QuickSend) {
          const int maxS = l.quickSendMaxScroll(int(store.Items().size()));
          s.quickSendScrollY = std::clamp(s.quickSendScrollY - dy * Layout::kQuickRowPitch, 0, maxS);
        } else if (s.popover == PopoverMode::QuickManage) {
          s.pendingDeleteIndex = -1;
          const int maxS = l.manageMaxScroll(int(store.Items().size()));
          s.quickManageScrollY = std::clamp(s.quickManageScrollY - dy * Layout::kManageRowPitch, 0, maxS);
        }
      } else {
        scrollLogOrEmoji(b, false, dy);
      }
    }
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
    scrollLogOrEmoji(b, true, dy < 0 ? 1 : -1);
    s.moved = true;
  } else if (s.draggingLog && std::abs(dy) >= 22) {
    scrollLogOrEmoji(b, false, dy / 22);
    s.dragY = y;
  } else if (s.draggingQuickSend && std::abs(y - s.pressY) >= 8) {
    auto &store = RelayQuickChatStore::Global();
    store.EnsureLoaded();
    const int maxS = l.quickSendMaxScroll(int(store.Items().size()));
    s.quickSendScrollY = std::clamp(s.quickSendScrollY - dy, 0, maxS);
    s.dragY = y;
    s.moved = true;
  } else if (s.draggingQuickManage && std::abs(y - s.pressY) >= 8) {
    auto &store = RelayQuickChatStore::Global();
    store.EnsureLoaded();
    const int maxS = l.manageMaxScroll(int(store.Items().size()));
    s.quickManageScrollY = std::clamp(s.quickManageScrollY - dy, 0, maxS);
    s.dragY = y;
    s.moved = true;
    s.pendingDeleteIndex = -1;
  }
  if (release) {
    s.captures &= ~source;
    if (!Captured() && s.open && !s.moved) {
      if (s.popover == PopoverMode::Emoji && s.cell >= 0 &&
          l.emojiCell(s.cell).Contains(x, y) && SDL_GetTicks() >= s.until[1]) {
        send(b, &s.pressedId);
        closePopoverAndEdit();
      } else if (s.popover == PopoverMode::QuickSend && s.quickPressIdx >= 0 &&
                 l.quickSendViewport.Contains(x, y) &&
                 l.quickSendPill(s.quickPressIdx, s.quickSendScrollY).Contains(x, y)) {
        auto &store = RelayQuickChatStore::Global();
        store.EnsureLoaded();
        if (s.quickPressIdx < int(store.Items().size())) {
          if (sendPayload(b, false, store.Items()[static_cast<std::size_t>(s.quickPressIdx)], false))
            closePopoverAndEdit();
        }
      }
    }
    if (!Captured()) {
      s.draggingGrid = s.draggingLog = s.draggingQuickSend = s.draggingQuickManage = false;
      s.cell = -1;
      s.quickPressIdx = -1;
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
  const int specTarget = online(b) ? app->mRelay->SpectatorTarget() : 0;
  const int selfSeat = online(b) ? app->mRelay->GetRoom().self : 0;
  if (s.board != b.board || s.match != match || s.stage != stage ||
      s.spectatorTarget != specTarget || s.selfSeat != selfSeat) {
    closePopoverAndEdit();
  }
  if (s.board != b.board || s.match != match || s.stage != stage ||
      s.viewport.mWidth != bounds.viewport.mWidth || !app->mClientSettings.mChatDanmakuEnabled)
    clearRibbons();
  if (hasBlockingOverlayForPopover(app, b.board))
    closePopoverAndEdit();
  s.match = match;
  s.stage = stage;
  s.spectatorTarget = specTarget;
  s.selfSeat = selfSeat;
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
         {"data/zh-CN-font.ttf", "zh-CN-font.ttf", "assets/ui/zh-CN-font.ttf",
          "local/zh-CN/data/zh-CN-font.ttf", "local/zh-CN-font.ttf",
          "../../../local/zh-CN/data/zh-CN-font.ttf", "data/chat.ttf"}) {
      s.font = SysFont::Load(app, path, 15, true, false, false, false);
      if (s.font)
        break;
    }
  }
  auto l = layout(b);
  auto &q = online(b) ? s.history : s.local;
  GLImage *frameTex = UiTexCache().Get(app, ChatTexId::Frame);
  GLImage *iconsTex = UiTexCache().Get(app, ChatTexId::Icons);
  GLImage *pillTex = UiTexCache().Get(app, ChatTexId::Pill);

  const Color gold(245, 215, 110);
  const Color softWhite(230, 236, 245);
  const Color warmIvory(245, 241, 228);
  const Color darkBronze(42, 26, 12);
  const Color bronzeLine(146, 110, 68, 170);
  const Color ink(38, 23, 12);
  const Color mint(158, 242, 91);

  auto fill = [&](Rect r, Color c, int radius = 4) {
    BattleHud::DrawBeveledRect(g, r.mX, r.mY, r.mWidth, r.mHeight, radius, c);
  };
  auto inset = [](Rect r, int n) {
    return Rect(r.mX + n, r.mY + n, std::max(0, r.mWidth - 2 * n), std::max(0, r.mHeight - 2 * n));
  };
  auto hovered = [&](Rect r) { return r.Contains(s.pointerX, s.pointerY); };
  auto pressed = [&](Rect r) {
    return Captured() && r.Contains(s.pressX, s.pressY) && hovered(r);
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

  auto drawFrame9Slice = [&](Rect dst) {
    if (frameTex && frameTex->mWidth >= 128 && frameTex->mHeight >= 128) {
      const int sw = frameTex->mWidth;
      const int sh = frameTex->mHeight;
      const int srcB = std::min({46, sw / 3, sh / 3});
      const int dstB = std::min({23, dst.mWidth / 2, dst.mHeight / 2});
      const int sx[4] = {0, srcB, sw - srcB, sw};
      const int sy[4] = {0, srcB, sh - srcB, sh};
      const int dx[4] = {dst.mX, dst.mX + dstB, dst.mX + dst.mWidth - dstB, dst.mX + dst.mWidth};
      const int dy[4] = {dst.mY, dst.mY + dstB, dst.mY + dst.mHeight - dstB, dst.mY + dst.mHeight};
      Graphics fg(*g);
      fg.SetLinearBlend(true);
      for (int row = 0; row < 3; ++row) {
        const int dh = dy[row + 1] - dy[row];
        const int shPart = sy[row + 1] - sy[row];
        if (dh <= 0 || shPart <= 0)
          continue;
        for (int col = 0; col < 3; ++col) {
          const int dw = dx[col + 1] - dx[col];
          const int swPart = sx[col + 1] - sx[col];
          if (dw <= 0 || swPart <= 0)
            continue;
          fg.DrawImage(frameTex, Rect(dx[col], dy[row], dw, dh),
                       Rect(sx[col], sy[row], swPart, shPart));
        }
      }
      return;
    }
    RelaySlateUi::DrawClosedBeveledBox(g, {dst.mX, dst.mY, dst.mWidth, dst.mHeight}, 2,
                                       Color(42, 33, 24, 198), Color(142, 104, 62, 238), 2, true);
  };

  auto drawPill9Slice = [&](int slot, Rect dst, bool isPressed, bool isHovered, bool isDisabled = false) {
    slot = std::clamp(slot, 0, 3);
    if (isPressed && !isDisabled)
      dst.mY += 1;
    if (pillTex && pillTex->mWidth >= 64 && pillTex->mHeight >= 64) {
      static const std::array<Rect, 4> kSlotBounds256 = {{
          {27, 4, 201, 56},
          {30, 68, 196, 56},
          {29, 132, 197, 56},
          {28, 196, 200, 56},
      }};
      const Rect base = kSlotBounds256[static_cast<std::size_t>(slot)];
      const int bx = base.mX * pillTex->mWidth / 256;
      const int by = base.mY * pillTex->mHeight / 256;
      const int bw = std::max(8, base.mWidth * pillTex->mWidth / 256);
      const int bh = std::max(8, base.mHeight * pillTex->mHeight / 256);
      const int srcCapX = std::min(18 * pillTex->mWidth / 256, bw / 3);
      const int srcCapY = std::min(14 * pillTex->mHeight / 256, bh / 3);
      const int dstCapX = std::min({9, dst.mWidth / 2});
      const int dstCapY = std::min({7, dst.mHeight / 2});
      const int sx[4] = {bx, bx + srcCapX, bx + bw - srcCapX, bx + bw};
      const int sy[4] = {by, by + srcCapY, by + bh - srcCapY, by + bh};
      const int dx[4] = {dst.mX, dst.mX + dstCapX, dst.mX + dst.mWidth - dstCapX, dst.mX + dst.mWidth};
      const int dy[4] = {dst.mY, dst.mY + dstCapY, dst.mY + dst.mHeight - dstCapY, dst.mY + dst.mHeight};

      auto blit9 = [&](Graphics &pg) {
        for (int row = 0; row < 3; ++row) {
          const int dh = dy[row + 1] - dy[row];
          const int shPart = sy[row + 1] - sy[row];
          if (dh <= 0 || shPart <= 0)
            continue;
          for (int col = 0; col < 3; ++col) {
            const int dw = dx[col + 1] - dx[col];
            const int swPart = sx[col + 1] - sx[col];
            if (dw <= 0 || swPart <= 0)
              continue;
            pg.DrawImage(pillTex, Rect(dx[col], dy[row], dw, dh),
                         Rect(sx[col], sy[row], swPart, shPart));
          }
        }
      };

      Graphics pg(*g);
      pg.SetLinearBlend(true);
      if (isDisabled) {
        pg.SetColorizeImages(true);
        pg.SetColor(Color(150, 152, 158, 175));
      } else if (isPressed) {
        pg.SetColorizeImages(true);
        pg.SetColor(Color(225, 220, 212, 255));
      }
      blit9(pg);
      if (!isDisabled && isHovered && !isPressed && (slot == 2 || slot == 3)) {
        Graphics hg(*g);
        hg.SetLinearBlend(true);
        hg.SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
        hg.SetColorizeImages(true);
        hg.SetColor(Color(255, 246, 224, 30));
        blit9(hg);
      }
      return;
    }
    const Color bg = slot == 1 ? Color(188, 140, 62, 245)
                   : slot == 2 ? Color(86, 104, 122, 245)
                   : slot == 3 ? Color(146, 58, 48, 245)
                               : Color(52, 39, 28, 218);
    const Color border = slot == 1 ? gold
                       : slot == 2 ? Color(146, 166, 188, 255)
                       : slot == 3 ? Color(216, 126, 108, 255)
                                   : Color(152, 114, 68, 245);
    RelaySlateUi::DrawClosedBeveledBox(g, {dst.mX, dst.mY, dst.mWidth, dst.mHeight}, 2, bg, border, 1, false);
  };

  auto drawHudIcon = [&](int iconIdx, Rect dst, bool desaturated = false) {
    if (iconsTex && iconsTex->mWidth >= 64 && iconsTex->mHeight >= 32) {
      const int col = iconIdx % 4;
      const int row = iconIdx / 4;
      const int cw = iconsTex->mWidth / 4;
      const int ch = iconsTex->mHeight / 2;
      const int padX = cw > 16 ? 4 : 0;
      const int padY = ch > 16 ? 4 : 0;
      Graphics ig(*g);
      ig.SetLinearBlend(true);
      if (desaturated) {
        ig.SetColorizeImages(true);
        ig.SetColor(Color(115, 120, 126, 190));
      }
      ig.DrawImage(iconsTex, dst, Rect(col * cw + padX, row * ch + padY, cw - 2 * padX, ch - 2 * padY));
      return;
    }
    // Pure-code fallback icons
    const int cx = dst.mX + dst.mWidth / 2;
    const int cy = dst.mY + dst.mHeight / 2;
    if (iconIdx == 7) {
      disk(cx, cy, std::max(3, std::min(dst.mWidth, dst.mHeight) / 2 - 1),
           desaturated ? Color(120, 126, 134) : Color(92, 224, 122));
    } else if (iconIdx == 3) {
      stroke(cx - 4, cy - 4, cx + 4, cy + 4, warmIvory);
      stroke(cx - 4, cy + 4, cx + 4, cy - 4, warmIvory);
    } else if (iconIdx == 6) {
      fill({cx - 5, cy - 1, 11, 2}, warmIvory, 0);
      fill({cx - 1, cy - 5, 2, 11}, warmIvory, 0);
    } else {
      const char *glyph = iconIdx == 0 ? ":)" : iconIdx == 1 ? "..." : iconIdx == 2 ? "R" : iconIdx == 4 ? "E" : "D";
      RelaySlateUi::DrawTextClipped(g, glyph, RelaySlateUi::SmallBoldFont(), warmIvory,
                                    {dst.mX, dst.mY, dst.mWidth, dst.mHeight}, DS_ALIGN_CENTER, true);
    }
  };

  auto drawLabel = [&](Rect r, std::string_view str, Sexy::_Font *font, Color color,
                       DrawStringJustification align = DS_ALIGN_CENTER, bool shadow = true) {
    if (!font || str.empty() || r.mWidth <= 0 || r.mHeight <= 0)
      return;
    const std::string fitted = truncateEllipsis(str, font, r.mWidth);
    if (fitted.empty())
      return;
    Graphics d(*g);
    d.mClipRect = r.Intersection(g->mClipRect);
    const int baseY = RelaySlateUi::BaselineY(r.mY, r.mHeight, font);
    int drawX = r.mX;
    if (align == DS_ALIGN_CENTER)
      drawX = r.mX + r.mWidth / 2;
    else if (align == DS_ALIGN_RIGHT)
      drawX = r.mX + r.mWidth;
    if (shadow)
      RelaySlateUi::DrawStringLiteral(&d, fitted, drawX + 1, baseY + 1, font, Color(12, 10, 8, 210), align);
    RelaySlateUi::DrawStringLiteral(&d, fitted, drawX, baseY, font, color, align);
  };

  auto text = [&](Rect r, const std::string &str, Color col, bool center = false) {
    auto *font = RelaySlateUi::BodyFont();
    if (!font)
      font = inputFont();
    int x = r.mX + (center ? (r.mWidth - font->StringWidth(str)) / 2 : 4);
    int y = RelaySlateUi::BaselineY(r.mY, r.mHeight, font);
    Graphics clipped(*g);
    clipped.mClipRect = r.Intersection(g->mClipRect);
    auto clip = clipped.mClipRect;
    font->DrawString(&clipped, x + 1, y + 1, str, Color(10, 12, 16, col.mAlpha), clip);
    font->DrawString(&clipped, x, y, str, col, clip);
  };

  auto ensureEmojiLoaded = [&](const std::string &id, std::string *outLabel = nullptr) -> bool {
    for (auto &p : s.packs) {
      if (p.id != id)
        continue;
      if (outLabel && !p.label.empty())
        *outLabel = p.label;
      if (p.path.empty())
        return false;
      auto it = std::find_if(s.images.begin(), s.images.end(),
                             [&](auto &item) { return item.first == p.cacheKey; });
      if (it == s.images.end()) {
        if (s.images.size() >= 24)
          s.images.pop_back();
        s.images.emplace_front(p.cacheKey, std::unique_ptr<GLImage>(app->GetImage(p.path)));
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
        auto it = std::find_if(s.images.begin(), s.images.end(),
                               [&](auto &item) { return item.first == p.cacheKey; });
        if (it == s.images.end()) {
          if (s.images.size() >= 24)
            s.images.pop_back();
          s.images.emplace_front(p.cacheKey, std::unique_ptr<GLImage>(app->GetImage(p.path)));
        } else
          s.images.splice(s.images.begin(), s.images, it);
        auto img = s.images.front().second.get();
        if (img && img->GetWidth() == 128 * p.frames && img->GetHeight() == 128) {
          Graphics draw(*g);
          draw.SetLinearBlend(true);
          draw.SetColorizeImages(true);
          draw.SetColor(Color(255, 255, 255, alpha));
          const int frameIndex =
              p.frames <= 1 || p.fps <= 0
                  ? 0
                  : int((ribbon ? now - ribbon->start : now) * p.fps / 1000 % p.frames);
          draw.DrawImage(img, r, Rect(frameIndex * 128, 0, 128, 128));
          return true;
        }
        break;
      }
    if (ribbon)
      return false;
    label = "[" + label + "]";
    drawLabel(r, label, RelaySlateUi::SmallFont(), Color(255, 235, 183, alpha), DS_ALIGN_CENTER, true);
    return false;
  };

  auto cd = [&](int i) {
    return now < s.until[i]
               ? std::to_string((s.until[i] - now + 999) / 1000) + "s"
               : std::string{};
  };

  auto measure = [](std::string_view str) { return inputFont()->StringWidth(str); };
  auto identity = [&](const Message &m, int a) {
    const bool isSystem = (m.sender == 0 && !online(b) && m.label == app->GetString("RELAY_CORRUPT_PACT_SYSTEM", "System")) ||
                          (online(b) && m.sender == 0);
    bool mine = !isSystem && (!online(b) || m.sender == s.self);
    auto suffix = online(b) ? identitySuffix(m.label) : std::string_view{};
    bool observer = suffix.starts_with("(观战");
    Color tag = isSystem ? Color(245, 215, 110, a)
                : mine ? Color(118, 238, 146, a)
                : observer ? Color(204, 178, 255, a)
                : suffix.ends_with("·2P)") || m.label.ends_with("-2P") ? Color(79, 195, 247, a)
                : Color(255, 183, 77, a);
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
    return std::tuple{name, tail, tag, isSystem};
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

      for (auto it = s.waiting.begin(); it != s.waiting.end() && s.flying.size() < kMaxTotalFlying;) {
        const auto &m = *it;
        std::string packLabel;
        const bool hasEmojiTexture = m.emoji && ensureEmojiLoaded(m.body, &packLabel);
        auto [name, tail, tag, isSys] = identity(m, hasEmojiTexture ? kEmojiAlpha : kTextAlpha);
        (void)isSys;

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
        const int rx = right - int((now - r.start) * (span + r.width) / r.duration);
        if (r.isBigEmoji) {
          Graphics band(*g);
          band.mClipRect = g->mClipRect.Intersection(Rect(bounds.viewport.mX, bandTop, bounds.viewport.mWidth, bandH));
          const int emojiX = rx + (r.width - r.emojiSize) / 2;
          const int emojiY = bandTop + (bandH - r.emojiSize) / 2;
          icon({emojiX, emojiY, r.emojiSize, r.emojiSize}, r.emoji, kEmojiAlpha, &r);
          if (!r.signature.empty() && sigFont) {
            const int sigW = sigFont->StringWidth(r.signature);
            const int sigX = rx + (r.width - sigW) / 2;
            const int sigBaseY = std::min(bandBottom - 3, emojiY + r.emojiSize - 1);
            for (int dx : {-1, 0, 1})
              for (int dy : {-1, 0, 1})
                if (dx || dy)
                  sigFont->DrawString(&band, sigX + dx, sigBaseY + dy, r.signature,
                                      Color(0, 0, 0, 220), band.mClipRect);
            sigFont->DrawString(&band, sigX, sigBaseY, r.signature, r.color, band.mClipRect);
          }
        } else {
          const int laneTop = bandTop + r.lane * laneHeight;
          const int baseline = RelaySlateUi::BaselineY(laneTop, laneHeight, inputFont());
          Graphics lane(*g);
          lane.mClipRect = g->mClipRect.Intersection(Rect(bounds.viewport.mX, laneTop, bounds.viewport.mWidth, laneHeight));
          for (int dx : {-2, 0, 2})
            for (int dy : {-2, 0, 2})
              if (dx || dy)
                inputFont()->DrawString(&lane, rx + dx, baseline + dy, r.text,
                                        Color(0, 0, 0, kTextAlpha), lane.mClipRect);
          inputFont()->DrawString(&lane, rx, baseline, r.text, r.color, lane.mClipRect);
        }
      }
    }
  }

  // Collapsed entry button
  if (!s.open) {
    const Rect r = l.entry;
    const bool hov = hovered(r);
    const bool downNow = pressed(r);
    drawPill9Slice(hov ? 1 : 0, r, downNow, hov);
    drawHudIcon(1, {r.mX + 10, r.mY + 10 + int(downNow), r.mWidth - 20, r.mHeight - 20});
    if (s.unread) {
      const int bx = r.mX + r.mWidth - 9;
      const int by = r.mY + 9;
      disk(bx + 1, by + 2, 11, ink);
      disk(bx, by, 11, Color::White);
      disk(bx, by, 9, Color(220, 38, 28));
      drawLabel({bx - 9, by - 9, 18, 18}, std::to_string(s.unread),
                RelaySlateUi::SmallBoldFont(), Color::White, DS_ALIGN_CENTER, false);
    }
    return;
  }

  // Expanded Scheme C semi-transparent main chat panel
  drawFrame9Slice(l.panel);

  // Header title / status notice
  std::string headerTitle;
  Color headerCol = gold;
  if (now < s.noticeUntil) {
    if (!s.customNotice.empty()) {
      headerTitle = s.customNotice;
      headerCol = Color(255, 198, 128);
    } else if (s.notice == "MUTED") {
      headerTitle = app->GetString("RELAY_CHAT_MUTED", "Muted");
      headerCol = Color(255, 138, 128);
    } else {
      headerTitle = app->GetString("RELAY_CHAT_BLOCKED", "Not sent");
      headerCol = Color(255, 168, 128);
    }
  } else {
    headerTitle = online(b) ? app->GetString("RELAY_CHAT_TEAM", "Team chat")
                            : app->GetString("RELAY_CHAT_LOCAL", "In-game chat");
  }
  drawLabel(l.title, headerTitle, RelaySlateUi::HeadingFont(), headerCol, DS_ALIGN_LEFT, true);

  // Danmaku capsule toggle (Icon 7 emerald/gray dot + "弹幕 开 / 关")
  {
    const bool dmOn = app->mClientSettings.mChatDanmakuEnabled;
    const bool hov = hovered(l.danmaku);
    const bool downNow = pressed(l.danmaku);
    drawPill9Slice(hov ? 1 : 0, l.danmaku, downNow, hov);
    const int yOff = int(downNow);
    drawHudIcon(7, {l.danmaku.mX + 6, l.danmaku.mY + 6 + yOff, 14, 14}, !dmOn);
    const std::string dmText = dmOn ? app->GetString("RELAY_CHAT_DANMAKU_ON", "Danmaku On")
                                    : app->GetString("RELAY_CHAT_DANMAKU_OFF", "Danmaku Off");
    const Color dmCol = hov ? darkBronze : (dmOn ? gold : softWhite);
    drawLabel({l.danmaku.mX + 22, l.danmaku.mY + yOff, l.danmaku.mWidth - 26, l.danmaku.mHeight},
              dmText, RelaySlateUi::CompactFont(), dmCol, DS_ALIGN_CENTER, !hov);
  }

  // Refresh & Close icon buttons
  {
    const bool refHov = hovered(l.refresh);
    const bool refDown = pressed(l.refresh);
    drawPill9Slice(refHov ? 1 : 0, l.refresh, refDown, refHov);
    drawHudIcon(2, {l.refresh.mX + 4, l.refresh.mY + 4 + int(refDown), 18, 18});

    const bool clsHov = hovered(l.close);
    const bool clsDown = pressed(l.close);
    drawPill9Slice(clsHov ? 3 : 0, l.close, clsDown, clsHov);
    drawHudIcon(3, {l.close.mX + 4, l.close.mY + 4 + int(clsDown), 18, 18});
  }

  // Subtle header divider
  g->SetColor(bronzeLine);
  g->FillRect(l.panel.mX + 14, l.panel.mY + 40, l.panel.mWidth - 28, 1);

  // Message stream
  {
    auto *msgFont = RelaySlateUi::BodyFont();
    if (!msgFont)
      msgFont = inputFont();
    auto measureMsg = [&](std::string_view sv) { return msgFont->StringWidth(sv); };
    const int msgW = l.log.mWidth - 8;
    int y = l.log.mY + l.log.mHeight;
    Graphics logClip(*g);
    logClip.mClipRect = l.log.Intersection(g->mClipRect);

    for (int i = s.scroll; i < int(q.size()); ++i) {
      const auto &m = q[q.size() - 1 - i];
      auto [name, tail, tag, isSys] = identity(m, 255);
      auto fitLabel = [&](int width) { return fitText(name, width, measureMsg, tail); };
      std::vector<std::string> lines;
      std::string row;
      if (!m.emoji) {
        for (size_t pos = 0; pos < m.body.size();) {
          size_t end = pos + 1;
          while (end < m.body.size() && (m.body[end] & 0xc0) == 0x80)
            ++end;
          auto ch = m.body.substr(pos, end - pos);
          if (msgFont->StringWidth(row + ch) > msgW - 10) {
            lines.push_back(row);
            row.clear();
          }
          row += ch;
          pos = end;
        }
        lines.push_back(row);
      }
      const int h = m.emoji ? 52 : 20 + 18 * int(lines.size());
      y -= h + 4;
      if (y + h <= l.log.mY)
        break;
      Rect r(l.log.mX + 2, y, msgW, h);
      // Lightweight translucent tint for contrast without obscuring the translucent frame
      BattleHud::DrawBeveledRect(&logClip, r.mX, r.mY, r.mWidth, r.mHeight, 3,
                                 isSys ? Color(68, 52, 24, 92) : Color(18, 14, 10, 72));
      const std::string senderText = isSys ? ("[" + name + "]") : fitLabel(m.emoji ? msgW - 56 : msgW - 8);
      text({r.mX + 3, y + 1, m.emoji ? msgW - 52 : msgW - 6, m.emoji ? h : 19}, senderText, tag);
      if (m.emoji)
        icon({r.mX + msgW - 46, y + 6, 40, 40}, m.body);
      int ty = y + 19;
      const Color bodyCol = isSys ? Color(245, 232, 184) : Color(242, 246, 252);
      for (const auto &str : lines) {
        text({r.mX + 3, ty, msgW - 6, 18}, str, bodyCol);
        ty += 18;
      }
    }
    if (q.size() > 1) {
      const Rect r = l.log;
      const int barH = std::max(18, r.mHeight / int(q.size()));
      fill({r.mX + r.mWidth - 4, r.mY, 3, r.mHeight}, Color(20, 14, 10, 140), 1);
      fill({r.mX + r.mWidth - 4,
            r.mY + r.mHeight - barH - (r.mHeight - barH) * s.scroll / int(q.size() - 1),
            3, barH},
           gold, 1);
    }
  }

  // Bottom bar: Normal mode vs QuickChatEdit mode
  if (!s.quickEditActive) {
    const bool emojiActive = (s.popover == PopoverMode::Emoji);
    const bool emojiHov = hovered(l.emojiBtn);
    const bool emojiDown = pressed(l.emojiBtn);
    drawPill9Slice((emojiActive || emojiHov) ? 1 : 0, l.emojiBtn, emojiDown, emojiHov);
    drawHudIcon(0, {l.emojiBtn.mX + 4, l.emojiBtn.mY + 6 + int(emojiDown), 22, 22});

    const bool quickActive = (s.popover == PopoverMode::QuickSend || s.popover == PopoverMode::QuickManage);
    const bool quickHov = hovered(l.quickBtn);
    const bool quickDown = pressed(l.quickBtn);
    drawPill9Slice((quickActive || quickHov) ? 1 : 0, l.quickBtn, quickDown, quickHov);
    drawHudIcon(1, {l.quickBtn.mX + 4, l.quickBtn.mY + 6 + int(quickDown), 22, 22});

    const bool sendHov = hovered(l.send);
    const bool sendDown = pressed(l.send);
    const std::string sendCd = cd(0);
    drawPill9Slice(2, l.send, sendDown, sendHov, !sendCd.empty());
    Rect sendLbl = l.send;
    sendLbl.mY += int(sendDown);
    drawLabel(sendLbl, sendCd.empty() ? app->GetString("RELAY_CHAT_SEND", "Send") : sendCd,
              RelaySlateUi::BodyFont(), sendCd.empty() ? warmIvory : Color(190, 198, 210), DS_ALIGN_CENTER, true);
  } else {
    const bool saveHov = hovered(l.editSave);
    const bool saveDown = pressed(l.editSave);
    drawPill9Slice(1, l.editSave, saveDown, saveHov);
    Rect saveLbl = l.editSave;
    saveLbl.mY += int(saveDown);
    drawLabel(saveLbl, app->GetString("RELAY_CHAT_EDIT_SAVE", "Save"),
              RelaySlateUi::BodyFont(), darkBronze, DS_ALIGN_CENTER, false);

    const bool cancelHov = hovered(l.editCancel);
    const bool cancelDown = pressed(l.editCancel);
    drawPill9Slice(3, l.editCancel, cancelDown, cancelHov);
    Rect cancelLbl = l.editCancel;
    cancelLbl.mY += int(cancelDown);
    drawLabel(cancelLbl, app->GetString("RELAY_CHAT_EDIT_CANCEL", "Cancel"),
              RelaySlateUi::BodyFont(), warmIvory, DS_ALIGN_CENTER, true);
  }

  // Main input trough (shared by normal chat and QuickChatEdit mode — zero IME conflict!)
  {
    const Rect inRect = l.activeInput(s.quickEditActive);
    const Color borderCol = s.quickEditActive ? gold : (s.focus ? Color(224, 186, 98, 255) : Color(138, 102, 62, 220));
    RelaySlateUi::DrawClosedBeveledBox(g, {inRect.mX, inRect.mY, inRect.mWidth, inRect.mHeight}, 2,
                                       Color(22, 16, 12, 196), borderCol, s.quickEditActive ? 2 : 1, true);
    auto &e = s.editor;
    auto area = inputArea(inRect);
    auto font = inputFont();
    std::string input = e.mInputText;
    input.insert(e.mCursorPos, e.mCompositionText);
    auto prefix = [&](size_t pos) {
      return font->StringWidth(std::string_view(input).substr(0, pos));
    };
    int caret = prefix(e.mCursorPos + e.compositionCaret);
    e.reveal(caret, area.mWidth - 2, font->StringWidth(input));
    int origin = area.mX - e.mScrollOffsetX;
    int baseline = RelaySlateUi::BaselineY(area.mY, area.mHeight, font);
    Graphics field(*g);
    field.mClipRect = area.Intersection(g->mClipRect);
    if (input.empty() && !s.focus) {
      const std::string hint = s.quickEditActive
                                   ? app->GetString("RELAY_CHAT_EDIT_HINT", "Editing quick phrase...")
                                   : app->GetString("RELAY_CHAT_HINT", "Tap to type...");
      drawLabel(area, hint, RelaySlateUi::CompactFont(), Color(206, 188, 158, 215), DS_ALIGN_LEFT, false);
    } else if (input.empty() && s.quickEditActive) {
      drawLabel(area, app->GetString("RELAY_CHAT_EDIT_HINT", "Editing quick phrase..."),
                RelaySlateUi::CompactFont(), Color(216, 196, 148, 165), DS_ALIGN_LEFT, false);
    } else {
      font->DrawString(&field, origin + 1, baseline + 1, input, Color(10, 10, 12, 220), field.mClipRect);
      font->DrawString(&field, origin, baseline, input, warmIvory, field.mClipRect);
    }
    if (!e.mCompositionText.empty()) {
      int start = prefix(e.mCursorPos);
      field.SetColor(gold);
      field.FillRect(origin + start, baseline + 3,
                     prefix(e.mCursorPos + e.mCompositionText.size()) - start, 2);
    }
    if (s.focus) {
      Rect cursor(origin + caret, inRect.mY + 7, 2, inRect.mHeight - 14);
      if (cursor != s.imeRect) {
        app->SetTextInputRect(cursor);
        s.imeRect = cursor;
      }
      if ((now - s.blinkStart) / 500 % 2 == 0) {
        field.SetColor(s.quickEditActive ? gold : mint);
        field.FillRect(cursor);
      }
    }
  }

  // Right mutually-exclusive 3-state popover (Emoji / QuickSend / QuickManage)
  if (s.popover == PopoverMode::None)
    return;

  auto &store = RelayQuickChatStore::Global();
  store.EnsureLoaded();
  drawFrame9Slice(l.popover);

  // Popover close button (shared across all 3 states)
  {
    const bool clsHov = hovered(l.popClose);
    const bool clsDown = pressed(l.popClose);
    drawPill9Slice(clsHov ? 3 : 0, l.popClose, clsDown, clsHov);
    drawHudIcon(3, {l.popClose.mX + 4, l.popClose.mY + 4 + int(clsDown), 18, 18});
  }

  // Popover top bar
  if (s.popover == PopoverMode::Emoji || s.popover == PopoverMode::QuickSend) {
    const bool isEmoji = (s.popover == PopoverMode::Emoji);
    const bool eHov = hovered(l.tabEmoji);
    const bool eDown = pressed(l.tabEmoji);
    drawPill9Slice((isEmoji || eHov) ? 1 : 0, l.tabEmoji, eDown, eHov);
    drawLabel({l.tabEmoji.mX, l.tabEmoji.mY + int(eDown), l.tabEmoji.mWidth, l.tabEmoji.mHeight},
              app->GetString("RELAY_CHAT_TAB_EMOJI", "Emoji"),
              RelaySlateUi::CompactFont(), (isEmoji || eHov) ? darkBronze : softWhite, DS_ALIGN_CENTER, !(isEmoji || eHov));

    const bool qHov = hovered(l.tabQuick);
    const bool qDown = pressed(l.tabQuick);
    drawPill9Slice((!isEmoji || qHov) ? 1 : 0, l.tabQuick, qDown, qHov);
    drawLabel({l.tabQuick.mX, l.tabQuick.mY + int(qDown), l.tabQuick.mWidth, l.tabQuick.mHeight},
              app->GetString("RELAY_CHAT_TAB_QUICK", "Quick"),
              RelaySlateUi::CompactFont(), (!isEmoji || qHov) ? darkBronze : softWhite, DS_ALIGN_CENTER, !(!isEmoji || qHov));

    if (!isEmoji) {
      const bool mHov = hovered(l.popManage);
      const bool mDown = pressed(l.popManage);
      drawPill9Slice(mHov ? 1 : 0, l.popManage, mDown, mHov);
      const int yOff = int(mDown);
      drawHudIcon(4, {l.popManage.mX + 5, l.popManage.mY + 6 + yOff, 14, 14});
      drawLabel({l.popManage.mX + 20, l.popManage.mY + yOff, l.popManage.mWidth - 24, l.popManage.mHeight},
                app->GetString("RELAY_CHAT_QUICK_MANAGE", "Edit"),
                RelaySlateUi::CompactFont(), mHov ? darkBronze : softWhite, DS_ALIGN_CENTER, !mHov);
    }
  } else {
    // QuickManage top bar
    drawLabel(l.manageTitle, app->GetString("RELAY_CHAT_QUICK_MANAGE_TITLE", "Quick Phrases"),
              RelaySlateUi::BodyFont(), gold, DS_ALIGN_LEFT, true);

    const bool canAdd = store.Items().size() < RelayQuickChatStore::kMaxItems;
    const bool aHov = hovered(l.manageAdd);
    const bool aDown = pressed(l.manageAdd);
    drawPill9Slice((canAdd && aHov) ? 1 : 0, l.manageAdd, aDown, aHov, !canAdd);
    const int aOff = int(aDown && canAdd);
    drawHudIcon(6, {l.manageAdd.mX + 5, l.manageAdd.mY + 6 + aOff, 13, 13}, !canAdd);
    drawLabel({l.manageAdd.mX + 19, l.manageAdd.mY + aOff, l.manageAdd.mWidth - 22, l.manageAdd.mHeight},
              app->GetString("RELAY_CHAT_QUICK_ADD", "Add"),
              RelaySlateUi::CompactFont(), !canAdd ? Color(150, 152, 158) : (aHov ? darkBronze : softWhite),
              DS_ALIGN_CENTER, !(canAdd && aHov));

    const bool dHov = hovered(l.manageDone);
    const bool dDown = pressed(l.manageDone);
    drawPill9Slice(1, l.manageDone, dDown, dHov);
    drawLabel({l.manageDone.mX, l.manageDone.mY + int(dDown), l.manageDone.mWidth, l.manageDone.mHeight},
              app->GetString("RELAY_CHAT_QUICK_DONE", "Done"),
              RelaySlateUi::CompactFont(), darkBronze, DS_ALIGN_CENTER, false);
  }

  g->SetColor(bronzeLine);
  g->FillRect(l.popover.mX + 14, l.popover.mY + 40, l.popover.mWidth - 28, 1);

  // State 1: Emoji Grid
  if (s.popover == PopoverMode::Emoji) {
    for (int i = 0; i < 12; ++i) {
      const Rect r = l.emojiCell(i);
      const int n = s.page * 12 + i;
      const bool valid = n < int(s.packs.size());
      const bool hot = valid && hovered(r);
      RelaySlateUi::DrawClosedBeveledBox(g, {r.mX, r.mY, r.mWidth, r.mHeight}, 2,
                                         hot ? Color(108, 76, 36, 170) : Color(28, 22, 16, 135),
                                         hot ? gold : Color(120, 92, 58, 160), 1, false);
      if (valid)
        icon(inset(r, 5), s.packs[n].id);
    }
    if (s.packs.empty()) {
      drawLabel(l.popBody, app->GetString("RELAY_CHAT_EMPTY", "No emoji. Tap refresh"),
                RelaySlateUi::BodyFont(), gold, DS_ALIGN_CENTER, true);
    }
    for (int direction : {-1, 1}) {
      if (s.page + direction < 0 || (s.page + direction) * 12 >= int(s.packs.size()))
        continue;
      const Rect btn = l.emojiPageButton(direction);
      const bool hov = hovered(btn);
      const bool downNow = pressed(btn);
      drawPill9Slice(hov ? 1 : 0, btn, downNow, hov);
      drawLabel({btn.mX, btn.mY + int(downNow), btn.mWidth, btn.mHeight},
                direction < 0 ? "<" : ">", RelaySlateUi::BodyFont(),
                hov ? darkBronze : gold, DS_ALIGN_CENTER, !hov);
    }
    const std::string emojiCd = cd(1);
    drawLabel(l.emojiPageLabel(),
              emojiCd.empty() ? std::format("{}/{}", s.page + 1, std::max(1, (int(s.packs.size()) + 11) / 12))
                              : emojiCd,
              RelaySlateUi::CompactFont(), gold, DS_ALIGN_CENTER, true);
    return;
  }

  // State 2: Quick Phrases Send Grid (2 columns, scrollable)
  if (s.popover == PopoverMode::QuickSend) {
    const auto &items = store.Items();
    const int maxS = l.quickSendMaxScroll(int(items.size()));
    s.quickSendScrollY = std::clamp(s.quickSendScrollY, 0, maxS);
    if (items.empty()) {
      drawLabel(l.popBody, app->GetString("RELAY_CHAT_QUICK_EMPTY_LIST", "No quick phrases yet"),
                RelaySlateUi::CompactFont(), softWhite, DS_ALIGN_CENTER, true);
      return;
    }
    const bool onCd = now < s.until[0];
    Graphics vpClip(*g);
    vpClip.mClipRect = l.quickSendViewport.Intersection(g->mClipRect);
    Graphics *prevG = g;
    g = &vpClip;
    for (int i = 0; i < int(items.size()); ++i) {
      const Rect pill = l.quickSendPill(i, s.quickSendScrollY);
      if (pill.mY + pill.mHeight < l.quickSendViewport.mY ||
          pill.mY > l.quickSendViewport.mY + l.quickSendViewport.mHeight)
        continue;
      const bool inVp = l.quickSendViewport.Contains(s.pointerX, s.pointerY);
      const bool hov = !onCd && inVp && pill.Contains(s.pointerX, s.pointerY);
      const bool downNow = !onCd && Captured() && !s.moved && s.quickPressIdx == i && hov;
      drawPill9Slice((hov || downNow) ? 1 : 0, pill, downNow, hov, onCd);
      drawLabel({pill.mX + 8, pill.mY + int(downNow), std::max(1, pill.mWidth - 16), pill.mHeight},
                items[static_cast<std::size_t>(i)], RelaySlateUi::CompactFont(),
                onCd ? Color(165, 168, 175) : ((hov || downNow) ? darkBronze : warmIvory),
                DS_ALIGN_CENTER, !(hov || downNow));
    }
    g = prevG;
    if (maxS > 0) {
      const int sbX = l.quickSendViewport.mX + l.quickSendViewport.mWidth + 2;
      const int sbH = l.quickSendViewport.mHeight;
      const int thumbH = std::max(22, sbH * sbH / (sbH + maxS));
      const int thumbY = l.quickSendViewport.mY + (sbH - thumbH) * s.quickSendScrollY / maxS;
      fill({sbX, l.quickSendViewport.mY, 3, sbH}, Color(20, 14, 10, 140), 1);
      fill({sbX, thumbY, 3, thumbH}, gold, 1);
    }
    return;
  }

  // State 3: Quick Phrases Manage List (1 column + Edit/Delete + footer actions)
  {
    const auto &items = store.Items();
    const int maxS = l.manageMaxScroll(int(items.size()));
    s.quickManageScrollY = std::clamp(s.quickManageScrollY, 0, maxS);
    if (items.empty()) {
      drawLabel(l.manageViewport, app->GetString("RELAY_CHAT_QUICK_EMPTY_LIST", "No quick phrases yet"),
                RelaySlateUi::CompactFont(), softWhite, DS_ALIGN_CENTER, true);
    } else {
      Graphics vpClip(*g);
      vpClip.mClipRect = l.manageViewport.Intersection(g->mClipRect);
      Graphics *prevG = g;
      g = &vpClip;
      const bool inVp = l.manageViewport.Contains(s.pointerX, s.pointerY);
      for (int i = 0; i < int(items.size()); ++i) {
        const Rect row = l.manageRow(i, s.quickManageScrollY);
        if (row.mY + row.mHeight < l.manageViewport.mY ||
            row.mY > l.manageViewport.mY + l.manageViewport.mHeight)
          continue;
        const bool isEditingThis = s.quickEditActive && s.quickEditIndex == i;
        const bool deleteArmed = (s.pendingDeleteIndex == i);
        RelaySlateUi::DrawClosedBeveledBox(g, {row.mX, row.mY, row.mWidth, row.mHeight}, 2,
                                           isEditingThis ? Color(78, 58, 28, 175) : Color(26, 20, 15, 138),
                                           isEditingThis ? gold : Color(122, 92, 58, 165), 1, false);

        const Rect editBtn = l.manageEditBtn(row, deleteArmed);
        const Rect delBtn = l.manageDelBtn(row, deleteArmed);
        const int textW = std::max(24, editBtn.mX - row.mX - 10);
        drawLabel({row.mX + 7, row.mY, textW, row.mHeight},
                  items[static_cast<std::size_t>(i)], RelaySlateUi::CompactFont(),
                  isEditingThis ? gold : warmIvory, DS_ALIGN_LEFT, true);

        const bool eHov = inVp && editBtn.Contains(s.pointerX, s.pointerY);
        const bool eDown = eHov && pressed(editBtn);
        drawPill9Slice((isEditingThis || eHov) ? 1 : 0, editBtn, eDown, eHov);
        drawHudIcon(4, {editBtn.mX + 5, editBtn.mY + 4 + int(eDown), 18, 18});

        const bool dHov = inVp && delBtn.Contains(s.pointerX, s.pointerY);
        const bool dDown = dHov && pressed(delBtn);
        drawPill9Slice((deleteArmed || dHov) ? 3 : 0, delBtn, dDown, dHov);
        if (deleteArmed) {
          drawLabel({delBtn.mX, delBtn.mY + int(dDown), delBtn.mWidth, delBtn.mHeight},
                    app->GetString("RELAY_CHAT_QUICK_CONFIRM", "OK"),
                    RelaySlateUi::SmallBoldFont(), warmIvory, DS_ALIGN_CENTER, true);
        } else {
          drawHudIcon(5, {delBtn.mX + 5, delBtn.mY + 4 + int(dDown), 18, 18});
        }
      }
      g = prevG;
      if (maxS > 0) {
        const int sbX = l.manageViewport.mX + l.manageViewport.mWidth + 2;
        const int sbH = l.manageViewport.mHeight;
        const int thumbH = std::max(22, sbH * sbH / (sbH + maxS));
        const int thumbY = l.manageViewport.mY + (sbH - thumbH) * s.quickManageScrollY / maxS;
        fill({sbX, l.manageViewport.mY, 3, sbH}, Color(20, 14, 10, 140), 1);
        fill({sbX, thumbY, 3, thumbH}, gold, 1);
      }
    }

    // Manage footer actions: [+ 添加自定义短语…] & [恢复默认]
    const bool canAdd = items.size() < RelayQuickChatStore::kMaxItems;
    const bool faHov = hovered(l.manageFooterAdd);
    const bool faDown = pressed(l.manageFooterAdd);
    drawPill9Slice((canAdd && faHov) ? 1 : 0, l.manageFooterAdd, faDown, faHov, !canAdd);
    const int faOff = int(faDown && canAdd);
    drawHudIcon(6, {l.manageFooterAdd.mX + 6, l.manageFooterAdd.mY + 7 + faOff, 14, 14}, !canAdd);
    drawLabel({l.manageFooterAdd.mX + 22, l.manageFooterAdd.mY + faOff,
               std::max(1, l.manageFooterAdd.mWidth - 28), l.manageFooterAdd.mHeight},
              app->GetString("RELAY_CHAT_QUICK_ADD_LONG", "Add custom phrase..."),
              RelaySlateUi::CompactFont(), !canAdd ? Color(150, 152, 158) : (faHov ? darkBronze : softWhite),
              DS_ALIGN_LEFT, !(canAdd && faHov));

    const bool frHov = hovered(l.manageFooterReset);
    const bool frDown = pressed(l.manageFooterReset);
    drawPill9Slice(s.confirmResetPending ? 3 : (frHov ? 1 : 0), l.manageFooterReset, frDown, frHov);
    drawLabel({l.manageFooterReset.mX + 4, l.manageFooterReset.mY + int(frDown),
               std::max(1, l.manageFooterReset.mWidth - 8), l.manageFooterReset.mHeight},
              s.confirmResetPending
                  ? app->GetString("RELAY_CHAT_QUICK_RESTORE_CONFIRM", "Confirm")
                  : app->GetString("RELAY_CHAT_QUICK_RESTORE", "Reset"),
              RelaySlateUi::CompactFont(),
              s.confirmResetPending ? warmIvory : (frHov ? darkBronze : softWhite),
              DS_ALIGN_CENTER, s.confirmResetPending || !frHov);
  }
}
} // namespace Chat
