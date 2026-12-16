#pragma once
// missions.h - one task at a time for the run, and what it pays (pure).
//
// A mission is there from wave 2 on. Done, it pays 10 % more score for the
// rest of the run, and the next one comes with the next shop; after five
// waves it is replaced. Missions ask for things a run does not need by
// itself (other weapons, jumping, speed), and they never make the player
// stronger: the default game is easy on purpose (ROADMAP "At a glance").
// The same 10 % can be bought in the shop, dearer each time: from wave 16
// on a real run had 30 to 69 points and nothing to spend them on.
#include <string>

namespace Missions {

enum Kind { NONE, UNHURT, FAST, LIGHTNING, PLASMA, AIR, MULTI, SHARP, AMBUSH, KINDS };

constexpr int FIRST_WAVE = 2;
constexpr int LASTS = 5;              // waves until another one comes
constexpr float BONUS_STEP = 0.10f;   // score per step
constexpr int COST_STEP = 5;          // shop: 5, 10, 15, ...
constexpr int MULTI_KILLS = 4;        // in one second
constexpr int SHARP_SHOTS = 5, SHARP_PERCENT = 80;

struct State {
    int kind = NONE;
    int progress = 0;
    int sinceWave = 0;  // first wave it can be done in
    int last = NONE;    // not the same one again
    int done = 0;       // missions done in this run
    int bought = 0;     // bonus steps from the shop
};

inline int cost(int bought) { return COST_STEP * ((bought > 0 ? bought : 0) + 1); }
inline int steps(const State& s) { return s.done + s.bought; }
inline float scoreScale(const State& s) { return 1.0f + BONUS_STEP * (float)steps(s); }
inline int percent(const State& s) { return 10 * steps(s); }

inline int goal(int kind) {
    switch (kind) {
        case LIGHTNING: return 10;
        case PLASMA: return 5;
        case AIR: return 5;
        case AMBUSH: return 5;
        default: return 1;
    }
}
inline float fastSeconds(bool ghost) { return ghost ? 20.0f : 10.0f; }

// Ghost has one weapon; the rail-only day has no lightning and no plasma.
inline bool available(int kind, bool ghost, bool railOnly) {
    if (kind == LIGHTNING || kind == PLASMA) return !ghost && !railOnly;
    if (kind == AMBUSH) return ghost;
    return kind > NONE && kind < KINDS;
}

// A new mission; `roll` is any number >= 0.
inline void assign(State& s, unsigned roll, int firstWave, bool ghost, bool railOnly) {
    int pool[KINDS], n = 0;
    for (int k = NONE + 1; k < KINDS; k++)
        if (k != s.last && available(k, ghost, railOnly)) pool[n++] = k;
    s.kind = s.last = pool[roll % (unsigned)n];
    s.progress = 0;
    s.sinceWave = firstWave;
}
inline bool needsNew(const State& s, int nextWave) {
    return nextWave >= FIRST_WAVE && (s.kind == NONE || nextWave - s.sinceWave >= LASTS);
}

// Adds n; true when that completes it (the state then has no mission).
inline bool advance(State& s, int n) {
    if (s.kind == NONE || n <= 0) return false;
    s.progress += n;
    if (s.progress < goal(s.kind)) return false;
    s.kind = NONE;
    s.progress = 0;
    s.done++;
    return true;
}

struct Kill { bool lightning = false, plasma = false, airborne = false, ambush = false; int inLastSecond = 1; };
inline bool onKill(State& s, const Kill& k) {
    const bool counts = (s.kind == LIGHTNING && k.lightning) || (s.kind == PLASMA && k.plasma) || (s.kind == AIR && k.airborne) ||
                        (s.kind == AMBUSH && k.ambush) || (s.kind == MULTI && k.inLastSecond >= MULTI_KILLS);
    return advance(s, counts ? 1 : 0);
}

// shots and hits without the lightning gun, which aims by itself.
struct Wave { bool hurt = true; float seconds = 0.0f; int shots = 0, hits = 0; bool ghost = false; };
inline bool onWaveClear(State& s, const Wave& w) {
    const bool ok = (s.kind == UNHURT && !w.hurt) || (s.kind == FAST && w.seconds <= fastSeconds(w.ghost)) ||
                    (s.kind == SHARP && w.shots >= SHARP_SHOTS && w.hits * 100 >= w.shots * SHARP_PERCENT);
    return advance(s, ok ? 1 : 0);
}

// ASCII upper case for the menu font.
inline std::string text(int kind, bool ghost, bool de) {
    const std::string n = std::to_string(goal(kind));
    const std::string sec = std::to_string((int)fastSeconds(ghost));
    switch (kind) {
        case UNHURT: return de ? "EINE WELLE OHNE SCHADEN" : "A WAVE WITHOUT DAMAGE";
        case FAST: return de ? "EINE WELLE IN " + sec + " SEKUNDEN" : "A WAVE WITHIN " + sec + " SECONDS";
        case LIGHTNING: return n + (de ? " KILLS MIT DEM BLITZ" : " LIGHTNING KILLS");
        case PLASMA: return n + (de ? " KILLS MIT PLASMA" : " PLASMA KILLS");
        case AIR: return n + (de ? " KILLS IM SPRUNG" : " KILLS WHILE JUMPING");
        case MULTI: return std::to_string(MULTI_KILLS) + (de ? " KILLS IN EINER SEKUNDE" : " KILLS IN ONE SECOND");
        case SHARP: return de ? "EINE WELLE MIT 80% TREFFERN, AB 5 SCHUESSEN" : "A WAVE WITH 80% HITS, 5 SHOTS OR MORE";
        case AMBUSH: return n + (de ? " KILLS AUS DEM HINTERHALT" : " KILLS FROM AMBUSH");
        default: return "";
    }
}
// "2/5" for the ones that count, else empty.
inline std::string progressText(const State& s) {
    return goal(s.kind) > 1 ? std::to_string(s.progress) + "/" + std::to_string(goal(s.kind)) : std::string();
}

// From a savegame: anything out of range is a fresh start.
inline bool valid(const State& s) {
    return s.kind >= NONE && s.kind < KINDS && s.last >= NONE && s.last < KINDS && s.progress >= 0 && s.progress < 100 &&
           s.sinceWave >= 0 && s.done >= 0 && s.done < 1000 && s.bought >= 0 && s.bought < 1000;
}

}  // namespace Missions
