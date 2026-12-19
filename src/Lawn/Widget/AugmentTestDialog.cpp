#include "Lawn/System/ExtensionPlants.h"
#include "AugmentTestDialog.h"

#include "../../LawnApp.h"
#include "../../Resources.h"
#include "../../PvzpLib/PvzpStringFile.h"
#include "../Board.h"
#include "../LawnCommon.h"
#include "../SeedPacket.h"
#include "../Zombie.h"
#include "GameButton.h"
#include "widget/WidgetManager.h"
#include <algorithm>
#include <array>
#include <format>

namespace
{
int SeedLimit(const AugmentTestSetup& theSetup)
{
	return std::ranges::any_of(theSetup.perks, [](const auto& aHeld) {
		return aHeld.definition->effect == RelayPerkEffect::BottomlessPocket && aHeld.definition->Enabled();
	}) ? SEEDBANK_MAX : SEEDBANK_BASE_MAX;
}

constexpr int Rows = 5;
Rect TabButton(int i) { return Rect(29 + i * 160, 61, 152, 38); }
Rect ListRow(int i) { return Rect(34, 148 + i * 49, 644, 44); }
Rect RemoveStackButton(int i) { return Rect(534, ListRow(i).mY, 46, 44); }
Rect AddStackButton(int i) { return Rect(632, ListRow(i).mY, 46, 44); }
const Rect Prev(34, 403, 122, 39), Next(166, 403, 122, 39), Tier(448, 104, 230, 39);
const Rect Start(34, 460, 152, 42), Baseline(194, 460, 152, 42), Lan(354, 460, 181, 42), Back(543, 460, 135, 42);
const Rect Map(34, 110, 294, 39), Sun(352, 110, 326, 39), Stars(34, 159, 294, 39), Imitater(352, 159, 326, 39);
const Rect ZombieChoice(34, 218, 294, 39), RowChoice(352, 218, 150, 39), Spawn(520, 218, 158, 39);
const Rect Pause(34, 279, 294, 39), Step(352, 279, 326, 39);
const Rect GraveColumn(34, 332, 294, 39), SpawnGrave(352, 332, 326, 39);
const Rect NoSeedCooldown(34, 377, 294, 39);
const Rect DeployMowers(352, 377, 326, 39);
constexpr int StageColumns = 2;
constexpr int StageRowHeight = 42;
constexpr int StageViewHeight = 6 * StageRowHeight;
constexpr int StageDragThreshold = 6;
const Rect StageList(34, 130, 620, StageViewHeight);
const Rect StageTrack(662, 130, 16, StageViewHeight);
const Rect MovePortals(366, 410, 312, 36);
constexpr std::array StageOptions{
	AugmentTestStage::Standard, AugmentTestStage::BlindBox,
	AugmentTestStage::Portal, AugmentTestStage::GiantTossArena,
	AugmentTestStage::PortalHard, AugmentTestStage::LightningNight,
	AugmentTestStage::ProtectSunflower, AugmentTestStage::FullPool,
	AugmentTestStage::AcidRain, AugmentTestStage::SnowSkating,
	AugmentTestStage::RandomProjectiles, AugmentTestStage::BossZomboss,
	AugmentTestStage::VaseDrop, AugmentTestStage::Column,
	AugmentTestStage::WaterwayTracks};
constexpr int StageOptionCount = static_cast<int>(StageOptions.size());
constexpr int StageContentHeight = (StageOptionCount + StageColumns - 1) / StageColumns * StageRowHeight;
constexpr int StageMaxScroll = std::max(0, StageContentHeight - StageViewHeight);

Rect StageOption(int i, int theScroll)
{
	return Rect(StageList.mX + i % StageColumns * 320,
		StageList.mY + i / StageColumns * StageRowHeight - theScroll, 300, StageRowHeight);
}

Rect BossPhaseButton(const Rect& row)
{
	return Rect(row.mX + 172, row.mY, row.mWidth - 172, row.mHeight);
}

Rect StageThumb(int theScroll)
{
	if (StageMaxScroll == 0)
		return StageTrack;
	const int aHeight = std::max(36, StageViewHeight * StageViewHeight / StageContentHeight);
	const int aTravel = StageViewHeight - aHeight;
	return Rect(StageTrack.mX, StageTrack.mY + aTravel * theScroll / StageMaxScroll, StageTrack.mWidth, aHeight);
}

struct ZombieOption
{
	ZombieSpawn spawn;
	const char* key = nullptr;
	const char* name = nullptr;
};
constexpr ZombieOption Zombies[] = {
	{{ZOMBIE_NORMAL}}, {{ZOMBIE_TRAFFIC_CONE}}, {{ZOMBIE_PAIL}}, {{ZOMBIE_DOOR}}, {{ZOMBIE_NEWSPAPER}},
	{{ZOMBIE_FOOTBALL}}, {{ZOMBIE_POLEVAULTER}}, {{ZOMBIE_JACK_IN_THE_BOX}}, {{ZOMBIE_BALLOON}}, {{ZOMBIE_DIGGER}},
	{{ZOMBIE_POGO}}, {{ZOMBIE_LADDER}}, {{ZOMBIE_ZAMBONI}}, {{ZOMBIE_CATAPULT}}, {{ZOMBIE_GARGANTUAR}},
	{{ZOMBIE_REDEYE_GARGANTUAR}}, {{ZOMBIE_SNORKEL}}, {{ZOMBIE_DOLPHIN_RIDER}}, {{ZOMBIE_DUCKY_TUBE}},
	{{ZOMBIE_FLAG}}, {{ZOMBIE_DANCER}}, {{ZOMBIE_BOBSLED}}, {{ZOMBIE_BUNGEE}}, {{ZOMBIE_YETI}}, {{ZOMBIE_IMP}},
	{{ZOMBIE_NORMAL, HELMTYPE_TRAFFIC_CONE, HELMTYPE_NONE, SHIELDTYPE_NEWSPAPER}, "HEX_TEST_ZOMBIE_CONE_PAPER", "Cone + Paper"},
	{{ZOMBIE_NORMAL, HELMTYPE_TRAFFIC_CONE, HELMTYPE_TRAFFIC_CONE}, "HEX_TEST_ZOMBIE_TWO_CONES", "Two Cones"},
	{{ZOMBIE_NORMAL, HELMTYPE_TRAFFIC_CONE, HELMTYPE_NONE, SHIELDTYPE_DOOR}, "HEX_TEST_ZOMBIE_CONE_DOOR", "Cone + Door"},
	{{ZOMBIE_NORMAL, HELMTYPE_PAIL, HELMTYPE_TRAFFIC_CONE}, "HEX_TEST_ZOMBIE_BUCKET_CONE", "Bucket + Cone"},
	{{ZOMBIE_DUCKY_TUBE, HELMTYPE_PAIL, HELMTYPE_TRAFFIC_CONE}, "HEX_TEST_ZOMBIE_DUCKY_BUCKET_CONE", "Ducky Tube + Bucket + Cone"},
	{{ZOMBIE_NORMAL, HELMTYPE_PAIL, HELMTYPE_NONE, SHIELDTYPE_NEWSPAPER}, "HEX_TEST_ZOMBIE_BUCKET_PAPER", "Bucket + Paper"},
	{{ZOMBIE_NORMAL, HELMTYPE_PAIL, HELMTYPE_NONE, SHIELDTYPE_DOOR}, "HEX_TEST_ZOMBIE_BUCKET_DOOR", "Bucket + Door"},
	{{ZOMBIE_NORMAL, HELMTYPE_PAIL, HELMTYPE_PAIL}, "HEX_TEST_ZOMBIE_TWO_BUCKETS", "Two Buckets"},
	{{ZOMBIE_DUCKY_TUBE, HELMTYPE_PAIL, HELMTYPE_PAIL}, "HEX_TEST_ZOMBIE_DUCKY_ARMOR", "Ducky Tube + Two Buckets"},
	{{ZOMBIE_NORMAL, HELMTYPE_FOOTBALL, HELMTYPE_NONE, SHIELDTYPE_DOOR}, "HEX_TEST_ZOMBIE_HELMET_DOOR", "Football Helmet + Door"},
	{{ZOMBIE_DUCKY_TUBE, HELMTYPE_FOOTBALL, HELMTYPE_FOOTBALL}, "HEX_TEST_ZOMBIE_DUCKY_HELMETS", "Ducky Tube + Two Helmets"},
	{{ZOMBIE_NORMAL, HELMTYPE_PAIL, HELMTYPE_PAIL, SHIELDTYPE_NEWSPAPER}, "HEX_TEST_ZOMBIE_BUCKETS_PAPER", "Two Buckets + Paper"},
	{{ZOMBIE_NORMAL, HELMTYPE_PAIL, HELMTYPE_PAIL, SHIELDTYPE_DOOR}, "HEX_TEST_ZOMBIE_BUCKETS_DOOR", "Two Buckets + Door"},
	{{ZOMBIE_NORMAL, HELMTYPE_FOOTBALL, HELMTYPE_FOOTBALL, SHIELDTYPE_NEWSPAPER}, "HEX_TEST_ZOMBIE_HELMETS_PAPER", "Two Helmets + Paper"},
	{{ZOMBIE_NORMAL, HELMTYPE_FOOTBALL, HELMTYPE_FOOTBALL, SHIELDTYPE_DOOR}, "HEX_TEST_ZOMBIE_HELMETS_DOOR", "Two Helmets + Door"},
	{{ZOMBIE_EXPLORER}, "ZOMBIE_EXPLORER", "Explorer Zombie"},
};

std::string MapName(LawnApp& app, int map)
{
	switch (map)
	{
	case 1: return app.GetString("HEX_TEST_MAP_NIGHT", "Night");
	case 2: return app.GetString("HEX_TEST_MAP_POOL", "Pool");
	case 3: return app.GetString("HEX_TEST_MAP_FOG", "Fog");
	case 4: return app.GetString("HEX_TEST_MAP_ROOF", "Roof");
	default: return app.GetString("HEX_TEST_MAP_DAY", "Day");
	}
}

std::string StageName(LawnApp& app, AugmentTestStage stage)
{
	switch (stage)
	{
	case AugmentTestStage::Standard: return app.GetString("HEX_TEST_STAGE_STANDARD", "Standard");
	case AugmentTestStage::Portal: return app.GetString("HEX_TEST_STAGE_PORTAL", "Portals (2 gates)");
	case AugmentTestStage::PortalHard: return app.GetString("HEX_TEST_STAGE_PORTAL_HARD", "Portals (4 gates)");
	case AugmentTestStage::ProtectSunflower: return app.GetString("RELAY_MUTATOR_PROTECT_SUNFLOWER", "Protect the Sunflower");
	case AugmentTestStage::AcidRain: return app.GetString("RELAY_MUTATOR_ACID_RAIN", "Acid Rain");
	case AugmentTestStage::VaseDrop: return app.GetString("RELAY_MUTATOR_VASE_DROP", "Mystery Vase Drop");
	case AugmentTestStage::RandomProjectiles: return app.GetString("RELAY_MUTATOR_RANDOM_PROJECTILES", "Random Projectiles");
	case AugmentTestStage::BlindBox: return app.GetString("RELAY_MUTATOR_BLIND_BOX", "Zombie Blind Box");
	case AugmentTestStage::SnowSkating: return app.GetString("RELAY_MUTATOR_SNOW_SKATING", "Snow Skating");
	case AugmentTestStage::FullPool: return app.GetString("RELAY_MUTATOR_FULL_POOL", "Full Pool");
	case AugmentTestStage::LightningNight: return app.GetString("RELAY_MUTATOR_LIGHTNING_NIGHT", "Lightning Night");
	case AugmentTestStage::GiantTossArena: return app.GetString("RELAY_MUTATOR_GIANT_TOSS_ARENA", "Gargantuar Legion");
	case AugmentTestStage::BossZomboss: return app.GetString("HEX_TEST_STAGE_BOSS_ZOMBOSS", "Dr. Zomboss");
	case AugmentTestStage::Column: return app.GetString("RELAY_MUTATOR_COLUMN_LIKE_YOU_SEE_EM", "Column Like You See 'Em");
	case AugmentTestStage::WaterwayTracks: return app.GetString("RELAY_MUTATOR_WATERWAY_TRACKS", "Waterway Switch");
	}
	return {};
}
}

