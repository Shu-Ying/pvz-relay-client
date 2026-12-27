#pragma once
#include "ActiveGameConfig.h"
#include "Lawn/ZombieSpawn.h"

class Board;
class Zombie;
struct IceShroomCast;
namespace Sexy { class Graphics; }

namespace EgyptSandstormSystem
{
enum Phase { Warning, FlightActive, FlightOutro };
struct Visual
{
	Phase phase;
	ZombieID id;
	int row, remaining;
	float x, y;
};
// Headless simulations may supply an entity factory without a graphics context.
using SpawnFactory = Zombie* (*)(Board&, const ZombieSpawn&, int row, int wave);
struct Plan
{
	SpawnFactory spawn = nullptr;
	ActiveGameConfig::StormTier tier{};
	uint64_t seed = 0;
	int left = 0, wave = 0;
	bool steel = false, started = false;
};
bool IsActiveOnBoard(const Board&);
bool Eligible(ZombieType, const ActiveGameConfig::StormTier&, bool explorerAvailable);
int LandingColumn(uint64_t& seed, bool explorer);
Plan Begin(Board&, int sequence, bool flag, bool endless);
bool Intercept(Board&, Plan&, const ZombieSpawn&);
bool TriggerImmediateSandstorm(Board&);
bool HasLooseVisuals(const Board&);
bool HasPendingWarnings(const Board&);
void Reset(const Board&);
void Update(Board&);
bool UpdateFlight(Zombie&);
bool Flying(const Zombie&);
bool TargetableAtEdge(const Zombie&);
float Velocity(const Zombie&);
void Remove(Zombie&);
std::vector<ZombieID> HandleBloverCounter(Board&);
void HandleIceShroomCounter(Board&, const IceShroomCast&);
std::vector<Visual> Snapshot(const Board&);
// A missing device is transient. Cache only an actual load failure on this device and pack.
struct RenderFailure
{
	uint64_t fingerprint = 0;
	const void* device = nullptr;
	bool Blocks(uint64_t current, const void* context) const
	{
		return context && context == device && current == fingerprint;
	}
};
void ReleaseRenderCache();
void BeforeMapReload();
bool Ready();
void DrawLayer(Sexy::Graphics&, Phase, int ticks, float x, float y, bool front);
void DrawLoose(Board&, Sexy::Graphics&);
void DrawBound(Zombie&, Sexy::Graphics&, bool front);
}
