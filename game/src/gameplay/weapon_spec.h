// weapon_spec.h - weapon paths: one of two per run (pure, testable)
//
// Offered as a row of the wave-clear shop. Taking a path closes the other
// one for the run; it has LEVELS levels, each dearer than the last.
// Arena changes the railgun, Ghost the sniper. Nothing carries over to
// the next run. Arena gets the choice after wave 9, when the shop runs
// out of other things to decide; Ghost after wave 3, because Ghost runs
// are short. Effects: weapons.cpp; the sim takes --spec 1|2.
#pragma once
#include <cstdio>
#include <string>
#include "gameplay/ghost_rules.h"

namespace WeaponSpec {

constexpr int NONE = 0;  // no path taken yet; otherwise 1 or 2
constexpr int LEVELS = 3;
constexpr int ARENA_FROM_WAVE = 9;  // the shop after this wave is the first with the row
constexpr int GHOST_FROM_WAVE = 3;

inline bool offered(bool ghost, int clearedWave) {
    return clearedWave >= (ghost ? GHOST_FROM_WAVE : ARENA_FROM_WAVE);
}

// Price of the next level at `level` (0 = path not taken): 2, 4, 6.
inline int cost(int level) { return 2 * (level + 1); }
inline bool canBuy(int points, int level) { return level < LEVELS && points >= cost(level); }

// Path and level read from a savegame: both valid or none.
inline bool validState(int path, int level) {
    return (path == 1 || path == 2) && level >= 1 && level <= LEVELS;
}

// --- Railgun, path 1: Pierce. Bots behind the one hit take full damage.
inline int pierceBots(int path, int level) {
    if (path != 1 || level < 1) return 0;
    return level == 1 ? 1 : level == 2 ? 2 : 4;
}
// --- Railgun, path 2: Arc. The hit jumps to the nearest bots around it.
constexpr float ARC_RADIUS = 9.0f;
constexpr float ARC_DAMAGE = 0.5f;  // share of the shot's damage
inline int arcBots(int path, int level) { return path == 2 && level > 0 ? level : 0; }

// --- Sniper, path 1: Hunter. Shorter lockout after a kill, and after a
// hit that does not kill (bosses). A miss costs the full lockout.
inline float sniperLockout(bool hit, bool killed, int path, int level) {
    if (path == 1 && level > 0 && killed) return level == 1 ? 0.60f : level == 2 ? 0.45f : 0.30f;
    if (path == 1 && level > 0 && hit) return level == 1 ? 1.20f : level == 2 ? 1.00f : 0.80f;
    return GhostRules::sniperLockout(hit, killed);
}
// --- Sniper, path 2: Saboteur. A kill stuns the drones around it (no bosses).
constexpr float STUN_RADIUS = 10.0f;
inline float killStun(int path, int level) {
    return path == 2 && level > 0 ? 0.5f + 0.5f * (float)level : 0.0f;
}

inline const char* name(bool ghost, int path, bool german) {
    if (ghost) return path == 1 ? (german ? "JAEGER" : "HUNTER") : "SABOTEUR";
    return path == 1 ? (german ? "DURCHSCHLAG" : "PIERCE") : (german ? "KETTENBLITZ" : "ARC");
}

// What the path does at a level, for the line at the bottom of the shop.
inline std::string text(bool ghost, int path, int level, bool german) {
    char b[96];
    if (!ghost && path == 1) {
        const int n = pierceBots(1, level);
        snprintf(b, sizeof b, german ? "TRIFFT AUCH %d BOT%s DAHINTER" : "ALSO HITS %d BOT%s BEHIND", n, n == 1 ? "" : "S");
    } else if (!ghost) {
        const int n = arcBots(2, level);
        snprintf(b, sizeof b, german ? "SPRINGT AUF %d BOT%s, %d%% SCHADEN" : "JUMPS TO %d BOT%s NEARBY, %d%% DAMAGE", n,
                 n == 1 ? "" : "S", (int)(ARC_DAMAGE * 100.0f + 0.5f));
    } else if (path == 1) {
        snprintf(b, sizeof b, german ? "NACHLADEN: KILL %.2fS, TREFFER %.1fS" : "RELOAD: KILL %.2fS, HIT %.1fS",
                 (double)sniperLockout(true, true, 1, level), (double)sniperLockout(true, false, 1, level));
    } else {
        snprintf(b, sizeof b, german ? "KILL BETAEUBT BOTS IM UMKREIS %.1fS" : "A KILL STUNS NEARBY BOTS %.1fS",
                 (double)killStun(2, level));
    }
    return b;
}

}  // namespace WeaponSpec