AugmentTestDialog::AugmentTestDialog(LawnApp* theApp)
	: LawnDialog(theApp, DIALOG_AUGMENT_TEST, true, theApp->GetString("HEX_TEST_TITLE", "Augment Test"), "", "", BUTTONS_NONE)
{
	if (theApp->mAugmentTestActive || theApp->IsLanAugmentTest())
		mTab = Tab::Battle;
}

std::vector<const RelayPerkDefinition*> AugmentTestDialog::VisiblePerks() const
{
	std::vector<const RelayPerkDefinition*> aPerks;
	for (const auto& aPerk : GetRelayPerkDefinitions())
		if (aPerk.IsCommon() || aPerk.OfferQuality() == mQuality)
			aPerks.push_back(&aPerk);
	return aPerks;
}

int AugmentTestDialog::ItemCount() const
{
	return mTab == Tab::Perks ? static_cast<int>(VisiblePerks().size()) : (SEED_IMITATER + 1 + ExtensionPlants::AvailableCount());
}

void AugmentTestDialog::ChangeStack(const RelayPerkDefinition& thePerk, int theDelta)
{
	auto& aPerks = mApp->mAugmentTest.perks;
	const auto aMatch = std::ranges::find_if(aPerks, [&](const auto& aHeld) {
		return aHeld.definition == &thePerk && aHeld.quality == mQuality;
	});
	if (aMatch == aPerks.end())
	{
		if (theDelta > 0)
			aPerks.push_back({&thePerk, mQuality, 1});
		return;
	}
	const int aMax = thePerk.maxLevel > 0 ? thePerk.maxLevel : 99;
	aMatch->level = std::clamp(aMatch->level + theDelta, 0, aMax);
	if (aMatch->level == 0)
	{
		aPerks.erase(aMatch);
		if (thePerk.effect == RelayPerkEffect::BottomlessPocket)
		{
			auto& aSeeds = mApp->mAugmentTest.seeds;
			if (aSeeds.size() > SEEDBANK_BASE_MAX)
				aSeeds.resize(SEEDBANK_BASE_MAX);
		}
	}
}

