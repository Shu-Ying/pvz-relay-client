#pragma once

#include "../System/RelayDraftUiModel.h"
#include "../System/RelayPerks.h"
#include "../../ConstEnums.h"
#include "graphics/Graphics.h"
#include <string>

class LawnApp;
class Board;

namespace RelayDraftUi
{
enum class HudArt { Dock, Capsule, Crest, Panel, Medallion, Tab, Pact };
void DrawHudArt(Sexy::Graphics* g, LawnApp& app, HudArt art, const Sexy::Rect& rect,
	bool pressed = false, bool hovered = false, bool enabled = true);

enum class HitKind
{
	None = 0,
	Card = 1,
	Refresh = 2,
	Skip = 3,
	StageInfoPill = 4,
	StatWingToggleLeft = 5,
	StatWingToggleRight = 6,
	StatWingBody = 7,
};

struct HitResult
{
	HitKind kind = HitKind::None;
	int index = -1;
};

bool IsPurpleUpgradeSeed(SeedType seed);
std::string FormatDraftCountdownText(int seconds, std::string_view label);
std::string PlantCooldownBadgeText(LawnApp& app, SeedType seed);
std::string PlantSunCostBadgeText(LawnApp& app, SeedType seed);

std::string FormatPersonalCorruptionText(LawnApp& app, std::string_view pollutionId, int pollutionTier);
void ApplyHexSlotCorruptionMeta(
	LawnApp& app,
	HexSlotUiState& slot,
	int frameState,
	int effectiveTier,
	int promotionSteps,
	std::string_view pollutionId,
	float justPurifiedTimer = 0.0f,
	float justPromotedTimer = 0.0f);

PlantSlotUiState BuildPlantSlotState(LawnApp& app, SeedType seed, const DraftRefreshSlotState& refresh);
HexSlotUiState BuildHexSlotState(
	LawnApp& app,
	const RelayPerkDefinition& perk,
	RelayPerkQuality quality,
	bool fromTransmutation,
	const DraftRefreshSlotState& refresh,
	int frameState = 0,
	int promotionSteps = 0,
	std::string_view pollutionId = {},
	float justPurifiedTimer = 0.0f,
	float justPromotedTimer = 0.0f);

HitResult HitTestPlantDraft(const PlantDraftLayout& layout, bool showRefresh, int x, int y);
HitResult HitTestHexDraft(const HexDraftLayout& layout, bool showRefresh, bool showSkip, int x, int y);
HitResult HitTestHexDraftWithWings(
	const HexDraftLayout& layout,
	const DraftStatWingsLayout& wings,
	int openCollapsedWing,
	bool showRefresh,
	bool showSkip,
	int x,
	int y);

HexDraftStatsState BuildHexDraftStats(LawnApp& app, const Board* board, int openCollapsedWing = 0, uint64_t memberId = 0);
bool WantsHexStatWingsMouse(const HexDraftLayout& layout, const HexDraftStatsState& stats, int x, int y);

// Shared progress-bar Ally/Zombie stat wings renderer reused by both Hex Draft and In-Game Hex Overview.
// Pass hoveredDraftSlot = nullptr outside Hex Draft to disable incremental hover preview bars.
void DrawSharedStatWings(
	Sexy::Graphics* g,
	LawnApp& app,
	const DraftStatWingsLayout& wings,
	const HexDraftStatsState& stats,
	const HexSlotUiState* hoveredDraftSlot,
	int mouseX,
	int mouseY,
	double timeSec,
	const Box* collapsedDimArea = nullptr,
	bool hideZombieWing = false);

// Reusable beveled stone box & prismatic border primitives for Hex Overview cards.
void DrawSlateBeveledBox(
	Sexy::Graphics* g,
	const Box& box,
	int bevel,
	const Sexy::Color& fill,
	const Sexy::Color& border,
	int borderThickness = 1,
	bool recessed = false);
void DrawSlatePrismaticBorder(
	Sexy::Graphics* g,
	const Box& box,
	int thickness,
	double timeSec,
	int alpha = 255);

void DrawPlantDraft(
	Sexy::Graphics* g,
	LawnApp& app,
	const PlantDraftViewModel& vm,
	int logicalWidth,
	int mouseX,
	int mouseY,
	const HitResult& pressed,
	double timeSec,
	bool stageInfoTooltipPinned = false);

void DrawHexDraft(
	Sexy::Graphics* g,
	LawnApp& app,
	const HexDraftViewModel& vm,
	int logicalWidth,
	int mouseX,
	int mouseY,
	const HitResult& pressed,
	double timeSec);

// Standalone card renderer reused by transmutation reveal animation & observer snapshots.
// Set drawVfx = false when the caller performs a dedicated unclipped Layer-4 DrawHexCardVfx pass afterwards.
void DrawHexCard(
	Sexy::Graphics* g,
	LawnApp& app,
	const HexSlotBoxes& boxes,
	const HexSlotUiState& slot,
	bool hovered,
	bool pressed,
	double timeSec,
	int slotIndex = 0,
	bool lowFxMode = false,
	bool drawVfx = true);

// Draws Layer-4 unclipped additive sparkle VFX (4-corner crystals, drifting stardust, bursts) on top of cards.
void DrawHexCardVfx(
	Sexy::Graphics* g,
	LawnApp& app,
	const HexSlotBoxes& boxes,
	const HexSlotUiState& slot,
	bool hovered,
	bool pressed,
	double timeSec,
	int slotIndex = 0,
	bool lowFxMode = false);

// Draws a hand-painted primary slate button (btn_refresh_normal.png) with additive hover brighten,
// 1px pressed sink, custom text color (e.g., #F5D76E warm gold for Transmutation Continue), and silent fallback.
void DrawHandPaintedPrimaryButton(
	Sexy::Graphics* g,
	LawnApp& app,
	const Box& box,
	std::string_view label,
	bool pressed,
	bool hovered,
	bool enabled,
	const Sexy::Color& textColor);

// Draws the hand-painted slate/gold modal frame (with silent pure-code fallback) and centered title.
void DrawDraftModalShell(
	Sexy::Graphics* g,
	const Box& panel,
	const Box& titleBox,
	std::string_view title,
	LawnApp* app = nullptr);

// Hand-painted card & sparkle helpers reused by Score Mode stage-clear transition.
void DrawHandPaintedGoldCardFrame(Sexy::Graphics* g, LawnApp& app, const Sexy::Rect& rect);
void DrawHandPaintedAmplifiedCardFrame(Sexy::Graphics* g, LawnApp& app, const Sexy::Rect& rect);
void DrawStarSparkleAt(Sexy::Graphics* g, LawnApp& app, float cx, float cy, float sizePx, int alpha);

// Releases cached external hand-painted draft UI textures prior to OpenGL shutdown.
void ReleaseSharedResources();
} // namespace RelayDraftUi
