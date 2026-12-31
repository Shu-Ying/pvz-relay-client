#include "LawnWeatherHud.h"

#include "BattleHud.h"
#include "Chat.h"
#include "PlantStatusView.h"
#include "RelayClient.h"
#include "RelayKickVoteUi.h"
#include "RelaySyncV2.h"
#include "../Board.h"
#include "../CursorObject.h"
#include "../SeedPacket.h"
#include "../Widget/CoopHudView.h"
#include "../Widget/CoopStageWidget.h"
#include "../Widget/GameButton.h"
#include "../Widget/RelaySlateUi.h"
#include "../../LawnApp.h"
#include "../../Resources.h"
#include "graphics/GLInterface.h"
#include "graphics/Graphics.h"
#include "graphics/Image.h"
#include "widget/WidgetManager.h"

#include <algorithm>
#include <array>
#include <string>
#include <unordered_map>
#include <vector>

using namespace Sexy;

namespace LawnWeatherHud
{
namespace
{
struct SessionState
{
	bool visible = false;
	bool interactive = false;
	bool hovered = false;
	bool pinned = false;
	bool suppressHoverUntilLeave = false;
	bool compactIconOnly = false;
	WeatherOverlaySystem::Kind kind = WeatherOverlaySystem::Kind::Clear;
	bool frozenPool = false;
	Rect viewport{0, 0, BOARD_WIDTH, BOARD_HEIGHT};
	Rect safe{0, 0, BOARD_WIDTH, BOARD_HEIGHT};
	Rect badgeRect{};
	Rect tooltipRect{};

	int lastSpectatorTarget = 0;
	char lastRoomPhase = 0;
	bool lastScorePrep = false;
	uint64_t lastMatchId = 0;
	bool hasContext = false;

	void ClearInteractionOnly()
	{
		hovered = false;
		pinned = false;
		suppressHoverUntilLeave = false;
		tooltipRect = {};
	}

	void ResetVisibility()
	{
		visible = false;
		interactive = false;
		badgeRect = {};
		ClearInteractionOnly();
	}

