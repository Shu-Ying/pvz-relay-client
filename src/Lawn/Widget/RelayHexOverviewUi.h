#pragma once

#include "graphics/Graphics.h"
#include <cstdint>

class LawnApp;
class Board;

namespace RelayHexOverviewUi
{
void ResetOnOpen(uint64_t memberId = 0);
void CloseCleanup();
bool IsNarrowStatDrawerOpen();
void CloseNarrowStatDrawer();

// Layer-4 full-screen modal renderer (backdrop scrim + draft_panel_frame + dual tabs +
// 2-column scrollable card grid + fixed detail reading trough + shared Ally/Zombie stat wings).
void Draw(LawnApp& app, const Board* board, Sexy::Graphics* g, int mouseX, int mouseY, uint64_t memberId = 0);

// Returns true when cursor is hovering an interactive element (for CURSOR_HAND feedback).
bool HandleMouseMove(LawnApp& app, const Board* board, int x, int y, uint64_t memberId = 0);

// Handles left/right click while modal is open. Sets outCloseModal = true if user clicked
// the X close button or the dimmed backdrop outside the modal & wings.
bool HandleMouseDown(LawnApp& app, const Board* board, int x, int y, int clickCount, uint64_t memberId, bool& outCloseModal);

void HandleMouseDrag(LawnApp& app, const Board* board, int x, int y, uint64_t memberId = 0);
void HandleMouseUp(LawnApp& app, const Board* board, int x, int y, int clickCount, uint64_t memberId = 0);
bool HandleMouseWheel(LawnApp& app, const Board* board, int mouseX, int mouseY, int delta, uint64_t memberId = 0);

// Returns true if Escape closed an open 4:3 stat drawer (modal stays open);
// returns false if caller should close the entire overview modal.
bool HandleEscape();

// Returns true when (x, y) lies inside the visible overview panel, side wings,
// narrow-mode toggle buttons, or open narrow stat drawer (false on exposed lawn).
bool ContainsPoint(LawnApp& app, const Board* board, int x, int y, uint64_t memberId = 0);
bool IsDragging();
} // namespace RelayHexOverviewUi
