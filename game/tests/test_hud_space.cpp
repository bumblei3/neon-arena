// test_hud_space.cpp - Aspect-correct HUD projection (hud_space.h)
#include <cstdio>
#include <cmath>
#include "../src/ui/hud_space.h"

static int testsPassed = 0, testsFailed = 0;

#define TEST(name, expr) do { \
    bool ok_ = (expr); \
    printf("  [%s] %s\n", ok_ ? "PASS" : "FAIL", name); \
    if (ok_) testsPassed++; else testsFailed++; \
} while (0)

static bool near(float a, float b) { return std::fabs(a - b) < 1e-5f; }

// Screen-space x/y of a HUD point (NDC after the projection).
static float projX(const Mat4& m, float x) { return m(0, 0) * x + m(0, 3); }
static float projY(const Mat4& m, float y) { return m(1, 1) * y + m(1, 3); }

int main() {
    printf("\n=== HUD Space Tests ===\n");

    // 16:9 (the default 1280x720 window) is exactly the old ortho(-1..1).
    setHudViewport(1280, 720);
    Mat4 p169 = hudOrtho();
    Mat4 old = Mat4::ortho(-1.0f, 1.0f, -1.0f, 1.0f, -1.0f, 1.0f);
    bool same = true;
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++) same = same && near(p169(r, c), old(r, c));
    TEST("hud_16x9_matches_old_projection", same);

    // 21:9 ultrawide (2560x1080): x is compressed so a HUD square stays
    // square, y still spans the full height, layout stays centered.
    setHudViewport(2560, 1080);
    Mat4 pUw = hudOrtho();
    float a = 2560.0f / 1080.0f;
    TEST("hud_ultrawide_full_height", near(projY(pUw, 1.0f), 1.0f) && near(projY(pUw, -1.0f), -1.0f));
    TEST("hud_ultrawide_layout_inset", near(projX(pUw, 1.0f), HUD_REFERENCE_ASPECT / a));
    TEST("hud_ultrawide_centered", near(projX(pUw, 0.0f), 0.0f) && near(projY(pUw, 0.0f), 0.0f));
    // pixel width / pixel height of a unit HUD square = 16:9, as at 16:9
    float pxW = projX(pUw, 1.0f) * 2560.0f, pxH = projY(pUw, 1.0f) * 1080.0f;
    TEST("hud_ultrawide_not_stretched", near(pxW / pxH, HUD_REFERENCE_ASPECT));

    // 16:10 (1920x1200): taller than 16:9, so y gets the margin instead.
    setHudViewport(1920, 1200);
    Mat4 p1610 = hudOrtho();
    TEST("hud_16x10_full_width", near(projX(p1610, 1.0f), 1.0f));
    TEST("hud_16x10_layout_inset", near(projY(p1610, 1.0f), 1.6f / HUD_REFERENCE_ASPECT));

    // Degenerate sizes (minimized window) keep the last valid aspect.
    setHudViewport(0, 0);
    TEST("hud_ignores_zero_size", near(hudAspect(), 1.6f));

    printf("\n=== Results: %d passed, %d failed ===\n", testsPassed, testsFailed);
    return testsFailed > 0 ? 1 : 0;
}
