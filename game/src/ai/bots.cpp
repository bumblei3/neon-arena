// bots.cpp - Bot logic with State Machine AI
#include "core/game.h"
#include "gameplay/wave_config.h"
#include "ai/bot_ai.h"
#include "gameplay/balancing.h"
#include "gameplay/specials.h"
#include "gameplay/chaos.h"
#include "gameplay/ghost_rules.h"
#include "ai/bot_spawn_helpers.h"
#include "render/md3.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "ai/last_bots.h"
#include "ai/steer_around.h"
#include "gameplay/mod_drones.h"

static constexpr float kBotCoverRadius = 0.8f;  // how close a bot gets to a cover block

// getBalancedBotStats / applyBotModifiers / initBotAI / getBotMaxHealth live
// in bot_spawn_helpers.h so wave_system.cpp can share them.

// An enemy shot, tagged with the bot type that fired it (game-over cause).
static Projectile enemyShot(int botType, int botIndex, Projectile p) {
    p.sourceType = botType;
    p.sourceBot = (int16_t)botIndex;
    return p;
}

void updateBots(Game& game, float dt) {
    if (game.meleeWarnT > 0.0f) game.meleeWarnT -= dt;
    // Collect bot states for swarm AI
    std::vector<BotAI::BotState*> botStates;
    for (auto& bot : game.bots) {
        if (!bot.alive) continue;
        botStates.push_back(&bot.aiState);
    }

    // Swarm coordination (only if enough bots)
    if (botStates.size() >= 3) {
        std::vector<BotAI::BotState> botStatesValues;
        for (auto* ptr : botStates) botStatesValues.push_back(*ptr);
        BotAI::swarmUpdate(botStatesValues, game.player.pos.x, game.player.pos.z);
    }

    // Hive boss (hive.h): count its drones; with the Hive dead they die too.
    bool hiveAlive = false;
    int hiveDrones = 0;
    for (const auto& b : game.bots) {
        if (!b.alive) continue;
        if (b.botType == 4 && b.bossKind == (int)BossKind::HIVE) hiveAlive = true;
        if (b.hiveDrone) hiveDrones++;
    }
    for (auto& b : game.bots) {  // drones burn out (hive.h kDroneLife)
        if (!b.alive || !b.hiveDrone) continue;
        b.droneLife -= dt;
        if (b.droneLife <= 0.0f) {
            b.alive = false;
            b.deathTimer = 0.0f;
            spawnExplosion(game, b.pos, Vec3(0.8f, 1.0f, 0.2f), 8);
            hiveDrones--;
        }
    }
    if (!hiveAlive && hiveDrones > 0) {
        for (auto& b : game.bots) {
            if (!b.alive || !b.hiveDrone) continue;
            b.alive = false;
            b.deathTimer = 0.0f;
            spawnExplosion(game, b.pos, Vec3(0.8f, 1.0f, 0.2f), 12);
        }
        hiveDrones = 0;
    }
    const int hiveMaxDrones = scaledBotCount(Hive::kMaxDrones, difficultyFromInt(game.difficulty));
    std::vector<Entity> summoned;  // drones released this frame (appended after the loop)

    bool playerIsMoving = (std::abs(game.player.vx) > 0.1f || std::abs(game.player.vz) > 0.1f);
    bool swarmCalled = game.detectorSwarmTimer > 0.0f;
    bool cloaked = game.cloakTimer > 0.0f && !swarmCalled;

    for (auto& bot : game.bots) {
        if (!bot.alive) {
            bot.deathTimer += dt; // MD3 corpse animation clock
            continue;
        }
        if (bot.flashTimer > 0.0f) bot.flashTimer -= dt;

        // Regeneration modifier
        if (bot.vy > 0.5f) {
            const float full = botFullHealth(game, bot);
            if (bot.health < full)
                bot.health = fminf(full, bot.health + (1.0f + full * FusionBotRegenShare(game.currentFusion)) * dt);
        }
        if (bot.freezePause > 0.0f) bot.freezePause -= dt;

        // Apply fusion effects to bot AI
        BotAI::applyFusion(bot.aiState, game.currentFusion, dt);

        if (game.nukeInboundTimer > 0.0f && bot.aiState.state != BotAI::State::STUNNED) {
            BotAI::setState(bot.aiState, BotAI::State::EVADE);
            bot.aiState.evadeX = game.nukeX;
            bot.aiState.evadeZ = game.nukeZ;
        }

        bool hide = cloaked;
        if (bot.botType == 6) hide = false;
        if (bot.botType == 4) {
            int phase = BotAI::getBossPhase(bot.aiState, game.bossHealthShare(bot), bot.bossPhase);
            // Only the Warden fights differently per phase: say so.
            if (bot.bossKind == (int)BossKind::WARDEN) {
                if (HitFeel::phaseEntered((int)bot.bossPhase, phase)) {
                    const Vec3 hot = phase == 2 ? Vec3(1.0f, 0.8f, 0.2f) : phase == 3 ? Vec3(1.0f, 0.5f, 0.1f) : Vec3(1.0f, 0.2f, 0.15f);
                    addKillFeed(game, std::string("WARDEN: PHASE ") + std::to_string(phase), hot);
                    spawnExplosion(game, bot.pos + Vec3(0, 1.5f, 0), hot, 40);
                    game.addShockRing(Vec3(bot.pos.x, bot.groundY, bot.pos.z), hot, 6.0f);
                    game.shake.add(0.45f);
                    if (g_audio) g_audio->playBossWarning();
                    printf("Warden: phase %d (health %.0f)\n", phase, bot.health);
                }
                if (phase > (int)bot.bossPhase) bot.bossPhase = (float)phase;
            }
            if (phase >= 3) hide = false;
        }
        GhostRules::HuntPos hunt = GhostRules::huntPosition(
            hide, game.player.pos.x, game.player.pos.z,
            game.lastKnownPlayerX, game.lastKnownPlayerZ);

        // A glass drone (one hit, 1 HP) is not hurt: measured against the
        // usual health it fled for good from the start, and on a map the
        // wave did not end (hydronex, wave 23).
        const bool glass = game.modifierState.glassActive && !bot.isBoss && bot.botType != 4;
        const float aiMaxHealth = glass ? bot.health : 100.0f + game.wave * 10;
        // Update AI state machine — cloaked players are hunted at last known pos
        BotAI::update(bot.aiState, dt,
                      hunt.x, hunt.z,
                      bot.pos.x, bot.pos.z,
                      bot.health, aiMaxHealth,
                      game.arenaSize, game.wave, playerIsMoving);

        if (bot.aiState.state == BotAI::State::STUNNED) {
            continue;
        }
        // Juggernaut boss (juggernaut.h): wind-up, charge, stun. It takes
        // over movement while it winds up, charges or stands stunned.
        const bool jugg = bot.botType == 4 && bot.bossKind == (int)BossKind::JUGGERNAUT;
        Juggernaut::Step jstep;
        if (jugg) {
            jstep = Juggernaut::update(bot.jugg, dt, bot.pos.x, bot.pos.z, hunt.x, hunt.z, bot.juggBlocked);
            bot.juggBlocked = false;
            const float pdx = game.player.pos.x - bot.pos.x, pdz = game.player.pos.z - bot.pos.z;
            const bool reallyThere = pdx * pdx + pdz * pdz <= (Juggernaut::kHitRadius + 0.5f) * (Juggernaut::kHitRadius + 0.5f);
            if (jstep.hitPlayer && reallyThere &&
                notifyPlayerHit(game, Juggernaut::kChargeDamage *
                                          game.botDamageScale(),
                                &bot.pos, DeathCause::causeForBotType(bot.botType)))
                botHitLanded(game, (int)(&bot - game.bots.data()));
            if (g_audio && jstep.windupStarted)
                g_audio->playSFXAtWorld("jugg_windup", bot.pos.x, bot.pos.z, game.player.pos.x, game.player.pos.z);
            if (g_audio && jstep.stunStarted)
                g_audio->playSFXAtWorld("jugg_slam", bot.pos.x, bot.pos.z, game.player.pos.x, game.player.pos.z);
        }
        const bool hive = bot.botType == 4 && bot.bossKind == (int)BossKind::HIVE;
        Hive::Step hstep;
        if (hive) {
            hstep = Hive::update(bot.hive, dt, bot.pos.x, bot.pos.z, hunt.x, hunt.z,
                                 hiveDrones + (int)summoned.size(), hiveMaxDrones);
            if (g_audio && hstep.tellStarted)
                g_audio->playSFXAtWorld("hive_summon", bot.pos.x, bot.pos.z, game.player.pos.x, game.player.pos.z);
            for (int k = 0; k < hstep.summon; k++) {
                Entity d;
                // On a map the drones come out where the Hive is (an offset
                // could land in a wall); on the flat arena beside it.
                const float a = game.gameTime * 1.7f + k * 3.14159f;
                const float off = game.mapArena ? 0.0f : 2.0f;
                d.pos = Vec3(bot.pos.x + cosf(a) * off, bot.groundY + 0.5f, bot.pos.z + sinf(a) * off);
                if (game.mapArena && bot.body.placed) d.pos = bot.body.feet;
                d.alive = true;
                d.type = 1;
                d.botType = 3;  // fast melee
                d.hiveDrone = true;
                d.droneLife = Hive::kDroneLife;
                float h, sp;
                getBalancedBotStats(game.wave, 3, h, sp);
                d.health = h * Hive::kDroneHealthScale * game.botHealthScale();
                d.moveSpeed = sp;
                initBotAI(d);
                d.attackCooldown = 0.8f;  // no hit in the first instant
                summoned.push_back(d);
            }
            if (hstep.summon > 0) spawnExplosion(game, bot.pos + Vec3(0, 2.0f, 0), Vec3(0.8f, 1.0f, 0.2f), 16);
        }
        // Last bots of a long wave: no more running or hiding, come for
        // the player (last_bots.h). A nuke still makes them evade. One that
        // "attacks" from out of its reach (a careful melee bot) comes too.
        const bool attacking = bot.aiState.state == BotAI::State::ATTACK &&
                               BotAI::shouldAttack(bot.aiState, std::hypot(hunt.x - bot.pos.x, hunt.z - bot.pos.z), bot.botType);
        if (LastBots::forceHunt(game.lastBotsT) && bot.aiState.state != BotAI::State::EVADE && !attacking) {
            bot.aiState.state = BotAI::State::HUNT;
            bot.aiState.targetX = hunt.x;
            bot.aiState.targetZ = hunt.z;
        }

        // Pathfinding: use waypoint if path is available
        float targetX = bot.aiState.targetX;
        float targetZ = bot.aiState.targetZ;
        float steerX = targetX, steerZ = targetZ;  // where to head this frame
        bool liftRide = false;
        bool otherFloor = false;  // map mode: the goal is right above or below
        NavLeap leap;  // map mode: a leap the path asks for (MapNav::steer)
        Vec3 mapGoal;  // map mode: where it wants to be

        if (game.mapArena) {
            // The flat-arena path grid knows no walls: route on the map.
            // A goal at the hunt position is the player, on the player's level.
            float hx = targetX - hunt.x, hz = targetZ - hunt.z;
            bool atPlayer = hx * hx + hz * hz < 1.5f * 1.5f;
            float goalY = atPlayer ? game.playerBody.feet.y
                                   : (bot.body.placed ? bot.body.feet.y : bot.pos.y);
            const Vec3 feet = bot.body.placed ? bot.body.feet : bot.pos;
            mapGoal = Vec3(targetX, goalY, targetZ);
            // A button door shut in the way: go and press its button.
            Vec3 errand(targetX, goalY, targetZ);
            if (bot.body.placed && game.mapArena->botErrand(bot.nav, feet, errand, dt)) {
                targetX = errand.x;
                targetZ = errand.z;
                goalY = errand.y;
            }
            float tx = targetX - bot.pos.x, tz = targetZ - bot.pos.z;
            // Under (or over) the player on another floor is not there yet:
            // the bots stood still right below the player (aggressor).
            otherFloor = std::fabs(goalY - feet.y) > 1.5f;
            Vec3 steer = game.mapArena->nav().steer(game.mapArena->collision(), bot.nav, feet,
                                                    Vec3(targetX, goalY, targetZ),
                                                    tx * tx + tz * tz > 0.5f * 0.5f || otherFloor, dt,
                                                    &leap);
            Vec3 hold;
            if (game.mapArena->liftHold(feet, hold)) {
                // Riding a lift up: stay in its middle until it is at the top.
                steer = hold;
                liftRide = true;
            } else if (!leap.go && game.mapArena->liftClear(feet, steer, hold)) {
                steer = hold;  // the lift is up: wait beside its shaft
            }
            steerX = steer.x;
            steerZ = steer.z;
        } else if (!bot.aiState.path.empty()) {
            // Follow path waypoints
            auto& wp = bot.aiState.path[0];
            float wdx = wp.first - bot.pos.x;
            float wdz = wp.second - bot.pos.z;
            float wdist = std::sqrt(wdx * wdx + wdz * wdz);
            if (wdist < 2.0f && bot.aiState.path.size() > 1) {
                bot.aiState.path.erase(bot.aiState.path.begin());
            }
            // A grid point inside a cover block is never reached: on to the next.
            auto covered = [&](const std::pair<float, float>& q) {
                for (const CoverBlock& b : game.coverBlocks)
                    if (SteerAround::inside(b, {q.first, q.second}, kBotCoverRadius)) return true;
                return false;
            };
            while (!bot.aiState.path.empty() && covered(bot.aiState.path[0])) bot.aiState.path.erase(bot.aiState.path.begin());
            targetX = bot.aiState.path.empty() ? targetX : bot.aiState.path[0].first;
            targetZ = bot.aiState.path.empty() ? targetZ : bot.aiState.path[0].second;
            steerX = targetX;
            steerZ = targetZ;
        }
        // The grid knows no cover: walk around the blocks (steer_around.h).
        if (!game.mapArena && !game.coverBlocks.empty()) {
            const SteerAround::Point p = SteerAround::next(game.coverBlocks, {bot.pos.x, bot.pos.z}, {steerX, steerZ},
                                                           kBotCoverRadius, game.arenaSize - 2.0f);
            steerX = p.x;
            steerZ = p.z;
        }

        // Move towards target: speed from the distance to the goal, heading
        // from the steer point (a map waypoint may be just 1 unit ahead).
        float dx = targetX - bot.pos.x;
        float dz = targetZ - bot.pos.z;
        float dist = std::sqrt(dx * dx + dz * dz);
        float sx = steerX - bot.pos.x, sz = steerZ - bot.pos.z;
        float sdist = std::sqrt(sx * sx + sz * sz);

        float stepX = 0.0f, stepZ = 0.0f;
        if (liftRide && sdist < 0.1f) sdist = 0.0f;  // in the lift's middle: stand
        if ((dist > 0.5f || liftRide || otherFloor) && sdist > 1e-4f) {
            float speed = bot.moveSpeed * FusionTimeSpeedScale(game.currentFusion, game.fusionTime);
            if (bot.aiState.state == BotAI::State::EVADE) speed *= 1.6f;
            else if (dist < 2.0f && !otherFloor) speed *= 0.5f;
            stepX = (sx / sdist) * speed * dt;
            stepZ = (sz / sdist) * speed * dt;
        }
        if (jugg && jstep.overrideMove) {
            stepX = jstep.vx * dt;
            stepZ = jstep.vz * dt;
        }
        if (hive && !LastBots::forceHunt(game.lastBotsT) && !Hive::spent(bot.hive)) {
            // Holds back while it has drones to release; brood spent or
            // one of the last bots: it comes for the player (normal AI).
            stepX = hstep.vx * dt;
            stepZ = hstep.vz * dt;
        }
        const float wantStep = std::sqrt(stepX * stepX + stepZ * stepZ);
        const float beforeX = bot.pos.x, beforeZ = bot.pos.z;
        if (game.mapArena) {
            // Map mode: walk the BSP (walls, stairs, gravity). New bots
            // (wave spawns, splitter minis) settle from their spawn point;
            // outside nudges to pos are folded into the move.
            if (!bot.body.placed) bot.body.feet = bot.pos + Vec3(0, 0.5f, 0);
            float ex = bot.body.placed ? bot.pos.x - bot.body.feet.x : 0.0f;
            float ez = bot.body.placed ? bot.pos.z - bot.body.feet.z : 0.0f;
            // A leap the path asks for: launched like a pad flight, so the
            // flight below runs unsteered and the path is re-planned on landing.
            if (leap.go && bot.body.grounded && !bot.body.launched) {
                MapNav::startLeap(bot.body, leap);
                stepX = stepZ = 0.0f;
            }
            const bool flying = bot.body.launched;  // jump pad / leap: no steering in the air
            if (flying) stepX = stepZ = 0.0f;
            if (bot.body.waterLevel >= 2) {  // swimming: half speed (Q3)
                stepX *= MapCollision::kSwimScale;
                stepZ *= MapCollision::kSwimScale;
            }
            game.mapArena->collision().move(bot.body, stepX + ex, stepZ + ez, dt, false,
                                            JUMP_VELOCITY, PLAYER_GRAVITY);
            if (game.mapArena->teleport(bot.body)) bot.nav = NavAgent();  // re-plan from the exit
            if (game.mapArena->jumpPad(bot.body, true) || (flying && !bot.body.launched))
                bot.nav = NavAgent();  // launched / landed: re-plan from there
            if (game.mapArena->unwedge(bot.body, true, dt)) bot.nav = NavAgent();  // out of a hole
            // Lava and slime: put back at once (the graph keeps off them);
            // swimming under a ledge with no graph near counts as stranded.
            const bool harmful = bot.body.liquid == MapCollision::kLava || bot.body.liquid == MapCollision::kSlime;
            if (bot.body.feet.y < game.mapArena->killY() || harmful ||
                game.mapArena->inLethalZone(bot.body.feet) ||  // a pit's death floor
                // Wedged or cut off for long; never while the player sees it.
                (game.mapArena->marooned(bot.body, mapGoal, dt) &&
                 game.mapArena->collision().trace(game.playerBody.feet + Vec3(0, 1.5f, 0),
                                                  bot.body.feet + Vec3(0, 1.0f, 0)) < 1.0f) ||
                game.mapArena->nav().stranded(bot.nav, bot.body.feet,
                                              bot.body.grounded || bot.body.waterLevel >= 2, dt)) {
                bot.nav = NavAgent();
                bot.body = MapBody();  // fell out or stranded: back in at a far spawn
                bot.body.feet = game.mapArena->botSpawn(game.player.pos, rand() % 8) + Vec3(0, 0.5f, 0);
            }
            bot.pos.x = bot.body.feet.x;
            bot.pos.z = bot.body.feet.z;
            bot.groundY = bot.body.feet.y;
        } else {
            bot.pos.x += stepX;
            bot.pos.z += stepZ;
            if (jugg && bot.jugg.phase == Juggernaut::Phase::CHARGE) {
                // The flat arena's edge stops a charge like a wall.
                const float lim = game.arenaSize * 0.95f;
                if (std::fabs(bot.pos.x) > lim || std::fabs(bot.pos.z) > lim) {
                    bot.pos.x = std::fmax(-lim, std::fmin(lim, bot.pos.x));
                    bot.pos.z = std::fmax(-lim, std::fmin(lim, bot.pos.z));
                    bot.juggBlocked = true;
                }
            }
        }
        if (jugg && bot.jugg.phase == Juggernaut::Phase::CHARGE && wantStep > 1e-4f) {
            // Moved well under what the charge asked for: it hit a wall.
            const float mx = bot.pos.x - beforeX, mz = bot.pos.z - beforeZ;
            if (std::sqrt(mx * mx + mz * mz) < 0.4f * wantStep) bot.juggBlocked = true;
        }

        // Rotate towards movement direction or hunt target
        if (bot.aiState.state == BotAI::State::HUNT || bot.aiState.state == BotAI::State::ATTACK) {
            float targetYaw = atan2f(hunt.x - bot.pos.x, -(hunt.z - bot.pos.z));
            bot.yaw = targetYaw;
        } else {
            float moveYaw = atan2f(dx, -dz);
            bot.yaw = moveYaw;
        }
        if (jugg && (bot.jugg.phase == Juggernaut::Phase::WINDUP || bot.jugg.phase == Juggernaut::Phase::CHARGE))
            bot.yaw = atan2f(bot.jugg.dirX, -bot.jugg.dirZ);  // faces where it will charge

        // Stealth bots (type 5): move erratically, semi-invisible
        if (bot.botType == 5) {
            if (dist < 5.0f || bot.aiState.state != BotAI::State::HUNT) {
                bot.aiState.targetX = hunt.x + (rand() % 20 - 10) * 3.0f;
                bot.aiState.targetZ = hunt.z + (rand() % 20 - 10) * 3.0f;
            }
        }

        // Hover animation (stealth bots bob faster, not overwritten)
        float hoverOffset = sinf(game.gameTime * 2.0f + bot.pos.x * 0.1f + bot.pos.z * 0.1f) * 0.3f;
        if (bot.botType == 4) hoverOffset *= 2.0f;
        if (bot.botType == 5) {
            bot.pos.y = bot.groundY + 1.0f + sinf(game.gameTime * 3.0f + bot.pos.x * 2.0f) * 0.2f;
        } else {
            bot.pos.y = bot.groundY + hoverOffset;
        }

        // Detector: red cone always tracks the real player
        if (bot.botType == 6 && game.cloakTimer > 0.0f) {
            if (GhostRules::inDetectorCone(bot.pos.x, bot.pos.z, bot.yaw,
                    game.player.pos.x, game.player.pos.z)) {
                breakCloak(game);
                game.detectorSwarmTimer = GhostRules::DETECTOR_SWARM;
                cloaked = false;
                swarmCalled = true;
                hunt = GhostRules::huntPosition(false, game.player.pos.x, game.player.pos.z,
                    game.lastKnownPlayerX, game.lastKnownPlayerZ);
            }
        }

        // Cloak breaks if a bot gets within 2m of the real player
        if (cloaked) {
            float realDist = std::sqrt(
                (game.player.pos.x - bot.pos.x) * (game.player.pos.x - bot.pos.x) +
                (game.player.pos.z - bot.pos.z) * (game.player.pos.z - bot.pos.z));
            if (GhostRules::cloakBreaksOnProximity(realDist)) {
                breakCloak(game);
                cloaked = false;
                hunt = GhostRules::huntPosition(false, game.player.pos.x, game.player.pos.z,
                    game.lastKnownPlayerX, game.lastKnownPlayerZ);
            }
        }

        // Keep bots in bounds
        if (bot.pos.x < -game.arenaSize + 2) bot.pos.x = -game.arenaSize + 2;
        if (bot.pos.x > game.arenaSize - 2) bot.pos.x = game.arenaSize - 2;
        if (bot.pos.z < -game.arenaSize + 2) bot.pos.z = -game.arenaSize + 2;
        if (bot.pos.z > game.arenaSize - 2) bot.pos.z = game.arenaSize - 2;
        game.resolveCover(bot.pos, kBotCoverRadius, 0.0f);

        // Bot attacks based on AI decision
        // Aimed shot direction. On a map the player can stand on another
        // level, so aim in 3D there; the flat arena keeps level shots.
        auto aimFrom = [&](const Vec3& muzzle) {
            float dyAim = game.mapArena ? (game.player.pos.y - 0.4f) - muzzle.y : 0.0f;
            return Vec3(hunt.x - bot.pos.x, dyAim, hunt.z - bot.pos.z).normalized();
        };
        // A melee bot closing in out of view: heard once, from its side
        // (most late Ghost damage was melee; melee strikes have no
        // wind-up to see coming). Not unmarked stealth bots (they are
        // the ones you should not hear) nor Hive drones (a swarm of them).
        if (bot.botType == 0 || bot.botType == 2 || bot.botType == 3 || (bot.botType == 5 && bot.ghostMarked)) {
            const float wx = bot.pos.x - game.player.pos.x, wz = bot.pos.z - game.player.pos.z;
            const float near = std::sqrt(wx * wx + wz * wz);
            const bool level = !game.mapArena || std::fabs(bot.groundY - game.playerBody.feet.y) < 2.0f;
            if (near > 11.0f) bot.meleeWarned = false;
            else if (near < 7.0f && level && !bot.meleeWarned && !bot.hiveDrone) {
                bot.meleeWarned = true;
                const float view = (wx * std::sin(game.player.yaw) - wz * std::cos(game.player.yaw)) / std::fmax(near, 0.01f);
                if (view < 0.5f && game.meleeWarnT <= 0.0f && g_audio) {  // more than 60 degrees off the view
                    g_audio->playSFXAtWorld("melee_near", bot.pos.x, bot.pos.z, game.player.pos.x, game.player.pos.z);
                    game.meleeWarnT = 0.4f;
                }
            }
        }
        bot.attackCooldown -= dt;
        if (BotAI::shouldAttack(bot.aiState, dist / bot.reachScale, bot.botType) && bot.attackCooldown <= 0.0f) {
            // Frenzy modifier: faster fire rate
            float fireRateMult = (bot.aiState.frenzyTimer > 0.0f) ? 0.6f : 1.0f;
            fireRateMult *= Chaos::cooldownScale(bot.temper);
            
            if (bot.botType == 0 || bot.botType == 2 || bot.botType == 3 || bot.botType == 5) {
                // Melee only if the real player is actually in range
                float realDist = std::sqrt(
                    (game.player.pos.x - bot.pos.x) * (game.player.pos.x - bot.pos.x) +
                    (game.player.pos.z - bot.pos.z) * (game.player.pos.z - bot.pos.z));
                // On a map a strike also needs the player on about the
                // same level and nothing solid between: bots under a floor
                // or behind a wall hit through it otherwise (the sim's
                // canSee rule).
                bool reach = realDist < 4.0f * bot.reachScale;
                if (reach && game.mapArena) {
                    const float dy = game.playerBody.feet.y - bot.groundY;
                    reach = std::fabs(dy) < 1.5f &&
                            game.mapArena->collision().trace(game.player.pos, Vec3(bot.pos.x, bot.groundY + 1.0f, bot.pos.z)) >= 1.0f;
                }
                // Low Gravity: a high jump clears melee (modifier.h).
                const float feetY = game.mapArena ? game.playerBody.feet.y : game.player.pos.y - game.playerHeight;
                if (aboveMelee(game.modifierState, feetY - bot.groundY, game.playerGrounded)) reach = false;
                if (reach) {
                    if (notifyPlayerHit(game, 10.0f * FusionBotDamageScale(game.currentFusion) *
                                              EarlyWaveBotDamageScale(game.wave) *
                                              game.botDamageScale() *
                                              bot.damageScale *
                                              (bot.hiveDrone ? Hive::kDroneDamageScale : 1.0f), &bot.pos,
                                    DeathCause::causeForBotType(bot.botType)))
                        botHitLanded(game, (int)(&bot - game.bots.data()));
                    bot.attackCooldown = 1.0f * fireRateMult;
                }
            }
            if (bot.botType == 1 || bot.botType == 6) {
                Vec3 muzzlePos = bot.pos + Vec3(0, 1.0f, 0);
                Vec3 toPlayerDir = aimFrom(muzzlePos);
                game.projectiles.push_back(enemyShot(bot.botType, (int)(&bot - game.bots.data()), Projectile(muzzlePos, toPlayerDir, false, WeaponType::RAILGUN, 15.0f * bot.damageScale)));
                bot.flashTimer = 0.12f;
                bot.attackCooldown = 2.0f * fireRateMult;
                if (g_audio) g_audio->playSFXAtWorld("enemy_shot", bot.pos.x, bot.pos.z, game.player.pos.x, game.player.pos.z, 0, 0.7f);
            }
            if (bot.botType == 4 && bot.bossKind == (int)BossKind::WARDEN) {
                // Boss multi-phase behavior (the Warden; the Juggernaut
                // charges and the Hive summons instead)
                // Share of the health it spawned with, difficulty included
                // (without it NORMAL and HARD changed phase too late).
                int phase = BotAI::getBossPhase(bot.aiState, game.bossHealthShare(bot), bot.bossPhase);
                
                const BossAttack atk = bossAttack(phase);
                Vec3 muzzlePos = bot.pos + Vec3(0, 2.0f, 0);
                if (phase == 1) {
                    // Spread shot: a fan centred on the player (it was a
                    // fixed fan toward -z, wherever the player was).
                    const Vec3 aim = aimFrom(muzzlePos);
                    const float base = atan2f(aim.x, -aim.z);
                    for (int i = 0; i < atk.bolts; i++) {
                        float angle = base + (i - atk.bolts / 2) * 0.3f;
                        const float flat = sqrtf(fmaxf(0.0f, 1.0f - aim.y * aim.y));  // on a map, up/down too
                        Vec3 dir = Vec3(sinf(angle) * flat, aim.y, -cosf(angle) * flat);
                        game.projectiles.push_back(enemyShot(bot.botType, (int)(&bot - game.bots.data()), Projectile(muzzlePos, dir, false, WeaponType::RAILGUN, atk.damage)));
                    }
                } else if (phase == 2) {
                    // Aimed double shot
                    Vec3 toPlayerDir = aimFrom(muzzlePos);
                    game.projectiles.push_back(enemyShot(bot.botType, (int)(&bot - game.bots.data()), Projectile(muzzlePos, toPlayerDir, false, WeaponType::RAILGUN, atk.damage)));
                    game.projectiles.push_back(enemyShot(bot.botType, (int)(&bot - game.bots.data()), Projectile(muzzlePos + Vec3(1,0,0), toPlayerDir, false, WeaponType::RAILGUN, atk.damage)));
                } else if (phase == 3) {
                    // Frenzy: rapid aimed shots
                    Vec3 toPlayerDir = aimFrom(muzzlePos);
                    game.projectiles.push_back(enemyShot(bot.botType, (int)(&bot - game.bots.data()), Projectile(muzzlePos, toPlayerDir, false, WeaponType::RAILGUN, atk.damage)));
                } else {
                    // Desperation: rain of projectiles
                    for (int i = 0; i < atk.bolts; i++) {
                        float angle = (float)i / atk.bolts * 6.28318f;
                        Vec3 dir = Vec3(sinf(angle), 0, -cosf(angle));
                        game.projectiles.push_back(enemyShot(bot.botType, (int)(&bot - game.bots.data()), Projectile(muzzlePos, dir, false, WeaponType::RAILGUN, atk.damage)));
                    }
                }
                bot.flashTimer = 0.12f;
                bot.attackCooldown = atk.cooldown * fireRateMult;
            }
        }
    }
    for (auto& d : summoned) game.bots.push_back(d);
}

