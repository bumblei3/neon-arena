// AchievementSystem tests - unlock logic, categories, save/load
#include <cstdio>
#include <cassert>
#include <cstring>
#include "gameplay/achievements.h"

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

// === Test Initialization ===

void testInit() {
    printf("\n[Initialization Tests]\n");
    
    TEST("achievement_count", AchievementSystem::getAchievementCount() == (int)AchievementSystem::ID::COUNT);
    
    auto& first = AchievementSystem::getAchievement(AchievementSystem::ID::FIRST_BLOOD);
    TEST("first_blood_name", strcmp(first.name, "First Blood") == 0);
    TEST("first_blood_points", first.points == 5);
    TEST("first_blood_not_secret", !first.secret);
    
    auto& secret = AchievementSystem::getAchievement(AchievementSystem::ID::ECHO_CHAMPIOON);
    TEST("echo_secret", secret.secret);
    
    auto& marathon = AchievementSystem::getAchievement(AchievementSystem::ID::WAVE_50);
    TEST("wave50_name", strcmp(marathon.name, "Marathon") == 0);
}

// === Test Unlocking ===

void testUnlock() {
    printf("\n[Unlock Tests]\n");
    
    AchievementSystem::AchievementProgress p;
    
    TEST("not_unlocked_initially", !p.isUnlocked(AchievementSystem::ID::FIRST_BLOOD));
    
    AchievementSystem::unlock(p, AchievementSystem::ID::FIRST_BLOOD);
    TEST("unlocked", p.isUnlocked(AchievementSystem::ID::FIRST_BLOOD));
    TEST("count_1", p.totalAchievements == 1);
    TEST("points_5", p.totalPoints == 5);
    
    // Unlock another
    AchievementSystem::unlock(p, AchievementSystem::ID::WAVE_5);
    TEST("count_2", p.totalAchievements == 2);
    TEST("points_10", p.totalPoints == 10);
    
    // Unlock same again — should not duplicate
    AchievementSystem::unlock(p, AchievementSystem::ID::FIRST_BLOOD);
    TEST("no_duplicate", p.totalAchievements == 2);
}

// === Test Wave Achievements ===

using AS = AchievementSystem;

static AS::WaveEvent waveAt(int wave, float t, bool dmgWave, bool dmgRun) {
    AS::WaveEvent e;
    e.wave = wave; e.runTimeSec = t;
    e.tookDamageThisWave = dmgWave; e.tookDamageThisRun = dmgRun;
    return e;
}

