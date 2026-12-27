#include "SolarSageSideTable.h"
#include "PlantStatusView.h"
#include "BattleHud.h"
#include "LawnEnvironment.h"
#include "../Widget/RelaySlateUi.h"

#include "../Board.h"
#include "../CursorObject.h"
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
#include "graphics/Image.h"
#include "graphics/GLInterface.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <tuple>
#include <utility>

namespace PlantStatusView
{
static_assert(MaxPlants == MAX_GRID_SIZE_X * MAX_GRID_SIZE_Y * 3);

namespace
{
using enum Kind;

bool UsesAttackRate(const Plant& plant)
{
	return GetPlantDefinition(plant.mSeedType).mSubClass == SUBCLASS_SHOOTER ||
		plant.mSeedType == SEED_CHOMPER || plant.mSeedType == SEED_SPIKEWEED ||
		plant.mSeedType == SEED_SPIKEROCK || plant.mSeedType == SEED_COBCANNON;
}

bool IsFieldPerk(RelayPerkEffect effect)
{
	using enum RelayPerkEffect;
	return effect != FallingSunRate && effect != SeedCooldown && effect != Hoarding && effect != CherryCheapPowder &&
		effect != ThreepeaterLightweight && effect != TangleKelpCheapWeed && effect != SuperGlove && effect != RelayPerkEffect::SlotMachine && effect != RelayPerkEffect::DoubleMagazine && effect != RelayPerkEffect::Reserve;
}

uint16_t StatusNumber(int number)
{
	return static_cast<uint16_t>(std::clamp(number, 0, 65535));
}
}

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
		const bool firesProjectile = (GetPlantDefinition(seed).mSubClass == SUBCLASS_SHOOTER &&
			seed != SEED_FUMESHROOM && seed != SEED_GLOOMSHROOM) || seed == SEED_COBCANNON;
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
			(firesProjectile ? perks.SlowTempoDamagePercent() : 0);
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
		const uint16_t projSpeed = firesProjectile ? static_cast<uint16_t>(std::clamp(perks.ProjectileSpeedBasisPoints(plant->ChosenBonus()) / 100, 1, 65535)) : 0;
		const int16_t elemBuildup = clampPercent(perks.ElementBuildupBonusPercent());
		const uint8_t statFlags = (attacks ? StatFlagAttacks : 0) |
			(produces ? StatFlagProduces : 0) |
			(perks.HasEffect(RelayPerkEffect::FinalExecution, SEED_NONE) ? StatFlagFinalExecution : 0);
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
			{}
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
		const int stars = board.ActivePlantStarLevel(seed, plant->mStarLevelOverride);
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
}

namespace
{
using namespace PlantStatusView;
using enum Kind;
constexpr int RowsPerPage = 3;

bool SameCell(const PlantEntry& a, const PlantEntry& b)
{
	return a.column == b.column && a.row == b.row;
}

Rect Badge(const PlantEntry& plant)
{
	return Rect(plant.x + 3, plant.y + 41, BattleHud::InfoButtonSize, BattleHud::InfoButtonSize);
}

Rect CellTarget(const PlantEntry& plant)
{
	return Rect(plant.x - 59, plant.y - 5, 80, 80);
}

Rect PanelForWidth(int boardWidth, const PlantEntry& plant)
{
	constexpr int width = 320;
	constexpr int height = 278;
	const int x = plant.x + 24 + width < boardWidth ? plant.x + 24 : plant.x - width - 42;
	return Rect(std::clamp(x, 3, std::max(3, boardWidth - width - 3)),
		std::clamp(static_cast<int>(plant.y) - 40, 94, BOARD_HEIGHT - height - 8), width, height);
}

Rect Panel(const Board& board, const PlantEntry& plant)
{
	return PanelForWidth(board.mWidth, plant);
}

std::span<const PlantEntry> TakeCell(std::span<const PlantEntry>& remaining)
{
	const auto end = std::ranges::find_if_not(remaining, [&](const auto& plant) { return SameCell(plant, remaining.front()); });
	const auto cell = remaining.subspan(0, static_cast<size_t>(end - remaining.begin()));
	remaining = remaining.subspan(cell.size());
	return cell;
}
}

namespace PlantStatusView
{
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
		const Rect target = CellTarget(front);
		const Rect badge = Badge(front);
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
}

namespace
{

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
	}
	if (v2) return relay->SyncV2SpectatorPlantStatuses();
	if (snapshot)
		return RelaySpectatorView::PlantStatuses(*snapshot);
	if (refresh) CaptureInto(board, board.mPlantStatusLocal);
	return board.mPlantStatusLocal;
}

const PlantEntry* Selected(Board& board, std::span<const PlantEntry> entries)
{
	const auto it = std::ranges::find(entries, board.mPlantStatusSelected, &PlantEntry::id);
	if (it != entries.end())
		return &*it;
	board.mPlantStatusSelected = 0;
	return nullptr;
}

