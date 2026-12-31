// auto_player.cpp - see auto_player.h
#include "sim/auto_player.h"
#include "core/game.h"
#include "core/game_math.h"
#include "gameplay/specials.h"
#include "gameplay/unlocks.h"
#include "ui/hud.h"
#include "ui/shop_rows.h"
#include "world/map_arena.h"
#include "world/map_items.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {
float wrap(float a) {
    while (a > 3.14159265f) a -= 6.2831853f;
    while (a < -3.14159265f) a += 6.2831853f;
    return a;
}
float flat(const Vec3& a, const Vec3& b) { return sqrtf((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z)); }
// An unmarked stealth bot is only made out close by.
bool seen(const Entity& b, const Vec3& from) { return b.alive && (b.botType != 5 || b.ghostMarked || flat(b.pos, from) < 12.0f); }
}

const char* AutoPlayer::styleName(int s) { return s == PLASMA ? "plasma" : s == MIXED ? "mixed" : "lightning"; }

void AutoPlayer::startRun(const Config& c, unsigned seed) {
    *this = AutoPlayer();
    c_ = c;
    if (c_.style < 0) c_.style = LIGHTNING;
    if (c_.skill < 0.1f) c_.skill = 0.1f;
    rng_.seed(seed);
}

void AutoPlayer::letGo(Game& game) {
    for (int b : {Game::BIND_MOVE_FWD, Game::BIND_MOVE_BACK, Game::BIND_MOVE_LEFT, Game::BIND_MOVE_RIGHT}) game.keys[game.binds[b]] = false;
    game.keys[SDL_SCANCODE_LSHIFT] = game.keys[SDL_SCANCODE_SPACE] = false;
    game.shootRequested = false;
}

void AutoPlayer::act(Game& game, float dt) {
    letGo(game);
    if (game.state != GameState::PLAYING) return;
    if (game.waveComplete) {
        if (game.showUpgradeMenu) shop(game);
        return;
    }
    if (game.wave != wave_) {
        wave_ = game.wave;
        waveTime_ = 0.0f;
        target_ = -1;
    }
    waveTime_ += dt;
    fight(game, dt);
}

int AutoPlayer::pickTarget(const Game& game) const {
    int best = -1;
    float bestCost = 1e9f;
    for (int i = 0; i < (int)game.bots.size(); i++) {
        const Entity& b = game.bots[(size_t)i];
        if (!seen(b, game.player.pos)) continue;
        const Vec3 at = game.botHitCenter(b);
        // Near ones first, and who is in view and in sight.
        float cost = flat(b.pos, game.player.pos);
        cost += 6.0f * fabsf(wrap(atan2f(at.x - game.player.pos.x, -(at.z - game.player.pos.z)) - game.player.yaw));
        if (game.coverEntryT(game.player.pos, at - game.player.pos, 1.0f) >= 0.0f) cost += 25.0f;
        if (i == target_) cost -= 4.0f;  // no flicking back and forth
        if (cost < bestCost) { bestCost = cost; best = i; }
    }
    return best;
}

// The direction in the world as movement keys.
void AutoPlayer::move(Game& game, float wx, float wz, bool sprint) {
    const float len = sqrtf(wx * wx + wz * wz);
    if (len < 0.15f) return;
    wx /= len;
    wz /= len;
    float fx, fz, rx, rz;
    viewRelativeMove(game.player.yaw, 1, 0, fx, fz);
    viewRelativeMove(game.player.yaw, 0, 1, rx, rz);
    const float f = wx * fx + wz * fz, r = wx * rx + wz * rz;
    if (f > 0.38f) game.keys[game.binds[Game::BIND_MOVE_FWD]] = true;
    if (f < -0.38f) game.keys[game.binds[Game::BIND_MOVE_BACK]] = true;
    if (r > 0.38f) game.keys[game.binds[Game::BIND_MOVE_RIGHT]] = true;
    if (r < -0.38f) game.keys[game.binds[Game::BIND_MOVE_LEFT]] = true;
    game.keys[SDL_SCANCODE_LSHIFT] = sprint;
}

