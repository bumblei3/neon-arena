// WaveEditor tests - JSON load/save, commands, modifier parsing
#include <cstdio>
#include <cassert>
#include <cstring>
#include <cstdlib>
#include "gameplay/wave_editor.h"
#include "gameplay/wave_config.h"

static int testsPassed = 0;
static int testsFailed = 0;

#define TEST(name, expr) do { \
    if (expr) { \
        printf("  [PASS] %s\n", name); \
        testsPassed++; \
    } else { \
        printf("  [FAIL] %s\n", name); \
        testsFailed++; \
    } \
} while(0)

// === Test Modifier Flag Conversion ===

void testModifierFlags() {
    printf("\n[Modifier Flag Tests]\n");
    
    // String to flags
    TEST("none_flags", WaveEditor::stringToModifierFlags("NONE") == 0);
    TEST("speed_boost", WaveEditor::stringToModifierFlags("SPEED_BOOST") == 1);
    TEST("shield", WaveEditor::stringToModifierFlags("SHIELD") == 2);
    TEST("regen", WaveEditor::stringToModifierFlags("REGENERATION") == 4);
    TEST("splitter", WaveEditor::stringToModifierFlags("SPLITTER") == 8);
    TEST("frost", WaveEditor::stringToModifierFlags("FROST") == 16);
    TEST("frenzy", WaveEditor::stringToModifierFlags("FRENZY") == 32);
    TEST("vampire", WaveEditor::stringToModifierFlags("VAMPIRE") == 64);
    TEST("timelapse", WaveEditor::stringToModifierFlags("TIMELAPSE") == 128);
    
    // Combined
    TEST("speed_shield", WaveEditor::stringToModifierFlags("SPEED_BOOST|SHIELD") == 3);
    TEST("all_mods", WaveEditor::stringToModifierFlags("SPEED_BOOST|SHIELD|REGENERATION|SPLITTER|FROST|FRENZY|VAMPIRE|TIMELAPSE") == 255);
    
    // Hex parsing
    TEST("hex_0x0F", WaveEditor::stringToModifierFlags("0x0F") == 15);
    TEST("hex_0xFF", WaveEditor::stringToModifierFlags("0xFF") == 255);
    
    // Flags to string
    TEST("flags_to_none", strcmp(WaveEditor::modifierFlagsToString(0).c_str(), "NONE") == 0);
    TEST("flags_to_speed", strcmp(WaveEditor::modifierFlagsToString(1).c_str(), "SPEED_BOOST") == 0);
    TEST("flags_to_combo", strcmp(WaveEditor::modifierFlagsToString(3).c_str(), "SPEED_BOOST|SHIELD") == 0);
}

// === Test JSON Save ===

void testJSONSave() {
    printf("\n[JSON Save Tests]\n");
    
    // Generate default waves
    WaveEditor::cmdGenerate(5);
    
    // Save to file
    const char* testFile = "/tmp/test_wave_editor.json";
    bool saved = WaveEditor::save(testFile);
    TEST("save_file", saved);
    
    // Check file exists and has content
    FILE* f = fopen(testFile, "r");
    TEST("file_exists", f != nullptr);
    if (f) {
        fseek(f, 0, SEEK_END);
        long size = ftell(f);
        TEST("file_has_content", size > 0);
        fclose(f);
    }
}

// === Test JSON Load ===

void testJSONLoad() {
    printf("\n[JSON Load Tests]\n");
    
    const char* testFile = "/tmp/test_wave_editor.json";
    
    // Clear entries
    WaveEditor::getEntries().clear();
    
    // Load from file
    bool loaded = WaveEditor::load(testFile);
    TEST("load_file", loaded);
    TEST("loaded_5_waves", WaveEditor::getEntries().size() == 5);
    
    if (WaveEditor::getEntries().size() >= 1) {
        auto& w1 = WaveEditor::getEntries()[0];
        TEST("wave1_number", w1.wave == 1);
        TEST("wave1_botCount", w1.botCount == 2);
    }
    
    if (WaveEditor::getEntries().size() >= 5) {
        auto& w5 = WaveEditor::getEntries()[4];
        TEST("wave5_isBoss", w5.isBoss == true);
    }
}

// === Test JSON Roundtrip ===

void testJSONRoundtrip() {
    printf("\n[JSON Roundtrip Tests]\n");
    
    // Create and save
    WaveEditor::getEntries().clear();
    WaveEditor::cmdGenerate(3);
    
    // Modify a wave
    WaveEditor::cmdSet(1, "botCount", "10");
    WaveEditor::cmdSet(1, "healthMult", "2.5");
    WaveEditor::cmdSet(1, "modifiers", "SPEED_BOOST|SHIELD");
    
    const char* testFile = "/tmp/test_roundtrip.json";
    WaveEditor::save(testFile);
    
    // Clear and reload
    WaveEditor::getEntries().clear();
    WaveEditor::load(testFile);
    
    TEST("roundtrip_3_waves", WaveEditor::getEntries().size() == 3);
    
    // Check wave 1
    auto& entries = WaveEditor::getEntries();
    bool found = false;
    for (auto& e : entries) {
        if (e.wave == 1) {
            TEST("roundtrip_botCount", e.botCount == 10);
            TEST("roundtrip_healthMult", e.healthMultiplier == 2.5f);
            TEST("roundtrip_modifiers", e.modifiers == 3);
            TEST("roundtrip_overridden", e.overridden);
            found = true;
        }
    }
    TEST("roundtrip_found_wave1", found);
}

