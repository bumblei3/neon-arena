// test_modifier.cpp - Standalone tests for the Wave-Survival Modifier System
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <cassert>
#include <cstring>
#include "gameplay/modifier.h"
#include "gameplay/chaos.h"
#include "gameplay/mimic.h"

static int modTestsPassed = 0;
static int modTestsFailed = 0;

#define MOD_TEST(name, expr) do { \
    if (expr) { \
        printf("  Running %s... PASSED\n", name); \
        modTestsPassed++; \
    } else { \
        printf("  Running %s... FAILED\n", name); \
        modTestsFailed++; \
    } \
} while(0)

void testModifierNames() {
    printf("\n[Modifier Name Tests]\n");
    
    MOD_TEST("name_none", strcmp(ModifierName(MOD_NONE), "") == 0);
    MOD_TEST("name_glass", strcmp(ModifierName(MOD_GLASS), "GLASS DRONES") == 0);
    MOD_TEST("name_swarm", strcmp(ModifierName(MOD_SWARM), "SWARM") == 0);
    MOD_TEST("name_lowgrav", strcmp(ModifierName(MOD_LOWGRAV), "LOW GRAVITY") == 0);
    MOD_TEST("name_doublepts", strcmp(ModifierName(MOD_DOUBLEPTS), "DOUBLE POINTS") == 0);
    MOD_TEST("name_timewarp", strcmp(ModifierName(MOD_TIMEWARP), "TIME WARP") == 0);
    MOD_TEST("name_vampire", strcmp(ModifierName(MOD_VAMPIRE), "VAMPIRE") == 0);
    MOD_TEST("name_frenzy", strcmp(ModifierName(MOD_FRENZY), "FRENZY") == 0);
    MOD_TEST("name_overshield", strcmp(ModifierName(MOD_OVERSHIELD), "OVERSHIELD") == 0);
    MOD_TEST("name_mirror", strcmp(ModifierName(MOD_MIRROR), "MIRROR") == 0);
    MOD_TEST("name_regen", strcmp(ModifierName(MOD_REGEN), "REGEN") == 0);
    MOD_TEST("name_surge", strcmp(ModifierName(MOD_SURGE), "SURGE") == 0);
    MOD_TEST("name_frost", strcmp(ModifierName(MOD_FROST), "FROST") == 0);
    MOD_TEST("name_chaos", strcmp(ModifierName(MOD_CHAOS), "CHAOS") == 0);
    MOD_TEST("name_mimic", strcmp(ModifierName(MOD_MIMIC), "MIMIC") == 0);
    MOD_TEST("name_shield", strcmp(ModifierName(MOD_SHIELD), "SHIELD") == 0);
    // "REGEN" is German for rain.
    MOD_TEST("name_german", strcmp(ModifierName(MOD_REGEN, true), "REGENERATION") == 0 && strcmp(ModifierName(MOD_SHIELD, true), "SCHILD") == 0);
    bool german = true;
    for (int m = 1; m <= (int)MOD_SHIELD; m++) german = german && ModifierName((ModifierType)m, true)[0] != 0;
    MOD_TEST("all_have_a_german_name", german);
}

void testModifierActivation() {
    printf("\n[Modifier Activation Tests]\n");
    
    ModifierState state;
    memset(&state, 0, sizeof(state));
    
    state.slot1 = MOD_GLASS;
    MOD_TEST("active_slot1", IsModifierActive(state, MOD_GLASS));
    MOD_TEST("not_active_other", !IsModifierActive(state, MOD_SWARM));
    
    state.slot2 = MOD_SWARM;
    MOD_TEST("active_slot2", IsModifierActive(state, MOD_SWARM));
    MOD_TEST("active_both", IsModifierActive(state, MOD_GLASS) && IsModifierActive(state, MOD_SWARM));
}

