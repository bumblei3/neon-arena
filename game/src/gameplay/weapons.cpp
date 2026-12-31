// weapons.cpp - Weapon system implementation
#include "gameplay/weapon_spec.h"
#include "gameplay/weapons.h"
#include "core/game.h"
#include "gameplay/specials.h"
#include "gameplay/ghost_rules.h"
#include "gameplay/overclock_rules.h"
#include "gameplay/score.h"
#include <cmath>
#include <algorithm>

void switchWeapon(Game& game, WeaponType w) {
    game.currentWeapon = w;
}

void Game::renderViewModel3D() {
    // MD3 weapon viewmodel in the scene pass (before the composite);
    // the overlay silhouette in renderViewModel() then skips itself.
    if (zoomed()) return;
    if (!md3Bots || !md3Bots->loaded()) return;
    int wi = 1;
    switch (currentWeapon) {
        case WeaponType::LIGHTNING_GUN: wi = 3; break;
        case WeaponType::PLASMA_RIFLE: wi = 4; break;
        default: wi = 1; break; // railgun + ghost sniper share the railgun model
    }
    if (!md3Bots->weaponAvailable(wi)) return;
    md3Bots->drawViewmodel(renderer_->getProjection().ptr(), renderer_->getView().ptr(),
                           renderer_->getViewPos(), player.yaw, player.pitch, wi,
                           viewmodelKick, gameTime);
}

void Game::renderViewModel() {
    // First-person weapon silhouette, bottom-right, drawn in overlay
    // space after the HUD. Kicks back/down when fired (viewmodelKick),
    // sways gently with game time, hidden while the scope is up.
    if (zoomed()) return;
    // MD3 viewmodel already drawn in the scene pass by renderViewModel3D
    if (md3Bots && md3Bots->loaded()) {
        int wi = (currentWeapon == WeaponType::LIGHTNING_GUN) ? 3
                 : (currentWeapon == WeaponType::PLASMA_RIFLE) ? 4 : 1;
        if (md3Bots->weaponAvailable(wi)) return;
    }

    float kick = viewmodelKick;
    float bob = sinf(gameTime * 7.0f) * 0.004f;
    float x0 = 0.52f + kick * 0.025f;
    float y0 = -0.84f - kick * 0.03f + bob; // above the weapon-label HUD row

    Vec3 body(0.15f, 0.20f, 0.25f), accent(0.0f, 0.9f, 1.0f);
    float muzzleX = x0 - 0.20f; // left edge of barrel
    float topY = 0.20f;         // receiver top offset from y0
    switch (currentWeapon) {
        case WeaponType::RAILGUN:
            body = Vec3(0.15f, 0.20f, 0.25f); accent = Vec3(0.0f, 0.9f, 1.0f);
            muzzleX = x0 - 0.26f;
            break;
        case WeaponType::LIGHTNING_GUN:
            body = Vec3(0.20f, 0.20f, 0.30f); accent = Vec3(0.5f, 0.7f, 1.0f);
            muzzleX = x0 - 0.14f;
            break;
        case WeaponType::PLASMA_RIFLE:
            body = Vec3(0.25f, 0.15f, 0.10f); accent = Vec3(1.0f, 0.5f, 0.0f);
            muzzleX = x0 - 0.10f; topY = 0.24f;
            break;
        case WeaponType::GHOST_SNIPER:
            body = Vec3(0.05f, 0.15f, 0.18f); accent = Vec3(0.0f, 1.0f, 0.8f);
            muzzleX = x0 - 0.30f;
            break;
        default: break;
    }

    auto quad = [&](float ax, float ay, float bx, float by, Vec3 c) {
        Vertex q[] = {
            Vertex(Vec3(ax, ay, 0), c), Vertex(Vec3(bx, ay, 0), c),
            Vertex(Vec3(bx, by, 0), c), Vertex(Vec3(ax, by, 0), c),
        };
        renderer_->drawQuad(q);
    };

    quad(x0 + 0.22f, y0, x0 + 0.27f, y0 + 0.12f, body * 0.7f);                        // grip
    quad(x0 + 0.05f, y0 + 0.10f, x0 + 0.30f, y0 + topY, body);                       // receiver
    quad(muzzleX, y0 + topY - 0.04f, x0 + 0.06f, y0 + topY, body * 0.8f);            // barrel
    quad(muzzleX - 0.02f, y0 + topY - 0.035f, muzzleX, y0 + topY - 0.005f, accent);  // muzzle glow
    quad(x0 + 0.12f, y0 + 0.115f, x0 + 0.20f, y0 + 0.15f, accent);                  // energy cell
    quad(x0 + 0.16f, y0 + topY, x0 + 0.19f, y0 + topY + 0.04f, accent);             // sight
    if (currentWeapon == WeaponType::GHOST_SNIPER) {
        quad(x0 + 0.10f, y0 + topY, x0 + 0.22f, y0 + topY + 0.025f, body * 1.4f);    // scope tube
    }
    if (currentWeapon == WeaponType::LIGHTNING_GUN) {
        quad(muzzleX - 0.03f, y0 + topY + 0.01f, muzzleX, y0 + topY + 0.03f, accent); // fork tip
    }
}

