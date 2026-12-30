#include "AlmanacHexPage.h"

#include "GameButton.h"
#include "../Plant.h"
#include "../System/ActiveGameConfig.h"
#include "../System/BattleHud.h"
#include "../System/EnemyHex.h"
#include "../System/ExtensionPlants.h"
#include "../System/MeteorShowerSideTable.h"
#include "../System/ScoreModeRules.h"
#include "../../GameConstants.h"
#include "../../LawnApp.h"
#include "../../Resources.h"
#include "../../PvzpLib/PvzpCommon.h"
#include "../../PvzpLib/PvzpStringFile.h"
#include "Common.h"
#include "graphics/Font.h"
#include "graphics/Graphics.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>

using namespace Sexy;

namespace
{
constexpr int kMinThumbHeight = 28;
constexpr int kScrollTrackWidth = 10;

enum class VariantCategory : uint8_t
{
	Terrain,
	Weather,
	Event,
};

struct StageVariantInfo
{
	const char* id;
	const char* nameKey;
	const char* nameFallback;
	const char* ruleKey;
	const char* ruleFallback;
	VariantCategory category;
	int defaultMinStage;
	int defaultMaxStage;
};

constexpr std::array<StageVariantInfo, 10> kStageVariants = {{
	{"portal", "RELAY_MUTATOR_PORTAL", "Portal Combat",
		"RELAY_MUTATOR_PORTAL_RULE", "Matching gates redirect zombies, shots, and lawn mowers.",
		VariantCategory::Terrain, 1, 100},
	{"protect-sunflower", "RELAY_MUTATOR_PROTECT_SUNFLOWER", "Protect the Sunflower",
		"RELAY_MUTATOR_PROTECT_SUNFLOWER_RULE", "Keep every golden sunflower alive for a Prismatic Hex.",
		VariantCategory::Event, 1, 100},
	{"random_projectiles", "RELAY_MUTATOR_RANDOM_PROJECTILES", "Random Projectiles",
		"RELAY_MUTATOR_RANDOM_PROJECTILES_RULE", "Shots turn random; zombies move and bite 50% faster.",
		VariantCategory::Event, 1, 100},
	{"vase_drop", "RELAY_MUTATOR_VASE_DROP", "Mystery Vase Drop",
		"RELAY_MUTATOR_VASE_DROP_RULE", "Break vases for plants, sun, or surprise zombies.",
		VariantCategory::Event, 1, 100},
	{"giant_toss_arena", "RELAY_MUTATOR_GIANT_TOSS_ARENA", "Gargantuar Legion",
		"RELAY_MUTATOR_GIANT_TOSS_ARENA_RULE", "Gargantuars spawn with escorts. Imps move and bite faster. The last slot holds Blover or Umbrella Leaf.",
		VariantCategory::Event, 4, 11},
	{"waterway_tracks", "RELAY_MUTATOR_WATERWAY_TRACKS", "Waterway Switch",
		"RELAY_MUTATOR_WATERWAY_TRACKS_RULE", "Move the platform along the track in column 5; slot 4 locks Lily Pad. Plants on a moving platform pause their attacks and production.",
		VariantCategory::Terrain, 1, 100},
	{"full_pool", "RELAY_MUTATOR_FULL_POOL", "Full Pool",
		"RELAY_MUTATOR_FULL_POOL_RULE", "All lanes are water. Slot 4 holds Lily Pad. Smash driftwood for a free plant.",
		VariantCategory::Terrain, 1, 100},
	{"lightning_night", "RELAY_MUTATOR_LIGHTNING_NIGHT", "Lightning Night",
		"RELAY_MUTATOR_LIGHTNING_NIGHT_RULE", "Lightning briefly lights the lawn. The last slot is locked to Plantern.",
		VariantCategory::Weather, 1, 100},
	{"blind_box", "RELAY_MUTATOR_BLIND_BOX", "Zombie Blind Box",
		"RELAY_MUTATOR_BLIND_BOX_RULE", "Zombies arrive inside mystery vases; break them to reveal what is inside.",
		VariantCategory::Event, 1, 100},
	{"column_like_you_see_em", "RELAY_MUTATOR_COLUMN_LIKE_YOU_SEE_EM", "Column Like You See 'Em",
		"RELAY_MUTATOR_COLUMN_LIKE_YOU_SEE_EM_RULE", "Plant entire columns at once. Choose your seeds and face massive waves on the roof.",
		VariantCategory::Terrain, 1, 100},
}};

bool IsCjkOrWideBreakChar(char32_t ch)
{
	return (ch >= 0x2E80 && ch <= 0x9FFF) ||
		(ch >= 0xF900 && ch <= 0xFAFF) ||
		(ch >= 0xFF00 && ch <= 0xFFEF) ||
		(ch >= 0x3000 && ch <= 0x303F);
}

Color LerpColor(const Color& a, const Color& b, float t)
{
	t = std::clamp(t, 0.0f, 1.0f);
	return Color(
		static_cast<int>(std::lround(a.mRed + (b.mRed - a.mRed) * t)),
		static_cast<int>(std::lround(a.mGreen + (b.mGreen - a.mGreen) * t)),
		static_cast<int>(std::lround(a.mBlue + (b.mBlue - a.mBlue) * t)),
		static_cast<int>(std::lround(a.mAlpha + (b.mAlpha - a.mAlpha) * t)));
}

// Smooth multi-stop prismatic gradient: #7A5CFF -> #E456C2 -> #30C2FF -> #FFD25A
Color SamplePrismaticGradient(float t)
{
	constexpr std::array<Color, 4> stops = {
		Color(0x7A, 0x5C, 0xFF),
		Color(0xE4, 0x56, 0xC2),
		Color(0x30, 0xC2, 0xFF),
		Color(0xFF, 0xD2, 0x5A),
	};
	t = std::clamp(t, 0.0f, 1.0f);
	const float scaled = t * static_cast<float>(stops.size() - 1);
	const size_t idx = std::min(stops.size() - 2, static_cast<size_t>(scaled));
	return LerpColor(stops[idx], stops[idx + 1], scaled - static_cast<float>(idx));
}

void DrawVerticalGradient(Graphics* g, int x, int y, int w, int h, const Color& top, const Color& bottom)
{
	if (w <= 0 || h <= 0) return;
	for (int row = 0; row < h; ++row)
	{
		const float t = (h > 1) ? static_cast<float>(row) / static_cast<float>(h - 1) : 0.0f;
		g->SetColor(LerpColor(top, bottom, t));
		g->FillRect(x, y + row, w, 1);
	}
}

void DrawPrismaticVerticalBar(Graphics* g, int x, int y, int w, int h)
{
	if (h <= 0 || w <= 0) return;
	for (int row = 0; row < h; ++row)
	{
		const float t = (h > 1) ? static_cast<float>(row) / static_cast<float>(h - 1) : 0.0f;
		g->SetColor(SamplePrismaticGradient(t));
		g->FillRect(x, y + row, w, 1);
	}
}

void DrawPrismaticBorderRect(Graphics* g, const Rect& r, int thickness)
{
	if (r.mWidth <= 0 || r.mHeight <= 0 || thickness <= 0) return;
	for (int col = 0; col < r.mWidth; ++col)
	{
		const float t = (r.mWidth > 1) ? static_cast<float>(col) / static_cast<float>(r.mWidth - 1) : 0.0f;
		g->SetColor(SamplePrismaticGradient(t));
		g->FillRect(r.mX + col, r.mY, 1, thickness);
		g->FillRect(r.mX + col, r.mY + r.mHeight - thickness, 1, thickness);
	}
	for (int row = 0; row < r.mHeight; ++row)
	{
		const float t = (r.mHeight > 1) ? static_cast<float>(row) / static_cast<float>(r.mHeight - 1) : 0.0f;
		g->SetColor(SamplePrismaticGradient(t));
		g->FillRect(r.mX, r.mY + row, thickness, 1);
		g->FillRect(r.mX + r.mWidth - thickness, r.mY + row, thickness, 1);
	}
}

Color QualityBorderColor(RelayPerkQuality q)
{
	switch (q)
	{
	case RelayPerkQuality::Silver: return Color(0xB8, 0xC4, 0xD4);
	case RelayPerkQuality::Gold: return Color(0xF0, 0xB2, 0x32);
	case RelayPerkQuality::Prismatic: return Color(0xE4, 0x56, 0xC2);
	default: return Color(0xB8, 0xC4, 0xD4);
	}
}

Color VariantCategoryColor(VariantCategory cat)
{
	switch (cat)
	{
	case VariantCategory::Terrain: return Color(0x4E, 0xA3, 0x5A);
	case VariantCategory::Weather: return Color(0x3F, 0x97, 0xCC);
	case VariantCategory::Event: return Color(0xD9, 0x82, 0x2B);
	}
	return Color(0x8C, 0x97, 0xA8);
}

void DrawQualityStrip(Graphics* g, int x, int y, int w, int h, bool isMulti, RelayPerkQuality q, AlmanacHexPage::QualityFilter filter, const RelayPerkDefinition* perk = nullptr)
{
	if (isMulti && filter == AlmanacHexPage::QualityFilter::All)
	{
		constexpr std::array<RelayPerkQuality, 3> allTiers = {
			RelayPerkQuality::Silver, RelayPerkQuality::Gold, RelayPerkQuality::Prismatic
		};
		std::vector<RelayPerkQuality> tiers;
		for (RelayPerkQuality t : allTiers)
		{
			if (!perk || perk->SupportsQuality(t))
				tiers.push_back(t);
		}
		if (tiers.empty())
			tiers.assign(allTiers.begin(), allTiers.end());
		const int count = static_cast<int>(tiers.size());
		const int gap = count > 1 ? 1 : 0;
		const int seg = std::max(1, (h - gap * (count - 1)) / count);
		for (int i = 0; i < count; ++i)
		{
			const int sy = y + i * (seg + gap);
			const int sh = (i + 1 == count) ? std::max(1, y + h - sy) : seg;
			if (tiers[static_cast<size_t>(i)] == RelayPerkQuality::Prismatic)
				DrawPrismaticVerticalBar(g, x, sy, w, sh);
			else if (tiers[static_cast<size_t>(i)] == RelayPerkQuality::Gold)
				DrawVerticalGradient(g, x, sy, w, sh, Color(0xD9, 0x82, 0x0B), Color(0xFF, 0xD4, 0x5C));
			else
				DrawVerticalGradient(g, x, sy, w, sh, Color(0x8C, 0x97, 0xA8), Color(0xCF, 0xD8, 0xE3));
		}
		return;
	}

	RelayPerkQuality effective = q;
	if (isMulti && filter != AlmanacHexPage::QualityFilter::All)
		effective = static_cast<RelayPerkQuality>(static_cast<int>(filter));

	if (effective == RelayPerkQuality::Prismatic)
		DrawPrismaticVerticalBar(g, x, y, w, h);
	else if (effective == RelayPerkQuality::Gold)
		DrawVerticalGradient(g, x, y, w, h, Color(0xD9, 0x82, 0x0B), Color(0xFF, 0xD4, 0x5C));
	else
		DrawVerticalGradient(g, x, y, w, h, Color(0x8C, 0x97, 0xA8), Color(0xCF, 0xD8, 0xE3));
}

// Truncate single-line string cleanly with "..." without scaling/blurring bitmap fonts
std::string EllipsizeText(_Font* font, std::string_view text, int maxWidth)
{
	if (!font || maxWidth <= 0 || font->StringWidth(text) <= maxWidth)
		return std::string(text);

	constexpr std::string_view ellipsis = "...";
	const int ellipsisW = font->StringWidth(ellipsis);
	const int budget = std::max(0, maxWidth - ellipsisW);

	size_t offset = 0;
	size_t lastGood = 0;
	int curW = 0;
	char32_t prevCh = 0;
	while (offset < text.size())
	{
		const size_t charStart = offset;
		char32_t ch = 0;
		if (!UTF8DecodeNext(text, offset, ch))
			break;
		const int adv = prevCh ? font->CharWidthKern(ch, prevCh) : font->CharWidth(ch);
		if (curW + adv > budget)
			break;
		curW += adv;
		prevCh = ch;
		lastGood = offset;
		(void)charStart;
	}
	std::string out(text.substr(0, lastGood));
	out.append(ellipsis);
	return out;
}

void DrawCrispText(Graphics* g, _Font* font, const std::string& text, int x, int baselineY, int maxWidth, const Color& color, int justify, bool shadow = false, const Color& shadowColor = Color(0x26, 0x11, 0x04))
{
	if (!font || text.empty())
		return;
	const std::string display = (maxWidth > 0) ? EllipsizeText(font, text, maxWidth) : text;
	const int w = font->StringWidth(display);
	int drawX = x;
	if (justify == 0)
		drawX = x - w / 2;
	else if (justify > 0)
		drawX = x - w;

	g->SetFont(font);
	if (shadow)
	{
		g->SetColor(shadowColor);
		g->DrawString(display, drawX + 1, baselineY + 1);
	}
	g->SetColor(color);
	g->DrawString(display, drawX, baselineY);
}

std::string StripFamilyPrefixForCard(std::string_view fullTitle)
{
	constexpr std::array<std::string_view, 9> prefixes = {
		"\xE8\xB1\x8C\xE8\xB1\x86\xE5\xAE\xB6\xE6\x97\x8F\xC2\xB7", // 豌豆家族·
		"\xE6\x8A\x95\xE6\x89\x8B\xE5\xAE\xB6\xE6\x97\x8F\xC2\xB7", // 投手家族·
		"\xE8\x98\x91\xE8\x8F\x87\xE5\xAE\xB6\xE6\x97\x8F\xC2\xB7", // 蘑菇家族·
		"\xE8\xB1\x8C\xE8\xB1\x86\xE5\xAE\xB6\xE6\x97\x8F\xEF\xBC\x9A", // 豌豆家族：
		"\xE6\x8A\x95\xE6\x89\x8B\xE5\xAE\xB6\xE6\x97\x8F\xEF\xBC\x9A", // 投手家族：
		"\xE8\x98\x91\xE8\x8F\x87\xE5\xAE\xB6\xE6\x97\x8F\xEF\xBC\x9A", // 蘑菇家族：
		"Pea Family: ",
		"Lobber Family: ",
		"Mushroom Family: ",
	};
	for (std::string_view p : prefixes)
	{
		if (fullTitle.starts_with(p) && fullTitle.size() > p.size())
			return std::string(fullTitle.substr(p.size()));
	}
	return std::string(fullTitle);
}

bool IsSeedAvailableForDisplay(SeedType seed)
{
	if (seed < SEED_EXT_FIRST)
		return true;
	return ExtensionPlants::Available(seed);
}

std::string FamilyName(LawnApp* app, PlantFamily family)
{
	switch (family)
	{
	case PlantFamily::Pea: return app->GetString("ALMANAC_HEX_FAMILY_PEA", "Pea");
	case PlantFamily::Lobber: return app->GetString("ALMANAC_HEX_FAMILY_LOBBER", "Lobber");
	case PlantFamily::Mushroom: return app->GetString("ALMANAC_HEX_FAMILY_MUSHROOM", "Mushroom");
	default: return {};
	}
}

std::string VariantCategoryName(LawnApp* app, VariantCategory cat)
{
	switch (cat)
	{
	case VariantCategory::Terrain: return app->GetString("ALMANAC_HEX_VAR_CAT_TERRAIN", "Terrain");
	case VariantCategory::Weather: return app->GetString("ALMANAC_HEX_VAR_CAT_WEATHER", "Weather");
	case VariantCategory::Event: return app->GetString("ALMANAC_HEX_VAR_CAT_EVENT", "Event");
	}
	return {};
}

RelayPerkQuality EnemyHexQuality(int tier)
{
	if (tier >= 3) return RelayPerkQuality::Prismatic;
	if (tier == 2) return RelayPerkQuality::Gold;
	return RelayPerkQuality::Silver;
}

int QualitySortRank(bool isMulti, RelayPerkQuality q)
{
	if (isMulti)
		return 3;
	switch (q)
	{
	case RelayPerkQuality::Prismatic: return 0;
	case RelayPerkQuality::Gold: return 1;
	case RelayPerkQuality::Silver: return 2;
	default: return 3;
	}
}

void DrawVanillaAlmanacBackdrop(Graphics* g)
{
	// Reuse IMAGE_ALMANAC_INDEXBACK: vanilla stone top plaque + warm parchment + outer stone border
	g->DrawImage(IMAGE_ALMANAC_INDEXBACK, Rect(0, 0, BOARD_WIDTH, 150), Rect(0, 0, BOARD_WIDTH, 150));
	g->DrawImage(IMAGE_ALMANAC_INDEXBACK, Rect(0, 150, BOARD_WIDTH, 290), Rect(0, 96, BOARD_WIDTH, 54));
	g->DrawImage(IMAGE_ALMANAC_INDEXBACK, Rect(0, 440, BOARD_WIDTH, BOARD_HEIGHT - 440), Rect(0, 440, BOARD_WIDTH, BOARD_HEIGHT - 440));
}

void DrawWarmWoodScrollbar(Graphics* g, const Rect& track, const Rect& thumb, bool active)
{
	g->SetColor(Color(0xAE, 0x8B, 0x5B));
	g->FillRect(track);
	g->SetColor(Color(0x82, 0x60, 0x37));
	g->DrawRect(track.mX, track.mY, track.mWidth - 1, track.mHeight - 1);

	g->SetColor(active ? Color(0x82, 0x57, 0x2E) : Color(0x6D, 0x48, 0x25));
	g->FillRect(thumb.mX + 1, thumb.mY + 1, thumb.mWidth - 2, thumb.mHeight - 2);
	g->SetColor(Color(0x99, 0x6D, 0x42));
	g->FillRect(thumb.mX + 1, thumb.mY + 1, thumb.mWidth - 2, 1);
	g->FillRect(thumb.mX + 1, thumb.mY + 1, 1, thumb.mHeight - 2);
	g->SetColor(Color(0x45, 0x2B, 0x12));
	g->FillRect(thumb.mX + 1, thumb.mY + thumb.mHeight - 2, thumb.mWidth - 2, 1);
	g->FillRect(thumb.mX + thumb.mWidth - 2, thumb.mY + 1, 1, thumb.mHeight - 2);
}

void AppendPerkLiveParameters(LawnApp* app, const RelayPerkDefinition& perk, std::vector<std::string>& out)
{
	const std::string_view id = perk.id;
	if (perk.effect == RelayPerkEffect::FamilyElement)
	{
		const int buildup = RelayPerkNumber(id, "buildupPercent", perk.percentPerLevel, 0, 100);
		out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_BUILDUP", "Elemental Buildup: +{}%"), std::make_format_args(buildup)));
		if (perk.family == PlantFamily::Lobber)
		{
			const int splash = RelayPerkNumber(id, "splashBuildupPercent", 5, 0, 100);
			out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_SPLASH_BUILDUP", "Splash Buildup: +{}%"), std::make_format_args(splash)));
		}
	}
	else if (id == "family-pea-barrage")
	{
		const int crit = RelayPerkNumber(id, "critRatePercent", 35, 0, 100);
		const auto rules = GetPeaBarrageRules();
		const int targets = rules.pierceCount + 1;
		const std::string radiusTiles = FormatTiles(rules.radiusPx);
		out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_CRIT_TARGETS", "Crit Chance: +{}%  |  Max Targets: {}"), std::make_format_args(crit, targets)));
		out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_WAVE_RADIUS", "Shockwave: {}% dmg  |  Radius: {} tiles"), std::make_format_args(rules.damagePercent, radiusTiles)));
	}
	else if (id == "family-lobber-meteor-rain")
	{
		const auto r = MeteorShowerSideTable::GetMeteorShowerRules();
		const double minSec = r.barrageMinStaggerTicks / 100.0;
		const double maxSec = r.barrageStaggerTicks / 100.0;
		out.push_back(std::vformat(
			app->GetString("ALMANAC_HEX_P_METEOR_BARRAGE_1", "Attack Speed: +{}%  |  Barrage: every {} attacks (+1 per {}% speed)"),
			std::make_format_args(r.attackSpeedBonusPercent, r.barrageEveryNAttacks, r.extraLobPerAttackSpeedPercent)));
		out.push_back(std::vformat(
			app->GetString("ALMANAC_HEX_P_METEOR_BARRAGE_2", "Barrage Damage: {}%  |  Control/Element: {}%  |  Stagger: {:.2g}-{:.2g}s"),
			std::make_format_args(r.barrageDamagePercent, r.barrageControlAndElementPercent, minSec, maxSec)));
		out.push_back(std::vformat(
			app->GetString("ALMANAC_HEX_P_METEOR_DROP", "Meteors: {}  |  Damage: {}%  |  Control/Element: {}%  |  Chance: {}% (per {}% spd +{}%, +{}%/miss)"),
			std::make_format_args(r.meteorDropCount, r.meteorDamagePercent, r.meteorControlAndElementPercent,
				r.meteorBaseChancePercent, r.extraLobPerAttackSpeedPercent, r.meteorBaseChanceStepPer50SpeedPercent, r.meteorMissBonusPercent)));
	}
	else if (id == "family-mushroom-spore-burst")
	{
		const int crit = RelayPerkNumber(id, "critRatePercent", 25, 0, 100);
		const int radius = RelayPerkNumber(id, "radiusPx", 170, 1, 1000);
		const std::string radiusTiles = FormatTiles(radius);
		const int baseDmg = RelayPerkNumber(id, "damagePercent", 45, 0, 100);
		out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_CRIT_RADIUS", "Crit Chance: +{}%  |  Ring Radius: {} tiles"), std::make_format_args(crit, radiusTiles)));
		out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_SPORE_BASE", "Base Burst Damage: {}%"), std::make_format_args(baseDmg)));
	}
	else if (id == "snow-pea-frost-rail")
	{
		const int chance = RelayPerkNumber(id, "chancePercent", 20, 0, 100);
		const int pity = RelayPerkNumber(id, "guaranteeAfterMisses", 9, 1, 100);
		const int lanceDmg = RelayPerkNumber(id, "lanceDamage", 60, 1, 10000);
		const int trailSpd = RelayPerkNumber(id, "trailSpeedPercent", 30, 0, 500);
		const int trailCrit = RelayPerkNumber(id, "trailCritPercent", 15, 0, 100);
		out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_CHANCE_PITY", "Trigger Chance: {}%  |  Pity: {} misses"), std::make_format_args(chance, pity)));
		out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_LANCE_DMG", "Ice Lance Base Damage: {}"), std::make_format_args(lanceDmg)));
		out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_TRAIL_BUFF", "Trail Bonus: +{}% speed  |  +{}% crit"), std::make_format_args(trailSpd, trailCrit)));
	}
	else if (id == "snow-pea-icebreaker")
	{
		const int bonus = RelayPerkNumber(id, "percentPerLevel", 25, 0, 1000);
		const int shieldFreeze = RelayPerkNumber(id, "shieldBreakFreezePercent", 40, 0, 100);
		out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_ICEBREAKER", "Chilled Bonus: +{}%  |  Shield Break: +{}% freeze"), std::make_format_args(bonus, shieldFreeze)));
	}
	else if (id == "pea-chaos-power")
	{
		const int chance = RelayPerkNumber(id, "chancePercent", 50, 0, 100);
		out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_CHAOS_CHANCE", "Elemental Pea Chance: {}%"), std::make_format_args(chance)));
	}
	else if (id == "sunflower-grow-toward-the-sun")
	{
		const int perPlant = RelayPerkNumber(id, "percentPerLevel", 3, 0, 100);
		const int cap = RelayPerkNumber(id, "maxSpeedPercent", 30, 0, 500);
		out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_SUN_GROW", "Per Sunflower: +{}%  |  Max Cap: +{}%"), std::make_format_args(perPlant, cap)));
	}
	else if (id == "wallnut-self-repair")
	{
		const double delay = RelayPerkNumber(id, "delayTicks", 400, 1, 10000) / 100.0;
		const int amount = RelayPerkNumber(id, "amount", 10, 1, 10000);
		out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_REPAIR", "Out-of-Combat Delay: {:.2g}s  |  Repair: {}/s"), std::make_format_args(delay, amount)));
	}
	else if (id == "wallnut-thorns")
	{
		const auto r = GetWallnutThornsRules();
		const double cd = r.cooldownTicks / 100.0;
		out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_THORNS_1", "Threshold: {} dmg  |  Counter: {} dmg"), std::make_format_args(r.damageThreshold, r.damage)));
		out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_THORNS_2", "Range: {} tile  |  Cooldown: {:.2g}s"), std::make_format_args(r.rangeTiles, cd)));
	}
	else if (id == "potato-blazing-mine")
	{
		const double dur = RelayPerkNumber(id, "durationTicks", 600, 1, 10000) / 100.0;
		const int dps = RelayPerkNumber(id, "damagePerTick", 60, 1, 10000);
		out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_SCORCH", "Scorched Ground: {}/s  |  Duration: {:.2g}s"), std::make_format_args(dps, dur)));
	}
	else if (id == "repeater-gatling-rehearsal")
	{
		const int perKill = RelayPerkNumber(id, "speedPercentPerKill", 3, 0, 100);
		const int maxKills = RelayPerkNumber(id, "maxSpeedKills", 15, 1, 100);
		out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_GATLING", "Per Kill: +{}% speed  |  Upgrade at: {} kills"), std::make_format_args(perKill, maxKills)));
	}
	else if (id == "cherry-cheap-powder" || id == "threepeater-lightweight" || id == "tangle-kelp-cheap-weed")
	{
		const int defDisc = (id == "tangle-kelp-cheap-weed") ? 10 : 25;
		const int disc = RelayPerkNumber(id, "sunDiscount", defDisc, 0, 500);
		out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_SUN_DISCOUNT", "Sun Cost Reduction: -{}"), std::make_format_args(disc)));
	}
	else if (id == "puff-night-raid")
	{
		const int spd = RelayPerkNumber(id, "percentPerLevel", 20, 0, 500);
		const int rng = RelayPerkNumber(id, "rangeBonusPx", 80, 0, 800);
		const std::string rangeTiles = FormatTiles(rng);
		out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_PUFF", "Attack Speed: +{}%  |  Extra Range: +{} tiles"), std::make_format_args(spd, rangeTiles)));
	}
	else if (id == "sun-shroom-colony-resonance")
	{
		const int extra = RelayPerkNumber(id, "extraMatureSun", 5, 0, 500);
		const int drops = RelayPerkNumber(id, "dropsPerGift", 6, 1, 100);
		out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_SUNSHROOM", "Mature Bonus: +{} sun  |  Gift Every: {} drops"), std::make_format_args(extra, drops)));
	}
	else if (id == "hypno-shroom-genetic-mutation")
	{
		const int extraCost = RelayPerkNumber(id, "extraSunCost", 45, 0, 500);
		const double extraCd = RelayPerkNumber(id, "extraCooldownTicks", 2500, 0, 60000) / 100.0;
		out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_HYPNO", "Extra Cost: +{} sun  |  Extra Cooldown: +{:.2g}s"), std::make_format_args(extraCost, extraCd)));
	}
	else if (id == "ice-shroom-absolute-zero")
	{
		const double dur = RelayPerkNumber(id, "durationTicks", 500, 1, 10000) / 100.0;
		const int dmg = RelayPerkNumber(id, "damage", 500, 0, 100000);
		out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_ABSZERO", "Chilling Duration: {:.2g}s  |  Final Ice Damage: {}"), std::make_format_args(dur, dmg)));
	}
	else if (id == "lily-pad-water-supply")
	{
		const int spd = RelayPerkNumber(id, "percentPerLevel", 15, 0, 500);
		out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_CARRIER_SPD", "Carrier Attack Speed: +{}%"), std::make_format_args(spd)));
	}
	else if (id == "execute")
	{
		const int th = RelayPerkNumber(id, "thresholdPercent", 5, 1, 50);
		out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_EXECUTE", "Execute Threshold: < {}% max body HP"), std::make_format_args(th)));
	}
	else if (id == "tap-dance")
	{
		const int spd = RelayPerkNumber(id, "speedPercentPerHit", 1, 0, 100);
		const double dur = RelayPerkNumber(id, "durationTicks", 500, 1, 10000) / 100.0;
		out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_TAPDANCE", "Per Hit: +{}% speed  |  Decay After: {:.2g}s"), std::make_format_args(spd, dur)));
	}
	else if (id == "hoarding")
	{
		const double iv = RelayPerkNumber(id, "intervalTicks", 300, 1, 10000) / 100.0;
		const int bonus = RelayPerkNumber(id, "moneyBonusPercent", 10, 0, 1000);
		out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_HOARDING", "Collect Interval: {:.2g}s  |  Coin Bonus: +{}%"), std::make_format_args(iv, bonus)));
	}
	else if (id == "final-execution")
	{
		const int red = RelayPerkNumber(id, "directDamageReductionPercent", 10, 0, 90);
		const int cap = RelayPerkNumber(id, "thresholdCapPercent", 35, 1, 90);
		const int eliteCap = RelayPerkNumber(id, "eliteThresholdCapPercent", 18, 1, 90);
		const int blast = RelayPerkNumber(id, "blastHealthPercent", 15, 0, 100);
		out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_FINEXEC_1", "Direct Damage: -{}%  |  Execute Blast: {}% HP"), std::make_format_args(red, blast)));
		out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_FINEXEC_2", "Threshold Cap: {}% (Elite/Giant {}%)"), std::make_format_args(cap, eliteCap)));
	}
	else if (id == "chosen-one")
	{
		const int bonus = RelayPerkNumber(id, "bonusPercent", ChosenOneRules::BonusPercent, 0, 1000);
		const int cd = RelayPerkNumber(id, "cooldownReducePercent", 15, 0, 99);
		out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_CHOSEN", "All-Stat Bonus: +{}%  |  Cooldown: -{}%"), std::make_format_args(bonus, cd)));
	}
	else if (id == "super-glove")
	{
		const double cd = SuperGloveCooldownTicks() / 100.0;
		out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_SUPERGLOVE", "Separate glove slot. Move to a valid tile. Cooldown: {:.2g}s. Optional key in Keyboard Shortcuts (default: none)."), std::make_format_args(cd)));
	}
	else if (id == "double_magazine")
	{
		const int charges = RelayPerkNumber(id, "max_charges", 2, 1, 2);
		out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_MAGAZINE", "Max Stored Charges: {}"), std::make_format_args(charges)));
	}
	else if (id == "critical-rhythm")
	{
		const int crit = RelayPerkNumber(id, "critRatePercent", 15, 0, 100);
		const int perStack = RelayPerkNumber(id, "speedPercentPerStack", 5, 0, 100);
		const int stacks = RelayPerkNumber(id, "maxStacks", 5, 1, 100);
		const double dur = RelayPerkNumber(id, "durationTicks", 500, 1, 10000) / 100.0;
		out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_CRITRHYTHM_1", "Crit Chance: +{}%  |  Per Stack: +{}% (max {})"), std::make_format_args(crit, perStack, stacks)));
		out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_CRITRHYTHM_2", "Stack Duration: {:.2g}s"), std::make_format_args(dur)));
	}
	else if (id == "cattail-magic")
    {
        const int speed = perk.Percent(perk.OfferQuality());
        out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_MAGIC_CAT", "Attack Speed: +{}%  |  Cob Projectile Chance: 1%"), std::make_format_args(speed)));
    }
    else if (id == "bonk-master")
    {
        const int speed = perk.Percent(perk.OfferQuality());
        out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_BONK_MASTER", "Attack Speed: +{}%  |  Energy per Strike: +5%"), std::make_format_args(speed)));
        out.push_back(app->GetString("ALMANAC_HEX_P_BONK_KNOCKBACK", "Area Uppercut: Half-tile Knockback"));
        const int health = RelayPerkNumber("bonk-master", "extraHealth", 200, 0, 100000);
        out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_BONK_HEALTH", "Maximum Health: +{}"), std::make_format_args(health)));
    }
    else if (id == "score_root_recycle_silver" || id == "score_root_recycle_gold")
	{
		const int defPct = (id == "score_root_recycle_silver") ? 10 : 20;
		const int pct = RelayPerkNumber(id, "recyclePercent", defPct, 0, 100);
		const int maxStg = RelayPerkNumber(id, "maxStage", 3, 1, 4);
		out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_SCORE_RECYCLE", "Recycle Rate: {}%  |  Offered Stages: P1–P{}"),
			std::make_format_args(pct, maxStg)));
	}
	else if (id == "score_sun_compound")
	{
		const int pct = RelayPerkNumber(id, "interestPercent", 20, 0, 100);
		const int cap = RelayPerkNumber(id, "maxInterestSun", 400, 0, 5000);
		out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_SCORE_COMPOUND", "Carryover Interest: {}%  |  Cap: {} Sun/stage"),
			std::make_format_args(pct, cap)));
	}
	else if (id == "score_rush_horn")
	{
		const int sun = RelayPerkNumber(id, "bonusSun", 75, 0, 1000);
		const double mult = RelayPerkNumber(id, "bonusMultBp", 25, 0, 200) / 100.0;
		out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_SCORE_RUSH_HORN", "Extra Rush Sun: +{}  |  Multiplier Bonus: +{:.2f}x"),
			std::make_format_args(sun, mult)));
	}
	else if (id == "score_frugal_reroll")
	{
		const int charges = RelayPerkNumber(id, "freeRerollsPerStage", 2, 0, 10);
		out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_SCORE_FRUGAL", "Free Refreshes: {}/stage (0 coins, 0 sun, no tier bump)"),
			std::make_format_args(charges)));
	}
	else if (id == "slow-tempo")
	{
		const int slow = RelayPerkNumber(id, "flightSlowPercent", 20, 0, 99);
		const int dmg = RelayPerkNumber(id, "damagePercent", 20, 0, 1000);
		out.push_back(std::vformat(app->GetString("ALMANAC_HEX_P_SLOWTEMPO", "Projectile Speed: -{}%  |  Damage: +{}%"), std::make_format_args(slow, dmg)));
	}
}
} // namespace