void AugmentTestDialog::Draw(Graphics* g)
{
	LawnDialog::Draw(g);
	auto& aSetup = mApp->mAugmentTest;
	const bool aLan = mApp->IsLanAugmentTest();
	const bool aSolo = mApp->mAugmentTestActive;
	const Point aMouse(mWidgetManager->mLastMouseX - mX, mWidgetManager->mLastMouseY - mY);
	const auto aButton = [&](const Rect& aRect, const std::string& aLabel, bool anEnabled = true,
		const Rect* aClip = nullptr) {
		Graphics aDraw(*g);
		if (aClip)
			aDraw.ClipRect(*aClip);
		if (!anEnabled)
		{
			aDraw.SetColorizeImages(true);
			aDraw.SetColor(Color(156, 156, 156));
		}
		const bool aHover = anEnabled && aRect.Contains(aMouse) && (!aClip || aClip->Contains(aMouse));
		DrawStoneButton(&aDraw, aRect.mX, aRect.mY, aRect.mWidth, aRect.mHeight, false, aHover, aLabel);
	};
	const auto aText = [&](const std::string& aLabel, int x, int y, Color aColor = Color(255, 235, 176)) {
		PvzpDrawString(g, aLabel, x, y, FONT_BRIANNETOD16, aColor, DS_ALIGN_LEFT);
	};
	aButton(TabButton(0), mApp->GetString("RELAY_AUGMENT_LIST", "Augments"), mTab != Tab::Perks);
	aButton(TabButton(1), mApp->GetString("HEX_TEST_PLANTS", "Plants"), mTab != Tab::Plants);
	aButton(TabButton(2), mApp->GetString("HEX_TEST_BATTLE", "Battle Setup"), mTab != Tab::Battle);
	if (!aLan)
		aButton(TabButton(3), mApp->GetString("HEX_TEST_STAGE", "Stage Rules"), mTab != Tab::Stage);

	if (mTab == Tab::Battle)
	{
		const auto& anOption = Zombies[aSetup.zombie];
		const auto aZombie = anOption.key ? mApp->GetString(anOption.key, anOption.name) :
			std::string(PvzpStringTranslate(std::format("[{}]", GetZombieDefinition(anOption.spawn.kind).mZombieName)));
		const bool aWaterwayTracks = !aLan && aSetup.stage == AugmentTestStage::WaterwayTracks;
		aButton(Map, MapName(*mApp, aWaterwayTracks ? 0 : aSetup.map), !aLan && !aWaterwayTracks);
		aButton(Sun, std::vformat(mApp->GetString("HEX_TEST_SUN", "Starting sun {}"), std::make_format_args(aSetup.sun)));
		aButton(Stars, std::vformat(mApp->GetString("HEX_TEST_STARS", "Plant stars {}"), std::make_format_args(aSetup.stars)));
		const auto aCopy = Plant::GetNameString(aSetup.imitater);
		aButton(Imitater, std::vformat(mApp->GetString("HEX_TEST_IMITATER", "Imitater copies {}"), std::make_format_args(aCopy)),
			std::ranges::find(aSetup.seeds, SEED_IMITATER) != aSetup.seeds.end());
		aButton(ZombieChoice, aZombie);
		const int aRow = aSetup.row + 1;
		aButton(RowChoice, std::vformat(mApp->GetString("HEX_TEST_ROW", "Lane {}"), std::make_format_args(aRow)));
		aButton(Spawn, mApp->GetString("HEX_TEST_SPAWN", "Spawn"), aSolo || aLan);
		aButton(Pause, mApp->mAugmentTestPaused ? mApp->GetString("HEX_TEST_RESUME", "Resume battle") :
			mApp->GetString("HEX_TEST_PAUSE", "Pause battle"), aSolo);
		aButton(Step, mApp->GetString("HEX_TEST_STEP", "Advance one tick"), aSolo);
		const int aColumn = aSetup.graveColumn + 1;
		aButton(GraveColumn, std::vformat(mApp->GetString("HEX_TEST_GRAVE_COLUMN", "Gravestone column {}"), std::make_format_args(aColumn)));
		aButton(SpawnGrave, mApp->GetString("HEX_TEST_SPAWN_GRAVE", "Spawn gravestone"), aSolo || aLan);
		aButton(NoSeedCooldown, aSetup.noSeedCooldown ?
			mApp->GetString("HEX_TEST_NO_SEED_COOLDOWN_ON", "No seed cooldown: On") :
			mApp->GetString("HEX_TEST_NO_SEED_COOLDOWN_OFF", "No seed cooldown: Off"));
		if (!aLan)
			aButton(DeployMowers, aSetup.deployMowers ?
				mApp->GetString("HEX_TEST_MOWERS_ON", "Deploy mowers: On") :
				mApp->GetString("HEX_TEST_MOWERS_OFF", "Deploy mowers: Off"));
		aText(aLan ? mApp->GetString("HEX_TEST_LAN_APPLY_HINT", "Apply edits to your lawn. The room sets the map.") :
			mApp->GetString("HEX_TEST_REOPEN", "Tap Test during battle to reopen this panel."), 36, 433);
	}
	else if (mTab == Tab::Stage)
	{
		aText(aSolo ? mApp->GetString("HEX_TEST_STAGE_RESTART_HELP", "Choose a rule to restart this lawn.") :
			mApp->GetString("HEX_TEST_STAGE_START_HELP", "Choose a rule, then start the test."), 35, 124);
		for (int i = 0; i < StageOptionCount; ++i)
		{
			const Rect aRect = StageOption(i, mStageScroll);
			if (!aRect.Intersects(StageList))
				continue;
			const auto aStage = StageOptions[i];
			Rect aRule = aRect;
			if (aStage == AugmentTestStage::BossZomboss)
			{
				const Rect aPhase = BossPhaseButton(aRect);
				aRule.mWidth = aPhase.mX - aRect.mX - 4;
				aButton(aPhase, std::vformat(mApp->GetString("HEX_TEST_STAGE_BOSS_ZOMBOSS_PHASE", "Phase {}"),
					std::make_format_args(aSetup.bossStartPhase)), true, &StageList);
			}
			aButton(aRule, StageName(*mApp, aStage), aSolo ? !aSetup.seeds.empty() : aSetup.stage != aStage, &StageList);
		}
		if (StageMaxScroll > 0)
		{
			const Rect aThumb = StageThumb(mStageScroll);
			g->SetColor(Color(40, 32, 24, 96));
			g->FillRect(StageTrack);
			g->SetColor(Color(186, 158, 108, 220));
			g->FillRect(aThumb);
			g->SetColor(Color(240, 220, 172, 230));
			g->DrawRect(aThumb);
		}
		const auto aSelected = StageName(*mApp, aSetup.stage);
		aText(std::vformat(mApp->GetString("HEX_TEST_STAGE_SELECTED", "Selected: {}"),
			std::make_format_args(aSelected)), 35, 402);
		if (aSolo && mApp->mBoard->HasRelayPortalMutator())
			aButton(MovePortals, mApp->GetString("HEX_TEST_STAGE_MOVE_PORTALS", "Simulate flag-wave relocation"));
	}
	else
	{
		const auto aPerks = VisiblePerks();
		if (mTab == Tab::Perks)
		{
			aText(mApp->GetString("HEX_TEST_STACK_HELP", "Use + or - to change stacks."), 35, 130);
			aButton(Tier, RelayQualityLabel(mApp, mQuality));
		}
		else
		{
			const int aCount = static_cast<int>(aSetup.seeds.size());
			const int aLimit = SeedLimit(aSetup);
			aText(std::vformat(mApp->GetString("HEX_TEST_LOADOUT", "Selected plants {}/{}"),
				std::make_format_args(aCount, aLimit)), 35, 130);
		}
		for (int i = 0; i < Rows && mPage * Rows + i < ItemCount(); ++i)
		{
			const int anIndex = mPage * Rows + i;
			const Rect aRect = ListRow(i);
			g->SetColor(aRect.Contains(aMouse) ? Color(79, 72, 66) : Color(53, 47, 43));
			g->FillRect(aRect);
			if (mTab == Tab::Perks)
			{
				const auto* aPerk = aPerks[anIndex];
				aText(RelayPerkTitle(mApp, *aPerk, mQuality), aRect.mX + 10, aRect.mY + 27);
				const auto aHeld = std::ranges::find_if(aSetup.perks, [&](const auto& anEntry) {
					return anEntry.definition == aPerk && anEntry.quality == mQuality;
				});
				aButton(RemoveStackButton(i), "-", aHeld != aSetup.perks.end());
				aButton(AddStackButton(i), "+");
				aText(std::to_string(aHeld == aSetup.perks.end() ? 0 : aHeld->level), 601, aRect.mY + 27);
			}
			else
			{
				const auto aSeed = anIndex > SEED_IMITATER ? ExtensionPlants::At(anIndex - SEED_IMITATER - 1) : static_cast<SeedType>(anIndex);
				const auto aSlot = std::ranges::find(aSetup.seeds, aSeed);
				aText(Plant::GetNameString(aSeed), aRect.mX + 10, aRect.mY + 27);
				if (aSlot != aSetup.seeds.end())
					aText(std::to_string(aSlot - aSetup.seeds.begin() + 1), aRect.mX + 601, aRect.mY + 27);
			}
		}
		aButton(Prev, mApp->GetString("RELAY_ROOMS_PREVIOUS", "Previous"), mPage > 0);
		aButton(Next, mApp->GetString("RELAY_ROOMS_NEXT", "Next"), (mPage + 1) * Rows < ItemCount());
	}

	if (!mNotice.empty())
		aText(mNotice, 34, mTab == Tab::Battle ? 452 : 455, Color(255, 207, 126));
	if (aLan)
		aButton(Start, mApp->GetString("HEX_TEST_LAN_APPLY", "Apply to my lawn"), !aSetup.seeds.empty());
	else
	{
		aButton(Start, mApp->GetString(aSolo ? "HEX_TEST_RESTART" : "HEX_TEST_START", aSolo ? "Restart test" : "Start test"), !aSetup.seeds.empty());
		aButton(Baseline, mApp->GetString("HEX_TEST_BASELINE", "No augments"), !aSetup.seeds.empty());
		aButton(Lan, mApp->GetString("HEX_TEST_LAN", "Set up LAN test"), !aSetup.seeds.empty());
	}
	aButton(Back, mApp->GetString("RELAY_LOBBY_BACK", "Back"));
}

