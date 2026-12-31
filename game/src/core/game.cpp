// game.cpp - Game logic implementation with wave survival gameplay
#include "gameplay/overclock_text.h"
#include "core/game.h"
#include "core/frame_pacing.h"
#include "input/gamepad.h"
#include "gameplay/unlocks.h"
#include "ai/bot_spawn_helpers.h"
#include "gameplay/weapons.h"
#include "gameplay/specials.h"
#include "core/perf_profiler.h"
#include "ai/last_bots.h"
#include <cstring>
#include <cmath>
#include <cstdio>
#include <cctype>
#include <algorithm>

Game::Game() {
    for (int i = 0; i < SDL_SCANCODE_COUNT; i++) {
        keys[i] = false;
    }
}

Game::~Game() {
    shutdown();
}

void Game::resolveCover(Vec3& pos, float radius, float feetY) {
    for (const auto& b : coverBlocks) {
        if (feetY >= b.h - 0.05f) continue; // feet at/above top: no side collision
        float nx = fmaxf(b.cx - b.hx, fminf(b.cx + b.hx, pos.x));
        float nz = fmaxf(b.cz - b.hz, fminf(b.cz + b.hz, pos.z));
        float dx = pos.x - nx, dz = pos.z - nz;
        float d2 = dx * dx + dz * dz;
        if (d2 >= radius * radius) continue;
        if (d2 > 1e-8f) {
            float d = sqrtf(d2);
            pos.x = nx + dx / d * radius;
            pos.z = nz + dz / d * radius;
        } else {
            // Center inside the box: push out along smallest penetration.
            float left = pos.x - (b.cx - b.hx), right = (b.cx + b.hx) - pos.x;
            float nearZ = pos.z - (b.cz - b.hz), farZ = (b.cz + b.hz) - pos.z;
            float m = left;
            int axis = 0;
            float dir = -1.0f;
            if (right < m) { m = right; axis = 0; dir = 1.0f; }
            if (nearZ < m) { m = nearZ; axis = 1; dir = -1.0f; }
            if (farZ < m) { axis = 1; dir = 1.0f; }
            if (axis == 0) pos.x = b.cx + dir * (b.hx + radius);
            else pos.z = b.cz + dir * (b.hz + radius);
        }
    }
}

float Game::coverEntryT(const Vec3& org, const Vec3& seg, float tMax) const {
    float best = -1.0f;
    if (mapArena) {
        // Map walls stop hitscan and lightning like cover blocks do.
        float f = mapArena->collision().trace(org, org + seg * tMax);
        if (f < 1.0f) best = f * tMax;
    }
    for (const auto& b : coverBlocks) {
        float tmin = 0.0f, tmax = tMax;
        bool ok = true;
        const float mins[3] = {b.cx - b.hx, 0.0f, b.cz - b.hz};
        const float maxs[3] = {b.cx + b.hx, b.h, b.cz + b.hz};
        const float o[3] = {org.x, org.y, org.z};
        const float s[3] = {seg.x, seg.y, seg.z};
        for (int a = 0; a < 3 && ok; a++) {
            if (fabsf(s[a]) < 1e-8f) {
                if (o[a] < mins[a] || o[a] > maxs[a]) ok = false;
            } else {
                float t1 = (mins[a] - o[a]) / s[a];
                float t2 = (maxs[a] - o[a]) / s[a];
                if (t1 > t2) { float tmp = t1; t1 = t2; t2 = tmp; }
                tmin = fmaxf(tmin, t1);
                tmax = fminf(tmax, t2);
                if (tmin > tmax) ok = false;
            }
        }
        if (ok && (best < 0.0f || tmin < best)) best = tmin;
    }
    return best;
}

