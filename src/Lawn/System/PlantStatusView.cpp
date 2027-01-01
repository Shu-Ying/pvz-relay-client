#include "SolarSageSideTable.h"
#include "PlantStatusView.h"
#include "RelayQuickSunHud.h"
#include "LawnWeatherHud.h"
#include "AttributeResolution.h"
#include "BattleHud.h"
#include "LawnEnvironment.h"
#include "../Widget/RelaySlateUi.h"

#include "../Board.h"
#include "../CursorObject.h"
#include "../Plant.h"
#include "../Projectile.h"
#include "../SeedPacket.h"
#include "../Widget/AlmanacDialog.h"
#include "../Widget/GameButton.h"
#include "../../LawnApp.h"
#include "../../Resources.h"
#include "../../PvzpLib/PvzpStringFile.h"
#include "ActiveGameConfig.h"
#include "PlayerInfo.h"
#include "RelayClient.h"
#include "RelayPerks.h"
#include "RelaySpectatorView.h"
#include "widget/WidgetManager.h"
#include "graphics/GLImage.h"
#include "graphics/GLInterface.h"
#include "graphics/Image.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <memory>
#include <tuple>
#include <unordered_map>
#include <utility>

namespace PlantStatusView
{
static_assert(MaxPlants == MAX_GRID_SIZE_X * MAX_GRID_SIZE_Y * 3);

namespace
{
using enum Kind;
using namespace Sexy;

constexpr int kBadgeSize = 20;
constexpr int kBadgeMargin = 2;
constexpr uint64_t kAndroidRevealTimeoutMs = 3000;
constexpr int kDragThresholdPx = 8;

// ============================================================================
// External 2x UI Textures (plant_detail_panel.png & plant_info_badge.png)
// with graceful pure-code fallback. Never calls SDL_free(SDL_GetBasePath()).
// ============================================================================
enum class PlantTexId : std::size_t
{
	DetailPanel = 0,
	InfoBadge = 1,
	Count
};

constexpr std::array<const char*, static_cast<std::size_t>(PlantTexId::Count)> kPlantTexPaths = {
	"assets/ui/plant_detail_panel.png",
	"assets/ui/plant_info_badge.png",
};

struct PlantUiTexCache
{
	std::array<std::unique_ptr<GLImage>, static_cast<std::size_t>(PlantTexId::Count)> mImages{};
	std::array<bool, static_cast<std::size_t>(PlantTexId::Count)> mAttempted{};
	LawnApp* mOwnerApp = nullptr;

	GLImage* Get(LawnApp& app, PlantTexId id)
	{
		if (mOwnerApp && mOwnerApp != &app)
			Release();
		mOwnerApp = &app;
		const std::size_t idx = static_cast<std::size_t>(id);
		if (!mAttempted[idx])
		{
			mAttempted[idx] = true;
			const char* rel = kPlantTexPaths[idx];
			mImages[idx].reset(app.GetImage(rel));
#ifndef __ANDROID__
			if (!mImages[idx])
			{
				if (const char* base = SDL_GetBasePath())
				{
					const std::string baseDir(base);
					mImages[idx].reset(app.GetImage(baseDir + rel));
					if (!mImages[idx])
						mImages[idx].reset(app.GetImage(baseDir + "../../../" + rel));
				}
			}
#endif
			if (!mImages[idx])
			{
				SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
					"PlantStatusView: missing loose texture %s, falling back to pure-code geometry", rel);
			}
		}
		return mImages[idx].get();
	}

