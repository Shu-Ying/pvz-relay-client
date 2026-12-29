#include "PlantProjection.h"
#include "PoolSurface.h"
#include "WeatherVfx.h"
#include "Resources.h"
#include "Lawn/Projectile.h"
#include "GameConstants.h"
#include "PvzpLib/Reanimator.h"
#include "SexyAppFramework/SexyAppBase.h"
#include "SexyAppFramework/graphics/Graphics.h"
#include "SexyAppFramework/graphics/GLInterface.h"
#include "SexyAppFramework/graphics/GLImage.h"
#include <algorithm>
#include <array>
#include <cmath>

void PlantProjectionScene::Add(SeedType seed, int row, float x, float y, float heightOffset, bool water, DrawRig draw)
{
	switch (seed)
	{
	case SEED_LILYPAD: case SEED_FLOWERPOT: case SEED_SPIKEWEED: case SEED_SPIKEROCK:
	case SEED_PUMPKINSHELL: case SEED_TANGLEKELP: case SEED_POTATOMINE: case SEED_GRAVEBUSTER:
	case SEED_INSTANT_COFFEE: case SEED_COBCANNON:
		return;
	default:
		break;
	}
	const bool small = seed == SEED_PUFFSHROOM || seed == SEED_SUNSHROOM || seed == SEED_SEASHROOM;
	// Reserve headroom for petals and tall crowns before the strip's fade-out.
	const bool tall = seed == SEED_SUNFLOWER || seed == SEED_TWINSUNFLOWER || seed == SEED_TALLNUT ||
		seed == SEED_CACTUS || seed == SEED_UMBRELLA;
	casters.push_back({row, x + 40, y + heightOffset + (small ? 61.0f : 72.0f), tall ? 104.0f : 88.0f, water, false, std::move(draw)});
}

std::array<ReanimProjection, 2> PlantProjectionScene::GroundShadows(float x, float foot, float transY, bool night) const
{
	std::array<ReanimProjection, 2> result{};
	const float pivot = foot + transY;
	if (!night)
	{
		result[0] = {pivot, pivot, -0.36f, -0.25f, 67};
		return result;
	}

	const auto sources = emitters.ShadowLights(x, foot - 38, 245.0f);
	for (int i = 0; i < 2; ++i)
	{
		const auto& source = sources[i];
		if (source.weight <= 0) break;
		const float fade = std::clamp((245.0f - source.distance) / 190.0f, 0.0f, 1.0f);
		int alpha = static_cast<int>(84 * fade * fade * (3 - 2 * fade));
		if (i)
		{
			const float ratio = 0.35f + 0.17f * source.weight / sources[0].weight;
			alpha = std::min(alpha / 2, static_cast<int>(std::lround(result[0].shadowAlpha * ratio)));
		}
		if (alpha < 3) break;
		const float dx = source.dx / source.distance, dy = source.dy / source.distance;
		const float shear = -0.46f * dx;
		const float scale = std::clamp(-0.36f * dy - 0.32f * std::abs(dx), -0.42f, 0.36f);
		result[i] = {pivot, pivot, scale, shear, alpha};
	}
	return result;
}

Sexy::Rect PlantProjectionScene::WaterBand(int i, bool fullPool, int tx, int ty)
{
	if (fullPool)
	{
		const int top = LAWN_YMIN + i * 85 + 87;
		return Sexy::Rect(tx, ty + top, BOARD_WIDTH, std::min(52, BOARD_HEIGHT - top));
	}
	// Far bank, first pool row, then the narrow exposed water below the second lily row.
	constexpr auto basin = PoolSurface::Basin;
	const int top = i == 0 ? basin.y : i == 1 ? 339 : 424;
	return Sexy::Rect(tx + basin.x, ty + top, basin.width, std::min(52, basin.Bottom() - top));
}

bool PlantProjectionScene::OverWater(float x, float y, bool fullPool)
{
	return PoolSurface::Water(fullPool).Contains(x, y);
}