bool Game::init(SDL_Window* window) {
    window_ = window;
    loadOptions();
    dailyResults = Daily::load(UserPaths::file("daily.dat"));
    pastRuns = RunResults::load(UserPaths::file("runs.dat"));
    rivals = Rival::load(UserPaths::file("rival.dat"));

    renderer_ = new Renderer();
    if (!renderer_->init(window, DEFAULT_WINDOW_WIDTH, DEFAULT_WINDOW_HEIGHT)) {
        fprintf(stderr, "Failed to initialize renderer\n");
        return false;
    }
    {
        // The compositor may hand out a different size (scaling, tiling,
        // restored maximized state): match the buffers to the real one.
        int pw = 0, ph = 0;
        if (SDL_GetWindowSizeInPixels(window, &pw, &ph) && pw > 0 && ph > 0 &&
            (pw != DEFAULT_WINDOW_WIDTH || ph != DEFAULT_WINDOW_HEIGHT))
            renderer_->resize(pw, ph);
    }

    if (!text_.init()) {
        fprintf(stderr, "Failed to initialize text renderer\n");
        return false;
    }

    // Menu font (baked TTF atlas); falls back to the bitmap font inside
    // MenuTextRenderer when the atlas file is missing.
    menuText_.init(&text_);

    // Initialize particle system
    particleSystem = new ParticleSystem();
    particleSystem->init();

    spatialHash = new SpatialHash();
    g_spatialHash = spatialHash;

    // Initialize overclock system
    overclock = new OverclockManager();

    // MD3 bot models from OpenArena pk3s when available (primitive
    // bots remain the fallback when no OA data is installed).
    md3Bots = new Md3Library();
    if (!md3Bots->load(findOaPk3s()))
        printf("md3 bots: no OA pk3/model found, using primitive bots\n");

    // Initialize echo system
    echoSystem = new EchoSystem();
    echoSystem->init();
    PerfProfiler::startRecording();

    SDL_SetWindowRelativeMouseMode(window_, true);
    GamepadInput::init();
    loadHighScore(*this);
    AchievementSystem::loadFile(achievementProgress, UserPaths::file("achievements.dat").c_str());
    setupArena();
    // Optional WaveEditor overrides: a waves.json next to the binary
    // (written by the neon-tools editor) drives overridden waves.
    if (FILE* wf = fopen("waves.json", "r")) {
        fclose(wf);
        WaveEditor::load("waves.json");
    }
    {
        auto r = BalancingDB::get().analyze();
        printf("Balance: DPS w1=%.1f w10=%.1f | TTK w1=%.2fs w10=%.2fs | survival w10=%.1fs w20=%.1fs\n",
            r.totalDpsP1, r.totalDpsP10, r.timeToKillW1, r.timeToKillW10, r.survivalScoreW10, r.survivalScoreW20);
    }

    player.pos = Vec3(0, DEFAULT_PLAYER_HEIGHT, 0);
    player.health = DEFAULT_MAX_HEALTH;
    player.alive = true;
    player.yaw = 0;
    player.pitch = 0;

    wave = 0;
    waveComplete = true;
    waveBreak = 0;
    updateMenuItems();

    return true;
}

void Game::shutdown() {
    finishWaveStats("quit");
    leaveRun();
    saveAchievements();
    if (mapArena) {
        mapArena->shutdown();
        delete mapArena;
        mapArena = nullptr;
    }
    if (!renderer_ && !particleSystem && !spatialHash && !overclock && !echoSystem) return;
    GamepadInput::shutdown();
    if (spatialHash) {
        delete spatialHash;
        spatialHash = nullptr;
        g_spatialHash = nullptr;
    }
    if (particleSystem) {
        delete particleSystem;
        particleSystem = nullptr;
    }
    if (overclock) {
        delete overclock;
        overclock = nullptr;
    }
    if (md3Bots) {
        md3Bots->shutdown();
        delete md3Bots;
        md3Bots = nullptr;
    }
    if (echoSystem) {
        delete echoSystem;
        echoSystem = nullptr;
    }
    
    if (renderer_) {
        renderer_->shutdown();
        delete renderer_;
        renderer_ = nullptr;
    }
}

void Game::setupArena() {
    bots.clear();
    projectiles.clear();
}

