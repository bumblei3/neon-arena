// Tests for the masterpiece (gameplay/masterpiece.h).
#include "gameplay/masterpiece.h"
#include <cstdio>

static int fails = 0, passes = 0;
#define TEST(name, cond) do { if (cond) { passes++; printf("  [PASS] %s\n", name); } \
    else { fails++; printf("  [FAIL] %s\n", name); } } while (0)

int main() {
    using namespace Masterpiece;
    printf("\n[Masterpiece]\n");
    TEST("from_wave_11", !offered(10) && offered(11) && offered(40));
    TEST("one_per_run_for_15", !canBuy(14, NONE) && canBuy(15, NONE) && !canBuy(99, STORM));
    TEST("storm_needs_lightning", valid(STORM, true, 6, 0) && !valid(STORM, false, 2, 0));
    TEST("chance_always", valid(CHANCE, false, 2, 0) && valid(CHANCE, true, 6, 3));
    TEST("double_needs_a_first_path", !valid(DOUBLE + 1, true, 6, 0) && valid(DOUBLE + 1, true, 6, 3));
    TEST("double_is_another_path", !valid(DOUBLE + 3, true, 6, 3) && valid(DOUBLE + 6, true, 6, 3) && !valid(DOUBLE + 7, true, 6, 3));
    TEST("bad_values", !valid(0, true, 6, 3) && !valid(-1, true, 6, 3) && !valid(99, true, 6, 3));

    TEST("steps_without_a_path", step(STORM, 1, true, 6, 0) == CHANCE && step(CHANCE, 1, true, 6, 0) == STORM && step(STORM, -1, true, 6, 0) == CHANCE);
    TEST("steps_over_the_own_path", step(DOUBLE + 2, 1, true, 6, 3) == DOUBLE + 4 && step(DOUBLE + 6, 1, true, 6, 3) == STORM &&
         step(STORM, -1, true, 6, 6) == DOUBLE + 5);
    TEST("ghost_choices", step(STORM, 0, false, 2, 1) == CHANCE && step(CHANCE, 1, false, 2, 1) == DOUBLE + 2 && step(DOUBLE + 2, 1, false, 2, 1) == CHANCE);
    TEST("ghost_without_path_only_chance", step(CHANCE, 1, false, 2, 0) == CHANCE);
    TEST("keeps_or_repairs_the_choice", step(DOUBLE + 4, 0, true, 6, 3) == DOUBLE + 4 && step(0, 0, true, 6, 3) == STORM && step(99, 0, true, 6, 3) == STORM);

    TEST("path_levels", pathLevel(3, 3, 2, NONE) == 2 && pathLevel(5, 3, 2, DOUBLE + 5) == WeaponSpec::LEVELS &&
         pathLevel(3, 3, 2, DOUBLE + 5) == 2 && pathLevel(4, 3, 2, DOUBLE + 5) == 0);
    TEST("no_path_no_level", pathLevel(0, 0, 0, NONE) == 0 && pathLevel(1, 0, 0, STORM) == 0 && pathLevel(2, 0, 0, CHANCE) == 0);
    TEST("chance_once", saves(CHANCE, false) && !saves(CHANCE, true) && !saves(STORM, false) && !saves(DOUBLE + 1, false));
    TEST("names", name(DOUBLE + 3, false, true) == "2. PFAD LG GABEL" && name(DOUBLE + 1, true, false) == "2ND PATH HUNTER" &&
         logName(DOUBLE + 5) == "double5" && logName(STORM) == "storm");
    TEST("double_text_is_the_full_path", text(DOUBLE + 3, false, false) == WeaponSpec::text(false, 3, 3, false));
    printf("\n%d passed, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}