void AugmentTestDialog::SpawnZombie()
{
	auto* aBoard = mApp->mBoard;
	const auto& aSetup = mApp->mAugmentTest;
	const auto& aSpawn = Zombies[aSetup.zombie].spawn;
	if (aSpawn.kind == ZOMBIE_EXPLORER && !ExtensionPlants::ExplorerAvailable())
	{
		mNotice = mApp->GetString("RELAY_ROOM_ERR_EXTENSIONS", "Install the matching extension pack and restart the game.");
		return;
	}
	if (!aBoard->RowCanHaveZombieType(aSetup.row, aSpawn.kind) ||
		(aSpawn.kind == ZOMBIE_EXPLORER && aBoard->mHasWaterwayMap) ||
		(aSpawn.HasArmor() && aSpawn.kind == ZOMBIE_NORMAL && aBoard->IsPoolSquare(0, aSetup.row)))
	{
		mNotice = mApp->GetString("HEX_TEST_INVALID_LANE", "That zombie cannot enter this lane.");
		return;
	}
	if (aBoard->mZombies.mMaxSize - aBoard->mZombies.mSize < (aSpawn.kind == ZOMBIE_BOBSLED ? 4u : 2u))
	{
		mNotice = mApp->GetString("HEX_TEST_SPAWN_FULL", "There are too many zombies on the lawn.");
		return;
	}
	Zombie::PreloadZombieResources(aSpawn.kind);
	auto* aZombie = aBoard->HasBlindBoxMutator()
		? aBoard->AddBlindBoxZombieInRow(aSpawn, aSetup.row, Zombie::ZOMBIE_WAVE_DEBUG)
		: aBoard->AddZombieInRow(aSpawn, aSetup.row, Zombie::ZOMBIE_WAVE_DEBUG);
	if (aZombie)
	{
		mApp->KillDialog(DIALOG_AUGMENT_TEST);
	}
	else
		mNotice = mApp->GetString("HEX_TEST_SPAWN_FULL", "There are too many zombies on the lawn.");
}