// MD3 model slot per bot type (0 sarge melee/flanker/stealth,
// 1 beret shooter/detector, 2 gargoyle tank/boss; falls back to 0
// inside Md3Library when fewer models loaded).
static int md3ModelIdxForBotType(int botType) {
    if (botType == 1 || botType == 6) return 1;
    if (botType == 2 || botType == 4) return 2;
    return 0;
}

void renderSolidBots(Game& game) {
    for (auto& bot : game.bots) {
        if (!bot.alive) {
            // MD3 death animation: corpse plays out then disappears.
            // (Primitive fallback has no corpse — instant removal.)
            if (game.md3Bots && game.md3Bots->loaded() &&
                bot.deathTimer < game.md3Bots->deathDuration(bot.deathKind)) {
                float sizeMult = botModelScale(bot.botType);
                float th = 1.5707963f - bot.yaw;
                float ca = cosf(th), sa = sinf(th);
                float sc = sizeMult * 0.038f;
                // MD3 parts share a pelvis origin: lift it so the feet
                // land on the floor (game_math.h, same as the hit tests).
                float originY = botModelOriginY(bot.pos.y, bot.groundY, bot.botType);
                float m[16] = { ca * sc, 0, -sa * sc, 0,
                                0, sc, 0, 0,
                                sa * sc, 0, ca * sc, 0,
                                bot.pos.x, originY, bot.pos.z, 1 };
                game.md3Bots->draw(game.renderer_->getProjection().ptr(),
                                   game.renderer_->getView().ptr(),
                                   game.renderer_->getViewPos(), m,
                                   game.gameTime, 0.0f, Vec3(0.55f, 0.5f, 0.5f),
                                   -1, bot.deathKind, bot.deathTimer, 0.0f,
                                   md3ModelIdxForBotType(bot.botType));
            }
            continue;
        }

        float pulse = 1.0f + sinf(game.gameTime * 4.0f + bot.pos.x * 0.5f) * 0.15f;
        float s = 0.8f * pulse;
        float sizeMult = 1.0f;
        if (bot.botType == 4) sizeMult = 2.5f;
        if (bot.botType == 6) sizeMult = 1.2f;
        s *= sizeMult;

        float maxHealth;
        getBotMaxHealth(game.wave, bot.botType, maxHealth);
        float healthPct = bot.health / maxHealth;
        if (healthPct > 1.0f) healthPct = 1.0f;
        if (healthPct < 0.0f) healthPct = 0.0f;

        Vec3 botColor;
        switch (bot.botType) {
            case 0: botColor = Vec3((1.0f - healthPct) * 0.8f, healthPct * 1.0f, healthPct * 0.5f); break;
            case 1: botColor = Vec3(1.0f, 0.5f + healthPct * 0.5f, (1.0f - healthPct) * 0.3f); break;
            case 2: botColor = Vec3(0.6f + healthPct * 0.4f, (1.0f - healthPct) * 0.3f, 0.8f); break;
            case 3: botColor = Vec3(1.0f, (1.0f - healthPct) * 0.5f, (1.0f - healthPct) * 0.3f); break;
            case 4:
                botColor = Vec3(1.0f, 0.3f + healthPct * 0.4f, 0.0f);
                if (bot.bossKind == (int)BossKind::JUGGERNAUT) {
                    const float pulse = 0.5f + 0.5f * sinf(game.gameTime * 18.0f);
                    if (bot.jugg.phase == Juggernaut::Phase::WINDUP) botColor = Vec3(1.0f, 0.2f + 0.8f * pulse, 0.2f + 0.8f * pulse);
                    else if (bot.jugg.phase == Juggernaut::Phase::STUNNED) botColor = Vec3(0.2f, 0.9f, 1.0f);
                    else botColor = Vec3(0.7f, 0.15f + healthPct * 0.2f, 1.0f);
                } else if (bot.bossKind == (int)BossKind::HIVE) {
                    const float tell = Hive::tellProgress(bot.hive);
                    const float pulse = tell >= 0.0f ? 0.5f + 0.5f * sinf(game.gameTime * 20.0f) : 0.0f;
                    botColor = Vec3(0.55f + 0.45f * pulse, 1.0f, 0.15f + 0.6f * pulse);
                }
                break;
            case 5: { // Stealth Bot — dark/ transparent, scanner-detectable
                float stealthAlpha = bot.ghostMarked ? 1.0f : 0.15f;
                botColor = Vec3(0.1f, 0.1f, 0.3f) * stealthAlpha;
                break;
            }
            case 6: botColor = Vec3(1.0f, 0.15f + healthPct * 0.2f, 0.08f); break;
            default: botColor = Vec3((1.0f - healthPct) * 0.8f, healthPct * 1.0f, healthPct * 0.5f); break;
        }

        // Scanner mark: pink glow outline for marked bots
        // (drawLineLoop: the old glBegin block was dead in GL3 core)
        if (bot.ghostMarked) {
            Vec3 markColor(1.0f, 0.2f, 0.8f);
            float pulse = 0.5f + 0.5f * sinf(game.gameTime * 6.0f + bot.pos.x);
            Vertex ring[36];
            for (int i = 0; i < 36; i++) {
                float a = (float)i / 36.0f * 6.28318f;
                float rx = bot.pos.x + cosf(a) * s * 1.2f;
                float rz = bot.pos.z + sinf(a) * s * 1.2f;
                ring[i] = Vertex(Vec3(rx, bot.pos.y + 0.1f, rz), markColor);
            }
            game.renderer_->drawLineLoop(ring, 36, markColor * (0.35f + 0.65f * pulse));
        }

        // Chaos (chaos.h): red ring = wild, blue ring = dull. Stealth bots
        // show none until they are scanned.
        const bool showTemper = bot.temper != Chaos::NORMAL && (bot.botType != 5 || bot.ghostMarked);
        const Vec3 temperColor = bot.temper == Chaos::WILD ? Vec3(1.0f, 0.15f, 0.1f) : Vec3(0.25f, 0.5f, 1.0f);
        if (showTemper) {
            const float r = 1.1f + (bot.temper == Chaos::WILD ? 0.2f * sinf(game.gameTime * 12.0f) : 0.0f);
            Vertex ring[24];
            for (int i = 0; i < 24; i++) {
                const float a = (float)i / 24.0f * 6.28318f;
                ring[i] = Vertex(Vec3(bot.pos.x + cosf(a) * r, bot.groundY + 0.12f, bot.pos.z + sinf(a) * r), temperColor);
            }
            game.renderer_->drawLineLoop(ring, 24, temperColor);
            botColor = temperColor;
        }
        // Surge (amber) and Frost (icy) drones (mod_drones.h); a Chaos
        // temper shows first, stealth bots once scanned.
        Vec3 modColor;
        const bool showMod = !showTemper && !bot.isBoss && !bot.hiveDrone &&
                             (bot.botType != 5 || bot.ghostMarked) &&
                             ModDrones::look(game.modifierState.surgeActive, game.modifierState.frostActive, modColor);
        if (showMod) {
            Vertex ring[24];
            for (int i = 0; i < 24; i++) {
                const float a = (float)i / 24.0f * 6.28318f;
                ring[i] = Vertex(Vec3(bot.pos.x + cosf(a) * 1.1f, bot.groundY + 0.12f, bot.pos.z + sinf(a) * 1.1f), modColor);
            }
            game.renderer_->drawLineLoop(ring, 24, modColor);
            botColor = modColor;
        }

        // Juggernaut tells: a line on the ground where the charge will go
        // (wind-up), a spinning ring over its head while it is stunned.
        if (bot.botType == 4 && bot.bossKind == (int)BossKind::JUGGERNAUT) {
            const float gy = bot.groundY + 0.15f;
            if (bot.jugg.phase == Juggernaut::Phase::WINDUP) {
                const float len = Juggernaut::kChargeMaxDist * fminf(1.0f, bot.jugg.t / (Juggernaut::kWindup * 0.5f));
                const Vec3 c(1.0f, 0.25f, 0.2f);
                const float px = -bot.jugg.dirZ * 1.2f, pz = bot.jugg.dirX * 1.2f;  // half width
                Vertex lane[] = {
                    Vertex(Vec3(bot.pos.x + px, gy, bot.pos.z + pz), c),
                    Vertex(Vec3(bot.pos.x + px + bot.jugg.dirX * len, gy, bot.pos.z + pz + bot.jugg.dirZ * len), c),
                    Vertex(Vec3(bot.pos.x - px + bot.jugg.dirX * len, gy, bot.pos.z - pz + bot.jugg.dirZ * len), c),
                    Vertex(Vec3(bot.pos.x - px, gy, bot.pos.z - pz), c),
                };
                game.renderer_->drawLineLoop(lane, 4, c);
            } else if (bot.jugg.phase == Juggernaut::Phase::STUNNED) {
                const Vec3 c(0.3f, 0.9f, 1.0f);
                Vertex ring[24];
                for (int i = 0; i < 24; i++) {
                    const float a = (float)i / 24.0f * 6.28318f + game.gameTime * 4.0f;
                    ring[i] = Vertex(Vec3(bot.pos.x + cosf(a) * 1.4f, bot.groundY + 6.2f + 0.25f * sinf(a * 3.0f),
                                          bot.pos.z + sinf(a) * 1.4f), c);
                }
                game.renderer_->drawLineLoop(ring, 24, c);
            }
        }

        // Hive tell: a ring that grows on the ground until the drones come out.
        if (bot.botType == 4 && bot.bossKind == (int)BossKind::HIVE) {
            const float tell = Hive::tellProgress(bot.hive);
            if (tell >= 0.0f) {
                const Vec3 c(0.7f, 1.0f, 0.2f);
                const float r = 1.0f + 5.0f * tell;
                Vertex ring[32];
                for (int i = 0; i < 32; i++) {
                    const float a = (float)i / 32.0f * 6.28318f;
                    ring[i] = Vertex(Vec3(bot.pos.x + cosf(a) * r, bot.groundY + 0.15f, bot.pos.z + sinf(a) * r), c);
                }
                game.renderer_->drawLineLoop(ring, 32, c * (0.5f + 0.5f * tell));
            }
        }

        if (bot.botType == 6) {
            float fx = sinf(bot.yaw);
            float fz = -cosf(bot.yaw);
            float half = acosf(GhostRules::DETECTOR_CONE_COS);
            float ca = cosf(half), sa = sinf(half);
            float r = GhostRules::DETECTOR_RANGE;
            float lx = fx * ca - fz * sa, lz = fx * sa + fz * ca;
            float rx = fx * ca + fz * sa, rz = -fx * sa + fz * ca;
            Vec3 coneColor(1.0f, 0.15f, 0.08f);
            Vertex cone[] = {
                Vertex(Vec3(bot.pos.x, bot.pos.y + 0.2f, bot.pos.z), coneColor),
                Vertex(Vec3(bot.pos.x + lx * r, bot.pos.y + 0.2f, bot.pos.z + lz * r), coneColor),
                Vertex(Vec3(bot.pos.x + rx * r, bot.pos.y + 0.2f, bot.pos.z + rz * r), coneColor),
            };
            game.renderer_->drawLineLoop(cone, 3, coneColor * 0.55f);
        }

        // MD3 player model when OA data was found at startup; the
        // primitive octahedra below remain the fallback (and the
        // shipped tarball path, which carries no OA pk3s).
        if (game.md3Bots && game.md3Bots->loaded()) {
            float th = 1.5707963f - bot.yaw;
            float ca = cosf(th), sa = sinf(th);
            // MD3 verts are Q3 units (~56 tall after the /64 fixed-point
            // decode); game bots are ~2.1 units tall -> scale ~0.038.
            // Parts share a pelvis origin (feet ~26 units below it):
            // lift the model origin so the feet land on the floor.
            float sc = sizeMult * 0.038f;
            float originY = botModelOriginY(bot.pos.y, bot.groundY, bot.botType);
            float m[16] = { ca * sc, 0, -sa * sc, 0,
                            0, sc, 0, 0,
                            sa * sc, 0, ca * sc, 0,
                            bot.pos.x, originY, bot.pos.z, 1 };
            Vec3 tint = Vec3(1.0f, 1.0f, 1.0f) * 0.70f + botColor * 0.30f;
            if (bot.botType == 4 && bot.bossKind != (int)BossKind::WARDEN)
                tint = Vec3(1.0f, 1.0f, 1.0f) * 0.30f + botColor * 0.70f;  // telegraphs must read
            if (showTemper) tint = Vec3(1.0f, 1.0f, 1.0f) * 0.30f + temperColor * 0.70f;
            if (showMod) tint = Vec3(1.0f, 1.0f, 1.0f) * 0.35f + modColor * 0.65f;
            if (bot.hiveDrone) tint = Vec3(0.75f, 1.0f, 0.3f);  // the Hive's drones: its green
            if (bot.botType == 5 && !bot.ghostMarked)
                tint = Vec3(0.22f, 0.22f, 0.45f); // stealth: dim silhouette
            int weaponIdx = 0; // gauntlet default
            if (bot.botType == 1 || bot.botType == 6) weaponIdx = 1;      // railgun
            else if (bot.botType == 2 || bot.botType == 4) weaponIdx = 2; // rocketl
            game.md3Bots->draw(game.renderer_->getProjection().ptr(),
                               game.renderer_->getView().ptr(),
                               game.renderer_->getViewPos(), m,
                               game.gameTime, bot.pos.x * 3.1f, tint, weaponIdx,
                               -1, 0.0f, bot.flashTimer,
                               md3ModelIdxForBotType(bot.botType),
                               GhostRules::stealthHidden(game.loadout == Loadout::GHOST, bot.botType, bot.ghostMarked != 0)
                                   ? GhostRules::STEALTH_ALPHA : 1.0f);
            continue;
        }

        if (bot.vy > 0.5f) botColor = botColor * 0.7f + Vec3(0.0f, 0.3f, 0.0f);
        if (bot.vz > 0.5f) botColor = botColor * 0.7f + Vec3(0.3f, 0.1f, 0.0f);

        float rotOffset = game.gameTime * 1.5f + bot.pos.x * 0.3f;
        float cosR = cosf(rotOffset);
        float sinR = sinf(rotOffset);
        float phi = 1.6180339887f;
        float h = s * phi;

        Vec3 top(bot.pos.x, bot.pos.y + h, bot.pos.z);
        Vec3 mid1(bot.pos.x - s * cosR, bot.pos.y, bot.pos.z - s * sinR);
        Vec3 mid2(bot.pos.x + s * sinR, bot.pos.y, bot.pos.z - s * cosR);
        Vec3 mid3(bot.pos.x + s * cosR, bot.pos.y, bot.pos.z + s * sinR);
        Vec3 mid4(bot.pos.x - s * sinR, bot.pos.y, bot.pos.z + s * cosR);
        Vec3 bottom(bot.pos.x, bot.pos.y - h * 0.6f, bot.pos.z);

        Vertex tri1[] = { Vertex(top, botColor, Vec3(0,1,0)), Vertex(mid1, botColor, Vec3(-1,0.5f,-1)), Vertex(mid2, botColor, Vec3(1,0.5f,-1)) };
        game.renderer_->drawTriangles(tri1, 3, botColor);
        Vertex tri2[] = { Vertex(top, botColor, Vec3(0,1,0)), Vertex(mid2, botColor, Vec3(1,0.5f,-1)), Vertex(mid3, botColor, Vec3(1,0.5f,1)) };
        game.renderer_->drawTriangles(tri2, 3, botColor);
        Vertex tri3[] = { Vertex(top, botColor, Vec3(0,1,0)), Vertex(mid3, botColor, Vec3(1,0.5f,1)), Vertex(mid4, botColor, Vec3(-1,0.5f,1)) };
        game.renderer_->drawTriangles(tri3, 3, botColor);
        Vertex tri4[] = { Vertex(top, botColor, Vec3(0,1,0)), Vertex(mid4, botColor, Vec3(-1,0.5f,1)), Vertex(mid1, botColor, Vec3(-1,0.5f,-1)) };
        game.renderer_->drawTriangles(tri4, 3, botColor);

        Vertex tri5[] = { Vertex(bottom, botColor, Vec3(0,-1,0)), Vertex(mid1, botColor, Vec3(-1,-0.5f,-1)), Vertex(mid2, botColor, Vec3(1,-0.5f,-1)) };
        game.renderer_->drawTriangles(tri5, 3, botColor);
        Vertex tri6[] = { Vertex(bottom, botColor, Vec3(0,-1,0)), Vertex(mid2, botColor, Vec3(1,-0.5f,-1)), Vertex(mid3, botColor, Vec3(1,-0.5f,1)) };
        game.renderer_->drawTriangles(tri6, 3, botColor);
        Vertex tri7[] = { Vertex(bottom, botColor, Vec3(0,-1,0)), Vertex(mid3, botColor, Vec3(1,-0.5f,1)), Vertex(mid4, botColor, Vec3(-1,-0.5f,1)) };
        game.renderer_->drawTriangles(tri7, 3, botColor);
        Vertex tri8[] = { Vertex(bottom, botColor, Vec3(0,-1,0)), Vertex(mid4, botColor, Vec3(-1,-0.5f,1)), Vertex(mid1, botColor, Vec3(-1,-0.5f,-1)) };
        game.renderer_->drawTriangles(tri8, 3, botColor);
    }
}