AlmanacHexPage::AlmanacHexPage(LawnApp* theApp)
	: mApp(theApp)
{
}

AlmanacHexPage::~AlmanacHexPage() = default;

bool AlmanacHexPage::HasPlantRelatedPerks(SeedType theSeed)
{
	if (theSeed == SEED_NONE || theSeed == SEED_IMITATER)
		return false;
	const PlantFamily plantFamily = GetPlantFamily(theSeed);
	for (const auto& perk : GetRelayPerkDefinitions())
	{
		if (!perk.Enabled())
			continue;
		if (!perk.plants.empty() && std::ranges::find(perk.plants, theSeed) != perk.plants.end())
			return true;
		if (perk.family != PlantFamily::None && perk.family == plantFamily)
			return true;
	}
	return false;
}

std::string AlmanacHexPage::QualityDisplayName(RelayPerkQuality q) const
{
	switch (q)
	{
	case RelayPerkQuality::Silver: return mApp->GetString("ALMANAC_HEX_QUALITY_SILVER", "Silver");
	case RelayPerkQuality::Gold: return mApp->GetString("ALMANAC_HEX_QUALITY_GOLD", "Gold");
	case RelayPerkQuality::Prismatic: return mApp->GetString("ALMANAC_HEX_QUALITY_PRISMATIC", "Prismatic");
	default: return {};
	}
}

