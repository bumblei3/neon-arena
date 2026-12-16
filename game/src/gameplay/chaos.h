// chaos.h - MOD_CHAOS: every drone of the wave has its own temper (pure, testable)
//
// A third of the drones is dull (slow, weak, strikes rarely), a third wild
// (fast, tough, strikes often), the rest normal. The tempers are dealt from
// a shuffled hand, not rolled one by one, so a wave never comes out all wild
// and the total health and damage stay about where they are without Chaos
// (the default game is easy on purpose, ROADMAP "At a glance", item 1).
// Bosses keep their own stats. Wild drones are tinted red, dull ones blue,
// both with a ring on the ground (bots.cpp).
#pragma once

#include <cstdlib>
#include <utility>
#include <vector>

namespace Chaos {

enum Temper { NORMAL = 0, WILD = 1, DULL = 2 };

inline float healthScale(int t) { return t == WILD ? 1.4f : t == DULL ? 0.6f : 1.0f; }
inline float speedScale(int t) { return t == WILD ? 1.35f : t == DULL ? 0.7f : 1.0f; }
inline float cooldownScale(int t) { return t == WILD ? 0.7f : t == DULL ? 1.6f : 1.0f; }

// One temper per drone. From two drones on there is a dull one, and never
// more wild than dull ones.
template <class Rnd>
inline std::vector<int> deal(int count, Rnd&& rnd) {
    static const int order[3] = {DULL, WILD, NORMAL};
    std::vector<int> hand;
    for (int i = 0; i < count; i++) hand.push_back(order[i % 3]);
    for (int i = count - 1; i > 0; i--) std::swap(hand[i], hand[rnd() % (i + 1)]);
    return hand;
}
inline std::vector<int> deal(int count) { return deal(count, [] { return rand(); }); }

} // namespace Chaos
