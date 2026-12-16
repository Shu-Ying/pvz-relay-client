/*
 * Copyright (C) 2026 Zhou Qiankang <wszqkzqk@qq.com>
 *
 * SPDX-License-Identifier: LGPL-3.0-or-later
 *
 * This file is part of PvZ-Portable.
 *
 * PvZ-Portable is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * PvZ-Portable is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with PvZ-Portable. If not, see <https://www.gnu.org/licenses/>.
 */

#include "../Board.h"
#include "../System/ExtensionPlants.h"
#include "../Plant.h"
#include "../System/BattleHud.h"
#include "CoopHudView.h"
#include "CoopStageWidget.h"
#include "GameButton.h"
#include "../SeedPacket.h"
#include "../System/RelayClient.h"
#include "../../LawnApp.h"
#include "ImitaterDialog.h"
#include "SeedChooserScreen.h"
#include "../ToolTipWidget.h"
#include "../../GameConstants.h"
#include "widget/WidgetManager.h"

#include <algorithm>

constexpr const int IMITATER_DIALOG_WIDTH = 500;
constexpr const int IMITATER_DIALOG_HEIGHT = 600;

static Rect CopyPageButton()
{
	return Rect(472, 136, 125, 34);
}

ImitaterDialog::ImitaterDialog(bool theCoopGuest, bool theExtensionPage) :
	LawnDialog(gLawnApp, Dialogs::DIALOG_IMITATER, true, "[CHOOSE_SEED_TO_COPY]", "",
		(theCoopGuest || gLawnApp->IsRelayRoomMatch()) ? gLawnApp->GetString("RELAY_LOBBY_BACK", "Back") : "[DIALOG_BUTTON_OK]",
		(theCoopGuest || gLawnApp->IsRelayRoomMatch()) ? Dialog::BUTTONS_FOOTER : Dialog::BUTTONS_YES_NO),
	mCoopGuest(theCoopGuest)
{
	mHasExtensionPage = std::ranges::any_of(ExtensionPlants::Units, [this](const auto& unit) {
		return ShowsSeed(unit.seed);
	});
	mExtensionPage = mHasExtensionPage && theExtensionPage;
	CalcSize(IMITATER_DIALOG_WIDTH + (mHasExtensionPage ? 140 : 0) - mWidth, IMITATER_DIALOG_HEIGHT - mHeight);
	mContentInsets.mTop = 16;
	mToolTip = std::make_unique<ToolTipWidget>();
	mClip = false;
	mToolTipSeed = SeedType::SEED_NONE;
	if (!mCoopGuest && !mApp->IsRelayRoomMatch())
	{
		mLawnYesButton->mBtnNoDraw = true;
		mLawnYesButton->mMouseVisible = false;
		mLawnNoButton->mBtnNoDraw = true;
		mLawnNoButton->mMouseVisible = false;
	}
}

ImitaterDialog::~ImitaterDialog() = default;

bool ImitaterDialog::ShowsSeed(SeedType theSeedType) const
{
	if (!IsImitaterTarget(theSeedType) || (theSeedType >= SEED_EXT_FIRST && !ExtensionPlants::Available(theSeedType)))
		return false;
	if (mCoopGuest)
	{
		const auto& hud = mApp->mRelay ? mApp->mRelay->CoopHud() : std::nullopt;
		return hud && std::ranges::find(hud->seedPool, static_cast<uint8_t>(theSeedType)) != hud->seedPool.end() &&
			!IsSeedNotAllowed(theSeedType);
	}
	if (!mApp->mSeedChooserScreen)
		return false;
	SeedChooserScreen& aChooser = *mApp->mSeedChooserScreen;
	return aChooser.HasSeedForChooser(theSeedType) &&
		(!mApp->IsRelayRoomMatch() || !aChooser.SeedNotAllowedToPick(theSeedType));
}

bool ImitaterDialog::IsSeedNotAllowed(SeedType theSeedType) const
{
	if (mCoopGuest)
	{
		return mApp->mGameMode == GAMEMODE_CHALLENGE_LAST_STAND && (Plant::ProducesSun(theSeedType) ||
			theSeedType == SEED_SEASHROOM || theSeedType == SEED_PUFFSHROOM);
	}
	return mApp->mSeedChooserScreen && mApp->mSeedChooserScreen->SeedNotAllowedToPick(theSeedType);
}

unsigned int ImitaterDialog::GetSeedNotRecommendedFlags(SeedType theSeedType) const
{
	if (mCoopGuest || !mApp->mSeedChooserScreen)
		return 0;
	return mApp->mSeedChooserScreen->SeedNotRecommendedToPick(theSeedType);
}

