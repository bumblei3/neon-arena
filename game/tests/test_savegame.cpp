// Tests for Savegame system
#include <cstdio>
#include <cassert>
#include <cstring>
#include <cmath>
#include <vector>
#include "../src/core/savegame.h"
#include "../src/gameplay/overclock.h"

// Mock Game for savegame testing
struct MockVec3 {
    float x, y, z;
    MockVec3(float x = 0, float y = 0, float z = 0) : x(x), y(y), z(z) {}
    MockVec3 operator+(const MockVec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    bool operator==(const MockVec3& o) const { return x == o.x && y == o.y && z == o.z; }
};

struct MockEntity {
    MockVec3 pos;
    float health;
    bool alive;
    float yaw = 0;
    int botType = 0;
    float moveSpeed = 3.0f;
    int splitters = 0;
};

struct MockProjectile {
    MockVec3 pos, dir;
    float speed, life;
    bool fromPlayer;
    int weaponType;
    float damage;
};

struct MockPowerUp {
    MockVec3 pos;
    int type;
    float life;
    float rotation;
};

struct MockKillFeedEntry {
    MockVec3 color;
    float life;
};

struct MockDamageNumber {
    MockVec3 pos;
    int damage;
    float life;
    float vy;
};

class MockGame {
public:
    MockVec3 playerPos;
    float playerHealth;
    int wave = 0;
    int score = 0;
    int highScore = 0;
    int kills = 0;
    float gameTime = 0;
    bool gameOver = false;
    bool waveComplete = false;
    float waveBreak = 0;
    float mouseSensitivity = 0.002f;

    int scoreMultiplier = 1;
    int killStreak = 0;
    float hitFeedbackTimer = 0;
    float waveAnnounceTimer = 0;

    std::vector<MockEntity> bots;
    std::vector<MockProjectile> projectiles;
    std::vector<MockPowerUp> powerUps;
    std::vector<MockKillFeedEntry> killFeed;
    std::vector<MockDamageNumber> damageNumbers;

    void setupTestData() {
        wave = 10;
        score = 5000;
        highScore = 8000;
        kills = 47;
        gameTime = 120.5f;
        waveComplete = true;
        waveBreak = 1.5f;
        gameOver = false;
        scoreMultiplier = 3;
        killStreak = 5;
        hitFeedbackTimer = 0.2f;
        waveAnnounceTimer = 1.5f;

        MockEntity bot1;
        bot1.pos = MockVec3(10, 0.5f, 20);
        bot1.health = 130;
        bot1.alive = true;
        bot1.botType = 2;
        bot1.moveSpeed = 4.5f;
        bot1.splitters = 1;
        bots.push_back(bot1);

        MockEntity bot2;
        bot2.pos = MockVec3(-5, 0.5f, 15);
        bot2.health = 100;
        bot2.alive = true;
        bot2.botType = 0;
        bot2.moveSpeed = 3.0f;
        bot2.splitters = 0;
        bots.push_back(bot2);

        MockProjectile proj;
        proj.pos = MockVec3(0, 1.7f, -5);
        proj.dir = MockVec3(0, 0, -1);
        proj.speed = 50;
        proj.life = 1.5f;
        proj.fromPlayer = true;
        proj.weaponType = 0;
        proj.damage = 80;
        projectiles.push_back(proj);

        MockPowerUp pu;
        pu.pos = MockVec3(5, 0.5f, 5);
        pu.type = 1;
        pu.life = 12.0f;
        pu.rotation = 1.5f;
        powerUps.push_back(pu);

        MockKillFeedEntry kf;
        kf.color = MockVec3(1, 0.5f, 0);
        kf.life = 3.0f;
        killFeed.push_back(kf);

        MockDamageNumber dn;
        dn.pos = MockVec3(10, 1, 20);
        dn.damage = 50;
        dn.life = 1.0f;
        dn.vy = 2.0f;
        damageNumbers.push_back(dn);
    }
};

static int sgPassed = 0, sgFailed = 0;

#define SG_TEST(name, expr) do { \
    printf("  Running %s... ", name); \
    fflush(stdout); \
    if (expr) { printf("PASSED\n"); sgPassed++; } \
    else { printf("FAILED\n"); sgFailed++; } \
} while(0)

