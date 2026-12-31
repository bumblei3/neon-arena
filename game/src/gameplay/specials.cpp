// specials.cpp - Arena specials + Ghost energy/abilities
#include "../ui/blitz_egg.h"
#include "../ai/bot_spawn_helpers.h"
#include "gameplay/specials.h"
#include "gameplay/balancing.h"
#include "core/game.h"
#include "gameplay/score.h"
#include "ai/bots.h"
#include "gameplay/powerups.h"
#include "gameplay/weapons.h"
#include "input/gamepad.h"
#include "gameplay/ghost_rules.h"
#include "gameplay/overclock_rules.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

// ============================================================
// ARENA SPECIALS
// ============================================================

void activateNuclearBlast(Game& game) {
    if (game.loadout != Loadout::ARENA) return;
    if (game.nuclearBlastCooldown > 0.0f) return;
    game.specialsUsed++;
    game.waveStats.special(WaveStats::NUKE);
    if (g_audio) g_audio->playNuke();
    if (g_music) g_music->dip();

    // Unified kill path (kills/score/combo/splitters/achievements
    // all count, as with every other weapon). Snapshot the count:
    // registerBotKill may append splitter minis, which this blast
    // intentionally does not chain-wipe.
    int snapshot = (int)game.bots.size();
    for (int i = 0; i < snapshot; i++) {
        Entity& bot = game.bots[(size_t)i];
        if (!bot.alive) continue;
        const bool isBoss = bot.botType == 4 || bot.isBoss;
        hurtBot(game, bot, nuclearBlastDamageFor(isBoss));
        if (bot.health <= 0.0f) {
            registerBotKill(game, game.bots[(size_t)i], WeaponType::RAILGUN, false,
                            isBoss ? game.tr("BOSS NUKED", "BOSS GENUKT") : game.tr("NUCLEAR BLAST", "NUKLEARSCHLAG"));
        } else {
            game.hitmarkerTimer = 0.25f;
        }
    }
    game.nuclearBlastCooldown = game.nuclearBlastMaxCooldown;
    game.flashScreen(0.8f, Vec3(1.0f, 0.75f, 0.45f), 2.0f);
    game.shake.add(0.8f);
    game.addShockRing(game.player.pos - Vec3(0, game.playerHeight, 0), Vec3(1.0f, 0.5f, 0.15f), 24.0f);
}

void activateTimeSlow(Game& game) {
    if (game.loadout != Loadout::ARENA) return;
    if (game.timeSlowCooldown > 0.0f) return;
    game.specialsUsed++;
    game.waveStats.special(WaveStats::TIME_SLOW);

    game.timeSlowTimer = 3.0f;
    game.timeSlowCooldown = game.timeSlowMaxCooldown;
}

void activateShield(Game& game) {
    if (game.loadout != Loadout::ARENA) return;
    if (game.shieldCooldown > 0.0f) return;
    game.specialsUsed++;
    game.waveStats.special(WaveStats::SHIELD);

    game.shieldCooldown = game.shieldMaxCooldown;
    // System Crash (overclock bug): the shield may fail; cooldown spent.
    if (game.shieldCrashChance > 0.0f &&
        (rand() % 1000) < (int)(game.shieldCrashChance * 1000.0f)) {
        addKillFeed(game, game.tr("SHIELD CRASHED", "SCHILD ABGESTÜRZT"), Vec3(1.0f, 0.3f, 0.3f));
        printf("Overclock: System Crash, shield failed\n");
        return;
    }
    game.shieldTimer = 5.0f;
    game.hasShield = true;
}

// ============================================================
// GHOST ENERGY
// ============================================================

void addGhostEnergy(Game& game, float amount) {
    game.ghostEnergy = GhostRules::addEnergy(game.ghostEnergy, amount);
}

bool spendGhostEnergy(Game& game, float amount) {
    if (!GhostRules::canActivate(game.ghostEnergy, amount, 0.0f)) return false;
    game.ghostEnergy = GhostRules::spendEnergy(game.ghostEnergy, amount);
    return true;
}

void breakCloak(Game& game) {
    if (game.cloakTimer <= 0.0f) return;
    game.cloakTimer = 0.0f;
    game.ghostAmbushActive = true;
    game.ghostAmbushTimer = GhostRules::AMBUSH_WINDOW;
    game.lastKnownPlayerX = game.player.pos.x;
    game.lastKnownPlayerZ = game.player.pos.z;
    if (game.nukePaintTimer > 0.0f) cancelNukePaint(game);
}

void grantKillCloak(Game& game) {
    if (game.loadout != Loadout::GHOST) return;
    if (game.cloakTimer > 0.0f) return;
    game.cloakTimer = GhostRules::CLOAK_KILL_DURATION;
    game.ghostAmbushActive = true;
    game.ghostAmbushTimer = GhostRules::AMBUSH_WINDOW;
}

