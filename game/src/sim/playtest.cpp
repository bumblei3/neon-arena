#include "gameplay/mimic.h"
#include "gameplay/weapon_spec.h"
#include "sim/playtest.h"
#include "world/map_items.h"
#include "gameplay/arena_weapons.h"
#include "gameplay/ghost_rules.h"
#include "gameplay/wave_config.h"
#include "world/sim_map.h"
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <vector>
#include <random>

// Builds the per-wave effect profile from the raw modifier flags and
// the fusion they form. Fusion waves use their table values; the four
// modifiers whose effects are not in the table (FROST/FRENZY/VAMPIRE/
// TIMELAPSE) are filled in here so standalone waves behave like the
// documented wave_config semantics.
ModifierProfile PlaytestSimulator::buildModifierProfile(EnemyModifier mods,
                                                        WaveFusion fusion) {
    ModifierProfile p;
    p.botSpeedScale = FusionBotSpeedScale(fusion);
    p.playerDamageScale = FusionPlayerDamageScale(fusion);
    p.botDamageScale = FusionBotDamageScale(fusion);
    p.playerSpeedScale = FusionPlayerSpeedScale(fusion);
    p.arenaShrinkRate = FusionArenaShrinkRate(fusion);

    const bool frost = (mods & EnemyModifier::FROST) != 0;
    const bool frenzy = (mods & EnemyModifier::FRENZY) != 0;
    const bool vampire = (mods & EnemyModifier::VAMPIRE) != 0;
    const bool timelapse = (mods & EnemyModifier::TIMELAPSE) != 0;

    // FROST: player slowed for the wave. Fusion waves carry it in their
    // table (ETERNAL_WINTER/PERMAFROST/FRENZY_FROST); standalone FROST
    // uses the baseline 0.7.
    if (frost && fusion == WaveFusion::NONE)
        p.playerSpeedScale = fminf(p.playerSpeedScale, 0.7f);
    // TIMELAPSE: arena shrinks over the wave. TIMESHIFT's table leaves
    // the shrink at 0 (it only describes the speed acceleration), so
    // fall back to the standalone 0.3 u/s; BULLET_HELL's 0.5 stays.
    if (timelapse)
        p.arenaShrinkRate = fmaxf(p.arenaShrinkRate, 0.3f);
    // FRENZY: bots attack faster (cooldown x0.75). The fusion table has
    // no attack-speed entry, so every frenzy wave gets it.
    if (frenzy)
        p.attackSpeedScale = 0.75f;
    // VAMPIRE: bots heal 2 HP when they hit the player (capped at max
    // health). BLOOD_MOON/LEECH_SWARM include VAMPIRE and get it too.
    if (vampire)
        p.vampireHealPerHit = 2;
    return p;
}

float PlaytestSimulator::hitChance(float accuracy, float dist) {
    float a = std::clamp(accuracy, 0.0f, 1.0f);
    if (a >= 1.0f) return 1.0f;
    float t = std::clamp((dist - kAimFalloffStart) / (kAimFalloffEnd - kAimFalloffStart),
                         0.0f, 1.0f);
    return a * (1.0f - (1.0f - kAimFalloffMin) * t);
}