bool CellHasHint(std::span<const PlantEntry> cell)
{
	return std::ranges::any_of(cell, [](const auto& plant) {
		return std::ranges::any_of(plant.effects, [](const auto& effect) {
			return effect.kind != Star && effect.kind != Perk && effect.kind != Imitater;
		});
	});
}

void SelectPlant(Board& board, const PlantEntry& plant)
{
	board.mPlantStatusSelected = plant.id;
	board.mPlantStatusPage = 0;
	board.mPlantStatusDetail = -1;
}

int EffectKey(const Effect& effect)
{
	const int kind = static_cast<int>(effect.kind) << 16;
	return kind | (effect.kind == Star || effect.kind == Perk ? effect.value : 0);
}

std::vector<const Effect*> EffectRows(const PlantEntry& plant)
{
	std::vector<const Effect*> rows;
	rows.reserve(plant.effects.size());
	for (const auto& effect : plant.effects)
	{
		if (effect.kind == Perk && std::ranges::any_of(rows, [&](const Effect* row) {
			return row->kind == Perk && row->value == effect.value;
		}))
			continue;
		rows.push_back(&effect);
	}
	return rows;
}

int LastPage(std::span<const Effect* const> rows)
{
	return std::max(0, (static_cast<int>(rows.size()) - 1) / RowsPerPage);
}

std::string Fill(LawnApp& app, const char* key, const char* fallback, const Effect& effect)
{
	auto text = app.GetString(key, fallback);
	const auto replace = [&](std::string_view token, const std::string& value) {
		size_t pos = 0;
		while ((pos = text.find(token, pos)) != std::string::npos)
		{
			text.replace(pos, token.size(), value);
			pos += value.size();
		}
	};
	replace("{VALUE}", std::to_string(effect.value));
	replace("{EXTRA}", std::to_string(effect.extra));
	replace("{TIME}", std::format("{:.1f}", ((effect.ticks + 9) / 10) / 10.0));
	return text;
}

struct EffectText
{
	std::string title;
	std::string details;
};

EffectText DescribePerk(LawnApp& app, const PlantEntry& plant, const Effect& effect, bool showDetails)
{
	const auto definitions = GetRelayPerkDefinitions();
	if (effect.value >= definitions.size())
		return {};
	const auto& definition = definitions[effect.value];
	const auto name = app.GetString(definition.nameKey, definition.name);
	const auto quality = static_cast<RelayPerkQuality>(effect.extra);
	if (!definition.IsCommon())
	{
		auto title = name;
		if (definition.effect == RelayPerkEffect::SnowPeaIcebreaker)
		{
			const int percent = definition.Percent(quality);
			title += " / " + std::vformat(app.GetString("PLANT_STATUS_PERK_ICEBREAKER", "+{}% damage to slowed or frozen targets"),
				std::make_format_args(percent));
		}
		if (!showDetails)
			return {std::move(title), {}};
		const auto stacks = Fill(app, "PLANT_STATUS_PERK", "Augment / {EXTRA} stacks", Effect{Perk, 0, effect.ticks});
		return {std::move(title), RelayQualityLabel(&app, quality) + " / " + stacks + "\n" +
			RelayPerkDescription(&app, definition, quality)};
	}

	constexpr std::array qualities{RelayPerkQuality::Silver, RelayPerkQuality::Gold, RelayPerkQuality::Prismatic};
	std::array<std::int64_t, qualities.size()> layers{};
	for (const auto& source : plant.effects)
	{
		if (source.kind == Perk && source.value == effect.value &&
			source.extra >= static_cast<unsigned>(qualities.front()) && source.extra <= static_cast<unsigned>(qualities.back()))
			layers[source.extra - static_cast<unsigned>(qualities.front())] += source.ticks;
	}

	std::int64_t total = 0;
	std::string details;
	for (size_t index = 0; index < qualities.size(); ++index)
	{
		const auto count = layers[index];
		if (count == 0)
			continue;
		const auto tier = qualities[index];
		const int percent = definition.Percent(tier);
		const auto contribution = count * percent;
		total += contribution;
		if (showDetails)
		{
			const auto label = RelayQualityLabel(&app, tier);
			if (!details.empty())
				details += '\n';
			details += std::format("{} x{} / {}", label, count, RelayPerkDescription(&app, definition, tier));
		}
	}
	return {std::format("{}  +{}%", name, total), std::move(details)};
}

