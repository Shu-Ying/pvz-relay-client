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

#define GLAD_GLES2_IMPLEMENTATION
#include "graphics/GLPlatform.h"

#include <SDL3/SDL.h>

#include "graphics/GLInterface.h"
#include "graphics/GLImage.h"
#include "graphics/Graphics.h"
#include "graphics/MemoryImage.h"
#include "misc/PerfProbe.h"
#include "SexyAppBase.h"
#include "GameConstants.h"
#include "widget/WidgetManager.h"

void ReanimatorBeginRenderFrame();
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <optional>
#include <span>
#include <vector>

constexpr const int MAX_VERTICES = 65536;
constexpr const int MAX_QUADS = MAX_VERTICES / 4;
constexpr const int MAX_QUAD_INDICES = MAX_QUADS * 6;

#ifndef GL_FRAMEBUFFER_SRGB
#define GL_FRAMEBUFFER_SRGB 0x8DB9 // Not in GLES 2.0 headers, but needed to disable sRGB on Windows.
#endif

using namespace Sexy;

bool gDesktopGLFallback = false;

static inline uint32_t ArgbToRgba(uint32_t argb) noexcept
{
	uint32_t abgr = (argb & 0xFF00FF00u)
					| ((argb >> 16) & 0x000000FFu)
					| ((argb << 16) & 0x00FF0000u);
	return ToLE32(abgr);
}

static inline uint32_t RgbaToArgb(uint32_t rgba) noexcept
{
	uint32_t abgr = FromLE32(rgba);
	return (abgr & 0xFF00FF00u)
		| ((abgr >> 16) & 0x000000FFu)
		| ((abgr << 16) & 0x00FF0000u);
}

static inline uint32_t VertexColor(uint32_t triVertexColor, uint32_t fallback) noexcept
{
	return triVertexColor ? ArgbToRgba(triVertexColor) : fallback;
}

static inline uint32_t GetColorFromTriVertex(const TriVertex& v, uint32_t c) noexcept { return VertexColor(v.color, c); }

static int gMinTextureWidth;
static int gMinTextureHeight;
static int gMaxTextureWidth;
static int gMaxTextureHeight;
static int gSupportedPixelFormats;
static bool gTextureSizeMustBePow2;
static int MAX_TEXTURE_SIZE;
static bool gLinearFilter = false;
static bool gPoolCapture = false;
static bool gSharpenTextures = false;

enum class GfxBatchKind : uint8_t
{
	None = 0,
	IndexedQuads,
	Triangles,
	Lines,
	LineStrip,
	TriangleStrip,
	TriangleFan,
};

enum class GfxFlushReason : uint8_t
{
	FrameStart = 0,
	ExplicitFlush,
	BufferFull,
};

static std::vector<GLVertex> gVertices;
static int gNumVertices;
static int gPrimitiveStart;
static GfxBatchKind gBatchKind = GfxBatchKind::None;
static GfxFlushReason gLastFlushReason = GfxFlushReason::FrameStart;
static GLuint gProgram;
static GLuint gVbo;
static GLuint gQuadIndexBuffer;
static GLint gUfViewProjMtx, gUfTexture, gUfUseTexture, gUfMixedBlend;
static GLint gUfSharpenTexel;
static bool gHighpFragSupported = true;
static constexpr float kSentinelUvBounds[4] = { -1e5f, -1e5f, 1e5f, 1e5f };

struct GfxDrawState
{
	GLuint texture = 0;
	GLenum blendSrc = GL_SRC_ALPHA;
	GLenum blendDst = GL_ONE_MINUS_SRC_ALPHA;
	GLint filter = GL_NEAREST;
	GLint useTexture = 0;
	GLint mixedBlend = 0;
	float sharpenTexel[2] = {};
	std::optional<Rect> scissor;
};

struct GfxDrawCommand
{
	GfxBatchKind kind;
	GLenum mode;
	GLint first;
	GLsizei count;
	GfxDrawState state;
};

static GfxDrawState gDrawState, gAppliedState;
static float gDrawOpacity = 1.0f;

static uint32_t ApplyDrawOpacity(uint32_t theColor)
{
	const uint32_t aColor = FromLE32(theColor);
	const auto anAlpha = static_cast<uint32_t>(std::lround((aColor >> 24) * gDrawOpacity));
	return ToLE32((aColor & 0x00FFFFFFu) | (anAlpha << 24));
}
static bool gAppliedStateValid = false;
static bool gAppliedTextureValid = false;
static std::vector<GfxDrawCommand> gDrawCommands;

static GLenum GlModeForBatchKind(GfxBatchKind kind) noexcept
{
	switch (kind)
	{
	case GfxBatchKind::IndexedQuads:
	case GfxBatchKind::Triangles:     return GL_TRIANGLES;
	case GfxBatchKind::Lines:         return GL_LINES;
	case GfxBatchKind::LineStrip:     return GL_LINE_STRIP;
	case GfxBatchKind::TriangleStrip: return GL_TRIANGLE_STRIP;
	case GfxBatchKind::TriangleFan:   return GL_TRIANGLE_FAN;
	default:                          return GL_TRIANGLES;
	}
}

static bool IsMergeableBatchKind(GfxBatchKind kind) noexcept
{
	return kind == GfxBatchKind::IndexedQuads || kind == GfxBatchKind::Triangles || kind == GfxBatchKind::Lines;
}

static void GfxSubmit(GfxFlushReason reason = GfxFlushReason::ExplicitFlush);

static void GfxBegin(GfxBatchKind kind)
{
	if (gBatchKind != GfxBatchKind::None) return;
	if (kind == GfxBatchKind::IndexedQuads)
	{
		int pad = (4 - (gNumVertices & 3)) & 3;
		if (gNumVertices + pad + 4 > MAX_VERTICES)
		{
			GfxSubmit(GfxFlushReason::BufferFull);
			pad = 0;
		}
		if (pad > 0)
		{
			memset(gVertices.data() + gNumVertices, 0, sizeof(GLVertex) * pad);
			gNumVertices += pad;
		}
	}
	gBatchKind = kind;
	gPrimitiveStart = gNumVertices;
}

static void SetBlendFunc(GLenum theSrc, GLenum theDst)
{
	gDrawState.blendSrc = theSrc;
	gDrawState.blendDst = theDst;
}

static void SetMixedBlendMode(bool theEnabled)
{
	gDrawState.mixedBlend = theEnabled ? 1 : 0;
}

static void GfxApplyState(const GfxDrawState& state)
{
	if (!gAppliedStateValid || gAppliedState.scissor != state.scissor)
	{
		if (state.scissor)
		{
			const Rect& aClip = *state.scissor;
			glEnable(GL_SCISSOR_TEST);
			glScissor(aClip.mX, aClip.mY, aClip.mWidth, aClip.mHeight);
		}
		else
			glDisable(GL_SCISSOR_TEST);
		PVZ_PERF_COUNT(glScissorChanges, 1);
		gAppliedState.scissor = state.scissor;
	}
	if (!gAppliedStateValid || gAppliedState.blendSrc != state.blendSrc || gAppliedState.blendDst != state.blendDst)
	{
		if (gPoolCapture)
			glBlendFuncSeparate(state.blendSrc, state.blendDst, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
		else
			glBlendFunc(state.blendSrc, state.blendDst);
		PVZ_PERF_COUNT(glBlendChanges, 1);
	}
	if (!gAppliedStateValid || gAppliedState.useTexture != state.useTexture)
		glUniform1i(gUfUseTexture, state.useTexture);
	if (!gAppliedStateValid || gAppliedState.mixedBlend != state.mixedBlend)
		glUniform1i(gUfMixedBlend, state.mixedBlend);

	if (state.useTexture)
	{
		bool aTextureChanged = !gAppliedTextureValid || gAppliedState.texture != state.texture;
		if (aTextureChanged)
		{
			glBindTexture(GL_TEXTURE_2D, state.texture);
			PVZ_PERF_COUNT(glTexBinds, 1);
		}
		if (aTextureChanged || gAppliedState.filter != state.filter)
		{
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, state.filter);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, state.filter);
		}
		if (!gAppliedTextureValid || memcmp(gAppliedState.sharpenTexel, state.sharpenTexel, sizeof(state.sharpenTexel)) != 0)
			glUniform2fv(gUfSharpenTexel, 1, state.sharpenTexel);
		memcpy(gAppliedState.sharpenTexel, state.sharpenTexel, sizeof(state.sharpenTexel));
		gAppliedState.texture = state.texture;
		gAppliedState.filter = state.filter;
		gAppliedTextureValid = true;
	}
	gAppliedState.blendSrc = state.blendSrc;
	gAppliedState.blendDst = state.blendDst;
	gAppliedState.useTexture = state.useTexture;
	gAppliedState.mixedBlend = state.mixedBlend;
	gAppliedStateValid = true;
}

static void GfxSubmit(GfxFlushReason reason)
{
	if (gDrawCommands.empty())
	{
		if (reason == GfxFlushReason::FrameStart)
			gLastFlushReason = GfxFlushReason::FrameStart;
		return;
	}

	glBindBuffer(GL_ARRAY_BUFFER, gVbo);
	glBufferData(GL_ARRAY_BUFFER, sizeof(GLVertex) * gNumVertices, gVertices.data(), GL_DYNAMIC_DRAW);
	if (gQuadIndexBuffer != 0)
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gQuadIndexBuffer);
	glActiveTexture(GL_TEXTURE0);
	for (const auto& command : gDrawCommands)
	{
		GfxApplyState(command.state);
		if (command.kind == GfxBatchKind::IndexedQuads)
		{
			const GLsizei aQuadCount = command.count / 4;
			const uintptr_t aIndexOffset = static_cast<uintptr_t>(command.first / 4) * 6u * sizeof(uint16_t);
			glDrawElements(GL_TRIANGLES, aQuadCount * 6, GL_UNSIGNED_SHORT, reinterpret_cast<const void*>(aIndexOffset));
		}
		else
		{
			glDrawArrays(command.mode, command.first, command.count);
		}
		PVZ_PERF_COUNT(glDrawCalls, 1);
		PVZ_PERF_COUNT(glVertices, command.count);
	}
	gDrawCommands.clear();
	gNumVertices = 0;
	gLastFlushReason = reason;
}

static void GfxEnd()
{
	if (gBatchKind == GfxBatchKind::None) return;
	const GfxBatchKind aKind = gBatchKind;
	const int aCount = gNumVertices - gPrimitiveStart;
	gBatchKind = GfxBatchKind::None;
	if (aCount <= 0) return;

	PVZ_PERF_COUNT(cmdLogicalSubmitted, 1);

	if (gDrawCommands.empty())
	{
		if (gLastFlushReason == GfxFlushReason::BufferFull)
			PVZ_PERF_COUNT(breakBufferFull, 1);
		else if (gLastFlushReason == GfxFlushReason::ExplicitFlush)
			PVZ_PERF_COUNT(breakExplicitFlush, 1);
		gDrawCommands.push_back({aKind, GlModeForBatchKind(aKind), gPrimitiveStart, aCount, gDrawState});
		return;
	}

	auto& prev = gDrawCommands.back();
	const bool aPrimContiguous = IsMergeableBatchKind(aKind) && prev.kind == aKind &&
		(prev.first + prev.count == gPrimitiveStart) &&
		(aKind != GfxBatchKind::IndexedQuads || ((gPrimitiveStart & 3) == 0 && (aCount & 3) == 0));
	if (!aPrimContiguous)
	{
		PVZ_PERF_COUNT(breakPrimMode, 1);
	}
	else if (prev.state.scissor != gDrawState.scissor)
	{
		PVZ_PERF_COUNT(breakScissor, 1);
	}
	else if (prev.state.mixedBlend != gDrawState.mixedBlend ||
		prev.state.blendSrc != gDrawState.blendSrc ||
		prev.state.blendDst != gDrawState.blendDst)
	{
		PVZ_PERF_COUNT(breakBlend, 1);
	}
	else if (prev.state.useTexture != gDrawState.useTexture ||
		(gDrawState.useTexture != 0 && prev.state.texture != gDrawState.texture))
	{
		PVZ_PERF_COUNT(breakTex, 1);
	}
	else if (gDrawState.useTexture != 0 &&
		(prev.state.filter != gDrawState.filter ||
		 prev.state.sharpenTexel[0] != gDrawState.sharpenTexel[0] ||
		 prev.state.sharpenTexel[1] != gDrawState.sharpenTexel[1]))
	{
		PVZ_PERF_COUNT(breakSamplerSharpen, 1);
	}
	else if (PVZ_PERF_MERGE_ENABLED())
	{
		prev.count += aCount;
		PVZ_PERF_COUNT(cmdMerged, 1);
		return;
	}

	gDrawCommands.push_back({aKind, GlModeForBatchKind(aKind), gPrimitiveStart, aCount, gDrawState});
}

static void GfxFlush(GfxFlushReason reason = GfxFlushReason::ExplicitFlush)
{
	GfxEnd();
	GfxSubmit(reason);
}

static void GfxEnsureSpace(int theAdditional)
{
	if (gBatchKind == GfxBatchKind::None || gNumVertices + theAdditional <= MAX_VERTICES) return;
	GfxBatchKind oldKind = gBatchKind;
	GfxEnd();
	GfxSubmit(GfxFlushReason::BufferFull);
	GfxBegin(oldKind);
}

static void GfxAddVertices(const GLVertex *arr, int arrCount)
{
	if (gBatchKind == GfxBatchKind::None) return;
	if (arrCount <= 0) return;

	GfxEnsureSpace(arrCount);
	if (arrCount > MAX_VERTICES)
		gVertices.resize(arrCount);
	GLVertex* aDest = gVertices.data() + gNumVertices;
	memcpy(aDest, arr, sizeof(GLVertex) * arrCount);
	if (gDrawOpacity != 1.0f)
		for (int i = 0; i < arrCount; ++i)
			aDest[i].color = ApplyDrawOpacity(aDest[i].color);
	gNumVertices += arrCount;
}

static void GfxAddVertices(VertexList &arr)
{
	GfxAddVertices(arr.mVerts, (int)arr.size());
}

static void GfxAddVertices(const TriVertex arr[][3], int arrCount, unsigned int theColor,
						   float tx, float ty, float uScale, float vScale,
						   const uint8_t* theDrawModes = nullptr,
						   float uOffset = 0.0f, float vOffset = 0.0f,
						   const float* uvBounds = kSentinelUvBounds)
{
	if (gBatchKind == GfxBatchKind::None) return;
	if (arrCount <= 0) return;

	GfxEnsureSpace(arrCount * 3);
	if (arrCount * 3 > MAX_VERTICES)
		gVertices.resize(arrCount * 3);

	const float* b = uvBounds ? uvBounds : kSentinelUvBounds;
	GLVertex* dst = gVertices.data() + gNumVertices;
	for (int tri = 0; tri < arrCount; tri++)
	{
		const TriVertex* v = arr[tri];
		for (int i = 0; i < 3; i++)
		{
			dst[i].sx    = v[i].x + tx;
			dst[i].sy    = v[i].y + ty;
			dst[i].sz    = theDrawModes != nullptr && theDrawModes[tri] == Graphics::DRAWMODE_ADDITIVE ? 1.0f : 0.0f;
			const uint32_t aColor = GetColorFromTriVertex(v[i], theColor);
			dst[i].color = gDrawOpacity == 1.0f ? aColor : ApplyDrawOpacity(aColor);
			dst[i].tu    = uOffset + v[i].u * uScale;
			dst[i].tv    = vOffset + v[i].v * vScale;
			dst[i].uMin  = b[0];
			dst[i].vMin  = b[1];
			dst[i].uMax  = b[2];
			dst[i].vMax  = b[3];
		}
		dst += 3;
		gNumVertices += 3;
	}
}

static inline bool SameTriVertex(const TriVertex& a, const TriVertex& b) noexcept
{
	return a.x == b.x && a.y == b.y && a.u == b.u && a.v == b.v && a.color == b.color;
}

static bool IsQuadTrianglePairs(const TriVertex arr[][3], int triCount) noexcept
{
	if (triCount < 2 || (triCount & 1) != 0)
		return false;
	for (int i = 0; i < triCount; i += 2)
	{
		if (!SameTriVertex(arr[i][2], arr[i + 1][0]) || !SameTriVertex(arr[i][1], arr[i + 1][1]))
			return false;
	}
	return true;
}

static void GfxBindMainVertexAttribs()
{
	glVertexAttribPointer(0, 3, GL_FLOAT,        GL_FALSE, sizeof(GLVertex), reinterpret_cast<const void*>(offsetof(GLVertex, sx)));
	glEnableVertexAttribArray(0);
	glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE,  sizeof(GLVertex), reinterpret_cast<const void*>(offsetof(GLVertex, color)));
	glEnableVertexAttribArray(1);
	glVertexAttribPointer(2, 2, GL_FLOAT,        GL_FALSE, sizeof(GLVertex), reinterpret_cast<const void*>(offsetof(GLVertex, tu)));
	glEnableVertexAttribArray(2);
	glVertexAttribPointer(3, 4, GL_FLOAT,        GL_FALSE, sizeof(GLVertex), reinterpret_cast<const void*>(offsetof(GLVertex, uMin)));
	glEnableVertexAttribArray(3);
}

// Unified GLSL body; VERT_IN / V2F / FRAG_OUT / TEX2D / UV_PREC macros supplied by GLPlatform.h & shaderCompile.
static constexpr const char *SHADER_CODE = R"DELIMITER(
V2F vec4 v_color;
V2F UV_PREC vec2 v_uv;
V2F UV_PREC vec4 v_uvBounds;
V2F float v_additive;

#ifdef VERTEX
	uniform mat4 u_viewProj;
	VERT_IN vec3 a_position;
	VERT_IN vec4 a_color;
	VERT_IN UV_PREC vec2 a_uv;
	VERT_IN UV_PREC vec4 a_uvBounds;
	void main() {
		v_color = a_color;
		v_uv = a_uv;
		v_uvBounds = a_uvBounds;
		v_additive = a_position.z;
		gl_Position = u_viewProj * vec4(a_position.xy, 0.0, 1.0);
	}
#endif
#ifdef FRAGMENT
	uniform sampler2D u_texture;
	uniform int u_useTexture;
	uniform int u_mixedBlend;
	uniform vec2 u_sharpenTexel;

	vec4 SampleBounded(UV_PREC vec2 uv) {
		return TEX2D(u_texture, clamp(uv, v_uvBounds.xy, v_uvBounds.zw));
	}

	vec4 Sharpen(UV_PREC vec2 uv, vec4 center) {
		vec4 left  = SampleBounded(uv - vec2(u_sharpenTexel.x, 0.0));
		vec4 right = SampleBounded(uv + vec2(u_sharpenTexel.x, 0.0));
		vec4 up    = SampleBounded(uv - vec2(0.0, u_sharpenTexel.y));
		vec4 down  = SampleBounded(uv + vec2(0.0, u_sharpenTexel.y));
		// Only sharpen opaque neighborhoods. Transparent sprite edges keep their original RGB and alpha.
		float opaque = smoothstep(0.75, 1.0, min(center.a, min(min(left.a, right.a), min(up.a, down.a))));
		vec3 low  = min(center.rgb, min(min(left.rgb, right.rgb), min(up.rgb, down.rgb)));
		vec3 high = max(center.rgb, max(max(left.rgb, right.rgb), max(up.rgb, down.rgb)));
		vec3 detail = center.rgb - 0.25 * (left.rgb + right.rgb + up.rgb + down.rgb);
		vec3 gain = 0.24 * opaque * (1.0 - 0.6 * (high - low));
		return vec4(clamp(center.rgb + detail * gain, low, high), center.a);
	}

	void main() {
		vec4 fragColor = v_color;
		if (u_useTexture != 0) {
			UV_PREC vec2 uv = clamp(v_uv, v_uvBounds.xy, v_uvBounds.zw);
			vec4 sampleColor = TEX2D(u_texture, uv);
			if (u_sharpenTexel.x > 0.0)
				sampleColor = Sharpen(uv, sampleColor);
			fragColor = sampleColor * v_color;
		}
		if (u_mixedBlend != 0) {
			// Premultiplied normal uses the source alpha; additive clears it to keep the destination.
			fragColor.rgb *= fragColor.a;
			if (v_additive != 0.0)
				fragColor.a = 0.0;
		}
		FRAG_OUT = fragColor;
	}
