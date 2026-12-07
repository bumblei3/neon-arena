// menu.cpp - Menu system for neon arena prototype
#include "game.h"

void Game::updateMenu(float dt) {
    stateTimer += dt;
}

void Game::renderMenu() {
    // Use beginFrame()/endFrame() for proper rendering
    renderer_->beginFrame();
    renderer_->clear(0.02f, 0.02f, 0.05f, 1.0f);

    // Animated menu background: slow orbit around the arena
    float ang = gameTime * 0.12f;
    Vec3 eye(cosf(ang) * 20.0f, 5.0f, sinf(ang) * 20.0f);
    Vec3 center(0, 1.0f, 0);
    Vec3 up(0, 1, 0);
    Mat4 view = Mat4::lookAt(eye, center, up);
    float aspect = (float)renderer_->getWidth() / renderer_->getHeight();
    Mat4 proj = Mat4::perspective(1.1f, aspect, 0.1f, 200.0f);
    renderer_->setView(view);
    renderer_->setProjection(proj);
    renderer_->setViewPos(eye);

    // Render plasma background
    renderArena();

    renderer_->endFrame();
    renderer_->beginOverlay();

    // Framed panel: neon edge + dark inner quad. Title, items and
    // controls all live inside it — the old layout floated the title
    // above the box and let the control lines run off-screen behind it.
    auto quad = [&](float x0, float y0, float x1, float y1, Vec3 c) {
        Vertex box[] = {
            Vertex(Vec3(x0, y0, 0), c), Vertex(Vec3(x1, y0, 0), c),
            Vertex(Vec3(x1, y1, 0), c), Vertex(Vec3(x0, y1, 0), c),
        };
        renderer_->drawQuad(box);
    };
    quad(-0.455f, -0.535f, 0.455f, 0.535f, Vec3(0.0f, 0.45f, 0.5f));
    quad(-0.44f, -0.52f, 0.44f, 0.52f, Vec3(0.01f, 0.02f, 0.06f));

    // Title (inside the panel; scale 1.35 keeps it narrower than the box)
    text_.drawTextCentered("NEON ARENA", 0.33f, 1.35f, Vec3(0.0f, 0.8f, 1.0f));
    text_.drawTextCentered("WAVE SURVIVAL", 0.245f, 0.8f, Vec3(0.55f, 0.62f, 0.75f));

    Vertex divider[] = {
        Vertex(Vec3(-0.36f, 0.195f, 0), Vec3(0.0f, 0.5f, 0.55f)),
        Vertex(Vec3(0.36f, 0.195f, 0), Vec3(0.0f, 0.5f, 0.55f)),
    };
    renderer_->drawLineLoop(divider, 2, Vec3(0.0f, 0.5f, 0.55f));

    // Menu items with a highlight bar behind the selection
    for (int i = 0; i < (int)menuItems.size(); i++) {
        float yPos = 0.105f - i * 0.105f; // text baseline
        Vec3 itemColor = (i == menuSelection) ?
            Vec3(0.0f, 1.0f, 0.8f) : Vec3(0.55f, 0.58f, 0.62f);

        if (i == menuSelection) {
            quad(-0.405f, yPos - 0.012f, 0.405f, yPos + 0.072f, Vec3(0.0f, 0.22f, 0.20f));
        }
        text_.drawText(menuItems[i], -0.34f, yPos, 1.0f, itemColor);
    }

    // Controls: short lines that fit the panel (max ~28 chars at scale 0.5)
    const Vec3 ctrlColor(0.55f, 0.6f, 0.72f);
    text_.drawTextCentered("ARENA: RAIL / LG / PLASMA", -0.355f, 0.5f, ctrlColor);
    text_.drawTextCentered("GHOST: SNIPER + CLOAK", -0.415f, 0.5f, ctrlColor);
    text_.drawTextCentered("WASD+MOUSE AIM / LMB FIRE", -0.475f, 0.5f, ctrlColor);

    SDL_GL_SwapWindow(window_);
}

void Game::renderPauseMenu() {
    // Use beginFrame()/endFrame() for proper rendering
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

    // Render game world in background
    renderArena();
    renderBots(*this);
    renderProjectiles();
    renderParticles();
    renderLightning(*this);

    renderer_->endFrame();
    renderer_->beginOverlay();

    // Dark overlay (drawn after post-processing)
    float cx = 0.0f, cy = 0.0f;
    Vertex box[] = {
        Vertex(Vec3(cx - 0.2f, cy - 0.12f, 0), Vec3(0, 0, 0.25f)),
        Vertex(Vec3(cx + 0.2f, cy - 0.12f, 0), Vec3(0, 0, 0.25f)),
        Vertex(Vec3(cx + 0.2f, cy + 0.12f, 0), Vec3(0, 0, 0.25f)),
        Vertex(Vec3(cx - 0.2f, cy + 0.12f, 0), Vec3(0, 0, 0.25f)),
    };
    renderer_->drawQuad(box);

    text_.drawTextCentered("PAUSED", 0.05f, 1.5f, Vec3(0.0f, 0.8f, 1.0f));
    text_.drawTextCentered("ESC: RESUME    Q: QUIT TO MENU", -0.08f, 0.8f, Vec3(0.4f, 0.4f, 0.5f));

    SDL_GL_SwapWindow(window_);
}

