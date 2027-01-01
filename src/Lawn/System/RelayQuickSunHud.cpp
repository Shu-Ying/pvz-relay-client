#include "RelayQuickSunHud.h"

#include "BattleHud.h"
#include "Chat.h"
#include "PlantStatusView.h"
#include "../Board.h"
#include "../SeedPacket.h"
#include "../Widget/CoopHudLayout.h"
#include "../Widget/CoopHudView.h"
#include "../Widget/RelaySlateUi.h"
#include "../../GameConstants.h"
#include "../../LawnApp.h"
#include "../../PvzpLib/Reanimator.h"
#include "../../Resources.h"
#include "graphics/GLInterface.h"
#include "graphics/Graphics.h"
#include "misc/SexyMatrix.h"

#include <SDL3/SDL_timer.h>
#include <algorithm>
#include <cmath>
#include <optional>
#include <unordered_map>

using namespace Sexy;

namespace RelayQuickSunHud
{
namespace
{
struct OwnerState
{
	bool armed = false;
	bool fromSpectatorBank = false;
	int armedSpectatorTarget = 0;
	uint64_t armedAtMs = 0;
	Rect anchorSunRect{};
	std::string toastText;
	uint64_t toastUntilMs = 0;
};

std::unordered_map<const void*, OwnerState>& States()
{
	static std::unordered_map<const void*, OwnerState> states;
	return states;
}

uint64_t NowMs(uint64_t nowMs)
{
	return nowMs ? nowMs : SDL_GetTicks();
}

uint32_t PackColorARGB(int r, int g, int b, int a)
{
	return (static_cast<uint32_t>(std::clamp(a, 0, 255)) << 24) |
		(static_cast<uint32_t>(std::clamp(r, 0, 255)) << 16) |
		(static_cast<uint32_t>(std::clamp(g, 0, 255)) << 8) |
		static_cast<uint32_t>(std::clamp(b, 0, 255));
}
} // namespace

AvatarClickAction ResolveAvatarClickAction(bool isObserver, int selfSeat, int currentTargetSeat, int clickedSeat)
{
	if (clickedSeat <= 0)
		return AvatarClickAction::None;
	if (isObserver)
		return clickedSeat == currentTargetSeat ? AvatarClickAction::None : AvatarClickAction::WatchSeat;
	if (clickedSeat == selfSeat)
		return currentTargetSeat != 0 ? AvatarClickAction::ReturnHome : AvatarClickAction::None;
	if (clickedSeat == currentTargetSeat)
		return AvatarClickAction::ReturnHome;
	return AvatarClickAction::WatchSeat;
}

Rect BoardOwnTopSunRect(const Board& board)
{
	if (!board.mApp || !board.mSeedBank || !board.mSeedBank->mVisible ||
		board.HasConveyorBeltSeedBank() || board.mApp->IsSlotMachineLevel())
		return {};
	const int imgH = (IMAGE_SEEDBANK && IMAGE_SEEDBANK->GetHeight() > 0) ? IMAGE_SEEDBANK->GetHeight() : 87;
	if (board.IsCoopHost())
	{
		const auto layout = CoopHudView::GetLayout(*board.mApp, board.mSeedBank->mNumPackets);
		return Rect(layout.BankX(0), 0, CoopHudLayout::SunWidth, imgH);
	}
	const int bankH = board.mSeedBank->mHeight > 0 ? board.mSeedBank->mHeight : imgH;
	return Rect(board.GetSeedBankHudX(), board.mSeedBank->mY,
		Board::SpectatorGiftBankLayout::SunSlotWidth, bankH);
}

Rect CoopOwnTopSunRect(const LawnApp& app, const RelayCoop::DualHudState& hud)
{
	const auto layout = CoopHudView::GetLayout(app, static_cast<int>(hud.slots.size()), hud.superGloveOwned);
	const int bankH = (IMAGE_SEEDBANK && IMAGE_SEEDBANK->GetHeight() > 0) ? IMAGE_SEEDBANK->GetHeight() : 87;
	return Rect(layout.BankX(1), 0, CoopHudLayout::SunWidth, bankH);
}

AttachedSunLayout ComputeAttachedSunLayout(const Rect& viewport, const Rect& safe,
	const Rect& anchorSunRect, int mouseX, int mouseY, bool touchFloatingMode, uint32_t ticksMs)
{
	AttachedSunLayout out{};
	out.floating = touchFloatingMode;

	const int vpLeft = viewport.mX;
	const int vpTop = viewport.mY;
	const int vpRight = viewport.mX + viewport.mWidth;
	const int vpBottom = viewport.mY + viewport.mHeight;

	if (!touchFloatingMode)
	{
		out.radius = 22.0f;
		const int r = static_cast<int>(out.radius);
		const int minX = vpLeft + r;
		const int maxX = std::max(minX, vpRight - r);
		const int minY = vpTop + r;
		const int maxY = std::max(minY, vpBottom - r);
		const int cx = std::clamp(mouseX, minX, maxX);
		const int cy = std::clamp(mouseY, minY, maxY);
		out.centerX = static_cast<float>(cx);
		out.centerY = static_cast<float>(cy);
		out.sunBounds = Rect(cx - r, cy - r, r * 2, r * 2);
		const int badgeW = 40;
		const int badgeH = 16;
		const int bx = std::clamp(cx - badgeW / 2, vpLeft + 2, std::max(vpLeft + 2, vpRight - badgeW - 2));
		const int by = std::clamp(cy + 14, vpTop + 2, std::max(vpTop + 2, vpBottom - badgeH - 2));
		out.badgeBounds = Rect(bx, by, badgeW, badgeH);
		return out;
	}

	out.radius = 24.0f;
	const int r = static_cast<int>(out.radius);
	const int safeLeft = std::max(vpLeft, safe.mX);
	const int safeTop = std::max(vpTop, safe.mY);
	const int safeRight = std::min(vpRight, safe.mX + safe.mWidth);
	const int safeBottom = std::min(vpBottom, safe.mY + safe.mHeight);

	const int minX = safeLeft + r + 2;
	const int maxX = std::max(minX, safeRight - r - 2);
	const int minY = safeTop + r + 2;
	const int maxY = std::max(minY, safeBottom - r - 2);

	const int anchorCenterX = anchorSunRect.mWidth > 0
		? anchorSunRect.mX + anchorSunRect.mWidth / 2
		: (minX + maxX) / 2;
	const int cx = std::clamp(anchorCenterX, minX, maxX);
	const float bobY = std::sin(static_cast<float>(ticksMs) * 0.006f) * 3.0f;
	const bool isTopBank = anchorSunRect.mY < vpTop + 120;

	int baseY = 0;
	int badgeY = 0;
	if (isTopBank)
	{
		// Hover cleanly above the top sun slot without blocking core lawn tiles (y >= 80).
		baseY = std::clamp(anchorSunRect.mY + 28, minY, std::min(maxY, vpTop + 52));
		badgeY = std::clamp(anchorSunRect.mY + std::max(anchorSunRect.mHeight, 70) - 18,
			safeTop + 2, std::max(safeTop + 2, safeBottom - 18));
	}
	else
	{
		// Bottom spectator gift bank: float directly above the bottom sun slot.
		baseY = std::clamp(anchorSunRect.mY - 26, minY, maxY);
		badgeY = std::clamp(anchorSunRect.mY - 10,
			safeTop + 2, std::max(safeTop + 2, safeBottom - 18));
	}

	const float cy = std::clamp(static_cast<float>(baseY) + bobY,
		static_cast<float>(safeTop + r), static_cast<float>(std::max(safeTop + r, safeBottom - r)));
	out.centerX = static_cast<float>(cx);
	out.centerY = cy;
	out.sunBounds = Rect(cx - r, static_cast<int>(std::lround(cy)) - r, r * 2, r * 2);
	const int badgeW = 40;
	const int badgeH = 16;
	const int bx = std::clamp(cx - badgeW / 2, safeLeft + 2, std::max(safeLeft + 2, safeRight - badgeW - 2));
	out.badgeBounds = Rect(bx, badgeY, badgeW, badgeH);
	return out;
}

bool IsArmed(const void* owner)
{
	if (!owner)
		return false;
	const auto it = States().find(owner);
	return it != States().end() && it->second.armed;
}

void Clear(const void* owner)
{
	if (!owner)
		return;
	if (const auto it = States().find(owner); it != States().end())
	{
		it->second.armed = false;
		it->second.fromSpectatorBank = false;
		it->second.armedSpectatorTarget = 0;
		it->second.anchorSunRect = {};
	}
}

void ClearOwner(const void* owner)
{
	if (!owner)
		return;
	States().erase(owner);
}

void ClearAll()
{
	for (auto& [_, state] : States())
	{
		state.armed = false;
		state.fromSpectatorBank = false;
		state.armedSpectatorTarget = 0;
		state.anchorSunRect = {};
	}
}

void ShowToast(const void* owner, std::string text, uint64_t nowMs)
{
	if (!owner || text.empty())
		return;
	auto& st = States()[owner];
	st.toastText = std::move(text);
	st.toastUntilMs = NowMs(nowMs) + 1800;
}

std::string ActiveToast(const void* owner, uint64_t nowMs)
{
	if (!owner)
		return {};
	const auto it = States().find(owner);
	if (it == States().end() || it->second.toastText.empty())
		return {};
	if (NowMs(nowMs) >= it->second.toastUntilMs)
		return {};
	return it->second.toastText;
}

bool HasEligibleBoardTeammate(const RelayClient& relay)
{
	const auto& room = relay.GetRoom();
	if (room.observerSeat != 0 || room.self <= 0)
		return false;
	for (const auto& mate : relay.Teammates())
	{
		if (mate.online && mate.seat >= 1 && mate.seat <= room.capacity && mate.seat != room.self)
			return true;
	}
	return false;
}

bool HasEligibleCoopTeammate(const RelayClient& relay)
{
	const auto& room = relay.GetRoom();
	if (room.observerSeat != 0 || room.self <= 0)
		return false;
	for (const auto& member : room.members)
	{
		if (member.online && member.seat >= 1 && member.seat <= room.capacity && member.seat != room.self)
			return true;
	}
	return false;
}

bool IsValidBoardTarget(const Board& board, const RelayClient& relay, int seat)
{
	const auto& room = relay.GetRoom();
	if (room.observerSeat != 0 || room.self <= 0 || seat < 1 || seat > room.capacity || seat == room.self)
		return false;
	return relay.CanGiftSun(board, seat, 0);
}

bool IsValidCoopTarget(const RelayClient& relay, const RelayCoop::DualHudState* hud, int seat)
{
	const auto& room = relay.GetRoom();
	if (room.observerSeat != 0 || room.self <= 0 || room.coopRole != RelayCoop::Role::P2 || !hud)
		return false;
	if (seat < 1 || seat > room.capacity || seat == room.self)
		return false;
	if (hud->giftWaitSeconds && *hud->giftWaitSeconds != 0)
		return false;
	if (hud->p2Sun < RelayClient::SunGiftCost)
		return false;
	const auto member = std::ranges::find(room.members, seat, &RelayClient::RoomMember::seat);
	return member != room.members.end() && member->online;
}

ArmResult CanArmBoard(const Board& board, const RelayClient& relay, uint8_t* outWaitSeconds)
{
	if (outWaitSeconds)
		*outWaitSeconds = 0;
	const auto& room = relay.GetRoom();
	if (!board.mApp || !relay.IsRoom() || room.observerSeat != 0 || room.self <= 0 ||
		board.mApp->mGameScene != GameScenes::SCENE_PLAYING ||
		board.mPaused || board.mApp->IsLeavingRelayRoom() || board.mApp->HasVisibleDialog() ||
		relay.BlocksBattle() ||
		(room.phase != 'P' && !relay.IsInScorePrep()) ||
		room.finish != RelayClient::FinishKind::None ||
		!HasEligibleBoardTeammate(relay))
		return ArmResult::Disabled;

	if (board.SunBalance(0) - relay.ReservedSun(0) < RelayClient::SunGiftCost)
		return ArmResult::InsufficientSun;

	if (const uint8_t wait = relay.SunGiftWaitSeconds(); wait != 0)
	{
		if (outWaitSeconds)
			*outWaitSeconds = wait;
		return ArmResult::CoolingDown;
	}
	return ArmResult::Armed;
}

ArmResult TryArmBoard(Board& board, RelayClient& relay, const Rect& sunRect, bool fromSpectatorBank)
{
	uint8_t wait = 0;
	const ArmResult res = CanArmBoard(board, relay, &wait);
	if (res == ArmResult::Disabled)
	{
		Clear(&board);
		return res;
	}
	if (res == ArmResult::InsufficientSun)
	{
		Clear(&board);
		board.mOutOfMoneyCounter = 70;
		board.mApp->PlaySample(SOUND_BUZZER);
		ShowToast(&board, board.mApp->GetString("RELAY_ROOM_COOP_ERR_SUN", "Not enough sun."));
		return res;
	}
	if (res == ArmResult::CoolingDown)
	{
		Clear(&board);
		board.mApp->PlaySample(SOUND_BUZZER);
		ShowToast(&board, RelayClient::SunGiftLabel(*board.mApp, wait,
			board.mApp->GetString("RELAY_GIFT_PENDING", "Sending...")));
		return res;
	}
	auto& st = States()[&board];
	st.armed = true;
	st.fromSpectatorBank = fromSpectatorBank;
	st.armedSpectatorTarget = relay.SpectatorTarget();
	st.armedAtMs = SDL_GetTicks();
	st.anchorSunRect = sunRect;
	board.mApp->PlaySample(SOUND_SEEDLIFT);
	return ArmResult::Armed;
}

ArmResult CanArmCoop(const LawnApp& app, const RelayClient& relay, const RelayCoop::DualHudState* hud,
	bool hasFreshBattleIfLocal, uint8_t* outWaitSeconds)
{
	if (outWaitSeconds)
		*outWaitSeconds = 0;
	const auto& room = relay.GetRoom();
	if (!relay.IsRoom() || room.observerSeat != 0 || room.self <= 0 || room.coopRole != RelayCoop::Role::P2 ||
		app.IsLeavingRelayRoom() || app.HasVisibleDialog() || !hud ||
		relay.CoopPhase() != RelayCoop::Phase::Playing ||
		(room.phase != 'P' && !relay.IsInScorePrep()) ||
		room.finish != RelayClient::FinishKind::None ||
		relay.CoopPause().paused ||
		(!relay.SpectatorTarget() && !hasFreshBattleIfLocal) ||
		!HasEligibleCoopTeammate(relay))
		return ArmResult::Disabled;

	if (hud->p2Sun < RelayClient::SunGiftCost)
		return ArmResult::InsufficientSun;

	if (hud->giftWaitSeconds && *hud->giftWaitSeconds != 0)
	{
		if (outWaitSeconds)
			*outWaitSeconds = *hud->giftWaitSeconds;
		return ArmResult::CoolingDown;
	}
	return ArmResult::Armed;
}

ArmResult TryArmCoop(const void* owner, LawnApp& app, RelayClient& relay, const RelayCoop::DualHudState* hud,
	const Rect& sunRect, bool fromSpectatorBank, bool hasFreshBattleIfLocal,
	int& outOfMoneyCounter, std::string* outNotice)
{
	uint8_t wait = 0;
	const ArmResult res = CanArmCoop(app, relay, hud, hasFreshBattleIfLocal, &wait);
	if (res == ArmResult::Disabled)
	{
		Clear(owner);
		return res;
	}
	if (res == ArmResult::InsufficientSun)
	{
		Clear(owner);
		outOfMoneyCounter = 70;
		app.PlaySample(SOUND_BUZZER);
		const std::string msg = app.GetString("RELAY_ROOM_COOP_ERR_SUN", "Not enough sun.");
		ShowToast(owner, msg);
		if (outNotice)
			*outNotice = msg;
		return res;
	}
	if (res == ArmResult::CoolingDown)
	{
		Clear(owner);
		app.PlaySample(SOUND_BUZZER);
		const std::string msg = RelayClient::SunGiftLabel(app, wait,
			app.GetString("RELAY_GIFT_PENDING", "Sending..."));
		ShowToast(owner, msg);
		if (outNotice)
			*outNotice = msg;
		return res;
	}
	auto& st = States()[owner];
	st.armed = true;
	st.fromSpectatorBank = fromSpectatorBank;
	st.armedSpectatorTarget = relay.SpectatorTarget();
	st.armedAtMs = SDL_GetTicks();
	st.anchorSunRect = sunRect;
	app.PlaySample(SOUND_SEEDLIFT);
	return ArmResult::Armed;
}

void ValidateBoard(const Board& board)
{
	const auto it = States().find(&board);
	if (it == States().end() || !it->second.armed)
		return;
	const auto* relay = board.mApp ? board.mApp->mRelay.get() : nullptr;
	if (!relay || Chat::IsOpen() || Chat::Captured() ||
		board.mRelayAugmentPage >= 0 ||
		PlantStatusView::IsBoardDetailPanelOpen(const_cast<Board&>(board)) ||
		relay->SpectatorTarget() != it->second.armedSpectatorTarget ||
		CanArmBoard(board, *relay) != ArmResult::Armed)
	{
		Clear(&board);
	}
}

void ValidateCoop(const void* owner, const LawnApp& app, bool menuOpen, int augmentPage,
	bool hasFreshBattleIfLocal, bool detailPanelOpen)
{
	const auto it = States().find(owner);
	if (it == States().end() || !it->second.armed)
		return;
	const auto* relay = app.mRelay.get();
	if (!relay || menuOpen || augmentPage >= 0 || detailPanelOpen ||
		Chat::IsOpen() || Chat::Captured() ||
		relay->GetRoom().observerSeat != 0 ||
		relay->SpectatorTarget() != it->second.armedSpectatorTarget)
	{
		Clear(owner);
		return;
	}
	const auto& hud = relay->CoopHud();
	if (CanArmCoop(app, *relay, hud ? &*hud : nullptr, hasFreshBattleIfLocal) != ArmResult::Armed)
		Clear(owner);
}

void DrawNativeSunIcon(Graphics* g, float cx, float cy, float scale, uint32_t ticksMs)
{
	if (!g || scale <= 0.0f)
		return;
	if (!gReanimatorDefArray || static_cast<unsigned int>(REANIM_SUN) >= gReanimatorDefCount ||
		gReanimatorDefArray[static_cast<unsigned int>(REANIM_SUN)].mTracks.count <= 0)
		return;
	Reanimation sun;
	sun.ReanimationInitializeType(cx, cy, REANIM_SUN);
	sun.OverrideScale(scale, scale);
	sun.mAnimTime = static_cast<float>(ticksMs % 2000u) / 2000.0f;
	sun.Draw(g);
}

void DrawWarmGoldGlow(Graphics* g, float cx, float cy, float radius, int centerAlpha)
{
	if (!g || !IMAGE_WHITEPIXEL || radius <= 1.0f || centerAlpha <= 0)
		return;
	constexpr int kSegments = 24;
	constexpr float kTau = 6.2831853f;
	TriVertex tris[kSegments][3];
	const uint32_t innerCol = PackColorARGB(kWarmGold.mRed, kWarmGold.mGreen, kWarmGold.mBlue, centerAlpha);
	const uint32_t outerCol = PackColorARGB(kWarmGold.mRed, kWarmGold.mGreen, kWarmGold.mBlue, 0);
	for (int i = 0; i < kSegments; ++i)
	{
		const float a0 = kTau * static_cast<float>(i) / static_cast<float>(kSegments);
		const float a1 = kTau * static_cast<float>(i + 1) / static_cast<float>(kSegments);
		tris[i][0] = {cx, cy, 0.5f, 0.5f, innerCol};
		tris[i][1] = {cx + std::cos(a0) * radius, cy + std::sin(a0) * radius, 0.5f, 0.5f, outerCol};
		tris[i][2] = {cx + std::cos(a1) * radius, cy + std::sin(a1) * radius, 0.5f, 0.5f, outerCol};
	}
	Graphics glow(*g);
	glow.SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
	glow.DrawTrianglesTex(IMAGE_WHITEPIXEL, tris, kSegments);
}

void DrawAvatarQuickSunHighlight(Graphics* g, const Rect& rect, bool eligible, float scale, uint32_t ticksMs)
{
	if (!g || rect.mWidth <= 4 || rect.mHeight <= 4)
		return;
	if (!eligible)
	{
		g->SetColor(Color(0, 0, 0, 96));
		g->FillRect(rect);
		return;
	}

	const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(ticksMs) * 0.008f);
	const int borderAlpha = static_cast<int>(std::lround(215.0f + 40.0f * pulse));
	const Color borderCol(kWarmGold.mRed, kWarmGold.mGreen, kWarmGold.mBlue, borderAlpha);
	g->SetColor(borderCol);
	g->DrawRect(rect.mX, rect.mY, rect.mWidth - 1, rect.mHeight - 1);
	if (rect.mWidth > 6 && rect.mHeight > 6)
		g->DrawRect(rect.mX + 1, rect.mY + 1, rect.mWidth - 3, rect.mHeight - 3);