void renderBots(Game& game) {
    renderSolidBots(game);

    for (auto& bot : game.bots) {
        if (!bot.alive) continue;
        // No bright outline or health bar over a bot Ghost has to scan for.
        if (GhostRules::stealthHidden(game.loadout == Loadout::GHOST, bot.botType, bot.ghostMarked != 0)) continue;

        float pulse = 1.0f + sinf(game.gameTime * 4.0f + bot.pos.x * 0.5f) * 0.15f;
        float sizeMult = 1.0f;
        if (bot.botType == 4) sizeMult = 2.5f;
        float s = 0.8f * pulse * sizeMult;

        float maxHealth;
        getBotMaxHealth(game.wave, bot.botType, maxHealth);
        float healthPct = bot.health / maxHealth;
        Vec3 botColor((1.0f - healthPct) * 0.8f, healthPct * 1.0f, healthPct * 0.5f);

        // Wireframe pyramids only for primitive bots; MD3 models make
        // them read as debug overlays. Health bar + state dot below
        // stay for both paths.
        bool useMd3 = game.md3Bots && game.md3Bots->loaded();
        if (!useMd3) {
        float rotOffset = game.gameTime * 1.5f + bot.pos.x * 0.3f;
        float cosR = cosf(rotOffset);
        float sinR = sinf(rotOffset);

        Vertex top[] = {
            Vertex(Vec3(bot.pos.x, bot.pos.y + s * 2, bot.pos.z), botColor),
            Vertex(Vec3(bot.pos.x - s * cosR, bot.pos.y, bot.pos.z - s * sinR), botColor),
            Vertex(Vec3(bot.pos.x + s * sinR, bot.pos.y, bot.pos.z - s * cosR), botColor),
        };
        game.renderer_->drawLineLoop(top, 3, botColor);

        Vertex top2[] = {
            Vertex(Vec3(bot.pos.x, bot.pos.y + s * 2, bot.pos.z), botColor),
            Vertex(Vec3(bot.pos.x + s * sinR, bot.pos.y, bot.pos.z - s * cosR), botColor),
            Vertex(Vec3(bot.pos.x + s * cosR, bot.pos.y, bot.pos.z + s * sinR), botColor),
        };
        game.renderer_->drawLineLoop(top2, 3, botColor);

        Vertex top3[] = {
            Vertex(Vec3(bot.pos.x, bot.pos.y + s * 2, bot.pos.z), botColor),
            Vertex(Vec3(bot.pos.x + s * cosR, bot.pos.y, bot.pos.z + s * sinR), botColor),
            Vertex(Vec3(bot.pos.x - s * sinR, bot.pos.y, bot.pos.z + s * cosR), botColor),
        };
        game.renderer_->drawLineLoop(top3, 3, botColor);

        Vertex top4[] = {
            Vertex(Vec3(bot.pos.x, bot.pos.y + s * 2, bot.pos.z), botColor),
            Vertex(Vec3(bot.pos.x - s * sinR, bot.pos.y, bot.pos.z + s * cosR), botColor),
            Vertex(Vec3(bot.pos.x - s * cosR, bot.pos.y, bot.pos.z - s * sinR), botColor),
        };
        game.renderer_->drawLineLoop(top4, 3, botColor);

        float rotOffset2 = -rotOffset * 0.7f;
        float cosR2 = cosf(rotOffset2);
        float sinR2 = sinf(rotOffset2);

        Vertex bot1[] = {
            Vertex(Vec3(bot.pos.x, bot.pos.y - s, bot.pos.z), botColor),
            Vertex(Vec3(bot.pos.x - s * cosR2, bot.pos.y, bot.pos.z - s * sinR2), botColor),
            Vertex(Vec3(bot.pos.x + s * sinR2, bot.pos.y, bot.pos.z - s * cosR2), botColor),
        };
        game.renderer_->drawLineLoop(bot1, 3, botColor);

        Vertex bot2[] = {
            Vertex(Vec3(bot.pos.x, bot.pos.y - s, bot.pos.z), botColor),
            Vertex(Vec3(bot.pos.x + s * sinR2, bot.pos.y, bot.pos.z - s * cosR2), botColor),
            Vertex(Vec3(bot.pos.x + s * cosR2, bot.pos.y, bot.pos.z + s * sinR2), botColor),
        };
        game.renderer_->drawLineLoop(bot2, 3, botColor);

        Vertex bot3[] = {
            Vertex(Vec3(bot.pos.x, bot.pos.y - s, bot.pos.z), botColor),
            Vertex(Vec3(bot.pos.x + s * cosR2, bot.pos.y, bot.pos.z + s * sinR2), botColor),
            Vertex(Vec3(bot.pos.x - s * sinR2, bot.pos.y, bot.pos.z + s * cosR2), botColor),
        };
        game.renderer_->drawLineLoop(bot3, 3, botColor);

        Vertex bot4[] = {
            Vertex(Vec3(bot.pos.x, bot.pos.y - s, bot.pos.z), botColor),
            Vertex(Vec3(bot.pos.x - s * cosR2, bot.pos.y, bot.pos.z - s * sinR2), botColor),
            Vertex(Vec3(bot.pos.x - s * sinR2, bot.pos.y, bot.pos.z + s * cosR2), botColor),
        };
        game.renderer_->drawLineLoop(bot4, 3, botColor);
        } // !useMd3 wireframe pyramids

        // Health bar above bot
        Vec3 hpColor(1.0f - healthPct, healthPct, 0.0f);
        if (bot.botType == 4) hpColor = Vec3(1.0f, 0.8f, 0.0f);
        float hbWidth = 1.5f * sizeMult;
        float hbY = bot.pos.y + 2.5f * sizeMult;

        Vertex bg[] = {
            Vertex(Vec3(bot.pos.x - hbWidth * 0.5f, hbY, bot.pos.z), Vec3(0.2f, 0.2f, 0.2f)),
            Vertex(Vec3(bot.pos.x + hbWidth * 0.5f, hbY, bot.pos.z), Vec3(0.2f, 0.2f, 0.2f)),
        };
        game.renderer_->drawLineLoop(bg, 2, Vec3(0.2f, 0.2f, 0.2f));

        Vertex hp[] = {
            Vertex(Vec3(bot.pos.x - hbWidth * 0.5f * healthPct, hbY, bot.pos.z), hpColor),
            Vertex(Vec3(bot.pos.x + hbWidth * 0.5f * healthPct, hbY, bot.pos.z), hpColor),
        };
        game.renderer_->drawLineLoop(hp, 2, hpColor);

        // AI state indicator (small colored dot above health bar)
        Vec3 stateColor;
        switch (bot.aiState.state) {
            case BotAI::State::IDLE: stateColor = Vec3(0.5f, 0.5f, 0.5f); break;
            case BotAI::State::HUNT: stateColor = Vec3(1.0f, 0.5f, 0.0f); break;
            case BotAI::State::ATTACK: stateColor = Vec3(1.0f, 0.0f, 0.0f); break;
            case BotAI::State::RETREAT: stateColor = Vec3(0.0f, 0.0f, 1.0f); break;
            case BotAI::State::FLANK: stateColor = Vec3(1.0f, 0.0f, 1.0f); break;
            case BotAI::State::STUNNED: stateColor = Vec3(1.0f, 1.0f, 0.0f); break;
            default: stateColor = Vec3(0.5f, 0.5f, 0.5f); break;
        }

        Vertex stateDot[] = {
            Vertex(Vec3(bot.pos.x - 0.1f, hbY + 0.3f, bot.pos.z), stateColor),
            Vertex(Vec3(bot.pos.x + 0.1f, hbY + 0.3f, bot.pos.z), stateColor),
        };
        game.renderer_->drawLineLoop(stateDot, 2, stateColor);
    }
}