EffectText Describe(LawnApp& app, const PlantEntry& plant, const Effect& effect, bool showDetails = true)
{
	auto row = [&](const char* key, const char* title, const char* detailKey, const char* detail) -> EffectText
	{
		return {Fill(app, key, title, effect), Fill(app, detailKey, detail, effect)};
	};
	switch (effect.kind)
	{
	case Caffeine: return row("PLANT_STATUS_CAFFEINE", "Caffeine / +{VALUE}% speed / {TIME}s",
		"PLANT_STATUS_CAFFEINE_DETAIL", "Coffee Bean boosts attack or production speed by {VALUE}%. Damage bonus: {EXTRA}%. Remaining: {TIME}s.");
	case Wind: return row("PLANT_STATUS_WIND", "Tailwind / +{VALUE}% attack speed / {TIME}s",
		"PLANT_STATUS_WIND_DETAIL", "Blover boosts attack speed by {VALUE}%. Remaining: {TIME}s.");
	case Plantern: return row("PLANT_STATUS_PLANTERN", "Warm Light / +{VALUE}% speed",
		"PLANT_STATUS_AURA_DETAIL", "While covered, attack or production speed increases by {VALUE}%.");
	case Pumpkin: return row("PLANT_STATUS_PUMPKIN_AURA", "Pumpkin / +{VALUE}% speed",
		"PLANT_STATUS_AURA_DETAIL", "While covered, attack or production speed increases by {VALUE}%.");
	case Lily: return row("PLANT_STATUS_LILY", "Lily Pad / +{VALUE}% speed",
		"PLANT_STATUS_AURA_DETAIL", "While covered, attack or production speed increases by {VALUE}%.");
	case WaterSupply: return row("PLANT_STATUS_WATER", "Water Supply / +{VALUE}% attack speed",
		"PLANT_STATUS_ATTACK_DETAIL", "This source grants +{VALUE}% attack speed.");
	case FlowerPot:
	{
		EffectText text{app.GetString("PLANT_STATUS_POT", "Flower Pot"), {}};
		auto add = [&](const char* key, const char* fallback, int value)
		{
			if (value > 0)
				text.details += (text.details.empty() ? "" : "\n") + Fill(app, key, fallback, Effect{FlowerPot, static_cast<uint16_t>(value)});
		};
		add("PLANT_STATUS_HEALTH", "+{VALUE} maximum body health", effect.value);
		add("PLANT_STATUS_DAMAGE", "+{VALUE}% damage", effect.extra);
		add("PLANT_STATUS_PRODUCTION", "+{VALUE}% production speed", effect.ticks);
		return text;
	}
	case Armor: return row("PLANT_STATUS_ARMOR", "Armor / {VALUE}/{EXTRA}",
		"PLANT_STATUS_ARMOR_DETAIL", "Current armor: {VALUE} out of {EXTRA}.");
	case CrushCharge: return row("PLANT_STATUS_CRUSH", "Crush protection / {VALUE}",
		"PLANT_STATUS_CRUSH_DETAIL", "Remaining charges against crushing: {VALUE}.");
	case Imitater: return row("PLANT_STATUS_IMITATER", "Imitater copy / +{VALUE}%",
		"PLANT_STATUS_IMITATER_DETAIL", "The copy gains +{VALUE}% damage, attack and production speed, and maximum body health.");
	case Sunflower: return row("PLANT_STATUS_SUNFLOWER", "Grow Toward the Sun / +{VALUE}%",
		"PLANT_STATUS_PRODUCTION", "+{VALUE}% production speed");
	case Repeater: return row("PLANT_STATUS_REPEATER", "Gatling Rehearsal / +{VALUE}% attack speed",
		"PLANT_STATUS_REPEATER_DETAIL", "Attack speed bonus: +{VALUE}%, from {EXTRA} kills by this plant.");
	case TapDance: return row("PLANT_STATUS_TAP_DANCE", "Tap Dance / +{VALUE}% attack speed / {TIME}s",
		"PLANT_STATUS_TAP_DANCE_DETAIL", "Each effective hit adds 1% attack speed and refreshes the timer. Current bonus: +{VALUE}%. Remaining: {TIME}s.");
	case Star:
		return {Fill(app, "PLANT_STATUS_STAR", "{VALUE}-star effect", effect),
			GetAlmanacStarRewardText(&app, plant.seed, effect.value - 1)};
	case SlotMachine: return row("PLANT_STATUS_SLOT_MACHINE", "Slot Machine / +{VALUE}% damage",
		"PLANT_STATUS_DAMAGE", "+{VALUE}% damage");
	case Perk: return DescribePerk(app, plant, effect, showDetails);
	case Count: return {};
	}
	return {};
}

Rect Tab(const Rect& panel, Layer layer)
{
	return Rect(panel.mX + 9 + static_cast<int>(layer) * 83, panel.mY + 26, 80, 27);
}

Rect Close(const Rect& panel) { return Rect(panel.mX + 283, panel.mY + 3, 30, 26); }
Rect Toggle(const Rect& panel) { return Rect(panel.mX + 9, panel.mY + 241, 170, 30); }
Rect Previous(const Rect& panel) { return Rect(panel.mX + 188, panel.mY + 241, 56, 30); }
Rect Next(const Rect& panel) { return Rect(panel.mX + 250, panel.mY + 241, 60, 30); }

Rect EffectRow(const Rect& panel, int row)
{
	return Rect(panel.mX + 10, panel.mY + 118 + row * 37, panel.mWidth - 20, 35);
}