SeedType ImitaterDialog::SeedHitTest(int x, int y)
{
	for (int i = 0; i < NUM_SEEDS_IN_CHOOSER; ++i)
	{
		const auto aSeedType = static_cast<SeedType>(i);
		if ((i >= SEED_EXT_FIRST) == mExtensionPage && ShowsSeed(aSeedType))
		{
			int aSeedX, aSeedY;
			GetSeedPosition(aSeedType, aSeedX, aSeedY);
			if (Rect(aSeedX, aSeedY, SEED_PACKET_WIDTH, SEED_PACKET_HEIGHT).Contains(x, y))
			{
				return aSeedType;
			}
		}
	}
	return SeedType::SEED_NONE;
}

void ImitaterDialog::UpdateCursor()
{
	SeedType aSeedType = SeedHitTest(mApp->mWidgetManager->mLastMouseX - mX, mApp->mWidgetManager->mLastMouseY - mY);
	if ((mHasExtensionPage && CopyPageButton().Contains(mApp->mWidgetManager->mLastMouseX - mX, mApp->mWidgetManager->mLastMouseY - mY)) ||
		(aSeedType != SeedType::SEED_NONE && !IsSeedNotAllowed(aSeedType)) ||
		((mCoopGuest || mApp->IsRelayRoomMatch()) && mLawnYesButton && mLawnYesButton->mIsOver))
	{
		mApp->SetCursor(CURSOR_HAND);
	}
	else
	{
		mApp->SetCursor(CURSOR_POINTER);
	}
}

void ImitaterDialog::Update()
{
	LawnDialog::Update();
	if (mCoopGuest)
	{
		const auto* relay = mApp->mRelay.get();
		const auto& hud = relay ? relay->CoopHud() : std::nullopt;
		if (!mApp->mCoopStageWidget || !relay || relay->CoopPhase() != RelayCoop::Phase::Choosing ||
			!hud || !hud->loadoutRevision || (hud->readyMask & 2) ||
			CoopHudView::ChoosingSlotForSeed(*hud, SEED_IMITATER) != nullptr)
		{
			mApp->KillDialog(mId);
			return;
		}
	}
	else if (!mApp->mSeedChooserScreen)
	{
		mApp->KillDialog(mId);
		return;
	}
	ShowToolTip();
	UpdateCursor();
}

void ImitaterDialog::GetSeedPosition(int theIndex, int& x, int& y)
{
	const int index = theIndex >= SEED_EXT_FIRST ? ExtensionPlants::Index(theIndex) : theIndex;
	const int bottom = (mCoopGuest || mApp->IsRelayRoomMatch()) && mLawnYesButton ? mLawnYesButton->mY : mHeight - 50;
	x = 40 + (index % 8) * (SEED_PACKET_WIDTH + 1);
	y = std::min(100, bottom - 6 * SEED_PACKET_HEIGHT - 4) + (index / 8) * SEED_PACKET_HEIGHT;
}

void ImitaterDialog::Draw(Graphics* g)
{
	LawnDialog::Draw(g);
	if (mHasExtensionPage)
	{
		const auto r = CopyPageButton();
		DrawStoneButton(g, r.mX, r.mY, r.mWidth, r.mHeight, false, false,
			mExtensionPage ? mApp->GetString("RELAY_ROOM_COOP_CHOOSE_CLASSIC", "Classic") :
				mApp->GetString("RELAY_ROOM_COOP_CHOOSE_EXT", "Extra"));
	}
	g->SetLinearBlend(true);
	const auto& hud = mCoopGuest && mApp->mRelay ? mApp->mRelay->CoopHud() : std::nullopt;
	const bool aIsCoopHost = !mCoopGuest && mApp->mBoard && mApp->mBoard->IsCoopHost() && mApp->mSeedChooserScreen;
	for (int i = 0; i < NUM_SEEDS_IN_CHOOSER; ++i)
	{
		const auto aSeedType = static_cast<SeedType>(i);
		if ((i >= SEED_EXT_FIRST) == mExtensionPage && ShowsSeed(aSeedType))
		{
			int aSeedX, aSeedY;
			GetSeedPosition(aSeedType, aSeedX, aSeedY);
			bool aGrayed = IsSeedNotAllowed(aSeedType) || GetSeedNotRecommendedFlags(aSeedType) != 0;
			DrawSeedPacket(g, aSeedX, aSeedY, SeedType::SEED_IMITATER, aSeedType, 0, aGrayed ? 115 : 255, true, false);
			if (mCoopGuest && hud)
			{
				if (const auto* chosen = CoopHudView::ChoosingSlotForSeed(*hud, static_cast<uint8_t>(aSeedType)))
					BattleHud::DrawPlayerBadge(g, aSeedX + 2, aSeedY + 2, chosen->owner == RelayCoop::Role::P2 ? 2 : 1, true);
			}
			else if (aIsCoopHost)
			{
				const auto& chosen = mApp->mSeedChooserScreen->mChosenSeeds[aSeedType];
				if (chosen.mSeedState == ChosenSeedState::SEED_IN_BANK)
					BattleHud::DrawPlayerBadge(g, aSeedX + 2, aSeedY + 2, (chosen.mSeedIndexInBank % 2) ? 2 : 1, true);
			}
		}
	}
	mToolTip->Draw(g);
}