void Game::renderOptions() {
    // Use beginFrame()/endFrame() for proper rendering
    renderer_->beginFrame();
    renderer_->clear(0.02f, 0.02f, 0.05f, 1.0f);

    // Animated background: same orbit as the main menu
    float ang = gameTime * 0.12f;
    Vec3 eye(cosf(ang) * 20.0f, 5.0f, sinf(ang) * 20.0f);
    Vec3 center(0, 1.0f, 0);
    Vec3 up(0, 1, 0);
    Mat4 view = Mat4::lookAt(eye, center, up);
    float aspect = (float)renderer_->getWidth() / renderer_->getHeight();
    Mat4 proj = Mat4::perspective(1.1f, aspect, 0.1f, 200.0f);
    renderer_->setView(view);
    renderer_->setProjection(proj);
    renderer_->setViewPos(eye);

    // Render plasma background
    renderArena();

    renderer_->endFrame();
    renderer_->beginOverlay();

    // Overlay box (drawn after post-processing)
    Vertex box[] = {
        Vertex(Vec3(-0.35f, -0.35f, 0), Vec3(0, 0, 0.15f)),
        Vertex(Vec3(0.35f, -0.35f, 0), Vec3(0, 0, 0.15f)),
        Vertex(Vec3(0.35f, 0.35f, 0), Vec3(0, 0, 0.15f)),
        Vertex(Vec3(-0.35f, 0.35f, 0), Vec3(0, 0, 0.15f)),
    };
    renderer_->drawQuad(box);

    // Title
    text_.drawTextCentered("OPTIONS", 0.28f, 1.8f, Vec3(0.0f, 0.8f, 1.0f));

    // Options items
    Vec3 selColor(0.0f, 1.0f, 0.8f);
    Vec3 normColor(0.5f, 0.5f, 0.5f);

    // Sensitivity
    Vec3 sensColor = (menuSelection == 0) ? selColor : normColor;
    text_.drawText("SENSITIVITY: ", -0.2f, 0.1f, 1.0f, sensColor);
    // Show value bar
    float sensPct = mouseSensitivity / 0.005f;
    Vertex sensBar[] = {
        Vertex(Vec3(0.1f, 0.09f, 0), sensColor),
        Vertex(Vec3(0.1f + sensPct * 0.3f, 0.09f, 0), sensColor),
    };
    renderer_->drawLineLoop(sensBar, 2, sensColor);

    // Bloom intensity (value bar like sensitivity; LEFT/RIGHT adjusts)
    Vec3 bloomColor = (menuSelection == 1) ? selColor : normColor;
    text_.drawText("BLOOM: ", -0.2f, -0.02f, 1.0f, bloomColor);
    float bloomPct = bloomIntensity / 2.0f;
    Vertex bloomBar[] = {
        Vertex(Vec3(0.1f, -0.03f, 0), bloomColor),
        Vertex(Vec3(0.1f + bloomPct * 0.3f, -0.03f, 0), bloomColor),
    };
    renderer_->drawLineLoop(bloomBar, 2, bloomColor);

    // Back
    Vec3 backColor = (menuSelection == 2) ? selColor : normColor;
    text_.drawTextCentered("BACK", -0.2f, 1.0f, backColor);

    // Controls
    text_.drawTextCentered("LEFT/RIGHT: CHANGE    ESC: BACK", -0.32f, 0.7f, Vec3(0.3f, 0.3f, 0.4f));

    SDL_GL_SwapWindow(window_);
}

void Game::renderGameOver() {
    // Use beginFrame()/endFrame() for proper rendering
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

    // Render game world in background
    renderArena();
    renderBots(*this);
    renderProjectiles();
    renderParticles();
    renderLightning(*this);

    renderer_->endFrame();
    renderer_->beginOverlay();

    // Red overlay (drawn after post-processing)
    float cx = 0.0f, cy = 0.0f;
    Vertex box[] = {
        Vertex(Vec3(cx - 0.25f, cy - 0.18f, 0), Vec3(0.15f, 0, 0)),
        Vertex(Vec3(cx + 0.25f, cy - 0.18f, 0), Vec3(0.15f, 0, 0)),
        Vertex(Vec3(cx + 0.25f, cy + 0.18f, 0), Vec3(0.15f, 0, 0)),
        Vertex(Vec3(cx - 0.25f, cy + 0.18f, 0), Vec3(0.15f, 0, 0)),
    };
    renderer_->drawQuad(box);

    text_.drawTextCentered("GAME OVER", 0.12f, 1.8f, Vec3(1.0f, 0.2f, 0.2f));
    text_.drawTextCentered("SCORE: " + std::to_string(score), 0.0f, 1.0f, Vec3(1.0f, 0.8f, 0.0f));
    text_.drawTextCentered("HIGH:  " + std::to_string(highScore), -0.08f, 1.0f, Vec3(0.6f, 0.6f, 0.6f));
    text_.drawTextCentered("WAVES: " + std::to_string(wave - 1) + "  KILLS: " + std::to_string(kills), -0.16f, 0.9f, Vec3(0.5f, 0.5f, 0.5f));
    text_.drawTextCentered("SPACE: RETRY    ESC: MENU", -0.24f, 0.8f, Vec3(0.5f, 0.5f, 0.5f));

    SDL_GL_SwapWindow(window_);
}
