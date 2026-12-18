"""Exercise the real portal teleport and bloomerang flight fragments with stubs.

Run from an x64 MSVC developer prompt: python tests/PortalCompatTests.py
"""
from pathlib import Path
import subprocess
import tempfile

client = Path(__file__).resolve().parents[1]
source = (client / "src/Lawn/Projectile.cpp").read_text(encoding="utf-8")


def extract_body(signature: str, next_signature: str) -> str:
    chunk = source.split(signature, 1)[1]
    chunk = chunk[:chunk.index(next_signature)]
    return chunk[chunk.index("{") + 1:chunk.rindex("}")]


teleport = extract_body("bool Projectile::TryPortalTeleport(", "void Projectile::UpdateBloomerang()")
follow_ground = extract_body("void Projectile::FollowPeaGround()", "Color Projectile::GroundPeaColor()")
bloomerang = extract_body("void Projectile::UpdateBloomerang()", "void Projectile::Update()")

program = r"""
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <map>
#include <vector>

constexpr int RENDER_LAYER_PROJECTILE = 4;
constexpr int REANIM_BLOOMERANG_HIT = 1;
constexpr int REANIM_PLAY_ONCE_FULL_LAST_FRAME = 1;
constexpr int DAMAGE_BYPASSES_SHIELD = 1;
constexpr int DAMAGE_AREA_OR_PIERCING = 2;
constexpr float PeaGroundHeight = 67.0f;
constexpr float PeaGroundOffset = 42.0f;
constexpr float StraightShotGroundClearance = 28.0f;
constexpr int MaxPortalTeleports = 4;

enum ProjectileType { PROJECTILE_PEA = 0, PROJECTILE_BLOOMERANG = 15, PROJECTILE_PRIMAL_PEA = 16 };
enum ProjectileMotion { MOTION_STRAIGHT = 0, MOTION_THREEPEATER = 1 };
enum SeedType { SEED_NONE = 0, SEED_BLOOMERANG = 100 };
using ZombieID = uint32_t;
using AttachmentID = int;
constexpr ZombieID ZOMBIEID_NULL = 0;

struct Rect {
    int mX = 0, mY = 0, mWidth = 0, mHeight = 0;
    Rect() = default;
    Rect(int x, int y, int w, int h) : mX(x), mY(y), mWidth(w), mHeight(h) {}
};
struct GridItem {
    int mGridX = 0, mGridY = 0;
    GridItem() = default;
    GridItem(int x, int y) : mGridX(x), mGridY(y) {}
};
struct Board {
    static int MakeRenderOrder(int, int row, int) { return 500 + row * 10; }
};
struct Spin { void OverrideScale(float, float) {} };
struct Hit {
    int mLoopType = 0;
    void OverrideScale(float, float) {}
};
struct DamageTag {};
struct Relay { bool IsTransferring(ZombieID) { return false; } };
struct Zombie {
    int mRow = 0;
    bool mDead = false, mBlowingAway = false;
    bool IsVaseDropTarget() { return false; }
    bool IsDeadOrDying() { return false; }
    bool IsTangleKelpTarget() { return false; }
    bool EffectedByDamage(unsigned int) { return true; }
    bool CanHitVaseDrop(unsigned int) { return false; }
    Rect GetZombieRect() { return Rect(0, 0, 10, 10); }
    template <typename... Args> void TakeDamage(Args&&...) {}
};
namespace ExtensionAudio { enum class Slot { BloomerangHit }; }
namespace ExtensionPlants {
struct Unit { int hit = 0; };
inline Unit Units[1];
inline int Index(SeedType) { return 0; }
}
namespace ImageLib { inline bool HasExtension(int) { return false; } }
template <typename T> void SetBit(T& theValue, int theBit, bool theOn)
{
    if (theOn) theValue |= (1u << theBit);
    else theValue &= ~(1u << theBit);
}

struct Fixture {
    Fixture* mApp = this;
    Fixture* mBoard = this;
    Relay* mRelay = nullptr;
    float mPosX = 0, mPosY = 0, mPosZ = 0, mVelX = 0, mVelY = 0, mVelZ = 0, mShadowY = 0;
    bool mDead = false;
    ProjectileMotion mMotionType = MOTION_STRAIGHT;
    ProjectileType mProjectileType = PROJECTILE_PRIMAL_PEA;
    int mProjectileAge = 0;
    int mDamageRangeFlags = 0;
    int mRenderOrder = 0;
    int mWidth = 40, mHeight = 40;
    int mX = 0, mY = 0, mRow = 0;
    AttachmentID mAttachmentID = 0;
    int32_t mLastPortalX = -1;
    uint8_t mPortalTeleports = 0;
    int32_t mPortalCooldown = 0;
    int32_t mPortalExitX = -1;
    int32_t mOriginRow = -1;
    bool mSpikedRock = false;
    bool mGroundPea = false;
    int mBarrageHitsLeft = 0;
    std::array<ZombieID, 8> mHitSetOut{}, mHitSetBack{};
    std::array<ZombieID, 6> mBarrageHitIds{};
    std::map<ZombieID, int32_t> mWaveHits;
    int mPassLimit = 3, mReturnBonus = 0, mTurnX = 800, mPassDamage = 20;
    bool mReturning = false;
    float mOriginX = 0;
    SeedType mSourcePlant = SEED_NONE;
    int mSourceSeat = -1, mSourcePlantId = -1, mStarLevelOverride = -1;
    bool roof = false;
    std::vector<Zombie*> mZombies;
    int attachSyncCount = 0;
    float attachSyncX = 0, attachSyncY = 0;

    Rect GetProjectileRect()
    {
        if (mProjectileType == PROJECTILE_PRIMAL_PEA)
            return Rect(mX - 15, mY, mWidth + 15, mHeight);
        return Rect(mX, mY, mWidth, mHeight);
    }
    float GetPosYBasedOnRow(float theX, int theRow) const
    {
        return theRow * 100.0f + (roof && theX < 440.0f ? (440.0f - theX) * 0.25f : 0.0f);
    }
    bool StageHasRoof() const { return roof; }
    void AttachmentUpdateAndMove(AttachmentID, float theX, float theY)
    {
        ++attachSyncCount;
        attachSyncX = theX;
        attachSyncY = theY;
    }
    Spin* FindReanimAttachment(AttachmentID) { return nullptr; }
    void Die() { mDead = true; }
    int GetDamageFlags(Zombie*) { return 0; }
    DamageTag GetDirectDamageTag() { return {}; }
    const void* GetDamageCritSnapshot() const { return nullptr; }
    void PlayExtensionAudio(ExtensionAudio::Slot) {}
    Hit* AddReanimation(float, float, int, int) { return nullptr; }
    int RelayProjectileDamage(int theDamage, Fixture*, bool, Zombie*, bool, unsigned int) { return theDamage; }
    ZombieID ZombieGetID(Zombie* theZombie) { return static_cast<ZombieID>(reinterpret_cast<uintptr_t>(theZombie)); }

    void FollowPeaGround() {
""" + follow_ground + r"""
    }
    bool TryPortalTeleport(GridItem* thePortal, GridItem* theDestinationPortal) {
""" + teleport + r"""
    }
    void UpdateBloomerang() {
""" + bloomerang + r"""
    }
};

int main()
{
    // 1. Spiked 3-star rock teleports across rows and keeps its combat state.
    {
        Fixture f;
        f.mProjectileType = PROJECTILE_PRIMAL_PEA;
        f.mRow = 0;
        f.mPosX = 203.0f;
        f.mX = 203;
        f.mY = 40;
        f.mPosY = 40.0f;
        f.mShadowY = 67.0f;
        f.mSpikedRock = true;
        f.mWaveHits[7] = 2;
        f.mOriginRow = 0;
        GridItem a(2, 0), b(9, 1);
        assert(f.TryPortalTeleport(&a, &b));
        assert(f.mRow == 1);
        assert(f.mPosX == 768.0f);
        assert(f.mX == 768);
        assert(f.mRenderOrder == Board::MakeRenderOrder(RENDER_LAYER_PROJECTILE, 1, 0));
        assert(f.mLastPortalX == 9 && f.mPortalTeleports == 1);
        assert(f.mSpikedRock && f.mWaveHits.at(7) == 2);
        const float expectedDelta = f.GetPosYBasedOnRow(768.0f, 1) - f.GetPosYBasedOnRow(203.0f, 0);
        assert(f.mPosY == 40.0f + expectedDelta);
        assert(f.mShadowY == 67.0f + expectedDelta);
        assert(f.mY == static_cast<int>(f.mPosY + f.mPosZ));
        assert(f.mOriginRow == 0);
        assert(!f.TryPortalTeleport(&a, &b));
    }
    // 2. Ground-hugging barrage rock re-aligns to the new row and keeps pierces/hits.
    {
        Fixture f;
        f.mProjectileType = PROJECTILE_PRIMAL_PEA;
        f.mGroundPea = true;
        f.mSpikedRock = true;
        f.mBarrageHitsLeft = 3;
        f.mBarrageHitIds[0] = 42;
        f.mWaveHits[9] = 1;
        f.mRow = 0;
        f.mPosX = 203.0f;
        f.mX = 203;
        f.roof = true;
        GridItem a(2, 0), b(9, 1);
        assert(f.TryPortalTeleport(&a, &b));
        assert(f.mRow == 1 && f.mPosX == 768.0f);
        const float expectedShadow = f.GetPosYBasedOnRow(f.mPosX + f.mWidth * 0.5f, 1) + 67.0f;
        assert(f.mShadowY == expectedShadow);
        assert(f.mPosY == expectedShadow - 42.0f);
        assert(f.mPosZ == 0.0f);
        assert(f.mX == static_cast<int>(f.mPosX) && f.mY == static_cast<int>(f.mPosY));
        assert(f.mGroundPea && f.mSpikedRock && f.mBarrageHitsLeft == 3 && f.mBarrageHitIds[0] == 42);
        assert(f.mWaveHits.at(9) == 1);
        assert(f.mRenderOrder == Board::MakeRenderOrder(RENDER_LAYER_PROJECTILE, 1, 0));
    }
    // 3. Outbound bloomerang teleports rightwards, syncs its reanim, and can re-enter the exit gate on the way back.
    {
        Fixture f;
        f.mProjectileType = PROJECTILE_BLOOMERANG;
        f.mRow = 0;
        f.mPosX = 195.0f;
        f.mX = 195;
        f.mPosY = 120.0f;
        f.mY = 120;
        f.mReturning = false;
        f.mVelX = 5.0f;
        f.mOriginX = 40.0f;
        f.mOriginRow = 0;
        f.mPassLimit = 3;
        f.mHitSetOut[0] = 11;
        f.mHitSetBack[0] = 22;
        GridItem a(2, 0), b(9, 1);
        assert(f.TryPortalTeleport(&a, &b));
        assert(f.mRow == 1 && f.mPosX == 778.0f);
        assert(!f.mReturning && f.mVelX == 5.0f);
        assert(f.mOriginRow == 0 && f.mOriginX == 40.0f);
        assert(f.mPassLimit == 3 && f.mHitSetOut[0] == 11 && f.mHitSetBack[0] == 22);
        assert(f.mPortalCooldown == 10 && f.mPortalExitX == 775 && f.mPortalTeleports == 1);
        assert(f.mShadowY == f.GetPosYBasedOnRow(778.0f, 1) + 67.0f);
        assert(f.mRenderOrder == Board::MakeRenderOrder(RENDER_LAYER_PROJECTILE, 1, 0));
        assert(f.attachSyncCount == 1 && f.attachSyncX == 778.0f && f.attachSyncY == 120.0f);
        assert(f.mPosY == 120.0f);

        f.mPosX = 755.0f;
        f.mX = 755;
        GridItem b2(9, 1), a2(2, 0);
        assert(!f.TryPortalTeleport(&b2, &a2));
        f.mPortalCooldown = 0;
        assert(!f.TryPortalTeleport(&b2, &a2));
        f.mPosX = 700.0f;
        f.mX = 700;
        assert(!f.TryPortalTeleport(&b2, &a2));

        // Turn around, leave the 45px exit zone, then re-enter the exit gate to return to the original row.
        f.mReturning = true;
        f.mVelX = -5.0f;
        f.mPosX = 725.0f;
        f.mX = 725;
        assert(f.TryPortalTeleport(&b2, &a2));
        assert(f.mRow == 0 && f.mPosX == 182.0f);
        assert(f.mPortalTeleports == 2 && f.attachSyncX == 182.0f);
    }
    // 4. Return teleport preserves hit sets and dies only when crossing originX on the original row.
    {
        Fixture f;
        f.mProjectileType = PROJECTILE_BLOOMERANG;
        f.mRow = 1;
        f.mPosX = 755.0f;
        f.mX = 755;
        f.mPosY = 120.0f;
        f.mY = 120;
        f.mReturning = true;
        f.mVelX = -4.0f;
        f.mOriginX = 40.0f;
        f.mOriginRow = 0;
        f.mPassLimit = 3;
        f.mHitSetOut[0] = 11;
        f.mHitSetBack[0] = 22;
        GridItem b(9, 1), a(2, 0);
        assert(f.TryPortalTeleport(&b, &a));
        assert(f.mRow == 0 && f.mPosX == 182.0f);
        assert(f.mReturning && f.mVelX == -4.0f);
        assert(f.mPassLimit == 3 && f.mHitSetOut[0] == 11 && f.mHitSetBack[0] == 22);
        assert(f.mPortalExitX == 215 && f.mPortalCooldown == 10 && f.mPortalTeleports == 1);
        for (int i = 0; i < 80 && !f.mDead; ++i)
        {
            const float prev = f.mPosX;
            f.UpdateBloomerang();
            if (f.mDead)
                assert(prev > 40.0f && f.mPosX <= 40.0f);
            else
                assert(f.mPosX > 40.0f || prev <= 40.0f);
        }
        assert(f.mDead);
    }
    // 5. Exiting on the plant's left side does not instantly kill; left boundary is the fallback.
    {
        Fixture f;
        f.mProjectileType = PROJECTILE_BLOOMERANG;
        f.mRow = 0;
        f.mPosX = 182.0f;
        f.mX = 182;
        f.mReturning = true;
        f.mVelX = -5.0f;
        f.mOriginX = 300.0f;
        f.mOriginRow = 0;
        for (int i = 0; i < 20; ++i)
        {
            f.UpdateBloomerang();
            assert(!f.mDead);
        }
        assert(f.mPosX < 182.0f);
        for (int i = 0; i < 200 && !f.mDead; ++i)
            f.UpdateBloomerang();
        assert(f.mDead && f.mPosX < -55.0f);

        Fixture g;
        g.mProjectileType = PROJECTILE_BLOOMERANG;
        g.mRow = 0;
        g.mPosX = 120.0f;
        g.mX = 120;
        g.mReturning = false;
        g.mVelX = 1.0f;
        g.mOriginX = 300.0f;
        g.mOriginRow = 0;
        for (int i = 0; i < 20; ++i)
        {
            g.UpdateBloomerang();
            assert(!g.mDead);
        }
    }
    // 6. Both projectile types stop after four portal teleports.
    {
        for (auto type : { PROJECTILE_PRIMAL_PEA, PROJECTILE_BLOOMERANG })
        {
            Fixture f;
            f.mProjectileType = type;
            f.mOriginX = 40.0f;
            f.mOriginRow = 0;
            GridItem a(2, 0), b(9, 1);
            GridItem* portals[2][2] = { { &a, &b }, { &b, &a } };
            const float centerOffset = type == PROJECTILE_PRIMAL_PEA ? 12.0f : 20.0f;
            for (int i = 0; i < 4; ++i)
            {
                GridItem* from = portals[i % 2][0];
                GridItem* to = portals[i % 2][1];
                f.mRow = from->mGridY;
                f.mPosX = from->mGridX * 80 + 55 - centerOffset;
                f.mX = static_cast<int>(f.mPosX);
                f.mLastPortalX = -1;
                f.mPortalCooldown = 0;
                f.mPortalExitX = -1;
                assert(f.TryPortalTeleport(from, to));
            }
            assert(f.mPortalTeleports == 4);
            GridItem* from = portals[0][0];
            GridItem* to = portals[0][1];
            f.mRow = from->mGridY;
            f.mPosX = from->mGridX * 80 + 55 - centerOffset;
            f.mX = static_cast<int>(f.mPosX);
            f.mLastPortalX = -1;
            f.mPortalCooldown = 0;
            f.mPortalExitX = -1;
            const float beforeX = f.mPosX;
            const int beforeRow = f.mRow;
            assert(!f.TryPortalTeleport(from, to));
            assert(f.mPosX == beforeX && f.mRow == beforeRow);
        }
    }
}
"""

with tempfile.TemporaryDirectory() as tmp:
    Path(tmp, "portal.cpp").write_text(program, encoding="utf-8")
    includes = ["src", "src/SexyAppFramework", "src/SexyAppFramework/platform/default", "../build/windows"]
    subprocess.run(["cl", "/nologo", "/std:c++20", "/EHsc", "/utf-8", "/DNOMINMAX", "/DWINDOWS",
                    *("/I" + str(client / p) for p in includes), "portal.cpp"], cwd=tmp, check=True)
    subprocess.run([str(Path(tmp, "portal.exe"))], cwd=tmp, check=True)