void ImitaterDialog::ShowToolTip()
{
	if (!mApp->mWidgetManager->mMouseIn || !mApp->mActive)
	{
		RemoveToolTip();
		return;
	}

	SeedType aSeedType = SeedHitTest(mApp->mWidgetManager->mLastMouseX - mX, mApp->mWidgetManager->mLastMouseY - mY);
	if (aSeedType == SeedType::SEED_NONE)
	{
		RemoveToolTip();
	}
	else if (aSeedType != mToolTipSeed)
	{
		RemoveToolTip();
		uint aRecFlags = GetSeedNotRecommendedFlags(aSeedType);
		if (IsSeedNotAllowed(aSeedType))
		{
			mToolTip->SetWarningText("[NOT_ALLOWED_ON_THIS_LEVEL]");
		}
		else if (aRecFlags)
		{
			if (TestBit(aRecFlags, NotRecommend::NOT_RECOMMENDED_NOCTURNAL))
			{
				mToolTip->SetWarningText("[NOCTURNAL_WARNING]");
			}
			else
			{
				mToolTip->SetWarningText("[NOT_RECOMMENDED_FOR_LEVEL]");
			}
		}
		else
		{
			mToolTip->SetWarningText("");
		}
		mToolTip->SetTitle(Plant::GetNameString(SeedType::SEED_IMITATER, aSeedType));
		mToolTip->SetLabel(Plant::GetToolTip(aSeedType));

		int aSeedX, aSeedY;
		GetSeedPosition(aSeedType, aSeedX, aSeedY);
		mToolTip->mX = (SEED_PACKET_WIDTH - mToolTip->mWidth) / 2 + aSeedX;
		mToolTip->mY = SEED_PACKET_HEIGHT + aSeedY;
		mToolTip->mVisible = true;
		mToolTipSeed = aSeedType;
	}
}

void ImitaterDialog::RemoveToolTip()
{
	mToolTip->mVisible = false;
	mToolTipSeed = SeedType::SEED_NONE;
}

void ImitaterDialog::MouseDown(int x, int y, int theClickCount)
{
	if (theClickCount < 0)
	{
		mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
		mApp->KillDialog(mId);
		return;
	}
	if (mHasExtensionPage && CopyPageButton().Contains(x, y))
	{
		mExtensionPage = !mExtensionPage;
		RemoveToolTip();
		mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
		return;
	}
	SeedType aSeedType = SeedHitTest(x, y);
	if (aSeedType != SeedType::SEED_NONE)
	{
		if (!IsSeedNotAllowed(aSeedType))
		{
			if (mCoopGuest)
			{
				if (mApp->mCoopStageWidget && mApp->mCoopStageWidget->SendCoopImitaterChoice(aSeedType))
					mApp->KillDialog(mId);
			}
			else if (mApp->mSeedChooserScreen)
			{
				SeedChooserScreen* aSeedChooser = mApp->mSeedChooserScreen.get();
				auto& aStoredImitater = aSeedChooser->mChosenSeeds[SeedType::SEED_IMITATER];
				auto aCoopSelection = aStoredImitater;
				ChosenSeed& aImitater = mApp->mBoard && mApp->mBoard->IsCoopHost() ? aCoopSelection : aStoredImitater;
				aImitater.mSeedState = ChosenSeedState::SEED_IN_CHOOSER;
				aImitater.mImitaterType = aSeedType;
				aImitater.mX = aSeedChooser->mImitaterButton->mX;
				aImitater.mY = aSeedChooser->mImitaterButton->mY;
				aSeedChooser->ClickedSeedInChooser(aImitater);
				aSeedChooser->UpdateImitaterButton();
				mApp->KillDialog(mId);
			}
		}
	}
	else
	{
		Widget::MouseDown(x, y, theClickCount);
	}
}
