#pragma once

#include "BattleHud.h"
#include "graphics/TriVertex.h"
#include "LawnEnvironment.h"
#include "../../PvzpLib/Reanimator.h"

namespace PuppeteerVisuals
{
inline bool InDarkness(float x, float y, int alpha, std::span<const LawnEnvironment::LightSource> lights)
{
	if (alpha < 180) return false;
	for (const auto& light : lights)
	{
		const float dx = x - light.x, dy = y - light.y;
		if (dx * dx + dy * dy <= float(light.radiusPx) * light.radiusPx)
			return false;
	}
	return true;
}

struct HudLayers
{
	bool prototypeHealth, standardHealth, elements;
};

inline constexpr HudLayers Layers(bool prototype, bool showHealth, bool showElements)
{
	return {prototype && showHealth, !prototype && showHealth, showElements};
}

inline bool Visible(float altitude, bool fog, bool dark, bool bush, float opacity)
{
	return altitude <= 350.0f && !fog && !dark && !bush && opacity >= 180.0f;
}

inline Sexy::Rect Layout(float x, float y, float altitude, bool tallRig)
{
	// Reserve the seed bank plus the element/death-mark strip above the frame.
	return {std::clamp(int(std::lround(x)) + 12, 8, 716),
		std::clamp(int(std::lround(y - altitude)) - 36 - (tallRig ? 105 : 0), 112, 564), 76, 7};
}

inline void DrawHealth(Sexy::Graphics& g, Sexy::Rect rect, float ratio, bool shielded)
{
	const int x = rect.mX, y = rect.mY, w = rect.mWidth, h = rect.mHeight;
	BattleHud::DrawBeveledRect(&g, x, y, w, h, 1, BattleHud::COLOR_HUD_FRAME);
	BattleHud::DrawHBarFill(&g, x + 1, y + 1, w - 2, h - 2, ratio,
		shielded ? Sexy::Color(130, 180, 240) : Sexy::Color(245, 175, 65));
	if (shielded)
		BattleHud::DrawBeveledOutline(&g, x - 1, y - 1, w + 2, h + 2, 2, Sexy::Color(65, 130, 220, 210));
}

struct PrototypeStringPoint
{
    float x,y;
};

inline PrototypeStringPoint PrototypeAnchor(Reanimation* body,const char* track,float x,float y)
{
    if (!body || !body->TrackExists(track))
        return {x,y};
    Sexy::SexyTransform2D matrix;
    body->GetTrackMatrix(body->FindTrackIndex(track),matrix);
    if (!std::isfinite(matrix.m02) || !std::isfinite(matrix.m12))
        return {x,y};
    return {matrix.m02,matrix.m12};
}

inline void DrawPrototypeString(Sexy::Graphics& g,PrototypeStringPoint a,PrototypeStringPoint b,float phase)
{
    const float dx=b.x-a.x,dy=b.y-a.y;
    const float length=std::sqrt(dx*dx+dy*dy);
    if(length<1.0f) return;
    const float sag=std::min(10.0f,length*0.045f);
    const float sway=std::sin(phase)*std::min(2.5f,length*0.012f);
    constexpr int segments=16;
    auto point=[&](int i)
    {
        const float u=static_cast<float>(i)/segments;
        const float bend=4.0f*u*(1.0f-u);
        return PrototypeStringPoint{a.x+dx*u+sway*bend,a.y+dy*u+sag*bend};
    };
    if (!Sexy::IMAGE_WHITEPIXEL) return;
    Sexy::TriVertex mesh[segments * 4][3];
    int n = 0;
    for (int pass = 0; pass < 2; ++pass)
    {
        const uint32_t color = pass ? 0xCDCDB77Eu : 0xAF34261Du;
        const float offset = pass ? 0.0f : 0.65f;
        const float nx = -dy * 0.55f / length, ny = dx * 0.55f / length;
        auto edge = [&](int i, float side) -> Sexy::TriVertex {
            const auto p = point(i);
            return {p.x + offset + nx * side, p.y + offset + ny * side, 0.5f, 0.5f, color};
        };
        for (int i = 1; i <= segments; ++i)
        {
            mesh[n][0] = edge(i-1, -1);
            mesh[n][1] = edge(i, -1);
            mesh[n++][2] = edge(i, 1);
            mesh[n][0] = edge(i-1, -1);
            mesh[n][1] = edge(i, 1);
            mesh[n++][2] = edge(i-1, 1);
        }
    }
    g.DrawTrianglesTex(Sexy::IMAGE_WHITEPIXEL, mesh, n);
}

// Local matrices are character-relative. Replica matrices already include world translation.
struct Rig
{
    Reanimation* body;
    float x, y;
    bool world = false;

    PrototypeStringPoint Anchor(const char* name, float dx, float dy) const
    {
        if (world) return PrototypeAnchor(body, name, x + dx, y + dy);
        const auto p = PrototypeAnchor(body, name, dx, dy);
        return {x + p.x, y + p.y};
    }
};

inline void DrawLift(Sexy::Graphics& g, Rig boss, float phase)
{
    const auto shoulder = boss.Anchor("anchor_shoulder", 65, 35);
    const auto head = boss.Anchor("anchor_head", 45, 10);
    DrawPrototypeString(g, {shoulder.x, -420}, shoulder, phase);
    DrawPrototypeString(g, {head.x, -420}, head, phase + 1);
}

inline void DrawTethers(Sexy::Graphics& g, Rig boss, Rig puppet, float phase)
{
    const auto source = boss.Anchor("anchor_controller", 20, 45);
    DrawPrototypeString(g, source, puppet.Anchor("anchor_shoulder", 65, 40), phase);
    DrawPrototypeString(g, {source.x - 3, source.y + 1}, puppet.Anchor("anchor_controller", 20, 65), phase + 1.3f);
}
}
