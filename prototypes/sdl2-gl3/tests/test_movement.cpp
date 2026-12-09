// test_movement.cpp - View-relative WASD (game_math.h viewRelativeMove)
#include <cstdio>
#include <cmath>
#include <initializer_list>
#include "../src/game_math.h"

static int testsPassed = 0, testsFailed = 0;

#define TEST(name, expr) do { \
    bool ok_ = (expr); \
    printf("  [%s] %s\n", ok_ ? "PASS" : "FAIL", name); \
    if (ok_) testsPassed++; else testsFailed++; \
} while (0)

static bool near(float a, float b) { return std::fabs(a - b) < 1e-5f; }

// Camera forward for a yaw, as weapons.cpp / the view matrix use it.
static void facing(float yaw, float& x, float& z) { x = sinf(yaw); z = -cosf(yaw); }

int main() {
    printf("\n=== Movement Tests ===\n");
    const float PI = 3.14159265f;
    float x, z, fx, fz;

    // W moves along the facing at every yaw (was always -Z before).
    bool fwdOk = true;
    for (float yaw : {0.0f, PI / 2, PI, -PI / 2, 0.7f, -2.3f}) {
        viewRelativeMove(yaw, 1.0f, 0.0f, x, z);
        facing(yaw, fx, fz);
        fwdOk = fwdOk && near(x, fx) && near(z, fz);
    }
    TEST("w_follows_view_direction", fwdOk);

    // Looking right (yaw +90 deg, facing +X): W -> +X, S -> -X.
    viewRelativeMove(PI / 2, 1.0f, 0.0f, x, z);
    TEST("w_when_looking_right_goes_plus_x", near(x, 1.0f) && near(z, 0.0f));
    viewRelativeMove(PI / 2, -1.0f, 0.0f, x, z);
    TEST("s_when_looking_right_goes_minus_x", near(x, -1.0f) && near(z, 0.0f));

    // D is 90 deg clockwise of the facing: the direction W points to after
    // turning right by 90 deg (mouse right increases yaw).
    bool rightOk = true;
    for (float yaw : {0.0f, 1.1f, -2.0f, PI}) {
        viewRelativeMove(yaw, 0.0f, 1.0f, x, z);
        facing(yaw + PI / 2, fx, fz);
        rightOk = rightOk && near(x, fx) && near(z, fz);
    }
    TEST("d_is_right_of_view", rightOk);

    viewRelativeMove(0.4f, 0.0f, -1.0f, x, z);
    float dx, dz;
    viewRelativeMove(0.4f, 0.0f, 1.0f, dx, dz);
    TEST("a_is_opposite_of_d", near(x, -dx) && near(z, -dz));

    // Diagonal W+D is perpendicular-sum, length sqrt(2) before normalizing.
    viewRelativeMove(1.3f, 1.0f, 1.0f, x, z);
    TEST("w_plus_d_diagonal", near(std::sqrt(x * x + z * z), std::sqrt(2.0f)));

    printf("\n=== Results: %d passed, %d failed ===\n", testsPassed, testsFailed);
    return testsFailed > 0 ? 1 : 0;
}
