// surge.h - late waves come in two surges (pure, testable)
//
// Waves stop growing at 15 bots, the player does not: in a real run from
// wave 11 to 44 (2026-12-31) a wave took 8 s on average, some 2 s, nearly
// as long as the shop after it. From FROM_WAVE on a normal wave sends as
// many bots again once at most NEXT_AT are left. The bots stay as they are.
// Arena only: a Ghost wave takes over a minute by itself, and with a second
// surge 12 of 15 automatic runs had a wave of more than three.
#pragma once

namespace Surge {

constexpr int FROM_WAVE = 20;
constexpr int NEXT_AT = 3;

// Surges still to come when a wave starts. None for waves that bring more
// bots by themselves (swarm, splitters), bosses, and a shrinking arena,
// where more time means less room (waves 21 and 26 cost three times the
// damage with 30 drones). `edited`: a wave set in waves.json stays as set.
inline int after(int wave, bool ghost, bool boss, bool swarm, bool splitters, bool shrinks, bool edited) {
    return wave >= FROM_WAVE && !ghost && !boss && !swarm && !splitters && !shrinks && !edited ? 1 : 0;
}

inline bool due(int left, int alive) { return left > 0 && alive <= NEXT_AT; }

}  // namespace Surge
