// modifier.cpp - Wave-Survival Modifier System implementation
#include "gameplay/modifier.h"
#include "gameplay/mimic.h"
#include <cstdio>
#include <cstring>
#include <cmath>
#include <numeric>

// --- Synergy Table (6 pairs, matching OA-Mod nwSynergies[]) ---
static const SynergyPair synergyTable[] = {
    { MOD_LOWGRAV,   MOD_DOUBLEPTS, "AERIAL ASSAULT", false, "LUFTANGRIFF" },
    { MOD_VAMPIRE,   MOD_REGEN,     "BLOOD WELL",     false, "BLUTQUELLE" },
    { MOD_FRENZY,    MOD_SURGE,     "OVERDRIVE",      false, "HOCHTOUREN" },
    { MOD_SWARM,     MOD_MIRROR,    "HIVE MIRROR",    false, "SPIEGELSCHWARM" },
    { MOD_OVERSHIELD, MOD_VAMPIRE,  "SHIELD BLEED",   true,   "SCHILDLECK" },
    { MOD_TIMEWARP,   MOD_LOWGRAV,  "DRIFT LOCK",     true,   "DRIFTSPERRE" },
};
#define SYNERGY_COUNT (int)(sizeof(synergyTable) / sizeof(synergyTable[0]))

const char* ModifierName(ModifierType mod, bool german) {
    switch (mod) {
        case MOD_GLASS:      return german ? "GLASDROHNEN" : "GLASS DRONES";
        case MOD_SWARM:      return german ? "SCHWARM" : "SWARM";
        case MOD_LOWGRAV:    return german ? "WENIG SCHWERKRAFT" : "LOW GRAVITY";
        case MOD_DOUBLEPTS:  return german ? "DOPPELTE PUNKTE" : "DOUBLE POINTS";
        case MOD_TIMEWARP:   return german ? "ZEITRAFFER" : "TIME WARP";
        case MOD_VAMPIRE:    return german ? "VAMPIR" : "VAMPIRE";
        case MOD_FRENZY:     return german ? "RASEREI" : "FRENZY";
        case MOD_OVERSHIELD: return german ? "UEBERSCHILD" : "OVERSHIELD";
        case MOD_MIRROR:     return german ? "SPIEGEL" : "MIRROR";
        case MOD_REGEN:      return german ? "REGENERATION" : "REGEN";
        case MOD_SURGE:      return german ? "ANSTURM" : "SURGE";
        case MOD_FROST:      return "FROST";
        case MOD_CHAOS:      return "CHAOS";
        case MOD_MIMIC:      return german ? "NACHAHMER" : "MIMIC";
        case MOD_SHIELD:     return german ? "SCHILD" : "SHIELD";
        default:             return "";
    }
}

std::string ModifierLine(const ModifierState& state, bool german) {
    std::string line;
    for (ModifierType m : {state.slot1, state.slot2}) {
        if (m == MOD_NONE) continue;
        if (!line.empty()) line += " + ";
        line += ModifierName(m, german);
        if (m == MOD_MIMIC && state.mimicUpgrade != Mimic::NONE)
            line += std::string(": ") + Mimic::name(state.mimicUpgrade, german);
    }
    return line;
}

bool IsModifierActive(const ModifierState& state, ModifierType mod) {
    return (state.slot1 == mod || state.slot2 == mod);
}