void AugmentTestDialog::SpawnGravestone()
{
	auto& aBoard = *mApp->mBoard;
	const auto& aSetup = mApp->mAugmentTest;
	const int x = aSetup.graveColumn;
	const int y = aSetup.row;
	PlantsOnLawn aPlants{};
	aBoard.GetPlantsOnLawn(x, y, &aPlants);
	bool aHasGridItem = false;
	for (const GridItem* aGridItem : aBoard.mGridItems)
	{
		if (!aGridItem->mDead && aGridItem->mGridX == x && aGridItem->mGridY == y)
		{
			aHasGridItem = true;
			break;
		}
	}
	if (!aBoard.RowCanHaveZombies(y) || !aBoard.CanAddGraveStoneAt(x, y) ||
		aPlants.mNormalPlant || aPlants.mPumpkinPlant || aPlants.mUnderPlant || aPlants.mFlyingPlant || aHasGridItem)
	{
		mNotice = mApp->GetString("HEX_TEST_INVALID_GRAVE_TILE", "Choose an empty land or roof tile for the gravestone.");
		return;
	}
	if (!aBoard.mGridItems.HasCapacity())
	{
		mNotice = mApp->GetString("HEX_TEST_GRAVE_FULL", "There is no room for another lawn object.");
		return;
	}
	if (auto* grave = aBoard.AddAGraveStone(x, y))
		grave->mGridItemCounter = 100;
	mApp->KillDialog(DIALOG_AUGMENT_TEST);
}