std::string AlmanacHexPage::DisplayPlantName(SeedType seed) const
{
	switch (seed)
	{
	case SEED_HYPNOSHROOM:
		return mApp->GetString("ALMANAC_HEX_PLANT_HYPNO", "Hypno-shroom");
	case SEED_REPEATER:
		return mApp->GetString("ALMANAC_HEX_PLANT_REPEATER", "Repeater");
	case SEED_ICESHROOM:
		return mApp->GetString("ALMANAC_HEX_PLANT_ICESHROOM", "Ice-shroom");
	case SEED_WALLNUT:
		return mApp->GetString("ALMANAC_HEX_PLANT_WALLNUT", "Wall-nut");
	default:
		return std::string(PvzpStringTranslate(Plant::GetNameString(seed, SEED_NONE)));
	}
}

void AlmanacHexPage::OpenDefault()
{
	mTab = Tab::PlayerHex;
	mQualityFilter = QualityFilter::All;
	mScopeFilter = ScopeFilter::All;
	mPlantFilterSeed.reset();
	mReturnToPlantSeed.reset();
	mCachedConfigRevision = ActiveGameConfig::Revision();
	RebuildEntries(true);
}

std::vector<std::string> AlmanacHexPage::FormatPerkLiveParameters(LawnApp* theApp, const RelayPerkDefinition& thePerk)
{
	std::vector<std::string> out;
	AppendPerkLiveParameters(theApp, thePerk, out);
	return out;
}

std::string AlmanacHexPage::FormatEnemyJackParams(LawnApp* theApp)
{
	const int offset = ActiveGameConfig::Int("enemy_hexes.jack_death_box.offset_px", -70, -240, 0);
	const double mult = ActiveGameConfig::Number("enemy_hexes.jack_death_box.damage_multiplier", 1.0, 0.0, 10.0);
	const std::string offsetTiles = FormatTiles(offset);
	return std::vformat(theApp->GetString("ALMANAC_HEX_ENEMY_JACK_PARAMS", "Blast Offset: {} tiles  |  Damage Multiplier: {:.2g}x"),
		std::make_format_args(offsetTiles, mult));
}

void AlmanacHexPage::OpenForPlant(SeedType theSeed)
{
	mTab = Tab::PlayerHex;
	mQualityFilter = QualityFilter::All;
	mScopeFilter = ScopeFilter::All;
	mPlantFilterSeed = theSeed;
	mReturnToPlantSeed = theSeed;
	mCachedConfigRevision = ActiveGameConfig::Revision();
	RebuildEntries(true);
}

void AlmanacHexPage::RefreshIfConfigChanged()
{
	const auto rev = ActiveGameConfig::Revision();
	if (rev != mCachedConfigRevision)
	{
		mCachedConfigRevision = rev;
		RebuildEntries(false);
	}
}

AlmanacHexPage::Layout AlmanacHexPage::ComputeLayout() const
{
	Layout l{};
	constexpr int leftX = 22;
	constexpr int leftW = 434;
	constexpr int tabGap = 6;
	const int tabW = (leftW - 2 * tabGap) / 3; // 140
	for (int i = 0; i < 3; ++i)
		l.tabs[i] = Rect(leftX + i * (tabW + tabGap), 84, tabW, 34);

	l.leftWellRect = Rect(leftX, 118, leftW, 428); // y = 118..546

	_Font* pillFont = FONT_BRIANNETOD12;
	constexpr int innerX = leftX + 10;
	constexpr int innerW = leftW - 20; // 414

	auto layoutCompactPills = [&](const std::array<std::string, 4>& labels, bool withStrip, int startX, int y, Rect outPills[4]) {
		int curX = startX;
		constexpr int pillGap = 6;
		for (int i = 0; i < 4; ++i)
		{
			const int stripExtra = (withStrip && i > 0) ? 8 : 0;
			const int textW = pillFont ? pillFont->StringWidth(labels[static_cast<size_t>(i)]) : 38;
			const int w = std::clamp(textW + 22 + stripExtra, 46, 94);
			outPills[i] = Rect(curX, y, w, 24);
			curX += w + pillGap;
		}
	};

	const std::array<std::string, 4> qLabels = {
		mApp->GetString("ALMANAC_HEX_FILTER_ALL", "All"),
		QualityDisplayName(RelayPerkQuality::Silver),
		QualityDisplayName(RelayPerkQuality::Gold),
		QualityDisplayName(RelayPerkQuality::Prismatic),
	};
	const std::array<std::string, 4> sLabels = {
		mApp->GetString("ALMANAC_HEX_FILTER_ALL", "All"),
		mApp->GetString("ALMANAC_HEX_SCOPE_GENERAL", "General"),
		mApp->GetString("ALMANAC_HEX_SCOPE_FAMILY", "Family"),
		mApp->GetString("ALMANAC_HEX_SCOPE_EXCLUSIVE", "Exclusive"),
	};

	l.gridColumns = 3;
	l.cardGapX = 6;
	l.cardGapY = 6;

	if (mTab == Tab::PlayerHex && mPlantFilterSeed.has_value())
	{
		l.showInfoBanner = true;
		l.infoBanner = Rect(innerX, 126, innerW, 28);
		l.clearFilterBtn = Rect(innerX + innerW - 76, 129, 72, 22);
		l.cardHeight = 52;
		// Strict 6 integer rows: 6*52 + 5*6 = 342px (y = 162..504)
		l.gridRect = Rect(innerX, 162, innerW, 6 * l.cardHeight + 5 * l.cardGapY);
	}
	else if (mTab == Tab::PlayerHex)
	{
		l.showQualityRow = true;
		l.showScopeRow = true;
		l.filterRow1Label = Rect(innerX, 124, 48, 24);
		l.filterRow2Label = Rect(innerX, 152, 48, 24);
		layoutCompactPills(qLabels, true, innerX + 50, 124, l.filterRow1Pills);
		layoutCompactPills(sLabels, false, innerX + 50, 152, l.filterRow2Pills);
		l.cardHeight = 52;
		// Strict 6 integer rows: 6*52 + 5*6 = 342px (y = 182..524)
		l.gridRect = Rect(innerX, 182, innerW, 6 * l.cardHeight + 5 * l.cardGapY);
	}
	else if (mTab == Tab::EnemyHex)
	{
		l.showQualityRow = true;
		l.filterRow1Label = Rect(innerX, 126, 48, 24);
		layoutCompactPills(qLabels, true, innerX + 50, 126, l.filterRow1Pills);
		l.cardHeight = 54;
		// Strict 6 integer rows: 6*54 + 5*6 = 354px (y = 158..512)
		l.gridRect = Rect(innerX, 158, innerW, 6 * l.cardHeight + 5 * l.cardGapY);
	}
	else // StageVariant
	{
		l.showInfoBanner = true;
		l.infoBanner = Rect(innerX, 128, innerW, 56);
		l.cardHeight = 56;
		l.cardGapY = 8;
		// Compact 3x4 grid (never stretched into hollow bricks): 4*56 + 3*8 = 248px (y = 198..446)
		l.gridRect = Rect(innerX, 198, innerW, 4 * l.cardHeight + 3 * l.cardGapY);
	}

	l.gridScrollTrack = Rect(l.gridRect.mX + l.gridRect.mWidth - kScrollTrackWidth, l.gridRect.mY,
		kScrollTrackWidth, l.gridRect.mHeight);
	l.countBarRect = Rect(innerX, 526, innerW, 18);

	// Right detail card: strictly separated dark wood header + curled parchment body
	l.detailOuterRect = Rect(466, 84, 316, 462);       // x=466..782, y=84..546
	l.detailWoodHeaderRect = Rect(474, 92, 300, 82);   // x=474..774, y=92..174
	l.detailParchmentRect = Rect(474, 176, 300, 362);  // x=474..774, y=176..538
	l.detailViewportRect = Rect(490, 188, 268, 338);   // 16px left/right, 12px top/bottom padding
	l.detailScrollTrack = Rect(490 + 268 - kScrollTrackWidth, 188, kScrollTrackWidth, 338);
	return l;
}

