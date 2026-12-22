"""Run in an x64 MSVC developer prompt. Compile the live collision and punch code in a small lawn."""
import json
import re
import subprocess
import tempfile
from pathlib import Path

client = Path(__file__).resolve().parents[1]
lawn = client / "src/Lawn"
plant, zombie, board = [(lawn / name).read_text(encoding="utf-8") for name in ("Plant.cpp", "Zombie.cpp", "Board.cpp")]
config = json.loads((client.parent / "server/game_config.json").read_bytes())["bonkchoy"]


def function(source, signature):
    start = source.index(signature)
    return source[start:source.index("\n}", start) + 2]


# Follow the normal zombie's post-initialization override, not the generic bite box.
assert "LoadPlainZombieReanim();" in zombie.split("case ZombieType::ZOMBIE_NORMAL:", 1)[1].split("break;", 1)[0]
body = re.search(r"mZombieRect = Rect\([^;]+;", zombie).group()
bite = re.search(r"mZombieAttackRect = Rect\([^;]+;", function(zombie, "void Zombie::LoadPlainZombieReanim()")).group()
actions = re.search(r"enum BonkAction [^;]+;", (lawn / "Plant.h").read_text(encoding="utf-8")).group()
reach = function(plant, "struct BonkReach") + ";"
for key, fallback in re.findall(r'ActiveGameConfig::Int\("bonkchoy\.(\w+)", (\d+)', reach):
    assert config[key] == int(fallback), key

