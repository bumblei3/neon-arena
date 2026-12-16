// Tests for how hits feel (gameplay/hit_feel.h).
#include "gameplay/hit_feel.h"
#include <cstdio>

static int fails = 0, passes = 0;
#define TEST(name, cond) do { if (cond) { passes++; printf("  [PASS] %s\n", name); } \
    else { fails++; printf("  [FAIL] %s\n", name); } } while (0)

int main() {
    using namespace HitFeel;
    printf("\n[Hurt]\n");
    TEST("no_damage_no_flash", hurtFlash(0.0f) == 0.0f && hurtFlash(-5.0f) == 0.0f);
    TEST("flash_grows_with_damage", hurtFlash(3.0f) < hurtFlash(15.0f) && hurtFlash(15.0f) < hurtFlash(30.0f));
    TEST("flash_is_capped", hurtFlash(500.0f) <= 0.7f);
    TEST("light_hits_do_not_shake", hurtShake(3.0f) == 0.0f && hurtShake(11.9f) == 0.0f);
    TEST("heavy_hits_shake_more", hurtShake(15.0f) > 0.0f && hurtShake(40.0f) > hurtShake(15.0f) && hurtShake(900.0f) <= 0.7f);

    printf("\n[Shake]\n");
    Shake s;
    for (int i = 0; i < 20; i++) s.add(0.7f);
    TEST("level_is_capped", s.level == 1.0f);
    bool inside = true, moved = false, still = true;
    for (int i = 0; i < 30; i++) {
        s.update(1.0f / 60.0f);
        inside = inside && std::fabs(s.roll(false)) <= MAX_ROLL;
        moved = moved || std::fabs(s.roll(false)) > 0.005f;
        still = still && s.roll(true) == 0.0f;
    }
    TEST("roll_stays_small_but_shows", inside && moved);
    TEST("reduced_never_rolls", still);
    for (int i = 0; i < 60; i++) s.update(1.0f / 60.0f);
    TEST("comes_to_rest", s.level == 0.0f && s.roll(false) == 0.0f);
    s.add(-1.0f);
    TEST("never_negative", s.level == 0.0f);
    TEST("reduced_flash_weaker", flashScale(true) < 0.5f && flashScale(false) == 1.0f);

    printf("\n[Kill]\n");
    TEST("boss_over_tank_over_drone", killLook(4, true).sparks > killLook(2, false).sparks && killLook(2, false).sparks > killLook(0, false).sparks &&
                                          killLook(4, false).ring > killLook(2, false).ring);
    TEST("plain_kills_do_not_shake", killLook(0, false).shake == 0.0f && killLook(1, false).shake == 0.0f);
    TEST("ring_grows_to_full", ringRadius(9.0f, 0.0f) == 0.0f && ringRadius(9.0f, 0.3f) > 4.5f && ringRadius(9.0f, 1.0f) == 9.0f && ringRadius(9.0f, 2.0f) == 9.0f);

    printf("\n[Boss phase]\n");
    TEST("not_on_spawn", !phaseEntered(0, 1) && !phaseEntered(0, 3));
    TEST("once_per_phase", phaseEntered(1, 2) && !phaseEntered(2, 2) && phaseEntered(2, 4));
    TEST("not_backwards", !phaseEntered(3, 2));

    printf("\n%d passed, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}
