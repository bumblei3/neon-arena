// game_render.cpp - drawing a frame of the game
#include "ui/hud_space.h"
#include "core/game.h"
#include "core/perf_profiler.h"
#include "render/screenshot.h"
#include <cstring>
#include <cmath>
#include <cstdio>
#include <cctype>
#include <algorithm>

void Game::hudGroup(float x, float y) {
    if (largeHud) renderer_->setHudZoom(x, y, HUD_LARGE);
}
void Game::hudGroupEnd() {
    if (largeHud) renderer_->setHudZoom(0.0f, 0.0f, 1.0f);
}

void Game::present() {
    frameCounter++;
    renderer_->applyColorAid(colorAid);
    if (!screenshotPath.empty() && frameCounter >= screenshotFrame) {
        int w = 0, h = 0;
        SDL_GetWindowSizeInPixels(window_, &w, &h);
        bool ok = saveGlScreenshot(screenshotPath, w, h);
        printf("screenshot %s: %s (%dx%d)\n", screenshotPath.c_str(), ok ? "saved" : "FAILED", w, h);
        if (mapArena)
            printf("map %s: %d of %zu surfaces drawn\n", mapArena->name().c_str(),
                   mapArena->world().lastDrawn(), mapArena->world().data().draws.size());
        fflush(stdout);
        screenshotPath.clear();
        running = false;
    }
    SDL_GL_SwapWindow(window_);
}

void Game::addShockRing(const Vec3& at, const Vec3& color, float radius) {
    if (radius > 0.0f) shockRings.push_back({at, color, radius, 0.55f, 0.55f});
}

// A stronger flash that still runs is kept; EFFECTS: REDUCED weakens all.
void Game::flashScreen(float strength, const Vec3& color, float aberration, bool edge) {
    if (!renderer_) return;
    strength *= HitFeel::flashScale(reducedEffects);
    if (strength >= renderer_->hitFlashIntensity) {
        renderer_->setHitFlashColor(color, edge);
        renderer_->setHitFlash(strength);
    }
    if (!reducedEffects) renderer_->setChromaticAberration(fmaxf(renderer_->chromaticAberrationAmount, aberration));
}

void Game::updatePostProcessing(float dt) {
    if (!renderer_) return;
    // Eye in a liquid: tint the view (in play or paused over it; a menu
    // or a flat-arena run shows none).
    {
        const bool inMap = mapArena && (state == GameState::PLAYING || state == GameState::PAUSED ||
                                        state == GameState::WAVE_COMPLETE || state == GameState::GAME_OVER);
        int under = 0;
        if (inMap && eyeLiquid == MapCollision::kWater) under = 1;
        else if (inMap && eyeLiquid == MapCollision::kSlime) under = 2;
        else if (inMap && eyeLiquid == MapCollision::kLava) under = 3;
        renderer_->setUnderLiquid(under);
    }
    float hitFlash = renderer_->hitFlashIntensity;
    if (hitFlash > 0.0f) {
        hitFlash -= dt * 3.0f;
        if (hitFlash < 0.0f) hitFlash = 0.0f;
        renderer_->setHitFlash(hitFlash);
    }
    float ca = renderer_->chromaticAberrationAmount;
    if (ca > 0.0f) {
        ca -= dt * 4.0f;
        if (ca < 0.0f) ca = 0.0f;
        renderer_->setChromaticAberration(ca);
    }
    if (gameOver) {
        float gov = renderer_->gameOverVignette;
        gov += dt * 0.5f;
        if (gov > 0.5f) gov = 0.5f;  // the arena stays visible
        renderer_->setGameOverVignette(gov);
    } else {
        renderer_->setGameOverVignette(0.0f);  // a new run starts bright
    }
}

