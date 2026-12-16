// WaveConfig tests - standalone tests for wave generation
#include <cmath>
#include <cstdio>
#include <cassert>
#include <cstring>
#include "gameplay/wave_config.h"

static int waveTestsPassed = 0;
static int waveTestsFailed = 0;

#define WAVE_TEST(name, expr) do { \
    if (expr) { \
        printf("  Running %s... PASSED\n", name); \
        waveTestsPassed++; \
    } else { \
        printf("  Running %s... FAILED\n", name); \
        waveTestsFailed++; \
    } \
} while(0)

void testWaveConfig() {
    printf("\n[Wave Config Tests]\n");
    
    // Test wave 1
    {
        WaveConfig cfg = generateWaveConfig(1);
        WAVE_TEST("wave_1_no_boss", !cfg.isBossWave);
        WAVE_TEST("wave_1_base_count", cfg.baseBotCount == 2);
        WAVE_TEST("wave_1_no_modifiers", cfg.modifiers == EnemyModifier::NONE);
        WAVE_TEST("wave_1_health_mult", cfg.healthMultiplier == botHealthMultiplier(1));
    }
    
    // Test wave 2
    {
        WaveConfig cfg = generateWaveConfig(2);
        WAVE_TEST("wave_2_no_boss", !cfg.isBossWave);
        WAVE_TEST("wave_2_base_count", cfg.baseBotCount == 3);
        WAVE_TEST("wave_2_no_modifiers", cfg.modifiers == EnemyModifier::NONE);
    }
    
    // Test wave 3
    {
        WaveConfig cfg = generateWaveConfig(3);
        WAVE_TEST("wave_3_speed_boost", (cfg.modifiers & EnemyModifier::SPEED_BOOST) != 0);
        WAVE_TEST("wave_3_no_shield", (cfg.modifiers & EnemyModifier::SHIELD) == 0);
    }
    
    // Test wave 5
    {
        WaveConfig cfg = generateWaveConfig(5);
        WAVE_TEST("wave_5_is_boss", cfg.isBossWave);
        WAVE_TEST("wave_5_one_boss", cfg.bossCount == 1);
        WAVE_TEST("wave_5_minions", cfg.minionCount == 2);
        WAVE_TEST("wave_5_no_modifiers", cfg.modifiers == EnemyModifier::NONE);
        WAVE_TEST("wave_5_health_mult", cfg.healthMultiplier == botHealthMultiplier(5));
    }
    
    // Test wave 6
    {
        WaveConfig cfg = generateWaveConfig(6);
        WAVE_TEST("wave_6_speed_shield", (cfg.modifiers & EnemyModifier::SPEED_BOOST) != 0);
        WAVE_TEST("wave_6_speed_shield_2", (cfg.modifiers & EnemyModifier::SHIELD) != 0);
        WAVE_TEST("wave_6_no_regen", (cfg.modifiers & EnemyModifier::REGENERATION) == 0);
    }
    
    // Test wave 10
    {
        WaveConfig cfg = generateWaveConfig(10);
        WAVE_TEST("wave_10_is_boss", cfg.isBossWave);
        WAVE_TEST("wave_10_shield", (cfg.modifiers & EnemyModifier::SHIELD) != 0);
        WAVE_TEST("wave_10_regen", (cfg.modifiers & EnemyModifier::REGENERATION) != 0);
        WAVE_TEST("wave_10_no_speed", (cfg.modifiers & EnemyModifier::SPEED_BOOST) == 0);
    }
    
    // Test wave 12
    {
        WaveConfig cfg = generateWaveConfig(12);
        WAVE_TEST("wave_12_speed", (cfg.modifiers & EnemyModifier::SPEED_BOOST) != 0);
        WAVE_TEST("wave_12_shield", (cfg.modifiers & EnemyModifier::SHIELD) != 0);
        WAVE_TEST("wave_12_regen", (cfg.modifiers & EnemyModifier::REGENERATION) != 0);
        // SPLITTER moved out of wave 12 (it was the 12-13 wall); it now
        // only appears in the fusion waves.
        WAVE_TEST("wave_12_no_splitter", (cfg.modifiers & EnemyModifier::SPLITTER) == 0);
    }

    // Wave 16 starts ETERNAL_WINTER (FROST + TIMELAPSE); wave 21
    // BULLET_HELL (FRENZY + TIMELAPSE). Both are fusion-only sets.
    {
        WaveConfig cfg = generateWaveConfig(16);
        WAVE_TEST("wave_16_eternal_winter_frost",
                 (cfg.modifiers & EnemyModifier::FROST) != 0);
        WAVE_TEST("wave_16_eternal_winter_timelapse",
                 (cfg.modifiers & EnemyModifier::TIMELAPSE) != 0);
        WAVE_TEST("wave_16_no_splitter",
                 (cfg.modifiers & EnemyModifier::SPLITTER) == 0);
    }
    {
        WaveConfig cfg = generateWaveConfig(21);
        WAVE_TEST("wave_21_bullet_hell_frenzy",
                 (cfg.modifiers & EnemyModifier::FRENZY) != 0);
        WAVE_TEST("wave_21_bullet_hell_timelapse",
                 (cfg.modifiers & EnemyModifier::TIMELAPSE) != 0);
        WAVE_TEST("wave_21_no_frost",
                 (cfg.modifiers & EnemyModifier::FROST) == 0);
    }
    
    // Test wave 20
    {
        WaveConfig cfg = generateWaveConfig(20);
        WAVE_TEST("wave_20_is_boss", cfg.isBossWave);
        WAVE_TEST("wave_20_speed", (cfg.modifiers & EnemyModifier::SPEED_BOOST) != 0);
        WAVE_TEST("wave_20_shield", (cfg.modifiers & EnemyModifier::SHIELD) != 0);
        WAVE_TEST("wave_20_regen", (cfg.modifiers & EnemyModifier::REGENERATION) != 0);
    }
    
    // Test wave 25
    {
        WaveConfig cfg = generateWaveConfig(25);
        WAVE_TEST("wave_25_is_boss", cfg.isBossWave);
        WAVE_TEST("wave_25_minions", cfg.minionCount == 6);
        WAVE_TEST("wave_25_health_mult", cfg.healthMultiplier == botHealthMultiplier(25));
    }
    
    // Wave break: the shop with points left holds it, then the delay runs.
    {
        WAVE_TEST("break_runs_without_shop", advanceWaveBreak(1.0f, 0.5f, false, 3) == 1.5f);
        WAVE_TEST("break_held_by_shop_with_points", advanceWaveBreak(2.9f, 0.5f, true, 1) == 0.0f);
        WAVE_TEST("break_runs_when_points_spent", advanceWaveBreak(0.0f, 0.5f, true, 0) == 0.5f);
        float t = 0.0f;
        for (int i = 0; i < 600; i++) t = advanceWaveBreak(t, 0.016f, true, 2);  // ~10 s in the shop
        WAVE_TEST("shop_never_times_out_with_points", t < 3.0f);
    }

    printf("\n[Wave Config Results] Passed: %d, Failed: %d\n", waveTestsPassed, waveTestsFailed);
}