	const int badgeR = std::clamp(static_cast<int>(std::lround(7.0f * std::max(scale, 0.85f))), 6, 11);
	const float sunCx = static_cast<float>(rect.mX + badgeR + 2);
	const float sunCy = static_cast<float>(rect.mY + badgeR + 2);
	BattleHud::DrawBeveledRect(g, rect.mX + 2, rect.mY + 2, badgeR * 2, badgeR * 2, 2, Color(34, 24, 14, 215));
	BattleHud::DrawBeveledOutline(g, rect.mX + 2, rect.mY + 2, badgeR * 2, badgeR * 2, 2, kWarmGold);
	DrawWarmGoldGlow(g, sunCx, sunCy, static_cast<float>(badgeR) + 3.0f, 110);
	DrawNativeSunIcon(g, sunCx, sunCy, std::clamp(0.18f * std::max(scale, 0.85f), 0.14f, 0.28f), ticksMs);
}

void DrawOverlay(const void* owner, LawnApp& app, Graphics* g, const Rect& currentSunRect,
	int mouseX, int mouseY, bool touchFloatingMode, uint64_t ticksMs)
{
	if (!owner || !g)
		return;
	const auto it = States().find(owner);
	if (it == States().end())
		return;
	auto& st = it->second;
	const uint32_t animTicks = static_cast<uint32_t>(ticksMs);

	auto* display = app.mGLInterface.get();
	const Rect viewport = display ? display->GetLogicalViewport() : Rect(0, 0, BOARD_WIDTH, BOARD_HEIGHT);
	const Rect safe = display ? display->GetSafeLogicalArea() : viewport;

	Graphics overlay(*g);
	std::optional<GLInterface::ScopedScreenClip> clip;
	if (display && display->HasPanoramicViewport() && g->mDestImage == display->GetScreenImage())
	{
		clip.emplace(*display, nullptr);
		overlay.mClipRect = viewport;
	}

	if (st.armed)
	{
		const Rect anchor = currentSunRect.mWidth > 0 && currentSunRect.mHeight > 0
			? currentSunRect : st.anchorSunRect;
		if (anchor.mWidth > 2 && anchor.mHeight > 2)
		{
			st.anchorSunRect = anchor;
			BattleHud::DrawBeveledRect(&overlay, anchor.mX + 1, anchor.mY + 1, anchor.mWidth - 2, anchor.mHeight - 2,
				2, Color(kWarmGold.mRed, kWarmGold.mGreen, kWarmGold.mBlue, 36));
			BattleHud::DrawBeveledOutline(&overlay, anchor.mX, anchor.mY, anchor.mWidth, anchor.mHeight, 2, kWarmGold);
			if (anchor.mWidth > 4 && anchor.mHeight > 4)
				BattleHud::DrawBeveledOutline(&overlay, anchor.mX + 1, anchor.mY + 1, anchor.mWidth - 2, anchor.mHeight - 2,
					2, kWarmGold);
		}

		const auto layout = ComputeAttachedSunLayout(viewport, safe, anchor, mouseX, mouseY, touchFloatingMode, animTicks);
		const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(animTicks) * 0.007f);
		DrawWarmGoldGlow(&overlay, layout.centerX, layout.centerY, layout.radius + 10.0f + 3.0f * pulse,
			static_cast<int>(std::lround(145.0f + 45.0f * pulse)));
		DrawNativeSunIcon(&overlay, layout.centerX, layout.centerY, touchFloatingMode ? 0.58f : 0.50f, animTicks);

		BattleHud::DrawBeveledRect(&overlay, layout.badgeBounds.mX, layout.badgeBounds.mY,
			layout.badgeBounds.mWidth, layout.badgeBounds.mHeight, 2, Color(30, 20, 12, 224));
		BattleHud::DrawBeveledOutline(&overlay, layout.badgeBounds.mX, layout.badgeBounds.mY,
			layout.badgeBounds.mWidth, layout.badgeBounds.mHeight, 2, kWarmGold);
		if (_Font* badgeFont = RelaySlateUi::HudFont(11))
		{
			RelaySlateUi::DrawTextClipped(&overlay, "-100", badgeFont, kWarmGold,
				{layout.badgeBounds.mX, layout.badgeBounds.mY, layout.badgeBounds.mWidth, layout.badgeBounds.mHeight},
				DS_ALIGN_CENTER, true);
		}
	}

	if (!st.toastText.empty() && ticksMs < st.toastUntilMs)
	{
		const bool spectating = app.mRelay && app.mRelay->SpectatorTarget() != 0;
		const int toastY = spectating ? 124 : 92;
		_Font* toastFont = RelaySlateUi::HudFont(12);
		const int textW = toastFont ? toastFont->StringWidth(st.toastText) : static_cast<int>(st.toastText.size()) * 8;
		const int boxW = std::clamp(textW + 28, 128, 320);
		constexpr int boxH = 26;
		const int boxX = BOARD_WIDTH / 2 - boxW / 2;
		BattleHud::DrawBeveledRect(&overlay, boxX, toastY, boxW, boxH, 2, Color(28, 20, 14, 224));
		BattleHud::DrawBeveledOutline(&overlay, boxX, toastY, boxW, boxH, 2, kWarmGold);
		if (toastFont)
		{
			RelaySlateUi::DrawTextClipped(&overlay, st.toastText, toastFont, kWarmGold,
				{boxX + 6, toastY, boxW - 12, boxH}, DS_ALIGN_CENTER, true);
		}
	}
}
} // namespace RelayQuickSunHud