program = r"""
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <string_view>
#include <vector>
#include "GameConstants.h"
#include "misc/Rect.h"
using Sexy::Rect;
namespace ActiveGameConfig {
    int overrideFront = 0;
    int Int(std::string_view key, int fallback, int, int) {
        return overrideFront && key == "bonkchoy.ult_front_range_px" ? overrideFront : fallback;
    }
}
namespace ExtensionAudio { enum class Slot { BonkPunch, BonkUppercut, BonkFlurry }; }
struct Plant;
struct Zombie;
struct Board {
    std::vector<Plant*> mPlants;
    std::vector<Zombie*> mZombies;
    bool IsCobCannonCompressed() { return false; }
    bool StageHas6Rows() { return false; }
    int GridToPixelY(int, int row) { return row * 100; }
    auto SnapshotZombieIds() { return mZombies; }
    Zombie* ZombieTryToGet(Zombie* z) { return z; }
    Zombie* ZombieGetID(Zombie* z) { return z; }
};
enum class RelayPerkEffect { BonkMaster };
struct App {
    bool master = false;
    const App& GetRelayPerks() const { return *this; }
    bool HasEffect(RelayPerkEffect, SeedType) const { return master; }
    App* mRelay = nullptr;
    bool IsTransferring(Zombie*) { return false; }
    App* ReanimationTryToGet(int) { return nullptr; }
    bool TrackExists(const char*) { return false; }
    void PlayExtensionAudio(ExtensionAudio::Slot) {}
};
namespace CobCannonTuning { constexpr int CompressedOffsetX = 0; }
enum ZombieAttackType { ATTACKTYPE_CHEW };
struct ZombieDrawPosition { int mBodyY = 0, mClipHeight = -200; };
constexpr int CLIP_HEIGHT_LIMIT = -100;
struct Zombie {
    Board* mBoard;
    int mX = 0, mY = 0, mRow = 2, mWidth = 120;
    ZombiePhase mZombiePhase = PHASE_ZOMBIE_NORMAL;
    ZombieType mZombieType = ZOMBIE_NORMAL;
    bool mMindControlled = false, mBlowingAway = false, mIsBlindBox = false, mHasHead = true;
    float mPosX = 0;
    int mBodyHealth = 270, mBodyMaxHealth = 270, mShieldHealth = 0, mExtraHelmHealth = 0, mHelmHealth = 0;
    int hits = 0, uppercuts = 0, pulses = 0;
    float knockback = 0;
    bool TryClampedKnockback(float distance) { knockback += distance; return true; }
    Rect mZombieRect, mZombieAttackRect;
    explicit Zombie(Board* board) : mBoard(board) {
""" + body + bite + r"""
    }
    void GetDrawPos(ZombieDrawPosition&) {}
    bool IsWalkingBackwards() { return false; }
    bool IsVaseDropTarget() { return false; }
    bool IsDeadOrDying() { return false; }
    bool IsFlying() { return false; }
    bool IsTangleKelpTarget() { return false; }
    bool CanHitVaseDrop(unsigned) { return false; }
    bool EffectedByDamage(unsigned) { return true; }
    bool BonkUppercutReady();
    bool CanTargetPlant(Plant*, ZombieAttackType) { return true; }
    Rect GetZombieRect();
    Rect GetZombieAttackRect();
    Plant* FindPlantTarget(ZombieAttackType);
};
struct Plant {
""" + actions + r"""
    Board* mBoard;
    App* mApp;
    SeedType mSeedType = SEED_BONKCHOY;
    int mX = LAWN_XMIN, mY = 0, mRow = 2, mPlantCol = 0, mWidth = LAWN_TILE_WIDTH, mHeight = 80;
    int mBonkAction = BonkIdle, mBonkElapsed = 0, mBonkDuration = 0, mBonkSpeedTicks = 0, mBonkEnergy = 0;
    int mPlantHealth = 350, mPlantMaxHealth = 350, mBodyReanimID = 0;
    bool mDead = false;
    bool IsInPlay() { return true; }
    bool BonkActive() { return mBonkAction >= FlurryStart; }
    int RateAuraPercent() { return 0; }
    int PlantInterval(int duration, int) { return duration; }
    void PlayBodyReanim(const char*, int, int, float) {}
    struct Stars { int bonkHealPercent = 0, bonkSpeedTicks = 0; };
    Stars ActiveStarEffects() { return {}; }
    void BonkHit(Zombie& target, bool upper, bool area) {
        if (area) ++target.pulses;
        else { ++target.hits; target.uppercuts += upper; }
    }
    Rect GetPlantRect();
    void UpdateBonk(bool);
};
"""
program += "\n".join([
    function(board, "int GetRectOverlap("),
    function(plant, "Rect Plant::GetPlantRect()"),
    function(zombie, "Rect Zombie::GetZombieAttackRect()"),
    function(zombie, "Rect Zombie::GetZombieRect()"),
    function(zombie, "Plant* Zombie::FindPlantTarget("),
    function(zombie, "bool Zombie::BonkUppercutReady("),
    reach, function(plant, "void Plant::UpdateBonk("),
])
program += r"""
int main() {
    for (auto type : {SEED_WALLNUT, SEED_TALLNUT}) {
        Board board;
        App app;
        Plant nut{&board, &app, type};
        nut.mX += LAWN_TILE_WIDTH;
        board.mPlants = {&nut};
        Zombie z(&board);
        board.mZombies = {&z};
        for (z.mPosX = BOARD_WIDTH; z.mPosX >= 0; --z.mPosX) {
            z.mX = static_cast<int>(z.mPosX);
            if (z.FindPlantTarget(ATTACKTYPE_CHEW)) break;
        }
        const bool wall = type == SEED_WALLNUT;
        const Rect r = z.GetZombieRect();
        std::printf("nut=%d stop=%d hurt=[%d,%d) center=%d\n", int(type), z.mX, r.mX, r.mX+r.mWidth, r.mX+r.mWidth/2);
        assert(z.mX == LAWN_XMIN + (wall ? 110 : 130));
        assert(r.mX == LAWN_XMIN + (wall ? 146 : 166));
        for (int shift : {-3, 0, 3}) {
            z.mX += shift;
            for (bool low : {false, true}) {
                Plant p{&board, &app};
                z.mBodyHealth = low ? 94 : 270;
                z.hits = z.uppercuts = 0;
                for (int t = 0; t < 28; ++t) p.UpdateBonk(true);
                assert(z.hits == int(wall) && z.uppercuts == int(wall && low));
            }
            Plant p{&board, &app};
            z.mBodyHealth = 270;
            p.mBonkEnergy = 10000;
            p.UpdateBonk(true);
            assert(p.BonkActive() == wall);
            if (wall) {
                Zombie up = z, down = z, outside = z;
                --up.mRow; ++down.mRow; outside.mRow += 2;
                z.pulses = up.pulses = down.pulses = outside.pulses = 0;
                board.mZombies = {&z, &up, &down, &outside};
                for (int t = 0; t < 218; ++t) p.UpdateBonk(true);
                assert(z.pulses == 10 && up.pulses == 10 && down.pulses == 10 && !outside.pulses);
                board.mZombies = {&z};
            }
            z.mX -= shift;
        }
        ActiveGameConfig::overrideFront = 56;
        Plant close{&board, &app};
        close.mBonkEnergy = 10000;
        close.UpdateBonk(true);
        assert(!close.BonkActive());
        ActiveGameConfig::overrideFront = 0;
    }
    for (bool master : {false, true}) {
        Board board;
        App app;
        app.master = master;
        Plant p{&board, &app};
        Zombie primary(&board), secondary(&board), adjacent(&board), far(&board);
        primary.mX = LAWN_XMIN + 60;
        secondary.mX = primary.mX + 5;
        adjacent.mX = primary.mX;
        adjacent.mRow = p.mRow + 1;
        far.mX = primary.mX + 300;
        primary.mBodyHealth = 80;
        board.mZombies = {&primary, &secondary, &adjacent, &far};
        for (int t = 0; t < 28; ++t) p.UpdateBonk(true);
        assert(primary.hits == 1 && primary.uppercuts == 1);
        assert(secondary.hits == int(master));
        assert(primary.knockback == (master ? 40.0f : 0.0f));
        assert(secondary.knockback == (master ? 40.0f : 0.0f));
        assert(adjacent.hits == 0 && far.hits == 0);
        assert(p.mBonkEnergy == (master ? 500 : 0));
        std::printf("Bonk master=%d: primary=%d secondary=%d energy=%d knockback=%.0f\n",
            int(master), primary.hits, secondary.hits, p.mBonkEnergy, primary.knockback);
    }
    for (auto box : {BonkReach::punch(), BonkReach::trigger(), BonkReach::flurry()}) {
        assert(!box.overlaps(300, Rect(300-box.back-42, 0, 42, 115)));
        assert(box.overlaps(300, Rect(300-box.back-41, 0, 42, 115)));
        assert(!box.overlaps(300, Rect(300+box.front, 0, 42, 115)));
        assert(box.overlaps(300, Rect(299+box.front, 0, 42, 115)));
    }
}
"""
with tempfile.TemporaryDirectory() as tmp:
    Path(tmp, "bonk.cpp").write_text(program, encoding="utf-8")
    includes = ["src", "src/SexyAppFramework", "src/SexyAppFramework/platform/default", "../build/windows"]
    subprocess.run(["cl", "/nologo", "/std:c++20", "/EHsc", "/utf-8", "/DNOMINMAX", "/DWINDOWS",
                    *("/I" + str(client / p) for p in includes), "bonk.cpp"], cwd=tmp, check=True)
    subprocess.run([str(Path(tmp, "bonk.exe"))], cwd=tmp, check=True)
