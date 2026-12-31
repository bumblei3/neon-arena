// Tests for the second surge of late waves (gameplay/surge.h).
#include "gameplay/surge.h"
#include <cstdio>

static int fails = 0, passes = 0;
#define TEST(name, cond) do { if (cond) { passes++; printf("  [PASS] %s\n", name); } \
    else { fails++; printf("  [FAIL] %s\n", name); } } while (0)

int main() {
    using namespace Surge;
    printf("\n[Second surge]\n");
    TEST("from_wave_20", after(19, false, false, false, false, false, false) == 0 && after(22, false, false, false, false, false, false) == 1);
    TEST("not_in_ghost", after(22, true, false, false, false, false, false) == 0);
    TEST("not_for_bosses", after(25, false, true, false, false, false, false) == 0);
    TEST("not_with_more_bots_already", after(22, false, false, true, false, false, false) == 0 && after(22, false, false, false, true, false, false) == 0);
    TEST("not_in_a_shrinking_arena", after(22, false, false, false, false, true, false) == 0);
    TEST("edited_waves_stay", after(22, false, false, false, false, false, true) == 0);
    TEST("due_with_three_left", !due(1, 4) && due(1, 3) && due(1, 0));
    TEST("only_once", !due(0, 0));
    printf("\n%d passed, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}