static int ShotCenterOffset(ProjectileType type)
{
	switch (type)
	{
	case PROJECTILE_MELON: case PROJECTILE_WINTERMELON: return 22;
	case PROJECTILE_FIREBALL: return 18;
	case PROJECTILE_SPIKE: case PROJECTILE_PEA: case PROJECTILE_PRIMAL_PEA:
	case PROJECTILE_ZOMBIE_PEA: case PROJECTILE_SNOWPEA: return 14;
	default: return 0;
	}
}

bool PlantProjectionScene::ShotOverWater(ProjectileType type, float x, float shadowY, bool fullPool)
{
	const int offset = ShotCenterOffset(type);
	return offset && OverWater(x + offset, shadowY, fullPool);
}

bool PlantProjectionScene::AddShot(ProjectileType type, float x, float shadowY, float z, float vx,
	bool big, bool blue, bool fullPool)
{
	if (ShotsFull() || !ShotOverWater(type, x, shadowY, fullPool) || !std::isfinite(z)) return false;
	x += ShotCenterOffset(type);
	shots.push_back({type, x, std::min(shadowY + 9, float(PoolSurface::Water(fullPool).Bottom() - 5)), z, vx, big, blue});
	return true;
}

bool PlantProjectionScene::AddSwimmer(ZombieType kind, int row, float centerX, float waterY, float altitude,
	bool eating, bool fullPool, DrawRig draw)
{
	if (WakesFull() || row < 0 || row >= 6 || (!fullPool && row != 2 && row != 3) ||
		kind == ZOMBIE_BOSS || (kind == ZOMBIE_SNORKEL && !eating) || altitude >= 5 || altitude < -70)
		return false;
	const auto band = WaterBand(fullPool ? row : row - 1, fullPool, 0, 0);
	if (!(centerX >= band.mX && centerX < band.mX + band.mWidth && std::abs(waterY - band.mY) <= 30))
		return false;
	// Crowds share a wake rather than stacking many near-white arcs on the same pixels.
	for (const auto& wake : wakes)
		if (std::abs(wake.x - centerX) < 25 && std::abs(wake.y - waterY) < 22)
			return false;
	wakes.push_back({centerX, waterY});
	if (draw && swimmerCount < MaxSwimmers && (kind == ZOMBIE_NORMAL || kind == ZOMBIE_DUCKY_TUBE ||
		kind == ZOMBIE_TRAFFIC_CONE || kind == ZOMBIE_PAIL || kind == ZOMBIE_DOOR || kind == ZOMBIE_FLAG))
	{
		casters.push_back({row, centerX, waterY, 124.0f, true, true, std::move(draw)});
		++swimmerCount;
	}
	return true;
}

void PlantProjectionScene::DrawWater(Sexy::Graphics& g, bool night, bool pool, bool fullPool, bool frozen, uint32_t tick, bool enabled, bool reduced)
{
	const bool reflect = (pool || fullPool) && !frozen;
	auto* display = Sexy::gSexyAppBase ? Sexy::gSexyAppBase->mGLInterface.get() : nullptr;
	const bool project = enabled && !reduced && display && g.mDestImage == display->GetScreenImage();
	if (reflect)
	{
		if (project)
		{
			DrawSilhouettes(g, fullPool, tick);
			emitters.DrawPoolReflections(&g, tick, fullPool);
		}
		WeatherVfx::DrawNightPoolAurora(&g, night, true, false, fullPool, tick, reduced);
		Sexy::Graphics water(g);
		const auto bounds = PoolSurface::Water(fullPool);
		water.ClipRect(bounds.x, bounds.y, bounds.width, bounds.height);
		for (const auto& lily : lilies)
			WeatherVfx::DrawLilyPadRipple(&water, lily.x, lily.y, tick, lily.col, lily.row, night, reduced);
		water.SetColorizeImages(true);
		water.SetFastStretch(false);
		water.SetDrawMode(Sexy::Graphics::DRAWMODE_NORMAL);
		for (const auto& wake : wakes)
			WeatherVfx::DrawSwimmerWake(water, wake.x, wake.y, tick);
	}
	else if (frozen)
		WeatherVfx::DrawNightPoolAurora(&g, night, pool || fullPool, true, fullPool, tick, reduced);
}