std::string FormatSignedPercent(int value)
{
	return value >= 0 ? std::format("+{}%", value) : std::format("{}%", value);
}

void DrawStatSummary(Graphics& draw, LawnApp& app, const Rect& panel, const PlantEntry& plant, const Color& ink, bool compact = false)
{
	const Rect box(panel.mX + 10, panel.mY + 57, panel.mWidth - 20, 56);
	draw.SetColor(Color(237, 195, 133));
	draw.FillRect(box);
	draw.SetColor(Color(198, 151, 93));
	draw.DrawRect(box);

	const int col0 = panel.mX + 16;
	const int col1 = panel.mX + 166;
	const int row0 = panel.mY + 72;
	const int row1 = panel.mY + 89;
	const int row2 = panel.mY + 106;

	const auto hpText = std::vformat(app.GetString("PLANT_STATUS_STAT_HP", "HP {}/{}"),
		std::make_format_args(plant.health, plant.maxHealth));
	const auto hpBonusStr = FormatSignedPercent(plant.healthBonusPercent);
	const auto hpBonusText = std::vformat(app.GetString("PLANT_STATUS_STAT_HP_BONUS", "Max HP {}"),
		std::make_format_args(hpBonusStr));

	auto dmgStr = FormatSignedPercent(plant.damageBonusPercent);
	if ((plant.statFlags & StatFlagFinalExecution) != 0)
	{
		const int reduction = ActiveGameConfig::Int("perks.final-execution.directDamageReductionPercent", 10, 0, 90);
		dmgStr += std::format(" x{:g}", (100 - reduction) / 100.0);
	}
	const auto dmgText = std::vformat(app.GetString("PLANT_STATUS_STAT_DAMAGE", "Damage {}"),
		std::make_format_args(dmgStr));

	std::string speedText;
	const auto speedStr = FormatSignedPercent(plant.speedBonusPercent);
	if ((plant.statFlags & StatFlagAttacks) != 0)
		speedText = std::vformat(app.GetString("PLANT_STATUS_STAT_ATTACK_SPEED", "Atk Spd {}"),
			std::make_format_args(speedStr));
	else if ((plant.statFlags & StatFlagProduces) != 0)
		speedText = std::vformat(app.GetString("PLANT_STATUS_STAT_PROD_SPEED", "Prod Spd {}"),
			std::make_format_args(speedStr));
	else
		speedText = app.GetString("PLANT_STATUS_STAT_SPEED_NA", "Speed --");

	const auto projText = plant.projectileSpeedPercent > 0
		? std::vformat(app.GetString("PLANT_STATUS_STAT_PROJ_SPEED", "Proj Spd {}%"),
			std::make_format_args(plant.projectileSpeedPercent))
		: app.GetString("PLANT_STATUS_STAT_PROJ_SPEED_NA", "Proj Spd --");

	const auto elemStr = FormatSignedPercent(plant.elementBuildupPercent);
	const auto elemText = std::vformat(app.GetString("PLANT_STATUS_STAT_ELEMENT", "Elem Rate {}"),
		std::make_format_args(elemStr));

	if (compact)
	{
		const auto stat = [&](const std::string& label, int x, int y) {
			RelaySlateUi::DrawTextClipped(&draw, label, RelaySlateUi::HudFont(11), ink,
				{x, y - 13, 142, 17}, DS_ALIGN_LEFT, false);
		};
		stat(hpText, col0, row0);
		stat(hpBonusText, col1, row0);
		stat(dmgText, col0, row1);
		stat(speedText, col1, row1);
		stat(projText, col0, row2);
		stat(elemText, col1, row2);
		return;
	}
	PvzpDrawString(&draw, hpText, col0, row0, FONT_BRIANNETOD12, ink, DS_ALIGN_LEFT);
	PvzpDrawString(&draw, hpBonusText, col1, row0, FONT_BRIANNETOD12, ink, DS_ALIGN_LEFT);
	PvzpDrawString(&draw, dmgText, col0, row1, FONT_BRIANNETOD12, ink, DS_ALIGN_LEFT);
	PvzpDrawString(&draw, speedText, col1, row1, FONT_BRIANNETOD12, ink, DS_ALIGN_LEFT);
	PvzpDrawString(&draw, projText, col0, row2, FONT_BRIANNETOD12, ink, DS_ALIGN_LEFT);
	PvzpDrawString(&draw, elemText, col1, row2, FONT_BRIANNETOD12, ink, DS_ALIGN_LEFT);
}

void DrawStatusButton(Graphics& g, const Rect& bounds, const Point& mouse, const std::string& label, bool selected = false)
{
	const bool hovered = bounds.Contains(mouse.mX, mouse.mY);
	const int width = GetStoneButtonWidth(bounds.mWidth, "");
	const int height = IMAGE_BUTTON_LEFT->GetHeight();
	Graphics skin(g);
	skin.SetScale(static_cast<float>(bounds.mWidth - 1) / width, static_cast<float>(bounds.mHeight) / height,
		bounds.mX, bounds.mY);
	DrawStoneButton(&skin, bounds.mX, bounds.mY, width, height, selected, hovered, "");
	PvzpDrawString(&g, label, bounds.mX + bounds.mWidth / 2, bounds.mY + bounds.mHeight / 2 + 4,
		FONT_BRIANNETOD12, hovered || selected ? Color(218, 246, 153) : Color(174, 214, 110), DS_ALIGN_CENTER);
}