bool AutoPlayer::walkMap(Game& game, const Vec3& to, float dt) {
    if (!game.mapArena) return false;
    Vec3 goal = to;
    game.mapArena->botErrand(nav_, game.playerBody.feet, goal, dt);  // as the bots: a shut door's button first
    // A new goal far from the last one: plan afresh (bots keep moving, the
    // agent re-plans by itself when its goal drifts).
    if ((goal - navGoal_).length() > 8.0f) nav_.repath = 0.0f;
    navGoal_ = goal;
    const Vec3 feet = game.playerBody.feet;
    NavLeap leap;
    const Vec3 s = game.mapArena->nav().steer(game.mapArena->collision(), nav_, feet, goal, true, dt, &leap);
    // As the bots: in the middle of a lift going up, beside its shaft
    // until it is down.
    Vec3 clear;
    if (game.mapArena->liftHold(feet, clear)) {
        stallT_ = 0.0f;
        move(game, clear.x - feet.x, clear.z - feet.z, false);
        return true;
    }
    if (!leap.go && game.mapArena->liftClear(feet, s, clear)) {
        stallT_ = 0.0f;
        move(game, clear.x - feet.x, clear.z - feet.z, false);
        return true;
    }
    // The graph waits for a body right on a waypoint (0.08) or a leap's
    // start (0.15), as a bot stops there; keys move the player 0.17 a
    // frame, so it rocked about the point for good. Close by for 0.7 s:
    // on as a person would, with a jump when the leg is a leap.
    const float near = fabsf(s.x - feet.x) + fabsf(s.z - feet.z);
    if (nav_.idx == stallIdx_ && !nav_.path.empty() && !nav_.partial && near < 0.6f) stallT_ += dt;
    else stallT_ = 0.0f;
    stallIdx_ = nav_.idx;
    if (stallT_ > 0.7f && nav_.idx < nav_.path.size()) {
        const Vec3& w = nav_.path[nav_.idx];
        if (nav_.idx < nav_.leap.size() && nav_.leap[nav_.idx] > 0.0f) {
            if (game.playerBody.grounded)
                MapNav::startLeap(game.playerBody, NavLeap{true, (w.x - feet.x) / nav_.leap[nav_.idx], (w.z - feet.z) / nav_.leap[nav_.idx]});
        } else if (nav_.idx + 1 < nav_.leap.size() && nav_.leap[nav_.idx + 1] > 0.0f) {
            // At the start of a leap, never quite on it: from here.
            const Vec3& n = nav_.path[nav_.idx + 1];
            const float t = nav_.leap[nav_.idx + 1];
            if (game.playerBody.grounded) MapNav::startLeap(game.playerBody, NavLeap{true, (n.x - feet.x) / t, (n.z - feet.z) / t});
        } else if (nav_.idx + 1 < nav_.path.size()) {
            nav_.idx++;
            const Vec3& n = nav_.path[nav_.idx];
            move(game, n.x - feet.x, n.z - feet.z, true);
        }
        if (stallT_ > 1.5f) stallT_ = 0.0f;
        return true;
    }
    static const bool debug = getenv("NEON_AUTO_DEBUG") != nullptr;
    static float debugT = 0.0f;
    if (debug && (debugT += dt) > 1.0f) {
        debugT = 0.0f;
        printf("AutoNav: feet=%.1f,%.1f,%.1f goal=%.1f,%.1f,%.1f path=%zu idx=%zu partial=%d steer=%.2f,%.2f leap=%d water=%d\n", feet.x, feet.y,
               feet.z, goal.x, goal.y, goal.z, nav_.path.size(), nav_.idx, (int)nav_.partial, s.x, s.z, (int)leap.go,
               game.playerBody.waterLevel);
    }
    if (leap.go) {
        // A leap the graph proved with a bot's jump: flown the same way
        // (a jump on the keys at running speed missed the ledges).
        if (game.playerBody.grounded) MapNav::startLeap(game.playerBody, leap);
    } else if ((nav_.path.empty() || nav_.partial) && fabsf(s.x - feet.x) + fabsf(s.z - feet.z) < 0.3f) {
        // Off the graph (in a pool, on a ledge it has no node for): the
        // steer point is where it stands. Straight for the goal, jumping:
        // out of the water over the edge, or off the ledge. When that
        // leads nowhere, the other ways in turn, a second each.
        offGraphT_ += dt;
        const float turn = offGraphT_ < 2.0f ? 0.0f : 1.5707963f * (float)((int)offGraphT_ % 4);
        const float gx = goal.x - feet.x, gz = goal.z - feet.z;
        move(game, gx * cosf(turn) - gz * sinf(turn), gx * sinf(turn) + gz * cosf(turn), true);
        game.keys[SDL_SCANCODE_SPACE] = true;
    } else {
        offGraphT_ = 0.0f;
        move(game, s.x - feet.x, s.z - feet.z, true);  // steer gives the point to head for
    }
    // Head under water: up, or it drowns, unless the way goes on down
    // (out through the bottom of a pool): there it lets itself sink.
    const bool down = nav_.idx < nav_.path.size() && nav_.path[nav_.idx].y < feet.y - 0.5f;
    if (game.playerBody.waterLevel >= 2 && !down) game.keys[SDL_SCANCODE_SPACE] = true;
    return true;
}