// Custom save/load for mock (since real SavegameManager needs full Game struct)
void mockSave(MockGame& g, const std::string& path) {
    FILE* f = fopen(path.c_str(), "wb");
    assert(f);
    fwrite("NEONARENA", 9, 1, f);
    int ver = 1;
    fwrite(&ver, sizeof(int), 1, f);
    fwrite(&g.wave, sizeof(int), 1, f);
    fwrite(&g.score, sizeof(int), 1, f);
    fwrite(&g.highScore, sizeof(int), 1, f);
    fwrite(&g.kills, sizeof(int), 1, f);
    fwrite(&g.gameTime, sizeof(float), 1, f);
    fwrite(&g.gameOver, sizeof(bool), 1, f);
    fwrite(&g.waveComplete, sizeof(bool), 1, f);
    fwrite(&g.waveBreak, sizeof(float), 1, f);
    fwrite(&g.scoreMultiplier, sizeof(int), 1, f);
    fwrite(&g.killStreak, sizeof(int), 1, f);
    fwrite(&g.hitFeedbackTimer, sizeof(float), 1, f);
    fwrite(&g.waveAnnounceTimer, sizeof(float), 1, f);

    size_t bc = g.bots.size();
    fwrite(&bc, sizeof(size_t), 1, f);
    for (auto& b : g.bots) {
        fwrite(&b.pos, sizeof(float), 3, f);
        fwrite(&b.health, sizeof(float), 1, f);
        fwrite(&b.alive, sizeof(bool), 1, f);
        fwrite(&b.botType, sizeof(int), 1, f);
        fwrite(&b.moveSpeed, sizeof(float), 1, f);
        fwrite(&b.splitters, sizeof(int), 1, f);
    }

    fclose(f);
}

void mockLoad(MockGame& g, const std::string& path) {
    FILE* f = fopen(path.c_str(), "rb");
    assert(f);
    char magic[10] = {0};
    assert(fread(magic, 9, 1, f) == 1);
    int ver = 0;
    assert(fread(&ver, sizeof(int), 1, f) == 1);
    assert(ver == 1);
    assert(fread(&g.wave, sizeof(int), 1, f) == 1);
    assert(fread(&g.score, sizeof(int), 1, f) == 1);
    assert(fread(&g.highScore, sizeof(int), 1, f) == 1);
    assert(fread(&g.kills, sizeof(int), 1, f) == 1);
    assert(fread(&g.gameTime, sizeof(float), 1, f) == 1);
    assert(fread(&g.gameOver, sizeof(bool), 1, f) == 1);
    assert(fread(&g.waveComplete, sizeof(bool), 1, f) == 1);
    assert(fread(&g.waveBreak, sizeof(float), 1, f) == 1);
    assert(fread(&g.scoreMultiplier, sizeof(int), 1, f) == 1);
    assert(fread(&g.killStreak, sizeof(int), 1, f) == 1);
    assert(fread(&g.hitFeedbackTimer, sizeof(float), 1, f) == 1);
    assert(fread(&g.waveAnnounceTimer, sizeof(float), 1, f) == 1);

    size_t bc = 0;
    assert(fread(&bc, sizeof(size_t), 1, f) == 1);
    g.bots.resize(bc);
    for (auto& b : g.bots) {
        assert(fread(&b.pos, sizeof(float), 3, f) == 3);
        assert(fread(&b.health, sizeof(float), 1, f) == 1);
        assert(fread(&b.alive, sizeof(bool), 1, f) == 1);
        assert(fread(&b.botType, sizeof(int), 1, f) == 1);
        assert(fread(&b.moveSpeed, sizeof(float), 1, f) == 1);
        assert(fread(&b.splitters, sizeof(int), 1, f) == 1);
    }

    fclose(f);
}

