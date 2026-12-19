#include "SpectatorFramePipeline.h"
#include <atomic>
#include <chrono>

namespace RelaySpectatorView
{
using Clock = std::chrono::steady_clock;
static uint64_t Micros(Clock::time_point start)
{
    return std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-start).count();
}

SpectatorFramePipeline::~SpectatorFramePipeline()
{
    {
        std::lock_guard lock(mutex);
        stopping = true;
    }
    tx.notify_one();
    rx.notify_one();
    if (encoder.joinable()) encoder.join();
    if (decoder.joinable()) decoder.join();
}

void SpectatorFramePipeline::Capture(Board& board, std::span<const AudioCue> audio)
{
    if (!encoder.joinable()) encoder = std::thread(&SpectatorFramePipeline::EncodeLoop, this);
    const auto start = Clock::now();
    CaptureRaw(board, audio, staging);
    stats.captureUs = Micros(start);
    {
        std::lock_guard lock(mutex);
        pending.swap(staging);
        queued = true;
        queuedGeneration = generation;
    }
    tx.notify_one();
}

void SpectatorFramePipeline::Idle()
{
    std::lock_guard lock(mutex);
    ++generation;
    queued = ready = false;
}

void SpectatorFramePipeline::EncodeLoop()
{
    std::shared_ptr<RawSpectatorCapture> raw;
    std::string wire;
    for (;;)
    {
        std::unique_lock lock(mutex);
        tx.wait(lock, [&] { return stopping || queued; });
        if (stopping) return;
        raw.swap(pending);
        const auto epoch = queuedGeneration;
        queued = false;
        lock.unlock();
        const auto start = Clock::now();
        FrameStats sample;
        const uint32_t next = sequence == UINT32_MAX ? 1u : sequence+1;
        EncodeRaw(*raw, next, wire, sample);
        sample.encodeUs = Micros(start);
        lock.lock();
        if (generation != epoch || wire.empty()) continue;
        sequence = next;
        output.swap(wire);
        encodedStats = sample;
        ready = true;
    }
}

bool SpectatorFramePipeline::Take(std::string& data)
{
    std::lock_guard lock(mutex);
    if (!ready) return false;
    data.swap(output);
    ready = false;
    stats.encodeUs = encodedStats.encodeUs;
    stats.rawBytes = encodedStats.rawBytes;
    stats.wireBytes = encodedStats.wireBytes;
    stats.dropped = encodedStats.dropped;
    stats.droppedBytes = encodedStats.droppedBytes;
    return true;
}

void SpectatorFramePipeline::Submit(std::string data, uint64_t now)
{
    if (!decoder.joinable()) decoder = std::thread(&SpectatorFramePipeline::DecodeLoop, this);
    {
        std::lock_guard lock(mutex);
        packet.swap(data);
        arrival = now;
        havePacket = true;
    }
    rx.notify_one();
}

void SpectatorFramePipeline::DecodeLoop()
{
    std::array<std::shared_ptr<DecodedSpectatorFrame>, 4> pool;
    size_t cursor = 0;
    std::string data;
    for (;;)
    {
        std::unique_lock lock(mutex);
        rx.wait(lock, [&] { return stopping || havePacket; });
        if (stopping) return;
        packet.swap(data);
        const auto received = arrival;
        havePacket = false;
        lock.unlock();
        const auto start = Clock::now();
        for (int i = 0; i < 4 && pool[cursor].use_count() > 1; ++i) cursor = (cursor+1)%4;
        if (pool[cursor].use_count() > 1) continue;
        std::atomic_thread_fence(std::memory_order_acquire);
        Snapshot next;
        const auto code = Decode(data, next, pool[cursor]);
        cursor = (cursor+1)%4;
        const auto elapsed = Micros(start);
        if (code == DecodeResult::Invalid) continue;
        lock.lock();
        if (code == DecodeResult::Success)
        {
            const auto step = timeline.Push(next.seq, next.captureMs, received, next.scene);
            if (step == SpectatorMath::Timeline::Reject) continue;
            if (step == SpectatorMath::Timeline::Reset)
            {
                older = prev = curr = {};
                resetCache = true;
            }
            older = std::move(prev);
            prev = std::move(curr);
            curr = std::move(next);
            curr.playback = timeline.playback;
        }
        incomingStats.decodeUs = elapsed;
        incomingStats.wireBytes = data.size();
        status = code;
        resultAt = received;
        decoded = true;
    }
}

bool SpectatorFramePipeline::Poll(uint64_t now, Snapshot& display, DecodeResult& code,
    uint64_t& received, size_t& size)
{
    std::lock_guard lock(mutex);
    const bool changed = decoded;
    if (decoded)
    {
        decoded = false;
        code = status;
        received = resultAt;
        size = incomingStats.wireBytes;
        stats.decodeUs = incomingStats.decodeUs;
        if (code != DecodeResult::Success) return true;
    }
    if (resetCache)
    {
        cache.Clear();
        resetCache = false;
    }
    if (!curr.frame) return false;
    stats.delay = timeline.clock.Delay();
    stats.jitter = timeline.clock.jitter;
    stats.interval = timeline.interval;
    const bool early = older.frame && timeline.clock.EarlierPair(double(now), prev.playback);
    const auto& before = early ? older : prev;
    display = early ? prev : curr;
    display.previous = before.frame;
    display.cache = &cache;
    display.stats = &stats;
    if (before.frame)
    {
        display.alpha = RelayCoopFrame::PlaybackClock::Alpha(before.playback, display.playback, double(now)-stats.delay);
        display.previousSeq = before.seq;
    }
    return changed;
}
}