	void Release()
	{
		for (auto& img : mImages)
			img.reset();
		mAttempted.fill(false);
		mOwnerApp = nullptr;
	}
};

PlantUiTexCache& UiTexCache()
{
	static PlantUiTexCache sCache;
	return sCache;
}

// ============================================================================
// Plant Category & Base Stat Helpers
// ============================================================================
bool UsesAttackRate(SeedType seed)
{
	return GetPlantDefinition(seed).mSubClass == SUBCLASS_SHOOTER ||
		seed == SEED_CHOMPER || seed == SEED_SPIKEWEED ||
		seed == SEED_SPIKEROCK || seed == SEED_COBCANNON ||
		seed == SEED_BONKCHOY || seed == SEED_LIGHTNING_REED ||
		seed == SEED_SNAPDRAGON;
}

bool UsesAttackRate(const Plant& plant)
{
	return UsesAttackRate(plant.mSeedType);
}

bool FiresProjectile(SeedType seed)
{
	return (GetPlantDefinition(seed).mSubClass == SUBCLASS_SHOOTER &&
		seed != SEED_FUMESHROOM && seed != SEED_GLOOMSHROOM) || seed == SEED_COBCANNON;
}

bool DealsDirectDamage(SeedType seed)
{
	if (UsesAttackRate(seed))
		return true;
	switch (seed)
	{
	case SEED_CHERRYBOMB:
	case SEED_POTATOMINE:
	case SEED_ICESHROOM:
	case SEED_DOOMSHROOM:
	case SEED_SQUASH:
	case SEED_TANGLEKELP:
	case SEED_JALAPENO:
		return true;
	default:
		return false;
	}
}

int BasePlantHealth(SeedType seed)
{
	switch (seed)
	{
	case SEED_WALLNUT: return 4000;
	case SEED_TALLNUT: return 8000;
	case SEED_PUMPKINSHELL: return 4000;
	case SEED_GARLIC: return 400;
	case SEED_SPIKEROCK: return SpikeRockTuning::BaseDurability * SpikeRockTuning::HealthPerDurability;
	case SEED_BONKCHOY:
	{
		const int baseHp = GetPlantDefinition(SEED_BONKCHOY).mBaseHealth;
		return ActiveGameConfig::Int("plant_health." + std::to_string(static_cast<int>(SEED_BONKCHOY)), baseHp > 0 ? baseHp : 350, 1, 100000);
	}
	default:
	{
		const int hp = GetPlantDefinition(seed).mBaseHealth;
		return hp > 0 ? hp : 300;
	}
	}
}

int BasePlantDamage(SeedType seed)
{
	switch (seed)
	{
	case SEED_PEASHOOTER:
	case SEED_SNOWPEA:
	case SEED_REPEATER:
	case SEED_THREEPEATER:
	case SEED_SPLITPEA:
	case SEED_GATLINGPEA:
	case SEED_LEFTPEATER:
		return gProjectileDefinition[PROJECTILE_PEA].mDamage;
	case SEED_CABBAGEPULT:
		return gProjectileDefinition[PROJECTILE_CABBAGE].mDamage;
	case SEED_KERNELPULT:
		return gProjectileDefinition[PROJECTILE_KERNEL].mDamage;
	case SEED_MELONPULT:
		return gProjectileDefinition[PROJECTILE_MELON].mDamage;
	case SEED_WINTERMELON:
		return gProjectileDefinition[PROJECTILE_WINTERMELON].mDamage;
	case SEED_PUFFSHROOM:
	case SEED_SCAREDYSHROOM:
	case SEED_SEASHROOM:
		return gProjectileDefinition[PROJECTILE_PUFF].mDamage;
	case SEED_STARFRUIT:
		return gProjectileDefinition[PROJECTILE_STAR].mDamage;
	case SEED_CACTUS:
	case SEED_CATTAIL:
		return gProjectileDefinition[PROJECTILE_SPIKE].mDamage;
	case SEED_BLOOMERANG:
		return gProjectileDefinition[PROJECTILE_BLOOMERANG].mDamage;
	case SEED_PRIMAL_PEASHOOTER:
		return gProjectileDefinition[PROJECTILE_PRIMAL_PEA].mDamage;
	case SEED_FUMESHROOM:
	case SEED_GLOOMSHROOM:
	case SEED_SPIKEWEED:
	case SEED_SPIKEROCK:
	{
		const int d = GetPlantDefinition(seed).mAttackDamage;
		return d > 0 ? d : 20;
	}
	case SEED_CHERRYBOMB:
	case SEED_POTATOMINE:
	case SEED_SQUASH:
	case SEED_JALAPENO:
	case SEED_DOOMSHROOM:
	case SEED_COBCANNON:
		return 1800;
	case SEED_ICESHROOM:
		return GetPlantDefinition(seed).mSpecialDamage > 0 ? GetPlantDefinition(seed).mSpecialDamage : 20;
	case SEED_CHOMPER:
		return 40;
	case SEED_BONKCHOY:
		return ActiveGameConfig::Int("bonkchoy.damage", 15, 1, 10000);
	case SEED_LIGHTNING_REED:
		return ActiveGameConfig::Int("lightning_reed.damage", 12, 1, 10000);
	case SEED_SNAPDRAGON:
		return ActiveGameConfig::SnapdragonBaseDamage();
	default:
	{
		const auto& def = GetPlantDefinition(seed);
		return def.mAttackDamage > 0 ? def.mAttackDamage : def.mSpecialDamage;
	}
	}
}

std::string BasePlantSunOutput(SeedType seed)
{
	switch (seed)
	{
	case SEED_SUNFLOWER: return "25";
	case SEED_TWINSUNFLOWER: return "50";
	case SEED_SUNSHROOM: return "15 / 25";
	case SEED_PRIMAL_SUNFLOWER:
		return std::to_string(ActiveGameConfig::Int("primal_sunflower.sun_value", 50, 1, 9999));
	default:
		return {};
	}
}

bool IsFieldPerk(RelayPerkEffect effect)
{
	using enum RelayPerkEffect;
	return effect != FallingSunRate && effect != SeedCooldown && effect != Hoarding && effect != CherryCheapPowder &&
		effect != ThreepeaterLightweight && effect != TangleKelpCheapWeed && effect != SuperGlove &&
		effect != RelayPerkEffect::SlotMachine && effect != RelayPerkEffect::DoubleMagazine && effect != RelayPerkEffect::Reserve;
}

uint16_t StatusNumber(int number)
{
	return static_cast<uint16_t>(std::clamp(number, 0, 65535));
}

bool SameCell(const PlantEntry& a, const PlantEntry& b)
{
	return a.column == b.column && a.row == b.row;
}

std::span<const PlantEntry> TakeCell(std::span<const PlantEntry>& remaining)
{
	const auto end = std::ranges::find_if_not(remaining, [&](const auto& plant) { return SameCell(plant, remaining.front()); });
	const auto cell = remaining.subspan(0, static_cast<size_t>(end - remaining.begin()));
	remaining = remaining.subspan(cell.size());
	return cell;
}

bool CellHasCob(std::span<const PlantEntry> cell)
{
	return std::ranges::any_of(cell, [](const PlantEntry& p) { return p.seed == SEED_COBCANNON; });
}

Rect ComputeCellBounds(int col, int row, bool isCob, int offsetX, bool pool, bool roof)
{
	const int rowH = LawnEnvironment::GridRowHeight(pool, roof);
	const int top = LawnEnvironment::GridHitTopY(col, roof);
	return Rect(offsetX + LAWN_XMIN + col * LAWN_TILE_WIDTH, top + row * rowH,
		isCob ? LAWN_TILE_WIDTH * 2 : LAWN_TILE_WIDTH, rowH);
}

Rect ComputeCellBadgeRect(const Rect& cellBounds)
{
	return Rect(
		cellBounds.mX + cellBounds.mWidth - kBadgeSize - kBadgeMargin,
		cellBounds.mY + cellBounds.mHeight - kBadgeSize - kBadgeMargin,
		kBadgeSize,
		kBadgeSize);
}

Rect BadgeHitRect(const Rect& badgeRect)
{
#ifdef __ANDROID__
	constexpr int slop = 4;
	return Rect(badgeRect.mX - slop, badgeRect.mY - slop, badgeRect.mWidth + slop * 2, badgeRect.mHeight + slop * 2);
#else
	return badgeRect;
#endif
}

std::string FormatSignedPercent(int value)
{
	return value >= 0 ? std::format("+{}%", value) : std::format("{}%", value);
}

std::string FormatTenthsSeconds(int ticks)
{
	const double sec = std::max(0.0, static_cast<double>(ticks) / 100.0);
	const double rounded = std::round(sec * 10.0) / 10.0;
	if (std::abs(rounded - std::round(rounded)) < 0.05)
		return std::format("{:.0f}", rounded);
	return std::format("{:.1f}", rounded);
}

std::string FormatStarGlyphs(int stars, bool hasLine)
{
	if (!hasLine)
		return {};
	const int clamped = std::clamp(stars, 0, 3);
	std::string out;
	for (int i = 0; i < 3; ++i)
		out += (i < clamped) ? "\xE2\x98\x85" : "\xE2\x98\x86"; // ★ / ☆
	return out;
}

// ============================================================================
// UTF-8 CJK + Word Line Wrapper (exact height measurement for scrolling)
// ============================================================================
std::vector<std::string> WrapUtf8Lines(_Font* font, std::string_view text, int maxWidth)
{
	std::vector<std::string> lines;
	if (!font || maxWidth <= 12 || text.empty())
		return lines;

	std::size_t paraStart = 0;
	while (paraStart <= text.size())
	{
		const std::size_t nl = text.find('\n', paraStart);
		const std::string_view para = (nl == std::string_view::npos)
			? text.substr(paraStart)
			: text.substr(paraStart, nl - paraStart);

		if (para.empty())
		{
			lines.emplace_back();
		}
		else
		{
			std::string cur;
			std::size_t pos = 0;
			while (pos < para.size())
			{
				const std::size_t chStart = pos;
				char32_t ch = 0;
				if (!UTF8DecodeNext(para, pos, ch))
					break;
				// If ASCII non-space, consume whole word when possible for clean English wrapping.
				std::size_t tokenEnd = pos;
				if (ch >= 0x21 && ch <= 0x7E)
				{
					while (tokenEnd < para.size())
					{
						std::size_t peek = tokenEnd;
						char32_t nextCh = 0;
						if (!UTF8DecodeNext(para, peek, nextCh) || nextCh < 0x21 || nextCh > 0x7E)
							break;
						tokenEnd = peek;
					}
					pos = tokenEnd;
				}
				const std::string_view token = para.substr(chStart, tokenEnd - chStart);
				if (cur.empty())
				{
					if (token == " ")
						continue;
					if (font->StringWidth(token) <= maxWidth)
					{
						cur.assign(token);
					}
					else
					{
						// Long single ASCII token: split per char.
						std::size_t p = chStart;
						while (p < tokenEnd)
						{
							std::size_t nxt = p;
							char32_t c = 0;
							if (!UTF8DecodeNext(para, nxt, c))
								break;
							std::string cand = cur + std::string(para.substr(p, nxt - p));
							if (!cur.empty() && font->StringWidth(cand) > maxWidth)
							{
								lines.push_back(std::move(cur));
								cur.assign(para.substr(p, nxt - p));
							}
							else
							{
								cur = std::move(cand);
							}
							p = nxt;
						}
					}
				}
				else
				{
					std::string cand = cur + std::string(token);
					if (font->StringWidth(cand) <= maxWidth)
					{
						cur = std::move(cand);
					}
					else
					{
						while (!cur.empty() && cur.back() == ' ')
							cur.pop_back();
						lines.push_back(std::move(cur));
						cur.clear();
						if (token != " ")
						{
							if (font->StringWidth(token) <= maxWidth)
							{
								cur.assign(token);
							}
							else
							{
								std::size_t p = chStart;
								while (p < tokenEnd)
								{
									std::size_t nxt = p;
									char32_t c = 0;
									if (!UTF8DecodeNext(para, nxt, c))
										break;
									std::string c2 = cur + std::string(para.substr(p, nxt - p));
									if (!cur.empty() && font->StringWidth(c2) > maxWidth)
									{
										lines.push_back(std::move(cur));
										cur.assign(para.substr(p, nxt - p));
									}
									else
									{
										cur = std::move(c2);
									}
									p = nxt;
								}
							}
						}
					}
				}
			}
			if (!cur.empty())
			{
				while (!cur.empty() && cur.back() == ' ')
					cur.pop_back();
				lines.push_back(std::move(cur));
			}
		}

		if (nl == std::string_view::npos)
			break;
		paraStart = nl + 1;
	}
	return lines;
}

// ============================================================================
// Drawing Primitives (Badge, Floating Card, Detail Panel Frame & Controls)
// ============================================================================
void DrawBadgeIcon(LawnApp& app, Graphics* g, const Rect& rect, bool hovered, bool active, float alpha = 1.0f)
{
	if (!g || rect.mWidth <= 0 || rect.mHeight <= 0 || alpha <= 0.01f)
		return;
	GLInterface::ScopedOpacity op(std::clamp(alpha, 0.0f, 1.0f));
	Rect drawRect = rect;
	if (hovered || active)
	{
		drawRect = Rect(rect.mX - 1, rect.mY - 1, rect.mWidth + 2, rect.mHeight + 2);
	}
	if (GLImage* img = UiTexCache().Get(app, PlantTexId::InfoBadge))
	{
		Graphics draw(*g);
		draw.SetLinearBlend(true);
		if (active)
		{
			draw.SetColorizeImages(true);
			draw.SetColor(Color(255, 245, 200, 255));
		}
		else if (hovered)
		{
			draw.SetColorizeImages(true);
			draw.SetColor(Color(255, 250, 224, 255));
		}
		draw.DrawImage(img, drawRect, Rect(0, 0, img->mWidth, img->mHeight));
		return;
	}

	// Graceful pure-code fallback: warm golden circular-beveled [!] badge.
	Graphics draw(*g);
	const Color rimCol(76, 40, 14, 245);
	const Color fillCol = (active || hovered) ? Color(252, 206, 78, 250) : Color(236, 176, 52, 245);
	const Color hiCol(255, 240, 176, 140);
	const Color markCol(72, 34, 12, 255);
	BattleHud::DrawBeveledRect(&draw, drawRect.mX, drawRect.mY, drawRect.mWidth, drawRect.mHeight, 2, rimCol);
	BattleHud::DrawBeveledRect(&draw, drawRect.mX + 1, drawRect.mY + 1, drawRect.mWidth - 2, drawRect.mHeight - 2, 2, fillCol);
	if (drawRect.mWidth > 6)
	{
		draw.SetColor(hiCol);
		draw.FillRect(drawRect.mX + 3, drawRect.mY + 2, drawRect.mWidth - 6, 2);
	}
	const int cx = drawRect.mX + (drawRect.mWidth - 2) / 2;
	const int topY = drawRect.mY + (drawRect.mHeight - 10) / 2;
	draw.SetColor(markCol);
	draw.FillRect(cx, topY, 2, 6);
	draw.FillRect(cx, topY + 8, 2, 2);
}

void DrawWoodButton(Graphics* g, const Rect& rect, std::string_view label, _Font* font, bool hovered, bool selected = false)
{
	if (!g || rect.mWidth <= 0 || rect.mHeight <= 0)
		return;
	const Color bg = selected ? Color(138, 96, 42, 250)
		: hovered ? Color(126, 92, 46, 250)
		: Color(98, 70, 36, 245);
	const Color border = (selected || hovered) ? Color(245, 215, 110, 255) : Color(176, 136, 74, 240);
	const Color textCol = (selected || hovered) ? Color(255, 242, 190, 255) : Color(245, 215, 110, 255);
	RelaySlateUi::DrawClosedBeveledBox(g, {rect.mX, rect.mY, rect.mWidth, rect.mHeight}, 2, bg, border, 1, false);
	if (rect.mWidth > 6)
	{
		g->SetColor(Color(255, 232, 168, 45));
		g->FillRect(rect.mX + 2, rect.mY + 1, rect.mWidth - 4, 1);
	}
	RelaySlateUi::DrawTextClipped(g, label, font ? font : RelaySlateUi::HudFont(11), textCol,
		{rect.mX + 4, rect.mY, std::max(1, rect.mWidth - 8), rect.mHeight}, DS_ALIGN_CENTER, true);
}

void DrawToggleSwitch(LawnApp& app, Graphics* g, const Rect& rect, bool isOn, bool hovered)
{
	if (!g || rect.mWidth <= 0 || rect.mHeight <= 0)
		return;
	const Color bg = hovered ? Color(224, 186, 128, 250) : Color(235, 200, 144, 240);
	const Color border = isOn ? Color(126, 152, 62, 255) : Color(168, 124, 72, 240);
	RelaySlateUi::DrawClosedBeveledBox(g, {rect.mX, rect.mY, rect.mWidth, rect.mHeight}, 2, bg, border, 1, false);

	// Mini [!] badge on left
	const int iconSize = 14;
	const Rect iconRect(rect.mX + 5, rect.mY + (rect.mHeight - iconSize) / 2, iconSize, iconSize);
	DrawBadgeIcon(app, g, iconRect, false, isOn, 1.0f);

	// Track pill on right
	constexpr int trackW = 24;
	constexpr int trackH = 12;
	const int trackX = rect.mX + rect.mWidth - trackW - 6;
	const int trackY = rect.mY + (rect.mHeight - trackH) / 2;
	const Color trackBg = isOn ? Color(110, 148, 52, 255) : Color(142, 118, 92, 235);
	const Color trackBorder = isOn ? Color(74, 102, 34, 255) : Color(102, 82, 62, 235);
	RelaySlateUi::DrawClosedBeveledBox(g, {trackX, trackY, trackW, trackH}, 2, trackBg, trackBorder, 1, false);
	const int knobSize = 8;
	const int knobX = isOn ? (trackX + trackW - knobSize - 2) : (trackX + 2);
	const int knobY = trackY + (trackH - knobSize) / 2;
	BattleHud::DrawBeveledRect(g, knobX, knobY, knobSize, knobSize, 1, Color(252, 242, 212, 255));

	// Label in middle
	const std::string label = isOn
		? app.GetString("PLANT_STATUS_BADGE_ALWAYS_ON", "Pin: On")
		: app.GetString("PLANT_STATUS_BADGE_ALWAYS_OFF", "Pin: Off");
	const int textX = iconRect.mX + iconRect.mWidth + 5;
	const int textW = std::max(1, trackX - textX - 4);
	RelaySlateUi::DrawTextClipped(g, label, RelaySlateUi::HudFont(11), Color(68, 42, 24),
		{textX, rect.mY, textW, rect.mHeight}, DS_ALIGN_LEFT, false);
}

void DrawScrollbar(Graphics* g, const Rect& track, int scrollY, int maxScroll, int contentH, bool darkWood, bool dragging)
{
	if (!g || maxScroll <= 0 || contentH <= 0 || track.mHeight <= 0)
		return;
	const int thumbH = std::clamp(
		static_cast<int>(static_cast<int64_t>(track.mHeight) * track.mHeight / contentH),
		std::min(22, track.mHeight), track.mHeight);
	const int travel = std::max(0, track.mHeight - thumbH);
	const int thumbY = track.mY + (travel > 0 ? (scrollY * travel) / maxScroll : 0);
	const Color trackBg = darkWood ? Color(48, 28, 14, 175) : Color(196, 166, 120, 150);
	const Color thumbCol = darkWood
		? (dragging ? Color(214, 164, 82, 245) : Color(166, 122, 62, 225))
		: (dragging ? Color(138, 92, 46, 240) : Color(164, 122, 74, 215));
	BattleHud::DrawBeveledRect(g, track.mX, track.mY, track.mWidth, track.mHeight, 1, trackBg);
	BattleHud::DrawBeveledRect(g, track.mX + 1, thumbY, std::max(1, track.mWidth - 2), thumbH, 1, thumbCol);
}

Rect ComputeScrollbarThumb(const Rect& track, int scrollY, int maxScroll, int contentH)
{
	if (maxScroll <= 0 || contentH <= 0 || track.mHeight <= 0)
		return {};
	const int thumbH = std::clamp(
		static_cast<int>(static_cast<int64_t>(track.mHeight) * track.mHeight / contentH),
		std::min(22, track.mHeight), track.mHeight);
	const int travel = std::max(0, track.mHeight - thumbH);
	const int thumbY = track.mY + (travel > 0 ? (scrollY * travel) / maxScroll : 0);
	return Rect(track.mX, thumbY, track.mWidth, thumbH);
}

// ============================================================================
// Context Resolution (Active Perks & Trophy Bonus for Local / Spectator / Coop)
// ============================================================================
const RelayPerkState* ResolveRelevantPerks(LawnApp& app, bool spectating, bool isCoop2P)
{
	if (app.mRelay)
	{
		const auto& room = app.mRelay->GetRoom();
		if (spectating)
		{
			const int targetSeat = app.mRelay->SpectatorTarget();
			for (const auto& m : room.members)
			{
				if (m.seat == targetSeat)
					return &m.heldAugments;
			}
		}
		else if (isCoop2P)
		{
			for (const auto& m : room.members)
			{
				if (m.seat == room.self || (m.coopPartner && m.coopPartner->online))
					return &m.heldAugments;
			}
		}
	}
	return &app.GetRelayPerks();
}

// Enrich a remote SyncV2 PlantEntry (which only carries hp/maxHp/armor/star on wire)
// with perk & star bonus percentages so spectator & coop cards show real stats.
PlantEntry EnrichRemoteEntry(LawnApp& app, const PlantEntry& raw, bool spectating, bool isCoop2P)
{
	PlantEntry e = raw;
	if (e.statFlags != 0 || e.healthBonusPercent != 0 || e.damageBonusPercent != 0 || e.speedBonusPercent != 0)
		return e;
	const SeedType seed = e.seed;
	const bool makesSun = Plant::ProducesSun(seed);
	const bool attacks = UsesAttackRate(seed);
	const bool produces = makesSun || seed == SEED_MARIGOLD;
	const bool firesProj = FiresProjectile(seed);
	const bool dealsDmg = DealsDirectDamage(seed);
	if (e.starLevel == 0)
	{
		for (const auto& fx : e.effects)
			if (fx.kind == Star)
				e.starLevel = std::max<uint8_t>(e.starLevel, static_cast<uint8_t>(std::min<uint16_t>(fx.value, 3)));
	}
	const PlantStarLine* line = FindPlantStarLine(seed);
	const PlantStarTier starTier = (line && e.starLevel > 0) ? PlantStarEffectsForLevel(*line, e.starLevel) : PlantStarTier{};
	const RelayPerkState* perks = ResolveRelevantPerks(app, spectating, isCoop2P);
	const auto clampPct = [](std::int64_t v) { return static_cast<int16_t>(std::clamp<std::int64_t>(v, -32768, 32767)); };
	if (perks)
	{
		e.healthBonusPercent = clampPct(perks->HealthBonusPercent(seed) + starTier.healthPercent);
		e.damageBonusPercent = clampPct(perks->DamageBonusPercent(seed) + starTier.damagePercent +
			(firesProj ? perks->SlowTempoDamagePercent() : 0));
		if (attacks)
			e.speedBonusPercent = clampPct(perks->RateBonusPercent(RelayPerkEffect::PlantRate, seed) + starTier.ratePercent);
		else if (produces)
		{
			const auto eff = makesSun ? RelayPerkEffect::SunProductionRate : RelayPerkEffect::ProductionOnly;
			e.speedBonusPercent = clampPct(perks->RateBonusPercent(eff, seed) + starTier.ratePercent);
		}
		e.projectileSpeedPercent = firesProj
			? static_cast<uint16_t>(std::clamp(perks->ProjectileSpeedBasisPoints(0) / 100, 1, 65535)) : 0;
		e.elementBuildupPercent = clampPct(perks->ElementBuildupBonusPercent());
		if (perks->HasEffect(RelayPerkEffect::FinalExecution, SEED_NONE))
			e.statFlags |= StatFlagFinalExecution;
	}
	else
	{
		e.healthBonusPercent = clampPct(starTier.healthPercent);
		e.damageBonusPercent = clampPct(starTier.damagePercent);
		e.speedBonusPercent = clampPct(starTier.ratePercent);
		e.projectileSpeedPercent = firesProj ? 100 : 0;
	}
	if (attacks) e.statFlags |= StatFlagAttacks;
	if (produces) e.statFlags |= StatFlagProduces;
	if (firesProj) e.statFlags |= StatFlagFiresProjectile;
	if (makesSun) e.statFlags |= StatFlagMakesSun;
	if (dealsDmg) e.statFlags |= StatFlagDealsDamage;
	const auto& def = GetPlantDefinition(seed);
	if (produces && def.mLaunchRate > 0)
		e.actionIntervalTicks = static_cast<uint16_t>(std::clamp(
			AttributeResolution::ResolveInterval(def.mLaunchRate, e.speedBonusPercent / 100.0, 12), 1, 65535));
	return e;
}

// ============================================================================
// Dynamic Floating Card Stat Builder (Hides Irrelevant Fields Per Plant Type)
// ============================================================================
std::vector<std::string> BuildFloatingCardStats(LawnApp& app, const PlantEntry& plant, bool showCrit)
{
	std::vector<std::string> items;
	items.reserve(6);

	items.push_back(std::vformat(app.GetString("PLANT_STATUS_STAT_HP", "HP {}/{}"),
		std::make_format_args(plant.health, plant.maxHealth)));
	const auto hpBonusStr = FormatSignedPercent(plant.healthBonusPercent);
	items.push_back(std::vformat(app.GetString("PLANT_STATUS_STAT_HP_BONUS", "Max HP {}"),
		std::make_format_args(hpBonusStr)));

	if (plant.maxArmor > 0 && plant.armor > 0)
	{
		items.push_back(std::vformat(app.GetString("PLANT_STATUS_STAT_ARMOR", "Armor {}/{}"),
			std::make_format_args(plant.armor, plant.maxArmor)));
	}

	const bool makesSun = (plant.statFlags & StatFlagMakesSun) != 0 || Plant::ProducesSun(plant.seed);
	const bool produces = (plant.statFlags & StatFlagProduces) != 0 || makesSun || plant.seed == SEED_MARIGOLD;
	const bool attacks = (plant.statFlags & StatFlagAttacks) != 0 || UsesAttackRate(plant.seed);
	const bool firesProj = (plant.statFlags & StatFlagFiresProjectile) != 0 || FiresProjectile(plant.seed);
	const bool dealsDmg = (plant.statFlags & StatFlagDealsDamage) != 0 || DealsDirectDamage(plant.seed);

	if (makesSun)
	{
		const auto spdStr = FormatSignedPercent(plant.speedBonusPercent);
		items.push_back(std::vformat(app.GetString("PLANT_STATUS_STAT_PROD_SPEED", "Prod Spd {}"),
			std::make_format_args(spdStr)));
		const int baseRate = GetPlantDefinition(plant.seed).mLaunchRate;
		const int ticks = plant.actionIntervalTicks > 0 ? plant.actionIntervalTicks
			: (baseRate > 0 ? AttributeResolution::ResolveInterval(baseRate, plant.speedBonusPercent / 100.0, 12) : 0);
		if (ticks > 0)
		{
			const auto secStr = FormatTenthsSeconds(ticks);
			items.push_back(std::vformat(app.GetString("PLANT_STATUS_STAT_SUN_INTERVAL", "Sun Int {}s"),
				std::make_format_args(secStr)));
		}
		if (!showCrit) return items;
		const int charge = static_cast<int>(plant.sunCritChargePercent);
		items.push_back(std::vformat(app.GetString("PLANT_STATUS_STAT_SUN_CHARGE", "Crit Charge {}%"),
			std::make_format_args(charge)));
	}
	else if (produces)
	{
		const auto spdStr = FormatSignedPercent(plant.speedBonusPercent);
		items.push_back(std::vformat(app.GetString("PLANT_STATUS_STAT_PROD_SPEED", "Prod Spd {}"),
			std::make_format_args(spdStr)));
		const int baseRate = GetPlantDefinition(plant.seed).mLaunchRate;
		const int ticks = plant.actionIntervalTicks > 0 ? plant.actionIntervalTicks
			: (baseRate > 0 ? AttributeResolution::ResolveInterval(baseRate, plant.speedBonusPercent / 100.0, 12) : 0);
		if (ticks > 0)
		{
			const auto secStr = FormatTenthsSeconds(ticks);
			items.push_back(std::vformat(app.GetString("PLANT_STATUS_STAT_PROD_INTERVAL", "Prod Int {}s"),
				std::make_format_args(secStr)));
		}
	}
	else if (dealsDmg)
	{
		auto dmgStr = FormatSignedPercent(plant.damageBonusPercent);
		if ((plant.statFlags & StatFlagFinalExecution) != 0)
		{
			const int reduction = ActiveGameConfig::Int("perks.final-execution.directDamageReductionPercent", 10, 0, 90);
			dmgStr += std::format(" x{:g}", (100 - reduction) / 100.0);
		}
		items.push_back(std::vformat(app.GetString("PLANT_STATUS_STAT_DAMAGE", "Damage {}"),
			std::make_format_args(dmgStr)));
		if (attacks)
		{
			const auto spdStr = FormatSignedPercent(plant.speedBonusPercent);
			items.push_back(std::vformat(app.GetString("PLANT_STATUS_STAT_ATTACK_SPEED", "Atk Spd {}"),
				std::make_format_args(spdStr)));
		}
		if (firesProj && plant.projectileSpeedPercent > 0)
		{
			items.push_back(std::vformat(app.GetString("PLANT_STATUS_STAT_PROJ_SPEED", "Proj Spd {}%"),
				std::make_format_args(plant.projectileSpeedPercent)));
		}
		const auto elemStr = FormatSignedPercent(plant.elementBuildupPercent);
		items.push_back(std::vformat(app.GetString("PLANT_STATUS_STAT_ELEMENT", "Elem Rate {}"),
			std::make_format_args(elemStr)));
	}
	else
	{
		// Defensive / support / utility plants: never show Proj Spd -- or Speed --.
		if (plant.damageBonusPercent != 0 &&
			(plant.seed == SEED_WALLNUT || plant.seed == SEED_TALLNUT || plant.seed == SEED_TORCHWOOD ||
			 plant.seed == SEED_BLOVER || plant.seed == SEED_MAGNETSHROOM || plant.seed == SEED_PUMPKINSHELL))
		{
			const auto dmgStr = FormatSignedPercent(plant.damageBonusPercent);
			items.push_back(std::vformat(app.GetString("PLANT_STATUS_STAT_DAMAGE", "Damage {}"),
				std::make_format_args(dmgStr)));
		}
		if (plant.seed == SEED_ICEBERG_LETTUCE || plant.seed == SEED_TORCHWOOD || plant.elementBuildupPercent != 0)
		{
			const auto elemStr = FormatSignedPercent(plant.elementBuildupPercent);
			items.push_back(std::vformat(app.GetString("PLANT_STATUS_STAT_ELEMENT", "Elem Rate {}"),
				std::make_format_args(elemStr)));
		}
	}

	return items;
}

// ============================================================================
// Floating Card Single-Source Geometry
// ============================================================================
struct FloatingCardLayout
{
	Rect card;
	Rect header;
	std::vector<std::pair<uint32_t, Rect>> tabs;
	Rect statsBox;
	Rect starStrip;
	Rect toggleBtn;
	Rect detailBtn;
};

FloatingCardLayout ComputeFloatingCardLayout(int boardWidth, const Rect& cellBounds,
	std::span<const PlantEntry> cellPlants, int statItemCount)
{
	FloatingCardLayout lo{};
	constexpr int cardW = 306;
	constexpr int padX = 10;
	const bool hasTabs = cellPlants.size() >= 2;
	const int statRows = std::max(1, (statItemCount + 1) / 2);
	const int statsH = statRows * 18 + 10;
	constexpr int headerH = 24;
	const int tabsH = hasTabs ? 24 : 0;
	constexpr int starH = 24;
	constexpr int footerH = 26;
	const int cardH = 6 + headerH + (hasTabs ? 3 + tabsH : 0) + 4 + statsH + 4 + starH + 6 + footerH + 6;

	const int rightX = cellBounds.mX + cellBounds.mWidth + 6;
	const int leftX = cellBounds.mX - cardW - 6;
	const int x = (rightX + cardW <= boardWidth - 4) ? rightX : std::clamp(leftX, 4, std::max(4, boardWidth - cardW - 4));
	const int y = std::clamp(cellBounds.mY - 16, 88, std::max(88, BOARD_HEIGHT - cardH - 10));
	lo.card = Rect(x, y, cardW, cardH);

	int curY = y + 6;
	lo.header = Rect(x + padX, curY, cardW - padX * 2, headerH);
	curY += headerH;

	if (hasTabs)
	{
		curY += 3;
		const int n = static_cast<int>(cellPlants.size());
		constexpr int gap = 4;
		const int tabW = (cardW - padX * 2 - gap * (n - 1)) / n;
		for (int i = 0; i < n; ++i)
		{
			lo.tabs.emplace_back(cellPlants[static_cast<size_t>(i)].id,
				Rect(x + padX + i * (tabW + gap), curY, tabW, tabsH));
		}
		curY += tabsH;
	}

	curY += 4;
	lo.statsBox = Rect(x + padX, curY, cardW - padX * 2, statsH);
	curY += statsH + 4;

	lo.starStrip = Rect(x + padX, curY, cardW - padX * 2, starH);
	curY += starH + 6;

	constexpr int detailW = 84;
	const int toggleW = cardW - padX * 2 - detailW - 8;
	lo.toggleBtn = Rect(x + padX, curY, toggleW, footerH);
	lo.detailBtn = Rect(x + cardW - padX - detailW, curY, detailW, footerH);
	return lo;
}

// ============================================================================
// Double-Column Plant Detail Panel Single-Source Geometry
// Measured from trimmed 1360x982 plant_detail_panel.png (2x of 680x491)
// ============================================================================
struct DetailPanelLayout
{
	Rect panel;
	Rect titlePlaque;
	Rect closeBtn;
	Rect leftViewport;
	Rect leftScrollbar;
	Rect rightViewport;
	Rect rightScrollbar;
	Rect backBtn;
};

DetailPanelLayout ComputeDetailPanelLayout()
{
	constexpr int w = 680;
	constexpr int h = 491;
	const int x = (BOARD_WIDTH - w) / 2;
	const int y = (BOARD_HEIGHT - h) / 2 - 4;
	DetailPanelLayout lo{};
	lo.panel = Rect(x, y, w, h);
	// Top wooden plaque inner face: x in [0.295, 0.705], y in [0.025, 0.115]
	lo.titlePlaque = Rect(x + 201, y + 12, 278, 44);
	// Top-right close button inside wooden corner bezel
	lo.closeBtn = Rect(x + w - 44, y + 24, 28, 28);
	// Left deep wooden deck slot: x in [0.072, 0.314], y in [0.194, 0.892]
	lo.leftViewport = Rect(x + 49, y + 95, 165, 343);
	lo.leftScrollbar = Rect(lo.leftViewport.mX + lo.leftViewport.mWidth - 7, lo.leftViewport.mY + 2, 6, lo.leftViewport.mHeight - 4);
	// Right parchment safe content area avoiding 4 corner brass rivets: x in [0.391, 0.909], y in [0.214, 0.819]
	lo.rightViewport = Rect(x + 266, y + 105, 352, 297);
	lo.rightScrollbar = Rect(lo.rightViewport.mX + lo.rightViewport.mWidth - 7, lo.rightViewport.mY + 2, 6, lo.rightViewport.mHeight - 4);
	// Bottom-right "返回战斗" centered between the two bottom brass rivets
	lo.backBtn = Rect(x + 372, y + 409, 140, 30);
	return lo;
}

// ============================================================================
// Module-Owned Inspect Session State (Zero Board sizeof Impact!)
// ============================================================================
struct InspectSession
{
	uint64_t source = 0;
	bool isSpectator = false;
	bool isCoop2P = false;
	bool lastScorePrep = false;
	bool hasLastScorePrep = false;

