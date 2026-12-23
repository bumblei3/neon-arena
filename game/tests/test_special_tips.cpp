// test_special_tips.cpp - which special the HUD suggests, and how often
#include <cstdio>
#include "../src/gameplay/special_tips.h"

static int passed = 0, failed = 0;

#define T(name, expr) do { \
    printf("  Running %s... ", name); \
    fflush(stdout); \
    if (expr) { printf("PASSED\n"); passed++; } \
    else { printf("FAILED\n"); failed++; } \
} while (0)

int main() {
    using namespace SpecialTips;
    printf("\n[Special tips]\n");
    T("calm_no_tip", pick(false, 2, 1.0f, true, true) == NONE);
    T("nobody_near_no_tip", pick(false, 0, 0.1f, true, true) == NONE);
    T("arena_crowd_blast", pick(false, kArenaCrowd, 1.0f, true, true) == BLAST);
    T("arena_low_shield", pick(false, 1, 0.2f, true, true) == SHIELD);
    T("arena_low_without_shield_blast", pick(false, 1, 0.2f, true, false) == BLAST);
    T("ghost_crowd_emp", pick(true, kGhostCrowd, 1.0f, true, true) == EMP);
    T("ghost_low_cloak", pick(true, 1, 0.2f, true, true) == CLOAK);
    T("never_what_is_not_ready", pick(false, 9, 0.1f, false, false) == NONE);

    State s;
    s.update(BLAST, 0.1f);
    T("tip_shows", s.tip == BLAST && s.show > 0.0f);
    s.update(NONE, 0.1f);
    T("tip_leaves_when_used", s.show <= 0.4f);
    for (int i = 0; i < 50; i++) s.update(BLAST, 0.1f);
    T("not_again_at_once", s.tip == NONE);
    for (int i = 0; i < 200 && s.tip == NONE; i++) s.update(BLAST, 0.1f);
    T("again_after_the_gap", s.tip == BLAST);

    printf("special_tips: %d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