void Game::run() {
    // Pace frames to the display's refresh rate with ns timers. The old
    // fixed 60 FPS cap measured in whole milliseconds made dt jump between
    // 16 and 17 ms and, on a 144/200 Hz panel, showed frames for an uneven
    // number of refreshes (judder). VSync still caps the swap. The FPS
    // cap option (fpsCap) can pace below the monitor (frame_pacing.h).
    float monitorHz = 0.0f;
    if (const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window_)))
        monitorHz = mode->refresh_rate;
    int pacedCap = -1;
    Uint64 frameNs = 0;
    Uint64 lastTime = SDL_GetTicksNS();

    while (running) {
        if (fpsCap != pacedCap) {  // start, or changed in the options menu
            pacedCap = fpsCap;
            const FramePacing pacing = framePacing(monitorHz, fpsCap);
            frameNs = (Uint64)(1e9 / pacing.hz);
            SDL_GL_SetSwapInterval(pacing.vsync ? 1 : 0);
            printf("Frame pacing: %.1f Hz (%s, VSync %s)\n", pacing.hz,
                   fpsCap ? "cap" : "auto", pacing.vsync ? "on" : "off");
        }
        Uint64 now = SDL_GetTicksNS();
        float dt = (float)((now - lastTime) / 1e9);
        lastTime = now;

        if (dt > 0.1f) dt = 0.1f; // Cap at 100ms

        PerfProfiler::beginFrame();
        PerfProfiler::beginSection("game");
        handleInput(dt);
        update(dt);
        PerfProfiler::endSection("game");
        const Uint64 tUpdate = SDL_GetTicksNS();
        render();
        PerfProfiler::endFrame();  // here: the pages leave render() early, and one forgot it

        Uint64 frameTime = SDL_GetTicksNS() - now;
        // NEON_SPIKES=1: every frame over 40 ms, split into update and
        // render, with the map textures loaded in it.
        static const bool logSpikes = getenv("NEON_SPIKES") != nullptr;
        if (logSpikes) {
            int texN = 0;
            unsigned long long texNs = 0;
            if (mapArena) mapArena->world().takeTexLoads(texN, texNs);
            if (frameTime > 40000000ull)
                printf("SPIKE t %.2f frame %.1f ms update %.1f render %.1f tex %d (%.1f ms) state %d wave %d\n",
                       gameTime, frameTime / 1e6, (tUpdate - now) / 1e6, (SDL_GetTicksNS() - tUpdate) / 1e6,
                       texN, texNs / 1e6, (int)state, wave);
        }
        if (frameTime < frameNs) {
            SDL_DelayPrecise(frameNs - frameTime);
        }

        gameTime += dt;
    }
}

void Game::handleInput(float dt) {
    (void)dt;
    inputSystem.pollEvents(*this);
}

void Game::handleKeyDown(SDL_Event& event) {
    inputSystem.handleKeyDown(*this, event);
}

void Game::handlePlayingKeyDown(SDL_Event& event) {
    inputSystem.handlePlayingKeyDown(*this, event);
}

void Game::handleOptionsKeyDown(SDL_Event& event) {
    inputSystem.handleOptionsKeyDown(*this, event);
}

void Game::handleKeyUp(SDL_Event& event) {
    inputSystem.handleKeyUp(*this, event);
}

void Game::handleMouseMotion(SDL_Event& event) {
    inputSystem.handleMouseMotion(*this, event);
}

void Game::handleMouseButton(SDL_Event& event) {
    inputSystem.handleMouseButton(*this, event);
}

void Game::updateMenuItems() {
    menuSystem.updateItems(*this);
}

void Game::handleMenuInput(SDL_Event& event) {
    menuSystem.handleInput(*this, event);
}