	// Pointer state
	int mouseX = -9999;
	int mouseY = -9999;
	bool pointerIn = false;

	// On-demand [!] badge reveal state (PC hover or Android 3s tap)
	int revealCol = -1;
	int revealRow = -1;
	uint32_t revealPlantId = 0;
	Rect revealCellBounds{};
	Rect revealBadgeRect{};
	uint64_t revealSinceMs = 0;
	uint64_t revealExpireMs = 0;

	// Click-locked floating card state
	bool cardOpen = false;
	int lockedCol = -1;
	int lockedRow = -1;
	uint32_t lockedPlantId = 0;
	Rect lockedCellBounds{};
	FloatingCardLayout cardLayout{};
	bool hasCardLayout = false;

	// Double-column "本关植物详情" big panel state
	bool detailOpen = false;
	std::vector<DetailDeckItem> detailDeck;
	int detailSelectedIdx = 0;
	uint32_t detailLivePlantId = 0;
	int leftScrollY = 0;
	int leftMaxScroll = 0;
	int leftContentH = 0;
	int rightScrollY = 0;
	int rightMaxScroll = 0;
	int rightContentH = 0;

	// Drag/scroll tracking inside Detail Panel
	bool draggingLeft = false;
	bool draggingRight = false;
	bool draggingRightThumb = false;
	bool dragMoved = false;
	int dragStartX = 0;
	int dragStartY = 0;
	int dragStartScrollY = 0;
	int pressedDeckIdx = -1;

	void ClearReveal()
	{
		revealCol = -1;
		revealRow = -1;
		revealPlantId = 0;
		revealCellBounds = {};
		revealBadgeRect = {};
		revealSinceMs = 0;
		revealExpireMs = 0;
	}

	void CloseCard()
	{
		cardOpen = false;
		lockedCol = -1;
		lockedRow = -1;
		lockedPlantId = 0;
		lockedCellBounds = {};
		cardLayout = {};
		hasCardLayout = false;
	}

	void CloseDetail()
	{
		detailOpen = false;
		detailDeck.clear();
		detailSelectedIdx = 0;
		detailLivePlantId = 0;
		leftScrollY = leftMaxScroll = leftContentH = 0;
		rightScrollY = rightMaxScroll = rightContentH = 0;
		draggingLeft = draggingRight = draggingRightThumb = dragMoved = false;
		pressedDeckIdx = -1;
	}

