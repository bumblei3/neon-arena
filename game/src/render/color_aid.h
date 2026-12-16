#pragma once
// COLOR AID option: shifts colours that look alike with a red or green
// weakness apart, over the finished picture (Renderer::applyColorAid).
//
// What the eye loses (colour minus its simulation, Machado et al. 2009,
// full severity) is added back through a matrix: greens turn yellow, reds
// turn blue. The matrices were searched for the pairs that carry meaning
// here (health bar, map levels, minimap, hit marks) under the condition
// that no colour of the game gets much darker: the usual shares (0.7)
// brought some pairs closer together, and shares fitted to the pairs
// alone made green text nearly black (tests/test_color_aid.cpp). Greys
// stay as they are. A blue weakness keeps those pairs apart as they are.
#include <cmath>

namespace ColorAid {

enum Mode { OFF, RED, GREEN, MODES };
inline int sanitize(int m) { return m > OFF && m < MODES ? m : OFF; }
inline int step(int m, int dir) { return (sanitize(m) + dir + MODES) % MODES; }
inline const char* name(int m, bool german) {
    switch (sanitize(m)) {
    case RED: return german ? "ROT" : "RED";
    case GREEN: return german ? "GRUEN" : "GREEN";
    default: return german ? "AUS" : "OFF";
    }
}

struct Rgb { float r, g, b; };

// Rows of the simulation, for linear light.
inline const float* simulation(int mode) {
    static const float red[9] = {0.152286f, 1.052583f, -0.204868f, 0.114503f, 0.786281f, 0.099216f, -0.003882f, -0.048116f, 1.051998f};
    static const float green[9] = {0.367322f, 0.860646f, -0.227968f, 0.280085f, 0.672501f, 0.047413f, -0.011820f, 0.042940f, 0.968881f};
    return mode == GREEN ? green : red;
}
// Rows of what the loss adds to each channel.
inline const float* giveBack(int mode) {
    static const float red[9] = {-0.59f, -2.5f, 2.49f, -0.83f, -2.5f, -0.44f, 1.5f, 2.48f, -2.45f};
    static const float green[9] = {-0.62f, 1.6f, 1.57f, 0.5f, 0.72f, -1.81f, 1.94f, -0.69f, -0.78f};
    return mode == GREEN ? green : red;
}

inline float clamp01(float v) { return std::fmin(1.0f, std::fmax(0.0f, v)); }

inline Rgb simulateLinear(Rgb c, int mode) {
    const float* m = simulation(mode);
    return {clamp01(m[0] * c.r + m[1] * c.g + m[2] * c.b), clamp01(m[3] * c.r + m[4] * c.g + m[5] * c.b),
            clamp01(m[6] * c.r + m[7] * c.g + m[8] * c.b)};
}
// The same sums as the shader (renderer.cpp, colorAidFragSrc).
inline Rgb correctLinear(Rgb c, int mode) {
    if (sanitize(mode) == OFF) return c;
    const Rgb s = simulateLinear(c, mode);
    const float er = c.r - s.r, eg = c.g - s.g, eb = c.b - s.b;
    const float* a = giveBack(mode);
    return {clamp01(c.r + a[0] * er + a[1] * eg + a[2] * eb), clamp01(c.g + a[3] * er + a[4] * eg + a[5] * eb),
            clamp01(c.b + a[6] * er + a[7] * eg + a[8] * eb)};
}

}  // namespace ColorAid