std::optional<SeedType> AlmanacHexPage::SelectedExclusivePlant() const
{
	if (mSelectedIndex < 0 || mSelectedIndex >= static_cast<int>(mEntries.size()))
		return std::nullopt;
	const auto& entry = mEntries[static_cast<size_t>(mSelectedIndex)];
	if (entry.tab == Tab::PlayerHex && entry.perk && entry.perk->plants.size() == 1)
	{
		const SeedType seed = entry.perk->plants[0];
		if (IsSeedAvailableForDisplay(seed))
			return seed;
	}
	return std::nullopt;
}

std::string AlmanacHexPage::BuildPlantListText(const RelayPerkDefinition& perk) const
{
	std::vector<SeedType> seeds;
	if (!perk.plants.empty())
	{
		for (SeedType s : perk.plants)
			if (IsSeedAvailableForDisplay(s))
				seeds.push_back(s);
	}
	else if (perk.family != PlantFamily::None)
	{
		for (int i = 0; i < SEED_IMITATER; ++i)
		{
			const auto s = static_cast<SeedType>(i);
			if (GetPlantFamily(s) == perk.family)
				seeds.push_back(s);
		}
		for (const auto& unit : ExtensionPlants::Units)
		{
			if (unit.Available() && ExtensionPlants::Available(unit.seed) && GetPlantFamily(unit.seed) == perk.family)
				seeds.push_back(unit.seed);
		}
	}
	else
	{
		return mApp->GetString("ALMANAC_HEX_APPLIES_ALL", "All Plants");
	}

	std::string out;
	for (size_t i = 0; i < seeds.size(); ++i)
	{
		if (i > 0)
			out += " / ";
		out += DisplayPlantName(seeds[i]);
	}
	return out;
}

void AlmanacHexPage::RebuildEntries(bool resetSelection)
{
	mEntries.clear();

	if (mTab == Tab::PlayerHex)
	{
		const auto defs = GetRelayPerkDefinitions();
		const PlantFamily filterPlantFamily = mPlantFilterSeed ? GetPlantFamily(*mPlantFilterSeed) : PlantFamily::None;

		for (size_t i = 0; i < defs.size(); ++i)
		{
			const auto& perk = defs[i];
			if (!perk.Enabled())
				continue;

			const bool isMulti = perk.IsCommon();
			const RelayPerkQuality q = perk.OfferQuality();
			const bool isExclusive = !perk.plants.empty();
			const bool isFamily = perk.family != PlantFamily::None;

			if (mPlantFilterSeed)
			{
				const bool matchExclusive = isExclusive && std::ranges::find(perk.plants, *mPlantFilterSeed) != perk.plants.end();
				const bool matchFamily = isFamily && perk.family == filterPlantFamily;
				if (!matchExclusive && !matchFamily)
					continue;
			}
			else
			{
				if (mQualityFilter != QualityFilter::All)
				{
					const auto targetQ = static_cast<RelayPerkQuality>(static_cast<int>(mQualityFilter));
					if (!perk.SupportsQuality(targetQ))
						continue;
				}
				if (mScopeFilter == ScopeFilter::General && (isExclusive || isFamily))
					continue;
				if (mScopeFilter == ScopeFilter::Family && !isFamily)
					continue;
				if (mScopeFilter == ScopeFilter::Exclusive && !isExclusive)
					continue;
			}

			Entry e{};
			e.tab = Tab::PlayerHex;
			e.perk = &perk;
			e.sortOrder = static_cast<int>(i);
			e.isMultiQuality = isMulti;
			e.quality = isMulti ? RelayPerkQuality::Gold : q;
			e.fullTitle = mApp->GetString(perk.nameKey, perk.name);
			e.cardTitle = isFamily ? StripFamilyPrefixForCard(e.fullTitle) : e.fullTitle;
			if (isMulti)
			{
				e.subtitle = mApp->GetString("ALMANAC_HEX_SUB_MULTI", "General · Multi");
			}
			else if (isExclusive)
			{
				const std::string plantName = DisplayPlantName(perk.plants[0]);
				e.subtitle = std::vformat(mApp->GetString("ALMANAC_HEX_SUB_EXCLUSIVE", "Exclusive · {}"),
					std::make_format_args(plantName));
			}
			else if (isFamily)
			{
				const std::string fam = FamilyName(mApp, perk.family);
				e.subtitle = std::vformat(mApp->GetString("ALMANAC_HEX_SUB_FAMILY", "Family · {}"),
					std::make_format_args(fam));
			}
			else
			{
				e.subtitle = mApp->GetString("ALMANAC_HEX_SUB_GENERAL", "General");
			}
			mEntries.push_back(std::move(e));
		}

		std::ranges::stable_sort(mEntries, [](const Entry& a, const Entry& b) {
			const int ra = QualitySortRank(a.isMultiQuality, a.quality);
			const int rb = QualitySortRank(b.isMultiQuality, b.quality);
			if (ra != rb) return ra < rb;
			return a.sortOrder < b.sortOrder;
		});
	}
	else if (mTab == Tab::EnemyHex)
	{
		for (size_t i = 0; i < EnemyHexDefinitions.size(); ++i)
		{
			const auto& def = EnemyHexDefinitions[i];
			if (def.retired)
				continue;
			const RelayPerkQuality q = EnemyHexQuality(def.tier);
			if (mQualityFilter != QualityFilter::All)
			{
				const auto targetQ = static_cast<RelayPerkQuality>(static_cast<int>(mQualityFilter));
				if (q != targetQ)
					continue;
			}

			Entry e{};
			e.tab = Tab::EnemyHex;
			e.enemyHexIndex = static_cast<int>(i);
			e.sortOrder = static_cast<int>(i);
			e.isMultiQuality = false;
			e.quality = q;
			e.fullTitle = mApp->GetString(def.nameKey, def.name);
			e.cardTitle = e.fullTitle;
			e.subtitle = QualityDisplayName(q);
			mEntries.push_back(std::move(e));
		}

		std::ranges::stable_sort(mEntries, [](const Entry& a, const Entry& b) {
			const int ra = QualitySortRank(false, a.quality);
			const int rb = QualitySortRank(false, b.quality);
			if (ra != rb) return ra < rb;
			return a.sortOrder < b.sortOrder;
		});
	}
	else // StageVariant
	{
		for (size_t i = 0; i < kStageVariants.size(); ++i)
		{
			const auto& v = kStageVariants[i];
			Entry e{};
			e.tab = Tab::StageVariant;
			e.variantIndex = static_cast<int>(i);
			e.sortOrder = static_cast<int>(i);
			e.fullTitle = mApp->GetString(v.nameKey, v.nameFallback);
			e.cardTitle = e.fullTitle;
			e.subtitle = VariantCategoryName(mApp, v.category);
			mEntries.push_back(std::move(e));
		}
	}

	const Layout layout = ComputeLayout();
	const int rows = (static_cast<int>(mEntries.size()) + layout.gridColumns - 1) / layout.gridColumns;
	mGridTotalHeight = rows > 0 ? (rows * layout.cardHeight + (rows - 1) * layout.cardGapY) : 0;
	mGridNeedsScrollbar = mGridTotalHeight > layout.gridRect.mHeight;

	if (resetSelection)
	{
		mSelectedIndex = mEntries.empty() ? -1 : 0;
		mGridScrollY = 0.0f;
	}
	else
	{
		if (mEntries.empty())
			mSelectedIndex = -1;
		else
			mSelectedIndex = std::clamp(mSelectedIndex, 0, static_cast<int>(mEntries.size()) - 1);
	}
	ClampGridScroll();
	RebuildDetailLayout();
}