void spawnExplosion(Game& game, Vec3 pos, Vec3 color, int count) {
    if (!game.particleSystem) return;

    // Main explosion burst (sparks)
    ParticleBurst burst;
    burst.posX = pos.x;
    burst.posY = pos.y;
    burst.posZ = pos.z;
    burst.dirX = 0.0f;
    burst.dirY = 1.0f;
    burst.dirZ = 0.0f;
    burst.speed = 8.0f;
    burst.spread = 1.0f;
    burst.life = 0.75f;
    burst.size = 0.2f;
    burst.sizeEnd = 0.05f;
    burst.r = color.x;
    burst.g = color.y;
    burst.b = color.z;
    burst.a = 1.0f;
    burst.count = count;
    burst.type = ParticleType::SPARK;
    game.particleSystem->spawnBurst(burst);

    // Smoke secondary effect
    ParticleBurst smoke;
    smoke.posX = pos.x;
    smoke.posY = pos.y;
    smoke.posZ = pos.z;
    smoke.dirX = 0.0f;
    smoke.dirY = 1.0f;
    smoke.dirZ = 0.0f;
    smoke.speed = 3.0f;
    smoke.spread = 1.0f;
    smoke.life = 1.5f;
    smoke.size = 0.3f;
    smoke.sizeEnd = 0.1f;
    smoke.r = 0.3f;
    smoke.g = 0.3f;
    smoke.b = 0.3f;
    smoke.a = 1.0f;
    smoke.count = count / 2;
    smoke.type = ParticleType::SMOKE;
    game.particleSystem->spawnBurst(smoke);
}