#endif
)DELIMITER";

static GLuint shaderCompile(const char *src, uint32_t srcLen, GLenum type)
{
	// GLSL ES 1.00 for native ES contexts (explicit highp for atlas UVs when supported); GLSL 1.20 for desktop GL fallback.
	const char *versionLine = gDesktopGLFallback
		? "#version 120\n#define UV_PREC\n"
		: "#version 100\n#ifdef GL_FRAGMENT_PRECISION_HIGH\n#define UV_PREC highp\n#else\n#define UV_PREC mediump\n#endif\nprecision mediump float;\n";
	const char *macros = (type == GL_VERTEX_SHADER)
		? GLSL_VERT_MACROS "#define VERTEX\n"
		: GLSL_FRAG_MACROS "#define FRAGMENT\n";

	const GLchar *strings[3]  = { versionLine, macros, src };
	GLint         lengths[3]  = { (GLint)strlen(versionLine), (GLint)strlen(macros), (GLint)srcLen };

	GLuint shader = glCreateShader(type);
	glShaderSource(shader, 3, strings, lengths);
	glCompileShader(shader);

	GLint ok;
	glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
	if (!ok)
	{
		GLint logLen;
		glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &logLen);
		char *log = (char*)malloc(logLen);
		glGetShaderInfoLog(shader, logLen, &logLen, log);
		Sexy::LogInfoLn("Shader error: {}\n{}{}{}", log, strings[0], strings[1], strings[2]);
		free(log);
		glDeleteShader(shader);
		return 0;
	}
	return shader;
}

static GLuint shaderLoad(const char *src)
{
	GLuint vert = shaderCompile(src, strlen(src), GL_VERTEX_SHADER);
	GLuint frag = shaderCompile(src, strlen(src), GL_FRAGMENT_SHADER);
	if (vert == 0 || frag == 0)
	{
		if (vert != 0)
			glDeleteShader(vert);
		if (frag != 0)
			glDeleteShader(frag);
		return 0;
	}

	GLuint prog = glCreateProgram();
	glAttachShader(prog, vert);
	glAttachShader(prog, frag);

	const char *attribs[] = { "a_position", "a_color", "a_uv", "a_uvBounds" };
	for (int i = 0; i < 4; i++)
		glBindAttribLocation(prog, i, attribs[i]);

	glLinkProgram(prog);
	glDeleteShader(vert);
	glDeleteShader(frag);
	GLint linked = GL_FALSE;
	glGetProgramiv(prog, GL_LINK_STATUS, &linked);
	if (linked == GL_FALSE)
	{
		GLchar log[512] = {};
		glGetProgramInfoLog(prog, sizeof(log), nullptr, log);
		Sexy::LogInfoLn("Shader link error: {}", log);
		glDeleteProgram(prog);
		return 0;
	}
	return prog;
}

constexpr int WideBlurSize = 128;
static constexpr char WIDE_BACKDROP_SHADER[] = R"GLSL(
#ifdef GL_ES
precision mediump float;
#endif
V2F vec2 v_uv;
V2F vec2 v_edge;

#ifdef VERTEX
VERT_IN vec3 a_position;
VERT_IN vec4 a_color;
VERT_IN vec2 a_uv;
void main()
{
	gl_Position = vec4(a_position.xy, 0.0, 1.0);
	v_uv = a_uv;
	v_edge = vec2(a_position.z, a_color.r);
}
#endif

#ifdef FRAGMENT
uniform sampler2D u_texture;
uniform int u_pass;
uniform vec2 u_step;
void main()
{
	if (u_pass == 0) {
		vec3 sum = TEX2D(u_texture, v_uv + u_step).rgb
			+ TEX2D(u_texture, v_uv - u_step).rgb
			+ TEX2D(u_texture, v_uv + vec2(u_step.x, -u_step.y)).rgb
			+ TEX2D(u_texture, v_uv + vec2(-u_step.x, u_step.y)).rgb;
		FRAG_OUT = vec4(0.25 * sum, 1.0);
	} else if (u_pass == 1) {
		vec3 sum = 0.227027 * TEX2D(u_texture, v_uv).rgb;
		sum += 0.194595 * (TEX2D(u_texture, v_uv - u_step).rgb + TEX2D(u_texture, v_uv + u_step).rgb);
		sum += 0.121622 * (TEX2D(u_texture, v_uv - 2.0 * u_step).rgb + TEX2D(u_texture, v_uv + 2.0 * u_step).rgb);
		sum += 0.054054 * (TEX2D(u_texture, v_uv - 3.0 * u_step).rgb + TEX2D(u_texture, v_uv + 3.0 * u_step).rgb);
		sum += 0.016216 * (TEX2D(u_texture, v_uv - 4.0 * u_step).rgb + TEX2D(u_texture, v_uv + 4.0 * u_step).rgb);
		FRAG_OUT = vec4(sum, 1.0);
	} else {
		vec3 color = TEX2D(u_texture, v_uv).rgb;
		float gray = dot(color, vec3(0.2126, 0.7152, 0.0722));
		color = mix(color, vec3(gray), 0.12);
		float shade = mix(0.52, 0.30, smoothstep(0.0, 1.0, v_edge.y));
		// Black source-over on the opaque blurred color.
		float shadow = 0.55 * (1.0 - smoothstep(0.0, 28.0, v_edge.x));
		FRAG_OUT = vec4(color * shade * (1.0 - shadow), 1.0);
	}
}
#endif
)GLSL";

// Orthographic projection
static void MakeOrthoMatrix(float l, float r, float b, float t, float n, float f, float* m)
{
	m[0]  = 2.0f / (r - l);  m[1]  = 0;                m[2]  = 0;                 m[3]  = 0;
	m[4]  = 0;                m[5]  = 2.0f / (t - b);   m[6]  = 0;                 m[7]  = 0;
	m[8]  = 0;                m[9]  = 0;                 m[10] = -2.0f / (f - n);   m[11] = 0;
	m[12] = -(r+l)/(r-l);    m[13] = -(t+b)/(t-b);     m[14] = -(f+n)/(f-n);      m[15] = 1;
}

static void CopyImageToTexture8888(MemoryImage *img, int offx, int offy,
	int w, int h, int pitch, int dstH, bool padR, bool padB, bool create)
{
	std::vector<uint32_t> aDst(pitch * dstH);
	uint32_t *dst = aDst.data();

	if (img->mColorTable == nullptr)
	{
		uint32_t *srcRow = (uint32_t*)img->GetBits() + offy * img->GetWidth() + offx;
		uint32_t *dstRow = dst;
		for (int y = 0; y < h; y++)
		{
			uint32_t *s = srcRow, *d = dstRow;
			for (int x = 0; x < w; x++)
				*d++ = ArgbToRgba(*s++);
			if (padR) *d = *(d - 1);
			srcRow += img->GetWidth();
			dstRow += pitch;
		}
	}
	else
	{
		uint8_t  *srcRow = (uint8_t*)img->mColorIndices.get() + offy * img->GetWidth() + offx;
		uint32_t *dstRow = dst;
		uint32_t *pal = (uint32_t*)img->mColorTable.get();
		for (int y = 0; y < h; y++)
		{
			uint8_t *s = srcRow; uint32_t *d = dstRow;
			for (int x = 0; x < w; x++)
				*d++ = ArgbToRgba(pal[*s++]);
			if (padR) *d = *(d - 1);
			srcRow += img->GetWidth();
			dstRow += pitch;
		}
	}

	if (padB)
	{
		uint32_t *lastRow = dst + pitch * (h - 1);
		for (int y = h; y < dstH; y++)
			memcpy(dst + pitch * y, lastRow, pitch * sizeof(uint32_t));
	}

	if (create)
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, pitch, dstH, 0, GL_RGBA, GL_UNSIGNED_BYTE, dst);
	else
		glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, pitch, dstH, GL_RGBA, GL_UNSIGNED_BYTE, dst);
}

static void CopyImageToTexture4444(MemoryImage *img, int offx, int offy,
	int w, int h, int pitch, int dstH, bool padR, bool padB, bool create)
{
	std::vector<uint16_t> aDst(pitch * dstH);
	uint16_t *dst = aDst.data();

	auto argbTo4444 = [](uint32_t p) -> uint16_t {
		return static_cast<uint16_t>(
			((p >> 8)  & 0xF000) | ((p >> 4) & 0x0F00) |
			 (p        & 0x00F0) | ((p >> 28) & 0x000F));
	};

	if (img->mColorTable == nullptr)
	{
		uint32_t *srcRow = (uint32_t*)img->GetBits() + offy * img->GetWidth() + offx;
		uint16_t *dstRow = dst;
		for (int y = 0; y < h; y++)
		{
			uint32_t *s = srcRow; uint16_t *d = dstRow;
			for (int x = 0; x < w; x++)
				*d++ = argbTo4444(*s++);
			if (padR) *d = *(d - 1);
			srcRow += img->GetWidth();
			dstRow += pitch;
		}
	}
	else
	{
		uint8_t  *srcRow = (uint8_t*)img->mColorIndices.get() + offy * img->GetWidth() + offx;
		uint16_t *dstRow = dst;
		uint32_t *pal = (uint32_t*)img->mColorTable.get();
		for (int y = 0; y < h; y++)
		{
			uint8_t *s = srcRow; uint16_t *d = dstRow;
			for (int x = 0; x < w; x++)
				*d++ = argbTo4444(pal[*s++]);
			if (padR) *d = *(d - 1);
			srcRow += img->GetWidth();
			dstRow += pitch;
		}
	}

	if (padB)
	{
		uint16_t *lastRow = dst + pitch * (h - 1);
		for (int y = h; y < dstH; y++)
			memcpy(dst + pitch * y, lastRow, pitch * sizeof(uint16_t));
	}

	if (create)
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, pitch, dstH, 0, GL_RGBA, GL_UNSIGNED_SHORT_4_4_4_4, dst);
	else
		glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, pitch, dstH, GL_RGBA, GL_UNSIGNED_SHORT_4_4_4_4, dst);
}

static void CopyImageToTexture565(MemoryImage *img, int offx, int offy,
	int w, int h, int pitch, int dstH, bool padR, bool padB, bool create)
{
	std::vector<uint16_t> aDst(pitch * dstH);
	uint16_t *dst = aDst.data();

	auto argbTo565 = [](uint32_t p) -> uint16_t {
		return static_cast<uint16_t>(
			((p >> 8) & 0xF800) | ((p >> 5) & 0x07E0) | ((p >> 3) & 0x001F));
	};

	if (img->mColorTable == nullptr)
	{
		uint32_t *srcRow = (uint32_t*)img->GetBits() + offy * img->GetWidth() + offx;
		uint16_t *dstRow = dst;
		for (int y = 0; y < h; y++)
		{
			uint32_t *s = srcRow; uint16_t *d = dstRow;
			for (int x = 0; x < w; x++)
				*d++ = argbTo565(*s++);
			if (padR) *d = *(d - 1);
			srcRow += img->GetWidth();
			dstRow += pitch;
		}
	}
	else
	{
		uint8_t  *srcRow = (uint8_t*)img->mColorIndices.get() + offy * img->GetWidth() + offx;
		uint16_t *dstRow = dst;
		uint32_t *pal = (uint32_t*)img->mColorTable.get();
		for (int y = 0; y < h; y++)
		{
			uint8_t *s = srcRow; uint16_t *d = dstRow;
			for (int x = 0; x < w; x++)
				*d++ = argbTo565(pal[*s++]);
			if (padR) *d = *(d - 1);
			srcRow += img->GetWidth();
			dstRow += pitch;
		}
	}

	if (padB)
	{
		uint16_t *lastRow = dst + pitch * (h - 1);
		for (int y = h; y < dstH; y++)
			memcpy(dst + pitch * y, lastRow, pitch * sizeof(uint16_t));
	}

	if (create)
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, pitch, dstH, 0, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, dst);
	else
		glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, pitch, dstH, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, dst);
}

static void CopyImageToTexturePalette8(MemoryImage *img, int offx, int offy,
	int w, int h, int pitch, int dstH, bool padR, bool padB, bool create)
{
	std::vector<uint32_t> aDst(pitch * dstH);
	uint32_t *dst = aDst.data();
	uint8_t  *srcRow = (uint8_t*)img->mColorIndices.get() + offy * img->GetWidth() + offx;
	uint32_t *dstRow = dst;
	uint32_t *pal = (uint32_t*)img->mColorTable.get();

	for (int y = 0; y < h; y++)
	{
		uint8_t *s = srcRow; uint32_t *d = dstRow;
		for (int x = 0; x < w; x++)
			*d++ = ArgbToRgba(pal[*s++]);
		if (padR) *d = *(d - 1);
		srcRow += img->GetWidth();
		dstRow += pitch;
	}

	if (padB)
	{
		uint32_t *lastRow = dst + pitch * (h - 1);
		for (int y = h; y < dstH; y++)
			memcpy(dst + pitch * y, lastRow, pitch * sizeof(uint32_t));
	}

	if (create)
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, pitch, dstH, 0, GL_RGBA, GL_UNSIGNED_BYTE, dst);
	else
		glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, pitch, dstH, GL_RGBA, GL_UNSIGNED_BYTE, dst);
}

static void CopyImageToTexture(MemoryImage *img, int offx, int offy,
	int texW, int texH, PixelFormat fmt, bool create)
{
	GLint wrap = (img->mRenderFlags & RenderImageFlag_Repeat) ? GL_REPEAT : GL_CLAMP_TO_EDGE;
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);

	int w = std::min(texW, img->GetWidth()  - offx);
	int h = std::min(texH, img->GetHeight() - offy);
	bool padR = w < texW, padB = h < texH;

	if (w > 0 && h > 0)
	{
		switch (fmt)
		{
		case PixelFormat_A8R8G8B8: CopyImageToTexture8888    (img, offx, offy, w, h, texW, texH, padR, padB, create); break;
		case PixelFormat_A4R4G4B4: CopyImageToTexture4444    (img, offx, offy, w, h, texW, texH, padR, padB, create); break;
		case PixelFormat_R5G6B5:   CopyImageToTexture565     (img, offx, offy, w, h, texW, texH, padR, padB, create); break;
		case PixelFormat_Palette8: CopyImageToTexturePalette8(img, offx, offy, w, h, texW, texH, padR, padB, create); break;
		case PixelFormat_Unknown:  break;
		}
	}
}

static int GetClosestPowerOf2Above(int n)
{
	int p = 1;
	while (p < n) p <<= 1;
	return p;
}

static bool IsPowerOf2(int n)
{
	return n > 0 && (n & (n - 1)) == 0;
}

static void GetBestTextureDimensions(int &w, int &h, bool isEdge, bool usePow2, uint32_t flags)
{
	if (flags & RenderImageFlag_Use64By64Subdivisions) { w = h = 64; return; }

	static int* sGoodSizes = nullptr;
	if (!sGoodSizes)
	{
		sGoodSizes = new int[MAX_TEXTURE_SIZE];
		int pow2 = 1;
		for (int i = 0; i < MAX_TEXTURE_SIZE; i++)
		{
			if (i > pow2) pow2 <<= 1;
			int good = pow2;
			if (good - i > 64)
			{
				good >>= 1;
				while (true)
				{
					int leftover = i % good;
					if (leftover < 64 || IsPowerOf2(leftover)) break;
					good >>= 1;
				}
			}
			sGoodSizes[i] = good;
		}
	}

	int aw = w, ah = h;
	if (usePow2)
	{
		if (isEdge || (flags & RenderImageFlag_MinimizeNumSubdivisions))
		{
			aw = aw >= gMaxTextureWidth  ? gMaxTextureWidth  : GetClosestPowerOf2Above(aw);
			ah = ah >= gMaxTextureHeight ? gMaxTextureHeight : GetClosestPowerOf2Above(ah);
		}
		else
		{
			aw = aw >= gMaxTextureWidth  ? gMaxTextureWidth  : sGoodSizes[aw];
			ah = ah >= gMaxTextureHeight ? gMaxTextureHeight : sGoodSizes[ah];
		}
	}
	aw = std::max(aw, gMinTextureWidth);
	ah = std::max(ah, gMinTextureHeight);
	w = aw; h = ah;
}

TextureData::TextureData()
	: mWidth(0), mHeight(0), mTexVecWidth(0), mTexVecHeight(0),
	  mBitsChangedCount(0), mTexMemSize(0), mTexPieceWidth(64), mTexPieceHeight(64),
	  mPixelFormat(PixelFormat_Unknown), mImageFlags(0)
{
}

TextureData::~TextureData()
{
	ReleaseTextures();
}

namespace
{
constexpr int kAtlasPad = 2;
constexpr int kAtlasMaxSpriteDim = 512;

struct AtlasShelf
{
	int y = 0;
	int height = 0;
	int cursorX = 0;
};

struct AtlasPage
{
	GLuint texture = 0;
	int size = 0;
	int usedY = 0;
	std::vector<AtlasShelf> shelves;
};

struct GpuAtlasPool
{
	int pageSize = 2048;
	std::vector<AtlasPage> linearPages;
	std::vector<AtlasPage> nearestPages;
	GLInterface::GpuAtlasStats stats{};

	void Init(int maxTexSize, bool highpFrag)
	{
		const int cap = highpFrag ? 2048 : 1024;
		pageSize = std::min(cap, maxTexSize);
		stats.mPageSize = pageSize;
		stats.mHighpFragSupported = highpFrag;
	}

	void ResetMetadata()
	{
		linearPages.clear();
		nearestPages.clear();
		const int savedSize = pageSize;
		const bool savedHighp = stats.mHighpFragSupported;
		stats = {};
		stats.mPageSize = savedSize;
		stats.mHighpFragSupported = savedHighp;
	}

	void ReleaseAll()
	{
		for (const auto& p : linearPages)
			if (p.texture != 0) glDeleteTextures(1, &p.texture);
		for (const auto& p : nearestPages)
			if (p.texture != 0) glDeleteTextures(1, &p.texture);
		ResetMetadata();
	}