// === Test Override Config (editor entries drive the spawned wave) ===

void testOverrideConfig() {
    printf("\n[Override Config Tests]\n");

    WaveEditor::getEntries().clear();
    WaveEditor::cmdGenerate(10);

    // Generated defaults are not overrides: formula config passes through.
    WaveConfig formula3 = generateWaveConfig(3);
    WaveConfig cfg = WaveEditor::configWithOverrides(3);
    TEST("default_wave3_botCount_formula", cfg.baseBotCount == formula3.baseBotCount);
    TEST("default_wave3_factors_neutral", cfg.healthFactor == 1.0f && cfg.speedFactor == 1.0f);
    TEST("default_wave3_modifiers_formula", cfg.modifiers == formula3.modifiers);

    // Explicit edits mark the wave overridden and overlay the full entry.
    WaveEditor::cmdSet(3, "botCount", "7");
    WaveEditor::cmdSet(3, "healthMult", "2.0");
    WaveEditor::cmdSet(3, "speedMult", "1.5");
    WaveEditor::cmdSet(3, "modifiers", "FROST");
    cfg = WaveEditor::configWithOverrides(3);
    TEST("override_botCount", cfg.baseBotCount == 7);
    TEST("override_healthFactor", cfg.healthFactor == 2.0f);
    TEST("override_speedFactor", cfg.speedFactor == 1.5f);
    TEST("override_modifiers", cfg.modifiers == EnemyModifier::FROST);

    // Wave 5 is a boss wave by formula; the editor can turn it normal.
    WaveEditor::cmdSet(5, "isBoss", "false");
    WaveEditor::cmdSet(5, "botCount", "9");
    WaveConfig cfg5 = WaveEditor::configWithOverrides(5);
    TEST("override_boss_to_normal", !cfg5.isBossWave && cfg5.baseBotCount == 9);

    // Untouched waves keep the formula config.
    WaveConfig cfg4 = WaveEditor::configWithOverrides(4);
    TEST("untouched_wave4_formula", cfg4.baseBotCount == generateWaveConfig(4).baseBotCount);

    // Editing a single field must change only that field. Defaults used
    // to carry 1+0.1w HP / 1+0.05w speed factors and their own modifier
    // table, so "set 12 botCount 12" doubled HP on top of the balanced
    // stats and turned SPLITTER back on.
    WaveEditor::getEntries().clear();
    WaveEditor::cmdGenerate(20);
    WaveConfig formula12 = generateWaveConfig(12);
    WaveEditor::cmdSet(12, "botCount", "12");
    WaveConfig cfg12 = WaveEditor::configWithOverrides(12);
    TEST("single_edit_botCount", cfg12.baseBotCount == 12);
    TEST("single_edit_factors_neutral", cfg12.healthFactor == 1.0f && cfg12.speedFactor == 1.0f);
    TEST("single_edit_modifiers_formula", cfg12.modifiers == formula12.modifiers);

    WaveConfig formula10 = generateWaveConfig(10);
    WaveEditor::cmdSet(10, "speedMult", "1.0");  // an edit that keeps the shape
    WaveConfig cfg10 = WaveEditor::configWithOverrides(10);
    TEST("single_edit_boss_wave_shape",
         cfg10.isBossWave == formula10.isBossWave &&
         cfg10.bossCount == formula10.bossCount &&
         cfg10.minionCount == formula10.minionCount &&
         cfg10.baseBotCount == formula10.baseBotCount);

    // cmdAdd overrides immediately, so it must also start neutral.
    WaveEditor::cmdAdd(25);
    WaveConfig cfg25 = WaveEditor::configWithOverrides(25);
    TEST("add_factors_neutral", cfg25.healthFactor == 1.0f && cfg25.speedFactor == 1.0f);
    TEST("add_modifiers_formula", cfg25.modifiers == generateWaveConfig(25).modifiers);

    WaveEditor::getEntries().clear();
}

// === Test Commands ===

void testCommands() {
    printf("\n[Command Tests]\n");
    
    // Generate
    WaveEditor::getEntries().clear();
    WaveEditor::cmdGenerate(10);
    TEST("cmd_generate_10", WaveEditor::getEntries().size() == 10);
    
    // Add
    WaveEditor::cmdAdd(15);
    TEST("cmd_add_15", WaveEditor::getEntries().size() == 11);
    
    // Set (value must be under maxBots=15 to avoid clamping)
    WaveEditor::cmdSet(5, "botCount", "10");
    bool found = false;
    for (auto& e : WaveEditor::getEntries()) {
        if (e.wave == 5) {
            TEST("cmd_set_botCount", e.botCount == 10);
            found = true;
        }
    }
    TEST("cmd_set_found", found);
    
    // Remove
    WaveEditor::cmdRemove(15);
    TEST("cmd_remove_15", WaveEditor::getEntries().size() == 10);
    
    // Generate more
    WaveEditor::cmdGenerate(20);
    TEST("cmd_generate_20", WaveEditor::getEntries().size() == 20);
}

