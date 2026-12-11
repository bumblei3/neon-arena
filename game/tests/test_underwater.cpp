// test_underwater.cpp - air, drowning and splash moments (Q3 rules)
#include <cmath>
#include <cstdio>
#include "../src/world/underwater.h"

static int passed = 0, failed = 0;

#define T(name, expr) do { \
    printf("  Running %s... ", name); \
    fflush(stdout); \
    if (expr) { printf("PASSED\n"); passed++; } \
    else { printf("FAILED\n"); failed++; } \
} while (0)

using namespace Underwater;

int main() {
    const float dt = 1.0f / 60.0f;

    printf("\n[Moments]\n");
    State s;
    Events e = update(s, 1, dt);
    T("touch_on_entering", e.touch && !e.under && !e.leave);
    e = update(s, 2, dt);
    T("nothing_while_wading", !e.touch && !e.under && !e.leave && !e.clear);
    e = update(s, 3, dt);
    T("under_when_the_head_goes_under", e.under && !e.touch);
    e = update(s, 2, dt);
    T("clear_when_it_comes_out", e.clear && !e.gasp);
    e = update(s, 0, dt);
    T("leave_when_out", e.leave && !e.clear);
    State j;
    e = update(j, 3, dt);
    T("straight_under_touches_too", e.touch && e.under);

    printf("\n[Air]\n");
    State a;
    float dmg = 0.0f;
    int frames = 0;
    for (; frames < 60 * 30 && dmg == 0.0f; frames++) dmg += update(a, 3, dt).damage;
    T("twelve_seconds_of_air", std::fabs(frames * dt - kAirTime) < 0.05f);
    T("first_hit_is_2", dmg == kDrownFirst);
    float t = 0.0f;
    float hits[4] = {};
    int n = 0;
    for (int f = 0; f < 60 * 4 && n < 4; f++) {
        const float d = update(a, 3, dt).damage;
        t += dt;
        if (d > 0.0f) hits[n++] = d;
    }
    T("then_once_a_second_rising", n == 4 && hits[0] == 4.0f && hits[1] == 6.0f && hits[2] == 8.0f &&
                                   hits[3] == 10.0f && t > 3.9f && t < 4.1f);
    for (int f = 0; f < 60 * 10; f++) dmg = update(a, 3, dt).damage > 0.0f ? a.drownDamage : dmg;
    T("capped_at_15", a.drownDamage == kDrownMax);
    T("air_bar_empty", airFraction(a) == 0.0f);
    e = update(a, 2, dt);
    T("gasp_after_drowning", e.clear && e.gasp);
    T("air_back_in_full", a.air == kAirTime && a.drownDamage == kDrownFirst && airFraction(a) == 1.0f);

    printf("\n[Short Dives]\n");
    State d;
    float total = 0.0f;
    for (int k = 0; k < 10; k++) {
        for (int f = 0; f < 60 * 10; f++) total += update(d, 3, dt).damage;  // 10 s under
        total += update(d, 2, dt).damage;                                   // a breath
    }
    T("a_breath_resets_the_air", total == 0.0f);
    State h;
    for (int f = 0; f < 60 * 6; f++) update(h, 3, dt);
    T("air_bar_half_after_6s", std::fabs(airFraction(h) - 0.5f) < 0.01f);

    printf("\n=== Underwater tests: %d passed, %d failed ===\n", passed, failed);
    return failed ? 1 : 0;
}