	void ClearAll()
	{
		ClearReveal();
		CloseCard();
		CloseDetail();
	}
};

std::unordered_map<const void*, InspectSession>& Sessions()
{
	static std::unordered_map<const void*, InspectSession> sSessions;
	return sSessions;
}

InspectSession& GetSession(const void* owner)
{
	return Sessions()[owner];
}

const InspectSession* FindSession(const void* owner)
{
	auto& map = Sessions();
	const auto it = map.find(owner);
	return it != map.end() ? &it->second : nullptr;
}

// ============================================================================
// Cell Lookup & Multi-Layer Gathering
// ============================================================================
std::vector<PlantEntry> GatherCellPlants(std::span<const PlantEntry> entries, int col, int row,
	LawnApp& app, bool enrichRemote, bool spectating, bool isCoop2P)
{
	std::vector<PlantEntry> out;
	for (const auto& e : entries)
	{
		if (e.column == col && e.row == row)
			out.push_back(enrichRemote ? EnrichRemoteEntry(app, e, spectating, isCoop2P) : e);
	}
	return out;
}

struct HitCellResult
{
	int col = -1;
	int row = -1;
	uint32_t frontId = 0;
	Rect cellBounds{};
	Rect badgeRect{};
};

std::optional<HitCellResult> FindCellAtPoint(std::span<const PlantEntry> entries, int x, int y,
	int offsetX, bool pool, bool roof)
{
	std::span<const PlantEntry> remaining(entries);
	while (!remaining.empty())
	{
		const auto cell = TakeCell(remaining);
		const auto& front = cell.front();
		const Rect bounds = ComputeCellBounds(front.column, front.row, CellHasCob(cell), offsetX, pool, roof);
		if (bounds.Contains(x, y))
		{
			return HitCellResult{front.column, front.row, front.id, bounds, ComputeCellBadgeRect(bounds)};
		}
	}
	return std::nullopt;
}

std::optional<HitCellResult> FindVisibleBadgeAtPoint(const InspectSession& s, const LawnApp& app,
	std::span<const PlantEntry> entries, int x, int y, int offsetX, bool pool, bool roof)
{
	const bool alwaysShow = app.mClientSettings.mAlwaysShowPlantInfoBadge;
	if (!alwaysShow)
	{
		// Only currently revealed cell's [!] OR currently locked card's cell [!] is visible!
		auto checkCell = [&](int col, int row) -> std::optional<HitCellResult> {
			if (col < 0 || row < 0)
				return std::nullopt;
			std::span<const PlantEntry> remaining(entries);
			while (!remaining.empty())
			{
				const auto cell = TakeCell(remaining);
				const auto& front = cell.front();
				if (front.column == col && front.row == row)
				{
					const Rect bounds = ComputeCellBounds(col, row, CellHasCob(cell), offsetX, pool, roof);
					const Rect badge = ComputeCellBadgeRect(bounds);
					if (BadgeHitRect(badge).Contains(x, y))
						return HitCellResult{col, row, front.id, bounds, badge};
					return std::nullopt;
				}
			}
			return std::nullopt;
		};
		if (RevealValid(s.revealCol, s.revealExpireMs, SDL_GetTicks()))
			if (auto hit = checkCell(s.revealCol, s.revealRow))
				return hit;
		if (s.cardOpen && (s.lockedCol != s.revealCol || s.lockedRow != s.revealRow))
			if (auto hit = checkCell(s.lockedCol, s.lockedRow))
				return hit;
		return std::nullopt;
	}

	// Always-on mode: check every valid plant cell's [!] badge.
	std::span<const PlantEntry> remaining(entries);
	while (!remaining.empty())
	{
		const auto cell = TakeCell(remaining);
		const auto& front = cell.front();
		const Rect bounds = ComputeCellBounds(front.column, front.row, CellHasCob(cell), offsetX, pool, roof);
		const Rect badge = ComputeCellBadgeRect(bounds);
		if (BadgeHitRect(badge).Contains(x, y))
			return HitCellResult{front.column, front.row, front.id, bounds, badge};
	}
	return std::nullopt;
}

// ============================================================================
// Detail Panel Deck Builder & Related Hex Collector
// ============================================================================
void BuildDetailDeck(InspectSession& s, LawnApp& app, Board* board, std::span<const PlantEntry> entries,
	SeedType focusSeed, uint32_t focusPlantId, bool spectating, bool isCoop2P)
{
	s.detailDeck.clear();
	s.detailLivePlantId = focusPlantId;

	auto addDeckItem = [&](SeedType seed, SeedType imitater, int starLevel, bool inDeck) {
		AddDetailPlant(s.detailDeck, seed, imitater, starLevel, inDeck);
	};

	auto starFromEntries = [&](SeedType seed) -> int {
		for (const auto& e : entries)
		{
			if (e.seed == seed)
			{
				if (e.starLevel > 0)
					return e.starLevel;
				int best = 0;
				for (const auto& fx : e.effects)
					if (fx.kind == Star)
						best = std::max<int>(best, fx.value);
				if (best > 0)
					return best;
			}
		}
		if (board && !spectating)
			return board->ActivePlantStarLevel(seed);
		if (!spectating && app.mPlayerInfo)
		{
			if (const auto* line = FindPlantStarLine(seed))
			{
				const auto& save = app.mPlayerInfo->GetPlantStarSave();
				if (save.MaxStarsEnabled())
					return 3;
				return PlantStarLevel(*line, save.GetStat(PlantStarPlantKey(seed), PlantStarStatKey(line->stat)));
			}
		}
		return 0;
	};

	if (spectating && app.mRelay)
	{
		const auto slots = app.mRelay->SyncV2SpectatorSeedSlots();
		if (!slots.empty())
		{
			for (const auto& sl : slots)
				addDeckItem(sl.seed, sl.imitater, sl.stars > 0 ? sl.stars : starFromEntries(sl.seed), true);
		}
		else
		{
			const int targetSeat = app.mRelay->SpectatorTarget();
			for (const auto& m : app.mRelay->GetRoom().members)
			{
				if (m.seat == targetSeat)
				{
					for (const auto& [seed, imit] : m.loadoutCards)
						addDeckItem(seed, imit, starFromEntries(seed), true);
					break;
				}
			}
		}
	}
	else if (isCoop2P && app.mRelay && app.mRelay->CoopHud())
	{
		for (const auto& slot : app.mRelay->CoopHud()->slots)
		{
			if (slot.seed >= NUM_SEED_TYPES)
				continue;
			const auto seed = static_cast<SeedType>(slot.seed);
			const auto imit = slot.imitater < NUM_SEED_TYPES ? static_cast<SeedType>(slot.imitater) : SEED_NONE;
			addDeckItem(seed, imit, starFromEntries(seed), true);
		}
	}
	else if (board && board->mSeedBank)
	{
		const int count = std::clamp(board->mSeedBank->mNumPackets, 0, SEEDBANK_MAX);
		for (int i = 0; i < count; ++i)
		{
			const auto& pkt = board->mSeedBank->mSeedPackets[i];
			if (pkt.mPacketType == SEED_NONE || pkt.mPacketType >= NUM_SEED_TYPES)
				continue;
			addDeckItem(pkt.mPacketType, pkt.mImitaterType, board->ActivePlantStarLevel(pkt.mPacketType), true);
		}
	}

	AppendFieldPlants(s.detailDeck, entries, starFromEntries);

	int focusIdx = -1;
	for (int i = 0; i < static_cast<int>(s.detailDeck.size()); ++i)
	{
		const auto& item = s.detailDeck[static_cast<size_t>(i)];
		if (item.seed == focusSeed || (item.seed == SEED_IMITATER && item.imitater == focusSeed))
		{
			focusIdx = i;
			break;
		}
	}
	if (focusIdx < 0 && focusSeed != SEED_NONE && focusSeed < NUM_SEED_TYPES)
	{
		addDeckItem(focusSeed, SEED_NONE, starFromEntries(focusSeed), false);
		focusIdx = static_cast<int>(s.detailDeck.size()) - 1;
	}
	s.detailSelectedIdx = std::clamp(focusIdx >= 0 ? focusIdx : 0, 0, std::max(0, static_cast<int>(s.detailDeck.size()) - 1));
	s.rightScrollY = 0;

	// Auto-scroll left deck list so the selected plant is cleanly visible.
	const auto lo = ComputeDetailPanelLayout();
	constexpr int rowPitch = 48; // 44px row + 4px gap
	s.leftContentH = std::max(0, static_cast<int>(s.detailDeck.size()) * rowPitch + 4);
	s.leftMaxScroll = std::max(0, s.leftContentH - lo.leftViewport.mHeight);
	const int targetY = s.detailSelectedIdx * rowPitch - (lo.leftViewport.mHeight - rowPitch) / 2;
	s.leftScrollY = std::clamp(targetY, 0, s.leftMaxScroll);
}

enum class HexMatchCategory : uint8_t
{
	Exclusive = 0,
	Family = 1,
	Global = 2,
};

struct MatchedHexRow
{
	HexMatchCategory category;
	const RelayPerkDefinition* def;
	RelayPerkQuality quality;
	int stacks;
	bool fromTransmutation;
};

bool IsGlobalHexRelevantToPlant(const RelayPerkDefinition& def, SeedType seed)
{
	using enum RelayPerkEffect;
	const bool makesSun = Plant::ProducesSun(seed);
	const bool produces = makesSun || seed == SEED_MARIGOLD;
	const bool attacks = UsesAttackRate(seed);
	const bool firesProj = FiresProjectile(seed);
	const bool dealsDmg = DealsDirectDamage(seed);
	switch (def.effect)
	{
	case Damage:
	case Execute:
	case FinalExecution:
	case CriticalRhythm:
		return dealsDmg;
	case PlantRate:
	case Haste:
	case Intensity:
		return attacks || produces;
	case PlantHealth:
	case Stats:
	case SeedCooldown:
	case DoubleMagazine:
	case SlotMachine:
	case ChosenOne:
		return true;
	case SunProductionRate:
	case Production:
		return makesSun;
	case ProductionOnly:
		return produces;
	case SlowTempo:
		return firesProj;
	case TapDance:
		return attacks;
	case FlowerDiscount:
		return seed == SEED_SUNFLOWER || seed == SEED_TWINSUNFLOWER || seed == SEED_MARIGOLD || seed == SEED_PRIMAL_SUNFLOWER;
	default:
		return false;
	}
}

std::vector<MatchedHexRow> CollectRelatedHexes(const RelayPerkState* perks, SeedType seed)
{
	std::vector<MatchedHexRow> out;
	if (!perks || seed == SEED_NONE || seed >= NUM_SEED_TYPES)
		return out;
	const PlantFamily family = GetPlantFamily(seed);
	for (const auto& held : perks->HeldPerks())
	{
		if (!held.definition || held.level <= 0)
			continue;
		const auto& def = *held.definition;
		std::optional<HexMatchCategory> cat;
		if (!def.plants.empty())
		{
			if (RelayPerkState::AppliesTo(def, seed))
				cat = HexMatchCategory::Exclusive;
		}
		else if (def.family != PlantFamily::None)
		{
			if (def.family == family)
				cat = HexMatchCategory::Family;
		}
		else if (IsGlobalHexRelevantToPlant(def, seed))
		{
			cat = HexMatchCategory::Global;
		}
		if (!cat)
			continue;

		// Merge duplicate (def, quality) stacks cleanly
		bool merged = false;
		for (auto& existing : out)
		{
			if (existing.def == &def && existing.quality == held.quality)
			{
				existing.stacks += held.level;
				existing.fromTransmutation |= held.fromTransmutation;
				merged = true;
				break;
			}
		}
		if (!merged)
			out.push_back({*cat, &def, held.quality, held.level, held.fromTransmutation});
	}
	std::ranges::stable_sort(out, [](const MatchedHexRow& a, const MatchedHexRow& b) {
		return static_cast<int>(a.category) < static_cast<int>(b.category);
	});
	return out;
}

// ============================================================================
// Renderers: Layer 2 Badges, Layer 4 Floating Card, Layer 4 Big Detail Panel
// ============================================================================
void DrawBadgesImpl(const InspectSession& s, LawnApp& app, Graphics* g,
	std::span<const PlantEntry> entries, int offsetX, bool pool, bool roof)
{
	if (!g || entries.empty())
		return;
	const bool alwaysShow = app.mClientSettings.mAlwaysShowPlantInfoBadge;
	const uint64_t now = SDL_GetTicks();

	if (alwaysShow)
	{
		std::span<const PlantEntry> remaining(entries);
		while (!remaining.empty())
		{
			const auto cell = TakeCell(remaining);
			const auto& front = cell.front();
			const Rect bounds = ComputeCellBounds(front.column, front.row, CellHasCob(cell), offsetX, pool, roof);
			const Rect badge = ComputeCellBadgeRect(bounds);
			const bool active = s.cardOpen && s.lockedCol == front.column && s.lockedRow == front.row;
			const bool hovered = s.pointerIn && !s.detailOpen && BadgeHitRect(badge).Contains(s.mouseX, s.mouseY);
			DrawBadgeIcon(app, g, badge, hovered, active, (hovered || active) ? 1.0f : 0.90f);
		}
		return;
	}

	// On-demand mode: draw badge on currently revealed cell (and on locked card's cell if open).
	auto drawForCell = [&](int col, int row, uint64_t sinceMs, bool active) {
		if (col < 0 || row < 0)
			return;
		std::span<const PlantEntry> remaining(entries);
		while (!remaining.empty())
		{
			const auto cell = TakeCell(remaining);
			const auto& front = cell.front();
			if (front.column == col && front.row == row)
			{
				const Rect bounds = ComputeCellBounds(col, row, CellHasCob(cell), offsetX, pool, roof);
				const Rect badge = ComputeCellBadgeRect(bounds);
				const bool hovered = s.pointerIn && !s.detailOpen && BadgeHitRect(badge).Contains(s.mouseX, s.mouseY);
				const float alpha = active ? 1.0f : std::min(1.0f, static_cast<float>(now >= sinceMs ? now - sinceMs : 0) / 140.0f);
				DrawBadgeIcon(app, g, badge, hovered, active, alpha);
				return;
			}
		}
	};

	if (s.cardOpen)
		drawForCell(s.lockedCol, s.lockedRow, 0, true);
	if (s.revealCol >= 0 && (!s.cardOpen || s.revealCol != s.lockedCol || s.revealRow != s.lockedRow))
		drawForCell(s.revealCol, s.revealRow, s.revealSinceMs, false);
}

void DrawFloatingCardImpl(InspectSession& s, LawnApp& app, Graphics* g,
	std::span<const PlantEntry> entries, int boardWidth, int offsetX, bool pool, bool roof, bool enrichRemote)
{
	if (!g || !s.cardOpen || s.detailOpen)
		return;
	auto cellPlants = GatherCellPlants(entries, s.lockedCol, s.lockedRow, app, enrichRemote, s.isSpectator, s.isCoop2P);
	if (cellPlants.empty())
	{
		s.CloseCard();
		return;
	}
	const PlantEntry* selected = nullptr;
	for (const auto& p : cellPlants)
	{
		if (p.id == s.lockedPlantId)
		{
			selected = &p;
			break;
		}
	}
	if (!selected)
	{
		selected = &cellPlants.front();
		s.lockedPlantId = selected->id;
	}

	const bool hasCob = std::ranges::any_of(cellPlants, [](const PlantEntry& p) { return p.seed == SEED_COBCANNON; });
	s.lockedCellBounds = ComputeCellBounds(s.lockedCol, s.lockedRow, hasCob, offsetX, pool, roof);
	const auto statItems = BuildFloatingCardStats(app, *selected, ShowLiveCrit(enrichRemote));
	s.cardLayout = ComputeFloatingCardLayout(boardWidth, s.lockedCellBounds, cellPlants, static_cast<int>(statItems.size()));
	s.hasCardLayout = true;

	const auto& lo = s.cardLayout;
	Graphics draw(*g);
	const Color ink(62, 38, 22);
	const Color mutedInk(122, 96, 68);

	// Warm parchment frame with dark brown carved outline (consistent with PvZ parchment style)
	BattleHud::DrawBeveledRect(&draw, lo.card.mX, lo.card.mY, lo.card.mWidth, lo.card.mHeight, 2, Color(88, 54, 28, 250));
	BattleHud::DrawBeveledRect(&draw, lo.card.mX + 2, lo.card.mY + 2, lo.card.mWidth - 4, lo.card.mHeight - 4, 2, Color(246, 218, 166, 250));
	BattleHud::DrawBeveledOutline(&draw, lo.card.mX + 3, lo.card.mY + 3, lo.card.mWidth - 6, lo.card.mHeight - 6, 1, Color(196, 152, 92, 180));

	// 1. Top Header: Name + Star glyphs + Crit rate
	const std::string plantName = Plant::GetNameString(selected->seed, SEED_NONE);
	const bool hasStarLine = FindPlantStarLine(selected->seed) != nullptr;
	const std::string starsText = FormatStarGlyphs(selected->starLevel, hasStarLine);
	const auto rateStr = selected->criticalRateBasisPoints % 100 == 0
		? std::to_string(selected->criticalRateBasisPoints / 100)
		: std::format("{:.2f}", selected->criticalRateBasisPoints / 100.0);
	const std::string critLabel = std::vformat(app.GetString("PLANT_STATUS_CRITICAL_RATE", "Crit Rate {}%"),
		std::make_format_args(rateStr));

	_Font* nameFont = RelaySlateUi::HudFont(14);
	_Font* smallFont = RelaySlateUi::HudFont(11);
	const int critW = ShowLiveCrit(enrichRemote) ? (smallFont ? std::min(110, smallFont->StringWidth(critLabel) + 6) : 90) : 0;
	const int starsW = (hasStarLine && smallFont) ? smallFont->StringWidth(starsText) + 8 : 0;
	const int nameMaxW = std::max(40, lo.header.mWidth - critW - starsW - 4);
	const std::string fittedName = RelaySlateUi::TruncateUtf8(plantName, nameFont, nameMaxW);
	const int actualNameW = nameFont ? nameFont->StringWidth(fittedName) : 60;

	RelaySlateUi::DrawTextClipped(&draw, fittedName, nameFont, ink,
		{lo.header.mX, lo.header.mY, actualNameW + 2, lo.header.mHeight}, DS_ALIGN_LEFT, false);
	if (hasStarLine)
	{
		RelaySlateUi::DrawTextClipped(&draw, starsText, smallFont, Color(184, 114, 16),
			{lo.header.mX + actualNameW + 6, lo.header.mY + 1, starsW, lo.header.mHeight}, DS_ALIGN_LEFT, false);
	}
	if (critW)
		RelaySlateUi::DrawTextClipped(&draw, critLabel, smallFont, Color(116, 72, 34),
		{lo.header.mX + lo.header.mWidth - critW, lo.header.mY + 1, critW, lo.header.mHeight}, DS_ALIGN_RIGHT, false);

	// 2. Multi-layer tabs (only when cell has >= 2 plants)
	for (size_t i = 0; i < lo.tabs.size() && i < cellPlants.size(); ++i)
	{
		const auto& [pid, tabRect] = lo.tabs[i];
		const bool isSel = pid == selected->id;
		const bool isHov = s.pointerIn && tabRect.Contains(s.mouseX, s.mouseY);
		const std::string tabName = Plant::GetNameString(cellPlants[i].seed, SEED_NONE);
		const Color tabBg = isSel ? Color(118, 78, 36, 245) : (isHov ? Color(224, 186, 128, 240) : Color(234, 200, 144, 230));
		const Color tabBorder = isSel ? Color(245, 215, 110, 255) : Color(176, 134, 78, 210);
		const Color tabText = isSel ? Color(245, 215, 110, 255) : ink;
		RelaySlateUi::DrawClosedBeveledBox(&draw, {tabRect.mX, tabRect.mY, tabRect.mWidth, tabRect.mHeight}, 2, tabBg, tabBorder, 1, false);
		RelaySlateUi::DrawTextClipped(&draw, tabName, smallFont, tabText,
			{tabRect.mX + 4, tabRect.mY, std::max(1, tabRect.mWidth - 8), tabRect.mHeight}, DS_ALIGN_CENTER, isSel);
	}

	// 3. Dynamic 2-column Live Stats Box
	BattleHud::DrawBeveledRect(&draw, lo.statsBox.mX, lo.statsBox.mY, lo.statsBox.mWidth, lo.statsBox.mHeight, 2, Color(236, 200, 142, 235));
	BattleHud::DrawBeveledOutline(&draw, lo.statsBox.mX, lo.statsBox.mY, lo.statsBox.mWidth, lo.statsBox.mHeight, 2, Color(192, 148, 88, 210));
	const int colW = (lo.statsBox.mWidth - 16) / 2;
	for (size_t i = 0; i < statItems.size(); ++i)
	{
		const int col = static_cast<int>(i % 2);
		const int row = static_cast<int>(i / 2);
		const int sx = lo.statsBox.mX + 8 + col * (colW + 4);
		const int sy = lo.statsBox.mY + 4 + row * 18;
		RelaySlateUi::DrawTextClipped(&draw, statItems[i], smallFont, ink, {sx, sy, colW, 18}, DS_ALIGN_LEFT, false);
	}

	// 4. Compact 1-Line Star Summary Strip (zero blank gap, single source of truth)
	BattleHud::DrawBeveledRect(&draw, lo.starStrip.mX, lo.starStrip.mY, lo.starStrip.mWidth, lo.starStrip.mHeight, 2,
		selected->starLevel > 0 ? Color(232, 194, 130, 235) : Color(234, 206, 158, 200));
	BattleHud::DrawBeveledOutline(&draw, lo.starStrip.mX, lo.starStrip.mY, lo.starStrip.mWidth, lo.starStrip.mHeight, 2,
		selected->starLevel > 0 ? Color(196, 140, 58, 220) : Color(192, 160, 114, 175));
	std::string starSummary;
	Color starCol = mutedInk;
	if (!hasStarLine)
	{
		starSummary = app.GetString("PLANT_STATUS_STAR_NONE", "No star effects");
	}
	else if (selected->starLevel == 0)
	{
		starSummary = app.GetString("PLANT_STATUS_STAR_LOCKED", "No star effect unlocked");
	}
	else
	{
		const int lvl = std::clamp<int>(selected->starLevel, 1, 3);
		const std::string reward = GetAlmanacStarRewardText(&app, selected->seed, lvl - 1);
		if (!reward.empty())
			starSummary = std::vformat(app.GetString("PLANT_STATUS_STAR_ACTIVE_SHORT", "Active {}*: {}"),
				std::make_format_args(lvl, reward));
		else
			starSummary = std::format("{}★", lvl);
		starCol = Color(112, 62, 14);
	}
	RelaySlateUi::DrawTextClipped(&draw, starSummary, smallFont, starCol,
		{lo.starStrip.mX + 7, lo.starStrip.mY, std::max(1, lo.starStrip.mWidth - 14), lo.starStrip.mHeight}, DS_ALIGN_LEFT, false);

	// 5. Bottom Interactive Action Bar: Left [!] Always-On Toggle + Right "详情 >"
	const bool toggleHov = s.pointerIn && lo.toggleBtn.Contains(s.mouseX, s.mouseY);
	const bool detailHov = s.pointerIn && lo.detailBtn.Contains(s.mouseX, s.mouseY);
	DrawToggleSwitch(app, &draw, lo.toggleBtn, app.mClientSettings.mAlwaysShowPlantInfoBadge, toggleHov);
	DrawWoodButton(&draw, lo.detailBtn, app.GetString("PLANT_STATUS_DETAIL_BUTTON", "Details >"), smallFont, detailHov, false);
}

void DrawDetailPanelFrame(LawnApp& app, Graphics* g, const DetailPanelLayout& lo)
{
	if (GLImage* panelImg = UiTexCache().Get(app, PlantTexId::DetailPanel))
	{
		Graphics draw(*g);
		draw.SetLinearBlend(true);
		draw.DrawImage(panelImg, lo.panel, Rect(0, 0, panelImg->mWidth, panelImg->mHeight));
		return;
	}
	// Graceful pure-code fallback matching the exact same layout rects!
	const Rect& p = lo.panel;
	RelaySlateUi::DrawClosedBeveledBox(g, {p.mX, p.mY + 26, p.mWidth, p.mHeight - 26}, 2,
		Color(124, 76, 38, 252), Color(62, 34, 16, 255), 2, false);
	RelaySlateUi::DrawClosedBeveledBox(g, {lo.titlePlaque.mX - 10, lo.titlePlaque.mY - 2, lo.titlePlaque.mWidth + 20, lo.titlePlaque.mHeight + 4}, 2,
		Color(142, 88, 42, 255), Color(72, 40, 18, 255), 2, false);
	RelaySlateUi::DrawClosedBeveledBox(g, {lo.leftViewport.mX - 6, lo.leftViewport.mY - 6, lo.leftViewport.mWidth + 12, lo.leftViewport.mHeight + 12}, 2,
		Color(88, 52, 26, 250), Color(54, 30, 14, 255), 2, true);
	RelaySlateUi::DrawClosedBeveledBox(g, {lo.rightViewport.mX - 16, lo.rightViewport.mY - 14, lo.rightViewport.mWidth + 32, lo.rightViewport.mHeight + 62}, 2,
		Color(244, 218, 170, 252), Color(168, 124, 72, 255), 2, false);
}

void DrawDetailPanelImpl(InspectSession& s, LawnApp& app, Board* board, Graphics* g, std::span<const PlantEntry> entries)
{
	if (!g || !s.detailOpen)
		return;

	const auto lo = ComputeDetailPanelLayout();

	// 1. Full-screen semi-transparent dark modal backdrop (covers 4:3 and panoramic widescreen)
	{
		Graphics dim(*g);
		dim.SetColor(Color(0, 0, 0, 155));
		dim.FillFullScreenRect();
	}

	// 2. Main 2x carved wooden + parchment frame (NO extra dark box behind the PNG!)
	DrawDetailPanelFrame(app, g, lo);

	// 3. Top wooden plaque centered title + top-right × close button + bottom-right 返回战斗
	RelaySlateUi::DrawTextClipped(g, app.GetString("PLANT_DETAIL_TITLE", "Level Plant Details"),
		RelaySlateUi::HudFont(19), Color(245, 215, 110),
		{lo.titlePlaque.mX, lo.titlePlaque.mY, lo.titlePlaque.mWidth, lo.titlePlaque.mHeight}, DS_ALIGN_CENTER, true);

	const bool closeHov = s.pointerIn && lo.closeBtn.Contains(s.mouseX, s.mouseY);
	DrawWoodButton(g, lo.closeBtn, "\xC3\x97", RelaySlateUi::HudFont(15), closeHov, false); // ×

	const bool backHov = s.pointerIn && lo.backBtn.Contains(s.mouseX, s.mouseY);
	DrawWoodButton(g, lo.backBtn, app.GetString("PLANT_DETAIL_BACK_TO_BATTLE", "Back to Battle"),
		RelaySlateUi::HudFont(13), backHov, false);

	// 4. Left Column: Level Deck Plant List (scrollable, clipped)
	constexpr int rowH = 44;
	constexpr int rowGap = 4;
	constexpr int rowPitch = rowH + rowGap;
	s.leftContentH = std::max(0, static_cast<int>(s.detailDeck.size()) * rowPitch + 4);
	s.leftMaxScroll = std::max(0, s.leftContentH - lo.leftViewport.mHeight);
	s.leftScrollY = std::clamp(s.leftScrollY, 0, s.leftMaxScroll);
	const int rowW = lo.leftViewport.mWidth - (s.leftMaxScroll > 0 ? 11 : 4);

	{
		Graphics leftG(*g);
		leftG.ClipRect(lo.leftViewport.mX, lo.leftViewport.mY, lo.leftViewport.mWidth, lo.leftViewport.mHeight);
		for (int i = 0; i < static_cast<int>(s.detailDeck.size()); ++i)
		{
			const int ry = lo.leftViewport.mY + 2 + i * rowPitch - s.leftScrollY;
			if (ry + rowH < lo.leftViewport.mY || ry > lo.leftViewport.mY + lo.leftViewport.mHeight)
				continue;
			const Rect rowRect(lo.leftViewport.mX + 2, ry, rowW, rowH);
			const auto& item = s.detailDeck[static_cast<size_t>(i)];
			const bool isSel = (i == s.detailSelectedIdx);
			const bool isHov = !s.dragMoved && s.pointerIn && lo.leftViewport.Contains(s.mouseX, s.mouseY) &&
				rowRect.Contains(s.mouseX, s.mouseY);

			const Color bg = isSel ? Color(128, 86, 36, 238)
				: isHov ? Color(108, 70, 32, 200)
				: Color(72, 42, 20, 170);
			const Color border = isSel ? Color(245, 215, 110, 255)
				: isHov ? Color(202, 158, 90, 200)
				: Color(114, 72, 38, 135);
			RelaySlateUi::DrawClosedBeveledBox(&leftG, {rowRect.mX, rowRect.mY, rowRect.mWidth, rowRect.mHeight},
				2, bg, border, isSel ? 2 : 1, false);

			// Native plant card thumbnail (0.56x = 28x39, auto-supports all classic + 6+ PvZ2 ext plants + Imitater)
			constexpr float thumbScale = 0.54f;
			const float tx = static_cast<float>(rowRect.mX + 5);
			const float ty = static_cast<float>(rowRect.mY + 3);
			{
				Graphics pktG(leftG);
				pktG.SetLinearBlend(true);
				pktG.ClipRect(rowRect.mX + 4, rowRect.mY + 2, 30, rowH - 4);
				pktG.SetScale(thumbScale, thumbScale, tx, ty);
				DrawSeedPacket(&pktG, tx, ty, item.seed, item.imitater, 0.0f, 255, false, false);
			}

			const int textX = rowRect.mX + 38;
			const int textW = std::max(1, rowRect.mWidth - 43);
			const std::string name = Plant::GetNameString(item.seed, item.imitater);
			RelaySlateUi::DrawTextClipped(&leftG, name, RelaySlateUi::HudFont(12),
				isSel ? Color(245, 215, 110) : Color(246, 236, 214),
				{textX, rowRect.mY + 4, textW, 18}, DS_ALIGN_LEFT, true);

			const SeedType starSeed = item.seed;
			const bool hasLine = FindPlantStarLine(starSeed) != nullptr;
			if (hasLine)
			{
				const std::string stars = FormatStarGlyphs(item.starLevel, true);
				RelaySlateUi::DrawTextClipped(&leftG, stars, RelaySlateUi::HudFont(11),
					item.starLevel > 0 ? Color(245, 200, 74) : Color(166, 134, 96),
					{textX, rowRect.mY + 23, textW, 16}, DS_ALIGN_LEFT, false);
			}
			else if (!item.inDeck)
			{
				RelaySlateUi::DrawTextClipped(&leftG, app.GetString("PLANT_DETAIL_ON_LAWN_TAG", "On Lawn"),
					RelaySlateUi::HudFont(10), Color(204, 174, 128),
					{textX, rowRect.mY + 23, textW, 16}, DS_ALIGN_LEFT, false);
			}
		}
	}
	DrawScrollbar(g, lo.leftScrollbar, s.leftScrollY, s.leftMaxScroll, s.leftContentH, true, s.draggingLeft);

	// 5. Right Column: Parchment Scrollable Detail View
	if (s.detailDeck.empty())
		return;
	s.detailSelectedIdx = std::clamp(s.detailSelectedIdx, 0, static_cast<int>(s.detailDeck.size()) - 1);
	const auto& selItem = s.detailDeck[static_cast<size_t>(s.detailSelectedIdx)];
	const SeedType displaySeed = selItem.seed;
	const SeedType displayImitater = selItem.imitater;
	const SeedType effectiveSeed = (displaySeed == SEED_IMITATER && displayImitater != SEED_NONE) ? displayImitater : displaySeed;

	// Find matching live plant entry if one exists on the lawn
	const PlantEntry* liveEntry = nullptr;
	if (s.detailLivePlantId != 0)
	{
		for (const auto& e : entries)
			if (e.id == s.detailLivePlantId && (e.seed == displaySeed || e.seed == effectiveSeed))
			{
				liveEntry = &e;
				break;
			}
	}
	if (!liveEntry)
	{
		for (const auto& e : entries)
			if (e.seed == effectiveSeed || e.seed == displaySeed)
			{
				liveEntry = &e;
				break;
			}
	}
	std::optional<PlantEntry> enrichedLive;
	if (liveEntry)
		enrichedLive = (s.isSpectator || s.isCoop2P)
			? EnrichRemoteEntry(app, *liveEntry, s.isSpectator, s.isCoop2P)
			: *liveEntry;

	const RelayPerkState* perks = ResolveRelevantPerks(app, s.isSpectator, s.isCoop2P);
	const int starLevel = selItem.starLevel;
	const PlantStarLine* starLine = FindPlantStarLine(displaySeed);
	const PlantStarTier starTier = (starLine && starLevel > 0) ? PlantStarEffectsForLevel(*starLine, starLevel) : PlantStarTier{};

	// Compute trophy final damage bonus (Silver/Gold Sunflower)
	int trophySelfPct = 0, trophyMatePct = 0, trophyTier = 0;
	if (board && !s.isSpectator)
		board->GetSunflowerTrophyBonusBreakdown(trophySelfPct, trophyMatePct, trophyTier);
	const int trophyTotalPct = trophySelfPct + trophyMatePct;

	// Pre-compute content blocks & exact total height for scrolling
	const int contentW = lo.rightViewport.mWidth - 14; // reserve 10px for scrollbar + padding
	_Font* titleFont = RelaySlateUi::HudFont(16);
	_Font* sectionFont = RelaySlateUi::HudFont(13);
	_Font* bodyFont = RelaySlateUi::HudFont(11);
	_Font* smallFont = RelaySlateUi::HudFont(10);
	const Color ink(56, 32, 16);
	const Color subInk(108, 74, 42);
	const Color inactiveInk(128, 110, 88);

	// Prepare overview stat lines
	const int baseHp = BasePlantHealth(effectiveSeed);
	const int hpBonus = enrichedLive ? enrichedLive->healthBonusPercent
		: static_cast<int>((perks ? perks->HealthBonusPercent(effectiveSeed) : 0) + starTier.healthPercent);
	const int resolvedHp = AttributeResolution::ResolveAdditiveValue(baseHp, 0.0, hpBonus / 100.0, 1.0);
	std::string hpValStr = hpBonus != 0
		? std::format("{} ({})", resolvedHp, FormatSignedPercent(hpBonus))
		: std::to_string(baseHp);
	const std::string ovHp = std::vformat(app.GetString("PLANT_DETAIL_BASE_HP", "HP {}"), std::make_format_args(hpValStr));

	const int baseCdTicks = Plant::GetRefreshTime(displaySeed, displayImitater);
	int liveCdTicks = baseCdTicks;
	if (perks && baseCdTicks > 0)
		liveCdTicks = perks->SeedCooldown(baseCdTicks, effectiveSeed, starTier.cooldownReducePercent);
	std::string cdValStr = (liveCdTicks != baseCdTicks)
		? std::format("{} -> {}", FormatTenthsSeconds(baseCdTicks), FormatTenthsSeconds(liveCdTicks))
		: FormatTenthsSeconds(baseCdTicks);
	const std::string ovCd = std::vformat(app.GetString("PLANT_DETAIL_COOLDOWN", "Cooldown {}s"), std::make_format_args(cdValStr));

	std::string ovPrimary;
	if (Plant::ProducesSun(effectiveSeed))
	{
		const std::string sunOut = BasePlantSunOutput(effectiveSeed);
		ovPrimary = std::vformat(app.GetString("PLANT_DETAIL_BASE_SUN", "Base Sun {}"), std::make_format_args(sunOut));
	}
	else if (const int baseDmg = BasePlantDamage(effectiveSeed); baseDmg > 0)
	{
		const int dmgBonus = enrichedLive ? enrichedLive->damageBonusPercent
			: static_cast<int>((perks ? perks->DamageBonusPercent(effectiveSeed) : 0) + starTier.damagePercent);
		std::string dmgValStr = dmgBonus != 0
			? std::format("{} ({})", baseDmg, FormatSignedPercent(dmgBonus))
			: std::to_string(baseDmg);
		ovPrimary = std::vformat(app.GetString("PLANT_DETAIL_BASE_DAMAGE", "Base Dmg {}"), std::make_format_args(dmgValStr));
	}

	std::string ovSpeed;
	if (UsesAttackRate(effectiveSeed))
	{
		const int spd = enrichedLive ? enrichedLive->speedBonusPercent
			: static_cast<int>((perks ? perks->RateBonusPercent(RelayPerkEffect::PlantRate, effectiveSeed) : 0) + starTier.ratePercent);
		const auto spdStr = FormatSignedPercent(spd);
		ovSpeed = std::vformat(app.GetString("PLANT_STATUS_STAT_ATTACK_SPEED", "Atk Spd {}"), std::make_format_args(spdStr));
	}
	else if (Plant::ProducesSun(effectiveSeed) || effectiveSeed == SEED_MARIGOLD)
	{
		const auto eff = Plant::ProducesSun(effectiveSeed) ? RelayPerkEffect::SunProductionRate : RelayPerkEffect::ProductionOnly;
		const int spd = enrichedLive ? enrichedLive->speedBonusPercent
			: static_cast<int>((perks ? perks->RateBonusPercent(eff, effectiveSeed) : 0) + starTier.ratePercent);
		const auto spdStr = FormatSignedPercent(spd);
		ovSpeed = std::vformat(app.GetString("PLANT_STATUS_STAT_PROD_SPEED", "Prod Spd {}"), std::make_format_args(spdStr));
	}

	// Prepare 1-3 Star blocks (SINGLE SOURCE OF TRUTH: GetAlmanacStarRewardText)
	struct StarBlock
	{
		int tier;
		bool active;
		std::vector<std::string> lines;
		int height;
	};
	std::vector<StarBlock> starBlocks;
	if (starLine)
	{
		for (int t = 1; t <= 3; ++t)
		{
			std::string desc = GetAlmanacStarRewardText(&app, displaySeed, t - 1);
			auto lines = WrapUtf8Lines(bodyFont, desc, contentW - 20);
			if (lines.empty())
				lines.emplace_back("-");
			const int h = 24 + static_cast<int>(lines.size()) * 16 + 6;
			starBlocks.push_back({t, starLevel >= t, std::move(lines), h});
		}
	}

	// Prepare related hex blocks
	struct HexBlock
	{
		MatchedHexRow row;
		std::string title;
		std::vector<std::string> lines;
		int height;
	};
	std::vector<HexBlock> hexBlocks;
	for (const auto& m : CollectRelatedHexes(perks, effectiveSeed))
	{
		std::string title = RelayPerkTitle(&app, *m.def, m.quality, m.fromTransmutation);
		if (m.stacks > 1)
			title += std::format(" x{}", m.stacks);
		const std::string desc = RelayPerkDescription(&app, *m.def, m.quality);
		auto lines = WrapUtf8Lines(bodyFont, desc, contentW - 20);
		const int h = 24 + static_cast<int>(lines.size()) * 16 + 6;
		hexBlocks.push_back({m, std::move(title), std::move(lines), h});
	}

	// Measure total scrollable height
	constexpr int overviewH = 92;
	int totalH = 4 + overviewH + (trophyTotalPct > 0 ? 22 : 0) + 10;
	totalH += 24; // Star section header
	if (starBlocks.empty())
		totalH += 24;
	else
		for (const auto& sb : starBlocks)
			totalH += sb.height + 5;
	totalH += 8 + 24; // Hex section header
	if (hexBlocks.empty())
		totalH += 24;
	else
		for (const auto& hb : hexBlocks)
			totalH += hb.height + 5;
	totalH += 8;

	s.rightContentH = totalH;
	s.rightMaxScroll = std::max(0, s.rightContentH - lo.rightViewport.mHeight);
	s.rightScrollY = std::clamp(s.rightScrollY, 0, s.rightMaxScroll);

	// Draw right scrollable content clipped to parchment viewport
	{
		Graphics rightG(*g);
		rightG.ClipRect(lo.rightViewport.mX, lo.rightViewport.mY, lo.rightViewport.mWidth, lo.rightViewport.mHeight);
		int cy = lo.rightViewport.mY + 4 - s.rightScrollY;
		const int cx = lo.rightViewport.mX + 2;

		// --- Section A: Top Overview ---
		{
			const Rect ovRect(cx, cy, contentW, overviewH);
			BattleHud::DrawBeveledRect(&rightG, ovRect.mX, ovRect.mY, ovRect.mWidth, ovRect.mHeight, 2, Color(235, 204, 152, 210));
			BattleHud::DrawBeveledOutline(&rightG, ovRect.mX, ovRect.mY, ovRect.mWidth, ovRect.mHeight, 2, Color(184, 142, 86, 200));

			// Plant portrait frame (scaled DrawSeedPacket = 100% centered for all classic + ext plants)
			const Rect portBox(ovRect.mX + 8, ovRect.mY + 8, 58, 76);
			RelaySlateUi::DrawClosedBeveledBox(&rightG, {portBox.mX, portBox.mY, portBox.mWidth, portBox.mHeight}, 2,
				Color(216, 180, 126, 235), Color(142, 98, 52, 240), 1, true);
			constexpr float portScale = 0.94f;
			const float px = static_cast<float>(portBox.mX + 5);
			const float py = static_cast<float>(portBox.mY + 5);
			{
				Graphics pktG(rightG);
				pktG.SetLinearBlend(true);
				pktG.ClipRect(portBox.mX + 2, portBox.mY + 2, portBox.mWidth - 4, portBox.mHeight - 4);
				pktG.SetScale(portScale, portScale, px, py);
				DrawSeedPacket(&pktG, px, py, displaySeed, displayImitater, 0.0f, 255, false, false);
			}

			const int infoX = portBox.mX + portBox.mWidth + 10;
			const int infoW = ovRect.mX + ovRect.mWidth - infoX - 8;

			// Name + Star badge + Sun cost
			const std::string fullName = Plant::GetNameString(displaySeed, displayImitater);
			const int cost = Plant::GetCost(displaySeed, displayImitater);
			const std::string costText = std::vformat(app.GetString("PLANT_DETAIL_SUN_COST", "Sun {}"), std::make_format_args(cost));
			const int costW = bodyFont ? bodyFont->StringWidth(costText) + 12 : 58;
			RelaySlateUi::DrawTextClipped(&rightG, fullName, titleFont, ink,
				{infoX, ovRect.mY + 6, std::max(40, infoW - costW - 4), 22}, DS_ALIGN_LEFT, false);
			// Sun cost pill
			const Rect costPill(infoX + infoW - costW, ovRect.mY + 8, costW, 18);
			RelaySlateUi::DrawClosedBeveledBox(&rightG, {costPill.mX, costPill.mY, costPill.mWidth, costPill.mHeight}, 2,
				Color(246, 212, 118, 230), Color(178, 128, 42, 220), 1, false);
			RelaySlateUi::DrawTextClipped(&rightG, costText, smallFont, Color(86, 48, 12),
				{costPill.mX + 2, costPill.mY, costPill.mWidth - 4, costPill.mHeight}, DS_ALIGN_CENTER, false);

			if (starLine)
			{
				RelaySlateUi::DrawTextClipped(&rightG, FormatStarGlyphs(starLevel, true), bodyFont, Color(184, 114, 16),
					{infoX, ovRect.mY + 27, 80, 16}, DS_ALIGN_LEFT, false);
			}
			// 2x2 overview stats grid
			const int gColW = (infoW - 4) / 2;
			const int gY0 = ovRect.mY + 46;
			const int gY1 = ovRect.mY + 65;
			RelaySlateUi::DrawTextClipped(&rightG, ovHp, bodyFont, ink, {infoX, gY0, gColW, 17}, DS_ALIGN_LEFT, false);
			RelaySlateUi::DrawTextClipped(&rightG, ovCd, bodyFont, ink, {infoX + gColW + 4, gY0, gColW, 17}, DS_ALIGN_LEFT, false);
			if (!ovPrimary.empty())
				RelaySlateUi::DrawTextClipped(&rightG, ovPrimary, bodyFont, ink, {infoX, gY1, gColW, 17}, DS_ALIGN_LEFT, false);
			if (!ovSpeed.empty())
				RelaySlateUi::DrawTextClipped(&rightG, ovSpeed, bodyFont, ink, {infoX + gColW + 4, gY1, gColW, 17}, DS_ALIGN_LEFT, false);
		}
		cy += overviewH + 4;

		if (trophyTotalPct > 0)
		{
			const std::string trophyStr = std::vformat(app.GetString("PLANT_DETAIL_TROPHY_BONUS", "Sunflower Final Dmg +{}%"),
				std::make_format_args(trophyTotalPct));
			BattleHud::DrawBeveledRect(&rightG, cx, cy, contentW, 18, 2, Color(242, 214, 134, 210));
			RelaySlateUi::DrawTextClipped(&rightG, trophyStr, smallFont, Color(122, 68, 12),
				{cx + 8, cy, contentW - 16, 18}, DS_ALIGN_LEFT, false);
			cy += 22;
		}
		cy += 6;

		// --- Section B: 1★ / 2★ / 3★ Full Star Effects (Single Source of Truth) ---
		RelaySlateUi::DrawTextClipped(&rightG, app.GetString("PLANT_DETAIL_SECTION_STARS", "Star Effects"),
			sectionFont, Color(92, 50, 18), {cx + 2, cy, contentW, 20}, DS_ALIGN_LEFT, false);
		rightG.SetColor(Color(172, 132, 82, 195));
		rightG.FillRect(cx, cy + 20, contentW, 1);
		cy += 24;

		if (starBlocks.empty())
		{
			RelaySlateUi::DrawTextClipped(&rightG, app.GetString("PLANT_DETAIL_NO_STAR_LINE", "No star upgrades for this plant"),
				bodyFont, inactiveInk, {cx + 6, cy, contentW - 12, 20}, DS_ALIGN_LEFT, false);
			cy += 24;
		}
		else
		{
			for (const auto& sb : starBlocks)
			{
				const Rect box(cx, cy, contentW, sb.height);
				const Color bg = sb.active ? Color(238, 210, 152, 225) : Color(228, 208, 172, 135);
				const Color border = sb.active ? Color(188, 132, 54, 225) : Color(184, 162, 128, 150);
				BattleHud::DrawBeveledRect(&rightG, box.mX, box.mY, box.mWidth, box.mHeight, 2, bg);
				BattleHud::DrawBeveledOutline(&rightG, box.mX, box.mY, box.mWidth, box.mHeight, 2, border);
				// Left accent bar
				rightG.SetColor(sb.active ? Color(196, 124, 22, 255) : Color(168, 148, 122, 200));
				rightG.FillRect(box.mX + 1, box.mY + 2, sb.active ? 3 : 2, box.mHeight - 4);

				// Tier header + Active/Inactive badge
				const std::string tierLabel = std::vformat(app.GetString("PLANT_DETAIL_STAR_TIER", "{}-Star"),
					std::make_format_args(sb.tier));
				std::string tierStars;
				for (int k = 0; k < sb.tier; ++k)
					tierStars += "\xE2\x98\x85"; // ★
				RelaySlateUi::DrawTextClipped(&rightG, tierLabel + " " + tierStars, bodyFont,
					sb.active ? Color(118, 62, 12) : inactiveInk,
					{box.mX + 10, box.mY + 3, 140, 18}, DS_ALIGN_LEFT, false);

				const std::string statusLabel = sb.active
					? app.GetString("PLANT_DETAIL_STAR_ACTIVE", "Active")
					: app.GetString("PLANT_DETAIL_STAR_INACTIVE", "Locked");
				const int pillW = smallFont ? smallFont->StringWidth(statusLabel) + 14 : 58;
				const Rect pill(box.mX + box.mWidth - pillW - 6, box.mY + 4, pillW, 16);
				RelaySlateUi::DrawClosedBeveledBox(&rightG, {pill.mX, pill.mY, pill.mWidth, pill.mHeight}, 2,
					sb.active ? Color(102, 142, 48, 235) : Color(186, 168, 140, 185),
					sb.active ? Color(68, 98, 28, 240) : Color(152, 134, 108, 190), 1, false);
				RelaySlateUi::DrawTextClipped(&rightG, statusLabel, smallFont,
					sb.active ? Color(252, 248, 226) : Color(104, 88, 68),
					{pill.mX + 2, pill.mY, pill.mWidth - 4, pill.mHeight}, DS_ALIGN_CENTER, false);

				// Full wrapped description lines
				int ly = box.mY + 23;
				for (const auto& line : sb.lines)
				{
					RelaySlateUi::DrawTextClipped(&rightG, line, bodyFont, sb.active ? ink : inactiveInk,
						{box.mX + 10, ly, box.mWidth - 18, 16}, DS_ALIGN_LEFT, false);
					ly += 16;
				}
				cy += sb.height + 5;
			}
		}

		cy += 8;

		// --- Section C: Current Match Related Hexes ---
		RelaySlateUi::DrawTextClipped(&rightG, app.GetString("PLANT_DETAIL_SECTION_HEXES", "Related Match Hexes"),
			sectionFont, Color(92, 50, 18), {cx + 2, cy, contentW, 20}, DS_ALIGN_LEFT, false);
		rightG.SetColor(Color(172, 132, 82, 195));
		rightG.FillRect(cx, cy + 20, contentW, 1);
		cy += 24;

		if (hexBlocks.empty())
		{
			RelaySlateUi::DrawTextClipped(&rightG, app.GetString("PLANT_DETAIL_NO_HEXES", "No related hex bonuses active"),
				bodyFont, inactiveInk, {cx + 6, cy, contentW - 12, 20}, DS_ALIGN_LEFT, false);
		}
		else
		{
			for (const auto& hb : hexBlocks)
			{
				const Rect box(cx, cy, contentW, hb.height);
				BattleHud::DrawBeveledRect(&rightG, box.mX, box.mY, box.mWidth, box.mHeight, 2, Color(235, 206, 156, 215));
				BattleHud::DrawBeveledOutline(&rightG, box.mX, box.mY, box.mWidth, box.mHeight, 2, Color(180, 140, 86, 200));

				const Color qCol = hb.row.quality == RelayPerkQuality::Prismatic ? Color(156, 88, 214)
					: hb.row.quality == RelayPerkQuality::Gold ? Color(204, 138, 26)
					: Color(120, 136, 158);
				rightG.SetColor(qCol);
				rightG.FillRect(box.mX + 1, box.mY + 2, 3, box.mHeight - 4);

				const std::string catLabel = hb.row.category == HexMatchCategory::Exclusive
					? app.GetString("PLANT_DETAIL_HEX_TAG_EXCLUSIVE", "Exclusive")
					: hb.row.category == HexMatchCategory::Family
						? app.GetString("PLANT_DETAIL_HEX_TAG_FAMILY", "Family")
						: app.GetString("PLANT_DETAIL_HEX_TAG_GLOBAL", "Global");
				const int tagW = smallFont ? smallFont->StringWidth(catLabel) + 12 : 44;
				const Rect tagRect(box.mX + box.mWidth - tagW - 6, box.mY + 4, tagW, 16);
				RelaySlateUi::DrawClosedBeveledBox(&rightG, {tagRect.mX, tagRect.mY, tagRect.mWidth, tagRect.mHeight}, 2,
					Color(118, 82, 42, 220), Color(166, 124, 68, 220), 1, false);
				RelaySlateUi::DrawTextClipped(&rightG, catLabel, smallFont, Color(248, 232, 186),
					{tagRect.mX + 2, tagRect.mY, tagRect.mWidth - 4, tagRect.mHeight}, DS_ALIGN_CENTER, false);

				RelaySlateUi::DrawTextClipped(&rightG, hb.title, bodyFont, Color(86, 44, 14),
					{box.mX + 10, box.mY + 3, std::max(40, box.mWidth - tagW - 22), 18}, DS_ALIGN_LEFT, false);

				int ly = box.mY + 23;
				for (const auto& line : hb.lines)
				{
					RelaySlateUi::DrawTextClipped(&rightG, line, bodyFont, subInk,
						{box.mX + 10, ly, box.mWidth - 18, 16}, DS_ALIGN_LEFT, false);
					ly += 16;
				}
				cy += hb.height + 5;
			}
		}
	}
	DrawScrollbar(g, lo.rightScrollbar, s.rightScrollY, s.rightMaxScroll, s.rightContentH, false, s.draggingRightThumb);
}

// ============================================================================
// Detail Panel Input Handlers (Shared by Board & CoopStageWidget)
// ============================================================================
bool DetailMouseDownImpl(InspectSession& s, LawnApp& app, int x, int y, int clickCount)
{
	if (!s.detailOpen)
		return false;
	s.mouseX = x;
	s.mouseY = y;
	s.pointerIn = true;
	s.draggingLeft = s.draggingRight = s.draggingRightThumb = s.dragMoved = false;
	s.pressedDeckIdx = -1;
	s.dragStartX = x;
	s.dragStartY = y;

	if (clickCount < 0)
	{
		s.CloseDetail();
		return true;
	}

	const auto lo = ComputeDetailPanelLayout();
	// Clicking outside the panel backdrop, × close button, or 返回战斗 immediately closes
	if (!lo.panel.Contains(x, y) || lo.closeBtn.Contains(x, y) || lo.backBtn.Contains(x, y))
	{
		s.CloseDetail();
		app.PlaySample(SOUND_GRAVEBUTTON);
		return true;
	}

	// Left deck list hit or drag
	if (lo.leftViewport.Contains(x, y))
	{
		s.draggingLeft = s.leftMaxScroll > 0;
		s.dragStartScrollY = s.leftScrollY;
		constexpr int rowPitch = 48;
		const int relY = y - (lo.leftViewport.mY + 2) + s.leftScrollY;
		if (relY >= 0)
		{
			const int idx = relY / rowPitch;
			if (idx >= 0 && idx < static_cast<int>(s.detailDeck.size()) && (relY % rowPitch) <= 44)
				s.pressedDeckIdx = idx;
		}
		return true;
	}

	// Right scrollbar thumb/track
	if (s.rightMaxScroll > 0)
	{
		const Rect trackHit(lo.rightScrollbar.mX - 4, lo.rightScrollbar.mY, lo.rightScrollbar.mWidth + 8, lo.rightScrollbar.mHeight);
		if (trackHit.Contains(x, y))
		{
			const Rect thumb = ComputeScrollbarThumb(lo.rightScrollbar, s.rightScrollY, s.rightMaxScroll, s.rightContentH);
			if (!thumb.Contains(x, y))
			{
				const int travel = std::max(1, lo.rightScrollbar.mHeight - thumb.mHeight);
				const int targetTop = std::clamp(y - thumb.mHeight / 2 - lo.rightScrollbar.mY, 0, travel);
				s.rightScrollY = std::clamp((targetTop * s.rightMaxScroll) / travel, 0, s.rightMaxScroll);
			}
			s.draggingRightThumb = true;
			s.dragStartScrollY = s.rightScrollY;
			return true;
		}
	}

	// Right parchment drag-scroll
	if (lo.rightViewport.Contains(x, y) && s.rightMaxScroll > 0)
	{
		s.draggingRight = true;
		s.dragStartScrollY = s.rightScrollY;
		return true;
	}

	return true;
}

bool DetailMouseMoveImpl(InspectSession& s, int x, int y)
{
	if (!s.detailOpen)
		return false;
	s.mouseX = x;
	s.mouseY = y;
	s.pointerIn = true;
	return true;
}

bool DetailMouseDragImpl(InspectSession& s, int x, int y)
{
	if (!s.detailOpen)
		return false;
	s.mouseX = x;
	s.mouseY = y;
	s.pointerIn = true;
	const int dy = y - s.dragStartY;
	if (s.draggingRightThumb && s.rightMaxScroll > 0)
	{
		const auto lo = ComputeDetailPanelLayout();
		const Rect thumb = ComputeScrollbarThumb(lo.rightScrollbar, s.rightScrollY, s.rightMaxScroll, s.rightContentH);
		const int travel = std::max(1, lo.rightScrollbar.mHeight - thumb.mHeight);
		s.rightScrollY = std::clamp(s.dragStartScrollY + (dy * s.rightMaxScroll) / travel, 0, s.rightMaxScroll);
		return true;
	}
	if (s.draggingLeft && s.leftMaxScroll > 0)
	{
		if (!s.dragMoved && std::abs(dy) >= kDragThresholdPx)
		{
			s.dragMoved = true;
			s.pressedDeckIdx = -1;
		}
		if (s.dragMoved)
			s.leftScrollY = std::clamp(s.dragStartScrollY - dy, 0, s.leftMaxScroll);
		return true;
	}
	if (s.draggingRight && s.rightMaxScroll > 0)
	{
		if (!s.dragMoved && std::abs(dy) >= kDragThresholdPx)
			s.dragMoved = true;
		if (s.dragMoved)
			s.rightScrollY = std::clamp(s.dragStartScrollY - dy, 0, s.rightMaxScroll);
		return true;
	}
	return true;
}

bool DetailMouseUpImpl(InspectSession& s, LawnApp& app, int x, int y, int clickCount)
{
	if (!s.detailOpen)
		return false;
	s.mouseX = x;
	s.mouseY = y;
	const int pressed = s.pressedDeckIdx;
	const bool moved = s.dragMoved;
	s.draggingLeft = s.draggingRight = s.draggingRightThumb = s.dragMoved = false;
	s.pressedDeckIdx = -1;

	if (clickCount > 0 && !moved && pressed >= 0 && pressed < static_cast<int>(s.detailDeck.size()))
	{
		const auto lo = ComputeDetailPanelLayout();
		if (lo.leftViewport.Contains(x, y))
		{
			constexpr int rowPitch = 48;
			const int relY = y - (lo.leftViewport.mY + 2) + s.leftScrollY;
			if (relY >= 0 && (relY / rowPitch) == pressed)
			{
				if (s.detailSelectedIdx != pressed)
				{
					s.detailSelectedIdx = pressed;
					s.detailLivePlantId = 0;
					s.rightScrollY = 0;
					app.PlaySample(SOUND_TAP);
				}
			}
		}
	}
	return true;
}

bool DetailMouseWheelImpl(InspectSession& s, int delta)
{
	if (!s.detailOpen)
		return false;
	const auto lo = ComputeDetailPanelLayout();
	constexpr int step = 32;
	if (lo.leftViewport.Contains(s.mouseX, s.mouseY) && s.leftMaxScroll > 0)
		s.leftScrollY = std::clamp(s.leftScrollY - delta * step, 0, s.leftMaxScroll);
	else if (s.rightMaxScroll > 0)
		s.rightScrollY = std::clamp(s.rightScrollY - delta * step, 0, s.rightMaxScroll);
	return true;
}

// ============================================================================
// Floating Card Click + Badge Click + On-Demand Reveal Core Logic
// ============================================================================
bool HandleCardClickImpl(InspectSession& s, LawnApp& app, Board* board, std::span<const PlantEntry> entries,
	int x, int y, int clickCount, bool overHud, bool coinOrHotspotHit, int offsetX, bool pool, bool roof)
{
	if (!s.cardOpen)
		return false;
	if (clickCount < 0)
	{
		s.CloseCard();
		s.ClearReveal();
		return true;
	}
	// Layer-3 HUD / kick-vote overlays always take priority over Layer-2 floating card.
	if (overHud)
	{
		s.CloseCard();
		s.ClearReveal();
		return false;
	}
	if (s.hasCardLayout && s.cardLayout.card.Contains(x, y))
	{
		const auto& lo = s.cardLayout;
		// 1. Layer tabs
		for (const auto& [pid, tabRect] : lo.tabs)
		{
			if (tabRect.Contains(x, y))
			{
				if (s.lockedPlantId != pid)
				{
					s.lockedPlantId = pid;
					app.PlaySample(SOUND_TAP);
				}
				return true;
			}
		}
		// 2. Bottom-left [!] Always-on toggle switch (instant + persisted + synced with Options)
		if (lo.toggleBtn.Contains(x, y))
		{
			app.mClientSettings.mAlwaysShowPlantInfoBadge = !app.mClientSettings.mAlwaysShowPlantInfoBadge;
			app.mClientSettings.SaveDisplayOptions();
			app.PlaySample(SOUND_BUTTONCLICK);
			return true;
		}
		// 3. Bottom-right "详情 >" button -> open Double-Column Detail Panel
		if (lo.detailBtn.Contains(x, y))
		{
			SeedType focusSeed = SEED_NONE;
			for (const auto& e : entries)
				if (e.id == s.lockedPlantId)
				{
					focusSeed = e.seed;
					break;
				}
			const uint32_t focusId = s.lockedPlantId;
			s.CloseCard();
			s.ClearReveal();
			s.detailOpen = true;
			BuildDetailDeck(s, app, board, entries, focusSeed, focusId, s.isSpectator, s.isCoop2P);
			app.PlaySample(SOUND_GRAVEBUTTON);
			return true;
		}
		return true; // Click inside floating card never leaks through!
	}

	// Click outside floating card:
	// - If Coin/Sun or Layer 3 HUD was clicked, close card and let that action execute!
	if (overHud || coinOrHotspotHit)
	{
		s.CloseCard();
		s.ClearReveal();
		return false;
	}

	// - Check if clicking a visible [!] badge (same cell toggles closed; another cell B seamlessly switches!)
	if (auto hit = FindVisibleBadgeAtPoint(s, app, entries, x, y, offsetX, pool, roof))
	{
		if (hit->col == s.lockedCol && hit->row == s.lockedRow)
		{
			s.CloseCard();
			s.ClearReveal();
		}
		else
		{
			s.lockedCol = hit->col;
			s.lockedRow = hit->row;
			s.lockedPlantId = hit->frontId;
			s.lockedCellBounds = hit->cellBounds;
			s.cardOpen = true;
			{
				std::vector<PlantEntry> cellPlants;
				for (const auto& e : entries)
					if (e.column == s.lockedCol && e.row == s.lockedRow)
						cellPlants.push_back(e);
				if (!cellPlants.empty())
				{
					const PlantEntry* selected = &cellPlants.front();
					for (const auto& p : cellPlants)
						if (p.id == s.lockedPlantId) { selected = &p; break; }
					const auto statItems = BuildFloatingCardStats(app, *selected, ShowLiveCrit(s.isSpectator || s.isCoop2P));
					s.cardLayout = ComputeFloatingCardLayout(
						board ? board->mWidth : BOARD_WIDTH, s.lockedCellBounds, cellPlants, static_cast<int>(statItems.size()));
					s.hasCardLayout = true;
				}
			}
		}
		app.PlaySample(SOUND_TAP);
		return true;
	}

	// - Otherwise clicked empty grass / outside card -> immediately close card & clear reveal
	s.CloseCard();
	s.ClearReveal();
	return true;
}

void SyncOpenedCardLayout(InspectSession& s, LawnApp& app, std::span<const PlantEntry> entries, int boardWidth)
{
	std::vector<PlantEntry> cellPlants;
	for (const auto& e : entries)
	{
		if (e.column == s.lockedCol && e.row == s.lockedRow)
			cellPlants.push_back(e);
	}
	if (cellPlants.empty())
	{
		s.hasCardLayout = false;
		return;
	}
	const PlantEntry* selected = &cellPlants.front();
	for (const auto& p : cellPlants)
	{
		if (p.id == s.lockedPlantId)
		{
			selected = &p;
			break;
		}
	}
	const auto statItems = BuildFloatingCardStats(app, *selected, ShowLiveCrit(s.isSpectator || s.isCoop2P));
	s.cardLayout = ComputeFloatingCardLayout(boardWidth, s.lockedCellBounds, cellPlants, static_cast<int>(statItems.size()));
	s.hasCardLayout = true;
}

bool HandleBadgeClickImpl(InspectSession& s, LawnApp& app, std::span<const PlantEntry> entries,
	int x, int y, int offsetX, bool pool, bool roof, int boardWidth = BOARD_WIDTH)
{
	if (auto hit = FindVisibleBadgeAtPoint(s, app, entries, x, y, offsetX, pool, roof))
	{
		if (s.cardOpen && hit->col == s.lockedCol && hit->row == s.lockedRow)
		{
			s.CloseCard();
			s.ClearReveal();
		}
		else
		{
			s.cardOpen = true;
			s.lockedCol = hit->col;
			s.lockedRow = hit->row;
			s.lockedPlantId = hit->frontId;
			s.lockedCellBounds = hit->cellBounds;
			SyncOpenedCardLayout(s, app, entries, boardWidth);
		}
		app.PlaySample(SOUND_TAP);
		return true;
	}
	return false;
}

void UpdateRevealImpl(InspectSession& s, LawnApp& app, std::span<const PlantEntry> entries,
	int x, int y, bool pointerValid, bool blockedByHud, int offsetX, bool pool, bool roof)
{
	const uint64_t now = SDL_GetTicks();
	// Expire Android 3-second reveal if timed out
	if (s.revealExpireMs > 0 && now >= s.revealExpireMs)
		s.ClearReveal();

	// Keep locked card valid if plant still exists
	if (s.cardOpen && !FindCell(entries, s.lockedCol, s.lockedRow))
		s.CloseCard();

	if (app.mClientSettings.mAlwaysShowPlantInfoBadge || s.detailOpen)
	{
		s.ClearReveal();
		return;
	}

#ifdef __ANDROID__
	// On Android, reveal is driven strictly by tap-on-plant (3s timeout), never hover.
	if (s.revealCol >= 0 && !FindCell(entries, s.revealCol, s.revealRow))
		s.ClearReveal();
	(void)x; (void)y; (void)pointerValid; (void)blockedByHud; (void)offsetX; (void)pool; (void)roof;
#else
	// On Windows: strict maintain hitbox = revealCellBounds U revealBadgeRect (never card or empty lawn).
	if (!pointerValid || blockedByHud || (s.cardOpen && s.hasCardLayout && s.cardLayout.card.Contains(x, y)))
	{
		s.ClearReveal();
		return;
	}
	if (s.revealCol >= 0)
	{
		const bool stillValid = FindCell(entries, s.revealCol, s.revealRow) != nullptr;
		if (stillValid && (s.revealCellBounds.Contains(x, y) || s.revealBadgeRect.Contains(x, y)))
		{
			// Check if pointer moved onto a different plant cell while not on the current badge
			if (!s.revealBadgeRect.Contains(x, y))
			{
				if (auto hit = FindCellAtPoint(entries, x, y, offsetX, pool, roof))
				{
					if (hit->col != s.revealCol || hit->row != s.revealRow)
					{
						s.revealCol = hit->col;
						s.revealRow = hit->row;
						s.revealPlantId = hit->frontId;
						s.revealCellBounds = hit->cellBounds;
						s.revealBadgeRect = hit->badgeRect;
						s.revealSinceMs = now;
						s.revealExpireMs = 0;
					}
				}
			}
			return;
		}
		s.ClearReveal();
	}
	if (auto hit = FindCellAtPoint(entries, x, y, offsetX, pool, roof))
	{
		s.revealCol = hit->col;
		s.revealRow = hit->row;
		s.revealPlantId = hit->frontId;
		s.revealCellBounds = hit->cellBounds;
		s.revealBadgeRect = hit->badgeRect;
		s.revealSinceMs = now;
		s.revealExpireMs = 0;
	}
#endif
}

std::span<const PlantEntry> VisibleEntries(Board& board, bool refresh)
{
	auto* relay = board.mApp->mRelay.get();
	const bool v2 = relay && relay->HasSyncV2SpectatorView();
	const auto* snapshot = relay && !v2 ? relay->SpectatorSnapshot() : nullptr;
	const uint64_t source = snapshot || v2 ? relay->SpectatorDisplayMember() : 0;
	if (board.mPlantStatusSource != source)
	{
		board.mPlantStatusSource = source;
		board.mPlantStatusSelected = board.mPlantStatusPressed = 0;
		auto& s = GetSession(&board);
		s.source = source;
		s.ClearAll();
	}
	if (v2) return relay->SyncV2SpectatorPlantStatuses();
	if (snapshot) return RelaySpectatorView::PlantStatuses(*snapshot);
	if (refresh) CaptureInto(board, board.mPlantStatusLocal);
	return board.mPlantStatusLocal;
}

bool BoardIsSpectating(const Board& board)
{
	auto* relay = board.mApp ? board.mApp->mRelay.get() : nullptr;
	return relay && (relay->HasSyncV2SpectatorView() || relay->SpectatorSnapshot() != nullptr);
}

int BoardOffsetX(const Board& board)
{
	return BoardIsSpectating(board) ? 0 : (board.GetCameraDrawX() - board.mX);
}
} // anonymous namespace