void Game::update(float dt) {
    // Only these three run the game. The other pages used to fall through:
    // behind the open options a wave started after 3 s, its bots killed the
    // player, and the game over deleted the savegame.
    if (state != GameState::PLAYING && state != GameState::PAUSED && state != GameState::GAME_OVER) {
        if (g_music) g_music->playScene(MusicScene::MENU);
        updateMenu(dt);
        return;
    }
    if (state == GameState::PAUSED) return;
    if (state == GameState::GAME_OVER || (waveComplete && !gameOver)) {
        if (particleSystem) particleSystem->update(dt);
        updateEffects(dt);
        updatePostProcessing(dt);
    }
    if (state == GameState::GAME_OVER) return;

    if (gameOver) {
        state = GameState::GAME_OVER;
        finishWaveStats("failed");
        if (g_music) g_music->playScene(MusicScene::GAME_OVER);
        if (echoSystem) echoSystem->stopRecording();
        if (!dailyKey) SavegameManager::remove();  // that save is another run's
        return;
    }

    if (waveComplete) {
        waveBreak = advanceWaveBreak(waveBreak, dt, showUpgradeMenu, upgradePoints);
        if (waveBreak >= nextWaveDelay) nextWave();
        return;
    }

    if (tutorialActive) {  // no waves, stats, game over or wave clear
        updateGameplay(dt);
        updateSpatialHash();
        checkCollisions();
        updateAudio(dt);
        updateHudTimers(dt);
        updatePostProcessing(dt);
        updateTutorial(dt);
        return;
    }
    if (!waveStats.active()) beginWaveStats(true);  // resumed mid-wave (savegame)
    waveStats.tick(dt);
    runTotals.time += dt;
    updateGameplay(dt);
    updateEchoSystem(dt);
    updateSpatialHash();
    checkCollisions();
    updateAudio(dt);
    updateHudTimers(dt);
    updateAchievements();
    updatePostProcessing(dt);
    checkWaveComplete();
    checkPlayerDeath();
}

void Game::updateGameplay(float dt) {
    if (mapArena) updateMapMovers(dt);
    if (railOnly()) currentWeapon = WeaponType::RAILGUN;
    updatePlayer(dt);
    // Time Slow (Arena R): bots move, turn and attack at a third of the
    // speed while it runs (the timer used to run down with no effect).
    updateBots(*this, timeSlowTimer > 0.0f ? dt * TIME_SLOW_FACTOR : dt);
    updateProjectiles(dt);
    applyMirrorHits(*this);
    if (particleSystem) particleSystem->update(dt);

    // Overclock effects (overclock_rules.h)
    if (int leak = OverclockRules::scoreLeak(scoreDecayRate, dt, scoreLeakCarry))
        score = score > leak ? score - leak : 0;
    if (phaseShiftTimer > 0.0f) phaseShiftTimer -= dt;
    plasmaHeat = OverclockRules::plasmaHeatCool(plasmaHeat, dt);

    updateWeapons(dt, *this);
    updatePowerUps(dt, *this);
    updateMapItems(dt, *this);
    updateScore(dt, *this);
    updateSpecials(dt, *this);
    UpdateModifiers(modifierState, dt);
    if (modifierState.regenActive && player.health < maxHealth) {
        player.health = fminf(maxHealth, player.health + 3.0f * dt);
    }
    // Fusion arena shrink: walls close in over the wave (floor at 35% size)
    if (!waveComplete) fusionTime += dt;
    float shrinkRate = FusionArenaShrinkRate(currentFusion);
    if (shrinkRate > 0.0f && !mapArena) {  // a BSP map has no walls to move
        arenaSize = fmaxf(baseArenaSize * 0.35f, arenaSize - shrinkRate * dt);
    }
    updateEffects(dt);
    if (hitmarkerTimer > 0.0f) hitmarkerTimer = fmaxf(0.0f, hitmarkerTimer - dt);
    hitDirs.update(dt);
    {
        int alive = 0;
        for (const auto& b : bots) alive += b.alive ? 1 : 0;
        lastBotsT = LastBots::advance(lastBotsT, waveStats.active(), alive, (int)bots.size(), dt);
    }
    viewmodelKick = fmaxf(0.0f, viewmodelKick - dt * 6.0f);
    updateKillFeed(dt, *this);
    updateDamageNumbers(dt, *this);

    if (loadout == Loadout::GHOST) {
        ghostEnergy = GhostRules::addEnergy(ghostEnergy, GhostRules::ENERGY_REGEN * dt);
        if (cloakTimer <= 0.0f) {
            lastKnownPlayerX = player.pos.x;
            lastKnownPlayerZ = player.pos.z;
        }
    }
}

