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

#include <SDL3/SDL.h>

#include <algorithm>
#include <memory>
#include <utility>

#include "SexyAppBase.h"
#include "graphics/GLInterface.h"
#include "graphics/GLImage.h"
#include "graphics/GLPlatform.h"
#include "widget/WidgetManager.h"

using namespace Sexy;

#ifdef SEXY_DESKTOP_DISPLAY_MODES
namespace
{
DisplayMode GetSDLDisplayMode(SDL_Window* theWindow)
{
	const SDL_WindowFlags aFlags = SDL_GetWindowFlags(theWindow);
	if (aFlags & SDL_WINDOW_FULLSCREEN)
		return SDL_GetWindowFullscreenMode(theWindow) ? DisplayMode::ExclusiveFullscreen : DisplayMode::BorderlessFullscreen;
#ifdef _WIN32
	// A queued LEAVE_FULLSCREEN can arrive after the borderless window is already in place.
	if (aFlags & SDL_WINDOW_BORDERLESS)
		return DisplayMode::BorderlessFullscreen;
#endif
	return DisplayMode::Windowed;
}

bool IsWindowPositionVisible(const SDL_Point& thePosition)
{
	int aCount = 0;
	SDL_DisplayID* aDisplays = SDL_GetDisplays(&aCount);
	bool aVisible = false;
	for (int i = 0; i < aCount && !aVisible; ++i)
	{
		SDL_Rect aDisplayBounds{};
		aVisible = SDL_GetDisplayBounds(aDisplays[i], &aDisplayBounds) &&
			SDL_PointInRect(&thePosition, &aDisplayBounds);
	}
	SDL_free(aDisplays);
	return aVisible;
}
}

void SexyAppBase::SaveWindowBounds()
{
	SDL_Window* aWindow = mWindow.get();
	const SDL_WindowFlags aFlags = SDL_GetWindowFlags(aWindow);
	if (aFlags & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MINIMIZED))
		return;

	mSavedWindowBounds.maximized = (aFlags & SDL_WINDOW_MAXIMIZED) != 0;
	if (mSavedWindowBounds.maximized && mSavedWindowBounds.valid)
		return;

	SDL_Rect aBounds{};
	if (SDL_GetWindowPosition(aWindow, &aBounds.x, &aBounds.y) &&
		SDL_GetWindowSize(aWindow, &aBounds.w, &aBounds.h) && aBounds.w > 0 && aBounds.h > 0)
	{
		mSavedWindowBounds = {true, aBounds.x, aBounds.y, aBounds.w, aBounds.h, mSavedWindowBounds.maximized};
		if (!mRecordingDemoBuffer && !mPlayingDemoBuffer)
		{
			mWindowedWidth = aBounds.w;
			mWindowedHeight = aBounds.h;
		}
	}
}

void SexyAppBase::RestoreWindowBounds()
{
	const auto& aBounds = mSavedWindowBounds;
	if (!aBounds.valid)
		return;

	SDL_Window* aWindow = mWindow.get();
#ifdef _WIN32
	// SDL already restores a maximized window when leaving fullscreen.
	// Restoring and maximizing again would expose an intermediate size.
	if (aBounds.maximized && (SDL_GetWindowFlags(aWindow) & SDL_WINDOW_MAXIMIZED))
		return;
#endif
	if (SDL_GetWindowFlags(aWindow) & (SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED))
	{
		if (!SDL_RestoreWindow(aWindow) || !SDL_SyncWindow(aWindow))
		{
			LogErrorLn("Could not restore the SDL window: {}", SDL_GetError());
			return;
		}
	}

	const bool aVisible = IsWindowPositionVisible({aBounds.x, aBounds.y});
	if (!SDL_SetWindowSize(aWindow, aBounds.w, aBounds.h))
		LogErrorLn("Could not restore the SDL window size: {}", SDL_GetError());
	if (!SDL_SetWindowPosition(aWindow, aVisible ? aBounds.x : SDL_WINDOWPOS_CENTERED,
		aVisible ? aBounds.y : SDL_WINDOWPOS_CENTERED))
		LogErrorLn("Could not restore the SDL window position: {}", SDL_GetError());
	if (aBounds.maximized && (!SDL_SyncWindow(aWindow) || !SDL_MaximizeWindow(aWindow)))
		LogErrorLn("Could not maximize the SDL window: {}", SDL_GetError());
}

