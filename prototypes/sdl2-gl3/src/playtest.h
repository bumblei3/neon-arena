// playtest.h - Headless playtest simulation
#pragma once
#include "balancing.h"
#include <vector>

enum class SimLoadout { Arena, Ghost };

class PlaytestSimulator {
public:
    struct SimulationResult {
        SimLoadout loadout = SimLoadout::Arena;
        int maxWaveReached;
        int totalKills;
        float totalDamageDealt;
        float totalDamageTaken;
        float plasmaDamageDealt;  // subset of totalDamageDealt from plasma fire
        float gameTimeSeconds;
        int railgunLevel;
        int lightningLevel;
        int plasmaLevel;
        int healthLevel;
        int upgradePointsEarned;
        int upgradePointsSpent;
        int deaths;
        int revives;
        int bossKills[10];  // Boss kills per 5-wave interval
        float avgBotAliveTime;
        float dpsEfficiency;  // damage dealt / damage possible
        float ghostDamageDealt;  // ghost-kit damage subset (sniper+nuke; Ghost runs only, 0 in Arena)
        int ghostCloakUses;      // activateCloak count (Ghost runs only)
        int ghostComboPeak;      // max kill-chain length reached (Ghost runs only)
        int ghostEmpUses;        // EMP activations (Ghost runs only)
        int ghostNukeUses;       // nuke activations (Ghost runs only; paint may be cancelled)
        struct WaveStat {
            int wave = 0;
            int bots = 0;
            int kills = 0;
            float seconds = 0.0f;
            int deaths = 0;
            float damageTaken = 0.0f;
        };
        std::vector<WaveStat> waves;  // one entry per simulated wave
    };

    static SimulationResult run(int numWaves = 50, int startWave = 1,
                                SimLoadout loadout = SimLoadout::Arena,
                                int maxDeaths = 3, bool modifiers = false);
    
    static void printReport(const SimulationResult& r);
    
private:
    struct SimBot {
        float health;
        float posX, posZ;
        float moveSpeed;
        float attackCooldown;
        float attackRange;
        float attackDamage;
        float spawnTime;
        float deathTime;
        bool alive;
        int type; // 0=melee, 1=shooter, 2=tank, 3=flanker, 4=boss, 5=stealth, 6=detector
        int splitters = 0; // >0: spawn this many minis on death (SPLITTER)
        float regenTimer = 0.0f; // >0: regeneration ticks down (REGENERATION)
        float maxHealth = 0;  // Ghost runs only (boss phase-3 cloak ignore)
        float stunTimer = 0;  // Ghost runs only (EMP)
    };
    
    struct SimPlayer {
        float health = 100;
        float maxHealth = 100;
        float posX = 0, posZ = 0;
        float railgunCooldown = 0;
        float lightningCooldown = 0;
        float plasmaCooldown = 0;
        bool alive = true;
        // Ghost-kit state (only ticked/consumed in Ghost runs)
        float ghostCooldown = 0;
        float ghostEnergy = 0;
        float cloakTimer = 0;
        float cloakCooldown = 0;
        float ambushTimer = 0;
        float comboTimer = 0;
        int comboCount = 0;
        float empCooldown = 0;
        float nukeCooldown = 0;
        float nukePaintTimer = 0;
        float nukeInboundTimer = 0;
        float detectorSwarmTimer = 0;
        float nukeX = 0, nukeZ = 0;
    };
};