bool notifyPlayerHit(Game& game, float damage, const Vec3* from, DeathCause::HitCause cause) {
    // MOD_SHIELD: brief invulnerability at wave start
    if (game.modifierState.shieldActive) return false;
    // Shield (Arena F) and Phase Shift (overclock) block every hit. The
    // shield used to be drawn only: hits went through it.
    if (game.hasShield || game.phaseShiftTimer > 0.0f) return false;
    if (from) game.hitDirs.add(game.player.pos.x, game.player.pos.z, from->x, from->z, damage);
    damage = MapItems::absorb(game.armor, damage);  // map pickups: armor takes 2/3
    if (cause == DeathCause::HitCause::Overclock) {
        damage = OverclockRules::drawbackDamage(game.player.health, damage);
        if (damage <= 0.0f) return false;
    }
    game.player.health -= damage;
    if (g_audio && damage > 0.0f && game.gameTime - game.lastHurtSoundTime >= kHurtSoundGap) {
        g_audio->playSFX("player_hurt");
        game.lastHurtSoundTime = game.gameTime;
    }
    game.lastHit = DeathCause::LastHit();
    game.lastHit.valid = true;
    game.lastHit.cause = cause;
    game.lastHit.damage = damage;
    if (from) {
        const float dx = from->x - game.player.pos.x, dz = from->z - game.player.pos.z;
        if (dx * dx + dz * dz >= HitDirection::MIN_SOURCE_DIST * HitDirection::MIN_SOURCE_DIST) {
            game.lastHit.hasDirection = true;
            game.lastHit.screenAngle = HitDirection::screenAngle(
                game.player.pos.x, game.player.pos.z, game.player.yaw, from->x, from->z);
        }
    }
    {
        using HC = DeathCause::HitCause;
        WaveStats::DamageKind k = WaveStats::OTHER;
        if (cause == HC::Melee || cause == HC::Tank || cause == HC::Flanker || cause == HC::Stealth) k = WaveStats::MELEE;
        else if (cause == HC::Shooter || cause == HC::Detector || cause == HC::Boss) k = WaveStats::SHOT;
        else if (cause == HC::Fall) k = WaveStats::FALL;
        else if (cause == HC::Overclock) k = WaveStats::OVERCLOCK;
        game.waveStats.damageTaken(damage, k);
        if (game.waveStats.active()) game.runTotals.hurt((int)cause, damage);
    }
    game.tookDamageThisWave = true;
    game.tookDamageThisRun = true;
    if (game.nukePaintTimer > 0.0f) cancelNukePaint(game);
    if (game.cloakTimer > 0.0f) breakCloak(game);
    game.flashScreen(HitFeel::hurtFlash(damage), Vec3(1.0f, 0.22f, 0.12f), fminf(2.0f, damage * 0.1f), true);
    game.shake.add(HitFeel::hurtShake(damage));
    if (game.padHints) GamepadInput::rumble(fminf(1.0f, 0.3f + damage * 0.02f), 140);
    return true;
}

// MOD_MIRROR: the bot whose hit got through takes damage too (modifier.h).
// Only queued here: a kill can add splitters to game.bots, and the callers
// are still looping over it.
float botFullHealth(const Game& game, const Entity& bot) {
    float full = bot.spawnHealth;
    if (full <= 0.0f) {  // split, summoned or loaded
        getBotMaxHealth(game.wave, bot.botType, full);
        full *= game.botHealthScale();
    }
    return full;
}

void botHitLanded(Game& game, int botIndex) {
    if (game.currentFusion == WaveFusion::LEECH_SWARM && botIndex >= 0 && botIndex < (int)game.bots.size() &&
        game.bots[botIndex].alive) {
        Entity& bot = game.bots[botIndex];
        const float full = botFullHealth(game, bot);
        if (bot.health < full) bot.health = fminf(full, bot.health + full * LEECH_HEAL);
    }
    if (IsModifierActive(game.modifierState, MOD_MIRROR)) game.mirrorHits.push_back(botIndex);
}

void applyMirrorHits(Game& game) {
    std::vector<int> hits;
    hits.swap(game.mirrorHits);
    for (int i : hits) {
        if (i < 0 || i >= (int)game.bots.size() || !game.bots[i].alive) continue;
        Entity& bot = game.bots[i];
        const float full = botFullHealth(game, bot);
        const float dmg = mirrorDamage(game.modifierState, full, bot.botType == 4);
        hurtBot(game, bot, dmg);
        const Vec3 silver(0.8f, 0.95f, 1.0f);
        const Vec3 chest = bot.pos + Vec3(0, 1.0f, 0);
        game.lightningArcs.push_back(LightningArc(game.player.pos + Vec3(0, -0.4f, 0), chest, silver, 0.35f, 6));
        spawnExplosion(game, chest, silver, 10);
        game.hitmarkerTimer = 0.25f;
        printf("Mirror: bot type %d takes %.0f (health %.0f)\n", bot.botType, dmg, bot.health);
        if (bot.health <= 0.0f)
            registerBotKill(game, bot, WeaponType::RAILGUN, false, game.tr("MIRROR KILL", "SPIEGEL-KILL"));
        else if (g_audio)
            g_audio->playHitAt(bot.pos.x, bot.pos.z, game.player.pos.x, game.player.pos.z);
    }
}

