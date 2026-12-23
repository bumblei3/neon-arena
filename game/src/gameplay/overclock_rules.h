#pragma once
// overclock_rules.h - numbers and pure rules of the Overclock upgrades.
//
// Every overclock has a buff and a bug (a drawback). They are offered in
// the wave-clear shop below the four base upgrades (hud.cpp): two random
// offers per shop, from the overclocks that fit the loadout and are not
// at their max level. One point each. OverclockManager (overclock.cpp)
// applies them to Game; the game code reads the Game fields named below.
//
// The --playtest sim does not buy overclocks: it stays comparable with
// real runs that never take one.

namespace OverclockRules {

enum Id {
    RAIL = 0,     // Railgun Overclock / Feedback Loop
    PLASMA,       // Plasma Overdrive / Overheat
    CHAIN,        // Lightning Chain+ / Backlash
    ADRENALINE,   // Adrenaline Rush / Fragile
    SHIELD,       // Shield Glitch / System Crash
    BLAST,        // Chain Reaction / Friendly Fire
    RISKY,        // Risky Multiplier / Score Leak
    PHASE,        // Phase Shift / Phase Lock
    COUNT
};

// Railgun Overclock: railgun and Ghost sniper damage x1.3 per level
// (Game::railDamageMult). Feedback Loop: a shot that hits no bot costs
// 3 / 5 / 7 HP at level 1 / 2 / 3 (Game::railMissDamage), and never takes
// health under RAIL_MISS_FLOOR of the maximum: at 5 / 8 / 10 down to 1 HP a
// player lost 148 of 208 HP to it in two waves and died (2026-12-23), the
// third run it ended. Before that it was 5 per level: 15 HP a miss.
constexpr float RAIL_DAMAGE_STEP = 1.3f;
inline float railMissDamageAt(int level) {
    if (level <= 0) return 0.0f;
    return level == 1 ? 3.0f : level == 2 ? 5.0f : 7.0f;
}
constexpr float RAIL_MISS_FLOOR = 0.25f;
inline float railMissCost(float health, float maxHealth, float damage) {
    const float most = health - RAIL_MISS_FLOOR * maxHealth;
    return most <= 0.0f ? 0.0f : damage < most ? damage : most;
}

// The next hit gives back what the last miss took, up to max health: one
// miss can be made good, a row of them cannot. Returns the HP to add.
inline float railMissRefund(float health, float maxHealth, float lastMissCost) {
    const float room = maxHealth - health;
    if (lastMissCost <= 0.0f || room <= 0.0f) return 0.0f;
    return lastMissCost < room ? lastMissCost : room;
}

// Plasma Overdrive: plasma cooldown x0.85 per level. Overheat: every shot
// adds one heat, heat cools by PLASMA_HEAT_DECAY per second; at
// PLASMA_HEAT_MAX the rifle locks for 1 s per level
// (Game::plasmaOverheatPenalty) and the heat resets. At level 1 (a shot
// every 0.425 s) that is about 6 s of steady fire, at level 3 about 3.5 s.
constexpr float PLASMA_COOLDOWN_STEP = 0.85f;
constexpr float PLASMA_HEAT_MAX = 8.0f;
constexpr float PLASMA_HEAT_DECAY = 1.0f;
constexpr float PLASMA_OVERHEAT_LOCK = 1.0f;

// Lightning Chain+: +1 chained target per level. Backlash: while the beam
// is on a target it shocks the player for BACKLASH_DAMAGE, on average
// BACKLASH_RATE times a second per level (Game::lightningBacklashChance
// holds that rate; each beam rolls rate x its cooldown, 20 beams a second).
constexpr float BACKLASH_RATE = 0.25f;
constexpr float BACKLASH_DAMAGE = 6.0f;

// Adrenaline Rush: move speed x1.15 per level. Fragile: max HP x0.9.
constexpr float ADRENALINE_SPEED_STEP = 1.15f;
constexpr float FRAGILE_HP_STEP = 0.90f;

// Shield Glitch: shield cooldown x0.75 per level. System Crash: 10 % per
// level that the shield fails to come up; the cooldown is spent anyway
// (Game::shieldCrashChance).
constexpr float SHIELD_COOLDOWN_STEP = 0.75f;
constexpr float SHIELD_CRASH_CHANCE = 0.10f;

// Chain Reaction: a killed bot bursts, BLAST_DAMAGE per level to the
// other bots within BLAST_RADIUS (Game::chainBlastLevel). A burst kill
// does not burst again. Friendly Fire: the player takes
// BLAST_SELF_DAMAGE when within the radius (Game::chainBlastHurtsPlayer).
constexpr float BLAST_DAMAGE = 25.0f;
constexpr float BLAST_RADIUS = 7.0f;
constexpr float BLAST_SELF_DAMAGE = 10.0f;

// Risky Multiplier: score x1.5 per level (Game::scoreMultiplierFloat).
// Score Leak: lose SCORE_LEAK points per second per level
// (Game::scoreDecayRate, points per second).
constexpr float RISKY_SCORE_STEP = 1.5f;
constexpr float SCORE_LEAK = 5.0f;

// Phase Shift: invulnerable PHASE_TIME per level after a kill
// (Game::phaseShiftKills = level). Phase Lock: no shooting while phased
// (Game::phaseFireLock).
constexpr float PHASE_TIME = 0.5f;

// Drawbacks (Feedback Loop, Backlash, Friendly Fire) hurt but never kill:
// they leave 1 HP. Two real runs in a row had ended on a missed shot.
inline float drawbackDamage(float health, float damage) {
    const float most = health > 1.0f ? health - 1.0f : 0.0f;
    return damage < most ? damage : most;
}

inline bool availableFor(int id, bool ghost) {
    if (id < 0 || id >= COUNT) return false;
    if (!ghost) return true;
    // Ghost has the sniper (rail slot), no plasma, lightning or shield.
    return id == RAIL || id == ADRENALINE || id == BLAST || id == RISKY || id == PHASE;
}

// Plasma heat after one shot; returns true when this shot overheats
// (the caller locks the rifle and resets the heat).
// Backlash chance of one beam: the per-second rate spread over the beams.
inline float backlashChancePerBeam(float ratePerSec, float beamCooldown) {
    float p = ratePerSec * beamCooldown;
    return p > 1.0f ? 1.0f : p;
}

inline bool plasmaShotOverheats(float& heat) {
    heat += 1.0f;
    if (heat >= PLASMA_HEAT_MAX) { heat = 0.0f; return true; }
    return false;
}
inline float plasmaHeatCool(float heat, float dt) {
    heat -= PLASMA_HEAT_DECAY * dt;
    return heat < 0.0f ? 0.0f : heat;
}

// Score leak with a fractional carry: returns whole points to take off
// this frame, keeps the rest in carry (the old code cast each frame's
// 0.01 points to int and never took anything).
inline int scoreLeak(float pointsPerSec, float dt, float& carry) {
    if (pointsPerSec <= 0.0f) return 0;
    carry += pointsPerSec * dt;
    int whole = (int)carry;
    carry -= (float)whole;
    return whole;
}

// Two distinct shop offers. eligible[i]: overclock i fits the loadout
// and is below its max level. r1, r2: any non-negative random ints.
// Writes -1 where there is nothing left to offer.
inline void rollOffers(const bool eligible[COUNT], int r1, int r2, int out[2]) {
    int pool[COUNT];
    int n = 0;
    for (int i = 0; i < COUNT; i++)
        if (eligible[i]) pool[n++] = i;
    out[0] = out[1] = -1;
    if (n == 0) return;
    int a = r1 % n;
    out[0] = pool[a];
    if (n == 1) return;
    int b = r2 % (n - 1);
    if (b >= a) b++;
    out[1] = pool[b];
}

// The weapon an overclock makes stronger, as a WaveStats::Weapon index
// (rail 0, lightning 1, plasma 2, sniper 3); -1 when it is not a weapon's.
inline int weaponOf(int id, bool ghost) {
    if (id == RAIL) return ghost ? 3 : 0;
    if (id == PLASMA) return 2;
    if (id == CHAIN) return 1;
    return -1;
}

// Offers for a weapon the run hardly uses come up less often: the player
// bought Plasma Overdrive 33 times (log of 2026-12-23) with 14 plasma shots
// fired. Once OFFER_KNOWN_SHOTS tell what the run plays with, such an
// overclock stays in the pool only one time in OFFER_UNUSED_ONE_IN; two
// offers always remain if there were two. rolls: a random int per overclock.
constexpr int OFFER_KNOWN_SHOTS = 20;
constexpr int OFFER_UNUSED_SHOTS = 5;  // fewer: not in use
constexpr int OFFER_UNUSED_ONE_IN = 4;
inline void preferUsedWeapons(bool eligible[COUNT], bool ghost, const int shots[4], const int rolls[COUNT]) {
    if (shots[0] + shots[1] + shots[2] + shots[3] < OFFER_KNOWN_SHOTS) return;
    int left = 0;
    for (int i = 0; i < COUNT; i++) left += eligible[i];
    for (int i = 0; i < COUNT && left > 2; i++) {
        const int w = weaponOf(i, ghost);
        if (!eligible[i] || w < 0 || shots[w] >= OFFER_UNUSED_SHOTS || rolls[i] % OFFER_UNUSED_ONE_IN == 0) continue;
        eligible[i] = false;
        left--;
    }
}

}  // namespace OverclockRules
