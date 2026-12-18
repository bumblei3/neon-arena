// Tests for Surge and Frost drones (gameplay/mod_drones.h).
#include "gameplay/mod_drones.h"
#include <cstdio>

static int fails = 0, passes = 0;
#define TEST(name, cond) do { if (cond) { passes++; printf("  [PASS] %s\n", name); } \
    else { fails++; printf("  [FAIL] %s\n", name); } } while (0)

int main() {
    using namespace ModDrones;
    TEST("no_modifier_no_change", healthScale(false) == 1.0f && speedScale(false) == 1.0f);
    TEST("surge_tougher", healthScale(true) > 1.0f && healthScale(true) <= 1.5f);
    TEST("frost_slower_not_frozen", speedScale(true) < 1.0f && speedScale(true) >= 0.7f);
    Vec3 c;
    TEST("no_look_without_modifier", !look(false, false, c));
    TEST("surge_amber", look(true, false, c) && c.x == 1.0f && c.z == 0.0f);
    TEST("frost_icy", look(false, true, c) && c.z == 1.0f && c.x < c.y);
    TEST("surge_wins_over_frost", look(true, true, c) && c.x == 1.0f);
    printf("mod_drones: %d passed, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}
