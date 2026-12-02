#pragma once

#include <memory>
#include <span>
#include <string>
#include <string_view>
#include "PlantStatusView.h"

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

enum class DecodeResult { Success, Invalid, VersionMismatch };

std::string Capture(Board& board);
DecodeResult Decode(std::string_view payload, Snapshot& snapshot);
std::span<const PlantStatusView::PlantEntry> PlantStatuses(const Snapshot& snapshot);
void Draw(Board& board, Sexy::Graphics* graphics, const Snapshot& snapshot);
}
