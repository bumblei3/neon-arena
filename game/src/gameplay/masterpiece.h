// masterpiece.h - the masterpiece: one big buy late in a run (pure, testable)
//
// Real runs had 8-14 shop points left over from wave 11 on (2026-12-26):
// everything worth having was bought. The masterpiece is something to
// save for: one per run, COST points, one of
//   STORM   each kill with the lightning gun discharges into the bots around
//   CHANCE  one deadly hit leaves half health instead (once)
//   DOUBLE  a second weapon path (weapon_spec.h) at full level
// Nothing carries over to the next run. Effects: weapons.cpp (storm),
// game_runs.cpp (chance), Game::pathLevel (double).
#pragma once
#include <cstdio>
#include <string>
#include "gameplay/weapon_spec.h"

namespace Masterpiece {

constexpr int NONE = 0;
constexpr int STORM = 1;
constexpr int CHANCE = 2;
constexpr int DOUBLE = 2;  // + path: 3 is the second path 1, 4 path 2, ...

constexpr int FROM_WAVE = 11;  // the shop after this wave is the first with the row
constexpr int COST = 15;       // about three waves of points

inline bool offered(int clearedWave) { return clearedWave >= FROM_WAVE; }
inline bool canBuy(int points, int taken) { return taken == NONE && points >= COST; }

inline int secondPath(int m) { return m > DOUBLE ? m - DOUBLE : 0; }

// Can this run take m? The storm needs the lightning gun, a second path a
// first one (and another one). `paths`: how many the loadout has.
inline bool valid(int m, bool lightning, int paths, int firstPath) {
    if (m == STORM) return lightning;
    if (m == CHANCE) return true;
    const int p = secondPath(m);
    return p >= 1 && p <= paths && firstPath != 0 && p != firstPath;
}

// The choice `dir` steps on from m, wrapping; dir 0 keeps it, or moves on
// when this run cannot take it. CHANCE is always there, so it ends.
inline int step(int m, int dir, bool lightning, int paths, int firstPath) {
    const int n = DOUBLE + paths;
    if (m < 1 || m > n) m = STORM;
    if (dir == 0) {
        if (valid(m, lightning, paths, firstPath)) return m;
        dir = 1;
    }
    do m = ((m - 1 + dir) % n + n) % n + 1; while (!valid(m, lightning, paths, firstPath));
    return m;
}

// Level of `path`: the first path's own, full for the second one.
inline int pathLevel(int path, int firstPath, int firstLevel, int m) {
    if (path != 0 && path == firstPath) return firstLevel;
    return path != 0 && path == secondPath(m) ? WeaponSpec::LEVELS : 0;
}

// --- Storm. A bot killed by the discharge does not set off another.
constexpr float STORM_RADIUS = 9.0f;
constexpr float STORM_DAMAGE = 120.0f;

// --- Chance.
constexpr float CHANCE_HEALTH = 0.5f;   // of max health
constexpr float CHANCE_SHIELD = 2.0f;   // seconds, not into the same pile again
inline bool saves(int m, bool used) { return m == CHANCE && !used; }

inline std::string name(int m, bool ghost, bool german) {
    if (m == STORM) return german ? "BLITZGEWITTER" : "THUNDERSTORM";
    if (m == CHANCE) return german ? "ZWEITE CHANCE" : "SECOND CHANCE";
    return std::string(german ? "2. PFAD " : "2ND PATH ") + WeaponSpec::name(ghost, secondPath(m), german);
}

// For the ShopStats line (sim/shop_stats.h): no spaces, always English.
inline std::string logName(int m) {
    return m == STORM ? "storm" : m == CHANCE ? "chance" : "double" + std::to_string(secondPath(m));
}

inline std::string text(int m, bool ghost, bool german) {
    char b[96];
    if (m == STORM)
        snprintf(b, sizeof b, german ? "BLITZ-KILLS ENTLADEN SICH: %d SCHADEN IM UMKREIS" : "LIGHTNING KILLS DISCHARGE: %d DAMAGE AROUND",
                 (int)STORM_DAMAGE);
    else if (m == CHANCE)
        snprintf(b, sizeof b, german ? "EINMAL STATT TOD: WEITER MIT %d%% LEBEN" : "ONCE INSTEAD OF DEATH: ON WITH %d%% HEALTH",
                 (int)(CHANCE_HEALTH * 100.0f + 0.5f));
    else
        return WeaponSpec::text(ghost, secondPath(m), WeaponSpec::LEVELS, german);
    return b;
}

}  // namespace Masterpiece