void registerBotKill(Game& game, Entity& bot, WeaponType weapon, bool ambush, const char* feedOverride) {
    bot.alive = false;
    bot.deathTimer = 0.0f;
    bot.deathKind = rand() % 3;
    game.kills++;
    if (weapon == WeaponType::RAILGUN) game.railKillsTotal++;
    else if (weapon == WeaponType::LIGHTNING_GUN) game.lightningKillsTotal++;
    game.waveStats.kill(feedOverride != nullptr);  // nuke, tac-nuke, chain reaction
    game.killStreak++;
    addScore(game, 10);
    game.killmarkerTimer = 0.35f;
    // MOD_VAMPIRE (+ BLOOD WELL synergy): lifesteal on kill
    int vamp = game.modifierState.vampiricHeal + game.modifierState.synergyVampiricHeal;
    if (game.currentFusion == WaveFusion::BLOOD_MOON) vamp += BLOOD_MOON_HEAL;
    if (vamp > 0 && game.player.health < game.maxHealth)
        game.player.health = fminf(game.maxHealth, game.player.health + vamp);
    if (g_audio) g_audio->playKillAt(bot.pos.x, bot.pos.z, game.player.pos.x, game.player.pos.z);

    if (feedOverride) {
        addKillFeed(game, feedOverride, Vec3(1.0f, 0.35f, 0.1f));
    } else if (bot.botType == 4) {
        addKillFeed(game, game.tr("BOSS KILLED!", "BOSS BESIEGT!"), Vec3(1.0f, 0.8f, 0.0f));
    } else if (weapon == WeaponType::GHOST_SNIPER && ambush) {
        addKillFeed(game, game.tr("GHOST ASSASSINATE", "GHOST-ATTENTAT"), Vec3(0.3f, 0.9f, 1.0f));
    } else if (weapon == WeaponType::GHOST_SNIPER) {
        addKillFeed(game, game.tr("GHOST KILL", "GHOST-KILL"), Vec3(0.2f, 0.6f, 1.0f));
    } else if (BlitzEgg::fires(game.german, weapon == WeaponType::LIGHTNING_GUN, rand())) {
        addKillFeed(game, BlitzEgg::LINE, Vec3(0.55f, 0.75f, 1.0f));
    } else {
        addKillFeed(game, "KILL", Vec3(0.0f, 1.0f, 0.5f));
    }

    {
        const HitFeel::KillLook look = HitFeel::killLook(bot.botType, bot.isBoss);
        const Vec3 color = bot.botType == 4 ? Vec3(1.0f, 0.75f, 0.2f) : weaponSparkColor(weapon);
        spawnExplosion(game, bot.pos, color, look.sparks);
        game.addShockRing(Vec3(bot.pos.x, bot.groundY, bot.pos.z), color, look.ring);
        game.shake.add(look.shake);
    }

    int dropChance = rand() % 100;
    if (dropChance < 30) {
        spawnPowerUp(game, bot.pos, rand() % 3);
    }

    if (!game.tutorialActive) {
        using AW = AchievementSystem::Weapon;
        AchievementSystem::KillEvent e;
        // Chain Reaction and nuke kills come in as RAILGUN with a feed
        // override: they do not count for a weapon.
        if (!feedOverride) {
            if (weapon == WeaponType::RAILGUN) e.weapon = AW::RAIL;
            else if (weapon == WeaponType::LIGHTNING_GUN) e.weapon = AW::LIGHTNING;
            else if (weapon == WeaponType::PLASMA_RIFLE) e.weapon = AW::PLASMA;
            else if (weapon == WeaponType::GHOST_SNIPER) e.weapon = AW::SNIPER;
        }
        if (e.weapon == AW::RAIL) game.runWeaponMask |= 1;
        if (e.weapon == AW::LIGHTNING) game.runWeaponMask |= 2;
        if (e.weapon == AW::PLASMA) game.runWeaponMask |= 4;
        e.precision = e.weapon == AW::SNIPER && ambush;
        e.comboCount = game.comboCount;
        auto& times = game.recentKillTimes;
        times.erase(std::remove_if(times.begin(), times.end(),
                                   [&](float t) { return game.gameTime - t > 1.0f; }),
                    times.end());
        times.push_back(game.gameTime);
        e.killsInLastSecond = (int)times.size();
        if (bot.botType == 4) game.runBossKills++;
        Missions::Kill mk;
        mk.lightning = e.weapon == AW::LIGHTNING;
        mk.plasma = e.weapon == AW::PLASMA;
        mk.airborne = !game.playerGrounded && !feedOverride;
        mk.ambush = e.precision;
        mk.inLastSecond = e.killsInLastSecond;
        if (Missions::onKill(game.missions, mk)) game.missionDone();
        AchievementSystem::recordKill(game.achievementProgress, e);
        AchievementSystem::checkSkillAchievements(game.achievementProgress,
            game.echoSystem ? game.echoSystem->getTriggerCount() : 0,
            game.overclock ? game.overclock->getUseCount() : 0);
    }

    if (game.loadout == Loadout::GHOST) {
        addGhostEnergy(game, GhostRules::energyFromKill(bot.botType == 5));
        game.ghostComboCount++;
        game.ghostComboTimer = game.COMBO_WINDOW;
        if (game.ghostComboCount <= game.COMBO_MAX_LEVEL) {
            game.comboBonusDamage = GhostRules::comboDamageMultiplier(game.ghostComboCount);
        }
        if (weapon == WeaponType::GHOST_SNIPER) {
            grantKillCloak(game);
        }
    }

    // Phase Shift (overclock): invulnerable for a moment after a kill.
    if (game.phaseShiftKills > 0)
        game.phaseShiftTimer = OverclockRules::PHASE_TIME * game.phaseShiftKills;

    // `bot` lives in game.bots: copy what is needed before push_back can
    // move the vector (the loop below used to read bot after the first
    // mini was added).
    const Vec3 deadPos = bot.pos;
    const int splitters = bot.splitters;
    const float deadSpeed = bot.moveSpeed;
    if (splitters > 0) {
        for (int s = 0; s < splitters; s++) {
            Entity mini;
            float sAngle = (float)s / splitters * 6.28318f;
            mini.pos = deadPos + Vec3(cosf(sAngle) * 2.0f, 0.0f, sinf(sAngle) * 2.0f);
            if (game.mapArena &&
                game.mapArena->collision().trace(deadPos + Vec3(0, 0.5f, 0),
                                                 mini.pos + Vec3(0, 0.5f, 0)) < 1.0f)
                mini.pos = deadPos;  // offset would be behind a wall: split in place
            mini.alive = true;
            mini.type = 1;
            mini.botType = 0;
            mini.health = 30.0f + game.wave * 3;
            mini.spawnHealth = mini.health;
            mini.moveSpeed = deadSpeed * 1.3f;
            mini.splitters = splitters - 1;
            mini.attackCooldown = randomFirstAttackDelay();  // as a spawn
            game.bots.push_back(mini);
        }
    }

    if ((game.chainBlastLevel > 0 || game.currentFusion == WaveFusion::GLASS_RAIN) && !game.inChainBlast) chainBlast(game, deadPos);
}

