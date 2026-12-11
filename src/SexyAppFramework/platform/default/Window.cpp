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

void SexyAppBase::MakeWindow()
{
	if (mWindow)
	{
		SDL_SetWindowFullscreen(mWindow.get(), !mIsWindowed);
	}
	else
	{
		// For Wayland's icon support on the game window
		SDL_SetHint(SDL_HINT_APP_ID, "io.github.wszqkzqk.pvz-portable");

#if (defined(__ANDROID__) && !defined(__TERMUX__)) || defined(__IPHONEOS__)
		SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
#endif

		if (!SDL_Init(SDL_INIT_VIDEO))
		{
			Sexy::LogErrorLn("Failed to initialize SDL video: {}", SDL_GetError());
			return;
		}

		SDL_WindowFlags winFlags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE
			| SDL_WINDOW_HIGH_PIXEL_DENSITY | (!mIsWindowed ? SDL_WINDOW_FULLSCREEN : 0);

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
		else if (mIsWindowed)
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