void testModifierSelection() {
    printf("\n[Modifier Selection Tests]\n");
    
    ModifierState state;
    memset(&state, 0, sizeof(state));
    
    // Wave 1-4: no modifiers
    SelectModifiers(state, 1, 0);
    MOD_TEST("wave1_no_mod", state.slot1 == MOD_NONE);
    
    SelectModifiers(state, 4, 0);
    MOD_TEST("wave4_no_mod", state.slot1 == MOD_NONE);
    
    // Wave 5+: at least slot 1
    SelectModifiers(state, 5, 0);
    MOD_TEST("wave5_has_slot1", state.slot1 != MOD_NONE);
    MOD_TEST("wave5_no_slot2", state.slot2 == MOD_NONE);
    
    // Wave 8+: slot 2
    SelectModifiers(state, 8, 0);
    MOD_TEST("wave8_has_slot2", state.slot2 != MOD_NONE);
    MOD_TEST("wave8_different_slots", state.slot1 != state.slot2);
    
    // Wave 10: still works
    SelectModifiers(state, 10, 0);
    MOD_TEST("wave10_has_slot1", state.slot1 != MOD_NONE);
    
    // Test force hooks
    memset(&state, 0, sizeof(state));
    SelectModifiers(state, 5, 0, MOD_SWARM, MOD_VAMPIRE);
    MOD_TEST("force_mod1", state.slot1 == MOD_SWARM);
    MOD_TEST("force_mod2", state.slot2 == MOD_VAMPIRE);
    
    // Daily challenge plans (daily.h)
    {
        ModifierState p;
        ModifierPlan two; two.firstWave = two.twoFrom = 3;
        SelectModifiers(p, 2, 0, -1, -1, true, two);
        const bool none = p.slot1 == MOD_NONE;
        SelectModifiers(p, 3, 0, -1, -1, true, two);
        MOD_TEST("plan_two_from_wave_3", none && p.slot1 != MOD_NONE && p.slot2 != MOD_NONE && p.slot1 != p.slot2);
        ModifierPlan moon; moon.always = MOD_LOWGRAV;
        bool always = true, mixed = true;
        for (int w = 1; w <= 30; w++) {
            SelectModifiers(p, w, 7, -1, -1, true, moon);
            always = always && p.slot1 == MOD_LOWGRAV && p.slot2 != MOD_LOWGRAV;
            if (w < 5) mixed = mixed && p.slot2 == MOD_NONE;
            ModifierState q;
            SelectModifiers(q, w, 7);
            if (w >= 5 && q.slot1 != MOD_LOWGRAV) mixed = mixed && p.slot2 == q.slot1;
        }
        MOD_TEST("plan_always_in_every_wave", always && mixed);
    }
    // Test daily offset changes selection
    ModifierState state1, state2;
    memset(&state1, 0, sizeof(state1));
    memset(&state2, 0, sizeof(state2));
    SelectModifiers(state1, 5, 0);
    SelectModifiers(state2, 5, 1);
    // With different offsets, wave 5 should give different results (probabilistic but almost certain)
    // Actually they could be the same, but with different offsets the pool index differs
    // We'll just verify both have modifiers
    MOD_TEST("daily_offset_1_has_mod", state1.slot1 != MOD_NONE);
    MOD_TEST("daily_offset_2_has_mod", state2.slot1 != MOD_NONE);

    // Without an upgrade to copy the rotation never gives Mimic
    bool clean = true;
    for (int off = 0; off < 30; off++)
        for (int w = 5; w < 60; w++) {
            ModifierState st;
            memset(&st, 0, sizeof(st));
            SelectModifiers(st, w, off, -1, -1, false);
            for (ModifierType m : {st.slot1, st.slot2})
                if (m == MOD_MIMIC) clean = false;
            if (w >= 8 && st.slot1 == st.slot2) clean = false;
        }
    MOD_TEST("no_mimic_without_upgrades", clean);
    {
        // Both slots reach the whole pool (a step sharing a factor with the
        // pool size would keep a slot on a few modifiers, or on one).
        unsigned seen1 = 0, seen2 = 0;
        for (int w = 15; w < 15 + 15; w++) {  // one round of the rotation
            ModifierState st;
            SelectModifiers(st, w);
            seen1 |= 1u << st.slot1; seen2 |= 1u << st.slot2;
        }
        MOD_TEST("slot1_reaches_whole_pool", __builtin_popcount(seen1) == 15);
        MOD_TEST("slot2_reaches_most_of_pool", __builtin_popcount(seen2) >= 11);
        ModifierState st;
        SelectModifiers(st, 7);
        ApplyModifiers(st);
        MOD_TEST("mirror_first_in_wave_7", st.slot1 == MOD_MIRROR);
        MOD_TEST("mirror_third_of_bot_health", std::abs(mirrorDamage(st, 150.0f, false) - 50.0f) < 0.01f);
        MOD_TEST("mirror_boss_thirtieth", std::abs(mirrorDamage(st, 900.0f, true) - 30.0f) < 0.01f);
        SelectModifiers(st, 7, 0, MOD_SWARM, MOD_MIRROR);
        ApplyModifiers(st);
        MOD_TEST("hive_mirror_half", std::abs(mirrorDamage(st, 150.0f, false) - 75.0f) < 0.01f);
    }
    {
        ModifierState st;
        SelectModifiers(st, 6);
        MOD_TEST("lowgrav_first_in_wave_6", st.slot1 == MOD_LOWGRAV);
        ApplyModifiers(st);
        MOD_TEST("lowgrav_halves_gravity", ModifierGravityScale(st) == 0.5f);
        MOD_TEST("lowgrav_high_jump_clears_melee", aboveMelee(st, 2.5f, false));
        MOD_TEST("lowgrav_low_or_standing_does_not", !aboveMelee(st, 1.5f, false) && !aboveMelee(st, 2.5f, true));
        ModifierState none;
        MOD_TEST("normal_gravity_unchanged", ModifierGravityScale(none) == 1.0f && !aboveMelee(none, 5.0f, false));
        SelectModifiers(st, 5, 0, MOD_LOWGRAV, MOD_DOUBLEPTS);
        ApplyModifiers(st);
        MOD_TEST("aerial_assault_sets_total_gravity", ModifierGravityScale(st) == 0.35f);
        bool frostOnBoss = false;
        for (int w = 5; w <= 30; w += 5) {
            SelectModifiers(st, w);
            frostOnBoss = frostOnBoss || st.slot1 == MOD_FROST || st.slot2 == MOD_FROST;
        }
        MOD_TEST("frost_not_on_boss_waves_to_30", !frostOnBoss);
        bool surgeEarly = false;
        for (int w = 5; w < 13; w++) {
            SelectModifiers(st, w);
            surgeEarly = surgeEarly || IsModifierActive(st, MOD_SURGE);
        }
        MOD_TEST("surge_not_before_wave_13", !surgeEarly);
        // 15 pool entries and a boss every 5 waves: without the shift per
        // round the bosses would only ever see the same few modifiers.
        unsigned onBoss = 0;
        for (int w = 10; w <= 50; w += 5) {
            SelectModifiers(st, w);
            onBoss |= (1u << st.slot1) | (1u << st.slot2);
        }
        MOD_TEST("boss_waves_vary", __builtin_popcount(onBoss) >= 12);
        unsigned synergies = 0;
        for (int w = 8; w <= 35; w++) {
            SelectModifiers(st, w);
            if (st.synergyIndex >= 0) synergies |= 1u << st.synergyIndex;
        }
        MOD_TEST("all_synergies_by_wave_35", synergies == 0x3fu);
    }
    {
        ModifierState st;
        SelectModifiers(st, 9);
        ApplyModifiers(st);
        MOD_TEST("mimic_first_in_wave_9", st.slot1 == MOD_MIMIC && st.mimicActive);
        bool distinct = true;
        for (int w = 8; w < 80; w++)
            for (bool can : {true, false}) {
                ModifierState s2;
                SelectModifiers(s2, w, 0, -1, -1, can);
                if (s2.slot1 == s2.slot2 || s2.slot1 == MOD_NONE || s2.slot2 == MOD_NONE) distinct = false;
            }
        MOD_TEST("slots_always_differ", distinct);

        Mimic::Levels none;
        MOD_TEST("mimic_nothing_owned", !none.any() && Mimic::pick(none, false, 7) == Mimic::NONE);
        Mimic::Levels two;
        two.health = 3; two.speed = 2;
        bool owned = true, sawHealth = false, sawSpeed = false, glassOk = true;
        for (int roll = 0; roll < 20; roll++) {
            const int u = Mimic::pick(two, false, roll);
            owned = owned && (u == Mimic::HEALTH || u == Mimic::SPEED);
            sawHealth = sawHealth || u == Mimic::HEALTH;
            sawSpeed = sawSpeed || u == Mimic::SPEED;
            glassOk = glassOk && Mimic::pick(two, true, roll) == Mimic::SPEED;
        }
        MOD_TEST("mimic_copies_only_owned", owned && sawHealth && sawSpeed);
        MOD_TEST("mimic_no_health_with_glass", glassOk);
        MOD_TEST("mimic_weak_copy", Mimic::scale(Mimic::HEALTH, 1) == 1.0f && std::abs(Mimic::scale(Mimic::DAMAGE, 3) - 1.1f) < 1e-5f &&
                                    std::abs(Mimic::scale(Mimic::HEALTH, 5) - 1.2f) < 1e-5f &&
                                    std::abs(Mimic::scale(Mimic::SPEED, 5) - 1.1f) < 1e-5f);

        st.slot1 = MOD_MIMIC; st.slot2 = MOD_FROST; st.mimicUpgrade = Mimic::SPEED;
        MOD_TEST("announced_with_the_copy", ModifierLine(st) == "MIMIC: SPEED + FROST");
        SelectModifiers(st, 5);
        MOD_TEST("announced_single", ModifierLine(st) == "SHIELD" && st.mimicUpgrade == Mimic::NONE);
        SelectModifiers(st, 4);
        MOD_TEST("announced_none", ModifierLine(st).empty());
    }
    {
        ModifierState st;
        SelectModifiers(st, 8);
        ApplyModifiers(st);
        MOD_TEST("chaos_first_in_wave_8", st.slot1 == MOD_CHAOS && st.chaosActive);
        bool fair = true, mixed = true;
        for (int n = 0; n <= 15; n++)
            for (int rep = 0; rep < 20; rep++) {
                const std::vector<int> hand = Chaos::deal(n);
                int wild = 0, dull = 0;
                for (int t : hand) { wild += t == Chaos::WILD; dull += t == Chaos::DULL; }
                if ((int)hand.size() != n || wild > dull) fair = false;
                if (n >= 2 && (wild == 0 || dull == 0)) mixed = false;
            }
        MOD_TEST("chaos_never_more_wild_than_dull", fair);
        MOD_TEST("chaos_always_mixed", mixed);
        float hp = 0.0f, rate = 0.0f;
        for (int t : Chaos::deal(15)) { hp += Chaos::healthScale(t); rate += 1.0f / Chaos::cooldownScale(t); }
        MOD_TEST("chaos_keeps_total_health", std::abs(hp / 15.0f - 1.0f) < 0.01f);
        MOD_TEST("chaos_keeps_total_attack_rate", std::abs(rate / 15.0f - 1.0f) < 0.05f);
        MOD_TEST("chaos_normal_unchanged", Chaos::healthScale(0) == 1.0f && Chaos::speedScale(0) == 1.0f && Chaos::cooldownScale(0) == 1.0f);
    }
}

