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
// More reach on an OpenArena map, whose halls are wider than the flat
// arena: in real runs 63-84 % of the beams on maps found no bot in reach,
// on the flat arena 44 %.
constexpr float LIGHTNING_MAP_REACH = 5.0f;
constexpr int LIGHTNING_CHAINS = 3;

inline float lightningDamage(int level) {
    return LIGHTNING_DAMAGE + (level - 1) * LIGHTNING_DAMAGE_PER_LEVEL;
}
inline float lightningRange(int level, bool onMap = false) {
    return LIGHTNING_RANGE + (level - 1) * LIGHTNING_RANGE_PER_LEVEL + (onMap ? LIGHTNING_MAP_REACH : 0.0f);
}
// "Too far for the lightning": a beam with no bot in reach while one is
// in the crosshair (within ~16 degrees, in sight) further off than reach.
constexpr float LIGHTNING_AIM_COS = 0.96f;
inline bool lightningTooFar(float aimedDist, float range) { return aimedDist > range; }

// Railgun: +15 damage per "railgun damage" upgrade level, 0.3 s cooldown.
constexpr float RAIL_DAMAGE = 50.0f;
constexpr float RAIL_DAMAGE_PER_LEVEL = 15.0f;
constexpr float RAIL_COOLDOWN = 0.3f;
// How far a rail or plasma shot flies: a Projectile moves 50 units a
// second for 2 s (core/game.h). The sim's player fires up to here.
constexpr float SHOT_RANGE = 100.0f;
// Plasma rifle: no upgrade in the game's shop (overclock can shorten
// the cooldown); 0.5 s cooldown.
constexpr float PLASMA_DAMAGE = 80.0f;
constexpr float PLASMA_COOLDOWN = 0.5f;

inline float railDamage(int level) {
    return RAIL_DAMAGE + (level - 1) * RAIL_DAMAGE_PER_LEVEL;
}

// Upgrade shop between waves (hud.cpp applyUpgrade): railgun damage
// (sniper damage in a Ghost run, GhostRules::sniperDamage),
// lightning range, max health (+25, full heal), move speed; each costs
// one point and stops at UPGRADE_MAX_LEVEL. Points per cleared wave:
// 1 + wave/3, plus 3 on boss waves (every 5th); the game multiplies
// both by the wave modifiers' points scale.
constexpr int UPGRADE_MAX_LEVEL = 5;
constexpr int UPGRADE_COST = 1;
constexpr float HEALTH_PER_LEVEL = 25.0f;
constexpr float SPEED_PER_LEVEL = 1.5f;

// Arena shield (F): seconds between uses (overclock can shorten it).
constexpr float SHIELD_COOLDOWN = 15.0f;

inline int upgradePointsForWave(int wave) {
    return (1 + wave / 3) + (wave % 5 == 0 ? 3 : 0);
}

// Clearing a wave tops health up to at least half of max health (never
// lowers it). Health did not refill between waves at all: playtests on
// OA maps died in wave 2 (60 damage in wave 1, the last 40 in wave 2).
constexpr float WAVE_CLEAR_HEALTH_FLOOR = 0.5f;

// Before a boss wave health refills to full: a player went into the wave-5
// boss at about half health twice in a row and died to it (2026-12-17/18).
inline float healthAfterWaveClear(float health, float maxHealth, bool bossNext = false) {
    if (bossNext) return maxHealth;
    const float floor = maxHealth * WAVE_CLEAR_HEALTH_FLOOR;
    return health < floor ? floor : health;
}

enum class Weapon { Railgun, Lightning, Plasma };

// What a player holding one weapon at a time uses (the sim's policy):
// lightning while a bot is in its range (it never misses there),
// otherwise the aimed weapon with the higher damage per second.
// nearestDist < 0: no bot alive.
inline Weapon chooseWeapon(float nearestDist, int railLevel, int lightningLevel, bool onMap = false) {
    if (nearestDist >= 0.0f && nearestDist < lightningRange(lightningLevel, onMap)) return Weapon::Lightning;
    float railDps = railDamage(railLevel) / RAIL_COOLDOWN;
    float plasmaDps = PLASMA_DAMAGE / PLASMA_COOLDOWN;
    return plasmaDps > railDps ? Weapon::Plasma : Weapon::Railgun;
}

}  // namespace ArenaWeapons