void Game::updateEchoSystem(float dt) {
    if (!overclock || !echoSystem) return;
    echoSystem->update(dt);

    if (echoSystem->isRecording()) {
        echoSystem->recordFrame(
            player.pos.x, player.pos.y, player.pos.z,
            player.vx, player.vy, player.vz,
            player.yaw, player.pitch, gameTime);
    }

    // The boost is applied in the player's speed factor while it runs
    // (player_system.cpp); it used to multiply playerSpeed and then reset
    // it to the default, which also wiped MOVE SPEED and Adrenaline.
    float unusedSpeed = playerSpeed;
    if (echoSystem->checkPlayerBoost(player.pos.x, player.pos.y, player.pos.z, unusedSpeed))
        printf("Echo: boost (wave %d)\n", wave);

    // A bot that walks into the echo is stunned (it used to be a visual
    // effect only).
    for (int i = 0; i < (int)bots.size(); i++) {
        if (!bots[i].alive) continue;
        const Vec3 c = botHitCenter(bots[i]);
        if (echoSystem->checkBotCollision(c.x, c.y, c.z, i)) {
            BotAI::setState(bots[i].aiState, BotAI::State::STUNNED);
            bots[i].aiState.stunDuration = EchoSystem::BOT_STUN_DURATION;
            bots[i].aiState.stateTimer = 0.0f;
            addKillFeed(*this, tr("ECHO STUN", "ECHO BETÄUBT"), Vec3(0.4f, 0.9f, 1.0f));
            printf("Echo: bot stunned (wave %d)\n", wave);
        }
    }

}

void Game::updateSpatialHash() {
    if (!spatialHash) return;
    spatialHash->clear();
    for (int i = 0; i < (int)bots.size(); i++) {
        if (bots[i].alive) {
            spatialHash->insert(i, bots[i].pos.x, bots[i].pos.z);
        }
    }
}

void Game::updateAudio(float dt) {
    int aliveBots = 0;
    bool bossActive = false;
    for (const auto& bot : bots) {
        if (bot.alive) {
            aliveBots++;
            if (bot.botType == 4) bossActive = true;
        }
    }
    if (g_audio) {
        AudioPolish::setListenerPosition(player.pos.x, player.pos.z);
        g_audio->setListenerYaw(player.yaw);
        AudioPolish::update(dt, aliveBots, wave, bossActive, arenaSize > ARENA_MAX_SIZE);
        if (g_music) g_music->setIntensity(AudioPolish::getIntensity());
        // Low health: a heartbeat that quickens as health drops.
        const float beat = heartbeatInterval(player.health, maxHealth);
        if (beat > 0.0f && !gameOver) {
            heartbeatT -= dt;
            if (heartbeatT <= 0.0f) {
                g_audio->playSFX("heartbeat");
                heartbeatT = beat;
            }
        } else {
            heartbeatT = 0.0f;
        }
    }
}

void Game::updateHudTimers(float dt) {
    if (hitFeedbackTimer > 0.0f) { hitFeedbackTimer -= dt; if (hitFeedbackTimer < 0.0f) hitFeedbackTimer = 0.0f; }
    if (waveAnnounceTimer > 0.0f) { waveAnnounceTimer -= dt; if (waveAnnounceTimer < 0.0f) waveAnnounceTimer = 0.0f; }
    updateSpecialsHUD(*this, dt);
    if (stealthHintTimer > 0.0f) stealthHintTimer = fmaxf(0.0f, stealthHintTimer - dt);
    if (fusionDisplayTimer > 0.0f) { fusionDisplayTimer -= dt; if (fusionDisplayTimer < 0.0f) fusionDisplayTimer = 0.0f; }
    // Was a fixed -0.016 per rendered frame: at 200 FPS the 3 s popup
    // vanished in under a second.
    if (achievementPopupTimer > 0.0f) { achievementPopupTimer -= dt; if (achievementPopupTimer < 0.0f) achievementPopupTimer = 0.0f; }
}