void SelectModifiers(ModifierState& state, int wave, int dailyOffset,
                     int forceMod1, int forceMod2, bool canMimic, const ModifierPlan& plan) {
    // Reset state
    state.slot1 = MOD_NONE;
    state.slot2 = MOD_NONE;
    state.synergyIndex = -1;
    state.shieldActive = false;
    state.regenActive = false;
    state.chaosActive = false;
    state.surgeActive = false;
    state.frostActive = false;
    state.mimicActive = false;
    state.mimicUpgrade = Mimic::NONE;
    state.glassActive = false;
    state.swarmActive = false;

    // Modifiers start from wave 5 through max-1 (including boss waves)
    if (wave < plan.firstWave && plan.always == MOD_NONE) return;

    // Test hooks: force specific modifiers
    if (forceMod1 >= 0 && forceMod1 < MOD_POOL_SIZE) {
        state.slot1 = (ModifierType)forceMod1;
        if (forceMod2 >= 0 && forceMod2 < MOD_POOL_SIZE) {
            state.slot2 = (ModifierType)forceMod2;
        }
    } else {
        // Rotation (with a daily offset). Pool order and steps together set
        // which wave gets what: Shield 5, Low Gravity 6, Mirror 7, Chaos 8,
        // Mimic 9; Frost (slower player) stays off the boss waves up to 30,
        // Surge (x3 points) away until wave 20, and all six synergies come
        // up by wave 35.
        static constexpr ModifierType pool[] = {
            MOD_TIMEWARP, MOD_DOUBLEPTS, MOD_MIRROR, MOD_FROST, MOD_FRENZY, MOD_VAMPIRE, MOD_LOWGRAV, MOD_SWARM,
            MOD_REGEN, MOD_MIMIC, MOD_SHIELD, MOD_SURGE, MOD_OVERSHIELD, MOD_CHAOS, MOD_GLASS,
        };
        constexpr int poolSize = (int)(sizeof(pool) / sizeof(pool[0]));
        constexpr int STEP1 = 11, STEP2 = 13, OFFSET2 = 13;
        // A step sharing a factor with the pool size would skip modifiers;
        // a common factor in the difference only limits the pairs.
        static_assert(std::gcd(STEP1, poolSize) == 1 && std::gcd(STEP2, poolSize) == 1,
                      "pool steps must be coprime with the pool size");
        // One further per round: 15 entries and a boss every 5 waves would
        // otherwise give the bosses the same three modifiers forever.
        const int round = wave / poolSize;
        auto at = [&](int i) { return ((dailyOffset + round + i) % poolSize + poolSize) % poolSize; };
        // Next entry that can be played and is not the other slot's.
        auto settle = [&](int i, int taken) {
            while (i == taken || (pool[i] == MOD_MIMIC && !canMimic)) i = (i + 1) % poolSize;
            return i;
        };
        const int idx = settle(at(wave * STEP1), -1);
        if (wave >= plan.firstWave) state.slot1 = pool[idx];

        // Second modifier from wave 8 onward (different from slot 1)
        if (wave >= plan.twoFrom) state.slot2 = pool[settle(at(wave * STEP2 + OFFSET2), idx)];
    }

    // One that runs in every wave takes the first slot, the rotation's
    // first one moves to the second.
    if (plan.always != MOD_NONE && state.slot1 != plan.always) {
        if (state.slot1 != MOD_NONE) state.slot2 = state.slot1;
        state.slot1 = plan.always;
    }

    // Track modifiers seen this run
    if (state.slot1 != MOD_NONE) state.modifiersSeen |= (1u << state.slot1);
    if (state.slot2 != MOD_NONE) state.modifiersSeen |= (1u << state.slot2);

    // Detect synergy pair
    DetectSynergy(state);

    // Log
    if (state.slot1 != MOD_NONE) {
        printf("[Modifier] Wave %d: %s", wave, ModifierName(state.slot1));
        if (state.slot2 != MOD_NONE) {
            printf(" + %s", ModifierName(state.slot2));
        }
        if (state.synergyIndex >= 0) {
            printf(" -> SYNERGY: %s%s",
                   IsAntiSynergy(state) ? "ANTI-" : "",
                   GetSynergyName(state));
        }
        printf("\n");
    }
}

void DetectSynergy(ModifierState& state) {
    state.synergyIndex = -1;
    if (state.slot2 == MOD_NONE) return;

    for (int i = 0; i < SYNERGY_COUNT; i++) {
        ModifierType a = synergyTable[i].a;
        ModifierType b = synergyTable[i].b;
        if ((state.slot1 == a && state.slot2 == b) ||
            (state.slot1 == b && state.slot2 == a)) {
            state.synergyIndex = i;
            printf("[Modifier] Synergy detected: %s%s\n",
                   synergyTable[i].anti ? "ANTI-" : "",
                   synergyTable[i].name);
            return;
        }
    }
}