void DrawPanelContent(
	LawnApp& app,
	Graphics& draw,
	const Rect& panel,
	const Point& mouse,
	std::span<const PlantEntry> entries,
	const PlantEntry* selected,
	int& detailId,
	int& page,
	bool showStale)
{
	draw.SetColor(Color(96, 63, 35));
	draw.FillRect(panel);
	draw.SetColor(Color(247, 212, 154));
	draw.FillRect(panel.mX + 3, panel.mY + 3, panel.mWidth - 6, panel.mHeight - 6);
	const Color ink(68, 45, 32);
	PvzpDrawString(&draw, Plant::GetNameString(selected->seed, SEED_NONE), panel.mX + 11, panel.mY + 20,
		FONT_BRIANNETOD12, ink, DS_ALIGN_LEFT);
	const auto rate = selected->criticalRateBasisPoints;
	const auto rateText = rate % 100 == 0 ? std::to_string(rate / 100) : std::format("{:.2f}", rate / 100.0);
	const auto criticalRateLabel = std::vformat(app.GetString("PLANT_STATUS_CRITICAL_RATE", "Crit Rate {}%"),
		std::make_format_args(rateText));
	PvzpDrawString(&draw, criticalRateLabel, Close(panel).mX - 7, panel.mY + 20, FONT_BRIANNETOD12, ink, DS_ALIGN_RIGHT);
	DrawStatusButton(draw, Close(panel), mouse, "X");
	for (const auto& entry : entries)
	{
		if (!SameCell(entry, *selected))
			continue;
		const auto label = entry.layer == Layer::Main ? app.GetString("PLANT_STATUS_MAIN", "Plant") :
			entry.layer == Layer::Pumpkin ? app.GetString("PLANT_STATUS_GUARD", "Pumpkin") :
			app.GetString("PLANT_STATUS_BASE", "Support");
		DrawStatusButton(draw, Tab(panel, entry.layer), mouse, label, entry.id == selected->id);
	}
	const auto rows = EffectRows(*selected);
	const auto detail = std::ranges::find_if(rows, [&](const Effect* row) { return EffectKey(*row) == detailId; });
	if (detail == rows.end())
		detailId = -1;
	page = std::clamp(page, 0, LastPage(rows));
	if (detailId >= 0)
	{
		const auto text = Describe(app, *selected, **detail);
		PvzpDrawStringWrapped(&draw, text.title + "\n" + text.details,
			Rect(panel.mX + 12, panel.mY + 58, panel.mWidth - 24, 166), FONT_BRIANNETOD12, ink, DS_ALIGN_LEFT);
		DrawStatusButton(draw, Previous(panel), mouse, app.GetString("PLANT_STATUS_BACK", "Back"));
	}
	else
	{
		DrawStatSummary(draw, app, panel, *selected, ink);
		if (rows.empty())
		{
			PvzpDrawString(&draw, app.GetString("PLANT_STATUS_EMPTY", "No effects"), panel.mX + 12, panel.mY + 139,
				FONT_BRIANNETOD12, ink, DS_ALIGN_LEFT);
		}
		else
		{
			for (int i = 0; i < RowsPerPage; ++i)
			{
				const size_t index = page * RowsPerPage + i;
				if (index >= rows.size())
					break;
				const auto bounds = EffectRow(panel, i);
				draw.SetColor(bounds.Contains(mouse.mX, mouse.mY) ? Color(229, 180, 116) : Color(237, 195, 133));
				draw.FillRect(bounds);
				const auto text = Describe(app, *selected, *rows[index], false);
				PvzpDrawStringWrapped(&draw, text.title, Rect(bounds.mX + 6, bounds.mY + 2, bounds.mWidth - 12, bounds.mHeight),
					FONT_BRIANNETOD12, ink, DS_ALIGN_LEFT);
			}
			if (page > 0)
				DrawStatusButton(draw, Previous(panel), mouse, "<");
			if (page < LastPage(rows))
				DrawStatusButton(draw, Next(panel), mouse, ">");
		}
	}
	DrawStatusButton(draw, Toggle(panel), mouse, app.mClientSettings.mShowPlantStatusHints ?
		app.GetString("PLANT_STATUS_HINTS_ON", "Status hints: On") : app.GetString("PLANT_STATUS_HINTS_OFF", "Status hints: Off"));
	if (showStale)
	{
		PvzpDrawString(&draw, app.GetString("PLANT_STATUS_STALE", "Last received frame"), panel.mX + 13,
			panel.mY + 237, FONT_BRIANNETOD12, ink, DS_ALIGN_LEFT);
	}
}