	bool Insert(bool linear, int physW, int physH, const uint32_t* rgbaPixels, bool isHd2x, TextureDataPiece& outPiece)
	{
		const int allocW = physW + kAtlasPad * 2;
		const int allocH = physH + kAtlasPad * 2;
		if (pageSize <= 0 || allocW > pageSize || allocH > pageSize)
			return false;

		auto& pages = linear ? linearPages : nearestPages;
		int bestPage = -1;
		int bestShelf = -1;
		int bestWaste = 0x7FFFFFFF;
		for (int pi = 0; pi < static_cast<int>(pages.size()); ++pi)
		{
			auto& pg = pages[pi];
			for (int si = 0; si < static_cast<int>(pg.shelves.size()); ++si)
			{
				const auto& sh = pg.shelves[si];
				if (sh.cursorX + allocW <= pg.size && allocH <= sh.height)
				{
					const int waste = sh.height - allocH;
					if (waste < bestWaste)
					{
						bestWaste = waste;
						bestPage = pi;
						bestShelf = si;
					}
				}
			}
		}

		int slotX = 0, slotY = 0;
		AtlasPage* targetPage = nullptr;
		if (bestPage >= 0 && bestWaste <= 32)
		{
			targetPage = &pages[bestPage];
			auto& sh = targetPage->shelves[bestShelf];
			slotX = sh.cursorX;
			slotY = sh.y;
			sh.cursorX += allocW;
		}
		else
		{
			// Try opening a new shelf in an existing page first to keep height packing tight.
			for (auto& pg : pages)
			{
				if (pg.usedY + allocH <= pg.size)
				{
					targetPage = &pg;
					slotX = 0;
					slotY = pg.usedY;
					pg.shelves.push_back({pg.usedY, allocH, allocW});
					pg.usedY += allocH;
					break;
				}
			}
			// Fallback to any existing shelf with >32px slack before creating a brand new page.
			if (!targetPage && bestPage >= 0)
			{
				targetPage = &pages[bestPage];
				auto& sh = targetPage->shelves[bestShelf];
				slotX = sh.cursorX;
				slotY = sh.y;
				sh.cursorX += allocW;
			}
		}

		if (!targetPage)
		{
			while (glGetError() != GL_NO_ERROR) {}
			GLuint tex = 0;
			glGenTextures(1, &tex);
			if (tex == 0)
				return false;
			glActiveTexture(GL_TEXTURE0);
			glBindTexture(GL_TEXTURE_2D, tex);
			const GLint flt = linear ? GL_LINEAR : GL_NEAREST;
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, flt);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, flt);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, pageSize, pageSize, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
			if (glGetError() != GL_NO_ERROR)
			{
				glDeleteTextures(1, &tex);
				return false;
			}
			pages.push_back({tex, pageSize, allocH, {{0, allocH, allocW}}});
			targetPage = &pages.back();
			slotX = 0;
			slotY = 0;
			stats.mLinearPages = static_cast<int>(linearPages.size());
			stats.mNearestPages = static_cast<int>(nearestPages.size());
			const uint64_t pagePixels = static_cast<uint64_t>(pageSize) * static_cast<uint64_t>(pageSize);
			stats.mTotalPixels += pagePixels;
			stats.mVramBytes += pagePixels * 4u;
		}

		// Build transient padded RGBA8 tile with 2px extruded edges, upload, and immediately release.
		std::vector<uint32_t> padded(static_cast<size_t>(allocW) * static_cast<size_t>(allocH));
		for (int y = 0; y < physH; ++y)
		{
			uint32_t* dstRow = padded.data() + static_cast<size_t>(y + kAtlasPad) * allocW;
			const uint32_t* srcRow = rgbaPixels + static_cast<size_t>(y) * physW;
			for (int p = 0; p < kAtlasPad; ++p)
				dstRow[p] = srcRow[0];
			memcpy(dstRow + kAtlasPad, srcRow, static_cast<size_t>(physW) * sizeof(uint32_t));
			for (int p = 0; p < kAtlasPad; ++p)
				dstRow[kAtlasPad + physW + p] = srcRow[physW - 1];
		}
		const uint32_t* topSrc = padded.data() + static_cast<size_t>(kAtlasPad) * allocW;
		for (int p = 0; p < kAtlasPad; ++p)
			memcpy(padded.data() + static_cast<size_t>(p) * allocW, topSrc, static_cast<size_t>(allocW) * sizeof(uint32_t));
		const uint32_t* botSrc = padded.data() + static_cast<size_t>(kAtlasPad + physH - 1) * allocW;
		for (int p = 0; p < kAtlasPad; ++p)
			memcpy(padded.data() + static_cast<size_t>(kAtlasPad + physH + p) * allocW, botSrc, static_cast<size_t>(allocW) * sizeof(uint32_t));

		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, targetPage->texture);
		glTexSubImage2D(GL_TEXTURE_2D, 0, slotX, slotY, allocW, allocH, GL_RGBA, GL_UNSIGNED_BYTE, padded.data());

		outPiece = TextureDataPiece{targetPage->texture, targetPage->size, targetPage->size, 0, 0,
			slotX + kAtlasPad, slotY + kAtlasPad, true};
		++stats.mSpritesTotal;
		if (isHd2x) ++stats.mSpritesHd2x;
		else ++stats.mSpritesSd1x;
		stats.mUsedPixels += static_cast<uint64_t>(allocW) * static_cast<uint64_t>(allocH);
		return true;
	}
};

GpuAtlasPool gGpuAtlas;
} // namespace

GLInterface::GpuAtlasStats GLInterface::GetGpuAtlasStats()
{
	return gGpuAtlas.stats;
}

void TextureData::ReleaseTextures()
{
	GfxFlush();
	gAppliedTextureValid = false;
	for (auto &piece : mTextures)
		if (!piece.mIsAtlas && piece.mTexture != 0)
			glDeleteTextures(1, &piece.mTexture);
	mTextures.clear();
	mTexMemSize = 0;
	mInAtlas = false;
}

void TextureData::CreateTextureDimensions(MemoryImage *theImage)
{
	int aWidth  = theImage->GetWidth();
	int aHeight = theImage->GetHeight();

	mTexPieceWidth  = aWidth;
	mTexPieceHeight = aHeight;
	GetBestTextureDimensions(mTexPieceWidth, mTexPieceHeight, false, true, mImageFlags);

	int aRightWidth  = aWidth % mTexPieceWidth;
	int aRightHeight = mTexPieceHeight;
	if (aRightWidth > 0)
		GetBestTextureDimensions(aRightWidth, aRightHeight, true, true, mImageFlags);
	else
		aRightWidth = mTexPieceWidth;

	int aBottomWidth  = mTexPieceWidth;
	int aBottomHeight = aHeight % mTexPieceHeight;
	if (aBottomHeight > 0)
		GetBestTextureDimensions(aBottomWidth, aBottomHeight, true, true, mImageFlags);
	else
		aBottomHeight = mTexPieceHeight;

	int aCornerWidth  = aRightWidth;
	int aCornerHeight = aBottomHeight;
	GetBestTextureDimensions(aCornerWidth, aCornerHeight, true, true, mImageFlags);

	mTexVecWidth  = (aWidth  + mTexPieceWidth  - 1) / mTexPieceWidth;
	mTexVecHeight = (aHeight + mTexPieceHeight - 1) / mTexPieceHeight;
	mTextures.resize(mTexVecWidth * mTexVecHeight);

	for (auto &p : mTextures)        { p.mTexture = 0; p.mWidth = mTexPieceWidth; p.mHeight = mTexPieceHeight; }
	for (unsigned i = mTexVecWidth - 1; i < mTextures.size(); i += mTexVecWidth)
									  { mTextures[i].mWidth = aRightWidth;  mTextures[i].mHeight = aRightHeight; }
	for (unsigned i = mTexVecWidth * (mTexVecHeight - 1); i < mTextures.size(); i++)
									  { mTextures[i].mWidth = aBottomWidth; mTextures[i].mHeight = aBottomHeight; }
	mTextures.back().mWidth  = aCornerWidth;
	mTextures.back().mHeight = aCornerHeight;

	mMaxTotalU = aWidth  / (float)mTexPieceWidth;
	mMaxTotalV = aHeight / (float)mTexPieceHeight;
}

bool TextureData::CreateHdTextures(MemoryImage* theImage)
{
	const bool aRepeat = (theImage->mRenderFlags & RenderImageFlag_Repeat) != 0;
	const int aWidth = theImage->mWidth * 2;
	const int aHeight = theImage->mHeight * 2;
	if (aRepeat && (aWidth > gMaxTextureWidth || aHeight > gMaxTextureHeight ||
		!IsPowerOf2(aWidth) || !IsPowerOf2(aHeight)))
		return false;

	auto anImage = ImageLib::LoadHdOverride(theImage->mTextureSource, theImage->mWidth, theImage->mHeight);
	if (!anImage)
		return false;

	ReleaseTextures();
	mImageFlags = theImage->mRenderFlags & RenderImageFlag_TextureMask;
	mTextureScale = anImage->mWidth / theImage->mWidth;
	// A split texture carries one texel from its neighbor on each side of the split.
	// Keep the payload even so a tile never bisects a 1x pixel or a sprite cell.
	const int aGutterX = aWidth > gMaxTextureWidth ? 1 : 0;
	const int aGutterY = aHeight > gMaxTextureHeight ? 1 : 0;
	mTexPieceWidth = aGutterX ? (gMaxTextureWidth - 2) & ~1 : aWidth;
	mTexPieceHeight = aGutterY ? (gMaxTextureHeight - 2) & ~1 : aHeight;
	mTexVecWidth = (aWidth + mTexPieceWidth - 1) / mTexPieceWidth;
	mTexVecHeight = (aHeight + mTexPieceHeight - 1) / mTexPieceHeight;
	mMaxTotalU = aWidth / static_cast<float>(mTexPieceWidth);
	mMaxTotalV = aHeight / static_cast<float>(mTexPieceHeight);
	mTextures.reserve(mTexVecWidth * mTexVecHeight);

	auto aPixels = std::span(anImage->GetBits(), static_cast<size_t>(aWidth) * aHeight);
	for (auto& aPixel : aPixels)
		aPixel = ArgbToRgba(aPixel);

	if (PVZ_PERF_ATLAS_ENABLED() && !mAtlasBanned)
	{
		if (aRepeat)
			++gGpuAtlas.stats.mExcludedRepeat;
		else if (theImage->mIsVolatile)
			++gGpuAtlas.stats.mExcludedVolatile;
		else if (aWidth > kAtlasMaxSpriteDim || aHeight > kAtlasMaxSpriteDim)
			++gGpuAtlas.stats.mExcludedTooLarge;
		else
		{
			TextureDataPiece aPiece{};
			if (gGpuAtlas.Insert(true, aWidth, aHeight, aPixels.data(), true, aPiece))
			{
				mTextures.clear();
				mTextures.push_back(aPiece);
				mInAtlas = true;
				mTexVecWidth = 1;
				mTexVecHeight = 1;
				mTexPieceWidth = aWidth;
				mTexPieceHeight = aHeight;
				mMaxTotalU = static_cast<float>(aWidth) / static_cast<float>(aPiece.mWidth);
				mMaxTotalV = static_cast<float>(aHeight) / static_cast<float>(aPiece.mHeight);
				mWidth = theImage->mWidth;
				mHeight = theImage->mHeight;
				mBitsChangedCount = theImage->mBitsChangedCount;
				mPixelFormat = PixelFormat_A8R8G8B8;
				mTexMemSize = 0;
				gAppliedTextureValid = false;
				return true;
			}
		}
	}

	glActiveTexture(GL_TEXTURE0);
	glGetError();
	std::vector<uint32_t> aTile;
	for (int y = 0; y < aHeight; y += mTexPieceHeight)
	{
		for (int x = 0; x < aWidth; x += mTexPieceWidth)
		{
			auto& aPiece = mTextures.emplace_back(TextureDataPiece{
				0, std::min(mTexPieceWidth, aWidth - x) + 2 * aGutterX,
				std::min(mTexPieceHeight, aHeight - y) + 2 * aGutterY, aGutterX, aGutterY});
			const uint32_t* aData = aPixels.data();
			if (aGutterX || aGutterY)
			{
				aTile.resize(aPiece.mWidth * aPiece.mHeight);
				for (int row = 0; row < aPiece.mHeight; ++row)
				{
					const int aSourceY = std::clamp(y + row - aGutterY, 0, aHeight - 1);
					for (int col = 0; col < aPiece.mWidth; ++col)
					{
						const int aSourceX = std::clamp(x + col - aGutterX, 0, aWidth - 1);
						aTile[row * aPiece.mWidth + col] = aPixels[aSourceY * aWidth + aSourceX];
					}
				}
				aData = aTile.data();
			}
			glGenTextures(1, &aPiece.mTexture);
			glBindTexture(GL_TEXTURE_2D, aPiece.mTexture);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, aRepeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, aRepeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, aPiece.mWidth, aPiece.mHeight, 0, GL_RGBA, GL_UNSIGNED_BYTE, aData);
			if (glGetError() != GL_NO_ERROR)
			{
				ReleaseTextures();
				mTextureScale = 1;
				mPixelFormat = PixelFormat_Unknown;
				return false;
			}
			mTexMemSize += aPiece.mWidth * aPiece.mHeight * sizeof(uint32_t);
		}
	}

	mWidth = theImage->mWidth;
	mHeight = theImage->mHeight;
	mBitsChangedCount = theImage->mBitsChangedCount;
	mPixelFormat = PixelFormat_A8R8G8B8;
	gAppliedTextureValid = false;
	return true;
}

void TextureData::CreateTextures(MemoryImage *theImage)
{
	GfxFlush();
	const auto& rgbPath = theImage->mTextureSource.mRgbPath;
	if (rgbPath.starts_with("ext_maps/") || rgbPath.starts_with("ext_plants/") || rgbPath.starts_with("ext_zombies/"))
	{
		if (ImageLib::HasHdOverride(theImage->mTextureSource) && CreateHdTextures(theImage))
			return;
		ReleaseTextures();
		mPixelFormat = PixelFormat_Unknown;
		return;
	}
	theImage->DeleteSWBuffers();
	theImage->CommitBits();

	if (mInAtlas || (mPixelFormat != PixelFormat_Unknown && theImage->mBitsChangedCount != mBitsChangedCount))
	{
		if (mInAtlas)
			++gGpuAtlas.stats.mExcludedMutatedFallback;
		mAtlasBanned = true;
	}

	if (ImageLib::HasHdOverride(theImage->mTextureSource) && CreateHdTextures(theImage))
		return;

	const int aWidth  = theImage->GetWidth();
	const int aHeight = theImage->GetHeight();
	const bool aRepeat = (theImage->mRenderFlags & RenderImageFlag_Repeat) != 0;
	if (PVZ_PERF_ATLAS_ENABLED() && !mAtlasBanned && aWidth > 0 && aHeight > 0)
	{
		if (aRepeat)
			++gGpuAtlas.stats.mExcludedRepeat;
		else if (theImage->mIsVolatile)
			++gGpuAtlas.stats.mExcludedVolatile;
		else if (aWidth > kAtlasMaxSpriteDim || aHeight > kAtlasMaxSpriteDim)
			++gGpuAtlas.stats.mExcludedTooLarge;
		else if (theImage->mColorTable == nullptr ? (theImage->GetBits() != nullptr) : (theImage->mColorIndices != nullptr))
		{
			std::vector<uint32_t> aRgba(static_cast<size_t>(aWidth) * static_cast<size_t>(aHeight));
			if (theImage->mColorTable == nullptr)
			{
				const uint32_t* src = theImage->GetBits();
				for (size_t i = 0; i < aRgba.size(); ++i)
					aRgba[i] = ArgbToRgba(src[i]);
			}
			else
			{
				const uint8_t* idx = theImage->mColorIndices.get();
				const uint32_t* pal = theImage->mColorTable.get();
				for (size_t i = 0; i < aRgba.size(); ++i)
					aRgba[i] = ArgbToRgba(pal[idx[i]]);
			}
			ReleaseTextures();
			TextureDataPiece aPiece{};
			if (gGpuAtlas.Insert(gLinearFilter, aWidth, aHeight, aRgba.data(), false, aPiece))
			{
				mTextures.push_back(aPiece);
				mInAtlas = true;
				mTextureScale = 1;
				mTexVecWidth = 1;
				mTexVecHeight = 1;
				mTexPieceWidth = aWidth;
				mTexPieceHeight = aHeight;
				mMaxTotalU = static_cast<float>(aWidth) / static_cast<float>(aPiece.mWidth);
				mMaxTotalV = static_cast<float>(aHeight) / static_cast<float>(aPiece.mHeight);
				mWidth = theImage->mWidth;
				mHeight = theImage->mHeight;
				mBitsChangedCount = theImage->mBitsChangedCount;
				mPixelFormat = PixelFormat_A8R8G8B8;
				mImageFlags = theImage->mRenderFlags & RenderImageFlag_TextureMask;
				mTexMemSize = 0;
				gAppliedTextureValid = false;
				return;
			}
		}
	}

	PixelFormat aFormat = PixelFormat_A8R8G8B8;

	if (!theImage->mHasAlpha && !theImage->mHasTrans
		&& (gSupportedPixelFormats & PixelFormat_R5G6B5)
		&& !(theImage->mRenderFlags & RenderImageFlag_UseA8R8G8B8))
		aFormat = PixelFormat_R5G6B5;

	if ((theImage->mRenderFlags & RenderImageFlag_UseA4R4G4B4)
		&& aFormat == PixelFormat_A8R8G8B8
		&& (gSupportedPixelFormats & PixelFormat_A4R4G4B4))
		aFormat = PixelFormat_A4R4G4B4;

	if (aFormat == PixelFormat_A8R8G8B8 && !(gSupportedPixelFormats & PixelFormat_A8R8G8B8))
		aFormat = PixelFormat_A4R4G4B4;

	bool createTextures = false;
	if (mInAtlas || mTextureScale != 1 || mWidth != theImage->mWidth || mHeight != theImage->mHeight
		|| aFormat != mPixelFormat
		|| (theImage->mRenderFlags & RenderImageFlag_TextureMask) != mImageFlags)
	{
		ReleaseTextures();
		mTextureScale = 1;
		mPixelFormat = aFormat;
		mImageFlags  = theImage->mRenderFlags & RenderImageFlag_TextureMask;
		CreateTextureDimensions(theImage);
		createTextures = true;
	}

	int fmtSize = (aFormat == PixelFormat_R5G6B5 || aFormat == PixelFormat_A4R4G4B4) ? 2 : 4;

	int idx = 0;
	for (int y = 0; y < aHeight; y += mTexPieceHeight)
	{
		for (int x = 0; x < aWidth; x += mTexPieceWidth, idx++)
		{
			TextureDataPiece &piece = mTextures[idx];
			if (createTextures)
			{
				glGenTextures(1, &piece.mTexture);
				mTexMemSize += piece.mWidth * piece.mHeight * fmtSize;
			}
			glBindTexture(GL_TEXTURE_2D, piece.mTexture);
			CopyImageToTexture(theImage, x, y, piece.mWidth, piece.mHeight, aFormat, createTextures);
		}
	}

	mWidth  = theImage->mWidth;
	mHeight = theImage->mHeight;
	mBitsChangedCount = theImage->mBitsChangedCount;
	mPixelFormat = aFormat;
	gAppliedTextureValid = false;
}

void TextureData::CheckCreateTextures(MemoryImage *theImage)
{
	if (mPixelFormat == PixelFormat_Unknown
		|| theImage->mWidth != mWidth || theImage->mHeight != mHeight
		|| theImage->mBitsChangedCount != mBitsChangedCount
		|| (theImage->mRenderFlags & RenderImageFlag_TextureMask) != mImageFlags)
	{
		CreateTextures(theImage);
		if (theImage->mPurgeBits)
			theImage->PurgeBits();
	}
	else if (theImage->mPurgeBits && theImage->mBits != nullptr)
		theImage->PurgeBits();
}