void testWaveFusions() {
    printf("\n[Wave Fusion Tests]\n");
    
    {
        bool same = true, twice = false;
        int seen = 0;
        for (int w = 1; w <= 60; w++) {
            const WaveFusion f = detectFusion(generateWaveConfig(w).modifiers);
            if (f != fusionForWave(w)) same = false;
            if (w > 1 && f != WaveFusion::NONE && f == fusionForWave(w - 1)) twice = true;
            if (w <= 24) seen |= 1 << (int)f;
        }
        WAVE_TEST("flags_form_the_planned_fusion", same);
        WAVE_TEST("never_twice_in_a_row", !twice);
        WAVE_TEST("all_ten_by_wave_24", (seen & 0x7fe) == 0x7fe);
        WAVE_TEST("wave14_none", fusionForWave(14) == WaveFusion::NONE && fusionForWave(8) == WaveFusion::NONE);
        WAVE_TEST("wave16_and_21_as_before", fusionForWave(16) == WaveFusion::ETERNAL_WINTER && fusionForWave(21) == WaveFusion::BULLET_HELL);
        WAVE_TEST("turns_go_on_after_a_boss", fusionForWave(26) == WaveFusion::ETERNAL_WINTER);
        // 15 splitter bots would be 75.
        WAVE_TEST("splitter_waves_start_small", generateWaveConfig(19).baseBotCount == kSplitterWaveBots &&
                                                generateWaveConfig(23).baseBotCount == kSplitterWaveBots &&
                                                generateWaveConfig(24).baseBotCount == kMaxBotsPerWave);
        WAVE_TEST("overcharge_heals_double", FusionBotRegenShare(WaveFusion::OVERCHARGE) == 2.0f * FusionBotRegenShare(WaveFusion::UNSTOPPABLE) &&
                                             FusionBotRegenShare(WaveFusion::NONE) == 0.0f);
        WAVE_TEST("timeshift_speeds_up", FusionTimeSpeedScale(WaveFusion::TIMESHIFT, 0.0f) == 1.0f && FusionTimeSpeedScale(WaveFusion::TIMESHIFT, 10.0f) > 1.29f &&
                                         FusionTimeSpeedScale(WaveFusion::TIMESHIFT, 99.0f) == 1.5f && FusionTimeSpeedScale(WaveFusion::NONE, 99.0f) == 1.0f);
    }

    // Test fusion effects
    {
        const FusionEffect* eff = getFusionEffect(WaveFusion::NONE);
        WAVE_TEST("fusion_none_effect", eff->bonusPoints == 0);
    }

    // Consumed fusion multipliers (gameplay wiring helpers)
    {
        WAVE_TEST("fusion_none_scales_neutral",
            FusionPlayerSpeedScale(WaveFusion::NONE) == 1.0f &&
            FusionPlayerDamageScale(WaveFusion::NONE) == 1.0f &&
            FusionBotSpeedScale(WaveFusion::NONE) == 1.0f &&
            FusionBotDamageScale(WaveFusion::NONE) == 1.0f &&
            FusionArenaShrinkRate(WaveFusion::NONE) == 0.0f &&
            FusionBonusPoints(WaveFusion::NONE) == 0);
        WAVE_TEST("fusion_bullethell_applied_values",
            FusionPlayerDamageScale(WaveFusion::BULLET_HELL) == 1.5f &&
            FusionArenaShrinkRate(WaveFusion::BULLET_HELL) == 0.5f &&
            FusionBonusPoints(WaveFusion::BULLET_HELL) == 100);
        WAVE_TEST("fusion_unstoppable_bot_speed",
            FusionBotSpeedScale(WaveFusion::UNSTOPPABLE) == 1.5f);
        WAVE_TEST("fusion_eternalwinter_player_slow_shrink",
            FusionPlayerSpeedScale(WaveFusion::ETERNAL_WINTER) == 0.7f &&
            FusionArenaShrinkRate(WaveFusion::ETERNAL_WINTER) == 0.3f);
    }
    
    // Test all fusion effects are defined
    {
        for (uint32_t i = 0; i < 11; i++) {
            const FusionEffect* eff = getFusionEffect((WaveFusion)i);
            if (!eff || eff->fusion != (WaveFusion)i) {
                printf("ERROR: fusion %u not defined!\n", i);
            }
        }
    }
    
    printf("\n[Fusion Test Results] Passed: %d, Failed: %d\n", waveTestsPassed, waveTestsFailed);
}