void AlmanacHexPage::RebuildDetailLayout()
{
	mDetailLines.clear();
	mDetailBoxes.clear();
	mDetailScrollY = 0.0f;
	mDetailTotalHeight = 0;
	mDetailNeedsScrollbar = false;

	if (mSelectedIndex < 0 || mSelectedIndex >= static_cast<int>(mEntries.size()))
		return;

	struct SectionBlock
	{
		std::string header;
		bool boxed = false;
		struct Item
		{
			std::string text;
			bool highlight = false;
			bool emphasizeValue = false;
		};
		std::vector<Item> items;
	};
	std::vector<SectionBlock> blocks;

	auto addBlock = [&](std::string header, bool boxed) -> SectionBlock& {
		blocks.push_back({std::move(header), boxed, {}});
		return blocks.back();
	};

	const auto& entry = mEntries[static_cast<size_t>(mSelectedIndex)];

	if (entry.tab == Tab::PlayerHex && entry.perk)
	{
		const auto& perk = *entry.perk;
		auto& eff = addBlock(mApp->GetString("ALMANAC_HEX_SEC_EFFECT", "Effect"), false);

		if (entry.isMultiQuality)
		{
			constexpr std::array<RelayPerkQuality, 3> tiers = {
				RelayPerkQuality::Silver, RelayPerkQuality::Gold, RelayPerkQuality::Prismatic
			};
			for (RelayPerkQuality t : tiers)
			{
				if (!perk.SupportsQuality(t))
					continue;
				const bool hl = (mQualityFilter != QualityFilter::All &&
					static_cast<int>(mQualityFilter) == static_cast<int>(t));
				const std::string qName = QualityDisplayName(t);
				const std::string desc = RelayPerkDescription(mApp, perk, t);
				std::string line = std::format("[{}] {}", qName, desc);
				if (hl)
					line += " " + mApp->GetString("ALMANAC_HEX_CURRENT_FILTER_TAG", "(Filtered)");
				eff.items.push_back({std::move(line), hl, false});
			}
		}
		else
		{
			eff.items.push_back({RelayPerkAlmanacDescription(mApp, perk, perk.OfferQuality()), false, false});
		}

		// Live parameters block (weight hidden, rich live ActiveGameConfig stats included)
		auto& params = addBlock(mApp->GetString("ALMANAC_HEX_SEC_PARAMS", "Live Parameters"), true);
		if (ScoreModeRules::IsScoreExclusiveHex(perk.id))
		{
			params.items.push_back({
				mApp->GetString("ALMANAC_HEX_SCORE_ONLY", "Score Mode Exclusive (Offered in P1–P3)"),
				true, true,
			});
		}
		const int maxLv = perk.MaxLevel();
		const std::string maxLvStr = maxLv == 0
			? mApp->GetString("ALMANAC_HEX_STACK_UNLIMITED", "Unlimited")
			: std::to_string(maxLv);
		params.items.push_back({
			std::vformat(mApp->GetString("ALMANAC_HEX_PARAM_MAX_STACKS", "Max Stacks: {}"), std::make_format_args(maxLvStr)),
			false, true
		});

		std::vector<std::string> liveStats;
		AppendPerkLiveParameters(mApp, perk, liveStats);
		for (auto& s : liveStats)
			params.items.push_back({std::move(s), false, true});

		if (!perk.starRequirements.empty())
		{
			std::string req;
			for (size_t i = 0; i < perk.starRequirements.size(); ++i)
			{
				if (i > 0) req += ", ";
				const std::string pName = DisplayPlantName(perk.starRequirements[i].plant);
				const int stars = perk.starRequirements[i].stars;
				req += std::vformat(mApp->GetString("ALMANAC_HEX_STAR_REQ_ITEM", "{} {}-star"),
					std::make_format_args(pName, stars));
			}
			params.items.push_back({
				std::vformat(mApp->GetString("ALMANAC_HEX_PARAM_STAR_REQ", "Requires: {}"), std::make_format_args(req)),
				false, true
			});
		}

		auto& plants = addBlock(mApp->GetString("ALMANAC_HEX_SEC_PLANTS", "Applicable Plants"), true);
		plants.items.push_back({BuildPlantListText(perk), false, false});
	}
	else if (entry.tab == Tab::EnemyHex && entry.enemyHexIndex >= 0 &&
		entry.enemyHexIndex < static_cast<int>(EnemyHexDefinitions.size()))
	{
		const auto& def = EnemyHexDefinitions[static_cast<size_t>(entry.enemyHexIndex)];
		auto& eff = addBlock(mApp->GetString("ALMANAC_HEX_SEC_EFFECT", "Effect"), false);
		eff.items.push_back({mApp->GetString(def.descriptionKey, def.description), false, false});

		auto& trig = addBlock(mApp->GetString("ALMANAC_HEX_SEC_TRIGGER_STAGES", "Difficulty Trigger Stages"), true);
		trig.items.push_back({mApp->GetString("ALMANAC_HEX_ENEMY_TRIGGER_FAST", "Fast: Stage 3 / 5"), false, true});
		trig.items.push_back({mApp->GetString("ALMANAC_HEX_ENEMY_TRIGGER_NORMAL", "Normal: Stage 3 / 5 / 7"), false, true});
		trig.items.push_back({mApp->GetString("ALMANAC_HEX_ENEMY_TRIGGER_HARD", "Hard: Stage 3 / 6 / 9"), false, true});
		trig.items.push_back({mApp->GetString("ALMANAC_HEX_ENEMY_TRIGGER_EXTREME", "Extreme: Stage 3 / 5 / 8 / 10 / 12"), false, true});

		if (def.id == "jack_death_box")
		{
			auto& params = addBlock(mApp->GetString("ALMANAC_HEX_SEC_PARAMS", "Live Parameters"), true);
			params.items.push_back({
				FormatEnemyJackParams(mApp),
				false, true
			});
		}
		else if (def.id == "gargantuar_ally_throw")
		{
			auto& params = addBlock(mApp->GetString("ALMANAC_HEX_SEC_PARAMS", "Live Parameters"), true);
			const int hpPct = static_cast<int>(std::lround(
				ActiveGameConfig::Number("enemy_hexes.gargantuar_ally_throw.health_threshold", 0.7, 0.1, 1.0) * 100.0));
			const double cd = ActiveGameConfig::Number("enemy_hexes.gargantuar_ally_throw.red_eye_cooldown_sec", 3.5, 0.5, 30.0);
			params.items.push_back({
				std::vformat(mApp->GetString("ALMANAC_HEX_ENEMY_GARG_PARAMS", "Throw HP Threshold: {}%  |  Giga Cooldown: {:.2g}s"),
					std::make_format_args(hpPct, cd)),
				false, true
			});
		}
	}
	else if (entry.tab == Tab::StageVariant && entry.variantIndex >= 0 &&
		entry.variantIndex < static_cast<int>(kStageVariants.size()))
	{
		const auto& v = kStageVariants[static_cast<size_t>(entry.variantIndex)];
		const std::string prefix = std::string("stage_mutators.") + v.id + ".";

		auto& rule = addBlock(mApp->GetString("ALMANAC_HEX_SEC_RULE", "Variant Rule"), false);
		rule.items.push_back({mApp->GetString(v.ruleKey, v.ruleFallback), false, false});

		auto& spawn = addBlock(mApp->GetString("ALMANAC_HEX_SEC_SPAWN_RULES", "Trigger & Limits"), true);
		const int minStage = ActiveGameConfig::Int(prefix + "minStage", v.defaultMinStage, 1, 100);
		const int maxStage = ActiveGameConfig::Int(prefix + "maxStage", v.defaultMaxStage, 1, 100);
		const int maxPerRun = (std::string_view(v.id) == "lightning_night")
			? ActiveGameConfig::Int(prefix + "maxPerRun", 1, 0, 10) : 1;

		if (maxStage < 100)
			spawn.items.push_back({
				std::vformat(mApp->GetString("ALMANAC_HEX_VAR_STAGE_RANGE", "Stage Range: {} - {}  |  Per-Run Cap: {}"),
					std::make_format_args(minStage, maxStage, maxPerRun)),
				false, true
			});
		else
			spawn.items.push_back({
				std::vformat(mApp->GetString("ALMANAC_HEX_VAR_MIN_STAGE", "Min Stage: {}  |  Per-Run Cap: {}"),
					std::make_format_args(minStage, maxPerRun)),
				false, true
			});

		std::string mapRule = mApp->GetString("ALMANAC_HEX_VAR_MAP_ALL", "All Maps (Excludes Final Stage)");
		if (std::string_view(v.id) == "lightning_night")
			mapRule = mApp->GetString("ALMANAC_HEX_VAR_MAP_NO_FOG", "Excludes Fog");
		else if (std::string_view(v.id) == "snow_skating")
		{
			const bool allowFog = ActiveGameConfig::Flag(prefix + "allowFog", false);
			mapRule = allowFog
				? mApp->GetString("ALMANAC_HEX_VAR_MAP_NO_ROOF", "Excludes Roof")
				: mApp->GetString("ALMANAC_HEX_VAR_MAP_NO_FOG_ROOF", "Excludes Fog & Roof");
		}
		else if (std::string_view(v.id) == "waterway_tracks")
			mapRule = mApp->GetString("ALMANAC_HEX_VAR_MAP_DAY_ONLY", "Day Lawn Only");
		spawn.items.push_back({
			std::vformat(mApp->GetString("ALMANAC_HEX_VAR_MAPS", "Map Rule: {}"), std::make_format_args(mapRule)),
			false, true
		});

		auto& params = addBlock(mApp->GetString("ALMANAC_HEX_SEC_PARAMS", "Live Parameters"), true);
		const std::string_view vid(v.id);
		if (vid == "giant_toss_arena")
		{
			const int sun = ActiveGameConfig::Int(prefix + "startingSun", 1000, 0, 1000);
			const int warmup = ActiveGameConfig::Int(prefix + "warmupWaves", 2, 1, 5);
			const int escorts = ActiveGameConfig::Int(prefix + "escortsPerGiant", 2, 1, 2);
			const int impSpd = ActiveGameConfig::Int(prefix + "impSpeedBonusPercent", 25, 0, 100);
			const int hpPct = static_cast<int>(std::lround(ActiveGameConfig::Number(prefix + "healthThreshold", 0.7, 0.1, 1.0) * 100.0));
			params.items.push_back({std::vformat(mApp->GetString("ALMANAC_HEX_VAR_GIANT_P1", "Starting Sun: {}  |  Warmup Waves: {}"), std::make_format_args(sun, warmup)), false, true});
			params.items.push_back({std::vformat(mApp->GetString("ALMANAC_HEX_VAR_GIANT_P2", "Escorts/Giant: {}  |  Imp Speed +{}%"), std::make_format_args(escorts, impSpd)), false, true});
			params.items.push_back({std::vformat(mApp->GetString("ALMANAC_HEX_VAR_GIANT_P3", "Throw HP Threshold: {}%"), std::make_format_args(hpPct)), false, true});
		}
		else if (vid == "full_pool")
		{
			const int pads = ActiveGameConfig::Int(prefix + "startingLilypads", 15, 0, 18);
			const int rate = ActiveGameConfig::Int(prefix + "aquaticRatePercent", 25, 0, 100);
			const int cd = ActiveGameConfig::Int(prefix + "aquaticCooldownReducePercent", 30, 0, 99);
			const int jumps = ActiveGameConfig::Int(prefix + "shockExtraJumps", 1, 0, 6);
			const int driftMin = ActiveGameConfig::Int(prefix + "driftMinSeconds", 35, 1, 600);
			const int driftMax = ActiveGameConfig::Int(prefix + "driftMaxSeconds", 45, driftMin, 600);
			params.items.push_back({std::vformat(mApp->GetString("ALMANAC_HEX_VAR_POOL_P1", "Starting Lily Pads: {}  |  Shock Extra Jumps: +{}"), std::make_format_args(pads, jumps)), false, true});
			params.items.push_back({std::vformat(mApp->GetString("ALMANAC_HEX_VAR_POOL_P2", "Aquatic Speed +{}%  |  Aquatic Cooldown -{}%"), std::make_format_args(rate, cd)), false, true});
			params.items.push_back({std::vformat(mApp->GetString("ALMANAC_HEX_VAR_POOL_P3", "Driftwood Interval: {}-{}s"), std::make_format_args(driftMin, driftMax)), false, true});
		}
		else if (vid == "snow_skating")
		{
			const int dur = ActiveGameConfig::Int(prefix + "durationSeconds", 5, 1, 60);
			const int cols = ActiveGameConfig::Int(prefix + "slideColumns", 3, 1, 9);
			const int ice = ActiveGameConfig::Int(prefix + "zombieIceBuildupPercent", 20, 0, 100);
			const int dmg = ActiveGameConfig::Int(prefix + "unsupportedIceDamagePercent", 18, 1, 100);
			const int slow = ActiveGameConfig::Int(prefix + "moveSlowPercent", 15, 0, 100);
			const int iceSpd = ActiveGameConfig::Int(prefix + "iceMoveBonusPercent", 35, 0, 300);
			params.items.push_back({std::vformat(mApp->GetString("ALMANAC_HEX_VAR_SNOW_P1", "Blizzard Duration: {}s  |  Slide Columns: {}"), std::make_format_args(dur, cols)), false, true});
			params.items.push_back({std::vformat(mApp->GetString("ALMANAC_HEX_VAR_SNOW_P2", "Zombie Ice Buildup: {}%  |  Cold Damage: {}%"), std::make_format_args(ice, dmg)), false, true});
			params.items.push_back({std::vformat(mApp->GetString("ALMANAC_HEX_VAR_SNOW_P3", "Snow Slow: -{}%  |  Ice Speed Bonus: +{}%"), std::make_format_args(slow, iceSpd)), false, true});
		}
		else if (vid == "lightning_night")
		{
			const double minS = ActiveGameConfig::Int(prefix + "minIntervalMs", 8000, 1000, 60000) / 1000.0;
			const double maxS = ActiveGameConfig::Int(prefix + "maxIntervalMs", 12000, 1000, 60000) / 1000.0;
			const double flashS = ActiveGameConfig::Int(prefix + "flashMs", 3000, 200, 20000) / 1000.0;
			const bool rew = ActiveGameConfig::Flag(prefix + "rewardEnabled", true);
			const int rewTier = ActiveGameConfig::Int(prefix + "rewardTier", 3, 1, 3);
			params.items.push_back({std::vformat(mApp->GetString("ALMANAC_HEX_VAR_LIGHTNING_P1", "Interval: {:.2g}-{:.2g}s  |  Flash: {:.2g}s"), std::make_format_args(minS, maxS, flashS)), false, true});
			if (rew)
			{
				const std::string qName = QualityDisplayName(static_cast<RelayPerkQuality>(rewTier));
				params.items.push_back({std::vformat(mApp->GetString("ALMANAC_HEX_VAR_LIGHTNING_P2", "Clear Reward: {} Hex"), std::make_format_args(qName)), false, true});
			}
		}
		else if (vid == "column_like_you_see_em")
		{
			const int sun = ActiveGameConfig::Int("openingSun.base", 50, 0, 1000) +
				ActiveGameConfig::Int(prefix + "startingSunBonus", 800, 0, 5000);
			const int waves = ActiveGameConfig::Int(prefix + "waveCount", 20, 10, 30);
			params.items.push_back({std::vformat(mApp->GetString("ALMANAC_HEX_VAR_COLUMN_P1", "Starting Sun: {}  |  Total Waves: {}"), std::make_format_args(sun, waves)), false, true});
		}
		else if (vid == "blind_box")
		{
			const int shellHp = ActiveGameConfig::Int("blind_box.shell_health", 500, 1, 100000);
			const int eggPct = ActiveGameConfig::Int("blind_box.sunEggChancePercent", 4, 0, 100);
			params.items.push_back({std::vformat(mApp->GetString("ALMANAC_HEX_VAR_BLINDBOX_P1", "Shell HP: {}  |  Sun Egg Chance: {}%"), std::make_format_args(shellHp, eggPct)), false, true});
		}
		else if (vid == "portal")
		{
			params.items.push_back({mApp->GetString("ALMANAC_HEX_VAR_PORTAL_P1", "Portal Pairs: 2 pairs of linked gates"), false, true});
			params.items.push_back({mApp->GetString("ALMANAC_HEX_VAR_PORTAL_P2", "Affects: Zombies, projectiles & lawn mowers"), false, true});
		}
		else if (vid == "protect-sunflower")
		{
			params.items.push_back({mApp->GetString("ALMANAC_HEX_VAR_PROTECT_P1", "Bonus Reward: 1 Prismatic Hex on full survival"), false, true});
		}
		else if (vid == "acid_rain")
		{
			params.items.push_back({mApp->GetString("ALMANAC_HEX_VAR_ACID_P1", "Shelter: Umbrella Leaf protects a 3x3 area"), false, true});
			params.items.push_back({mApp->GetString("ALMANAC_HEX_VAR_ACID_P2", "Effect: Corrodes exposed plants and zombies"), false, true});
		}
		else if (vid == "random_projectiles")
		{
			params.items.push_back({mApp->GetString("ALMANAC_HEX_VAR_RANDPROJ_P1", "Zombie Buff: Movement & bite speed +50%"), false, true});
		}
		else if (vid == "vase_drop")
		{
			params.items.push_back({mApp->GetString("ALMANAC_HEX_VAR_VASE_P1", "Drops: Seed packets, sun, or surprise zombies"), false, true});
		}
		else if (vid == "waterway_tracks")
		{
			params.items.push_back({mApp->GetString("ALMANAC_HEX_VAR_TRACKS_P1", "Platform: 1 movable track in column 5  |  Slot 4: Locked Lily Pad"), false, true});
			params.items.push_back({mApp->GetString("ALMANAC_HEX_VAR_TRACKS_P2", "In Transit: Attacks and sun production pause"), false, true});
		}
	}

	const Layout layout = ComputeLayout();
	_Font* bodyFont = FONT_BRIANNETOD12;
	_Font* secFont = FONT_DWARVENTODCRAFT15;
	const int bodyLineH = std::max(19, bodyFont->GetLineSpacing() + 5);
	const int secLineH = std::max(21, secFont->GetLineSpacing() + 4);

	auto wrapAll = [&](int maxWidth, std::vector<DetailLine>& outLines, std::vector<DetailBox>& outBoxes) -> int {
		outLines.clear();
		outBoxes.clear();
		int curY = 2;

		for (const auto& block : blocks)
		{
			if (!outLines.empty())
				curY += 10;

			outLines.push_back({block.header, 2, curY, secLineH, true, false, false, false});
			curY += secLineH + 4;

			const int boxTop = curY;
			if (block.boxed)
				curY += 8;

			const int padX = block.boxed ? 9 : 2;
			const int wrapW = std::max(36, maxWidth - padX * 2);

			for (const auto& item : block.items)
			{
				size_t start = 0;
				while (start < item.text.size())
				{
					size_t offset = start;
					size_t lastBreakEnd = 0;
					size_t lastBreakNext = 0;
					int curW = 0;
					char32_t prevCh = 0;
					while (offset < item.text.size())
					{
						const size_t charStart = offset;
						char32_t ch = 0;
						if (!UTF8DecodeNext(item.text, offset, ch))
							break;
						if (ch == U'\n')
						{
							lastBreakEnd = charStart;
							lastBreakNext = offset;
							offset = charStart;
							break;
						}
						const int adv = prevCh ? bodyFont->CharWidthKern(ch, prevCh) : bodyFont->CharWidth(ch);
						if (curW + adv > wrapW && charStart > start)
						{
							offset = (lastBreakEnd > start) ? lastBreakEnd : charStart;
							break;
						}
						curW += adv;
						prevCh = ch;
						if (ch == U' ' || ch == U'\t')
						{
							lastBreakEnd = charStart;
							lastBreakNext = offset;
						}
						else if (IsCjkOrWideBreakChar(ch) || ch == U'/' || ch == U'-')
						{
							lastBreakEnd = offset;
							lastBreakNext = offset;
						}
					}
					size_t nextStart = offset;
					if (lastBreakEnd > start && offset == lastBreakEnd && lastBreakNext > lastBreakEnd)
						nextStart = lastBreakNext;
					while (nextStart < item.text.size() && (item.text[nextStart] == ' ' || item.text[nextStart] == '\t'))
						++nextStart;

					outLines.push_back({item.text.substr(start, offset - start), padX, curY, bodyLineH, false, item.highlight, block.boxed, item.emphasizeValue});
					curY += bodyLineH;
					start = nextStart;
				}
				curY += 3;
			}

			if (block.boxed)
			{
				curY += 5;
				outBoxes.push_back({boxTop, curY - boxTop});
			}
		}
		return curY + 4;
	};

	const int baseW = std::max(40, layout.detailViewportRect.mWidth);
	std::vector<DetailLine> wrapped;
	std::vector<DetailBox> boxes;
	int totalH = wrapAll(baseW, wrapped, boxes);
	mDetailNeedsScrollbar = totalH > layout.detailViewportRect.mHeight;
	if (mDetailNeedsScrollbar)
		totalH = wrapAll(std::max(40, baseW - kScrollTrackWidth - 6), wrapped, boxes);

	mDetailLines = std::move(wrapped);
	mDetailBoxes = std::move(boxes);
	mDetailTotalHeight = totalH;
	ClampDetailScroll();
}

