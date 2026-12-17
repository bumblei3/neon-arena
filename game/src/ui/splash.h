// splash.h - the title card at start-up (pure timing, testable)
//
// Shown once when the game starts without arguments (main.cpp; --splash
// forces it for screenshots). Any key, click or pad button skips it.
// A dark band across the screen opens over the menu's orbiting arena, the
// title fades in, a line sweeps out under it, the subtitle follows; then
// the band folds shut into a line (like an old tube going off) and the
// menu is there. Overlay quads have no alpha, so the band opens and shuts
// instead of fading.
#pragma once

namespace Splash {

constexpr float SECONDS = 2.8f;
constexpr float BAND_HALF = 0.26f;  // half height of the open band (HUD units)

inline float clamp01(float v) { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }
inline float smooth(float v) { v = clamp01(v); return v * v * (3.0f - 2.0f * v); }

// Half height of the band at `t` seconds in: opens over 0.35 s, folds shut
// over the last 0.45 s.
inline float bandHalf(float t) {
    return BAND_HALF * smooth(t / 0.35f) * (1.0f - smooth((t - (SECONDS - 0.45f)) / 0.45f));
}
// Brightness of the title, 0..1: in from 0.25 s to 0.85 s, out before the
// band shuts.
inline float titleAlpha(float t) {
    return smooth((t - 0.25f) / 0.6f) * (1.0f - smooth((t - (SECONDS - 0.6f)) / 0.25f));
}
// Width of the line under the title, 0..1, from 0.5 s to 1.3 s.
inline float lineWidth(float t) { return smooth((t - 0.5f) / 0.8f) * (1.0f - smooth((t - (SECONDS - 0.6f)) / 0.25f)); }
// The subtitle, from 1.0 s to 1.6 s.
inline float subtitleAlpha(float t) {
    return smooth((t - 1.0f) / 0.6f) * (1.0f - smooth((t - (SECONDS - 0.6f)) / 0.25f));
}

}  // namespace Splash
