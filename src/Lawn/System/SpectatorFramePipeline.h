#pragma once
#include "RelaySpectatorView.h"
#include "SpectatorFrameMath.h"
#include <condition_variable>
#include <mutex>
#include <thread>

namespace RelaySpectatorView
{
// Main-thread owner. Workers only touch owned captures, packets and free pool slots.
class SpectatorFramePipeline
{
    std::mutex mutex;
    std::condition_variable tx, rx;
    bool stopping = false, queued = false, ready = false, havePacket = false, decoded = false;
    std::shared_ptr<RawSpectatorCapture> staging, pending;
    std::string output, packet;
    uint64_t arrival = 0, generation = 0, queuedGeneration = 0;
    uint32_t& sequence;
    FrameStats encodedStats, incomingStats;
    bool resetCache = false;
    DecodeResult status{};
    uint64_t resultAt = 0;
    std::thread encoder, decoder;
    SpectatorMath::Timeline timeline;
    Snapshot older, prev, curr;
    RelayCoopFrame::FrameMatchCache cache;
    void EncodeLoop();
    void DecodeLoop();

public:
    FrameStats stats;
    explicit SpectatorFramePipeline(uint32_t& counter) : sequence(counter) {}
    ~SpectatorFramePipeline();
    void Capture(Board&, std::span<const AudioCue>);
    void Idle();
    bool Take(std::string&);
    void Submit(std::string data, uint64_t now);
    bool Poll(uint64_t now, Snapshot& display, DecodeResult& code, uint64_t& received, size_t& size);
};
}
