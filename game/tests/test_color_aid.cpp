// Tests for the COLOR AID option (render/color_aid.h): the game's colour
// pairs seen with a red or green weakness, with and without it; and the
// HUD zoom (ui/hud_space.h).
#include "render/color_aid.h"
#include "ui/hud_space.h"
#include <cstdio>
#include <string>

static int fails = 0, passes = 0;
#define TEST(name, cond) do { if (cond) { passes++; printf("  [PASS] %s\n", name); } \
    else { fails++; printf("  [FAIL] %s\n", name); } } while (0)

using ColorAid::Rgb;
static Rgb linear(Rgb c) { return {powf(c.r, 2.2f), powf(c.g, 2.2f), powf(c.b, 2.2f)}; }

// Distance in CIE Lab, where about 2 is just visible.
static float apart(Rgb a, Rgb b) {
    auto lab = [](Rgb c, float* o) {
        const float v[3] = {(.4124f * c.r + .3576f * c.g + .1805f * c.b) / .9505f, .2126f * c.r + .7152f * c.g + .0722f * c.b,
                            (.0193f * c.r + .1192f * c.g + .9505f * c.b) / 1.089f};
        float f[3];
        for (int i = 0; i < 3; i++) f[i] = v[i] > .008856f ? cbrtf(v[i]) : 7.787f * v[i] + 16.0f / 116.0f;
        o[0] = 116 * f[1] - 16; o[1] = 500 * (f[0] - f[1]); o[2] = 200 * (f[1] - f[2]);
    };
    float p[3], q[3];
    lab(a, p); lab(b, q);
    return sqrtf((p[0] - q[0]) * (p[0] - q[0]) + (p[1] - q[1]) * (p[1] - q[1]) + (p[2] - q[2]) * (p[2] - q[2]));
}

int main() {
    using namespace ColorAid;
    struct Pair { const char* name; Rgb a, b; };
    const Pair pairs[] = {
        {"health_full_empty", {0, 1, 0}, {1, 0, 0}},           {"health_half_empty", {.5f, .5f, 0}, {1, 0, 0}},
        {"map_easy_hard", {.3f, 1, .5f}, {1, .35f, .3f}},      {"map_easy_medium", {.3f, 1, .5f}, {1, .8f, .3f}},
        {"minimap_bot_health", {1, .3f, 0}, {0, 1, .3f}},      {"minimap_health_score", {0, 1, .3f}, {1, .8f, 0}},
        {"hit_kill_mark", {1, .85f, .3f}, {1, .2f, .12f}},     {"rail_kill", {0, 1, 1}, {1, .2f, .12f}},
        {"wave_boss", {0, 1, .5f}, {1, .2f, 0}},
    };
    for (int mode : {(int)RED, (int)GREEN}) {
        printf("\n[%s weakness]\n", name(mode, false));
        float worstBefore = 1e9f, worstAfter = 1e9f;
        for (const Pair& p : pairs) {
            const Rgb a = linear(p.a), b = linear(p.b);
            const float before = apart(simulateLinear(a, mode), simulateLinear(b, mode));
            const float after = apart(simulateLinear(correctLinear(a, mode), mode), simulateLinear(correctLinear(b, mode), mode));
            printf("  %-22s %4.0f -> %4.0f\n", p.name, before, after);
            worstBefore = fminf(worstBefore, before);
            worstAfter = fminf(worstAfter, after);
            TEST(p.name, after > before || after > 60.0f);
        }
        TEST("worst_pair_much_better", worstAfter > 45.0f && worstAfter > 2.0f * worstBefore);
        // Nothing may sink into the dark background (green text once did).
        bool bright = true;
        const Rgb colors[] = {{0, 1, .8f}, {.25f, .95f, 1}, {0, 1, 0}, {.3f, 1, .6f}, {1, 0, 0}, {1, .3f, .25f}, {0, .8f, 1}, {1, .8f, 0}, {.5f, .5f, .5f}, {.3f, .7f, 1}, {.8f, .4f, 1}};
        for (const Rgb& raw : colors) {
            const Rgb c = linear(raw), n = correctLinear(c, mode), black = {0, 0, 0};
            auto light = [&](Rgb v) { return cbrtf(.2126f * v.r + .7152f * v.g + .0722f * v.b); };
            if (light(n) < .8f * light(c) || light(simulateLinear(n, mode)) < .8f * light(simulateLinear(c, mode)) || apart(n, black) < 40.0f) {
                printf("  too dark: %.2f %.2f %.2f\n", raw.r, raw.g, raw.b);
                bright = false;
            }
        }
        TEST("no_color_gets_dark", bright);
        bool grey = true;
        for (float v : {0.0f, 0.2f, 0.5f, 1.0f}) {
            const Rgb c = correctLinear({v, v, v}, mode);
            grey = grey && fabsf(c.r - v) < .01f && fabsf(c.g - v) < .01f && fabsf(c.b - v) < .01f;
        }
        TEST("greys_stay", grey);
    }
    const Rgb c = correctLinear({.3f, .6f, .1f}, OFF);
    TEST("off_changes_nothing", c.r == .3f && c.g == .6f && c.b == .1f);
    TEST("steps_round", step(OFF, -1) == GREEN && step(GREEN, 1) == OFF && step(OFF, 1) == RED && sanitize(77) == OFF && sanitize(-1) == OFF);

    printf("\n[HUD zoom]\n");
    setHudViewport(1280, 720);
    auto at = [](float x) { const Mat4 m = hudOrtho(); return m.m[0] * x + m.m[12]; };
    const float plain = at(0.5f);
    hudZoom() = {-0.97f, 0.97f, 1.3f};
    TEST("anchor_stays", fabsf(at(-0.97f) + 0.97f) < 1e-4f);
    TEST("grows_from_the_anchor", fabsf(at(-0.47f) - (-0.97f + 0.5f * 1.3f)) < 1e-4f);
    hudZoom() = HudZoom();
    TEST("off_is_the_old_layout", at(0.5f) == plain && fabsf(plain - 0.5f) < 1e-6f);

    printf("\n%d passed, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}