// ============================================================================
// Capture / Query Functions
// ============================================================================
std::vector<PlantEntry> Capture(Board& board)
{
	std::vector<PlantEntry> entries;
	CaptureInto(board, entries);
	return entries;
}

void CaptureInto(Board& board, std::vector<PlantEntry>& entries)
{
	size_t used = 0;
	if (board.mApp->IsIZombieLevel())
	{
		entries.clear();
		return;
	}
	const auto definitions = GetRelayPerkDefinitions();
	const auto& perks = board.mApp->GetRelayPerks();
	std::array<bool, MaxPlants> seen{};
	for (Plant* plant : board.mPlants)
	{
		if (SolarSageSideTable::Locked(plant->mSeedType, plant->mState) ||
			!plant->mVisible || !plant->IsInPlay() || plant->NotOnGround() ||
			plant->mPlantHealth <= 0 || plant->mPlantCol < 0 || plant->mPlantCol >= MAX_GRID_SIZE_X ||
			plant->mRow < 0 || plant->mRow >= MAX_GRID_SIZE_Y || plant->mSeedType >= NUM_SEED_TYPES ||
			plant->mSeedType < 0 || plant->mSeedType == SEED_INSTANT_COFFEE)
			continue;
		const SeedType seed = plant->mSeedType;
		const Layer layer = seed == SEED_PUMPKINSHELL ? Layer::Pumpkin :
			(seed == SEED_LILYPAD || seed == SEED_FLOWERPOT) ? Layer::Support : Layer::Main;
		const auto slot = (plant->mRow * MAX_GRID_SIZE_X + plant->mPlantCol) * 3 + static_cast<unsigned>(layer);
		if (seen[slot])
			continue;
		seen[slot] = true;
		const float height = PlantDrawHeightOffset(&board, plant, seed, plant->mPlantCol, plant->mRow);
		const bool makesSun = plant->MakesSun();
		double criticalRate = 0.0;
		if (const auto* player = board.mApp->mPlayerInfo)
		{
			const auto& criticalHits = player->mPlantCriticalHits;
			const double bonus = (plant->ChosenBonus() + perks.CriticalRatePercent(seed)) / 100.0;
			criticalRate = makesSun ? criticalHits.SunCritRate(seed, bonus) : criticalHits.SnapshotDamageCrit(seed, bonus).chance;
		}
		const bool attacks = UsesAttackRate(*plant);
		const bool produces = makesSun || seed == SEED_MARIGOLD;
		const bool firesProj = FiresProjectile(seed);
		const bool dealsDmg = DealsDirectDamage(seed);
		const auto clampPercent = [](std::int64_t value) {
			return static_cast<int16_t>(std::clamp<std::int64_t>(value, -32768, 32767));
		};
		int potHealthPercent = 0;
		if (seed != SEED_IMITATER)
		{
			if (const Plant* pot = board.mPlants.DataArrayTryToGet(static_cast<unsigned int>(plant->mSupportingFlowerPot)))
				potHealthPercent = pot->ActiveStarEffects().potCarriedHealthPercent;
		}
		const std::int64_t healthBonus = perks.HealthBonusPercent(seed) +
			board.ActivePlantStarEffects(seed, plant->mStarLevelOverride).healthPercent +
			plant->ChosenBonus() + plant->ImitaterBoostPercent() + potHealthPercent;
		const std::int64_t damageBonus = perks.DamageBonusPercent(seed) +
			board.StarDamagePercent(seed, plant->mStarLevelOverride) +
			plant->ChosenBonus() + plant->LocalDamageBonusPercent() +
			(firesProj ? perks.SlowTempoDamagePercent() : 0);
		std::int64_t speedBonus = 0;
		if (attacks)
		{
			const int haste = board.bloverHasteTimer > 0 ? BloverStars::HastePercent : 0;
			const int poolRate = board.HasFullPool() && board.FullPoolBoostsPlant(seed)
				? ActiveGameConfig::Int("stage_mutators.full_pool.aquaticRatePercent", 25, 0, 100) : 0;
			speedBonus = perks.RateBonusPercent(RelayPerkEffect::PlantRate, seed) +
				board.StarRatePercent(seed, plant->mStarLevelOverride) +
				plant->ChosenBonus() + plant->RateAuraPercent(true) + haste + poolRate;
		}
		else if (produces)
		{
			const auto prodEffect = Plant::ProducesSun(seed) ? RelayPerkEffect::SunProductionRate : RelayPerkEffect::ProductionOnly;
			const int sunflowerSpeed = seed == SEED_SUNFLOWER ? board.SunflowerProductionSpeedPercent() : 0;
			speedBonus = perks.RateBonusPercent(prodEffect, seed) +
				board.StarRatePercent(seed, plant->mStarLevelOverride) +
				plant->ChosenBonus() + plant->SunAuraPercent() + sunflowerSpeed;
		}
		const uint16_t projSpeed = firesProj ? static_cast<uint16_t>(std::clamp(perks.ProjectileSpeedBasisPoints(plant->ChosenBonus()) / 100, 1, 65535)) : 0;
		const int16_t elemBuildup = clampPercent(perks.ElementBuildupBonusPercent());
		const uint8_t statFlags = (attacks ? StatFlagAttacks : 0) |
			(produces ? StatFlagProduces : 0) |
			(perks.HasEffect(RelayPerkEffect::FinalExecution, SEED_NONE) ? StatFlagFinalExecution : 0) |
			(firesProj ? StatFlagFiresProjectile : 0) |
			(makesSun ? StatFlagMakesSun : 0) |
			(dealsDmg ? StatFlagDealsDamage : 0);
		const int stars = board.ActivePlantStarLevel(seed, plant->mStarLevelOverride);
		const auto& def = GetPlantDefinition(seed);
		const int baseInterval = plant->mLaunchRate > 0 ? plant->mLaunchRate : def.mLaunchRate;
		const uint16_t resolvedInterval = (produces && baseInterval > 0)
			? static_cast<uint16_t>(std::clamp(AttributeResolution::ResolveInterval(baseInterval, speedBonus / 100.0, 12), 1, 65535))
			: 0;
		PlantEntry entry{
			board.mPlants.DataArrayGetID(plant),
			seed,
			static_cast<uint8_t>(plant->mPlantCol),
			static_cast<uint8_t>(plant->mRow),
			layer,
			static_cast<int16_t>(plant->mX + 59),
			static_cast<int16_t>(plant->mY + 5 + height),
			static_cast<uint16_t>(std::lround(criticalRate * MaxCriticalRateBasisPoints)),
			std::max(0, plant->mPlantHealth),
			std::max(0, plant->mPlantMaxHealth),
			clampPercent(healthBonus),
			clampPercent(damageBonus),
			clampPercent(speedBonus),
			projSpeed,
			elemBuildup,
			statFlags,
			{},
			std::max(0, plant->mArmorHealth),
			std::max(0, plant->mArmorMaxHealth),
			static_cast<uint8_t>(std::clamp(stars, 0, 3)),
			makesSun ? static_cast<uint8_t>(std::clamp(plant->mSunCritChargePercent, 0, 100)) : static_cast<uint8_t>(0),
			resolvedInterval
		};
		if (used < entries.size())
		{
			entry.effects.swap(entries[used].effects);
			entry.effects.clear();
		}
		auto add = [&](Kind kind, int value, int extra = 0, int ticks = 0)
		{
			if (entry.effects.size() < MaxEffects)
				entry.effects.push_back({kind, StatusNumber(value), StatusNumber(extra), StatusNumber(ticks)});
		};
		if (plant->caffeineTimer > 0)
			add(Caffeine, CoffeeBeanStars::RatePercent, plant->CaffeineDamagePercent(), plant->caffeineTimer);
		if (attacks && board.bloverHasteTimer > 0)
			add(Wind, BloverStars::HastePercent, 0, board.bloverHasteTimer);
		const int light = board.PlanternRateAt(plant->mPlantCol, plant->mRow);
		if ((attacks || produces) && light > 0)
			add(Plantern, light, produces);
		if ((attacks || produces) && plant->mPumpkinAuraRatePercent > 0)
			add(Pumpkin, plant->mPumpkinAuraRatePercent, produces);
		if ((attacks || produces) && plant->mLilyAuraRatePercent > 0 && seed != SEED_COBCANNON && seed != SEED_SPIKEROCK)
			add(Lily, plant->mLilyAuraRatePercent, produces);
		if (attacks && board.mApp->UsesRelayCombatRules() && plant->mLilyCarrierAttackPercent > 0)
			add(WaterSupply, plant->mLilyCarrierAttackPercent);
		const int potDamage = plant->FlowerPotDamagePercent();
		const int potProduction = produces ? plant->mFlowerPotSunRate : 0;
		if (plant->mFlowerPotBodyBonus > 0 || potDamage > 0 || potProduction > 0)
			add(FlowerPot, plant->mFlowerPotBodyBonus, potDamage, potProduction);
		if (plant->mArmorHealth > 0)
			add(Armor, plant->mArmorHealth, plant->mArmorMaxHealth);
		if (plant->crushCharges > 0)
			add(CrushCharge, plant->crushCharges);
		if (const int boost = plant->ImitaterBoostPercent(); boost > 0)
			add(Imitater, boost);
		if (seed == SEED_SUNFLOWER && board.SunflowerProductionSpeedPercent() > 0)
			add(Sunflower, board.SunflowerProductionSpeedPercent());
		if (const int rate = plant->RepeaterKillRatePercent(); rate > 0)
			add(Repeater, rate, plant->mRepeaterKillCount);
		int tapDanceTicks = 0;
		if (const int rate = attacks ? board.TapDanceAttackPercent(*plant, &tapDanceTicks) : 0; rate > 0 && tapDanceTicks > 0)
			add(TapDance, rate, 0, tapDanceTicks);
		if (plant->mSlotMachinePercent > 0)
			add(SlotMachine, plant->mSlotMachinePercent);
		for (int tier = 1; tier <= stars; ++tier)
			add(Star, tier);
		for (const auto& held : perks.HeldPerks())
		{
			const auto& definition = *held.definition;
			if (!IsFieldPerk(definition.effect) ||
				(definition.effect == RelayPerkEffect::PlantRate && !attacks && !produces) ||
				(definition.effect == RelayPerkEffect::ChosenOne && plant->ChosenBonus() <= 0))
				continue;
			const bool evolved = seed == SEED_GATLINGPEA && plant->mRepeaterKillCount > 0 &&
				definition.effect == RelayPerkEffect::RepeaterGatlingRehearsal;
			if (evolved || RelayPerkState::AppliesTo(definition, seed))
				add(Perk, static_cast<int>(held.definition - definitions.data()), static_cast<int>(held.quality), held.level);
		}
		if (used == entries.size()) entries.emplace_back();
		entries[used++] = std::move(entry);
	}
	entries.resize(used);
	std::ranges::sort(entries, [](const PlantEntry& a, const PlantEntry& b) {
		return std::tuple(a.row, a.column, a.layer) < std::tuple(b.row, b.column, b.layer);
	});
}

