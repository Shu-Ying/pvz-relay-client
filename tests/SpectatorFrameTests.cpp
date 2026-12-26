#include "../src/Lawn/System/SpectatorFrameMath.h"
#include <cassert>
#include <iostream>

struct Buffer
{
    std::vector<uint8_t> bytes;
    size_t cursor = 0;
    bool valid = true;
    void Byte(unsigned x) { bytes.push_back(uint8_t(x)); }
    uint8_t Byte()
    {
        if (cursor < bytes.size()) return bytes[cursor++];
        valid = false;
        return 0;
    }
};

int main()
{
    using namespace SpectatorMath;
    using namespace RelayCoopFrame;
    for (const auto& input : {std::vector<uint8_t>(192, 0), std::vector<uint8_t>(192, 255),
        std::vector<uint8_t>{0, 2, 255, 3, 0, 255, 1, 17, 255}})
    {
        Buffer b;
        WriteGroups(b, input);
        std::vector<uint8_t> output;
        assert(ReadGroups(b, unsigned(input.size()), 17, output));
        assert(input == output && b.cursor == b.bytes.size());
    }
    std::vector<uint8_t> out;
    Buffer bad{{1, 1, 8, 2}};
    assert(!ReadGroups(bad, 8, 17, out));
    Buffer duplicate{{1, 2, 0, 1, 0, 2}};
    assert(!ReadGroups(duplicate, 8, 17, out));

    std::vector<BudgetCandidate> batch{{0,Priority::Low,27},{1,Priority::Low,18},
        {2,Priority::High,22},{3,Priority::Critical,55},{4,Priority::High,50},{5,Priority::Medium,12}};
    const auto budget = PackPriorityBudget(batch, 90, 1600);
    assert((budget.acceptedIndices == std::vector<size_t>{3,2,5}));
    assert(budget.usedBytes == 89 && budget.truncatedDecorative == 2 && budget.truncatedCritical == 1);
    assert(PackPriorityBudget(batch, 32768, 2).acceptedIndices.size() == 2);

    struct Layout { size_t offset = 1; std::array<bool, 6> canKeep{true,false,true,false,false,true}; } layout;
    std::vector<uint8_t> arcs{99,5};
    arcs.insert(arcs.end(), 39, 1);
    arcs.insert(arcs.end(), 26, 2);
    arcs.push_back(77);
    assert(TrimArcs(arcs, layout, 14) == 39);
    assert(arcs[0] == 99 && arcs[1] == 2 && arcs[2] == 2 && arcs[27] == 2 && arcs[28] == 77);
    assert(TrimArcs(arcs, layout, 1) == 26 && arcs[1] == 0 && arcs[2] == 77);

    Timeline timeline;
    assert(timeline.Push(1,100,10,1) == Timeline::Reset);
    assert(timeline.Push(2,117,27,1) == Timeline::Advance);
    const auto middle = timeline.playback;
    assert(timeline.Push(3,134,44,1) == Timeline::Advance);
    assert(timeline.clock.EarlierPair(42, middle));
    assert(!timeline.clock.EarlierPair(90, middle));
    assert(timeline.Push(2,117,45,1) == Timeline::Reject);
    assert(PlaybackClock::Alpha(0, 20, 60) == 1.25);
    assert(PlaybackClock::Alpha(0, 125, 200) == 1.2);
    assert(InterpolateAnimTime(.25f,.5f,false,1.25f) == .5f);
    assert(!ShouldSnapEntity(0,0,72,0,false,1,1));
    assert(ShouldSnapEntity(0,0,73,0,false,1,1));
    assert(ShouldSnapEntity(0,0,1,0,false,1,257));
    assert(timeline.clock.Delay() == 60);
    assert(SpectatorClock::Alpha(0,20,60) == 1.5);
    assert(SpectatorClock::Alpha(0,125,200) == 1.32);
    assert(timeline.Push(4,400,300,1) == Timeline::Advance);
    assert(timeline.clock.interval > 60 && timeline.clock.Delay() > 120);
    assert(timeline.Push(5,950,850,1) == Timeline::Advance);
    assert(timeline.clock.Delay() == 240);
    assert(timeline.Push(6,1501,1401,1) == Timeline::Reset);
    assert(timeline.Push(7,1518,1418,2) == Timeline::Reset);
    assert(timeline.Push(1,1535,1435,2) == Timeline::Reset);
    FrameMatchCache cache;
    std::vector<int> a{1,2,1}, b{1,1,2,0};
    cache.Match(1,1,2,a,b,[](int id) { return id; });
    assert((cache.prevIndexForCurr == std::vector<int>{0,2,1,-1}));
    cache.Clear();
    timeline = {};
    assert(!timeline.seq && cache.prevIndexForCurr.empty());

    Fragments lan;
    std::string p(1177, 'a'), q(1177, 'b');
    assert(!lan.Push(5,0,2,p));
    assert(!lan.Push(6,1,2,"y"));
    assert(lan.Push(5,1,2,"x") == p+"x");
    assert(!lan.Push(5,0,1,"old"));
    assert(lan.Push(6,0,2,q) == q+"y");
    assert(!lan.Push(8,1,2,"z"));
    assert(!lan.Push(10,1,2,"w"));
    assert(lan.Push(8,0,2,p) == p+"z"); // Still inside the reorder window.
    assert(!lan.Push(8,0,2,p)); // Already delivered.
    assert(!lan.Push(10-Fragments::Window,0,1,"expired"));
    assert(lan.Push(9,0,1,"nine") == "nine");
    assert(lan.Push(10,0,2,q) == q+"w");
    std::cout << "Spectator v37 tests passed"<< std::endl;
}