// Chain Reaction (overclock): the killed bot bursts. Damage pass by
// index first, then the kills (registerBotKill may push_back); a burst
// kill does not burst again.
void chainBlast(Game& game, Vec3 at) {
    using namespace OverclockRules;
    const float dmg = BLAST_DAMAGE * std::max(1, game.chainBlastLevel) * game.playerDamageScale();
    const float r2 = BLAST_RADIUS * BLAST_RADIUS;
    spawnExplosion(game, at, Vec3(1.0f, 0.3f, 0.9f), 24);
    int burstHits = 0;
    std::vector<int> killIdx;
    for (int i = 0; i < (int)game.bots.size(); i++) {
        Entity& b = game.bots[i];
        if (!b.alive) continue;
        const Vec3 d = b.pos - at;
        if (d.x * d.x + d.y * d.y + d.z * d.z > r2) continue;
        if (game.mapArena && game.mapArena->collision().trace(at + Vec3(0, 0.5f, 0),
                                                              b.pos + Vec3(0, 0.5f, 0)) < 1.0f)
            continue;  // a wall between
        hurtBot(game, b, dmg * bossDamageTakenScale(b));
        burstHits++;
        if (b.health <= 0.0f) killIdx.push_back(i);
    }
    if (game.chainBlastHurtsPlayer) {  // Friendly Fire (overclock bug)
        const Vec3 d = game.player.pos - at;
        if (d.x * d.x + d.z * d.z <= r2)
            notifyPlayerHit(game, BLAST_SELF_DAMAGE, &at, DeathCause::HitCause::Overclock);
    }
    printf("Overclock: Chain Reaction hit %d bots, %d killed\n", burstHits, (int)killIdx.size());
    game.inChainBlast = true;
    for (int idx : killIdx)
        if (idx < (int)game.bots.size() && game.bots[idx].alive)
            registerBotKill(game, game.bots[idx], WeaponType::RAILGUN, false, game.tr("CHAIN REACTION", "KETTENREAKTION"));
    game.inChainBlast = false;
}

// ============================================================
// GHOST SPECIALS
// ============================================================

void activateScannerSweep(Game& game) {
    if (game.loadout != Loadout::GHOST) return;
    if (!GhostRules::canActivate(game.ghostEnergy, game.SCANNER_COST, game.scannerCooldown)) return;
    if (!spendGhostEnergy(game, game.SCANNER_COST)) return;
    game.waveStats.special(WaveStats::SCANNER);

    game.scannerTimer = GhostRules::SCANNER_VISUAL;
    game.scannerCooldown = game.scannerMaxCooldown;
    for (auto& bot : game.bots) {
        if (!bot.alive) continue;
        float dist = (game.player.pos - bot.pos).length();
        if (dist > GhostRules::SCANNER_RADIUS) continue;
        bot.ghostMarked = 1;
        bot.ghostMarkTimer = (bot.botType == 5)
            ? GhostRules::SCANNER_MARK_STEALTH
            : GhostRules::SCANNER_MARK;
    }
    if (g_audio) g_audio->playWaveComplete();
}

void activateEMPBlast(Game& game) {
    if (game.loadout != Loadout::GHOST) return;
    if (!GhostRules::canActivate(game.ghostEnergy, game.EMP_COST, game.empCooldown)) return;
    if (!spendGhostEnergy(game, game.EMP_COST)) return;
    game.waveStats.special(WaveStats::EMP);

    game.empTimer = GhostRules::EMP_VISUAL;
    game.empCooldown = game.empMaxCooldown;
    game.empStunTimer = GhostRules::EMP_STUN;

    for (auto& bot : game.bots) {
        if (!bot.alive) continue;
        float dist = (game.player.pos - bot.pos).length();
        if (dist >= GhostRules::EMP_RADIUS) continue;
        BotAI::setState(bot.aiState, BotAI::State::STUNNED);
        bot.aiState.stunDuration = GhostRules::EMP_STUN;
        bot.aiState.stateTimer = 0.0f;
    }

    for (auto& proj : game.projectiles) {
        if (proj.fromPlayer) continue;
        if ((proj.pos - game.player.pos).length() < GhostRules::EMP_RADIUS) {
            proj.life = 0.0f;
        }
    }
    if (g_audio) g_audio->playExplosion();
}

void cancelNukePaint(Game& game) {
    game.nukePaintTimer = 0.0f;
}

void activateTacNuke(Game& game) {
    if (game.loadout != Loadout::GHOST) return;
    if (game.nukePaintTimer > 0.0f || game.nukeInboundTimer > 0.0f) return;
    if (!GhostRules::canActivate(game.ghostEnergy, game.NUKE_COST, game.nukeCooldown)) return;
    if (!spendGhostEnergy(game, game.NUKE_COST)) return;
    game.waveStats.special(WaveStats::TAC_NUKE);

    Vec3 forward(
        sinf(game.player.yaw) * cosf(game.player.pitch),
        -sinf(game.player.pitch),
        -cosf(game.player.yaw) * cosf(game.player.pitch)
    );
    Vec3 dir = forward.normalized();
    GhostRules::groundAim(
        game.player.pos.x, game.player.pos.y, game.player.pos.z,
        dir.x, dir.y, dir.z,
        GhostRules::NUKE_MAX_AIM, game.arenaSize,
        &game.nukeX, &game.nukeZ);

    game.nukePaintTimer = GhostRules::NUKE_PAINT;
    game.nukePaintOriginX = game.player.pos.x;
    game.nukePaintOriginZ = game.player.pos.z;
    if (g_audio) g_audio->playWaveComplete();
}

