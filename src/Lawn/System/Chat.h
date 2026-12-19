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
void BeginHud();
void Portrait(uint64_t sender, int right, int top);
void Draw(View, Sexy::Graphics*);
void Start();
void Reset();
void Close(View);
bool Event(const SDL_Event&);
bool Receive(std::string_view);
bool Hit(View, int, int);
bool Captured();
bool IsOpen();
}
