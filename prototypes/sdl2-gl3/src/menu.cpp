// menu.cpp - Menu system for neon arena prototype
#include "game.h"

void Game::updateMenu(float dt) {
    stateTimer += dt;
}

void Game::renderMenu() {
    // Use beginFrame()/endFrame() for proper rendering
    renderer_->beginFrame();
    renderer_->clear(0.02f, 0.02f, 0.05f, 1.0f);

    // Animated menu background: slow orbit around the arena, gentle
    // vertical bob so the backdrop feels alive behind the panel
    float ang = gameTime * 0.16f;
    Vec3 eye(cosf(ang) * 20.0f, 5.0f + sinf(gameTime * 0.35f) * 1.2f, sinf(ang) * 20.0f);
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
    // Pulsing neon border (energy follows the same clock as the orbit)
    float pulse = 0.5f + 0.5f * sinf(gameTime * 2.2f);
    Vec3 borderColor(0.0f, 0.45f + 0.17f * pulse, 0.5f + 0.22f * pulse);
    quad(-0.455f, -0.535f, 0.455f, 0.535f, borderColor);
    quad(-0.44f, -0.52f, 0.44f, 0.52f, Vec3(0.01f, 0.02f, 0.06f));

    // Title (inside the panel; scale 1.35 keeps it narrower than the box).
    // Drop shadow first, then the bright face.
    menuText_.drawTextCentered("NEON ARENA", 0.33f - 0.008f, 1.35f, Vec3(0.0f, 0.10f, 0.14f));
    menuText_.drawTextCentered("NEON ARENA", 0.33f, 1.35f, Vec3(0.25f, 0.95f, 1.0f));
    menuText_.drawTextCentered("WAVE SURVIVAL", 0.245f, 0.8f, Vec3(0.55f, 0.62f, 0.75f));

    // Accent ticks flanking the subtitle
    Vec3 accentColor(0.0f, 0.5f, 0.55f);
    Vertex accentL[] = {
        Vertex(Vec3(-0.40f, 0.255f, 0), accentColor),
        Vertex(Vec3(-0.32f, 0.255f, 0), accentColor),
    };
    Vertex accentR[] = {
        Vertex(Vec3(0.32f, 0.255f, 0), accentColor),
        Vertex(Vec3(0.40f, 0.255f, 0), accentColor),
    };
    renderer_->drawLineLoop(accentL, 2, accentColor);
    renderer_->drawLineLoop(accentR, 2, accentColor);

    Vertex divider[] = {
        Vertex(Vec3(-0.36f, 0.22f, 0), Vec3(0.0f, 0.5f, 0.55f)),
        Vertex(Vec3(0.36f, 0.22f, 0), Vec3(0.0f, 0.5f, 0.55f)),
    };
    renderer_->drawLineLoop(divider, 2, Vec3(0.0f, 0.5f, 0.55f));

    // Menu items with a highlight bar behind the selection, a bobbing
    // cursor marker and slightly enlarged selected text
    for (int i = 0; i < (int)menuItems.size(); i++) {
        float yPos = 0.13f - i * 0.082f; // text baseline (fits 6 items)
        bool selected = (i == menuSelection);
        Vec3 itemColor = selected ?
            Vec3(0.25f, 1.0f, 0.85f) : Vec3(0.55f, 0.58f, 0.62f);

        if (selected) {
            Vec3 barColor(0.0f, 0.20f + 0.06f * pulse, 0.19f + 0.05f * pulse);
            quad(-0.405f, yPos - 0.012f, 0.405f, yPos + 0.068f, barColor);
            float cursorX = -0.395f + sinf(gameTime * 6.0f) * 0.006f;
            menuText_.drawText(">", cursorX, yPos, 1.1f, Vec3(0.2f, 1.0f, 0.85f));
        }
        menuText_.drawText(menuItems[i], -0.34f, yPos, selected ? 1.12f : 1.0f, itemColor);
    }

    // Controls: short lines that fit the panel (max ~28 chars at scale 0.5),
    // set off by a divider so they read as a footer block
    Vertex ctrlDivider[] = {
        Vertex(Vec3(-0.36f, -0.315f, 0), Vec3(0.0f, 0.35f, 0.4f)),
        Vertex(Vec3(0.36f, -0.315f, 0), Vec3(0.0f, 0.35f, 0.4f)),
    };
    renderer_->drawLineLoop(ctrlDivider, 2, Vec3(0.0f, 0.35f, 0.4f));
    const Vec3 ctrlColor(0.55f, 0.6f, 0.72f);
    menuText_.drawTextCentered("ARENA: RAIL / LG / PLASMA", -0.36f, 0.5f, ctrlColor);
    menuText_.drawTextCentered("GHOST: SNIPER + CLOAK", -0.41f, 0.5f, ctrlColor);
    menuText_.drawTextCentered("WASD+MOUSE AIM / LMB FIRE", -0.46f, 0.5f, ctrlColor);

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

    // Framed panel (same style as main menu)
    auto quad = [&](float x0, float y0, float x1, float y1, Vec3 c) {
        Vertex box[] = {
            Vertex(Vec3(x0, y0, 0), c), Vertex(Vec3(x1, y0, 0), c),
            Vertex(Vec3(x1, y1, 0), c), Vertex(Vec3(x0, y1, 0), c),
        };
        renderer_->drawQuad(box);
    };
    quad(-0.345f, -0.245f, 0.345f, 0.245f, Vec3(0.0f, 0.45f, 0.5f));
    quad(-0.335f, -0.235f, 0.335f, 0.235f, Vec3(0.01f, 0.02f, 0.06f));

    menuText_.drawTextCentered("PAUSED", 0.11f, 1.5f, Vec3(0.0f, 0.8f, 1.0f));
    Vertex divider[] = {
        Vertex(Vec3(-0.26f, 0.045f, 0), Vec3(0.0f, 0.5f, 0.55f)),
        Vertex(Vec3(0.26f, 0.045f, 0), Vec3(0.0f, 0.5f, 0.55f)),
    };
    renderer_->drawLineLoop(divider, 2, Vec3(0.0f, 0.5f, 0.55f));
    menuText_.drawTextCentered("ESC: RESUME", -0.02f, 0.75f, Vec3(0.55f, 0.6f, 0.72f));
    menuText_.drawTextCentered("Q: QUIT TO MENU", -0.11f, 0.75f, Vec3(0.55f, 0.6f, 0.72f));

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

    // Framed panel (same geometry/style as the main menu)
    auto quad = [&](float x0, float y0, float x1, float y1, Vec3 c) {
        Vertex box[] = {
            Vertex(Vec3(x0, y0, 0), c), Vertex(Vec3(x1, y0, 0), c),
            Vertex(Vec3(x1, y1, 0), c), Vertex(Vec3(x0, y1, 0), c),
        };
        renderer_->drawQuad(box);
    };
    // Pulsing neon border (same treatment as the main menu)
    float pulse = 0.5f + 0.5f * sinf(gameTime * 2.2f);
    Vec3 borderColor(0.0f, 0.45f + 0.17f * pulse, 0.5f + 0.22f * pulse);
    quad(-0.455f, -0.62f, 0.455f, 0.62f, borderColor);
    quad(-0.44f, -0.605f, 0.44f, 0.605f, Vec3(0.01f, 0.02f, 0.06f));

    // Title (inside the panel; drop shadow + bright face like the main menu)
    menuText_.drawTextCentered(bindingPage ? "KEY BINDINGS" : "OPTIONS", 0.45f - 0.008f, 1.35f, Vec3(0.0f, 0.10f, 0.14f));
    menuText_.drawTextCentered(bindingPage ? "KEY BINDINGS" : "OPTIONS", 0.45f, 1.35f, Vec3(0.25f, 0.95f, 1.0f));
    Vertex divider[] = {
        Vertex(Vec3(-0.36f, 0.375f, 0), Vec3(0.0f, 0.5f, 0.55f)),
        Vertex(Vec3(0.36f, 0.375f, 0), Vec3(0.0f, 0.5f, 0.55f)),
    };
    renderer_->drawLineLoop(divider, 2, Vec3(0.0f, 0.5f, 0.55f));

    // Key-bindings sub-page (single column; widths measured so both
    // the TTF atlas and the bitmap fallback stay collision-free).
    if (bindingPage) {
        Vec3 selC(0.0f, 1.0f, 0.8f), normC(0.5f, 0.5f, 0.5f);
        static const char* const bindNames[BIND_COUNT] = {
            "MOVE FWD", "MOVE BACK", "MOVE LEFT", "MOVE RIGHT",
            "WEAPON 1", "WEAPON 2", "WEAPON 3",
            "SCAN", "EMP", "NUKE", "CLOAK", "BLAST", "SLOW", "SHIELD"
        };
        for (int i = 0; i < BIND_COUNT; i++) {
            float y = 0.30f - i * 0.062f;
            Vec3 c = (i == bindingSelection) ? selC : normC;
            std::string label = std::string(bindNames[i]) + ": ";
            menuText_.drawText(label, -0.42f, y, 0.65f, c);
            std::string val = (bindingCapture == i)
                                  ? "PRESS..."
                                  : SDL_GetScancodeName(binds[i]);
            float vx = -0.42f + menuText_.getTextWidth(label, 0.65f) + 0.015f;
            menuText_.drawText(val, vx, y, 0.65f, c);
        }
        menuText_.drawTextCentered("ENTER REBIND  0 RESET  ESC BACK", -0.575f, 0.5f,
                                   Vec3(0.45f, 0.5f, 0.6f));
        SDL_GL_SwapWindow(window_);
        return;
    }

    // Options items
    Vec3 selColor(0.0f, 1.0f, 0.8f);
    Vec3 normColor(0.5f, 0.5f, 0.5f);

    // Sensitivity
    Vec3 sensColor = (menuSelection == 0) ? selColor : normColor;
    menuText_.drawText("SENSITIVITY: ", -0.40f, 0.28f, 1.0f, sensColor);
    // Show value bar
    float sensPct = mouseSensitivity / 0.005f;
    Vertex sensBar[] = {
        Vertex(Vec3(0.14f, 0.27f, 0), sensColor),
        Vertex(Vec3(0.14f + sensPct * 0.26f, 0.27f, 0), sensColor),
    };
    renderer_->drawLineLoop(sensBar, 2, sensColor);

    // Bloom intensity (value bar like sensitivity; LEFT/RIGHT adjusts)
    Vec3 bloomColor = (menuSelection == 1) ? selColor : normColor;
    menuText_.drawText("BLOOM: ", -0.40f, 0.205f, 1.0f, bloomColor);
    float bloomPct = bloomIntensity / 2.0f;
    Vertex bloomBar[] = {
        Vertex(Vec3(0.14f, 0.195f, 0), bloomColor),
        Vertex(Vec3(0.14f + bloomPct * 0.26f, 0.195f, 0), bloomColor),
    };
    renderer_->drawLineLoop(bloomBar, 2, bloomColor);

    // SFX volume (AudioManager SFX category)
    Vec3 sfxColor = (menuSelection == 2) ? selColor : normColor;
    menuText_.drawText("SFX: ", -0.40f, 0.13f, 1.0f, sfxColor);
    Vertex sfxBar[] = {
        Vertex(Vec3(0.14f, 0.12f, 0), sfxColor),
        Vertex(Vec3(0.14f + sfxVolume * 0.26f, 0.12f, 0), sfxColor),
    };
    renderer_->drawLineLoop(sfxBar, 2, sfxColor);

    // Music volume (MusicGenerator master level)
    Vec3 musicColor = (menuSelection == 3) ? selColor : normColor;
    menuText_.drawText("MUSIC: ", -0.40f, 0.055f, 1.0f, musicColor);
    Vertex musicBar[] = {
        Vertex(Vec3(0.14f, 0.045f, 0), musicColor),
        Vertex(Vec3(0.14f + musicVolume * 0.26f, 0.045f, 0), musicColor),
    };
    renderer_->drawLineLoop(musicBar, 2, musicColor);

    // Field of view scale (80-150% of the hip/ADS base FOV)
    Vec3 fovColor = (menuSelection == 4) ? selColor : normColor;
    menuText_.drawText("FOV: ", -0.40f, -0.02f, 1.0f, fovColor);
    float fovPct = (fovScale - 0.8f) / 0.7f;
    Vertex fovBar[] = {
        Vertex(Vec3(0.14f, -0.03f, 0), fovColor),
        Vertex(Vec3(0.14f + fovPct * 0.26f, -0.03f, 0), fovColor),
    };
    renderer_->drawLineLoop(fovBar, 2, fovColor);

    // Invert mouse/pad Y look
    Vec3 invColor = (menuSelection == 5) ? selColor : normColor;
    menuText_.drawText("INVERT Y: ", -0.40f, -0.095f, 1.0f, invColor);
    menuText_.drawText(invertY ? "ON" : "OFF", 0.14f, -0.095f, 1.0f, invColor);

    // Ghost ADS: hold RMB or toggle on click
    Vec3 adsColor = (menuSelection == 6) ? selColor : normColor;
    menuText_.drawText("ADS MODE: ", -0.40f, -0.17f, 1.0f, adsColor);
    menuText_.drawText(adsToggle ? "TOGGLE" : "HOLD", 0.14f, -0.17f, 1.0f, adsColor);

    // Gamepad stick deadzone (raw SDL axis units)
    Vec3 padDeadColor = (menuSelection == 7) ? selColor : normColor;
    menuText_.drawText("PAD DEADZONE: ", -0.40f, -0.245f, 1.0f, padDeadColor);
    float padDeadPct = (float)padDeadzone / 16000.0f;
    Vertex padDeadBar[] = {
        Vertex(Vec3(0.14f, -0.255f, 0), padDeadColor),
        Vertex(Vec3(0.14f + padDeadPct * 0.26f, -0.255f, 0), padDeadColor),
    };
    renderer_->drawLineLoop(padDeadBar, 2, padDeadColor);

    // Gamepad look sensitivity multiplier
    Vec3 padLookColor = (menuSelection == 8) ? selColor : normColor;
    menuText_.drawText("PAD LOOK: ", -0.40f, -0.32f, 1.0f, padLookColor);
    float padLookPct = (padLookScale - 0.3f) / 2.7f;
    Vertex padLookBar[] = {
        Vertex(Vec3(0.14f, -0.33f, 0), padLookColor),
        Vertex(Vec3(0.14f + padLookPct * 0.26f, -0.33f, 0), padLookColor),
    };
    renderer_->drawLineLoop(padLookBar, 2, padLookColor);

    // Key-bindings sub-page entry
    Vec3 kbColor = (menuSelection == 9) ? selColor : normColor;
    menuText_.drawText("KEY BINDINGS: ", -0.40f, -0.395f, 1.0f, kbColor);
    menuText_.drawText("OPEN", 0.14f, -0.395f, 1.0f, kbColor);

    // Back
    Vec3 backColor = (menuSelection == 10) ? selColor : normColor;
    menuText_.drawTextCentered("BACK", -0.47f, 1.0f, backColor);

    // Controls (short enough to fit the panel)
    menuText_.drawTextCentered("LEFT/RIGHT: CHANGE    ESC: BACK", -0.56f, 0.5f, Vec3(0.45f, 0.5f, 0.6f));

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

    // Framed panel in red (same style as the other menus)
    auto quad = [&](float x0, float y0, float x1, float y1, Vec3 c) {
        Vertex box[] = {
            Vertex(Vec3(x0, y0, 0), c), Vertex(Vec3(x1, y0, 0), c),
            Vertex(Vec3(x1, y1, 0), c), Vertex(Vec3(x0, y1, 0), c),
        };
        renderer_->drawQuad(box);
    };
    quad(-0.415f, -0.415f, 0.415f, 0.415f, Vec3(0.5f, 0.12f, 0.12f));
    quad(-0.40f, -0.40f, 0.40f, 0.40f, Vec3(0.05f, 0.01f, 0.02f));

    menuText_.drawTextCentered("GAME OVER", 0.24f, 1.5f, Vec3(1.0f, 0.2f, 0.2f));
    Vertex divider[] = {
        Vertex(Vec3(-0.32f, 0.18f, 0), Vec3(0.5f, 0.15f, 0.15f)),
        Vertex(Vec3(0.32f, 0.18f, 0), Vec3(0.5f, 0.15f, 0.15f)),
    };
    renderer_->drawLineLoop(divider, 2, Vec3(0.5f, 0.15f, 0.15f));
    menuText_.drawTextCentered("SCORE: " + std::to_string(score), 0.08f, 1.0f, Vec3(1.0f, 0.8f, 0.0f));
    menuText_.drawTextCentered("HIGH:  " + std::to_string(highScore), -0.01f, 1.0f, Vec3(0.6f, 0.6f, 0.6f));
    menuText_.drawTextCentered("WAVES: " + std::to_string(wave - 1), -0.10f, 0.9f, Vec3(0.5f, 0.5f, 0.5f));
    menuText_.drawTextCentered("KILLS: " + std::to_string(kills), -0.19f, 0.9f, Vec3(0.5f, 0.5f, 0.5f));
    menuText_.drawTextCentered("SPACE: RETRY   ESC: MENU", -0.30f, 0.6f, Vec3(0.55f, 0.58f, 0.65f));

    SDL_GL_SwapWindow(window_);
}

