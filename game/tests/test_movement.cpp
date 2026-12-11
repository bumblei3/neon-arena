// test_movement.cpp - View-relative WASD (game_math.h viewRelativeMove)
#include <cstdio>
#include <cmath>
#include <initializer_list>
#include "../src/core/game_math.h"

static int testsPassed = 0, testsFailed = 0;

#define TEST(name, expr) do { \
    bool ok_ = (expr); \
    printf("  [%s] %s\n", ok_ ? "PASS" : "FAIL", name); \
    if (ok_) testsPassed++; else testsFailed++; \
} while (0)

static bool near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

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

    // The camera (Mat4::lookAt) must show what is along the facing, at
    // every yaw and from anywhere: the eye maps to the view origin and a
    // point ahead lands on -Z. The rotation used to be transposed, which
    // only held at yaw 0/180 near the world origin.
    auto toView = [](const Mat4& m, const Vec3& p) {
        return Vec3(m(0,0)*p.x + m(0,1)*p.y + m(0,2)*p.z + m(0,3),
                    m(1,0)*p.x + m(1,1)*p.y + m(1,2)*p.z + m(1,3),
                    m(2,0)*p.x + m(2,1)*p.y + m(2,2)*p.z + m(2,3));
    };
    bool camOk = true, rightOk2 = true;
    for (float yaw : {0.0f, PI / 2, PI, -PI / 2, 0.7f, -2.3f}) {
        facing(yaw, fx, fz);
        Vec3 eye(12.0f, 1.7f, -30.0f), fwd(fx, 0.0f, fz);
        Mat4 v = Mat4::lookAt(eye, eye + fwd, Vec3(0, 1, 0));
        Vec3 e = toView(v, eye), a = toView(v, eye + fwd * 5.0f);
        camOk = camOk && near(e.x, 0) && near(e.y, 0) && near(e.z, 0) &&
                near(a.x, 0) && near(a.y, 0) && near(a.z, -5.0f);
        // D's direction shows up on the right half of the screen (+X).
        viewRelativeMove(yaw, 0.0f, 1.0f, x, z);
        Vec3 r = toView(v, eye + Vec3(x, 0, z));
        rightOk2 = rightOk2 && near(r.x, 1.0f) && near(r.z, 0.0f);
    }
    TEST("camera_looks_along_facing", camOk);
    TEST("camera_right_matches_d", rightOk2);

    // Mouse look: down looks down, up looks up, right turns right (the
    // vertical was inverted after the lookAt fix), invertY flips it.
    // "Looks down" is checked on the view: a point straight ahead moves
    // up on screen (+Y in view space).
    {
        float yaw = 0.4f, pitch = 0.0f;
        Vec3 eye(3.0f, 1.7f, 8.0f);
        Vec3 ahead = eye + viewForward(yaw, pitch) * 10.0f;
        applyLook(yaw, pitch, 0.0f, 50.0f, 0.002f, false);
        Mat4 v = Mat4::lookAt(eye, eye + viewForward(yaw, pitch), Vec3(0, 1, 0));
        TEST("mouse_down_looks_down", viewForward(yaw, pitch).y < 0.0f && toView(v, ahead).y > 0.0f);
        float yaw2 = 0.4f, pitch2 = 0.0f;
        applyLook(yaw2, pitch2, 0.0f, -50.0f, 0.002f, false);
        TEST("mouse_up_looks_up", viewForward(yaw2, pitch2).y > 0.0f);
        float yaw3 = 0.4f, pitch3 = 0.0f;
        applyLook(yaw3, pitch3, 0.0f, 50.0f, 0.002f, true);
        TEST("invert_y_flips", viewForward(yaw3, pitch3).y > 0.0f);
        float yaw4 = 0.4f, pitch4 = 0.0f;
        Vec3 before = eye + viewForward(yaw4, pitch4) * 10.0f;
        applyLook(yaw4, pitch4, 50.0f, 0.0f, 0.002f, false);
        Mat4 v4 = Mat4::lookAt(eye, eye + viewForward(yaw4, pitch4), Vec3(0, 1, 0));
        TEST("mouse_right_turns_right", toView(v4, before).x < 0.0f);  // old target slides left
        float yaw5 = 0.0f, pitch5 = 0.0f;
        applyLook(yaw5, pitch5, 0.0f, 1e6f, 0.002f, false);
        TEST("pitch_clamped", near(pitch5, 1.2f));
    }

    printf("\n=== Results: %d passed, %d failed ===\n", testsPassed, testsFailed);
    return testsFailed > 0 ? 1 : 0;
}