// Feedback Loop (overclock bug): a railgun or sniper shot that hit no
// bot costs railMissDamage HP. Rail projectiles report it from
// Game::checkCollisions / updateProjectiles, the sniper from fireGhost.
void railMissFeedback(Game& game) {
    if (game.railMissDamage <= 0.0f) return;
    const float before = game.player.health;
    const float cost = OverclockRules::railMissCost(before, game.maxHealth, game.railMissDamage);
    game.railMissOwed = 0.0f;
    if (cost <= 0.0f) return;
    notifyPlayerHit(game, cost, nullptr, DeathCause::HitCause::Overclock);
    game.railMissOwed = before - game.player.health;
    printf("Overclock: Feedback Loop -%.0f HP (health %.0f)\n", game.railMissOwed, game.player.health);
}

void railHitRefund(Game& game) {
    const float back = OverclockRules::railMissRefund(game.player.health, game.maxHealth, game.railMissOwed);
    game.railMissOwed = 0.0f;
    if (back <= 0.0f || game.player.health <= 0.0f) return;
    game.player.health += back;
    printf("Overclock: Feedback Loop +%.0f HP back (health %.0f)\n", back, game.player.health);
}

bool Game::specOffered() const { return WeaponSpec::offered(loadout == Loadout::GHOST, wave); }

bool Game::buySpec() {
    if (!specOffered() || !WeaponSpec::canBuy(upgradePoints, specLevel)) return false;
    upgradePoints -= WeaponSpec::cost(specLevel);
    if (specPath == WeaponSpec::NONE) specPath = WeaponSpec::validState(loadout == Loadout::GHOST, specChoice, 1) ? specChoice : 1;
    specLevel++;
    const char* name = WeaponSpec::name(loadout == Loadout::GHOST, specPath, false);
    shopStats.bought(std::string("spec:") + name);
    printf("Weapon path: %s LV %d\n", name, specLevel);
    return true;
}

bool Game::buyMaster() {
    if (!masterOffered() || !Masterpiece::canBuy(upgradePoints, masters)) return false;
    stepMasterChoice(0);  // a choice this run cannot take moves on
    if (!masterOpen()) return false;
    upgradePoints -= Masterpiece::cost(masters);
    shopStats.bought("master:" + Masterpiece::logName(masterChoice));
    grantMaster(masterChoice);
    return true;
}

void Game::grantMaster(int m) {
    if (!Masterpiece::valid(m, hasLightning(), specCount(), specPath)) return;
    masters = Masterpiece::with(masters, m);
    stepMasterChoice(0);
    printf("Masterpiece: %s\n", Masterpiece::name(m, loadout == Loadout::GHOST, false).c_str());
}