bool SexyAppBase::ApplyDisplayMode(DisplayMode theMode)
{
	SDL_Window* aWindow = mWindow.get();
	SDL_ClearError();
#ifdef _WIN32
	if (theMode == DisplayMode::BorderlessFullscreen)
	{
		// Keep DWM compositing the GL window by extending it one row past the display.
		if ((SDL_GetWindowFlags(aWindow) & SDL_WINDOW_FULLSCREEN) &&
			(!SDL_SetWindowFullscreen(aWindow, false) || !SDL_SyncWindow(aWindow)))
			return false;

		SDL_Rect aBounds{};
		if (!SDL_GetDisplayBounds(SDL_GetDisplayForWindow(aWindow), &aBounds))
			return false;
		if ((SDL_GetWindowFlags(aWindow) & (SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED)) &&
			!SDL_RestoreWindow(aWindow))
			return false;
		if (!SDL_SetWindowBordered(aWindow, false) || !SDL_SetWindowResizable(aWindow, false) ||
			!SDL_SetWindowPosition(aWindow, aBounds.x, aBounds.y) ||
			!SDL_SetWindowSize(aWindow, aBounds.w, aBounds.h + 1) ||
			((SDL_GetWindowFlags(aWindow) & SDL_WINDOW_HIDDEN) && !SDL_ShowWindow(aWindow)))
			return false;
		return true;
	}
	const SDL_WindowFlags aFlags = SDL_GetWindowFlags(aWindow);
	if (!(aFlags & SDL_WINDOW_FULLSCREEN) && ((aFlags & SDL_WINDOW_BORDERLESS) || !(aFlags & SDL_WINDOW_RESIZABLE)))
	{
		if (!SDL_SetWindowBordered(aWindow, true) || !SDL_SetWindowResizable(aWindow, true))
			return false;
	}
	if (theMode == DisplayMode::Windowed && !(aFlags & SDL_WINDOW_FULLSCREEN))
		return !(aFlags & SDL_WINDOW_HIDDEN) || SDL_ShowWindow(aWindow);
#endif
	if (theMode == DisplayMode::ExclusiveFullscreen)
	{
		SDL_DisplayID aDisplay = SDL_GetDisplayForWindow(aWindow);
		if (!aDisplay)
			aDisplay = SDL_GetPrimaryDisplay();
		const SDL_DisplayMode* aDesktop = SDL_GetDesktopDisplayMode(aDisplay);
		SDL_DisplayMode aClosest{};
		if (!aDesktop || !SDL_GetClosestFullscreenDisplayMode(aDisplay, aDesktop->w, aDesktop->h,
			aDesktop->refresh_rate, true, &aClosest))
			return false;
		if (aClosest.w != aDesktop->w || aClosest.h != aDesktop->h || aClosest.pixel_density < aDesktop->pixel_density)
			return SDL_SetError("No exclusive fullscreen mode at the desktop resolution");
		if (!SDL_SetWindowFullscreenMode(aWindow, &aClosest))
			return false;
	}
	else if (theMode == DisplayMode::BorderlessFullscreen && !SDL_SetWindowFullscreenMode(aWindow, nullptr))
	{
		return false;
	}

	// SDL queues fullscreen requests while hidden and applies them when the window is shown.
	if (!SDL_SetWindowFullscreen(aWindow, theMode != DisplayMode::Windowed) ||
		((SDL_GetWindowFlags(aWindow) & SDL_WINDOW_HIDDEN) && !SDL_ShowWindow(aWindow)) ||
		!SDL_SyncWindow(aWindow))
		return false;

	if (GetSDLDisplayMode(aWindow) != theMode)
	{
		if (*SDL_GetError() == '\0')
			SDL_SetError("The window system did not apply the requested display mode");
		return false;
	}
	return true;
}

void SexyAppBase::SetDisplayMode(DisplayMode theMode)
{
	if (!mWindow || (mForceFullscreen && theMode == DisplayMode::Windowed && mInitialized))
		return;

	const bool aStarting = (SDL_GetWindowFlags(mWindow.get()) & SDL_WINDOW_HIDDEN) != 0;
	if (mForceFullscreen && theMode == DisplayMode::Windowed)
		theMode = mLastFullscreenMode;
	const DisplayMode aPreviousMode = GetSDLDisplayMode(mWindow.get());
	if (!aStarting && theMode == mDisplayMode && theMode == aPreviousMode)
	{
		EnforceCursor();
		return;
	}

	if (aPreviousMode == DisplayMode::Windowed)
		SaveWindowBounds();

	bool aRestoreBounds = aPreviousMode != DisplayMode::Windowed;
	if (!ApplyDisplayMode(theMode))
	{
		LogErrorLn("Could not set SDL display mode {}: {}", static_cast<int>(theMode), SDL_GetError());
		const bool aFallback = theMode == DisplayMode::ExclusiveFullscreen &&
			ApplyDisplayMode(DisplayMode::BorderlessFullscreen);
		if (theMode == DisplayMode::ExclusiveFullscreen && !aFallback)
			LogErrorLn("Could not fall back to borderless fullscreen: {}", SDL_GetError());
#ifdef _WIN32
		// A failed style/geometry change can leave even a visible window partially resized.
		const bool aRecoverWindow = !aFallback;
		aRestoreBounds |= aRecoverWindow;
#else
		const bool aRecoverWindow = (SDL_GetWindowFlags(mWindow.get()) & SDL_WINDOW_HIDDEN) != 0;
#endif
		if (aRecoverWindow && !ApplyDisplayMode(DisplayMode::Windowed))
			LogErrorLn("Could not restore the SDL window: {}", SDL_GetError());
	}

	const DisplayMode anActualMode = GetSDLDisplayMode(mWindow.get());
	if (anActualMode == DisplayMode::Windowed && aRestoreBounds)
		RestoreWindowBounds();
	const bool aStartupFallback = aStarting && anActualMode != mDisplayMode && !mForceFullscreen;
	CommitDisplayMode(anActualMode);
	if (aStartupFallback && !mRecordingDemoBuffer && !mPlayingDemoBuffer)
		SaveDisplayMode();
}

