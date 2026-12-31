#include "../System/WeatherOverlaySystem.h"
#include "Lawn/System/EgyptSandstormSystem.h"
#include "Lawn/System/ExtensionPlants.h"
#include "AugmentTestDialog.h"
#include "AugmentTestDraftDialog.h"
#include "RelaySlateUi.h"

#include "../../LawnApp.h"
#include "../../Resources.h"
#include "../../PvzpLib/PvzpStringFile.h"
#include "../Board.h"
#include "../LawnCommon.h"
#include "../SeedPacket.h"
#include "../Zombie.h"
#include "../System/EnemyHex.h"
#include "../System/ScoreModeRules.h"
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
Rect TabButton(int i) { return Rect(29 + i * 109, 61, 105, 36); }
Rect ListRow(int i) { return Rect(34, 148 + i * 49, 644, 44); }
Rect RemoveStackButton(int i) { return Rect(534, ListRow(i).mY, 46, 44); }
Rect AddStackButton(int i) { return Rect(632, ListRow(i).mY, 46, 44); }
const Rect Prev(34, 403, 122, 39), Next(166, 403, 122, 39), Tier(448, 104, 230, 39);
const Rect Start(34, 460, 152, 42), Baseline(194, 460, 152, 42), Lan(354, 460, 181, 42), Back(543, 460, 135, 42);

// Battle tab rects (height >= 34px)
const Rect Map(34, 106, 208, 36), Sun(250, 106, 210, 36), Stars(468, 106, 210, 36);
const Rect Imitater(34, 150, 314, 36), ZombieChoice(356, 150, 322, 36);
const Rect RowChoice(34, 194, 148, 36), Spawn(190, 194, 158, 36), ClearZombies(356, 194, 156, 36), AutoWaves(520, 194, 158, 36);
const Rect Pause(34, 238, 208, 36), Step(250, 238, 210, 36), NoSeedCooldown(468, 238, 210, 36);
const Rect GraveColumn(34, 282, 208, 36), SpawnGrave(250, 282, 210, 36), DeployMowers(468, 282, 210, 36);
const Rect PuppeteerButton(34, 378, 146, 36);
const Rect SandstormButton(186, 378, 156, 36);
const Rect WeatherButton(348, 378, 186, 36);
const Rect WeatherPhaseButton(540, 378, 138, 36);
const Rect BossPhaseBtn(34, 330, 156, 36), BossSkillBtn(198, 330, 156, 36), BossFireBtn(362, 330, 156, 36), BossWinBtn(526, 330, 152, 36);

// Draft tab rects
const Rect DraftCoins(34, 110, 234, 38), DraftCoins0(276, 110, 62, 38), DraftCoins500(344, 110, 72, 38), DraftCoins2000(422, 110, 82, 38), DraftModeBtn(512, 110, 166, 38);
const Rect DraftPreviewSlot(34, 350, 316, 38);
const Rect DraftPreset(34, 158, 316, 38), DraftOverride(358, 158, 320, 38);
const Rect DraftOpenPlant(34, 206, 208, 38), DraftOpenHex(250, 206, 210, 38), DraftResetInherit(468, 206, 210, 38);
const Rect DraftQueue53(34, 254, 316, 38), DraftQueue21(358, 254, 320, 38);
const Rect DraftTransClean(34, 302, 316, 38), DraftTransPolluted(358, 302, 320, 38);

// Enemy / Modes / Settlement tab rects
const Rect EnemySub0(34, 104, 168, 36), EnemySub1(210, 104, 168, 36), EnemySub2(386, 104, 168, 36), EnemyClearBtn(562, 104, 116, 36);
const Rect RunModeBtn(34, 152, 210, 38), RunStageBtn(252, 152, 210, 38), RunDiffBtn(470, 152, 208, 38);
const Rect ScorePrepBtn(34, 200, 156, 38), ScoreFightBtn(198, 200, 156, 38), ScoreRushBtn(362, 200, 156, 38), ScoreStackBtn(526, 200, 152, 38);
const Rect ScoreClearBtn(34, 248, 208, 38), ScoreP4Btn(250, 248, 210, 38), RaceVoteBtn(468, 248, 210, 38);
const Rect SimPlayersBtn(34, 298, 208, 38), SimMowersBtn(250, 298, 210, 38), RaceClearBtn(468, 298, 210, 38);
const Rect FinScoreWin(34, 346, 156, 38), FinScoreLose(198, 346, 156, 38), FinRaceWin(362, 346, 156, 38), FinRaceLose(526, 346, 152, 38);
const Rect SimSelfTrophyBtn(34, 396, 316, 38), SimTeamTrophyBtn(358, 396, 320, 38);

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
	{{ZOMBIE_TOMB_RAISER}, "ZOMBIE_TOMB_RAISER", "Tomb Raiser Zombie"},
};

