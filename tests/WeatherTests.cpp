#include "Lawn/System/PoolSurface.h"
#include "Lawn/System/WeatherOverlaySystem.h"
#include "Lawn/System/LawnWeatherHud.h"
#include "Lawn/System/PlantElements.h"
#include "Lawn/System/ElectricDamage.h"
#include "Lawn/System/Explorer.h"
#include <cassert>
#include <vector>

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
static_assert(IsNightBackground(BACKGROUND_2_NIGHT) && IsNightBackground(BACKGROUND_4_FOG) && IsNightBackground(BACKGROUND_6_BOSS));
static_assert(!IsNightBackground(BACKGROUND_1_DAY) && !IsNightBackground(BACKGROUND_3_POOL) && !IsNightBackground(BACKGROUND_5_ROOF));

constexpr bool LandFrostTintPolicy()
{
	const auto dayLight0 = LandFrostTint(Kind::LightSnow, 0, false, false);
	const auto dayLight30 = LandFrostTint(Kind::LightSnow, 30, false, false);
	const auto dayHeavy30 = LandFrostTint(Kind::HeavySnow, 30, false, false);
	if (dayLight0.r != 226 || dayLight0.g != 241 || dayLight0.b != 255 || dayLight0.a != 18) return false;
	if (dayLight30.a != 48 || dayHeavy30.a != 78) return false;

	const auto nightFullLight = LandFrostTint(Kind::LightSnow, 30, true, true);
	const auto nightFullHeavy = LandFrostTint(Kind::HeavySnow, 30, true, true);
	if (nightFullLight.r != 149 || nightFullLight.g != 172 || nightFullLight.b != 202) return false;
	if (nightFullLight.a != 28 || nightFullHeavy.a != 42) return false;
	if (nightFullLight.a >= dayLight30.a || nightFullHeavy.a >= dayHeavy30.a) return false;

	const auto nightLowLight = LandFrostTint(Kind::LightSnow, 30, true, false);
	const auto nightLowHeavy = LandFrostTint(Kind::HeavySnow, 30, true, false);
	if (nightLowLight.r != 118 || nightLowLight.g != 140 || nightLowLight.b != 172) return false;
	if (!(nightLowLight.b > nightLowLight.g && nightLowLight.g > nightLowLight.r)) return false;
	if (nightLowLight.a != 20 || nightLowHeavy.a != 30) return false;
	if (nightLowLight.a > nightFullLight.a || nightLowHeavy.a > nightFullHeavy.a) return false;

	const auto negClamp = LandFrostTint(Kind::HeavySnow, -5, true, true);
	const auto zeroClamp = LandFrostTint(Kind::HeavySnow, 0, true, true);
	const auto highClamp = LandFrostTint(Kind::HeavySnow, 999, true, true);
	return negClamp.a == zeroClamp.a && highClamp.a == nightFullHeavy.a;
}
static_assert(LandFrostTintPolicy());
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

	// Land frost texture feathering: strict Alpha == 0 along all four outer edges (and 1px inner ring),
	// smooth non-hard-step ramp, RGB preservation, and intact daytime interior.
	for (const auto [w, h] : {std::pair{512, 256}, std::pair{128, 128}})
	{
		std::vector<uint32_t> pixels(static_cast<size_t>(w) * static_cast<size_t>(h), 0xFFFFFFFFu);
		FeatherLandFrostPixels(pixels.data(), w, h);
		for (int x = 0; x < w; ++x)
		{
			for (int y : {0, 1, h - 2, h - 1})
				assert((pixels[static_cast<size_t>(y) * w + x] >> 24) == 0u);
		}
		for (int y = 0; y < h; ++y)
		{
			for (int x : {0, 1, w - 2, w - 1})
				assert((pixels[static_cast<size_t>(y) * w + x] >> 24) == 0u);
		}
		for (const uint32_t p : pixels)
			assert((p & 0x00FFFFFFu) == 0x00FFFFFFu);
		const uint32_t centerAlpha = pixels[static_cast<size_t>(h / 2) * w + (w / 2)] >> 24;
		assert(centerAlpha == 255u);
		if (w == 512)
		{
			const uint32_t nearEdgeAlpha = pixels[static_cast<size_t>(h / 2) * w + 4] >> 24;
			assert(nearEdgeAlpha <= 8u);
		}
	}
	std::vector<uint32_t> emptyBuf(4, 0xFFFFFFFFu);
	FeatherLandFrostPixels(nullptr, 512, 256);
	FeatherLandFrostPixels(emptyBuf.data(), 0, 0);

	// LawnWeatherHud SSOT geometry assertions across 4:3 and 16:9 (normal, 11-slot, Glove, 2P Coop, Observer, Zomboss).
	auto verifyScenario = [](const LawnWeatherHud::LayoutInput& in, int cardW, int cardH) {
		const auto res = LawnWeatherHud::ComputeBadgeLayout(in);
		assert(res.valid);
		const Sexy::Rect& b = res.badgeRect;
		assert(b.mWidth >= 34 && b.mHeight >= 24);
		const int visLeft = std::max(in.viewport.mX, in.safe.mX);
		const int visRight = std::min(in.viewport.mX + in.viewport.mWidth, in.safe.mX + in.safe.mWidth);
		const int visTop = std::max(in.viewport.mY, in.safe.mY);
		const int visBottom = std::min(in.viewport.mY + in.viewport.mHeight, in.safe.mY + in.safe.mHeight);
		assert(b.mX >= visLeft && b.mX + b.mWidth <= visRight);
		assert(b.mY >= visTop && b.mY + b.mHeight <= visBottom);
		assert(!LawnWeatherHud::RectsOverlap(b, LawnWeatherHud::PlantableLawnCoreRect(in.hasPool)));
		for (int i = 0; i < in.obstacleCount; ++i)
			assert(!LawnWeatherHud::RectsOverlap(b, in.obstacles[static_cast<size_t>(i)]));

		const Sexy::Rect tip = LawnWeatherHud::ComputeTooltipRect(b, in.viewport, in.safe, cardW, cardH);
		assert(tip.mWidth >= 120 && tip.mHeight >= 48);
		assert(tip.mX >= visLeft && tip.mX + tip.mWidth <= visRight);
		assert(tip.mY >= visTop && tip.mY + tip.mHeight <= visBottom);
		assert(!LawnWeatherHud::RectsOverlap(b, tip));
	};

	const Sexy::Rect vp43(0, 0, 800, 600);
	const Sexy::Rect vp169(-133, 0, 1066, 600);
	const Sexy::Rect safe169Notch(-85, 0, 970, 600);

	// 1) 4:3 1P 10-slot (no glove) + Menu + Augments + Chat + Progress
	{
		LawnWeatherHud::LayoutInput in{};
		in.viewport = vp43; in.safe = vp43; in.rightAnchorX = 798; in.topBelowY = 42; in.preferredWidth = 84;
		in.AddObstacle({10, 0, 599, 87});   // 10-slot SeedBank
		in.AddObstacle({609, 0, 70, 72});   // Shovel
		in.AddObstacle({681, -10, 117, 46}); // Menu
		in.AddObstacle({694, 76, 104, 46});  // Augments
		in.AddObstacle({10, 542, 48, 48});   // Chat
		in.AddObstacle({600, 568, 200, 32}); // Progress
		verifyScenario(in, 300, 96);
	}
	// 2) 4:3 1P 11-slot Universal Pocket + Glove + pushed Menu/Augments + Zomboss + 3 Avatars
	{
		LawnWeatherHud::LayoutInput in{};
		in.viewport = vp43; in.safe = vp43; in.rightAnchorX = 798; in.topBelowY = 42; in.preferredWidth = 92;
		in.AddObstacle({10, 0, 650, 87});    // 11-slot SeedBank
		in.AddObstacle({660, 0, 70, 72});    // Shovel
		in.AddObstacle({730, 0, 70, 72});    // Super Glove
		in.AddObstacle({681, 76, 117, 46});  // Menu pushed down
		in.AddObstacle({694, 128, 104, 46}); // Augments pushed down
		in.AddObstacle({755, 110, 45, 452}); // Zomboss vertical bar
		in.AddObstacle({6, 110, 34, 34});    // Avatar 1
		in.AddObstacle({6, 152, 34, 34});    // Avatar 2
		in.AddObstacle({6, 194, 34, 34});    // Avatar 3
		in.AddObstacle({10, 542, 48, 48});   // Chat
		in.AddObstacle({600, 568, 200, 32}); // Progress
		verifyScenario(in, 320, 110);
	}
	// 3) 4:3 2P Coop dual top bar (End=718) + Menu + Augments + English long label (104px)
	{
		LawnWeatherHud::LayoutInput in{};
		in.viewport = vp43; in.safe = vp43; in.rightAnchorX = 798; in.topBelowY = 42; in.preferredWidth = 104;
		in.AddObstacle({12, 0, 706, 87});    // Dual top bar up to X=718
		in.AddObstacle({730, -10, 68, 46});  // 2P Menu
		in.AddObstacle({694, 76, 104, 46});  // Augments
		in.AddObstacle({10, 542, 48, 48});   // Chat
		in.AddObstacle({600, 550, 200, 50}); // Progress
		verifyScenario(in, 300, 96);
	}
	// 4) 16:9 widescreen (with mobile notch safe inset) 1P 11-slot + Glove + Menu + Augments + Test + Zomboss
	{
		LawnWeatherHud::LayoutInput in{};
		in.viewport = vp169; in.safe = safe169Notch; in.rightAnchorX = 917; in.topBelowY = 42; in.preferredWidth = 96;
		in.AddObstacle({-90, 0, 650, 87});   // 11-slot shifted
		in.AddObstacle({560, 0, 70, 72});    // Shovel
		in.AddObstacle({630, 0, 70, 72});    // Glove
		in.AddObstacle({800, -10, 117, 46}); // Menu
		in.AddObstacle({813, 76, 104, 46});  // Augments
		in.AddObstacle({813, 128, 104, 46}); // Test
		in.AddObstacle({755, 110, 45, 452}); // Zomboss
		verifyScenario(in, 320, 110);
	}
	// 5) 4:3 & 16:9 Out-of-room /spectate Observer (Leave Room Y=8..46, StatusBar Y=90..120)
	for (const auto& [vp, safe, rightX] : {
		std::tuple{vp43, vp43, 784},
		std::tuple{vp169, safe169Notch, 869}})
	{
		LawnWeatherHud::LayoutInput in{};
		in.viewport = vp; in.safe = safe; in.rightAnchorX = rightX; in.topBelowY = 50; in.preferredWidth = 84;
		in.AddObstacle({10, 0, 599, 87});
		in.AddObstacle({609, 0, 70, 72});
		in.AddObstacle({rightX - 124, 8, 124, 38}); // Leave Room
		in.AddObstacle({120, 90, 432, 30});          // Status bar
		in.AddObstacle({600, 568, 200, 32});
		verifyScenario(in, 300, 96);
	}
	// 6) 4:3 & 16:9 Score mode with bottom collapsible tomb dock + tab (Y=536..600)
	for (const auto& [vp, safe, rightX, shift] : {
		std::tuple{vp43, vp43, 798, 0},
		std::tuple{vp169, safe169Notch, 917, -100}})
	{
		LawnWeatherHud::LayoutInput in{};
		in.viewport = vp; in.safe = safe; in.rightAnchorX = rightX; in.topBelowY = 42; in.preferredWidth = 92;
		in.AddObstacle({10 + shift, 0, 650, 87});
		in.AddObstacle({660 + shift, 0, 70, 72});
		in.AddObstacle({730 + shift, 0, 70, 72});
		in.AddObstacle({rightX - 117, shift == 0 ? 76 : -10, 117, 46});
		in.AddObstacle({rightX - 104, shift == 0 ? 128 : 76, 104, 46});
		in.AddObstacle({210, 536, 380, 64}); // Score collapsible tomb dock + tab
		in.AddObstacle({10, 542, 48, 48});
		verifyScenario(in, 320, 110);
	}
	// 7) 4:3 & 16:9 In-room Spectate (Watching banner + Gift + Return + bottom Gift Bank)
	for (const auto& [vp, safe, rightX] : {
		std::tuple{vp43, vp43, 798},
		std::tuple{vp169, safe169Notch, 917}})
	{
		LawnWeatherHud::LayoutInput in{};
		in.viewport = vp; in.safe = safe; in.rightAnchorX = rightX; in.topBelowY = 42; in.preferredWidth = 88;
		in.AddObstacle({10, 0, 599, 87});
		in.AddObstacle({120, 89, 432, 30});          // Watching banner
		in.AddObstacle({rightX - 104, 76, 104, 46}); // Augments
		in.AddObstacle({rightX - 222, 76, 112, 64}); // Gift
		in.AddObstacle({650, 535, 138, 46});         // Return
		in.AddObstacle({180, 508, 390, 87});         // Bottom Gift Bank
		in.AddObstacle({10, 542, 48, 48});
		verifyScenario(in, 300, 96);
	}
}