const TextureDataPiece& TextureData::GetTexture(int x, int y, int &width, int &height,
								float &u1, float &v1, float &u2, float &v2,
								float *uvBounds, const Rect& theSrcRect)
{
	if (mInAtlas)
	{
		const auto& aPiece = mTextures[0];
		const int aLeft = aPiece.mAtlasX + x * mTextureScale;
		const int aTop = aPiece.mAtlasY + y * mTextureScale;
		const int aRight = std::min(aLeft + width * mTextureScale, aPiece.mAtlasX + mWidth * mTextureScale);
		const int aBottom = std::min(aTop + height * mTextureScale, aPiece.mAtlasY + mHeight * mTextureScale);
		width = (aRight - aLeft) / mTextureScale;
		height = (aBottom - aTop) / mTextureScale;

		const float aInvW = 1.0f / static_cast<float>(aPiece.mWidth);
		const float aInvH = 1.0f / static_cast<float>(aPiece.mHeight);
		u1 = static_cast<float>(aLeft) * aInvW;
		v1 = static_cast<float>(aTop) * aInvH;
		u2 = static_cast<float>(aRight) * aInvW;
		v2 = static_cast<float>(aBottom) * aInvH;

		const float aHalfU = 0.5f * aInvW;
		const float aHalfV = 0.5f * aInvH;
		const float aMidU = (u1 + u2) * 0.5f;
		const float aMidV = (v1 + v2) * 0.5f;
		uvBounds[0] = std::min(u1 + aHalfU, aMidU);
		uvBounds[1] = std::min(v1 + aHalfV, aMidV);
		uvBounds[2] = std::max(u2 - aHalfU, aMidU);
		uvBounds[3] = std::max(v2 - aHalfV, aMidV);
		return aPiece;
	}

	const int aPhysicalX = x * mTextureScale;
	const int aPhysicalY = y * mTextureScale;
	const int aTileX = aPhysicalX / mTexPieceWidth;
	const int aTileY = aPhysicalY / mTexPieceHeight;
	const auto& aPiece = mTextures[aTileY * mTexVecWidth + aTileX];

	const int aLeft = aPhysicalX % mTexPieceWidth + aPiece.mGutterX;
	const int aTop = aPhysicalY % mTexPieceHeight + aPiece.mGutterY;
	const int aRight = std::min(aLeft + width * mTextureScale, aPiece.mWidth - aPiece.mGutterX);
	const int aBottom = std::min(aTop + height * mTextureScale, aPiece.mHeight - aPiece.mGutterY);
	width = (aRight - aLeft) / mTextureScale;
	height = (aBottom - aTop) / mTextureScale;

	u1 = static_cast<float>(aLeft) / aPiece.mWidth;
	v1 = static_cast<float>(aTop) / aPiece.mHeight;
	u2 = static_cast<float>(aRight) / aPiece.mWidth;
	v2 = static_cast<float>(aBottom) / aPiece.mHeight;

	// Clamp at sprite-cell edges. A tile boundary inside a cell may sample its gutter.
	const float aHalfU = 0.5f / aPiece.mWidth;
	const float aHalfV = 0.5f / aPiece.mHeight;
	const float aMidU = (u1 + u2) * 0.5f;
	const float aMidV = (v1 + v2) * 0.5f;
	uvBounds[0] = std::min(u1 + ((aPiece.mGutterX && x > theSrcRect.mX) ? -aHalfU : aHalfU), aMidU);
	uvBounds[1] = std::min(v1 + ((aPiece.mGutterY && y > theSrcRect.mY) ? -aHalfV : aHalfV), aMidV);
	uvBounds[2] = std::max(u2 + ((aPiece.mGutterX && x + width < theSrcRect.mX + theSrcRect.mWidth) ? aHalfU : -aHalfU), aMidU);
	uvBounds[3] = std::max(v2 + ((aPiece.mGutterY && y + height < theSrcRect.mY + theSrcRect.mHeight) ? aHalfV : -aHalfV), aMidV);
	return aPiece;
}

GLuint& TextureData::GetTextureF(float x, float y, float &width, float &height,
								 float &u1, float &v1, float &u2, float &v2,
								 float *uvBounds)
{
	int tx = (int)(x / mTexPieceWidth), ty = (int)(y / mTexPieceHeight);
	TextureDataPiece &p = mTextures[ty * mTexVecWidth + tx];

	float left   = x - tx * mTexPieceWidth;
	float top    = y - ty * mTexPieceHeight;
	float right  = std::min(left + width,  (float)p.mWidth);
	float bottom = std::min(top  + height, (float)p.mHeight);
	width  = right - left;
	height = bottom - top;

	u1 = left   / p.mWidth;  v1 = top    / p.mHeight;
	u2 = right  / p.mWidth;  v2 = bottom / p.mHeight;

	float halfU = 0.5f / p.mWidth, halfV = 0.5f / p.mHeight;
	float midU = (u1 + u2) * 0.5f, midV = (v1 + v2) * 0.5f;
	uvBounds[0] = std::min(u1 + halfU, midU);  uvBounds[1] = std::min(v1 + halfV, midV);
	uvBounds[2] = std::max(u2 - halfU, midU);  uvBounds[3] = std::max(v2 - halfV, midV);
	return p.mTexture;
}

static void SetLinearFilter(bool linear)
{
	gLinearFilter = linear;
}

static void GfxBindTexture(const TextureDataPiece& thePiece, bool clampUv, bool theHd)
{
	gDrawState.texture = thePiece.mTexture;
	const bool aLinear = gLinearFilter || theHd;
	const bool aSharpen = gSharpenTextures && aLinear && clampUv;
	gDrawState.sharpenTexel[0] = aSharpen ? 1.0f / static_cast<float>(thePiece.mWidth) : 0.0f;
	gDrawState.sharpenTexel[1] = aSharpen ? 1.0f / static_cast<float>(thePiece.mHeight) : 0.0f;
	gDrawState.filter = aLinear ? GL_LINEAR : GL_NEAREST;
}

void TextureData::Blt(float theX, float theY, const Rect& theSrcRect, const Color& theColor)
{
	int srcLeft   = theSrcRect.mX;
	int srcTop    = theSrcRect.mY;
	int srcRight  = srcLeft + theSrcRect.mWidth;
	int srcBottom = srcTop  + theSrcRect.mHeight;
	if (srcLeft >= srcRight || srcTop >= srcBottom) return;

	uint32_t aColor = theColor.ToGLColor();
	glActiveTexture(GL_TEXTURE0);
	gDrawState.useTexture = 1;

	int srcX, srcY;
	float dstX, dstY;
	int w, h;
	float u1, v1, u2, v2;
	float uvb[4];

	srcY = srcTop; dstY = theY;
	while (srcY < srcBottom)
	{
		srcX = srcLeft; dstX = theX;
		while (srcX < srcRight)
		{
			w = srcRight - srcX; h = srcBottom - srcY;
			const auto& piece = GetTexture(srcX, srcY, w, h, u1, v1, u2, v2, uvb, theSrcRect);
			float x = dstX, y = dstY;

			GLVertex v[4] = {
				{ x,     y,     0, aColor, u1, v1, uvb[0], uvb[1], uvb[2], uvb[3] },
				{ x,     y + h, 0, aColor, u1, v2, uvb[0], uvb[1], uvb[2], uvb[3] },
				{ x + w, y,     0, aColor, u2, v1, uvb[0], uvb[1], uvb[2], uvb[3] },
				{ x + w, y + h, 0, aColor, u2, v2, uvb[0], uvb[1], uvb[2], uvb[3] },
			};
			GfxBindTexture(piece, true, mTextureScale != 1);
			GfxBegin(GfxBatchKind::IndexedQuads);
			GfxAddVertices(v, 4);
			GfxEnd();

			srcX += w; dstX += w;
		}
		srcY += h; dstY += h;
	}
}

static inline float GetCoord(const GLVertex& v, int n)
{
	switch (n)
	{
	case 0: return v.sx; case 1: return v.sy; case 2: return v.sz;
	case 3: return v.tu; case 4: return v.tv; default: return 0;
	}
}

static inline GLVertex Interpolate(const GLVertex &a, const GLVertex &b, float t)
{
	GLVertex r = a;
	r.sx = a.sx + t * (b.sx - a.sx);
	r.sy = a.sy + t * (b.sy - a.sy);
	r.tu = a.tu + t * (b.tu - a.tu);
	r.tv = a.tv + t * (b.tv - a.tv);
	if (a.color != b.color)
	{
		auto lerp = [&](int shift) {
			return (int)(((a.color >> shift) & 0xff) + t * (((b.color >> shift) & 0xff) - ((a.color >> shift) & 0xff)));
		};
		r.color = (lerp(0)) | (lerp(8) << 8) | (lerp(16) << 16) | (lerp(24) << 24);
	}
	return r;
}

template<class Pred>
struct PointClipper
{
	Pred mPred;

	void ClipPoint(int n, float clipVal, const GLVertex& v1, const GLVertex& v2, VertexList& out)
	{
		bool c1 = mPred(GetCoord(v1, n), clipVal);
		bool c2 = mPred(GetCoord(v2, n), clipVal);
		if (!c1)
		{
			if (!c2)
				out.push_back(v2);
			else
				out.push_back(Interpolate(v1, v2, (clipVal - GetCoord(v1, n)) / (GetCoord(v2, n) - GetCoord(v1, n))));
		}
		else if (!c2)
		{
			out.push_back(Interpolate(v1, v2, (clipVal - GetCoord(v1, n)) / (GetCoord(v2, n) - GetCoord(v1, n))));
			out.push_back(v2);
		}
	}

	void ClipPoints(int n, float clipVal, VertexList& in, VertexList& out)
	{
		if (in.size() < 2) return;
		ClipPoint(n, clipVal, in[in.size() - 1], in[0], out);
		for (int i = 0; i < in.size() - 1; i++)
			ClipPoint(n, clipVal, in[i], in[i + 1], out);
	}
};

static void DrawPolyClipped(const Rect *clip, const VertexList &list)
{
	VertexList l1, l2;
	l1 = list;

	int left = clip->mX, top = clip->mY;
	int right = left + clip->mWidth, bottom = top + clip->mHeight;

	VertexList *in = &l1, *out = &l2;
	PointClipper<std::less<float>>          lc;
	PointClipper<std::greater_equal<float>> gc;

	lc.ClipPoints(0, left,   *in, *out); std::swap(in, out); out->clear();
	lc.ClipPoints(1, top,    *in, *out); std::swap(in, out); out->clear();
	gc.ClipPoints(0, right,  *in, *out); std::swap(in, out); out->clear();
	gc.ClipPoints(1, bottom, *in, *out);

	if (out->size() >= 3)
	{
		GfxBegin(GfxBatchKind::TriangleFan);
		GfxAddVertices(*out);
		GfxEnd();
	}
}

static void DoPolyTextureClip(VertexList &list)
{
	VertexList l2;
	VertexList *in = &list, *out = &l2;
	PointClipper<std::less<float>>          lc;
	PointClipper<std::greater_equal<float>> gc;

	lc.ClipPoints(3, 0, *in, *out); std::swap(in, out); out->clear();
	lc.ClipPoints(4, 0, *in, *out); std::swap(in, out); out->clear();
	gc.ClipPoints(3, 1, *in, *out); std::swap(in, out); out->clear();
	gc.ClipPoints(4, 1, *in, *out);
}

void TextureData::BltTransformed(const SexyMatrix3 &theTrans, const Rect& theSrcRect,
	const Color& theColor, const Rect *theClipRect, float theX, float theY, bool center)
{
	int srcLeft   = theSrcRect.mX;
	int srcTop    = theSrcRect.mY;
	int srcRight  = srcLeft + theSrcRect.mWidth;
	int srcBottom = srcTop  + theSrcRect.mHeight;
	if (srcLeft >= srcRight || srcTop >= srcBottom) return;

	float startx = 0, starty = 0;
	if (center)
	{
		startx = -theSrcRect.mWidth  / 2.0f;
		starty = -theSrcRect.mHeight / 2.0f;
	}

	uint32_t aColor = theColor.ToGLColor();
	glActiveTexture(GL_TEXTURE0);
	gDrawState.useTexture = 1;

	int srcX, srcY;
	float dstX, dstY;
	int w, h;
	float u1, v1, u2, v2;
	float uvb[4];

	srcY = srcTop; dstY = starty;
	while (srcY < srcBottom)
	{
		srcX = srcLeft; dstX = startx;
		while (srcX < srcRight)
		{
			w = srcRight - srcX; h = srcBottom - srcY;
			const auto& piece = GetTexture(srcX, srcY, w, h, u1, v1, u2, v2, uvb, theSrcRect);

			float x = dstX, y = dstY;
			SexyVector2 p[4] = { {x, y}, {x, y+h}, {x+w, y}, {x+w, y+h} };
			SexyVector2 tp[4];
			for (int i = 0; i < 4; i++)
			{
				tp[i] = theTrans * p[i];
				tp[i].x += theX;
				tp[i].y += theY;
			}

			bool clipped = false;
			if (theClipRect)
			{
				int cl = theClipRect->mX, ct = theClipRect->mY;
				int cr = cl + theClipRect->mWidth, cb = ct + theClipRect->mHeight;
				for (int i = 0; i < 4; i++)
					if (tp[i].x < cl || tp[i].x >= cr || tp[i].y < ct || tp[i].y >= cb)
						{ clipped = true; break; }
			}

			GLVertex vtx[4] = {
				{ tp[0].x, tp[0].y, 0, aColor, u1, v1, uvb[0], uvb[1], uvb[2], uvb[3] },
				{ tp[1].x, tp[1].y, 0, aColor, u1, v2, uvb[0], uvb[1], uvb[2], uvb[3] },
				{ tp[2].x, tp[2].y, 0, aColor, u2, v1, uvb[0], uvb[1], uvb[2], uvb[3] },
				{ tp[3].x, tp[3].y, 0, aColor, u2, v2, uvb[0], uvb[1], uvb[2], uvb[3] },
			};
			GfxBindTexture(piece, true, mTextureScale != 1);

			if (!clipped)
			{
				GfxBegin(GfxBatchKind::IndexedQuads);
				GfxAddVertices(vtx, 4);
				GfxEnd();
			}
			else
			{
				VertexList vl;
				vl.push_back(vtx[0]); vl.push_back(vtx[1]);
				vl.push_back(vtx[3]); vl.push_back(vtx[2]);
				DrawPolyClipped(theClipRect, vl);
			}

			srcX += w; dstX += w;
		}
		srcY += h; dstY += h;
	}
}

void TextureData::BltTriangles(const TriVertex theVertices[][3], int theNumTriangles,
							   unsigned int theColor, float tx, float ty, bool clampUv, const uint8_t* theDrawModes)
{
	gDrawState.useTexture = 1;
	if (mInAtlas || (mMaxTotalU <= 1.0 && mMaxTotalV <= 1.0))
	{
		// Single-texture (including GPU atlas slot) fast path
		TextureDataPiece& piece = mTextures[0];
		const float aInvW = 1.0f / static_cast<float>(piece.mWidth);
		const float aInvH = 1.0f / static_cast<float>(piece.mHeight);
		const float uOffset = mInAtlas ? static_cast<float>(piece.mAtlasX) * aInvW : 0.0f;
		const float vOffset = mInAtlas ? static_cast<float>(piece.mAtlasY) * aInvH : 0.0f;
		const float uScale  = mInAtlas ? static_cast<float>(mWidth * mTextureScale) * aInvW : mMaxTotalU;
		const float vScale  = mInAtlas ? static_cast<float>(mHeight * mTextureScale) * aInvH : mMaxTotalV;
		const float halfU = 0.5f * aInvW;
		const float halfV = 0.5f * aInvH;
		const float midU = uOffset + uScale * 0.5f;
		const float midV = vOffset + vScale * 0.5f;
		const float uvb[4] = {
			std::min(uOffset + halfU, midU),
			std::min(vOffset + halfV, midV),
			std::max(uOffset + uScale - halfU, midU),
			std::max(vOffset + vScale - halfV, midV)
		};
		glActiveTexture(GL_TEXTURE0);
		GfxBindTexture(piece, clampUv, mTextureScale != 1);
		const float* aActiveBounds = (clampUv || gDrawState.sharpenTexel[0] > 0.0f) ? uvb : kSentinelUvBounds;

		// Unify unclipped 4-corner quads (v0,v1,v2 + v2,v1,v3) into PRIM_INDEXED_QUADS when not using u_mixedBlend.
		if (theDrawModes == nullptr && IsQuadTrianglePairs(theVertices, theNumTriangles))
		{
			GfxBegin(GfxBatchKind::IndexedQuads);
			GLVertex aChunk[256];
			int aChunkVerts = 0;
			for (int tri = 0; tri < theNumTriangles; tri += 2)
			{
				const TriVertex* t0 = theVertices[tri];
				const TriVertex& v3 = theVertices[tri + 1][2];
				const TriVertex qv[4] = { t0[0], t0[1], t0[2], v3 };
				for (int i = 0; i < 4; ++i)
				{
					aChunk[aChunkVerts++] = {
						qv[i].x + tx, qv[i].y + ty, 0.0f,
						GetColorFromTriVertex(qv[i], theColor),
						uOffset + qv[i].u * uScale, vOffset + qv[i].v * vScale,
						aActiveBounds[0], aActiveBounds[1], aActiveBounds[2], aActiveBounds[3]
					};
				}
				if (aChunkVerts == 256)
				{
					GfxAddVertices(aChunk, aChunkVerts);
					aChunkVerts = 0;
				}
			}
			if (aChunkVerts > 0)
				GfxAddVertices(aChunk, aChunkVerts);
			GfxEnd();
			return;
		}

		GfxBegin(GfxBatchKind::Triangles);
		GfxAddVertices(theVertices, theNumTriangles, theColor, tx, ty, uScale, vScale, theDrawModes, uOffset, vOffset, aActiveBounds);
		GfxEnd();
		return;
	}

	// Multi-texture path
	for (int tri = 0; tri < theNumTriangles; tri++)
	{
		TriVertex* tv = (TriVertex*)theVertices[tri];
		GLVertex vtx[3] = {
			{ tv[0].x+tx, tv[0].y+ty, 0, GetColorFromTriVertex(tv[0], theColor), tv[0].u*mMaxTotalU, tv[0].v*mMaxTotalV, kSentinelUvBounds[0], kSentinelUvBounds[1], kSentinelUvBounds[2], kSentinelUvBounds[3] },
			{ tv[1].x+tx, tv[1].y+ty, 0, GetColorFromTriVertex(tv[1], theColor), tv[1].u*mMaxTotalU, tv[1].v*mMaxTotalV, kSentinelUvBounds[0], kSentinelUvBounds[1], kSentinelUvBounds[2], kSentinelUvBounds[3] },
			{ tv[2].x+tx, tv[2].y+ty, 0, GetColorFromTriVertex(tv[2], theColor), tv[2].u*mMaxTotalU, tv[2].v*mMaxTotalV, kSentinelUvBounds[0], kSentinelUvBounds[1], kSentinelUvBounds[2], kSentinelUvBounds[3] },
		};

		float minU = mMaxTotalU, minV = mMaxTotalV, maxU = 0, maxV = 0;
		for (int i = 0; i < 3; i++)
		{
			minU = std::min(minU, vtx[i].tu); maxU = std::max(maxU, vtx[i].tu);
			minV = std::min(minV, vtx[i].tv); maxV = std::max(maxV, vtx[i].tv);
		}

		VertexList master;
		master.push_back(vtx[0]); master.push_back(vtx[1]); master.push_back(vtx[2]);

		int aLeft   = std::max(0, (int)floorf(minU));
		int aTop    = std::max(0, (int)floorf(minV));
		int aRight  = std::min(mTexVecWidth,  (int)ceilf(maxU));
		int aBottom = std::min(mTexVecHeight, (int)ceilf(maxV));

		TextureDataPiece &std0 = mTextures[0];
		for (int i = aTop; i < aBottom; i++)
		{
			for (int j = aLeft; j < aRight; j++)
			{
				TextureDataPiece &piece = mTextures[i * mTexVecWidth + j];
				float halfU = 0.5f / piece.mWidth;
				float halfV = 0.5f / piece.mHeight;
				float uvb[4] = {
					std::min(halfU, 0.5f),
					std::min(halfV, 0.5f),
					std::max(1.0f - halfU, 0.5f),
					std::max(1.0f - halfV, 0.5f)
				};
				VertexList vl = master;
				for (int k = 0; k < 3; k++)
				{
					vl[k].tu -= j;
					vl[k].tv -= i;
					if (mTextureScale == 1)
					{
						if (i == mTexVecHeight - 1)
							vl[k].tv *= static_cast<float>(std0.mHeight) / piece.mHeight;
						if (j == mTexVecWidth - 1)
							vl[k].tu *= static_cast<float>(std0.mWidth) / piece.mWidth;
					}
				}
				DoPolyTextureClip(vl);
				if (mTextureScale != 1)
				{
					for (int k = 0; k < static_cast<int>(vl.size()); ++k)
					{
						vl[k].tu = (vl[k].tu * mTexPieceWidth + piece.mGutterX) / piece.mWidth;
						vl[k].tv = (vl[k].tv * mTexPieceHeight + piece.mGutterY) / piece.mHeight;
					}
				}
				if (vl.size() >= 3)
				{
					GfxBindTexture(piece, clampUv, mTextureScale != 1);
					const float* aActiveBounds = (clampUv || gDrawState.sharpenTexel[0] > 0.0f) ? uvb : kSentinelUvBounds;
					for (int k = 0; k < (int)vl.size(); k++)
					{
						if (theDrawModes != nullptr && theDrawModes[tri] == Graphics::DRAWMODE_ADDITIVE)
							vl[k].sz = 1.0f;
						vl[k].uMin = aActiveBounds[0];
						vl[k].vMin = aActiveBounds[1];
						vl[k].uMax = aActiveBounds[2];
						vl[k].vMax = aActiveBounds[3];
					}
					GfxBegin(GfxBatchKind::TriangleFan);
					GfxAddVertices(vl);
					GfxEnd();
				}
			}
		}
	}
}