// Thunderstorm (masterpiece.h): a lightning kill discharges into the bots
// around it. Damage pass by index first, then the kills, as in chainBlast.
// Its own kills come from here, not from fireLightning: no storm on them.
void Game::stormDischarge(const Vec3& at) {
    std::vector<int> killIdx;
    int hits = 0;
    for (int i = 0; i < (int)bots.size(); i++) {
        Entity& b = bots[(size_t)i];
        if (!b.alive) continue;
        const Vec3 c = botHitCenter(b);
        if ((c - at).length() > Masterpiece::STORM_RADIUS || coverEntryT(at, c - at, 1.0f) >= 0.0f) continue;
        LightningArc bolt(at, c, Vec3(0.75f, 0.85f, 1.0f), 0.35f, 10);
        bolt.strands = 4;
        lightningArcs.push_back(bolt);
        spawnExplosion(*this, c, Vec3(0.6f, 0.75f, 1.0f), 10);
        hurtBot(*this, b, Masterpiece::STORM_DAMAGE * playerDamageScale() * bossDamageTakenScale(b));
        hits++;
        if (b.health <= 0.0f) killIdx.push_back(i);
    }
    if (hits == 0) return;
    addShockRing(at, Vec3(0.6f, 0.75f, 1.0f), Masterpiece::STORM_RADIUS);
    if (g_audio) g_audio->playExplosionAt(at.x, at.z, player.pos.x, player.pos.z);
    for (int i : killIdx)
        if (bots[(size_t)i].alive) registerBotKill(*this, bots[(size_t)i], WeaponType::LIGHTNING_GUN, false, tr("STORM KILL", "GEWITTER-KILL"));
    printf("Masterpiece: storm hit %d, %d killed\n", hits, (int)killIdx.size());
}

void Game::grantSpec(int path, int level) {
    if (!WeaponSpec::validState(loadout == Loadout::GHOST, path, level)) return;
    specPath = specChoice = path;
    specLevel = level;
    printf("Weapon path: %s LV %d\n", WeaponSpec::name(loadout == Loadout::GHOST, path, false), level);
}

std::vector<int> Game::railSpecTargets(int hitIdx, const Vec3& at, const Vec3& dir, float range, int path) {
    const int pierce = WeaponSpec::pierceBots(path, pathLevel(path));
    const int arcs = WeaponSpec::arcBots(path, pathLevel(path));
    std::vector<int> out;
    if (pierce + arcs == 0 || loadout == Loadout::GHOST) return out;
    if (pierce > 0) {  // the shot ends at the first wall or cover block
        const float f = coverEntryT(at, dir * range, 1.0f);
        if (f >= 0.0f) range *= f;
    }
    std::vector<std::pair<float, int>> found;
    for (int i = 0; i < (int)bots.size(); i++) {
        const Entity& b = bots[i];
        if (!b.alive || i == hitIdx) continue;
        const Vec3 c = botHitCenter(b);
        if (pierce > 0) {
            const float hh = botHitHalfHeight(b);
            float best = range;
            bool hit = false;
            for (float off : {-hh, hh}) {
                float t = 0.0f;
                if (GhostRules::rayHitsSphere(at.x, at.y, at.z, dir.x, dir.y, dir.z, c.x, c.y + off, c.z,
                                              1.5f * botHitRadiusFactor(b), range, &t) && t <= best) {
                    best = t;
                    hit = true;
                }
            }
            if (hit) found.push_back({best, i});
        } else {
            const float d = (c - at).length();
            if (d <= WeaponSpec::ARC_RADIUS && coverEntryT(at, c - at, 1.0f) < 0.0f) found.push_back({d, i});
        }
    }
    std::sort(found.begin(), found.end());
    for (int k = 0; k < (int)found.size() && k < pierce + arcs; k++) out.push_back(found[k].second);
    return out;
}

// By index, and alive checked each time: a kill can add splitters to
// bots or set off Chain Reaction.
void Game::hitRailSpecTargets(const std::vector<int>& targets, int path, const Vec3& at, float damage) {
    const bool arc = path == 2;
    if (arc) damage *= WeaponSpec::ARC_DAMAGE;
    int killed = 0;
    for (int i : targets) {
        if (i < 0 || i >= (int)bots.size() || !bots[i].alive) continue;
        const Vec3 c = botHitCenter(bots[i]);
        LightningArc beam(at, c, arc ? Vec3(0.6f, 0.7f, 1.0f) : Vec3(0.2f, 1.0f, 0.9f), 0.35f, arc ? 8 : 1);
        beam.strands = arc ? 3 : 4;
        if (!arc) beam.jitter = 0.0f;  // the same straight shot going on
        lightningArcs.push_back(beam);
        spawnExplosion(*this, c, beam.color, 10);
        hurtBot(*this, bots[i], damage * playerDamageScale() * bossDamageTakenScale(bots[i]));
        if (bots[i].health <= 0.0f) {
            killed++;
            registerBotKill(*this, bots[i], WeaponType::RAILGUN, false, arc ? tr("ARC KILL", "KETTENBLITZ-KILL") : tr("PIERCE KILL", "DURCHSCHLAG-KILL"));
        }
    }
    if (!targets.empty())
        printf("Weapon path: %s hit %d more, %d killed\n", arc ? "arc" : "pierce", (int)targets.size(), killed);
}