void SexyAppBase::CommitDisplayMode(DisplayMode theMode)
{
	mDisplayMode = theMode;
	mIsWindowed = mDisplayMode == DisplayMode::Windowed;
	if (!mIsWindowed)
		mLastFullscreenMode = mDisplayMode;
	DisplayModeChanged();
	EnforceCursor();
#ifdef _WIN32
	// Present at the new size before saving settings or waiting for queued resize events.
	if (mInitialized && mGLInterface && !mIsDrawing && !mShutdown &&
		!(SDL_GetWindowFlags(mWindow.get()) & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED)))
	{
		mGLInterface->UpdateViewport();
		mWidgetManager->Resize(mScreenBounds, mGLInterface->mPresentationRect);
		mWidgetManager->MarkAllDirty();
		mNextDrawTick = SDL_GetTicks();
		DrawDirtyStuff();
	}
#endif
	if (mInitialized && !mRecordingDemoBuffer && !mPlayingDemoBuffer)
		SaveDisplayMode();
}

void SexyAppBase::SyncDisplayMode()
{
	SDL_Window* aWindow = mWindow.get();
	if (SDL_GetWindowFlags(aWindow) & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED))
		return;

	const DisplayMode anActualMode = GetSDLDisplayMode(aWindow);
	if (anActualMode != mDisplayMode)
	{
		if (anActualMode == DisplayMode::Windowed)
			RestoreWindowBounds();
		CommitDisplayMode(anActualMode);
	}
}
#endif

void SexyAppBase::MakeWindow()
{
	if (mWindow)
	{
#ifdef SEXY_DESKTOP_DISPLAY_MODES
		SetDisplayMode(mDisplayMode);
#else
		SDL_SetWindowFullscreen(mWindow.get(), !mIsWindowed);
#endif
	}
	else
	{
		// For Wayland's icon support on the game window
		SDL_SetHint(SDL_HINT_APP_ID, "io.github.wszqkzqk.pvz-portable");
#ifdef SEXY_DESKTOP_DISPLAY_MODES
		SDL_SetHint(SDL_HINT_VIDEO_MINIMIZE_ON_FOCUS_LOSS, "auto");
#ifdef _WIN32
		// SDL's Win32 backend reads this at creation to avoid SWP_NOCOPYBITS on resize.
		SDL_SetHint("SDL_WINDOW_RETAIN_CONTENT", "1");
#endif
#endif

#if (defined(__ANDROID__) && !defined(__TERMUX__)) || defined(__IPHONEOS__)
		SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
#endif

		if (!SDL_Init(SDL_INIT_VIDEO))
		{
			Sexy::LogErrorLn("Failed to initialize SDL video: {}", SDL_GetError());
			return;
		}

		SDL_WindowFlags winFlags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE
			| SDL_WINDOW_HIGH_PIXEL_DENSITY;
#ifdef SEXY_DESKTOP_DISPLAY_MODES
		winFlags |= SDL_WINDOW_HIDDEN;
#else
		if (!mIsWindowed)
			winFlags |= SDL_WINDOW_FULLSCREEN;
#endif

		int aWindowWidth = mWidth;
		int aWindowHeight = mHeight;
#if !defined(__ANDROID__) && !defined(__IPHONEOS__)
		SDL_Rect aDefaultWorkArea{};
		bool aCenterDefaultWindow = false;
#endif
		if (mWindowedWidth > 0 && mWindowedHeight > 0)
		{
			SDL_Rect aWorkArea{};
			if (SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &aWorkArea) && aWorkArea.w > 0 && aWorkArea.h > 0)
			{
				aWindowWidth = std::min(mWindowedWidth, aWorkArea.w);
				aWindowHeight = std::min(mWindowedHeight, aWorkArea.h);
			}
		}
#if !defined(__ANDROID__) && !defined(__IPHONEOS__)
#ifdef SEXY_DESKTOP_DISPLAY_MODES
		else
#else
		else if (mIsWindowed)
#endif
		{
			aWindowWidth = 1280;
			aWindowHeight = 720;

			float aMouseX = 0;
			float aMouseY = 0;
			SDL_GetGlobalMouseState(&aMouseX, &aMouseY);
			const SDL_Point aMousePosition{static_cast<int>(aMouseX), static_cast<int>(aMouseY)};
			SDL_DisplayID aDisplay = SDL_GetDisplayForPoint(&aMousePosition);
			if (!aDisplay)
				aDisplay = SDL_GetPrimaryDisplay();

			aCenterDefaultWindow = SDL_GetDisplayUsableBounds(aDisplay, &aDefaultWorkArea)
				&& aDefaultWorkArea.w > 0 && aDefaultWorkArea.h > 0;
			if (aCenterDefaultWindow && (aWindowWidth > aDefaultWorkArea.w * 90LL / 100
				|| aWindowHeight > aDefaultWorkArea.h * 90LL / 100))
			{
				constexpr int aWidthRatio = 16;
				constexpr int aHeightRatio = 9;
				const auto aScale = std::max(1LL, std::min(aDefaultWorkArea.w * 85LL / (100 * aWidthRatio),
					aDefaultWorkArea.h * 85LL / (100 * aHeightRatio)));
				aWindowWidth = static_cast<int>(aScale * aWidthRatio);
				aWindowHeight = static_cast<int>(aScale * aHeightRatio);
			}
		}
#endif

		// Try OpenGL ES 2.0 first (Linux, most Windows drivers, ANGLE, etc.)
		SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
		SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
		SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);

		SDLWindowPtr window(SDL_CreateWindow(mTitle.c_str(), aWindowWidth, aWindowHeight, winFlags), &SDL_DestroyWindow);
		SDLGLContextPtr context(nullptr, &SDL_GL_DestroyContext);

		if (window)
			context.reset(SDL_GL_CreateContext(window.get()));

