#pragma once

#include "../../LawnApp.h"
#include "../../SexyAppFramework/graphics/GLInterface.h"
#include "BattleHud.h"
#include "RelayClient.h"
#include "../Widget/RelayTombUi.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <format>
#include <string>

namespace RelayKickVoteUi
{
enum class Placement
{
	PlayingModal,
	BoardTopBar,
	ChooserEquip,
	ChooserTopBar,
	ObserverReadOnly,
	CoopReadOnly,
};

enum class Hit
{
	None,
	Panel,
	Yes,
	No,
};

struct LayoutContext
{
	int viewportLeft = 0;
	int viewportRight = 800;
	int safeLeft = 0;
	int safeRight = 800;
	int chooserRight = 465;
	int topMenuLeft = 640;
	bool hasSpectateBanner = false;
	bool coopChoosing = false;
};

struct Layout
{
	Rect panel;
	Rect yesBtn;
	Rect noBtn;
	Rect textBox;
	bool singleRow = false;
	bool readOnlyPill = false;
};

inline bool IsVisible(const RelayClient::RoomInfo& room, const RelayClient::KickVote& vote)
{
	return vote.active &&
		room.finish == RelayClient::FinishKind::None &&
		(room.phase == 'P' || room.phase == 'C' || room.phase == 'R' || room.phase == 'L');
}

inline std::optional<Placement> ResolveBoardPlacement(
	bool isRelayRoomMatch, bool isLeavingRoom, bool hasSeedChooser,
	GameScenes scene, const RelayClient::RoomInfo& room, const RelayClient::KickVote& vote)
{
	if (!isRelayRoomMatch || isLeavingRoom || hasSeedChooser || !IsVisible(room, vote))
		return std::nullopt;
	if (scene == GameScenes::SCENE_PLAYING)
		return room.phase == 'P' ? Placement::PlayingModal : Placement::BoardTopBar;
	if (scene == GameScenes::SCENE_LEVEL_INTRO)
		return Placement::BoardTopBar;
	return std::nullopt;
}

inline LayoutContext MakeContextFromApp(const LawnApp& app)
{
	LayoutContext ctx{};
	if (const auto* display = app.mGLInterface.get(); display && display->HasPanoramicViewport())
	{
		const auto vp = display->GetLogicalViewport();
		ctx.viewportLeft = vp.mX;
		ctx.viewportRight = vp.mX + vp.mWidth;
		const auto safe = display->GetSafeLogicalArea();
		ctx.safeLeft = safe.mX;
		ctx.safeRight = safe.mX + safe.mWidth;
	}
	return ctx;
}

inline Layout ComputeLayout(Placement placement, const LayoutContext& ctx = {})
{
	const int leftSafe = std::max(ctx.viewportLeft, ctx.safeLeft);
	const int rightSafe = std::min(ctx.viewportRight, ctx.safeRight);
	switch (placement)
	{
	case Placement::PlayingModal:
		return {
			Rect(190, 175, 420, 210),
			Rect(214, 303, 176, 44),
			Rect(410, 303, 176, 44),
			Rect(216, 221, 368, 44),
			false,
			false,
		};
	case Placement::BoardTopBar:
	{
		const int top = ctx.hasSpectateBanner ? 124 : 92;
		const int w = 400;
		const int minX = std::max(100, leftSafe + 8);
		const int maxX = std::max(minX, std::min(736, rightSafe - 8) - w);
		const int x = std::clamp(200, minX, maxX);
		return {
			Rect(x, top, w, 62),
			Rect(x + 12, top + 26, 180, 32),
			Rect(x + 208, top + 26, 180, 32),
			Rect(x + 8, top + 7, w - 16, 18),
			false,
			false,
		};
	}
	case Placement::ChooserEquip:
	{
		// Place cleanly below SeedBank (y=0..87), Menu (y=-10..36), and Augment button (y=76..122),
		// and strictly to the right of the seed chooser panel (chooserRight = 465 solo or coopX + 465).
		const int rightLimit = std::min(794, rightSafe - 6);
		const int minX = std::max(leftSafe + 8, std::max(474, ctx.chooserRight + 8));
		const int maxW = std::max(240, rightLimit - minX);
		const int w = std::min(318, maxW);
		const int x = std::clamp(minX, std::max(8, leftSafe + 8), std::max(8, rightLimit - w));
		const int y = 128;
		const int gap = 6;
		const int pad = 8;
		const int btnW = (w - pad * 2 - gap) / 2;
		return {
			Rect(x, y, w, 62),
			Rect(x + pad, y + 26, btnW, 32),
			Rect(x + pad + btnW + gap, y + 26, btnW, 32),
			Rect(x + pad, y + 7, w - pad * 2, 18),
			false,
			false,
		};
	}
	case Placement::ChooserTopBar:
	{
		// Slim single-row top bar at y=3..40 (height 37): strictly above HexDraft panelY=42
		// and clear of top-right menu button (topMenuLeft).
		const int leftBound = std::max(8, leftSafe + 8);
		const int rightBound = std::min(ctx.topMenuLeft - 8, rightSafe - 8);
		const int availW = std::max(300, rightBound - leftBound);
		const int w = std::min(552, availW);
		const int x = std::clamp((800 - w) / 2, leftBound, std::max(leftBound, rightBound - w));
		const int y = 3;
		const int h = 37;
		const int noW = 86;
		const int yesW = std::min(118, std::max(86, w - noW - 180));
		const int noX = x + w - 6 - noW;
		const int yesX = noX - 4 - yesW;
		return {
			Rect(x, y, w, h),
			Rect(yesX, y + 3, yesW, 32),
			Rect(noX, y + 3, noW, 32),
			Rect(x + 8, y + 8, std::max(80, yesX - (x + 8) - 6), 24),
			true,
			false,
		};
	}
	case Placement::ObserverReadOnly:
	{
		// Compact read-only capsule below Observer statusBarRect (y=90..120 / y=92..122).
		const int w = 360;
		const int minX = std::max(100, leftSafe + 8);
		const int maxX = std::max(minX, std::min(736, rightSafe - 8) - w);
		const int x = std::clamp(220, minX, maxX);
		return {
			Rect(x, 124, w, 28),
			Rect(0, 0, 0, 0),
			Rect(0, 0, 0, 0),
			Rect(x + 8, 129, w - 16, 20),
			true,
			true,
		};
	}
	case Placement::CoopReadOnly:
	{
		if (ctx.coopChoosing)
		{
			const int rightLimit = std::min(794, rightSafe - 6);
			const int minX = std::max(leftSafe + 8, std::max(482, ctx.chooserRight + 8));
			const int w = std::min(310, std::max(220, rightLimit - minX));
			const int x = std::clamp(minX, std::max(8, leftSafe + 8), std::max(8, rightLimit - w));
			return {
				Rect(x, 128, w, 32),
				Rect(0, 0, 0, 0),
				Rect(0, 0, 0, 0),
				Rect(x + 8, 134, w - 16, 22),
				true,
				true,
			};
		}
		// Top read-only capsule at y=6..34: strictly above 2P HexDraft panelY=42 and clear of MenuRect.
		const int leftBound = std::max(8, leftSafe + 8);
		const int rightBound = std::min(ctx.topMenuLeft - 8, rightSafe - 8);
		const int w = std::min(440, std::max(240, rightBound - leftBound));
		const int x = std::clamp((800 - w) / 2, leftBound, std::max(leftBound, rightBound - w));
		return {
			Rect(x, 6, w, 28),
			Rect(0, 0, 0, 0),
			Rect(0, 0, 0, 0),
			Rect(x + 8, 11, w - 16, 20),
			true,
			true,
		};
	}
	}
	return {};
}

inline bool Contains(const RelayClient::RoomInfo& room, const RelayClient::KickVote& vote, Placement placement,
	int x, int y, const LayoutContext& ctx = {})
{
	if (!IsVisible(room, vote))
		return false;
	return ComputeLayout(placement, ctx).panel.Contains(x, y);
}

inline Hit HitTest(const RelayClient::RoomInfo& room, const RelayClient::KickVote& vote, Placement placement,
	int x, int y, const LayoutContext& ctx = {})
{
	if (!IsVisible(room, vote))
		return Hit::None;
	const auto layout = ComputeLayout(placement, ctx);
	if (!layout.panel.Contains(x, y))
		return Hit::None;
	if (!layout.readOnlyPill && vote.CanVote())
	{
		if (layout.yesBtn.Contains(x, y))
			return Hit::Yes;
		if (layout.noBtn.Contains(x, y))
			return Hit::No;
	}
	return Hit::Panel;
}

inline std::string TargetName(LawnApp& app, const RelayClient::RoomInfo& room, const RelayClient::KickVote& vote)
{
	for (const auto& m : room.members)
	{
		if (m.seat == vote.targetSeat && !m.name.empty())
			return m.name;
	}
	return app.GetString("RELAY_ROOM_DEFAULT_PLAYER", "Player");
}

inline void Draw(Graphics* g, LawnApp& app, const RelayClient::RoomInfo& room, const RelayClient::KickVote& vote,
	Placement placement, int mouseX, int mouseY, const LayoutContext& ctx = {})
{
	if (!g || !IsVisible(room, vote))
		return;
	using namespace RelayTombUi;
	const auto layout = ComputeLayout(placement, ctx);
	const uint64_t now = SDL_GetTicks();
	const int remainingMs = vote.endsAt > now ? static_cast<int>(std::min<uint64_t>(30000, vote.endsAt - now)) : 0;
	const int remainingSec = (remainingMs + 999) / 1000;
	const std::string name = TargetName(app, room, vote);
	const Color softWhite(230, 236, 245); // #E6ECF5

	const std::string yesLabel = vote.total == 1
		? app.GetString("RELAY_KICK_VOTE_YES_SOLO", "Kick & Continue Solo")
		: app.GetString("RELAY_KICK_VOTE_YES", "Kick Player");
	const std::string noLabel = app.GetString("RELAY_KICK_VOTE_NO", "Keep Waiting");

	if (placement == Placement::PlayingModal)
	{
		const Rect& p = layout.panel;
		RelayTombUi::Dialog(g, p);
		const std::string title = vote.total == 1
			? app.GetString("RELAY_KICK_VOTE_TITLE_SOLO", "Teammate Disconnected")
			: app.GetString("RELAY_KICK_VOTE_TITLE", "Offline Kick Vote");
		Text(g, {p.mX + 16, p.mY + 12, p.mWidth - 32, 28}, title, 18, Gold);

		Well(g, {p.mX + 20, p.mY + 44, p.mWidth - 40, 44});
		const std::string targetLine = std::vformat(
			app.GetString("RELAY_KICK_VOTE_TARGET", "Seat {} ({}) has been offline"),
			std::make_format_args(vote.targetSeat, name));
		Text(g, {p.mX + 26, p.mY + 46, p.mWidth - 52, 21}, targetLine, 14, White);
		const std::string tallyLine = std::vformat(
			app.GetString("RELAY_KICK_VOTE_TALLY", "Yes {} · No {} · Need {} · {}s left"),
			std::make_format_args(vote.yesCount, vote.noCount, vote.needed, remainingSec));
		Text(g, {p.mX + 26, p.mY + 66, p.mWidth - 52, 20}, tallyLine, 12, softWhite);

		Progress(g, {p.mX + 20, p.mY + 96, p.mWidth - 40, 12}, remainingMs, 30000, Blue);

		if (vote.CanVote())
		{
			const bool yesHover = layout.yesBtn.Contains(mouseX, mouseY);
			const bool noHover = layout.noBtn.Contains(mouseX, mouseY);
			Button(g, layout.yesBtn, yesLabel, Gold, yesHover);
			if (vote.myVote == 1)
			{
				g->SetColor(Gold);
				g->DrawRect(layout.yesBtn.mX, layout.yesBtn.mY, layout.yesBtn.mWidth - 1, layout.yesBtn.mHeight - 1);
			}
			Button(g, layout.noBtn, noLabel, vote.myVote == 0 ? Gold : softWhite, noHover);
			if (vote.myVote == 0)
			{
				g->SetColor(Gold);
				g->DrawRect(layout.noBtn.mX, layout.noBtn.mY, layout.noBtn.mWidth - 1, layout.noBtn.mHeight - 1);
			}

			const std::string hint = vote.myVote == 1
				? app.GetString("RELAY_KICK_VOTE_VOTED_YES", "Voted: Kick (click to change)")
				: (vote.myVote == 0
					? app.GetString("RELAY_KICK_VOTE_VOTED_NO", "Voted: Wait (click to change)")
					: app.GetString("RELAY_KICK_VOTE_HINT", "Match continues if passed"));
			Text(g, {p.mX + 16, p.mY + 178, p.mWidth - 32, 20}, hint, 11, softWhite);
		}
		else
		{
			Well(g, {p.mX + 24, p.mY + 128, p.mWidth - 48, 46});
			Text(g, {p.mX + 30, p.mY + 132, p.mWidth - 60, 38},
				app.GetString("RELAY_KICK_VOTE_READONLY", "Online 1P players are voting..."), 13, softWhite);
		}
		return;
	}

	// Compact non-blocking bar / read-only capsule for Choosing / Prep / Loading.
	const Rect& p = layout.panel;
	BattleHud::DrawBeveledRect(g, p.mX, p.mY, p.mWidth, p.mHeight, 3, Color(28, 30, 38, 236));
	BattleHud::DrawBeveledOutline(g, p.mX, p.mY, p.mWidth, p.mHeight, 3, Gold);
	const int barH = layout.singleRow ? 2 : 3;
	const int barW = std::max(0, (p.mWidth - 8) * remainingMs / 30000);
	Fill(g, {p.mX + 4, p.mY + 2, p.mWidth - 8, barH}, Color(18, 20, 26, 220));
	if (barW > 0)
		Fill(g, {p.mX + 4, p.mY + 2, barW, barH}, Blue);

	const std::string targetShort = std::vformat(
		app.GetString("RELAY_KICK_VOTE_TARGET_SHORT", "Seat {} ({}) offline"),
		std::make_format_args(vote.targetSeat, name));
	const std::string tallyShort = std::vformat(
		app.GetString("RELAY_KICK_VOTE_TALLY_SHORT", "Yes {}/{} · {}s"),
		std::make_format_args(vote.yesCount, vote.needed, remainingSec));
	const std::string header = targetShort + " · " + tallyShort;

	if (layout.readOnlyPill)
	{
		Text(g, layout.textBox, header, 12, Gold, DS_ALIGN_CENTER);
		return;
	}

	if (layout.singleRow)
	{
		if (vote.CanVote())
		{
			Text(g, layout.textBox, header, 12, Gold, DS_ALIGN_LEFT);
			const bool yesHover = layout.yesBtn.Contains(mouseX, mouseY);
			const bool noHover = layout.noBtn.Contains(mouseX, mouseY);
			Button(g, layout.yesBtn, yesLabel, Gold, yesHover);
			if (vote.myVote == 1)
			{
				g->SetColor(Gold);
				g->DrawRect(layout.yesBtn.mX, layout.yesBtn.mY, layout.yesBtn.mWidth - 1, layout.yesBtn.mHeight - 1);
			}
			Button(g, layout.noBtn, noLabel, vote.myVote == 0 ? Gold : softWhite, noHover);
			if (vote.myVote == 0)
			{
				g->SetColor(Gold);
				g->DrawRect(layout.noBtn.mX, layout.noBtn.mY, layout.noBtn.mWidth - 1, layout.noBtn.mHeight - 1);
			}
		}
		else
		{
			Text(g, {p.mX + 8, p.mY + 8, p.mWidth - 16, p.mHeight - 10}, header, 12, Gold, DS_ALIGN_CENTER);
		}
		return;
	}

	Text(g, layout.textBox, header, 12, Gold);

	if (vote.CanVote())
	{
		const bool yesHover = layout.yesBtn.Contains(mouseX, mouseY);
		const bool noHover = layout.noBtn.Contains(mouseX, mouseY);
		Button(g, layout.yesBtn, yesLabel, Gold, yesHover);
		if (vote.myVote == 1)
		{
			g->SetColor(Gold);
			g->DrawRect(layout.yesBtn.mX, layout.yesBtn.mY, layout.yesBtn.mWidth - 1, layout.yesBtn.mHeight - 1);
		}
		Button(g, layout.noBtn, noLabel, vote.myVote == 0 ? Gold : softWhite, noHover);
		if (vote.myVote == 0)
		{
			g->SetColor(Gold);
			g->DrawRect(layout.noBtn.mX, layout.noBtn.mY, layout.noBtn.mWidth - 1, layout.noBtn.mHeight - 1);
		}
	}
	else
	{
		Text(g, {p.mX + 8, p.mY + 30, p.mWidth - 16, 26},
			app.GetString("RELAY_KICK_VOTE_READONLY", "Online 1P players are voting..."), 12, softWhite);
	}
}
} // namespace RelayKickVoteUi