// Seeker: turn the bolt towards the nearest bot ahead of it, by at most
// seekTurn * dt radians.
void Game::steerPlasma(Projectile& bolt, float dt) {
    const float turn = WeaponSpec::seekTurn(5, pathLevel(5)) * dt;
    if (turn <= 0.0f || loadout == Loadout::GHOST) return;
    const Entity* best = nullptr;
    float bestD = WeaponSpec::SEEK_RANGE;
    for (const Entity& b : bots) {
        if (!b.alive) continue;
        const Vec3 to = botHitCenter(b) - bolt.pos;
        const float d = to.length();
        if (d < 1e-3f || d >= bestD || to.dot(bolt.dir) < WeaponSpec::SEEK_CONE_COS * d) continue;
        best = &b;
        bestD = d;
    }
    if (!best) return;
    const Vec3 want = (botHitCenter(*best) - bolt.pos).normalized();
    const float c = fmaxf(-1.0f, fminf(1.0f, bolt.dir.dot(want)));
    const float angle = acosf(c);
    if (angle <= turn) {
        bolt.dir = want;
        return;
    }
    const Vec3 side = (want - bolt.dir * c).normalized();
    bolt.dir = (bolt.dir * cosf(turn) + side * sinf(turn)).normalized();
}

// Blast: the bots around an impact, nearest first, not through cover.
std::vector<int> Game::plasmaBlastTargets(int hitIdx, const Vec3& at) {
    std::vector<int> out;
    if (WeaponSpec::blastShare(6, pathLevel(6)) <= 0.0f || loadout == Loadout::GHOST) return out;
    for (int i = 0; i < (int)bots.size(); i++) {
        const Entity& b = bots[(size_t)i];
        if (!b.alive || i == hitIdx) continue;
        Vec3 c = botHitCenter(b);
        const float hh = botHitHalfHeight(b);
        c.y = fmaxf(c.y - hh, fminf(c.y + hh, at.y));  // nearest point of its capsule
        if ((c - at).length() <= WeaponSpec::BLAST_RADIUS && coverEntryT(at, c - at, 1.0f) < 0.0f) out.push_back(i);
    }
    return out;
}

// By index, and alive checked each time, as in hitRailSpecTargets.
void Game::hitPlasmaBlast(const std::vector<int>& targets, const Vec3& at, float damage) {
    const float share = WeaponSpec::blastShare(6, pathLevel(6));
    if (share <= 0.0f) return;
    spawnExplosion(*this, at, Vec3(0.8f, 0.4f, 1.0f), 18);
    int hits = 0, killed = 0;
    for (int i : targets) {
        if (i < 0 || i >= (int)bots.size() || !bots[(size_t)i].alive) continue;
        Entity& b = bots[(size_t)i];
        hits++;
        hurtBot(*this, b, damage * share * playerDamageScale() * bossDamageTakenScale(b));
        if (b.health <= 0.0f) {
            killed++;
            registerBotKill(*this, b, WeaponType::PLASMA_RIFLE, false, tr("BLAST KILL", "WUCHT-KILL"));
        }
    }
    if (hits) printf("Weapon path: blast hit %d, %d killed\n", hits, killed);
}

void stunAroundKill(Game& game, const Vec3& at) {
    const float secs = WeaponSpec::killStun(2, game.pathLevel(2));
    if (secs <= 0.0f) return;
    int n = 0;
    for (auto& bot : game.bots) {
        if (!bot.alive || bot.botType == 4) continue;
        if ((bot.pos - at).length() > WeaponSpec::STUN_RADIUS) continue;
        // A longer stun (EMP) that still runs stays.
        if (bot.aiState.state == BotAI::State::STUNNED &&
            bot.aiState.stunDuration - bot.aiState.stateTimer > secs) continue;
        BotAI::setState(bot.aiState, BotAI::State::STUNNED);
        bot.aiState.stunDuration = secs;
        bot.aiState.stateTimer = 0.0f;
        game.lightningArcs.push_back(LightningArc(at + Vec3(0, 1.0f, 0), game.botHitCenter(bot), Vec3(0.7f, 0.4f, 1.0f), 0.3f, 8));
        n++;
    }
    if (n > 0) printf("Weapon path: saboteur stunned %d for %.1fs\n", n, secs);
}