void testSynergies() {
    printf("\n[Synergy Tests]\n");
    
    ModifierState state;
    
    // AERIAL ASSAULT: LOWGRAV + DOUBLEPTS
    memset(&state, 0, sizeof(state));
    state.slot1 = MOD_LOWGRAV;
    state.slot2 = MOD_DOUBLEPTS;
    DetectSynergy(state);
    MOD_TEST("aerial_assault_detected", state.synergyIndex == 0);
    MOD_TEST("aerial_assault_not_anti", !IsAntiSynergy(state));
    MOD_TEST("aerial_assault_name", strcmp(GetSynergyName(state), "AERIAL ASSAULT") == 0);
    
    // BLOOD WELL: VAMPIRE + REGEN
    memset(&state, 0, sizeof(state));
    state.slot1 = MOD_VAMPIRE;
    state.slot2 = MOD_REGEN;
    DetectSynergy(state);
    MOD_TEST("blood_well_detected", state.synergyIndex == 1);
    MOD_TEST("blood_well_not_anti", !IsAntiSynergy(state));
    
    // OVERDRIVE: FRENZY + SURGE
    memset(&state, 0, sizeof(state));
    state.slot1 = MOD_FRENZY;
    state.slot2 = MOD_SURGE;
    DetectSynergy(state);
    MOD_TEST("overdrive_detected", state.synergyIndex == 2);
    
    // HIVE MIRROR: SWARM + MIRROR
    memset(&state, 0, sizeof(state));
    state.slot1 = MOD_SWARM;
    state.slot2 = MOD_MIRROR;
    DetectSynergy(state);
    MOD_TEST("hive_mirror_detected", state.synergyIndex == 3);
    
    // SHIELD BLEED (anti): OVERSHIELD + VAMPIRE
    memset(&state, 0, sizeof(state));
    state.slot1 = MOD_OVERSHIELD;
    state.slot2 = MOD_VAMPIRE;
    DetectSynergy(state);
    MOD_TEST("shield_bleed_detected", state.synergyIndex == 4);
    MOD_TEST("shield_bleed_is_anti", IsAntiSynergy(state));
    
    // DRIFT LOCK (anti): TIMEWARP + LOWGRAV
    memset(&state, 0, sizeof(state));
    state.slot1 = MOD_TIMEWARP;
    state.slot2 = MOD_LOWGRAV;
    DetectSynergy(state);
    MOD_TEST("drift_lock_detected", state.synergyIndex == 5);
    MOD_TEST("drift_lock_is_anti", IsAntiSynergy(state));
    
    // No synergy: GLASS + SWARM
    memset(&state, 0, sizeof(state));
    state.slot1 = MOD_GLASS;
    state.slot2 = MOD_SWARM;
    DetectSynergy(state);
    MOD_TEST("no_synergy", state.synergyIndex == -1);
    
    // Order doesn't matter: DOUBLEPTS + LOWGRAV (reversed AERIAL ASSAULT)
    memset(&state, 0, sizeof(state));
    state.slot1 = MOD_DOUBLEPTS;
    state.slot2 = MOD_LOWGRAV;
    DetectSynergy(state);
    MOD_TEST("reversed_aerial_assault", state.synergyIndex == 0);
}

