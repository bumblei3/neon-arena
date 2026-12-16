// mimic.h - MOD_MIMIC: the drones copy one upgrade of the player (pure, testable)
//
// At the start of the wave one base upgrade the player has bought is picked,
// and every non-boss drone gets a weak copy of it: 5 % per level bought, so
// at most 20 % (speed half of that: in the sim it cost far more waves than
// the others). Weak on purpose: a good run owns everything by wave 9, and
// the default game is meant to stay easy (ROADMAP "At a glance", item 1).
// Without an upgrade there is nothing to copy; SelectModifiers then takes
// another modifier. The wave announcement names the copy ("MIMIC: SPEED").
#pragma once

namespace Mimic {

// NONE is 0, so a zeroed ModifierState copies nothing.
enum Upgrade { NONE = 0, DAMAGE, RANGE, HEALTH, SPEED, COUNT };

constexpr float SCALE_PER_LEVEL = 0.05f;
constexpr float SPEED_PER_LEVEL = 0.025f;

// The player's shop levels (1 = nothing bought yet).
struct Levels {
    int damage = 1, range = 1, health = 1, speed = 1;
    int of(int u) const {
        return u == DAMAGE ? damage : u == RANGE ? range : u == HEALTH ? health : u == SPEED ? speed : 1;
    }
    bool any() const { return damage > 1 || range > 1 || health > 1 || speed > 1; }
};

// One of the owned upgrades; roll is any non-negative number. Glass drones
// die to one hit whatever their health, so with Glass health is not copied.
inline int pick(const Levels& lv, bool glass, int roll) {
    int owned[COUNT], n = 0;
    for (int u = DAMAGE; u < COUNT; u++)
        if (lv.of(u) > 1 && !(glass && u == HEALTH)) owned[n++] = u;
    return n > 0 ? owned[roll % n] : NONE;
}

// Factor on the drones' damage, reach, health or speed.
inline float scale(int upgrade, int level) {
    return 1.0f + (upgrade == SPEED ? SPEED_PER_LEVEL : SCALE_PER_LEVEL) * (float)(level > 1 ? level - 1 : 0);
}

inline const char* name(int u, bool german = false) {
    if (german) return u == DAMAGE ? "SCHADEN" : u == RANGE ? "REICHWEITE" : u == HEALTH ? "LEBEN" : u == SPEED ? "TEMPO" : "";
    return u == DAMAGE ? "DAMAGE" : u == RANGE ? "RANGE" : u == HEALTH ? "HEALTH" : u == SPEED ? "SPEED" : "";
}

} // namespace Mimic