void Game::render() {
    PerfProfiler::beginSection("render");
    // Menus show no tint, flash or darkening of the run left behind.
    if (renderer_ && (state == GameState::MENU || state == GameState::OPTIONS || state == GameState::HELP ||
                      state == GameState::MAP_SELECT || state == GameState::ACHIEVEMENTS ||
                      state == GameState::DAILY)) {
        renderer_->setUnderLiquid(0);
        renderer_->setGameOverVignette(0.0f);
        renderer_->setHitFlash(0.0f);
        renderer_->setChromaticAberration(0.0f);
    }
    if (state == GameState::MENU) {
        renderMenu();
        PerfProfiler::endFrame();
        return;
    }

    if (state == GameState::OPTIONS) {
        renderOptions();
        PerfProfiler::endFrame();
        return;
    }

    if (state == GameState::HELP) {
        renderHelp();
        PerfProfiler::endFrame();
        return;
    }

    if (state == GameState::DAILY) {
        renderDaily();
        return;
    }
    if (state == GameState::ACHIEVEMENTS) {
        renderAchievements();
        PerfProfiler::endFrame();
        return;
    }

    if (state == GameState::MAP_SELECT) {
        renderMapSelect();
        PerfProfiler::endFrame();
        return;
    }

    if (showUpgradeMenu && waveComplete) {
        renderer_->beginFrame();
        renderer_->clear(0.02f, 0.02f, 0.05f, 1.0f);

        Vec3 forward(
            sinf(player.yaw) * cosf(player.pitch),
            -sinf(player.pitch),
            -cosf(player.yaw) * cosf(player.pitch)
        );
        Vec3 eye = player.pos;
        Vec3 center = eye + forward;
        Vec3 up(0, 1, 0);

        Mat4 view = Mat4::lookAt(eye, center, up);
        float aspect = (float)renderer_->getWidth() / renderer_->getHeight();
        Mat4 proj = Mat4::perspective(1.1f, aspect, 0.1f, 200.0f);

        renderer_->setView(view);
        renderer_->setProjection(proj);
        renderer_->setViewPos(eye);

        renderArena();
        renderBots(*this);
        renderProjectiles();
        renderParticles();
        renderLightning(*this);
        renderShockRings(*this);

        renderer_->endFrame();
        renderer_->beginOverlay();

        renderUpgradeMenu(*this);
        PerfProfiler::endFrame();
        return;
    }

    if (state == GameState::PAUSED) {
        renderPauseMenu();
        PerfProfiler::endFrame();
        return;
    }

    if (state == GameState::GAME_OVER) {
        renderGameOver();
        PerfProfiler::endFrame();
        return;
    }

    Vec3 forward(
        sinf(player.yaw) * cosf(player.pitch),
        -sinf(player.pitch),
        -cosf(player.yaw) * cosf(player.pitch)
    );
    
    Vec3 eye, center;
    float fov;
    
    eye = player.pos;
    center = eye + forward;
    fov = ((loadout == Loadout::GHOST && adsHeld)
        ? GhostRules::ADS_FOV
        : GhostRules::HIP_FOV) * fovScale;
    
    // A shake rolls the view only: the crosshair stays on its target.
    const float roll = shake.roll(reducedEffects);
    const Vec3 right(cosf(player.yaw), 0, sinf(player.yaw));
    Vec3 up = Vec3(0, 1, 0) * cosf(roll) + right * sinf(roll);
    Mat4 view = Mat4::lookAt(eye, center, up);
    float aspect = (float)renderer_->getWidth() / renderer_->getHeight();
    Mat4 proj = Mat4::perspective(fov, aspect, 0.1f, 200.0f);
    
    renderer_->setView(view);
    renderer_->setProjection(proj);
    worldView = view;
    worldProjection = proj;
    renderer_->setViewPos(eye);
    
    renderer_->setBloomIntensity(bloomIntensity);

    renderer_->beginFrame();
    renderer_->clear(0.02f, 0.02f, 0.05f, 1.0f);

    renderArena();
    renderBots(*this);
    renderProjectiles();
    renderParticles();
    renderLightning(*this);
    renderShockRings(*this);
    renderPowerUps(*this);
    renderMapItems(*this);
    renderSpecialEffects(*this);
    renderEchoGhost();
    renderViewModel3D();

    renderer_->endFrame();
    renderer_->beginOverlay();

    renderHUD(*this);
    renderViewModel();

    // Achievement popup
    if (achievementPopupTimer > 0.0f) {
        float popupY = 0.3f;
        float alpha = fminf(1.0f, achievementPopupTimer / 0.5f);
        if (achievementPopupTimer > 2.5f) alpha = fminf(1.0f, (3.0f - achievementPopupTimer) / 0.5f);
        Vec3 popupColor = achievementPopupColor * alpha;
        menuText_.drawTextCentered(tr("ACHIEVEMENT UNLOCKED", "ERFOLG FREIGESCHALTET"), popupY, 0.8f, popupColor);
        menuText_.drawTextCentered(achievementPopupText, popupY - 0.06f, 1.0f, popupColor);
        menuText_.drawTextCentered(achievementPopupDesc, popupY - 0.12f, 0.7f, popupColor * 0.7f);
    }

    PerfProfiler::endSection("render");
    PerfProfiler::endFrame();
    present();
}