#if defined(__ANDROID__) || defined(__IPHONEOS__)
		// EGL/EAGL surface may be transiently unavailable on mobile
		for (int retry = 0; !context && window && retry < 20; retry++)
		{
			SDL_Delay(100);
			SDL_PumpEvents();
			context.reset(SDL_GL_CreateContext(window.get()));
		}
		if (!context)
		{
			Sexy::LogErrorLn("Failed to create OpenGL ES context: {}", SDL_GetError());
			return;
		}
#else
		// Fallback: desktop GL 2.1 compatibility (macOS, old Windows drivers, etc.)
		if (!context)
		{
			window.reset();

			SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY);
			SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
			SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);

			window.reset(SDL_CreateWindow(mTitle.c_str(), aWindowWidth, aWindowHeight, winFlags));

			if (window)
				context.reset(SDL_GL_CreateContext(window.get()));

			if (!context)
			{
				Sexy::LogErrorLn("Failed to create any OpenGL context: {}", SDL_GetError());
				return;
			}

			gDesktopGLFallback = true;
		}

		if (aCenterDefaultWindow)
		{
			SDL_SetWindowPosition(window.get(), aDefaultWorkArea.x + (aDefaultWorkArea.w - aWindowWidth) / 2,
				aDefaultWorkArea.y + (aDefaultWorkArea.h - aWindowHeight) / 2);
		}
#endif

		SDL_GL_SetSwapInterval(1);

		mWindow = std::move(window);
		mContext = std::move(context);
#ifdef SEXY_DESKTOP_DISPLAY_MODES
		SetDisplayMode(mDisplayMode);
#endif
	}

	if (mGLInterface == nullptr)
	{
		mGLInterface = std::make_unique<GLInterface>(this);
		if (!InitGLInterface())
		{
			mGLInterface = nullptr;
			return;
		}
	}

	bool isActive = mActive;
	mActive = !!(SDL_GetWindowFlags(mWindow.get()) & SDL_WINDOW_INPUT_FOCUS);

	mPhysMinimized = false;
	if (mMinimized)
	{
		if (mMuteOnLostFocus)
			Unmute(true);

		mMinimized = false;
		isActive = mActive; // set this here so we don't call RehupFocus again.
		RehupFocus();
	}

	if (isActive != mActive)
		RehupFocus();

	ReInitImages();

	mWidgetManager->mImage = mGLInterface->GetScreenImage();
	mWidgetManager->MarkAllDirty();

	mGLInterface->UpdateViewport();
	mWidgetManager->Resize(mScreenBounds, mGLInterface->mPresentationRect);
}
