// masterpiece.h - masterpieces: the big buys late in a run (pure, testable)
//
// Real runs had 8-14 shop points left over from wave 11 on (2026-12-26):
// everything worth having was bought. A masterpiece is something to save
// for. Up to MAX in a run, for 15, 30 and 45 points (with only one there
// were 53 left in wave 44), each once:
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
constexpr int COST = 15;       // the first: about three waves of points; each further one 15 more
constexpr int MAX = 3;

inline bool offered(int clearedWave) { return clearedWave >= FROM_WAVE; }

// The ones taken, as a bit set.
inline bool has(int taken, int m) { return m > 0 && m < 31 && (taken >> m & 1); }
inline int with(int taken, int m) { return taken | 1 << m; }
inline int count(int taken) {
    int n = 0;
    for (int m = 1; m < 31; m++) n += has(taken, m) ? 1 : 0;
    return n;
}
inline int cost(int taken) { return COST * (count(taken) + 1); }
inline bool canBuy(int points, int taken) { return count(taken) < MAX && points >= cost(taken); }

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
// when this run cannot take it (any more). NONE when nothing is left.
inline int step(int m, int dir, int taken, bool lightning, int paths, int firstPath) {
    const int n = DOUBLE + paths;
    if (m < 1 || m > n) m = STORM;
    const auto open = [&](int k) { return !has(taken, k) && valid(k, lightning, paths, firstPath); };
    if (dir == 0) {
        if (open(m)) return m;
        dir = 1;
    }
    for (int k = 0; k < n; k++) {
        m = ((m - 1 + dir) % n + n) % n + 1;
        if (open(m)) return m;
    }
    return NONE;
}

// Level of `path`: the first path's own, full for one from here.
inline int pathLevel(int path, int firstPath, int firstLevel, int taken) {
    if (path != 0 && path == firstPath) return firstLevel;
    return path != 0 && has(taken, DOUBLE + path) ? WeaponSpec::LEVELS : 0;
}

// --- Storm. A bot killed by the discharge does not set off another.
constexpr float STORM_RADIUS = 9.0f;
constexpr float STORM_DAMAGE = 120.0f;

// --- Chance.
constexpr float CHANCE_HEALTH = 0.5f;   // of max health
constexpr float CHANCE_SHIELD = 2.0f;   // seconds, not into the same pile again
inline bool saves(int taken, bool used) { return has(taken, CHANCE) && !used; }

inline std::string name(int m, bool ghost, bool german) {
    if (m == STORM) return german ? "BLITZGEWITTER" : "THUNDERSTORM";
    if (m == CHANCE) return german ? "ZWEITE CHANCE" : "SECOND CHANCE";
    return std::string(german ? "PFAD " : "PATH ") + WeaponSpec::name(ghost, secondPath(m), german);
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

// The ones taken, for the line at the bottom of the shop.
inline std::string list(int taken, bool chanceUsed, bool ghost, bool german) {
    std::string out;
    for (int m = 1; m < 31; m++) {
        if (!has(taken, m)) continue;
        out += (out.empty() ? "" : " + ") + name(m, ghost, german);
        if (m == CHANCE && chanceUsed) out += german ? " (VERBRAUCHT)" : " (USED)";
    }
    return out;
}

}  // namespace Masterpiece