void fireRailgun(Game& game) {
    if (game.railgunCooldown > 0.0f) return;
    game.railgunCooldown = game.railgunFireRate;
    game.viewmodelKick = 1.0f;

    float damage = ArenaWeapons::railDamage(game.railgunLevel) * game.railDamageMult;

    Vec3 forward(
        sinf(game.player.yaw) * cosf(game.player.pitch),
        -sinf(game.player.pitch),
        -cosf(game.player.yaw) * cosf(game.player.pitch)
    );
    Vec3 muzzlePos = game.player.pos + forward * 0.5f;
    game.projectiles.push_back(Projectile(muzzlePos, forward, true, WeaponType::RAILGUN, damage));
    game.projectiles.back().statBin = WaveStats::distBin(game.aimTargetDistance());
    game.projectiles.back().railMissCosts = true;
    game.countShot(WaveStats::RAIL, game.projectiles.back().statBin);
    if (g_audio) g_audio->playSFX("rail");
}

void firePlasma(Game& game) {
    if (game.plasmaCooldown > 0.0f) return;
    game.plasmaCooldown = game.plasmaFireRate;
    // Overheat (overclock bug): a quick burst locks the rifle.
    if (game.plasmaOverheatPenalty > 0.0f && OverclockRules::plasmaShotOverheats(game.plasmaHeat)) {
        game.plasmaCooldown = game.plasmaOverheatPenalty;
        addKillFeed(game, game.tr("PLASMA OVERHEAT", "PLASMA ÜBERHITZT"), Vec3(1.0f, 0.4f, 0.1f));
        printf("Overclock: Overheat, plasma locked %.1fs\n", game.plasmaOverheatPenalty);
    }
    game.viewmodelKick = 1.0f;

    Vec3 forward(
        sinf(game.player.yaw) * cosf(game.player.pitch),
        -sinf(game.player.pitch),
        -cosf(game.player.yaw) * cosf(game.player.pitch)
    );
    Vec3 muzzlePos = game.player.pos + forward * 0.5f;
    game.projectiles.push_back(Projectile(muzzlePos, forward, true, WeaponType::PLASMA_RIFLE, game.plasmaDamage));
    game.projectiles.back().statBin = WaveStats::distBin(game.aimTargetDistance());
    game.countShot(WaveStats::PLASMA, game.projectiles.back().statBin);
    if (g_audio) g_audio->playSFX("plasma");
}

void fireGhost(Game& game) {
    if (game.ghostCooldown > 0.0f) return;
    game.viewmodelKick = 1.0f;

    bool ambush = game.cloakTimer > 0.0f || game.ghostAmbushActive;
    // railgunLevel is the sniper level in a Ghost run (shop slot 0)
    float damage = GhostRules::sniperDamage(ambush, game.railgunLevel) * game.railDamageMult;
    const int statBin = WaveStats::distBin(game.aimTargetDistance());
    game.countShot(WaveStats::SNIPER, statBin);

    Vec3 forward(
        sinf(game.player.yaw) * cosf(game.player.pitch),
        -sinf(game.player.pitch),
        -cosf(game.player.yaw) * cosf(game.player.pitch)
    );
    Vec3 dir = forward.normalized();
    Vec3 muzzlePos = game.player.pos + dir * 0.5f;

    Entity* hit = nullptr;
    float bestT = GhostRules::SNIPER_RANGE;
    for (auto& bot : game.bots) {
        if (!bot.alive) continue;
        // Hit capsule around the drawn body (it used to be one sphere at
        // the feet, so aiming at the body missed).
        float radius = GhostRules::sniperHitRadius(bot.ghostMarked != 0) * game.botHitRadiusFactor(bot);
        const Vec3 c = game.botHitCenter(bot);
        const float hh = game.botHitHalfHeight(bot);
        for (float off : {-hh, hh}) {
            float t = 0.0f;
            if (GhostRules::rayHitsSphere(
                    muzzlePos.x, muzzlePos.y, muzzlePos.z,
                    dir.x, dir.y, dir.z,
                    c.x, c.y + off, c.z,
                    radius, GhostRules::SNIPER_RANGE, &t) && t < bestT) {
                bestT = t;
                hit = &bot;
            }
        }
    }

    // Cover blocks stop the hitscan ray (sparks at the entry point)
    float impactT = hit ? bestT : GhostRules::SNIPER_RANGE;
    float coverT = game.coverEntryT(muzzlePos, dir * GhostRules::SNIPER_RANGE, 1.0f);
    if (coverT >= 0.0f && coverT * GhostRules::SNIPER_RANGE < impactT) {
        impactT = coverT * GhostRules::SNIPER_RANGE;
        hit = nullptr;
        spawnExplosion(game, muzzlePos + dir * impactT, Vec3(1.0f, 0.5f, 0.2f), 12);
        if (game.mapArena) {  // a shootable door or button stopped it
            int model = -1;
            game.mapArena->collision().trace(muzzlePos, muzzlePos + dir * (impactT + 0.1f), &model);
            game.mapArena->shootModel(model);
        }
    }

    // Breaking cloak on the shot still applies ambush to this shot.
    if (game.cloakTimer > 0.0f) breakCloak(game);

    Vec3 impact = muzzlePos + dir * impactT;
    game.lightningArcs.push_back(LightningArc(muzzlePos, impact, Vec3(0.2f, 0.6f, 1.0f), 0.35f, 6));
    if (g_audio) g_audio->playSFX("sniper");

    if (!hit) {
        game.ghostCooldown = GhostRules::sniperLockout(false, false);
        railMissFeedback(game);
        return;
    }

    game.countHit(WaveStats::SNIPER, statBin);
    railHitRefund(game);
    hurtBot(game, *hit, damage * game.comboBonusDamage * game.playerDamageScale() * bossDamageTakenScale(*hit));
    game.hitmarkerTimer = 0.25f;
    bool killed = hit->health <= 0.0f;
    if (!killed) spawnExplosion(game, impact, weaponSparkColor(WeaponType::GHOST_SNIPER), 8);
    game.ghostCooldown = WeaponSpec::sniperLockout(true, killed, 1, game.pathLevel(1));
    if (killed) {
        const Vec3 at = hit->pos;  // the kill can move game.bots
        registerBotKill(game, *hit, WeaponType::GHOST_SNIPER, ambush);
        stunAroundKill(game, at);
    }
}

