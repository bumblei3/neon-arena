// test_last_bots.cpp - the last bots of a wave: HUD arrows, then hunt
#include <cstdio>
#include "../src/ai/last_bots.h"

static int passed = 0, failed = 0;

#define T(name, expr) do { \
    printf("  Running %s... ", name); \
    fflush(stdout); \
    if (expr) { printf("PASSED\n"); passed++; } \
    else { printf("FAILED\n"); failed++; } \
} while (0)

int main() {
    using namespace LastBots;
    printf("\n[Timer]\n");
    T("counts_with_one_left", advance(3.0f, true, 1, 4, 0.5f) == 3.5f);
    T("counts_with_two_left", advance(0.0f, true, 2, 5, 0.25f) == 0.25f);
    T("resets_with_three_left", advance(9.0f, true, 3, 5, 0.5f) == 0.0f);
    T("resets_when_none_left", advance(9.0f, true, 0, 4, 0.5f) == 0.0f);
    T("not_while_none_died", advance(9.0f, true, 2, 2, 0.5f) == 0.0f);
    T("resets_between_waves", advance(9.0f, false, 1, 4, 0.5f) == 0.0f);

    printf("\n[Stages]\n");
    T("no_arrows_at_first", !showArrows(kArrowAfter - 0.1f));
    T("arrows_after_a_while", showArrows(kArrowAfter));
    T("no_hunt_with_the_arrows", !forceHunt(kArrowAfter));
    T("hunt_later", forceHunt(kHuntAfter) && kHuntAfter > kArrowAfter);

    printf("\n[A Wave]\n");
    float t = 0.0f;
    int firstArrow = -1, firstHunt = -1;
    for (int f = 0; f < 60 * 30; f++) {
        const int alive = f < 60 * 5 ? 4 : 1;  // 5 s with four, then one left
        t = advance(t, true, alive, 4, 1.0f / 60.0f);
        if (firstArrow < 0 && showArrows(t)) firstArrow = f;
        if (firstHunt < 0 && forceHunt(t)) firstHunt = f;
    }
    T("arrows_8s_after_the_last_one", firstArrow >= 60 * 13 - 2 && firstArrow <= 60 * 13 + 2);
    T("hunt_20s_after_the_last_one", firstHunt >= 60 * 25 - 2 && firstHunt <= 60 * 25 + 2);

    printf("\n=== Last bots tests: %d passed, %d failed ===\n", passed, failed);
    return failed ? 1 : 0;
}
