#pragma once

#include "../../ConstEnums.h"
#include <algorithm>
#include <cstdint>
#include <vector>
#include <span>

class Board;
class LawnApp;
namespace Sexy { class Graphics; }

namespace PlantStatusView
{
enum class Kind : uint8_t
{
	Caffeine, Wind, Plantern, Pumpkin, Lily, WaterSupply, FlowerPot, Armor, CrushCharge,
	Imitater, Sunflower, Repeater, TapDance, Star, Perk, SlotMachine, Count,
};
enum class Layer : uint8_t { Main, Pumpkin, Support };

struct Effect
{
	Kind kind;
	uint16_t value = 0;
	uint16_t extra = 0;
	uint16_t ticks = 0;
};

struct PlantEntry
{
	uint32_t id;
	SeedType seed;
	uint8_t column;
	uint8_t row;
	Layer layer;
	int16_t x;
	int16_t y;
	uint16_t criticalRateBasisPoints;
	int32_t health = 0;
	int32_t maxHealth = 0;
	int16_t healthBonusPercent = 0;
	int16_t damageBonusPercent = 0;
	int16_t speedBonusPercent = 0;
	uint16_t projectileSpeedPercent = 0;
	int16_t elementBuildupPercent = 0;
	uint8_t statFlags = 0;
	std::vector<Effect> effects;
	int32_t armor = 0;
	int32_t maxArmor = 0;
	uint8_t starLevel = 0;
	uint8_t sunCritChargePercent = 0;
	uint16_t actionIntervalTicks = 0;
};

inline constexpr uint8_t StatFlagAttacks = 1 << 0;
inline constexpr uint8_t StatFlagProduces = 1 << 1;
inline constexpr uint8_t StatFlagFinalExecution = 1 << 2;
inline constexpr uint8_t StatFlagFiresProjectile = 1 << 3;
inline constexpr uint8_t StatFlagMakesSun = 1 << 4;
inline constexpr uint8_t StatFlagDealsDamage = 1 << 5;

inline constexpr unsigned MaxCriticalRateBasisPoints = 10000;
inline constexpr unsigned MaxPlants = 9 * 6 * 3;
inline constexpr unsigned MaxEffects = 48;

struct RemoteState
{
	uint32_t selected = 0;
	int detail = -1;
	int page = 0;
	int selectedCol = -1;
	int selectedRow = -1;
	std::vector<PlantEntry> entries;
};

struct RemoteHover
{
	uint64_t source = 0, since = 0;
	int cell = -1, downX = 0, downY = 0;
	bool touch = false;
	uint32_t plantId = 0;
	void Press(int x, int y, uint64_t now);
	void Move(int x, int y);
};

const PlantEntry* FindCell(std::span<const PlantEntry> entries, int col, int row);
void DrawRemoteHover(LawnApp& app, Sexy::Graphics* g, RemoteHover& hover,
	std::span<const PlantEntry> entries, int x, int y, bool pool, bool roof, uint64_t source, bool panel);

std::vector<PlantEntry> Capture(Board& board);
void CaptureInto(Board& board, std::vector<PlantEntry>& entries);
std::vector<PlantEntry> CaptureAt(Board& board, int x, int y);
void DrawRemote(LawnApp& app, Sexy::Graphics* g, RemoteState& state,
	const std::vector<PlantEntry>* frameEntries, int mouseX, int mouseY, bool mouseIn);
bool HandleRemoteClick(LawnApp& app, RemoteState& state, int x, int y);

// Resource & session lifecycle (zero Board sizeof impact).
void ReleaseSharedResources();
void ClearBoard(Board* board);
void ClearCoop(void* owner);

// Board dual-layer UI & [!] dual-mode interaction APIs.
void HandleBoardStateGuards(Board& board, int infoSeat, char phase, bool scorePrep,
	bool chatOpen, bool cursorNormal, bool blockingOverlay);
bool IsBoardOverlayOpen(const Board& board);
bool IsBoardFloatingCardOpen(const Board& board);
bool IsBoardDetailPanelOpen(const Board& board);
bool IsPointInBoardFloatingCard(const Board& board, int x, int y);
bool IsPointInBoardDetailPanel(const Board& board, int x, int y);
bool IsBoardDetailDragging(const Board& board);
struct DetailDeckItem
{
	SeedType seed = SEED_NONE;
	SeedType imitater = SEED_NONE;
	int starLevel = 0;
	bool inDeck = true;
};

inline void AddDetailPlant(std::vector<DetailDeckItem>& deck, SeedType seed, SeedType imitater, int level, bool inDeck)
{
	if (seed < 0 || seed >= NUM_SEED_TYPES || seed == SEED_NONE) return;
	if (seed != SEED_IMITATER) imitater = SEED_NONE;
	for (const auto& item : deck)
		if (item.seed == seed && item.imitater == imitater) return;
	deck.push_back({seed, imitater, std::clamp(level, 0, 3), inDeck});
}

inline void AppendFieldPlants(std::vector<DetailDeckItem>& deck, std::span<const PlantEntry> entries, auto starFromEntries)
{
	for (const auto& e : entries)
		AddDetailPlant(deck, e.seed, SEED_NONE, starFromEntries(e.seed), false);
}

constexpr bool RevealValid(int col, uint64_t expiry, uint64_t now)
{
	return col >= 0 && (!expiry || now < expiry);
}
constexpr bool ShowLiveCrit(bool remote) { return !remote; }
bool IsCellRevealed(const void* owner, int row, int col);
bool IsBoardCellRevealed(const Board& board, int row, int col);
void DrawBoardDetailPanel(Board& board, Sexy::Graphics* g);
void HandleBoardMouseMove(Board& board, int x, int y);
bool HandleBoardDetailMouseDown(Board& board, int x, int y, int clickCount);
bool HandleBoardDetailMouseMove(Board& board, int x, int y);
bool HandleBoardDetailMouseDrag(Board& board, int x, int y);
bool HandleBoardDetailMouseUp(Board& board, int x, int y, int clickCount);
bool HandleBoardDetailMouseWheel(Board& board, int delta);
bool HandleBoardCardClick(Board& board, int x, int y, int clickCount, bool overHud, bool coinHit);
bool HandleBoardBadgeClick(Board& board, int x, int y, bool overHud);
bool HandleBoardEscape(Board& board);

// CoopStageWidget (2P co-op & observer/spectator) unified APIs.
void UpdateCoopInspect(void* owner, LawnApp& app, std::span<const PlantEntry> entries,
	int mouseX, int mouseY, bool pointerIn, bool canInspect, bool pool, bool roof, uint64_t source, bool spectating);
void DrawCoopBadges(void* owner, LawnApp& app, Sexy::Graphics* g,
	std::span<const PlantEntry> entries, bool pool, bool roof);
void DrawCoopFloatingCard(void* owner, LawnApp& app, Sexy::Graphics* g,
	std::span<const PlantEntry> entries, bool pool, bool roof);
void DrawCoopDetailPanel(void* owner, LawnApp& app, Sexy::Graphics* g,
	std::span<const PlantEntry> entries);
bool IsCoopOverlayOpen(void* owner);
bool IsCoopFloatingCardOpen(void* owner);
bool IsCoopDetailPanelOpen(void* owner);
bool IsPointInCoopFloatingCard(void* owner, int x, int y);
bool IsPointInCoopDetailPanel(void* owner, int x, int y);
bool IsCoopDetailDragging(void* owner);
bool HandleCoopDetailMouseDown(void* owner, LawnApp& app, int x, int y, int clickCount);
bool HandleCoopDetailMouseMove(void* owner, int x, int y);
bool HandleCoopDetailMouseDrag(void* owner, int x, int y);
bool HandleCoopDetailMouseUp(void* owner, LawnApp& app, int x, int y, int clickCount);
bool HandleCoopDetailMouseWheel(void* owner, int delta);
bool HandleCoopCardClick(void* owner, LawnApp& app, std::span<const PlantEntry> entries,
	int x, int y, int clickCount, bool overHud, bool hotspotHit, bool pool, bool roof, uint64_t source, bool spectating);
bool HandleCoopBadgeClick(void* owner, LawnApp& app, std::span<const PlantEntry> entries,
	int x, int y, bool canInspect, bool pool, bool roof, uint64_t source, bool spectating);
bool HandleCoopLawnTap(void* owner, LawnApp& app, std::span<const PlantEntry> entries,
	int x, int y, bool canInspect, bool pool, bool roof, uint64_t source, bool spectating);
void HandleCoopMouseMove(void* owner, int x, int y, bool pointerIn);
bool HandleCoopEscape(void* owner);
}
