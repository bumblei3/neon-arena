#include "playtest.h"
#include "ghost_rules.h"
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <vector>

PlaytestSimulator::SimulationResult PlaytestSimulator::run(int numWaves, int startWave,
                                                            SimLoadout loadout) {
    const bool ghost = (loadout == SimLoadout::Ghost);
    // Fixed seed: --playtest numbers must be reproducible run-to-run so
    // balance passes can attribute changes to the knob they turned.
    std::srand(12345);
    SimulationResult result = {};
    result.loadout = loadout;
    result.maxWaveReached = startWave - 1;
    result.healthLevel = 1;
    int purchases = 0;
    
    const BalancingDB& db = BalancingDB::get();
    
    SimPlayer player;
    player.ghostEnergy = GhostRules::ENERGY_START;  // Ghost runs only; Arena ignores it
    float lastKnownX = 0.0f, lastKnownZ = 0.0f;      // Ghost cloak hunt target (see bot update)
    std::vector<SimBot> bots;
    
    float gameTime = 0;
    float deathTimer = 0.0f; // revive delay accumulator (not static: per-run)
    float dt = 1.0f / 60.0f; // 60 FPS simulation
    int wave = startWave;
    int upgradePoints = 0;
    int kills = 0;
    float totalDamageDealt = 0;
    float totalDamageTaken = 0;
    
    // Weapon stats from DB
    auto* railgun = db.getWeapon("Railgun");
    auto* lightning = db.getWeapon("Lightning Gun");
    auto* plasma = db.getWeapon("Plasma Rifle");
    
    // Bot stats
    auto* meleeBot = db.getBot("Melee");
    auto* shooterBot = db.getBot("Shooter");
    auto* tankBot = db.getBot("Tank");
    auto* flankerBot = db.getBot("Flanker");
    auto* bossBot = db.getBot("Boss");
    
    int totalBotDeathTime = 0;
    int totalBotKillCount = 0;
    
    // Single kill path for railgun/lightning/plasma so kill accounting
    // (alive-time, boss intervals) cannot drift between weapons.
    auto killBot = [&](SimBot& b) {
        b.alive = false;
        b.deathTime = gameTime;
        kills++;
        totalBotDeathTime += (int)(gameTime - b.spawnTime);
        totalBotKillCount++;
        if (b.type == 4) {
            int idx = (wave - 1) / 5;
            if (idx >= 0 && idx < 10) result.bossKills[idx]++;
        }
    };

    while (wave <= numWaves && result.deaths < 3) {
        auto waveCfg = db.getWave(wave);
        int botsToSpawn = waveCfg.botCount;
        float waveStartTime = gameTime;
        
        // Spawn initial bots
        for (int i = 0; i < botsToSpawn; i++) {
            SimBot bot;
            float angle = (float)i / botsToSpawn * 6.28318f;
            float radius = 50.0f;
            bot.posX = cosf(angle) * radius;
            bot.posZ = sinf(angle) * radius;
            bot.alive = true;
            bot.spawnTime = gameTime;
            
            // Choose bot type
            float r = (float)rand() / RAND_MAX;
            if (waveCfg.isBoss && i == 0) {
                // Boss
                bot.type = 4;
                bot.health = (bossBot->baseHealth + bossBot->healthPerWave * wave) * waveCfg.healthMultiplier;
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
            
            bots.push_back(bot);
        }
        
        // Simulate wave
        bool waveComplete = false;
        while (!waveComplete && gameTime - waveStartTime < 120.0f) {
            gameTime += dt;
            
            // Update bots
            for (auto& bot : bots) {
                if (!bot.alive) continue;

                // Move toward player. Ghost cloak: bots hunt the last-known
                // position instead (GhostRules::huntPosition semantics);
                // in Arena runs hunt == player pos, so this path is
                // numerically identical to the pre-Ghost sim.
                float huntX = player.posX, huntZ = player.posZ;
                if (ghost && player.cloakTimer > 0.0f) {
                    huntX = lastKnownX;
                    huntZ = lastKnownZ;
                }
                float dx = huntX - bot.posX;
                float dz = huntZ - bot.posZ;
                float dist = std::sqrt(dx * dx + dz * dz);
                float playerDist = std::sqrt((player.posX - bot.posX) * (player.posX - bot.posX) +
                                             (player.posZ - bot.posZ) * (player.posZ - bot.posZ));

                if (dist > 0.1f) {
                    bot.posX += (dx / dist) * bot.moveSpeed * dt;
                    bot.posZ += (dz / dist) * bot.moveSpeed * dt;
                }

                // Attack player (dead players cannot be hit again). A hit
                // needs the bot at both its hunt target and the real
                // player, so cloaking still protects a player who moved
                // away, but not one standing at the last-known spot.
                if (player.alive && dist < bot.attackRange && playerDist < bot.attackRange) {
                    bot.attackCooldown -= dt;
                    if (bot.attackCooldown <= 0.0f) {
                        player.health -= bot.attackDamage;
                        totalDamageTaken += bot.attackDamage;
                        bot.attackCooldown = bot.type == 4 ? 1.0f : 1.0f;
                        if (player.health <= 0) {
                            player.alive = false;
                            result.deaths++;
                        }
                    }
                }
            }
            
            // Player fires (auto-target nearest bot)
            if (player.alive) {
                // Find nearest bot
                SimBot* target = nullptr;
                float nearestDist = 999.0f;
                for (auto& bot : bots) {
                    if (!bot.alive) continue;
                    float dx = player.posX - bot.posX;
                    float dz = player.posZ - bot.posZ;
                    float dist = std::sqrt(dx * dx + dz * dz);
                    if (dist < nearestDist) {
                        nearestDist = dist;
                        target = &bot;
                    }
                }
                
                // Kite: back away from the nearest bot when it gets close
                // (sim player is stationary otherwise; real players kite)
                if (target && nearestDist < 25.0f && nearestDist > 0.001f) {
                    float awayX = (player.posX - target->posX) / nearestDist;
                    float awayZ = (player.posZ - target->posZ) / nearestDist;
                    player.posX += awayX * 6.0f * dt;
                    player.posZ += awayZ * 6.0f * dt;
                    float pr = sqrtf(player.posX * player.posX + player.posZ * player.posZ);
                    if (pr > 45.0f) { player.posX *= 45.0f / pr; player.posZ *= 45.0f / pr; }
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
                    // Sim policy: cloak when the nearest bot is inside
                    // kite range (same 25u threshold as the kite above).
                    // Scanner/EMP/Nuke are not modeled in the sim.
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
                    // Fire Ghost Sniper (hitscan; perfect aim in sim,
                    // same caveat as Arena auto-targeting)
                    player.ghostCooldown -= dt;
                    if (player.ghostCooldown <= 0.0f && target && target->alive &&
                        nearestDist < GhostRules::SNIPER_RANGE) {
                        bool ambush = player.cloakTimer > 0.0f || player.ambushTimer > 0.0f;
                        float dmg = GhostRules::sniperDamage(ambush) *
                                    GhostRules::comboDamageMultiplier(player.comboCount);
                        target->health -= dmg;
                        totalDamageDealt += dmg;
                        result.ghostDamageDealt += dmg;
                        if (player.cloakTimer > 0.0f) {  // breakCloak on shot
                            player.cloakTimer = 0.0f;
                            player.ambushTimer = GhostRules::AMBUSH_WINDOW;
                            lastKnownX = player.posX;
                            lastKnownZ = player.posZ;
                        }
                        bool killed = target->health <= 0.0f;
                        player.ghostCooldown = GhostRules::sniperLockout(true, killed);
                        if (killed) {
                            killBot(*target);
                            player.ghostEnergy = GhostRules::addEnergy(
                                player.ghostEnergy, GhostRules::energyFromKill(false));
                            player.comboCount++;
                            player.comboTimer = GhostRules::COMBO_WINDOW;
                            if (player.comboCount > result.ghostComboPeak)
                                result.ghostComboPeak = player.comboCount;
                            if (player.cloakTimer <= 0.0f) {  // grantKillCloak
                                player.cloakTimer = GhostRules::CLOAK_KILL_DURATION;
                                player.ambushTimer = GhostRules::AMBUSH_WINDOW;
                            }
                        }
                    }
                } else {
                // Fire railgun
                player.railgunCooldown -= dt;
                if (player.railgunCooldown <= 0.0f && target && nearestDist < 50.0f) {
                    float dmg = railgun->damage * (1.0f + 0.15f * (result.railgunLevel - 1));
                    target->health -= dmg;
                    totalDamageDealt += dmg;
                    player.railgunCooldown = 1.0f / railgun->fireRate;
                    if (target->health <= 0) killBot(*target);
                }
                
                // Fire lightning
                player.lightningCooldown -= dt;
                if (player.lightningCooldown <= 0.0f && target && target->alive && nearestDist < 15.0f) {
                    float dmg = lightning->damage * (1.0f + 0.12f * (result.lightningLevel - 1));
                    // Chain to nearby bots
                    int chains = 3;
                    SimBot* current = target;
                    for (int c = 0; c < chains && current; c++) {
                        current->health -= dmg * (1.0f - c * 0.2f);
                        totalDamageDealt += dmg * (1.0f - c * 0.2f);
                        if (current->health <= 0 && current->alive) {
                            killBot(*current);
                        }
                        // Find next nearest
                        SimBot* next = nullptr;
                        float nextDist = 999.0f;
                        for (auto& bot : bots) {
                            if (!bot.alive || &bot == current) continue;
                            float d = std::sqrt((bot.posX - current->posX) * (bot.posX - current->posX) +
                                                (bot.posZ - current->posZ) * (bot.posZ - current->posZ));
                            if (d < nextDist) {
                                nextDist = d;
                                next = &bot;
                            }
                        }
                        current = next;
                    }
                    player.lightningCooldown = 1.0f / lightning->fireRate;
                }

                // Fire plasma (projectile at nearest bot; no splash in the real game)
                player.plasmaCooldown -= dt;
                if (player.plasmaCooldown <= 0.0f && target && target->alive && nearestDist < 50.0f) {
                    float dmg = plasma->damage * (1.0f + plasma->upgradeMult * (result.plasmaLevel - 1));
                    target->health -= dmg;
                    totalDamageDealt += dmg;
                    result.plasmaDamageDealt += dmg;
                    player.plasmaCooldown = 1.0f / plasma->fireRate;
                    if (target->health <= 0) killBot(*target);
                }
                }  // Arena weapons (railgun/lightning/plasma)
            }
            
            // Check wave complete
            waveComplete = true;
            for (auto& bot : bots) {
                if (bot.alive) {
                    waveComplete = false;
                    break;
                }
            }
            
            // Revive after 3 seconds
            if (!player.alive && result.deaths < 3) {
                deathTimer += dt;
                if (deathTimer >= 3.0f) {
                    player.alive = true;
                    player.health = player.maxHealth * 0.5f;
                    deathTimer = 0;
                    result.revives++;
                }
            }
        }
        
        if (!player.alive && result.deaths >= 3) {
            break;
        }
        
        // Wave complete
        result.maxWaveReached = wave;
        upgradePoints += waveCfg.upgradeReward;
        result.upgradePointsEarned += waveCfg.upgradeReward;
        
        // Spend upgrade points (auto-balance): every third purchase is a
        // health upgrade (+25 max, heal 25) like the real upgrade menu;
        // otherwise upgrade the weakest weapon. Ghost runs buy health
        // only: fireGhost damage has no weapon levels to scale (fixed
        // GhostRules damage), so Arena weapon levels would be lies here.
        if (upgradePoints >= 5) {
            purchases++;
            if (ghost || purchases % 3 == 0) {
                player.maxHealth += 25.0f;
                player.health = fminf(player.maxHealth, player.health + 25.0f);
                result.healthLevel++;
            } else if (result.railgunLevel <= result.lightningLevel && result.railgunLevel <= result.plasmaLevel) {
                result.railgunLevel++;
            } else if (result.lightningLevel <= result.plasmaLevel) {
                result.lightningLevel++;
            } else {
                result.plasmaLevel++;
            }
            upgradePoints -= 5;
            result.upgradePointsSpent += 5;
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
    printf("Max Wave Reached:    %d\n", r.maxWaveReached);
    printf("Total Kills:         %d\n", r.totalKills);
    printf("Deaths:              %d\n", r.deaths);
    printf("Revives:             %d\n", r.revives);
    printf("Game Time:           %.1f seconds (%.1f min)\n", r.gameTimeSeconds, r.gameTimeSeconds / 60.0f);
    printf("Damage Dealt:        %.0f\n", r.totalDamageDealt);
    printf("Damage Taken:        %.0f\n", r.totalDamageTaken);
    printf("Plasma Damage:       %.0f\n", r.plasmaDamageDealt);
    if (r.loadout == SimLoadout::Ghost) {
        printf("Ghost Sniper Damage: %.0f\n", r.ghostDamageDealt);
        printf("Cloak Uses:          %d\n", r.ghostCloakUses);
        printf("Combo Peak:          %d\n", r.ghostComboPeak);
    }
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
    if (r.loadout == SimLoadout::Ghost) {
        printf("Final Levels:        Ghost Sniper (fixed damage)\n");
    } else {
        printf("Final Levels:        Railgun=%d, Lightning=%d, Plasma=%d\n",
               r.railgunLevel, r.lightningLevel, r.plasmaLevel);
    }
    printf("Health Level:        %d\n", r.healthLevel);
    printf("Upgrade Points:      Earned=%d, Spent=%d\n", r.upgradePointsEarned, r.upgradePointsSpent);
    printf("=========================================\n\n");
}
