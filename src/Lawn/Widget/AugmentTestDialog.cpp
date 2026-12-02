#include "AugmentTestDialog.h"

#include "../../LawnApp.h"
#include "../../Resources.h"
#include "../../PvzpLib/PvzpStringFile.h"
#include "../Board.h"
#include "../LawnCommon.h"
#include "../Zombie.h"
#include "GameButton.h"
#include "widget/WidgetManager.h"
#include <algorithm>
#include <array>
#include <format>

namespace
{
constexpr int Rows = 8;
constexpr int LoadoutLimit = 6;
Rect TabButton(int i) { return Rect(29 + i * 160, 61, 152, 38); }
Rect ListRow(int i) { return Rect(34, 148 + i * 31, 644, 29); }
const Rect Prev(34, 403, 122, 39), Next(166, 403, 122, 39), Tier(448, 104, 230, 39);
const Rect Start(34, 460, 152, 42), Baseline(194, 460, 152, 42), Lan(354, 460, 181, 42), Back(543, 460, 135, 42);
const Rect Map(34, 110, 294, 39), Sun(352, 110, 326, 39), Stars(34, 159, 294, 39), Imitater(352, 159, 326, 39);
const Rect ZombieChoice(34, 218, 294, 39), RowChoice(352, 218, 150, 39), Spawn(520, 218, 158, 39);
const Rect Pause(34, 279, 294, 39), Step(352, 279, 326, 39);
constexpr std::array Zombies{ZOMBIE_NORMAL, ZOMBIE_TRAFFIC_CONE, ZOMBIE_PAIL, ZOMBIE_DOOR,
	ZOMBIE_NEWSPAPER, ZOMBIE_FOOTBALL, ZOMBIE_POLEVAULTER, ZOMBIE_JACK_IN_THE_BOX, ZOMBIE_BALLOON,
	ZOMBIE_DIGGER, ZOMBIE_POGO, ZOMBIE_LADDER, ZOMBIE_ZAMBONI, ZOMBIE_CATAPULT, ZOMBIE_GARGANTUAR,
	ZOMBIE_REDEYE_GARGANTUAR, ZOMBIE_SNORKEL, ZOMBIE_DOLPHIN_RIDER, ZOMBIE_DUCKY_TUBE};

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
		if (aPerk.IsCommon() || aPerk.quality == mQuality)
			aPerks.push_back(&aPerk);
	return aPerks;
}

int AugmentTestDialog::ItemCount() const
{
	return mTab == Tab::Perks ? static_cast<int>(VisiblePerks().size()) : static_cast<int>(NUM_SEEDS_IN_CHOOSER);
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
		aPerks.erase(aMatch);
}