// === Test Clamping ===

void testClamping() {
    printf("\n[Clamping Tests]\n");
    
    WaveEditor::getEntries().clear();
    WaveEditor::cmdAdd(1);
    
    // Set invalid values
    WaveEditor::cmdSet(1, "botCount", "-5");
    WaveEditor::cmdSet(1, "healthMult", "-1.0");
    
    for (auto& e : WaveEditor::getEntries()) {
        if (e.wave == 1) {
            TEST("clamp_botCount_nonneg", e.botCount >= 0);
            TEST("clamp_healthMin", e.healthMultiplier >= 0.1f);
        }
    }
    
    // waves.json from before 2026-12-11 still carries the removed spawn /
    // reward fields (booleans included): they are skipped, the rest loads.
    {
        const char* old = "test_wave_editor_old.json";
        FILE* f = fopen(old, "w");
        fprintf(f, "{\"waves\": [{\"wave\": 7, \"botCount\": 9, \"spawnRadius\": 50, "
                   "\"spawnAngleOffset\": 1.5, \"spawnFromCenter\": true, \"pointsReward\": 700, "
                   "\"upgradeReward\": 3, \"bossCount\": 0, \"overridden\": true}]}");
        fclose(f);
        TEST("old_fields_load", WaveEditor::load(old));
        bool ok = false;
        for (auto& e : WaveEditor::getEntries())
            if (e.wave == 7) ok = e.botCount == 9 && e.overridden;
        TEST("old_fields_skipped_rest_kept", ok);
        remove(old);
    }

    // ...and the removed globals bossEvery / difficultyCurve / speedPenalty
    // (never used by the game) are skipped while maxBots still loads.
    {
        const char* old = "test_wave_editor_old_global.json";
        FILE* f = fopen(old, "w");
        fprintf(f, "{\"global\": {\"maxBots\": 11, \"bossEvery\": 4, \"difficultyCurve\": 1.50, "
                   "\"speedPenalty\": 0.20, \"totalWaves\": 30}, "
                   "\"waves\": [{\"wave\": 3, \"botCount\": 5, \"overridden\": true}]}");
        fclose(f);
        int keepMax = WaveEditor::getGlobal().maxBots;
        TEST("old_globals_load", WaveEditor::load(old));
        TEST("old_globals_maxBots_kept", WaveEditor::getGlobal().maxBots == 11);
        bool ok = false;
        for (auto& e : WaveEditor::getEntries())
            if (e.wave == 3) ok = e.botCount == 5 && e.overridden;
        TEST("old_globals_waves_kept", ok);
        WaveEditor::getGlobal().maxBots = keepMax;
        remove(old);
    }

    // Test maxBots cap
    WaveEditor::getGlobal().maxBots = 20;
    WaveEditor::cmdSet(1, "botCount", "100");
    for (auto& e : WaveEditor::getEntries()) {
        if (e.wave == 1) {
            TEST("clamp_maxBots", e.botCount <= 20);
        }
    }
}

// === Test Global Config ===

void testGlobalConfig() {
    printf("\n[Global Config Tests]\n");
    
    auto& g = WaveEditor::getGlobal();
    int origMaxBots = g.maxBots;
    
    g.maxBots = 25;
    WaveEditor::getEntries().clear();
    WaveEditor::cmdGenerate(30);
    
    // Check no wave exceeds cap
    bool allValid = true;
    for (auto& e : WaveEditor::getEntries()) {
        if (e.botCount > 25) {
            allValid = false;
            break;
        }
    }
    TEST("global_maxBots_applied", allValid);
    
    // Reset
    g.maxBots = origMaxBots;
}

// === Test Error Handling ===

void testErrorHandling() {
    printf("\n[Error Handling Tests]\n");
    
    // Load non-existent file
    bool loaded = WaveEditor::load("/tmp/nonexistent_file_xyz.json");
    TEST("load_nonexistent_fails", !loaded);
    
    // Save to invalid path
    bool saved = WaveEditor::save("/invalid_path/xyz.json");
    TEST("save_invalid_path_fails", !saved);
    
    // Set unknown field
    WaveEditor::getEntries().clear();
    WaveEditor::cmdAdd(1);
    WaveEditor::cmdSet(1, "unknownField", "123");  // Should print error, not crash
    TEST("unknown_field_no_crash", true);
}

// === Main ===

int main() {
    printf("=== Wave Editor Test Suite ===\n");
    
    testModifierFlags();
    testJSONSave();
    testJSONLoad();
    testJSONRoundtrip();
    testOverrideConfig();
    testCommands();
    testClamping();
    testGlobalConfig();
    testErrorHandling();
    
    printf("\n=== Results: %d passed, %d failed ===\n", testsPassed, testsFailed);
    
    return testsFailed > 0 ? 1 : 0;
}