PlaytestSimulator::SimulationResult PlaytestSimulator::run(int numWaves, int startWave,
                                                            SimLoadout loadout,
                                                            int maxDeaths,
                                                            bool modifiers,
                                                            EnemyModifier forcedMods,
                                                            bool kite,
                                                            float accuracy,
                                                            const SimMap* map,
                                                            float reaction,
                                                            float kiteSpeed,
                                                            bool useItems,
                                                            int mimic, int spec) {
    const bool ghost = (loadout == SimLoadout::Ghost);
    accuracy = std::clamp(accuracy, 0.0f, 1.0f);
    // Fixed seed: --playtest numbers must be reproducible run-to-run so
    // balance passes can attribute changes to the knob they turned.
    // NEON_SIM_SEED=n picks another fixed seed (a map run is chaotic: one
    // seed's max wave is noise, several seeds' sum is not).
    const char* seedEnv = std::getenv("NEON_SIM_SEED");
    const unsigned seed = seedEnv ? (unsigned)std::strtoul(seedEnv, nullptr, 10) : 0u;
    std::srand(12345u + seed);
    SimulationResult result = {};
    result.loadout = loadout;
    result.accuracy = accuracy;
    reaction = std::max(0.0f, reaction);
    result.reaction = reaction;
    kiteSpeed = std::max(0.0f, kiteSpeed);
    result.kiteSpeed = kiteSpeed;
    // Aim rolls use their own fixed-seed RNG: the spawn sequence (rand())
    // stays identical across accuracies, and accuracy 1 never rolls, so
    // the perfect-aim numbers are unchanged.
    std::mt19937 aimRng(777u + seed);
    auto shotHits = [&](float dist) {
        result.shotsFired++;
        float p = hitChance(accuracy, dist);
        bool hit = p >= 1.0f ||
                   std::uniform_real_distribution<float>(0.0f, 1.0f)(aimRng) < p;
        if (hit) result.shotsHit++;
        return hit;
    };
    result.maxWaveReached = startWave - 1;
    result.maxWaveCleanlyCleared = startWave - 1;
    result.healthLevel = 1;
    // Weapons start at level 1 like the game (they started at 0 here:
    // weaker railgun, shorter lightning range than the real first wave).
    result.railgunLevel = result.lightningLevel = result.plasmaLevel = 1;
    int purchases = 0;
    
    const BalancingDB& db = BalancingDB::get();
    
    SimPlayer player;
    player.ghostEnergy = GhostRules::ENERGY_START;  // Ghost runs only; Arena ignores it
    float lastKnownX = 0.0f, lastKnownZ = 0.0f;      // Ghost cloak hunt target (see bot update)
    std::vector<SimBot> bots;
    std::vector<SimBot> pendingSplitters;
    // Target acquisition (--reaction): bots are only ever appended to
    // `bots`, so an index names the same bot for the whole run.
    constexpr size_t kNoAim = static_cast<size_t>(-1);
    size_t aimIdx = kNoAim;
    float aimTimer = 0.0f;
    // A bot out of sight for a moment (behind a door frame, a pillar, the
    // edge of a stair) is still the one being aimed at: back in sight
    // within kAimMemory it costs no new reaction time. Without this a bot
    // flickering in and out of sight cost the full reaction each time: on
    // ps9ctf 67 new aims in one wave, 2.6 s of 47 s aimed, timeout.
    constexpr float kAimMemory = 1.0f;
    float aimLostT = 0.0f;
    float unseenT = 0.0f;  // seconds without a bot in sight
    
    float gameTime = 0;
    float deathTimer = 0.0f; // revive delay accumulator (not static: per-run)
    float dt = 1.0f / 60.0f; // 60 FPS simulation

    // Map runs (sim_map.h): the player starts on a spawn point and walks
    // the map with collision; sight lines decide who can shoot whom.
    // Without a map every bot is visible and nothing blocks a shot, so the
    // flat-arena numbers are unchanged.
    MapBody playerBody;
    float liquidHurtT = 0.0f;  // seconds to the next lava/slime hurt
    NavAgent playerNav;  // map runs: the player hunts bots it cannot see
    if (map) {
        result.mapName = map->name();
        playerBody.feet = map->playerStart() + Vec3(0, 0.5f, 0);
        map->walkPlayer(playerBody, 0.0f, 0.0f, dt);  // settle on the floor
        player.posX = playerBody.feet.x;
        player.posZ = playerBody.feet.z;
    }
    // Map pickups: this run's copy with respawn clocks, and armor.
    std::vector<MapItems::Item> items;
    if (map && useItems) items = map->items();
    std::vector<char> itemOutOfReach(items.size(), 0);  // the graph does not get there
    result.itemCount = (int)items.size();
    float armor = 0.0f;
    auto canSee = [&](const SimBot& b) {
        if (!map) return true;
        return map->clearLine(Vec3(player.posX, playerBody.feet.y + SIM_PLAYER_EYE, player.posZ),
                              Vec3(b.posX, b.body.feet.y + SIM_BOT_CENTER, b.posZ));
    };
    int wave = startWave;
    int upgradePoints = 0;
    const int specPath = spec == 1 || spec == 2 ? spec : 0;
    int specLevel = 0;
    int kills = 0;
    float totalDamageDealt = 0;
    float totalDamageTaken = 0;
    // A hit outside the normal bot attack (the Juggernaut's charge), on
    // the same path as notifyPlayerHit: armor first.
    auto hurtPlayer = [&](float dmg) {
        const float hit = MapItems::absorb(armor, dmg);
        result.armorAbsorbed += dmg - hit;
        player.health -= hit;
        totalDamageTaken += hit;
        if (player.health <= 0) {
            player.alive = false;
            result.deaths++;
        }
    };
    // A boss moving by its own velocity (Juggernaut charge, Hive orbit);
    // notes when a charge is stopped short (a wall, the arena edge).
    auto moveBossBy = [&](SimBot& b, float vx, float vz) {
        const float want = std::sqrt(vx * vx + vz * vz) * dt;
        const float bx = b.posX, bz = b.posZ;
        if (want < 1e-5f) return;
        if (map) {
            const float k = 0.5f / (want / dt);
            map->walkBot(b.body, b.nav, b.body.feet + Vec3(vx * k, 0, vz * k), want / dt, dt);
            b.posX = b.body.feet.x;
            b.posZ = b.body.feet.z;
        } else {
            b.posX = fmaxf(-44.0f, fminf(44.0f, b.posX + vx * dt));
            b.posZ = fmaxf(-44.0f, fminf(44.0f, b.posZ + vz * dt));
        }
        const float mx = b.posX - bx, mz = b.posZ - bz;
        b.juggBlocked = std::sqrt(mx * mx + mz * mz) < 0.4f * want;
    };
    auto simJuggBlocked = [](const SimBot& b) { return b.juggBlocked; };
    
    // Weapon stats from DB
    // Arena weapon numbers: arena_weapons.h (shared with the game).
    
    // Bot stats
    auto* meleeBot = db.getBot("Melee");
    auto* shooterBot = db.getBot("Shooter");
    auto* tankBot = db.getBot("Tank");
    auto* flankerBot = db.getBot("Flanker");
    auto* bossBot = db.getBot("Boss");
    
    int totalBotDeathTime = 0;
    int totalBotKillCount = 0;

    // Modifier spawns/splits are active when --modifiers is set or when a
    // modifier profile is forced (tests/CLI).
    const bool modsActive = modifiers || forcedMods != EnemyModifier::NONE;
    float currentBotDamageScale = 1.0f;
    bool hiveDied = false;
    // Damage the player deals to a bot: doubled on a stunned Juggernaut.
    auto bossTakes = [](const SimBot& b) {
        return (b.type == 4 && b.bossKind == (int)BossKind::JUGGERNAUT) ? Juggernaut::damageTakenScale(b.jugg) : 1.0f;
    };

    // Single kill path for railgun/lightning/plasma so kill accounting
    // (alive-time, boss intervals) cannot drift between weapons.
    WaveFusion waveFusion = WaveFusion::NONE;  // set per wave below
    auto killBot = [&](SimBot& b) {
        b.alive = false;
        if (waveFusion == WaveFusion::BLOOD_MOON && player.alive)
            player.health = std::min(player.maxHealth, player.health + (float)BLOOD_MOON_HEAL);
        b.deathTime = gameTime;
        kills++;
        totalBotDeathTime += (int)(gameTime - b.spawnTime);
        totalBotKillCount++;
        if (b.type == 4) {
            int idx = (wave - 1) / 5;
            if (idx >= 0 && idx < 10) result.bossKills[idx]++;
            if (b.bossKind == (int)BossKind::HIVE) hiveDied = true;  // its drones die next frame
        }
        if (modsActive && b.splitters > 0) {
            // SPLITTER: on death the game spawns `splitters` mini-bots
            // (specials.cpp: 30 + wave*3 HP, 1.3x speed, splitters-1).
            // Collect them and append after the fire loop so the
            // iteration below cannot be invalidated.
            for (int s = 0; s < b.splitters; s++) {
                SimBot mini;
                mini.type = 0;
                mini.posX = b.posX + (s == 0 ? -2.0f : 2.0f);
                mini.posZ = b.posZ;
                mini.body.feet = Vec3(mini.posX, b.body.feet.y + 0.5f, mini.posZ);  // map runs
                mini.moveSpeed = b.moveSpeed * 1.3f;
                mini.health = 30.0f + wave * 3.0f;
                mini.maxHealth = mini.health;
                mini.attackCooldown = meleeBot->attackCooldown;
                mini.baseAttackCooldown = meleeBot->attackCooldown;
                mini.attackRange = meleeBot->attackRange;
                mini.attackDamage = meleeBot->attackDamage * currentBotDamageScale;
                mini.spawnTime = gameTime;
                mini.alive = true;
                mini.splitters = b.splitters - 1;
                pendingSplitters.push_back(mini);
            }
        }
    };

    while (wave <= numWaves && result.deaths < maxDeaths) {
        auto waveCfg = db.getWave(wave);
        if (ghost) {
            // Ghost kit: keep the original 10%/wave HP curve. The Arena
            // curve was tuned to 6%/wave for the 50-wave goal; the ghost
            // has fixed sniper damage and needs the HP pressure for its
            // EMP/nuke loop, so its difficulty stays on the old curve.
            waveCfg.healthMultiplier = 1.0f + wave * 0.1f;
        }
        const EnemyModifier waveMods = forcedMods != EnemyModifier::NONE
                                          ? forcedMods
                                          : (modifiers ? generateWaveConfig(wave).modifiers
                                                       : EnemyModifier::NONE);
        const WaveFusion fusion = detectFusion(waveMods);
        waveFusion = fusion;
        const ModifierProfile profile = buildModifierProfile(waveMods, fusion);
        // Same early-wave ramp as the game (bots.cpp, game.cpp).
        currentBotDamageScale = profile.botDamageScale * EarlyWaveBotDamageScale(wave);
        const float playerDmgScale = profile.playerDamageScale;
        const float botSpeedScale = profile.botSpeedScale;
        const float playerSpeedScale = profile.playerSpeedScale;
        const float shrinkRate = profile.arenaShrinkRate;
        int botsToSpawn = waveCfg.botCount;
        if (!waveCfg.isBoss && (waveMods & EnemyModifier::SPLITTER)) botsToSpawn = std::min(botsToSpawn, kSplitterWaveBots);
        float waveStartTime = gameTime;
        const int waveKills = kills;
        const int waveDeaths = result.deaths;
        const float waveDamageTaken = totalDamageTaken;
        
        // Spawn initial bots
        for (int i = 0; i < botsToSpawn; i++) {
            SimBot bot;
            float angle = (float)i / botsToSpawn * 6.28318f;
            float radius = 50.0f;
            bot.posX = cosf(angle) * radius;
            bot.posZ = sinf(angle) * radius;
            if (map) {  // the game's map spawns: farthest from the player
                Vec3 s = map->botStart(playerBody.feet, i);
                bot.posX = s.x;
                bot.posZ = s.z;
                bot.body.feet = s + Vec3(0, 0.5f, 0);
            }
            bot.alive = true;
            bot.spawnTime = gameTime;
            
            // Choose bot type
            float r = (float)rand() / RAND_MAX;
            if (ghost) {
                // Mirror wave_system.cpp spawn priorities (boss-wave and
                // normal-wave functions). Note the normal-wave detector
                // branch (i==1) is shadowed by the shooter rule there
                // (i%3==1 fires first at wave>=4) — kept in the same
                // order here. Type 5/6 stat formulas mirror
                // bot_spawn_helpers.h cases 5/6, scaled by the sim's
                // waveCfg multipliers like every other sim type.
                if (waveCfg.isBoss && i == 0) {
                    bot.type = 4;
                    bot.health = (bossBot->baseHealth + bossBot->healthPerWave * wave) * waveCfg.healthMultiplier * kBossHealthMult;
                    bot.moveSpeed = bossBot->moveSpeed * waveCfg.speedMultiplier;
                    bot.attackCooldown = bossBot->attackCooldown;
                    bot.attackRange = bossBot->attackRange;
                    bot.attackDamage = bossBot->attackDamage;
                } else if (waveCfg.isBoss && wave >= GhostRules::DETECTOR_WAVE && i == 1) {
                    bot.type = 6;
                    bot.health = (shooterBot->baseHealth + shooterBot->healthPerWave * wave) * waveCfg.healthMultiplier;
                    bot.moveSpeed = shooterBot->moveSpeed * 0.85f * waveCfg.speedMultiplier;
                    bot.attackCooldown = shooterBot->attackCooldown;
                    bot.attackRange = shooterBot->attackRange;
                    bot.attackDamage = shooterBot->attackDamage;
                } else if (waveCfg.isBoss) {
                    bot.type = 0;
                    bot.health = (meleeBot->baseHealth + meleeBot->healthPerWave * wave) * waveCfg.healthMultiplier;
                    bot.moveSpeed = meleeBot->moveSpeed * waveCfg.speedMultiplier;
                    bot.attackCooldown = meleeBot->attackCooldown;
                    bot.attackRange = meleeBot->attackRange;
                    bot.attackDamage = meleeBot->attackDamage;
                } else if (wave >= 3 && i == 0) {
                    bot.type = 2;
                    bot.health = (tankBot->baseHealth + tankBot->healthPerWave * wave) * waveCfg.healthMultiplier;
                    bot.moveSpeed = tankBot->moveSpeed * waveCfg.speedMultiplier;
                    bot.attackCooldown = tankBot->attackCooldown;
                    bot.attackRange = tankBot->attackRange;
                    bot.attackDamage = tankBot->attackDamage;
                } else if (wave >= 2 && i == botsToSpawn - 1) {
                    bot.type = 3;
                    bot.health = (flankerBot->baseHealth + flankerBot->healthPerWave * wave) * waveCfg.healthMultiplier;
                    bot.moveSpeed = flankerBot->moveSpeed * waveCfg.speedMultiplier;
                    bot.attackCooldown = flankerBot->attackCooldown;
                    bot.attackRange = flankerBot->attackRange;
                    bot.attackDamage = flankerBot->attackDamage;
                } else if (wave >= 4 && i % 3 == 1) {
                    bot.type = 1;
                    bot.health = (shooterBot->baseHealth + shooterBot->healthPerWave * wave) * waveCfg.healthMultiplier;
                    bot.moveSpeed = shooterBot->moveSpeed * waveCfg.speedMultiplier;
                    bot.attackCooldown = shooterBot->attackCooldown;
                    bot.attackRange = shooterBot->attackRange;
                    bot.attackDamage = shooterBot->attackDamage;
                } else if (wave >= GhostRules::DETECTOR_WAVE && i == 1) {
                    bot.type = 6;
                    bot.health = (shooterBot->baseHealth + shooterBot->healthPerWave * wave) * waveCfg.healthMultiplier;
                    bot.moveSpeed = shooterBot->moveSpeed * 0.85f * waveCfg.speedMultiplier;
                    bot.attackCooldown = shooterBot->attackCooldown;
                    bot.attackRange = shooterBot->attackRange;
                    bot.attackDamage = shooterBot->attackDamage;
                } else if (wave >= 6 && i % 5 == 2) {
                    // Stealth: helper gives flanker*1.4 speed, the normal-wave
                    // spawner multiplies by another 1.2 — mirror both.
                    bot.type = 5;
                    bot.health = (flankerBot->baseHealth * 0.6f + flankerBot->healthPerWave * wave * 0.8f) * waveCfg.healthMultiplier;
                    bot.moveSpeed = flankerBot->moveSpeed * 1.4f * 1.2f * waveCfg.speedMultiplier;
                    bot.attackCooldown = flankerBot->attackCooldown;
                    bot.attackRange = flankerBot->attackRange;
                    bot.attackDamage = flankerBot->attackDamage;
                } else {
                    bot.type = 0;
                    bot.health = (meleeBot->baseHealth + meleeBot->healthPerWave * wave) * waveCfg.healthMultiplier;
                    bot.moveSpeed = meleeBot->moveSpeed * waveCfg.speedMultiplier;
                    bot.attackCooldown = meleeBot->attackCooldown;
                    bot.attackRange = meleeBot->attackRange;
                    bot.attackDamage = meleeBot->attackDamage;
                }
                bot.maxHealth = bot.health;
            } else if (waveCfg.isBoss && i == 0) {
                // Boss
                bot.type = 4;
                bot.health = (bossBot->baseHealth + bossBot->healthPerWave * wave) * waveCfg.healthMultiplier * kBossHealthMult;
                bot.moveSpeed = bossBot->moveSpeed * waveCfg.speedMultiplier;
                bot.attackCooldown = bossBot->attackCooldown;
                bot.attackRange = bossBot->attackRange;
                bot.attackDamage = bossBot->attackDamage;
            } else if (r < 0.35f) {
                // Melee
                bot.type = 0;
                bot.health = (meleeBot->baseHealth + meleeBot->healthPerWave * wave) * waveCfg.healthMultiplier;
                bot.moveSpeed = meleeBot->moveSpeed * waveCfg.speedMultiplier;
                bot.attackCooldown = meleeBot->attackCooldown;
                bot.attackRange = meleeBot->attackRange;
                bot.attackDamage = meleeBot->attackDamage;
            } else if (r < 0.55f) {
                // Shooter
                bot.type = 1;
                bot.health = (shooterBot->baseHealth + shooterBot->healthPerWave * wave) * waveCfg.healthMultiplier;
                bot.moveSpeed = shooterBot->moveSpeed * waveCfg.speedMultiplier;
                bot.attackCooldown = shooterBot->attackCooldown;
                bot.attackRange = shooterBot->attackRange;
                bot.attackDamage = shooterBot->attackDamage;
            } else if (r < 0.75f) {
                // Tank
                bot.type = 2;
                bot.health = (tankBot->baseHealth + tankBot->healthPerWave * wave) * waveCfg.healthMultiplier;
                bot.moveSpeed = tankBot->moveSpeed * waveCfg.speedMultiplier;
                bot.attackCooldown = tankBot->attackCooldown;
                bot.attackRange = tankBot->attackRange;
                bot.attackDamage = tankBot->attackDamage;
            } else {
                // Flanker
                bot.type = 3;
                bot.health = (flankerBot->baseHealth + flankerBot->healthPerWave * wave) * waveCfg.healthMultiplier;
                bot.moveSpeed = flankerBot->moveSpeed * waveCfg.speedMultiplier;
                bot.attackCooldown = flankerBot->attackCooldown;
                bot.attackRange = flankerBot->attackRange;
                bot.attackDamage = flankerBot->attackDamage;
            }
            
            if (waveMods != EnemyModifier::NONE) {
                if (waveMods & EnemyModifier::SPEED_BOOST) bot.moveSpeed *= 1.2f;
                if (waveMods & EnemyModifier::SHIELD) {
                    bot.health += 50.0f;
                    bot.maxHealth = std::max(bot.maxHealth, bot.health);
                }
                if (waveMods & EnemyModifier::REGENERATION) bot.regenTimer = 1.0f;
                if (waveMods & EnemyModifier::SPLITTER) bot.splitters = 2;
            }
            bot.attackDamage *= currentBotDamageScale;
            if (mimic != Mimic::NONE && wave >= 5 && bot.type != 4) {
                const float copy = Mimic::scale(mimic, ArenaWeapons::UPGRADE_MAX_LEVEL);
                if (mimic == Mimic::DAMAGE) bot.attackDamage *= copy;
                if (mimic == Mimic::RANGE) bot.attackRange *= copy;
                if (mimic == Mimic::HEALTH) bot.health *= copy;
                if (mimic == Mimic::SPEED) bot.moveSpeed *= copy;
            }
            if (bot.type == 4) {  // boss waves take turns, as in wave_system.cpp
                bot.bossKind = (int)bossKindForWave(wave);
                if (bot.bossKind == (int)BossKind::HIVE) bot.health *= Hive::kHealthScale;
            }
            bot.maxHealth = std::max(bot.maxHealth, bot.health);
            bot.baseAttackCooldown = bot.attackCooldown;
            bot.moveSpeed *= botSpeedScale;
            bots.push_back(bot);
        }
        
        // Simulate wave
        bool waveComplete = false;
        while (!waveComplete && gameTime - waveStartTime < 120.0f) {
            gameTime += dt;

            // Map doors and lifts move first, as in the game, and take
            // the bodies they carry or push along.
            if (map) {
                std::vector<MapBody*> mb{&playerBody};
                std::vector<SimBot*> owners;
                for (auto& b : bots)
                    if (b.alive && b.body.placed) { mb.push_back(&b.body); owners.push_back(&b); }
                map->stepMovers(dt, mb);
                player.posX = playerBody.feet.x;
                player.posZ = playerBody.feet.z;
                for (SimBot* b : owners) { b->posX = b->body.feet.x; b->posZ = b->body.feet.z; }
            }

            // Fusion arena shrink: the play area (and the player's
            // clamp radius) shrinks over the wave, as in game.cpp.
            const float arenaShrink = shrinkRate * (gameTime - waveStartTime);
            const float playerLimit = fmaxf(15.0f, 45.0f - arenaShrink);
            
            // Hive boss (hive.h): its drones die with it.
            int hiveDrones = 0;
            for (auto& b : bots) {
                if (!b.alive || !b.hiveDrone) continue;
                b.droneLife -= dt;
                if (hiveDied || b.droneLife <= 0.0f) { b.alive = false; b.deathTime = gameTime; }
                else hiveDrones++;
            }
            hiveDied = false;

            // Update bots
            for (auto& bot : bots) {
                if (!bot.alive) continue;

                if (bot.regenTimer > 0.0f) {
                    bot.health += dt;
                    bot.regenTimer -= dt;
                }
                if (bot.health < bot.maxHealth && (waveMods & EnemyModifier::REGENERATION) && bot.type != 4)
                    bot.health = std::min(bot.maxHealth, bot.health + bot.maxHealth * FusionBotRegenShare(fusion) * dt);

                // Move toward player. Ghost cloak: bots hunt the last-known
                // position instead (GhostRules::huntPosition semantics);
                // in Arena runs hunt == player pos, so this path is
                // numerically identical to the pre-Ghost sim.
                // EMP stun: stunned bots neither move nor attack
                // (BotAI::State::STUNNED skips the bot update in bots.cpp)
                if (ghost && bot.stunTimer > 0.0f) {
                    bot.stunTimer -= dt;
                    continue;
                }

                float huntX = player.posX, huntZ = player.posZ;
                if (ghost && player.cloakTimer > 0.0f && player.detectorSwarmTimer <= 0.0f) {
                    // Detector bots and phase-3+ bosses (health <= 40%,
                    // BotAI::getBossPhase) ignore cloak entirely
                    bool hide = bot.type != 6 &&
                                !(bot.type == 4 && bot.maxHealth > 0.0f &&
                                  bot.health / bot.maxHealth <= 0.4f);
                    if (hide) {
                        huntX = lastKnownX;
                        huntZ = lastKnownZ;
                    }
                }
                // Nuke inbound: bots evade the epicenter at 1.6x speed
                float moveX = huntX, moveZ = huntZ, moveSpeed = bot.moveSpeed;
                if (ghost && player.nukeInboundTimer > 0.0f) {
                    GhostRules::HuntPos ev = GhostRules::evadeTarget(
                        bot.posX, bot.posZ, player.nukeX, player.nukeZ);
                    moveX = ev.x;
                    moveZ = ev.z;
                    moveSpeed = bot.moveSpeed * 1.6f;
                }
                float dx = moveX - bot.posX;
                float dz = moveZ - bot.posZ;
                float dist = std::sqrt(dx * dx + dz * dz);
                float playerDist = std::sqrt((player.posX - bot.posX) * (player.posX - bot.posX) +
                                             (player.posZ - bot.posZ) * (player.posZ - bot.posZ));

                // Juggernaut and Hive take over movement (juggernaut.h,
                // hive.h; the same state machines the game runs).
                const bool jugg = bot.type == 4 && bot.bossKind == (int)BossKind::JUGGERNAUT;
                const bool hive = bot.type == 4 && bot.bossKind == (int)BossKind::HIVE;  // never shoots
                bool bossMoved = false;
                if (jugg) {
                    const float bx = bot.posX, bz = bot.posZ;
                    const bool blocked = bot.jugg.phase == Juggernaut::Phase::CHARGE && simJuggBlocked(bot);
                    Juggernaut::Step js = Juggernaut::update(bot.jugg, dt, bx, bz, huntX, huntZ, blocked);
                    if (js.hitPlayer && player.alive && playerDist <= Juggernaut::kHitRadius + 0.5f)
                        hurtPlayer(Juggernaut::kChargeDamage * currentBotDamageScale);
                    if (js.overrideMove) {
                        moveBossBy(bot, js.vx, js.vz);
                        bossMoved = true;
                    }
                } else if (hive && !Hive::spent(bot.hive)) {
                    Hive::Step hs = Hive::update(bot.hive, dt, bot.posX, bot.posZ, huntX, huntZ,
                                                 hiveDrones, Hive::kMaxDrones);
                    for (int k = 0; k < hs.summon; k++) {
                        SimBot d;
                        d.type = 3;
                        d.hiveDrone = true;
                        d.droneLife = Hive::kDroneLife;
                        d.posX = bot.posX + (map ? 0.0f : (k ? 2.0f : -2.0f));
                        d.posZ = bot.posZ;
                        d.body.feet = Vec3(d.posX, bot.body.feet.y + 0.5f, d.posZ);
                        d.health = (flankerBot->baseHealth + flankerBot->healthPerWave * wave) *
                                   waveCfg.healthMultiplier * Hive::kDroneHealthScale;
                        d.maxHealth = d.health;
                        d.moveSpeed = flankerBot->moveSpeed * waveCfg.speedMultiplier * botSpeedScale;
                        d.attackCooldown = 0.8f;
                        d.baseAttackCooldown = flankerBot->attackCooldown;
                        d.attackRange = flankerBot->attackRange;
                        d.attackDamage = flankerBot->attackDamage * currentBotDamageScale * Hive::kDroneDamageScale;
                        d.spawnTime = gameTime;
                        d.alive = true;
                        pendingSplitters.push_back(d);
                        hiveDrones++;
                    }
                    moveBossBy(bot, hs.vx, hs.vz);
                    bossMoved = true;
                }

                if (bossMoved) {
                    // moved above
                } else if (map) {
                    // Along the map's walkable graph, on the player's
                    // floor (evading a nuke: on the bot's own floor).
                    const bool evading = ghost && player.nukeInboundTimer > 0.0f;
                    const float goalY = evading ? bot.body.feet.y : playerBody.feet.y;
                    map->walkBot(bot.body, bot.nav, Vec3(moveX, goalY, moveZ), moveSpeed, dt);
                    bot.posX = bot.body.feet.x;
                    bot.posZ = bot.body.feet.z;
                } else if (dist > 0.1f) {
                    bot.posX += (dx / dist) * moveSpeed * dt;
                    bot.posZ += (dz / dist) * moveSpeed * dt;
                }

                // Detector reveal + cloak proximity break. Sim bots have
                // no yaw, so the detector cone is approximated by range
                // only (DETECTOR_RANGE); proximity uses the real 2m rule.
                if (ghost && player.cloakTimer > 0.0f) {
                    bool reveal = GhostRules::cloakBreaksOnProximity(playerDist);
                    bool byDetector = bot.type == 6 && playerDist < GhostRules::DETECTOR_RANGE;
                    if (reveal || byDetector) {
                        player.cloakTimer = 0.0f;
                        player.ambushTimer = GhostRules::AMBUSH_WINDOW;
                        lastKnownX = player.posX;
                        lastKnownZ = player.posZ;
                        if (byDetector) player.detectorSwarmTimer = GhostRules::DETECTOR_SWARM;
                    }
                }

                // Attack player (dead players cannot be hit again). A hit
                // needs the bot at both its hunt target and the real
                // player, so cloaking still protects a player who moved
                // away, but not one standing at the last-known spot.
                if (player.alive && dist < bot.attackRange && playerDist < bot.attackRange &&
                    !jugg && !hive &&  // they charge / summon instead of shooting
                    canSee(bot)) {  // map walls stop bot shots too
                    bot.attackCooldown -= dt;
                    if (bot.attackCooldown <= 0.0f) {
                        // The boss attacks by phase as in bots.cpp (it hit
                        // for 25 every second here, ~2x the game's boss).
                        float dmg = bot.attackDamage;
                        float cd = bot.baseAttackCooldown;
                        if (bot.type == 4 && bot.maxHealth > 0.0f) {
                            const int phase = bossPhaseFor(bot.health / bot.maxHealth);
                            dmg = bossAttackDamage(phase, playerDist) * currentBotDamageScale;
                            cd = bossAttack(phase).cooldown;
                        }
                        const float hit = MapItems::absorb(armor, dmg);  // as notifyPlayerHit
                        result.armorAbsorbed += dmg - hit;
                        player.health -= hit;
                        totalDamageTaken += hit;
                        if (profile.vampireHealPerHit > 0) {
                            bot.health += profile.vampireHealPerHit;
                            if (bot.health > bot.maxHealth) bot.health = bot.maxHealth;
                        }
                        if (fusion == WaveFusion::LEECH_SWARM)
                            bot.health = std::min(bot.maxHealth, bot.health + bot.maxHealth * LEECH_HEAL);
                        if (ghost && player.nukePaintTimer > 0.0f)
                            player.nukePaintTimer = 0.0f;  // notifyPlayerHit cancels paint
                        // Each type's own cadence as in bots.cpp (shooters
                        // every 2 s; all bots hit every 1 s here before).
                        // FRENZY: faster attack cycle (x0.75).
                        bot.attackCooldown = (profile.attackSpeedScale < 1.0f) ? cd * profile.attackSpeedScale : cd;
                        if (player.health <= 0) {
                            player.alive = false;
                            result.deaths++;
                        }
                    }
                }
            }
            
            // Player fires (auto-target nearest bot)
            if (player.alive) {
                // Nearest bot the player can see (target) and nearest bot
                // at all (threat, kited from). Same bot without a map.
                SimBot* target = nullptr;
                float nearestDist = 999.0f;
                SimBot* threat = nullptr;
                float threatDist = 999.0f;
                for (auto& bot : bots) {
                    if (!bot.alive) continue;
                    float dx = player.posX - bot.posX;
                    float dz = player.posZ - bot.posZ;
                    float dist = std::sqrt(dx * dx + dz * dz);
                    if (dist < threatDist) {
                        threatDist = dist;
                        threat = &bot;
                    }
                    if (dist < nearestDist && canSee(bot)) {
                        nearestDist = dist;
                        target = &bot;
                    }
                }

                // Reaction time: a player stays on the bot they are aiming
                // at while it is alive and in sight, and a new target (or
                // one that comes back into sight) costs `reaction` seconds
                // of finding and lining it up before the first shot.
                // reaction 0 keeps the instant nearest-bot aim (and the
                // old numbers) unchanged.
                if (reaction > 0.0f) {
                    if (aimIdx != kNoAim && aimIdx < bots.size() &&
                        bots[aimIdx].alive && canSee(bots[aimIdx])) {
                        target = &bots[aimIdx];
                        nearestDist = std::sqrt(
                            (player.posX - target->posX) * (player.posX - target->posX) +
                            (player.posZ - target->posZ) * (player.posZ - target->posZ));
                    }
                    const size_t tIdx = target ? static_cast<size_t>(target - &bots[0]) : kNoAim;
                    const bool aimAlive = aimIdx != kNoAim && aimIdx < bots.size() && bots[aimIdx].alive;
                    if (tIdx == kNoAim && aimAlive && aimLostT < kAimMemory) {
                        aimLostT += dt;  // nobody in sight: still on the last one for a moment
                    } else if (tIdx != aimIdx) {
                        aimLostT = 0.0f;
                        aimIdx = tIdx;
                        aimTimer = target ? reaction : 0.0f;
                        if (target) result.targetAcquisitions++;
                    } else {
                        aimLostT = 0.0f;
                        if (aimTimer > 0.0f) aimTimer -= dt;
                    }
                }
                const bool aimed = aimTimer <= 0.0f;
                // On a map: nobody in sight for a while, go and look. (It
                // backed away from bots on the floor above or below it,
                // near in x/z only, until the wave timed out.)
                unseenT = target ? 0.0f : unseenT + dt;
                const bool search = map && threat && unseenT > 5.0f;

                // Under half health with a health item up on the map: run
                // there along the graph (as a real player does), shooting
                // on the way. Ghost nuke paint stands still instead.
                bool playerMoved = true;  // false: no walk below moved the player
                // An item the graph does not lead to (ctf_gate1: one beside
                // a ledge) is left for the rest of the run; going for it
                // kept the player standing there until the wave timed out.
                int healthItem = -1;
                if (!items.empty() && player.health < player.maxHealth * 0.5f &&
                    !(ghost && player.nukePaintTimer > 0.0f))
                    healthItem = MapItems::nearestIf(items, playerBody.feet, [&](size_t i) {
                        return MapItems::isHealth(items[i].kind) && !itemOutOfReach[i];
                    });
                if (healthItem >= 0) {
                    map->walkBot(playerBody, playerNav, items[(size_t)healthItem].pos,
                                 6.0f * playerSpeedScale, dt);
                    if (playerNav.partial) itemOutOfReach[(size_t)healthItem] = 1;
                    player.posX = playerBody.feet.x;
                    player.posZ = playerBody.feet.z;
                } else
                // Kite: back away from the nearest bot when it gets close
                // (sim player is stationary otherwise; real players kite).
                // Ghost nuke paint stands still instead (paint cancels on move).
                if (kite && !search && threat && threatDist < 25.0f && threatDist > 0.001f &&
                    !(ghost && player.nukePaintTimer > 0.0f)) {
                    float awayX = (player.posX - threat->posX) / threatDist;
                    float awayZ = (player.posZ - threat->posZ) / threatDist;
                    if (map) {
                        // Backing away on a map slides along walls and
                        // ends in corners: no open ground to kite on.
                        map->walkPlayer(playerBody, awayX * kiteSpeed * playerSpeedScale * dt,
                                        awayZ * kiteSpeed * playerSpeedScale * dt, dt);
                        player.posX = playerBody.feet.x;
                        player.posZ = playerBody.feet.z;
                    } else {
                        player.posX += awayX * kiteSpeed * playerSpeedScale * dt;
                        player.posZ += awayZ * kiteSpeed * playerSpeedScale * dt;
                        float pr = sqrtf(player.posX * player.posX + player.posZ * player.posZ);
                        if (pr > playerLimit) { player.posX *= playerLimit / pr; player.posZ *= playerLimit / pr; }
                    }
                } else if (map && !target && threat && !(ghost && player.nukePaintTimer > 0.0f)) {
                    // No bot in sight: go and find the nearest one along the
                    // map's graph, as a player would (bots stuck on a ledge
                    // or lost in a side room otherwise end the wave by the
                    // 120 s timeout).
                    map->walkBot(playerBody, playerNav, threat->body.feet,
                                 6.0f * playerSpeedScale, dt);
                    player.posX = playerBody.feet.x;
                    player.posZ = playerBody.feet.z;
                } else {
                    playerMoved = false;
                }

                // In the air (a leap or a pad flight begun by walkBot) and
                // nothing above moved the player this frame (a bot came into
                // sight): the flight goes on. It hung in mid-air for good
                // (cbctf1), out of every bot's reach.
                if (map && (playerBody.launched || !playerBody.grounded) && !playerMoved) {
                    map->walkPlayer(playerBody, 0.0f, 0.0f, dt);
                    player.posX = playerBody.feet.x;
                    player.posZ = playerBody.feet.z;
                }

                // Lava and slime hurt once a second, as in the game.
                if (map && (playerBody.liquid == MapCollision::kLava || playerBody.liquid == MapCollision::kSlime)) {
                    liquidHurtT -= dt;
                    if (liquidHurtT <= 0.0f) {
                        const float hurt = (playerBody.liquid == MapCollision::kLava ? 30.0f : 10.0f) *
                                           (float)playerBody.waterLevel;
                        const float hit = MapItems::absorb(armor, hurt);
                        result.armorAbsorbed += hurt - hit;
                        player.health -= hit;
                        totalDamageTaken += hit;
                        liquidHurtT = 1.0f;
                        if (player.health <= 0.0f && player.alive) {
                            player.alive = false;
                            result.deaths++;
                        }
                    }
                } else {
                    liquidHurtT = 0.0f;
                }

                // Pickups under the player (as updateMapItems; the sim has
                // no special cooldowns to recharge, so weapons/quad stay).
                if (!items.empty()) {
                    MapItems::update(items, dt);
                    MapItems::Player mp;
                    mp.health = player.health;
                    mp.maxHealth = player.maxHealth;
                    mp.armor = armor;
                    if (MapItems::pickUp(items, playerBody.feet, mp) >= 0) {
                        result.itemPickups++;
                        result.itemHealth += mp.health - player.health;
                        result.itemArmor += mp.armor - armor;
                        player.health = mp.health;
                        armor = mp.armor;
                    }
                }

                if (ghost) {
                    // Ghost-kit timers/energy (mirrors updateSpecials and
                    // the game.cpp regen; ticked only while alive, like
                    // the Arena weapon cooldowns below)
                    player.ghostEnergy = GhostRules::addEnergy(player.ghostEnergy,
                                                                 GhostRules::ENERGY_REGEN * dt);
                    if (player.cloakCooldown > 0.0f) player.cloakCooldown -= dt;
                    if (player.cloakTimer > 0.0f) player.cloakTimer -= dt;
                    if (player.ambushTimer > 0.0f) player.ambushTimer -= dt;
                    if (player.comboTimer > 0.0f) {
                        player.comboTimer -= dt;
                        if (player.comboTimer <= 0.0f) player.comboCount = 0;
                    }
                    if (player.empCooldown > 0.0f) player.empCooldown -= dt;
                    if (player.nukeCooldown > 0.0f) player.nukeCooldown -= dt;
                    if (player.detectorSwarmTimer > 0.0f) player.detectorSwarmTimer -= dt;

                    // Ghost kill rewards (registerBotKill, GHOST branch):
                    // energy by bot type (stealth pays more, marked or not),
                    // combo chain always; kill-cloak only for sniper kills
                    // (nuke kills use the RAILGUN feed path in the real game).
                    auto ghostKillRewards = [&](SimBot& b, bool grantCloak) {
                        player.ghostEnergy = GhostRules::addEnergy(
                            player.ghostEnergy, GhostRules::energyFromKill(b.type == 5));
                        player.comboCount++;
                        player.comboTimer = GhostRules::COMBO_WINDOW;
                        if (player.comboCount > result.ghostComboPeak)
                            result.ghostComboPeak = player.comboCount;
                        if (grantCloak && player.cloakTimer <= 0.0f) {
                            player.cloakTimer = GhostRules::CLOAK_KILL_DURATION;
                            player.ambushTimer = GhostRules::AMBUSH_WINDOW;
                        }
                    };

                    // Tac-nuke state machine: paint -> inbound (bots evade,
                    // see bot update) -> detonate. Cooldown starts when
                    // inbound begins, as in updateSpecials.
                    if (player.nukePaintTimer > 0.0f) {
                        player.nukePaintTimer -= dt;
                        if (player.nukePaintTimer <= 0.0f) {
                            player.nukePaintTimer = 0.0f;
                            player.nukeInboundTimer = GhostRules::NUKE_INBOUND;
                            player.nukeCooldown = GhostRules::NUKE_COOLDOWN;
                        }
                    } else if (player.nukeInboundTimer > 0.0f) {
                        player.nukeInboundTimer -= dt;
                        if (player.nukeInboundTimer <= 0.0f) {
                            player.nukeInboundTimer = 0.0f;
                            if (GhostRules::inNukeRadius(player.posX, player.posZ,
                                                         player.nukeX, player.nukeZ)) {
                                const float hit = MapItems::absorb(armor, GhostRules::NUKE_SELF_DAMAGE);
                                result.armorAbsorbed += GhostRules::NUKE_SELF_DAMAGE - hit;
                                player.health -= hit;
                                totalDamageTaken += hit;
                                if (player.health <= 0.0f && player.alive) {
                                    player.alive = false;
                                    result.deaths++;
                                }
                            }
                            for (auto& b : bots) {
                                if (!b.alive || !GhostRules::inNukeRadius(
                                        b.posX, b.posZ, player.nukeX, player.nukeZ))
                                    continue;
                                float ndmg = GhostRules::nukeDamageFor(b.type == 4) * playerDmgScale;
                                b.health -= ndmg;
                                totalDamageDealt += ndmg;
                                result.ghostDamageDealt += ndmg;
                                if (b.health <= 0.0f) {
                                    killBot(b);
                                    ghostKillRewards(b, false);
                                }
                            }
                        }
                    }
                    // Sim policy: cloak when the nearest bot is inside
                    // kite range (same 25u threshold as the kite above).
                    // Scanner is not modeled: the sim auto-targets every
                    // bot (perfect knowledge), so a scan would only drain
                    // energy; stealth kill energy is type-based, as in
                    // registerBotKill.
                    if (player.cloakTimer <= 0.0f &&
                        GhostRules::canActivate(player.ghostEnergy, GhostRules::CLOAK_COST,
                                                player.cloakCooldown) &&
                        target && nearestDist < 25.0f) {
                        player.ghostEnergy = GhostRules::spendEnergy(player.ghostEnergy,
                                                                      GhostRules::CLOAK_COST);
                        player.cloakTimer = GhostRules::CLOAK_DURATION;
                        player.cloakCooldown = GhostRules::CLOAK_COOLDOWN;
                        lastKnownX = player.posX;
                        lastKnownZ = player.posZ;
                        result.ghostCloakUses++;
                    }
                    // Sim policy EMP: fire when at least 3 bots are inside
                    // EMP_RADIUS (stun skips their move+attack, bots.cpp).
                    if (GhostRules::canActivate(player.ghostEnergy, GhostRules::EMP_COST,
                                                player.empCooldown)) {
                        int near = 0;
                        for (auto& b : bots) {
                            if (!b.alive) continue;
                            float ddx = player.posX - b.posX, ddz = player.posZ - b.posZ;
                            if (std::sqrt(ddx * ddx + ddz * ddz) < GhostRules::EMP_RADIUS) near++;
                        }
                        if (near >= 3) {
                            player.ghostEnergy = GhostRules::spendEnergy(player.ghostEnergy,
                                                                          GhostRules::EMP_COST);
                            player.empCooldown = GhostRules::EMP_COOLDOWN;
                            result.ghostEmpUses++;
                            for (auto& b : bots) {
                                if (!b.alive) continue;
                                float ddx = player.posX - b.posX, ddz = player.posZ - b.posZ;
                                if (std::sqrt(ddx * ddx + ddz * ddz) < GhostRules::EMP_RADIUS)
                                    b.stunTimer = GhostRules::EMP_STUN;
                            }
                        }
                    }
                    // Sim policy Tac Nuke: paint from cloak (bots hunt the
                    // last-known spot, so the stand-still paint is not
                    // instantly cancelled) when at least 4 bots cluster
                    // within NUKE_RADIUS of the nearest bot (aim point).
                    if (player.nukePaintTimer <= 0.0f && player.nukeInboundTimer <= 0.0f &&
                        player.cloakTimer > 0.0f && target &&
                        GhostRules::canActivate(player.ghostEnergy, GhostRules::NUKE_COST,
                                                player.nukeCooldown)) {
                        int cluster = 0;
                        for (auto& b : bots) {
                            if (b.alive && GhostRules::inNukeRadius(
                                    b.posX, b.posZ, target->posX, target->posZ))
                                cluster++;
                        }
                        if (cluster >= 4) {
                            player.ghostEnergy = GhostRules::spendEnergy(player.ghostEnergy,
                                                                          GhostRules::NUKE_COST);
                            player.nukeX = target->posX;
                            player.nukeZ = target->posZ;
                            player.nukePaintTimer = GhostRules::NUKE_PAINT;
                            result.ghostNukeUses++;
                        }
                    }
                    // Fire Ghost Sniper (hitscan; hit chance from --accuracy,
                    // a miss still breaks cloak and costs the miss lockout)
                    player.ghostCooldown -= dt;
                    if (aimed && player.ghostCooldown <= 0.0f && target && target->alive &&
                        nearestDist < GhostRules::SNIPER_RANGE) {
                        bool ambush = player.cloakTimer > 0.0f || player.ambushTimer > 0.0f;
                        if (player.cloakTimer > 0.0f) {  // breakCloak on shot
                            player.cloakTimer = 0.0f;
                            player.ambushTimer = GhostRules::AMBUSH_WINDOW;
                            lastKnownX = player.posX;
                            lastKnownZ = player.posZ;
                        }
                        if (!shotHits(nearestDist)) {
                            player.ghostCooldown = GhostRules::sniperLockout(false, false);
                        } else {
                            float dmg = GhostRules::sniperDamage(ambush, result.railgunLevel) *
                                        GhostRules::comboDamageMultiplier(player.comboCount) *
                                        playerDmgScale * bossTakes(*target);
                            target->health -= dmg;
                            totalDamageDealt += dmg;
                            result.ghostDamageDealt += dmg;
                            bool killed = target->health <= 0.0f;
                            player.ghostCooldown = WeaponSpec::sniperLockout(true, killed, specPath, specLevel);
                            if (killed) {
                                const float stun = WeaponSpec::killStun(specPath, specLevel);
                                for (auto& b : bots) {
                                    if (stun <= 0.0f || !b.alive || b.type == 4) continue;
                                    if (std::hypot(b.posX - target->posX, b.posZ - target->posZ) <= WeaponSpec::STUN_RADIUS)
                                        b.stunTimer = std::max(b.stunTimer, stun);
                                }
                                killBot(*target);
                                ghostKillRewards(*target, true);
                            }
                        }
                    }
                } else {
                // One weapon in hand, like a player: lightning while a bot
                // is in its range, else the stronger aimed weapon
                // (ArenaWeapons::chooseWeapon). Every cooldown keeps
                // ticking, as in the game (updateWeapons), so switching
                // costs nothing.
                const ArenaWeapons::Weapon held = ArenaWeapons::chooseWeapon(
                    target && target->alive ? nearestDist : -1.0f,
                    result.railgunLevel, result.lightningLevel, map != nullptr);
                if (held == ArenaWeapons::Weapon::Railgun) result.railgunTime += dt;
                else if (held == ArenaWeapons::Weapon::Lightning) result.lightningTime += dt;
                else result.plasmaTime += dt;

                // Fire railgun
                player.railgunCooldown -= dt;
                if (held == ArenaWeapons::Weapon::Railgun &&
                    aimed && player.railgunCooldown <= 0.0f && target && nearestDist < ArenaWeapons::SHOT_RANGE) {
                    player.railgunCooldown = ArenaWeapons::RAIL_COOLDOWN;
                    if (shotHits(nearestDist)) {
                        float dmg = ArenaWeapons::railDamage(result.railgunLevel) * playerDmgScale * bossTakes(*target);
                        target->health -= dmg;
                        totalDamageDealt += dmg;
                        // Weapon path: the bots behind the target or around it.
                        std::vector<std::pair<float, SimBot*>> more;
                        const int pierce = WeaponSpec::pierceBots(specPath, specLevel);
                        const int arcs = WeaponSpec::arcBots(specPath, specLevel);
                        const float dirX = (target->posX - player.posX) / std::max(nearestDist, 0.01f);
                        const float dirZ = (target->posZ - player.posZ) / std::max(nearestDist, 0.01f);
                        for (auto& b : bots) {
                            if (pierce + arcs == 0 || !b.alive || &b == target) continue;
                            const float ox = b.posX - target->posX, oz = b.posZ - target->posZ;
                            const float along = ox * dirX + oz * dirZ;
                            const float d = std::sqrt(ox * ox + oz * oz);
                            if (pierce > 0 ? (along > 0.0f && std::fabs(ox * dirZ - oz * dirX) < 1.5f)
                                           : d <= WeaponSpec::ARC_RADIUS)
                                if (canSee(b)) more.push_back({pierce > 0 ? along : d, &b});
                        }
                        std::sort(more.begin(), more.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
                        if (target->health <= 0) killBot(*target);
                        for (int k = 0; k < (int)more.size() && k < pierce + arcs; k++) {
                            SimBot& b = *more[(size_t)k].second;
                            const float md = ArenaWeapons::railDamage(result.railgunLevel) * playerDmgScale * bossTakes(b) *
                                             (arcs > 0 ? WeaponSpec::ARC_DAMAGE : 1.0f);
                            b.health -= md;
                            totalDamageDealt += md;
                            if (b.health <= 0) killBot(b);
                        }
                    }
                }
                
                // Fire lightning, as the game does (weapons.cpp, shared
                // numbers in arena_weapons.h): no aim roll, the beam
                // locks onto the LIGHTNING_CHAINS nearest bots within
                // range of the player, full damage each. (The sim has
                // no cover to block the beam.)
                player.lightningCooldown -= dt;
                const float lgRange = ArenaWeapons::lightningRange(result.lightningLevel, map != nullptr);
                if (held == ArenaWeapons::Weapon::Lightning &&
                    aimed && player.lightningCooldown <= 0.0f && target && target->alive && nearestDist < lgRange) {
                    float dmg = ArenaWeapons::lightningDamage(result.lightningLevel) * playerDmgScale;
                    std::vector<std::pair<float, SimBot*>> inRange;
                    for (auto& bot : bots) {
                        if (!bot.alive) continue;
                        float ddx = bot.posX - player.posX, ddz = bot.posZ - player.posZ;
                        float d = std::sqrt(ddx * ddx + ddz * ddz);
                        if (d < lgRange && canSee(bot)) inRange.push_back({d, &bot});
                    }
                    std::sort(inRange.begin(), inRange.end(),
                              [](const auto& a, const auto& b) { return a.first < b.first; });
                    // Damage pass first: killBot can spawn splitter minis
                    // (push_back into bots), which would dangle the pointers.
                    std::vector<size_t> killIdx;
                    for (int c = 0; c < ArenaWeapons::LIGHTNING_CHAINS && c < (int)inRange.size(); c++) {
                        SimBot* b = inRange[(size_t)c].second;
                        const float bd = dmg * bossTakes(*b);
                        b->health -= bd;
                        totalDamageDealt += bd;
                        result.lightningDamageDealt += bd;
                        if (b->health <= 0) killIdx.push_back((size_t)(b - &bots[0]));
                    }
                    for (size_t idx : killIdx)
                        if (idx < bots.size() && bots[idx].alive) killBot(bots[idx]);
                    player.lightningCooldown = ArenaWeapons::LIGHTNING_COOLDOWN;
                }

                // Fire plasma (projectile at nearest bot; no splash and no
                // upgrade in the real game)
                player.plasmaCooldown -= dt;
                if (held == ArenaWeapons::Weapon::Plasma &&
                    aimed && player.plasmaCooldown <= 0.0f && target && target->alive && nearestDist < ArenaWeapons::SHOT_RANGE) {
                    player.plasmaCooldown = ArenaWeapons::PLASMA_COOLDOWN;
                    if (shotHits(nearestDist)) {
                        float dmg = ArenaWeapons::PLASMA_DAMAGE * playerDmgScale * bossTakes(*target);
                        target->health -= dmg;
                        totalDamageDealt += dmg;
                        result.plasmaDamageDealt += dmg;
                        if (target->health <= 0) killBot(*target);
                    }
                }
                }  // Arena weapons (railgun/lightning/plasma)
            }

            // Splitter minis are collected during the fire loop and
            // appended here, after iteration over `bots` is done.
            if (!pendingSplitters.empty()) {
                bots.insert(bots.end(), pendingSplitters.begin(), pendingSplitters.end());
                pendingSplitters.clear();
            }
            
            // Check wave complete
            waveComplete = true;
            for (auto& bot : bots) {
                if (bot.alive) {
                    waveComplete = false;
                    break;
                }
            }
            
            // The run's last death ends the wave there (no clock running
            // on to the 120 s limit with nobody left to play it).
            if (!player.alive && result.deaths >= maxDeaths) break;

            // Revive after 3 seconds
            if (!player.alive && result.deaths < maxDeaths) {
                deathTimer += dt;
                if (deathTimer >= 3.0f) {
                    player.alive = true;
                    player.health = player.maxHealth * 0.5f;
                    deathTimer = 0;
                    result.revives++;
                }
            }
        }
        
        auto recordWave = [&](bool failed) {
            PlaytestSimulator::SimulationResult::WaveStat ws;
            ws.wave = wave;
            ws.bots = botsToSpawn;
            ws.kills = kills - waveKills;
            ws.seconds = gameTime - waveStartTime;
            ws.deaths = result.deaths - waveDeaths;
            ws.damageTaken = totalDamageTaken - waveDamageTaken;
            ws.failed = failed;
            ws.timedOut = !failed && !waveComplete;
            result.waves.push_back(ws);
        };
        if (!player.alive && result.deaths >= maxDeaths) {
            recordWave(true);  // the wave the run ended in, like WaveStats result=failed
            break;
        }
        // Out of time with bots left (on a map: stuck or unreachable).
        // The wave still counts as cleared, as before; the count says how
        // often that happened.
        if (!waveComplete) result.waveTimeouts++;
        else if (result.waveTimeouts == 0) result.maxWaveCleanlyCleared = wave;
        // NEON_SIM_DEBUG=1: where the player and the bots left were when
        // the wave timed out (to find map spots bots get stuck at).
        if (!waveComplete && std::getenv("NEON_SIM_DEBUG")) {
            fprintf(stderr, "TIMEOUT wave %d player (%.1f %.1f %.1f) alive=%d partial=%d\n", wave,
                    player.posX, playerBody.feet.y, player.posZ, (int)player.alive, (int)playerNav.partial);
            for (auto& b : bots) if (b.alive)
                fprintf(stderr, "  bot type %d hp %.0f at (%.1f %.1f %.1f) placed=%d grounded=%d see=%d partial=%d stun=%.1f\n",
                        b.type, b.health, b.posX, b.body.feet.y, b.posZ, (int)b.body.placed,
                        (int)b.body.grounded, (int)canSee(b), (int)b.nav.partial, b.stunTimer);
        }
        
        // Wave complete
        result.maxWaveReached = wave;
        recordWave(false);
        // Health floor on wave clear, as in the game (arena_weapons.h).
        if (player.alive)
            player.health = ArenaWeapons::healthAfterWaveClear(player.health, player.maxHealth, isBossWaveNumber(wave + 1));

        // Upgrade points and shop as in the game (arena_weapons.h): the
        // modifiers' points scale is not modelled.
        const int reward = ArenaWeapons::upgradePointsForWave(wave);
        upgradePoints += reward;
        result.upgradePointsEarned += reward;

        // Spend them like a player: every third purchase is max health
        // (+25, full heal, as in the shop), otherwise the lower of
        // railgun damage / lightning range (the shop has no plasma
        // upgrade), all capped at UPGRADE_MAX_LEVEL. Ghost runs buy
        // sniper damage in the railgun slot (railgunLevel is the sniper
        // level there) and health every third purchase; Ghost has no
        // lightning. Move speed is not modelled (the sim's kiting speed
        // is fixed).
        const int maxLvl = ArenaWeapons::UPGRADE_MAX_LEVEL;
        // --spec: the weapon path first, as soon as it is offered.
        while (specPath && WeaponSpec::offered(ghost, wave) && WeaponSpec::canBuy(upgradePoints, specLevel)) {
            upgradePoints -= WeaponSpec::cost(specLevel);
            result.upgradePointsSpent += WeaponSpec::cost(specLevel);
            specLevel++;
        }
        while (upgradePoints >= ArenaWeapons::UPGRADE_COST) {
            bool canHealth = result.healthLevel < maxLvl;
            bool canRail = result.railgunLevel < maxLvl;  // Ghost: sniper
            bool canLg = !ghost && result.lightningLevel < maxLvl;
            if (!canHealth && !canRail && !canLg) break;
            purchases++;
            bool wantHealth = purchases % 3 == 0 || (!canRail && !canLg);
            if (wantHealth && canHealth) {
                player.maxHealth += ArenaWeapons::HEALTH_PER_LEVEL;
                player.health = player.maxHealth;
                result.healthLevel++;
            } else if (canRail && (!canLg || result.railgunLevel <= result.lightningLevel)) {
                result.railgunLevel++;
            } else if (canLg) {
                result.lightningLevel++;
            } else {
                break;
            }
            upgradePoints -= ArenaWeapons::UPGRADE_COST;
            result.upgradePointsSpent += ArenaWeapons::UPGRADE_COST;
        }

        wave++;
    }
    
    result.totalKills = kills;
    result.totalDamageDealt = totalDamageDealt;
    result.totalDamageTaken = totalDamageTaken;
    result.gameTimeSeconds = gameTime;
    result.railgunLevel = result.railgunLevel;
    result.lightningLevel = result.lightningLevel;
    result.plasmaLevel = result.plasmaLevel;
    result.healthLevel = result.healthLevel;
    result.upgradePointsEarned = result.upgradePointsEarned;
    result.upgradePointsSpent = result.upgradePointsSpent;
    if (totalBotKillCount > 0) {
        result.avgBotAliveTime = (float)totalBotDeathTime / totalBotKillCount;
    }
    float totalDamagePossible = totalDamageDealt + result.totalDamageTaken;
    result.dpsEfficiency = totalDamagePossible > 0 ? totalDamageDealt / totalDamagePossible : 0;
    
    return result;
}

void PlaytestSimulator::printReport(const SimulationResult& r) {
    printf("\n=========================================\n");
    printf("   PLAYTEST SIMULATION REPORT\n");
    printf("=========================================\n");
    printf("Loadout:             %s\n", r.loadout == SimLoadout::Ghost ? "Ghost" : "Arena");
    printf("Map:                 %s\n", r.mapName.empty() ? "flat arena" : r.mapName.c_str());
    printf("Max Wave Reached:    %d\n", r.maxWaveReached);
    if (r.waveTimeouts > 0) {
        printf("Wave Timeouts:       %d (120 s with bots left, counted as cleared)\n", r.waveTimeouts);
        printf("Max Wave w/o Timeout: %d (cleared by kills, before the first timeout)\n",
               r.maxWaveCleanlyCleared);
    }
    printf("Total Kills:         %d\n", r.totalKills);
    printf("Deaths:              %d\n", r.deaths);
    printf("Revives:             %d\n", r.revives);
    printf("Game Time:           %.1f seconds (%.1f min)\n", r.gameTimeSeconds, r.gameTimeSeconds / 60.0f);
    printf("Damage Dealt:        %.0f\n", r.totalDamageDealt);
    printf("Damage Taken:        %.0f\n", r.totalDamageTaken);
    printf("Plasma Damage:       %.0f\n", r.plasmaDamageDealt);
    printf("Lightning Damage:    %.0f\n", r.lightningDamageDealt);
    if (r.loadout == SimLoadout::Arena) {
        float t = r.railgunTime + r.lightningTime + r.plasmaTime;
        if (t > 0.0f)
            printf("Weapon in hand:      railgun %.0f%%, lightning %.0f%%, plasma %.0f%%\n",
                   100.0f * r.railgunTime / t, 100.0f * r.lightningTime / t, 100.0f * r.plasmaTime / t);
    }
    if (r.loadout == SimLoadout::Ghost) {
        printf("Ghost Sniper Damage: %.0f\n", r.ghostDamageDealt);
        printf("Cloak Uses:          %d\n", r.ghostCloakUses);
        printf("EMP Uses:            %d\n", r.ghostEmpUses);
        printf("Nuke Uses:           %d\n", r.ghostNukeUses);
        printf("Combo Peak:          %d\n", r.ghostComboPeak);
    }
    if (r.shotsFired > 0)
        printf("Accuracy:            %.0f%% base, %d/%d shots hit (%.1f%%)\n",
               r.accuracy * 100.0f, r.shotsHit, r.shotsFired,
               100.0f * r.shotsHit / r.shotsFired);
    if (r.kiteSpeed != 6.0f)
        printf("Kite Speed:          %.1f u/s backing away (default 6.0)\n", r.kiteSpeed);
    if (r.reaction > 0.0f)
        printf("Reaction:            %.2f s per new target, %d acquisitions\n",
               r.reaction, r.targetAcquisitions);
    if (r.itemCount > 0)
        printf("Map Items:           %d on the map, %d picked up (+%.0f health, +%.0f armor, %.0f damage absorbed)\n",
               r.itemCount, r.itemPickups, r.itemHealth, r.itemArmor, r.armorAbsorbed);
    printf("DPS Efficiency:      %.1f%%\n", r.dpsEfficiency * 100.0f);
    printf("Avg Bot Alive Time:  %.2f seconds\n", r.avgBotAliveTime);
    int bossKills = 0;
    for (int i = 0; i < 10; i++) bossKills += r.bossKills[i];
    printf("Boss Kills:          %d", bossKills);
    for (int i = 0; i < 10; i++) {
        if (r.bossKills[i] > 0) printf(" [waves %d-%d: %d]", i * 5 + 1, i * 5 + 5, r.bossKills[i]);
    }
    printf("\n");
    printf("\n");
    if (!r.waves.empty()) {
        printf("Per-wave:  wave  bots  kills  time    deaths  dmgTaken\n");
        printf("          -----  ----  -----  -----  ------  --------\n");
        for (const auto& w : r.waves) {
            printf("            %4d  %5d  %5d  %5.1fs  %6d  %7.0f%s\n",
                   w.wave, w.bots, w.kills, w.seconds, w.deaths, w.damageTaken,
                   w.failed ? "  FAILED" : w.timedOut ? "  TIMEOUT" : "");
        }
        printf("\n");
    }
    if (r.loadout == SimLoadout::Ghost) {
        printf("Final Levels:        Ghost Sniper L%d\n", r.railgunLevel);
    } else {
        printf("Final Levels:        Railgun=%d, Lightning=%d, Plasma=%d\n",
               r.railgunLevel, r.lightningLevel, r.plasmaLevel);
    }
    printf("Health Level:        %d\n", r.healthLevel);
    printf("Upgrade Points:      Earned=%d, Spent=%d\n", r.upgradePointsEarned, r.upgradePointsSpent);
    printf("=========================================\n\n");
}