void findLightningTargets(Vec3 pos, Game& game, std::vector<Entity*>& targets) {
    std::vector<std::pair<float, Entity*>> sortedBots;
    for (auto& bot : game.bots) {
        if (!bot.alive) continue;
        float d = (pos - bot.pos).length();
        if (d < game.lightningReach()) {
            sortedBots.push_back({d, &bot});
        }
    }
    std::sort(sortedBots.begin(), sortedBots.end());
    for (auto& pair : sortedBots) {
        // Cover occludes the chain: skip bots with no clear segment
        Vec3 seg = pair.second->pos - pos;
        if (game.coverEntryT(pos, seg, 1.0f) >= 0.0f) continue;
        targets.push_back(pair.second);
    }
}

void fireLightning(Game& game) {
    if (game.lightningCooldown > 0.0f) return;
    game.lightningCooldown = game.lightningFireRate;
    game.viewmodelKick = 1.0f;
    // Was explosion + lightning on every shot: the boom buried the zap.
    if (g_audio) g_audio->playLightning();

    Vec3 forward(
        sinf(game.player.yaw) * cosf(game.player.pitch),
        -sinf(game.player.pitch),
        -cosf(game.player.yaw) * cosf(game.player.pitch)
    );

    std::vector<Entity*> targets;
    findLightningTargets(game.player.pos, game, targets);
    // Focus: the beam stays on the bot it was on while that one is in reach.
    float focus = 1.0f;
    if (WeaponSpec::focusMax(4, game.pathLevel(4)) > 0.0f && !targets.empty()) {
        const bool on = game.focusBot >= 0 && game.gameTime >= game.focusLast && game.gameTime - game.focusLast < WeaponSpec::FOCUS_GAP;
        auto it = targets.begin();
        while (on && it != targets.end() && *it - &game.bots[0] != game.focusBot) ++it;
        if (on && it != targets.end()) {
            std::rotate(targets.begin(), it, it + 1);
            game.focusTime += game.gameTime - game.focusLast;
        } else {
            game.focusBot = (int)(targets[0] - &game.bots[0]);
            game.focusTime = 0.0f;
        }
        game.focusLast = game.gameTime;
        focus = WeaponSpec::focusScale(4, game.pathLevel(4), game.focusTime);
    }
    // The beam locks onto the nearest bot in range: a shot "hits" when
    // it found a target, binned by that target's distance.
    const int statBin = WaveStats::distBin(targets.empty() ? game.aimTargetDistance()
                                                           : (targets[0]->pos - game.player.pos).length());
    game.countShot(WaveStats::LIGHTNING, statBin);
    if (!targets.empty()) game.countHit(WaveStats::LIGHTNING, statBin);
    // Backlash (overclock bug): a beam that found a target may shock you.
    if (!targets.empty() && game.lightningBacklashChance > 0.0f &&
        (rand() % 10000) < (int)(10000.0f * OverclockRules::backlashChancePerBeam(
                                     game.lightningBacklashChance, game.lightningFireRate))) {
        notifyPlayerHit(game, OverclockRules::BACKLASH_DAMAGE, nullptr, DeathCause::HitCause::Overclock);
        addKillFeed(game, game.tr("BACKLASH", "RÜCKSCHLAG"), Vec3(0.5f, 0.7f, 1.0f));
        printf("Overclock: Backlash (health %.0f)\n", game.player.health);
    }

    if (!targets.empty()) {
        Vec3 lightningColor(0.5f, 0.7f, 1.0f);
        // Damage pass first, collecting kill indices: registerBotKill
        // can push_back splitter minis (reallocation), which would
        // dangle the Entity* targets. Indices are taken before any
        // kill is registered and re-fetched in the kill pass.
        std::vector<int> killIdx;
        for (int i = 0; i < (int)targets.size() && i < game.lightningChainCount; i++) {
            Vec3 start = game.player.pos + forward * 0.5f;
            Vec3 end = game.botHitCenter(*targets[i]);  // arc to the body
            const float grown = i == 0 ? focus : 1.0f;
            // Focus shows: whiter and thicker the longer it holds.
            LightningArc beam(start, end, lightningColor + Vec3(0.5f, 0.3f, 0.0f) * (grown - 1.0f), 0.15f, 10);
            beam.strands = 1 + (int)((grown - 1.0f) * 4.0f);
            game.lightningArcs.push_back(beam);
            hurtBot(game, *targets[i], ArenaWeapons::lightningDamage(game.lightningLevel) * grown * game.playerDamageScale() *
                                           bossDamageTakenScale(*targets[i]));
            game.hitmarkerTimer = 0.25f;
            if (targets[i]->health <= 0 && targets[i]->alive) {
                killIdx.push_back((int)(targets[i] - &game.bots[0]));
            }
        }
        // Fork: on from the first bot to the nearest ones not hit yet.
        if (const int forks = WeaponSpec::forkBots(3, game.pathLevel(3))) {
            const Vec3 at = game.botHitCenter(*targets[0]);
            std::vector<std::pair<float, int>> near;
            for (int i = 0; i < (int)game.bots.size(); i++) {
                const Entity& b = game.bots[(size_t)i];
                bool done = !b.alive;
                for (int k = 0; k < (int)targets.size() && k < game.lightningChainCount; k++) done = done || targets[(size_t)k] == &b;
                if (done) continue;
                const Vec3 c = game.botHitCenter(b);
                const float d = (c - at).length();
                if (d <= WeaponSpec::FORK_RADIUS && game.coverEntryT(at, c - at, 1.0f) < 0.0f) near.push_back({d, i});
            }
            std::sort(near.begin(), near.end());
            for (int k = 0; k < forks && k < (int)near.size(); k++) {
                Entity& b = game.bots[(size_t)near[(size_t)k].second];
                game.lightningArcs.push_back(LightningArc(at, game.botHitCenter(b), Vec3(0.7f, 0.5f, 1.0f), 0.15f, 8));
                hurtBot(game, b, ArenaWeapons::lightningDamage(game.lightningLevel) * WeaponSpec::FORK_DAMAGE * game.playerDamageScale() *
                                     bossDamageTakenScale(b));
                if (b.health <= 0.0f) killIdx.push_back(near[(size_t)k].second);
            }
        }
        std::vector<Vec3> storms;
        for (int idx : killIdx) {
            if (idx >= 0 && idx < (int)game.bots.size() && game.bots[idx].alive) {
                storms.push_back(game.botHitCenter(game.bots[idx]));
                registerBotKill(game, game.bots[idx], WeaponType::LIGHTNING_GUN, false);
            }
        }
        if (Masterpiece::has(game.masters, Masterpiece::STORM))
            for (const Vec3& at : storms) game.stormDischarge(at);
    } else {
        Vec3 end = game.player.pos + forward * game.lightningReach();
        // A bot in the crosshair but out of reach: the beam fizzles grey
        // into sparks and the HUD says so (a player on oa_reptctf11 fired
        // 57 beams at the wave-5 boss out of reach and died to it).
        const float aimed = game.aimedBotDistance(ArenaWeapons::LIGHTNING_AIM_COS);
        if (ArenaWeapons::lightningTooFar(aimed, game.lightningReach())) {
            game.lightningArcs.push_back(LightningArc(game.player.pos + forward * 0.5f, end, Vec3(0.45f, 0.45f, 0.5f), 0.08f, 10));
            // Sparks at most every 0.25 s: the beam fires ~20 times a second.
            if (game.lgTooFarT < 1.2f - 0.25f) spawnExplosion(game, end, Vec3(0.55f, 0.55f, 0.65f), 3);
            game.lgTooFarT = 1.2f;
        } else {
            game.lightningArcs.push_back(LightningArc(game.player.pos + forward * 0.5f, end, Vec3(0.3f, 0.5f, 1.0f), 0.1f, 6));
        }
    }
}