void testWaveAchievements() {
    printf("\n[Wave Achievement Tests]\n");
    
    AS::AchievementProgress p;
    AS::recordWaveClear(p, waveAt(3, 120.0f, true, true));
    TEST("wave3_none", p.totalAchievements == 0);
    AS::recordWaveClear(p, waveAt(5, 180.0f, true, true));
    TEST("wave5_unlocked", p.isUnlocked(AS::ID::WAVE_5));
    TEST("wave5_count", p.totalAchievements == 1);

    // Flawless: the whole run without damage, not just wave 10
    AS::recordWaveClear(p, waveAt(10, 350.0f, false, true));
    TEST("wave10_unlocked", p.isUnlocked(AS::ID::WAVE_10));
    TEST("hit_earlier_no_flawless", !p.isUnlocked(AS::ID::NO_DAMAGE_W10));
    AS::recordWaveClear(p, waveAt(10, 350.0f, false, false));
    TEST("flawless_w10", p.isUnlocked(AS::ID::NO_DAMAGE_W10));

    AS::AchievementProgress p2;
    AS::recordWaveClear(p2, waveAt(20, 250.0f, true, true));
    TEST("speedrun", p2.isUnlocked(AS::ID::SPEEDRUN_5_MIN));
    AS::AchievementProgress p3;
    AS::recordWaveClear(p3, waveAt(50, 1200.0f, true, true));
    TEST("wave50", p3.isUnlocked(AS::ID::WAVE_50));
    AS::AchievementProgress p4;
    AS::recordWaveClear(p4, waveAt(3, 60.0f, false, true));
    TEST("perfect_wave", p4.isUnlocked(AS::ID::PERFECT_WAVE));

    // Run achievements that nothing checked before
    AS::AchievementProgress p5;
    AS::WaveEvent e = waveAt(25, 900.0f, true, true);
    e.runBossKills = 4; e.score = 99999; e.runWeaponMask = 3;
    AS::recordWaveClear(p5, e);
    TEST("four_bosses_no_rush", !p5.isUnlocked(AS::ID::BOSS_RUSH));
    TEST("99999_no_100k", !p5.isUnlocked(AS::ID::POINTS_100K));
    TEST("two_weapons_no_arsenal", !p5.isUnlocked(AS::ID::ALL_WEAPONS));
    TEST("not_maxed", !p5.isUnlocked(AS::ID::ALL_UPGRADES_LV5));
    e.runBossKills = 5; e.score = 100000; e.runWeaponMask = 7; e.allUpgradesMaxed = true;
    AS::recordWaveClear(p5, e);
    TEST("boss_rush", p5.isUnlocked(AS::ID::BOSS_RUSH));
    TEST("points_100k", p5.isUnlocked(AS::ID::POINTS_100K));
    TEST("arsenal", p5.isUnlocked(AS::ID::ALL_WEAPONS));
    TEST("maxed_out", p5.isUnlocked(AS::ID::ALL_UPGRADES_LV5));

    // Fusion Scholar: a cleared wave of each of the 10 fusions
    AS::AchievementProgress p6;
    for (int f = 1; f <= 9; f++) { AS::WaveEvent w = waveAt(f + 1, 0, true, true); w.fusion = f; AS::recordWaveClear(p6, w); }
    AS::WaveEvent again = waveAt(12, 0, true, true); again.fusion = 3;
    AS::recordWaveClear(p6, again);
    TEST("nine_fusions_no_scholar", !p6.isUnlocked(AS::ID::FUSION_DISCOVERER));
    AS::WaveEvent last = waveAt(13, 0, true, true); last.fusion = 10;
    AS::recordWaveClear(p6, last);
    TEST("fusion_scholar", p6.isUnlocked(AS::ID::FUSION_DISCOVERER));
}

// === Test Combat Achievements ===

static AS::KillEvent killWith(AS::Weapon w, int inSecond = 1, int combo = 1, bool precision = false) {
    AS::KillEvent e;
    e.weapon = w; e.killsInLastSecond = inSecond; e.comboCount = combo; e.precision = precision;
    return e;
}

void testCombatAchievements() {
    printf("\n[Combat Achievement Tests]\n");
    
    AS::AchievementProgress p;
    AS::recordKill(p, killWith(AS::Weapon::RAIL));
    TEST("first_blood", p.isUnlocked(AS::ID::FIRST_BLOOD));
    TEST("one_rail_kill_no_master", !p.isUnlocked(AS::ID::RAILGUN_MASTER));
    for (int i = 0; i < 98; i++) AS::recordKill(p, killWith(AS::Weapon::RAIL));
    TEST("99_rail_no_master", !p.isUnlocked(AS::ID::RAILGUN_MASTER) && !p.isUnlocked(AS::ID::KILL_100));
    AS::recordKill(p, killWith(AS::Weapon::RAIL));
    TEST("railgun_master_at_100", p.isUnlocked(AS::ID::RAILGUN_MASTER));
    TEST("kill_100", p.isUnlocked(AS::ID::KILL_100) && p.kills == 100);

    AS::AchievementProgress p2;
    for (int i = 0; i < 100; i++) AS::recordKill(p2, killWith(AS::Weapon::LIGHTNING));
    TEST("lightning_master", p2.isUnlocked(AS::ID::LIGHTNING_MASTER) && !p2.isUnlocked(AS::ID::PLASMA_MASTER));
    for (int i = 0; i < 100; i++) AS::recordKill(p2, killWith(AS::Weapon::PLASMA));
    TEST("plasma_master", p2.isUnlocked(AS::ID::PLASMA_MASTER));
    for (int i = 0; i < 800; i++) AS::recordKill(p2, killWith(AS::Weapon::OTHER));
    TEST("kill_1000", p2.isUnlocked(AS::ID::KILL_1000));

    AS::AchievementProgress p4;
    AS::recordKill(p4, killWith(AS::Weapon::OTHER, 3));
    TEST("triple_kill", p4.isUnlocked(AS::ID::MULTIKILL_3));
    TEST("no_penta", !p4.isUnlocked(AS::ID::MULTIKILL_5));
    AS::recordKill(p4, killWith(AS::Weapon::OTHER, 5));
    TEST("pentakill", p4.isUnlocked(AS::ID::MULTIKILL_5));

    AS::AchievementProgress p6;
    AS::recordKill(p6, killWith(AS::Weapon::OTHER, 1, 50));
    TEST("combo_50", p6.isUnlocked(AS::ID::COMBO_50));

    AS::AchievementProgress p7;
    for (int i = 0; i < 99; i++) AS::recordKill(p7, killWith(AS::Weapon::SNIPER, 1, 1, true));
    AS::recordKill(p7, killWith(AS::Weapon::SNIPER, 1, 1, false));
    TEST("99_ambush_no_sharpshooter", !p7.isUnlocked(AS::ID::HEADSHOT_100));
    AS::recordKill(p7, killWith(AS::Weapon::SNIPER, 1, 1, true));
    TEST("sharpshooter", p7.isUnlocked(AS::ID::HEADSHOT_100));
}