void PlantProjectionScene::DrawGround(Sexy::Graphics& g, bool night, bool pool, bool fullPool, bool frozen, bool enabled, bool reduced)
{
	auto* display = Sexy::gSexyAppBase ? Sexy::gSexyAppBase->mGLInterface.get() : nullptr;
	if (!enabled || reduced || !display || g.mDestImage != display->GetScreenImage()) return;
	for (const auto& p : casters)
	{
		if (p.water || (fullPool && !frozen)) continue;

		const auto projections = GroundShadows(p.x, p.foot, g.mTransY, night);
		if (!projections[0].shadowAlpha) continue;
		Sexy::Graphics ground(g);
		ground.SetDrawMode(Sexy::Graphics::DRAWMODE_NORMAL);
		ground.SetColorizeImages(false);
		if (pool && !frozen)
		{
			if (p.row < 2) ground.ClipRect(0, 0, BOARD_WIDTH, PoolSurface::Basin.y);
			else if (p.row > 3) ground.ClipRect(0, PoolSurface::Basin.Bottom(), BOARD_WIDTH, BOARD_HEIGHT - PoolSurface::Basin.Bottom());
		}
		for (const auto& projection : projections)
		{
			if (!projection.shadowAlpha) break;
			Sexy::Graphics layer(ground); // The local rig callback translates its own copy.
			p.draw(layer, projection);
		}
	}
}

