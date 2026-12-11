// test_hit_direction.cpp - HUD hit-direction math (hit_direction.h)
#include <cstdio>
#include <cmath>
#include "../src/ui/hit_direction.h"

static int testsPassed = 0, testsFailed = 0;

#define TEST(name, expr) do { \
    bool ok_ = (expr); \
    printf("  [%s] %s\n", ok_ ? "PASS" : "FAIL", name); \
    if (ok_) testsPassed++; else testsFailed++; \
} while (0)

static bool near(float a, float b, float eps = 1e-4f) { return std::fabs(a - b) < eps; }
static const float PI = 3.14159265f;

int main() {
    using namespace HitDirection;
    printf("\n=== Hit Direction Tests ===\n");

    // yaw 0 looks down -z (forward = (sin yaw, -cos yaw)); right is +x.
    TEST("ahead_is_0", near(screenAngle(0, 0, 0.0f, 0, -5), 0.0f));
    TEST("right_is_plus_half_pi", near(screenAngle(0, 0, 0.0f, 5, 0), PI / 2));
    TEST("left_is_minus_half_pi", near(screenAngle(0, 0, 0.0f, -5, 0), -PI / 2));
    TEST("behind_is_pi", near(std::fabs(screenAngle(0, 0, 0.0f, 0, 5)), PI));
    // Turning right by 90 deg puts what was on the right straight ahead.
    TEST("turn_right_brings_source_ahead", near(screenAngle(0, 0, PI / 2, 5, 0), 0.0f));
    // ...and what was ahead is now on the left.
    TEST("turn_right_moves_ahead_to_left", near(screenAngle(0, 0, PI / 2, 0, -5), -PI / 2));
    // Only the offset matters, not where the player stands.
    TEST("relative_to_player",
         near(screenAngle(10, 20, 0.3f, 13, 24), screenAngle(0, 0, 0.3f, 3, 4)));

    TEST("angle_diff_wraps", near(angleDiff(PI - 0.1f, -PI + 0.1f), 0.2f));

    Set set;
    TEST("empty_set", set.activeCount() == 0);
    TEST("source_on_player_ignored", !set.add(1, 1, 1, 1, 10) && set.activeCount() == 0);
    TEST("hit_adds_arc", set.add(0, 0, 5, 0, 10) && set.activeCount() == 1);
    // A second hit from about the same side refreshes that arc.
    set.update(0.5f);
    set.add(0, 0, 5, 0.5f, 10);
    TEST("same_side_merges", set.activeCount() == 1);
    bool refreshed = false;
    for (auto& it : set.items) if (it.active() && near(it.timer, DURATION)) refreshed = true;
    TEST("merge_refreshes_timer", refreshed);
    // A hit from the other side gets its own arc.
    set.add(0, 0, -5, 0, 10);
    TEST("other_side_separate", set.activeCount() == 2);

    // Strength grows with damage and is capped at 1.
    Set s2;
    s2.add(0, 0, 0, -5, 5);
    float weak = 0;
    for (auto& it : s2.items) if (it.active()) weak = it.strength;
    s2.clear();
    s2.add(0, 0, 0, -5, 200);
    float strong = 0;
    for (auto& it : s2.items) if (it.active()) strong = it.strength;
    TEST("strength_scales_with_damage", weak > 0.0f && weak < strong && strong <= 1.0f);

    // Arcs fade and expire after DURATION.
    Set s3;
    s3.add(0, 0, 0, -5, 10);
    s3.update(DURATION * 0.5f);
    float fadeHalf = 0;
    for (auto& it : s3.items) if (it.active()) fadeHalf = it.fade();
    TEST("fades_over_time", near(fadeHalf, 0.5f, 1e-3f));
    s3.update(DURATION);
    TEST("expires", s3.activeCount() == 0);

    // More hits than slots: the set stays full and the newest hit is shown.
    Set s4;
    for (int i = 0; i < MAX_INDICATORS + 3; i++) {
        float ang = (float)i / (MAX_INDICATORS + 3) * 2.0f * PI;
        s4.add(0, 0, std::sin(ang) * 5, -std::cos(ang) * 5, 10);
        s4.update(0.01f);
    }
    float lastAng = (float)(MAX_INDICATORS + 2) / (MAX_INDICATORS + 3) * 2.0f * PI;
    bool newestShown = false;
    for (auto& it : s4.items)
        if (it.active() && near(it.srcX, std::sin(lastAng) * 5, 1e-3f)) newestShown = true;
    TEST("capacity_keeps_newest", s4.activeCount() == MAX_INDICATORS && newestShown);

    printf("\n=== Results: %d passed, %d failed ===\n", testsPassed, testsFailed);
    return testsFailed > 0 ? 1 : 0;
}