// === Test Skill Achievements ===

void testSkillAchievements() {
    printf("\n[Skill Achievement Tests]\n");
    AS::AchievementProgress p;
    AS::checkSkillAchievements(p, 5, 3);
    TEST("echo_not_enough", !p.isUnlocked(AS::ID::ECHO_CHAMPIOON));
    AS::checkSkillAchievements(p, 15, 3);
    TEST("echo_champion", p.isUnlocked(AS::ID::ECHO_CHAMPIOON));
    AS::checkSkillAchievements(p, 15, 12);
    TEST("overclocked", p.isUnlocked(AS::ID::OVERCLOCKED));
}

// === Test progress shown on the achievements page ===

void testProgress() {
    printf("\n[Progress Tests]\n");
    AS::AchievementProgress p;
    for (int i = 0; i < 37; i++) AS::recordKill(p, killWith(AS::Weapon::LIGHTNING));
    int cur = -1, goal = -1;
    TEST("kill_100_progress", AS::progressOf(p, AS::ID::KILL_100, cur, goal) && cur == 37 && goal == 100);
    TEST("lightning_progress", AS::progressOf(p, AS::ID::LIGHTNING_MASTER, cur, goal) && cur == 37);
    TEST("rail_progress_zero", AS::progressOf(p, AS::ID::RAILGUN_MASTER, cur, goal) && cur == 0);
    TEST("wave_has_no_counter", !AS::progressOf(p, AS::ID::WAVE_10, cur, goal));
    for (int i = 0; i < 80; i++) AS::recordKill(p, killWith(AS::Weapon::OTHER));
    TEST("progress_capped_at_goal", AS::progressOf(p, AS::ID::KILL_100, cur, goal) && cur == 100);
    AS::WaveEvent w = waveAt(6, 0, true, true);
    w.fusion = 2; AS::recordWaveClear(p, w);
    w.fusion = 7; AS::recordWaveClear(p, w);
    TEST("fusion_progress", AS::progressOf(p, AS::ID::FUSION_DISCOVERER, cur, goal) && cur == 2 && goal == 10);
}

// === Test achievements.dat (kept across runs) ===

