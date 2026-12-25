#pragma once

#include "misc/Rect.h"

#include <cstdint>

class Board;
class LawnApp;

namespace Sexy
{
class Graphics;
class Image;
}

namespace SeedTrophyFrameStyle
{
uint8_t ResolveLocalSeedFrameTrophyTier(const LawnApp* app);
uint8_t ResolveSeatTrophyTier(const LawnApp& app, int seat1Based);
uint8_t ResolveSpectatorTargetTrophyTier(const LawnApp* app);
uint8_t ResolveBoardSeedFrameTrophyTier(const Board* board);
void ResolveCoopTeamTrophyTiers(const LawnApp& app, int seatOverride, uint8_t& outP1Tier, uint8_t& outP2Tier);

Sexy::Image* GetTrophyImage(Sexy::Image* source, uint8_t tier);

void DrawSeedBankTrophyOverlay(Sexy::Graphics* g, int x, int y, int width, int height, uint8_t tier, int sunSlotWidth = 78);
void DrawSeedChooserTrophyOverlay(Sexy::Graphics* g, int x, int y, int width, int height, uint8_t tier, bool hasImitaterAddon);
void DrawToolSlotTrophyOverlay(Sexy::Graphics* g, const Sexy::Rect& rect, uint8_t tier);
void DrawStartButtonTrophyOverlay(Sexy::Graphics* g, const Sexy::Rect& rect, uint8_t tier, bool enabled);

void ReleaseSharedResources();
}
