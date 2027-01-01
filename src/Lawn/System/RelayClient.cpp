#include "WeatherOverlaySystem.h"
#include "LawnWeatherHud.h"
#include "SpectatorFramePipeline.h"
#include "ActiveGameConfig.h"
#include "BossActionRules.h"
#include "ExtensionPlants.h"
#include "PuppeteerSideTable.h"
#include "TombRaiserSideTable.h"
#include "SolarSageSideTable.h"
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#endif

#include "RelayClient.h"
#include "RelayQuickSunHud.h"
#include "LawnEnvironment.h"
#include "BattleLighting.h"
#include "Chat.h"
#include "RelayOnline.h"
#include "RelaySyncEncoderV2.h"
#include "RelayCoopStream.h"
#include "RelaySyncReplicaV2.h"
#include "RelayTransport.h"
#include "RelaySpectatorView.h"
#include "ZombieElementComponent.h"
#include "../Board.h"
#include "../Coin.h"
#include "../CursorObject.h"
#include "../Cutscene.h"
#include "../LawnMower.h"
#include "../SeedPacket.h"
#include "../Zombie.h"
#include "../../GameConstants.h"
#include "../../LawnApp.h"
#include "../Widget/SeedChooserScreen.h"
#include "../Widget/CoopHudView.h"
#include "../Widget/CoopStageWidget.h"
#include "graphics/GLInterface.h"
#include "widget/Dialog.h"
#include "widget/WidgetManager.h"
#include "PlantStarSave.h"
#include "PlayerInfo.h"
#include "../../PvzpLib/Attachment.h"
#include "../../PvzpLib/Reanimator.h"
#include "../../PvzpLib/EffectSystem.h"
#include "Common.h"
#include "FileSystem.h"
#include "misc/KeyCodes.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <charconv>
#include <cstdio>
#include <deque>
#include <filesystem>
#include <fstream>
#include <format>
#include <functional>
#include <limits>
#include <map>
#include <optional>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <tuple>
#include <mutex>
#include <utility>
#include <vector>

namespace
{
constexpr int RelayMowerSlotCount = 7;
constexpr unsigned RelayMaxMowerMask = (1U << RelayMowerSlotCount) - 1U;
constexpr int RelayMaxDifficulty = 3;
constexpr int kMaxScoreModeSunBudget = 200000;
constexpr int kMaxRaceOpeningSun = 4000;

// Never echo an unrecognised first word. It can itself be a credential or payload.
std::string_view SafeRoomCommand(std::string_view line)
{
	static constexpr std::string_view commands[] = {
		"PVZ", "ERR", "GAMECFG", "GAMECFG_DATA", "JOINED", "SYNC_REV", "SYNC_OK", "EXTENSIONS",
		"MEMBER", "ROOM", "ALLOW_SPECTATE", "GAME_MODE", "OPENING_SUN", "STAGE_SUN", "STAGE",
		"WAVE", "PREP", "ENDLESS", "RUSH_STATE", "SCORE", "NEXT_STAGE", "SCORE_LEDGER",
		"PLANT_PREVIEW", "HELD_AUGMENTS", "AUGMENT", "AUGMENT_REROLL_FX", "PERSONAL_CORRUPTIONS",
		"RESULTCAP", "RESULTS", "RESULTROW", "DEFEATSCENE", "STATE", "BOSS", "PUPPETEER", "SPECTATE",
		"WATCH_SELF", "WATCH_SEAT", "COOP_SELF", "COOP_SEAT", "COOP_SUN", "CHAT_MSG",
		"KICK_VOTE",
		"ZOMBIE", "SUN", "CARD", "CARDHEX", "REFUND", "CHARMKILLXP", "ICEFIELDS"
	};
	const auto token = line.substr(0, line.find_first_of(" \t\r\n"));
	for (auto command : commands)
		if (token == command)
			return command;
	return "UNKNOWN";
}

constexpr unsigned RelayZombieWalkingBobsled = 1U << 3;
constexpr unsigned RelayZombieVaseHasteShift = 8;
constexpr unsigned RelayZombieVaseHasteMask = 0xffU << RelayZombieVaseHasteShift;
constexpr unsigned RelayZombieSubtypeStateShift = 16;
constexpr unsigned RelayZombieSubtypeStateMask = 0x3fffU << RelayZombieSubtypeStateShift;
constexpr unsigned RelayZombieP2Charm = 1U << 6;
constexpr unsigned RelayZombieNoSunDrop = 1U << 7;
constexpr unsigned RelayZombieP2Element = 1U << 30;
constexpr unsigned RelayZombieP2Pyro = 1U << 31;
constexpr unsigned RelayZombieCoopEffectMask = RelayZombieP2Charm | RelayZombieP2Element | RelayZombieP2Pyro;

void AccumulateDamage(uint64_t& total, uint32_t amount)
{
	total += std::min<uint64_t>(amount, std::numeric_limits<uint64_t>::max() - total);
}

bool IsBreachableRelayZombie(int kind, bool mindControlled = false)
{
	return (kind >= ZOMBIE_NORMAL && kind <= ZOMBIE_POGO) ||
		(kind >= ZOMBIE_LADDER && kind <= ZOMBIE_IMP) ||
		kind == ZOMBIE_REDEYE_GARGANTUAR || kind == ZOMBIE_EXPLORER ||
		kind == ZOMBIE_TOMB_RAISER ||
		(mindControlled && (kind == ZOMBIE_YETI || (kind >= ZOMBIE_PEA_HEAD && kind <= ZOMBIE_TALLNUT_HEAD)));
}

constexpr size_t SpectatorPacketLimit = 1200;
constexpr size_t SpectatorFragmentBytes = 1177;
constexpr size_t SpectatorFragmentLimit = 28;
constexpr uint64_t SpectatorSecondNs = 1'000'000'000;
constexpr size_t SpectatorUploadHeader = 23;
constexpr size_t SpectatorLanRate = 400 * 1024;
constexpr uint64_t SpectatorStatsMs = 5000;
constexpr size_t OnlineSpectatorHeader = 18;
constexpr size_t OnlineSpectatorPayloadLimit = 32956;

void AppendSpectatorNumber(std::string& packet, uint32_t value)
{
	for (unsigned shift = 0; shift < 32; shift += 8)
		packet.push_back(static_cast<char>((value >> shift) & 0xff));
}

uint32_t SpectatorNumber(const char* bytes)
{
	uint32_t value = 0;
	for (unsigned i = 0; i < 4; ++i)
		value |= static_cast<uint32_t>(static_cast<unsigned char>(bytes[i])) << (8 * i);
	return value;
}
constexpr uint64_t RelayHeartbeatMs = 2000;
constexpr uint64_t RelaySilenceMs = 11000;
constexpr uint64_t RelayOnlineAdmissionMs = 17000;
constexpr uint64_t RelayLobbyResumeMs = 30000;
constexpr uint64_t RelayMatchResumeMs = 300000;
constexpr uint64_t RelayFinishMaxMs = 11000;
constexpr int RelayDiscoveryPort = 27016;
constexpr int RelayRoomHandshakeVersion = 52;
constexpr unsigned RelayZombieDiggerWithoutAxe = 1U << 4;
constexpr unsigned RelayZombieJackWithoutBox = 1U << 5;
constexpr std::string_view RelayDiscoveryQuery = "PVZ_RELAY_DISCOVER 4";

bool ReadRelayElement(std::istream& input, ZombieElementComponent& element)
{
	std::string tag;
	int type, state, triggerPlant, frostbite;
	if (!(input >> tag >> type >> state >> element.gaugeBp >> element.ticks >> element.decayTicks
		>> element.poisonExtendedTicks >> element.dotRemainingScaled >> triggerPlant >> element.owner
		>> element.dotRateScaled >> element.dotCarryScaled >> frostbite >> element.corrosionTicks
		>> element.mistSlowTicks) || tag != "ELEMENT" ||
		type < 0 || type > 255 || state < 0 || state > 255 || triggerPlant < SEED_NONE ||
		(triggerPlant != SEED_NONE && !IsChooserSeed(triggerPlant)) || (frostbite != 0 && frostbite != 1))
		return false;
	element.type = static_cast<decltype(element.type)>(type);
	element.state = static_cast<decltype(element.state)>(state);
	element.triggerPlant = static_cast<SeedType>(triggerPlant);
	element.frostbite = frostbite != 0;
	return element.IsValid();
}

struct RelayArmor
{
	HelmType helm = HELMTYPE_NONE;
	HelmType extraHelm = HELMTYPE_NONE;
	int extraHelmHp = 0;
	ShieldType shield = SHIELDTYPE_NONE;
	bool enraged = false;
	int initialArmorExperience = 0;
	struct EnemyHexCarry
	{
		int bodyMax, helmMax, extraMax, shieldMax, initialPoints, initialMax, age;
		int barrierTriggered, barrierHp, barrierTicks, lethalBuffed, repairTicks, secondhandArmorMask;
	};
	std::optional<EnemyHexCarry> enemyHex;
	int initialScoreBp = -1;
};

struct RelayElementSlot
{
	ElementType type = ElementType::None;
	int gaugeBp = 0;
	int age = 0;
};

bool ReadRelayElementSlots(std::istream& input, std::array<RelayElementSlot, 2>& slots)
{
	input >> std::ws;
	if (input.peek() != 'S')
		return true;
	std::string tag;
	if (!(input >> tag) || tag != "SLOTS")
		return false;
	for (auto& slot : slots)
	{
		int type;
		if (!(input >> type >> slot.gaugeBp >> slot.age) ||
			type < 0 || type > static_cast<int>(ElementType::Shock) ||
			slot.gaugeBp < 0 || slot.gaugeBp >= ZombieElementComponent::FullGauge ||
			slot.age < 0 || slot.age > ZombieElementComponent::MaxSlotAge ||
			(type == 0 ? (slot.gaugeBp != 0 || slot.age != 0) : slot.gaugeBp == 0))
			return false;
		slot.type = static_cast<ElementType>(type);
	}
	return slots[0].type == ElementType::None || slots[0].type != slots[1].type;
}

bool ReadRelayReactions(std::istream& input, ZombieElementReactions& reactions)
{
	input >> std::ws;
	if (input.peek() != 'R')
		return true;
	std::string tag;
	if (!(input >> tag) || tag != "REACTIONS")
		return false;
	if (!std::apply([&](auto&... fields) { return bool((input >> ... >> fields)); },
		ZombieElementReactions::Fields(reactions)))
		return false;
	input >> std::ws;
	const auto next = input.peek();
	if ((next == '-' || (next >= '0' && next <= '9')) && !(input >> reactions.mShockCdTimer))
		return false;
	return reactions.IsValid();
}

bool ReadRelayElementResistance(std::istream& input, ZombieElementResistance& resistance)
{
	input >> std::ws;
	if (input.peek() != 'W')
		return true;
	std::string tag;
	if (!(input >> tag) || tag != "WARD")
		return false;
	for (auto& timer : resistance.ticks)
		if (!(input >> timer))
			return false;
	return resistance.IsValid();
}

struct RelayBlindBox
{
	bool isBlindBox = false;
	int shellHp = 0;
	bool isSunEgg = false;
	int realKind = 0;
	int realHelm = 0;
	int realExtraHelm = 0;
	int realShield = 0;
	int realBodyMax = 0;
};

bool ReadRelayBlindBox(std::istream& input, RelayBlindBox& blindBox)
{
	int flag = 0, sunEgg = 0;
	if (!(input >> flag >> blindBox.shellHp >> sunEgg >> blindBox.realKind >> blindBox.realHelm >>
		blindBox.realExtraHelm >> blindBox.realShield >> blindBox.realBodyMax) ||
		flag != 1 || (sunEgg != 0 && sunEgg != 1) ||
		blindBox.shellHp <= 0 || blindBox.shellHp > Zombie::BlindBoxShellHealth() ||
		blindBox.realKind < ZOMBIE_NORMAL || blindBox.realKind >= NUM_ZOMBIE_TYPES ||
		blindBox.realKind == ZOMBIE_TOMB_RAISER ||
		blindBox.realHelm < HELMTYPE_NONE || blindBox.realHelm > HELMTYPE_TALLNUT ||
		blindBox.realExtraHelm < HELMTYPE_NONE || blindBox.realExtraHelm > HELMTYPE_FOOTBALL ||
		blindBox.realShield < SHIELDTYPE_NONE || blindBox.realShield > SHIELDTYPE_LADDER ||
		blindBox.realBodyMax < 0 || blindBox.realBodyMax > 150000)
		return false;
	blindBox.isBlindBox = true;
	blindBox.isSunEgg = sunEgg != 0;
	return true;
}

struct RelayCharm
{
	bool mindControlled = false;
	int relayDirection = 0;
	int charmOwnerSeat = -1;
	int specialPhase = 0;
	int bodyMax = 0;
	int healthPercent = 0;
	int damagePercent = 0;
	int helmMax = 0, extraMax = 0, shieldMax = 0, relayArmor = 0;
};

bool ReadRelayCharm(std::istream& input, RelayCharm& charm, const PersonalCorruption& personal)
{
	int mc = 0, dir = 0, owner = -1, phase = 0;
	std::string extra;
	const int maxCharmBody = std::min(1000000, 150000 + (150000 * static_cast<int>(personal.hpBonusPct)) / 100);
	const int maxArmorLimit = std::min(200000, 10000 + (10000 * static_cast<int>(personal.armorBonusPct)) / 100);
	if (!(input >> mc >> dir >> owner >> phase >> charm.bodyMax >> charm.healthPercent >> charm.damagePercent) ||
		mc != 1 || (dir != 0 && dir != 1) ||
		(owner != -1 && (owner < 1 || owner > 4)) || phase < 0 || phase > 2 ||
		charm.bodyMax <= 0 || charm.bodyMax > maxCharmBody ||
		charm.healthPercent < 0 || charm.healthPercent > 100 ||
		charm.damagePercent < 0 || charm.damagePercent > 100)
		return false;
	input >> std::ws;
	if (!input.eof() &&
		(!(input >> charm.helmMax >> charm.extraMax >> charm.shieldMax >> charm.relayArmor) || (input >> extra) ||
			charm.helmMax < 0 || charm.helmMax > maxArmorLimit || charm.extraMax < 0 || charm.extraMax > maxArmorLimit ||
			charm.shieldMax < 0 || charm.shieldMax > maxArmorLimit || charm.relayArmor < 0 || charm.relayArmor > 1))
		return false;
	charm.mindControlled = mc != 0;
	charm.relayDirection = dir;
	charm.charmOwnerSeat = owner;
	charm.specialPhase = phase;
	return true;
}

bool ReadRelayPersonalCorruption(std::istream& input, PersonalCorruption& personal)
{
	int hp = 0, armor = 0, speed = 0, bite = 0, elem = 0, mask = 0, globalDrBp = 0, explosiveResistBp = 0;
	if (!(input >> hp >> armor >> speed >> bite >> elem >> mask >> globalDrBp >> explosiveResistBp) ||
		hp < 0 || hp > 2000 || armor < 0 || armor > 100 || speed < 0 || speed > 500 ||
		bite < 0 || bite > 2000 || elem < 0 || elem > 60 || mask < 0 || mask > 0x3F ||
		globalDrBp < 0 || globalDrBp > 10000 || explosiveResistBp < 0 || explosiveResistBp > 10000)
		return false;
	personal.hpBonusPct = static_cast<uint16_t>(hp);
	personal.armorBonusPct = static_cast<uint16_t>(armor);
	personal.speedBonusPct = static_cast<uint16_t>(speed);
	personal.biteBonusPct = static_cast<uint16_t>(bite);
	personal.elemResistPct = static_cast<uint16_t>(elem);
	personal.prismaticMask = static_cast<uint8_t>(mask);
	personal.globalDrBp = static_cast<uint16_t>(globalDrBp);
	personal.explosiveResistBp = static_cast<uint16_t>(explosiveResistBp);
	return true;
}

bool ReadRelayTailTag(std::istream& input, const std::string& tag, PersonalCorruption& personal, RelayBlindBox& blindBox, RelayCharm& charm)
{
	std::string current = tag;
	if (current == "PHEX")
	{
		if (!ReadRelayPersonalCorruption(input, personal))
			return false;
		if (!(input >> current))
			return input.eof();
	}
	if (current == "BLINDBOX")
	{
		if (!ReadRelayBlindBox(input, blindBox))
			return false;
		std::string nextTag;
		if (input >> nextTag)
			return nextTag == "CHARM" && ReadRelayCharm(input, charm, personal);
		return input.eof();
	}
	return current == "CHARM" && ReadRelayCharm(input, charm, personal);
}

bool ReadRelayArmor(std::istream& input, std::optional<RelayArmor>& armor, PersonalCorruption& personal, RelayBlindBox& blindBox, RelayCharm& charm, int kind, int helmHp, int shieldHp)
{
	std::string tag, extra;
	if (!(input >> tag))
		return input.eof();
	if (tag == "PHEX" || tag == "BLINDBOX" || tag == "CHARM")
		return ReadRelayTailTag(input, tag, personal, blindBox, charm);

	int helm, extraHelm, extraHelmHp, shield, enraged;
	if (tag != "ARMOR" || !(input >> helm >> extraHelm >> extraHelmHp >> shield >> enraged) ||
		helm < HELMTYPE_NONE || helm > HELMTYPE_TALLNUT ||
		extraHelm < HELMTYPE_NONE || extraHelm > HELMTYPE_FOOTBALL ||
		shield < SHIELDTYPE_NONE || shield > SHIELDTYPE_LADDER ||
		extraHelmHp < 0 || (enraged != 0 && enraged != 1) ||
		((helm == HELMTYPE_NONE) != (helmHp == 0)) ||
		((extraHelm == HELMTYPE_NONE) != (extraHelmHp == 0)) ||
		((shield == SHIELDTYPE_NONE) != (shieldHp == 0)))
		return false;

	const auto helmType = static_cast<HelmType>(helm);
	const auto extraType = static_cast<HelmType>(extraHelm);
	const auto shieldType = static_cast<ShieldType>(shield);
	int xp = 0, scoreBp = -1;
	std::optional<RelayArmor::EnemyHexCarry> enemyHex;
	std::string nextToken;
	if (input >> nextToken)
	{
		if (nextToken == "VALUE" && (!(input >> scoreBp >> nextToken) || scoreBp < 0 || scoreBp > 15000))
			return false;
		if (nextToken == "PHEX" || nextToken == "BLINDBOX" || nextToken == "CHARM")
		{
			if (!ReadRelayTailTag(input, nextToken, personal, blindBox, charm))
				return false;
		}
		else
		{
			const auto [ptr, ec] = std::from_chars(nextToken.data(), nextToken.data() + nextToken.size(), xp);
			if (ec != std::errc{} || ptr != nextToken.data() + nextToken.size())
				return false;
			if (input >> extra)
			{
				if (extra == "PHEX" || extra == "BLINDBOX" || extra == "CHARM")
				{
					if (!ReadRelayTailTag(input, extra, personal, blindBox, charm))
						return false;
				}
				else
				{
					RelayArmor::EnemyHexCarry hex{};
					if (extra != "HEX" || !(input >> hex.bodyMax >> hex.helmMax >> hex.extraMax >> hex.shieldMax >>
						hex.initialPoints >> hex.initialMax >> hex.age >> hex.barrierTriggered >> hex.barrierHp >>
						hex.barrierTicks >> hex.lethalBuffed >> hex.repairTicks >> hex.secondhandArmorMask) ||
						hex.bodyMax <= 0 || hex.helmMax < helmHp || hex.extraMax < extraHelmHp || hex.shieldMax < shieldHp ||
						hex.initialPoints < 0 || hex.initialPoints > 32 || hex.initialMax < hex.bodyMax ||
						hex.age < 0 || hex.age > 4800 || hex.barrierTriggered < 0 || hex.barrierTriggered > 1 ||
						hex.barrierHp < 0 || hex.barrierHp > 500 || hex.barrierTicks < 0 || hex.barrierTicks > 400 ||
						(hex.barrierHp > 0 && (!hex.barrierTriggered || !hex.barrierTicks)) ||
						hex.lethalBuffed < 0 || hex.lethalBuffed > 1 || hex.repairTicks < 0 || hex.repairTicks >= 300 ||
						hex.secondhandArmorMask < 0 || hex.secondhandArmorMask > 7)
						return false;
					enemyHex = hex;
					if (input >> extra)
					{
						if (!ReadRelayTailTag(input, extra, personal, blindBox, charm))
							return false;
					}
				}
			}
		}
	}
	const int maxBodyLimit = std::min(1000000, 100000 + (100000 * static_cast<int>(personal.hpBonusPct)) / 100);
	const int maxArmorLimit = std::min(200000, 10000 + (10000 * static_cast<int>(personal.armorBonusPct)) / 100);
	if (enemyHex && (enemyHex->bodyMax > maxBodyLimit || enemyHex->helmMax > maxArmorLimit ||
		enemyHex->extraMax > maxArmorLimit || enemyHex->shieldMax > maxArmorLimit ||
		enemyHex->initialMax > maxBodyLimit + maxArmorLimit * 3))
		return false;
	if ((charm.helmMax || charm.extraMax || charm.shieldMax || charm.relayArmor) &&
		(charm.helmMax < helmHp || charm.extraMax < extraHelmHp || charm.shieldMax < shieldHp))
		return false;
	const bool relayArmor = charm.relayArmor || (enemyHex && enemyHex->lethalBuffed);
	const auto maxArmor = [&](int hp, int carriedMax) {
		if (hp <= 0)
			return 0;
		if (enemyHex)
			return carriedMax;
		const int pct = 100 + std::max(charm.mindControlled ? 100 : 0, static_cast<int>(personal.armorBonusPct));
		return std::min(maxArmorLimit, static_cast<int>((static_cast<int64_t>(hp) * pct + 50) / 100));
	};
	if ((kind == ZOMBIE_EXPLORER || kind == ZOMBIE_TOMB_RAISER) && (helmHp || extraHelmHp || shieldHp)) return false;
	if (Zombie::UsesPlainLayeredTracks(static_cast<ZombieType>(kind)))
	{
		if (helmHp > maxArmor(Zombie::LayeredHelmHealth(helmType), enemyHex ? enemyHex->helmMax : 0) ||
			extraHelmHp > maxArmor(Zombie::LayeredHelmHealth(extraType), enemyHex ? enemyHex->extraMax : 0) ||
			shieldHp > maxArmor(Zombie::LayeredShieldHealth(shieldType), enemyHex ? enemyHex->shieldMax : 0) ||
			(kind == ZOMBIE_DUCKY_TUBE && (shieldHp > 0 || enraged != 0)) ||
			(shield == SHIELDTYPE_NEWSPAPER && enraged != 0))
			return false;
	}
	else if (kind == ZOMBIE_IMP)
	{
		if (helmHp > maxArmor(Zombie::LayeredHelmHealth(helmType), enemyHex ? enemyHex->helmMax : 0) ||
			extraHelmHp > 0 || shieldHp > 0 || enraged != 0)
			return false;
	}
	else
	{
		if (extraHelmHp > maxArmor(Zombie::LayeredHelmHealth(extraType), enemyHex ? enemyHex->extraMax : 0) ||
			(extraHelmHp > 0 && (!relayArmor || extraType != HELMTYPE_PAIL)) ||
			(enraged != 0 && (kind != ZOMBIE_NEWSPAPER || shieldHp != 0)))
			return false;
	}
	const int maxXp = kind == ZOMBIE_NORMAL ? 110 : kind == ZOMBIE_DUCKY_TUBE ? 80 : 0;
	if (xp < 0 || xp > maxXp || xp % 10 != 0)
		return false;
	armor = RelayArmor{helmType, extraType, extraHelmHp, shieldType, enraged != 0, xp, enemyHex, scoreBp};
	return true;
}

bool ReadRelaySpawn(const std::string& token, ZombieSpawn& spawn)
{
	if (token.empty() || token.back() == ':')
		return false;
	std::istringstream fields(token);
	int kind;
	if (!(fields >> kind) || kind < ZOMBIE_NORMAL || kind >= NUM_ZOMBIE_TYPES)
		return false;
	spawn.kind = static_cast<ZombieType>(kind);
	if (fields.eof())
		return true;
	if (!Zombie::SupportsLayeredArmor(spawn.kind))
		return false;

	char first, second, third;
	int helm, extraHelm, shield;
	if (!(fields >> first >> helm >> second >> extraHelm >> third >> shield) || !fields.eof() ||
		first != ':' || second != ':' || third != ':' || helm < HELMTYPE_NONE || helm > HELMTYPE_FOOTBALL ||
		extraHelm < HELMTYPE_NONE || extraHelm > HELMTYPE_FOOTBALL ||
		shield < SHIELDTYPE_NONE || shield > SHIELDTYPE_NEWSPAPER ||
		(spawn.kind == ZOMBIE_DUCKY_TUBE && shield != SHIELDTYPE_NONE))
		return false;

	spawn.helm = static_cast<HelmType>(helm);
	spawn.extraHelm = static_cast<HelmType>(extraHelm);
	spawn.shield = static_cast<ShieldType>(shield);
	return true;
}

std::string NewRelayToken()
{
	std::random_device random;
	return std::format("{:08x}{:08x}{:08x}{:08x}", random(), random(), random(), random());
}

bool IsRelayToken(std::string_view value)
{
	return !value.empty() && value.size() <= 128 && value.find_first_not_of(
		"0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-") == std::string_view::npos;
}

std::string EncodeRelayText(std::string_view text)
{
	if (text.empty())
		return "-";
	constexpr std::string_view digits = "0123456789abcdef";
	std::string encoded;
	encoded.reserve(text.size() * 2);
	for (unsigned char byte : text)
	{
		encoded += digits[byte >> 4];
		encoded += digits[byte & 15];
	}
	return encoded;
}

std::optional<std::string> DecodeRelayText(std::string_view encoded, unsigned maxBytes)
{
	if (encoded == "-")
		return std::string{};
	if (encoded.empty() || encoded.size() % 2 != 0 || encoded.size() > maxBytes * 2)
		return std::nullopt;
	constexpr std::string_view digits = "0123456789abcdef";
	std::string text;
	for (size_t i = 0; i < encoded.size(); i += 2)
	{
		const auto high = digits.find(encoded[i]);
		const auto low = digits.find(encoded[i + 1]);
		if (high == digits.npos || low == digits.npos)
			return std::nullopt;
		const auto byte = high * 16 + low;
		if (byte < 32 || byte == 127)
			return std::nullopt;
		text += static_cast<char>(byte);
	}
	return text;
}

std::string EncodeRoomSettings(const RelayClient::RoomSettings& settings)
{
	return std::format("{} {} {} {} {} {} {}", settings.capacity, settings.difficulty, settings.port,
		settings.allowSpectate ? 1 : 0, EncodeRelayText(settings.name), EncodeRelayText(settings.password),
		static_cast<int>(settings.gameMode));
}

std::string EncodeOnlineRoomSettings(const RelayClient::RoomSettings& settings)
{
	return std::format("{} {} {} {} {} {}", settings.capacity, settings.difficulty,
		settings.allowSpectate ? 1 : 0, EncodeRelayText(settings.name), EncodeRelayText(settings.password),
		static_cast<int>(settings.gameMode));
}

#ifdef _WIN32
SDL_Process* gRelayHost = nullptr;
std::string gRelayHostSecret;

std::optional<std::string> RelayHostRequest(std::string_view request, uint64_t timeout)
{
	if (!gRelayHost)
		return std::nullopt;
	auto* input = SDL_GetProcessInput(gRelayHost);
	auto* output = SDL_GetProcessOutput(gRelayHost);
	if (!input || !output)
		return std::nullopt;
	const auto deadline = SDL_GetTicks() + timeout;
	size_t written = 0;
	std::string response;
	while (SDL_GetTicks() < deadline)
	{
		if (written < request.size())
			written += SDL_WriteIO(input, request.data() + written, request.size() - written);
		else
		{
			char buffer[128];
			response.append(buffer, SDL_ReadIO(output, buffer, sizeof(buffer)));
			const auto end = response.find('\n');
			if (end != std::string::npos)
			{
				response.resize(end);
				if (!response.empty() && response.back() == '\r')
					response.pop_back();
				return response;
			}
			if (response.size() > 128)
				break;
		}
		if (SDL_WaitProcess(gRelayHost, false, nullptr))
			break;
		SDL_Delay(5);
	}
	return std::nullopt;
}

struct RelayDiscovery
{
	struct Entry
	{
		RelayClient::RoomListing room;
		uint64_t lastSeen;
	};

	SOCKET socket = INVALID_SOCKET;
	bool winsock = false;
	uint64_t nextQuery = 0;
	std::map<std::string, Entry> rooms;

	~RelayDiscovery()
	{
		if (socket != INVALID_SOCKET)
			closesocket(socket);
		if (winsock)
			WSACleanup();
	}

	bool Open()
	{
		if (!winsock)
		{
			WSADATA data{};
			winsock = WSAStartup(MAKEWORD(2, 2), &data) == 0;
		}
		if (!winsock)
			return false;
		socket = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
		if (socket == INVALID_SOCKET)
			return false;
		const int enabled = 1;
		u_long nonBlocking = 1;
		if (setsockopt(socket, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&enabled), sizeof(enabled)) == 0 &&
			ioctlsocket(socket, FIONBIO, &nonBlocking) == 0)
			return true;
		closesocket(socket);
		socket = INVALID_SOCKET;
		return false;
	}

	void Poll(uint64_t now)
	{
		if (socket == INVALID_SOCKET && !Open())
			return;
		if (now >= nextQuery)
		{
			for (const unsigned long ip : {static_cast<unsigned long>(INADDR_LOOPBACK), INADDR_BROADCAST})
			{
				sockaddr_in target{};
				target.sin_family = AF_INET;
				target.sin_addr.s_addr = htonl(ip);
				target.sin_port = htons(RelayDiscoveryPort);
				sendto(socket, RelayDiscoveryQuery.data(), static_cast<int>(RelayDiscoveryQuery.size()), 0,
					reinterpret_cast<const sockaddr*>(&target), sizeof(target));
			}
			nextQuery = now + 1000;
		}
		std::erase_if(rooms, [now](const auto& pair) { return now - pair.second.lastSeen > 3500; });
		for (int reads = 0; reads < 64; ++reads)
		{
			char buffer[1024];
			sockaddr_in source{};
			int sourceSize = sizeof(source);
			const int count = recvfrom(socket, buffer, sizeof(buffer), 0,
				reinterpret_cast<sockaddr*>(&source), &sourceSize);
			if (count <= 0)
				break;
			if (source.sin_family != AF_INET || ntohs(source.sin_port) != RelayDiscoveryPort)
				continue;
			std::istringstream input(std::string(buffer, count));
			RelayClient::RoomListing room;
			std::string command, name, host;
			int version, locked;
			if (!(input >> command >> version >> room.id >> room.port >> room.capacity >> room.occupied >>
				room.difficulty >> locked >> name >> host) || command != "PVZ_RELAY_ROOM" || version != 4 ||
				!IsRelayToken(room.id) || room.port < 1 || room.port > 65535 || room.capacity < 1 || room.capacity > 4 ||
				room.occupied < 1 || room.occupied > room.capacity || room.difficulty < 0 || room.difficulty > RelayMaxDifficulty ||
				(locked != 0 && locked != 1))
				continue;
			std::string started, allowSpectate, gameModeToken;
			if (input >> started)
			{
				room.started = started == "1";
				if (input >> allowSpectate)
				{
					room.allowSpectate = allowSpectate != "0";
					if (input >> gameModeToken)
						room.gameMode = gameModeToken == "1" ? RelayClient::GameMode::Score : RelayClient::GameMode::Race;
				}
			}
			const auto nameText = DecodeRelayText(name, 192);
			const auto hostText = DecodeRelayText(host, 192);
			char address[INET_ADDRSTRLEN];
			if (!nameText || !hostText || !inet_ntop(AF_INET, &source.sin_addr, address, sizeof(address)))
				continue;
			room.name = *nameText;
			room.host = *hostText;
			room.locked = locked != 0;
			room.address = address;
			const auto id = room.id;
			const auto old = rooms.find(id);
			if (old != rooms.end() && old->second.room.address == "127.0.0.1")
				room.address = old->second.room.address;
			if (rooms.size() < 128 || old != rooms.end())
				rooms.insert_or_assign(id, Entry{std::move(room), now});
		}
	}
};
#endif
}

bool RelayClient::ServerStatus::Read(const std::string& line, uint64_t now)
{
	std::istringstream fields(line);
	std::string prefix, version, extra;
	int clients, count, seconds, stage;
	if (!(fields >> prefix >> clients >> count >> seconds >> version >> stage) || prefix != "PVZ" ||
		(fields >> extra) || clients < 0 || count < 0 || seconds < 0 || seconds > 86400 ||
		version.size() > 48 || stage < 0 || stage > 5)
		return false;
	if (version == "-")
		version.clear();
	if (target != version || step != stage || (!version.empty() && now + seconds * 1000ULL > deadline + 10000))
		noticeUntil = now + 5000;
	target = version;
	step = stage;
	online = clients;
	rooms = count;
	deadline = now + seconds * 1000ULL;
	return true;
}

std::string RelayClient::ServerStatus::Notice(LawnApp& app, uint64_t now) const
{
	if (target.empty())
		return now < noticeUntil ? app.GetString("RELAY_ONLINE_MAINTENANCE_CANCEL", "Maintenance cancelled.") : "";
	const auto seconds = deadline > now ? (deadline - now + 999) / 1000 : 0;
	if (seconds >= 3600)
	{
		const auto hours = seconds / 3600;
		const auto minutes = (seconds % 3600) / 60;
		if (minutes > 0)
			return std::vformat(
				app.GetString("RELAY_ONLINE_MAINTENANCE_COUNTDOWN_HM", "Maintenance in {}h {}m (update to {})"),
				std::make_format_args(hours, minutes, target));
		return std::vformat(
			app.GetString("RELAY_ONLINE_MAINTENANCE_COUNTDOWN_H", "Maintenance in {}h (update to {})"),
			std::make_format_args(hours, target));
	}
	const auto time = std::format("{:02}:{:02}", seconds / 60, seconds % 60);
	return std::vformat(app.GetString("RELAY_ONLINE_MAINTENANCE_COUNTDOWN", "Maintenance in {} (update to {})"),
		std::make_format_args(time, target));
}

struct RelayClient::State
{
    std::vector<RelayClient::TeamPactRecord> teamPactRecords;
    uint64_t maxChatSeqSeen = 0;
    uint64_t pactChatIdFloor = 0;
    int lastRunStageIndex = 0;

    void ResetRunPactState(bool advanceFloor)
    {
        teamPactRecords.clear();
        if (advanceFloor)
        {
            pactChatIdFloor = std::max(pactChatIdFloor, maxChatSeqSeen);
        }
        else
        {
            maxChatSeqSeen = 0;
            pactChatIdFloor = 0;
        }
        lastRunStageIndex = 0;
    }

    struct PuppeteerInfo
    {
        uint64_t match = 0, stage = 0, generation = 0;
        unsigned status = 0, seat = 0;
        unsigned bossHp = 0, puppetHp = 0;
    } puppeteer{};

    struct PuppeteerLocal
    {
        uint64_t match = 0, stage = 0, generation = 0, retryAt = 0;
        unsigned bossHp = 0, puppetHp = 0;
        bool spawned = false, finished = false;
        Board* board = nullptr;
        uint64_t firstFailure = 0;
        unsigned failures = 0;
        PuppeteerSideTable::Progress progress{};

        void Restore(Zombie& boss) const
        {
            const auto& p = progress;
            auto& st = PuppeteerSideTable::GetOrCreate(boss);
            boss.mZombieAge = p.visitTicks + (p.arrived ? PuppeteerSideTable::ArrivalTicks : 0);
            st.tick = p.tick;
            st.skill = p.skill;
            st.departing = p.departing;
            st.travelTicks = p.departing ? 250 : 0;
            st.window = p.departing ? 650 : (p.exposedTicks ? p.tick + p.exposedTicks : 0);
            st.spawnFailures = p.spawnFailures;
            st.resume = p.round;
            st.puppetSpawnPending = p.round.active;
        }
    } puppeteerLocal;

	struct Request
	{
		std::string line;
		std::optional<ZombieID> zombie;
		int reservedSun = 0;
		int giftPacket = -1;
		bool bounce = false;
		int giftSender = 0;

		bool IsSunGift() const { return reservedSun != 0 && giftPacket < 0; }
	};
	struct Kill
	{
		uint64_t sequence;
		ZombieType kind;
		int armorExperience;
	};

	using DeliveryId = std::pair<int, uint64_t>;
	using ElementDamageId = std::tuple<int, uint64_t, SeedType, int, bool, uint64_t, uint32_t>;
	struct IncomingElement
	{
		DeliveryId id;
		SeedType source;
		int owner;
		bool inheritedPoison = false;
		uint64_t pyroReaction = 0;
	};
	struct DamageTotal
	{
		uint64_t amount = 0, sent = 0;
	};
	struct DamageReports
	{
		uint64_t epoch = 0, accepted = 0, local = 0;
		std::map<ElementDamageId, DamageTotal> elements;
		std::map<DeliveryId, DamageTotal> ice;
		bool boardCreated = false, rebuilding = false, doneSent = false;
	} damage;
	struct FinishSnapshot
	{
		FinishKind kind = FinishKind::None;
		uint64_t deadline = 0;
		std::vector<ResultRow> rows;
		DefeatScene defeatScene;
	} finishUpdate;
	uint64_t finishDeadline = 0;
	bool supportsRawBossInterrupt = false;
	bool supportsResults = false;
	bool supportsDefeatScene = false;

	struct Delivery
	{
		DeliveryId id;
		int kind = 0, row = 0, body = 0, helmet = 0, chill = 0;
		std::optional<RelayArmor> armor;
		int shield = 0;
		unsigned flags = 0;
		ZombieElementComponent element;
		std::array<RelayElementSlot, 2> elementSlots;
		ZombieElementReactions reactions;
		ZombieElementResistance resistance;
		int sun = 0;
		int seed = SEED_NONE, imitater = SEED_NONE;
		int starLevel = -1, imitaterStarLevel = -1;
		int slotDamage = 0, chosen = -1;
		std::optional<IceShroomCast> iceCast;
		PersonalCorruption personalCorruption{};
		RelayBlindBox blindBox;
		RelayCharm charm;
		ZombieBounceSource bounceSource = ZombieBounceSource::None;
		int bounceColumn = 0;
		bool hasBeenBounced = false;
		int allyThrows = 0;
		int allyThrowCooldown = 0;
		struct CharmKillXpDelivery
		{
			int stageIndex = 0;
			uint32_t xpAmount = 0;
			int64_t scorePoints = 0;
		};
		std::optional<CharmKillXpDelivery> charmKillXp;
	};

	struct GiftDebit
	{
		int cost;
		int sender;
		bool refunded = false;
	};

	std::map<uint64_t, Request> pending;
	std::map<ZombieID, int> breachRejectCounts;
	uint64_t enemyHexVoteSettledAt = 0;
	KickVote kickVote;
	std::deque<Kill> pendingKills;
	uint64_t nextKillSequence = 1, nextBossDmgSequence = 1;
	uint64_t plantRerollSeq = 0;
	uint64_t augmentRerollFxSeq = 0;
	std::optional<AugmentRerollFx> pendingAugmentRerollFx;
	struct BossDamageBatch
	{
		uint64_t sequence = 0, bend = 0;
		uint32_t amount = 0;
		struct Hit { uint32_t end; int repeater; SeedType source; int coopOperator; };
		std::vector<Hit> hitEnds;
		bool sent = false;
	};
	std::deque<BossDamageBatch> bossDamage;
	uint64_t interruptAction = 0;
	int interruptRawMilli = 0;
	uint64_t counteredBall = 0;
	// Prefix of pendingKills sent on the current connection and awaiting acknowledgment.
	size_t sentKills = 0;
	std::set<uint64_t> acceptedGifts;
	std::optional<RelayCoop::GiftQuote> spectatorGift;
	uint64_t nextSunGiftAt = 0;
	uint8_t SunGiftWaitSeconds(uint64_t now) const
	{
		if (std::ranges::any_of(pending, [](const auto& entry) { return entry.second.IsSunGift(); }))
			return 255;
		return nextSunGiftAt > now ? static_cast<uint8_t>((nextSunGiftAt - now + 999) / 1000) : 0;
	}
	std::set<uint64_t> pendingGiftRefunds;
	std::map<uint64_t, GiftDebit> debitedGifts;
	std::set<DeliveryId> spawnedZombies, spawnedGifts;
	std::set<DeliveryId> appliedIceCasts;
	std::set<DeliveryId> appliedCharmKillXps;
	std::map<ZombieID, IncomingElement> incomingElements;
	std::map<ZombieID, IncomingElement> incomingPyro;
	std::map<ZombieID, IncomingElement> incomingJalapenos;
	std::set<std::tuple<uint64_t, int, uint64_t, uint64_t>> appliedElementCredits;
	std::vector<Delivery> deliveries;
	std::vector<Teammate> teammates;
	std::optional<uint64_t> clearSent, replayAfter;
	std::optional<uint64_t> sentPlantSequence;
	uint64_t nextPlantReport = 0;
	std::string token, incoming;
	std::unique_ptr<RelayTransport> transport;
	std::function<std::unique_ptr<RelayTransport>()> makeTransport;
	int tcpPort = 0;
	uint64_t nextRequest = 1, revision = 0, retryAt = 0, lastContact = 0, nextPoll = 0;
	uint64_t nextRushSeq = 1, nextScoreKillSeq = 1, nextScoreHoardSeq = 1;
	std::vector<RushAck> pendingRushAcks;
	uint64_t createdAt = 0, disconnectedAt = 0, nextHeartbeat = 0;
	uint64_t departingDeadline = 0;
	uint32_t lanConnRefusedStreak = 0;
	uint32_t reconnectAttempts = 0;
	uint64_t foregroundAt = 0;
	int seat = 0;
	unsigned localUsedMowerRows = 0;
	unsigned receivedMowerRows = 0, exitedMowerRows = 0;
	std::optional<unsigned> activeMowerRows;
	char match = 'R';
	bool joined = false, ready = false, paused = false, manual = false;
	bool waitingForSync = false, sawRoomInSync = false, testKeys = false;
	uint64_t lastSyncRev = 0, pendingSyncRev = 0;
	bool joinRejected = false;
	bool joinedBefore = false;
	bool roomMode = false, roomClosed = false, hasRoomSnapshot = false;
	bool roomHelloQueued = false;
	bool onlineHelloQueued = false, onlineCreateStarted = false;
	bool suspended = false;
	int pendingPort = 0;
	std::optional<int> roomAvatar;
	RelayOnline::Server onlineServer;
	bool onlineWatching = false;
	int initialAvatar = 0;
	std::string lastCloudStatusLine;
	std::optional<RelayCloudSave::StatusInfo> pendingCloudToast;
	std::string consumedRestoreRunId;
	int consumedRestoreStageIndex = -1;
	std::string roomHello, expectedRoom, departing;
	std::optional<ExtensionPlants::Versions> localExtensions;
	std::optional<ExtensionPlants::Versions> pendingExtensions;
	std::string RoomHandshake(std::string hello)
	{
		if (!localExtensions) localExtensions = ExtensionPlants::LocalVersions();
		hello.pop_back(); // Replace the terminating newline.
		for (size_t i = 0; i < localExtensions->size(); ++i)
		{
			hello += i ? "," : " ext=";
			hello += std::to_string((*localExtensions)[i]);
		}
		return hello + '\n';
	}
	std::string configHash, configJson, activeConfigHash;
	std::size_t configLength = 0;
	ServerStatus serverStatus;
	std::optional<RoomSettings> pendingWaitingSettings;
	std::deque<std::string> roomErrors;
	RoomInfo room;
	std::vector<RoomMember> memberUpdates;
	struct CoopIdentity
	{
		RelayCoop::Role role = RelayCoop::Role::Solo;
		uint64_t outgoing = 0, incoming = 0;
	};
	std::optional<CoopIdentity> coopIdentity;
	bool coopProbe = false;
	bool gloveProbe = false, gloveHudSupported = false;
	bool watchProbe = false;
	int observerUpdate = 0;
	bool observerSeatsUpdate = false;
	std::array<RoomMember, 2> observerMembersUpdate;
	struct CoopState
	{
		struct Link
		{
			std::unique_ptr<RelayCoop::Channel> peer;
			uint64_t retryAt = 0;
		} control, frame;
		struct Input
		{
			RelayCoop::Header header;
			std::string payload;
			uint64_t sentGeneration = 0;
			uint64_t expiresAt = 0;
			uint64_t retryAt = 0;
		};
		struct Ack
		{
			uint64_t sequence, version;
			RelayCoop::Result result;
		};
		uint64_t match = 0, generation = 0, partnerGeneration = 0, nextSequence = 1, stateVersion = 0;
		uint64_t highestInput = 0;
		uint32_t revision = 0, publishSequence = 0, receivedSequence = 0;
		int seat = 0;
		RelayCoop::Role role = RelayCoop::Role::Solo;
		std::optional<RelayCoop::Phase> phase;
		bool boundState = false, sendSnapshot = false, partnerPauseHeld = false;
		RelayCoop::PauseState pause;
		std::deque<Input> pendingInputs;
		std::map<uint32_t, uint64_t> hotspotCooldownUntilMs;
		std::map<std::string, uint64_t> clickCooldownUntilMs;
		RelaySyncV2::ReplicaWorld battle;
		uint32_t rejectedFrames = 0;
		uint64_t nextAnchorRequest = 0;
		uint32_t cooldownFrame = 0, limitedInputs = 0, expiredInputs = 0;
		uint64_t nextStatsAckAt = 0, refreshHudAt = 0;
		// Milli-tokens. Unsent inputs reserve one each, retries spend only spare credit.
		uint64_t inputCredit = 4000, creditAt = 0;
		void RefillInputs(uint64_t now)
		{
			if (now <= creditAt)
				return;
			inputCredit = std::min<uint64_t>(4000, inputCredit + std::min<uint64_t>(1000, now - creditAt) * 12);
			creditAt = now;
		}
		std::deque<CoopInputReceipt> inputReceipts;
		std::deque<Ack> receipts;
		std::optional<RelayCoop::DualHudState> hud;
		std::string sentHud;
		uint64_t nextHudAt = 0;
		uint64_t nextStarsAt = 0;
		uint64_t savedStatsBatch = 0;
		uint64_t nextRefreshQueryAt = 0;
		bool partnerHeldAugments = false;
		bool partnerSuperGlove = false, partnerBattleSync = false, partnerGloveSlot = false, partnerGiftHud = false;
		RelayCoop::CursorState cursor;
		std::optional<RelayCoop::CursorState> sentCursor, peerCursor;
		uint64_t nextCursorAt = 0, refreshCursorAt = 0, peerCursorAt = 0;
		bool pixelCursor = false, peerHasPixels = false;
		uint64_t partnerAwayUntil = 0, nextViewSyncAt = 0, muteHistoryUntil = 0;
		bool viewUnavailable = false;
		uint16_t spacingMs = 17, serverSpacingMs = 0;
		uint32_t lastEncodedBytes = 0;
		std::string latestFrame;
		std::unique_ptr<CoopFrameEncoder> encoder;
		std::unique_ptr<CoopFrameDecoder> decoder;
		uint32_t captureSeq = 0;
		uint64_t nextCaptureAt = 0;
		uint64_t onlineNextCaptureNs = 0;
		uint64_t coopStatsSince = 0;
		double ewmaEncodedBytes = 6000.0;
		CoopSampleRing captureSamplesUs;
		CoopSampleRing compressSamplesUs;
		CoopSampleRing drawSamplesUs;
		uint64_t encodedBytesSum = 0;
		uint32_t encodedFrameCount = 0;
		uint32_t encodedPeakBytes = 0;
		uint32_t truncatedCritical = 0;
		uint32_t truncatedDecorative = 0;
		uint32_t hotspotHits = 0;
		uint32_t hotspotAttempts = 0;
		RelayCoopFrame::AudioEpochTracker audioEpoch;
		struct TimedAudioEvent
		{
			RelayCoopFrame::AudioEvent event;
			uint64_t capturedAt;
		};
		static constexpr size_t MaxAudioEvents = 32;
		static constexpr uint64_t AudioHistoryMs = 250;
		std::deque<TimedAudioEvent> pendingCaptureAudio;
		uint32_t nextAudioEventId = 0;
	} coop;
	std::map<std::pair<SeedType, PlantStarStat>, uint64_t> coopPendingStats;
	// Keep immutable submissions in wire order. Their lifetime is independent of Coin and Board.
	struct CoinTransfer
	{
		uint64_t batch;
		int amount;
		bool sent = false;
	};
	std::deque<CoinTransfer> coinTransfers;
	// CREDIT lines can straddle arbitrary TCP/FFI reads. The following non-credit
	// line terminates the transaction (including the terminal revocation error).
	std::vector<std::pair<uint64_t, int>> receivedCoins;
	uint64_t coinReceiptDeadline = 0;
	std::string coinReceiptError;
	uint64_t coinBatch = 0, nextCoinRetry = 0;
	static constexpr uint64_t CoinDrainWindowMs = 1700;
	uint64_t coinDrainDeadline = 0, coinDrainLimit = 0, nextDrainPoll = 0;

	std::string CoinLine(const CoinTransfer& transfer) const
	{
		return std::format("COOP_COINS {} {} {} SHARED\n", coopStatsPartner, transfer.batch,
			transfer.amount);
	}

	void PumpDeparture(uint64_t now)
	{
		if (!joined || departing.empty() || !coinDrainDeadline || (now < nextDrainPoll && now < coinDrainDeadline))
			return;
		// Only the acknowledged head may unlock the next batch, including on LEAVE.
		if (!coinTransfers.empty())
		{
			auto& transfer = coinTransfers.front();
			if (!Queue(CoinLine(transfer), now))
				return;
			transfer.sent = true;
		}
		if (now >= coinDrainDeadline)
		{
			coinDrainDeadline = 0;
			Queue(departing + '\n', now);
			return;
		}
		nextDrainPoll = now + 150;
		// DRAIN can return a standalone credit. PONG delimits it on the byte stream.
		Queue("COOP_COINS_DRAIN\nPING\n", now);
	}
	std::string coopStatsPayload;
	uint64_t coopStatsBatch = 0, nextCoopStatsAt = 0, coopStatsPartner = 0;
	std::set<std::pair<uint64_t, uint64_t>> coopAppliedRefreshes;

	bool TrackCoopStatsPartner()
	{
		const auto primary = std::ranges::find(room.members, room.self, &RoomMember::seat);
		const auto partner = primary != room.members.end() && primary->coopPartner ? primary->coopPartner->id : 0;
		if (partner && coopStatsPartner != partner)
		{
			coopPendingStats.clear();
			coinTransfers.clear();
			coopStatsPayload.clear();
			nextCoopStatsAt = 0;
			coopStatsPartner = partner;
		}
		return partner != 0;
	}

	// Older hosts ignore non-table capability strings of unknown length.
	static constexpr std::string_view ViewAway = "viewing_away=1", ViewHome = "viewing_away=0";

	void SetPartnerAway(bool away)
	{
		const bool changed = away != (coop.partnerAwayUntil != 0);
		coop.partnerAwayUntil = away ? SDL_GetTicks() + 6000 : 0;
		if (!changed)
			return;
		coop.peerCursor.reset();
		coop.pendingCaptureAudio.clear();
		if (coop.encoder)
			coop.encoder->Reset();
		coop.nextCaptureAt = coop.onlineNextCaptureNs = 0;
		coop.sentHud.clear();
		coop.nextHudAt = 0;
		SDL_Log("Relay coop host viewing_away=%d", away);
	}

	void ApplyCoopStars(Board& board, std::string_view payload)
	{
		if (payload == ViewAway || payload == ViewHome)
		{
			SetPartnerAway(payload == ViewAway && coop.phase == RelayCoop::Phase::Playing);
			return;
		}
		if (payload == RelayCoop::BattleSyncCapability)
		{
			coop.partnerBattleSync = true;
			return;
		}
		if (payload == RelayCoop::GloveSlotCapability)
		{
			coop.partnerGloveSlot = gloveHudSupported;
			return;
		}
		if (payload == RelayCoop::SuperGloveCapability)
		{
			coop.partnerSuperGlove = true;
			return;
		}
		if (payload == RelayCoop::HeldAugmentsCapability)
		{
			coop.partnerHeldAugments = true;
			return;
		}
		if (payload == RelayCoop::GiftHudCapability)
		{
			coop.partnerGiftHud = true;
			return;
		}
		if (payload.size() > NUM_SEEDS_IN_CHOOSER || payload.size() < SEED_PRIMAL_SUNFLOWER)
			return;
		std::array<uint8_t, NUM_SEEDS_IN_CHOOSER> stars{};
		for (int i = 0; i < static_cast<int>(payload.size()); ++i)
		{
			const auto* line = FindPlantStarLine(static_cast<SeedType>(i));
			const auto level = static_cast<uint8_t>(payload[i]);
			if (level > (line ? line->tiers.size() : 0))
				return;
			stars[i] = level;
		}
		board.mCoopPartnerStars = stars;
	}

	void SaveCoopStats(LawnApp& app, std::string_view payload)
	{
		using namespace RelayCoop;
		if (payload.size() < StatsSnapshotHeaderBytes || static_cast<uint8_t>(payload[0]) != StatsSnapshotKind)
			return;
		const auto batch = ReadLE<uint64_t>(payload.substr(1));
		const auto entries = ReadLE<uint16_t>(payload.substr(9));
		if (!batch || batch > INT64_MAX || !entries || entries > MaxStatsEntries ||
			payload.size() != StatsSnapshotHeaderBytes + entries * StatsEntryBytes)
			return;
		if (batch == coop.savedStatsBatch || std::ranges::any_of(coop.pendingInputs, [batch](const auto& input) {
			return input.payload.size() == 9 && input.payload.front() == static_cast<char>(InputAction::StatsSaved) &&
				ReadLE<uint64_t>(std::string_view(input.payload).substr(1)) == batch;
		}))
			return;
		PlantStarSave::Counters deltas;
		payload.remove_prefix(StatsSnapshotHeaderBytes);
		for (int i = 0; i < entries; ++i)
		{
			const auto seed = static_cast<uint8_t>(payload[0]), stat = static_cast<uint8_t>(payload[1]);
			const auto delta = ReadLE<uint64_t>(payload.substr(2));
			payload.remove_prefix(StatsEntryBytes);
			if (!IsChooserSeed(seed) || stat > static_cast<uint8_t>(PlantStarStat::PurifiedZombies) ||
				!delta || delta > INT64_MAX)
				return;
			const auto plant = PlantStarPlantKey(static_cast<SeedType>(seed));
			const auto key = PlantStarStatKey(static_cast<PlantStarStat>(stat));
			if (plant.empty() || key.empty() || !deltas[std::string(plant)].emplace(key, delta).second)
				return;
		}
		if (!deltas.empty())
		{
			auto* save = app.GetPlantStarSave();
			if (!save || !save->ApplyCoopBatch(room.id, static_cast<int64_t>(batch), deltas))
				return;
		}
		coop.savedStatsBatch = batch;
	}

	void SendCoopStats(uint64_t now)
	{
		using namespace RelayCoop;
		// Flush unsent deltas when leaving combat, without accelerating retransmits.
		const bool flush = coopStatsPayload.empty() && coop.phase && *coop.phase >= Phase::Settling;
		if (!coop.partnerGeneration || !TrackCoopStatsPartner() || (!flush && now < nextCoopStatsAt))
			return;
		if (coopStatsPayload.empty() && !coopPendingStats.empty())
		{
			coopStatsBatch = std::max(coopStatsBatch + 1, (std::min<uint64_t>(coop.match, INT32_MAX) << 32) + 1);
			const auto count = std::min<size_t>(coopPendingStats.size(), MaxStatsEntries);
			coopStatsPayload.push_back(static_cast<char>(StatsSnapshotKind));
			AppendLE(coopStatsPayload, coopStatsBatch);
			AppendLE(coopStatsPayload, static_cast<uint16_t>(count));
			for (size_t i = 0; i < count; ++i)
			{
				const auto& [key, amount] = *coopPendingStats.begin();
				coopStatsPayload.push_back(static_cast<char>(key.first));
				coopStatsPayload.push_back(static_cast<char>(key.second));
				AppendLE(coopStatsPayload, amount);
				coopPendingStats.erase(coopPendingStats.begin());
			}
		}
		if (!coopStatsPayload.empty() && SendCoop(Kind::ResyncSnapshot, coopStatsPayload))
			nextCoopStatsAt = now + 1500;
	}

	bool RoomPauseHeld() const { return manual || coop.partnerPauseHeld; }

	bool SendCoop(RelayCoop::Kind kind, std::string_view payload = {}, uint64_t sequence = 0)
	{
		if (!coop.control.peer || !coop.generation || !coop.phase)
			return false;
		return coop.control.peer->Send(RelayCoop::Encode({kind, *coop.phase, coop.match, coop.match, coop.revision,
			coop.generation, sequence}, payload));
	}

	std::string CoopSnapshot() const
	{
		std::string data;
		RelayCoop::AppendLE(data, coop.stateVersion);
		data.push_back(static_cast<char>(coop.pause.paused));
		data.push_back(static_cast<char>(coop.pause.initiator));
		data.push_back(static_cast<char>(coop.pause.reason));
		return data;
	}

	// Ignore transport stamps and revisions when identifying a repeated click.
	static std::string CoopClickKey(std::string_view payload)
	{
		if (payload.empty())
			return {};
		using enum RelayCoop::InputAction;
		switch (static_cast<RelayCoop::InputAction>(payload[0]))
		{
		case Plant:
			return payload.size() >= 8 ? std::string(payload.substr(0, 2)) + std::string(payload.substr(6, 2)) : std::string(payload);
		case PlantDropCard: return std::string(payload.substr(0, 7));
		case FireCannon: return std::string(payload.substr(0, 5));
		case SmashDriftwood: return std::string(payload.substr(0, 9));
		case GiftCard: return std::string(payload.substr(0, 3));
		case ChooseCard:
			if (payload.size() >= 7 && static_cast<uint8_t>(payload[5]) == SEED_IMITATER)
				return std::string(payload.substr(0, 1)) + std::string(payload.substr(5, 2));
			return payload.size() >= 6 ? std::string(payload.substr(0, 1)) + std::string(payload.substr(5, 1)) : std::string(payload);
		case VotePerk: case RemoveCard: case Ready:
		case ChooseOpeningPlant: case RefreshOpeningOption:
			return payload.size() >= 6 ? std::string(payload.substr(0, 1)) + std::string(payload.substr(5, 1)) : std::string(payload);
		case PickUp: case StatsSaved: case RefreshReceipt: case ReleaseCarts: case Probe:
			return {};
		default: return std::string(payload);
		}
	}

	bool QueueCoopInput(std::string payload, bool* limited = nullptr)
	{
		using namespace RelayCoop;
		if (payload.empty() || coop.role != Role::P2 || !coop.phase || coop.match != room.match ||
			!hasRoomSnapshot || roomClosed || !departing.empty() || room.observerSeat)
			return false;
		const auto action = static_cast<InputAction>(payload.front());
		if (spectator.pendingTarget)
		{
			const bool isGift = (action == InputAction::GiftSun && payload.size() == 2) ||
				(action == InputAction::GiftCard && payload.size() == 7);
			if (action != InputAction::StatsSaved && action != InputAction::RefreshReceipt && !isGift)
				return false;
			if (isGift)
			{
				const int targetSeat = static_cast<uint8_t>(payload[1]);
				if (*coop.phase != Phase::Playing || !TeammatePhase() || room.result != 'R' ||
					room.finish != FinishKind::None || paused || manual || coop.pause.paused ||
					targetSeat <= 0 || targetSeat > room.capacity || targetSeat == room.self)
					return false;
				const auto member = std::ranges::find(room.members, targetSeat, &RoomMember::seat);
				if (member == room.members.end() || !member->online)
					return false;
				if (action == InputAction::GiftCard &&
					(!room.cardGiftSeats || (*room.cardGiftSeats & (1U << (targetSeat - 1))) == 0))
					return false;
			}
		}
		// Only buffer actions tied to an existing board and a stable target during a brief rebind.
		const bool stableTarget = *coop.phase == Phase::Playing && room.phase == 'P' && coop.hud &&
			(action == InputAction::Plant || action == InputAction::PlantDropCard || action == InputAction::PickUp);
		if (!stableTarget && (!coop.generation || !coop.control.peer || !coop.control.peer->Active()))
			return false;
		const auto now = SDL_GetTicks();
		const auto reject = [&] {
			if (limited)
				*limited = true;
			if (action != InputAction::StatsSaved && action != InputAction::RefreshReceipt)
				++coop.limitedInputs;
			return false;
		};
		coop.RefillInputs(now);
		const auto unsent = std::ranges::count(coop.pendingInputs, 0, &CoopState::Input::sentGeneration);
		if (coop.pendingInputs.size() >= 4 || coop.inputCredit < (unsent + 1) * 1000ULL)
			return reject();

		const bool planting = action == InputAction::Plant || action == InputAction::PlantDropCard;
		std::erase_if(coop.clickCooldownUntilMs, [now](const auto& entry) { return entry.second <= now; });
		std::erase_if(coop.hotspotCooldownUntilMs, [now](const auto& entry) { return entry.second <= now; });
		if (action == InputAction::PickUp && payload.size() >= 5)
		{
			const auto id = ReadLE<uint32_t>(std::string_view(payload).substr(1));
			if (coop.hotspotCooldownUntilMs.contains(id) || std::ranges::any_of(coop.pendingInputs, [&](const auto& input) {
				return input.header.roundRevision == coop.revision && input.payload.compare(0, 5, payload, 0, 5) == 0;
			}))
				return reject();
			coop.hotspotCooldownUntilMs[id] = now + 400;
		}
		else if (auto key = CoopClickKey(payload); !key.empty())
		{
			// Planting targets both a card and a cell. Ignore slot versions and frame stamps.
			if (planting && key.size() >= 4)
			{
				const auto cell = key.substr(0, 1) + key.substr(key.size() - 2);
				key.resize(key.size() - 2);
				if (coop.clickCooldownUntilMs.contains(cell) || coop.clickCooldownUntilMs.contains(key))
					return reject();
				coop.clickCooldownUntilMs.emplace(cell, now + 150);
			}
			if (!coop.clickCooldownUntilMs.emplace(std::move(key), now + 150).second)
				return reject();
		}
		coop.pendingInputs.push_back({{RelayCoop::Kind::InputCmd, *coop.phase, coop.match, coop.match,
			coop.revision, coop.generation, coop.nextSequence++}, std::move(payload), 0, now + (planting ? 600 : 1000)});
		return true;
	}

	void BindCoopPartner(uint64_t generation, Board* board)
	{
		if (generation == coop.partnerGeneration) return;
		coop.partnerGeneration = generation;
		if (board) board->mCoopHotspotHistory.Clear();
		if (spectator.syncV2) spectator.syncV2->Reset(board);
	}

	void ApplyCoopInput(const RelayCoop::Header& header, std::string_view payload, RelayCoop::Phase desired, Board* board)
	{
		using namespace RelayCoop;
		if (!header.cmdSeq || !header.connGen || header.connGen < coop.partnerGeneration)
			return;
		// Only the room service can forward InputCmd to P1, after checking the current P2 connection.
		// A command from a newer connection can arrive before P1 has recorded its resync notification.
		if (header.match == coop.match && header.boardEpoch == coop.match)
			BindCoopPartner(header.connGen, board);
		auto ack = CoopState::Ack{header.cmdSeq, coop.stateVersion, Result::Unsupported};
		const bool refresh = header.kind == Kind::InputCmd && !payload.empty() &&
			static_cast<InputAction>(payload.front()) == InputAction::RefreshOpeningOption;
		const auto refreshKey = std::pair{header.match, header.cmdSeq};
		const auto* profile = gLawnApp ? gLawnApp->CoopPaymentProfile() : nullptr;
		const auto refreshApplied = [&](uint64_t match, uint64_t sequence) {
			return coopAppliedRefreshes.contains({match, sequence}) || (profile && profile->CoopRefreshApplied(room.id, match, sequence));
		};
		if (header.match != coop.match || header.boardEpoch != coop.match)
			ack.result = Result::StaleBoard;
		else if (refresh && refreshApplied(header.match, header.cmdSeq))
			ack.result = Result::Applied;
		else if (const auto previous = std::ranges::find(coop.receipts, header.cmdSeq, &CoopState::Ack::sequence);
			previous != coop.receipts.end())
			ack = *previous;
		else if (header.cmdSeq <= coop.highestInput)
			ack.result = Result::Expired;
		else
		{
			if (header.kind == Kind::InputCmd && payload.size() == 9 &&
				static_cast<InputAction>(payload[0]) == InputAction::StatsSaved &&
				ReadLE<uint64_t>(payload.substr(1)) == coopStatsBatch)
			{
				coopStatsPayload.clear();
				// Accumulate deltas before opening another immutable batch.
				nextCoopStatsAt = SDL_GetTicks() + 250;
				ack.result = Result::Applied;
			}
			else if (header.kind == Kind::InputCmd && payload.size() == 17 &&
				static_cast<InputAction>(payload.front()) == InputAction::RefreshReceipt)
			{
				const auto match = ReadLE<uint64_t>(payload.substr(1));
				const auto sequence = ReadLE<uint64_t>(payload.substr(9));
				if (match && match <= coop.match && sequence)
					ack.result = refreshApplied(match, sequence) ? Result::Applied : Result::Expired;
			}
			else if (header.phase != coop.phase || header.phase != desired || header.roundRevision != coop.revision)
				ack.result = Result::StalePhase;
			else if (header.kind == Kind::InputCmd && payload == std::string_view("\0", 1))
				ack.result = Result::Applied;
			else if (header.kind == Kind::InputCmd && payload.size() == 2 && payload[0] == 1 &&
				(payload[1] == 0 || payload[1] == 1) && header.phase == Phase::Playing)
			{
				const bool requested = payload[1] != 0;
				const bool held = manual || requested;
				if (held == RoomPauseHeld() || Queue(BattleLine(held ? "PAUSE 1" : "PAUSE 0")))
				{
					coop.partnerPauseHeld = requested;
					ack.version = ++coop.stateVersion;
					coop.sendSnapshot = true;
					ack.result = Result::Applied;
				}
			}
			else if (header.kind == Kind::InputCmd && header.phase == Phase::Draft && board &&
				board->mApp->mSeedChooserScreen && !payload.empty())
			{
				auto& chooser = *board->mApp->mSeedChooserScreen;
				switch (static_cast<InputAction>(payload[0]))
				{
				case InputAction::VotePerk: ack.result = chooser.ApplyCoopPerkVote(payload); break;
				case InputAction::ChooseOpeningPlant: ack.result = chooser.ApplyCoopOpeningPlant(payload); break;
				case InputAction::RefreshOpeningOption: ack.result = chooser.ApplyCoopOpeningRefresh(payload); break;
				default: break;
				}
				if (ack.result == Result::Applied)
					ack.version = ++coop.stateVersion;
			}
			else if (header.kind == Kind::InputCmd && header.phase == Phase::Choosing && board &&
				board->mApp->mSeedChooserScreen)
			{
				ack.result = board->mApp->mSeedChooserScreen->ApplyCoopLoadoutInput(payload);
				if (ack.result == Result::Applied)
					ack.version = ++coop.stateVersion;
			}
			else if (header.kind == Kind::InputCmd && board &&
				(header.phase == Phase::Playing ||
				 (header.phase == Phase::Settling && room.finish == FinishKind::StageClear &&
				  !payload.empty() && static_cast<InputAction>(payload[0]) == InputAction::PickUp)))
			{
				ack.result = board->ApplyCoopBattleInput(payload);
				if (ack.result == Result::Applied)
					ack.version = ++coop.stateVersion;
			}
			coop.highestInput = header.cmdSeq;
			if (coop.receipts.size() == 128)
				coop.receipts.pop_front();
			coop.receipts.push_back(ack);
		}
		if (refresh && ack.result == Result::Applied && coopAppliedRefreshes.insert(refreshKey).second)
			if (auto* wallet = gLawnApp ? gLawnApp->CoopPaymentProfile() : nullptr)
				wallet->RecordAppliedCoopRefresh(room.id, header.match, header.cmdSeq);
		std::string bytes(1, static_cast<char>(ack.result));
		RelayCoop::AppendLE(bytes, ack.version);
		const bool queued = SendCoop(Kind::InputAck, bytes, ack.sequence);
		if (!payload.empty() && (ack.result != Result::Applied || !queued))
			SDL_Log("Relay Co-op host input seq=%llu action=%u result=%u ack_queued=%d",
				static_cast<unsigned long long>(ack.sequence), static_cast<unsigned>(static_cast<uint8_t>(payload[0])),
				static_cast<unsigned>(ack.result), queued);
	}

	void ReadCoopControl(std::string_view packet, RelayCoop::Phase desired, Board* board, LawnApp& app)
	{
		using namespace RelayCoop;
		const auto header = DecodeHeader(packet);
		if (!header)
			return;
		const auto payload = packet.substr(HeaderBytes);
		if (coop.role == Role::P1)
		{
			if (header->kind == Kind::PhaseSync && !coop.boundState && header->match == coop.match)
			{
				coop.boundState = true;
				coop.phase = header->connGen ? std::optional(header->phase) : std::nullopt;
				coop.revision = header->roundRevision;
				return;
			}
			if (header->kind == Kind::ResyncRequest && header->cmdSeq == 0 && payload.size() == 1)
			{
				if (payload[0] == static_cast<char>(Role::P2) && header->match == coop.match &&
					header->boardEpoch == coop.match && header->connGen >= coop.partnerGeneration)
				{
					SetPartnerAway(false);
					BindCoopPartner(header->connGen, board);
					coop.partnerHeldAugments = coop.partnerGloveSlot = coop.partnerSuperGlove = coop.partnerBattleSync = coop.partnerGiftHud = false;
					coop.peerCursor.reset();
					coop.sentCursor.reset();
					nextCoopStatsAt = 0;
				}
				coop.sendSnapshot = true;
				coop.sentHud.clear();
				return;
			}
			if (header->kind == Kind::PartnerStarTableSync && board && coop.partnerGeneration &&
				header->connGen == coop.partnerGeneration && header->match == coop.match && header->boardEpoch == coop.match)
				ApplyCoopStars(*board, payload);
			else if (!coop.partnerAwayUntil && header->kind == Kind::CursorSync && header->connGen == coop.partnerGeneration &&
				header->match == coop.match && header->boardEpoch == coop.match && header->phase == Phase::Playing &&
				header->roundRevision == coop.revision)
			{
				coop.peerCursor = DecodeCursor(payload);
				coop.peerCursorAt = SDL_GetTicks();
				coop.peerHasPixels = payload.size() == 12;
			}
			else if (header->kind == Kind::ResyncRequest && header->connGen == coop.partnerGeneration)
				coop.sendSnapshot = true;
			else if (header->kind == Kind::InputCmd && coop.phase)
				ApplyCoopInput(*header, payload, desired, board);
			return;
		}
		if (header->match != coop.match || header->boardEpoch != coop.match)
			return;
		if (header->kind == Kind::PhaseSync)
		{
			coop.boundState = true;
			if (header->phase != coop.phase || header->roundRevision != coop.revision)
			{
				coop.hud.reset();
				coop.clickCooldownUntilMs.clear();
				coop.hotspotCooldownUntilMs.clear();
				coop.peerCursor.reset();
			}
			coop.phase = header->phase;
			coop.revision = header->roundRevision;
		}
		else if (header->kind == Kind::DualHudState && header->phase == coop.phase &&
			header->roundRevision == coop.revision)
		{
			if (auto hud = DecodeHud(payload); hud && (!coop.hud || hud->stateVersion >= coop.hud->stateVersion))
				coop.hud = std::move(hud);
		}
		else if (header->kind == Kind::CursorSync && header->phase == coop.phase &&
			header->roundRevision == coop.revision)
		{
			coop.peerCursor = DecodeCursor(payload);
			coop.pixelCursor = header->cmdSeq == PixelCursorCapability;
		}
		else if (header->kind == Kind::ResyncSnapshot && payload.size() > 11 && coop.role == Role::P2)
			SaveCoopStats(app, payload);
		else if ((header->kind == Kind::ResyncSnapshot || header->kind == Kind::PauseSync) && payload.size() == 11)
		{
			const auto version = RelayCoop::ReadLE<uint64_t>(payload);
			if (version >= coop.stateVersion && (payload[8] == 0 || payload[8] == 1) && payload[9] >= 0 && payload[9] <= 3)
			{
				coop.stateVersion = version;
				coop.phase = header->phase;
				coop.revision = header->roundRevision;
				coop.pause = {payload[8] != 0, static_cast<Role>(payload[9]), static_cast<uint8_t>(payload[10])};
			}
		}
		else if (header->kind == Kind::InputAck && payload.size() == 9)
		{
			const auto pending = std::ranges::find_if(coop.pendingInputs, [&](const auto& input) {
				return input.header.cmdSeq == header->cmdSeq;
			});
			if (pending == coop.pendingInputs.end())
				return;
			const auto action = static_cast<InputAction>(pending->payload[0]);
			const auto result = static_cast<uint8_t>(payload[0]);
			if ((action == InputAction::RefreshOpeningOption || action == InputAction::RefreshReceipt) &&
				result <= static_cast<uint8_t>(Result::NotReady) && result != static_cast<uint8_t>(Result::StaleBoard))
			{
				const std::string_view request = pending->payload;
				const auto match = action == InputAction::RefreshReceipt ? ReadLE<uint64_t>(request.substr(1)) : pending->header.match;
				const auto sequence = action == InputAction::RefreshReceipt ? ReadLE<uint64_t>(request.substr(9)) : header->cmdSeq;
				if (auto* profile = app.CoopPaymentProfile())
					profile->FinishCoopRefresh(room.id, match, sequence, result == static_cast<uint8_t>(Result::Applied));
			}
			if (action != InputAction::Probe && action != InputAction::Pause && action != InputAction::StatsSaved && action != InputAction::RefreshReceipt &&
				result <= static_cast<uint8_t>(Result::NotReady))
				coop.inputReceipts.push_back({action, static_cast<Result>(result), header->cmdSeq,
					ReadLE<uint64_t>(payload.substr(1))});
			if ((action == InputAction::Plant || action == InputAction::PlantDropCard) &&
				static_cast<Result>(result) == Result::InvalidTarget)
			{
				if (auto key = CoopClickKey(pending->payload); !key.empty())
				{
					coop.clickCooldownUntilMs.erase(key);
					if (key.size() >= 4)
					{
						const auto cell = key.substr(0, 1) + key.substr(key.size() - 2);
						key.resize(key.size() - 2);
						coop.clickCooldownUntilMs.erase(cell);
						coop.clickCooldownUntilMs.erase(key);
					}
				}
			}
			SDL_Log("Relay Co-op ack seq=%llu action=%u result=%u state=%llu",
				static_cast<unsigned long long>(header->cmdSeq), static_cast<unsigned>(action), static_cast<unsigned>(result),
				static_cast<unsigned long long>(RelayCoop::ReadLE<uint64_t>(payload.substr(1))));
			coop.pendingInputs.erase(pending);
		}
	}

	CoopStream ActiveCoopStream(uint64_t now, bool render = false) const
	{
		CoopStream stream;
		if (coop.role != RelayCoop::Role::P2 || !coop.match || coop.match != room.match ||
			spectator.pendingTarget || !coop.boundState || !coop.frame.peer || !coop.frame.peer->Active())
			return stream;
		const auto& rep = coop.battle;
		return RelayCoop::SelectStream(rep, coop.match, now, [&](CoopStream& legacy) {
			return coop.decoder && coop.decoder->GetRenderFrames(legacy.prev, legacy.curr, legacy.delayMs, render ? now : 0);
		});
	}

	// Always drain even when muted. PlayReceivedAudio enforces the existing voice budget.
	template<class Emit>
	static void DrainBattleAudio(RelaySyncV2::ReplicaWorld& rep, bool live, Emit emit)
	{
		std::vector<RelaySyncV2::ReplicaAudioCue> cues;
		rep.DrainAudioCues(cues);
		if (!live) return;
		for (const auto& cue : cues) emit(cue);
	}

	void PumpCoop(RelayCoop::Phase desired, Board* board, LawnApp& app)
	{
		using namespace RelayCoop;
		const auto refundUnsentRefresh = [&](const CoopState::Input& input) {
			if (!input.sentGeneration && static_cast<InputAction>(input.payload.front()) == InputAction::RefreshOpeningOption)
				if (auto* profile = app.CoopPaymentProfile())
					profile->FinishCoopRefresh(room.id, input.header.match, input.header.cmdSeq, false);
		};
		const auto refundAbandonedRefreshes = [&] {
			for (const auto& input : coop.pendingInputs)
				refundUnsentRefresh(input);
		};
		if (!coinTransfers.empty() && hasRoomSnapshot && joined && !roomClosed && departing.empty())
		{
			const auto primary = std::ranges::find(room.members, room.self, &RoomMember::seat);
			const auto retryAt = SDL_GetTicks();
			if (room.coopRole != Role::P1 || primary == room.members.end() ||
				!primary->coopPartner || primary->coopPartner->id != coopStatsPartner)
				coinTransfers.clear();
			else if (auto& transfer = coinTransfers.front(); !transfer.sent || retryAt >= nextCoinRetry)
			{
				if (!Queue(CoinLine(transfer), retryAt))
					return;
				transfer.sent = true;
				nextCoinRetry = retryAt + 1000;
			}
		}
		if (coop.partnerPauseHeld && (coop.match != room.match || room.coopRole != Role::P1 || room.phase == 'F'))
		{
			coop.partnerPauseHeld = false;
			coop.pause = {};
			if (!manual && hasRoomSnapshot && room.phase == 'P' && coop.match == room.match)
				Queue(BattleLine("PAUSE 0"));
		}
		if (!hasRoomSnapshot || roomClosed || room.phase == 'X' || !departing.empty() ||
			!room.match || !room.coopSupported || room.observerSeat)
		{
			if (roomClosed || room.phase == 'X' || room.observerSeat)
				if (auto* profile = app.CoopPaymentProfile())
					if (const auto* payment = profile->PendingCoopRefresh(room.id))
						profile->FinishCoopRefresh(room.id, payment->match, payment->sequence, false);
			if (roomClosed || !departing.empty() || !room.match || room.observerSeat)
			{
				refundAbandonedRefreshes();
				if (room.observerSeat)
				{
					coop.pendingInputs.clear();
					coop.hud.reset();
					coop.role = Role::Solo;
					coop.seat = 0;
					coop.partnerHeldAugments = coop.partnerGloveSlot = coop.partnerSuperGlove = coop.partnerBattleSync = coop.partnerGiftHud = false;
				}
			}
			if (board && coop.role == Role::P1) board->mCoopHotspotHistory.Clear();
			if (coop.frame.peer && coop.role == Role::P1 && spectator.syncV2) spectator.syncV2->Reset(nullptr);
			if (roomClosed || room.phase == 'X' || !departing.empty() || (hasRoomSnapshot && !room.match))
			{
				const std::lock_guard lock(mSpectateMutex);
				coop.battle.Reset(static_cast<uint8_t>(coop.seat > 0 ? coop.seat - 1 : 0), true);
			}
			coop.control = {};
			coop.frame = {};
			coop.latestFrame.clear();
			if (coop.encoder) coop.encoder->Reset();
			if (coop.decoder) coop.decoder->Reset(0);
			if (coop.audioEpoch.Epoch() != 0)
			{
				coop.audioEpoch.Clear();
				if (coop.role == Role::P2)
					RelaySpectatorView::SyncCoopLoopingAudio(app, 0);
			}
			coop.pendingCaptureAudio.clear();
			return;
		}
		const auto now = SDL_GetTicks();
		int target = room.self;
		auto role = room.coopRole;
		if (role == Role::Solo && spectator.pendingTarget)
		{
			const auto member = std::ranges::find(room.members, spectator.pendingTarget, &RoomMember::seat);
			if (member != room.members.end() && member->coopPartner)
			{
				role = Role::Spectator;
				target = member->seat;
			}
		}
		if (coop.match != room.match || coop.role != role || coop.seat != target)
		{
			refundAbandonedRefreshes();
			if (coop.role == Role::P2 || role == Role::P2)
			{
				app.StopSpectatorBattleSamples();
				RelaySpectatorView::SyncCoopLoopingAudio(app, 0);
			}
			if (role == Role::P1 || coop.role == Role::P1)
			{
				if (board) board->mCoopHotspotHistory.Clear();
				if (spectator.syncV2) spectator.syncV2->Reset(nullptr);
			}
			auto prevEncoder = std::move(coop.encoder);
			auto prevDecoder = std::move(coop.decoder);
			coop = {};
			coop.match = room.match;
			coop.role = role;
			coop.seat = target;
			if (role == Role::P2)
			{
				const std::lock_guard lock(mSpectateMutex);
				coop.battle.Reset(static_cast<uint8_t>(target > 0 ? target - 1 : 0), true);
			}
			coop.encoder = std::move(prevEncoder);
			coop.decoder = std::move(prevDecoder);
			if (coop.encoder) coop.encoder->Reset();
			if (coop.decoder) coop.decoder->Reset(room.match);
			coop.audioEpoch.ResetIfEpochChanged(room.match);
		}
		if (board && coop.role == Role::P1)
			TrackCoopStatsPartner();
		if (role == Role::Solo)
			return;
		if (role == Role::P1 && !coop.encoder)
			coop.encoder = std::make_unique<CoopFrameEncoder>();
		if (role == Role::P2 && !coop.decoder)
		{
			coop.decoder = std::make_unique<CoopFrameDecoder>();
			coop.decoder->Reset(coop.match);
		}
		const auto open = [&](CoopState::Link& link, bool frame) {
			if (link.peer && !link.peer->Active())
			{
				link.peer.reset();
				link.retryAt = now;
				if (frame)
				{
					if (role == Role::P1)
					{
						if (board) board->mCoopHotspotHistory.Clear();
						if (spectator.syncV2) spectator.syncV2->Reset(nullptr);
					}
					coop.latestFrame.clear();
					if (coop.decoder)
						coop.decoder->Reset(coop.match);
				}
			}
			if (!link.peer && now >= link.retryAt)
			{
				const auto roleName = role == Role::P1 ? "P1" : role == Role::P2 ? "P2" : "S";
				Queue(std::format("COOP_TICKET {} {} {} {}\n", frame ? 'F' : 'C', roleName, target, room.match), now);
				link.retryAt = now + 1000;
			}
		};
		open(coop.control, false);
		if (role != Role::Spectator)
			open(coop.frame, true);
		const auto generation = coop.control.peer ? coop.control.peer->Generation() : 0;
		if (generation != coop.generation)
		{
			coop.generation = generation;
			if (generation && generation <= UINT32_MAX)
				coop.nextSequence = std::max(coop.nextSequence, (generation << 32) + 1);
			coop.boundState = false;
			coop.partnerGeneration = 0;
			coop.sentHud.clear();
			coop.hud.reset();
			coop.nextStarsAt = coop.nextViewSyncAt = 0;
			if (role == Role::P1)
			{
				if (board) board->mCoopHotspotHistory.Clear();
				if (spectator.syncV2) spectator.syncV2->Reset(board);
				SetPartnerAway(false);
			}
			coop.pixelCursor = false;
			coop.sentCursor.reset();
			coop.peerCursor.reset();
			coop.sendSnapshot = role == Role::P1;
		}
		if (coop.control.peer)
		{
			auto& buffer = pollCoopControlBuf;
			for (int i = 0; i < 16 && coop.control.peer; ++i)
			{
				const auto size = coop.control.peer->Poll(buffer);
				if (!size)
					break;
				const auto bound = coop.control.peer->Generation();
				if (!coop.generation && bound)
				{
					coop.generation = bound;
					if (bound <= UINT32_MAX)
						coop.nextSequence = std::max(coop.nextSequence, (bound << 32) + 1);
				}
				ReadCoopControl({buffer.data(), size}, desired, board, app);
			}
		}
		if (role == Role::P1 && coop.partnerAwayUntil &&
			(now >= coop.partnerAwayUntil || desired != Phase::Playing || paused || RoomPauseHeld()))
			SetPartnerAway(false);
		if (role == Role::P2 && spectator.pendingTarget && !CanWatchFromCoop())
		{
			app.StopSpectatorBattleSamples();
			RequestSpectatorTarget(0, 0, now);
			app.SyncSpectatorAudio(0, false);
		}
		const bool watching = role == Role::P2 && spectator.pendingTarget;
		bool resetBattleForSetup = false;
		if (role == Role::P2 && coop.phase && *coop.phase <= Phase::Intro)
		{
			const std::lock_guard lock(mSpectateMutex);
			if (coop.battle.HasValidState())
			{
				coop.battle.Reset(static_cast<uint8_t>(target > 0 ? target - 1 : 0), true);
				resetBattleForSetup = true;
			}
		}
		if (resetBattleForSetup)
		{
			coop.latestFrame.clear();
			coop.decoder->Reset(coop.match);
		}
		if (coop.frame.peer)
		{
			auto& buffer = pollCoopFrameBuf;
			RelaySyncV2::WireBatch packets;
			for (int pollIdx = 0; pollIdx < 16; ++pollIdx)
			{
				const auto size = coop.frame.peer->Poll(buffer);
				if (size == 0)
					break;
				packets.emplace_back(buffer.data(), buffer.data() + size);
			}
			const auto targetTick = RelaySyncV2::CatchupTargetTick(packets, static_cast<uint8_t>(coop.seat - 1));
			for (const auto& bytes : packets)
			{
				const auto size = bytes.size();
				if (size >= 2 && bytes[0] == 'R' && bytes[1] == 'S')
				{
					RelaySyncV2::RelaySyncHeaderV2 hdr{};
					if (watching || role != Role::P2 || !coop.boundState || !coop.generation ||
						!coop.phase || *coop.phase < Phase::Playing || !coop.frame.peer->Active() || !coop.match || coop.match != room.match ||
						coop.seat < 1 || coop.seat > 4 || RelaySyncV2::ParseHeader(bytes, hdr) != RelaySyncV2::DecodeError::Ok ||
						hdr.SeatIndex() != coop.seat - 1)
					{
						++coop.rejectedFrames;
						continue;
					}
					bool anchored = false;
					bool ingested = false;
					{
						const std::lock_guard lock(mSpectateMutex);
						auto& rep = coop.battle;
						anchored = rep.HasValidState();
						ingested = rep.IngestWirePacket(bytes, now, !IsOnlineRoom(), targetTick);
						if (ingested)
							rep.BuildPlantStatusEntries(spectator.syncV2CoopPlantStatuses);
					}
					if (ingested)
					{
						if (!anchored)
						{
							coop.latestFrame.clear();
							coop.decoder->Reset(coop.match);
							RelaySpectatorView::SyncCoopLoopingAudio(app, 0);
							coop.hotspotCooldownUntilMs.clear();
						}
					}
					else if (!anchored && now >= coop.nextAnchorRequest)
					{
						const auto nack = RelaySyncV2::EncodeSyncNack({hdr.SeatIndex(), 0, 0});
						coop.frame.peer->Send({reinterpret_cast<const char*>(nack.data()), nack.size()});
						coop.nextAnchorRequest = now + 250;
					}
					continue;
				}
				if (size == RelaySyncV2::ReqIframeSize)
				{
					RelaySyncV2::ReqIframeV2 req{};
					if (role == Role::P1 && spectator.syncV2 &&
						RelaySyncV2::DecodeReqIframe(bytes, req) == RelaySyncV2::DecodeError::Ok && req.seat_index == coop.seat - 1)
						spectator.syncV2->ForceNextIFrame();
					continue;
				}
				bool battleAnchored = false;
				{
					const std::lock_guard lock(mSpectateMutex);
					battleAnchored = coop.battle.HasValidState();
				}
				if (battleAnchored) continue;
				const std::string_view packet(reinterpret_cast<const char*>(bytes.data()), size);
				if (size >= 21 && ReadLE<uint64_t>(packet) == coop.match && ReadLE<uint64_t>(packet.substr(8)) == coop.match)
				{
					const auto sequence = ReadLE<uint32_t>(packet.substr(16));
					if (sequence > coop.receivedSequence)
					{
						coop.receivedSequence = sequence;
						if (!watching)
							coop.latestFrame = packet.substr(20);
						if (!watching && role == Role::P2 && coop.decoder)
							coop.decoder->Submit(coop.latestFrame, now);
					}
				}
			}
		}
		const auto active = ActiveCoopStream(now);
		const bool freshBattleFrame = active.freshBattle;
		if (active.frameSeq && active.frameSeq != coop.cooldownFrame)
		{
			coop.cooldownFrame = active.frameSeq;
			std::erase_if(coop.hotspotCooldownUntilMs, [&](const auto& entry) {
				return now >= entry.second || std::ranges::none_of(active.hotspots, [&](const auto& hotspot) {
					return hotspot.action == static_cast<uint8_t>(InputAction::PickUp) && hotspot.stableId == entry.first;
				});
			});
		}
		if (role == Role::P2 && !watching)
		{
			auto& rep = coop.battle;
			if (active.v2)
			{
				const bool live = !spectator.pendingTarget && !paused && !manual && !coop.pause.paused && (room.phase == 'C' || room.phase == 'P');
				DrainBattleAudio(rep, live && now >= coop.muteHistoryUntil,
					[&](const auto& cue) { app.PlayReceivedAudio(cue.eventId, cue.soundId); });
				RelaySyncV2::SyncNackV2 nack{};
				if (coop.frame.peer && rep.TakePendingNack(now, nack))
				{
					const auto bytes = RelaySyncV2::EncodeSyncNack(nack);
					coop.frame.peer->Send(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
				}
			}
		}
		if (role == Role::P2 && !watching && !active.v2 && coop.decoder)
		{
			std::vector<RelayCoopFrame::AudioEvent> audioEvents;
			coop.decoder->DrainAudioEvents(coop.match, audioEvents);
			const bool live = !spectator.pendingTarget && !paused && !manual && !coop.pause.paused && (room.phase == 'C' || room.phase == 'P');
			const bool defeatCutscene = room.finish == FinishKind::DefeatPending && room.defeatScene.kind != ZOMBIE_INVALID;
			uint8_t loops = 0;
			if (live && active.curr && now <= active.curr->receivedAtMs + 500)
				loops = active.curr->loopedFoley;
			RelaySpectatorView::SyncCoopLoopingAudio(app, loops);
			for (const auto& ev : audioEvents)
			{
				if (!coop.audioEpoch.Accept(coop.match, ev.eventId))
					continue;
				if ((live || defeatCutscene) && now >= coop.muteHistoryUntil)
				{
					app.PlayReceivedAudio(ev.eventId, ev.code);
				}
			}
		}
		const auto expireInput = [&](const CoopState::Input& input)
		{
			refundUnsentRefresh(input);
			const auto action = static_cast<InputAction>(input.payload[0]);
			++coop.expiredInputs;
			// An unconfirmed stats batch is retransmitted by the host.
			if (action != InputAction::StatsSaved && action != InputAction::Pause && action != InputAction::RefreshReceipt)
			{
				SDL_Log("Relay Co-op input timeout seq=%llu action=%u sent=%d",
					static_cast<unsigned long long>(input.header.cmdSeq), static_cast<unsigned>(action),
					input.sentGeneration != 0);
				coop.inputReceipts.push_back({action, Result::Expired, input.header.cmdSeq, coop.stateVersion});
			}
		};
		const auto needsBattleFrame = [](const CoopState::Input& input) {
			if (input.header.phase != Phase::Playing)
				return false;
			switch (static_cast<InputAction>(input.payload.front()))
			{
			// Plants and pickups already accepted from a fresh frame have slot versions
			// or generational IDs. Keep their original sequence through a video stall.
			case InputAction::ButterRain:
			case InputAction::SmashDriftwood:
			case InputAction::FireCannon:
			case InputAction::LockCart:
			case InputAction::MoveCart:
			case InputAction::CommitCartDrag:
				return true;
			default:
				return false;
			}
		};
		const auto expired = [&](const CoopState::Input& input) {
			if (now < input.expiresAt && !(role == Role::P2 && !freshBattleFrame && needsBattleFrame(input)))
				return false;
			expireInput(input);
			return true;
		};
		std::erase_if(coop.pendingInputs, expired);
		// The frame socket is independent. A control rebind should not freeze the host's video.
		const bool controlReady = coop.generation && coop.control.peer && coop.boundState;
		if (role == Role::P1 && controlReady)
		{
			if (board && desired == Phase::Playing)
				coop.cursor = board->CoopLocalCursor();
			const std::array steps{Phase::Loading, Phase::Choosing, Phase::Draft, Phase::Intro,
				Phase::Playing, Phase::Settling, Phase::Transition};
			for (const auto next : steps)
			{
				const bool backToChooser = coop.phase == Phase::Draft && desired == Phase::Choosing && next == Phase::Choosing;
				if (next > desired || (coop.phase && next <= *coop.phase && !backToChooser) ||
					(next == Phase::Draft && desired != next))
					continue;
				const auto revision = coop.revision + 1;
				if (!coop.control.peer->Send(Encode({Kind::PhaseSync, next, coop.match, coop.match, revision, coop.generation, 0})))
					break;
				coop.revision = revision;
				coop.phase = next;
				if (board && next <= Phase::Playing)
				{
					board->mCoopHotspotHistory.Clear();
					if (next == Phase::Playing && spectator.syncV2) spectator.syncV2->Reset(board);
				}
				coop.sentHud.clear();
				++coop.stateVersion;
			}
			const auto primary = std::ranges::find(room.members, room.self, &RoomMember::seat);
			const bool partnerOnline = primary != room.members.end() && primary->coopPartner && primary->coopPartner->online;
			if (!partnerOnline)
				coop.peerCursor.reset();
			if (!partnerOnline && coop.partnerPauseHeld)
			{
				coop.partnerPauseHeld = false;
				if (!manual && room.phase == 'P')
					Queue(BattleLine("PAUSE 0"), now);
			}
			const bool held = RoomPauseHeld();
			const PauseState current{held || paused, manual ? Role::P1 : coop.partnerPauseHeld ? Role::P2 : Role::Solo,
				static_cast<uint8_t>(held ? 1 : paused ? 2 : 0)};
			if (current != coop.pause)
			{
				coop.pause = current;
				++coop.stateVersion;
				coop.sendSnapshot = true;
			}
			if (coop.sendSnapshot && SendCoop(Kind::ResyncSnapshot, CoopSnapshot()))
				coop.sendSnapshot = false;
			SendCoopStats(now);
			if (board && board->IsCoopHost() && coop.phase == desired && now >= coop.nextHudAt)
			{
				coop.nextHudAt = now + 50;
				auto hud = board->CoopHud();
				if (!coop.partnerGiftHud || coop.phase != Phase::Playing)
					hud.giftHud.reset();
				if (coop.partnerHeldAugments)
				{
					const auto held = app.GetRelayPerks().HeldPerks();
					hud.heldAugments.emplace(held.begin(), held.end());
					hud.superGloveReady = coop.partnerSuperGlove && board->HasSuperGlove() && board->mSuperGloveCooldown == 0;
					hud.superGloveOwned = gloveHudSupported && coop.partnerGloveSlot && board->HasSuperGlove();
					if (hud.superGloveOwned)
						hud.superGloveCooldown = static_cast<uint16_t>(board->mSuperGloveCooldown);
					if (coop.partnerBattleSync)
						hud.giftWaitSeconds = SunGiftWaitSeconds(now);
				}
				auto bytes = EncodeHud(hud);
				if (bytes != coop.sentHud || now >= coop.refreshHudAt)
				{
					hud.stateVersion = ++coop.stateVersion;
					bool sent;
					if (hud.heldAugments || hud.giftHud)
					{
						const auto privateHud = EncodeHud(hud);
						hud.heldAugments.reset();
						hud.superGloveOwned = hud.superGloveReady = false;
						hud.superGloveCooldown = 0;
						hud.giftWaitSeconds.reset();
						hud.giftHud.reset();
						sent = SendCoop(Kind::DualHudState, privateHud, 1) && SendCoop(Kind::DualHudState, EncodeHud(hud), 2);
					}
					else
						sent = SendCoop(Kind::DualHudState, EncodeHud(hud));
					if (sent)
					{
						coop.sentHud = std::move(bytes);
						coop.refreshHudAt = now + 1000;
					}
				}
			}
		}
		else if (role == Role::P2 && coop.phase && controlReady)
		{
			if (now >= coop.nextViewSyncAt && SendCoop(Kind::PartnerStarTableSync,
				watching ? ViewAway : ViewHome, coop.nextSequence++))
				coop.nextViewSyncAt = now + 2000;
			if (now >= coop.nextStarsAt)
			{
				SendCoop(Kind::PartnerStarTableSync, CoinCreditCapability, coop.nextSequence++);
				SendCoop(Kind::PartnerStarTableSync, BattleSyncCapability, coop.nextSequence++);
				SendCoop(Kind::PartnerStarTableSync, SuperGloveCapability, coop.nextSequence++);
				if (gloveHudSupported)
					SendCoop(Kind::PartnerStarTableSync, GloveSlotCapability, coop.nextSequence++);
				SendCoop(Kind::PartnerStarTableSync, HeldAugmentsCapability, coop.nextSequence++);
				SendCoop(Kind::PartnerStarTableSync, GiftHudCapability, coop.nextSequence++);
				// Keep the two-extension table length for mixed-version rooms.
				const int count = ExtensionPlants::Available(SEED_SOLAR_SAGE) ? int(NUM_SEEDS_IN_CHOOSER) :
					ExtensionPlants::Available(SEED_SNAPDRAGON) ? int(SEED_SOLAR_SAGE) :
					ExtensionPlants::Available(SEED_LIGHTNING_REED) ? int(SEED_SNAPDRAGON) :
					ExtensionPlants::Available(SEED_BONKCHOY) ? int(SEED_LIGHTNING_REED) :
					ExtensionPlants::Available(SEED_PRIMAL_PEASHOOTER) ? int(SEED_BONKCHOY) :
					ExtensionPlants::Available(SEED_PRIMAL_SUNFLOWER) ? int(SEED_PRIMAL_PEASHOOTER) : int(SEED_PRIMAL_SUNFLOWER);
				std::string table(count, 0);
				for (int i = 0; i < count; ++i)
				{
					const auto seed = static_cast<SeedType>(i);
					if (const auto* line = FindPlantStarLine(seed))
						table[i] = static_cast<char>(PlantStarLevel(*line, app.GetPlantStat(seed, line->stat)));
				}
				const bool sent = SendCoop(Kind::PartnerStarTableSync, table, coop.nextSequence++);
				coop.nextStarsAt = now + (sent ? 2000 : 250);
			}
			if (coop.savedStatsBatch && now >= coop.nextStatsAckAt)
			{
				std::string receipt(1, static_cast<char>(InputAction::StatsSaved));
				AppendLE(receipt, coop.savedStatsBatch);
				if (QueueCoopInput(std::move(receipt)))
					coop.savedStatsBatch = 0;
			}
			const auto refreshInFlight = [](const CoopState::Input& input) {
				const auto action = static_cast<InputAction>(input.payload.front());
				return action == InputAction::RefreshOpeningOption || action == InputAction::RefreshReceipt;
			};
			if (now >= coop.nextRefreshQueryAt && std::ranges::none_of(coop.pendingInputs, refreshInFlight))
				if (const auto* profile = app.CoopPaymentProfile())
					if (const auto* payment = profile->PendingCoopRefresh(room.id))
					{
						std::string receipt(1, static_cast<char>(InputAction::RefreshReceipt));
						AppendLE(receipt, payment->match);
						AppendLE(receipt, payment->sequence);
						if (QueueCoopInput(std::move(receipt)))
							coop.nextRefreshQueryAt = now + 500;
					}
			coop.RefillInputs(now);
			auto reserved = std::ranges::count(coop.pendingInputs, 0, &CoopState::Input::sentGeneration) * 1000ULL;
			for (auto& input : coop.pendingInputs)
			{
				const bool stats = input.payload.front() == static_cast<char>(InputAction::StatsSaved);
				if ((input.sentGeneration == coop.generation && now < input.retryAt) ||
					(input.sentGeneration && coop.inputCredit < reserved + 1000))
					continue;
				if (stats && now < coop.nextStatsAckAt)
				{
					if (!input.sentGeneration)
						break;
					continue;
				}
				input.header.connGen = coop.generation;
				if (!coop.control.peer->Send(Encode(input.header, input.payload)))
					break;
				coop.inputCredit -= 1000;
				if (stats)
					coop.nextStatsAckAt = now + 200;
				if (!input.sentGeneration)
				{
					reserved -= 1000;
					input.expiresAt = now + 1000;
				}
				input.sentGeneration = coop.generation;
				input.retryAt = now + (freshBattleFrame || input.header.phase != Phase::Playing ? 400 : 700);
			}
		}
		const bool pixels = role == Role::P2 && coop.pixelCursor;
		auto cursor = coop.cursor;
		if (!pixels)
			cursor.x = cursor.y = 0xffff;
		if (controlReady && !watching && (role == Role::P1 || role == Role::P2) && coop.phase == Phase::Playing && now >= coop.nextCursorAt &&
			(coop.sentCursor != cursor || now >= coop.refreshCursorAt) &&
			SendCoop(Kind::CursorSync, EncodeCursor(cursor, pixels),
				role == Role::P2 ? coop.nextSequence++ : PixelCursorCapability))
		{
			coop.sentCursor = cursor;
			coop.refreshCursorAt = now + 400;
			coop.nextCursorAt = now + (IsOnlineRoom() ? 33 : 16);
		}
		const bool setupPreview = coop.phase == Phase::Choosing || coop.phase == Phase::Draft;
		const bool introPreview = coop.phase == Phase::Intro;
		const bool streamingPhase = coop.phase && *coop.phase >= Phase::Choosing;
		if (role == Role::P1 && !coop.partnerAwayUntil && board && streamingPhase &&
			coop.frame.peer && coop.frame.peer->Active() &&
			RelaySyncV2::IsSyncV2PublishEnabled() && !setupPreview && !introPreview)
		{
			// Single-source RelaySync v2 battle publisher @ 30 Hz (3 Ticks, GOP 60) with
			// weak-network send pacing & backpressure recovery; legacy v9 is retired in battle.
			const bool online = !room.serverAddress.empty();
			if (online)
				coop.spacingMs = coop.frame.peer->UploadSpacingMs(coop.serverSpacingMs);
			const int dynamicTicks = online
				? std::clamp<int>((coop.spacingMs + 5) / 10, 3, 10)
				: 3;
			auto& pipe = spectator.SyncV2();
			const uint8_t seatIdx = room.self > 0 ? static_cast<uint8_t>(room.self - 1) : 0;
			pipe.Configure(seatIdx, true, 3, 60);
			RelaySyncV2::SetSyncV2CaptureActive(true);
			pipe.TickCapture(*board, board->mMainCounter, false, dynamicTicks);
			RelaySyncV2::RelaySyncEncodePipelineV2::EncodedPacket pkt{};
			while (pipe.PollEncoded(pkt))
			{
				if (!pkt.wire.empty())
				{
					const std::string_view sv(reinterpret_cast<const char*>(pkt.wire.data()), pkt.wire.size());
					if (coop.frame.peer->Send(sv))
					{
						const uint32_t sz = static_cast<uint32_t>(pkt.wire.size());
						coop.lastEncodedBytes = sz;
						coop.ewmaEncodedBytes = coop.ewmaEncodedBytes * 0.8 + static_cast<double>(sz) * 0.2;
						coop.encodedBytesSum += sz;
						++coop.encodedFrameCount;
						coop.encodedPeakBytes = std::max(coop.encodedPeakBytes, sz);
						coop.captureSamplesUs.Add(pkt.stats.captureUs);
						coop.compressSamplesUs.Add(pkt.stats.encodeUs);
					}
					else
					{
						pipe.HandleSendBackpressure(board);
						break;
					}
				}
			}
		}
		else if (role == Role::P1 && !coop.partnerAwayUntil && coop.encoder && board && streamingPhase &&
			coop.frame.peer && coop.frame.peer->Active())
		{
			const bool online = !room.serverAddress.empty();
			const auto nowNs = SDL_GetTicksNS();
			if (online)
			{
				coop.spacingMs = coop.frame.peer->UploadSpacingMs(coop.serverSpacingMs);
				if (setupPreview)
					coop.spacingMs = std::max<uint16_t>(coop.spacingMs, 42);
			}
			if (online ? nowNs >= coop.onlineNextCaptureNs : now >= coop.nextCaptureAt)
			{
				const uint32_t seq = ++coop.captureSeq;
				std::vector<RelayCoopFrame::AudioEvent> audioSlice;
				while (!coop.pendingCaptureAudio.empty() && now - coop.pendingCaptureAudio.front().capturedAt > CoopState::AudioHistoryMs)
					coop.pendingCaptureAudio.pop_front();
				audioSlice.reserve(coop.pendingCaptureAudio.size());
				for (const auto& entry : coop.pendingCaptureAudio)
					audioSlice.push_back(entry.event);
				const auto t0 = std::chrono::steady_clock::now();
				int hoverX = -1, hoverY = -1;
				if (coop.phase == Phase::Playing && coop.peerCursor)
				{
					const auto& peer = *coop.peerCursor;
					if (coop.peerHasPixels)
					{
						if (now <= coop.peerCursorAt + 1200 && peer.x < BOARD_WIDTH && peer.y < BOARD_HEIGHT)
						{
							hoverX = peer.x;
							hoverY = peer.y;
						}
					}
					else if (peer.col < 9 && peer.row < 6)
					{
						// Legacy guests send only cell changes, with no stationary refresh.
						hoverX = board->GridToPixelX(peer.col, peer.row) + 40;
						hoverY = board->GridToPixelY(peer.col, peer.row) + 45;
					}
				}
				auto raw = RelaySpectatorView::CaptureCoopRaw(*board, coop.match, seq, audioSlice, hoverX, hoverY);
				const auto t1 = std::chrono::steady_clock::now();
				const uint64_t capUs = static_cast<uint64_t>(
					std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count());
				coop.captureSamplesUs.Add(capUs);
				if (!setupPreview && !introPreview)
					board->RecordCoopHotspotSnapshot(seq, now, raw.hotspots);
				coop.encoder->Submit(std::move(raw));

				if (online)
				{
					const auto period = std::max<uint64_t>((SpectatorSecondNs + 59) / 60,
						static_cast<uint64_t>(coop.spacingMs) * 1'000'000);
					coop.onlineNextCaptureNs = coop.onlineNextCaptureNs + period > nowNs
						? coop.onlineNextCaptureNs + period : nowNs + period;
				}
				else
				{
					const double lanInterval = 16.0 + (coop.ewmaEncodedBytes / static_cast<double>(MaxFrameBytes)) * 17.0;
					const auto interval = static_cast<uint64_t>(std::clamp(std::lround(lanInterval), 16L, 33L));
					const auto bytes = std::max(coop.lastEncodedBytes, static_cast<uint32_t>(std::ceil(coop.ewmaEncodedBytes)));
					const auto budgetMs = RelayCoopFrame::LanBudgetMs(bytes);
					coop.spacingMs = static_cast<uint16_t>(std::max<uint64_t>(budgetMs,
						setupPreview ? std::max<uint64_t>(interval, 42) : interval));
					coop.serverSpacingMs = 0;
					coop.nextCaptureAt = now + coop.spacingMs;
				}
			}
			while (auto ready = coop.encoder->TakeReady())
			{
				if (ready->boardEpoch != coop.match)
					continue;
				std::string data;
				AppendLE(data, coop.match);
				AppendLE(data, coop.match);
				AppendLE(data, ++coop.publishSequence);
				data.append(ready->bytes);
				if (coop.frame.peer->Send(data))
				{
					const uint32_t sz = static_cast<uint32_t>(ready->bytes.size());
					coop.lastEncodedBytes = sz;
					coop.ewmaEncodedBytes = coop.ewmaEncodedBytes * 0.8 + static_cast<double>(sz) * 0.2;
					coop.encodedBytesSum += sz;
					++coop.encodedFrameCount;
					coop.encodedPeakBytes = std::max(coop.encodedPeakBytes, sz);
					coop.truncatedCritical += ready->packStats.truncatedCritical;
					coop.truncatedDecorative += ready->packStats.truncatedDecorative;
					coop.compressSamplesUs.Add(ready->compressUs);
				}
			}
		}
		if (coop.coopStatsSince == 0)
			coop.coopStatsSince = now;
		if (now - coop.coopStatsSince >= SpectatorStatsMs)
		{
			ReportCoopFrameStats(now);
		}
	}
	void ReportCoopFrameStats(uint64_t now)
	{
		using RelayCoop::Role;
		if (coop.role == Role::P1)
		{
			const uint32_t meanBytes = coop.encodedFrameCount > 0
				? static_cast<uint32_t>(coop.encodedBytesSum / coop.encodedFrameCount) : 0;
			const uint32_t replaced = coop.encoder ? coop.encoder->TakeReplacedCount() : 0;
			const double hitRate = coop.hotspotAttempts > 0
				? (100.0 * static_cast<double>(coop.hotspotHits) / static_cast<double>(coop.hotspotAttempts)) : 100.0;
			SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
				"Relay coop host capture_p95_us=%llu compress_p95_us=%llu mean_bytes=%u peak_bytes=%u trunc_crit=%u trunc_dec=%u replaced=%u hotspot_hit=%.1f%% (%u/%u) spacing_ms=%u server_spacing_ms=%u",
				static_cast<unsigned long long>(coop.captureSamplesUs.P95()),
				static_cast<unsigned long long>(coop.compressSamplesUs.P95()),
				meanBytes, coop.encodedPeakBytes, coop.truncatedCritical, coop.truncatedDecorative,
				replaced, hitRate, coop.hotspotHits, coop.hotspotAttempts,
				static_cast<unsigned>(coop.spacingMs), static_cast<unsigned>(coop.serverSpacingMs));
		}
		else if (coop.role == Role::P2 && coop.decoder)
		{
			CoopPerfSnapshot snap;
			coop.decoder->FillStats(now, snap);
			snap.drawP95Us = coop.drawSamplesUs.P95();
			SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
				"Relay coop guest decode_p95_us=%llu draw_p95_us=%llu recv_fps=%.1f age_ms=%llu trunc_crit=%u trunc_dec=%u input_limited=%u input_expired=%u inflight=%u rejected_frames=%u",
				static_cast<unsigned long long>(snap.decodeP95Us),
				static_cast<unsigned long long>(snap.drawP95Us),
				snap.receivedFps,
				static_cast<unsigned long long>(snap.frameAgeMs),
				snap.truncatedCritical, snap.truncatedDecorative,
				coop.limitedInputs, coop.expiredInputs, static_cast<unsigned>(coop.pendingInputs.size()), coop.rejectedFrames);
			coop.limitedInputs = coop.expiredInputs = 0;
		}
		coop.coopStatsSince = now;
		coop.encodedBytesSum = 0;
		coop.encodedFrameCount = 0;
		coop.encodedPeakBytes = 0;
		coop.truncatedCritical = 0;
		coop.truncatedDecorative = 0;
	}
	// The main thread owns the displayed frame and consumes audio. The online
	// worker hands off stamped packets through the transport's locked mailbox.
	struct SpectateIdentity
	{
		uint64_t epoch = 0;
		uint64_t peerId = 0;
		bool operator==(const SpectateIdentity&) const = default;
	};
	std::mutex mSpectateMutex;
	static inline thread_local const State* tActiveSpectateLockState = nullptr;
	struct ActiveSpectateDrawLock
	{
		std::unique_lock<std::mutex> lock;
		const State* previous = nullptr;
		explicit ActiveSpectateDrawLock(State& state)
			: lock(state.mSpectateMutex), previous(tActiveSpectateLockState)
		{
			tActiveSpectateLockState = &state;
		}
		~ActiveSpectateDrawLock()
		{
			tActiveSpectateLockState = previous;
		}
		ActiveSpectateDrawLock(const ActiveSpectateDrawLock&) = delete;
		ActiveSpectateDrawLock& operator=(const ActiveSpectateDrawLock&) = delete;
	};
	struct SpectateReadLock
	{
		std::unique_lock<std::mutex> lock;
		explicit SpectateReadLock(State& state)
		{
			if (tActiveSpectateLockState != &state)
				lock = std::unique_lock<std::mutex>(state.mSpectateMutex);
		}
		SpectateReadLock(const SpectateReadLock&) = delete;
		SpectateReadLock& operator=(const SpectateReadLock&) = delete;
	};
	std::array<uint8_t, 64 * 1024> pollSpectateV2Buf{};
	std::array<char, OnlineSpectatorHeader + OnlineSpectatorPayloadLimit> pollSpectateBuf{};
	std::array<char, RelayCoop::MaxControlBytes> pollCoopControlBuf{};
	std::array<char, RelayCoop::MaxFrameMessage> pollCoopFrameBuf{};
	uint64_t mSpectateEpoch = 0;
	struct OnlineSpectatorRequest
	{
		uint64_t match = 0;
		uint8_t seat = 0;
		uint32_t generation = 0;
		SpectateIdentity identity;
		bool operator==(const OnlineSpectatorRequest&) const = default;
	} onlineSpectatorRequest;
	bool onlineSpectatorDisabled = false;
	struct TimedAudioCue
	{
		RelaySpectatorView::AudioCue cue;
		uint64_t time;
	};
	std::deque<TimedAudioCue> battleAudio;
	uint32_t battleAudioSequence = 0;
	struct Spectator
	{
		std::string token, upload, latest, displayName;
		std::optional<RelaySpectatorView::Snapshot> display;
		std::shared_ptr<RelaySpectatorView::CoopFrame> introPrev, introCurr;
		uint64_t introMatch = 0, introPeerId = 0, nextIntroCaptureMs = 0;
		uint32_t introSeq = 0;
		int introSeat = 0;
		SpectatorMath::Fragments fragments;
		uint32_t frameSeq = 0;
		uint16_t hint = 0, spacing = 0;
		std::unique_ptr<RelaySpectatorView::SpectatorFramePipeline> pipeline;
		std::unique_ptr<RelaySyncV2::RelaySyncEncodePipelineV2> syncV2;
		RelaySyncV2::ReplicaHubV2 syncV2Replica;
		uint64_t syncV2LastStepNs = 0;
		uint64_t syncV2CoopLastStepNs = 0;
		float FrameSeconds(bool coop = false)
		{
			auto& lastNs = coop ? syncV2CoopLastStepNs : syncV2LastStepNs;
			const auto now = SDL_GetTicksNS();
			const float dt = lastNs ? std::min(0.1f, static_cast<float>(now - lastNs) * 1e-9f) : 0.016f;
			lastNs = now;
			return dt;
		}
		std::vector<PlantStatusView::PlantEntry> syncV2CoopPlantStatuses;
		std::vector<PlantStatusView::PlantEntry> syncV2SpecPlantStatuses;
		RelaySyncV2::RelaySyncEncodePipelineV2& SyncV2()
		{
			if (!syncV2) syncV2 = std::make_unique<RelaySyncV2::RelaySyncEncodePipelineV2>();
			return *syncV2;
		}
		auto& Pipeline()
		{
			if (!pipeline) pipeline = std::make_unique<RelaySpectatorView::SpectatorFramePipeline>(frameSeq);
			return *pipeline;
		}
		uint64_t requestedAt = 0, lastFrameAt = 0, pendingPeerId = 0;
		uint64_t displayMatch = 0, displayPeerId = 0;
		SpectateIdentity lanSubscriptionIdentity, audioIdentity;
		uint64_t nextQuery = 0, nextHeartbeat = 0, nextCaptureNs = 0, refillNs = 0, statsSince = 0;
		uint64_t onlineNextCaptureNs = 0, onlineNextSendNs = 0;
		uint32_t generation = 1, uploadFrame = 0;
		uint32_t lastAudioSequence = 0;
		std::vector<RelaySpectatorView::AudioCue> pendingAudio;
		size_t uploadOffset = 0;
		int pendingTarget = 0, activeTarget = 0;
		bool demand = false;
		std::set<uint64_t> incompatiblePeers;
		double sendCredit = 0, encodedMean = 0, backoff = 1;
		size_t sampled = 0, sent = 0, completed = 0, replaced = 0, congestionDrops = 0;
		size_t encodedBytes = 0, encodedPeak = 0, receivedBytes = 0, receivedPeak = 0, uploadBytes = 0;
	} spectator;

	SpectateIdentity CurrentSpectateIdentity() const
	{
		return {mSpectateEpoch, spectator.pendingPeerId};
	}

	bool ScorePrep() const
	{
		return room.gameMode == GameMode::Score && room.phase == 'R' && !room.observerSeat;
	}

	bool TeammatePhase() const { return room.phase == 'P' || ScorePrep(); }

	bool SpectateTransportPhase() const
	{
		return room.match != 0 && !roomClosed && departing.empty() &&
			(room.phase == 'L' || room.phase == 'C' || room.phase == 'R' || room.phase == 'P' || room.phase == 'F');
	}

	bool ObserverSpectatePhase() const
	{
		return room.observerSeat != 0 && SpectateTransportPhase();
	}

	bool HasSpectatorIntroView() const
	{
		return spectator.introCurr && spectator.introMatch == room.match &&
			spectator.introSeat == spectator.pendingTarget && spectator.introPeerId == spectator.pendingPeerId;
	}

	bool HasSyncV2SpectatorView() const
	{
		if (spectator.pendingTarget < 1 || spectator.pendingTarget > 4)
			return false;
		const auto& rep = spectator.syncV2Replica.Seat(static_cast<uint8_t>(spectator.pendingTarget - 1));
		return rep.HasValidState() && spectator.activeTarget == spectator.pendingTarget &&
			spectator.displayMatch == room.match && spectator.displayPeerId == spectator.pendingPeerId;
	}

	bool IsSpectateViewActive() const
	{
		const bool playing = TeammatePhase() && room.result == 'R' && match == 'R';
		return (playing || ObserverSpectatePhase()) && !roomClosed && departing.empty() &&
			spectator.activeTarget != 0 && spectator.activeTarget == spectator.pendingTarget &&
			(spectator.display || HasSyncV2SpectatorView() || HasSpectatorIntroView()) &&
			spectator.displayMatch == room.match && spectator.displayPeerId == spectator.pendingPeerId &&
			std::ranges::any_of(room.members, [this](const RoomMember& member) {
				return member.seat == spectator.activeTarget && member.id == spectator.displayPeerId;
			});
	}

	bool CanWatchFromCoop() const
	{
		return room.coopRole == RelayCoop::Role::P2 && coop.phase == RelayCoop::Phase::Playing &&
			TeammatePhase() && room.result == 'R' && room.finish == FinishKind::None &&
			!paused && !manual && !coop.pause.paused && !room.coopIncoming && !room.coopOutgoing &&
			room.swapFrom != room.self && room.swapTo != room.self;
	}

	void SwitchGuestView(bool away, uint64_t now)
	{
		if (coop.role != RelayCoop::Role::P2 || away == (spectator.pendingTarget != 0))
			return;
		// Reset increments the decoder generation, fencing even a decode already in progress.
		RelaySpectatorView::ResetSpectatorVisuals();
		BattleLightingFrame::RemoteInstance().Reset();
		if (coop.decoder)
			coop.decoder->Reset(coop.match);
		coop.latestFrame.clear();
		coop.muteHistoryUntil = away ? 0 : now + CoopState::AudioHistoryMs;
		coop.cursor = {};
		coop.sentCursor.reset();
		coop.nextCursorAt = coop.nextViewSyncAt = 0;
		if (away)
		{
			// A final neutral cursor also hides the pointer on legacy hosts.
			SendCoop(RelayCoop::Kind::CursorSync, RelayCoop::EncodeCursor({}, coop.pixelCursor), coop.nextSequence++);
			std::erase_if(coop.pendingInputs, [](const auto& input) {
				using enum RelayCoop::InputAction;
				const auto action = static_cast<RelayCoop::InputAction>(input.payload.front());
				return input.header.phase == RelayCoop::Phase::Playing &&
					action != StatsSaved && action != RefreshReceipt && action != ReleaseCarts;
			});
		}
		SDL_Log("Relay coop guest viewing_away=%d control_gen=%llu frame_gen=%llu", away,
			static_cast<unsigned long long>(coop.generation),
			static_cast<unsigned long long>(coop.frame.peer ? coop.frame.peer->Generation() : 0));
	}

	void ClearSpectator()
	{
		const std::lock_guard lock(mSpectateMutex);
		SwitchGuestView(false, SDL_GetTicks());
		++mSpectateEpoch;
		StopOnlineSpectator();
		const auto generation = spectator.generation;
		const auto uploadFrame = spectator.uploadFrame;
		spectator.pipeline.reset();
		if (spectator.syncV2) spectator.syncV2->Reset(nullptr);
		RelaySyncV2::SetSyncV2CaptureActive(false);
		RelaySpectatorView::ResetSpectatorVisuals();
		BattleLightingFrame::RemoteInstance().Reset();
		spectator = {};
		spectator.generation = generation + 1;
		spectator.uploadFrame = uploadFrame;
	}

	void ResetSpectatorFragments()
	{
		spectator.fragments = {};
	}

	// Called with mSpectateMutex held.
	void SetSpectatorTarget(int target, uint64_t peerId, uint64_t now)
	{
		SwitchGuestView(target != 0, now);
		++mSpectateEpoch;
		++spectator.generation;
		spectator.pendingTarget = target;
		spectator.pendingPeerId = peerId;
		spectator.pipeline.reset();
		spectator.syncV2Replica.RequestWatchSeat(target, now);
		RelaySpectatorView::ResetSpectatorVisuals();
		BattleLightingFrame::RemoteInstance().Reset();
		spectator.activeTarget = 0;
		spectator.display.reset();
		spectator.introPrev.reset();
		spectator.introCurr.reset();
		spectator.introMatch = spectator.introPeerId = 0;
		spectator.introSeat = 0;
		spectator.displayMatch = spectator.displayPeerId = 0;
		spectator.displayName.clear();
		spectator.lanSubscriptionIdentity = {};
		spectator.requestedAt = now;
		spectator.lastFrameAt = 0;
		spectator.lastAudioSequence = 0;
		spectator.pendingAudio.clear();
		spectator.audioIdentity = {};
		spectator.nextQuery = 0;
		ResetSpectatorFragments();
		// Unified 80 ms trailing-edge debounce: defer Watch / SPECTATE / RC until
		// PollDebouncedCursorSub commits so rapid F8 switches (A -> B -> A) never
		// transmit intermediate subscriptions.
		if (!RelaySyncV2::IsSyncV2PublishEnabled())
		{
			UpdateSpectatorSubscription(now);
			UpdateOnlineSpectatorSubscription();
		}
	}

	void RequestSpectatorTarget(int target, uint64_t peerId, uint64_t now)
	{
		const std::lock_guard lock(mSpectateMutex);
		SetSpectatorTarget(target, peerId, now);
	}

	auto SpectatorMember() const
	{
		return std::find_if(room.members.begin(), room.members.end(), [this](const RoomMember& member) {
			return member.seat == spectator.pendingTarget && member.id == spectator.pendingPeerId;
		});
	}

	void UpdateSpectatorSubscription(uint64_t now, const RelaySyncV2::CursorSubV2* explicitSub = nullptr)
	{
		if (IsOnlineRoom() || !joined || !hasRoomSnapshot || !SpectateTransportPhase() || !transport)
			return;
		// Only debounce seat-to-seat F8 switching once a LAN spectate token is already active.
		if (!explicitSub && !spectator.token.empty() && RelaySyncV2::IsSyncV2PublishEnabled() &&
			spectator.syncV2Replica.HasPendingSwitch())
			return;
		if (!explicitSub && now < spectator.nextQuery)
			return;
		const auto target = SpectatorMember();
		const int seatToWatch = (room.observerSeat || TeammatePhase()) && target != room.members.end() ? target->seat : 0;
		const std::string query = explicitSub
			? std::format("SPECTATE 4 {} {} {} {} {} {}\n", room.match, seatToWatch, spectator.generation,
				explicitSub->have_epoch, explicitSub->have_seq, explicitSub->switch_gen)
			: std::format("SPECTATE 4 {} {} {}\n", room.match, seatToWatch, spectator.generation);
		if (transport->SendCapacity() >= query.size() + 4096 &&
			transport->TrySend(query) == RelayTransport::SendResult::Queued)
		{
			spectator.lanSubscriptionIdentity = {mSpectateEpoch, seatToWatch ? target->id : 0};
			spectator.nextQuery = now + ((!spectator.demand && room.phase != 'P') ? 200 : 350);
		}
	}

	void ApplySpectatorBatch(const RelaySyncV2::WireBatch& packets, uint64_t now, bool lan)
	{
		if (packets.empty()) return;
		const std::lock_guard lock(mSpectateMutex);
		const auto identity = CurrentSpectateIdentity();
		if (spectator.pendingTarget < 1 || spectator.pendingTarget > 4 ||
			spectator.syncV2Replica.HasPendingSwitch() ||
			(lan && identity != spectator.lanSubscriptionIdentity)) return;
		const auto expectedSeat = static_cast<uint8_t>(spectator.pendingTarget - 1);
		const auto targetTick = RelaySyncV2::CatchupTargetTick(packets, expectedSeat);
		bool matchedTarget = false;
		for (const auto& bytes : packets)
		{
			const auto routed = spectator.syncV2Replica.RouteWirePacketEx(bytes, now, lan, targetTick);
			if (routed.applied && routed.matchesDesiredTarget && routed.seatIndex == expectedSeat)
				matchedTarget = true;
		}
		if (!matchedTarget) return;
		auto& rep = spectator.syncV2Replica.Seat(expectedSeat);
		const auto member = SpectatorMember();
		if (member != room.members.end())
		{
			spectator.displayMatch = room.match;
			spectator.displayPeerId = identity.peerId;
			spectator.activeTarget = spectator.pendingTarget;
			spectator.displayName = member->name;
			spectator.lastFrameAt = now;
			if (room.phase == 'P' || room.phase == 'R')
			{
				spectator.introPrev.reset();
				spectator.introCurr.reset();
			}
			rep.BuildPlantStatusEntries(spectator.syncV2SpecPlantStatuses);
		}
		DrainBattleAudio(rep, member != room.members.end() && IsSpectateViewActive() && !paused && !manual,
			[&](const auto& cue) {
				if (spectator.pendingAudio.size() >= RelaySpectatorView::MaxAudioCues) return;
				spectator.audioIdentity = identity;
				spectator.pendingAudio.push_back({cue.eventId, cue.soundId});
			});
	}

	bool AcceptSpectatorIntroLocked(std::string_view payload, uint64_t now)
	{
		if (payload.size() < 3 || payload[0] != 'C' || (payload[1] != 'F' && payload[1] != 'Z'))
			return false;
		if (room.phase == 'P' && HasSyncV2SpectatorView())
			return true;
		const auto identity = CurrentSpectateIdentity();
		if (spectator.pendingTarget < 1 || spectator.pendingTarget > 4 || !identity.peerId)
			return true;
		const auto member = SpectatorMember();
		if (member == room.members.end())
			return true;
		auto frame = std::make_shared<RelaySpectatorView::CoopFrame>();
		if (RelaySpectatorView::DecodeCoop(payload, now, *frame) != RelaySpectatorView::DecodeResult::Success)
			return true;
		if (spectator.introMatch != room.match || spectator.introSeat != spectator.pendingTarget ||
			spectator.introPeerId != identity.peerId)
			spectator.introPrev.reset();
		else
			spectator.introPrev = spectator.introCurr;
		spectator.introCurr = std::move(frame);
		spectator.introMatch = room.match;
		spectator.introSeat = spectator.pendingTarget;
		spectator.introPeerId = identity.peerId;
		spectator.displayMatch = room.match;
		spectator.displayPeerId = identity.peerId;
		spectator.activeTarget = spectator.pendingTarget;
		spectator.displayName = member->name;
		spectator.lastFrameAt = now;
		++spectator.completed;
		spectator.receivedBytes += payload.size();
		spectator.receivedPeak = std::max(spectator.receivedPeak, payload.size());
		return true;
	}

	void ReadSpectatorDatagram(std::span<const char> packet, uint64_t now, RelaySyncV2::WireBatch& packets)
	{
		const std::lock_guard lock(mSpectateMutex);
		const auto identity = spectator.lanSubscriptionIdentity;
		constexpr size_t header = 12;
		if (packet.size() <= header || packet.size() > header + SpectatorFragmentBytes || packet[0] != 3 ||
			!identity.peerId || identity != CurrentSpectateIdentity() || packet[1] != spectator.pendingTarget ||
			SpectatorNumber(packet.data() + 2) != spectator.generation)
			return;
		const uint32_t frame = SpectatorNumber(packet.data() + 6);
		const auto index = static_cast<unsigned char>(packet[10]);
		const auto count = static_cast<unsigned char>(packet[11]);
		if (auto data = spectator.fragments.Push(frame, index, count, {packet.data()+header, packet.size()-header}))
		{
			if (data->size() >= 24 && (*data)[0] == 'R' && (*data)[1] == 'S')
			{
				packets.emplace_back(data->begin(), data->end());
			}
			else if (!AcceptSpectatorIntroLocked(*data, now))
			{
				spectator.Pipeline().Submit(std::move(*data), now);
			}
		}
	}

	void ConsumeSpectator(uint64_t now)
	{
		const std::lock_guard lock(mSpectateMutex);
		const auto identity = CurrentSpectateIdentity();
		if (!spectator.pipeline || !spectator.pendingTarget || !identity.peerId) return;
		const auto member = SpectatorMember();
		if (member == room.members.end()) return;
		RelaySpectatorView::Snapshot frameView;
		RelaySpectatorView::DecodeResult result{};
		uint64_t received = 0;
		size_t bytes = 0;
		if (!spectator.pipeline->Poll(now, frameView, result, received, bytes))
		{
			if (frameView.frame) spectator.display = std::move(frameView);
			return;
		}
		if (result == RelaySpectatorView::DecodeResult::VersionMismatch)
		{
			coop.viewUnavailable = coop.role == RelayCoop::Role::P2;
			SetSpectatorTarget(0, 0, now);
			spectator.incompatiblePeers.insert(identity.peerId);
		}
		else if (result == RelaySpectatorView::DecodeResult::Success)
		{
			const bool playAudio = IsSpectateViewActive() && spectator.lastFrameAt && now - spectator.lastFrameAt <= 400 && !paused && !manual;
			for (const auto& cue : RelaySpectatorView::AudioCues(frameView))
			{
				if (cue.sequence <= spectator.lastAudioSequence)
					continue;
				spectator.lastAudioSequence = cue.sequence;
				if (playAudio && spectator.pendingAudio.size() < RelaySpectatorView::MaxAudioCues)
				{
					spectator.audioIdentity = identity;
					spectator.pendingAudio.push_back(cue);
				}
			}
			++spectator.completed;
			spectator.receivedBytes += bytes;
			spectator.receivedPeak = std::max(spectator.receivedPeak, bytes);
			if (!spectator.lastFrameAt)
				SDL_Log("Relay spectator first frame: seat=%d bytes=%zu elapsed=%llu ms.",
					spectator.pendingTarget, bytes, static_cast<unsigned long long>(now - spectator.requestedAt));
			spectator.display = std::move(frameView);
			spectator.displayMatch = room.match;
			spectator.displayPeerId = identity.peerId;
			spectator.activeTarget = spectator.pendingTarget;
			spectator.displayName = member->name;
			spectator.lastFrameAt = received;
		}
	}

	void CaptureSpectatorFrame(Board& board)
	{
		const auto now = SDL_GetTicks();
		std::array<RelaySpectatorView::AudioCue, RelaySpectatorView::MaxAudioCues> cues{};
		size_t count = 0;
		for (const auto& entry : battleAudio)
			if (now - entry.time <= 180)
				cues[count++] = entry.cue;
		spectator.Pipeline().Capture(board, std::span(cues).first(count));
	}

	void ReportSpectatorStats(uint64_t now, bool active)
	{
		auto& view = spectator;
		if (active && !view.statsSince)
			view.statsSince = now;
		if (active && now - view.statsSince < SpectatorStatsMs)
			return;
		if (active)
		{
			const auto seconds = (now - view.statsSince) / 1000.0;
			if (view.pipeline)
			{
				const auto& stats = view.pipeline->stats;
				SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
					"Spectator capture_raw_us=%llu worker_encode_us=%llu raw_bytes=%zu wire_bytes=%zu "
					"dropped_items=%zu dropped_bytes=%zu effective_publish_fps=%.2f server_hint_interval_ms=%u effective_spacing_ms=%u "
					"worker_decode_us=%llu draw_us=%llu buffer_delay_ms=%.2f arrival_jitter_ms=%.2f "
					"capture_interval_ms=%u interp_matched_count=%zu interp_total_count=%zu",
					static_cast<unsigned long long>(stats.captureUs), static_cast<unsigned long long>(stats.encodeUs),
					stats.rawBytes, stats.wireBytes, stats.dropped, stats.droppedBytes, view.sent / seconds, unsigned(view.hint), unsigned(view.spacing),
					static_cast<unsigned long long>(stats.decodeUs), static_cast<unsigned long long>(stats.drawUs),
					stats.delay, stats.jitter, stats.interval, stats.matched, stats.total);
			}
			SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
				"Relay spectator link=%s sampled_fps=%.1f published_fps=%.1f received_fps=%.1f "
				"encoded_mean=%zu encoded_peak=%zu receive_mean=%zu receive_peak=%zu "
				"sent_bytes=%zu replaced=%zu congestion_drops=%zu",
				IsOnlineRoom() ? "websocket" : "lan", view.sampled / seconds, view.sent / seconds,
				view.completed / seconds, view.sampled ? view.encodedBytes / view.sampled : 0,
				view.encodedPeak, view.completed ? view.receivedBytes / view.completed : 0,
				view.receivedPeak, view.uploadBytes, view.replaced, view.congestionDrops);
		}
		view.statsSince = active ? now : 0;
		view.sampled = view.sent = view.completed = view.replaced = view.congestionDrops = 0;
		view.encodedBytes = view.encodedPeak = view.receivedBytes = view.receivedPeak = view.uploadBytes = 0;
	}

	uint32_t NextLanSpectatorUploadFrame()
	{
		if (transport)
		{
			if (const uint32_t seq = transport->NextLanSpectatorUploadSequence(); seq != 0)
			{
				spectator.uploadFrame = seq;
				return seq;
			}
		}
		if (++spectator.uploadFrame == 0)
			++spectator.uploadFrame;
		return spectator.uploadFrame;
	}

	void PumpLanSpectatorRawUpload()
	{
		auto& view = spectator;
		for (size_t part = 0; part < 8; ++part)
		{
			if (view.upload.empty())
			{
				if (view.latest.empty())
					break;
				view.upload.swap(view.latest);
				view.uploadOffset = 0;
				NextLanSpectatorUploadFrame();
			}
			const auto length = std::min(SpectatorFragmentBytes, view.upload.size() - view.uploadOffset);
			std::string packet(1, '\2');
			packet += view.token;
			AppendSpectatorNumber(packet, view.uploadFrame);
			packet.push_back(static_cast<char>(view.uploadOffset / SpectatorFragmentBytes));
			packet.push_back(static_cast<char>((view.upload.size() + SpectatorFragmentBytes - 1) / SpectatorFragmentBytes));
			packet.append(view.upload, view.uploadOffset, length);
			if (!transport->SendSpectator(packet))
			{
				++view.congestionDrops;
				view.upload.clear();
				break;
			}
			view.uploadBytes += packet.size();
			view.uploadOffset += length;
			if (view.uploadOffset == view.upload.size())
			{
				++view.sent;
				view.upload.clear();
				break;
			}
		}
	}

	bool PublishSpectatorIntroIfNeeded(Board& board, bool online, size_t maxBytes)
	{
		if (!board.mApp)
			return false;
		const auto scene = board.mApp->mGameScene;
		if (scene != SCENE_LEVEL_INTRO && scene != SCENE_ZOMBIES_WON)
			return false;
		const auto now = SDL_GetTicks();
		if (now >= spectator.nextIntroCaptureMs && maxBytes > 64)
		{
			const bool mutatorRevealActive = board.mCutScene && board.mCutScene->mMutatorRevealTicks > 0;
			spectator.nextIntroCaptureMs = now + (mutatorRevealActive ? 50 : 80);
			const auto raw = RelaySpectatorView::CaptureCoopRaw(board, room.match, ++spectator.introSeq, {});
			std::string encoded = RelaySpectatorView::EncodeCoopRaw(raw);
			if (!encoded.empty() && encoded.size() <= maxBytes)
			{
				++spectator.sampled;
				spectator.encodedBytes += encoded.size();
				spectator.encodedPeak = std::max(spectator.encodedPeak, encoded.size());
				if (online)
				{
					if (transport->SendSpectator(encoded))
					{
						++spectator.sent;
						spectator.uploadBytes += encoded.size();
					}
					else
						++spectator.congestionDrops;
				}
				else
				{
					spectator.latest = std::move(encoded);
				}
			}
		}
		if (!online)
			PumpLanSpectatorRawUpload();
		return true;
	}

	void PublishSpectator(Board& board)
	{
		if (PublishSpectatorIntroIfNeeded(board, false, SpectatorFragmentLimit * SpectatorFragmentBytes))
			return;
		if (board.mApp && board.mApp->mGameScene != SCENE_PLAYING)
			return;
		if (RelaySyncV2::IsSyncV2PublishEnabled())
		{
			// If Coop P1 is actively streaming battle frames on coop.frame.peer, avoid double publishing.
			if (coop.role == RelayCoop::Role::P1 && coop.phase && *coop.phase >= RelayCoop::Phase::Playing &&
				!coop.partnerAwayUntil && coop.frame.peer && coop.frame.peer->Active())
				return;
			auto& pipe = spectator.SyncV2();
			const bool hasCoop2P = coop.role == RelayCoop::Role::P1;
			const uint8_t seatIdx = room.self > 0 ? static_cast<uint8_t>(room.self - 1) : 0;
			pipe.Configure(seatIdx, hasCoop2P, hasCoop2P ? 3 : 5, hasCoop2P ? 60 : 40);
			RelaySyncV2::SetSyncV2CaptureActive(true);
			pipe.TickCapture(board, board.mMainCounter, false);
			RelaySyncV2::RelaySyncEncodePipelineV2::EncodedPacket pkt{};
			while (pipe.PollEncoded(pkt))
			{
				if (!pkt.wire.empty())
				{
					if (transport->SendSyncV2(pkt.wire))
					{
						++spectator.sampled;
						++spectator.sent;
						spectator.encodedBytes += pkt.wire.size();
						spectator.uploadBytes += pkt.wire.size();
						spectator.encodedPeak = std::max(spectator.encodedPeak, pkt.wire.size());
					}
					else
					{
						++spectator.congestionDrops;
						pipe.HandleSendBackpressure(&board);
						break;
					}
				}
			}
			return;
		}
		auto& view = spectator;
		const auto now = SDL_GetTicksNS();
		constexpr size_t burst = 8 * SpectatorPacketLimit;
		if (view.refillNs)
			view.sendCredit = std::min<double>(burst,
				view.sendCredit + (now - view.refillNs) * (static_cast<double>(SpectatorLanRate) / SpectatorSecondNs));
		view.refillNs = now;

		if (now >= view.nextCaptureNs)
		{
			CaptureSpectatorFrame(board);
			const auto goal = std::min(60.0,
				SpectatorLanRate / std::max(1.0, view.encodedMean)) * view.backoff;
			const auto interval = static_cast<uint64_t>(SpectatorSecondNs / goal) + 1;
			// Preserve fractional polling cadence, without trying to catch up after a stall.
			view.nextCaptureNs = std::max(view.nextCaptureNs + interval, now + (interval + 1) / 2);
		}

		std::string frame;
		if (view.Pipeline().Take(frame) && !frame.empty() && frame.size() <= SpectatorFragmentLimit * SpectatorFragmentBytes)
		{
			const auto cost = frame.size() + SpectatorUploadHeader *
				((frame.size() + SpectatorFragmentBytes - 1) / SpectatorFragmentBytes);
			view.encodedMean = view.encodedMean ? view.encodedMean * 0.8 + cost * 0.2 : cost;
			++view.sampled;
			view.encodedBytes += frame.size();
			view.encodedPeak = std::max(view.encodedPeak, frame.size());
			view.replaced += !view.latest.empty();
			view.latest = std::move(frame);
		}

		for (size_t part = 0; part < 8; ++part)
		{
			if (view.upload.empty())
			{
				if (view.latest.empty() || view.sendCredit < std::min(view.latest.size(), SpectatorFragmentBytes) + SpectatorUploadHeader)
					break;
				view.upload.swap(view.latest);
				view.uploadOffset = 0;
				NextLanSpectatorUploadFrame();
			}
			const auto length = std::min(SpectatorFragmentBytes, view.upload.size() - view.uploadOffset);
			if (view.sendCredit < length + SpectatorUploadHeader)
				break;
			std::string packet(1, '\2');
			packet += view.token;
			AppendSpectatorNumber(packet, view.uploadFrame);
			packet.push_back(static_cast<char>(view.uploadOffset / SpectatorFragmentBytes));
			packet.push_back(static_cast<char>((view.upload.size() + SpectatorFragmentBytes - 1) / SpectatorFragmentBytes));
			packet.append(view.upload, view.uploadOffset, length);
			view.sendCredit -= packet.size();
			if (!transport->SendSpectator(packet))
			{
				++view.congestionDrops;
				view.backoff = std::max(0.25, view.backoff * 0.75);
				view.upload.clear();
				break;
			}
			view.uploadBytes += packet.size();
			view.uploadOffset += length;
			if (view.uploadOffset == view.upload.size())
			{
				++view.sent;
				view.backoff = std::min(1.0, view.backoff + 0.02);
				view.upload.clear();
				break;
			}
		}
	}

	void PollSpectator(Board* board, uint64_t now)
	{
		if (!SpectateTransportPhase() || (!room.observerSeat && room.phase == 'P' && match != 'R'))
			return;
		if (!joined || !hasRoomSnapshot)
			return;
		const auto target = SpectatorMember();
		UpdateSpectatorSubscription(now);
		if (spectator.token.empty())
			return;
		if (now >= spectator.nextHeartbeat)
		{
			transport->SendSpectator(std::string(1, '\1') + spectator.token);
			spectator.nextHeartbeat = now + 500;
		}
		RelaySyncV2::WireBatch packets;
		std::array<char, SpectatorPacketLimit + 1> buffer;
		for (size_t i = 0; i < 32; ++i)
		{
			const auto length = transport->PollSpectator(buffer);
			if (!length)
				break;
			// Handle LAN REQ_IFRAME ("RI") control frame directed at 1P publisher
			if (length >= 18 && buffer[0] == 3 && buffer[12] == 'R' && buffer[13] == 'I')
			{
				if (spectator.syncV2)
					spectator.syncV2->ForceNextIFrame();
				continue;
			}
			if (target != room.members.end() && target->online)
				ReadSpectatorDatagram(std::span<const char>(buffer.data(), length), now, packets);
		}
		ApplySpectatorBatch(packets, now, true);
		if (spectator.demand && board)
			PublishSpectator(*board);
		else
		{
			spectator.upload.clear();
			spectator.latest.clear();
			if (spectator.pipeline) spectator.pipeline->Idle();
			if (coop.role != RelayCoop::Role::P1)
			{
				if (spectator.syncV2) spectator.syncV2->Reset(nullptr);
				if (RelaySyncV2::IsSyncV2PublishEnabled()) RelaySyncV2::SetSyncV2CaptureActive(false);
			}
			spectator.nextCaptureNs = spectator.refillNs = 0;
			spectator.sendCredit = spectator.encodedMean = 0;
			spectator.backoff = 1;
		}
		// F8 80 ms debounced CURSOR_SUB & LAN SPECTATE commit + LAN UDP SYNC_NACK dispatch
		RelaySyncV2::CursorSubV2 sub{};
		if (spectator.syncV2Replica.PollDebouncedCursorSub(now, sub))
		{
			UpdateSpectatorSubscription(now, &sub);
			transport->SendSyncV2CursorSub(sub.target_seat, sub.switch_gen, sub.have_epoch, sub.have_seq, sub.flags);
		}
		if (spectator.pendingTarget >= 1 && spectator.pendingTarget <= 4)
		{
			RelaySyncV2::SyncNackV2 nack{};
			if (spectator.syncV2Replica.Seat(static_cast<uint8_t>(spectator.pendingTarget - 1)).TakePendingNack(now, nack))
				transport->SendSyncV2Nack(nack.seat_index, nack.epoch_id, nack.last_good_seq);
		}
		ReportSpectatorStats(now, spectator.demand || (target != room.members.end() && target->online));
	}

	void StopOnlineSpectator()
	{
		if (spectator.pipeline) spectator.pipeline->Idle();
		if (coop.role != RelayCoop::Role::P1)
		{
			if (spectator.syncV2) spectator.syncV2->Reset(nullptr);
			if (RelaySyncV2::IsSyncV2PublishEnabled()) RelaySyncV2::SetSyncV2CaptureActive(false);
		}
		if (!onlineSpectatorRequest.match)
			return;
		if (transport)
			transport->UpdateOnlineSpectator(0, 0, 0, mSpectateEpoch, 0);
		onlineSpectatorRequest = {};
		spectator.sendCredit = 0;
		spectator.refillNs = 0;
		ReportSpectatorStats(0, false);
	}

	void PublishOnlineSpectator(Board& board, const RelayTransport::SpectatorLimits& limits)
	{
		if (limits.framesPerSecond && limits.frameBytes &&
			PublishSpectatorIntroIfNeeded(board, true, std::min(OnlineSpectatorPayloadLimit, limits.frameBytes)))
			return;
		if (board.mApp && board.mApp->mGameScene != SCENE_PLAYING)
			return;
		if (RelaySyncV2::IsSyncV2PublishEnabled())
		{
			// When Coop P1 is actively publishing on /coop/frame (ingested into shared SeatSyncCache), skip duplicate /spectate upload!
			if (coop.role == RelayCoop::Role::P1 && coop.phase && *coop.phase >= RelayCoop::Phase::Playing &&
				!coop.partnerAwayUntil && coop.frame.peer && coop.frame.peer->Active())
				return;
			if (!limits.framesPerSecond || !limits.frameBytes)
			{
				if (spectator.syncV2) spectator.syncV2->Reset(nullptr);
				RelaySyncV2::SetSyncV2CaptureActive(false);
				return;
			}
			auto& pipe = spectator.SyncV2();
			uint8_t reqSeat = 0;
			uint16_t reqEpoch = 0;
			if (transport->TakeSyncV2ReqIframe(reqSeat, reqEpoch))
				pipe.ForceNextIFrame();
			const bool hasCoop2P = coop.role == RelayCoop::Role::P1;
			const uint8_t seatIdx = room.self > 0 ? static_cast<uint8_t>(room.self - 1) : 0;
			const int baseTicks = hasCoop2P ? 3 : 5;
			// Only slow down SyncV2 cadence on real upload congestion backoff, never on the static legacy v1 interval hint.
			const int dynamicTicks = (limits.effectiveSpacingMs > limits.recommendedIntervalMs)
				? std::clamp<int>((limits.effectiveSpacingMs + 5) / 10, baseTicks, 10)
				: baseTicks;
			pipe.Configure(seatIdx, hasCoop2P, baseTicks, hasCoop2P ? 60 : 40);
			RelaySyncV2::SetSyncV2CaptureActive(true);
			pipe.TickCapture(board, board.mMainCounter, false, dynamicTicks);
			RelaySyncV2::RelaySyncEncodePipelineV2::EncodedPacket pkt{};
			while (pipe.PollEncoded(pkt))
			{
				if (!pkt.wire.empty())
				{
					if (transport->SendSyncV2(pkt.wire))
					{
						++spectator.sampled;
						++spectator.sent;
						spectator.encodedBytes += pkt.wire.size();
						spectator.uploadBytes += pkt.wire.size();
						spectator.encodedPeak = std::max(spectator.encodedPeak, pkt.wire.size());
					}
					else
					{
						++spectator.congestionDrops;
						pipe.HandleSendBackpressure(&board);
						break;
					}
				}
			}
			return;
		}
		auto& view = spectator;
		const auto frameLimit = std::min(OnlineSpectatorPayloadLimit, limits.frameBytes);
		if (!limits.framesPerSecond || !frameLimit)
		{
			if (view.pipeline) view.pipeline->Idle();
			view.hint = view.spacing = 0;
			view.onlineNextSendNs = view.onlineNextCaptureNs = 0;
			view.sendCredit = 0;
			view.refillNs = 0;
			return;
		}
		const auto now = SDL_GetTicksNS();
		if (!view.refillNs) view.sendCredit = double(frameLimit);
		else if (limits.bytesPerSecond)
			view.sendCredit = std::min<double>(frameLimit,
				view.sendCredit + (now - view.refillNs) * (static_cast<double>(limits.bytesPerSecond) / SpectatorSecondNs));
		view.refillNs = now;
		view.hint = limits.recommendedIntervalMs;
		view.spacing = limits.effectiveSpacingMs;
		const auto interval = std::max<uint64_t>((SpectatorSecondNs + limits.framesPerSecond - 1) / limits.framesPerSecond,
			uint64_t(view.spacing) * 1'000'000);
		// Reserve room for a maximum-size payload before encoding, then charge the actual bytes.
		if (limits.bytesPerSecond && view.sendCredit < frameLimit) return;
		const auto advance = [now, interval](uint64_t deadline) {
			return deadline + interval > now ? deadline + interval : now + interval;
		};
		if (now >= view.onlineNextCaptureNs)
		{
			view.onlineNextCaptureNs = advance(view.onlineNextCaptureNs);
			CaptureSpectatorFrame(board);
		}
		std::string frame;
		if (now < view.onlineNextSendNs || !view.Pipeline().Take(frame)) return;
		view.onlineNextSendNs = advance(view.onlineNextSendNs);
		++view.sampled;
		view.encodedBytes += frame.size();
		view.encodedPeak = std::max(view.encodedPeak, frame.size());
		if (frame.empty() || frame.size() > frameLimit || !transport->SendSpectator(frame))
		{
			++view.congestionDrops;
			return;
		}
		if (limits.bytesPerSecond)
			view.sendCredit -= frame.size();
		view.uploadBytes += frame.size();
		++view.sent;
	}

	void UpdateOnlineSpectatorSubscription(bool forceCommit = false)
	{
		if (!IsOnlineRoom() || !joined || !hasRoomSnapshot || !transport || !SpectateTransportPhase() ||
			(!room.observerSeat && room.phase == 'P' && (room.result != 'R' || match != 'R')) || onlineSpectatorDisabled)
			return;
		// Only debounce seat-to-seat F8 switches on an already-bound match; initial match bind connects immediately.
		const bool alreadyBoundWatch = onlineSpectatorRequest.match == room.match && onlineSpectatorRequest.seat != 0;
		if (!forceCommit && alreadyBoundWatch && RelaySyncV2::IsSyncV2PublishEnabled() &&
			spectator.syncV2Replica.HasPendingSwitch())
			return;
		const auto target = SpectatorMember();
		const auto watchedSeat = (room.observerSeat || TeammatePhase()) && target != room.members.end() && target->online ? target->seat : 0;
		const OnlineSpectatorRequest request{room.match, static_cast<uint8_t>(watchedSeat), spectator.generation,
			{mSpectateEpoch, watchedSeat ? target->id : 0}};
		if (request != onlineSpectatorRequest)
		{
			transport->UpdateOnlineSpectator(request.match, request.seat, request.generation,
				request.identity.epoch, request.identity.peerId);
			onlineSpectatorRequest = request;
		}
	}

	void PollOnlineSpectator(Board* board, uint64_t now)
	{
		if ((!board && !room.observerSeat && room.coopRole != RelayCoop::Role::P2) || !joined || !hasRoomSnapshot || !transport ||
			!SpectateTransportPhase() || (!room.observerSeat && room.phase == 'P' && (room.result != 'R' || match != 'R')))
		{
			StopOnlineSpectator();
			return;
		}
		if (onlineSpectatorDisabled)
			return;
		// Commit debounced F8 seat switches at the 80 ms trailing edge: send binary RC
		// (carrying hot cursor) before JSON Watch ONLY when already bound to this match
		// so initial UpdateOnlineSpectator(match_id) cannot wipe a freshly queued RC.
		RelaySyncV2::CursorSubV2 committedSub{};
		const bool hasCommittedSub = spectator.syncV2Replica.PollDebouncedCursorSub(now, committedSub);
		const bool sendRcAfterBind = hasCommittedSub && onlineSpectatorRequest.match != room.match;
		if (hasCommittedSub && !sendRcAfterBind)
			transport->SendSyncV2CursorSub(committedSub.target_seat, committedSub.switch_gen,
				committedSub.have_epoch, committedSub.have_seq, committedSub.flags);
		UpdateOnlineSpectatorSubscription(hasCommittedSub);
		if (sendRcAfterBind && onlineSpectatorRequest.match == room.match)
			transport->SendSyncV2CursorSub(committedSub.target_seat, committedSub.switch_gen,
				committedSub.have_epoch, committedSub.have_seq, committedSub.flags);
		const auto request = onlineSpectatorRequest;
		// Poll RelaySync v2 packets (SyncBundle or single frame) on online /spectate
		{
			RelaySyncV2::WireBatch packets;
			auto& v2Buf = pollSpectateV2Buf;
			for (int k = 0; k < 16; ++k)
			{
				const auto v2Len = transport->PollSyncV2(v2Buf);
				if (v2Len <= 0) break;
				packets.emplace_back(v2Buf.data(), v2Buf.data() + v2Len);
			}
			ApplySpectatorBatch(packets, now, false);
			if (spectator.pendingTarget >= 1 && spectator.pendingTarget <= 4)
			{
				RelaySyncV2::SyncNackV2 nack{};
				if (spectator.syncV2Replica.Seat(static_cast<uint8_t>(spectator.pendingTarget - 1)).TakePendingNack(now, nack))
					transport->SendSyncV2Nack(nack.seat_index, nack.epoch_id, nack.last_good_seq);
			}
		}
		auto& buffer = pollSpectateBuf;
		const auto read = transport->PollOnlineSpectator(buffer);
		if (read.resetView && request.seat)
		{
			const std::lock_guard lock(mSpectateMutex);
			SetSpectatorTarget(spectator.pendingTarget, spectator.pendingPeerId, now);
		}
		if (read.disabled)
		{
			onlineSpectatorDisabled = true;
			StopOnlineSpectator();
			return;
		}
		if (request.seat && read.size > OnlineSpectatorHeader && read.size <= buffer.size() && buffer[0] == 1 &&
			buffer[9] == request.seat && SpectatorNumber(buffer.data() + 10) == request.generation &&
			SpectatorNumber(buffer.data() + 14) != 0)
		{
			const auto frameMatch = SpectatorNumber(buffer.data() + 1) |
				(static_cast<uint64_t>(SpectatorNumber(buffer.data() + 5)) << 32);
			if (frameMatch == request.match)
			{
				const std::lock_guard lock(mSpectateMutex);
				if (SpectateIdentity{read.epoch, read.peerId} == CurrentSpectateIdentity())
				{
					const std::string_view payload(buffer.data() + OnlineSpectatorHeader,
						read.size - OnlineSpectatorHeader);
					if (!AcceptSpectatorIntroLocked(payload, now))
						spectator.Pipeline().Submit(std::string(payload), now);
				}
			}
		}
		const auto limits = transport->GetOnlineSpectatorLimits();
		if (board)
			PublishOnlineSpectator(*board, limits);
		ReportSpectatorStats(now, limits.framesPerSecond || request.seat);
	}

	std::string BattleLine(std::string_view line) const
	{
		return roomMode ? std::format("M {} {}\n", room.match, line) : std::format("{}\n", line);
	}

	bool QueueMowerReport()
	{
		return Queue(BattleLine(std::format("MOWERS {}", localUsedMowerRows)));
	}

	bool QueueMowerExits()
	{
		return Queue(BattleLine(std::format("MOWER_EXIT {}", exitedMowerRows)));
	}

	void ApplyRelayedMowers(Board& board)
	{
		if (!activeMowerRows || board.mApp->mGameScene != SCENE_PLAYING)
			return;
		const unsigned arrivals = *activeMowerRows & ~(localUsedMowerRows | receivedMowerRows);
		if (!arrivals)
			return;
		const bool sixRows = board.StageHas6Rows();
		for (int row = 0; row < (sixRows ? 6 : 5); ++row)
		{
			const unsigned bit = 1U << RelayClient::RowToMowerSlot(row, sixRows);
			if (!(arrivals & bit) || board.mLawnMowers.mSize >= board.mLawnMowers.mMaxSize)
				continue;
			auto* mower = board.mLawnMowers.DataArrayAlloc();
			mower->LawnMowerInitialize(row);
			mower->StartRelayedMower();
			receivedMowerRows |= bit;
		}
	}

	bool RecordsDamage() const
	{
		return room.gameMode == GameMode::Score && supportsResults && damage.epoch && !damage.rebuilding &&
			room.phase == 'P' && room.result == 'R' && match == 'R' && !roomClosed && departing.empty();
	}

	bool DamageReady() const
	{
		return !supportsResults || (damage.epoch && !damage.rebuilding);
	}

	bool QueueCrossDamage(const std::string& command, DamageTotal& total, uint64_t now)
	{
		const auto line = BattleLine(command);
		if (line.size() > transport->SendCapacity() || !Queue(line, now))
			return false;
		total.sent = total.amount;
		return true;
	}

	bool FlushDamage(uint64_t now)
	{
		if (!damage.epoch || (room.phase != 'P' && room.finish != FinishKind::DefeatPending))
			return true;
		if (damage.rebuilding && room.phase == 'P')
			return Queue(BattleLine(std::format("DMGREBUILD {}", damage.epoch)), now);

		for (auto& [key, total] : damage.elements)
		{
			if (total.amount == total.sent)
				continue;
			const auto [from, seq, source, owner, pyro, reaction, target] = key;
			auto command = std::format("{} {} {} {} {} {} {}", pyro ? "PYRODAMAGE" : "BURNDAMAGE",
				damage.epoch, from, seq, static_cast<int>(source), owner, total.amount);
			if (reaction)
				command += std::format(" {} {}", reaction, target);
			if (!QueueCrossDamage(command, total, now))
				return false;
		}
		for (auto& [id, total] : damage.ice)
		{
			if (total.amount == total.sent)
				continue;
			if (!QueueCrossDamage(std::format("ICEDAMAGE {} {} {} {}",
				damage.epoch, id.first, id.second, total.amount), total, now))
				return false;
		}
		if (room.finish == FinishKind::DefeatPending)
		{
			if (!damage.doneSent)
			{
				if (!Queue(BattleLine(std::format("DAMAGEDONE {} {}", damage.epoch, damage.local)), now))
					return false;
				damage.doneSent = true;
			}
			return true;
		}
		return damage.local <= damage.accepted ||
			Queue(BattleLine(std::format("DAMAGE {} {}", damage.epoch, damage.local)), now);
	}

	bool FlushPlantStats(const Board* board, uint64_t now, bool beforeClear = false)
	{
		if (!board || !joined || !IsOnlineRoom() || room.observerSeat || room.coopRole == RelayCoop::Role::P2 ||
			!room.hasStage || room.stage.index <= 0 || (!beforeClear && sentPlantSequence == board->mStagePlantSequence))
			return true;
		auto stats = std::format("STAGE_PLANT_STATS {}", room.stage.index - 1);
		for (const auto& [seed, count] : board->mStagePlantedCounts)
			stats += std::format(" {}:{}", seed, std::min<uint32_t>(count, 9999));
		if (!Queue(BattleLine(stats), now))
			return false;
		sentPlantSequence = board->mStagePlantSequence;
		nextPlantReport = now + 1000;
		return true;
	}

	bool QueueClear(uint64_t now, std::optional<bool> sunflowerAlive = std::nullopt)
	{
		auto command = damage.epoch ? std::format("CLEAR {} {} {}", revision, damage.epoch, damage.local) :
			std::format("CLEAR {}", revision);
		if (sunflowerAlive)
			command += *sunflowerAlive ? " 1" : " 0";
		if (!Queue(BattleLine(command), now))
			return false;
		clearSent = revision;
		return true;
	}

	void UpdateDamageBase(uint64_t epoch, uint64_t accepted)
	{
		if (!epoch || epoch < damage.epoch)
			return;
		if (damage.epoch != epoch)
		{
			if (damage.epoch)
				damage.rebuilding = false;
			damage.epoch = epoch;
			damage.accepted = damage.local = accepted;
			damage.doneSent = false;
			return;
		}
		damage.accepted = std::max(damage.accepted, accepted);
		damage.local = std::max(damage.local, damage.accepted);
	}

	void CommitFinish()
	{
		if (room.finish == finishUpdate.kind && finishDeadline)
			finishDeadline = std::min(finishDeadline, finishUpdate.deadline);
		else
			finishDeadline = finishUpdate.deadline;
		room.finish = finishUpdate.kind;
		room.defeatScene = finishUpdate.defeatScene;
		room.resultRows = std::move(finishUpdate.rows);
		finishUpdate = {};
	}

	void ClearMatch()
	{
		ClearSpectator();
		supportsResults = false;
		supportsDefeatScene = false;
		puppeteer = {};
		puppeteerLocal = {};
		damage = {};
		finishUpdate = {};
		finishDeadline = 0;
		pending.clear();
		breachRejectCounts.clear();
		enemyHexVoteSettledAt = 0;
		kickVote = {};
		pendingKills.clear();
		nextKillSequence = 1;
		plantRerollSeq = 0;
		pendingAugmentRerollFx.reset();
		interruptRawMilli = 0;
		counteredBall = 0;
		nextBossDmgSequence = 1;
		bossDamage.clear();
		sentKills = 0;
		acceptedGifts.clear();
		nextSunGiftAt = 0;
		pendingGiftRefunds.clear();
		debitedGifts.clear();
		spawnedZombies.clear();
		spawnedGifts.clear();
		appliedIceCasts.clear();
		appliedCharmKillXps.clear();
		nextRushSeq = 1;
		nextScoreKillSeq = 1;
		nextScoreHoardSeq = 1;
		pendingRushAcks.clear();
		incomingElements.clear();
		incomingPyro.clear();
		incomingJalapenos.clear();
		deliveries.clear();
		teammates.clear();
		localUsedMowerRows = 0;
		battleAudio.clear();
		battleAudioSequence = 0;
		receivedMowerRows = exitedMowerRows = 0;
		activeMowerRows.reset();
		sentPlantSequence.reset();
		nextPlantReport = 0;
		clearSent.reset();
		replayAfter.reset();
		nextRequest = 1;
		revision = 0;
		match = 'R';
		ready = paused = manual = false;
		coop.partnerPauseHeld = false;
	}

	void RoomError(std::string code)
	{
		if (!serverStatus.target.empty() && (code == "DISCONNECTED" || code == "TIMEOUT" ||
			code == "UNAVAILABLE" || code == "CONNECTION_REFUSED" || code == "SESSION" || code == "NOT_FOUND"))
			code = "MAINTENANCE";
		if (roomErrors.size() < 16)
			roomErrors.push_back(std::move(code));
	}

	bool IsOnlineRoom() const { return !room.serverAddress.empty(); }

#ifdef PVZ_RELAY_ONLINE
	void SendIdentity(int avatar)
	{
		const auto caps = RelayOnline::CapabilitiesFor(onlineServer);
		const bool show = onlineServer.IsOfficial() && caps.avatar && gLawnApp && gLawnApp->ShouldSendQqAvatarForOnline();
		const bool needKey = show || (!onlineWatching && caps.leaderboard);
		if (joined && transport)
			transport->SendOnlineAvatar(avatar, show, needKey ? std::string_view(RelayOnline::CloudSaveKey()) : std::string_view{});
	}
#endif

	static std::unique_ptr<State> OpenOnline(RelayOnline::Server server, std::string_view roomId,
		RelayCloudSave::CreateOptions cloud = {})
	{
		auto state = std::make_unique<State>();
		state->expectedRoom = roomId;
		state->roomMode = true;
		state->room.crossNetwork = true;
		state->room.port = 0;
		state->room.serverAddress = server.address;
		state->createdAt = state->lastContact = SDL_GetTicks();
		if (cloud.clientUid.empty())
			cloud.clientUid = RelayOnline::CloudClientUid();
		State* rawState = state.get();
		state->onlineServer = std::move(server);
		state->makeTransport = [rawState, cloud = std::move(cloud)] {
			RelayCloudSave::CreateOptions opts;
			opts.clientUid = cloud.clientUid;
			if (!rawState->joinedBefore)
			{
				opts.cloudSaveKey = cloud.cloudSaveKey;
				opts.cloudSaveSlot = cloud.cloudSaveSlot;
				opts.resumeCode = cloud.resumeCode;
				opts.allowSpectate = cloud.allowSpectate;
				opts.useQqAvatar = cloud.useQqAvatar;
				opts.avatarSaveKey = cloud.avatarSaveKey;
			}
			return RelayOnline::MakeTransport(rawState->onlineServer, opts);
		};
		return state;
	}

	bool OpenAddress(std::string_view host, int port)
	{
		transport = MakeRelayTcpTransport(host, port);
		if (!transport)
			return false;
		tcpPort = port;
		makeTransport = [this, host = std::string(host)] { return MakeRelayTcpTransport(host, tcpPort); };
		return true;
	}

	bool HasTransport() const
	{
		return transport && transport->IsActive();
	}

	uint64_t NextReconnectDelayMs(uint64_t now)
	{
		static constexpr uint64_t BaseMs[3] = {500, 1000, 2000};
		const uint32_t idx = reconnectAttempts < 2 ? reconnectAttempts : 2;
		if (reconnectAttempts < 3)
			++reconnectAttempts;
		const uint64_t mix = now ^ (static_cast<uint64_t>(reconnectAttempts) * 0x9e3779b97f4a7c15ULL);
		const int64_t jitter = static_cast<int64_t>(mix % 301ULL) - 150;
		return static_cast<uint64_t>(static_cast<int64_t>(BaseMs[idx]) + jitter);
	}

	static bool IsOnlineResumeTerminalError(std::string_view code)
	{
		return code == "SESSION" || code == "NOT_FOUND" || code == "CLOSED" || code == "LEFT" ||
			code == "KICKED" || code == "VOTE_KICKED" || code == "COOP_HOST_KICKED" ||
			code == "VERSION" || code == "VERSION_OUTDATED" || code == "COOP_VERSION" ||
			code == "EXTENSIONS" || code == "EXTENSIONS_MISSING" ||
			code == "SPECTATE_DISABLED" || code == "COOP_DISABLED" || code == "CLOUD_SAVE_DISABLED" ||
			code == "FULL" || code == "WATCH_FULL" || code == "STARTED" || code == "MATCH_STARTED" ||
			code == "PASSWORD" || code == "SERVER_PASSWORD" || code == "SERVER_RETIRED" ||
			code == "INVALID_SERVER" || code == "INSECURE" ||
			code == "MAINTENANCE_DRAINING" || code == "HOST_BUSY" || code == "NOT_HOST" || code == "CAPACITY";
	}

	void Disconnect(uint64_t now)
	{
		if (transport)
		{
			transport->Close();
			onlineCreateStarted |= transport->CreateMayHaveReachedServer();
			transport.reset();
		}
		coop.control = {};
		coop.frame = {};
		coop.latestFrame.clear();
		coopIdentity.reset();
		coopProbe = gloveProbe = gloveHudSupported = false;
		watchProbe = false;
		supportsResults = false;
		supportsDefeatScene = false;
		observerUpdate = 0;
		observerSeatsUpdate = false;
		observerMembersUpdate = {};
		joined = ready = paused = waitingForSync = sawRoomInSync = false;
		lastSyncRev = pendingSyncRev = 0;
		onlineHelloQueued = false;
		onlineSpectatorRequest = {};
		onlineSpectatorDisabled = false;
		spectator.token.clear();
		spectator.upload.clear();
		spectator.latest.clear();
		spectator.demand = false;
		spectator.sendCredit = 0;
		spectator.refillNs = spectator.nextCaptureNs = 0;
		ReportSpectatorStats(now, false);
		spectator.nextQuery = spectator.nextHeartbeat = 0;
		RequestSpectatorTarget(spectator.pendingTarget, spectator.pendingPeerId, now);
		hasRoomSnapshot = false;
		pendingExtensions.reset();
		memberUpdates.clear();
		finishUpdate = {};
		// A queued report may not have reached the server. Totals can be replayed safely.
		for (auto& entry : damage.elements)
			entry.second.sent = 0;
		for (auto& entry : damage.ice)
			entry.second.sent = 0;
		damage.doneSent = false;
		sentKills = 0;
		nextCoinRetry = 0;
		if (roomMode && joinedBefore && !disconnectedAt)
			disconnectedAt = now;
		for (auto& teammate : teammates)
			teammate.online = false;
		receivedCoins.clear();
		coinReceiptDeadline = 0;
		coinReceiptError.clear();
		incoming.clear();
		configHash.clear();
		configJson.clear();
		configLength = 0;
		deliveries.clear();
		sentPlantSequence.reset();
		clearSent.reset();
		replayAfter.reset();
		retryAt = now + ((roomMode && joinedBefore && !roomClosed) ? NextReconnectDelayMs(now) : 500);
		if (roomMode && !departing.empty() && !roomClosed && (joinedBefore || !HasTransport()))
		{
			departingDeadline = 0;
			coinDrainDeadline = 0;
			lanConnRefusedStreak = 0;
			roomClosed = true;
			room.phase = 'X';
			roomErrors.clear();
		}
	}

	bool Queue(std::string_view bytes, uint64_t now = SDL_GetTicks())
	{
		if (coinReceiptDeadline || (transport && transport->IsDraining()))
			return false;
		const auto result = transport ? transport->TrySend(bytes) : RelayTransport::SendResult::Closed;
		if (result == RelayTransport::SendResult::Queued)
			return true;
		// The worker can enter terminal drain between the check and TrySend.
		if (transport && transport->IsDraining())
			return false;
		if (result == RelayTransport::SendResult::Full)
		{
			SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Relay send queue full. Reconnecting.");
			if (roomMode && room.phase == 'W')
				RoomError("DISCONNECTED");
		}
		Disconnect(now);
		return false;
	}

	void ReplayPending(uint64_t now)
	{
		if (!replayAfter)
			return;
		for (auto request = pending.upper_bound(*replayAfter); request != pending.end(); ++request)
		{
			if (request->second.line.size() > transport->SendCapacity())
				return;
			if (!Queue(request->second.line, now))
				return;
			replayAfter = request->first;
		}
		replayAfter.reset();
	}

	void FlushKills(uint64_t now)
	{
		if (pendingKills.empty() || !hasRoomSnapshot || !room.hasProgress || replayAfter ||
			room.phase != 'P' || room.result != 'R' || !departing.empty())
			return;
		while (sentKills < pendingKills.size())
		{
			const auto& kill = pendingKills[sentKills];
			const auto line = BattleLine(std::format("KILL {} {} {}", kill.sequence, static_cast<int>(kill.kind), kill.armorExperience));
			if (line.size() > transport->SendCapacity() || !Queue(line, now))
				return;
			++sentKills;
		}
	}

	void LogRoomParseFailure(std::string_view line, std::string_view reason) const
	{
		if (!roomMode || Sexy::GetAppDataFolder().empty())
			return;
		const auto path = Sexy::PathFromU8(Sexy::GetAppDataPath("relay-network.log"));
		std::error_code error;
		std::filesystem::create_directories(path.parent_path(), error);
		if (error)
			return;
		std::ofstream log(path, std::ios::app);
		if (log)
			log << std::format("token={} length={} phase={} match={} syncRev={} reason={}\n",
				SafeRoomCommand(line), line.size(), room.phase, room.match,
				pendingSyncRev ? pendingSyncRev : lastSyncRev, reason);
	}

	void PollTransport(Board* board, uint64_t now)
	{
		if (roomClosed)
			return;
		if (coinReceiptDeadline)
		{
			// Poll flushes the LAN socket. The online worker also closes after sending SAVED.
			char ignored[256];
			if (HasTransport())
				transport->Poll(ignored);
			if (!HasTransport() || now >= coinReceiptDeadline)
			{
				coinReceiptDeadline = 0;
				std::string_view failure;
				const auto terminal = std::move(coinReceiptError);
				HandleRoomLine(board, terminal, now, failure);
			}
			return;
		}
		if (board)
		{
			ApplyGiftDebits(*board);
			ApplyGiftRefunds(*board);
		}
		if (!HasTransport())
		{
			if (onlineCreateStarted && !joinedBefore)
			{
				roomClosed = true;
				room.phase = 'X';
				if (departing.empty())
					RoomError("CREATE_UNCERTAIN");
				return;
			}
			if (now < retryAt)
				return;
			if (!transport && makeTransport)
				transport = makeTransport();
			if (!transport || !transport->Start())
			{
				if (!IsOnlineRoom() && roomMode && joinedBefore && transport && transport->WasConnectionRefused())
				{
					if (++lanConnRefusedStreak >= 3)
					{
						lanConnRefusedStreak = 0;
						departingDeadline = 0;
						coinDrainDeadline = 0;
						roomClosed = true;
						room.phase = 'X';
						if (departing.empty())
							RoomError("CLOSED");
						Disconnect(now);
						return;
					}
				}
				else
					lanConnRefusedStreak = 0;
				Disconnect(now);
				return;
			}
			if (!IsOnlineRoom())
			{
				auto hello = roomMode ? (joinedBefore ? std::format("RESUME {} {} {}\n", RelayRoomHandshakeVersion, expectedRoom, token) : roomHello) :
					std::format("{} 3 {} {}\n", joinedBefore ? "RESUME" : "JOIN", seat, token);
				if (roomMode) hello = RoomHandshake(std::move(hello));
				if (roomMode && !joinedBefore && !departing.empty())
					hello += departing + '\n';
				if (!Queue(hello, now))
					return;
				roomHelloQueued = roomMode;
			}
			lastContact = now;
		}
		if (IsOnlineRoom() && !onlineHelloQueued)
		{
			// A cancelled JOIN may already have allocated a seat even if its reply was lost.
			const bool resumeToLeave = !departing.empty() && roomHelloQueued && !token.empty();
			const auto hello = RoomHandshake(joinedBefore || resumeToLeave
				? std::format("RESUME {} {} {}\n", RelayRoomHandshakeVersion, expectedRoom, token) : roomHello);
			// The worker may already have rejected the connection and buffered the error.
			if (transport->TrySend(hello) == RelayTransport::SendResult::Queued)
				onlineHelloQueued = roomHelloQueued = true;
		}
		const auto silence = roomMode ? RelaySilenceMs : 5000;
		if (!IsOnlineRoom() && now - lastContact >= silence)
		{
			lanConnRefusedStreak = 0;
			Disconnect(now);
			return;
		}
		char buffer[8192];
		const auto count = transport->Poll(buffer);
		if (!HasTransport())
		{
			const auto error = std::string(transport->Error());
			if (!joinedBefore && !error.empty())
			{
				lanConnRefusedStreak = 0;
				roomClosed = true;
				room.phase = 'X';
				RoomError(error);
			}
			else if (!IsOnlineRoom() && roomMode && joinedBefore && transport->WasConnectionRefused())
			{
				if (++lanConnRefusedStreak >= 3)
				{
					lanConnRefusedStreak = 0;
					departingDeadline = 0;
					coinDrainDeadline = 0;
					roomClosed = true;
					room.phase = 'X';
					if (departing.empty())
						RoomError("CLOSED");
					Disconnect(now);
					return;
				}
			}
			else
				lanConnRefusedStreak = 0;
			Disconnect(now);
			return;
		}
		if (count > 0)
			lanConnRefusedStreak = 0;
		if (count && !roomMode)
			lastContact = now;
		incoming.append(buffer, count);
		// Drain the finite terminal queue before parsing, including replies queued
		// ahead of the revocation. Never poll past the final positive read.
		if (count == sizeof(buffer) && transport->IsDraining())
		{
			while (transport->HasBufferedReplies())
			{
				const auto more = transport->Poll(buffer);
				if (!more) break;
				incoming.append(buffer, more);
			}
		}
		const auto lineLimit = [&](std::string_view candidate) -> size_t {
			if (!roomMode) return 256;
			return RelayClient::RoomLineLimit(candidate);
		};
		size_t newline;
		while ((newline = incoming.find('\n')) != std::string::npos)
		{
			const std::string_view lineView(incoming.data(), newline);
			if (newline >= lineLimit(lineView))
			{
				LogRoomParseFailure(lineView, "line_too_long");
				Disconnect(now);
				return;
			}
			const auto line = incoming.substr(0, newline);
			incoming.erase(0, newline + 1);
			std::string_view failure = "invalid_room_line";
			if (line == "JOINED" && !roomMode)
			{
				joined = true;
				joinedBefore = true;
				joinRejected = false;
				nextPoll = 0;
				if (manual && match == 'R' && !Queue("PAUSE 1\n", now))
					return;
				replayAfter = 0;
			}
			else if (roomMode && HandleRoomLine(board, line, now, failure))
			{
				if (!HasTransport() || coinReceiptDeadline)
					return;
				lastContact = now;
			}
			else if (roomMode || !board || !HandleLine(board, line))
			{
				if (roomMode)
					LogRoomParseFailure(line, failure);
				else
					joinRejected = line == "ERR JOIN";
				Disconnect(now);
				return;
			}
			if (!HasTransport())
				return;
		}
		constexpr size_t kMaxSpecialPrefix = std::string_view("ERR EXTENSIONS_MISSING ").size();
		if (incoming.size() >= kMaxSpecialPrefix && incoming.size() > lineLimit(incoming))
		{
			LogRoomParseFailure(incoming, "line_too_long");
			Disconnect(now);
			return;
		}
		if (IsOnlineRoom() && joined && now - lastContact >= silence)
		{
			Disconnect(now);
			return;
		}
		if (room.coopRole != RelayCoop::Role::P2)
		{
			ReplayPending(now);
			if (HasTransport())
				FlushKills(now);
		}
	}

	bool HandleRoomLine(Board* board, const std::string& line, uint64_t now, std::string_view& failure)
	{
		if (!receivedCoins.empty() && !line.starts_with("COOP_COINS_CREDIT "))
		{
			// Only a credit-prefixed admission refusal (or live partner eviction)
			// may use the final receipt channel. Bare errors keep their usual handling.
			const bool terminal = joined ? line == "ERR COOP_HOST_KICKED" :
				line.starts_with("ERR ") && line.size() > 4 &&
				line.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_", 4) == std::string::npos;
			if (!joined && !terminal)
				return false;
			if (!gLawnApp || !gLawnApp->ApplyCoopCoinBatch(expectedRoom, receivedCoins))
			{
				// No receipt and no later high-water mark. RESUME replays the entire debt.
				Disconnect(now);
				return true;
			}
			const auto ack = std::format("COOP_COINS_SAVED {}\n", receivedCoins.back().first);
			receivedCoins.clear();
			if (terminal)
			{
				// Only this final durable receipt may use the half-closed transport.
				if (transport && transport->TrySend(ack) == RelayTransport::SendResult::Queued)
				{
					coinReceiptError = line;
					coinReceiptDeadline = now + 6000;
					return true;
				}
			}
			else if (!Queue(ack, now) && !HasTransport())
				return true;
		}
		if (IsOnlineRoom() && line.starts_with("PVZ "))
			return serverStatus.Read(line, now);
		if (line.starts_with("ERR "))
		{
			std::string code = line == "ERR JOIN" && !joined ? std::string("VERSION") : line.substr(4);
			if (code.starts_with("EXTENSIONS_MISSING "))
			{
				RelayCloudSave::RoomState parsed;
				if (RelayCloudSave::ParseRoomState(std::string_view(code).substr(19), parsed) && !parsed.missingExtensions.empty())
					room.cloudRoomState.missingExtensions = std::move(parsed.missingExtensions);
				code = "EXTENSIONS_MISSING";
			}
			if (coopProbe && (code == "COMMAND" || code == "COOP_DISABLED" || code == "COOP_VERSION"))
			{
				coopProbe = false;
				return true;
			}
			if (watchProbe && (code == "COMMAND" || code == "COOP_ROLE"))
			{
				watchProbe = false;
				return true;
			}
			if (gloveProbe && (code == "COMMAND" || code == "COOP_DISABLED" || code == "COOP_VERSION" ||
				code == "COOP_ROLE" || code == "WATCH_ROLE" || code == "STARTED"))
			{
				gloveProbe = false; // Legacy servers have already acknowledged revision 2.
				return true;
			}
			if (code == "WATCH_ROLE" || code == "COOP_ROLE")
			{
				supportsResults = false;
				supportsDefeatScene = false;
			}
			if (code == "COOP_TICKET")
				return true;
			if (code == "INVALID" && room.phase == 'P')
			{
				const auto iceIt = std::find_if(pending.begin(), pending.end(), [](const auto& entry) {
					return !entry.second.zombie && entry.second.reservedSun == 0 &&
						entry.second.giftPacket < 0 && entry.second.line.find(" ICECAST ") != std::string::npos;
				});
				if (iceIt != pending.end())
					pending.erase(iceIt);
			}
			waitingForSync = false;
			sawRoomInSync = false;
			pendingSyncRev = 0;
			memberUpdates.clear();
			if (IsOnlineRoom() && !joined && joinedBefore)
			{
				if (!IsOnlineResumeTerminalError(code))
				{
					Disconnect(now);
					return true;
				}
				roomErrors.clear();
				departingDeadline = 0;
				coinDrainDeadline = 0;
				lanConnRefusedStreak = 0;
				roomClosed = true;
				room.phase = 'X';
				Disconnect(now);
				RoomError(code);
				return true;
			}
			if (IsOnlineRoom() && (joined || !token.empty()) &&
				(code == "UNAVAILABLE" || code == "BUSY" || code == "TIMEOUT" || (joined && code == "RATE_LIMIT")))
			{
				Disconnect(now);
				return true;
			}
			if (joined && code == "SESSION")
			{
				Disconnect(now);
				return true;
			}
			if (!joined || code == "KICKED" || code == "VOTE_KICKED" || code == "COOP_HOST_KICKED" ||
				code == "CLOSED" || code == "EXTENSIONS" ||
				code == "VERSION" || code == "VERSION_OUTDATED" || code == "SPECTATE_DISABLED")
			{
				roomErrors.clear();
				departingDeadline = 0;
				coinDrainDeadline = 0;
				lanConnRefusedStreak = 0;
				roomClosed = true;
				room.phase = 'X';
				ResetRunPactState(false);
				Disconnect(now);
			}
			RoomError(code);
			return true;
		}
		if (line == "LEFT" || line == "CLOSED")
		{
			roomErrors.clear();
			departingDeadline = 0;
			coinDrainDeadline = 0;
			lanConnRefusedStreak = 0;
			roomClosed = true;
			room.phase = 'X';
			ResetRunPactState(false);
			Disconnect(now);
			return true;
		}
		if (!joined && line.starts_with("GAMECFG "))
		{
			std::istringstream fields(line.substr(8));
			std::string extra;
			return configHash.empty() && (fields >> configHash >> configLength) && !(fields >> extra) &&
				configHash.size() == 64 && configLength >= 2 && configLength <= ActiveGameConfig::MaxBytes;
		}
		if (!joined && line.starts_with("GAMECFG_DATA "))
		{
			const std::string_view hex = std::string_view(line).substr(13);
			if (configHash.empty() || hex.empty() || hex.size() % 2 != 0 ||
				configJson.size() + hex.size() / 2 > configLength)
				return false;
			auto decoded = DecodeRelayText(hex, 480);
			if (!decoded)
				return false;
			configJson += *decoded;
			return true;
		}
		if (joined && gLawnApp && line.starts_with("CHAT_MSG "))
		{
			std::istringstream msg(line);
			std::string op, label, kind, data;
			uint64_t seq, sender;
			if (msg >> op >> seq >> sender >> label >> kind >> data)
			{
				if (seq > maxChatSeqSeen)
					maxChatSeqSeen = seq;
				if (kind == "pact" && data.size() > 2)
				{
					const int pactTier = std::clamp(data[0] - '0', 1, 3);
					const std::string pactId = data.substr(2);
					if (hasRoomSnapshot && (room.phase == 'W' || room.phase == 'X'))
					{
						pactChatIdFloor = std::max(pactChatIdFloor, seq);
					}
					else
					{
						const bool dup = (seq != 0) && std::ranges::any_of(teamPactRecords, [&](const auto& r) {
							return r.chatSeq == seq;
						});
						if (!dup && (seq == 0 || seq > pactChatIdFloor))
							teamPactRecords.push_back({seq, PersonalCorruptionEntry{pactId, pactTier}});
					}
					Chat::Pact(*gLawnApp, sender, DecodeRelayText(label,192).value_or(label), pactId, pactTier);
					return true;
				}
				if (kind == "system")
				{
					Chat::SystemNotice(*gLawnApp, data);
					return true;
				}
			}
		}
		if (joined && Chat::Receive(line)) return true;
		if (line.starts_with("JOINED ") && !joined)
		{
			std::string id = line.substr(7);
			std::string resumeToken;
			if (IsOnlineRoom())
			{
				std::istringstream fields(std::move(id));
				std::string extra;
				if (!(fields >> id >> resumeToken) || (fields >> extra) || !IsRelayToken(resumeToken))
					return false;
			}
			if (!IsRelayToken(id) || (expectedRoom != "-" && expectedRoom != id))
				return false;
			if (configJson.size() != configLength || (!activeConfigHash.empty() && activeConfigHash != configHash) ||
				!ActiveGameConfig::Set(std::move(configJson), configHash))
			{
				RoomError("INVALID_RESPONSE");
				roomClosed = true;
				room.phase = 'X';
				Disconnect(now);
				return true;
			}
			activeConfigHash = std::move(configHash);
			configHash.clear();
			configLength = 0;
			expectedRoom = std::move(id);
			if (IsOnlineRoom())
				token = std::move(resumeToken);
			const bool resuming = joinedBefore;
			if (resuming && !foregroundAt)
				foregroundAt = disconnectedAt;
			disconnectedAt = 0;
			lanConnRefusedStreak = 0;
			reconnectAttempts = 0;
			roomHello.clear();
			joined = joinedBefore = true;
			lastSyncRev = pendingSyncRev = 0;
			nextPoll = 0;
			nextHeartbeat = now + RelayHeartbeatMs;
			if (departing.empty())
			{
				Queue("CHAT SYNC\n", now);
				coopProbe = Queue("COOP_CAP 1 2\n", now);
				watchProbe = Queue("WATCH_CAP\n", now);
			}
			if (room.phase == 'P' && localUsedMowerRows != 0 && !QueueMowerReport())
				return true;
			if (room.phase == 'P' && activeMowerRows && exitedMowerRows != 0 && !QueueMowerExits())
				return true;
			if (!departing.empty())
			{
				if (coinDrainDeadline)
					nextDrainPoll = 0;
				else if (resuming || IsOnlineRoom())
					Queue(departing + '\n', now);
			}
			else
			{
				if (roomAvatar && !IsOnlineRoom() && !Queue(std::format("AVATAR {}\n", *roomAvatar), now))
					return true;
				if (room.phase == 'P' && room.coopRole != RelayCoop::Role::P2 && !room.observerSeat)
				{
					if (!Queue(BattleLine(RoomPauseHeld() ? "PAUSE 1" : "PAUSE 0"), now))
						return true;
					replayAfter = 0;
				}
			}
			return true;
		}
		// A key-bearing JOIN/RESUME may settle without JOINED. Never persist an
		// unscoped receipt (e.g. LAN discovery using the "-" wildcard).
		if (!joined && !(line.starts_with("COOP_COINS_CREDIT ") && expectedRoom != "-" &&
			IsRelayToken(expectedRoom) && (joinedBefore || (!token.empty() &&
			(roomHello.starts_with("JOIN ") || roomHello.starts_with("WATCH "))))))
			return false;
		if (line.starts_with("SYNC_REV "))
		{
			std::istringstream input(line.substr(9));
			uint64_t rev = 0;
			std::string extra;
			if (!(input >> rev) || !rev || (input >> extra))
				return false;
			pendingSyncRev = rev;
			return true;
		}
		if (line.starts_with("SYNC_OK "))
		{
			std::istringstream input(line.substr(8));
			uint64_t rev = 0;
			if (!(input >> rev) || !rev)
				return false;
			waitingForSync = false;
			sawRoomInSync = false;
			pendingSyncRev = 0;
			auto selfHeal = [&]() {
				lastSyncRev = 0;
				nextPoll = 0;
				return true;
			};
			if (!hasRoomSnapshot || lastSyncRev == 0 || rev != lastSyncRev)
				return selfHeal();
			std::string tag;
			while (input >> tag)
			{
				if (tag == "B")
				{
					uint64_t actMs = 0, hijMs = 0;
					if (!(input >> actMs >> hijMs))
						return false;
					if (!room.hasStage || !room.stage.boss.active)
						return selfHeal();
					room.stage.boss.actionRemainingMs = actMs;
					room.stage.boss.hijackRemainingMs = hijMs;
					if (room.stage.boss.action != 1 || room.stage.boss.actionCol != 0 ||
						room.stage.boss.actionSeq != interruptAction || room.stage.boss.actionRemainingMs <= 3500 ||
						(room.stage.boss.phase >= 3 && !BossActionRules::AllowElementInterruptInPhase3()))
						interruptRawMilli = 0;
				}
				else if (tag == "E")
				{
					uint64_t remMs = 0;
					if (!(input >> remMs))
						return false;
					room.endlessRemainingMs = remMs;
				}
				else if (tag == "R")
				{
					std::string csv;
					if (!(input >> csv))
						return false;
					std::vector<uint64_t> values;
					std::istringstream ss(csv);
					for (std::string tok; std::getline(ss, tok, ',');)
					{
						uint64_t remMs = 0;
						const auto [ptr, ec] = std::from_chars(tok.data(), tok.data() + tok.size(), remMs);
						if (ec != std::errc{} || ptr != tok.data() + tok.size())
							return false;
						values.push_back(remMs);
					}
					if (values.size() != room.rushCapsules.size())
						return selfHeal();
					for (size_t i = 0; i < values.size(); ++i)
						room.rushCapsules[i].remainingMs = values[i];
				}
				else if (tag == "S")
				{
					int snowTicks = 0;
					if (!(input >> snowTicks) || snowTicks < 0 || snowTicks > 3000)
						return false;
					if (!room.hasStage)
						return selfHeal();
					room.stage.snowTicks = snowTicks;
				}
				else if (tag == "F")
				{
					uint64_t remMs = 0;
					if (!(input >> remMs) || remMs > RelayFinishMaxMs)
						return false;
					if (room.phase != 'F' || room.finish == FinishKind::None)
						return selfHeal();
					finishDeadline = finishDeadline ? std::min(finishDeadline, now + remMs) : (now + remMs);
				}
				else if (tag == "V")
				{
					int remMs = 0;
					if (!(input >> remMs) || remMs < 0 || remMs > 15000)
						return false;
					room.enemyHexVote.endsAt = now + remMs;
				}
				else if (tag == "K")
				{
					uint64_t remMs = 0;
					if (!(input >> remMs) || remMs > 30000)
						return false;
					if (!kickVote.active)
						return selfHeal();
					kickVote.endsAt = now + remMs;
				}
				else
				{
					return false;
				}
			}
			if (board && room.coopRole != RelayCoop::Role::P2 && !room.observerSeat &&
				ready && !paused && !RoomPauseHeld() && match == 'R' && room.phase == 'P' && DamageReady())
			{
				ApplyRelayedMowers(*board);
			}
			return true;
		}
		if (line == "COOP_COINS_PENDING" || line == "COOP_COINS_DRAINED")
		{
			// Refresh only a live, backpressured departure. Repeated PENDING
			// cannot move the absolute limit or reopen a completed departure.
			if (line == "COOP_COINS_PENDING" && now < coinDrainDeadline &&
				!coinTransfers.empty() && coinTransfers.front().sent)
			{
				coinDrainDeadline = std::min(coinDrainLimit, now + CoinDrainWindowMs);
				departingDeadline = std::max(departingDeadline, coinDrainDeadline + 500);
			}
			if (line == "COOP_COINS_DRAINED" && coinDrainDeadline && coinTransfers.empty())
			{
				coinDrainDeadline = 0;
				Queue(departing + '\n', now);
			}
			return true;
		}
		if (line.starts_with("COOP_COINS_ACCEPTED "))
		{
			std::istringstream fields(line.substr(20));
			uint64_t batch;
			std::string extra;
			if (!(fields >> batch) || !batch || (fields >> extra))
				return false;
			if (!coinTransfers.empty() && coinTransfers.front().sent && coinTransfers.front().batch == batch)
			{
				coinTransfers.pop_front();
				if (coinDrainDeadline && !coinTransfers.empty())
					nextDrainPoll = 0;
			}
			return true;
		}
		if (line.starts_with("COOP_COINS_CREDIT "))
		{
			std::istringstream fields(line.substr(18));
			uint64_t batch;
			int amount;
			std::string extra;
			if (!(fields >> batch >> amount) || !batch || amount <= 0 || amount > PlayerInfo::MaxCoins || (fields >> extra))
				return false;
			if (!receivedCoins.empty() && batch == receivedCoins.back().first)
				return amount == receivedCoins.back().second;
			if (receivedCoins.size() >= 2 || (!receivedCoins.empty() && batch < receivedCoins.back().first))
				return false;
			receivedCoins.emplace_back(batch, amount);
			return true;
		}
		if (line == "WATCH_CAPABLE")
		{
			watchProbe = false;
			return true;
		}
		if (line.starts_with("WATCH_SELF "))
		{
			std::istringstream input(line.substr(11));
			std::string extra;
			return (input >> observerUpdate) && observerUpdate >= 1 && observerUpdate <= 2 && !(input >> extra);
		}
		if (line.starts_with("WATCH_SEAT "))
		{
			std::istringstream input(line.substr(11));
			RoomMember member;
			int online;
			std::string name, extra;
			if (!(input >> member.seat >> member.id >> online >> member.avatar >> name) ||
				member.seat < 1 || member.seat > 2 || online < 0 || online > 1 || member.avatar < 0 || member.avatar > 4)
				return false;
			if (IsOnlineRoom())
			{
				std::string qqTok;
				uint32_t qqRev = 0;
				if (!(input >> qqTok >> qqRev) || (input >> extra))
					return false;
				if (qqTok != "-" && qqRev > 0)
				{
					member.avatarToken = std::move(qqTok);
					member.avatarRev = qqRev;
				}
			}
			else if (input >> extra)
				return false;
			const auto decoded = DecodeRelayText(name, 192);
			if (!decoded)
				return false;
			member.name = *decoded;
			member.online = online != 0;
			observerSeatsUpdate = true;
			observerMembersUpdate[member.seat - 1] = std::move(member);
			return true;
		}
		if (line == "COOP_CAPABLE 1 2")
		{
			coopProbe = false;
			gloveProbe = Queue("COOP_CAP 1 2 1\n", now);
			return true;
		}
		if (line == "COOP_CAPABLE 1 2 1")
		{
			gloveProbe = false;
			gloveHudSupported = true;
			return true;
		}
		if (line.starts_with("COOP_SELF "))
		{
			std::istringstream fields(line.substr(10));
			int role;
			CoopIdentity identity;
			std::string extra;
			if (!(fields >> role >> identity.outgoing >> identity.incoming) || role < 0 || role > 2 || (fields >> extra))
				return false;
			identity.role = static_cast<RelayCoop::Role>(role);
			coopIdentity = identity;
			return true;
		}
		if (line.starts_with("COOP_SEAT "))
		{
			std::istringstream fields(line.substr(10));
			int target, capability, online, takeover, trophy = 0;
			CoopPartner partner;
			std::string name, marker, extra;
			if (!(fields >> target >> capability >> partner.id >> online >> takeover >> partner.avatar >> name >> marker >> trophy) ||
				capability != 1 || online < 0 || online > 1 || takeover < 0 || takeover > 1 ||
				partner.avatar < 0 || partner.avatar > 4 || marker != "TROPHY" || trophy < 0 || trophy > 2)
				return false;
			partner.sunflowerTrophy = static_cast<uint8_t>(trophy);
			if (IsOnlineRoom())
			{
				std::string qqTok;
				uint32_t qqRev = 0;
				if (!(fields >> qqTok >> qqRev) || (fields >> extra))
					return false;
				if (qqTok != "-" && qqRev > 0)
				{
					partner.avatarToken = std::move(qqTok);
					partner.avatarRev = qqRev;
				}
			}
			else if (fields >> extra)
				return false;
			auto member = std::ranges::find(memberUpdates, target, &RoomMember::seat);
			if (member == memberUpdates.end())
				return false;
			member->coopCapable = true;
			if (partner.id)
			{
				const auto decoded = DecodeRelayText(name, 192);
				if (!decoded)
					return false;
				partner.name = *decoded;
				partner.online = online != 0;
				partner.takeover = takeover != 0;
				member->coopPartner = std::move(partner);
			}
			return true;
		}
		if (line.starts_with("COOP_SUN "))
		{
			std::istringstream fields(line.substr(9));
			uint64_t matchId;
			RelayCoop::OpeningSun sun;
			std::string extra;
			if (!(fields >> matchId >> sun.baseSun >> sun.seatBonusSun) || matchId != room.match ||
				sun.baseSun < 0 || sun.baseSun > 1000 || sun.seatBonusSun < 0 || sun.seatBonusSun > 1000 || (fields >> extra))
				return false;
			room.coopOpeningSun = sun;
			return true;
		}
		if (line.starts_with("COOP_TICKET "))
		{
			std::istringstream fields(line.substr(12));
			char channel;
			int target;
			uint64_t matchId;
			std::string credential, extra;
			unsigned short port = 0;
			if (!(fields >> channel >> target >> matchId >> credential) ||
				(channel != 'C' && channel != 'F') || credential.size() != 32)
				return false;
			if (!IsOnlineRoom() && channel == 'F' && (!(fields >> port) || !port))
				return false;
			if (fields >> extra)
				return false;
			if (target == coop.seat && matchId == coop.match && matchId == room.match)
			{
				auto& link = channel == 'C' ? coop.control : coop.frame;
				if (!link.peer)
					link.peer = transport->OpenCoop(channel == 'F', room.id, credential, port);
			}
			return true;
		}
		if (line == "PONG")
			return true;
		if (line.starts_with("RESULTCAP ") || line.starts_with("DMGBASE "))
		{
			std::istringstream input(line.substr(line.find(' ') + 1));
			uint64_t epoch, accepted;
			std::string extra;
			if (!(input >> epoch >> accepted) || (input >> extra) || (!epoch && accepted))
				return false;
			UpdateDamageBase(epoch, accepted);
			return true;
		}
		if (line.starts_with("RESULTS "))
		{
			std::istringstream input(line.substr(8));
			char kind;
			uint64_t remaining;
			std::string extra;
			if (room.phase != 'F' || finishUpdate.kind != FinishKind::None ||
				!(input >> kind >> remaining) || (input >> extra) || remaining > RelayFinishMaxMs)
				return false;
			if (kind == 'S' && room.result == 'V')
				finishUpdate.kind = FinishKind::StageClear;
			else if (kind == 'V' && room.result == 'V')
				finishUpdate.kind = FinishKind::Victory;
			else if (kind == 'P' && room.result == 'D')
				finishUpdate.kind = FinishKind::DefeatPending;
			else if (kind == 'D' && room.result == 'D')
				finishUpdate.kind = FinishKind::Defeat;
			else
				return false;
			finishUpdate.deadline = now + remaining;
			return true;
		}
		if (line.starts_with("DEFEATSCENE "))
		{
			std::istringstream input(line.substr(12));
			DefeatScene scene;
			int kind;
			std::string extra;
			if ((finishUpdate.kind != FinishKind::DefeatPending && finishUpdate.kind != FinishKind::Defeat) ||
				!(input >> scene.seat >> kind >> scene.row) || (input >> extra) ||
				scene.seat < 1 || scene.seat > room.capacity || kind < 0 || kind >= NUM_ZOMBIE_TYPES ||
				scene.row < 0 || scene.row >= MAX_GRID_SIZE_Y)
				return false;
			scene.kind = static_cast<ZombieType>(kind);
			finishUpdate.defeatScene = scene;
			return true;
		}
		if (line.starts_with("RESULTROW "))
		{
			std::istringstream input(line.substr(10));
			ResultRow row;
			std::string name, extra;
			if ((finishUpdate.kind != FinishKind::Victory && finishUpdate.kind != FinishKind::Defeat) ||
				!(input >> row.seat >> name >> row.damage >> row.sun >> row.cards) || (input >> extra) ||
				row.seat < 1 || row.seat > room.capacity ||
				(!finishUpdate.rows.empty() && row.seat <= finishUpdate.rows.back().seat))
				return false;
			const auto text = DecodeRelayText(name, 192);
			if (!text)
				return false;
			row.name = *text;
			finishUpdate.rows.push_back(std::move(row));
			return true;
		}
		const bool anInheritedCredit = line.starts_with("POISON_CREDIT ");
		if (anInheritedCredit || line.starts_with("BURN_CREDIT "))
		{
			std::istringstream input(line.substr(anInheritedCredit ? 14 : 12));
			uint64_t matchId, sequence, child = 0;
			int from, source;
			std::string operatorTag, extra;
			if (!(input >> matchId >> from >> sequence) ||
				(anInheritedCredit && (!(input >> child) || !child)) || !(input >> source) || !matchId || !sequence ||
				from < 1 || from > 4 || !IsChooserSeed(source))
				return false;
			const bool fromPartner = bool(input >> operatorTag);
			if (fromPartner && (operatorTag != "2" || (input >> extra)))
				return false;
			if (!gLawnApp || !gLawnApp->GetPlantStarSave())
				return true;
			if (appliedElementCredits.emplace(matchId, from, sequence, child).second)
			{
				const auto seed = static_cast<SeedType>(source);
				if (fromPartner)
				{
					if (TrackCoopStatsPartner())
					{
						auto& count = coopPendingStats[{seed, PlantStarStat::ZombiesKilled}];
						if (count < INT64_MAX)
							++count;
					}
				}
				else
				{
					gLawnApp->RecordPlantStat(seed, PlantStarStat::ZombiesKilled, 1);
					gLawnApp->SavePlantStars();
				}
			}
			Queue(anInheritedCredit ? std::format("ACKPC {} {} {} {}\n", matchId, from, sequence, child) :
				std::format("ACKBC {} {} {}\n", matchId, from, sequence), now);
			return true;
		}
		if (line.starts_with("SPECTATE "))
		{
			if (!SpectateTransportPhase())
				return true;
			if (line == "SPECTATE - 0 0")
			{
				spectator.token.clear();
				spectator.upload.clear();
				spectator.latest.clear();
				spectator.demand = false;
				ReportSpectatorStats(now, false);
				transport->SetSpectatorPort(0);
				return true;
			}
			std::istringstream input(line.substr(9));
			std::string tokenText, linkLabel, extra;
			int demand = 0;
			unsigned short udpPort = 0;
			if (!(input >> tokenText >> demand >> udpPort) || tokenText.size() != 32 ||
				(demand != 0 && demand != 1) || !udpPort)
				return true;
			if ((input >> linkLabel) && (linkLabel != "lan" || (input >> extra)))
				return true;
			std::string tokenBytes;
			for (size_t i = 0; i < tokenText.size(); i += 2)
			{
				unsigned value = 0;
				const auto end = tokenText.data() + i + 2;
				const auto converted = std::from_chars(end - 2, end, value, 16);
				if (converted.ec != std::errc{} || converted.ptr != end)
					return true;
				tokenBytes.push_back(static_cast<char>(value));
			}
			if (spectator.token != tokenBytes)
			{
				ResetSpectatorFragments();
				if (spectator.pipeline) spectator.pipeline->Idle();
				spectator.nextHeartbeat = 0;
				spectator.upload.clear();
				spectator.latest.clear();
				spectator.sendCredit = spectator.encodedMean = 0;
				spectator.backoff = 1;
				spectator.refillNs = spectator.nextCaptureNs = 0;
				ReportSpectatorStats(now, false);
			}
			spectator.token = std::move(tokenBytes);
			spectator.demand = demand != 0;
			if (transport)
			{
				transport->SetSpectatorToken(spectator.token);
				transport->SetSpectatorPort(udpPort);
			}
			return true;
		}
		if (line.starts_with("MEMBER "))
		{
			std::istringstream input(line.substr(7));
			RoomMember member;
			int online, prepared;
			std::string name;
			if (memberUpdates.size() >= 4 || !(input >> member.seat >> member.id >> online >> prepared >> member.avatar >> name) ||
				member.seat < 1 || member.seat > 4 || !member.id || (online != 0 && online != 1) ||
				(prepared != 0 && prepared != 1) || member.avatar < 0 || member.avatar > 4 ||
				std::any_of(memberUpdates.begin(), memberUpdates.end(), [&](const auto& old) { return old.seat == member.seat; }))
				return false;
			const auto text = DecodeRelayText(name, 192);
			if (!text)
				return false;
			member.name = *text;
			member.online = online != 0;
			member.ready = prepared != 0;
			std::string marker;
			input >> marker;
			if (marker == "LOADOUT")
			{
				int ready;
				std::string pool, picked;
				if (!(input >> member.loadoutSlots >> pool >> picked >> ready) ||
					member.loadoutSlots < 1 || member.loadoutSlots > SEEDBANK_MAX || (ready != 0 && ready != 1))
					return false;
				const auto readSeeds = [](std::string_view value, auto& seeds, size_t limit)
				{
					if (value == "-")
						return true;
					while (!value.empty())
					{
						const auto comma = value.find(',');
						const auto token = value.substr(0, comma);
						int seed;
						const auto end = token.data() + token.size();
						const auto parsed = std::from_chars(token.data(), end, seed);
						if (parsed.ec != std::errc{} || parsed.ptr != end || seed < 0 ||
							(!IsChooserSeed(seed) && seed != SEED_LOADOUT_EMPTY) || seeds.size() >= limit)
							return false;
						seeds.push_back(static_cast<SeedType>(seed));
						if (comma == std::string_view::npos)
							return true;
						value.remove_prefix(comma + 1);
					}
					return false;
				};
				std::vector<SeedType> cards;
				if (!readSeeds(pool, member.loadoutPool, NUM_SEEDS_IN_CHOOSER) ||
					!readSeeds(picked, cards, member.loadoutSlots * 2) || cards.size() % 2 != 0 ||
					std::ranges::find(member.loadoutPool, SEED_LOADOUT_EMPTY) != member.loadoutPool.end())
					return false;
				for (size_t i = 0; i < cards.size(); i += 2)
				{
					const auto seed = cards[i], imitater = cards[i + 1];
					if (!IsChooserSeed(seed) || (seed == SEED_IMITATER ? !IsImitaterTarget(imitater) : imitater != SEED_LOADOUT_EMPTY))
						return false;
					member.loadoutCards.emplace_back(seed, seed == SEED_IMITATER ? imitater : SEED_NONE);
				}
				member.loadoutPreview = std::format("{} {} {}", member.loadoutSlots, pool, picked);
				member.loadoutReady = ready != 0;
				marker.clear();
				input >> marker;
			}
			if (marker == "TROPHY")
			{
				int trophy = 0;
				if (!(input >> trophy) || trophy < 0 || trophy > 2)
					return false;
				member.sunflowerTrophy = static_cast<uint8_t>(trophy);
				marker.clear();
				input >> marker;
			}
			if (marker == "SEAT_MODIFIERS")
			{
				SeatModifiers modifiers;
				std::string extra;
				if (!(input >> modifiers.budgetMult >> modifiers.eliteWeightMult >> modifiers.bonusSun >>
					modifiers.seedCooldownReduction) ||
					!(modifiers.budgetMult >= 0.01 && modifiers.budgetMult <= 100.0) ||
					!(modifiers.eliteWeightMult >= 0.01 && modifiers.eliteWeightMult <= 100.0) ||
					modifiers.bonusSun < 0 || modifiers.bonusSun > 1000 ||
					!(modifiers.seedCooldownReduction >= 0.0 && modifiers.seedCooldownReduction <= 0.99))
					return false;
				if (IsOnlineRoom())
				{
					std::string qqTok;
					uint32_t qqRev = 0;
					if (!(input >> qqTok >> qqRev) || (input >> extra))
						return false;
					if (qqTok != "-" && qqRev > 0)
					{
						member.avatarToken = std::move(qqTok);
						member.avatarRev = qqRev;
					}
				}
				else if (input >> extra)
					return false;
				member.seatModifiers = modifiers;
			}
			memberUpdates.push_back(std::move(member));
			return true;
		}
		if (line == "EXTENSIONS" || line.starts_with("EXTENSIONS "))
		{
			if (!localExtensions) return false;
			std::istringstream fields(line.substr(10));
			ExtensionPlants::Versions required;
			for (std::string token; fields >> token;)
			{
				const size_t i = required.size();
				if (i >= ExtensionPlants::MaxFingerprints) return false;
				uint64_t value = 0;
				const auto end = token.data() + token.size();
				const auto parsed = std::from_chars(token.data(), end, value);
				if (parsed.ec != std::errc{} || parsed.ptr != end) return false;
				const auto local = i < localExtensions->size() ? (*localExtensions)[i] : 0;
				const bool optionalMapSlot = ExtensionPlants::IsMapThemeSlot(i);
				const bool optionalForObserver = optionalMapSlot ||
					i == ExtensionPlants::ExplorerSlot ||
					i == ExtensionPlants::PuppeteerSlot ||
					i == ExtensionPlants::TombRaiserSlot;
				if (!optionalMapSlot && value && value != local && (local || !optionalForObserver))
					return false;
				required.push_back(value);
			}
			pendingExtensions = std::move(required);
			return true;
		}
		if (line.starts_with("ROOM "))
		{
			supportsRawBossInterrupt = false;
			std::istringstream input(line.substr(5));
			RoomInfo update;
			std::optional<unsigned> mowerRows;
			finishUpdate = {};
			int locked;
			std::string name, password;
			if (!(input >> update.phase >> update.match >> update.capacity >> update.difficulty >> update.port >> locked >>
				update.self >> update.host >> update.swapFrom >> update.swapTo >> name >> update.id >> password >> update.result) ||
				std::string_view("WLCRPFX").find(update.phase) == std::string_view::npos ||
				std::string_view("RVDA").find(update.result) == std::string_view::npos || update.id != expectedRoom ||
				update.capacity < 1 || update.capacity > 4 || update.difficulty < 0 || update.difficulty > RelayMaxDifficulty ||
				(IsOnlineRoom() ? update.port != 0 : update.port < 1 || update.port > 65535) ||
				(locked != 0 && locked != 1) ||
				(observerUpdate ? update.self != 0 : update.self < 1 || update.self > update.capacity) ||
				update.host < 1 || update.host > update.capacity ||
				update.swapFrom < 0 || update.swapFrom > update.capacity || update.swapTo < 0 || update.swapTo > update.capacity ||
				std::any_of(memberUpdates.begin(), memberUpdates.end(), [&](const auto& member) { return member.seat > update.capacity; }))
				return false;
			input >> std::ws;
			if (!input.eof())
			{
				if (!(input >> update.usedMowerRows) || update.usedMowerRows > RelayMaxMowerMask)
					return false;
				input >> std::ws;
				if (!input.eof())
				{
					if (!(input >> update.level >> update.experience) || update.level < 1 || update.level > MaxLevel ||
						update.experience < 0 || (update.level == MaxLevel ? update.experience != 0 :
							update.experience >= ExperienceRequiredForLevel(update.difficulty, update.level)))
						return false;
					update.hasProgress = true;
					unsigned cardGiftSeats;
					if (input >> cardGiftSeats && cardGiftSeats < (1U << update.capacity))
					{
						update.cardGiftSeats = cardGiftSeats;
						std::string capability;
						if (input >> capability && capability == "RESULTS")
						{
							supportsResults = true;
							if (input >> capability && capability == "ANIM")
							{
								supportsDefeatScene = true;
								if (input >> capability && capability == "MOWER")
								{
									unsigned rows;
									if (!(input >> rows) || rows > RelayMaxMowerMask)
										return false;
									mowerRows = rows;
									unsigned hexSeats;
									if (input >> capability && capability == "CARDHEX")
									{
										if (!(input >> hexSeats) || hexSeats >= (1U << update.capacity))
											return false;
										update.cardHexSeats = hexSeats;
										supportsRawBossInterrupt = (input >> capability) && capability == "BOSS_RAW";
									}
								}
							}
						}
					}
				}
			}
			const auto nameText = DecodeRelayText(name, 192);
			const auto passwordText = DecodeRelayText(password, 128);
			if (!nameText || !passwordText)
				return false;
			update.locked = locked != 0;
			update.crossNetwork = room.crossNetwork;
			update.allowSpectate = room.allowSpectate;
			update.gameMode = room.gameMode;
			update.plantRerollTiers = room.plantRerollTiers;
			update.serverAddress = room.serverAddress;
			update.name = *nameText;
			update.password = *passwordText;
			update.members.swap(memberUpdates);
			update.observerSeat = std::exchange(observerUpdate, 0);
			if (update.phase != 'W' && update.phase != 'X' && !pendingExtensions) return false;
			if (pendingExtensions)
			{
				for (size_t slot : {ExtensionPlants::ExplorerSlot, ExtensionPlants::PuppeteerSlot, ExtensionPlants::TombRaiserSlot})
				{
					if (slot >= pendingExtensions->size() || !(*pendingExtensions)[slot])
						continue;
					if (!localExtensions || slot >= localExtensions->size() || !(*localExtensions)[slot])
					{
						if (!update.observerSeat)
							return false;
						(*pendingExtensions)[slot] = 0; // Force the observer's native fallback.
					}
				}
			}
			update.observerSeatsAvailable = std::exchange(observerSeatsUpdate, false);
			update.observers = std::exchange(observerMembersUpdate, {});
			if (IsOnlineRoom() && gLawnApp)
			{
				auto findNewToken = [&](uint64_t id) -> const std::string* {
					for (const auto& m : update.members)
					{
						if (m.id == id)
							return &m.avatarToken;
						if (m.coopPartner && m.coopPartner->id == id)
							return &m.coopPartner->avatarToken;
					}
					for (const auto& o : update.observers)
					{
						if (o.id == id)
							return &o.avatarToken;
					}
					return nullptr;
				};
				auto checkEvict = [&](uint64_t id, const std::string& oldTok) {
					if (id == 0 || oldTok.empty())
						return;
					if (const auto* nowTok = findNewToken(id); nowTok && nowTok->empty())
						gLawnApp->AvatarCache().EvictToken(oldTok);
				};
				for (const auto& m : room.members)
				{
					checkEvict(m.id, m.avatarToken);
					if (m.coopPartner)
						checkEvict(m.coopPartner->id, m.coopPartner->avatarToken);
				}
				for (const auto& o : room.observers)
					checkEvict(o.id, o.avatarToken);
				if (update.observerSeat >= 1 && update.observerSeat <= 2)
				{
					const auto& selfObs = update.observers[update.observerSeat - 1];
					if (!selfObs.avatarToken.empty())
						gLawnApp->RecordSelfQqAvatar(selfObs.avatarToken, selfObs.avatarRev);
				}
				else
				{
					for (const auto& m : update.members)
					{
						if (m.seat == update.self)
						{
							if (update.coopRole == RelayCoop::Role::P2 && m.coopPartner && !m.coopPartner->avatarToken.empty())
								gLawnApp->RecordSelfQqAvatar(m.coopPartner->avatarToken, m.coopPartner->avatarRev);
							else if (update.coopRole != RelayCoop::Role::P2 && !m.avatarToken.empty())
								gLawnApp->RecordSelfQqAvatar(m.avatarToken, m.avatarRev);
							break;
						}
					}
				}
			}
			if (coopIdentity)
			{
				update.coopSupported = true;
				update.coopRole = coopIdentity->role;
				update.coopOutgoing = coopIdentity->outgoing;
				update.coopIncoming = coopIdentity->incoming;
				coopIdentity.reset();
			}
			const auto aSelf = std::ranges::find(update.members, update.self, &RoomMember::seat);
			if (aSelf != update.members.end() && aSelf->seatModifiers)
				update.seedCooldownReduction = aSelf->seatModifiers->seedCooldownReduction;
			// Flush before moving the stage, including a reconnect during results.
			// The server cannot accept a previous match after it has advanced.
			if ((room.phase == 'P' || room.phase == 'F') && update.phase == 'F' && update.match == room.match &&
				!FlushPlantStats(board, now))
				return true;
			const bool wasWaiting = hasRoomSnapshot && room.phase == 'W';
			const bool wasTerminalFinish = hasRoomSnapshot && room.phase == 'F' &&
				room.finish != FinishKind::None && room.finish != FinishKind::StageClear;
			if (update.phase == 'W')
			{
				supportsResults = false;
				supportsDefeatScene = false;
			}
			if (update.phase == 'W' || (wasWaiting && update.phase != 'W') ||
				(wasTerminalFinish && update.match != room.match))
			{
				ResetRunPactState(true);
			}
			if (update.match != room.match)
				ClearMatch();
			else
			{
				update.openingSun = room.openingSun;
				update.coopOpeningSun = room.coopOpeningSun;
				update.stageSunBalance = room.stageSunBalance;
				update.hasStageSun = room.hasStageSun;
				update.plantRerollTiers = room.plantRerollTiers;
				update.freeRerollCharges = room.freeRerollCharges;
				update.hasTransitionLedger = room.hasTransitionLedger;
				update.transitionLedger = room.transitionLedger;
				update.enemyHexVote = room.enemyHexVote;
				update.activeEnemyHexes = std::move(room.activeEnemyHexes);
				if (update.phase != 'W')
				{
					// Carry forward finalized per-member augments & corruptions across same-match SYNC updates.
					// Authoritative HELD_AUGMENTS / PERSONAL_CORRUPTIONS lines following ROOM will overwrite these.
					for (auto& nextM : update.members)
					{
						auto prevIt = std::ranges::find_if(room.members, [&](const RoomMember& prevM) {
							return (nextM.id != 0 && prevM.id == nextM.id) ||
								(nextM.id == 0 && prevM.seat == nextM.seat);
						});
						if (prevIt != room.members.end())
						{
							nextM.heldAugments = std::move(prevIt->heldAugments);
							nextM.personalCorruption = prevIt->personalCorruption;
							nextM.openingSunPenalty = prevIt->openingSunPenalty;
							nextM.supplyShortagePenalty = prevIt->supplyShortagePenalty;
							nextM.personalCorruptionEntries = std::move(prevIt->personalCorruptionEntries);
						}
					}
				}
				if (room.hasStage)
				{
					update.hasStage = true;
					update.stage = std::move(room.stage);
				}
				if (update.phase == 'F')
				{
					update.finish = room.finish;
					update.defeatScene = room.defeatScene;
					update.resultRows = std::move(room.resultRows);
				}
			}
			const auto previousTarget = SpectatorMember();
			const bool targetWasOnline = previousTarget != room.members.end() && previousTarget->online;
			seat = update.self;
			tcpPort = update.port;
			if (update.port == pendingPort)
				pendingPort = 0;
			ExtensionPlants::roomVersions = pendingExtensions;
			pendingExtensions.reset();
			if (ScorePrep() && update.phase == 'P' && spectator.pendingTarget)
			{
				RequestSpectatorTarget(0, 0, now);
				if (board)
				{
					board->mSpectatorGiftSlot = -1;
					board->mRelaySupportMember = 0;
					board->ClearPlantInfoHover();
					board->mApp->SyncSpectatorAudio(0, false);
				}
			}
			const bool migratedToObserver = room.coopRole == RelayCoop::Role::P2 && update.observerSeat != 0;
			kickVote = {};
			room = std::move(update);
			if (migratedToObserver)
			{
				RelayQuickSunHud::ClearAll();
				coop.phase.reset();
				coop.hud.reset();
				coop.role = RelayCoop::Role::Solo;
				coop.seat = 0;
				coop.partnerHeldAugments = coop.partnerGloveSlot = coop.partnerSuperGlove = coop.partnerBattleSync = coop.partnerGiftHud = false;
				coop.peerCursor.reset();
				coop.control.peer.reset();
				coop.frame.peer.reset();
				coop.pendingInputs.clear();
				coop.boundState = 0;
				coop.partnerGeneration = 0;
				if (gLawnApp)
				{
					if (auto* profile = gLawnApp->CoopPaymentProfile())
						if (const auto* payment = profile->PendingCoopRefresh(room.id))
							profile->FinishCoopRefresh(room.id, payment->match, payment->sequence, false);
					RelaySpectatorView::SyncCoopLoopingAudio(*gLawnApp, 0);
					gLawnApp->StopSpectatorBattleSamples();
				}
				if (spectator.pendingTarget &&
					std::ranges::none_of(room.members, [t = spectator.pendingTarget](const RoomMember& m) { return m.seat == t; }))
				{
					spectator.pendingTarget = 0;
					spectator.pendingPeerId = 0;
				}
			}
#ifdef PVZ_RELAY_ONLINE
			if (IsOnlineRoom() && departing.empty() &&
				(onlineWatching != (room.observerSeat != 0) || (!hasRoomSnapshot && roomAvatar)))
			{
				onlineWatching = room.observerSeat != 0;
				SendIdentity(roomAvatar.value_or(initialAvatar));
			}
#endif
			if (room.coopRole == RelayCoop::Role::P2 || room.observerSeat)
			{
				sawRoomInSync = true;
				match = room.result;
			}
			activeMowerRows = mowerRows;
			const bool stopSpectateTransport = !SpectateTransportPhase() ||
				(!ObserverSpectatePhase() && room.phase == 'P' && room.result != 'R');
			if (stopSpectateTransport)
			{
				if (!spectator.token.empty() || spectator.pendingTarget)
					ClearSpectator();
			}
			else if ((!TeammatePhase() || room.result != 'R') && !ObserverSpectatePhase() && spectator.pendingTarget)
			{
				RequestSpectatorTarget(0, 0, now);
			}
			else if (ObserverSpectatePhase() && spectator.pendingTarget &&
				((spectator.displayMatch && spectator.displayMatch != room.match) ||
				 (spectator.introMatch && spectator.introMatch != room.match)))
			{
				const std::lock_guard lock(mSpectateMutex);
				spectator.display.reset();
				spectator.introPrev.reset();
				spectator.introCurr.reset();
				spectator.introMatch = spectator.introPeerId = 0;
				spectator.introSeat = 0;
				spectator.displayMatch = 0;
				spectator.lastFrameAt = 0;
				spectator.syncV2Replica.RequestWatchSeat(spectator.pendingTarget, now);
				spectator.nextQuery = 0;
			}
			if (TeammatePhase() || ObserverSpectatePhase())
			{
				const auto newTarget = SpectatorMember();
				if (!targetWasOnline && newTarget != room.members.end() && newTarget->online)
					RequestSpectatorTarget(spectator.pendingTarget, spectator.pendingPeerId, now);
			}
			if (IsOnlineRoom() && !hasRoomSnapshot)
			{
				const auto started = foregroundAt ? foregroundAt : disconnectedAt;
				const auto elapsed = now - (started ? started : createdAt);
				SDL_Log("Relay %s ready in %llu ms via WebSocket.", started ? "resume" : "join",
					static_cast<unsigned long long>(elapsed));
				foregroundAt = 0;
			}
			hasRoomSnapshot = true;
			disconnectedAt = 0;
			if (room.phase == 'W')
			{
				kickVote = {};
				room.plantRerollTiers = {};
				room.hasStageSun = false;
				room.stageSunBalance = 0;
				room.freeRerollCharges = 0;
				room.hasTransitionLedger = false;
				room.transitionLedger = {};
				consumedRestoreRunId.clear();
				consumedRestoreStageIndex = -1;
			}
			if (room.phase == 'X')
			{
				roomClosed = true;
				Disconnect(now);
			}
			return true;
		}
		if (line.starts_with("ALLOW_SPECTATE "))
		{
			const auto flag = line.substr(15);
			if (flag != "0" && flag != "1")
				return false;
			room.allowSpectate = flag == "1";
			return true;
		}
		if (line.starts_with("GAME_MODE "))
		{
			const auto flag = line.substr(10);
			if (flag != "0" && flag != "1")
				return false;
			room.gameMode = flag == "1" ? GameMode::Score : GameMode::Race;
			return true;
		}
		if (line.starts_with("KICK_VOTE "))
		{
			std::istringstream input(line.substr(10));
			KickVote kv{};
			uint64_t remMs = 0;
			if (!(input >> kv.seq >> kv.targetSeat >> kv.targetId >> remMs >> kv.yesCount >> kv.noCount >>
				kv.needed >> kv.total >> kv.myVote) ||
				kv.seq == 0 || kv.targetSeat < 1 || kv.targetSeat > 4 || remMs > 30000 ||
				kv.yesCount < 0 || kv.noCount < 0 || kv.needed < 1 || kv.total < 1 ||
				kv.myVote < -2 || kv.myVote > 1)
				return false;
			kv.active = true;
			kv.endsAt = now + remMs;
			std::string tok;
			while (input >> tok)
			{
				const auto colon = tok.find(':');
				if (colon == std::string::npos || colon == 0 || colon + 1 >= tok.size())
					return false;
				const int voterSeat = std::atoi(tok.substr(0, colon).c_str());
				const std::string choice = tok.substr(colon + 1);
				if (voterSeat < 1 || voterSeat > 4 || (choice != "0" && choice != "1"))
					return false;
				kv.ballots[voterSeat] = (choice == "1");
			}
			kickVote = std::move(kv);
			return true;
		}
		if (line.starts_with("PREP "))
		{
			std::istringstream input(line.substr(5));
			uint64_t matchId = 0;
			int readyCount = 0, totalCount = 0, selfReady = 0, mask = 0;
			if (!(input >> matchId >> readyCount >> totalCount >> selfReady >> mask) || matchId != room.match)
				return false;
			room.prepReadyCount = readyCount;
			room.prepTotalCount = totalCount;
			room.prepSelfReady = selfReady != 0;
			room.prepReadyMask = static_cast<uint8_t>(mask & 0x0F);
			return true;
		}
		if (line.starts_with("ENDLESS "))
		{
			std::istringstream input(line.substr(8));
			uint64_t matchId = 0, seed = 0, remainingMs = 0;
			if (!(input >> matchId >> seed >> remainingMs) || matchId != room.match)
				return false;
			room.endlessSeed = seed;
			room.endlessRemainingMs = remainingMs;
			return true;
		}
		if (line.starts_with("RUSH_STATE "))
		{
			std::istringstream input(line.substr(11));
			uint64_t matchId = 0;
			int64_t totalBp = 100;
			int count = 0;
			if (!(input >> matchId >> totalBp >> count) || matchId != room.match || count < 0 || count > 64)
				return false;
			room.rushTotalMultBp = std::max<int64_t>(100, totalBp);
			room.rushCapsules.clear();
			std::string tok;
			while (input >> tok)
			{
				const auto colon = tok.find(':');
				if (colon == std::string::npos)
					continue;
				int multBp = std::atoi(tok.substr(0, colon).c_str());
				uint64_t remMs = std::strtoull(tok.substr(colon + 1).c_str(), nullptr, 10);
				if (multBp >= 100 && remMs > 0)
					room.rushCapsules.push_back(RoomInfo::RushCapsule{multBp, remMs});
			}
			return true;
		}
		if (line.starts_with("SCORE "))
		{
			std::istringstream input(line.substr(6));
			uint64_t matchId = 0;
			int64_t teamPub = 0, normRank = 0, rawTot = 0;
			if (!(input >> matchId >> teamPub >> normRank >> rawTot) || matchId != room.match)
				return false;
			room.teamPublicScore = teamPub;
			room.normalizedRankScore = normRank;
			room.rawTeamTotalScore = rawTot;
			room.seatScores.fill(0);
			for (size_t i = 0; i < 4; ++i)
			{
				int64_t sc = 0;
				if (!(input >> sc))
					break;
				room.seatScores[i] = sc;
			}
			return true;
		}
		if (line.starts_with("NEXT_STAGE "))
		{
			std::istringstream input(line.substr(11));
			uint64_t matchId = 0;
			int nextMap = -1;
			std::string nextMut;
			if (!(input >> matchId >> nextMap >> nextMut) || matchId != room.match)
				return false;
			room.nextStageMap = nextMap;
			room.nextStageMutatorId = nextMut == "-" ? std::string{} : std::move(nextMut);
			return true;
		}
		if (line.starts_with("SCORE_LEDGER "))
		{
			std::istringstream input(line.substr(13));
			uint64_t matchId = 0;
			ScoreModeRules::TransitionLedger ledger{};
			std::string extra;
			if (!(input >> matchId >> ledger.walletCarryover >> ledger.interestSun >> ledger.plantRefundSun
				>> ledger.transitionSupplySun >> ledger.reserveSun >> ledger.totalNextSun) ||
				(input >> extra) || matchId != room.match)
				return false;
			room.transitionLedger = ledger;
			room.hasTransitionLedger = true;
			return true;
		}
		if (line.starts_with("STAGE_SUN ") || line.starts_with("OPENING_SUN "))
		{
			const bool opening = line.starts_with("OPENING_SUN ");
			std::istringstream input(line.substr(opening ? 12 : 10));
			uint64_t matchId = 0;
			int sun = 0;
			unsigned r0 = 0, r1 = 0, r2 = 0;
			int freeRerolls = 0;
			std::string extra;
			// Every full player snapshot sends GAME_MODE before either budget.
			const int limit = opening && room.gameMode != GameMode::Score ? kMaxRaceOpeningSun : kMaxScoreModeSunBudget;
			if (!(input >> matchId >> sun) || (!opening && !(input >> r0 >> r1 >> r2 >> freeRerolls)) || (input >> extra))
			{
				failure = "invalid_sun_fields";
				return false;
			}
			if (matchId != room.match || sun < 0 || sun > limit || freeRerolls < 0 || freeRerolls > 20)
			{
				failure = matchId != room.match ? "match_mismatch" :
					(sun < 0 || sun > limit ? "sun_out_of_range" : "rerolls_out_of_range");
				return false;
			}
			if (opening)
			{
				room.openingSun = sun;
				return true;
			}
			room.stageSunBalance = sun;
			room.hasStageSun = true;
			room.plantRerollTiers = {r0, r1, r2};
			room.freeRerollCharges = freeRerolls;
			if (room.gameMode == GameMode::Score)
				room.openingSun = sun;
			return true;
		}
		if (line.starts_with("AUGMENT_REROLL_FX "))
		{
			std::istringstream input(line.substr(18));
			int round = 0, slotIdx = -1, purified = 0, promoted = 0;
			std::string extra;
			if (!(input >> round >> slotIdx >> purified >> promoted) || (input >> extra) ||
				round < 1 || round > 16 || slotIdx < 0 || slotIdx >= 3 ||
				(purified != 0 && purified != 1) || (promoted != 0 && promoted != 1))
				return false;
			pendingAugmentRerollFx = AugmentRerollFx{
				++augmentRerollFxSeq, round, slotIdx, purified != 0, promoted != 0};
			return true;
		}
		if (line.starts_with("PERSONAL_CORRUPTIONS "))
		{
			std::istringstream input(line.substr(21));
			uint64_t aMatch = 0, aMemberId = 0;
			int hp = 0, armor = 0, speed = 0, bite = 0, elem = 0, mask = 0, sunPen = 0, supplyShortage = 0;
			int globalDrBp = 0, explosiveResistBp = 0;
			if (!(input >> aMatch >> aMemberId >> hp >> armor >> speed >> bite >> elem >> mask >> sunPen >> supplyShortage >> globalDrBp >> explosiveResistBp) ||
				aMatch != room.match || hp < 0 || armor < 0 || speed < 0 || bite < 0 || elem < 0 ||
				mask < 0 || mask > 0x3F || sunPen < 0 || supplyShortage < 0 ||
				globalDrBp < 0 || globalDrBp > 10000 || explosiveResistBp < 0 || explosiveResistBp > 10000)
				return false;
			auto aMember = std::ranges::find(room.members, aMemberId, &RoomMember::id);
			if (aMember == room.members.end())
				return true;
			aMember->personalCorruption = PersonalCorruption{
				static_cast<uint16_t>(std::min(hp, 2000)),
				static_cast<uint16_t>(std::min(armor, 2000)),
				static_cast<uint16_t>(std::min(speed, 500)),
				static_cast<uint16_t>(std::min(bite, 2000)),
				static_cast<uint16_t>(std::min(elem, 500)),
				static_cast<uint8_t>(mask),
				static_cast<uint16_t>(globalDrBp),
				static_cast<uint16_t>(explosiveResistBp),
			};
			aMember->openingSunPenalty = sunPen;
			aMember->supplyShortagePenalty = supplyShortage;
			aMember->personalCorruptionEntries.clear();
			std::string tok;
			while (input >> tok)
			{
				if (tok.size() >= 3 && tok[1] == ':' && tok[0] >= '1' && tok[0] <= '3')
					aMember->personalCorruptionEntries.push_back(PersonalCorruptionEntry{tok.substr(2), tok[0] - '0'});
			}
			return true;
		}
		if (line.starts_with("ENEMY_HEX_") || line.starts_with("ACTIVE_ENEMY_HEXES "))
		{
			std::istringstream input(line);
			std::string command, id, second, token;
			uint64_t match;
			if (!(input >> command >> match) || match != room.match)
				return false;
			auto& vote = room.enemyHexVote;
			if (command == "ENEMY_HEX_NODE")
			{
				int ready;
				if (!(input >> vote.tier >> ready) || vote.tier < 0 || vote.tier > 3 || ready < 0 || ready > 1)
					return false;
				if (vote.tier == 0)
				{
					vote = {};
					enemyHexVoteSettledAt = 0;
				}
				vote.ready = ready != 0;
				return true;
			}
			if (command == "ENEMY_HEX_VOTE_START")
			{
				int stage, tier, duration, remaining;
				if (!(input >> stage >> tier >> id >> second >> duration >> remaining) ||
					stage != room.stage.index || tier != vote.tier || duration != 15000 || remaining < 0 || remaining > duration)
					return false;
				vote.candidates = {FindEnemyHex(id), FindEnemyHex(second)};
				vote.endsAt = now + remaining;
				if (vote.selected < 0)
					enemyHexVoteSettledAt = 0;
				vote.votes.clear();
				vote.playerVotes = (input >> token) && token == "PLAYERS";
				if (vote.playerVotes)
				{
					while (input >> token)
					{
						const auto colon = token.find(':');
						if (colon == std::string::npos || colon + 2 != token.size() ||
							(token.back() != '0' && token.back() != '1') || vote.votes.size() >= 8)
							return false;
						uint64_t player = 0;
						const auto end = token.data() + colon;
						const auto parsed = std::from_chars(token.data(), end, player);
						if (parsed.ec != std::errc{} || parsed.ptr != end || !player ||
							!vote.votes.emplace(player, vote.candidates[token.back() - '0']).second)
							return false;
					}
				}
				return vote.candidates[0] >= 0 && vote.candidates[1] >= 0 && vote.candidates[0] != vote.candidates[1];
			}
			if (command == "ENEMY_HEX_VOTE_UPDATE")
			{
				if (vote.playerVotes)
					return true;
				vote.votes.clear();
				while (input >> token)
				{
					if (token.size() < 3 || token[0] < '1' || token[0] > '4' || token[1] != ':')
						return false;
					const int choice = FindEnemyHex(std::string_view(token).substr(2));
					if (choice < 0 || std::ranges::find(vote.candidates, choice) == vote.candidates.end())
						return false;
					const int seat = token[0] - '0';
					const auto member = std::ranges::find(room.members, seat, &RoomMember::seat);
					if (member != room.members.end())
					{
						const bool partner = seat == room.self && room.coopRole == RelayCoop::Role::P2 && member->coopPartner;
						vote.votes[partner ? member->coopPartner->id : member->id] = choice;
					}
				}
				return true;
			}
			if (command == "ENEMY_HEX_VOTE_RESULT" || command == "ACTIVE_ENEMY_HEXES")
			{
				if (command == "ENEMY_HEX_VOTE_RESULT")
				{
					if (!(input >> id))
						return false;
					const int prevSelected = vote.selected;
					vote.selected = FindEnemyHex(id);
					if (vote.selected < 0 || std::ranges::find(vote.candidates, vote.selected) == vote.candidates.end())
						return false;
					if (prevSelected < 0 && enemyHexVoteSettledAt == 0)
						enemyHexVoteSettledAt = now;
				}
				room.activeEnemyHexes.clear();
				while (input >> id)
				{
					const int index = FindEnemyHex(id);
					if (index < 0)
						return false;
					room.activeEnemyHexes.push_back(static_cast<EnemyHex>(index));
				}
				return true;
			}
			return false;
		}
		if (line.starts_with("STAGE "))
		{
			std::istringstream input(line.substr(6));
			uint64_t match = 0;
			int stageIndex = 0, totalStages = 0, mapId = 0, rows = 5, isLightning = 0;
			int participants = 1, waveCount = 0, yetiWave = 0, yetiSeat = 0, plantPicks = 4, augmentRounds = 1;
			uint32_t lightningSeq = 0;
			if (!(input >> match >> stageIndex >> totalStages >> mapId >> rows >> isLightning >>
				participants >> waveCount >> yetiWave >> yetiSeat >> lightningSeq >> plantPicks >> augmentRounds) ||
				match != room.match || stageIndex < 1 || totalStages < stageIndex ||
				mapId < 0 || mapId > static_cast<int>(StageMap::Roof) ||
				(rows != 5 && rows != 6) || (isLightning != 0 && isLightning != 1) ||
				participants < 1 || participants > 4 || waveCount < 0 || waveCount > 100 ||
				yetiWave < 0 || yetiWave > waveCount || yetiSeat < 0 || yetiSeat > 4 ||
				plantPicks < 0 || augmentRounds < 0 || augmentRounds > 16)
				return false;
			std::string mutatorId;
			input >> mutatorId;
			float stageProgress = 0.0f;
			std::string extra;
			int minIntervalMs, maxIntervalMs, flashMs, localFlashMs, snowTicks, snowColumns;
			if (!(input >> stageProgress >> minIntervalMs >> maxIntervalMs >> flashMs >> localFlashMs >> snowTicks >> snowColumns) ||
				!(stageProgress >= 0.0f && stageProgress <= 1.0f) ||
				snowTicks < 0 || snowTicks > 3000 || snowColumns < 0 || snowColumns >= (1 << MAX_GRID_SIZE_X) ||
				minIntervalMs < 1000 || maxIntervalMs < minIntervalMs || maxIntervalMs > 120000 ||
				flashMs < 10 || flashMs > 10000 || localFlashMs < 10 || localFlashMs > 10000 ||
				((isLightning != 0) != (mutatorId == "lightning_night")) ||
				(isLightning && mapId == static_cast<int>(StageMap::Fog)) ||
				(mutatorId == "full_pool" && (mapId != static_cast<int>(StageMap::Pool) || rows != 6)))
				return false;
			int mapThemeId = 0;
			int upstream = -1, downstream = -1;
			if (input >> extra)
			{
				if (extra != "SNOWROUTE")
				{
					int parsedTheme = 0;
					const auto* end = extra.data() + extra.size();
					const auto res = std::from_chars(extra.data(), end, parsedTheme);
					if (res.ec != std::errc{} || res.ptr != end || parsedTheme < 0 || parsedTheme > 255)
						return false;
					mapThemeId = static_cast<int>(MapThemeManager::FromUint8(static_cast<uint8_t>(parsedTheme)));
					extra.clear();
					input >> extra;
				}
				if (!extra.empty())
				{
					if (extra != "SNOWROUTE" || mutatorId != "snow_skating" || snowTicks || !lightningSeq ||
						!(input >> upstream >> downstream) || (input >> extra) ||
						upstream < 0 || upstream >= room.self || downstream < 0 || downstream > 4 ||
						(downstream && downstream <= room.self))
						return false;
				}
			}
			if (mutatorId == "column_like_you_see_em" &&
				(mapId != static_cast<int>(StageMap::Roof) || rows != 5))
			{
				SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
					"Relay STAGE column_like_you_see_em reported map=%d rows=%d; normalizing to Roof/5.",
					mapId, rows);
				mapId = static_cast<int>(StageMap::Roof);
				rows = 5;
			}
			if (mutatorId.size() > 128 || mutatorId.find_first_not_of(
				"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-") != std::string::npos)
				return false;
			if (!room.hasStage || room.stage.index != stageIndex)
			{
				puppeteer = {};
				puppeteerLocal = {};
				room.stage.boss = {};
				bossDamage.clear();
				counteredBall = 0;
				interruptRawMilli = 0;
			}
			if (!room.hasStage || room.stage.index != stageIndex || static_cast<int>(room.stage.waves.size()) != waveCount)
				room.stage.waves.assign(static_cast<size_t>(waveCount), {});
			if (lastRunStageIndex > 0 && stageIndex < lastRunStageIndex)
				ResetRunPactState(true);
			lastRunStageIndex = stageIndex;
			room.hasStage = true;
			room.stage.index = stageIndex;
			room.stage.progress = stageProgress;
			room.stage.total = totalStages;
			room.stage.map = static_cast<StageMap>(mapId);
			room.stage.mapTheme = static_cast<uint8_t>(mapThemeId);
			room.stage.rows = rows;
			room.stage.lightning = isLightning != 0;
			room.stage.participants = participants;
			room.stage.waveCount = waveCount;
			room.stage.yetiWave = yetiWave;
			room.stage.yetiSeat = yetiSeat;
			room.stage.lightningSeq = lightningSeq;
			room.stage.lightningMinIntervalMs = minIntervalMs;
			room.stage.lightningMaxIntervalMs = maxIntervalMs;
			room.stage.lightningFlashMs = flashMs;
			room.stage.lightningLocalFlashMs = localFlashMs;
			room.stage.snowTicks = snowTicks;
			room.stage.weather = mutatorId != "snow_skating" && snowColumns <= 5 ? static_cast<uint8_t>(snowColumns) : 0;
			room.stage.snowColumns = mutatorId == "snow_skating" ? snowColumns : 0;
			room.stage.snowUpstream = upstream;
			room.stage.snowDownstream = downstream;
			room.stage.plantPicks = plantPicks;
			room.stage.augmentRounds = augmentRounds;
			room.stage.activeMutatorId = mutatorId.empty() || mutatorId == "-" ? std::nullopt
				: std::optional<std::string>(std::move(mutatorId));
			return true;
		}
		if (line.starts_with("PUPPETEER "))
		{
		    std::istringstream input(line.substr(10));
		    PuppeteerInfo info{};
		    std::string extra;
		    const unsigned maxBossHp = static_cast<unsigned>(ActiveGameConfig::PuppeteerBossHp());
		    const unsigned maxPuppetHp = static_cast<unsigned>(ActiveGameConfig::PuppeteerPuppetHp());
		    if (!(input >> info.match >> info.stage >> info.status >>
		        info.generation >> info.seat >> info.bossHp >> info.puppetHp) ||
		        (input >> extra) || info.match != room.match || !room.hasStage ||
		        room.stage.index <= 0 ||
		        info.stage != static_cast<uint64_t>(room.stage.index - 1) ||
		        info.status > 2 || info.seat > 4 ||
		        info.bossHp > maxBossHp || info.puppetHp > maxPuppetHp)
		        return false;
		    if (info.status != 2 &&
		        (!info.generation || !info.seat || !info.bossHp))
		        return false;
		    if (info.status == 2 &&
		        (info.generation || info.seat || info.bossHp || info.puppetHp))
		        return false;
		    const auto& old = puppeteer;
		    if (old.match == info.match && old.stage == info.stage &&
		        (old.status == 2 ||
		         (info.status != 2 && info.generation < old.generation)))
		        return true;
		    puppeteer = info;
		    return true;
		}
		if (line.starts_with("BOSS "))
		{
			std::istringstream input(line.substr(5));
			uint64_t match = 0;
			int active = 0;
			StageInfo::BossInfo boss{};
			uint64_t ack = 0, killSeq = 0;
			uint32_t applied = 0, killOffset = 0;
			int isFire = 0;
			std::string extra;
			if (!(input >> match >> active >> boss.maxHp >> boss.hp >> boss.phase >>
				boss.action >> boss.actionSeq >> boss.actionRow >> boss.actionCol >>
				isFire >> boss.actionRemainingMs >> boss.hijackMutator >> boss.hijackRemainingMs >>
				boss.bgWaveSeq >> boss.bgSurgeSeq >> ack >> applied >> killSeq >> killOffset >>
				boss.phase1Waves >> boss.phase2Waves >> boss.phase2Surges) ||
				(input >> extra) || match != room.match ||
				(active != 0 && active != 1) || (isFire != 0 && isFire != 1) ||
				boss.maxHp > static_cast<uint64_t>(INT_MAX) || boss.hp > boss.maxHp ||
				boss.phase > 3 || boss.action > 6)
				return false;
			boss.active = active != 0;
			boss.actionIsFire = isFire != 0;
			if (boss.hijackMutator == "-")
				boss.hijackMutator.clear();
			nextBossDmgSequence = std::max(nextBossDmgSequence, ack + 1);
			// Process a receipt only once, including after an interrupted SYNC.
			while (!bossDamage.empty() && bossDamage.front().sequence <= ack)
			{
				const auto& batch = bossDamage.front();
				if (batch.sequence == ack && room.gameMode == GameMode::Score && supportsResults && damage.epoch)
					AccumulateDamage(damage.local, std::min(applied, batch.amount));
				if (board && killSeq == batch.sequence && killOffset && !boss.hp)
				{
					for (const auto& hit : batch.hitEnds)
						if (hit.end >= killOffset)
						{
							LawnApp::CoopOperatorScope owner(*board->mApp, hit.coopOperator);
							if (hit.source != SEED_NONE)
								board->mApp->RecordPlantStat(hit.source, PlantStarStat::ZombiesKilled, 1);
							if (hit.repeater != -1)
								board->RecordRepeaterProjectileKill(hit.repeater);
							break;
						}
				}
				bossDamage.pop_front();
			}
			if (!boss.hp)
				bossDamage.clear();
			if (boss.action != 1 || boss.actionCol != 0 || boss.actionSeq != interruptAction ||
				boss.actionRemainingMs <= 3500 ||
				(boss.phase >= 3 && !BossActionRules::AllowElementInterruptInPhase3()))
				interruptRawMilli = 0;
			room.stage.boss = std::move(boss);
			return true;
		}
		if (line.starts_with("SNOWSTACK ") || line.starts_with("SNOWSENT "))
		{
			std::istringstream input(line);
			std::string command, extra;
			SnowStack stack;
			if (!(input >> command >> stack.event) || !stack.event)
				return false;
			if (command == "SNOWSENT")
			{
				if (!(input >> stack.column) || (input >> extra) || stack.column < 0 || stack.column >= MAX_GRID_SIZE_X)
					return false;
				room.snowSent.emplace_back(stack.event, stack.column);
				return true;
			}
			if (!(input >> stack.source >> stack.column >> stack.payload) || (input >> extra) ||
				stack.source < 1 || stack.source >= room.self || stack.column < 0 ||
				stack.column >= MAX_GRID_SIZE_X || stack.payload.size() > 900)
				return false;
			room.snowStacks.push_back(std::move(stack));
			return true;
		}
		if (line.starts_with("ROOM_STATE "))
		{
			RelayCloudSave::RoomState parsed;
			if (!RelayCloudSave::ParseRoomState(std::string_view(line).substr(11), parsed))
				return false;
			room.cloudRoomState = std::move(parsed);
			return true;
		}
		if (line.starts_with("CLOUD_SAVE_SLOT "))
		{
			std::istringstream input(line.substr(16));
			int slotIdx = 0, retryFlag = 0;
			std::string code, extra;
			if (!(input >> slotIdx >> code >> retryFlag) || (input >> extra) ||
				slotIdx < 1 || slotIdx > 3 || (retryFlag != 0 && retryFlag != 1))
				return false;
			room.cloudSaveSlot = slotIdx;
			room.cloudSaveCode = std::move(code);
			room.cloudRetryAvailable = retryFlag != 0;
			return true;
		}
		if (line.starts_with("CLOUD_RUN "))
		{
			std::istringstream input(line.substr(10));
			std::string runId, extra;
			int stageIdx = -1;
			if (!(input >> runId >> stageIdx) || (input >> extra) || runId.empty() || stageIdx < 0)
				return false;
			room.cloudRunId = std::move(runId);
			room.cloudRunStageIndex = stageIdx;
			return true;
		}
		if (line.starts_with("CLOUD_SAVE_STATUS "))
		{
			std::istringstream input(line.substr(18));
			std::string stateStr, code, detail;
			if (!(input >> stateStr >> code))
				return false;
			input >> detail;
			RelayCloudSave::StatusInfo info;
			info.saveCode = std::move(code);
			info.detail = std::move(detail);
			info.rawLine = line;
			if (stateStr == "saved") info.kind = RelayCloudSave::StatusKind::Saved;
			else if (stateStr == "failed") info.kind = RelayCloudSave::StatusKind::Failed;
			else if (stateStr == "wiped_on_defeat") info.kind = RelayCloudSave::StatusKind::WipedOnDefeat;
			else if (stateStr == "cleared_on_victory") info.kind = RelayCloudSave::StatusKind::ClearedOnVictory;
			else return false;
			room.cloudSaveStatus = info;
			if (line != lastCloudStatusLine)
			{
				lastCloudStatusLine = line;
				pendingCloudToast = info;
			}
			return true;
		}
		if (line.starts_with("RESTORE_BUILD "))
		{
			const auto rest = std::string_view(line).substr(14);
			const auto space = rest.find(' ');
			if (space == std::string_view::npos)
				return false;
			int seatId = 0;
			const auto seatToken = rest.substr(0, space);
			const auto res = std::from_chars(seatToken.data(), seatToken.data() + seatToken.size(), seatId);
			if (res.ec != std::errc{} || res.ptr != seatToken.data() + seatToken.size() || seatId < 1 || seatId > 4)
				return false;
			RelayCloudSave::RestoreBuild parsed;
			parsed.seatId = seatId;
			parsed.runId = room.cloudRunId;
			parsed.stageIndex = room.cloudRunStageIndex;
			if (!RelayCloudSave::ParseRestoreBuild(rest.substr(space + 1), parsed))
				return false;
			if (seatId == room.self &&
				(parsed.runId != consumedRestoreRunId || parsed.stageIndex != consumedRestoreStageIndex))
			{
				room.pendingRestoreBuild = std::move(parsed);
			}
			return true;
		}
		if (line.starts_with("WAVE "))
		{
			std::istringstream input(line.substr(5));
			int waveIndex = 0;
			std::string list;
			if (!(input >> waveIndex >> list) || !room.hasStage ||
				waveIndex < 1 || waveIndex > room.stage.waveCount)
				return false;
			std::vector<ZombieSpawn> zombies;
			if (list != "-")
			{
				std::istringstream items(list);
				std::string token;
				while (std::getline(items, token, ','))
				{
					ZombieSpawn spawn;
					if (!ReadRelaySpawn(token, spawn))
						return false;
					zombies.push_back(spawn);
				}
			}
			if (static_cast<int>(room.stage.waves.size()) < room.stage.waveCount)
				room.stage.waves.resize(static_cast<size_t>(room.stage.waveCount));
			room.stage.waves[static_cast<size_t>(waveIndex - 1)] = std::move(zombies);
			return true;
		}
		if (line.starts_with("PLANT_PREVIEW "))
		{
			std::istringstream input(line.substr(14));
			uint64_t aMatch, aMemberId;
			int aRound, aTotal;
			if (!(input >> aMatch >> aMemberId >> aRound >> aTotal) || aMatch != room.match ||
				room.phase != 'C' || aRound < 1 || aRound > aTotal || aTotal > 16)
				return false;
			const auto aMember = std::ranges::find(room.members, aMemberId, &RoomMember::id);
			if (aMember == room.members.end() || aMember->plantDraftRound)
				return false;

			int aSeed;
			auto& aCandidates = aMember->plantDraftCandidates;
			while (input >> aSeed)
			{
				if (!IsChooserSeed(aSeed) || aCandidates.size() >= 3 ||
					std::ranges::find(aCandidates, static_cast<SeedType>(aSeed)) != aCandidates.end())
					return false;
				aCandidates.push_back(static_cast<SeedType>(aSeed));
			}
			if (!input.eof() || aCandidates.empty())
				return false;
			aMember->plantDraftRound = aRound;
			aMember->plantDraftTotal = aTotal;
			return true;
		}
		if (line.starts_with("HELD_AUGMENTS "))
		{
			std::istringstream input(line.substr(14));
			uint64_t aMatch, aMemberId;
			if (!(input >> aMatch >> aMemberId) || aMatch != room.match ||
				(room.phase != 'L' && room.phase != 'C' && room.phase != 'R' && room.phase != 'P'))
				return false;
			auto aMember = std::ranges::find(room.members, aMemberId, &RoomMember::id);
			if (aMember == room.members.end())
				return false;
			aMember->heldAugments = {};
			const auto aDefinitions = GetRelayPerkDefinitions();
			std::string aToken;
			while (input >> aToken)
			{
				if (aToken.size() < 5 || aToken.size() > 68 || aToken[3] != ':' || (aToken[2] != '0' && aToken[2] != '1') || aToken[1] != ':' || aToken[0] < '1' || aToken[0] > '3')
					return false;
				const auto anId = std::string_view(aToken).substr(4);
				const auto aPerk = std::ranges::find(aDefinitions, anId, &RelayPerkDefinition::id);
				if (aPerk != aDefinitions.end())
					aMember->heldAugments.AddLevel(*aPerk, static_cast<RelayPerkQuality>(aToken[0] - '0'), aToken[2] == '1');
			}
			return true;
		}
		if (line.starts_with("AUGMENT "))
		{
			std::istringstream input(line.substr(8));
			AugmentDraft draft;
			uint64_t match;
			int round, quality, picked, status;
			if (!(input >> match >> draft.member >> round >> quality >> picked >> draft.revision >> draft.refreshes >> status >> draft.selected) ||
				match != room.match || room.phase != 'C' || round < 1 || round > 16 || quality < 1 || quality > 3 || (picked != 0 && picked != 1) ||
				status < 0 || status > static_cast<int>(AugmentStatus::Empty) ||
				std::none_of(room.members.begin(), room.members.end(), [&](const auto& member) { return member.id == draft.member; }))
				return false;
			draft.round = round;
			for (auto& s : draft.slots)
				s.effectiveTier = quality;
			std::string candidate;
			while (input >> candidate)
			{
				if (candidate == "SLOTS")
				{
					int sourceInt = 0;
					if (!(input >> sourceInt) || sourceInt < 0 || sourceInt > 4)
						return false;
					draft.source = static_cast<AugmentSource>(sourceInt);
					for (int i = 0; i < 3; ++i)
					{
						std::string encoded;
						if (!(input >> encoded))
							return false;
						std::array<std::string_view, 6> parts{};
						size_t start = 0;
						for (int p = 0; p < 5; ++p)
						{
							const size_t colon = encoded.find(':', start);
							if (colon == std::string::npos)
								return false;
							parts[p] = std::string_view(encoded).substr(start, colon - start);
							start = colon + 1;
						}
						parts[5] = std::string_view(encoded).substr(start);
						auto parseInt = [](std::string_view sv, int& out) {
							const auto [ptr, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), out);
							return ec == std::errc{} && ptr == sv.data() + sv.size();
						};
						HexSlotState s{};
						if (!parseInt(parts[0], s.frameState) || !parseInt(parts[1], s.effectiveTier) ||
							!parseInt(parts[2], s.promotionSteps) || !parseInt(parts[3], s.rerollTier) ||
							s.frameState < 0 || s.frameState > 3 || s.effectiveTier < 1 || s.effectiveTier > 3 ||
							s.promotionSteps < 0 || s.promotionSteps > 2 || s.rerollTier < 0 ||
							!parseInt(parts[5], s.nextRerollGuarantee) || s.nextRerollGuarantee < 0 ||
							s.nextRerollGuarantee > 2 || (s.effectiveTier == 3 && s.nextRerollGuarantee != 0) ||
							(s.frameState == 2 && s.nextRerollGuarantee == 2) ||
							(s.frameState == 3 && s.nextRerollGuarantee == 1))
							return false;
						if (parts[4] != "-")
							s.pollutionId = std::string(parts[4]);
						draft.slots[static_cast<size_t>(i)] = std::move(s);
					}
					if (input >> candidate)
						return false;
					break;
				}
				if (candidate.size() >= 3 && candidate[1] == ':')
				{
					if (draft.rewards.size() >= 2 || candidate[0] < '1' || candidate[0] > '3' || candidate.size() > 66)
						return false;
					draft.rewards.emplace_back(static_cast<RelayPerkQuality>(candidate[0] - '0'), candidate.substr(2));
					continue;
				}
				if (!draft.rewards.empty() || draft.candidates.size() >= 3 || candidate.size() > 64 || candidate == "-" ||
					std::find(draft.candidates.begin(), draft.candidates.end(), candidate) != draft.candidates.end())
					return false;
				draft.candidates.push_back(candidate);
			}
			draft.status = static_cast<AugmentStatus>(status);
			if ((draft.status == AugmentStatus::Selected && std::find(draft.candidates.begin(), draft.candidates.end(), draft.selected) == draft.candidates.end()) ||
				(draft.status != AugmentStatus::Selected && draft.selected != "-"))
				return false;
			draft.picked = picked != 0;
			draft.quality = static_cast<RelayPerkQuality>(quality);
			const auto existing = std::find_if(room.augments.begin(), room.augments.end(),
				[&](const auto& old) { return old.member == draft.member && old.round == round; });
			if (existing != room.augments.end())
			{
				if (draft.revision >= existing->revision)
					*existing = std::move(draft);
			}
			else
			{
				room.augments.push_back(std::move(draft));
			}
			return true;
		}
		return HandleLine(board, line);
	}
	void ApplyGiftDebits(Board& board)
	{
		for (const auto id : acceptedGifts)
		{
			const auto request = pending.find(id);
			board.ChangeSunBalance(-request->second.reservedSun, request->second.giftSender);
			debitedGifts.emplace(id, GiftDebit{request->second.reservedSun, request->second.giftSender});
			if (request->second.giftPacket >= 0)
				board.mSeedBank->mSeedPackets[request->second.giftPacket].WasPlanted(false);
			pending.erase(request);
		}
		acceptedGifts.clear();
	}

	void ApplyGiftRefunds(Board& board)
	{
		if (!joined || match != 'R' || (roomMode && !TeammatePhase()))
			return;
		for (auto it = pendingGiftRefunds.begin(); it != pendingGiftRefunds.end();)
		{
			const auto debit = debitedGifts.find(*it);
			if (debit == debitedGifts.end())
			{
				++it;
				continue;
			}
			if (!debit->second.refunded)
			{
				if (debit->second.sender == 1)
					board.ChangeSunBalance(debit->second.cost, 1);
				else
					board.AddSunMoney(debit->second.cost);
				debit->second.refunded = true;
			}
			if (!Queue(BattleLine(std::format("ACKR {}", *it))))
				return;
			it = pendingGiftRefunds.erase(it);
		}
	}

	void ApplyDeliveries(Board& board)
	{
		if (roomMode && (!TeammatePhase() || room.result != 'R' || match != 'R' || board.mLevelComplete))
		{
			deliveries.clear();
			return;
		}
		const auto received = std::exchange(deliveries, {});
		for (const auto& delivery : received)
		{
			const auto [from, id] = delivery.id;
			if (delivery.charmKillXp)
			{
				if (room.hasStage && room.stage.index == delivery.charmKillXp->stageIndex &&
					appliedCharmKillXps.insert(delivery.id).second)
					board.NotifyCharmKillXp(from, delivery.charmKillXp->xpAmount);
				if (!Queue(BattleLine(std::format("ACKCKX {} {}", from, id))))
					return;
			}
			else if (delivery.iceCast)
			{
				if (appliedIceCasts.insert(delivery.id).second)
					board.StartIceShroomCast(*delivery.iceCast);
				if (!Queue(BattleLine(std::format("ACKICE {} {}", from, id))))
					return;
			}
			else if (delivery.sun != 0 || delivery.seed != SEED_NONE)
			{
				if (!spawnedGifts.contains(delivery.id))
				{
					if (delivery.seed != SEED_NONE)
					{
						if (!board.mCoins.HasCapacity())
							continue;
						auto* card = board.AddCoin(190 + from * 100, 100, COIN_USABLE_SEED_PACKET, COIN_MOTION_FROM_SKY);
						if (!card)
							continue;
						card->mUsableSeedType = Weather::Card(static_cast<SeedType>(delivery.seed), board.HasFrozenPool());
						card->mUsableSeedImitater = Weather::Card(static_cast<SeedType>(delivery.imitater), board.HasFrozenPool());
						card->mIsRelayGiftCard = true;
						card->mGiftStarLevel = static_cast<int8_t>(delivery.starLevel);
						card->mGiftSlotDamage = delivery.slotDamage;
						card->mGiftChosen = delivery.chosen;
						card->mGiftImitaterStarLevel = static_cast<int8_t>(delivery.imitaterStarLevel);
					}
					else if (room.gameMode == GameMode::Score && delivery.sun == SunGiftCost)
						board.AddSunMoney(delivery.sun);
					else if (!board.AddSunDrop(360, 60, delivery.sun,
						delivery.sun == ColonySunAmount ? COIN_SMALLSUN : COIN_LARGESUN, COIN_MOTION_FROM_SKY))
						continue;
					spawnedGifts.insert(delivery.id);
				}
				if (!Queue(BattleLine(std::format("ACKS {} {}", from, id))))
					return;
			}
			else
			{
				if (!spawnedZombies.contains(delivery.id))
				{
					const bool walkingBobsled = delivery.kind == ZOMBIE_BOBSLED &&
						(delivery.charm.mindControlled || (delivery.flags & RelayZombieWalkingBobsled));
					const auto kind = delivery.blindBox.isBlindBox ? ZOMBIE_NORMAL : static_cast<ZombieType>(delivery.kind);
					auto* zombie = board.AddZombieInRow(kind, delivery.row,
						Zombie::ZOMBIE_WAVE_RELAY, walkingBobsled);
					if (!zombie)
						continue;
					if (delivery.charm.mindControlled)
					{
						zombie->mMindControlled = true;
						zombie->mCharmOwnerSeat = delivery.charm.charmOwnerSeat;
						zombie->mBodyMaxHealth = delivery.charm.bodyMax;
						zombie->mHypnoHealthPercent = delivery.charm.healthPercent;
						zombie->mHypnoDamagePercent = delivery.charm.damagePercent;
						zombie->mLastPortalX = -1;
						if (kind == ZOMBIE_YETI)
							zombie->mDroppedLoot = true;
						if (delivery.kind == ZOMBIE_JALAPENO_HEAD && delivery.charm.charmOwnerSeat > 0)
							incomingJalapenos.insert_or_assign(board.ZombieGetID(zombie),
								IncomingElement{delivery.id, SEED_HYPNOSHROOM, delivery.charm.charmOwnerSeat});
					}
					else
					{
						board.mIncomingRelayZombies.insert(board.ZombieGetID(zombie));
					}
					zombie->mBodyHealth = delivery.body;
					zombie->mPersonalCorruption = delivery.personalCorruption;
					if ((delivery.flags & RelayZombieNoSunDrop) != 0)
					{
						zombie->mNoSunDrop = true;
						zombie->mRelayedNoSunDrop = true;
					}
					if (!delivery.blindBox.isBlindBox && delivery.armor)
					{
						const auto& armor = *delivery.armor;
						zombie->RestoreArmor(armor.helm, delivery.helmet, armor.extraHelm, armor.extraHelmHp,
							armor.shield, delivery.shield, armor.enraged);
						zombie->mInitialArmorExperience = armor.initialArmorExperience;
						if (board.IsRelayScoreMode())
							zombie->mInitialScoreValueBp = armor.initialScoreBp;
						if (delivery.charm.mindControlled)
						{
							const auto& charm = delivery.charm;
							if (charm.helmMax || charm.extraMax || charm.shieldMax || charm.relayArmor)
							{
								zombie->mHelmType = armor.helm;
								zombie->mHelmHealth = delivery.helmet;
								zombie->mHelmMaxHealth = charm.helmMax;
								zombie->mExtraHelmType = armor.extraHelm;
								zombie->mExtraHelmHealth = armor.extraHelmHp;
								zombie->mEnemyHexExtraMaxOverride = charm.extraMax;
								zombie->mShieldHealth = zombie->mShieldType == SHIELDTYPE_NONE ? 0 : delivery.shield;
								zombie->mShieldMaxHealth = charm.shieldMax;
								zombie->mEnemyHexLethalRelayBuffed = false;
								zombie->RefreshEnemyHexArmorImages();
							}
						}
						else if (armor.enemyHex)
						{
							const auto& hex = *armor.enemyHex;
							zombie->mBodyMaxHealth = std::max(delivery.body, hex.bodyMax);
							zombie->mHelmType = armor.helm;
							zombie->mHelmHealth = delivery.helmet;
							zombie->mHelmMaxHealth = hex.helmMax;
							zombie->mExtraHelmType = armor.extraHelm;
							zombie->mExtraHelmHealth = armor.extraHelmHp;
							zombie->mEnemyHexExtraMaxOverride = hex.extraMax;
							zombie->mShieldHealth = zombie->mShieldType == SHIELDTYPE_NONE ? 0 : delivery.shield;
							zombie->mShieldMaxHealth = hex.shieldMax;
							zombie->mEnemyHexInitialPoints = hex.initialPoints;
							zombie->mEnemyHexInitialMaxHealth = hex.initialMax;
							zombie->mEnemyHexAge = hex.age;
							zombie->mEnemyHexBarrierTriggered = hex.barrierTriggered != 0;
							zombie->mEnemyHexBarrierHealth = hex.barrierHp;
							zombie->mEnemyHexBarrierTicks = hex.barrierTicks;
							zombie->mEnemyHexLethalRelayBuffed = false;
							zombie->mEnemyHexRepairTicks = hex.repairTicks;
							zombie->mSecondhandArmorMask = static_cast<uint8_t>(hex.secondhandArmorMask & 0x7);
							if (delivery.bounceSource == ZombieBounceSource::None)
								zombie->ApplyEnemyHexArrival();
							else
								zombie->RefreshEnemyHexArmorImages();
						}
					}
					else
					{
						constexpr unsigned flags = (1U << DAMAGE_DOESNT_LEAVE_BODY) | (1U << DAMAGE_DOESNT_CAUSE_FLASH) |
							(1U << DAMAGE_EXACT_ARMOR_LOSS);
						if (zombie->mHelmHealth > delivery.helmet)
							zombie->TakeHelmDamage(zombie->mHelmHealth - delivery.helmet, flags);
						if (zombie->mShieldHealth > delivery.shield)
							zombie->TakeShieldDamage(zombie->mShieldHealth - delivery.shield, flags);
					}
					if (delivery.charm.mindControlled)
						zombie->mSecondhandArmorMask = 0x07u;
					const bool hasObject = (delivery.flags & 1U) != 0;
					const bool postVault = (delivery.flags & 2U) != 0;
					const bool balloonDropped = (delivery.flags & 4U) != 0;
					const int subtypeState = (delivery.flags & RelayZombieSubtypeStateMask) >> RelayZombieSubtypeStateShift;
					if (zombie->mZombieType == ZOMBIE_EXPLORER)
					{
						zombie->mExplorer.Decode(subtypeState);
						zombie->RefreshExplorerVisualTracks();
					}
					else if (zombie->mZombieType == ZOMBIE_TOMB_RAISER)
					{
						TombRaiserSideTable::DecodeSubtypeState(*zombie, subtypeState);
						zombie->RefreshTombRaiserVisualTracks();
					}
					else if (zombie->mZombieType == ZOMBIE_POLEVAULTER && (postVault || !hasObject))
					{
						zombie->mHasObject = false;
						zombie->mZombiePhase = ZombiePhase::PHASE_POLEVAULTER_POST_VAULT;
						zombie->mZombieAttackRect = Rect(50, 0, 20, 115);
						zombie->mPoleRunTicks = std::clamp(subtypeState, 0, 6000);
						zombie->StartWalkAnim(0);
					}
					else if (zombie->mZombieType == ZOMBIE_LADDER && zombie->mShieldType == SHIELDTYPE_LADDER)
					{
						zombie->mCarriedLadders = std::clamp(subtypeState, 1, 2);
						zombie->mZombiePhase = PHASE_LADDER_CARRYING;
						zombie->StartWalkAnim(0);
					}
					else if (zombie->mZombieType == ZOMBIE_CATAPULT && subtypeState > 0)
					{
						zombie->mSummonCounter = std::min(subtypeState - 1, zombie->mSummonCounter);
					}
					else if (zombie->mZombieType == ZOMBIE_BALLOON && balloonDropped)
					{
						zombie->mHasObject = false;
						zombie->mZombiePhase = ZombiePhase::PHASE_ZOMBIE_NORMAL;
						zombie->StartWalkAnim(0);
					}
					else if ((delivery.flags & ~(RelayZombieVaseHasteMask | RelayZombieSubtypeStateMask | RelayZombieCoopEffectMask)) != 0 ||
						zombie->mZombieType == ZOMBIE_GARGANTUAR ||
						zombie->mZombieType == ZOMBIE_REDEYE_GARGANTUAR ||
						zombie->mZombieType == ZOMBIE_LADDER ||
						zombie->mZombieType == ZOMBIE_POGO ||
						zombie->mZombieType == ZOMBIE_DOLPHIN_RIDER || zombie->mZombieType == ZOMBIE_YETI)
					{
						if (!hasObject)
							zombie->mHasObject = false;
					}
					if (roomMode && board.HasVaseDropMutator())
						board.SetVaseDropHaste(zombie, (delivery.flags & RelayZombieVaseHasteMask) >> RelayZombieVaseHasteShift);
					zombie->mChilledCounter = delivery.chill;
					if (delivery.blindBox.isBlindBox)
					{
						zombie->ConvertToBlindBoxShell(
							static_cast<ZombieType>(delivery.blindBox.realKind),
							static_cast<HelmType>(delivery.blindBox.realHelm),
							static_cast<HelmType>(delivery.blindBox.realExtraHelm),
							static_cast<ShieldType>(delivery.blindBox.realShield),
							delivery.blindBox.isSunEgg,
							delivery.blindBox.shellHp,
							delivery.blindBox.realBodyMax);
					}
					zombie->RestoreElement(delivery.element);
					zombie->mElementReactions = delivery.reactions;
					// A 2P effect can continue across logical seats without using the
					// receiving seat's 2P profile. Its kill credit returns to its source.
					if (delivery.flags & RelayZombieP2Element)
						zombie->mElement.coopOperator = delivery.element.owner == room.self ? 1 : 2;
					if (delivery.flags & RelayZombieP2Pyro)
						zombie->mElementReactions.mPyroCoopOperator = delivery.reactions.mPyroOwner == room.self ? 1 : 2;
					if (delivery.flags & RelayZombieP2Charm)
						zombie->mHypnoCoopOperator = delivery.charm.charmOwnerSeat == room.self ? 1 : 2;
					zombie->mElementResistance = delivery.resistance;
					if (roomMode && delivery.reactions.IsPyroDotActive() &&
						delivery.reactions.mPyroSource >= 0 && delivery.reactions.mPyroOwner > 0)
						incomingPyro.insert_or_assign(board.ZombieGetID(zombie),
							IncomingElement{delivery.id, static_cast<SeedType>(delivery.reactions.mPyroSource), delivery.reactions.mPyroOwner});
					for (size_t i = 0; i < delivery.elementSlots.size(); ++i)
					{
						const auto& slot = delivery.elementSlots[i];
						if (slot.type != ElementType::None)
							zombie->mElementSlots[i] = {slot.type, slot.gaugeBp / 100.0f,
								zombie->CurrentElementTick() - slot.age};
					}
					const auto& element = delivery.element;
					if (roomMode && element.owner > 0 &&
						(element.IsActive(ElementType::Fire) || element.IsActive(ElementType::Poison)))
						incomingElements.insert_or_assign(board.ZombieGetID(zombie),
							IncomingElement{delivery.id, element.triggerPlant, element.owner});
					if (delivery.charm.mindControlled)
					{
						if (zombie->mZombieType == ZOMBIE_DIGGER)
						{
							AttachmentDetachCrossFadeParticleType(zombie->mAttachmentID, ParticleEffect::PARTICLE_DIGGER_TUNNEL, nullptr);
							zombie->StopZombieSound();
							zombie->mAltitude = 0.0f;
							if (delivery.charm.specialPhase == 1)
							{
								zombie->mZombiePhase = ZombiePhase::PHASE_DIGGER_WALKING;
								zombie->mHasObject = true;
								zombie->StartWalkAnim(0);
							}
							else if (delivery.charm.specialPhase == 2)
							{
								zombie->mZombiePhase = ZombiePhase::PHASE_DIGGER_WALKING_WITHOUT_AXE;
								zombie->mHasObject = false;
								zombie->StartWalkAnim(0);
							}
						}
						const bool fromLeft = delivery.charm.relayDirection == 1;
						zombie->mPosX = fromLeft ? 20.0f : 780.0f;
						zombie->mX = static_cast<int>(zombie->mPosX);
						board.NotifyCharmReinforcement(delivery.row, fromLeft);
					}
					zombie->mHasBeenBounced = delivery.hasBeenBounced;
					zombie->mAllyThrowCount = delivery.allyThrows;
					zombie->mAllyThrowCooldown = delivery.allyThrowCooldown;
					if (delivery.bounceSource != ZombieBounceSource::None)
						zombie->StartBounceArrival(delivery.bounceSource, delivery.bounceColumn,
							(delivery.flags & (RelayZombieDiggerWithoutAxe | RelayZombieJackWithoutBox)) != 0);
					else
					{
						if (zombie->mZombieType == ZOMBIE_JACK_IN_THE_BOX &&
							(delivery.flags & RelayZombieJackWithoutBox) != 0)
						{
							zombie->StopZombieSound();
							zombie->mZombiePhase = PHASE_ZOMBIE_NORMAL;
							zombie->mJackRushing = false;
							zombie->ReanimShowPrefix("Zombie_jackbox_box", RENDER_GROUP_HIDDEN);
							zombie->ReanimShowPrefix("Zombie_jackbox_handle", RENDER_GROUP_HIDDEN);
						}
						zombie->RefreshWaterwayAfterDisplacement();
					}
					zombie->UpdateAnimSpeed();
					spawnedZombies.insert(delivery.id);
				}
				if (!Queue(BattleLine(std::format("ACKZ {} {}", from, id))))
					return;
			}
		}
	}

	bool HandleLine(Board* board, const std::string& line)
	{
		if (line == "OK")
		{
			// The co-op guest's room snapshot ends with OK instead of combat STATE.
			if (roomMode && (room.coopRole == RelayCoop::Role::P2 || room.observerSeat))
			{
				if (sawRoomInSync || pendingSyncRev != 0)
				{
					waitingForSync = false;
					sawRoomInSync = false;
				}
				if (pendingSyncRev)
				{
					lastSyncRev = pendingSyncRev;
					pendingSyncRev = 0;
				}
				if (finishUpdate.kind != FinishKind::None)
					CommitFinish();
			}
			return true;
		}
		if (line == "RETRY")
		{
			clearSent.reset();
			return true;
		}
		const auto throwTail = line.starts_with("ZOMBIE ") ? line.rfind(" THROW ") : std::string::npos;
		std::istringstream input(throwTail == std::string::npos ? line : line.substr(0, throwTail));
		std::string command;
		input >> command;
		if (command == "STATE")
		{
			int connected, frozen;
			char result;
			std::string roster;
			if (!(input >> connected >> frozen >> result >> revision >> roster) ||
				std::string_view(roomMode ? "RVDA" : "RVD").find(result) == std::string_view::npos)
				return false;
			waitingForSync = false;
			sawRoomInSync = false;
			if (roomMode)
			{
				if (pendingSyncRev)
				{
					lastSyncRev = pendingSyncRev;
					pendingSyncRev = 0;
				}
				CommitFinish();
			}
			if (roomMode && room.phase == 'W' && roster == "-")
				return true;
			if (roomMode && room.observerSeat)
			{
				if (roster.empty() || roster.size() > 4 ||
					roster.find_first_not_of("01-") != std::string::npos)
					return false;
				teammates.clear();
				for (int index = 0; index < static_cast<int>(roster.size()); ++index)
					if (roster[index] != '-')
						teammates.push_back({index + 1, roster[index] == '1'});
				ready = connected != 0;
				paused = frozen != 0;
				match = result;
				return true;
			}
			if (roster.size() < 2 || roster.size() > (roomMode ? 4 : 3) || seat < 1 ||
				seat > static_cast<int>(roster.size()) || roster[seat - 1] != '1' ||
				roster.find_first_not_of(roomMode ? "01-" : "01") != std::string::npos)
				return false;
			teammates.clear();
			for (int index = 0; index < static_cast<int>(roster.size()); ++index)
				if (index + 1 != seat && roster[index] != '-')
					teammates.push_back({index + 1, roster[index] == '1'});
			ready = connected != 0;
			paused = frozen != 0;
			match = result;
			if (match != 'R')
			{
				std::erase_if(pending, [](const auto& item) { return item.second.reservedSun != 0 || item.second.giftPacket >= 0; });
				acceptedGifts.clear();
				pendingGiftRefunds.clear();
				debitedGifts.clear();
				spawnedGifts.clear();
			}
			if (board && ScorePrep() && match == 'R' && !paused)
				ApplyDeliveries(*board);
			else if (board && ready && !paused && !RoomPauseHeld() && match == 'R' && (!roomMode || (room.phase == 'P' && DamageReady())))
			{
				ApplyRelayedMowers(*board);
				ApplyDeliveries(*board);
			}
			else
				deliveries.clear();
			return true;
		}
		if (roomMode && command == "KILLRESYNC")
		{
			uint64_t sequence, next;
			std::string extra;
			if (!(input >> sequence >> next) || next == 0 || next >= sequence || (input >> extra))
				return false;
			if (sentKills && !pendingKills.empty() && pendingKills.front().sequence == sequence)
			{
				nextKillSequence = next;
				for (auto& kill : pendingKills)
					kill.sequence = nextKillSequence++;
				sentKills = 0;
			}
			return true;
		}
		if (roomMode && (command == "KILLED" || command == "KILLSKIPPED"))
		{
			uint64_t sequence;
			std::string extra;
			if (!(input >> sequence) || !sequence || (input >> extra))
				return false;
			if (sentKills && !pendingKills.empty() && pendingKills.front().sequence == sequence)
			{
				if (command == "KILLSKIPPED")
					SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Relay kill %llu had invalid experience data.",
						static_cast<unsigned long long>(sequence));
				pendingKills.pop_front();
				--sentKills;
			}
			return true;
		}
		if (roomMode && (command == "BURNKILLED" || command == "POISONKILLED" || command == "PYROKILLED" || command == "ICECASTED"))
		{
			uint64_t requestId;
			if (!(input >> requestId))
				return false;
			pending.erase(requestId);
			return true;
		}
		if (command == "RUSHED")
		{
			uint64_t seq = 0, durMs = 0;
			int bonusSun = 0, multBp = 100;
			std::string csv;
			if (!(input >> seq >> bonusSun >> multBp >> durMs >> csv))
				return false;
			RushAck ack{seq, bonusSun, multBp, durMs, {}};
			if (csv != "-")
			{
				std::istringstream ss(csv);
				std::string item;
				while (std::getline(ss, item, ','))
				{
					if (item.empty())
						continue;
					ZombieSpawn sp{};
					int k = 0, h = 0, e = 0, s = 0;
					const auto c1 = item.find(':');
					if (c1 == std::string::npos)
					{
						k = std::atoi(item.c_str());
					}
					else
					{
						std::sscanf(item.c_str(), "%d:%d:%d:%d", &k, &h, &e, &s);
					}
					if (k >= 0 && k < NUM_ZOMBIE_TYPES)
					{
						sp.kind = static_cast<ZombieType>(k);
						sp.helm = static_cast<HelmType>(h);
						sp.extraHelm = static_cast<HelmType>(e);
						sp.shield = static_cast<ShieldType>(s);
						ack.tempSpawns.push_back(sp);
					}
				}
			}
			pendingRushAcks.push_back(std::move(ack));
			return true;
		}
		if (command == "SCORED_KILL" || command == "SCORED_HOARD")
		{
			uint64_t seq = 0;
			return static_cast<bool>(input >> seq);
		}
		if (command == "BREACHED" || command == "BOUNCE_EXITED" || command == "GIFTED" || command == "REJECT" || command == "CHARMKILLXPED")
		{
			uint64_t id;
			if (!(input >> id))
				return false;
			auto request = pending.find(id);
			if (request != pending.end())
			{
				if (command == "GIFTED" && (request->second.reservedSun != 0 || request->second.giftPacket >= 0))
				{
					if (acceptedGifts.insert(id).second && request->second.IsSunGift())
						nextSunGiftAt = SDL_GetTicks() + 3000;
					if (board)
					{
						ApplyGiftDebits(*board);
						ApplyGiftRefunds(*board);
					}
					return true;
				}
				if (board && command == "BREACHED" && request->second.zombie)
				{
					breachRejectCounts.erase(*request->second.zombie);
					auto* zombie = board->ZombieTryToGet(*request->second.zombie);
					if (zombie && !zombie->mDead)
						zombie->DieNoLoot();
				}
				else if (board && request->second.bounce && request->second.zombie &&
					(command == "BOUNCE_EXITED" || command == "REJECT"))
				{
					auto* zombie = board->ZombieTryToGet(*request->second.zombie);
					breachRejectCounts.erase(*request->second.zombie);
					pending.erase(request);
					if (zombie && !zombie->mDead)
						zombie->FinishBounceAsKill();
					return true;
				}
				else if (command == "REJECT" && request->second.zombie)
				{
					const ZombieID rejectedZombieId = *request->second.zombie;
					SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Relay request %llu rejected.",
						static_cast<unsigned long long>(id));
					if (ready && !paused && !RoomPauseHeld() && match == 'R')
					{
						const int rejects = ++breachRejectCounts[rejectedZombieId];
						constexpr int kBreachRejectCircuitBreaker = 5;
						if (board && rejects >= kBreachRejectCircuitBreaker)
						{
							auto* zombie = board->ZombieTryToGet(rejectedZombieId);
							const bool hasDownstream = roomMode && std::any_of(teammates.begin(), teammates.end(),
								[self = seat](const Teammate& teammate) { return teammate.seat > self; });
							if (zombie && !zombie->mDead && (zombie->mMindControlled || hasDownstream))
							{
								SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
									"Relay breach circuit breaker triggered for zombie %u after %d rejects; removing stuck off-screen entity.",
									static_cast<unsigned>(rejectedZombieId), rejects);
								breachRejectCounts.erase(rejectedZombieId);
								pending.erase(request);
								zombie->DieNoLoot();
								return true;
							}
						}
					}
				}
				else if (board && command == "REJECT" && request->second.giftPacket >= 0 &&
					!acceptedGifts.contains(id))
				{
					board->mSeedBank->mSeedPackets[request->second.giftPacket].Activate();
				}
				if (!acceptedGifts.contains(id))
					pending.erase(request);
			}
			return true;
		}
		if (command == "REFUND")
		{
			uint64_t id;
			int amount;
			if (!(input >> id >> amount))
				return false;
			const auto request = pending.find(id);
			const auto debit = debitedGifts.find(id);
			const int cost = debit != debitedGifts.end() ? debit->second.cost :
				request != pending.end() ? request->second.reservedSun : 0;
			if ((debit == debitedGifts.end() && request == pending.end()) || amount != cost)
				return true;
			pendingGiftRefunds.insert(id);
			if (board)
				ApplyGiftRefunds(*board);
			return true;
		}
		Delivery delivery{};
		if (roomMode && command == "ICEFIELDS")
		{
			IceShroomCast cast{};
			int aftershock, absoluteZero;
			std::string extra;
			if (!(input >> delivery.id.first >> delivery.id.second >> cast.mDamageBonusPercent >> cast.mFlatDamage >> aftershock >> absoluteZero) ||
				(input >> extra) || delivery.id.first < 1 || delivery.id.first > room.capacity || delivery.id.first == room.self ||
				delivery.id.second == 0 || cast.mDamageBonusPercent < 0 || cast.mDamageBonusPercent > 10'000 ||
				(cast.mFlatDamage != 0 && cast.mFlatDamage != 40) || (aftershock != 0 && aftershock != 1) ||
				(absoluteZero != 0 && absoluteZero != 1))
				return false;
			cast.mOwnerPlayerId = delivery.id.first;
			cast.mRelaySequence = delivery.id.second;
			cast.mAftershock = aftershock == 1;
			cast.mAbsoluteZero = absoluteZero == 1;
			delivery.iceCast = cast;
			deliveries.push_back(delivery);
			return true;
		}
		if (roomMode && command == "CHARMKILLXP")
		{
			State::Delivery::CharmKillXpDelivery xp{};
			std::string extra;
			if (!(input >> delivery.id.first >> delivery.id.second >> xp.stageIndex >> xp.xpAmount) ||
				delivery.id.first < 1 || delivery.id.first > room.capacity || delivery.id.first == room.self ||
				delivery.id.second == 0 || xp.stageIndex < 1 || xp.xpAmount == 0)
				return false;
			if (input >> xp.scorePoints)
			{
				if (xp.scorePoints < 0 || (input >> extra))
					return false;
			}
			delivery.charmKillXp = xp;
			deliveries.push_back(delivery);
			return true;
		}
		if (command == "ZOMBIE" &&
			(input >> delivery.id.first >> delivery.id.second >> delivery.kind >> delivery.row >> delivery.body >> delivery.helmet >> delivery.chill) &&
			delivery.row >= 0 && delivery.row < 6 && delivery.body > 0 && delivery.helmet >= 0 && delivery.chill >= 0)
		{
			int retiredGauge = 0, retiredImmunity = 0;
			if (roomMode)
			{
				if (!(input >> retiredGauge >> retiredImmunity >> delivery.shield >> delivery.flags) ||
					retiredGauge != 0 || retiredImmunity != 0 || delivery.shield < 0 ||
					!ReadRelayElement(input, delivery.element) || !ReadRelayElementSlots(input, delivery.elementSlots) ||
					!ReadRelayReactions(input, delivery.reactions) || !ReadRelayElementResistance(input, delivery.resistance) ||
					(delivery.element.gaugeBp > 0 && delivery.element.state == ElementState::Idle &&
						(delivery.elementSlots[0].type != ElementType::None || delivery.elementSlots[1].type != ElementType::None)))
					return false;
			}
			else if (input >> retiredGauge)
			{
				if (!(input >> retiredImmunity) || retiredGauge < 0 || retiredGauge > 10000 || retiredImmunity < 0)
					return false;
				if (input >> delivery.shield)
				{
					if (!(input >> delivery.flags) || delivery.shield < 0)
						return false;
				}
			}
			if (throwTail != std::string::npos)
			{
				std::istringstream fields(line.substr(throwTail + 7));
				int bounced;
				std::string source, extra;
				if (!roomMode || !(fields >> source >> delivery.bounceColumn >> bounced >> delivery.allyThrows >> delivery.allyThrowCooldown) ||
					(fields >> extra) || (bounced != 0 && bounced != 1) || delivery.allyThrows < 0 || delivery.allyThrows > 2 ||
					delivery.allyThrowCooldown < 0 || delivery.allyThrowCooldown > 6000)
					return false;
				delivery.hasBeenBounced = bounced != 0;
				if (source == "umbrella" && delivery.bounceColumn == 5 && bounced)
					delivery.bounceSource = ZombieBounceSource::Umbrella;
				else if (source == "blover" && delivery.bounceColumn == 6 && bounced)
					delivery.bounceSource = ZombieBounceSource::Blover;
				else if (source != "none" || delivery.bounceColumn != 0)
					return false;
			}
			if (!ReadRelayArmor(input, delivery.armor, delivery.personalCorruption, delivery.blindBox, delivery.charm, delivery.kind, delivery.helmet, delivery.shield) ||
				(delivery.kind == ZOMBIE_EXPLORER && (((delivery.flags & RelayZombieSubtypeStateMask) >> RelayZombieSubtypeStateShift) > 7 ||
					delivery.shield || delivery.helmet || delivery.blindBox.isBlindBox)) ||
				(delivery.kind == ZOMBIE_TOMB_RAISER && (((delivery.flags & RelayZombieSubtypeStateMask) >> RelayZombieSubtypeStateShift) > 63 ||
					delivery.shield || delivery.helmet || delivery.blindBox.isBlindBox)) ||
				!IsBreachableRelayZombie(delivery.kind, delivery.charm.mindControlled || delivery.hasBeenBounced) ||
				(delivery.bounceSource != ZombieBounceSource::None && delivery.charm.mindControlled) ||
				(delivery.charm.mindControlled && delivery.charm.bodyMax < delivery.body))
				return false;
			deliveries.push_back(delivery);
			return true;
		}
		if (command == "SUN" && (input >> delivery.id.first >> delivery.id.second >> delivery.sun) &&
			(delivery.sun == SunGiftAmount || (room.gameMode == GameMode::Score && delivery.sun == SunGiftCost) || (roomMode && delivery.sun == ColonySunAmount &&
				delivery.id.first >= 1 && delivery.id.first <= room.capacity)))
		{
			deliveries.push_back(delivery);
			return true;
		}
		if (roomMode && (command == "CARD" || command == "CARDHEX") &&
			(input >> delivery.id.first >> delivery.id.second >> delivery.seed >> delivery.imitater) &&
			delivery.id.first >= 1 && delivery.id.first <= room.capacity &&
			((IsChooserSeed(delivery.seed) && delivery.seed != SEED_IMITATER && delivery.imitater == SEED_NONE) ||
				(delivery.seed == SEED_IMITATER && IsImitaterTarget(delivery.imitater))))
		{
			if (command == "CARDHEX")
			{
				std::string imitaterStars;
				std::string extra;
				if (!(input >> delivery.starLevel >> imitaterStars >> delivery.slotDamage >> delivery.chosen) ||
					delivery.starLevel < 0 || delivery.starLevel > 3 || delivery.slotDamage < 0 || delivery.slotDamage > 1000 ||
					delivery.chosen < 0 || delivery.chosen > 1000 || (input >> extra))
					return false;
				if (delivery.seed == SEED_IMITATER)
				{
					if (imitaterStars.size() != 1 || imitaterStars[0] < '0' || imitaterStars[0] > '3')
						return false;
					delivery.imitaterStarLevel = imitaterStars[0] - '0';
				}
				else if (imitaterStars != "-")
					return false;
				deliveries.push_back(delivery);
				return true;
			}
			input >> std::ws;
			if (!input.eof())
			{
				if (!(input >> delivery.starLevel) || delivery.starLevel < 0 || delivery.starLevel > 3)
					return false;
				input >> std::ws;
				if (!input.eof())
				{
					if (delivery.seed != SEED_IMITATER || !(input >> delivery.imitaterStarLevel) ||
						delivery.imitaterStarLevel < 0 || delivery.imitaterStarLevel > 3)
						return false;
				}
			}
			deliveries.push_back(delivery);
			return true;
		}
		SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Relay rejected a request.");
		return false;
	}
};

RelayClient::RelayClient(std::unique_ptr<State> theState) : mState(std::move(theState)) {}
RelayClient::~RelayClient()
{
	if (!mState->activeConfigHash.empty())
	{
		ExtensionPlants::roomVersions.reset();
		ActiveGameConfig::Reset();
	}
}

void RelayClient::StartHostService()
{
#ifdef _WIN32
	if (gRelayHost && !SDL_WaitProcess(gRelayHost, false, nullptr))
		return;
	StopHostService();
	const char* base = SDL_GetBasePath();
	if (!base)
		return;
	const auto executable = std::string(base) + "pvz-relay-prototype.exe";
	const auto log = Sexy::GetAppDataPath("relay-network.log");
	gRelayHostSecret = NewRelayToken();
	const char* args[] = {executable.c_str(), "--room-service", gRelayHostSecret.c_str(), log.c_str(), nullptr};
	const auto properties = SDL_CreateProperties();
	if (!properties)
		return;
	SDL_SetPointerProperty(properties, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, args);
	SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_APP);
	SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
	SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER, SDL_PROCESS_STDIO_NULL);
	SDL_SetBooleanProperty(properties, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);
	gRelayHost = SDL_CreateProcessWithProperties(properties);
	SDL_DestroyProperties(properties);
#endif
}

void RelayClient::StopHostService()
{
#ifdef _WIN32
	if (gRelayHost)
	{
		if (!SDL_WaitProcess(gRelayHost, false, nullptr))
		{
			if (auto* input = SDL_GetProcessInput(gRelayHost))
				SDL_WriteIO(input, "QUIT\n", 5);
			const auto deadline = SDL_GetTicks() + 500;
			while (SDL_GetTicks() < deadline && !SDL_WaitProcess(gRelayHost, false, nullptr))
				SDL_Delay(5);
			if (!SDL_WaitProcess(gRelayHost, false, nullptr))
			{
				if (SDL_KillProcess(gRelayHost, true))
					SDL_WaitProcess(gRelayHost, true, nullptr);
			}
		}
		SDL_DestroyProcess(gRelayHost);
		gRelayHost = nullptr;
	}
	gRelayHostSecret.clear();
#endif
}

bool RelayClient::RoomServiceAvailable()
{
#ifdef _WIN32
	if (gRelayHost && !SDL_WaitProcess(gRelayHost, false, nullptr))
		return true;
	const char* base = SDL_GetBasePath();
	std::error_code error;
	return base && std::filesystem::is_regular_file(Sexy::PathFromU8(std::string(base) + "pvz-relay-prototype.exe"), error);
#else
	return false;
#endif
}

bool RelayClient::CreateLan(const RoomSettings& settings,
	std::string& roomId, std::string& error)
{
	roomId.clear();
	error = "MISSING";
#ifdef _WIN32
	StartHostService();
	if (!gRelayHost)
		return false;
	const auto command = ActiveGameConfig::LanHostRequest() + std::format("CREATE 4 {}\n", EncodeRoomSettings(settings));
	if (auto response = RelayHostRequest(command, 1200))
	{
		if (response->starts_with("CREATED ") && IsRelayToken(std::string_view(*response).substr(8)))
		{
			roomId = response->substr(8);
			error.clear();
			return true;
		}
		if (response->starts_with("ERR "))
		{
			error = response->substr(4);
			return false;
		}
	}
	StopHostService();
#else
	(void)settings;
#endif
	return false;
}

std::string RelayClient::LocalIdentity()
{
#if defined(_WIN32) || defined(PVZ_RELAY_ONLINE)
	if (Sexy::GetAppDataFolder().empty())
		return {};
	const auto path = Sexy::PathFromU8(Sexy::GetAppDataPath("relay-identity.txt"));
	const auto readIdentity = [&path]() -> std::string {
		std::ifstream file(path);
		std::string identity;
		if (file >> identity && identity.size() == 32 && IsRelayToken(identity))
			return identity;
		return {};
	};
	if (auto identity = readIdentity(); !identity.empty())
		return identity;
	std::error_code error;
	std::filesystem::create_directories(path.parent_path(), error);
	if (error)
		return {};
	const auto identity = NewRelayToken();
	auto temporary = path;
	temporary += "." + identity + ".tmp";
	{
		std::ofstream file(temporary, std::ios::trunc);
		file << identity << '\n';
		file.close();
		if (!file)
		{
			std::filesystem::remove(temporary, error);
			return {};
		}
	}
	std::filesystem::rename(temporary, path, error);
	if (!error)
		return identity;
	std::filesystem::remove(temporary, error);
	return readIdentity();
#else
	return {};
#endif
}

std::vector<RelayClient::RoomListing> RelayClient::DiscoverRooms(bool& publicUnavailable, std::string* publicError,
	bool includeOnline, bool* queryCompleted, bool manualRefresh)
{
	if (queryCompleted)
		*queryCompleted = false;
	std::vector<RoomListing> result;
#ifdef _WIN32
	static RelayDiscovery discovery;
	discovery.Poll(SDL_GetTicks());
	for (const auto& [_, entry] : discovery.rooms)
		result.push_back(entry.room);
#endif
	if (!includeOnline)
	{
		publicUnavailable = false;
		if (publicError)
			publicError->clear();
		return result;
	}
#ifdef PVZ_RELAY_ONLINE
	static std::optional<RelayOnline::Query> query;
	static std::vector<RoomListing> publicRooms;
	static std::string error;
	static uint64_t nextQuery = 0;
	static std::uint64_t selectionVersion = 0;
	const auto server = RelayOnline::Selected();
	if (selectionVersion != RelayOnline::SelectionVersion())
	{
		selectionVersion = RelayOnline::SelectionVersion();
		query.reset();
		publicRooms.clear();
		error.clear();
		nextQuery = 0;
	}
	const auto now = SDL_GetTicks();
	if (server.address.empty())
		error = "NO_SERVER";
	else if (!query && (now >= nextQuery || (manualRefresh && now + 4000 >= nextQuery)))
		query.emplace(server, RelayOnline::Query::Operation::Rooms);
	std::string snapshot;
	if (query && query->Poll(snapshot))
	{
		if (queryCompleted)
			*queryCompleted = true;
		query.reset();
		nextQuery = now + 5000;
		publicRooms.clear();
		if (snapshot.starts_with("OK\n"))
		{
			error.clear();
			std::istringstream lines(snapshot.substr(3));
			for (std::string line; std::getline(lines, line);)
			{
				std::istringstream fields(std::move(line));
				RoomListing room;
				std::string name, host, startedToken, spectateToken, extra;
				int locked = 0;
				if (!(fields >> room.id >> room.capacity >> room.occupied >> room.difficulty >> locked >> name >> host) ||
					!IsRelayToken(room.id) || room.capacity < 1 || room.capacity > 4 ||
					room.occupied < 0 || room.occupied > room.capacity || room.difficulty < 0 || room.difficulty > RelayMaxDifficulty ||
					(locked != 0 && locked != 1))
					continue;
				if (fields >> startedToken)
				{
					if (startedToken != "0" && startedToken != "1")
						continue;
					room.started = startedToken == "1";
					if (fields >> spectateToken)
					{
						if (spectateToken != "0" && spectateToken != "1")
							continue;
						room.allowSpectate = spectateToken == "1";
						std::string modeToken;
						if (fields >> modeToken)
						{
							if (modeToken != "0" && modeToken != "1")
								continue;
							if (fields >> extra)
							{
								if (extra != "RESUMED" || (fields >> extra))
									continue;
								room.resumed = true;
							}
							room.gameMode = modeToken == "1" ? GameMode::Score : GameMode::Race;
						}
					}
				}
				auto decodedName = DecodeRelayText(name, 192);
				auto decodedHost = DecodeRelayText(host, 192);
				if (!decodedName || !decodedHost)
					continue;
				room.name = std::move(*decodedName);
				room.host = std::move(*decodedHost);
				room.address = server.address;
				room.locked = locked != 0;
				room.crossNetwork = true;
				publicRooms.push_back(std::move(room));
			}
		}
		else if (snapshot.starts_with("ERR ") && snapshot.ends_with('\n'))
			error = snapshot.substr(4, snapshot.size() - 5);
		else
			error = "INVALID_RESPONSE";
	}
	publicUnavailable = !error.empty();
	if (publicError)
		*publicError = error;
	result.insert(result.end(), publicRooms.begin(), publicRooms.end());
#else
	publicUnavailable = false;
	if (publicError)
		publicError->clear();
#endif
	return result;
}

std::unique_ptr<RelayClient> RelayClient::CreateOnline(const RoomSettings& settings, std::string_view identity,
	int avatar, std::string_view playerName, const RelayCloudSave::CreateOptions& cloud)
{
#ifdef PVZ_RELAY_ONLINE
	auto server = RelayOnline::Selected();
	if (server.address.empty() || !IsRelayToken(identity) || avatar < 0 || avatar > 4 ||
		playerName.empty() || playerName.size() > 192 || settings.name.size() > 192 || settings.password.size() > 128 ||
		settings.capacity < 1 || settings.capacity > 4 || settings.difficulty < 0 || settings.difficulty > RelayMaxDifficulty)
		return nullptr;
	auto cloudOptions = cloud;
	const auto caps = RelayOnline::CapabilitiesFor(server);
	if ((!cloud.cloudSaveKey.empty() || cloud.cloudSaveSlot || !cloud.resumeCode.empty()) && !caps.cloud)
		return nullptr;
	cloudOptions.allowSpectate = settings.allowSpectate;
	cloudOptions.useQqAvatar = gLawnApp && gLawnApp->ShouldSendQqAvatarForOnline();
	cloudOptions.avatarSaveKey = (cloudOptions.useQqAvatar || caps.leaderboard) ? RelayOnline::CloudSaveKey() : std::string{};
	if (gLawnApp)
	{
		gLawnApp->AvatarCache().SetEnabled(caps.avatar);
		gLawnApp->AvatarCache().SetServer(server.address, server.allowInsecure);
	}
	auto state = State::OpenOnline(std::move(server), "-", std::move(cloudOptions));
	state->initialAvatar = avatar;
	const int trophy = gLawnApp ? static_cast<int>(gLawnApp->LocalSunflowerTrophyTier()) : 0;
	state->roomHello = std::format("CREATE {} {} {} {} {} {} {} {} {} {}\n", settings.capacity, settings.difficulty,
		EncodeRelayText(settings.name), EncodeRelayText(settings.password), identity, avatar,
		EncodeRelayText(playerName), settings.allowSpectate ? 1 : 0, static_cast<int>(settings.gameMode), trophy);
	return std::unique_ptr<RelayClient>(new RelayClient(std::move(state)));
#else
	(void)settings; (void)identity; (void)avatar; (void)playerName; (void)cloud;
	return nullptr;
#endif
}

std::unique_ptr<RelayClient> RelayClient::ConnectRoom(std::string_view address, int port,
	std::string_view roomId, std::string_view identity, int avatar, std::string_view name, std::string_view password,
	bool host, bool crossNetwork, bool watch)
{
#ifdef PVZ_RELAY_ONLINE
	if (!host && crossNetwork)
	{
		auto server = RelayOnline::Selected();
		if (server.address.empty() || server.address != address || !IsRelayToken(roomId) || !IsRelayToken(identity) ||
			avatar < 0 || avatar > 4 || name.empty() || name.size() > 192 || password.size() > 128)
			return nullptr;
		RelayCloudSave::CreateOptions joinOptions;
		const auto caps = RelayOnline::CapabilitiesFor(server);
		joinOptions.useQqAvatar = gLawnApp && gLawnApp->ShouldSendQqAvatarForOnline();
		if (joinOptions.useQqAvatar || (!watch && caps.leaderboard))
			joinOptions.avatarSaveKey = RelayOnline::CloudSaveKey();
		if (gLawnApp)
		{
			gLawnApp->AvatarCache().SetEnabled(caps.avatar);
			gLawnApp->AvatarCache().SetServer(server.address, server.allowInsecure);
		}
		auto state = State::OpenOnline(std::move(server), roomId, std::move(joinOptions));
		state->initialAvatar = avatar;
		state->onlineWatching = watch;
		state->token = NewRelayToken();
		const int trophy = gLawnApp ? static_cast<int>(gLawnApp->LocalSunflowerTrophyTier()) : 0;
		state->roomHello = std::format("{} {} {} {} {} {} {} {} {}\n", watch ? "WATCH" : "JOIN", RelayRoomHandshakeVersion, state->expectedRoom, state->token, identity, avatar,
			EncodeRelayText(name), EncodeRelayText(password), trophy);
		return std::unique_ptr<RelayClient>(new RelayClient(std::move(state)));
	}
#endif
#ifdef _WIN32
	const auto& hostSecret = gRelayHostSecret;
	if (crossNetwork || !IsRelayToken(identity) || (!roomId.empty() && !IsRelayToken(roomId)) ||
		avatar < 0 || avatar > 4 || name.empty() || name.size() > 192 || password.size() > 128 ||
		(host && (hostSecret.empty() || roomId.empty())))
		return nullptr;
	auto state = std::make_unique<State>();
	state->expectedRoom = roomId.empty() ? "-" : std::string(roomId);
	if (!state->OpenAddress(address, port))
		return nullptr;
	if (gLawnApp)
		gLawnApp->AvatarCache().ClearServer();
	state->roomMode = true;
	state->createdAt = SDL_GetTicks();
	state->lastContact = state->createdAt;
	state->token = NewRelayToken();
	const int trophy = gLawnApp ? static_cast<int>(gLawnApp->LocalSunflowerTrophyTier()) : 0;
	state->roomHello = host ? std::format("HOST {} {} {} {} {} {} {} {}\n", RelayRoomHandshakeVersion, state->expectedRoom, hostSecret,
		state->token, identity, avatar, EncodeRelayText(name), trophy) :
		std::format("{} {} {} {} {} {} {} {} {}\n", watch ? "WATCH" : "JOIN", RelayRoomHandshakeVersion, state->expectedRoom, state->token, identity, avatar,
			EncodeRelayText(name), EncodeRelayText(password), trophy);
	return std::unique_ptr<RelayClient>(new RelayClient(std::move(state)));
#else
	(void)address; (void)port; (void)roomId; (void)identity; (void)avatar; (void)name; (void)password; (void)host;
	(void)crossNetwork; (void)watch;
	return nullptr;
#endif
}

std::unique_ptr<RelayClient> RelayClient::Create(std::string_view endpoint, bool testKeys)
{
#ifdef _WIN32
	auto state = std::make_unique<State>();
	const auto firstColon = endpoint.find(':');
	const auto secondColon = endpoint.rfind(':');
	if (firstColon == std::string_view::npos || firstColon == secondColon)
		return nullptr;
	const auto host = std::string(endpoint.substr(0, firstColon));
	const auto portText = endpoint.substr(firstColon + 1, secondColon - firstColon - 1);
	const auto seatText = endpoint.substr(secondColon + 1);
	unsigned short port = 0;
	const auto parsed = std::from_chars(portText.data(), portText.data() + portText.size(), port);
	if (parsed.ec != std::errc{} || parsed.ptr != portText.data() + portText.size() || !port ||
		(seatText != "1" && seatText != "2" && seatText != "3"))
		return nullptr;
	if (!state->OpenAddress(host, port))
		return nullptr;
	state->seat = seatText[0] - '0';
	state->testKeys = testKeys;
	state->token = NewRelayToken();
	return std::unique_ptr<RelayClient>(new RelayClient(std::move(state)));
#else
	(void)endpoint;
	(void)testKeys;
	return nullptr;
#endif
}

RelayClient::Status RelayClient::PollJoin()
{
	mState->PollTransport(nullptr, SDL_GetTicks());
	return GetStatus();
}

RelayClient::Status RelayClient::GetStatus() const
{
	if (mState->match == 'V')
		return Status::Victory;
	if (mState->match == 'D')
		return Status::Defeat;
	if (mState->joinRejected)
		return Status::Rejected;
	if (!mState->joined)
		return Status::Connecting;
	if (mState->roomMode && mState->room.phase == 'P' && mState->paused)
		return Status::Paused;
	if (!mState->ready)
		return Status::WaitingForPlayer;
	return mState->paused || mState->RoomPauseHeld() ? Status::Paused : Status::Playing;
}

void RelayClient::Update(Board& board)
{
	auto& state = *mState;
	const auto now = SDL_GetTicks();
	state.PollTransport(&board, now);
	if (!state.joined || state.replayAfter)
		return;
	if (now >= state.nextPoll && !BlocksBattle() && board.RelayWavesCleared() &&
		state.pending.empty() && state.pendingKills.empty() && state.clearSent != state.revision)
	{
		if (!state.QueueClear(now))
			return;
	}
	if (!state.waitingForSync && now >= state.nextPoll && state.Queue("SYNC\n", now))
	{
		state.waitingForSync = true;
		state.nextPoll = now + 50;
	}
}

void RelayClient::PollRoom(Board* board)
{
	auto& state = *mState;
	if (!state.roomMode || state.roomClosed || state.suspended)
		return;
	const auto now = SDL_GetTicks();
#ifdef _WIN32
	if (state.pendingPort && !state.HasTransport() && now >= state.retryAt)
	{
		if (auto response = RelayHostRequest(std::format("PORT 4 {}\n", state.expectedRoom), 100);
			response && response->starts_with("PORT "))
		{
			unsigned short port = 0;
			const auto end = response->data() + response->size();
			const auto parsed = std::from_chars(response->data() + 5, end, port);
			if (parsed.ec == std::errc{} && parsed.ptr == end && port)
			{
				state.tcpPort = port;
				state.pendingPort = 0;
			}
		}
	}
#endif
	state.PollTransport(board, now);
	if (state.coinReceiptDeadline)
		return;
	const bool partner = state.room.coopRole == RelayCoop::Role::P2;
	if (state.IsOnlineRoom())
	{
		if (!partner || state.spectator.pendingTarget)
			state.PollOnlineSpectator(partner ? nullptr : board, now);
		else
			state.StopOnlineSpectator();
	}
	else if (board || state.room.observerSeat || (partner && (state.spectator.pendingTarget || !state.spectator.token.empty())))
		state.PollSpectator(partner ? nullptr : board, now);
	state.ConsumeSpectator(now);
	if (state.roomClosed || !state.departing.empty() || state.room.phase == 'X' || state.room.phase == 'L')
		state.pendingWaitingSettings.reset();
	if (state.roomClosed)
		return;
	if (state.joined && state.departing.empty() && state.room.phase == 'W' && state.pendingWaitingSettings)
	{
		auto pending = std::move(*state.pendingWaitingSettings);
		state.pendingWaitingSettings.reset();
		if (state.hasRoomSnapshot && state.room.coopRole != RelayCoop::Role::P2 &&
			!state.room.observerSeat && state.room.self != 0 && state.room.self == state.room.host)
			ChangeRoomSettings(pending);
	}
	if (!state.departing.empty() &&
		((state.departingDeadline && now >= state.departingDeadline) ||
		 (!state.joined && (state.joinedBefore || !state.HasTransport()))))
	{
		state.departingDeadline = 0;
		state.coinDrainDeadline = 0;
		state.lanConnRefusedStreak = 0;
		state.roomClosed = true;
		state.room.phase = 'X';
		state.roomErrors.clear();
		state.Disconnect(now);
		return;
	}
	const auto joinTimeout = state.IsOnlineRoom() ? RelayOnlineAdmissionMs : 10000;
	if (!state.hasRoomSnapshot && ((!state.joinedBefore && now - state.createdAt >= joinTimeout) ||
		(state.disconnectedAt && now - state.disconnectedAt >= (state.room.phase == 'W' ? RelayLobbyResumeMs : RelayMatchResumeMs))))
	{
		state.Disconnect(now);
		state.roomClosed = true;
		state.room.phase = 'X';
		state.roomErrors.clear();
		if (state.departing.empty())
		{
			if (state.joinedBefore)
				state.RoomError("DISCONNECTED");
			else if (state.onlineCreateStarted)
				state.RoomError("CREATE_UNCERTAIN");
			else
				state.RoomError("TIMEOUT");
		}
		return;
	}
	state.PumpDeparture(now);
	if (!state.joined || state.replayAfter || !state.departing.empty())
		return;
	if (now >= state.nextHeartbeat && now - state.lastContact >= RelayHeartbeatMs)
	{
		if (!state.Queue("PING\n", now))
			return;
		state.nextHeartbeat = now + RelayHeartbeatMs;
	}
	if (state.room.coopRole == RelayCoop::Role::P2 || state.room.observerSeat)
	{
		if (!state.waitingForSync && now >= state.nextPoll &&
			state.Queue(std::format("SYNC {}\n", state.lastSyncRev), now))
		{
			state.waitingForSync = true;
			state.nextPoll = now + 150;
		}
		return;
	}
	if (state.room.phase == 'P' && state.clearSent == state.revision && now >= state.nextPlantReport &&
		!state.FlushPlantStats(board, now))
		return;
	if (state.waitingForSync || now < state.nextPoll)
		return;
	if (state.hasRoomSnapshot && !state.FlushDamage(now))
		return;
	const auto cardSeats = state.room.cardHexSeats ? state.room.cardHexSeats : state.room.cardGiftSeats;
	if (state.TeammatePhase() && cardSeats && state.room.self > 0 &&
		(*cardSeats & (1U << (state.room.self - 1))) == 0 &&
		!state.Queue(state.BattleLine(state.room.cardHexSeats ? "CARDREADY HEX" : "CARDREADY"), now))
		return;
    const auto& visit = state.puppeteer;
    auto& local = state.puppeteerLocal;
    if (local.match != state.room.match ||
        local.stage != visit.stage || local.generation != visit.generation)
    {
        local = {};
        local.match = state.room.match;
        local.stage = visit.stage;
        local.generation = visit.generation;
    }
    const bool localOwner = board && state.room.hasStage &&
        state.room.stage.index > 0 && visit.match == state.room.match &&
        visit.stage == static_cast<uint64_t>(state.room.stage.index - 1) &&
        visit.generation > 0 && visit.status == 1 &&
        visit.seat == static_cast<unsigned>(state.room.self) &&
        state.room.phase == 'P';
    if (board)
    {
        if (local.board != board)
        {
            local.board = board;
            if (!local.finished && local.spawned && local.bossHp == 0)
            {
                local.puppetHp = 0;
                local.finished = true;
            }
            if (!local.finished)
                local.spawned = false;
        }
        Zombie* boss = nullptr;
        bool confirmedDeath = false;
        for (auto* z : board->mZombies)
        {
            const auto* st = PuppeteerSideTable::TryGet(*z);
            if (!st || !st->network)
                continue;
            if (z->mDead)
            {
                if (localOwner && st->generation == visit.generation &&
                    st->boss == 1 && z->mBodyHealth <= 0)
                    confirmedDeath = true;
                continue;
            }
            if (!localOwner || st->generation != visit.generation)
                z->DieNoLoot();
            else if (st->boss == 1)
                boss = z;
        }
        if (localOwner && !BlocksBattle() && board->mApp->mGameScene == SCENE_PLAYING)
        {
            const unsigned maxBossHp = static_cast<unsigned>(ActiveGameConfig::PuppeteerBossHp());
            const unsigned maxPuppetHp = static_cast<unsigned>(ActiveGameConfig::PuppeteerPuppetHp());
            if (!local.finished &&
                (confirmedDeath || (!boss && local.spawned && local.bossHp == 0)))
            {
                local.bossHp = 0;
                local.puppetHp = 0;
                local.finished = true;
            }
            if (!local.spawned && !local.finished && !boss && now >= local.retryAt)
            {
                int row = -1;
                for (int r = 0; r < MAX_GRID_SIZE_Y; ++r)
                    if (board->IsPuppeteerLanding(7, r))
                    {
                        row = r;
                        break;
                    }
                if (row >= 0)
                {
                    const unsigned spawnBossHp = std::clamp(
                        local.bossHp > 0 ? std::min(local.bossHp, visit.bossHp) : visit.bossHp,
                        1u, maxBossHp);
                    const unsigned spawnPuppetHp = std::clamp(
                        local.bossHp > 0 ? local.puppetHp : visit.puppetHp,
                        0u, maxPuppetHp);
                    boss = board->SpawnPuppeteerBoss(
                        row, 7, visit.generation,
                        static_cast<int>(spawnBossHp),
                        static_cast<int>(spawnPuppetHp));
                    if (boss)
                    {
                        local.failures = 0;
                        local.retryAt = 0;
                        local.Restore(*boss);
                    }
                    else
                    {
                        if (local.failures == 0)
                            local.firstFailure = now;
                        ++local.failures;
                        local.retryAt = now + 250;
                    }
                }
                if (row < 0 || (!boss && (local.failures >= 12 || now - local.firstFailure >= 3000)))
                {
                    // No landing or persistent pool pressure: hand back the last known HP.
                    if (!local.bossHp)
                    {
                        local.bossHp = std::min(visit.bossHp, maxBossHp);
                        local.puppetHp = std::min(visit.puppetHp, maxPuppetHp);
                    }
                    local.finished = true;
                    local.retryAt = 0;
                }
            }
            if (boss && !local.finished)
            {
                CapturePuppeteerProgress(*board, *boss);
            }
            else if (local.spawned && !local.finished)
            {
                // Missing instances are not proof of defeat.
                local.spawned = false;
            }
            if (local.finished && now >= local.retryAt)
            {
                const unsigned reportBossHp = std::clamp(local.bossHp, 0u, maxBossHp);
                const unsigned reportPuppetHp = std::clamp(local.puppetHp, 0u, maxPuppetHp);
                if (!state.Queue(state.BattleLine(std::format(
                    "PUPPETEER_END {} {} {} {}", visit.stage, visit.generation,
                    reportBossHp, reportPuppetHp)), now))
                    return;
                local.retryAt = now + 1000;
            }
        }
    }
	const auto& boss = state.room.stage.boss;
	const bool aBossStage = state.room.hasStage && boss.active;
	if (aBossStage && state.room.phase == 'P' && boss.hp)
	{
		if (state.counteredBall)
		{
			if (!state.Queue(state.BattleLine(std::format("BOSS_INT {} 0", state.counteredBall)), now))
				return;
			state.counteredBall = 0;
		}
		if (state.interruptRawMilli > 0)
		{
			if (boss.action != 1 || boss.actionCol != 0 || boss.actionSeq != state.interruptAction ||
				boss.actionRemainingMs <= 3500 ||
				(boss.phase >= 3 && !BossActionRules::AllowElementInterruptInPhase3()))
			{
				state.interruptRawMilli = 0;
			}
			else
			{
				const bool raw = state.supportsRawBossInterrupt;
				const int total = raw ? state.interruptRawMilli :
					static_cast<int>(state.interruptRawMilli / 1000.0 * BossActionRules::InterruptBuildupMultiplier());
				if (total > 0 && !state.Queue(state.BattleLine(std::format("{} {} {}",
					raw ? "BOSS_RAW" : "BOSS_INT", state.interruptAction, total)), now))
					return;
			}
		}
		if (!state.bossDamage.empty())
		{
			auto& batch = state.bossDamage.front();
			// Freeze the payload before sending. Retry this same sequence until acknowledged.
			batch.sent = true;
			if (!state.Queue(state.BattleLine(std::format("BOSS_DMG {} {} {}", batch.sequence,
				batch.amount, batch.bend)), now))
				return;
		}
	}
	const bool aBossClearReady = !aBossStage || (board && !boss.hp && board->mBossDeathComplete &&
		!board->AreEnemyZombiesOnScreen());
	const bool aSunflowerStage = board && board->HasProtectSunflowerMutator();
	const auto& stage = state.room.stage;
	const bool slidePending = board && stage.activeMutatorId == "snow_skating" && !stage.snowTicks &&
		stage.lightningSeq && (stage.lightningSeq != board->mSnowSequence || !board->mSnowCycleEnded);
	if (board && !slidePending && board->mSnowOutgoing.empty() && !board->mSnowAwaitingColumns && (!aSunflowerStage || state.damage.epoch != 0) &&
		!BlocksBattle() && aBossClearReady &&
        !localOwner &&
        (aBossStage || board->RelayWavesCleared()) &&
		state.pending.empty() && state.pendingKills.empty() && state.clearSent != state.revision)
	{
		if (!state.FlushPlantStats(board, now, true))
			return;
		if (!state.QueueClear(now, aSunflowerStage ? std::optional(board->IsGoldenSunflowerAlive()) : std::nullopt))
			return;
	}
	const auto sync = state.supportsDefeatScene
		? std::format("SYNC RESULTS ANIM {}\n", state.lastSyncRev)
		: (state.supportsResults ? std::format("SYNC RESULTS {}\n", state.lastSyncRev)
								 : std::format("SYNC {}\n", state.lastSyncRev));
	if (!state.Queue(sync, now))
		return;
	state.waitingForSync = true;
	state.nextPoll = now + (state.room.phase == 'P' || state.room.finish == FinishKind::StageClear ||
		state.room.finish == FinishKind::DefeatPending ? 50 : 150);
}

void RelayClient::SuspendRoom()
{
	auto& state = *mState;
	if ((state.IsOnlineRoom() || state.room.coopRole != RelayCoop::Role::Solo) && !state.roomClosed && !state.suspended)
	{
		state.suspended = true;
		state.Disconnect(SDL_GetTicks());
	}
}

void RelayClient::ResumeRoom()
{
	auto& state = *mState;
	if (state.suspended)
	{
		state.suspended = false;
		const auto now = SDL_GetTicks();
		if (state.joinedBefore)
			state.foregroundAt = now;
		else
			state.createdAt = now;
		state.reconnectAttempts = 0;
		state.retryAt = now;
	}
}

bool RelayClient::IsRoom() const { return mState->roomMode; }
bool RelayClient::IsRoomConnected() const { return mState->roomMode && mState->hasRoomSnapshot; }
bool RelayClient::IsRoomClosed() const { return mState->roomMode && mState->roomClosed; }
uint64_t RelayClient::CoinDrainDeadline() const { return mState->coinDrainDeadline; }
const RelayClient::RoomInfo& RelayClient::GetRoom() const { return mState->room; }
const RelayClient::KickVote& RelayClient::GetKickVote() const { return mState->kickVote; }

void RelayClient::UpdateCoop(RelayCoop::Phase phase, Board* theBoard, LawnApp& theApp)
{
	auto& state = *mState;
	if (state.room.coopRole == RelayCoop::Role::P2 && state.spectator.pendingTarget)
	{
		const auto status = GetSpectatorStatus();
		if (status == SpectatorStatus::Left || status == SpectatorStatus::Unavailable ||
			status == SpectatorStatus::Disabled || (status == SpectatorStatus::Reconnecting && state.hasRoomSnapshot))
		{
			state.coop.viewUnavailable = true;
			ExitSpectate(theApp);
		}
	}
	state.PumpCoop(phase, theBoard, theApp);
}

std::optional<RelayCoop::Phase> RelayClient::CoopPhase() const
{
	return mState->coop.phase;
}

bool RelayClient::CoopOpeningStreamReady() const
{
	const auto& coop = mState->coop;
	return coop.boundState && coop.partnerGeneration && coop.frame.peer && coop.frame.peer->Active();
}

RelayCoop::PauseState RelayClient::CoopPause() const
{
	return mState->coop.pause;
}

bool RelayClient::RequestCoopPause(bool paused)
{
	return mState->QueueCoopInput(std::string{1, static_cast<char>(paused)});
}

bool RelayClient::SendCoopInput(std::string_view payload, bool* limited)
{
	if (limited)
		*limited = false;
	return !payload.empty() && payload.size() <= RelayCoop::MaxControlBytes - RelayCoop::HeaderBytes &&
		mState->QueueCoopInput(std::string(payload), limited);
}

std::string RelayClient::CoopClickKey(std::string_view payload)
{
	return State::CoopClickKey(payload);
}

const std::optional<RelayCoop::DualHudState>& RelayClient::CoopHud() const
{
	return mState->coop.hud;
}

void RelayClient::SetCoopCursor(RelayCoop::CursorState cursor)
{
	mState->coop.cursor = cursor;
}

const std::optional<RelayCoop::CursorState>& RelayClient::CoopPeerCursor() const
{
	return mState->coop.peerCursor;
}

std::optional<RelayClient::CoopInputReceipt> RelayClient::TakeCoopInputReceipt()
{
	auto& receipts = mState->coop.inputReceipts;
	if (receipts.empty())
		return std::nullopt;
	const auto receipt = receipts.front();
	receipts.pop_front();
	return receipt;
}

void RelayClient::RecordCoopPartnerPlantStat(SeedType seed, PlantStarStat stat, int64_t amount)
{
	if (!IsChooserSeed(seed) || amount <= 0 || !mState->TrackCoopStatsPartner())
		return;
	auto& total = mState->coopPendingStats[{seed, stat}];
	total += std::min<uint64_t>(amount, INT64_MAX - total);
}

bool RelayClient::RecordCoopPartnerCoins(int amount)
{
	auto& state = *mState;
	if (amount <= 0 || amount > PlayerInfo::MaxCoins || !state.room.match || state.roomClosed ||
		!state.departing.empty() || state.room.coopRole != RelayCoop::Role::P1 ||
		!state.TrackCoopStatsPartner())
		return false;

	// Once sent, a batch must keep the same amount through retries and reconnects.
	if (!state.coinTransfers.empty())
	{
		auto& last = state.coinTransfers.back();
		if (!last.sent && last.amount <= PlayerInfo::MaxCoins - amount)
		{
			last.amount += amount;
			return true;
		}
	}
	state.coinBatch = std::max<uint64_t>(state.coinBatch + 1, (state.room.match << 32) + 1);
	state.coinTransfers.push_back({state.coinBatch, amount});
	return true;
}

bool RelayClient::SendCoopFrame(std::string_view frame)
{
	auto& coop = mState->coop;
	const bool streamingPhase = coop.phase && *coop.phase >= RelayCoop::Phase::Choosing;
	if (coop.role != RelayCoop::Role::P1 || coop.partnerAwayUntil || !streamingPhase ||
		!coop.frame.peer || !coop.frame.peer->Active() || frame.empty() ||
		frame.size() > RelayCoop::MaxFrameBytes - 20 || coop.publishSequence == UINT32_MAX)
		return false;
	std::string data;
	RelayCoop::AppendLE(data, coop.match);
	RelayCoop::AppendLE(data, coop.match);
	RelayCoop::AppendLE(data, ++coop.publishSequence);
	data.append(frame);
	return coop.frame.peer->Send(data);
}

std::string RelayClient::TakeCoopFrame()
{
	return std::exchange(mState->coop.latestFrame, {});
}

RelayClient::CoopStream RelayClient::ActiveCoopStream(uint64_t nowMs, bool render) const
{
	return mState->ActiveCoopStream(nowMs, render);
}

CoopPerfSnapshot RelayClient::CoopPerfStats() const
{
	CoopPerfSnapshot snap;
	const auto& coop = mState->coop;
	snap.captureP95Us = coop.captureSamplesUs.P95();
	snap.compressP95Us = coop.compressSamplesUs.P95();
	snap.drawP95Us = coop.drawSamplesUs.P95();
	snap.encodedMeanBytes = coop.encodedFrameCount > 0
		? static_cast<uint32_t>(coop.encodedBytesSum / coop.encodedFrameCount) : 0;
	snap.encodedPeakBytes = coop.encodedPeakBytes;
	snap.truncatedCritical = coop.truncatedCritical;
	snap.truncatedDecorative = coop.truncatedDecorative;
	snap.hotspotHits = coop.hotspotHits;
	snap.hotspotAttempts = coop.hotspotAttempts;
	if (coop.decoder)
		coop.decoder->FillStats(SDL_GetTicks(), snap);
	return snap;
}

void RelayClient::RecordCoopDrawTimeUs(uint64_t drawUs)
{
	mState->coop.drawSamplesUs.Add(drawUs);
}

void RelayClient::RecordCoopHotspotAttempt(bool hit)
{
	++mState->coop.hotspotAttempts;
	if (hit)
		++mState->coop.hotspotHits;
}

uint64_t RelayClient::CoopNextCmdSequence() const
{
	return mState->coop.nextSequence;
}

uint64_t RelayClient::GetFinishRemainingMs() const
{
	const auto now = SDL_GetTicks();
	return mState->finishDeadline > now ? mState->finishDeadline - now : 0;
}

const RelayClient::ServerStatus& RelayClient::GetServerStatus() const
{
	return mState->serverStatus;
}

std::span<const RelayClient::TeamPactRecord> RelayClient::TeamPactRecords() const
{
	return mState->teamPactRecords;
}

std::string RelayClient::TakeRoomError()
{
	auto& errors = mState->roomErrors;
	if (errors.empty())
		return {};
	auto error = std::move(errors.front());
	errors.pop_front();
	return error;
}

void RelayClient::SendRoomCommand(std::string_view command)
{
	auto& state = *mState;
	if (!state.roomMode || state.roomClosed || command.empty() || command.size() >= 1024 ||
		command.find_first_of("\r\n") != std::string_view::npos)
		return;
	if (state.IsOnlineRoom() && command == "CLOSE")
		command = "LEAVE";
	const bool departing = command == "LEAVE" || command == "CLOSE";
	if (departing)
	{
		if (!state.departing.empty())
			return;
		if (state.room.phase == 'P' && gLawnApp)
			state.FlushPlantStats(gLawnApp->mBoard, SDL_GetTicks());
		state.departing = command;
		state.pendingWaitingSettings.reset();
		state.StopOnlineSpectator();
		state.spectator.display.reset();
		state.spectator.pipeline.reset();
		RelaySpectatorView::ResetSpectatorVisuals();
		if (!state.roomHelloQueued)
		{
			state.departingDeadline = 0;
			state.coinDrainDeadline = 0;
			state.lanConnRefusedStreak = 0;
			state.roomClosed = true;
			state.room.phase = 'X';
			state.roomErrors.clear();
			state.Disconnect(SDL_GetTicks());
			return;
		}
		const auto now = SDL_GetTicks();
		if (!state.joined && (state.joinedBefore || !state.HasTransport()))
		{
			state.departingDeadline = 0;
			state.coinDrainDeadline = 0;
			state.lanConnRefusedStreak = 0;
			state.roomClosed = true;
			state.room.phase = 'X';
			state.roomErrors.clear();
			state.Disconnect(now);
			return;
		}
		if (state.IsOnlineRoom() && !state.joinedBefore)
			state.createdAt = now;
		if (state.joinedBefore && (state.room.coopRole == RelayCoop::Role::P2 ||
			(state.room.coopRole == RelayCoop::Role::P1 && (state.coinBatch || !state.coinTransfers.empty()))))
		{
			state.coinDrainDeadline = now + State::CoinDrainWindowMs;
			state.coinDrainLimit = now + 4500;
			state.departingDeadline = now + 3000;
			state.PumpDeparture(now);
			return;
		}
		state.departingDeadline = now + 2500;
	}
	// The room service reads JOIN before the next command on the same stream.
	if (!state.joined && !(departing && !state.IsOnlineRoom() && !state.joinedBefore && state.HasTransport()))
		return;
	if (!state.Queue(std::format("{}\n", command)))
	{
		const auto action = command.substr(0, command.find(' '));
		SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Relay room command %.*s was not queued.",
			static_cast<int>(action.size()), action.data());
		return;
	}
	state.nextPoll = 0;
}

bool RelayClient::SendAugmentReroll(int theRound, uint64_t theRevision, int theSlotIdx,
	std::string_view theCandT1, std::string_view theCandT2, std::string_view theCandT3)
{
	auto& state = *mState;
	if (!state.roomMode || state.roomClosed || state.room.phase != 'C' || !state.room.match ||
		theRound < 1 || theSlotIdx < 0 || theSlotIdx >= 3)
		return false;
	const std::string_view c1 = theCandT1.empty() ? "-" : theCandT1;
	const std::string_view c2 = theCandT2.empty() ? "-" : theCandT2;
	const std::string_view c3 = theCandT3.empty() ? "-" : theCandT3;
	SendRoomCommand(std::format("AUGMENT_REROLL {} {} {} {} {} {} {}",
		state.room.match, theRound, theRevision, theSlotIdx, c1, c2, c3));
	return true;
}

bool RelayClient::SendPlantReroll(int theRound, int theSlotIdx)
{
	auto& state = *mState;
	if (!state.roomMode || state.roomClosed || state.room.phase != 'C' || !state.room.match ||
		theRound < 1 || theSlotIdx < 0 || theSlotIdx >= 3)
		return false;
	const uint64_t seq = ++state.plantRerollSeq;
	SendRoomCommand(std::format("PLANT_REROLL {} {} {} {}", state.room.match, seq, theRound, theSlotIdx));
	return true;
}

std::optional<RelayClient::AugmentRerollFx> RelayClient::TakeAugmentRerollFx()
{
	if (!mState->pendingAugmentRerollFx)
		return std::nullopt;
	auto fx = *mState->pendingAugmentRerollFx;
	mState->pendingAugmentRerollFx.reset();
	return fx;
}

int RelayClient::CastEnemyHexVote(int card)
{
	auto& state = *mState;
	const auto& vote = state.room.enemyHexVote;
	if (!IsRoomConnected() || state.roomClosed || !state.joined || !state.departing.empty() || state.room.phase != 'C' ||
		!vote.ready || vote.selected >= 0 || SDL_GetTicks() >= vote.endsAt || card < 0 || card >= static_cast<int>(vote.candidates.size()))
		return -1;
	const int index = vote.candidates[card];
	if (index < 0 || index >= static_cast<int>(EnemyHexDefinitions.size()) ||
		!state.Queue(std::format("ENEMY_HEX_VOTE_CAST {} {}\n", state.room.match, EnemyHexDefinitions[index].id)))
		return -1;
	state.nextPoll = 0;
	return index;
}

bool RelayClient::CastKickVote(uint64_t voteSeq, bool approve)
{
	auto& state = *mState;
	auto& vote = state.kickVote;
	if (!IsRoomConnected() || state.roomClosed || !state.joined || !state.departing.empty() ||
		!vote.CanVote() || vote.seq != voteSeq)
		return false;
	if (!state.Queue(std::format("KICK_VOTE_CAST {} {}\n", voteSeq, approve ? "yes" : "no")))
		return false;
	vote.myVote = approve ? 1 : 0;
	state.nextPoll = 0;
	return true;
}

bool RelayClient::QueueLanAugmentTestFlags(int flags)
{
	auto& state = *mState;
	return state.joined && state.hasRoomSnapshot && !state.roomClosed && state.departing.empty() &&
		state.room.phase == 'P' && state.Queue(std::format("TESTHEX {} {}\n", state.room.match, flags));
}

void RelayClient::ChangeRoomAvatar(int avatar)
{
	auto& state = *mState;
	if (!state.roomMode || state.roomClosed || avatar < 0 || avatar > 4 || !state.departing.empty())
		return;
	state.roomAvatar = avatar;
	if (state.IsOnlineRoom())
	{
#ifdef PVZ_RELAY_ONLINE
		state.SendIdentity(avatar);
#endif
		return;
	}
	SendRoomCommand(std::format("AVATAR {}", avatar));
}

void RelayClient::ChangeRoomSettings(const RoomSettings& settings)
{
	if (mState->roomMode && mState->room.phase == 'F')
	{
		if (mState->departing.empty() && mState->room.coopRole != RelayCoop::Role::P2 &&
			!mState->room.observerSeat && mState->room.self != 0 && mState->room.self == mState->room.host)
			mState->pendingWaitingSettings = settings;
		return;
	}
	if (mState->IsOnlineRoom())
	{
		SendRoomCommand(std::format("CONFIG {}", EncodeOnlineRoomSettings(settings)));
		return;
	}
	if (mState->hasRoomSnapshot && mState->room.self == mState->room.host && settings.port != mState->room.port)
		mState->pendingPort = settings.port;
	SendRoomCommand(std::format("CONFIG {}", EncodeRoomSettings(settings)));
}

void RelayClient::ResetRoomMatch(bool theKeepFinishDeadline)
{
	if (!mState->roomMode)
		return;
	const uint64_t savedDeadline = theKeepFinishDeadline ? mState->finishDeadline : 0;
	mState->ClearMatch();
	if (theKeepFinishDeadline)
		mState->finishDeadline = savedDeadline;
}

void RelayClient::CapturePuppeteerProgress(Board& board, Zombie& boss)
{
    auto& local = mState->puppeteerLocal;
    const auto* st = PuppeteerSideTable::TryGet(boss);
    if (!st || !st->network || st->boss != 1 || local.finished ||
        local.board != &board || local.generation != st->generation)
        return;
    local.spawned = true;
    local.bossHp = std::clamp(boss.mBodyHealth, 0, ActiveGameConfig::PuppeteerBossHp());
    local.puppetHp = std::clamp(st->puppetHP, 0, ActiveGameConfig::PuppeteerPuppetHp());
    local.finished = st->departureReady;
    auto& p = local.progress;
    p.arrived = boss.mZombieAge >= PuppeteerSideTable::ArrivalTicks;
    p.visitTicks = boss.mZombieAge - (p.arrived ? PuppeteerSideTable::ArrivalTicks : 0);
    p.tick = st->tick;
    p.skill = st->skill;
    p.departing = st->departing;
    p.exposedTicks = st->travelTicks ? 0 : std::max(0, st->window - st->tick);
    p.spawnFailures = st->spawnFailures;
    p.round = st->resume;
    if (p.departing || p.exposedTicks)
        return;
    for (auto* puppet : board.mZombies)
    {
        const auto* child = PuppeteerSideTable::TryGet(*puppet);
        if (!child || child->boss != 11 || !child->network || child->generation != st->generation ||
            child->parent != board.ZombieGetID(&boss))
            continue;
        local.puppetHp = std::clamp(puppet->mBodyHealth, 0, ActiveGameConfig::PuppeteerPuppetHp());
        p.round = {child->tick, child->travelTicks, puppet->mRow, puppet->mPosX, puppet->mPosY,
            child->startX, child->startY, child->endX, child->endY, puppet->mZombieAge, local.puppetHp > 0};
        break;
    }
}

void RelayClient::NotifyBoardRebuilt()
{
	auto& state = *mState;
	state.puppeteerLocal.board = nullptr; // The allocator may reuse the old board address.
	if (state.damage.boardCreated && state.supportsResults)
	{
		state.damage.rebuilding = true;
		state.damage.local = state.damage.accepted;
		state.damage.elements.clear();
		state.damage.ice.clear();
		state.incomingElements.clear();
		state.incomingPyro.clear();
		state.incomingJalapenos.clear();
		state.clearSent.reset();
	}
	state.damage.boardCreated = true;
}

bool RelayClient::SendLoadoutReady(std::string_view theRunId, std::size_t theStageIndex,
	std::span<const std::int32_t> theSeeds, bool theTransmutationUsed,
	std::uint8_t theBaseSlots, std::int32_t theBonusSlotIndex)
{
	auto& state = *mState;
	if (!state.IsOnlineRoom() || !state.transport || !state.joined)
		return false;
	return state.transport->SendLoadoutReady(theRunId, theStageIndex, theSeeds,
		theTransmutationUsed, theBaseSlots, theBonusSlotIndex);
}

bool RelayClient::SendCloudSaveRetry()
{
	auto& state = *mState;
	if (!state.IsOnlineRoom() || !state.transport || !state.joined)
		return false;
	return state.transport->SendCloudSaveRetry();
}

std::optional<RelayCloudSave::RestoreBuild> RelayClient::TakePendingRestoreBuild()
{
	auto& state = *mState;
	if (!state.room.pendingRestoreBuild)
		return std::nullopt;
	auto build = std::move(*state.room.pendingRestoreBuild);
	state.room.pendingRestoreBuild.reset();
	state.consumedRestoreRunId = build.runId;
	state.consumedRestoreStageIndex = build.stageIndex;
	return build;
}

void RelayClient::ClearConsumedRestoreBuild()
{
	auto& state = *mState;
	state.consumedRestoreRunId.clear();
	state.consumedRestoreStageIndex = -1;
	state.room.pendingRestoreBuild.reset();
}

std::optional<RelayCloudSave::StatusInfo> RelayClient::PollCloudSaveToast()
{
	auto& state = *mState;
	if (!state.pendingCloudToast)
		return std::nullopt;
	auto toast = std::move(*state.pendingCloudToast);
	state.pendingCloudToast.reset();
	return toast;
}

bool RelayClient::BlocksBattle() const
{
	const bool inScorePrep = mState->roomMode && mState->room.gameMode == GameMode::Score && mState->room.phase == 'R';
	return (mState->roomMode && ((mState->room.phase != 'P' && !inScorePrep) || !mState->hasRoomSnapshot || !mState->departing.empty())) ||
		(!inScorePrep && !mState->DamageReady()) ||
		(!inScorePrep && !mState->ready) || mState->replayAfter || mState->paused || mState->RoomPauseHeld() || mState->match != 'R';
}

int RelayClient::ExperienceRequiredForLevel(int difficulty, int level)
{
	if (level < 1 || level >= MaxLevel)
		return 0;
	static constexpr std::array<std::array<int, MaxLevel - 1>, 4> Requirements{{
		{800, 1100, 1500, 1800, 2300}, // Fast
		{2500, 3500, 4500, 5500, 6000}, // Normal
		{3000, 4000, 5000, 6000, 7000}, // Hard
		{4800, 6200, 7800, 9400, 10800}, // Extreme
	}};
	const int difficultyIndex = difficulty >= 0 && difficulty < static_cast<int>(Requirements.size()) ? difficulty : 2;
	return Requirements[static_cast<size_t>(difficultyIndex)][static_cast<size_t>(level - 1)];
}

int RelayClient::RowToMowerSlot(int row, bool isSixRow)
{
	if (!isSixRow)
		return (row >= 0 && row < 5) ? row : -1;
	switch (row)
	{
	case 0: return 0;
	case 1: return 1;
	case 2: return 5;
	case 3: return 6;
	case 4: return 3;
	case 5: return 4;
	default: return -1;
	}
}

bool RelayClient::HasUpstreamSeat() const
{
	return mState->roomMode && mState->seat > 1 &&
		std::any_of(mState->teammates.begin(), mState->teammates.end(),
			[self = mState->seat](const Teammate& teammate) { return teammate.seat < self; });
}

bool RelayClient::HasDownstreamSeat() const
{
	return mState->roomMode &&
		std::any_of(mState->teammates.begin(), mState->teammates.end(),
			[self = mState->seat](const Teammate& teammate) { return teammate.seat > self; });
}

bool RelayClient::ReportBreach(Board& board, Zombie& zombie, bool theUpstream, bool theBounce)
{
	const auto zombieId = board.ZombieGetID(&zombie);
	if (IsTransferring(zombieId))
		return true;
	if (mState->match != 'R' || (theBounce && !mState->roomMode))
		return !theBounce;
	const auto id = mState->nextRequest++;
	const auto rejectIt = mState->breachRejectCounts.find(zombieId);
	const bool fallbackSanitize = !theBounce && rejectIt != mState->breachRejectCounts.end() && rejectIt->second >= 2;
	if (fallbackSanitize)
	{
		const int maxRows = mState->roomMode
			? (board.HasColumnMutator() ? 5 : std::clamp(mState->room.stage.rows, 5, 6))
			: (board.StageHas6Rows() ? 6 : 5);
		int safeRow = std::clamp(zombie.mRow, 0, std::max(0, maxRows - 1));
		if (rejectIt->second >= 3)
			safeRow = std::min(safeRow, 4);
		const int safeBody = std::max(zombie.mBodyHealth, 1);
		std::string command = std::format("BREACH {} {} {} {} 0 0 0 0 0 0",
			id, static_cast<int>(zombie.mZombieType), safeRow, safeBody);
		if (mState->roomMode)
		{
			command += " ELEMENT 0 0 0 0 0 0 0 -1 -1 0 0 0 0 0 ARMOR 0 0 0 0 0 0";
			if (zombie.mMindControlled)
			{
				const int safeBodyMax = std::clamp(std::max(safeBody, zombie.mBodyMaxHealth), safeBody, 150000);
				command += std::format(" CHARM 1 {} -1 0 {} {} {}",
					theUpstream ? 1 : 0, safeBodyMax,
					std::clamp(zombie.mHypnoHealthPercent, 0, 100),
					std::clamp(zombie.mHypnoDamagePercent, 0, 100));
			}
		}
		auto line = mState->BattleLine(command);
		const auto request = mState->pending.emplace(id, State::Request{std::move(line), zombieId, 0, -1, false}).first;
		if (mState->joined && !mState->replayAfter)
			mState->Queue(request->second.line);
		return true;
	}
	const int shieldHp = std::max(zombie.mShieldHealth, 0);
	unsigned flags = zombie.mHasObject ? 1U : 0U;
	if (zombie.mZombieType == ZOMBIE_POLEVAULTER && zombie.mZombiePhase == ZombiePhase::PHASE_POLEVAULTER_POST_VAULT)
		flags |= 2U;
	if (zombie.mZombieType == ZOMBIE_EXPLORER)
		flags |= static_cast<unsigned>(zombie.mExplorer.Encode()) << RelayZombieSubtypeStateShift;
	else if (zombie.mZombieType == ZOMBIE_TOMB_RAISER)
		flags |= static_cast<unsigned>(TombRaiserSideTable::EncodeSubtypeState(zombie)) << RelayZombieSubtypeStateShift;
	else if (zombie.mZombieType == ZOMBIE_POLEVAULTER)
		flags |= static_cast<unsigned>(std::clamp(zombie.mPoleRunTicks, 0, 6000)) << RelayZombieSubtypeStateShift;
	else if (zombie.mZombieType == ZOMBIE_LADDER && zombie.mShieldType == SHIELDTYPE_LADDER)
		flags |= static_cast<unsigned>(std::clamp(zombie.mCarriedLadders, 1, 2)) << RelayZombieSubtypeStateShift;
	else if (zombie.mZombieType == ZOMBIE_CATAPULT)
		flags |= static_cast<unsigned>(std::clamp(zombie.mSummonCounter, 0, 20) + 1) << RelayZombieSubtypeStateShift;
	if (zombie.mZombieType == ZOMBIE_BALLOON && zombie.mZombiePhase != ZombiePhase::PHASE_BALLOON_FLYING)
		flags |= 4U;
	if (zombie.mZombieType == ZOMBIE_BOBSLED && !zombie.IsBobsledTeamWithSled())
		flags |= RelayZombieWalkingBobsled;
	if (theBounce && zombie.mZombieType == ZOMBIE_DIGGER && zombie.mPhaseBeforeThrow == PHASE_DIGGER_WALKING_WITHOUT_AXE)
		flags |= RelayZombieDiggerWithoutAxe;
	if (zombie.mZombieType == ZOMBIE_JACK_IN_THE_BOX)
	{
		const ZombiePhase aJackPhase = theBounce ? zombie.mPhaseBeforeThrow : zombie.mZombiePhase;
		if (aJackPhase != PHASE_JACK_IN_THE_BOX_RUNNING && aJackPhase != PHASE_JACK_IN_THE_BOX_POPPING)
			flags |= RelayZombieJackWithoutBox;
	}
	if (mState->roomMode)
	{
		flags |= static_cast<unsigned>(board.VaseDropHasteTicks(&zombie)) << RelayZombieVaseHasteShift;
		if (zombie.mElement.coopOperator && zombie.mElement.owner > 0)
			flags |= RelayZombieP2Element;
		if (zombie.mElementReactions.mPyroCoopOperator && zombie.mElementReactions.IsPyroDotActive())
			flags |= RelayZombieP2Pyro;
		if (zombie.mMindControlled && zombie.mHypnoCoopOperator)
			flags |= RelayZombieP2Charm;
		if (zombie.mNoSunDrop)
			flags |= RelayZombieNoSunDrop;
	}
	auto command = std::format("BREACH {} {} {} {} {} {} 0 0 {} {}", id, static_cast<int>(zombie.mZombieType),
		zombie.mRow, std::max(zombie.mBodyHealth, 1), std::max(zombie.mHelmHealth, 0), std::max(zombie.mChilledCounter, 0),
		shieldHp, flags);
	if (mState->roomMode)
	{
		const auto& element = zombie.mElement;
		command += std::format(" ELEMENT {} {} {} {} {} {} {} {} {} {} {} {} {} {}",
			static_cast<int>(element.type), static_cast<int>(element.state), element.gaugeBp, element.ticks,
			element.decayTicks, element.poisonExtendedTicks, element.dotRemainingScaled, static_cast<int>(element.triggerPlant),
			element.owner, element.dotRateScaled, element.dotCarryScaled, element.frostbite ? 1 : 0,
			element.corrosionTicks, element.mistSlowTicks);
		if (zombie.mElementSlots[0].mType != ElementType::None || zombie.mElementSlots[1].mType != ElementType::None)
		{
			command += " SLOTS";
			const int64_t tick = zombie.CurrentElementTick();
			for (const auto& slot : zombie.mElementSlots)
			{
				const bool empty = slot.mType == ElementType::None;
				const int gaugeBp = empty ? 0 : std::clamp(static_cast<int>(std::lround(slot.mGauge * 100.0f)),
					1, ZombieElementComponent::FullGauge - 1);
				const int64_t age = empty ? 0 : std::clamp<int64_t>(tick - slot.mLastHitTick, 0, ZombieElementComponent::MaxSlotAge);
				command += std::format(" {} {} {}", static_cast<int>(slot.mType), gaugeBp, age);
			}
		}
		if (zombie.mElementReactions.HasEffects())
		{
			command += " REACTIONS";
			std::apply([&](const auto&... fields) { ((command += std::format(" {}", fields)), ...); },
				ZombieElementReactions::Fields(zombie.mElementReactions));
			if (zombie.mElementReactions.mShockCdTimer > 0)
				command += std::format(" {}", zombie.mElementReactions.mShockCdTimer);
		}
		if (zombie.mElementResistance.HasEffects())
		{
			command += " WARD";
			for (const auto timer : zombie.mElementResistance.ticks)
				command += std::format(" {}", timer);
		}
	}
	const auto helm = zombie.mHelmHealth > 0 ? zombie.mHelmType : HELMTYPE_NONE;
	const auto shield = shieldHp > 0 ? zombie.mShieldType : SHIELDTYPE_NONE;
	command += std::format(" ARMOR {} {} {} {} {}", static_cast<int>(helm),
		static_cast<int>(zombie.mExtraHelmType), zombie.mExtraHelmHealth, static_cast<int>(shield),
		zombie.mIsEnraged || zombie.mZombiePhase == PHASE_NEWSPAPER_MAD ? 1 : 0);
	if (mState->roomMode && IsScoreMode())
		command += std::format(" VALUE {}", zombie.ScoreModeValueBp());
	command += std::format(" {}", zombie.mInitialArmorExperience);
	const bool hasMpStageBodyScale = mState->room.hasStage && !IsScoreMode() &&
		mState->room.stage.index >= 2 && mState->room.stage.participants > 1;
	if (mState->roomMode && (theBounce || IsScoreMode() || mState->room.difficulty >= 2 || hasMpStageBodyScale || !mState->room.activeEnemyHexes.empty() || zombie.HasPersonalCorruption() || zombie.mSecondhandArmorMask != 0) && !zombie.mMindControlled)
		command += std::format(" HEX {} {} {} {} {} {} {} {} {} {} {} {} {}",
			std::max(zombie.mBodyHealth, zombie.mBodyMaxHealth), zombie.mHelmMaxHealth,
			zombie.ExtraHelmMaxHealth(), zombie.mShieldMaxHealth, zombie.mEnemyHexInitialPoints,
			std::max(zombie.mBodyMaxHealth, zombie.mEnemyHexInitialMaxHealth), zombie.mEnemyHexAge,
			zombie.mEnemyHexBarrierTriggered ? 1 : 0, zombie.mEnemyHexBarrierHealth, zombie.mEnemyHexBarrierTicks,
			0, zombie.mEnemyHexRepairTicks, static_cast<int>(zombie.mSecondhandArmorMask & 0x7u));
	if (mState->roomMode && zombie.HasPersonalCorruption())
	{
		const auto& pc = zombie.mPersonalCorruption;
		command += std::format(" PHEX {} {} {} {} {} {} {} {}",
			pc.hpBonusPct, pc.armorBonusPct, pc.speedBonusPct,
			pc.biteBonusPct, pc.elemResistPct, static_cast<unsigned>(pc.prismaticMask),
			pc.globalDrBp, pc.explosiveResistBp);
	}
	if (mState->roomMode && zombie.mIsBlindBox)
	{
		command += std::format(" BLINDBOX 1 {} {} {} {} {} {} {}",
			std::clamp(zombie.mBodyHealth, 1, Zombie::BlindBoxShellHealth()),
			zombie.mBlindBoxSunEgg ? 1 : 0,
			static_cast<int>(zombie.mBlindBoxRealType),
			static_cast<int>(zombie.mBlindBoxRealHelmType),
			static_cast<int>(zombie.mBlindBoxRealExtraHelmType),
			static_cast<int>(zombie.mBlindBoxRealShieldType),
			std::max(0, zombie.mBlindBoxRealBodyMaxHealth));
	}
	if (mState->roomMode && zombie.mMindControlled)
	{
		int specialPhase = 0;
		if (zombie.mZombieType == ZOMBIE_DIGGER)
		{
			if (zombie.mZombiePhase == ZombiePhase::PHASE_DIGGER_WALKING ||
				zombie.mZombiePhase == ZombiePhase::PHASE_DIGGER_RISING ||
				zombie.mZombiePhase == ZombiePhase::PHASE_DIGGER_STUNNED)
				specialPhase = 1;
			else if (zombie.mZombiePhase == ZombiePhase::PHASE_DIGGER_WALKING_WITHOUT_AXE ||
				zombie.mZombiePhase == ZombiePhase::PHASE_DIGGER_RISE_WITHOUT_AXE)
				specialPhase = 2;
		}
		command += std::format(" CHARM 1 {} {} {} {} {} {} {} {} {} {}", theUpstream ? 1 : 0, zombie.mCharmOwnerSeat, specialPhase,
			std::max(zombie.mBodyHealth, zombie.mBodyMaxHealth), zombie.mHypnoHealthPercent, zombie.mHypnoDamagePercent,
			zombie.mHelmMaxHealth, zombie.ExtraHelmMaxHealth(), zombie.mShieldMaxHealth, zombie.mEnemyHexLethalRelayBuffed ? 1 : 0);
	}
	if (mState->roomMode && (theBounce || zombie.mHasBeenBounced || zombie.mAllyThrowCount > 0))
	{
		const bool umbrella = zombie.mBounceSource == ZombieBounceSource::Umbrella;
		command += std::format(" THROW {} {} {} {} {}", theBounce ? (umbrella ? "umbrella" : "blover") : "none",
			theBounce ? (umbrella ? 5 : 6) : 0, zombie.mHasBeenBounced ? 1 : 0, zombie.mAllyThrowCount, zombie.mAllyThrowCooldown);
	}
	auto line = mState->BattleLine(command);
	const auto request = mState->pending.emplace(id, State::Request{std::move(line), zombieId, 0, -1, theBounce}).first;
	if (mState->joined && !mState->replayAfter)
		mState->Queue(request->second.line);
	return true;
}

void RelayClient::ReportElementKill(ZombieID theZombie, ZombieType theKind, SeedType theSource, int theOwnerPlayerId,
	bool theAwardExperience, bool theAwardStar, int theArmorExperience)
{
	if (PuppeteerSideTable::IsUnit(theKind))
		return;
	auto& state = *mState;
	const auto transfer = state.incomingElements.find(theZombie);
	if (transfer == state.incomingElements.end() || transfer->second.source != theSource ||
		transfer->second.owner != theOwnerPlayerId || state.room.phase != 'P' || state.roomClosed ||
		!state.departing.empty() || theKind < ZOMBIE_NORMAL || theKind >= NUM_ZOMBIE_TYPES ||
		(!theAwardExperience && !theAwardStar))
		return;
	const auto [from, sequence] = transfer->second.id;
	const auto id = state.nextRequest++;
	auto line = state.BattleLine(transfer->second.inheritedPoison ?
		std::format("POISONKILL {} {} {} {} {} {} {} {} {} {}", id, from, sequence, static_cast<uint32_t>(theZombie),
			static_cast<int>(theKind), static_cast<int>(theSource), theOwnerPlayerId, theAwardExperience ? 1 : 0, theAwardStar ? 1 : 0, theArmorExperience) :
		std::format("BURNKILL {} {} {} {} {} {} {}", id, from, sequence,
			static_cast<int>(theSource), theOwnerPlayerId, theAwardExperience ? 1 : 0, theAwardStar ? 1 : 0));
	const auto request = state.pending.emplace(id, State::Request{std::move(line), std::nullopt}).first;
	if (state.joined && !state.replayAfter)
		state.Queue(request->second.line);
}

void RelayClient::InheritPoisonCredit(ZombieID theChild, ZombieID theParent, SeedType theSource, int theOwnerPlayerId)
{
	auto& aTransfers = mState->incomingElements;
	const auto aParent = aTransfers.find(theParent);
	if (aParent == aTransfers.end() || aParent->second.source != theSource || aParent->second.owner != theOwnerPlayerId)
		return;
	auto aCredit = aParent->second;
	aCredit.inheritedPoison = true;
	aTransfers.insert_or_assign(theChild, aCredit);
}

void RelayClient::SetReactionPyroOrigin(ZombieID theTarget, ZombieID theOrigin, SeedType theSource, int theOwner)
{
	auto& state = *mState;
	state.incomingPyro.erase(theTarget);
	const auto& origins = theSource == SEED_HYPNOSHROOM ? state.incomingJalapenos : state.incomingElements;
	const auto origin = origins.find(theOrigin);
	if (origin == origins.end() || origin->second.source != theSource ||
		origin->second.owner != theOwner || theOwner == state.seat)
		return;
	auto credit = origin->second;
	credit.inheritedPoison = false;
	credit.pyroReaction = state.nextRequest++;
	state.incomingPyro.insert_or_assign(theTarget, credit);
}

void RelayClient::ReportPyroKill(Board& theBoard, const Zombie& theZombie, ZombieID theId,
	SeedType theSource, int theOwner, bool theDefeated)
{
	if (PuppeteerSideTable::IsUnit(theZombie.mZombieType))
		return;
	auto& state = *mState;
	const auto transfer = state.incomingPyro.find(theId);
	if (transfer == state.incomingPyro.end() || transfer->second.source != theSource ||
		transfer->second.owner != theOwner || state.room.phase != 'P' || state.roomClosed || !state.departing.empty())
		return;
	const bool experience = theBoard.mRelayCreditedKills.insert(theId).second;
	if (!experience && !theDefeated)
		return;
	const auto [from, sequence] = transfer->second.id;
	const auto id = state.nextRequest++;
	auto command = std::format("PYROKILL {} {} {} {} {} {} {}", id, from, sequence,
		static_cast<int>(theSource), theOwner, experience ? 1 : 0, theDefeated ? 1 : 0);
	if (const auto reaction = transfer->second.pyroReaction)
		command += std::format(" {} {} {} {}", reaction, static_cast<uint32_t>(theId),
			static_cast<int>(theZombie.mZombieType), theZombie.mInitialArmorExperience);
	const auto request = state.pending.emplace(id, State::Request{state.BattleLine(command), std::nullopt}).first;
	if (state.joined && !state.replayAfter)
		state.Queue(request->second.line);
}

void RelayClient::ReportPuppeteerDeath(const Zombie& zombie)
{
    auto& state = *mState;
    auto& local = state.puppeteerLocal;
    const auto& visit = state.puppeteer;
    const auto* zState = PuppeteerSideTable::TryGet(zombie);
    if (!zState || !zState->network || zState->boss != 1 ||
        zombie.mBodyHealth > 0 || visit.status != 1 ||
        visit.match != state.room.match ||
        visit.seat != static_cast<unsigned>(state.room.self) ||
        zState->generation != visit.generation ||
        local.match != visit.match || local.stage != visit.stage ||
        local.generation != visit.generation)
        return;
    local.bossHp = 0;
    local.puppetHp = 0;
    local.spawned = true;
    local.finished = true;
    local.retryAt = 0;
}

void RelayClient::ReportKill(const Zombie& theZombie)
{
	if (PuppeteerSideTable::IsUnit(theZombie.mZombieType))
		return;
	const auto type = theZombie.mZombieType;
	auto& state = *mState;
	if (!state.room.hasProgress || state.room.phase != 'P' || state.room.result != 'R' ||
		state.match != 'R' || state.roomClosed || !state.departing.empty() ||
		type < ZOMBIE_NORMAL || type >= NUM_ZOMBIE_TYPES)
		return;
	state.pendingKills.push_back({state.nextKillSequence++, type, theZombie.mInitialArmorExperience});
}

void RelayClient::SendPrepReady(bool ready)
{
	auto& state = *mState;
	if (!state.roomMode || state.room.gameMode != GameMode::Score || state.room.phase != 'R' ||
		state.roomClosed || !state.joined)
		return;
	const auto cmd = std::format("{} {}\n", ready ? "PREP_READY" : "PREP_UNREADY", state.room.match);
	state.Queue(cmd);
}

void RelayClient::RequestRushWave(int wave, int progressBp)
{
	auto& state = *mState;
	if (!state.roomMode || state.room.gameMode != GameMode::Score || state.room.phase != 'P' ||
		state.roomClosed || !state.joined || wave <= 0)
		return;
	const int clampedBp = std::clamp(progressBp, 1, 10000);
	const uint64_t seq = state.nextRushSeq++;
	state.Queue(state.BattleLine(std::format("RUSH_WAVE {} {} {}", seq, wave, clampedBp)));
}

std::vector<RelayClient::RushAck> RelayClient::TakeRushAcks()
{
	std::vector<RushAck> out;
	out.swap(mState->pendingRushAcks);
	return out;
}

void RelayClient::ReportScoreKill(int valueBp)
{
	auto& state = *mState;
	if (!state.roomMode || state.room.gameMode != GameMode::Score || state.room.phase != 'P' ||
		state.roomClosed || !state.joined || valueBp <= 0)
		return;
	const int aligned = std::clamp((valueBp / 50) * 50, 0, 1500);
	if (aligned <= 0)
		return;
	const uint64_t seq = state.nextScoreKillSeq++;
	state.Queue(state.BattleLine(std::format("SCORE_KILL {} {}", seq, aligned)));
}

void RelayClient::ReportScoreHoard(int hundreds)
{
	auto& state = *mState;
	if (!state.roomMode || state.room.gameMode != GameMode::Score || state.room.phase != 'P' ||
		state.roomClosed || !state.joined || hundreds <= 0)
		return;
	const uint64_t seq = state.nextScoreHoardSeq++;
	state.Queue(state.BattleLine(std::format("SCORE_HOARD {} {}", seq, hundreds)));
}

void RelayClient::ReportEndlessBatch(uint32_t batchSeq)
{
	auto& state = *mState;
	if (!state.roomMode || state.room.gameMode != GameMode::Score || state.room.phase != 'P' ||
		state.roomClosed || !state.joined || batchSeq == 0)
		return;
	state.Queue(state.BattleLine(std::format("ENDLESS_BATCH {}", batchSeq)));
}

void RelayClient::ReportStageRecycle(int stageIndex, int recycleSun, int remainingSun)
{
	auto& state = *mState;
	if (!state.roomMode || state.room.gameMode != GameMode::Score ||
		state.roomClosed || !state.joined || stageIndex <= 0)
		return;
	state.Queue(state.BattleLine(std::format("RECYCLE {} {} {}", stageIndex,
		std::max(0, recycleSun), std::max(0, remainingSun))));
}

void RelayClient::ReportCharmKillXp(const Zombie& theZombie, int theTargetSeat, int theScoreValueBp)
{
	if (PuppeteerSideTable::IsUnit(theZombie.mZombieType))
		return;
	auto& state = *mState;
	if (!state.roomMode || !state.room.hasProgress || !state.room.hasStage ||
		state.room.phase != 'P' || state.room.result != 'R' || state.match != 'R' ||
		state.roomClosed || !state.departing.empty() ||
		theTargetSeat <= 0 || theTargetSeat > state.room.capacity || theTargetSeat == state.seat)
		return;
	if (theZombie.mZombieType == ZOMBIE_BACKUP_DANCER || theZombie.mZombieType == ZOMBIE_IMP)
		return;
	const auto id = state.nextRequest++;
	const int alignedBp = std::clamp((theScoreValueBp / 50) * 50, 0, 1500);
	auto payload = (state.room.gameMode == GameMode::Score && alignedBp > 0)
		? std::format("CHARMKILLXP {} {} {} {} {} {}", id, theTargetSeat, state.room.stage.index,
			static_cast<int>(theZombie.mZombieType), theZombie.mInitialArmorExperience, alignedBp)
		: std::format("CHARMKILLXP {} {} {} {} {}", id, theTargetSeat, state.room.stage.index,
			static_cast<int>(theZombie.mZombieType), theZombie.mInitialArmorExperience);
	auto line = state.BattleLine(std::move(payload));
	const auto request = state.pending.emplace(id, State::Request{std::move(line), std::nullopt}).first;
	if (state.joined && !state.replayAfter)
		state.Queue(request->second.line);
}

void RelayClient::ReportBossDamage(uint32_t theAmount, uint64_t theBend, int theRepeater, SeedType source, int coopOperator)
{
	if (!mState->roomMode || !theAmount || !theBend || !mState->room.stage.boss.hp)
		return;
	auto& queue = mState->bossDamage;
	if (queue.empty() || queue.back().sent || queue.back().bend != theBend ||
		theAmount > UINT32_MAX - queue.back().amount)
		queue.push_back({mState->nextBossDmgSequence++, theBend});
	auto& batch = queue.back();
	batch.amount += theAmount;
	if (!batch.hitEnds.empty() && batch.hitEnds.back().repeater == theRepeater &&
		batch.hitEnds.back().source == source && batch.hitEnds.back().coopOperator == coopOperator)
		batch.hitEnds.back().end = batch.amount;
	else
		batch.hitEnds.push_back({batch.amount, theRepeater, source, coopOperator});
}

void RelayClient::ReportBossInterrupt(uint64_t theActionSeq, int rawMilli)
{
	if (!rawMilli)
	{
		mState->counteredBall = theActionSeq;
		return;
	}
	const auto& boss = mState->room.stage.boss;
	if (boss.phase >= 3 && !BossActionRules::AllowElementInterruptInPhase3())
		return;
	mState->interruptAction = theActionSeq;
	mState->interruptRawMilli = rawMilli;
}

void RelayClient::RecordZombieDamage(uint32_t amount)
{
	if (mState->RecordsDamage())
		AccumulateDamage(mState->damage.local, amount);
}

void RelayClient::RecordTransferredElementDamage(ZombieID zombie, SeedType source, int ownerPlayerId, uint32_t amount, bool pyroTick)
{
	auto& state = *mState;
	if (!amount || !state.RecordsDamage())
		return;
	const auto& transfers = pyroTick ? state.incomingPyro : state.incomingElements;
	const auto transfer = transfers.find(zombie);
	if (transfer == transfers.end() || transfer->second.inheritedPoison ||
		transfer->second.source != source || transfer->second.owner != ownerPlayerId)
		return;
	const auto [from, sequence] = transfer->second.id;
	const auto reaction = transfer->second.pyroReaction;
	const uint32_t target = reaction ? static_cast<uint32_t>(zombie) : 0;
	AccumulateDamage(state.damage.elements[{from, sequence, source, ownerPlayerId, pyroTick, reaction, target}].amount, amount);
}

void RelayClient::RecordRemoteIceDamage(int ownerPlayerId, uint64_t sequence, uint32_t amount)
{
	auto& state = *mState;
	if (amount && sequence && ownerPlayerId >= 1 && ownerPlayerId <= state.room.capacity && ownerPlayerId != state.seat &&
		state.RecordsDamage())
		AccumulateDamage(state.damage.ice[{ownerPlayerId, sequence}].amount, amount);
}

bool RelayClient::IsTransferring(ZombieID id) const
{
	return std::any_of(mState->pending.begin(), mState->pending.end(),
		[id](const auto& item) { return item.second.zombie == id; });
}

void RelayClient::RecordMowerTriggered(int row, bool isSixRow)
{
	auto& state = *mState;
	if (!state.roomMode || state.room.phase != 'P')
		return;
	const int slot = RowToMowerSlot(row, isSixRow);
	if (slot < 0 || slot >= RelayMowerSlotCount)
		return;
	const unsigned slotBit = 1U << slot;
	if (state.localUsedMowerRows & slotBit)
		return;
	state.localUsedMowerRows |= slotBit;
	if (state.joined)
		state.QueueMowerReport();
}

void RelayClient::RecordMowerExited(int row, bool isSixRow)
{
	auto& state = *mState;
	if (!state.roomMode || state.room.phase != 'P' || !state.activeMowerRows)
		return;
	const int slot = RowToMowerSlot(row, isSixRow);
	if (slot < 0)
		return;
	const unsigned bit = 1U << slot;
	if (!(bit & (state.localUsedMowerRows | state.receivedMowerRows)) || (state.exitedMowerRows & bit))
		return;
	state.exitedMowerRows |= bit;
	if (state.joined)
		state.QueueMowerExits();
}

void RelayClient::SetManualPause(bool held)
{
	if (mState->match != 'R' || mState->manual == held || (mState->roomMode && mState->room.phase != 'P'))
		return;
	const bool wasHeld = mState->RoomPauseHeld();
	mState->manual = held;
	const bool isHeld = mState->RoomPauseHeld();
	if (mState->joined && isHeld != wasHeld)
		mState->Queue(mState->BattleLine(isHeld ? "PAUSE 1" : "PAUSE 0"));
}

bool RelayClient::HoldsManualPause() const
{
	return mState->manual;
}

void RelayClient::AutoWatchTeammate(LawnApp& app)
{
	const auto& state = *mState;
	if (!state.hasRoomSnapshot)
		return;
	if (state.spectator.pendingTarget)
	{
		if (GetSpectatorStatus() != SpectatorStatus::Left)
			return;
		for (const auto& member : state.room.members)
			if (member.online && !state.spectator.incompatiblePeers.contains(member.id))
			{
				WatchTeammate(member.seat, app);
				return;
			}
		for (const auto& member : state.room.members)
			if (member.online)
			{
				WatchTeammate(member.seat, app);
				return;
			}
		ExitSpectate(app);
		return;
	}
	for (const auto& member : state.room.members)
		if (member.online && !state.spectator.incompatiblePeers.contains(member.id))
		{
			WatchTeammate(member.seat, app);
			return;
		}
}

bool RelayClient::TakeCoopViewUnavailable()
{
	return std::exchange(mState->coop.viewUnavailable, false);
}

void RelayClient::WatchTeammate(int seat, LawnApp& app)
{
	auto& state = *mState;
	// Partner viewer slots are not separate publishers.
	if (seat >= 7 && seat <= 10)
		seat -= 6;
	if (!seat || seat == state.room.self)
	{
		ExitSpectate(app);
		return;
	}
	const bool guest = state.room.coopRole == RelayCoop::Role::P2;
	const bool observerAllowed = state.ObserverSpectatePhase();
	if ((!observerAllowed && (!state.TeammatePhase() || state.match != 'R')) || !state.departing.empty() ||
		(guest && !state.CanWatchFromCoop()))
		return;
	const auto member = std::find_if(state.room.members.begin(), state.room.members.end(),
		[seat](const RoomMember& member) { return member.seat == seat; });
	if (member == state.room.members.end() || !member->online)
		return;
	if (guest)
	{
		RelaySpectatorView::SyncCoopLoopingAudio(app, 0);
		app.StopSpectatorBattleSamples();
	}
	state.spectator.incompatiblePeers.erase(member->id);
	LawnWeatherHud::ClearAllInteraction();
	RelayQuickSunHud::ClearAll();
	state.RequestSpectatorTarget(seat, member->id, SDL_GetTicks());
	app.SyncSpectatorAudio(state.IsSpectateViewActive() ? seat : 0, false);
}

void RelayClient::ExitSpectate(LawnApp& app)
{
	if (SpectatorTarget()) Chat::Close(app);
	LawnWeatherHud::ClearAllInteraction();
	RelayQuickSunHud::ClearAll();
	if (mState->room.coopRole == RelayCoop::Role::P2 && mState->spectator.pendingTarget)
		app.StopSpectatorBattleSamples();
	mState->RequestSpectatorTarget(0, 0, SDL_GetTicks());
	app.SyncSpectatorAudio(0, false);
}

bool RelayClient::IsSpectateViewActive() const
{
	return mState->IsSpectateViewActive();
}

int RelayClient::SpectatorTarget() const
{
	return mState->spectator.pendingTarget;
}

void RelayClient::RecordBattleAudio(uint8_t code)
{
	const auto& coop = mState->coop;
	const bool coopHost = coop.role == RelayCoop::Role::P1 && coop.phase && coop.match == mState->room.match;
	const bool battle = coopHost ? *coop.phase >= RelayCoop::Phase::Playing : mState->room.phase == 'P';
	if (battle && RelaySyncV2::IsSyncV2PublishEnabled())
	{
		if (!RelaySyncV2::IsSyncV2CaptureActive()) return;
		if (gLawnApp && gLawnApp->mBoard && mState->departing.empty() && mState->match == 'R' &&
			RelaySpectatorView::AudioSample({0, code}))
			RelaySyncV2::TapSoundEvent(*gLawnApp->mBoard, code);
		return;
	}
	auto& state = *mState;
	if (!state.departing.empty() || !RelaySpectatorView::AudioSample({0, code}))
		return;
	const auto now = SDL_GetTicks();
	if (state.coop.role == RelayCoop::Role::P1 && !state.coop.partnerAwayUntil && state.coop.match == state.room.match &&
		(state.room.phase == 'C' || state.room.phase == 'P' || state.room.finish == FinishKind::DefeatPending))
	{
		auto& events = state.coop.pendingCaptureAudio;
		while (events.size() >= State::CoopState::MaxAudioEvents)
			events.pop_front();
		events.push_back({{++state.coop.nextAudioEventId, code}, now});
	}
	if (state.room.phase != 'P' || state.match != 'R')
		return;
	auto& audio = state.battleAudio;
	if (std::ranges::any_of(audio, [&](const auto& entry) { return entry.cue.code == code && now - entry.time < 45; }))
		return;
	while (!audio.empty() && (audio.size() >= RelaySpectatorView::MaxAudioCues || now - audio.front().time > 180))
		audio.pop_front();
	audio.push_back({{++state.battleAudioSequence, code}, now});
}

void RelayClient::UpdateSpectatorAudio(LawnApp& app)
{
	auto& state = *mState;
	const bool active = IsSpectateViewActive() && (state.room.observerSeat || state.room.coopRole == RelayCoop::Role::P2 ||
		(app.mGameScene == SCENE_PLAYING && app.IsRelayRoomMatch()));
	const bool playing = active && GetSpectatorStatus() == SpectatorStatus::Watching && !state.paused && !state.manual;
	const bool coopListening = !state.spectator.pendingTarget && state.room.coopRole == RelayCoop::Role::P2 && !state.roomClosed && state.hasRoomSnapshot &&
		state.departing.empty() && (state.room.phase == 'F' ||
			((state.room.phase == 'C' || state.room.phase == 'P') && !state.paused && !state.manual && !state.coop.pause.paused));
	app.SyncSpectatorAudio(active ? state.spectator.activeTarget : 0, playing || coopListening);
	const std::lock_guard lock(state.mSpectateMutex);
	if (playing && state.IsSpectateViewActive() &&
		state.spectator.audioIdentity == state.CurrentSpectateIdentity())
	{
		for (const auto& cue : state.spectator.pendingAudio)
			app.PlayReceivedAudio(cue.sequence, cue.code);
	}
	state.spectator.pendingAudio.clear();
	state.spectator.audioIdentity = {};
}

RelayClient::SpectatorStatus RelayClient::GetSpectatorStatus() const
{
	const auto& state = *mState;
	const auto& view = state.spectator;
	const bool observerAllowed = state.ObserverSpectatePhase();
	if ((!observerAllowed && (!state.TeammatePhase() || state.match != 'R')) || !state.departing.empty())
		return SpectatorStatus::Local;
	const auto now = SDL_GetTicks();
	if (!view.pendingTarget)
		return !view.incompatiblePeers.empty() && (state.room.observerSeat || now - view.requestedAt < 5000) ?
			SpectatorStatus::VersionMismatch : SpectatorStatus::Local;
	if (!state.hasRoomSnapshot)
		return SpectatorStatus::Waiting;
	if (state.onlineSpectatorDisabled)
		return SpectatorStatus::Disabled;
	const auto member = state.SpectatorMember();
	if (member == state.room.members.end())
		return SpectatorStatus::Left;
	if (!member->online)
		return SpectatorStatus::Reconnecting;
	if (view.lastFrameAt && now - view.lastFrameAt < 3500)
		return SpectatorStatus::Watching;
	if (now - (view.lastFrameAt ? view.lastFrameAt : view.requestedAt) >= 5000)
		return SpectatorStatus::Unavailable;
	return SpectatorStatus::Waiting;
}

const RelaySpectatorView::Snapshot* RelayClient::SpectatorSnapshot() const
{
	const auto& view = mState->spectator;
	return IsSpectateViewActive() && view.display ? &*view.display : nullptr;
}

RelayClient::SpectatorIntroStream RelayClient::SpectatorIntroFrames() const
{
	const State::SpectateReadLock lock(*mState);
	if (!mState->HasSpectatorIntroView())
		return {};
	return {mState->spectator.introPrev, mState->spectator.introCurr};
}

bool RelayClient::HasSyncV2SpectatorView() const
{
	return mState->IsSpectateViewActive() && mState->HasSyncV2SpectatorView();
}

bool RelayClient::IsSpectatingCoopDualHud() const
{
	return !mState->room.observerSeat &&
		mState->room.coopRole == RelayCoop::Role::Solo &&
		mState->coop.role == RelayCoop::Role::Spectator &&
		mState->spectator.pendingTarget != 0 &&
		mState->coop.seat == mState->spectator.pendingTarget &&
		mState->coop.hud.has_value();
}

BackgroundType RelayClient::SyncV2SpectatorScene() const
{
	return HasSyncV2SpectatorView() ? mState->spectator.syncV2Replica.Seat(
		static_cast<uint8_t>(mState->spectator.pendingTarget - 1)).SceneBackground() : BACKGROUND_1_DAY;
}

std::optional<WeatherOverlaySystem::Kind> RelayClient::SyncV2SpectatorWeather() const
{
	const State::SpectateReadLock lock(*mState);
	if (!mState->HasSyncV2SpectatorView())
		return std::nullopt;
	const uint8_t seatIdx = static_cast<uint8_t>(mState->spectator.pendingTarget - 1);
	return mState->spectator.syncV2Replica.Seat(seatIdx).SyncedWeather();
}

bool RelayClient::SyncV2SpectatorFrozenPool() const
{
	const State::SpectateReadLock lock(*mState);
	if (!mState->HasSyncV2SpectatorView())
		return false;
	const uint8_t seatIdx = static_cast<uint8_t>(mState->spectator.pendingTarget - 1);
	return mState->spectator.syncV2Replica.Seat(seatIdx).SyncedFrozenPool();
}

bool RelayClient::ResolveSpectatorWeather(WeatherOverlaySystem::Kind& outKind, bool& outFrozenPool) const
{
	bool hasLegacyTerrain = false;
	uint8_t legacyWeatherKind = 0;
	bool legacyFrozen = false;
	{
		const State::SpectateReadLock lock(*mState);
		if (mState->HasSyncV2SpectatorView())
		{
			const uint8_t seatIdx = static_cast<uint8_t>(mState->spectator.pendingTarget - 1);
			const auto& rep = mState->spectator.syncV2Replica.Seat(seatIdx);
			if (const auto synced = rep.SyncedWeather())
			{
				outKind = *synced;
				outFrozenPool = rep.SyncedFrozenPool();
				return true;
			}
			if (rep.HasValidState() && rep.EnvHud().terrain)
			{
				hasLegacyTerrain = true;
				legacyWeatherKind = rep.EnvHud().terrain->weather_kind;
				legacyFrozen = rep.SyncedFrozenPool();
			}
		}
	}
	if (mState->room.hasStage)
	{
		const auto& stage = mState->room.stage;
		outKind = WeatherOverlaySystem::Decode(stage.weather);
		outFrozenPool = WeatherOverlaySystem::Snow(outKind) &&
			(stage.map == StageMap::Pool || stage.map == StageMap::Fog ||
				stage.activeMutatorId == "full_pool");
		return true;
	}
	if (hasLegacyTerrain)
	{
		outKind = (legacyWeatherKind & RelaySyncV2::WeatherFog) ? WeatherOverlaySystem::Kind::Fog
			: (legacyWeatherKind & RelaySyncV2::WeatherAcidRain) ? WeatherOverlaySystem::Kind::AcidRain
			: WeatherOverlaySystem::Kind::Clear;
		outFrozenPool = legacyFrozen;
		return true;
	}
	return false;
}

bool RelayClient::ResolveCoopWeather(WeatherOverlaySystem::Kind& outKind, bool& outFrozenPool) const
{
	{
		const State::SpectateReadLock lock(*mState);
		if (mState->coop.battle.HasValidState())
		{
			if (const auto synced = mState->coop.battle.SyncedWeather())
			{
				outKind = *synced;
				outFrozenPool = mState->coop.battle.SyncedFrozenPool();
				return true;
			}
		}
	}
	if (mState->room.hasStage)
	{
		const auto& stage = mState->room.stage;
		outKind = WeatherOverlaySystem::Decode(stage.weather);
		outFrozenPool = WeatherOverlaySystem::Snow(outKind) &&
			(stage.map == StageMap::Pool || stage.map == StageMap::Fog ||
				stage.activeMutatorId == "full_pool");
		return true;
	}
	return false;
}

bool RelayClient::ResolveSpectatorWeatherInfo(WeatherOverlaySystem::HudPhaseInfo& outInfo) const
{
	outInfo = {};
	const bool scorePrep = mState->room.gameMode == GameMode::Score && mState->room.phase == 'R';
	outInfo.scorePrep = scorePrep;
	{
		const std::lock_guard lock(mState->mSpectateMutex);
		if (mState->HasSyncV2SpectatorView())
		{
			const uint8_t seatIdx = static_cast<uint8_t>(mState->spectator.pendingTarget - 1);
			const auto& rep = mState->spectator.syncV2Replica.Seat(seatIdx);
			if (const auto synced = rep.SyncedWeatherInfo())
			{
				outInfo = *synced;
				outInfo.scorePrep = scorePrep;
				return true;
			}
		}
	}
	return ResolveSpectatorWeather(outInfo.kind, outInfo.frozenPool);
}

bool RelayClient::ResolveCoopWeatherInfo(WeatherOverlaySystem::HudPhaseInfo& outInfo) const
{
	outInfo = {};
	const bool scorePrep = mState->room.gameMode == GameMode::Score && mState->room.phase == 'R';
	outInfo.scorePrep = scorePrep;
	{
		const std::lock_guard lock(mState->mSpectateMutex);
		if (mState->coop.battle.HasValidState())
		{
			if (const auto synced = mState->coop.battle.SyncedWeatherInfo())
			{
				outInfo = *synced;
				outInfo.scorePrep = scorePrep;
				return true;
			}
		}
	}
	return ResolveCoopWeather(outInfo.kind, outInfo.frozenPool);
}

RelayClient::SpectatorTopHudInfo RelayClient::SyncV2SpectatorTopHudInfo() const
{
	const State::SpectateReadLock lock(*mState);
	if (!mState->HasSyncV2SpectatorView())
		return {};
	const uint8_t seatIdx = static_cast<uint8_t>(mState->spectator.pendingTarget - 1);
	const auto& env = mState->spectator.syncV2Replica.Seat(seatIdx).EnvHud();
	if (!env.slots)
		return {};
	return {env.slots->slot_count, env.slots->tools, true};
}

void RelayClient::DrawSyncV2Spectator(LawnApp& app, Sexy::Graphics* g, Board* hostBoard)
{
	const State::ActiveSpectateDrawLock lock(*mState);
	if (!mState->HasSyncV2SpectatorView()) return;
	const uint64_t now = SDL_GetTicks();
	const float dt = mState->spectator.FrameSeconds(false);
	const uint8_t seatIdx = static_cast<uint8_t>(mState->spectator.pendingTarget - 1);
	auto& rep = mState->spectator.syncV2Replica.Seat(seatIdx);
	rep.SetCoopMode(false);
	rep.StepSimulation(dt, now);
	rep.Draw(app, g, app.mClientSettings.mShowHealthBars, app.mClientSettings.mShowElementAndTooltip, hostBoard);
}

int RelayClient::SyncV2SpectatorBossElements(std::array<BattleHud::ElementReadout, 2>& out) const
{
	const State::SpectateReadLock lock(*mState);
	if (!mState->HasSyncV2SpectatorView())
		return 0;
	const uint8_t seatIdx = static_cast<uint8_t>(mState->spectator.pendingTarget - 1);
	return mState->spectator.syncV2Replica.Seat(seatIdx).ReadBossElements(out);
}

const std::vector<PlantStatusView::PlantEntry>& RelayClient::SyncV2SpectatorPlantStatuses() const
{
	return mState->spectator.syncV2SpecPlantStatuses;
}

bool RelayClient::IsSyncV2SpectatorCellOccluded(int col, int row, bool accelerated) const
{
	const State::SpectateReadLock lock(*mState);
	if (mState->spectator.pendingTarget < 1 || mState->spectator.pendingTarget > 4)
		return false;
	const auto seatIdx = static_cast<uint8_t>(mState->spectator.pendingTarget - 1);
	const auto& rep = mState->spectator.syncV2Replica.Seat(seatIdx);
	return rep.IsCellOccluded(col, row, accelerated);
}

std::vector<RelayClient::SpectatorSeedSlot> RelayClient::SyncV2SpectatorSeedSlots() const
{
	std::vector<SpectatorSeedSlot> out;
	const State::SpectateReadLock lock(*mState);
	if (!mState->HasSyncV2SpectatorView())
		return out;
	const uint8_t seatIdx = static_cast<uint8_t>(mState->spectator.pendingTarget - 1);
	const auto& env = mState->spectator.syncV2Replica.Seat(seatIdx).EnvHud();
	if (!env.slots)
		return out;
	const auto& bank = *env.slots;
	const int count = std::min<int>(bank.slot_count, static_cast<int>(bank.slots.size()));
	out.reserve(static_cast<size_t>(std::max(0, count)));
	for (int i = 0; i < count; ++i)
	{
		const auto& slot = bank.slots[static_cast<size_t>(i)];
		if (!IsPlantSeed(slot.seed_type))
			continue;
		const auto seed = static_cast<SeedType>(slot.seed_type);
		const auto imitater = (seed == SEED_IMITATER && IsImitaterTarget(slot.imitater_type))
			? static_cast<SeedType>(slot.imitater_type) : SEED_NONE;
		out.push_back({seed, imitater, slot.stars});
	}
	return out;
}

void RelayClient::DrawSyncV2Coop(LawnApp& app, Sexy::Graphics* g, uint64_t nowMs)
{
	const State::ActiveSpectateDrawLock lock(*mState);
	auto& rep = mState->coop.battle;
	if (!rep.HasValidState()) return;
	const float dt = mState->spectator.FrameSeconds(true);
	rep.SetCoopMode(true);
	rep.StepSimulation(dt, nowMs);
	rep.BuildPlantStatusEntries(mState->spectator.syncV2CoopPlantStatuses);
	rep.Draw(app, g, app.mClientSettings.mShowHealthBars, app.mClientSettings.mShowElementAndTooltip, nullptr);
}

int RelayClient::SyncV2CoopBossElements(std::array<BattleHud::ElementReadout, 2>& out) const
{
	const State::SpectateReadLock lock(*mState);
	if (!mState->coop.battle.HasValidState())
		return 0;
	return mState->coop.battle.ReadBossElements(out);
}

const std::vector<PlantStatusView::PlantEntry>& RelayClient::SyncV2CoopPlantStatuses() const
{
	return mState->spectator.syncV2CoopPlantStatuses;
}

bool RelayClient::IsSyncV2CoopCellOccluded(int col, int row, bool accelerated) const
{
	const State::SpectateReadLock lock(*mState);
	return mState->coop.battle.IsCellOccluded(col, row, accelerated);
}

uint32_t RelayClient::SyncV2CoopBoardTick() const
{
	return mState->coop.battle.LastBoardTick();
}

PlantingReason RelayClient::CheckCoopLocalPlanting(int col, int row, SeedType seed,
	const std::optional<std::vector<RelayPerkState::HeldPerk>>& heldAugments) const
{
	const State::SpectateReadLock lock(*mState);
	const auto& rep = mState->coop.battle;
	if (!rep.HasValidState() || !rep.EnvHud().terrain)
		return PlantingReason::PLANTING_OK;

	const auto& terrain = *rep.EnvHud().terrain;
	const auto bg = static_cast<BackgroundType>(terrain.bg_type);
	const bool hasPoolBg = bg == BACKGROUND_3_POOL || bg == BACKGROUND_4_FOG;
	const bool hasRoof = bg == BACKGROUND_5_ROOF || bg == BACKGROUND_6_BOSS;
	const int maxRows = hasPoolBg ? MAX_GRID_SIZE_Y : (MAX_GRID_SIZE_Y - 1);

	const bool isCompressedCob = heldAugments && std::ranges::any_of(*heldAugments, [](const auto& perk) {
		return perk.definition && perk.definition->effect == RelayPerkEffect::CobCannonCompression;
	});

	const bool hasWaterway = (terrain.weather_kind & RelaySyncV2::WeatherWaterway) != 0;
	const bool hasTracks = hasWaterway && (terrain.waterway_flags & 1u) != 0;
	const bool hasFullPool = (terrain.weather_kind & RelaySyncV2::WeatherFullPool) != 0;
	const bool hasFrozenPool = (terrain.weather_kind & RelaySyncV2::WeatherSnowDetails) != 0 && terrain.snow_frozen_pool != 0;

	const auto isPoolSquare = [&](int c, int r) -> bool {
		if (c < 0 || c >= MAX_GRID_SIZE_X || r < 0 || r >= maxRows)
			return false;
		if (hasWaterway)
			return r < 5 && (terrain.waterway_pool_mask[static_cast<size_t>(r)] & (1u << c)) != 0;
		if (hasFullPool)
			return true;
		return hasPoolBg && (r == 2 || r == 3);
	};

	const auto trackIndexAt = [&](int c) -> int {
		if (!hasTracks)
			return -1;
		const int tc = WaterwayTracks::TrackCol();
		return (c >= tc && c < tc + WaterwayTracks::TrackCount) ? (c - tc) : -1;
	};

	const auto checkCell = [&](auto&& self, int c, int r, SeedType s, bool checkCobFootprint) -> PlantingReason {
		if (c < 0 || c >= MAX_GRID_SIZE_X || r < 0 || r >= maxRows)
			return PlantingReason::PLANTING_NOT_HERE;

		if (r == 0 && terrain.snow_slide_ticks > 0 && (terrain.snow_slide_columns & (1u << c)) != 0)
			return PlantingReason::PLANTING_NOT_HERE;

		const int trackIdx = trackIndexAt(c);
		const bool onTrack = trackIdx >= 0;
		if (onTrack)
		{
			const uint8_t pos = terrain.waterway_track_pos[static_cast<size_t>(trackIdx)];
			const bool aligned = (pos % WaterwayTracks::CellUnits) == 0;
			const int trackRow = pos / WaterwayTracks::CellUnits;
			if (!aligned || trackRow != r || Plant::IsAquatic(s) ||
				s == SEED_FLOWERPOT || s == SEED_COBCANNON ||
				s == SEED_SPIKEWEED || s == SEED_SPIKEROCK ||
				s == SEED_POTATOMINE || s == SEED_GRAVEBUSTER)
				return PlantingReason::PLANTING_NOT_HERE;
		}
		if (s == SEED_COBCANNON && !isCompressedCob && trackIndexAt(c + 1) >= 0)
			return PlantingReason::PLANTING_NOT_HERE;

		// Scan grid items at (c, r).
		const RelaySyncV2::ReplicaGridItem* grave = nullptr;
		for (const auto& [_, item] : rep.GridItems())
		{
			if (item.col != c || item.row != r)
				continue;
			if (item.kind == static_cast<uint8_t>(GRIDITEM_VASE_DROP))
				return PlantingReason::PLANTING_NOT_HERE;
			if (item.kind == static_cast<uint8_t>(GRIDITEM_GROUND_ARMOR) && (item.hp & 1u) == 0)
				return PlantingReason::PLANTING_NOT_HERE;
			if (item.kind == static_cast<uint8_t>(GRIDITEM_CRATER))
				return PlantingReason::PLANTING_NOT_ON_CRATER;
			if (item.kind == static_cast<uint8_t>(GRIDITEM_SCARY_POT))
				return PlantingReason::PLANTING_NOT_HERE;
			if (item.kind == static_cast<uint8_t>(GRIDITEM_GRAVESTONE))
				grave = &item;
		}

		// Scan plants at (c, r) and left-adjacent uncompressed Cob Cannon footprint.
		const RelaySyncV2::ReplicaPlant* underPlant = nullptr;
		const RelaySyncV2::ReplicaPlant* normalPlant = nullptr;
		const RelaySyncV2::ReplicaPlant* pumpkinPlant = nullptr;
		const RelaySyncV2::ReplicaPlant* flyingPlant = nullptr;
		for (const auto& [_, p] : rep.Plants())
		{
			if (p.hp <= 0 || (p.visualFlags & RelaySyncV2::PlantVisualSquished) != 0)
				continue;
			const bool coversHere = (p.col == c && p.row == r) ||
				(!isCompressedCob && p.seedType == static_cast<uint8_t>(SEED_COBCANNON) &&
					p.row == r && p.col + 1 == c);
			if (!coversHere)
				continue;
			const auto pSeed = static_cast<SeedType>(p.seedType);
			if (Plant::IsFlying(pSeed))
				flyingPlant = &p;
			else if (p.layer == 0)
				underPlant = &p;
			else if (p.layer == 2)
				pumpkinPlant = &p;
			else
				normalPlant = &p;
		}

		if (s == SEED_GRAVEBUSTER)
		{
			if (normalPlant)
				return PlantingReason::PLANTING_NOT_HERE;
			if (!grave)
				return PlantingReason::PLANTING_ONLY_ON_GRAVES;
			return PlantingReason::PLANTING_OK;
		}
		if (s == SEED_INSTANT_COFFEE)
		{
			return flyingPlant ? PlantingReason::PLANTING_NOT_HERE : PlantingReason::PLANTING_OK;
		}
		if (grave)
		{
			return Plant::IsFlying(s) ? PlantingReason::PLANTING_OK : PlantingReason::PLANTING_NOT_ON_GRAVE;
		}

		const bool hasLilypad = underPlant && underPlant->seedType == static_cast<uint8_t>(SEED_LILYPAD);
		const bool hasFlowerPot = underPlant && underPlant->seedType == static_cast<uint8_t>(SEED_FLOWERPOT);
		const bool poolSq = isPoolSquare(c, r);
		const bool isIceSq = poolSq && hasFrozenPool;

		if (Weather::ForbiddenAquatic(s, isIceSq, hasFlowerPot))
			return PlantingReason::PLANTING_NOT_HERE;
		if (Weather::NeedsPot(s, isIceSq, hasFlowerPot))
			return PlantingReason::PLANTING_NEEDS_POT;

		if (s == SEED_LILYPAD || s == SEED_TANGLEKELP || s == SEED_SEASHROOM)
		{
			if (!poolSq && !(isIceSq && hasFlowerPot && s != SEED_LILYPAD))
				return PlantingReason::PLANTING_ONLY_IN_POOL;
			return (normalPlant || (underPlant && !isIceSq))
				? PlantingReason::PLANTING_NOT_HERE : PlantingReason::PLANTING_OK;
		}
		if (Plant::IsFlying(s))
			return flyingPlant ? PlantingReason::PLANTING_NOT_HERE : PlantingReason::PLANTING_OK;
		if (s == SEED_SPIKEWEED || s == SEED_SPIKEROCK)
		{
			if (poolSq || hasRoof || underPlant)
				return PlantingReason::PLANTING_NEEDS_GROUND;
		}
		if (poolSq && !onTrack && !hasLilypad && s != SEED_SOLAR_SAGE && s != SEED_CATTAIL)
		{
			if (!normalPlant || normalPlant->seedType != static_cast<uint8_t>(SEED_CATTAIL) || s != SEED_PUMPKINSHELL)
				return PlantingReason::PLANTING_NOT_ON_WATER;
		}
		if (s == SEED_FLOWERPOT)
			return (normalPlant || underPlant || pumpkinPlant) ? PlantingReason::PLANTING_NOT_HERE : PlantingReason::PLANTING_OK;
		if (hasRoof && !hasFlowerPot)
			return PlantingReason::PLANTING_NEEDS_POT;
		if (s == SEED_PUMPKINSHELL)
		{
			if (normalPlant && normalPlant->seedType == static_cast<uint8_t>(SEED_COBCANNON))
				return PlantingReason::PLANTING_NOT_HERE;
			if (!pumpkinPlant)
				return PlantingReason::PLANTING_OK;
			// Defer damaged pumpkin (< 2/3 HP) to 1P for Wall-nut First Aid check.
			if (pumpkinPlant->maxHp > 0 && pumpkinPlant->hp < pumpkinPlant->maxHp * 2 / 3)
				return PlantingReason::PLANTING_OK;
			return PlantingReason::PLANTING_NOT_HERE;
		}
		if (hasLilypad && s == SEED_POTATOMINE)
			return PlantingReason::PLANTING_ONLY_ON_GROUND;
		if (underPlant && underPlant->seedType == static_cast<uint8_t>(SEED_IMITATER))
			return PlantingReason::PLANTING_NOT_HERE;
		if (s == SEED_COBCANNON)
		{
			if (normalPlant || pumpkinPlant)
				return PlantingReason::PLANTING_NOT_HERE;
			if (!checkCobFootprint || isCompressedCob)
				return PlantingReason::PLANTING_OK;
			const auto rightReason = self(self, c + 1, r, s, false);
			if (rightReason != PlantingReason::PLANTING_OK)
				return rightReason;
			bool rightHasPot = false;
			for (const auto& [_, p] : rep.Plants())
			{
				if (p.hp > 0 && (p.visualFlags & RelaySyncV2::PlantVisualSquished) == 0 &&
					p.col == c + 1 && p.row == r && p.layer == 0 &&
					p.seedType == static_cast<uint8_t>(SEED_FLOWERPOT))
				{
					rightHasPot = true;
					break;
				}
			}
			return hasFlowerPot == rightHasPot ? PlantingReason::PLANTING_OK : PlantingReason::PLANTING_NOT_HERE;
		}
		if (normalPlant)
		{
			if (s == SEED_GOLD_MAGNET && normalPlant->seedType == static_cast<uint8_t>(SEED_MAGNETSHROOM))
				return PlantingReason::PLANTING_OK;
			if (Plant::IsUpgrade(s))
				return PlantingReason::PLANTING_NEEDS_UPGRADE;
			// Defer damaged Wall-nut / Tall-nut (< 2/3 HP) to 1P for Wall-nut First Aid check.
			if ((s == SEED_WALLNUT || s == SEED_TALLNUT) &&
				normalPlant->seedType == static_cast<uint8_t>(s) &&
				normalPlant->maxHp > 0 && normalPlant->hp < normalPlant->maxHp * 2 / 3)
				return PlantingReason::PLANTING_OK;
			return PlantingReason::PLANTING_NOT_HERE;
		}
		return PlantingReason::PLANTING_OK;
	};

	return checkCell(checkCell, col, row, seed, true);
}

std::string_view RelayClient::SpectatorDisplayName() const
{
	return mState->spectator.displayName;
}

uint64_t RelayClient::SpectatorDisplayMember() const
{
	return mState->spectator.displayPeerId;
}

std::span<const RelayClient::Teammate> RelayClient::Teammates() const
{
	return mState->teammates;
}

uint8_t RelayClient::SunGiftWaitSeconds() const
{
	return mState->SunGiftWaitSeconds(SDL_GetTicks());
}

std::string RelayClient::SunGiftLabel(LawnApp& app, int wait, std::string ready)
{
	if (wait == 255)
		return app.GetString("RELAY_GIFT_PENDING", "Sending...");
	if (wait)
		return std::vformat(app.GetString("RELAY_GIFT_WAIT", "Wait {}s"), std::make_format_args(wait));
	return ready;
}

bool RelayClient::CanGiftSun(const Board& board, int seat, int sender) const
{
	return !mState->room.observerSeat && !BlocksBattle() &&
		!SunGiftWaitSeconds() &&
		(sender == 0 || (sender == 1 && board.IsCoopHost())) &&
		board.SunBalance(sender) - ReservedSun(sender) >= SunGiftCost &&
		std::any_of(mState->teammates.begin(), mState->teammates.end(),
			[seat](const Teammate& teammate) { return teammate.seat == seat && teammate.online; });
}

bool RelayClient::GiftSun(Board& board, int seat, int sender)
{
	if (!CanGiftSun(board, seat, sender))
		return false;
	const auto id = mState->nextRequest++;
	auto line = mState->BattleLine(std::format("GIFT {} {}", id, seat));
	const auto request = mState->pending.emplace(id, State::Request{std::move(line), std::nullopt, SunGiftCost, -1, false, sender}).first;
	mState->Queue(request->second.line);
	return true;
}

void RelayClient::ShareColonySun()
{
	auto& state = *mState;
	const auto id = state.nextRequest;
	// Each seat can receive one drop with an ID reserved by this request.
	state.nextRequest += state.room.capacity;
	auto line = state.BattleLine(std::format("COLONYSUN {}", id));
	const auto request = state.pending.emplace(id, State::Request{std::move(line), std::nullopt}).first;
	if (IsRoomConnected() && !state.replayAfter)
		state.Queue(request->second.line);
}

void RelayClient::ShareIceShroomCast(const IceShroomCast& theCast)
{
	auto& state = *mState;
	const auto id = state.nextRequest++;
	auto line = state.BattleLine(std::format("ICECAST {} {} {} {}", id,
		theCast.mDamageBonusPercent, theCast.mFlatDamage, static_cast<int>(theCast.mAftershock)));
	const auto request = state.pending.emplace(id, State::Request{std::move(line), std::nullopt}).first;
	if (IsRoomConnected() && !state.replayAfter)
		state.Queue(request->second.line);
}

static RelayCoop::GiftQuote SpectatorGiftQuote(const SeedPacket& packet, bool prep)
{
	return {packet.mCoopSlotVersion, packet.mPacketType, packet.mImitaterType,
		packet.PlantingCost(false) + (prep ? 0 : RelayClient::PlantGiftFee)};
}

void RelayClient::BeginSpectatorGift(const SeedPacket& packet)
{
	mState->spectatorGift = SpectatorGiftQuote(packet, IsInScorePrep());
}

bool RelayClient::MatchesSpectatorGift(const SeedPacket& packet) const
{
	return mState->spectatorGift == SpectatorGiftQuote(packet, IsInScorePrep());
}

bool RelayClient::CanGiftPlant(Board& board, int seat, int spectatorSlot, int sender) const
{
	if (BlocksBattle() || !mState->room.cardGiftSeats ||
		seat <= 0 || seat > mState->room.capacity ||
		(*mState->room.cardGiftSeats & (1U << (seat - 1))) == 0 ||
		!std::any_of(mState->teammates.begin(), mState->teammates.end(),
			[seat](const Teammate& teammate) { return teammate.seat == seat && teammate.online; }))
		return false;

	if (IsInScorePrep() && (!mState->room.cardHexSeats || mState->room.self < 1 ||
		!(*mState->room.cardHexSeats & (1U << (seat - 1))) ||
		!(*mState->room.cardHexSeats & (1U << (mState->room.self - 1))))) return false;
	const auto& cursor = *board.mCursorObject;
	const bool fromSlot = spectatorSlot >= 0;
	if (sender == 1)
	{
		if (!board.IsCoopHost() || !fromSlot || board.mPaused)
			return false;
	}
	else if (sender != 0)
		return false;
	else if (fromSlot ? (!SpectatorTarget() || GetSpectatorStatus() != SpectatorStatus::Watching ||
		board.mPaused)
		: (SpectatorTarget() || cursor.mCursorType != CursorType::CURSOR_TYPE_PLANT_FROM_BANK))
		return false;

	const int slot = fromSlot ? spectatorSlot : cursor.mSeedBankIndex;
	if (slot < 0 || slot >= board.mSeedBank->mNumPackets)
		return false;
	if (board.IsCoopHost() && RelayCoop::SlotOwner(slot) != (sender == 1 ? RelayCoop::Role::P2 : RelayCoop::Role::P1))
		return false;
	const auto& packet = board.mSeedBank->mSeedPackets[slot];
	const auto target = packet.mPacketType == SEED_IMITATER ? packet.mImitaterType : packet.mPacketType;
	if (!IsImitaterTarget(target) || (target >= SEED_EXT_FIRST && !ExtensionPlants::Available(target)))
		return false;
	if (fromSlot && (!packet.mActive || packet.mPacketType == SEED_NONE || packet.mSlotMachineCountDown > 0 ||
		(board.IsCoopHost() && (packet.mCharges <= 0 || packet.mSlotMachineFlipTicks > 0))))
		return false;
	const int cost = SpectatorGiftQuote(packet, IsInScorePrep()).total;
	return board.SunBalance(sender) - ReservedSun(sender) >= cost;
}

bool RelayClient::GiftPlant(Board& board, int seat, int spectatorSlot, int sender)
{
	if (!CanGiftPlant(board, seat, spectatorSlot, sender))
		return false;
	const bool fromSlot = spectatorSlot >= 0;
	const int slot = fromSlot ? spectatorSlot : board.mCursorObject->mSeedBankIndex;
	auto& packet = board.mSeedBank->mSeedPackets[slot];
	const SeedType seed = packet.mPacketType;
	const SeedType imitater = packet.mImitaterType;
	const int cost = packet.PlantingCost(false) + PlantGiftFee;
	const auto id = mState->nextRequest++;
	const SeedType targetSeed = seed == SEED_IMITATER ? imitater : seed;
	const int targetStars = board.CoopStarLevel(targetSeed, sender);
	const auto hexSeats = mState->room.cardHexSeats.value_or(0);
	const bool hex = (hexSeats & (1U << (seat - 1))) && mState->room.self > 0 &&
		(hexSeats & (1U << (mState->room.self - 1)));
	const int slotDamage = hex ? packet.GetRelaySlotMachineBonus().damagePercent : 0;
	const int chosen = board.ChosenSlotBonusPercent(slot);
	// The gross quote is unchanged. The service rejects a waiver that arrives after prep.
	const int waiver = IsInScorePrep() ? PlantGiftFee : 0;
	if (waiver && !hex) return false;
	const auto command = hex ? std::format("GIFTCARDHEX {} {} {} {} {} {} {} {} {} {}", id, seat, static_cast<int>(seed),
		static_cast<int>(imitater), cost, targetStars,
		seed == SEED_IMITATER ? std::to_string(board.CoopStarLevel(SEED_IMITATER, sender)) : "-",
		slotDamage, chosen, waiver)
		: seed == SEED_IMITATER
			? std::format("GIFTCARD {} {} {} {} {} {} {}", id, seat, static_cast<int>(seed), static_cast<int>(imitater),
				cost, targetStars, board.CoopStarLevel(SEED_IMITATER, sender))
			: std::format("GIFTCARD {} {} {} {} {} {}", id, seat, static_cast<int>(seed), static_cast<int>(imitater), cost, targetStars);
	const auto line = mState->BattleLine(command);
	const auto request = mState->pending.emplace(id,
		State::Request{line, std::nullopt, cost - waiver, slot, false, sender}).first;
	mState->Queue(request->second.line);
	// The picked packet stays inactive until the service accepts or rejects the gift.
	if (fromSlot)
		packet.Deactivate();
	else
		board.ClearCursor();
	return true;
}

int RelayClient::ReservedSun(int sender) const
{
	int reserved = 0;
	for (const auto& [_, request] : mState->pending)
		if (sender < 0 || request.giftSender == sender)
			reserved += request.reservedSun;
	return reserved;
}

bool RelayClient::HandleShortcut(Board& board, int key)
{
	const auto shortcut = std::find(GiftShortcutKeys.begin(), GiftShortcutKeys.end(), key);
	if (shortcut != GiftShortcutKeys.end())
	{
		const auto index = static_cast<size_t>(shortcut - GiftShortcutKeys.begin());
		if (index < mState->teammates.size())
			GiftSun(board, mState->teammates[index].seat);
		return true;
	}
	if (key != KEYCODE_F11 || !mState->testKeys)
		return false;
	if (!BlocksBattle())
	{
		if (auto* zombie = board.AddZombieInRow(ZOMBIE_PAIL, 2, Zombie::ZOMBIE_WAVE_DEBUG))
		{
			zombie->mPosX = static_cast<float>(BOARD_EDGE - 20);
			zombie->mX = BOARD_EDGE - 20;
			zombie->mBodyHealth = 120;
			zombie->TakeHelmDamage(zombie->mHelmHealth - 12, 0);
			zombie->CheckForBoardEdge();
		}
	}
	return true;
}

int RelayClient::Seat() const
{
	return mState->seat;
}

size_t RelayClient::RoomLineLimit(std::string_view line)
{
	if (line.starts_with("EXTENSIONS "))
		return 11 + 21 * ExtensionPlants::MaxFingerprints;
	if (line.starts_with("ROOM_STATE ") ||
		line.starts_with("RESTORE_BUILD ") ||
		line.starts_with("ERR EXTENSIONS_MISSING ") ||
		line.starts_with("PERSONAL_CORRUPTIONS ") ||
		line.starts_with("HELD_AUGMENTS "))
		return 65536;
	return 1024;
}

bool RelayClient::IsObserverEnemyHexVoteActive(const RoomMember* watchedMember,
	uint64_t now, uint64_t* outConfirmUntil) const
{
	if (outConfirmUntil)
		*outConfirmUntil = 0;
	const auto& vote = mState->room.enemyHexVote;
	if (vote.candidates[0] < 0)
		return false;
	if (vote.selected < 0)
		return true;
	// Players already entered loadout selection (e.g. observer joined mid-Choosing after vote settled).
	if (watchedMember && watchedMember->loadoutSlots > 0)
		return false;
	// Match active player's 1000ms post-settlement reveal window (SeedChooserScreen.cpp:3207-3209).
	constexpr uint64_t kRevealWindowMs = 1000;
	const uint64_t confirmUntil = mState->enemyHexVoteSettledAt ? (mState->enemyHexVoteSettledAt + kRevealWindowMs) : 0;
	if (outConfirmUntil)
		*outConfirmUntil = confirmUntil;
	return confirmUntil != 0 && now < confirmUntil;
}

bool RelayClient::RunObserverEnemyHexVoteExitSelfTest(std::string& outError)
{
	auto fail = [&](std::string msg) {
		outError = std::move(msg);
		return false;
	};
	auto state = std::make_unique<State>();
	state->roomMode = true;
	state->joined = true;
	state->joinedBefore = true;
	state->localExtensions.emplace();
	state->expectedRoom = "OBSV01";
	state->room.id = "OBSV01";
	RelayClient client(std::move(state));

	auto feed = [&](std::initializer_list<const char*> lines, uint64_t now) -> bool {
		for (const char* line : lines)
		{
			std::string_view failure = "invalid_room_line";
			if (!client.mState->HandleRoomLine(nullptr, line, now, failure))
			{
				outError = std::string("Rejected line [") + line + "] (" + std::string(failure) + ")";
				return false;
			}
		}
		return true;
	};

	// 1) Active enemy hex vote in Choosing phase ('C') for external observer (observerSeat == 1).
	const uint64_t tVoteStart = 10000;
	if (!feed({
			"EXTENSIONS",
			"WATCH_SELF 1",
			"MEMBER 1 101 1 1 0 5031 TROPHY 0 SEAT_MODIFIERS 1 1 0 0",
			"MEMBER 2 102 1 1 1 5032 TROPHY 0 SEAT_MODIFIERS 1 1 0 0",
			"MEMBER 3 103 1 1 2 5033 TROPHY 0 SEAT_MODIFIERS 1 1 0 0",
			"ROOM C 7 3 1 27015 0 0 1 0 0 726f6f6d OBSV01 - R",
			"ALLOW_SPECTATE 1",
			"GAME_MODE 0",
			"STAGE 7 2 7 2 6 0 3 10 0 0 0 0 1 - 0.0000 8000 12000 1500 500 0 0",
			"ENEMY_HEX_NODE 7 1 1",
			"ENEMY_HEX_VOTE_START 7 2 1 forced_march reinforced_plating 15000 12000 PLAYERS 101:0 102:0",
			"ENEMY_HEX_VOTE_UPDATE 7 1:forced_march 2:forced_march",
			"STATE 0 0 R 0 111",
		}, tVoteStart))
		return fail("Failed to ingest active enemy hex vote snapshot: " + outError);
	const auto* watched = client.GetRoom().members.empty() ? nullptr : &client.GetRoom().members[0];
	if (!watched || !client.IsObserverEnemyHexVoteActive(watched, tVoteStart))
		return fail("Active enemy hex vote should remain visible while selected < 0");

	// 2) All players vote & countdown hits 0 -> ENEMY_HEX_VOTE_RESULT arrives at tSettle.
	const uint64_t tSettle = 22000;
	if (!feed({
			"EXTENSIONS",
			"WATCH_SELF 1",
			"MEMBER 1 101 1 1 0 5031 TROPHY 0 SEAT_MODIFIERS 1 1 0 0",
			"MEMBER 2 102 1 1 1 5032 TROPHY 0 SEAT_MODIFIERS 1 1 0 0",
			"MEMBER 3 103 1 1 2 5033 TROPHY 0 SEAT_MODIFIERS 1 1 0 0",
			"ROOM C 7 3 1 27015 0 0 1 0 0 726f6f6d OBSV01 - R",
			"ENEMY_HEX_NODE 7 1 1",
			"ENEMY_HEX_VOTE_START 7 2 1 forced_march reinforced_plating 15000 0 PLAYERS 101:0 102:0 103:0",
			"ENEMY_HEX_VOTE_UPDATE 7 1:forced_march 2:forced_march 3:forced_march",
			"ENEMY_HEX_VOTE_RESULT 7 forced_march forced_march",
			"ACTIVE_ENEMY_HEXES 7 forced_march",
			"STATE 0 0 R 0 111",
		}, tSettle))
		return fail("Failed to ingest settled enemy hex vote snapshot");
	watched = &client.GetRoom().members[0];
	uint64_t confirmUntil = 0;
	if (!client.IsObserverEnemyHexVoteActive(watched, tSettle + 200, &confirmUntil) || confirmUntil != tSettle + 1000)
		return fail("Settled vote should stay visible during 1000ms reveal window");

	// 3) Server keeps resending settled ENEMY_HEX_* lines on subsequent SYNCs during Choosing ('C').
	//    settledAt MUST NOT be overwritten and reveal MUST auto-dismiss at tSettle + 1000ms!
	const uint64_t tAfterReveal = tSettle + 1050;
	if (!feed({
			"EXTENSIONS",
			"WATCH_SELF 1",
			"MEMBER 1 101 1 1 0 5031 TROPHY 0 SEAT_MODIFIERS 1 1 0 0",
			"MEMBER 2 102 1 1 1 5032 TROPHY 0 SEAT_MODIFIERS 1 1 0 0",
			"MEMBER 3 103 1 1 2 5033 TROPHY 0 SEAT_MODIFIERS 1 1 0 0",
			"ROOM C 7 3 1 27015 0 0 1 0 0 726f6f6d OBSV01 - R",
			"PLANT_PREVIEW 7 101 1 1 0 1 2",
			"ENEMY_HEX_NODE 7 1 1",
			"ENEMY_HEX_VOTE_START 7 2 1 forced_march reinforced_plating 15000 0 PLAYERS 101:0 102:0 103:0",
			"ENEMY_HEX_VOTE_UPDATE 7 1:forced_march 2:forced_march 3:forced_march",
			"ENEMY_HEX_VOTE_RESULT 7 forced_march forced_march",
			"ACTIVE_ENEMY_HEXES 7 forced_march",
			"STATE 0 0 R 0 111",
		}, tAfterReveal))
		return fail("Failed to ingest post-reveal plant draft SYNC");
	watched = &client.GetRoom().members[0];
	if (client.mState->enemyHexVoteSettledAt != tSettle)
		return fail("Repeated ENEMY_HEX_VOTE_RESULT overwrote original settledAt timestamp");
	if (client.IsObserverEnemyHexVoteActive(watched, tAfterReveal))
		return fail("Observer remained stuck on enemy hex vote overlay after 1000ms reveal window");
	if (watched->plantDraftCandidates.size() != 3)
		return fail("Post-vote plant draft candidates were not visible after vote dismissed");

	// 4) Player moves to Seed Chooser (LOADOUT) -> even during reveal window, loadoutSlots > 0 dismisses vote immediately.
	if (!feed({
			"EXTENSIONS",
			"WATCH_SELF 1",
			"MEMBER 1 101 1 1 0 5031 LOADOUT 8 0,1,2 0,49,1,49 0 TROPHY 0 SEAT_MODIFIERS 1 1 0 0",
			"MEMBER 2 102 1 1 1 5032 TROPHY 0 SEAT_MODIFIERS 1 1 0 0",
			"MEMBER 3 103 1 1 2 5033 TROPHY 0 SEAT_MODIFIERS 1 1 0 0",
			"ROOM C 7 3 1 27015 0 0 1 0 0 726f6f6d OBSV01 - R",
			"ENEMY_HEX_NODE 7 1 1",
			"ENEMY_HEX_VOTE_START 7 2 1 forced_march reinforced_plating 15000 0 PLAYERS 101:0 102:0 103:0",
			"ENEMY_HEX_VOTE_RESULT 7 forced_march forced_march",
			"STATE 0 0 R 0 111",
		}, tSettle + 300))
		return fail("Failed to ingest loadout SYNC");
	watched = &client.GetRoom().members[0];
	if (watched->loadoutSlots != 8 || client.IsObserverEnemyHexVoteActive(watched, tSettle + 300))
		return fail("Observer did not immediately show loadout once loadoutSlots > 0");

	// 5) Transition to Playing ('P') clears Choosing overlay cleanly.
	if (!feed({
			"EXTENSIONS",
			"WATCH_SELF 1",
			"MEMBER 1 101 1 1 0 5031 TROPHY 0 SEAT_MODIFIERS 1 1 0 0",
			"ROOM P 7 3 1 27015 0 0 1 0 0 726f6f6d OBSV01 - R",
			"STATE 0 0 R 0 111",
		}, tAfterReveal + 5000))
		return fail("Failed to ingest Playing phase SYNC");
	if (client.GetRoom().phase != 'P')
		return fail("Observer did not enter Playing phase 'P'");

	// Full 1P room, observer has the original seven slots. Repeat for reconnect.
	const auto savedVersions = ExtensionPlants::roomVersions;
	client.mState->localExtensions->assign(7, 1);
	for (int attempt = 0; attempt < 2; ++attempt)
	{
		client.mState->puppeteer = {};
		if (!feed({
			"EXTENSIONS 1 1 1 1 1 1 1 9",
			"WATCH_SELF 1",
			"MEMBER 1 101 1 1 0 5031 TROPHY 0 SEAT_MODIFIERS 1 1 0 0",
			"ROOM P 7 3 1 27015 0 0 1 0 0 726f6f6d OBSV01 - R",
			"STAGE 7 2 7 2 6 0 3 10 0 0 0 0 1 - 0.0000 8000 12000 1500 500 0 0",
			"PUPPETEER 7 1 1 1 1 13500 2700",
			"STATE 0 0 R 0 111",
		}, tAfterReveal + 6000 + attempt))
			return false;
		RelaySyncV2::ReplicaZombie replica{};
		for (auto type : {ZOMBIE_PUPPETEER, ZOMBIE_PUPPET})
		{
			replica.kind = type;
			if (client.mState->puppeteer.status != 1 || !client.GetRoom().observerSeat ||
				replica.BodyType() != REANIM_ZOMBIE)
				return fail("Missing slot 7 observer did not reach the native placeholder");
		}
	}
	ExtensionPlants::roomVersions = savedVersions;
	std::string_view reason;
	if (!client.mState->HandleRoomLine(nullptr, "EXTENSIONS 1 1 1 1 1 1 1 9", 32000, reason) ||
		client.mState->HandleRoomLine(nullptr, "ROOM P 7 3 1 27015 0 1 1 0 0 726f6f6d OBSV01 - R", 32000, reason))
		return fail("A player without slot 7 must be rejected at ROOM");
	client.mState->localExtensions->push_back(8);
	if (client.mState->HandleRoomLine(nullptr, "EXTENSIONS 1 1 1 1 1 1 1 9", 32000, reason))
		return fail("Observer accepted a conflicting nonzero slot 7 fingerprint");

	return true;
}

bool RelayClient::RunObserverLobbyStartSelfTest(LawnApp& app, Board& board, std::string& outError)
{
	auto fail = [&](std::string msg) {
		outError = std::move(msg);
		return false;
	};
	auto state = std::make_unique<State>();
	state->roomMode = true;
	state->joined = true;
	state->expectedRoom = "TEST01";
	state->localExtensions.emplace();
	state->room.id = "TEST01";
	state->room.port = 27015;
	state->room.observerSeat = 1;
	state->room.self = 0;
	state->room.capacity = 2;
	state->room.allowSpectate = true;
	RelayClient client(std::move(state));

	const uint64_t t0 = SDL_GetTicks();
	auto feed = [&](std::initializer_list<const char*> lines, uint64_t now) -> bool {
		for (const char* line : lines)
		{
			std::string_view failure = "invalid_room_line";
			if (!client.mState->HandleRoomLine(nullptr, std::string(line), now, failure))
			{
				outError = std::string("HandleRoomLine rejected (") + std::string(failure) + "): " + line;
				return false;
			}
		}
		return true;
	};

	// 1) Waiting -> Loading (L): observer SYNC carries STAGE (lightning_night), HELD_AUGMENTS, STATE (seat 0).
	if (!feed({
		"EXTENSIONS",
		"WATCH_SELF 1",
		"MEMBER 1 101 1 1 0 486f7374 TROPHY 0 SEAT_MODIFIERS 1 1 0 0",
		"ROOM L 1 2 1 27015 0 0 1 0 0 726f6f6d TEST01 - R",
		"ALLOW_SPECTATE 1",
		"GAME_MODE 0",
		"STAGE 1 1 7 1 5 1 1 20 0 0 0 4 1 lightning_night 0.0000 8000 12000 1500 500 0 0",
		"HELD_AUGMENTS 1 101",
		"STATE 0 0 R 0 1---",
		"OK",
	}, t0))
		return false;

	if (!client.mState->hasRoomSnapshot || client.mState->room.phase != 'L')
		return fail("Loading SYNC did not stabilize room snapshot");
	if (client.mState->room.stage.activeMutatorId != std::optional<std::string>("lightning_night"))
		return fail("Loading SYNC did not parse lightning_night mutator");

	// Auto-select Seat 1 on entry; GetSpectatorStatus must NOT falsely report Reconnecting!
	client.AutoWatchTeammate(app);
	if (client.SpectatorTarget() != 1)
		return fail("AutoWatchTeammate failed to select Seat 1 in Loading");
	{
		RelaySyncV2::CursorSubV2 sub{};
		if (!client.mState->spectator.syncV2Replica.PollDebouncedCursorSub(t0 + 100, sub) || sub.target_seat != 1)
			return fail("PollDebouncedCursorSub failed to commit Seat 1 watch target");
	}
	if (client.GetSpectatorStatus() != SpectatorStatus::Waiting)
		return fail("Observer waiting for first frame falsely reported non-Waiting status");
	// Transient !hasRoomSnapshot must also return Waiting, NOT Reconnecting.
	client.mState->hasRoomSnapshot = false;
	if (client.GetSpectatorStatus() != SpectatorStatus::Waiting)
		return fail("!hasRoomSnapshot falsely reported Reconnecting instead of Waiting");
	client.mState->hasRoomSnapshot = true;
	// Only real offline host reports Reconnecting.
	client.mState->room.members[0].online = false;
	if (client.GetSpectatorStatus() != SpectatorStatus::Reconnecting)
		return fail("Offline watched host must report Reconnecting");
	client.mState->room.members[0].online = true;

	// LAN SPECTATE token + demand MUST be accepted during Loading & Choosing (not dropped by !TeammatePhase).
	{
		std::string_view failure = "invalid_room_line";
		if (!client.mState->HandleRoomLine(nullptr, "SPECTATE 0123456789abcdef0123456789abcdef 1 40000 lan", t0, failure))
			return fail("SPECTATE line rejected in Loading");
	}
	if (!client.mState->spectator.demand || client.mState->spectator.token.empty())
		return fail("SPECTATE token/demand ignored in Loading");

	// 2) Choosing (C): Plant Draft + Hex Draft + Loadout + STATE (seat 0) + real CaptureCoopRaw Mutator Reveal frame.
	const uint64_t t1 = SDL_GetTicks();
	if (!feed({
		"EXTENSIONS",
		"WATCH_SELF 1",
		"MEMBER 1 101 1 1 0 486f7374 LOADOUT 8 0,1,2 0,49,1,49 0 TROPHY 0 SEAT_MODIFIERS 1 1 0 0",
		"ROOM C 1 2 1 27015 0 0 1 0 0 726f6f6d TEST01 - R",
		"ALLOW_SPECTATE 1",
		"GAME_MODE 0",
		"STAGE 1 1 7 1 5 1 1 20 0 0 0 4 1 lightning_night 0.0000 8000 12000 1500 500 0 0",
		"PLANT_PREVIEW 1 101 1 4 0 1 2",
		"HELD_AUGMENTS 1 101",
		"AUGMENT 1 101 1 1 0 1 0 0 - haste power damage SLOTS 0 0:1:0:0:-:0 0:1:0:0:-:0 0:1:0:0:-:0",
		"STATE 0 0 R 0 1---",
		"OK",
	}, t1))
		return false;

	if (client.mState->room.phase != 'C' || client.mState->room.members[0].plantDraftCandidates.size() != 3 ||
		client.mState->room.members[0].loadoutCards.size() != 2 || client.mState->room.augments.empty())
		return fail("Choosing SYNC failed to populate observer draft/loadout state");

	// Capture a real CoopIntro v10 frame carrying Mutator Reveal animation state via CaptureCoopRaw -> EncodeCoopRaw.
	const auto savedScene = app.mGameScene;
	const auto savedMods = board.mStageModifiers;
	app.mGameScene = SCENE_LEVEL_INTRO;
	board.mBackground = BACKGROUND_2_NIGHT;
	board.mStageModifiers = Board::STAGE_MOD_FULL_POOL;
	auto savedCutScene = std::move(board.mCutScene);
	board.mCutScene = std::make_unique<CutScene>();
	board.mCutScene->mApp = &app;
	board.mCutScene->mBoard = &board;
	board.mCutScene->mMutatorRevealTicks = 60;
	const int expectedCard = board.mCutScene->MutatorRevealCard();
	const auto introSrc = RelaySpectatorView::CaptureCoopRaw(board, 1, 1, {});
	board.mCutScene = std::move(savedCutScene);
	board.mStageModifiers = savedMods;
	app.mGameScene = savedScene;
	const std::string introWire = RelaySpectatorView::EncodeCoopRaw(introSrc);
	if (introWire.empty())
		return fail("EncodeCoopRaw returned empty wire for real CaptureCoopRaw frame");
	{
		const std::lock_guard lock(client.mState->mSpectateMutex);
		if (!client.mState->AcceptSpectatorIntroLocked(introWire, t1))
			return fail("AcceptSpectatorIntroLocked rejected valid CoopIntro v10 frame");
	}
	const auto introView = client.SpectatorIntroFrames();
	if (!introView.curr || !introView.curr->intro ||
		introView.curr->intro->revealTick != 60 || introView.curr->intro->revealCard != static_cast<uint8_t>(expectedCard))
		return fail("Observer did not retain Mutator Reveal CoopIntro state");

	// 3) Playing (P): STATE + HELD_AUGMENTS stay healthy; CoopIntro during ReadySetPlant stays Watching without top-bar WAIT,
	//    while genuine 3.5s/5.0s silence transitions Waiting -> Unavailable with matching status messages;
	//    then first RS frame takes over cleanly and blocks late CoopIntro oscillation.
	const uint64_t t2 = SDL_GetTicks();
	if (!feed({
		"EXTENSIONS",
		"WATCH_SELF 1",
		"MEMBER 1 101 1 1 0 486f7374 TROPHY 0 SEAT_MODIFIERS 1 1 0 0",
		"ROOM P 1 2 1 27015 0 0 1 0 0 726f6f6d TEST01 - R",
		"ALLOW_SPECTATE 1",
		"GAME_MODE 0",
		"STAGE 1 1 7 1 5 1 1 20 0 0 0 4 1 lightning_night 0.0000 8000 12000 1500 500 0 0",
		"HELD_AUGMENTS 1 101",
		"STATE 1 0 R 0 1---",
		"OK",
	}, t2))
		return false;

	client.mState->spectator.lastFrameAt = SDL_GetTicks();
	if (client.GetSpectatorStatus() != SpectatorStatus::Watching)
		return fail("Observer in Playing with fresh CoopIntro did not stay Watching");
	if (CoopStageWidget::ShouldAppendObserverLiveStatus('P', SpectatorStatus::Watching, false, false, true) ||
		CoopStageWidget::ShouldAppendObserverLiveStatus('R', SpectatorStatus::Watching, false, false, true))
		return fail("Top status bar appended wait suffix during healthy CoopIntro transition");
	{
		const uint64_t nowStale = SDL_GetTicks();
		const uint64_t staleWait = (nowStale - 3600) ? (nowStale - 3600) : (nowStale - 3601);
		client.mState->spectator.lastFrameAt = staleWait;
		if (client.GetSpectatorStatus() != SpectatorStatus::Waiting)
			return fail("Observer did not transition to Waiting after 3.6s silence");
		if (!CoopStageWidget::ShouldAppendObserverLiveStatus('P', SpectatorStatus::Waiting, false, false, true) ||
			CoopStageWidget::FormatObserverStatusMessage(app, SpectatorStatus::Waiting) !=
				app.GetString("RELAY_SPECTATOR_WAIT", "Connecting to teammate view..."))
			return fail("Top status bar did not format Waiting message during 3.6s stall");
		const uint64_t staleUnavail = (nowStale - 5100) ? (nowStale - 5100) : (nowStale - 5101);
		client.mState->spectator.lastFrameAt = staleUnavail;
		if (client.GetSpectatorStatus() != SpectatorStatus::Unavailable)
			return fail("Observer did not transition to Unavailable after 5.1s silence");
		if (!CoopStageWidget::ShouldAppendObserverLiveStatus('P', SpectatorStatus::Unavailable, false, false, true) ||
			CoopStageWidget::FormatObserverStatusMessage(app, SpectatorStatus::Unavailable) !=
				app.GetString("RELAY_SPECTATOR_UNAVAILABLE", "Spectating is unavailable. Select a player to retry."))
			return fail("Top status bar did not format Unavailable message during 5.1s stall");
		client.mState->spectator.lastFrameAt = SDL_GetTicks();
	}

	RelaySyncV2::SyncFramePayloadV2 payload{};
	payload.env_hud.emplace().terrain.emplace().bg_type = static_cast<uint8_t>(BACKGROUND_2_NIGHT);
	std::vector<uint8_t> rsWire;
	if (RelaySyncV2::EncodeSingleFrame(true, false, 0, 0, 1, 1, 0, 30, payload, rsWire) != RelaySyncV2::DecodeError::Ok)
		return fail("Failed to encode test RS frame");
	RelaySyncV2::WireBatch batch;
	batch.push_back(std::move(rsWire));
	client.mState->ApplySpectatorBatch(batch, t2, false);
	if (!client.HasSyncV2SpectatorView())
		return fail("Observer did not activate SyncV2 view on first Playing RS frame");
	if (client.SpectatorIntroFrames().curr != nullptr)
		return fail("Battle RS handoff did not clear stale CoopIntro frame");
	if (client.GetSpectatorStatus() != SpectatorStatus::Watching)
		return fail("Observer did not reach Watching status after RS frame");

	// Late out-of-order CoopIntro packet during Playing must be discarded (no oscillation back to CoopIntro).
	{
		const std::lock_guard lock(client.mState->mSpectateMutex);
		if (!client.mState->AcceptSpectatorIntroLocked(introWire, SDL_GetTicks()))
			return fail("Late CoopIntro packet was not handled");
	}
	if (client.SpectatorIntroFrames().curr != nullptr || !client.HasSyncV2SpectatorView())
		return fail("Late CoopIntro packet oscillated/disrupted active SyncV2 battle view");

	return true;
}

bool RelayClient::RunSpectatorLockAndFilterSelfTest(LawnApp& app, Board& board, std::string& outError)
{
	auto fail = [&](std::string msg) {
		outError = std::move(msg);
		return false;
	};

	auto state = std::make_unique<State>();
	state->roomMode = true;
	state->joined = true;
	state->hasRoomSnapshot = true;
	state->expectedRoom = "SPEC01";
	state->localExtensions.emplace();
	state->match = 'R';
	state->room.id = "SPEC01";
	state->room.match = 1;
	state->room.port = 27015;
	state->room.phase = 'P';
	state->room.result = 'R';
	state->room.self = 2;
	state->room.observerSeat = 0;
	state->room.capacity = 2;
	state->room.allowSpectate = true;
	RoomMember m1{};
	m1.seat = 1; m1.id = 101; m1.online = true; m1.ready = true; m1.name = "Host";
	RoomMember m2{};
	m2.seat = 2; m2.id = 102; m2.online = true; m2.ready = true; m2.name = "Peer2";
	state->room.members = {std::move(m1), std::move(m2)};

	auto client = std::unique_ptr<RelayClient>(new RelayClient(std::move(state)));
	const uint64_t t0 = SDL_GetTicks();
	client->mState->RequestSpectatorTarget(1, 101, t0);
	{
		RelaySyncV2::CursorSubV2 sub{};
		if (!client->mState->spectator.syncV2Replica.PollDebouncedCursorSub(t0 + 100, sub) || sub.target_seat != 1)
			return fail("PollDebouncedCursorSub failed to commit Seat 1");
	}

	auto makeFrame = [](uint16_t epoch, uint32_t seq, uint32_t tick,
		const RelaySyncV2::EnvTerrainData& terrain,
		std::initializer_list<std::tuple<uint16_t, uint8_t, uint8_t, uint8_t>> plants,
		bool includeSlots) {
		RelaySyncV2::SyncFramePayloadV2 p{};
		auto& env = p.env_hud.emplace();
		env.core.emplace().sun = 200;
		env.terrain = terrain;
		if (includeSlots)
		{
			auto& sl = env.slots.emplace();
			sl.slot_count = 7;
			sl.slots = {
				RelaySyncV2::SeedSlotDelta{0, static_cast<uint8_t>(SEED_PEASHOOTER), static_cast<uint8_t>(SEED_NONE), 1, 0, 0, 750, 100, 0, 0, 2},
				RelaySyncV2::SeedSlotDelta{1, static_cast<uint8_t>(SEED_IMITATER), static_cast<uint8_t>(SEED_SUNFLOWER), 1, 0, 0, 750, 50, 0, 0, 1},
				RelaySyncV2::SeedSlotDelta{2, static_cast<uint8_t>(SEED_IMITATER), static_cast<uint8_t>(SEED_BEGHOULED_BUTTON_SHUFFLE), 1, 0, 0, 750, 50, 0, 0, 0},
				RelaySyncV2::SeedSlotDelta{3, static_cast<uint8_t>(SEED_BEGHOULED_BUTTON_SHUFFLE), static_cast<uint8_t>(SEED_NONE), 1, 0, 0, 0, 0, 0, 0, 0},
				RelaySyncV2::SeedSlotDelta{4, static_cast<uint8_t>(SEED_SLOT_MACHINE_SUN), static_cast<uint8_t>(SEED_NONE), 1, 0, 0, 0, 0, 0, 0, 0},
				RelaySyncV2::SeedSlotDelta{5, 74, static_cast<uint8_t>(SEED_NONE), 1, 0, 0, 0, 0, 0, 0, 0},
				RelaySyncV2::SeedSlotDelta{6, static_cast<uint8_t>(SEED_NONE), static_cast<uint8_t>(SEED_NONE), 0, 0, 0, 0, 0, 0, 0, 0},
			};
		}
		auto& ps = p.plants.emplace();
		for (const auto& [id, row, col, seed] : plants)
		{
			RelaySyncV2::PlantSpawn sp{};
			sp.plant_id = id;
			sp.row = row;
			sp.col = col;
			sp.layer = 1;
			sp.seed_type = seed;
			sp.imitater_type = static_cast<uint8_t>(SEED_NONE);
			sp.hp = 300;
			sp.max_hp = 300;
			ps.spawns.push_back(sp);
		}
		std::vector<uint8_t> wire;
		RelaySyncV2::EncodeSingleFrame(true, false, 0, 0, epoch, seq, 0, tick, p, wire);
		return wire;
	};

	// 1) Fog occlusion frame: col 1 clear, col 7 densely fogged, plus invalid 54..74 seed slots.
	RelaySyncV2::EnvTerrainData fogTerr{};
	fogTerr.bg_type = static_cast<uint8_t>(BACKGROUND_4_FOG);
	fogTerr.weather_kind = RelaySyncV2::WeatherFog;
	fogTerr.fog_left = 4;
	fogTerr.fog_offset_q4 = 0;
	for (int col = 0; col < MAX_GRID_SIZE_X; ++col)
		for (int row = 0; row <= MAX_GRID_SIZE_Y; ++row)
			fogTerr.fog_alpha[col * 7 + row] = col >= 5 ? 255 : 0;

	{
		RelaySyncV2::WireBatch batch;
		batch.push_back(makeFrame(1, 1, 100, fogTerr,
			{{1, 2, 1, static_cast<uint8_t>(SEED_PEASHOOTER)}, {2, 2, 7, static_cast<uint8_t>(SEED_SUNFLOWER)}}, true));
		client->mState->ApplySpectatorBatch(batch, t0 + 120, false);
	}
	if (!client->HasSyncV2SpectatorView() || client->SyncV2SpectatorPlantStatuses().size() != 2)
		return fail("Failed to populate SyncV2 spectator view with 2 plants");

	struct ScopedAppBind
	{
		LawnApp& app;
		std::unique_ptr<RelayClient> savedRelay;
		GameScenes savedScene;
		::GameMode savedMode;
		uint64_t savedMatchId;
		ScopedAppBind(LawnApp& a, std::unique_ptr<RelayClient> next)
			: app(a), savedRelay(std::move(a.mRelay)), savedScene(a.mGameScene),
			  savedMode(a.mGameMode), savedMatchId(a.mRelayMatchId)
		{
			app.mRelay = std::move(next);
			app.mGameScene = SCENE_PLAYING;
			app.mGameMode = GAMEMODE_ADVENTURE;
			app.mRelayMatchId = 1;
		}
		~ScopedAppBind()
		{
			app.mRelay = std::move(savedRelay);
			app.mGameScene = savedScene;
			app.mGameMode = savedMode;
			app.mRelayMatchId = savedMatchId;
		}
	} bind(app, std::move(client));

	// P0-1 + P1-1 under active DrawSyncV2Spectator lock scope on the same thread:
	{
		const State::ActiveSpectateDrawLock drawLock(*app.mRelay->mState);
		if (app.mRelay->IsSyncV2SpectatorCellOccluded(1, 2, true))
			return fail("Fog clear cell (1,2) falsely reported occluded under draw lock");
		if (!app.mRelay->IsSyncV2SpectatorCellOccluded(7, 2, true))
			return fail("Fog dense cell (7,2) failed to report occluded under draw lock");
		// Exercise exact Board::Draw -> UpdatePlantInfoHover -> FilterBoardVisiblePlantEntries -> IsSyncV2SpectatorCellOccluded chain.
		board.UpdatePlantInfoHover(true, false);

		std::array<BattleHud::ElementReadout, 2> bossElems{};
		(void)app.mRelay->SyncV2SpectatorBossElements(bossElems);
		(void)app.mRelay->SpectatorIntroFrames();
		WeatherOverlaySystem::Kind resolvedKind = WeatherOverlaySystem::Kind::Clear;
		bool resolvedFrozen = false;
		if (!app.mRelay->ResolveSpectatorWeather(resolvedKind, resolvedFrozen) ||
			resolvedKind != WeatherOverlaySystem::Kind::Fog || resolvedFrozen)
			return fail("ResolveSpectatorWeather failed or deadlocked under draw lock");
		(void)app.mRelay->SyncV2SpectatorWeather();
		(void)app.mRelay->SyncV2SpectatorFrozenPool();
		(void)app.mRelay->ResolveCoopWeather(resolvedKind, resolvedFrozen);
		const auto topHud = app.mRelay->SyncV2SpectatorTopHudInfo();
		if (!topHud.valid || topHud.slotCount != 7)
			return fail("SyncV2SpectatorTopHudInfo failed or deadlocked under draw lock");

		const auto slots = app.mRelay->SyncV2SpectatorSeedSlots();
		if (slots.size() != 3)
			return fail("SyncV2SpectatorSeedSlots failed to filter non-plant 54..74 / SEED_NONE slots");
		if (slots[0].seed != SEED_PEASHOOTER || slots[0].imitater != SEED_NONE ||
			slots[1].seed != SEED_IMITATER || slots[1].imitater != SEED_SUNFLOWER ||
			slots[2].seed != SEED_IMITATER || slots[2].imitater != SEED_NONE)
			return fail("SyncV2SpectatorSeedSlots failed to sanitize imitater targets");
	}
	if (State::tActiveSpectateLockState != nullptr)
		return fail("ActiveSpectateDrawLock did not restore thread-local owner on exit");

	// 2) Lightning darkness occlusion frame: Plantern at (1,2) illuminates (1,2) while (7,2) stays occluded.
	RelaySyncV2::EnvTerrainData lightTerr{};
	lightTerr.bg_type = static_cast<uint8_t>(BACKGROUND_2_NIGHT);
	lightTerr.weather_kind = RelaySyncV2::WeatherLightning;
	lightTerr.dark_alpha = 230;
	{
		RelaySyncV2::WireBatch batch;
		batch.push_back(makeFrame(2, 1, 200, lightTerr,
			{{10, 2, 1, static_cast<uint8_t>(SEED_PLANTERN)}, {11, 2, 7, static_cast<uint8_t>(SEED_PEASHOOTER)}}, false));
		app.mRelay->mState->ApplySpectatorBatch(batch, t0 + 200, false);
	}
	{
		const State::ActiveSpectateDrawLock drawLock(*app.mRelay->mState);
		if (app.mRelay->IsSyncV2SpectatorCellOccluded(1, 2, true))
			return fail("Lightning Plantern-lit cell (1,2) falsely reported occluded under draw lock");
		if (!app.mRelay->IsSyncV2SpectatorCellOccluded(7, 2, true))
			return fail("Lightning dark cell (7,2) failed to report occluded under draw lock");
		board.UpdatePlantInfoHover(false, false);
	}
	// Outside the draw lock, normal lock acquisition must remain functional.
	if (!app.mRelay->IsSyncV2SpectatorCellOccluded(7, 2, true))
		return fail("IsSyncV2SpectatorCellOccluded failed outside draw lock");
	return true;
}

bool RelayClient::RunLanIntroToSyncV2UploadSelfTest(LawnApp& app, Board& board, std::string& outError)
{
	auto fail = [&](std::string msg) {
		outError = std::move(msg);
		return false;
	};
#ifndef _WIN32
	(void)app;
	(void)board;
	return true;
#else
	WSADATA wsa{};
	if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
		return fail("WSAStartup failed");

	SOCKET tcpListen = INVALID_SOCKET;
	SOCKET tcpAccepted = INVALID_SOCKET;
	SOCKET udpRecv = INVALID_SOCKET;
	const auto savedScene = app.mGameScene;
	const bool savedV2Publish = RelaySyncV2::IsSyncV2PublishEnabled();
	const bool savedV2Capture = RelaySyncV2::IsSyncV2CaptureActive();
	auto cleanup = [&]() {
		app.mGameScene = savedScene;
		RelaySyncV2::SetSyncV2PublishEnabled(savedV2Publish);
		RelaySyncV2::SetSyncV2CaptureActive(savedV2Capture);
		if (udpRecv != INVALID_SOCKET) closesocket(udpRecv);
		if (tcpAccepted != INVALID_SOCKET) closesocket(tcpAccepted);
		if (tcpListen != INVALID_SOCKET) closesocket(tcpListen);
		WSACleanup();
	};

	auto bindLoopback = [](int type, int proto, SOCKET& outSock, unsigned short& outPort) -> bool {
		outSock = ::socket(AF_INET, type, proto);
		if (outSock == INVALID_SOCKET) return false;
		sockaddr_in addr{};
		addr.sin_family = AF_INET;
		addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
		addr.sin_port = 0;
		if (bind(outSock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0)
			return false;
		int len = sizeof(addr);
		if (getsockname(outSock, reinterpret_cast<sockaddr*>(&addr), &len) != 0)
			return false;
		outPort = ntohs(addr.sin_port);
		return true;
	};

	unsigned short tcpPort = 0, udpPort = 0;
	if (!bindLoopback(SOCK_STREAM, IPPROTO_TCP, tcpListen, tcpPort) || listen(tcpListen, 1) != 0 ||
		!bindLoopback(SOCK_DGRAM, IPPROTO_UDP, udpRecv, udpPort))
	{
		cleanup();
		return fail("Failed to bind local loopback sockets");
	}
	u_long nb = 1;
	ioctlsocket(udpRecv, FIONBIO, &nb);
	ioctlsocket(tcpListen, FIONBIO, &nb);

	auto state = std::make_unique<State>();
	state->roomMode = true;
	state->expectedRoom = "TEST01";
	state->localExtensions = ExtensionPlants::Versions{};
	state->joined = true;
	state->hasRoomSnapshot = true;
	state->room.id = "TEST01";
	state->room.match = 1;
	state->room.phase = 'L';
	state->room.result = 'R';
	state->room.self = 1;
	state->room.host = 1;
	state->room.capacity = 2;
	state->room.port = tcpPort;
	state->room.allowSpectate = true;
	state->transport = MakeRelayTcpTransport("127.0.0.1", tcpPort);
	if (!state->transport || !state->transport->Start())
	{
		cleanup();
		return fail("Failed to start TcpRelayTransport on loopback");
	}
	std::array<char, 64> scratch{};
	for (int i = 0; i < 50 && tcpAccepted == INVALID_SOCKET; ++i)
	{
		tcpAccepted = accept(tcpListen, nullptr, nullptr);
		state->transport->Poll(scratch);
		if (tcpAccepted == INVALID_SOCKET) SDL_Delay(1);
	}
	for (int i = 0; i < 20; ++i)
		state->transport->Poll(scratch);
	if (tcpAccepted == INVALID_SOCKET || !state->transport->IsActive())
	{
		cleanup();
		return fail("Loopback TCP transport did not connect");
	}

	RelayClient client(std::move(state));
	const uint64_t t0 = SDL_GetTicks();
	const std::string tokenAHex = "0123456789abcdef0123456789abcdef";
	const std::string tokenBHex = "fedcba9876543210fedcba9876543210";
	auto hexToBytes = [](std::string_view hex) {
		std::string out;
		for (size_t i = 0; i + 1 < hex.size(); i += 2)
		{
			unsigned v = 0;
			std::from_chars(hex.data() + i, hex.data() + i + 2, v, 16);
			out.push_back(static_cast<char>(v));
		}
		return out;
	};
	const std::string tokenA = hexToBytes(tokenAHex);
	const std::string tokenB = hexToBytes(tokenBHex);

	auto feedLines = [&](std::initializer_list<std::string> lines, uint64_t now) -> bool {
		std::string_view failure = "invalid_room_line";
		for (const auto& line : lines)
		{
			if (!client.mState->HandleRoomLine(&board, line, now, failure))
			{
				outError = "HandleRoomLine failed (" + std::string(failure) + "): " + line;
				return false;
			}
		}
		return true;
	};

	// 1) Acquire LAN SPECTATE token + demand in Loading, then verify repeated ROOM L / ROOM C snapshots do NOT call ClearSpectator().
	if (!feedLines({std::format("SPECTATE {} 1 {} lan", tokenAHex, udpPort)}, t0))
	{
		cleanup();
		return false;
	}
	const uint32_t initialGen = client.mState->spectator.generation;
	const std::string roomL = std::format("ROOM L 1 2 1 {} 0 1 1 0 0 726f6f6d TEST01 - R", tcpPort);
	const std::string roomC = std::format("ROOM C 1 2 1 {} 0 1 1 0 0 726f6f6d TEST01 - R", tcpPort);
	for (const std::string& roomLine : {roomL, roomL, roomC, roomC})
	{
		if (!feedLines({
			"EXTENSIONS",
			"MEMBER 1 101 1 1 0 486f7374 TROPHY 0 SEAT_MODIFIERS 1 1 0 0",
			roomLine,
			"OK",
		}, SDL_GetTicks()))
		{
			cleanup();
			return false;
		}
		if (client.mState->spectator.token != tokenA || !client.mState->spectator.demand ||
			client.mState->spectator.generation != initialGen)
		{
			cleanup();
			return fail("ROOM L/C snapshot unexpectedly cleared LAN 1P spectator token/demand or bumped generation");
		}
	}

	struct ReceivedFrame
	{
		std::string token;
		uint32_t seq = 0;
		std::string firstPayload;
	};
	auto drainUdpFrames = [&](std::vector<ReceivedFrame>& out) {
		std::array<char, 1500> buf{};
		for (int i = 0; i < 64; ++i)
		{
			const int n = recv(udpRecv, buf.data(), static_cast<int>(buf.size()), 0);
			if (n <= 23) break;
			if (buf[0] != '\2') continue;
			const std::string tok(buf.data() + 1, 16);
			const uint32_t seq = SpectatorNumber(buf.data() + 17);
			const uint8_t idx = static_cast<uint8_t>(buf[21]);
			if (idx == 0)
				out.push_back({tok, seq, std::string(buf.data() + 23, static_cast<size_t>(n - 23))});
		}
	};

	// 2) Send 20 CoopIntro v10 frames in SCENE_LEVEL_INTRO -> expect UDP \2 sequences 1..20 with tokenA.
	app.mGameScene = SCENE_LEVEL_INTRO;
	RelaySyncV2::SetSyncV2PublishEnabled(true);
	std::vector<ReceivedFrame> introFrames;
	for (int i = 0; i < 20; ++i)
	{
		client.mState->spectator.nextIntroCaptureMs = 0;
		client.mState->PublishSpectator(board);
		for (int pump = 0; pump < 8 && !client.mState->spectator.upload.empty(); ++pump)
			client.mState->PumpLanSpectatorRawUpload();
		drainUdpFrames(introFrames);
	}
	if (introFrames.size() != 20)
	{
		cleanup();
		return fail("Expected 20 CoopIntro UDP frames, got " + std::to_string(introFrames.size()));
	}
	for (uint32_t i = 0; i < 20; ++i)
	{
		if (introFrames[i].token != tokenA || introFrames[i].seq != i + 1)
		{
			cleanup();
			return fail("CoopIntro frame " + std::to_string(i) + " had unexpected seq=" + std::to_string(introFrames[i].seq));
		}
	}

	// 3) Switch to SCENE_PLAYING -> first RS I-frame must continue monotonically at seq == 21.
	const std::string roomP = std::format("ROOM P 1 2 1 {} 0 1 1 0 0 726f6f6d TEST01 - R", tcpPort);
	if (!feedLines({
		"EXTENSIONS",
		"MEMBER 1 101 1 1 0 486f7374 TROPHY 0 SEAT_MODIFIERS 1 1 0 0",
		roomP,
		"OK",
	}, SDL_GetTicks()))
	{
		cleanup();
		return false;
	}
	app.mGameScene = SCENE_PLAYING;
	std::vector<ReceivedFrame> battleFrames;
	for (int attempt = 0; attempt < 100 && battleFrames.empty(); ++attempt)
	{
		client.mState->PublishSpectator(board);
		drainUdpFrames(battleFrames);
		if (battleFrames.empty()) SDL_Delay(2);
	}
	if (battleFrames.empty() || battleFrames[0].token != tokenA || battleFrames[0].seq != 21 ||
		battleFrames[0].firstPayload.size() < 2 ||
		battleFrames[0].firstPayload[0] != 'R' || battleFrames[0].firstPayload[1] != 'S')
	{
		cleanup();
		return fail("First SyncV2 RS I-frame did not continue at seq=21 (got count=" +
			std::to_string(battleFrames.size()) +
			(battleFrames.empty() ? "" : ", seq=" + std::to_string(battleFrames[0].seq)) + ")");
	}
	uint32_t expectedNextSeq = battleFrames.back().seq + 1;

	// 4) SendSyncV2CursorSub and SendSyncV2Nack must continue monotonically (22, 23).
	std::vector<ReceivedFrame> ctrlFrames;
	if (!client.mState->transport->SendSyncV2CursorSub(1, 1, 1, 1, 0) ||
		!client.mState->transport->SendSyncV2Nack(0, 1, 1))
	{
		cleanup();
		return fail("SendSyncV2CursorSub/SendSyncV2Nack failed on loopback");
	}
	drainUdpFrames(ctrlFrames);
	if (ctrlFrames.size() != 2 || ctrlFrames[0].seq != expectedNextSeq || ctrlFrames[1].seq != expectedNextSeq + 1)
	{
		cleanup();
		return fail("RC/RN control frames did not follow monotonic sequence");
	}
	expectedNextSeq += 2;

	// 5) Transient empty token followed by same tokenA must NOT reset sequence back to 1.
	client.mState->transport->SetSpectatorToken("");
	client.mState->transport->SetSpectatorToken(tokenA);
	ctrlFrames.clear();
	if (!client.mState->transport->SendSyncV2Nack(0, 1, 2))
	{
		cleanup();
		return fail("SendSyncV2Nack failed after same-token restore");
	}
	drainUdpFrames(ctrlFrames);
	if (ctrlFrames.size() != 1 || ctrlFrames[0].token != tokenA || ctrlFrames[0].seq != expectedNextSeq)
	{
		cleanup();
		return fail("Transient empty token + same tokenA reset upload sequence");
	}
	++expectedNextSeq;

	// 6) Transition to Finished defeat cutscene ('F' / 'D' + SCENE_ZOMBIES_WON):
	//    1P token & demand stay intact, artificial pendingTarget is cleared, and CoopIntro continues monotonically.
	client.mState->spectator.pendingTarget = 2;
	client.mState->spectator.pendingPeerId = 202;
	const std::string roomF = std::format("ROOM F 1 2 1 {} 0 1 1 0 0 726f6f6d TEST01 - D", tcpPort);
	if (!feedLines({
		"EXTENSIONS",
		"MEMBER 1 101 1 1 0 486f7374 TROPHY 0 SEAT_MODIFIERS 1 1 0 0",
		roomF,
		"OK",
	}, SDL_GetTicks()))
	{
		cleanup();
		return false;
	}
	if (client.mState->spectator.token != tokenA || !client.mState->spectator.demand ||
		client.mState->spectator.pendingTarget != 0)
	{
		cleanup();
		return fail("ROOM F defeat phase did not preserve 1P token/demand or clear pendingTarget");
	}
	app.mGameScene = SCENE_ZOMBIES_WON;
	client.mState->spectator.nextIntroCaptureMs = 0;
	std::vector<ReceivedFrame> defeatFrames;
	client.mState->PublishSpectator(board);
	for (int pump = 0; pump < 8 && !client.mState->spectator.upload.empty(); ++pump)
		client.mState->PumpLanSpectatorRawUpload();
	drainUdpFrames(defeatFrames);
	if (defeatFrames.size() != 1 || defeatFrames[0].token != tokenA || defeatFrames[0].seq != expectedNextSeq)
	{
		cleanup();
		return fail("SCENE_ZOMBIES_WON CoopIntro did not continue monotonically after RS");
	}

	// 7) Cross-stage brand-new tokenB resets upload sequence cleanly to 1.
	client.mState->transport->SetSpectatorToken(tokenB);
	ctrlFrames.clear();
	if (!client.mState->transport->SendSyncV2Nack(0, 1, 1))
	{
		cleanup();
		return fail("SendSyncV2Nack failed after switching to new tokenB");
	}
	drainUdpFrames(ctrlFrames);
	if (ctrlFrames.size() != 1 || ctrlFrames[0].token != tokenB || ctrlFrames[0].seq != 1)
	{
		cleanup();
		return fail("New cross-stage tokenB did not reset upload sequence to 1");
	}

	cleanup();
	return true;
#endif
}

bool RelayClient::RunColumnAndCloudResumeSelfTest(Board& board, std::string& outError)
{
	auto fail = [&](std::string msg) {
		outError = std::move(msg);
		return false;
	};

	// 1) Pure RoomLineLimit classification checks.
	if (RoomLineLimit("ROOM_STATE {\"a\":1}") != 65536)
		return fail("RoomLineLimit did not allow 65536 for ROOM_STATE");
	if (RoomLineLimit("RESTORE_BUILD 1 {\"owned_seeds\":[0]}") != 65536)
		return fail("RoomLineLimit did not allow 65536 for RESTORE_BUILD");
	if (RoomLineLimit("ERR EXTENSIONS_MISSING {}") != 65536)
		return fail("RoomLineLimit did not allow 65536 for ERR EXTENSIONS_MISSING");
	if (RoomLineLimit("PERSONAL_CORRUPTIONS 1 1 0 0 0 0 0 0 0 0 0 0") != 65536)
		return fail("RoomLineLimit did not allow 65536 for PERSONAL_CORRUPTIONS");
	if (RoomLineLimit("HELD_AUGMENTS 1 1 1:0:pea-rapid-fire") != 65536)
		return fail("RoomLineLimit did not allow 65536 for HELD_AUGMENTS");
	if (RoomLineLimit("EXTENSIONS 1 2 3") != 11 + 21 * ExtensionPlants::MaxFingerprints)
		return fail("RoomLineLimit did not keep EXTENSIONS formula");
	if (RoomLineLimit("CHAT_MSG 1 2 3") != 1024 || RoomLineLimit("ROOM W 0 2 1") != 1024)
		return fail("RoomLineLimit did not keep 1024 for regular room lines");

	struct ScriptedTransport final : RelayTransport
	{
		bool active = true;
		std::deque<std::string> chunks;
		std::vector<std::string> sent;

		bool Start() override { active = true; return true; }
		bool IsActive() const override { return active; }
		std::size_t Poll(std::span<char> buffer) override
		{
			if (!active || chunks.empty())
				return 0;
			auto& front = chunks.front();
			const std::size_t n = std::min(buffer.size(), front.size());
			std::memcpy(buffer.data(), front.data(), n);
			front.erase(0, n);
			if (front.empty())
				chunks.pop_front();
			return n;
		}
		SendResult TrySend(std::string_view bytes) override
		{
			if (!active)
				return SendResult::Closed;
			sent.emplace_back(bytes);
			return SendResult::Queued;
		}
		std::size_t SendCapacity() const override { return 65536; }
		void Close() override { active = false; }
	};

	auto makeClient = [&](std::deque<std::string> chunks, int selfSeat, int capacity) {
		auto state = std::make_unique<State>();
		state->roomMode = true;
		state->joined = true;
		state->joinedBefore = true;
		state->expectedRoom = "RESM01";
		state->localExtensions.emplace();
		state->seat = selfSeat;
		state->room.id = "RESM01";
		state->room.port = 27015;
		state->room.self = selfSeat;
		state->room.host = 1;
		state->room.capacity = capacity;
		auto mock = std::make_unique<ScriptedTransport>();
		mock->chunks = std::move(chunks);
		state->transport = std::move(mock);
		state->lastContact = 1000;
		return RelayClient(std::move(state));
	};

	auto buildHeavyRoomState = [](size_t hexCount) {
		std::string hexes;
		for (size_t i = 0; i < hexCount; ++i)
		{
			if (i > 0) hexes += ',';
			hexes += std::format(R"({{"tier":2,"id":"extra-sun-producer-{}","from_transmutation":false}})", i);
		}
		return std::format(
			R"(ROOM_STATE {{"is_resumed_room":true,"resume_save_code":"ABCD-EFGH","resume_stage_index":3,"resume_total_stages":7,"resume_mowers_remaining":5,"resume_mowers_total":5,"recommended_coop_seat":null,"save_seat_preview":[{{"seat_id":1,"last_nickname":"WFBF","coop_partner_nickname":null,"level":3,"card_slot_limit":8,"unlocked_plant_count":14,"core_hexes":[{}]}},{{"seat_id":2,"last_nickname":"123","coop_partner_nickname":null,"level":3,"card_slot_limit":8,"unlocked_plant_count":14,"core_hexes":[{}]}}],"missing_extensions":[]}})",
			hexes, hexes) + "\n";
	};

	// 2) >1024B (~2.5KB and ~8KB) ROOM_STATE fed across fragmented partial chunks (incl. <23B mid-prefix).
	for (const size_t hexCount : {size_t{16}, size_t{60}})
	{
		const std::string rsLine = buildHeavyRoomState(hexCount);
		if (rsLine.size() <= 2000)
			return fail("Test ROOM_STATE payload was not large enough");
		std::deque<std::string> chunks;
		chunks.push_back(
			"MEMBER 1 101 1 0 0 57464246 TROPHY 0 SEAT_MODIFIERS 1.2 1.15 75 0\n"
			"MEMBER 2 102 1 0 1 313233 TROPHY 0 SEAT_MODIFIERS 1 1 0 0\n"
			"ROOM W 0 2 1 27015 0 1 1 0 0 726f6f6d RESM01 - R\n"
			"ALLOW_SPECTATE 0\n"
			"GAME_MODE 0\n");
		// Split ROOM_STATE into tiny 7B prefix fragment + 300B mid-JSON fragments.
		chunks.push_back(rsLine.substr(0, 7));
		for (size_t pos = 7; pos < rsLine.size(); pos += 300)
			chunks.push_back(rsLine.substr(pos, std::min<size_t>(300, rsLine.size() - pos)));
		chunks.push_back("SYNC_REV 1\nSTATE 0 0 R 0 -\n");

		RelayClient client = makeClient(std::move(chunks), 1, 2);
		for (int step = 0; step < 64 && !client.mState->transport->IsActive() == false; ++step)
		{
			client.mState->PollTransport(nullptr, 1000 + static_cast<uint64_t>(step) * 10);
			if (client.GetRoom().cloudRoomState.isResumedRoom && client.mState->lastSyncRev == 1)
				break;
		}
		if (!client.IsRoomConnected())
			return fail("Fragmented heavy ROOM_STATE disconnected client");
		if (!client.GetRoom().cloudRoomState.isResumedRoom ||
			client.GetRoom().cloudRoomState.resumeSaveCode != "ABCD-EFGH" ||
			client.GetRoom().cloudRoomState.seatPreviews.size() != 2 ||
			client.GetRoom().cloudRoomState.seatPreviews[0].coreHexes.size() != hexCount)
			return fail("Fragmented heavy ROOM_STATE failed to populate cloudRoomState");
	}

	// 3) >1024B RESTORE_BUILD fed in fragments during Choosing.
	{
		std::string hexes;
		for (size_t i = 0; i < 20; ++i)
		{
			if (i > 0) hexes += ',';
			hexes += std::format(R"({{"tier":2,"id":"perk-heavy-{}","from_transmutation":false}})", i);
		}
		const std::string rbLine = std::format(
			R"(RESTORE_BUILD 1 {{"owned_seeds":[0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15],"held_augments":[{}],"transmutation_used":false,"base_seed_slots":10,"bonus_slot_index":-1,"skip_stage_rewards":true}})",
			hexes) + "\n";
		if (rbLine.size() <= 1024)
			return fail("Test RESTORE_BUILD payload was not > 1024B");
		std::deque<std::string> chunks;
		chunks.push_back(
			"EXTENSIONS\n"
			"MEMBER 1 101 1 0 0 57464246 TROPHY 0 SEAT_MODIFIERS 1 1 0 0\n"
			"ROOM C 1 2 1 27015 0 1 1 0 0 726f6f6d RESM01 - R\n"
			"ALLOW_SPECTATE 0\n"
			"GAME_MODE 0\n"
			"CLOUD_RUN 11111111-2222-4333-8444-555555555555 2\n");
		chunks.push_back(rbLine.substr(0, 10));
		chunks.push_back(rbLine.substr(10, 512));
		chunks.push_back(rbLine.substr(522));
		chunks.push_back("SYNC_REV 2\nSTATE 0 0 R 0 1-\n");

		RelayClient client = makeClient(std::move(chunks), 1, 2);
		for (int step = 0; step < 16; ++step)
			client.mState->PollTransport(nullptr, 2000 + static_cast<uint64_t>(step) * 10);
		if (!client.IsRoomConnected() || !client.GetRoom().pendingRestoreBuild.has_value() ||
			client.GetRoom().pendingRestoreBuild->heldAugments.size() != 20)
			return fail("Fragmented >1024B RESTORE_BUILD failed to parse cleanly");
	}

	// 4) Non-whitelisted >1024B line MUST still disconnect via line_too_long.
	{
		std::deque<std::string> chunks;
		chunks.push_back(
			"MEMBER 1 101 1 0 0 57464246 TROPHY 0 SEAT_MODIFIERS 1 1 0 0\n"
			"ROOM W 0 2 1 27015 0 1 1 0 0 726f6f6d RESM01 - R\n");
		chunks.push_back("UNKNOWN_LINE " + std::string(1100, 'x') + "\n");
		RelayClient client = makeClient(std::move(chunks), 1, 2);
		for (int step = 0; step < 8; ++step)
			client.mState->PollTransport(nullptr, 3000 + static_cast<uint64_t>(step) * 10);
		if (client.IsRoomConnected() || client.mState->HasTransport())
			return fail("Non-whitelisted >1024B line was not disconnected");
	}

	// 5) Legacy STAGE line reporting column_like_you_see_em on Pool(2)/6 normalizes to Roof(4)/5 without disconnecting.
	{
		std::deque<std::string> chunks;
		chunks.push_back(
			"EXTENSIONS\n"
			"MEMBER 1 101 1 1 0 57464246 TROPHY 0 SEAT_MODIFIERS 1.2 1.15 75 0\n"
			"MEMBER 2 102 1 1 1 313233 TROPHY 0 SEAT_MODIFIERS 1 1 0 0\n"
			"ROOM L 1 2 1 27015 0 1 1 0 0 726f6f6d RESM01 - R\n"
			"ALLOW_SPECTATE 0\n"
			"GAME_MODE 0\n"
			"STAGE 1 3 7 2 6 0 2 20 0 0 0 4 1 column_like_you_see_em 0.3333 8000 12000 1500 500 0 0\n"
			"STATE 0 0 R 0 11\n");
		RelayClient client = makeClient(std::move(chunks), 1, 2);
		client.mState->PollTransport(nullptr, 4000);
		if (!client.IsRoomConnected() || !client.GetRoom().hasStage ||
			client.GetRoom().stage.map != StageMap::Roof || client.GetRoom().stage.rows != 5)
			return fail("column_like_you_see_em Pool/6 STAGE did not normalize to Roof/5");
	}

	// 6) ERR INVALID during Playing clears pending ICECAST without disturbing pending GIFT.
	{
		std::deque<std::string> chunks;
		chunks.push_back("ERR INVALID\n");
		RelayClient client = makeClient(std::move(chunks), 1, 2);
		client.mState->hasRoomSnapshot = true;
		client.mState->room.phase = 'P';
		client.mState->room.match = 1;
		client.mState->pending.emplace(10, State::Request{"M 1 GIFT 10 2\n", std::nullopt, 100, -1, false, 0});
		client.mState->pending.emplace(11, State::Request{"M 1 ICECAST 11 100 40 0\n", std::nullopt});
		client.mState->PollTransport(nullptr, 5000);
		if (client.mState->pending.contains(11) || !client.mState->pending.contains(10))
			return fail("ERR INVALID did not surgically clear pending ICECAST while keeping GIFT");
	}

	// 6b) B-02 & B-04: ERR WATCH_ROLE resets supportsResults/supportsDefeatScene, and observer missing TombRaiserSlot accepts EXTENSIONS.
	{
		std::deque<std::string> chunks;
		chunks.push_back("ERR WATCH_ROLE\n");
		RelayClient client = makeClient(std::move(chunks), 0, 2);
		client.mState->supportsResults = true;
		client.mState->supportsDefeatScene = true;
		client.mState->PollTransport(nullptr, 5100);
		if (client.mState->supportsResults || client.mState->supportsDefeatScene)
			return fail("ERR WATCH_ROLE did not reset supportsResults/supportsDefeatScene");
	}
	{
		std::string extLine = "EXTENSIONS";
		for (size_t i = 0; i <= ExtensionPlants::TombRaiserSlot; ++i)
			extLine += (i == ExtensionPlants::TombRaiserSlot) ? " 123456789" : " 0";
		extLine += "\n";
		std::deque<std::string> chunks;
		chunks.push_back(extLine);
		RelayClient client = makeClient(std::move(chunks), 0, 2);
		client.mState->localExtensions = std::vector<uint64_t>(ExtensionPlants::TombRaiserSlot + 1, 0);
		client.mState->PollTransport(nullptr, 5200);
		if (!client.mState->HasTransport() || !client.mState->pendingExtensions.has_value() ||
			client.mState->pendingExtensions->at(ExtensionPlants::TombRaiserSlot) != 123456789ULL)
			return fail("Observer missing TombRaiserSlot failed to accept EXTENSIONS with TombRaiserSlot");
	}

	// 7) Non-bounce BREACH -> REJECT: reconnect_hold exemption, sanitized fallback on retry #2/#3,
	//    non-last-seat circuit breaker on #5, and strict last-seat (守底位) no-free-kill guarantee.
	{
		// 7a) Non-last seat (seat 1 of 2): reconnect_hold does not count; reject #2 sanitizes; reject #5 removes entity.
		RelayClient client = makeClient({}, 1, 2);
		client.mState->hasRoomSnapshot = true;
		client.mState->room.phase = 'P';
		client.mState->room.match = 1;
		client.mState->room.hasStage = true;
		client.mState->room.stage.rows = 6;
		client.mState->teammates = {{2, true}};
		client.mState->match = 'R';
		auto* z1 = board.mZombies.DataArrayAlloc();
		z1->mBoard = &board;
		z1->mApp = board.mApp;
		z1->mZombieType = ZOMBIE_NORMAL;
		z1->mRow = 5;
		z1->mBodyHealth = z1->mBodyMaxHealth = 270;
		z1->mDroppedLoot = true;
		const ZombieID z1Id = board.ZombieGetID(z1);

		// While ready == false (reconnect_hold), REJECT must not increment breachRejectCounts.
		client.mState->ready = false;
		if (!client.ReportBreach(board, *z1))
			return fail("ReportBreach failed during reconnect_hold test");
		const uint64_t holdId = client.mState->pending.begin()->first;
		if (!client.mState->HandleLine(&board, std::format("REJECT {}", holdId)))
			return fail("HandleLine REJECT failed during reconnect_hold test");
		if (client.mState->breachRejectCounts.contains(z1Id) || z1->mDead)
			return fail("reconnect_hold REJECT erroneously incremented reject count or killed zombie");

		// Active battle: rejects 1..4 keep zombie alive; reject #2 triggers sanitized fallback; reject #5 fuses DieNoLoot().
		client.mState->ready = true;
		for (int attempt = 1; attempt <= 5; ++attempt)
		{
			if (!client.ReportBreach(board, *z1))
				return fail("ReportBreach failed on non-last seat attempt");
			const auto& req = *client.mState->pending.begin();
			if (attempt >= 3 && req.second.line.find(" ELEMENT 0 0 0 0 0 0 0 -1 -1 0 0 0 0 0 ARMOR 0 0 0 0 0 0") == std::string::npos)
				return fail("Sanitized fallback BREACH was not emitted after 2 rejects");
			if (!client.mState->HandleLine(&board, std::format("REJECT {}", req.first)))
				return fail("HandleLine REJECT failed on non-last seat");
			if (attempt < 5 && z1->mDead)
				return fail("Non-last seat circuit breaker triggered too early");
		}
		if (!z1->mDead)
			return fail("Non-last seat circuit breaker failed to remove stuck zombie after 5 rejects");

		// 7b) Last seat (seat 2 of 2, 守底位): reject #2/#3 clamps row & strips element/armor,
		//     and even after 6 rejects MUST NEVER free-kill the uncharmed enemy with DieNoLoot().
		RelayClient lastSeat = makeClient({}, 2, 2);
		lastSeat.mState->hasRoomSnapshot = true;
		lastSeat.mState->room.phase = 'P';
		lastSeat.mState->room.match = 1;
		lastSeat.mState->room.hasStage = true;
		lastSeat.mState->room.stage.rows = 6;
		lastSeat.mState->teammates = {{1, true}};
		lastSeat.mState->ready = true;
		lastSeat.mState->match = 'R';
		auto* zLast = board.mZombies.DataArrayAlloc();
		zLast->mBoard = &board;
		zLast->mApp = board.mApp;
		zLast->mZombieType = ZOMBIE_NORMAL;
		zLast->mRow = 5;
		zLast->mBodyHealth = zLast->mBodyMaxHealth = 270;
		for (int attempt = 1; attempt <= 6; ++attempt)
		{
			if (!lastSeat.ReportBreach(board, *zLast))
				return fail("ReportBreach failed on last seat attempt");
			const auto& req = *lastSeat.mState->pending.begin();
			if (attempt >= 4 && req.second.line.find(" 0 4 270 0 0 0 0 0 0 ELEMENT 0 0 0 0 0 0 0 -1 -1 0 0 0 0 0 ARMOR 0 0 0 0 0 0") == std::string::npos)
				return fail("Last seat sanitized fallback did not clamp row 5 -> 4 with clean element/armor");
			if (!lastSeat.mState->HandleLine(&board, std::format("REJECT {}", req.first)))
				return fail("HandleLine REJECT failed on last seat");
			if (zLast->mDead)
				return fail("Last seat erroneously free-killed uncharmed enemy on REJECT");
		}
		zLast->mDead = true;
	}

	return true;
}

#if defined(_WIN32) && defined(PVZ_RELAY_ONLINE)
bool RelayClient::ResumeCoinSettlementForTest(int port, std::string_view reason, bool expectSave)
{
	auto state = std::make_unique<State>();
	state->roomMode = state->joinedBefore = true;
	state->expectedRoom = "room-id";
	state->token = "k2";
	state->room.phase = 'P';
	if (!state->OpenAddress("127.0.0.1", port))
		return false;
	RelayClient client(std::move(state));
	const auto end = SDL_GetTicks() + 12000;
	while (SDL_GetTicks() < end)
	{
		client.mState->PollTransport(nullptr, SDL_GetTicks());
		if (client.IsRoomClosed())
			return expectSave && client.TakeRoomError() == reason;
		if (!client.mState->HasTransport() && client.mState->retryAt)
			return !expectSave && client.TakeRoomError().empty();
		SDL_Delay(2);
	}
	return false;
}

bool RelayClient::ReplayCoinSettlementForTest(size_t split, bool expectSave, std::string_view reason)
{
	auto state = std::make_unique<State>();
	state->roomMode = state->joinedBefore = state->onlineHelloQueued = true;
	state->joined = reason == "COOP_HOST_KICKED" && split != SIZE_MAX;
	state->room.serverAddress = "replay";
	state->expectedRoom = "room-id";
	state->room.phase = 'P';
	state->transport = RelayOnline::CoinReplayForTest(split, reason == "FULL" ? 1 : reason == "STARTED" ? 2 : 0);
	if (!state->HasTransport() || !state->transport->IsDraining() || state->Queue("PING\n") || !state->HasTransport())
		return false;
	state->PollTransport(nullptr, 100);
	return !state->HasTransport() && state->roomClosed == expectSave &&
		(expectSave ? state->room.phase == 'X' && state->roomErrors.size() == 1 && state->roomErrors.front() == reason
		            : state->retryAt > 100 && state->roomErrors.empty());
}
#endif

bool RelayClient::RunPuppeteerSelfTest(Board& board, std::string& outError)
{
	auto fail = [&](std::string msg) {
		outError = std::move(msg);
		return false;
	};

	struct CaptureTransport final : RelayTransport
	{
		bool active = true;
		bool rejectSend = false;
		std::vector<std::string> sent;
		bool Start() override { active = true; return true; }
		bool IsActive() const override { return active; }
		std::size_t Poll(std::span<char>) override { return 0; }
		SendResult TrySend(std::string_view bytes) override
		{
			if (!active) return SendResult::Closed;
			if (rejectSend) return SendResult::Full;
			sent.emplace_back(bytes);
			return SendResult::Queued;
		}
		std::size_t SendCapacity() const override { return 65536; }
		void Close() override { active = false; }
	};

	auto state = std::make_unique<State>();
	auto transport = std::make_unique<CaptureTransport>();
	auto* cap = transport.get();
	state->transport = std::move(transport);
	state->roomMode = true;
	state->joined = true;
	state->joinedBefore = true;
	state->ready = true;
	state->paused = false;
	state->match = 'R';
	state->hasRoomSnapshot = true;
	state->seat = 1;
	state->room.phase = 'P';
	state->room.match = 1;
	state->room.self = 1;
	state->room.hasStage = true;
	state->room.stage.index = 1;
	state->room.stage.total = 5;
	state->room.stage.rows = 5;
	state->damage.epoch = 1;
	state->puppeteer = {1, 0, 1, 1, 1, 13500, 2700};
	state->puppeteerLocal = {1, 0, 1, 0, 13500, 2700, true, true, &board};

	// 1. ClearMatch resets both puppeteer and puppeteerLocal (R2-7)
	state->ClearMatch();
	if (state->puppeteer.status != 0 || state->puppeteer.generation != 0 ||
		state->puppeteerLocal.finished || state->puppeteerLocal.spawned ||
		state->puppeteerLocal.match != 0 || state->puppeteerLocal.board != nullptr)
		return fail("ClearMatch must reset puppeteer and puppeteerLocal");

	// 2. PUPPETEER parser validates configured bounds and status=2 invariants
	state->room.hasStage = true;
	state->room.stage.index = 1;
	state->room.match = 1;
	std::string_view failure;
	if (state->HandleRoomLine(nullptr, "PUPPETEER 1 0 1 1 1 13501 0", 100, failure))
		return fail("PUPPETEER parser must reject bossHp > configured max");
	if (state->HandleRoomLine(nullptr, "PUPPETEER 1 0 1 1 1 13500 2701", 100, failure))
		return fail("PUPPETEER parser must reject puppetHp > configured max");
	if (state->HandleRoomLine(nullptr, "PUPPETEER 1 0 2 1 0 0 0", 100, failure))
		return fail("PUPPETEER parser must reject status=2 with non-zero generation");
	if (!state->HandleRoomLine(nullptr, "PUPPETEER 1 0 1 1 1 13500 2700", 100, failure))
		return fail("PUPPETEER parser must accept valid active line");

	// 3. PollRoom: failed PUPPETEER_END returns early without CLEAR; succeeded PUPPETEER_END
	//    clamps HP and still blocks CLEAR while localOwner remains true!
	state->ready = true;
	state->match = 'R';
	state->room.phase = 'P';
	state->room.self = 1;
	state->damage.epoch = 1;
	state->lastContact = SDL_GetTicks();
	state->puppeteerLocal = {1, 0, 1, 0, 999999, 888888, true, true, &board};
	const auto prevScene = board.mApp->mGameScene;
	board.mApp->mGameScene = SCENE_PLAYING;
	RelayClient client(std::move(state));

	// 3a. Send failure -> returns early, no CLEAR, retryAt remains 0
	cap->rejectSend = true;
	client.PollRoom(&board);
	if (!cap->sent.empty())
		return fail("PollRoom must not queue commands when PUPPETEER_END send fails");

	// 3b. Reattach healthy transport -> clamps HP to 13500/2700 and still blocks CLEAR while localOwner is true
	auto transport2 = std::make_unique<CaptureTransport>();
	cap = transport2.get();
	client.mState->transport = std::move(transport2);
	client.mState->hasRoomSnapshot = true;
	client.mState->disconnectedAt = 0;
	client.mState->paused = false;
	client.mState->joined = true;
	client.mState->ready = true;
	client.mState->replayAfter.reset();
	client.mState->lastContact = SDL_GetTicks();
	client.mState->nextPoll = 0;
	client.mState->waitingForSync = false;
	client.PollRoom(&board);
	bool sawClampedEnd = false;
	bool sawClear = false;
	for (const auto& s : cap->sent)
	{
		if (s.find("M 1 PUPPETEER_END 0 1 13500 2700\n") != std::string::npos)
			sawClampedEnd = true;
		if (s.find("CLEAR") != std::string::npos)
			sawClear = true;
	}
	if (!sawClampedEnd)
		return fail("PollRoom must clamp bossHp/puppetHp to configured max in PUPPETEER_END");
	if (sawClear)
		return fail("PollRoom must block CLEAR until server confirms PUPPETEER_END and clears ownership");

	// 3c. Server confirms via SYNC (status=2) -> localOwner becomes false -> CLEAR is allowed
	cap->sent.clear();
	client.mState->waitingForSync = false;
	client.mState->nextPoll = 0;
	if (!client.mState->HandleRoomLine(nullptr, "PUPPETEER 1 0 2 0 0 0 0", 200, failure))
		return fail("PUPPETEER parser must accept status=2 completion");
	client.PollRoom(&board);
	for (const auto& s : cap->sent)
		if (s.find("CLEAR") != std::string::npos)
			sawClear = true;
	if (!sawClear)
	{
		board.mApp->mGameScene = prevScene;
		return fail("PollRoom must allow CLEAR once server confirms PUPPETEER_END (status=2)");
	}

	// 4. R2-1: full_pool fallback (zero land rows) must immediately mark finished & send PUPPETEER_END without soft-locking CLEAR.
	GridSquareType savedGrid[MAX_GRID_SIZE_X][MAX_GRID_SIZE_Y]{};
	std::memcpy(savedGrid, board.mGridSquareType, sizeof(savedGrid));
	for (int c = 0; c < MAX_GRID_SIZE_X; ++c)
		for (int r = 0; r < MAX_GRID_SIZE_Y; ++r)
			board.mGridSquareType[c][r] = GridSquareType::GRIDSQUARE_POOL;
	cap->sent.clear();
	client.mState->puppeteer = {};
	client.mState->puppeteerLocal = {};
	client.mState->clearSent.reset();
	client.mState->waitingForSync = false;
	client.mState->nextPoll = 0;
	if (!client.mState->HandleRoomLine(nullptr, "PUPPETEER 1 0 1 2 1 12000 2000", 300, failure))
	{
		std::memcpy(board.mGridSquareType, savedGrid, sizeof(savedGrid));
		board.mApp->mGameScene = prevScene;
		return fail("PUPPETEER parser must accept gen=2 active line for full_pool fallback test");
	}
	client.PollRoom(&board);
	bool sawFullPoolEnd = false;
	for (const auto& s : cap->sent)
		if (s.find("M 1 PUPPETEER_END 0 2 12000 2000\n") != std::string::npos)
			sawFullPoolEnd = true;
	std::memcpy(board.mGridSquareType, savedGrid, sizeof(savedGrid));
	board.mApp->mGameScene = prevScene;
	if (!client.mState->puppeteerLocal.finished || !sawFullPoolEnd)
		return fail("R2-1 full_pool fallback must immediately finish and emit PUPPETEER_END with clamped HP");

	auto& app = *board.mApp;
	const auto oldMatch = app.mRelayMatchId;
	auto oldRelay = std::move(app.mRelay);
	app.mRelay.reset(new RelayClient(std::make_unique<State>()));
	app.mRelay->mState.swap(client.mState);
	auto& live = *app.mRelay;
	auto& roomState = *live.mState;
	app.mRelayMatchId = 1;
	app.mGameScene = SCENE_PLAYING;
	roomState.room.capacity = 2;
	roomState.room.hasProgress = true;
	roomState.room.result = 'R';
	roomState.room.stage.weather = 4;
	const auto savedRow = board.mPlantRow[0];
	board.mPlantRow[0] = PLANTROW_NORMAL;
	board.mGridSquareType[7][0] = GRIDSQUARE_GRASS;
	auto poll = [&] {
		roomState.waitingForSync = false;
		roomState.nextPoll = 0;
		roomState.lastContact = SDL_GetTicks();
		live.PollRoom(&board);
	};
	auto sent = [&](std::string_view needle) {
		return std::ranges::any_of(cap->sent, [&](const auto& line) { return line.find(needle) != std::string::npos; });
	};
	for (bool animation : {false, true})
	{
		auto& limit = animation ? app.mEffectSystem->mReanimationHolder->mReanimations.mMaxSize : board.mZombies.mMaxSize;
		const auto previous = limit;
		limit = 0;
		cap->sent.clear();
		roomState.puppeteerLocal = {};
		roomState.clearSent.reset();
		for (int attempt = 1; attempt <= 12; ++attempt)
		{
			roomState.puppeteerLocal.retryAt = 0;
			poll();
			if (attempt < 12 && (roomState.puppeteerLocal.finished || !roomState.puppeteerLocal.retryAt))
				return fail("Pool retries did not respect backoff");
		}
		limit = previous;
		if (!sent("PUPPETEER_END 0 2 12000 2000") || sent("CLEAR"))
			return fail("Pool exhaustion did not hand off original HP");
		if (!roomState.HandleRoomLine(nullptr, "PUPPETEER 1 0 2 0 0 0 0", 400, failure))
			return fail("Pool completion rejected");
		poll();
		if (!sent("CLEAR")) return fail("Pool handoff blocked CLEAR");
		roomState.puppeteer = {1, 0, 2, 1, 1, 12000, 2000};
	}
	roomState.clearSent.reset();
	roomState.puppeteerLocal = {1, 0, 2, 0, 12000, 2000, true, false, &board};
	auto unit = [&](Board& owner, ZombieType kind) {
		auto* z = owner.mZombies.DataArrayAlloc();
		z->mBoard = &owner;
		z->mApp = &app;
		z->mZombieType = kind;
		z->mFromWave = Zombie::ZOMBIE_WAVE_PUPPETEER;
		z->mHasHead = true;
		z->mBodyMaxHealth = z->mBodyHealth = 100;
		auto& st = PuppeteerSideTable::GetOrCreate(*z);
		st.boss = kind == ZOMBIE_PUPPETEER ? 1 : 11;
		st.generation = 2;
		st.network = true;
		return z;
	};
	auto* boss = unit(board, ZOMBIE_PUPPETEER);
	boss->mZombieAge = 1850;
	auto& st = PuppeteerSideTable::GetOrCreate(*boss);
	st.window = 500;
	st.tick = 431;
	st.skill = 2;
	live.CapturePuppeteerProgress(board, *boss);
	live.NotifyBoardRebuilt();
	{
		Board rebuilt(&app);
		auto* copy = unit(rebuilt, ZOMBIE_PUPPETEER);
		roomState.puppeteerLocal.Restore(*copy);
		auto& restored = PuppeteerSideTable::GetOrCreate(*copy);
		if (copy->mZombieAge != 1850 || !copy->PrototypeVulnerable() ||
			restored.window - restored.tick != 69 || restored.skill != 2)
			return fail("Rebuilding the board refreshed visit or exposure");
	}
	app.mBoard = &board;
	roomState.puppeteerLocal.board = &board;
	auto* puppet = unit(board, ZOMBIE_PUPPET);
	auto& round = PuppeteerSideTable::GetOrCreate(*puppet);
	round.parent = board.ZombieGetID(boss);
	round.tick = 1640;
	round.travelTicks = 59;
	st.window = 0;
	live.CapturePuppeteerProgress(board, *boss);
	const auto& snapshot = roomState.puppeteerLocal.progress;
	if (!snapshot.arrived || snapshot.visitTicks != 1650 || !snapshot.round.active ||
		snapshot.round.tick != 1640 || snapshot.round.travelTicks != 59)
		return fail("Mid-round capture lost the visit or puppet travel clock");
	cap->sent.clear();
	if (!board.HasSnowSkating() || board.IsLocalPlantOwner(2))
		return fail("Snow remote owner fixture is invalid");
	boss->ApplyElementDamage(200, SEED_PEASHOOTER, 2, ElementType::Fire);
	if (boss->mBodyHealth != 100) return fail("Shielded boss lost HP to remote DOT");
	puppet->TakeBodyDamage(200, 0, SEED_PEASHOOTER, 2);
	st.window = 500;
	boss->ApplyElementDamage(200, SEED_PEASHOOTER, 2, ElementType::Poison);
	if (boss->mBodyHealth || puppet->mBodyHealth || !roomState.pending.empty() || sent("CHARMKILLXP"))
		return fail("Snow remote prototype kill left illegal XP pending");
	roomState.pending.emplace(999, State::Request{"M 1 CHARMKILLXP 999 2 1 34 0", std::nullopt});
	if (!roomState.HandleLine(&board, "REJECT 999") || !roomState.pending.empty())
		return fail("REJECT did not retire stale settlement");
	poll();
	if (!sent("PUPPETEER_END 0 2 0 0") || sent("CLEAR"))
		return fail("Snow kills did not settle owner death first");
	if (!roomState.HandleRoomLine(nullptr, "PUPPETEER 1 0 2 0 0 0 0", 500, failure))
		return fail("Snow completion rejected");
	poll();
	if (!sent("CLEAR")) return fail("Snow remote kill blocked CLEAR");
	board.ProcessDeleteQueue();
	board.mPlantRow[0] = savedRow;
	std::memcpy(board.mGridSquareType, savedGrid, sizeof(savedGrid));
	app.mRelayMatchId = oldMatch;
	app.mGameScene = prevScene;
	live.mState.swap(client.mState);
	app.mRelay = std::move(oldRelay);
	return true;
}

bool RelayClient::RunKickVoteSelfTest(std::string& outError)
{
	auto fail = [&](std::string msg) {
		outError = std::move(msg);
		return false;
	};
	if (RelayRoomHandshakeVersion != 52)
		return fail("RelayRoomHandshakeVersion must be 52");
	if (RelayMatchResumeMs != 300000)
		return fail("RelayMatchResumeMs must be 300000");

	struct CaptureTransport final : RelayTransport
	{
		bool active = true;
		std::vector<std::string> sent;
		bool Start() override { active = true; return true; }
		bool IsActive() const override { return active; }
		std::size_t Poll(std::span<char>) override { return 0; }
		SendResult TrySend(std::string_view bytes) override
		{
			if (!active) return SendResult::Closed;
			sent.emplace_back(bytes);
			return SendResult::Queued;
		}
		std::size_t SendCapacity() const override { return 65536; }
		void Close() override { active = false; }
	};

	auto state = std::make_unique<State>();
	state->roomMode = true;
	state->joined = true;
	state->joinedBefore = true;
	state->expectedRoom = "KVOT01";
	state->localExtensions.emplace();
	state->seat = 1;
	state->room.id = "KVOT01";
	state->room.port = 27015;
	state->room.self = 1;
	state->room.host = 1;
	state->room.capacity = 3;
	auto mock = std::make_unique<CaptureTransport>();
	auto* mockPtr = mock.get();
	state->transport = std::move(mock);
	RelayClient client(std::move(state));

	auto feed = [&](std::initializer_list<const char*> lines, uint64_t now) -> bool {
		for (const char* line : lines)
		{
			std::string_view failure = "invalid_room_line";
			if (!client.mState->HandleRoomLine(nullptr, std::string(line), now, failure))
			{
				outError = std::string("HandleRoomLine rejected (") + std::string(failure) + "): " + line;
				return false;
			}
		}
		return true;
	};

	const uint64_t t0 = 50000;
	if (!feed({
		"EXTENSIONS",
		"MEMBER 1 101 1 1 0 416c696365 TROPHY 0 SEAT_MODIFIERS 1 1 0 0",
		"MEMBER 2 102 0 1 1 426f62 TROPHY 0 SEAT_MODIFIERS 1 1 0 0",
		"MEMBER 3 103 1 1 2 4361726f6c TROPHY 0 SEAT_MODIFIERS 1 1 0 0",
		"ROOM P 7 3 1 27015 0 1 1 0 0 726f6f6d KVOT01 - R",
		"ALLOW_SPECTATE 1",
		"GAME_MODE 0",
		"KICK_VOTE 4 2 102 27500 1 0 2 2 -1 3:1",
		"SYNC_REV 12",
		"STATE 0 1 R 0 101",
	}, t0))
		return false;

	const auto& kv = client.GetKickVote();
	if (!kv.active || kv.seq != 4 || kv.targetSeat != 2 || kv.targetId != 102 ||
		kv.endsAt != t0 + 27500 || kv.yesCount != 1 || kv.noCount != 0 ||
		kv.needed != 2 || kv.total != 2 || kv.myVote != -1 || !kv.CanVote() ||
		kv.ballots.size() != 1 || !kv.ballots.at(3))
		return fail("KICK_VOTE line did not populate KickVote accurately");

	const uint64_t t1 = t0 + 9500;
	if (!feed({"SYNC_OK 12 K 18000"}, t1))
		return false;
	if (!client.GetKickVote().active || client.GetKickVote().endsAt != t1 + 18000)
		return fail("SYNC_OK K did not refresh kickVote.endsAt");

	if (!client.CastKickVote(4, true))
		return fail("CastKickVote failed on eligible voter");
	if (client.GetKickVote().myVote != 1 ||
		std::ranges::none_of(mockPtr->sent, [](const std::string& s) { return s.find("KICK_VOTE_CAST 4 yes\n") != std::string::npos; }))
		return fail("CastKickVote did not queue KICK_VOTE_CAST 4 yes");

	if (!feed({
		"EXTENSIONS",
		"MEMBER 1 101 1 1 0 416c696365 TROPHY 0 SEAT_MODIFIERS 1 1 0 0",
		"MEMBER 3 103 1 1 2 4361726f6c TROPHY 0 SEAT_MODIFIERS 1 1 0 0",
		"ROOM P 7 3 1 27015 0 1 1 0 0 726f6f6d KVOT01 - R",
		"ALLOW_SPECTATE 1",
		"GAME_MODE 0",
		"SYNC_REV 13",
		"STATE 1 0 R 0 1-1",
	}, t1 + 200))
		return false;
	if (client.GetKickVote().active)
		return fail("ROOM snapshot without KICK_VOTE did not clear kickVote");

	for (const char* errLine : {"ERR VOTE_KICKED", "ERR COOP_HOST_KICKED"})
	{
		auto s2 = std::make_unique<State>();
		s2->roomMode = true;
		s2->joined = true;
		s2->joinedBefore = true;
		s2->expectedRoom = "KVOT02";
		s2->room.phase = 'P';
		std::string_view failure = "invalid_room_line";
		if (!s2->HandleRoomLine(nullptr, errLine, t1, failure) || !s2->roomClosed || s2->room.phase != 'X')
			return fail(std::string(errLine) + " did not terminally close the room");
	}

	// P2-4: pendingWaitingSettings must not flush CONFIG if host lost host role or is departing.
	{
		auto s4 = std::make_unique<State>();
		s4->roomMode = true;
		s4->joined = true;
		s4->joinedBefore = true;
		s4->hasRoomSnapshot = true;
		s4->expectedRoom = "KVOT04";
		s4->room.id = "KVOT04";
		s4->room.phase = 'F';
		s4->room.self = 1;
		s4->room.host = 1;
		auto m4 = std::make_unique<CaptureTransport>();
		auto* m4Ptr = m4.get();
		s4->transport = std::move(m4);
		RelayClient c4(std::move(s4));
		RoomSettings nextSettings{};
		nextSettings.capacity = 3;
		nextSettings.difficulty = 1;
		nextSettings.port = 27015;
		c4.ChangeRoomSettings(nextSettings);
		if (!c4.mState->pendingWaitingSettings.has_value())
			return fail("Host ChangeRoomSettings during phase F did not stash pendingWaitingSettings");
		// Lose host role before returning to W -> must drop pendingWaitingSettings and emit zero CONFIG.
		c4.mState->room.host = 2;
		c4.mState->room.phase = 'W';
		c4.PollRoom(nullptr);
		if (c4.mState->pendingWaitingSettings.has_value() ||
			std::ranges::any_of(m4Ptr->sent, [](const std::string& s) { return s.find("CONFIG ") != std::string::npos; }))
			return fail("Lost-host client erroneously flushed CONFIG from pendingWaitingSettings");

		// Departing during F must also clear pendingWaitingSettings immediately.
		c4.mState->room.host = 1;
		c4.mState->room.phase = 'F';
		c4.ChangeRoomSettings(nextSettings);
		c4.SendRoomCommand("LEAVE");
		if (c4.mState->pendingWaitingSettings.has_value())
			return fail("SendRoomCommand(LEAVE) did not clear pendingWaitingSettings");
	}

	// Fault B-1 (1): Disconnected/half-open LEAVE must close locally immediately without waiting 300s.
	for (const bool withHalfOpenTransport : {false, true})
	{
		auto s5 = std::make_unique<State>();
		s5->roomMode = true;
		s5->joinedBefore = true;
		s5->joined = false;
		s5->roomHelloQueued = true;
		s5->hasRoomSnapshot = false;
		s5->disconnectedAt = SDL_GetTicks();
		s5->expectedRoom = "KVOT05";
		s5->room.phase = 'P';
		s5->room.coopRole = withHalfOpenTransport ? RelayCoop::Role::P1 : RelayCoop::Role::P2;
		if (withHalfOpenTransport)
			s5->transport = std::make_unique<CaptureTransport>();
		RelayClient c5(std::move(s5));
		c5.SendRoomCommand("LEAVE");
		if (!c5.IsRoomClosed() || c5.GetRoom().phase != 'X' || !c5.TakeRoomError().empty() ||
			c5.mState->departingDeadline != 0 || c5.mState->coinDrainDeadline != 0)
			return fail("Disconnected/half-open LEAVE did not close locally immediately");
	}

	// Exercise departure through SendRoomCommand, the real FIFO and its reply parser.
	auto coinDepartureSerialAndBounded = [&](bool responsive) -> bool {
		auto departure = std::make_unique<State>();
		departure->roomMode = departure->joined = departure->joinedBefore = departure->roomHelloQueued = true;
		departure->room.coopRole = RelayCoop::Role::P1;
		departure->room.match = 2;
		departure->room.self = 1;
		auto& member = departure->room.members.emplace_back();
		member.seat = 1;
		member.coopPartner.emplace().id = 5;
		auto capture = std::make_unique<CaptureTransport>();
		auto* wire = capture.get();
		departure->transport = std::move(capture);
		RelayClient owner(std::move(departure));
		auto& s = *owner.mState;
		if (!owner.RecordCoopPartnerCoins(10)) return false;
		s.coinTransfers.front().sent = true; // B3 was already in flight before B4 was picked up.
		if (!owner.RecordCoopPartnerCoins(20) || s.coinTransfers.size() != 2) return false;
		owner.SendRoomCommand("LEAVE");
		const auto start = s.coinDrainDeadline - State::CoinDrainWindowMs;
		const auto b3 = "COOP_COINS 5 8589934593 10 SHARED\n";
		const auto b4 = "COOP_COINS 5 8589934594 20 SHARED\n";
		auto count = [&](const char* line) { return std::ranges::count(wire->sent, line); };
		if (count(b3) != 1 || count(b4) != 0) return false;
		if (!responsive)
		{
			s.PumpDeparture(start + 1700);
			return count("LEAVE\n") == 1 && count(b4) == 0 && s.departingDeadline == start + 3000;
		}
		std::string_view failure;
		auto reply = [&](const char* line, uint64_t offset) {
			return s.HandleRoomLine(nullptr, line, start + offset, failure);
		};
		if (!reply("COOP_COINS_ACCEPTED 8589934594", 50)) return false;
		for (uint64_t offset : {1000, 2000})
		{
			if (!reply("COOP_COINS_PENDING", offset)) return false;
			s.PumpDeparture(start + offset);
		}
		if (count(b3) != 3 || count(b4) || count("LEAVE\n")) return false;
		if (!reply("COOP_COINS_ACCEPTED 8589934593", 2010)) return false;
		s.PumpDeparture(start + 2010);
		if (count(b4) != 1 || count(b3) != 3) return false;
		for (uint64_t offset : {3000, 4000, 4499})
		{
			if (!reply("COOP_COINS_PENDING", offset)) return false;
			s.PumpDeparture(start + offset);
		}
		if (count("LEAVE\n") || s.coinDrainDeadline != start + 4500 || s.departingDeadline != start + 5000)
			return false;
		s.PumpDeparture(start + 4500);
		return count("LEAVE\n") == 1 && count(b3) == 3 && !s.coinDrainDeadline;
	};
	if (!coinDepartureSerialAndBounded(false) || !coinDepartureSerialAndBounded(true))
		return fail("CoinDepartureSerialAndBounded failed");

	// Fault B-1 (2): Connected LEAVE must close when departingDeadline elapses or transport drops mid-leave.
	{
		auto s6 = std::make_unique<State>();
		s6->roomMode = true;
		s6->joined = true;
		s6->joinedBefore = true;
		s6->roomHelloQueued = true;
		s6->hasRoomSnapshot = true;
		s6->lastContact = SDL_GetTicks();
		s6->expectedRoom = "KVOT06";
		s6->room.phase = 'P';
		s6->transport = std::make_unique<CaptureTransport>();
		RelayClient c6(std::move(s6));
		c6.SendRoomCommand("LEAVE");
		if (c6.IsRoomClosed() || c6.mState->departingDeadline == 0)
			return fail("Connected LEAVE should arm departingDeadline while waiting for LEFT");
		c6.mState->departingDeadline = 1;
		c6.PollRoom(nullptr);
		if (!c6.IsRoomClosed() || c6.GetRoom().phase != 'X' || !c6.TakeRoomError().empty())
			return fail("Connected LEAVE did not converge locally when departingDeadline elapsed");
	}
	{
		struct DropOnPollTransport final : RelayTransport
		{
			bool active = true;
			bool dropNextPoll = false;
			bool Start() override { return false; }
			bool IsActive() const override { return active; }
			std::size_t Poll(std::span<char>) override
			{
				if (dropNextPoll)
					active = false;
				return 0;
			}
			SendResult TrySend(std::string_view) override { return active ? SendResult::Queued : SendResult::Closed; }
			std::size_t SendCapacity() const override { return 65536; }
			void Close() override { active = false; }
		};
		auto s7 = std::make_unique<State>();
		s7->roomMode = true;
		s7->joined = true;
		s7->joinedBefore = true;
		s7->roomHelloQueued = true;
		s7->hasRoomSnapshot = true;
		s7->lastContact = SDL_GetTicks();
		s7->expectedRoom = "KVOT07";
		s7->room.phase = 'P';
		auto m7 = std::make_unique<DropOnPollTransport>();
		auto* m7Ptr = m7.get();
		s7->transport = std::move(m7);
		RelayClient c7(std::move(s7));
		c7.SendRoomCommand("LEAVE");
		if (c7.IsRoomClosed())
			return fail("Connected LEAVE closed prematurely before transport drop");
		m7Ptr->dropNextPoll = true;
		c7.PollRoom(nullptr);
		if (!c7.IsRoomClosed() || c7.GetRoom().phase != 'X' || !c7.TakeRoomError().empty())
			return fail("Connected LEAVE did not close locally when transport dropped mid-leave");
	}

	// Fault B-2: LAN joinedBefore closes with CLOSED after 3 consecutive WasConnectionRefused();
	// cold-start (!joinedBefore), Online rooms, and non-refused disconnects must NOT trigger premature close.
	{
		struct RefuseTransport final : RelayTransport
		{
			bool active = false;
			bool failStart = false;
			bool refused = false;
			bool Start() override
			{
				if (failStart)
				{
					active = false;
					return false;
				}
				active = true;
				return true;
			}
			bool IsActive() const override { return active; }
			std::size_t Poll(std::span<char>) override
			{
				active = false;
				return 0;
			}
			SendResult TrySend(std::string_view) override { return active ? SendResult::Queued : SendResult::Closed; }
			std::size_t SendCapacity() const override { return 65536; }
			void Close() override { active = false; }
			bool WasConnectionRefused() const override { return refused; }
		};

		// (a) LAN joinedBefore: 3 consecutive refused polls -> closes with CLOSED.
		auto sLan = std::make_unique<State>();
		sLan->roomMode = true;
		sLan->joinedBefore = true;
		sLan->joined = false;
		sLan->room.phase = 'P';
		sLan->disconnectedAt = SDL_GetTicks();
		sLan->makeTransport = [] {
			auto t = std::make_unique<RefuseTransport>();
			t->refused = true;
			return t;
		};
		RelayClient cLan(std::move(sLan));
		for (uint32_t i = 1; i <= 2; ++i)
		{
			cLan.mState->retryAt = 0;
			cLan.PollRoom(nullptr);
			if (cLan.IsRoomClosed() || cLan.mState->lanConnRefusedStreak != i)
				return fail("LAN WasConnectionRefused closed too early or miscounted streak");
		}
		cLan.mState->retryAt = 0;
		cLan.PollRoom(nullptr);
		if (!cLan.IsRoomClosed() || cLan.GetRoom().phase != 'X' || cLan.TakeRoomError() != "CLOSED")
			return fail("LAN 3rd consecutive WasConnectionRefused did not close with CLOSED");

		// (b) LAN cold-start (!joinedBefore): 4 refused attempts must NOT close prematurely.
		auto sCold = std::make_unique<State>();
		sCold->roomMode = true;
		sCold->joinedBefore = false;
		sCold->createdAt = SDL_GetTicks();
		sCold->roomHello = "JOIN 49 -\n";
		sCold->makeTransport = [] {
			auto t = std::make_unique<RefuseTransport>();
			t->refused = true;
			return t;
		};
		RelayClient cCold(std::move(sCold));
		for (int i = 0; i < 4; ++i)
		{
			cCold.mState->retryAt = 0;
			cCold.PollRoom(nullptr);
			if (cCold.IsRoomClosed() || cCold.mState->lanConnRefusedStreak != 0)
				return fail("LAN cold-start (!joinedBefore) erroneously triggered refused close");
		}

		// (c) Online room (serverAddress non-empty) + joinedBefore: 4 refused attempts must NOT trigger LAN shortcut.
		auto sOnline = std::make_unique<State>();
		sOnline->roomMode = true;
		sOnline->joinedBefore = true;
		sOnline->disconnectedAt = SDL_GetTicks();
		sOnline->room.phase = 'P';
		sOnline->room.serverAddress = "https://example.invalid";
		sOnline->makeTransport = [] {
			auto t = std::make_unique<RefuseTransport>();
			t->refused = true;
			return t;
		};
		RelayClient cOnline(std::move(sOnline));
		for (int i = 0; i < 4; ++i)
		{
			cOnline.mState->retryAt = 0;
			cOnline.PollRoom(nullptr);
			if (cOnline.IsRoomClosed() || cOnline.mState->lanConnRefusedStreak != 0)
				return fail("Online room erroneously triggered LAN WasConnectionRefused close");
		}

		// (d) LAN joinedBefore with non-refused disconnect (e.g. Wi-Fi drop) resets streak and stays open.
		int step = 0;
		auto sWifi = std::make_unique<State>();
		sWifi->roomMode = true;
		sWifi->joinedBefore = true;
		sWifi->disconnectedAt = SDL_GetTicks();
		sWifi->room.phase = 'P';
		sWifi->makeTransport = [&step] {
			auto t = std::make_unique<RefuseTransport>();
			t->refused = (step != 2);
			++step;
			return t;
		};
		RelayClient cWifi(std::move(sWifi));
		cWifi.mState->retryAt = 0; cWifi.PollRoom(nullptr);
		cWifi.mState->retryAt = 0; cWifi.PollRoom(nullptr);
		if (cWifi.mState->lanConnRefusedStreak != 2 || cWifi.IsRoomClosed())
			return fail("LAN streak setup before non-refused disconnect failed");
		cWifi.mState->retryAt = 0; cWifi.PollRoom(nullptr); // non-refused -> resets streak to 0
		if (cWifi.mState->lanConnRefusedStreak != 0 || cWifi.IsRoomClosed())
			return fail("Non-refused LAN disconnect did not reset lanConnRefusedStreak");
	}
	return true;
}

bool RelayClient::RunWeakNetReconnectSelfTest(std::string& outError)
{
	auto fail = [&](std::string msg) {
		outError = std::move(msg);
		return false;
	};

	struct CaptureTransport final : RelayTransport
	{
		bool active = true;
		bool refused = false;
		bool failStart = false;
		std::vector<std::string> sent;
		bool Start() override
		{
			if (failStart)
			{
				active = false;
				return false;
			}
			active = true;
			return true;
		}
		bool IsActive() const override { return active; }
		bool WasConnectionRefused() const override { return refused; }
		std::size_t Poll(std::span<char>) override { return 0; }
		SendResult TrySend(std::string_view bytes) override
		{
			if (!active) return SendResult::Closed;
			sent.emplace_back(bytes);
			return SendResult::Queued;
		}
		std::size_t SendCapacity() const override { return 65536; }
		void Close() override { active = false; }
	};

	// 1) Online reconnect (!joined && joinedBefore): retryable network/portal/rate-limit errors
	//    must NOT close the room, must back off 500 -> 1000 -> 2000ms (±150ms, <=2150ms), and reset on JOINED.
	{
		auto state = std::make_unique<State>();
		state->roomMode = true;
		state->joinedBefore = true;
		state->joined = false;
		state->room.phase = 'P';
		state->room.serverAddress = "https://example.invalid";
		state->expectedRoom = "room1";
		state->token = "0123456789abcdef0123456789abcdef";
		state->disconnectedAt = 1000;
		RelayClient client(std::move(state));

		const std::array<std::pair<const char*, std::pair<uint64_t, uint64_t>>, 4> cases = {{
			{"ERR CONNECTION_REFUSED", {350, 650}},
			{"ERR TLS", {850, 1150}},
			{"ERR INVALID_RESPONSE", {1850, 2150}},
			{"ERR RATE_LIMIT", {1850, 2150}},
		}};
		uint64_t ts = 1000;
		for (const auto& [line, bounds] : cases)
		{
			client.mState->transport = std::make_unique<CaptureTransport>();
			std::string_view reason;
			if (!client.mState->HandleRoomLine(nullptr, line, ts, reason))
				return fail(std::string("HandleRoomLine rejected ") + line);
			if (client.IsRoomClosed() || !client.mState->roomErrors.empty())
				return fail(std::string("Online reconnect erroneously closed on ") + line);
			const uint64_t delta = client.mState->retryAt - ts;
			if (delta < bounds.first || delta > bounds.second || delta > 2150)
				return fail(std::format("Backoff out of bounds for {}: got {}ms, expected [{}..{}]", line, delta, bounds.first, bounds.second));
			ts += 3000;
		}

		// Successful JOINED resets reconnectAttempts to 0.
		client.mState->transport = std::make_unique<CaptureTransport>();
		std::string_view reason;
		if (!client.mState->HandleRoomLine(nullptr, "GAMECFG 44136fa355b3678a1146ad16f7e8649e94fb4fc21fe77e8310c060f61caaff8a 2", ts, reason) ||
			!client.mState->HandleRoomLine(nullptr, "GAMECFG_DATA 7b7d", ts, reason) ||
			!client.mState->HandleRoomLine(nullptr, "JOINED room1 0123456789abcdef0123456789abcdef", ts, reason))
			return fail("Online reconnect JOINED handshake failed: " + std::string(reason));
		if (!client.mState->joined || client.mState->reconnectAttempts != 0)
			return fail("JOINED did not reset reconnectAttempts to 0");
		client.mState->Disconnect(ts + 100);
		const uint64_t resetDelta = client.mState->retryAt - (ts + 100);
		if (resetDelta < 350 || resetDelta > 650)
			return fail(std::format("Backoff did not reset after JOINED: {}ms", resetDelta));
	}

	// 2) Online reconnect terminal blacklist codes must immediately close room with exact error code.
	for (const char* code : {"VOTE_KICKED", "COOP_HOST_KICKED", "SESSION", "NOT_FOUND", "CLOSED"})
	{
		auto state = std::make_unique<State>();
		state->roomMode = true;
		state->joinedBefore = true;
		state->joined = false;
		state->room.phase = 'P';
		state->room.serverAddress = "https://example.invalid";
		state->expectedRoom = "room1";
		state->token = "0123456789abcdef0123456789abcdef";
		state->disconnectedAt = 1000;
		state->transport = std::make_unique<CaptureTransport>();
		RelayClient client(std::move(state));

		std::string_view reason;
		if (!client.mState->HandleRoomLine(nullptr, std::string("ERR ") + code, 2000, reason))
			return fail(std::string("HandleRoomLine failed on terminal code ") + code);
		if (!client.IsRoomClosed() || client.GetRoom().phase != 'X' || client.TakeRoomError() != code)
			return fail(std::string("Online reconnect did not close immediately on terminal code ") + code);
	}

	// 3) LAN 3x WasConnectionRefused anti-regression: must still close on 3rd attempt.
	{
		auto state = std::make_unique<State>();
		state->roomMode = true;
		state->joinedBefore = true;
		state->joined = false;
		state->room.phase = 'P';
		state->disconnectedAt = SDL_GetTicks();
		state->makeTransport = [] {
			auto t = std::make_unique<CaptureTransport>();
			t->refused = true;
			t->failStart = true;
			return t;
		};
		RelayClient client(std::move(state));
		for (uint32_t i = 1; i <= 2; ++i)
		{
			client.mState->retryAt = 0;
			client.PollRoom(nullptr);
			if (client.IsRoomClosed() || client.mState->lanConnRefusedStreak != i)
				return fail("LAN 3x refused regression: closed early or miscounted streak");
		}
		client.mState->retryAt = 0;
		client.PollRoom(nullptr);
		if (!client.IsRoomClosed() || client.GetRoom().phase != 'X' || client.TakeRoomError() != "CLOSED")
			return fail("LAN 3x refused regression: 3rd attempt did not close with CLOSED");
	}

	// 4) Co-op 2P & pure Observer SYNC in-flight gating (waitingForSync), PING heartbeat, and recovery.
	for (bool isObserver : {false, true})
	{
		auto state = std::make_unique<State>();
		state->roomMode = true;
		state->joined = true;
		state->joinedBefore = true;
		state->hasRoomSnapshot = true;
		state->room.phase = 'P';
		state->room.coopRole = isObserver ? RelayCoop::Role::Solo : RelayCoop::Role::P2;
		state->room.observerSeat = isObserver ? 1 : 0;
		auto transport = std::make_unique<CaptureTransport>();
		auto* raw = transport.get();
		state->transport = std::move(transport);
		const uint64_t now = SDL_GetTicks();
		state->lastContact = now;
		state->nextHeartbeat = now + RelayHeartbeatMs;
		state->nextPoll = 0;
		RelayClient client(std::move(state));

		// First PollRoom sends SYNC 0 and sets waitingForSync.
		client.PollRoom(nullptr);
		if (!client.mState->waitingForSync || raw->sent.size() != 1 || raw->sent[0] != "SYNC 0\n")
			return fail(std::string(isObserver ? "Observer" : "P2") + " did not send initial SYNC 0 with waitingForSync");

		// Second PollRoom with nextPoll=0 must NOT send duplicate SYNC while waitingForSync is true.
		client.mState->nextPoll = 0;
		client.PollRoom(nullptr);
		if (raw->sent.size() != 1)
			return fail(std::string(isObserver ? "Observer" : "P2") + " sent duplicate SYNC while waitingForSync");

		// Unrelated OK (without sawRoomInSync / pendingSyncRev) must NOT clear waitingForSync.
		std::string_view reason;
		if (!client.mState->HandleRoomLine(nullptr, "OK", now + 100, reason) || !client.mState->waitingForSync)
			return fail("Unrelated OK prematurely cleared waitingForSync");

		// Heartbeat PING must still fire when lastContact is stale, while keeping waitingForSync intact.
		client.mState->lastContact = now > RelayHeartbeatMs ? now - RelayHeartbeatMs - 10 : 0;
		client.mState->nextHeartbeat = 0;
		client.PollRoom(nullptr);
		if (raw->sent.size() != 2 || raw->sent[1] != "PING\n" || !client.mState->waitingForSync)
			return fail(std::string(isObserver ? "Observer" : "P2") + " did not send PING or cleared waitingForSync");

		// SYNC_OK clears waitingForSync and allows next SYNC.
		client.mState->lastSyncRev = 5;
		if (!client.mState->HandleRoomLine(nullptr, "SYNC_OK 5", now + 200, reason) || client.mState->waitingForSync)
			return fail("SYNC_OK did not clear waitingForSync");
		client.mState->lastContact = SDL_GetTicks();
		client.mState->nextHeartbeat = client.mState->lastContact + RelayHeartbeatMs;
		client.mState->nextPoll = 0;
		client.PollRoom(nullptr);
		if (raw->sent.size() != 3 || raw->sent[2] != "SYNC 5\n" || !client.mState->waitingForSync)
			return fail("Did not resume SYNC after SYNC_OK");

		// Full snapshot ending with OK clears waitingForSync via sawRoomInSync.
		client.mState->sawRoomInSync = true;
		if (!client.mState->HandleRoomLine(nullptr, "OK", now + 300, reason) ||
			client.mState->waitingForSync || client.mState->sawRoomInSync)
			return fail("Snapshot trailing OK did not clear waitingForSync/sawRoomInSync");

		// Disconnect() clears both flags cleanly.
		client.mState->waitingForSync = true;
		client.mState->sawRoomInSync = true;
		client.mState->Disconnect(now + 400);
		if (client.mState->waitingForSync || client.mState->sawRoomInSync)
			return fail("Disconnect() did not clear waitingForSync/sawRoomInSync");
	}
	return true;
}

bool RelayClient::RunCoopSpectateGiftSelfTest(LawnApp& app, Board& board, std::string& outError,
	bool (*exchangeGift)(std::string_view, std::string&, std::string&))
{
	auto fail = [&](std::string msg) { outError = std::move(msg); return false; };
	using namespace RelayCoop;

	// 1) DualHudState gift-hud-v1 encode/decode roundtrip & backward compatibility.
	{
		DualHudState full{};
		full.stateVersion = 42;
		full.p1Sun = 250;
		full.p2Sun = 175;
		full.giftWaitSeconds = 2;
		full.giftHud = DualHudState::GiftHud{0x0AAAu, 50u};
		const auto defs = GetRelayPerkDefinitions();
		if (!defs.empty())
			full.heldAugments = std::vector<RelayPerkState::HeldPerk>{{&defs[0], RelayPerkQuality::Silver, 1, false}};
		full.slots.push_back({0, Role::P1, 0, static_cast<uint8_t>(SEED_PEASHOOTER), 255, 1, 1, 100, 0, 0, 0, 1, 1});
		full.slots.push_back({1, Role::P2, 0, static_cast<uint8_t>(SEED_SUNFLOWER), 255, 1, 1, 50, 0, 0, 0, 1, 2});

		const auto wireFull = EncodeHud(full);
		const auto decFull = DecodeHud(wireFull);
		if (!decFull || !decFull->giftHud || *decFull->giftHud != *full.giftHud || decFull->giftWaitSeconds != 2)
			return fail("DualHudState full gift-hud-v1 roundtrip failed");

		DualHudState minimal{};
		minimal.stateVersion = 7;
		minimal.p2Sun = 150;
		minimal.giftHud = DualHudState::GiftHud{0x002Au, 25u};
		const auto wireMin = EncodeHud(minimal);
		const auto decMin = DecodeHud(wireMin);
		if (!decMin || !decMin->giftHud || *decMin->giftHud != *minimal.giftHud)
			return fail("DualHudState minimal (extensions=0 + 4B) gift-hud-v1 roundtrip failed");

		DualHudState legacy{};
		legacy.stateVersion = 8;
		legacy.p1Sun = 100;
		legacy.p2Sun = 100;
		legacy.giftWaitSeconds = 1;
		const auto wireLegacy = EncodeHud(legacy);
		const auto decLegacy = DecodeHud(wireLegacy);
		if (!decLegacy || decLegacy->giftHud.has_value() || decLegacy->giftWaitSeconds != 1)
			return fail("DualHudState legacy (no giftHud) compatibility failed");

		// Malformed extensions=0 with non-4B trailing payload must be rejected.
		std::string badMin = wireMin;
		badMin.pop_back();
		if (DecodeHud(badMin).has_value())
			return fail("DecodeHud accepted malformed extensions=0 with 3 trailing bytes");
	}

	struct DummyCoopChannel final : RelayCoop::Channel
	{
		bool Active() const override { return true; }
		uint64_t Generation() const override { return 1; }
		bool Send(std::string_view) override { return true; }
		size_t Poll(std::span<char>) override { return 0; }
	};
	struct CaptureTransport final : RelayTransport
	{
		bool active = true;
		std::vector<std::string> sent;
		bool Start() override { active = true; return true; }
		bool IsActive() const override { return active; }
		std::size_t Poll(std::span<char>) override { return 0; }
		SendResult TrySend(std::string_view bytes) override
		{
			if (!active) return SendResult::Closed;
			sent.emplace_back(bytes);
			return SendResult::Queued;
		}
		std::size_t SendCapacity() const override { return 65536; }
		void Close() override { active = false; }
	};

	// 2) QueueCoopInput whitelist while 2P is spectating another seat & pure observer block.
	{
		auto st = std::make_unique<State>();
		st->roomMode = true;
		st->joined = true;
		st->hasRoomSnapshot = true;
		st->room.match = 5;
		st->room.phase = 'P';
		st->room.result = 'R';
		st->room.capacity = 2;
		st->room.self = 1;
		st->room.coopRole = Role::P2;
		st->room.cardGiftSeats = 0x3u;
		st->room.members = {
			RoomMember{1, 10, true, false, false, 0, "P1"},
			RoomMember{2, 20, true, false, false, 0, "P2Target"}
		};
		st->coop.role = Role::P2;
		st->coop.phase = Phase::Playing;
		st->coop.match = 5;
		st->coop.generation = 1;
		st->coop.control.peer = std::make_unique<DummyCoopChannel>();
		st->coop.hud = DualHudState{};
		st->spectator.pendingTarget = 2;
		RelayClient client(std::move(st));

		// IsSpectatingCoopDualHud must be false for 2P holding own coop.hud while watching Seat 2.
		if (client.IsSpectatingCoopDualHud())
			return fail("IsSpectatingCoopDualHud returned true for P2 watching Seat 2");

		// GiftSun (2B) & GiftCard (7B) allowed while spectating online Seat 2 with cardGiftSeats.
		std::string giftSun{static_cast<char>(InputAction::GiftSun), static_cast<char>(2)};
		if (!client.SendCoopInput(giftSun))
			return fail("QueueCoopInput blocked GiftSun while 2P spectating");
		std::string giftCard{static_cast<char>(InputAction::GiftCard), static_cast<char>(2), static_cast<char>(1)};
		AppendLE<uint32_t>(giftCard, 1u);
		if (!client.SendCoopInput(giftCard))
			return fail("QueueCoopInput blocked GiftCard while 2P spectating");

		// All battle lawn inputs must remain strictly blocked while spectating.
		std::string plant(8, 0);
		plant[0] = static_cast<char>(InputAction::Plant);
		std::string butter{static_cast<char>(InputAction::ButterRain), 1, 1};
		std::string pickup(13, 0);
		pickup[0] = static_cast<char>(InputAction::PickUp);
		std::string cannon(13, 0);
		cannon[0] = static_cast<char>(InputAction::FireCannon);
		std::string driftwood(17, 0);
		driftwood[0] = static_cast<char>(InputAction::SmashDriftwood);
		std::string lockCart{static_cast<char>(InputAction::LockCart), 0};
		std::string dropCard(7, 0);
		dropCard[0] = static_cast<char>(InputAction::PlantDropCard);
		for (const auto& blocked : {plant, butter, pickup, cannon, driftwood, lockCart, dropCard})
		{
			if (client.SendCoopInput(blocked))
				return fail("QueueCoopInput leaked a battle input while 2P spectating");
		}

		// Target without cardGiftSeats bit -> GiftCard must be blocked.
		client.mState->room.cardGiftSeats = 0x1u;
		client.mState->coop.clickCooldownUntilMs.clear();
		client.mState->coop.pendingInputs.clear();
		if (client.SendCoopInput(giftCard))
			return fail("QueueCoopInput allowed GiftCard to target lacking cardGiftSeats");

		// Pure observer -> both GiftSun & GiftCard must be blocked, and migrated observer with stale coop.hud
		// must report IsSpectatingCoopDualHud() == false and have coop.hud cleared by PumpCoop.
		client.mState->room.cardGiftSeats = 0x3u;
		client.mState->room.observerSeat = 1;
		client.mState->coop.clickCooldownUntilMs.clear();
		if (client.SendCoopInput(giftSun) || client.SendCoopInput(giftCard))
			return fail("QueueCoopInput allowed gift from pure observer");
		client.mState->room.coopRole = Role::Solo;
		client.mState->coop.partnerHeldAugments = true;
		client.mState->coop.seat = 1;
		client.mState->spectator.pendingTarget = 2;
		if (client.IsSpectatingCoopDualHud())
			return fail("IsSpectatingCoopDualHud returned true for migrated pure observer with stale coop.hud");
		client.mState->PumpCoop(Phase::Playing, nullptr, app);
		if (client.CoopHud().has_value() || client.mState->coop.role != Role::Solo ||
			client.mState->coop.seat != 0 || client.mState->coop.partnerHeldAugments)
			return fail("PumpCoop did not clear coop.hud/role/seat/partnerHeldAugments for observerSeat");

		// Solo player watching a Co-op Seat 2 holding Seat 2's coop.hud -> IsSpectatingCoopDualHud must be true.
		client.mState->room.observerSeat = 0;
		client.mState->room.coopRole = Role::Solo;
		client.mState->coop.role = Role::Spectator;
		client.mState->coop.seat = 2;
		client.mState->coop.hud = DualHudState{};
		client.mState->spectator.pendingTarget = 2;
		if (!client.IsSpectatingCoopDualHud())
			return fail("IsSpectatingCoopDualHud returned false for Solo watching Co-op Seat 2");

		// Solo player switching directly from Co-op Seat 2 to Solo Seat 3 before PumpCoop runs -> must be false.
		client.mState->spectator.pendingTarget = 3;
		if (client.IsSpectatingCoopDualHud())
			return fail("IsSpectatingCoopDualHud returned true when coop.seat != spectator.pendingTarget");
	}

	// Drive the actual P2 widget with the board-generated gift-hud-v1 frame. CoopStageWidget::MouseDown -> MouseUp must emit 7-byte GiftCard when a hidden
	//    DIALOG_RELAY_LOBBY is in mDialogMap (GetDialogCount() >= 1 && !HasVisibleDialog()),
	//    and must block when a real visible dialog is open (HasVisibleDialog() == true).
	auto clickGift = [&](const DualHudState& source, std::string& result) -> bool
	{
		auto savedRelay = std::move(app.mRelay);
		const bool savedFocus = app.mWidgetManager ? app.mWidgetManager->mHasFocus : false;
		const bool hadLobby = app.mDialogMap.contains(Dialogs::DIALOG_RELAY_LOBBY);
		Sexy::Dialog* savedLobby = hadLobby ? app.mDialogMap[Dialogs::DIALOG_RELAY_LOBBY] : nullptr;
		Sexy::Dialog hiddenLobby(nullptr, nullptr, Dialogs::DIALOG_RELAY_LOBBY, true, "", "", "", Sexy::Dialog::BUTTONS_NONE);
		hiddenLobby.mVisible = false;
		app.mDialogMap[Dialogs::DIALOG_RELAY_LOBBY] = &hiddenLobby;

		auto st = std::make_unique<State>();
		st->roomMode = true;
		st->joined = true;
		st->hasRoomSnapshot = true;
		st->room.match = 1;
		st->room.phase = 'P';
		st->room.result = 'R';
		st->room.capacity = 2;
		st->room.self = 1;
		st->room.coopRole = Role::P2;
		st->room.cardGiftSeats = 0x3u;
		st->room.members = {
			RoomMember{1, 10, true, false, false, 0, "P1"},
			RoomMember{2, 20, true, false, false, 0, "Seat2"}
		};
		st->coop.role = Role::P2;
		st->coop.phase = Phase::Playing;
		st->coop.match = 1;
		st->coop.generation = 1;
		st->coop.control.peer = std::make_unique<DummyCoopChannel>();
		st->spectator.pendingTarget = 2;
		st->spectator.activeTarget = 2;
		st->spectator.lastFrameAt = SDL_GetTicks();

		st->coop.hud = DecodeHud(EncodeHud(source));
		app.mRelay = std::unique_ptr<RelayClient>(new RelayClient(std::move(st)));

		CoopStageWidget widget(&app);
		widget.mWidgetManager = app.mWidgetManager.get();
		if (app.mWidgetManager)
			app.mWidgetManager->mHasFocus = true;

		struct FaultAGuard
		{
			LawnApp& app;
			CoopStageWidget& widget;
			std::unique_ptr<RelayClient>& savedRelay;
			bool savedFocus, hadLobby;
			Sexy::Dialog* savedLobby;
			~FaultAGuard()
			{
				widget.mWidgetManager = nullptr;
				if (app.mWidgetManager)
					app.mWidgetManager->mHasFocus = savedFocus;
				if (hadLobby)
					app.mDialogMap[Dialogs::DIALOG_RELAY_LOBBY] = savedLobby;
				else
					app.mDialogMap.erase(Dialogs::DIALOG_RELAY_LOBBY);
				app.mRelay = std::move(savedRelay);
			}
		} guard{app, widget, savedRelay, savedFocus, hadLobby, savedLobby};

		if (app.GetDialogCount() < 1 || app.HasVisibleDialog())
			return fail("Fault A test setup expected hidden DIALOG_RELAY_LOBBY (GetDialogCount >= 1 && !HasVisibleDialog)");

		const auto* display = app.mGLInterface.get();
		const Sexy::Rect vp = display ? display->GetLogicalViewport() : Sexy::Rect(0, 0, BOARD_WIDTH, BOARD_HEIGHT);
		const Sexy::Rect safe = display ? display->GetSafeLogicalArea() : vp;
		const int safeLeft = std::clamp(safe.mX - vp.mX, 0, 48);
		const Sexy::Rect chatEntry(vp.mX + safeLeft + 10, vp.mY + vp.mHeight - 48 - 10, 48, 48);
		const int bankH = IMAGE_SEEDBANK ? IMAGE_SEEDBANK->GetHeight() : 87;
		const auto bank = Board::ComputeSpectatorGiftBankLayout(safe, chatEntry, 0, 0, SEED_BANK_OFFSET_X_END, 2, bankH);
		const int clickX = bank.cards.mX + bank.pitch + bank.pitch / 2;
		const int clickY = bank.cards.mY + bank.cards.mHeight / 2;
		if (bank.HitSlot(clickX, clickY) != 1)
			return fail("Fault A test click coordinate missed second P2 gift slot");

		auto& live = app.mRelay->mState->coop;
		if (!live.hud || !live.hud->giftHud || live.hud->giftHud != source.giftHud || live.hud->slots.size() != 4)
			return fail("Board gift HUD failed round trip");
		for (int change = 0; change < 4; ++change)
		{
			widget.MouseDown(clickX, clickY, 0, 1);
			auto& card = live.hud->slots[3];
			const auto original = card;
			if (change == 0) ++card.version;
			if (change == 1) card.seed = SEED_PEASHOOTER;
			if (change == 2) card.imitater = SEED_SUNFLOWER;
			if (change == 3) ++card.price;
			widget.MouseUp(clickX, clickY, 0, 1);
			if (!live.pendingInputs.empty())
				return fail("P2 sent a gift after the pressed card changed");
			card = original;
		}
		widget.MouseDown(clickX, clickY, 0, 1);
		widget.MouseUp(clickX, clickY, 0, 1);
		if (app.mRelay->mState->coop.pendingInputs.size() != 1)
			return fail("Fault A: CoopStageWidget::MouseUp blocked GiftCard with hidden DIALOG_RELAY_LOBBY");
		const auto& payload = app.mRelay->mState->coop.pendingInputs.front().payload;
		if (payload.size() != 7 ||
			static_cast<InputAction>(payload[0]) != InputAction::GiftCard ||
			static_cast<uint8_t>(payload[1]) != 2 ||
			static_cast<uint8_t>(payload[2]) != 3)
			return fail("Fault A: emitted GiftCard payload header/size mismatch");
		uint32_t ver = 0;
		for (int b = 0; b < 4; ++b)
			ver |= static_cast<uint32_t>(static_cast<uint8_t>(payload[3 + b])) << (8 * b);
		if (ver != source.slots[3].version)
			return fail("Fault A: emitted GiftCard slot version mismatch");

		result = payload;

		// Now show a real visible dialog -> MouseUp must block GiftCard.
		hiddenLobby.mVisible = true;
		app.mRelay->mState->coop.pendingInputs.clear();
		app.mRelay->mState->coop.clickCooldownUntilMs.clear();
		if (!app.HasVisibleDialog())
			return fail("Fault A test expected HasVisibleDialog() == true when dialog is visible");
		widget.MouseDown(clickX, clickY, 0, 1);
		widget.MouseUp(clickX, clickY, 0, 1);
		if (!app.mRelay->mState->coop.pendingInputs.empty())
			return fail("Fault A: CoopStageWidget::MouseUp leaked GiftCard while a visible dialog was open");
		return true;
	};

	// 3 & 4) 1P authoritative ApplyCoopBattleInput (GiftSun cooldown, FlowerDiscount GiftCard, GoldMagnet giftableMask,
	//        CoopPartnerTakeover 1P-only restriction, and REFUND attribution without cooldown rollback).
	{
		auto savedRelay = std::move(app.mRelay);
		const uint64_t savedMatchId = app.mRelayMatchId;
		const auto savedScene = app.mGameScene;
		const RelayPerkState savedPerks = app.mRelayPerks;
		const int savedSun0 = board.mCoopSun[0];
		const int savedSun1 = board.mCoopSun[1];
		const int savedSunMoney = board.mSunMoney;
		const bool savedPaused = board.mPaused;
		const bool savedComplete = board.mLevelComplete;
		const int savedFade = board.mBoardFadeOutCounter;
		const bool savedFlower0 = board.mFlowerDiscountReady[0];
		const bool savedFlower1 = board.mFlowerDiscountReady[1];
		const int savedPackets = board.mSeedBank->mNumPackets;
		const SeedPacket savedSlot0 = board.mSeedBank->mSeedPackets[0];
		const SeedPacket savedSlot1 = board.mSeedBank->mSeedPackets[1];
		const SeedPacket savedSlot2 = board.mSeedBank->mSeedPackets[2];
		const SeedPacket savedSlot3 = board.mSeedBank->mSeedPackets[3];
		struct RestoreGuard
		{
			LawnApp& app;
			Board& board;
			std::unique_ptr<RelayClient>& savedRelay;
			uint64_t savedMatchId;
			GameScenes savedScene;
			RelayPerkState savedPerks;
			int savedSun0, savedSun1, savedSunMoney, savedFade, savedPackets;
			bool savedPaused, savedComplete, savedFlower0, savedFlower1;
			SeedPacket savedSlot0, savedSlot1, savedSlot2, savedSlot3;
			~RestoreGuard()
			{
				app.mRelay = std::move(savedRelay);
				app.mRelayMatchId = savedMatchId;
				app.mGameScene = savedScene;
				app.mRelayPerks = savedPerks;
				board.mCoopSun[0] = savedSun0;
				board.mCoopSun[1] = savedSun1;
				board.mSunMoney = savedSunMoney;
				board.mPaused = savedPaused;
				board.mLevelComplete = savedComplete;
				board.mBoardFadeOutCounter = savedFade;
				board.mFlowerDiscountReady[0] = savedFlower0;
				board.mFlowerDiscountReady[1] = savedFlower1;
				board.mSeedBank->mNumPackets = savedPackets;
				board.mSeedBank->mSeedPackets[0] = savedSlot0;
				board.mSeedBank->mSeedPackets[1] = savedSlot1;
				board.mSeedBank->mSeedPackets[2] = savedSlot2;
				board.mSeedBank->mSeedPackets[3] = savedSlot3;
			}
		} guard{app, board, savedRelay, savedMatchId, savedScene, savedPerks, savedSun0, savedSun1, savedSunMoney,
			savedFade, savedPackets, savedPaused, savedComplete, savedFlower0, savedFlower1,
			savedSlot0, savedSlot1, savedSlot2, savedSlot3};

		auto st = std::make_unique<State>();
		st->roomMode = true;
		st->joined = true;
		st->ready = true;
		st->hasRoomSnapshot = true;
		st->match = 'R';
		st->seat = 1;
		st->room.match = 1;
		st->room.phase = 'P';
		st->room.result = 'R';
		st->room.capacity = 2;
		st->room.self = 1;
		st->room.coopRole = Role::P1;
		st->room.cardGiftSeats = 0x3u;
		st->room.cardHexSeats = 0x3u;
		RoomMember selfM{1, 10, true, false, false, 0, "P1"};
		selfM.coopPartner = CoopPartner{11, true, false, 0, 0, "P2"};
		st->room.members = {selfM, RoomMember{2, 20, true, false, false, 0, "Seat2"}};
		st->teammates = {{2, true}};
		st->transport = std::make_unique<CaptureTransport>();
		app.mRelay = std::unique_ptr<RelayClient>(new RelayClient(std::move(st)));
		app.mRelayMatchId = 1;

		app.mGameScene = SCENE_PLAYING;
		board.mPaused = false;
		board.mLevelComplete = false;
		board.mBoardFadeOutCounter = -1;
		board.mSeedBank->mNumPackets = 4;
		auto setupSlot = [&](int idx, SeedType seed) {
			auto& p = board.mSeedBank->mSeedPackets[idx];
			p.mBoard = &board;
			p.mApp = &app;
			p.mIndex = idx;
			p.mPacketType = seed;
			p.mImitaterType = SEED_NONE;
			p.mActive = true;
			p.mRefreshing = false;
			p.mRefreshCounter = 0;
			p.mRefreshTime = 0;
			p.mCharges = 1;
			p.mMaxCharges = 1;
			p.mSlotMachineCountDown = 0;
			p.mSlotMachineFlipTicks = 0;
			p.mCoopSlotVersion = 10u + static_cast<uint32_t>(idx);
		};
		setupSlot(0, SEED_PEASHOOTER);
		setupSlot(1, SEED_PEASHOOTER);
		setupSlot(2, SEED_SUNFLOWER);
		setupSlot(3, SEED_GOLD_MAGNET);

		// A) GiftSun: reserves 100 from P2, CoopHud().p2Sun immediately reflects 200 - 100 = 100,
		//    and a second GiftSun while pending/cooling returns ToolCoolingDown (not InvalidTarget).
		board.mCoopSun[0] = board.mSunMoney = 400;
		board.mCoopSun[1] = 200;
		std::string gs{static_cast<char>(InputAction::GiftSun), static_cast<char>(2)};
		if (board.ApplyCoopBattleInput(gs) != Result::Applied)
			return fail("ApplyCoopBattleInput GiftSun failed with 200 P2 sun");
		if (app.mRelay->ReservedSun(1) != SunGiftCost || board.CoopHud().p2Sun != 100)
			return fail("CoopHud().p2Sun did not subtract ReservedSun(1)");
		if (board.ApplyCoopBattleInput(gs) != Result::ToolCoolingDown)
			return fail("Second GiftSun while in-flight/cooldown did not return ToolCoolingDown");
		board.mCoopSun[1] = 50;
		if (board.ApplyCoopBattleInput(gs) != Result::InsufficientSun)
			return fail("GiftSun with insufficient P2 sun did not return InsufficientSun");

		// Clear pending GiftSun for GiftCard tests.
		app.mRelay->mState->pending.clear();
		app.mRelay->mState->nextSunGiftAt = 0;

		// B) FlowerDiscount ready on P2: CoopHud().slots[1].price stays discounted, giftHud.p2GiftFlowerOffset > 0,
		//    ApplyCoopBattleInput enforces undiscounted PlantingCost(false) + 50,
		//    and GoldMagnet (slot 3) with 0 Magnet-shrooms still has giftableMask bit 3 set.
		const auto defs = GetRelayPerkDefinitions();
		const auto flowerDef = std::ranges::find(defs, RelayPerkEffect::FlowerDiscount, &RelayPerkDefinition::effect);
		if (flowerDef == defs.end()) return fail("Missing FlowerDiscount perk");
		{
			app.AddRelayPerk(*flowerDef, RelayPerkQuality::Gold);
			const int discount = app.GetRelayPerks().FlowerDiscountSun();
			board.mFlowerDiscountReady[1] = true;
			board.mCoopSun[1] = 150 - std::min(discount, 25); // strictly below 150 (100 + 50), above discounted + 50
			const auto hudLow = board.CoopHud();
			if (!hudLow.giftHud || hudLow.giftHud->p2GiftFlowerOffset != static_cast<uint16_t>(discount))
				return fail("CoopHud().giftHud->p2GiftFlowerOffset mismatch");
			if (hudLow.slots[1].price != static_cast<uint16_t>(std::max(0, 100 - discount)))
				return fail("CoopHud().slots[1].price did not preserve FlowerDiscount for normal planting");
			if ((hudLow.giftHud->giftableMask & (1u << 1)) != 0)
				return fail("giftableMask incorrectly marked P2 slot 1 giftable when P2 sun < PlantingCost(false)+50");

			std::string gc1{static_cast<char>(InputAction::GiftCard), static_cast<char>(2), static_cast<char>(1)};
			AppendLE<uint32_t>(gc1, board.mSeedBank->mSeedPackets[1].mCoopSlotVersion);
			if (board.ApplyCoopBattleInput(gc1) != Result::InsufficientSun)
				return fail("ApplyCoopBattleInput GiftCard did not enforce undiscounted PlantingCost(false)+50");

			// With 150 sun: both slot 1 (100+50) and slot 3 GoldMagnet (50+50, 0 Magnet-shrooms) are giftable.
			board.mCoopSun[1] = 150;
			const auto hudReady = board.CoopHud();
			if ((hudReady.giftHud->giftableMask & (1u << 1)) == 0)
				return fail("giftableMask did not mark P2 slot 1 giftable at 150 sun");
			if ((hudReady.giftHud->giftableMask & (1u << 3)) == 0)
				return fail("giftableMask failed to mark P2 GoldMagnet slot 3 giftable without Magnet-shroom");

			// Test GoldMagnet GiftCard succeeds.
			std::string gc3;
			if (!clickGift(hudReady, gc3)) return false;
			if (board.ApplyCoopBattleInput(gc3) != Result::Applied)
				return fail("ApplyCoopBattleInput failed for P2 GoldMagnet without Magnet-shroom");

			// C) GIFTED + REFUND attribution: debit & refund affect mCoopSun[1] ONLY, never mCoopSun[0],
			//    and REFUND does not roll back slot 3 cooldown.
			if (app.mRelay->mState->pending.empty())
				return fail("GiftCard did not enqueue pending request");
			const uint64_t giftId = app.mRelay->mState->pending.begin()->first;
			const int giftCost = app.mRelay->mState->pending.begin()->second.reservedSun;
			const int p1Before = board.mCoopSun[0];
			const int p2Before = board.mCoopSun[1];
			std::string ack, refund;
			if (giftCost != 100 || !exchangeGift(app.mRelay->mState->pending.begin()->second.line, ack, refund) ||
				ack != std::format("GIFTED {}", giftId) || refund != std::format("REFUND {} {}", giftId, giftCost))
				return fail("RoomState rejected the board gift or refunded the wrong amount");
			if (!app.mRelay->mState->HandleLine(&board, ack))
				return fail("HandleLine(GIFTED) failed");
			if (board.mCoopSun[0] != p1Before || board.mCoopSun[1] != p2Before - giftCost)
				return fail("ApplyGiftDebits did not debit mCoopSun[1] exclusively");
			if (board.mSeedBank->mSeedPackets[3].mActive || !board.mSeedBank->mSeedPackets[3].mRefreshing)
				return fail("ApplyGiftDebits did not trigger cooldown on gifted P2 packet");

			if (!app.mRelay->mState->HandleLine(&board, refund) || !app.mRelay->mState->HandleLine(&board, refund))
				return fail("HandleLine(REFUND) failed");
			if (board.mCoopSun[0] != p1Before || board.mCoopSun[1] != p2Before)
				return fail("ApplyGiftRefunds did not refund exclusively to mCoopSun[1]");
			if (board.mSeedBank->mSeedPackets[3].mActive || !board.mSeedBank->mSeedPackets[3].mRefreshing)
				return fail("ApplyGiftRefunds unexpectedly rolled back card cooldown");
		}

		// D) CoopPartnerTakeover(): 1P (sender=0) still cannot gift P2 slot 1 while spectating, can gift P1 slot 0.
		app.mRelay->mState->room.members[0].coopPartner->takeover = true;
		app.mRelay->mState->spectator.pendingTarget = 2;
		app.mRelay->mState->spectator.pendingPeerId = 20;
		app.mRelay->mState->spectator.activeTarget = 2;
		app.mRelay->mState->spectator.lastFrameAt = SDL_GetTicks();
		board.mCoopSun[0] = board.mSunMoney = 400;
		if (app.mRelay->CanGiftPlant(board, 2, 1, 0))
			return fail("CanGiftPlant allowed 1P to gift P2 slot during CoopPartnerTakeover");
		if (!app.mRelay->CanGiftPlant(board, 2, 0, 0))
			return fail("CanGiftPlant rejected 1P own slot 0 during CoopPartnerTakeover");

		// Press a real P1 packet, let the automatic roll finish, then release on the same slot.
		const auto machine = std::ranges::find(defs, RelayPerkEffect::SlotMachine, &RelayPerkDefinition::effect);
		if (machine == defs.end()) return fail("Missing SlotMachine perk");
		app.AddRelayPerk(*machine, RelayPerkQuality::Gold);
		auto& view = app.mRelay->mState->spectator;
		view.display.emplace();
		view.displayPeerId = view.pendingPeerId;
		view.displayMatch = app.mRelayMatchId;
		auto& card = board.mSeedBank->mSeedPackets[0];
		card.mWidth = 50;
		card.mHeight = 70;
		const auto bonus = card.GetRelaySlotMachineBonus();
		if (!bonus.slotCount || !app.UsesRelayCombatRules()) return fail("Slot machine not active");
		card.mSlotMachineIdleTicks = bonus.idleTicks - 1;
		const auto bank = Board::ComputeSpectatorGiftBankLayout({0, 0, 800, 600}, {10, 542, 48, 48},
			board.mX, board.mY, board.GetSeedBankHudX(), 2, IMAGE_SEEDBANK ? IMAGE_SEEDBANK->GetHeight() : 87);
		const int x = bank.cards.mX + bank.pitch / 2, y = bank.cards.mY + bank.cards.mHeight / 2;
		if (!board.HandleRelaySpectatorClick(x, y, 1, -1) || board.mSpectatorGiftSlot != 0)
			return fail("P1 press missed slot 0");
		const auto version = card.mCoopSlotVersion;
		card.Update();
		if (card.mCoopSlotVersion == version || card.mPacketType == SEED_PEASHOOTER || !card.mSlotMachineFlipTicks)
			return fail("Idle packet failed to roll");
		for (int tick = 0; tick < 24; ++tick) card.Update();
		if (!app.mRelay->CanGiftPlant(board, 2, 0, 0)) return fail("Rolled card should be giftable again");
		board.MouseUp(x, y, 1);
		if (board.mSpectatorGiftSlot != -1 || !app.mRelay->mState->pending.empty() ||
			app.mRelay->ReservedSun(0) || board.mCoopSun[0] != 400 || !card.mActive)
			return fail("P1 gifted a replacement card after a roll");
		if (!board.HandleRelaySpectatorClick(x, y, 1, -1)) return fail("Failed to press rolled card");
		board.MouseUp(x, y, 1);
		if (app.mRelay->mState->pending.size() != 1) return fail("Fresh P1 click should send the rolled card");

		// E) StageClear & UI overlay hover-collect regression (1P host + 2P CoopStageWidget):
		{
			struct MuteGuard
			{
				LawnApp& app;
				bool prevMute;
				bool prevSwipe;
				explicit MuteGuard(LawnApp& a)
					: app(a), prevMute(a.mMuteSoundsForCutscene), prevSwipe(a.mClientSettings.mSwipeCollectCoins)
				{
					app.mMuteSoundsForCutscene = true;
					app.mClientSettings.mSwipeCollectCoins = true;
				}
				~MuteGuard()
				{
					app.mMuteSoundsForCutscene = prevMute;
					app.mClientSettings.mSwipeCollectCoins = prevSwipe;
				}
			} muteGuard(app);

			auto& st = *app.mRelay->mState;
			st.room.members[0].coopPartner->takeover = false;
			st.spectator.display.reset();
			st.spectator.pendingTarget = 0;
			st.spectator.activeTarget = 0;
			st.room.observerSeat = 0;
			st.room.coopRole = Role::P1;
			st.coop.role = Role::P1;
			st.coop.phase = Phase::Settling;
			st.room.gameMode = GameMode::Race;
			st.room.phase = 'F';
			st.room.finish = FinishKind::StageClear;
			st.coop.pause = {};
			st.paused = false;
			st.manual = false;
			app.mRelayMatchId = st.room.match;
			app.mGameScene = SCENE_PLAYING;
			board.mPaused = false;
			board.mLevelComplete = false;
			board.mLevelAwardSpawned = false;
			board.mBoardFadeOutCounter = -1;
			board.mSeedBank->mNumPackets = 0;
			board.mCoins.DataArrayFreeAll();

			auto makeTestCoin = [&](CoinType type, float x, float y) -> Coin* {
				auto* c = board.mCoins.DataArrayAlloc();
				c->mApp = &app;
				c->mBoard = &board;
				c->mType = type;
				c->mCoinMotion = COIN_MOTION_COIN;
				c->mPosX = x;
				c->mPosY = y;
				c->mWidth = 78;
				c->mHeight = 78;
				c->mScale = 1.0f;
				c->mVisible = true;
				c->mDead = false;
				c->mIsBeingCollected = false;
				c->mAttachmentID = ATTACHMENTID_NULL;
				return c;
			};

			auto* cSun = makeTestCoin(COIN_SUN, 360.0f, 200.0f);
			auto* cVisual = makeTestCoin(COIN_GOLD, 300.0f, 200.0f);
			cVisual->mVisualOnlyNoCredit = true;
			auto* cBag = makeTestCoin(COIN_AWARD_MONEY_BAG, 420.0f, 400.0f);
			cBag->mIsRelayVariantMoneyBag = true;
			auto* cDrop = makeTestCoin(COIN_USABLE_SEED_PACKET, 240.0f, 260.0f);
			cDrop->mUsableSeedType = SEED_PEASHOOTER;

			const auto hotspots = board.CoopHotspots();
			if (hotspots.size() != 1 || hotspots[0].action != InputAction::PickUp ||
				hotspots[0].netId != board.mCoins.DataArrayGetID(cSun))
				return fail("1P CoopHotspots during StageClear must emit only PickUp for normal sun/coins");

			std::string pickup(5, 0);
			pickup[0] = static_cast<char>(InputAction::PickUp);
			const uint32_t sunId = static_cast<uint32_t>(board.mCoins.DataArrayGetID(cSun));
			std::memcpy(pickup.data() + 1, &sunId, sizeof(sunId));
			if (board.ApplyCoopBattleInput(pickup) != Result::Applied || !cSun->mIsBeingCollected)
				return fail("1P ApplyCoopBattleInput rejected PickUp during StageClear");
			std::string lockCart{static_cast<char>(InputAction::LockCart), 0};
			if (board.ApplyCoopBattleInput(lockCart) != Result::StalePhase)
				return fail("1P ApplyCoopBattleInput allowed non-PickUp action during StageClear");

			// 1P non-paused KickVote: Score Prep BoardTopBar & Race Playing PlayingModal block locally, allow exposed lawn.
			st.kickVote = {};
			st.kickVote.active = true;
			st.kickVote.seq = 1;
			st.kickVote.targetSeat = 2;
			st.kickVote.total = 2;
			st.kickVote.endsAt = SDL_GetTicks() + 20000;
			st.room.gameMode = GameMode::Score;
			st.room.phase = 'R';
			st.room.finish = FinishKind::None;
			if (board.CanHoverCollectCoinAt(400, 120))
				return fail("1P CanHoverCollectCoinAt allowed hover inside visible KickVote BoardTopBar");
			if (!board.CanHoverCollectCoinAt(400, 320))
				return fail("1P CanHoverCollectCoinAt blocked open lawn outside KickVote BoardTopBar");
			st.room.gameMode = GameMode::Race;
			st.room.phase = 'P';
			if (board.CanHoverCollectCoinAt(400, 250))
				return fail("1P CanHoverCollectCoinAt allowed hover inside visible KickVote PlayingModal");
			if (!board.CanHoverCollectCoinAt(100, 450))
				return fail("1P CanHoverCollectCoinAt blocked open lawn outside KickVote PlayingModal");
			st.kickVote = {};

			// 1P open bottom-left Chat drawer: inside drawer (X<=278) blocked, exposed right lawn allowed & not swallowed.
			{
				struct ChatGuard
				{
					LawnApp& app;
					Board& board;
					Board* prevBoard;
					bool prevShow;
					Sexy::Rect prevSrc;
					Sexy::Rect prevDst;
					ChatGuard(LawnApp& a, Board& b)
						: app(a), board(b), prevBoard(a.mBoard), prevShow(a.mClientSettings.mShowInGameChat),
						  prevSrc(a.mWidgetManager->mMouseSourceRect), prevDst(a.mWidgetManager->mMouseDestRect)
					{
						app.mBoard = &board;
						app.mClientSettings.mShowInGameChat = true;
						app.mWidgetManager->mMouseSourceRect = Sexy::Rect(0, 0, BOARD_WIDTH, BOARD_HEIGHT);
						app.mWidgetManager->mMouseDestRect = Sexy::Rect(0, 0, BOARD_WIDTH, BOARD_HEIGHT);
					}
					~ChatGuard()
					{
						Chat::Close(board);
						app.mBoard = prevBoard;
						app.mClientSettings.mShowInGameChat = prevShow;
						app.mWidgetManager->mMouseSourceRect = prevSrc;
						app.mWidgetManager->mMouseDestRect = prevDst;
					}
				} chatGuard(app, board);

				Sexy::Image chatSurf;
				chatSurf.mWidth = BOARD_WIDTH;
				chatSurf.mHeight = BOARD_HEIGHT;
				Sexy::Graphics chatG(&chatSurf);
				Chat::Draw(board, &chatG);

				SDL_Event downEv{};
				downEv.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
				downEv.button.button = SDL_BUTTON_LEFT;
				downEv.button.x = 34.0f;
				downEv.button.y = 566.0f;
				Chat::Event(downEv);
				SDL_Event upEv = downEv;
				upEv.type = SDL_EVENT_MOUSE_BUTTON_UP;
				Chat::Event(upEv);
				if (!Chat::IsOpen() || Chat::Captured())
					return fail("Chat drawer failed to open cleanly on entry button click");
				if (board.CanHoverCollectCoinAt(120, 480))
					return fail("1P CanHoverCollectCoinAt allowed hover inside open left Chat drawer");
				if (!board.CanHoverCollectCoinAt(500, 300))
					return fail("1P CanHoverCollectCoinAt blocked exposed right lawn while Chat drawer open");
				SDL_Event moveEv{};
				moveEv.type = SDL_EVENT_MOUSE_MOTION;
				moveEv.motion.x = 500.0f;
				moveEv.motion.y = 300.0f;
				if (Chat::Event(moveEv))
					return fail("Chat::Event swallowed mouse motion on exposed right lawn while open");
			}

			// 2P CoopStageWidget::CanHoverCollectCoinAt across StageClear, Playing, modals, and hard-blocks.
			CoopStageWidget coopWidget(&app);
			st.room.gameMode = GameMode::Race;
			st.room.coopRole = Role::P2;
			st.coop.role = Role::P2;
			st.coop.phase = Phase::Settling;
			st.room.phase = 'F';
			st.room.finish = FinishKind::StageClear;
			if (!coopWidget.CanHoverCollectCoinAt(400, 200) || !coopWidget.CanHoverCollectCoinAt(140, 420))
				return fail("2P CanHoverCollectCoinAt blocked StageClear inside/outside tomb");
			const auto menuR = CoopHudView::MenuRect(app);
			if (coopWidget.CanHoverCollectCoinAt(menuR.mX + 8, menuR.mY + 8))
				return fail("2P CanHoverCollectCoinAt allowed hover inside MenuRect");
			st.room.finish = FinishKind::Victory;
			if (coopWidget.CanHoverCollectCoinAt(400, 300))
				return fail("2P CanHoverCollectCoinAt allowed hover during Victory");
			st.room.finish = FinishKind::StageClear;
			st.coop.phase = Phase::Transition;
			if (coopWidget.CanHoverCollectCoinAt(400, 300))
				return fail("2P CanHoverCollectCoinAt allowed hover during Transition");
			st.coop.phase = Phase::Playing;
			st.room.phase = 'P';
			st.room.finish = FinishKind::None;
			if (!coopWidget.CanHoverCollectCoinAt(400, 300))
				return fail("2P CanHoverCollectCoinAt blocked normal Playing open lawn");
			st.coop.pause.paused = true;
			if (coopWidget.CanHoverCollectCoinAt(400, 300))
				return fail("2P CanHoverCollectCoinAt allowed hover while CoopPause active");
			st.coop.pause.paused = false;
			st.room.observerSeat = 1;
			if (coopWidget.CanHoverCollectCoinAt(400, 300))
				return fail("2P CanHoverCollectCoinAt allowed hover for pure observer");
			st.room.observerSeat = 0;
			st.spectator.pendingTarget = 2;
			if (coopWidget.CanHoverCollectCoinAt(400, 300))
				return fail("2P CanHoverCollectCoinAt allowed hover while spectating teammate");
			st.spectator.pendingTarget = 0;

			Sexy::Dialog hiddenLobby(nullptr, nullptr, Dialogs::DIALOG_RELAY_LOBBY, true, "", "", "", Sexy::Dialog::BUTTONS_NONE);
			hiddenLobby.mVisible = false;
			app.mDialogMap[Dialogs::DIALOG_RELAY_LOBBY] = &hiddenLobby;
			if (!coopWidget.CanHoverCollectCoinAt(400, 300))
				return fail("2P CanHoverCollectCoinAt blocked by hidden DIALOG_RELAY_LOBBY");
			hiddenLobby.mVisible = true;
			if (coopWidget.CanHoverCollectCoinAt(400, 300))
				return fail("2P CanHoverCollectCoinAt allowed hover while visible dialog open");
			app.mDialogMap.erase(Dialogs::DIALOG_RELAY_LOBBY);

			board.mCoins.DataArrayFreeAll();
		}
	}
	return true;
}

bool RelayClient::RunYetiLootCompatSelfTest(LawnApp& app, Board& board, std::string& outError)
{
	auto fail = [&](std::string msg) {
		outError = std::move(msg);
		return false;
	};

	struct CaptureTransport final : RelayTransport
	{
		bool active = true;
		bool Start() override { active = true; return true; }
		bool IsActive() const override { return active; }
		std::size_t Poll(std::span<char>) override { return 0; }
		SendResult TrySend(std::string_view) override { return active ? SendResult::Queued : SendResult::Closed; }
		std::size_t SendCapacity() const override { return 65536; }
		void Close() override { active = false; }
	};

	struct ScopeGuard
	{
		LawnApp& app;
		Board& board;
		std::unique_ptr<RelayClient> savedRelay;
		uint64_t savedMatchId;
		bool savedAugmentTest;
		AugmentTestRunMode savedRunMode;
		::GameMode savedGameMode;
		GameScenes savedScene;
		Board* savedBoard;
		int savedBpAccum;
		RelayPerkState savedPerks;
		bool savedMute;

		ScopeGuard(LawnApp& a, Board& b)
			: app(a), board(b), savedRelay(std::move(a.mRelay)), savedMatchId(a.mRelayMatchId),
			  savedAugmentTest(a.mAugmentTestActive), savedRunMode(a.mAugmentTest.runMode),
			  savedGameMode(a.mGameMode), savedScene(a.mGameScene), savedBoard(a.mBoard),
			  savedBpAccum(a.mScoreKillValueBpAccum), savedPerks(a.mRelayPerks),
			  savedMute(a.mMuteSoundsForCutscene)
		{
			a.mBoard = &b;
			a.mGameScene = SCENE_PLAYING;
			a.mMuteSoundsForCutscene = true;
		}
		~ScopeGuard()
		{
			SolarSageSideTable::ClearBoard(&board);
			for (Zombie* z : board.mZombies)
				if (z) app.RemoveReanimation(z->mBodyReanimID);
			board.mZombies.DataArrayFreeAll();
			board.mPlants.DataArrayFreeAll();
			board.mCoins.DataArrayFreeAll();
			board.mLawnMowers.DataArrayFreeAll();
			board.mGridItems.DataArrayFreeAll();
			board.mRelayCreditedKills.clear();
			app.mRelay = std::move(savedRelay);
			app.mRelayMatchId = savedMatchId;
			app.mAugmentTestActive = savedAugmentTest;
			app.mAugmentTest.runMode = savedRunMode;
			app.mGameMode = savedGameMode;
			app.mGameScene = savedScene;
			app.mBoard = savedBoard;
			app.mScoreKillValueBpAccum = savedBpAccum;
			app.mRelayPerks = savedPerks;
			app.mMuteSoundsForCutscene = savedMute;
		}
	} guard(app, board);

	auto resetBoard = [&]() {
		SolarSageSideTable::ClearBoard(&board);
		for (Zombie* z : board.mZombies)
			if (z) app.RemoveReanimation(z->mBodyReanimID);
		board.mZombies.DataArrayFreeAll();
		board.mPlants.DataArrayFreeAll();
		board.mCoins.DataArrayFreeAll();
		board.mLawnMowers.DataArrayFreeAll();
		board.mGridItems.DataArrayFreeAll();
		board.mRelayCreditedKills.clear();
		board.mKilledYeti = false;
		board.mLevelAwardSpawned = false;
		board.mLevelComplete = false;
		board.mBoardFadeOutCounter = -1;
		board.mNextSurvivalStageCounter = 0;
		board.mLevel = 1;
		board.mCurrentWave = 1;
		board.mNumWaves = 1;
		app.mScoreKillValueBpAccum = 0;
		app.mRelayPerks = {};
	};

	auto setRelayMode = [&](bool scoreMode, bool lanHexTest) {
		auto st = std::make_unique<State>();
		st->roomMode = true;
		st->joined = true;
		st->joinedBefore = true;
		st->ready = true;
		st->hasRoomSnapshot = true;
		st->match = 'R';
		st->seat = 1;
		st->room.match = 1;
		st->room.phase = 'P';
		st->room.result = 'R';
		st->room.hasProgress = true;
		st->room.gameMode = scoreMode ? GameMode::Score : GameMode::Race;
		st->room.serverAddress = lanHexTest ? "" : "127.0.0.1";
		st->room.name = lanHexTest ? "Hex Test" : "Room";
		st->room.self = 1;
		st->room.capacity = 2;
		st->room.stage.index = 1;
		st->teammates = {{2, true}};
		st->transport = std::make_unique<CaptureTransport>();
		app.mRelay = std::unique_ptr<RelayClient>(new RelayClient(std::move(st)));
		app.mRelayMatchId = 1;
		app.mAugmentTestActive = false;
		app.mGameMode = ::GameMode::GAMEMODE_ADVENTURE;
	};

	auto setSandboxMode = [&]() {
		app.mRelay.reset();
		app.mRelayMatchId = 0;
		app.mAugmentTestActive = true;
		app.mAugmentTest.runMode = AugmentTestRunMode::Race;
		app.mGameMode = ::GameMode::GAMEMODE_ADVENTURE;
	};

	auto setSinglePlayerAdventure = [&]() {
		app.mRelay.reset();
		app.mRelayMatchId = 0;
		app.mAugmentTestActive = false;
		app.mGameMode = ::GameMode::GAMEMODE_ADVENTURE;
		board.mLevel = 40;
	};

	auto countDiamonds = [&]() {
		int n = 0;
		for (Coin* c : board.mCoins)
			if (c && !c->mDead && c->mType == CoinType::COIN_DIAMOND) ++n;
		return n;
	};
	auto countAllCoins = [&]() {
		int n = 0;
		for (Coin* c : board.mCoins)
			if (c && !c->mDead) ++n;
		return n;
	};

	auto makeZombie = [&](ZombieType type, int x, int row) -> Zombie& {
		auto& z = *board.mZombies.DataArrayAlloc();
		z.mBoard = &board;
		z.mApp = &app;
		z.mZombieType = type;
		z.mZombiePhase = PHASE_ZOMBIE_NORMAL;
		z.mFromWave = 1;
		z.mRow = row;
		z.mZombieFade = -1;
		z.mVisible = true;
		z.mHasHead = true;
		z.mHasArm = true;
		z.mHasObject = true;
		z.mWidth = 115;
		z.mHeight = 115;
		z.mScaleZombie = 1.0f;
		z.mX = x;
		z.mY = 180;
		z.mPosX = static_cast<float>(x);
		z.mPosY = 180.0f;
		z.mZombieRect = Sexy::Rect(0, 0, 40, 100);
		z.mZombieAttackRect = Sexy::Rect(20, 0, 50, 115);
		z.mBodyHealth = z.mBodyMaxHealth = (type == ZOMBIE_YETI ? 1500 : 270);
		z.mDroppedLoot = false;
		z.mMindControlled = false;
		if (auto* bodyReanim = app.AddReanimation(0.0f, 0.0f, 0, type == ZOMBIE_YETI ? REANIM_YETI : REANIM_ZOMBIE))
			z.mBodyReanimID = app.ReanimationGetID(bodyReanim);
		return z;
	};

	auto makeSolarSage = [&](int rank, bool imitater, int x, int row) -> Plant& {
		auto& p = *board.mPlants.DataArrayAlloc();
		p.mBoard = &board;
		p.mApp = &app;
		p.mSeedType = SEED_SOLAR_SAGE;
		p.mImitaterType = imitater ? SEED_IMITATER : SEED_NONE;
		p.mOnBungeeState = NOT_ON_BUNGEE;
		p.mPlantHealth = p.mPlantMaxHealth = 300;
		p.mPlantCol = 3;
		p.mRow = row;
		p.mX = x;
		p.mY = 180;
		p.mWidth = p.mHeight = 80;
		p.mIsOnBoard = true;
		p.mState = STATE_NOTREADY;
		p.mStarLevelOverride = rank;
		return p;
	};

	// 1) Solar Sage (0*, 3*, Imitater) purifying last-enemy Yeti in Relay Race & Score modes.
	for (bool scoreMode : {false, true})
	{
		for (int rank : {0, 3})
		{
			resetBoard();
			setRelayMode(scoreMode, false);
			auto& sage = makeSolarSage(rank, rank == 3, 300, 1);
			auto& yeti = makeZombie(ZOMBIE_YETI, 320, 1);
			yeti.mDeathBoxPending = true;
			for (int t = 0; t < (rank == 3 ? 105 : 96); ++t)
				sage.UpdateSolarSage();
			if (!yeti.mDead || !yeti.mDroppedLoot || !board.mKilledYeti)
				return fail("Solar Sage relay Yeti purify did not set dead/droppedLoot/killedYeti");
			if (countDiamonds() != 4 || countAllCoins() != 4)
				return fail("Solar Sage relay Yeti purify did not drop exactly 4 diamonds");
			if (yeti.mDeathBoxPending || !yeti.mEnemyHexDeathBurst || (yeti.mSecondhandArmorMask & 7u) != 7u)
				return fail("Solar Sage relay Yeti purify broke feathering suppression flags");
			if (scoreMode && app.mScoreKillValueBpAccum != 0)
				return fail("Solar Sage score-mode Yeti purify polluted kill_value_bp_accum");
			if (app.mRelay->mState->pendingKills.size() != 1 ||
				app.mRelay->mState->pendingKills.front().kind != ZOMBIE_YETI)
				return fail("Solar Sage relay Yeti purify did not report exactly 1 ZOMBIE_YETI kill");
		}
	}

	// 2) Solar Sage purifying Yeti in Single-player Sandbox and LAN "Hex Test" (0 diamonds, mDroppedLoot == true).
	for (bool lanHex : {false, true})
	{
		resetBoard();
		if (lanHex) setRelayMode(false, true);
		else setSandboxMode();
		auto& sage = makeSolarSage(0, false, 300, 1);
		auto& yeti = makeZombie(ZOMBIE_YETI, 320, 1);
		for (int t = 0; t < 96; ++t)
			sage.UpdateSolarSage();
		if (!yeti.mDead || !yeti.mDroppedLoot || !board.mKilledYeti)
			return fail("Solar Sage sandbox/HexTest Yeti purify did not mark dead/droppedLoot/killedYeti");
		if (countDiamonds() != 0 || countAllCoins() != 0)
			return fail("Solar Sage sandbox/HexTest Yeti purify leaked coins/diamonds");
	}

	// 3) Hypno-shroom StartMindControlled on last-enemy Yeti in Relay (Race & Score):
	//    instant 4 diamonds + 1 ReportRelayKill, idempotent on repeat charm and later death.
	for (bool scoreMode : {false, true})
	{
		resetBoard();
		setRelayMode(scoreMode, false);
		auto& yeti = makeZombie(ZOMBIE_YETI, 360, 1);
		yeti.StartMindControlled();
		if (!yeti.mMindControlled || !yeti.mDroppedLoot || !board.mKilledYeti)
			return fail("Hypno relay Yeti did not set mindControlled/droppedLoot/killedYeti");
		if (countDiamonds() != 4 || countAllCoins() != 4)
			return fail("Hypno relay Yeti did not drop exactly 4 diamonds on charm");
		if (app.mRelay->mState->pendingKills.size() != 1 ||
			app.mRelay->mState->pendingKills.front().kind != ZOMBIE_YETI)
			return fail("Hypno relay Yeti did not report exactly 1 ZOMBIE_YETI kill");

		// Repeat StartMindControlled must not double-trigger.
		yeti.StartMindControlled();
		if (countDiamonds() != 4 || app.mRelay->mState->pendingKills.size() != 1)
			return fail("Repeat StartMindControlled double-triggered Yeti loot or kill report");

		// Subsequent enemy kill of charmed Yeti must not drop diamonds or report kill again.
		board.ReportRelayKill(&yeti);
		yeti.DieWithLoot();
		if (countDiamonds() != 4 || app.mRelay->mState->pendingKills.size() != 1)
			return fail("Charmed Yeti death double-triggered diamonds or kill report");
	}

	// 4) Hypno-shroom death contagion (TryHypnoContagion) onto Yeti in Relay.
	{
		resetBoard();
		setRelayMode(false, false);
		auto& carrier = makeZombie(ZOMBIE_NORMAL, 360, 1);
		carrier.mMindControlled = true;
		carrier.mCanSpreadHypnoOnDeath = true;
		auto& yeti = makeZombie(ZOMBIE_YETI, 390, 1);
		carrier.TryHypnoContagion();
		if (!yeti.mMindControlled || !yeti.mDroppedLoot || countDiamonds() != 4 ||
			app.mRelay->mState->pendingKills.size() != 1 ||
			app.mRelay->mState->pendingKills.front().kind != ZOMBIE_YETI)
			return fail("Hypno contagion onto Yeti failed to drop 4 diamonds and report 1 kill");
	}

	// 5) Hypno-shroom Genetic Mutation (AnimateChewSound -> aHypnotized != this) on Yeti in Relay.
	for (auto expected : {ZOMBIE_YETI, ZOMBIE_FOOTBALL, ZOMBIE_GARGANTUAR})
	{
		resetBoard();
		const bool scoreMode = expected != ZOMBIE_YETI;
		setRelayMode(scoreMode, false);
		const auto defs = GetRelayPerkDefinitions();
		const auto mutDef = std::ranges::find(defs, RelayPerkEffect::HypnoShroomGeneticMutation, &RelayPerkDefinition::effect);
		if (mutDef == defs.end())
			return fail("Missing HypnoShroomGeneticMutation perk definition");
		app.AddRelayPerk(*mutDef, RelayPerkQuality::Prismatic);
		auto& hypno = *board.mPlants.DataArrayAlloc();
		hypno.mBoard = &board;
		hypno.mApp = &app;
		hypno.mSeedType = SEED_HYPNOSHROOM;
		hypno.mImitaterType = SEED_NONE;
		hypno.mOnBungeeState = NOT_ON_BUNGEE;
		hypno.mPlantHealth = hypno.mPlantMaxHealth = 300;
		hypno.mPlantCol = 3;
		hypno.mRow = 1;
		hypno.mX = 320;
		hypno.mY = 180;
		hypno.mWidth = hypno.mHeight = 80;
		hypno.mIsOnBoard = true;
		hypno.mIsAsleep = false;
		const auto drops = board.mStageSunDropCount;
		const auto scoreSeq = app.mRelay->mState->nextScoreKillSeq;
		if (scoreMode)
		{
			// Canonical in-memory config with only the selected replacement enabled.
			const bool configured = expected == ZOMBIE_FOOTBALL
				? ActiveGameConfig::Set(R"({"perks":{"hypno-shroom-genetic-mutation":{"mutationWeights":{"23":0,"28":0,"31":0,"7":1}}}})",
					"275c0f33be54b779ab9da62b1459711d4ac171fb68e5b9c1f5a13245aec5a98e")
				: ActiveGameConfig::Set(R"({"perks":{"hypno-shroom-genetic-mutation":{"mutationWeights":{"23":1,"28":0,"31":0,"7":0}}}})",
					"826acc9c5f4a5074aa261aa8a452b7a3790a334f354f356cf7da8604a05a69cf");
			if (!configured)
				return fail("Cannot configure deterministic Yeti mutation");
		}
		auto& yeti = makeZombie(ZOMBIE_YETI, 320, 1);
		yeti.AnimateChewSound();
		if (scoreMode)
		{
			ActiveGameConfig::Reset();
			bool found = false;
			for (Zombie* z : board.mZombies)
				if (z && !z->mDead && z->mZombieType == expected && z->mMindControlled && z->mNoSunDrop)
					found = true;
			if (!found || app.mScoreKillValueBpAccum != 0 || board.mStageSunDropCount != drops ||
				app.mRelay->mState->nextScoreKillSeq != scoreSeq || countAllCoins() != 4)
				return fail(std::format("Score Yeti mutation {} gained sun or personal score", static_cast<int>(expected)));
		}
		if (!yeti.mDead || !yeti.mDroppedLoot || countDiamonds() != 4 ||
			app.mRelay->mState->pendingKills.size() != 1 ||
			app.mRelay->mState->pendingKills.front().kind != ZOMBIE_YETI)
			return fail(std::format("Hypno Genetic Mutation on Yeti failed: dead={} dropped={} diamonds={} kills={}",
				yeti.mDead, yeti.mDroppedLoot, countDiamonds(), app.mRelay->mState->pendingKills.size()));
	}

	// 6) Settle on seat 2, then round-trip the actual breach payload to seat 1.
	enum class YetiCase { Direct, Shell, SunEgg, LethalOverflow };
	for (auto scenario : {YetiCase::Direct, YetiCase::Shell, YetiCase::SunEgg, YetiCase::LethalOverflow})
	{
		resetBoard();
		setRelayMode(false, false);
		app.mRelay->mState->room.self = 2;
		app.mRelay->mState->seat = 2;
		Zombie* source = nullptr;
		if (scenario == YetiCase::Direct)
		{
			source = &makeZombie(ZOMBIE_YETI, 360, 1);
			source->StartMindControlled();
		}
		else
		{
			auto& shell = makeZombie(ZOMBIE_NORMAL, 360, 1);
			shell.ConvertToBlindBoxShell(ZOMBIE_YETI, HELMTYPE_NONE, HELMTYPE_NONE, SHIELDTYPE_NONE,
				scenario == YetiCase::SunEgg);
			shell.StartMindControlled();
			if (!shell.mMindControlled || countDiamonds() || !app.mRelay->mState->pendingKills.empty())
				return fail("Blind box rewarded before reveal");
			shell.TakeDamage(shell.mBodyHealth + (scenario == YetiCase::LethalOverflow ? 100000 : 0), 9U);
			if (!shell.mDead)
				return fail("Charmed shell did not break");
			for (Zombie* z : board.mZombies)
				if (z && z->mZombieType == ZOMBIE_YETI) source = z;
			if (scenario == YetiCase::SunEgg)
			{
				if (source || countDiamonds() || countAllCoins() < 2 || !app.mRelay->mState->pendingKills.empty())
					return fail("Sun egg incorrectly granted a Yeti reward");
				continue;
			}
		}
		if (!source || !source->mMindControlled || !source->mDroppedLoot || countDiamonds() != 4 ||
			app.mRelay->mState->pendingKills.size() != 1 || app.mRelay->mState->pendingKills.front().kind != ZOMBIE_YETI)
			return fail("Source seat must settle exactly one Yeti kill and four diamonds");
		if (scenario == YetiCase::LethalOverflow)
		{
			if (!source->mDead && !source->IsDeadOrDying() && source->mBodyHealth > 0)
				return fail("Lethal shell overflow did not kill Yeti");
			continue;
		}
		if (source->mDead || source->IsDeadOrDying() || !app.mRelay->ReportBreach(board, *source, true) ||
			app.mRelay->mState->pending.size() != 1)
			return fail("Charmed Yeti failed to transfer upstream");
		const auto& breach = app.mRelay->mState->pending.begin()->second.line;
		const auto pos = breach.find("BREACH ");
		if (pos == std::string::npos)
			return fail("Missing Yeti BREACH payload");
		const auto delivery = "ZOMBIE 2 " + breach.substr(pos + 7);
		resetBoard();
		setRelayMode(false, false);
		if (!app.mRelay->mState->HandleLine(&board, delivery))
			return fail("Upstream failed to parse charmed Yeti delivery");
		app.mRelay->mState->ApplyDeliveries(board);
		Zombie* reconstructed = nullptr;
		for (Zombie* z : board.mZombies)
			if (z && !z->mDead && z->mZombieType == ZOMBIE_YETI) { reconstructed = z; break; }
		if (!reconstructed)
			return fail("ApplyDeliveries failed to reconstruct cross-seat charmed Yeti");
		if (!reconstructed->mMindControlled || !reconstructed->mDroppedLoot || reconstructed->mCharmOwnerSeat != 2)
			return fail("Cross-seat charmed Yeti missing mindControlled or mDroppedLoot guard");
		board.ReportRelayKill(reconstructed);
		reconstructed->DieWithLoot();
		if (countDiamonds() != 0 || !app.mRelay->mState->pendingKills.empty())
			return fail("Cross-seat charmed Yeti death leaked diamonds or duplicate kill report");
	}

	// 7) Hypno-shroom on Yeti in Single-player Sandbox and LAN "Hex Test": 0 diamonds, mDroppedLoot == true.
	for (bool lanHex : {false, true})
	{
		resetBoard();
		if (lanHex) setRelayMode(false, true);
		else setSandboxMode();
		auto& yeti = makeZombie(ZOMBIE_YETI, 360, 1);
		yeti.StartMindControlled();
		if (!yeti.mMindControlled || !yeti.mDroppedLoot || !board.mKilledYeti)
			return fail("Hypno sandbox/HexTest Yeti did not set mindControlled/droppedLoot/killedYeti");
		if (countDiamonds() != 0 || countAllCoins() != 0)
			return fail("Hypno sandbox/HexTest Yeti leaked diamonds/coins");
	}

	// 8) Hypno-shroom on Yeti in Single-player Adventure (4-10): 100% vanilla (0 diamonds, mDroppedLoot == false).
	{
		resetBoard();
		setSinglePlayerAdventure();
		auto& yeti = makeZombie(ZOMBIE_YETI, 360, 1);
		yeti.StartMindControlled();
		if (!yeti.mMindControlled || yeti.mDroppedLoot || board.mKilledYeti)
			return fail("Single-player Adventure Hypno Yeti altered vanilla mDroppedLoot/mKilledYeti");
		if (countDiamonds() != 0 || countAllCoins() != 0)
			return fail("Single-player Adventure Hypno Yeti unexpectedly dropped coins");
	}

	// 9) LawnMower (MowDown & LAWNMOWER_POOL MowZombie):
	//    - Uncharmed Yeti: 1 ReportRelayKill + 4 diamonds (idempotent on repeat MowDown).
	//    - Charmed Yeti: 0 ReportRelayKill, 0 diamonds.
	//    - Normal zombie: 0 ReportRelayKill.
	{
		resetBoard();
		setRelayMode(false, false);
		auto& yeti = makeZombie(ZOMBIE_YETI, 200, 1);
		yeti.MowDown();
		if (!yeti.mDead || !yeti.mDroppedLoot || !board.mKilledYeti || countDiamonds() != 4 ||
			app.mRelay->mState->pendingKills.size() != 1 ||
			app.mRelay->mState->pendingKills.front().kind != ZOMBIE_YETI)
			return fail("MowDown on uncharmed Yeti failed to report 1 kill and drop 4 diamonds");
		yeti.MowDown();
		if (countDiamonds() != 4 || app.mRelay->mState->pendingKills.size() != 1)
			return fail("Repeat MowDown double-triggered Yeti kill or diamonds");

		resetBoard();
		setRelayMode(false, false);
		auto& poolMower = *board.mLawnMowers.DataArrayAlloc();
		poolMower.mApp = &app;
		poolMower.mBoard = &board;
		poolMower.mMowerType = LawnMowerType::LAWNMOWER_POOL;
		poolMower.mMowerState = LawnMowerState::MOWER_TRIGGERED;
		poolMower.mMowerHeight = MowerHeight::MOWER_HEIGHT_IN_POOL;
		poolMower.mRow = 1;
		poolMower.mReanimID = REANIMATIONID_NULL;
		auto& poolYeti = makeZombie(ZOMBIE_YETI, 200, 1);
		poolMower.MowZombie(&poolYeti);
		if (!poolYeti.mDead || !poolYeti.mDroppedLoot || countDiamonds() != 4 ||
			app.mRelay->mState->pendingKills.size() != 1 ||
			app.mRelay->mState->pendingKills.front().kind != ZOMBIE_YETI)
			return fail("LAWNMOWER_POOL MowZombie on uncharmed Yeti failed to report 1 kill and drop 4 diamonds");

		resetBoard();
		setRelayMode(false, false);
		auto& charmedYeti = makeZombie(ZOMBIE_YETI, 200, 1);
		charmedYeti.mMindControlled = true;
		charmedYeti.mDroppedLoot = true;
		charmedYeti.MowDown();
		if (!app.mRelay->mState->pendingKills.empty() || countDiamonds() != 0)
			return fail("MowDown on charmed Yeti erroneously reported kill or dropped diamonds");

		auto& normal = makeZombie(ZOMBIE_NORMAL, 240, 1);
		normal.MowDown();
		if (!app.mRelay->mState->pendingKills.empty())
			return fail("MowDown on ZOMBIE_NORMAL erroneously triggered ReportRelayKill");

		auto& poolMower2 = *board.mLawnMowers.DataArrayAlloc();
		poolMower2.mApp = &app;
		poolMower2.mBoard = &board;
		poolMower2.mMowerType = LawnMowerType::LAWNMOWER_POOL;
		poolMower2.mMowerState = LawnMowerState::MOWER_TRIGGERED;
		poolMower2.mMowerHeight = MowerHeight::MOWER_HEIGHT_IN_POOL;
		poolMower2.mRow = 1;
		poolMower2.mReanimID = REANIMATIONID_NULL;
		auto& normalPool = makeZombie(ZOMBIE_NORMAL, 240, 1);
		poolMower2.MowZombie(&normalPool);
		if (!app.mRelay->mState->pendingKills.empty())
			return fail("LAWNMOWER_POOL MowZombie on ZOMBIE_NORMAL erroneously triggered ReportRelayKill");
	}

	std::puts("Yeti regression checks passed: Score Football/Gargantuar, blind box/direct transfer, sun egg, lethal overflow");
	return true;
}

bool RelayClient::RunCoopWeatherHudSelfTest(LawnApp& app, std::string& outError)
{
	const auto fail = [&](std::string msg) {
		outError = std::move(msg);
		return false;
	};
	auto prevRelay = std::move(app.mRelay);
	auto prevCoopWidget = std::move(app.mCoopStageWidget);
	const bool prevActive = app.mActive;
	const bool prevHasFocus = app.mWidgetManager ? app.mWidgetManager->mHasFocus : false;
	struct RestoreGuard
	{
		LawnApp& app;
		std::unique_ptr<RelayClient> relay;
		std::unique_ptr<CoopStageWidget> widget;
		bool active;
		bool hasFocus;
		~RestoreGuard()
		{
			if (app.mCoopStageWidget)
				LawnWeatherHud::ClearOwner(app.mCoopStageWidget.get());
			app.mCoopStageWidget = std::move(widget);
			app.mRelay = std::move(relay);
			app.mActive = active;
			if (app.mWidgetManager)
				app.mWidgetManager->mHasFocus = hasFocus;
		}
	} guard{app, std::move(prevRelay), std::move(prevCoopWidget), prevActive, prevHasFocus};

	auto state = std::make_unique<State>();
	state->hasRoomSnapshot = true;
	state->room.match = 9001;
	state->room.self = 1;
	state->room.phase = 'P';
	state->room.finish = FinishKind::None;
	state->room.coopSupported = true;
	state->room.coopRole = RelayCoop::Role::P2;
	state->room.hasStage = true;
	state->room.stage.index = 1;
	state->room.stage.map = StageMap::Day;
	state->room.stage.weather = static_cast<uint8_t>(WeatherOverlaySystem::Kind::Clear);
	state->coop.match = 9001;
	state->coop.role = RelayCoop::Role::P2;
	state->coop.seat = 1;
	state->coop.phase = RelayCoop::Phase::Playing;
	state->coop.hud.emplace();
	state->coop.hud->superGloveOwned = true;
	for (uint8_t i = 0; i < 10; ++i)
		state->coop.hud->slots.push_back({i, (i & 1u) ? RelayCoop::Role::P2 : RelayCoop::Role::P1, static_cast<uint8_t>(i / 2), static_cast<uint8_t>(SEED_PEASHOOTER), 255, 1, 1, 100, 0, 0, 0, 1, 1});

	app.mRelay = std::unique_ptr<RelayClient>(new RelayClient(std::move(state)));
	app.mCoopStageWidget = std::make_unique<CoopStageWidget>(&app);
	app.mCoopStageWidget->mWidgetManager = app.mWidgetManager.get();
	app.mActive = true;
	if (app.mWidgetManager)
		app.mWidgetManager->mHasFocus = true;

	auto& widget = *app.mCoopStageWidget;
	auto& relayState = *app.mRelay->mState;
	const auto checkNoOverlap = [&](const Sexy::Rect& badge) -> bool {
		if (badge.mWidth <= 0 || badge.mHeight <= 0)
			return false;
		const auto hudLayout = CoopHudView::GetLayout(app, 10, true);
		const Sexy::Rect topBar(hudLayout.coopX, 0, hudLayout.End() - hudLayout.coopX, 87);
		const Sexy::Rect menuR = CoopHudView::MenuRect(app);
		const Sexy::Rect augR(hudLayout.RightAnchor(BOARD_WIDTH - 2) - 117, 76, 117, 46);
		if (LawnWeatherHud::RectsOverlap(badge, topBar)) return false;
		if (LawnWeatherHud::RectsOverlap(badge, menuR)) return false;
		if (LawnWeatherHud::RectsOverlap(badge, augR)) return false;
		if (LawnWeatherHud::RectsOverlap(badge, LawnWeatherHud::PlantableLawnCoreRect(false))) return false;
		return true;
	};

	// 1) Intro -> Playing before first V2 I-frame (coop.battle not yet anchored, waitingBattleFrame=true):
	//    must still be visible via room.hasStage fallback, with interaction disabled until live frame arrives.
	LawnWeatherHud::UpdateAndDrawCoopBadge(widget, app, nullptr,
		false, false, false, false, -1, false, true, false, false, false,
		Sexy::Rect(), Sexy::Rect(), Sexy::Rect(), Sexy::Rect());
	const Sexy::Rect fallbackBadge = LawnWeatherHud::CurrentBadgeRect(&widget);
	if (!checkNoOverlap(fallbackBadge))
		return fail("2P badge missing or overlapping during Intro->Playing pre-anchor fallback");
	if (LawnWeatherHud::IsBadgeHovered(&widget, fallbackBadge.mX + 4, fallbackBadge.mY + 4))
		return fail("2P badge should not be interactive while waitingBattleFrame is true");

	// 2) Live unpaused 2P battle (Clear and Rain/HeavySnow) in 4:3: visible & interactive without overlap.
	for (uint8_t wKind : {static_cast<uint8_t>(WeatherOverlaySystem::Kind::Clear),
		static_cast<uint8_t>(WeatherOverlaySystem::Kind::Rain),
		static_cast<uint8_t>(WeatherOverlaySystem::Kind::HeavySnow)})
	{
		relayState.room.stage.weather = wKind;
		LawnWeatherHud::UpdateAndDrawCoopBadge(widget, app, nullptr,
			false, false, false, false, -1, false, false, false, false, false,
			Sexy::Rect(), Sexy::Rect(), Sexy::Rect(), Sexy::Rect());
		const Sexy::Rect r = LawnWeatherHud::CurrentBadgeRect(&widget);
		if (!checkNoOverlap(r))
			return fail("2P live battle badge failed non-overlap check");
		if (!LawnWeatherHud::IsBadgeHovered(&widget, r.mX + 4, r.mY + 4))
			return fail("2P live battle badge should be interactive");
	}

	// 3) Paused > 1s (coop.pause.paused=true & waitingBattleFrame=true): badge stays visible, interaction disabled.
	relayState.coop.pause.paused = true;
	LawnWeatherHud::UpdateAndDrawCoopBadge(widget, app, nullptr,
		false, false, false, false, -1, false, true, false, false, false,
		Sexy::Rect(), Sexy::Rect(), Sexy::Rect(), Sexy::Rect());
	const Sexy::Rect pausedBadge = LawnWeatherHud::CurrentBadgeRect(&widget);
	if (!checkNoOverlap(pausedBadge))
		return fail("2P badge disappeared while paused > 1s");
	if (LawnWeatherHud::IsBadgeHovered(&widget, pausedBadge.mX + 4, pausedBadge.mY + 4))
		return fail("2P badge should be non-interactive while paused");
	relayState.coop.pause.paused = false;

	// 4) 16:9 widescreen dual top-bar + Menu/Augments/Gift layout verification.
	{
		LawnWeatherHud::LayoutInput wideIn{};
		wideIn.viewport = Sexy::Rect(-134, 0, 1068, 600);
		wideIn.safe = Sexy::Rect(-104, 0, 1008, 600); // Simulate Android dual-edge notch safe insets
		const auto wideTop = CoopHudLayout::ForViewport(10, -134, 934, true);
		wideIn.rightAnchorX = wideTop.RightAnchor(BOARD_WIDTH - 2);
		wideIn.topBelowY = 42;
		wideIn.preferredWidth = 104;
		wideIn.preferredHeight = LawnWeatherHud::kDefaultBadgeHeight;
		wideIn.AddObstacle(Sexy::Rect(wideTop.coopX, 0, wideTop.End() - wideTop.coopX, 87));
		wideIn.AddObstacle(Sexy::Rect(wideTop.RightAnchor(798) - 68, -10, 68, 46));
		wideIn.AddObstacle(Sexy::Rect(wideTop.RightAnchor(798) - 117, 76, 117, 46));
		wideIn.AddObstacle(Sexy::Rect(wideTop.RightAnchor(798) - 117 - 118, 76, 112, 46));
		const auto wideLayout = LawnWeatherHud::ComputeBadgeLayout(wideIn);
		if (!wideLayout.valid || wideLayout.badgeRect.mX + wideLayout.badgeRect.mWidth > 902)
			return fail("2P 16:9 widescreen + notch safe-area badge layout failed");
	}

	// 5) 2P Phase::Draft BadgeRect docks at (4, 182, 62, 74); single-player without CoopStageWidget stays at (478, 98, 94, 74).
	relayState.coop.phase = RelayCoop::Phase::Draft;
	const Sexy::Rect draftRect = WeatherOverlaySystem::BadgeRect(app);
	if (draftRect != Sexy::Rect(4, 182, 62, 74))
		return fail("2P Draft WeatherOverlaySystem::BadgeRect did not dock at (4, 182, 62, 74)");
	app.mCoopStageWidget.reset();
	const Sexy::Rect soloRect = WeatherOverlaySystem::BadgeRect(app);
	if (soloRect != Sexy::Rect(478, 98, 94, 74))
		return fail("Single-player BadgeRect regressed");

	std::puts("CoopWeatherHudAndDraftBadgeParity passed");
	return true;
}

bool RelayClient::RunQuickSunAvatarAndCoopPlantSelfTest(LawnApp& app, Board& board, std::string& outError)
{
	auto fail = [&](std::string msg) { outError = std::move(msg); return false; };
	using namespace RelayCoop;

	// 0) Pure avatar click action matrix (participant vs pure observer).
	{
		using A = RelayQuickSunHud::AvatarClickAction;
		if (RelayQuickSunHud::ResolveAvatarClickAction(false, 1, 0, 2) != A::WatchSeat ||
			RelayQuickSunHud::ResolveAvatarClickAction(false, 1, 2, 2) != A::ReturnHome ||
			RelayQuickSunHud::ResolveAvatarClickAction(false, 1, 2, 3) != A::WatchSeat ||
			RelayQuickSunHud::ResolveAvatarClickAction(false, 1, 2, 1) != A::ReturnHome ||
			RelayQuickSunHud::ResolveAvatarClickAction(false, 1, 0, 1) != A::None ||
			RelayQuickSunHud::ResolveAvatarClickAction(true, 0, 2, 2) != A::None ||
			RelayQuickSunHud::ResolveAvatarClickAction(true, 0, 2, 3) != A::WatchSeat)
			return fail("ResolveAvatarClickAction matrix mismatch");
	}

	struct DummyCoopChannel final : RelayCoop::Channel
	{
		bool Active() const override { return true; }
		uint64_t Generation() const override { return 1; }
		bool Send(std::string_view) override { return true; }
		size_t Poll(std::span<char>) override { return 0; }
	};
	struct CaptureTransport final : RelayTransport
	{
		bool active = true;
		std::vector<std::string> sent;
		bool Start() override { active = true; return true; }
		bool IsActive() const override { return active; }
		std::size_t Poll(std::span<char>) override { return 0; }
		SendResult TrySend(std::string_view bytes) override
		{
			if (!active) return SendResult::Closed;
			sent.emplace_back(bytes);
			return SendResult::Queued;
		}
		std::size_t SendCapacity() const override { return 65536; }
		void Close() override { active = false; }
	};

	auto makeV2Frame = [&](uint8_t seatIdx, uint32_t seq, const RelaySyncV2::SyncFramePayloadV2& payload) {
		std::vector<uint8_t> wire;
		RelaySyncV2::EncodeSingleFrame(true, true, 0, seatIdx, 1, seq, 0, seq * 5, payload, wire);
		return wire;
	};

	auto savedRelay = std::move(app.mRelay);
	const auto savedMatchId = app.mRelayMatchId;
	const auto savedScene = app.mGameScene;
	const bool savedActive = app.mActive;
	const bool savedMute = app.mMuteSoundsForCutscene;
	const bool savedFocus = app.mWidgetManager ? app.mWidgetManager->mHasFocus : false;
	auto* savedBoard = app.mBoard;
	auto* savedBoardWm = board.mWidgetManager;
	auto* savedPlayer = app.mPlayerInfo;
	PlayerInfo testProfile{};
	const int savedImgW = Sexy::IMAGE_SEEDBANK ? Sexy::IMAGE_SEEDBANK->mWidth : 0;
	const int savedImgH = Sexy::IMAGE_SEEDBANK ? Sexy::IMAGE_SEEDBANK->mHeight : 0;
	const bool savedPaused = board.mPaused;
	const int savedSun = board.mSunMoney;
	const int savedCoopSun0 = board.mCoopSun[0];
	const int savedCoopSun1 = board.mCoopSun[1];
	const int savedNumPackets = board.mSeedBank->mNumPackets;
	const bool savedBankVis = board.mSeedBank->mVisible;
	const int savedBankH = board.mSeedBank->mHeight;
	const bool savedShovel = board.mShowShovel;

	struct Guard
	{
		LawnApp& app;
		Board& board;
		std::unique_ptr<RelayClient>& savedRelay;
		uint64_t savedMatchId;
		GameScenes savedScene;
		bool savedActive, savedMute, savedFocus, savedPaused, savedBankVis, savedShovel;
		Board* savedBoard;
		Sexy::WidgetManager* savedBoardWm;
		PlayerInfo* savedPlayer;
		int savedImgW, savedImgH;
		int savedSun, savedCoopSun0, savedCoopSun1, savedNumPackets, savedBankH;
		~Guard()
		{
			RelayQuickSunHud::ClearOwner(&board);
			RelayQuickSunHud::ClearAll();
			board.ClearCursor();
			board.mCoins.DataArrayFreeAll();
			board.mWidgetManager = savedBoardWm;
			board.mPaused = savedPaused;
			board.mSunMoney = savedSun;
			board.mCoopSun[0] = savedCoopSun0;
			board.mCoopSun[1] = savedCoopSun1;
			board.mSeedBank->mNumPackets = savedNumPackets;
			board.mSeedBank->mVisible = savedBankVis;
			board.mSeedBank->mHeight = savedBankH;
			board.mShowShovel = savedShovel;
			board.mSpectatorGiftSlot = -1;
			board.mRelayAugmentPage = -1;
			if (Sexy::IMAGE_SEEDBANK)
			{
				Sexy::IMAGE_SEEDBANK->mWidth = savedImgW;
				Sexy::IMAGE_SEEDBANK->mHeight = savedImgH;
			}
			app.mPlayerInfo = savedPlayer;
			app.mBoard = savedBoard;
			app.mRelay = std::move(savedRelay);
			app.mRelayMatchId = savedMatchId;
			app.mGameScene = savedScene;
			app.mActive = savedActive;
			app.mMuteSoundsForCutscene = savedMute;
			if (app.mWidgetManager)
				app.mWidgetManager->mHasFocus = savedFocus;
		}
	} guard{app, board, savedRelay, savedMatchId, savedScene, savedActive, savedMute, savedFocus,
		savedPaused, savedBankVis, savedShovel, savedBoard, savedBoardWm, savedPlayer, savedImgW, savedImgH,
		savedSun, savedCoopSun0, savedCoopSun1, savedNumPackets, savedBankH};

	app.mPlayerInfo = &testProfile;
	if (Sexy::IMAGE_SEEDBANK && Sexy::IMAGE_SEEDBANK->mHeight <= 0)
	{
		Sexy::IMAGE_SEEDBANK->mWidth = 446;
		Sexy::IMAGE_SEEDBANK->mHeight = 87;
	}
	app.mBoard = &board;
	board.mWidgetManager = app.mWidgetManager.get();
	app.mGameScene = SCENE_PLAYING;
	app.mActive = true;
	app.mMuteSoundsForCutscene = true;
	if (app.mWidgetManager)
		app.mWidgetManager->mHasFocus = true;
	board.mPaused = false;
	board.mShowShovel = true;
	board.mSeedBank->mVisible = true;
	board.mSeedBank->mHeight = 87;
	board.mSeedBank->mNumPackets = 4;
	for (int i = 0; i < 4; ++i)
	{
		auto& p = board.mSeedBank->mSeedPackets[i];
		p.mIndex = i;
		p.mPacketType = SEED_PEASHOOTER;
		p.mImitaterType = SEED_NONE;
		p.mActive = true;
		p.mVisible = true;
		p.mCharges = p.mMaxCharges = 1;
		p.mRefreshing = false;
		p.mX = board.GetSeedPacketPositionX(i);
		p.mY = 8;
		p.mWidth = SEED_PACKET_WIDTH;
		p.mHeight = SEED_PACKET_HEIGHT;
		p.mOffsetX = 0;
	}
	board.mSeedBank->UpdateWidth();

	// -------------------------------------------------------------------------
	// 1) 1P Solo & Coop 1P Quick Sun + Avatar Quick Toggle + Pickup Priority
	// -------------------------------------------------------------------------
	{
		auto st = std::make_unique<State>();
		st->roomMode = true;
		st->joined = true;
		st->ready = true;
		st->hasRoomSnapshot = true;
		st->damage.epoch = 1;
		st->damage.rebuilding = false;
		st->room.match = 7;
		st->room.phase = 'P';
		st->room.result = 'R';
		st->room.capacity = 3;
		st->room.self = 1;
		st->room.coopRole = Role::Solo;
		st->room.members = {
			RoomMember{1, 10, true, false, false, 0, "Self"},
			RoomMember{2, 20, true, false, false, 0, "MateA"},
			RoomMember{3, 30, false, false, false, 0, "MateOffline"}
		};
		st->teammates = {{2, true}, {3, false}};
		st->transport = std::make_unique<CaptureTransport>();
		app.mRelayMatchId = 7;
		app.mRelay = std::unique_ptr<RelayClient>(new RelayClient(std::move(st)));
		auto& rs = *app.mRelay->mState;
		board.mSunMoney = 200;

		const Sexy::Rect topSun = RelayQuickSunHud::BoardOwnTopSunRect(board);
		if (topSun.mWidth <= 0 || topSun.mHeight <= 0)
			return fail("BoardOwnTopSunRect empty for solo 1P");

		// Pickup priority: overlapping collectible sun coin collects instead of arming Quick Sun.
		{
			Coin* sunCoin = board.mCoins.DataArrayAlloc();
			sunCoin->mApp = &app;
			sunCoin->mBoard = &board;
			sunCoin->mType = COIN_SUN;
			sunCoin->mCoinMotion = COIN_MOTION_COIN;
			sunCoin->mAttachmentID = ATTACHMENTID_NULL;
			sunCoin->mVisible = true;
			sunCoin->mDead = false;
			sunCoin->mIsBeingCollected = false;
			sunCoin->mVisualOnlyNoCredit = false;
			sunCoin->mPosX = static_cast<float>(topSun.mX + 4);
			sunCoin->mPosY = static_cast<float>(topSun.mY + 4);
			sunCoin->mWidth = 78;
			sunCoin->mHeight = 78;
			sunCoin->mScale = 1.0f;
			sunCoin->mRenderOrder = 100;
			board.MouseDown(topSun.mX + topSun.mWidth / 2, topSun.mY + topSun.mHeight / 2, 1);
			if (!sunCoin->mIsBeingCollected || RelayQuickSunHud::IsArmed(&board))
				return fail("1P top sun click did not prioritize overlapping sun coin pickup");
			board.mCoins.DataArrayFreeAll();
		}

		// Insufficient sun -> buzzer + mOutOfMoneyCounter + toast, NOT armed.
		board.mSunMoney = 50;
		board.mOutOfMoneyCounter = 0;
		board.MouseDown(topSun.mX + topSun.mWidth / 2, topSun.mY + topSun.mHeight / 2, 1);
		if (RelayQuickSunHud::IsArmed(&board) || board.mOutOfMoneyCounter != 70 ||
			RelayQuickSunHud::ActiveToast(&board).empty())
			return fail("1P insufficient sun did not reject arming with toast & flash");

		// 3s cooldown -> rejected with cooldown toast, NOT armed.
		board.mSunMoney = 200;
		rs.nextSunGiftAt = SDL_GetTicks() + 3000;
		board.MouseDown(topSun.mX + topSun.mWidth / 2, topSun.mY + topSun.mHeight / 2, 1);
		if (RelayQuickSunHud::IsArmed(&board) || RelayQuickSunHud::ActiveToast(&board).empty())
			return fail("1P cooldown did not reject arming with toast");
		rs.nextSunGiftAt = 0;

		// Single-player room (no online teammates) -> Disabled, NOT armed.
		rs.teammates.clear();
		board.MouseDown(topSun.mX + topSun.mWidth / 2, topSun.mY + topSun.mHeight / 2, 1);
		if (RelayQuickSunHud::IsArmed(&board))
			return fail("Single-player room armed Quick Sun");
		rs.teammates = {{2, true}, {3, false}};

		// Pure observer (room observer & external /spectate) -> Disabled, NOT armed.
		rs.room.observerSeat = 1;
		board.MouseDown(topSun.mX + topSun.mWidth / 2, topSun.mY + topSun.mHeight / 2, 1);
		if (RelayQuickSunHud::IsArmed(&board))
			return fail("Pure observer armed Quick Sun on Board");
		rs.room.self = 0;
		board.MouseDown(topSun.mX + topSun.mWidth / 2, topSun.mY + topSun.mHeight / 2, 1);
		if (RelayQuickSunHud::IsArmed(&board))
			return fail("External /spectate observer armed Quick Sun on Board");
		rs.room.observerSeat = 0;
		rs.room.self = 1;

		// Valid arm -> click online teammate 2 avatar -> sends GIFT, disarms same frame, stays on own lawn.
		const auto avatarLayout = Board::ComputeTeammateAvatarLayout(app, 2, &board);
		const Sexy::Rect mate2Rect = avatarLayout.GetTeammateAvatarRect(0, board.StageHasPool(), board.StageHasRoof());
		const Sexy::Rect mate3Rect = avatarLayout.GetTeammateAvatarRect(1, board.StageHasPool(), board.StageHasRoof());

		board.MouseDown(topSun.mX + topSun.mWidth / 2, topSun.mY + topSun.mHeight / 2, 1);
		if (!RelayQuickSunHud::IsArmed(&board))
			return fail("1P own top sun click failed to arm Quick Sun");
		board.MouseDown(mate2Rect.mX + mate2Rect.mWidth / 2, mate2Rect.mY + mate2Rect.mHeight / 2, 1);
		if (RelayQuickSunHud::IsArmed(&board))
			return fail("1P Quick Sun did not disarm immediately after gifting");
		if (app.mRelay->SpectatorTarget() != 0)
			return fail("1P Quick Sun gift switched spectator target");
		if (rs.pending.size() != 1 || rs.pending.begin()->second.line.find("GIFT ") == std::string::npos)
			return fail("1P Quick Sun did not send GIFT command");
		rs.pending.clear();

		// Armed cancel & swallow checks: lawn, plant card, shovel, own sun, offline avatar, right-click, Esc.
		const auto& pkt0 = board.mSeedBank->mSeedPackets[0];
		const Sexy::Rect shv = board.GetShovelButtonRect();
		auto armAndCheckCancel = [&](auto&& action, const char* label) -> bool {
			board.MouseDown(topSun.mX + topSun.mWidth / 2, topSun.mY + topSun.mHeight / 2, 1);
			if (!RelayQuickSunHud::IsArmed(&board))
				return false;
			action();
			if (RelayQuickSunHud::IsArmed(&board) || !rs.pending.empty() ||
				board.mCursorObject->mCursorType != CURSOR_TYPE_NORMAL ||
				app.mRelay->SpectatorTarget() != 0)
			{
				outError = std::string("1P Quick Sun cancel/swallow failed on: ") + label;
				return false;
			}
			return true;
		};
		if (!armAndCheckCancel([&] { board.MouseDown(400, 300, 1); }, "lawn")) return false;
		if (!armAndCheckCancel([&] { board.MouseDown(board.GetSeedBankHudX() + pkt0.mX + 10, board.mSeedBank->mY + 20, 1); }, "plant card")) return false;
		if (!armAndCheckCancel([&] { board.MouseDown(shv.mX + shv.mWidth / 2, shv.mY + shv.mHeight / 2, 1); }, "shovel")) return false;
		if (!armAndCheckCancel([&] { board.MouseDown(topSun.mX + 10, topSun.mY + 10, 1); }, "own sun")) return false;
		if (!armAndCheckCancel([&] { board.MouseDown(mate3Rect.mX + 5, mate3Rect.mY + 5, 1); }, "offline avatar")) return false;
		if (!armAndCheckCancel([&] { board.MouseDown(400, 300, -1); }, "right click")) return false;
		if (!armAndCheckCancel([&] { board.KeyDown(KEYCODE_ESCAPE, false); }, "Escape")) return false;

		// Score Mode Phase::Prep ('R') allows Quick Sun arm & gift.
		rs.room.gameMode = GameMode::Score;
		rs.room.phase = 'R';
		board.MouseDown(topSun.mX + topSun.mWidth / 2, topSun.mY + topSun.mHeight / 2, 1);
		if (!RelayQuickSunHud::IsArmed(&board))
			return fail("Score Phase::Prep did not allow 1P Quick Sun arming");
		board.MouseDown(mate2Rect.mX + mate2Rect.mWidth / 2, mate2Rect.mY + mate2Rect.mHeight / 2, 1);
		if (RelayQuickSunHud::IsArmed(&board) || rs.pending.size() != 1)
			return fail("Score Phase::Prep 1P Quick Sun gift failed");
		rs.pending.clear();
		rs.room.gameMode = GameMode::Race;
		rs.room.phase = 'P';

		// Avatar Quick Toggle on 1P: own -> watch 2 -> click 2 again -> return home (clears mSpectatorGiftSlot).
		rs.room.members[2].online = true;
		rs.teammates[1].online = true;
		board.MouseDown(mate2Rect.mX + mate2Rect.mWidth / 2, mate2Rect.mY + mate2Rect.mHeight / 2, 1);
		if (app.mRelay->SpectatorTarget() != 2)
			return fail("1P click teammate 2 did not start watching 2");
		board.mSpectatorGiftSlot = 1;
		board.MouseDown(mate2Rect.mX + mate2Rect.mWidth / 2, mate2Rect.mY + mate2Rect.mHeight / 2, 1);
		if (app.mRelay->SpectatorTarget() != 0 || board.mSpectatorGiftSlot != -1)
			return fail("1P re-click watched teammate 2 did not return home or clear mSpectatorGiftSlot");

		// Watch 2 -> click 3 -> switches directly to 3; also verify bottom own gift bank sun slot arms & gifts without switching view!
		board.MouseDown(mate2Rect.mX + mate2Rect.mWidth / 2, mate2Rect.mY + mate2Rect.mHeight / 2, 1);
		if (app.mRelay->SpectatorTarget() != 2)
			return fail("1P watch 2 failed");
		// Anchor SyncV2 spectator view for seat 2 so GiftBank renders at bottom.
		{
			RelaySyncV2::SyncFramePayloadV2 p{};
			p.env_hud.emplace().terrain.emplace().bg_type = static_cast<uint8_t>(BACKGROUND_1_DAY);
			rs.spectator.activeTarget = 2;
			rs.spectator.displayMatch = 7;
			rs.spectator.displayPeerId = 20;
			rs.spectator.lastFrameAt = SDL_GetTicks();
			rs.spectator.syncV2Replica.Seat(1).IngestWirePacket(makeV2Frame(1, 1, p), SDL_GetTicks());
		}
		// Clicking top bar sun while spectating seat 2 must NOT arm.
		board.MouseDown(topSun.mX + topSun.mWidth / 2, topSun.mY + topSun.mHeight / 2, 1);
		if (RelayQuickSunHud::IsArmed(&board))
			return fail("1P spectating top bar sun erroneously armed Quick Sun");
		// Clicking bottom own gift bank sun slot MUST arm, then clicking mate 3 gifts to 3 and stays watching 2.
		const auto vp = Sexy::Rect(0, 0, BOARD_WIDTH, BOARD_HEIGHT);
		const Sexy::Rect chatEntry(10, BOARD_HEIGHT - 58, 48, 48);
		const auto gbank = Board::ComputeSpectatorGiftBankLayout(vp, chatEntry, board.mX, board.mY, board.GetSeedBankHudX(), 4, 87);
		board.MouseDown(gbank.sun.mX + gbank.sun.mWidth / 2, gbank.sun.mY + gbank.sun.mHeight / 2, 1);
		if (!RelayQuickSunHud::IsArmed(&board))
			return fail("1P spectating bottom gift bank sun slot failed to arm Quick Sun");
		board.MouseDown(mate3Rect.mX + mate3Rect.mWidth / 2, mate3Rect.mY + mate3Rect.mHeight / 2, 1);
		if (RelayQuickSunHud::IsArmed(&board) || app.mRelay->SpectatorTarget() != 2 || rs.pending.size() != 1)
			return fail("1P spectating Quick Sun failed to gift mate 3 while keeping view on seat 2");
		rs.pending.clear();

		// Unarmed click on mate 3 switches directly from 2 to 3.
		board.MouseDown(mate3Rect.mX + mate3Rect.mWidth / 2, mate3Rect.mY + mate3Rect.mHeight / 2, 1);
		if (app.mRelay->SpectatorTarget() != 3)
			return fail("1P click mate 3 while watching 2 did not switch to 3");
		app.mRelay->ExitSpectate(app);

		// Coop 1P: P1 sun slot arms, P2 sun slot does NOT arm.
		rs.room.coopRole = Role::P1;
		rs.coop.role = Role::P1;
		rs.coop.phase = Phase::Playing;
		rs.coop.match = 7;
		board.mCoopSun[0] = 200;
		board.mCoopSun[1] = 200;
		const auto coopTop = CoopHudView::GetLayout(app, 4);
		board.MouseDown(coopTop.BankX(1) + 20, 40, 1);
		if (RelayQuickSunHud::IsArmed(&board))
			return fail("Coop 1P erroneously armed Quick Sun by clicking P2 sun slot");
		board.MouseDown(coopTop.BankX(0) + 20, 40, 1);
		if (!RelayQuickSunHud::IsArmed(&board))
			return fail("Coop 1P failed to arm Quick Sun on P1 sun slot");
		RelayQuickSunHud::Clear(&board);
	}

	// -------------------------------------------------------------------------
	// 2) Coop 2P Quick Sun + Avatar Toggle + Observer Migration + Keep-Card
	// -------------------------------------------------------------------------
	{
		auto st = std::make_unique<State>();
		st->roomMode = true;
		st->joined = true;
		st->ready = true;
		st->hasRoomSnapshot = true;
		st->room.match = 9;
		st->room.phase = 'P';
		st->room.result = 'R';
		st->room.capacity = 4;
		st->room.self = 1;
		st->room.coopRole = Role::P2;
		st->room.members = {
			RoomMember{1, 10, true, false, false, 0, "Team1"},
			RoomMember{2, 20, true, false, false, 0, "Seat2"},
			RoomMember{3, 30, true, false, false, 0, "Seat3"},
			RoomMember{4, 40, false, false, false, 0, "Seat4Offline"}
		};
		st->coop.role = Role::P2;
		st->coop.phase = Phase::Playing;
		st->coop.match = 9;
		st->coop.generation = 1;
		st->coop.boundState = 1;
		st->coop.control.peer = std::make_unique<DummyCoopChannel>();
		st->coop.frame.peer = std::make_unique<DummyCoopChannel>();
		DualHudState hud{};
		hud.stateVersion = 1;
		hud.p1Sun = 200;
		hud.p2Sun = 200;
		hud.giftWaitSeconds = 0;
		hud.slots.push_back({0, Role::P1, 0, static_cast<uint8_t>(SEED_PEASHOOTER), 255, 1, 1, 100, 0, 0, 0, 1, 1});
		hud.slots.push_back({1, Role::P2, 0, static_cast<uint8_t>(SEED_PEASHOOTER), 255, 1, 1, 100, 0, 0, 0, 1, 1});
		hud.slots.push_back({2, Role::P1, 1, static_cast<uint8_t>(SEED_SUNFLOWER), 255, 1, 1, 50, 0, 0, 0, 1, 1});
		hud.slots.push_back({3, Role::P2, 1, static_cast<uint8_t>(SEED_SUNFLOWER), 255, 1, 1, 50, 0, 0, 0, 1, 1});
		st->coop.hud = hud;

		const uint64_t now = SDL_GetTicks();
		{
			RelaySyncV2::SyncFramePayloadV2 p{};
			p.env_hud.emplace().terrain.emplace().bg_type = static_cast<uint8_t>(BACKGROUND_1_DAY);
			st->coop.battle.Reset(0, true);
			st->coop.battle.IngestWirePacket(makeV2Frame(0, 1, p), now);
		}

		app.mRelayMatchId = 9;
		app.mRelay = std::unique_ptr<RelayClient>(new RelayClient(std::move(st)));
		auto& rs = *app.mRelay->mState;
		CoopStageWidget widget(&app);
		widget.mWidgetManager = app.mWidgetManager.get();

		const auto hudLayout = CoopHudView::GetLayout(app, 4, false);
		const Sexy::Rect p1Sun(hudLayout.BankX(0), 0, CoopHudLayout::SunWidth, 87);
		const Sexy::Rect p2Sun = RelayQuickSunHud::CoopOwnTopSunRect(app, *rs.coop.hud);

		// Find exact teammate avatar coordinates via Board::HitCoopTeammateAvatar.
		auto findAvatarPoint = [&](int targetSeat, bool pool, bool roof) -> Sexy::Point {
			for (int y = 90; y < 560; y += 6)
			{
				for (int x = 0; x < 60; x += 6)
				{
					if (Board::HitCoopTeammateAvatar(app, x, y, pool, roof) == targetSeat)
						return {x, y};
				}
			}
			return {-1, -1};
		};
		const Sexy::Point av2 = findAvatarPoint(2, false, false);
		const Sexy::Point av3 = findAvatarPoint(3, false, false);
		const Sexy::Point av4 = findAvatarPoint(4, false, false);
		if (av2.mX < 0 || av3.mX < 0 || av4.mX < 0)
			return fail("Could not locate Coop 2P teammate avatar coordinates");

		// Clicking P1 sun slot must NOT arm 2P Quick Sun.
		widget.MouseDown(p1Sun.mX + 20, 40, 0, 1);
		if (RelayQuickSunHud::IsArmed(&widget))
			return fail("Coop 2P armed Quick Sun from P1 sun slot");

		// Clicking P2 sun slot arms, then clicking Seat 2 sends GiftSun, disarms same frame, stays on own lawn.
		widget.MouseDown(p2Sun.mX + 20, 40, 0, 1);
		if (!RelayQuickSunHud::IsArmed(&widget))
			return fail("Coop 2P failed to arm Quick Sun from P2 top sun slot");
		widget.MouseDown(av2.mX, av2.mY, 0, 1);
		if (RelayQuickSunHud::IsArmed(&widget) || app.mRelay->SpectatorTarget() != 0 ||
			rs.coop.pendingInputs.size() != 1 ||
			static_cast<InputAction>(rs.coop.pendingInputs.front().payload[0]) != InputAction::GiftSun ||
			static_cast<uint8_t>(rs.coop.pendingInputs.front().payload[1]) != 2)
			return fail("Coop 2P own-lawn Quick Sun gift failed");
		rs.coop.pendingInputs.clear();
		rs.coop.clickCooldownUntilMs.clear();

		// 2P pickup priority: a collectible sun hotspot overlapping P2 top sun slot sends PickUp and does NOT arm.
		{
			RelaySyncV2::SyncFramePayloadV2 p{};
			p.env_hud.emplace().terrain.emplace().bg_type = static_cast<uint8_t>(BACKGROUND_1_DAY);
			RelayCoopFrame::HotspotEntry hs{};
			hs.stableId = 42;
			hs.action = static_cast<uint8_t>(InputAction::PickUp);
			hs.x = static_cast<int16_t>(p2Sun.mX + 20);
			hs.y = 40;
			hs.radius = 28;
			p.coop_ext.emplace().hotspots.push_back(hs);
			rs.coop.battle.IngestWirePacket(makeV2Frame(0, 2, p), SDL_GetTicks());
			widget.MouseDown(p2Sun.mX + 20, 40, 0, 1);
			if (RelayQuickSunHud::IsArmed(&widget) || rs.coop.pendingInputs.size() != 1 ||
				static_cast<InputAction>(rs.coop.pendingInputs.front().payload[0]) != InputAction::PickUp)
				return fail("Coop 2P top sun click did not prioritize PickUp hotspot over Quick Sun");
			rs.coop.pendingInputs.clear();
			rs.coop.hotspotCooldownUntilMs.clear();
			// Restore clean frame without overlapping coin.
			RelaySyncV2::SyncFramePayloadV2 clean{};
			clean.env_hud.emplace().terrain.emplace().bg_type = static_cast<uint8_t>(BACKGROUND_1_DAY);
			clean.coop_ext.emplace();
			rs.coop.battle.IngestWirePacket(makeV2Frame(0, 3, clean), SDL_GetTicks());
		}

		// 2P armed cancel & swallow (lawn, card slot, butter, offline avatar, right-click, Esc).
		const Sexy::Rect p2Slot1Rect = CoopHudView::SlotRect(hudLayout, 1, 0);
		const Sexy::Rect butterRect = CoopHudView::ToolRect(hudLayout, 1);
		auto arm2PAndCancel = [&](auto&& fn, const char* label) -> bool {
			widget.MouseDown(p2Sun.mX + 20, 40, 0, 1);
			if (!RelayQuickSunHud::IsArmed(&widget))
				return false;
			fn();
			if (RelayQuickSunHud::IsArmed(&widget) || !rs.coop.pendingInputs.empty() ||
				app.mRelay->SpectatorTarget() != 0)
			{
				outError = std::string("Coop 2P Quick Sun cancel/swallow failed on: ") + label;
				return false;
			}
			return true;
		};
		if (!arm2PAndCancel([&] { widget.MouseDown(400, 300, 0, 1); }, "lawn")) return false;
		if (!arm2PAndCancel([&] { widget.MouseDown(p2Slot1Rect.mX + 10, p2Slot1Rect.mY + 10, 0, 1); }, "P2 slot")) return false;
		if (!arm2PAndCancel([&] { widget.MouseDown(butterRect.mX + 10, butterRect.mY + 10, 0, 1); }, "butter")) return false;
		if (!arm2PAndCancel([&] { widget.MouseDown(av4.mX, av4.mY, 0, 1); }, "offline avatar")) return false;
		if (!arm2PAndCancel([&] { widget.MouseDown(400, 300, 1, -1); }, "right click")) return false;
		if (!arm2PAndCancel([&] { widget.KeyDown(KEYCODE_ESCAPE, false); }, "Escape")) return false;

		// 2P Avatar Quick Toggle: own -> click 2 -> watch 2 -> click 2 again -> return home -> click 2 -> click 3 -> watch 3.
		widget.MouseDown(av2.mX, av2.mY, 0, 1);
		if (app.mRelay->SpectatorTarget() != 2)
			return fail("Coop 2P click seat 2 did not watch seat 2");
		widget.MouseDown(av2.mX, av2.mY, 0, 1);
		if (app.mRelay->SpectatorTarget() != 0)
			return fail("Coop 2P re-click seat 2 did not return home");
		widget.MouseDown(av2.mX, av2.mY, 0, 1);
		if (app.mRelay->SpectatorTarget() != 2)
			return fail("Coop 2P watch seat 2 failed");

		// 2P spectating seat 2: bottom own gift bank sun slot arms; armed right-click cancels WITHOUT exiting spectate;
		// arming again + clicking seat 3 gifts to seat 3 while staying on seat 2!
		{
			const Sexy::Rect vp(0, 0, BOARD_WIDTH, BOARD_HEIGHT);
			const Sexy::Rect chatEntry(10, BOARD_HEIGHT - 58, 48, 48);
			const auto bank = Board::ComputeSpectatorGiftBankLayout(vp, chatEntry, 0, 0, SEED_BANK_OFFSET_X_END, 2, 87);
			widget.MouseDown(bank.sun.mX + bank.sun.mWidth / 2, bank.sun.mY + bank.sun.mHeight / 2, 0, 1);
			if (!RelayQuickSunHud::IsArmed(&widget))
				return fail("Coop 2P spectating bottom gift bank sun slot failed to arm");
			widget.MouseDown(400, 300, 1, -1);
			if (RelayQuickSunHud::IsArmed(&widget) || app.mRelay->SpectatorTarget() != 2)
				return fail("Coop 2P spectating armed right-click did not cancel cleanly while staying on seat 2");
			widget.MouseDown(bank.sun.mX + bank.sun.mWidth / 2, bank.sun.mY + bank.sun.mHeight / 2, 0, 1);
			if (!RelayQuickSunHud::IsArmed(&widget))
				return fail("Coop 2P spectating re-arm failed");
			widget.MouseDown(av3.mX, av3.mY, 0, 1);
			if (RelayQuickSunHud::IsArmed(&widget) || app.mRelay->SpectatorTarget() != 2 ||
				rs.coop.pendingInputs.size() != 1 ||
				static_cast<InputAction>(rs.coop.pendingInputs.front().payload[0]) != InputAction::GiftSun ||
				static_cast<uint8_t>(rs.coop.pendingInputs.front().payload[1]) != 3)
				return fail("Coop 2P spectating Quick Sun failed to gift seat 3 while keeping view on seat 2");
			rs.coop.pendingInputs.clear();
			rs.coop.clickCooldownUntilMs.clear();
		}
		widget.MouseDown(av3.mX, av3.mY, 0, 1);
		if (app.mRelay->SpectatorTarget() != 3)
			return fail("Coop 2P click seat 3 while watching 2 did not switch to 3");
		app.mRelay->ExitSpectate(app);

		// ---------------------------------------------------------------------
		// 3) Coop 2P Illegal Planting Keep-Card (Local Pre-check + 1P Receipt)
		// ---------------------------------------------------------------------
		// 3a) Local pre-check on SyncV2 Pool scene with occupied tile, gravestone, crater, ground armor.
		{
			RelaySyncV2::SyncFramePayloadV2 p{};
			auto& terr = p.env_hud.emplace().terrain.emplace();
			terr.bg_type = static_cast<uint8_t>(BACKGROUND_3_POOL);
			auto& pl = p.plants.emplace().spawns.emplace_back();
			pl.plant_id = 1;
			pl.row = 0;
			pl.col = 1;
			pl.layer = 1;
			pl.seed_type = static_cast<uint8_t>(SEED_PEASHOOTER);
			pl.imitater_type = 255;
			pl.hp = pl.max_hp = 300;
			auto& gx = p.grid_and_fx.emplace();
			gx.grid_ops.push_back({0, 10, static_cast<uint8_t>(GRIDITEM_GRAVESTONE), 0, 2, 100, 0});
			gx.grid_ops.push_back({0, 11, static_cast<uint8_t>(GRIDITEM_CRATER), 0, 3, 100, 0});
			gx.grid_ops.push_back({0, 12, static_cast<uint8_t>(GRIDITEM_GROUND_ARMOR), 0, 4, 0, 1});
			rs.coop.battle.Reset(0, true);
			rs.coop.battle.IngestWirePacket(makeV2Frame(0, 10, p), SDL_GetTicks());

			// Select P2 Peashooter slot (slotId 1).
			widget.MouseDown(p2Slot1Rect.mX + 10, p2Slot1Rect.mY + 10, 0, 1);
			auto clickTile = [&](int col, int row, bool pool) {
				const int cx = LAWN_XMIN + col * LAWN_TILE_WIDTH + LAWN_TILE_WIDTH / 2;
				const int cy = LawnEnvironment::GridHitTopY(col, false) + row * LawnEnvironment::GridRowHeight(pool, false) + 30;
				widget.MouseDown(cx, cy, 0, 1);
				widget.MouseUp(cx, cy, 0, 1);
			};
			// Water without lily pad (1,2), occupied (1,0), grave (2,0), crater (3,0), ground armor (4,0).
			for (const auto [c, r] : std::array<std::pair<int, int>, 5>{{{1, 2}, {1, 0}, {2, 0}, {3, 0}, {4, 0}}})
			{
				clickTile(c, r, true);
				if (!rs.coop.pendingInputs.empty())
					return fail("Coop 2P local pre-check failed to intercept illegal tile");
			}
			// Card must still be selected -> immediately clicking legal grass tile (5, 0) sends Plant!
			clickTile(5, 0, true);
			if (rs.coop.pendingInputs.size() != 1 ||
				static_cast<InputAction>(rs.coop.pendingInputs.front().payload[0]) != InputAction::Plant)
				return fail("Coop 2P lost card selection after local pre-check illegal clicks");
			rs.coop.pendingInputs.clear();
			rs.coop.clickCooldownUntilMs.clear();
		}

		// 3b) 1P authoritative Result::InvalidTarget receipt preserves card & clears click cooldown for immediate legal retry.
		{
			RelaySyncV2::SyncFramePayloadV2 p{};
			p.env_hud.emplace().terrain.emplace().bg_type = static_cast<uint8_t>(BACKGROUND_1_DAY);
			rs.coop.battle.Reset(0, true);
			rs.coop.battle.IngestWirePacket(makeV2Frame(0, 20, p), SDL_GetTicks());

			// Re-ensure slot 1 is selected.
			widget.KeyDown(KEYCODE_ESCAPE, false);
			widget.MouseDown(p2Slot1Rect.mX + 10, p2Slot1Rect.mY + 10, 0, 1);

			const int cxBad = LAWN_XMIN + 1 * LAWN_TILE_WIDTH + 40;
			const int cyBad = LawnEnvironment::GridHitTopY(1, false) + 30;
			widget.MouseDown(cxBad, cyBad, 0, 1);
			widget.MouseUp(cxBad, cyBad, 0, 1);
			if (rs.coop.pendingInputs.size() != 1)
				return fail("Coop 2P did not send Plant on unblocked replica tile");
			const uint64_t badSeq = rs.coop.pendingInputs.front().header.cmdSeq;

			// Deliver InputAck(InvalidTarget) through the real control packet path so clickCooldownUntilMs is cleared!
			std::string ackPayload(1, static_cast<char>(Result::InvalidTarget));
			AppendLE<uint64_t>(ackPayload, 2ULL);
			const auto ackWire = Encode({Kind::InputAck, Phase::Playing, 9, 9, 0, 1, badSeq}, ackPayload);
			rs.ReadCoopControl(ackWire, Phase::Playing, nullptr, app);
			widget.Update();

			// Immediately (0ms later!) click legal tile (5, 0) -> must succeed without re-selecting card!
			const int cxGood = LAWN_XMIN + 5 * LAWN_TILE_WIDTH + 40;
			const int cyGood = LawnEnvironment::GridHitTopY(5, false) + 30;
			widget.MouseDown(cxGood, cyGood, 0, 1);
			widget.MouseUp(cxGood, cyGood, 0, 1);
			if (rs.coop.pendingInputs.size() != 1 ||
				static_cast<InputAction>(rs.coop.pendingInputs.front().payload[0]) != InputAction::Plant)
				return fail("Coop 2P did not keep card or clear click cooldown after 1P InvalidTarget receipt");
			const uint64_t goodSeq = rs.coop.pendingInputs.front().header.cmdSeq;

			// Deliver InputAck(Applied) -> Update() must clear selection!
			std::string okPayload(1, static_cast<char>(Result::Applied));
			AppendLE<uint64_t>(okPayload, 3ULL);
			rs.ReadCoopControl(Encode({Kind::InputAck, Phase::Playing, 9, 9, 0, 1, goodSeq}, okPayload), Phase::Playing, nullptr, app);
			widget.Update();

			// Clicking another tile after Applied must NOT send another Plant.
			widget.MouseDown(cxGood, cyGood, 0, 1);
			if (!rs.coop.pendingInputs.empty())
				return fail("Coop 2P did not clear card selection after Applied receipt");

			// Must-clear boundary: InsufficientSun receipt clears selection.
			widget.MouseDown(p2Slot1Rect.mX + 10, p2Slot1Rect.mY + 10, 0, 1);
			widget.MouseDown(cxGood, cyGood, 0, 1);
			const uint64_t sunSeq = rs.coop.pendingInputs.front().header.cmdSeq;
			std::string sunPayload(1, static_cast<char>(Result::InsufficientSun));
			AppendLE<uint64_t>(sunPayload, 4ULL);
			rs.ReadCoopControl(Encode({Kind::InputAck, Phase::Playing, 9, 9, 0, 1, sunSeq}, sunPayload), Phase::Playing, nullptr, app);
			widget.Update();
			widget.MouseDown(cxGood, cyGood, 0, 1);
			if (!rs.coop.pendingInputs.empty())
				return fail("Coop 2P did not clear card selection on InsufficientSun receipt");

			// Must-clear boundary: HUD slot becomes unavailable (flags=0).
			widget.MouseDown(p2Slot1Rect.mX + 10, p2Slot1Rect.mY + 10, 0, 1);
			rs.coop.hud->slots[1].flags = 0;
			widget.Update();
			rs.coop.hud->slots[1].flags = 1;
			widget.MouseDown(cxGood, cyGood, 0, 1);
			if (!rs.coop.pendingInputs.empty())
				return fail("Coop 2P did not clear card selection when slot became unavailable");
		}

		// 4) 1P vote-kicked -> 2P migrates to pure observer: clears armed Quick Sun immediately,
		//    blocks re-arming, and clicking currently watched avatar does NOT exit spectate.
		widget.MouseDown(p2Sun.mX + 20, 40, 0, 1);
		if (!RelayQuickSunHud::IsArmed(&widget))
			return fail("Coop 2P failed to arm before observer migration test");
		rs.room.observerSeat = 1;
		widget.Update();
		if (RelayQuickSunHud::IsArmed(&widget))
			return fail("Observer migration did not immediately clear 2P Quick Sun armed state");
		widget.MouseDown(p2Sun.mX + 20, 40, 0, 1);
		if (RelayQuickSunHud::IsArmed(&widget))
			return fail("Migrated pure observer was able to re-arm Quick Sun");

		// Pure observer avatar isolation: watching seat 2, clicking seat 2 stays on 2; clicking seat 3 switches to 3.
		rs.spectator.pendingTarget = 2;
		const auto obsLayout = Board::ComputeTeammateAvatarLayout(app, static_cast<int>(rs.room.members.size()), nullptr);
		const Sexy::Rect obs2 = obsLayout.GetTeammateAvatarRect(1, false, false);
		const Sexy::Rect obs3 = obsLayout.GetTeammateAvatarRect(2, false, false);
		widget.MouseDown(obs2.mX + obs2.mWidth / 2, obs2.mY + obs2.mHeight / 2, 0, 1);
		if (app.mRelay->SpectatorTarget() != 2)
			return fail("Pure observer re-click on watched seat 2 erroneously exited or switched");
		widget.MouseDown(obs3.mX + obs3.mWidth / 2, obs3.mY + obs3.mHeight / 2, 0, 1);
		if (app.mRelay->SpectatorTarget() != 3)
			return fail("Pure observer click on seat 3 did not switch to seat 3");

		// External /spectate (observerSeat=1, self=0) also cannot arm or exit spectate on re-click.
		rs.room.self = 0;
		widget.MouseDown(p2Sun.mX + 20, 40, 0, 1);
		if (RelayQuickSunHud::IsArmed(&widget))
			return fail("External /spectate observer was able to arm Quick Sun");
		widget.MouseDown(obs3.mX + obs3.mWidth / 2, obs3.mY + obs3.mHeight / 2, 0, 1);
		if (app.mRelay->SpectatorTarget() != 3)
			return fail("External /spectate re-click on watched seat 3 erroneously exited or switched");

		widget.mWidgetManager = nullptr;
	}

	return true;
}

bool RelayClient::ParseRelayBlindBoxLineForTest(const std::string& line)
{
	std::istringstream input(line);
	RelayBlindBox blindBox{};
	return ReadRelayBlindBox(input, blindBox);
}