void testFile() {
    printf("\n[achievements.dat Tests]\n");
    AS::AchievementProgress p;
    for (int i = 0; i < 120; i++) AS::recordKill(p, killWith(AS::Weapon::RAIL));
    AS::WaveEvent w = waveAt(6, 100, true, true); w.fusion = 4;
    AS::recordWaveClear(p, w);
    const char* path = "test_achievements.dat";
    TEST("file_saved", AS::saveFile(p, path));
    AS::AchievementProgress q;
    TEST("file_loaded", AS::loadFile(q, path));
    TEST("file_bits", q.isUnlocked(AS::ID::RAILGUN_MASTER) && q.isUnlocked(AS::ID::WAVE_5));
    TEST("file_totals", q.totalAchievements == p.totalAchievements && q.totalPoints == p.totalPoints);
    TEST("file_counters", q.kills == 120 && q.railKills == 120 && q.fusionsSeen == (1u << 4));
    FILE* f = fopen(path, "wb");
    fputs("garbage", f);
    fclose(f);
    AS::AchievementProgress r;
    r.kills = 7;
    TEST("bad_file_keeps_progress", !AS::loadFile(r, path) && r.kills == 7);
    ::remove(path);
    TEST("missing_file", !AS::loadFile(r, path));
}

// === Test Save/Load ===

void testSaveLoad() {
    printf("\n[Save/Load Tests]\n");
    
    AchievementSystem::AchievementProgress p;
    AchievementSystem::unlock(p, AchievementSystem::ID::FIRST_BLOOD);
    AchievementSystem::unlock(p, AchievementSystem::ID::WAVE_10);
    AchievementSystem::unlock(p, AchievementSystem::ID::COMBO_50);
    
    // Save
    const char* testFile = "/tmp/test_achievements.bin";
    FILE* f = fopen(testFile, "wb");
    TEST("file_open", f != nullptr);
    if (f) {
        AchievementSystem::saveProgress(p, f);
        fclose(f);
    }
    
    // Load
    AchievementSystem::AchievementProgress p2;
    f = fopen(testFile, "rb");
    if (f) {
        AchievementSystem::loadProgress(p2, f);
        fclose(f);
    }
    
    TEST("loaded_first_blood", p2.isUnlocked(AchievementSystem::ID::FIRST_BLOOD));
    TEST("loaded_wave10", p2.isUnlocked(AchievementSystem::ID::WAVE_10));
    TEST("loaded_combo50", p2.isUnlocked(AchievementSystem::ID::COMBO_50));
    TEST("loaded_count", p2.totalAchievements == 3);
    TEST("loaded_points", p2.totalPoints == 30);
}

// === Test Total Count ===

void testTotalCount() {
    printf("\n[Total Count Tests]\n");
    
    // COUNT should be 25
    TEST("count_25", (int)AchievementSystem::ID::COUNT == 25);
}

// === Test Secret Achievements ===

void testSecretAchievements() {
    printf("\n[Secret Achievement Tests]\n");
    
    auto& echo = AchievementSystem::getAchievement(AchievementSystem::ID::ECHO_CHAMPIOON);
    auto& overclock = AchievementSystem::getAchievement(AchievementSystem::ID::OVERCLOCKED);
    auto& fusion = AchievementSystem::getAchievement(AchievementSystem::ID::FUSION_DISCOVERER);
    
    TEST("echo_secret", echo.secret);
    TEST("overclock_secret", overclock.secret);
    TEST("fusion_secret", fusion.secret);
    
    // Non-secret
    auto& first = AchievementSystem::getAchievement(AchievementSystem::ID::FIRST_BLOOD);
    TEST("first_blood_not_secret", !first.secret);
}

// === Test Print ===

void testPrint() {
    printf("\n[Print Test]\n");
    
    AchievementSystem::printAchievements();
    
    AchievementSystem::AchievementProgress p;
    AchievementSystem::unlock(p, AchievementSystem::ID::FIRST_BLOOD);
    AchievementSystem::printProgress(p);
    
    TEST("print_no_crash", true);
}

// === Main ===

int main() {
    printf("=== Achievement System Test Suite ===\n");
    
    testInit();
    testUnlock();
    testWaveAchievements();
    testCombatAchievements();
    testSkillAchievements();
    testProgress();
    testFile();
    testSaveLoad();
    testTotalCount();
    testSecretAchievements();
    testPrint();
    
    printf("\n=== Results: %d passed, %d failed ===\n", testsPassed, testsFailed);
    
    return testsFailed > 0 ? 1 : 0;
}
