// Tests for the missions of a run (gameplay/missions.h).
#include "gameplay/missions.h"
#include <cstdio>

static int fails = 0, passes = 0;
#define TEST(name, cond) do { if (cond) { passes++; printf("  [PASS] %s\n", name); } \
    else { fails++; printf("  [FAIL] %s\n", name); } } while (0)

int main() {
    using namespace Missions;
    State s;
    printf("\n[Choosing]\n");
    TEST("none_in_wave_1", !needsNew(s, 1) && needsNew(s, 2));
    bool fits = true, repeats = false;
    for (int ghost = 0; ghost < 2; ghost++)
        for (int rail = 0; rail < 2; rail++)
            for (unsigned r = 0; r < 200; r++) {
                const int before = s.last;
                assign(s, r * 7919u, 3, ghost, rail);
                fits = fits && available(s.kind, ghost, rail) && !text(s.kind, ghost, true).empty() && !text(s.kind, ghost, false).empty();
                repeats = repeats || s.kind == before;
            }
    TEST("only_possible_ones", fits);
    TEST("never_the_same_again", !repeats);
    TEST("ghost_has_no_plasma", !available(PLASMA, true, false) && available(AMBUSH, true, false) && !available(AMBUSH, false, false));
    TEST("replaced_after_five_waves", !needsNew(s, 7) && needsNew(s, 8));

    printf("\n[Doing]\n");
    s = State(); s.kind = AIR;
    Kill ground, air; air.airborne = true;
    bool early = onKill(s, ground);
    for (int i = 0; i < 4; i++) early = onKill(s, air) || early;
    TEST("counts_only_jumps", !early && s.progress == 4 && progressText(s) == "4/5");
    TEST("fifth_completes", onKill(s, air) && s.kind == NONE && s.done == 1 && percent(s) == 10);
    TEST("nothing_after_it", !onKill(s, air) && s.done == 1);
    s.kind = MULTI; Kill four; four.inLastSecond = 4;
    TEST("four_in_a_second", !onKill(s, ground) && onKill(s, four));
    s.kind = UNHURT; Wave w;
    TEST("hurt_wave_is_not_it", !onWaveClear(s, w) && s.kind == UNHURT);
    w.hurt = false;
    TEST("unhurt_wave", onWaveClear(s, w));
    s.kind = FAST; w.seconds = 10.5f;
    TEST("too_slow", !onWaveClear(s, w));
    w.ghost = true;
    TEST("ghost_has_more_time", onWaveClear(s, w));
    s.kind = SHARP; w.shots = 4; w.hits = 4;
    TEST("too_few_shots", !onWaveClear(s, w));
    w.shots = 10; w.hits = 7;
    const bool no = onWaveClear(s, w);
    w.hits = 8;
    TEST("eighty_percent", !no && onWaveClear(s, w));

    printf("\n[Bonus]\n");
    State b; b.done = 2; b.bought = 1;
    TEST("missions_and_shop_add_up", scoreScale(b) > 1.299f && scoreScale(b) < 1.301f && percent(b) == 30 && scoreScale(State()) == 1.0f);
    TEST("dearer_each_time", cost(0) == 5 && cost(1) == 10 && cost(3) == 20);
    State bad; bad.kind = 99;
    TEST("broken_state_is_seen", !valid(bad) && valid(b) && valid(State()));

    printf("\n%d passed, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}
