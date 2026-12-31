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
    const int one = with(NONE, STORM), two = with(one, CHANCE), three = with(two, DOUBLE + 5);
    TEST("three_for_15_30_45", !canBuy(14, NONE) && canBuy(15, NONE) && !canBuy(29, one) && canBuy(30, one) && !canBuy(44, two) && canBuy(45, two));
    TEST("no_fourth", count(three) == MAX && !canBuy(999, three));
    TEST("each_once", has(three, STORM) && has(three, DOUBLE + 5) && !has(three, DOUBLE + 4) && !has(three, NONE) && with(one, STORM) == one);
    TEST("steps_over_the_taken", step(STORM, 0, one, true, 6, 0) == CHANCE && step(CHANCE, 1, two, true, 6, 3) == DOUBLE + 1);
    TEST("nothing_left", step(CHANCE, 0, with(with(NONE, CHANCE), DOUBLE + 2), false, 2, 1) == NONE);
    TEST("list", list(two, true, false, false) == "THUNDERSTORM + SECOND CHANCE (USED)" && list(NONE, false, false, true).empty());
    TEST("storm_needs_lightning", valid(STORM, true, 6, 0) && !valid(STORM, false, 2, 0));
    TEST("chance_always", valid(CHANCE, false, 2, 0) && valid(CHANCE, true, 6, 3));
    TEST("double_needs_a_first_path", !valid(DOUBLE + 1, true, 6, 0) && valid(DOUBLE + 1, true, 6, 3));
    TEST("double_is_another_path", !valid(DOUBLE + 3, true, 6, 3) && valid(DOUBLE + 6, true, 6, 3) && !valid(DOUBLE + 7, true, 6, 3));
    TEST("bad_values", !valid(0, true, 6, 3) && !valid(-1, true, 6, 3) && !valid(99, true, 6, 3));

    TEST("steps_without_a_path", step(STORM, 1, NONE, true, 6, 0) == CHANCE && step(CHANCE, 1, NONE, true, 6, 0) == STORM && step(STORM, -1, NONE, true, 6, 0) == CHANCE);
    TEST("steps_over_the_own_path", step(DOUBLE + 2, 1, NONE, true, 6, 3) == DOUBLE + 4 && step(DOUBLE + 6, 1, NONE, true, 6, 3) == STORM &&
         step(STORM, -1, NONE, true, 6, 6) == DOUBLE + 5);
    TEST("ghost_choices", step(STORM, 0, NONE, false, 2, 1) == CHANCE && step(CHANCE, 1, NONE, false, 2, 1) == DOUBLE + 2 && step(DOUBLE + 2, 1, NONE, false, 2, 1) == CHANCE);
    TEST("ghost_without_path_only_chance", step(CHANCE, 1, NONE, false, 2, 0) == CHANCE);
    TEST("keeps_or_repairs_the_choice", step(DOUBLE + 4, 0, NONE, true, 6, 3) == DOUBLE + 4 && step(0, 0, NONE, true, 6, 3) == STORM && step(99, 0, NONE, true, 6, 3) == STORM);

    TEST("path_levels", pathLevel(3, 3, 2, NONE) == 2 && pathLevel(5, 3, 2, three) == WeaponSpec::LEVELS &&
         pathLevel(3, 3, 2, three) == 2 && pathLevel(4, 3, 2, three) == 0);
    TEST("no_path_no_level", pathLevel(0, 0, 0, NONE) == 0 && pathLevel(1, 0, 0, one) == 0 && pathLevel(2, 0, 0, two) == 0);
    TEST("chance_once", saves(two, false) && !saves(two, true) && !saves(one, false) && !saves(NONE, false));
    TEST("names", name(DOUBLE + 3, false, true) == "PFAD LG GABEL" && name(DOUBLE + 1, true, false) == "PATH HUNTER" &&
         logName(DOUBLE + 5) == "double5" && logName(STORM) == "storm");
    TEST("double_text_is_the_full_path", text(DOUBLE + 3, false, false) == WeaponSpec::text(false, 3, 3, false));
    printf("\n%d passed, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}