GLInterface::GLInterface(SexyAppBase* theApp)
{
	mApp = theApp;
	mWidth  = mApp->mWidth;
	mHeight = mApp->mHeight;
	mDisplayWidth  = mWidth;
	mDisplayHeight = mHeight;
	mLogicalWidth = static_cast<float>(mWidth);
	mWindowWidth = mDrawableWidth = mWidth;
	mWindowHeight = mVisibleDrawableHeight = mDrawableHeight = mHeight;
	mPixelViewport = mPresentationRect = Rect(0, 0, mWidth, mHeight);
	mRefreshRate = 60;
	mMillisecondsPerFrame = 1000 / mRefreshRate;
	mNextCursorX = mNextCursorY = 0;
	mCursorX = mCursorY = 0;

	gBatchKind = GfxBatchKind::None;
	gLastFlushReason = GfxFlushReason::FrameStart;
	gNumVertices = 0;
	gDrawCommands.clear();
	gAppliedStateValid = false;
	gAppliedTextureValid = false;
	gVertices.resize(MAX_VERTICES);
}

GLInterface::~GLInterface()
{
	mWideBackdropPending = false;
	ReleaseWideBackdrop();
	ReleasePoolStrip();
	ReleaseBattleLightmap();
	mScreenImage.reset();
	Flush();
	if (gQuadIndexBuffer != 0)
	{
		glDeleteBuffers(1, &gQuadIndexBuffer);
		gQuadIndexBuffer = 0;
	}
	for (auto *img : mImageSet)
	{
		delete img->mRenderData;
		img->mRenderData = nullptr;
	}
	gGpuAtlas.ReleaseAll();
}

void GLInterface::SetDrawMode(int theDrawMode)
{
	if (theDrawMode == Graphics::DRAWMODE_NORMAL)
		SetBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	else
		SetBlendFunc(GL_SRC_ALPHA, GL_ONE);
}

void GLInterface::AddGLImage(GLImage* theGLImage)
{
	std::scoped_lock lk(mCritSect);
	mGLImageSet.insert(theGLImage);
}

void GLInterface::RemoveGLImage(GLImage* theGLImage)
{
	std::scoped_lock lk(mCritSect);
	mGLImageSet.erase(theGLImage);
}

void GLInterface::Remove3DData(MemoryImage* theImage)
{
	if (theImage->mRenderData)
	{
		delete theImage->mRenderData;
		theImage->mRenderData = nullptr;
		std::scoped_lock lk(mCritSect);
		mImageSet.erase(theImage);
	}
}

GLImage* GLInterface::GetScreenImage() { return mScreenImage.get(); }

void GLInterface::UpdateViewport()
{
#ifdef __SWITCH__
	int width = 1280, height = 720;
	int windowWidth = width, windowHeight = height;
#else
	int width = 0, height = 0, windowWidth = 0, windowHeight = 0;
	SDL_GetWindowSizeInPixels(mApp->mWindow.get(), &width, &height);
	SDL_GetWindowSize(mApp->mWindow.get(), &windowWidth, &windowHeight);
#endif
	if (width <= 0 || height <= 0 || windowWidth <= 0 || windowHeight <= 0)
		return;
	const int aDrawableHeight = height;
#if defined(_WIN32) && defined(SEXY_DESKTOP_DISPLAY_MODES)
	// Exclude the off-screen row from fitting and input. GL still measures from
	// the bottom of the full framebuffer, including the extra physical pixels.
	if (mApp->GetDisplayMode() == DisplayMode::BorderlessFullscreen && windowHeight > 1 &&
		!(SDL_GetWindowFlags(mApp->mWindow.get()) & SDL_WINDOW_FULLSCREEN))
	{
		height = std::max(1, static_cast<int>(std::lround(
			static_cast<double>(aDrawableHeight) * (windowHeight - 1) / windowHeight)));
		--windowHeight;
	}
#endif
	const bool aPanoramic = mApp->UsesPanoramicViewport();
	if (mViewportInitialized && width == mDrawableWidth && aDrawableHeight == mDrawableHeight &&
		height == mVisibleDrawableHeight &&
		windowWidth == mWindowWidth && windowHeight == mWindowHeight && aPanoramic == mPanoramicViewport)
		return;

	GfxFlush();
	mWideBackdropPending = false;
	mWideBackdrop.mUnavailable = false;
	mBattleLightmap.mUnavailable = false;
	if (mWideBackdrop.mCapture && (width != mDrawableWidth || height != mVisibleDrawableHeight))
	{
		glDeleteTextures(1, &mWideBackdrop.mCapture);
		mWideBackdrop.mCapture = 0;
		mWideBackdrop.mCaptureWidth = 0;
		mWideBackdrop.mCaptureHeight = 0;
	}
	mViewportInitialized = true;
	mDrawableWidth = width;
	mDrawableHeight = aDrawableHeight;
	mVisibleDrawableHeight = height;
	mWindowWidth = windowWidth;
	mWindowHeight = windowHeight;
	const double aFitWidth = static_cast<double>(mHeight) * width / height;
	constexpr double aMaximumLogicalWidth = BOARD_OFFSET + BOARD_IMAGE_WIDTH_OFFSET;
	mLogicalWidth = static_cast<float>(std::clamp(aFitWidth, static_cast<double>(mWidth), aMaximumLogicalWidth));
	mPanoramicViewport = aPanoramic;
	mPadLeft = (mLogicalWidth - mWidth) * 0.5f;
	if (mPanoramicViewport)
		mPadLeft = std::min(mPadLeft, static_cast<float>(BOARD_OFFSET));
	mPadRight = mLogicalWidth - mWidth - mPadLeft;

	const int aViewportWidth = aFitWidth > aMaximumLogicalWidth
		? std::max(1, static_cast<int>(static_cast<double>(height) * mLogicalWidth / mHeight)) : width;
	const int aViewportHeight = aFitWidth < mWidth ?
		std::max(1, static_cast<int>(static_cast<double>(width) * mHeight / mWidth)) : height;
	mPixelViewport = Rect((width - aViewportWidth) / 2, (height - aViewportHeight) / 2,
		aViewportWidth, aViewportHeight);

	glViewport(mPixelViewport.mX, mDrawableHeight - mPixelViewport.mY - aViewportHeight, aViewportWidth, aViewportHeight);
	glDisable(GL_SCISSOR_TEST);
	gAppliedStateValid = false;
	glClear(GL_COLOR_BUFFER_BIT);

	float anOrtho[16];
	MakeOrthoMatrix(-mPadLeft, mWidth + mPadRight, static_cast<float>(mHeight), 0, -10, 10, anOrtho);
	glUniformMatrix4fv(gUfViewProjMtx, 1, GL_FALSE, anOrtho);

	const FRect aViewport = GetWindowViewport();
	mPresentationRect = Rect(static_cast<int>(aViewport.mX), static_cast<int>(aViewport.mY),
		std::max(1, static_cast<int>(aViewport.mWidth)), std::max(1, static_cast<int>(aViewport.mHeight)));
	mApp->mWidgetManager->MarkAllDirty();
}

void GLInterface::RefreshViewportMode()
{
	if (mPanoramicViewport != mApp->UsesPanoramicViewport())
		UpdateViewport();
}

int GLInterface::GetPanoramicCameraX(int theOriginalX) const
{
	if (!HasPanoramicViewport())
		return theOriginalX;

	// Compress the existing camera motion into the part of the backdrop still off screen.
	constexpr int aStreetWidth = BOARD_IMAGE_WIDTH_OFFSET - BOARD_WIDTH;
	const int aNativeDistance = theOriginalX > 0 ? BOARD_OFFSET : aStreetWidth;
	const int anUnusedWidth = aNativeDistance - static_cast<int>(std::ceil(theOriginalX > 0 ? mPadLeft : mPadRight));
	const float aProgress = std::clamp(static_cast<float>(theOriginalX) / aNativeDistance, -1.0f, 1.0f);
	return static_cast<int>(std::lround(aProgress * std::max(0, anUnusedWidth)));
}

static constexpr float StreetFadeWidth = 60.0f;

float GLInterface::StreetOpacity(float theX)
{
	const float t = std::clamp((theX - BOARD_WIDTH) / StreetFadeWidth, 0.0f, 1.0f);
	return 1.0f - t * t * (3.0f - 2.0f * t);
}

float GLInterface::ProjectileEdgeOpacity(float theX)
{
	// Shots are removed at x=800, so the visible fade must finish by that point.
	return StreetOpacity(theX + StreetFadeWidth);
}

Rect GLInterface::GetLogicalViewport() const
{
	const int aLeft = static_cast<int>(std::ceil(mPadLeft));
	return Rect(-aLeft, 0, aLeft + mWidth + static_cast<int>(std::ceil(mPadRight)), mHeight);
}

FRect GLInterface::GetWindowViewport() const
{
	const double aScaleX = static_cast<double>(mWindowWidth) / mDrawableWidth;
	const double aScaleY = static_cast<double>(mWindowHeight) / mVisibleDrawableHeight;
	return FRect(mPixelViewport.mX * aScaleX, mPixelViewport.mY * aScaleY,
		mPixelViewport.mWidth * aScaleX, mPixelViewport.mHeight * aScaleY);
}

Point GLInterface::MapWindowPoint(float theX, float theY) const
{
	const FRect aViewport = GetWindowViewport();
	const double aLogicalX = (theX - aViewport.mX) * mLogicalWidth / aViewport.mWidth - mPadLeft;
	const double aLogicalY = (theY - aViewport.mY) * mHeight / aViewport.mHeight;
	int x = static_cast<int>(std::floor(aLogicalX));
	const int y = static_cast<int>(std::floor(aLogicalY));

	// A fractional logical edge can share an integer coordinate with the black bar.
	const Rect aLogical = GetLogicalViewport();
	if (theX < aViewport.mX)
		x = std::min(x, aLogical.mX - 1);
	else if (theX >= aViewport.mX + aViewport.mWidth)
		x = std::max(x, aLogical.mX + aLogical.mWidth);
	return Point(x, y);
}

Rect GLInterface::GetSafeLogicalArea() const
{
	const Rect aViewport = GetLogicalViewport();
#if defined(__ANDROID__) || defined(__IPHONEOS__)
	SDL_Rect aSafe{};
	if (SDL_GetWindowSafeArea(mApp->mWindow.get(), &aSafe))
	{
		const FRect aWindowViewport = GetWindowViewport();
		const double aScaleX = mLogicalWidth / aWindowViewport.mWidth;
		const double aScaleY = mHeight / aWindowViewport.mHeight;
		const int aLeft = static_cast<int>(std::ceil((aSafe.x - aWindowViewport.mX) * aScaleX - mPadLeft));
		const int aTop = static_cast<int>(std::ceil((aSafe.y - aWindowViewport.mY) * aScaleY));
		const int aRight = static_cast<int>(std::floor((aSafe.x + aSafe.w - aWindowViewport.mX) * aScaleX - mPadLeft));
		const int aBottom = static_cast<int>(std::floor((aSafe.y + aSafe.h - aWindowViewport.mY) * aScaleY));
		return aViewport.Intersection(Rect(aLeft, aTop, aRight - aLeft, aBottom - aTop));
	}
#endif
	return aViewport;
}

GLInterface::ScopedScreenClip::ScopedScreenClip(GLInterface& theDisplay, const Rect* theClip)
	: mPreviousClip(gDrawState.scissor)
{
	theDisplay.SetScreenClip(theClip);
}

GLInterface::ScopedScreenClip::~ScopedScreenClip()
{
	gDrawState.scissor = mPreviousClip;
}

GLInterface::ScopedOpacity::ScopedOpacity(float theOpacity)
	: mPreviousOpacity(gDrawOpacity)
{
	gDrawOpacity *= theOpacity;
}

GLInterface::ScopedOpacity::~ScopedOpacity()
{
	gDrawOpacity = mPreviousOpacity;
}

void GLInterface::SetScreenClip(const Rect* theClip)
{
	if (theClip == nullptr)
	{
		gDrawState.scissor.reset();
		return;
	}

	gDrawState.scissor = GetPixelClip(*theClip);
}

Rect GLInterface::GetPixelClip(const Rect& theClip) const
{
	const double aScaleX = mPixelViewport.mWidth / static_cast<double>(mLogicalWidth);
	const double aScaleY = mPixelViewport.mHeight / static_cast<double>(mHeight);
	const Rect aClip = theClip.Intersection(GetLogicalViewport());
	const int aLeft = std::clamp(static_cast<int>(std::lround((aClip.mX + mPadLeft) * aScaleX)), 0, mPixelViewport.mWidth);
	const int aRight = std::clamp(static_cast<int>(std::lround((aClip.mX + aClip.mWidth + mPadLeft) * aScaleX)), aLeft, mPixelViewport.mWidth);
	const int aTop = std::clamp(static_cast<int>(std::lround(aClip.mY * aScaleY)), 0, mPixelViewport.mHeight);
	const int aBottom = std::clamp(static_cast<int>(std::lround((aClip.mY + aClip.mHeight) * aScaleY)), aTop, mPixelViewport.mHeight);
	return Rect(mPixelViewport.mX + aLeft, mDrawableHeight - mPixelViewport.mY - aBottom,
		aRight - aLeft, aBottom - aTop);
}

void GLInterface::DrawWideBackdrop()
{
	mWideBackdropPending = true;
	if (!PreDraw())
		return;

	ScopedScreenClip aClip(*this, nullptr);
	SetDrawMode(Graphics::DRAWMODE_NORMAL);
	gDrawState.useTexture = 0;
	GfxBegin(GfxBatchKind::Triangles);
	constexpr uint32_t anOuter = 0xFF151311u;
	constexpr uint32_t anInner = 0xFF302821u;
	const auto aBand = [&](float theLeft, float theRight, uint32_t theLeftColor, uint32_t theRightColor)
	{
		const float aBottom = static_cast<float>(mHeight);
		const TriVertex aTopLeft(theLeft, 0.0f, 0.0f, 0.0f, theLeftColor);
		const TriVertex aBottomLeft(theLeft, aBottom, 0.0f, 0.0f, theLeftColor);
		const TriVertex aTopRight(theRight, 0.0f, 0.0f, 0.0f, theRightColor);
		const TriVertex aBottomRight(theRight, aBottom, 0.0f, 0.0f, theRightColor);
		const TriVertex aTriangles[2][3] = {{aTopLeft, aBottomLeft, aTopRight}, {aTopRight, aBottomLeft, aBottomRight}};
		GfxAddVertices(aTriangles, 2, 0, 0, 0, 1, 1);
	};
	aBand(-mPadLeft, 0, anOuter, anInner);
	aBand(0, static_cast<float>(mWidth), anInner, anInner);
	aBand(static_cast<float>(mWidth), mWidth + mPadRight, anInner, anOuter);
	GfxEnd();
}

namespace
{
// The compositor shares the batch VBO and its vertex attribute layout. It leaves the
// blend factors, scissor box, active texture unit and attribute bindings untouched.
struct WideBackdropGLState
{
	GLint mFramebuffer;
	GLint mViewport[4];
	GLint mProgram;
	GLint mTexture;
	GLboolean mBlend;
	GLboolean mScissor;

	WideBackdropGLState()
	{
		glGetIntegerv(GL_FRAMEBUFFER_BINDING, &mFramebuffer);
		glGetIntegerv(GL_VIEWPORT, mViewport);
		glGetIntegerv(GL_CURRENT_PROGRAM, &mProgram);
		glGetIntegerv(GL_TEXTURE_BINDING_2D, &mTexture);
		mBlend = glIsEnabled(GL_BLEND);
		mScissor = glIsEnabled(GL_SCISSOR_TEST);
		glDisable(GL_BLEND);
		glDisable(GL_SCISSOR_TEST);
	}

	~WideBackdropGLState()
	{
		glBindFramebuffer(GL_FRAMEBUFFER, mFramebuffer);
		glViewport(mViewport[0], mViewport[1], mViewport[2], mViewport[3]);
		glUseProgram(mProgram);
		glBindTexture(GL_TEXTURE_2D, mTexture);
		if (mBlend)
			glEnable(GL_BLEND);
		if (mScissor)
			glEnable(GL_SCISSOR_TEST);
	}
};

void AllocateBackdropTexture(GLuint theTexture, GLenum theFormat, int theWidth, int theHeight)
{
	glBindTexture(GL_TEXTURE_2D, theTexture);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	// GLES 2.0 takes an unsized internal format. GL_RGBA with unsigned bytes gives RGBA8 storage.
	glTexImage2D(GL_TEXTURE_2D, 0, theFormat, theWidth, theHeight, 0, theFormat, GL_UNSIGNED_BYTE, nullptr);
}
}

