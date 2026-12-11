#pragma once
// unlocks.h - which overclocks the shop may offer, kept across runs.
//
// Three overclocks are open from the start; each of the others opens
// with an achievement (achievements.dat keeps those across runs, so no
// file of its own). The shop (Game::rollOverclockOffers) offers only
// unlocked ones; --overclock in scripted runs ignores the locks; the
// game-over panel lists what this run unlocked; the achievement popup
// names the overclock it opens.

#include "gameplay/achievements.h"
#include "gameplay/overclock_rules.h"

namespace Unlocks {

using AID = AchievementSystem::ID;

// The achievement that opens overclock `id`, or -1 when it is open from
// the start.
inline int unlockAchievement(int id) {
    switch (id) {
        case OverclockRules::RAIL:
        case OverclockRules::ADRENALINE:
        case OverclockRules::RISKY:  return -1;
        case OverclockRules::BLAST:  return (int)AID::WAVE_5;         // first boss
        case OverclockRules::SHIELD: return (int)AID::PERFECT_WAVE;   // a wave without damage
        case OverclockRules::CHAIN:  return (int)AID::MULTIKILL_3;    // 3 kills in a second
        case OverclockRules::PLASMA: return (int)AID::WAVE_10;
        case OverclockRules::PHASE:  return (int)AID::KILL_100;       // lifetime kills
        default:                     return -1;
    }
}

inline bool isUnlocked(int id, const AchievementSystem::AchievementProgress& p) {
    const int a = unlockAchievement(id);
    return a < 0 || p.isUnlocked((AID)a);
}

// Bit i: overclock i is unlocked.
inline unsigned unlockedMask(const AchievementSystem::AchievementProgress& p) {
    unsigned m = 0;
    for (int i = 0; i < OverclockRules::COUNT; i++)
        if (isUnlocked(i, p)) m |= 1u << i;
    return m;
}

// The overclock an achievement opens, or -1.
inline int overclockFor(AID a) {
    for (int i = 0; i < OverclockRules::COUNT; i++)
        if (unlockAchievement(i) == (int)a) return i;
    return -1;
}

}  // namespace Unlocks