void AugmentTestDialog::MouseDown(int x, int y, int theClickCount)
{
	auto& aSetup = mApp->mAugmentTest;
	const bool aLan = mApp->IsLanAugmentTest();
	const bool aSolo = mApp->mAugmentTestActive;
	const bool aLeft = theClickCount > 0;
	const int aDelta = aLeft ? 1 : -1;
	const auto aCycle = [aDelta](int value, int count) { return (value + count + aDelta) % count; };
	const Point p(x, y);
	mNotice.clear();
	MarkDirty();
	if (aLeft && Back.Contains(p))
		mApp->KillDialog(DIALOG_AUGMENT_TEST);
	else if (aLeft && aLan && Start.Contains(p))
	{
		if (mApp->ApplyLanAugmentTestSetup())
			mApp->KillDialog(DIALOG_AUGMENT_TEST);
		else
			mNotice = aSetup.seeds.empty() ? mApp->GetString("HEX_TEST_LAN_APPLY_NO_PLANTS", "Select at least one plant.") :
				mApp->GetString("HEX_TEST_LAN_APPLY_WAIT", "Wait for the battle or card delivery to resume.");
	}
	else if (aLeft && !aLan && !aSetup.seeds.empty() && (Start.Contains(p) || Baseline.Contains(p)))
		mApp->StartAugmentTest(Baseline.Contains(p));
	else if (aLeft && !aLan && !aSetup.seeds.empty() && Lan.Contains(p))
	{
		mApp->KillDialog(DIALOG_AUGMENT_TEST);
		if (aSolo)
		{
			mApp->KillBoard();
			mApp->ShowGameSelector();
		}
		mApp->ShowRelayLobby();
	}
	else if (aLeft && (TabButton(0).Contains(p) || TabButton(1).Contains(p) ||
		TabButton(2).Contains(p) || (!aLan && TabButton(3).Contains(p))))
	{
		mTab = TabButton(0).Contains(p) ? Tab::Perks : TabButton(1).Contains(p) ? Tab::Plants :
			TabButton(2).Contains(p) ? Tab::Battle : Tab::Stage;
		mPage = 0;
	}
	else if (mTab == Tab::Stage)
	{
		if (!aLeft || theClickCount == 3 || aLan || mStageDrag != StageDrag::None)
			return;
		if (aSolo && mApp->mBoard->HasRelayPortalMutator() && MovePortals.Contains(p))
		{
			mApp->mBoard->RelocateRelayPortals();
			mApp->KillDialog(DIALOG_AUGMENT_TEST);
			return;
		}
		if (StageMaxScroll > 0 && StageTrack.Contains(p))
		{
			const Rect aThumb = StageThumb(mStageScroll);
			if (!aThumb.Contains(p))
				SetStageScroll((y - StageTrack.mY - aThumb.mHeight / 2) * StageMaxScroll /
					(StageViewHeight - aThumb.mHeight));
			mStageDrag = StageDrag::Scrollbar;
		}
		else if (StageList.Contains(p))
			mStageDrag = StageDrag::PendingClick;
		mStageDragStart = p;
		mStageDragStartScroll = mStageScroll;
	}
	else if (mTab == Tab::Battle)
	{
		if (!aLan && aSetup.stage != AugmentTestStage::WaterwayTracks && Map.Contains(p))
			aSetup.map = aCycle(aSetup.map, 5);
		else if (Sun.Contains(p))
			aSetup.sun = std::clamp(aSetup.sun + aDelta * 500, 0, 9500);
		else if (Stars.Contains(p))
			aSetup.stars = aCycle(aSetup.stars, 4);
		else if (Imitater.Contains(p) && std::ranges::find(aSetup.seeds, SEED_IMITATER) != aSetup.seeds.end())
		{
			int next = aSetup.imitater;
			do {
				next = aCycle(next, int(NUM_SEEDS_IN_CHOOSER));
			} while (!IsImitaterTarget(next) || (next >= SEED_EXT_FIRST && !ExtensionPlants::Available(next)));
			aSetup.imitater = static_cast<SeedType>(next);
		}
		else if (ZombieChoice.Contains(p))
			aSetup.zombie = aCycle(aSetup.zombie, static_cast<int>(std::size(Zombies)));
		else if (RowChoice.Contains(p))
			aSetup.row = aCycle(aSetup.row, 6);
		else if (aLeft && (aSolo || aLan) && Spawn.Contains(p))
			SpawnZombie();
		else if (GraveColumn.Contains(p))
			aSetup.graveColumn = aCycle(aSetup.graveColumn, MAX_GRID_SIZE_X);
		else if (aLeft && (aSolo || aLan) && SpawnGrave.Contains(p))
			SpawnGravestone();
		else if (aLeft && !aLan && DeployMowers.Contains(p))
			aSetup.deployMowers = !aSetup.deployMowers;
		else if (aLeft && NoSeedCooldown.Contains(p))
		{
			aSetup.noSeedCooldown = !aSetup.noSeedCooldown;
			if (aSolo && aSetup.noSeedCooldown)
				mApp->mBoard->mSeedBank->RefreshAllPackets();
		}
		else if (aLeft && aSolo && Pause.Contains(p))
		{
			mApp->mAugmentTestPaused = !mApp->mAugmentTestPaused;
			mApp->KillDialog(DIALOG_AUGMENT_TEST);
		}
		else if (aLeft && aSolo && Step.Contains(p))
		{
			mApp->mAugmentTestPaused = true;
			mApp->mAugmentTestStep = true;
			mApp->KillDialog(DIALOG_AUGMENT_TEST);
		}
	}
	else if (mTab == Tab::Perks && Tier.Contains(p))
	{
		mQuality = static_cast<RelayPerkQuality>(aCycle(static_cast<int>(mQuality) - 1, 3) + 1);
		mPage = 0;
	}
	else if (aLeft && Prev.Contains(p) && mPage > 0)
		--mPage;
	else if (aLeft && Next.Contains(p) && (mPage + 1) * Rows < ItemCount())
		++mPage;
	else
	{
		for (int i = 0; i < Rows && mPage * Rows + i < ItemCount(); ++i)
		{
			if (!ListRow(i).Contains(p))
				continue;
			const int anIndex = mPage * Rows + i;
			if (mTab == Tab::Perks)
				ChangeStack(*VisiblePerks()[anIndex], RemoveStackButton(i).Contains(p) ? -1 : aDelta);
			else if (aLeft)
			{
				const auto aSeed = anIndex > SEED_IMITATER ? ExtensionPlants::At(anIndex - SEED_IMITATER - 1) : static_cast<SeedType>(anIndex);
				if (!std::erase(aSetup.seeds, aSeed) && aSetup.seeds.size() < static_cast<size_t>(SeedLimit(aSetup)))
					aSetup.seeds.push_back(aSeed);
			}
			break;
		}
	}
}