void updateWeapons(float dt, Game& game) {
    if (game.railgunCooldown > 0.0f) game.railgunCooldown -= dt;
    if (game.lightningCooldown > 0.0f) game.lightningCooldown -= dt;
    if (game.plasmaCooldown > 0.0f) game.plasmaCooldown -= dt;
    if (game.ghostCooldown > 0.0f) game.ghostCooldown -= dt;
    if (game.lgTooFarT > 0.0f) game.lgTooFarT -= dt;
}

void renderLightning(Game& game) {
    for (const auto& arc : game.lightningArcs) {
        float alpha = arc.life / arc.maxLife;
        Vec3 color = arc.color * alpha;

        for (int s = 0; s < arc.strands; s++) {
        // Strands sit round the first one, a hand's width apart.
        const Vec3 side = s == 0 ? Vec3(0, 0, 0)
                                 : Vec3(cosf(s * 2.1f), sinf(s * 2.1f), cosf(s * 2.1f + 1.0f)) * 0.035f;
        Vec3 points[12];
        points[0] = arc.start + side;
        points[arc.segments + 1] = arc.end + side;

        for (int i = 1; i <= arc.segments; i++) {
            float t = (float)i / (arc.segments + 1);
            Vec3 base = arc.start + side + (arc.end - arc.start) * t;
            float offset = arc.jitter * (1.0f - t * 0.5f);
            points[i] = Vec3(
                base.x + ((rand() % 100) / 100.0f - 0.5f) * offset,
                base.y + ((rand() % 100) / 100.0f - 0.5f) * offset,
                base.z + ((rand() % 100) / 100.0f - 0.5f) * offset
            );
        }

        for (int i = 0; i <= arc.segments; i++) {
            Vertex line[] = {
                Vertex(points[i], color),
                Vertex(points[i + 1], color)
            };
            game.renderer_->drawLineLoop(line, 2, color);
        }
        }
    }
}

