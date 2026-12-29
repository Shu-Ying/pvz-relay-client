#pragma once
#include "ConstEnums.h"
#include <cstdint>
#include <string>

class Board;
class LawnApp;
namespace Sexy { class Graphics; }

namespace WeatherOverlaySystem
{
enum class Kind : uint8_t { Clear, Rain, AcidRain, LightSnow, HeavySnow, Fog };
constexpr Kind Decode(unsigned value) { return value <= 5 ? static_cast<Kind>(value) : Kind::Clear; }
constexpr bool Wet(Kind k) { return k == Kind::Rain || k == Kind::AcidRain; }
constexpr bool Snow(Kind k) { return k == Kind::LightSnow || k == Kind::HeavySnow; }
constexpr bool Precipitation(Kind k) { return Wet(k) || Snow(k); }
constexpr bool FrozenRow(bool full, int row) { return row >= 0 && row < 6 && (full || row == 2 || row == 3); }
constexpr double Speed(int percent, int ice) { return (100 + percent) * (100 + ice) / 10000.0; }
constexpr int Damage(int maxHp, int flat, int bp, int& remainder)
{
	const int64_t scaled = int64_t(maxHp) * bp + remainder;
	remainder = static_cast<int>(scaled % 10000);
	return flat + static_cast<int>(scaled / 10000);
}
constexpr SeedType Card(SeedType seed, bool frozen) { return frozen && seed == SEED_LILYPAD ? SEED_FLOWERPOT : seed; }
constexpr bool ForbiddenAquatic(SeedType seed, bool ice, bool pot)
{
	return (ice || pot) && (seed == SEED_LILYPAD || seed == SEED_TANGLEKELP || seed == SEED_SEASHROOM);
}
constexpr bool NeedsPot(SeedType seed, bool ice, bool pot) { return ice && seed != SEED_FLOWERPOT && !pot; }
constexpr bool Running(bool playing, bool prep, bool finished) { return playing && !prep && !finished; }
constexpr int Budget(bool snow, bool mobile, bool reduced, int lighting)
{
	const int cap = mobile ? (snow ? 72 : 80) : (snow ? 140 : 160);
	return reduced ? cap / 3 : lighting == 2 ? cap : lighting == 1 ? cap * 3 / 4 : cap / 2;
}
double MovementSpeed(Kind kind, bool ice);
std::string SpeedChange(double speed, bool signedValue);
void ReleaseArt();
void CloseBadge();
bool Enabled(const Board& board);
Kind Current(const Board& board);
void Reset(Board& board);
void Cycle(Board& board);
std::string Name(LawnApp& app, Kind kind);
struct RainFrame { int x, y, w, h; };
// Tight alpha bounds on the 512x512 sheet, including detached spray pixels.
inline constexpr RainFrame Streaks[] = {{32,20,61,224}, {161,20,61,223}, {289,22,60,220}, {417,19,61,223}};
inline constexpr RainFrame Splashes[] = {{11,288,106,72}, {139,296,107,66}, {266,297,108,64}, {394,272,107,94}};
inline constexpr RainFrame Ripples[] = {{10,421,139,54}, {170,420,140,55}, {329,419,142,57}};
struct SurfaceGrid
{
	bool pool, full, roof, frozen;
	uint16_t water[6]{}, pots[6]{};
};
constexpr bool LiveWater(const SurfaceGrid& grid, int col, int row)
{
	return !grid.frozen && (grid.water[row] & (1u << col));
}
void Surface(LawnApp& app, Sexy::Graphics* g, Kind kind, int phase, int depth, const SurfaceGrid& grid);
void Air(LawnApp& app, Sexy::Graphics* g, Kind kind, int phase, int depth = 0);
void Dome(LawnApp& app, Sexy::Graphics* g, int x, int y, int phase);
void Badge(LawnApp& app, Sexy::Graphics* g);
bool Click(LawnApp& app, int x, int y);
}
namespace Weather = WeatherOverlaySystem;