void detonateTacNuke(Game& game) {
    Vec3 epicenter(game.nukeX, 0.5f, game.nukeZ);
    spawnExplosion(game, epicenter, Vec3(1.0f, 0.25f, 0.05f), 80);
    game.nukeFlashTimer = 0.6f;
    game.flashScreen(1.0f, Vec3(1.0f, 1.0f, 1.0f), 4.0f);
    game.shake.add(1.0f);
    game.addShockRing(Vec3(game.nukeX, 0.0f, game.nukeZ), Vec3(1.0f, 0.35f, 0.1f), 14.0f);
    if (g_audio) g_audio->playNukeAt(game.nukeX, game.nukeZ, game.player.pos.x, game.player.pos.z);
    if (g_music) g_music->dip();

    if (GhostRules::inNukeRadius(game.player.pos.x, game.player.pos.z, game.nukeX, game.nukeZ)) {
        const Vec3 nukeAt(game.nukeX, 0.5f, game.nukeZ);
        notifyPlayerHit(game, GhostRules::NUKE_SELF_DAMAGE, &nukeAt, DeathCause::HitCause::Nuke);
    }

    for (int i = 0; i < (int)game.bots.size(); i++) {
        Entity& bot = game.bots[i];
        if (!bot.alive) continue;
        if (!GhostRules::inNukeRadius(bot.pos.x, bot.pos.z, game.nukeX, game.nukeZ)) continue;
        bool isBoss = (bot.botType == 4 || bot.isBoss);
        hurtBot(game, bot, GhostRules::nukeDamageFor(isBoss));
        if (bot.health <= 0.0f) {
            registerBotKill(game, bot, WeaponType::RAILGUN, false, isBoss ? game.tr("BOSS NUKED", "BOSS GENUKT") : game.tr("NUKED", "GENUKT"));
        }
    }

    for (auto& bot : game.bots) {
        if (bot.aiState.state == BotAI::State::EVADE) {
            BotAI::setState(bot.aiState, BotAI::State::HUNT);
        }
    }
}

void activateCloak(Game& game) {
    if (game.loadout != Loadout::GHOST) return;
    if (!GhostRules::canActivate(game.ghostEnergy, game.CLOAK_COST, game.cloakCooldown)) return;
    if (!spendGhostEnergy(game, game.CLOAK_COST)) return;
    game.waveStats.special(WaveStats::CLOAK);

    game.cloakTimer = GhostRules::CLOAK_DURATION;
    game.cloakCooldown = game.cloakMaxCooldown;
    game.lastKnownPlayerX = game.player.pos.x;
    game.lastKnownPlayerZ = game.player.pos.z;
    if (g_audio) g_audio->playHit();
}

// ============================================================
// UPDATE
// ============================================================

void updateSpecials(float dt, Game& game) {
    if (game.nuclearBlastCooldown > 0.0f)
        game.nuclearBlastCooldown -= dt;
    if (game.timeSlowCooldown > 0.0f)
        game.timeSlowCooldown -= dt;
    if (game.shieldCooldown > 0.0f)
        game.shieldCooldown -= dt;

    if (game.scannerCooldown > 0.0f)
        game.scannerCooldown -= dt;
    if (game.empCooldown > 0.0f)
        game.empCooldown -= dt;
    if (game.nukeCooldown > 0.0f)
        game.nukeCooldown -= dt;
    if (game.cloakCooldown > 0.0f)
        game.cloakCooldown -= dt;
    if (game.nukeFlashTimer > 0.0f)
        game.nukeFlashTimer -= dt;
    if (game.detectorSwarmTimer > 0.0f)
        game.detectorSwarmTimer -= dt;

    if (game.timeSlowTimer > 0.0f)
        game.timeSlowTimer -= dt;

    if (game.shieldTimer > 0.0f) {
        game.shieldTimer -= dt;
        if (game.shieldTimer <= 0.0f)
            game.hasShield = false;
    }

    if (game.scannerTimer > 0.0f)
        game.scannerTimer -= dt;

    for (auto& bot : game.bots) {
        if (bot.ghostMarked) {
            bot.ghostMarkTimer -= dt;
            if (bot.ghostMarkTimer <= 0.0f) {
                bot.ghostMarked = 0;
            }
        }
    }

    if (game.empTimer > 0.0f)
        game.empTimer -= dt;
    if (game.empStunTimer > 0.0f)
        game.empStunTimer -= dt;

    if (game.nukePaintTimer > 0.0f) {
        if (!game.player.alive || game.player.health <= 0.0f) {
            cancelNukePaint(game);
        } else {
            float mdx = game.player.pos.x - game.nukePaintOriginX;
            float mdz = game.player.pos.z - game.nukePaintOriginZ;
            if (mdx * mdx + mdz * mdz > GhostRules::NUKE_MOVE_CANCEL * GhostRules::NUKE_MOVE_CANCEL) {
                cancelNukePaint(game);
            } else {
                game.nukePaintTimer -= dt;
                if (game.nukePaintTimer <= 0.0f) {
                    game.nukePaintTimer = 0.0f;
                    game.nukeInboundTimer = GhostRules::NUKE_INBOUND;
                    game.nukeCooldown = game.nukeMaxCooldown;
                    for (auto& bot : game.bots) {
                        if (!bot.alive) continue;
                        if (bot.aiState.state == BotAI::State::STUNNED) continue;
                        BotAI::setState(bot.aiState, BotAI::State::EVADE);
                        bot.aiState.evadeX = game.nukeX;
                        bot.aiState.evadeZ = game.nukeZ;
                    }
                    if (g_audio) g_audio->playExplosion();
                }
            }
        }
    }

    if (game.nukeInboundTimer > 0.0f) {
        game.nukeInboundTimer -= dt;
        if (game.nukeInboundTimer <= 0.0f) {
            game.nukeInboundTimer = 0.0f;
            detonateTacNuke(game);
        }
    }

    if (game.cloakTimer > 0.0f) {
        game.cloakTimer -= dt;
        if (game.cloakTimer <= 0.0f) {
            game.cloakTimer = 0.0f;
            game.ghostAmbushActive = true;
            game.ghostAmbushTimer = GhostRules::AMBUSH_WINDOW;
            game.lastKnownPlayerX = game.player.pos.x;
            game.lastKnownPlayerZ = game.player.pos.z;
        }
    } else if (game.ghostAmbushActive) {
        game.ghostAmbushTimer -= dt;
        if (game.ghostAmbushTimer <= 0.0f) {
            game.ghostAmbushActive = false;
            game.ghostAmbushTimer = 0.0f;
        }
    }

    if (game.ghostComboTimer > 0.0f)
        game.ghostComboTimer -= dt;
    else if (game.ghostComboCount > 0) {
        game.ghostComboCount = 0;
        game.comboBonusDamage = 1.0f;
    }
}

