// hit_direction.h - Where the damage came from (HUD hit-direction arcs)
//
// Each hit remembers the world position of its source, not a fixed
// screen angle, so the arc swings round as the player turns towards the
// attacker. Pure math + a small fixed-size set: no GL, unit-tested in
// tests/test_hit_direction.cpp; hud.cpp draws it.
#pragma once
#include <cmath>

namespace HitDirection {

constexpr int MAX_INDICATORS = 6;
constexpr float DURATION = 1.2f;        // seconds an arc stays up after a hit
constexpr float MERGE_ANGLE = 0.35f;    // rad (~20 deg): hits closer than this share an arc
constexpr float MIN_SOURCE_DIST = 0.05f;  // source on top of the player: no direction

// Screen angle of world point (sx, sz) seen from (px, pz) looking along
// yaw (forward = (sin yaw, -cos yaw), as in weapons.cpp). 0 = straight
// ahead (top of the screen), +pi/2 = right, -pi/2 = left, +-pi = behind.
inline float screenAngle(float px, float pz, float yaw, float sx, float sz) {
    const float dx = sx - px, dz = sz - pz;
    const float fwd = dx * std::sin(yaw) - dz * std::cos(yaw);
    const float right = dx * std::cos(yaw) + dz * std::sin(yaw);
    return std::atan2(right, fwd);
}

// Smallest difference between two angles, in [0, pi].
inline float angleDiff(float a, float b) {
    float d = std::fmod(std::fabs(a - b), 6.28318531f);
    return d > 3.14159265f ? 6.28318531f - d : d;
}

struct Indicator {
    float srcX = 0.0f, srcZ = 0.0f;
    float timer = 0.0f;      // > 0: shown; counts down from DURATION
    float strength = 0.0f;   // 0..1 from the damage, scales the arc's brightness
    bool active() const { return timer > 0.0f; }
    float fade() const { return timer >= DURATION ? 1.0f : timer / DURATION; }
};

struct Set {
    Indicator items[MAX_INDICATORS];

    // A hit for `damage` from (srcX, srcZ) on the player at (px, pz).
    // Returns false when the source has no direction (on the player).
    bool add(float px, float pz, float srcX, float srcZ, float damage) {
        const float dx = srcX - px, dz = srcZ - pz;
        if (dx * dx + dz * dz < MIN_SOURCE_DIST * MIN_SOURCE_DIST) return false;
        const float bearing = std::atan2(dx, -dz);  // world bearing, yaw-independent
        const float strength = std::fmin(1.0f, 0.4f + damage / 25.0f);

        Indicator* slot = nullptr;
        for (auto& it : items) {  // same direction as an arc that is up: refresh it
            if (!it.active()) continue;
            const float b = std::atan2(it.srcX - px, -(it.srcZ - pz));
            if (angleDiff(b, bearing) < MERGE_ANGLE) { slot = &it; break; }
        }
        if (!slot) {
            for (auto& it : items) if (!it.active()) { slot = &it; break; }
        }
        if (!slot) {  // all up: replace the one closest to fading out
            slot = &items[0];
            for (auto& it : items) if (it.timer < slot->timer) slot = &it;
            slot->strength = 0.0f;
        }
        slot->srcX = srcX;
        slot->srcZ = srcZ;
        slot->timer = DURATION;
        slot->strength = std::fmax(slot->strength, strength);
        return true;
    }

    void update(float dt) {
        for (auto& it : items) {
            if (!it.active()) continue;
            it.timer -= dt;
            if (it.timer <= 0.0f) it = Indicator();
        }
    }

    void clear() { for (auto& it : items) it = Indicator(); }

    int activeCount() const {
        int n = 0;
        for (const auto& it : items) n += it.active() ? 1 : 0;
        return n;
    }
};

}  // namespace HitDirection
