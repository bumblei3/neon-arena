// game_math.h - Minimal matrix/vector math for OpenGL (column-major)
// Named game_math.h (not math.h) so it can never shadow the CRT <math.h>
// on MSVC, where <cmath> includes <math.h> by angle bracket and /I src
// would otherwise resolve to this file.
#pragma once
#include <cmath>
#include <cstring>

struct Vec3 {
    float x, y, z;
    Vec3(float x = 0, float y = 0, float z = 0) : x(x), y(y), z(z) {}
    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
    float dot(const Vec3& o) const { return x * o.x + y * o.y + z * o.z; }
    Vec3 cross(const Vec3& o) const {
        return {y * o.z - z * o.y, z * o.x - x * o.z, x * o.y - y * o.x};
    }
    float length() const { return std::sqrt(x * x + y * y + z * z); }
    Vec3 normalized() const {
        float len = length();
        return len > 0 ? Vec3(x / len, y / len, z / len) : Vec3();
    }
};

// 4x4 matrix, column-major (OpenGL style)
struct Mat4 {
    float m[16];

    Mat4(bool identity = false) {
        std::memset(m, 0, sizeof(m));
        if (identity) m[0] = m[5] = m[10] = m[15] = 1.0f;
    }

    float& operator()(int row, int col) { return m[col * 4 + row]; }
    const float& operator()(int row, int col) const { return m[col * 4 + row]; }

    const float* ptr() const { return m; }

    static Mat4 perspective(float fovY, float aspect, float near, float far) {
        Mat4 result;
        float tanHalf = std::tan(fovY * 0.5f);
        result(0, 0) = 1.0f / (aspect * tanHalf);
        result(1, 1) = 1.0f / tanHalf;
        result(2, 2) = (far + near) / (near - far);
        result(2, 3) = (2.0f * far * near) / (near - far);
        result(3, 2) = -1.0f;
        return result;
    }

    static Mat4 lookAt(const Vec3& eye, const Vec3& center, const Vec3& up) {
        Vec3 f = (center - eye).normalized();
        Vec3 s = f.cross(up).normalized();
        Vec3 u = s.cross(f);

        Mat4 result(true);
        // Rows are the camera basis (world -> view). This was transposed
        // until 2026-12: right only for yaw 0/180, mirrored otherwise.
        result(0, 0) = s.x;  result(0, 1) = s.y;  result(0, 2) = s.z;
        result(1, 0) = u.x;  result(1, 1) = u.y;  result(1, 2) = u.z;
        result(2, 0) = -f.x; result(2, 1) = -f.y; result(2, 2) = -f.z;
        result(0, 3) = -s.dot(eye);
        result(1, 3) = -u.dot(eye);
        result(2, 3) = f.dot(eye);
        return result;
    }

    static Mat4 scale(const Vec3& s) {
        Mat4 result(true);
        result(0, 0) = s.x;
        result(1, 1) = s.y;
        result(2, 2) = s.z;
        return result;
    }

    static Mat4 ortho(float left, float right, float bottom, float top, float near, float far) {
        Mat4 result(true);
        result(0, 0) = 2.0f / (right - left);
        result(1, 1) = 2.0f / (top - bottom);
        result(2, 2) = -2.0f / (far - near);
        result(0, 3) = -(right + left) / (right - left);
        result(1, 3) = -(top + bottom) / (top - bottom);
        result(2, 3) = -(far + near) / (far - near);
        return result;
    }
};

// View-relative movement: input along the facing (inFwd, W = +1) and its
// right vector (inRight, D = +1) turned into a world-space X/Z direction
// (not normalized). Same basis as the camera: forward (sin yaw, -cos yaw),
// right = forward x up = (cos yaw, sin yaw).
inline void viewRelativeMove(float yaw, float inFwd, float inRight,
                             float& outX, float& outZ) {
    outX = sinf(yaw) * inFwd + cosf(yaw) * inRight;
    outZ = -cosf(yaw) * inFwd + sinf(yaw) * inRight;
}

// View direction for yaw/pitch, as the camera, weapons and viewmodel use
// it: pitch > 0 looks down.
inline Vec3 viewForward(float yaw, float pitch) {
    return Vec3(sinf(yaw) * cosf(pitch), -sinf(pitch), -cosf(yaw) * cosf(pitch));
}

// Mouse/stick look: dx, dy are the frame's motion (screen coordinates,
// dy > 0 = down). Moving down looks down, right turns right; invertY
// flips the vertical. Pitch is clamped to +-1.2 rad.
inline void applyLook(float& yaw, float& pitch, float dx, float dy, float sens, bool invertY) {
    yaw += dx * sens;
    pitch += dy * sens * (invertY ? -1.0f : 1.0f);
    pitch = fmaxf(-1.2f, fminf(1.2f, pitch));
}

// MD3 bot model placement, shared by the renderer (bots.cpp) and the hit
// tests (weapons.cpp, projectiles), so shots hit what is drawn.
// Size per bot type: boss (4) 2.5x, detector (6) 1.2x.
inline float botModelScale(int botType) {
    return botType == 4 ? 2.5f : (botType == 6 ? 1.2f : 1.0f);
}
// Model origin height: MD3 parts share a pelvis origin ~26.1 Q3 units
// above the feet (scale 0.038 game units per Q3 unit), plus half the
// bot's hover bob (posY - groundY - 0.5).
inline float botModelOriginY(float posY, float groundY, int botType) {
    return groundY + 26.1f * 0.038f * botModelScale(botType) + (posY - groundY - 0.5f) * 0.5f;
}
// Middle of the drawn body (feet ~26 Q3 units below the origin, head
// ~30 above, ~2.1 units tall at scale 1). The hit sphere sits here: it
// used to sit at the bot's feet (pos), so aiming at the body missed.
inline float botModelCenterY(float posY, float groundY, int botType) {
    return botModelOriginY(posY, groundY, botType) + 0.074f * botModelScale(botType);
}
// The body is ~2.1 tall but ~0.8 wide: shots test a vertical capsule,
// two spheres BOT_HIT_HALF_HEIGHT above and below the middle with
// BOT_HIT_RADIUS_SCALE of the weapon's hit radius, so head and feet
// count too without widening the sides.
constexpr float BOT_HIT_HALF_HEIGHT = 0.5f;
constexpr float BOT_HIT_RADIUS_SCALE = 0.75f;