std::vector<PlantEntry> CaptureAt(Board& board, int x, int y)
{
	if (x < 0 || y < 0)
		return {};
	auto all = Capture(board);
	if (all.empty())
		return {};
	int bestDist = INT_MAX;
	int hitCol = -1;
	int hitRow = -1;
	std::span<const PlantEntry> remaining(all);
	while (!remaining.empty())
	{
		const auto cell = TakeCell(remaining);
		const auto& front = cell.front();
		const Rect target(front.x - 59, front.y - 5, 80, 80);
		const Rect badge = ComputeCellBadgeRect(target);
		const bool exact = target.Contains(x, y) || badge.Contains(x, y);
		const Rect padded(target.mX - 24, target.mY - 24, target.mWidth + 48, target.mHeight + 48);
		if (!exact && !padded.Contains(x, y))
			continue;
		const int cx = target.mX + target.mWidth / 2;
		const int cy = target.mY + target.mHeight / 2;
		const int score = (x - cx) * (x - cx) + (y - cy) * (y - cy) + (exact ? 0 : 2'000'000);
		if (score < bestDist)
		{
			bestDist = score;
			hitCol = front.column;
			hitRow = front.row;
		}
	}
	if (hitCol < 0)
		return {};
	std::erase_if(all, [&](const PlantEntry& e) { return e.column != hitCol || e.row != hitRow; });
	return all;
}

