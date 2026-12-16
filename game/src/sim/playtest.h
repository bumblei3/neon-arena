// playtest.h - Headless playtest simulation
#pragma once
#include "ai/juggernaut.h"
#include "ai/hive.h"
#include "gameplay/balancing.h"
#include "gameplay/wave_config.h"
#include "world/map_arena.h"  // MapBody, NavAgent (header-only use)
#include <string>
#include <vector>

enum class SimLoadout { Arena, Ghost };
class SimMap;

// Per-wave modifier effects consumed by the sim. Built from the
// EnemyModifier flags plus the fusion they form. Standalone modifiers
// (FROST/FRENZY/VAMPIRE/TIMELAPSE) get their documented effects here so
// balance passes can use them outside the fusion waves.
struct ModifierProfile {
    float playerSpeedScale = 1.0f;
    float botSpeedScale = 1.0f;
    float playerDamageScale = 1.0f;
    float botDamageScale = 1.0f;
    float arenaShrinkRate = 0.0f;
    float attackSpeedScale = 1.0f;   // <1 = attacks faster (FRENZY)
    int vampireHealPerHit = 0;       // VAMPIRE: bots heal when hitting
};

class PlaytestSimulator {
public:
    // Per-wave modifier effects (see ModifierProfile). Fusion waves use
    // their table values; standalone FROST/FRENZY/VAMPIRE/TIMELAPSE get
    // their documented effects.
    static ModifierProfile buildModifierProfile(EnemyModifier mods, WaveFusion fusion);

    // Hit probability for one shot of a player with base accuracy
    // `accuracy` (0..1, 1 = the old perfect-aim sim) at distance `dist`.
    // Aimed shots (railgun, plasma, ghost sniper) fall off linearly from
    // full accuracy at <= kAimFalloffStart to kAimFalloffMin of it at
    // kAimFalloffEnd. The lightning gun does not aim (it locks onto bots
    // in range, as in the game) and never rolls. These are model
    // assumptions, calibrated with tools/wave_stats.py.
    static constexpr float kAimFalloffStart = 15.0f;
    static constexpr float kAimFalloffEnd = 50.0f;
    static constexpr float kAimFalloffMin = 0.6f;
    static float hitChance(float accuracy, float dist);

    struct SimulationResult {
        SimLoadout loadout = SimLoadout::Arena;
        int maxWaveReached;
        int totalKills;
        float totalDamageDealt;
        float totalDamageTaken;
        float plasmaDamageDealt;  // subset of totalDamageDealt from plasma fire
        float lightningDamageDealt;  // subset of totalDamageDealt from lightning
        float railgunTime, lightningTime, plasmaTime;  // Arena: seconds each weapon was in hand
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
        float accuracy = 1.0f;   // base aim accuracy the run used (--accuracy)
        float reaction = 0.0f;   // seconds to acquire a new target (--reaction)
        int targetAcquisitions = 0;  // new targets lined up (reaction > 0 only)
        // Map pickups (map runs with items): how many, what they gave.
        int itemCount = 0;          // pickups on the map
        int itemPickups = 0;
        float itemHealth = 0.0f;    // health gained from them
        float itemArmor = 0.0f;     // armor gained
        float armorAbsorbed = 0.0f; // damage the armor took instead of health
        float kiteSpeed = 6.0f;  // u/s the player backs away from a close bot (--kite-speed)
        int shotsFired = 0;      // railgun/lightning/plasma/sniper trigger pulls
        int shotsHit = 0;        // of those, shots that landed
        std::string mapName;     // --arena-map: the OA map the run played; empty = flat arena
        int waveTimeouts = 0;    // waves ended by the 120 s limit with bots left (stuck on a map)
        // The last wave of the unbroken run of waves cleared by killing
        // every bot, before the first timeout (= maxWaveReached when no
        // wave timed out). The honest "how far did it get" on a map where
        // bots can get stuck: a timed-out wave counts as cleared.
        int maxWaveCleanlyCleared = 0;
        struct WaveStat {
            int wave = 0;
            int bots = 0;
            int kills = 0;
            float seconds = 0.0f;
            int deaths = 0;
            float damageTaken = 0.0f;
            bool failed = false;  // the run ended in this wave (last entry only)
            bool timedOut = false;  // 120 s ran out with bots left; counted as cleared
        };
        std::vector<WaveStat> waves;  // one entry per simulated wave, incl. the fatal one
    };

    // kite=false disables the sim's auto-kiting policy (test hook: lets
    // bots close in so modifier attack-speed effects are observable).
    // accuracy < 1 makes shots miss (see hitChance); misses draw from a
    // separate RNG so the spawn sequence is the same at every accuracy.
    // map: play on an OA map (sim_map.h): bots walk the map's graph,
    // walls block sight, shots and the player's kiting. nullptr: the
    // flat arena.
    // reaction > 0: each new target costs that many seconds before the
    // first shot, and the player sticks to a target while it is alive and
    // in sight (see --reaction). 0 = instant nearest-bot aim.
    // items: map runs pick up the map's health and armor (map_items.h);
    // under half health the player walks to the nearest health item
    // (--no-items: off, the old numbers).
    // kiteSpeed: how fast the player backs away from the nearest bot
    // within 25u (--kite-speed). 6 is the old perfect kiting (faster than
    // melee bots, so they never close in); real players turn, aim and
    // strafe, so they give ground much slower than they could run.
    // mimic: a Mimic::Upgrade (mimic.h) the drones copy at full strength in
    // every wave from 5 on (--mimic): the upper bound of the modifier. The
    // game does it in single waves, at the level the player owns.
    static SimulationResult run(int numWaves = 50, int startWave = 1,
                                SimLoadout loadout = SimLoadout::Arena,
                                int maxDeaths = 1, bool modifiers = false,
                                EnemyModifier forcedMods = EnemyModifier::NONE,
                                bool kite = true, float accuracy = 1.0f,
                                const SimMap* map = nullptr,
                                float reaction = 0.0f,
                                float kiteSpeed = 6.0f,
                                bool items = true,
                                int mimic = 0,
                                // spec: the weapon path to buy (weapon_spec.h, 1 or 2; 0 none)
                                int spec = 0);

    static void printReport(const SimulationResult& r);
    
private:
    struct SimBot {
        float health;
        float posX, posZ;
        float moveSpeed;
        float attackCooldown;
        float baseAttackCooldown = 1.0f;  // pre-FRENZY cooldown for attacks
        float attackRange;
        float attackDamage;
        float spawnTime;
        float deathTime;
        bool alive;
        int type; // 0=melee, 1=shooter, 2=tank, 3=flanker, 4=boss, 5=stealth, 6=detector
        int splitters = 0; // >0: spawn this many minis on death (SPLITTER)
        float regenTimer = 0.0f; // >0: regeneration ticks down (REGENERATION)
        float maxHealth = 0;  // capped health (VAMPIRE heal / boss phase-3 cloak)
        float stunTimer = 0;  // Ghost runs only (EMP)
        MapBody body;         // map runs only: feet, gravity
        NavAgent nav;         // map runs only: path along the walkable graph
        int bossKind = 0;     // BossKind (boss_kind.h), type 4 only
        Juggernaut::State jugg;
        Hive::State hive;
        bool hiveDrone = false;
        float droneLife = 0.0f;
        bool juggBlocked = false;  // last step of a charge was stopped by a wall or the edge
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
