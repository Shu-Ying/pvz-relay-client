"""Run from an x64 MSVC developer prompt. Exercise the real drop lambda with fixed rolls."""
from pathlib import Path
import subprocess
import tempfile

client = Path(__file__).resolve().parents[1]
source = (client / "src/Lawn/Plant.cpp").read_text(encoding="utf-8")
production = source.split("void Plant::TriggerProductionEvent(", 1)[1]
drop = production[production.index("int aBonusSun ="):production.index("if (mSeedType == SeedType::SEED_SUNSHROOM)")]
primal = production[production.index("const double chance ="):production.index("else if (mSeedType == SeedType::SEED_SUNFLOWER)")]
primal = primal[:primal.rindex("}")]
twin = production[production.index("aDropPlantSun(CoinType::COIN_SUN, 25);", production.index("const int aLargeSunEvery")):]
twin = twin[:twin.index("else if (mSeedType == SeedType::SEED_MARIGOLD)")]
twin = twin[:twin.rindex("}")]
tail = production[production.index("if (aSunflowerProduced > 0)"):production.index("if (aBonusSun > 0 && aCrits->OnSunCrit)")]
refund = source.split("void Plant::RefundDestroyedPlantSun(const Zombie* theAttacker)", 1)[1].split("if (mSeedType != SEED_IMITATER", 1)[0]

program = r"""
#include "Lawn/System/PlantCriticalHits.h"
#include "Lawn/System/PlantStars.h"
#include <cassert>
int roll = 2147483647;
int rangeRoll = 0;
int Sexy::Rand() { return roll; }
int Sexy::Rand(int) { return rangeRoll; }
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
    int64_t primalSunRecorded = 0, statCalls = 0;
    int ChosenBonus() { return 0; }
    Fixture& GetRelayPerks() { return *this; }
    int CriticalRatePercent(SeedType) { return 0; }
    void RecordCriticalRhythm() { ++rhythm; }
    void RecordPlantStat(SeedType plant, PlantStarStat stat, int64_t amount) {
        ++statCalls;
        if (plant == SEED_PRIMAL_SUNFLOWER && stat == PlantStarStat::SunProduced)
            primalSunRecorded += amount;
    }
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
        int64_t aSunflowerProduced = 0;
        int64_t aSunshroomProduced = 0;
        int64_t aPrimalSunflowerProduced = 0;
        const auto* aCrits = enabled ? &crits : nullptr;
        const bool aLargeSun = false;
""" + drop + """
        if (mSeedType == SEED_PRIMAL_SUNFLOWER) {
""" + primal + """
        } else if (mSeedType == SEED_TWINSUNFLOWER) {
""" + twin + """
        } else aDropPlantSun(COIN_SUN, 25);
""" + tail + """
    }
};
int main() {
    Fixture f;
    f.produce(false);
    assert(!f.mSunCritChargePercent && !f.mSunCritMisses);
    f.produce();
    assert(f.mSunCritChargePercent == 10 && f.mSunCritMisses == 1);
    roll = 40000000; // 1.86%, below the 2% pity threshold
    f.produce();
    assert(f.mSunCritChargePercent == 60 && !f.mSunCritMisses && f.rhythm == 1);
    f.crits.globalCritRate = 1;
    f.produce();
    assert(f.mSunCritChargePercent == 0 && f.total == 150);
    assert(!f.primalSunRecorded);

    Fixture twins;
    twins.mSeedType = SEED_TWINSUNFLOWER;
    twins.produce();
    assert(twins.count == 2 && twins.mSunCritChargePercent == 10 && twins.mSunCritMisses == 1);
    assert(!twins.primalSunRecorded);

    // Primal Sunflower records the actual dropped sun (natural 50 / giant 75),
    // not one per production cycle.
    roll = 2147483647;
    rangeRoll = 9999; // no giant sun
    Fixture normal;
    normal.mSeedType = SEED_PRIMAL_SUNFLOWER;
    normal.produce(false);
    assert(normal.total == 50 && normal.count == 1);
    assert(normal.primalSunRecorded == 50 && normal.statCalls == 1);
    rangeRoll = 0; // giant sun
    Fixture giantNatural;
    giantNatural.mSeedType = SEED_PRIMAL_SUNFLOWER;
    giantNatural.produce(false);
    assert(giantNatural.total == 75 && giantNatural.count == 1);
    assert(giantNatural.primalSunRecorded == 75 && giantNatural.statCalls == 1);

    // Critical / full-charge bonus sun is counted by its actual face value too.
    rangeRoll = 9999;
    roll = 2147483647;
    Fixture noCrit;
    noCrit.mSeedType = SEED_PRIMAL_SUNFLOWER;
    noCrit.produce();
    assert(noCrit.total == 50 && noCrit.mSunCritChargePercent == 10 && noCrit.mSunCritMisses == 1);
    assert(noCrit.primalSunRecorded == 50 && noCrit.statCalls == 1);
    Fixture fullCharge;
    fullCharge.mSeedType = SEED_PRIMAL_SUNFLOWER;
    fullCharge.crits.globalCritRate = 1;
    fullCharge.mSunCritChargePercent = 90;
    fullCharge.produce();
    assert(fullCharge.total == 100 && fullCharge.mSunCritChargePercent == 0);
    assert(fullCharge.primalSunRecorded == 100 && fullCharge.statCalls == 1);

    // 3-star loss refund sun is excluded from star progress.
    for (bool room : {true, false}) {
        Fixture loss;
        loss.mCoins.room = room;
        loss.mSeedType = SEED_PRIMAL_SUNFLOWER;
        loss.mStateCountdown = 1;
        loss.mSunCritChargePercent = 95;
        loss.mSunCritMisses = 3;
        Attacker enemy;
        loss.destroy(&enemy);
        loss.destroy(&enemy);
        assert(loss.total == 50 && loss.count == int(room));
        assert(loss.mSunCritChargePercent == 95 && loss.mSunCritMisses == 3 && !loss.rhythm);
        assert(loss.primalSunRecorded == 0 && loss.statCalls == 0);
        Fixture expired;
        expired.mSeedType = SEED_PRIMAL_SUNFLOWER;
        expired.mStateCountdown = 0;
        expired.destroy(&enemy);
        assert(expired.total == 0 && expired.count == 0);
    }
}
"""
with tempfile.TemporaryDirectory() as tmp:
    Path(tmp, "sun.cpp").write_text(program, encoding="utf-8")
    includes = ["src", "src/SexyAppFramework", "src/SexyAppFramework/platform/default", "../build/windows"]
    subprocess.run(["cl", "/nologo", "/std:c++20", "/EHsc", "/utf-8", "/DNOMINMAX", "/DWINDOWS",
                    *("/I" + str(client / p) for p in includes), "sun.cpp"], cwd=tmp, check=True)
    subprocess.run([str(Path(tmp, "sun.exe"))], cwd=tmp, check=True)