void Game::renderParticles() {
    if (!particleSystem) return;
    int count;
    const float* data = particleSystem->getRenderBuffer(count);
    if (count > 0) {
        renderer_->drawParticlesECS(data, count);
    }
}

void Game::renderArena() {
    renderer_->drawSky(gameTime);
    if (mapArena) {
        // BSP map instead of the flat floor, walls and cover blocks.
        mapArena->setLook(mapNeon ? 1.0f : 0.0f, gameTime);
        mapArena->draw(renderer_->getProjection(), renderer_->getView(),
                       renderer_->getViewPos());
        return;
    }
    renderer_->drawGround(gameTime, arenaSize);

    // Solid wall panels (dark gradient) so the arena reads as an enclosed
    // space; the cyan outline loops below mark the top/bottom edges.
    float A = arenaSize, h = 5.0f;
    {
        Vec3 botC(0.02f, 0.05f, 0.10f), topC(0.08f, 0.16f, 0.28f);
        Vertex walls[4][4] = {
            { Vertex(Vec3(-A, 0, -A), botC), Vertex(Vec3(A, 0, -A), botC),
              Vertex(Vec3(A, h, -A), topC), Vertex(Vec3(-A, h, -A), topC) },
            { Vertex(Vec3(A, 0, -A), botC), Vertex(Vec3(A, 0, A), botC),
              Vertex(Vec3(A, h, A), topC), Vertex(Vec3(A, h, -A), topC) },
            { Vertex(Vec3(A, 0, A), botC), Vertex(Vec3(-A, 0, A), botC),
              Vertex(Vec3(-A, h, A), topC), Vertex(Vec3(A, h, A), topC) },
            { Vertex(Vec3(-A, 0, A), botC), Vertex(Vec3(-A, 0, -A), botC),
              Vertex(Vec3(-A, h, -A), topC), Vertex(Vec3(-A, h, A), topC) },
        };
        for (auto& w : walls) renderer_->drawSceneQuad(w);
    }

    // Outline rectangles at floor/top (bright cyan) and mid-height
    // (dimmer), plus corner posts so the enclosure and its corners
    // read from inside the arena.
    Vec3 wallColor(0.0f, 0.8f, 1.0f);
    auto wallRect = [&](float y, const Vec3& c) {
        Vertex rect[4] = {
            Vertex(Vec3(-A, y, -A), c), Vertex(Vec3(A, y, -A), c),
            Vertex(Vec3(A, y, A), c), Vertex(Vec3(-A, y, A), c)
        };
        renderer_->drawLineLoop(rect, 4, c);
    };
    wallRect(0.0f, wallColor);
    wallRect(h, wallColor);
    wallRect(h * 0.5f, Vec3(0.05f, 0.55f, 0.70f));

    Vec3 postColor(0.35f, 1.0f, 1.0f);
    const float corners[4][2] = {{-A, -A}, {A, -A}, {A, A}, {-A, A}};
    for (auto& cn : corners) {
        Vertex post[] = {
            Vertex(Vec3(cn[0], 0, cn[1]), postColor),
            Vertex(Vec3(cn[0], h, cn[1]), postColor)
        };
        renderer_->drawLineLoop(post, 2, postColor);
    }

    // Procedural cover blocks (seeded per wave): dark boxes with a
    // cyan top edge, same gradient language as the walls.
    for (const auto& b : coverBlocks) {
        float x0 = b.cx - b.hx, x1 = b.cx + b.hx;
        float z0 = b.cz - b.hz, z1 = b.cz + b.hz;
        Vec3 cBot(0.02f, 0.05f, 0.10f), cTop(0.06f, 0.12f, 0.22f);
        Vertex topQuad[] = {
            Vertex(Vec3(x0, b.h, z0), cTop), Vertex(Vec3(x1, b.h, z0), cTop),
            Vertex(Vec3(x1, b.h, z1), cTop), Vertex(Vec3(x0, b.h, z1), cTop)
        };
        renderer_->drawSceneQuad(topQuad);
        Vertex sides[4][4] = {
            { Vertex(Vec3(x0, 0, z0), cBot), Vertex(Vec3(x1, 0, z0), cBot),
              Vertex(Vec3(x1, b.h, z0), cTop), Vertex(Vec3(x0, b.h, z0), cTop) },
            { Vertex(Vec3(x1, 0, z0), cBot), Vertex(Vec3(x1, 0, z1), cBot),
              Vertex(Vec3(x1, b.h, z1), cTop), Vertex(Vec3(x1, b.h, z0), cTop) },
            { Vertex(Vec3(x1, 0, z1), cBot), Vertex(Vec3(x0, 0, z1), cBot),
              Vertex(Vec3(x0, b.h, z1), cTop), Vertex(Vec3(x1, b.h, z1), cTop) },
            { Vertex(Vec3(x0, 0, z1), cBot), Vertex(Vec3(x0, 0, z0), cBot),
              Vertex(Vec3(x0, b.h, z0), cTop), Vertex(Vec3(x0, b.h, z1), cTop) },
        };
        for (auto& s : sides) renderer_->drawSceneQuad(s);
        Vertex topRect[] = {
            Vertex(Vec3(x0, b.h, z0), Vec3(0.0f, 0.5f, 0.65f)),
            Vertex(Vec3(x1, b.h, z0), Vec3(0.0f, 0.5f, 0.65f)),
            Vertex(Vec3(x1, b.h, z1), Vec3(0.0f, 0.5f, 0.65f)),
            Vertex(Vec3(x0, b.h, z1), Vec3(0.0f, 0.5f, 0.65f))
        };
        renderer_->drawLineLoop(topRect, 4, Vec3(0.0f, 0.5f, 0.65f));
    }
}