void AutoPlayer::fight(Game& game, float dt) {
    const Vec3 me = game.player.pos;
    const bool ghost = game.loadout == Loadout::GHOST;
    const float healthShare = game.player.health / fmaxf(1.0f, game.maxHealth);

    int alive = 0, close = 0;
    bool boss = false, hidden = false;
    float nearest = 1e9f, wx = 0.0f, wz = 0.0f;
    for (const Entity& b : game.bots) {
        if (!b.alive) continue;
        alive++;
        boss = boss || b.botType == 4;
        hidden = hidden || !seen(b, me);
        if (!seen(b, me)) continue;
        const float d = flat(b.pos, me);
        nearest = fminf(nearest, d);
        if (d < 10.0f) close++;
        const float room = b.botType == 4 ? 10.0f : 7.0f;
        if (d < room && d > 0.01f) {  // away from whoever is on top of us
            const float w = 2.5f * (room - d) / room;
            wx += (me.x - b.pos.x) / d * w;
            wz += (me.z - b.pos.z) / d * w;
        }
    }

    bool walked = false;  // on a map: this frame's steps come from the nav graph
    const int t = pickTarget(game);
    if (t != target_) {
        target_ = t;
        targetTime_ = 0.0f;
    }
    targetTime_ += dt;
    strafeT_ -= dt;
    if (strafeT_ <= 0.0f) {
        strafe_ = rnd(0, 1) < 0.5f ? -1.0f : 1.0f;
        strafeT_ = rnd(0.7f, 1.8f);
    }

    if (t >= 0) {
        const Entity& b = game.bots[(size_t)t];
        const Vec3 at = game.botHitCenter(b);
        const float dx = at.x - me.x, dz = at.z - me.z, d = fmaxf(0.1f, sqrtf(dx * dx + dz * dz));
        const bool sight = game.coverEntryT(me, at - me, 1.0f) < 0.0f;
        blindT_ = sight ? 0.0f : blindT_ + dt;

        if (!ghost) {
            const bool inReach = (at - me).length() < game.lightningReach() * 0.97f;
            WeaponType w = WeaponType::LIGHTNING_GUN;
            if (c_.style == MIXED && !inReach) w = WeaponType::RAILGUN;
            if (c_.style == PLASMA) w = WeaponType::PLASMA_RIFLE;
            if (!game.hasLightning() && w == WeaponType::LIGHTNING_GUN) w = WeaponType::RAILGUN;
            game.currentWeapon = w;
        }
        const bool lightning = game.currentWeapon == WeaponType::LIGHTNING_GUN;

        // Aim: a hand that wanders around the target and turns only so fast.
        const float sigma = 0.022f / c_.skill, pull = 4.0f;
        std::normal_distribution<float> n(0.0f, sigma * sqrtf(2.0f * pull * dt));
        errYaw_ += -errYaw_ * pull * dt + n(rng_);
        errPitch_ += -errPitch_ * pull * dt + n(rng_);
        const float wantYaw = atan2f(dx, -dz) + errYaw_, wantPitch = -atan2f(at.y - me.y, d) + errPitch_;
        float dy = wrap(wantYaw - game.player.yaw), dp = wantPitch - game.player.pitch;
        const bool ready = targetTime_ > 0.18f / c_.skill;
        if (ready) {
            const float most = 9.0f * c_.skill * dt, share = fminf(1.0f, 14.0f * dt);
            dy = fmaxf(-most, fminf(most, dy * share));
            dp = fmaxf(-most, fminf(most, dp * share));
            game.mouseX = dy / game.mouseSensitivity;
            game.mouseY = dp / game.mouseSensitivity * (game.invertY ? -1.0f : 1.0f);
        }
        // Fires when it believes to be on the bot: its own error is unknown to it.
        const float off = fabsf(wrap(wantYaw - game.player.yaw)) * d;
        if (lightning) game.shootRequested = ready && sight && (at - me).length() < game.lightningReach();
        else game.shootRequested = ready && sight && off < 0.6f;

        // Distance: lightning has to stay in reach, the rest keeps away.
        const bool near = lightning || c_.style == MIXED || waveTime_ > 45.0f;  // a long wave: go and end it
        const float lo = near ? game.lightningReach() * 0.45f : 13.0f;
        const float hi = near ? game.lightningReach() * 0.80f : 24.0f;
        const float ux = dx / d, uz = dz / d;
        // On a map a target out of sight or on another floor is reached
        // along the graph; walking straight at it ran into walls.
        if (game.mapArena && (blindT_ > 0.6f || fabsf(b.body.feet.y - game.playerBody.feet.y) > 2.0f) &&
            healthShare >= 0.5f) {
            walked = walkMap(game, b.body.feet, dt);
        }
        if (d > hi || blindT_ > 1.0f) { wx += ux * 1.3f; wz += uz * 1.3f; }
        else if (d < lo) { wx -= ux; wz -= uz; }
        const float side = blindT_ > 1.0f ? 1.5f : 0.9f;  // around the cover
        wx += -uz * strafe_ * side;
        wz += ux * strafe_ * side;
    } else if (hidden && game.mapArena) {
        // Nobody in sight on a map: go to the nearest bot along the graph.
        const Entity* near = nullptr;
        float best = 1e9f;
        for (const Entity& b : game.bots)
            if (b.alive && (b.body.feet - game.playerBody.feet).length() < best) {
                best = (b.body.feet - game.playerBody.feet).length();
                near = &b;
            }
        if (near && healthShare >= 0.5f) {
            walked = walkMap(game, near->body.feet, dt);
            game.mouseX = 1.5f * dt / game.mouseSensitivity;
        }
    } else if (hidden) {
        // Only stealth bots left: keep to the middle and turn; when none
        // comes, go and look into the corners.
        static const float corner[5][2] = {{0, 0}, {-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
        const float* c = corner[waveTime_ < 25.0f ? 0 : 1 + (int)(waveTime_ / 6.0f) % 4];
        wx += (c[0] * game.arenaSize * 0.75f - me.x) * 0.1f;
        wz += (c[1] * game.arenaSize * 0.75f - me.z) * 0.1f;
        game.mouseX = 2.0f * dt / game.mouseSensitivity;
    }

    // Pickups: worth a detour when hurt.
    float pd = 22.0f;
    const PowerUp* pick = nullptr;
    for (const PowerUp& p : game.powerUps)
        if (flat(p.pos, me) < pd) { pd = flat(p.pos, me); pick = &p; }
    if (pick && pd > 0.1f) {
        const float w = healthShare < 0.6f ? 1.6f : 0.5f;
        wx += (pick->pos.x - me.x) / pd * w;
        wz += (pick->pos.z - me.z) / pd * w;
    }
    // On a map under half health: to the nearest health item, shooting on
    // the way (the sim's player does the same).
    if (game.mapArena && healthShare < 0.5f) {
        const bool shoot = game.shootRequested;
        const int item = MapItems::nearestIf(game.mapItems, game.playerBody.feet, [&](size_t i) {
            return MapItems::isHealth(game.mapItems[i].kind) && game.mapItems[i].available();
        });
        if (item >= 0) {
            letGo(game);  // the walk replaces the fight's steps; the trigger stays
            game.shootRequested = shoot;
            walked = walkMap(game, game.mapItems[(size_t)item].pos, dt);
        }
    }
    if (!walked) {
        // Off the walls (the flat arena's; a map's are its own).
        const float lim = game.arenaSize - 5.0f;
        if (!game.mapArena && fabsf(me.x) > lim) wx -= (me.x > 0 ? 1.0f : -1.0f) * 2.0f * fminf(1.0f, (fabsf(me.x) - lim) / 3.0f);
        if (!game.mapArena && fabsf(me.z) > lim) wz -= (me.z > 0 ? 1.0f : -1.0f) * 2.0f * fminf(1.0f, (fabsf(me.z) - lim) / 3.0f);
        move(game, wx, wz, nearest < 8.0f || nearest > 25.0f);
        if (rnd(0, 1) < 0.25f * dt) game.keys[SDL_SCANCODE_SPACE] = true;
        if (game.mapArena && game.playerBody.waterLevel >= 2) game.keys[SDL_SCANCODE_SPACE] = true;
    }

    // Specials: checked about three times a second, not on the first frame.
    if (waveTime_ < 0.8f || rnd(0, 1) > 3.0f * dt) return;
    if (ghost) {
        if (hidden) activateScannerSweep(game);
        else if (healthShare < 0.45f && close > 0 && game.cloakTimer <= 0.0f) activateCloak(game);
        else if (close >= 2) activateEMPBlast(game);
        else if (alive >= 5 || boss) activateTacNuke(game);
    } else {
        if (close > 0 && healthShare < 0.6f) activateShield(game);
        if (close >= 3 || (close > 0 && healthShare < 0.4f)) activateTimeSlow(game);
        if (alive >= 5 || boss || healthShare < 0.35f) activateNuclearBlast(game);
    }
}

void AutoPlayer::shop(Game& game) {
    auto buy = [&](int row) {
        const int before = game.upgradePoints;
        if (before > 0) applyUpgrade(game, row);
        return game.upgradePoints < before;
    };
    // Half health is where every badly hurt player starts the next wave.
    if (ShopRows::healthLow(game.player.health, game.maxHealth)) buy(ShopRows::HEAL);
    // One look at each overclock offer; half of them are taken.
    for (int row : {4, 5}) if (rnd(0, 1) < 0.5f) buy(row);
    for (int guard = 0; guard < 200 && game.upgradePoints > 0; guard++) {
        if (c_.spec > 0 && game.specPath == 0) game.specChoice = c_.spec;
        if (c_.spec >= 0 && game.specOffered() && buy(ShopRows::SPEC)) continue;
        const bool all = c_.master == Config::ALL_MASTERS;
        if (c_.master > 0 && game.masterOffered() && (all ? game.masterOpen() : game.masters == 0)) {
            if (!all) game.masterChoice = c_.master;
            if (buy(ShopRows::MASTER)) continue;
            break;  // saves for it
        }
        struct Row { int row, level; };
        const bool lg = game.hasLightning() && c_.style != PLASMA;
        const Row rows[] = {{2, game.healthLevel}, {lg ? 1 : 0, lg ? game.lightningLevel : game.railgunLevel}, {0, game.railgunLevel}, {3, game.speedLevel}};
        int best = -1, level = game.maxUpgradeLevel;
        for (const Row& r : rows) if (r.level < level) { level = r.level; best = r.row; }
        if (best >= 0 && buy(best)) continue;
        if (!buy(ShopRows::BONUS)) break;
    }
    game.showUpgradeMenu = false;
    game.nextWave();
}

// The runs, as fast as the machine goes: fixed steps, nothing drawn.
int Game::runAuto(const AutoPlayer::Config& cfg) {
    // Without sound: the first play of an effect makes its samples, with
    // rand(), and the first run would go another way than the rest.
    AudioManager* const audio = g_audio;
    MusicGenerator* const music = g_music;
    g_audio = nullptr;
    g_music = nullptr;
    int deaths = 0, waves = 0, stuck = 0;
    const Uint64 began = SDL_GetTicksNS();
    double played = 0.0;
    for (int i = 0; i < cfg.runs && running; i++) {
        const unsigned seed = cfg.seed + (unsigned)i;
        AutoPlayer pilot;
        pilot.startRun(cfg, seed);
        autoLives = cfg.lives - 1;
        // All overclocks open and nothing from the runs before: the same seed
        // plays the same run, alone or in a row.
        achievementProgress = AchievementSystem::AchievementProgress();
        for (int oc = 0; oc < OverclockRules::COUNT; oc++)
            if (const int a = Unlocks::unlockAchievement(oc); a >= 0) achievementProgress.unlocked[a / 32] |= 1u << (a % 32);
        resetGame();
        srand(seed);
        startNewRun(cfg.ghost ? Loadout::GHOST : Loadout::ARENA);
        jumpToWave(cfg.startWave);
        gameTime = 0.0f;
        int lastWave = wave;
        float inWave = 0.0f;
        const char* end = "done";
        while (state == GameState::PLAYING && wave <= cfg.maxWave) {
            pilot.act(*this, cfg.dt);
            update(cfg.dt);
            gameTime += cfg.dt;
            played += cfg.dt;
            inWave = wave == lastWave ? inWave + cfg.dt : 0.0f;
            lastWave = wave;
            if (inWave > cfg.stuckAfter) {  // a bot nobody can reach, or a player who does not find it
                end = "stuck";
                printf("AutoStuck: wave=%d you=%.1f,%.1f,%.1f arena=%.1f\n", wave, player.pos.x, player.pos.y, player.pos.z, arenaSize);
                for (const Entity& b : bots)
                    if (b.alive)
                        printf("AutoStuck: bot type=%d health=%.0f/%.0f at=%.1f,%.1f,%.1f speed=%.1f state=%d sight=%d\n", b.botType, b.health,
                               b.spawnHealth, b.pos.x, b.pos.y, b.pos.z, b.moveSpeed, (int)b.aiState.state,
                               coverEntryT(player.pos, botHitCenter(b) - player.pos, 1.0f) < 0.0f);
                if (mapArena)  // what moves near the player: a door that stays shut, a lift that hangs
                    for (const MapMover& m : mapArena->movers().movers()) {
                        float lo[3], hi[3];
                        m.boundsQ(lo, hi);
                        const Vec3 l = mapQToGame(lo[0], hi[1], lo[2]), h = mapQToGame(hi[0], lo[1], hi[2]);
                        const Vec3 f = playerBody.feet;
                        if (f.x < l.x - 5.0f || f.x > h.x + 5.0f || f.z < l.z - 5.0f || f.z > h.z + 5.0f) continue;
                        printf("AutoStuck: mover model=%d kind=%d lift=%d state=%d frac=%.2f x=%.1f..%.1f y=%.1f..%.1f z=%.1f..%.1f\n", m.model,
                               (int)m.kind, (int)m.lift, (int)m.state, m.frac, l.x, h.x, l.y, h.y, l.z, h.z);
                    }
                break;
            }
        }
        const bool dead = state == GameState::GAME_OVER;
        if (dead) end = "died";
        const int reached = dead || inWave > cfg.stuckAfter ? wave : cfg.maxWave;
        const int died = cfg.lives - 1 - autoLives + (dead ? 1 : 0);
        deaths += died;
        waves += reached;
        stuck += inWave > cfg.stuckAfter;
        printf("AutoRun: run=%d seed=%u map=%s loadout=%s style=%s end=%s wave=%d deaths=%d score=%d kills=%d cause=%s\n", i + 1, seed,
               cfg.map.empty() ? "flat" : cfg.map.c_str(), cfg.ghost ? "ghost" : "arena", cfg.ghost ? "sniper" : AutoPlayer::styleName(cfg.style), end, reached, died, score, kills,
               dead ? DeathCause::causeName(lastHit.cause, false) : "-");
    }
    resetGame();
    g_audio = audio;
    g_music = music;
    const double real = (SDL_GetTicksNS() - began) / 1e9;
    printf("AutoPlayer: %d runs, %d deaths, average wave %.1f, %d stuck; %.0f s played in %.1f s\n", cfg.runs, deaths,
           cfg.runs ? (double)waves / cfg.runs : 0.0, stuck, played, real);
    return stuck;
}