bool GLInterface::PrepareWideBackdrop(const Rect& theCore)
{
	auto& aBackdrop = mWideBackdrop;
	if (theCore.mWidth > MAX_TEXTURE_SIZE || theCore.mHeight > MAX_TEXTURE_SIZE || WideBlurSize > MAX_TEXTURE_SIZE)
		return false;

	if (!aBackdrop.mProgram)
	{
		aBackdrop.mProgram = shaderLoad(WIDE_BACKDROP_SHADER);
		if (!aBackdrop.mProgram)
			return false;

		glUseProgram(aBackdrop.mProgram);
		glUniform1i(glGetUniformLocation(aBackdrop.mProgram, "u_texture"), 0);
		aBackdrop.mPass = glGetUniformLocation(aBackdrop.mProgram, "u_pass");
		aBackdrop.mStep = glGetUniformLocation(aBackdrop.mProgram, "u_step");

		glGenFramebuffers(2, aBackdrop.mFramebuffers);
		glGenTextures(2, aBackdrop.mTextures);
		for (int i = 0; i < 2; ++i)
		{
			if (!aBackdrop.mFramebuffers[i] || !aBackdrop.mTextures[i])
				return false;
			AllocateBackdropTexture(aBackdrop.mTextures[i], GL_RGBA, WideBlurSize, WideBlurSize);
			glBindFramebuffer(GL_FRAMEBUFFER, aBackdrop.mFramebuffers[i]);
			glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, aBackdrop.mTextures[i], 0);
			if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
				return false;
		}
	}
	if (!aBackdrop.mCapture)
	{
		glGenTextures(1, &aBackdrop.mCapture);
		if (!aBackdrop.mCapture)
			return false;
	}

	if (theCore.mWidth != aBackdrop.mCaptureWidth || theCore.mHeight != aBackdrop.mCaptureHeight)
	{
		AllocateBackdropTexture(aBackdrop.mCapture, GL_RGB, theCore.mWidth, theCore.mHeight);
		if (glGetError() != GL_NO_ERROR)
			return false;
		aBackdrop.mCaptureWidth = theCore.mWidth;
		aBackdrop.mCaptureHeight = theCore.mHeight;
	}
	return true;
}

void GLInterface::CompositeWideBackdrop()
{
	if (mWideBackdrop.mUnavailable || !glBindFramebuffer || !glGenFramebuffers || !glDeleteFramebuffers ||
		!glFramebufferTexture2D || !glCheckFramebufferStatus)
		return;

	const Rect aCore = GetPixelClip(Rect(0, 0, mWidth, mHeight));
	const int aLeftPixels = aCore.mX - mPixelViewport.mX;
	const int aRightPixels = mPixelViewport.mWidth - aLeftPixels - aCore.mWidth;
	if (aCore.mWidth <= 0 || aCore.mHeight <= 0 || (aLeftPixels == 0 && aRightPixels == 0))
		return;

	WideBackdropGLState aSavedState;
	if (!PrepareWideBackdrop(aCore))
	{
		ReleaseWideBackdrop();
		mWideBackdrop.mUnavailable = true;
		return;
	}

	auto& aBackdrop = mWideBackdrop;
	glBindFramebuffer(GL_FRAMEBUFFER, aSavedState.mFramebuffer);
	glBindTexture(GL_TEXTURE_2D, aBackdrop.mCapture);
	glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, aCore.mX, aCore.mY, aCore.mWidth, aCore.mHeight);
	if (glGetError() != GL_NO_ERROR)
		return;

	const auto vertex = [](float x, float y, float distance, bool outer, float u, float v)
	{
		const uint32_t color = outer ? 0xFFFFFFFFu : 0xFF000000u;
		return GLVertex{x, y, distance, ArgbToRgba(color), u, v, kSentinelUvBounds[0], kSentinelUvBounds[1], kSentinelUvBounds[2], kSentinelUvBounds[3]};
	};
	// Snap to the same framebuffer columns used by the core scissor.
	const float aLeft = -1.0f + 2.0f * aLeftPixels / mPixelViewport.mWidth;
	const float aRight = 1.0f - 2.0f * aRightPixels / mPixelViewport.mWidth;

	const std::array<GLVertex, 12> aVertices = {{
		vertex(-1.0f, -1.0f, 0.0f, false, 0.0f, 0.0f),
		vertex( 1.0f, -1.0f, 0.0f, false, 1.0f, 0.0f),
		vertex(-1.0f,  1.0f, 0.0f, false, 0.0f, 1.0f),
		vertex( 1.0f,  1.0f, 0.0f, false, 1.0f, 1.0f),

		vertex(-1.0f, -1.0f, mPadLeft, true, mPadLeft / mWidth, 0.0f),
		vertex(aLeft, -1.0f, 0.0f, false, 0.0f, 0.0f),
		vertex(-1.0f,  1.0f, mPadLeft, true, mPadLeft / mWidth, 1.0f),
		vertex(aLeft,  1.0f, 0.0f, false, 0.0f, 1.0f),

		vertex(aRight, -1.0f, 0.0f, false, 1.0f, 0.0f),
		vertex(  1.0f, -1.0f, mPadRight, true, 1.0f - mPadRight / mWidth, 0.0f),
		vertex(aRight,  1.0f, 0.0f, false, 1.0f, 1.0f),
		vertex(  1.0f,  1.0f, mPadRight, true, 1.0f - mPadRight / mWidth, 1.0f),
	}};
	glBufferData(GL_ARRAY_BUFFER, sizeof(aVertices), aVertices.data(), GL_DYNAMIC_DRAW);
	glUseProgram(aBackdrop.mProgram);
	glViewport(0, 0, WideBlurSize, WideBlurSize);
	glBindFramebuffer(GL_FRAMEBUFFER, aBackdrop.mFramebuffers[0]);
	PVZ_PERF_COUNT(glFboSwitches, 1);
	glUniform1i(aBackdrop.mPass, 0);
	glUniform2f(aBackdrop.mStep, 0.25f / WideBlurSize, 0.25f / WideBlurSize);
	glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	PVZ_PERF_COUNT(glDrawCalls, 1);
	PVZ_PERF_COUNT(glVertices, 4);

	constexpr float aBlurStep = 2.0f / WideBlurSize;
	glUniform1i(aBackdrop.mPass, 1);
	for (int i = 0; i < 2; ++i)
	{
		glBindFramebuffer(GL_FRAMEBUFFER, aBackdrop.mFramebuffers[1]);
		glBindTexture(GL_TEXTURE_2D, aBackdrop.mTextures[0]);
		glUniform2f(aBackdrop.mStep, aBlurStep, 0.0f);
		glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
		glBindFramebuffer(GL_FRAMEBUFFER, aBackdrop.mFramebuffers[0]);
		glBindTexture(GL_TEXTURE_2D, aBackdrop.mTextures[1]);
		glUniform2f(aBackdrop.mStep, 0.0f, aBlurStep);
		glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
		PVZ_PERF_COUNT(glFboSwitches, 2);
		PVZ_PERF_COUNT(glTexBinds, 2);
		PVZ_PERF_COUNT(glDrawCalls, 2);
		PVZ_PERF_COUNT(glVertices, 8);
	}

	glBindFramebuffer(GL_FRAMEBUFFER, aSavedState.mFramebuffer);
	glViewport(mPixelViewport.mX, aCore.mY, mPixelViewport.mWidth, mPixelViewport.mHeight);
	glBindTexture(GL_TEXTURE_2D, aBackdrop.mTextures[0]);
	glUniform1i(aBackdrop.mPass, 2);
	glDrawArrays(GL_TRIANGLE_STRIP, 4, 4);
	glDrawArrays(GL_TRIANGLE_STRIP, 8, 4);
	PVZ_PERF_COUNT(glFboSwitches, 2);
	PVZ_PERF_COUNT(glTexBinds, 1);
	PVZ_PERF_COUNT(glDrawCalls, 2);
	PVZ_PERF_COUNT(glVertices, 8);
}

void GLInterface::ReleaseWideBackdrop()
{
	if (mWideBackdrop.mProgram)
		glDeleteProgram(mWideBackdrop.mProgram);
	if (mWideBackdrop.mFramebuffers[0] || mWideBackdrop.mFramebuffers[1])
		glDeleteFramebuffers(2, mWideBackdrop.mFramebuffers);
	if (mWideBackdrop.mTextures[0] || mWideBackdrop.mTextures[1])
		glDeleteTextures(2, mWideBackdrop.mTextures);
	if (mWideBackdrop.mCapture)
		glDeleteTextures(1, &mWideBackdrop.mCapture);
	mWideBackdrop = {};
}

namespace
{
struct BattleLightmapGLState
{
	GLint mFramebuffer = 0;
	GLint mViewport[4] = {};
	GLint mProgram = 0;
	GLint mActiveTexture = GL_TEXTURE0;
	GLint mTexture0 = 0;
	GLboolean mBlend = GL_FALSE;
	GLint mBlendSrcRgb = GL_SRC_ALPHA;
	GLint mBlendDstRgb = GL_ONE_MINUS_SRC_ALPHA;
	GLint mBlendSrcAlpha = GL_SRC_ALPHA;
	GLint mBlendDstAlpha = GL_ONE_MINUS_SRC_ALPHA;
	GLboolean mScissor = GL_FALSE;
	GLint mScissorBox[4] = {};
	GLfloat mClearColor[4] = {};
	GLboolean mColorMask[4] = {GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE};
	GLint mArrayBuffer = 0;

	BattleLightmapGLState()
	{
		glGetIntegerv(GL_FRAMEBUFFER_BINDING, &mFramebuffer);
		glGetIntegerv(GL_VIEWPORT, mViewport);
		glGetIntegerv(GL_CURRENT_PROGRAM, &mProgram);
		glGetIntegerv(GL_ACTIVE_TEXTURE, &mActiveTexture);
		glActiveTexture(GL_TEXTURE0);
		glGetIntegerv(GL_TEXTURE_BINDING_2D, &mTexture0);
		mBlend = glIsEnabled(GL_BLEND);
		glGetIntegerv(GL_BLEND_SRC_RGB, &mBlendSrcRgb);
		glGetIntegerv(GL_BLEND_DST_RGB, &mBlendDstRgb);
		glGetIntegerv(GL_BLEND_SRC_ALPHA, &mBlendSrcAlpha);
		glGetIntegerv(GL_BLEND_DST_ALPHA, &mBlendDstAlpha);
		mScissor = glIsEnabled(GL_SCISSOR_TEST);
		glGetIntegerv(GL_SCISSOR_BOX, mScissorBox);
		glGetFloatv(GL_COLOR_CLEAR_VALUE, mClearColor);
		glGetBooleanv(GL_COLOR_WRITEMASK, mColorMask);
		glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &mArrayBuffer);
	}

	~BattleLightmapGLState()
	{
		glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(mFramebuffer));
		PVZ_PERF_COUNT(glFboSwitches, 1);
		glViewport(mViewport[0], mViewport[1], mViewport[2], mViewport[3]);
		glUseProgram(static_cast<GLuint>(mProgram));
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(mTexture0));
		PVZ_PERF_COUNT(glTexBinds, 1);
		glActiveTexture(static_cast<GLenum>(mActiveTexture));
		if (mBlend)
			glEnable(GL_BLEND);
		else
			glDisable(GL_BLEND);
		if (glBlendFuncSeparate)
			glBlendFuncSeparate(
				static_cast<GLenum>(mBlendSrcRgb), static_cast<GLenum>(mBlendDstRgb),
				static_cast<GLenum>(mBlendSrcAlpha), static_cast<GLenum>(mBlendDstAlpha));
		else
			glBlendFunc(static_cast<GLenum>(mBlendSrcRgb), static_cast<GLenum>(mBlendDstRgb));
		PVZ_PERF_COUNT(glBlendChanges, 1);
		if (mScissor)
			glEnable(GL_SCISSOR_TEST);
		else
			glDisable(GL_SCISSOR_TEST);
		glScissor(mScissorBox[0], mScissorBox[1], mScissorBox[2], mScissorBox[3]);
		PVZ_PERF_COUNT(glScissorChanges, 1);
		glClearColor(mClearColor[0], mClearColor[1], mClearColor[2], mClearColor[3]);
		glColorMask(mColorMask[0], mColorMask[1], mColorMask[2], mColorMask[3]);
		glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(mArrayBuffer));
		if (static_cast<GLuint>(mArrayBuffer) == gVbo && gVbo != 0)
			GfxBindMainVertexAttribs();
		gAppliedStateValid = false;
		gAppliedTextureValid = false;
	}
};
} // namespace

namespace
{
constexpr char PoolStripShader[] = R"GLSL(
V2F UV_PREC vec2 v_uv;
V2F float v_depth;
#ifdef VERTEX
VERT_IN vec3 a_position;
VERT_IN UV_PREC vec2 a_uv;
uniform mat4 u_viewProj;
void main() {
	gl_Position = u_viewProj * vec4(a_position.xy, 0.0, 1.0);
	v_uv = a_uv;
	v_depth = a_position.z;
}
#endif
#ifdef FRAGMENT
uniform sampler2D u_texture;
uniform vec2 u_wave;
void main() {
	bool plane = v_depth < 0.0;
	float depth = plane ? v_depth + 2.0 : v_depth;
	float wave = sin(depth * 19.0 + u_wave.x + v_uv.x * 9.0)
	           + 0.42 * sin(depth * 43.0 - u_wave.x * 1.6);
	UV_PREC vec2 uv = vec2(v_uv.x + u_wave.y * wave * (0.35 + depth), v_uv.y);
	vec4 c = TEX2D(u_texture, uv);
	float fade = plane ? 0.58 : 0.66 * (1.0 - smoothstep(0.60, 1.0, depth));
	FRAG_OUT = vec4(c.rgb * vec3(0.79, 0.94, 1.0), c.a) * fade;
}
#endif
)GLSL";
}

void GLInterface::ReleasePoolStrip()
{
	if (mPoolStrip.mFramebuffer && glDeleteFramebuffers)
		glDeleteFramebuffers(1, &mPoolStrip.mFramebuffer);
	if (mPoolStrip.mTexture)
		glDeleteTextures(1, &mPoolStrip.mTexture);
	if (mPoolProgram)
		glDeleteProgram(mPoolProgram);
	mPoolStrip = {};
	mPoolProgram = 0;
}

bool GLInterface::PreparePoolStrip()
{
	if (mPoolStrip.mFramebuffer)
		return true;
#ifdef __ANDROID__
	constexpr int width = 256;
#else
	constexpr int width = 512;
#endif
	mPoolStrip.mUnavailable = true;
	if (MAX_TEXTURE_SIZE < width || !(mPoolProgram = shaderLoad(PoolStripShader)))
		return false;
	(void)glGetError();
	glGenTextures(1, &mPoolStrip.mTexture);
	glGenFramebuffers(1, &mPoolStrip.mFramebuffer);
	if (mPoolStrip.mTexture && mPoolStrip.mFramebuffer)
	{
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, mPoolStrip.mTexture);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
		glBindFramebuffer(GL_FRAMEBUFFER, mPoolStrip.mFramebuffer);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, mPoolStrip.mTexture, 0);
		if (glGetError() == GL_NO_ERROR && glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE)
		{
			mPoolStrip.mWidth = width;
			mPoolStrip.mHeight = 64;
			mPoolStrip.mUnavailable = false;
			return true;
		}
	}
	ReleasePoolStrip();
	mPoolStrip.mUnavailable = true;
	return false;
}

void GLInterface::RenderPoolStrip(std::span<const Rect> rows, const Rect& clip, uint32_t tick, bool movingPlane,
	const std::function<void(int)>& drawRows)
{
	if (rows.empty() || rows.size() > (movingPlane ? 7u : 6u) || mPoolStrip.mUnavailable || !gProgram || !gVbo ||
		!glBindFramebuffer || !glGenFramebuffers || !glDeleteFramebuffers || !glBlendFuncSeparate ||
		!glFramebufferTexture2D || !glCheckFramebufferStatus || mHeight <= 0 || mLogicalWidth <= 0)
		return;
	GfxFlush();
	BattleLightmapGLState saved;
	if (!PreparePoolStrip())
		return;

	const int fixedRows = static_cast<int>(rows.size()) - int(movingPlane);
	const int slice = fixedRows ? (movingPlane ? (fixedRows == 6 ? 42 : 48) : 64) / fixedRows : 0;
	const auto previousState = gDrawState;
	const bool previousFilter = gLinearFilter;
	glBindFramebuffer(GL_FRAMEBUFFER, mPoolStrip.mFramebuffer);
	GLint bound = 0;
	glGetIntegerv(GL_FRAMEBUFFER_BINDING, &bound);
	if (static_cast<GLuint>(bound) != mPoolStrip.mFramebuffer || glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
	{
		ReleasePoolStrip();
		mPoolStrip.mUnavailable = true;
		return;
	}
	glViewport(0, 0, mPoolStrip.mWidth, 64);
	glDisable(GL_SCISSOR_TEST);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	glClearColor(0, 0, 0, 0);
	glClear(GL_COLOR_BUFFER_BIT);
	glEnable(GL_BLEND);
	glUseProgram(gProgram);
	float matrix[16];
	// Slice coordinates increase from the bottom of the texture. Each rig is already flipped.
	MakeOrthoMatrix(0, rows.front().mWidth, 0, 64, -10, 10, matrix);
	glUniformMatrix4fv(gUfViewProjMtx, 1, GL_FALSE, matrix);
	glBindBuffer(GL_ARRAY_BUFFER, gVbo);
	GfxBindMainVertexAttribs();
	gDrawState.scissor.reset();
	gAppliedStateValid = gAppliedTextureValid = false;
	gPoolCapture = true;
	drawRows(slice);
	GfxFlush();
	gPoolCapture = false;
	gDrawState = previousState;
	SetLinearFilter(previousFilter);
	MakeOrthoMatrix(-mPadLeft, mWidth + mPadRight, mHeight, 0, -10, 10, matrix);
	glUniformMatrix4fv(gUfViewProjMtx, 1, GL_FALSE, matrix);

	glBindFramebuffer(GL_FRAMEBUFFER, saved.mFramebuffer);
	glViewport(saved.mViewport[0], saved.mViewport[1], saved.mViewport[2], saved.mViewport[3]);
	Rect bounds = clip.Intersection(GetLogicalViewport());
	if (previousState.scissor)
	{
		const auto& sc = *previousState.scissor;
		glEnable(GL_SCISSOR_TEST);
		glScissor(sc.mX, sc.mY, sc.mWidth, sc.mHeight);
	}
	else
		glDisable(GL_SCISSOR_TEST);
	glUseProgram(mPoolProgram);
	glUniformMatrix4fv(glGetUniformLocation(mPoolProgram, "u_viewProj"), 1, GL_FALSE, matrix);
	glUniform1i(glGetUniformLocation(mPoolProgram, "u_texture"), 0);
	glUniform2f(glGetUniformLocation(mPoolProgram, "u_wave"), (tick % 2000u) * 0.015707963f, 1.35f / rows.front().mWidth);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, mPoolStrip.mTexture);
	glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
	std::array<GLVertex, 42> vertices{};
	int n = 0;
	for (int i = 0; i < static_cast<int>(rows.size()); ++i)
	{
		const Rect& row = rows[i];
		const Rect dst = bounds.Intersection(row);
		if (dst.mWidth <= 0 || dst.mHeight <= 0)
			continue;
		auto vertex = [&](float x, float y) {
			const float depth = (y - row.mY) / row.mHeight;
			const bool plane = i == fixedRows;
			const int pixels = plane ? 64 - i * slice : slice;
			// Negative depth selects the moving plane, whose alpha comes from each sprite.
			return GLVertex{x, y, plane ? depth - 2.f : depth, 0xFFFFFFFFu, (x - row.mX) / row.mWidth,
				(i * slice + 0.5f + depth * (pixels - 1)) / 64.0f, 0, 0, 1, 1};
		};
		const int right = dst.mX + dst.mWidth, bottom = dst.mY + dst.mHeight;
		vertices[n++] = vertex(dst.mX, dst.mY);
		vertices[n++] = vertex(dst.mX, bottom);
		vertices[n++] = vertex(right, dst.mY);
		vertices[n++] = vertex(right, dst.mY);
		vertices[n++] = vertex(dst.mX, bottom);
		vertices[n++] = vertex(right, bottom);
	}
	if (n)
	{
		glBindBuffer(GL_ARRAY_BUFFER, gVbo);
		GfxBindMainVertexAttribs();
		glBufferData(GL_ARRAY_BUFFER, n * sizeof(GLVertex), vertices.data(), GL_DYNAMIC_DRAW);
		glDrawArrays(GL_TRIANGLES, 0, n);
	}
}

