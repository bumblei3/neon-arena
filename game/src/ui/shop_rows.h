// shop_rows.h - Rows of the wave-clear shop and how the selection moves (pure)
//
// 0-3 base upgrades, 4-5 the overclock offers (only when offered), then
// the point sinks that keep points useful once everything is maxed:
// HEAL (full health) and REROLL (two new overclock offers), 1 point each;
// STAKES (a harder next wave for more score, gameplay/stakes.h); DROP
// (remove an overclock, buff and drawback; only when one is active).
// The order is the order on screen, top to bottom.
#pragma once
#include <cmath>
#include <string>

namespace ShopRows {

constexpr int HEAL = 6;
constexpr int REROLL = 7;
constexpr int STAKES = 8;
constexpr int DROP = 9;
constexpr int SPEC = 10;  // the weapon path (gameplay/weapon_spec.h), below the base rows
constexpr int BONUS = 11;  // 10 % more score for the run (gameplay/missions.h)
constexpr int MASTER = 12;  // the masterpiece (gameplay/masterpiece.h), below the weapon path
constexpr int MAX_ROWS = 13;
constexpr int SINK_COST = 1;
constexpr int DROP_COST = 3;

// Rows in navigation order; returns how many.
inline int visible(bool offerA, bool offerB, bool canDrop, int out[MAX_ROWS], bool spec = false, bool master = false) {
    int n = 0;
    for (int i = 0; i < 4; i++) out[n++] = i;
    if (spec) out[n++] = SPEC;
    if (master) out[n++] = MASTER;
    if (offerA) out[n++] = 4;
    if (offerB) out[n++] = 5;
    out[n++] = HEAL;
    out[n++] = REROLL;
    out[n++] = STAKES;
    out[n++] = BONUS;
    if (canDrop) out[n++] = DROP;
    return n;
}

// The row dir steps from current, wrapping; a row that vanished (an offer
// bought out) continues from the top.
inline int move(int current, int dir, bool offerA, bool offerB, bool canDrop, bool spec = false, bool master = false) {
    int rows[MAX_ROWS];
    const int n = visible(offerA, offerB, canDrop, rows, spec, master);
    int at = -1;
    for (int i = 0; i < n; i++) if (rows[i] == current) at = i;
    if (at < 0) return rows[0];
    return rows[((at + dir) % n + n) % n];
}

// HEAL is worth buying only when health is not full.
inline bool healUseful(float health, float maxHealth) { return health < maxHealth - 0.5f; }

// The shop warns when the next wave would start at half health or less.
// Clearing a wave tops health up to exactly half (arena_weapons.h), so
// every badly hurt player lands here.
inline bool healthLow(float health, float maxHealth) { return health <= maxHealth * 0.5f + 0.5f; }

// Leaving the shop: stop once at FULL HEAL when badly hurt and able to
// pay. A real run left with 45 of 90 HP and 3 points and died (2026-12-16).
// Not when the player is on that row already: then it is a decision.
inline bool remindHeal(float health, float maxHealth, int points, int selection, bool reminded) {
    return !reminded && selection != HEAL && points >= SINK_COST && healthLow(health, maxHealth);
}

// "(45/90)" beside FULL HEAL: nothing else in the shop shows health.
// Rounded up, so a living player never reads 0.
inline std::string healthText(float health, float maxHealth) {
    return "(" + std::to_string((int)std::ceil(health)) + "/" + std::to_string((int)std::lround(maxHealth)) + ")";
}

// REROLL is worth buying only when more overclocks qualify than the two
// on offer (otherwise the same ones come back).
inline bool rerollUseful(int eligibleOverclocks) { return eligibleOverclocks > 2; }

// DROP: the overclock LEFT/RIGHT steps to among the active ones, wrapping.
// dir 0 keeps the choice, or moves on to the next active one when it is
// gone. -1 when none is active.
inline int stepDrop(const bool active[], int count, int current, int dir) {
    if (count <= 0) return -1;
    if (current < 0 || current >= count) { current = 0; dir = 0; }
    if (dir == 0) {
        if (active[current]) return current;
        dir = 1;
    }
    for (int k = 1; k <= count; k++) {
        const int i = ((current + dir * k) % count + count) % count;
        if (active[i]) return i;
    }
    return -1;
}

}  // namespace ShopRows