void testModifierEffects() {
    printf("\n[Modifier Effect Tests]\n");
    
    ModifierState state;
    
    // LOWGRAV: gravityScale = 0.5
    memset(&state, 0, sizeof(state));
    state.slot1 = MOD_LOWGRAV;
    ApplyModifiers(state);
    MOD_TEST("lowgrav_gravity_scale", state.gravityScale == 0.5f);
    
    // TIMEWARP: speedScale = 1.625
    memset(&state, 0, sizeof(state));
    state.slot1 = MOD_TIMEWARP;
    ApplyModifiers(state);
    MOD_TEST("timewarp_speed_scale", state.speedScale == 1.625f);
    
    // FROST: speedScale = 0.6875
    memset(&state, 0, sizeof(state));
    state.slot1 = MOD_FROST;
    ApplyModifiers(state);
    MOD_TEST("frost_speed_scale", state.speedScale == 0.6875f);
    
    // FRENZY: damageMultiplier = 1.33
    memset(&state, 0, sizeof(state));
    state.slot1 = MOD_FRENZY;
    ApplyModifiers(state);
    MOD_TEST("frenzy_damage_mult", state.damageMultiplier == 1.33f);
    
    // OVERSHIELD: bonusArmor = 50
    memset(&state, 0, sizeof(state));
    state.slot1 = MOD_OVERSHIELD;
    ApplyModifiers(state);
    MOD_TEST("overshield_armor", state.bonusArmor == 50);
    
    // SHIELD: shieldActive = true
    memset(&state, 0, sizeof(state));
    state.slot1 = MOD_SHIELD;
    ApplyModifiers(state);
    MOD_TEST("shield_active", state.shieldActive);
    MOD_TEST("shield_duration", state.shieldDuration == 3.0f);
    
    // VAMPIRE: vampiricHeal = 4
    memset(&state, 0, sizeof(state));
    state.slot1 = MOD_VAMPIRE;
    ApplyModifiers(state);
    MOD_TEST("vampire_heal", state.vampiricHeal == 4);
    
    // MIRROR: mirrorDivisor = 3
    memset(&state, 0, sizeof(state));
    state.slot1 = MOD_MIRROR;
    ApplyModifiers(state);
    MOD_TEST("mirror_divisor", state.mirrorDivisor == 3);
    
    // DOUBLEPTS: pointsMultiplier = 2
    memset(&state, 0, sizeof(state));
    state.slot1 = MOD_DOUBLEPTS;
    ApplyModifiers(state);
    MOD_TEST("doublepts_mult", state.pointsMultiplier == 2);
    
    // SURGE: pointsMultiplier = 3
    memset(&state, 0, sizeof(state));
    state.slot1 = MOD_SURGE;
    ApplyModifiers(state);
    MOD_TEST("surge_mult", state.pointsMultiplier == 3);
    
    // SWARM: extraBots doubles
    memset(&state, 0, sizeof(state));
    state.slot1 = MOD_SWARM;
    int extra = ApplyModifiers(state);
    MOD_TEST("swarm_extra_bots", extra == 1);
    MOD_TEST("swarm_active", state.swarmActive);
    
    // REGEN: regenActive
    memset(&state, 0, sizeof(state));
    state.slot1 = MOD_REGEN;
    ApplyModifiers(state);
    MOD_TEST("regen_active", state.regenActive);
    
    // CHAOS: chaosActive
    memset(&state, 0, sizeof(state));
    state.slot1 = MOD_CHAOS;
    ApplyModifiers(state);
    MOD_TEST("chaos_active", state.chaosActive);
    
    // GLASS: glassActive
    memset(&state, 0, sizeof(state));
    state.slot1 = MOD_GLASS;
    ApplyModifiers(state);
    MOD_TEST("glass_active", state.glassActive);
    
    // MIMIC: mimicActive
    memset(&state, 0, sizeof(state));
    state.slot1 = MOD_MIMIC;
    ApplyModifiers(state);
    MOD_TEST("mimic_active", state.mimicActive);
}

