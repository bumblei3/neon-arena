// wave_system.cpp - Wave spawning and progression implementation
// Extracted from bots.cpp (spawnWave) and Game::nextWave. The wave *state*
// (wave, waveComplete, waveBreak, modifierState) stays on Game — WaveSystem
// only owns the logic, so all other readers of those fields keep working.
#include "gameplay/wave_system.h"
#include "core/game.h"
#include "gameplay/wave_config.h"
#include "gameplay/wave_editor.h"
#include "gameplay/modifier.h"
#include "gameplay/chaos.h"
#include "gameplay/mimic.h"
#include "gameplay/balancing.h"
#include "gameplay/spawn_arc.h"
#include "gameplay/surge.h"
#include "gameplay/mod_drones.h"
#include "ai/bot_ai.h"
#include "gameplay/ghost_rules.h"
#include "ai/bot_spawn_helpers.h"
#include <cmath>
#include <cstdio>

void WaveSystem::init(Game& game) {
    (void)game;
}

void WaveSystem::nextWave(Game& game) {
    game.waveComplete = false;
    game.waveBreak = 0;
    game.tookDamageThisWave = false;

    game.arenaSize = game.baseArenaSize; // undo last wave's fusion shrink
    // Select and apply wave modifiers (from wave 5+)
    SelectModifiers(game.modifierState, game.wave + 1, game.dailyOffset,
                    game.modifierForce1, game.modifierForce2, game.mimicLevels().any(), game.modifierPlan());
    ApplyModifiers(game.modifierState);

    // MOD_OVERSHIELD: temporary overheal above maxHealth for this wave
    int bonusArmor = game.modifierState.bonusArmor + game.modifierState.synergyBonusArmor;
    if (bonusArmor > 0) {
        game.player.health = fminf(game.maxHealth + bonusArmor, game.player.health + bonusArmor);
    }

    // Stakes bought in the shop count for this one wave (stakes.h).
    game.stakesWave = game.stakesNext;
    game.stakesNext = 0;

    spawnWave(game);
    game.waveAnnounceTimer = 2.0f;
    if (game.echoSystem) game.echoSystem->startRecording();
}

// Spawn around the player in a 70-degree arc facing their view direction,
// so every wave starts visible instead of ringing the whole arena (with 2
// bots the old full-circle spawn put both at the screen edges).
// The direction the player looks, as a spawn angle (gameplay/spawn_arc.h
// turns the 70-degree arc away from a near wall).
static float spawnFront(float playerYaw) {
    return atan2f(-cosf(playerYaw), sinf(playerYaw));
}


void WaveSystem::spawnWave(Game& game) {
    game.wave++;
    game.bots.clear();
    generateCoverBlocks(game);

    game.surgesLeft = 0;
    WaveConfig config = WaveEditor::configWithOverrides(game.wave);

    if (config.isBossWave) {
        spawnBossWave(game, game.wave, config.bossCount,
                      scaledBotCount(config.minionCount, game.runDifficulty()));
    } else {
        // MOD_SWARM: double drone count
        // (half as many more when the arena shrinks; a map has no walls to move)
        const bool shrinks = !game.mapArena && FusionArenaShrinkRate(detectFusion(config.modifiers)) > 0.0f;
        int count = game.modifierState.swarmActive ? swarmBotCount(config.baseBotCount, shrinks) : config.baseBotCount;
        count = scaledBotCount(count, game.runDifficulty());  // opt-in difficulty
        spawnNormalWave(game, game.wave, count);
        game.surgesLeft = Surge::after(game.wave, game.loadout == Loadout::GHOST, false, game.modifierState.swarmActive, (config.modifiers & EnemyModifier::SPLITTER) != 0, shrinks,
                                       WaveEditor::overridden(game.wave));
        game.surgeBots = count;
    }
    applyWaveRules(game, 0);
    game.waveComplete = false;
}

// The second surge (surge.h): as many bots again, behind the ones left
// (indices into game.bots stay good), with the same rules.
void WaveSystem::spawnSurge(Game& game) {
    game.surgesLeft--;
    const size_t from = game.bots.size();
    spawnNormalWave(game, game.wave, game.surgeBots);
    applyWaveRules(game, from);
    const float botSpeed = FusionBotSpeedScale(game.currentFusion);
    for (size_t i = from; i < game.bots.size(); i++) game.bots[i].moveSpeed *= botSpeed;
    printf("Wave %d: second surge\n", game.wave);
}

