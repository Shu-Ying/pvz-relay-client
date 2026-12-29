#include "Lawn/System/PoolSurface.h"
#include "Lawn/System/WeatherOverlaySystem.h"
#include "Lawn/System/PlantElements.h"
#include "Lawn/System/ElectricDamage.h"
#include "Lawn/System/Explorer.h"
#include <cassert>

using namespace WeatherOverlaySystem;
static_assert(Speed(-5,0) == .95 && Speed(-7,0) == .93);
static_assert(Speed(-5,12) == 1.064 && Speed(-7,12) == 1.0416);
static_assert(Card(SEED_LILYPAD,true) == SEED_FLOWERPOT && Card(SEED_LILYPAD,false) == SEED_LILYPAD);
static_assert(!Running(true,true,false) && !Running(false,false,false) && Running(true,false,false));
static_assert(Budget(true,true,false,2)==72 && Budget(false,false,false,2)==160);
static_assert(Budget(false,true,false,2)==80 && Budget(true,false,false,2)==140);
static_assert(!Precipitation(Kind::Fog) && !Precipitation(Kind::Clear));
static_assert(Snow(Kind::LightSnow) && Snow(Kind::HeavySnow) && !Snow(Kind::Rain) && !Snow(Kind::AcidRain));
static_assert(Decode(255) == Kind::Clear);
// PoolEffect anchors the logical 720x159 surface at (35,279), not at grid row 2.
constexpr bool FrozenSurfaceBounds()
{
	constexpr auto pool = PoolSurface::Water(false);
	constexpr auto full = PoolSurface::Water(true);
	constexpr auto upper = PoolSurface::Bank(false), lower = PoolSurface::Bank(true);
	if (pool.x != 35 || pool.y != 279 || pool.Right() != 755 || pool.Bottom() != 438 ||
		pool.y < LAWN_YMIN + 2 * 85 || !pool.Contains(754, 437) ||
		pool.Contains(35, 278) || pool.Contains(755, 437) || pool.Contains(754, 438)) return false;
	if (upper.Bottom() > 250 || upper.Bottom() > pool.y || lower.y < 450 || lower.y < pool.Bottom()) return false;
	if (full.x != 0 || full.y != 0 || full.Right() != 800 || full.Bottom() != 600) return false;
	for (int row = 0; row < 6; ++row)
	{
		const int y = LAWN_YMIN + row * 85;
		if (!full.Contains(0, y) || !full.Contains(799, y + 84)) return false;
	}
	return full.Contains(0, 0) && full.Contains(799, 599) && !full.Contains(800, 599) && !full.Contains(799, 600);
}
static_assert(FrozenSurfaceBounds());

constexpr bool RainSheetBounds()
{
	constexpr RainFrame frames[] = {Streaks[0], Streaks[1], Streaks[2], Streaks[3],
		Splashes[0], Splashes[1], Splashes[2], Splashes[3], Ripples[0], Ripples[1], Ripples[2]};
	for (int i = 0; i < 11; ++i)
	{
		const auto a = frames[i];
		if (a.x < 2 || a.y < 2 || a.w <= 0 || a.h <= 0 || a.x + a.w > 510 || a.y + a.h > 510)
			return false;
		for (int j = 0; j < i; ++j)
		{
			const auto b = frames[j];
			if (a.x + a.w + 2 > b.x && b.x + b.w + 2 > a.x &&
				a.y + a.h + 2 > b.y && b.y + b.h + 2 > a.y) return false;
		}
	}
	return true;
}
static_assert(RainSheetBounds());

int main()
{
	SurfaceGrid grid{true, true, false, false};
	for (auto& row : grid.water) row = 0x1ff;
	for (int y = 0; y < 6; ++y)
		for (int x = 0; x < 9; ++x) assert(LiveWater(grid, x, y));
	grid.frozen = true;
	for (int y = 0; y < 6; ++y)
		for (int x = 0; x < 9; ++x) assert(!LiveWater(grid, x, y));
	SurfaceGrid waterway{false, false, false, false};
	waterway.water[3] = 1u << 4;
	assert(LiveWater(waterway, 4, 3) && !LiveWater(waterway, 5, 3));
	for (int y=0; y<6; ++y)
	{
		assert(FrozenRow(true,y));
		assert(FrozenRow(false,y)==(y==2 || y==3));
	}
	for (auto k : {Kind::Rain,Kind::AcidRain,Kind::LightSnow,Kind::HeavySnow})
	{
		assert(Precipitation(k));
		assert(ElectricDamage::Conductivity(0, Wet(k)) == (Snow(k) ? 1.f : 1.25f));
		ExplorerState torch;
		if (Wet(k)) torch.Extinguish();
		assert(torch.lit == Snow(k));
	}
	for (auto seed : {SEED_SEASHROOM,SEED_TANGLEKELP,SEED_LILYPAD})
	{
		assert(ForbiddenAquatic(seed,true,false) && ForbiddenAquatic(seed,true,true));
		assert(ForbiddenAquatic(seed,false,true) && !ForbiddenAquatic(seed,false,false));
	}
	for (auto seed : {SEED_SOLAR_SAGE, SEED_CATTAIL})
	{
		assert(NeedsPot(seed,true,false) && !NeedsPot(seed,true,true));
		assert(!ForbiddenAquatic(seed,true,true) && !NeedsPot(seed,false,false));
	}
	for (auto seed : {SEED_ICEBERG_LETTUCE,SEED_SNOWPEA,SEED_ICESHROOM,SEED_WINTERMELON}) assert(IsIceElementPlant(seed));
	for (auto seed : {SEED_TORCHWOOD,SEED_JALAPENO,SEED_SNAPDRAGON}) assert(IsFireElementPlant(seed));
	int carry=0,total=0;
	for (int i=0;i<10;++i) total+=Damage(333,2,30,carry);
	assert(total==29 && carry==9900);
}