void testEarlyWaveBotDamage() {
    printf("\n=== Early-Wave Bot Damage Tests ===\n");
    auto near = [](float a, float b) { return std::fabs(a - b) < 1e-5f; };
    WAVE_TEST("early_damage_wave1_half", near(EarlyWaveBotDamageScale(1), 0.5f));
    WAVE_TEST("early_damage_wave3", near(EarlyWaveBotDamageScale(3), 0.7f));
    WAVE_TEST("early_damage_wave5", near(EarlyWaveBotDamageScale(5), 0.9f));
    WAVE_TEST("early_damage_full_from_wave6",
        EarlyWaveBotDamageScale(6) == 1.0f && EarlyWaveBotDamageScale(50) == 1.0f);
    WAVE_TEST("early_damage_wave0_clamped", near(EarlyWaveBotDamageScale(0), 0.5f));
    bool rising = true;
    for (int w = 1; w < 10; w++)
        if (EarlyWaveBotDamageScale(w + 1) < EarlyWaveBotDamageScale(w)) rising = false;
    WAVE_TEST("early_damage_never_drops", rising);
}

void testSwarmCount() {
    printf("\n=== Swarm Count Tests ===\n");
    WAVE_TEST("swarm_doubles", swarmBotCount(15, false) == 30);
    WAVE_TEST("swarm_half_more_when_shrinking", swarmBotCount(15, true) == 22);
    for (int w : {21, 26})  // the waves this is for
        WAVE_TEST("wave_shrinks", FusionArenaShrinkRate(detectFusion(generateWaveConfig(w).modifiers)) > 0.0f);
}

int main() {
    printf("=== Wave Config Test Suite ===\n");
    testWaveConfig();
    testWaveFusions();
    testEarlyWaveBotDamage();
    testSwarmCount();
    printf("\n=== Test Suite Complete ===\n");
    
    return 0;
}
