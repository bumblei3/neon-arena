#pragma once
// How hits feel: what a hurt, a kill or a boss phase does to the view.
// Pure rules (tests/test_hit_feel.cpp); nothing here changes damage, aim
// or movement. "Reduced" is the EFFECTS option: no shake, weak flashes.
#include <cmath>

namespace HitFeel {

// Screen flash [0..1] when the player is hurt: a scratch barely shows, a
// heavy hit does (every hit used to flash the same).
inline float hurtFlash(float damage) {
    if (damage <= 0.0f) return 0.0f;
    return std::fmin(0.7f, 0.12f + damage * 0.016f);
}

// Shake added by a hurt. Light hits add none, or a crowd would never let
// the view rest.
constexpr float SHAKE_FROM = 12.0f;
inline float hurtShake(float damage) {
    if (damage < SHAKE_FROM) return 0.0f;
    return std::fmin(0.7f, 0.25f + (damage - SHAKE_FROM) * 0.012f);
}

constexpr float REDUCED_FLASH = 0.35f;
inline float flashScale(bool reduced) { return reduced ? REDUCED_FLASH : 1.0f; }

// Shake rolls the view about the line of sight and nothing else, so the
// crosshair stays on what it aims at.
constexpr float MAX_ROLL = 0.045f;  // rad, about 2.6 degrees
struct Shake {
    float level = 0.0f;  // 0..1
    float time = 0.0f;
    void add(float amount) { level = std::fmin(1.0f, level + std::fmax(0.0f, amount)); }
    void update(float dt) {
        time += dt;
        level = std::fmax(0.0f, level - dt * 1.8f);
        if (level == 0.0f) time = 0.0f;
    }
    float roll(bool reduced) const {
        if (reduced) return 0.0f;
        return MAX_ROLL * level * level * std::sin(time * 38.0f);
    }
    void clear() { level = time = 0.0f; }
};

// What a kill looks like, by bot type (0 melee .. 4 boss, 6 detector).
struct KillLook {
    int sparks;
    float ring;   // radius of the ring on the floor, 0: none
    float shake;
};
inline KillLook killLook(int botType, bool boss) {
    if (boss || botType == 4) return {90, 9.0f, 0.8f};
    if (botType == 2) return {40, 3.5f, 0.2f};  // tank
    return {24, 1.8f, 0.0f};
}

// Ring on the floor: grows fast, then slows and fades.
inline float ringRadius(float full, float age01) {
    const float left = 1.0f - std::fmin(1.0f, std::fmax(0.0f, age01));
    return full * (1.0f - left * left * left);
}

// A boss enters a phase once: from a lower one to a higher one, not when
// it spawns (seen 0).
inline bool phaseEntered(int seen, int now) { return seen > 0 && now > seen; }

}  // namespace HitFeel
