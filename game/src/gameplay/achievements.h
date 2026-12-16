#pragma once
#include <vector>
#include <cstdint>
#include <cstring>
#include <cstdio>

// AchievementSystem: Track and notify player achievements
// Categories: Combat, Wave, Collection, Skill, Secret
// Storage: achievements.dat in the user's data dir (saveFile/loadFile):
// unlocked bits plus lifetime counters, kept across runs. The mid-run
// savegame still carries a copy of the bits (format), which load ignores.

class AchievementSystem {
public:
    enum class ID : uint32_t {
        // Combat
        FIRST_BLOOD = 0,        // Kill first bot
        KILL_100,               // Kill 100 bots total
        KILL_1000,              // Kill 1000 bots total
        RAILGUN_MASTER,         // 100 railgun kills
        LIGHTNING_MASTER,       // 100 lightning kills
        PLASMA_MASTER,          // 100 plasma kills
        MULTIKILL_3,            // 3 kills in 1 second
        MULTIKILL_5,            // 5 kills in 1 second
        
        // Wave
        WAVE_5,                 // Survive to wave 5
        WAVE_10,                // Survive to wave 10
        WAVE_20,                // Survive to wave 20
        WAVE_30,                // Survive to wave 30
        WAVE_50,                // Survive to wave 50
        PERFECT_WAVE,           // Clear wave without taking damage
        
        // Collection
        ALL_UPGRADES_LV5,       // Max all upgrade types
        ALL_WEAPONS,            // Use all weapons at least once
        POINTS_100K,            // Accumulate 100k points
        
        // Skill
        NO_DAMAGE_W10,          // Reach wave 10 without damage
        SPEEDRUN_5_MIN,         // Reach wave 20 under 5 minutes
        BOSS_RUSH,              // Kill 5 bosses in a row
        COMBO_50,               // 50x combo
        HEADSHOT_100,           // 100 precision kills
        
        // Secret
        ECHO_CHAMPIOON,         // Trigger echo-chaos 10 times
        OVERCLOCKED,            // Use 10 overclocks in one run
        FUSION_DISCOVERER,      // Trigger all fusion types
        
        COUNT
    };
    
    struct Achievement {
        ID id;
        const char* name;
        const char* description;
        const char* icon;           // Icon identifier (for UI)
        int points;                 // Achievement points
        bool secret;                // Hidden until unlocked
        
        Achievement() : id(ID::FIRST_BLOOD), name(nullptr), description(nullptr), icon(nullptr), points(0), secret(false) {}
        Achievement(ID i, const char* n, const char* d, const char* ic, int p, bool s = false)
            : id(i), name(n), description(d), icon(ic), points(p), secret(s) {}
    };
    
    struct AchievementProgress {
        uint32_t unlocked[(uint32_t(ID::COUNT) + 31) / 32];  // Bitmask
        int totalPoints;
        int totalAchievements;
        // Lifetime counters (achievements.dat only)
        int kills = 0, railKills = 0, lightningKills = 0, plasmaKills = 0;
        int precisionKills = 0;      // Ghost sniper kills from ambush/cloak
        uint32_t fusionsSeen = 0;    // bit n: a wave with fusion n was cleared
        
        AchievementProgress() : totalPoints(0), totalAchievements(0) {
            memset(unlocked, 0, sizeof(unlocked));
        }
        
        bool isUnlocked(ID id) const {
            int idx = (int)id;
            return (unlocked[idx / 32] & (1 << (idx % 32))) != 0;
        }
        
        void unlock(ID id) {
            int idx = (int)id;
            if (!isUnlocked(id)) {
                unlocked[idx / 32] |= (1 << (idx % 32));
                totalAchievements++;
                totalPoints += getAchievement(id).points;
            }
        }
    };
    
    // Get achievement definition
    static const Achievement& getAchievement(ID id);
    // Shown texts; getAchievement() holds the English ones.
    static const char* nameOf(ID id, bool german);
    static const char* descriptionOf(ID id, bool german);
    static const Achievement& getAchievement(int idx) { return getAchievement((ID)idx); }
    static int getAchievementCount() { return (int)ID::COUNT; }
    
    // Check if achievement is unlocked
    static bool isUnlocked(const AchievementProgress& p, ID id) { return p.isUnlocked(id); }
    
    // Unlock achievement
    static void unlock(AchievementProgress& p, ID id);
    
    // A kill: counts it and checks the kill achievements.
    enum class Weapon { OTHER, RAIL, LIGHTNING, PLASMA, SNIPER };
    struct KillEvent {
        Weapon weapon = Weapon::OTHER;
        bool precision = false;     // Ghost sniper kill from ambush or cloak
        int comboCount = 0;         // score combo after this kill
        int killsInLastSecond = 1;  // this kill included
    };
    static void recordKill(AchievementProgress& p, const KillEvent& e);

    // A cleared wave: checks the wave and run achievements.
    struct WaveEvent {
        int wave = 0;
        float runTimeSec = 0.0f;
        bool tookDamageThisWave = true;
        bool tookDamageThisRun = true;
        int runBossKills = 0;
        int score = 0;
        bool allUpgradesMaxed = false;
        int runWeaponMask = 0;  // bit 0 rail, 1 lightning, 2 plasma kill this run
        int fusion = 0;         // WaveFusion of the cleared wave (0: none)
    };
    static constexpr int FUSION_TYPES = 10;  // WaveFusion 1..10
    static void recordWaveClear(AchievementProgress& p, const WaveEvent& e);

    // Lifetime progress toward a counted achievement (kills, weapon
    // kills, ambush kills, fusions): false for the others.
    static bool progressOf(const AchievementProgress& p, ID id, int& current, int& goal);

    // Check skill achievements
    static void checkSkillAchievements(AchievementProgress& p, int echoCount, int overclockCount);
    
    // Unlocked bits in the savegame (format; load ignores them)
    static void saveProgress(const AchievementProgress& p, FILE* f);
    static bool loadProgress(AchievementProgress& p, FILE* f);
    // achievements.dat: bits and lifetime counters across runs
    static bool saveFile(const AchievementProgress& p, const char* path);
    static bool loadFile(AchievementProgress& p, const char* path);
    
    // Print all achievements
    static void printAchievements();
    static void printProgress(const AchievementProgress& p);
    
    // Get newly unlocked since last check (consumes the list)
    static int consumeNewlyUnlocked(ID* outArray, int maxCount);
    static void clearNewlyUnlocked();

private:
    static Achievement achievements[(int)ID::COUNT];
    static bool initialized;
    static void initAchievements();
    static std::vector<ID> newlyUnlocked_;
};