std::string MapName(LawnApp& app, int map)
{
	switch (map)
	{
	case 1: return app.GetString("HEX_TEST_MAP_NIGHT", "Night");
	case 2: return app.GetString("HEX_TEST_MAP_POOL", "Pool");
	case 3: return app.GetString("HEX_TEST_MAP_FOG", "Fog");
	case 4: return app.GetString("HEX_TEST_MAP_ROOF", "Roof");
	case 5: return app.GetString("HEX_TEST_MAP_EGYPT", "Ancient Egypt");
	case 6: return app.GetString("HEX_TEST_MAP_DARK_AGES", "Dark Ages");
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

std::string PresetName(LawnApp& app, AugmentTestDraftPreset p)
{
	switch (p)
	{
	case AugmentTestDraftPreset::CleanThreeTiers: return app.GetString("HEX_TEST_PRESET_CLEAN", "Preset: Clean S/G/P");
	case AugmentTestDraftPreset::PollutedThreeTiers: return app.GetString("HEX_TEST_PRESET_POLLUTED", "Preset: Polluted S/G/P");
	case AugmentTestDraftPreset::FourStateMixed: return app.GetString("HEX_TEST_PRESET_MIXED", "Preset: 4-State Mixed");
	case AugmentTestDraftPreset::DoublePromoteReady: return app.GetString("HEX_TEST_PRESET_DOUBLE", "Preset: 2-Step Ready");
	default: return app.GetString("HEX_TEST_PRESET_RANDOM", "Preset: Random");
	}
}

std::string OverrideName(LawnApp& app, AugmentTestRefreshOverride ov)
{
	switch (ov)
	{
	case AugmentTestRefreshOverride::NoPreview: return app.GetString("HEX_TEST_OV_NONE", "No preview");
	case AugmentTestRefreshOverride::ForceAmplify: return app.GetString("HEX_TEST_OV_AMPLIFY", "Amplify next");
	case AugmentTestRefreshOverride::ForcePact: return app.GetString("HEX_TEST_OV_PACT", "Pact next");
	case AugmentTestRefreshOverride::ForceDoublePrismatic: return app.GetString("HEX_TEST_OV_DOUBLE", "Prismatic next");
	default: return app.GetString("HEX_TEST_OV_DEFAULT", "Refresh: Default Odds");
	}
}

std::string RunModeName(LawnApp& app, AugmentTestRunMode mode)
{
	switch (mode)
	{
	case AugmentTestRunMode::Score: return app.GetString("HEX_TEST_MODE_SCORE", "Mode: Score");
	case AugmentTestRunMode::Race: return app.GetString("HEX_TEST_MODE_RACE", "Mode: Race");
	default: return app.GetString("HEX_TEST_MODE_STANDARD", "Mode: Standard");
	}
}
}

AugmentTestDialog::AugmentTestDialog(LawnApp* theApp)
	: LawnDialog(theApp, DIALOG_AUGMENT_TEST, true, theApp->GetString("HEX_TEST_TITLE", "Augment Test"), "", "", BUTTONS_NONE)
{
	if (theApp->mAugmentTestActive || theApp->IsLanAugmentTest())
		mTab = Tab::Battle;
}

std::vector<const RelayPerkDefinition*> AugmentTestDialog::VisiblePerksForQuality(RelayPerkQuality theQuality)
{
	std::vector<const RelayPerkDefinition*> aPerks;
	for (const auto& aPerk : GetRelayPerkDefinitions())
		if (aPerk.SupportsQuality(theQuality))
			aPerks.push_back(&aPerk);
	return aPerks;
}

std::vector<const RelayPerkDefinition*> AugmentTestDialog::VisiblePerks() const
{
	return VisiblePerksForQuality(mQuality);
}

static std::vector<size_t> ActiveEnemyHexIndices()
{
	std::vector<size_t> out;
	for (size_t i = 0; i < EnemyHexDefinitions.size(); ++i)
		if (!EnemyHexDefinitions[i].retired)
			out.push_back(i);
	return out;
}

int AugmentTestDialog::ItemCount() const
{
	if (mTab == Tab::Perks)
		return static_cast<int>(VisiblePerks().size());
	if (mTab == Tab::Plants)
		return SEED_IMITATER + 1 + ExtensionPlants::AvailableCount();
	if (mTab == Tab::Enemy)
	{
		if (mEnemySub == EnemySub::EnemyHex)
			return static_cast<int>(ActiveEnemyHexIndices().size());
		if (mEnemySub == EnemySub::Corruption)
			return static_cast<int>(PersonalCorruptionAffixDefinitions.size());
	}
	return 0;
}

void AugmentTestDialog::ChangeStack(const RelayPerkDefinition& thePerk, int theDelta)
{
	if (theDelta > 0 && !thePerk.SupportsQuality(mQuality))
		return;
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
		PvzpDrawString(g, aLabel, x, y, RelaySlateUi::BodyFont(), aColor, DS_ALIGN_LEFT);
	};
	aButton(TabButton(0), mApp->GetString("RELAY_AUGMENT_LIST", "Augments"), mTab != Tab::Perks);
	aButton(TabButton(1), mApp->GetString("HEX_TEST_PLANTS", "Plants"), mTab != Tab::Plants);
	aButton(TabButton(2), mApp->GetString("HEX_TEST_BATTLE", "Battle Setup"), mTab != Tab::Battle);
	if (!aLan)
	{
		aButton(TabButton(3), mApp->GetString("HEX_TEST_STAGE", "Stage Rules"), mTab != Tab::Stage);
		aButton(TabButton(4), mApp->GetString("HEX_TEST_TAB_DRAFT", "Draft/4-State"), mTab != Tab::Draft);
		aButton(TabButton(5), mApp->GetString("HEX_TEST_TAB_ENEMY", "Enemy/End"), mTab != Tab::Enemy);
	}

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
		aButton(ClearZombies, mApp->GetString("HEX_TEST_CLEAR_ZOMBIES", "Clear Zombies"), aSolo);
		if (!aLan)
		{
			aButton(AutoWaves, aSetup.autoWaves ?
				mApp->GetString("HEX_TEST_AUTO_WAVES_ON", "Auto Waves: On") :
				mApp->GetString("HEX_TEST_AUTO_WAVES_OFF", "Auto Waves: Off"));
		}
		aButton(Pause, mApp->mAugmentTestPaused ? mApp->GetString("HEX_TEST_RESUME", "Resume battle") :
			mApp->GetString("HEX_TEST_PAUSE", "Pause battle"), aSolo);
		aButton(Step, mApp->GetString("HEX_TEST_STEP", "Advance one tick"), aSolo);
		aButton(NoSeedCooldown, aSetup.noSeedCooldown ?
			mApp->GetString("HEX_TEST_NO_SEED_COOLDOWN_ON", "No seed cooldown: On") :
			mApp->GetString("HEX_TEST_NO_SEED_COOLDOWN_OFF", "No seed cooldown: Off"));
		const int aColumn = aSetup.graveColumn + 1;
		aButton(GraveColumn, std::vformat(mApp->GetString("HEX_TEST_GRAVE_COLUMN", "Gravestone column {}"), std::make_format_args(aColumn)));
		aButton(SpawnGrave, mApp->GetString("HEX_TEST_SPAWN_GRAVE", "Spawn gravestone"), aSolo || aLan);
		if (!aLan)
			aButton(DeployMowers, aSetup.deployMowers ?
				mApp->GetString("HEX_TEST_MOWERS_ON", "Deploy mowers: On") :
				mApp->GetString("HEX_TEST_MOWERS_OFF", "Deploy mowers: Off"));
		if (aSolo)
		{
			const auto curWeather = Weather::Current(*mApp->mBoard);
			aButton(WeatherButton, mApp->GetString("RELAY_WEATHER", "Weather") + " / " + Weather::Name(*mApp, curWeather));
			aButton(WeatherPhaseButton, mApp->GetString("HEX_TEST_ADVANCE_WEATHER", "Advance Weather"),
				curWeather != Weather::Kind::Clear && !mApp->mBoard->IsRelayScorePrep());
		}
		if (aSolo && mApp->mBoard->IsBossTestStage())
		{
			aButton(BossPhaseBtn, mApp->GetString("HEX_TEST_BOSS_NEXT_PHASE", "Boss Next Phase"));
			aButton(BossSkillBtn, mApp->GetString("HEX_TEST_BOSS_ICEBALL", "Boss Ice Ball"));
			aButton(BossFireBtn, mApp->GetString("HEX_TEST_BOSS_FIREBALL", "Boss Fire Ball"));
			aButton(BossWinBtn, mApp->GetString("HEX_TEST_BOSS_VICTORY", "Boss Victory"));
		}

		if (aSolo && !mApp->mBoard->IsBossTestStage())
		{
			aButton(PuppeteerButton, mApp->GetString("HEX_TEST_BOSS_PUPPETEER", "Puppeteer"));
			const bool egypt = AugmentTestSetup::EffectiveSandboxMapTheme(aSetup.map, aSetup.stage) == MapTheme::AncientEgypt;
			aButton(SandstormButton, mApp->GetString("HEX_TEST_SPAWN_SANDSTORM", "Trigger Sandstorm"),
				egypt && EgyptSandstormSystem::IsActiveOnBoard(*mApp->mBoard));

		}

		aText(aLan ? mApp->GetString("HEX_TEST_LAN_APPLY_HINT", "Apply edits to your lawn. The room sets the map.") :
			mApp->GetString("HEX_TEST_REOPEN", "Tap Test during battle to reopen this panel."), 36, 433);
	}
	else if (mTab == Tab::Draft)
	{
		aButton(DraftCoins, std::vformat(mApp->GetString("HEX_TEST_COINS", "Coins {}"), std::make_format_args(aSetup.coins)));
		aButton(DraftCoins0, "0");
		aButton(DraftCoins500, "500");
		aButton(DraftCoins2000, "2000");
		aButton(DraftModeBtn, aSetup.draftScoreMode ?
			mApp->GetString("HEX_TEST_DRAFT_MODE_SCORE", "Draft: Score") :
			mApp->GetString("HEX_TEST_DRAFT_MODE_RACE", "Draft: Race"));
		aButton(DraftPreset, PresetName(*mApp, aSetup.hexPreset));
		int previewNumber = aSetup.previewSlot + 1;
		aButton(DraftPreviewSlot, std::vformat(mApp->GetString("HEX_TEST_OV_SLOT", "Preview slot {}"), std::make_format_args(previewNumber)));
		aButton(DraftOverride, OverrideName(*mApp, aSetup.refreshOverride));
		aButton(DraftOpenPlant, mApp->GetString("HEX_TEST_OPEN_PLANT_DRAFT", "Open Plant Draft"), aSolo);
		aButton(DraftOpenHex, mApp->GetString("HEX_TEST_OPEN_HEX_DRAFT", "Open Hex Draft"), aSolo);
		aButton(DraftResetInherit, mApp->GetString("HEX_TEST_RESET_INHERIT", "Reset Plant Sun Tier"));
		aButton(DraftQueue53, mApp->GetString("HEX_TEST_QUEUE_53", "Simulate Queue (5P+3H)"), aSolo);
		aButton(DraftQueue21, mApp->GetString("HEX_TEST_QUEUE_21", "Simulate Queue (2P+1H)"), aSolo);
		aButton(DraftTransClean, mApp->GetString("HEX_TEST_TRANS_CLEAN", "Transmutation (Clean)"), aSolo);
		aButton(DraftTransPolluted, mApp->GetString("HEX_TEST_TRANS_POLLUTED", "Transmutation (Polluted)"), aSolo);
		aText(mApp->GetString("HEX_TEST_DRAFT_HINT", "Start test first, then launch real draft & 4-state UIs."), 36, 420);
	}
	else if (mTab == Tab::Enemy)
	{
		const std::string aEnemyHexFallback = std::format("Enemy Hex ({})", ActiveEnemyHexIndices().size());
		aButton(EnemySub0, mApp->GetString("HEX_TEST_SUB_ENEMY_HEX", aEnemyHexFallback.c_str()), mEnemySub != EnemySub::EnemyHex);
		aButton(EnemySub1, mApp->GetString("HEX_TEST_SUB_CORRUPT", "Corruption (9)"), mEnemySub != EnemySub::Corruption);
		aButton(EnemySub2, mApp->GetString("HEX_TEST_SUB_MODES", "Modes & Finish"), mEnemySub != EnemySub::ModesAndFinish);
		aButton(EnemyClearBtn, mApp->GetString("HEX_TEST_CLEAR_ALL", "Clear All"),
			mEnemySub != EnemySub::ModesAndFinish || aSetup.simSelfTrophy != 0 || aSetup.simTeammateTrophyPct != 0);

		if (mEnemySub == EnemySub::ModesAndFinish)
		{
			aButton(RunModeBtn, RunModeName(*mApp, aSetup.runMode));
			if (aSetup.runMode == AugmentTestRunMode::Race)
			{
				aButton(RunStageBtn, std::vformat(mApp->GetString("HEX_TEST_RACE_STAGE", "Stage {}"), std::make_format_args(aSetup.raceStageIndex)));
				const int diffIdx = std::clamp(aSetup.raceDifficulty, 0, 3);
				const std::string diffName = diffIdx == 0 ? mApp->GetString("RELAY_ROOM_FAST", "Fast") :
					diffIdx == 2 ? mApp->GetString("RELAY_ROOM_HARD", "Hard") :
					diffIdx == 3 ? mApp->GetString("RELAY_ROOM_EXTREME", "Extreme") :
					mApp->GetString("RELAY_ROOM_NORMAL", "Normal");
				aButton(RunDiffBtn, std::vformat(mApp->GetString("HEX_TEST_RACE_DIFF", "Diff: {}"), std::make_format_args(diffName)));
			}
			else
			{
				const int pIdx = aSetup.scoreStageIndex;
				aButton(RunStageBtn, std::vformat(mApp->GetString("HEX_TEST_SCORE_STAGE", "Score P{}"), std::make_format_args(pIdx)));
				aButton(RunDiffBtn, mApp->GetString("HEX_TEST_MODE_APPLY_HINT", "Apply via Start"), false);
			}
			aButton(ScorePrepBtn, mApp->GetString("HEX_TEST_SCORE_PREP", "Enter 0CD Prep"), aSolo);
			aButton(ScoreFightBtn, mApp->GetString("HEX_TEST_SCORE_FIGHT", "Start Combat"), aSolo);
			aButton(ScoreRushBtn, mApp->GetString("HEX_TEST_SCORE_RUSH", "Unlock Rush Ring"), aSolo);
			aButton(ScoreStackBtn, mApp->GetString("HEX_TEST_SCORE_STACK", "Add x2.00 Layer"), aSolo);
			aButton(ScoreClearBtn, mApp->GetString("HEX_TEST_SCORE_CLEAR", "Stage Recycle Clear"), aSolo);
			aButton(ScoreP4Btn, mApp->GetString("HEX_TEST_SCORE_P4_10S", "P4 Timer -> 10s"), aSolo);
			aButton(RaceVoteBtn, mApp->GetString("HEX_TEST_RACE_VOTE", "Trigger Hex Vote"), aSolo);
			aButton(RaceClearBtn, mApp->GetString("HEX_TEST_RACE_CLEAR", "Race Stage Clear"), aSolo);
			aButton(SimPlayersBtn, std::vformat(mApp->GetString("HEX_TEST_SIM_PLAYERS", "Sim Players: {}"), std::make_format_args(aSetup.simPlayerCount)));
			aButton(SimMowersBtn, std::vformat(mApp->GetString("HEX_TEST_SIM_MOWERS", "Sim Mowers: {}"), std::make_format_args(aSetup.simMowersLeft)));
			aButton(FinScoreWin, mApp->GetString("HEX_TEST_FIN_SCORE_WIN", "Score Victory"), aSolo);
			aButton(FinScoreLose, mApp->GetString("HEX_TEST_FIN_SCORE_LOSE", "Score Defeat"), aSolo);
			aButton(FinRaceWin, mApp->GetString("HEX_TEST_FIN_RACE_WIN", "Race Victory"), aSolo);
			aButton(FinRaceLose, mApp->GetString("HEX_TEST_FIN_RACE_LOSE", "Race Defeat"), aSolo);
			const int selfTrophy = std::clamp(aSetup.simSelfTrophy, 0, 2);
			const std::string trophyName = selfTrophy == 2 ? mApp->GetString("HEX_TEST_TROPHY_GOLD", "Gold")
				: selfTrophy == 1 ? mApp->GetString("HEX_TEST_TROPHY_SILVER", "Silver")
				: mApp->GetString("HEX_TEST_TROPHY_NONE", "None");
			aButton(SimSelfTrophyBtn, std::vformat(mApp->GetString("HEX_TEST_SIM_TROPHY_SELF", "Sim Trophy: {}"), std::make_format_args(trophyName)));
			const int teamPct = std::clamp(aSetup.simTeammateTrophyPct, 0, 6);
			aButton(SimTeamTrophyBtn, std::vformat(mApp->GetString("HEX_TEST_SIM_TROPHY_TEAM", "Sim Team Aura: +{}%"), std::make_format_args(teamPct)));
		}
		else
		{
			for (int i = 0; i < Rows && mPage * Rows + i < ItemCount(); ++i)
			{
				const int idx = mPage * Rows + i;
				const Rect aRect = ListRow(i);
				g->SetColor(aRect.Contains(aMouse) ? Color(79, 72, 66) : Color(53, 47, 43));
				g->FillRect(aRect);
				if (mEnemySub == EnemySub::EnemyHex)
				{
					const auto activeIndices = ActiveEnemyHexIndices();
					const size_t hexIdx = activeIndices[static_cast<size_t>(idx)];
					const auto& def = EnemyHexDefinitions[hexIdx];
					const std::string tierTag = "[" + RelayQualityLabel(mApp, static_cast<RelayPerkQuality>(def.tier)) + "] ";
					aText(tierTag + mApp->GetString(def.nameKey, def.name), aRect.mX + 10, aRect.mY + 27);
					const bool on = aSetup.enemyHexes[hexIdx];
					aText(on ? mApp->GetString("HEX_TEST_STATE_ON", "ON") : mApp->GetString("HEX_TEST_STATE_OFF", "OFF"),
						aRect.mX + 585, aRect.mY + 27, on ? Color(148, 240, 148) : Color(170, 170, 170));
				}
				else
				{
					const auto& def = PersonalCorruptionAffixDefinitions[static_cast<size_t>(idx)];
					const int t = aSetup.personalCorruptionTiers[static_cast<size_t>(idx)];
					auto label=mApp->GetString(def.nameKey,def.name);
					if (aSetup.draftScoreMode && t==3 && idx<6 && !IsEnemyHexRetired(ScoreTraits[static_cast<size_t>(idx)]))
					{
						const auto& trait=EnemyHexDefinitions[size_t(ScoreTraits[idx])];
						label=mApp->GetString(trait.nameKey,trait.name);
					}
					else if (const int v=aSetup.Effective(idx);v>0)
					{
						if (def.IsMultiplicativeBp())
						{
							label += " -" + FormatBpPercent(v);
							if (v >= def.CapBp()) label += mApp->GetString("RELAY_CORRUPT_CAP", " (capped)");
						}
						else
						{
							label+=std::format(" {}{}{}",idx<4?"+":"-",v,idx<5?"%":"");
							if (v>=def.Cap()) label+=mApp->GetString("RELAY_CORRUPT_CAP"," (capped)");
						}
					}
					aText(label,aRect.mX+10,aRect.mY+27);
					const std::string tLabel = t == 0 ? mApp->GetString("HEX_TEST_STATE_OFF", "OFF")
						: RelayQualityLabel(mApp, static_cast<RelayPerkQuality>(t));
					aText(tLabel, aRect.mX + 575, aRect.mY + 27, t > 0 ? Color(255, 196, 128) : Color(170, 170, 170));
				}
			}
			aButton(Prev, mApp->GetString("RELAY_ROOMS_PREVIOUS", "Previous"), mPage > 0);
			aButton(Next, mApp->GetString("RELAY_ROOMS_NEXT", "Next"), (mPage + 1) * Rows < ItemCount());
		}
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
	if ((aSpawn.kind == ZOMBIE_EXPLORER && !ExtensionPlants::ExplorerAvailable()) ||
		(aSpawn.kind == ZOMBIE_TOMB_RAISER && !ExtensionPlants::TombRaiserAvailable()))
	{
		mNotice = mApp->GetString("RELAY_ROOM_ERR_EXTENSIONS", "Install the matching extension pack and restart the game.");
		return;
	}
	if (!aBoard->RowCanHaveZombieType(aSetup.row, aSpawn.kind) ||
		((aSpawn.kind == ZOMBIE_EXPLORER || aSpawn.kind == ZOMBIE_TOMB_RAISER) && aBoard->mHasWaterwayMap) ||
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
	else if (aLeft && (TabButton(0).Contains(p) || TabButton(1).Contains(p) || TabButton(2).Contains(p) ||
		(!aLan && (TabButton(3).Contains(p) || TabButton(4).Contains(p) || TabButton(5).Contains(p)))))
	{
		if (TabButton(0).Contains(p)) mTab = Tab::Perks;
		else if (TabButton(1).Contains(p)) mTab = Tab::Plants;
		else if (TabButton(2).Contains(p)) mTab = Tab::Battle;
		else if (TabButton(3).Contains(p)) mTab = Tab::Stage;
		else if (TabButton(4).Contains(p)) mTab = Tab::Draft;
		else mTab = Tab::Enemy;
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
	else if (mTab == Tab::Draft)
	{
		if (DraftCoins.Contains(p))
			aSetup.coins = std::clamp(aSetup.coins + aDelta * 100, 0, 99990);
		else if (aLeft && DraftCoins0.Contains(p))
			aSetup.coins = 0;
		else if (aLeft && DraftCoins500.Contains(p))
			aSetup.coins = 500;
		else if (aLeft && DraftCoins2000.Contains(p))
			aSetup.coins = 2000;
		else if (aLeft && DraftModeBtn.Contains(p))
			aSetup.draftScoreMode = !aSetup.draftScoreMode;
		else if (DraftPreset.Contains(p))
			aSetup.hexPreset = static_cast<AugmentTestDraftPreset>(aCycle(static_cast<int>(aSetup.hexPreset), 5));
		else if (DraftPreviewSlot.Contains(p))
			aSetup.previewSlot = aCycle(aSetup.previewSlot, 3);
		else if (DraftOverride.Contains(p))
			aSetup.refreshOverride = static_cast<AugmentTestRefreshOverride>(aCycle(static_cast<int>(aSetup.refreshOverride), 5));
		else if (aLeft && DraftResetInherit.Contains(p))
			aSetup.plantInheritTiers.fill(0);
		else if (aLeft && aSolo)
		{
			if (DraftOpenPlant.Contains(p))
				mApp->ShowAugmentTestDraft(static_cast<int>(AugmentTestDraftDialog::Mode::PlantSingle));
			else if (DraftOpenHex.Contains(p))
				mApp->ShowAugmentTestDraft(static_cast<int>(AugmentTestDraftDialog::Mode::HexSingle));
			else if (DraftQueue53.Contains(p))
				mApp->ShowAugmentTestDraft(static_cast<int>(AugmentTestDraftDialog::Mode::ScoreQueue), 5, 3);
			else if (DraftQueue21.Contains(p))
				mApp->ShowAugmentTestDraft(static_cast<int>(AugmentTestDraftDialog::Mode::ScoreQueue), 2, 1);
			else if (DraftTransClean.Contains(p))
				mApp->ShowAugmentTestDraft(static_cast<int>(AugmentTestDraftDialog::Mode::TransmutationClean));
			else if (DraftTransPolluted.Contains(p))
				mApp->ShowAugmentTestDraft(static_cast<int>(AugmentTestDraftDialog::Mode::TransmutationPolluted));
		}
	}
	else if (mTab == Tab::Enemy)
	{
		if (aLeft && EnemySub0.Contains(p)) { mEnemySub = EnemySub::EnemyHex; mPage = 0; }
		else if (aLeft && EnemySub1.Contains(p)) { mEnemySub = EnemySub::Corruption; mPage = 0; }
		else if (aLeft && EnemySub2.Contains(p)) { mEnemySub = EnemySub::ModesAndFinish; mPage = 0; }
		else if (aLeft && EnemyClearBtn.Contains(p))
		{
			if (mEnemySub == EnemySub::EnemyHex) aSetup.enemyHexes.fill(false);
			else if (mEnemySub == EnemySub::Corruption) { aSetup.personalCorruptionTiers.fill(0); aSetup.pickedStats.fill(0); aSetup.pickedMultiplicativeBp[0].clear(); aSetup.pickedMultiplicativeBp[1].clear(); aSetup.pickedTraits=0; aSetup.pickedCorruptionHistory.clear(); }
			else if (mEnemySub == EnemySub::ModesAndFinish) { aSetup.simSelfTrophy = 0; aSetup.simTeammateTrophyPct = 0; }
		}
		else if (mEnemySub == EnemySub::ModesAndFinish)
		{
			if (RunModeBtn.Contains(p))
			{
				aSetup.runMode = static_cast<AugmentTestRunMode>(aCycle(static_cast<int>(aSetup.runMode), 3));
				aSetup.autoWaves = aSetup.runMode != AugmentTestRunMode::Standard;
				if (aSetup.runMode == AugmentTestRunMode::Score && aSetup.sun == 3000)
					aSetup.sun = ScoreModeRules::OpeningSun();
			}
			else if (RunStageBtn.Contains(p))
			{
				if (aSetup.runMode == AugmentTestRunMode::Race)
					aSetup.raceStageIndex = aCycle(aSetup.raceStageIndex - 1, 7) + 1;
				else
					aSetup.scoreStageIndex = aCycle(aSetup.scoreStageIndex - 1, 4) + 1;
			}
			else if (aSetup.runMode == AugmentTestRunMode::Race && RunDiffBtn.Contains(p))
				aSetup.raceDifficulty = aCycle(aSetup.raceDifficulty, 4);
			else if (SimPlayersBtn.Contains(p))
				aSetup.simPlayerCount = aCycle(aSetup.simPlayerCount - 1, 4) + 1;
			else if (SimMowersBtn.Contains(p))
				aSetup.simMowersLeft = aCycle(aSetup.simMowersLeft, 8);
			else if (SimSelfTrophyBtn.Contains(p))
				aSetup.simSelfTrophy = aCycle(aSetup.simSelfTrophy, 3);
			else if (SimTeamTrophyBtn.Contains(p))
				aSetup.simTeammateTrophyPct = aCycle(aSetup.simTeammateTrophyPct, 7);
			else if (aLeft && aSolo)
			{
				if (ScorePrepBtn.Contains(p)) { mApp->mBoard->EnterTestScorePrep(); mApp->KillDialog(DIALOG_AUGMENT_TEST); }
				else if (ScoreFightBtn.Contains(p)) { mApp->mBoard->ExitTestScorePrep(); mApp->KillDialog(DIALOG_AUGMENT_TEST); }
				else if (ScoreRushBtn.Contains(p)) { mApp->mBoard->UnlockTestScoreRush(); mApp->KillDialog(DIALOG_AUGMENT_TEST); }
				else if (ScoreStackBtn.Contains(p)) { mApp->mBoard->AddTestScoreRushLayer(200); mApp->KillDialog(DIALOG_AUGMENT_TEST); }
				else if (ScoreClearBtn.Contains(p)) { mApp->mBoard->TriggerTestScoreStageClear(); mApp->KillDialog(DIALOG_AUGMENT_TEST); }
				else if (ScoreP4Btn.Contains(p)) { mApp->mBoard->FastForwardTestScoreP4(10000); mApp->KillDialog(DIALOG_AUGMENT_TEST); }
				else if (RaceClearBtn.Contains(p)) { mApp->mBoard->TriggerTestRaceStageClear(); mApp->KillDialog(DIALOG_AUGMENT_TEST); }
				else if (RaceVoteBtn.Contains(p)) { mApp->mBoard->TriggerTestEnemyHexVote(); mApp->KillDialog(DIALOG_AUGMENT_TEST); }
				else if (FinScoreWin.Contains(p)) { mApp->mBoard->TriggerTestFinish(true, true); mApp->KillDialog(DIALOG_AUGMENT_TEST); }
				else if (FinScoreLose.Contains(p)) { mApp->mBoard->TriggerTestFinish(true, false); mApp->KillDialog(DIALOG_AUGMENT_TEST); }
				else if (FinRaceWin.Contains(p)) { mApp->mBoard->TriggerTestFinish(false, true); mApp->KillDialog(DIALOG_AUGMENT_TEST); }
				else if (FinRaceLose.Contains(p)) { mApp->mBoard->TriggerTestFinish(false, false); mApp->KillDialog(DIALOG_AUGMENT_TEST); }
			}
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
				const int idx = mPage * Rows + i;
				if (mEnemySub == EnemySub::EnemyHex)
				{
					const auto activeIndices = ActiveEnemyHexIndices();
					const size_t hexIdx = activeIndices[static_cast<size_t>(idx)];
					aSetup.enemyHexes[hexIdx] = !aSetup.enemyHexes[hexIdx];
				}
				else
					aSetup.personalCorruptionTiers[static_cast<size_t>(idx)] = aCycle(aSetup.personalCorruptionTiers[static_cast<size_t>(idx)],
						(idx == 6 || (aSetup.draftScoreMode && (idx == 4 || idx >= 7))) ? 3 : 4);
				break;
			}
		}
	}
	else if (mTab == Tab::Battle)
	{
		if (aLeft && aSolo && WeatherButton.Contains(p))
		{
			Weather::Cycle(*mApp->mBoard);
			MarkDirty();
			return;
		}
		if (aLeft && aSolo && WeatherPhaseButton.Contains(p))
		{
			if (Weather::AdvanceSandboxPhase(*mApp->mBoard))
			{
				mApp->mAugmentTestPaused = false;
				mApp->KillDialog(DIALOG_AUGMENT_TEST);
			}
			return;
		}
		if (aLeft && aSolo && !mApp->mBoard->IsBossTestStage() && SandstormButton.Contains(p))
		{
			if (AugmentTestSetup::EffectiveSandboxMapTheme(aSetup.map, aSetup.stage) == MapTheme::AncientEgypt &&
				mApp->mBoard->IsRelayScorePrep())
				mNotice = mApp->GetString("HEX_TEST_SANDSTORM_PREP", "Finish Prep before triggering a sandstorm.");
			else if (AugmentTestSetup::EffectiveSandboxMapTheme(aSetup.map, aSetup.stage) == MapTheme::AncientEgypt &&
				EgyptSandstormSystem::TriggerImmediateSandstorm(*mApp->mBoard))
			{
				mApp->mAugmentTestPaused = false;
				mApp->KillDialog(DIALOG_AUGMENT_TEST);
			}
			return;
		}
		if (aLeft && aSolo && !mApp->mBoard->IsBossTestStage() &&
			PuppeteerButton.Contains(p))
		{
			auto* board = mApp->mBoard;
			if (!board->IsPuppeteerLanding(7, aSetup.row))
			{
				mNotice = mApp->GetString("HEX_TEST_INVALID_LANE", "That zombie cannot enter this lane.");
				return;
			}
			if (board->SpawnPuppeteerBoss(aSetup.row))
			{
				mApp->mAugmentTestPaused = false;
				mApp->KillDialog(DIALOG_AUGMENT_TEST);
			}
			return;
		}

		if (!aLan && aSetup.stage != AugmentTestStage::WaterwayTracks && Map.Contains(p))
			aSetup.map = aCycle(aSetup.map, AugmentTestSetup::kMapCount);
		else if (Sun.Contains(p))
		{
			aSetup.sun = std::clamp(aSetup.sun + aDelta * 500, 0, 9500);
			if (aSolo)
				mApp->mBoard->mSunMoney = aSetup.sun;
		}
		else if (Stars.Contains(p))
		{
			aSetup.stars = aCycle(aSetup.stars, 4);
			if (aSolo)
				mApp->mAugmentTestStars = aSetup.stars;
		}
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
		else if (aLeft && aSolo && ClearZombies.Contains(p))
		{
			mApp->mBoard->ClearAllTestZombies();
			mApp->KillDialog(DIALOG_AUGMENT_TEST);
		}
		else if (aLeft && !aLan && AutoWaves.Contains(p))
			aSetup.autoWaves = !aSetup.autoWaves;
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
		else if (aLeft && aSolo && mApp->mBoard->IsBossTestStage())
		{
			if (BossPhaseBtn.Contains(p)) { mApp->mBoard->AdvanceTestBossPhase(); mApp->KillDialog(DIALOG_AUGMENT_TEST); }
			else if (BossSkillBtn.Contains(p)) { mApp->mBoard->TriggerTestBossAction(1, false); mApp->KillDialog(DIALOG_AUGMENT_TEST); }
			else if (BossFireBtn.Contains(p)) { mApp->mBoard->TriggerTestBossAction(1, true); mApp->KillDialog(DIALOG_AUGMENT_TEST); }
			else if (BossWinBtn.Contains(p)) { mApp->mBoard->TriggerTestBossVictory(); mApp->KillDialog(DIALOG_AUGMENT_TEST); }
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
