#pragma once

#include "RelayClient.h"
#include "RelayCoop.h"
#include "graphics/Color.h"
#include "misc/Rect.h"

#include <cstdint>
#include <string>

class Board;
class LawnApp;

namespace Sexy
{
class Graphics;
}

namespace RelayQuickSunHud
{
inline const Sexy::Color kWarmGold(0xF5, 0xD7, 0x6E);

enum class AvatarClickAction : uint8_t
{
	None = 0,
	WatchSeat,
	ReturnHome
};

enum class ArmResult : uint8_t
{
	Disabled = 0,
	InsufficientSun,
	CoolingDown,
	Armed
};

struct AttachedSunLayout
{
	Sexy::Rect sunBounds;
	Sexy::Rect badgeBounds;
	float centerX = 0.0f;
	float centerY = 0.0f;
	float radius = 22.0f;
	bool floating = false;
};

AvatarClickAction ResolveAvatarClickAction(bool isObserver, int selfSeat, int currentTargetSeat, int clickedSeat);

Sexy::Rect BoardOwnTopSunRect(const Board& board);
Sexy::Rect CoopOwnTopSunRect(const LawnApp& app, const RelayCoop::DualHudState& hud);
AttachedSunLayout ComputeAttachedSunLayout(const Sexy::Rect& viewport, const Sexy::Rect& safe,
	const Sexy::Rect& anchorSunRect, int mouseX, int mouseY, bool touchFloatingMode, uint32_t ticksMs);

bool IsArmed(const void* owner);
void Clear(const void* owner);
void ClearOwner(const void* owner);
void ClearAll();
void ShowToast(const void* owner, std::string text, uint64_t nowMs = 0);
std::string ActiveToast(const void* owner, uint64_t nowMs = 0);

bool HasEligibleBoardTeammate(const RelayClient& relay);
bool HasEligibleCoopTeammate(const RelayClient& relay);
bool IsValidBoardTarget(const Board& board, const RelayClient& relay, int seat);
bool IsValidCoopTarget(const RelayClient& relay, const RelayCoop::DualHudState* hud, int seat);

ArmResult CanArmBoard(const Board& board, const RelayClient& relay, uint8_t* outWaitSeconds = nullptr);
ArmResult TryArmBoard(Board& board, RelayClient& relay, const Sexy::Rect& sunRect, bool fromSpectatorBank);

ArmResult CanArmCoop(const LawnApp& app, const RelayClient& relay, const RelayCoop::DualHudState* hud,
	bool hasFreshBattleIfLocal, uint8_t* outWaitSeconds = nullptr);
ArmResult TryArmCoop(const void* owner, LawnApp& app, RelayClient& relay, const RelayCoop::DualHudState* hud,
	const Sexy::Rect& sunRect, bool fromSpectatorBank, bool hasFreshBattleIfLocal,
	int& outOfMoneyCounter, std::string* outNotice);

void ValidateBoard(const Board& board);
void ValidateCoop(const void* owner, const LawnApp& app, bool menuOpen, int augmentPage,
	bool hasFreshBattleIfLocal, bool detailPanelOpen);

void DrawNativeSunIcon(Sexy::Graphics* g, float cx, float cy, float scale, uint32_t ticksMs);
void DrawWarmGoldGlow(Sexy::Graphics* g, float cx, float cy, float radius, int centerAlpha);
void DrawAvatarQuickSunHighlight(Sexy::Graphics* g, const Sexy::Rect& rect, bool eligible, float scale, uint32_t ticksMs);
void DrawOverlay(const void* owner, LawnApp& app, Sexy::Graphics* g, const Sexy::Rect& currentSunRect,
	int mouseX, int mouseY, bool touchFloatingMode, uint64_t ticksMs);
} // namespace RelayQuickSunHud
