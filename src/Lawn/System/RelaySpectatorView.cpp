#include "WeatherOverlaySystem.h"
#include "RelaySpectatorView.h"
#include "RelaySyncReplicaV2.h"
#include "BattleLighting.h"
#include "WeatherVfx.h"
#include "SeedTrophyFrameStyle.h"
#include "SpectatorFrameMath.h"
#include <chrono>
#include "graphics/GLImage.h"

#include "GameConstants.h"
#include "LawnApp.h"
#include "ProjectVersion.h"
#include "Resources.h"
#include "Lawn/Board.h"
#include "widget/WidgetManager.h"
#include "Lawn/CursorObject.h"
#include "Lawn/Cutscene.h"
#include "Lawn/Coin.h"
#include "Lawn/GridItem.h"
#include "Lawn/LawnMower.h"
#include "Lawn/MessageWidget.h"
#include "Lawn/Plant.h"
#include "Lawn/Projectile.h"
#include "Lawn/SeedPacket.h"
#include "Lawn/Zombie.h"
#include "Lawn/Widget/SeedChooserScreen.h"
#include "LawnEnvironment.h"
#include "PvzpLib/Attachment.h"
#include "PvzpLib/EffectSystem.h"
#include "PvzpLib/PvzpCommon.h"
#include "PvzpLib/PvzpParticle.h"
#include "PvzpLib/Reanimator.h"
#include "ReanimationLawn.h"
#include "ExtensionPlants.h"
#include "MapThemeManager.h"
#include "PoolEffect.h"
#include "ZombieStatusMeter.h"
#include "graphics/Font.h"
#include "graphics/Graphics.h"
#include "graphics/GLInterface.h"
#include "graphics/Image.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>
#include <zlib.h>

namespace RelaySpectatorView
{
namespace
{
constexpr size_t MaxPayloadBytes = 32956;
constexpr size_t EncodeBudget = 32 * 1024;
static_assert(EncodeBudget <= MaxPayloadBytes && EncodeBudget <= MaxCoopPayloadBytes);
constexpr size_t HeaderBytes = 31;
constexpr std::string_view BuildCommit = PVZP_COMMIT_HASH;
static_assert(!BuildCommit.empty() && BuildCommit.size() <= 255);
constexpr size_t MaxDrawables = 1600;
constexpr int MaxTracks = 192;
constexpr int MaxAttachmentDepth = 6;
constexpr uint8_t Codec = 1;
constexpr uint8_t EmptySeedByte = 0xFF;
constexpr uint8_t VersionMask = 0x7f;
constexpr uint8_t CompressedVersion = 0x80 | Version;
constexpr uint8_t HasInnerHelmet = 0x20;
constexpr uint8_t HasOuterHelmet = 0x40;
constexpr uint8_t HasAdditiveColor = 0x80;
constexpr uint8_t FilterMask = 0x1f;
constexpr uint8_t HeadAnchoredHelmet = 0x40; // In the first helmet byte.
static_assert(NUM_FILTER_EFFECTS <= FilterMask);
constexpr uint8_t HiddenTrack = 255;
constexpr int MeterWidth = ZombieStatusMeter::Width;
constexpr uint8_t SampleCodeBase = 128;
static_assert(NUM_FOLEY < SampleCodeBase);
intptr_t* const BattleSamples[] = {
    &SOUND_AWOOGA, &SOUND_BALLOON_POP, &SOUND_BLOVER, &SOUND_BOSSEXPLOSION, &SOUND_BOWLING,
    &SOUND_BOWLINGIMPACT2, &SOUND_DOOMSHROOM, &SOUND_FINALWAVE, &SOUND_GULP, &SOUND_HUGE_WAVE,
    &SOUND_LADDER_ZOMBIE, &SOUND_LIGHTFILL, &SOUND_MINDCONTROLLED, &SOUND_PLANTERN, &SOUND_POTATO_MINE,
    &SOUND_RVTHROW, &SOUND_SIREN, &SOUND_SUKHBIR, &SOUND_THROW, &SOUND_ZOMBIE_ENTERING_WATER,
    &SOUND_ZOMBIESPLASH, &SOUND_DIAMOND, &SOUND_BOING, &SOUND_BONK, &SOUND_BUNGEE_SCREAM,
    &SOUND_SEEDLIFT, &SOUND_SHOVEL, &SOUND_SLOT_MACHINE, &SOUND_TAPGLASS, &SOUND_VASE_BREAKING,
    &SOUND_GRAVEBUTTON, &SOUND_POINTS
};
// Event ID zero is reserved for the loop state in co-op frames. Older readers skip it.
constexpr uint8_t CoopLoopCodeBase = 248;
constexpr FoleyType CoopLoopedFoley[] = {FOLEY_JACKINTHEBOX, FOLEY_DIGGER, FOLEY_RAIN};
static_assert(SampleCodeBase + std::size(BattleSamples) <= ExtensionAudio::Actions.front().firstCode);
static_assert(CoopLoopCodeBase + (1u << std::size(CoopLoopedFoley)) <= 256);

enum class Kind : uint8_t
{
    Animation, Sprite, PlantCel, SquishedPlant, Mower, Meter, DualMeter, ShockIcon,
    DeathMark, FreeCard, PeaShockwave, ReflectedProjectile, RetiredReflectedFrost, BlastParticle, IceLance,
    HudHover
};
// Exclude the garden, menu and credits from battle snapshots.
constexpr bool IsBattleParticle(unsigned type)
{
    return type <= PARTICLE_SCREEN_FLASH || type == PARTICLE_PORTAL_CIRCLE || type == PARTICLE_PORTAL_SQUARE ||
        (type >= PARTICLE_MIND_CONTROL && type <= PARTICLE_ZOMBIE_DAISIES) ||
        type == PARTICLE_STARBURST || type == PARTICLE_PERSENT_PICK_UP_ARROW;
}
static_assert(NUM_PARTICLES <= 256);

Image** const ParticleImages[] = {
    &IMAGE_ZOMBIEDANCERHEAD, &IMAGE_ZOMBIEBACKUPDANCERHEAD,
    &IMAGE_ZOMBIEBOBSLEDHEAD, &IMAGE_ZOMBIELADDERHEAD,
    &IMAGE_ZOMBIEIMPHEAD, &IMAGE_ZOMBIEFOOTBALLHEAD,
    &IMAGE_ZOMBIEPOLEVAULTERHEAD, &IMAGE_REANIM_ZOMBIE_SNORKLE_HEAD,
    &IMAGE_ZOMBIEDIGGERHEAD, &IMAGE_ZOMBIEDOLPHINRIDERHEAD,
    &IMAGE_ZOMBIEYETIHEAD, &IMAGE_REANIM_ZOMBIE_FOOTBALL_LEFTARM_HAND,
    &IMAGE_REANIM_ZOMBIE_PAPER_LEFTARM_LOWER, &IMAGE_REANIM_ZOMBIE_DISCO_OUTERARM_HAND,
    &IMAGE_REANIM_ZOMBIE_BACKUP_INNERARM_HAND, &IMAGE_REANIM_ZOMBIE_BOBSLED_OUTERARM_HAND,
    &IMAGE_REANIM_ZOMBIE_IMP_ARM2, &IMAGE_REANIM_ZOMBIE_YETI_OUTERARM_HAND,
    &IMAGE_ZOMBIEJACKBOXARM, &IMAGE_ZOMBIEDIGGERARM,
    &IMAGE_REANIM_ZOMBIE_OUTERARM_HAND, &IMAGE_ZOMBIE_BOSS_ICEBALL_PARTICLES,
    &IMAGE_REANIM_ZOMBIE_MUSTACHE2, &IMAGE_REANIM_ZOMBIE_MUSTACHE3,
};
static_assert(std::size(ParticleImages) < 128);
using Meter = ZombieStatusMeter::Kind;
enum class Sprite : uint8_t
{
    Pea, SnowPea, Cabbage, Melon, Puff, WinterMelon, FirePea, Star, Spike,
    Basketball, Kernel, Cob, Butter, PlantShadow, NightShadow, Crater, FadingCrater,
    CraterWaterDay, CraterWaterNight, CraterRoofLeft, CraterRoofCenter,
    Ladder, Tombstone, TombstoneMound, Diamond, CoinSilver, CoinGold, ProjectileShadow,
    MagnetScrap, MagnetBucket1, MagnetBucket2, MagnetHelmet1, MagnetHelmet2, MagnetHelmet3,
    MagnetDoor1, MagnetDoor2, MagnetDoor3, MagnetPogo, MagnetLadder1, MagnetLadder2, MagnetLadder3,
    MagnetJackBox, MagnetPickAxe,
    IceBack, IceFront, Vase, LandingDust, JackDebris, JackSmoke, JackSproing, ButterSplat,
    BobsledBack, BobsledFront, BobsledDamaged1, BobsledDamaged2, BobsledCrashed, DroppedVase, BungeeCord, BungeeTarget, SpotlightBack, SpotlightFront, Rock, RockSpike, RockTrail, RockChip, Count
};

// Peer indices may only select an image from these tables.
Image** const SpriteImages[] = {
    &IMAGE_PROJECTILEPEA, &IMAGE_PROJECTILESNOWPEA, &IMAGE_REANIM_CABBAGEPULT_CABBAGE,
    &IMAGE_REANIM_MELONPULT_MELON, &IMAGE_PUFFSHROOM_PUFF1, &IMAGE_REANIM_WINTERMELON_PROJECTILE,
    &IMAGE_PROJECTILEPEA, &IMAGE_PROJECTILE_STAR, &IMAGE_PROJECTILECACTUS,
    &IMAGE_REANIM_ZOMBIE_CATAPULT_BASKETBALL, &IMAGE_REANIM_CORNPULT_KERNAL,
    &IMAGE_REANIM_COBCANNON_COB, &IMAGE_REANIM_CORNPULT_BUTTER, &IMAGE_PLANTSHADOW,
    &IMAGE_PLANTSHADOW2, &IMAGE_CRATER, &IMAGE_CRATER_FADING,
    &IMAGE_CRATER_WATER_DAY, &IMAGE_CRATER_WATER_NIGHT, &IMAGE_CRATER_ROOF_LEFT, &IMAGE_CRATER_ROOF_CENTER,
    &IMAGE_REANIM_ZOMBIE_LADDER_5,
    &IMAGE_TOMBSTONES, &IMAGE_TOMBSTONE_MOUNDS, &IMAGE_REANIM_DIAMOND,
    &IMAGE_REANIM_COIN_SILVER_DOLLAR, &IMAGE_REANIM_COIN_GOLD_DOLLAR, &IMAGE_PEA_SHADOWS,
    &IMAGE_REANIM_ZOMBIE_BUCKET3, &IMAGE_REANIM_ZOMBIE_BUCKET1, &IMAGE_REANIM_ZOMBIE_BUCKET2,
    &IMAGE_REANIM_ZOMBIE_FOOTBALL_HELMET, &IMAGE_REANIM_ZOMBIE_FOOTBALL_HELMET2, &IMAGE_REANIM_ZOMBIE_FOOTBALL_HELMET3,
    &IMAGE_REANIM_ZOMBIE_SCREENDOOR1, &IMAGE_REANIM_ZOMBIE_SCREENDOOR2, &IMAGE_REANIM_ZOMBIE_SCREENDOOR3,
    &IMAGE_ZOMBIEPOGO, &IMAGE_REANIM_ZOMBIE_LADDER_1, &IMAGE_REANIM_ZOMBIE_LADDER_1_DAMAGE1, &IMAGE_REANIM_ZOMBIE_LADDER_1_DAMAGE2,
    &IMAGE_REANIM_ZOMBIE_JACKBOX_BOX, &IMAGE_REANIM_ZOMBIE_DIGGER_PICKAXE,
    &IMAGE_ICETRAP2, &IMAGE_ICETRAP, &IMAGE_SCARY_POT, &IMAGE_DUST_PUFFS,
    &IMAGE_ZOMBOSS_PARTICLES, nullptr, nullptr, &IMAGE_REANIM_CORNPULT_BUTTER_SPLAT,
    &IMAGE_ZOMBIE_BOBSLED_INSIDE, &IMAGE_ZOMBIE_BOBSLED1, &IMAGE_ZOMBIE_BOBSLED2,
    &IMAGE_ZOMBIE_BOBSLED3, &IMAGE_ZOMBIE_BOBSLED4, &IMAGE_SCARY_POT, &IMAGE_BUNGEECORD,
    &IMAGE_BUNGEETARGET, &IMAGE_SPOTLIGHT2, &IMAGE_SPOTLIGHT
};
static_assert(std::size(SpriteImages) == static_cast<size_t>(Sprite::Rock));

Image** const OverrideImages[] = {
    &IMAGE_REANIM_WALLNUT_CRACKED1, &IMAGE_REANIM_WALLNUT_CRACKED2,
    &IMAGE_REANIM_TALLNUT_CRACKED1, &IMAGE_REANIM_TALLNUT_CRACKED2,
    &IMAGE_REANIM_GARLIC_BODY2, &IMAGE_REANIM_GARLIC_BODY3,
    &IMAGE_REANIM_PUMPKIN_DAMAGE1, &IMAGE_REANIM_PUMPKIN_DAMAGE3,
    &IMAGE_REANIM_ZOMBIE_CONE2, &IMAGE_REANIM_ZOMBIE_CONE3,
    &IMAGE_REANIM_ZOMBIE_BUCKET2, &IMAGE_REANIM_ZOMBIE_BUCKET3,
    &IMAGE_REANIM_ZOMBIE_OUTERARM_UPPER2, &IMAGE_REANIM_ZOMBIE_FOOTBALL_LEFTARM_UPPER2,
    &IMAGE_REANIM_ZOMBIE_FOOTBALL_HELMET2, &IMAGE_REANIM_ZOMBIE_FOOTBALL_HELMET3,
    &IMAGE_REANIM_ZOMBIE_SCREENDOOR2, &IMAGE_REANIM_ZOMBIE_SCREENDOOR3,
    &IMAGE_REANIM_ZOMBIE_PAPER_PAPER2, &IMAGE_REANIM_ZOMBIE_PAPER_PAPER3,
    &IMAGE_REANIM_ZOMBIE_PAPER_MADHEAD, &IMAGE_REANIM_ZOMBIE_PAPER_LEFTARM_UPPER2,
    &IMAGE_REANIM_ZOMBIE_FLAG3, &IMAGE_REANIM_ZOMBIE_POLEVAULTER_OUTERARM_UPPER2,
    &IMAGE_REANIM_ZOMBIE_HEAD_GROSSOUT, &IMAGE_REANIM_ZOMBIE_GARGANTUAR_HEAD_REDEYE,
    &IMAGE_REANIM_ZOMBIE_GARGANTUAR_HEAD2_REDEYE, &IMAGE_REANIM_ZOMBIE_GARGANTUAR_HEAD2,
    &IMAGE_REANIM_ZOMBIE_GARGANTUAR_ZOMBIE, &IMAGE_REANIM_ZOMBIE_GARGANTUAR_DUCKXING,
    &IMAGE_REANIM_ZOMBIE_GARGANTUAR_BODY1_2, &IMAGE_REANIM_ZOMBIE_GARGANTUAR_BODY1_3,
    &IMAGE_REANIM_ZOMBIE_GARGANTUAR_OUTERARM_LOWER2, &IMAGE_REANIM_ZOMBIE_GARGANTUAR_FOOT2,
    &IMAGE_BLANK, &IMAGE_REANIM_ZOMBIE_BACKUP_OUTERARM_UPPER2,
    &IMAGE_REANIM_ZOMBIE_BALLOON_OUTERARM_UPPER2, &IMAGE_REANIM_ZOMBIE_BOBSLED_OUTERARM_UPPER2,
    &IMAGE_REANIM_ZOMBIE_BOSS_EYEGLOW_BLUE, &IMAGE_REANIM_ZOMBIE_BOSS_FOOT_DAMAGE1,
    &IMAGE_REANIM_ZOMBIE_BOSS_FOOT_DAMAGE2, &IMAGE_REANIM_ZOMBIE_BOSS_HEAD_DAMAGE1,
    &IMAGE_REANIM_ZOMBIE_BOSS_HEAD_DAMAGE2, &IMAGE_REANIM_ZOMBIE_BOSS_JAW_DAMAGE1,
    &IMAGE_REANIM_ZOMBIE_BOSS_JAW_DAMAGE2, &IMAGE_REANIM_ZOMBIE_BOSS_MOUTHGLOW_BLUE,
    &IMAGE_REANIM_ZOMBIE_BOSS_OUTERARM_HAND_DAMAGE1, &IMAGE_REANIM_ZOMBIE_BOSS_OUTERARM_HAND_DAMAGE2,
    &IMAGE_REANIM_ZOMBIE_BOSS_OUTERARM_THUMB_DAMAGE1, &IMAGE_REANIM_ZOMBIE_BOSS_OUTERARM_THUMB_DAMAGE2,
    &IMAGE_REANIM_ZOMBIE_CATAPULT_POLE, &IMAGE_REANIM_ZOMBIE_CATAPULT_POLE_DAMAGE,
    &IMAGE_REANIM_ZOMBIE_CATAPULT_POLE_DAMAGE_WITHBALL, &IMAGE_REANIM_ZOMBIE_CATAPULT_SIDING_DAMAGE,
    &IMAGE_REANIM_ZOMBIE_DIGGER_HARDHAT2, &IMAGE_REANIM_ZOMBIE_DIGGER_HARDHAT3,
    &IMAGE_REANIM_ZOMBIE_DIGGER_OUTERARM_UPPER2, &IMAGE_REANIM_ZOMBIE_DISCO_OUTERARM_UPPER2,
    &IMAGE_REANIM_ZOMBIE_DOLPHINRIDER_OUTERARM_UPPER2, &IMAGE_REANIM_ZOMBIE_IMP_ARM1_BONE,
    &IMAGE_REANIM_ZOMBIE_JACKBOX_OUTERARM_LOWER2, &IMAGE_REANIM_ZOMBIE_LADDER_OUTERARM_UPPER2,
    &IMAGE_REANIM_ZOMBIE_MUSTACHE2, &IMAGE_REANIM_ZOMBIE_MUSTACHE3,
    &IMAGE_REANIM_ZOMBIE_POGO_OUTERARM_UPPER2, &IMAGE_REANIM_ZOMBIE_POGO_STICK2DAMAGE2,
    &IMAGE_REANIM_ZOMBIE_POGO_STICKDAMAGE2, &IMAGE_REANIM_ZOMBIE_POGO_STICKHANDS2,
    &IMAGE_REANIM_ZOMBIE_SNORKLE_OUTERARM_UPPER2, &IMAGE_REANIM_ZOMBIE_YETI_OUTERARM_UPPER2,
    &IMAGE_REANIM_ZOMBIE_ZAMBONI_1_DAMAGE1, &IMAGE_REANIM_ZOMBIE_ZAMBONI_1_DAMAGE2,
    &IMAGE_REANIM_ZOMBIE_ZAMBONI_2_DAMAGE1, &IMAGE_REANIM_ZOMBIE_ZAMBONI_2_DAMAGE2,
    &IMAGE_REANIM_ZOMBIE_LADDER_1_DAMAGE1, &IMAGE_REANIM_ZOMBIE_LADDER_1_DAMAGE2,
    &IMAGE_REANIM_ZOMBIE_HEAD_SUNGLASSES1, &IMAGE_REANIM_ZOMBIE_HEAD_SUNGLASSES2,
    &IMAGE_REANIM_ZOMBIE_HEAD_SUNGLASSES3, &IMAGE_REANIM_ZOMBIE_HEAD_SUNGLASSES4,
    // Particle override images (severed heads/arms, boss iceball particles) — append-only
    &IMAGE_REANIM_ZOMBIE_BACKUP_INNERARM_HAND, &IMAGE_REANIM_ZOMBIE_BOBSLED_OUTERARM_HAND,
    &IMAGE_REANIM_ZOMBIE_DISCO_OUTERARM_HAND, &IMAGE_REANIM_ZOMBIE_FOOTBALL_LEFTARM_HAND,
    &IMAGE_REANIM_ZOMBIE_IMP_ARM2, &IMAGE_REANIM_ZOMBIE_OUTERARM_HAND,
    &IMAGE_REANIM_ZOMBIE_PAPER_LEFTARM_LOWER, &IMAGE_REANIM_ZOMBIE_SNORKLE_HEAD,
    &IMAGE_REANIM_ZOMBIE_YETI_OUTERARM_HAND, &IMAGE_ZOMBIEBACKUPDANCERHEAD,
    &IMAGE_ZOMBIEBOBSLEDHEAD, &IMAGE_ZOMBIEDANCERHEAD,
    &IMAGE_ZOMBIEDIGGERARM, &IMAGE_ZOMBIEDIGGERHEAD,
    &IMAGE_ZOMBIEDOLPHINRIDERHEAD, &IMAGE_ZOMBIEFOOTBALLHEAD,
    &IMAGE_ZOMBIEIMPHEAD, &IMAGE_ZOMBIEJACKBOXARM,
    &IMAGE_ZOMBIELADDERHEAD, &IMAGE_ZOMBIEPOLEVAULTERHEAD,
    &IMAGE_ZOMBIEYETIHEAD, &IMAGE_ZOMBIE_BOSS_ICEBALL_PARTICLES,
};
static_assert(std::size(OverrideImages) <= 255);

struct Drawable
{
    int order = 0;
    Kind kind = Kind::Sprite;
    bool aboveLightning = false;
    uint8_t type = 0;
    uint8_t cel = 0;
    Color tint = Color::White;
    Color additive = Color(0, 0, 0, 0);
    float x = 0;
    float y = 0;
    float a = 1;
    float b = 0;
    float c = 0;
    float d = 1;
    uint16_t frameStart = 0;
    uint16_t frameCount = 0;
    uint16_t phase = 0;
    int16_t clipBottom = std::numeric_limits<int16_t>::max();
    uint8_t loop = 0;
    uint8_t filter = 0;
    RelayCoopFrame::Priority priority = RelayCoopFrame::Priority::High;
    uint32_t entityId = 0;
    uint8_t entityFlags = 0; // bit 0: hasEntityId, bit 1: discontinuous
    uint16_t animKey = 0;
    Rect particleSource;
    bool particleExtraAdditive = false;
    uint8_t particleImage = 0;
    ZombieHelmVisual helms;
    std::vector<uint8_t> groups;
    std::vector<std::pair<uint8_t, uint8_t>> overrides;
    Rect hoverHitRect;
    Rect hoverFrameRect;
    int16_t hoverTopSlotY = 0;
    std::vector<BattleHud::HoverRow> hoverRows;
};

constexpr uint32_t DefeatZombieEntityClass = 0x60000000u;

struct DrawPose
{
    float x, y;
    uint16_t phase;
    DrawPose(const Drawable& item) : x(item.x), y(item.y), phase(item.phase) {}
};

float PanoramaItemOpacity(const Drawable& item, bool intro, DrawPose pose)
{
    if (item.kind == Kind::BlastParticle)
        return 1.0f;
    const uint32_t entityClass = item.entityId & 0xF0000000u;
    if (entityClass == 0x50000000u || item.kind == Kind::ReflectedProjectile || item.kind == Kind::IceLance ||
        (item.kind == Kind::Sprite && (item.type <= static_cast<uint8_t>(Sprite::Butter) ||
            item.type == static_cast<uint8_t>(Sprite::ProjectileShadow))))
        return GLInterface::ProjectileEdgeOpacity(pose.x);
    if (!intro && (entityClass == 0x20000000u || (entityClass == 0 && !item.aboveLightning)))
        return GLInterface::StreetOpacity(pose.x);
    return 1.0f;
}

class Writer
{
public:
    std::string bytes;
    size_t Position() const { return bytes.size(); }

    void Byte(unsigned value) { bytes.push_back(static_cast<char>(value & 255)); }
    void Word(unsigned value)
    {
        Byte(value);
        Byte(value >> 8);
    }
    void Quantized(float value, float units)
    {
        if (!std::isfinite(value))
            value = 0;
        Word(static_cast<uint16_t>(std::lround(std::clamp(value * units, -32768.0f, 32767.0f))));
    }
};

class Reader
{
public:
    std::string_view remaining;
    bool valid = true;

    uint8_t Byte()
    {
        if (remaining.empty())
        {
            valid = false;
            return 0;
        }
        const auto value = static_cast<uint8_t>(remaining.front());
        remaining.remove_prefix(1);
        return value;
    }
    uint16_t Word()
    {
        const unsigned lo = Byte();
        const unsigned hi = Byte();
        return static_cast<uint16_t>(lo | (hi << 8));
    }
    float Quantized(float units) { return static_cast<int16_t>(Word()) / units; }
};

struct FriendlyIceVisuals
{
    struct Row
    {
        float groundY = 0.0f;
        std::vector<Board::FriendlyIceSegment> segments;
    };
    std::array<Row, MAX_GRID_SIZE_Y> rows;
    std::vector<Board::IceBlastEffect> blasts;
};

struct BattleVisuals
{
    struct Pulse { int top, height; bool left; uint32_t age; };
    struct Mist { int x, y, alpha; };
    struct ZomboniIceRow { int row, minX, posY, alphaTimer; uint16_t meltedMask; };
    uint32_t tick = 0;
    std::vector<Board::LightningArcVfx> arcs;
    std::vector<Board::ReactionVfx> reactions;
    std::vector<Board::PlantingStars> stars;
    std::vector<Pulse> pulses;
    std::vector<Mist> mist;
    std::vector<ZomboniIceRow> iceRows;

