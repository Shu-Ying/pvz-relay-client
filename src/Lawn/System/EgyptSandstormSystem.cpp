#include "EgyptSandstormSystem.h"
#include "EgyptGravestoneSystem.h"
#include "ExtensionPlants.h"
#include "MapThemeManager.h"
#include "RelayClient.h"
#include "Lawn/Board.h"
#include "Lawn/Zombie.h"
#include "LawnApp.h"
#include "PvzpLib/Reanimator.h"
#include <SDL3/SDL_video.h>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include "GameConstants.h"
#include "PvzpLib/PvzpCommon.h"
#include "SexyAppFramework/SexyAppBase.h"

// Keep the original armor roll and score snapshot in Board.cpp.
void GrantScoreSteel(Board&, Zombie*, bool);

namespace EgyptSandstormSystem
{
namespace
{
struct Pending
{
	SpawnFactory factory;
	ZombieSpawn spawn;
	int row, col, wave, ticks;
	bool steel;
	enum Counter { None, Wind, Ice } counter = None;
	std::optional<IceShroomCast> deferredIce;
};
struct Flight { int left, duration; float target; };
struct State
{
	int triggers = 0;
	std::vector<Pending> pending;
	std::unordered_map<ZombieID, Flight> flights;
	std::unordered_set<ZombieID> edgeTargetable;
	std::vector<Visual> fading;
};
std::unordered_map<const Board*, State> states;
using EgyptGravestoneSystem::NextRandom;
using namespace ActiveGameConfig;

void Position(Zombie& z, float x)
{
	z.mPosX = x;
	z.mX = static_cast<int>(x);
	z.mPosY = z.GetPosYBasedOnRow(z.mRow);
	z.mY = static_cast<int>(z.mPosY);
	z.mWidescreenSpawnFadeState = 2;
}

void Queue(Board& b, Plan& p, const ZombieSpawn& spawn)
{
	auto& s = states[&b];
	const int row = static_cast<int>(NextRandom(p.seed) % 5);
	s.pending.push_back({p.spawn, spawn, row, LandingColumn(p.seed, spawn.kind == ZOMBIE_EXPLORER),
		p.wave, StormTicks("warningTicks", 135), p.steel, Pending::None, std::nullopt});
	if (!p.started)
	{
		p.started = true;
		++s.triggers;
		b.mApp->PlayExtensionAudio(ExtensionAudio::Slot::Storm);
	}
}

void End(Zombie& z, Pending::Counter counter)
{
	Position(z, std::min(z.mPosX, 780.0f));
	if (z.mZombiePhase == PHASE_NEWSPAPER_READING && z.mShieldHealth <= 0 && !z.IsDeadOrDying())
	{
		z.mZombiePhase = PHASE_NEWSPAPER_MAD;
		z.PickRandomSpeed();
	}
	auto it = states.find(z.mBoard);
	if (it == states.end())
	{
		if (counter == Pending::Wind)
			z.ApplyPlantStun(StormTicks("bloverStunTicks", 150), false);
		return;
	}
	auto& s = it->second;
	const auto id = z.mBoard->ZombieGetID(&z);
	s.flights.erase(id);
	if (counter != Pending::None && z.GetZombieRect().mX > WIDE_BOARD_WIDTH && !z.IsDeadOrDying())
		s.edgeTargetable.insert(id);
	s.fading.push_back({FlightOutro, id, z.mRow, 34, z.mPosX + 40, z.mPosY + 110});
	if (counter == Pending::Wind)
		z.ApplyPlantStun(StormTicks("bloverStunTicks", 150), false);
	z.mApp->PlayExtensionAudio(ExtensionAudio::Slot::StormEnd);
}

// A full DataArray must never consume a pending spawn. Retry next tick.
void Materialize(Board& b, State& s, Pending::Counter counter, std::vector<ZombieID>* landed)
{
	std::erase_if(s.pending, [&](Pending& p) {
		if (counter != Pending::None) p.counter = counter;
		if (p.counter == Pending::None && p.ticks > 0 && --p.ticks > 0) return false;
		if (b.mZombies.mSize + 1 >= b.mZombies.mMaxSize) return false;
		auto* z = p.factory ? p.factory(b, p.spawn, p.row, p.wave) : b.AddZombieInRow(p.spawn, p.row, p.wave);
		if (!z) return false;
		GrantScoreSteel(b, z, p.steel);
		// SpawnZombieWave measured the wave before these entries existed.
		if (p.wave >= 0 && p.wave == b.mCurrentWave - 1 && !b.IsRelayScoreEndless())
		{
			const int hp = z->mBodyHealth + z->mHelmHealth + z->mExtraHelmHealth +
				static_cast<int>(z->mShieldHealth * 0.2f) + z->mFlyingHealth;
			const int baseline = b.mZombieHealthWaveStart;
			if (b.mZombieHealthToNextWave > 0 && baseline > 0)
				b.mZombieHealthToNextWave += static_cast<int>(static_cast<int64_t>(hp) * b.mZombieHealthToNextWave / baseline);
			else if (baseline == 0 && b.mZombieHealthToNextWave == 0 &&
				!(b.mCurrentWave == b.mNumWaves && b.mApp->IsSurvivalMode()) &&
				!(b.IsFlagWave(b.mCurrentWave) && !(b.mApp->IsWallnutBowlingLevel() ||
					b.mApp->mGameMode == GAMEMODE_CHALLENGE_LAST_STAND)))
				b.mZombieHealthToNextWave = static_cast<int>(RandRangeFloat(0.5f, 0.65f) * hp);
			b.mZombieHealthWaveStart += hp;
		}
		const auto id = b.ZombieGetID(z);
		if (p.counter != Pending::None)
		{
			Position(*z, 780);
			End(*z, p.counter);
			// A fresh Ice-shroom cast will visit this zombie in its normal board pass.
			if (p.deferredIce && counter != Pending::Ice)
			{
				const auto cast = *p.deferredIce;
				p.deferredIce.reset();
				b.ApplyDeferredIceShroomHit(*z, cast);
			}
			if (landed) landed->push_back(id);
		}
		else
		{
			Position(*z, 820);
			const int duration = StormTicks("flightTicks", 115);
			s.flights[id] = {duration, duration, static_cast<float>(b.GridToPixelX(p.col, p.row))};
		}
		return true;
	});
}

std::vector<ZombieID> CounterAll(Board& b, Pending::Counter counter)
{
	std::vector<ZombieID> ids;
	auto it = states.find(&b);
	if (it == states.end()) return ids;
	auto& s = it->second;
	for (auto [id, flight] : s.flights) ids.push_back(id);
	for (auto id : ids)
		if (auto* z = b.ZombieTryToGet(id)) End(*z, counter);
		else s.flights.erase(id);
	Materialize(b, s, counter, &ids);
	return ids;
}
}

bool IsActiveOnBoard(const Board& b)
{
	if (!EgyptGravestoneSystem::IsActiveOnBoard(b) || b.IsRelayScorePrep() ||
		!Flag(StormRoot + "enabled", true)) return false;
	const auto* room = b.ActiveRelayRoom();
	return b.mApp->mAugmentTestActive || (room && room->phase == 'P' && room->finish == RelayClient::FinishKind::None);
}

bool Eligible(ZombieType kind, const StormTier& t, bool available)
{
	switch (kind)
	{
	case ZOMBIE_NORMAL: case ZOMBIE_TRAFFIC_CONE: case ZOMBIE_PAIL:
	case ZOMBIE_DOOR: case ZOMBIE_NEWSPAPER: case ZOMBIE_POLEVAULTER: return true;
	case ZOMBIE_FOOTBALL: return t.football;
	case ZOMBIE_EXPLORER: return t.explorer && available;
	default: return false;
	}
}

int LandingColumn(uint64_t& seed, bool explorer)
{
	const auto path = StormRoot + (explorer ? "explorerLandingCol" : "normalLandingCol");
	const int floor = explorer ? 6 : 5;
	const int low = Int(path + "Min", floor, floor, 7);
	const int high = std::max(low, Int(path + "Max", 7, floor, 7));
	return low + static_cast<int>(NextRandom(seed) % (high - low + 1));
}

Plan Begin(Board& b, int sequence, bool flag, bool endless)
{
	Plan p;
	if (!IsActiveOnBoard(b)) return p;
	const auto* room = b.ActiveRelayRoom();
	const bool score = room && room->gameMode == RelayClient::GameMode::Score;
	p.tier = SandstormTier(score, room ? (score ? room->stage.index : room->difficulty) : 1);
	const auto& t = p.tier;
	if ((endless ? sequence % t.interval != 0 : sequence < t.interval) ||
		((!endless || t.limit) && states[&b].triggers >= t.limit)) return p;
	p.seed = EgyptGravestoneSystem::BoardSeed(b) ^ (0xD1342543DE82EF95ULL * sequence);
	if (static_cast<int>(NextRandom(p.seed) % 100) >= (flag ? t.flagChance : t.chance)) return p;
	p.left = t.low + static_cast<int>(NextRandom(p.seed) % (t.high - t.low + 1));
	p.wave = endless ? 0 : sequence - 1;
	p.steel = flag || sequence % 3 == 0;
	return p;
}

bool Intercept(Board& b, Plan& p, const ZombieSpawn& spawn)
{
	if (!p.left || !Eligible(spawn.kind, p.tier, ExtensionPlants::ExplorerAvailable())) return false;
	Queue(b, p, spawn);
	--p.left;
	return true;
}

bool TriggerImmediateSandstorm(Board& b)
{
	if (!IsActiveOnBoard(b) || !b.mApp->mAugmentTestActive) return false;
	Plan p;
	p.seed = EgyptGravestoneSystem::BoardSeed(b) ^ b.mMainCounter;
	p.wave = Zombie::ZOMBIE_WAVE_DEBUG;
	Queue(b, p, {ZOMBIE_NORMAL});
	Queue(b, p, {ExtensionPlants::ExplorerAvailable() ? ZOMBIE_EXPLORER : ZOMBIE_TRAFFIC_CONE});
	if (auto it = states.find(&b); it != states.end()) --it->second.triggers;
	return true;
}

bool HasLooseVisuals(const Board& b)
{
	auto it = states.find(&b);
	return it != states.end() && (!it->second.pending.empty() || !it->second.fading.empty());
}

bool HasPendingWarnings(const Board& b)
{
	auto it = states.find(&b);
	return it != states.end() && !it->second.pending.empty();
}
void Reset(const Board& b) { states.erase(&b); }

bool Flying(const Zombie& z)
{
	auto it = states.find(z.mBoard);
	return it != states.end() && !it->second.flights.empty() &&
		it->second.flights.contains(static_cast<ZombieID>(z.mBoard->mZombies.DataArrayTryGetID(&z)));
}
bool TargetableAtEdge(const Zombie& z)
{
	// The normal hit rectangle starts 36 px to the right of mPosX. At
	// x=780 it still lies outside 800, even after an Ice-shroom landing.
	auto it = states.find(z.mBoard);
	if (it == states.end()) return false;
	const auto id = static_cast<ZombieID>(z.mBoard->mZombies.DataArrayTryGetID(&z));
	return id != ZOMBIEID_NULL && (it->second.flights.contains(id) ||
		it->second.edgeTargetable.contains(id));
}

float Velocity(const Zombie& z)
{
	auto it = states.find(z.mBoard);
	if (it == states.end()) return 0;
	auto f = it->second.flights.find(static_cast<ZombieID>(z.mBoard->mZombies.DataArrayTryGetID(&z)));
	return f == it->second.flights.end() ? 0.0f : (f->second.target - 820.0f) / f->second.duration;
}
void Remove(Zombie& z)
{
	auto it = states.find(z.mBoard);
	if (it == states.end()) return;
	const auto id = static_cast<ZombieID>(z.mBoard->mZombies.DataArrayTryGetID(&z));
	it->second.edgeTargetable.erase(id);
	if (it->second.flights.contains(id)) End(z, Pending::None);
}
std::vector<ZombieID> HandleBloverCounter(Board& b) { return CounterAll(b, Pending::Wind); }
void HandleIceShroomCounter(Board& b, const IceShroomCast& cast)
{
	CounterAll(b, Pending::Ice);
	// Only failed allocations remain. Keep the original owner and damage snapshot.
	if (auto it = states.find(&b); it != states.end())
		for (auto& pending : it->second.pending)
			pending.deferredIce = cast;
}

bool UpdateFlight(Zombie& z)
{
	auto it = states.find(z.mBoard);
	if (it == states.end()) return false;
	auto flight = it->second.flights.find(static_cast<ZombieID>(z.mBoard->mZombies.DataArrayTryGetID(&z)));
	if (flight == it->second.flights.end()) return false;
	if (z.mMindControlled || z.IsDeadOrDying())
	{
		Remove(z);
		return false;
	}
	auto& f = flight->second;
	Position(z, std::lerp(f.target, 820.0f, static_cast<float>(--f.left) / f.duration));
	if (!f.left) End(z, Pending::None);
	return true;
}

void Update(Board& b)
{
	auto it = states.find(&b);
	if (it == states.end()) return;
	auto& s = it->second;
	std::erase_if(s.edgeTargetable, [&b](ZombieID id) {
		auto* z = b.ZombieTryToGet(id);
		return !z || z->IsDeadOrDying() || z->mMindControlled || z->GetZombieRect().mX <= WIDE_BOARD_WIDTH;
	});
	std::erase_if(s.fading, [](Visual& v) { return --v.remaining <= 0; });
	Materialize(b, s, Pending::None, nullptr);
	if ((!s.pending.empty() || !s.flights.empty() || !s.fading.empty()) && b.mMainCounter % 9 == 0 && !Ready())
		for (const auto& v : Snapshot(b))
			b.mApp->AddPvzpParticle(v.x, v.y, RENDER_LAYER_TOP, PARTICLE_DUST_SQUASH);
}

std::vector<Visual> Snapshot(const Board& b)
{
	auto it = states.find(&b);
	if (it == states.end()) return {};
	auto& board = const_cast<Board&>(b);
	const auto& s = it->second;
	auto result = s.fading;
	bool rows[5]{};
	for (const auto& p : s.pending)
		if (!rows[p.row])
		{
			rows[p.row] = true;
			result.push_back({Warning, ZOMBIEID_NULL, p.row, std::max(1,p.ticks), 793,
				static_cast<float>(board.GridToPixelY(8,p.row) + 94)});
		}
	for (const auto& [id,f] : s.flights)
		if (auto* z = board.ZombieTryToGet(id))
			result.push_back({FlightActive, id, z->mRow, f.left, z->mPosX + 40, z->mPosY + 110});
	return result;
}

namespace
{
std::unique_ptr<Reanimation> layers[2];
RenderFailure failure;
constexpr ReanimationType types[] = {REANIM_EGYPT_SANDSTORM_REAR, REANIM_EGYPT_SANDSTORM_TOP};
}

void ReleaseRenderCache()
{
	for (auto& layer : layers) layer.reset();
	failure = {};
}

void BeforeMapReload()
{
	ReleaseRenderCache();
	MapThemeManager::ReleaseTextures();
	// Map definitions contain non-owning pointers into the image registry.
	if (!gReanimatorDefArray) return;
	for (auto type : types)
	{
		if (static_cast<unsigned>(type) >= gReanimatorDefCount) continue;
		auto& definition = gReanimatorDefArray[type];
		if (!definition.mTracks.tracks) continue;
		ReanimationFreeDefinition(&definition);
		definition = {};
	}
}

bool Ready()
{
	if (!gReanimatorDefArray || gReanimatorDefCount <= REANIM_EGYPT_SANDSTORM_TOP ||
		!Sexy::gSexyAppBase || !Sexy::gSexyAppBase->mGLInterface ||
		!MapThemeManager::IsThemeInstalled(MapTheme::AncientEgypt) ||
		MapThemeManager::IsLoadFailed(MapTheme::AncientEgypt)) return false;
	const auto context = SDL_GL_GetCurrentContext();
	if (!context) return false;
	if (failure.device)
	{
		if (failure.Blocks(MapThemeManager::ThemeFingerprint(MapTheme::AncientEgypt), context)) return false;
		ReleaseRenderCache();
	}
	for (auto type : types)
	{
		ReanimatorEnsureDefinitionLoaded(type, false);
		if (!gReanimatorDefArray[type].mTracks.tracks)
		{
			failure = {MapThemeManager::ThemeFingerprint(MapTheme::AncientEgypt), context};
			return false;
		}
	}
	failure = {};
	return true;
}

void DrawLayer(Sexy::Graphics& g, Phase phase, int ticks, float x, float y, bool front)
{
	if (!Ready()) return;
	auto& layer = layers[front];
	const auto type = types[front];
	if (!layer || layer->mDefinition != &gReanimatorDefArray[type])
	{
		layer = std::make_unique<Reanimation>();
		layer->ReanimationInitializeType(x, y, type);
	}
	auto& anim = *layer;
	anim.SetPosition(x, y);
	const int total = phase == Warning ? StormTicks("warningTicks",135) :
		phase == FlightActive ? StormTicks("flightTicks",115) : 34;
	const int frame = std::max(0,total - ticks) * 60 / 100;
	anim.mFrameStart = phase == FlightOutro ? 40 : (phase == Warning && frame < 20 ? 0 : 20);
	// Sample the authored 60 Hz PAM keys exactly. Speed-line tracks contain
	// instantaneous half-turns which must never interpolate across the cut.
	anim.mFrameStart += frame % 20;
	anim.mFrameCount = 1;
	anim.mAnimTime = 0.0f;
	const float scale = phase == Warning ? 0.65f : 1.0f;
	anim.OverrideScale(scale, scale);
	anim.Draw(&g);
}

void DrawLoose(Board& b, Sexy::Graphics& g)
{
	for (const auto& v : Snapshot(b))
		if (v.phase != FlightActive)
			for (bool front : {false,true}) DrawLayer(g,v.phase,v.remaining,v.x,v.y,front);
}

void DrawBound(Zombie& z, Sexy::Graphics& g, bool front)
{
	auto it = states.find(z.mBoard);
	if (it == states.end()) return;
	auto flight = it->second.flights.find(static_cast<ZombieID>(z.mBoard->mZombies.DataArrayTryGetID(&z)));
	if (flight == it->second.flights.end()) return;
	const auto& f = flight->second;
	DrawLayer(g, FlightActive, f.left, z.mPosX + 40, z.mPosY + 110, front);
}
}