void Game::renderHelp() {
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

    renderArena();

    renderer_->endFrame();
    renderer_->beginOverlay();

    // Framed panel (same geometry/style as the main menu)
    auto quad = [&](float x0, float y0, float x1, float y1, Vec3 c) {
        Vertex box[] = {
            Vertex(Vec3(x0, y0, 0), c), Vertex(Vec3(x1, y0, 0), c),
            Vertex(Vec3(x1, y1, 0), c), Vertex(Vec3(x0, y1, 0), c),
        };
        renderer_->drawQuad(box);
    };
    quad(-0.455f, -0.535f, 0.455f, 0.535f, Vec3(0.0f, 0.45f, 0.5f));
    quad(-0.44f, -0.52f, 0.44f, 0.52f, Vec3(0.01f, 0.02f, 0.06f));

    menuText_.drawTextCentered("HELP", 0.33f, 1.35f, Vec3(0.0f, 0.8f, 1.0f));
    Vertex divider[] = {
        Vertex(Vec3(-0.36f, 0.26f, 0), Vec3(0.0f, 0.5f, 0.55f)),
        Vertex(Vec3(0.36f, 0.26f, 0), Vec3(0.0f, 0.5f, 0.55f)),
    };
    renderer_->drawLineLoop(divider, 2, Vec3(0.0f, 0.5f, 0.55f));

    Vec3 headA(0.0f, 0.9f, 1.0f), headG(0.0f, 1.0f, 0.8f), bodyC(0.65f, 0.7f, 0.8f);
    menuText_.drawTextCentered("ARENA", 0.175f, 0.7f, headA);
    menuText_.drawTextCentered("WASD/ARROWS MOVE - SHIFT SPRINT", 0.105f, 0.55f, bodyC);
    menuText_.drawTextCentered("LMB FIRE - 1/2/3/WHEEL WEAPONS", 0.04f, 0.55f, bodyC);
    menuText_.drawTextCentered("SPACE JUMP/NEXT - CTRL CROUCH", -0.025f, 0.55f, bodyC);

    menuText_.drawTextCentered("GHOST", -0.115f, 0.7f, headG);
    menuText_.drawTextCentered("G SCAN - H EMP - N NUKE", -0.18f, 0.55f, bodyC);
    menuText_.drawTextCentered("J CLOAK - RMB ADS SCOPE", -0.245f, 0.55f, bodyC);
    menuText_.drawTextCentered("F9 RECORD - F8 REPLAY", -0.31f, 0.55f, bodyC);

    menuText_.drawTextCentered("NEONARENA PROTOTYPE - SDL3/GL3", -0.40f, 0.55f, Vec3(0.45f, 0.5f, 0.6f));
    menuText_.drawTextCentered("ESC: BACK", -0.465f, 0.6f, Vec3(0.55f, 0.58f, 0.65f));

    SDL_GL_SwapWindow(window_);
}