bool GLInterface::PrepareBattleLightmap()
{
	if (mBattleLightmap.mUnavailable)
		return false;
	if (!glBindFramebuffer || !glGenFramebuffers || !glDeleteFramebuffers ||
		!glFramebufferTexture2D || !glCheckFramebufferStatus)
	{
		mBattleLightmap.mUnavailable = true;
		return false;
	}

#ifdef __ANDROID__
	constexpr int kTargetW = 256;
	constexpr int kTargetH = 128;
#else
	constexpr int kTargetW = 512;
	constexpr int kTargetH = 256;
#endif
	if (kTargetW > MAX_TEXTURE_SIZE || kTargetH > MAX_TEXTURE_SIZE)
	{
		mBattleLightmap.mUnavailable = true;
		return false;
	}

	if (mBattleLightmap.mFramebuffer && mBattleLightmap.mTexture &&
		mBattleLightmap.mWidth == kTargetW && mBattleLightmap.mHeight == kTargetH)
		return true;

	ReleaseBattleLightmap();
	while (glGetError() != GL_NO_ERROR) {}

	glGenTextures(1, &mBattleLightmap.mTexture);
	glGenFramebuffers(1, &mBattleLightmap.mFramebuffer);
	if (!mBattleLightmap.mTexture || !mBattleLightmap.mFramebuffer)
	{
		ReleaseBattleLightmap();
		mBattleLightmap.mUnavailable = true;
		return false;
	}

	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, mBattleLightmap.mTexture);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, kTargetW, kTargetH, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
	if (glGetError() != GL_NO_ERROR)
	{
		ReleaseBattleLightmap();
		mBattleLightmap.mUnavailable = true;
		return false;
	}

	glBindFramebuffer(GL_FRAMEBUFFER, mBattleLightmap.mFramebuffer);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, mBattleLightmap.mTexture, 0);
	if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
	{
		ReleaseBattleLightmap();
		mBattleLightmap.mUnavailable = true;
		return false;
	}

	mBattleLightmap.mWidth = kTargetW;
	mBattleLightmap.mHeight = kTargetH;
	return true;
}

void GLInterface::ReleaseBattleLightmap()
{
	if (mBattleLightmap.mFramebuffer && glDeleteFramebuffers)
		glDeleteFramebuffers(1, &mBattleLightmap.mFramebuffer);
	if (mBattleLightmap.mTexture)
		glDeleteTextures(1, &mBattleLightmap.mTexture);
	mBattleLightmap.mFramebuffer = 0;
	mBattleLightmap.mTexture = 0;
	mBattleLightmap.mWidth = 0;
	mBattleLightmap.mHeight = 0;
}

bool GLInterface::RenderAndCompositeBattleLightmap(
	MemoryImage* theGlowImage,
	uint8_t theAmbR, uint8_t theAmbG, uint8_t theAmbB,
	float theTransX, float theTransY,
	const Rect& theClipRect,
	std::span<const BattleLightmapLight> theLights)
{
	if (mBattleLightmap.mUnavailable || !gProgram || !gVbo || !theGlowImage ||
		mLogicalWidth <= 0.0f || mHeight <= 0)
		return false;

	// Flush pending draw commands without swapping buffers (timed separately from lighting pass).
	{
		PVZ_PERF_SCOPE(aPreLightFlushTimer, curFrame.preLightFlushNs);
		GfxFlush();
	}

	PVZ_PERF_SCOPE(aLightmapFboTimer, curFrame.lightmapFboNs);

	SetLinearFilter(true);
	if (!CreateImageTexture(theGlowImage) || !theGlowImage->mRenderData ||
		theGlowImage->mRenderData->mTextures.empty())
		return false;
	const auto* aGlowData = theGlowImage->mRenderData;
	const auto& aGlowPiece = aGlowData->mTextures[0];
	const GLuint aGlowTex = aGlowPiece.mTexture;
	if (!aGlowTex)
		return false;
	const float aGlowInvW = 1.0f / static_cast<float>(aGlowPiece.mWidth);
	const float aGlowInvH = 1.0f / static_cast<float>(aGlowPiece.mHeight);
	const float aGlowU0 = aGlowData->mInAtlas ? static_cast<float>(aGlowPiece.mAtlasX) * aGlowInvW : 0.0f;
	const float aGlowV0 = aGlowData->mInAtlas ? static_cast<float>(aGlowPiece.mAtlasY) * aGlowInvH : 0.0f;
	const float aGlowU1 = aGlowU0 + (aGlowData->mInAtlas ? static_cast<float>(aGlowData->mWidth * aGlowData->mTextureScale) * aGlowInvW : aGlowData->mMaxTotalU);
	const float aGlowV1 = aGlowV0 + (aGlowData->mInAtlas ? static_cast<float>(aGlowData->mHeight * aGlowData->mTextureScale) * aGlowInvH : aGlowData->mMaxTotalV);
	const float aGlowBounds[4] = {
		std::min(aGlowU0 + 0.5f * aGlowInvW, (aGlowU0 + aGlowU1) * 0.5f),
		std::min(aGlowV0 + 0.5f * aGlowInvH, (aGlowV0 + aGlowV1) * 0.5f),
		std::max(aGlowU1 - 0.5f * aGlowInvW, (aGlowU0 + aGlowU1) * 0.5f),
		std::max(aGlowV1 - 0.5f * aGlowInvH, (aGlowV0 + aGlowV1) * 0.5f),
	};

	BattleLightmapGLState aSavedState;
	if (!PrepareBattleLightmap())
		return false;

	const float aVpLeft = -mPadLeft;
	const float aVpRight = static_cast<float>(mWidth) + mPadRight;
	const float aVpTop = 0.0f;
	const float aVpBottom = static_cast<float>(mHeight);

	// Pass 1: render ambient base + additive lights into the low-res POT lightmap FBO.
	glBindFramebuffer(GL_FRAMEBUFFER, mBattleLightmap.mFramebuffer);
	PVZ_PERF_COUNT(glFboSwitches, 1);
	glViewport(0, 0, mBattleLightmap.mWidth, mBattleLightmap.mHeight);
	glDisable(GL_SCISSOR_TEST);
	PVZ_PERF_COUNT(glScissorChanges, 1);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	glClearColor(theAmbR / 255.0f, theAmbG / 255.0f, theAmbB / 255.0f, 1.0f);
	glClear(GL_COLOR_BUFFER_BIT);

	glUseProgram(gProgram);
	float anOrtho[16];
	MakeOrthoMatrix(aVpLeft, aVpRight, aVpBottom, aVpTop, -10.0f, 10.0f, anOrtho);
	glUniformMatrix4fv(gUfViewProjMtx, 1, GL_FALSE, anOrtho);
	glUniform1i(gUfTexture, 0);
	glUniform1i(gUfUseTexture, 1);
	glUniform1i(gUfMixedBlend, 0);
	glUniform2f(gUfSharpenTexel, 0.0f, 0.0f);

	glBindBuffer(GL_ARRAY_BUFFER, gVbo);
	GfxBindMainVertexAttribs();

	if (!theLights.empty())
	{
		std::vector<GLVertex> aLightVerts;
		aLightVerts.reserve(theLights.size() * 6);
		for (const auto& aLight : theLights)
		{
			if (aLight.radius <= 0.0f || aLight.intensity <= 0.0f)
				continue;
			const float cx = aLight.x + theTransX;
			const float cy = aLight.y + theTransY;
			const float r = aLight.radius;
			if (cx + r < aVpLeft || cx - r > aVpRight || cy + r < aVpTop || cy - r > aVpBottom)
				continue;
			const int alpha = static_cast<int>(std::lround(std::clamp(aLight.intensity, 0.0f, 1.0f) * 255.0f));
			if (alpha <= 0)
				continue;
			const uint32_t col = Color(aLight.r, aLight.g, aLight.b, alpha).ToGLColor();
			const float x0 = cx - r, y0 = cy - r;
			const float x1 = cx + r, y1 = cy + r;
			aLightVerts.push_back({x0, y0, 0.0f, col, aGlowU0, aGlowV0, aGlowBounds[0], aGlowBounds[1], aGlowBounds[2], aGlowBounds[3]});
			aLightVerts.push_back({x0, y1, 0.0f, col, aGlowU0, aGlowV1, aGlowBounds[0], aGlowBounds[1], aGlowBounds[2], aGlowBounds[3]});
			aLightVerts.push_back({x1, y0, 0.0f, col, aGlowU1, aGlowV0, aGlowBounds[0], aGlowBounds[1], aGlowBounds[2], aGlowBounds[3]});
			aLightVerts.push_back({x1, y0, 0.0f, col, aGlowU1, aGlowV0, aGlowBounds[0], aGlowBounds[1], aGlowBounds[2], aGlowBounds[3]});
			aLightVerts.push_back({x0, y1, 0.0f, col, aGlowU0, aGlowV1, aGlowBounds[0], aGlowBounds[1], aGlowBounds[2], aGlowBounds[3]});
			aLightVerts.push_back({x1, y1, 0.0f, col, aGlowU1, aGlowV1, aGlowBounds[0], aGlowBounds[1], aGlowBounds[2], aGlowBounds[3]});
		}

		if (!aLightVerts.empty())
		{
			glEnable(GL_BLEND);
			glBlendFunc(GL_SRC_ALPHA, GL_ONE);
			glActiveTexture(GL_TEXTURE0);
			glBindTexture(GL_TEXTURE_2D, aGlowTex);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
			glBufferData(GL_ARRAY_BUFFER, sizeof(GLVertex) * aLightVerts.size(), aLightVerts.data(), GL_DYNAMIC_DRAW);
			glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(aLightVerts.size()));
			PVZ_PERF_COUNT(glBlendChanges, 1);
			PVZ_PERF_COUNT(glTexBinds, 1);
			PVZ_PERF_COUNT(glDrawCalls, 1);
			PVZ_PERF_COUNT(glVertices, aLightVerts.size());
		}
	}

	// Pass 2: composite lightmap back onto the world layer with Multiply blending.
	glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(aSavedState.mFramebuffer));
	PVZ_PERF_COUNT(glFboSwitches, 1);
	glViewport(aSavedState.mViewport[0], aSavedState.mViewport[1], aSavedState.mViewport[2], aSavedState.mViewport[3]);
	if (aSavedState.mScissor)
	{
		glEnable(GL_SCISSOR_TEST);
		glScissor(aSavedState.mScissorBox[0], aSavedState.mScissorBox[1], aSavedState.mScissorBox[2], aSavedState.mScissorBox[3]);
	}
	else
	{
		glDisable(GL_SCISSOR_TEST);
	}
	PVZ_PERF_COUNT(glScissorChanges, 1);

	const float qx0 = std::max(aVpLeft, static_cast<float>(theClipRect.mX));
	const float qy0 = std::max(aVpTop, static_cast<float>(theClipRect.mY));
	const float qx1 = std::min(aVpRight, static_cast<float>(theClipRect.mX + theClipRect.mWidth));
	const float qy1 = std::min(aVpBottom, static_cast<float>(theClipRect.mY + theClipRect.mHeight));
	if (qx1 > qx0 && qy1 > qy0)
	{
		const float u0 = (qx0 - aVpLeft) / mLogicalWidth;
		const float u1 = (qx1 - aVpLeft) / mLogicalWidth;
		const float vTop = 1.0f - (qy0 - aVpTop) / static_cast<float>(mHeight);
		const float vBot = 1.0f - (qy1 - aVpTop) / static_cast<float>(mHeight);

		glEnable(GL_BLEND);
		glBlendFunc(GL_DST_COLOR, GL_ZERO);
		glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, mBattleLightmap.mTexture);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

		const uint32_t aWhite = Color::White.ToGLColor();
		const std::array<GLVertex, 4> aQuadVerts = {{
			{qx0, qy0, 0.0f, aWhite, u0, vTop, kSentinelUvBounds[0], kSentinelUvBounds[1], kSentinelUvBounds[2], kSentinelUvBounds[3]},
			{qx0, qy1, 0.0f, aWhite, u0, vBot, kSentinelUvBounds[0], kSentinelUvBounds[1], kSentinelUvBounds[2], kSentinelUvBounds[3]},
			{qx1, qy0, 0.0f, aWhite, u1, vTop, kSentinelUvBounds[0], kSentinelUvBounds[1], kSentinelUvBounds[2], kSentinelUvBounds[3]},
			{qx1, qy1, 0.0f, aWhite, u1, vBot, kSentinelUvBounds[0], kSentinelUvBounds[1], kSentinelUvBounds[2], kSentinelUvBounds[3]},
		}};
		glBufferData(GL_ARRAY_BUFFER, sizeof(aQuadVerts), aQuadVerts.data(), GL_DYNAMIC_DRAW);
		glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
		PVZ_PERF_COUNT(glBlendChanges, 1);
		PVZ_PERF_COUNT(glTexBinds, 1);
		PVZ_PERF_COUNT(glDrawCalls, 1);
		PVZ_PERF_COUNT(glVertices, 4);
	}

	return true;
}

void GLInterface::DiscardLostContext()
{
	gDrawCommands.clear();
	gNumVertices = 0;
	gBatchKind = GfxBatchKind::None;
	gLastFlushReason = GfxFlushReason::FrameStart;
	gAppliedStateValid = false;
	gAppliedTextureValid = false;
	gVbo = 0;
	gQuadIndexBuffer = 0;
	gGpuAtlas.ResetMetadata();
	mWideBackdrop = {};
	mWideBackdropPending = false;
	mBattleLightmap = {};
	mPoolStrip = {};
	mPoolProgram = 0;

	// Old texture names belong to the lost GL namespace. The existing image
	// sources and CPU-side caches can upload again on their next draw.
	std::scoped_lock lock(mCritSect);
	for (auto* image : mImageSet)
	{
		image->mRenderData->mTextures.clear();
		delete image->mRenderData;
		image->mRenderData = nullptr;
	}
	mImageSet.clear();
}

void GLInterface::FillFullScreenRect(const Color& theColor, int theDrawMode)
{
	const auto aPreviousClip = gDrawState.scissor;
	SetScreenClip(nullptr);
	FillRectF(-mPadLeft, 0, mLogicalWidth, static_cast<float>(mHeight), theColor, theDrawMode, false);
	gDrawState.scissor = aPreviousClip;
}

int GLInterface::Init(bool IsWindowed)
{
	GfxFlush();
	ReleaseWideBackdrop();
	ReleasePoolStrip();
	ReleaseBattleLightmap();
	gGpuAtlas.ReleaseAll();
	mBattleLightmap.mUnavailable = false;
	PlatformGLInit();

	gHighpFragSupported = true;
	if (!gDesktopGLFallback && glGetShaderPrecisionFormat)
	{
		GLint aRange[2] = {};
		GLint aPrecision = 0;
		glGetShaderPrecisionFormat(GL_FRAGMENT_SHADER, GL_HIGH_FLOAT, aRange, &aPrecision);
		if (aPrecision < 23)
			gHighpFragSupported = false;
	}

	gProgram = shaderLoad(SHADER_CODE);
	if (gProgram == 0)
	{
		mApp->Shutdown();
		return 0;
	}
	gUfViewProjMtx = glGetUniformLocation(gProgram, "u_viewProj");
	gUfTexture     = glGetUniformLocation(gProgram, "u_texture");
	gUfUseTexture  = glGetUniformLocation(gProgram, "u_useTexture");
	gUfMixedBlend  = glGetUniformLocation(gProgram, "u_mixedBlend");
	gUfSharpenTexel = glGetUniformLocation(gProgram, "u_sharpenTexel");

	if (gVbo != 0)
	{
		glDeleteBuffers(1, &gVbo);
		gVbo = 0;
	}
	glGenBuffers(1, &gVbo);
	glBindBuffer(GL_ARRAY_BUFFER, gVbo);
	glBufferData(GL_ARRAY_BUFFER, sizeof(GLVertex) * MAX_VERTICES, nullptr, GL_DYNAMIC_DRAW);

	if (gQuadIndexBuffer != 0)
	{
		glDeleteBuffers(1, &gQuadIndexBuffer);
		gQuadIndexBuffer = 0;
	}
	glGenBuffers(1, &gQuadIndexBuffer);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gQuadIndexBuffer);
	{
		std::vector<uint16_t> aQuadIndices(MAX_QUAD_INDICES);
		for (int q = 0; q < MAX_QUADS; ++q)
		{
			const uint16_t base = static_cast<uint16_t>(q * 4);
			aQuadIndices[q * 6 + 0] = static_cast<uint16_t>(base + 0);
			aQuadIndices[q * 6 + 1] = static_cast<uint16_t>(base + 1);
			aQuadIndices[q * 6 + 2] = static_cast<uint16_t>(base + 2);
			aQuadIndices[q * 6 + 3] = static_cast<uint16_t>(base + 2);
			aQuadIndices[q * 6 + 4] = static_cast<uint16_t>(base + 1);
			aQuadIndices[q * 6 + 5] = static_cast<uint16_t>(base + 3);
		}
		glBufferData(GL_ELEMENT_ARRAY_BUFFER,
			static_cast<GLsizeiptr>(aQuadIndices.size() * sizeof(uint16_t)),
			aQuadIndices.data(), GL_STATIC_DRAW);
	}

	GfxBindMainVertexAttribs();

	int aMaxSize;
	glGetIntegerv(GL_MAX_TEXTURE_SIZE, &aMaxSize);
	MAX_TEXTURE_SIZE = aMaxSize;
	gGpuAtlas.Init(aMaxSize, gHighpFragSupported);

	glClearColor(0, 0, 0, 1);
	glClear(GL_COLOR_BUFFER_BIT);

	gTextureSizeMustBePow2 = false;
	gMinTextureWidth  = 8;
	gMinTextureHeight = 8;
	gMaxTextureWidth  = aMaxSize;
	gMaxTextureHeight = aMaxSize;
	gSupportedPixelFormats = PixelFormat_A8R8G8B8 | PixelFormat_A4R4G4B4 | PixelFormat_R5G6B5 | PixelFormat_Palette8;
	gLinearFilter = false;

	glUseProgram(gProgram);
	float ortho[16];
	MakeOrthoMatrix(0, (float)mWidth, (float)mHeight, 0, -10, 10, ortho);
	glUniformMatrix4fv(gUfViewProjMtx, 1, GL_FALSE, ortho);
	glUniform1i(gUfTexture, 0);
	glUniform1i(gUfMixedBlend, 0);
	gDrawState = {};
	gAppliedStateValid = false;
	gAppliedTextureValid = false;

	glEnable(GL_BLEND);
	glDisable(GL_DITHER);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_CULL_FACE);
	glDisable(GL_FRAMEBUFFER_SRGB); // Prevent double gamma correction (already sRGB passthrough)
	glGetError(); // clear GL_INVALID_ENUM on pure GLES implementations

	mRGBBits   = 32;
	mRedBits   = 8; mGreenBits = 8; mBlueBits  = 8;
	mRedShift  = 0; mGreenShift = 8; mBlueShift = 16;
	mRedMask   = 0xFFu << mRedShift;
	mGreenMask = 0xFFu << mGreenShift;
	mBlueMask  = 0xFFu << mBlueShift;

	SetVideoOnlyDraw(false);
	mViewportInitialized = false;
	UpdateViewport();
	return 1;
}

