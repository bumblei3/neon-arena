// Tests for the FPS cap option (core/frame_pacing.h).
#include "core/frame_pacing.h"
#include <cstdio>

static int fails = 0, passes = 0;
#define TEST(name, cond) do { if (cond) { passes++; printf("  [PASS] %s\n", name); } \
    else { fails++; printf("  [FAIL] %s\n", name); } } while (0)

int main() {
    printf("\n[FPS cap steps]\n");
    TEST("auto_right_is_60", stepFpsCap(0, +1) == 60);
    TEST("240_right_wraps_to_auto", stepFpsCap(240, +1) == 0);
    TEST("auto_left_wraps_to_240", stepFpsCap(0, -1) == 240);
    TEST("144_left_is_120", stepFpsCap(144, -1) == 120);
    TEST("unknown_value_steps_from_auto", stepFpsCap(75, +1) == 60);
    TEST("sanitize_keeps_step", sanitizeFpsCap(144) == 144);
    TEST("sanitize_drops_other", sanitizeFpsCap(75) == 0 && sanitizeFpsCap(-1) == 0);

    printf("\n[Frame pacing]\n");
    FramePacing p = framePacing(200.0f, 0);
    TEST("auto_follows_monitor_with_vsync", p.hz == 200.0f && p.vsync);
    p = framePacing(200.0f, 60);
    TEST("cap_below_monitor_timer_no_vsync", p.hz == 60.0f && !p.vsync);
    p = framePacing(144.0f, 144);
    TEST("cap_equal_monitor_is_vsync", p.hz == 144.0f && p.vsync);
    p = framePacing(143.9f, 144);
    TEST("cap_within_half_hz_is_vsync", p.vsync);
    p = framePacing(60.0f, 240);
    TEST("cap_above_monitor_is_vsync", p.hz == 60.0f && p.vsync);
    p = framePacing(0.0f, 0);
    TEST("unknown_monitor_is_60", p.hz == 60.0f && p.vsync);
    p = framePacing(360.0f, 0);
    TEST("monitor_clamped_to_240", p.hz == 240.0f);

    printf("\n%d passed, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}