// ============================================================
// RENDER
// ============================================================

void renderGhostEnergyBar(Game& game) {
    if (game.loadout != Loadout::GHOST) return;

    // NDC layout via drawQuad. (The old version used glBegin with pixel
    // coordinates — dead code in a GL3 core-profile context, so the
    // energy bar simply never rendered.)
    float x = -0.95f, y = 0.50f, barW = 0.5f, barH = 0.028f;

    auto quad = [&](float x0, float y0, float x1, float y1, Vec3 c) {
        Vertex q[] = {
            Vertex(Vec3(x0, y0, 0), c), Vertex(Vec3(x1, y0, 0), c),
            Vertex(Vec3(x1, y1, 0), c), Vertex(Vec3(x0, y1, 0), c),
        };
        game.renderer_->drawQuad(q);
    };

    quad(x, y, x + barW, y + barH, Vec3(0.05f, 0.07f, 0.12f));

    float ratio = game.ghostEnergy / GhostRules::ENERGY_MAX;
    if (ratio > 0.0f) {
        Vec3 fillC(0.1f + (1.0f - ratio) * 0.5f, 0.4f + ratio * 0.6f, 0.9f);
        quad(x + 0.002f, y + 0.002f, x + barW * ratio - 0.002f, y + barH - 0.002f, fillC);
    }

    // Cost ticks at Scanner/EMP/Cloak/Nuke
    const float costs[] = {
        GhostRules::SCANNER_COST, GhostRules::EMP_COST,
        GhostRules::CLOAK_COST, GhostRules::NUKE_COST
    };
    for (float cost : costs) {
        float tx = x + barW * (cost / GhostRules::ENERGY_MAX);
        quad(tx - 0.0015f, y, tx + 0.0015f, y + barH, Vec3(1.0f, 1.0f, 1.0f));
    }

    char buf[40];
    snprintf(buf, sizeof(buf), game.tr("ENERGY %.0f/%.0f", "ENERGIE %.0f/%.0f"), game.ghostEnergy, GhostRules::ENERGY_MAX);
    // Large: under the bar, or it would reach the middle of the view.
    game.menuText_.drawText(buf, game.largeHud ? x : x + barW + 0.03f, game.largeHud ? y - 0.055f : y + 0.004f, 0.55f, Vec3(0.0f, 1.0f, 0.8f));

    if (game.nukePaintTimer > 0.0f) {
        char nbuf[40];
        snprintf(nbuf, sizeof(nbuf), game.tr("DESIGNATING %.1f", "MARKIERE %.1f"), game.nukePaintTimer);
        game.menuText_.drawText(nbuf, x, y + 0.045f, 0.6f, Vec3(1.0f, 0.3f, 0.1f));
    } else if (game.nukeInboundTimer > 0.0f) {
        char nbuf[40];
        snprintf(nbuf, sizeof(nbuf), game.tr("NUKE INBOUND %d", "NUKE IM ANFLUG %d"), (int)ceilf(game.nukeInboundTimer));
        game.menuText_.drawText(nbuf, x, y + 0.045f, 0.6f, Vec3(1.0f, 0.15f, 0.05f));
    } else if (game.cloakTimer > 0.0f) {
        char cloakBuf[32];
        snprintf(cloakBuf, sizeof(cloakBuf), game.tr("CLOAKED %.1fs", "GETARNT %.1fs"), game.cloakTimer);
        game.menuText_.drawText(cloakBuf, x, y + 0.045f, 0.6f, Vec3(0.4f, 0.9f, 1.0f));
    } else if (game.ghostAmbushActive) {
        game.menuText_.drawText(game.tr("AMBUSH", "HINTERHALT"), x, y + 0.045f, 0.6f, Vec3(1.0f, 0.5f, 0.2f));
    } else if (game.detectorSwarmTimer > 0.0f) {
        game.menuText_.drawText(game.tr("DETECTED", "ENTDECKT"), x, y + 0.045f, 0.6f, Vec3(1.0f, 0.2f, 0.2f));
    }
}

