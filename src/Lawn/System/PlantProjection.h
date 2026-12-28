#pragma once

#include "BattleLighting.h"
#include "PvzpLib/Reanimator.h"
#include "SexyAppFramework/misc/Rect.h"
#include <functional>
#include <array>

// Built and consumed within one backdrop pass. Draw callbacks borrow the current rigs.
class PlantProjectionScene
{
public:
	using DrawRig = std::function<void(Sexy::Graphics&, const ReanimProjection&)>;
	void Add(SeedType seed, int row, float x, float y, float heightOffset, bool water, DrawRig draw);
	explicit PlantProjectionScene(const BattleLightingFrame& lights) : emitters(lights) {}
	static bool OverWater(float x, float y, bool fullPool);
	static bool ShotOverWater(ProjectileType type, float x, float shadowY, bool fullPool);
	void AddLily(float x, float y, int col, int row) { lilies.push_back({x, y, col, row}); }
#ifdef __ANDROID__
	static constexpr int MaxShots = 48, MaxWakes = 16, MaxSwimmers = 4;
#else
	static constexpr int MaxShots = 96, MaxWakes = 32, MaxSwimmers = 8;
#endif
	bool AddShot(ProjectileType type, float x, float shadowY, float z, float vx, bool big, bool blue, bool fullPool);
	bool AddSwimmer(ZombieType kind, int row, float centerX, float waterY, float altitude,
		bool eating, bool fullPool, DrawRig draw);
	bool ShotsFull() const { return shots.size() >= MaxShots; }
	bool WakesFull() const { return wakes.size() >= MaxWakes; }
	size_t SwimmerCount() const { return swimmerCount; }
	std::array<ReanimProjection, 2> GroundShadows(float x, float foot, float transY, bool night) const;
	static Sexy::Rect WaterBand(int index, bool fullPool, int tx, int ty);
	void DrawWater(Sexy::Graphics& g, bool night, bool pool, bool fullPool, bool frozen, uint32_t tick, bool enabled, bool reduced);
	void DrawGround(Sexy::Graphics& g, bool night, bool pool, bool fullPool, bool frozen, bool enabled, bool reduced);
private:
	struct Caster
	{
		int row;
		float x, foot, captureHeight;
		bool water, swimmer;
		DrawRig draw;
	};
	struct Wake { float x, y; };
	struct Shot { ProjectileType type; float x, y, z, vx; bool big, blue; };
	std::vector<Wake> wakes;
	std::vector<Shot> shots;
	size_t swimmerCount = 0;
	void DrawSilhouettes(Sexy::Graphics& g, bool fullPool, uint32_t tick);
	std::vector<Caster> casters;
	struct Lily { float x, y; int col, row; };
	std::vector<Lily> lilies;
	const BattleLightingFrame& emitters;
};