int ApplyModifiers(ModifierState& state) {
    // Reset effect values to defaults
    state.gravityScale = 1.0f;
    state.speedScale = 1.0f;
    state.damageMultiplier = 1.0f;
    state.bonusArmor = 0;
    state.vampiricHeal = 0;
    state.mirrorDivisor = 3;
    state.pointsMultiplier = 1;
    state.shieldActive = false;
    state.shieldDuration = 0.0f;
    state.regenActive = false;
    state.chaosActive = false;
    state.surgeActive = false;
    state.frostActive = false;
    state.mimicActive = false;
    state.mimicUpgrade = Mimic::NONE;
    state.glassActive = false;
    state.swarmActive = false;

    // Reset synergy effects
    state.synergyGravityScale = 1.0f;
    state.synergySpeedScale = 1.0f;
    state.synergyDamageMultiplier = 1.0f;
    state.synergyVampiricHeal = 0;
    state.synergyMirrorDivisor = 3;
    state.synergyPointsMultiplier = 1;
    state.synergyBonusArmor = 0;

    // Detect synergy pair from active modifiers
    DetectSynergy(state);

    int extraBots = 0;

    // --- Apply individual modifiers ---
    if (IsModifierActive(state, MOD_LOWGRAV)) {
        state.gravityScale = 0.5f;
    }
    if (IsModifierActive(state, MOD_TIMEWARP)) {
        state.speedScale = 1.625f; // 520/320
    }
    if (IsModifierActive(state, MOD_FROST)) {
        state.speedScale = 0.6875f; // 220/320
        state.frostActive = true;
    }
    if (IsModifierActive(state, MOD_FRENZY)) {
        state.damageMultiplier = 1.33f; // quadfactor 4/3
    }
    if (IsModifierActive(state, MOD_OVERSHIELD)) {
        state.bonusArmor = 50;
    }
    if (IsModifierActive(state, MOD_SHIELD)) {
        state.shieldActive = true;
        state.shieldDuration = 3.0f;
    }
    if (IsModifierActive(state, MOD_VAMPIRE)) {
        state.vampiricHeal = 4;
    }
    if (IsModifierActive(state, MOD_MIRROR)) {
        state.mirrorDivisor = 3;
    }
    if (IsModifierActive(state, MOD_DOUBLEPTS)) {
        state.pointsMultiplier = 2;
    }
    if (IsModifierActive(state, MOD_SURGE)) {
        state.surgeActive = true;
        state.pointsMultiplier *= 3;
    }
    if (IsModifierActive(state, MOD_REGEN)) {
        state.regenActive = true;
    }
    if (IsModifierActive(state, MOD_CHAOS)) {
        state.chaosActive = true;
    }
    if (IsModifierActive(state, MOD_GLASS)) {
        state.glassActive = true;
    }
    if (IsModifierActive(state, MOD_SWARM)) {
        state.swarmActive = true;
        extraBots = 1; // doubles the count (caller multiplies by 2)
    }
    if (IsModifierActive(state, MOD_MIMIC)) {
        state.mimicActive = true;
    }

    // --- Apply synergy effects ---
    if (state.synergyIndex >= 0) {
        switch (state.synergyIndex) {
            case 0: // AERIAL ASSAULT: lower grav, x3 points
                state.synergyGravityScale = 0.35f; // 280/800
                state.synergyPointsMultiplier = 3;
                break;
            case 1: // BLOOD WELL: double lifesteal
                state.synergyVampiricHeal = 8;
                break;
            case 2: // OVERDRIVE: harder hits
                state.synergyDamageMultiplier = 2.0f; // quadfactor 6/3
                break;
            case 3: // HIVE MIRROR: stronger reflect
                state.synergyMirrorDivisor = 2;
                break;
            case 4: // SHIELD BLEED (anti): weaker defense + heal
                state.synergyBonusArmor = 25;
                state.synergyVampiricHeal = 2;
                break;
            case 5: // DRIFT LOCK (anti): clamped movement
                state.synergyGravityScale = 0.75f; // 600/800
                state.synergySpeedScale = 1.25f; // 400/320
                break;
        }
    }

    return extraBots;
}

void UpdateModifiers(ModifierState& state, float dt) {
    if (state.shieldActive) {
        state.shieldDuration -= dt;
        if (state.shieldDuration <= 0.0f) {
            state.shieldActive = false;
            state.shieldDuration = 0.0f;
        }
    }
}

const char* GetSynergyName(const ModifierState& state, bool german) {
    if (state.synergyIndex < 0 || state.synergyIndex >= SYNERGY_COUNT) return "";
    return german ? synergyTable[state.synergyIndex].nameDe : synergyTable[state.synergyIndex].name;
}

bool IsAntiSynergy(const ModifierState& state) {
    if (state.synergyIndex < 0 || state.synergyIndex >= SYNERGY_COUNT) return false;
    return synergyTable[state.synergyIndex].anti;
}