float AlmanacHexPage::MaxGridScroll() const
{
	return std::max(0.0f, static_cast<float>(mGridTotalHeight - ComputeLayout().gridRect.mHeight));
}

float AlmanacHexPage::MaxDetailScroll() const
{
	return std::max(0.0f, static_cast<float>(mDetailTotalHeight - ComputeLayout().detailViewportRect.mHeight));
}

void AlmanacHexPage::ClampGridScroll()
{
	mGridScrollY = std::clamp(mGridScrollY, 0.0f, MaxGridScroll());
}

void AlmanacHexPage::ClampDetailScroll()
{
	mDetailScrollY = std::clamp(mDetailScrollY, 0.0f, MaxDetailScroll());
}

Rect AlmanacHexPage::GridCardRect(const Layout& layout, int index) const
{
	const int scrollReserve = mGridNeedsScrollbar ? (kScrollTrackWidth + 6) : 0;
	const int usableW = layout.gridRect.mWidth - scrollReserve;
	const int cardW = (usableW - (layout.gridColumns - 1) * layout.cardGapX) / layout.gridColumns;
	const int col = index % layout.gridColumns;
	const int row = index / layout.gridColumns;
	const int x = layout.gridRect.mX + col * (cardW + layout.cardGapX);
	const int y = layout.gridRect.mY + row * (layout.cardHeight + layout.cardGapY) - static_cast<int>(std::lround(mGridScrollY));
	return Rect(x, y, cardW, layout.cardHeight);
}

Rect AlmanacHexPage::GridThumbRect(const Layout& layout) const
{
	const Rect& track = layout.gridScrollTrack;
	const float maxS = MaxGridScroll();
	if (maxS <= 0.0f) return track;
	const int viewH = layout.gridRect.mHeight;
	const int thumbH = std::clamp(track.mHeight * viewH / std::max(viewH + 1, mGridTotalHeight), kMinThumbHeight, track.mHeight);
	const int travel = std::max(0, track.mHeight - thumbH);
	const int y = track.mY + static_cast<int>(std::lround(travel * (mGridScrollY / maxS)));
	return Rect(track.mX, y, track.mWidth, thumbH);
}

Rect AlmanacHexPage::DetailThumbRect(const Layout& layout) const
{
	const Rect& track = layout.detailScrollTrack;
	const float maxS = MaxDetailScroll();
	if (maxS <= 0.0f) return track;
	const int viewH = layout.detailViewportRect.mHeight;
	const int thumbH = std::clamp(track.mHeight * viewH / std::max(viewH + 1, mDetailTotalHeight), kMinThumbHeight, track.mHeight);
	const int travel = std::max(0, track.mHeight - thumbH);
	const int y = track.mY + static_cast<int>(std::lround(travel * (mDetailScrollY / maxS)));
	return Rect(track.mX, y, track.mWidth, thumbH);
}

int AlmanacHexPage::HitTestGridCard(const Layout& layout, int x, int y) const
{
	if (!layout.gridRect.Contains(x, y))
		return -1;
	if (mGridNeedsScrollbar && x >= layout.gridScrollTrack.mX - 4)
		return -1;
	for (int i = 0; i < static_cast<int>(mEntries.size()); ++i)
	{
		if (GridCardRect(layout, i).Contains(x, y))
			return i;
	}
	return -1;
}

