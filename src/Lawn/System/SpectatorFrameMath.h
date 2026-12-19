#pragma once
#include "RelayCoopFrameMath.h"
#include <span>
#include <string>
#include <string_view>
#include <optional>

namespace SpectatorMath
{
template<class Writer>
void WriteGroups(Writer& w, std::span<const uint8_t> groups)
{
    unsigned sparse = 0;
    for (size_t i = 0; i < groups.size(); i += 8)
    {
        unsigned bits = 0;
        for (size_t j = 0; j < 8 && i+j < groups.size(); ++j)
            if (groups[i+j] != 255)
            {
                bits |= 1u << j;
                sparse += groups[i+j] != 0;
            }
        w.Byte(bits);
    }
    w.Byte(sparse);
    for (size_t i = 0; i < groups.size(); ++i)
        if (groups[i] != 255 && groups[i])
        {
            w.Byte(static_cast<unsigned>(i));
            w.Byte(groups[i]);
        }
}

template<class Reader>
bool ReadGroups(Reader& r, unsigned n, unsigned maximum, std::vector<uint8_t>& groups)
{
    if (!n || n > 192) return false;
    groups.assign(n, 255);
    for (unsigned i = 0; i < n; i += 8)
    {
        const auto bits = r.Byte();
        for (unsigned j = 0; j < 8; ++j)
            if (bits & (1u << j))
            {
                if (i+j >= n) return false;
                groups[i+j] = 0;
            }
    }
    const auto count = r.Byte();
    if (count > n) return false;
    for (unsigned k = 0; k < count; ++k)
    {
        const auto i = r.Byte();
        const auto g = r.Byte();
        if (i >= n || groups[i] || !g || g > maximum) return false;
        groups[i] = g;
    }
    return r.valid;
}

// canKeep marks prefix lengths in newest-first selection order.
// WriteArcs emits that selection backwards, so trim the wire prefix.
template<class Bytes, class Layout>
size_t TrimArcs(Bytes& bytes, const Layout& layout, size_t excess)
{
    constexpr size_t stride = 13;
    if (!excess || layout.offset >= bytes.size()) return 0;
    const size_t count = static_cast<uint8_t>(bytes[layout.offset]);
    size_t keep = count - std::min(count, (excess + stride - 1) / stride);
    while (keep && !layout.canKeep[keep]) --keep;
    const size_t removed = (count - keep) * stride;
    auto begin = bytes.begin() + layout.offset + 1;
    bytes.erase(begin, begin + removed);
    bytes[layout.offset] = static_cast<uint8_t>(keep);
    return removed;
}

struct Fragments
{
    struct Slot
    {
        uint32_t seq = 0;
        size_t count = 0, received = 0;
        std::array<std::string, 28> parts;
    };
    std::array<Slot, 2> slots{};
    uint32_t maximum = 0, delivered = 0;

    std::optional<std::string> Push(uint32_t seq, size_t index, size_t count, std::string_view part)
    {
        if (seq <= delivered || (seq < maximum && maximum-seq > 1) ||
            index >= count || count > 28 || part.empty() || part.size() > 1177 ||
            (index+1 < count && part.size() != 1177)) return {};
        if (seq > maximum)
        {
            maximum = seq;
            for (auto& old : slots)
                if (old.seq && seq-old.seq > 1) old = {};
        }
        auto& slot = slots[seq & 1];
        if (!slot.seq) { slot.seq = seq; slot.count = count; }
        if (slot.count != count || !slot.parts[index].empty()) return {};
        slot.parts[index].assign(part);
        if (++slot.received != count) return {};
        std::string data;
        data.reserve(count * 1177);
        for (size_t i = 0; i < count; ++i) data += slot.parts[i];
        delivered = seq;
        for (auto& old : slots)
            if (old.seq && old.seq <= seq) old = {};
        return data;
    }
};

struct Timeline
{
    RelayCoopFrame::PlaybackClock clock;
    uint32_t seq = 0, capture = 0, interval = 0;
    uint64_t arrival = 0;
    int scene = -1;
    double playback = 0;
    enum Result { Reject, Reset, Advance };

    Result Push(uint32_t next, uint32_t stamp, uint64_t now, int background)
    {
        if (!next) return Reject;
        const bool restart = seq > 1 && next == 1 && int32_t(stamp-capture) > 0;
        if (next <= seq && !restart) return Reject;
        const bool reset = !seq || restart || now-arrival > 250 || scene != background;
        interval = reset ? 0 : stamp-capture;
        if (reset)
        {
            clock = {};
            playback = double(now);
        }
        else
            playback = clock.AdvanceMs(playback, double(now), double(now-arrival),
                double(interval), next-seq);
        seq = next;
        capture = stamp;
        arrival = now;
        scene = background;
        return reset ? Reset : Advance;
    }
};
}