void renderSpecialEffects(Game& game) {
    if (game.hasShield) {
        // Horizontal ring around the player (old code drew a glVertex2f
        // circle in world XZ-as-XY — dead in core profile anyway)
        Vec3 shieldCol(0.2f, 0.6f, 1.0f);
        Vertex ring[36];
        for (int i = 0; i < 36; i++) {
            float a = (float)i / 36.0f * 6.28318f;
            ring[i] = Vertex(Vec3(game.player.pos.x + cosf(a) * 2.2f,
                                  game.player.pos.y + 0.2f,
                                  game.player.pos.z + sinf(a) * 2.2f), shieldCol);
        }
        game.renderer_->drawLineLoop(ring, 36, shieldCol * 0.5f);
    }

    if (game.cloakTimer > 0.0f) {
        float pulse = 0.15f + 0.1f * sinf(game.gameTime * 8.0f);
        Vec3 cloakCol(0.3f, 0.8f, 1.0f);
        Vertex ring[36];
        for (int i = 0; i < 36; i++) {
            float a = (float)i / 36.0f * 6.28318f;
            float px = game.player.pos.x + cosf(a) * 1.4f;
            float pz = game.player.pos.z + sinf(a) * 1.4f;
            ring[i] = Vertex(Vec3(px, game.player.pos.y, pz), cloakCol);
        }
        game.renderer_->drawLineLoop(ring, 36, cloakCol * (0.5f + pulse * 2.0f));
    }

    if (game.scannerTimer > 0.0f) {
        float alpha = game.scannerTimer / GhostRules::SCANNER_VISUAL;
        Vec3 scanCol(1.0f, 0.3f, 0.8f);
        float radius = GhostRules::SCANNER_RADIUS * (1.0f - alpha);
        Vertex ring[72];
        for (int i = 0; i < 72; i++) {
            float a = (float)i / 72.0f * 6.28318f;
            float px = game.player.pos.x + cosf(a) * radius;
            float pz = game.player.pos.z + sinf(a) * radius;
            ring[i] = Vertex(Vec3(px, game.player.pos.y + 1.0f, pz), scanCol);
        }
        game.renderer_->drawLineLoop(ring, 72, scanCol * (0.25f + 0.75f * alpha));
    }

    if (game.empTimer > 0.0f) {
        float alpha = game.empTimer / GhostRules::EMP_VISUAL;
        Vec3 empCol(0.3f, 0.5f, 1.0f);
        float radius = GhostRules::EMP_RADIUS * (1.0f - alpha * 0.3f);
        Vertex ring[72];
        for (int i = 0; i < 72; i++) {
            float a = (float)i / 72.0f * 6.28318f;
            float px = game.player.pos.x + cosf(a) * radius;
            float pz = game.player.pos.z + sinf(a) * radius;
            ring[i] = Vertex(Vec3(px, 0.5f, pz), empCol);
        }
        game.renderer_->drawLineLoop(ring, 72, empCol * (0.25f + 0.75f * alpha));
    }

    if (game.nukePaintTimer > 0.0f || game.nukeInboundTimer > 0.0f) {
        bool inbound = game.nukeInboundTimer > 0.0f;
        float pulse = inbound
            ? (0.5f + 0.5f * sinf(game.gameTime * 12.0f))
            : (0.35f + 0.25f * sinf(game.gameTime * 6.0f));
        Vec3 nukeCol(1.0f, 0.15f, 0.05f);
        Vertex beam[] = {
            Vertex(Vec3(game.nukeX, 40.0f, game.nukeZ), nukeCol),
            Vertex(Vec3(game.nukeX, 0.0f, game.nukeZ), nukeCol),
        };
        game.renderer_->drawLineLoop(beam, 2, nukeCol * (0.3f + 0.7f * pulse));

        float radius = inbound ? GhostRules::NUKE_RADIUS : 4.0f + (1.0f - game.nukePaintTimer / GhostRules::NUKE_PAINT) * 6.0f;
        Vertex ring[48];
        for (int i = 0; i < 48; i++) {
            float a = (float)i / 48.0f * 6.28318f;
            ring[i] = Vertex(Vec3(game.nukeX + cosf(a) * radius, 0.2f, game.nukeZ + sinf(a) * radius), nukeCol);
        }
        game.renderer_->drawLineLoop(ring, 48, nukeCol * (0.3f + 0.7f * pulse));
    }
}

static constexpr float kReadyFlash = 0.7f;  // s

// The specials of the kit in HUD order (also PadCombat::SPECIAL1..4).
struct SpecialBox {
    std::string key;
    const char* name;
    float wait;  // 0 ready .. 1 just used (or no energy)
};

int specialBoxes(const Game& game, SpecialBox out[4]) {
    const auto wait = [](float cooldown, float most) { return cooldown > 0.0f ? fminf(1.0f, cooldown / most) : 0.0f; };
    // Ghost's also need energy: they used to look ready without it.
    const auto ghost = [&](float cooldown, float most, float cost) {
        return fmaxf(wait(cooldown, most), fmaxf(0.0f, 1.0f - game.ghostEnergy / cost));
    };
    int n;
    int bind;
    if (game.loadout == Loadout::GHOST) {
        out[0] = {"", "SCAN", ghost(game.scannerCooldown, game.scannerMaxCooldown, game.SCANNER_COST)};
        out[1] = {"", "EMP", ghost(game.empCooldown, game.empMaxCooldown, game.EMP_COST)};
        out[2] = {"", "NUKE", ghost(game.nukeCooldown, game.nukeMaxCooldown, game.NUKE_COST)};
        out[3] = {"", game.tr("CLOAK", "TARNUNG"), ghost(game.cloakCooldown, game.cloakMaxCooldown, game.CLOAK_COST)};
        n = 4;
        bind = Game::BIND_SCAN;
    } else {
        out[0] = {"", game.tr("BLAST", "EXPLOSION"), wait(game.nuclearBlastCooldown, game.nuclearBlastMaxCooldown)};
        out[1] = {"", game.tr("SLOW", "ZEITLUPE"), wait(game.timeSlowCooldown, game.timeSlowMaxCooldown)};
        out[2] = {"", game.tr("SHIELD", "SCHILD"), wait(game.shieldCooldown, game.shieldMaxCooldown)};
        n = 3;
        bind = Game::BIND_BLAST;
    }
    for (int i = 0; i < n; i++) {
        const SDL_Scancode sc = game.binds[bind + i];
        if (game.padHints) out[i].key = game.padLabel(PadCombat::SPECIAL1 + i);
        else if (sc == SDL_SCANCODE_I && bind + i == Game::BIND_NUKE) out[i].key = "N";  // both work, N is the one to remember
        else out[i].key = SDL_GetScancodeName(sc);
        if (out[i].key.empty()) out[i].key = "?";
    }
    return n;
}