void Game::updateAchievements() {
    if (achievementPopupTimer <= 0.0f && !pendingAchievements.empty()) {
        AchievementSystem::ID id = pendingAchievements.front();
        pendingAchievements.erase(pendingAchievements.begin());
        achievementPopupText = AchievementSystem::nameOf(id, german);
        achievementPopupDesc = AchievementSystem::descriptionOf(id, german);
        // An achievement that opens an overclock says so (unlocks.h).
        const int oc = Unlocks::overclockFor(id);
        if (oc >= 0 && overclock) {
            std::string name = OverclockRules::nameText(oc, overclock->getUpgrades()[oc].name, german);
            for (char& c : name) c = (char)toupper((unsigned char)c);
            achievementPopupDesc = tr("NEW OVERCLOCK: ", "NEUER OVERCLOCK: ") + name;
        }
        achievementPopupColor = Vec3(0.0f, 1.0f, 0.8f);
        achievementPopupTimer = 3.0f;
        if (g_audio) g_audio->playAchievement();
    }

    AchievementSystem::ID newlyUnlocked[8];
    int newCount = AchievementSystem::consumeNewlyUnlocked(newlyUnlocked, 8);
    for (int i = 0; i < newCount; i++) {
        pendingAchievements.push_back(newlyUnlocked[i]);
    }
}

// Short-lived looks only. Also runs while the shop or the game over page
// is up: the last kill's burst used to hang in the air behind them.
void Game::updateEffects(float dt) {
    shake.update(dt);
    for (auto& r : shockRings) r.life -= dt;
    shockRings.erase(std::remove_if(shockRings.begin(), shockRings.end(),
                                    [](const ShockRing& r) { return r.life <= 0.0f; }), shockRings.end());
    if (killmarkerTimer > 0.0f) killmarkerTimer = fmaxf(0.0f, killmarkerTimer - dt);
    for (auto& arc : lightningArcs) arc.life -= dt;
    lightningArcs.erase(std::remove_if(lightningArcs.begin(), lightningArcs.end(),
                                       [](const LightningArc& a) { return a.life <= 0.0f; }), lightningArcs.end());
}

float Game::bossHealthShare(const Entity& bot) const {
    float full = bot.spawnHealth;
    if (full <= 0.0f) {  // loaded from a save
        getBotMaxHealth(wave, bot.botType, full);
        full *= botHealthScale();
    }
    return bot.health / full;
}

void Game::updatePlayer(float dt) {
    playerSystem.update(*this, dt);
}

void Game::updateProjectiles(float dt) {
    for (auto& proj : projectiles) {
        if (proj.fromPlayer && proj.weapon == WeaponType::PLASMA_RIFLE) steerPlasma(proj, dt);
        proj.prevPos = proj.pos;
        proj.pos = proj.pos + proj.dir * proj.speed * dt;
        proj.life -= dt;
        // A player rail shot that runs out of range hit nothing.
        if (proj.life <= 0 && proj.railMissCosts)
            railMissFeedback(*this);
    }

    projectiles.erase(
        std::remove_if(projectiles.begin(), projectiles.end(),
            [](const Projectile& p) { return p.life <= 0; }),
        projectiles.end()
    );
}

