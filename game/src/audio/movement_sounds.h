// movement_sounds.h - When to play footsteps, jump and landing sounds (pure)
#pragma once
#include <cmath>

struct MovementSounds {
    // Distance between footsteps (game units; 10 u/s running = ~2.8 steps/s)
    static constexpr float kStride = 3.6f;
    // A landing makes a sound only after falling at least this fast (u/s);
    // stepping off a stair edge stays quiet.
    static constexpr float kLandSpeed = 4.0f;
    // A jump in position larger than this (teleporter, respawn) is no walk.
    static constexpr float kMaxStep = 3.0f;

    struct Events { bool step = false, jump = false, land = false; };

    float stepDist = 0.0f;
    float fallSpeed = 0.0f;   // fastest fall since leaving the ground
    float lastX = 0.0f, lastZ = 0.0f;
    bool wasGrounded = true;
    bool started = false;

    Events update(float x, float z, bool grounded, float vy, bool swimming) {
        Events e;
        if (!started) { started = true; lastX = x; lastZ = z; wasGrounded = grounded; return e; }
        const float dx = x - lastX, dz = z - lastZ;
        lastX = x; lastZ = z;
        float d = std::sqrt(dx * dx + dz * dz);
        if (d > kMaxStep) d = 0.0f;

        if (wasGrounded && !grounded && vy > 1.0f && !swimming) e.jump = true;
        if (!grounded) fallSpeed = std::fmax(fallSpeed, -vy);
        if (!wasGrounded && grounded) {
            if (fallSpeed >= kLandSpeed && !swimming) { e.land = true; stepDist = kStride * 0.5f; }
            fallSpeed = 0.0f;
        }
        if (grounded && !swimming && !e.land) {
            stepDist += d;
            if (stepDist >= kStride) { stepDist -= kStride; e.step = true; }
        }
        wasGrounded = grounded;
        return e;
    }
};

// Low-health heartbeat: seconds between beats, or 0 when health is fine.
// Below 30 % it starts slow (1.1 s) and speeds up to 0.55 s near death.
inline float heartbeatInterval(float health, float maxHealth) {
    if (maxHealth <= 0.0f || health <= 0.0f) return 0.0f;
    const float frac = health / maxHealth;
    if (frac >= 0.3f) return 0.0f;
    return 0.55f + 0.55f * (frac / 0.3f);
}

// Minimum gap between two "player_hurt" sounds: traps hit every 0.1 s,
// a shotgun-like burst lands several hits in one frame.
constexpr float kHurtSoundGap = 0.15f;