void HandlePanelClick(
	LawnApp& app,
	const Rect& panel,
	std::span<const PlantEntry> entries,
	const PlantEntry* selected,
	uint32_t& selectedId,
	int& detailId,
	int& page,
	int x,
	int y)
{
	const auto rows = EffectRows(*selected);
	page = std::clamp(page, 0, LastPage(rows));
	if (Close(panel).Contains(x, y))
		selectedId = 0;
	else if (Toggle(panel).Contains(x, y))
		app.mClientSettings.mShowPlantStatusHints = !app.mClientSettings.mShowPlantStatusHints;
	else if (Previous(panel).Contains(x, y))
	{
		if (detailId >= 0)
			detailId = -1;
		else
			page = std::max(0, page - 1);
	}
	else if (Next(panel).Contains(x, y) && detailId < 0)
		page = std::min(LastPage(rows), page + 1);
	else
	{
		for (const auto& entry : entries)
			if (SameCell(*selected, entry) && Tab(panel, entry.layer).Contains(x, y))
			{
				selectedId = entry.id;
				detailId = -1;
				page = 0;
				return;
			}
		for (int i = 0; detailId < 0 && i < RowsPerPage; ++i)
		{
			const auto index = static_cast<size_t>(page * RowsPerPage + i);
			if (index < rows.size() && EffectRow(panel, i).Contains(x, y))
				detailId = EffectKey(*rows[index]);
		}
	}
}
}

bool Board::CanShowPlantStatus()
{
	return mApp->mGameScene == SCENE_PLAYING && !mApp->GetDialogCount() && !HasLevelAwardDropped() &&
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
}

void Board::MouseLeave()
{
	ClearPlantInfoHover();
	Widget::MouseLeave();
}

void Board::LostFocus()
{
	ClearPlantInfoHover();
	Widget::LostFocus();
}

namespace
{
void DrawCellHint(Graphics* g, const Rect& bounds, uint64_t elapsed, bool active)
{
	GLInterface::ScopedOpacity opacity(std::min(1.0f, elapsed / 160.0f));
	const int side = BattleHud::InfoButtonSize;
	BattleHud::DrawInfoButton(g, Rect(bounds.mX + bounds.mWidth - side - 4,
		bounds.mY + bounds.mHeight - side - 4, side, side), true, active);
}

Rect DrawCellPanel(LawnApp& app, Graphics* g, std::span<const PlantEntry> entries,
	const PlantEntry* selected, const Rect& bounds, uint64_t since, int width)
{
	const Color ink(68, 45, 32);
	Graphics draw(*g);
	int height = 8;
	for (const auto& e : entries)
		if (SameCell(e, *selected)) height += 84 + std::min<int>(4, EffectRows(e).size()) * 17;
	const int left = bounds.mX + bounds.mWidth + 324 <= width ?
		bounds.mX + bounds.mWidth + 4 : bounds.mX - 324;
	const int top = std::clamp(bounds.mY - 24, 64, std::max(64, BOARD_HEIGHT - height - 8));
	const auto panel = Rect(left, top, 320, height);
	BattleHud::DrawBeveledRect(&draw, left, top, 320, height, 4, Color(96, 63, 35));
	int y = top + 4;
	for (const auto& e : entries)
	{
		if (!SameCell(e, *selected)) continue;
		const auto rows = EffectRows(e);
		const int h = 84 + std::min<int>(4, rows.size()) * 17;
		draw.SetColor(Color(247, 212, 154));
		draw.FillRect(left + 3, y, 314, h - 2);
		const auto name = Plant::GetNameString(e.seed, SEED_NONE);
		RelaySlateUi::DrawTextClipped(&draw, name, RelaySlateUi::HudFont(13), ink, {left + 10, y, 170, 22}, DS_ALIGN_LEFT, false);
		const auto rate = std::format("{:g}", e.criticalRateBasisPoints / 100.0);
		const auto crit = std::vformat(app.GetString("PLANT_STATUS_CRITICAL_RATE", "Crit Rate {}%"), std::make_format_args(rate));
		RelaySlateUi::DrawTextClipped(&draw, crit, RelaySlateUi::HudFont(11), ink, {left + 180, y, 130, 22}, DS_ALIGN_RIGHT, false);
		DrawStatSummary(draw, app, Rect(left, y - 35, 320, 113), e, ink, true);
		for (int i = 0; i < std::min<int>(4, rows.size()); ++i)
		{
			const size_t page = ((SDL_GetTicks() - since) / 3000) % ((rows.size() + 3) / 4);
			const size_t index = page * 4 + i;
			if (index >= rows.size()) break;
			const auto text = Describe(app, e, *rows[index], false);
			RelaySlateUi::DrawTextClipped(&draw, text.title, RelaySlateUi::HudFont(10), ink,
				{left + 10, y + 80 + i * 17, 300, 17}, DS_ALIGN_LEFT, false);
		}
		y += h;
	}
	return panel;
}
}