    void Draw(Graphics* g) const
    {
        for (const auto& pulse : pulses)
            Board::DrawCharmPulse(g, pulse.top, pulse.height, pulse.left, pulse.age);
        Board::DrawLightningArcs(g, arcs, tick);
        Board::DrawReactionVfxs(g, reactions);
        Board::DrawPlantingStars(g, stars, tick);
    }
};

struct Environment
{
    LawnEnvironment::Fog fog;
    LawnEnvironment::FogGrid fogGrid{};
    LawnEnvironment::FogLooks fogLooks{};
    LawnEnvironment::Rain rain;
    int darkAlpha = -1;
    std::vector<LawnEnvironment::LightSource> lights;
    bool fullPool = false;
    std::optional<LawnEnvironment::Snow> snow;
    std::vector<Board::DriftwoodVisual> driftwood;
    std::optional<WaterwayTracks::Visuals> tracks;
    std::optional<FriendlyIceVisuals> friendlyIce;
    BattleVisuals battle;
};

constexpr uint8_t EnvFog = 1 << 0;
constexpr uint8_t EnvAcidRain = 1 << 1;
constexpr uint8_t EnvLightning = 1 << 2;
constexpr uint8_t EnvFullPool = 1 << 3;
constexpr uint8_t EnvSnow = 1 << 4;
constexpr uint8_t EnvWaterwayTracks = 1 << 5;
constexpr uint8_t EnvHugeWaveWarning = 1 << 6;
constexpr uint8_t EnvFriendlyIce = 1 << 7;
constexpr uint16_t GrowingIceFlag = 0x8000;
constexpr int FogPhaseBits = 13;
constexpr int FogOffsetUnits = 16;
constexpr int RainTickBits = 9;
static_assert(LawnEnvironment::FogPeriod <= (1 << FogPhaseBits));
static_assert(LawnEnvironment::MaxFogOffset * FogOffsetUnits <= std::numeric_limits<int16_t>::max());
static_assert(AcidRain::RainTicks < (1 << RainTickBits));

bool IsVisibleFriendlyIce(const Board::FriendlyIceSegment& segment)
{
    return segment.timer > 0 && segment.startX != segment.endX;
}

// Send transient geometry only. The receiving thread never simulates reactions or
// reads the local board to resolve pool and roof coordinates.
constexpr size_t MaxBursts = 24;
constexpr size_t MaxMistTiles = MAX_GRID_SIZE_X * MAX_GRID_SIZE_Y;

// Encoder-only metadata. A budget cut may leave only a whole number of shots.
struct ArcLayout
{
    size_t offset = 0;
    std::array<bool, MaxBursts + 1> canKeep{true}; // zero arcs always fits
};

template<class Output>
void WriteArcs(Output& writer, const std::vector<Board::LightningArcVfx>& arcs, ArcLayout& layout)
{
    // Shock reactions can insert independent arcs between links of a reed shot.
    // Reserve a contiguous block per shot, newest first. ID zero is independent.
    // Once a whole shot no longer fits, ordinary playback keeps the newest prefix.
    bool full = false;
    struct Group { size_t size = 0, next = 0; };
    std::array<Group, Board::MaxReedChains + 1> groups{};
    for (const auto& arc : arcs)
        ++groups[arc.reedChain].size;
    std::array<const Board::LightningArcVfx*, MaxBursts> selected{};
    size_t count = 0;
    for (auto it = arcs.rbegin(); it != arcs.rend(); ++it)
    {
        if (!it->reedChain)
        {
            if (full) continue;
            if (count < MaxBursts)
                selected[count++] = &*it;
            layout.canKeep[count] = true;
            continue;
        }
        auto& group = groups[it->reedChain];
        if (group.size)
        {
            if (full || group.size > MaxBursts - count)
            {
                if constexpr (!std::is_same_v<Output, Writer>) full = true;
                continue;
            }
            group.next = count;
            count += group.size;
            group.size = 0;
            layout.canKeep[count] = true;
        }
        selected[group.next++] = &*it;
    }
    layout.offset = writer.Position();
    writer.Byte(static_cast<unsigned>(count));
    while (count)
    {
        const auto& arc = *selected[--count];
        writer.Quantized(arc.x1, 8);
        writer.Quantized(arc.y1, 8);
        writer.Quantized(arc.x2, 8);
        writer.Quantized(arc.y2, 8);
        writer.Byte(arc.color.mRed);
        writer.Byte(arc.color.mGreen);
        writer.Byte(arc.color.mBlue);
        writer.Byte(arc.timer);
        writer.Byte(arc.maxTimer);
    }
}

template<class Output>
void WriteBattleVisuals(Output& writer, Board& board, ArcLayout& layout)
{
    writer.Byte(board.mEffectCounter);
    WriteArcs(writer, board.mLightningArcs, layout);
    const auto recent = [&writer](const auto& entries) {
        const auto count = std::min(entries.size(), MaxBursts);
        writer.Byte(static_cast<unsigned>(count));
        return std::span(entries).last(count);
    };
    for (const auto& reaction : recent(board.mReactionVfxs))
    {
        writer.Byte(static_cast<unsigned>(reaction.kind));
        writer.Quantized(reaction.x, 8);
        writer.Quantized(reaction.y, 8);
        writer.Quantized(reaction.radius, 8);
        writer.Byte(reaction.timer);
        writer.Byte(reaction.maxTimer);
    }
    for (const auto& stars : recent(board.mPlantingStars))
    {
        writer.Quantized(static_cast<float>(stars.mX), 1);
        writer.Quantized(static_cast<float>(stars.mY), 1);
        writer.Byte(stars.mCount);
        writer.Byte(board.mEffectCounter - stars.mStartTick);
    }
    for (const auto& pulse : recent(board.mCharmArrivalPulses))
    {
        writer.Quantized(static_cast<float>(board.GridToPixelY(0, pulse.mRow)), 1);
        writer.Byte((board.StageHasPool() ? 1 : 0) | (pulse.mFromLeft ? 2 : 0));
        writer.Byte(board.mEffectCounter - pulse.mStartTick);
    }
    const auto writeZomboniIce = [&writer, &board]() {
        uint8_t iceCount = 0;
        for (int row = 0; row < MAX_GRID_SIZE_Y; ++row)
            if (board.mIceTimer[row] > 0 && board.mIceMinX[row] < BOARD_WIDTH)
                ++iceCount;
        writer.Byte(iceCount);
        if (iceCount == 0)
            return;
        for (int row = 0; row < MAX_GRID_SIZE_Y; ++row)
        {
            if (board.mIceTimer[row] <= 0 || board.mIceMinX[row] >= BOARD_WIDTH)
                continue;
            uint16_t meltedMask = static_cast<uint16_t>(board.mMeltedIceColumns[row]);
            if (board.mHasWaterwayMap)
                for (int col = 0; col < MAX_GRID_SIZE_X; ++col)
                    if (board.IsPoolSquare(col, row))
                        meltedMask |= static_cast<uint16_t>(1u << col);
            writer.Byte(static_cast<unsigned>(row));
            writer.Word(static_cast<unsigned>(std::clamp<int>(board.mIceMinX[row], 0, BOARD_WIDTH)));
            writer.Word(static_cast<unsigned>(board.GridToPixelY(8, row) + 20));
            writer.Byte(static_cast<unsigned>(std::clamp<int>(board.mIceTimer[row], 1, 10)));
            writer.Word(meltedMask);
        }
    };
    if (board.mElementMistFields.empty())
    {
        writer.Byte(0);
        writeZomboniIce();
        return;
    }
    int alpha[MAX_GRID_SIZE_X][MAX_GRID_SIZE_Y]{};
    unsigned count = 0;
    const int rows = board.StageHasPool() ? 6 : 5;
    for (const auto& field : board.mElementMistFields)
        for (int x = std::max(0, field.col - 1); x <= std::min(MAX_GRID_SIZE_X - 1, field.col + 1); ++x)
            for (int y = std::max(0, field.row - 1); y <= std::min(rows - 1, field.row + 1); ++y)
            {
                auto& value = alpha[x][y];
                const int next = std::clamp(field.ticks, 0, 42);
                if (!value && next)
                    ++count;
                value += ((255 - value) * next + 127) / 255;
            }
    writer.Byte(count);
    for (int x = 0; x < MAX_GRID_SIZE_X; ++x)
        for (int y = 0; y < rows; ++y)
            if (alpha[x][y])
            {
                writer.Word(board.GridToPixelX(x, y));
                writer.Word(board.GridToPixelY(x, y) + 20);
                writer.Byte(alpha[x][y]);
            }
    writeZomboniIce();
}

bool ReadBattleVisuals(Reader& reader, BattleVisuals& battle)
{
    battle.tick = reader.Byte();
    const auto readCount = [&reader]() {
        const auto count = reader.Byte();
        if (count > MaxBursts)
            reader.valid = false;
        return reader.valid ? count : 0;
    };
    battle.arcs.resize(readCount());
    for (auto& arc : battle.arcs)
    {
        arc.x1 = reader.Quantized(8);
        arc.y1 = reader.Quantized(8);
        arc.x2 = reader.Quantized(8);
        arc.y2 = reader.Quantized(8);
        const int red = reader.Byte();
        const int green = reader.Byte();
        arc.color = Color(red, green, reader.Byte());
        arc.timer = reader.Byte();
        arc.maxTimer = reader.Byte();
        if (!arc.maxTimer || arc.timer > arc.maxTimer)
            return false;
    }
    battle.reactions.resize(readCount());
    for (auto& v : battle.reactions)
    {
        v.kind = static_cast<Board::ReactionVfx::Kind>(reader.Byte());
        v.x = reader.Quantized(8);
        v.y = reader.Quantized(8);
        v.radius = reader.Quantized(8);
        v.timer = reader.Byte();
        v.maxTimer = reader.Byte();
        if (v.kind > Board::ReactionVfx::Kind::PyroPoison || v.radius < 0 || !v.maxTimer || v.timer > v.maxTimer)
            return false;
    }
    battle.stars.resize(readCount());
    for (auto& stars : battle.stars)
    {
        stars.mX = static_cast<int16_t>(reader.Word());
        stars.mY = static_cast<int16_t>(reader.Word());
        stars.mCount = reader.Byte();
        stars.mStartTick = battle.tick - reader.Byte();
        if (stars.mCount > 10)
            return false;
    }
    battle.pulses.resize(readCount());
    for (auto& pulse : battle.pulses)
    {
        pulse.top = static_cast<int16_t>(reader.Word());
        const auto flags = reader.Byte();
        if (flags > 3)
            return false;
        pulse.height = flags & 1 ? 85 : 100;
        pulse.left = (flags & 2) != 0;
        pulse.age = reader.Byte();
    }
    const auto count = reader.Byte();
    if (count > MaxMistTiles)
        return false;
    battle.mist.resize(count);
    for (auto& tile : battle.mist)
    {
        tile.x = static_cast<int16_t>(reader.Word());
        tile.y = static_cast<int16_t>(reader.Word());
        tile.alpha = reader.Byte();
    }
    const auto iceCount = reader.Byte();
    if (iceCount > MAX_GRID_SIZE_Y)
        return false;
    battle.iceRows.resize(iceCount);
    for (auto& ice : battle.iceRows)
    {
        ice.row = reader.Byte();
        ice.minX = static_cast<int16_t>(reader.Word());
        ice.posY = static_cast<int16_t>(reader.Word());
        ice.alphaTimer = reader.Byte();
        ice.meltedMask = reader.Word();
        if (ice.row >= MAX_GRID_SIZE_Y || ice.minX < 0 || ice.minX > BOARD_WIDTH ||
            ice.alphaTimer < 1 || ice.alphaTimer > 10)
            return false;
    }
    return reader.valid;
}

template<class Output>
ArcLayout WriteEnvironment(Output& writer, Board& board, bool hugeWaveWarning = false)
{
    const auto fog = board.FogVisual();
    const auto rain = board.AcidRainVisual();
    const int darkAlpha = board.RelayLightningDarkAlpha();
    const bool fullPool = board.HasFullPool();
    std::array<int, MAX_GRID_SIZE_Y> iceCounts{};
    for (int row = 0; row < MAX_GRID_SIZE_Y; ++row)
        iceCounts[row] = static_cast<int>(std::ranges::count_if(board.mFriendlyIce[row], IsVisibleFriendlyIce));
    const auto blastCount = std::ranges::count_if(board.mIceBlasts, [](const auto& blast) { return blast.timer > 0; });
    const bool friendlyIce = blastCount > 0 || std::ranges::any_of(iceCounts, [](int count) { return count > 0; });
    writer.Byte((fog.left ? EnvFog : 0) | (rain.shade ? EnvAcidRain : 0) |
        (darkAlpha >= 0 ? EnvLightning : 0) | (fullPool ? EnvFullPool : 0) | (board.HasSnowSkating() ? EnvSnow : 0) |
        (board.HasWaterwayTracks() ? EnvWaterwayTracks : 0) | (hugeWaveWarning ? EnvHugeWaveWarning : 0) |
        (friendlyIce ? EnvFriendlyIce : 0));
    if (fog.left)
    {
        writer.Quantized(fog.offset, FogOffsetUnits);
        writer.Word(fog.phase | ((fog.left - LawnEnvironment::FogLeftMin) << FogPhaseBits));
        for (int column = fog.left; column < MAX_GRID_SIZE_X; ++column)
        {
            for (int alpha : board.mGridCelFog[column])
                writer.Byte(alpha);
            for (int look : board.mGridCelLook[column])
                writer.Byte(look);
        }
    }
    if (rain.shade)
        writer.Word(rain.ticksLeft | (rain.shade << RainTickBits));
    if (darkAlpha >= 0)
    {
        const auto lights = board.LightningLightCenters();
        writer.Byte(darkAlpha);
        writer.Byte(lights.size());
        for (const auto& light : lights)
        {
            writer.Word(light.x);
            writer.Word(light.y);
            writer.Word(light.radiusPx);
        }
    }
    if (fullPool)
    {
        const auto visuals = board.DriftwoodVisuals();
        writer.Byte(visuals.size());
        for (const auto& visual : visuals)
        {
            writer.Quantized(visual.x, 8);
            writer.Quantized(visual.y, 8);
            writer.Quantized(visual.angle, 128);
            writer.Byte(visual.kind);
            writer.Byte(visual.value);
        }
    }
    if (board.HasSnowSkating())
    {
        const auto snow = board.SnowVisual();
        writer.Byte(snow.frozenPool);
        writer.Word(snow.phase);
        writer.Byte(snow.fade);
        writer.Byte(snow.slideTicks);
        writer.Word(snow.columns);
        writer.Byte(snow.warmCells.size());
        for (const auto& cell : snow.warmCells)
            writer.Byte(cell.mX | (cell.mY << 4));
    }
    if (board.HasWaterwayTracks())
        for (const auto& track : board.mWaterwayTracks)
        {
            writer.Byte(track.position);
            writer.Byte(track.moveOwnerSeat ? track.moveOwnerSeat : track.lockOwnerSeat);
        }
    if (friendlyIce)
    {
        for (int row = 0; row < MAX_GRID_SIZE_Y; ++row)
        {
            writer.Byte(iceCounts[row]);
            if (iceCounts[row] == 0)
                continue;
            writer.Quantized(board.GetPosYBasedOnRow(440.0f, row), 8);
            for (const auto& segment : board.mFriendlyIce[row])
                if (IsVisibleFriendlyIce(segment))
                {
                    writer.Quantized(segment.startX, 8);
                    writer.Quantized(segment.endX, 8);
                    writer.Word(segment.timer | (segment.growing ? GrowingIceFlag : 0));
                }
        }
        writer.Byte(blastCount);
        for (const auto& blast : board.mIceBlasts)
            if (blast.timer > 0)
            {
                writer.Quantized(blast.x, 8);
                writer.Quantized(blast.y, 8);
                writer.Byte(blast.timer);
            }
    }
    ArcLayout layout;
    WriteBattleVisuals(writer, board, layout);
    return layout;
}

// Arcs live in the environment for wire compatibility, but yield to entity records.
// Each has four quantized coordinates, RGB and two timers. Drop oldest first.
size_t TrimArcs(std::string& bytes, const ArcLayout& layout, size_t excess)
{
    constexpr size_t stride = 4 * 2 + 3 + 2;
    const size_t offset = layout.offset;
    if (!excess || offset >= bytes.size()) return 0;
    const size_t count = static_cast<uint8_t>(bytes[offset]);
    size_t remove = std::min(count, (excess + stride - 1) / stride);
    while (remove < count && !layout.canKeep[count - remove]) ++remove;
    bytes.erase(offset + 1, remove * stride);
    bytes[offset] = static_cast<char>(count - remove);
    return remove * stride;
}

bool ReadEnvironment(Reader& reader, Environment& environment, bool* hugeWaveWarning = nullptr, bool hasBattleVisuals = true)
{
    const uint8_t flags = reader.Byte();
    if (flags & ~(EnvFog | EnvAcidRain | EnvLightning | EnvFullPool | EnvSnow | EnvWaterwayTracks | EnvFriendlyIce |
        (hugeWaveWarning ? EnvHugeWaveWarning : 0)))
        return false;
    if (hugeWaveWarning)
        *hugeWaveWarning = (flags & EnvHugeWaveWarning) != 0;
    auto& [fog, fogGrid, fogLooks, rain, darkAlpha, lights, fullPool, snowVisual, driftwood, tracks, friendlyIce, battle] = environment;
    if (flags & EnvFog)
    {
        fog.offset = reader.Quantized(FogOffsetUnits);
        const int value = reader.Word();
        fog.phase = value & ((1 << FogPhaseBits) - 1);
        fog.left = LawnEnvironment::FogLeftMin + (value >> FogPhaseBits);
        if (fog.offset < 0 || fog.offset > LawnEnvironment::MaxFogOffset ||
            fog.phase >= LawnEnvironment::FogPeriod || fog.left > LawnEnvironment::FogLeftMax)
            return false;
        for (int column = fog.left; column < MAX_GRID_SIZE_X; ++column)
        {
            for (int& alpha : fogGrid[column])
                alpha = reader.Byte();
            for (int& look : fogLooks[column])
            {
                look = reader.Byte();
                if (look >= 20)
                    return false;
            }
        }
    }
    if (flags & EnvAcidRain)
    {
        const int value = reader.Word();
        rain.ticksLeft = value & ((1 << RainTickBits) - 1);
        rain.shade = value >> RainTickBits;
        if (rain.shade == 0 || rain.shade > LawnEnvironment::AcidRainMaxAlpha || rain.ticksLeft > AcidRain::RainTicks)
            return false;
    }
    if (flags & EnvLightning)
    {
        darkAlpha = reader.Byte();
        const int count = reader.Byte();
        if (count > MAX_GRID_SIZE_X * MAX_GRID_SIZE_Y)
            return false;
        lights.reserve(count);
        for (int index = 0; index < count; ++index)
        {
            const int x = reader.Word();
            const int y = reader.Word();
            const int radiusPx = reader.Word();
            if (x > BOARD_WIDTH || y > BOARD_HEIGHT || radiusPx > BOARD_WIDTH)
                return false;
            lights.push_back({x, y, radiusPx});
        }
    }
    fullPool = (flags & EnvFullPool) != 0;
    if (fullPool)
    {
        const int count = reader.Byte();
        if (count > 132)
            return false;
        driftwood.reserve(count);
        for (int i = 0; i < count; ++i)
        {
            Board::DriftwoodVisual visual{reader.Quantized(8), reader.Quantized(8),
                reader.Quantized(128), reader.Byte(), reader.Byte()};
            if (visual.kind > 2 || (visual.kind == 1 && visual.value > 3) ||
                (visual.kind == 2 && (visual.value < 1 || visual.value > 16)))
                return false;
            driftwood.push_back(visual);
        }
    }
    if (flags & EnvSnow)
    {
        const int frozen = reader.Byte();
        const int phase = reader.Word(), fade = reader.Byte(), slide = reader.Byte(), columns = reader.Word();
        const int count = reader.Byte();
        if (frozen > 1 || phase >= 36000 || fade > 30 || slide > 30 || columns >= (1 << MAX_GRID_SIZE_X) ||
            count > MAX_GRID_SIZE_X * MAX_GRID_SIZE_Y)
            return false;
        auto& snow = snowVisual.emplace(LawnEnvironment::Snow{frozen != 0, phase, fade, slide, columns, {}});
        for (int i = 0; i < count; ++i)
        {
            const int cell = reader.Byte();
            if ((cell & 15) >= MAX_GRID_SIZE_X || (cell >> 4) >= MAX_GRID_SIZE_Y)
                return false;
            snow.warmCells.emplace_back(cell & 15, cell >> 4);
        }
    }
    if (flags & EnvWaterwayTracks)
        for (auto& track : tracks.emplace())
        {
            track.position = reader.Byte();
            track.owner = reader.Byte();
            if (track.position > (WaterwayTracks::RowCount - 1) * WaterwayTracks::CellUnits || track.owner > 2)
                return false;
        }
    if (flags & EnvFriendlyIce)
    {
        auto& visuals = friendlyIce.emplace();
        for (auto& row : visuals.rows)
        {
            const int count = reader.Byte();
            if (count > Board::FriendlyIceSegmentsPerRow)
                return false;
            if (count == 0)
                continue;
            row.groundY = reader.Quantized(8);
            row.segments.reserve(count);
            for (int i = 0; i < count; ++i)
            {
                const float start = reader.Quantized(8);
                const float end = reader.Quantized(8);
                const uint16_t timerAndFlags = reader.Word();
                const int timer = timerAndFlags & ~GrowingIceFlag;
                if (timer < 1 || timer > Board::FriendlyIceLifetime)
                    return false;
                row.segments.push_back({start, end, timer, (timerAndFlags & GrowingIceFlag) != 0});
            }
        }
        const int count = reader.Byte();
        if (count > Board::MaxIceBlasts)
            return false;
        visuals.blasts.reserve(count);
        for (int i = 0; i < count; ++i)
        {
            const float x = reader.Quantized(8);
            const float y = reader.Quantized(8);
            const int timer = reader.Byte();
            if (timer < 1 || timer > Board::IceBlastLifetime)
                return false;
            visuals.blasts.push_back({x, y, timer});
        }
    }
    return reader.valid && (!hasBattleVisuals || ReadBattleVisuals(reader, battle));
}

template<class Output>
void WritePlantStatus(Output& writer, const PlantStatusView::PlantEntry& plant)
{
    writer.Word(plant.id);
    writer.Word(plant.id >> 16);
    writer.Byte(plant.seed);
    writer.Byte(plant.column | (plant.row << 4));
    writer.Byte(static_cast<unsigned>(plant.layer));
    writer.Word(static_cast<uint16_t>(plant.x));
    writer.Word(static_cast<uint16_t>(plant.y));
    writer.Word(plant.criticalRateBasisPoints);
    writer.Word(static_cast<uint16_t>(plant.health));
    writer.Word(static_cast<uint16_t>(static_cast<uint32_t>(plant.health) >> 16));
    writer.Word(static_cast<uint16_t>(plant.maxHealth));
    writer.Word(static_cast<uint16_t>(static_cast<uint32_t>(plant.maxHealth) >> 16));
    writer.Word(static_cast<uint16_t>(plant.healthBonusPercent));
    writer.Word(static_cast<uint16_t>(plant.damageBonusPercent));
    writer.Word(static_cast<uint16_t>(plant.speedBonusPercent));
    writer.Word(plant.projectileSpeedPercent);
    writer.Word(static_cast<uint16_t>(plant.elementBuildupPercent));
    writer.Byte(plant.statFlags);
    writer.Byte(static_cast<unsigned>(plant.effects.size()));
    for (const auto& effect : plant.effects)
    {
        writer.Byte(static_cast<unsigned>(effect.kind));
        writer.Word(effect.value);
        writer.Word(effect.extra);
        writer.Word(effect.ticks);
    }
}

bool ReadPlantStatus(Reader& reader, PlantStatusView::PlantEntry& plant)
{
    using namespace PlantStatusView;
    using StatusKind = PlantStatusView::Kind;
    const uint32_t idLow = reader.Word();
    plant.id = idLow | (static_cast<uint32_t>(reader.Word()) << 16);
    const auto seed = reader.Byte();
    const auto cell = reader.Byte();
    plant.column = cell & 15;
    plant.row = cell >> 4;
    const auto layer = reader.Byte();
    plant.x = static_cast<int16_t>(reader.Word());
    plant.y = static_cast<int16_t>(reader.Word());
    plant.criticalRateBasisPoints = reader.Word();
    const uint32_t hpLow = reader.Word();
    plant.health = static_cast<int32_t>(hpLow | (static_cast<uint32_t>(reader.Word()) << 16));
    const uint32_t maxHpLow = reader.Word();
    plant.maxHealth = static_cast<int32_t>(maxHpLow | (static_cast<uint32_t>(reader.Word()) << 16));
    plant.healthBonusPercent = static_cast<int16_t>(reader.Word());
    plant.damageBonusPercent = static_cast<int16_t>(reader.Word());
    plant.speedBonusPercent = static_cast<int16_t>(reader.Word());
    plant.projectileSpeedPercent = reader.Word();
    plant.elementBuildupPercent = static_cast<int16_t>(reader.Word());
    plant.statFlags = reader.Byte();
    const unsigned count = reader.Byte();
    if (!reader.valid || !plant.id || !IsPlantSeed(seed) || plant.column >= MAX_GRID_SIZE_X ||
        plant.row >= MAX_GRID_SIZE_Y || layer > static_cast<unsigned>(Layer::Support) ||
        plant.x < -160 || plant.x > WIDE_BOARD_WIDTH + 160 || plant.y < -160 || plant.y > BOARD_HEIGHT + 160 ||
        plant.criticalRateBasisPoints > MaxCriticalRateBasisPoints || plant.health < 0 || plant.maxHealth < 0 ||
        (plant.statFlags & ~(StatFlagAttacks | StatFlagProduces | StatFlagFinalExecution)) != 0 ||
        count > MaxEffects || count > reader.remaining.size() / 7)
        return false;
    plant.seed = static_cast<SeedType>(seed);
    plant.layer = static_cast<Layer>(layer);
    plant.effects.reserve(count);
    for (unsigned i = 0; i < count; ++i)
    {
        const auto kind = reader.Byte();
        Effect effect{static_cast<StatusKind>(kind), reader.Word(), reader.Word(), reader.Word()};
        if (kind >= static_cast<unsigned>(StatusKind::Count) ||
            (effect.kind == StatusKind::Star && (effect.value < 1 || effect.value > 3)) ||
            (effect.kind == StatusKind::SlotMachine && (effect.value < 1 || effect.value > 1000)) ||
            (effect.kind == StatusKind::Perk && (effect.value >= GetRelayPerkDefinitions().size() ||
                effect.extra < 1 || effect.extra > static_cast<unsigned>(RelayPerkQuality::Prismatic) || !effect.ticks)))
            return false;
        plant.effects.push_back(effect);
    }
    return reader.valid;
}

bool IsLawnAnimation(unsigned type, bool coopIntro = false)
{
    if (type == REANIM_READYSETPLANT || type == REANIM_ZOMBIES_WON)
        return coopIntro;
    // The gameplay animation range is followed by the menu, garden and credits assets.
    return (type >= REANIM_BLOOMERANG && type <= REANIM_TOMB_RAISER_BONE_PROJ) ||
        (type >= REANIM_PEASHOOTER && type <= REANIM_LAWN_MOWERED_ZOMBIE) ||
        type == REANIM_SODROLL || type == REANIM_HAMMER || type == REANIM_RAIN_CIRCLE ||
        type == REANIM_RAIN_SPLASH || type == REANIM_ZOMBIE_SURPRISE ||
        type == REANIM_FINAL_WAVE || type == REANIM_DIAMOND || type == REANIM_RAKE || type == REANIM_COIN_GOLD ||
        type == REANIM_FLAG || type == REANIM_PORTAL_CIRCLE || type == REANIM_PORTAL_SQUARE;
}

constexpr uint8_t PackHelm(ZombieHelmAppearance appearance)
{
    return static_cast<uint8_t>(appearance.type | (appearance.damageStage << 4));
}

constexpr ZombieHelmAppearance UnpackHelm(uint8_t packed)
{
    const auto type = static_cast<HelmType>(packed & 0x0f);
    const auto damage = static_cast<uint8_t>(packed >> 4);
    if (type < HELMTYPE_TRAFFIC_CONE || type > HELMTYPE_FOOTBALL || damage > 2)
        return {};
    return {type, damage};
}

static_assert(UnpackHelm(PackHelm({HELMTYPE_PAIL, 0})) == ZombieHelmAppearance{HELMTYPE_PAIL, 0});
static_assert(UnpackHelm(PackHelm({HELMTYPE_TRAFFIC_CONE, 1})) == ZombieHelmAppearance{HELMTYPE_TRAFFIC_CONE, 1});
static_assert(UnpackHelm(PackHelm({HELMTYPE_FOOTBALL, 2})) == ZombieHelmAppearance{HELMTYPE_FOOTBALL, 2});
static_assert(UnpackHelm(0x32).type == HELMTYPE_NONE && UnpackHelm(0x2f).type == HELMTYPE_NONE);

template<class Output>
void WriteDrawable(Output& writer, const Drawable& item, bool compact = false)
{
    writer.Byte(static_cast<unsigned>(item.kind) | (item.aboveLightning ? 0x80 : 0));
    writer.Byte(item.type);
    writer.Quantized(item.x, 8);
    writer.Quantized(item.y, 8);
    if (item.kind == Kind::Animation)
    {
        writer.Quantized(item.a, 2048);
        writer.Quantized(item.b, 2048);
        writer.Quantized(item.c, 2048);
        writer.Quantized(item.d, 2048);
        writer.Word(item.frameStart);
        writer.Word(item.frameCount);
        writer.Word(item.phase);
        writer.Word(static_cast<uint16_t>(item.clipBottom));
        writer.Byte(item.loop);
        const bool hasInner = item.helms.inner.type != HELMTYPE_NONE;
        const bool hasOuter = item.helms.outer.type != HELMTYPE_NONE;
        writer.Byte(item.filter | (item.additive.mAlpha != 0 ? HasAdditiveColor : 0) |
            (hasInner ? HasInnerHelmet : 0) | (hasOuter ? HasOuterHelmet : 0));
        if (hasInner || hasOuter)
        {
            const uint8_t anchor = item.helms.headAnchored ? HeadAnchoredHelmet : 0;
            writer.Byte(PackHelm(hasInner ? item.helms.inner : item.helms.outer) | anchor);
            if (hasInner && hasOuter)
                writer.Byte(PackHelm(item.helms.outer));
            if (item.helms.headAnchored)
            {
                writer.Quantized(item.helms.fallbackX, 8);
                writer.Quantized(item.helms.fallbackY, 8);
            }
        }
        if (item.additive.mAlpha != 0)
        {
            writer.Byte(item.additive.mRed);
            writer.Byte(item.additive.mGreen);
            writer.Byte(item.additive.mBlue);
            writer.Byte(item.additive.mAlpha);
        }
        writer.Byte(static_cast<unsigned>(item.groups.size()));
        if (compact)
            SpectatorMath::WriteGroups(writer, item.groups);
        else
            for (const uint8_t group : item.groups)
                writer.Byte(group);
        writer.Byte(static_cast<unsigned>(item.overrides.size()));
        for (const auto& [track, image] : item.overrides)
        {
            writer.Byte(track);
            writer.Byte(image);
        }
    }
    else
    {
        writer.Byte(item.cel);
        if (item.kind == Kind::DualMeter)
        {
            writer.Byte(static_cast<uint8_t>(std::lround(item.a)));
            writer.Byte(static_cast<uint8_t>(std::lround(item.b)));
        }
        else if (item.kind == Kind::Sprite || item.kind == Kind::ReflectedProjectile)
        {
            writer.Quantized(item.a, 2048);
            writer.Quantized(item.b, 2048);
            writer.Quantized(item.c, 2048);
            if (item.type == static_cast<uint8_t>(Sprite::Vase))
            {
                writer.Quantized(item.d, 2048);
                writer.Word(static_cast<uint16_t>(item.clipBottom));
                writer.Byte(item.additive.mRed);
                writer.Byte(item.additive.mGreen);
                writer.Byte(item.additive.mBlue);
                writer.Byte(item.additive.mAlpha);
            }
        }
        else if (item.kind == Kind::BlastParticle)
        {
            writer.Quantized(item.a, 256);
            writer.Quantized(item.b, 256);
            writer.Quantized(item.c, 2048);
            writer.Word(item.particleSource.mX);
            writer.Word(item.particleSource.mY);
            writer.Word(item.particleSource.mWidth);
            writer.Word(item.particleSource.mHeight);
            writer.Byte((item.particleImage << 1) | (item.particleExtraAdditive ? 1 : 0));
        }
        else if (item.kind == Kind::HudHover)
        {
            writer.Word(static_cast<uint16_t>(std::clamp(item.hoverHitRect.mX, -1000, 2000)));
            writer.Word(static_cast<uint16_t>(std::clamp(item.hoverHitRect.mY, -1000, 2000)));
            writer.Word(static_cast<uint16_t>(std::clamp(item.hoverHitRect.mWidth, 0, 1000)));
            writer.Word(static_cast<uint16_t>(std::clamp(item.hoverHitRect.mHeight, 0, 1000)));
            writer.Word(static_cast<uint16_t>(std::clamp(item.hoverFrameRect.mX, -1000, 2000)));
            writer.Word(static_cast<uint16_t>(std::clamp(item.hoverFrameRect.mY, -1000, 2000)));
            writer.Word(static_cast<uint16_t>(std::clamp(item.hoverFrameRect.mWidth, 0, 1000)));
            writer.Word(static_cast<uint16_t>(std::clamp(item.hoverFrameRect.mHeight, 0, 1000)));
            writer.Word(static_cast<uint16_t>(std::clamp<int>(item.hoverTopSlotY, -1000, 2000)));
            const size_t rowCount = std::min<size_t>(item.hoverRows.size(), 8);
            writer.Byte(static_cast<unsigned>(rowCount));
            for (size_t i = 0; i < rowCount; ++i)
            {
                const auto& row = item.hoverRows[i];
                writer.Byte(row.swatch.mRed);
                writer.Byte(row.swatch.mGreen);
                writer.Byte(row.swatch.mBlue);
                const size_t len = std::min<size_t>(row.text.size(), 24);
                writer.Byte(static_cast<unsigned>(len));
                for (size_t j = 0; j < len; ++j) writer.Byte(row.text[j]);
            }
        }
    }
    writer.Byte(item.tint.mRed);
    writer.Byte(item.tint.mGreen);
    writer.Byte(item.tint.mBlue);
    writer.Byte(item.tint.mAlpha);
}

bool ReadDrawable(Reader& reader, Drawable& item, bool coopIntro = false, bool compact = false)
{
    const auto kind = reader.Byte();
    item.kind = static_cast<Kind>(kind & 0x7f);
    if (compact && (item.kind == Kind::HudHover || item.kind == Kind::RetiredReflectedFrost ||
        item.kind == Kind::DeathMark || item.kind == Kind::ShockIcon)) return false;
    item.aboveLightning = (kind & 0x80) != 0;
    item.type = reader.Byte();
    item.x = reader.Quantized(8);
    item.y = reader.Quantized(8);

    switch (item.kind)
    {
    case Kind::Animation:
    {
        if (!IsLawnAnimation(item.type, coopIntro))
            return false;
        item.a = reader.Quantized(2048);
        item.b = reader.Quantized(2048);
        item.c = reader.Quantized(2048);
        item.d = reader.Quantized(2048);
        item.frameStart = reader.Word();
        item.frameCount = reader.Word();
        item.phase = reader.Word();
        item.clipBottom = static_cast<int16_t>(reader.Word());
        item.loop = reader.Byte();
        const auto filterAndFlags = reader.Byte();
        item.filter = filterAndFlags & FilterMask;
        const bool hasInner = (filterAndFlags & HasInnerHelmet) != 0;
        const bool hasOuter = (filterAndFlags & HasOuterHelmet) != 0;
        if (hasInner || hasOuter)
        {
            const uint8_t first = reader.Byte();
            auto& firstSlot = hasInner ? item.helms.inner : item.helms.outer;
            firstSlot = UnpackHelm(first & ~HeadAnchoredHelmet);
            if (hasInner && hasOuter)
                item.helms.outer = UnpackHelm(reader.Byte());
            item.helms.headAnchored = (first & HeadAnchoredHelmet) != 0;
            if (item.helms.headAnchored)
            {
                item.helms.fallbackX = reader.Quantized(8);
                item.helms.fallbackY = reader.Quantized(8);
            }
            else if (item.type != REANIM_ZOMBIE)
                item.helms = {};
            if (!reader.valid)
                return false;
        }
        if (filterAndFlags & HasAdditiveColor)
        {
            const int red = reader.Byte();
            const int green = reader.Byte();
            const int blue = reader.Byte();
            item.additive = Color(red, green, blue, reader.Byte());
        }
        const int tracks = reader.Byte();
        if (!item.frameCount || item.clipBottom < 0 || !tracks || tracks > MaxTracks ||
            item.loop > REANIM_PLAY_ONCE_FULL_LAST_FRAME_AND_HOLD || item.filter > NUM_FILTER_EFFECTS)
            return false;
        item.groups.reserve(tracks);
        if (compact)
        {
            if (!SpectatorMath::ReadGroups(reader, tracks, RENDER_GROUP_MAX, item.groups)) return false;
        }
        else for (int index = 0; index < tracks; ++index)
        {
            const uint8_t group = reader.Byte();
            if (group > RENDER_GROUP_MAX && group != HiddenTrack)
                return false;
            item.groups.push_back(group);
        }
        const int overrides = reader.Byte();
        if (overrides > tracks)
            return false;
        item.overrides.reserve(overrides);
        for (int index = 0; index < overrides; ++index)
        {
            const uint8_t track = reader.Byte();
            const uint8_t image = reader.Byte();
            if (track >= tracks || image >= std::size(OverrideImages))
                return false;
            item.overrides.emplace_back(track, image);
        }
        break;
    }
    case Kind::Sprite:
        if (item.type >= static_cast<uint8_t>(Sprite::Count))
            return false;
        item.cel = reader.Byte();
        item.a = reader.Quantized(2048);
        item.b = reader.Quantized(2048);
        item.c = reader.Quantized(2048);
        if (item.type == static_cast<uint8_t>(Sprite::Vase))
        {
            item.d = reader.Quantized(2048);
            item.clipBottom = static_cast<int16_t>(reader.Word());
            if (item.clipBottom < 0)
                return false;
            const int red = reader.Byte();
            const int green = reader.Byte();
            const int blue = reader.Byte();
            item.additive = Color(red, green, blue, reader.Byte());
        }
        break;
    case Kind::ReflectedProjectile:
        if (item.type > static_cast<uint8_t>(Sprite::Spike))
            return false;
        item.cel = reader.Byte();
        item.a = reader.Quantized(2048); // Signed draw scale.
        item.b = reader.Quantized(2048); // Horizontal velocity.
        item.c = reader.Quantized(2048); // Vertical velocity.
        if (item.a >= 0.0f)
            return false;
        break;
    case Kind::RetiredReflectedFrost:
        // Consume the old payload so a mixed-version frame can still be read.
        reader.Byte();
        reader.Word();
        reader.Word();
        break;
    case Kind::PlantCel:
    case Kind::SquishedPlant:
        if (!IsPlantSeed(item.type))
            return false;
        item.cel = reader.Byte();
        break;
    case Kind::Mower:
        if (item.type >= NUM_MOWER_TYPES)
            return false;
        item.cel = reader.Byte();
        break;
    case Kind::Meter:
        item.cel = reader.Byte();
        if ((item.type > static_cast<uint8_t>(Meter::Shock) && item.type != static_cast<uint8_t>(Meter::Health) && item.type != static_cast<uint8_t>(Meter::SunCharge) &&
            item.type != static_cast<uint8_t>(Meter::PlantHealth)) ||
            item.cel < 1 || item.cel > MeterWidth)
            return false;
        break;
    case Kind::DualMeter:
    {
        item.cel = reader.Byte();
        const uint8_t secondType = reader.Byte();
        const uint8_t secondCel = reader.Byte();
        if (!reader.valid || item.type > static_cast<uint8_t>(Meter::Shock) || item.cel < 1 || item.cel > MeterWidth ||
            secondType > static_cast<uint8_t>(Meter::Shock) || secondCel < 1 || secondCel > MeterWidth)
            return false;
        item.a = static_cast<float>(secondType);
        item.b = static_cast<float>(secondCel);
        break;
    }
    case Kind::PeaShockwave:
        item.cel = reader.Byte();
        if (item.type != 0 || item.cel == 0 || item.cel > 200)
            return false;
        break;
    case Kind::IceLance:
        if (item.type != 0 || reader.Byte() != 0)
            return false;
        break;
    case Kind::FreeCard:
        if (!IsChooserSeed(item.type))
            return false;
        item.cel = reader.Byte();
        break;
    case Kind::ShockIcon:
        item.cel = reader.Byte();
        break;
    case Kind::DeathMark:
        item.cel = reader.Byte();
        if (item.cel < 1 || item.cel > 100)
            return false;
        break;
    case Kind::BlastParticle:
    {
        if (!IsBattleParticle(item.type))
            return false;
        item.cel = reader.Byte(); // Emitter index in the local particle definition.
        item.a = reader.Quantized(256);
        item.b = reader.Quantized(256);
        item.c = reader.Quantized(2048);
        const int x = reader.Word();
        const int y = reader.Word();
        const int width = reader.Word();
        const int height = reader.Word();
        item.particleSource = Rect(x, y, width, height);
        const auto flags = reader.Byte();
        item.particleImage = flags >> 1;
        if (item.particleImage > std::size(ParticleImages))
            return false;
        item.particleExtraAdditive = (flags & 1) != 0;
        break;
    }
    case Kind::HudHover:
    {
        item.cel = reader.Byte(); // bit 0: isPlantCell
        const int hx = static_cast<int16_t>(reader.Word());
        const int hy = static_cast<int16_t>(reader.Word());
        const int hw = reader.Word();
        const int hh = reader.Word();
        const int fx = static_cast<int16_t>(reader.Word());
        const int fy = static_cast<int16_t>(reader.Word());
        const int fw = reader.Word();
        const int fh = reader.Word();
        item.hoverHitRect = Rect(hx, hy, hw, hh);
        item.hoverFrameRect = Rect(fx, fy, fw, fh);
        item.hoverTopSlotY = static_cast<int16_t>(reader.Word());
        const size_t rowCount = reader.Byte();
        if (!reader.valid || rowCount > 8)
            return false;
        item.hoverRows.reserve(rowCount);
        for (size_t i = 0; i < rowCount; ++i)
        {
            const int r = reader.Byte();
            const int g = reader.Byte();
            const int b = reader.Byte();
            const size_t len = reader.Byte();
            if (!reader.valid || len > 24 || reader.remaining.size() < len)
                return false;
            std::string text(reader.remaining.data(), len);
            reader.remaining.remove_prefix(len);
            item.hoverRows.push_back({Color(r, g, b), std::move(text)});
        }
        break;
    }
    default:
        return false;
    }

    const int red = reader.Byte();
    const int green = reader.Byte();
    const int blue = reader.Byte();
    item.tint = Color(red, green, blue, reader.Byte());
    return reader.valid;
}

struct CellStatus
{
    uint8_t cell = 0;
    int armor = 0;
    std::array<BattleHud::ElementReadout, 2> elements{};
    int count = 0;
};

struct CaptureList
{
    Board& board;
    std::vector<Drawable> items;
    std::vector<Drawable> meters;
    bool coopIntro = false;
    bool includeBobsled = false;
    bool ordinary = false;
    std::vector<CellStatus>* cells = nullptr;
    bool coop = false;
    int hoverX = -1, hoverY = -1;
    struct HoverSlot { size_t index = 0; int score = INT_MAX; };
    std::array<HoverSlot, 2> nearest{};
    std::vector<uint32_t> capturedAttachedParticles;

    // Ordinary viewers reconstruct the hovered cell locally.
    bool WantsHover(const Rect& hit, const Rect& frame, int top) const
    {
        if (!coop)
            return !ordinary;
        if (hoverX < 0 || hoverY < 0)
            return false;
        const auto near = [&](int x, int y, int right, int bottom) {
            return hoverX >= x - 24 && hoverX < right + 24 && hoverY >= y - 24 && hoverY < bottom + 24;
        };
        return near(hit.mX, hit.mY, hit.mX + hit.mWidth, hit.mY + hit.mHeight) ||
            near(frame.mX, top, frame.mX + frame.mWidth, frame.mY + frame.mHeight);
    }

    void Add(Drawable item)
    {
        if (ordinary || items.size() < MaxDrawables)
            items.push_back(std::move(item));
    }
    void AddSprite(int order, Sprite sprite, float x, float y, float scale = 1,
        float rotation = 0, int cel = 0, Color tint = Color::White, bool mirror = false)
    {
        Drawable item;
        item.order = order;
        item.type = static_cast<uint8_t>(sprite);
        item.cel = static_cast<uint8_t>(std::clamp(cel, 0, 255));
        item.tint = tint;
        item.x = x;
        item.y = y;
        item.a = mirror ? -scale : scale;
        item.b = scale;
        item.c = rotation;
        Add(std::move(item));
    }

    void AddMeter(Meter meter, int x, int y, int filled, Color tint = Color::White)
    {
        if (meters.size() >= MaxDrawables)
            return;
        Drawable item;
        item.order = Board::MakeRenderOrder(RENDER_LAYER_TOP, 0, 0);
        item.kind = Kind::Meter;
        item.type = static_cast<uint8_t>(meter);
        item.tint = tint;
        item.cel = static_cast<uint8_t>(std::clamp(filled, 1, MeterWidth));
        item.x = static_cast<float>(x);
        item.y = static_cast<float>(y);
        meters.push_back(std::move(item));
    }

    void AddShockIcon(int x, int y)
    {
        if (meters.size() >= MaxDrawables)
            return;
        Drawable item;
        item.order = Board::MakeRenderOrder(RENDER_LAYER_TOP, 0, 0);
        item.kind = Kind::ShockIcon;
        item.x = static_cast<float>(x);
        item.y = static_cast<float>(y);
        meters.push_back(std::move(item));
    }