const PlantEntry* FindCell(std::span<const PlantEntry> entries, int col, int row)
{
	for (const auto& e : entries)
		if (e.row == row && e.column == col) return &e;
	return nullptr;
}

// Preserved for RelaySyncV2Tests.cpp compatibility.
void RemoteHover::Press(int x, int y, uint64_t now)
{
	*this = {};
	downX = x;
	downY = y;
	since = now;
	touch = true;
}

void RemoteHover::Move(int x, int y)
{
	if (touch && std::hypot(x - downX, y - downY) > 12.0) *this = {};
}

void DrawRemoteHover(LawnApp&, Graphics*, RemoteHover&, std::span<const PlantEntry>, int, int, bool, bool, uint64_t, bool)
{
	// Retired 400ms hover pipeline; superseded by unified [!] dual-mode + click-lock controller.
}

void DrawRemote(LawnApp&, Graphics*, RemoteState&, const std::vector<PlantEntry>*, int, int, bool)
{
	// Retired legacy Coop v9 remote plant status drawer.
}

bool HandleRemoteClick(LawnApp&, RemoteState&, int, int)
{
	return false;
}

// ============================================================================
// Resource & Session Lifecycle
// ============================================================================
void ReleaseSharedResources()
{
	UiTexCache().Release();
}

void ClearBoard(Board* board)
{
	if (board)
		Sessions().erase(board);
}

void ClearCoop(void* owner)
{
	if (owner)
		Sessions().erase(owner);
}

// ============================================================================
// Board Public APIs
// ============================================================================
void HandleBoardStateGuards(Board& board, int infoSeat, char phase, bool scorePrep,
	bool chatOpen, bool cursorNormal, bool blockingOverlay)
{
	auto& s = GetSession(&board);
	s.isSpectator = BoardIsSpectating(board);
	s.isCoop2P = false;

	const bool scorePrepChanged = s.hasLastScorePrep && s.lastScorePrep != scorePrep;
	s.hasLastScorePrep = true;
	s.lastScorePrep = scorePrep;

	const bool chatJustOpened = (!board.mInfoChatOpen && chatOpen);
	const bool seatChanged = (board.mInfoSeat != infoSeat);
	const bool phaseChanged = (board.mInfoPhase != phase);
	const bool focusLost = !board.mApp->mActive || !board.mWidgetManager || !board.mWidgetManager->mHasFocus;

	if (!board.CanShowPlantStatus() || seatChanged || phaseChanged || scorePrepChanged ||
		chatJustOpened || !cursorNormal || blockingOverlay || focusLost)
	{
		board.ClearPlantInfoHover();
	}
	board.mInfoChatOpen = chatOpen;
	board.mInfoSeat = infoSeat;
	board.mInfoPhase = phase;
}

bool IsBoardOverlayOpen(const Board& board)
{
	const auto* s = FindSession(&board);
	return s && (s->cardOpen || s->detailOpen);
}

bool IsBoardFloatingCardOpen(const Board& board)
{
	const auto* s = FindSession(&board);
	return s && s->cardOpen && !s->detailOpen;
}

bool IsBoardDetailPanelOpen(const Board& board)
{
	const auto* s = FindSession(&board);
	return s && s->detailOpen;
}

bool IsPointInBoardFloatingCard(const Board& board, int x, int y)
{
	const auto* s = FindSession(&board);
	return s && s->cardOpen && !s->detailOpen && s->hasCardLayout && s->cardLayout.card.Contains(x, y);
}

bool IsPointInBoardDetailPanel(const Board& board, int x, int y)
{
	const auto* s = FindSession(&board);
	return s && s->detailOpen && ComputeDetailPanelLayout().panel.Contains(x, y);
}

bool IsBoardDetailDragging(const Board& board)
{
	const auto* s = FindSession(&board);
	return s && s->detailOpen && (s->draggingLeft || s->draggingRight || s->draggingRightThumb);
}

bool IsBoardCellRevealed(const Board& board, int row, int col)
{
	return IsCellRevealed(&board, row, col);
}

bool IsCellRevealed(const void* owner, int row, int col)
{
	const auto* s = FindSession(owner);
	if (!s || s->detailOpen)
		return false;
	if (s->cardOpen && s->lockedRow == row && s->lockedCol == col)
		return true;
	return s->revealRow == row && s->revealCol == col && RevealValid(col, s->revealExpireMs, SDL_GetTicks());
}

void DrawBoardDetailPanel(Board& board, Graphics* g)
{
	auto* s = FindSession(&board);
	if (!s || !s->detailOpen)
		return;
	const auto entries = VisibleEntries(board, false);
	DrawDetailPanelImpl(GetSession(&board), *board.mApp, &board, g, entries);
}

void HandleBoardMouseMove(Board& board, int x, int y)
{
	auto& s = GetSession(&board);
	s.mouseX = x;
	s.mouseY = y;
	s.pointerIn = board.mWidgetManager && board.mWidgetManager->mMouseIn && board.mApp->mActive;
}

bool HandleBoardDetailMouseDown(Board& board, int x, int y, int clickCount)
{
	auto& s = GetSession(&board);
	const bool handled = DetailMouseDownImpl(s, *board.mApp, x, y, clickCount);
	board.mPlantStatusSelected = (s.cardOpen || s.detailOpen) ? 1u : 0u;
	return handled;
}

bool HandleBoardDetailMouseMove(Board& board, int x, int y)
{
	return DetailMouseMoveImpl(GetSession(&board), x, y);
}

bool HandleBoardDetailMouseDrag(Board& board, int x, int y)
{
	return DetailMouseDragImpl(GetSession(&board), x, y);
}

bool HandleBoardDetailMouseUp(Board& board, int x, int y, int clickCount)
{
	return DetailMouseUpImpl(GetSession(&board), *board.mApp, x, y, clickCount);
}

bool HandleBoardDetailMouseWheel(Board& board, int delta)
{
	return DetailMouseWheelImpl(GetSession(&board), delta);
}

bool HandleBoardCardClick(Board& board, int x, int y, int clickCount, bool overHud, bool coinHit)
{
	auto& s = GetSession(&board);
	if (!s.cardOpen)
		return false;
	const bool spectating = BoardIsSpectating(board);
	s.isSpectator = spectating;
	const auto rawEntries = VisibleEntries(board, true);
	std::vector<PlantEntry> entries;
	entries.reserve(rawEntries.size());
	const bool accel = board.mApp && board.mApp->Is3DAccelerated();
	const int darkAlpha = spectating ? -1 : board.RelayLightningDarkAlpha();
	const auto lights = (!spectating && darkAlpha >= 180) ? board.LightningLightCenters() : std::vector<LawnEnvironment::LightSource>{};
	for (const auto& e : rawEntries)
	{
		const bool occ = spectating
			? (board.mApp->mRelay && board.mApp->mRelay->HasSyncV2SpectatorView() &&
				board.mApp->mRelay->IsSyncV2SpectatorCellOccluded(e.column, e.row, accel))
			: board.IsCellOccluded(e.column, e.row, darkAlpha, lights);
		if (!occ)
			entries.push_back(e);
	}
	const bool pool = spectating && board.mApp->mRelay->HasSyncV2SpectatorView()
		? (board.mApp->mRelay->SyncV2SpectatorScene() == BACKGROUND_3_POOL || board.mApp->mRelay->SyncV2SpectatorScene() == BACKGROUND_4_FOG)
		: board.StageHasPool();
	const bool roof = spectating && board.mApp->mRelay->HasSyncV2SpectatorView()
		? (board.mApp->mRelay->SyncV2SpectatorScene() == BACKGROUND_5_ROOF || board.mApp->mRelay->SyncV2SpectatorScene() == BACKGROUND_6_BOSS)
		: board.StageHasRoof();
	const bool handled = HandleCardClickImpl(s, *board.mApp, &board, entries, x, y, clickCount,
		overHud, coinHit, BoardOffsetX(board), pool, roof);
	board.mPlantStatusSelected = (s.cardOpen || s.detailOpen) ? 1u : 0u;
	return handled;
}

