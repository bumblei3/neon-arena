#pragma once
// Under water (and in slime or lava), as Q3 does it: 12 seconds of air
// with the head under, then drowning damage once a second, 2 at first
// and 2 more each second up to 15; air back in full when the head comes
// out. Plus the moments the game makes a sound for: touching the
// surface, going under, coming up (a gasp after drowning), leaving.
//
// Pure rules (no SDL/GL): unit-tested in tests/test_underwater.

namespace Underwater {

constexpr float kAirTime = 12.0f;  // Q3: 12 s of air (P_WorldEffects)
constexpr float kDrownFirst = 2.0f;
constexpr float kDrownStep = 2.0f;
constexpr float kDrownMax = 15.0f;

struct State {
    float air = kAirTime;      // seconds left with the head under
    float drownT = 0.0f;       // seconds to the next drowning hit
    float drownDamage = kDrownFirst;
    bool drowning = false;     // took drowning damage since going under
    int lastLevel = 0;         // water level last frame (0..3)
};

struct Events {
    float damage = 0.0f;  // drowning damage this frame
    bool touch = false;   // 0 -> wet: splash in
    bool leave = false;   // wet -> 0: splash out
    bool under = false;   // head went under
    bool clear = false;   // head came out
    bool gasp = false;    // ... after drowning
};

// waterLevel as MapBody::waterLevel: 0 dry, 1 feet, 2 waist, 3 head.
inline Events update(State& s, int waterLevel, float dt) {
    Events e;
    if (s.lastLevel == 0 && waterLevel > 0) e.touch = true;
    if (s.lastLevel > 0 && waterLevel == 0) e.leave = true;
    if (s.lastLevel < 3 && waterLevel == 3) e.under = true;
    if (s.lastLevel == 3 && waterLevel < 3) {
        e.clear = true;
        e.gasp = s.drowning;
    }
    s.lastLevel = waterLevel;
    if (waterLevel < 3) {
        s.air = kAirTime;
        s.drownT = 0.0f;
        s.drownDamage = kDrownFirst;
        s.drowning = false;
        return e;
    }
    if (s.air > 0.0f) {
        s.air -= dt;
        if (s.air > 0.0f) return e;
        s.drownT = 0.0f;  // the first hit as the air runs out
    }
    s.drownT -= dt;
    if (s.drownT <= 0.0f) {
        e.damage = s.drownDamage;
        s.drownDamage = s.drownDamage + kDrownStep > kDrownMax ? kDrownMax : s.drownDamage + kDrownStep;
        s.drownT += 1.0f;
        s.drowning = true;
    }
    return e;
}

// Fraction of air left, for the HUD (1 = full).
inline float airFraction(const State& s) { return s.air <= 0.0f ? 0.0f : s.air / kAirTime; }

}  // namespace Underwater