void AugmentTestDialog::Draw(Graphics* g)
{
	LawnDialog::Draw(g);
	auto& aSetup = mApp->mAugmentTest;
	const bool aLan = mApp->IsLanAugmentTest();
	const bool aSolo = mApp->mAugmentTestActive;
	const Point aMouse(mWidgetManager->mLastMouseX - mX, mWidgetManager->mLastMouseY - mY);
	const auto aButton = [&](const Rect& aRect, const std::string& aLabel, bool anEnabled = true) {
		Graphics aDraw(*g);
		if (!anEnabled)
		{
			aDraw.SetColorizeImages(true);
			aDraw.SetColor(Color(156, 156, 156));
		}
		DrawStoneButton(&aDraw, aRect.mX, aRect.mY, aRect.mWidth, aRect.mHeight, false, anEnabled && aRect.Contains(aMouse), aLabel);
	};
	const auto aText = [&](const std::string& aLabel, int x, int y, Color aColor = Color(255, 235, 176)) {
		PvzpDrawString(g, aLabel, x, y, FONT_BRIANNETOD16, aColor, DS_ALIGN_LEFT);
	};
	aButton(TabButton(0), mApp->GetString("RELAY_AUGMENT_LIST", "Augments"), !aLan && mTab != Tab::Perks);
	aButton(TabButton(1), mApp->GetString("HEX_TEST_PLANTS", "Plants"), !aLan && mTab != Tab::Plants);
	aButton(TabButton(2), mApp->GetString("HEX_TEST_BATTLE", "Battle Setup"), mTab != Tab::Battle);

	if (mTab == Tab::Battle)
	{
		const std::string aZombie(PvzpStringTranslate(std::format("[{}]", GetZombieDefinition(Zombies[aSetup.zombie]).mZombieName)));
		aButton(Map, MapName(*mApp, aSetup.map), !aLan);
		aButton(Sun, std::vformat(mApp->GetString("HEX_TEST_SUN", "Starting sun {}"), std::make_format_args(aSetup.sun)), !aLan);
		aButton(Stars, std::vformat(mApp->GetString("HEX_TEST_STARS", "Plant stars {}"), std::make_format_args(aSetup.stars)), !aLan);
		const auto aCopy = Plant::GetNameString(aSetup.imitater);
		aButton(Imitater, std::vformat(mApp->GetString("HEX_TEST_IMITATER", "Imitater copies {}"), std::make_format_args(aCopy)),
			!aLan && std::ranges::find(aSetup.seeds, SEED_IMITATER) != aSetup.seeds.end());
		aButton(ZombieChoice, aZombie);
		const int aRow = aSetup.row + 1;
		aButton(RowChoice, std::vformat(mApp->GetString("HEX_TEST_ROW", "Lane {}"), std::make_format_args(aRow)));
		aButton(Spawn, mApp->GetString("HEX_TEST_SPAWN", "Spawn"), aSolo || aLan);
		aButton(Pause, mApp->mAugmentTestPaused ? mApp->GetString("HEX_TEST_RESUME", "Resume battle") :
			mApp->GetString("HEX_TEST_PAUSE", "Pause battle"), aSolo);
		aButton(Step, mApp->GetString("HEX_TEST_STEP", "Advance one tick [F9]"), aSolo);
		aText(mApp->GetString("HEX_TEST_REOPEN", "Press F8 during battle to reopen this panel."), 36, 354);
		if (!aLan)
			aText(mApp->GetString("HEX_TEST_LAN_HINT", "For LAN testing, create a local room named Hex Test."), 36, 381);
	}
	else
	{
		const auto aPerks = VisiblePerks();
		if (mTab == Tab::Perks)
		{
			aText(mApp->GetString("HEX_TEST_STACK_HELP", "Left click adds a stack. Right click removes one."), 35, 130);
			aButton(Tier, RelayQualityLabel(mApp, mQuality));
		}
		else
		{
			const int aCount = static_cast<int>(aSetup.seeds.size());
			aText(std::vformat(mApp->GetString("HEX_TEST_LOADOUT", "Selected plants {}/6"), std::make_format_args(aCount)), 35, 130);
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
				aText(mApp->GetString(aPerk->nameKey, aPerk->name), aRect.mX + 10, aRect.mY + 20);
				const auto aHeld = std::ranges::find_if(aSetup.perks, [&](const auto& anEntry) {
					return anEntry.definition == aPerk && anEntry.quality == mQuality;
				});
				aText(std::to_string(aHeld == aSetup.perks.end() ? 0 : aHeld->level), aRect.mX + 601, aRect.mY + 20);
			}
			else
			{
				const auto aSeed = static_cast<SeedType>(anIndex);
				const auto aSlot = std::ranges::find(aSetup.seeds, aSeed);
				aText(Plant::GetNameString(aSeed), aRect.mX + 10, aRect.mY + 20);
				if (aSlot != aSetup.seeds.end())
					aText(std::to_string(aSlot - aSetup.seeds.begin() + 1), aRect.mX + 601, aRect.mY + 20);
			}
		}
		aButton(Prev, mApp->GetString("RELAY_ROOMS_PREVIOUS", "Previous"), mPage > 0);
		aButton(Next, mApp->GetString("RELAY_ROOMS_NEXT", "Next"), (mPage + 1) * Rows < ItemCount());
	}

	if (!mNotice.empty())
		aText(mNotice, 34, mTab == Tab::Battle ? 419 : 455, Color(255, 207, 126));
	aButton(Start, mApp->GetString(aSolo ? "HEX_TEST_RESTART" : "HEX_TEST_START", aSolo ? "Restart test" : "Start test"), !aLan && !aSetup.seeds.empty());
	aButton(Baseline, mApp->GetString("HEX_TEST_BASELINE", "No augments"), !aLan && !aSetup.seeds.empty());
	aButton(Lan, mApp->GetString("HEX_TEST_LAN", "Set up LAN test"), !aLan && !aSetup.seeds.empty());
	aButton(Back, mApp->GetString("RELAY_LOBBY_BACK", "Back"));
}

