// Tests for the title card timing (ui/splash.h).
#include "ui/splash.h"
#include <cstdio>

static int fails = 0, passes = 0;
#define TEST(name, cond) do { if (cond) { passes++; printf("  [PASS] %s\n", name); } \
    else { fails++; printf("  [FAIL] %s\n", name); } } while (0)

int main() {
    using namespace Splash;
    TEST("band_shut_at_both_ends", bandHalf(0.0f) == 0.0f && bandHalf(SECONDS) == 0.0f);
    TEST("band_open_in_the_middle", bandHalf(SECONDS * 0.5f) == BAND_HALF);
    TEST("title_dark_then_bright_then_gone_before_band_shuts",
         titleAlpha(0.0f) == 0.0f && titleAlpha(1.5f) == 1.0f && titleAlpha(SECONDS - 0.3f) == 0.0f);
    TEST("subtitle_after_title", subtitleAlpha(0.9f) == 0.0f && titleAlpha(0.9f) > 0.9f && subtitleAlpha(1.7f) == 1.0f);
    TEST("line_sweeps_out", lineWidth(0.4f) == 0.0f && lineWidth(0.9f) > 0.0f && lineWidth(0.9f) < 1.0f && lineWidth(1.5f) == 1.0f);
    bool inRange = true;
    for (float t = -1.0f; t <= SECONDS + 1.0f; t += 0.01f) {
        const float v[4] = {bandHalf(t) / BAND_HALF, titleAlpha(t), lineWidth(t), subtitleAlpha(t)};
        for (float x : v) inRange = inRange && x >= 0.0f && x <= 1.0f;
    }
    TEST("everything_stays_in_0_1", inRange);
    printf("splash: %d passed, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}
