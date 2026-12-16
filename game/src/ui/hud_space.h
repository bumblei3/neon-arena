// hud_space.h - Aspect-correct projection for HUD, menus and text
//
// All 2D overlay code lays out in a 16:9 box spanning -1..1 on both axes.
// Mapping that box straight onto the window stretched it on any other
// aspect (21:9 ultrawide, 16:10). hudOrtho() widens the visible range on
// the long axis instead, so the 16:9 layout stays undistorted and
// centered; wider windows get extra margin at the sides, taller ones at
// the top and bottom. At 16:9 it is exactly the old ortho(-1, 1, -1, 1).
#pragma once
#include "core/game_math.h"

constexpr float HUD_REFERENCE_ASPECT = 16.0f / 9.0f;

inline float& hudAspect() {
    static float aspect = HUD_REFERENCE_ASPECT;
    return aspect;
}

// Called by the renderer whenever the drawable size changes.
inline void setHudViewport(int width, int height) {
    if (width > 0 && height > 0) hudAspect() = (float)width / (float)height;
}

// Grows what is drawn about a point that stays put (a screen corner), for
// the HUD SIZE option. Renderer::setHudZoom sets it for a group of things.
struct HudZoom { float x = 0.0f, y = 0.0f, scale = 1.0f; };
inline HudZoom& hudZoom() {
    static HudZoom zoom;
    return zoom;
}
constexpr float HUD_LARGE = 1.3f;

inline Mat4 hudOrtho() {
    const float a = hudAspect();
    const float sx = a > HUD_REFERENCE_ASPECT ? a / HUD_REFERENCE_ASPECT : 1.0f;
    const float sy = a < HUD_REFERENCE_ASPECT ? HUD_REFERENCE_ASPECT / a : 1.0f;
    const HudZoom z = hudZoom();
    auto back = [&](float edge, float at) { return at + (edge - at) / z.scale; };
    return Mat4::ortho(back(-sx, z.x), back(sx, z.x), back(-sy, z.y), back(sy, z.y), -1.0f, 1.0f);
}