void AugmentTestDialog::SpawnZombie()
{
	auto* aBoard = mApp->mBoard;
	const auto& aSetup = mApp->mAugmentTest;
	const auto aZombie = Zombies[aSetup.zombie];
	if (!aBoard->RowCanHaveZombieType(aSetup.row, aZombie))
	{
		mNotice = mApp->GetString("HEX_TEST_INVALID_LANE", "That zombie cannot enter this lane.");
		return;
	}
	Zombie::PreloadZombieResources(aZombie);
	if (aBoard->AddZombieInRow(aZombie, aSetup.row, 0))
		mApp->KillDialog(DIALOG_AUGMENT_TEST);
	else
		mNotice = mApp->GetString("HEX_TEST_SPAWN_FULL", "There are too many zombies on the lawn.");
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
	else if (aLeft && !aLan && !aSetup.seeds.empty() && (Start.Contains(p) || Baseline.Contains(p)))
		mApp->StartAugmentTest(Baseline.Contains(p));
	else if (aLeft && !aLan && !aSetup.seeds.empty() && Lan.Contains(p))
	{
		mApp->mAugmentTestLanArmed = true;
		mApp->KillDialog(DIALOG_AUGMENT_TEST);
		if (aSolo)
		{
			mApp->KillBoard();
			mApp->ShowGameSelector();
		}
		mApp->ShowRelayLobby();
	}
	else if (aLeft && (TabButton(2).Contains(p) || (!aLan && (TabButton(0).Contains(p) || TabButton(1).Contains(p)))))
	{
		mTab = TabButton(0).Contains(p) ? Tab::Perks : TabButton(1).Contains(p) ? Tab::Plants : Tab::Battle;
		mPage = 0;
	}
	else if (mTab == Tab::Battle)
	{
		if (!aLan && Map.Contains(p))
			aSetup.map = aCycle(aSetup.map, 5);
		else if (!aLan && Sun.Contains(p))
			aSetup.sun = std::clamp(aSetup.sun + aDelta * 500, 0, 9500);
		else if (!aLan && Stars.Contains(p))
			aSetup.stars = aCycle(aSetup.stars, 4);
		else if (!aLan && Imitater.Contains(p) && std::ranges::find(aSetup.seeds, SEED_IMITATER) != aSetup.seeds.end())
			aSetup.imitater = static_cast<SeedType>(aCycle(aSetup.imitater, SEED_IMITATER));
		else if (ZombieChoice.Contains(p))
			aSetup.zombie = aCycle(aSetup.zombie, static_cast<int>(Zombies.size()));
		else if (RowChoice.Contains(p))
			aSetup.row = aCycle(aSetup.row, 6);
		else if (aLeft && (aSolo || aLan) && Spawn.Contains(p))
			SpawnZombie();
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
				ChangeStack(*VisiblePerks()[anIndex], aDelta);
			else if (aLeft)
			{
				const auto aSeed = static_cast<SeedType>(anIndex);
				if (!std::erase(aSetup.seeds, aSeed) && aSetup.seeds.size() < LoadoutLimit)
					aSetup.seeds.push_back(aSeed);
			}
			break;
		}
	}
}

void AugmentTestDialog::KeyDown(KeyCode theKey)
{
	if (theKey == KEYCODE_ESCAPE || theKey == KEYCODE_F8)
		mApp->KillDialog(DIALOG_AUGMENT_TEST);
}
