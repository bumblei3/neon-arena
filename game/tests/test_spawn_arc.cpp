// Tests for where a flat-arena wave appears (gameplay/spawn_arc.h).
#include "gameplay/spawn_arc.h"
#include <cstdio>
#include <cstdlib>

static int fails = 0, passes = 0;
#define TEST(name, cond) do { if (cond) { passes++; printf("  [PASS] %s\n", name); } \
    else { fails++; printf("  [FAIL] %s\n", name); } } while (0)

int main() {
    using namespace SpawnArc;
    const float radius = 28.0f, lim = 36.0f;  // flat arena 40: 0.7 and 0.9 of it
    // In the middle the arc stays in front, as before.
    TEST("middle_keeps_front", centre(0.0f, 0.0f, 0.0f, radius, lim, 10) == 0.0f);
    // Facing a wall 6 u away, the old clamp put bots about 6 u off.
    TEST("old_clamp_was_close", nearest(0.0f, 30.0f, 0.0f, radius, lim, 10) < 10.0f);
    const float c = centre(0.0f, 30.0f, 0.0f, radius, lim, 10);
    TEST("near_wall_turns_and_fits", nearest(c, 30.0f, 0.0f, radius, lim, 10) >= radius * 0.999f);
    // In a corner nothing fits in full; the nearest bot stays out of
    // the shooters' 20 u.
    const float k = centre(0.785f, 34.0f, 34.0f, radius, lim, 10);
    TEST("corner_stays_out_of_shooter_range", nearest(k, 34.0f, 34.0f, radius, lim, 10) > 20.0f);
    // Random places and views: never a bot inside 20 u (39 % of wave
    // starts had one before).
    srand(7);
    int close = 0, oldClose = 0;
    for (int n = 0; n < 20000; n++) {
        const float px = ((rand() % 2001) / 1000.0f - 1.0f) * lim;
        const float pz = ((rand() % 2001) / 1000.0f - 1.0f) * lim;
        const float front = (rand() % 6284) / 1000.0f;
        if (nearest(front, px, pz, radius, lim, 10) < 20.0f) oldClose++;
        if (nearest(centre(front, px, pz, radius, lim, 10), px, pz, radius, lim, 10) < 20.0f) close++;
    }
    printf("  wave starts with a bot inside 20 u: %d -> %d of 20000\n", oldClose, close);
    TEST("random_starts_out_of_shooter_range", oldClose > 5000 && close == 0);
    TEST("one_bot_centred", angleFor(0, 1, 1.0f) == 1.0f);
    printf("spawn_arc: %d passed, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}
