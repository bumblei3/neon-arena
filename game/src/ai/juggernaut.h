// juggernaut.h - The Juggernaut boss: stalk, wind up, charge, stunned (pure)
//
// Boss waves rotate between boss kinds (bossKindForWave). The Juggernaut
// does not shoot. It walks at the player, then stops and winds up
// (glowing, a line on the ground shows where it will go), charges in a
// straight line and stands stunned afterwards, taking double damage.
// Every attack is announced and can be side-stepped: it adds variety
// without making the default game harder.
#pragma once
#include <cmath>

enum class BossKind { WARDEN = 0, JUGGERNAUT = 1 };

// Boss waves come every 5th wave; the kinds take turns: wave 5 Warden,
// 10 Juggernaut, 15 Warden, ...
inline BossKind bossKindForWave(int wave) {
    static const BossKind order[] = {BossKind::WARDEN, BossKind::JUGGERNAUT};
    constexpr int n = sizeof(order) / sizeof(order[0]);
    const int i = wave / 5 - 1;
    return order[((i % n) + n) % n];
}

inline const char* bossKindName(BossKind k) {
    switch (k) {
        case BossKind::JUGGERNAUT: return "JUGGERNAUT";
        case BossKind::WARDEN: default: return "WARDEN";
    }
}

namespace Juggernaut {

enum class Phase { STALK, WINDUP, CHARGE, STUNNED };

constexpr float kFirstCharge = 4.0f;    // s of stalking before the first wind-up (after the banner)
constexpr float kStalkTime = 4.5f;      // s of stalking between charges
constexpr float kWindup = 1.2f;         // s standing and glowing before the charge
constexpr float kAimLock = 0.45f;       // the last s of the wind-up no longer turns
constexpr float kChargeSpeed = 26.0f;   // units/s (player runs 10)
constexpr float kChargeMaxDist = 32.0f;
constexpr float kStun = 2.8f;           // s stunned after a charge
constexpr float kChargeDamage = 25.0f;  // a charge that connects (once per charge)
constexpr float kHitRadius = 2.2f;
constexpr float kStunDamageScale = 2.0f;
constexpr float kMinRange = 5.0f;       // too close or too far: keep walking
constexpr float kMaxRange = 40.0f;

struct State {
    Phase phase = Phase::STALK;
    float t = 0.0f;         // time in the current phase
    float stalkFor = kFirstCharge;
    float dirX = 0.0f, dirZ = 1.0f;  // charge direction (unit)
    float traveled = 0.0f;
    bool hitDone = false;
};

struct Step {
    bool overrideMove = false;  // true: move by vx/vz, not by the normal AI
    float vx = 0.0f, vz = 0.0f;
    bool hitPlayer = false;     // the charge reached the player this frame
    bool windupStarted = false, chargeStarted = false, stunStarted = false;
};

// blocked: last frame's charge ran into a wall (or the arena edge).
inline Step update(State& s, float dt, float bx, float bz, float px, float pz, bool blocked) {
    Step out;
    s.t += dt;
    const float dx = px - bx, dz = pz - bz;
    const float dist = std::sqrt(dx * dx + dz * dz);
    switch (s.phase) {
        case Phase::STALK:
            if (s.t >= s.stalkFor && dist >= kMinRange && dist <= kMaxRange) {
                s.phase = Phase::WINDUP;
                s.t = 0.0f;
                if (dist > 1e-4f) { s.dirX = dx / dist; s.dirZ = dz / dist; }
                out.windupStarted = true;
            }
            break;
        case Phase::WINDUP:
            out.overrideMove = true;
            if (s.t < kWindup - kAimLock && dist > 1e-4f) { s.dirX = dx / dist; s.dirZ = dz / dist; }
            if (s.t >= kWindup) {
                s.phase = Phase::CHARGE;
                s.t = 0.0f;
                s.traveled = 0.0f;
                s.hitDone = false;
                out.chargeStarted = true;
            }
            break;
        case Phase::CHARGE: {
            out.overrideMove = true;
            out.vx = s.dirX * kChargeSpeed;
            out.vz = s.dirZ * kChargeSpeed;
            s.traveled += kChargeSpeed * dt;
            if (!s.hitDone && dist <= kHitRadius) {
                s.hitDone = true;
                out.hitPlayer = true;
            }
            if (s.traveled >= kChargeMaxDist || blocked) {
                s.phase = Phase::STUNNED;
                s.t = 0.0f;
                out.vx = out.vz = 0.0f;
                out.stunStarted = true;
            }
            break;
        }
        case Phase::STUNNED:
            out.overrideMove = true;
            if (s.t >= kStun) {
                s.phase = Phase::STALK;
                s.t = 0.0f;
                s.stalkFor = kStalkTime;
                out.overrideMove = false;
            }
            break;
    }
    return out;
}

// Damage the boss takes is doubled while it stands stunned.
inline float damageTakenScale(const State& s) {
    return s.phase == Phase::STUNNED ? kStunDamageScale : 1.0f;
}

}  // namespace Juggernaut
