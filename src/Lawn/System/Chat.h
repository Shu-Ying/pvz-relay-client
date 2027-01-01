#pragma once
#include <string_view>
#include <cstdint>
union SDL_Event;
class Board;
class LawnApp;
namespace Sexy {class Graphics;}
namespace Chat {
struct View {
 LawnApp* mApp;
 Board* board;
 View(Board&);
 View(LawnApp& app):mApp(&app),board(nullptr){}
};
void Draw(View, Sexy::Graphics*);
void Pact(LawnApp&, uint64_t, std::string_view, std::string_view, int, bool local = false);
void SystemNotice(LawnApp&, std::string_view);
void DrawPacts(Sexy::Graphics*);
void Start();
void Reset();
void ReleaseSharedResources();
void Close(View);
bool Event(const SDL_Event&);
bool Receive(std::string_view);
bool Hit(View, int, int);
bool Captured();
bool IsOpen();
}
