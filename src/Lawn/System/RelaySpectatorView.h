#pragma once

#include <memory>
#include <string>
#include <string_view>

class Board;

namespace Sexy
{
class Graphics;
}

namespace RelaySpectatorView
{
struct Frame;

struct Snapshot
{
    std::shared_ptr<const Frame> frame;
};

std::string Capture(Board& board);
bool Decode(std::string_view payload, Snapshot& snapshot);
void Draw(Board& board, Sexy::Graphics* graphics, const Snapshot& snapshot);
}