    void AddDualMeter(Meter m0, int f0, Meter m1, int f1, int x, int y)
    {
        if (meters.size() >= MaxDrawables)
            return;
        Drawable item;
        item.order = Board::MakeRenderOrder(RENDER_LAYER_TOP, 0, 0);
        item.kind = Kind::DualMeter;
        item.type = static_cast<uint8_t>(m0);
        item.cel = static_cast<uint8_t>(std::clamp(f0, 1, MeterWidth));
        item.a = static_cast<float>(static_cast<uint8_t>(m1));
        item.b = static_cast<float>(std::clamp(f1, 1, MeterWidth));
        item.x = static_cast<float>(x);
        item.y = static_cast<float>(y);
        meters.push_back(std::move(item));
    }

    void AddHudHover(bool isPlantCell, const Rect& hitRect, const Rect& frameRect, int topSlotY,
        std::vector<BattleHud::HoverRow> rows)
    {
        if (meters.size() >= MaxDrawables || rows.empty())
            return;
        Drawable item;
        item.order = Board::MakeRenderOrder(RENDER_LAYER_TOP, 0, isPlantCell ? 1 : 2);
        item.kind = Kind::HudHover;
        item.cel = isPlantCell ? 1 : 0;
        item.x = static_cast<float>(frameRect.mX + frameRect.mWidth / 2);
        item.y = static_cast<float>(frameRect.mY);
        item.hoverHitRect = hitRect;
        item.hoverFrameRect = frameRect;
        item.hoverTopSlotY = static_cast<int16_t>(topSlotY);
        item.hoverRows = std::move(rows);
        if (coop)
        {
            const Rect bar(frameRect.mX, topSlotY, frameRect.mWidth, frameRect.mY + frameRect.mHeight - topSlotY);
            const int dx = hoverX - (hitRect.mX + hitRect.mWidth / 2);
            const int dy = hoverY - (hitRect.mY + hitRect.mHeight / 2);
            const int score = dx * dx + dy * dy +
                (hitRect.Contains(hoverX, hoverY) || bar.Contains(hoverX, hoverY) ? 0 : 2'000'000);
            auto& worst = nearest[0].score >= nearest[1].score ? nearest[0] : nearest[1];
            if (score > worst.score)
                return;
            if (worst.score != INT_MAX)
            {
                meters[worst.index] = std::move(item);
                worst.score = score;
                return;
            }
            worst = {meters.size(), score};
        }
        meters.push_back(std::move(item));
    }