void Game::checkCollisions() {
    // Check power-up collection
    for (int i = (int)powerUps.size() - 1; i >= 0; i--) {
        if (distance(player.pos, powerUps[i].pos) < 2.0f) {
            collectPowerUp(*this, i);
        }
    }
    // Check projectile hits
    for (auto it = projectiles.begin(); it != projectiles.end(); ) {
        bool hit = false;
        bool hitBot = false;
        Vec3 impact = it->pos;  // where a wall or cover stopped it (Blast)

        // Map walls stop projectiles (player and bot shots alike).
        if (mapArena) {
            int model = -1;
            float f = mapArena->collision().trace(it->prevPos, it->pos, &model);
            if (f < 1.0f && it->fromPlayer) mapArena->shootModel(model);  // shootable doors/buttons
            if (f < 1.0f) {
                Vec3 entry = it->prevPos + (it->pos - it->prevPos) * f;
                spawnExplosion(*this, entry, Vec3(1.0f, 0.5f, 0.2f), 12);
                impact = entry;
                hit = true;
            }
        }

        // Cover blocks stop projectiles: segment (prevPos->pos) vs
        // block AABB slab test, sparks at the entry surface point.
        for (const auto& b : coverBlocks) {
            Vec3 seg = it->pos - it->prevPos;
            float tmin = 0.0f, tmax = 1.0f;
            bool ok = true;
            const float mins[3] = {b.cx - b.hx, 0.0f, b.cz - b.hz};
            const float maxs[3] = {b.cx + b.hx, b.h, b.cz + b.hz};
            const float org[3] = {it->prevPos.x, it->prevPos.y, it->prevPos.z};
            const float sgm[3] = {seg.x, seg.y, seg.z};
            for (int a = 0; a < 3 && ok; a++) {
                if (fabsf(sgm[a]) < 1e-8f) {
                    if (org[a] < mins[a] || org[a] > maxs[a]) ok = false;
                } else {
                    float t1 = (mins[a] - org[a]) / sgm[a];
                    float t2 = (maxs[a] - org[a]) / sgm[a];
                    if (t1 > t2) { float tmp = t1; t1 = t2; t2 = tmp; }
                    tmin = fmaxf(tmin, t1);
                    tmax = fminf(tmax, t2);
                    if (tmin > tmax) ok = false;
                }
            }
            if (ok) {
                float te = fmaxf(0.0f, fminf(1.0f, tmin));
                Vec3 entry = it->prevPos + seg * te;
                if (tmin < 0.0f) {
                    // Spawned already inside (point-blank): snap the
                    // entry to the nearest box face so sparks stay visible.
                    float dL = entry.x - (b.cx - b.hx), dR = (b.cx + b.hx) - entry.x;
                    float dN = entry.z - (b.cz - b.hz), dS = (b.cz + b.hz) - entry.z;
                    float m = dL; int face = 0;
                    if (dR < m) { m = dR; face = 1; }
                    if (dN < m) { face = 2; }
                    if (dS < m) { face = 3; }
                    if (face == 0) entry.x = b.cx - b.hx;
                    else if (face == 1) entry.x = b.cx + b.hx;
                    else if (face == 2) entry.z = b.cz - b.hz;
                    else entry.z = b.cz + b.hz;
                }
                spawnExplosion(*this, entry, Vec3(1.0f, 0.5f, 0.2f), 12);
                if (!hit) impact = entry;  // a wall before it came first
                hit = true;
                break;
            }
        }

        if (!hit && it->fromPlayer) {
            for (auto& bot : bots) {
                if (!bot.alive) continue;
                // Distance to the bot's hit capsule (vertical segment).
                Vec3 c = botHitCenter(bot);
                float hh = botHitHalfHeight(bot);
                c.y = fmaxf(c.y - hh, fminf(c.y + hh, it->pos.y));
                if (distance(it->pos, c) < 1.5f * botHitRadiusFactor(bot)) {
                    if (it->statBin >= 0) countHit(weaponStat(it->weapon), it->statBin);
                    hurtBot(*this, bot, it->damage * playerDamageScale() * bossDamageTakenScale(bot));
                    hitmarkerTimer = 0.25f;
                    if (bot.health > 0.0f)  // a kill bursts by itself
                        spawnExplosion(*this, it->pos, weaponSparkColor(it->weapon), 6);
                    if (it->railMissCosts) railHitRefund(*this);
                    // Weapon path (weapon_spec.h): found before the kill,
                    // which can move `bots`, and hit after it.
                    std::vector<int> more[2];  // pierce, arc: both with a double path
                    if (it->weapon == WeaponType::RAILGUN)
                        for (int p : {1, 2})
                            more[p - 1] = railSpecTargets((int)(&bot - bots.data()), it->pos, it->dir, it->life * it->speed, p);
                    std::vector<int> blast;
                    if (it->weapon == WeaponType::PLASMA_RIFLE) blast = plasmaBlastTargets((int)(&bot - bots.data()), it->pos);
                    if (bot.health <= 0) {
                        bool ambush = cloakTimer > 0.0f || ghostAmbushActive;
                        registerBotKill(*this, bot, it->weapon, ambush);
                    } else if (g_audio) {
                        g_audio->playHitAt(bot.pos.x, bot.pos.z, player.pos.x, player.pos.z);
                    }
                    for (int p : {1, 2}) hitRailSpecTargets(more[p - 1], p, it->pos, it->damage);
                    hitPlasmaBlast(blast, it->pos, it->damage);
                    hit = true;
                    hitBot = true;
                    break;
                }
            }
        } else if (!hit) {
            if (distance(it->pos, player.pos) < 1.0f) {
                // The shot came from back along its path.
                const Vec3 shotFrom = player.pos - it->dir * 10.0f;
                const bool landed = notifyPlayerHit(*this, it->damage * FusionBotDamageScale(currentFusion) *
                                           EarlyWaveBotDamageScale(wave) *
                                           botDamageScale(), &shotFrom,
                                DeathCause::causeForBotType(it->sourceType));
                if (landed) botHitLanded(*this, it->sourceBot);
                hit = true;
            }
        }

        // A player rail shot stopped by a wall or cover hit no bot.
        if (hit && it->railMissCosts && !hitBot)
            railMissFeedback(*this);
        // Blast also bursts where a wall or cover stopped the bolt.
        if (hit && !hitBot && it->fromPlayer && it->weapon == WeaponType::PLASMA_RIFLE)
            hitPlasmaBlast(plasmaBlastTargets(-1, impact), impact, it->damage);
        if (hit) {
            it = projectiles.erase(it);
        } else {
            ++it;
        }
    }
}

