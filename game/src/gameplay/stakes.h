// stakes.h - "Raise the stakes", a shop point sink (pure, testable)
//
// Bought in the wave-clear shop: the next wave only gets tougher bots and
// pays more score. Opt-in, so the default game stays as easy as the
// player likes it (ROADMAP "At a glance", item 1). Every purchase in a
// run costs one point more than the last, so points never run out of use.
// It pays score, not upgrade points: those would pay for the next one.
// The sim (--playtest) never buys it.
#pragma once

namespace Stakes {

constexpr int MAX_PER_WAVE = 3;
constexpr int FIRST_COST = 2;

// Price of the next purchase after `boughtInRun` of them.
inline int cost(int boughtInRun) { return FIRST_COST + (boughtInRun > 0 ? boughtInRun : 0); }

inline bool canBuy(int points, int boughtInRun, int forNextWave) {
    return forNextWave < MAX_PER_WAVE && points >= cost(boughtInRun);
}

// Factors for a wave played at `level` (0 = none bought, all 1).
inline float healthScale(int level) { return 1.0f + 0.25f * level; }
inline float damageScale(int level) { return 1.0f + 0.20f * level; }
inline float scoreScale(int level) { return 1.0f + 0.50f * level; }

// A level read from a savegame: anything out of range is none.
inline int validLevel(int level) { return level >= 0 && level <= MAX_PER_WAVE ? level : 0; }

}  // namespace Stakes
