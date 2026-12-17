"""Run from an x64 MSVC developer prompt. Exercise the real drop lambda with fixed rolls."""
from pathlib import Path
import subprocess
import tempfile

client = Path(__file__).resolve().parents[1]
source = (client / "src/Lawn/Plant.cpp").read_text(encoding="utf-8")
production = source.split("void Plant::TriggerProductionEvent(", 1)[1]
drop = production[production.index("int aBonusSun ="):production.index("if (mSeedType == SeedType::SEED_SUNSHROOM)")]
primal = production[production.index("const double chance ="):production.index("mApp->RecordPlantStat")]
twin = production[production.index("aDropPlantSun(CoinType::COIN_SUN, 25);", production.index("const int aLargeSunEvery")):]
twin = twin[:twin.index("mApp->RecordPlantStat")]
refund = source.split("void Plant::RefundDestroyedPlantSun(const Zombie* theAttacker)", 1)[1].split("if (mSeedType != SEED_IMITATER", 1)[0]

program = r"""
#include "Lawn/System/PlantCriticalHits.h"
#include <cassert>
int roll = 2147483647;
int Sexy::Rand() { return roll; }
int Sexy::Rand(int) { return 0; }
int RandRangeInt(int, int upper) { return upper; }
namespace ActiveGameConfig { int Int(const char*, int value, int, int) { return value; } }
struct Stars { int giantSunChancePercent = 25, lossRefundCap = 50; };
Stars ActiveStarEffects() { return {}; }
struct LawnApp {
    struct PlantOwnerScope { PlantOwnerScope(auto&, int) {} };
    using CoopOperatorScope = PlantOwnerScope;
};
struct Attacker { bool mMindControlled = false; };
struct Fixture {
    Fixture* mApp = this;
    Fixture* mBoard = this;
    PlantCriticalHits crits;
    SeedType mSeedType = SEED_SUNFLOWER;
    int mSunCritMisses = 0, mSunCritChargePercent = 0, rhythm = 0, count = 0, total = 0, mX = 0, mY = 0;
    int ChosenBonus() { return 0; }
    Fixture& GetRelayPerks() { return *this; }
    int CriticalRatePercent(SeedType) { return 0; }
    void RecordCriticalRhythm() { ++rhythm; }
    void AddCoin(int, int, CoinType, CoinMotion, int amount) { ++count; total += amount ? amount : 25; }
    struct { bool room = true; bool HasCapacity() { return room; } } mCoins;
    bool mDead = false, mSquished = false, mLevelComplete = false;
    int mStateCountdown = 0, mPlantedSunCost = 75, mGameScene = SCENE_PLAYING, mCoopOperator = 0;
    bool IsInPlay() { return true; }
    bool HasLevelAwardDropped() { return false; }
    int SnowPlantOwner(Fixture*) { return 0; }
    void AddSharedSunPickup(int amount) { total += amount; }
    void destroy(const Attacker* theAttacker)
""" + refund + """
    }
    void produce(bool enabled = true) {
        const auto* aCrits = enabled ? &crits : nullptr;
        const bool aLargeSun = false;
""" + drop + """
        if (mSeedType == SEED_PRIMAL_SUNFLOWER) {
""" + primal + """
        } else if (mSeedType == SEED_TWINSUNFLOWER) {
""" + twin + """
        } else aDropPlantSun(COIN_SUN, 25);
    }
};
int main() {
    Fixture f;
    f.produce(false);
    assert(!f.mSunCritChargePercent && !f.mSunCritMisses);
    f.produce();
    assert(f.mSunCritChargePercent == 20 && f.mSunCritMisses == 1);
    roll = 40000000; // 1.86%, below the 2% pity threshold
    f.produce();
    assert(f.mSunCritChargePercent == 90 && !f.mSunCritMisses && f.rhythm == 1);
    f.crits.globalCritRate = 1;
    f.produce();
    assert(f.mSunCritChargePercent == 60 && f.total == 200);
    Fixture twins;
    twins.mSeedType = SEED_TWINSUNFLOWER;
    twins.produce();
    assert(twins.count == 2 && twins.mSunCritChargePercent == 20 && twins.mSunCritMisses == 1);
    Fixture giant;
    giant.mSeedType = SEED_PRIMAL_SUNFLOWER;
    giant.mSunCritChargePercent = 80;
    giant.produce();
    assert(giant.total == 225 && giant.count == 1 && !giant.mSunCritChargePercent);
    for (bool room : {true, false}) {
        Fixture loss;
        loss.mCoins.room = room;
        loss.mSeedType = SEED_PRIMAL_SUNFLOWER;
        loss.mSunCritChargePercent = 95;
        loss.mSunCritMisses = 3;
        Attacker enemy;
        loss.destroy(&enemy);
        assert(loss.total == 50 && loss.count == int(room));
        assert(loss.mSunCritChargePercent == 95 && loss.mSunCritMisses == 3 && !loss.rhythm);
    }
}
"""
with tempfile.TemporaryDirectory() as tmp:
    Path(tmp, "sun.cpp").write_text(program, encoding="utf-8")
    includes = ["src", "src/SexyAppFramework", "src/SexyAppFramework/platform/default", "../build/windows"]
    subprocess.run(["cl", "/nologo", "/std:c++20", "/EHsc", "/utf-8", "/DNOMINMAX", "/DWINDOWS",
                    *("/I" + str(client / p) for p in includes), "sun.cpp"], cwd=tmp, check=True)
    subprocess.run([str(Path(tmp, "sun.exe"))], cwd=tmp, check=True)