Vec3 Game::normalize(Vec3 v) {
    float len = v.length();
    return len > 0 ? Vec3(v.x / len, v.y / len, v.z / len) : Vec3();
}

float Game::distance(Vec3 a, Vec3 b) {
    return (a - b).length();
}

float Game::aimTargetDistance() const {
    Vec3 fwd(sinf(player.yaw) * cosf(player.pitch), -sinf(player.pitch),
             -cosf(player.yaw) * cosf(player.pitch));
    float bestCos = -2.0f, bestDist = -1.0f;
    for (const auto& bot : bots) {
        if (!bot.alive) continue;
        Vec3 to = bot.pos - player.pos;
        float d = to.length();
        if (d < 1e-4f) return 0.0f;
        float c = (to.x * fwd.x + to.y * fwd.y + to.z * fwd.z) / d;
        if (c > bestCos) { bestCos = c; bestDist = d; }
    }
    return bestDist;
}

float Game::aimedBotDistance(float minCos) const {
    Vec3 fwd(sinf(player.yaw) * cosf(player.pitch), -sinf(player.pitch),
             -cosf(player.yaw) * cosf(player.pitch));
    float bestCos = minCos, bestDist = -1.0f;
    for (const auto& bot : bots) {
        if (!bot.alive) continue;
        const Vec3 to = botHitCenter(bot) - player.pos;
        const float d = to.length();
        if (d < 1e-4f) continue;
        const float c = to.dot(fwd) / d;
        if (c <= bestCos || coverEntryT(player.pos, to, 1.0f) >= 0.0f) continue;
        bestCos = c;
        bestDist = d;
    }
    return bestDist;
}

void Game::applySceneOptions(bool look, float dx, float dy, int weaponNum, bool fire) {
    if (state != GameState::PLAYING) return;
    if (look) applyLook(player.yaw, player.pitch, dx, dy, mouseSensitivity, invertY);
    if (loadout == Loadout::ARENA && weaponNum >= 1 && weaponNum <= 3) {
        const WeaponType w[3] = {WeaponType::RAILGUN, WeaponType::LIGHTNING_GUN,
                                 WeaponType::PLASMA_RIFLE};
        currentWeapon = w[weaponNum - 1];
    }
    if (fire) holdFire = true;
}

Vec3 Game::botHitCenter(const Entity& b) const {
    if (!md3Bots || !md3Bots->loaded()) return b.pos;
    return Vec3(b.pos.x, botModelCenterY(b.pos.y, b.groundY, b.botType), b.pos.z);
}

float Game::botHitHalfHeight(const Entity& b) const {
    return (md3Bots && md3Bots->loaded()) ? BOT_HIT_HALF_HEIGHT * botModelScale(b.botType) : 0.0f;
}

float Game::botHitRadiusFactor(const Entity& b) const {
    return (md3Bots && md3Bots->loaded()) ? BOT_HIT_RADIUS_SCALE * botModelScale(b.botType) : 1.0f;
}

void Game::saveAchievements() {
    AchievementSystem::saveFile(achievementProgress, UserPaths::file("achievements.dat").c_str());
}