	void SyncContext(int spectatorTarget, char roomPhase, bool scorePrep, uint64_t matchId)
	{
		if (hasContext &&
			(lastSpectatorTarget != spectatorTarget ||
			 lastRoomPhase != roomPhase ||
			 lastScorePrep != scorePrep ||
			 lastMatchId != matchId))
		{
			ClearInteractionOnly();
		}
		lastSpectatorTarget = spectatorTarget;
		lastRoomPhase = roomPhase;
		lastScorePrep = scorePrep;
		lastMatchId = matchId;
		hasContext = true;
	}
};

std::unordered_map<const void*, SessionState>& Sessions()
{
	static std::unordered_map<const void*, SessionState> sSessions;
	return sSessions;
}

SessionState* FindSession(const void* owner)
{
	if (!owner)
		return nullptr;
	auto& map = Sessions();
	auto it = map.find(owner);
	return it != map.end() ? &it->second : nullptr;
}

SessionState& GetSession(const void* owner)
{
	return Sessions()[owner];
}

void QueryViewportAndSafe(const LawnApp& app, Rect& outViewport, Rect& outSafe)
{
	if (const auto* display = app.mGLInterface.get(); display && display->HasPanoramicViewport())
	{
		outViewport = display->GetLogicalViewport();
		outSafe = display->GetSafeLogicalArea();
	}
	else
	{
		outViewport = Rect(0, 0, BOARD_WIDTH, BOARD_HEIGHT);
		outSafe = outViewport;
	}
}

Rect ComputeChatEntryRect(const Rect& viewport, const Rect& safe)
{
	constexpr int kChatButtonSize = 48;
	constexpr int kChatLeftMargin = 10;
	constexpr int kChatBottomMargin = 10;
	constexpr int kMaxLeftSafeInset = 48;
	const int safeLeft = std::clamp(safe.mX - viewport.mX, 0, kMaxLeftSafeInset);
	return Rect(viewport.mX + safeLeft + kChatLeftMargin,
		viewport.mY + viewport.mHeight - kChatButtonSize - kChatBottomMargin,
		kChatButtonSize, kChatButtonSize);
}

int MeasurePreferredBadgeWidth(LawnApp& app, WeatherOverlaySystem::Kind kind)
{
	const std::string name = WeatherOverlaySystem::Name(app, kind);
	_Font* font = RelaySlateUi::HudFont(13);
	const int textW = font ? font->StringWidth(name) : static_cast<int>(name.size()) * 7;
	// 6px left pad + 22px icon + 5px gap + textW + 8px right pad
	return std::clamp(6 + 22 + 5 + textW + 8, kMinPillWidth, kMaxPillWidth);
}

int ComputeAugmentRowY(const LawnApp& app, const Board* board)
{
	const int belowTools = (IMAGE_SHOVELBANK ? IMAGE_SHOVELBANK->GetHeight() : 72) + 4;
	const int belowMenu = board && board->mMenuButton
		? board->GetTopHudMenuY(board->mMenuButton->mWidth) + board->mMenuButton->mHeight + 6
		: 42;
	return std::max(belowTools, belowMenu);
}

Rect ComputeAugmentButtonRect(LawnApp& app, const Board* board)
{
	const std::string label = app.GetString("RELAY_AUGMENT_LIST", "Augments");
	const int w = GetStoneButtonWidth(104, label);
	const int h = IMAGE_BUTTON_LEFT ? IMAGE_BUTTON_LEFT->GetHeight() : 46;
	return Rect(CoopHudView::GetLayout(app).RightAnchor(BOARD_WIDTH - 2) - w,
		ComputeAugmentRowY(app, board), w, h);
}

Rect ComputeAugmentTestButtonRect(LawnApp& app, const Board* board)
{
	const auto layout = CoopHudView::GetLayout(app);
	const int w = GetStoneButtonWidth(104, app.GetString("HEX_TEST_TOUCH", "Test"));
	const Rect aug = ComputeAugmentButtonRect(app, board);
	if (layout.IsWide())
		return Rect(layout.RightAnchor(BOARD_WIDTH - 2) - w, aug.mY + aug.mHeight + 6, w, aug.mHeight);
	return Rect(aug.mX - w - 6, aug.mY, w, aug.mHeight);
}

void AddSpectatorTopBankObstacles(LayoutInput& in, LawnApp& app, const RelayClient& relay, const Board* fallbackBoard)
{
	const int bankH = IMAGE_SEEDBANK ? IMAGE_SEEDBANK->GetHeight() : 87;
	if (relay.IsSpectatingCoopDualHud())
	{
		if (const auto& hud = relay.CoopHud())
		{
			const auto layout = CoopHudView::GetLayout(app, static_cast<int>(hud->slots.size()), hud->superGloveOwned);
			in.AddObstacle(Rect(layout.coopX, 0, layout.End() - layout.coopX, bankH));
			return;
		}
	}
	const auto info = relay.SyncV2SpectatorTopHudInfo();
	if (info.valid && info.slotCount > 0)
	{
		const auto layout = CoopHudView::GetLayout(app, info.slotCount);
		const int bankX = SEED_BANK_OFFSET_X_END + layout.SoloShift();
		const int bankBaseW = IMAGE_SEEDBANK ? IMAGE_SEEDBANK->GetWidth() : 446;
		in.AddObstacle(Rect(bankX, 0, bankBaseW + Board::SoloBankExtraWidth(info.slotCount), bankH));
		if (info.tools & RelaySyncV2::HudShovel)
		{
			const Rect shovel = Board::SoloShovelRect(app, info.slotCount);
			in.AddObstacle(shovel);
			if (info.tools & RelaySyncV2::HudGlove)
				in.AddObstacle(Board::SoloGloveRect(shovel));
		}
		return;
	}
	if (fallbackBoard && fallbackBoard->mSeedBank && fallbackBoard->mSeedBank->mVisible)
	{
		in.AddObstacle(Rect(fallbackBoard->GetSeedBankHudX(), fallbackBoard->mSeedBank->mY,
			fallbackBoard->mSeedBank->mWidth, fallbackBoard->mSeedBank->mHeight));
		if (fallbackBoard->mShowShovel)
		{
			in.AddObstacle(fallbackBoard->GetShovelButtonRect());
			if (fallbackBoard->HasSuperGlove())
				in.AddObstacle(fallbackBoard->GetSuperGloveButtonRect());
		}
	}
}

void DrawFallbackWeatherIcon(Graphics* g, const Rect& dst, WeatherOverlaySystem::Kind kind)
{
	const int cx = dst.mX + dst.mWidth / 2;
	const int cy = dst.mY + dst.mHeight / 2;
	switch (kind)
	{
	case WeatherOverlaySystem::Kind::Clear:
		BattleHud::DrawBeveledRect(g, cx - 6, cy - 6, 12, 12, 2, Color(255, 214, 86, 245));
		BattleHud::DrawBeveledRect(g, cx - 3, cy - 3, 6, 6, 1, Color(255, 244, 178, 255));
		break;
	case WeatherOverlaySystem::Kind::Rain:
		BattleHud::DrawBeveledRect(g, cx - 7, cy - 6, 14, 7, 2, Color(136, 172, 206, 240));
		g->SetColor(Color(112, 204, 255, 255));
		g->FillRect(cx - 5, cy + 3, 2, 5);
		g->FillRect(cx - 1, cy + 4, 2, 5);
		g->FillRect(cx + 3, cy + 3, 2, 5);
		break;
	case WeatherOverlaySystem::Kind::AcidRain:
		BattleHud::DrawBeveledRect(g, cx - 7, cy - 6, 14, 7, 2, Color(148, 178, 76, 240));
		g->SetColor(Color(172, 255, 86, 255));
		g->FillRect(cx - 5, cy + 3, 2, 5);
		g->FillRect(cx - 1, cy + 4, 2, 5);
		g->FillRect(cx + 3, cy + 3, 2, 5);
		break;
	case WeatherOverlaySystem::Kind::LightSnow:
		BattleHud::DrawBeveledRect(g, cx - 6, cy - 6, 12, 12, 2, Color(184, 232, 255, 230));
		g->SetColor(Color(240, 250, 255, 255));
		g->FillRect(cx - 4, cy - 1, 8, 2);
		g->FillRect(cx - 1, cy - 4, 2, 8);
		break;
	case WeatherOverlaySystem::Kind::HeavySnow:
		BattleHud::DrawBeveledRect(g, cx - 7, cy - 7, 14, 14, 2, Color(132, 212, 255, 245));
		g->SetColor(Color::White);
		g->FillRect(cx - 5, cy - 1, 10, 2);
		g->FillRect(cx - 1, cy - 5, 2, 10);
		g->FillRect(cx - 4, cy - 4, 2, 2);
		g->FillRect(cx + 2, cy - 4, 2, 2);
		g->FillRect(cx - 4, cy + 2, 2, 2);
		g->FillRect(cx + 2, cy + 2, 2, 2);
		break;
	case WeatherOverlaySystem::Kind::Fog:
		g->SetColor(Color(200, 212, 224, 235));
		g->FillRect(cx - 7, cy - 5, 14, 2);
		g->FillRect(cx - 5, cy - 1, 12, 2);
		g->FillRect(cx - 7, cy + 3, 13, 2);
		break;
	}
}

void DrawWeatherIcon(Graphics* g, LawnApp& app, const Rect& dst, WeatherOverlaySystem::Kind kind)
{
	if (Image* icons = WeatherOverlaySystem::TryIcons(app))
	{
		const int idx = static_cast<int>(kind);
		const Rect src((idx % 3) * 128 + 2, (idx / 3) * 128 + 2, 124, 124);
		Graphics ig(*g);
		ig.SetLinearBlend(true);
		ig.SetFastStretch(false);
		ig.DrawImage(icons, dst, src);
	}
	else
	{
		DrawFallbackWeatherIcon(g, dst, kind);
	}
}

void DrawCompactBadge(Graphics* g, LawnApp& app, const SessionState& s)
{
	if (!g || !s.visible || s.badgeRect.mWidth <= 0 || s.badgeRect.mHeight <= 0)
		return;
	const bool active = s.interactive && (s.hovered || s.pinned);
	const Color fillCol = active ? Color(34, 44, 64, 238) : Color(24, 31, 44, 214);
	const Color borderCol = active ? Color(245, 215, 110, 255) : Color(92, 110, 142, 225);
	const RelaySlateUi::Box box{s.badgeRect.mX, s.badgeRect.mY, s.badgeRect.mWidth, s.badgeRect.mHeight};
	RelaySlateUi::DrawClosedBeveledBox(g, box, 2, fillCol, borderCol, active ? 2 : 1, false);

	// Subtle top inner sheen
	if (s.badgeRect.mWidth > 6)
	{
		g->SetColor(active ? Color(255, 236, 168, 52) : Color(160, 184, 220, 32));
		g->FillRect(s.badgeRect.mX + 2, s.badgeRect.mY + 1, s.badgeRect.mWidth - 4, 1);
	}

	constexpr int kIconSize = 22;
	if (s.compactIconOnly)
	{
		const Rect iconRect(
			s.badgeRect.mX + (s.badgeRect.mWidth - kIconSize) / 2,
			s.badgeRect.mY + (s.badgeRect.mHeight - kIconSize) / 2,
			kIconSize, kIconSize);
		DrawWeatherIcon(g, app, iconRect, s.kind);
		return;
	}

	const int padLeft = s.badgeRect.mWidth < 72 ? 4 : 6;
	const int gap = s.badgeRect.mWidth < 72 ? 3 : 5;
	const Rect iconRect(
		s.badgeRect.mX + padLeft,
		s.badgeRect.mY + (s.badgeRect.mHeight - kIconSize) / 2,
		kIconSize, kIconSize);
	DrawWeatherIcon(g, app, iconRect, s.kind);

	const int textX = iconRect.mX + iconRect.mWidth + gap;
	const int textW = std::max(1, s.badgeRect.mX + s.badgeRect.mWidth - textX - 5);
	const std::string label = WeatherOverlaySystem::Name(app, s.kind);
	_Font* font = RelaySlateUi::HudFont(s.badgeRect.mWidth < 74 ? 11 : 13);
	const Color textCol = active ? Color(245, 215, 110, 255) : Color(230, 236, 245, 255);
	RelaySlateUi::DrawTextClipped(g, label, font, textCol,
		{textX, s.badgeRect.mY, textW, s.badgeRect.mHeight}, DS_ALIGN_LEFT, true);
}

void DrawRuleTooltipImpl(Graphics* g, LawnApp& app, SessionState& s)
{
	if (!g || !s.visible || !s.interactive || (!s.hovered && !s.pinned))
	{
		s.tooltipRect = {};
		return;
	}
	const auto rules = WeatherOverlaySystem::BuildRuleLines(app, s.kind, s.frozenPool);
	_Font* titleFont = RelaySlateUi::HudFont(14);
	_Font* bodyFont = RelaySlateUi::HudFont(13);

	const int visLeft = std::max(s.viewport.mX, s.safe.mX) + 6;
	const int visRight = std::min(s.viewport.mX + s.viewport.mWidth, s.safe.mX + s.safe.mWidth) - 6;
	const int maxCardW = std::clamp(visRight - visLeft, 180, 340);
	constexpr int kPadX = 12;
	constexpr int kPadY = 10;
	constexpr int kHeaderIcon = 24;
	constexpr int kHeaderH = 26;
	constexpr int kDividerGap = 7;
	constexpr int kLineH = 19;

	const int maxBodyW = std::max(120, maxCardW - kPadX * 2);
	std::vector<std::string> bodyLines;
	auto appendWrapped = [&](const std::string& text) {
		if (text.empty())
			return;
		if (!bodyFont)
		{
			bodyLines.push_back(text);
			return;
		}
		const auto wrapped = RelaySlateUi::WrapUtf8Lines(text, bodyFont, maxBodyW, 3);
		for (const auto& line : wrapped)
			bodyLines.push_back(line);
	};
	appendWrapped(rules.primary);
	appendWrapped(rules.extra);

	const int titleTextW = titleFont ? titleFont->StringWidth(rules.title) : static_cast<int>(rules.title.size()) * 8;
	int contentW = kHeaderIcon + 8 + titleTextW;
	for (const auto& line : bodyLines)
	{
		const int lw = bodyFont ? bodyFont->StringWidth(line) : static_cast<int>(line.size()) * 7;
		contentW = std::max(contentW, lw);
	}
	const int cardW = std::clamp(contentW + kPadX * 2, 180, maxCardW);
	const int cardH = kPadY + kHeaderH + kDividerGap + static_cast<int>(bodyLines.size()) * kLineH + kPadY;

	s.tooltipRect = ComputeTooltipRect(s.badgeRect, s.viewport, s.safe, cardW, cardH);
	const Rect& r = s.tooltipRect;
	const RelaySlateUi::Box box{r.mX, r.mY, r.mWidth, r.mHeight};

	// Deep blue-gray slate panel with warm gold border (Layer 4)
	RelaySlateUi::DrawClosedBeveledBox(g, box, 2, Color(22, 29, 42, 244), Color(245, 215, 110, 235), 1, true);

	const Rect iconRect(r.mX + kPadX, r.mY + kPadY + (kHeaderH - kHeaderIcon) / 2, kHeaderIcon, kHeaderIcon);
	DrawWeatherIcon(g, app, iconRect, s.kind);

	const int titleX = iconRect.mX + iconRect.mWidth + 8;
	const int titleW = std::max(1, r.mX + r.mWidth - titleX - kPadX);
	RelaySlateUi::DrawTextClipped(g, rules.title, titleFont, Color(245, 215, 110, 255),
		{titleX, r.mY + kPadY, titleW, kHeaderH}, DS_ALIGN_LEFT, true);

	const int divY = r.mY + kPadY + kHeaderH + 3;
	g->SetColor(Color(82, 98, 128, 190));
	g->FillRect(r.mX + kPadX, divY, std::max(1, r.mWidth - kPadX * 2), 1);

	int lineY = divY + 4;
	for (const auto& line : bodyLines)
	{
		RelaySlateUi::DrawTextClipped(g, line, bodyFont, Color(230, 236, 245, 255),
			{r.mX + kPadX, lineY, std::max(1, r.mWidth - kPadX * 2), kLineH}, DS_ALIGN_LEFT, true);
		lineY += kLineH;
	}
}

bool BoardHasActiveKickVote(const Board& board)
{
	if (!board.mApp || !board.mApp->mRelay)
		return false;
	const auto& room = board.mApp->mRelay->GetRoom();
	const auto& vote = board.mApp->mRelay->GetKickVote();
	return RelayKickVoteUi::ResolveBoardPlacement(
		board.mApp->IsRelayRoomMatch(), board.mApp->IsLeavingRelayRoom(),
		board.mApp->mSeedChooserScreen != nullptr, board.mApp->mGameScene, room, vote).has_value();
}

} // namespace

bool IsBoardEligible(const Board& board)
{
	if (!board.mApp)
		return false;
	LawnApp& app = *board.mApp;
	if (app.mGameScene != GameScenes::SCENE_PLAYING || app.mSeedChooserScreen != nullptr ||
		app.IsLeavingRelayRoom() || board.mTestEnemyHexVoteOpen)
		return false;
	if (app.GetDialog(Dialogs::DIALOG_STORE) || app.GetDialog(Dialogs::DIALOG_ALMANAC))
		return false;
	if (const auto* room = board.ActiveRelayRoom(); room && room->finish != RelayClient::FinishKind::None)
		return false;
	if (app.mRelay && app.mRelay->SpectatorTarget() != 0)
	{
		WeatherOverlaySystem::Kind k = WeatherOverlaySystem::Kind::Clear;
		bool frozen = false;
		return app.mRelay->ResolveSpectatorWeather(k, frozen);
	}
	return WeatherOverlaySystem::Enabled(board);
}

void UpdateAndDrawBoardBadge(Board& board, Graphics* g)
{
	auto& s = GetSession(&board);
	if (!board.mApp)
	{
		s.ResetVisibility();
		return;
	}
	LawnApp& app = *board.mApp;
	const int specTarget = app.mRelay ? app.mRelay->SpectatorTarget() : 0;
	const auto* activeRoom = board.ActiveRelayRoom();
	const char roomPhase = activeRoom ? activeRoom->phase : 0;
	const uint64_t matchId = activeRoom ? activeRoom->match : 0;
	s.SyncContext(specTarget, roomPhase, board.IsRelayScorePrep(), matchId);

	if (!IsBoardEligible(board))
	{
		s.ResetVisibility();
		return;
	}

	WeatherOverlaySystem::Kind kind = WeatherOverlaySystem::Kind::Clear;
	bool frozenPool = false;
	if (specTarget != 0 && app.mRelay)
	{
		if (!app.mRelay->ResolveSpectatorWeather(kind, frozenPool))
		{
			s.ResetVisibility();
			return;
		}
	}
	else
	{
		kind = WeatherOverlaySystem::Current(board);
		frozenPool = board.HasFrozenPool();
	}

	LayoutInput in{};
	QueryViewportAndSafe(app, in.viewport, in.safe);
	in.rightAnchorX = CoopHudView::GetLayout(app).RightAnchor(BOARD_WIDTH - 2);
	in.preferredWidth = MeasurePreferredBadgeWidth(app, kind);
	in.preferredHeight = kDefaultBadgeHeight;
	in.hasPool = board.StageHasPool();
	in.topBelowY = 42;

	// 1. Top seed bank + shovel + glove (watched seat when spectating, local otherwise).
	const Rect chatEntry = ComputeChatEntryRect(in.viewport, in.safe);
	const int bankH = IMAGE_SEEDBANK ? IMAGE_SEEDBANK->GetHeight() : 87;
	if (specTarget != 0 && app.mRelay)
	{
		AddSpectatorTopBankObstacles(in, app, *app.mRelay, &board);
		in.AddObstacle(Rect(120, bankH + 2, 432, 30)); // Watching banner
		const Rect aug = ComputeAugmentButtonRect(app, &board);
		const int giftW = GetStoneButtonWidth(112, app.GetString("RELAY_GIFT_TOUCH", "Gift"));
		in.AddObstacle(Rect(aug.mX - giftW - 6, aug.mY, giftW, aug.mHeight + (app.mRelay->IsInScorePrep() ? 18 : 0)));
		in.AddObstacle(Board::SpectatorReturnRect());
		const int giftCards = std::clamp(board.mSeedBank ? board.mSeedBank->mNumPackets : 6, 1, 10);
		in.AddObstacle(Board::ComputeSpectatorGiftBankLayout(
			in.safe, chatEntry, board.mX, board.mY, SEED_BANK_OFFSET_X_END, giftCards, bankH).frame);
	}
	else if (board.IsCoopHost() && board.mSeedBank)
	{
		const auto layout = CoopHudView::GetLayout(app, board.mSeedBank->mNumPackets, board.HasSuperGlove());
		in.AddObstacle(Rect(layout.coopX, 0, layout.End() - layout.coopX, bankH));
	}
	else
	{
		if (board.mSeedBank && board.mSeedBank->mVisible)
			in.AddObstacle(Rect(board.GetSeedBankHudX(), board.mSeedBank->mY, board.mSeedBank->mWidth, board.mSeedBank->mHeight));
		if (board.mShowShovel)
		{
			in.AddObstacle(board.GetShovelButtonRect());
			if (board.HasSuperGlove())
				in.AddObstacle(board.GetSuperGloveButtonRect());
		}
	}

	// 2. Top-right buttons: Menu, Augments, Sandbox Test
	if (board.mMenuButton && !board.mMenuButton->mBtnNoDraw)
	{
		const Rect menuRect(board.mMenuButton->mX, board.mMenuButton->mY,
			board.mMenuButton->mWidth, board.mMenuButton->mHeight);
		in.AddObstacle(menuRect);
		if (menuRect.mY < 40)
			in.topBelowY = std::max(40, menuRect.mY + menuRect.mHeight + 6);
	}
	if (board.HasBattleAugmentButton())
		in.AddObstacle(ComputeAugmentButtonRect(app, &board));
	if (board.HasAugmentTestControls() && !app.mAugmentTestButtonHidden)
		in.AddObstacle(ComputeAugmentTestButtonRect(app, &board));

	// 3. Left teammate avatars & bottom chat entry
	in.AddObstacle(chatEntry);
	if (app.mRelay)
	{
		const auto teammates = app.mRelay->Teammates();
		const int count = static_cast<int>(teammates.size());
		if (count > 0)
		{
			const auto avatarLayout = Board::ComputeTeammateAvatarLayout(app, count, &board);
			for (int i = 0; i < count; ++i)
				in.AddObstacle(avatarLayout.GetTeammateAvatarRect(i, board.StageHasPool(), board.StageHasRoof()));
		}
	}

	// 4. Bottom progress meter, Score collapsible dock & Zomboss vertical HP bar
	in.AddObstacle(Rect(600, 568, 200, 32));
	if (board.IsRelayScoreMode())
		in.AddObstacle(Rect(210, 536, 380, 64));
	if (board.IsRelayZombossStage())
		in.AddObstacle(Rect(755, 110, 45, 452));

	const BadgeLayout layout = ComputeBadgeLayout(in);
	if (!layout.valid)
	{
		s.ResetVisibility();
		return;
	}

	const bool focusOk = app.mActive && board.mWidgetManager && board.mWidgetManager->mHasFocus;
	const bool holdingTool = (board.mCursorObject && board.mCursorObject->mCursorType != CursorType::CURSOR_TYPE_NORMAL) ||
		board.mSpectatorGiftSlot >= 0 || board.mWaterwayDragTrack >= 0;
	const bool blockedByOverlay = board.mPaused || app.HasVisibleDialog() ||
		board.mRelayAugmentPage >= 0 || board.mTestEnemyHexVoteOpen ||
		PlantStatusView::IsBoardDetailPanelOpen(board) ||
		Chat::IsOpen() || Chat::Captured() ||
		BoardHasActiveKickVote(board) ||
		board.ResolveDaveInputOwner() != Board::DaveInputOwner::None;

	s.visible = true;
	s.interactive = focusOk && !holdingTool && !blockedByOverlay;
	s.compactIconOnly = layout.compactIconOnly;
	s.kind = kind;
	s.frozenPool = frozenPool;
	s.viewport = in.viewport;
	s.safe = in.safe;
	s.badgeRect = layout.badgeRect;

	if (!s.interactive)
		s.ClearInteractionOnly();
#ifndef __ANDROID__
	else if (board.mWidgetManager && board.mWidgetManager->mMouseIn && !board.mWidgetManager->mDownButtons)
	{
		const int mx = board.mWidgetManager->mLastMouseX - board.mX;
		const int my = board.mWidgetManager->mLastMouseY - board.mY;
		if (!s.badgeRect.Contains(mx, my))
		{
			s.suppressHoverUntilLeave = false;
			s.hovered = false;
		}
		else if (!s.suppressHoverUntilLeave)
		{
			s.hovered = true;
		}
	}
#endif

	DrawCompactBadge(g, app, s);
}

void DrawBoardTooltip(Board& board, Graphics* g)
{
	auto* s = FindSession(&board);
	if (!s || !board.mApp)
		return;
	DrawRuleTooltipImpl(g, *board.mApp, *s);
}

void UpdateAndDrawCoopBadge(CoopStageWidget& widget, LawnApp& app, Graphics* g,
	bool observerMode, bool coopSpectating, bool choosingOverlayVisible,
	bool menuOpen, int augmentPage, bool introShowing, bool waitingBattleFrame,
	bool transmutationShowing, bool enemyHexVoteShowing, bool holdingToolOrCard,
	const Rect& observerLeaveRect, const Rect& observerStatusRect,
	const Rect& coopSpecGiftRect, const Rect& coopSpecWatchingRect)
{
	auto& s = GetSession(&widget);
	if (!app.mRelay)
	{
		s.ResetVisibility();
		return;
	}
	const auto& relay = *app.mRelay;
	const auto& room = relay.GetRoom();
	const int specTarget = relay.SpectatorTarget();
	const bool scorePrep = room.gameMode == RelayClient::GameMode::Score && room.phase == 'R';
	s.SyncContext(specTarget, room.phase, scorePrep, room.match);

	if (room.finish != RelayClient::FinishKind::None || app.IsLeavingRelayRoom() ||
		choosingOverlayVisible || introShowing || transmutationShowing || enemyHexVoteShowing)
	{
		s.ResetVisibility();
		return;
	}

	WeatherOverlaySystem::Kind kind = WeatherOverlaySystem::Kind::Clear;
	bool frozenPool = false;
	bool eligible = false;
	if (observerMode)
	{
		const bool lawnPhase = room.phase == 'P' || room.phase == 'R' ||
			(room.phase == 'L' && relay.HasSyncV2SpectatorView());
		if (lawnPhase)
			eligible = relay.ResolveSpectatorWeather(kind, frozenPool);
	}
	else if (coopSpectating)
	{
		eligible = relay.ResolveSpectatorWeather(kind, frozenPool);
	}
	else
	{
		const auto phase = relay.CoopPhase().value_or(RelayCoop::Phase::Loading);
		const bool battleLikePhase = phase == RelayCoop::Phase::Playing ||
			phase == RelayCoop::Phase::Settling ||
			phase == RelayCoop::Phase::Transition;
		if (battleLikePhase)
			eligible = relay.ResolveCoopWeather(kind, frozenPool);
	}

	if (!eligible)
	{
		s.ResetVisibility();
		return;
	}

	LayoutInput in{};
	QueryViewportAndSafe(app, in.viewport, in.safe);
	in.preferredWidth = MeasurePreferredBadgeWidth(app, kind);
	in.preferredHeight = kDefaultBadgeHeight;

	BackgroundType bg = BACKGROUND_1_DAY;
	if (observerMode || coopSpectating)
	{
		if (relay.HasSyncV2SpectatorView())
			bg = relay.SyncV2SpectatorScene();
		else if (room.hasStage)
			bg = static_cast<BackgroundType>(room.stage.map);
	}
	else if (room.hasStage)
	{
		bg = static_cast<BackgroundType>(room.stage.map);
	}
	const bool hasPool = bg == BACKGROUND_3_POOL || bg == BACKGROUND_4_FOG;
	const bool hasRoof = bg == BACKGROUND_5_ROOF || bg == BACKGROUND_6_BOSS;
	in.hasPool = hasPool;

	const Rect chatEntry = ComputeChatEntryRect(in.viewport, in.safe);
	in.AddObstacle(chatEntry);

	const int bankH = IMAGE_SEEDBANK ? IMAGE_SEEDBANK->GetHeight() : 87;
	if (observerMode)
	{
		in.rightAnchorX = observerLeaveRect.mWidth > 0
			? (observerLeaveRect.mX + observerLeaveRect.mWidth)
			: (std::min(in.viewport.mX + in.viewport.mWidth, in.safe.mX + in.safe.mWidth) - 16);
		in.topBelowY = observerLeaveRect.mWidth > 0
			? (observerLeaveRect.mY + observerLeaveRect.mHeight + 4)
			: 50;
		in.AddObstacle(observerLeaveRect);
		in.AddObstacle(observerStatusRect);
		AddSpectatorTopBankObstacles(in, app, relay, nullptr);
		const int memberCount = static_cast<int>(room.members.size());
		if (memberCount > 0)
		{
			const auto avatarLayout = Board::TeammateAvatarLayout::Compute(
				in.viewport, in.safe, chatEntry, bankH, 0, 0, memberCount);
			for (int i = 0; i < memberCount; ++i)
				in.AddObstacle(avatarLayout.GetTeammateAvatarRect(i, hasPool, hasRoof));
		}
		in.AddObstacle(Rect(600, 568, 200, 32));
	}
	else if (coopSpectating)
	{
		in.rightAnchorX = CoopHudView::GetLayout(app).RightAnchor(BOARD_WIDTH - 2);
		in.topBelowY = 42;
		in.AddObstacle(coopSpecGiftRect);
		in.AddObstacle(coopSpecWatchingRect);
		in.AddObstacle(Board::SpectatorReturnRect());
		in.AddObstacle(Board::ComputeSpectatorGiftBankLayout(
			in.safe, chatEntry, 0, 0, SEED_BANK_OFFSET_X_END, 6, bankH).frame);
		AddSpectatorTopBankObstacles(in, app, relay, nullptr);
		const int mateCount = static_cast<int>(relay.Teammates().size());
		if (mateCount > 0)
		{
			const auto avatarLayout = Board::ComputeTeammateAvatarLayout(app, mateCount, nullptr);
			for (int i = 0; i < mateCount; ++i)
				in.AddObstacle(avatarLayout.GetTeammateAvatarRect(i, hasPool, hasRoof));
		}
		in.AddObstacle(Rect(600, 568, 200, 32));
	}
	else
	{
		in.rightAnchorX = CoopHudView::GetLayout(app).RightAnchor(BOARD_WIDTH - 2);
		in.topBelowY = 42;
		if (const auto& hud = relay.CoopHud())
		{
			const auto layout = CoopHudView::GetLayout(app, static_cast<int>(hud->slots.size()), hud->superGloveOwned);
			in.AddObstacle(Rect(layout.coopX, 0, layout.End() - layout.coopX, bankH));
			in.AddObstacle(Rect(layout.BankX(1), bankH, layout.BankWidth(1), 7));
		}
		const Rect menuRect = CoopHudView::MenuRect(app);
		in.AddObstacle(menuRect);
		in.topBelowY = std::max(40, menuRect.mY + menuRect.mHeight + 6);
		in.AddObstacle(ComputeAugmentButtonRect(app, nullptr));
		const int mateCount = static_cast<int>(relay.Teammates().size());
		if (mateCount > 0)
		{
			const auto avatarLayout = Board::ComputeTeammateAvatarLayout(app, mateCount, nullptr);
			for (int i = 0; i < mateCount; ++i)
				in.AddObstacle(avatarLayout.GetTeammateAvatarRect(i, hasPool, hasRoof));
		}
		in.AddObstacle(Rect(57, 568, 116, 32));  // CoinBank
		in.AddObstacle(Rect(600, 550, 200, 50)); // Progress + Stage label
	}

	if (room.gameMode == RelayClient::GameMode::Score)
		in.AddObstacle(Rect(210, 536, 380, 64));
	if (room.hasStage && room.stage.boss.active)
		in.AddObstacle(Rect(755, 110, 45, 452));

	const BadgeLayout layout = ComputeBadgeLayout(in);
	if (!layout.valid)
	{
		s.ResetVisibility();
		return;
	}

	const bool focusOk = app.mActive && widget.mWidgetManager && widget.mWidgetManager->mHasFocus;
	const bool kickVoteVisible = RelayKickVoteUi::IsVisible(room, relay.GetKickVote());
	const bool coopPaused = !observerMode && !coopSpectating && relay.CoopPause().paused;
	const bool blockedByOverlay = app.HasVisibleDialog() || menuOpen || augmentPage >= 0 ||
		coopPaused || waitingBattleFrame || kickVoteVisible ||
		PlantStatusView::IsCoopDetailPanelOpen(&widget) ||
		Chat::IsOpen() || Chat::Captured();

	s.visible = true;
	s.interactive = focusOk && !holdingToolOrCard && !blockedByOverlay;
	s.compactIconOnly = layout.compactIconOnly;
	s.kind = kind;
	s.frozenPool = frozenPool;
	s.viewport = in.viewport;
	s.safe = in.safe;
	s.badgeRect = layout.badgeRect;

	if (!s.interactive)
		s.ClearInteractionOnly();
#ifndef __ANDROID__
	else if (widget.mWidgetManager && widget.mWidgetManager->mMouseIn && !widget.mWidgetManager->mDownButtons)
	{
		const int mx = widget.mWidgetManager->mLastMouseX;
		const int my = widget.mWidgetManager->mLastMouseY;
		if (!s.badgeRect.Contains(mx, my))
		{
			s.suppressHoverUntilLeave = false;
			s.hovered = false;
		}
		else if (!s.suppressHoverUntilLeave)
		{
			s.hovered = true;
		}
	}
#endif

	DrawCompactBadge(g, app, s);
}

void DrawCoopTooltip(CoopStageWidget& widget, LawnApp& app, Graphics* g)
{
	auto* s = FindSession(&widget);
	if (!s)
		return;
	DrawRuleTooltipImpl(g, app, *s);
}

bool ContainsPoint(const void* owner, int x, int y)
{
	const auto* s = FindSession(owner);
	if (!s || !s->visible)
		return false;
	if (s->badgeRect.Contains(x, y))
		return true;
	if (s->interactive && (s->hovered || s->pinned) &&
		s->tooltipRect.mWidth > 0 && s->tooltipRect.Contains(x, y))
		return true;
	return false;
}

bool IsBadgeHovered(const void* owner, int x, int y)
{
	const auto* s = FindSession(owner);
	return s && s->visible && s->interactive && s->badgeRect.Contains(x, y);
}

bool IsTooltipOpen(const void* owner)
{
	const auto* s = FindSession(owner);
	return s && s->visible && s->interactive && (s->hovered || s->pinned);
}

Rect CurrentBadgeRect(const void* owner)
{
	const auto* s = FindSession(owner);
	return (s && s->visible) ? s->badgeRect : Rect();
}

Rect CurrentTooltipRect(const void* owner)
{
	const auto* s = FindSession(owner);
	return (s && s->visible && s->interactive && (s->hovered || s->pinned)) ? s->tooltipRect : Rect();
}

void HandleMouseMove(const void* owner, int x, int y, bool pointerValid)
{
	auto* s = FindSession(owner);
	if (!s)
		return;
#ifdef __ANDROID__
	(void)x;
	(void)y;
	(void)pointerValid;
	s->hovered = false;
#else
	if (!s->visible || !s->interactive || !pointerValid)
	{
		s->hovered = false;
		s->suppressHoverUntilLeave = false;
		return;
	}
	const bool inBadge = s->badgeRect.Contains(x, y);
	if (!inBadge)
	{
		s->suppressHoverUntilLeave = false;
		s->hovered = false;
	}
	else if (!s->suppressHoverUntilLeave)
	{
		s->hovered = true;
	}
#endif
}

ClickResult HandleMouseDown(const void* owner, LawnApp& app, int x, int y, int clickCount)
{
	auto* s = FindSession(owner);
	if (!s || !s->visible || !s->interactive)
	{
		if (s)
			s->ClearInteractionOnly();
		return ClickResult::None;
	}

	const bool inBadge = s->badgeRect.Contains(x, y);
	const bool open = s->hovered || s->pinned;
	const bool inTooltip = open && s->tooltipRect.mWidth > 0 && s->tooltipRect.Contains(x, y);

	if (clickCount > 0 && inBadge)
	{
		if (s->pinned)
		{
			s->pinned = false;
			s->hovered = false;
			s->suppressHoverUntilLeave = true;
			s->tooltipRect = {};
		}
		else
		{
			s->pinned = true;
			s->suppressHoverUntilLeave = false;
		}
		app.PlaySample(Sexy::SOUND_TAP);
		return ClickResult::Consumed;
	}

	if (inTooltip)
	{
		if (clickCount <= 0)
			s->ClearInteractionOnly();
		return ClickResult::Consumed;
	}

	if (s->pinned)
	{
		s->pinned = false;
		s->hovered = false;
		s->suppressHoverUntilLeave = false;
		s->tooltipRect = {};
		return ClickResult::Dismissed;
	}

	return ClickResult::None;
}

bool HandleEscape(const void* owner)
{
	auto* s = FindSession(owner);
	if (!s || (!s->pinned && !s->hovered))
		return false;
	s->pinned = false;
	s->hovered = false;
	s->suppressHoverUntilLeave = true;
	s->tooltipRect = {};
	return true;
}

void HandleMouseLeave(const void* owner)
{
	if (auto* s = FindSession(owner))
	{
		s->hovered = false;
		s->suppressHoverUntilLeave = false;
	}
}

void ClearInteraction(const void* owner)
{
	if (auto* s = FindSession(owner))
		s->ClearInteractionOnly();
}

void ClearOwner(const void* owner)
{
	if (owner)
		Sessions().erase(owner);
}

void ClearAllInteraction()
{
	for (auto& [_, s] : Sessions())
		s.ClearInteractionOnly();
}

} // namespace LawnWeatherHud