void testSynergyEffects() {
    printf("\n[Synergy Effect Tests]\n");
    
    ModifierState state;
    
    // AERIAL ASSAULT: gravityScale = 0.35, pointsMultiplier = 3
    memset(&state, 0, sizeof(state));
    state.slot1 = MOD_LOWGRAV;
    state.slot2 = MOD_DOUBLEPTS;
    ApplyModifiers(state);
    MOD_TEST("aerial_gravity", state.synergyGravityScale == 0.35f);
    MOD_TEST("aerial_pts", state.synergyPointsMultiplier == 3);
    
    // BLOOD WELL: synergyVampiricHeal = 8
    memset(&state, 0, sizeof(state));
    state.slot1 = MOD_VAMPIRE;
    state.slot2 = MOD_REGEN;
    ApplyModifiers(state);
    MOD_TEST("bloodwell_heal", state.synergyVampiricHeal == 8);
    
    // OVERDRIVE: synergyDamageMultiplier = 2.0
    memset(&state, 0, sizeof(state));
    state.slot1 = MOD_FRENZY;
    state.slot2 = MOD_SURGE;
    ApplyModifiers(state);
    MOD_TEST("overdrive_damage", state.synergyDamageMultiplier == 2.0f);
    
    // HIVE MIRROR: synergyMirrorDivisor = 2
    memset(&state, 0, sizeof(state));
    state.slot1 = MOD_SWARM;
    state.slot2 = MOD_MIRROR;
    ApplyModifiers(state);
    MOD_TEST("hivemirror_divisor", state.synergyMirrorDivisor == 2);
    
    // SHIELD BLEED: synergyBonusArmor = 25, synergyVampiricHeal = 2
    memset(&state, 0, sizeof(state));
    state.slot1 = MOD_OVERSHIELD;
    state.slot2 = MOD_VAMPIRE;
    ApplyModifiers(state);
    MOD_TEST("shieldbleed_armor", state.synergyBonusArmor == 25);
    MOD_TEST("shieldbleed_heal", state.synergyVampiricHeal == 2);
    
    // DRIFT LOCK: synergyGravityScale = 0.75, synergySpeedScale = 1.25
    memset(&state, 0, sizeof(state));
    state.slot1 = MOD_TIMEWARP;
    state.slot2 = MOD_LOWGRAV;
    ApplyModifiers(state);
    MOD_TEST("driftlock_gravity", state.synergyGravityScale == 0.75f);
    MOD_TEST("driftlock_speed", state.synergySpeedScale == 1.25f);
}

