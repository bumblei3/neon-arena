#pragma once
// Arena weapon numbers shared by the game (weapons.cpp, hud.cpp upgrades)
// and the balance sim (playtest.cpp), so the sim fires what the game
// fires. No Game/SDL dependency.
namespace ArenaWeapons {

// Lightning gun: no aiming. Each shot hits the LIGHTNING_CHAINS nearest
// bots within range of the player (skipping bots behind cover in the
// game), each for full damage. The "Lightning range" upgrade raises the
// level: +5 damage and +2 range per level.
constexpr float LIGHTNING_DAMAGE = 25.0f;
constexpr float LIGHTNING_DAMAGE_PER_LEVEL = 5.0f;
constexpr float LIGHTNING_COOLDOWN = 0.05f;  // seconds between shots (20/s)
constexpr float LIGHTNING_RANGE = 15.0f;
constexpr float LIGHTNING_RANGE_PER_LEVEL = 2.0f;
constexpr int LIGHTNING_CHAINS = 3;

inline float lightningDamage(int level) {
    return LIGHTNING_DAMAGE + (level - 1) * LIGHTNING_DAMAGE_PER_LEVEL;
}
inline float lightningRange(int level) {
    return LIGHTNING_RANGE + (level - 1) * LIGHTNING_RANGE_PER_LEVEL;
}

}  // namespace ArenaWeapons
