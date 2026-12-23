// mod_drones.h - what Surge and Frost do to a wave's drones (pure, testable)
//
// Both were advertised and only half there (CHANGELOG-archive "Feature audit"):
// Surge gave x3 points but no tougher drones, Frost slowed the player but
// had no frosty drones. Now Surge drones have 40 % more health (as a wild
// Chaos drone) and an amber look, and Frost drones move 20 % slower with
// an icy look: the player is slowed to 0.69 in a Frost wave, so slower
// drones keep it fair (the default game stays easy, ROADMAP item 1).
// Bosses keep their own stats; the Hive's drones come later and stay as
// they are. The looks are the OA mod's tints (cg_draw.c).
#pragma once

#include "core/game_math.h"

namespace ModDrones {

constexpr float kSurgeHealth = 1.4f;
constexpr float kFrostSpeed = 0.8f;

inline float healthScale(bool surge) { return surge ? kSurgeHealth : 1.0f; }
inline float speedScale(bool frost) { return frost ? kFrostSpeed : 1.0f; }

// Tint of a drone in such a wave; false when it keeps its own. Surge wins
// when both are active (it is the one that makes the drone harder).
inline bool look(bool surge, bool frost, Vec3& color) {
    if (surge) { color = Vec3(1.0f, 0.5f, 0.0f); return true; }   // amber
    if (frost) { color = Vec3(0.6f, 0.85f, 1.0f); return true; }  // icy
    return false;
}

}  // namespace ModDrones
