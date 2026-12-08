#include "ActiveGameConfig.h"
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#endif

#include "RelayClient.h"
#include "RelayOnline.h"
#include "RelayTransport.h"
#include "RelaySpectatorView.h"
#include "ZombieElementComponent.h"
#include "../Board.h"
#include "../Coin.h"
#include "../CursorObject.h"
#include "../LawnMower.h"
#include "../SeedPacket.h"
#include "../Zombie.h"
#include "../../GameConstants.h"
#include "../../LawnApp.h"
#include "../../PvzpLib/Attachment.h"
#include "Common.h"
#include "FileSystem.h"
#include "misc/KeyCodes.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <charconv>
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
constexpr unsigned RelayZombieWalkingBobsled = 1U << 3;
constexpr unsigned RelayZombieVaseHasteShift = 8;
constexpr unsigned RelayZombieVaseHasteMask = 0xffU << RelayZombieVaseHasteShift;

void AccumulateDamage(uint64_t& total, uint32_t amount)
{
	total += std::min<uint64_t>(amount, std::numeric_limits<uint64_t>::max() - total);
}

bool IsBreachableRelayZombie(int kind, bool mindControlled = false)
{
	return (kind >= ZOMBIE_NORMAL && kind <= ZOMBIE_POGO) ||
		(kind >= ZOMBIE_LADDER && kind <= ZOMBIE_IMP) ||
		kind == ZOMBIE_REDEYE_GARGANTUAR ||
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
constexpr uint64_t RelaySilenceMs = 6000;
constexpr uint64_t RelayOnlineAdmissionMs = 17000;
constexpr uint64_t RelayLobbyResumeMs = 15000;
constexpr uint64_t RelayMatchResumeMs = 30000;
constexpr uint64_t RelayFinishMaxMs = 11000;
constexpr int RelayDiscoveryPort = 27016;
constexpr int RelayRoomHandshakeVersion = 30;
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
		triggerPlant >= NUM_SEEDS_IN_CHOOSER || (frostbite != 0 && frostbite != 1))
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
		int barrierTriggered, barrierHp, barrierTicks, lethalBuffed, repairTicks;
	};
	std::optional<EnemyHexCarry> enemyHex;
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

bool ReadRelayCharm(std::istream& input, RelayCharm& charm)
{
	int mc = 0, dir = 0, owner = -1, phase = 0;
	std::string extra;
	if (!(input >> mc >> dir >> owner >> phase >> charm.bodyMax >> charm.healthPercent >> charm.damagePercent) ||
		mc != 1 || (dir != 0 && dir != 1) ||
		(owner != -1 && (owner < 1 || owner > 4)) || phase < 0 || phase > 2 ||
		charm.bodyMax <= 0 || charm.bodyMax > 150000 ||
		charm.healthPercent < 0 || charm.healthPercent > 100 ||
		charm.damagePercent < 0 || charm.damagePercent > 100)
		return false;
	input >> std::ws;
	if (!input.eof() &&
		(!(input >> charm.helmMax >> charm.extraMax >> charm.shieldMax >> charm.relayArmor) || (input >> extra) ||
			charm.helmMax < 0 || charm.helmMax > 10000 || charm.extraMax < 0 || charm.extraMax > 10000 ||
			charm.shieldMax < 0 || charm.shieldMax > 10000 || charm.relayArmor < 0 || charm.relayArmor > 1))
		return false;
	charm.mindControlled = mc != 0;
	charm.relayDirection = dir;
	charm.charmOwnerSeat = owner;
	charm.specialPhase = phase;
	return true;
}

bool ReadRelayTailTag(std::istream& input, const std::string& tag, RelayBlindBox& blindBox, RelayCharm& charm)
{
	if (tag == "BLINDBOX")
	{
		if (!ReadRelayBlindBox(input, blindBox))
			return false;
		std::string nextTag;
		if (input >> nextTag)
			return nextTag == "CHARM" && ReadRelayCharm(input, charm);
		return input.eof();
	}
	return tag == "CHARM" && ReadRelayCharm(input, charm);
}

bool ReadRelayArmor(std::istream& input, std::optional<RelayArmor>& armor, RelayBlindBox& blindBox, RelayCharm& charm, int kind, int helmHp, int shieldHp)
{
	std::string tag, extra;
	if (!(input >> tag))
		return input.eof();
	if (tag == "BLINDBOX" || tag == "CHARM")
		return ReadRelayTailTag(input, tag, blindBox, charm);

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
	int xp = 0;
	std::optional<RelayArmor::EnemyHexCarry> enemyHex;
	std::string nextToken;
	if (input >> nextToken)
	{
		if (nextToken == "BLINDBOX" || nextToken == "CHARM")
		{
			if (!ReadRelayTailTag(input, nextToken, blindBox, charm))
				return false;
		}
		else
		{
			const auto [ptr, ec] = std::from_chars(nextToken.data(), nextToken.data() + nextToken.size(), xp);
			if (ec != std::errc{} || ptr != nextToken.data() + nextToken.size())
				return false;
			if (input >> extra)
			{
				if (extra == "BLINDBOX" || extra == "CHARM")
				{
					if (!ReadRelayTailTag(input, extra, blindBox, charm))
						return false;
				}
				else
				{
					RelayArmor::EnemyHexCarry hex{};
					if (extra != "HEX" || !(input >> hex.bodyMax >> hex.helmMax >> hex.extraMax >> hex.shieldMax >>
						hex.initialPoints >> hex.initialMax >> hex.age >> hex.barrierTriggered >> hex.barrierHp >>
						hex.barrierTicks >> hex.lethalBuffed >> hex.repairTicks) ||
						hex.bodyMax <= 0 || hex.bodyMax > 100000 || hex.helmMax < helmHp || hex.helmMax > 10000 ||
						hex.extraMax < extraHelmHp || hex.extraMax > 10000 || hex.shieldMax < shieldHp || hex.shieldMax > 10000 ||
						hex.initialPoints < 0 || hex.initialPoints > 32 || hex.initialMax < hex.bodyMax || hex.initialMax > 120000 ||
						hex.age < 0 || hex.age > 4800 || hex.barrierTriggered < 0 || hex.barrierTriggered > 1 ||
						hex.barrierHp < 0 || hex.barrierHp > 500 || hex.barrierTicks < 0 || hex.barrierTicks > 400 ||
						(hex.barrierHp > 0 && (!hex.barrierTriggered || !hex.barrierTicks)) ||
						hex.lethalBuffed < 0 || hex.lethalBuffed > 1 || hex.repairTicks < 0 || hex.repairTicks >= 300)
						return false;
					enemyHex = hex;
					if (input >> extra)
					{
						if (!ReadRelayTailTag(input, extra, blindBox, charm))
							return false;
					}
				}
			}
		}
	}
	if ((charm.helmMax || charm.extraMax || charm.shieldMax || charm.relayArmor) &&
		(charm.helmMax < helmHp || charm.extraMax < extraHelmHp || charm.shieldMax < shieldHp))
		return false;
	const bool relayArmor = charm.relayArmor || (enemyHex && enemyHex->lethalBuffed);
	const auto maxArmor = [&](int hp, int carriedMax) {
		return hp > 0 && enemyHex ? carriedMax : charm.mindControlled ? (hp * 5 + 2) / 4 : hp;
	};
	if (extraHelmHp > maxArmor(Zombie::LayeredHelmHealth(extraType), enemyHex ? enemyHex->extraMax : 0) ||
		(Zombie::SupportsLayeredArmor(static_cast<ZombieType>(kind)) ?
			(helmHp > maxArmor(Zombie::LayeredHelmHealth(helmType), enemyHex ? enemyHex->helmMax : 0) || shieldHp > maxArmor(Zombie::LayeredShieldHealth(shieldType), enemyHex ? enemyHex->shieldMax : 0) ||
				(kind == ZOMBIE_DUCKY_TUBE && (shieldHp > 0 || enraged != 0)) ||
				(shield == SHIELDTYPE_NEWSPAPER && enraged != 0)) :
			((extraHelmHp > 0 && (!relayArmor || extraType != HELMTYPE_PAIL)) ||
				(enraged != 0 && (kind != ZOMBIE_NEWSPAPER || shieldHp != 0)))))
		return false;
	const int maxXp = kind == ZOMBIE_NORMAL ? 110 : kind == ZOMBIE_DUCKY_TUBE ? 80 : 0;
	if (xp < 0 || xp > maxXp || xp % 10 != 0)
		return false;
	armor = RelayArmor{helmType, extraType, extraHelmHp, shieldType, enraged != 0, xp, enemyHex};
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
	return std::format("{} {} {} {} {}", settings.capacity, settings.difficulty, settings.port,
		EncodeRelayText(settings.name), EncodeRelayText(settings.password));
}