bool HandleBoardBadgeClick(Board& board, int x, int y, bool overHud)
{
	if (overHud || !board.CanShowPlantStatus() || board.mCursorObject->mCursorType != CURSOR_TYPE_NORMAL)
		return false;
	auto& s = GetSession(&board);
	const bool spectating = BoardIsSpectating(board);
	s.isSpectator = spectating;
	const auto rawEntries = VisibleEntries(board, true);
	std::vector<PlantEntry> entries;
	entries.reserve(rawEntries.size());
	const bool accel = board.mApp && board.mApp->Is3DAccelerated();
	const int darkAlpha = spectating ? -1 : board.RelayLightningDarkAlpha();
	const auto lights = (!spectating && darkAlpha >= 180) ? board.LightningLightCenters() : std::vector<LawnEnvironment::LightSource>{};
	for (const auto& e : rawEntries)
	{
		const bool occ = spectating
			? (board.mApp->mRelay && board.mApp->mRelay->HasSyncV2SpectatorView() &&
				board.mApp->mRelay->IsSyncV2SpectatorCellOccluded(e.column, e.row, accel))
			: board.IsCellOccluded(e.column, e.row, darkAlpha, lights);
		if (!occ)
			entries.push_back(e);
	}
	const bool pool = spectating && board.mApp->mRelay->HasSyncV2SpectatorView()
		? (board.mApp->mRelay->SyncV2SpectatorScene() == BACKGROUND_3_POOL || board.mApp->mRelay->SyncV2SpectatorScene() == BACKGROUND_4_FOG)
		: board.StageHasPool();
	const bool roof = spectating && board.mApp->mRelay->HasSyncV2SpectatorView()
		? (board.mApp->mRelay->SyncV2SpectatorScene() == BACKGROUND_5_ROOF || board.mApp->mRelay->SyncV2SpectatorScene() == BACKGROUND_6_BOSS)
		: board.StageHasRoof();
	const bool handled = HandleBadgeClickImpl(s, *board.mApp, entries, x, y, BoardOffsetX(board), pool, roof, board.mWidth);
	board.mPlantStatusSelected = (s.cardOpen || s.detailOpen) ? 1u : 0u;
	return handled;
}

bool HandleBoardEscape(Board& board)
{
	auto* s = FindSession(&board);
	if (!s)
		return false;
	auto& mut = GetSession(&board);
	if (mut.detailOpen)
	{
		mut.CloseDetail();
		board.mPlantStatusSelected = mut.cardOpen ? 1u : 0u;
		board.mApp->PlaySample(SOUND_GRAVEBUTTON);
		return true;
	}
	if (mut.cardOpen)
	{
		mut.CloseCard();
		mut.ClearReveal();
		board.mPlantStatusSelected = 0;
		return true;
	}
	return false;
}

// ============================================================================
// CoopStageWidget (2P Co-op & Observer/Spectator) Public APIs
// ============================================================================
void UpdateCoopInspect(void* owner, LawnApp& app, std::span<const PlantEntry> entries,
	int mouseX, int mouseY, bool pointerIn, bool canInspect, bool pool, bool roof, uint64_t source, bool spectating)
{
	auto& s = GetSession(owner);
	if (s.source != source || s.isSpectator != spectating)
	{
		s.source = source;
		s.isSpectator = spectating;
		s.isCoop2P = !spectating;
		s.ClearAll();
	}
	s.mouseX = mouseX;
	s.mouseY = mouseY;
	s.pointerIn = pointerIn;
	if (!canInspect)
	{
		s.ClearReveal();
		return;
	}
	UpdateRevealImpl(s, app, entries, mouseX, mouseY, pointerIn, false, 0, pool, roof);
}

void DrawCoopBadges(void* owner, LawnApp& app, Graphics* g,
	std::span<const PlantEntry> entries, bool pool, bool roof)
{
	const auto* s = FindSession(owner);
	if (!s)
	{
		if (!app.mClientSettings.mAlwaysShowPlantInfoBadge)
			return;
		InspectSession empty{};
		DrawBadgesImpl(empty, app, g, entries, 0, pool, roof);
		return;
	}
	DrawBadgesImpl(*s, app, g, entries, 0, pool, roof);
}

void DrawCoopFloatingCard(void* owner, LawnApp& app, Graphics* g,
	std::span<const PlantEntry> entries, bool pool, bool roof)
{
	auto* s = FindSession(owner);
	if (!s || !s->cardOpen || s->detailOpen)
		return;
	DrawFloatingCardImpl(GetSession(owner), app, g, entries, BOARD_WIDTH, 0, pool, roof, true);
}

void DrawCoopDetailPanel(void* owner, LawnApp& app, Graphics* g, std::span<const PlantEntry> entries)
{
	auto* s = FindSession(owner);
	if (!s || !s->detailOpen)
		return;
	DrawDetailPanelImpl(GetSession(owner), app, nullptr, g, entries);
}

bool IsCoopOverlayOpen(void* owner)
{
	const auto* s = FindSession(owner);
	return s && (s->cardOpen || s->detailOpen);
}

bool IsCoopFloatingCardOpen(void* owner)
{
	const auto* s = FindSession(owner);
	return s && s->cardOpen && !s->detailOpen;
}

bool IsCoopDetailPanelOpen(void* owner)
{
	const auto* s = FindSession(owner);
	return s && s->detailOpen;
}

bool IsPointInCoopFloatingCard(void* owner, int x, int y)
{
	const auto* s = FindSession(owner);
	return s && s->cardOpen && !s->detailOpen && s->hasCardLayout && s->cardLayout.card.Contains(x, y);
}

bool IsPointInCoopDetailPanel(void* owner, int x, int y)
{
	const auto* s = FindSession(owner);
	return s && s->detailOpen && ComputeDetailPanelLayout().panel.Contains(x, y);
}

bool IsCoopDetailDragging(void* owner)
{
	const auto* s = FindSession(owner);
	return s && s->detailOpen && (s->draggingLeft || s->draggingRight || s->draggingRightThumb);
}

bool HandleCoopDetailMouseDown(void* owner, LawnApp& app, int x, int y, int clickCount)
{
	return DetailMouseDownImpl(GetSession(owner), app, x, y, clickCount);
}

bool HandleCoopDetailMouseMove(void* owner, int x, int y)
{
	return DetailMouseMoveImpl(GetSession(owner), x, y);
}

bool HandleCoopDetailMouseDrag(void* owner, int x, int y)
{
	return DetailMouseDragImpl(GetSession(owner), x, y);
}

bool HandleCoopDetailMouseUp(void* owner, LawnApp& app, int x, int y, int clickCount)
{
	return DetailMouseUpImpl(GetSession(owner), app, x, y, clickCount);
}

bool HandleCoopDetailMouseWheel(void* owner, int delta)
{
	return DetailMouseWheelImpl(GetSession(owner), delta);
}

bool HandleCoopCardClick(void* owner, LawnApp& app, std::span<const PlantEntry> entries,
	int x, int y, int clickCount, bool overHud, bool hotspotHit, bool pool, bool roof, uint64_t source, bool spectating)
{
	auto& s = GetSession(owner);
	s.source = source;
	s.isSpectator = spectating;
	s.isCoop2P = !spectating;
	return HandleCardClickImpl(s, app, nullptr, entries, x, y, clickCount, overHud, hotspotHit, 0, pool, roof);
}

bool HandleCoopBadgeClick(void* owner, LawnApp& app, std::span<const PlantEntry> entries,
	int x, int y, bool canInspect, bool pool, bool roof, uint64_t source, bool spectating)
{
	if (!canInspect)
		return false;
	auto& s = GetSession(owner);
	s.source = source;
	s.isSpectator = spectating;
	s.isCoop2P = !spectating;
	return HandleBadgeClickImpl(s, app, entries, x, y, 0, pool, roof);
}

bool HandleCoopLawnTap(void* owner, LawnApp& app, std::span<const PlantEntry> entries,
	int x, int y, bool canInspect, bool pool, bool roof, uint64_t source, bool spectating)
{
#ifdef __ANDROID__
	if (!canInspect || app.mClientSettings.mAlwaysShowPlantInfoBadge)
		return false;
	auto& s = GetSession(owner);
	s.source = source;
	s.isSpectator = spectating;
	s.isCoop2P = !spectating;
	if (auto hit = FindCellAtPoint(entries, x, y, 0, pool, roof))
	{
		const uint64_t now = SDL_GetTicks();
		s.revealCol = hit->col;
		s.revealRow = hit->row;
		s.revealPlantId = hit->frontId;
		s.revealCellBounds = hit->cellBounds;
		s.revealBadgeRect = hit->badgeRect;
		s.revealSinceMs = now;
		s.revealExpireMs = now + kAndroidRevealTimeoutMs;
		return true;
	}
	s.ClearReveal();
	return false;
#else
	(void)owner; (void)app; (void)entries; (void)x; (void)y; (void)canInspect; (void)pool; (void)roof; (void)source; (void)spectating;
	return false;
#endif
}

void HandleCoopMouseMove(void* owner, int x, int y, bool pointerIn)
{
	auto& s = GetSession(owner);
	s.mouseX = x;
	s.mouseY = y;
	s.pointerIn = pointerIn;
}

bool HandleCoopEscape(void* owner)
{
	auto* s = FindSession(owner);
	if (!s)
		return false;
	auto& mut = GetSession(owner);
	if (mut.detailOpen)
	{
		mut.CloseDetail();
		return true;
	}
	if (mut.cardOpen)
	{
		mut.CloseCard();
		mut.ClearReveal();
		return true;
	}
	return false;
}
} // namespace PlantStatusView

// ============================================================================
// Board Member Implementations (Existing Signatures Preserved)
// ============================================================================
bool Board::CanShowPlantStatus()
{
	return mApp->mGameScene == SCENE_PLAYING && !mApp->HasVisibleDialog() && !HasLevelAwardDropped() &&
		!mApp->IsIZombieLevel() && mApp->mGameMode != GAMEMODE_CHALLENGE_ZEN_GARDEN &&
		mApp->mGameMode != GAMEMODE_TREE_OF_WISDOM;
}

void Board::ClearPlantInfoHover()
{
	mInfoPointerValid = mInfoTouch = false;
	mInfoSince = 0;
	mInfoCell = -1;
	mInfoBounds = mInfoPanel = Rect();
	mPlantStatusSelected = mPlantStatusPressed = 0;
	mPlantStatusPressedAt = 0;
	mDockedPlantHud.Clear();
	if (mPendingHudHover.isPlantCell) mPendingHudHover.Clear();
	PlantStatusView::GetSession(this).ClearAll();
}

void Board::MouseLeave()
{
	// Leaving window clears PC hover reveal ONLY, never closes a click-locked card or detail panel.
	auto& s = PlantStatusView::GetSession(this);
	s.pointerIn = false;
	s.ClearReveal();
	LawnWeatherHud::HandleMouseLeave(this);
	Widget::MouseLeave();
}

void Board::LostFocus()
{
	ClearPlantInfoHover();
	LawnWeatherHud::ClearInteraction(this);
	RelayQuickSunHud::Clear(this);
	Widget::LostFocus();
}

static std::vector<PlantStatusView::PlantEntry> FilterBoardVisiblePlantEntries(Board& board,
	std::span<const PlantStatusView::PlantEntry> rawEntries, bool spectating)
{
	std::vector<PlantStatusView::PlantEntry> out;
	out.reserve(rawEntries.size());
	const bool accel = board.mApp && board.mApp->Is3DAccelerated();
	const int darkAlpha = spectating ? -1 : board.RelayLightningDarkAlpha();
	const auto lights = (!spectating && darkAlpha >= 180)
		? board.LightningLightCenters() : std::vector<LawnEnvironment::LightSource>{};
	for (const auto& e : rawEntries)
	{
		const bool occ = spectating
			? (board.mApp && board.mApp->mRelay && board.mApp->mRelay->HasSyncV2SpectatorView() &&
				board.mApp->mRelay->IsSyncV2SpectatorCellOccluded(e.column, e.row, accel))
			: board.IsCellOccluded(e.column, e.row, darkAlpha, lights);
		if (!occ)
			out.push_back(e);
	}
	return out;
}

void Board::UpdatePlantInfoHover(bool pool, bool roof)
{
	auto& s = PlantStatusView::GetSession(this);
	if (!CanShowPlantStatus() || mCursorObject->mCursorType != CURSOR_TYPE_NORMAL)
	{
		ClearPlantInfoHover();
		return;
	}
	const bool spectating = PlantStatusView::BoardIsSpectating(*this);
	s.isSpectator = spectating;
	const auto entries = FilterBoardVisiblePlantEntries(*this, PlantStatusView::VisibleEntries(*this, true), spectating);
	const int offsetX = PlantStatusView::BoardOffsetX(*this);
	const bool pointerValid = mWidgetManager && mWidgetManager->mMouseIn && mApp->mActive && !mWidgetManager->mDownButtons;
	const int mx = mWidgetManager ? (mWidgetManager->mLastMouseX - mX) : -9999;
	const int my = mWidgetManager ? (mWidgetManager->mLastMouseY - mY) : -9999;
	s.mouseX = mx;
	s.mouseY = my;
	s.pointerIn = pointerValid;
	const bool blocked = IsPointBlockedByTopHud(mx, my) || (!spectating && IsDriftwoodUnderPointer(mx, my));
	PlantStatusView::UpdateRevealImpl(s, *mApp, entries, mx, my, pointerValid, blocked, offsetX, pool, roof);
	mPlantStatusSelected = (s.cardOpen || s.detailOpen) ? 1u : 0u;
}

void Board::DrawPlantInfoHint(Graphics* g)
{
	if (!CanShowPlantStatus())
		return;
	const auto& s = PlantStatusView::GetSession(this);
	const bool spectating = PlantStatusView::BoardIsSpectating(*this);
	const auto entries = FilterBoardVisiblePlantEntries(*this, PlantStatusView::VisibleEntries(*this, false), spectating);
	const bool pool = spectating && mApp->mRelay->HasSyncV2SpectatorView()
		? (mApp->mRelay->SyncV2SpectatorScene() == BACKGROUND_3_POOL || mApp->mRelay->SyncV2SpectatorScene() == BACKGROUND_4_FOG)
		: StageHasPool();
	const bool roof = spectating && mApp->mRelay->HasSyncV2SpectatorView()
		? (mApp->mRelay->SyncV2SpectatorScene() == BACKGROUND_5_ROOF || mApp->mRelay->SyncV2SpectatorScene() == BACKGROUND_6_BOSS)
		: StageHasRoof();
	// Note: RelaySyncReplicaV2 passes &lawn (already in lawn coords, offset=0); local Board passes &aGraphics (offsetX).
	PlantStatusView::DrawBadgesImpl(s, *mApp, g, entries, PlantStatusView::BoardOffsetX(*this), pool, roof);
}

void Board::DrawPlantStatus(Graphics* g)
{
	if (!CanShowPlantStatus())
		return;
	auto& s = PlantStatusView::GetSession(this);
	if (!s.cardOpen || s.detailOpen)
		return;
	const bool spectating = PlantStatusView::BoardIsSpectating(*this);
	s.isSpectator = spectating;
	const auto entries = FilterBoardVisiblePlantEntries(*this, PlantStatusView::VisibleEntries(*this, false), spectating);
	const bool pool = spectating && mApp->mRelay->HasSyncV2SpectatorView()
		? (mApp->mRelay->SyncV2SpectatorScene() == BACKGROUND_3_POOL || mApp->mRelay->SyncV2SpectatorScene() == BACKGROUND_4_FOG)
		: StageHasPool();
	const bool roof = spectating && mApp->mRelay->HasSyncV2SpectatorView()
		? (mApp->mRelay->SyncV2SpectatorScene() == BACKGROUND_5_ROOF || mApp->mRelay->SyncV2SpectatorScene() == BACKGROUND_6_BOSS)
		: StageHasRoof();
	PlantStatusView::DrawFloatingCardImpl(s, *mApp, g, entries, mWidth, PlantStatusView::BoardOffsetX(*this),
		pool, roof, spectating);
	mInfoPanel = s.hasCardLayout ? s.cardLayout.card : Rect();
	mPlantStatusSelected = s.cardOpen ? 1u : 0u;
}

bool Board::HandlePlantStatusClick(int x, int y, bool theAllowInspect)
{
	if (!theAllowInspect || !CanShowPlantStatus() || IsPointBlockedByTopHud(x, y) ||
		mCursorObject->mCursorType != CURSOR_TYPE_NORMAL)
		return false;

	auto& s = PlantStatusView::GetSession(this);
	const bool spectating = PlantStatusView::BoardIsSpectating(*this);
	s.isSpectator = spectating;
	const auto entries = FilterBoardVisiblePlantEntries(*this, PlantStatusView::VisibleEntries(*this, true), spectating);
	const bool pool = spectating && mApp->mRelay->HasSyncV2SpectatorView()
		? (mApp->mRelay->SyncV2SpectatorScene() == BACKGROUND_3_POOL || mApp->mRelay->SyncV2SpectatorScene() == BACKGROUND_4_FOG)
		: StageHasPool();
	const bool roof = spectating && mApp->mRelay->HasSyncV2SpectatorView()
		? (mApp->mRelay->SyncV2SpectatorScene() == BACKGROUND_5_ROOF || mApp->mRelay->SyncV2SpectatorScene() == BACKGROUND_6_BOSS)
		: StageHasRoof();
	const int offsetX = PlantStatusView::BoardOffsetX(*this);

	// 1. Direct click on a visible [!] badge opens & locks the floating card.
	if (PlantStatusView::HandleBadgeClickImpl(s, *mApp, entries, x, y, offsetX, pool, roof))
	{
		mPlantStatusSelected = s.cardOpen ? 1u : 0u;
		return true;
	}

#ifdef __ANDROID__
	// 2. Android on-demand mode: tapping a valid plant cell reveals its HP bar + [!] badge for 3 seconds.
	if (!mApp->mClientSettings.mAlwaysShowPlantInfoBadge)
	{
		if (auto hit = PlantStatusView::FindCellAtPoint(entries, x, y, offsetX, pool, roof))
		{
			const uint64_t now = SDL_GetTicks();
			s.revealCol = hit->col;
			s.revealRow = hit->row;
			s.revealPlantId = hit->frontId;
			s.revealCellBounds = hit->cellBounds;
			s.revealBadgeRect = hit->badgeRect;
			s.revealSinceMs = now;
			s.revealExpireMs = now + PlantStatusView::kAndroidRevealTimeoutMs;
			return true;
		}
		s.ClearReveal();
	}
#endif
	return false;
}

bool Board::FinishPlantStatusPress(int, int)
{
	// Click-locked floating cards & Android 3s reveals persist across pointer release.
	return false;
}
