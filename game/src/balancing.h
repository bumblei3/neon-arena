// balancing.h - Balancing data for weapons, bots, and waves
#pragma once
#include <cstdlib>
#include <vector>
#include <cmath>

// Shared bot HP curve: Arena and the playtest sim use the same 6%/wave
// growth (tuned for the 50-wave goal; was 10%/wave in the runtime).
inline float botHealthMultiplier(int wave) { return 1.0f + wave * 0.06f; }

// Seconds before a bot's first attack after it appears (wave spawn,
// splitter mini, continued savegame); r01 in [0, 1) spreads them so a
// wave does not fire as one volley. Bots used to start with no cooldown:
// every shooter in range fired on its first frame (45-60 damage in the
// first second of a late wave, one run lost to it). The sim's bots start
// with a full type cooldown (1-2 s), so this also narrows that gap.
constexpr float kFirstAttackMin = 0.5f;
constexpr float kFirstAttackSpread = 1.0f;
inline float firstAttackDelay(float r01) {
    if (r01 < 0.0f) r01 = 0.0f;
    if (r01 > 1.0f) r01 = 1.0f;
    return kFirstAttackMin + kFirstAttackSpread * r01;
}
inline float randomFirstAttackDelay() { return firstAttackDelay((float)(rand() % 1000) / 1000.0f); }

// Bosses get this on top of the shared curve. Runtime spawns
// (bot_spawn_helpers.h) and the playtest sim both read it, so the sim's
// boss waves see the same HP the game spawns. Was 1.5 in the runtime
// only; with the sim on 1.5 the 50-wave run stalls at the wave-45 boss
// (1.25 -> 47, 1.35 -> 43), 1.0 completes it (13 deaths).
constexpr float kBossHealthMult = 1.0f;

// The boss's attack per phase (BotAI::getBossPhase: 1 above 70 % health,
// 2 above 40 %, 3 above 20 %, else 4). bots.cpp fires these; the sim
// turns them into the damage that reaches the player per attack.
//   1: a fan of `bolts` aimed at the player (one hits)
//   2: an aimed double shot
//   3: one aimed shot, faster
//   4: a ring of `bolts` all round (hits if the player is near a ray)
struct BossAttack {
    int bolts;
    float damage;    // per bolt
    float cooldown;  // seconds
};
inline BossAttack bossAttack(int phase) {
    switch (phase) {
        case 1: return {5, 20.0f, 3.0f};
        case 2: return {2, 25.0f, 2.5f};
        case 3: return {1, 20.0f, 1.5f};
        default: return {8, 30.0f, 2.0f};
    }
}
inline int bossPhaseFor(float healthPct) {
    if (healthPct > 0.7f) return 1;
    if (healthPct > 0.4f) return 2;
    if (healthPct > 0.2f) return 3;
    return 4;
}
// Expected damage one boss attack deals at `dist` (the sim's model): the
// fan lands one bolt, the double shot both, the ring a bolt only when
// the player (about a unit across) is near one of its rays.
inline float bossAttackDamage(int phase, float dist) {
    const BossAttack a = bossAttack(phase);
    if (phase == 1) return a.damage;
    if (phase == 2) return a.damage * 2.0f;
    if (phase == 3) return a.damage;
    const float cover = (float)a.bolts * 2.0f / (6.2831853f * std::fmax(dist, 0.5f));
    return a.damage * std::fmin(1.0f, cover);
}

struct WeaponBalance {
    const char* name;
    float damage;
    float fireRate;       // Shots per second
    float range;
    float speed;          // Projectile speed
    int upgradeMax;
    float upgradeMult;    // Damage multiplier per upgrade level
    
    float dps() const { return damage * fireRate; }
    float effectiveDps(int level) const { return damage * (1.0f + upgradeMult * (level - 1)) * fireRate; }
};

struct BotBalance {
    const char* name;
    float baseHealth;
    float healthPerWave;
    float moveSpeed;
    float attackRange;
    float attackDamage;
    float attackCooldown;
    float spawnWeight;    // Relative spawn probability
};

struct WaveBalance {
    int wave;
    int botCount;
    float healthMultiplier;
    float speedMultiplier;
    bool isBoss;
    int bossCount;
    int minionCount;
    int pointsReward;
    int upgradeReward;
};

class BalancingDB {
public:
    static const BalancingDB& get() {
        static BalancingDB instance;
        return instance;
    }
    
    // Weapon data
    const WeaponBalance* getWeapon(const char* name) const;
    const std::vector<WeaponBalance>& getWeapons() const { return weapons; }
    
    // Bot data
    const BotBalance* getBot(const char* name) const;
    const std::vector<BotBalance>& getBots() const { return bots; }
    
    // Wave data (procedural generation based on parameters)
    WaveBalance getWave(int wave) const;
    
    // Balance analysis
    struct BalanceReport {
        float totalDpsP1;        // Total player DPS at wave 1
        float totalDpsP10;       // Total player DPS at wave 10
        float botHealthW1;       // Average bot health wave 1
        float botHealthW10;      // Average bot health wave 10
        float botHealthW20;      // Average bot health wave 20
        float bossHealthW5;      // Boss health wave 5
        float bossHealthW10;     // Boss health wave 10
        float timeToKillW1;      // Seconds to kill avg bot wave 1
        float timeToKillW10;     // Seconds to kill avg bot wave 10
        float survivalScoreW10;  // Estimated survival time at wave 10
        float survivalScoreW20;  // Estimated survival time at wave 20
        float avgSpawnsPerSec;   // Average bot spawn rate
        int recommendedBotCap;   // Recommended bot count limit
    };
    
    BalanceReport analyze() const;
    
    // Difficulty curve
    float getDifficulty(int wave) const;
    float getPlayerPower(int wave, int railgunLvl, int lightningLvl, int plasmaLvl) const;
    
private:
    BalancingDB();
    
    std::vector<WeaponBalance> weapons;
    std::vector<BotBalance> bots;
    
    void initWeapons();
    void initBots();
};
