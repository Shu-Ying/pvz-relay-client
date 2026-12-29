#include "RelayHexOverviewUi.h"

#include "RelayDraftUi.h"
#include "RelaySlateUi.h"
#include "../Board.h"
#include "../SeedPacket.h"
#include "../System/ActiveGameConfig.h"
#include "../System/BattleHud.h"
#include "../System/EnemyHex.h"
#include "../System/RelayClient.h"
#include "../System/RelayDraftUiModel.h"
#include "../System/RelayPerks.h"
#include "../System/RelaySpectatorView.h"
#include "../../LawnApp.h"
#include "../../Resources.h"
#include "graphics/GLInterface.h"
#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace RelayHexOverviewUi
{
namespace
{
using Box = RelayDraftUi::Box;

struct OverviewCardItem
{
	std::string id;
	std::string title;
	std::string shortSummary;
	std::string fullDesc;
	std::string extraSummaryLine; // e.g. combined stacked cap summary
	int quality = 1;              // 1=Silver, 2=Gold, 3=Prismatic
	int stacks = 1;
	SeedType plantIconSeed = SEED_NONE;
	PlantFamily family = PlantFamily::None;
	bool fromTransmutation = false;
	bool isEnemy = false;
	bool srcTeam = false;
	bool srcPollution = false;
	bool srcPact = false;
};

struct OverviewDataModel
{
	std::string modalTitle;
	bool isSpectating = false;
	bool spectateUnavailable = false;
	std::vector<OverviewCardItem> allyCards;
	std::vector<OverviewCardItem> enemyCards;
	int allyTotalStacks = 0;
	int enemyTotalStacks = 0;
	RelayDraftUi::HexDraftStatsState stats;
};

struct OverviewLayout
{
	Box panel;
	Box titleBox;
	Box closeBtn;
	Box closeHitBtn;
	Box tabBar;
	Box tabAllyBtn;
	Box tabEnemyBtn;
	Box spectateBadge;
	Box narrowSubtitleBar;
	bool showNarrowSubtitle = false;
	Box gridBox;
	Box gridScrollTrack;
	Box detailBox;
	Box detailHeaderBox;
	Box detailBodyBox;
	Box dimOverlayBox;
	RelayDraftUi::DraftStatWingsLayout wings;
	int visibleLeftX = 0;
	int visibleRightX = 800;
	int cardCols = 2;
	int cardW = 286;
	int cardH = 54;
	int cardGapX = 8;
	int cardGapY = 6;
	int gridPadX = 8;
	int gridPadY = 6;
};

struct OverviewRuntimeState
{
	int activeTab = 0; // 0 = Ally Hexes, 1 = Enemy & Corruption
	int selectedIndex = 0;
	int hoveredIndex = -1;
	bool selectionLocked = false;
	int gridScrollY = 0;
	int detailScrollY = 0;
	int openCollapsedWing = 0; // 0=none, 1=ally, 2=zombie
	uint64_t lastMemberId = 0;
	uint64_t lastResolvedTargetKey = 0;
	bool targetInitialized = false;

	// Pointer / Android touch drag state
	bool pointerDown = false;
	bool pointerInDetail = false;
	bool dragging = false;
	int pressX = 0;
	int pressY = 0;
	int dragStartScrollY = 0;
	int pressedCardIdx = -1;
};

OverviewRuntimeState& State()
{
	static OverviewRuntimeState s;
	return s;
}

Sexy::_Font* HudFont(int size)
{
	return RelaySlateUi::HudFont(size);
}

std::string TruncateSingleLine(std::string_view text, Sexy::_Font* font, int maxWidth)
{
	if (text.empty() || !font || maxWidth <= 8)
		return {};
	// Collapse newlines to spaces
	std::string flat;
	flat.reserve(text.size());
	for (char c : text)
	{
		if (c == '\r' || c == '\n')
		{
			if (!flat.empty() && flat.back() != ' ')
				flat.push_back(' ');
		}
		else
		{
			flat.push_back(c);
		}
	}
	if (font->StringWidth(flat) <= maxWidth)
		return flat;

	const std::string ellipsis = "\xE2\x80\xA6"; // "…"
	const int ellW = font->StringWidth(ellipsis);
	if (ellW >= maxWidth)
		return ellipsis;

	std::string out;
	std::size_t off = 0;
	while (off < flat.size())
	{
		const std::size_t prev = off;
		char32_t cp = 0;
		if (!RelayDraftUi::DecodeUtf8Char(flat, off, cp))
			break;
		std::string candidate = out;
		candidate.append(flat.data() + prev, off - prev);
		if (font->StringWidth(candidate) + ellW > maxWidth)
			break;
		out = std::move(candidate);
	}
	return out + ellipsis;
}

std::string FormatAffixDesc(LawnApp& app, const PersonalCorruptionAffixDef& def, int value)
{
	const std::string tmpl = app.GetString(def.descKey, def.desc);
	char buf[256]{};
	std::snprintf(buf, sizeof(buf), tmpl.c_str(), value);
	return std::string(buf);
}

std::string FormatAffixDescBp(LawnApp& app, const PersonalCorruptionAffixDef& def, int bp)
{
	std::string tmpl = app.GetString(def.descKey, def.desc);
	const std::string pctStr = FormatBpPercent(bp);
	bool replaced = false;
	std::size_t pos = 0;
	while ((pos = tmpl.find("%d%%", pos)) != std::string::npos)
	{
		tmpl.replace(pos, 4, pctStr);
		pos += pctStr.size();
		replaced = true;
	}
	if (replaced)
		return tmpl;
	std::string numStr = pctStr;
	if (!numStr.empty() && numStr.back() == '%')
		numStr.pop_back();
	pos = 0;
	while ((pos = tmpl.find("%d", pos)) != std::string::npos)
	{
		tmpl.replace(pos, 2, numStr);
		pos += numStr.size();
		replaced = true;
	}
	if (replaced)
		return tmpl;
	return FormatAffixDesc(app, def, static_cast<int>(std::lround(bp / 100.0)));
}

uint64_t ResolveTargetKey(const LawnApp& app, uint64_t memberId)
{
	if (memberId != 0)
		return memberId;
	if (app.mRelay && app.mRelay->SpectatorTarget() != 0)
		return 0x8000000000000000ULL | static_cast<uint64_t>(app.mRelay->SpectatorTarget());
	return 0;
}

void SyncTargetState(const LawnApp& app, uint64_t memberId)
{
	const uint64_t key = ResolveTargetKey(app, memberId);
	auto& st = State();
	if (!st.targetInitialized)
	{
		st.targetInitialized = true;
		st.lastMemberId = key;
		return;
	}
	if (st.lastMemberId != key)
	{
		st.lastMemberId = key;
		st.selectedIndex = 0;
		st.hoveredIndex = -1;
		st.selectionLocked = false;
		st.gridScrollY = 0;
		st.detailScrollY = 0;
		st.pointerDown = false;
		st.dragging = false;
		st.pressedCardIdx = -1;
	}
}

OverviewDataModel BuildOverviewData(LawnApp& app, const Board* board, uint64_t memberId)
{
	OverviewDataModel model;
	model.stats = RelayDraftUi::BuildHexDraftStats(app, board, State().openCollapsedWing, memberId);

	const RelayClient::RoomMember* targetMember = nullptr;
	std::string spectatedName;
	uint64_t resolvedTargetKey = 0;
	if (app.mRelay)
	{
		const auto& room = app.mRelay->GetRoom();
		std::vector<RelayDraftUi::MemberLookupEntry> lookup;
		lookup.reserve(room.members.size());
		for (const auto& m : room.members)
			lookup.push_back({m.seat, m.id, m.coopPartner ? m.coopPartner->id : 0});
		const int specSeat = app.mRelay->SpectatorTarget();
		const uint64_t specPeer = app.mRelay->SpectatorDisplayMember();
		const int idx = RelayDraftUi::ResolveOverviewTargetMemberIndex(
			lookup, room.self, memberId, specSeat, specPeer, model.isSpectating);
		if (idx >= 0 && static_cast<std::size_t>(idx) < room.members.size())
		{
			targetMember = &room.members[static_cast<std::size_t>(idx)];
			if (model.isSpectating)
			{
				spectatedName = (memberId == 0 && !app.mRelay->SpectatorDisplayName().empty())
					? std::string(app.mRelay->SpectatorDisplayName())
					: targetMember->name;
			}
			resolvedTargetKey = (static_cast<uint64_t>(targetMember->seat) << 48) ^
				targetMember->id ^ (model.isSpectating ? (1ULL << 63) : 0ULL);
		}
		else if (model.isSpectating)
		{
			spectatedName = std::string(app.mRelay->SpectatorDisplayName());
			model.spectateUnavailable = true;
			resolvedTargetKey = (static_cast<uint64_t>(specSeat) << 48) ^ specPeer ^ (1ULL << 63);
		}
	}

	// Auto-reset tab/scroll/selection whenever watched teammate changes (e.g. F8 or portrait switch)
	auto& st = State();
	if (st.lastResolvedTargetKey != resolvedTargetKey)
	{
		st.lastResolvedTargetKey = resolvedTargetKey;
		st.activeTab = 0;
		st.selectedIndex = 0;
		st.hoveredIndex = -1;
		st.selectionLocked = false;
		st.gridScrollY = 0;
		st.detailScrollY = 0;
		st.openCollapsedWing = 0;
	}

	if (model.isSpectating && !spectatedName.empty())
	{
		const std::string watchTmpl = app.GetString("RELAY_AUGMENT_WATCH", "{}'s Augments");
		const std::string fullTitle = std::vformat(watchTmpl, std::make_format_args(spectatedName));
		std::string suffix;
		if (const auto pos = watchTmpl.find("{}"); pos != std::string::npos)
			suffix = watchTmpl.substr(pos + 2);
		const int safePlaqueW = RelayDraftUi::ComputePlaqueSafeTitleWidth(664, 220);
		Sexy::_Font* minPlaqueFont = HudFont(13);
		model.modalTitle = RelayDraftUi::FitPlaqueTitleWithSuffix(
			fullTitle, spectatedName, suffix, safePlaqueW,
			[minPlaqueFont](std::string_view s) { return minPlaqueFont ? minPlaqueFont->StringWidth(s) : 0; });
	}
	else
	{
		model.modalTitle = app.GetString("RELAY_HEX_OVERVIEW_TITLE", "Hex & Affix Overview");
	}

	if (model.spectateUnavailable)
		return model;

	// -------------------------------------------------------------------------
	// Tab 0: Ally Hexes (merged by (def->id, quality), sorted Prismatic > Gold > Silver)
	// -------------------------------------------------------------------------
	std::span<const RelayPerkState::HeldPerk> heldSpan;
	if (app.mRelay && targetMember && (model.isSpectating || memberId != 0))
	{
		const auto& room = app.mRelay->GetRoom();
		if (room.coopRole == RelayCoop::Role::P2 && targetMember->seat == room.self &&
			app.mRelay->CoopHud() && app.mRelay->CoopHud()->heldAugments)
		{
			heldSpan = *app.mRelay->CoopHud()->heldAugments;
		}
		else if (model.isSpectating && targetMember->heldAugments.HeldPerks().empty() &&
			!app.mRelay->HasSyncV2SpectatorView() && app.mRelay->SpectatorSnapshot())
		{
			heldSpan = RelaySpectatorView::HeldPerks(*app.mRelay->SpectatorSnapshot());
		}
		else
		{
			heldSpan = targetMember->heldAugments.HeldPerks();
		}
	}
	else if (!model.isSpectating)
	{
		heldSpan = app.GetRelayPerks().HeldPerks();
	}

	for (const auto& held : heldSpan)
	{
		if (!held.definition)
			continue;
		const auto& def = *held.definition;
		const int q = std::clamp(static_cast<int>(held.quality), 1, 3);
		const int lv = std::max(1, held.level);
		const std::string key = std::string(def.id) + "#" + std::to_string(q);

		auto it = std::ranges::find_if(model.allyCards, [&](const OverviewCardItem& c) { return c.id == key; });
		if (it != model.allyCards.end())
		{
			it->stacks += lv;
			it->fromTransmutation = it->fromTransmutation || held.fromTransmutation;
		}
		else
		{
			OverviewCardItem item;
			item.id = key;
			item.title = RelayPerkTitle(&app, def, held.quality, false);
			item.fullDesc = RelayPerkDescription(&app, def, held.quality);
			item.shortSummary = item.fullDesc;
			item.quality = q;
			item.stacks = lv;
			item.plantIconSeed = !def.plants.empty() ? def.plants[0] : SEED_NONE;
			item.family = def.family;
			item.fromTransmutation = held.fromTransmutation;
			item.isEnemy = false;
			model.allyCards.push_back(std::move(item));
		}
		model.allyTotalStacks += lv;
	}

	std::stable_sort(model.allyCards.begin(), model.allyCards.end(), [](const OverviewCardItem& a, const OverviewCardItem& b) {
		if (a.quality != b.quality)
			return a.quality > b.quality;
		const int catA = a.plantIconSeed != SEED_NONE ? 0 : (a.family != PlantFamily::None ? 1 : 2);
		const int catB = b.plantIconSeed != SEED_NONE ? 0 : (b.family != PlantFamily::None ? 1 : 2);
		if (catA != catB)
			return catA < catB;
		return a.stacks > b.stacks;
	});

	// -------------------------------------------------------------------------
	// Tab 1: Enemy & Corruption (unified Team Voted + Team Pact + Personal Pollution)
	// -------------------------------------------------------------------------
	struct EnemyAccum
	{
		std::string id;
		std::string title;
		std::string desc;
		int maxTier = 1;
		int stacks = 0;
		bool srcTeam = false;
		bool srcPollution = false;
		bool srcPact = false;
		const PersonalCorruptionAffixDef* affix = nullptr;
		int enemyHexIdx = -1;
		bool isMechanism = false;
		int sumLinear = 0;
		std::vector<int> multBps;
	};
	std::vector<EnemyAccum> accums;

	auto findOrCreate = [&](std::string_view id) -> EnemyAccum& {
		for (auto& a : accums)
			if (a.id == id)
				return a;
		accums.push_back(EnemyAccum{std::string(id)});
		return accums.back();
	};

	// 1. Team Voted Enemy Hexes -> [Team]
	std::vector<EnemyHex> votedHexes;
	if (app.mAugmentTestActive)
		votedHexes = app.mAugmentTest.ActiveEnemyHexList();
	else if (app.mRelay)
		votedHexes = app.mRelay->GetRoom().activeEnemyHexes;

	for (EnemyHex hex : votedHexes)
	{
		if (IsEnemyHexRetired(hex))
			continue;
		const auto idx = static_cast<std::size_t>(hex);
		if (idx >= EnemyHexDefinitions.size())
			continue;
		const auto& def = EnemyHexDefinitions[idx];
		auto& a = findOrCreate(def.id);
		a.enemyHexIdx = static_cast<int>(idx);
		a.isMechanism = (idx >= 5);
		if (a.title.empty())
		{
			a.title = app.GetString(def.nameKey, def.name);
			a.desc = app.GetString(def.descriptionKey, def.description);
		}
		a.maxTier = std::max(a.maxTier, def.tier);
		a.stacks = a.isMechanism ? 1 : (a.stacks + 1);
		a.srcTeam = true;
	}

	auto addCorruptionEntry = [&](const PersonalCorruptionEntry& entry, bool isPact) {
		const int tier = std::clamp(entry.tier, 1, 3);
		if (const auto* affix = FindPersonalCorruptionAffix(entry.id))
		{
			auto& a = findOrCreate(affix->id);
			a.affix = affix;
			a.title = app.GetString(affix->nameKey, affix->name);
			a.maxTier = std::max(a.maxTier, tier);
			a.stacks += 1;
			if (isPact) a.srcPact = true;
			else a.srcPollution = true;
			const int val = affix->Value(tier);
			if (affix->IsMultiplicativeBp())
			{
				a.multBps.push_back(val * 100);
				a.desc = FormatAffixDescBp(app, *affix, val * 100);
			}
			else
			{
				a.sumLinear += val;
				a.desc = FormatAffixDesc(app, *affix, val);
			}
			return;
		}
		const int enemyIdx = FindEnemyHex(entry.id);
		if (enemyIdx >= 0 && enemyIdx < static_cast<int>(EnemyHexDefinitions.size()))
		{
			const auto hex = static_cast<EnemyHex>(enemyIdx);
			if (IsEnemyHexRetired(hex))
				return;
			const auto& def = EnemyHexDefinitions[static_cast<std::size_t>(enemyIdx)];
			auto& a = findOrCreate(def.id);
			a.enemyHexIdx = enemyIdx;
			a.isMechanism = (enemyIdx >= 5);
			a.title = app.GetString(def.nameKey, def.name);
			a.desc = app.GetString(def.descriptionKey, def.description);
			a.maxTier = std::max(a.maxTier, std::max(def.tier, tier));
			a.stacks = a.isMechanism ? 1 : (a.stacks + 1);
			if (isPact) a.srcPact = true;
			else a.srcPollution = true;
		}
	};

	// 2. Team Pacts + Personal Corruptions
	if (app.mAugmentTestActive)
	{
		for (const auto& rec : app.mAugmentTest.pickedCorruptionHistory)
			addCorruptionEntry(rec.entry, rec.isPact);
		// Include manually toggled personalCorruptionTiers in AugmentTest sandbox
		for (std::size_t i = 0; i < PersonalCorruptionAffixDefinitions.size(); ++i)
		{
			const int tier = app.mAugmentTest.personalCorruptionTiers[i];
			if (tier <= 0)
				continue;
			if (tier == 3 && app.mAugmentTest.draftScoreMode && i < ScoreTraits.size())
			{
				const EnemyHex trait = ScoreTraits[i];
				if (!IsEnemyHexRetired(trait))
					addCorruptionEntry({std::string(EnemyHexDefinitions[static_cast<std::size_t>(trait)].id), 3}, false);
			}
			else
			{
				addCorruptionEntry({std::string(PersonalCorruptionAffixDefinitions[i].id), tier}, false);
			}
		}
	}
	else if (app.mRelay && targetMember)
	{
		if (!targetMember->personalCorruptionEntries.empty())
		{
			// Server emits personal_corruptions followed by room.team_pact_stats.
			// Match recorded team pacts from the tail so each entry is tagged [Pact] or [Pollution].
			const auto& entries = targetMember->personalCorruptionEntries;
			std::vector<bool> isPactFlags(entries.size(), false);
			for (const auto& pactRec : app.mRelay->TeamPactRecords())
			{
				for (int idx = static_cast<int>(entries.size()) - 1; idx >= 0; --idx)
				{
					const auto u = static_cast<std::size_t>(idx);
					if (!isPactFlags[u] && entries[u].id == pactRec.entry.id && entries[u].tier == pactRec.entry.tier)
					{
						isPactFlags[u] = true;
						break;
					}
				}
			}
			for (std::size_t i = 0; i < entries.size(); ++i)
				addCorruptionEntry(entries[i], isPactFlags[i]);
		}
		else
		{
			// Fallback when PERSONAL_CORRUPTIONS token tail is absent (e.g. legacy snapshot)
			const auto& pc = targetMember->personalCorruption;
			const std::array<int, 9> vals = {
				pc.hpBonusPct, pc.armorBonusPct, pc.speedBonusPct, pc.biteBonusPct, pc.elemResistPct,
				targetMember->openingSunPenalty, targetMember->supplyShortagePenalty,
				pc.globalDrBp, pc.explosiveResistBp
			};
			for (std::size_t i = 0; i < vals.size(); ++i)
			{
				if (vals[i] <= 0)
					continue;
				const auto& def = PersonalCorruptionAffixDefinitions[i];
				auto& a = findOrCreate(def.id);
				a.affix = &def;
				a.title = app.GetString(def.nameKey, def.name);
				a.maxTier = 2;
				a.stacks += 1;
				a.srcPollution = true;
				if (def.IsMultiplicativeBp())
				{
					a.multBps.push_back(vals[i]);
					a.desc = FormatAffixDescBp(app, def, vals[i]);
				}
				else
				{
					a.sumLinear += vals[i];
					a.desc = FormatAffixDesc(app, def, vals[i]);
				}
			}
			for (EnemyHex trait : ScoreTraits)
			{
				if (!IsEnemyHexRetired(trait) && pc.HasPrismatic(trait))
				{
					const auto& def = EnemyHexDefinitions[static_cast<std::size_t>(trait)];
					const bool alreadyVoted = std::ranges::find(votedHexes, trait) != votedHexes.end();
					if (!alreadyVoted)
						addCorruptionEntry({std::string(def.id), 3}, false);
				}
			}
		}
	}

	for (const auto& a : accums)
	{
		OverviewCardItem item;
		item.id = a.id;
		item.title = a.title;
		item.quality = std::clamp(a.maxTier, 1, 3);
		item.stacks = std::max(1, a.stacks);
		item.isEnemy = true;
		item.srcTeam = a.srcTeam;
		item.srcPollution = a.srcPollution;
		item.srcPact = a.srcPact;
		item.fullDesc = a.desc;

		if (a.affix)
		{
			if (a.affix->IsMultiplicativeBp())
			{
				const int capBp = a.affix->CapBp();
				const int totalBp = ResolveMultiplicativeBp(a.multBps, capBp);
				const std::string curStr = FormatBpPercent(totalBp);
				const std::string capStr = FormatBpPercent(capBp);
				item.fullDesc = FormatAffixDescBp(app, *a.affix, totalBp);
				const bool capped = totalBp >= capBp;
				item.extraSummaryLine = std::vformat(
					app.GetString(capped ? "RELAY_HEX_OVERVIEW_TOTAL_CAPPED" : "RELAY_HEX_OVERVIEW_TOTAL_CAP",
						capped ? "Total: {} (Cap {} reached)" : "Total: {} (Cap {})"),
					std::make_format_args(curStr, capStr));
			}
			else
			{
				const std::ptrdiff_t affixIdx = a.affix - PersonalCorruptionAffixDefinitions.data();
				const int cap = a.affix->Cap();
				if (affixIdx >= 0 && affixIdx < 5)
				{
					const int localSub = std::min(a.sumLinear, cap);
					const int caliberATotal = std::clamp(model.stats.mZombieStats[static_cast<std::size_t>(affixIdx)], 0, cap);
					const bool isNeg = (affixIdx == 4);
					auto fmtPct = [isNeg](int v) { return isNeg ? std::format("-{}%", v) : std::format("+{}%", v); };
					item.fullDesc = FormatAffixDesc(app, *a.affix, localSub);
					const bool capped = (caliberATotal >= cap || a.sumLinear >= cap);
					const std::string subStr = fmtPct(localSub);
					const std::string totStr = fmtPct(caliberATotal);
					const std::string capStr = fmtPct(cap);
					if (caliberATotal != localSub)
					{
						item.extraSummaryLine = std::vformat(
							app.GetString(capped ? "RELAY_HEX_OVERVIEW_TOTAL_WITH_VOTE_CAPPED" : "RELAY_HEX_OVERVIEW_TOTAL_WITH_VOTE_CAP",
								capped ? "This affix: {} · Total w/ Team Vote: {} (Cap {} reached)"
									: "This affix: {} · Total w/ Team Vote: {} (Cap {})"),
							std::make_format_args(subStr, totStr, capStr));
					}
					else
					{
						item.extraSummaryLine = std::vformat(
							app.GetString(capped ? "RELAY_HEX_OVERVIEW_TOTAL_CAPPED" : "RELAY_HEX_OVERVIEW_TOTAL_CAP",
								capped ? "Total: {} (Cap {} reached)" : "Total: {} (Cap {})"),
							std::make_format_args(totStr, capStr));
					}
				}
				else
				{
					const int eff = std::min(a.sumLinear, cap);
					const bool isSun = (a.affix->id == "corrupt_opening_sun" || a.affix->id == "corrupt_supply_shortage");
					const bool isNeg = (a.affix->id == "corrupt_elem_resist");
					item.fullDesc = FormatAffixDesc(app, *a.affix, eff);
					const std::string curStr = isSun ? std::format("-{}", eff)
						: (isNeg ? std::format("-{}%", eff) : std::format("+{}%", eff));
					const std::string capStr = isSun ? std::format("-{}", cap)
						: (isNeg ? std::format("-{}%", cap) : std::format("+{}%", cap));
					const bool capped = a.sumLinear >= cap;
					item.extraSummaryLine = std::vformat(
						app.GetString(capped ? "RELAY_HEX_OVERVIEW_TOTAL_CAPPED" : "RELAY_HEX_OVERVIEW_TOTAL_CAP",
							capped ? "Total: {} (Cap {} reached)" : "Total: {} (Cap {})"),
						std::make_format_args(curStr, capStr));
				}
			}
		}
		else if (a.enemyHexIdx >= 0 && a.enemyHexIdx < 5)
		{
			const int cap = PersonalCorruptionAffixDefinitions[static_cast<std::size_t>(a.enemyHexIdx)].Cap();
			const int caliberATotal = std::clamp(model.stats.mZombieStats[static_cast<std::size_t>(a.enemyHexIdx)], 0, cap);
			const bool isNeg = (a.enemyHexIdx == 4);
			const std::string totStr = isNeg ? std::format("-{}%", caliberATotal) : std::format("+{}%", caliberATotal);
			const std::string capStr = isNeg ? std::format("-{}%", cap) : std::format("+{}%", cap);
			const bool capped = caliberATotal >= cap;
			item.extraSummaryLine = std::vformat(
				app.GetString(capped ? "RELAY_HEX_OVERVIEW_TOTAL_CAPPED" : "RELAY_HEX_OVERVIEW_TOTAL_CAP",
					capped ? "Total: {} (Cap {} reached)" : "Total: {} (Cap {})"),
				std::make_format_args(totStr, capStr));
		}
		item.shortSummary = item.fullDesc;
		model.enemyTotalStacks += item.stacks;
		model.enemyCards.push_back(std::move(item));
	}

	std::stable_sort(model.enemyCards.begin(), model.enemyCards.end(), [](const OverviewCardItem& a, const OverviewCardItem& b) {
		const int prioA = a.srcPact ? 0 : (a.srcTeam ? 1 : 2);
		const int prioB = b.srcPact ? 0 : (b.srcTeam ? 1 : 2);
		if (prioA != prioB)
			return prioA < prioB;
		if (a.quality != b.quality)
			return a.quality > b.quality;
		return a.stacks > b.stacks;
	});

	return model;
}

OverviewLayout ComputeLayout(const RelayDraftUi::HexDraftStatsState& stats)
{
	OverviewLayout l;
	l.visibleLeftX = stats.mVisibleLeftX;
	l.visibleRightX = stats.mVisibleRightX;

	// Exact same central modal frame as ComputeHexDraftLayout (664x514 at y=44)
	// so 16:9 left/right Ally & Zombie stat wings align 100% identically!
	const auto hexRef = RelayDraftUi::ComputeHexDraftLayout(BOARD_WIDTH, 3);
	l.panel = hexRef.panel;
	l.titleBox = hexRef.titleBox;

	// Top-right X close button inside the header (never overlapping titleBox or outer rim)
	l.closeBtn = {l.panel.Right() - 48, l.titleBox.y + 1, 26, 26};
	l.closeHitBtn = {l.closeBtn.x - 4, l.closeBtn.y - 4, l.closeBtn.w + 8, l.closeBtn.h + 8};

	constexpr int padX = 24;
	const int innerX = l.panel.x + padX;
	const int innerW = l.panel.w - padX * 2; // 616px

	// Dual Tab bar directly under the top gold plaque
	l.tabBar = {innerX, l.panel.y + 60, innerW, 30};
	constexpr int tabW = 166;
	constexpr int tabGap = 8;
	l.tabAllyBtn = {l.tabBar.x, l.tabBar.y, tabW, l.tabBar.h};
	l.tabEnemyBtn = {l.tabAllyBtn.Right() + tabGap, l.tabBar.y, tabW, l.tabBar.h};
	l.spectateBadge = {l.tabBar.Right() - 84, l.tabBar.y + 4, 84, 22};

	// Compute shared wings relative to modalPanel & narrow subtitle trough
	l.narrowSubtitleBar = {innerX, l.tabBar.Bottom() + 5, innerW, 28};
	l.wings = RelayDraftUi::ComputeStatWingsForModal(
		l.panel,
		l.narrowSubtitleBar,
		stats.mVisibleLeftX,
		stats.mVisibleRightX,
		stats.mTopSafeY,
		stats.mBottomSafeY,
		16,
		16);
	l.showNarrowSubtitle = !l.wings.expanded;

	const int bodyTop = l.showNarrowSubtitle ? (l.narrowSubtitleBar.Bottom() + 6) : (l.tabBar.Bottom() + 6);
	const int bodyBottom = l.panel.Bottom() - 20;
	const int availH = std::max(180, bodyBottom - bodyTop);
	constexpr int splitGap = 6;

	// ~65% grid, ~32% fixed detail reading trough
	const int gridH = (availH - splitGap) * 65 / 100;
	const int detailH = std::max(96, availH - splitGap - gridH);

	l.gridBox = {innerX, bodyTop, innerW, gridH};
	l.gridScrollTrack = {l.gridBox.Right() - 8, l.gridBox.y + 6, 4, std::max(20, l.gridBox.h - 12)};
	l.detailBox = {innerX, l.gridBox.Bottom() + splitGap, innerW, detailH};
	l.detailHeaderBox = {l.detailBox.x + 12, l.detailBox.y + 6, l.detailBox.w - 24, 22};
	l.detailBodyBox = {l.detailBox.x + 12, l.detailHeaderBox.Bottom() + 4, l.detailBox.w - 24,
		std::max(36, l.detailBox.Bottom() - l.detailHeaderBox.Bottom() - 10)};
	l.dimOverlayBox = {l.panel.x + 14, bodyTop - 2, l.panel.w - 28, bodyBottom - bodyTop + 6};

	l.cardCols = 2;
	l.gridPadX = 8;
	l.gridPadY = 6;
	l.cardGapX = 8;
	l.cardGapY = 6;
	constexpr int scrollReserve = 10;
	l.cardW = (l.gridBox.w - l.gridPadX * 2 - l.cardGapX - scrollReserve) / 2;
	l.cardH = 54;
	return l;
}

const std::vector<OverviewCardItem>& ActiveCards(const OverviewDataModel& model)
{
	return State().activeTab == 0 ? model.allyCards : model.enemyCards;
}

int ComputeGridContentHeight(const OverviewLayout& l, int count)
{
	if (count <= 0)
		return 0;
	const int rows = (count + l.cardCols - 1) / l.cardCols;
	return l.gridPadY * 2 + rows * l.cardH + std::max(0, rows - 1) * l.cardGapY;
}

int ComputeGridMaxScroll(const OverviewLayout& l, int count)
{
	return std::max(0, ComputeGridContentHeight(l, count) - l.gridBox.h);
}

Box CardRectInGrid(const OverviewLayout& l, int index, int scrollY)
{
	const int row = index / l.cardCols;
	const int col = index % l.cardCols;
	const int x = l.gridBox.x + l.gridPadX + col * (l.cardW + l.cardGapX);
	const int y = l.gridBox.y + l.gridPadY + row * (l.cardH + l.cardGapY) - scrollY;
	return {x, y, l.cardW, l.cardH};
}

int HitTestCardInGrid(const OverviewLayout& l, int count, int scrollY, int x, int y)
{
	if (!l.gridBox.Contains(x, y))
		return -1;
	for (int i = 0; i < count; ++i)
	{
		if (CardRectInGrid(l, i, scrollY).Contains(x, y))
			return i;
	}
	return -1;
}

constexpr int kDetailTextPadRight = 10;

int ComputeDetailContentHeight(const OverviewCardItem& item, const Box& bodyBox)
{
	Sexy::_Font* font = HudFont(13);
	const int lineH = std::max(16, font->GetLineSpacing() - 1);
	const auto lines = RelaySlateUi::WrapTextForFont(item.fullDesc, font, std::max(40, bodyBox.w - kDetailTextPadRight));
	int totalH = static_cast<int>(lines.size()) * lineH;
	if (!item.extraSummaryLine.empty())
		totalH += 4 + lineH;
	return totalH;
}

void DrawGeometricQualityEmblem(Sexy::Graphics* g, const Box& slot, bool isEnemy, int quality, double timeSec)
{
	const int cx = slot.x + slot.w / 2;
	const int cy = slot.y + slot.h / 2;
	const Sexy::Color bg = isEnemy ? Sexy::Color(46, 18, 30, 235) : Sexy::Color(22, 32, 46, 235);
	const Sexy::Color border = isEnemy
		? (quality >= 3 ? Sexy::Color(208, 152, 255) : Sexy::Color(224, 96, 132))
		: (quality >= 3 ? Sexy::Color(214, 170, 255)
			: quality == 2 ? Sexy::Color(245, 215, 110) : Sexy::Color(176, 194, 214));
	RelayDraftUi::DrawSlateBeveledBox(g, slot, 3, bg, border, 1, true);
	if (!isEnemy && quality >= 3)
		RelayDraftUi::DrawSlatePrismaticBorder(g, slot, 1, timeSec, 220);

	// Faceted diamond crystal in center
	const int r = std::min(slot.w, slot.h) / 3;
	const Sexy::Color inner = isEnemy
		? (quality >= 3 ? Sexy::Color(196, 118, 255, 220) : Sexy::Color(232, 84, 122, 220))
		: (quality >= 3 ? Sexy::Color(168, 224, 255, 230)
			: quality == 2 ? Sexy::Color(245, 215, 110, 230) : Sexy::Color(192, 210, 230, 220));
	for (int dy = -r; dy <= r; ++dy)
	{
		const int half = r - std::abs(dy);
		g->SetColor(dy < 0 ? inner : Sexy::Color(inner.mRed * 3 / 4, inner.mGreen * 3 / 4, inner.mBlue * 3 / 4, inner.mAlpha));
		g->FillRect(cx - half, cy + dy, half * 2 + 1, 1);
	}
	// Specular core highlight
	g->SetColor(Sexy::Color(255, 255, 255, 160));
	g->FillRect(cx - 2, cy - r / 2, 4, 2);
}

void DrawPlantMiniIcon(Sexy::Graphics* g, const Box& slot, SeedType seed)
{
	RelayDraftUi::DrawSlateBeveledBox(g, slot, 2, Sexy::Color(20, 30, 44, 235), Sexy::Color(198, 170, 96, 220), 1, true);
	Sexy::Graphics pg(*g);
	pg.PushState();
	pg.ClipRect(slot.x + 2, slot.y + 2, std::max(1, slot.w - 4), std::max(1, slot.h - 4));
	const float sx = static_cast<float>(slot.w - 4) / 50.0f;
	const float sy = static_cast<float>(slot.h - 4) / 70.0f;
	pg.SetScale(sx, sy, static_cast<float>(slot.x + 2), static_cast<float>(slot.y + 2));
	DrawSeedPacket(&pg, static_cast<float>(slot.x + 2), static_cast<float>(slot.y + 2),
		seed, SEED_NONE, 0.0f, 255, false, false, 0, -1, false, false, false);
	pg.PopState();
}

int DrawPillRight(Sexy::Graphics* g, int rightX, int y, int h, const std::string& text,
	Sexy::_Font* font, const Sexy::Color& bg, const Sexy::Color& border, const Sexy::Color& textCol)
{
	const int w = std::max(26, font->StringWidth(text) + 10);
	const Box box{rightX - w, y, w, h};
	RelayDraftUi::DrawSlateBeveledBox(g, box, 2, bg, border, 1, false);
	RelaySlateUi::DrawTextClipped(g, text, font, textCol, {box.x + 2, box.y, box.w - 4, box.h}, DS_ALIGN_CENTER);
	return box.x - 4;
}

int DrawPillLeftClamped(Sexy::Graphics* g, int leftX, int y, int h, int maxRight, const std::string& text,
	Sexy::_Font* font, const Sexy::Color& bg, const Sexy::Color& border, const Sexy::Color& textCol)
{
	const int avail = maxRight - leftX;
	if (avail < 24)
		return leftX;
	const int idealW = std::max(28, font->StringWidth(text) + 12);
	const int w = std::min(idealW, avail);
	const Box box{leftX, y, w, h};
	RelayDraftUi::DrawSlateBeveledBox(g, box, 2, bg, border, 1, false);
	const std::string drawn = TruncateSingleLine(text, font, std::max(8, box.w - 4));
	RelaySlateUi::DrawTextClipped(g, drawn, font, textCol, {box.x + 2, box.y, box.w - 4, box.h}, DS_ALIGN_CENTER);
	return box.Right() + 5;
}

void DrawOverviewCard(
	Sexy::Graphics* g,
	LawnApp& app,
	const Box& cardBox,
	const OverviewCardItem& item,
	bool selected,
	bool hovered,
	double timeSec)
{
	const Sexy::Color bg = item.isEnemy
		? (selected ? Sexy::Color(58, 24, 38, 246) : hovered ? Sexy::Color(48, 22, 34, 240) : Sexy::Color(36, 18, 28, 234))
		: (selected ? Sexy::Color(38, 52, 74, 248) : hovered ? Sexy::Color(32, 44, 64, 242) : Sexy::Color(24, 33, 48, 236));

	const Sexy::Color tierBorder = item.isEnemy
		? (item.srcPact ? Sexy::Color(242, 92, 134)
			: item.quality >= 3 ? Sexy::Color(196, 146, 255) : Sexy::Color(186, 86, 114))
		: (item.quality >= 3 ? Sexy::Color(214, 174, 255)
			: item.quality == 2 ? Sexy::Color(235, 198, 96) : Sexy::Color(162, 182, 204));

	const Sexy::Color border = selected ? Sexy::Color(245, 215, 110) : tierBorder;
	RelayDraftUi::DrawSlateBeveledBox(g, cardBox, 3, bg, border, selected ? 2 : 1, false);
	if (!selected && !item.isEnemy && item.quality >= 3)
		RelayDraftUi::DrawSlatePrismaticBorder(g, cardBox, hovered ? 2 : 1, timeSec, 235);

	// Left icon slot (native plant mini-card for plant-exclusive hexes, geometric emblem otherwise)
	const Box iconBox{cardBox.x + 6, cardBox.y + 6, 34, 42};
	if (!item.isEnemy && item.plantIconSeed != SEED_NONE)
		DrawPlantMiniIcon(g, iconBox, item.plantIconSeed);
	else
		DrawGeometricQualityEmblem(g, iconBox, item.isEnemy, item.quality, timeSec);

	const int textX = iconBox.Right() + 7;
	const int topY = cardBox.y + 5;
	int rightEdge = cardBox.Right() - 6;
	Sexy::_Font* badgeFont = HudFont(10);

	// Top-right stack badge (xN when stacks > 1)
	if (item.stacks > 1)
	{
		const std::string stackStr = std::vformat(
			app.GetString("RELAY_HEX_OVERVIEW_STACKS", "x{}"),
			std::make_format_args(item.stacks));
		rightEdge = DrawPillRight(g, rightEdge, topY + 1, 17, stackStr, badgeFont,
			Sexy::Color(58, 46, 20, 240), Sexy::Color(245, 215, 110), Sexy::Color(245, 215, 110));
	}

	// Source pills on Enemy & Corruption tab ([Team] / [Pollution] / [Pact])
	if (item.isEnemy)
	{
		if (item.srcPact)
		{
			rightEdge = DrawPillRight(g, rightEdge, topY + 1, 17,
				app.GetString("RELAY_HEX_OVERVIEW_SRC_PACT", "Pact"), badgeFont,
				Sexy::Color(86, 22, 46, 242), Sexy::Color(255, 118, 152), Sexy::Color(255, 218, 228));
		}
		if (item.srcPollution)
		{
			rightEdge = DrawPillRight(g, rightEdge, topY + 1, 17,
				app.GetString("RELAY_HEX_OVERVIEW_SRC_POLLUTION", "Corrupt"), badgeFont,
				Sexy::Color(68, 22, 34, 240), Sexy::Color(216, 92, 120), Sexy::Color(246, 192, 206));
		}
		if (item.srcTeam)
		{
			rightEdge = DrawPillRight(g, rightEdge, topY + 1, 17,
				app.GetString("RELAY_HEX_OVERVIEW_SRC_TEAM", "Team"), badgeFont,
				Sexy::Color(54, 42, 26, 240), Sexy::Color(222, 174, 84), Sexy::Color(245, 215, 110));
		}
	}

	// Card title (upright zh-CN-font, ellipsis-safe)
	Sexy::_Font* titleFont = HudFont(13);
	const int titleMaxW = std::max(24, rightEdge - textX - 2);
	const std::string titleClip = TruncateSingleLine(item.title, titleFont, titleMaxW);
	const Sexy::Color titleCol = selected ? Sexy::Color(245, 215, 110)
		: item.isEnemy ? Sexy::Color(248, 218, 226)
		: (item.quality >= 3 ? Sexy::Color(232, 214, 255)
			: item.quality == 2 ? Sexy::Color(245, 215, 110) : Sexy::Color(230, 236, 245));
	RelaySlateUi::DrawTextClipped(g, titleClip, titleFont, titleCol, {textX, topY, titleMaxW, 20}, DS_ALIGN_LEFT);

	// 1-line compact summary (strictly single-line ellipsis-truncated)
	Sexy::_Font* sumFont = HudFont(11);
	const int sumMaxW = std::max(24, cardBox.Right() - 8 - textX);
	const std::string sumClip = TruncateSingleLine(item.shortSummary, sumFont, sumMaxW);
	RelaySlateUi::DrawTextClipped(g, sumClip, sumFont, Sexy::Color(186, 198, 216),
		{textX, cardBox.y + 29, sumMaxW, 18}, DS_ALIGN_LEFT);
}

void DrawDetailTrough(
	Sexy::Graphics* g,
	LawnApp& app,
	const OverviewLayout& l,
	const OverviewDataModel& model,
	int activeIdx)
{
	RelayDraftUi::DrawSlateBeveledBox(g, l.detailBox, 3, Sexy::Color(16, 22, 32, 242), Sexy::Color(96, 112, 138, 210), 1, true);

	const auto& cards = ActiveCards(model);
	if (cards.empty() || activeIdx < 0 || activeIdx >= static_cast<int>(cards.size()))
	{
		const std::string hint = model.spectateUnavailable
			? app.GetString("RELAY_HEX_OVERVIEW_SPECTATE_UNAVAIL", "Teammate hex data is not synced in this spectator view.")
			: app.GetString("RELAY_HEX_OVERVIEW_DETAIL_EMPTY", "Hover or tap a card above to inspect its full effect.");
		RelaySlateUi::DrawTextClipped(g, hint, HudFont(13), Sexy::Color(148, 162, 182), l.detailBox, DS_ALIGN_CENTER);
		return;
	}

	const auto& item = cards[static_cast<std::size_t>(activeIdx)];
	Sexy::_Font* headFont = HudFont(14);
	Sexy::_Font* pillFont = HudFont(10);
	Sexy::_Font* bodyFont = HudFont(13);

	// Header row: Name + Quality / Source / Stack / Family pills (strictly clamped to detailHeaderBox.Right())
	const int headerRight = l.detailHeaderBox.Right();
	const int nameW = std::min(l.detailHeaderBox.w / 2 + 40, headFont->StringWidth(item.title) + 8);
	const std::string headerTitle = TruncateSingleLine(item.title, headFont, std::max(24, nameW));
	RelaySlateUi::DrawTextClipped(g, headerTitle, headFont, Sexy::Color(245, 215, 110),
		{l.detailHeaderBox.x, l.detailHeaderBox.y, nameW, l.detailHeaderBox.h}, DS_ALIGN_LEFT);

	int px = l.detailHeaderBox.x + nameW + 6;
	const int py = l.detailHeaderBox.y + 2;
	if (!item.isEnemy)
	{
		const std::string qLabel = RelayQualityLabel(&app, static_cast<RelayPerkQuality>(item.quality));
		const Sexy::Color qBorder = item.quality >= 3 ? Sexy::Color(206, 164, 255)
			: item.quality == 2 ? Sexy::Color(245, 215, 110) : Sexy::Color(172, 190, 212);
		px = DrawPillLeftClamped(g, px, py, 18, headerRight, qLabel, pillFont, Sexy::Color(30, 40, 56, 235), qBorder, qBorder);
		if (item.plantIconSeed != SEED_NONE)
		{
			px = DrawPillLeftClamped(g, px, py, 18, headerRight, app.GetString("RELAY_HEX_OVERVIEW_EXCLUSIVE", "Plant Exclusive"),
				pillFont, Sexy::Color(28, 48, 42, 235), Sexy::Color(112, 214, 168), Sexy::Color(186, 242, 214));
		}
		else if (item.family != PlantFamily::None)
		{
			const char* fk = item.family == PlantFamily::Pea ? "RELAY_HEX_OVERVIEW_FAMILY_PEA"
				: item.family == PlantFamily::Lobber ? "RELAY_HEX_OVERVIEW_FAMILY_LOBBER"
				: "RELAY_HEX_OVERVIEW_FAMILY_MUSHROOM";
			const char* fb = item.family == PlantFamily::Pea ? "Pea Family"
				: item.family == PlantFamily::Lobber ? "Lobber Family" : "Mushroom Family";
			px = DrawPillLeftClamped(g, px, py, 18, headerRight, app.GetString(fk, fb),
				pillFont, Sexy::Color(32, 44, 62, 235), Sexy::Color(126, 192, 236), Sexy::Color(206, 234, 252));
		}
		if (item.fromTransmutation)
		{
			px = DrawPillLeftClamped(g, px, py, 18, headerRight, app.GetString("RELAY_TRANSMUTATION_MARK", "(Transmuted)"),
				pillFont, Sexy::Color(48, 30, 64, 235), Sexy::Color(206, 156, 255), Sexy::Color(232, 206, 255));
		}
	}
	else
	{
		if (item.srcTeam)
			px = DrawPillLeftClamped(g, px, py, 18, headerRight, app.GetString("RELAY_HEX_OVERVIEW_SRC_TEAM", "Team"),
				pillFont, Sexy::Color(54, 42, 26, 240), Sexy::Color(222, 174, 84), Sexy::Color(245, 215, 110));
		if (item.srcPact)
			px = DrawPillLeftClamped(g, px, py, 18, headerRight, app.GetString("RELAY_HEX_OVERVIEW_SRC_PACT", "Pact"),
				pillFont, Sexy::Color(86, 22, 46, 242), Sexy::Color(255, 118, 152), Sexy::Color(255, 218, 228));
		if (item.srcPollution)
			px = DrawPillLeftClamped(g, px, py, 18, headerRight, app.GetString("RELAY_HEX_OVERVIEW_SRC_POLLUTION", "Corrupt"),
				pillFont, Sexy::Color(68, 22, 34, 240), Sexy::Color(216, 92, 120), Sexy::Color(246, 192, 206));
	}
	if (item.stacks > 1)
	{
		const std::string stackStr = std::vformat(
			app.GetString("RELAY_HEX_OVERVIEW_STACKS", "x{}"),
			std::make_format_args(item.stacks));
		DrawPillLeftClamped(g, px, py, 18, headerRight, stackStr, pillFont,
			Sexy::Color(58, 46, 20, 240), Sexy::Color(245, 215, 110), Sexy::Color(245, 215, 110));
	}

	// Thin divider under header
	g->SetColor(Sexy::Color(92, 108, 134, 115));
	g->FillRect(l.detailHeaderBox.x, l.detailHeaderBox.Bottom() + 1, l.detailHeaderBox.w, 1);

	// Clipped scrollable body description
	const int contentH = ComputeDetailContentHeight(item, l.detailBodyBox);
	const int maxDetailScroll = std::max(0, contentH - l.detailBodyBox.h);
	State().detailScrollY = std::clamp(State().detailScrollY, 0, maxDetailScroll);

	const int textW = std::max(40, l.detailBodyBox.w - kDetailTextPadRight);
	const int lineH = std::max(16, bodyFont->GetLineSpacing() - 1);
	const auto lines = RelaySlateUi::WrapTextForFont(item.fullDesc, bodyFont, textW);

	Sexy::Graphics dg(*g);
	dg.PushState();
	dg.ClipRect(l.detailBodyBox.x, l.detailBodyBox.y, l.detailBodyBox.w, l.detailBodyBox.h);
	int cy = l.detailBodyBox.y - State().detailScrollY;
	for (const auto& line : lines)
	{
		if (cy + lineH >= l.detailBodyBox.y && cy <= l.detailBodyBox.Bottom())
			RelaySlateUi::DrawTextClipped(&dg, line, bodyFont, Sexy::Color(230, 236, 245), {l.detailBodyBox.x, cy, textW, lineH}, DS_ALIGN_LEFT);
		cy += lineH;
	}
	if (!item.extraSummaryLine.empty())
	{
		cy += 4;
		if (cy + lineH >= l.detailBodyBox.y && cy <= l.detailBodyBox.Bottom())
			RelaySlateUi::DrawTextClipped(&dg, item.extraSummaryLine, bodyFont, Sexy::Color(245, 215, 110),
				{l.detailBodyBox.x, cy, textW, lineH}, DS_ALIGN_LEFT);
	}
	dg.PopState();

	// Slim scrollbar if detail text overflows
	if (maxDetailScroll > 0)
	{
		const int tx = l.detailBodyBox.Right() - 4;
		const int ty = l.detailBodyBox.y + 2;
		const int th = std::max(16, l.detailBodyBox.h - 4);
		g->SetColor(Sexy::Color(40, 50, 68, 175));
		g->FillRect(tx, ty, 3, th);
		const int thumbH = std::max(14, th * l.detailBodyBox.h / std::max(1, contentH));
		const int thumbY = ty + (th - thumbH) * State().detailScrollY / std::max(1, maxDetailScroll);
		g->SetColor(Sexy::Color(245, 215, 110, 210));
		g->FillRect(tx, thumbY, 3, thumbH);
	}
}

void ClampSelectionAndScroll(const OverviewLayout& l, const OverviewDataModel& model)
{
	auto& st = State();
	const auto& cards = ActiveCards(model);
	const int count = static_cast<int>(cards.size());
	if (count <= 0)
	{
		st.selectedIndex = -1;
		st.hoveredIndex = -1;
		st.selectionLocked = false;
		st.gridScrollY = 0;
		st.detailScrollY = 0;
		return;
	}
	if (st.selectedIndex < 0 || st.selectedIndex >= count)
	{
		st.selectedIndex = 0;
		st.detailScrollY = 0;
	}
	if (st.hoveredIndex >= count)
		st.hoveredIndex = -1;
	const int maxScroll = ComputeGridMaxScroll(l, count);
	st.gridScrollY = std::clamp(st.gridScrollY, 0, maxScroll);
}

bool PointInsideOverviewChrome(const OverviewLayout& l, int x, int y)
{
	if (l.panel.Contains(x, y))
		return true;
	if (l.wings.expanded && (l.wings.leftWing.Contains(x, y) || l.wings.rightWing.Contains(x, y)))
		return true;
	if (!l.wings.expanded)
	{
		if (l.wings.leftToggleHitBtn.Contains(x, y) || l.wings.rightToggleHitBtn.Contains(x, y))
			return true;
		if (State().openCollapsedWing == 1 && l.wings.leftWing.Contains(x, y))
			return true;
		if (State().openCollapsedWing == 2 && l.wings.rightWing.Contains(x, y))
			return true;
	}
	return false;
}
} // namespace

void ResetOnOpen(uint64_t memberId)
{
	auto& st = State();
	st = {};
	st.lastMemberId = memberId;
}

void CloseCleanup()
{
	auto& st = State();
	st.openCollapsedWing = 0;
	st.pointerDown = false;
	st.dragging = false;
	st.hoveredIndex = -1;
	st.pressedCardIdx = -1;
}

bool IsNarrowStatDrawerOpen()
{
	return State().openCollapsedWing != 0;
}

void CloseNarrowStatDrawer()
{
	State().openCollapsedWing = 0;
}

void Draw(LawnApp& app, const Board* board, Sexy::Graphics* g, int mouseX, int mouseY, uint64_t memberId)
{
	if (!g)
		return;
	Sexy::Graphics hudGraphics(*g);
	std::optional<Sexy::GLInterface::ScopedScreenClip> hudClip;
	if (auto* display = app.mGLInterface.get(); display && display->HasPanoramicViewport() &&
		g->mDestImage == display->GetScreenImage())
	{
		hudClip.emplace(*display, nullptr);
		hudGraphics.mClipRect = display->GetLogicalViewport();
		g = &hudGraphics;
	}
	SyncTargetState(app, memberId);
	const OverviewDataModel model = BuildOverviewData(app, board, memberId);
	const OverviewLayout l = ComputeLayout(model.stats);
	ClampSelectionAndScroll(l, model);

	const double timeSec = static_cast<double>(SDL_GetTicks()) / 1000.0;
	auto& st = State();

	// 1. Full-viewport translucent dark backdrop scrim (strictly Layer 4 over all HUD)
	g->SetColor(Sexy::Color(6, 10, 18, 168));
	g->FillFullScreenRect(Sexy::Rect(0, 0, BOARD_WIDTH, BOARD_HEIGHT));

	// 2. Central hand-painted draft_panel_frame.png + engraved title
	RelayDraftUi::DrawDraftModalShell(g, l.panel, l.titleBox, model.modalTitle, &app);

	// 3. Top-right X close button
	const bool closeHover = l.closeHitBtn.Contains(mouseX, mouseY);
	RelayDraftUi::DrawSlateBeveledBox(g, l.closeBtn, 3,
		closeHover ? Sexy::Color(92, 34, 46, 248) : Sexy::Color(34, 44, 62, 238),
		closeHover ? Sexy::Color(255, 138, 152) : Sexy::Color(186, 156, 84), 1, false);
	RelaySlateUi::DrawTextClipped(g, "\xC3\x97", HudFont(16), // "×"
		closeHover ? Sexy::Color(255, 224, 228) : Sexy::Color(245, 215, 110),
		l.closeBtn, DS_ALIGN_CENTER);

	// 4. Dual Tab bar
	const std::string allyTabText = std::vformat(
		app.GetString("RELAY_HEX_OVERVIEW_TAB_ALLY", "Ally Hexes ({})"),
		std::make_format_args(model.allyTotalStacks));
	const std::string enemyTabText = std::vformat(
		app.GetString("RELAY_HEX_OVERVIEW_TAB_ENEMY", "Enemy & Corrupt ({})"),
		std::make_format_args(model.enemyTotalStacks));

	const bool allyActive = (st.activeTab == 0);
	const bool enemyActive = (st.activeTab == 1);
	const bool allyHover = l.tabAllyBtn.Contains(mouseX, mouseY);
	const bool enemyHover = l.tabEnemyBtn.Contains(mouseX, mouseY);

	RelayDraftUi::DrawSlateBeveledBox(g, l.tabAllyBtn, 3,
		allyActive ? Sexy::Color(46, 58, 80, 248) : (allyHover ? Sexy::Color(34, 44, 62, 242) : Sexy::Color(22, 30, 44, 234)),
		allyActive ? Sexy::Color(245, 215, 110) : Sexy::Color(98, 116, 144),
		allyActive ? 2 : 1, !allyActive);
	RelaySlateUi::DrawTextClipped(g, allyTabText, HudFont(13),
		allyActive ? Sexy::Color(245, 215, 110) : Sexy::Color(196, 208, 224),
		{l.tabAllyBtn.x + 6, l.tabAllyBtn.y, l.tabAllyBtn.w - 12, l.tabAllyBtn.h}, DS_ALIGN_CENTER);

	RelayDraftUi::DrawSlateBeveledBox(g, l.tabEnemyBtn, 3,
		enemyActive ? Sexy::Color(72, 26, 44, 248) : (enemyHover ? Sexy::Color(52, 24, 38, 242) : Sexy::Color(32, 18, 28, 234)),
		enemyActive ? Sexy::Color(242, 109, 154) : Sexy::Color(126, 70, 92),
		enemyActive ? 2 : 1, !enemyActive);
	RelaySlateUi::DrawTextClipped(g, enemyTabText, HudFont(13),
		enemyActive ? Sexy::Color(255, 198, 212) : Sexy::Color(204, 178, 188),
		{l.tabEnemyBtn.x + 6, l.tabEnemyBtn.y, l.tabEnemyBtn.w - 12, l.tabEnemyBtn.h}, DS_ALIGN_CENTER);

	if (model.isSpectating)
	{
		RelayDraftUi::DrawSlateBeveledBox(g, l.spectateBadge, 2,
			Sexy::Color(26, 38, 56, 232), Sexy::Color(102, 168, 220, 210), 1, false);
		RelaySlateUi::DrawTextClipped(g, app.GetString("RELAY_HEX_OVERVIEW_SPECTATE_TAG", "Spectating"),
			HudFont(11), Sexy::Color(172, 220, 255), l.spectateBadge, DS_ALIGN_CENTER);
	}

	// 4b. Narrow 4:3 internal subtitle dark trough (holds centered [Ally Stats] / [Zombie Stats])
	if (l.showNarrowSubtitle)
	{
		RelayDraftUi::DrawSlateBeveledBox(g, l.narrowSubtitleBar, 2,
			Sexy::Color(16, 22, 34, 232), Sexy::Color(84, 100, 126, 195), 1, true);
	}

	// 5. Middle 2-column scrollable card grid
	RelayDraftUi::DrawSlateBeveledBox(g, l.gridBox, 3,
		Sexy::Color(14, 20, 30, 236), Sexy::Color(86, 102, 128, 195), 1, true);

	const auto& cards = ActiveCards(model);
	const int count = static_cast<int>(cards.size());
	const int activeDetailIdx = (!st.selectionLocked && st.hoveredIndex >= 0 && st.hoveredIndex < count)
		? st.hoveredIndex : st.selectedIndex;

	if (count == 0)
	{
		const std::string emptyMsg = model.spectateUnavailable
			? app.GetString("RELAY_HEX_OVERVIEW_SPECTATE_UNAVAIL", "Teammate hex data is not synced in this spectator view.")
			: (st.activeTab == 0
				? app.GetString("RELAY_HEX_OVERVIEW_EMPTY_ALLY", "No hexes acquired yet.")
				: app.GetString("RELAY_HEX_OVERVIEW_EMPTY_ENEMY", "No active enemy hexes or corruptions."));
		RelaySlateUi::DrawTextClipped(g, emptyMsg, HudFont(13), Sexy::Color(146, 162, 184), l.gridBox, DS_ALIGN_CENTER);
	}
	else
	{
		Sexy::Graphics gg(*g);
		gg.PushState();
		gg.ClipRect(l.gridBox.x + 2, l.gridBox.y + 2, std::max(1, l.gridBox.w - 4), std::max(1, l.gridBox.h - 4));
		for (int i = 0; i < count; ++i)
		{
			const Box cardBox = CardRectInGrid(l, i, st.gridScrollY);
			if (cardBox.Bottom() < l.gridBox.y || cardBox.y > l.gridBox.Bottom())
				continue;
			const bool isSelected = (i == activeDetailIdx);
			const bool isHovered = (st.openCollapsedWing == 0) && cardBox.Contains(mouseX, mouseY) && l.gridBox.Contains(mouseX, mouseY);
			DrawOverviewCard(&gg, app, cardBox, cards[static_cast<std::size_t>(i)], isSelected, isHovered, timeSec);
		}
		gg.PopState();

		// Slim right scrollbar when grid overflows
		const int contentH = ComputeGridContentHeight(l, count);
		const int maxScroll = std::max(0, contentH - l.gridBox.h);
		if (maxScroll > 0)
		{
			g->SetColor(Sexy::Color(36, 46, 64, 185));
			g->FillRect(l.gridScrollTrack.x, l.gridScrollTrack.y, l.gridScrollTrack.w, l.gridScrollTrack.h);
			const int thumbH = std::max(18, l.gridScrollTrack.h * l.gridBox.h / std::max(1, contentH));
			const int thumbY = l.gridScrollTrack.y + (l.gridScrollTrack.h - thumbH) * st.gridScrollY / std::max(1, maxScroll);
			g->SetColor(Sexy::Color(245, 215, 110, 220));
			g->FillRect(l.gridScrollTrack.x, thumbY, l.gridScrollTrack.w, thumbH);
		}
	}

	// 6. Bottom fixed detail reading trough
	DrawDetailTrough(g, app, l, model, activeDetailIdx);

	// 7. Shared Module-1 progress-bar Ally & Zombie stat wings (no preview segments outside draft)
	RelayDraftUi::DrawSharedStatWings(g, app, l.wings, model.stats, nullptr, mouseX, mouseY, timeSec, &l.dimOverlayBox);
}

bool HandleMouseMove(LawnApp& app, const Board* board, int x, int y, uint64_t memberId)
{
	SyncTargetState(app, memberId);
	const OverviewDataModel model = BuildOverviewData(app, board, memberId);
	const OverviewLayout l = ComputeLayout(model.stats);
	ClampSelectionAndScroll(l, model);

	auto& st = State();
	if (st.openCollapsedWing != 0)
	{
		return l.wings.leftToggleHitBtn.Contains(x, y) || l.wings.rightToggleHitBtn.Contains(x, y) || l.closeHitBtn.Contains(x, y);
	}

	const auto& cards = ActiveCards(model);
	const int hitCard = HitTestCardInGrid(l, static_cast<int>(cards.size()), st.gridScrollY, x, y);
	if (hitCard != st.hoveredIndex)
	{
		st.hoveredIndex = hitCard;
		if (!st.selectionLocked && hitCard >= 0)
		{
			st.selectedIndex = hitCard;
			st.detailScrollY = 0;
		}
	}

	return l.closeHitBtn.Contains(x, y) ||
		l.tabAllyBtn.Contains(x, y) ||
		l.tabEnemyBtn.Contains(x, y) ||
		(!l.wings.expanded && (l.wings.leftToggleHitBtn.Contains(x, y) || l.wings.rightToggleHitBtn.Contains(x, y))) ||
		hitCard >= 0;
}

bool HandleMouseDown(LawnApp& app, const Board* board, int x, int y, int clickCount, uint64_t memberId, bool& outCloseModal)
{
	outCloseModal = false;
	if (clickCount <= 0)
		return true;

	SyncTargetState(app, memberId);
	const OverviewDataModel model = BuildOverviewData(app, board, memberId);
	const OverviewLayout l = ComputeLayout(model.stats);
	ClampSelectionAndScroll(l, model);
	auto& st = State();

	// 1. X close button
	if (l.closeHitBtn.Contains(x, y))
	{
		app.PlaySample(Sexy::SOUND_TAP);
		CloseCleanup();
		outCloseModal = true;
		return true;
	}

	// 2. Narrow 4:3 stat wing toggles & open drawer interception
	if (!l.wings.expanded)
	{
		if (l.wings.leftToggleHitBtn.Contains(x, y))
		{
			st.openCollapsedWing = (st.openCollapsedWing == 1) ? 0 : 1;
			app.PlaySample(Sexy::SOUND_TAP);
			return true;
		}
		if (l.wings.rightToggleHitBtn.Contains(x, y))
		{
			st.openCollapsedWing = (st.openCollapsedWing == 2) ? 0 : 2;
			app.PlaySample(Sexy::SOUND_TAP);
			return true;
		}
		if (st.openCollapsedWing != 0)
		{
			const bool inDrawer = (st.openCollapsedWing == 1 && l.wings.leftWing.Contains(x, y)) ||
				(st.openCollapsedWing == 2 && l.wings.rightWing.Contains(x, y));
			if (inDrawer)
				return true;
			// Clicking outside the open drawer closes the drawer first (doesn't unexpectedly dismiss the whole modal if inside panel)
			st.openCollapsedWing = 0;
			if (!l.panel.Contains(x, y))
			{
				CloseCleanup();
				outCloseModal = true;
			}
			return true;
		}
	}

	// 3. Backdrop click outside modal & wings closes the modal
	if (!PointInsideOverviewChrome(l, x, y))
	{
		CloseCleanup();
		outCloseModal = true;
		return true;
	}

	// 4. Dual tabs
	if (l.tabAllyBtn.Contains(x, y))
	{
		if (st.activeTab != 0)
		{
			st.activeTab = 0;
			st.selectedIndex = 0;
			st.hoveredIndex = -1;
			st.selectionLocked = false;
			st.gridScrollY = 0;
			st.detailScrollY = 0;
			app.PlaySample(Sexy::SOUND_TAP);
		}
		return true;
	}
	if (l.tabEnemyBtn.Contains(x, y))
	{
		if (st.activeTab != 1)
		{
			st.activeTab = 1;
			st.selectedIndex = 0;
			st.hoveredIndex = -1;
			st.selectionLocked = false;
			st.gridScrollY = 0;
			st.detailScrollY = 0;
			app.PlaySample(Sexy::SOUND_TAP);
		}
		return true;
	}

	// 5. Card grid press (supports PC click-lock and Android touch-drag vs tap threshold)
	if (l.gridBox.Contains(x, y))
	{
		const auto& cards = ActiveCards(model);
		st.pointerDown = true;
		st.pointerInDetail = false;
		st.dragging = false;
		st.pressX = x;
		st.pressY = y;
		st.dragStartScrollY = st.gridScrollY;
		st.pressedCardIdx = HitTestCardInGrid(l, static_cast<int>(cards.size()), st.gridScrollY, x, y);
		return true;
	}

	// 6. Detail body press (supports Android touch micro-scroll for very long descriptions)
	if (l.detailBodyBox.Contains(x, y))
	{
		st.pointerDown = true;
		st.pointerInDetail = true;
		st.dragging = false;
		st.pressX = x;
		st.pressY = y;
		st.dragStartScrollY = st.detailScrollY;
		st.pressedCardIdx = -1;
		return true;
	}

	return true;
}

void HandleMouseDrag(LawnApp& app, const Board* board, int x, int y, uint64_t memberId)
{
	auto& st = State();
	if (!st.pointerDown)
		return;
	const int dy = y - st.pressY;
	constexpr int kTouchDragThresholdPx = 11;
	if (!st.dragging && (std::abs(dy) >= kTouchDragThresholdPx || std::abs(x - st.pressX) >= kTouchDragThresholdPx))
		st.dragging = true;
	if (!st.dragging)
		return;

	const OverviewDataModel model = BuildOverviewData(app, board, memberId);
	const OverviewLayout l = ComputeLayout(model.stats);
	const auto& cards = ActiveCards(model);
	if (st.pointerInDetail)
	{
		const int idx = std::clamp(st.selectedIndex, 0, std::max(0, static_cast<int>(cards.size()) - 1));
		if (idx < static_cast<int>(cards.size()))
		{
			const int maxScroll = std::max(0, ComputeDetailContentHeight(cards[static_cast<std::size_t>(idx)], l.detailBodyBox) - l.detailBodyBox.h);
			st.detailScrollY = std::clamp(st.dragStartScrollY - dy, 0, maxScroll);
		}
	}
	else
	{
		const int maxScroll = ComputeGridMaxScroll(l, static_cast<int>(cards.size()));
		st.gridScrollY = std::clamp(st.dragStartScrollY - dy, 0, maxScroll);
	}
}

void HandleMouseUp(LawnApp& app, const Board* board, int x, int y, int clickCount, uint64_t memberId)
{
	(void)clickCount;
	auto& st = State();
	if (!st.pointerDown)
		return;
	const bool wasDragging = st.dragging;
	const bool wasInDetail = st.pointerInDetail;
	const int pressedCard = st.pressedCardIdx;
	st.pointerDown = false;
	st.dragging = false;
	st.pressedCardIdx = -1;

	if (wasDragging || wasInDetail)
		return;

	const OverviewDataModel model = BuildOverviewData(app, board, memberId);
	const OverviewLayout l = ComputeLayout(model.stats);
	const auto& cards = ActiveCards(model);
	const int releasedCard = HitTestCardInGrid(l, static_cast<int>(cards.size()), st.gridScrollY, x, y);
	if (releasedCard >= 0 && releasedCard == pressedCard)
	{
		if (st.selectionLocked && st.selectedIndex == releasedCard)
		{
			st.selectionLocked = false;
		}
		else
		{
			st.selectedIndex = releasedCard;
			st.selectionLocked = true;
			st.detailScrollY = 0;
		}
		app.PlaySample(Sexy::SOUND_TAP);
	}
}

bool HandleMouseWheel(LawnApp& app, const Board* board, int mouseX, int mouseY, int delta, uint64_t memberId)
{
	if (delta == 0)
		return true;
	SyncTargetState(app, memberId);
	const OverviewDataModel model = BuildOverviewData(app, board, memberId);
	const OverviewLayout l = ComputeLayout(model.stats);
	ClampSelectionAndScroll(l, model);
	auto& st = State();
	if (st.openCollapsedWing != 0)
		return true;

	const auto& cards = ActiveCards(model);
	constexpr int kWheelStep = 34;
	if (l.detailBox.Contains(mouseX, mouseY) && !cards.empty())
	{
		const int idx = std::clamp(st.selectedIndex, 0, static_cast<int>(cards.size()) - 1);
		const int maxScroll = std::max(0, ComputeDetailContentHeight(cards[static_cast<std::size_t>(idx)], l.detailBodyBox) - l.detailBodyBox.h);
		st.detailScrollY = std::clamp(st.detailScrollY - delta * kWheelStep, 0, maxScroll);
		return true;
	}

	const int maxScroll = ComputeGridMaxScroll(l, static_cast<int>(cards.size()));
	st.gridScrollY = std::clamp(st.gridScrollY - delta * kWheelStep, 0, maxScroll);
	return true;
}

bool HandleEscape()
{
	auto& st = State();
	if (st.openCollapsedWing != 0)
	{
		st.openCollapsedWing = 0;
		return true;
	}
	CloseCleanup();
	return false;
}

bool ContainsPoint(LawnApp& app, const Board* board, int x, int y, uint64_t memberId)
{
	const auto stats = RelayDraftUi::BuildHexDraftStats(app, board, State().openCollapsedWing, memberId);
	const OverviewLayout l = ComputeLayout(stats);
	return PointInsideOverviewChrome(l, x, y);
}

bool IsDragging()
{
	const auto& st = State();
	return st.pointerDown || st.dragging;
}
} // namespace RelayHexOverviewUi
