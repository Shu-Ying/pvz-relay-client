#pragma once

#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include "PlantStatusView.h"
#include "RelayCoopFrameMath.h"
#include "WaterwayTracks.h"
#include "RelayPerks.h"

namespace BattleHud { struct ElementReadout; }
class Board;
class Plant;
class LawnApp;
enum FoleyType : int32_t;
enum BackgroundType : int32_t;

namespace Sexy
{
class Graphics;
class Image;
}

namespace RelaySpectatorView
{
inline constexpr uint8_t Version = 37;
struct Frame;
using DecodedSpectatorFrame = Frame;
struct RawSpectatorCapture;
struct FrameStats
{
    uint64_t captureUs = 0, encodeUs = 0, decodeUs = 0, drawUs = 0;
    size_t rawBytes = 0, wireBytes = 0, dropped = 0, droppedBytes = 0;
    size_t matched = 0, total = 0;
    double delay = 0, jitter = 0;
    uint32_t interval = 0;
};
struct CoopCaptureData;
struct CoopRenderData;
uint8_t OverrideImageId(const Sexy::Image* image);
Sexy::Image* ResolveOverrideImage(uint8_t id);
void FreezeBurnAsh(Plant& plant);
void DrawBurnAsh(Sexy::Graphics* graphics, const Plant& layer);
void AdvanceBurnAsh(Board& board);
void ClearBurnAshSlot(Board& board, const Plant& replacement);

struct Snapshot
{
    std::shared_ptr<const Frame> frame, previous;
    uint32_t seq = 0, captureMs = 0, previousSeq = 0;
    int scene = 0;
    double playback = 0, alpha = 1;
    RelayCoopFrame::FrameMatchCache* cache = nullptr;
    FrameStats* stats = nullptr;
};

struct CoopPackStats
{
    uint16_t truncatedCritical = 0;
    uint16_t truncatedDecorative = 0;
    size_t rawBytes = 0;
    size_t encodedBytes = 0;
};

struct CoopIntroFrame
{
    int16_t boardX = 0;
    uint16_t revealTick = 0;
    uint8_t revealCard = 0;
    bool chooserVisible = false;
};

struct CoopRawFrame
{
    uint64_t boardEpoch = 0;
    uint32_t hostTick = 0;
    uint32_t frameSeq = 0;
    std::vector<RelayCoopFrame::HotspotEntry> hotspots;
    std::vector<RelayCoopFrame::AudioEvent> audio;
    uint8_t loopedFoley = 0;
    std::shared_ptr<const CoopCaptureData> capture;
    std::optional<CoopIntroFrame> intro;
    std::vector<PlantStatusView::PlantEntry> plantStatuses;
};

struct CoopFrame
{
    uint64_t boardEpoch = 0;
    BackgroundType background{};
    uint32_t hostTick = 0;
    uint32_t frameSeq = 0;
    uint64_t receivedAtMs = 0;
    double playbackMs = 0; // local timeline only, never serialized
    uint16_t truncatedCritical = 0;
    uint16_t truncatedDecorative = 0;
    std::vector<RelayCoopFrame::HotspotEntry> hotspots;
    std::vector<RelayCoopFrame::AudioEvent> audio;
    uint8_t loopedFoley = 0;
    std::shared_ptr<const CoopRenderData> render;
    std::optional<CoopIntroFrame> intro;
    bool readySetPlant = false;
    bool hugeWaveWarning = false;
    std::optional<WaterwayTracks::Visuals> waterwayTracks;
    std::vector<PlantStatusView::PlantEntry> plantStatuses;
};

inline constexpr uint8_t CoopVersion = 9;
inline constexpr size_t MaxCoopPayloadBytes = 32936;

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
void CaptureRaw(Board&, std::span<const AudioCue>, std::shared_ptr<RawSpectatorCapture>&);
void EncodeRaw(RawSpectatorCapture&, uint32_t, std::string&, FrameStats&);
DecodeResult Decode(std::string_view, Snapshot&, std::shared_ptr<Frame>&);
void ResetSpectatorVisuals();
int BossElements(const Snapshot&, BattleHud::ElementReadout*);
std::span<const PlantStatusView::PlantEntry> PlantStatuses(const Snapshot& snapshot);
std::span<const RelayPerkState::HeldPerk> HeldPerks(const Snapshot& snapshot);
Sexy::Image* LoadSceneBackground(BackgroundType background);
void Draw(Board& board, Sexy::Graphics* graphics, const Snapshot& snapshot);
void Draw(LawnApp& app, Sexy::Graphics* graphics, const Snapshot& snapshot, Board* board = nullptr);

CoopRawFrame CaptureCoopRaw(
    Board& board,
    uint64_t boardEpoch,
    uint32_t frameSeq,
    std::span<const RelayCoopFrame::AudioEvent> audio,
    int hoverX = -1, int hoverY = -1);
std::string EncodeCoopRaw(const CoopRawFrame& raw, CoopPackStats* stats = nullptr);
DecodeResult DecodeCoop(std::string_view payload, uint64_t receivedAtMs, CoopFrame& outFrame);
void DrawCoop(
    LawnApp& app,
    Sexy::Graphics* graphics,
    const CoopFrame* prevFrame,
    const CoopFrame& currFrame,
    uint64_t nowMs,
    double renderDelayMs,
    RelayCoopFrame::FrameMatchCache& cache,
    bool* outClamped = nullptr);
void ResetRendererCache();
void SyncCoopLoopingAudio(LawnApp& app, uint8_t mask);
}
