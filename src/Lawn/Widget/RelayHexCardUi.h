#pragma once

#include "../../ConstEnums.h"
#include "../System/RelayDraftUiModel.h"
#include "graphics/Color.h"
#include "graphics/Graphics.h"
#include <string>
#include <string_view>

class LawnApp;
namespace Sexy { class GLImage; }

namespace RelayHexCardUi
{
using Box = RelayDraftUi::Box;

enum class TexId : std::size_t
{
	ShopHexSlot = 0,
	ShopHexPack1,
	ShopHexPack10,
	ShopHexWarehouse,
	HexDock9Slice,
	HexSlotLock,
	HexTierSilver,
	HexTierGold,
	HexTierPrismatic,
	Count
};

struct HorizontalCardSpec
{
	std::string title;
	std::string shortSummary;
	int quality = 1; // 1=Silver, 2=Gold, 3=Prismatic
	int badgeCount = 0; // if > 0 draws "×N" (or custom countBadgeText)
	std::string countBadgeText;
	SeedType plantIconSeed = SEED_NONE;
	bool isEnemy = false;
	bool srcTeam = false;
	bool srcPollution = false;
	bool srcPact = false;
	bool isEquipped = false;
	bool isExhausted = false;
};

Sexy::GLImage* GetTexture(LawnApp* app, TexId id);
void ReleaseSharedResources();

// Draws ui_hex_dock_9slice.png with 9-slice border preservation; silent fallback to beveled slate box.
void DrawHexDock9Slice(
	Sexy::Graphics* g,
	LawnApp& app,
	const Box& box,
	const Sexy::Color& fallbackFill = Sexy::Color(24, 32, 46, 240),
	const Sexy::Color& fallbackBorder = Sexy::Color(112, 132, 162, 235));

// Draws ui_hex_tier_silver/gold/prismatic.png (or geometric crystal fallback).
void DrawTierIcon(Sexy::Graphics* g, LawnApp& app, const Box& slot, int quality, double timeSec);

// Draws ui_hex_slot_lock.png (or minimal padlock fallback).
void DrawLockIcon(Sexy::Graphics* g, LawnApp& app, const Box& box, int alpha = 255);

// Draws native plant mini-card inside a recessed square slot.
void DrawPlantMiniIcon(Sexy::Graphics* g, const Box& slot, SeedType seed);

// Micro-3D beveled slate horizontal card shared by RelayHexOverviewUi and RelayHexWarehouseUi.
void DrawHexHorizontalCard(
	Sexy::Graphics* g,
	LawnApp& app,
	const Box& cardBox,
	const HorizontalCardSpec& spec,
	bool selected,
	bool hovered,
	double timeSec);

// Recessed dark slate reading trough (#151B24) shared by Overview and Warehouse detail zones.
void DrawRecessedDetailTrough(Sexy::Graphics* g, const Box& box);

// Micro-3D beveled slate tab shared by Overview and Warehouse header bars.
void DrawSlateTab(
	Sexy::Graphics* g,
	LawnApp& app,
	const Box& box,
	std::string_view label,
	bool active,
	bool hovered,
	bool enabled = true,
	bool enemyTint = false,
	bool showLockIcon = false);

// Single-line ellipsis truncation helper in upright font.
std::string TruncateSingleLine(std::string_view text, Sexy::_Font* font, int maxWidth);
} // namespace RelayHexCardUi