namespace PlantStatusView
{
const PlantEntry* FindCell(std::span<const PlantEntry> entries, int col, int row)
{
	for (const auto& e : entries)
		if (e.row == row && e.column == col) return &e;
	return nullptr;
}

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

void DrawRemoteHover(LawnApp& app, Graphics* g, RemoteHover& hover, std::span<const PlantEntry> entries,
	int x, int y, bool pool, bool roof, uint64_t source, bool panel)
{
	if (hover.source && hover.source != source) hover = {};
#ifdef __ANDROID__
	if (!hover.touch) return;
	x = hover.downX;
	y = hover.downY;
#endif
	const int col = (x - LAWN_XMIN) / LAWN_TILE_WIDTH;
	const int row = LawnEnvironment::GridRowAt(y, col, pool, roof);
	const int height = LawnEnvironment::GridRowHeight(pool, roof);
	const Rect bounds(LAWN_XMIN + col * LAWN_TILE_WIDTH,
		LawnEnvironment::GridHitTopY(col, roof) + row * height, LAWN_TILE_WIDTH, height);
	const auto* plant = FindCell(entries, col, row);
	if (!plant || !bounds.Contains(x, y)) { hover = {}; return; }
	const auto now = SDL_GetTicks();
	if (hover.cell != row * 9 + col || hover.plantId != plant->id)
	{
		if (hover.touch && hover.cell >= 0) { hover = {}; return; }
		hover.source = source;
		hover.cell = row * 9 + col;
		hover.plantId = plant->id;
		if (!hover.touch) hover.since = now;
	}
	const auto elapsed = now - hover.since;
	bool active = elapsed >= 400;
#ifndef __ANDROID__
	active |= (SDL_GetModState() & SDL_KMOD_ALT) != 0;
#endif
	if (!panel) DrawCellHint(g, bounds, elapsed, active);
	else if (active) DrawCellPanel(app, g, entries, plant, bounds, hover.since, BOARD_WIDTH);
}
}

void Board::UpdatePlantInfoHover(bool pool, bool roof)
{
	if (!mInfoPointerValid) return;
	if (!CanShowPlantStatus() || IsPointBlockedByTopHud(mInfoX, mInfoY) ||
		mCursorObject->mCursorType != CURSOR_TYPE_NORMAL || !mApp->mClientSettings.mShowElementAndTooltip ||
		(!mInfoSeat && IsDriftwoodUnderPointer(mInfoX, mInfoY)))
	{
		ClearPlantInfoHover();
		return;
	}
#ifdef __ANDROID__
	if (!mInfoTouch || !mWidgetManager->IsLeftButtonDown()) { ClearPlantInfoHover(); return; }
#endif
	// Widget events are already in board coordinates. Account for panoramic camera movement once.
	const int offset = mInfoSeat ? 0 : GetCameraDrawX() - mX;
	const int x = (mInfoTouch ? mInfoDownX : mInfoX) - offset;
	const int y = mInfoTouch ? mInfoDownY : mInfoY;
	if (!LawnEnvironment::IsLawnColumn(x)) { ClearPlantInfoHover(); return; }
	const int col = (x - LAWN_XMIN) / LAWN_TILE_WIDTH;
	const int height = LawnEnvironment::GridRowHeight(pool, roof);
	const int top = LawnEnvironment::GridHitTopY(col, roof);
	if (y < top || y >= top + height * (pool && !roof ? 6 : 5))
	{
		ClearPlantInfoHover();
		return;
	}
	const int row = LawnEnvironment::GridRowAt(y, col, pool, roof);
	const auto entries = VisibleEntries(*this, true);
	const auto* plant = FindCell(entries, col, row);
	if (!plant) { ClearPlantInfoHover(); return; }
	const auto now = SDL_GetTicks();
	if (mInfoCell != row * 9 + col || mPlantStatusPressed != plant->id)
	{
		if (mInfoTouch && mInfoCell >= 0) { ClearPlantInfoHover(); return; }
		mInfoCell = row * 9 + col;
		mInfoBounds = Rect(offset + LAWN_XMIN + col * LAWN_TILE_WIDTH, top + row * height, LAWN_TILE_WIDTH, height);
		mInfoSince = mInfoTouch ? mPlantStatusPressedAt : now;
		mPlantStatusPressed = plant->id;
		mPlantStatusSelected = 0;
	}
	const auto elapsed = now - mInfoSince;
	bool show = elapsed >= 400;
#ifndef __ANDROID__
	show |= (SDL_GetModState() & SDL_KMOD_ALT) != 0;
#endif
	if (show) SelectPlant(*this, *plant);
	else mPlantStatusSelected = 0;
}

void Board::DrawPlantInfoHint(Graphics* g)
{
	if (mInfoPointerValid && mInfoCell >= 0 && mPlantStatusPressed)
		DrawCellHint(g, mInfoBounds, SDL_GetTicks() - mInfoSince, mPlantStatusSelected != 0);
}