std::string EncodeOnlineRoomSettings(const RelayClient::RoomSettings& settings)
{
	return std::format("{} {} {} {}", settings.capacity, settings.difficulty,
		EncodeRelayText(settings.name), EncodeRelayText(settings.password));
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
				!IsRelayToken(room.id) || room.port < 1 || room.port > 65535 || room.capacity < 2 || room.capacity > 4 ||
				room.occupied < 1 || room.occupied > room.capacity || room.difficulty < 0 || room.difficulty > RelayMaxDifficulty ||
				(locked != 0 && locked != 1))
				continue;
			std::string started;
			if (input >> started)
				room.started = started == "1";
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

struct RelayClient::State
{
	struct Request
	{
		std::string line;
		std::optional<ZombieID> zombie;
		int reservedSun = 0;
		int giftPacket = -1;
		bool bounce = false;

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
		};
		std::optional<CharmKillXpDelivery> charmKillXp;
	};

	struct GiftDebit
	{
		int cost;
		bool refunded = false;
	};

	std::map<uint64_t, Request> pending;
	std::deque<Kill> pendingKills;
	uint64_t nextKillSequence = 1, nextBossDmgSequence = 1;
	std::map<uint64_t, uint64_t> pendingBossDmgByAction;
	// Prefix of pendingKills sent on the current connection and awaiting acknowledgment.
	size_t sentKills = 0;
	std::set<uint64_t> acceptedGifts;
	uint64_t nextSunGiftAt = 0;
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
	std::string token, incoming;
	std::unique_ptr<RelayTransport> transport;
	std::function<std::unique_ptr<RelayTransport>()> makeTransport;
	int tcpPort = 0;
	uint64_t nextRequest = 1, revision = 0, retryAt = 0, lastContact = 0, nextPoll = 0;
	uint64_t createdAt = 0, disconnectedAt = 0, nextHeartbeat = 0;
	uint64_t foregroundAt = 0;
	int seat = 0;
	unsigned localUsedMowerRows = 0;
	unsigned receivedMowerRows = 0, exitedMowerRows = 0;
	std::optional<unsigned> activeMowerRows;
	char match = 'R';
	bool joined = false, ready = false, paused = false, manual = false;
	bool waitingForSync = false, testKeys = false;
	bool joinRejected = false;
	bool joinedBefore = false;
	bool roomMode = false, roomClosed = false, hasRoomSnapshot = false;
	bool roomHelloQueued = false;
	bool onlineHelloQueued = false, onlineCreateStarted = false;
	bool suspended = false;
	int pendingPort = 0;
	std::optional<int> roomAvatar;
	std::string roomHello, expectedRoom, departing;
	std::string configHash, configJson, activeConfigHash;
	std::size_t configLength = 0;
	std::deque<std::string> roomErrors;
	RoomInfo room;
	std::vector<RoomMember> memberUpdates;
	// The main thread owns the displayed frame and consumes audio. The online
	// worker hands off stamped packets through the transport's locked mailbox.
	struct SpectateIdentity
	{
		uint64_t epoch = 0;
		uint64_t peerId = 0;
		bool operator==(const SpectateIdentity&) const = default;
	};
	std::mutex mSpectateMutex;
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
		std::array<std::string, SpectatorFragmentLimit> fragments;
		uint64_t requestedAt = 0, lastFrameAt = 0, pendingPeerId = 0;
		uint64_t displayMatch = 0, displayPeerId = 0;
		SpectateIdentity lanSubscriptionIdentity, fragmentIdentity, audioIdentity;
		uint64_t nextQuery = 0, nextHeartbeat = 0, nextCaptureNs = 0, refillNs = 0, statsSince = 0;
		uint64_t onlineLastCaptureNs = 0;
		uint32_t generation = 1, uploadFrame = 0, incomingFrame = 0;
		uint32_t lastAudioSequence = 0;
		std::vector<RelaySpectatorView::AudioCue> pendingAudio;
		size_t uploadOffset = 0, received = 0, fragmentCount = 0;
		int pendingTarget = 0, activeTarget = 0;
		bool demand = false;
		bool versionMismatch = false;
		double sendCredit = 0, encodedMean = 0, backoff = 1;
		size_t sampled = 0, sent = 0, completed = 0, replaced = 0, congestionDrops = 0;
		size_t encodedBytes = 0, encodedPeak = 0, receivedBytes = 0, receivedPeak = 0, uploadBytes = 0;
	} spectator;

	SpectateIdentity CurrentSpectateIdentity() const
	{
		return {mSpectateEpoch, spectator.pendingPeerId};
	}

	bool IsSpectateViewActive() const
	{
		return room.phase == 'P' && room.result == 'R' && match == 'R' && !roomClosed && departing.empty() &&
			spectator.activeTarget != 0 && spectator.activeTarget == spectator.pendingTarget &&
			spectator.display && spectator.displayMatch == room.match && spectator.displayPeerId == spectator.pendingPeerId &&
			std::ranges::any_of(room.members, [this](const RoomMember& member) {
				return member.seat == spectator.activeTarget && member.id == spectator.displayPeerId;
			});
	}

	void ClearSpectator()
	{
		const std::lock_guard lock(mSpectateMutex);
		++mSpectateEpoch;
		StopOnlineSpectator();
		const auto generation = spectator.generation;
		const auto uploadFrame = spectator.uploadFrame;
		spectator = {};
		spectator.generation = generation + 1;
		spectator.uploadFrame = uploadFrame;
	}

	void ResetSpectatorFragments()
	{
		spectator.incomingFrame = 0;
		spectator.fragmentCount = spectator.received = 0;
		spectator.fragments = {};
		spectator.fragmentIdentity = {};
	}

	// Called with mSpectateMutex held.
	void SetSpectatorTarget(int target, uint64_t peerId, uint64_t now)
	{
		++mSpectateEpoch;
		++spectator.generation;
		spectator.pendingTarget = target;
		spectator.pendingPeerId = peerId;
		// A new subscription invalidates packets immediately. The last complete
		// frame remains usable as long as the match and member are unchanged.
		if (spectator.activeTarget != target || spectator.displayPeerId != peerId ||
			spectator.displayMatch != room.match)
		{
			spectator.activeTarget = 0;
			spectator.display.reset();
			spectator.displayMatch = spectator.displayPeerId = 0;
			spectator.displayName.clear();
		}
		spectator.lanSubscriptionIdentity = {};
		spectator.requestedAt = now;
		spectator.lastFrameAt = 0;
		spectator.lastAudioSequence = 0;
		spectator.pendingAudio.clear();
		spectator.audioIdentity = {};
		spectator.nextQuery = 0;
		spectator.versionMismatch = false;
		ResetSpectatorFragments();
		UpdateSpectatorSubscription(now);
		UpdateOnlineSpectatorSubscription();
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

	void UpdateSpectatorSubscription(uint64_t now)
	{
		if (IsOnlineRoom() || !joined || !hasRoomSnapshot || room.phase != 'P' || !transport || now < spectator.nextQuery)
			return;
		const auto target = SpectatorMember();
		const int seatToWatch = target != room.members.end() ? target->seat : 0;
		const auto query = std::format("SPECTATE 4 {} {} {}\n", room.match, seatToWatch, spectator.generation);
		if (transport->SendCapacity() >= query.size() + 4096 &&
			transport->TrySend(query) == RelayTransport::SendResult::Queued)
		{
			spectator.lanSubscriptionIdentity = {mSpectateEpoch, seatToWatch ? target->id : 0};
			spectator.nextQuery = now + 350;
		}
	}

	void ReadSpectatorDatagram(std::span<const char> packet, uint64_t now)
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
		if (!frame || frame < spectator.incomingFrame || count < 1 || count > SpectatorFragmentLimit ||
			index >= count || (index + 1 < count && packet.size() != header + SpectatorFragmentBytes))
			return;
		if (frame > spectator.incomingFrame)
		{
			ResetSpectatorFragments();
			spectator.incomingFrame = frame;
			spectator.fragmentCount = count;
			spectator.fragmentIdentity = identity;
		}
		if (spectator.fragmentIdentity != identity || spectator.fragmentCount != count || !spectator.fragments[index].empty())
			return;
		spectator.fragments[index].assign(packet.data() + header, packet.size() - header);
		if (++spectator.received != count)
			return;
		std::string data;
		for (size_t i = 0; i < count; ++i)
			data.append(spectator.fragments[i]);
		AcceptSpectatorFrame(data, spectator.fragmentIdentity, now);
		spectator.fragments = {};
		spectator.fragmentCount = spectator.received = 0;
	}

	void AcceptSpectatorFrame(std::string_view data, SpectateIdentity identity, uint64_t now)
	{
		if (!spectator.pendingTarget || !identity.peerId || identity != CurrentSpectateIdentity())
			return;
		const auto member = SpectatorMember();
		if (member == room.members.end())
			return;
		RelaySpectatorView::Snapshot frameView;
		const auto result = RelaySpectatorView::Decode(data, frameView);
		if (result == RelaySpectatorView::DecodeResult::VersionMismatch)
		{
			SetSpectatorTarget(0, 0, now);
			spectator.versionMismatch = true;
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
			spectator.receivedBytes += data.size();
			spectator.receivedPeak = std::max(spectator.receivedPeak, data.size());
			if (!spectator.lastFrameAt)
				SDL_Log("Relay spectator first frame: seat=%d bytes=%zu elapsed=%llu ms.",
					spectator.pendingTarget, data.size(), static_cast<unsigned long long>(now - spectator.requestedAt));
			spectator.display = std::move(frameView);
			spectator.displayMatch = room.match;
			spectator.displayPeerId = identity.peerId;
			spectator.activeTarget = spectator.pendingTarget;
			spectator.displayName = member->name;
			spectator.lastFrameAt = now;
		}
	}

	std::string CaptureSpectatorFrame(Board& board)
	{
		const auto now = SDL_GetTicks();
		std::array<RelaySpectatorView::AudioCue, RelaySpectatorView::MaxAudioCues> cues{};
		size_t count = 0;
		for (const auto& entry : battleAudio)
			if (now - entry.time <= 180)
				cues[count++] = entry.cue;
		return RelaySpectatorView::Capture(board, std::span(cues).first(count));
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

	void PublishSpectator(Board& board)
	{
		auto& view = spectator;
		const auto now = SDL_GetTicksNS();
		constexpr size_t burst = 8 * SpectatorPacketLimit;
		if (view.refillNs)
			view.sendCredit = std::min<double>(burst,
				view.sendCredit + (now - view.refillNs) * (static_cast<double>(SpectatorLanRate) / SpectatorSecondNs));
		view.refillNs = now;

		if (now >= view.nextCaptureNs)
		{
			auto frame = CaptureSpectatorFrame(board);
			if (!frame.empty() && frame.size() <= SpectatorFragmentLimit * SpectatorFragmentBytes)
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
			const auto goal = std::min(60.0,
				SpectatorLanRate / std::max(1.0, view.encodedMean)) * view.backoff;
			const auto interval = static_cast<uint64_t>(SpectatorSecondNs / goal) + 1;
			// Preserve fractional polling cadence, without trying to catch up after a stall.
			view.nextCaptureNs = std::max(view.nextCaptureNs + interval, now + (interval + 1) / 2);
		}

		for (size_t part = 0; part < 8; ++part)
		{
			if (view.upload.empty())
			{
				if (view.latest.empty() || view.sendCredit < std::min(view.latest.size(), SpectatorFragmentBytes) + SpectatorUploadHeader)
					break;
				view.upload.swap(view.latest);
				view.uploadOffset = 0;
				++view.uploadFrame;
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

	void PollSpectator(Board& board, uint64_t now)
	{
		if (room.phase != 'P' || match != 'R' || !departing.empty() || roomClosed)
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
		std::array<char, SpectatorPacketLimit + 1> buffer;
		for (size_t i = 0; i < 32; ++i)
		{
			const auto length = transport->PollSpectator(buffer);
			if (!length)
				break;
			if (target != room.members.end() && target->online)
				ReadSpectatorDatagram(std::span<const char>(buffer.data(), length), now);
		}
		if (spectator.demand)
			PublishSpectator(board);
		else
		{
			spectator.upload.clear();
			spectator.latest.clear();
			spectator.nextCaptureNs = spectator.refillNs = 0;
			spectator.sendCredit = spectator.encodedMean = 0;
			spectator.backoff = 1;
		}
		ReportSpectatorStats(now, spectator.demand || (target != room.members.end() && target->online));
	}

	void StopOnlineSpectator()
	{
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
		auto& view = spectator;
		const auto frameLimit = std::min(OnlineSpectatorPayloadLimit, limits.frameBytes);
		if (!limits.bytesPerSecond || !limits.framesPerSecond || !frameLimit)
		{
			view.sendCredit = 0;
			view.refillNs = 0;
			return;
		}
		const auto now = SDL_GetTicksNS();
		if (view.refillNs)
			view.sendCredit = std::min<double>(frameLimit,
				view.sendCredit + (now - view.refillNs) * (static_cast<double>(limits.bytesPerSecond) / SpectatorSecondNs));
		view.refillNs = now;
		const auto interval = (SpectatorSecondNs + limits.framesPerSecond - 1) / limits.framesPerSecond;
		// Reserve room for a maximum-size payload before encoding, then charge the actual bytes.
		if (view.sendCredit < frameLimit || (view.onlineLastCaptureNs && now - view.onlineLastCaptureNs < interval))
			return;
		view.onlineLastCaptureNs = now;
		++view.sampled;
		const auto frame = CaptureSpectatorFrame(board);
		view.encodedBytes += frame.size();
		view.encodedPeak = std::max(view.encodedPeak, frame.size());
		if (frame.empty() || frame.size() > frameLimit || !transport->SendSpectator(frame))
		{
			++view.congestionDrops;
			return;
		}
		view.sendCredit -= frame.size();
		view.uploadBytes += frame.size();
		++view.sent;
	}

	void UpdateOnlineSpectatorSubscription()
	{
		if (!IsOnlineRoom() || !joined || !hasRoomSnapshot || !transport || roomClosed || !departing.empty() ||
			room.phase != 'P' || room.result != 'R' || match != 'R' || onlineSpectatorDisabled)
			return;
		const auto target = SpectatorMember();
		const auto watchedSeat = target != room.members.end() && target->online ? target->seat : 0;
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
		if (!board || !joined || !hasRoomSnapshot || !transport || roomClosed || !departing.empty() ||
			room.phase != 'P' || room.result != 'R' || match != 'R')
		{
			StopOnlineSpectator();
			return;
		}
		if (onlineSpectatorDisabled)
			return;
		UpdateOnlineSpectatorSubscription();
		const auto request = onlineSpectatorRequest;
		std::array<char, OnlineSpectatorHeader + OnlineSpectatorPayloadLimit> buffer;
		const auto read = transport->PollOnlineSpectator(buffer);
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
				AcceptSpectatorFrame(std::string_view(buffer.data() + OnlineSpectatorHeader, read.size - OnlineSpectatorHeader),
					{read.epoch, read.peerId}, now);
			}
		}
		const auto limits = transport->GetOnlineSpectatorLimits();
		PublishOnlineSpectator(*board, limits);
		ReportSpectatorStats(now, limits.bytesPerSecond || request.seat);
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
		return supportsResults && damage.epoch && !damage.rebuilding && room.phase == 'P' &&
			room.result == 'R' && match == 'R' && !roomClosed && departing.empty();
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
		damage = {};
		finishUpdate = {};
		finishDeadline = 0;
		pending.clear();
		pendingKills.clear();
		nextKillSequence = 1;
		nextBossDmgSequence = 1;
		pendingBossDmgByAction.clear();
		sentKills = 0;
		acceptedGifts.clear();
		nextSunGiftAt = 0;
		pendingGiftRefunds.clear();
		debitedGifts.clear();
		spawnedZombies.clear();
		spawnedGifts.clear();
		appliedIceCasts.clear();
		appliedCharmKillXps.clear();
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
		clearSent.reset();
		replayAfter.reset();
		nextRequest = 1;
		revision = 0;
		match = 'R';
		ready = paused = manual = false;
	}

	void RoomError(std::string code)
	{
		if (roomErrors.size() < 16)
			roomErrors.push_back(std::move(code));
	}

	bool IsOnlineRoom() const { return !room.serverAddress.empty(); }

	static std::unique_ptr<State> OpenOnline(RelayOnline::Server server, std::string_view roomId)
	{
		auto state = std::make_unique<State>();
		state->expectedRoom = roomId;
		state->roomMode = true;
		state->room.crossNetwork = true;
		state->room.port = 0;
		state->room.serverAddress = server.address;
		state->createdAt = state->lastContact = SDL_GetTicks();
		state->makeTransport = [server = std::move(server)] { return RelayOnline::MakeTransport(server); };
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

	void Disconnect(uint64_t now)
	{
		if (transport)
		{
			transport->Close();
			onlineCreateStarted |= transport->CreateMayHaveReachedServer();
			transport.reset();
		}
		joined = ready = paused = waitingForSync = false;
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
		memberUpdates.clear();
		finishUpdate = {};
		// A queued report may not have reached the server. Totals can be replayed safely.
		for (auto& entry : damage.elements)
			entry.second.sent = 0;
		for (auto& entry : damage.ice)
			entry.second.sent = 0;
		damage.doneSent = false;
		sentKills = 0;
		if (roomMode && joinedBefore && !disconnectedAt)
			disconnectedAt = now;
		for (auto& teammate : teammates)
			teammate.online = false;
		incoming.clear();
		configHash.clear();
		configJson.clear();
		configLength = 0;
		deliveries.clear();
		clearSent.reset();
		replayAfter.reset();
		retryAt = now + 500;
	}

	bool Queue(std::string_view bytes, uint64_t now = SDL_GetTicks())
	{
		const auto result = transport ? transport->TrySend(bytes) : RelayTransport::SendResult::Closed;
		if (result == RelayTransport::SendResult::Queued)
			return true;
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

	void PollTransport(Board* board, uint64_t now)
	{
		if (roomClosed)
			return;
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
				Disconnect(now);
				return;
			}
			if (!IsOnlineRoom())
			{
				auto hello = roomMode ? (joinedBefore ? std::format("RESUME {} {} {}\n", RelayRoomHandshakeVersion, expectedRoom, token) : roomHello) :
					std::format("{} 3 {} {}\n", joinedBefore ? "RESUME" : "JOIN", seat, token);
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
			const auto hello = joinedBefore || resumeToLeave
				? std::format("RESUME {} {} {}\n", RelayRoomHandshakeVersion, expectedRoom, token) : roomHello;
			// The worker may already have rejected the connection and buffered the error.
			if (transport->TrySend(hello) == RelayTransport::SendResult::Queued)
				onlineHelloQueued = roomHelloQueued = true;
		}
		const auto silence = roomMode ? RelaySilenceMs : 5000;
		if (!IsOnlineRoom() && now - lastContact >= silence)
		{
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
				roomClosed = true;
				room.phase = 'X';
				RoomError(error);
			}
			Disconnect(now);
			return;
		}
		if (count && !roomMode)
			lastContact = now;
		incoming.append(buffer, count);
		size_t newline;
		while ((newline = incoming.find('\n')) != std::string::npos)
		{
			if (newline >= (roomMode ? 1024 : 256))
			{
				Disconnect(now);
				return;
			}
			const auto line = incoming.substr(0, newline);
			incoming.erase(0, newline + 1);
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
			else if (roomMode && HandleRoomLine(board, line, now))
			{
				if (!HasTransport())
					return;
				lastContact = now;
			}
			else if (roomMode || !board || !HandleLine(board, line))
			{
				if (!roomMode)
					joinRejected = line == "ERR JOIN";
				Disconnect(now);
				return;
			}
			if (!HasTransport())
				return;
		}
		if (incoming.size() > (roomMode ? 1024 : 256))
		{
			Disconnect(now);
			return;
		}
		if (IsOnlineRoom() && joined && now - lastContact >= silence)
		{
			Disconnect(now);
			return;
		}
		ReplayPending(now);
		if (HasTransport())
			FlushKills(now);
	}

	bool HandleRoomLine(Board* board, const std::string& line, uint64_t now)
	{
		if (line.starts_with("ERR "))
		{
			const auto code = line == "ERR JOIN" && !joined ? "VERSION" : line.substr(4);
			waitingForSync = false;
			memberUpdates.clear();
			if (IsOnlineRoom() && (joinedBefore || !token.empty()) &&
				(code == "UNAVAILABLE" || code == "BUSY" || code == "TIMEOUT"))
			{
				Disconnect(now);
				return true;
			}
			if (joined && code == "SESSION")
			{
				Disconnect(now);
				return true;
			}
			if (!joined || code == "KICKED" || code == "CLOSED")
			{
				roomErrors.clear();
				roomClosed = true;
				room.phase = 'X';
				Disconnect(now);
			}
			RoomError(code);
			return true;
		}
		if (line == "LEFT" || line == "CLOSED")
		{
			roomErrors.clear();
			roomClosed = true;
			room.phase = 'X';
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
			roomHello.clear();
			joined = joinedBefore = true;
			nextPoll = 0;
			nextHeartbeat = now + RelayHeartbeatMs;
			if (room.phase == 'P' && localUsedMowerRows != 0 && !QueueMowerReport())
				return true;
			if (room.phase == 'P' && activeMowerRows && exitedMowerRows != 0 && !QueueMowerExits())
				return true;
			if (!departing.empty())
			{
				if (resuming || IsOnlineRoom())
					Queue(departing + '\n', now);
			}
			else
			{
				if (roomAvatar && !Queue(std::format("AVATAR {}\n", *roomAvatar), now))
					return true;
				if (room.phase == 'P')
				{
					if (!Queue(BattleLine(manual ? "PAUSE 1" : "PAUSE 0"), now))
						return true;
					replayAfter = 0;
				}
			}
			return true;
		}
		if (!joined)
			return false;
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
			std::string extra;
			if (!(input >> matchId >> from >> sequence) ||
				(anInheritedCredit && (!(input >> child) || !child)) || !(input >> source) || !matchId || !sequence ||
				from < 1 || from > 4 || source < SEED_PEASHOOTER || source >= NUM_SEEDS_IN_CHOOSER || (input >> extra))
				return false;
			if (!gLawnApp || !gLawnApp->GetPlantStarSave())
				return true;
			if (appliedElementCredits.emplace(matchId, from, sequence, child).second)
			{
				gLawnApp->RecordPlantStat(static_cast<SeedType>(source), PlantStarStat::ZombiesKilled, 1);
				gLawnApp->SavePlantStars();
			}
			Queue(anInheritedCredit ? std::format("ACKPC {} {} {} {}\n", matchId, from, sequence, child) :
				std::format("ACKBC {} {} {}\n", matchId, from, sequence), now);
			return true;
		}
		if (line.starts_with("SPECTATE "))
		{
			if (room.phase != 'P')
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
			transport->SetSpectatorPort(udpPort);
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
			if (input >> marker && marker == "LOADOUT")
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
							seed > NUM_SEEDS_IN_CHOOSER || seeds.size() >= limit)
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
					std::ranges::find(member.loadoutPool, NUM_SEEDS_IN_CHOOSER) != member.loadoutPool.end())
					return false;
				for (size_t i = 0; i < cards.size(); i += 2)
				{
					const auto seed = cards[i], imitater = cards[i + 1];
					if (seed >= NUM_SEEDS_IN_CHOOSER || (seed == SEED_IMITATER ? imitater >= SEED_IMITATER : imitater != NUM_SEEDS_IN_CHOOSER))
						return false;
					member.loadoutCards.emplace_back(seed, seed == SEED_IMITATER ? imitater : SEED_NONE);
				}
				member.loadoutPreview = std::format("{} {} {}", member.loadoutSlots, pool, picked);
				member.loadoutReady = ready != 0;
			}
			memberUpdates.push_back(std::move(member));
			return true;
		}
		if (line.starts_with("ROOM "))
		{
			std::istringstream input(line.substr(5));
			RoomInfo update;
			std::optional<unsigned> mowerRows;
			finishUpdate = {};
			int locked;
			std::string name, password;
			if (!(input >> update.phase >> update.match >> update.capacity >> update.difficulty >> update.port >> locked >>
				update.self >> update.host >> update.swapFrom >> update.swapTo >> name >> update.id >> password >> update.result) ||
				std::string_view("WLCPFX").find(update.phase) == std::string_view::npos ||
				std::string_view("RVDA").find(update.result) == std::string_view::npos || update.id != expectedRoom ||
				update.capacity < 2 || update.capacity > 4 || update.difficulty < 0 || update.difficulty > RelayMaxDifficulty ||
				(IsOnlineRoom() ? update.port != 0 : update.port < 1 || update.port > 65535) ||
				(locked != 0 && locked != 1) ||
				update.self < 1 || update.self > update.capacity || update.host < 1 || update.host > update.capacity ||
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
			update.serverAddress = room.serverAddress;
			update.name = *nameText;
			update.password = *passwordText;
			update.members.swap(memberUpdates);
			if (update.match != room.match)
				ClearMatch();
			else
			{
				update.enemyHexVote = room.enemyHexVote;
				update.activeEnemyHexes = std::move(room.activeEnemyHexes);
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
			room = std::move(update);
			activeMowerRows = mowerRows;
			if ((room.phase != 'P' || room.result != 'R') && (!spectator.token.empty() || spectator.pendingTarget))
				ClearSpectator();
			if (room.phase == 'P')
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
			if (room.phase == 'X')
			{
				roomClosed = true;
				Disconnect(now);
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
				if (!(input >> vote.tier >> ready) || vote.tier < 1 || vote.tier > 3 || ready < 0 || ready > 1)
					return false;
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
				return vote.candidates[0] >= 0 && vote.candidates[1] >= 0 && vote.candidates[0] != vote.candidates[1];
			}
			if (command == "ENEMY_HEX_VOTE_UPDATE")
			{
				vote.votes.fill(-1);
				while (input >> token)
				{
					if (token.size() < 3 || token[0] < '1' || token[0] > '4' || token[1] != ':')
						return false;
					const int choice = FindEnemyHex(std::string_view(token).substr(2));
					if (choice < 0 || std::ranges::find(vote.candidates, choice) == vote.candidates.end())
						return false;
					vote.votes[token[0] - '1'] = choice;
				}
				return true;
			}
			if (command == "ENEMY_HEX_VOTE_RESULT" || command == "ACTIVE_ENEMY_HEXES")
			{
				if (command == "ENEMY_HEX_VOTE_RESULT")
				{
					if (!(input >> id))
						return false;
					vote.selected = FindEnemyHex(id);
					if (vote.selected < 0 || std::ranges::find(vote.candidates, vote.selected) == vote.candidates.end())
						return false;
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
				!(stageProgress >= 0.0f && stageProgress <= 1.0f) || (input >> extra) ||
				snowTicks < 0 || snowTicks > 3000 || snowColumns < 0 || snowColumns >= (1 << MAX_GRID_SIZE_X) ||
				minIntervalMs < 1000 || maxIntervalMs < minIntervalMs || maxIntervalMs > 120000 ||
				flashMs < 10 || flashMs > 10000 || localFlashMs < 10 || localFlashMs > 10000 ||
				((isLightning != 0) != (mutatorId == "lightning_night")) ||
				(isLightning && mapId == static_cast<int>(StageMap::Fog)) ||
				(mutatorId == "full_pool" && (mapId != static_cast<int>(StageMap::Pool) || rows != 6)))
				return false;
			if (mutatorId.size() > 128 || mutatorId.find_first_not_of(
				"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-") != std::string::npos)
				return false;
			if (!room.hasStage || room.stage.index != stageIndex)
			{
				room.stage.boss = {};
				pendingBossDmgByAction.clear();
			}
			if (!room.hasStage || room.stage.index != stageIndex || static_cast<int>(room.stage.waves.size()) != waveCount)
				room.stage.waves.assign(static_cast<size_t>(waveCount), {});
			room.hasStage = true;
			room.stage.index = stageIndex;
			room.stage.progress = stageProgress;
			room.stage.total = totalStages;
			room.stage.map = static_cast<StageMap>(mapId);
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
			room.stage.snowColumns = snowColumns;
			room.stage.plantPicks = plantPicks;
			room.stage.augmentRounds = augmentRounds;
			room.stage.activeMutatorId = mutatorId.empty() || mutatorId == "-" ? std::nullopt
				: std::optional<std::string>(std::move(mutatorId));
			return true;
		}
		if (line.starts_with("BOSS "))
		{
			std::istringstream input(line.substr(5));
			uint64_t match = 0;
			int active = 0;
			StageInfo::BossInfo boss{};
			int isFire = 0;
			std::string extra;
			if (!(input >> match >> active >> boss.maxHp >> boss.hp >> boss.phase >>
				boss.action >> boss.actionSeq >> boss.actionRow >> boss.actionCol >>
				isFire >> boss.actionRemainingMs >> boss.hijackMutator >> boss.hijackRemainingMs >>
				boss.bgWaveSeq >> boss.bgSurgeSeq) ||
				(input >> extra) || match != room.match ||
				(active != 0 && active != 1) || (isFire != 0 && isFire != 1) ||
				boss.maxHp > static_cast<uint64_t>(INT_MAX) || boss.hp > boss.maxHp ||
				boss.phase > 3 || boss.action > 6)
				return false;
			boss.active = active != 0;
			boss.actionIsFire = isFire != 0;
			if (boss.hijackMutator == "-")
				boss.hijackMutator.clear();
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
		if (line.starts_with("OPENING_SUN "))
		{
			std::istringstream input(line.substr(12));
			uint64_t matchId = 0;
			int sun = 0;
			std::string extra;
			if (!(input >> matchId >> sun) || (input >> extra) || matchId != room.match || sun < 0 || sun > 4000)
				return false;
			room.openingSun = sun;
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
				if (aSeed < 0 || aSeed > SEED_IMITATER || aCandidates.size() >= 3 ||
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
			if (!(input >> aMatch >> aMemberId) || aMatch != room.match || (room.phase != 'C' && room.phase != 'P'))
				return false;
			auto aMember = std::ranges::find(room.members, aMemberId, &RoomMember::id);
			if (aMember == room.members.end())
				return false;
			aMember->heldAugments = {};
			const auto aDefinitions = GetRelayPerkDefinitions();
			std::string aToken;
			while (input >> aToken)
			{
				if (aToken.size() < 3 || aToken.size() > 66 || aToken[1] != ':' || aToken[0] < '1' || aToken[0] > '3')
					return false;
				const auto anId = std::string_view(aToken).substr(2);
				const auto aPerk = std::ranges::find(aDefinitions, anId, &RelayPerkDefinition::id);
				if (aPerk != aDefinitions.end())
					aMember->heldAugments.AddLevel(*aPerk, static_cast<RelayPerkQuality>(aToken[0] - '0'));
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
				std::none_of(room.members.begin(), room.members.end(), [&](const auto& member) { return member.id == draft.member; }) ||
				std::any_of(room.augments.begin(), room.augments.end(), [&](const auto& old) { return old.member == draft.member && old.round == round; }))
				return false;
			draft.round = round;
			std::string candidate;
			while (input >> candidate)
			{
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
			room.augments.push_back(std::move(draft));
			return true;
		}
		return HandleLine(board, line);
	}
	void ApplyGiftDebits(Board& board)
	{
		for (const auto id : acceptedGifts)
		{
			const auto request = pending.find(id);
			board.mSunMoney -= request->second.reservedSun;
			debitedGifts.emplace(id, GiftDebit{request->second.reservedSun});
			if (request->second.giftPacket >= 0)
				board.mSeedBank->mSeedPackets[request->second.giftPacket].WasPlanted(false);
			pending.erase(request);
		}
		acceptedGifts.clear();
	}

	void ApplyGiftRefunds(Board& board)
	{
		if (!joined || match != 'R' || (roomMode && room.phase != 'P'))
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
		if (roomMode && (room.phase != 'P' || room.result != 'R' || match != 'R' || board.mLevelComplete))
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
						if (board.mCoins.mSize >= board.mCoins.mMaxSize)
							continue;
						auto* card = board.AddCoin(190 + from * 100, 100, COIN_USABLE_SEED_PACKET, COIN_MOTION_FROM_SKY);
						card->mUsableSeedType = static_cast<SeedType>(delivery.seed);
						card->mUsableSeedImitater = static_cast<SeedType>(delivery.imitater);
						card->mIsRelayGiftCard = true;
						card->mGiftStarLevel = static_cast<int8_t>(delivery.starLevel);
						card->mGiftSlotDamage = delivery.slotDamage;
						card->mGiftChosen = delivery.chosen;
						card->mGiftImitaterStarLevel = static_cast<int8_t>(delivery.imitaterStarLevel);
					}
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
						if (delivery.kind == ZOMBIE_JALAPENO_HEAD && delivery.charm.charmOwnerSeat > 0)
							incomingJalapenos.insert_or_assign(board.ZombieGetID(zombie),
								IncomingElement{delivery.id, SEED_HYPNOSHROOM, delivery.charm.charmOwnerSeat});
					}
					else
					{
						board.mIncomingRelayZombies.insert(board.ZombieGetID(zombie));
					}
					zombie->mBodyHealth = delivery.body;
					if (!delivery.blindBox.isBlindBox && delivery.armor)
					{
						const auto& armor = *delivery.armor;
						zombie->RestoreArmor(armor.helm, delivery.helmet, armor.extraHelm, armor.extraHelmHp,
							armor.shield, delivery.shield, armor.enraged);
						zombie->mInitialArmorExperience = armor.initialArmorExperience;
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
								zombie->mEnemyHexLethalRelayBuffed = charm.relayArmor != 0;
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
							zombie->mEnemyHexLethalRelayBuffed = hex.lethalBuffed != 0;
								zombie->mEnemyHexRepairTicks = hex.repairTicks;
							if (delivery.bounceSource == ZombieBounceSource::None)
								zombie->ApplyEnemyHexArrival();
							else
								zombie->RefreshEnemyHexArmorImages();
						}
					}
					else
					{
						constexpr unsigned flags = (1U << DAMAGE_DOESNT_LEAVE_BODY) | (1U << DAMAGE_DOESNT_CAUSE_FLASH);
						if (zombie->mHelmHealth > delivery.helmet)
							zombie->TakeHelmDamage(zombie->mHelmHealth - delivery.helmet, flags);
						if (zombie->mShieldHealth > delivery.shield)
							zombie->TakeShieldDamage(zombie->mShieldHealth - delivery.shield, flags);
					}
					const bool hasObject = (delivery.flags & 1U) != 0;
					const bool postVault = (delivery.flags & 2U) != 0;
					const bool balloonDropped = (delivery.flags & 4U) != 0;
					if (zombie->mZombieType == ZOMBIE_POLEVAULTER && (postVault || !hasObject))
					{
						zombie->mHasObject = false;
						zombie->mZombiePhase = ZombiePhase::PHASE_POLEVAULTER_POST_VAULT;
						zombie->mZombieAttackRect = Rect(50, 0, 20, 115);
						zombie->StartWalkAnim(0);
					}
					else if (zombie->mZombieType == ZOMBIE_BALLOON && balloonDropped)
					{
						zombie->mHasObject = false;
						zombie->mZombiePhase = ZombiePhase::PHASE_ZOMBIE_NORMAL;
						zombie->StartWalkAnim(0);
					}
					else if ((delivery.flags & ~RelayZombieVaseHasteMask) != 0 || zombie->mZombieType == ZOMBIE_GARGANTUAR ||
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
			return true;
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
			if (roomMode)
				CommitFinish();
			if (roomMode && room.phase == 'W' && roster == "-")
				return true;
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
				std::erase_if(pending, [](const auto& item) { return item.second.reservedSun != 0; });
				acceptedGifts.clear();
				pendingGiftRefunds.clear();
				debitedGifts.clear();
				spawnedGifts.clear();
			}
			if (board && ready && !paused && !manual && match == 'R' && (!roomMode || (room.phase == 'P' && DamageReady())))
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
		if (command == "BREACHED" || command == "BOUNCE_EXITED" || command == "GIFTED" || command == "REJECT" || command == "CHARMKILLXPED")
		{
			uint64_t id;
			if (!(input >> id))
				return false;
			auto request = pending.find(id);
			if (request != pending.end())
			{
				if (command == "GIFTED" && request->second.reservedSun != 0)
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
					auto* zombie = board->ZombieTryToGet(*request->second.zombie);
					if (zombie && !zombie->mDead)
						zombie->DieNoLoot();
				}
				else if (board && request->second.bounce && request->second.zombie &&
					(command == "BOUNCE_EXITED" || command == "REJECT"))
				{
					auto* zombie = board->ZombieTryToGet(*request->second.zombie);
					pending.erase(request);
					if (zombie && !zombie->mDead)
						zombie->FinishBounceAsKill();
					return true;
				}
				else if (command == "REJECT" && request->second.zombie)
				{
					SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Relay request %llu rejected.",
						static_cast<unsigned long long>(id));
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
			if (cost == 0 || amount != cost)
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
			if (!(input >> delivery.id.first >> delivery.id.second >> xp.stageIndex >> xp.xpAmount) || (input >> extra) ||
				delivery.id.first < 1 || delivery.id.first > room.capacity || delivery.id.first == room.self ||
				delivery.id.second == 0 || xp.stageIndex < 1 || xp.xpAmount == 0 || xp.xpAmount > 500)
				return false;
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
			if (!ReadRelayArmor(input, delivery.armor, delivery.blindBox, delivery.charm, delivery.kind, delivery.helmet, delivery.shield) ||
				!IsBreachableRelayZombie(delivery.kind, delivery.charm.mindControlled || delivery.hasBeenBounced) ||
				(delivery.bounceSource != ZombieBounceSource::None && delivery.charm.mindControlled) ||
				(delivery.charm.mindControlled && delivery.charm.bodyMax < delivery.body))
				return false;
			deliveries.push_back(delivery);
			return true;
		}
		if (command == "SUN" && (input >> delivery.id.first >> delivery.id.second >> delivery.sun) &&
			(delivery.sun == SunGiftAmount || (roomMode && delivery.sun == ColonySunAmount &&
				delivery.id.first >= 1 && delivery.id.first <= room.capacity)))
		{
			deliveries.push_back(delivery);
			return true;
		}
		if (roomMode && (command == "CARD" || command == "CARDHEX") &&
			(input >> delivery.id.first >> delivery.id.second >> delivery.seed >> delivery.imitater) &&
			delivery.id.first >= 1 && delivery.id.first <= room.capacity &&
			((delivery.seed >= SEED_PEASHOOTER && delivery.seed < SEED_IMITATER && delivery.imitater == SEED_NONE) ||
				(delivery.seed == SEED_IMITATER && delivery.imitater >= SEED_PEASHOOTER && delivery.imitater < SEED_IMITATER)))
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
		SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Relay rejected a request: %s", line.c_str());
		return false;
	}
};

RelayClient::RelayClient(std::unique_ptr<State> theState) : mState(std::move(theState)) {}
RelayClient::~RelayClient()
{
	if (!mState->activeConfigHash.empty())
		ActiveGameConfig::Reset();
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
	bool includeOnline)
{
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
	else if (!query && now >= nextQuery)
		query.emplace(server, RelayOnline::Query::Operation::Rooms);
	std::string snapshot;
	if (query && query->Poll(snapshot))
	{
		query.reset();
		nextQuery = now + 1000;
		publicRooms.clear();
		if (snapshot.starts_with("OK\n"))
		{
			error.clear();
			std::istringstream lines(snapshot.substr(3));
			for (std::string line; std::getline(lines, line);)
			{
				std::istringstream fields(std::move(line));
				RoomListing room;
				std::string name, host, extra;
				int locked = 0;
				if (!(fields >> room.id >> room.capacity >> room.occupied >> room.difficulty >> locked >> name >> host) ||
					!IsRelayToken(room.id) || room.capacity < 2 || room.capacity > 4 ||
					room.occupied < 0 || room.occupied > room.capacity || room.difficulty < 0 || room.difficulty > RelayMaxDifficulty ||
					(locked != 0 && locked != 1))
					continue;
				if (fields >> extra)
				{
					if (extra != "1" || (fields >> extra))
						continue;
					room.started = true;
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
	int avatar, std::string_view playerName)
{
#ifdef PVZ_RELAY_ONLINE
	auto server = RelayOnline::Selected();
	if (server.address.empty() || !IsRelayToken(identity) || avatar < 0 || avatar > 4 ||
		playerName.empty() || playerName.size() > 192 || settings.name.size() > 192 || settings.password.size() > 128 ||
		settings.capacity < 2 || settings.capacity > 4 || settings.difficulty < 0 || settings.difficulty > RelayMaxDifficulty)
		return nullptr;
	auto state = State::OpenOnline(std::move(server), "-");
	state->roomHello = std::format("CREATE {} {} {} {}\n", EncodeOnlineRoomSettings(settings), identity, avatar,
		EncodeRelayText(playerName));
	return std::unique_ptr<RelayClient>(new RelayClient(std::move(state)));
#else
	(void)settings; (void)identity; (void)avatar; (void)playerName;
	return nullptr;
#endif
}

std::unique_ptr<RelayClient> RelayClient::ConnectRoom(std::string_view address, int port,
	std::string_view roomId, std::string_view identity, int avatar, std::string_view name, std::string_view password,
	bool host, bool crossNetwork)
{
#ifdef PVZ_RELAY_ONLINE
	if (!host && crossNetwork)
	{
		auto server = RelayOnline::Selected();
		if (server.address.empty() || server.address != address || !IsRelayToken(roomId) || !IsRelayToken(identity) ||
			avatar < 0 || avatar > 4 || name.empty() || name.size() > 192 || password.size() > 128)
			return nullptr;
		auto state = State::OpenOnline(std::move(server), roomId);
		state->token = NewRelayToken();
		state->roomHello = std::format("JOIN {} {} {} {} {} {} {}\n", RelayRoomHandshakeVersion, state->expectedRoom, state->token, identity, avatar,
			EncodeRelayText(name), EncodeRelayText(password));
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
	state->roomMode = true;
	state->createdAt = SDL_GetTicks();
	state->lastContact = state->createdAt;
	state->token = NewRelayToken();
	state->roomHello = host ? std::format("HOST {} {} {} {} {} {} {}\n", RelayRoomHandshakeVersion, state->expectedRoom, hostSecret,
		state->token, identity, avatar, EncodeRelayText(name)) :
		std::format("JOIN {} {} {} {} {} {} {}\n", RelayRoomHandshakeVersion, state->expectedRoom, state->token, identity, avatar,
			EncodeRelayText(name), EncodeRelayText(password));
	return std::unique_ptr<RelayClient>(new RelayClient(std::move(state)));
#else
	(void)address; (void)port; (void)roomId; (void)identity; (void)avatar; (void)name; (void)password; (void)host;
	(void)crossNetwork;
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
	return mState->paused || mState->manual ? Status::Paused : Status::Playing;
}

void RelayClient::Update(Board& board)
{
	auto& state = *mState;
	const auto now = SDL_GetTicks();
	state.PollTransport(&board, now);
	if (!state.joined || state.replayAfter)
		return;
	if (now >= state.nextPoll && !BlocksBattle() && board.mCurrentWave >= board.mNumWaves && !board.AreEnemyZombiesOnScreen() &&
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
	if (state.IsOnlineRoom())
		state.PollOnlineSpectator(board, now);
	else if (board)
		state.PollSpectator(*board, now);
	if (state.roomClosed)
		return;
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
	if (!state.joined || state.replayAfter || !state.departing.empty())
		return;
	if (now >= state.nextHeartbeat && now - state.lastContact >= RelayHeartbeatMs)
	{
		if (!state.Queue("PING\n", now))
			return;
		state.nextHeartbeat = now + RelayHeartbeatMs;
	}
	if (state.waitingForSync || now < state.nextPoll)
		return;
	if (state.hasRoomSnapshot && !state.FlushDamage(now))
		return;
	const auto cardSeats = state.room.cardHexSeats ? state.room.cardHexSeats : state.room.cardGiftSeats;
	if (state.room.phase == 'P' && cardSeats && state.room.self > 0 &&
		(*cardSeats & (1U << (state.room.self - 1))) == 0 &&
		!state.Queue(state.BattleLine(state.room.cardHexSeats ? "CARDREADY HEX" : "CARDREADY"), now))
		return;
	if (!state.pendingBossDmgByAction.empty() && state.roomMode && state.room.phase == 'P' &&
		state.room.hasStage && state.room.stage.boss.active)
	{
		for (auto it = state.pendingBossDmgByAction.begin(); it != state.pendingBossDmgByAction.end(); )
		{
			if (it->second == 0)
			{
				it = state.pendingBossDmgByAction.erase(it);
				continue;
			}
			const uint32_t amount = static_cast<uint32_t>(std::min<uint64_t>(it->second, UINT32_MAX));
			const uint64_t seq = state.nextBossDmgSequence++;
			if (!state.Queue(state.BattleLine(std::format("BOSS_DMG {} {} {}", seq, amount, it->first)), now))
				break;
			it->second -= amount;
			if (it->second == 0)
				it = state.pendingBossDmgByAction.erase(it);
			else
				break;
		}
	}
	const bool aBossStage = state.room.hasStage && state.room.stage.boss.active;
	const bool aBossClearReady = !aBossStage || state.room.stage.boss.hp == 0;
	const bool aSunflowerStage = board && board->HasProtectSunflowerMutator();
	if (board && board->mSnowOutgoing.empty() && !board->mSnowAwaitingColumns && (!aSunflowerStage || state.damage.epoch != 0) &&
		!BlocksBattle() && aBossClearReady && (aBossStage || (board->mNumWaves > 0 && board->mCurrentWave >= board->mNumWaves && !board->AreEnemyZombiesOnScreen())) &&
		state.pending.empty() && state.pendingKills.empty() && state.clearSent != state.revision)
	{
		if (!state.QueueClear(now, aSunflowerStage ? std::optional(board->IsGoldenSunflowerAlive()) : std::nullopt))
			return;
	}
	const auto sync = state.supportsDefeatScene ? "SYNC RESULTS ANIM\n" : (state.supportsResults ? "SYNC RESULTS\n" : "SYNC\n");
	if (!state.Queue(sync, now))
		return;
	state.waitingForSync = true;
	state.nextPoll = now + (state.room.phase == 'P' || state.room.finish == FinishKind::StageClear ||
		state.room.finish == FinishKind::DefeatPending ? 50 : 150);
}

void RelayClient::SuspendRoom()
{
	auto& state = *mState;
	if (state.IsOnlineRoom() && !state.roomClosed && !state.suspended)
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
		state.retryAt = now;
	}
}

bool RelayClient::IsRoom() const { return mState->roomMode; }
bool RelayClient::IsRoomConnected() const { return mState->roomMode && mState->hasRoomSnapshot; }
bool RelayClient::IsRoomClosed() const { return mState->roomMode && mState->roomClosed; }
const RelayClient::RoomInfo& RelayClient::GetRoom() const { return mState->room; }

uint64_t RelayClient::GetFinishRemainingMs() const
{
	const auto now = SDL_GetTicks();
	return mState->finishDeadline > now ? mState->finishDeadline - now : 0;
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
		state.departing = command;
		state.StopOnlineSpectator();
		if (!state.roomHelloQueued)
		{
			state.roomClosed = true;
			state.room.phase = 'X';
			return;
		}
		if (state.IsOnlineRoom() && !state.joinedBefore)
			state.createdAt = SDL_GetTicks();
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
	SendRoomCommand(std::format("AVATAR {}", avatar));
}

void RelayClient::ChangeRoomSettings(const RoomSettings& settings)
{
	if (mState->IsOnlineRoom())
	{
		SendRoomCommand(std::format("CONFIG {}", EncodeOnlineRoomSettings(settings)));
		return;
	}
	if (mState->hasRoomSnapshot && mState->room.self == mState->room.host && settings.port != mState->room.port)
		mState->pendingPort = settings.port;
	SendRoomCommand(std::format("CONFIG {}", EncodeRoomSettings(settings)));
}

void RelayClient::ResetRoomMatch()
{
	if (mState->roomMode)
		mState->ClearMatch();
}

void RelayClient::NotifyBoardRebuilt()
{
	auto& state = *mState;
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

bool RelayClient::BlocksBattle() const
{
	return (mState->roomMode && (mState->room.phase != 'P' || !mState->hasRoomSnapshot || !mState->departing.empty())) ||
		!mState->DamageReady() ||
		!mState->ready || mState->replayAfter || mState->paused || mState->manual || mState->match != 'R';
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
	const int shieldHp = std::max(zombie.mShieldHealth, 0);
	unsigned flags = zombie.mHasObject ? 1U : 0U;
	if (zombie.mZombieType == ZOMBIE_POLEVAULTER && zombie.mZombiePhase == ZombiePhase::PHASE_POLEVAULTER_POST_VAULT)
		flags |= 2U;
	if (zombie.mZombieType == ZOMBIE_BALLOON && zombie.mZombiePhase != ZombiePhase::PHASE_BALLOON_FLYING)
		flags |= 4U;
	if (zombie.mZombieType == ZOMBIE_BOBSLED && !zombie.IsBobsledTeamWithSled())
		flags |= RelayZombieWalkingBobsled;
	if (theBounce && zombie.mZombieType == ZOMBIE_DIGGER && zombie.mPhaseBeforeThrow == PHASE_DIGGER_WALKING_WITHOUT_AXE)
		flags |= RelayZombieDiggerWithoutAxe;
	if (theBounce && zombie.mZombieType == ZOMBIE_JACK_IN_THE_BOX && zombie.mPhaseBeforeThrow != PHASE_JACK_IN_THE_BOX_RUNNING)
		flags |= RelayZombieJackWithoutBox;
	if (mState->roomMode)
		flags |= static_cast<unsigned>(board.VaseDropHasteTicks(&zombie)) << RelayZombieVaseHasteShift;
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
	command += std::format(" ARMOR {} {} {} {} {} {}", static_cast<int>(helm),
		static_cast<int>(zombie.mExtraHelmType), zombie.mExtraHelmHealth, static_cast<int>(shield),
		zombie.mIsEnraged || zombie.mZombiePhase == PHASE_NEWSPAPER_MAD ? 1 : 0, zombie.mInitialArmorExperience);
	if (mState->roomMode && (theBounce || mState->room.difficulty >= 2 || !mState->room.activeEnemyHexes.empty()) && !zombie.mMindControlled)
		command += std::format(" HEX {} {} {} {} {} {} {} {} {} {} {} {}",
			std::max(zombie.mBodyHealth, zombie.mBodyMaxHealth), zombie.mHelmMaxHealth,
			zombie.ExtraHelmMaxHealth(), zombie.mShieldMaxHealth, zombie.mEnemyHexInitialPoints,
			std::max(zombie.mBodyMaxHealth, zombie.mEnemyHexInitialMaxHealth), zombie.mEnemyHexAge,
			zombie.mEnemyHexBarrierTriggered ? 1 : 0, zombie.mEnemyHexBarrierHealth, zombie.mEnemyHexBarrierTicks,
			zombie.mEnemyHexLethalRelayBuffed ? 1 : 0, zombie.mEnemyHexRepairTicks);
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

void RelayClient::ReportKill(const Zombie& theZombie)
{
	const auto type = theZombie.mZombieType;
	auto& state = *mState;
	if (!state.room.hasProgress || state.room.phase != 'P' || state.room.result != 'R' ||
		state.match != 'R' || state.roomClosed || !state.departing.empty() ||
		type < ZOMBIE_NORMAL || type >= NUM_ZOMBIE_TYPES)
		return;
	state.pendingKills.push_back({state.nextKillSequence++, type, theZombie.mInitialArmorExperience});
}

void RelayClient::ReportCharmKillXp(const Zombie& theZombie, int theTargetSeat)
{
	auto& state = *mState;
	if (!state.roomMode || !state.room.hasProgress || !state.room.hasStage ||
		state.room.phase != 'P' || state.room.result != 'R' || state.match != 'R' ||
		state.roomClosed || !state.departing.empty() ||
		theTargetSeat <= 0 || theTargetSeat > state.room.capacity || theTargetSeat == state.seat)
		return;
	if (theZombie.mZombieType == ZOMBIE_BACKUP_DANCER || theZombie.mZombieType == ZOMBIE_IMP)
		return;
	const auto id = state.nextRequest++;
	auto line = state.BattleLine(std::format("CHARMKILLXP {} {} {} {} {}", id, theTargetSeat, state.room.stage.index,
		static_cast<int>(theZombie.mZombieType), theZombie.mInitialArmorExperience));
	const auto request = state.pending.emplace(id, State::Request{std::move(line), std::nullopt}).first;
	if (state.joined && !state.replayAfter)
		state.Queue(request->second.line);
}

void RelayClient::ReportBossDamage(uint32_t theAmount)
{
	if (!mState->roomMode || theAmount == 0)
		return;
	mState->pendingBossDmgByAction[mState->room.stage.boss.actionSeq] += theAmount;
}

void RelayClient::ReportBossInterrupt(uint64_t theActionSeq)
{
	if (!mState->roomMode || !mState->joined || mState->replayAfter)
		return;
	mState->Queue(mState->BattleLine(std::format("BOSS_INT {}", theActionSeq)));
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
	mState->manual = held;
	if (mState->joined)
		mState->Queue(mState->BattleLine(held ? "PAUSE 1" : "PAUSE 0"));
}

bool RelayClient::HoldsManualPause() const
{
	return mState->manual;
}

void RelayClient::WatchTeammate(int seat, LawnApp& app)
{
	if (!seat)
	{
		ExitSpectate(app);
		return;
	}
	auto& state = *mState;
	if (state.room.phase != 'P' || state.match != 'R' || !state.departing.empty() || seat == state.room.self)
		return;
	const auto member = std::find_if(state.room.members.begin(), state.room.members.end(),
		[seat](const RoomMember& member) { return member.seat == seat; });
	if (member == state.room.members.end())
		return;
	state.RequestSpectatorTarget(seat, member->id, SDL_GetTicks());
	app.SyncSpectatorAudio(state.IsSpectateViewActive() ? seat : 0, false);
}

void RelayClient::ExitSpectate(LawnApp& app)
{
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
	auto& state = *mState;
	if (state.room.phase != 'P' || state.match != 'R' || !state.departing.empty() ||
		!RelaySpectatorView::AudioSample({0, code}))
		return;
	const auto now = SDL_GetTicks();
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
	const bool active = IsSpectateViewActive() && app.mGameScene == SCENE_PLAYING && app.IsRelayRoomMatch();
	const bool playing = active && GetSpectatorStatus() == SpectatorStatus::Watching && !state.paused && !state.manual;
	app.SyncSpectatorAudio(active ? state.spectator.activeTarget : 0, playing);
	const std::lock_guard lock(state.mSpectateMutex);
	if (playing && state.IsSpectateViewActive() &&
		state.spectator.audioIdentity == state.CurrentSpectateIdentity())
	{
		for (const auto& cue : state.spectator.pendingAudio)
			if (const auto sample = RelaySpectatorView::AudioSample(cue))
				app.PlaySpectatorBattleSample(*sample);
	}
	state.spectator.pendingAudio.clear();
	state.spectator.audioIdentity = {};
}

RelayClient::SpectatorStatus RelayClient::GetSpectatorStatus() const
{
	const auto& state = *mState;
	const auto& view = state.spectator;
	if (state.room.phase != 'P' || state.match != 'R' || !state.departing.empty())
		return SpectatorStatus::Local;
	const auto now = SDL_GetTicks();
	if (!view.pendingTarget)
		return view.versionMismatch && now - view.requestedAt < 5000 ?
			SpectatorStatus::VersionMismatch : SpectatorStatus::Local;
	if (!state.hasRoomSnapshot)
		return SpectatorStatus::Reconnecting;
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
	return IsSpectateViewActive() ? &*view.display : nullptr;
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

bool RelayClient::CanGiftSun(const Board& board, int seat) const
{
	return !BlocksBattle() &&
		SDL_GetTicks() >= mState->nextSunGiftAt &&
		board.mSunMoney - ReservedSun() >= SunGiftCost &&
		std::none_of(mState->pending.begin(), mState->pending.end(),
			[](const auto& item) { return item.second.IsSunGift(); }) &&
		std::any_of(mState->teammates.begin(), mState->teammates.end(),
			[seat](const Teammate& teammate) { return teammate.seat == seat && teammate.online; });
}

bool RelayClient::GiftSun(Board& board, int seat)
{
	if (!CanGiftSun(board, seat))
		return false;
	const auto id = mState->nextRequest++;
	auto line = mState->BattleLine(std::format("GIFT {} {}", id, seat));
	const auto request = mState->pending.emplace(id, State::Request{std::move(line), std::nullopt, SunGiftCost}).first;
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

bool RelayClient::CanGiftPlant(Board& board, int seat, int spectatorSlot) const
{
	if (BlocksBattle() || !mState->room.cardGiftSeats ||
		seat <= 0 || seat > mState->room.capacity ||
		(*mState->room.cardGiftSeats & (1U << (seat - 1))) == 0 ||
		!std::any_of(mState->teammates.begin(), mState->teammates.end(),
			[seat](const Teammate& teammate) { return teammate.seat == seat && teammate.online; }))
		return false;

	const auto& cursor = *board.mCursorObject;
	const bool fromSlot = spectatorSlot >= 0;
	if (fromSlot ? (!SpectatorTarget() || GetSpectatorStatus() != SpectatorStatus::Watching ||
		board.mPaused)
		: (SpectatorTarget() || cursor.mCursorType != CursorType::CURSOR_TYPE_PLANT_FROM_BANK))
		return false;

	const int slot = fromSlot ? spectatorSlot : cursor.mSeedBankIndex;
	if (slot < 0 || slot >= board.mSeedBank->mNumPackets)
		return false;
	const auto& packet = board.mSeedBank->mSeedPackets[slot];
	if (fromSlot && (!packet.mActive || packet.mPacketType == SEED_NONE || packet.mSlotMachineCountDown > 0))
		return false;
	const int cost = packet.PlantingCost() + PlantGiftFee;
	return board.mSunMoney - ReservedSun() >= cost;
}

bool RelayClient::GiftPlant(Board& board, int seat, int spectatorSlot)
{
	if (!CanGiftPlant(board, seat, spectatorSlot))
		return false;
	const bool fromSlot = spectatorSlot >= 0;
	const int slot = fromSlot ? spectatorSlot : board.mCursorObject->mSeedBankIndex;
	auto& packet = board.mSeedBank->mSeedPackets[slot];
	const SeedType seed = packet.mPacketType;
	const SeedType imitater = packet.mImitaterType;
	const int cost = packet.PlantingCost() + PlantGiftFee;
	const auto id = mState->nextRequest++;
	const SeedType targetSeed = seed == SEED_IMITATER ? imitater : seed;
	const int targetStars = board.ActivePlantStarLevel(targetSeed);
	const auto hexSeats = mState->room.cardHexSeats.value_or(0);
	const bool hex = (hexSeats & (1U << (seat - 1))) && mState->room.self > 0 &&
		(hexSeats & (1U << (mState->room.self - 1)));
	const int slotDamage = hex ? packet.GetRelaySlotMachineBonus().damagePercent : 0;
	const int chosen = board.ChosenSlotBonusPercent(slot);
	const auto command = hex ? std::format("GIFTCARDHEX {} {} {} {} {} {} {} {} {} {}", id, seat, static_cast<int>(seed),
		static_cast<int>(imitater), cost, targetStars,
		seed == SEED_IMITATER ? std::to_string(board.ActivePlantStarLevel(SEED_IMITATER)) : "-",
		slotDamage, chosen, 0)
		: seed == SEED_IMITATER
			? std::format("GIFTCARD {} {} {} {} {} {} {}", id, seat, static_cast<int>(seed), static_cast<int>(imitater),
				cost, targetStars, board.ActivePlantStarLevel(SEED_IMITATER))
			: std::format("GIFTCARD {} {} {} {} {} {}", id, seat, static_cast<int>(seed), static_cast<int>(imitater), cost, targetStars);
	const auto line = mState->BattleLine(command);
	const auto request = mState->pending.emplace(id,
		State::Request{line, std::nullopt, cost, slot}).first;
	mState->Queue(request->second.line);
	// The picked packet stays inactive until the service accepts or rejects the gift.
	if (fromSlot)
		packet.Deactivate();
	else
		board.ClearCursor();
	return true;
}

int RelayClient::ReservedSun() const
{
	int reserved = 0;
	for (const auto& [_, request] : mState->pending)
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
