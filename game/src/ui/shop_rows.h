// shop_rows.h - Rows of the wave-clear shop and how the selection moves (pure)
//
// 0-3 base upgrades, 4-5 the overclock offers (only when offered), then
// two point sinks that keep points useful once everything is maxed:
// HEAL (full health) and REROLL (two new overclock offers), 1 point each.
#pragma once

namespace ShopRows {

constexpr int HEAL = 6;
constexpr int REROLL = 7;
constexpr int SINK_COST = 1;

// Rows in navigation order; returns how many.
inline int visible(bool offerA, bool offerB, int out[8]) {
    int n = 0;
    for (int i = 0; i < 4; i++) out[n++] = i;
    if (offerA) out[n++] = 4;
    if (offerB) out[n++] = 5;
    out[n++] = HEAL;
    out[n++] = REROLL;
    return n;
}

// The row dir steps from current, wrapping; a row that vanished (an offer
// bought out) continues from the top.
inline int move(int current, int dir, bool offerA, bool offerB) {
    int rows[8];
    const int n = visible(offerA, offerB, rows);
    int at = -1;
    for (int i = 0; i < n; i++) if (rows[i] == current) at = i;
    if (at < 0) return rows[0];
    return rows[((at + dir) % n + n) % n];
}

// HEAL is worth buying only when health is not full.
inline bool healUseful(float health, float maxHealth) { return health < maxHealth - 0.5f; }

// REROLL is worth buying only when more overclocks qualify than the two
// on offer (otherwise the same ones come back).
inline bool rerollUseful(int eligibleOverclocks) { return eligibleOverclocks > 2; }

}  // namespace ShopRows