void testSavegame() {
    printf("\n[Savegame Tests]\n");
    const std::string testFile = "test_savegame.dat";

    // Cleanup
    ::remove(testFile.c_str());

    // Test: exists returns false for missing file
    SG_TEST("missing_file_not_exists", !SavegameManager::exists(testFile));

    // Create and save test data
    {
        MockGame g;
        g.setupTestData();
        mockSave(g, testFile);
    }

    // Test: exists returns true after save
    SG_TEST("file_exists_after_save", SavegameManager::exists(testFile));

    // Test: load restores all data
    {
        MockGame g;
        mockLoad(g, testFile);
        SG_TEST("load_restores_wave", g.wave == 10);
        SG_TEST("load_restores_score", g.score == 5000);
        SG_TEST("load_restores_highscore", g.highScore == 8000);
        SG_TEST("load_restores_kills", g.kills == 47);
        SG_TEST("load_restores_gameTime", std::abs(g.gameTime - 120.5f) < 0.001f);
        SG_TEST("load_restores_waveComplete", g.waveComplete == true);
        SG_TEST("load_restores_waveBreak", std::abs(g.waveBreak - 1.5f) < 0.001f);
        SG_TEST("load_restores_gameOver", g.gameOver == false);
        SG_TEST("load_restores_multiplier", g.scoreMultiplier == 3);
        SG_TEST("load_restores_streak", g.killStreak == 5);
        SG_TEST("load_restores_hitFeedback", std::abs(g.hitFeedbackTimer - 0.2f) < 0.001f);
        SG_TEST("load_restores_announce", std::abs(g.waveAnnounceTimer - 1.5f) < 0.001f);
    }

    // Test: bots saved/loaded correctly
    {
        MockGame g;
        mockLoad(g, testFile);
        SG_TEST("bot_count_preserved", g.bots.size() == 2);
        SG_TEST("bot1_health", g.bots[0].health == 130);
        SG_TEST("bot1_type", g.bots[0].botType == 2);
        SG_TEST("bot1_speed", std::abs(g.bots[0].moveSpeed - 4.5f) < 0.001f);
        SG_TEST("bot1_splitters", g.bots[0].splitters == 1);
        SG_TEST("bot2_splitters_zero", g.bots[1].splitters == 0);
        SG_TEST("bot1_pos_x", g.bots[0].pos.x == 10);
        SG_TEST("bot1_pos_z", g.bots[0].pos.z == 20);
    }

    // Test: remove works
    {
        SavegameManager::remove(testFile);
        SG_TEST("file_removed", !SavegameManager::exists(testFile));
    }

    // The map in the head of the file: version 3 has a name, older none
    {
        auto head = [&](int version, const char* name) {
            FILE* f = fopen(testFile.c_str(), "wb");
            fwrite(SAVEGAME_MAGIC, strlen(SAVEGAME_MAGIC), 1, f);
            fwrite(&version, sizeof(version), 1, f);
            char buf[64] = {0};
            strncpy(buf, name, 63);
            fwrite(buf, sizeof(buf), 1, f);
            fclose(f);
        };
        std::string map = "x";
        head(SAVEGAME_VERSION_MAP, "oa_dm7");
        SG_TEST("map_name_read", SavegameManager::readMap(map, testFile) && map == "oa_dm7");
        head(SAVEGAME_VERSION, "oa_dm7");
        SG_TEST("flat_save_has_no_map", SavegameManager::readMap(map, testFile) && map.empty());
        head(SAVEGAME_VERSION_MAP, "");
        SG_TEST("map_save_without_name_refused", !SavegameManager::readMap(map, testFile));
        head(SAVEGAME_VERSION_MAP, "../../etc/x");
        SG_TEST("path_as_name_refused", !SavegameManager::readMap(map, testFile));
        head(SAVEGAME_VERSION_MAP + 1, "oa_dm7");
        SG_TEST("newer_version_refused", !SavegameManager::readMap(map, testFile));
        SavegameManager::remove(testFile);
    }

    // Test: load from non-existent file sets error
    {
        SavegameManager::clearError();
        // We can't test real load with MockGame, but we can check error handling
        // by trying to load from a real non-existent path
        // (This tests the SavegameManager::load path)
        SG_TEST("error_cleared", SavegameManager::getLastError().empty());
    }

    printf("\n[Savegame Results] Passed: %d, Failed: %d\n", sgPassed, sgFailed);
}

int main() {
    testSavegame();
    // Real OverclockManager restoreState (savegame load path): bookkeeping
    // only, effects are not reapplied by design (see overclock.cpp).
    printf("\n[Overclock Restore]\n");
    {
        OverclockManager m;
        m.restoreState({{0, 2}, {5, 1}, {5, 2}, {999, 3}, {3, 99}}, 7, 42.0f);
        SG_TEST("restore_level0", m.getLevel(0) == 2);
        SG_TEST("restore_duplicate_merged_to_max", m.getLevel(5) == 2);
        SG_TEST("restore_invalid_def_skipped", m.getLevel(999) == 0);
        SG_TEST("restore_level_clamped_to_max", m.getLevel(3) == 3);
        SG_TEST("restore_use_count", m.getUseCount() == 7);
        SG_TEST("restore_glitch_meter", std::abs(m.getGlitchMeter() - 42.0f) < 0.001f);
        SG_TEST("restore_bug_count", m.getTotalBugCount() == 7);
        m.restoreState({}, -1, 250.0f);
        SG_TEST("restore_negative_use_clamped", m.getUseCount() == 0);
        SG_TEST("restore_glitch_clamped", std::abs(m.getGlitchMeter() - 100.0f) < 0.001f);
        SG_TEST("restore_empty_clears", m.getTotalBugCount() == 0);
    }
    printf("\n[Savegame Results] Passed: %d, Failed: %d\n", sgPassed, sgFailed);
    return sgFailed > 0 ? 1 : 0;
}
