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

	// =========================================================================
	// Weather Onset 40s, 1/4 Sky Sun Matrix, Blover 25s Anti-Refresh, 2x Thaw,
	// SyncV2 4-bit Phase Quantization, and Style B HUD POT Texture Tests
	// =========================================================================
	{
		// 1) Sky sun interval matrix (Day/Night x Clear/Precip; Night+Precip capped at 4x, never 8x).
		static_assert(SkySunIntervalMultiplier(false, false, 4) == 1);
		static_assert(SkySunIntervalMultiplier(true, false, 4) == 2);
		static_assert(SkySunIntervalMultiplier(false, true, 4) == 4);
		static_assert(SkySunIntervalMultiplier(true, true, 4) == 4);
		assert(RescaleSunCountdown(3600, 4, 1) == 900);
		assert(RescaleSunCountdown(900, 1, 4) == 3600);
		assert(RescaleSunCountdown(2000, 4, 2) == 1000);
		assert(RescaleSunCountdown(1, 4, 1) == 1);
		assert(RescaleSunCountdown(0, 4, 1) == 0);

		// 2) Opening 40s clear buffer (Race) & 0s (Score) + Score Prep Fog suppression.
		for (auto k : {Kind::Rain, Kind::AcidRain, Kind::LightSnow, Kind::HeavySnow, Kind::Fog})
		{
			PhaseMachine pm;
			pm.StartBattle(k, 40, false);
			assert(pm.phase == Phase::OnsetClear && pm.phaseTicks == 4000 && pm.phaseTotalTicks == 4000);
			assert(pm.ComputeVisual(k, false).density == 0.0f);
			// Score Prep: precipitation shows preview (density=1), Fog strictly suppressed (density=0).
			assert(pm.ComputeVisual(k, true).density == (Precipitation(k) ? 1.0f : 0.0f));

			// Blover during OnsetClear MUST NOT trigger clear or extend 40s.
			assert(!pm.TryBloverClear(k, 25));
			assert(pm.phase == Phase::OnsetClear && pm.phaseTicks == 4000);

			// Step 3999 ticks -> still OnsetClear; 4000th tick -> Active + fade-in starts at 0.
			for (int t = 0; t < 3999; ++t) assert(!pm.Step(k));
			assert(pm.phase == Phase::OnsetClear && pm.phaseTicks == 1);
			assert(pm.Step(k));
			assert(pm.phase == Phase::Active && pm.fadeInTicks == 0);
			assert(pm.ComputeVisual(k, false).density == 0.0f);

			// Immediate Blover right as fade-in begins MUST succeed -> BloverCleared (25s) + sweep-out!
			assert(pm.TryBloverClear(k, 25));
			assert(pm.phase == Phase::BloverCleared && pm.phaseTicks == 2500 && pm.blowOutTicks == kBlowOutTicks);
			const auto sweepVis = pm.ComputeVisual(k, false);
			assert(sweepVis.sweepingOut && sweepVis.density == 1.0f && sweepVis.gustProgress == 0.0f);

			// Advance 50 ticks (0.5s into sweep) and attempt repeat Blover -> MUST NOT refresh!
			for (int t = 0; t < 50; ++t) assert(!pm.Step(k));
			assert(pm.phaseTicks == 2450 && pm.blowOutTicks == 50);
			const auto midSweep = pm.ComputeVisual(k, false);
			assert(midSweep.sweepingOut && midSweep.gustProgress > 0.49f && midSweep.density < 0.30f);
			assert(!pm.TryBloverClear(k, 25));
			assert(pm.phase == Phase::BloverCleared && pm.phaseTicks == 2450);

			// Finish remaining 2450 ticks -> returns to Active and allows Blover again!
			for (int t = 0; t < 2449; ++t) assert(!pm.Step(k));
			assert(pm.Step(k));
			assert(pm.phase == Phase::Active && pm.fadeInTicks == 0);
			assert(pm.TryBloverClear(k, 25));
			assert(pm.phase == Phase::BloverCleared && pm.phaseTicks == 2500);

			// Score mode (0s delay): starts Active immediately.
			PhaseMachine scorePm;
			scorePm.StartBattle(k, 0, Precipitation(k));
			assert(scorePm.phase == Phase::Active);
			assert(scorePm.ComputeVisual(k, false).density == (Precipitation(k) ? 1.0f : 0.0f));
		}

		// Clear weather never enters OnsetClear or BloverCleared.
		{
			PhaseMachine clearPm;
			clearPm.StartBattle(Kind::Clear, 40, false);
			assert(clearPm.phase == Phase::Active && clearPm.phaseTicks == 0);
			assert(!clearPm.TryBloverClear(Kind::Clear, 25));
			assert(clearPm.AdvanceSandbox(Kind::Clear, 25) == Phase::Active);
		}

		// Sandbox AdvanceSandbox cycle: OnsetClear -> Active -> BloverCleared -> Active.
		{
			PhaseMachine sb;
			sb.StartBattle(Kind::AcidRain, 40, false);
			assert(sb.phase == Phase::OnsetClear);
			assert(sb.AdvanceSandbox(Kind::AcidRain, 25) == Phase::Active);
			assert(sb.fadeInTicks == 0);
			assert(sb.AdvanceSandbox(Kind::AcidRain, 25) == Phase::BloverCleared);
			assert(sb.phaseTicks == 2500 && sb.blowOutTicks == kBlowOutTicks);
			assert(sb.AdvanceSandbox(Kind::AcidRain, 25) == Phase::Active);
			assert(sb.fadeInTicks == 0);
		}

		// 3) Plant ice gauge non-snow 2.0s delay + 10%/s decay & Blover 2x thaw.
		{
			PlantElements pe;
			pe.Add(ElementType::Ice, 5000); // 50% gauge, decayTicks=200
			assert(pe.slot.gaugeBp == 5000 && pe.slot.decayTicks == 200);
			for (int t = 0; t < 200; ++t) pe.Advance(10, 1);
			assert(pe.slot.gaugeBp == 5000 && pe.slot.decayTicks == 0);
			for (int t = 0; t < 100; ++t) pe.Advance(10, 1); // 1.0s at 10 bp/tick = -10%
			assert(pe.slot.gaugeBp == 4000);
			for (int t = 0; t < 400; ++t) pe.Advance(10, 1); // 4.0s -> reaches 0 & None
			assert(pe.slot.gaugeBp == 0 && pe.slot.type == ElementType::None);

			// Full freeze (200 ticks): thaws in exactly 100 ticks at 2x speed, then enters Fatigue (500 ticks).
			PlantElements frozen;
			frozen.Add(ElementType::Ice, ZombieElementComponent::FullGauge);
			assert(frozen.slot.IsActive(ElementType::Ice) && frozen.slot.ticks == 200);
			for (int t = 0; t < 99; ++t) frozen.Advance(10, 2);
			assert(frozen.slot.IsActive(ElementType::Ice) && frozen.slot.ticks == 2);
			frozen.Advance(10, 2);
			assert(!frozen.slot.IsActive(ElementType::Ice) && frozen.iceFatigue == ZombieElementComponent::FatigueDuration);

			// Odd remaining ticks (1 tick left) at 2x speed never underflows.
			PlantElements oddFrozen;
			oddFrozen.Add(ElementType::Ice, ZombieElementComponent::FullGauge);
			oddFrozen.slot.ticks = 1;
			oddFrozen.Advance(10, 2);
			assert(!oddFrozen.slot.IsActive(ElementType::Ice) && oddFrozen.slot.ticks == 0 &&
				oddFrozen.iceFatigue == ZombieElementComponent::FatigueDuration);

			// Active Fire burn is NOT accelerated by iceThawSteps=2.
			PlantElements burning;
			burning.Add(ElementType::Fire, ZombieElementComponent::FullGauge, 400);
			burning.Advance(10, 2);
			assert(burning.slot.IsActive(ElementType::Fire) && burning.slot.ticks == ZombieElementComponent::FireDuration - 1);
		}

		// 4) SyncV2 4-bit phase code packing/unpacking (bits 12..15 of snow_slide_columns).
		{
			assert(EncodeSyncPhaseCode(Kind::Clear, Phase::OnsetClear, 4000, 4000) == 0u);
			assert(EncodeSyncPhaseCode(Kind::Rain, Phase::Active, 0, 0) == 0u);
			assert(EncodeSyncPhaseCode(Kind::Rain, Phase::OnsetClear, 4000, 4000) == 8u);
			assert(EncodeSyncPhaseCode(Kind::Rain, Phase::OnsetClear, 500, 4000) == 1u);
			assert(EncodeSyncPhaseCode(Kind::Fog, Phase::BloverCleared, 2500, 2500) == 15u);
			assert(EncodeSyncPhaseCode(Kind::Fog, Phase::BloverCleared, 1, 2500) == 9u);

			for (uint8_t code = 0; code < 16; ++code)
			{
				const auto dec = DecodeSyncPhaseCode(code);
				assert(dec.code == code);
				if (code == 0) assert(dec.phase == Phase::Active);
				else if (code <= 8) assert(dec.phase == Phase::OnsetClear && dec.minRatio < dec.maxRatio);
				else assert(dec.phase == Phase::BloverCleared && dec.minRatio < dec.maxRatio);

				const uint16_t packed = PackSnowSlideWeatherBits(0x0155u, Kind::HeavySnow, code);
				assert((packed & 0x01FFu) == 0x0155u);
				assert(Decode((packed >> 9) & 0x7u) == Kind::HeavySnow);
				assert(UnpackSyncPhaseCode(packed) == code);
			}
		}

		// 5) Style B HUD pure rules & POT procedural textures.
		{
			static_assert((LawnWeatherHud::kBarTexWidth & (LawnWeatherHud::kBarTexWidth - 1)) == 0);
			static_assert((LawnWeatherHud::kBarTexHeight & (LawnWeatherHud::kBarTexHeight - 1)) == 0);
			static_assert((LawnWeatherHud::kRingTexSize & (LawnWeatherHud::kRingTexSize - 1)) == 0);
			static_assert(!LawnWeatherHud::ShouldShowProgressBar(Kind::Clear, Phase::Active, false));
			static_assert(!LawnWeatherHud::ShouldShowProgressBar(Kind::AcidRain, Phase::Active, false));
			static_assert(!LawnWeatherHud::ShouldShowProgressBar(Kind::AcidRain, Phase::OnsetClear, true));
			static_assert(LawnWeatherHud::ShouldShowProgressBar(Kind::AcidRain, Phase::OnsetClear, false));
			static_assert(LawnWeatherHud::ShouldShowProgressBar(Kind::AcidRain, Phase::BloverCleared, false));
			// Koujing 2: OnsetClear keeps target icon, BloverCleared switches to Clear icon.
			static_assert(LawnWeatherHud::DisplayIconKind(Kind::AcidRain, Phase::OnsetClear) == Kind::AcidRain);
			static_assert(LawnWeatherHud::DisplayIconKind(Kind::AcidRain, Phase::BloverCleared) == Kind::Clear);
			static_assert(LawnWeatherHud::DisplayIconKind(Kind::HeavySnow, Phase::Active) == Kind::HeavySnow);
			static_assert(LawnWeatherHud::ProgressBarArgb(Phase::OnsetClear) == 0xFFF5D76Eu);
			static_assert(LawnWeatherHud::ProgressBarArgb(Phase::BloverCleared) == 0xFF4EE0B8u);

			std::vector<uint32_t> barPx(LawnWeatherHud::kBarTexWidth * LawnWeatherHud::kBarTexHeight, 0);
			LawnWeatherHud::FillPillBarPixels(barPx.data(), LawnWeatherHud::kBarTexWidth, LawnWeatherHud::kBarTexHeight);
			assert((barPx[0] >> 24) == 0u); // rounded corner transparent
			assert((barPx[(LawnWeatherHud::kBarTexHeight / 2) * LawnWeatherHud::kBarTexWidth + (LawnWeatherHud::kBarTexWidth / 2)] >> 24) == 255u);
			for (uint32_t px : barPx) assert((px & 0x00FFFFFFu) == 0x00FFFFFFu);

			std::vector<uint32_t> ringPx(LawnWeatherHud::kRingTexSize * LawnWeatherHud::kRingTexSize, 0);
			LawnWeatherHud::FillRingBandPixels(ringPx.data(), LawnWeatherHud::kRingTexSize);
			assert((ringPx[(LawnWeatherHud::kRingTexSize / 2) * LawnWeatherHud::kRingTexSize] >> 24) == 255u);
			assert((ringPx[0] >> 24) < 64u); // soft outer edge
			for (uint32_t px : ringPx) assert((px & 0x00FFFFFFu) == 0x00FFFFFFu);
		}
	}
}