// What the wave's modifiers do to the bots from index `from` on (0: the
// start of the wave).
void WaveSystem::applyWaveRules(Game& game, size_t from) {
    // MOD_CHAOS: every non-boss drone gets its own temper (chaos.h)
    if (game.modifierState.chaosActive) {
        int drones = 0, wild = 0, dull = 0;
        for (size_t i = from; i < game.bots.size(); i++) if (!game.bots[i].isBoss) drones++;
        const std::vector<int> hand = Chaos::deal(drones, game.drawRng(from ? 3 : 1));
        int next = 0;
        for (size_t i = from; i < game.bots.size(); i++) {
            Entity& bot = game.bots[i];
            if (bot.isBoss) continue;
            bot.temper = hand[next++];
            bot.health *= Chaos::healthScale(bot.temper);
            bot.moveSpeed *= Chaos::speedScale(bot.temper);
            wild += bot.temper == Chaos::WILD;
            dull += bot.temper == Chaos::DULL;
        }
        printf("Chaos: %d wild, %d dull of %d drones\n", wild, dull, drones);
    }
    // MOD_MIMIC: the non-boss drones copy one of the player's upgrades (mimic.h)
    if (game.modifierState.mimicActive) {
        const Mimic::Levels levels = game.mimicLevels();
        // A second surge copies the same one.
        const int copied = from ? game.modifierState.mimicUpgrade : Mimic::pick(levels, game.modifierState.glassActive, game.drawRng(2)());
        const float scale = Mimic::scale(copied, levels.of(copied));
        game.modifierState.mimicUpgrade = copied;
        for (size_t i = from; i < game.bots.size(); i++) {
            Entity& bot = game.bots[i];
            if (bot.isBoss) continue;
            if (copied == Mimic::DAMAGE) bot.damageScale = scale;
            if (copied == Mimic::RANGE) bot.reachScale = scale;
            if (copied == Mimic::HEALTH) bot.health *= scale;
            if (copied == Mimic::SPEED) bot.moveSpeed *= scale;
        }
        if (copied != Mimic::NONE) printf("Mimic: drones copy %s x%.2f\n", Mimic::name(copied), scale);
        else printf("Mimic: no upgrade to copy\n");
    }
    // MOD_SURGE: tougher drones; MOD_FROST: slower, frosty drones (mod_drones.h)
    if (game.modifierState.surgeActive || game.modifierState.frostActive) {
        for (size_t i = from; i < game.bots.size(); i++) {
            Entity& bot = game.bots[i];
            if (bot.isBoss) continue;
            bot.health *= ModDrones::healthScale(game.modifierState.surgeActive);
            bot.moveSpeed *= ModDrones::speedScale(game.modifierState.frostActive);
        }
    }
    // MOD_GLASS: non-boss drones die to a single hit
    if (game.modifierState.glassActive) {
        for (size_t i = from; i < game.bots.size(); i++) {
            Entity& bot = game.bots[i];
            if (!bot.isBoss) bot.health = 1.0f;
        }
    }
    for (size_t i = from; i < game.bots.size(); i++) game.bots[i].spawnHealth = game.bots[i].health;  // Mirror takes a share of it
}

