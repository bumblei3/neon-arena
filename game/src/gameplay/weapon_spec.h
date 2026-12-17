// weapon_spec.h - weapon paths: one of two per run (pure, testable)
//
// Offered as a row of the wave-clear shop. Taking a path closes the other
// one for the run; it has LEVELS levels, each dearer than the last.
// Arena: the railgun (1, 2), the lightning gun (3, 4) or the plasma rifle (5, 6); Ghost: the sniper. Nothing carries over to
// the next run. Arena gets the choice after wave 9, when the shop runs
// out of other things to decide; Ghost after wave 3, because Ghost runs
// are short. Effects: weapons.cpp, game.cpp (plasma); the sim takes --spec N.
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
inline int count(bool ghost) { return ghost ? 2 : 6; }
// The path `dir` steps on from `path` of n, wrapping.
inline int step(int n, int path, int dir) {
    return ((path - 1 + dir) % n + n) % n + 1;
}
inline bool validState(bool ghost, int path, int level) {
    return path >= 1 && path <= count(ghost) && level >= 1 && level <= LEVELS;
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

// --- Lightning, path 3: Fork. From the bot hit the beam jumps on to the
// nearest ones around it.
constexpr float FORK_RADIUS = 9.0f;
constexpr float FORK_DAMAGE = 0.5f;  // share of the beam's damage
inline int forkBots(int path, int level) { return path == 3 && level > 0 ? level : 0; }
// --- Lightning, path 4: Focus. The beam stays on its bot, also when
// another comes closer, and grows stronger for FOCUS_SECONDS.
constexpr float FOCUS_SECONDS = 1.0f;
constexpr float FOCUS_GAP = 0.4f;  // this long without a hit: starts again
inline float focusMax(int path, int level) {
    return path == 4 && level > 0 ? (level == 1 ? 0.4f : level == 2 ? 0.7f : 1.0f) : 0.0f;
}
inline float focusScale(int path, int level, float seconds) {
    const float t = seconds < 0.0f ? 0.0f : seconds > FOCUS_SECONDS ? 1.0f : seconds / FOCUS_SECONDS;
    return 1.0f + focusMax(path, level) * t;
}

// --- Plasma, path 5: Seeker. A bolt turns towards the nearest bot ahead
// of it (within SEEK_RANGE, inside a cone of SEEK_CONE_COS), by up to
// seekTurn radians a second.
constexpr float SEEK_RANGE = 25.0f;
constexpr float SEEK_CONE_COS = 0.7f;  // about 45 degrees off its course
inline float seekTurn(int path, int level) {
    return path == 5 && level > 0 ? (level == 1 ? 1.5f : level == 2 ? 2.5f : 3.5f) : 0.0f;
}
// --- Plasma, path 6: Blast. Where a bolt lands (a bot, a wall, cover) it
// bursts: bots within BLAST_RADIUS take a share of its damage.
constexpr float BLAST_RADIUS = 4.0f;
inline float blastShare(int path, int level) {
    return path == 6 && level > 0 ? (level == 1 ? 0.30f : level == 2 ? 0.45f : 0.60f) : 0.0f;
}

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
    if (ghost) return path == 1 ? (german ? "JÄGER" : "HUNTER") : "SABOTEUR";
    if (path == 3) return german ? "LG GABEL" : "LG FORK";
    if (path == 4) return german ? "LG FOKUS" : "LG FOCUS";
    if (path == 5) return german ? "PL SUCHER" : "PL SEEKER";
    if (path == 6) return german ? "PL WUCHT" : "PL BLAST";
    return path == 1 ? (german ? "DURCHSCHLAG" : "PIERCE") : (german ? "KETTENBLITZ" : "ARC");
}

// What the path does at a level, for the line at the bottom of the shop.
inline std::string text(bool ghost, int path, int level, bool german) {
    char b[96];
    if (!ghost && path == 1) {
        const int n = pierceBots(1, level);
        snprintf(b, sizeof b, german ? "TRIFFT AUCH %d BOT%s DAHINTER" : "ALSO HITS %d BOT%s BEHIND", n, n == 1 ? "" : "S");
    } else if (!ghost && path == 3) {
        const int n = forkBots(3, level);
        snprintf(b, sizeof b, german ? "BLITZ SPRINGT AUF %d BOT%s, %d%% SCHADEN" : "LIGHTNING JUMPS TO %d BOT%s, %d%% DAMAGE", n,
                 n == 1 ? "" : "S", (int)(FORK_DAMAGE * 100.0f + 0.5f));
    } else if (!ghost && path == 4) {
        snprintf(b, sizeof b, german ? "BLITZ AUF EINEM BOT: BIS +%d%% SCHADEN" : "LIGHTNING ON ONE BOT: UP TO +%d%% DAMAGE",
                 (int)(focusMax(4, level) * 100.0f + 0.5f));
    } else if (!ghost && path == 5) {
        snprintf(b, sizeof b, german ? "PLASMA LENKT AUF BOTS EIN, %d GRAD/S" : "PLASMA STEERS TO BOTS, %d DEG/S",
                 (int)(seekTurn(5, level) * 57.2958f + 0.5f));
    } else if (!ghost && path == 6) {
        snprintf(b, sizeof b, german ? "EINSCHLAG TRIFFT DEN UMKREIS, %d%% SCHADEN" : "IMPACT HITS AROUND IT, %d%% DAMAGE",
                 (int)(blastShare(6, level) * 100.0f + 0.5f));
    } else if (!ghost) {
        const int n = arcBots(2, level);
        snprintf(b, sizeof b, german ? "SPRINGT AUF %d BOT%s, %d%% SCHADEN" : "JUMPS TO %d BOT%s NEARBY, %d%% DAMAGE", n,
                 n == 1 ? "" : "S", (int)(ARC_DAMAGE * 100.0f + 0.5f));
    } else if (path == 1) {
        snprintf(b, sizeof b, german ? "NACHLADEN: KILL %.2fS, TREFFER %.1fS" : "RELOAD: KILL %.2fS, HIT %.1fS",
                 (double)sniperLockout(true, true, 1, level), (double)sniperLockout(true, false, 1, level));
    } else {
        snprintf(b, sizeof b, german ? "KILL BETÄUBT BOTS IM UMKREIS %.1fS" : "A KILL STUNS NEARBY BOTS %.1fS",
                 (double)killStun(2, level));
    }
    return b;
}

}  // namespace WeaponSpec