void PlantProjectionScene::DrawSilhouettes(Sexy::Graphics& g, bool fullPool, uint32_t tick)
{
	auto* display = Sexy::gSexyAppBase->mGLInterface.get();
	const int tx = static_cast<int>(std::lround(g.mTransX)), ty = static_cast<int>(std::lround(g.mTransY));
	// Pack rows independently so the last 14px of water get as many samples as the upper row.
	const auto water = PoolSurface::Water(fullPool);
	const int top = water.y, height = water.height;
	const auto overPool = [&](const BattleLight& l) {
		return l.category == BattleLightCategory::Sun && l.y >= top - 60 && l.y < top + height &&
			OverWater(l.x, std::max(l.y, float(top)), fullPool);
	};
	const bool moving = !shots.empty() || std::any_of(emitters.Lights().begin(), emitters.Lights().end(), overPool);
	const bool rigs = std::any_of(casters.begin(), casters.end(), [fullPool](const Caster& c) {
		return fullPool || c.water || c.row == 1;
	});
	if (!moving && !rigs) return;
	std::array<Sexy::Rect, 7> rows{};
	const int count = rigs ? (fullPool ? 6 : 3) : 0;
	const int left = water.x;
	for (int i = 0; i < count; ++i)
		rows[i] = WaterBand(i, fullPool, tx, ty);
	if (moving) rows[count] = Sexy::Rect(tx + left, ty + top, water.width, height);
	display->RenderPoolStrip(std::span<const Sexy::Rect>(rows.data(), count + moving), g.mClipRect, tick, moving, [&](int slice) {
		for (const auto& p : casters)
		{
			const int index = fullPool ? p.row : p.row - 1;
			if (index < 0 || index >= count || (!fullPool && !p.water && p.row != 1)) continue;
			Sexy::Graphics strip(g);
			strip.mTransX = -static_cast<float>(left);
			strip.mTransY = 0;
			strip.mClipRect = Sexy::Rect(0, index * slice, rows[index].mWidth, slice);
			strip.SetDrawMode(Sexy::Graphics::DRAWMODE_NORMAL);
			strip.SetColorizeImages(p.swimmer);
			if (p.swimmer) strip.SetColor(Sexy::Color(136, 172, 197, 104));
			strip.SetLinearBlend(true);
			p.draw(strip, {p.foot, index * slice + 0.5f, -(slice - 1) / p.captureHeight, 0, 0});
		}
		if (!moving) return;
		// One extra atlas lane spans the entire pool, including the gaps between the fixed rig rows.
		const int start = count * slice, pixels = 64 - start;
		const float sy = float(pixels - 1) / height;
		auto planeY = [&](float y) { return start + 0.5f + std::clamp(y - top, 0.f, float(height - 1)) * sy; };
		Sexy::Graphics plane(g);
		plane.mTransX = -float(left);
		plane.mTransY = 0;
		plane.mClipRect = Sexy::Rect(0, start, rows[count].mWidth, pixels);
		plane.SetLinearBlend(true);
		plane.SetColorizeImages(true);
		plane.SetDrawMode(Sexy::Graphics::DRAWMODE_NORMAL);
		// Scratch poses reuse definitions, never mutate live attachment transforms.
		Reanimation fire, sun;
		for (const auto& shot : shots)
		{
			const float fade = std::clamp(1.f - std::abs(shot.z) / 340.f, 0.38f, 1.f);
			const float y = planeY(shot.y);
			if (shot.type == PROJECTILE_FIREBALL)
			{
				if (!fire.mDefinition) fire.ReanimationInitializeType(0, 0, REANIM_FIRE_PEA);
				const float sx = (shot.big ? 1.4f : 1.f) * (shot.vx < 0 ? -1 : 1);
				fire.OverrideScale(sx, 1);
				fire.SetPosition(shot.x - sx * Projectile::FirePeaPivotX, -Projectile::FirePeaPivotY);
				fire.mAnimTime = (tick % 25) / 25.f;
				plane.SetColor(shot.blue ? Sexy::Color(92, 188, 255, int(174 * fade)) : Sexy::Color(255, 227, 159, int(174 * fade)));
				fire.DrawProjectedGroup(&plane, {0, y, -std::max(0.05f, sy * std::abs(sx) * 0.46f), 0, 0});
				continue;
			}
			Sexy::Image* image = IMAGE_PROJECTILEPEA;
			switch (shot.type)
			{
			case PROJECTILE_SPIKE: image = IMAGE_PROJECTILECACTUS; break;
			case PROJECTILE_SNOWPEA: image = IMAGE_PROJECTILESNOWPEA; break;
			case PROJECTILE_MELON: image = IMAGE_REANIM_MELONPULT_MELON; break;
			case PROJECTILE_WINTERMELON: image = IMAGE_REANIM_WINTERMELON_PROJECTILE; break;
			default: break;
			}
			if (!image || image->mHeight <= 0) continue;
			SexyMatrix3 m;
			m.LoadIdentity();
			m.m00 = (shot.vx < 0 ? -1.f : 1.f) * (shot.big ? 1.35f : 1.f);
			m.m11 = -std::max(1.4f / image->mHeight, 0.52f * sy * std::abs(m.m00));
			plane.SetColor(Sexy::Color(225, 246, 255, int(158 * fade)));
			plane.DrawImageMatrix(image, m, shot.x, y);
		}
		for (const auto& l : emitters.Lights())
		{
			if (!overPool(l)) continue;
			if (!sun.mDefinition) sun.ReanimationInitializeType(0, 0, REANIM_SUN);
			sun.SetPosition(l.x, 0);
			sun.OverrideScale(l.spriteScale, l.spriteScale);
			sun.mAnimTime = (tick % 100) / 100.f;
			plane.SetColor(Sexy::Color(255, 234, 170, int(std::min(150.f, 860.f * l.intensity))));
			sun.DrawProjectedGroup(&plane, {0, planeY(l.surfaceY), -std::max(0.025f, sy * 0.38f), 0, 0});
		}
	});
}