void AugmentTestDialog::SetStageScroll(int theScroll)
{
	const int aScroll = std::clamp(theScroll, 0, StageMaxScroll);
	if (mStageScroll != aScroll)
	{
		mStageScroll = aScroll;
		MarkDirty();
	}
}

void AugmentTestDialog::MouseWheel(int theDelta)
{
	if (mTab == Tab::Stage && mStageDrag == StageDrag::None)
		SetStageScroll(mStageScroll - theDelta * StageRowHeight);
}

void AugmentTestDialog::MouseDrag(int x, int y)
{
	const int aDeltaY = y - mStageDragStart.mY;
	if (mStageDrag == StageDrag::Scrollbar)
	{
		const int aTravel = StageViewHeight - StageThumb(mStageScroll).mHeight;
		SetStageScroll(mStageDragStartScroll + aDeltaY * StageMaxScroll / aTravel);
		return;
	}
	if (mStageDrag == StageDrag::PendingClick &&
		(std::abs(aDeltaY) >= StageDragThreshold || std::abs(x - mStageDragStart.mX) >= StageDragThreshold))
		mStageDrag = StageDrag::List;
	if (mStageDrag == StageDrag::List)
		SetStageScroll(mStageDragStartScroll - aDeltaY);
}

void AugmentTestDialog::MouseUp(int x, int y, int theClickCount)
{
	if (theClickCount <= 0 || theClickCount == 3)
		return;
	const bool aClick = mStageDrag == StageDrag::PendingClick &&
		std::abs(x - mStageDragStart.mX) < StageDragThreshold &&
		std::abs(y - mStageDragStart.mY) < StageDragThreshold;
	mStageDrag = StageDrag::None;
	if (!aClick || !StageList.Contains(x, y))
		return;

	auto& aSetup = mApp->mAugmentTest;
	const bool aSolo = mApp->mAugmentTestActive;
	for (int i = 0; i < StageOptionCount; ++i)
	{
		const Rect aRect = StageOption(i, mStageScroll);
		if (!aRect.Contains(mStageDragStart) || !aRect.Contains(x, y))
			continue;
		if (StageOptions[i] == AugmentTestStage::BossZomboss)
		{
			const Rect aPhase = BossPhaseButton(aRect);
			if (aPhase.Contains(mStageDragStart) && aPhase.Contains(x, y))
			{
				aSetup.bossStartPhase = aSetup.bossStartPhase % 3 + 1;
				MarkDirty();
				return;
			}
			if (mStageDragStart.mX >= aPhase.mX - 4 || x >= aPhase.mX - 4)
				return;
		}
		if (aSolo && aSetup.seeds.empty())
			return;
		aSetup.stage = StageOptions[i];
		MarkDirty();
		if (aSolo)
			mApp->StartAugmentTest(mApp->mAugmentTestBaseline);
		return;
	}
}

void AugmentTestDialog::LostFocus()
{
	mStageDrag = StageDrag::None;
	LawnDialog::LostFocus();
}

void AugmentTestDialog::KeyDown(KeyCode theKey)
{
	if (theKey == KEYCODE_ESCAPE || theKey == KEYCODE_F8)
		mApp->KillDialog(DIALOG_AUGMENT_TEST);
}