void updateSpecialsHUD(Game& game, float dt) {
    SpecialBox box[4];
    const int n = specialBoxes(game, box);
    for (int i = 0; i < n; i++) {
        const bool ready = box[i].wait <= 0.0f;
        if (game.specialFlash[i] > 0.0f) game.specialFlash[i] -= dt;
        if (ready && !game.specialWasReady[i]) game.specialFlash[i] = kReadyFlash;
        game.specialWasReady[i] = ready;
    }

    const bool ghost = game.loadout == Loadout::GHOST;
    SpecialTips::Tip now = SpecialTips::NONE;
    if (!game.tutorialActive && !game.waveComplete && !game.gameOver && game.stealthHintTimer <= 0.0f &&
        !game.hasShield && game.cloakTimer <= 0.0f && game.empStunTimer <= 0.0f) {
        int nearBots = 0;
        for (const auto& b : game.bots)
            if (b.alive && (b.pos - game.player.pos).length() < SpecialTips::kNear) nearBots++;
        now = SpecialTips::pick(ghost, nearBots, game.player.health / game.maxHealth,
                                box[ghost ? 1 : 0].wait <= 0.0f, box[ghost ? 3 : 2].wait <= 0.0f);
    }
    game.specialTip.update(now, dt);
}

void renderSpecialsHUD(Game& game) {
    game.hudGroup(-0.97f, 0.97f);
    renderGhostEnergyBar(game);
    game.hudGroup(-0.63f, -1.3f);  // clear of the health bar, which grows toward it

    SpecialBox box[4];
    const int n = specialBoxes(game, box);
    const SpecialTips::Tip tip = game.specialTip.tip;
    const int tipped = tip == SpecialTips::NONE ? -1
                     : tip == SpecialTips::BLAST ? 0 : tip == SpecialTips::EMP ? 1 : tip == SpecialTips::SHIELD ? 2 : 3;

    // NDC layout along the bottom edge, clear of the health bar (left,
    // x -0.8..-0.4 at y -0.85) and the right-aligned weapon text.
    // Three boxes stand wider: EXPLOSION and ZEITLUPE side by side.
    const float boxSize = 0.09f, pitch = n > 3 ? 0.17f : 0.23f, startX = n > 3 ? -0.33f : -0.31f;
    const float y = -0.80f; // bottom edge

    auto quad = [&](float x0, float y0, float x1, float y1, Vec3 c) {
        Vertex q[] = {
            Vertex(Vec3(x0, y0, 0), c), Vertex(Vec3(x1, y0, 0), c),
            Vertex(Vec3(x1, y1, 0), c), Vertex(Vec3(x0, y1, 0), c),
        };
        game.renderer_->drawQuad(q);
    };

    for (int i = 0; i < n; i++) {
        const float x = startX + i * pitch;
        const bool ready = box[i].wait <= 0.0f;
        // Ready: bright frame, white for a moment when it gets ready,
        // pulsing while the tip names it. Not ready: grey, filling up.
        float glow = ready ? fmaxf(0.0f, game.specialFlash[i] / kReadyFlash) : 0.0f;
        if (ready && i == tipped) glow = 0.5f + 0.5f * sinf(game.gameTime * 10.0f);
        const Vec3 on = Vec3(0.0f, 0.8f, 0.75f) * (1.0f - glow) + Vec3(1.0f, 1.0f, 0.9f) * glow;
        const float b = 0.005f + 0.007f * glow, bx = b * 0.5625f;  // frame, as wide as high
        quad(x - bx, y - b, x + boxSize + bx, y + boxSize + b, ready ? on : Vec3(0.18f, 0.19f, 0.24f));
        quad(x, y, x + boxSize, y + boxSize, ready ? Vec3(0.04f, 0.18f, 0.20f) : Vec3(0.08f, 0.09f, 0.14f));
        if (!ready) quad(x, y, x + boxSize, y + boxSize * (1.0f - box[i].wait), Vec3(0.20f, 0.22f, 0.29f));

        // "RB", "D-L" and "Left Shift" have to fit too.
        const float scale = fminf(0.9f, 0.9f * (boxSize - 0.012f) / game.menuText_.getTextWidth(box[i].key, 0.9f));
        const float tw = game.menuText_.getTextWidth(box[i].key, scale);
        // Orbitron at scale 0.9: caps run from 0.022 to 0.065 above y,
        // so y = box middle - 0.0435 centres the letter in the box.
        game.menuText_.drawText(box[i].key, x + boxSize * 0.5f - tw * 0.5f, y + boxSize * 0.5f - 0.0483f * scale, scale,
                                ready ? Vec3(1.0f, 1.0f, 0.8f) : Vec3(0.5f, 0.5f, 0.5f));
        const float nw = game.menuText_.getTextWidth(box[i].name, 0.5f);
        game.menuText_.drawText(box[i].name, x + boxSize * 0.5f - nw * 0.5f, y - 0.058f, 0.5f,
                                ready ? on : Vec3(0.45f, 0.46f, 0.5f));
    }
    game.hudGroupEnd();

    if (tipped >= 0 && tipped < n) {
        const char* why = tip == SpecialTips::BLAST    ? game.tr("CLEARS THEM ALL", "RÄUMT ALLE WEG")
                          : tip == SpecialTips::SHIELD ? game.tr("5 S WITHOUT DAMAGE", "5 S KEIN SCHADEN")
                          : tip == SpecialTips::EMP    ? game.tr("STUNS THEM", "BETÄUBT SIE")
                                                       : game.tr("THEY LOSE YOU", "SIE VERLIEREN DICH");
        const float fade = fminf(1.0f, game.specialTip.show / 0.4f);
        game.menuText_.drawTextCentered(box[tipped].key + ": " + box[tipped].name + " - " + why, -0.52f, 1.0f,
                                    Vec3(1.0f, 0.9f, 0.35f) * fade);
    }
}