    bool AddAnimation(const Reanimation* anim, int order, float baseX, float baseY,
        int depth = 0, const Color* tint = nullptr, int16_t clipBottom = std::numeric_limits<int16_t>::max(),
        int filterGroup = -1, bool excludeGroup = false, int singleTrack = -1, Image* trackImage = nullptr,
        const ZombieHelmVisual* helms = nullptr, const Color* additive = nullptr);
    bool AddAttachments(AttachmentID id, int order, float x, float y, int depth = 0,
        bool parentHidden = false, int16_t clipBottom = std::numeric_limits<int16_t>::max(), bool fromReanimTrack = false);
    void AddAttachedParticleSystem(PvzpParticleSystem* system, int order, float offsetX, float offsetY);
};

bool CaptureList::AddAnimation(const Reanimation* anim, int order, float baseX, float baseY, int depth,
    const Color* tint, int16_t clipBottom, int filterGroup, bool excludeGroup, int singleTrack, Image* trackImage,
    const ZombieHelmVisual* helms, const Color* additive)
{
    if (!anim || anim->mDead || !anim->mTrackInstances || !IsLawnAnimation(anim->mReanimationType, coopIntro) ||
        anim->mFrameCount <= 0 || anim->mFrameCount > 65535 || anim->mFrameStart < 0 || anim->mFrameStart > 65535 ||
        (anim->mDefinition->mTracks.count > MaxTracks && anim->mReanimationType != REANIM_BONKCHOY) || depth > MaxAttachmentDepth || (!ordinary && items.size() >= MaxDrawables))
        return false;

    Drawable item;
    item.order = order;
    item.kind = Kind::Animation;
    item.type = static_cast<uint8_t>(anim->mReanimationType);
    if (depth > 0)
    {
        const auto reanimId = board.mApp->mEffectSystem->mReanimationHolder->mReanimations.DataArrayGetID(const_cast<Reanimation*>(anim));
        item.entityId = 0x60000000u | (static_cast<uint32_t>(reanimId) & 0x0FFFFFFFu);
    }
    item.tint = tint ? *tint : anim->mColorOverride;
    if (helms)
        item.helms = *helms;
    if (additive)
        item.additive = *additive;
    else if (!tint && anim->mEnableExtraAdditiveDraw)
        item.additive = anim->mExtraAdditiveColor;
    item.x = baseX + anim->mOverlayMatrix.m02;
    item.y = baseY + anim->mOverlayMatrix.m12;
    item.a = anim->mOverlayMatrix.m00;
    item.b = anim->mOverlayMatrix.m01;
    item.c = anim->mOverlayMatrix.m10;
    item.d = anim->mOverlayMatrix.m11;
    item.frameStart = static_cast<uint16_t>(anim->mFrameStart);
    item.frameCount = static_cast<uint16_t>(anim->mFrameCount);
    item.phase = static_cast<uint16_t>(std::clamp(anim->mAnimTime, 0.0f, 1.0f) * 65535.0f);
    item.loop = static_cast<uint8_t>(anim->mLoopType);
    item.filter = static_cast<uint8_t>(anim->mFilterEffect + 1);
    item.clipBottom = clipBottom;

    // Bonk Choy is a single render group with frame visibility baked into the file.
    // Send one group byte for all 400 tracks, preserving the normal frame budget.
    const int trackCount = anim->mReanimationType == REANIM_BONKCHOY ? 1 : anim->mDefinition->mTracks.count;
    item.groups.reserve(trackCount);
    for (int index = 0; index < trackCount; ++index)
    {
        const auto& track = anim->mTrackInstances[index];
        const int group = singleTrack == index ? RENDER_GROUP_SHIELD : track.mRenderGroup;
        const bool acceptedGroup = singleTrack >= 0 ? singleTrack == index :
            (filterGroup < 0 || ((group == filterGroup) != excludeGroup));
        item.groups.push_back(acceptedGroup && group >= 0 && group <= RENDER_GROUP_MAX ? static_cast<uint8_t>(group) : HiddenTrack);
        const auto* overrideImage = singleTrack == index ? trackImage : track.mImageOverride;
        if (!overrideImage || item.groups.back() == HiddenTrack)
            continue;
        const auto match = std::find_if(std::begin(OverrideImages), std::end(OverrideImages), [&](Image** image) {
            return *image == overrideImage;
        });
        if (match != std::end(OverrideImages))
            item.overrides.emplace_back(static_cast<uint8_t>(index), static_cast<uint8_t>(match - std::begin(OverrideImages)));
    }

    // Attachments already carry their applied parent track matrix. Keep their positions
    // in the same coordinate space as the source reanimation's tracks.
    const size_t ownIndex = items.size();
    Add(std::move(item));
    for (int index = 0; index < trackCount; ++index)
    {
        const auto& track = anim->mTrackInstances[index];
        if (items[ownIndex].groups[index] != HiddenTrack && track.mAttachmentID != AttachmentID::ATTACHMENTID_NULL)
            AddAttachments(track.mAttachmentID, order, baseX, baseY, depth + 1, false, clipBottom, true);
    }
    return true;
}

bool CaptureList::AddAttachments(AttachmentID id, int order, float x, float y, int depth, bool parentHidden, int16_t clipBottom, bool fromReanimTrack)
{
    if (id == AttachmentID::ATTACHMENTID_NULL || depth > MaxAttachmentDepth)
        return false;
    auto& effects = *board.mApp->mEffectSystem;
    const Attachment* attachment = effects.mAttachmentHolder->mAttachments.DataArrayTryToGet(static_cast<unsigned>(id));
    if (!attachment || attachment->mDead)
        return false;

    bool captured = false;
    for (int index = 0; index < attachment->mNumEffects; ++index)
    {
        const auto& effect = attachment->mEffectArray[index];
        if (parentHidden && effect.mDontDrawIfParentHidden)
            continue;
        if (effect.mEffectType == EFFECT_REANIM)
        {
            const Reanimation* anim = effects.mReanimationHolder->mReanimations.DataArrayTryToGet(effect.mEffectID);
            captured |= AddAnimation(anim, order, x, y, depth + (depth == 0 ? 1 : 0), nullptr, clipBottom);
        }
        else if (effect.mEffectType == EFFECT_PARTICLE && fromReanimTrack)
        {
            auto* particleSystem = effects.mParticleHolder->mParticleSystems.DataArrayTryToGet(effect.mEffectID);
            if (particleSystem && !particleSystem->mDead)
            {
                AddAttachedParticleSystem(particleSystem, order, x, y);
                captured = true;
            }
        }
        else if (effect.mEffectType == EFFECT_ATTACHMENT)
        {
            captured |= AddAttachments(static_cast<AttachmentID>(effect.mEffectID), order, x, y, depth + 1, parentHidden, clipBottom, fromReanimTrack);
        }
    }
    return captured;
}
}

struct SeedSlot
{
    SeedType packetType = SEED_NONE;
    SeedType imitaterType = SEED_NONE;
    uint8_t percentDark = 0;
    uint8_t grayness = 255;
    uint16_t cost = 0;
    uint8_t effects = 0;
    uint8_t previous = EmptySeedByte;
    uint8_t previousImitater = EmptySeedByte;
    uint8_t flipOffset = 0;
    uint16_t effectTick = 0;
    uint8_t magazine = 0; // Zero is a normal slot; 1 through 3 encode 0 through 2 charges.
    uint8_t magazineProgress = 0;
    uint8_t magazineSlide = 0;
    uint8_t magazineBurst = 0;
    uint16_t cooldownTenths = 0;
};

struct Frame
{
    std::vector<CellStatus> cells;
    std::vector<AudioCue> audio;
    std::vector<PlantStatusView::PlantEntry> plantStatuses;
    std::vector<RelayPerkState::HeldPerk> heldPerks;
    BackgroundType background = BACKGROUND_1_DAY;
    uint32_t poolCounter = 0;
    Environment environment;
    int sunMoney = 0;
    int supplySun = 0;
    int supplyTicks = 0;
    std::vector<SeedSlot> seedSlots;
    int wave = 0;
    int waveCount = 0;
    int waveProgress = 0;
    std::vector<Drawable> items;
};

namespace
{
// Meters already carry an unused RGBA tint. White keeps the legacy layout.
// Red identifies the track, green/blue carry flags or additional helmet fills.
enum class Track : uint8_t { Plant, Pumpkin, Carrier, Sun, Helmet, Shield, Body, Elements };
Color TrackTint(Track track, int green = 0, int blue = 0)
{
    return Color(static_cast<int>(track), green, blue, 255);
}

int MeterFill(float ratio)
{
    return std::clamp(static_cast<int>(ratio * MeterWidth), 1, MeterWidth);
}

void CapturePlantMagnetItems(CaptureList& list, Plant& plant, float yOffset)
{
    if (plant.mSquished || (plant.mSeedType != SEED_MAGNETSHROOM && plant.mSeedType != SEED_GOLD_MAGNET))
        return;
    const int order = plant.DrawMagnetItemsOnTop()
        ? Board::MakeRenderOrder(RENDER_LAYER_TOP, 0, -1)
        : plant.mRenderOrder + 1;
    for (int i = 0; i < MAX_MAGNET_ITEMS; ++i)
    {
        const MagnetItem& item = plant.mMagnetItems[i];
        if (item.mItemType == MAGNET_ITEM_NONE)
            continue;
        Sprite sprite = Sprite::Count;
        int cel = 0;
        float scale = 0.8f;
        switch (item.mItemType)
        {
        case MAGNET_ITEM_PAIL_1:            sprite = Sprite::MagnetBucket1; break;
        case MAGNET_ITEM_PAIL_2:            sprite = Sprite::MagnetBucket2; break;
        case MAGNET_ITEM_PAIL_3:            sprite = Sprite::MagnetScrap; break;
        case MAGNET_ITEM_FOOTBALL_HELMET_1: sprite = Sprite::MagnetHelmet1; break;
        case MAGNET_ITEM_FOOTBALL_HELMET_2: sprite = Sprite::MagnetHelmet2; break;
        case MAGNET_ITEM_FOOTBALL_HELMET_3: sprite = Sprite::MagnetHelmet3; break;
        case MAGNET_ITEM_DOOR_1:            sprite = Sprite::MagnetDoor1; break;
        case MAGNET_ITEM_DOOR_2:            sprite = Sprite::MagnetDoor2; break;
        case MAGNET_ITEM_DOOR_3:            sprite = Sprite::MagnetDoor3; break;
        case MAGNET_ITEM_POGO_1:
        case MAGNET_ITEM_POGO_2:
        case MAGNET_ITEM_POGO_3:
            sprite = Sprite::MagnetPogo;
            cel = static_cast<int>(item.mItemType) - static_cast<int>(MAGNET_ITEM_POGO_1);
            break;
        case MAGNET_ITEM_LADDER_1:          sprite = Sprite::MagnetLadder1; break;
        case MAGNET_ITEM_LADDER_2:          sprite = Sprite::MagnetLadder2; break;
        case MAGNET_ITEM_LADDER_3:          sprite = Sprite::MagnetLadder3; break;
        case MAGNET_ITEM_LADDER_PLACED:     sprite = Sprite::Ladder; break;
        case MAGNET_ITEM_JACK_IN_THE_BOX:   sprite = Sprite::MagnetJackBox; break;
        case MAGNET_ITEM_PICK_AXE:          sprite = Sprite::MagnetPickAxe; break;
        case MAGNET_ITEM_SILVER_COIN:       sprite = Sprite::CoinSilver; scale = 1.0f; break;
        case MAGNET_ITEM_GOLD_COIN:         sprite = Sprite::CoinGold; scale = 1.0f; break;
        case MAGNET_ITEM_DIAMOND:           sprite = Sprite::Diamond; scale = 1.0f; break;
        default: break;
        }
        if (sprite == Sprite::Count)
            continue;
        float drawX = item.mPosX;
        float drawY = item.mPosY + yOffset;
        if (scale != 1.0f)
        {
            if (Image* img = *SpriteImages[static_cast<size_t>(sprite)])
            {
                drawX -= img->GetCelWidth() * (1.0f - scale) * 0.5f;
                drawY -= img->GetCelHeight() * (1.0f - scale) * 0.5f;
            }
        }
        list.AddSprite(order, sprite, drawX, drawY, scale, 0.0f, cel);
    }
}

void CapturePlant(CaptureList& list, Plant& plant)
{
    Board& board = list.board;
    const auto* body = board.mApp->ReanimationTryToGet(plant.mBodyReanimID);
    const float yOffset = PlantDrawHeightOffset(&board, &plant, plant.mSeedType, plant.mPlantCol, plant.mRow);
    CapturePlantMagnetItems(list, plant, yOffset);
    if (!plant.mSquished && plant.mSeedType != SEED_LILYPAD && plant.mSeedType != SEED_STARFRUIT &&
        plant.mSeedType != SEED_CATTAIL && plant.mSeedType != SEED_COBCANNON &&
        plant.mSeedType != SEED_SPIKEWEED && plant.mSeedType != SEED_SPIKEROCK &&
        plant.mSeedType != SEED_TANGLEKELP && plant.mSeedType != SEED_SEASHROOM && plant.mSeedType != SEED_GRAVEBUSTER)
    {
        const float shadowScale = plant.mSeedType == SEED_PUFFSHROOM ? 0.5f : 1.0f;
        list.AddSprite(plant.mRenderOrder, board.StageIsNight() ? Sprite::NightShadow : Sprite::PlantShadow,
            plant.mX - 3.0f, plant.mY + yOffset + 51.0f, shadowScale);
    }

    if (body && !plant.mSquished)
    {
        if (plant.mSeedType == SEED_PUMPKINSHELL)
        {
            const auto* top = board.GetTopPlantAt(plant.mPlantCol, plant.mRow, PlantPriority::TOPPLANT_ONLY_NORMAL_POSITION);
            const int backOrder = top ? std::min(top->mRenderOrder - 1, plant.mRenderOrder - 1) : plant.mRenderOrder - 1;
            list.AddAnimation(body, backOrder, static_cast<float>(plant.mX), static_cast<float>(plant.mY), 0, nullptr,
                std::numeric_limits<int16_t>::max(), 1);
            if (list.AddAnimation(body, plant.mRenderOrder, static_cast<float>(plant.mX), static_cast<float>(plant.mY), 0,
                nullptr, std::numeric_limits<int16_t>::max(), 1, true))
                return;
        }
        else if (list.AddAnimation(body, plant.mRenderOrder, static_cast<float>(plant.mX), static_cast<float>(plant.mY)))
        {
            return;
        }
    }

    SeedType seed = plant.mSeedType;
    if (seed == SEED_IMITATER && plant.mImitaterType != SEED_NONE && plant.mSquished)
        seed = plant.mImitaterType;
    if (!IsPlantSeed(seed))
        return;
    Drawable item;
    item.order = plant.mRenderOrder;
    item.kind = plant.mSquished ? Kind::SquishedPlant : Kind::PlantCel;
    item.type = static_cast<uint8_t>(seed);
    item.cel = static_cast<uint8_t>(std::clamp(plant.mFrame, 0, 255));
    item.x = plant.mX + plant.mShakeOffsetX;
    item.y = plant.mY + yOffset + plant.mShakeOffsetY;
    list.Add(std::move(item));
}

// Keep one render item per depth, so the two halves of a pumpkin still
// straddle the live plant inside it. No gameplay IDs or animation handles.
struct BurnAshLayer final : Plant
{
    std::vector<Drawable> frozen;
    float foot = 0;
    bool emit = false;
};

Drawable AshPose(const BurnAshLayer& layer, Drawable item)
{
    const int ticks = layer.mBurnAshTimer;
    const float t = std::min(1.0f, ticks / 20.0f);
    const float opacity = t * t * (3.0f - 2.0f * t);
    const float scale = 0.58f + 0.42f * opacity;
    const int alpha = static_cast<int>(std::lround(255 * opacity));
    const int heat = std::clamp(ticks - 31, 0, 4);
    item.tint = Color(11 + 61 * heat, 8 + 48 * heat, 6 + 32 * heat, alpha);
    item.additive = Color(255, 139, 54, 50 * heat);
    item.y = layer.foot + (item.y - layer.foot) * scale;
    item.c *= scale;
    item.d *= scale;
    return item;
}

void CaptureBurnAsh(CaptureList& list)
{
    for (const auto& plant : list.board.mBurnAshLayers)
    {
        const auto& layer = static_cast<const BurnAshLayer&>(*plant);
        for (const auto& item : layer.frozen)
            list.Add(AshPose(layer, item));
    }
}

void DrawPlantCel(Graphics& g, const Drawable& item, DrawPose pose)
{
    Image* image = Plant::GetImage(static_cast<SeedType>(item.type));
    if (!image || image->mNumCols <= 0) return;
    if (item.tint.mAlpha < 255)
        g.SetScale(1.0f, 0.58f + 0.42f * item.tint.mAlpha / 255.0f, pose.x, pose.y);
    g.SetColorizeImages(true);
    g.SetColor(item.tint);
    PvzpDrawImageCelF(&g, image, pose.x, pose.y, std::min<int>(item.cel, image->mNumCols - 1), 0);
}

void CapturePlantMeters(CaptureList& list)
{
    if (list.board.mApp->mGameScene != SCENE_PLAYING)
        return;
    for (const auto& cell : list.board.CollectPlantHud())
    {
        if (list.cells && (cell.elementCount || (cell.main && cell.main->mArmorHealth > 0)))
            list.cells->push_back({uint8_t(cell.col | (cell.row << 4)), cell.main ? std::max(0, cell.main->mArmorHealth) : 0,
                cell.elements, cell.elementCount});
        const int x = cell.frame.mX + cell.frame.mWidth / 2;
        int y = cell.frame.mY + 1;
        for (int i = 0; i < cell.trackCount; ++i)
        {
            const auto& bar = cell.tracks[i];
            const auto style = bar.color == BattleHud::COLOR_PUMPKIN_ARMOR ? Track::Pumpkin :
                bar.color == BattleHud::COLOR_CARRIER_WARN ? Track::Carrier :
                bar.color == BattleHud::COLOR_SUN_CRIT ? Track::Sun : Track::Plant;
            const auto type = style == Track::Pumpkin ? Meter::Armor :
                style == Track::Sun ? Meter::SunCharge : Meter::PlantHealth;
            list.AddMeter(type, x, y, MeterFill(bar.ratio),
                TrackTint(style, style != Track::Sun && cell.full && !cell.elementCount, bar.height));
            y += bar.height + 1;
        }
        if (cell.elementCount && list.meters.size() < MaxDrawables)
        {
            const auto& first = cell.elements[0];
            const auto& second = cell.elements[1];
            const auto type = ZombieStatusMeter::ElementKindToMeter(first.type);
            if (cell.elementCount == 2)
                list.AddDualMeter(type, MeterFill(first.ratio), ZombieStatusMeter::ElementKindToMeter(second.type),
                    MeterFill(second.ratio), x, cell.frame.mY - 6);
            else
                list.AddMeter(type, x, cell.frame.mY - 6, MeterFill(first.ratio));
            list.meters.back().tint = TrackTint(Track::Elements, 42);
        }

        const int topSlotY = cell.elementCount > 0 ? (cell.frame.mY - 7) : cell.frame.mY;
        if (!list.WantsHover(cell.bounds, cell.frame, topSlotY))
            continue;
        std::vector<BattleHud::HoverRow> rows;
        if (cell.pumpkin)
            rows.push_back({BattleHud::COLOR_PUMPKIN_ARMOR, std::to_string(cell.pumpkin->mPlantHealth)});
        else if (cell.main && cell.main->mArmorHealth > 0)
            rows.push_back({BattleHud::COLOR_PUMPKIN_ARMOR, std::to_string(cell.main->mArmorHealth)});
        if (cell.main)
            rows.push_back({BattleHud::COLOR_PLANT_HP_HIGH, std::to_string(cell.main->mPlantHealth)});
        if (cell.carrier && (!cell.main || cell.carrier->mPlantHealth < cell.carrier->mPlantMaxHealth))
            rows.push_back({BattleHud::COLOR_CARRIER_WARN, std::to_string(cell.carrier->mPlantHealth)});
        for (int i = 0; i < cell.elementCount; ++i)
            rows.push_back({BattleHud::ElementColor(cell.elements[i].type), cell.elements[i].PlantHoverText()});
        list.AddHudHover(true, cell.bounds, cell.frame, topSlotY, std::move(rows));
    }
}

bool IsRemoteElementMeter(const Drawable& item)
{
    const auto style = static_cast<Track>(item.tint.mRed);
    if (style == Track::Elements)
        return true;
    if (style <= Track::Body)
        return false;
    return item.kind == Kind::DualMeter ||
        (item.type >= static_cast<uint8_t>(Meter::Ice) && item.type <= static_cast<uint8_t>(Meter::Shock));
}

void DrawRemoteMeter(LawnApp& app, Graphics& g, const Drawable& item)
{
    using namespace BattleHud;
    const int x = static_cast<int>(item.x), y = static_cast<int>(item.y);
    const auto style = static_cast<Track>(item.tint.mRed);
    const int green = item.tint.mGreen, blue = item.tint.mBlue;
    const float ratio = static_cast<float>(item.cel) / MeterWidth;
    if (style == Track::Elements)
    {
        const auto read = [](int kind, int filled) {
            const auto type = kind == static_cast<int>(Meter::Ice) ? ElementType::Ice :
                kind == static_cast<int>(Meter::Fire) ? ElementType::Fire :
                kind == static_cast<int>(Meter::Poison) ? ElementType::Poison : ElementType::Shock;
            return ElementReadout{type, static_cast<float>(filled) / MeterWidth, 0};
        };
        const std::array elements{read(item.type, item.cel), read(static_cast<int>(item.a), static_cast<int>(item.b))};
        const int w = std::clamp(green, 42, 48);
        DrawDualElementBar(&g, x - w / 2 - 1, y + 6, w, std::span(elements).first(item.kind == Kind::DualMeter ? 2 : 1));
        return;
    }
    if (style > Track::Body)
    {
        const std::array legacy{ZombieStatusMeter::Meter{static_cast<Meter>(item.type), item.cel},
            ZombieStatusMeter::Meter{static_cast<Meter>(static_cast<uint8_t>(item.a)), static_cast<int>(item.b)}};
        if (item.kind == Kind::DualMeter)
            ZombieStatusMeter::DrawDual(g, x, y, legacy);
        else
            ZombieStatusMeter::Draw(g, x, y, legacy.front());
        return;
    }
    const bool plant = style <= Track::Sun;
    if (plant && green && !app.mClientSettings.mAlwaysShowFullHpBars)
    {
        const auto* mouse = app.mWidgetManager.get();
        if (!mouse || !mouse->mMouseIn || !Rect(x - 40, y - 70, 80, 90).Contains(mouse->mLastMouseX, mouse->mLastMouseY))
            return;
    }
    const int width = plant ? 42 : item.tint.mAlpha == 254 ? 48 : 44;
    const int height = plant ? std::clamp(blue, 2, 4) : style == Track::Body ? 4 : 3;
    const int left = x - width / 2;
    DrawBeveledRect(&g, left - 1, y - 1, width + 2, height + 2, 1, COLOR_HUD_FRAME);
    if (style == Track::Helmet)
    {
        const std::array fills{ratio, static_cast<float>(green) / MeterWidth, static_cast<float>(blue) / MeterWidth};
        DrawHelmetSegments(&g, left, y, width, std::span(fills).first(blue ? 3 : green ? 2 : 1));
        return;
    }
    const auto color = style == Track::Plant ? PlantHpColor(ratio) : style == Track::Pumpkin ? COLOR_PUMPKIN_ARMOR :
        style == Track::Sun ? (height == 3 ? Color(255, 255, 210) : COLOR_SUN_CRIT) : style == Track::Carrier ? COLOR_CARRIER_WARN :
        style == Track::Shield ? COLOR_ARMOR_T2 : COLOR_ZOMBIE_HP;
    DrawHBarFill(&g, left, y, width, height, ratio, color, style == Track::Body ? std::min(green, 100) : 0);
}

// Charred animations never need a ground clip. Reserve two off-board clip values
// (bit 0 = pressure); legacy readers simply clip well below the lawn.
constexpr int16_t ElectricCharActive = 0x4000;
static_assert(BOARD_HEIGHT < ElectricCharActive);

void CaptureZombie(CaptureList& list, Zombie& zombie, bool carried = false)
{
    Board& board = list.board;
    if (zombie.mZombieHeight == HEIGHT_GETTING_BUNGEE_DROPPED && !carried)
        return;

    if (zombie.mElectricCharred)
    {
        auto* anim = board.mApp->ReanimationTryToGet(zombie.mMoweredReanimID);
        const bool pressure = board.mZombies.mSize > 50 ||
            board.mZombies.mSize + board.mPlants.mSize + board.mProjectiles.mSize > 160;
        list.AddAnimation(anim, zombie.mRenderOrder, 0, 0, 0, nullptr, ElectricCharActive | int(pressure));
        return;
    }
    ZombieDrawPosition position;
    zombie.GetDrawPos(position);
    const float knockbackOffset = zombie.GetKnockbackDrawOffset();
    const float drawX = zombie.mX + knockbackOffset;
    if (!list.ordinary && !carried && zombie.mZombieType != ZOMBIE_BOSS && zombie.mDeathMarks > 0 && !zombie.IsDeadOrDying())
    {
        const auto bounds = zombie.GetZombieRect();
        Drawable mark;
        mark.kind = Kind::DeathMark;
        mark.order = zombie.mRenderOrder + 1;
        mark.x = bounds.mX + bounds.mWidth / 2 + knockbackOffset;
        mark.y = bounds.mY + 8;
        mark.cel = static_cast<uint8_t>(std::clamp(zombie.mDeathMarks, 1, 100));
        list.Add(std::move(mark));
    }
    const auto helms = zombie.GetHelmVisual();
    const auto* helmOverlay = helms.HasOverlay() ? &helms : nullptr;
    Color tint, additive;
    bool useAdditive = false;
    zombie.GetBodyDrawColors(tint, additive, useAdditive);
    const auto* bodyAdditive = useAdditive ? &additive : nullptr;

    const bool frozen = zombie.mIceTrapCounter > 0;
    float iceX, iceY, iceScale;
    const bool showIce = frozen && zombie.GetIceTrapDrawInfo(position, iceX, iceY, iceScale);
    int16_t clip = std::numeric_limits<int16_t>::max();
    if (position.mClipHeight > -100.0f)
        clip = static_cast<int16_t>(std::clamp(zombie.mY + position.mImageOffsetY + position.mBodyY +
            113.0f - position.mClipHeight, 0.0f, static_cast<float>(BOARD_HEIGHT)));
    auto* body = board.mApp->ReanimationTryToGet(zombie.mBodyReanimID);
    if (showIce)
        list.AddSprite(zombie.mRenderOrder, Sprite::IceBack, drawX + iceX, zombie.mY + iceY, iceScale);

    const auto captureBobsled = [&](bool beforeZombie)
    {
        if (!list.includeBobsled || !body || zombie.mZombieType != ZOMBIE_BOBSLED)
            return;
        const auto sled = zombie.GetBobsledDrawInfo(position, beforeZombie);
        if (sled.drawBack)
            list.AddSprite(zombie.mRenderOrder, Sprite::BobsledBack, drawX + sled.x, zombie.mY + sled.y,
                1.0f, 0.0f, sled.flash, sled.tint);
        if (sled.drawFront)
        {
            constexpr Sprite fronts[] = { Sprite::BobsledFront, Sprite::BobsledDamaged1, Sprite::BobsledDamaged2, Sprite::BobsledCrashed };
            list.AddSprite(zombie.mRenderOrder, fronts[sled.damageStage], drawX + sled.x, zombie.mY + sled.y,
                1.0f, 0.0f, sled.flash, sled.tint);
        }
    };
    Color spotlight;
    const bool dancing = zombie.mZombieType == ZOMBIE_DANCER && zombie.GetDancerSpotlight(spotlight);
    if (dancing)
        list.AddSprite(zombie.mRenderOrder, Sprite::SpotlightBack, drawX - 30, zombie.mY + 60.0f, 4, 0, 0, spotlight);
    if (zombie.mZombieType == ZOMBIE_BUNGEE && body)
    {
        float x, y;
        if (!carried && zombie.GetBungeeTarget(x, y))
            list.AddSprite(Board::MakeRenderOrder(RENDER_LAYER_PROJECTILE, zombie.mRow, 1), Sprite::BungeeTarget, x, y);
        const float scale = zombie.mScaleZombie;
        const int height = IMAGE_BUNGEECORD ? static_cast<int>(IMAGE_BUNGEECORD->GetCelHeight() * scale) : 0;
        if (height > 0 && body->TrackExists("Zombie_bungi_body"))
        {
            zombie.GetTrackPosition("Zombie_bungi_body", x, y);
            const int top = zombie.GetBungeeCordClip();
            for (float bottom = y; bottom > top; bottom -= height)
                list.AddSprite(zombie.mRenderOrder, Sprite::BungeeCord, drawX + 39 - 4 / scale,
                    zombie.mY - zombie.mPosY + bottom - height, scale, 0, top);
        }
    }
    captureBobsled(true);
    Image* newspaper;
    SexyMatrix3 newspaperMatrix;
    float newspaperAlpha;
    if (zombie.GetLayeredNewspaperDrawInfo(body, newspaper, newspaperMatrix, newspaperAlpha))
    {
        const int track = body->FindTrackIndex("anim_screendoor");
        SexyTransform2D nativeCenter;
        body->GetTrackMatrix(track, nativeCenter);
        const auto& instance = body->mTrackInstances[track];
        const float offsetX = newspaperMatrix.m02 - (nativeCenter.m02 - instance.mShakeX + 0.5f);
        const float offsetY = newspaperMatrix.m12 - (nativeCenter.m12 - instance.mShakeY + 0.5f);
        list.AddAnimation(body, zombie.mRenderOrder, drawX, static_cast<float>(zombie.mY), 0, &tint, clip,
            RENDER_GROUP_OVER_SHIELD, true, -1, nullptr, helmOverlay, bodyAdditive);
        list.AddAnimation(body, zombie.mRenderOrder, drawX + offsetX, zombie.mY + offsetY, 0, &tint, clip,
            -1, false, track, newspaper);
        list.AddAnimation(body, zombie.mRenderOrder, drawX, static_cast<float>(zombie.mY), 0, &tint, clip,
            RENDER_GROUP_OVER_SHIELD);
    }
    else if (zombie.mZombieType == ZOMBIE_BOSS)
    {
        int backLegRow = 0, frontLegRow = 0, backArmRow = 0;
        if (zombie.mZombiePhase == PHASE_BOSS_STOMPING)
        {
            backLegRow = zombie.mTargetRow;
            frontLegRow = zombie.mTargetRow;
        }
        else if (zombie.mZombiePhase == PHASE_BOSS_DROP_RV)
            backArmRow = zombie.mTargetRow;
        else if (zombie.mZombiePhase == PHASE_BOSS_BUNGEES_ENTER ||
            zombie.mZombiePhase == PHASE_BOSS_BUNGEES_DROP ||
            zombie.mZombiePhase == PHASE_BOSS_BUNGEES_LEAVE)
            backArmRow = 4;

        if (body && (zombie.mZombiePhase == PHASE_BOSS_HEAD_ENTER ||
            zombie.mZombiePhase == PHASE_BOSS_HEAD_IDLE_BEFORE_SPIT ||
            zombie.mZombiePhase == PHASE_BOSS_HEAD_IDLE_AFTER_SPIT ||
            zombie.mZombiePhase == PHASE_BOSS_HEAD_SPIT ||
            zombie.mZombiePhase == PHASE_BOSS_HEAD_LEAVE))
        {
            if (zombie.mTargetRow == 0)
                frontLegRow = 4;
            else if (zombie.mTargetRow == 4 && body->GetTrackVelocity("Boss_innerleg_foot") > 0.5f)
                frontLegRow = 4;
        }

        float armOffsetX = 0.0f;
        float armOffsetY = 0.0f;
        if (zombie.mZombiePhase == PHASE_BOSS_DROP_RV)
        {
            armOffsetY = (zombie.mTargetRow - 1) * 85.0f - zombie.mTargetCol * 20.0f;
            armOffsetX = zombie.mTargetCol * 80.0f;
        }
        else if (zombie.mZombiePhase == PHASE_BOSS_BUNGEES_ENTER ||
            zombie.mZombiePhase == PHASE_BOSS_BUNGEES_DROP ||
            zombie.mZombiePhase == PHASE_BOSS_BUNGEES_LEAVE)
        {
            armOffsetX = zombie.mTargetCol * 80.0f - 23.0f;
        }

        const uint32_t bossBaseId = static_cast<uint32_t>(board.mZombies.DataArrayGetID(&zombie)) & 0xFFFFFu;
        const auto addBossPart = [&](uint32_t partIndex, int order, float partX, float partY, int group) {
            const size_t first = list.items.size();
            if (list.AddAnimation(body, order, partX, partY, 0, &tint, clip, group, false, -1, nullptr, nullptr, bodyAdditive))
                list.items[first].entityId = 0x71000000u | (partIndex << 20) | bossBaseId;
        };
        constexpr int renderGroupBossBackLeg = 4;
        constexpr int renderGroupBossFrontLeg = 5;
        constexpr int renderGroupBossBackArm = 6;
        addBossPart(0, Board::MakeRenderOrder(RENDER_LAYER_BOSS, backLegRow, 2), drawX, static_cast<float>(zombie.mY), renderGroupBossBackLeg);
        addBossPart(1, Board::MakeRenderOrder(RENDER_LAYER_BOSS, frontLegRow, 2), drawX, static_cast<float>(zombie.mY), renderGroupBossFrontLeg);
        addBossPart(2, Board::MakeRenderOrder(RENDER_LAYER_BOSS, 4, 2), drawX, static_cast<float>(zombie.mY), 0);
        addBossPart(3, Board::MakeRenderOrder(RENDER_LAYER_BOSS, backArmRow, 3), drawX + armOffsetX, zombie.mY + armOffsetY, renderGroupBossBackArm);
    }
    else
    {
        constexpr int bungeeArms = 2;
        const int filterGroup = zombie.mZombieType == ZOMBIE_BUNGEE ? bungeeArms : -1;
        const bool excludeGroup = zombie.mZombieType == ZOMBIE_BUNGEE;
        list.AddAnimation(body, zombie.mRenderOrder, drawX, static_cast<float>(zombie.mY), 0, &tint, clip,
            filterGroup, excludeGroup, -1, nullptr, helmOverlay, bodyAdditive);
    }
    captureBobsled(false);
    if (dancing)
        list.AddSprite(zombie.mRenderOrder, Sprite::SpotlightFront, drawX - 30, zombie.mY - 480.0f, 4, 0, 0, spotlight);
    if (zombie.mZombieType == ZOMBIE_BUNGEE)
    {
        // The carrier's arms occupy their own reanimation group.
        constexpr int bungeeArms = 2;
        list.AddAnimation(body, zombie.mRenderOrder + 2, drawX, static_cast<float>(zombie.mY), 0, &tint, clip, bungeeArms);
    }
    if (zombie.mZombieType == ZOMBIE_BOSS)
    {
        for (const auto& ball : zombie.mBossFireballs)
        {
            auto* fireball = board.mApp->ReanimationTryToGet(ball.reanimId);
            const auto first = list.items.size();
            if (fireball && list.AddAnimation(fireball, fireball->mRenderOrder, 0.0f, 0.0f))
            {
                // Simultaneous balls must not interpolate against another ball of the same type.
                list.items[first].entityId = 0x70000000u | (static_cast<uint32_t>(ball.reanimId) & 0x0FFFFFFFu);
            }
        }
    }
    SexyTransform2D vase;
    if (zombie.mIsBlindBox && zombie.GetBlindBoxVaseTransform(vase))
    {
        Drawable item;
        item.order = zombie.mRenderOrder;
        item.type = static_cast<uint8_t>(Sprite::Vase);
        item.x = drawX + vase.m02;
        item.y = zombie.mY + vase.m12;
        item.a = vase.m00;
        item.b = vase.m01;
        item.c = vase.m10;
        item.d = vase.m11;
        item.tint = tint;
        item.clipBottom = clip;
        if (useAdditive)
            item.additive = additive;
        list.Add(std::move(item));
    }
    if (showIce)
        list.AddSprite(zombie.mRenderOrder, Sprite::IceFront, drawX + iceX, zombie.mY + iceY, iceScale);
    list.AddAttachments(zombie.mAttachmentID, zombie.mRenderOrder, knockbackOffset, position.mBodyY, 0, false, clip);
    for (int i = 0; i < 3; ++i)
    {
        float x, y;
        if (zombie.GetPlantStunStarPosition(i, x, y))
            list.AddSprite(zombie.mRenderOrder + 1, Sprite::Star, x + knockbackOffset, y, Zombie::PlantStunStarScale);
    }

    if (!list.ordinary && !carried && zombie.mZombieType != ZOMBIE_BOSS && !zombie.IsDeadOrDying() && zombie.IsOnBoard() &&
        !(board.IsWidescreenBushActiveForRow(zombie.mRow) && zombie.mPosX > WidescreenBush::kHudSuppressX) &&
        zombie.GetWidescreenSpawnFadeAlpha() >= 180)
    {
        Rect bounds = zombie.GetZombieRect();
        bounds.mX += static_cast<int>(std::lround(knockbackOffset));
        const int barY = zombie.GetHealthBarY(bounds.mY - 6) + FloatRoundToInt(board.SnowSlideOffset(&zombie));
        const int centerX = bounds.mX + bounds.mWidth / 2;
        const bool large = zombie.mZombieType == ZOMBIE_GARGANTUAR || zombie.mZombieType == ZOMBIE_REDEYE_GARGANTUAR ||
            zombie.mZombieType == ZOMBIE_ZAMBONI || zombie.mZombieType == ZOMBIE_CATAPULT;
        if (zombie.mBodyMaxHealth > 0 && Rect(0, 0, BOARD_WIDTH, BOARD_HEIGHT).Intersects(bounds))
        {
            const auto tint = [large](Track style, int a = 0, int b = 0) {
                auto color = TrackTint(style, a, b);
                color.mAlpha = large ? 254 : 255;
                return color;
            };
            const int execute = zombie.mDeathMarks || board.mApp->GetRelayPerks().HasEffect(RelayPerkEffect::FinalExecution, SEED_NONE)
                ? zombie.FinalExecutionThresholdPercent() : 0;
            int top = barY - 1;
            const int innerW = large ? 48 : 44;
            const int frameBottomY = top + 5;
            list.AddMeter(Meter::Health, centerX, top, MeterFill(float(zombie.mBodyHealth) / zombie.mBodyMaxHealth),
                tint(Track::Body, execute));
            std::array<int, 3> layers{};
            std::array<int, 3> layerHps{};
            int count = 0;
            const auto layer = [&](int hp, int maxHp) {
                if (hp > 0 && maxHp > 0)
                {
                    layerHps[count] = hp;
                    layers[count++] = MeterFill(float(hp) / maxHp);
                }
            };
            layer(zombie.mHelmHealth, zombie.mHelmMaxHealth);
            if (zombie.mExtraHelmHealth > 0)
                layer(zombie.mExtraHelmHealth, std::max(zombie.mExtraHelmHealth, zombie.ExtraHelmMaxHealth()));
            layer(zombie.mFlyingHealth, zombie.mFlyingMaxHealth);
            if (count)
                list.AddMeter(Meter::Armor, centerX, top -= 4, layers[0], tint(Track::Helmet, layers[1], layers[2]));
            const bool hasShield = zombie.mShieldHealth > 0 && zombie.mShieldMaxHealth > 0;
            if (hasShield)
                list.AddMeter(Meter::Armor, centerX, top -= 4, MeterFill(float(zombie.mShieldHealth) / zombie.mShieldMaxHealth),
                    tint(Track::Shield));
            std::array<BattleHud::ElementReadout, 2> elements{};
            const int n = BattleHud::ReadZombieElements(zombie, elements);
            if (n && list.meters.size() < MaxDrawables)
            {
                const auto type = ZombieStatusMeter::ElementKindToMeter(elements[0].type);
                if (n == 1)
                    list.AddMeter(type, centerX, top - 7, MeterFill(elements[0].ratio));
                else
                    list.AddDualMeter(type, MeterFill(elements[0].ratio), ZombieStatusMeter::ElementKindToMeter(elements[1].type),
                        MeterFill(elements[1].ratio), centerX, top - 7);
                list.meters.back().tint = TrackTint(Track::Elements, innerW);
            }

            const Rect frameRect(centerX - innerW / 2 - 1, top - 1, innerW + 2, frameBottomY - (top - 1));
            const int topSlotY = n > 0 ? (top - 8) : frameRect.mY;
            if (list.WantsHover(bounds, frameRect, topSlotY))
            {
                std::vector<BattleHud::HoverRow> rows;
                if (hasShield)
                    rows.push_back({BattleHud::COLOR_ARMOR_T2, std::to_string(zombie.mShieldHealth)});
                if (count > 0)
                {
                    std::string t1Text;
                    for (int i = 0; i < count; ++i)
                    {
                        if (i > 0)
                            t1Text += '+';
                        t1Text += std::to_string(layerHps[i]);
                    }
                    rows.push_back({BattleHud::COLOR_ARMOR_T1, std::move(t1Text)});
                }
                rows.push_back({BattleHud::COLOR_ZOMBIE_HP, std::to_string(zombie.mBodyHealth)});
                for (int i = 0; i < n; ++i)
                    rows.push_back({BattleHud::ElementColor(elements[i].type), std::to_string(elements[i].percent) + "%"});
                list.AddHudHover(false, bounds, frameRect, topSlotY, std::move(rows));
            }
        }
        if (zombie.mElementReactions.mShockedVulnTimer > 0 && Rect(0, 0, BOARD_WIDTH, BOARD_HEIGHT).Intersects(bounds))
            list.AddShockIcon(bounds.mX + bounds.mWidth / 2 + MeterWidth / 2 + 4, barY + 2);
    }

    if (zombie.mButteredCounter > 0)
    {
        float butterX = zombie.mPosX + position.mImageOffsetX + position.mHeadX + 11.0f;
        float butterY = zombie.mPosY + position.mImageOffsetY + position.mHeadY + position.mBodyY + 21.0f;
        float butterScale = 1.0f;
        if (zombie.mZombieType == ZOMBIE_CATAPULT && body)
            zombie.GetTrackPosition("Zombie_catapult_driver_head", butterX, butterY);
        else if (body)
            zombie.GetTrackPosition("anim_head1", butterX, butterY);
        butterX -= zombie.mPosX + 29.0f;
        butterY -= zombie.mPosY + 36.0f;
        switch (zombie.mZombieType)
        {
        case ZOMBIE_EXPLORER:
        case ZOMBIE_TOMB_RAISER:
        case ZOMBIE_POGO:
            butterY -= 5.0f;
            break;
        case ZOMBIE_GARGANTUAR:
        case ZOMBIE_REDEYE_GARGANTUAR:
            butterX -= 5.0f;
            butterY -= 15.0f;
            butterScale = 1.2f;
            break;
        case ZOMBIE_SQUASH_HEAD:
            butterX += 6.0f;
            butterY -= 9.0f;
            break;
        case ZOMBIE_WALLNUT_HEAD:
            butterX -= 6.0f;
            butterY -= 1.0f;
            break;
        case ZOMBIE_TALLNUT_HEAD:
            butterX -= 24.0f;
            butterY -= 39.0f;
            break;
        default:
            break;
        }
        list.AddSprite(zombie.mRenderOrder + 1, Sprite::ButterSplat, drawX + butterX, zombie.mY + butterY, butterScale);
    }

    if (zombie.HasShadow())
    {
        const int order = Board::MakeRenderOrder(RENDER_LAYER_GROUND, zombie.mRow, 3);
        list.AddSprite(order, board.StageIsNight() ? Sprite::NightShadow : Sprite::PlantShadow,
            drawX + position.mImageOffsetX + 23.0f, zombie.mY + position.mImageOffsetY + position.mBodyY + 92.0f,
            zombie.mScaleZombie);
    }
}

void CaptureRockChips(CaptureList& list, const Board& board)
{
    for (const auto& chip : board.mRockChips)
    {
        float x, y, angle;
        Color tint;
        if (!chip.Pose(board.mMainCounter, x, y, angle, tint)) continue;
        auto* image = Projectile::RockImage(3);
        list.AddSprite(Board::MakeRenderOrder(RENDER_LAYER_PROJECTILE, 5, 1), Sprite::RockChip,
            x - image->GetCelWidth() * 0.5f, y - image->GetCelHeight() * 0.5f,
            10.0f / image->GetCelWidth(), angle, 0, tint);
    }
}

void CaptureProjectile(CaptureList& list, Projectile& projectile, bool skipShadow = false)
{
    const int type = projectile.mProjectileType;
    if (type < 0 || type >= NUM_PROJECTILES)
        return;

    if (type != PROJECTILE_PUFF && (!skipShadow || (!list.ordinary && (projectile.mMotionType == MOTION_LOBBED || projectile.IsIceLance()))))
    {
        const bool lobbed = projectile.mMotionType == MOTION_LOBBED;
        const float altitude = std::clamp(-projectile.mPosZ, 0.0f, 200.0f);
        const float shadowScale = lobbed ? 320.0f / (altitude + 200.0f) : 1.0f;
        list.AddSprite(Board::MakeRenderOrder(RENDER_LAYER_GROUND, projectile.mRow, 3), Sprite::ProjectileShadow,
            projectile.mPosX + 3.0f, projectile.mShadowY, shadowScale, 0, list.board.StageIsNight() ? 1 : 0);
    }
    if (projectile.IsIceLance())
    {
        Drawable item;
        item.kind = Kind::IceLance;
        item.order = projectile.mRenderOrder;
        item.x = static_cast<float>(projectile.mX);
        item.y = static_cast<float>(projectile.mY);
        list.Add(std::move(item));
        return;
    }
    list.AddAttachments(projectile.mAttachmentID, projectile.mRenderOrder, 0, 0);
    if (type == PROJECTILE_BLOOMERANG || type == PROJECTILE_EXPLORER_TORCH ||
        type == PROJECTILE_TOMB_RAISER_BONE) return;

    float scale;
    Color tint;
    auto* image = projectile.GetDrawAppearance(scale, tint);
    if (type == PROJECTILE_PRIMAL_PEA)
    {
        list.AddSprite(projectile.mRenderOrder, static_cast<Sprite>(static_cast<int>(Sprite::Rock) + projectile.RockVariant()),
            projectile.mPosX + (projectile.IsBarragePea() ? 0 : 20) - image->GetCelWidth() * 0.5f,
            projectile.mPosY + projectile.mPosZ + 20 - image->GetCelHeight() * 0.5f,
            scale, std::remainder(projectile.mRotation, 6.2831853f), 0, tint);
        return;
    }
    const auto sprite = std::find_if(std::begin(SpriteImages), std::end(SpriteImages),
        [image](Image** candidate) { return image && *candidate == image; });
    if (sprite == std::end(SpriteImages))
        return;

    const auto spriteId = static_cast<Sprite>(sprite - std::begin(SpriteImages));
    if (projectile.IsReflected())
    {
        Drawable item;
        item.kind = Kind::ReflectedProjectile;
        item.order = projectile.mRenderOrder;
        item.type = static_cast<uint8_t>(spriteId);
        item.cel = static_cast<uint8_t>(projectile.mFrame);
        item.tint = tint;
        item.x = projectile.mPosX;
        item.y = projectile.mPosY + projectile.mPosZ;
        item.a = -scale;
        item.b = projectile.mVelX;
        item.c = projectile.mVelY;
        list.Add(std::move(item));
        return;
    }
    if (projectile.IsSporeWave())
    {
        for (int i = 0; i < Projectile::SporeWaveSpriteCount; ++i)
        {
            const auto [x, y] = projectile.SporeWaveSpritePosition(i);
            list.AddSprite(projectile.mRenderOrder, spriteId, x, y, scale, 0, projectile.mFrame, tint);
        }
        return;
    }
    constexpr float FullTurn = 6.283185307f;
    list.AddSprite(projectile.mRenderOrder, spriteId,
        projectile.mPosX, projectile.mPosY + projectile.mPosZ,
        scale, std::remainder(projectile.mRotation, FullTurn), projectile.mFrame, tint,
        projectile.mMotionType == MOTION_BEE_BACKWARDS);
}

void CaptureCoin(CaptureList& list, Coin& coin)
{
    if (coin.mType != COIN_USABLE_SEED_PACKET && list.AddAttachments(coin.mAttachmentID, coin.mRenderOrder, 0, 0))
        return;
    // Match Coin::Draw when the reanimation pool is exhausted. The temporary
    // pose has no persistent attachment ID and consumes one normal drawable.
    if (coin.IsSun() && (list.ordinary || list.items.size() < MaxDrawables))
    {
        Reanimation sun;
        sun.ReanimationInitializeType(coin.mPosX + coin.mWidth / 2, coin.mPosY + coin.mHeight / 2, REANIM_SUN);
        sun.OverrideScale(coin.mScale, coin.mScale);
        list.AddAnimation(&sun, coin.mRenderOrder, 0, 0);
        return;
    }
    switch (coin.mType)
    {
    case COIN_USABLE_SEED_PACKET:
        if (IsChooserSeed(coin.mUsableSeedType))
        {
            Drawable item;
            item.order = coin.mRenderOrder;
            item.kind = Kind::FreeCard;
            item.type = coin.mUsableSeedType;
            item.x = coin.mPosX;
            item.y = coin.mPosY;
            item.cel = coin.mIsBeingCollected ? 128 : 255;
            if (coin.mUsableSeedType == SEED_IMITATER)
                item.tint.mRed = static_cast<uint8_t>(coin.mUsableSeedImitater);
            item.tint.mGreen = coin.mIsVaseDropCard ? 255 : 0;
            list.Add(std::move(item));
        }
        break;
    case COIN_SILVER:
        list.AddSprite(coin.mRenderOrder, Sprite::CoinSilver, coin.mPosX + 8, coin.mPosY + 10, coin.mScale);
        break;
    case COIN_GOLD:
        list.AddSprite(coin.mRenderOrder, Sprite::CoinGold, coin.mPosX + 8, coin.mPosY + 10, coin.mScale);
        break;
    case COIN_DIAMOND:
        list.AddSprite(coin.mRenderOrder, Sprite::Diamond, coin.mPosX, coin.mPosY, coin.mScale);
        break;
    default:
        break;
    }
}

void CaptureMower(CaptureList& list, LawnMower& mower)
{
    Board& board = list.board;
    const bool triggered = mower.mMowerState == MOWER_TRIGGERED;
    const bool squished = mower.mMowerState == MOWER_SQUISHED;
    float x = mower.mPosX + 6.0f;
    float y = mower.mPosY - mower.mAltitude;
    if (mower.mMowerType == LAWNMOWER_POOL || mower.mMowerType == LAWNMOWER_ROOF)
    {
        if (triggered)
            x -= 10.0f;
        if (mower.mMowerType == LAWNMOWER_POOL)
            y -= triggered ? 7.0f : 33.0f;
        else
            y -= triggered ? 4.0f : 40.0f;
    }

    if (!squished)
        list.AddSprite(mower.mRenderOrder, board.StageIsNight() ? Sprite::NightShadow : Sprite::PlantShadow,
            mower.mPosX - 7.0f, mower.mPosY - mower.mAltitude + 47.0f);
    if ((triggered || squished) && list.AddAnimation(board.mApp->ReanimationTryToGet(mower.mReanimID), mower.mRenderOrder, x, y))
        return;

    const auto type = mower.mMowerType == LAWNMOWER_LAWN && board.mSuperMowerMode ? LAWNMOWER_SUPER_MOWER : mower.mMowerType;
    Drawable item;
    item.order = mower.mRenderOrder;
    item.kind = Kind::Mower;
    item.type = static_cast<uint8_t>(type);
    item.x = x;
    item.y = y + 19.0f;
    list.Add(std::move(item));
}

void CaptureGridItem(CaptureList& list, GridItem& item)
{
    Board& board = list.board;
    const auto* reanim = board.mApp->ReanimationTryToGet(item.mGridItemReanimID);
    if (reanim && reanim->mIsAttachment && item.mGridItemType != GRIDITEM_VASE_DROP)
        list.AddAnimation(reanim, item.mRenderOrder, 0, 0);
    const float x = static_cast<float>(board.GridToPixelX(item.mGridX, item.mGridY));
    const float y = static_cast<float>(board.GridToPixelY(item.mGridX, item.mGridY));
    switch (item.mGridItemType)
    {
    case GRIDITEM_VASE_DROP:
    {
        const float vaseX = x - 5.0f;
        const float vaseY = y - 15.0f;
        const float carrierAltitude = std::abs(item.mGridItemCounter) * 8.0f;
        if (reanim)
        {
            const int cordHeight = IMAGE_BUNGEECORD ? IMAGE_BUNGEECORD->GetCelHeight() : 0;
            for (float cordY = vaseY - carrierAltitude - 12.0f; cordHeight > 0 && cordY >= -cordHeight; cordY -= cordHeight)
                list.AddSprite(item.mRenderOrder, Sprite::BungeeCord, vaseX + 36.0f, cordY, 1.0f);
            list.AddAnimation(reanim, item.mRenderOrder, 0, 0, 0, nullptr,
                std::numeric_limits<int16_t>::max(), RENDER_GROUP_NORMAL);
        }
        if (item.mGridItemCounter >= 0)
            list.AddSprite(item.mRenderOrder, Sprite::NightShadow, vaseX - 5.0f, vaseY + 72.0f, 1.3f);
        const int cel = item.mGridItemState == GRIDITEM_STATE_SCARY_POT_LEAF ? 1 : 0;
        const float potY = item.mGridItemCounter < 0 ? vaseY - carrierAltitude : vaseY;
        list.AddSprite(item.mRenderOrder, Sprite::DroppedVase, vaseX, potY, 1.0f, 0, cel);
        if (reanim)
            list.AddAnimation(reanim, item.mRenderOrder, 0, 0, 0, nullptr,
                std::numeric_limits<int16_t>::max(), GridItem::VaseCarrierArms);
        break;
    }
    case GRIDITEM_CRATER:
    {
        const bool fading = item.mGridItemCounter < 9000;
        const Color tint(255, 255, 255, std::clamp(item.mGridItemCounter * 255 / 25, 0, 255));
        float craterX = x - 8.0f;
        float craterY = y + 40.0f;
        Sprite sprite = fading ? Sprite::FadingCrater : Sprite::Crater;
        int cel = board.StageIsNight() ? 1 : 0;
        if (board.IsPoolSquare(item.mGridX, item.mGridY))
        {
            sprite = board.StageIsNight() ? Sprite::CraterWaterNight : Sprite::CraterWaterDay;
            cel = fading ? 1 : 0;
            constexpr uint32_t CRATER_ANIM_PERIOD = 200;
            const float pos = item.mGridY * PI + item.mGridX * PI * 0.25f;
            const float time = static_cast<float>(board.mMainCounter % CRATER_ANIM_PERIOD) *
                (PI * 2.0f / static_cast<float>(CRATER_ANIM_PERIOD));
            craterY += sin(pos + time) * 2.0f;
        }
        else if (board.StageHasRoof())
        {
            if (item.mGridX < 5)
            {
                sprite = Sprite::CraterRoofLeft;
                craterX += 16.0f;
                craterY -= 16.0f;
            }
            else
            {
                sprite = Sprite::CraterRoofCenter;
                craterX += 18.0f;
                craterY -= 9.0f;
            }
            cel = fading ? 1 : 0;
        }
        list.AddSprite(item.mRenderOrder, sprite, craterX, craterY, 1, 0, cel, tint);
        break;
    }
    case GRIDITEM_LADDER:
        list.AddSprite(item.mRenderOrder, Sprite::Ladder, x + 25.0f, y - 4.0f, 0.8f);
        break;
    case GRIDITEM_GRAVESTONE:
    {
        const int cel = (item.mGridX + item.mGridY * 3) % 5;
        list.AddSprite(item.mRenderOrder, Sprite::Tombstone, x, y, 1, 0, cel);
        list.AddSprite(item.mRenderOrder, Sprite::TombstoneMound, x, y, 1, 0, cel);
        break;
    }
    default:
        break;
    }
}

Image* BattleSpriteImage(Sprite sprite)
{
    if (sprite >= Sprite::Rock && sprite < Sprite::Count)
        return Projectile::RockImage(static_cast<int>(sprite) - static_cast<int>(Sprite::Rock));
    if (sprite != Sprite::JackSmoke && sprite != Sprite::JackSproing)
        return *SpriteImages[static_cast<size_t>(sprite)];
    if (!gParticleDefArray || PARTICLE_JACKEXPLODE >= gParticleDefCount)
        return nullptr;
    const auto& definition = gParticleDefArray[PARTICLE_JACKEXPLODE];
    const std::string_view name = sprite == Sprite::JackSmoke ? "JackSmallClouds" : "JackExplodeSproing";
    for (int i = 0; i < definition.mEmitterDefCount; ++i)
    {
        const auto& emitter = definition.mEmitterDefs[i];
        if (emitter.mName && name == emitter.mName)
            return emitter.mImage;
    }
    return nullptr;
}

template <typename EmitFn>
void CaptureParticleSystemItems(
    CaptureList& list,
    PvzpParticleSystem* system,
    int order,
    float offsetX,
    float offsetY,
    bool accelerated,
    int systemBudget,
    EmitFn&& emit)
{
    auto& holder = *list.board.mApp->mEffectSystem->mParticleHolder;
    const auto effect = system->mEffectType;
    if (system->mDead || !system->mParticleDef || !IsBattleParticle(effect) ||
        (effect == PARTICLE_POOL_SPARKLY && list.board.HasFrozenPool()))
        return;
    const bool ambient = effect == PARTICLE_POOL_SPARKLY || effect == PARTICLE_SNOWPEA_TRAIL ||
        effect == PARTICLE_PUFFSHROOM_TRAIL || effect == PARTICLE_LANTERN_SHINE ||
        effect == PARTICLE_ICE_SPARKLE || effect == PARTICLE_ZAMBONI_SMOKE;
    const bool impact = effect == PARTICLE_MELONSPLASH || effect == PARTICLE_WINTERMELON ||
        effect == PARTICLE_JACKEXPLODE || effect == PARTICLE_POWIE || effect == PARTICLE_DOOM ||
        effect == PARTICLE_POPCORNSPLASH || effect == PARTICLE_POTATO_MINE || effect == PARTICLE_BOSS_EXPLOSION ||
        effect == PARTICLE_FIREBALL_DEATH || effect == PARTICLE_ICEBALL_DEATH || effect == PARTICLE_ICE_TRAP;
    const auto& definition = *system->mParticleDef;
    const std::span emitters(definition.mEmitterDefs, static_cast<size_t>(definition.mEmitterDefCount));
    for (auto* emitterNode = system->mEmitterList.mHead; emitterNode && systemBudget > 0; emitterNode = emitterNode->mNext)
    {
        auto* emitter = holder.mEmitters.DataArrayTryToGet(static_cast<unsigned>(emitterNode->mValue));
        if (!emitter || emitter->mDead)
            continue;
        unsigned emitterSample = 0;
        const auto flags = emitter->mEmitterDef->mParticleFlags;
        if ((accelerated && (flags & (1u << PARTICLE_SOFTWARE_ONLY))) ||
            (!accelerated && (flags & (1u << PARTICLE_HARDWARE_ONLY))))
            continue;
        for (auto* node = emitter->mParticleList.mHead; node && systemBudget > 0; node = node->mNext)
        {
            auto* particle = holder.mParticles.DataArrayTryToGet(static_cast<unsigned>(node->mValue));
            ParticleRenderParams params;
            if (!particle || particle->mCrossFadeDuration > 0 || !PvzpParticleEmitter::GetRenderParams(particle, &params))
                continue;
            const auto channel = [](float value) { return FloatRoundToInt(std::clamp(value, 0.0f, 255.0f)); };
            const int alpha = channel(params.mAlpha);
            if (!alpha)
                continue;
            auto* source = emitter->mImageOverride || emitter->mEmitterDef->mImage ? particle :
                holder.mParticles.DataArrayTryToGet(static_cast<unsigned>(particle->mCrossFadeParticleID));
            if (!source)
                continue;
            const auto* sourceEmitter = source->mParticleEmitter;
            const auto* def = sourceEmitter->mEmitterDef;
            const auto found = std::ranges::find_if(emitters, [def](const auto& entry) { return &entry == def; });
            if (found == emitters.end() || found - emitters.begin() > 255)
                continue;
            Rect sourceRect;
            const auto* image = GetParticleImageAndRect(source, params, sourceRect);
            if (!image || sourceRect.mWidth <= 0 || sourceRect.mHeight <= 0)
                continue;

            Drawable item;
            if (image != def->mImage)
            {
                const auto match = std::ranges::find_if(ParticleImages, [image](Image** entry) { return *entry == image; });
                if (match == std::end(ParticleImages))
                    continue;
                item.particleImage = static_cast<uint8_t>(match - std::begin(ParticleImages) + 1);
            }
            item.kind = Kind::BlastParticle;
            item.aboveLightning = effect == PARTICLE_LANTERN_SHINE || order >= RENDER_LAYER_UI_TOP;
            item.type = static_cast<uint8_t>(effect);
            item.cel = static_cast<uint8_t>(found - emitters.begin());
            item.order = order;
            item.x = params.mPosX + offsetX;
            item.y = params.mPosY + offsetY;
            item.a = params.mParticleScale;
            item.b = params.mParticleScale * params.mParticleStretch;
            item.c = std::remainder(params.mSpinPosition, 6.2831853f);
            item.tint = Color(channel(params.mRed), channel(params.mGreen), channel(params.mBlue), alpha);
            item.particleSource = sourceRect;
            item.particleExtraAdditive = sourceEmitter->mExtraAdditiveDrawOverride;
            emit(std::move(item), impact, (ambient ? 256u : 0u) + emitterSample++ * (impact ? 1u : 3u));
            --systemBudget;
        }
    }
}

void CaptureList::AddAttachedParticleSystem(PvzpParticleSystem* system, int order, float offsetX, float offsetY)
{
    auto& holder = *board.mApp->mEffectSystem->mParticleHolder;
    const auto id = static_cast<uint32_t>(holder.mParticleSystems.DataArrayGetID(system));
    capturedAttachedParticles.push_back(id);
    const bool accelerated = board.mApp->Is3DAccelerated();
    CaptureParticleSystemItems(*this, system, order, offsetX, offsetY, accelerated, 24,
        [&](Drawable&& item, bool, unsigned) {
            item.priority = RelayCoopFrame::Priority::Medium;
            Add(std::move(item));
        });
}

struct ParticleSample { Drawable item; unsigned rank; };

void CaptureBattleParticles(CaptureList& list, size_t budget = 320, std::vector<ParticleSample>* deferred = nullptr)
{
    auto& app = *list.board.mApp;
    auto& holder = *app.mEffectSystem->mParticleHolder;
    const bool accelerated = app.Is3DAccelerated();
    // Sample across simultaneous bursts before spending the budget on dense emitters.
    std::vector<ParticleSample> local;
    auto& samples = deferred ? *deferred : local;
    samples.clear();
    const bool pressured = budget < 320;
    size_t ordinary = 0;
    for (auto* system : holder.mParticleSystems)
    {
        const auto sysId = static_cast<uint32_t>(holder.mParticleSystems.DataArrayGetID(system));
        if (std::ranges::find(list.capturedAttachedParticles, sysId) != list.capturedAttachedParticles.end())
            continue;
        const auto effect = system->mEffectType;
        if (system->mDead || !system->mParticleDef || !IsBattleParticle(effect) ||
            (effect == PARTICLE_POOL_SPARKLY && list.board.HasFrozenPool()))
            continue;
        const bool ambient = effect == PARTICLE_POOL_SPARKLY || effect == PARTICLE_SNOWPEA_TRAIL ||
            effect == PARTICLE_PUFFSHROOM_TRAIL || effect == PARTICLE_LANTERN_SHINE ||
            effect == PARTICLE_ICE_SPARKLE || effect == PARTICLE_ZAMBONI_SMOKE;
        const bool impact = effect == PARTICLE_MELONSPLASH || effect == PARTICLE_WINTERMELON ||
            effect == PARTICLE_JACKEXPLODE || effect == PARTICLE_POWIE || effect == PARTICLE_DOOM ||
            effect == PARTICLE_POPCORNSPLASH || effect == PARTICLE_POTATO_MINE || effect == PARTICLE_BOSS_EXPLOSION ||
            effect == PARTICLE_FIREBALL_DEATH || effect == PARTICLE_ICEBALL_DEATH || effect == PARTICLE_ICE_TRAP;
        const unsigned first = static_cast<unsigned>(samples.size());
        if ((pressured || list.ordinary) && samples.size() >= budget * 2)
            break;
        int systemBudget = ambient ? 12 : 80;
        if (pressured)
        {
            if (!impact && ordinary >= budget)
                continue;
            const auto remaining = impact ? budget * 2 - samples.size() :
                std::min(budget - ordinary, budget * 2 - samples.size());
            systemBudget = std::min<int>(impact ? 32 : ambient ? 4 : 8, static_cast<int>(remaining));
        }
        if (list.ordinary) systemBudget = std::min(systemBudget, int(budget * 2 - samples.size()));
        CaptureParticleSystemItems(list, system, system->mRenderOrder, 0.0f, 0.0f, accelerated, systemBudget,
            [&](Drawable&& item, bool isImpact, unsigned baseRank) {
                const unsigned index = static_cast<unsigned>(samples.size()) - first;
                item.priority = !ambient && index < (isImpact ? 12u : 2u)
                    ? RelayCoopFrame::Priority::Medium : RelayCoopFrame::Priority::Low;
                samples.push_back({std::move(item), baseRank + index + (pressured && !isImpact ? 128u : 0u)});
                if (!isImpact)
                    ++ordinary;
            });
    }

    if (deferred) return;
    if (samples.size() > budget)
    {
        // Sort indices only. Preserve the original layering of the selected particles.
        std::vector<size_t> indices(samples.size());
        for (size_t i = 0; i < indices.size(); ++i)
            indices[i] = i;
        std::stable_sort(indices.begin(), indices.end(), [&](size_t a, size_t b) { return samples[a].rank < samples[b].rank; });
        indices.resize(budget);
        std::ranges::sort(indices);
        for (size_t i : indices)
            list.Add(std::move(samples[i].item));
    }
    else
        for (auto& sample : samples)
            list.Add(std::move(sample.item));
}

void DrawBlastParticle(Graphics* graphics, const Drawable& item)
{
    if (!gParticleDefArray || item.type >= gParticleDefCount)
        return;
    const auto& effect = gParticleDefArray[item.type];
    if (item.cel >= effect.mEmitterDefCount)
        return;
    const auto& emitter = effect.mEmitterDefs[item.cel];
    if (emitter.mParticleFlags & (1u << PARTICLE_FULLSCREEN))
    {
        graphics->SetColor(item.tint);
        graphics->FillFullScreenRect();
        return;
    }

    auto* image = item.particleImage ? *ParticleImages[item.particleImage - 1] : emitter.mImage;
    const Rect& source = item.particleSource;
    if (!image || source.mWidth == 0 || source.mHeight == 0 ||
        source.mX + source.mWidth > image->GetWidth() || source.mY + source.mHeight > image->GetHeight() ||
        item.a == 0.0f || item.b == 0.0f)
        return;
    graphics->SetColorizeImages(true);
    graphics->SetColor(item.tint);
    SexyTransform2D transform;
    PvzpScaleRotateTransformMatrix(transform, item.x, item.y, item.c, item.a, item.b);
    if (emitter.mParticleFlags & (1u << PARTICLE_ADDITIVE))
        graphics->SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
    graphics->DrawImageMatrix(image, transform, source);
    if (item.particleExtraAdditive)
    {
        graphics->SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
        graphics->DrawImageMatrix(image, transform, source);
    }
}

void DrawSprite(Graphics* graphics, const Drawable& item, DrawPose pose)
{
    if (item.type == static_cast<uint8_t>(Sprite::Vase))
    {
        SexyTransform2D matrix;
        matrix.m00 = item.a;
        matrix.m01 = item.b;
        matrix.m02 = pose.x;
        matrix.m10 = item.c;
        matrix.m11 = item.d;
        matrix.m12 = pose.y;
        if (item.clipBottom != std::numeric_limits<int16_t>::max())
            graphics->ClipRect(0, 0, BOARD_WIDTH, item.clipBottom);
        Zombie::DrawBlindBoxVase(graphics, matrix, item.tint, item.additive);
        return;
    }
    Image* image = BattleSpriteImage(static_cast<Sprite>(item.type));
    if (!image || image->mNumCols < 1 || image->mNumRows < 1)
        return;
    if (item.type == static_cast<uint8_t>(Sprite::BungeeCord) && item.cel)
        graphics->ClipRect(0, item.cel, BOARD_WIDTH, BOARD_HEIGHT);
    if (item.type == static_cast<uint8_t>(Sprite::DroppedVase))
    {
        if (image->mNumRows > 1)
            graphics->DrawImageCel(image, FloatRoundToInt(pose.x), FloatRoundToInt(pose.y),
                std::min<int>(item.cel, image->mNumCols - 1), 1);
        return;
    }
    if (item.type >= static_cast<uint8_t>(Sprite::BobsledBack) && item.type <= static_cast<uint8_t>(Sprite::BobsledCrashed))
    {
        graphics->SetColorizeImages(true);
        graphics->SetColor(item.tint);
        graphics->DrawImageF(image, pose.x, pose.y);
        if (item.cel > 0) // The sled uses one image per damage stage. This byte carries the hit flash.
        {
            graphics->SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
            graphics->SetColor(Color(item.cel, item.cel, item.cel, 255));
            graphics->DrawImageF(image, pose.x, pose.y);
        }
        return;
    }
    if (item.type == static_cast<uint8_t>(Sprite::IceBack) || item.type == static_cast<uint8_t>(Sprite::IceFront))
    {
        PvzpDrawImageScaledF(graphics, image, pose.x, pose.y, item.a, item.b);
        return;
    }
    const int width = image->GetCelWidth();
    const int height = image->GetCelHeight();
    const Rect rect(width * std::min<int>(item.cel, image->mNumCols - 1), 0, width, height);
    graphics->SetColorizeImages(true);
    graphics->SetColor(item.tint);
    if (item.kind == Kind::ReflectedProjectile)
    {
        SexyTransform2D transform;
        const float scaleX = item.b < 0.0f ? -item.a : item.a;
        PvzpScaleRotateTransformMatrix(transform, pose.x + width * 0.5f, pose.y + height * 0.5f, 0.0f, scaleX, item.a);
        graphics->DrawImageMatrix(image, transform, rect);
        return;
    }
    if (item.a == 1.0f && item.b == 1.0f && item.c == 0.0f)
    {
        graphics->DrawImageF(image, pose.x, pose.y, rect);
        return;
    }
    if (item.a == 0.0f || item.b == 0.0f)
        return;
    SexyTransform2D transform;
    PvzpScaleRotateTransformMatrix(transform, pose.x + width * 0.5f, pose.y + height * 0.5f, item.c, item.a, item.b);
    graphics->DrawImageMatrix(image, transform, rect);
}

void DrawIceLance(Graphics* graphics, DrawPose pose)
{
    graphics->Translate(FloatRoundToInt(pose.x), FloatRoundToInt(pose.y));
    Projectile::DrawIceLance(graphics);
}

void DrawZomboniIceStrip(Graphics* graphics, const BattleVisuals::ZomboniIceRow& ice)
{
    if (!IMAGE_ICE || !IMAGE_ICE_CAP)
        return;
    const int height = IMAGE_ICE->GetHeight();
    const int width = IMAGE_ICE->GetWidth();
    if (width <= 0 || height <= 0)
        return;
    const int alpha = 255 * std::min(ice.alphaTimer, 10) / 10;
    if (alpha < 255)
    {
        graphics->SetColorizeImages(true);
        graphics->SetColor(Color(255, 255, 255, alpha));
    }
    const int beginningX = ice.minX + 13;
    int deltaX = 0;
    for (int posX = beginningX; posX < BOARD_WIDTH; posX += deltaX)
    {
        if (posX == beginningX)
        {
            deltaX = (BOARD_WIDTH - beginningX) % width;
            if (!deltaX)
                deltaX = width;
        }
        else
            deltaX = width;
        const Rect srcRect(width - deltaX, 0, deltaX, height);
        const Rect dstRect(posX, ice.posY, deltaX, height);
        graphics->DrawImage(IMAGE_ICE, dstRect, srcRect);
    }
    graphics->DrawImage(IMAGE_ICE_CAP, ice.minX, ice.posY);
    graphics->SetColorizeImages(false);
}

void DrawZomboniIceRows(Graphics* graphics, std::span<const BattleVisuals::ZomboniIceRow> rows)
{
    for (const auto& ice : rows)
    {
        if (ice.meltedMask == 0)
        {
            DrawZomboniIceStrip(graphics, ice);
            continue;
        }
        int left = 0;
        for (int col = 0; col < MAX_GRID_SIZE_X; ++col)
        {
            if ((ice.meltedMask & (1u << col)) == 0)
                continue;
            const int right = col * LAWN_TILE_WIDTH + LAWN_XMIN;
            if (right > left)
            {
                Graphics strip(*graphics);
                strip.ClipRect(left, 0, right - left, BOARD_HEIGHT);
                DrawZomboniIceStrip(&strip, ice);
            }
            left = right + LAWN_TILE_WIDTH;
        }
        if (left < BOARD_WIDTH && (ice.meltedMask & (1u << (MAX_GRID_SIZE_X - 1))) == 0)
        {
            Graphics strip(*graphics);
            strip.ClipRect(left, 0, BOARD_WIDTH - left, BOARD_HEIGHT);
            DrawZomboniIceStrip(&strip, ice);
        }
    }
}

void DrawFriendlyIceRows(Graphics* graphics, const Environment& environment, BackgroundType scene)
{
    if (!environment.friendlyIce)
        return;
    const bool roof = scene == BACKGROUND_5_ROOF || scene == BACKGROUND_6_BOSS;
    for (const auto& row : environment.friendlyIce->rows)
        if (!row.segments.empty())
            Board::DrawFriendlyIce(graphics, row.segments, row.groundY, roof);
}

void DrawAnimation(LawnApp& app, Graphics* graphics, const Drawable& item, Reanimation& anim, DrawPose pose, bool ordinary = false)
{
    const auto& definition = *anim.mDefinition;
    // Never apply remote Explorer / Tomb Raiser indices to a local substitute skeleton.
    if (((item.type == REANIM_EXPLORER || item.type == REANIM_EXPLORER_TORCH_PROJ) &&
            (!ExtensionPlants::ExplorerAvailable() || definition.mTracks.count != static_cast<int>(item.groups.size()))) ||
        ((item.type == REANIM_TOMB_RAISER || item.type == REANIM_TOMB_RAISER_BONE_PROJ) &&
            (!ExtensionPlants::TombRaiserAvailable() || definition.mTracks.count != static_cast<int>(item.groups.size()))))
    {
        if (item.type == REANIM_EXPLORER || item.type == REANIM_TOMB_RAISER)
            app.mReanimatorCache->DrawCachedZombie(graphics, pose.x - 105, pose.y - 160, ZOMBIE_NORMAL);
        else if (IMAGE_PROJECTILEPEA)
        {
            Graphics flame(*graphics);
            flame.SetColorizeImages(true);
            flame.SetColor(Color(255, 148, 48));
            PvzpDrawImageCelCenterScaledF(&flame, IMAGE_PROJECTILEPEA, pose.x - 14.0f, pose.y - 14.0f, 0, 1.0f, 1.0f);
        }
        return;
    }
    if ((item.type == REANIM_SNAPDRAGON_FIRE || item.type == REANIM_SNAPDRAGON_BURST) &&
        (!ExtensionPlants::Available(SEED_SNAPDRAGON) || definition.mTracks.count != static_cast<int>(item.groups.size())))
        return;
    const bool sharedGroup = item.type == REANIM_BONKCHOY && item.groups.size() == 1;
    const int trackCount = sharedGroup ? anim.mDefinition->mTracks.count : static_cast<int>(item.groups.size());
    const int frameEnd = item.frameStart + item.frameCount;
    if ((item.type == REANIM_BONKCHOY && (!sharedGroup || !anim.TrackExists("anim_ult_loop"))) ||
        ((item.type == REANIM_ICEBERG_LETTUCE || item.type == REANIM_PRIMAL_SUNFLOWER ||
          item.type == REANIM_PRIMAL_PEASHOOTER || item.type == REANIM_LIGHTNING_REED ||
          item.type == REANIM_SNAPDRAGON) && definition.mTracks.count != trackCount))
    {
        // An older local pak can lack this plant. Never apply foreign track indices.
        Plant::DrawSeedType(graphics, SEED_PEASHOOTER, SEED_NONE, VARIATION_NORMAL, pose.x, pose.y);
        return;
    }
    if (trackCount == 0 || definition.mTracks.count != trackCount || !anim.mTrackInstances ||
        frameEnd > definition.mTracks.tracks[0].mTransforms.count)
        return;

    anim.mAnimTime = pose.phase / 65535.0f;
    anim.mFrameStart = item.frameStart;
    anim.mFrameCount = item.frameCount;
    anim.mLoopType = static_cast<ReanimLoopType>(item.loop);
    anim.mFilterEffect = static_cast<FilterEffect>(item.filter - 1);
    anim.mColorOverride = item.tint;
    anim.mEnableExtraAdditiveDraw = item.additive.mAlpha != 0;
    anim.mExtraAdditiveColor = item.additive;
    anim.mOverlayMatrix.m00 = item.a;
    anim.mOverlayMatrix.m01 = item.b;
    anim.mOverlayMatrix.m02 = pose.x;
    anim.mOverlayMatrix.m10 = item.c;
    anim.mOverlayMatrix.m11 = item.d;
    anim.mOverlayMatrix.m12 = pose.y;
    unsigned visibleGroups = 0;
    // Fixed linked buckets preserve track order. Bonk Choy has a single implicit range.
    std::array<int, RENDER_GROUP_MAX+1> first{}, last{};
    std::array<int, MaxTracks> next;
    first.fill(-1);
    for (int index = 0; index < trackCount; ++index)
    {
        const auto group = item.groups[sharedGroup ? 0 : index];
        if (group != HiddenTrack)
        {
            if (definition.mTracks.tracks[index].mTransforms.count < frameEnd)
                return;
            visibleGroups |= 1u << group;
            if (ordinary && !sharedGroup)
            {
                if (first[group] < 0) first[group] = index;
                else next[last[group]] = index;
                last[group] = index;
                next[index] = -1;
            }
        }
        anim.mTrackInstances[index].mRenderGroup = group == HiddenTrack ? RENDER_GROUP_HIDDEN : group;
        anim.mTrackInstances[index].mImageOverride = nullptr;
    }
    for (const auto& [track, image] : item.overrides)
        anim.mTrackInstances[track].mImageOverride = *OverrideImages[image];
    if (item.type == REANIM_ZOMBIES_WON && anim.TrackExists("fullscreen"))
        anim.GetTrackInstanceByName("fullscreen")->mTrackColor = Color::Black;
    if (item.clipBottom != std::numeric_limits<int16_t>::max())
        graphics->ClipRect(0, 0, BOARD_WIDTH, item.clipBottom);
    if (item.type == REANIM_ZOMBIE_CHARRED && (item.clipBottom & ~1) == ElectricCharActive)
    {
        // Reconstruct the standard torso relative to PlayCharredAnimation's origin.
        const float scale = std::abs(item.a);
        const Rect bounds(int(pose.x + 14 * item.a), int(pose.y + 10 * scale),
            int(42 * scale), int(115 * scale));
        Zombie::DrawElectricChar(graphics, anim, bounds, app.mUpdateCount,
            app.mClientSettings.mReduceHighWaveEffects || (item.clipBottom & 1));
        return;
    }
    const auto drawGroup = [&](Graphics* g, int group) {
        if (!ordinary) { anim.DrawRenderGroup(g, group); return; }
        // Remote attachments are standalone drawables, never local attachment handles.
        PvzpTriangleGroup triangles;
        ReanimatorFrameTime time;
        anim.GetFrameTime(&time);
        for (int n = sharedGroup ? 0 : first[group]; n >= 0 && n < trackCount; n = sharedGroup ? n+1 : next[n])
            anim.DrawTrack(g, n, group, &triangles, &time);
        triangles.DrawGroup(g);
    };
    if (visibleGroups & (1u << RENDER_GROUP_NORMAL))
        drawGroup(graphics, RENDER_GROUP_NORMAL);
    if (item.helms.HasOverlay())
        Zombie::DrawLayeredHelms(graphics, &anim, item.helms);
    for (int group = RENDER_GROUP_NORMAL + 1; group <= RENDER_GROUP_MAX; ++group)
        if (visibleGroups & (1u << group))
        {
            if (group == Zombie::BossFireballAdditiveGroup &&
                (item.type == REANIM_BOSS_FIREBALL || item.type == REANIM_BOSS_ICEBALL))
            {
                Graphics glow(*graphics);
                glow.SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
                drawGroup(&glow, group);
            }
            else
                drawGroup(graphics, group);
        }
}

void DrawDropCard(Graphics* graphics, const Drawable& item, bool fullPool, DrawPose pose)
{
    const auto seed = static_cast<SeedType>(item.type);
    const auto imitater = seed == SEED_IMITATER && IsImitaterTarget(item.tint.mRed)
        ? static_cast<SeedType>(item.tint.mRed) : SEED_NONE;
    if (seed == SEED_IMITATER && imitater == SEED_NONE)
        return;
    const bool freePoolDrop = fullPool && item.tint.mGreen == 255;
    graphics->SetColor(Color::White);
    graphics->SetColorizeImages(false);
    DrawSeedPacket(graphics, pose.x, pose.y, seed, imitater, 0.0f, item.cel,
        freePoolDrop, false, 0, 0, false, freePoolDrop);
}

void DrawSeedBank(Board& board, Graphics* graphics, const Frame& frame)
{
    if (!IMAGE_SEEDBANK || frame.seedSlots.empty())
        return;

    const int numPackets = std::min<int>(static_cast<int>(frame.seedSlots.size()), SEEDBANK_MAX);
    const bool hasBonusSlot = (frame.seedSlots[numPackets - 1].effects & 8) != 0;
    const int lockedSlot = board.StageLockedSlot(numPackets, hasBonusSlot ? numPackets - 1 : -1, false);
    const int extraWidth = board.GetSeedBankExtraWidth(numPackets);
    const uint8_t trophyTier = SeedTrophyFrameStyle::ResolveSpectatorTargetTrophyTier(board.mApp);
    Image* bankImg = SeedTrophyFrameStyle::GetTrophyImage(IMAGE_SEEDBANK, trophyTier);
    Graphics bank(*graphics);
    bank.Translate(board.GetSeedBankHudX(), 0);
    const Rect srcRect(bankImg->mWidth - extraWidth - 12, 0, extraWidth + 12, bankImg->mHeight);
    bank.DrawImage(bankImg, 0, 0);
    bank.DrawImage(bankImg, bankImg->mWidth - 12, 0, srcRect);
    if (trophyTier > 0)
        SeedTrophyFrameStyle::DrawSeedBankTrophyOverlay(&bank, 0, 0, bankImg->mWidth + extraWidth, bankImg->mHeight, trophyTier);

    for (int i = 0; i < numPackets; ++i)
        if (frame.seedSlots[i].magazine)
            DrawMagazineBase(&bank, board.GetSeedPacketPositionX(i, numPackets), 8);
    for (int i = 0; i < numPackets; ++i)
    {
        const auto& slot = frame.seedSlots[i];
        const int slotX = board.GetSeedPacketPositionX(i, numPackets);
        constexpr int slotY = 8;
        if (slot.packetType == SEED_NONE && slot.magazine)
            continue;
        if (slot.packetType == SEED_NONE)
        {
            Graphics empty(*graphics);
            empty.Translate(board.GetSeedBankHudX(), 0);
            const Rect rect(slotX + 1, slotY + 1, SEED_PACKET_WIDTH - 2, SEED_PACKET_HEIGHT - 2);
            empty.SetColor(Color(0, 0, 0, 65));
            empty.FillRect(rect);
            empty.SetColor(Color(213, 198, 163, 110));
            empty.DrawRect(rect);
            if ((slot.effects & 8) && !(slot.effects & 2))
                DrawPocketSlotLight(&empty, slotX, slotY, slot.effectTick, true);
            continue;
        }
        if (slot.magazine)
            DrawMagazineCardBack(&bank, slotX, slotY, slot.packetType, slot.imitaterType, slot.magazine - 1,
                slot.magazineSlide, slot.magazineBurst);
        Graphics reel(bank);
        reel.ClipRect(slotX, slotY, SEED_PACKET_WIDTH, SEED_PACKET_HEIGHT);
        if (slot.flipOffset)
            DrawSeedPacket(&reel, static_cast<float>(slotX), slotY + slot.flipOffset - SEED_PACKET_HEIGHT,
                static_cast<SeedType>(slot.previous), slot.previousImitater == EmptySeedByte ? SEED_NONE : static_cast<SeedType>(slot.previousImitater),
                slot.percentDark / 255.0f, slot.grayness, false, false, 0);
        const int bounce = slot.magazineBurst > 14 ? -1 : 0;
        DrawSeedPacket(&reel, static_cast<float>(slotX), slotY + slot.flipOffset + bounce,
            slot.packetType, slot.imitaterType, slot.percentDark / 255.0f, slot.grayness, false, false, 0, -1, slot.magazine != 0,
            false, false, (slot.effects & 8) && !(slot.effects & 2) ? slot.effectTick : -1,
            slot.percentDark > 0 || slot.grayness < 255);
        const std::string costStr = std::to_string(slot.cost);
        _Font* textFont = FONT_PICO129;
        const int textX = slotX + 32 - textFont->StringWidth(costStr);
        const int textY = slotY + textFont->GetAscent() + 54;
        PvzpDrawString(&reel, costStr, textX, textY + slot.flipOffset, textFont, Color::Black, DS_ALIGN_LEFT);
        DrawRelaySeedPacketEffects(&bank, slotX, slotY, slot.effectTick, (slot.effects & 1) != 0, (slot.effects & 2) != 0, (slot.effects & 4) != 0);
        if (slot.magazine)
            DrawMagazineDetails(&bank, slotX, slotY, slot.effectTick, slot.magazine - 1, slot.magazineProgress, slot.magazineBurst);
        DrawSeedCooldown(&bank, slotX, slotY, slot.cooldownTenths);
        if (i == lockedSlot && board.IsStageLockedSeed(slot.packetType) && IMAGE_LOCK)
            PvzpDrawImageScaledF(&bank, IMAGE_LOCK, slotX + 24, slotY + 3, 0.55f, 0.55f);
    }

    const std::string moneyLabel = std::to_string(std::max(frame.sunMoney, 0));
    PvzpDrawString(&bank, moneyLabel, 34, 78, FONT_CONTINUUMBOLD14, Color(0, 0, 0), DS_ALIGN_CENTER);
    DrawRelaySunSupply(&bank, frame.supplySun, frame.supplyTicks);
}

void DrawWaveProgressApp(LawnApp& app, Graphics* graphics, uint8_t wave, uint8_t waveCount, uint8_t waveProgress)
{
    if (!IMAGE_FLAGMETER || waveCount == 0)
        return;

    const int width = IMAGE_FLAGMETER->GetCelWidth();
    const int height = IMAGE_FLAGMETER->GetCelHeight();
    const int x = BOARD_WIDTH - width - 12;
    const int y = BOARD_HEIGHT - height;
    graphics->DrawImageCel(IMAGE_FLAGMETER, x, y, 0);
    const int portion = std::min(waveProgress * 143 / PROGRESS_METER_COUNTER, width - 7);
    if (portion > 0 && IMAGE_FLAGMETER->mHeight >= height * 2)
    {
        const Rect source(width - portion - 7, height, portion, height);
        const Rect destination(x + source.mX, y, portion, height);
        graphics->DrawImage(IMAGE_FLAGMETER, destination, source);
    }
    if (app.IsRelayRoomMatch() && app.mRelay->GetRoom().hasStage)
    {
        const auto& stage = app.mRelay->GetRoom().stage;
        const std::string stageStr = std::format("{} {}/{}",
            app.GetString("RELAY_STAGE_PROGRESS", "Stage"), stage.index, stage.total);
        const int textWidth = FONT_DWARVENTODCRAFT12->StringWidth(stageStr);
        graphics->SetColor(Color(28, 22, 16, 185));
        graphics->FillRect(x + width / 2 - textWidth / 2 - 6, 541, textWidth + 12, 16);
        PvzpDrawString(graphics, stageStr, x + width / 2, 554, FONT_DWARVENTODCRAFT12,
            Color(255, 235, 176), DS_ALIGN_CENTER);
    }
    PvzpDrawString(graphics, std::to_string(wave) + "/" + std::to_string(waveCount),
        x + width / 2, y + 14, FONT_DWARVENTODCRAFT12, Color(255, 235, 176), DS_ALIGN_CENTER);
}

}

Image* LoadSceneBackground(BackgroundType background)
{
    using BackgroundAsset = std::pair<std::string, Image**>;
    static const std::array backgrounds{
        BackgroundAsset{"DelayLoad_Background1", &IMAGE_BACKGROUND1},
        BackgroundAsset{"DelayLoad_Background2", &IMAGE_BACKGROUND2},
        BackgroundAsset{"DelayLoad_Background3", &IMAGE_BACKGROUND3},
        BackgroundAsset{"DelayLoad_Background4", &IMAGE_BACKGROUND4},
        BackgroundAsset{"DelayLoad_Background5", &IMAGE_BACKGROUND5},
        BackgroundAsset{"DelayLoad_Background6", &IMAGE_BACKGROUND6BOSS},
    };
    if (background < BACKGROUND_1_DAY || background > BACKGROUND_6_BOSS)
        return nullptr;
    const auto& [group, image] = backgrounds[background];
    if (*image)
        return *image;
    return PvzpLoadResources(group) ? *image : nullptr;
}

bool IsBattleFoley(FoleyType type)
{
    switch (type)
    {
    case FOLEY_DROP:
    case FOLEY_BLEEP:
    case FOLEY_CHIME:
    case FOLEY_WINMUSIC:
    case FOLEY_FINAL_FANFARE:
    case FOLEY_PRIZE:
        return false;
    default:
        return type >= 0 && type < NUM_FOLEY;
    }
}

std::optional<uint8_t> SampleCode(intptr_t sample)
{
    for (size_t i = 0; i < std::size(BattleSamples); ++i)
        if (*BattleSamples[i] == sample)
            return static_cast<uint8_t>(SampleCodeBase + i);
    return std::nullopt;
}

std::optional<intptr_t> AudioSample(const AudioCue& cue)
{
    // Validation can run on a decoder thread. Resolve only the built-in fallback
    // here and defer pak access and mixer work to the active view's main thread.
    const auto slot = ExtensionAudio::Lookup(cue.code);
    // Optional map cues never resolve a vanilla sound, including during headless capture.
    if (slot == ExtensionAudio::Slot::Storm || slot == ExtensionAudio::Slot::StormEnd)
        return intptr_t{-1};
    if (slot != ExtensionAudio::Slot::Count)
        return AudioSample({cue.sequence, static_cast<uint8_t>(ExtensionAudio::Actions[static_cast<size_t>(slot)].fallback)});
    if (cue.code >= SampleCodeBase)
    {
        const size_t index = cue.code - SampleCodeBase;
        return index < std::size(BattleSamples) ? std::optional(*BattleSamples[index]) : std::nullopt;
    }
    const auto type = static_cast<FoleyType>(cue.code);
    if (!IsBattleFoley(type))
        return std::nullopt;
    const auto* foley = LookupFoley(type);
    if (foley->mFoleyFlags & (1U << FOLEYFLAGS_LOOP))
        return std::nullopt;
    size_t variations = 0;
    while (variations < std::size(foley->mSfxID) && foley->mSfxID[variations])
        ++variations;
    return variations ? std::optional(*foley->mSfxID[cue.sequence % variations]) : std::nullopt;
}

std::span<const AudioCue> AudioCues(const Snapshot& snapshot)
{
    return snapshot.frame ? std::span<const AudioCue>(snapshot.frame->audio) : std::span<const AudioCue>{};
}

struct WireWriter
{
    std::vector<uint8_t> bytes;
    void Byte(unsigned n) { bytes.push_back(uint8_t(n)); }
    void Word(unsigned n) { Byte(n); Byte(n >> 8); }
    void Dword(uint32_t n) { Word(n); Word(n >> 16); }
    void Quantized(float value, float units)
    {
        Word(uint16_t(std::lround(std::clamp(std::isfinite(value) ? value * units : 0.f, -32768.f, 32767.f))));
    }
    template<class Range> void Append(const Range& r) { bytes.insert(bytes.end(), r.begin(), r.end()); }
};

// Board-dependent values are copied on the game thread. Narrowing, quantization
// and LE serialization use the same schema on the encoder without reading Board.
struct CapturedFields
{
    struct Field
    {
        unsigned value;
        float scalar, units;
    };
    std::vector<Field> fields;
    size_t size = 0;
    size_t Position() const { return size; }
    void Clear() { size = 0; fields.clear(); }
    void Byte(unsigned n) { fields.push_back({n, 0, 0}); ++size; }
    void Word(unsigned n) { fields.push_back({n, 0, -1}); size += 2; }
    void Quantized(float n, float units) { fields.push_back({0, n, units}); size += 2; }
    void Emit(WireWriter& writer) const
    {
        for (const auto& field : fields)
            if (field.units > 0) writer.Quantized(field.scalar, field.units);
            else if (field.units < 0) writer.Word(field.value);
            else writer.Byte(field.value);
    }
};

struct RawSpectatorCapture
{
    uint32_t stamp = 0, pool = 0;
    int background = 0, sun = 0, supply = 0, ticks = 0, slots = 0, wave = 0, waves = 0, progress = 0;
    std::vector<Drawable> items, meters;
    std::vector<CellStatus> cells;
    std::vector<AudioCue> audio;
    std::vector<PlantStatusView::PlantEntry> plants;
    std::vector<RelayPerkState::HeldPerk> held;
    CapturedFields environment, seeds;
    std::vector<ParticleSample> samples;
    size_t sampleBudget = 0;
    ArcLayout arcs;
};

void CaptureRaw(Board& board, std::span<const AudioCue> audio, std::shared_ptr<RawSpectatorCapture>& capture)
{
    if (!capture) capture = std::make_shared<RawSpectatorCapture>();
    auto& raw = *capture;
    raw.stamp = uint32_t(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
    raw.items.clear();
    raw.meters.clear();
    raw.cells.clear();
    CaptureList list{board, std::move(raw.items), std::move(raw.meters)};
    list.ordinary = true;
    list.cells = &raw.cells;
    using P = RelayCoopFrame::Priority;
    const auto tag = [&](size_t first, uint32_t category, uint32_t id, P priority, bool snap = false, bool spore = false) {
        bool primary = true;
        for (auto i = first; i < list.items.size(); ++i)
        {
            auto& item = list.items[i];
            // Independent bursts are added later by the encoder. These are attached effects.
            if (item.kind == Kind::BlastParticle)
            {
                item.priority = P::Medium;
                continue;
            }
            if (item.kind == Kind::Sprite &&
                (item.type == uint8_t(Sprite::PlantShadow) || item.type == uint8_t(Sprite::NightShadow) ||
                 item.type == uint8_t(Sprite::ProjectileShadow) || item.type == uint8_t(Sprite::LandingDust)))
            {
                item.priority = P::Low;
                continue;
            }
            if (spore && !primary) { item.priority = P::Low; continue; }
            const bool attachment = (item.entityId >> 28) == 6;
            const bool iceLayer = item.kind == Kind::Sprite &&
                (item.type == uint8_t(Sprite::IceBack) || item.type == uint8_t(Sprite::IceFront));
            item.priority = (attachment && category < 3) || iceLayer ? P::Medium : priority;
            if (!item.entityId || (attachment && (category == 4 || category == 5)))
                item.entityId = (category << 28) | (id & 0x0fffffffu);
            item.entityFlags = snap ? 3 : 1;
            primary = false;
        }
    };
    int core = 0, zombies = 0;
    list.includeBobsled = true;
    for (Plant* plant : board.mPlants)
        if (plant->mVisible && !plant->mDead && plant->mOnBungeeState == NOT_ON_BUNGEE)
        {
            const auto first = list.items.size();
            ++core;
            CapturePlant(list, *plant);
            tag(first, 1, board.mPlants.DataArrayGetID(plant), P::Critical, board.SnowSlideOffset(plant) != 0);
            const float offset = board.SnowSlideOffset(plant);
            for (size_t index = first; index < list.items.size(); ++index)
                list.items[index].y += offset;
        }
    const auto ashStart = list.items.size();
    CaptureBurnAsh(list);
    for (auto i = ashStart; i < list.items.size(); ++i) list.items[i].priority = P::Medium;
    CapturePlantMeters(list);
    for (Zombie* zombie : board.mZombies)
        if (zombie->mVisible && !zombie->mDead && zombie->mZombieHeight != HEIGHT_GETTING_BUNGEE_DROPPED)
        {
            const auto first = list.items.size();
            ++zombies;
            CaptureZombie(list, *zombie);
            tag(first, 2, board.mZombies.DataArrayGetID(zombie), P::Critical,
                board.SnowSlideOffset(zombie) != 0 || zombie->GetKnockbackDrawOffset() != 0 ||
                zombie->mThrowMotion == ZombieThrowMotion::Landing);
            if (zombie->mZombieType == ZOMBIE_BOSS)
            {
                CellStatus boss{255};
                boss.count = BattleHud::ReadZombieElements(*zombie, boss.elements);
                raw.cells.push_back(boss);
            }
            if (auto* payload = zombie->GetBungeePayload())
            {
                const auto firstPayloadItem = list.items.size();
                CaptureZombie(list, *payload, true);
                tag(firstPayloadItem, 2, board.mZombies.DataArrayGetID(payload), P::Critical, true);
                const auto payloadOffset = zombie->BungeePayloadDrawOffsetY(*payload);
                for (size_t index = firstPayloadItem; index < list.items.size(); ++index)
                    list.items[index].y += payloadOffset;
            }
            const float offset = board.SnowSlideOffset(zombie);
            for (size_t index = first; index < list.items.size(); ++index)
                list.items[index].y += offset;
            if (offset != 0.0f)
                list.AddSprite(zombie->mRenderOrder - 1, Sprite::LandingDust, zombie->mX + 38.0f,
                    zombie->mY + 95.0f + offset, 0.45f, 0.0f, 0, Color(240, 249, 255, board.mSnowSlideTicks * 4));
        }
    for (LawnMower* mower : board.mLawnMowers)
        if (mower->mVisible && !mower->mDead)
        {
            const auto first = list.items.size();
            CaptureMower(list, *mower);
            tag(first, 3, board.mLawnMowers.DataArrayGetID(mower), P::Critical);
        }
    for (Coin* coin : board.mCoins)
    {
        if (!coin->mVisible || coin->mDead)
            continue;
        const auto first = list.items.size();
        CaptureCoin(list, *coin);
        tag(first, 4, board.mCoins.DataArrayGetID(coin), P::High);
        for (size_t index = first; index < list.items.size(); ++index)
            list.items[index].aboveLightning = true;
    }
    core += zombies;
    for (Projectile* shot : board.mProjectiles)
        if (shot->mVisible && !shot->mDead) ++core;
    const bool reduced = board.mApp->mClientSettings.mReduceHighWaveEffects;
    const bool busy = zombies > 50 || core > 160;
    const bool extreme = zombies > 120 || core > 300 || (reduced && busy);
    for (Projectile* projectile : board.mProjectiles)
        if (projectile->mVisible && !projectile->mDead)
        {
            const auto first = list.items.size();
            CaptureProjectile(list, *projectile, busy || reduced);
            tag(first, 5, board.mProjectiles.DataArrayGetID(projectile), P::High, false, projectile->IsSporeWave());
        }
    CaptureRockChips(list, board);
    for (const auto& wave : board.mPeaShockwaves)
    {
        const int radius = wave.DrawRadius(board.mMainCounter);
        if (radius == 0)
            continue;
        Drawable item;
        item.kind = Kind::PeaShockwave;
        item.order = Board::MakeRenderOrder(RENDER_LAYER_GROUND, 0, 4);
        item.x = static_cast<float>(wave.x);
        item.y = static_cast<float>(wave.y);
        item.cel = static_cast<uint8_t>(radius);
        item.tint = wave.DrawColor(board.mMainCounter);
        list.Add(std::move(item));
    }
    const auto trailStart = list.items.size();
    int peaTrailSprites = extreme ? 64 : (busy || reduced) ? 120 : 240;
    for (Projectile* projectile : board.mProjectiles)
    {
        if (peaTrailSprites <= 0)
            break;
        if (!projectile->mVisible || projectile->mDead || !projectile->mGroundPea || projectile->IsIceLance())
            continue;
        const bool giant = projectile->IsBarragePea();
        Color tint = projectile->GroundPeaColor();
        for (int index = projectile->GroundPeaTrailCount() - 1; index >= 0 && peaTrailSprites > 0; --index)
        {
            const auto [x, y] = projectile->GroundPeaTrailPosition(index);
            tint.mAlpha = (giant ? 174 : 106) - index * 27;
            list.AddSprite(projectile->mRenderOrder - 1, Sprite::Pea, x, y, projectile->GroundPeaTrailScale(index), 0, 0, tint);
            --peaTrailSprites;
        }
        if (giant && projectile->mProjectileType != PROJECTILE_PRIMAL_PEA &&
            projectile->mProjectileType != PROJECTILE_FIREBALL && peaTrailSprites > 0)
        {
            list.AddSprite(projectile->mRenderOrder + 1, Sprite::Pea, projectile->mPosX, projectile->mPosY,
                0.56f, 0, 0, Color(255, 255, 255, 180));
            --peaTrailSprites;
        }
    }
    for (auto i = trailStart; i < list.items.size(); ++i) list.items[i].priority = P::Low;
    for (GridItem* item : board.mGridItems)
        if (!item->mDead)
        {
            const auto first = list.items.size();
            CaptureGridItem(list, *item);
            tag(first, 8, board.mGridItems.DataArrayGetID(item), P::Critical);
        }
    for (const auto& field : board.mPotatoScorchFields)
    {
        const Point position = board.PotatoScorchDrawPosition(field);
        list.AddSprite(Board::MakeRenderOrder(RENDER_LAYER_GROUND, field.mRow, 0), Sprite::FadingCrater,
            static_cast<float>(position.mX), static_cast<float>(position.mY), 1, 0, 0, PotatoScorchField::Tint);
    }
    for (const auto& impact : board.mThrowLandingVisuals)
    {
        const uint32_t age = board.mEffectCounter - impact.tick;
        if (age >= Board::ThrowLandingVisualTicks)
            continue;
        const int alpha = 240 - static_cast<int>(age * 240 / Board::ThrowLandingVisualTicks);
        list.AddSprite(RENDER_LAYER_PARTICLE, Sprite::LandingDust, impact.x - 0.55f * age, impact.y,
            0.35f + 0.012f * age, 0, 0, Color(220, 206, 176, alpha));
    }
    for (const auto& blast : board.mSoulBlastVisuals)
    {
        const unsigned age = board.mEffectCounter - blast.tick;
        if (age >= Board::SoulBlastVisualTicks)
            continue;
        const float scale = 0.8f + age * 0.025f;
        const int alpha = 235 - static_cast<int>(age * 235 / Board::SoulBlastVisualTicks);
        list.AddSprite(RENDER_LAYER_PARTICLE, Sprite::Puff, blast.x - 18.0f, blast.y - 18.0f,
            scale, 0.0f, 0, Color(192, 108, 255, alpha));
    }
    for (const Reanimation* animation : board.mApp->mEffectSystem->mReanimationHolder->mReanimations)
    {
        if (!animation->mIsAttachment && animation->mRenderOrder >= RENDER_LAYER_GROUND && animation->mRenderOrder < RENDER_LAYER_FOG)
            list.AddAnimation(animation, animation->mRenderOrder, 0, 0);
    }
    for (auto& meter : list.meters)
    {
        meter.priority = P::Medium;
        list.Add(std::move(meter));
    }
    raw.sampleBudget = extreme ? 96 : (busy || reduced) ? 160 : 320;
    CaptureBattleParticles(list, raw.sampleBudget, &raw.samples);
    raw.items.swap(list.items);
    raw.meters.swap(list.meters);
    PlantStatusView::CaptureInto(board, raw.plants);
    auto& seedSlots = raw.seeds;
    seedSlots.Clear();
    const int slotCount = board.mSeedBank ? std::clamp(board.mSeedBank->mNumPackets, 0, SEEDBANK_MAX) : 0;
    for (int i = 0; i < slotCount; ++i)
    {
        const SeedPacket& packet = board.mSeedBank->mSeedPackets[i];
        const bool validPacket = IsPlantSeed(packet.mPacketType);
        const bool validImitater = IsPlantSeed(packet.mImitaterType);
        float percentDark = 0.0f;
        const bool magazine = packet.MagazineCapacity() == 2;
        const bool magazineHeld = magazine && board.mCursorObject->mCursorType == CursorType::CURSOR_TYPE_PLANT_FROM_BANK &&
            board.mCursorObject->mSeedBankIndex == i;
        if (magazine ? packet.mCharges == 0 : !packet.mActive)
        {
            percentDark = packet.mRefreshTime == 0 ? 1.0f :
                static_cast<float>(packet.mRefreshTime - packet.mRefreshCounter) / static_cast<float>(packet.mRefreshTime);
        }
        uint8_t grayness = 255;
        uint16_t cost = 0;
        if (validPacket)
        {
            cost = static_cast<uint16_t>(std::clamp(packet.PlantingCost(), 0, 9999));
            if (board.mApp->mEasyPlantingCheat)
                percentDark = 0.0f;
            else if (!board.CanTakeSunMoney(cost) || percentDark > 1.0f || !packet.PlantingRequirementsMet())
                grayness = 128;
        }
        seedSlots.Byte(validPacket && !magazineHeld ? static_cast<unsigned>(packet.mPacketType) : EmptySeedByte);
        seedSlots.Byte(validImitater && !magazineHeld ? static_cast<unsigned>(packet.mImitaterType) : EmptySeedByte);
        seedSlots.Byte(static_cast<unsigned>(std::clamp<long>(std::lround(percentDark * 255.0f), 0L, 255L)));
        seedSlots.Byte(grayness);
        seedSlots.Word(cost);
        const bool slotMachine = validPacket && packet.GetRelaySlotMachineBonus().slotCount > 0;
        seedSlots.Byte((board.ChosenSlotBonusPercent(i) > 0 ? 1 : 0) |
            (slotMachine ? 2 : 0) | (slotMachine && packet.mSlotMachineJackpot ? 4 : 0) |
            (i == board.BonusSlotIndex() ? 8 : 0));
        seedSlots.Byte(packet.mSlotMachinePreviousSeed == SEED_NONE ? EmptySeedByte : packet.mSlotMachinePreviousSeed);
        seedSlots.Byte(packet.mSlotMachinePreviousImitater == SEED_NONE ? EmptySeedByte : packet.mSlotMachinePreviousImitater);
        seedSlots.Byte(packet.RelaySlotMachineFlipOffset());
        seedSlots.Word(board.mMainCounter);
        seedSlots.Byte(magazine ? packet.mCharges + 1 : 0);
        seedSlots.Byte(magazine ? packet.MagazineProgress() : 0);
        seedSlots.Byte(magazine ? packet.mMagazineSlideTicks : 0);
        seedSlots.Byte(magazine ? packet.mMagazineBurstTicks : 0);
        seedSlots.Word(std::min(packet.CooldownTenths(), 65535));
    }
    raw.slots = slotCount;
    const auto& held = board.mApp->GetRelayPerks().HeldPerks();
    raw.held.assign(held.begin(), held.end());
    raw.audio.assign(audio.begin(), audio.end());
    raw.environment.Clear();
    raw.arcs = WriteEnvironment(raw.environment, board);
    raw.background = std::clamp<int>(board.mBackground, BACKGROUND_1_DAY, BACKGROUND_6_BOSS);
    raw.pool = board.HasWaterTerrain() ? board.mApp->mPoolEffect->mPoolCounter : 0;
    raw.sun = std::clamp(board.mSunMoney, 0, 9999);
    raw.ticks = board.RelaySupplyTicks();
    raw.supply = raw.ticks ? board.mRelaySupplySun : 0;
    raw.waves = std::clamp(board.mNumWaves, 0, MAX_ZOMBIE_WAVES);
    raw.wave = std::clamp(board.mCurrentWave, 0, raw.waves);
    raw.progress = std::clamp(board.mProgressMeterWidth, 0, PROGRESS_METER_COUNTER);
}

void EncodeRaw(RawSpectatorCapture& raw, uint32_t seq, std::string& wire, FrameStats& stats)
{
    using namespace RelayCoopFrame;
    // Worker-local contiguous arenas. No per-record strings or live Board references.
    thread_local WireWriter writer, records;
    thread_local std::vector<BudgetCandidate> candidates;
    thread_local std::vector<size_t> offsets;
    auto& bytes = writer.bytes;
    bytes.clear();
    records.bytes.clear();
    candidates.clear();
    offsets.clear();
    wire.clear();
    writer.Byte(Version);
    writer.Byte(unsigned(BuildCommit.size()));
    writer.Append(BuildCommit);
    writer.Byte(raw.background);
    writer.Dword(raw.pool);
    writer.Word(raw.sun);
    writer.Word(raw.supply);
    writer.Byte(raw.ticks);
    writer.Byte(raw.slots);
    writer.Byte(raw.wave);
    writer.Byte(raw.waves);
    writer.Byte(raw.progress);
    const size_t countOffset = bytes.size();
    writer.Word(0);
    writer.Byte(unsigned(raw.plants.size()));
    writer.Word(unsigned(raw.held.size()));
    writer.Byte(unsigned(raw.audio.size()));
    writer.Dword(seq);
    writer.Dword(raw.stamp);
    auto layout = raw.arcs;
    layout.offset += bytes.size();
    raw.environment.Emit(writer);
    for (const auto& cue : raw.audio) { writer.Dword(cue.sequence); writer.Byte(cue.code); }
    raw.seeds.Emit(writer);
    const auto definitions = GetRelayPerkDefinitions();
    for (const auto& perk : raw.held)
    {
        writer.Word(unsigned(perk.definition - definitions.data()));
        writer.Byte(unsigned(perk.quality) | (perk.fromTransmutation ? 128 : 0));
        writer.Word(std::clamp(perk.level, 1, 65535));
    }
    for (const auto& plant : raw.plants) WritePlantStatus(writer, plant);
    writer.Byte(unsigned(raw.cells.size()));
    for (const auto& cell : raw.cells)
    {
        writer.Byte(cell.cell);
        writer.Dword(cell.armor);
        writer.Byte(cell.count);
        for (int i = 0; i < cell.count; ++i)
        {
            const auto& elem = cell.elements[i];
            writer.Byte(unsigned(elem.type));
            writer.Byte(std::clamp(elem.percent, 0, 100));
            writer.Word(std::clamp(elem.activeTicks, 0, 65535));
        }
    }
    // Rank on the worker, restoring original order for equal drawing depths.
    thread_local std::vector<size_t> indices;
    indices.resize(raw.samples.size());
    for (size_t i = 0; i < indices.size(); ++i) indices[i] = i;
    if (indices.size() > raw.sampleBudget)
    {
        std::stable_sort(indices.begin(), indices.end(), [&](size_t a, size_t b) {
            return raw.samples[a].rank < raw.samples[b].rank;
        });
        indices.resize(raw.sampleBudget);
        std::ranges::sort(indices);
    }
    for (const auto index : indices)
    {
        auto& particle = raw.samples[index].item;
        particle.priority = Priority::Low;
        raw.items.push_back(std::move(particle));
    }
    size_t critical = bytes.size();
    for (size_t i = 0; i < raw.items.size(); ++i)
    {
        auto& item = raw.items[i];
        offsets.push_back(records.bytes.size());
        records.Byte(item.entityFlags);
        if (item.entityFlags & 1) records.Dword(item.entityId);
        WriteDrawable(records, item, true);
        const size_t length = records.bytes.size() - offsets.back();
        candidates.push_back({i, item.priority, length});
        if (item.priority == Priority::Critical) critical += length;
    }
    if (critical > EncodeBudget)
    {
        const auto removed = SpectatorMath::TrimArcs(bytes, layout, critical - EncodeBudget);
        stats.dropped += removed / 13;
        stats.droppedBytes += removed;
    }
    if (bytes.size() > EncodeBudget) return;
    auto budget = PackPriorityBudget(candidates, EncodeBudget - bytes.size(), MaxDrawables);
    auto& accepted = budget.acceptedIndices;
    stats.dropped += candidates.size() - accepted.size();
    stats.droppedBytes += records.bytes.size() - budget.usedBytes;
    std::stable_sort(accepted.begin(), accepted.end(), [&](size_t a, size_t b) {
        return raw.items[a].order < raw.items[b].order;
    });
    bytes[countOffset] = uint8_t(accepted.size());
    bytes[countOffset+1] = uint8_t(accepted.size() >> 8);
    bytes.reserve(bytes.size() + budget.usedBytes);
    for (auto i : accepted)
    {
        const auto first = records.bytes.begin() + offsets[i];
        bytes.insert(bytes.end(), first, first + candidates[i].byteSize);
    }
    stats.rawBytes = bytes.size();
    wire.resize(bytes.size());
    wire[0] = char(CompressedVersion);
    wire[1] = Codec;
    wire[2] = char(bytes.size());
    wire[3] = char(bytes.size() >> 8);
    uLongf n = static_cast<uLongf>(bytes.size() - 5);
    if (compress2(reinterpret_cast<Bytef*>(wire.data()+4), &n, bytes.data(),
        static_cast<uLong>(bytes.size()), Z_BEST_SPEED) == Z_OK)
        wire.resize(4+n);
    else
        wire.assign(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    stats.wireBytes = wire.size();
}

DecodeResult Decode(std::string_view payload, Snapshot& snapshot, std::shared_ptr<Frame>& frame)
{
    if (payload.empty() || payload.size() > EncodeBudget)
        return DecodeResult::Invalid;
    const auto version = static_cast<uint8_t>(payload.front()) & VersionMask;
    if (version == 0)
        return DecodeResult::Invalid;
    if (version != Version)
        return DecodeResult::VersionMismatch;
    thread_local std::string uncompressed;
    if (static_cast<uint8_t>(payload.front()) == CompressedVersion)
    {
        Reader envelope{payload};
        envelope.Byte();
        if (envelope.Byte() != Codec) return DecodeResult::Invalid;
        const auto expected = envelope.Word();
        if (!envelope.valid || expected < HeaderBytes || expected > EncodeBudget || envelope.remaining.empty())
            return DecodeResult::Invalid;
        uncompressed.resize(expected);
        uLongf size = expected;
        if (uncompress(reinterpret_cast<Bytef*>(uncompressed.data()), &size,
            reinterpret_cast<const Bytef*>(envelope.remaining.data()), static_cast<uLong>(envelope.remaining.size())) != Z_OK || size != expected)
            return DecodeResult::Invalid;
        payload = uncompressed;
    }
    Reader reader{payload};
    if (reader.Byte() != Version)
        return DecodeResult::Invalid;
    const auto commitSize = reader.Byte();
    if (!commitSize || commitSize > reader.remaining.size())
        return DecodeResult::Invalid;
    if (BuildCommit == "unknown" || reader.remaining.substr(0, commitSize) != BuildCommit)
        return DecodeResult::VersionMismatch;
    reader.remaining.remove_prefix(commitSize);
    const auto background = reader.Byte();
    const uint32_t poolCounterLow = reader.Word();
    const uint32_t poolCounter = poolCounterLow | (static_cast<uint32_t>(reader.Word()) << 16);
    const int sunMoney = reader.Word();
    const int supplySun = reader.Word();
    const int supplyTicks = reader.Byte();
    const unsigned slotCount = reader.Byte();
    const int wave = reader.Byte();
    const int waveCount = reader.Byte();
    const int waveProgress = reader.Byte();
    const size_t count = reader.Word();
    const unsigned statusCount = reader.Byte();
    const unsigned perkCount = reader.Word();
    const unsigned audioCount = reader.Byte();
    const auto dword = [&]() {
        const uint32_t low = reader.Word();
        return low | (uint32_t(reader.Word()) << 16);
    };
    snapshot.seq = dword();
    snapshot.captureMs = dword();
    snapshot.scene = background;
    if (!snapshot.seq) return DecodeResult::Invalid;
    Environment environment;
    if (!ReadEnvironment(reader, environment))
        return DecodeResult::Invalid;
    const auto definitions = GetRelayPerkDefinitions();
    const size_t fixedTail = static_cast<size_t>(slotCount) * 18 + (static_cast<size_t>(perkCount) + audioCount) * 5;
    // Six bytes of position and identity, followed by at least five bytes of data.
    if (!reader.valid || background > BACKGROUND_6_BOSS || sunMoney > 9999 || supplySun > 9990 || supplyTicks > 100 || slotCount > SEEDBANK_MAX ||
        waveCount > MAX_ZOMBIE_WAVES || wave > waveCount || waveProgress > PROGRESS_METER_COUNTER ||
        count > MaxDrawables || statusCount > PlantStatusView::MaxPlants || perkCount > definitions.size() * 3 ||
        audioCount > MaxAudioCues || fixedTail > reader.remaining.size() ||
        count > (reader.remaining.size() - fixedTail) / 11)
        return DecodeResult::Invalid;
    if (!frame) frame = std::make_shared<Frame>();
    frame->audio.clear();
    frame->heldPerks.clear();
    frame->seedSlots.clear();
    frame->cells.clear();
    frame->background = static_cast<BackgroundType>(background);
    frame->poolCounter = poolCounter;
    frame->environment = std::move(environment);
    frame->sunMoney = sunMoney;
    frame->supplySun = supplySun;
    frame->supplyTicks = supplyTicks;
    frame->wave = wave;
    frame->waveCount = waveCount;
    frame->waveProgress = waveProgress;
    for (unsigned i = 0; i < audioCount; ++i)
    {
        const uint32_t low = reader.Word();
        const uint32_t sequence = low | (static_cast<uint32_t>(reader.Word()) << 16);
        const AudioCue cue{sequence, reader.Byte()};
        if (!sequence || (!frame->audio.empty() && sequence <= frame->audio.back().sequence) || !AudioSample(cue))
            return DecodeResult::Invalid;
        frame->audio.push_back(cue);
    }
    frame->seedSlots.reserve(slotCount);
    bool hasMagazine = false;
    for (unsigned index = 0; index < slotCount; ++index)
    {
        const uint8_t packetByte = reader.Byte();
        const uint8_t imitaterByte = reader.Byte();
        const uint8_t percentDark = reader.Byte();
        const uint8_t grayness = reader.Byte();
        const uint16_t cost = reader.Word();
        const uint8_t effects = reader.Byte();
        const uint8_t previous = reader.Byte();
        const uint8_t previousImitater = reader.Byte();
        const uint8_t flipOffset = reader.Byte();
        const uint16_t effectTick = reader.Word();
        const uint8_t magazine = reader.Byte();
        const uint8_t magazineProgress = reader.Byte();
        const uint8_t magazineSlide = reader.Byte();
        const uint8_t magazineBurst = reader.Byte();
        const uint16_t cooldownTenths = reader.Word();
        if (magazine > 3 || magazineProgress > 100 || magazineSlide > 15 || magazineBurst > 20 ||
            (magazine && hasMagazine))
            return DecodeResult::Invalid;
        hasMagazine |= magazine != 0;
        if ((packetByte != EmptySeedByte && !IsPlantSeed(packetByte)) ||
            (imitaterByte != EmptySeedByte && !IsPlantSeed(imitaterByte)) || cost > 9999 || effects > 15 || ((effects & 4) && (!(effects & 2) || cost != 0)) ||
            (previous != EmptySeedByte && !IsPlantSeed(previous)) ||
            (previousImitater != EmptySeedByte && !IsPlantSeed(previousImitater)) ||
            flipOffset > SEED_PACKET_HEIGHT || (flipOffset && previous == EmptySeedByte))
            return DecodeResult::Invalid;
        frame->seedSlots.push_back({
            packetByte == EmptySeedByte ? SEED_NONE : static_cast<SeedType>(packetByte),
            imitaterByte == EmptySeedByte ? SEED_NONE : static_cast<SeedType>(imitaterByte),
            percentDark, grayness, cost, effects, previous, previousImitater, flipOffset, effectTick, magazine, magazineProgress, magazineSlide, magazineBurst, cooldownTenths
        });
    }
    frame->heldPerks.reserve(perkCount);
    for (unsigned index = 0; index < perkCount; ++index)
    {
        const auto definition = reader.Word();
        const auto encoded = reader.Byte();
        const auto quality = static_cast<RelayPerkQuality>(encoded & 0x7f);
        const auto level = reader.Word();
        if (definition >= definitions.size() || quality < RelayPerkQuality::Silver ||
            quality > RelayPerkQuality::Prismatic || level == 0)
            return DecodeResult::Invalid;
        frame->heldPerks.push_back({&definitions[definition], quality, level, (encoded & 0x80) != 0});
    }
    frame->plantStatuses.resize(statusCount);
    std::array<uint32_t, PlantStatusView::MaxPlants> ids{};
    std::array<bool, PlantStatusView::MaxPlants> statusSlots{};
    for (unsigned index = 0; index < statusCount; ++index)
    {
        auto& plant = frame->plantStatuses[index];
        plant.effects.clear();
        if (!ReadPlantStatus(reader, plant))
            return DecodeResult::Invalid;
        const auto slot = (plant.row * MAX_GRID_SIZE_X + plant.column) * 3 + static_cast<unsigned>(plant.layer);
        if (statusSlots[slot]) return DecodeResult::Invalid;
        statusSlots[slot] = true;
        ids[index] = plant.id;
    }
    const auto end = ids.begin() + statusCount;
    std::sort(ids.begin(), end);
    if (std::adjacent_find(ids.begin(), end) != end) return DecodeResult::Invalid;
    const auto cells = reader.Byte();
    if (cells > 55) return DecodeResult::Invalid;
    for (unsigned i = 0; i < cells; ++i)
    {
        CellStatus cell;
        cell.cell = reader.Byte();
        cell.armor = int(dword());
        cell.count = reader.Byte();
        if (cell.count > 2 || cell.armor < 0 ||
            (cell.cell != 255 && ((cell.cell & 15) >= 9 || (cell.cell >> 4) >= 6))) return DecodeResult::Invalid;
        for (int n = 0; n < cell.count; ++n)
        {
            const auto type = reader.Byte();
            const auto percent = reader.Byte();
            if (!type || type > unsigned(ElementType::Shock) || percent > 100) return DecodeResult::Invalid;
            cell.elements[n] = {ElementType(type), percent / 100.f, percent, reader.Word()};
        }
        frame->cells.push_back(cell);
    }
    frame->items.resize(count);
    for (auto& item : frame->items)
    {
        auto groups = std::move(item.groups);
        auto overrides = std::move(item.overrides);
        item = Drawable{};
        item.groups.swap(groups);
        item.overrides.swap(overrides);
        item.groups.clear();
        item.overrides.clear();
        item.entityFlags = reader.Byte();
        if (item.entityFlags & ~3u) return DecodeResult::Invalid;
        if (item.entityFlags & 1)
        {
            item.entityId = dword();
            if (!item.entityId) return DecodeResult::Invalid;
        }
        if (!ReadDrawable(reader, item, false, true)) return DecodeResult::Invalid;
        if (item.kind == Kind::Meter || item.kind == Kind::DualMeter)
        {
            const auto track = static_cast<Track>(item.tint.mRed);
            if (track != Track::Plant && track != Track::Carrier && track != Track::Pumpkin &&
                track != Track::Sun && track != Track::Elements) return DecodeResult::Invalid;
        }
    }
    if (!reader.valid || !reader.remaining.empty())
        return DecodeResult::Invalid;
    snapshot.frame = frame;
    return DecodeResult::Success;
}

std::span<const PlantStatusView::PlantEntry> PlantStatuses(const Snapshot& snapshot)
{
    if (!snapshot.frame)
        return {};
    return snapshot.frame->plantStatuses;
}

std::span<const RelayPerkState::HeldPerk> HeldPerks(const Snapshot& snapshot)
{
    if (!snapshot.frame)
        return {};
    return snapshot.frame->heldPerks;
}

namespace
{
struct RendererCache
{
    std::array<std::unique_ptr<Reanimation>, NUM_REANIMS> animations;
    Board::DriftwoodArt driftwoodArt;
    WidescreenBush::BushController widescreenBush;
    uint64_t lastBushTickMs = 0;

    Reanimation* Get(uint8_t type)
    {
        if (type >= gReanimatorDefCount || type >= animations.size())
            return nullptr;
        auto& anim = animations[type];
        if (!anim)
        {
            anim = std::make_unique<Reanimation>();
            anim->ReanimationInitializeType(0, 0, static_cast<ReanimationType>(type));
        }
        return anim.get();
    }

    void Reset()
    {
        for (auto& anim : animations)
            anim.reset();
        driftwoodArt = {};
        widescreenBush.Reset();
        lastBushTickMs = 0;
    }
};

RendererCache gRendererCache;

void DrawRemoteWidescreenBush(
    LawnApp& app,
    Graphics& lawn,
    BackgroundType scene,
    bool fullPool,
    bool snowSkating,
    const std::vector<Drawable>& items,
    bool panoramic,
    bool hideBush)
{
    if (!panoramic || !app.mClientSettings.mEnableWidescreenBush)
        return;
    const WidescreenBush::BushContext ctx{ scene, GameMode::GAMEMODE_ADVENTURE, fullPool, snowSkating };
    if (!WidescreenBush::GetWidescreenBushProfile(ctx).IsEnabled())
        return;

    auto& bush = gRendererCache.widescreenBush;
    bush.Configure(ctx);

    const uint64_t nowMs = SDL_GetTicks();
    float dt = 0.016f;
    if (gRendererCache.lastBushTickMs != 0 && nowMs >= gRendererCache.lastBushTickMs)
        dt = std::clamp(static_cast<float>(nowMs - gRendererCache.lastBushTickMs) / 1000.0f, 0.0f, 0.05f);
    gRendererCache.lastBushTickMs = nowMs;

    bush.UpdateVisibility(dt, hideBush);
    bush.UpdateTimers(dt);
    if (hideBush)
        return;

    for (const auto& item : items)
    {
        if ((item.entityId & 0xF0000000u) != 0x20000000u)
            continue;
        if (item.x < 775.0f || item.x > 825.0f)
            continue;
        const bool pool = WidescreenBush::BushController::IsPoolTheme(scene) || fullPool;
        const float rowH = pool ? 85.0f : 100.0f;
        const int maxRow = pool ? 5 : 4;
        const int row = std::clamp(static_cast<int>((item.y - static_cast<float>(LAWN_YMIN)) / rowH), 0, maxRow);
        if (!bush.IsRowActive(row))
            continue;
        if (bush.mTriggeredZombies.insert(item.entityId).second)
        {
            bool playSound = false;
            bush.TriggerRustle(row, playSound);
            if (playSound)
                app.PlayFoley(FoleyType::FOLEY_GRASSSTEP);
        }
    }
    if (bush.mTriggeredZombies.size() > 128)
        bush.mTriggeredZombies.clear();

    const float viewportRightX = static_cast<float>(lawn.mClipRect.mX + lawn.mClipRect.mWidth) - lawn.mTransX;
    bush.Draw(app, &lawn, viewportRightX);
}

void DrawRemoteHudHover(
    LawnApp& app,
    Graphics& lawn,
    const Environment& environment,
    const std::vector<Drawable>& items,
    bool hideHover)
{
    if (hideHover || !app.mClientSettings.mShowElementAndTooltip || !app.mWidgetManager ||
        !app.mWidgetManager->mMouseIn || app.HasVisibleDialog())
        return;

    const Point mouse(app.mWidgetManager->mLastMouseX, app.mWidgetManager->mLastMouseY);
    const bool accelerated = app.Is3DAccelerated();
    const auto occluded = [&](float x, float y) {
        return LawnEnvironment::IsPointInFog(environment.fog, environment.fogGrid, accelerated, x, y) ||
            LawnEnvironment::IsPointInLightningDarkness(x, y, environment.darkAlpha, environment.lights);
    };

    BattleHud::HoverTooltipState tip;
    for (const auto& item : items)
    {
        if (item.kind != Kind::HudHover || item.hoverRows.empty())
            continue;
        const bool isPlant = (item.cel & 1) != 0;
        const Rect hudHitRect(item.hoverFrameRect.mX, item.hoverTopSlotY,
            item.hoverFrameRect.mWidth,
            std::max(1, (item.hoverFrameRect.mY + item.hoverFrameRect.mHeight) - item.hoverTopSlotY));
        if (!item.hoverHitRect.Contains(mouse.mX, mouse.mY) && !hudHitRect.Contains(mouse.mX, mouse.mY))
            continue;
        if (occluded(static_cast<float>(item.hoverHitRect.mX + item.hoverHitRect.mWidth / 2),
            static_cast<float>(item.hoverHitRect.mY + item.hoverHitRect.mHeight / 2)))
            continue;
        tip.Clear();
        tip.active = true;
        tip.isPlantCell = isPlant;
        tip.anchorCenterX = item.hoverFrameRect.mX + item.hoverFrameRect.mWidth / 2;
        tip.topSlotY = item.hoverTopSlotY;
        tip.mainFrameBottomY = item.hoverFrameRect.mY + item.hoverFrameRect.mHeight;
        tip.highlightFrame = item.hoverFrameRect;
        tip.highlightRadius = 1;
        tip.rows = item.hoverRows;
    }

    if (!tip.active)
        return;
    BattleHud::DrawBeveledOutline(&lawn,
        tip.highlightFrame.mX, tip.highlightFrame.mY,
        tip.highlightFrame.mWidth, tip.highlightFrame.mHeight,
        tip.highlightRadius, BattleHud::COLOR_HOVER_HIGHLIGHT);
    BattleHud::DrawHoverTooltip(&lawn, tip, BOARD_WIDTH, BOARD_HEIGHT);
}
}

// Detached one-shot systems use the ordinary battle particle capture path.
static void AshPuff(Plant& plant, int elapsed)
{
    const float x = plant.mX + plant.mWidth * 0.5f;
    const float y = plant.mY + 40.0f - elapsed * 0.7f;
    auto burst = [&](ParticleEffect effect, float scale, Color color) {
        if (auto* p = plant.mApp->AddPvzpParticle(x, y, plant.mRenderOrder + 1, effect))
        {
            p->OverrideScale(nullptr, scale);
            p->OverrideColor(nullptr, color);
        }
    };
    if (!elapsed)
        burst(PARTICLE_FIREBALL_DEATH, 0.32f, Color::White);
    else
        burst(PARTICLE_PUFF_SPLAT, 0.24f, Color(255, 58, 12, 195));
    burst(PARTICLE_MOWER_CLOUD, elapsed ? 0.38f : 0.65f, Color(32, 25, 24, 175));
}

uint8_t OverrideImageId(const Sexy::Image* image)
{
    if (image)
        for (size_t i = 0; i < std::size(OverrideImages); ++i)
            if (*OverrideImages[i] == image) return static_cast<uint8_t>(i + 1);
    return 0;
}

Sexy::Image* ResolveOverrideImage(uint8_t id)
{
    return id && id <= std::size(OverrideImages) ? *OverrideImages[id - 1] : nullptr;
}

void FreezeBurnAsh(Plant& plant)
{
    Board& board = *plant.mBoard;
    CaptureList list{board, {}, {}};
    CapturePlant(list, plant);
    const float slide = board.SnowSlideOffset(&plant);
    const float offset = slide + PlantDrawHeightOffset(&board, &plant, plant.mSeedType, plant.mPlantCol, plant.mRow);
    BurnAshLayer* layer = nullptr;
    for (auto& item : list.items)
    {
        if (item.kind != Kind::Animation && item.kind != Kind::PlantCel) continue;
        if (!layer || layer->mRenderOrder != item.order)
        {
            auto next = std::make_shared<BurnAshLayer>();
            next->mApp = plant.mApp;
            next->mBoard = &board;
            next->mDead = true;
            next->mSeedType = plant.mSeedType;
            next->mImitaterType = plant.mImitaterType;
            next->mPlantCol = plant.mPlantCol;
            next->mRow = plant.mRow;
            next->mRenderOrder = item.order;
            next->mBurnAshTimer = plant.mBurnAshTimer;
            next->mX = plant.mX;
            next->mY = plant.mY + static_cast<int>(std::lround(offset));
            next->mWidth = plant.mWidth;
            next->foot = plant.mY + offset + 75.0f;
            next->emit = !layer;
            layer = next.get();
            board.mBurnAshLayers.push_back(std::move(next));
        }
        item.y += slide;
        item.entityId = 0;
        layer->frozen.push_back(std::move(item));
    }
    AshPuff(layer ? *layer : plant, 0);
}

void AdvanceBurnAsh(Board& board)
{
    std::erase_if(board.mBurnAshLayers, [](const auto& plant) {
        auto& layer = static_cast<BurnAshLayer&>(*plant);
        const int elapsed = Plant::BurnAshDuration - --layer.mBurnAshTimer;
        if (layer.emit && (elapsed == 10 || elapsed == 22 || elapsed == 31))
            AshPuff(layer, elapsed);
        return !layer.IsBurningToAsh();
    });
}

void ClearBurnAshSlot(Board& board, const Plant& replacement)
{
    auto slot = [](const Plant& p) {
        const auto seed = p.mSeedType == SEED_IMITATER ? p.mImitaterType : p.mSeedType;
        if (seed == SEED_LILYPAD || seed == SEED_FLOWERPOT) return 1;
        if (seed == SEED_PUMPKINSHELL) return 2;
        return Plant::IsFlying(seed) ? 3 : 0;
    };
    std::erase_if(board.mBurnAshLayers, [&](const auto& p) {
        return p->mRow == replacement.mRow && slot(*p) == slot(replacement) &&
            (p->OccupiesColumn(replacement.mPlantCol) || replacement.OccupiesColumn(p->mPlantCol));
    });
}

void DrawBurnAsh(Graphics* graphics, const Plant& plant)
{
    const auto& layer = static_cast<const BurnAshLayer&>(plant);
    for (const auto& frozen : layer.frozen)
    {
        const auto item = AshPose(layer, frozen);
        Graphics g(*graphics);
        if (item.kind == Kind::PlantCel)
            DrawPlantCel(g, item, item);
        else if (auto* animation = gRendererCache.Get(item.type))
            DrawAnimation(*layer.mApp, &g, item, *animation, item);
    }
}

void Draw(Board& board, Graphics* graphics, const Snapshot& snapshot)
{
    Draw(*board.mApp, graphics, snapshot, &board);
}

int BossElements(const Snapshot& snapshot, BattleHud::ElementReadout* out)
{
    for (const auto& cell : snapshot.frame->cells)
        if (cell.cell == 255)
        {
            std::copy_n(cell.elements.begin(), cell.count, out);
            return cell.count;
        }
    return 0;
}

static void DrawPlantHover(LawnApp& app, Graphics& lawn, const Frame& frame, bool pool, bool roof)
{
    if (!app.mClientSettings.mShowElementAndTooltip || !app.mWidgetManager ||
        !app.mWidgetManager->mMouseIn || app.HasVisibleDialog()) return;
    const int x = app.mWidgetManager->mLastMouseX, y = app.mWidgetManager->mLastMouseY;
    if (!LawnEnvironment::IsLawnColumn(x)) return;
    const int col = (x-LAWN_XMIN)/LAWN_TILE_WIDTH;
    const int top = LawnEnvironment::GridHitTopY(col, roof);
    if (y < top || y >= top + (pool ? 6 : 5)*LawnEnvironment::GridRowHeight(pool, roof)) return;
    const int row = LawnEnvironment::GridRowAt(y, col, pool, roof);
    using namespace BattleHud;
    using Layer = PlantStatusView::Layer;
    const PlantStatusView::PlantEntry *main = nullptr, *pumpkin = nullptr, *carrier = nullptr;
    for (const auto& entry : frame.plantStatuses)
        if (entry.row == row && entry.column == col)
        {
            if (entry.layer == Layer::Main) main = &entry;
            else if (entry.layer == Layer::Pumpkin) pumpkin = &entry;
            else carrier = &entry;
        }
    if (!main && !pumpkin && !carrier) return;
    const CellStatus* status = nullptr;
    for (const auto& cell : frame.cells)
        if (cell.cell == (col | (row << 4))) status = &cell;
    HoverTooltipState tip;
    tip.active = tip.isPlantCell = true;
    tip.anchorCenterX = LAWN_XMIN + col*LAWN_TILE_WIDTH + LAWN_TILE_WIDTH/2;
    tip.topSlotY = LawnEnvironment::GridDrawY(col, row, pool, roof) - 7;
    tip.mainFrameBottomY = tip.topSlotY + 16;
    if (pumpkin || (status && status->armor))
        tip.rows.push_back({COLOR_PUMPKIN_ARMOR, std::to_string(pumpkin ? pumpkin->health : status->armor)});
    if (main) tip.rows.push_back({COLOR_PLANT_HP_HIGH, std::to_string(main->health)});
    if (carrier && (!main || carrier->health < carrier->maxHealth))
        tip.rows.push_back({COLOR_CARRIER_WARN, std::to_string(carrier->health)});
    if (status)
        for (int i = 0; i < status->count; ++i)
            tip.rows.push_back({ElementColor(status->elements[i].type), status->elements[i].PlantHoverText()});
    DrawHoverTooltip(&lawn, tip, BOARD_WIDTH, BOARD_HEIGHT);
}

bool IsRemoteExplorerLit(const Drawable& item)
{
    if (!ExtensionPlants::ExplorerAvailable())
        return false;
    Reanimation* anim = gRendererCache.Get(REANIM_EXPLORER);
    if (!anim || !anim->mDefinition)
        return false;
    const auto& definition = *anim->mDefinition;
    if (definition.mTracks.count != static_cast<int>(item.groups.size()))
        return false;
    if (anim->TrackExists("anim_head1"))
        return false;
    for (int i = 0; i < definition.mTracks.count; ++i)
    {
        const char* name = definition.mTracks.tracks[i].mName;
        if (name && std::string_view(name).starts_with("fx_flame_") &&
            item.groups[static_cast<size_t>(i)] != HiddenTrack)
            return true;
    }
    return false;
}

void CollectRemoteDrawableLight(
    BattleLightingFrame& lighting,
    const Drawable& item,
    DrawPose pose,
    float opacity,
    float sceneGlowScale,
    uint8_t minPriority)
{
    if (sceneGlowScale <= 0.0f || opacity <= 0.01f)
        return;

    const float tintAlpha = static_cast<float>(item.tint.mAlpha) / 255.0f;
    const float effOpacity = opacity * tintAlpha;
    const bool isLivePlant = (item.entityId & 0xF0000000u) == 0x10000000u;

    switch (item.kind)
    {
    case Kind::Animation:
    {
        switch (static_cast<ReanimationType>(item.type))
        {
        case REANIM_TORCHWOOD:
            if (isLivePlant)
            {
                lighting.Submit({
                    pose.x + 38.0f, pose.y + 34.0f, 115.0f, 255, 145, 45,
                    0.38f * sceneGlowScale * effOpacity, 5, BattleLightCategory::Torchwood
                });
            }
            break;
        case REANIM_PLANTERN:
            if (isLivePlant)
            {
                lighting.Submit({
                    pose.x + 40.0f, pose.y + 38.0f, 135.0f, 255, 220, 120,
                    0.26f * sceneGlowScale * effOpacity, 5, BattleLightCategory::Plantern
                });
            }
            break;
        case REANIM_BOSS_FIREBALL:
        case REANIM_BOSS_ICEBALL:
        {
            const bool isFire = item.type == REANIM_BOSS_FIREBALL;
            lighting.Submit({
                pose.x + 95.0f, pose.y + 135.0f, 130.0f,
                static_cast<uint8_t>(isFire ? 255 : 90),
                static_cast<uint8_t>(isFire ? 110 : 200),
                static_cast<uint8_t>(isFire ? 35 : 255),
                0.42f * sceneGlowScale * effOpacity, 5,
                isFire ? BattleLightCategory::BossFireball : BattleLightCategory::BossIceball
            });
            break;
        }
        case REANIM_EXPLORER:
            if (IsRemoteExplorerLit(item))
            {
                const float sx = std::abs(item.a) > 0.01f ? std::abs(item.a) : 1.0f;
                const float sy = std::abs(item.d) > 0.01f ? std::abs(item.d) : 1.0f;
                const float dir = item.a < 0.0f ? 36.0f : -36.0f;
                lighting.Submit({
                    pose.x + dir * sx, pose.y - 62.0f * sy, 100.0f, 255, 155, 50,
                    0.36f * sceneGlowScale * effOpacity, 4, BattleLightCategory::ExplorerTorch
                });
            }
            break;
        case REANIM_FIRE_PEA:
            if (2 >= minPriority)
            {
                const float sx = std::abs(item.a) > 0.01f ? std::abs(item.a) : 1.0f;
                const float cx = pose.x + Projectile::FirePeaPivotX * item.a;
                const float cy = pose.y + Projectile::FirePeaPivotY * item.d;
                const float radius = sx > 1.2f ? 82.0f : 68.0f;
                const bool blueFire = item.tint.mBlue > item.tint.mRed + 60;
                lighting.Submit({
                    cx, cy, radius,
                    static_cast<uint8_t>(blueFire ? 90 : 255),
                    static_cast<uint8_t>(blueFire ? 175 : 130),
                    static_cast<uint8_t>(blueFire ? 255 : 40),
                    0.30f * sceneGlowScale * effOpacity, 2, BattleLightCategory::FirePea
                });
            }
            break;
        case REANIM_LIGHTNING_REED:
            if (isLivePlant && 1 >= minPriority)
            {
                lighting.Submit({
                    pose.x + 40.0f, pose.y + 34.0f, 70.0f, 100, 215, 255,
                    0.20f * sceneGlowScale * effOpacity, 1, BattleLightCategory::LightningReed
                });
            }
            break;
        case REANIM_SNAPDRAGON:
            if (isLivePlant && 1 >= minPriority)
            {
                const bool burstGlow = item.additive.mAlpha > 0 && item.additive.mRed > 200;
                lighting.Submit({
                    pose.x + 42.0f, pose.y + 34.0f, burstGlow ? 110.0f : 68.0f, 255u, static_cast<uint8_t>(burstGlow ? 150u : 135u), 45u,
                    (burstGlow ? 0.32f : 0.18f) * sceneGlowScale * effOpacity, static_cast<uint8_t>(burstGlow ? 2u : 1u), BattleLightCategory::Torchwood
                });
            }
            break;
        case REANIM_SUNFLOWER:
        case REANIM_TWIN_SUNFLOWER:
        case REANIM_PRIMAL_SUNFLOWER:
        case REANIM_SUNSHROOM:
            if (isLivePlant && 1 >= minPriority)
            {
                float radius = 65.0f;
                if (item.type == REANIM_SUNSHROOM)
                {
                    radius = 45.0f;
                    if (Reanimation* anim = gRendererCache.Get(REANIM_SUNSHROOM); anim && anim->mDefinition)
                    {
                        int sleepStart = -1, sleepCount = 0;
                        if (anim->TrackExists("anim_sleep"))
                            anim->GetFramesForLayer("anim_sleep", sleepStart, sleepCount);
                        int bigSleepStart = -1, bigSleepCount = 0;
                        if (anim->TrackExists("anim_bigsleep"))
                            anim->GetFramesForLayer("anim_bigsleep", bigSleepStart, bigSleepCount);
                        if ((sleepStart >= 0 && item.frameStart == sleepStart) ||
                            (bigSleepStart >= 0 && item.frameStart == bigSleepStart))
                            return;
                        int bigStart = -1, bigCount = 0;
                        if (anim->TrackExists("anim_bigidle"))
                        {
                            anim->GetFramesForLayer("anim_bigidle", bigStart, bigCount);
                            if (bigStart >= 0 && item.frameStart == bigStart)
                                radius = 65.0f;
                        }
                    }
                }
                lighting.Submit({
                    pose.x + 38.0f, pose.y + 42.0f, radius, 255, 215, 95,
                    0.18f * sceneGlowScale * effOpacity, 1, BattleLightCategory::SunPlant
                });
            }
            break;
        default:
            break;
        }
        break;
    }
    case Kind::PlantCel:
    {
        if (!isLivePlant)
            break;
        switch (static_cast<SeedType>(item.type))
        {
        case SEED_TORCHWOOD:
            lighting.Submit({
                pose.x + 38.0f, pose.y + 34.0f, 115.0f, 255, 145, 45,
                0.38f * sceneGlowScale * effOpacity, 5, BattleLightCategory::Torchwood
            });
            break;
        case SEED_PLANTERN:
            lighting.Submit({
                pose.x + 40.0f, pose.y + 38.0f, 135.0f, 255, 220, 120,
                0.26f * sceneGlowScale * effOpacity, 5, BattleLightCategory::Plantern
            });
            break;
        case SEED_LIGHTNING_REED:
            if (1 >= minPriority)
            {
                lighting.Submit({
                    pose.x + 40.0f, pose.y + 34.0f, 70.0f, 100, 215, 255,
                    0.20f * sceneGlowScale * effOpacity, 1, BattleLightCategory::LightningReed
                });
            }
            break;
        case SEED_SNAPDRAGON:
            if (1 >= minPriority)
            {
                lighting.Submit({
                    pose.x + 42.0f, pose.y + 34.0f, 68.0f, 255, 135, 45,
                    0.18f * sceneGlowScale * effOpacity, 1, BattleLightCategory::Torchwood
                });
            }
            break;
        case SEED_SUNFLOWER:
        case SEED_TWINSUNFLOWER:
        case SEED_PRIMAL_SUNFLOWER:
        case SEED_SUNSHROOM:
            if (1 >= minPriority)
            {
                const float radius = item.type == SEED_SUNSHROOM ? 45.0f : 65.0f;
                lighting.Submit({
                    pose.x + 38.0f, pose.y + 42.0f, radius, 255, 215, 95,
                    0.18f * sceneGlowScale * effOpacity, 1, BattleLightCategory::SunPlant
                });
            }
            break;
        default:
            break;
        }
        break;
    }
    case Kind::Sprite:
    case Kind::ReflectedProjectile:
    {
        if (2 < minPriority)
            break;
        if (item.type == static_cast<uint8_t>(Sprite::SnowPea))
        {
            lighting.Submit({
                pose.x + 14.0f, pose.y + 14.0f, 62.0f, 100, 210, 255,
                0.24f * sceneGlowScale * opacity, 2, BattleLightCategory::IceProjectile
            });
        }
        else if (item.type == static_cast<uint8_t>(Sprite::WinterMelon))
        {
            lighting.Submit({
                pose.x + 22.0f, pose.y + 22.0f, 62.0f, 100, 210, 255,
                0.24f * sceneGlowScale * opacity, 2, BattleLightCategory::IceProjectile
            });
        }
        break;
    }
    case Kind::IceLance:
        if (2 >= minPriority)
        {
            lighting.Submit({
                pose.x + 24.0f, pose.y + 18.0f, 62.0f, 100, 210, 255,
                0.24f * sceneGlowScale * opacity, 2, BattleLightCategory::IceProjectile
            });
        }
        break;
    case Kind::PeaShockwave:
        if (3 >= minPriority)
        {
            const bool hasRgb = (item.tint.mRed | item.tint.mGreen | item.tint.mBlue) != 0;
            lighting.Submit({
                pose.x, pose.y, std::max(85.0f, static_cast<float>(item.cel)),
                static_cast<uint8_t>(hasRgb ? item.tint.mRed : 120),
                static_cast<uint8_t>(hasRgb ? item.tint.mGreen : 235),
                static_cast<uint8_t>(hasRgb ? item.tint.mBlue : 255),
                0.30f * sceneGlowScale * effOpacity, 3, BattleLightCategory::PeaShockwave
            });
        }
        break;
    default:
        break;
    }
}

void CollectRemoteLightningArcs(
    BattleLightingFrame& lighting,
    const BattleVisuals& battle,
    float sceneGlowScale,
    uint8_t minPriority)
{
    if (sceneGlowScale <= 0.0f || 4 < minPriority)
        return;
    for (const auto& arc : battle.arcs)
    {
        if (arc.timer <= 0 || arc.maxTimer <= 0)
            continue;
        const float fade = std::clamp(static_cast<float>(arc.timer) / static_cast<float>(arc.maxTimer), 0.0f, 1.0f);
        const bool skyRing = arc.color.mRed == 130 && arc.color.mGreen == 250 && arc.color.mBlue == 255 && arc.maxTimer == 18;
        if (skyRing)
        {
            lighting.Submit({
                arc.x1, arc.y1, 90.0f, 110, 225, 255,
                0.34f * sceneGlowScale * fade, 4, BattleLightCategory::LightningArc
            });
        }
        else
        {
            const float midX = 0.5f * (arc.x1 + arc.x2);
            const float midY = 0.5f * (arc.y1 + arc.y2);
            lighting.Submit({
                midX, midY, 90.0f, 110, 225, 255,
                0.34f * sceneGlowScale * fade, 4, BattleLightCategory::LightningArc
            });
            lighting.Submit({
                arc.x1, arc.y1, 78.0f, 110, 225, 255,
                0.26f * sceneGlowScale * fade, 4, BattleLightCategory::LightningArc
            });
            lighting.Submit({
                arc.x2, arc.y2, 78.0f, 110, 225, 255,
                0.26f * sceneGlowScale * fade, 4, BattleLightCategory::LightningArc
            });
        }
    }
}

uint32_t gObservedTimelineResetGen = 0;

void Draw(LawnApp& app, Graphics* graphics, const Snapshot& snapshot, Board* board)
{
    if (!snapshot.frame)
        return;
    const auto started = std::chrono::steady_clock::now();
    const auto& items = snapshot.frame->items;
    if (snapshot.previous && snapshot.cache)
        snapshot.cache->Match(1, snapshot.previousSeq, snapshot.seq, snapshot.previous->items, items,
            [](const Drawable& d) -> uint64_t {
                return d.entityId ? (uint64_t(d.entityId) << 16) | (uint64_t(d.kind) << 8) | d.type : 0;
            });
    size_t matched = 0, total = 0;
    Graphics lawn(*graphics);
    lawn.ClipRect(0, 0, BOARD_WIDTH, BOARD_HEIGHT);
    Graphics hud(lawn);
    auto* display = app.mGLInterface.get();
    const bool panoramic = display && display->HasPanoramicViewport() &&
        graphics->mDestImage == display->GetScreenImage();
    std::optional<GLInterface::ScopedScreenClip> worldClip;
    if (panoramic)
    {
        worldClip.emplace(*display, nullptr);
        lawn.mClipRect = display->GetLogicalViewport();
        lawn.mAllowWideScreenEffects = true;
    }
    lawn.SetLinearBlend(true);
    hud.SetLinearBlend(true);
    const auto scene = snapshot.frame->background;
    const MapTheme aTheme = (app.mRelay && app.mRelay->IsRoom() && app.mRelay->GetRoom().hasStage)
        ? MapThemeManager::FromUint8(app.mRelay->GetRoom().stage.mapTheme)
        : MapTheme::Classic;
    if (!MapThemeManager::DrawBackdrop(&lawn, scene, aTheme))
    {
        if (auto* background = LoadSceneBackground(scene))
            lawn.DrawImage(background, -BOARD_OFFSET, 0);
    }
    const auto& environment = snapshot.frame->environment;
    const auto& snow = environment.snow;
    const bool pool = scene == BACKGROUND_3_POOL || scene == BACKGROUND_4_FOG;
    const bool nightPool = scene == BACKGROUND_4_FOG;
    const bool darkScene = Weather::IsNightBackground(scene);
    const bool frozenPool = snow && snow->frozenPool;
    const bool lightning = environment.darkAlpha >= 0;
    const bool fog = environment.fog.left != 0;
    const bool weather = lightning || fog || snow;
    const bool fullyDark = environment.darkAlpha == LawnEnvironment::LightningDarkAlpha && environment.lights.empty();
    const bool hasZombiesWon = std::ranges::any_of(items, [](const Drawable& item) {
        return item.kind == Kind::Animation && item.type == REANIM_ZOMBIES_WON;
    });
    const bool isFinished = app.IsRelayRoomMatch() && app.mRelay->GetRoom().finish != RelayClient::FinishKind::None;
    const bool lightingActive = app.mClientSettings.IsLightingEnabled() && !fullyDark && !hasZombiesWon && !isFinished;
    const bool reduceEffects = app.mClientSettings.mReduceHighWaveEffects;
    const bool fullRequested = app.mClientSettings.mLightingMode == ClientSettings::LightingMode::Full;
    const bool useFullLightmap = lightingActive &&
        BattleLightingFrame::ShouldUseLightmap(fullRequested, reduceEffects, scene, lightning, fullyDark, false, 1.0f);
    const float sceneGlowScale = lightingActive
        ? BattleLightingFrame::SceneGlowScale(scene, lightning, fullyDark, false, 1.0f)
        : 0.0f;
    const uint8_t minLightPriority = BattleLightingFrame::MinPriorityForEffects(reduceEffects);
    const auto roomClimate = (app.mRelay && app.mRelay->IsRoom() && app.mRelay->GetRoom().hasStage)
        ? Weather::Decode(app.mRelay->GetRoom().stage.weather)
        : Weather::Kind::Clear;
    const bool heavySnow = roomClimate != Weather::Kind::LightSnow;
    if (pool && frozenPool)
        WeatherVfx::DrawFrozenPool(lawn, nightPool, environment.fullPool);
    else if (pool)
    {
        app.mPoolEffect->PoolEffectDraw(&lawn, nightPool, snapshot.frame->poolCounter,
            environment.fullPool);
        WeatherVfx::DrawNightPoolAurora(&lawn, nightPool, true, false,
            environment.fullPool, snapshot.frame->poolCounter, reduceEffects);
    }

    if (snow)
    {
        if (frozenPool)
            WeatherVfx::DrawNightPoolAurora(&lawn, nightPool, pool, true,
                environment.fullPool, snapshot.frame->poolCounter, reduceEffects);
        LawnEnvironment::DrawSnowGround(&lawn, darkScene, pool, *snow,
            environment.fullPool, useFullLightmap, heavySnow);
    }

    auto rainVis = environment.rain;
    rainVis.hasPool = pool;
    rainVis.frozenPool = frozenPool;
    rainVis.fullPool = environment.fullPool;
    rainVis.hasRoof = scene == BACKGROUND_5_ROOF || scene == BACKGROUND_6_BOSS;
    rainVis.reducedEffects = reduceEffects;
    LawnEnvironment::DrawAcidRain(&lawn, rainVis, LawnEnvironment::RainLayer::Surface);
    if (environment.tracks)
    {
        if (!IMAGE_POOL_BASE)
            PvzpLoadResources("DelayLoad_Background3");
        app.mPoolEffect->DrawWaterway(&lawn, false, snapshot.frame->poolCounter, WaterwayTracks::PoolMask);
        Board::DrawWaterwayTrackLayout(&lawn, *environment.tracks);
    }
    for (const auto& tile : environment.battle.mist)
    {
        lawn.SetColor(Color(164, 216, 238, tile.alpha));
        lawn.FillRect(tile.x, tile.y, LAWN_TILE_WIDTH, 60);
    }
    DrawZomboniIceRows(&lawn, environment.battle.iceRows);
    DrawFriendlyIceRows(&lawn, environment, scene);

    auto& remoteLighting = BattleLightingFrame::RemoteInstance();
    const uint32_t resetGen = SpectatorMath::LightingResetGeneration().load(std::memory_order_relaxed);
    if (resetGen != gObservedTimelineResetGen)
        gObservedTimelineResetGen = resetGen;
    remoteLighting.Reset();

    if (lightingActive && !useFullLightmap)
        remoteLighting.DrawEnvironmentTint(&lawn, scene, lightning, fullyDark, false, 1.0f);
    if (sceneGlowScale > 0.0f)
        remoteLighting.SetVisibleBoundsFromGraphics(&lawn);

    const auto drawItem = [&](const Drawable& item, bool collectLight)
    {
        DrawPose pose(item);
        if (item.entityId)
        {
            ++total;
            if (snapshot.previous && snapshot.cache)
            {
                const auto index = snapshot.cache->prevIndexForCurr[&item-items.data()];
                if (index >= 0)
                {
                    const auto& before = snapshot.previous->items[index];
                    if (!RelayCoopFrame::ShouldSnapEntity(before.x, before.y, pose.x, pose.y,
                        (item.entityFlags & 2) != 0, before.frameStart, item.frameStart))
                    {
                        ++matched;
                        const auto alpha = float(snapshot.alpha);
                        pose.x = std::lerp(before.x, pose.x, alpha);
                        pose.y = std::lerp(before.y, pose.y, alpha);
                        if (item.kind == Kind::Animation)
                        {
                            const bool loop = item.loop == REANIM_LOOP || item.loop == REANIM_LOOP_FULL_LAST_FRAME;
                            pose.phase = uint16_t(65535.f * RelayCoopFrame::InterpolateAnimTime(
                                before.phase / 65535.f, item.phase / 65535.f, loop, alpha));
                        }
                    }
                }
            }
        }
        const float opacity = panoramic ? PanoramaItemOpacity(item, false, pose) : 1.0f;
        if (opacity <= 0.0f)
            return;
        if (collectLight && sceneGlowScale > 0.0f)
            CollectRemoteDrawableLight(remoteLighting, item, pose, opacity, sceneGlowScale, minLightPriority);
        GLInterface::ScopedOpacity fade(opacity);
        Graphics itemGraphics(lawn);
        std::optional<GLInterface::ScopedScreenClip> itemClip;
        if (panoramic && (item.aboveLightning || item.kind == Kind::FreeCard))
        {
            itemGraphics.mClipRect = hud.mClipRect;
            itemClip.emplace(*display, &itemGraphics.mClipRect);
        }
        switch (item.kind)
        {
        case Kind::Animation:
        {
            if (auto* animation = gRendererCache.Get(item.type))
                DrawAnimation(app, &itemGraphics, item, *animation, pose, true);
            break;
        }
        case Kind::Sprite:
        case Kind::ReflectedProjectile:
            DrawSprite(&itemGraphics, item, pose);
            break;
        case Kind::IceLance:
            DrawIceLance(&itemGraphics, pose);
            break;
        case Kind::BlastParticle:
            DrawBlastParticle(&itemGraphics, item);
            break;
        case Kind::PeaShockwave:
            PeaShockwave::Draw(&itemGraphics, static_cast<int>(pose.x), static_cast<int>(pose.y), item.cel, item.tint);
            break;
        case Kind::PlantCel:
        {
            DrawPlantCel(itemGraphics, item, pose);
            break;
        }
        case Kind::SquishedPlant:
        {
            const auto seed = static_cast<SeedType>(item.type);
            const bool compressed = seed == SEED_COBCANNON && std::ranges::any_of(snapshot.frame->heldPerks,
                [](const auto& perk) { return perk.definition->effect == RelayPerkEffect::CobCannonCompression; });
            const float x = pose.x + (compressed ? CobCannonTuning::CompressedOffsetX : 0.0f);
            itemGraphics.SetScale(compressed ? CobCannonTuning::CompressedScaleX : 1.0f, 0.25f, x, pose.y + 60.0f);
            Plant::DrawSeedType(&itemGraphics, seed, SEED_NONE, VARIATION_NORMAL, x, pose.y + 60.0f);
            break;
        }
        case Kind::Mower:
            app.mReanimatorCache->DrawCachedMower(&itemGraphics, pose.x, pose.y, static_cast<LawnMowerType>(item.type));
            break;
        case Kind::Meter:
        case Kind::DualMeter:
        {
            const bool isElement = IsRemoteElementMeter(item);
            const bool show = isElement
                ? app.mClientSettings.mShowElementAndTooltip
                : app.mClientSettings.mShowHealthBars;
            if (show)
                DrawRemoteMeter(app, itemGraphics, item);
            break;
        }
        case Kind::FreeCard:
            DrawDropCard(&itemGraphics, item, environment.fullPool, pose);
            break;
        case Kind::ShockIcon:
        case Kind::DeathMark:
        case Kind::HudHover:
        case Kind::RetiredReflectedFrost:
            break;
        }
    };
    const auto aboveWeather = [&](const Drawable& item) {
        return item.aboveLightning;
    };
    const auto isDeferredSpectatorHud = [](const Drawable& item) {
        return item.kind == Kind::Meter || item.kind == Kind::DualMeter || item.kind == Kind::FreeCard;
    };
    const bool deferHud = useFullLightmap || snow || rainVis.shade > 0;
    std::vector<size_t> deferredHudItems;
    if (!fullyDark)
    {
        for (size_t idx = 0; idx < items.size(); ++idx)
        {
            const auto& item = items[idx];
            if (weather && aboveWeather(item))
                continue;
            if (deferHud && isDeferredSpectatorHud(item))
            {
                deferredHudItems.push_back(idx);
                continue;
            }
            drawItem(item, true);
        }
    }
    if (!fullyDark && sceneGlowScale > 0.0f)
    {
        CollectRemoteLightningArcs(remoteLighting, environment.battle, sceneGlowScale, minLightPriority);
        remoteLighting.Finalize(BattleLightingFrame::MaxLightsForPlatform(useFullLightmap, reduceEffects));
        if (useFullLightmap)
            remoteLighting.CompositeLightmapAndGlows(&lawn, scene, lightning, fullyDark, false, 1.0f);
        else
            remoteLighting.DrawAdditiveGlows(&lawn, 1.0f);
    }
    DrawRemoteWidescreenBush(app, lawn, scene, environment.fullPool, static_cast<bool>(snow), snapshot.frame->items, panoramic, false);
    if (snow)
    {
        auto snowVis = *snow;
        snowVis.reducedEffects = reduceEffects;
        LawnEnvironment::DrawSnowfall(&lawn, snowVis);
    }
    LawnEnvironment::DrawAcidRain(&lawn, rainVis, LawnEnvironment::RainLayer::Air);
    for (const size_t idx : deferredHudItems)
        drawItem(items[idx], false);
    if (fog && (scene == BACKGROUND_4_FOG || LoadSceneBackground(BACKGROUND_4_FOG)))
        LawnEnvironment::DrawFog(&lawn, environment.fog, environment.fogGrid, environment.fogLooks, app.Is3DAccelerated());
    if (lightning && environment.friendlyIce)
        Board::DrawIceBlasts(&lawn, environment.friendlyIce->blasts);
    if (lightning)
        environment.battle.Draw(&lawn);
    LawnEnvironment::DrawLightning(&lawn, environment.darkAlpha, environment.lights);
    if (weather)
        for (const auto& item : snapshot.frame->items)
            if (aboveWeather(item))
                drawItem(item, false);
    if (!lightning && environment.friendlyIce)
        Board::DrawIceBlasts(&lawn, environment.friendlyIce->blasts);
    if (!lightning)
        environment.battle.Draw(&lawn);
    if (environment.fullPool)
    {
        if (board)
            board->DrawDriftwood(&lawn, environment.driftwood, false);
        else
            Board::DrawDriftwoodVisuals(app, &lawn, environment.driftwood, gRendererCache.driftwoodArt);
    }
    if (app.mRelay)
    {
        const auto& room = app.mRelay->GetRoom();
        if (room.hasStage && room.stage.boss.active)
        {
            Board::DrawRelayZombossWarnings(&lawn, room.stage.boss, environment.battle.tick);
            if (!board) Board::DrawRelayZombossUI(&hud, room.stage.boss, nullptr, nullptr, &snapshot);
        }
    }
    const bool roof = scene == BACKGROUND_5_ROOF || scene == BACKGROUND_6_BOSS;
    if (board)
        board->UpdatePlantInfoHover(pool, roof);
    else
        DrawPlantHover(app, lawn, *snapshot.frame, pool, roof);
    worldClip.reset();
    if (!app.mRelay || !app.mRelay->CoopHud())
    {
        Graphics bankHud(*graphics);
        bankHud.SetLinearBlend(true);
        if (board)
            DrawSeedBank(*board, &bankHud, *snapshot.frame);
        DrawWaveProgressApp(app, &hud, snapshot.frame->wave, snapshot.frame->waveCount, snapshot.frame->waveProgress);
    }
    if (snapshot.stats)
    {
        snapshot.stats->matched = matched;
        snapshot.stats->total = total;
        snapshot.stats->drawUs = std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now()-started).count();
    }
}

struct CoopCaptureData
{
    BackgroundType background = BACKGROUND_1_DAY;
    uint32_t poolCounter = 0;
    uint8_t wave = 0;
    uint8_t waveCount = 0;
    uint8_t waveProgress = 0;
    int8_t zombossWarningRow = -1;
    std::string environmentBytes;
    ArcLayout arcLayout;
    std::vector<Drawable> items;
};

struct CoopRenderData
{
    uint32_t poolCounter = 0;
    uint8_t wave = 0;
    uint8_t waveCount = 0;
    uint8_t waveProgress = 0;
    int8_t zombossWarningRow = -1;
    Environment environment;
    std::vector<Drawable> items;
};

namespace
{
constexpr size_t CoopHeaderBytes = 3 + 8 + 4 + 4 + 1 + 4 + 4 + 4 + 2 + 2;
constexpr uint8_t CoopIntroVersion = CoopVersion + 1;
constexpr size_t CoopIntroBytes = 6;

uint16_t ComputeAnimKey(const Drawable& item)
{
    if (item.kind == Kind::Animation)
        return static_cast<uint16_t>((static_cast<uint16_t>(item.type) << 8) ^ (item.frameStart & 0xFFu));
    return static_cast<uint16_t>(0x8000u | item.type);
}

void TagDrawableRange(
    std::vector<Drawable>& items,
    size_t first,
    RelayCoopFrame::Priority priority,
    uint32_t entityId,
    bool discontinuous = false)
{
    for (size_t i = first; i < items.size(); ++i)
    {
        auto& item = items[i];
        if (item.kind == Kind::Sprite &&
            (item.type == static_cast<uint8_t>(Sprite::PlantShadow) ||
             item.type == static_cast<uint8_t>(Sprite::NightShadow) ||
             item.type == static_cast<uint8_t>(Sprite::ProjectileShadow) ||
             item.type == static_cast<uint8_t>(Sprite::LandingDust)))
        {
            item.priority = RelayCoopFrame::Priority::Low;
        }
        else
        {
            item.priority = priority;
        }
        if (!item.entityId)
            item.entityId = entityId;
        item.entityFlags = (item.entityId != 0 ? 1u : 0u) | (discontinuous ? 2u : 0u);
        item.animKey = ComputeAnimKey(item);
    }
}

struct FrameBlend
{
    const std::vector<Drawable>* previous;
    const RelayCoopFrame::FrameMatchCache& cache;
    float alpha;

    DrawPose At(const Drawable& item, size_t index) const
    {
        DrawPose pose(item);
        if (!previous || cache.prevIndexForCurr[index] < 0)
            return pose;
        const auto& prev = (*previous)[cache.prevIndexForCurr[index]];
        if (RelayCoopFrame::ShouldSnapEntity(prev.x, prev.y, item.x, item.y,
            (item.entityFlags & 2) != 0, prev.animKey, item.animKey))
            return pose;
        pose.x = std::lerp(prev.x, item.x, alpha);
        pose.y = std::lerp(prev.y, item.y, alpha);
        if (item.kind == Kind::Animation)
        {
            const bool looping = item.loop == REANIM_LOOP || item.loop == REANIM_LOOP_FULL_LAST_FRAME;
            const auto time = RelayCoopFrame::InterpolateAnimTime(prev.phase / 65535.0f, item.phase / 65535.0f, looping, alpha);
            pose.phase = static_cast<uint16_t>(std::clamp(time, 0.0f, 1.0f) * 65535.0f);
        }
        return pose;
    }
};

void DrawRenderDataFrame(
    const FrameBlend& blend,
    LawnApp& app,
    Graphics& lawn,
    BackgroundType scene,
    uint32_t poolCounter,
    const Environment& environment,
    const std::vector<Drawable>& items,
    bool panoramic,
    bool intro)
{
    const MapTheme aTheme = (app.mRelay && app.mRelay->IsRoom() && app.mRelay->GetRoom().hasStage)
        ? MapThemeManager::FromUint8(app.mRelay->GetRoom().stage.mapTheme)
        : MapTheme::Classic;
    if (!MapThemeManager::DrawBackdrop(&lawn, scene, aTheme))
    {
        if (auto* background = LoadSceneBackground(scene))
            lawn.DrawImage(background, -BOARD_OFFSET, 0);
    }
    const auto& snow = environment.snow;
    const bool pool = scene == BACKGROUND_3_POOL || scene == BACKGROUND_4_FOG;
    const bool darkScene = Weather::IsNightBackground(scene);
    const bool lightning = environment.darkAlpha >= 0;
    const bool fog = environment.fog.left != 0;
    const bool weather = lightning || fog || snow;
    const bool fullyDark = environment.darkAlpha == LawnEnvironment::LightningDarkAlpha && environment.lights.empty();
    const bool hasZombiesWon = std::ranges::any_of(items, [](const Drawable& item) {
        return item.kind == Kind::Animation && item.type == REANIM_ZOMBIES_WON;
    });
    const bool isFinished = app.IsRelayRoomMatch() && app.mRelay->GetRoom().finish != RelayClient::FinishKind::None;
    const bool lightingActive = app.mClientSettings.IsLightingEnabled() && !intro && !fullyDark && !hasZombiesWon && !isFinished;
    const bool reduceEffects = app.mClientSettings.mReduceHighWaveEffects;
    const bool fullRequested = app.mClientSettings.mLightingMode == ClientSettings::LightingMode::Full;
    const bool useFullLightmap = lightingActive &&
        BattleLightingFrame::ShouldUseLightmap(fullRequested, reduceEffects, scene, lightning, fullyDark, false, 1.0f);
    const float sceneGlowScale = lightingActive
        ? BattleLightingFrame::SceneGlowScale(scene, lightning, fullyDark, false, 1.0f)
        : 0.0f;
    const uint8_t minLightPriority = BattleLightingFrame::MinPriorityForEffects(reduceEffects);
    const auto roomClimate = (app.mRelay && app.mRelay->IsRoom() && app.mRelay->GetRoom().hasStage)
        ? Weather::Decode(app.mRelay->GetRoom().stage.weather)
        : Weather::Kind::Clear;
    const bool heavySnow = roomClimate != Weather::Kind::LightSnow;
    if (pool && snow && snow->frozenPool)
    {
        WeatherVfx::DrawFrozenPool(lawn, scene == BACKGROUND_4_FOG, environment.fullPool);
        WeatherVfx::DrawNightPoolAurora(&lawn, scene == BACKGROUND_4_FOG, true, true, environment.fullPool,
            poolCounter, reduceEffects);
    }
    else if (pool)
        app.mPoolEffect->PoolEffectDraw(&lawn, scene == BACKGROUND_4_FOG, poolCounter, environment.fullPool);

    if (snow)
        LawnEnvironment::DrawSnowGround(&lawn, darkScene, pool, *snow,
            environment.fullPool, useFullLightmap, heavySnow);
    auto rainVis = environment.rain;
    rainVis.hasPool = scene == BACKGROUND_3_POOL || scene == BACKGROUND_4_FOG;
    rainVis.frozenPool = snow && snow->frozenPool;
    rainVis.fullPool = environment.fullPool;
    rainVis.hasRoof = scene == BACKGROUND_5_ROOF || scene == BACKGROUND_6_BOSS;
    rainVis.reducedEffects = reduceEffects;
    LawnEnvironment::DrawAcidRain(&lawn, rainVis, LawnEnvironment::RainLayer::Surface);
    if (environment.tracks)
    {
        if (!IMAGE_POOL_BASE)
            PvzpLoadResources("DelayLoad_Background3");
        app.mPoolEffect->DrawWaterway(&lawn, false, poolCounter, WaterwayTracks::PoolMask);
        Board::DrawWaterwayTrackLayout(&lawn, *environment.tracks);
    }
    for (const auto& tile : environment.battle.mist)
    {
        lawn.SetColor(Color(164, 216, 238, tile.alpha));
        lawn.FillRect(tile.x, tile.y, LAWN_TILE_WIDTH, 60);
    }
    DrawZomboniIceRows(&lawn, environment.battle.iceRows);
    DrawFriendlyIceRows(&lawn, environment, scene);

    auto& remoteLighting = BattleLightingFrame::RemoteInstance();
    remoteLighting.Reset();

    if (lightingActive && !useFullLightmap)
        remoteLighting.DrawEnvironmentTint(&lawn, scene, lightning, fullyDark, false, 1.0f);
    if (sceneGlowScale > 0.0f)
        remoteLighting.SetVisibleBoundsFromGraphics(&lawn);

    const auto drawItem = [&](const Drawable& item, bool collectLight)
    {
        if (item.kind == Kind::Animation && (item.type == REANIM_READYSETPLANT || item.type == REANIM_FINAL_WAVE ||
            item.type == REANIM_ZOMBIES_WON))
            return;
        const auto pose = blend.At(item, static_cast<size_t>(&item - items.data()));
        const float opacity = panoramic ? PanoramaItemOpacity(item, intro, pose) : 1.0f;
        if (opacity <= 0.0f)
            return;
        if (collectLight && sceneGlowScale > 0.0f)
            CollectRemoteDrawableLight(remoteLighting, item, pose, opacity, sceneGlowScale, minLightPriority);
        GLInterface::ScopedOpacity fade(opacity);
        Graphics itemGraphics(lawn);
        std::optional<GLInterface::ScopedScreenClip> itemClip;
        if (panoramic && (item.aboveLightning || item.kind == Kind::FreeCard))
        {
            itemGraphics.mClipRect = Rect(0, 0, BOARD_WIDTH, BOARD_HEIGHT);
            itemClip.emplace(*app.mGLInterface, &itemGraphics.mClipRect);
        }
        if ((item.entityId & 0xF0000000u) == DefeatZombieEntityClass)
        {
            const bool roof = scene == BACKGROUND_5_ROOF || scene == BACKGROUND_6_BOSS;
            const int left = roof ? -220 : pool ? -172 : -123;
            itemGraphics.ClipRect(left, 0, BOARD_WIDTH, roof ? 187 : BOARD_HEIGHT);
        }
        switch (item.kind)
        {
        case Kind::Animation:
            if (auto* animation = gRendererCache.Get(item.type))
                DrawAnimation(app, &itemGraphics, item, *animation, pose);
            break;
        case Kind::Sprite:
        case Kind::ReflectedProjectile:
            DrawSprite(&itemGraphics, item, pose);
            break;
        case Kind::IceLance:
            DrawIceLance(&itemGraphics, pose);
            break;
        case Kind::BlastParticle:
            DrawBlastParticle(&itemGraphics, item);
            break;
        case Kind::PeaShockwave:
            PeaShockwave::Draw(&itemGraphics, static_cast<int>(pose.x), static_cast<int>(pose.y), item.cel, item.tint);
            break;
        case Kind::PlantCel:
        {
            DrawPlantCel(itemGraphics, item, pose);
            break;
        }
        case Kind::SquishedPlant:
        {
            const auto seed = static_cast<SeedType>(item.type);
            const float x = pose.x;
            itemGraphics.SetScale(1.0f, 0.25f, x, pose.y + 60.0f);
            Plant::DrawSeedType(&itemGraphics, seed, SEED_NONE, VARIATION_NORMAL, x, pose.y + 60.0f);
            break;
        }
        case Kind::Mower:
            app.mReanimatorCache->DrawCachedMower(&itemGraphics, pose.x, pose.y, static_cast<LawnMowerType>(item.type));
            break;
        case Kind::Meter:
        case Kind::DualMeter:
        {
            const bool isElement = IsRemoteElementMeter(item);
            const bool show = isElement
                ? app.mClientSettings.mShowElementAndTooltip
                : app.mClientSettings.mShowHealthBars;
            if (show)
                DrawRemoteMeter(app, itemGraphics, item);
            break;
        }
        case Kind::FreeCard:
            DrawDropCard(&itemGraphics, item, environment.fullPool, pose);
            break;
        case Kind::ShockIcon:
            if (app.mClientSettings.mShowElementAndTooltip)
                ZombieStatusMeter::DrawShockIcon(itemGraphics, static_cast<int>(pose.x), static_cast<int>(pose.y));
            break;
        case Kind::DeathMark:
            ZombieStatusMeter::DrawDeathMark(itemGraphics, static_cast<int>(pose.x), static_cast<int>(pose.y), item.cel);
            break;
        case Kind::HudHover:
        case Kind::RetiredReflectedFrost:
            break;
        }
    };

    const auto aboveWeather = [&](const Drawable& item) {
        return item.aboveLightning;
    };
    const auto isDeferredCoopHud = [](const Drawable& item) {
        return item.kind == Kind::Meter || item.kind == Kind::DualMeter || item.kind == Kind::FreeCard ||
            item.kind == Kind::ShockIcon || item.kind == Kind::DeathMark;
    };
    const bool deferHud = useFullLightmap || snow || rainVis.shade > 0;
    std::vector<size_t> deferredHudItems;
    if (!fullyDark)
    {
        for (size_t idx = 0; idx < items.size(); ++idx)
        {
            const auto& item = items[idx];
            if (weather && aboveWeather(item))
                continue;
            if (deferHud && isDeferredCoopHud(item))
            {
                deferredHudItems.push_back(idx);
                continue;
            }
            drawItem(item, true);
        }
    }
    if (!fullyDark && !intro && !hasZombiesWon && sceneGlowScale > 0.0f)
    {
        CollectRemoteLightningArcs(remoteLighting, environment.battle, sceneGlowScale, minLightPriority);
        remoteLighting.Finalize(BattleLightingFrame::MaxLightsForPlatform(useFullLightmap, reduceEffects));
        if (useFullLightmap)
            remoteLighting.CompositeLightmapAndGlows(&lawn, scene, lightning, fullyDark, false, 1.0f);
        else
            remoteLighting.DrawAdditiveGlows(&lawn, 1.0f);
    }
    DrawRemoteWidescreenBush(app, lawn, scene, environment.fullPool, static_cast<bool>(snow), items, panoramic, intro);
    if (snow)
    {
        auto snowVis = *snow;
        snowVis.reducedEffects = app.mClientSettings.mReduceHighWaveEffects;
        LawnEnvironment::DrawSnowfall(&lawn, snowVis);
    }
    LawnEnvironment::DrawAcidRain(&lawn, rainVis, LawnEnvironment::RainLayer::Air);
    for (const size_t idx : deferredHudItems)
        drawItem(items[idx], false);
    if (fog && (scene == BACKGROUND_4_FOG || LoadSceneBackground(BACKGROUND_4_FOG)))
        LawnEnvironment::DrawFog(&lawn, environment.fog, environment.fogGrid, environment.fogLooks, app.Is3DAccelerated());
    if (lightning && app.mBoard)
        app.mBoard->DrawPlantStatus(&lawn);
    if (lightning && environment.friendlyIce)
        Board::DrawIceBlasts(&lawn, environment.friendlyIce->blasts);
    if (lightning)
        environment.battle.Draw(&lawn);
    LawnEnvironment::DrawLightning(&lawn, environment.darkAlpha, environment.lights);
    if (weather)
        for (const auto& item : items)
            if (aboveWeather(item))
                drawItem(item, false);
    if (!lightning && environment.friendlyIce)
        Board::DrawIceBlasts(&lawn, environment.friendlyIce->blasts);
    if (!lightning)
        environment.battle.Draw(&lawn);
    Board::DrawDriftwoodVisuals(app, &lawn, environment.driftwood, gRendererCache.driftwoodArt);
    DrawRemoteHudHover(app, lawn, environment, items, intro);

    for (const auto& item : items)
        if (item.kind == Kind::Animation && item.type == REANIM_ZOMBIES_WON)
            if (auto* animation = gRendererCache.Get(item.type))
                DrawAnimation(app, &lawn, item, *animation, item);
}
} // namespace

CoopRawFrame CaptureCoopRaw(
    Board& board,
    uint64_t boardEpoch,
    uint32_t frameSeq,
    std::span<const RelayCoopFrame::AudioEvent> audio,
    int hoverX, int hoverY)
{
    CoopRawFrame raw;
    raw.boardEpoch = boardEpoch;
    raw.hostTick = static_cast<uint32_t>(board.mMainCounter);
    raw.frameSeq = frameSeq;
    if (board.mApp->mGameScene == SCENE_LEVEL_INTRO)
    {
        const auto& chooser = board.mApp->mSeedChooserScreen;
        raw.intro = CoopIntroFrame{static_cast<int16_t>(board.mX),
            static_cast<uint16_t>(board.mCutScene->mMutatorRevealTicks),
            static_cast<uint8_t>(board.mCutScene->MutatorRevealCard()), chooser && chooser->mMouseVisible};
    }
    const bool defeat = board.mApp->mGameScene == SCENE_ZOMBIES_WON;
    if (defeat)
        raw.intro = CoopIntroFrame{static_cast<int16_t>(board.mX)};

    const auto boardHotspots = board.CoopHotspots();
    raw.hotspots.reserve(boardHotspots.size());
    for (const auto& h : boardHotspots)
    {
        raw.hotspots.push_back(RelayCoopFrame::HotspotEntry{
            static_cast<uint8_t>(h.action),
            h.netId,
            static_cast<int16_t>(std::clamp(h.x, -32768, 32767)),
            static_cast<int16_t>(std::clamp(h.y, -32768, 32767)),
            static_cast<uint16_t>(std::clamp(h.radius, 0, 65535))
        });
    }
    raw.audio.assign(audio.begin(), audio.end());
    if (board.mApp->mSoundSystem)
        for (size_t i = 0; i < std::size(CoopLoopedFoley); ++i)
            if (board.mApp->mSoundSystem->IsFoleyPlaying(CoopLoopedFoley[i]))
                raw.loopedFoley |= 1u << i;

    auto data = std::make_shared<CoopCaptureData>();
    data->background = static_cast<BackgroundType>(std::clamp<int>(board.mBackground, BACKGROUND_1_DAY, BACKGROUND_6_BOSS));
    data->poolCounter = (board.HasWaterTerrain() && board.mApp->mPoolEffect) ? board.mApp->mPoolEffect->mPoolCounter : 0;
    data->waveCount = static_cast<uint8_t>(std::clamp(board.mNumWaves, 0, MAX_ZOMBIE_WAVES));
    data->wave = static_cast<uint8_t>(std::clamp(board.mCurrentWave, 0, static_cast<int>(data->waveCount)));
    data->waveProgress = static_cast<uint8_t>(std::clamp(board.mProgressMeterWidth, 0, PROGRESS_METER_COUNTER));
    data->zombossWarningRow = -1;

    Writer envWriter;
    const bool hugeWaveWarning = board.mAdvice && board.mAdvice->mMessageStyle == MESSAGE_STYLE_HUGE_WAVE && board.mAdvice->IsBeingDisplayed();
    data->arcLayout = WriteEnvironment(envWriter, board, hugeWaveWarning);
    data->environmentBytes = std::move(envWriter.bytes);

    CaptureList list{board, {}, {}, raw.intro.has_value()};
    list.coop = true;
    list.hoverX = hoverX;
    list.hoverY = hoverY;
    unsigned coreCount = 0, zombieCount = 0;
    list.includeBobsled = true;
    if (defeat)
        if (const auto* title = board.mApp->ReanimationTryToGet(board.mCutScene->mZombiesWonReanimID))
        {
            list.AddAnimation(title, title->mRenderOrder, 0, 0);
            TagDrawableRange(list.items, 0, RelayCoopFrame::Priority::Critical, 0);
        }
    for (const auto* animation : board.mApp->mEffectSystem->mReanimationHolder->mReanimations)
        if (!animation->mIsAttachment && animation->mReanimationType == REANIM_FINAL_WAVE)
        {
            const auto first = list.items.size();
            list.AddAnimation(animation, animation->mRenderOrder, 0, 0);
            TagDrawableRange(list.items, first, RelayCoopFrame::Priority::Critical, 0);
        }
    if (list.coopIntro && !defeat)
    {
        auto& reanimations = board.mApp->mEffectSystem->mReanimationHolder->mReanimations;
        for (Reanimation* animation : reanimations)
        {
            const auto first = list.items.size();
            if (animation->mReanimationType == REANIM_READYSETPLANT && !animation->mIsAttachment &&
                list.AddAnimation(animation, animation->mRenderOrder, 0, 0))
            {
                TagDrawableRange(list.items, first, RelayCoopFrame::Priority::Critical, reanimations.DataArrayGetID(animation));
                break;
            }
        }
    }
    for (Plant* plant : board.mPlants)
        if (plant->mVisible && !plant->mDead && plant->mOnBungeeState == NOT_ON_BUNGEE)
        {
            const auto first = list.items.size();
            ++coreCount;
            CapturePlant(list, *plant);
            const float offset = board.SnowSlideOffset(plant);
            for (size_t index = first; index < list.items.size(); ++index)
                list.items[index].y += offset;
            const uint32_t entityId = 0x10000000u | (board.mPlants.DataArrayGetID(plant) & 0x0FFFFFFFu);
            TagDrawableRange(list.items, first, RelayCoopFrame::Priority::High, entityId, offset != 0.0f);
        }

    CaptureBurnAsh(list);
    CapturePlantMeters(list);
    for (Zombie* zombie : board.mZombies)
        if (zombie->mVisible && !zombie->mDead && zombie->mZombieHeight != HEIGHT_GETTING_BUNGEE_DROPPED)
        {
            const bool enteringHouse = defeat && zombie->mFromWave == Zombie::ZOMBIE_WAVE_WINNER;
            if (enteringHouse && !board.mCutScene->ShowZombieWalking())
                continue;
            ++zombieCount;
            const auto first = list.items.size();
            CaptureZombie(list, *zombie);
            if (auto* payload = zombie->GetBungeePayload())
            {
                const auto firstPayload = list.items.size();
                CaptureZombie(list, *payload, true);
                const auto payloadOffset = zombie->BungeePayloadDrawOffsetY(*payload);
                for (size_t index = firstPayload; index < list.items.size(); ++index)
                    list.items[index].y += payloadOffset;
            }
            const float offset = board.SnowSlideOffset(zombie);
            for (size_t index = first; index < list.items.size(); ++index)
                list.items[index].y += offset;
            if (offset != 0.0f)
                list.AddSprite(zombie->mRenderOrder - 1, Sprite::LandingDust, zombie->mX + 38.0f,
                    zombie->mY + 95.0f + offset, 0.45f, 0.0f, 0, Color(240, 249, 255, board.mSnowSlideTicks * 4));
            const uint32_t entityClass = enteringHouse ? DefeatZombieEntityClass : 0x20000000u;
            const uint32_t entityId = entityClass | (board.mZombies.DataArrayGetID(zombie) & 0x0FFFFFFFu);
            const bool disc = offset != 0.0f || zombie->mThrowMotion == ZombieThrowMotion::Landing ||
                zombie->GetKnockbackDrawOffset() != 0.0f;
            TagDrawableRange(list.items, first, RelayCoopFrame::Priority::High, entityId, disc);
        }

    for (LawnMower* mower : board.mLawnMowers)
        if (mower->mVisible && !mower->mDead)
        {
            const auto first = list.items.size();
            CaptureMower(list, *mower);
            const uint32_t entityId = 0x30000000u | (board.mLawnMowers.DataArrayGetID(mower) & 0x0FFFFFFFu);
            TagDrawableRange(list.items, first, RelayCoopFrame::Priority::High, entityId);
        }

    for (Coin* coin : board.mCoins)
    {
        if (!coin->mVisible || coin->mDead)
            continue;
        const auto first = list.items.size();
        CaptureCoin(list, *coin);
        for (size_t index = first; index < list.items.size(); ++index)
            list.items[index].aboveLightning = true;
        const uint32_t entityId = 0x40000000u | (board.mCoins.DataArrayGetID(coin) & 0x0FFFFFFFu);
        TagDrawableRange(list.items, first, coin->mType == COIN_USABLE_SEED_PACKET || coin->IsSun() || coin->IsMoney()
            ? RelayCoopFrame::Priority::Critical : RelayCoopFrame::Priority::Medium, entityId);
    }

    coreCount += zombieCount;
    for (Projectile* projectile : board.mProjectiles)
        if (projectile->mVisible && !projectile->mDead)
            ++coreCount;
    const bool pressured = zombieCount > 50 || coreCount > 160;
    const bool extreme = zombieCount > 120 || coreCount > 300;
    for (Projectile* projectile : board.mProjectiles)
        if (projectile->mVisible && !projectile->mDead)
        {
            const auto first = list.items.size();
            CaptureProjectile(list, *projectile, pressured);
            const uint32_t entityId = 0x50000000u | (board.mProjectiles.DataArrayGetID(projectile) & 0x0FFFFFFFu);
            TagDrawableRange(list.items, first, projectile->IsIceLance()
                ? RelayCoopFrame::Priority::High : RelayCoopFrame::Priority::Medium, entityId, projectile->IsSporeWave());
        }

    const auto firstChip = list.items.size();
    CaptureRockChips(list, board);
    TagDrawableRange(list.items, firstChip, RelayCoopFrame::Priority::Low, 0);
    for (const auto& wave : board.mPeaShockwaves)
    {
        const int radius = wave.DrawRadius(board.mMainCounter);
        if (radius == 0)
            continue;
        Drawable item;
        item.kind = Kind::PeaShockwave;
        item.order = Board::MakeRenderOrder(RENDER_LAYER_GROUND, 0, 4);
        item.x = static_cast<float>(wave.x);
        item.y = static_cast<float>(wave.y);
        item.cel = static_cast<uint8_t>(radius);
        item.tint = wave.DrawColor(board.mMainCounter);
        item.priority = RelayCoopFrame::Priority::Low;
        list.Add(std::move(item));
    }

    int peaTrailSprites = Projectile::GroundPeaFrameSpriteLimit;
    for (Projectile* projectile : board.mProjectiles)
    {
        if (peaTrailSprites <= 0)
            break;
        if (!projectile->mVisible || projectile->mDead || !projectile->mGroundPea || projectile->IsIceLance())
            continue;
        const auto first = list.items.size();
        const bool giant = projectile->IsBarragePea();
        Color tint = projectile->GroundPeaColor();
        for (int index = projectile->GroundPeaTrailCount() - 1; index >= 0 && peaTrailSprites > 0; --index)
        {
            const auto [x, y] = projectile->GroundPeaTrailPosition(index);
            tint.mAlpha = (giant ? 174 : 106) - index * 27;
            list.AddSprite(projectile->mRenderOrder - 1, Sprite::Pea, x, y, projectile->GroundPeaTrailScale(index), 0, 0, tint);
            --peaTrailSprites;
        }
        if (giant && projectile->mProjectileType != PROJECTILE_PRIMAL_PEA &&
            projectile->mProjectileType != PROJECTILE_FIREBALL && peaTrailSprites > 0)
        {
            list.AddSprite(projectile->mRenderOrder + 1, Sprite::Pea, projectile->mPosX, projectile->mPosY,
                0.56f, 0, 0, Color(255, 255, 255, 180));
            --peaTrailSprites;
        }
        TagDrawableRange(list.items, first, RelayCoopFrame::Priority::Low, 0);
    }

    for (GridItem* item : board.mGridItems)
        if (!item->mDead)
        {
            const auto first = list.items.size();
            CaptureGridItem(list, *item);
            TagDrawableRange(list.items, first, item->mGridItemType == GRIDITEM_VASE_DROP
                ? RelayCoopFrame::Priority::Critical : RelayCoopFrame::Priority::High, 0);
        }

    for (const auto& field : board.mPotatoScorchFields)
    {
        const auto first = list.items.size();
        const Point position = board.PotatoScorchDrawPosition(field);
        list.AddSprite(Board::MakeRenderOrder(RENDER_LAYER_GROUND, field.mRow, 0), Sprite::FadingCrater,
            static_cast<float>(position.mX), static_cast<float>(position.mY), 1, 0, 0, PotatoScorchField::Tint);
        TagDrawableRange(list.items, first, RelayCoopFrame::Priority::Low, 0);
    }

    for (const auto& impact : board.mThrowLandingVisuals)
    {
        const uint32_t age = board.mEffectCounter - impact.tick;
        if (age >= Board::ThrowLandingVisualTicks)
            continue;
        const auto first = list.items.size();
        const int alpha = 240 - static_cast<int>(age * 240 / Board::ThrowLandingVisualTicks);
        list.AddSprite(RENDER_LAYER_PARTICLE, Sprite::LandingDust, impact.x - 0.55f * age, impact.y,
            0.35f + 0.012f * age, 0, 0, Color(220, 206, 176, alpha));
        TagDrawableRange(list.items, first, RelayCoopFrame::Priority::Low, 0);
    }

    for (const auto& blast : board.mSoulBlastVisuals)
    {
        const unsigned age = board.mEffectCounter - blast.tick;
        if (age >= Board::SoulBlastVisualTicks)
            continue;
        const auto first = list.items.size();
        const float scale = 0.8f + age * 0.025f;
        const int alpha = 235 - static_cast<int>(age * 235 / Board::SoulBlastVisualTicks);
        list.AddSprite(RENDER_LAYER_PARTICLE, Sprite::Puff, blast.x - 18.0f, blast.y - 18.0f,
            scale, 0.0f, 0, Color(192, 108, 255, alpha));
        TagDrawableRange(list.items, first, RelayCoopFrame::Priority::Low, 0);
    }

    for (const Reanimation* animation : board.mApp->mEffectSystem->mReanimationHolder->mReanimations)
    {
        if (!animation->mIsAttachment && animation->mRenderOrder >= RENDER_LAYER_GROUND && animation->mRenderOrder < RENDER_LAYER_FOG)
        {
            const auto first = list.items.size();
            list.AddAnimation(animation, animation->mRenderOrder, 0, 0);
            TagDrawableRange(list.items, first, animation->mReanimationType == REANIM_JALAPENO_FIRE
                ? RelayCoopFrame::Priority::High : RelayCoopFrame::Priority::Low, 0);
        }
    }

    for (auto& meter : list.meters)
    {
        meter.priority = meter.kind == Kind::HudHover ? RelayCoopFrame::Priority::Low : RelayCoopFrame::Priority::High;
        list.Add(std::move(meter));
    }

    CaptureBattleParticles(list, extreme ? 96 : pressured ? 160 : 320);
    data->items = std::move(list.items);
    raw.capture = std::move(data);
    if (!raw.intro && hoverX >= 0 && hoverY >= 0)
        raw.plantStatuses = PlantStatusView::CaptureAt(board, hoverX, hoverY);
    return raw;
}

std::string EncodeCoopRaw(const CoopRawFrame& raw, CoopPackStats* stats)
{
    if (!raw.capture)
        return {};
    const auto& data = *raw.capture;

    Writer hotspotsWriter;
    const size_t hotspotCount = std::min<size_t>(raw.hotspots.size(), 255);
    for (size_t i = 0; i < hotspotCount; ++i)
    {
        const auto& h = raw.hotspots[i];
        hotspotsWriter.Byte(h.action);
        RelayCoop::AppendLE(hotspotsWriter.bytes, h.stableId);
        hotspotsWriter.Word(static_cast<uint16_t>(h.x));
        hotspotsWriter.Word(static_cast<uint16_t>(h.y));
        hotspotsWriter.Word(h.radius);
    }

    Writer audioWriter;
    RelayCoop::AppendLE(audioWriter.bytes, uint32_t{0});
    audioWriter.Byte(CoopLoopCodeBase + raw.loopedFoley);
    const size_t eventCount = std::min<size_t>(raw.audio.size(), 254);
    for (size_t i = 0; i < eventCount; ++i)
    {
        RelayCoop::AppendLE(audioWriter.bytes, raw.audio[i].eventId);
        audioWriter.Byte(raw.audio[i].code);
    }

    Writer statusWriter;
    const size_t statusCount = std::min<size_t>(raw.plantStatuses.size(), 3);
    statusWriter.Byte(static_cast<unsigned>(statusCount));
    for (size_t i = 0; i < statusCount; ++i)
        WritePlantStatus(statusWriter, raw.plantStatuses[i]);

    auto environmentBytes = data.environmentBytes;
    size_t fixedBytes = CoopHeaderBytes + (raw.intro ? CoopIntroBytes : 0) +
        data.environmentBytes.size() + hotspotsWriter.bytes.size() + audioWriter.bytes.size() +
        statusWriter.bytes.size();
    const uint8_t version = raw.intro ? CoopIntroVersion : CoopVersion;
    size_t entityBytes = 0;

    std::vector<std::string> itemBytes;
    std::vector<RelayCoopFrame::BudgetCandidate> candidates;
    itemBytes.resize(data.items.size());
    candidates.reserve(data.items.size());
    for (size_t i = 0; i < data.items.size(); ++i)
    {
        Writer w;
        WriteDrawable(w, data.items[i]);
        w.Byte(data.items[i].entityFlags);
        if (data.items[i].entityFlags & 1)
        {
            RelayCoop::AppendLE(w.bytes, data.items[i].entityId);
            w.Word(data.items[i].animKey);
        }
        if (data.items[i].priority != RelayCoopFrame::Priority::Low) entityBytes += w.bytes.size();
        itemBytes[i] = std::move(w.bytes);
        candidates.push_back(RelayCoopFrame::BudgetCandidate{i, data.items[i].priority, itemBytes[i].size()});
    }

    if (fixedBytes + entityBytes > EncodeBudget)
        fixedBytes -= TrimArcs(environmentBytes, data.arcLayout, fixedBytes + entityBytes - EncodeBudget);
    const size_t remainingBudget = fixedBytes < EncodeBudget ? EncodeBudget - fixedBytes : 0;
    const auto budget = RelayCoopFrame::PackPriorityBudget(candidates, remainingBudget);
    std::vector<size_t> accepted = budget.acceptedIndices;
    std::stable_sort(accepted.begin(), accepted.end(), [&](size_t a, size_t b) {
        return data.items[a].order < data.items[b].order;
    });

    Writer writer;
    writer.bytes.reserve(fixedBytes + budget.usedBytes);
    writer.Byte('C');
    writer.Byte('F');
    writer.Byte(version);
    RelayCoop::AppendLE(writer.bytes, raw.boardEpoch);
    RelayCoop::AppendLE(writer.bytes, raw.hostTick);
    RelayCoop::AppendLE(writer.bytes, raw.frameSeq);
    writer.Byte(static_cast<uint8_t>(data.background));
    RelayCoop::AppendLE(writer.bytes, data.poolCounter);
    writer.Byte(data.wave);
    writer.Byte(data.waveCount);
    writer.Byte(data.waveProgress);
    writer.Byte(static_cast<uint8_t>(data.zombossWarningRow));
    writer.Word(budget.truncatedCritical);
    writer.Word(budget.truncatedDecorative);
    writer.Byte(static_cast<uint8_t>(hotspotCount));
    writer.Byte(static_cast<uint8_t>(eventCount + 1));
    writer.Word(static_cast<uint16_t>(accepted.size()));
    PVZP_ASSERT(writer.bytes.size() == CoopHeaderBytes);
    if (writer.bytes.size() != CoopHeaderBytes || fixedBytes > EncodeBudget)
        return {};
    if (raw.intro)
    {
        writer.Word(static_cast<uint16_t>(raw.intro->boardX));
        writer.Word(raw.intro->revealTick);
        writer.Byte(raw.intro->revealCard);
        writer.Byte(raw.intro->chooserVisible);
    }
    writer.bytes += environmentBytes;
    writer.bytes += hotspotsWriter.bytes;
    writer.bytes += audioWriter.bytes;
    writer.bytes += statusWriter.bytes;
    for (const size_t idx : accepted)
        writer.bytes += itemBytes[idx];

    if (stats)
    {
        stats->truncatedCritical = budget.truncatedCritical;
        stats->truncatedDecorative = budget.truncatedDecorative;
        stats->rawBytes = writer.bytes.size();
    }

    Writer compressed;
    compressed.Byte('C');
    compressed.Byte('Z');
    compressed.Byte(version);
    compressed.Word(static_cast<uint16_t>(writer.bytes.size()));
    const size_t header = compressed.bytes.size();
    if (writer.bytes.size() > header)
    {
        uLongf capacity = static_cast<uLongf>(writer.bytes.size() - header - 1);
        compressed.bytes.resize(header + capacity);
        if (compress2(reinterpret_cast<Bytef*>(compressed.bytes.data() + header), &capacity,
            reinterpret_cast<const Bytef*>(writer.bytes.data()), static_cast<uLong>(writer.bytes.size()), Z_BEST_SPEED) == Z_OK)
        {
            compressed.bytes.resize(header + capacity);
            if (stats)
                stats->encodedBytes = compressed.bytes.size();
            return std::move(compressed.bytes);
        }
    }
    if (stats)
        stats->encodedBytes = writer.bytes.size();
    return std::move(writer.bytes);
}

DecodeResult DecodeCoop(std::string_view payload, uint64_t receivedAtMs, CoopFrame& outFrame)
{
    if (payload.size() < 5 || payload.size() > MaxCoopPayloadBytes)
        return DecodeResult::Invalid;

    const auto version = static_cast<uint8_t>(payload[2]);
    if (version != CoopVersion && version != CoopIntroVersion)
        return DecodeResult::VersionMismatch;
    const bool hasIntro = version % 2 == 0;

    std::string decompressed;
    if (payload[0] == 'C' && payload[1] == 'Z')
    {
        Reader envReader(payload.substr(3));
        const uint16_t expected = envReader.Word();
        if (!envReader.valid || expected < CoopHeaderBytes || expected > MaxCoopPayloadBytes)
            return DecodeResult::Invalid;
        decompressed.resize(expected);
        uLongf actual = expected;
        if (uncompress(reinterpret_cast<Bytef*>(decompressed.data()), &actual,
            reinterpret_cast<const Bytef*>(payload.data() + 5), static_cast<uLong>(payload.size() - 5)) != Z_OK ||
            actual != expected)
            return DecodeResult::Invalid;
        payload = decompressed;
    }

    if (payload.size() < CoopHeaderBytes || payload[0] != 'C' || payload[1] != 'F')
        return DecodeResult::Invalid;
    if (static_cast<uint8_t>(payload[2]) != version)
        return DecodeResult::Invalid;

    Reader reader(payload.substr(3));
    const auto readU32 = [&]() -> uint32_t {
        const uint32_t lo = reader.Word();
        const uint32_t hi = reader.Word();
        return lo | (hi << 16);
    };
    const auto readU64 = [&]() -> uint64_t {
        const uint64_t lo = readU32();
        const uint64_t hi = readU32();
        return lo | (hi << 32);
    };

    CoopFrame frame;
    frame.receivedAtMs = receivedAtMs;
    frame.boardEpoch = readU64();
    frame.hostTick = readU32();
    frame.frameSeq = readU32();

    auto data = std::make_shared<CoopRenderData>();
    const uint8_t bg = reader.Byte();
    if (bg > BACKGROUND_6_BOSS)
        return DecodeResult::Invalid;
    frame.background = static_cast<BackgroundType>(bg);
    data->poolCounter = readU32();
    data->wave = reader.Byte();
    data->waveCount = reader.Byte();
    data->waveProgress = reader.Byte();
    data->zombossWarningRow = static_cast<int8_t>(reader.Byte());
    frame.truncatedCritical = reader.Word();
    frame.truncatedDecorative = reader.Word();
    const size_t hotspotCount = reader.Byte();
    const size_t audioCount = reader.Byte();
    const size_t drawableCount = reader.Word();
    if (hasIntro)
    {
        CoopIntroFrame intro;
        intro.boardX = static_cast<int16_t>(reader.Word());
        intro.revealTick = reader.Word();
        intro.revealCard = reader.Byte();
        const auto chooserVisible = reader.Byte();
        if (intro.boardX < -BOARD_IMAGE_WIDTH_OFFSET || intro.boardX > BOARD_OFFSET || chooserVisible > 1)
            return DecodeResult::Invalid;
        intro.chooserVisible = chooserVisible == 1;
        frame.intro = intro;
    }
    if (!reader.valid || data->wave > data->waveCount || data->waveCount > MAX_ZOMBIE_WAVES ||
        data->waveProgress > PROGRESS_METER_COUNTER || !ReadEnvironment(reader, data->environment,
            version >= 5 ? &frame.hugeWaveWarning : nullptr, version >= 7))
        return DecodeResult::Invalid;
    frame.waterwayTracks = data->environment.tracks;

    frame.hotspots.reserve(hotspotCount);
    for (size_t i = 0; i < hotspotCount; ++i)
    {
        RelayCoopFrame::HotspotEntry h;
        h.action = reader.Byte();
        h.stableId = readU64();
        h.x = static_cast<int16_t>(reader.Word());
        h.y = static_cast<int16_t>(reader.Word());
        h.radius = reader.Word();
        if (!reader.valid)
            return DecodeResult::Invalid;
        frame.hotspots.push_back(h);
    }

    frame.audio.reserve(audioCount);
    for (size_t i = 0; i < audioCount; ++i)
    {
        RelayCoopFrame::AudioEvent a;
        a.eventId = readU32();
        a.code = reader.Byte();
        if (!reader.valid)
            return DecodeResult::Invalid;
        if (i == 0 && a.eventId == 0 && a.code >= CoopLoopCodeBase)
        {
            frame.loopedFoley = a.code - CoopLoopCodeBase;
            continue;
        }
        frame.audio.push_back(a);
    }

    const size_t statusCount = reader.Byte();
    if (!reader.valid || statusCount > 3)
        return DecodeResult::Invalid;
    frame.plantStatuses.reserve(statusCount);
    for (size_t i = 0; i < statusCount; ++i)
    {
        PlantStatusView::PlantEntry plant{};
        if (!ReadPlantStatus(reader, plant))
            return DecodeResult::Invalid;
        frame.plantStatuses.push_back(std::move(plant));
    }

    data->items.reserve(drawableCount);
    for (size_t i = 0; i < drawableCount; ++i)
    {
        Drawable item;
        if (!ReadDrawable(reader, item, frame.intro.has_value()))
            return DecodeResult::Invalid;
        item.entityFlags = reader.Byte();
        if (item.entityFlags & 1)
        {
            item.entityId = readU32();
            item.animKey = reader.Word();
        }
        if (!reader.valid)
            return DecodeResult::Invalid;
        if (item.kind == Kind::Animation && item.type == REANIM_READYSETPLANT)
            frame.readySetPlant = true;
        if (item.kind != Kind::RetiredReflectedFrost)
            data->items.push_back(std::move(item));
    }
    if (!reader.valid || !reader.remaining.empty())
        return DecodeResult::Invalid;

    frame.render = std::move(data);
    outFrame = std::move(frame);
    return DecodeResult::Success;
}

void DrawCoop(
    LawnApp& app,
    Graphics* graphics,
    const CoopFrame* prevFrame,
    const CoopFrame& currFrame,
    uint64_t nowMs,
    double renderDelayMs,
    RelayCoopFrame::FrameMatchCache& cache,
    bool* outClamped)
{
    if (!currFrame.render)
        return;

    if (outClamped)
        *outClamped = false;

    const auto& currData = *currFrame.render;
    Graphics lawn(*graphics);
    lawn.ClipRect(0, 0, BOARD_WIDTH, BOARD_HEIGHT);
    lawn.SetLinearBlend(true);

    auto* display = app.mGLInterface.get();
    const bool panoramic = display && display->HasPanoramicViewport() &&
        graphics->mDestImage == display->GetScreenImage();
    const auto drawFrame = [&](const std::vector<Drawable>& items, float alpha)
    {
        Graphics world(lawn);
        std::optional<GLInterface::ScopedScreenClip> worldClip;
        if (panoramic)
        {
            worldClip.emplace(*display, nullptr);
            world.mClipRect = display->GetLogicalViewport();
            world.mAllowWideScreenEffects = true;
        }
        if (currFrame.intro)
        {
            int x = currFrame.intro->boardX;
            if (prevFrame && prevFrame->intro && prevFrame->boardEpoch == currFrame.boardEpoch)
                x = static_cast<int>(std::lround(std::lerp(static_cast<float>(prevFrame->intro->boardX),
                    static_cast<float>(x), std::min(alpha, 1.0f))));
            world.Translate(panoramic ? display->GetPanoramicCameraX(x) : x, 0);
        }
        const FrameBlend blend{cache.prevIndexForCurr.empty() ? nullptr : &prevFrame->render->items, cache, alpha};
        DrawRenderDataFrame(blend, app, world, currFrame.background, currData.poolCounter,
            currData.environment, items, panoramic, currFrame.intro.has_value());
        worldClip.reset();
        if (currFrame.intro)
            CutScene::DrawMutatorReveal(&lawn, app, currFrame.intro->revealTick, currFrame.intro->revealCard);
        if (currFrame.intro && currFrame.intro->chooserVisible && !app.mSeedChooserScreen && !app.mCoopStageWidget) Weather::Badge(app, graphics);
        if (currFrame.readySetPlant)
        {
            for (const auto& item : items)
            {
                if (item.kind != Kind::Animation || item.type != REANIM_READYSETPLANT)
                    continue;
                if (auto* animation = gRendererCache.Get(item.type))
                    DrawAnimation(app, &lawn, item, *animation, item);
                break;
            }
        }
        for (const auto& item : items)
            if (item.kind == Kind::Animation && item.type == REANIM_FINAL_WAVE)
                if (auto* animation = gRendererCache.Get(item.type))
                    DrawAnimation(app, &lawn, item, *animation, item);
    };

    if (!prevFrame || !prevFrame->render || prevFrame->boardEpoch != currFrame.boardEpoch ||
        prevFrame->background != currFrame.background ||
        currFrame.playbackMs <= prevFrame->playbackMs)
    {
        cache.Clear();
        BattleLightingFrame::RemoteInstance().Reset();
        drawFrame(currData.items, 1.0f);
        return;
    }

    const double target = static_cast<double>(nowMs) - renderDelayMs;
    const double alpha = RelayCoopFrame::PlaybackClock::Alpha(prevFrame->playbackMs, currFrame.playbackMs, target);
    if (outClamped)
        *outClamped = target > std::lerp(prevFrame->playbackMs, currFrame.playbackMs, alpha) + 0.001;
    cache.Match(currFrame.boardEpoch, prevFrame->frameSeq, currFrame.frameSeq,
        prevFrame->render->items, currData.items, [](const Drawable& item) -> uint64_t {
            if (!item.entityId)
                return 0;
            return (static_cast<uint64_t>(item.entityId) << 16) |
                (static_cast<uint64_t>(item.kind) << 8) | item.type;
        });
    drawFrame(currData.items, static_cast<float>(alpha));
}

void ResetSpectatorVisuals()
{
    gRendererCache.widescreenBush.Reset();
    gRendererCache.lastBushTickMs = 0;
    BattleLightingFrame::RemoteInstance().Reset();
}

void ResetRendererCache()
{
    gRendererCache.Reset();
    RelaySyncV2::ResetReplicaRendererCache();
    BattleLightingFrame::RemoteInstance().Reset();
}

void SyncCoopLoopingAudio(LawnApp& app, uint8_t mask)
{
    if (!app.mSoundSystem)
        return;
    for (size_t i = 0; i < std::size(CoopLoopedFoley); ++i)
    {
        const auto type = CoopLoopedFoley[i];
        const bool playing = app.mSoundSystem->IsFoleyPlaying(type);
        const bool wanted = (mask & (1u << i)) != 0;
        if (wanted && !playing)
            app.mSoundSystem->PlayFoley(type);
        else if (!wanted && playing)
            app.mSoundSystem->StopFoleyImmediately(type);
    }
}
}