void Game::renderProjectiles() {
    for (auto& proj : projectiles) {
        Vec3 projColor = proj.fromPlayer ? Vec3(0.0f, 1.0f, 1.0f) : Vec3(1.0f, 0.3f, 0.0f);
        float s = 0.5f;

        Vertex line[] = {
            Vertex(proj.pos - proj.dir * s * 2.0f, projColor * 0.3f),
            Vertex(proj.pos, projColor),
        };
        renderer_->drawLineLoop(line, 2, projColor);
    }
}

void Game::renderEchoGhost() {
    // A wire column where the player was at this point of the last wave:
    // rings at the feet and the eye, four struts. Touch it for a speed
    // boost; a bot that walks into it is stunned.
    if (!echoSystem || !echoSystem->isActive()) return;
    const EchoGhost& g = echoSystem->getGhost();
    if (!g.active || g.alpha <= 0.0f) return;
    const Vec3 col = Vec3(0.3f, 0.9f, 1.0f) * (0.35f + 0.65f * g.alpha);
    const float r = 0.45f;
    const float top = g.posY + 0.2f, bottom = g.posY - playerHeight;
    const int N = 12;
    for (float y : {bottom, top, (bottom + top) * 0.5f}) {
        Vertex ring[N];
        for (int i = 0; i < N; i++) {
            const float a = (float)i / N * 6.2831853f + gameTime;
            ring[i] = Vertex(Vec3(g.posX + cosf(a) * r, y, g.posZ + sinf(a) * r), col);
        }
        renderer_->drawLineLoop(ring, N, col);
    }
    for (int i = 0; i < 4; i++) {
        const float a = i * 1.5707963f + gameTime;
        Vertex strut[] = {
            Vertex(Vec3(g.posX + cosf(a) * r, bottom, g.posZ + sinf(a) * r), col),
            Vertex(Vec3(g.posX + cosf(a) * r, top, g.posZ + sinf(a) * r), col),
        };
        renderer_->drawLineLoop(strut, 2, col);
    }
}