bool GLInterface::Redraw(Rect*)
{
	Flush();
	return true;
}

void GLInterface::SetVideoOnlyDraw(bool)
{
	mScreenImage = std::make_unique<GLImage>(this);
	mScreenImage->mWidth  = mWidth;
	mScreenImage->mHeight = mHeight;
	mScreenImage->SetImageMode(false, false);
}

void GLInterface::SetCursorPos(int x, int y)
{
	mNextCursorX = x;
	mNextCursorY = y;
}

bool GLInterface::PreDraw()
{
	gSharpenTextures = mSharpenTextures;
	SetMixedBlendMode(false);
	SetBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	return true;
}

void GLInterface::Flush()
{
	{
		PVZ_PERF_SCOPE(aTailFlushTimer, curFrame.tailFlushBackdropNs);
		GfxFlush(GfxFlushReason::FrameStart);
		if (mWideBackdropPending)
		{
			mWideBackdropPending = false;
			if (!mPanoramicViewport && (mPadLeft > 0.0f || mPadRight > 0.0f))
				CompositeWideBackdrop();
		}
	}
	{
		PVZ_PERF_SCOPE(aPresentSwapTimer, curFrame.presentSwapNs);
#ifdef __SWITCH__
		eglSwapBuffers(mApp->mWindow, mApp->mSurface);
#else
		SDL_GL_SwapWindow(mApp->mWindow.get());
#endif
	}
	glDisable(GL_SCISSOR_TEST);
	gAppliedStateValid = false;
	gLastFlushReason = GfxFlushReason::FrameStart;
#ifndef __EMSCRIPTEN__
	// Clear back buffer after swap (content undefined)
	glClear(GL_COLOR_BUFFER_BIT);
#endif // Emscripten: browser composites after rAF, no clear needed
	ReanimatorBeginRenderFrame();
	PVZ_PERF_PRESENT_END();
}

bool GLInterface::CreateImageTexture(MemoryImage *theImage)
{
	if (theImage->mRenderData == nullptr)
	{
		theImage->mRenderData = new TextureData();
		std::scoped_lock lk(mCritSect);
		mImageSet.insert(theImage);
	}

	TextureData *data = theImage->mRenderData;
	data->CheckCreateTextures(theImage);

	return data->mPixelFormat != PixelFormat_Unknown;
}

bool GLInterface::RecoverBits(MemoryImage* theImage)
{
	if (!theImage || !theImage->mRenderData) return false;
	if (!glGenFramebuffers || !glBindFramebuffer || !glFramebufferTexture2D ||
		!glCheckFramebufferStatus || !glDeleteFramebuffers)
		return false;
	GfxFlush();
	gAppliedTextureValid = false;

	TextureData* data = theImage->mRenderData;
	if (data->mTextureScale != 1 || data->mBitsChangedCount != theImage->mBitsChangedCount) return false;
	if (data->mPixelFormat == PixelFormat_Unknown || data->mTextures.empty() ||
		data->mTexVecWidth <= 0 || data->mTexVecHeight <= 0)
		return false;
	if (data->mPixelFormat != PixelFormat_A8R8G8B8 && !theImage->mFilePath.empty()) return false;

	GLint prevFbo = 0;
	glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);

	for (int row = 0; row < data->mTexVecHeight; row++)
	{
		for (int col = 0; col < data->mTexVecWidth; col++)
		{
			TextureDataPiece &piece = data->mTextures[row * data->mTexVecWidth + col];
			int offx = col * data->mTexPieceWidth;
			int offy = row * data->mTexPieceHeight;
			int w = std::min(theImage->mWidth  - offx, piece.mIsAtlas ? data->mTexPieceWidth : piece.mWidth);
			int h = std::min(theImage->mHeight - offy, piece.mIsAtlas ? data->mTexPieceHeight : piece.mHeight);

			glActiveTexture(GL_TEXTURE0);
			glBindTexture(GL_TEXTURE_2D, piece.mTexture);

			// FBO readback (ES 2.0 has no glGetTexImage)
			GLuint fbo = 0;
			glGenFramebuffers(1, &fbo);
			glBindFramebuffer(GL_FRAMEBUFFER, fbo);
			glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, piece.mTexture, 0);

			if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
			{
				glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(prevFbo));
				glDeleteFramebuffers(1, &fbo);
				return false;
			}

			std::vector<uint32_t> buf(w * h);
			glReadPixels(piece.mAtlasX, piece.mAtlasY, w, h, GL_RGBA, GL_UNSIGNED_BYTE, buf.data());

			glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(prevFbo));
			glDeleteFramebuffers(1, &fbo);

			uint32_t* dst = theImage->GetBits() + offy * theImage->GetWidth() + offx;
			const uint32_t* src = buf.data();
			for (int r = 0; r < h; r++)
			{
				for (int c = 0; c < w; c++)
					dst[c] = RgbaToArgb(src[c]);
				src += w;
				dst += theImage->GetWidth();
			}
		}
	}
	return true;
}

void GLInterface::PushTransform(const SexyMatrix3 &theTransform, bool concatenate)
{
	if (mTransformStack.empty() || !concatenate)
		mTransformStack.push_back(theTransform);
	else
		mTransformStack.push_back(theTransform * mTransformStack.back());
}

void GLInterface::PopTransform()
{
	if (!mTransformStack.empty())
		mTransformStack.pop_back();
}

void GLInterface::Blt(Image* theImage, float theX, float theY,
	const Rect& theSrcRect, const Color& theColor, int theDrawMode, bool linearFilter)
{
	if (!mTransformStack.empty())
	{
		BltClipF(theImage, theX, theY, theSrcRect, nullptr, theColor, theDrawMode, linearFilter);
		return;
	}
	if (!PreDraw()) return;

	MemoryImage* mem = (MemoryImage*)theImage;
	SetLinearFilter(linearFilter);
	if (!CreateImageTexture(mem)) return;

	SetDrawMode(theDrawMode);
	mem->mRenderData->Blt(theX, theY, theSrcRect, theColor);
}

void GLInterface::BltClipF(Image* theImage, float theX, float theY,
	const Rect& theSrcRect, const Rect *theClipRect, const Color& theColor, int theDrawMode, bool linearFilter)
{
	SexyTransform2D t;
	t.Translate(theX, theY);
	BltTransformed(theImage, theClipRect, theColor, theDrawMode, theSrcRect, t, linearFilter);
}

void GLInterface::BltMirror(Image* theImage, float theX, float theY,
	const Rect& theSrcRect, const Color& theColor, int theDrawMode, bool linearFilter)
{
	SexyTransform2D t;
	t.Translate(-theSrcRect.mWidth, 0);
	t.Scale(-1, 1);
	t.Translate(theX, theY);
	BltTransformed(theImage, nullptr, theColor, theDrawMode, theSrcRect, t, linearFilter);
}

void GLInterface::StretchBlt(Image* theImage, const Rect& theDestRect,
	const Rect& theSrcRect, const Rect* theClipRect, const Color &theColor,
	int theDrawMode, bool fastStretch, bool mirror)
{
	float xs = (float)theDestRect.mWidth  / theSrcRect.mWidth;
	float ys = (float)theDestRect.mHeight / theSrcRect.mHeight;

	SexyTransform2D t;
	if (mirror)
	{
		t.Translate(-theSrcRect.mWidth, 0);
		t.Scale(-xs, ys);
	}
	else
		t.Scale(xs, ys);

	t.Translate(theDestRect.mX, theDestRect.mY);
	BltTransformed(theImage, theClipRect, theColor, theDrawMode, theSrcRect, t, !fastStretch);
}

void GLInterface::BltRotated(Image* theImage, float theX, float theY,
	const Rect* theClipRect, const Color& theColor, int theDrawMode,
	double theRot, float theRotCenterX, float theRotCenterY, const Rect& theSrcRect)
{
	SexyTransform2D t;
	t.Translate(-theRotCenterX, -theRotCenterY);
	t.RotateRad(theRot);
	t.Translate(theX + theRotCenterX, theY + theRotCenterY);
	BltTransformed(theImage, theClipRect, theColor, theDrawMode, theSrcRect, t, true);
}

void GLInterface::BltTransformed(Image* theImage, const Rect* theClipRect,
	const Color& theColor, int theDrawMode, const Rect &theSrcRect,
	const SexyMatrix3 &theTransform, bool linearFilter, float theX, float theY, bool center)
{
	if (!PreDraw()) return;

	MemoryImage* mem = (MemoryImage*)theImage;
	SetLinearFilter(linearFilter);
	if (!CreateImageTexture(mem)) return;

	SetDrawMode(theDrawMode);
	TextureData *data = mem->mRenderData;

	if (!mTransformStack.empty())
	{
		if (theX != 0 || theY != 0)
		{
			SexyTransform2D t;
			if (center) t.Translate(-theSrcRect.mWidth / 2.0f, -theSrcRect.mHeight / 2.0f);
			t = theTransform * t;
			t.Translate(theX, theY);
			t = mTransformStack.back() * t;
			data->BltTransformed(t, theSrcRect, theColor, theClipRect);
		}
		else
		{
			SexyTransform2D t = mTransformStack.back() * theTransform;
			data->BltTransformed(t, theSrcRect, theColor, theClipRect, theX, theY, center);
		}
	}
	else
	{
		data->BltTransformed(theTransform, theSrcRect, theColor, theClipRect, theX, theY, center);
	}
}

void GLInterface::DrawLine(double x1, double y1, double x2, double y2,
	const Color& theColor, int theDrawMode)
{
	if (!PreDraw()) return;
	SetDrawMode(theDrawMode);

	float fx1 = x1, fy1 = y1, fx2 = x2, fy2 = y2;
	if (!mTransformStack.empty())
	{
		SexyVector2 p1(x1, y1), p2(x2, y2);
		p1 = mTransformStack.back() * p1;
		p2 = mTransformStack.back() * p2;
		fx1 = p1.x; fy1 = p1.y; fx2 = p2.x; fy2 = p2.y;
	}

	gDrawState.useTexture = 0;
	uint32_t c = theColor.ToGLColor();
	// Emit two GL_LINES segments identical to the 3-vertex GL_LINE_STRIP so adjacent DrawLine calls merge.
	GLVertex v[4] = {
		{ fx1, fy1, 0, c, 0, 0, kSentinelUvBounds[0], kSentinelUvBounds[1], kSentinelUvBounds[2], kSentinelUvBounds[3] },
		{ fx2, fy2, 0, c, 0, 0, kSentinelUvBounds[0], kSentinelUvBounds[1], kSentinelUvBounds[2], kSentinelUvBounds[3] },
		{ fx2, fy2, 0, c, 0, 0, kSentinelUvBounds[0], kSentinelUvBounds[1], kSentinelUvBounds[2], kSentinelUvBounds[3] },
		{ fx2 + 0.5f, fy2 + 0.5f, 0, c, 0, 0, kSentinelUvBounds[0], kSentinelUvBounds[1], kSentinelUvBounds[2], kSentinelUvBounds[3] },
	};
	GfxBegin(GfxBatchKind::Lines);
	GfxAddVertices(v, 4);
	GfxEnd();
}

void GLInterface::FillRect(const Rect& theRect, const Color& theColor, int theDrawMode)
{
	FillRectF(static_cast<float>(theRect.mX), static_cast<float>(theRect.mY),
		static_cast<float>(theRect.mWidth), static_cast<float>(theRect.mHeight), theColor, theDrawMode, true);
}

void GLInterface::FillRectF(float x, float y, float w, float h, const Color& theColor, int theDrawMode, bool theApplyTransform)
{
	if (!PreDraw()) return;
	SetDrawMode(theDrawMode);
	uint32_t c = theColor.ToGLColor();

	GLVertex v[4] = {
		{ x,     y,     0, c, 0, 0, kSentinelUvBounds[0], kSentinelUvBounds[1], kSentinelUvBounds[2], kSentinelUvBounds[3] },
		{ x,     y + h, 0, c, 0, 0, kSentinelUvBounds[0], kSentinelUvBounds[1], kSentinelUvBounds[2], kSentinelUvBounds[3] },
		{ x + w, y,     0, c, 0, 0, kSentinelUvBounds[0], kSentinelUvBounds[1], kSentinelUvBounds[2], kSentinelUvBounds[3] },
		{ x + w, y + h, 0, c, 0, 0, kSentinelUvBounds[0], kSentinelUvBounds[1], kSentinelUvBounds[2], kSentinelUvBounds[3] },
	};

	if (theApplyTransform && !mTransformStack.empty())
	{
		SexyVector2 p[4] = { {x, y}, {x, y+h}, {x+w, y}, {x+w, y+h} };
		for (int i = 0; i < 4; i++)
		{
			p[i] = mTransformStack.back() * p[i];
			v[i].sx = p[i].x;
			v[i].sy = p[i].y;
		}
	}

	gDrawState.useTexture = 0;
	GfxBegin(GfxBatchKind::IndexedQuads);
	GfxAddVertices(v, 4);
	GfxEnd();
}

void GLInterface::DrawTriangle(const TriVertex &p1, const TriVertex &p2, const TriVertex &p3,
	const Color &theColor, int theDrawMode)
{
	if (!PreDraw()) return;
	SetDrawMode(theDrawMode);

	uint32_t c = theColor.ToGLColor();
	gDrawState.useTexture = 0;

	GLVertex v[3] = {
		{ p1.x, p1.y, 0, GetColorFromTriVertex(p1, c), 0, 0, kSentinelUvBounds[0], kSentinelUvBounds[1], kSentinelUvBounds[2], kSentinelUvBounds[3] },
		{ p2.x, p2.y, 0, GetColorFromTriVertex(p2, c), 0, 0, kSentinelUvBounds[0], kSentinelUvBounds[1], kSentinelUvBounds[2], kSentinelUvBounds[3] },
		{ p3.x, p3.y, 0, GetColorFromTriVertex(p3, c), 0, 0, kSentinelUvBounds[0], kSentinelUvBounds[1], kSentinelUvBounds[2], kSentinelUvBounds[3] },
	};
	GfxBegin(GfxBatchKind::Triangles);
	GfxAddVertices(v, 3);
	GfxEnd();
}

void GLInterface::DrawTriangleTex(const TriVertex &p1, const TriVertex &p2, const TriVertex &p3,
	const Color &theColor, int theDrawMode, Image *theTexture, bool blend)
{
	TriVertex arr[1][3] = { {p1, p2, p3} };
	DrawTrianglesTex(arr, 1, theColor, theDrawMode, theTexture, blend);
}

void GLInterface::DrawTrianglesTex(const TriVertex theVertices[][3], int theNumTriangles,
	const Color &theColor, int theDrawMode, Image *theTexture, float tx, float ty, bool blend)
{
	if (!PreDraw()) return;

	MemoryImage* mem = (MemoryImage*)theTexture;
	SetLinearFilter(blend);
	if (!CreateImageTexture(mem)) return;

	SetDrawMode(theDrawMode);

	uint32_t c = theColor.ToGLColor();
	bool clampUv = (mem->mRenderFlags & RenderImageFlag_Repeat) == 0;
	mem->mRenderData->BltTriangles(theVertices, theNumTriangles, c, tx, ty, clampUv);
}

void GLInterface::DrawTrianglesTexMixed(const TriVertex theVertices[][3], int theNumTriangles,
	const Color &theColor, Image *theTexture, const uint8_t* theDrawModes, float tx, float ty, bool blend)
{
	if (!PreDraw()) return;

	MemoryImage* mem = (MemoryImage*)theTexture;
	SetLinearFilter(blend);
	if (!CreateImageTexture(mem)) return;

	SetMixedBlendMode(true);
	SetBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

	uint32_t c = theColor.ToGLColor();
	bool clampUv = (mem->mRenderFlags & RenderImageFlag_Repeat) == 0;
	mem->mRenderData->BltTriangles(theVertices, theNumTriangles, c, tx, ty, clampUv, theDrawModes);

	SetMixedBlendMode(false);
	SetBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void GLInterface::DrawTrianglesTexStrip(const TriVertex theVertices[], int theNumTriangles,
	const Color &theColor, int theDrawMode, Image *theTexture, float tx, float ty, bool blend)
{
	TriVertex batch[100][3];
	int done = 0;
	while (done < theNumTriangles)
	{
		int n = std::min(100, theNumTriangles - done);
		for (int i = 0; i < n; i++)
		{
			batch[i][0] = theVertices[done];
			batch[i][1] = theVertices[done + 1];
			batch[i][2] = theVertices[done + 2];
			done++;
		}
		DrawTrianglesTex(batch, n, theColor, theDrawMode, theTexture, tx, ty, blend);
	}
}

void GLInterface::FillPoly(const Point theVertices[], int theNumVertices,
	const Rect *theClipRect, const Color &theColor, int theDrawMode, int tx, int ty)
{
	if (theNumVertices < 3) return;
	if (!PreDraw()) return;
	SetDrawMode(theDrawMode);

	uint32_t c = theColor.ToGLColor();
	gDrawState.useTexture = 0;

	VertexList vl;
	for (int i = 0; i < theNumVertices; i++)
	{
		GLVertex v = { theVertices[i].mX + (float)tx, theVertices[i].mY + (float)ty, 0, c, 0, 0, kSentinelUvBounds[0], kSentinelUvBounds[1], kSentinelUvBounds[2], kSentinelUvBounds[3] };
		if (!mTransformStack.empty())
		{
			SexyVector2 p(v.sx, v.sy);
			p = mTransformStack.back() * p;
			v.sx = p.x; v.sy = p.y;
		}
		vl.push_back(v);
	}

	if (theClipRect)
		DrawPolyClipped(theClipRect, vl);
	else
	{
		GfxBegin(GfxBatchKind::TriangleFan);
		GfxAddVertices(vl);
		GfxEnd();
	}
}
