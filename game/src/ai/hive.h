// hive.h - The Hive boss: keeps its distance, summons drones (pure)
//
// The Hive does not shoot. It hovers at a distance from the player,
// circling, and every few seconds it pulses (a growing ring, a rising
// sound) and releases drones: small, fast, fragile melee bots. The
// drones are capped, and when the Hive dies all of its drones die with
// it, so the way through the fight is to push past the swarm to the
// Hive. Its health is lower than the other bosses'. Its brood is
// finite (kBrood) and each drone burns out after kDroneLife; once spent, it stops keeping its distance and comes
// in (harmless itself), so a fight never turns into an endless swarm.
#pragma once
#include <cmath>

#include "ai/boss_kind.h"

namespace Hive {

constexpr float kFirstSummon = 3.5f;    // s before the first pulse (after the banner)
constexpr float kSummonEvery = 6.0f;    // s between pulses
constexpr float kTell = 1.0f;           // s of pulsing before the drones come out
constexpr int kDronesPerSummon = 2;
constexpr int kMaxDrones = 3;           // alive at once (before the difficulty option)
constexpr int kBrood = 6;               // drones one Hive can release in all
constexpr float kDroneLife = 10.0f;     // s a drone lives before it burns out
constexpr float kDroneHealthScale = 0.4f;  // of a fast bot's health
constexpr float kDroneDamageScale = 0.5f;  // of a melee hit: pests, not killers
constexpr float kHealthScale = 0.6f;   // of the boss health
constexpr float kNear = 10.0f;          // closer: back off
constexpr float kFar = 16.0f;           // farther: close in
constexpr float kSpeed = 4.0f;          // units/s
constexpr float kOrbit = 0.6f;          // share of the speed spent circling

struct State {
    float t = 0.0f;          // time to the next pulse
    bool telling = false;    // pulsing, drones about to come out
    float tellT = 0.0f;
    float orbitDir = 1.0f;   // +1 / -1: which way it circles
    float flipT = 0.0f;
    bool started = false;
    int released = 0;        // drones released so far (of kBrood)
};

// Brood spent: no more drones; the Hive stops holding back.
inline bool spent(const State& s) { return s.released >= kBrood; }

struct Step {
    float vx = 0.0f, vz = 0.0f;  // movement (the Hive always overrides the normal AI)
    int summon = 0;              // drones to release this frame
    bool tellStarted = false;
};

// Seconds left until the drones come out (for the visual tell), or < 0.
inline float tellProgress(const State& s) { return s.telling ? s.tellT / kTell : -1.0f; }

// aliveDrones: its drones alive now; maxDrones: the cap (difficulty-scaled).
inline Step update(State& s, float dt, float hx, float hz, float px, float pz,
                   int aliveDrones, int maxDrones) {
    Step out;
    if (!s.started) { s.started = true; s.t = kFirstSummon; }

    // Keep the distance band and circle the player inside it.
    const float dx = hx - px, dz = hz - pz;
    const float d = std::sqrt(dx * dx + dz * dz);
    if (d > 1e-4f) {
        const float ox = dx / d, oz = dz / d;   // away from the player
        float radial = 0.0f;
        if (d < kNear) radial = 1.0f;
        else if (d > kFar) radial = -1.0f;
        const float tx = -oz * s.orbitDir, tz = ox * s.orbitDir;  // tangent
        float vx = ox * radial + tx * kOrbit, vz = oz * radial + tz * kOrbit;
        const float len = std::sqrt(vx * vx + vz * vz);
        if (len > 1e-4f) { vx *= kSpeed / len; vz *= kSpeed / len; }
        if (s.telling) { vx *= 0.3f; vz *= 0.3f; }  // slows down while it pulses
        out.vx = vx;
        out.vz = vz;
    }
    s.flipT += dt;
    if (s.flipT > 7.0f) { s.flipT = 0.0f; s.orbitDir = -s.orbitDir; }

    if (s.telling) {
        s.tellT += dt;
        if (s.tellT >= kTell) {
            s.telling = false;
            s.t = kSummonEvery;
            int room = maxDrones - aliveDrones;
            if (room > kBrood - s.released) room = kBrood - s.released;
            out.summon = room < kDronesPerSummon ? (room > 0 ? room : 0) : kDronesPerSummon;
            s.released += out.summon;
        }
    } else {
        s.t -= dt;
        if (s.t <= 0.0f && !spent(s)) {
            if (aliveDrones < maxDrones) {
                s.telling = true;
                s.tellT = 0.0f;
                out.tellStarted = true;
            } else {
                s.t = 1.0f;  // full: look again in a second
            }
        }
    }
    return out;
}

}  // namespace Hive