void Board::DrawPlantStatus(Graphics* g)
{
	if (!mPlantStatusSelected || !mInfoPointerValid || !CanShowPlantStatus()) return;
	const auto entries = VisibleEntries(*this, false);
	const auto* selected = Selected(*this, entries);
	if (!selected) { ClearPlantInfoHover(); return; }
	mInfoPanel = DrawCellPanel(*mApp, g, entries, selected, mInfoBounds, mInfoSince, mWidth);
}

bool Board::HandlePlantStatusClick(int x, int y, bool theAllowInspect)
{
#ifdef __ANDROID__
	if (theAllowInspect && CanShowPlantStatus() && !IsPointBlockedByTopHud(x, y) &&
		mCursorObject->mCursorType == CURSOR_TYPE_NORMAL)
	{
		mInfoTouch = mInfoPointerValid = true;
		mInfoX = mInfoDownX = x;
		mInfoY = mInfoDownY = y;
		mPlantStatusPressedAt = SDL_GetTicks();
	}
#endif
	return false;
}

bool Board::FinishPlantStatusPress(int, int)
{
	const bool consumed = mInfoTouch && mPlantStatusSelected;
	ClearPlantInfoHover();
	return consumed;
}

namespace PlantStatusView
{
void DrawRemote(LawnApp& app, Graphics* g, RemoteState& state,
	const std::vector<PlantEntry>* frameEntries, int mouseX, int mouseY, bool mouseIn)
{
	if (app.HasVisibleDialog())
		return;
	if (frameEntries && !frameEntries->empty())
	{
		if (state.selected == 0 ||
			(frameEntries->front().column == state.selectedCol && frameEntries->front().row == state.selectedRow))
		{
			state.entries = *frameEntries;
		}
	}
	else if (state.selected == 0)
	{
		state.entries.clear();
	}
	if (state.entries.empty())
	{
		state.selected = 0;
		return;
	}

	const Point mouse(mouseX, mouseY);
	const PlantEntry* selected = nullptr;
	if (state.selected != 0)
	{
		const auto it = std::ranges::find(state.entries, state.selected, &PlantEntry::id);
		if (it != state.entries.end())
			selected = &*it;
		else
		{
			state.selected = 0;
			state.selectedCol = -1;
			state.selectedRow = -1;
		}
	}

	Graphics draw(*g);
	std::span<const PlantEntry> remaining(state.entries);
	while (!remaining.empty())
	{
		const auto cell = TakeCell(remaining);
		const auto& plant = cell.front();
		const auto badge = Badge(plant);
		const bool isActive = selected && SameCell(plant, *selected);
		const bool isBtnHovered = mouseIn && badge.Contains(mouse.mX, mouse.mY);
		const bool useFallbackHover = !app.mClientSettings.mShowHealthBars && CellTarget(plant).Contains(mouse.mX, mouse.mY);
		if ((app.mClientSettings.mShowPlantStatusHints && CellHasHint(cell)) ||
			(mouseIn && (isBtnHovered || useFallbackHover || CellTarget(plant).Contains(mouse.mX, mouse.mY))) ||
			isActive)
		{
			BattleHud::DrawInfoButton(&draw, badge, isBtnHovered, isActive);
		}
	}
	if (!app.mClientSettings.mShowElementAndTooltip)
		return;
	if (!selected)
		return;
	const auto cell = std::ranges::find_if(state.entries, [&](const auto& entry) { return SameCell(*selected, entry); });
	const auto panel = PanelForWidth(BOARD_WIDTH, *cell);
	DrawPanelContent(app, draw, panel, mouse, state.entries, selected, state.detail, state.page, false);
}

bool HandleRemoteClick(LawnApp& app, RemoteState& state, int x, int y)
{
	if (app.HasVisibleDialog() || state.entries.empty())
		return false;
	if (state.selected != 0)
	{
		const auto it = std::ranges::find(state.entries, state.selected, &PlantEntry::id);
		if (it != state.entries.end())
		{
			const auto cell = std::ranges::find_if(state.entries, [&](const auto& entry) { return SameCell(*it, entry); });
			const auto panel = PanelForWidth(BOARD_WIDTH, *cell);
			if (panel.Contains(x, y))
			{
				HandlePanelClick(app, panel, state.entries, &*it, state.selected, state.detail, state.page, x, y);
				if (state.selected == 0)
				{
					state.selectedCol = -1;
					state.selectedRow = -1;
				}
				return true;
			}
		}
		state.selected = 0;
		state.selectedCol = -1;
		state.selectedRow = -1;
	}
	std::span<const PlantEntry> remaining(state.entries);
	while (!remaining.empty())
	{
		const auto cell = TakeCell(remaining);
		const auto& plant = cell.front();
		if (Badge(plant).Contains(x, y))
		{
			state.selected = plant.id;
			state.selectedCol = plant.column;
			state.selectedRow = plant.row;
			state.detail = -1;
			state.page = 0;
			return true;
		}
	}
	return false;
}
}