void AlmanacHexPage::Draw(Graphics* g, int theMouseX, int theMouseY)
{
	RefreshIfConfigChanged();
	const Layout layout = ComputeLayout();

	// 1. Original Almanac parchment backdrop & carved stone top plaque
	DrawVanillaAlmanacBackdrop(g);
	const std::string pageTitle = mApp->GetString("ALMANAC_HEX_PAGE_TITLE", "Suburban Almanac - Hexes");
	DrawCrispText(g, FONT_HOUSEOFTERROR20, pageTitle, BOARD_WIDTH / 2, 56, 520, Color(0xFC, 0xE7, 0x9C), 0, true, Color(0x2E, 0x1A, 0x08));

	_Font* mediumFont = FONT_DWARVENTODCRAFT15;
	_Font* bodyFont = FONT_BRIANNETOD12;
	_Font* cardTitleFont = FONT_DWARVENTODCRAFT18;

	// 2. Warm sandy-brown recessed left tray (#CFAF7A)
	const Rect& well = layout.leftWellRect;
	g->SetColor(Color(0xCF, 0xAF, 0x7A));
	g->FillRect(well);
	g->SetColor(Color(0x7B, 0x58, 0x32));
	g->DrawRect(well.mX, well.mY, well.mWidth - 1, well.mHeight - 1);
	// Inner top/left recess shadow + bottom/right highlight
	g->SetColor(Color(0x9E, 0x7A, 0x4B));
	g->FillRect(well.mX + 1, well.mY + 1, well.mWidth - 2, 1);
	g->FillRect(well.mX + 1, well.mY + 1, 1, well.mHeight - 2);
	g->SetColor(Color(0xEE, 0xD8, 0xAE));
	g->FillRect(well.mX + 1, well.mY + well.mHeight - 2, well.mWidth - 2, 1);
	g->FillRect(well.mX + well.mWidth - 2, well.mY + 1, 1, well.mHeight - 2);

	// 3. Three distinct tactile stone folder tabs (same FONT_DWARVENTODCRAFT15 for selected & unselected)
	const std::array<std::string, 3> tabLabels = {
		mApp->GetString("ALMANAC_HEX_TAB_PLAYER", "Player Hexes"),
		mApp->GetString("ALMANAC_HEX_TAB_ENEMY", "Enemy Hexes"),
		mApp->GetString("ALMANAC_HEX_TAB_VARIANT", "Stage Variants"),
	};
	for (int i = 0; i < 3; ++i)
	{
		const Rect& r = layout.tabs[i];
		const bool active = (static_cast<int>(mTab) == i);
		const bool hover = r.Contains(theMouseX, theMouseY);

		if (active)
		{
			BattleHud::DrawBeveledRect(g, r.mX, r.mY, r.mWidth, r.mHeight + 3, 2, Color(0xEA, 0xD0, 0x9E));
			g->SetColor(Color(0xFF, 0xF4, 0xD6));
			g->FillRect(r.mX + 2, r.mY + 1, r.mWidth - 4, 2);
			g->SetColor(Color(0x6E, 0x4A, 0x24));
			g->FillRect(r.mX + 2, r.mY, r.mWidth - 4, 1);
			g->FillRect(r.mX, r.mY + 2, 1, r.mHeight);
			g->FillRect(r.mX + r.mWidth - 1, r.mY + 2, 1, r.mHeight);
			// Seamless merge into warm sandy tray below
			g->SetColor(Color(0xCF, 0xAF, 0x7A));
			g->FillRect(r.mX + 1, well.mY, r.mWidth - 2, 3);
			DrawCrispText(g, mediumFont, tabLabels[static_cast<size_t>(i)],
				r.mX + r.mWidth / 2, r.mY + (r.mHeight + mediumFont->GetAscent()) / 2 - 2,
				r.mWidth - 10, Color(0x4A, 0x2A, 0x0E), 0, false);
		}
		else
		{
			BattleHud::DrawBeveledRect(g, r.mX, r.mY, r.mWidth, r.mHeight, 2,
				hover ? Color(0xA9, 0x9F, 0x92) : Color(0x9B, 0x91, 0x84));
			g->SetColor(Color(0xC4, 0xBC, 0xB0));
			g->FillRect(r.mX + 2, r.mY + 1, r.mWidth - 4, 2);
			g->SetColor(Color(0x6B, 0x62, 0x57));
			g->FillRect(r.mX + 1, r.mY + r.mHeight - 2, r.mWidth - 2, 2);
			BattleHud::DrawBeveledOutline(g, r.mX, r.mY, r.mWidth, r.mHeight, 2, Color(0x4E, 0x46, 0x3D));
			DrawCrispText(g, mediumFont, tabLabels[static_cast<size_t>(i)],
				r.mX + r.mWidth / 2, r.mY + (r.mHeight + mediumFont->GetAscent()) / 2 - 2,
				r.mWidth - 10, Color(0xF6, 0xEF, 0xE2), 0, true, Color(0x3A, 0x31, 0x28));
		}
	}

	// 4. Compact tactile filter capsules (left 4px vertical quality strip, no isolated squares)
	auto drawPill = [&](const Rect& r, const std::string& label, bool active, int qualityTier) {
		const bool hover = r.Contains(theMouseX, theMouseY);
		if (active)
		{
			BattleHud::DrawBeveledRect(g, r.mX, r.mY, r.mWidth, r.mHeight, 2, Color(0x6E, 0x44, 0x1E));
			g->SetColor(Color(0x9A, 0x68, 0x3B));
			g->FillRect(r.mX + 2, r.mY + 1, r.mWidth - 4, 1);
			BattleHud::DrawBeveledOutline(g, r.mX, r.mY, r.mWidth, r.mHeight, 2, Color(0x46, 0x28, 0x0E));
		}
		else
		{
			BattleHud::DrawBeveledRect(g, r.mX, r.mY, r.mWidth, r.mHeight, 2,
				hover ? Color(0xF0, 0xE6, 0xD2) : Color(0xE6, 0xDA, 0xC4));
			g->SetColor(Color(0xFA, 0xF4, 0xE6));
			g->FillRect(r.mX + 2, r.mY + 1, r.mWidth - 4, 1);
			g->SetColor(Color(0xB3, 0xA1, 0x84));
			g->FillRect(r.mX + 2, r.mY + r.mHeight - 2, r.mWidth - 4, 1);
			BattleHud::DrawBeveledOutline(g, r.mX, r.mY, r.mWidth, r.mHeight, 2, Color(0x87, 0x6E, 0x4E));
		}

		int textCenterX = r.mX + r.mWidth / 2;
		int textMaxW = r.mWidth - 10;
		if (qualityTier > 0)
		{
			const int sx = r.mX + 3;
			const int sy = r.mY + 3;
			const int sh = r.mHeight - 6;
			if (qualityTier == 1)
				DrawVerticalGradient(g, sx, sy, 4, sh, Color(0x8C, 0x97, 0xA8), Color(0xCF, 0xD8, 0xE3));
			else if (qualityTier == 2)
				DrawVerticalGradient(g, sx, sy, 4, sh, Color(0xD9, 0x82, 0x0B), Color(0xFF, 0xD4, 0x5C));
			else
				DrawPrismaticVerticalBar(g, sx, sy, 4, sh);
			textCenterX += 3;
			textMaxW -= 8;
		}
		DrawCrispText(g, bodyFont, label, textCenterX, r.mY + (r.mHeight + bodyFont->GetAscent()) / 2 - 1,
			textMaxW, active ? Color(0xFD, 0xE8, 0x9E) : Color(0x4A, 0x31, 0x1B), 0, false);
	};

	if (layout.showQualityRow)
	{
		DrawCrispText(g, bodyFont, mApp->GetString("ALMANAC_HEX_FILTER_QUALITY", "Tier") + ":",
			layout.filterRow1Label.mX + 2, layout.filterRow1Label.mY + 16, layout.filterRow1Label.mWidth - 2, Color(0x54, 0x34, 0x18), -1);
		const std::array<std::string, 4> qLabels = {
			mApp->GetString("ALMANAC_HEX_FILTER_ALL", "All"),
			QualityDisplayName(RelayPerkQuality::Silver),
			QualityDisplayName(RelayPerkQuality::Gold),
			QualityDisplayName(RelayPerkQuality::Prismatic),
		};
		for (int i = 0; i < 4; ++i)
			drawPill(layout.filterRow1Pills[i], qLabels[static_cast<size_t>(i)], static_cast<int>(mQualityFilter) == i, i);
	}

	if (layout.showScopeRow)
	{
		DrawCrispText(g, bodyFont, mApp->GetString("ALMANAC_HEX_FILTER_SCOPE", "Type") + ":",
			layout.filterRow2Label.mX + 2, layout.filterRow2Label.mY + 16, layout.filterRow2Label.mWidth - 2, Color(0x54, 0x34, 0x18), -1);
		const std::array<std::string, 4> sLabels = {
			mApp->GetString("ALMANAC_HEX_FILTER_ALL", "All"),
			mApp->GetString("ALMANAC_HEX_SCOPE_GENERAL", "General"),
			mApp->GetString("ALMANAC_HEX_SCOPE_FAMILY", "Family"),
			mApp->GetString("ALMANAC_HEX_SCOPE_EXCLUSIVE", "Exclusive"),
		};
		for (int i = 0; i < 4; ++i)
			drawPill(layout.filterRow2Pills[i], sLabels[static_cast<size_t>(i)], static_cast<int>(mScopeFilter) == i, 0);
	}

	if (layout.showInfoBanner)
	{
		const Rect& r = layout.infoBanner;
		BattleHud::DrawBeveledRect(g, r.mX, r.mY, r.mWidth, r.mHeight, 3, Color(0xE5, 0xCE, 0xA0));
		BattleHud::DrawBeveledOutline(g, r.mX, r.mY, r.mWidth, r.mHeight, 3, Color(0xA8, 0x86, 0x54));
		if (mTab == Tab::PlayerHex && mPlantFilterSeed)
		{
			const std::string pName = DisplayPlantName(*mPlantFilterSeed);
			const std::string bannerText = std::vformat(
				mApp->GetString("ALMANAC_HEX_PLANT_FILTER_BANNER", "Filtered by: {} (Exclusive + Family)"),
				std::make_format_args(pName));
			DrawCrispText(g, bodyFont, bannerText, r.mX + 8, r.mY + 18, r.mWidth - 92, Color(0x54, 0x34, 0x18), -1);
			drawPill(layout.clearFilterBtn, mApp->GetString("ALMANAC_HEX_SHOW_ALL", "Show All"), false, 0);
		}
		else if (mTab == Tab::StageVariant)
		{
			DrawCrispText(g, mediumFont, mApp->GetString("ALMANAC_HEX_VARIANT_GLOBAL_HEADER", "Global Variant Draw Rules"),
				r.mX + r.mWidth / 2, r.mY + 22, r.mWidth - 16, Color(0x7B, 0x3B, 0x10), 0);
			DrawCrispText(g, bodyFont, mApp->GetString("ALMANAC_HEX_VARIANT_GLOBAL_TIP",
				"Base 50% · +25% per miss (cap 100%) · Back-to-back 5% · Skips final stage"),
				r.mX + r.mWidth / 2, r.mY + 44, r.mWidth - 16, Color(0x4A, 0x31, 0x1B), 0);
		}
	}

	// 5. Left 3-column warm ivory stone plaques (strict integer rows, identical fonts for selected & unselected)
	g->PushState();
	g->ClipRect(layout.gridRect);
	if (mEntries.empty())
	{
		DrawCrispText(g, mediumFont, mApp->GetString("ALMANAC_HEX_EMPTY", "No matching entries."),
			layout.gridRect.mX + layout.gridRect.mWidth / 2, layout.gridRect.mY + layout.gridRect.mHeight / 2,
			layout.gridRect.mWidth - 20, Color(0x59, 0x3A, 0x1D), 0);
	}
	else
	{
		const int hoveredIdx = HitTestGridCard(layout, theMouseX, theMouseY);
		for (int i = 0; i < static_cast<int>(mEntries.size()); ++i)
		{
			const Rect card = GridCardRect(layout, i);
			if (card.mY + card.mHeight <= layout.gridRect.mY || card.mY >= layout.gridRect.mY + layout.gridRect.mHeight)
				continue;

			const auto& entry = mEntries[static_cast<size_t>(i)];
			const bool selected = (i == mSelectedIndex);
			const bool hovered = (i == hoveredIdx);

			if (selected)
			{
				BattleHud::DrawBeveledRect(g, card.mX, card.mY, card.mWidth, card.mHeight, 2, Color(0xFF, 0xF6, 0xDC));
				g->SetColor(Color(0xFF, 0xFF, 0xFF));
				g->FillRect(card.mX + 3, card.mY + 2, card.mWidth - 6, 1);
				// Outer 1px dark brown + inner 2px warm gold highlight frame
				BattleHud::DrawBeveledOutline(g, card.mX, card.mY, card.mWidth, card.mHeight, 2, Color(0x6E, 0x41, 0x08));
				g->SetColor(Color(0xD8, 0x8A, 0x14));
				g->DrawRect(card.mX + 1, card.mY + 1, card.mWidth - 3, card.mHeight - 3);
				g->DrawRect(card.mX + 2, card.mY + 2, card.mWidth - 5, card.mHeight - 5);
			}
			else
			{
				BattleHud::DrawBeveledRect(g, card.mX, card.mY, card.mWidth, card.mHeight, 2,
					hovered ? Color(0xF8, 0xF1, 0xE2) : Color(0xF0, 0xE6, 0xD2));
				g->SetColor(Color(0xFF, 0xFD, 0xF6));
				g->FillRect(card.mX + 2, card.mY + 1, card.mWidth - 4, 2);
				g->SetColor(Color(0xBA, 0xA7, 0x87));
				g->FillRect(card.mX + 2, card.mY + card.mHeight - 3, card.mWidth - 4, 2);
				BattleHud::DrawBeveledOutline(g, card.mX, card.mY, card.mWidth, card.mHeight, 2,
					hovered ? Color(0xA8, 0x7C, 0x44) : Color(0x7E, 0x64, 0x46));
			}

			// Left 6px quality / category bar (inset 3px from left & top/bottom)
			const int stripX = card.mX + 3;
			const int stripY = card.mY + 3;
			const int stripH = card.mHeight - 6;
			if (entry.tab == Tab::StageVariant)
			{
				const Color catC = VariantCategoryColor(kStageVariants[static_cast<size_t>(entry.variantIndex)].category);
				DrawVerticalGradient(g, stripX, stripY, 6, stripH, catC, LerpColor(catC, Color(255, 255, 255), 0.25f));
			}
			else
			{
				DrawQualityStrip(g, stripX, stripY, 6, stripH, entry.isMultiQuality, entry.quality, mQualityFilter, entry.perk);
			}

			// 7px breathing gap after color strip
			const int textX = stripX + 6 + 7;
			const int textMaxW = card.mWidth - (textX - card.mX) - 5;
			const int titleY = card.mY + card.mHeight / 2 - 2;
			const int subY = card.mY + card.mHeight / 2 + 16;

			DrawCrispText(g, mediumFont, entry.cardTitle, textX, titleY, textMaxW,
				selected ? Color(0x7C, 0x3A, 0x06) : Color(0x3B, 0x22, 0x0F), -1);
			DrawCrispText(g, bodyFont, entry.subtitle, textX, subY, textMaxW,
				selected ? Color(0x6A, 0x47, 0x23) : Color(0x77, 0x5D, 0x43), -1);
		}
	}
	g->PopState();

	if (mGridNeedsScrollbar && MaxGridScroll() > 0.0f)
		DrawWarmWoodScrollbar(g, layout.gridScrollTrack, GridThumbRect(layout), mDraggingGridThumb);

	// Count footer inside bottom-left of warm tray
	const size_t totalCount = mEntries.size();
	const std::string countText = std::vformat(mApp->GetString("ALMANAC_HEX_COUNT", "Total: {}"),
		std::make_format_args(totalCount));
	DrawCrispText(g, bodyFont, countText, layout.countBarRect.mX + 2, layout.countBarRect.mY + 13,
		layout.countBarRect.mWidth - 4, Color(0x59, 0x3A, 0x1D), -1);

	// 6. Right detail card: thick brown wood frame + strictly separated wood header & parchment body
	const Rect& outer = layout.detailOuterRect;
	BattleHud::DrawBeveledRect(g, outer.mX, outer.mY, outer.mWidth, outer.mHeight, 5, Color(0x6A, 0x3D, 0x1C));
	// Outer highlight (top/left) & shadow (bottom/right)
	g->SetColor(Color(0x91, 0x5B, 0x32));
	g->FillRect(outer.mX + 4, outer.mY + 1, outer.mWidth - 8, 2);
	g->FillRect(outer.mX + 1, outer.mY + 4, 2, outer.mHeight - 8);
	g->SetColor(Color(0x3D, 0x20, 0x0C));
	g->FillRect(outer.mX + 4, outer.mY + outer.mHeight - 3, outer.mWidth - 8, 2);
	g->FillRect(outer.mX + outer.mWidth - 3, outer.mY + 4, 2, outer.mHeight - 8);
	BattleHud::DrawBeveledOutline(g, outer.mX, outer.mY, outer.mWidth, outer.mHeight, 5, Color(0x4A, 0x28, 0x10));

	// Upper dark brown wood header (#542D12)
	const Rect& hdr = layout.detailWoodHeaderRect;
	g->SetColor(Color(0x54, 0x2D, 0x12));
	g->FillRect(hdr);
	g->SetColor(Color(0x38, 0x1C, 0x08));
	g->DrawRect(hdr.mX, hdr.mY, hdr.mWidth - 1, hdr.mHeight - 1);
	// Carved 2px divider strip between wood header and parchment body
	g->SetColor(Color(0x38, 0x1C, 0x08));
	g->FillRect(hdr.mX, hdr.mY + hdr.mHeight, hdr.mWidth, 1);
	g->SetColor(Color(0x85, 0x52, 0x2B));
	g->FillRect(hdr.mX, hdr.mY + hdr.mHeight + 1, hdr.mWidth, 1);

	// Lower parchment body (#F2DFB4) strictly below the wood header
	const Rect& parch = layout.detailParchmentRect;
	g->SetColor(Color(0xF2, 0xDF, 0xB4));
	g->FillRect(parch);
	g->SetColor(Color(0xB5, 0x91, 0x5B));
	g->DrawRect(parch.mX, parch.mY, parch.mWidth - 1, parch.mHeight - 1);
	// Subtle 4px top drop shadow from the wood header (never invades text viewport)
	for (int s = 0; s < 4; ++s)
	{
		g->SetColor(Color(0x4A, 0x28, 0x10, 48 - s * 11));
		g->FillRect(parch.mX + 1, parch.mY + 1 + s, parch.mWidth - 2, 1);
	}

	if (mSelectedIndex >= 0 && mSelectedIndex < static_cast<int>(mEntries.size()))
	{
		const auto& entry = mEntries[static_cast<size_t>(mSelectedIndex)];

		// Row 1 inside wood header: large card title (same DwarvenTodcraft18 family as Plant Almanac)
		DrawCrispText(g, cardTitleFont, entry.fullTitle, hdr.mX + hdr.mWidth / 2, hdr.mY + 34,
			hdr.mWidth - 16, Color(0xFC, 0xE7, 0x9C), 0, true, Color(0x26, 0x11, 0x04));

		// Row 2 inside wood header: high-contrast dark brown badge with quality-colored border
		std::string badgeText;
		const bool isPrismaticBadge = (entry.tab != Tab::StageVariant && !entry.isMultiQuality && entry.quality == RelayPerkQuality::Prismatic);
		const bool isMultiBadge = (entry.tab != Tab::StageVariant && entry.isMultiQuality);
		Color badgeBorder(0xB8, 0xC4, 0xD4);

		if (entry.tab == Tab::StageVariant)
		{
			badgeText = entry.subtitle;
			badgeBorder = VariantCategoryColor(kStageVariants[static_cast<size_t>(entry.variantIndex)].category);
		}
		else if (isMultiBadge)
		{
			if (!entry.perk || (entry.perk->SupportsQuality(RelayPerkQuality::Silver) &&
				entry.perk->SupportsQuality(RelayPerkQuality::Gold) &&
				entry.perk->SupportsQuality(RelayPerkQuality::Prismatic)))
			{
				badgeText = mApp->GetString("ALMANAC_HEX_BADGE_MULTI", "Silver / Gold / Prismatic");
			}
			else
			{
				constexpr std::array<RelayPerkQuality, 3> tiers = {
					RelayPerkQuality::Silver, RelayPerkQuality::Gold, RelayPerkQuality::Prismatic
				};
				for (RelayPerkQuality t : tiers)
				{
					if (!entry.perk->SupportsQuality(t))
						continue;
					if (!badgeText.empty())
						badgeText += " / ";
					badgeText += QualityDisplayName(t);
				}
			}
		}
		else
		{
			badgeText = QualityDisplayName(entry.quality);
			if (entry.tab == Tab::PlayerHex && !entry.subtitle.empty())
				badgeText += " · " + entry.subtitle;
			badgeBorder = QualityBorderColor(entry.quality);
		}

		const int badgeW = std::clamp(bodyFont->StringWidth(badgeText) + 26, 84, hdr.mWidth - 20);
		const int badgeX = hdr.mX + (hdr.mWidth - badgeW) / 2;
		const int badgeY = hdr.mY + 48;
		const Rect badgeRect(badgeX, badgeY, badgeW, 24);

		g->SetColor(Color(0x2E, 0x17, 0x08));
		g->FillRect(badgeRect);
		if (isPrismaticBadge || isMultiBadge)
		{
			DrawPrismaticBorderRect(g, badgeRect, 2);
		}
		else
		{
			g->SetColor(badgeBorder);
			g->DrawRect(badgeRect.mX, badgeRect.mY, badgeRect.mWidth - 1, badgeRect.mHeight - 1);
			g->DrawRect(badgeRect.mX + 1, badgeRect.mY + 1, badgeRect.mWidth - 3, badgeRect.mHeight - 3);
		}
		DrawCrispText(g, bodyFont, badgeText, badgeX + badgeW / 2, badgeY + 16, badgeW - 12, Color(0xFF, 0xF5, 0xDC), 0, false);

		// Independently scrollable parchment body with strict PushState + ClipRect
		const Rect& vp = layout.detailViewportRect;
		const int scrollPx = static_cast<int>(std::lround(mDetailScrollY));
		const int bodyAscent = bodyFont->GetAscent();
		const int secAscent = mediumFont->GetAscent();
		const int contentW = vp.mWidth - (mDetailNeedsScrollbar ? (kScrollTrackWidth + 6) : 0);

		g->PushState();
		g->ClipRect(vp);

		// Structured light warm-brown inset cards (#E5CEA0, 1px #C4A46D)
		for (const auto& box : mDetailBoxes)
		{
			const int by = vp.mY + box.y - scrollPx;
			if (by + box.height < vp.mY || by > vp.mY + vp.mHeight)
				continue;
			BattleHud::DrawBeveledRect(g, vp.mX, by, contentW, box.height, 3, Color(0xE5, 0xCE, 0xA0));
			BattleHud::DrawBeveledOutline(g, vp.mX, by, contentW, box.height, 3, Color(0xC4, 0xA4, 0x6D));
		}

		for (const auto& line : mDetailLines)
		{
			const int drawTop = vp.mY + line.y - scrollPx;
			if (drawTop + line.height < vp.mY)
				continue;
			if (drawTop > vp.mY + vp.mHeight)
				break;

			if (line.isSectionHeader)
			{
				g->SetFont(mediumFont);
				g->SetColor(Color(0x7B, 0x3B, 0x10));
				g->DrawString(line.text, vp.mX + line.xOffset, drawTop + secAscent);
				g->SetColor(Color(0xC8, 0xA8, 0x74));
				g->FillRect(vp.mX + line.xOffset, drawTop + line.height - 1, contentW - 4, 1);
				continue;
			}

			if (line.isHighlight)
			{
				g->SetColor(Color(0xE8, 0xC6, 0x72, 130));
				g->FillRect(vp.mX + 1, drawTop, contentW - 2, line.height);
			}

			size_t colonPos = std::string::npos;
			size_t colonLen = 0;
			if (line.emphasizeValue)
			{
				const size_t cnColon = line.text.find("\xEF\xBC\x9A");
				const size_t asciiColon = line.text.find(':');
				if (cnColon != std::string::npos && (asciiColon == std::string::npos || cnColon < asciiColon))
				{
					colonPos = cnColon;
					colonLen = 3;
				}
				else if (asciiColon != std::string::npos)
				{
					colonPos = asciiColon;
					colonLen = 1;
				}
			}

			g->SetFont(bodyFont);
			if (colonPos != std::string::npos && colonPos + colonLen < line.text.size())
			{
				const std::string labelPart = line.text.substr(0, colonPos + colonLen);
				const std::string valuePart = line.text.substr(colonPos + colonLen);
				g->SetColor(Color(0x4A, 0x31, 0x1B));
				g->DrawString(labelPart, vp.mX + line.xOffset, drawTop + bodyAscent);
				const int labelW = bodyFont->StringWidth(labelPart);
				g->SetColor(Color(0x9E, 0x3E, 0x08));
				g->DrawString(valuePart, vp.mX + line.xOffset + labelW, drawTop + bodyAscent);
			}
			else
			{
				g->SetColor(line.isHighlight ? Color(0x9E, 0x3E, 0x08) : Color(0x3A, 0x22, 0x0F));
				g->DrawString(line.text, vp.mX + line.xOffset, drawTop + bodyAscent);
			}
		}
		g->PopState();

		if (mDetailNeedsScrollbar && MaxDetailScroll() > 0.0f)
			DrawWarmWoodScrollbar(g, layout.detailScrollTrack, DetailThumbRect(layout), mDraggingDetailThumb);
	}
}