Vec3 weaponSparkColor(WeaponType weapon) {
    switch (weapon) {
    case WeaponType::LIGHTNING_GUN: return Vec3(0.5f, 0.6f, 1.0f);
    case WeaponType::PLASMA_RIFLE: return Vec3(0.8f, 0.4f, 1.0f);
    case WeaponType::GHOST_SNIPER: return Vec3(0.2f, 0.6f, 1.0f);
    default: return Vec3(0.0f, 0.8f, 1.0f);
    }
}

void renderShockRings(Game& game) {
    constexpr int N = 40;
    for (const auto& r : game.shockRings) {
        const float left = r.life / r.maxLife;
        const float radius = HitFeel::ringRadius(r.radius, 1.0f - left);
        for (int k = 0; k < 3; k++) {  // three lines read as one thick one
            const Vec3 color = r.color * (left * (1.0f - 0.25f * k));
            const float rr = fmaxf(0.0f, radius - 0.07f * k);
            std::vector<Vertex> loop;
            for (int i = 0; i < N; i++) {
                const float a = 6.2831853f * i / N;
                loop.push_back(Vertex(r.pos + Vec3(cosf(a) * rr, 0.08f, sinf(a) * rr), color));
            }
            game.renderer_->drawLineLoop(loop.data(), N, color);
        }
    }
}
