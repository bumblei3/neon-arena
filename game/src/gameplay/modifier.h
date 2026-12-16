// modifier.h - Wave-Survival Modifier System (15 modifiers + 6 synergy pairs)
// Ported from OA-Mod g_neonwave.c (NW_MOD_*)
#pragma once

#include <cstring>
#include <string>

// --- Modifier Types (15 total) ---
enum ModifierType {
    MOD_NONE = 0,
    MOD_GLASS,       // 1: drones die to one hit, +2 skill aggression
    MOD_SWARM,       // 2: double drone count, skill capped lower
    MOD_LOWGRAV,     // 3: player gravity halved, jumps clear melee
    MOD_DOUBLEPTS,   // 4: wave clear grants x2 upgrade points
    MOD_TIMEWARP,    // 5: player speed scaled up
    MOD_VAMPIRE,     // 6: each kill heals player (lifesteal)
    MOD_FRENZY,      // 7: damage multiplier boosted
    MOD_OVERSHIELD,  // 8: bonus armor at wave start
    MOD_MIRROR,      // 9: a bot that hits the player loses a third of its health
    MOD_REGEN,       // 10: player regenerates HP at wave start
    MOD_SURGE,       // 11: tougher drones, x3 upgrade points
    MOD_FROST,       // 12: slowed player, frosty drones
    MOD_CHAOS,       // 13: every drone dull, normal or wild (chaos.h)
    MOD_MIMIC,       // 14: drones copy one of the player's upgrades (mimic.h)
    MOD_SHIELD,      // 15: temporary invulnerability at wave start
    MOD_POOL_SIZE    // 16: count
};

// --- Synergy Pair ---
struct SynergyPair {
    ModifierType a;
    ModifierType b;
    const char* name;
    bool anti; // true = anti-synergy (penalty), false = synergy (bonus)
    const char* nameDe;
};

// --- Modifier State (per-wave) ---
struct ModifierState {
    ModifierType slot1 = MOD_NONE;
    ModifierType slot2 = MOD_NONE;       // second modifier slot (wave >= 8)
    int synergyIndex = -1;               // index into synergy table, -1 = none
    unsigned int modifiersSeen = 0;      // bitmask of modifiers encountered this run

    // Active effect values (computed when modifiers applied)
    float gravityScale = 1.0f;
    float speedScale = 1.0f;
    float damageMultiplier = 1.0f;
    int bonusArmor = 0;
    int vampiricHeal = 0;
    int mirrorDivisor = 3;               // a bot that hits loses full health / mirrorDivisor
    int pointsMultiplier = 1;
    bool shieldActive = false;
    float shieldDuration = 0.0f;
    bool regenActive = false;
    bool chaosActive = false;
    bool surgeActive = false;
    bool frostActive = false;
    bool mimicActive = false;
    int mimicUpgrade = 0;                // Mimic::Upgrade the drones copy (picked at spawn)
    bool glassActive = false;
    bool swarmActive = false;

    // Synergy effects
    float synergyGravityScale = 1.0f;
    float synergySpeedScale = 1.0f;
    float synergyDamageMultiplier = 1.0f;
    int synergyVampiricHeal = 0;
    int synergyMirrorDivisor = 3;
    int synergyPointsMultiplier = 1;
    int synergyBonusArmor = 0;

    // No memset constructor: member initializers above are the defaults.
    // (The old memset(this,0) ctor silently zeroed every scale to 0.0f
    // and synergyIndex to 0 — "first synergy" — instead of -1.)
};

// --- Consumed-effect scales (gameplay wiring) ---
// Guards keep a default/unapplied state at exactly 1x, so waves without
// active modifiers play unchanged.
inline float ModifierSpeedScale(const ModifierState& s) {
    float v = s.speedScale * s.synergySpeedScale;
    return v > 0.0f ? v : 1.0f;
}
inline float ModifierDamageScale(const ModifierState& s) {
    float v = s.damageMultiplier * s.synergyDamageMultiplier;
    return v > 0.0f ? v : 1.0f;
}
inline int ModifierPointsScale(const ModifierState& s) {
    int a = s.pointsMultiplier > 0 ? s.pointsMultiplier : 1;
    int b = s.synergyPointsMultiplier > 0 ? s.synergyPointsMultiplier : 1;
    return a * b;
}

// Player gravity (Low Gravity: 0.5). A synergy names the total scale
// (AERIAL ASSAULT 0.35, DRIFT LOCK 0.75), it does not add to the modifier.
// Bots keep normal gravity: their jumps are planned with it.
inline float ModifierGravityScale(const ModifierState& s) {
    const float v = s.synergyGravityScale != 1.0f ? s.synergyGravityScale : s.gravityScale;
    return v > 0.0f ? v : 1.0f;
}
// In low gravity a player this far above a bot's ground is out of reach
// of its melee (a normal jump, 1.4 units, never gets there).
constexpr float LOWGRAV_MELEE_CLEARANCE = 2.0f;
inline bool aboveMelee(const ModifierState& s, float feetAboveBot, bool grounded) {
    return ModifierGravityScale(s) < 1.0f && !grounded && feetAboveBot > LOWGRAV_MELEE_CLEARANCE;
}

// Mirror: what a bot loses when its hit gets through. A share of its full
// health, not of the 10-15 damage it did: that would be 3-5 points of well
// over a hundred, which nobody would notice. A boss loses a tenth of that share.
// HIVE MIRROR (with Swarm) lowers the divisor to 2.
constexpr float MIRROR_BOSS_SCALE = 0.1f;
inline float mirrorDamage(const ModifierState& s, float botFullHealth, bool boss) {
    const int d = s.synergyMirrorDivisor < s.mirrorDivisor ? s.synergyMirrorDivisor : s.mirrorDivisor;
    return botFullHealth / (float)(d > 0 ? d : 1) * (boss ? MIRROR_BOSS_SCALE : 1.0f);
}

// --- Functions ---

// Get display name for a modifier
const char* ModifierName(ModifierType mod, bool german = false);

// The wave's modifiers as announced: "MIMIC: SPEED + FROST" (empty if none)
std::string ModifierLine(const ModifierState& state, bool german = false);

// Check if a modifier is active in current state
bool IsModifierActive(const ModifierState& state, ModifierType mod);

// Select modifiers for a given wave (slot1 always, slot2 from wave 8+)
// dailyOffset: rotation offset for daily challenges
// forceMod1/forceMod2: test hooks (-1 = random)
// canMimic: the player owns an upgrade to copy; without one the rotation
// gives the next modifier instead of Mimic
struct ModifierPlan {  // the daily challenge's rules change it (daily.h)
    int firstWave = 5;       // first wave with a modifier
    int twoFrom = 8;         // first wave with two
    ModifierType always = MOD_NONE;  // in every wave, next to the rotation's
};
void SelectModifiers(ModifierState& state, int wave, int dailyOffset = 0,
                     int forceMod1 = -1, int forceMod2 = -1, bool canMimic = true,
                     const ModifierPlan& plan = ModifierPlan());

// Detect synergy pair from active modifiers
void DetectSynergy(ModifierState& state);

// Apply modifier effects to game state (called at wave start)
// Returns the number of extra bots to spawn (SWARM doubles)
int ApplyModifiers(ModifierState& state);

// Update per-frame modifier effects (shield timer, etc.)
void UpdateModifiers(ModifierState& state, float dt);

// Get synergy display name (empty string if none)
const char* GetSynergyName(const ModifierState& state, bool german = false);

// Check if current synergy is anti-synergy
bool IsAntiSynergy(const ModifierState& state);