bool AlmanacHexPage::IsMouseOverInteractive(int x, int y) const
{
	const Layout layout = ComputeLayout();
	for (const auto& t : layout.tabs)
		if (t.Contains(x, y)) return true;
	if (layout.showQualityRow)
		for (const auto& p : layout.filterRow1Pills)
			if (p.Contains(x, y)) return true;
	if (layout.showScopeRow)
		for (const auto& p : layout.filterRow2Pills)
			if (p.Contains(x, y)) return true;
	if (layout.showInfoBanner && mTab == Tab::PlayerHex && mPlantFilterSeed && layout.clearFilterBtn.Contains(x, y))
		return true;
	if (HitTestGridCard(layout, x, y) >= 0)
		return true;
	return false;
}

bool AlmanacHexPage::MouseDown(int x, int y, int theClickCount)
{
	if (theClickCount < 0)
		return false;

	const Layout layout = ComputeLayout();

	for (int i = 0; i < 3; ++i)
	{
		if (layout.tabs[i].Contains(x, y))
		{
			const auto nextTab = static_cast<Tab>(i);
			if (nextTab != mTab)
			{
				mTab = nextTab;
				mQualityFilter = QualityFilter::All;
				mScopeFilter = ScopeFilter::All;
				if (mTab != Tab::PlayerHex)
					mPlantFilterSeed.reset();
				RebuildEntries(true);
				mApp->PlaySample(SOUND_TAP);
			}
			return true;
		}
	}

	if (layout.showInfoBanner && mTab == Tab::PlayerHex && mPlantFilterSeed && layout.clearFilterBtn.Contains(x, y))
	{
		mPlantFilterSeed.reset();
		RebuildEntries(true);
		mApp->PlaySample(SOUND_TAP);
		return true;
	}

	if (layout.showQualityRow)
	{
		for (int i = 0; i < 4; ++i)
		{
			if (layout.filterRow1Pills[i].Contains(x, y))
			{
				const auto nextQ = static_cast<QualityFilter>(i);
				if (nextQ != mQualityFilter)
				{
					mQualityFilter = nextQ;
					RebuildEntries(true);
					mApp->PlaySample(SOUND_TAP);
				}
				return true;
			}
		}
	}

	if (layout.showScopeRow)
	{
		for (int i = 0; i < 4; ++i)
		{
			if (layout.filterRow2Pills[i].Contains(x, y))
			{
				const auto nextS = static_cast<ScopeFilter>(i);
				if (nextS != mScopeFilter)
				{
					mScopeFilter = nextS;
					RebuildEntries(true);
					mApp->PlaySample(SOUND_TAP);
				}
				return true;
			}
		}
	}

	if (mGridNeedsScrollbar && MaxGridScroll() > 0.0f)
	{
		const Rect trackHit(layout.gridScrollTrack.mX - 4, layout.gridScrollTrack.mY - 2,
			layout.gridScrollTrack.mWidth + 8, layout.gridScrollTrack.mHeight + 4);
		if (trackHit.Contains(x, y))
		{
			const Rect thumb = GridThumbRect(layout);
			if (Rect(thumb.mX - 4, thumb.mY - 2, thumb.mWidth + 8, thumb.mHeight + 4).Contains(x, y))
			{
				mDraggingGridThumb = true;
				mGridDragStartY = y;
				mGridDragStartScroll = mGridScrollY;
			}
			else
			{
				const float page = static_cast<float>(layout.gridRect.mHeight) * 0.85f;
				mGridScrollY += (y < thumb.mY) ? -page : page;
				ClampGridScroll();
			}
			return true;
		}
	}

	if (layout.gridRect.Contains(x, y))
	{
		mPressedEntryIndex = HitTestGridCard(layout, x, y);
		if (mGridNeedsScrollbar && MaxGridScroll() > 0.0f)
		{
			mDraggingGrid = true;
			mGridDragMoved = false;
			mGridDragStartY = y;
			mGridDragStartScroll = mGridScrollY;
		}
		else if (mPressedEntryIndex >= 0 && mPressedEntryIndex != mSelectedIndex)
		{
			mSelectedIndex = mPressedEntryIndex;
			RebuildDetailLayout();
			mApp->PlaySample(SOUND_TAP);
		}
		return true;
	}

	if (mDetailNeedsScrollbar && MaxDetailScroll() > 0.0f)
	{
		const Rect trackHit(layout.detailScrollTrack.mX - 4, layout.detailScrollTrack.mY - 2,
			layout.detailScrollTrack.mWidth + 8, layout.detailScrollTrack.mHeight + 4);
		if (trackHit.Contains(x, y))
		{
			const Rect thumb = DetailThumbRect(layout);
			if (Rect(thumb.mX - 4, thumb.mY - 2, thumb.mWidth + 8, thumb.mHeight + 4).Contains(x, y))
			{
				mDraggingDetailThumb = true;
				mDetailDragStartY = y;
				mDetailDragStartScroll = mDetailScrollY;
			}
			else
			{
				const float page = static_cast<float>(layout.detailViewportRect.mHeight) * 0.85f;
				mDetailScrollY += (y < thumb.mY) ? -page : page;
				ClampDetailScroll();
			}
			return true;
		}
	}

	if (mDetailNeedsScrollbar && MaxDetailScroll() > 0.0f && layout.detailViewportRect.Contains(x, y))
	{
		mDraggingDetail = true;
		mDetailDragStartY = y;
		mDetailDragStartScroll = mDetailScrollY;
		return true;
	}

	return false;
}

bool AlmanacHexPage::MouseDrag(int x, int y)
{
	(void)x;
	const Layout layout = ComputeLayout();
	if (mDraggingGridThumb)
	{
		const Rect thumb = GridThumbRect(layout);
		const int travel = std::max(1, layout.gridScrollTrack.mHeight - thumb.mHeight);
		mGridScrollY = mGridDragStartScroll + static_cast<float>(y - mGridDragStartY) * MaxGridScroll() / static_cast<float>(travel);
		ClampGridScroll();
		return true;
	}
	if (mDraggingGrid)
	{
		const int delta = mGridDragStartY - y;
		if (std::abs(delta) >= 6)
			mGridDragMoved = true;
		if (mGridDragMoved)
		{
			mGridScrollY = mGridDragStartScroll + static_cast<float>(delta);
			ClampGridScroll();
		}
		return true;
	}
	if (mDraggingDetailThumb)
	{
		const Rect thumb = DetailThumbRect(layout);
		const int travel = std::max(1, layout.detailScrollTrack.mHeight - thumb.mHeight);
		mDetailScrollY = mDetailDragStartScroll + static_cast<float>(y - mDetailDragStartY) * MaxDetailScroll() / static_cast<float>(travel);
		ClampDetailScroll();
		return true;
	}
	if (mDraggingDetail)
	{
		mDetailScrollY = mDetailDragStartScroll + static_cast<float>(mDetailDragStartY - y);
		ClampDetailScroll();
		return true;
	}
	return false;
}

bool AlmanacHexPage::MouseUp(int x, int y, [[maybe_unused]] int theClickCount)
{
	const bool wasDragging = mDraggingGrid || mDraggingGridThumb || mDraggingDetail || mDraggingDetailThumb;
	if (mDraggingGrid && !mGridDragMoved)
	{
		const Layout layout = ComputeLayout();
		const int idx = HitTestGridCard(layout, x, y);
		if (idx >= 0 && idx == mPressedEntryIndex && idx != mSelectedIndex)
		{
			mSelectedIndex = idx;
			RebuildDetailLayout();
			mApp->PlaySample(SOUND_TAP);
		}
	}
	mDraggingGrid = false;
	mDraggingGridThumb = false;
	mGridDragMoved = false;
	mPressedEntryIndex = -1;
	mDraggingDetail = false;
	mDraggingDetailThumb = false;
	return wasDragging;
}

bool AlmanacHexPage::MouseWheel(int x, int y, int theDelta)
{
	const Layout layout = ComputeLayout();
	if (layout.detailOuterRect.Contains(x, y) && MaxDetailScroll() > 0.0f)
	{
		mDetailScrollY -= static_cast<float>(theDelta) * 44.0f;
		ClampDetailScroll();
		return true;
	}
	if (MaxGridScroll() > 0.0f)
	{
		mGridScrollY -= static_cast<float>(theDelta) * static_cast<float>(layout.cardHeight + layout.cardGapY);
		ClampGridScroll();
		return true;
	}
	return false;
}

void AlmanacHexPage::LostFocus()
{
	mDraggingGrid = false;
	mDraggingGridThumb = false;
	mGridDragMoved = false;
	mPressedEntryIndex = -1;
	mDraggingDetail = false;
	mDraggingDetailThumb = false;
}