void testModifierUpdate() {
    printf("\n[Modifier Update Tests]\n");
    
    ModifierState state;
    
    // Shield timer counts down
    memset(&state, 0, sizeof(state));
    state.shieldActive = true;
    state.shieldDuration = 3.0f;
    UpdateModifiers(state, 1.0f);
    MOD_TEST("shield_1s", state.shieldDuration == 2.0f);
    UpdateModifiers(state, 1.0f);
    MOD_TEST("shield_2s", state.shieldDuration == 1.0f);
    UpdateModifiers(state, 1.5f);
    MOD_TEST("shield_expired", !state.shieldActive);
    MOD_TEST("shield_duration_zero", state.shieldDuration == 0.0f);
}

void testModifiersSeen() {
    printf("\n[Modifiers Seen Tests]\n");
    
    ModifierState state;
    memset(&state, 0, sizeof(state));
    
    state.slot1 = MOD_GLASS;
    state.slot2 = MOD_VAMPIRE;
    state.modifiersSeen |= (1u << state.slot1);
    state.modifiersSeen |= (1u << state.slot2);
    
    unsigned int expected = (1u << MOD_GLASS) | (1u << MOD_VAMPIRE);
    MOD_TEST("seen_bitmask", state.modifiersSeen == expected);
}

void testScaleHelpers() {
    printf("\n[Consumed Scale Helper Tests]\n");

    // Regression: the old memset ctor zeroed all scales and set
    // synergyIndex to 0 instead of -1.
    ModifierState def;
    MOD_TEST("default_synergy_none", def.synergyIndex == -1);
    MOD_TEST("default_gravity_neutral", def.gravityScale == 1.0f);
    MOD_TEST("default_speed_scale_neutral", ModifierSpeedScale(def) == 1.0f);
    MOD_TEST("default_damage_scale_neutral", ModifierDamageScale(def) == 1.0f);
    MOD_TEST("default_points_scale_neutral", ModifierPointsScale(def) == 1);

    ModifierState s;
    s.slot1 = MOD_TIMEWARP;
    ApplyModifiers(s);
    MOD_TEST("timewarp_speed_scale_consumed", ModifierSpeedScale(s) > 1.6f);

    ModifierState f;
    f.slot1 = MOD_FRENZY;
    ApplyModifiers(f);
    MOD_TEST("frenzy_damage_scale_consumed", ModifierDamageScale(f) > 1.3f);

    ModifierState d;
    d.slot1 = MOD_DOUBLEPTS;
    ApplyModifiers(d);
    MOD_TEST("doublepts_points_scale_consumed", ModifierPointsScale(d) == 2);

    ModifierState z;
    z.speedScale = 0.0f;
    MOD_TEST("zero_speed_guard_neutral", ModifierSpeedScale(z) == 1.0f);
}

int main() {
    printf("=== Modifier System Tests ===\n");
    
    testModifierNames();
    testModifierActivation();
    testModifierSelection();
    testSynergies();
    testModifierEffects();
    testSynergyEffects();
    testModifierUpdate();
    testModifiersSeen();
    testScaleHelpers();
    
    printf("\n=== Results ===\n");
    printf("Passed: %d\n", modTestsPassed);
    printf("Failed: %d\n", modTestsFailed);
    printf("Total:  %d\n", modTestsPassed + modTestsFailed);
    
    return modTestsFailed > 0 ? 1 : 0;
}