void WaveSystem::spawnBossWave(Game& game, int wave_num, int boss_count, int minion_count) {
    WaveConfig config = WaveEditor::configWithOverrides(wave_num);
    int totalCount = boss_count + minion_count;

    const float radius = game.arenaSize * 0.6f;
    const float lim = game.arenaSize * 0.9f;
    const float arc = SpawnArc::centre(spawnFront(game.player.yaw), game.player.pos.x,
                                       game.player.pos.z, radius, lim, totalCount);
    for (int i = 0; i < totalCount; i++) {
        Entity bot;
        float bx, bz;
        SpawnArc::place(SpawnArc::angleFor(i, totalCount, arc), game.player.pos.x,
                        game.player.pos.z, radius, lim, bx, bz);
        bot.pos = Vec3(bx, 0.5f, bz);
        if (game.mapArena) bot.pos = game.mapArena->botSpawn(game.player.pos, i);  // map spawn points
        bot.yaw = 0;
        bot.pitch = 0;
        bot.alive = true;
        bot.type = 1;

        if (i == 0) {
            bot.botType = 4;
            bot.isBoss = true;
            bot.bossKind = (int)bossKindForWave(wave_num);  // bosses take turns (juggernaut.h)
            float health, speed;
            getBalancedBotStats(wave_num, 4, health, speed);
            bot.health = health;
            if (bot.bossKind == (int)BossKind::HIVE) bot.health *= Hive::kHealthScale;  // its drones are the threat
            bot.moveSpeed = speed;
            bot.attackCooldown = 0;
            bot.aiState.personality = BotAI::Personality::BOSS;
        } else if (wave_num >= GhostRules::DETECTOR_WAVE && i == 1) {
            bot.botType = 6;
            float health, speed;
            getBalancedBotStats(wave_num, 6, health, speed);
            bot.health = health;
            bot.moveSpeed = speed;
            applyBotModifiers(bot, config.modifiers);
            initBotAI(bot);
        } else {
            bot.botType = 0;
            float health, speed;
            getBalancedBotStats(wave_num, 0, health, speed);
            bot.health = health;
            bot.moveSpeed = speed;
            applyBotModifiers(bot, config.modifiers);
            initBotAI(bot);
        }
        // WaveEditor override factors (1.0 unless the wave is overridden)
        bot.health *= config.healthFactor * game.botHealthScale();
        bot.moveSpeed *= config.speedFactor;
        game.bots.push_back(bot);
    }
    printf("BOSS WAVE %d: Boss + %d minions! (modifiers: 0x%x)\n",
           wave_num, minion_count, static_cast<int>(config.modifiers));
    if (g_audio) g_audio->playBossWarning();
}

void WaveSystem::spawnNormalWave(Game& game, int wave_num, int bot_count) {
    WaveConfig config = WaveEditor::configWithOverrides(wave_num);
    const float radius = game.arenaSize * 0.7f;
    const float limB = game.arenaSize * 0.9f;
    const float arc = SpawnArc::centre(spawnFront(game.player.yaw), game.player.pos.x,
                                       game.player.pos.z, radius, limB, bot_count);
    for (int i = 0; i < bot_count; i++) {
        Entity bot;
        float bx, bz;
        SpawnArc::place(SpawnArc::angleFor(i, bot_count, arc), game.player.pos.x,
                        game.player.pos.z, radius, limB, bx, bz);
        bot.pos = Vec3(bx, 0.5f, bz);
        if (game.mapArena) bot.pos = game.mapArena->botSpawn(game.player.pos, i);  // map spawn points
        bot.yaw = 0;
        bot.pitch = 0;
        bot.alive = true;
        bot.type = 1;

        if (wave_num >= 3 && i == 0) {
            bot.botType = 2;
            float health, speed;
            getBalancedBotStats(wave_num, 2, health, speed);
            bot.health = health;
            bot.moveSpeed = speed;
        } else if (wave_num >= 2 && i == bot_count - 1) {
            bot.botType = 3;
            float health, speed;
            getBalancedBotStats(wave_num, 3, health, speed);
            bot.health = health;
            bot.moveSpeed = speed;
        } else if (wave_num >= 4 && i % 3 == 1) {
            bot.botType = 1;
            float health, speed;
            getBalancedBotStats(wave_num, 1, health, speed);
            bot.health = health;
            bot.moveSpeed = speed;
        } else if (wave_num >= GhostRules::DETECTOR_WAVE && i == 1) {
            bot.botType = 6;
            float health, speed;
            getBalancedBotStats(wave_num, 6, health, speed);
            bot.health = health;
            bot.moveSpeed = speed;
        } else if (wave_num >= 6 && i % 5 == 2) {
            // Stealth Bot from wave 6+
            bot.botType = 5;
            float health, speed;
            getBalancedBotStats(wave_num, 5, health, speed);
            bot.health = health;
            bot.moveSpeed = speed * 1.2f;  // Stealth bots are faster
        } else {
            bot.botType = 0;
            float health, speed;
            getBalancedBotStats(wave_num, 0, health, speed);
            bot.health = health;
            bot.moveSpeed = speed;
        }
        // WaveEditor override factors (1.0 unless the wave is overridden)
        bot.health *= config.healthFactor * game.botHealthScale();
        bot.moveSpeed *= config.speedFactor;
        applyBotModifiers(bot, config.modifiers);
        initBotAI(bot);
        game.bots.push_back(bot);
    }
    printf("Wave %d: %d bots spawned (modifiers: 0x%x)\n",
           wave_num, bot_count, static_cast<int>(config.modifiers));
}
