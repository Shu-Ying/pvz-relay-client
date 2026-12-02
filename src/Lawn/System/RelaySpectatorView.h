#pragma once

#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include "PlantStatusView.h"
#include "RelayPerks.h"

class Board;
enum FoleyType : int32_t;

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

struct AudioCue
{
    uint32_t sequence;
    uint8_t code;
};

inline constexpr size_t MaxAudioCues = 12;
bool IsBattleFoley(FoleyType type);
std::optional<uint8_t> SampleCode(intptr_t sample);
std::optional<intptr_t> AudioSample(const AudioCue& cue);
std::span<const AudioCue> AudioCues(const Snapshot& snapshot);
std::string Capture(Board& board, std::span<const AudioCue> audio);
DecodeResult Decode(std::string_view payload, Snapshot& snapshot);
std::span<const PlantStatusView::PlantEntry> PlantStatuses(const Snapshot& snapshot);
std::span<const RelayPerkState::HeldPerk> HeldPerks(const Snapshot& snapshot);
void Draw(Board& board, Sexy::Graphics* graphics, const Snapshot& snapshot);
}
